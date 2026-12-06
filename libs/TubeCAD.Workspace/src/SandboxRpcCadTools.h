// libs/TubeCAD.Workspace/src/SandboxRpcCadTools.h
// Layer 2 shared AI Co-Pilot v2 MCP/RPC tools: cad.measure, cad.cut_list_bom, cad.export_shop_pack (WASM-safe).
#pragma once

#include <TubeCAD/Model/Analysis/UniversalMeasureEngine.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <cstdint>
#include <functional>

namespace TubeCAD::Workspace::detail {

QJsonArray buildCopilotV2ToolsListJson();
QJsonArray buildCopilotV2DomainOpSchemasJson();
QJsonObject measureResultToJson(const Model::MeasureResult& r);

QJsonObject executeCadMeasureRpc(const CadWorkspaceDocument& ws,
                                 const QJsonObject& params,
                                 int* outRpcErrorCode,
                                 QString* outAppErrorCode,
                                 QString* outErrorMsg);

QJsonObject executeCadCutListBomRpc(const CadWorkspaceDocument& ws,
                                    const QJsonObject& params);

QJsonObject executeCadExportShopPackRpc(
    const CadWorkspaceDocument& ws,
    const QJsonObject& params,
    bool hostFsRestricted,
    const std::function<bool(const QString&, QString*)>& hostPathValidator,
    const std::function<QString(const QString&)>& hostPathResolver,
    std::uint64_t rpcRequestId,
    QByteArray* outPendingBinary,
    int* outRpcErrorCode,
    QString* outAppErrorCode,
    QString* outErrorMsg);

QJsonObject dispatchSandboxCadToolRpc(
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
