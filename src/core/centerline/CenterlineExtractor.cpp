/**
 * @file CenterlineExtractor.cpp
 * @brief Implementation of automatic centerline extraction
 */

#include "CenterlineExtractor.h"

#include <vtkPolyData.h>
#include <vtkPoints.h>
#include <vtkPlane.h>
#include <vtkCutter.h>
#include <vtkStripper.h>
#include <vtkCleanPolyData.h>
#include <vtkConnectivityFilter.h>
#include <vtkCellArray.h>
#include <vtkLine.h>

#include <algorithm>
#include <cmath>

CenterlineExtractor::CenterlineExtractor(QObject* parent)
    : QObject(parent)
    , m_axis(Eigen::Vector3d::UnitZ())
    , m_axisOrigin(Eigen::Vector3d::Zero())
    , m_perpAxis1(Eigen::Vector3d::UnitX())
    , m_perpAxis2(Eigen::Vector3d::UnitY())
    , m_axisMin(0)
    , m_axisMax(0)
{
    // Pre-create VTK objects
    m_cuttingPlane = vtkSmartPointer<vtkPlane>::New();
    m_cutter = vtkSmartPointer<vtkCutter>::New();
}

CenterlineExtractor::~CenterlineExtractor() = default;

void CenterlineExtractor::setConfig(const ExtractorConfig& config)
{
    m_config = config;
}

ExtractionResult CenterlineExtractor::extract(vtkPolyData* mesh)
{
    ExtractionResult result;

    if (!mesh || mesh->GetNumberOfPoints() < 100) {
        result.errorMessage = "Invalid or empty mesh";
        return result;
    }

    emit progressChanged(0, "Estimating tube axis...");

    // Step 1: PCA to find main axis
    if (!computePCA(mesh)) {
        result.errorMessage = "Failed to estimate tube axis via PCA";
        return result;
    }

    emit progressChanged(10, "Slicing mesh...");

    // Step 2: Initial slicing and circle fitting
    std::vector<CenterlinePoint> centerline = sliceAndFit(mesh);

    if (centerline.size() < 3) {
        result.errorMessage = "Failed to extract enough centerline points";
        return result;
    }

    emit progressChanged(50, "Refining centerline...");

    // Step 3: Adaptive refinement
    if (m_config.refinementIterations > 0) {
        adaptiveRefinement(mesh, centerline);
    }

    emit progressChanged(70, "Computing curvatures...");

    // Step 4: Compute tangents and curvatures
    computeTangents(centerline);
    computeCurvatures(centerline);

    // Step 5: Smooth if requested
    if (m_config.smoothCenterline) {
        smoothCenterline(centerline);
    }

    emit progressChanged(85, "Detecting bends...");

    // Step 6: Detect bend points
    std::vector<int> bendIndices;
    detectBends(centerline, bendIndices);

    emit progressChanged(95, "Finalizing...");

    // Compute statistics
    result.success = true;
    result.centerline = std::move(centerline);
    result.bendIndices = std::move(bendIndices);

    // Average radius
    double sumRadius = 0;
    for (const auto& pt : result.centerline) {
        sumRadius += pt.radius;
    }
    result.averageRadius = sumRadius / result.centerline.size();

    // Total length
    result.totalLength = 0;
    for (size_t i = 1; i < result.centerline.size(); ++i) {
        result.totalLength += (result.centerline[i].position -
                               result.centerline[i-1].position).norm();
    }

    emit progressChanged(100, "Done");
    emit extractionComplete(result);

    return result;
}

bool CenterlineExtractor::estimateAxis(vtkPolyData* mesh)
{
    return computePCA(mesh);
}

bool CenterlineExtractor::computePCA(vtkPolyData* mesh)
{
    vtkPoints* points = mesh->GetPoints();
    if (!points) return false;

    vtkIdType numPoints = points->GetNumberOfPoints();
    if (numPoints < 10) return false;

    // Sample points (use all or subsample if too many)
    int sampleStep = std::max(1, static_cast<int>(numPoints / 10000));

    // Compute centroid
    Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
    int sampleCount = 0;

    for (vtkIdType i = 0; i < numPoints; i += sampleStep) {
        double p[3];
        points->GetPoint(i, p);
        centroid += Eigen::Vector3d(p[0], p[1], p[2]);
        sampleCount++;
    }
    centroid /= sampleCount;

    // Build covariance matrix
    Eigen::Matrix3d covariance = Eigen::Matrix3d::Zero();

    for (vtkIdType i = 0; i < numPoints; i += sampleStep) {
        double p[3];
        points->GetPoint(i, p);
        Eigen::Vector3d pt(p[0], p[1], p[2]);
        Eigen::Vector3d diff = pt - centroid;
        covariance += diff * diff.transpose();
    }
    covariance /= sampleCount;

    // Eigenvalue decomposition
    Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> solver(covariance);
    if (solver.info() != Eigen::Success) {
        return false;
    }

    // Eigenvalues are sorted in ascending order
    // For a tube: smallest eigenvalue corresponds to the tube axis
    // (least variance along the axis because tube is elongated along it)
    //
    // Wait - for a tube, the LARGEST eigenvalue should be along the tube axis
    // because the tube extends most in that direction.
    // The two smaller eigenvalues are in the cross-section plane.

    Eigen::Vector3d eigenvalues = solver.eigenvalues();
    Eigen::Matrix3d eigenvectors = solver.eigenvectors();

    // Largest eigenvalue = primary axis (tube direction)
    int maxIdx = 2;  // Already sorted, largest is at index 2

    m_axis = eigenvectors.col(maxIdx).normalized();
    m_perpAxis1 = eigenvectors.col(0).normalized();
    m_perpAxis2 = eigenvectors.col(1).normalized();
    m_axisOrigin = centroid;

    // Compute extent along axis
    m_axisMin = std::numeric_limits<double>::max();
    m_axisMax = std::numeric_limits<double>::lowest();

    for (vtkIdType i = 0; i < numPoints; i += sampleStep) {
        double p[3];
        points->GetPoint(i, p);
        Eigen::Vector3d pt(p[0], p[1], p[2]);
        double proj = (pt - m_axisOrigin).dot(m_axis);
        m_axisMin = std::min(m_axisMin, proj);
        m_axisMax = std::max(m_axisMax, proj);
    }

    return true;
}

std::vector<CenterlinePoint> CenterlineExtractor::sliceAndFit(vtkPolyData* mesh)
{
    std::vector<CenterlinePoint> centerline;

    double length = m_axisMax - m_axisMin;
    if (length <= 0) return centerline;

    // Calculate slice positions
    int numSlices = m_config.initialSlices;
    double spacing = length / (numSlices - 1);

    // Ensure minimum spacing
    if (spacing < m_config.minSliceSpacing) {
        spacing = m_config.minSliceSpacing;
        numSlices = static_cast<int>(length / spacing) + 1;
    }

    centerline.reserve(numSlices);

    for (int i = 0; i < numSlices; ++i) {
        double t = m_axisMin + i * spacing;

        SliceResult slice = sliceAtPosition(mesh, t);

        if (slice.valid) {
            CenterlinePoint pt;
            pt.position = slice.center3D;
            pt.radius = slice.radius;
            pt.curvature = 0;  // Computed later
            pt.isBendPoint = false;
            centerline.push_back(pt);
        }

        // Progress update
        if (i % 10 == 0) {
            int progress = 10 + (i * 40) / numSlices;
            emit progressChanged(progress, QString("Slicing %1/%2").arg(i).arg(numSlices));
        }
    }

    return centerline;
}

CenterlineExtractor::SliceResult CenterlineExtractor::sliceAtPosition(vtkPolyData* mesh, double t)
{
    SliceResult result;

    // Create cutting plane at position t along axis
    Eigen::Vector3d planeOrigin = m_axisOrigin + t * m_axis;

    m_cuttingPlane->SetOrigin(planeOrigin.x(), planeOrigin.y(), planeOrigin.z());
    m_cuttingPlane->SetNormal(m_axis.x(), m_axis.y(), m_axis.z());

    // Cut mesh
    m_cutter->SetInputData(mesh);
    m_cutter->SetCutFunction(m_cuttingPlane);
    m_cutter->Update();

    vtkPolyData* sliceOutput = m_cutter->GetOutput();
    if (!sliceOutput || sliceOutput->GetNumberOfPoints() < m_config.minPointsPerSlice) {
        return result;
    }

    // Extract contour points and project to 2D
    vtkPoints* slicePoints = sliceOutput->GetPoints();
    vtkIdType numSlicePoints = slicePoints->GetNumberOfPoints();

    std::vector<Eigen::Vector2d> points2D;
    points2D.reserve(numSlicePoints);

    for (vtkIdType i = 0; i < numSlicePoints; ++i) {
        double p[3];
        slicePoints->GetPoint(i, p);
        Eigen::Vector3d pt3D(p[0], p[1], p[2]);
        points2D.push_back(projectToPlane(pt3D, planeOrigin));
    }

    // Fit circle
    CircleFitResult fitResult = fitCircle2D(points2D);

    if (!fitResult.valid || fitResult.error > m_config.maxFitError) {
        return result;
    }

    // Convert back to 3D
    result.valid = true;
    result.center3D = unprojectFromPlane(fitResult.center, planeOrigin);
    result.radius = fitResult.radius;
    result.fitError = fitResult.error;
    result.numPoints = static_cast<int>(numSlicePoints);

    return result;
}

Eigen::Vector2d CenterlineExtractor::projectToPlane(const Eigen::Vector3d& point,
                                                     const Eigen::Vector3d& planeOrigin)
{
    Eigen::Vector3d diff = point - planeOrigin;
    double u = diff.dot(m_perpAxis1);
    double v = diff.dot(m_perpAxis2);
    return Eigen::Vector2d(u, v);
}

Eigen::Vector3d CenterlineExtractor::unprojectFromPlane(const Eigen::Vector2d& point2D,
                                                         const Eigen::Vector3d& planeOrigin)
{
    return planeOrigin + point2D.x() * m_perpAxis1 + point2D.y() * m_perpAxis2;
}

CenterlineExtractor::CircleFitResult CenterlineExtractor::fitCircle2D(
    const std::vector<Eigen::Vector2d>& points)
{
    CircleFitResult result;

    if (points.size() < 3) {
        return result;
    }

    // Algebraic circle fit using least squares
    // Circle equation: (x - cx)^2 + (y - cy)^2 = r^2
    // Rearranged: x^2 + y^2 = 2*cx*x + 2*cy*y + (r^2 - cx^2 - cy^2)
    // Let: A = 2*cx, B = 2*cy, C = r^2 - cx^2 - cy^2
    // Then: x^2 + y^2 = A*x + B*y + C
    //
    // Matrix form: [x y 1] * [A; B; C] = x^2 + y^2

    int n = static_cast<int>(points.size());
    Eigen::MatrixXd M(n, 3);
    Eigen::VectorXd b(n);

    for (int i = 0; i < n; ++i) {
        double x = points[i].x();
        double y = points[i].y();
        M(i, 0) = x;
        M(i, 1) = y;
        M(i, 2) = 1.0;
        b(i) = x * x + y * y;
    }

    // Solve least squares: M * params = b
    Eigen::Vector3d params = M.colPivHouseholderQr().solve(b);

    double A = params(0);
    double B = params(1);
    double C = params(2);

    double cx = A / 2.0;
    double cy = B / 2.0;
    double rSquared = C + cx * cx + cy * cy;

    if (rSquared <= 0) {
        return result;  // Invalid circle
    }

    double radius = std::sqrt(rSquared);

    // Validate radius (sanity check)
    if (radius < 1.0 || radius > 1000.0) {  // 1mm to 1000mm
        return result;
    }

    // Compute RMS error
    double sumSqError = 0;
    for (const auto& pt : points) {
        double dist = (pt - Eigen::Vector2d(cx, cy)).norm();
        double error = dist - radius;
        sumSqError += error * error;
    }
    double rmsError = std::sqrt(sumSqError / n);

    result.valid = true;
    result.center = Eigen::Vector2d(cx, cy);
    result.radius = radius;
    result.error = rmsError;

    return result;
}

void CenterlineExtractor::adaptiveRefinement(vtkPolyData* mesh,
                                              std::vector<CenterlinePoint>& points)
{
    if (points.size() < 3) return;

    for (int iter = 0; iter < m_config.refinementIterations; ++iter) {
        // Compute temporary curvatures
        computeTangents(points);
        computeCurvatures(points);

        // Find high curvature regions
        std::vector<std::pair<double, double>> refineRegions;  // (start_t, end_t)

        for (size_t i = 1; i < points.size() - 1; ++i) {
            if (points[i].curvature > m_config.curvatureThreshold) {
                // Project to axis parameter
                double t = (points[i].position - m_axisOrigin).dot(m_axis);
                double tPrev = (points[i-1].position - m_axisOrigin).dot(m_axis);
                double tNext = (points[i+1].position - m_axisOrigin).dot(m_axis);

                // Add refinement region
                refineRegions.push_back({tPrev, tNext});
            }
        }

        if (refineRegions.empty()) break;

        // Add new slices in high curvature regions
        std::vector<CenterlinePoint> newPoints;
        newPoints.reserve(points.size() + refineRegions.size() * 3);

        size_t regionIdx = 0;
        for (size_t i = 0; i < points.size(); ++i) {
            newPoints.push_back(points[i]);

            // Check if we need to add intermediate points
            if (i < points.size() - 1) {
                double t1 = (points[i].position - m_axisOrigin).dot(m_axis);
                double t2 = (points[i+1].position - m_axisOrigin).dot(m_axis);

                // Check if this segment is in a refinement region
                bool needsRefinement = false;
                for (const auto& region : refineRegions) {
                    if (t1 >= region.first && t2 <= region.second) {
                        needsRefinement = true;
                        break;
                    }
                }

                if (needsRefinement) {
                    // Add midpoint slice
                    double tMid = (t1 + t2) / 2.0;
                    double spacing = t2 - t1;

                    if (spacing > m_config.minSliceSpacing * 2) {
                        SliceResult midSlice = sliceAtPosition(mesh, tMid);
                        if (midSlice.valid) {
                            CenterlinePoint midPt;
                            midPt.position = midSlice.center3D;
                            midPt.radius = midSlice.radius;
                            newPoints.push_back(midPt);
                        }
                    }
                }
            }
        }

        // Check if we've hit max slices
        if (newPoints.size() >= static_cast<size_t>(m_config.maxSlices)) {
            points = std::move(newPoints);
            break;
        }

        points = std::move(newPoints);

        int progress = 50 + (iter + 1) * 20 / m_config.refinementIterations;
        emit progressChanged(progress, QString("Refinement pass %1/%2")
                             .arg(iter + 1).arg(m_config.refinementIterations));
    }
}

void CenterlineExtractor::computeTangents(std::vector<CenterlinePoint>& points)
{
    if (points.size() < 2) return;

    for (size_t i = 0; i < points.size(); ++i) {
        if (i == 0) {
            // Forward difference
            points[i].tangent = (points[i+1].position - points[i].position).normalized();
        } else if (i == points.size() - 1) {
            // Backward difference
            points[i].tangent = (points[i].position - points[i-1].position).normalized();
        } else {
            // Central difference
            points[i].tangent = (points[i+1].position - points[i-1].position).normalized();
        }
    }
}

void CenterlineExtractor::computeCurvatures(std::vector<CenterlinePoint>& points)
{
    if (points.size() < 3) return;

    // Curvature = |dT/ds| where T is tangent, s is arc length
    // Approximation: curvature ≈ |T[i+1] - T[i-1]| / (2 * segment_length)

    for (size_t i = 0; i < points.size(); ++i) {
        if (i == 0 || i == points.size() - 1) {
            points[i].curvature = 0;
        } else {
            Eigen::Vector3d dT = points[i+1].tangent - points[i-1].tangent;
            double ds = (points[i+1].position - points[i-1].position).norm();
            if (ds > 1e-6) {
                points[i].curvature = dT.norm() / ds;
            } else {
                points[i].curvature = 0;
            }
        }
    }
}

void CenterlineExtractor::smoothCenterline(std::vector<CenterlinePoint>& points)
{
    if (points.size() < static_cast<size_t>(m_config.smoothingWindow)) return;

    int halfWindow = m_config.smoothingWindow / 2;

    // Smooth positions
    std::vector<Eigen::Vector3d> smoothedPositions(points.size());

    for (size_t i = 0; i < points.size(); ++i) {
        Eigen::Vector3d sum = Eigen::Vector3d::Zero();
        int count = 0;

        for (int j = -halfWindow; j <= halfWindow; ++j) {
            int idx = static_cast<int>(i) + j;
            if (idx >= 0 && idx < static_cast<int>(points.size())) {
                sum += points[idx].position;
                count++;
            }
        }

        smoothedPositions[i] = sum / count;
    }

    // Keep endpoints fixed
    smoothedPositions[0] = points[0].position;
    smoothedPositions[points.size() - 1] = points[points.size() - 1].position;

    for (size_t i = 0; i < points.size(); ++i) {
        points[i].position = smoothedPositions[i];
    }

    // Recompute tangents and curvatures after smoothing
    computeTangents(points);
    computeCurvatures(points);
}

void CenterlineExtractor::detectBends(std::vector<CenterlinePoint>& points,
                                       std::vector<int>& bendIndices)
{
    bendIndices.clear();

    if (points.size() < 3) return;

    // Find local maxima of curvature above threshold
    for (size_t i = 1; i < points.size() - 1; ++i) {
        double k = points[i].curvature;

        if (k > m_config.bendCurvatureMin) {
            // Check if local maximum
            bool isLocalMax = (k >= points[i-1].curvature) &&
                              (k >= points[i+1].curvature);

            if (isLocalMax) {
                // Check distance to last bend
                bool tooClose = false;
                if (!bendIndices.empty()) {
                    int lastBendIdx = bendIndices.back();
                    double dist = (points[i].position -
                                   points[lastBendIdx].position).norm();
                    if (dist < m_config.bendMergeDistance) {
                        // Merge: keep the one with higher curvature
                        if (k > points[lastBendIdx].curvature) {
                            points[lastBendIdx].isBendPoint = false;
                            bendIndices.back() = static_cast<int>(i);
                            points[i].isBendPoint = true;
                        }
                        tooClose = true;
                    }
                }

                if (!tooClose) {
                    bendIndices.push_back(static_cast<int>(i));
                    points[i].isBendPoint = true;
                }
            }
        }
    }
}
