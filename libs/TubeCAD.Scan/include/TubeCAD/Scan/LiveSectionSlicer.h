// libs/TubeCAD.Scan/include/TubeCAD/Scan/LiveSectionSlicer.h
// Layer 1 pure C++17 + Eigen3 BVH-accelerated live plane section slicer (ZERO VTK/Qt/OCCT).
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>

#include <Eigen/Core>

#include <cstddef>
#include <vector>

namespace TubeCAD::Scan {

/**
 * @brief A contiguous 3D/2D polyline extracted by slicing an ImmutableRawMesh with a plane.
 *
 * When closed == true, vertices are distinct [p0..p_{n-1}] with an implicit closing edge p_{n-1} -> p0.
 * Every points2D[i] = ((points3D[i] - planeOrigin).dot(uAxis), (points3D[i] - planeOrigin).dot(vAxis)).
 */
struct SectionPolyline {
    std::vector<Eigen::Vector3d> points3D;
    std::vector<Eigen::Vector2d> points2D;
    bool closed = false;
};

struct LiveSectionResult {
    bool valid = false;
    Eigen::Vector3d planeOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d planeNormal = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d uAxis = Eigen::Vector3d::UnitX();
    Eigen::Vector3d vAxis = Eigen::Vector3d::UnitY();
    std::vector<SectionPolyline> polylines;
    size_t rawSegmentCount = 0ULL;
    double buildTimeMs = 0.0;
};

/**
 * @brief Slices an ImmutableRawMesh with an arbitrary 3D plane using ScanBvh::queryPlane.
 *
 * Only BVH branches straddling the plane (and passing optional cropBox/hiddenFlags filter)
 * are visited. Raw triangle-plane crossing segments are stitched in O(S) time via an
 * adaptive quantized endpoint spatial hash into contiguous open/closed polylines.
 */
LiveSectionResult sliceMeshWithPlane(const ImmutableRawMesh& mesh,
                                     const ScanBvh& bvh,
                                     const Eigen::Vector3d& planeOrigin,
                                     const Eigen::Vector3d& planeNormal,
                                     const ScanBvh::QueryFilter* filter = nullptr,
                                     const Eigen::Vector3d* preferredUAxis = nullptr);

} // namespace TubeCAD::Scan
