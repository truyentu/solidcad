// libs/TubeCAD.Workspace/src/WorkspaceSheetMetalWebExtOps.h
// Layer 2 Web-P4 Sheet Metal RAM extensions: sheet.convert_solid & RAM sheet.unfold_step (ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Model/Parametric/ParamTypes.h>

#include <QString>

namespace TubeCAD::Workspace {
class CadWorkspaceDocument;
}

namespace TubeCAD::Workspace::detail {

bool executeSheetMetalWebExtDomainOp(CadWorkspaceDocument& ws,
                                     const QString& domainTypeId,
                                     const QString& name,
                                     Model::ParamBag& bag,
                                     QString* errorOut,
                                     bool& outHandled);

} // namespace TubeCAD::Workspace::detail
