// libs/TubeCAD.SubDCore/src/OpenSubdivRefinerHelpers.h
// Private Layer 1 OpenSubdiv TopologyRefiner builder and uniform-subdivision helper.
#pragma once

#include <TubeCAD/SubDCore/ISubDEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include <opensubdiv/far/topologyRefiner.h>

#include <memory>
#include <string>

namespace TubeCAD::SubDCore::Detail {

std::unique_ptr<OpenSubdiv::Far::TopologyRefiner> buildTopologyRefiner(
    const SubDCage& cage,
    BoundaryInterpolation boundaryMode,
    std::string* errorOut);

bool subdivideUniformOnceImpl(const SubDCage& cage,
                              BoundaryInterpolation boundaryMode,
                              SubDCage& outSubdivided,
                              std::string* errorOut);

} // namespace TubeCAD::SubDCore::Detail
