// libs/TubeCAD.Workspace/src/BRepHandleResolverV2Ops.h
// Internal Layer 2 Stage B-2/B-3/B-4 handle resolution helpers (ObjectIdList, FaceLoop, FullRound, FaceMate, UpToBody, Tube Combine, WorkspaceDomainOp).
#pragma once

#include <TubeCAD/Model/Parametric/ParamTypes.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QString>

#include <unordered_map>

namespace TubeCAD::Workspace::detail {

bool encodeShapeToInlineBrepZ(const TopoDS_Shape& shape, QString& outBase64);

bool bagHasUnresolvedHandlesV2(const Model::ParamBag& bag, bool isWorkspaceDomainOp);

bool resolveParamBagV2PrePass(Model::ParamBag& bag,
                              const BRepTopologyReport& topoReport,
                              const CadWorkspaceDocument& ws,
                              bool isWorkspaceDomainOp,
                              QString* errorOut,
                              const std::unordered_map<int, int>* symbolicIdMap = nullptr);

bool resolveParamBagV2PostPass(Model::ParamBag& bag,
                               const BRepTopologyReport& topoReport,
                               const CadWorkspaceDocument& ws,
                               QString* errorOut);

} // namespace TubeCAD::Workspace::detail
