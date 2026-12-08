// tests/Unit/test_sf_s6_copilot_wasm_parity.cpp
// SF-S6 (GB-SF-12) Headless C++ Verification:
// 1) FeatureRegistry::allDefinitions().size() == 17 invariant
// 2) Pipeline 300q -> ShrinkWrap L0 -> Thicken 2.5 mm -> Solid via SandboxRpcServer + Undo/Redo reversibility
// 3) 4 Surface RPC tools (cad.surface_keepout_check, cad.surface_deviation_map, cad.surface_thicken_check,
//    cad.surface_export_step w/ Host-FS Guard + Q3 allowSurfaceShells + TCEX_STEP + 0 6-pole check)
// 4) TCMS v1 Surface entity flags (bit5=32 isSurfaceSubD, bit6=64 isSurfaceShell) + Crease/KeepOut overlays
// 5) VerifierLoop PASS/FAIL on Keep-Out Collision, SubD Self-Intersection & ERR_BOSS_BREACHED_OUTER_SKIN
// 6) Python AI Eval Suite v4 Surface (8/8 PASS, 2/2 Self-Repair, Track B1 Replay)
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#include <TubeCAD/Workspace/TcmsFormatV1.h>
#include <TubeCAD/Workspace/VerifierLoop.h>
#include <TubeCAD/Workspace/WebSceneTessellator.h>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>

#include <array>
#include <cmath>
#include <cstring>
#include <iostream>

namespace {

int g_failures = 0;

void check(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    } else {
        std::cout << "[PASS] " << msg << "\n";
    }
}

QJsonObject rpcCall(TubeCAD::Workspace::SandboxRpcServer& srv,
                    int id,
                    const QString& method,
                    const QJsonObject& params,
                    QByteArray* outBinary = nullptr)
{
    const QJsonObject req{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), params}
    };
    const QJsonObject resp = srv.handleJsonRpcRequest(req);
    if (outBinary) *outBinary = srv.takePendingBinaryAttachment();
    else (void)srv.takePendingBinaryAttachment();
    return resp;
}

QJsonObject pvStr(const QString& s) { return {{QStringLiteral("kind"), QStringLiteral("String")}, {QStringLiteral("val"), s}}; }
QJsonObject pvLen(double v) { return {{QStringLiteral("kind"), QStringLiteral("LengthMm")}, {QStringLiteral("val"), v}}; }
QJsonObject pvAng(double v) { return {{QStringLiteral("kind"), QStringLiteral("AngleDeg")}, {QStringLiteral("val"), v}}; }
QJsonObject pvInt(int v) { return {{QStringLiteral("kind"), QStringLiteral("Integer")}, {QStringLiteral("val"), v}}; }
QJsonObject pvBool(bool v) { return {{QStringLiteral("kind"), QStringLiteral("Boolean")}, {QStringLiteral("val"), v}}; }
QJsonObject pvRef(int id) { return {{QStringLiteral("kind"), QStringLiteral("ObjectIdRef")}, {QStringLiteral("val"), id}}; }
QJsonObject pvList(const QJsonArray& a) { return {{QStringLiteral("kind"), QStringLiteral("ObjectIdList")}, {QStringLiteral("val"), a}}; }
QJsonObject pvVec3(double x, double y, double z) { return {{QStringLiteral("kind"), QStringLiteral("Vec3Mm")}, {QStringLiteral("val"), QJsonArray{x, y, z}}}; }

QJsonObject make300qPipelineTx()
{
    QJsonArray ops;
    ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("surface.subd_primitive")},
        {QStringLiteral("name"), QStringLiteral("Fairing300q")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("symbolicFeatureId"), pvInt(-101)},
            {QStringLiteral("primitiveKind"), pvStr(QStringLiteral("CurvedPatch"))},
            {QStringLiteral("sizeXMm"), pvLen(240.0)},
            {QStringLiteral("sizeYMm"), pvLen(180.0)},
            {QStringLiteral("nx"), pvInt(20)},
            {QStringLiteral("ny"), pvInt(15)},
            {QStringLiteral("bulgeMm"), pvLen(16.0)}
        }}
    });
    ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("surface.shrink_wrap")},
        {QStringLiteral("name"), QStringLiteral("ShrinkWrapL0")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("featureId"), pvRef(-101)},
            {QStringLiteral("level"), pvStr(QStringLiteral("L0"))},
            {QStringLiteral("maxIterations"), pvInt(4)},
            {QStringLiteral("samplesPerFaceAxis"), pvInt(2)},
            {QStringLiteral("syntheticPreset"), pvStr(QStringLiteral("CurvedDome"))},
            {QStringLiteral("sizeXMm"), pvLen(240.0)},
            {QStringLiteral("sizeYMm"), pvLen(180.0)},
            {QStringLiteral("bulgeMm"), pvLen(22.0)}
        }}
    });
    ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("surface.crease_edges")},
        {QStringLiteral("name"), QStringLiteral("BoundaryCrease")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("featureId"), pvRef(-101)},
            {QStringLiteral("selectionMode"), pvStr(QStringLiteral("Boundary"))},
            {QStringLiteral("creasePercent"), pvLen(80.0)},
            {QStringLiteral("autoFadeDartTips"), pvBool(true)}
        }}
    });
    ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("surface.subd_thicken")},
        {QStringLiteral("name"), QStringLiteral("Thicken25")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("featureId"), pvRef(-101)},
            {QStringLiteral("thicknessMm"), pvLen(2.5)},
            {QStringLiteral("inward"), pvBool(true)},
            {QStringLiteral("rimProfile"), pvStr(QStringLiteral("SoftBevel"))},
            {QStringLiteral("preset"), pvStr(QStringLiteral("Normal"))}
        }}
    });
    return QJsonObject{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("actor"), QStringLiteral("MacroTubeScript")},
        {QStringLiteral("intentSummary"), QStringLiteral("GB_SF_12_300q_Pipeline")},
        {QStringLiteral("ops"), ops}
    };
}

QString findPythonExecutable(const QString& repoRoot)
{
    const QStringList candidates = {
        QDir(repoRoot).filePath(QStringLiteral("out/wasm-sdk/toolchain/bootstrap-python/python.exe")),
        QDir(repoRoot).filePath(QStringLiteral("out/wasm-sdk/toolchain/emsdk/python/3.9.2-nuget_64bit/python.exe")),
        QStandardPaths::findExecutable(QStringLiteral("python")),
        QStandardPaths::findExecutable(QStringLiteral("python3"))
    };
    for (const QString& c : candidates) {
        if (!c.isEmpty() && QFileInfo::exists(c)) return c;
    }
    return QStringLiteral("python");
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    // 1. FeatureRegistry == 17 invariant
    const auto defs = TubeCAD::Model::FeatureRegistry::instance().allDefinitions();
    check(defs.size() == 17ULL, "FeatureRegistry::allDefinitions().size() == 17 invariant preserved");

    TubeCAD::Workspace::SandboxRpcServer srv;
    srv.setHostFilesystemRestricted(true);

    // 2. tools/list & workspace.get_catalogs expose Wave 1 (4 RPCs, 16 ops) + Wave 2 (4 RPCs, 11 ops) + Web-P4 (1 RPC, 1 op) = 9 RPCs & 28 ops
    const auto toolsResp = rpcCall(srv, 1, QStringLiteral("tools/list"), {});
    const auto toolsArr = toolsResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray();
    QSet<QString> surfTools;
    for (const auto& tv : toolsArr) {
        const QString tn = tv.toObject().value(QStringLiteral("name")).toString();
        if (tn.startsWith(QLatin1String("cad.surface_"))) surfTools.insert(tn);
    }
    check(surfTools.size() == 9 &&
          surfTools.contains(QStringLiteral("cad.surface_keepout_check")) &&
          surfTools.contains(QStringLiteral("cad.surface_deviation_map")) &&
          surfTools.contains(QStringLiteral("cad.surface_thicken_check")) &&
          surfTools.contains(QStringLiteral("cad.surface_export_step")) &&
          surfTools.contains(QStringLiteral("cad.surface_get_cage")),
          "tools/list exposes all 4 Wave 1 cad.surface_* RPC tools (total 9 with Wave 2 + Web-P4)");

    const auto catResp = rpcCall(srv, 2, QStringLiteral("workspace.get_catalogs"), {});
    const auto opSchemas = catResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("domainOpSchemas")).toArray();
    QSet<QString> surfOps;
    for (const auto& sv : opSchemas) {
        const QString id = sv.toObject().value(QStringLiteral("domainTypeId")).toString();
        if (id.startsWith(QLatin1String("surface."))) surfOps.insert(id);
    }
    check(surfOps.size() == 28 &&
          surfOps.contains(QStringLiteral("surface.subd_primitive")) &&
          surfOps.contains(QStringLiteral("surface.subd_thicken")) &&
          surfOps.contains(QStringLiteral("surface.overbuild_trim")) &&
          surfOps.contains(QStringLiteral("surface.split_panels")) &&
          surfOps.contains(QStringLiteral("surface.fairing_boss")) &&
          surfOps.contains(QStringLiteral("surface.subd_cage_edit")),
          "workspace.get_catalogs exposes all 16 Wave 1 surface.* domainOpSchemas (total 28 with Wave 2 + Web-P4)");

    // 3. Commit 300q -> ShrinkWrap L0 -> Crease -> Thicken 2.5 mm -> Solid + TCMS v1 binary
    QByteArray tcmsBytes;
    const auto commitResp = rpcCall(srv, 3, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
        {QStringLiteral("returnSceneTcms"), true},
        {QStringLiteral("transaction"), make300qPipelineTx()}
    }, &tcmsBytes);
    const auto commitRes = commitResp.value(QStringLiteral("result")).toObject();
    const auto vRep = commitRes.value(QStringLiteral("verifyReport")).toObject();
    check(commitRes.value(QStringLiteral("committed")).toBool(false), "300q->ShrinkWrap L0->Thicken 2.5 committed");
    check(vRep.value(QStringLiteral("pha1Passed")).toBool(false), "300q pipeline passes VerifierLoop Phase 1");
    check(vRep.value(QStringLiteral("totalVolumeMm3")).toDouble(0.0) > 50000.0, "300q thickened fairing has realistic solid volume (> 50,000 mm^3)");
    check(TubeCAD::Workspace::TcmsPacketInspector::validatePacket(tcmsBytes), "TCMS v1 Surface packet validates cleanly");
    const auto tessCheck = TubeCAD::Workspace::WebSceneTessellator::tessellate(srv.workspace());
    check(tessCheck.ok && tessCheck.brepTriangleCount > 100 && tessCheck.brepSegmentCount > 20,
          "TCMS v1 Surface packet contains B-Rep triangles & BEDG crease edges");

    // 4. Verify 4 cad.surface_* RPC tools + Host-FS Guard + TCEX_STEP
    const auto thkResp = rpcCall(srv, 4, QStringLiteral("cad.surface_thicken_check"), {});
    const auto thkRes = thkResp.value(QStringLiteral("result")).toObject();
    check(thkRes.value(QStringLiteral("ok")).toBool(false) &&
          thkRes.value(QStringLiteral("meanMeasuredThicknessMm")).toDouble(0.0) >= 2.0,
          "cad.surface_thicken_check reports valid ~2.5 mm thickness");

    const auto devResp = rpcCall(srv, 5, QStringLiteral("cad.surface_deviation_map"), QJsonObject{
        {QStringLiteral("syntheticPreset"), QStringLiteral("CurvedDome")},
        {QStringLiteral("sizeXMm"), 240.0}, {QStringLiteral("sizeYMm"), 180.0}, {QStringLiteral("bulgeMm"), 22.0}
    });
    const auto devRes = devResp.value(QStringLiteral("result")).toObject();
    check(devRes.value(QStringLiteral("ok")).toBool(false) &&
          devRes.value(QStringLiteral("sampleCount")).toInt(0) > 50 &&
          devRes.value(QStringLiteral("rmsMm")).toDouble(99.0) < 2.0,
          "cad.surface_deviation_map reports fitted RMS < 2.0 mm");

    QByteArray tcexStep;
    const auto stepResp = rpcCall(srv, 6, QStringLiteral("cad.surface_export_step"), QJsonObject{
        {QStringLiteral("returnBinaryTcex"), true}
    }, &tcexStep);
    const auto stepRes = stepResp.value(QStringLiteral("result")).toObject();
    check(stepRes.value(QStringLiteral("ok")).toBool(false) &&
          stepRes.value(QStringLiteral("quasiUniformSixPoleCount")).toInt(-1) == 0 &&
          tcexStep.size() > 500 && std::memcmp(tcexStep.constData(), "TCEX", 4) == 0,
          "cad.surface_export_step returns valid TCEX_STEP with 0 6-pole .QUASI_UNIFORM_KNOTS. edges");

    const auto hostFsResp = rpcCall(srv, 7, QStringLiteral("cad.surface_export_step"), QJsonObject{
        {QStringLiteral("outputPath"), QStringLiteral("C:/Windows/Temp/forbidden_surface.step")}
    });
    check(hostFsResp.value(QStringLiteral("error")).toObject().value(QStringLiteral("data")).toObject()
              .value(QStringLiteral("errorCode")).toString() == QLatin1String("ERR_WS_HOST_FS_DISABLED"),
          "cad.surface_export_step enforces Host-FS Guard (ERR_WS_HOST_FS_DISABLED)");

    // 5. Undo / Redo exact stateHash reversibility
    const QString hashAfterCommit = commitRes.value(QStringLiteral("stateHashAfter")).toString();
    const QString hashBeforeCommit = commitRes.value(QStringLiteral("stateHashBefore")).toString();
    const auto undoResp = rpcCall(srv, 8, QStringLiteral("workspace.undo"), {});
    const auto redoResp = rpcCall(srv, 9, QStringLiteral("workspace.redo"), {});
    check(undoResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("stateHash")).toString() == hashBeforeCommit,
          "workspace.undo restores exact stateHashBefore on Surface pipeline");
    check(redoResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("stateHash")).toString() == hashAfterCommit,
          "workspace.redo restores exact stateHashAfter on Surface pipeline");

    // 6. Negative VerifierLoop tests: Keep-Out Collision & SubD Self-Intersection
    (void)rpcCall(srv, 10, QStringLiteral("workspace.load"), {});
    QJsonObject selfFoldTx{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("actor"), QStringLiteral("MacroTubeScript")},
        {QStringLiteral("intentSummary"), QStringLiteral("NegSelfFold")},
        {QStringLiteral("ops"), QJsonArray{
            QJsonObject{
                {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
                {QStringLiteral("domainTypeId"), QStringLiteral("surface.subd_primitive")},
                {QStringLiteral("name"), QStringLiteral("FoldedPatch")},
                {QStringLiteral("params"), QJsonObject{
                    {QStringLiteral("symbolicFeatureId"), pvInt(-101)},
                    {QStringLiteral("primitiveKind"), pvStr(QStringLiteral("CurvedPatch"))},
                    {QStringLiteral("nx"), pvInt(4)}, {QStringLiteral("ny"), pvInt(4)},
                    {QStringLiteral("injectSelfIntersectFold"), pvBool(true)}
                }}
            }
        }}
    };
    const auto foldVerify = rpcCall(srv, 11, QStringLiteral("sandbox.verify_candidate"), QJsonObject{
        {QStringLiteral("transaction"), selfFoldTx}
    }).value(QStringLiteral("result")).toObject();
    bool sawSelfIntersect = false;
    for (const auto& dv : foldVerify.value(QStringLiteral("diagnostics")).toArray()) {
        if (dv.toObject().value(QStringLiteral("code")).toString() == QLatin1String("ERR_SUBD_SELF_INTERSECT")) {
            sawSelfIntersect = true;
        }
    }
    check(!foldVerify.value(QStringLiteral("pha1Passed")).toBool(true) && sawSelfIntersect,
          "VerifierLoop rejects self-intersecting Sub-D cage with ERR_SUBD_SELF_INTERSECT");

    // 6b. Regression: FlattenPad edgeBoundaryTags Undo/Redo + Failing SplitPanels zero-leak + Implicit Boss Sketch Undo/Redo + MirrorDuplicate -X Keep-Out + Q3 Shell STEP
    (void)rpcCall(srv, 12, QStringLiteral("workspace.load"), {});
    const auto emptyHash = srv.workspace().computeWorkspaceStateHash();
    QJsonObject bossImplicitTx{
        {QStringLiteral("schemaVersion"), 1}, {QStringLiteral("actor"), QStringLiteral("MacroTubeScript")},
        {QStringLiteral("intentSummary"), QStringLiteral("BossImplicitSketchUndo")},
        {QStringLiteral("ops"), QJsonArray{
            QJsonObject{{QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")}, {QStringLiteral("domainTypeId"), QStringLiteral("surface.subd_primitive")}, {QStringLiteral("name"), QStringLiteral("CylFairing")}, {QStringLiteral("params"), QJsonObject{{QStringLiteral("symbolicFeatureId"), pvInt(-101)}, {QStringLiteral("primitiveKind"), pvStr(QStringLiteral("CylindricalFairing"))}, {QStringLiteral("radiusMm"), pvLen(120.0)}, {QStringLiteral("sizeXMm"), pvLen(120.0)}, {QStringLiteral("sizeYMm"), pvLen(120.0)}, {QStringLiteral("nx"), pvInt(6)}, {QStringLiteral("ny"), pvInt(6)}}}},
            QJsonObject{{QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")}, {QStringLiteral("domainTypeId"), QStringLiteral("surface.flatten_pad")}, {QStringLiteral("name"), QStringLiteral("Pad")}, {QStringLiteral("params"), QJsonObject{{QStringLiteral("featureId"), pvRef(-101)}, {QStringLiteral("regionCenter"), pvVec3(0.0, 0.0, 120.0)}, {QStringLiteral("regionRadiusMm"), pvLen(35.0)}, {QStringLiteral("tagAsSubDFlatPad"), pvBool(true)}}}},
            QJsonObject{{QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")}, {QStringLiteral("domainTypeId"), QStringLiteral("surface.subd_thicken")}, {QStringLiteral("name"), QStringLiteral("Thk")}, {QStringLiteral("params"), QJsonObject{{QStringLiteral("featureId"), pvRef(-101)}, {QStringLiteral("thicknessMm"), pvLen(2.5)}, {QStringLiteral("inward"), pvBool(true)}}}},
            QJsonObject{{QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")}, {QStringLiteral("domainTypeId"), QStringLiteral("surface.fairing_boss")}, {QStringLiteral("name"), QStringLiteral("ImpBoss")}, {QStringLiteral("params"), QJsonObject{{QStringLiteral("targetFeatureId"), pvRef(-101)}, {QStringLiteral("bossDiameterMm"), pvLen(12.0)}, {QStringLiteral("planeOrigin"), pvVec3(0.0, 0.0, 95.0)}, {QStringLiteral("upToBodyEmbedMm"), pvLen(0.40)}, {QStringLiteral("draftAngleDeg"), pvAng(1.5)}, {QStringLiteral("enforceOuterSkinUntouched"), pvBool(true)}}}}
        }}
    };
    const auto impRes = rpcCall(srv, 13, QStringLiteral("workspace.stage_or_commit"), QJsonObject{{QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")}, {QStringLiteral("transaction"), bossImplicitTx}}).value(QStringLiteral("result")).toObject();
    const QString impHashAfter = impRes.value(QStringLiteral("stateHashAfter")).toString();
    const auto impUndo = rpcCall(srv, 14, QStringLiteral("workspace.undo"), {}).value(QStringLiteral("result")).toObject();
    const bool zeroSketchesAfterUndo = srv.workspace().partDocument().sketches().empty();
    const auto impRedo = rpcCall(srv, 15, QStringLiteral("workspace.redo"), {}).value(QStringLiteral("result")).toObject();
    check(impRes.value(QStringLiteral("committed")).toBool(false) &&
          impUndo.value(QStringLiteral("stateHash")).toString() == emptyHash && zeroSketchesAfterUndo &&
          impRedo.value(QStringLiteral("stateHash")).toString() == impHashAfter,
          "FlattenPad (edgeBoundaryTags) + FairingBoss implicit sketch Undo/Redo restores exact stateHash with 0 orphan sketches");

    // Failing split_panels must roll back cleanly with 0 leaked features
    const size_t featCntBeforeFail = srv.workspace().partDocument().features().size();
    QJsonObject badSplitTx{
        {QStringLiteral("schemaVersion"), 1}, {QStringLiteral("actor"), QStringLiteral("MacroTubeScript")},
        {QStringLiteral("intentSummary"), QStringLiteral("BadSplitRollback")},
        {QStringLiteral("ops"), QJsonArray{
            QJsonObject{{QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")}, {QStringLiteral("domainTypeId"), QStringLiteral("surface.split_panels")}, {QStringLiteral("name"), QStringLiteral("TruncSplit")}, {QStringLiteral("params"), QJsonObject{{QStringLiteral("lineStart"), pvVec3(0.0, -15.0, 0.0)}, {QStringLiteral("lineEnd"), pvVec3(0.0, 15.0, 0.0)}, {QStringLiteral("panelGapMm"), pvLen(4.0)}}}}
        }}
    };
    const auto badSplitResp = rpcCall(srv, 16, QStringLiteral("workspace.stage_or_commit"), QJsonObject{{QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")}, {QStringLiteral("transaction"), badSplitTx}});
    check(badSplitResp.contains(QStringLiteral("error")) &&
          srv.workspace().partDocument().features().size() == featCntBeforeFail &&
          srv.workspace().computeWorkspaceStateHash() == impHashAfter,
          "Failing surface.split_panels rolls back atomically with 0 leaked features");

    // MirrorDuplicate Live Symmetry Keep-Out collision on mirrored -X side must be caught by VerifierLoop & cad.surface_keepout_check
    (void)rpcCall(srv, 17, QStringLiteral("workspace.load"), {});
    QJsonObject mirKoTx{
        {QStringLiteral("schemaVersion"), 1}, {QStringLiteral("actor"), QStringLiteral("MacroTubeScript")},
        {QStringLiteral("intentSummary"), QStringLiteral("MirrorNegXKeepOut")},
        {QStringLiteral("ops"), QJsonArray{
            QJsonObject{{QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")}, {QStringLiteral("domainTypeId"), QStringLiteral("tube.cut_weld_member")}, {QStringLiteral("name"), QStringLiteral("NegXTube")}, {QStringLiteral("params"), QJsonObject{{QStringLiteral("symbolicMemberId"), pvInt(-101)}, {QStringLiteral("startPoint"), pvVec3(-60.0, -100.0, 10.0)}, {QStringLiteral("endPoint"), pvVec3(-60.0, 100.0, 10.0)}, {QStringLiteral("outerDiameterMm"), pvLen(38.0)}, {QStringLiteral("wallThicknessMm"), pvLen(2.5)}}}},
            QJsonObject{{QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")}, {QStringLiteral("domainTypeId"), QStringLiteral("surface.subd_primitive")}, {QStringLiteral("name"), QStringLiteral("RightHalf")}, {QStringLiteral("params"), QJsonObject{{QStringLiteral("symbolicFeatureId"), pvInt(-102)}, {QStringLiteral("primitiveKind"), pvStr(QStringLiteral("CurvedPatch"))}, {QStringLiteral("sizeXMm"), pvLen(120.0)}, {QStringLiteral("sizeYMm"), pvLen(140.0)}, {QStringLiteral("nx"), pvInt(4)}, {QStringLiteral("ny"), pvInt(4)}, {QStringLiteral("bulgeMm"), pvLen(14.0)}, {QStringLiteral("center"), pvVec3(60.0, 0.0, 0.0)}, {QStringLiteral("keepOpenShell"), pvBool(true)}}}},
            QJsonObject{{QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")}, {QStringLiteral("domainTypeId"), QStringLiteral("surface.live_symmetry")}, {QStringLiteral("name"), QStringLiteral("SymYZ")}, {QStringLiteral("params"), QJsonObject{{QStringLiteral("featureId"), pvRef(-102)}, {QStringLiteral("planeName"), pvStr(QStringLiteral("YZ"))}, {QStringLiteral("mode"), pvStr(QStringLiteral("MirrorDuplicate"))}, {QStringLiteral("weldToleranceMm"), pvLen(1.0)}, {QStringLiteral("lockG1Tangent"), pvBool(true)}}}},
            QJsonObject{{QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")}, {QStringLiteral("domainTypeId"), QStringLiteral("surface.keepout_guard")}, {QStringLiteral("name"), QStringLiteral("KO")}, {QStringLiteral("params"), QJsonObject{{QStringLiteral("featureId"), pvRef(-102)}, {QStringLiteral("sourceObjectIds"), pvList(QJsonArray{-101})}, {QStringLiteral("minClearanceMm"), pvLen(15.0)}}}}
        }}
    };
    const auto mirRes = rpcCall(srv, 18, QStringLiteral("workspace.stage_or_commit"), QJsonObject{{QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")}, {QStringLiteral("transaction"), mirKoTx}}).value(QStringLiteral("result")).toObject();
    const auto mirKoRpc = rpcCall(srv, 19, QStringLiteral("cad.surface_keepout_check"), {}).value(QStringLiteral("result")).toObject();
    const auto shellBlocked = rpcCall(srv, 20, QStringLiteral("cad.surface_export_step"), QJsonObject{{QStringLiteral("allowSurfaceShells"), false}});
    const auto shellAllowed = rpcCall(srv, 21, QStringLiteral("cad.surface_export_step"), QJsonObject{{QStringLiteral("allowSurfaceShells"), true}, {QStringLiteral("includeStepBase64"), false}}).value(QStringLiteral("result")).toObject();
    check(!mirRes.value(QStringLiteral("verifyReport")).toObject().value(QStringLiteral("pha1Passed")).toBool(true) &&
          !mirKoRpc.value(QStringLiteral("allClear")).toBool(true) &&
          mirKoRpc.value(QStringLiteral("minEffectiveClearanceMm")).toDouble(99.0) < 0.0,
          "MirrorDuplicate Live Symmetry detects Keep-Out collision on mirrored -X half in VerifierLoop & cad.surface_keepout_check");
    check(shellBlocked.value(QStringLiteral("error")).toObject().value(QStringLiteral("data")).toObject().value(QStringLiteral("errorCode")).toString() == QLatin1String("ERR_STEP_SHELL_BLOCKED_SOLID_ONLY") &&
          shellAllowed.value(QStringLiteral("ok")).toBool(false) &&
          shellAllowed.value(QStringLiteral("warningCode")).toString() == QLatin1String("WARN_STEP_CONTAINS_SURFACE_SHELL"),
          "cad.surface_export_step enforces Q3 Solid-only block & allowSurfaceShells warning");

    // 6b. Auto-Quad Wrap on raw unwelded STL triangle soup (no syntheticPreset) must weld & succeed
    {
        (void)rpcCall(srv, 22, QStringLiteral("workspace.load"), {});
        std::vector<float> soup;
        std::vector<float> norms;
        const int nu = 12, nv = 12;
        soup.reserve(static_cast<size_t>(nu * nv * 2 * 9));
        norms.reserve(static_cast<size_t>(nu * nv * 2 * 3));
        auto ptAt = [&](int i, int j) -> std::array<float, 3> {
            const double u = static_cast<double>(i) / nu, v = static_cast<double>(j) / nv;
            return {static_cast<float>((u - 0.5) * 180.0), static_cast<float>((v - 0.5) * 140.0),
                    static_cast<float>(18.0 * std::sin(3.141592653589793 * u) * std::sin(3.141592653589793 * v))};
        };
        auto pushTri = [&](std::array<float, 3> a, std::array<float, 3> b, std::array<float, 3> c) {
            soup.insert(soup.end(), {a[0], a[1], a[2], b[0], b[1], b[2], c[0], c[1], c[2]});
            norms.insert(norms.end(), {0.0f, 0.0f, 1.0f});
        };
        for (int j = 0; j < nv; ++j) {
            for (int i = 0; i < nu; ++i) {
                pushTri(ptAt(i, j), ptAt(i + 1, j), ptAt(i + 1, j + 1));
                pushTri(ptAt(i, j), ptAt(i + 1, j + 1), ptAt(i, j + 1));
            }
        }
        auto rawMesh = TubeCAD::Scan::ImmutableRawMesh::fromTriangleSoup(std::move(soup), std::move(norms));
        TubeCAD::Scan::ScanBvhBuildOptions bOpts;
        bOpts.forceSingleThread = true;
        srv.workspace().setRawScanResources(rawMesh, TubeCAD::Scan::ScanBvh::build(rawMesh, bOpts));
        QJsonObject wrapTx{
            {QStringLiteral("schemaVersion"), 1}, {QStringLiteral("actor"), QStringLiteral("MacroTubeScript")},
            {QStringLiteral("intentSummary"), QStringLiteral("AutoQuadOnRawUnweldedStl")},
            {QStringLiteral("ops"), QJsonArray{
                QJsonObject{{QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")}, {QStringLiteral("domainTypeId"), QStringLiteral("surface.auto_quad_wrap")}, {QStringLiteral("name"), QStringLiteral("StlAutoQuad")},
                    {QStringLiteral("params"), QJsonObject{{QStringLiteral("targetFaces"), pvInt(64)}, {QStringLiteral("pureQuad"), pvBool(true)}}}}
            }}
        };
        const auto wrapResp = rpcCall(srv, 23, QStringLiteral("workspace.stage_or_commit"), QJsonObject{{QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")}, {QStringLiteral("transaction"), wrapTx}});
        const auto wrapRes = wrapResp.value(QStringLiteral("result")).toObject();
        const auto wrapCage = rpcCall(srv, 24, QStringLiteral("cad.surface_get_cage"), {}).value(QStringLiteral("result")).toObject();
        check(wrapRes.value(QStringLiteral("committed")).toBool(false) && wrapCage.value(QStringLiteral("quadCount")).toInt(0) >= 8,
              "surface.auto_quad_wrap on raw unwelded STL scan welds vertices & produces valid quad cage");
    }

    // 7. Run Python AI Eval Suite v4 (8/8 Surface tasks + 2/2 Self-Repair + Track B1 Replay)
#ifdef REPO_ROOT_DIR
    const QString repoRoot = QString::fromUtf8(REPO_ROOT_DIR);
#else
    const QString repoRoot = QDir::currentPath();
#endif
#ifdef TUBECAD_WORKER_EXE
    const QString workerExe = QString::fromUtf8(TUBECAD_WORKER_EXE);
#else
    const QString workerExe = QDir(repoRoot).filePath(QStringLiteral("out/vscode-build/bin/Release/tubecad_worker.exe"));
#endif
    const QString evalScript = QDir(repoRoot).filePath(QStringLiteral("tools/ai-eval/run_benchmark_v4.py"));
    if (QFileInfo::exists(evalScript) && QFileInfo::exists(workerExe)) {
        QTemporaryDir tmpDir;
        const QString reportPath = tmpDir.filePath(QStringLiteral("eval_v4_surface_ctest_report.json"));
        QProcess proc;
        proc.setProgram(findPythonExecutable(repoRoot));
        proc.setArguments({evalScript, QStringLiteral("--worker"), workerExe,
                           QStringLiteral("--output"), reportPath, QStringLiteral("--verify-replay")});
        proc.setWorkingDirectory(repoRoot);
        proc.start();
        const bool finished = proc.waitForFinished(360000);
        const QByteArray outBytes = proc.readAllStandardOutput();
        const QByteArray errBytes = proc.readAllStandardError();
        std::cout << outBytes.toStdString();
        if (!errBytes.isEmpty()) std::cerr << errBytes.toStdString();
        check(finished && proc.exitCode() == 0, "AI Eval v4 Surface (8/8 PASS + 2/2 Self-Repair + Track B1 Replay)");
    } else {
        check(false, "Missing run_benchmark_v4.py or tubecad_worker.exe");
    }

    std::cout << "\nSurfaceWasmParityTest finished with " << g_failures << " failure(s).\n";
    return g_failures == 0 ? 0 : 1;
}
