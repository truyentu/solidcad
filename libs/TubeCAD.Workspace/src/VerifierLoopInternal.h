// libs/TubeCAD.Workspace/src/VerifierLoopInternal.h
#pragma once

#include <TubeCAD/Model/Documents/BodyRegistry.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <TopoDS_Shape.hxx>
#include <vector>

namespace TubeCAD::Workspace::detail {

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
constexpr Standard_Boolean kOcctRunParallel = Standard_False;
#else
constexpr Standard_Boolean kOcctRunParallel = Standard_True;
#endif

void appendVerifyDiag(SandboxVerifyReport& rep,
                      const QString& severity,
                      const QString& code,
                      const QString& src,
                      const QString& msg,
                      QJsonObject details = {});

double evaluateAllShopFloorDfmOracles(
    const CadWorkspaceDocument& ws,
    const VerifyOptions& opts,
    const std::vector<Model::SolidBodyRecord>& activeBodies,
    const std::vector<const TubeCore::TubeFrameMember*>& visibleTubes,
    const std::vector<TopoDS_Shape>& allCandidateShapes,
    SandboxVerifyReport& rep);

} // namespace TubeCAD::Workspace::detail
