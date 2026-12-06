// tests/Unit/test_stage4_sidecar_and_eval.cpp
// Stage 4A Quantitative TDD & Offline Replay Suite (M-AI-07 + M-AI-08):
//  (A) CpuOrthoIdShader Local 3D ROI Crop/Zoom (focusHandles & roiBoxMm) + workspace.capture_snapshot
//  (B) ScanSharedMemory Stress on real PG1_aligned.stl (366 MB / 7.33M tris) across 6 concurrent tubecad_worker
//      processes (< 5 ms attach, 0 RAM copy, clean OS handle reclamation on graceful + abrupt kill)
//  (C) Unified CadTransaction (CreateDatumPlaneOp, CreateSketchOp, WorkspaceDomainOp) + Safe AST TubeScript Compiler
//  (D) tubecad-ai-sidecar 2-Phase VerifierLoop + CADCodeVerify Visual QA + Best-of-N + 40-Case AI-CAD Eval Suite (L1..L4)

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Parametric/ParamTypes.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanSharedMemory.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadContextSnapshot.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/CpuOrthoIdShader.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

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
#include <QUuid>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace TubeCAD;

namespace {

QString findRepoRoot()
{
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i) {
        if (QFileInfo::exists(dir.filePath(QStringLiteral("CMakeLists.txt"))) &&
            QFileInfo::exists(dir.filePath(QStringLiteral("AGENTS.md")))) {
            return dir.absolutePath();
        }
        if (!dir.cdUp()) break;
    }
    return QDir::currentPath();
}

QString findWorkerExe()
{
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QString cand = appDir.filePath(QStringLiteral("tubecad_worker.exe"));
    assert(QFileInfo::exists(cand));
    return cand;
}

QString findPython3Exe()
{
    auto probe = [](const QString& exe) -> bool {
        if (exe.isEmpty() || exe.contains(QLatin1String("WindowsApps"), Qt::CaseInsensitive)) return false;
        if (!QFileInfo::exists(exe)) return false;
        QProcess p;
        p.start(exe, {QStringLiteral("-c"), QStringLiteral("import ast, json; print('OK')")});
        if (!p.waitForFinished(5000) || p.exitCode() != 0) return false;
        return QString::fromUtf8(p.readAllStandardOutput()).trimmed() == QLatin1String("OK");
    };

    const QString envPy = qEnvironmentVariable("TUBECAD_PYTHON_EXECUTABLE");
    if (probe(envPy)) return envPy;

    const QString home = QDir::homePath();
    const QStringList candidates = {
        QDir(home).filePath(QStringLiteral(".gemini/antigravity/plugin_data/brand-dev-kit/inspire-venv/Scripts/python.exe")),
        QStandardPaths::findExecutable(QStringLiteral("python")),
        QStandardPaths::findExecutable(QStringLiteral("python3"))
    };
    for (const QString& c : candidates) {
        if (probe(c)) return c;
    }
    return {};
}

QByteArray packMcpFrame(const QJsonObject& req)
{
    const QByteArray body = QJsonDocument(req).toJson(QJsonDocument::Compact);
    return QByteArray("Content-Length: ") + QByteArray::number(body.size()) + "\r\n\r\n" + body;
}

QJsonObject readMcpResponse(QProcess& proc, int timeoutMs = 15000)
{
    QByteArray& buf = *reinterpret_cast<QByteArray*>(proc.property("_mcpBuf").value<quintptr>());
    while (true) {
        const int sepIdx = buf.indexOf("\r\n\r\n");
        if (sepIdx > 0) {
            const QByteArray hdr = buf.left(sepIdx);
            int contentLen = -1;
            for (const QByteArray& line : hdr.split('\n')) {
                const QByteArray t = line.trimmed();
                if (t.toLower().startsWith("content-length:")) {
                    contentLen = t.mid(15).trimmed().toInt();
                }
            }
            assert(contentLen > 0);
            const int totalNeeded = sepIdx + 4 + contentLen;
            if (buf.size() >= totalNeeded) {
                const QByteArray payload = buf.mid(sepIdx + 4, contentLen);
                buf.remove(0, totalNeeded);
                const QJsonDocument jdoc = QJsonDocument::fromJson(payload);
                assert(jdoc.isObject());
                return jdoc.object();
            }
        }
        const bool gotBytes = proc.waitForReadyRead(timeoutMs);
        assert(gotBytes);
        buf.append(proc.readAllStandardOutput());
    }
}

void testSuiteA_RoiCropZoomShaderAndSnapshot()
{
    std::cout << "[Stage4A Suite A] CpuOrthoIdShader Local ROI Crop/Zoom & workspace.capture_snapshot..." << std::endl;
    Workspace::CadWorkspaceDocument ws;
    Model::PartDocument& doc = ws.partDocument();

    // Large 220x220x8 mm plate with a tiny M5 hole + 0.8 mm chamfer near corner (95, 95)
    auto* sk = doc.addSketch(Geometry::Plane::XY());
    auto* p0 = sk->addPoint(-110.0, -110.0);
    auto* p1 = sk->addPoint(110.0, -110.0);
    auto* p2 = sk->addPoint(110.0, 110.0);
    auto* p3 = sk->addPoint(-110.0, 110.0);
    sk->addLine(p0, p1);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p0);
    sk->solve();

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setName(QStringLiteral("LargeBasePlate"));
    ext->setSketch(sk);
    ext->setDepth(8.0);
    doc.addFeature(std::move(ext));
    doc.recompute();

    const auto topo0 = Workspace::BRepTopologyExtractor::extract(ws);
    assert(!topo0.entities.empty());

    // Create M5 Simple through-hole at (95, 95, 8) via canonical CadTransaction
    {
        Model::CadTransaction hwTx;
        hwTx.intentSummary = QStringLiteral("Create Corner M5 Hole");
        Model::CreateFeatureOp op;
        op.typeId = QStringLiteral("solid.hole_wizard");
        op.name = QStringLiteral("CornerM5Hole");
        op.params.set(QStringLiteral("targetBodyId"), Model::ParamValue::fromTopoHandle(QStringLiteral("B1")));
        op.params.setEnum(QStringLiteral("boltSize"), QStringLiteral("M5"), 0);
        op.params.setEnum(QStringLiteral("holeType"), QStringLiteral("Simple"), 0);
        op.params.setBool(QStringLiteral("throughAll"), true);
        op.params.setLength(QStringLiteral("depthMm"), 12.0);
        op.params.setVec3List(QStringLiteral("entryPointsWorld"), {Eigen::Vector3d(95.0, 95.0, 8.0)});
        op.params.setVec3(QStringLiteral("holeAxis"), Eigen::Vector3d(0.0, 0.0, -1.0));
        hwTx.ops.push_back(std::move(op));
        assert(ws.executeTransaction(hwTx));
    }

    // Add 0.8 mm chamfer on top circular rim of M5 hole via "B1.E*" handle
    const auto topo1 = Workspace::BRepTopologyExtractor::extract(ws);
    QString rimEdgeHandle;
    for (const auto& e : topo1.entities.at(0).edges) {
        if (e.isClosed && std::abs(e.centroidMm.x() - 95.0) < 2.0 && e.centroidMm.z() > 7.5) {
            rimEdgeHandle = e.id;
            break;
        }
    }
    assert(!rimEdgeHandle.isEmpty());

    {
        Model::CadTransaction chTx;
        chTx.intentSummary = QStringLiteral("Chamfer M5 Rim");
        Model::CreateFeatureOp op;
        op.typeId = QStringLiteral("solid.chamfer");
        op.name = QStringLiteral("TinyRimChamfer");
        op.params.setLength(QStringLiteral("distanceMm"), 0.8);
        op.params.set(QStringLiteral("edgeRefs"), Model::ParamValue::fromTopoHandleList({rimEdgeHandle}));
        chTx.ops.push_back(std::move(op));
        assert(ws.executeTransaction(chTx));
    }

    const auto topoFinal = Workspace::BRepTopologyExtractor::extract(ws);
    QString chamferFaceHandle;
    for (const auto& f : topoFinal.entities.at(0).faces) {
        if (f.surfType == QLatin1String("Cone") && std::abs(f.centroidMm.x() - 95.0) < 5.0) {
            chamferFaceHandle = f.id;
            break;
        }
    }
    assert(!chamferFaceHandle.isEmpty());

    // 1) Full-view render: roiActive == false, tiny 0.8 mm chamfer cone is < 16 px in 512x512 tile
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const auto fullRep = Workspace::CpuOrthoIdShader::renderQuadSheet(
        ws, tmpDir.filePath(QStringLiteral("full_ortho.png")), {}, &topoFinal);
    assert(fullRep.success && !fullRep.roiActive);

    // 2) Focus-handle ROI Zoom: chamfer face & hole rim MUST receive unoccluded Set-of-Mark labels!
    Workspace::OrthoRenderOptions roiOpts;
    roiOpts.focusHandles = {chamferFaceHandle};
    roiOpts.roiPaddingRatio = 0.25;
    const auto roiRep = Workspace::CpuOrthoIdShader::renderQuadSheet(
        ws, tmpDir.filePath(QStringLiteral("roi_focus_ortho.png")), roiOpts, &topoFinal);
    assert(roiRep.success && roiRep.roiActive);

    int w = 0, h = 0, nonBg = 0;
    assert(roiRep.verifyDecodedPng(&w, &h, &nonBg));
    assert(w == 1024 && h == 1024 && nonBg > 10000);

    bool foundChamferSom = false;
    for (const auto& lbl : roiRep.placedLabels) {
        if (lbl.handle == chamferFaceHandle) foundChamferSom = true;
        // Strict invariant: NEVER place label on a face occluded in that view
        assert(!roiRep.occludedFacesByView.at(lbl.viewId).contains(lbl.handle));
    }
    assert(foundChamferSom);

    // Verify 0 bounding-box overlaps per tile
    for (std::size_t i = 0; i < roiRep.placedLabels.size(); ++i) {
        for (std::size_t j = i + 1; j < roiRep.placedLabels.size(); ++j) {
            const auto& a = roiRep.placedLabels[i];
            const auto& b = roiRep.placedLabels[j];
            if (a.viewId != b.viewId) continue;
            const bool disj = (a.rectX + a.rectW <= b.rectX) || (b.rectX + b.rectW <= a.rectX) ||
                              (a.rectY + a.rectH <= b.rectY) || (b.rectY + b.rectH <= a.rectY);
            assert(disj);
        }
    }

    // 3) Verify workspace.capture_snapshot RPC exposes roiBoxMm & focusHandles
    Workspace::SandboxRpcServer rpc;
    rpc.workspace().deserializeFromJson(ws.serializeToJson());
    const QJsonObject snapResp = rpc.handleJsonRpcRequest(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), 1},
        {QStringLiteral("method"), QStringLiteral("workspace.capture_snapshot")},
        {QStringLiteral("params"), QJsonObject{
            {QStringLiteral("detailLevel"), QStringLiteral("Standard")},
            {QStringLiteral("orthoQuadSheetPngPath"), tmpDir.filePath(QStringLiteral("rpc_roi.png"))},
            {QStringLiteral("focusHandles"), QJsonArray{chamferFaceHandle}},
            {QStringLiteral("roiBoxMm"), QJsonObject{
                {QStringLiteral("min"), QJsonArray{86.0, 86.0, -1.0}},
                {QStringLiteral("max"), QJsonArray{104.0, 104.0, 9.0}}
            }}
        }}
    });
    const QJsonObject vis = snapResp.value(QStringLiteral("result")).toObject()
                                    .value(QStringLiteral("visualSensors")).toObject();
    assert(vis.value(QStringLiteral("roiActive")).toBool() == true);
    assert(vis.value(QStringLiteral("placedSomHandles")).toArray().contains(chamferFaceHandle));
}

void testSuiteB_RealPg1SharedMemoryMultiWorkerStress()
{
    std::cout << "[Stage4A Suite B] Real PG1_aligned.stl (366 MB / 7.33M tris) 6-Worker Zero-Copy SharedMemory Stress..." << std::endl;
    const QString repoRoot = findRepoRoot();
    const QString pg1Path = QDir(repoRoot).filePath(QStringLiteral("PG1_aligned.stl"));
    assert(QFileInfo::exists(pg1Path));
    assert(QFileInfo(pg1Path).size() == 366432134LL);

    std::string loadErr;
    auto rawMesh = Scan::ImmutableRawMesh::loadFromFile(pg1Path.toStdString(), &loadErr);
    assert(rawMesh && rawMesh->triangleCount() == 7328641ULL);

    auto bvh = Scan::ScanBvh::build(rawMesh);
    assert(bvh && !bvh->empty() && bvh->triangleCount() == 7328641ULL);

    const std::string shmName = "TubeCAD_PG1_Stress_" + QUuid::createUuid().toString(QUuid::Id128).toStdString();
    std::string pubErr;
    auto publisher = Scan::ScanSharedMemoryPublisher::publish(shmName, *rawMesh, *bvh, &pubErr);
    assert(publisher != nullptr && pubErr.empty());

    // In-process zero-copy verification
    auto clientView = Scan::ScanSharedMemoryClient::attachReadOnly(shmName);
    assert(clientView.valid && clientView.attachTimeMs < 5.0);
    assert(clientView.mesh->isSharedMemoryMapped());
    assert(!clientView.mesh->hasMaterializedVectorCopy());
    assert(clientView.mesh->contentDigest64() == rawMesh->contentDigest64());

    // Spawn 6 concurrent tubecad_worker --mode=sandbox-rpc processes (4..8 worker requirement)
    constexpr int kWorkerCount = 6;
    const QString workerExe = findWorkerExe();
    std::vector<std::unique_ptr<QProcess>> workers;
    std::vector<std::unique_ptr<QByteArray>> buffers;
    workers.reserve(kWorkerCount);
    buffers.reserve(kWorkerCount);

    for (int i = 0; i < kWorkerCount; ++i) {
        auto proc = std::make_unique<QProcess>();
        auto buf = std::make_unique<QByteArray>();
        proc->setProperty("_mcpBuf", QVariant::fromValue(reinterpret_cast<quintptr>(buf.get())));
        proc->start(workerExe, {QStringLiteral("--mode=sandbox-rpc")});
        assert(proc->waitForStarted(10000));
        workers.push_back(std::move(proc));
        buffers.push_back(std::move(buf));
    }

    // Attach all 6 workers concurrently to 366 MB PG1_aligned.stl shared memory
    for (int i = 0; i < kWorkerCount; ++i) {
        workers[i]->write(packMcpFrame(QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), 10 + i},
            {QStringLiteral("method"), QStringLiteral("scan.attach_shared_memory")},
            {QStringLiteral("params"), QJsonObject{
                {QStringLiteral("sharedMemoryName"), QString::fromStdString(shmName)}
            }}
        }));
    }
    for (int i = 0; i < kWorkerCount; ++i) {
        const QJsonObject resp = readMcpResponse(*workers[i]);
        const QJsonObject res = resp.value(QStringLiteral("result")).toObject();
        assert(res.value(QStringLiteral("attached")).toBool() == true);
        assert(res.value(QStringLiteral("triangleCount")).toInteger() == 7328641LL);
        const double attachMs = res.value(QStringLiteral("attachTimeMs")).toDouble(999.0);
        std::cout << "  Worker #" << i << " attachTimeMs=" << attachMs << " ms" << std::endl;
        assert(attachMs < 5.0);
    }

    // Fire concurrent live_section analytic queries across all 6 workers simultaneously
    const auto& b = rawMesh->bounds();
    const double cx = 0.5 * (b.min[0] + b.max[0]);
    const double cy = 0.5 * (b.min[1] + b.max[1]);
    const double cz = 0.5 * (b.min[2] + b.max[2]);
    for (int i = 0; i < kWorkerCount; ++i) {
        workers[i]->write(packMcpFrame(QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("id"), 100 + i},
            {QStringLiteral("method"), QStringLiteral("scan.query_analytic")},
            {QStringLiteral("params"), QJsonObject{
                {QStringLiteral("query"), QStringLiteral("live_section")},
                {QStringLiteral("seedPointWorld"), QJsonArray{cx, cy, cz}},
                {QStringLiteral("directionWorld"), QJsonArray{0.0, 0.0, 1.0}},
                {QStringLiteral("rdpTolMm"), 0.25}
            }}
        }));
    }
    int baselinePolylines = -1;
    for (int i = 0; i < kWorkerCount; ++i) {
        const QJsonObject resp = readMcpResponse(*workers[i], 30000);
        const QJsonObject res = resp.value(QStringLiteral("result")).toObject();
        assert(res.value(QStringLiteral("valid")).toBool() == true);
        const int polyCnt = res.value(QStringLiteral("polylines2D")).toArray().size();
        assert(polyCnt > 0);
        if (baselinePolylines < 0) baselinePolylines = polyCnt;
        else assert(polyCnt == baselinePolylines);
    }
    assert(!clientView.mesh->hasMaterializedVectorCopy());

    // Kill 3 workers abruptly (simulating crash) + shutdown 3 gracefully, then verify OS handle reclamation
    for (int i = 0; i < kWorkerCount; ++i) {
        if (i % 2 == 0) {
            workers[i]->kill();
            assert(workers[i]->waitForFinished(10000));
        } else {
            workers[i]->write(packMcpFrame(QJsonObject{
                {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                {QStringLiteral("id"), 900 + i},
                {QStringLiteral("method"), QStringLiteral("sandbox.shutdown")},
                {QStringLiteral("params"), QJsonObject{}}
            }));
            assert(workers[i]->waitForFinished(10000));
        }
    }
    clientView = Scan::ScanSharedAttachResult{};
    publisher.reset();

    // Kernel section MUST be 100% reclaimed now!
    const auto afterDrop = Scan::ScanSharedMemoryClient::attachReadOnly(shmName);
    assert(!afterDrop.valid);
}

void testSuiteC_UnifiedTransactionAndTubeScriptSecurity()
{
    std::cout << "[Stage4A Suite C] Unified CadTransaction (Sketch/Datum/Tube) & TubeScript AST Security..." << std::endl;
    const QString pyExe = findPython3Exe();
    assert(!pyExe.isEmpty());
    const QString repoRoot = findRepoRoot();
    const QString sidecarCli = QDir(repoRoot).filePath(QStringLiteral("tools/tubecad-ai-sidecar/sidecar_cli.py"));
    assert(QFileInfo::exists(sidecarCli));

    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());

    // 1) Positive TubeScript: Sketch 2D + Solid Extrude/Fillet + BentTube + CutWeld + Laser ID Notch + Gusset
    const QString goodScriptPath = tmpDir.filePath(QStringLiteral("good_macro.tubescript.py"));
    {
        QFile f(goodScriptPath);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text));
        f.write(
            "pl = ws.datum_plane(name='FlangePlane', origin=(0.0, 0.0, -120.0), normal=(0.0, 0.0, 1.0))\n"
            "with ws.sketch(support='FlangePlane') as sk:\n"
            "    sk.center_rect((0.0, 0.0), w='120 mm', h='80 mm', fillet_r=8.0)\n"
            "    for sx in (-1, 1):\n"
            "        sk.circle((sx * 40.0, 0.0), dia=10.5)\n"
            "plate = ws.extrude(sk, depth='6 mm')\n"
            "t1 = ws.bent_tube(pi_points=[(-300.0, 0.0, 0.0), (0.0, 0.0, 0.0), (0.0, 300.0, 0.0)],\n"
            "                  od=48.3, wall=3.0, clr=110.0, min_clamp=70.0, role='MainHoop', name='Hoop1')\n"
            "t2 = ws.cut_weld_tube(start=(-150.0, 0.0, 0.0), end=(-150.0, 220.0, 0.0),\n"
            "                      od=38.0, wall=2.5, role='CrossBar', name='Brace1')\n"
            "ws.notch(branch=t2, header=t1, mode='InnerDiameter', weld_gap=0.5)\n"
        );
    }

    const QString compiledJsonPath = tmpDir.filePath(QStringLiteral("compiled_tx.json"));
    {
        QProcess p;
        p.start(pyExe, {sidecarCli, QStringLiteral("--mode"), QStringLiteral("compile-tubescript"),
                        QStringLiteral("--input"), goodScriptPath,
                        QStringLiteral("--output"), compiledJsonPath});
        assert(p.waitForFinished(15000) && p.exitCode() == 0);
    }
    QFile cf(compiledJsonPath);
    assert(cf.open(QIODevice::ReadOnly));
    Model::CadTransaction tx;
    QString parseErr;
    assert(Model::CadTransaction::fromJson(QJsonDocument::fromJson(cf.readAll()).object(), tx, &parseErr));

    Workspace::CadWorkspaceDocument ws;
    const QString hash0 = ws.computeWorkspaceStateHash();
    Model::ExecutedCadTransaction exec;
    QString execErr;
    assert(ws.executeTransaction(tx, &exec, &execErr));
    assert(ws.partDocument().bodyRegistry().activeCount() == 1);
    assert(ws.tubeAssembly().members().size() == 2);
    assert(ws.tubeAssembly().member(2)->hasNotch);

    const auto vrep = Workspace::VerifierLoop::evaluateWorkspace(ws);
    assert(vrep.pha1Passed && vrep.dfmAllClear && vrep.rewardTotal >= 9.0);

    // Undo & Redo full transaction cleanly (0 ghost sketches/solids/tubes)
    assert(ws.undoExecutedTransaction(exec, &execErr));
    assert(ws.partDocument().bodyRegistry().activeCount() == 0);
    assert(ws.tubeAssembly().members().empty());
    assert(ws.computeWorkspaceStateHash() == hash0);

    assert(ws.redoExecutedTransaction(exec, &execErr));
    assert(ws.partDocument().bodyRegistry().activeCount() == 1);
    assert(ws.tubeAssembly().members().size() == 2);

    // 2) Negative AST Security Vectors: ALL must be deterministically blocked without executing!
    const QStringList badScripts = {
        QStringLiteral("import os\nos.system('echo PWNED')\n"),
        QStringLiteral("x = __import__('os')\n"),
        QStringLiteral("x = ().__class__.__bases__\n"),
        QStringLiteral("x = eval('1 + 1')\n"),
        QStringLiteral("for i in range(100000):\n    y = i\n")
    };
    for (int i = 0; i < badScripts.size(); ++i) {
        const QString badPath = tmpDir.filePath(QStringLiteral("bad_%1.py").arg(i));
        QFile bf(badPath);
        assert(bf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text));
        bf.write(badScripts[i].toUtf8());
        bf.close();

        QProcess p;
        p.start(pyExe, {sidecarCli, QStringLiteral("--mode"), QStringLiteral("compile-tubescript"),
                        QStringLiteral("--input"), badPath});
        assert(p.waitForFinished(10000));
        assert(p.exitCode() != 0);
    }
}

void testSuiteD_SidecarClosedLoopAnd40CaseEvalSuite()
{
    std::cout << "[Stage4A Suite D] Sidecar 2-Phase Self-Repair, Best-of-N & 40-Case AI-CAD Eval Suite (L1..L4)..." << std::endl;
    const QString pyExe = findPython3Exe();
    assert(!pyExe.isEmpty());
    const QString workerExe = findWorkerExe();
    const QString repoRoot = findRepoRoot();
    const QString sidecarCli = QDir(repoRoot).filePath(QStringLiteral("tools/tubecad-ai-sidecar/sidecar_cli.py"));
    const QString evalRunner = QDir(repoRoot).filePath(QStringLiteral("tools/ai-eval/run_benchmark.py"));
    assert(QFileInfo::exists(sidecarCli));
    assert(QFileInfo::exists(evalRunner));

    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());

    // 1) Verify 2-Phase Self-Repair (Phase 1 DFM violation -> repaired in <= 3 loops + Phase 2 CADCodeVerify VQA + Best-of-N)
    const QString repairOut = tmpDir.filePath(QStringLiteral("self_repair_report.json"));
    {
        QProcess p;
        p.start(pyExe, {sidecarCli,
                        QStringLiteral("--mode"), QStringLiteral("self-repair-test"),
                        QStringLiteral("--worker"), workerExe,
                        QStringLiteral("--output"), repairOut});
        assert(p.waitForFinished(60000) && p.exitCode() == 0);
    }
    {
        QFile rf(repairOut);
        assert(rf.open(QIODevice::ReadOnly));
        const QJsonObject rep = QJsonDocument::fromJson(rf.readAll()).object();
        assert(rep.value(QStringLiteral("initialFailedAsExpected")).toBool() == true);
        assert(rep.value(QStringLiteral("finalPassed")).toBool() == true);
        assert(rep.value(QStringLiteral("iterationsUsed")).toInt() >= 2);
        assert(rep.value(QStringLiteral("iterationsUsed")).toInt() <= 3);
        assert(rep.value(QStringLiteral("vqaPassed")).toBool() == true);
        assert(rep.value(QStringLiteral("bestRewardTotal")).toDouble() >= 9.0);
    }

    // 2) Run full 40-Case AI-CAD Eval Suite (L1..L4: 10 each) + Track B1 Trace Replay + Isolated Ledger Check
    const QString ledgerPath = tmpDir.filePath(QStringLiteral("test_eval_ledger.jsonl"));
    const QString summaryPath = tmpDir.filePath(QStringLiteral("eval_40_summary.json"));
    {
        QProcess p;
        p.setProcessChannelMode(QProcess::ForwardedChannels);
        p.start(pyExe, {evalRunner,
                        QStringLiteral("--model"), QStringLiteral("mock-deterministic"),
                        QStringLiteral("--worker"), workerExe,
                        QStringLiteral("--ledger"), ledgerPath,
                        QStringLiteral("--output"), summaryPath,
                        QStringLiteral("--verify-replay")});
        const bool finished = p.waitForFinished(600000);
        assert(finished && p.exitCode() == 0);
    }

    QFile sf(summaryPath);
    assert(sf.open(QIODevice::ReadOnly));
    const QJsonObject evalObj = QJsonDocument::fromJson(sf.readAll()).object();
    assert(evalObj.value(QStringLiteral("totalTasks")).toInt() == 40);
    assert(evalObj.value(QStringLiteral("passedTasks")).toInt() == 40);

    const QJsonObject byTier = evalObj.value(QStringLiteral("tiers")).toObject();
    for (const char* tier : {"L1", "L2", "L3", "L4"}) {
        const QJsonObject tObj = byTier.value(QLatin1String(tier)).toObject();
        assert(tObj.value(QStringLiteral("total")).toInt() == 10);
        assert(tObj.value(QStringLiteral("passed")).toInt() == 10);
    }

    const QJsonObject metrics = evalObj.value(QStringLiteral("metrics")).toObject();
    assert(metrics.contains(QStringLiteral("syntax_and_schema_pass_at_1_pct")));
    assert(metrics.value(QStringLiteral("closed_loop_pass_at_3_pct")).toDouble() == 100.0);
    assert(metrics.value(QStringLiteral("shop_floor_dfm_pass_rate_pct")).toDouble() == 100.0);
    assert(metrics.value(QStringLiteral("brep_topological_health")).toObject()
                  .value(QStringLiteral("dang_el_zero_pct")).toDouble() == 100.0);
    assert(metrics.value(QStringLiteral("geometric_fidelity")).toObject()
                  .value(QStringLiteral("mean_volumetric_iou")).toDouble() >= 0.98);
    assert(metrics.value(QStringLiteral("interactive_efficiency")).toObject()
                  .value(QStringLiteral("median_latency_s")).toDouble() > 0.0);
    assert(evalObj.value(QStringLiteral("trackB1ReplayPassed")).toInt() == 40);
    assert(QFileInfo::exists(ledgerPath) && QFileInfo(ledgerPath).size() > 50);
}

void testSuiteE_ReviewerAstLiveHttpProvidersAndEvalIntegrity()
{
    std::cout << "[Stage4A Suite E] AST Hardening, Loopback HTTP OpenAI/Ollama + Gemini Multimodal & Eval Anti-Cheat..." << std::endl;
    const QString pyExe = findPython3Exe();
    assert(!pyExe.isEmpty());
    const QString workerExe = findWorkerExe();
    const QString repoRoot = findRepoRoot();

    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString scriptPath = tmpDir.filePath(QStringLiteral("suite_e_verify.py"));
    {
        QFile f(scriptPath);
        assert(f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text));
        f.write(R"PY(
import http.server
import json
import os
import sys
import threading

repo_root = sys.argv[1]
worker_exe = sys.argv[2]
sys.path.insert(0, os.path.join(repo_root, "tools", "tubecad-ai-sidecar"))
sys.path.insert(0, os.path.join(repo_root, "tools", "ai-eval"))

from tubecad_sidecar import (
    BaseCadAiProvider,
    CandidateProposal,
    McpWorkerPool,
    SidecarOrchestrator,
    TubeScriptCompileError,
    TubeScriptSecurityError,
    VisualQaResult,
    compile_tubescript,
    create_provider,
)
from tasks_l1_l2 import get_l1_tasks, get_l2_tasks
from tasks_l3_l4 import get_l3_tasks, get_l4_tasks
from run_benchmark import _compute_bbox_and_vol_iou

# 1) AST AugAssign (*=, /=), Pow/Seq DoS blocks, and runtime TypeError -> TubeScriptCompileError
tx_mul = compile_tubescript(
    "d = 10.0\nd *= 3.0\nd /= 1.5\nwith ws.sketch() as sk:\n    sk.circle((0, 0), dia=d)\nws.extrude(sk, depth=5.0)\n"
)
assert abs(tx_mul["ops"][0]["initialSnapshot"]["circles"][0]["r"] - 10.0) < 1e-6

for sec_bad in ("x = 10 ** 5000\n", "s = 'A' * 5000\n"):
    try:
        compile_tubescript(sec_bad)
        raise AssertionError("Expected TubeScriptSecurityError")
    except TubeScriptSecurityError:
        pass

try:
    compile_tubescript("ws.extrude()\n")
    raise AssertionError("Expected TubeScriptCompileError on missing sketch argument")
except TubeScriptCompileError:
    pass

# 2) 3-Round Exhaustion Recovery (missing-arg TypeError must NOT crash SidecarOrchestrator!)
class BrokenSyntaxProvider(BaseCadAiProvider):
    model_id = "broken-3-rounds"
    def __init__(self):
        self.calls = 0
    def generate_candidates(self, task_spec, snapshot, n_candidates=1, repair_feedback=None):
        self.calls += 1
        return [CandidateProposal("tubescript", "ws.extrude()\n", "missing sketch arg", 10, 5)]
    def visual_qa_verify(self, task_spec, snapshot, ortho_png_path, hlr_svg_path, verify_report):
        return VisualQaResult(passed=True)

pool = McpWorkerPool(worker_exe, pool_size=2)
try:
    brk = BrokenSyntaxProvider()
    orch_brk = SidecarOrchestrator(provider=brk, worker_pool=pool, max_repair_rounds=3)
    res_brk = orch_brk.run_closed_loop({"title": "3-Round Exhaustion", "prompt": "Test"}, n_candidates=1)
    assert res_brk["passed"] is False
    assert res_brk["iterationsUsed"] == 3
    assert brk.calls == 3

    # 3) Real Loopback HTTP Server verifying BOTH OpenAiCompatibleProvider (Ollama/OpenAI) AND GeminiProvider!
    recorded = {"openai_reqs": [], "gemini_paths": [], "gemini_reqs": []}

    class MockLlmHandler(http.server.BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            pass
        def do_POST(self):
            ln = int(self.headers.get("Content-Length", "0"))
            body = json.loads(self.rfile.read(ln).decode("utf-8"))
            if self.path.endswith("/chat/completions"):
                recorded["openai_reqs"].append(body)
                msgs = body["messages"]
                last_content = msgs[-1]["content"]
                if isinstance(last_content, list):
                    # Multimodal VQA call: verify base64 PNG image_url is attached!
                    has_img = any(
                        c.get("type") == "image_url" and c.get("image_url", {}).get("url", "").startswith("data:image/png;base64,")
                        for c in last_content
                    )
                    assert has_img, "Missing base64 Ortho PNG in OpenAI/Ollama VQA payload"
                    reply = '{"passed": true, "questions": [{"id": "Q1", "answer": "Yes"}], "feedback": "OK"}'
                else:
                    # Round 1 emits bogus B99.E99 handle -> Round 2 sees VerifierLoop error & emits valid code!
                    if "Previous attempt failed" not in last_content:
                        reply = "```python\nws.fillet(edges=['B99.E99'], radius=2.0)\n```"
                    else:
                        reply = (
                            "```python\n"
                            "with ws.sketch(support='XY') as sk:\n"
                            "    sk.center_rect((0.0, 0.0), w=60.0, h=40.0)\n"
                            "ws.extrude(sk, depth=8.0, name='HttpVerifiedPlate')\n"
                            "```"
                        )
                resp = {"choices": [{"message": {"content": reply}}], "usage": {"prompt_tokens": 50, "completion_tokens": 30}}
                raw = json.dumps(resp).encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(raw)))
                self.end_headers()
                self.wfile.write(raw)
                return

            if ":generateContent" in self.path:
                recorded["gemini_paths"].append(self.path)
                recorded["gemini_reqs"].append(body)
                parts = body["contents"][0]["parts"]
                has_inline_png = any("inline_data" in p and p["inline_data"]["mime_type"] == "image/png" for p in parts)
                if has_inline_png:
                    txt = "YES\nAll 4 orthographic views match."
                else:
                    txt = (
                        "```python\n"
                        "with ws.sketch(support='XY') as sk:\n"
                        "    sk.center_rect((0.0, 0.0), w=50.0, h=50.0)\n"
                        "ws.extrude(sk, depth=10.0, name='GeminiPlate')\n"
                        "```"
                    )
                resp = {"candidates": [{"content": {"parts": [{"text": txt}]}}], "usageMetadata": {"totalTokenCount": 77}}
                raw = json.dumps(resp).encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(raw)))
                self.end_headers()
                self.wfile.write(raw)
                return

            self.send_response(404)
            self.end_headers()

    httpd = http.server.HTTPServer(("127.0.0.1", 0), MockLlmHandler)
    port = httpd.server_address[1]
    srv_thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    srv_thread.start()
    try:
        os.environ["TUBECAD_LLM_BASE_URL"] = f"http://127.0.0.1:{port}/v1"
        os.environ["TUBECAD_LLM_API_KEY"] = "test-local-token"
        for w in pool.workers:
            w.rpc_call("workspace.load", {})
        oa_prov = create_provider("ollama:qwen2.5-coder:14b")
        assert oa_prov.model_id == "qwen2.5-coder:14b"
        oa_orch = SidecarOrchestrator(provider=oa_prov, worker_pool=pool, max_repair_rounds=3)
        oa_res = oa_orch.run_closed_loop({"title": "HTTP Ollama Repair", "prompt": "Build 60x40x8 plate"}, n_candidates=1)
        assert oa_res["passed"] is True
        assert oa_res["iterationsUsed"] == 2
        assert oa_res["vqaPassed"] is True
        assert len(recorded["openai_reqs"]) == 3  # Round 1 gen + Round 2 repair gen + Phase 2 multimodal VQA!

        os.environ["GEMINI_API_BASE_URL"] = f"http://127.0.0.1:{port}"
        os.environ["GEMINI_API_KEY"] = "test-gemini-token"
        for w in pool.workers:
            w.rpc_call("workspace.load", {})
        gem_prov = create_provider("gemini:gemini-2.5-pro")
        assert gem_prov.model_id == "gemini-2.5-pro", f"Got unstripped model_id: {gem_prov.model_id}"
        gem_orch = SidecarOrchestrator(provider=gem_prov, worker_pool=pool, max_repair_rounds=3)
        gem_res = gem_orch.run_closed_loop({"title": "HTTP Gemini Verify", "prompt": "Build 50x50x10 plate"}, n_candidates=1)
        assert gem_res["passed"] is True
        assert any(p.startswith("/v1beta/models/gemini-2.5-pro:generateContent") for p in recorded["gemini_paths"])
    finally:
        httpd.shutdown()

    # 4) Eval Suite Golden Reference & Tier-L3 Non-Bypass Verification
    all_40 = get_l1_tasks() + get_l2_tasks("dummy.stl") + get_l3_tasks() + get_l4_tasks("dummy.stl")
    assert len(all_40) == 40
    for t in all_40:
        assert "expected_volume_mm3" in t and float(t["expected_volume_mm3"]) > 10.0, f"Missing golden vol on {t['id']}"
        assert "expected_bbox_mm" in t and "min" in t["expected_bbox_mm"], f"Missing golden bbox on {t['id']}"

    class ShiftedTinyCubeProvider(BaseCadAiProvider):
        model_id = "shifted-tiny-cube"
        def __init__(self):
            self.calls = 0
        def generate_candidates(self, task_spec, snapshot, n_candidates=1, repair_feedback=None):
            self.calls += 1
            code = (
                "with ws.sketch(support='XY') as sk:\n"
                "    sk.center_rect((300.0, 300.0), w=10.0, h=10.0)\n"
                "ws.extrude(sk, depth=2.0, name='WrongCube')\n"
            )
            return [CandidateProposal("tubescript", code, "wrong cube", 10, 10)]
        def visual_qa_verify(self, task_spec, snapshot, ortho_png_path, hlr_svg_path, verify_report):
            return VisualQaResult(passed=True)

    wrong_prov = ShiftedTinyCubeProvider()
    wrong_orch = SidecarOrchestrator(provider=wrong_prov, worker_pool=pool, max_repair_rounds=2)

    # Run on L1_01 -> IoU MUST be 0.0 (shifted far outside golden AABB!), NOT 1.0!
    for w in pool.workers:
        w.rpc_call("workspace.load", {})
    l1_task = dict(get_l1_tasks()[0])
    l1_task["commit_to_worker"] = True
    w_res1 = wrong_orch.run_closed_loop(l1_task, n_candidates=1)
    w_snap1 = pool.primary.rpc_call("workspace.capture_snapshot", {"detailLevel": "Compact"})
    iou1, dev1 = _compute_bbox_and_vol_iou(w_snap1, w_res1["verifyReport"], l1_task["expected_volume_mm3"], l1_task["expected_bbox_mm"])
    assert iou1 == 0.0 and dev1 > 200.0, f"Expected 0.0 IoU on shifted wrong cube, got iou={iou1}, dev={dev1}"

    # Run on L3_02 (2-step L3 task) -> provider.generate_candidates MUST actually be called!
    calls_before_l3 = wrong_prov.calls
    for w in pool.workers:
        w.rpc_call("workspace.load", {})
    l3_task = dict(get_l3_tasks()[1])
    wrong_orch.run_closed_loop(l3_task, n_candidates=1)
    assert wrong_prov.calls >= calls_before_l3 + 2, "Tier L3 bypassed provider.generate_candidates!"

finally:
    pool.close()

print("SUITE_E_OK")
)PY");
    }

    QProcess p;
    p.setProcessChannelMode(QProcess::ForwardedChannels);
    p.start(pyExe, {scriptPath, repoRoot, workerExe});
    assert(p.waitForFinished(60000) && p.exitCode() == 0);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testSuiteA_RoiCropZoomShaderAndSnapshot();
    testSuiteB_RealPg1SharedMemoryMultiWorkerStress();
    testSuiteC_UnifiedTransactionAndTubeScriptSecurity();
    testSuiteD_SidecarClosedLoopAnd40CaseEvalSuite();
    testSuiteE_ReviewerAstLiveHttpProvidersAndEvalIntegrity();
    std::cout << "[Stage4SidecarAndEvalTest] ALL SUITES A..E PASSED!" << std::endl;
    return 0;
}
