#include "SnapPicker.h"
#include "PclBridge.h"

#include <cmath>
#include <algorithm>

SnapPicker::SnapPicker(QObject* parent)
    : QObject(parent)
    , m_bridge(nullptr)
    , m_rng(std::random_device{}())
{
}

SnapPicker::~SnapPicker() = default;

void SnapPicker::setPclBridge(IPointCloudRegionProvider* bridge)
{
    m_bridge = bridge;
}

void SnapPicker::setConfig(const RansacConfig& config)
{
    m_config = config;
}

bool SnapPicker::isReady() const
{
    return m_bridge && m_bridge->isReady();
}

SnapResult SnapPicker::snapToCenterline(const Eigen::Vector3d& surfacePoint)
{
    SnapResult result;
    result.surfacePoint = surfacePoint;

    if (!isReady()) {
        emit snapFailed("PclBridge not ready");
        return result;
    }

    emit snapStarted();

    // 1. Extract local region around pick point
    Eigen::Vector3f centerF = surfacePoint.cast<float>();
    std::vector<PointWithNormal> localPoints;
    int numPoints = m_bridge->extractRegion(centerF, m_config.searchRadius, localPoints);

    if (numPoints < m_config.minInliers) {
        emit snapFailed("Not enough points in local region");
        return result;
    }

    // 2. Fit cylinder using RANSAC
    auto fitResult = fitLocalCylinder(localPoints, surfacePoint);

    if (!fitResult.has_value()) {
        emit snapFailed("RANSAC cylinder fitting failed");
        return result;
    }

    result = fitResult.value();
    emit snapComplete(result);

    return result;
}

std::optional<SnapResult> SnapPicker::fitLocalCylinder(const std::vector<PointWithNormal>& points,
                                                        const Eigen::Vector3d& pickPoint)
{
    const size_t numPoints = points.size();
    if (numPoints < 2) {
        return std::nullopt;
    }

    // Best model found
    Eigen::Vector3d bestAxisPoint = Eigen::Vector3d::Zero();
    Eigen::Vector3d bestAxisDir = Eigen::Vector3d::UnitZ();
    double bestRadius = 0.0;
    int bestInliers = 0;

    // Random sampling distribution
    std::uniform_int_distribution<size_t> dist(0, numPoints - 1);

    // RANSAC iterations
    for (int iter = 0; iter < m_config.maxIterations; ++iter) {
        // Sample two random points
        size_t idx1 = dist(m_rng);
        size_t idx2 = dist(m_rng);

        // Ensure different points
        if (idx1 == idx2) continue;

        const auto& pt1 = points[idx1];
        const auto& pt2 = points[idx2];

        // Estimate cylinder from two points with normals
        Eigen::Vector3d axisPoint, axisDir;
        double radius;

        if (!estimateCylinderFromTwoPoints(pt1.position, pt1.normal,
                                           pt2.position, pt2.normal,
                                           axisPoint, axisDir, radius)) {
            continue;
        }

        // Check radius bounds
        if (radius < m_config.minRadius || radius > m_config.maxRadius) {
            continue;
        }

        // Count inliers
        int inliers = countInliers(points, axisPoint, axisDir, radius,
                                   m_config.distanceThreshold);

        // Update best model
        if (inliers > bestInliers) {
            bestInliers = inliers;
            bestAxisPoint = axisPoint;
            bestAxisDir = axisDir;
            bestRadius = radius;
        }
    }

    // Check if we found a good model
    if (bestInliers < m_config.minInliers) {
        return std::nullopt;
    }

    // 3. Project pick point onto cylinder axis
    Eigen::Vector3d centerlinePoint = projectOntoAxis(pickPoint, bestAxisPoint, bestAxisDir);

    // Build result
    SnapResult result;
    result.success = true;
    result.surfacePoint = pickPoint;
    result.centerlinePoint = centerlinePoint;
    result.axisDirection = bestAxisDir;
    result.radius = bestRadius;
    result.confidence = static_cast<double>(bestInliers) / static_cast<double>(numPoints);

    return result;
}

bool SnapPicker::estimateCylinderFromTwoPoints(const Eigen::Vector3f& p1, const Eigen::Vector3f& n1,
                                                const Eigen::Vector3f& p2, const Eigen::Vector3f& n2,
                                                Eigen::Vector3d& outAxisPoint,
                                                Eigen::Vector3d& outAxisDir,
                                                double& outRadius)
{
    // Convert to double for precision
    Eigen::Vector3d P1 = p1.cast<double>();
    Eigen::Vector3d N1 = n1.cast<double>().normalized();
    Eigen::Vector3d P2 = p2.cast<double>();
    Eigen::Vector3d N2 = n2.cast<double>().normalized();

    // Check if normals are valid
    if (N1.squaredNorm() < 0.5 || N2.squaredNorm() < 0.5) {
        return false;
    }

    // For a cylinder, surface normals point perpendicular to axis
    // Axis direction is perpendicular to both normals
    Eigen::Vector3d axisDir = N1.cross(N2);

    // If normals are parallel, can't determine axis this way
    if (axisDir.squaredNorm() < 1e-8) {
        // Try using the vector between points
        Eigen::Vector3d diff = P2 - P1;
        if (diff.squaredNorm() < 1e-8) {
            return false;
        }
        axisDir = diff.normalized();
    } else {
        axisDir.normalize();
    }

    // Project points onto plane perpendicular to axis
    // The axis passes through the center of the cylinder
    // Each surface point is at distance R from axis in direction of normal

    // Approximate: axis point is intersection of normal lines
    // Line 1: P1 + t*N1
    // Line 2: P2 + s*N2
    // Find closest point between these lines

    // Project to 2D plane perpendicular to axis
    Eigen::Vector3d U = N1 - axisDir * (axisDir.dot(N1));
    Eigen::Vector3d V = N2 - axisDir * (axisDir.dot(N2));

    double uNorm = U.norm();
    double vNorm = V.norm();

    if (uNorm < 1e-6 || vNorm < 1e-6) {
        return false;
    }

    U /= uNorm;
    V /= vNorm;

    // In the perpendicular plane, find intersection of lines from P1,P2 along U,V
    // Solve: P1' + t*U = P2' + s*V
    // Project P1, P2 onto the perpendicular plane
    Eigen::Vector3d P1_proj = P1 - axisDir * axisDir.dot(P1);
    Eigen::Vector3d P2_proj = P2 - axisDir * axisDir.dot(P2);

    Eigen::Vector3d diff = P2_proj - P1_proj;

    // Solve 2D intersection
    // [U, -V] * [t; s] = diff
    double UdotV = U.dot(V);
    double denom = 1.0 - UdotV * UdotV;

    if (std::abs(denom) < 1e-8) {
        // Lines are parallel in projection, use midpoint
        outAxisPoint = (P1 + P2) * 0.5;
        outRadius = (P2 - P1).norm() * 0.5;
    } else {
        double UdotD = U.dot(diff);
        double VdotD = V.dot(diff);

        double t = (UdotD - UdotV * VdotD) / denom;
        double s = (UdotV * UdotD - VdotD) / denom;

        Eigen::Vector3d C1 = P1_proj + t * U;
        Eigen::Vector3d C2 = P2_proj + s * V;

        // Axis point in perpendicular plane
        outAxisPoint = (C1 + C2) * 0.5;

        // Radius is average distance from surface points to axis
        double r1 = (P1_proj - outAxisPoint).norm();
        double r2 = (P2_proj - outAxisPoint).norm();
        outRadius = (r1 + r2) * 0.5;
    }

    outAxisDir = axisDir;

    // Validate radius
    if (outRadius < 0.1 || !std::isfinite(outRadius)) {
        return false;
    }

    return true;
}

int SnapPicker::countInliers(const std::vector<PointWithNormal>& points,
                             const Eigen::Vector3d& axisPoint,
                             const Eigen::Vector3d& axisDir,
                             double radius,
                             double threshold)
{
    int count = 0;

    for (const auto& pt : points) {
        double dist = distanceToAxis(pt.position.cast<double>(), axisPoint, axisDir);

        // Point is inlier if its distance to axis is close to radius
        double error = std::abs(dist - radius);
        if (error < threshold) {
            ++count;
        }
    }

    return count;
}

Eigen::Vector3d SnapPicker::projectOntoAxis(const Eigen::Vector3d& point,
                                             const Eigen::Vector3d& axisPoint,
                                             const Eigen::Vector3d& axisDir)
{
    // Vector from axis point to our point
    Eigen::Vector3d v = point - axisPoint;

    // Project onto axis direction
    double t = v.dot(axisDir);

    // Projected point on axis
    return axisPoint + t * axisDir;
}

double SnapPicker::distanceToAxis(const Eigen::Vector3d& point,
                                   const Eigen::Vector3d& axisPoint,
                                   const Eigen::Vector3d& axisDir)
{
    // Vector from axis point to our point
    Eigen::Vector3d v = point - axisPoint;

    // Component parallel to axis
    Eigen::Vector3d parallel = axisDir * v.dot(axisDir);

    // Perpendicular component
    Eigen::Vector3d perp = v - parallel;

    return perp.norm();
}
