// libs/TubeCAD.Workspace/src/VerifierLoopTubeV2Oracles.h
// Internal Layer 2 AI Co-Pilot v2 DFM Oracles: SHS/RHS Box-Cope, EndCap DXF/Proximity, Cut-List & DEC-SC-004 (WASM-safe).
#pragma once

#include "VerifierLoopInternal.h"

namespace TubeCAD::Workspace::detail {

bool isBoxSectionJunction(const TubeCore::TubeFrameMember& branch,
                          const TubeCore::TubeFrameMember& header);

bool hasRealBoxTubeClash(const TubeCore::TubeFrameMember& branch,
                         const TubeCore::TubeFrameMember& header);

double evaluateEndCapAndCutListOracles(
    const CadWorkspaceDocument& ws,
    const std::vector<Model::SolidBodyRecord>& activeBodies,
    const std::vector<const TubeCore::TubeFrameMember*>& visibleTubes,
    SandboxVerifyReport& rep);

} // namespace TubeCAD::Workspace::detail
