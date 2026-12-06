#pragma once

/**
 * @file PclBridge.h
 * @brief VTK-free Eigen point-with-normal structures, region-query interface, and utilities
 */

#include <Eigen/Core>

#include <vector>

/**
 * @brief Point with 3D position and surface normal
 */
struct PointWithNormal {
    Eigen::Vector3f position;
    Eigen::Vector3f normal;
};

/**
 * @brief Pure-core spatial region query interface implemented by Layer-3 VTK bridge
 */
class IPointCloudRegionProvider {
public:
    virtual ~IPointCloudRegionProvider() = default;

    virtual bool isReady() const = 0;

    virtual int extractRegion(const Eigen::Vector3f& center, float radius,
                              std::vector<PointWithNormal>& outPoints) = 0;
};

namespace PointCloudMath {

/**
 * @brief Compute arithmetic centroid of a point set (Zero if empty)
 */
Eigen::Vector3f computeCentroid(const std::vector<PointWithNormal>& points);

/**
 * @brief Normalize all surface normals in-place (defaults near-zero normals to +Z)
 */
void normalizeNormals(std::vector<PointWithNormal>& points);

} // namespace PointCloudMath
