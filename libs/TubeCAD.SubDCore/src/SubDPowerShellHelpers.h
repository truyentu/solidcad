// libs/TubeCAD.SubDCore/src/SubDPowerShellHelpers.h
// Private Layer 1 companion helpers for SubDPowerShellOps:
// Multi-face piercing, variable thickness slope smoothing, non-local BVH clearance & Auto-Relief.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDPowerShellOps.h>

#include <Eigen/Core>

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore::Detail {

struct PowerShellTriBvh {
    std::shared_ptr<const Scan::ScanBvh> bvh;
    std::vector<std::array<int, 3>> triVerts;
    std::vector<std::array<Eigen::Vector3d, 3>> triPts;
};

Eigen::Vector3d psFaceNewellNormal(const std::vector<Eigen::Vector3d>& verts,
                                   const std::vector<int>& face) noexcept;

PowerShellTriBvh buildPowerShellBaseTriBvh(const SubDCage& cage,
                                           const std::vector<Eigen::Vector3d>& verts);

double queryPowerShellNonLocalClearance(const PowerShellTriBvh& triBvh,
                                        size_t vi,
                                        const Eigen::Vector3d& q,
                                        double searchRadiusMm,
                                        const std::vector<std::vector<int>>& adj);

bool pierceFacesAndCompact(const SubDCage& input,
                           const std::vector<int>& openFaceIndices,
                           const std::unordered_map<int, double>& inFaceThickness,
                           SubDCage& outWork,
                           std::unordered_map<int, double>& outFaceThickness,
                           int& outPiercedCount,
                           std::string& outErr);

void computeSmoothedVertexThickness(const SubDCage& workCage,
                                    const std::unordered_map<uint64_t, CageEdgeIncidence>& edgeMap,
                                    const PowerShellOptions& opts,
                                    const std::unordered_map<int, double>& workFaceThick,
                                    std::vector<double>& outTVert,
                                    std::vector<std::unordered_set<int>>& outVertRegions,
                                    double& outMaxSlopeMm);

using ClosedSafeCheckFn = std::function<bool(const std::vector<Eigen::Vector3d>& innerPts,
                                             std::unordered_set<int>& outCollidingBaseVerts)>;

int runPinchAutoRelief(const SubDCage& workCage,
                       const std::vector<Eigen::Vector3d>& baseVerts,
                       const std::vector<Eigen::Vector3d>& vNormals,
                       const std::vector<Eigen::Vector3d>& outerFaceN,
                       const std::vector<double>& tVert,
                       const std::vector<bool>& isBdy,
                       const std::vector<std::vector<int>>& adj,
                       const std::vector<std::vector<int>>& bdyAdj,
                       const std::vector<std::vector<int>>& vertFaces,
                       const PowerShellTriBvh& triBvh,
                       const PowerShellOptions& opts,
                       const ClosedSafeCheckFn& checkClosedSafe,
                       std::vector<Eigen::Vector3d>& ioInnerPts);

} // namespace TubeCAD::SubDCore::Detail
