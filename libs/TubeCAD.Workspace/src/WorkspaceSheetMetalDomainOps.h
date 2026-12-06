// libs/TubeCAD.Workspace/src/WorkspaceSheetMetalDomainOps.h
// Internal Layer 2 reversible Sheet Metal WorkspaceDomainOp executor & geometric digest (ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Model/Parametric/ParamTypes.h>

#include <QCryptographicHash>
#include <QJsonObject>
#include <QString>

namespace TubeCAD::Workspace {
class CadWorkspaceDocument;
}

namespace TubeCAD::Workspace::detail {

void appendSheetMetalDomainDigest(QCryptographicHash& sha, const CadWorkspaceDocument& ws);

bool executeSheetMetalDomainOp(CadWorkspaceDocument& ws,
                               const QString& domainTypeId,
                               const QString& name,
                               Model::ParamBag& bag,
                               QString* errorOut);

} // namespace TubeCAD::Workspace::detail
