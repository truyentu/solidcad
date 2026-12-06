// tests/Unit/test_web_p2_kernel_bridge.cpp
// W2-T0: Headless TDD Acceptance Gate for Web-P2 Kernel Micro-Bridge (G1..G6, SPEC-WEB-P2-v1.0 §1.4 & §5).

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Parametric/ParamTypes.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#include <TubeCAD/Workspace/WebSceneTessellator.h>

#include <BRepPrimAPI_MakeBox.hxx>
#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

using namespace TubeCAD;

namespace {

bool approxEq(double a, double b, double tol = 1e-6)
{
    return std::abs(a - b) <= tol;
}

QByteArray buildTwoIslandBinaryStl()
{
    // Main plate (8 triangles at z = 0) + disconnected tiny noise island (2 triangles at z = 80)
    struct Tri { float v[9]; };
    std::vector<Tri> tris;
    auto addQuad = [&](float x0, float y0, float x1, float y1, float z) {
        tris.push_back({{x0, y0, z, x1, y0, z, x1, y1, z}});
        tris.push_back({{x0, y0, z, x1, y1, z, x0, y1, z}});
    };
    addQuad(-60.0f, -40.0f, 0.0f, 0.0f, 0.0f);
    addQuad(0.0f, -40.0f, 60.0f, 0.0f, 0.0f);
    addQuad(-60.0f, 0.0f, 0.0f, 40.0f, 0.0f);
    addQuad(0.0f, 0.0f, 60.0f, 40.0f, 0.0f);
    // Disconnected noise island (2 triangles < minIslandTriangles=5)
    addQuad(120.0f, 120.0f, 122.0f, 122.0f, 80.0f);

    const std::uint32_t triCount = static_cast<std::uint32_t>(tris.size());
    QByteArray stl(84 + static_cast<qsizetype>(triCount) * 50, '\0');
    std::memcpy(stl.data(), "TubeCAD Web-P2 Two-Island STL", 29);
    std::memcpy(stl.data() + 80, &triCount, 4);
    for (std::uint32_t i = 0; i < triCount; ++i) {
        char* rec = stl.data() + 84 + static_cast<qsizetype>(i) * 50;
        const float n[3] = {0.0f, 0.0f, 1.0f};
        std::memcpy(rec, n, 12);
        std::memcpy(rec + 12, tris[i].v, 36);
    }
    return stl;
}

QJsonObject rpcCall(Workspace::SandboxRpcServer& srv, int id, const QString& method, const QJsonObject& params = {})
{
    return srv.handleJsonRpcRequest(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), params}
    });
}

std::vector<QString> readTcmsSectionFourCCs(const QByteArray& tcms)
{
    assert(Workspace::TcmsPacketInspector::validatePacket(tcms));
    Workspace::TcmsHeaderV1 hdr{};
    std::memcpy(&hdr, tcms.constData(), sizeof(hdr));
    std::vector<QString> out;
    for (std::uint32_t i = 0; i < hdr.sectionCount; ++i) {
        Workspace::TcmsSectionEntry ent{};
        std::memcpy(&ent, tcms.constData() + sizeof(hdr) + i * sizeof(ent), sizeof(ent));
        out.push_back(QString::fromLatin1(ent.fourCC, 4));
    }
    return out;
}

const Workspace::TcmsSectionEntry* findTcmsSection(const QByteArray& tcms, const char fourCC[4], Workspace::TcmsSectionEntry& tmp)
{
    Workspace::TcmsHeaderV1 hdr{};
    std::memcpy(&hdr, tcms.constData(), sizeof(hdr));
    for (std::uint32_t i = 0; i < hdr.sectionCount; ++i) {
        std::memcpy(&tmp, tcms.constData() + sizeof(hdr) + i * sizeof(tmp), sizeof(tmp));
        if (std::memcmp(tmp.fourCC, fourCC, 4) == 0) return &tmp;
    }
    return nullptr;
}

void testCatalogsAndUnitExpressions()
{
    std::cout << "[W2-T0.1] workspace.get_catalogs & ParamExpression pi/um/domain separation..." << std::endl;
    Workspace::SandboxRpcServer srv;
    srv.setHostFilesystemRestricted(true, QString());

    const QJsonObject resp = rpcCall(srv, 1, QStringLiteral("workspace.get_catalogs"));
    assert(!resp.contains(QStringLiteral("error")));
    const QJsonObject res = resp.value(QStringLiteral("result")).toObject();
    const QJsonObject fSchema = res.value(QStringLiteral("featureSchema")).toObject();
    assert(fSchema.value(QStringLiteral("featureCount")).toInt() == 17);
    assert(fSchema.value(QStringLiteral("features")).toArray().size() == 17);
    assert(res.value(QStringLiteral("domainOpSchemas")).toArray().size() >= 15);
    assert(res.value(QStringLiteral("tubeDies")).toArray().size() >= 6);
    assert(res.value(QStringLiteral("metricBolts")).toArray().size() >= 6);

    // Positive unit expressions
    const auto degPi4 = Model::ParamExpression::evaluateInUnit(QStringLiteral("pi / 4 rad"), QStringLiteral("deg"));
    assert(degPi4.has_value() && approxEq(*degPi4, 45.0, 1e-9));
    const auto degUpperPi = Model::ParamExpression::evaluateInUnit(QStringLiteral("PI / 2 rad"), QStringLiteral("deg"));
    assert(degUpperPi.has_value() && approxEq(*degUpperPi, 90.0, 1e-9));
    const auto um500 = Model::ParamExpression::evaluateInUnit(QStringLiteral("500 um"), QStringLiteral("mm"));
    assert(um500.has_value() && approxEq(*um500, 0.5, 1e-9));
    const auto mixLen = Model::ParamExpression::evaluateInUnit(QStringLiteral("2 in - 0.8 mm"), QStringLiteral("mm"));
    assert(mixLen.has_value() && approxEq(*mixLen, 50.0, 1e-9));
    const auto exprBracket = Model::ParamExpression::evaluateInUnit(QStringLiteral("48.3 / 2 + 1.5 mm"), QStringLiteral("mm"));
    assert(exprBracket.has_value() && approxEq(*exprBracket, 25.65, 1e-9));

    // Negative unit domain cross-contamination & invalid syntax
    assert(!Model::ParamExpression::evaluateInUnit(QStringLiteral("10 deg"), QStringLiteral("mm")).has_value());
    assert(!Model::ParamExpression::evaluateInUnit(QStringLiteral("pi / 4 rad"), QStringLiteral("mm")).has_value());
    assert(!Model::ParamExpression::evaluateInUnit(QStringLiteral("5 mm"), QStringLiteral("deg")).has_value());
    assert(!Model::ParamExpression::evaluateInUnit(QStringLiteral("2 in * 3 in"), QStringLiteral("mm")).has_value());
    assert(!Model::ParamExpression::evaluateInUnit(QStringLiteral("10 kg"), QStringLiteral("mm")).has_value());
    assert(!Model::ParamExpression::evaluateInUnit(QStringLiteral("alert(1)"), QStringLiteral("mm")).has_value());
    assert(!Model::ParamExpression::evaluateInUnit(QStringLiteral("10 / 0"), QStringLiteral("mm")).has_value());
}

void testSketchGetStateAndSolveDrag60Fps()
{
    std::cout << "[W2-T0.2] sketch.get_state & sketch.solve_drag (< 1.5 ms, 37 deg oblique, 14 constraints, B1+T1+T2)..." << std::endl;
    Workspace::SandboxRpcServer srv;
    srv.setHostFilesystemRestricted(true, QString());

    // Build a workspace containing Solid B1 + 2 Tubes T1, T2 + an oblique 37-deg Sketch with >= 14 constraints/dims
    auto& ws = srv.workspace();
    {
        Model::Sketch* baseSk = ws.partDocument().addSketch(Geometry::Plane::XY());
        baseSk->setName(QStringLiteral("BasePlateSketch"));
        auto* p0 = baseSk->addPoint(0, 0);
        auto* p1 = baseSk->addPoint(80, 0);
        auto* p2 = baseSk->addPoint(80, 50);
        auto* p3 = baseSk->addPoint(0, 50);
        baseSk->addLine(p0, p1); baseSk->addLine(p1, p2); baseSk->addLine(p2, p3); baseSk->addLine(p3, p0);
        baseSk->solve();

        Model::CadTransaction txInit;
        Model::ParamBag extBag;
        extBag.setObjectRef(QStringLiteral("sketchId"), baseSk->id());
        extBag.setLength(QStringLiteral("depthMm"), 12.0);
        txInit.ops.push_back(Model::CreateFeatureOp{-1, QStringLiteral("solid.extrude"), QStringLiteral("BasePlate"), extBag});

        Model::ParamBag t1Bag;
        t1Bag.setVec3List(QStringLiteral("piPoints"), {{0, 0, 100}, {0, 300, 100}, {300, 300, 100}});
        txInit.ops.push_back(Model::WorkspaceDomainOp{QStringLiteral("tube.bent_member"), QStringLiteral("HoopT1"), t1Bag});

        Model::ParamBag t2Bag;
        t2Bag.setVec3(QStringLiteral("startPoint"), {0, 150, 100});
        t2Bag.setVec3(QStringLiteral("endPoint"), {200, 150, 250});
        txInit.ops.push_back(Model::WorkspaceDomainOp{QStringLiteral("tube.cut_weld_member"), QStringLiteral("BraceT2"), t2Bag});

        const QJsonObject initResp = rpcCall(srv, 10, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
            {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
            {QStringLiteral("transaction"), txInit.toJson()}
        });
        assert(!initResp.contains(QStringLiteral("error")));
        assert(initResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("undoDepth")).toInt() == 1);
    }

    // Create 37-deg oblique Sketch with 14 constraints (DOF > 0 so corner is draggable, plus inner circle)
    const double rad37 = 37.0 * 3.14159265358979323846 / 180.0;
    const Geometry::Plane obPlane(
        Geometry::Point3(15.0, -20.0, 40.0),
        Geometry::Vector3(0.0, -std::sin(rad37), std::cos(rad37)),
        Geometry::Vector3(1.0, 0.0, 0.0));

    Model::Sketch tempBuild(99, obPlane);
    auto* q0 = tempBuild.addPoint(0.0, 0.0);
    auto* q1 = tempBuild.addPoint(70.0, 0.0);
    auto* q2 = tempBuild.addPoint(70.0, 45.0);
    auto* q3 = tempBuild.addPoint(0.0, 45.0);
    auto* q4 = tempBuild.addPoint(35.0, 22.5);
    auto* q5 = tempBuild.addPoint(20.0, 22.5);
    auto* q6 = tempBuild.addPoint(52.0, 22.5);
    auto* q7 = tempBuild.addPoint(52.0, 34.0);
    auto* l0 = tempBuild.addLine(q0, q1);
    auto* l1 = tempBuild.addLine(q1, q2);
    auto* l2 = tempBuild.addLine(q2, q3);
    auto* l3 = tempBuild.addLine(q3, q0);
    auto* lDiag = tempBuild.addLine(q0, q4);
    lDiag->setConstruction(true);
    auto* lAux = tempBuild.addLine(q5, q4);
    lAux->setConstruction(true);
    auto* lSlot = tempBuild.addLine(q6, q7);
    lSlot->setConstruction(true);
    auto* cir = tempBuild.addCircle(q4, 8.0);
    auto* cir2 = tempBuild.addCircle(q5, 8.0);
    auto* cir3 = tempBuild.addCircle(q6, 5.0);
    // 14 independent non-redundant constraints leaving q2 draggable (DOF > 0)
    tempBuild.addFixedConstraint(q0->id());                        // 1
    tempBuild.addHorizontalConstraint(l0->id());                   // 2
    tempBuild.addVerticalConstraint(l1->id());                     // 3
    tempBuild.addHorizontalConstraint(l2->id());                   // 4
    tempBuild.addVerticalConstraint(l3->id());                     // 5
    tempBuild.addHorizontalConstraint(lAux->id());                 // 6
    tempBuild.addVerticalConstraint(lSlot->id());                  // 7
    tempBuild.addEqualConstraint(cir->id(), cir2->id());           // 8
    tempBuild.addSmartDimension(cir->id(), 8.0);                   // 9
    tempBuild.addSmartDimension(cir3->id(), 5.0);                  // 10
    tempBuild.addDistanceConstraint(q5->id(), q4->id(), 15.0);     // 11
    tempBuild.addDistanceConstraint(q0->id(), q5->id(), 28.0);     // 12
    tempBuild.addDistanceConstraint(q6->id(), q7->id(), 11.5);     // 13
    tempBuild.addAngleConstraint(l0->id(), lDiag->id(), 32.0);     // 14
    tempBuild.solve();
    assert(tempBuild.constraints().size() >= 14);
    assert(tempBuild.degreesOfFreedom() > 0);

    Model::CreateSketchOp csOp;
    csOp.sketchId = -101;
    csOp.name = QStringLiteral("Oblique37DragSketch");
    csOp.supportKind = QStringLiteral("Plane");
    csOp.plane = obPlane;
    csOp.initialSnapshot = Model::SketchStateSnapshot::capture(tempBuild);

    Model::CadTransaction txSk;
    txSk.ops.push_back(csOp);
    const QJsonObject skCommit = rpcCall(srv, 11, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
        {QStringLiteral("transaction"), txSk.toJson()}
    });
    assert(!skCommit.contains(QStringLiteral("error")));
    const int undoBeforeDrag = skCommit.value(QStringLiteral("result")).toObject().value(QStringLiteral("undoDepth")).toInt();
    assert(undoBeforeDrag == 2);

    // Check CadContextSnapshot exports name & consumed for sketches
    const QJsonObject ctxSnap = rpcCall(srv, 12, QStringLiteral("workspace.capture_snapshot"),
                                        QJsonObject{{QStringLiteral("detailLevel"), QStringLiteral("Standard")}})
                                    .value(QStringLiteral("result")).toObject();
    int obliqueSkId = -1;
    bool sawConsumedBase = false;
    for (const QJsonValue& nv : ctxSnap.value(QStringLiteral("parametricDag")).toObject().value(QStringLiteral("nodes")).toArray()) {
        const QJsonObject no = nv.toObject();
        if (no.value(QStringLiteral("type")).toString() == QLatin1String("sketch")) {
            if (no.value(QStringLiteral("name")).toString() == QLatin1String("BasePlateSketch")) {
                sawConsumedBase = no.value(QStringLiteral("consumed")).toBool();
            } else if (no.value(QStringLiteral("name")).toString() == QLatin1String("Oblique37DragSketch")) {
                obliqueSkId = no.value(QStringLiteral("id")).toInt();
                assert(!no.value(QStringLiteral("consumed")).toBool());
            }
        }
    }
    assert(sawConsumedBase && obliqueSkId > 0);

    // Positive: sketch.get_state returns full snapshot, constraints, dimensions, plane
    const QJsonObject stateResp = rpcCall(srv, 13, QStringLiteral("sketch.get_state"), QJsonObject{{QStringLiteral("sketchId"), obliqueSkId}});
    assert(!stateResp.contains(QStringLiteral("error")));
    const QJsonObject stRes = stateResp.value(QStringLiteral("result")).toObject();
    const QJsonObject dragStartSnapJson = stRes.value(QStringLiteral("snapshot")).toObject();
    assert(dragStartSnapJson.value(QStringLiteral("constraints")).toArray().size() >= 14);
    assert(dragStartSnapJson.value(QStringLiteral("dimensions")).toArray().size() >= 1);
    assert(stRes.value(QStringLiteral("plane")).toObject().contains(QStringLiteral("uAxis")));

    const QString committedHashBeforeDrag = ws.computeWorkspaceStateHash();
    QJsonObject lastSolvedSnapshotJson;
    std::vector<double> solveTimesMs;
    // Warm-up + 20 continuous solve_drag steps
    for (int step = 0; step < 20; ++step) {
        const double targetX = 72.0 + step * 1.5;
        const double targetY = 46.0 + step * 0.8;
        const QJsonObject dragResp = rpcCall(srv, 100 + step, QStringLiteral("sketch.solve_drag"), QJsonObject{
            {QStringLiteral("sketchId"), obliqueSkId},
            {QStringLiteral("baseSnapshot"), dragStartSnapJson},
            {QStringLiteral("movedPoints"), QJsonArray{
                QJsonObject{{QStringLiteral("id"), q2->id()}, {QStringLiteral("x"), targetX}, {QStringLiteral("y"), targetY}}
            }},
            {QStringLiteral("returnSk2dTcms"), true}
        });
        assert(!dragResp.contains(QStringLiteral("error")));
        const QJsonObject dRes = dragResp.value(QStringLiteral("result")).toObject();
        assert(dRes.value(QStringLiteral("ok")).toBool());
        if (step > 0) {
            solveTimesMs.push_back(dRes.value(QStringLiteral("solveTimeMs")).toDouble());
        }
        const QByteArray tcms = srv.takePendingBinaryAttachment();
        const auto fourCCs = readTcmsSectionFourCCs(tcms);
        assert(fourCCs.size() == 2 && fourCCs[0] == QLatin1String("STRN") && fourCCs[1] == QLatin1String("SK2D"));
        // Workspace stateHash MUST remain untouched during drag!
        assert(ws.computeWorkspaceStateHash() == committedHashBeforeDrag);
        lastSolvedSnapshotJson = dRes.value(QStringLiteral("solvedSnapshot")).toObject();
    }
    std::sort(solveTimesMs.begin(), solveTimesMs.end());
    assert(solveTimesMs[solveTimesMs.size() / 2] < 1.5); // p50 < 1.5 ms even under parallel CTest load!

    // Coalesce all 20 drag steps into EXACTLY 1 undoable PatchSketchOp(dragCoalesced: true)
    Model::SketchStateSnapshot solvedSnap;
    assert(Model::SketchStateSnapshot::fromJson(lastSolvedSnapshotJson, solvedSnap));
    // Verify sys.dragged propagated through Horizontal/Vertical substitution to q1, q2, q3!
    const double expectedFinalX = 72.0 + 19 * 1.5;
    const double expectedFinalY = 46.0 + 19 * 0.8;
    bool verifiedQ1 = false, verifiedQ2 = false, verifiedQ3 = false;
    for (const auto& sp : solvedSnap.points) {
        if (sp.id == q1->id()) { assert(approxEq(sp.x, expectedFinalX, 1e-3)); verifiedQ1 = true; }
        if (sp.id == q2->id()) { assert(approxEq(sp.x, expectedFinalX, 1e-3) && approxEq(sp.y, expectedFinalY, 1e-3)); verifiedQ2 = true; }
        if (sp.id == q3->id()) { assert(approxEq(sp.y, expectedFinalY, 1e-3)); verifiedQ3 = true; }
    }
    assert(verifiedQ1 && verifiedQ2 && verifiedQ3);
    Model::PatchSketchOp patchOp;
    patchOp.sketchId = obliqueSkId;
    patchOp.summary = QStringLiteral("Drag sketch point");
    patchOp.afterSnapshot = solvedSnap;
    Model::CadTransaction txCoalesced;
    txCoalesced.actor = Model::CadActorKind::SketchInteractive;
    txCoalesced.dragCoalesced = true;
    txCoalesced.ops.push_back(patchOp);

    const QJsonObject commitDrag = rpcCall(srv, 130, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
        {QStringLiteral("transaction"), txCoalesced.toJson()}
    }).value(QStringLiteral("result")).toObject();
    assert(commitDrag.value(QStringLiteral("undoDepth")).toInt() == undoBeforeDrag + 1);
    assert(commitDrag.value(QStringLiteral("redoDepth")).toInt() == 0);
    assert(ws.computeWorkspaceStateHash() != committedHashBeforeDrag);

    // Single Undo restores exact pre-drag stateHash!
    const QJsonObject undoDrag = rpcCall(srv, 131, QStringLiteral("workspace.undo")).value(QStringLiteral("result")).toObject();
    assert(undoDrag.value(QStringLiteral("stateHash")).toString() == committedHashBeforeDrag);
    assert(undoDrag.value(QStringLiteral("undoDepth")).toInt() == undoBeforeDrag);
    assert(undoDrag.value(QStringLiteral("redoDepth")).toInt() == 1);

    // Negative controls: nonexistent sketchId -> -32602; conflicting overconstrained snapshot -> conflictingConstraintIds without crash
    const QJsonObject badGet = rpcCall(srv, 132, QStringLiteral("sketch.get_state"), QJsonObject{{QStringLiteral("sketchId"), 99999}});
    assert(badGet.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt() == -32602);
    const QJsonObject badDrag = rpcCall(srv, 133, QStringLiteral("sketch.solve_drag"), QJsonObject{{QStringLiteral("sketchId"), 99999}});
    assert(badDrag.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt() == -32602);

    QJsonObject conflictSnapJson = dragStartSnapJson;
    QJsonArray consArr = conflictSnapJson.value(QStringLiteral("constraints")).toArray();
    consArr.append(QJsonObject{
        {QStringLiteral("id"), 888},
        {QStringLiteral("type"), static_cast<int>(Solver::ConstraintType::Vertical)},
        {QStringLiteral("e1"), l0->id()}, // l0 is already Horizontal!
        {QStringLiteral("e2"), -1},
        {QStringLiteral("val"), 0.0}
    });
    conflictSnapJson[QStringLiteral("constraints")] = consArr;
    const QJsonObject confDrag = rpcCall(srv, 134, QStringLiteral("sketch.solve_drag"), QJsonObject{
        {QStringLiteral("sketchId"), obliqueSkId},
        {QStringLiteral("baseSnapshot"), conflictSnapJson},
        {QStringLiteral("movedPoints"), QJsonArray{}}
    });
    assert(!confDrag.contains(QStringLiteral("error")));
    const QJsonObject confRes = confDrag.value(QStringLiteral("result")).toObject();
    assert(confRes.value(QStringLiteral("hasConflicts")).toBool());
    assert(!confRes.value(QStringLiteral("conflictingConstraintIds")).toArray().isEmpty());
}

void testGhostPreviewOverlayScanDomainOpsAndStepImport()
{
    std::cout << "[W2-T0.3] GhostPreview SK2D/DATM/SLOD, ScanDomainOps (hiddenMaskZ/321/datum) & import_step_bytes..." << std::endl;
    Workspace::SandboxRpcServer srv;
    srv.setHostFilesystemRestricted(true, QString());

    // 1. Test scan.add_datum when scanState.hasState is initially FALSE -> MUST change stateHash!
    const QString hashEmpty = srv.workspace().computeWorkspaceStateHash();
    assert(!srv.workspace().scanState().hasState);
    {
        Model::ParamBag db;
        db.setEnum(QStringLiteral("datumKind"), QStringLiteral("PointAndAxis"));
        db.setVec3(QStringLiteral("pointMm"), {12.0, 34.0, 56.0});
        db.setVec3(QStringLiteral("axisP1Mm"), {12.0, 34.0, 56.0});
        db.setVec3(QStringLiteral("axisP2Mm"), {12.0, 34.0, 96.0});
        Model::CadTransaction txDatum;
        txDatum.ops.push_back(Model::WorkspaceDomainOp{QStringLiteral("scan.add_datum"), QStringLiteral("Stud_1"), db});
        const QJsonObject r = rpcCall(srv, 200, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
            {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
            {QStringLiteral("transaction"), txDatum.toJson()}
        }).value(QStringLiteral("result")).toObject();
        assert(r.value(QStringLiteral("stateHashAfter")).toString() != hashEmpty);
        const QJsonObject u = rpcCall(srv, 201, QStringLiteral("workspace.undo")).value(QStringLiteral("result")).toObject();
        assert(u.value(QStringLiteral("stateHash")).toString() == hashEmpty);
        const QJsonObject rd = rpcCall(srv, 202, QStringLiteral("workspace.redo")).value(QStringLiteral("result")).toObject();
        assert(rd.value(QStringLiteral("stateHash")).toString() == r.value(QStringLiteral("stateHashAfter")).toString());
        rpcCall(srv, 203, QStringLiteral("workspace.undo"));
    }

    // 2. Stream two-island STL into sandbox
    const QByteArray stlBytes = buildTwoIslandBinaryStl();
    const int streamId = rpcCall(srv, 210, QStringLiteral("scan.stream_begin"), QJsonObject{
        {QStringLiteral("totalFileBytes"), stlBytes.size()},
        {QStringLiteral("fileName"), QStringLiteral("two_islands.stl")}
    }).value(QStringLiteral("result")).toObject().value(QStringLiteral("streamId")).toInt();
    assert(streamId > 0);
    rpcCall(srv, 211, QStringLiteral("scan.stream_chunk"), QJsonObject{
        {QStringLiteral("streamId"), streamId},
        {QStringLiteral("chunkIndex"), 0},
        {QStringLiteral("dataBase64"), QString::fromLatin1(stlBytes.toBase64())}
    });
    const QJsonObject fin = rpcCall(srv, 212, QStringLiteral("scan.stream_finish"), QJsonObject{
        {QStringLiteral("streamId"), streamId},
        {QStringLiteral("buildBvh"), true},
        {QStringLiteral("returnStlLodTcms"), true}
    }).value(QStringLiteral("result")).toObject();
    assert(fin.value(QStringLiteral("triangleCount")).toInt() == 10);
    const QByteArray baseSlodTcms = srv.takePendingBinaryAttachment();
    assert(!baseSlodTcms.isEmpty());

    // 3. Verify GhostPreview propagates staged DATM, SK2D, and SLOD!
    {
        Model::CadTransaction txGhostDatum;
        txGhostDatum.ops.push_back(Model::CreateDatumPlaneOp{-1, QStringLiteral("PreviewPlane"),
            Geometry::Plane(Geometry::Point3(0, 0, 25), Geometry::Vector3(0, 0, 1))});
        rpcCall(srv, 220, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
            {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")},
            {QStringLiteral("returnSceneTcms"), true},
            {QStringLiteral("transaction"), txGhostDatum.toJson()}
        });
        const QByteArray datmTcms = srv.takePendingBinaryAttachment();
        Workspace::TcmsSectionEntry datmEnt{};
        assert(findTcmsSection(datmTcms, "DATM", datmEnt) != nullptr);
        Workspace::TcmsDatmHeader dh{};
        std::memcpy(&dh, datmTcms.constData() + datmEnt.byteOffset, sizeof(dh));
        assert(dh.planeCount == 4U); // 3 default + 1 staged PreviewPlane!

        Model::CreateSketchOp skGhostOp;
        skGhostOp.name = QStringLiteral("PreviewSketch");
        skGhostOp.plane = Geometry::Plane::XY();
        rpcCall(srv, 221, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
            {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")},
            {QStringLiteral("returnSceneTcms"), true},
            {QStringLiteral("transaction"), [&]() { Model::CadTransaction t; t.ops.push_back(skGhostOp); return t.toJson(); }()}
        });
        const QByteArray skTcms = srv.takePendingBinaryAttachment();
        Workspace::TcmsSectionEntry skEnt{};
        assert(findTcmsSection(skTcms, "SK2D", skEnt) != nullptr);
        Workspace::TcmsSk2dHeader sh{};
        std::memcpy(&sh, skTcms.constData() + skEnt.byteOffset, sizeof(sh));
        assert(sh.sketchCount == 1U);

        Model::ParamBag lsBag;
        lsBag.setBool(QStringLiteral("active"), true);
        lsBag.setVec3(QStringLiteral("originMm"), {0, 0, 0});
        lsBag.setVec3(QStringLiteral("normal"), {1, 0, 0});
        Model::CadTransaction txGhostLs;
        txGhostLs.ops.push_back(Model::WorkspaceDomainOp{QStringLiteral("scan.set_live_section"), QStringLiteral("SliceX"), lsBag});
        rpcCall(srv, 222, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
            {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")},
            {QStringLiteral("returnSceneTcms"), true},
            {QStringLiteral("transaction"), txGhostLs.toJson()}
        });
        const QByteArray lsTcms = srv.takePendingBinaryAttachment();
        assert(findTcmsSection(lsTcms, "DATM", datmEnt) != nullptr);
        std::memcpy(&dh, lsTcms.constData() + datmEnt.byteOffset, sizeof(dh));
        assert(dh.liveSectionSegCount > 0U);

        Model::ParamBag cropBag;
        cropBag.setBool(QStringLiteral("active"), true);
        cropBag.setVec3(QStringLiteral("minMm"), {-70, -50, -10});
        cropBag.setVec3(QStringLiteral("maxMm"), {70, 50, 10}); // Excludes the z=80 island (2 tris -> leaves 8 tris)
        Model::CadTransaction txGhostCrop;
        txGhostCrop.ops.push_back(Model::WorkspaceDomainOp{QStringLiteral("scan.crop_box"), QStringLiteral("CropPreview"), cropBag});
        const QJsonObject cropPrev = rpcCall(srv, 223, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
            {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")},
            {QStringLiteral("returnSceneTcms"), true},
            {QStringLiteral("includeStlLod"), true},
            {QStringLiteral("transaction"), txGhostCrop.toJson()}
        }).value(QStringLiteral("result")).toObject();
        (void)srv.takePendingBinaryAttachment();
        assert(cropPrev.value(QStringLiteral("tcmsSummary")).toObject().value(QStringLiteral("stlLodTriangleCount")).toInt() == 8);
    }

    // 4. Commit & Undo/Redo scan.clean_islands, scan.caliper_scale, scan.align_321, scan.set_transform (preserving 4x4 rotation!), scan.symmetry_plane
    const QString hashScanBase = srv.workspace().computeWorkspaceStateHash();
    auto commitAndCheckUndoRedo = [&](int reqBase, const Model::CadTransaction& tx) {
        const QString hBefore = srv.workspace().computeWorkspaceStateHash();
        const QJsonObject c = rpcCall(srv, reqBase, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
            {QStringLiteral("stageMode"), QStringLiteral("CommitUndoable")},
            {QStringLiteral("transaction"), tx.toJson()}
        }).value(QStringLiteral("result")).toObject();
        const QString hAfter = c.value(QStringLiteral("stateHashAfter")).toString();
        assert(!hAfter.isEmpty() && hAfter != hBefore);
        const QJsonObject u = rpcCall(srv, reqBase + 1, QStringLiteral("workspace.undo")).value(QStringLiteral("result")).toObject();
        assert(u.value(QStringLiteral("stateHash")).toString() == hBefore);
        const QJsonObject r = rpcCall(srv, reqBase + 2, QStringLiteral("workspace.redo")).value(QStringLiteral("result")).toObject();
        assert(r.value(QStringLiteral("stateHash")).toString() == hAfter);
    };

    {
        Model::ParamBag bag;
        bag.setInt(QStringLiteral("minIslandTriangles"), 5);
        Model::CadTransaction tx;
        tx.ops.push_back(Model::WorkspaceDomainOp{QStringLiteral("scan.clean_islands"), QStringLiteral("CleanIslands"), bag});
        commitAndCheckUndoRedo(230, tx);
        assert(srv.workspace().scanState().hiddenIslandCount == 1);
        assert(srv.workspace().scanState().hiddenTriangleCount == 2);
    }
    {
        Model::ParamBag bag;
        bag.setVec3(QStringLiteral("pointA"), {0, 0, 0});
        bag.setVec3(QStringLiteral("pointB"), {50, 0, 0});
        bag.setLength(QStringLiteral("realDistanceMm"), 100.0); // scale = 2.0
        Model::CadTransaction tx;
        tx.ops.push_back(Model::WorkspaceDomainOp{QStringLiteral("scan.caliper_scale"), QStringLiteral("Caliper2x"), bag});
        commitAndCheckUndoRedo(240, tx);
        assert(approxEq(srv.workspace().scanState().transform.scale, 2.0, 1e-6));
    }
    {
        Model::ParamBag bag;
        bag.setVec3(QStringLiteral("primaryPlaneNormal"), {0, 1, 0});
        bag.setVec3(QStringLiteral("secondaryAxisDir"), {1, 0, 0});
        bag.setVec3(QStringLiteral("originPoint"), {10, 20, 30});
        Model::CadTransaction tx;
        tx.ops.push_back(Model::WorkspaceDomainOp{QStringLiteral("scan.align_321"), QStringLiteral("Align321"), bag});
        commitAndCheckUndoRedo(250, tx);

        // Verify scan.set_transform translationMm preserves the 3x3 rotation from align_321!
        const Eigen::Matrix3d rotBefore = srv.workspace().scanState().transform.alignmentMatrix.block<3, 3>(0, 0);
        Model::ParamBag trBag;
        trBag.setVec3(QStringLiteral("translationMm"), {5, -5, 15});
        Model::CadTransaction trTx;
        trTx.ops.push_back(Model::WorkspaceDomainOp{QStringLiteral("scan.set_transform"), QStringLiteral("NudgeScan"), trBag});
        commitAndCheckUndoRedo(255, trTx);
        const Eigen::Matrix3d rotAfter = srv.workspace().scanState().transform.alignmentMatrix.block<3, 3>(0, 0);
        assert((rotAfter - rotBefore).cwiseAbs().maxCoeff() < 1e-9);
    }
    {
        Model::ParamBag bag;
        bag.setVec3(QStringLiteral("leftPoint"), {-40, 0, 0});
        bag.setVec3(QStringLiteral("rightPoint"), {40, 0, 0});
        bag.setInt(QStringLiteral("icpIterations"), 3);
        Model::CadTransaction tx;
        tx.ops.push_back(Model::WorkspaceDomainOp{QStringLiteral("scan.symmetry_plane"), QStringLiteral("SymPlane"), bag});
        commitAndCheckUndoRedo(260, tx);
    }
    (void)hashScanBase;

    // 5. Pure-RAM workspace.import_step_bytes (Positive + Negative controls)
    const TopoDS_Shape boxShape = BRepPrimAPI_MakeBox(30.0, 20.0, 10.0).Shape();
    const auto stepExport = Model::StepPartExporter::exportShapesToBytes({boxShape});
    assert(stepExport.ok && !stepExport.stepBytes.isEmpty());

    const QString hashBeforeStep = srv.workspace().computeWorkspaceStateHash();
    // Negative control: garbage STEP bytes -> -32000 ERR_STEP_IMPORT_FAILED without mutating stateHash!
    const QJsonObject badStep = rpcCall(srv, 270, QStringLiteral("workspace.import_step_bytes"), QJsonObject{
        {QStringLiteral("stepBase64"), QString::fromLatin1(QByteArray("NOT_A_STEP_FILE_GARBAGE").toBase64())}
    });
    assert(badStep.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt() == -32000);
    assert(badStep.value(QStringLiteral("error")).toObject()
               .value(QStringLiteral("data")).toObject()
               .value(QStringLiteral("errorCode")).toString() == QLatin1String("ERR_STEP_IMPORT_FAILED"));
    assert(srv.workspace().computeWorkspaceStateHash() == hashBeforeStep);

    // Positive control: valid STEP bytes -> creates solid.imported_body via inlineBrepZ, supports Undo/Redo & .tcproj v3 round-trip
    const QJsonObject goodStep = rpcCall(srv, 271, QStringLiteral("workspace.import_step_bytes"), QJsonObject{
        {QStringLiteral("name"), QStringLiteral("HardwareBlock")},
        {QStringLiteral("stepBase64"), QString::fromLatin1(stepExport.stepBytes.toBase64())},
        {QStringLiteral("returnSceneTcms"), true}
    });
    assert(!goodStep.contains(QStringLiteral("error")));
    const QJsonObject gsRes = goodStep.value(QStringLiteral("result")).toObject();
    const QString hashAfterStep = gsRes.value(QStringLiteral("stateHashAfter")).toString();
    assert(hashAfterStep != hashBeforeStep);
    assert(srv.workspace().partDocument().bodyRegistry().activeCount() == 1);
    assert(Workspace::TcmsPacketInspector::validatePacket(srv.takePendingBinaryAttachment()));

    const QJsonObject stepUndo = rpcCall(srv, 272, QStringLiteral("workspace.undo")).value(QStringLiteral("result")).toObject();
    assert(stepUndo.value(QStringLiteral("stateHash")).toString() == hashBeforeStep);
    assert(srv.workspace().partDocument().bodyRegistry().activeCount() == 0);
    const QJsonObject stepRedo = rpcCall(srv, 273, QStringLiteral("workspace.redo")).value(QStringLiteral("result")).toObject();
    assert(stepRedo.value(QStringLiteral("stateHash")).toString() == hashAfterStep);
    assert(srv.workspace().partDocument().bodyRegistry().activeCount() == 1);
}

} // namespace

int main()
{
    testCatalogsAndUnitExpressions();
    testSketchGetStateAndSolveDrag60Fps();
    testGhostPreviewOverlayScanDomainOpsAndStepImport();
    std::cout << "[PASS] WebP2KernelBridgeTest (W2-T0) completed 100% cleanly." << std::endl;
    return 0;
}
