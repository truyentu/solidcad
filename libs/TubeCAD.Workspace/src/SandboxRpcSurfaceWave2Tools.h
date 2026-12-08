// libs/TubeCAD.Workspace/src/SandboxRpcSurfaceWave2Tools.h
// Layer 2 Surface/Sub-D Wave 2 RPC tools (LOD, Dimensions, 3D Curve, Power Shell) & 11 op schemas (0% VTK/QtGui).
#pragma once

#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace TubeCAD::Workspace::detail {

void appendSurfaceWave2ToolsListJson(QJsonArray& ioTools);
void appendSurfaceWave2DomainOpSchemasJson(QJsonArray& ioSchemas);

QJsonObject dispatchSandboxSurfaceWave2ToolRpc(
    const CadWorkspaceDocument& ws,
    const QString& method,
    const QJsonObject& params,
    bool* outHandled,
    int* outRpcErrorCode,
    QString* outAppErrorCode,
    QString* outErrorMsg);

} // namespace TubeCAD::Workspace::detail
