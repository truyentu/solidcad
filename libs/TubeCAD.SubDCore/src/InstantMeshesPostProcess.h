// libs/TubeCAD.SubDCore/src/InstantMeshesPostProcess.h
// Private Layer 1 topology cleanup helpers for extracted quad cages (pinch split, doublet collapse, hole patch).

#pragma once

#include <Eigen/Core>

#include <vector>

namespace TubeCAD::SubDCore::Detail {

Eigen::Vector3d computePolyNormal(const std::vector<Eigen::Vector3d>& verts,
                                  const std::vector<int>& face);

void isolateLargestManifoldAndCompact(std::vector<Eigen::Vector3d>& verts,
                                      std::vector<std::vector<int>>& faces,
                                      std::vector<int>& outOrigVertIds);

void orientSplitPinchesAndCollapseDoublets(std::vector<Eigen::Vector3d>& verts,
                                           std::vector<std::vector<int>>& faces,
                                           std::vector<int>& origVertIds);

int patchSmallInternalHoles(std::vector<Eigen::Vector3d>& verts,
                            std::vector<std::vector<int>>& faces,
                            std::vector<int>& origVertIds,
                            int maxHoleEdges,
                            bool pureQuad);

} // namespace TubeCAD::SubDCore::Detail
