// libs/TubeCAD.Workspace/src/SandboxRpcSurfaceTools.h
// Layer 2 Surface/Sub-D Wave 1 RPC tools (cad.surface_keepout_check, cad.surface_deviation_map,
// cad.surface_thicken_check, cad.surface_export_step) & catalogs (0% VTK/QtGui, WASM-safe).
#pragma once

#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <cstdint>
#include <functional>

namespace TubeCAD::Workspace::detail {

QJsonArray buildSurfaceToolsListJson();
QJsonArray buildSurfaceDomainOpSchemasJson();

QJsonObject dispatchSandboxSurfaceToolRpc(
    const CadWorkspaceDocument& ws,
    const QString& method,
    const QJsonObject& params,
    bool hostFsRestricted,
    const std::function<bool(const QString&, QString*)>& hostPathValidator,
    const std::function<QString(const QString&)>& hostPathResolver,
    std::uint64_t rpcRequestId,
    QByteArray* outPendingBinary,
    bool* outHandled,
    int* outRpcErrorCode,
    QString* outAppErrorCode,
    QString* outErrorMsg);

} // namespace TubeCAD::Workspace::detail
