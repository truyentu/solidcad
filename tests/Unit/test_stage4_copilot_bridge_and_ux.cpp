// tests/Unit/test_stage4_copilot_bridge_and_ux.cpp
// Stage 4B (M-AI-09) Headless + Widget Integration Tests:
//   Suite A: L0 Offline default (0 IPC pipe, 0 SHM, 0 sidecar) & L0..L3 ScanSharedMemory gating
//   Suite B: L1 Silent Assistant (1-click SolveSpace conflict fix via QUndoStack, STL M10 stud suggestion, DFM warning)
//   Suite C: L2 LocalIpcBridge NamedPipe 4 primitives + GhostPreview -> Tab Commit -> Ctrl+Z Undo + Esc Reject DPO trace
//   Suite D: L3 Ctrl+K async tubecad-ai-sidecar execution (non-blocking event loop) -> GhostPreview + DFM Verified -> Tab -> Undo

#include "app/SpatialCopilotController.h"
#include "app/SpatialCopilotOverlays.h"

#include <TubeCAD/App/Commands/CadTransactionUndoCommand.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanSharedMemory.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/FlightRecorder.h>
#include <TubeCAD/Workspace/LocalIpcBridge.h>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>

#include <Eigen/Geometry>

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QUndoStack>
#include <QWidget>

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace TubeCAD;

namespace {

QByteArray packMcp(const QJsonObject& payload)
{
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    return QByteArray("Content-Length: ") + QByteArray::number(body.size()) + "\r\n\r\n" + body;
}

QJsonObject sendLocalPipeRpc(QLocalSocket& sock, int id, const QString& method, const QJsonObject& params)
{
    const QByteArray frame = packMcp(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), params}
    });
    sock.write(frame);
    sock.flush();

    QByteArray buf;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 15000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (sock.bytesAvailable() > 0) {
            buf.append(sock.readAll());
        }
        const int sep = buf.indexOf("\r\n\r\n");
        if (sep > 0) {
            const QByteArray hdr = buf.left(sep);
            int contentLen = -1;
            for (const QByteArray& line : hdr.split('\n')) {
                const QByteArray trimmed = line.trimmed();
                if (trimmed.toLower().startsWith("content-length:")) {
                    contentLen = trimmed.mid(15).trimmed().toInt();
                }
            }
            assert(contentLen > 0);
            if (buf.size() >= sep + 4 + contentLen) {
                const QByteArray jsonBytes = buf.mid(sep + 4, contentLen);
                return QJsonDocument::fromJson(jsonBytes).object();
            }
        }
    }
    assert(false && "Timed out waiting for LocalIpcBridge MCP response");
    return {};
}

std::shared_ptr<const Scan::ImmutableRawMesh> buildSyntheticM10StudScan()
{
    // Build a vertical Ø10.0 mm (R=5.0) M10 stud at (-30, 20), z in [15, 38]
    std::vector<float> verts;
    std::vector<float> normals;
    auto pushTri = [&](Eigen::Vector3f a, Eigen::Vector3f b, Eigen::Vector3f c) {
        Eigen::Vector3f n = (b - a).cross(c - a);
        const float ln = n.norm();
        if (ln > 1e-9f) n /= ln; else n = Eigen::Vector3f::UnitZ();
        for (const auto& v : {a, b, c}) {
            verts.push_back(v.x());
            verts.push_back(v.y());
            verts.push_back(v.z());
        }
        normals.push_back(n.x());
        normals.push_back(n.y());
        normals.push_back(n.z());
    };

    const float cx = -30.0f, cy = 20.0f, r = 5.0f;
    // Planar flange deck at z = 15.0 mm around the stud base
    for (int ix = 0; ix < 24; ++ix) {
        const float x0 = -70.0f + 80.0f * (static_cast<float>(ix) / 24);
        const float x1 = -70.0f + 80.0f * (static_cast<float>(ix + 1) / 24);
        for (int iy = 0; iy < 24; ++iy) {
            const float y0 = -20.0f + 80.0f * (static_cast<float>(iy) / 24);
            const float y1 = -20.0f + 80.0f * (static_cast<float>(iy + 1) / 24);
            const float mx = 0.5f * (x0 + x1);
            const float my = 0.5f * (y0 + y1);
            if (std::hypot(mx - cx, my - cy) < r + 0.6f) continue;
            pushTri({x0, y0, 15.0f}, {x1, y0, 15.0f}, {x1, y1, 15.0f});
            pushTri({x0, y0, 15.0f}, {x1, y1, 15.0f}, {x0, y1, 15.0f});
        }
    }
    constexpr int kNTheta = 40;
    constexpr int kNZ = 12;
    for (int iz = 0; iz < kNZ; ++iz) {
        const float z0 = 15.0f + 23.0f * (static_cast<float>(iz) / kNZ);
        const float z1 = 15.0f + 23.0f * (static_cast<float>(iz + 1) / kNZ);
        for (int it = 0; it < kNTheta; ++it) {
            const float a0 = 6.2831853f * (static_cast<float>(it) / kNTheta);
            const float a1 = 6.2831853f * (static_cast<float>(it + 1) / kNTheta);
            const Eigen::Vector3f p0(cx + r * std::cos(a0), cy + r * std::sin(a0), z0);
            const Eigen::Vector3f p1(cx + r * std::cos(a1), cy + r * std::sin(a1), z0);
            const Eigen::Vector3f p2(cx + r * std::cos(a1), cy + r * std::sin(a1), z1);
            const Eigen::Vector3f p3(cx + r * std::cos(a0), cy + r * std::sin(a0), z1);
            pushTri(p0, p1, p2);
            pushTri(p0, p2, p3);
        }
    }
    return Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
}

void testSuiteA_L0OfflineDefaultAndModeGating()
{
    std::cout << "[Stage4B Suite A] L0 Offline Default (0 IPC, 0 SHM, 0 Sidecar) & L0..L3 Mode Gating..." << std::endl;
    Model::PartDocument partDoc;
    Workspace::CadWorkspaceDocument wsDoc(&partDoc);
    QUndoStack undoStack;
    QWidget viewportHost;
    viewportHost.resize(960, 600);

    SpatialCopilotController copilot(&wsDoc, &undoStack, nullptr, &viewportHost, nullptr);

    // L0 Offline MUST be the strict startup default!
    assert(copilot.level() == Workspace::CopilotLevel::L0_Offline);
    assert(copilot.ipcBridge() != nullptr);
    assert(!copilot.ipcBridge()->isListening());
    assert(copilot.ipcBridge()->serverName().isEmpty());
    assert(copilot.ipcBridge()->sharedMemoryName().isEmpty());
    assert(!copilot.isSidecarRunning());
    assert(!copilot.hasActiveGhostPreview());

    // Attach scan mesh -> L0 & L1 STILL publish 0 shared memory and open 0 IPC sockets!
    auto mesh = buildSyntheticM10StudScan();
    auto bvh = Scan::ScanBvh::build(mesh);
    assert(mesh && bvh);
    wsDoc.setRawScanResources(mesh, bvh);
    copilot.notifyScanUpdated();
    assert(!copilot.ipcBridge()->isListening());
    assert(copilot.ipcBridge()->sharedMemoryName().isEmpty());

    copilot.setLevel(Workspace::CopilotLevel::L1_SilentAssist);
    assert(copilot.level() == Workspace::CopilotLevel::L1_SilentAssist);
    assert(!copilot.ipcBridge()->isListening());
    assert(copilot.ipcBridge()->sharedMemoryName().isEmpty());

    // Switch to L2 -> NamedPipe opens + Read-Only ScanSharedMemory publishes automatically!
    copilot.setLevel(Workspace::CopilotLevel::L2_GhostAutoComplete);
    assert(copilot.ipcBridge()->isListening());
    assert(!copilot.ipcBridge()->serverName().isEmpty());
    const QString shmName = copilot.ipcBridge()->sharedMemoryName();
    assert(!shmName.isEmpty());

    {
        auto clientAttach = Scan::ScanSharedMemoryClient::attachReadOnly(shmName.toStdString());
        assert(clientAttach.valid);
        assert(clientAttach.mesh != nullptr);
        assert(!clientAttach.mesh->hasMaterializedVectorCopy());
        assert(clientAttach.mesh->triangleCount() == mesh->triangleCount());
        assert(clientAttach.attachTimeMs < 5.0);
    }

    // Switch back to L0 -> Pipe closes & OS kernel reclaims ScanSharedMemory immediately!
    copilot.setLevel(Workspace::CopilotLevel::L0_Offline);
    assert(!copilot.ipcBridge()->isListening());
    assert(copilot.ipcBridge()->serverName().isEmpty());
    assert(copilot.ipcBridge()->sharedMemoryName().isEmpty());
    const auto reclaimed = Scan::ScanSharedMemoryClient::attachReadOnly(shmName.toStdString());
    assert(!reclaimed.valid);
}

void testSuiteB_L1SilentDfmAndConstraintAssistant()
{
    std::cout << "[Stage4B Suite B] L1 Silent Assistant (1-Click SolveSpace Fix, STL M10 Stud Advisor, Early DFM)..." << std::endl;
    Model::PartDocument partDoc;
    Workspace::CadWorkspaceDocument wsDoc(&partDoc);
    QUndoStack undoStack;
    QWidget viewportHost;

    auto mesh = buildSyntheticM10StudScan();
    auto bvh = Scan::ScanBvh::build(mesh);
    wsDoc.scanState().hasState = true;
    wsDoc.scanState().transform.scale = 1.0;
    wsDoc.setRawScanResources(mesh, bvh);

    SpatialCopilotController copilot(&wsDoc, &undoStack, nullptr, &viewportHost, nullptr);
    copilot.setLevel(Workspace::CopilotLevel::L1_SilentAssist);
    assert(!copilot.ipcBridge()->isListening());

    // 1) Create an over-constrained Sketch (Horizontal + Vertical on the same line)
    Model::Sketch* sk = partDoc.addSketch(Geometry::Plane::XY());
    auto* p1 = sk->addPoint(0.0, 0.0);
    auto* p2 = sk->addPoint(40.0, 25.0);
    auto* ln = sk->addLine(p1, p2);
    sk->addConstraintRecord({0, Solver::ConstraintType::Fixed, p1->id(), -1, 0.0});
    sk->addConstraintRecord({0, Solver::ConstraintType::Fixed, p2->id(), -1, 0.0});
    sk->addConstraintRecord({0, Solver::ConstraintType::Horizontal, ln->id(), -1, 0.0});
    const int badConId = sk->addConstraintRecord({0, Solver::ConstraintType::Vertical, ln->id(), -1, 0.0});
    assert(badConId > 0);
    sk->solve();
    assert(!sk->conflictingConstraintIds().empty());

    copilot.evaluateSilentAssist();
    assert(copilot.currentSilentHint().active);
    assert(copilot.currentSilentHint().kind == SilentHintKind::SolveSpaceConflict);

    // 1-Click Fix removes conflicting constraint via undoable CadTransactionUndoCommand!
    assert(copilot.applyCurrentSilentHint());
    assert(sk->conflictingConstraintIds().empty());
    assert(undoStack.count() == 1);

    // Undo restores the conflict cleanly; Redo resolves it again!
    undoStack.undo();
    assert(!sk->conflictingConstraintIds().empty());
    undoStack.redo();
    assert(sk->conflictingConstraintIds().empty());

    // 2) Probe STL scan around (-30, 20, 26) -> suggests M10 fastener!
    const QString suggestedBolt = copilot.probeScanBoltSuggestion(Eigen::Vector3d(-30.0, 20.0, 26.0), 15.0);
    assert(suggestedBolt == QStringLiteral("M10"));
    assert(copilot.currentSilentHint().active);
    assert(copilot.currentSilentHint().kind == SilentHintKind::BoltSizeSuggestion);
    assert(copilot.currentSilentHint().summaryText.contains(QStringLiteral("M10")));

    // 3) Early DFM Warning when unnotched/colliding geometry violates shop-floor DFM
    TubeCore::CutWeldMemberSpec s1;
    s1.name = QStringLiteral("H1");
    s1.startPoint = Eigen::Vector3d(-100.0, 0.0, 26.0);
    s1.endPoint = Eigen::Vector3d(100.0, 0.0, 26.0);
    s1.outerDiameterMm = 48.3;
    s1.wallThicknessMm = 3.0;
    assert(wsDoc.tubeAssembly().addCutWeldMember(s1) > 0); // Collides with M10 stud at (-30, 20, 26)!

    copilot.clearBoltSuggestion();
    copilot.evaluateSilentAssist();
    assert(copilot.currentSilentHint().active);
    assert(copilot.currentSilentHint().kind == SilentHintKind::EarlyDfmWarning);
}

void testSuiteC_L2LocalIpcGhostPreviewTabCommitUndoAndDpo()
{
    std::cout << "[Stage4B Suite C] L2 Local IPC Bridge + GhostPreview -> Tab Commit -> Ctrl+Z Undo + Esc DPO Pair..." << std::endl;
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString tracePath = tmpDir.filePath(QStringLiteral("stage4b_dpo.tctrace.jsonl"));

    Model::PartDocument partDoc;
    Workspace::CadWorkspaceDocument wsDoc(&partDoc);
    Workspace::FlightRecorder recorder(tracePath, true);
    wsDoc.setFlightRecorder(&recorder);
    QUndoStack undoStack;
    QWidget viewportHost;

    auto mesh = buildSyntheticM10StudScan();
    auto bvh = Scan::ScanBvh::build(mesh);
    wsDoc.scanState().hasState = true;
    wsDoc.scanState().transform.scale = 1.0;
    wsDoc.setRawScanResources(mesh, bvh);

    SpatialCopilotController copilot(&wsDoc, &undoStack, &recorder, &viewportHost, nullptr);
    copilot.setLevel(Workspace::CopilotLevel::L2_GhostAutoComplete);
    assert(copilot.ipcBridge()->isListening());

    QLocalSocket sock;
    sock.connectToServer(copilot.ipcBridge()->serverName());
    assert(sock.waitForConnected(5000));

    // 1) Primitive: workspace.capture_snapshot with ROI
    copilot.ipcBridge()->setRoiBoxMm(true, Eigen::Vector3d(-50.0, 0.0, 10.0), Eigen::Vector3d(-10.0, 40.0, 45.0));
    const QJsonObject snapResp = sendLocalPipeRpc(sock, 1, QStringLiteral("workspace.capture_snapshot"),
                                                  QJsonObject{{QStringLiteral("detailLevel"), QStringLiteral("Compact")}});
    assert(snapResp.value(QStringLiteral("result")).toObject().contains(QStringLiteral("globalAndScan")));

    // 2) Primitive: scan.query_analytic (extract_stud -> M10)
    const QJsonObject scanResp = sendLocalPipeRpc(sock, 2, QStringLiteral("scan.query_analytic"), QJsonObject{
        {QStringLiteral("queryType"), QStringLiteral("extract_stud")},
        {QStringLiteral("seedPointWorld"), QJsonArray{-30.0, 20.0, 26.0}},
        {QStringLiteral("radiusMm"), 15.0}
    });
    assert(scanResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("suggestedThread")).toString() == QStringLiteral("M10"));

    // Build a clean candidate transaction (10 mm flange plate at z=60 clear of scan)
    Model::CadTransaction candTx;
    candTx.txId = QStringLiteral("ghost-cand-01");
    candTx.actor = Model::CadActorKind::AiCoPilot;
    candTx.intentSummary = QStringLiteral("Ghost Bolted Flange 10mm");
    {
        Model::CreateDatumPlaneOp dp;
        dp.planeId = -100;
        dp.name = QStringLiteral("GhostDeck");
        dp.plane = Geometry::Plane(Geometry::Point3(0.0, 0.0, 60.0), Geometry::Vector3(0.0, 0.0, 1.0));
        candTx.ops.push_back(dp);

        Model::Sketch tmpSk(1, dp.plane);
        auto* p0 = tmpSk.addPoint(-40.0, -30.0);
        auto* p1 = tmpSk.addPoint(40.0, -30.0);
        auto* p2 = tmpSk.addPoint(40.0, 30.0);
        auto* p3 = tmpSk.addPoint(-40.0, 30.0);
        tmpSk.addLine(p0, p1); tmpSk.addLine(p1, p2); tmpSk.addLine(p2, p3); tmpSk.addLine(p3, p0);

        Model::CreateSketchOp csk;
        csk.sketchId = -101;
        csk.name = QStringLiteral("GhostProfile");
        csk.supportKind = QStringLiteral("ReferencePlane");
        csk.referencePlaneId = -100;
        csk.plane = dp.plane;
        csk.initialSnapshot = Model::SketchStateSnapshot::capture(tmpSk);
        candTx.ops.push_back(csk);

        Model::CreateFeatureOp ext;
        ext.featureId = -102;
        ext.typeId = QStringLiteral("solid.extrude");
        ext.name = QStringLiteral("GhostPlate");
        ext.params.setObjectRef(QStringLiteral("sketchId"), -101);
        ext.params.setLength(QStringLiteral("depthMm"), 10.0);
        candTx.ops.push_back(ext);
    }

    // 3) Primitive: sandbox.verify_candidate
    const QJsonObject verResp = sendLocalPipeRpc(sock, 3, QStringLiteral("sandbox.verify_candidate"),
                                                 QJsonObject{{QStringLiteral("transaction"), candTx.toJson()}});
    assert(verResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("pha1Passed")).toBool() == true);

    // 4) Primitive: workspace.stage_or_commit (GhostPreview) -> ZERO live tree mutation!
    const QJsonObject stageResp = sendLocalPipeRpc(sock, 4, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("transaction"), candTx.toJson()},
        {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")}
    });
    assert(stageResp.value(QStringLiteral("result")).toObject().value(QStringLiteral("staged")).toBool() == true);
    assert(partDoc.bodyRegistry().activeCount() == 0);
    assert(undoStack.count() == 0);
    assert(copilot.hasActiveGhostPreview());
    assert(copilot.ghostDfmVerified());
    assert(!copilot.activeGhostProposal().previewShape.IsNull());

    // Press Tab -> acceptGhostPreview() commits real CadTransactionUndoCommand onto QUndoStack!
    assert(copilot.acceptGhostPreview());
    assert(!copilot.hasActiveGhostPreview());
    assert(partDoc.bodyRegistry().activeCount() == 1);
    assert(undoStack.count() == 1);

    // Press Ctrl+Z -> undoStack.undo() removes 100% of created solid/sketch/datum (0 ghosts)!
    undoStack.undo();
    assert(partDoc.bodyRegistry().activeCount() == 0);
    assert(partDoc.sketches().empty());

    // Redo & Undo again to verify repeatability
    undoStack.redo();
    assert(partDoc.bodyRegistry().activeCount() == 1);
    undoStack.undo();
    assert(partDoc.bodyRegistry().activeCount() == 0);

    // Stage a second GhostPreview -> Reject via Esc -> Commit user's tuned 16mm alternative -> Verify DPO pair!
    Model::CadTransaction rejTx = candTx;
    rejTx.txId = QStringLiteral("ghost-rejected-10mm");
    sendLocalPipeRpc(sock, 5, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("transaction"), rejTx.toJson()},
        {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")}
    });
    assert(copilot.hasActiveGhostPreview());
    copilot.rejectGhostPreview(); // Simulates pressing Esc or clicking [✕ Reject]
    assert(!copilot.hasActiveGhostPreview());
    assert(partDoc.bodyRegistry().activeCount() == 0);

    // Now user commits chosen 16mm version onto QUndoStack (with full multi-domain wsDoc context!) -> FlightRecorder MUST emit a ghost_rejected_or_tuned DPO pair!
    Model::CadTransaction chosenTx = candTx;
    chosenTx.txId = QStringLiteral("user-chosen-16mm");
    chosenTx.actor = Model::CadActorKind::UserCard;
    std::get<Model::CreateFeatureOp>(chosenTx.ops[2]).params.setLength(QStringLiteral("depthMm"), 16.0);
    undoStack.push(new App::CadTransactionUndoCommand(&partDoc, chosenTx, QStringLiteral("Chosen 16mm Plate"), &recorder, {}, &wsDoc));
    assert(partDoc.bodyRegistry().activeCount() == 1);

    recorder.flush();
    assert(recorder.dpoPairCount() >= 1);
    QFile tf(tracePath);
    assert(tf.open(QIODevice::ReadOnly | QIODevice::Text));
    const QByteArray traceBytes = tf.readAll();
    assert(traceBytes.contains("\"kind\":\"dpo_pair\""));
    assert(traceBytes.contains("\"trigger\":\"ghost_rejected_or_tuned\""));
    assert(traceBytes.contains("ghost-rejected-10mm"));
    assert(traceBytes.contains("user-chosen-16mm"));

    // Stage a second independent solid body while Solid Body #1 is already committed -> Ghost previewShape MUST NOT duplicate untouched Body #1!
    Model::CadTransaction secondBodyTx;
    secondBodyTx.txId = QStringLiteral("ghost-second-body");
    secondBodyTx.actor = Model::CadActorKind::AiCoPilot;
    secondBodyTx.intentSummary = QStringLiteral("Second Standoff Boss");
    {
        Model::CreateDatumPlaneOp dp2;
        dp2.planeId = -200;
        dp2.name = QStringLiteral("BossDeck2");
        dp2.plane = Geometry::Plane(Geometry::Point3(120.0, 0.0, 60.0), Geometry::Vector3(0.0, 0.0, 1.0));
        secondBodyTx.ops.push_back(dp2);

        Model::Sketch sk2(1, dp2.plane);
        auto* q0 = sk2.addPoint(-15.0, -15.0);
        auto* q1 = sk2.addPoint(15.0, -15.0);
        auto* q2 = sk2.addPoint(15.0, 15.0);
        auto* q3 = sk2.addPoint(-15.0, 15.0);
        sk2.addLine(q0, q1); sk2.addLine(q1, q2); sk2.addLine(q2, q3); sk2.addLine(q3, q0);

        Model::CreateSketchOp csk2;
        csk2.sketchId = -201;
        csk2.name = QStringLiteral("BossSk2");
        csk2.supportKind = QStringLiteral("ReferencePlane");
        csk2.referencePlaneId = -200;
        csk2.plane = dp2.plane;
        csk2.initialSnapshot = Model::SketchStateSnapshot::capture(sk2);
        secondBodyTx.ops.push_back(csk2);

        Model::CreateFeatureOp ext2;
        ext2.featureId = -202;
        ext2.typeId = QStringLiteral("solid.extrude");
        ext2.name = QStringLiteral("BossSolid2");
        ext2.params.setObjectRef(QStringLiteral("sketchId"), -201);
        ext2.params.setLength(QStringLiteral("depthMm"), 12.0);
        secondBodyTx.ops.push_back(ext2);
    }
    sendLocalPipeRpc(sock, 6, QStringLiteral("workspace.stage_or_commit"), QJsonObject{
        {QStringLiteral("transaction"), secondBodyTx.toJson()},
        {QStringLiteral("stageMode"), QStringLiteral("GhostPreview")}
    });
    assert(copilot.hasActiveGhostPreview());
    int ghostSolidCount = 0;
    for (TopExp_Explorer exp(copilot.activeGhostProposal().previewShape, TopAbs_SOLID); exp.More(); exp.Next()) {
        ++ghostSolidCount;
    }
    assert(ghostSolidCount == 1); // Only new BossSolid2, NOT untouched Chosen 16mm Plate!
    copilot.rejectGhostPreview();
    sock.disconnectFromServer();
}

void testSuiteD_L3CtrlKAsyncSidecarAgentEndToEnd()
{
    std::cout << "[Stage4B Suite D] L3 Ctrl+K Async Sidecar Execution (Non-Blocking Loop) -> Ghost -> Tab -> Undo..." << std::endl;
    Model::PartDocument partDoc;
    Workspace::CadWorkspaceDocument wsDoc(&partDoc);
    QUndoStack undoStack;
    QWidget viewportHost;
    viewportHost.resize(1024, 720);

    SpatialCopilotController copilot(&wsDoc, &undoStack, nullptr, &viewportHost, nullptr);
    copilot.openCtrlKPalette(); // Auto-activates L3_GoalAgent + opens Ctrl+K palette!
    assert(copilot.level() == Workspace::CopilotLevel::L3_GoalAgent);
    assert(copilot.ipcBridge()->isListening());

    // Measure UI event-loop responsiveness (60 FPS ~16ms tick) while Python sidecar + C++ sandbox worker run!
    int tickCount = 0;
    qint64 maxTickGapMs = 0;
    QElapsedTimer gapTimer;
    gapTimer.start();

    QTimer frameTicker;
    frameTicker.setInterval(15);
    QObject::connect(&frameTicker, &QTimer::timeout, [&]() {
        const qint64 gap = gapTimer.restart();
        if (tickCount > 0 && gap > maxTickGapMs) maxTickGapMs = gap;
        ++tickCount;
    });
    frameTicker.start();

    QEventLoop waitLoop;
    bool ghostArrived = false;
    QString errReceived;
    QObject::connect(&copilot, &SpatialCopilotController::ghostProposalStaged, &waitLoop, [&]() {
        ghostArrived = true;
        waitLoop.quit();
    });
    QObject::connect(&copilot, &SpatialCopilotController::sidecarQueryFailed, &waitLoop, [&](const QString& err) {
        errReceived = err;
        waitLoop.quit();
    });
    QTimer safetyTimeout;
    safetyTimeout.setSingleShot(true);
    QObject::connect(&safetyTimeout, &QTimer::timeout, &waitLoop, &QEventLoop::quit);
    safetyTimeout.start(45000);

    assert(copilot.submitCtrlKPrompt(QStringLiteral("Create a 10 mm bolted flange bracket plate with 4x M10 holes")));
    waitLoop.exec();
    frameTicker.stop();

    if (!errReceived.isEmpty()) {
        std::cerr << "Sidecar error: " << errReceived.toStdString() << std::endl;
    }
    assert(ghostArrived);
    assert(tickCount >= 3);
    assert(maxTickGapMs < 250); // Proves UI thread was NEVER blocked by sidecar/sandbox verification!

    assert(copilot.hasActiveGhostPreview());
    assert(copilot.ghostDfmVerified());
    assert(partDoc.bodyRegistry().activeCount() == 0); // Still 0 mutation until Tab!

    // Accept via Tab -> Commits onto QUndoStack -> Verify 3D solid volume > 0 -> Undo via Ctrl+Z!
    assert(copilot.acceptGhostPreview());
    assert(!copilot.hasActiveGhostPreview());
    assert(partDoc.bodyRegistry().activeCount() == 1);
    GProp_GProps props;
    BRepGProp::VolumeProperties(partDoc.shape(), props);
    assert(props.Mass() > 1000.0);

    undoStack.undo();
    assert(partDoc.bodyRegistry().activeCount() == 0);
}

void testSuiteE_ReviewerTuneInCardL2TubesAndCancelIsolation()
{
    std::cout << "[Stage4B Suite E] Tune-in-Card Edit DPO, L2 Tube Auto-Notch, Focus Handles & Reload Cancel Race..." << std::endl;
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString tracePath = tmpDir.filePath(QStringLiteral("stage4b_tune.tctrace.jsonl"));

    Model::PartDocument partDoc;
    Workspace::CadWorkspaceDocument wsDoc(&partDoc);
    Workspace::FlightRecorder recorder(tracePath, true);
    wsDoc.setFlightRecorder(&recorder);
    QUndoStack undoStack;
    QWidget viewportHost;
    viewportHost.resize(1024, 720);

    SpatialCopilotController copilot(&wsDoc, &undoStack, &recorder, &viewportHost, nullptr);
    copilot.setLevel(Workspace::CopilotLevel::L2_GhostAutoComplete);

    int tunedFeatureId = -1;
    copilot.setTuneInCardCallback([&](int createdFeatId, const Model::CadTransaction&) {
        tunedFeatureId = createdFeatId;
    });

    // 1) Stage multi-op Ghost Proposal -> Click [Tune in Card] -> Commits feature & opens Edit Card -> Edit emits DPO!
    Model::CadTransaction ghostTx;
    ghostTx.txId = QStringLiteral("ghost-initial-10mm");
    ghostTx.actor = Model::CadActorKind::AiCoPilot;
    ghostTx.intentSummary = QStringLiteral("AI Flange 10mm");
    {
        Model::Sketch tmpSk(1, Geometry::Plane::XY());
        auto* p0 = tmpSk.addPoint(-25.0, -20.0);
        auto* p1 = tmpSk.addPoint(25.0, -20.0);
        auto* p2 = tmpSk.addPoint(25.0, 20.0);
        auto* p3 = tmpSk.addPoint(-25.0, 20.0);
        tmpSk.addLine(p0, p1); tmpSk.addLine(p1, p2); tmpSk.addLine(p2, p3); tmpSk.addLine(p3, p0);

        Model::CreateSketchOp csk;
        csk.sketchId = -101;
        csk.name = QStringLiteral("TuneSketch");
        csk.supportKind = QStringLiteral("Plane");
        csk.plane = Geometry::Plane::XY();
        csk.initialSnapshot = Model::SketchStateSnapshot::capture(tmpSk);
        ghostTx.ops.push_back(csk);

        Model::CreateFeatureOp ext;
        ext.featureId = -102;
        ext.typeId = QStringLiteral("solid.extrude");
        ext.name = QStringLiteral("TunePlate");
        ext.params.setObjectRef(QStringLiteral("sketchId"), -101);
        ext.params.setLength(QStringLiteral("depthMm"), 10.0);
        ghostTx.ops.push_back(ext);
    }
    assert(copilot.ipcBridge()->buildAndStageGhostProposal(ghostTx, Workspace::VerifyOptions{}));
    assert(copilot.hasActiveGhostPreview());
    assert(copilot.tuneGhostInCommandCard());
    assert(!copilot.hasActiveGhostPreview());
    assert(tunedFeatureId > 0);
    assert(partDoc.bodyRegistry().activeCount() == 1);
    assert(undoStack.count() == 1);

    // Simulate user refining depthMm -> 18.0 mm inside the opened Edit Feature card!
    Model::CadTransaction editTx;
    editTx.txId = QStringLiteral("user-tuned-18mm");
    editTx.actor = Model::CadActorKind::UserCard;
    editTx.intentSummary = QStringLiteral("Edit TunePlate Depth");
    Model::UpdateFeatureParamsOp upd;
    upd.featureId = tunedFeatureId;
    upd.afterParams.setObjectRef(QStringLiteral("sketchId"), partDoc.sketches().front()->id());
    upd.afterParams.setLength(QStringLiteral("depthMm"), 18.0);
    editTx.ops.push_back(upd);
    undoStack.push(new App::CadTransactionUndoCommand(&partDoc, editTx, QStringLiteral("Tune Depth"), &recorder, {}, &wsDoc));

    recorder.flush();
    assert(recorder.dpoPairCount() >= 1);
    {
        QFile f(tracePath);
        assert(f.open(QIODevice::ReadOnly | QIODevice::Text));
        const QByteArray bytes = f.readAll();
        assert(bytes.contains("\"trigger\":\"ghost_rejected_or_tuned\""));
        assert(bytes.contains("ghost-initial-10mm"));
        assert(bytes.contains("user-tuned-18mm"));
    }

    // Undo both Edit and Tune commit back to clean workspace
    undoStack.undo();
    undoStack.undo();
    assert(partDoc.bodyRegistry().activeCount() == 0);

    // 2) L2 Contextual Auto-Complete on 2 intersecting unnotched tubes -> Tab Accept notches branch!
    TubeCore::CutWeldMemberSpec hSpec;
    hSpec.name = QStringLiteral("HeaderTube");
    hSpec.role = TubeCore::TubeRole::MainHoop;
    hSpec.startPoint = Eigen::Vector3d(-150.0, 0.0, 0.0);
    hSpec.endPoint = Eigen::Vector3d(150.0, 0.0, 0.0);
    hSpec.outerDiameterMm = 48.3;
    hSpec.wallThicknessMm = 3.0;
    const int hId = wsDoc.tubeAssembly().addCutWeldMember(hSpec);

    TubeCore::CutWeldMemberSpec bSpec;
    bSpec.name = QStringLiteral("BranchTube");
    bSpec.role = TubeCore::TubeRole::CrossBar;
    bSpec.startPoint = Eigen::Vector3d(0.0, 0.0, 0.0);
    bSpec.endPoint = Eigen::Vector3d(0.0, 200.0, 0.0);
    bSpec.outerDiameterMm = 38.0;
    bSpec.wallThicknessMm = 2.5;
    const int bId = wsDoc.tubeAssembly().addCutWeldMember(bSpec);
    assert(hId > 0 && bId > 0);
    assert(!wsDoc.tubeAssembly().member(bId)->hasNotch);

    assert(copilot.proposeContextualAutoComplete());
    assert(copilot.hasActiveGhostPreview());
    assert(copilot.ghostDfmVerified());
    assert(copilot.acceptGhostPreview());
    assert(wsDoc.tubeAssembly().member(bId)->hasNotch);
    undoStack.undo();
    assert(!wsDoc.tubeAssembly().member(bId)->hasNotch);

    // 3) Focus-handle selection chip & mid-flight project reload cancellation immunity
    copilot.openCtrlKPalette();
    copilot.setActiveSelectionHints({{QStringLiteral("T1"), QStringLiteral("TubeMember"), Eigen::Vector3d::Zero()}});
    assert(copilot.ipcBridge()->activeUserSelection().size() == 1);
    assert(copilot.submitCtrlKPrompt(QStringLiteral("Create a 10 mm bolted flange bracket plate")));
    assert(copilot.isSidecarRunning());

    // Simulate opening a new .tcproj while sidecar is mid-flight -> must kill sidecar & prevent stale ghost!
    copilot.cancelActiveQueryAndClearGhost();
    assert(!copilot.isSidecarRunning());
    assert(!copilot.hasActiveGhostPreview());
    for (int i = 0; i < 10; ++i) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
    }
    assert(!copilot.hasActiveGhostPreview());
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
    QTemporaryDir isolatedQueueDir;
    assert(isolatedQueueDir.isValid());
    qputenv("TUBECAD_COPILOT_QUEUE_DIR", isolatedQueueDir.path().toUtf8());
    QApplication app(argc, argv);
    testSuiteA_L0OfflineDefaultAndModeGating();
    testSuiteB_L1SilentDfmAndConstraintAssistant();
    testSuiteC_L2LocalIpcGhostPreviewTabCommitUndoAndDpo();
    testSuiteD_L3CtrlKAsyncSidecarAgentEndToEnd();
    testSuiteE_ReviewerTuneInCardL2TubesAndCancelIsolation();
    std::cout << "[Stage4CopilotBridgeAndUxTest] ALL SUITES A..E PASSED!" << std::endl;
    return 0;
}
