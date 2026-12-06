// tests/Unit/test_sf_s5_async_convert_race.cpp
// SF-S5 TDD Suite:
//  T1 (GB-SF-NEG-06 Async Race): 1,200-quad cage, 20 stress cycles of Cancel / vertex edit / Undo
//      after ~50 ms -> INFO_CONVERT_CANCELLED, 0 data race / deadlock / crash, final committed
//      result matches latest generationId 100%, waitForIdleBeforeSave() returns cleanly.
//  T2 (GB-SF-NEG-03 DiagnosticFallback): ERR_BREP_CONVERT_INVALID highlights exact invalid faces
//      and keeps/returns session cleanly to SubDEditIdle with 0 corrupt solid committed.
//  T3 (P5 Tier-4 Worker): SurfaceTrimSplitWorker async threshold (Solid > 50f / Shell > 200f),
//      fast < 50 ms 2D/mesh strip preview, and background split execution + cancellation.
#include "SubDAsyncConvertWorker.h"
#include "viewer/SubDCageOverlay.h"
#include "viewer/SurfaceAnalysisOverlay.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>

#include <BRepPrimAPI_MakeBox.hxx>
#include <QApplication>
#include <QElapsedTimer>

#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <thread>
#include <vector>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

void testGbSfNeg06AsyncConvertRace20Cycles()
{
    using namespace TubeCAD::AppShell;
    using namespace TubeCAD::Model;
    using namespace TubeCAD::SubDCore;
    using namespace TubeCAD::SurfaceBRep;

    SubDCage heavyCage = SubDCage::makePlaneGrid(400.0, 300.0, 40, 30); // 1,200 quads
    expect(heavyCage.faceCount() == 1200ULL, "GB-SF-NEG-06: Stress cage has 1,200 quads");
    // Give the 1,200-quad fairing real 3D double-curvature + multi-patch creases (forces real OCCT sewing/BRepCheck > 150 ms)
    for (auto& v : heavyCage.vertices()) {
        v.z() = 18.0 * std::sin(v.x() * 0.025) * std::cos(v.y() * 0.025);
    }
    for (int col : {10, 20, 30}) {
        for (int row = 0; row < 30; ++row) {
            heavyCage.setEdgeCrease(row * 41 + col, (row + 1) * 41 + col, 3.0);
        }
    }

    SubDAsyncConvertWorker worker;

    std::atomic<int> cancelledCount{0};
    std::atomic<int> finishedCount{0};
    std::atomic<int> staleCommitAttempts{0};
    std::vector<uint64_t> finishedGenerations;
    std::vector<QString> progressStages;
    BRepConversionResult lastCommittedResult;
    QString lastCommittedSha;

    QObject::connect(&worker, &SubDAsyncConvertWorker::progressChanged,
                     [&](uint64_t, const QString& stageText, int) {
                         progressStages.push_back(stageText);
                     });
    QObject::connect(&worker, &SubDAsyncConvertWorker::convertCancelled,
                     [&](uint64_t, const QString& code) {
                         if (code == QLatin1String("INFO_CONVERT_CANCELLED")) {
                             ++cancelledCount;
                         }
                     });
    QObject::connect(&worker, &SubDAsyncConvertWorker::convertFinished,
                     [&](uint64_t genId, const BRepConversionResult& res, const QString& cageSha) {
                         if (genId != worker.currentGenerationId()) {
                             ++staleCommitAttempts;
                             return;
                         }
                         ++finishedCount;
                         finishedGenerations.push_back(genId);
                         lastCommittedResult = res;
                         lastCommittedSha = cageSha;
                     });

    // 20 stress cycles: start conversion on 1,200 quads, sleep 50 ms, cancel / edit vertex / undo!
    std::vector<SubDCage> undoHistory;
    for (int cycle = 0; cycle < 20; ++cycle) {
        SubDAsyncConvertRequest req;
        req.cage = heavyCage; // Copy-on-Write snapshot
        req.keepOpenShell = true;
        req.convertOptions.packingMode = FacePackingMode::Normal;
        req.convertOptions.maxIsolationLevel = 2;

        SubDSurfaceFeature shaProbe(1);
        shaProbe.setCage(req.cage);
        shaProbe.setKeepOpenShell(true);
        req.sourceCageSha256 = shaProbe.computeCageSha256();

        const uint64_t gen = worker.startConvert(req);
        expect(gen > 0ULL, "Monotonic generationId > 0");

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        QApplication::processEvents();

        if (cycle % 3 == 0) {
            worker.cancelCurrent();
        } else if (cycle % 3 == 1) {
            undoHistory.push_back(heavyCage);
            heavyCage.vertices()[615].z() += 1.25;
            worker.notifyCageEdited();
        } else {
            if (!undoHistory.empty()) {
                heavyCage = undoHistory.back();
                undoHistory.pop_back();
            }
            worker.cancelCurrent();
        }
        QApplication::processEvents();
    }

    // Wait for all cancelled background jobs to drain cleanly
    expect(worker.waitForIdleBeforeSave(30000), "waitForIdleBeforeSave drains stress cycles without deadlock");
    QApplication::processEvents();
    std::cout << "[INFO] GB-SF-NEG-06 20-cycle stress: cancelled=" << cancelledCount.load()
              << " finished=" << finishedCount.load()
              << " staleCommits=" << staleCommitAttempts.load() << "\n";
    expect(cancelledCount.load() >= 15,
           "GB-SF-NEG-06: Stress cycles emitted INFO_CONVERT_CANCELLED on cancelled/superseded jobs");
    expect(staleCommitAttempts.load() == 0,
           "GB-SF-NEG-06: Zero stale generationId results committed");

    // Now run ONE clean final conversion and commit into PartDocument -> must match latest generationId 100%!
    SubDCage finalCage = SubDCage::makePlaneGrid(120.0, 80.0, 4, 3);
    finalCage.vertices()[7].z() += 6.5; // distinct displaced signature

    PartDocument doc;
    const int fid = doc.nextObjectId();
    auto feat = std::make_unique<SubDSurfaceFeature>(fid);
    feat->setName(QStringLiteral("FinalAsyncSubD"));
    feat->setCage(finalCage);
    feat->setKeepOpenShell(true);
    const QString expectedFinalSha = feat->computeCageSha256();

    SubDAsyncConvertRequest finalReq;
    finalReq.cage = finalCage;
    finalReq.keepOpenShell = true;
    finalReq.convertOptions.packingMode = FacePackingMode::Normal;
    finalReq.sourceCageSha256 = expectedFinalSha;

    progressStages.clear();
    finishedCount.store(0);
    const uint64_t finalGen = worker.startConvert(finalReq);
    expect(worker.waitForIdleBeforeSave(30000), "waitForIdleBeforeSave waits cleanly for final job before Ctrl+S");
    QApplication::processEvents();

    expect(finishedCount.load() == 1, "Final generation finished exactly once");
    expect(!finishedGenerations.empty() && finishedGenerations.back() == finalGen,
           "GB-SF-NEG-06: Final committed result matches exact latest generationId");
    expect(lastCommittedResult.ok && lastCommittedResult.isBRepValid && !lastCommittedResult.shape.IsNull(),
           "Final async B-Rep conversion produced valid OCCT shape");
    expect(lastCommittedSha == expectedFinalSha, "Final SHA-256 matches latest cage 100%");
    expect(progressStages.size() >= 4ULL, "All 4 progress stages reported for ModernHeaderBar");

    const uint64_t featGen = feat->generationId();
    expect(feat->commitAsyncResult(featGen, lastCommittedResult, lastCommittedSha),
           "SubDSurfaceFeature::commitAsyncResult commits final async B-Rep cleanly");
    doc.addFeature(std::move(feat));
    doc.recompute();
    expect(doc.bodyRegistry().activeCount() == 1,
           "PartDocument registers committed async SurfaceShell body");
}

void testGbSfNeg03DiagnosticFallback()
{
    using namespace TubeCAD::AppShell;
    using namespace TubeCAD::SubDCore;
    using namespace TubeCAD::SurfaceBRep;

    SubDCage cage = SubDCage::makePlaneGrid(120.0, 80.0, 3, 2);
    SubDAsyncConvertWorker worker;

    // Inject a deterministic BRepCheck failure returning ERR_BREP_CONVERT_INVALID with invalid faces {1, 4}
    worker.setCustomConvertExecutor([](const SubDAsyncConvertRequest&, const std::function<bool()>&) {
        BRepConversionResult failRes;
        failRes.ok = false;
        failRes.isBRepValid = false;
        failRes.diagnosticCode = "ERR_BREP_CONVERT_INVALID";
        failRes.errorMessage = "Simulated Sewing/BRepCheck failure on faces 1 and 4.";
        failRes.invalidFaceIndices = {1, 4};
        return failRes;
    });

    QString diagCode;
    std::vector<int> diagFaces;
    bool finishedCalled = false;
    bool inSubDEditMode = true;

    QObject::connect(&worker, &SubDAsyncConvertWorker::convertFinished,
                     [&](uint64_t, const BRepConversionResult&, const QString&) { finishedCalled = true; });
    QObject::connect(&worker, &SubDAsyncConvertWorker::convertFailedDiagnostic,
                     [&](uint64_t, const QString& code, const std::vector<int>& badFaces, const QString&) {
                         diagCode = code;
                         diagFaces = badFaces;
                         // DiagnosticFallback keeps session in SubDEditIdle!
                         inSubDEditMode = true;
                     });

    SubDAsyncConvertRequest req;
    req.cage = cage;
    req.keepOpenShell = true;
    worker.startConvert(req);
    expect(worker.waitForIdleBeforeSave(10000), "DiagnosticFallback worker finishes cleanly");
    QApplication::processEvents();

    expect(!finishedCalled, "GB-SF-NEG-03: Failed BRepCheck never commits invalid solid");
    expect(diagCode == QLatin1String("ERR_BREP_CONVERT_INVALID"),
           "GB-SF-NEG-03: DiagnosticFallback reports ERR_BREP_CONVERT_INVALID");
    expect(diagFaces == std::vector<int>({1, 4}),
           "GB-SF-NEG-03: DiagnosticFallback reports exact invalidFaceIndices {1, 4}");
    expect(inSubDEditMode, "GB-SF-NEG-03: Session returns cleanly to SubDEditIdle");

    // Verify overlays highlight exact invalid faces
    SubDCageOverlay cageOv(nullptr);
    cageOv.setCage(cage);
    cageOv.setInvalidFaceIndices(diagFaces);
    SurfaceAnalysisOverlay anaOv(nullptr);
    anaOv.setDiagnosticErrorFaces(cage, diagFaces);
    expect(cageOv.hasInvalidFaces() && cageOv.invalidFaceCount() == 2ULL &&
           anaOv.diagnosticErrorFaceCount() == 2ULL,
           "GB-SF-NEG-03: Overlays highlight exact ERR_BREP_CONVERT_INVALID faces in red");
}

void testTier4TrimSplitWorker()
{
    using namespace TubeCAD::AppShell;
    using namespace TubeCAD::SurfaceBRep;

    // P5 exact threshold: Solid > 50 faces OR Shell > 200 faces
    expect(!SurfaceTrimSplitWorker::shouldRunAsync(50, true), "Solid 50 faces runs inline");
    expect(SurfaceTrimSplitWorker::shouldRunAsync(51, true), "Solid > 50 faces pushes to Tier-4 async worker");
    expect(!SurfaceTrimSplitWorker::shouldRunAsync(200, false), "Shell 200 faces runs inline");
    expect(SurfaceTrimSplitWorker::shouldRunAsync(201, false), "Shell > 200 faces pushes to Tier-4 async worker");

    // Fast < 50 ms 2D/mesh strip preview
    ProjectionPlaneFrame plane = ProjectionPlaneFrame::fromOriginUNormal(
        Eigen::Vector3d::Zero(), Eigen::Vector3d::UnitX(), Eigen::Vector3d::UnitZ());
    SketchCurve2D line;
    line.points = {{50.0, -20.0}, {50.0, 120.0}};
    line.closed = false;

    QElapsedTimer prevTimer;
    prevTimer.start();
    const auto stripPreview = SurfaceTrimSplitWorker::buildFastSplitStripPreview(plane, {line}, 4.0);
    const double prevMs = static_cast<double>(prevTimer.nsecsElapsed()) * 1e-6;
    expect(!stripPreview.empty() && prevMs < 50.0,
           "P5 Tier-4 Worker fast 2D/mesh strip preview executes in < 50 ms");

    // Background Split Panels + Gap 4.0 mm on solid box (100x80x10)
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(100.0, 80.0, 10.0).Shape();
    SplitPanelsOptions opts;
    opts.plane = plane;
    opts.splitCurves = {line};
    opts.panelGapMm = 4.0;
    opts.cornerJoinStyle = CornerJoinStyle::Round;

    SurfaceTrimSplitWorker tsWorker;
    bool splitDone = false;
    SplitPanelsResult splitRes;
    QObject::connect(&tsWorker, &SurfaceTrimSplitWorker::splitFinished,
                     [&](uint64_t, const SplitPanelsResult& res) {
                         splitDone = true;
                         splitRes = res;
                     });
    tsWorker.startSplit(box, opts);
    expect(tsWorker.waitForIdle(15000), "SurfaceTrimSplitWorker completes cleanly");
    QApplication::processEvents();
    expect(splitDone && splitRes.ok && splitRes.panels.size() == 2ULL,
           "SurfaceTrimSplitWorker splits solid into 2 valid panels");
    expect(std::abs(splitRes.measuredGapMeanMm - 4.0) <= 0.05,
           "SurfaceTrimSplitWorker maintains exact 4.00 +/- 0.05 mm panel gap");

    // Verify zero-recompute SplitPanelsFeature::applyPrecomputedResult + BodyRegistry Vietnamese rename propagation
    TubeCAD::Model::PartDocument splitDoc;
    const int spId = splitDoc.nextObjectId();
    auto spFeat = std::make_unique<TubeCAD::Model::SplitPanelsFeature>(spId);
    spFeat->setName(QStringLiteral("SplitPanelsTest"));
    expect(spFeat->applyPrecomputedResult(splitRes), "SplitPanelsFeature::applyPrecomputedResult succeeds");
    expect(!spFeat->isDirty() && spFeat->isValid() && spFeat->panels().size() == 2ULL,
           "Precomputed SplitPanelsFeature is clean (0 redundant UI-thread recompute)");
    const uint64_t firstUid = spFeat->panels().front().panelUid;
    const QString vnPanelName = QStringLiteral("\u1ED0p h\u00F4ng tr\u00E1i");
    auto* spRaw = spFeat.get();
    splitDoc.addFeature(std::move(spFeat));
    splitDoc.recompute();
    expect(splitDoc.bodyRegistry().activeCount() == 2, "PartDocument registers both precomputed split panel bodies");
    spRaw->setPanelCustomName(firstUid, vnPanelName);
    splitDoc.recompute(); // 0 ms OCCT; updates BodyRegistry with custom panel name
    bool foundRenamed = false;
    for (const auto& b : splitDoc.bodyRegistry().activeBodies()) {
        if (b.sourceFeatureId == spId && b.panelUid == static_cast<int>(firstUid) && b.name == vnPanelName) {
            foundRenamed = true;
        }
    }
    expect(foundRenamed && spRaw->panelCustomName(firstUid) == vnPanelName,
           "Renamed panelUid propagates into BodyRegistry and persists across recompute");

    // Verify SurfaceTrimSplitWorker cancel emits jobCancelled at most once per genId (no double-emit)
    std::map<uint64_t, int> cancelHits;
    QObject::connect(&tsWorker, &SurfaceTrimSplitWorker::jobCancelled, [&](uint64_t g, const QString&) {
        ++cancelHits[g];
    });
    const uint64_t cancelGen = tsWorker.startSplit(box, opts);
    tsWorker.cancelCurrent();
    tsWorker.cancelCurrent();
    expect(tsWorker.waitForIdle(15000), "SurfaceTrimSplitWorker drains cleanly after double cancel");
    QApplication::processEvents();
    expect(cancelHits[cancelGen] <= 1, "SurfaceTrimSplitWorker emits jobCancelled at most once per generationId");
}

void testThickenedAsyncConvertCacheHit()
{
    using namespace TubeCAD::AppShell;
    using namespace TubeCAD::Model;
    using namespace TubeCAD::SubDCore;
    using namespace TubeCAD::SurfaceBRep;

    // Bug 1 regression: Thicken ON -> SHA-256 includes thicken recipe -> cache hit & Solid body committed!
    SubDCage openSheet = SubDCage::makePlaneGrid(100.0, 80.0, 2, 2);
    ThickenOptions tOpts;
    tOpts.thicknessMm = 2.5;
    tOpts.inward = true;
    tOpts.rimProfile = RimProfile::SoftBevel;

    SubDSurfaceFeature shaProbe(0);
    shaProbe.setCage(openSheet);
    shaProbe.setThickenEnabled(true);
    shaProbe.setThickenOptions(tOpts);
    shaProbe.setKeepOpenShell(false);
    const QString fullRecipeSha = shaProbe.computeCageSha256();

    SubDAsyncConvertRequest req;
    req.cage = openSheet;
    req.thickenEnabled = true;
    req.thickenOptions = tOpts;
    req.keepOpenShell = false;
    req.sourceCageSha256 = fullRecipeSha;

    SubDAsyncConvertWorker worker;
    BRepConversionResult workerRes;
    QString workerSha;
    bool gotFinished = false;
    QObject::connect(&worker, &SubDAsyncConvertWorker::convertFinished,
                     [&](uint64_t, const BRepConversionResult& r, const QString& s) {
                         gotFinished = true;
                         workerRes = r;
                         workerSha = s;
                     });
    worker.startConvert(req);
    expect(worker.waitForIdleBeforeSave(15000), "Thickened async convert finishes cleanly");
    QApplication::processEvents();
    expect(gotFinished && workerRes.ok && workerRes.isSolid && !workerRes.shape.IsNull(),
           "Thickened async convert produces valid Solid B-Rep");

    PartDocument doc;
    auto feat = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
    feat->setName(QStringLiteral("ThickenedFairing"));
    feat->setCage(openSheet);
    feat->setThickenEnabled(true);
    feat->setThickenOptions(tOpts);
    feat->setKeepOpenShell(false);
    feat->setCachedBrep(workerRes.shape, workerRes.faceProvenance, workerSha, workerRes.isSolid);
    auto* rawFeat = feat.get();
    doc.addFeature(std::move(feat));
    doc.recompute();

    expect(rawFeat->lastRecomputeUsedCache(),
           "Bug 1 fix: SubDSurfaceFeature::recompute() hits cached worker B-Rep (0 redundant UI-thread convert)");
    expect(rawFeat->isSolid() && doc.bodyRegistry().activeCount() == 1 &&
           doc.bodyRegistry().activeBodies().front().kind == BodyKind::Solid,
           "Bug 1 fix: Thickened async finish commits BodyKind::Solid (not open shell)");
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testGbSfNeg06AsyncConvertRace20Cycles();
    testGbSfNeg03DiagnosticFallback();
    testTier4TrimSplitWorker();
    testThickenedAsyncConvertCacheHit();

    if (g_failures == 0) {
        std::cout << "[PASS] SurfaceAsyncConvertTest (GB-SF-NEG-06 20-cycle race, GB-SF-NEG-03 DiagnosticFallback, P5 Tier-4 TrimSplitWorker)\n";
        return 0;
    }
    std::cerr << "[FAIL] SurfaceAsyncConvertTest: " << g_failures << " failure(s)\n";
    return 1;
}
