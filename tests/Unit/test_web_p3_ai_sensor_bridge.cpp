// tests/Unit/test_web_p3_ai_sensor_bridge.cpp
// W3-T0: Headless TDD Acceptance Gate for Web-P3 AI Visual Sensor & Ghost Cleanup Micro-Bridge (G1..G3, SPEC-WEB-P3-v1.0).

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Workspace/CpuOrthoIdShader.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#include <TubeCAD/Workspace/TcmsFormatV1.h>
#include <TubeCAD/Workspace/WebSceneTessellator.h>

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>

using namespace TubeCAD;

namespace {

QJsonObject rpcCall(Workspace::SandboxRpcServer& srv, int id, const QString& method, const QJsonObject& params = {})
{
    return srv.handleJsonRpcRequest(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), params}
    });
}

QJsonObject pvLen(double mm)
{
    return QJsonObject{
        {QStringLiteral("kind"), QStringLiteral("LengthMm")},
        {QStringLiteral("val"), mm},
        {QStringLiteral("expr"), QString::number(mm, 'g', 12) + QStringLiteral(" mm")}
    };
}

QJsonObject pvBool(bool v)
{
    return QJsonObject{{QStringLiteral("kind"), QStringLiteral("Boolean")}, {QStringLiteral("val"), v}};
}

QJsonObject pvInt(int v)
{
    return QJsonObject{{QStringLiteral("kind"), QStringLiteral("Integer")}, {QStringLiteral("val"), v}};
}

QJsonObject pvStr(const QString& s)
{
    return QJsonObject{{QStringLiteral("kind"), QStringLiteral("String")}, {QStringLiteral("val"), s}};
}

QJsonObject pvEnum(const QString& s, int idx = 0)
{
    return QJsonObject{{QStringLiteral("kind"), QStringLiteral("EnumChoice")}, {QStringLiteral("val"), s}, {QStringLiteral("idx"), idx}};
}

QJsonObject pvObjRef(int id)
{
    return QJsonObject{{QStringLiteral("kind"), QStringLiteral("ObjectIdRef")}, {QStringLiteral("val"), id}};
}

QJsonObject pvVec3(double x, double y, double z)
{
    return QJsonObject{{QStringLiteral("kind"), QStringLiteral("Vec3Mm")}, {QStringLiteral("val"), QJsonArray{x, y, z}}};
}

QJsonObject buildBoltedFlangeTx()
{
    // 120x80 plate with 4 M10 bolt holes (dia 11mm, fixed & radius-constrained -> DOF=0) extruded 10mm on XY plane
    QJsonArray points{
        QJsonObject{{QStringLiteral("id"), 1}, {QStringLiteral("x"), -60.0}, {QStringLiteral("y"), -40.0}, {QStringLiteral("c"), false}},
        QJsonObject{{QStringLiteral("id"), 2}, {QStringLiteral("x"), 60.0},  {QStringLiteral("y"), -40.0}, {QStringLiteral("c"), false}},
        QJsonObject{{QStringLiteral("id"), 3}, {QStringLiteral("x"), 60.0},  {QStringLiteral("y"), 40.0},  {QStringLiteral("c"), false}},
        QJsonObject{{QStringLiteral("id"), 4}, {QStringLiteral("x"), -60.0}, {QStringLiteral("y"), 40.0},  {QStringLiteral("c"), false}},
        QJsonObject{{QStringLiteral("id"), 9},  {QStringLiteral("x"), -40.0}, {QStringLiteral("y"), -22.0}, {QStringLiteral("c"), true}},
        QJsonObject{{QStringLiteral("id"), 11}, {QStringLiteral("x"), 40.0},  {QStringLiteral("y"), -22.0}, {QStringLiteral("c"), true}},
        QJsonObject{{QStringLiteral("id"), 13}, {QStringLiteral("x"), 40.0},  {QStringLiteral("y"), 22.0},  {QStringLiteral("c"), true}},
        QJsonObject{{QStringLiteral("id"), 15}, {QStringLiteral("x"), -40.0}, {QStringLiteral("y"), 22.0},  {QStringLiteral("c"), true}}
    };
    QJsonArray lines{
        QJsonObject{{QStringLiteral("id"), 5}, {QStringLiteral("s"), 1}, {QStringLiteral("e"), 2}, {QStringLiteral("c"), false}},
        QJsonObject{{QStringLiteral("id"), 6}, {QStringLiteral("s"), 2}, {QStringLiteral("e"), 3}, {QStringLiteral("c"), false}},
        QJsonObject{{QStringLiteral("id"), 7}, {QStringLiteral("s"), 3}, {QStringLiteral("e"), 4}, {QStringLiteral("c"), false}},
        QJsonObject{{QStringLiteral("id"), 8}, {QStringLiteral("s"), 4}, {QStringLiteral("e"), 1}, {QStringLiteral("c"), false}}
    };
    QJsonArray circles{
        QJsonObject{{QStringLiteral("id"), 10}, {QStringLiteral("center"), 9},  {QStringLiteral("r"), 5.5}, {QStringLiteral("c"), false}},
        QJsonObject{{QStringLiteral("id"), 12}, {QStringLiteral("center"), 11}, {QStringLiteral("r"), 5.5}, {QStringLiteral("c"), false}},
        QJsonObject{{QStringLiteral("id"), 14}, {QStringLiteral("center"), 13}, {QStringLiteral("r"), 5.5}, {QStringLiteral("c"), false}},
        QJsonObject{{QStringLiteral("id"), 16}, {QStringLiteral("center"), 15}, {QStringLiteral("r"), 5.5}, {QStringLiteral("c"), false}}
    };
    QJsonArray constraints{
        QJsonObject{{QStringLiteral("id"), 1},  {QStringLiteral("type"), 1},  {QStringLiteral("e1"), 1},  {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 0.0}},
        QJsonObject{{QStringLiteral("id"), 2},  {QStringLiteral("type"), 2},  {QStringLiteral("e1"), 5},  {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 0.0}},
        QJsonObject{{QStringLiteral("id"), 3},  {QStringLiteral("type"), 3},  {QStringLiteral("e1"), 6},  {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 0.0}},
        QJsonObject{{QStringLiteral("id"), 4},  {QStringLiteral("type"), 2},  {QStringLiteral("e1"), 7},  {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 0.0}},
        QJsonObject{{QStringLiteral("id"), 5},  {QStringLiteral("type"), 3},  {QStringLiteral("e1"), 8},  {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 0.0}},
        QJsonObject{{QStringLiteral("id"), 6},  {QStringLiteral("type"), 10}, {QStringLiteral("e1"), 1},  {QStringLiteral("e2"), 2},  {QStringLiteral("val"), 120.0}},
        QJsonObject{{QStringLiteral("id"), 7},  {QStringLiteral("type"), 10}, {QStringLiteral("e1"), 2},  {QStringLiteral("e2"), 3},  {QStringLiteral("val"), 80.0}},
        QJsonObject{{QStringLiteral("id"), 8},  {QStringLiteral("type"), 1},  {QStringLiteral("e1"), 9},  {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 0.0}},
        QJsonObject{{QStringLiteral("id"), 9},  {QStringLiteral("type"), 12}, {QStringLiteral("e1"), 10}, {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 5.5}},
        QJsonObject{{QStringLiteral("id"), 10}, {QStringLiteral("type"), 1},  {QStringLiteral("e1"), 11}, {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 0.0}},
        QJsonObject{{QStringLiteral("id"), 11}, {QStringLiteral("type"), 12}, {QStringLiteral("e1"), 12}, {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 5.5}},
        QJsonObject{{QStringLiteral("id"), 12}, {QStringLiteral("type"), 1},  {QStringLiteral("e1"), 13}, {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 0.0}},
        QJsonObject{{QStringLiteral("id"), 13}, {QStringLiteral("type"), 12}, {QStringLiteral("e1"), 14}, {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 5.5}},
        QJsonObject{{QStringLiteral("id"), 14}, {QStringLiteral("type"), 1},  {QStringLiteral("e1"), 15}, {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 0.0}},
        QJsonObject{{QStringLiteral("id"), 15}, {QStringLiteral("type"), 12}, {QStringLiteral("e1"), 16}, {QStringLiteral("e2"), -1}, {QStringLiteral("val"), 5.5}}
    };
    QJsonObject createSketch{
        {QStringLiteral("op"), QStringLiteral("CreateSketchOp")},
        {QStringLiteral("sketchId"), -101},
        {QStringLiteral("name"), QStringLiteral("FlangeSketch")},
        {QStringLiteral("supportKind"), QStringLiteral("Plane")},
        {QStringLiteral("plane"), QJsonObject{
            {QStringLiteral("kind"), QStringLiteral("Plane3D")},
            {QStringLiteral("val"), QJsonObject{
                {QStringLiteral("origin"), QJsonArray{0.0, 0.0, 0.0}},
                {QStringLiteral("normal"), QJsonArray{0.0, 0.0, 1.0}},
                {QStringLiteral("xAxis"),  QJsonArray{1.0, 0.0, 0.0}}
            }}
        }},
        {QStringLiteral("referencePlaneId"), 0},
        {QStringLiteral("referencePlaneName"), QString()},
        {QStringLiteral("hostFeatureId"), -1},
        {QStringLiteral("flipNormal"), false},
        {QStringLiteral("initialSnapshot"), QJsonObject{
            {QStringLiteral("points"), points},
            {QStringLiteral("lines"), lines},
            {QStringLiteral("circles"), circles},
            {QStringLiteral("arcs"), QJsonArray{}},
            {QStringLiteral("constraints"), constraints},
            {QStringLiteral("dimensions"), QJsonArray{}},
            {QStringLiteral("nextEntityId"), 17},
            {QStringLiteral("nextConstraintId"), 16},
            {QStringLiteral("nextDimensionId"), 1}
        }}
    };
    QJsonObject createExtrude{
        {QStringLiteral("op"), QStringLiteral("CreateFeatureOp")},
        {QStringLiteral("featureId"), -102},
        {QStringLiteral("typeId"), QStringLiteral("solid.extrude")},
        {QStringLiteral("name"), QStringLiteral("FlangePlate")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("sketchId"), pvObjRef(-101)},
            {QStringLiteral("directionMode"), pvEnum(QStringLiteral("Normal"), 0)},
            {QStringLiteral("depthMm"), pvLen(10.0)},
            {QStringLiteral("depth2Mm"), pvLen(0.0)},
            {QStringLiteral("fromOffsetMm"), pvLen(0.0)},
            {QStringLiteral("weldOffsetGapMm"), pvLen(0.0)},
            {QStringLiteral("mergeResult"), pvBool(false)},
            {QStringLiteral("flipDirection"), pvBool(false)}
        }}
    };
    return QJsonObject{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("actor"), QStringLiteral("MacroTubeScript")},
        {QStringLiteral("intentSummary"), QStringLiteral("Bolted Flange 120x80x10")},
        {QStringLiteral("dragCoalesced"), false},
        {QStringLiteral("ops"), QJsonArray{createSketch, createExtrude}}
    };
}

QJsonObject buildNotchedTubePairTx(const QString& wallMode)
{
    QJsonObject t1{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("tube.cut_weld_member")},
        {QStringLiteral("name"), QStringLiteral("HeaderTube")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("symbolicMemberId"), pvInt(-101)},
            {QStringLiteral("role"), pvStr(QStringLiteral("MainRail"))},
            {QStringLiteral("startPoint"), pvVec3(-150.0, 0.0, 0.0)},
            {QStringLiteral("endPoint"), pvVec3(150.0, 0.0, 0.0)},
            {QStringLiteral("outerDiameterMm"), pvLen(48.3)},
            {QStringLiteral("wallThicknessMm"), pvLen(3.0)}
        }}
    };
    QJsonObject t2{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("tube.cut_weld_member")},
        {QStringLiteral("name"), QStringLiteral("BranchTube")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("symbolicMemberId"), pvInt(-102)},
            {QStringLiteral("role"), pvStr(QStringLiteral("Upright"))},
            {QStringLiteral("startPoint"), pvVec3(0.0, 0.0, 0.0)},
            {QStringLiteral("endPoint"), pvVec3(0.0, 0.0, 180.0)},
            {QStringLiteral("outerDiameterMm"), pvLen(38.0)},
            {QStringLiteral("wallThicknessMm"), pvLen(2.5)}
        }}
    };
    QJsonObject notchOp{
        {QStringLiteral("op"), QStringLiteral("WorkspaceDomainOp")},
        {QStringLiteral("domainTypeId"), QStringLiteral("tube.notch")},
        {QStringLiteral("name"), QStringLiteral("NotchBranch")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("branchId"), pvObjRef(-102)},
            {QStringLiteral("headerId"), pvObjRef(-101)},
            {QStringLiteral("wallMode"), pvStr(wallMode)},
            {QStringLiteral("notchType"), pvStr(QStringLiteral("Cope"))},
            {QStringLiteral("weldGapMm"), pvLen(0.0)},
            {QStringLiteral("flipKeepSide"), pvBool(false)}
        }}
    };
    return QJsonObject{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("actor"), QStringLiteral("MacroTubeScript")},
        {QStringLiteral("intentSummary"), QStringLiteral("Roll Cage T-Junction (%1)").arg(wallMode)},
        {QStringLiteral("dragCoalesced"), false},
        {QStringLiteral("ops"), QJsonArray{t1, t2, notchOp}}
    };
}

void assertValidDecodedOrthoPng(const QString& b64, int expectedSize, int minNonBgPixels)
{
    assert(!b64.isEmpty());
    const QByteArray raw = QByteArray::fromBase64(b64.toLatin1());
    assert(raw.size() > 64);
    assert(static_cast<unsigned char>(raw[0]) == 0x89U && raw[1] == 'P' && raw[2] == 'N' && raw[3] == 'G');
    Workspace::CpuOrthoRenderReport dec;
    dec.pngBytes = raw;
    int w = 0, h = 0, nonBg = 0;
    assert(dec.verifyDecodedPng(&w, &h, &nonBg));
    assert(w == expectedSize);
    assert(h == expectedSize);
    assert(nonBg > minNonBgPixels);
}

std::uint32_t readTcmsFlags(const QByteArray& tcms)
{
    assert(Workspace::TcmsPacketInspector::validatePacket(tcms));
    Workspace::TcmsHeaderV1 hdr{};
    std::memcpy(&hdr, tcms.constData(), sizeof(hdr));
    return hdr.flags;
}

void testInMemoryVerifySensorsFlangeAndTube()
{
    std::cout << "[W3-T0.1] sandbox.verify_candidate in-memory Ortho PNG + HLR SVG (Flange exact HLR + Tube poly HLR)..." << std::endl;
    Workspace::SandboxRpcServer srv;
    srv.setHostFilesystemRestricted(true, QString());
    const QString emptyHash = srv.workspace().computeWorkspaceStateHash();

    // 1a. Bolted flange (exact HLRBRep_Algo + hidden segments from 4 holes)
    const QJsonObject flangeResp = rpcCall(srv, 1, QStringLiteral("sandbox.verify_candidate"), QJsonObject{
        {QStringLiteral("transaction"), buildBoltedFlangeTx()},
        {QStringLiteral("verifyOptions"), QJsonObject{
            {QStringLiteral("includeOrthoPngBase64"), true},
            {QStringLiteral("includeHlrSvg"), true},
            {QStringLiteral("orthoImageSizePx"), 1024}
        }}
    });
    assert(!flangeResp.contains(QStringLiteral("error")));
    const QJsonObject fRes = flangeResp.value(QStringLiteral("result")).toObject();
    assert(fRes.value(QStringLiteral("pha1Passed")).toBool() == true);
    assert(fRes.value(QStringLiteral("geometryValid")).toBool() == true);
    assert(std::abs(fRes.value(QStringLiteral("rewardTotal")).toDouble() - 10.0) <= 1e-6);
    assert(!fRes.contains(QStringLiteral("orthoPngPath")));
    assert(!fRes.contains(QStringLiteral("hlrSvgPath")));
    assert(fRes.value(QStringLiteral("orthoWidthPx")).toInt() == 1024);
    assert(fRes.value(QStringLiteral("orthoHeightPx")).toInt() == 1024);
    assertValidDecodedOrthoPng(fRes.value(QStringLiteral("orthoPngBase64")).toString(), 1024, 10000);
    assert(!fRes.value(QStringLiteral("placedSomHandles")).toArray().isEmpty());
    const QString fSvg = fRes.value(QStringLiteral("hlrSvgContent")).toString();
    assert(fSvg.contains(QStringLiteral("<svg")));
    assert(fRes.value(QStringLiteral("hlrVisibleSegmentCount")).toInt() > 0);
    assert(fRes.value(QStringLiteral("hlrHiddenSegmentCount")).toInt() > 0);
    // Candidate verification must NOT mutate baseline workspace
    assert(srv.workspace().computeWorkspaceStateHash() == emptyHash);

    // 1b. Roll cage tube pair with InnerDiameter notch (fast poly HLR)
    const QJsonObject tubeResp = rpcCall(srv, 2, QStringLiteral("sandbox.verify_candidate"), QJsonObject{
        {QStringLiteral("transaction"), buildNotchedTubePairTx(QStringLiteral("InnerDiameter"))},
        {QStringLiteral("verifyOptions"), QJsonObject{
            {QStringLiteral("includeOrthoPngBase64"), true},
            {QStringLiteral("includeHlrSvg"), true},
            {QStringLiteral("orthoImageSizePx"), 1024}
        }}
    });
    assert(!tubeResp.contains(QStringLiteral("error")));
    const QJsonObject tRes = tubeResp.value(QStringLiteral("result")).toObject();
    assert(tRes.value(QStringLiteral("pha1Passed")).toBool() == true);
    assert(std::abs(tRes.value(QStringLiteral("rewardTotal")).toDouble() - 10.0) <= 1e-6);
    assert(tRes.value(QStringLiteral("dfmSummary")).toObject().value(QStringLiteral("maxLaserInnerPenetrationMm")).toDouble() <= 1e-3);
    assertValidDecodedOrthoPng(tRes.value(QStringLiteral("orthoPngBase64")).toString(), 1024, 10000);
    assert(!tRes.value(QStringLiteral("placedSomHandles")).toArray().isEmpty());
    assert(tRes.value(QStringLiteral("hlrSvgContent")).toString().contains(QStringLiteral("<svg")));
    assert(tRes.value(QStringLiteral("hlrVisibleSegmentCount")).toInt() > 0);
    assert(srv.workspace().computeWorkspaceStateHash() == emptyHash);
}

void testVisualSensorsOnlyOnPha1PassGate()
{
    std::cout << "[W3-T0.2] visualSensorsOnlyOnPha1Pass gate skips vs forces visual render on DFM-failing OuterDiameter notch..." << std::endl;
    Workspace::SandboxRpcServer srv;
    srv.setHostFilesystemRestricted(true, QString());

    // Default visualSensorsOnlyOnPha1Pass == true -> skips render when pha1Passed == false despite geometryValid == true
    const QJsonObject skipResp = rpcCall(srv, 3, QStringLiteral("sandbox.verify_candidate"), QJsonObject{
        {QStringLiteral("transaction"), buildNotchedTubePairTx(QStringLiteral("OuterDiameter"))},
        {QStringLiteral("verifyOptions"), QJsonObject{
            {QStringLiteral("includeOrthoPngBase64"), true},
            {QStringLiteral("includeHlrSvg"), true}
        }}
    });
    assert(!skipResp.contains(QStringLiteral("error")));
    const QJsonObject sRes = skipResp.value(QStringLiteral("result")).toObject();
    assert(sRes.value(QStringLiteral("geometryValid")).toBool() == true);
    assert(sRes.value(QStringLiteral("pha1Passed")).toBool() == false);
    assert(sRes.value(QStringLiteral("dfmSummary")).toObject().value(QStringLiteral("maxLaserInnerPenetrationMm")).toDouble() > 0.05);
    assert(!sRes.contains(QStringLiteral("orthoPngBase64")));
    assert(!sRes.contains(QStringLiteral("hlrSvgContent")));

    // Explicit visualSensorsOnlyOnPha1Pass == false -> renders diagnostic visuals even when DFM fails
    const QJsonObject diagResp = rpcCall(srv, 4, QStringLiteral("sandbox.verify_candidate"), QJsonObject{
        {QStringLiteral("transaction"), buildNotchedTubePairTx(QStringLiteral("OuterDiameter"))},
        {QStringLiteral("verifyOptions"), QJsonObject{
            {QStringLiteral("includeOrthoPngBase64"), true},
            {QStringLiteral("includeHlrSvg"), true},
            {QStringLiteral("orthoImageSizePx"), 512},
            {QStringLiteral("visualSensorsOnlyOnPha1Pass"), false}
        }}
    });
    assert(!diagResp.contains(QStringLiteral("error")));
    const QJsonObject dRes = diagResp.value(QStringLiteral("result")).toObject();
    assert(dRes.value(QStringLiteral("geometryValid")).toBool() == true);
    assert(dRes.value(QStringLiteral("pha1Passed")).toBool() == false);
    assertValidDecodedOrthoPng(dRes.value(QStringLiteral("orthoPngBase64")).toString(), 512, 2000);
    assert(dRes.value(QStringLiteral("hlrSvgContent")).toString().contains(QStringLiteral("<svg")));
    assert(dRes.value(QStringLiteral("hlrVisibleSegmentCount")).toInt() > 0);
}

void testSnapshotSelectionHlrAndClearStagedGhost()
{
    std::cout << "[W3-T0.3] capture_snapshot(activeUserSelection + includeHlrSvg) & tessellate_scene(clearStagedGhost)..." << std::endl;
    Workspace::SandboxRpcServer srv;
    srv.setHostFilesystemRestricted(true, QString());

    // Commit base flange
    const QJsonObject commitResp = rpcCall(srv, 10, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
        {QStringLiteral("transaction"), buildBoltedFlangeTx()}
    });
    assert(!commitResp.contains(QStringLiteral("error")));
    assert(commitResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("committed")).toBool() == true);

    // capture_snapshot with activeUserSelection + includeHlrSvg
    const QJsonObject snapResp = rpcCall(srv, 11, QStringLiteral("workspace.capture_snapshot"), QJsonObject{
        {QStringLiteral("detailLevel"), QStringLiteral("Standard")},
        {QStringLiteral("includeHlrSvg"), true},
        {QStringLiteral("activeUserSelection"), QJsonArray{
            QJsonObject{
                {QStringLiteral("handle"), QStringLiteral("B1.F2")},
                {QStringLiteral("category"), QStringLiteral("SolidFace")},
                {QStringLiteral("pickedPointWorld"), QJsonArray{0.0, 0.0, 10.0}}
            }
        }}
    });
    assert(!snapResp.contains(QStringLiteral("error")));
    const QJsonObject snap = snapResp.value(QStringLiteral("result")).toObject();
    const QJsonArray selArr = snap.value(QStringLiteral("globalAndScan")).toObject().value(QStringLiteral("activeUserSelection")).toArray();
    assert(selArr.size() == 1);
    assert(selArr[0].toObject().value(QStringLiteral("handle")).toString() == QStringLiteral("B1.F2"));
    assert(selArr[0].toObject().value(QStringLiteral("category")).toString() == QStringLiteral("SolidFace"));
    const QJsonObject vis = snap.value(QStringLiteral("visualSensors")).toObject();
    assert(!vis.contains(QStringLiteral("hlrHiddenLineSvg")));
    assert(vis.value(QStringLiteral("hlrHiddenLineSvgContent")).toString().contains(QStringLiteral("<svg")));
    assert(vis.value(QStringLiteral("visibleSegmentCount")).toInt() > 0);
    assert(vis.value(QStringLiteral("hiddenSegmentCount")).toInt() > 0);

    // Stage a GhostPreview (e.g. tube pair) -> verify HasGhost bit set -> clearStagedGhost -> verify subsequent default tessellate has HasGhost == 0
    const QJsonObject ghostResp = rpcCall(srv, 12, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")},
        {QStringLiteral("returnSceneTcms"), true},
        {QStringLiteral("transaction"), buildNotchedTubePairTx(QStringLiteral("InnerDiameter"))}
    });
    assert(!ghostResp.contains(QStringLiteral("error")));
    assert(srv.stagedPreview() != nullptr);
    const QByteArray ghostTcms = srv.takePendingBinaryAttachment();
    assert((readTcmsFlags(ghostTcms) & static_cast<std::uint32_t>(Workspace::TcmsFlags::HasGhost)) != 0U);

    const QJsonObject clearResp = rpcCall(srv, 13, QStringLiteral("workspace.tessellate_scene"), QJsonObject{
        {QStringLiteral("includeGhostPreview"), false},
        {QStringLiteral("clearStagedGhost"), true}
    });
    assert(!clearResp.contains(QStringLiteral("error")));
    assert(srv.stagedPreview() == nullptr);
    const QByteArray clearedTcms = srv.takePendingBinaryAttachment();
    assert((readTcmsFlags(clearedTcms) & static_cast<std::uint32_t>(Workspace::TcmsFlags::HasGhost)) == 0U);

    // Follow-up default tessellate_scene({}) (includeGhostPreview defaults to true) MUST NOT resurrect ghost!
    const QJsonObject afterResp = rpcCall(srv, 14, QStringLiteral("workspace.tessellate_scene"), QJsonObject{});
    assert(!afterResp.contains(QStringLiteral("error")));
    const QByteArray afterTcms = srv.takePendingBinaryAttachment();
    assert((readTcmsFlags(afterTcms) & static_cast<std::uint32_t>(Workspace::TcmsFlags::HasGhost)) == 0U);
}

void testNegativeHostFsAndInvalidGeometry()
{
    std::cout << "[W3-T0.4] Negative controls: ERR_WS_HOST_FS_DISABLED & invalid candidate geometry skip visuals cleanly..." << std::endl;
    Workspace::SandboxRpcServer srv;
    srv.setHostFilesystemRestricted(true, QString());

    // Negative 1a: verifyOptions.visualOutputDir blocked
    const QJsonObject fsErr1 = rpcCall(srv, 20, QStringLiteral("sandbox.verify_candidate"), QJsonObject{
        {QStringLiteral("transaction"), buildBoltedFlangeTx()},
        {QStringLiteral("verifyOptions"), QJsonObject{
            {QStringLiteral("visualOutputDir"), QStringLiteral("C:/Temp/escape")}
        }}
    });
    assert(fsErr1.contains(QStringLiteral("error")));
    assert(fsErr1.value(QStringLiteral("error")).toObject().value(QStringLiteral("data")).toObject().value(QStringLiteral("errorCode")).toString()
           == QStringLiteral("ERR_WS_HOST_FS_DISABLED"));

    // Negative 1b: capture_snapshot hlrHiddenLineSvgPath blocked
    const QJsonObject fsErr2 = rpcCall(srv, 21, QStringLiteral("workspace.capture_snapshot"), QJsonObject{
        {QStringLiteral("hlrHiddenLineSvgPath"), QStringLiteral("/etc/passwd")}
    });
    assert(fsErr2.contains(QStringLiteral("error")));
    assert(fsErr2.value(QStringLiteral("error")).toObject().value(QStringLiteral("data")).toObject().value(QStringLiteral("errorCode")).toString()
           == QStringLiteral("ERR_WS_HOST_FS_DISABLED"));

    // Commit flange, then test invalid fillet handles and impossible R500 fillet with visual sensors requested
    assert(!rpcCall(srv, 22, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
        {QStringLiteral("transaction"), buildBoltedFlangeTx()}
    }).contains(QStringLiteral("error")));

    auto makeFilletTx = [](const QString& edgeHandle, double radiusMm) {
        return QJsonObject{
            {QStringLiteral("schemaVersion"), 1},
            {QStringLiteral("actor"), QStringLiteral("MacroTubeScript")},
            {QStringLiteral("intentSummary"), QStringLiteral("Invalid Fillet")},
            {QStringLiteral("ops"), QJsonArray{
                QJsonObject{
                    {QStringLiteral("op"), QStringLiteral("CreateFeatureOp")},
                    {QStringLiteral("featureId"), -101},
                    {QStringLiteral("typeId"), QStringLiteral("solid.fillet")},
                    {QStringLiteral("name"), QStringLiteral("BadFillet")},
                    {QStringLiteral("params"), QJsonObject{
                        {QStringLiteral("edgeRefs"), QJsonObject{
                            {QStringLiteral("kind"), QStringLiteral("TopoRefList")},
                            {QStringLiteral("val"), QJsonArray{edgeHandle}}
                        }},
                        {QStringLiteral("radiusMm"), pvLen(radiusMm)},
                        {QStringLiteral("tangentPropagation"), pvBool(true)},
                        {QStringLiteral("filletAllEdges"), pvBool(false)}
                    }}
                }
            }}
        };
    };

    const QJsonObject badHandleResp = rpcCall(srv, 23, QStringLiteral("sandbox.verify_candidate"), QJsonObject{
        {QStringLiteral("transaction"), makeFilletTx(QStringLiteral("B99.E99"), 3.0)},
        {QStringLiteral("verifyOptions"), QJsonObject{
            {QStringLiteral("includeOrthoPngBase64"), true},
            {QStringLiteral("includeHlrSvg"), true},
            {QStringLiteral("visualSensorsOnlyOnPha1Pass"), false}
        }}
    });
    assert(!badHandleResp.contains(QStringLiteral("error")));
    const QJsonObject bh = badHandleResp.value(QStringLiteral("result")).toObject();
    assert(bh.value(QStringLiteral("geometryValid")).toBool() == false);
    assert(std::abs(bh.value(QStringLiteral("rewardTotal")).toDouble() - (-10.0)) <= 1e-6);
    assert(!bh.contains(QStringLiteral("orthoPngBase64")));
    assert(!bh.contains(QStringLiteral("hlrSvgContent")));

    const QJsonObject badRadResp = rpcCall(srv, 24, QStringLiteral("sandbox.verify_candidate"), QJsonObject{
        {QStringLiteral("transaction"), makeFilletTx(QStringLiteral("B1.E1"), 500.0)},
        {QStringLiteral("verifyOptions"), QJsonObject{
            {QStringLiteral("includeOrthoPngBase64"), true},
            {QStringLiteral("includeHlrSvg"), true},
            {QStringLiteral("visualSensorsOnlyOnPha1Pass"), false}
        }}
    });
    assert(!badRadResp.contains(QStringLiteral("error")));
    const QJsonObject br = badRadResp.value(QStringLiteral("result")).toObject();
    assert(br.value(QStringLiteral("geometryValid")).toBool() == false);
    assert(std::abs(br.value(QStringLiteral("rewardTotal")).toDouble() - (-10.0)) <= 1e-6);
    assert(!br.contains(QStringLiteral("orthoPngBase64")));
    assert(!br.contains(QStringLiteral("hlrSvgContent")));
}

} // namespace

int main()
{
    testInMemoryVerifySensorsFlangeAndTube();
    testVisualSensorsOnlyOnPha1PassGate();
    testSnapshotSelectionHlrAndClearStagedGhost();
    testNegativeHostFsAndInvalidGeometry();
    std::cout << "[W3-T0] ALL WebP3AiSensorBridgeTest checks PASSED." << std::endl;
    return 0;
}
