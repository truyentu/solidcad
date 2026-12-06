/**
 * @file PclBridge.cpp
 * @brief VTK-free pure-Eigen point cloud helper implementations
 */

#include "PclBridge.h"

#include <cmath>

namespace PointCloudMath {

Eigen::Vector3f computeCentroid(const std::vector<PointWithNormal>& points)
{
    if (points.empty()) {
        return Eigen::Vector3f::Zero();
    }

    Eigen::Vector3d sum = Eigen::Vector3d::Zero();
    for (const auto& pt : points) {
        sum += pt.position.cast<double>();
    }
    return (sum / static_cast<double>(points.size())).cast<float>();
}

void normalizeNormals(std::vector<PointWithNormal>& points)
{
    for (auto& pt : points) {
        const float normSq = pt.normal.squaredNorm();
        if (normSq > 1e-12f) {
            pt.normal /= std::sqrt(normSq);
        } else {
            pt.normal = Eigen::Vector3f(0.0f, 0.0f, 1.0f);
        }
    }
}

} // namespace PointCloudMath
