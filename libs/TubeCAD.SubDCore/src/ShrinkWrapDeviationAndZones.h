// libs/TubeCAD.SubDCore/src/ShrinkWrapDeviationAndZones.h
// Private Layer 1 companion helpers for ShrinkWrapSolver: Pin/Free-Pull weights, smoothFitRatio & SignedDeviationMap.
#pragma once

#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include "ShrinkWrapHelpers.h"

#include <Eigen/Core>

#include <vector>

namespace TubeCAD::SubDCore::Detail {

struct EffectiveShrinkWeights {
    double wThinPlate = 0.04;
    double wBoundaryFairing = 0.25;
};

struct SampleZoneClassification {
    std::vector<double> sampleWeights; // 0.0 for Free-Pull, opts.pinWeight (2.0) for Pin, 1.0 for Normal
    std::vector<bool> isFreePullSample;
    std::vector<bool> isPinnedSample;
    std::vector<bool> isInteriorFreePullVert; // free-pull vertex with no non-free-pull neighbor (or anchor mask)
};

EffectiveShrinkWeights resolveEffectiveShrinkWeights(const ShrinkWrapOptions& opts) noexcept;

SampleZoneClassification classifySampleZones(const SubDCage& cage,
                                             const std::vector<SampleSpec>& samples,
                                             const ShrinkWrapOptions& opts);

SignedDeviationMap computeSignedDeviationMap(const SubDCage& cage,
                                             const std::vector<SampleSpec>& samples,
                                             const Scan::ScanBvh& targetBvh,
                                             const PointSpatialHash& holeHash,
                                             const ShrinkWrapOptions& opts,
                                             double normalSign);

} // namespace TubeCAD::SubDCore::Detail
