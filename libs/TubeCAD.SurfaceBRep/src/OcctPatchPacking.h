// libs/TubeCAD.SurfaceBRep/src/OcctPatchPacking.h
// Private Layer 2 helper: Direct C2 rectangular M x N regular patch packer.
#pragma once

#include <TubeCAD/SubDCore/ISubDEvaluator.h>

#include <Eigen/Core>

#include <cstdint>
#include <vector>

namespace TubeCAD::SurfaceBRep::Detail {

struct PackedRegularBlock {
    int numSpansU = 1;
    int numSpansV = 1;
    // Uniform cubic B-Spline poles, size = (numSpansV + 3) * (numSpansU + 3), row-major [v][u]
    std::vector<Eigen::Vector3d> uniformPolesRowMajor;
    // Per-span outer flags (bottom/top have size numSpansU, right/left have size numSpansV)
    std::vector<bool> bottomTransition;
    std::vector<bool> rightTransition;
    std::vector<bool> topTransition;
    std::vector<bool> leftTransition;
    std::vector<bool> bottomOpen;
    std::vector<bool> rightOpen;
    std::vector<bool> topOpen;
    std::vector<bool> leftOpen;
    std::vector<int> memberPatchIndices;
    int groupTag = 0;
    std::vector<int> baseFaceIds;
    bool isRegular = true;
};

struct PackingOutput {
    std::vector<PackedRegularBlock> blocks;
    int regularPatchCount = 0;
    int irregularPatchCount = 0;
};

PackingOutput packRegularPatches(const std::vector<SubDCore::BSplinePatchData>& patches,
                                 bool enablePacking);

} // namespace TubeCAD::SurfaceBRep::Detail
