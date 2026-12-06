// libs/TubeCAD.Workspace/src/SandboxRpcSheetMetalTools.h
// Layer 2 Sheet Metal Wave 3 RPC tools (cad.sheet_dfm, cad.sheet_bend_table, cad.export_sheet_dxf),
// catalogs & TCMS 3D bend/etch overlay segments (0% VTK/QtGui, WASM-safe).
#pragma once

#include "WebSceneTessellatorInternal.h"

#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/TcmsFormatV1.h>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <cstdint>
#include <functional>
#include <vector>

namespace TubeCAD::Workspace::detail {

QJsonArray buildSheetMetalToolsListJson();
QJsonArray buildSheetMetalDomainOpSchemasJson();
QJsonArray buildSheetMetalRuleCatalogJson();

QJsonObject executeCadSheetDfmRpc(const CadWorkspaceDocument& ws,
                                  const QJsonObject& params,
                                  int* outRpcErrorCode,
                                  QString* outAppErrorCode,
                                  QString* outErrorMsg);

QJsonObject executeCadSheetBendTableRpc(const CadWorkspaceDocument& ws,
                                        const QJsonObject& params,
                                        int* outRpcErrorCode,
                                        QString* outAppErrorCode,
                                        QString* outErrorMsg);

QJsonObject executeCadExportSheetDxfRpc(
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

void appendSheetMetalTcmsOverlayEdges(const CadWorkspaceDocument& ws,
                                      StringPoolBuilder& strPool,
                                      const std::vector<TcmsEntityRecord>& entityRecs,
                                      std::vector<TcmsEdgeSlotRecord>& ioEdgeSlots,
                                      std::vector<float>& ioSegPositions,
                                      std::vector<std::uint32_t>& ioSegToEdgeSlot,
                                      SceneBoundsAccumulator* outBounds);

} // namespace TubeCAD::Workspace::detail
