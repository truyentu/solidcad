// libs/TubeCAD.Workspace/src/LocalIpcCadTools.cpp
// Desktop-only (NOT EMSCRIPTEN) LocalIpcBridge helpers: tools/list, cad.measure, cad.cut_list_bom, cad.export_shop_pack.
#include "LocalIpcCadTools.h"
#include "SandboxRpcCadTools.h"

#include <QJsonArray>

namespace TubeCAD::Workspace::detail {

VerifyOptions parseLocalIpcVerifyOptsJson(const QJsonObject& obj)
{
    VerifyOptions o;
    if (obj.contains(QStringLiteral("expectFlatPlate"))) o.expectFlatPlate = obj.value(QStringLiteral("expectFlatPlate")).toBool();
    if (obj.contains(QStringLiteral("checkStlClearance"))) o.checkStlClearance = obj.value(QStringLiteral("checkStlClearance")).toBool(true);
    if (obj.contains(QStringLiteral("minRequiredStlClearanceMm"))) o.minRequiredStlClearanceMm = obj.value(QStringLiteral("minRequiredStlClearanceMm")).toDouble(-0.05);
    if (obj.contains(QStringLiteral("stlSampleStepMm"))) o.stlSampleStepMm = obj.value(QStringLiteral("stlSampleStepMm")).toDouble(6.0);
    if (obj.contains(QStringLiteral("maxAllowedTigBlockedPoints"))) o.maxAllowedTigBlockedPoints = obj.value(QStringLiteral("maxAllowedTigBlockedPoints")).toInt(4);
    if (obj.contains(QStringLiteral("expectedTargetVolumeMm3"))) o.expectedTargetVolumeMm3 = obj.value(QStringLiteral("expectedTargetVolumeMm3")).toDouble(0.0);
    if (obj.contains(QStringLiteral("visualOutputDir"))) o.visualOutputDir = obj.value(QStringLiteral("visualOutputDir")).toString();
    const QJsonObject rb = obj.value(QStringLiteral("roiBoxMm")).toObject();
    const QJsonArray mn = rb.value(QStringLiteral("min")).toArray(), mx = rb.value(QStringLiteral("max")).toArray();
    if (mn.size() == 3 && mx.size() == 3) {
        o.hasRoiBox = true;
        o.roiMinMm = {mn[0].toDouble(), mn[1].toDouble(), mn[2].toDouble()};
        o.roiMaxMm = {mx[0].toDouble(), mx[1].toDouble(), mx[2].toDouble()};
    }
    for (const QJsonValue& fv : obj.value(QStringLiteral("focusHandles")).toArray()) {
        if (const QString h = fv.toString().trimmed(); !h.isEmpty()) o.focusHandles.append(h);
    }
    return o;
}

QJsonObject buildLocalIpcToolsList()
{
    auto makeTool = [](const QString& name, const QString& desc) {
        return QJsonObject{
            {QStringLiteral("name"), name},
            {QStringLiteral("description"), desc},
            {QStringLiteral("inputSchema"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}}}
        };
    };
    QJsonArray tools{
        makeTool(QStringLiteral("workspace.capture_snapshot"), QStringLiteral("Capture 4-tier live CadContextSnapshot + activeUserSelection + lastMeasureResult.")),
        makeTool(QStringLiteral("scan.query_analytic"), QStringLiteral("Run analytic primitive query on live STL scan.")),
        makeTool(QStringLiteral("sandbox.verify_candidate"), QStringLiteral("Verify a candidate CadTransaction in isolated fork across geometry & DFM oracles.")),
        makeTool(QStringLiteral("workspace.stage_or_commit"), QStringLiteral("Stage GhostPreview or CommitUndoable CadTransaction into live TubeCAD.exe."))
    };
    for (const QJsonValue& tv : buildCopilotV2ToolsListJson()) tools.append(tv);
    return QJsonObject{{QStringLiteral("tools"), tools}};
}

QJsonObject dispatchLocalIpcCadTool(const CadWorkspaceDocument& ws,
                                    const QString& method,
                                    const QJsonObject& params,
                                    bool* outHandled,
                                    int* outErrorCode,
                                    QString* outErrorMsg)
{
    QString appErr;
    return dispatchSandboxCadToolRpc(
        ws, method, params, /*hostFsRestricted=*/false, nullptr, nullptr,
        0ULL, nullptr, outHandled, outErrorCode, &appErr, outErrorMsg);
}

} // namespace TubeCAD::Workspace::detail
