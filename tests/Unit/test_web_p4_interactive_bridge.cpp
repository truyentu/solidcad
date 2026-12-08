// tests/Unit/test_web_p4_interactive_bridge.cpp
// Web-P4 W4-S0 Headless C++ TDD Suite (WebP4InteractiveBridgeTest):
// 1) Invariants: FeatureRegistry == 17, tools/list (cad.sheet_fold_sim, cad.surface_get_cage),
//    workspace.get_catalogs (sheet.convert_solid, surface.subd_cage_edit)
// 2) cad.sheet_fold_sim: 0.0 -> 0.5 -> 1.0 monotonic Z, valid TCMS (BREP+BEDG), advisoryOnly=true, 0 Undo mutation
// 3) sheet.convert_solid on B1 box + 5-Layer DXF + sheet.unfold_step in RAM (stepBase64 & bodyId, Host-FS restricted)
// 4) cad.surface_get_cage: vertices/faces/edgeCreases/pinnedVertices/faceRegions/symmetryPlane + signed vertexDeviationsMm
// 5) surface.subd_cage_edit: MoveVertices (L0 & L1 Darboux + 1-step Undo stateHash), Pin/Unpin, SetFaceRegion, Extrude, Subdivide, Delete
// 6) Negative guards: invalid partId/featureId/bodyId, bad stepBase64, out-of-bounds vertexIdx & unknown action (0 corruption)
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#include <TubeCAD/Workspace/TcmsFormatV1.h>
#include <TubeCAD/Workspace/WebSceneTessellator.h>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>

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

QJsonObject rpcRes(TubeCAD::Workspace::SandboxRpcServer& srv, int id, const QString& method, const QJsonObject& params, QByteArray* outBin = nullptr)
{
    return rpcCall(srv, id, method, params, outBin).value(QStringLiteral("result")).toObject();
}

bool isCommitted(const QJsonObject& resp) { return resp.value(QStringLiteral("result")).toObject().value(QStringLiteral("committed")).toBool(false); }
QString errCodeOf(const QJsonObject& resp) { return resp.value(QStringLiteral("error")).toObject().value(QStringLiteral("data")).toObject().value(QStringLiteral("errorCode")).toString(); }

QJsonObject pvStr(const QString& s) { return {{QStringLiteral("kind"), QStringLiteral("String")}, {QStringLiteral("val"), s}}; }
QJsonObject pvLen(double v) { return {{QStringLiteral("kind"), QStringLiteral("LengthMm")}, {QStringLiteral("val"), v}}; }
QJsonObject pvAng(double v) { return {{QStringLiteral("kind"), QStringLiteral("AngleDeg")}, {QStringLiteral("val"), v}}; }
QJsonObject pvInt(int v) { return {{QStringLiteral("kind"), QStringLiteral("Integer")}, {QStringLiteral("val"), v}}; }
QJsonObject pvBool(bool v) { return {{QStringLiteral("kind"), QStringLiteral("Boolean")}, {QStringLiteral("val"), v}}; }
QJsonObject pvRef(int id) { return {{QStringLiteral("kind"), QStringLiteral("ObjectIdRef")}, {QStringLiteral("val"), id}}; }
QJsonObject pvList(const QJsonArray& a) { return {{QStringLiteral("kind"), QStringLiteral("ObjectIdList")}, {QStringLiteral("val"), a}}; }

QJsonObject makeDomainOp(const QString& domId, const QString& name, const QJsonObject& params)
{
    return {{QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")}, {QStringLiteral("domainTypeId"), domId},
            {QStringLiteral("name"), name}, {QStringLiteral("params"), params}};
}

QJsonObject commitOps(TubeCAD::Workspace::SandboxRpcServer& srv, int id, const QString& summary, const QJsonArray& ops)
{
    return rpcCall(srv, id, QStringLiteral("workspace.stage_or_commit"), {
        {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")}, {QStringLiteral("skipVerify"), true},
        {QStringLiteral("transaction"), QJsonObject{
            {QStringLiteral("schemaVersion"), 1}, {QStringLiteral("actor"), QStringLiteral("UserCard")},
            {QStringLiteral("intentSummary"), summary}, {QStringLiteral("ops"), ops}
        }}
    });
}

bool tcmsHasBrepAndBedg(const QByteArray& pkt)
{
    using namespace TubeCAD::Workspace;
    if (!TcmsPacketInspector::validatePacket(pkt)) return false;
    if (pkt.size() < static_cast<qsizetype>(sizeof(TcmsHeaderV1))) return false;
    TcmsHeaderV1 hdr{};
    std::memcpy(&hdr, pkt.constData(), sizeof(hdr));
    bool hasBrep = false, hasBedg = false;
    const char* raw = pkt.constData();
    for (std::uint32_t i = 0; i < hdr.sectionCount; ++i) {
        TcmsSectionEntry se{};
        std::memcpy(&se, raw + sizeof(TcmsHeaderV1) + i * sizeof(TcmsSectionEntry), sizeof(se));
        if (std::memcmp(se.fourCC, "BREP", 4) == 0 && se.itemCount > 0U) hasBrep = true;
        if (std::memcmp(se.fourCC, "BEDG", 4) == 0 && se.itemCount > 0U) hasBedg = true;
    }
    return hasBrep && hasBedg;
}

QJsonObject makeRectBoxTxJson(double w, double h, double depth)
{
    using namespace TubeCAD;
    Model::Sketch sk(1, Geometry::Plane::XY());
    auto* p0 = sk.addPoint(0.0, 0.0);
    auto* p1 = sk.addPoint(w, 0.0);
    auto* p2 = sk.addPoint(w, h);
    auto* p3 = sk.addPoint(0.0, h);
    sk.addLine(p0, p1);
    sk.addLine(p1, p2);
    sk.addLine(p2, p3);
    sk.addLine(p3, p0);

    Model::CreateSketchOp csOp;
    csOp.sketchId = -101;
    csOp.name = QStringLiteral("BoxSk");
    csOp.supportKind = QStringLiteral("Plane");
    csOp.plane = Geometry::Plane::XY();
    csOp.initialSnapshot = Model::SketchStateSnapshot::capture(sk);

    Model::ParamBag extBag;
    extBag.setObjectRef(QStringLiteral("sketchId"), -101);
    extBag.setLength(QStringLiteral("depthMm"), depth);
    extBag.setEnum(QStringLiteral("directionMode"), QStringLiteral("OneSide"));

    Model::CadTransaction tx;
    tx.actor = Model::CadActorKind::UserCard;
    tx.intentSummary = QStringLiteral("Box100x60x30");
    tx.ops.push_back(std::move(csOp));
    tx.ops.push_back(Model::CreateFeatureOp{-102, QStringLiteral("solid.extrude"), QStringLiteral("SolidBox"), std::move(extBag)});
    return tx.toJson();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    // 0. Architectural invariants & catalog exposure
    check(TubeCAD::Model::FeatureRegistry::instance().allDefinitions().size() == 17ULL,
          "W4-S0.0a: FeatureRegistry == 17 invariant preserved");

    TubeCAD::Workspace::SandboxRpcServer srv;
    srv.setHostFilesystemRestricted(true);

    const auto toolsArr = rpcCall(srv, 1, QStringLiteral("tools/list"), {})
                              .value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray();
    QSet<QString> toolNames;
    for (const auto& tv : toolsArr) toolNames.insert(tv.toObject().value(QStringLiteral("name")).toString());
    check(toolNames.contains(QStringLiteral("cad.sheet_fold_sim")) &&
          toolNames.contains(QStringLiteral("cad.surface_get_cage")),
          "W4-S0.0b: tools/list advertises cad.sheet_fold_sim and cad.surface_get_cage");

    const auto opSchemas = rpcCall(srv, 2, QStringLiteral("workspace.get_catalogs"), {})
                               .value(QStringLiteral("result")).toObject().value(QStringLiteral("domainOpSchemas")).toArray();
    QSet<QString> opIds;
    for (const auto& sv : opSchemas) opIds.insert(sv.toObject().value(QStringLiteral("domainTypeId")).toString());
    check(opIds.contains(QStringLiteral("sheet.convert_solid")) &&
          opIds.contains(QStringLiteral("surface.subd_cage_edit")),
          "W4-S0.0c: workspace.get_catalogs advertises sheet.convert_solid and surface.subd_cage_edit");

    // 1. cad.sheet_fold_sim on U-channel SM1 (0.0 -> 0.5 -> 1.0, TCMS BREP+BEDG, advisoryOnly, 0 Undo mutation)
    const auto smCommit = commitOps(srv, 10, QStringLiteral("UChannelSM1"), QJsonArray{
        makeDomainOp(QStringLiteral("sheet.set_rule"), QStringLiteral("Rule"), {{QStringLiteral("ruleId"), pvStr(QStringLiteral("SS400-2.0-V16"))}}),
        makeDomainOp(QStringLiteral("sheet.base_flange"), QStringLiteral("UChan"), {
            {QStringLiteral("symbolicPartId"), pvInt(-101)},
            {QStringLiteral("widthMm"), pvLen(120.0)}, {QStringLiteral("heightMm"), pvLen(70.0)}
        }),
        makeDomainOp(QStringLiteral("sheet.edge_flange"), QStringLiteral("Flanges"), {
            {QStringLiteral("partId"), pvRef(-101)},
            {QStringLiteral("edgeIndices"), pvList(QJsonArray{0, 2})},
            {QStringLiteral("lengthMm"), pvLen(30.0)}, {QStringLiteral("angleDeg"), pvAng(90.0)}
        })
    });
    check(smCommit.value(QStringLiteral("result")).toObject().value(QStringLiteral("committed")).toBool(false),
          "W4-S0.1a: U-channel SM1 committed");
    const int undoBeforeSim = smCommit.value(QStringLiteral("result")).toObject().value(QStringLiteral("undoDepth")).toInt(-1);
    const QString hashBeforeSim = srv.workspace().computeWorkspaceStateHash();

    QByteArray simTcms0, simTcms50, simTcms100;
    const auto f0 = rpcCall(srv, 11, QStringLiteral("cad.sheet_fold_sim"), {
        {QStringLiteral("partId"), QStringLiteral("SM1")}, {QStringLiteral("progress01"), 0.0},
        {QStringLiteral("checkPunchCollision"), true}, {QStringLiteral("punchType"), QStringLiteral("Gooseneck")},
        {QStringLiteral("returnSceneTcms"), true}
    }, &simTcms0).value(QStringLiteral("result")).toObject();
    const auto f50 = rpcCall(srv, 12, QStringLiteral("cad.sheet_fold_sim"), {
        {QStringLiteral("partId"), 1}, {QStringLiteral("progress01"), 0.5},
        {QStringLiteral("checkPunchCollision"), true}, {QStringLiteral("punchType"), QStringLiteral("Straight")},
        {QStringLiteral("returnSceneTcms"), true}
    }, &simTcms50).value(QStringLiteral("result")).toObject();
    const auto f100 = rpcCall(srv, 13, QStringLiteral("cad.sheet_fold_sim"), {
        {QStringLiteral("progress01"), 1.0}, {QStringLiteral("returnSceneTcms"), true}
    }, &simTcms100).value(QStringLiteral("result")).toObject();

    const double z0 = f0.value(QStringLiteral("bboxHeightZMm")).toDouble(-1.0);
    const double z50 = f50.value(QStringLiteral("bboxHeightZMm")).toDouble(-1.0);
    const double z100 = f100.value(QStringLiteral("bboxHeightZMm")).toDouble(-1.0);
    check(f0.value(QStringLiteral("ok")).toBool() && z0 >= 1.9 && z0 <= 2.1 && z0 < z50 && z50 < z100 && z100 > 25.0,
          "W4-S0.1b: cad.sheet_fold_sim Z height <= 2.1 mm at 0.0 and strictly monotonic to 1.0");
    check(f0.value(QStringLiteral("hasBinaryAttachment")).toBool() && tcmsHasBrepAndBedg(simTcms0) &&
          tcmsHasBrepAndBedg(simTcms50) && tcmsHasBrepAndBedg(simTcms100),
          "W4-S0.1c: cad.sheet_fold_sim attaches valid TCMS v1 (BREP + BEDG) at 0.0, 0.5, 1.0");
    const auto colRep = f0.value(QStringLiteral("collisionReport")).toObject();
    check(colRep.value(QStringLiteral("valid")).toBool() && colRep.value(QStringLiteral("advisoryOnly")).toBool() &&
          colRep.value(QStringLiteral("advisoryLabel")).toString() == QStringLiteral("Advisory Pre-Check"),
          "W4-S0.1d: cad.sheet_fold_sim returns advisoryOnly collision report");
    const auto simBadProg = rpcCall(srv, 14, QStringLiteral("cad.sheet_fold_sim"), {{QStringLiteral("progress01"), QStringLiteral("NaN")}});
    const auto simBadPunch = rpcCall(srv, 15, QStringLiteral("cad.sheet_fold_sim"), {
        {QStringLiteral("progress01"), 0.5}, {QStringLiteral("checkPunchCollision"), true}, {QStringLiteral("punchType"), QStringLiteral("Banana")}
    });
    const auto simClampLo = rpcRes(srv, 16, QStringLiteral("cad.sheet_fold_sim"), {{QStringLiteral("progress01"), -0.5}});
    const auto simClampHi = rpcRes(srv, 17, QStringLiteral("cad.sheet_fold_sim"), {{QStringLiteral("progress01"), 1.5}});
    check(errCodeOf(simBadProg) == QStringLiteral("ERR_SM_INVALID_PARAM") &&
          errCodeOf(simBadPunch) == QStringLiteral("ERR_SM_INVALID_PARAM") &&
          simClampLo.value(QStringLiteral("progress01")).toDouble(-1.0) == 0.0 && simClampHi.value(QStringLiteral("progress01")).toDouble(-1.0) == 1.0,
          "W4-S0.1f: cad.sheet_fold_sim rejects non-numeric progress01 / invalid punchType and clamps finite out-of-range");
    check(srv.workspace().computeWorkspaceStateHash() == hashBeforeSim &&
          undoBeforeSim == 1 && !srv.workspace().sheetMetalAssembly().empty(),
          "W4-S0.1e: cad.sheet_fold_sim does not mutate workspace hash or Undo stack");

    // 2. sheet.convert_solid on 100x60x30 box + 5-Layer DXF + sheet.unfold_step in RAM (MIME base64 & bodyId, rolled-back guard)
    (void)rpcCall(srv, 20, QStringLiteral("workspace.load"), {});
    const auto boxRes = rpcCall(srv, 21, QStringLiteral("workspace.stage_or_commit"), {
        {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")}, {QStringLiteral("skipVerify"), true},
        {QStringLiteral("transaction"), makeRectBoxTxJson(100.0, 60.0, 30.0)}
    });
    check(isCommitted(boxRes), "W4-S0.2a: Solid box B1 (100x60x30) created");
    // Rolled-back solid must be rejected by sheet.convert_solid
    (void)rpcCall(srv, 210, QStringLiteral("workspace.stage_or_commit"), {
        {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")}, {QStringLiteral("skipVerify"), true},
        {QStringLiteral("transaction"), QJsonObject{
            {QStringLiteral("schemaVersion"), 1}, {QStringLiteral("actor"), QStringLiteral("UserCard")},
            {QStringLiteral("intentSummary"), QStringLiteral("RB0")},
            {QStringLiteral("ops"), QJsonArray{QJsonObject{{QStringLiteral("op"), QStringLiteral("SetRollbackIndexOp")}, {QStringLiteral("afterRollbackIndex"), 0}}}}
        }}
    });
    const auto convRb = commitOps(srv, 211, QStringLiteral("ConvRB"), QJsonArray{
        makeDomainOp(QStringLiteral("sheet.convert_solid"), QStringLiteral("RB"), {{QStringLiteral("bodyId"), pvInt(2)}})
    });
    check(convRb.contains(QStringLiteral("error")), "W4-S0.2a2: sheet.convert_solid rejects rolled-back solid feature");
    (void)rpcCall(srv, 212, QStringLiteral("workspace.undo"), {});

    const QString hashBeforeConvert = srv.workspace().computeWorkspaceStateHash();
    const auto convRes = commitOps(srv, 22, QStringLiteral("ConvertSolid"), QJsonArray{
        makeDomainOp(QStringLiteral("sheet.convert_solid"), QStringLiteral("BoxTray"), {
            {QStringLiteral("bodyId"), pvStr(QStringLiteral("B1"))}, {QStringLiteral("thicknessMm"), pvLen(2.0)},
            {QStringLiteral("insideRadiusMm"), pvLen(2.0)}, {QStringLiteral("ripGapMm"), pvLen(0.5)}, {QStringLiteral("keepOriginalBody"), pvBool(true)}
        })
    });
    check(isCommitted(convRes), "W4-S0.2b: sheet.convert_solid converts B1 into SM1");
    const auto convBends = rpcRes(srv, 23, QStringLiteral("cad.sheet_bend_table"), {});
    const auto convDxf = rpcRes(srv, 24, QStringLiteral("cad.export_sheet_dxf"), {{QStringLiteral("includeDxfBase64"), true}});
    check(convBends.value(QStringLiteral("totalBendCount")).toInt() >= 1 && convDxf.value(QStringLiteral("ok")).toBool() &&
          convDxf.value(QStringLiteral("outerSegmentCount")).toInt() >= 4,
          "W4-S0.2c: Converted SM1 has bendCount >= 1 and exports valid 5-Layer DXF");
    const auto undoConv = rpcRes(srv, 25, QStringLiteral("workspace.undo"), {});
    check(undoConv.value(QStringLiteral("undone")).toBool() && srv.workspace().computeWorkspaceStateHash() == hashBeforeConvert,
          "W4-S0.2d: workspace.undo restores exact stateHash before sheet.convert_solid");
    (void)rpcCall(srv, 26, QStringLiteral("workspace.redo"), {});

    const QString thickBoxB64 = rpcRes(srv, 260, QStringLiteral("workspace.export_step_bytes"), {
        {QStringLiteral("includeSolidBodies"), true}, {QStringLiteral("includeTubeMembers"), false},
        {QStringLiteral("includeSheetMetal"), false}, {QStringLiteral("encoding"), QStringLiteral("base64")}
    }).value(QStringLiteral("stepBase64")).toString();
    const QString stepB64 = rpcRes(srv, 27, QStringLiteral("workspace.export_step_bytes"), {
        {QStringLiteral("includeSolidBodies"), false}, {QStringLiteral("includeTubeMembers"), false},
        {QStringLiteral("includeSheetMetal"), true}, {QStringLiteral("encoding"), QStringLiteral("base64")}
    }).value(QStringLiteral("stepBase64")).toString();
    QString mimeStepB64;
    for (qsizetype i = 0; i < stepB64.size(); i += 76) {
        if (i > 0) mimeStepB64.append(QLatin1String("\r\n"));
        mimeStepB64.append(stepB64.mid(i, 76));
    }
    check(!stepB64.isEmpty(), "W4-S0.2e: Exported SM1 STEP bytes to RAM base64");

    (void)rpcCall(srv, 28, QStringLiteral("workspace.load"), {});
    const auto unfoldB64 = commitOps(srv, 29, QStringLiteral("UnfoldStepRam"), QJsonArray{
        makeDomainOp(QStringLiteral("sheet.unfold_step"), QStringLiteral("RamUnfolded"), {{QStringLiteral("stepBase64"), pvStr(mimeStepB64)}})
    });
    const auto unfoldThick = commitOps(srv, 290, QStringLiteral("RejectThick"), QJsonArray{
        makeDomainOp(QStringLiteral("sheet.unfold_step"), QStringLiteral("Thick"), {{QStringLiteral("stepBase64"), pvStr(thickBoxB64)}})
    });
    const auto unfoldBends = rpcRes(srv, 30, QStringLiteral("cad.sheet_bend_table"), {});
    const auto unfoldDxf = rpcRes(srv, 31, QStringLiteral("cad.export_sheet_dxf"), {});
    check(isCommitted(unfoldB64) && unfoldThick.contains(QStringLiteral("error")) &&
          unfoldBends.value(QStringLiteral("totalBendCount")).toInt() >= 1 && unfoldDxf.value(QStringLiteral("ok")).toBool(),
          "W4-S0.2f: sheet.unfold_step handles MIME multiline stepBase64 in RAM and rejects non-sheet thick solid");

    (void)rpcCall(srv, 32, QStringLiteral("workspace.load"), {});
    const auto impResp = rpcRes(srv, 33, QStringLiteral("workspace.import_step_bytes"), {
        {QStringLiteral("stepBase64"), stepB64}, {QStringLiteral("name"), QStringLiteral("ThinSheetBody")}
    });
    const auto unfoldBody = commitOps(srv, 34, QStringLiteral("UnfoldBodyId"), QJsonArray{
        makeDomainOp(QStringLiteral("sheet.unfold_step"), QStringLiteral("BodyUnfolded"), {{QStringLiteral("bodyId"), pvStr(QStringLiteral("B1"))}})
    });
    check(impResp.value(QStringLiteral("imported")).toBool() && isCommitted(unfoldBody) &&
          srv.workspace().sheetMetalAssembly().parts().size() == 1U,
          "W4-S0.2g: sheet.unfold_step(bodyId) unfolds in-scene solid body in RAM");

    // 3. cad.surface_get_cage + includeDeviationMap + syntheticPreset:"Cylindrical"
    (void)rpcCall(srv, 40, QStringLiteral("workspace.load"), {});
    const auto sfCommit = commitOps(srv, 41, QStringLiteral("SubDPatch"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_primitive"), QStringLiteral("Fairing"), {
            {QStringLiteral("symbolicFeatureId"), pvInt(-101)},
            {QStringLiteral("primitiveKind"), pvStr(QStringLiteral("CurvedPatch"))},
            {QStringLiteral("sizeXMm"), pvLen(160.0)}, {QStringLiteral("sizeYMm"), pvLen(120.0)},
            {QStringLiteral("nx"), pvInt(4)}, {QStringLiteral("ny"), pvInt(4)}, {QStringLiteral("bulgeMm"), pvLen(16.0)},
            {QStringLiteral("keepOpenShell"), pvBool(true)}
        }),
        makeDomainOp(QStringLiteral("surface.crease_edges"), QStringLiteral("Crease"), {
            {QStringLiteral("featureId"), pvRef(-101)}, {QStringLiteral("selectionMode"), pvStr(QStringLiteral("Boundary"))},
            {QStringLiteral("creasePercent"), pvLen(80.0)}
        })
    });
    check(sfCommit.value(QStringLiteral("result")).toObject().value(QStringLiteral("committed")).toBool(),
          "W4-S0.3a: Sub-D CurvedPatch + Crease committed");

    const auto cageNoScan = rpcCall(srv, 419, QStringLiteral("cad.surface_get_cage"), {{QStringLiteral("includeDeviationMap"), true}}).value(QStringLiteral("result")).toObject();
    const auto nsStats = cageNoScan.value(QStringLiteral("deviationStats")).toObject();
    check(cageNoScan.value(QStringLiteral("ok")).toBool() && !cageNoScan.value(QStringLiteral("hasTargetScan")).toBool(true) &&
          nsStats.value(QStringLiteral("rmsMm")).toDouble(-1.0) == 0.0 && nsStats.value(QStringLiteral("maxMm")).toDouble(-1.0) == 0.0,
          "W4-S0.3a2: cad.surface_get_cage(includeDeviationMap) without scan/preset reports hasTargetScan=false & 0 deviation");

    const auto cageRes = rpcCall(srv, 42, QStringLiteral("cad.surface_get_cage"), {
        {QStringLiteral("useActiveLod"), true},
        {QStringLiteral("includeDeviationMap"), true},
        {QStringLiteral("syntheticPreset"), QStringLiteral("Cylindrical")}
    }).value(QStringLiteral("result")).toObject();
    const int vCount = cageRes.value(QStringLiteral("vertexCount")).toInt();
    const auto devs = cageRes.value(QStringLiteral("vertexDeviationsMm")).toArray();
    bool allDevFinite = (devs.size() == vCount && vCount == 25);
    for (const auto& dv : devs) {
        if (!dv.isDouble() || !std::isfinite(dv.toDouble())) allDevFinite = false;
    }
    const auto dStats = cageRes.value(QStringLiteral("deviationStats")).toObject();
    check(cageRes.value(QStringLiteral("ok")).toBool() && cageRes.value(QStringLiteral("hasTargetScan")).toBool(false) &&
          vCount == 25 && cageRes.value(QStringLiteral("quadCount")).toInt() == 16 &&
          cageRes.value(QStringLiteral("vertices")).toArray().size() == 25 &&
          cageRes.value(QStringLiteral("faces")).toArray().size() == 16 &&
          !cageRes.value(QStringLiteral("edgeCreases")).toArray().isEmpty() &&
          cageRes.value(QStringLiteral("faceRegions")).toArray().size() == 16 &&
          allDevFinite && std::isfinite(dStats.value(QStringLiteral("rmsMm")).toDouble()),
          "W4-S0.3b: cad.surface_get_cage returns full cage + finite per-vertex deviations & stats");

    // 4. surface.subd_cage_edit: MoveVertices (L0 & L1 Darboux + Undo), Pin/Unpin, SetFaceRegion, Extrude, Subdivide, Delete
    const auto vArr0 = cageRes.value(QStringLiteral("vertices")).toArray();
    const double z12Before = (vArr0.size() > 12) ? vArr0[12].toArray()[2].toDouble() : 0.0;
    const QString hashBeforeL0Move = srv.workspace().computeWorkspaceStateHash();
    const auto moveL0 = commitOps(srv, 50, QStringLiteral("MoveL0"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("MoveV12"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("MoveVertices"))},
            {QStringLiteral("vertexDeltasJson"), pvStr(QStringLiteral("[[12, 0.0, 0.0, 15.0]]"))},
            {QStringLiteral("useActiveLod"), pvBool(false)}
        })
    });
    const auto cageAfterL0 = rpcCall(srv, 51, QStringLiteral("cad.surface_get_cage"), {}).value(QStringLiteral("result")).toObject();
    const auto vArr1 = cageAfterL0.value(QStringLiteral("vertices")).toArray();
    const double z12After = (vArr1.size() > 12) ? vArr1[12].toArray()[2].toDouble() : 0.0;
    check(moveL0.value(QStringLiteral("result")).toObject().value(QStringLiteral("committed")).toBool() &&
          std::abs((z12After - z12Before) - 15.0) < 1e-3,
          "W4-S0.4a: surface.subd_cage_edit(MoveVertices L0) moves V12 by +15 mm");
    (void)rpcCall(srv, 52, QStringLiteral("workspace.undo"), {});
    check(srv.workspace().computeWorkspaceStateHash() == hashBeforeL0Move,
          "W4-S0.4b: 1-step Undo restores exact stateHash before L0 MoveVertices");

    // Enable L1 LOD, move L1 vertex with Darboux encoding, verify & Undo
    const auto lodOn = commitOps(srv, 53, QStringLiteral("EnableL1"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_multires_lod"), QStringLiteral("LodL1"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("SetLevel"))}, {QStringLiteral("level"), pvInt(1)}
        })
    });
    const auto cageL1Before = rpcCall(srv, 54, QStringLiteral("cad.surface_get_cage"), {{QStringLiteral("useActiveLod"), true}}).value(QStringLiteral("result")).toObject();
    const int vL1Count = cageL1Before.value(QStringLiteral("vertexCount")).toInt();
    const auto vL1Arr0 = cageL1Before.value(QStringLiteral("vertices")).toArray();
    const double z40Before = (vL1Arr0.size() > 40) ? vL1Arr0[40].toArray()[2].toDouble() : 0.0;
    const QString hashBeforeL1Move = srv.workspace().computeWorkspaceStateHash();
    const auto moveL1 = commitOps(srv, 55, QStringLiteral("MoveL1"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("MoveL1V40"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("MoveVertices"))},
            {QStringLiteral("vertexDeltasJson"), pvStr(QStringLiteral("[[40, 0.0, 0.0, 6.0]]"))},
            {QStringLiteral("useActiveLod"), pvBool(true)}
        })
    });
    const auto cageL1After = rpcCall(srv, 56, QStringLiteral("cad.surface_get_cage"), {{QStringLiteral("useActiveLod"), true}}).value(QStringLiteral("result")).toObject();
    const auto vL1Arr1 = cageL1After.value(QStringLiteral("vertices")).toArray();
    const double z40After = (vL1Arr1.size() > 40) ? vL1Arr1[40].toArray()[2].toDouble() : 0.0;
    const auto lodInfo = rpcCall(srv, 57, QStringLiteral("cad.surface_lod_info"), {}).value(QStringLiteral("result")).toObject();
    check(lodOn.value(QStringLiteral("result")).toObject().value(QStringLiteral("committed")).toBool() &&
          vL1Count == 81 && moveL1.value(QStringLiteral("result")).toObject().value(QStringLiteral("committed")).toBool() &&
          std::abs((z40After - z40Before) - 6.0) < 1e-3 &&
          lodInfo.value(QStringLiteral("totalStoredDeltaCount")).toInt() >= 1,
          "W4-S0.4c: surface.subd_cage_edit(MoveVertices L1 Darboux) moves V40 by +6 mm and encodes sparse delta");
    (void)rpcCall(srv, 58, QStringLiteral("workspace.undo"), {});
    check(srv.workspace().computeWorkspaceStateHash() == hashBeforeL1Move,
          "W4-S0.4d: 1-step Undo restores exact stateHash before L1 Darboux MoveVertices");
    (void)rpcCall(srv, 59, QStringLiteral("workspace.undo"), {}); // Back to L0

    // PinVertices, UnpinVertices, SetFaceRegion, ExtrudeFaces, Subdivide, DeleteFaces
    const auto pinRes = commitOps(srv, 60, QStringLiteral("PinAndRegion"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("Pin"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("PinVertices"))}, {QStringLiteral("vertexIndices"), pvList(QJsonArray{0, 1})}
        }),
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("Unpin"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("UnpinVertices"))}, {QStringLiteral("vertexIndices"), pvList(QJsonArray{1})}
        }),
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("Region"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("SetFaceRegion"))},
            {QStringLiteral("faceIndices"), pvList(QJsonArray{0, 1})}, {QStringLiteral("regionId"), pvInt(2)}
        })
    });
    const auto cagePR = rpcCall(srv, 61, QStringLiteral("cad.surface_get_cage"), {}).value(QStringLiteral("result")).toObject();
    check(pinRes.value(QStringLiteral("result")).toObject().value(QStringLiteral("committed")).toBool() &&
          cagePR.value(QStringLiteral("pinnedVertices")).toArray() == QJsonArray{0} &&
          cagePR.value(QStringLiteral("faceRegions")).toArray()[0].toInt() == 2 &&
          cagePR.value(QStringLiteral("faceRegions")).toArray()[1].toInt() == 2,
          "W4-S0.4e: PinVertices, UnpinVertices, SetFaceRegion update cage cleanly");

    const auto extRes = commitOps(srv, 62, QStringLiteral("ExtrudeFace"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("Ext"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("ExtrudeFaces"))}, {QStringLiteral("faceIndices"), pvList(QJsonArray{5})}, {QStringLiteral("extrudeDistanceMm"), pvLen(10.0)}
        })});
    const int facesAfterExt = rpcRes(srv, 63, QStringLiteral("cad.surface_get_cage"), {}).value(QStringLiteral("faces")).toArray().size();
    const auto subRes = commitOps(srv, 64, QStringLiteral("SubdivideFace"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("Sub"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("Subdivide"))}, {QStringLiteral("faceIndices"), pvList(QJsonArray{0})}
        })});
    const int facesAfterSub = rpcRes(srv, 65, QStringLiteral("cad.surface_get_cage"), {}).value(QStringLiteral("faces")).toArray().size();
    const auto delRes = commitOps(srv, 66, QStringLiteral("DeleteFace"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("Del"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("DeleteFaces"))}, {QStringLiteral("faceIndices"), pvList(QJsonArray{0})}
        })});
    const int facesAfterDel = rpcRes(srv, 67, QStringLiteral("cad.surface_get_cage"), {}).value(QStringLiteral("faces")).toArray().size();
    check(isCommitted(extRes) && facesAfterExt == 20 && isCommitted(subRes) && facesAfterSub > facesAfterExt &&
          isCommitted(delRes) && facesAfterDel == facesAfterSub - 1,
          "W4-S0.4f: ExtrudeFaces (+4), Subdivide (+3), DeleteFaces (-1) mutate topology cleanly");

    // InternalSymmetry mirroring & non-collapse clamp + Undo
    (void)rpcCall(srv, 670, QStringLiteral("workspace.load"), {});
    (void)commitOps(srv, 671, QStringLiteral("SymSetup"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_primitive"), QStringLiteral("SymP"), {
            {QStringLiteral("primitiveKind"), pvStr(QStringLiteral("Plane"))}, {QStringLiteral("sizeXMm"), pvLen(160.0)},
            {QStringLiteral("sizeYMm"), pvLen(120.0)}, {QStringLiteral("nx"), pvInt(4)}, {QStringLiteral("ny"), pvInt(2)}, {QStringLiteral("keepOpenShell"), pvBool(true)}}),
        makeDomainOp(QStringLiteral("surface.live_symmetry"), QStringLiteral("SymYZ"), {
            {QStringLiteral("planeName"), pvStr(QStringLiteral("YZ"))}, {QStringLiteral("mode"), pvStr(QStringLiteral("InternalSymmetry"))}, {QStringLiteral("weldToleranceMm"), pvLen(0.5)}})});
    const auto symVerts0 = rpcRes(srv, 672, QStringLiteral("cad.surface_get_cage"), {}).value(QStringLiteral("vertices")).toArray();
    int vPos = -1, vNeg = -1;
    for (int i = 0; i < symVerts0.size(); ++i) {
        const auto p = symVerts0[i].toArray();
        if (std::abs(p[0].toDouble() - 40.0) < 0.1 && std::abs(p[1].toDouble()) < 0.1) vPos = i;
        if (std::abs(p[0].toDouble() + 40.0) < 0.1 && std::abs(p[1].toDouble()) < 0.1) vNeg = i;
    }
    const QString hashBeforeSymMove = srv.workspace().computeWorkspaceStateHash();
    const auto symOut = commitOps(srv, 673, QStringLiteral("SymOut"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("M"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("MoveVertices"))}, {QStringLiteral("vertexDeltasJson"), pvStr(QStringLiteral("[[%1, 10.0, 0.0, 5.0]]").arg(vPos))}})});
    const auto symVerts1 = rpcRes(srv, 674, QStringLiteral("cad.surface_get_cage"), {}).value(QStringLiteral("vertices")).toArray();
    (void)rpcCall(srv, 675, QStringLiteral("workspace.undo"), {});
    const bool symUndoOk = (srv.workspace().computeWorkspaceStateHash() == hashBeforeSymMove);
    const auto symCross = commitOps(srv, 676, QStringLiteral("SymCross"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("MX"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("MoveVertices"))}, {QStringLiteral("vertexDeltasJson"), pvStr(QStringLiteral("[[%1, -100.0, 0.0, 10.0]]").arg(vPos))}})});
    const auto symVerts2 = rpcRes(srv, 677, QStringLiteral("cad.surface_get_cage"), {}).value(QStringLiteral("vertices")).toArray();
    check(vPos >= 0 && vNeg >= 0 && isCommitted(symOut) && std::abs(symVerts1[vPos].toArray()[0].toDouble() - 50.0) < 1e-3 &&
          std::abs(symVerts1[vNeg].toArray()[0].toDouble() + 50.0) < 1e-3 && symUndoOk && isCommitted(symCross) &&
          symVerts2[vPos].toArray()[0].toDouble() > 0.5 && symVerts2[vNeg].toArray()[0].toDouble() < -0.5,
          "W4-S0.4g: InternalSymmetry mirrors outward drag, Undo restores both, cross-plane clamps without collapse");

    // L2 Darboux + Wave 2 PowerShell/Dim clearing on DeleteFaces + Undo restoration
    (void)rpcCall(srv, 680, QStringLiteral("workspace.load"), {});
    (void)commitOps(srv, 681, QStringLiteral("L2Setup"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_primitive"), QStringLiteral("L2P"), {
            {QStringLiteral("primitiveKind"), pvStr(QStringLiteral("CurvedPatch"))}, {QStringLiteral("sizeXMm"), pvLen(120.0)},
            {QStringLiteral("sizeYMm"), pvLen(100.0)}, {QStringLiteral("nx"), pvInt(2)}, {QStringLiteral("ny"), pvInt(2)},
            {QStringLiteral("bulgeMm"), pvLen(10.0)}, {QStringLiteral("keepOpenShell"), pvBool(true)}}),
        makeDomainOp(QStringLiteral("surface.subd_multires_lod"), QStringLiteral("L2"), {{QStringLiteral("action"), pvStr(QStringLiteral("SetLevel"))}, {QStringLiteral("level"), pvInt(2)}})});
    const auto cL2a = rpcRes(srv, 682, QStringLiteral("cad.surface_get_cage"), {{QStringLiteral("useActiveLod"), true}});
    const double zL2Before = cL2a.value(QStringLiteral("vertices")).toArray()[40].toArray()[2].toDouble();
    const QString hashL2 = srv.workspace().computeWorkspaceStateHash();
    const auto mL2 = commitOps(srv, 683, QStringLiteral("MoveL2"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("ML2"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("MoveVertices"))}, {QStringLiteral("vertexDeltasJson"), pvStr(QStringLiteral("[[40, 0.0, 0.0, 5.0]]"))}, {QStringLiteral("useActiveLod"), pvBool(true)}})});
    const auto cL2b = rpcRes(srv, 684, QStringLiteral("cad.surface_get_cage"), {{QStringLiteral("useActiveLod"), true}});
    (void)rpcCall(srv, 685, QStringLiteral("workspace.undo"), {});
    check(cL2a.value(QStringLiteral("activeEditLevel")).toInt() == 2 && cL2a.value(QStringLiteral("quadCount")).toInt() == 64 && isCommitted(mL2) &&
          std::abs((cL2b.value(QStringLiteral("vertices")).toArray()[40].toArray()[2].toDouble() - zL2Before) - 5.0) < 1e-3 &&
          srv.workspace().computeWorkspaceStateHash() == hashL2,
          "W4-S0.4h: surface.subd_cage_edit(MoveVertices L2 Darboux) moves L2 vertex and 1-step Undo restores hash");

    (void)commitOps(srv, 686, QStringLiteral("DimAndPS"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_multires_lod"), QStringLiteral("ClrL"), {{QStringLiteral("action"), pvStr(QStringLiteral("Clear"))}}),
        makeDomainOp(QStringLiteral("surface.subd_dimension_solve"), QStringLiteral("Dim"), {
            {QStringLiteral("enabled"), pvBool(true)}, {QStringLiteral("constraintsJson"), pvStr(QStringLiteral("[{\"id\":1,\"kind\":\"EdgeLengthMm\",\"vA\":0,\"vB\":1,\"targetValue\":65.0}]"))}}),
        makeDomainOp(QStringLiteral("surface.subd_power_shell"), QStringLiteral("PS"), {
            {QStringLiteral("enabled"), pvBool(true)}, {QStringLiteral("thicknessMm"), pvLen(2.5)}, {QStringLiteral("openFaceIndices"), pvList(QJsonArray{3})}})});
    const QString hashBeforePsDel = srv.workspace().computeWorkspaceStateHash();
    const auto delPs = commitOps(srv, 687, QStringLiteral("DelF3"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("Del3"), {{QStringLiteral("action"), pvStr(QStringLiteral("DeleteFaces"))}, {QStringLiteral("faceIndices"), pvList(QJsonArray{3})}})});
    const auto dimAfterDel = rpcRes(srv, 688, QStringLiteral("cad.surface_dimension_check"), {});
    (void)rpcCall(srv, 689, QStringLiteral("workspace.undo"), {});
    check(isCommitted(delPs) && dimAfterDel.value(QStringLiteral("totalConstraintCount")).toInt() == 0 &&
          srv.workspace().computeWorkspaceStateHash() == hashBeforePsDel,
          "W4-S0.4i: DeleteFaces clears topology-bound PowerShell & Dimensions without breaking feature, and Undo restores all");

    // 5. Negative guards (clean errors, 0 cage corruption)
    const QString hashBeforeNeg = srv.workspace().computeWorkspaceStateHash();
    const auto badSim = rpcCall(srv, 70, QStringLiteral("cad.sheet_fold_sim"), {{QStringLiteral("partId"), 999}});
    check(errCodeOf(badSim) == QStringLiteral("ERR_SM_PART_NOT_FOUND"), "W4-S0.5a: cad.sheet_fold_sim(partId=999) returns ERR_SM_PART_NOT_FOUND");
    const auto badCage = rpcCall(srv, 71, QStringLiteral("cad.surface_get_cage"), {{QStringLiteral("featureId"), 999}});
    check(errCodeOf(badCage) == QStringLiteral("ERR_SURFACE_FEATURE_NOT_FOUND"), "W4-S0.5b: cad.surface_get_cage(featureId=999) returns ERR_SURFACE_FEATURE_NOT_FOUND");

    const auto badOobVert = commitOps(srv, 72, QStringLiteral("BadVert"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("OOB"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("MoveVertices"))}, {QStringLiteral("vertexDeltasJson"), pvStr(QStringLiteral("[[9999, 1.0, 2.0, 3.0]]"))}})});
    const auto badAct = commitOps(srv, 73, QStringLiteral("BadAction"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("BadAct"), {{QStringLiteral("action"), pvStr(QStringLiteral("ExplodeCage"))}})});
    const auto badExtZero = commitOps(srv, 731, QStringLiteral("ZeroExt"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("ZeroExt"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("ExtrudeFaces"))}, {QStringLiteral("faceIndices"), pvList(QJsonArray{0})},
            {QStringLiteral("extrudeDistanceMm"), pvLen(0.0)}, {QStringLiteral("scaleFactor"), pvLen(1.0)}})});
    const auto badExtScale = commitOps(srv, 732, QStringLiteral("NegScale"), QJsonArray{
        makeDomainOp(QStringLiteral("surface.subd_cage_edit"), QStringLiteral("NegScale"), {
            {QStringLiteral("action"), pvStr(QStringLiteral("ExtrudeFaces"))}, {QStringLiteral("faceIndices"), pvList(QJsonArray{0})},
            {QStringLiteral("extrudeDistanceMm"), pvLen(10.0)}, {QStringLiteral("scaleFactor"), pvLen(-2.0)}})});
    const auto badBody = commitOps(srv, 74, QStringLiteral("BadBody"), QJsonArray{
        makeDomainOp(QStringLiteral("sheet.convert_solid"), QStringLiteral("Bad"), {{QStringLiteral("bodyId"), pvInt(999)}})});
    const auto badB64 = commitOps(srv, 75, QStringLiteral("BadStepB64"), QJsonArray{
        makeDomainOp(QStringLiteral("sheet.unfold_step"), QStringLiteral("Bad"), {{QStringLiteral("stepBase64"), pvStr(QStringLiteral("!!!NOT_BASE64!!!"))}})});
    check(badOobVert.contains(QStringLiteral("error")) && badAct.contains(QStringLiteral("error")) &&
          badExtZero.contains(QStringLiteral("error")) && badExtScale.contains(QStringLiteral("error")) &&
          badBody.contains(QStringLiteral("error")) && badB64.contains(QStringLiteral("error")) &&
          srv.workspace().computeWorkspaceStateHash() == hashBeforeNeg,
          "W4-S0.5c: OOB vertex, bad action, zero/neg-scale extrude, bad bodyId & bad stepBase64 fail cleanly with 0 corruption");

    std::cout << "WebP4InteractiveBridgeTest complete: failures=" << g_failures << "\n";
    return g_failures == 0 ? 0 : 1;
}
