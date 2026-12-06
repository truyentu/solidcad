// libs/TubeCAD.SubDCore/src/SubDCageThickenerHelpers.h
// Private Layer 1 companion helpers for SubDCageThickener: Mold Clearance Offset, RimProfile,
// composite packedGroup preservation, unconditional edgeBoundaryTag & clamped vertex diagnostics.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>

#include <Eigen/Core>

#include <unordered_map>
#include <vector>

namespace TubeCAD::SubDCore::Detail {

struct ResolvedRimConfig {
    bool flatRim = true;
    double rimCreaseSharpness = 2.5;
};

ResolvedRimConfig resolveRimConfig(const ThickenOptions& opts) noexcept;

// Computes base skin vertices shifted by moldClearanceOffsetMm along unit normals:
//   V_base[i] = V[i] + m * vNormals[i]
// so the subsequent opposite-skin offset from V_base preserves exact wall thickness t.
std::vector<Eigen::Vector3d> computeMoldOffsetBaseVertices(
    const std::vector<Eigen::Vector3d>& origVerts,
    const std::vector<Eigen::Vector3d>& vNormals,
    double moldClearanceOffsetMm);

// Assembles closed manifold SubDCage with composite packedGroup = (skinLayer << 16) | (userRegion & 0xFFFF),
// unconditional edgeBoundaryTag along rim loops (even when rimCrease == 0), and per-vertex thickness stats.
void assembleThickenedCageAndDiagnostics(
    const SubDCage& openCage,
    const std::unordered_map<uint64_t, CageEdgeIncidence>& edgeMap,
    const std::vector<bool>& isBdy,
    const std::vector<Eigen::Vector3d>& baseVerts,
    const std::vector<Eigen::Vector3d>& vNormals,
    const std::vector<Eigen::Vector3d>& offsets,
    const std::vector<double>& alpha,
    const ThickenOptions& opts,
    const ResolvedRimConfig& rimCfg,
    SubDCage& outClosed,
    ThickenResult& ioResult);

} // namespace TubeCAD::SubDCore::Detail
