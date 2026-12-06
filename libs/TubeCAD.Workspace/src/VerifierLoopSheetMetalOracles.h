// libs/TubeCAD.Workspace/src/VerifierLoopSheetMetalOracles.h
// Internal Layer 2 VerifierLoop Sheet Metal B-Rep & 4-Rule Press-Brake DFM Oracles (ZERO VTK/QtGui).
#pragma once

#include "VerifierLoopInternal.h"

namespace TubeCAD::Workspace::detail {

// Collects Sheet Metal folded shapes into candidate shapes & updates volume/health diagnostics.
bool inspectSheetMetalBRepHealth(
    const CadWorkspaceDocument& ws,
    std::vector<TopoDS_Shape>& inoutCandidateShapes,
    SandboxVerifyReport& rep);

// Evaluates 4-Rule PressBrakeDfmEngine on every SheetMetalPart in ws, returning DFM penalty.
double evaluateSheetMetalPressBrakeOracles(
    const CadWorkspaceDocument& ws,
    SandboxVerifyReport& rep);

} // namespace TubeCAD::Workspace::detail
