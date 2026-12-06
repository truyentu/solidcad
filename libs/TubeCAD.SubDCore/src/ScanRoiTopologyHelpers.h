// libs/TubeCAD.SubDCore/src/ScanRoiTopologyHelpers.h
// Private Layer 1 topology helpers for ScanRoiMeshCleaner (pinch splitting, boundary loops, compaction).
#pragma once

#include <Eigen/Core>

#include <array>
#include <cstddef>
#include <vector>

namespace TubeCAD::SubDCore::Detail {

struct BoundaryLoopInfo {
    std::vector<int> orderedVerts; // directed along missing twin (consistent hole-fill winding)
    double perimeterMm = 0.0;
};

size_t splitPinchVerticesInPlace(std::vector<Eigen::Vector3d>& V,
                                 std::vector<std::array<int, 3>>& T);

size_t countPinchVertices(size_t nV, const std::vector<std::array<int, 3>>& T);

std::vector<BoundaryLoopInfo> extractDirectedBoundaryLoops(
    const std::vector<Eigen::Vector3d>& V,
    const std::vector<std::array<int, 3>>& T,
    size_t& outBoundaryEdgeCount);

void compactTriMeshVertices(std::vector<Eigen::Vector3d>& V,
                            std::vector<std::array<int, 3>>& T);

} // namespace TubeCAD::SubDCore::Detail
