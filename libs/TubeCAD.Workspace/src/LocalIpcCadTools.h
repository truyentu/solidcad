// libs/TubeCAD.Workspace/src/LocalIpcCadTools.h
// Desktop-only (NOT EMSCRIPTEN) LocalIpcBridge helpers: tools/list, cad.measure, cad.cut_list_bom, cad.export_shop_pack.
#pragma once

#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <QJsonObject>
#include <QString>

namespace TubeCAD::Workspace::detail {

VerifyOptions parseLocalIpcVerifyOptsJson(const QJsonObject& obj);

QJsonObject buildLocalIpcToolsList();

QJsonObject dispatchLocalIpcCadTool(const CadWorkspaceDocument& ws,
                                    const QString& method,
                                    const QJsonObject& params,
                                    bool* outHandled,
                                    int* outErrorCode,
                                    QString* outErrorMsg);

} // namespace TubeCAD::Workspace::detail
