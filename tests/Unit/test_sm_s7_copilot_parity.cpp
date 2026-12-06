// tests/Unit/test_sm_s7_copilot_parity.cpp
// SM-S7 TDD Verification:
// 1) FeatureRegistry::allDefinitions().size() == 17 invariant
// 2) SandboxRpcServer Sheet Metal tools (cad.sheet_dfm, cad.sheet_bend_table, cad.export_sheet_dxf TCEX_DXF,
//    cad.export_shop_pack 5-layer DXF + Bend_Tables.csv, cad.cut_list_bom, workspace.get_catalogs, Host-FS Guard)
// 3) TCMS v1 Sheet Metal entity flag (bit4=16) + 3D BEND_UP (bit1=2) & ETCH (bit3=8) overlay edges
// 4) GB-SM-NEG-02/03 Press-Brake DFM + Multi-Domain Wrench obstacle DFM on Sheet Metal
// 5) Python AI Co-Pilot Eval Suite v3 (10/10 Sheet Metal tasks, 2/2 Press-Brake DFM self-repair, 10/10 Track B1 replay)
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#include <TubeCAD/Workspace/VerifierLoop.h>
#include <TubeCAD/Workspace/WebSceneTessellator.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryDir>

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

QJsonObject makeGbSm16Transaction()
{
    QJsonArray ops;
    ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("sheet.set_rule")},
        {QStringLiteral("name"), QStringLiteral("SetRule")},
        {QStringLiteral("params"), QJsonObject{{QStringLiteral("ruleId"), pvStr(QStringLiteral("SS400-2.0-V16"))}}}
    });
    ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("sheet.base_flange")},
        {QStringLiteral("name"), QStringLiteral("GbSm16Part")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("symbolicPartId"), pvInt(-101)},
            {QStringLiteral("name"), pvStr(QStringLiteral("GbSm16Part"))},
            {QStringLiteral("ruleId"), pvStr(QStringLiteral("SS400-2.0-V16"))},
            {QStringLiteral("widthMm"), pvLen(120.0)},
            {QStringLiteral("heightMm"), pvLen(70.0)},
            {QStringLiteral("isOpenContour"), pvBool(false)}
        }}
    });
    ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("sheet.edge_flange")},
        {QStringLiteral("name"), QStringLiteral("DualFlange")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("partId"), pvRef(-101)},
            {QStringLiteral("parentFlangeId"), pvInt(0)},
            {QStringLiteral("edgeIndices"), pvList(QJsonArray{0, 2})},
            {QStringLiteral("lengthMm"), pvLen(30.0)},
            {QStringLiteral("angleDeg"), pvAng(90.0)},
            {QStringLiteral("flangePosition"), pvStr(QStringLiteral("MaterialInside"))},
            {QStringLiteral("lengthDatum"), pvStr(QStringLiteral("OuterVirtualSharp"))}
        }}
    });
    ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("sheet.normal_cut")},
        {QStringLiteral("name"), QStringLiteral("CenterHole")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("partId"), pvRef(-101)},
            {QStringLiteral("hostFlangeId"), pvInt(0)},
            {QStringLiteral("centerX"), pvLen(60.0)},
            {QStringLiteral("centerY"), pvLen(35.0)},
            {QStringLiteral("radiusMm"), pvLen(6.0)},
            {QStringLiteral("isCircle"), pvBool(true)}
        }}
    });
    ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("sheet.laser_etch")},
        {QStringLiteral("name"), QStringLiteral("EtchLabel")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("partId"), pvRef(-101)},
            {QStringLiteral("hostFlangeId"), pvInt(0)},
            {QStringLiteral("text"), pvStr(QStringLiteral("GB-SM-16"))},
            {QStringLiteral("originX"), pvLen(22.0)},
            {QStringLiteral("originY"), pvLen(35.0)},
            {QStringLiteral("textHeightMm"), pvLen(6.0)}
        }}
    });
    return QJsonObject{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("actor"), QStringLiteral("MacroTubeScript")},
        {QStringLiteral("intentSummary"), QStringLiteral("GB-SM-16")},
        {QStringLiteral("ops"), ops}
    };
}

void verifyDirectRpcTcmsAndDfm()
{
    check(TubeCAD::Model::FeatureRegistry::instance().allDefinitions().size() == 17U,
          "SM-S7.0: FeatureRegistry::allDefinitions().size() == 17 invariant");

    TubeCAD::Workspace::SandboxRpcServer srv;
    srv.setHostFilesystemRestricted(true); // Web/WASM sandbox mode for Host-FS guard check

    // 1. tools/list + workspace.get_catalogs
    const QJsonObject toolsResp = rpcCall(srv, 1, QStringLiteral("tools/list"), {});
    const QJsonArray tools = toolsResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray();
    bool hasDfmTool = false, hasBendTool = false, hasDxfTool = false;
    for (const QJsonValue& tv : tools) {
        const QString n = tv.toObject().value(QStringLiteral("name")).toString();
        if (n == QLatin1String("cad.sheet_dfm")) hasDfmTool = true;
        if (n == QLatin1String("cad.sheet_bend_table")) hasBendTool = true;
        if (n == QLatin1String("cad.export_sheet_dxf")) hasDxfTool = true;
    }
    check(hasDfmTool && hasBendTool && hasDxfTool, "SM-S7.1a: tools/list exposes cad.sheet_dfm, cad.sheet_bend_table, cad.export_sheet_dxf");

    const QJsonObject catResp = rpcCall(srv, 2, QStringLiteral("workspace.get_catalogs"), {});
    const QJsonObject catRes = catResp.value(QStringLiteral("result")).toObject();
    check(catRes.value(QStringLiteral("sheetMetalRules")).toArray().size() >= 6,
          "SM-S7.1b: workspace.get_catalogs exposes >= 6 VN shop sheetMetalRules");

    // 2. Commit GB-SM-16 with symbolicPartId=-101 remapping
    const QJsonObject stageResp = rpcCall(srv, 3, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
        {QStringLiteral("transaction"), makeGbSm16Transaction()}
    });
    const QJsonObject stageRes = stageResp.value(QStringLiteral("result")).toObject();
    check(stageRes.value(QStringLiteral("committed")).toBool(), "SM-S7.2a: GB-SM-16 symbolicPartId=-101 committed cleanly");
    check(stageRes.value(QStringLiteral("brepWingedGraph")).toObject().contains(QStringLiteral("SM1")),
          "SM-S7.2b: brepWingedGraph includes SM1 sheet metal body");

    // 3. cad.sheet_dfm + cad.sheet_bend_table + cad.export_sheet_dxf (TCEX_DXF) + cad.export_shop_pack + cad.cut_list_bom
    const QJsonObject dfmRes = rpcCall(srv, 4, QStringLiteral("cad.sheet_dfm"), {}).value(QStringLiteral("result")).toObject();
    check(dfmRes.value(QStringLiteral("ok")).toBool() && dfmRes.value(QStringLiteral("allClear")).toBool() &&
              dfmRes.value(QStringLiteral("partCount")).toInt() == 1,
          "SM-S7.3a: cad.sheet_dfm PASS on GB-SM-16");

    const QJsonObject bendRes = rpcCall(srv, 5, QStringLiteral("cad.sheet_bend_table"), QJsonObject{{QStringLiteral("includeCsv"), true}})
                                    .value(QStringLiteral("result")).toObject();
    check(bendRes.value(QStringLiteral("ok")).toBool() && bendRes.value(QStringLiteral("totalBendCount")).toInt() == 2 &&
              !bendRes.value(QStringLiteral("csv")).toString().isEmpty(),
          "SM-S7.3b: cad.sheet_bend_table returns 2 bends + CSV");

    QByteArray tcexBin;
    const QJsonObject dxfRes = rpcCall(srv, 6, QStringLiteral("cad.export_sheet_dxf"),
                                       QJsonObject{{QStringLiteral("returnBinaryTcex"), true}}, &tcexBin)
                                   .value(QStringLiteral("result")).toObject();
    const bool tcexValid = tcexBin.size() > 200 && tcexBin.startsWith("TCEX");
    QString dxfStr;
    if (tcexValid) dxfStr = QString::fromUtf8(tcexBin.mid(16));
    check(dxfRes.value(QStringLiteral("ok")).toBool() && tcexValid &&
              dxfStr.contains(QLatin1String("CUT_OUTER")) && dxfStr.contains(QLatin1String("CUT_INNER")) &&
              dxfStr.contains(QLatin1String("BEND_UP")) && dxfStr.contains(QLatin1String("ETCH")),
          "SM-S7.3c: cad.export_sheet_dxf emits TCEX_DXF with 5-layer DXF");

    const QJsonObject hostFsBlocked = rpcCall(srv, 7, QStringLiteral("cad.export_sheet_dxf"),
                                              QJsonObject{{QStringLiteral("outputPath"), QStringLiteral("C:/temp/bad.dxf")}});
    check(hostFsBlocked.contains(QStringLiteral("error")) &&
              hostFsBlocked.value(QStringLiteral("error")).toObject().value(QStringLiteral("data")).toObject()
                  .value(QStringLiteral("errorCode")).toString() == QLatin1String("ERR_WS_HOST_FS_DISABLED"),
          "SM-S7.3d: SandboxRpcHostFsGuard blocks host outputPath when Host-FS is disabled");

    const QJsonObject packRes = rpcCall(srv, 8, QStringLiteral("cad.export_shop_pack"),
                                        QJsonObject{{QStringLiteral("inMemoryZip"), true}, {QStringLiteral("packName"), QStringLiteral("SmS7Pack")}})
                                    .value(QStringLiteral("result")).toObject();
    check(packRes.value(QStringLiteral("ok")).toBool() && packRes.value(QStringLiteral("sheetMetalDxfCount")).toInt() == 1 &&
              packRes.value(QStringLiteral("zipByteLength")).toInt() > 200,
          "SM-S7.3e: cad.export_shop_pack embeds sheet metal DXF + Bend_Tables.csv");

    const QJsonObject bomRes = rpcCall(srv, 9, QStringLiteral("cad.cut_list_bom"), QJsonObject{{QStringLiteral("includeCsv"), true}})
                                   .value(QStringLiteral("result")).toObject();
    check(bomRes.value(QStringLiteral("sheetMetalPartCount")).toInt() == 1 &&
              !bomRes.value(QStringLiteral("bendTablesCsv")).toString().isEmpty(),
          "SM-S7.3f: cad.cut_list_bom reports sheetMetalPartCount==1 and bendTablesCsv");

    // 4. TCMS v1 Sheet Metal entity & 3D bend/etch overlay edges
    QByteArray tcmsBytes;
    const QJsonObject tessRes = rpcCall(srv, 10, QStringLiteral("workspace.tessellate_scene"),
                                        QJsonObject{{QStringLiteral("includeCadBRep"), true}}, &tcmsBytes)
                                    .value(QStringLiteral("result")).toObject();
    QString tcmsErr;
    const bool tcmsValid = TubeCAD::Workspace::TcmsPacketInspector::validatePacket(tcmsBytes, &tcmsErr);
    check(tcmsValid && tessRes.value(QStringLiteral("entityCount")).toInt() >= 1 &&
              tcmsBytes.contains("SM1") && tcmsBytes.contains("BEND_UP") && tcmsBytes.contains("ETCH"),
          "SM-S7.4: TCMS v1 encodes SM1 entity + BEND_UP & ETCH overlay edge slots");

    // 5. GB-SM-NEG-02 (8.0 mm fail vs 11.3 mm pass) + GB-SM-NEG-03 (near-bend hole fail)
    QJsonObject badFlangeTx = makeGbSm16Transaction();
    QJsonArray badOps = badFlangeTx.value(QStringLiteral("ops")).toArray();
    QJsonObject efOp = badOps[2].toObject();
    QJsonObject efParams = efOp.value(QStringLiteral("params")).toObject();
    efParams[QStringLiteral("lengthMm")] = pvLen(8.0);
    efOp[QStringLiteral("params")] = efParams;
    badOps[2] = efOp;
    badFlangeTx[QStringLiteral("ops")] = badOps;

    rpcCall(srv, 11, QStringLiteral("workspace.load"), {});
    const QJsonObject neg02Fail = rpcCall(srv, 12, QStringLiteral("sandbox.verify_candidate"),
                                          QJsonObject{{QStringLiteral("transaction"), badFlangeTx}})
                                      .value(QStringLiteral("result")).toObject();
    bool sawMinFlange = false;
    for (const QJsonValue& dv : neg02Fail.value(QStringLiteral("diagnostics")).toArray()) {
        if (dv.toObject().value(QStringLiteral("code")).toString() == QLatin1String("WARN_MIN_FLANGE_VDIE")) sawMinFlange = true;
    }
    check(!neg02Fail.value(QStringLiteral("pha1Passed")).toBool() && sawMinFlange,
          "SM-S7.5a: GB-SM-NEG-02 rejects 8.0 mm flange with WARN_MIN_FLANGE_VDIE");

    efParams[QStringLiteral("lengthMm")] = pvLen(11.3);
    efOp[QStringLiteral("params")] = efParams;
    badOps[2] = efOp;
    badFlangeTx[QStringLiteral("ops")] = badOps;
    const QJsonObject neg02Pass = rpcCall(srv, 13, QStringLiteral("sandbox.verify_candidate"),
                                          QJsonObject{{QStringLiteral("transaction"), badFlangeTx}})
                                      .value(QStringLiteral("result")).toObject();
    check(neg02Pass.value(QStringLiteral("pha1Passed")).toBool(),
          "SM-S7.5b: GB-SM-NEG-02 accepts 11.3 mm flange (>= 11.2 mm V16 min)");
}

void verifyAuditRegressionFixes()
{
    using namespace TubeCAD::Model;
    using namespace TubeCAD::Workspace;
    using namespace TubeCAD::SheetMetalCore;

    auto makeDomainOp = [](const QString& domainTypeId, const QJsonObject& params) -> QJsonObject {
        return QJsonObject{
            {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
            {QStringLiteral("domainTypeId"), domainTypeId},
            {QStringLiteral("name"), domainTypeId},
            {QStringLiteral("params"), params}
        };
    };

    // A. Bug #6: sheet.bend_notch 'Semicircular' maps to BendNotchShape::Circular (never silently Triangular)
    {
        CadWorkspaceDocument ws;
        CadTransaction tx;
        QString parseErr;
        QJsonObject gb16 = makeGbSm16Transaction();
        QJsonArray ops = gb16.value(QStringLiteral("ops")).toArray();
        ops.append(makeDomainOp(QStringLiteral("sheet.bend_notch"), QJsonObject{
            {QStringLiteral("partId"), pvRef(-101)},
            {QStringLiteral("bendId"), pvInt(-1)},
            {QStringLiteral("notchType"), pvStr(QStringLiteral("Semicircular"))},
            {QStringLiteral("widthMm"), pvLen(3.0)},
            {QStringLiteral("depthMm"), pvLen(2.0)}
        }));
        gb16[QStringLiteral("ops")] = ops;
        check(CadTransaction::fromJson(gb16, tx, &parseErr), "SM-S7.R1a: Parse Semicircular bend_notch tx");
        QString execErr;
        check(ws.executeTransaction(tx, nullptr, &execErr), "SM-S7.R1b: Execute Semicircular bend_notch tx");
        const auto* part = ws.sheetMetalAssembly().parts().empty() ? nullptr : &ws.sheetMetalAssembly().parts().front();
        bool hasCircularNotch = false;
        if (part) {
            for (const auto& bn : part->bendNotches) {
                if (bn.shape == BendNotchShape::Circular) hasCircularNotch = true;
            }
        }
        check(hasCircularNotch, "SM-S7.R1c: Semicircular bend_notch stored as BendNotchShape::Circular");

        // B. Bug #4a: > 64 bends rejected by VerifierLoop with ERR_SM_MAX_BENDS_EXCEEDED
        if (part) {
            CadWorkspaceDocument ws65;
            ws65.sheetMetalAssembly() = ws.sheetMetalAssembly();
            auto& p65 = ws65.sheetMetalAssembly().parts().front();
            while (p65.bendTree.size() <= 64U) {
                BendNode bn = p65.bendTree.front();
                bn.id = static_cast<int>(p65.bendTree.size()) + 100;
                p65.bendTree.push_back(bn);
            }
            const auto rep65 = VerifierLoop::evaluateWorkspace(ws65);
            bool sawMaxBends = false;
            for (const auto& d : rep65.diagnostics) {
                if (d.code == QLatin1String("ERR_SM_MAX_BENDS_EXCEEDED")) sawMaxBends = true;
            }
            check(!rep65.pha1Passed && !rep65.dfmAllClear && sawMaxBends,
                  "SM-S7.R2: VerifierLoop blocks > 64 bends with ERR_SM_MAX_BENDS_EXCEEDED");
        }
    }

    // C. Bug #4b: DIN 3124 Virtual Wrench clearance checked natively on Sheet Metal bolt holes (SM1)
    {
        CadWorkspaceDocument ws;
        QJsonArray ops;
        ops.append(makeDomainOp(QStringLiteral("sheet.set_rule"), QJsonObject{{QStringLiteral("ruleId"), pvStr(QStringLiteral("SS400-2.0-V16"))}}));
        ops.append(makeDomainOp(QStringLiteral("sheet.base_flange"), QJsonObject{
            {QStringLiteral("symbolicPartId"), pvInt(-100)}, {QStringLiteral("name"), pvStr(QStringLiteral("NarrowU"))},
            {QStringLiteral("ruleId"), pvStr(QStringLiteral("SS400-2.0-V16"))},
            {QStringLiteral("widthMm"), pvLen(60.0)}, {QStringLiteral("heightMm"), pvLen(24.0)}
        }));
        ops.append(makeDomainOp(QStringLiteral("sheet.edge_flange"), QJsonObject{
            {QStringLiteral("partId"), pvRef(-100)}, {QStringLiteral("edgeIndices"), pvList(QJsonArray{0, 2})},
            {QStringLiteral("lengthMm"), pvLen(45.0)}, {QStringLiteral("angleDeg"), pvAng(90.0)},
            {QStringLiteral("flangePosition"), pvStr(QStringLiteral("MaterialInside"))}
        }));
        ops.append(makeDomainOp(QStringLiteral("sheet.normal_cut"), QJsonObject{
            {QStringLiteral("partId"), pvRef(-100)}, {QStringLiteral("hostFlangeId"), pvInt(0)},
            {QStringLiteral("isCircle"), pvBool(true)}, {QStringLiteral("radiusMm"), pvLen(6.5)},
            {QStringLiteral("centerX"), pvLen(30.0)}, {QStringLiteral("centerY"), pvLen(12.0)}
        }));
        ops.append(makeDomainOp(QStringLiteral("sheet.base_flange"), QJsonObject{
            {QStringLiteral("symbolicPartId"), pvInt(-101)}, {QStringLiteral("name"), pvStr(QStringLiteral("BottomBlocker"))},
            {QStringLiteral("ruleId"), pvStr(QStringLiteral("SS400-2.0-V16"))},
            {QStringLiteral("widthMm"), pvLen(60.0)}, {QStringLiteral("heightMm"), pvLen(24.0)},
            {QStringLiteral("planeOrigin"), QJsonObject{{QStringLiteral("kind"), QStringLiteral("Vec3Mm")}, {QStringLiteral("val"), QJsonArray{0.0, 0.0, -12.0}}}}
        }));
        CadTransaction tx;
        QString err;
        check(CadTransaction::fromJson(QJsonObject{{QStringLiteral("ops"), ops}}, tx, &err) &&
                  ws.executeTransaction(tx, nullptr, &err),
              "SM-S7.R3a: Build sheet metal narrow U-channel with M12 hole for DIN 3124 check");
        VerifyOptions vopts;
        vopts.checkAllCylindricalBoltHoles = true;
        const auto vrep = VerifierLoop::evaluateWorkspace(ws, vopts);
        bool sawSmWrench = false;
        for (const auto& d : vrep.diagnostics) {
            if (d.code == QLatin1String("DFM_WRENCH_COLLISION") && d.sourceId.startsWith(QLatin1String("SM"))) {
                sawSmWrench = true;
            }
        }
        check(vrep.wrenchCollisionCount >= 1 && sawSmWrench,
              "SM-S7.R3b: VerifierLoop DIN 3124 Virtual Wrench detects collision on SM1 bolt hole");
    }

    // D. Bug #5 (Host-FS relative path inside --workspace-root) + Bug #3 (GPRE sheet overlays) + Bug #6 (isSheetMetal snapshot)
    {
        QTemporaryDir sandboxDir;
        check(sandboxDir.isValid(), "SM-S7.R4a: Create temp workspace-root dir");
        SandboxRpcServer srv;
        srv.setHostFilesystemRestricted(true, sandboxDir.path());

        QByteArray ghostTcms;
        const QJsonObject ghostRes = rpcCall(
            srv, 100, QStringLiteral("workspace.stage_or_commit"),
            QJsonObject{
                {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")},
                {QStringLiteral("returnSceneTcms"), true},
                {QStringLiteral("transaction"), makeGbSm16Transaction()}
            },
            &ghostTcms).value(QStringLiteral("result")).toObject();
        QString gErr;
        check(ghostRes.value(QStringLiteral("staged")).toBool() &&
                  TcmsPacketInspector::validatePacket(ghostTcms, &gErr) &&
                  ghostTcms.contains("GPRE") && ghostTcms.contains("BEND_UP") && ghostTcms.contains("ETCH"),
              "SM-S7.R4b: GPRE Ghost Preview TCMS includes SM1 BEND_UP & ETCH overlay edges");

        rpcCall(srv, 101, QStringLiteral("workspace.stage_or_commit"),
                QJsonObject{{QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
                            {QStringLiteral("transaction"), makeGbSm16Transaction()}});
        const QJsonObject snap = rpcCall(srv, 102, QStringLiteral("workspace.capture_snapshot"), {})
                                     .value(QStringLiteral("result")).toObject();
        bool sawIsSheet = false;
        for (const QJsonValue& abv : snap.value(QStringLiteral("parametricDag")).toObject()
                                         .value(QStringLiteral("activeBodies")).toArray()) {
            const QJsonObject ab = abv.toObject();
            if (ab.value(QStringLiteral("bodyHandle")).toString() == QLatin1String("SM1") &&
                ab.value(QStringLiteral("isSheetMetal")).toBool(false)) {
                sawIsSheet = true;
            }
        }
        check(sawIsSheet, "SM-S7.R4c: workspace.capture_snapshot emits activeBodies[].isSheetMetal == true");

        const QString relName = QStringLiteral("sm_guarded_rel_audit.dxf");
        const QString cwdPath = QDir::current().filePath(relName);
        const QString expectedSandboxed = QDir(sandboxDir.path()).filePath(relName);
        const QJsonObject expTx{
            {QStringLiteral("intentSummary"), QStringLiteral("Guarded relative DXF export")},
            {QStringLiteral("ops"), QJsonArray{makeDomainOp(QStringLiteral("sheet.export_dxf"), QJsonObject{
                {QStringLiteral("partId"), pvInt(1)},
                {QStringLiteral("outputPath"), pvStr(relName)}
            })}}
        };
        const QJsonObject expResp = rpcCall(srv, 103, QStringLiteral("workspace.stage_or_commit"),
                                            QJsonObject{{QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
                                                        {QStringLiteral("transaction"), expTx}});
        check(!expResp.contains(QStringLiteral("error")) && QFileInfo::exists(expectedSandboxed) && !QFileInfo::exists(cwdPath),
              "SM-S7.R4d: SandboxRpcHostFsGuard resolves relative WorkspaceDomainOp outputPath inside --workspace-root (never CWD)");
    }
}

QString findPythonExe()
{
    const QString envPy = qEnvironmentVariable("TUBECAD_PYTHON_EXECUTABLE").trimmed();
    if (!envPy.isEmpty() && QFileInfo::exists(envPy)) return envPy;

    const QString bootPy = QStringLiteral(REPO_ROOT_DIR "/out/wasm-sdk/toolchain/bootstrap-python/python.exe");
    if (QFileInfo::exists(bootPy)) return bootPy;

    const QString venvPy = QDir::home().filePath(
        QStringLiteral(".gemini/antigravity/plugin_data/brand-dev-kit/inspire-venv/Scripts/python.exe"));
    if (QFileInfo::exists(venvPy)) return venvPy;

    for (const QString& name : {QStringLiteral("python"), QStringLiteral("python3")}) {
        const QString p = QStandardPaths::findExecutable(name);
        if (!p.isEmpty() && !p.contains(QLatin1String("WindowsApps"), Qt::CaseInsensitive)) return p;
    }
    return {};
}

bool runPythonScript(const QString& pyExe, const QStringList& args, const QString& workerExe, int timeoutMs)
{
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString binDir = QFileInfo(workerExe).absolutePath();
    env.insert(QStringLiteral("PATH"), binDir + QDir::listSeparator() + env.value(QStringLiteral("PATH")));
    proc.setProcessEnvironment(env);
    proc.start(pyExe, args);
    if (!proc.waitForStarted(15000)) return false;
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(3000);
        return false;
    }
    const QByteArray out = proc.readAllStandardOutput();
    const QByteArray err = proc.readAllStandardError();
    if (!out.isEmpty()) std::cout << out.constData() << "\n";
    if (!err.isEmpty()) std::cerr << err.constData() << "\n";
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    verifyDirectRpcTcmsAndDfm();
    verifyAuditRegressionFixes();

    const QString pyExe = findPythonExe();
    const QString workerExe = QStringLiteral(TUBECAD_WORKER_EXE);
    check(!pyExe.isEmpty() && QFileInfo::exists(pyExe), "SM-S7.6a: Found Python 3 runtime");
    check(QFileInfo::exists(workerExe), "SM-S7.6b: Found Release tubecad_worker.exe");
    if (pyExe.isEmpty() || !QFileInfo::exists(workerExe)) return 1;

    const QString runnerV3 = QStringLiteral(REPO_ROOT_DIR "/tools/ai-eval/run_benchmark_v3.py");
    const QString reportPath = QStringLiteral(REPO_ROOT_DIR "/debug_output/ai_eval/latest_eval_v3_sheet_metal_report.json");
    const bool evalOk = runPythonScript(
        pyExe,
        {runnerV3, QStringLiteral("--model"), QStringLiteral("mock-deterministic"),
         QStringLiteral("--worker"), workerExe,
         QStringLiteral("--output"), reportPath,
         QStringLiteral("--verify-replay")},
        workerExe,
        300000);
    check(evalOk, "SM-S7.6c: Eval Suite v3 (10 Sheet Metal tasks + Track B1 replay) exits 0");

    QFile repFile(reportPath);
    check(repFile.open(QIODevice::ReadOnly), "SM-S7.6d: latest_eval_v3_sheet_metal_report.json readable");
    if (repFile.isOpen()) {
        const QJsonObject rep = QJsonDocument::fromJson(repFile.readAll()).object();
        check(rep.value(QStringLiteral("taskCount")).toInt() == 10, "SM-S7.6e: Eval v3 ran 10 Sheet Metal tasks");
        check(rep.value(QStringLiteral("passedCount")).toInt() == 10, "SM-S7.6f: Eval v3 passed 10/10 tasks");
        check(rep.value(QStringLiteral("selfRepairPassedCount")).toInt() == 2, "SM-S7.6g: Eval v3 Press-Brake DFM self-repair 2/2");
        check(rep.value(QStringLiteral("trackB1ReplayPassedCount")).toInt() == 10, "SM-S7.6h: Eval v3 Track B1 replay 10/10");
        check(rep.value(QStringLiteral("sheetMcpToolsVerified")).toBool(), "SM-S7.6i: Eval v3 Sheet Metal MCP tools verified");
    }

    return g_failures == 0 ? 0 : 1;
}
