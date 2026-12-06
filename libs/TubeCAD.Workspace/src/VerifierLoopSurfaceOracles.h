// libs/TubeCAD.Workspace/src/VerifierLoopSurfaceOracles.h
// Internal Layer 2 VerifierLoop Surface / Sub-D Oracles (5 Oracles: KeepOut, OuterSkinUntouched,
// SubDSelfIntersect, DraftUndercut, SurfaceBRepValid; ZERO VTK/QtGui).
#pragma once

#include "VerifierLoopInternal.h"

namespace TubeCAD::Workspace::detail {

// Oracle 1: Validates open BodyKind::SurfaceShell bodies (TopAbs_SHELL + BRepCheck + positive area).
bool inspectSurfaceShellBodyHealth(
    const Model::SolidBodyRecord& body,
    std::vector<TopoDS_Shape>& inoutCandidateShapes,
    SandboxVerifyReport& rep);

// Oracles 2-5: SubDSelfIntersect, OuterSkinUntouched, DraftUndercut, KeepOut (returns DFM penalty).
double evaluateSurfaceDomainOracles(
    const CadWorkspaceDocument& ws,
    SandboxVerifyReport& rep);

} // namespace TubeCAD::Workspace::detail
