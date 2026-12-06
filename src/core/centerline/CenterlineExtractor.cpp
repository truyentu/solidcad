/**
 * @file CenterlineExtractor.cpp
 * @brief Pure-Eigen mathematical routines for automatic centerline extraction
 */

#include "CenterlineExtractor.h"

#include <Eigen/Dense>
#include <Eigen/Eigenvalues>

#include <algorithm>
#include <cmath>
#include <limits>

namespace CenterlineMath {

PcaAxisResult computePCA(const std::vector<Eigen::Vector3d>& points)
{
    PcaAxisResult result;
    if (points.size() < 10) {
        return result;
    }

    Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
    for (const auto& pt : points) {
        centroid += pt;
    }
    centroid /= static_cast<double>(points.size());

    Eigen::Matrix3d covariance = Eigen::Matrix3d::Zero();
    for (const auto& pt : points) {
        const Eigen::Vector3d diff = pt - centroid;
        covariance += diff * diff.transpose();
    }
    covariance /= static_cast<double>(points.size());

    Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> solver(covariance);
    if (solver.info() != Eigen::Success) {
        return result;
    }

    // Eigenvalues are sorted in ascending order; largest eigenvalue (index 2) is primary tube axis.
    const Eigen::Matrix3d eigenvectors = solver.eigenvectors();
    result.axis = eigenvectors.col(2).normalized();
    result.perpAxis1 = eigenvectors.col(0).normalized();
    result.perpAxis2 = eigenvectors.col(1).normalized();
    result.origin = centroid;

    result.axisMin = std::numeric_limits<double>::max();
    result.axisMax = std::numeric_limits<double>::lowest();
    for (const auto& pt : points) {
        const double proj = (pt - result.origin).dot(result.axis);
        result.axisMin = std::min(result.axisMin, proj);
        result.axisMax = std::max(result.axisMax, proj);
    }

    result.valid = true;
    return result;
}

Eigen::Vector2d projectToPlane(const Eigen::Vector3d& point,
                               const Eigen::Vector3d& planeOrigin,
                               const Eigen::Vector3d& perpAxis1,
                               const Eigen::Vector3d& perpAxis2)
{
    const Eigen::Vector3d diff = point - planeOrigin;
    return Eigen::Vector2d(diff.dot(perpAxis1), diff.dot(perpAxis2));
}

Eigen::Vector3d unprojectFromPlane(const Eigen::Vector2d& point2D,
                                   const Eigen::Vector3d& planeOrigin,
                                   const Eigen::Vector3d& perpAxis1,
                                   const Eigen::Vector3d& perpAxis2)
{
    return planeOrigin + point2D.x() * perpAxis1 + point2D.y() * perpAxis2;
}

CircleFitResult fitCircle2D(const std::vector<Eigen::Vector2d>& points)
{
    CircleFitResult result;
    if (points.size() < 3) {
        return result;
    }

    // Algebraic circle fit using least squares:
    // x^2 + y^2 = A*x + B*y + C, where A = 2*cx, B = 2*cy, C = r^2 - cx^2 - cy^2
    const int n = static_cast<int>(points.size());
    Eigen::MatrixXd M(n, 3);
    Eigen::VectorXd b(n);

    for (int i = 0; i < n; ++i) {
        const double x = points[i].x();
        const double y = points[i].y();
        M(i, 0) = x;
        M(i, 1) = y;
        M(i, 2) = 1.0;
        b(i) = x * x + y * y;
    }

    const Eigen::Vector3d params = M.colPivHouseholderQr().solve(b);
    if (!params.allFinite()) {
        return result;
    }
    const double cx = params(0) / 2.0;
    const double cy = params(1) / 2.0;
    const double rSquared = params(2) + cx * cx + cy * cy;

    if (!std::isfinite(rSquared) || rSquared <= 0.0) {
        return result;
    }

    const double radius = std::sqrt(rSquared);
    if (radius < 1.0 || radius > 1000.0) {
        return result;
    }

    double sumSqError = 0.0;
    const Eigen::Vector2d center(cx, cy);
    for (const auto& pt : points) {
        const double error = (pt - center).norm() - radius;
        sumSqError += error * error;
    }

    result.valid = true;
    result.center = center;
    result.radius = radius;
    result.error = std::sqrt(sumSqError / static_cast<double>(n));
    return result;
}

void computeTangents(std::vector<CenterlinePoint>& points)
{
    if (points.size() < 2) {
        return;
    }

    for (size_t i = 0; i < points.size(); ++i) {
        Eigen::Vector3d diff;
        if (i == 0) {
            diff = points[i + 1].position - points[i].position;
        } else if (i == points.size() - 1) {
            diff = points[i].position - points[i - 1].position;
        } else {
            diff = points[i + 1].position - points[i - 1].position;
        }
        if (diff.squaredNorm() > 1e-24) {
            points[i].tangent = diff.normalized();
        }
    }
}

void computeCurvatures(std::vector<CenterlinePoint>& points)
{
    if (points.size() < 3) {
        return;
    }

    for (size_t i = 0; i < points.size(); ++i) {
        if (i == 0 || i == points.size() - 1) {
            points[i].curvature = 0.0;
        } else {
            const Eigen::Vector3d dT = points[i + 1].tangent - points[i - 1].tangent;
            const double ds = (points[i + 1].position - points[i - 1].position).norm();
            points[i].curvature = (ds > 1e-6) ? (dT.norm() / ds) : 0.0;
        }
    }
}

void smoothCenterline(std::vector<CenterlinePoint>& points, int smoothingWindow)
{
    if (smoothingWindow <= 1 || points.size() < static_cast<size_t>(smoothingWindow)) {
        return;
    }

    const int halfWindow = smoothingWindow / 2;
    std::vector<Eigen::Vector3d> smoothedPositions(points.size());

    for (size_t i = 0; i < points.size(); ++i) {
        Eigen::Vector3d sum = Eigen::Vector3d::Zero();
        int count = 0;
        for (int j = -halfWindow; j <= halfWindow; ++j) {
            const int idx = static_cast<int>(i) + j;
            if (idx >= 0 && idx < static_cast<int>(points.size())) {
                sum += points[idx].position;
                ++count;
            }
        }
        smoothedPositions[i] = sum / static_cast<double>(count);
    }

    smoothedPositions.front() = points.front().position;
    smoothedPositions.back() = points.back().position;

    for (size_t i = 0; i < points.size(); ++i) {
        points[i].position = smoothedPositions[i];
    }

    computeTangents(points);
    computeCurvatures(points);
}

void detectBends(std::vector<CenterlinePoint>& points,
                 std::vector<int>& bendIndices,
                 double bendCurvatureMin,
                 double bendMergeDistance)
{
    bendIndices.clear();
    if (points.size() < 3) {
        return;
    }

    for (size_t i = 1; i < points.size() - 1; ++i) {
        const double k = points[i].curvature;
        if (k <= bendCurvatureMin) {
            continue;
        }

        const bool isLocalMax = (k >= points[i - 1].curvature) &&
                                (k >= points[i + 1].curvature);
        if (!isLocalMax) {
            continue;
        }

        bool tooClose = false;
        if (!bendIndices.empty()) {
            const int lastBendIdx = bendIndices.back();
            const double dist = (points[i].position - points[lastBendIdx].position).norm();
            if (dist < bendMergeDistance) {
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

} // namespace CenterlineMath
