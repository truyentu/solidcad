// libs/TubeCAD.Workspace/src/WorkspaceSurfaceInteractiveOps.h
// Layer 2 Web-P4 interactive Sub-D cage editing domain op (surface.subd_cage_edit, ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>

#include <QString>

#include <vector>

namespace TubeCAD::Workspace {
class CadWorkspaceDocument;
}

namespace TubeCAD::Workspace::detail {

bool executeSurfaceInteractiveDomainOp(CadWorkspaceDocument& ws,
                                       const QString& domainTypeId,
                                       const QString& name,
                                       Model::ParamBag& bag,
                                       std::vector<int>& outCreatedPartFeatureIds,
                                       QString* errorOut,
                                       bool& outHandled);

} // namespace TubeCAD::Workspace::detail
