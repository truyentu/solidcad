// libs/TubeCAD.Workspace/src/SandboxRpcWebP4Bridge.h
// Layer 2 Web-P4 non-mutating interactive RPC bridge: cad.sheet_fold_sim & cad.surface_get_cage (ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include <cstdint>

namespace TubeCAD::Workspace::detail {

QJsonObject dispatchSandboxWebP4Rpc(const CadWorkspaceDocument& ws,
                                    const QString& method,
                                    const QJsonObject& params,
                                    std::uint64_t rpcRequestId,
                                    QByteArray* outPendingBinary,
                                    int* outRpcErrorCode,
                                    QString* outAppErrorCode,
                                    QString* outErrorMsg);

} // namespace TubeCAD::Workspace::detail
