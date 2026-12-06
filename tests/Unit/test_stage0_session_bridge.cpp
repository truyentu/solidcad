// tests/Unit/test_stage0_session_bridge.cpp
// End-to-end Layer-4 integration test for ProjectSessionStateBridge + async StlLoader + ScanBvh + HUD + Datums + TubeFrame.
#include "../Support/RequireAssertions.h"

#include "app/ProjectSessionStateBridge.h"
#include "core/datum/DatumManager.h"
#include "core/occt/RollCageProject.h"
#include "viewer/DatumPointOverlay.h"
#include "viewer/VtkStlLoader.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <scan/ScanDatumTools.h>
#include <scan/ScanToolState.h>
#include <tube/TubeToolSession.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>
#include <vtkNew.h>
#include <vtkRenderer.h>

#include <QApplication>
#include <QDataStream>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>

#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>

namespace {

using namespace TubeCAD;

double shapeVolume(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return std::abs(props.Mass());
}

void writeBinarySlabStl(const QString& path, float xMin, float yMin, float zMin,
                        float xMax, float yMax, float zMax, int repeatCount = 1)
{
    struct Tri { float n[3]; float v0[3]; float v1[3]; float v2[3]; };
    const Tri boxTris[12] = {
        // Bottom (Z = zMin, normal -Z)
        {{0, 0, -1}, {xMin, yMin, zMin}, {xMax, yMax, zMin}, {xMax, yMin, zMin}},
        {{0, 0, -1}, {xMin, yMin, zMin}, {xMin, yMax, zMin}, {xMax, yMax, zMin}},
        // Top (Z = zMax, normal +Z)
        {{0, 0,  1}, {xMin, yMin, zMax}, {xMax, yMin, zMax}, {xMax, yMax, zMax}},
        {{0, 0,  1}, {xMin, yMin, zMax}, {xMax, yMax, zMax}, {xMin, yMax, zMax}},
        // Front (Y = yMin, normal -Y)
        {{0, -1, 0}, {xMin, yMin, zMin}, {xMax, yMin, zMin}, {xMax, yMin, zMax}},
        {{0, -1, 0}, {xMin, yMin, zMin}, {xMax, yMin, zMax}, {xMin, yMin, zMax}},
        // Back (Y = yMax, normal +Y)
        {{0,  1, 0}, {xMin, yMax, zMin}, {xMax, yMax, zMax}, {xMax, yMax, zMin}},
        {{0,  1, 0}, {xMin, yMax, zMin}, {xMin, yMax, zMax}, {xMax, yMax, zMax}},
        // Left (X = xMin, normal -X)
        {{-1, 0, 0}, {xMin, yMin, zMin}, {xMin, yMin, zMax}, {xMin, yMax, zMax}},
        {{-1, 0, 0}, {xMin, yMin, zMin}, {xMin, yMax, zMax}, {xMin, yMax, zMin}},
        // Right (X = xMax, normal +X)
        {{ 1, 0, 0}, {xMax, yMin, zMin}, {xMax, yMax, zMax}, {xMax, yMin, zMax}},
        {{ 1, 0, 0}, {xMax, yMin, zMin}, {xMax, yMax, zMin}, {xMax, yMax, zMax}},
    };

    QFile file(path);
    assert(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    out.setFloatingPointPrecision(QDataStream::SinglePrecision);

    QByteArray header(80, '\0');
    out.writeRawData(header.constData(), 80);
    const uint32_t totalTris = static_cast<uint32_t>(12 * std::max(1, repeatCount));
    out << totalTris;
    for (int r = 0; r < std::max(1, repeatCount); ++r) {
        const float shiftX = static_cast<float>(r) * 0.001f;
        for (const Tri& t : boxTris) {
            out << t.n[0] << t.n[1] << t.n[2];
            out << (t.v0[0] + shiftX) << t.v0[1] << t.v0[2];
            out << (t.v1[0] + shiftX) << t.v1[1] << t.v1[2];
            out << (t.v2[0] + shiftX) << t.v2[1] << t.v2[2];
            out << static_cast<uint16_t>(0);
        }
    }
    file.close();
}

void waitForLoaderIdle(StlLoader& loader, int timeoutMs = 15000)
{
    QElapsedTimer timer;
    timer.start();
    while (loader.isLoading() && timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    assert(!loader.isLoading());
}

Model::Sketch* addRectSketch(Model::PartDocument& doc, double w, double h)
{
    auto* sk = doc.addSketch(Geometry::Plane::XY());
    auto* p1 = sk->addPoint(0.0, 0.0);
    auto* p2 = sk->addPoint(w, 0.0);
    auto* p3 = sk->addPoint(w, h);
    auto* p4 = sk->addPoint(0.0, h);
    sk->addLine(p1, p2); sk->addLine(p2, p3);
    sk->addLine(p3, p4); sk->addLine(p4, p1);
    assert(sk->recompute());
    return sk;
}

void testTwoPhaseAsyncSessionRestoreDatumIdempotenceAndRapidCancel()
{
    std::cout << "[Stage0-Bridge] Suite 1: Two-phase async StlLoader -> ScanBvh restore, HUD sync & UpToStl..." << std::endl;
    QTemporaryDir tempDir;
    assert(tempDir.isValid());

    // Raw STL slab sits at Z in [15..20]. With restored ScanTransform scale = 2.0, World Z is [30..40]!
    const QString stlAPath = tempDir.filePath(QStringLiteral("slab_raw_z15_20.stl"));
    writeBinarySlabStl(stlAPath, -40.0f, -40.0f, 15.0f, 40.0f, 40.0f, 20.0f, 1);

    // --- Build & Save Source Session ---
    Model::PartDocument srcDoc;
    RollCageProject srcRollCage;
    vtkNew<vtkRenderer> srcRenderer;
    DatumPointOverlay srcPointOverlay(srcRenderer);
    UI::ViewportHudOverlay srcHud;
    auto srcScan = std::make_shared<App::ScanSessionState>();
    auto srcTube = std::make_shared<App::TubeToolSession>();
    std::vector<int> srcHiddenTubes;

    StlLoader syncLoader;
    const auto syncRes = syncLoader.loadSyncEx(stlAPath, {});
    assert(syncRes.rawMesh && syncRes.rawMesh->triangleCount() == 12);
    srcScan->resetForNewMesh(syncRes.rawMesh);
    srcScan->bvh = Scan::ScanBvh::build(syncRes.rawMesh);
    srcScan->transform.scale = 2.0; // World Z becomes [30..40]!
    srcScan->cropActive = true;
    srcScan->cropBox.valid = true;
    srcScan->cropBox.min[0] = -100.0f; srcScan->cropBox.min[1] = -100.0f; srcScan->cropBox.min[2] = -10.0f;
    srcScan->cropBox.max[0] =  100.0f; srcScan->cropBox.max[1] =  100.0f; srcScan->cropBox.max[2] =  100.0f;
    srcScan->hiddenTriangleFlags.assign(12, 0U);
    srcScan->hiddenTriangleFlags[0] = 0U; // keep slab bottom intact for UpToStl!
    srcScan->hiddenIslandCount = 1;
    srcScan->hiddenTriangleCount = 0;
    App::sliceScanSessionWithPlane(*srcScan, Eigen::Vector3d(0.0, 0.0, 35.0), Eigen::Vector3d::UnitZ(), true);
    assert(srcScan->liveSection.active && !srcScan->liveSection.polylinesWorld.empty());

    // UpToStl Extrude (10x10 from Z=0 up to scaled Z=30 -> 3000 mm^3)
    auto* skUp = addRectSketch(srcDoc, 10.0, 10.0);
    auto extUp = std::make_unique<Model::ExtrudeFeature>(srcDoc.nextObjectId());
    extUp->setSketch(skUp);
    extUp->setDirectionMode(Model::ExtrudeDirection::UpToStl);
    extUp->setStlTarget({srcScan->rawMesh, srcScan->bvh, srcScan->transform, srcScan->cropBox, nullptr});
    const int extUpId = extUp->id();
    srcDoc.addFeature(std::move(extUp));
    srcDoc.recompute();
    assert(std::abs(shapeVolume(srcDoc.shape()) - 3000.0) <= 2.0);

    // Tube Frame (BentTube + Notched CutWeldMember)
    TubeCore::BentTubeSpec bent;
    bent.name = QStringLiteral("Hoop"); bent.role = TubeCore::TubeRole::MainHoop;
    bent.outerDiameterMm = 48.3; bent.wallThicknessMm = 3.2; bent.clrMm = 150.0;
    bent.piPoints = {{0, 0, 0}, {0, 0, 400}, {300, 0, 400}};
    const int bentId = srcTube->assembly.addBentTube(bent);
    TubeCore::CutWeldMemberSpec strut;
    strut.name = QStringLiteral("Strut"); strut.outerDiameterMm = 42.4; strut.wallThicknessMm = 2.6;
    strut.startPoint = {0, 0, 200}; strut.endPoint = {200, 0, 200};
    const int strutId = srcTube->assembly.addCutWeldMember(strut);
    TubeCore::NotchRequest nReq; nReq.branchId = strutId; nReq.headerId = bentId;
    const auto nRes = TubeCore::TubeNotchEngine::applyNotch(srcTube->assembly, nReq);
    assert(nRes.success && srcTube->assembly.setNotchedShape(strutId, nRes.notchedShape));
    srcHiddenTubes = {bentId};

    // Datum Points & Datum Axes
    srcPointOverlay.addPoint(QStringLiteral("Pt_Visible"), Eigen::Vector3d(10.0, 20.0, 30.0));
    const int p2 = srcPointOverlay.addPoint(QStringLiteral("Pt_Hidden"), Eigen::Vector3d(-10.0, -20.0, 30.0));
    srcPointOverlay.setPointVisible(p2, false);
    srcRollCage.datumManager()->createAxisFrom2Points(gp_Pnt(0, 0, 0), gp_Pnt(0, 0, 100), QStringLiteral("Axis_A"));
    const int a2 = srcRollCage.datumManager()->createAxisFrom2Points(gp_Pnt(50, 0, 0), gp_Pnt(50, 100, 0), QStringLiteral("Axis_B"));
    srcRollCage.datumManager()->setAxisVisible(a2, false);

    ProjectSessionStateBridge::Deps srcDeps;
    srcDeps.partDocument = &srcDoc;
    srcDeps.rollCageProject = &srcRollCage;
    srcDeps.datumPointOverlay = &srcPointOverlay;
    srcDeps.viewportHud = &srcHud;
    srcDeps.scanSession = srcScan;
    srcDeps.tubeSession = srcTube;
    srcDeps.hiddenTubeIdsProvider = [&]() { return srcHiddenTubes; };
    ProjectSessionStateBridge srcBridge(std::move(srcDeps));

    Model::ProjectMetadataV2 saveMeta;
    saveMeta.scanRef.filePath = stlAPath;
    saveMeta.scanRef.originalTriangles = 12;
    srcBridge.captureIntoMetadata(saveMeta);

    const QString projAPath = tempDir.filePath(QStringLiteral("async_bridge_test_A.tcproj"));
    QString err;
    assert(Model::ProjectSerializerV2::saveToFile(srcDoc, saveMeta, projAPath, &err));

    // --- Target Session: Connect exact MainWindowWorkbenchWiring signal order ---
    Model::PartDocument dstDoc;
    StlLoader dstLoader;
    RollCageProject dstRollCage;
    vtkNew<vtkRenderer> dstRenderer;
    DatumPointOverlay dstPointOverlay(dstRenderer);
    UI::ViewportHudOverlay dstHud;
    auto dstScan = std::make_shared<App::ScanSessionState>();
    auto dstTube = std::make_shared<App::TubeToolSession>();
    std::vector<int> dstHiddenTubes;
    int browserSyncCount = 0;

    // Slot 1 on loadCompleteEx (simulating ScanPrepController::onStlLoadCompleteEx wired BEFORE bridge!):
    QObject::connect(&dstLoader, &StlLoader::loadCompleteEx, &dstDoc, [&](const StlLoader::LoadResult& res) {
        if (!res.rawMesh || res.rawMesh->empty()) return;
        dstScan->resetForNewMesh(res.rawMesh);
        dstHud.setCropBoxEnabled(false); // ScanPrepController resets HUD pill to false first!
    });
    // LiveSection sync -> HUD (simulating ScanDatumController::syncLiveSectionOverlay):
    dstScan->onLiveSectionChanged = [&]() {
        dstHud.setLiveSliceEnabled(dstScan->liveSection.active);
        dstHud.setAutoClipEnabled(dstScan->liveSection.active && dstScan->liveSection.autoClip);
    };

    ProjectSessionStateBridge::Deps dstDeps;
    dstDeps.partDocument = &dstDoc;
    dstDeps.stlLoader = &dstLoader;
    dstDeps.rollCageProject = &dstRollCage;
    dstDeps.datumPointOverlay = &dstPointOverlay;
    dstDeps.viewportHud = &dstHud;
    dstDeps.scanSession = dstScan;
    dstDeps.tubeSession = dstTube;
    dstDeps.hiddenTubeIdsProvider = [&]() { return dstHiddenTubes; };
    dstDeps.restoreTubeAssemblyCallback = [&](TubeCore::TubeFrameAssembly asmState, const std::vector<int>& hid) {
        dstTube->assembly = std::move(asmState);
        dstHiddenTubes = hid;
    };
    dstDeps.appendDatumsToBrowserCallback = [&]() { ++browserSyncCount; };
    ProjectSessionStateBridge dstBridge(std::move(dstDeps));

    // Phase 1: Async Open Project A
    Model::PartDocument staged;
    Model::ProjectMetadataV2 loadedMeta;
    assert(Model::ProjectSerializerV2::loadFromFile(staged, loadedMeta, projAPath, &err));
    assert(dstBridge.stageExtraMetadataForLoad(loadedMeta, &err));
    dstDoc.takeStateFrom(staged);

    dstLoader.loadAsync(loadedMeta.scanRef.filePath);
    assert(dstLoader.isLoading());
    dstBridge.applyCommittedMetadata(loadedMeta, /*asyncScanDispatched=*/true, /*hasLegacyRollCageSidecar=*/false);

    waitForLoaderIdle(dstLoader);

    // Verify Phase 1 (post-loadCompleteEx, pre-BVH):
    assert(dstTube->assembly.members().size() == 2);
    assert(dstHiddenTubes == std::vector<int>{bentId});
    assert(dstTube->assembly.member(strutId)->hasNotch);
    assert(dstPointOverlay.points().size() == 2 && !dstPointOverlay.points()[1].isVisible);
    assert(dstRollCage.datumManager()->axisCount() == 2);
    assert(browserSyncCount == 1);
    assert(dstScan->hasRawMesh() && std::abs(dstScan->transform.scale - 2.0) <= 1e-12);
    assert(dstScan->cropActive && dstHud.isCropBoxEnabled()); // HUD Crop Box pill MUST be synced to true!
    assert(!dstHud.isLiveSliceEnabled()); // Waiting for BVH!

    // Phase 2: ScanBvh Ready -> rebind UpToStl + slice LiveSection
    dstScan->bvh = Scan::ScanBvh::build(dstScan->rawMesh);
    assert(dstDoc.rebindUpToStlTargets({dstScan->rawMesh, dstScan->bvh, dstScan->transform, dstScan->cropBox, nullptr}) == 1);
    dstBridge.notifyScanBvhReady();

    assert(dstScan->liveSection.active && !dstScan->liveSection.polylinesWorld.empty());
    assert(dstHud.isLiveSliceEnabled() && dstHud.isAutoClipEnabled());
    assert(dstDoc.feature(extUpId) != nullptr && std::abs(shapeVolume(dstDoc.shape()) - 3000.0) <= 2.0);

    // --- Suite 2: Reloading same project & empty project MUST NOT duplicate or leak DatumManager axes + Sync UpToStl Rebind ---
    std::cout << "[Stage0-Bridge] Suite 2: Repeated reload datum idempotence & synchronous UpToStl rebind..." << std::endl;
    {
        Model::PartDocument staged2;
        Model::ProjectMetadataV2 meta2;
        assert(Model::ProjectSerializerV2::loadFromFile(staged2, meta2, projAPath, &err));
        assert(dstBridge.stageExtraMetadataForLoad(meta2, &err));
        dstDoc.takeStateFrom(staged2);
        // Synchronous path (mesh & BVH already in dstScan!):
        dstBridge.applyCommittedMetadata(meta2, /*asyncScanDispatched=*/false, /*hasLegacyRollCageSidecar=*/false);

        // DatumManager MUST still have exactly 2 axes (NOT 4!), and UpToStl MUST be rebound synchronously!
        assert(dstRollCage.datumManager()->axisCount() == 2);
        assert(dstPointOverlay.points().size() == 2);
        assert(std::abs(shapeVolume(dstDoc.shape()) - 3000.0) <= 2.0);
        assert(dstHud.isCropBoxEnabled());

        // Now load an empty project (0 datum axes, 0 datum points, no scanState):
        Model::ProjectMetadataV2 emptyMeta;
        assert(dstBridge.stageExtraMetadataForLoad(emptyMeta, &err));
        dstBridge.applyCommittedMetadata(emptyMeta, /*asyncScanDispatched=*/false, /*hasLegacyRollCageSidecar=*/false);
        assert(dstRollCage.datumManager()->axisCount() == 0);
        assert(dstPointOverlay.points().empty());
        assert(dstTube->assembly.members().empty());
    }

    // --- Suite 3: Rapid Consecutive Async Opens (Cancel In-Flight StlLoader -> Zero Cross-Project State Leak!) ---
    std::cout << "[Stage0-Bridge] Suite 3: Rapid consecutive async project opens (cancel & supersede)..." << std::endl;
    {
        const QString stlHeavyAPath = tempDir.filePath(QStringLiteral("heavy_A.stl"));
        const QString stlLightBPath = tempDir.filePath(QStringLiteral("light_B.stl"));
        writeBinarySlabStl(stlHeavyAPath, -50.0f, -50.0f, 10.0f, 50.0f, 50.0f, 20.0f, 4000); // 48,000 tris
        writeBinarySlabStl(stlLightBPath, -20.0f, -20.0f, 5.0f, 20.0f, 20.0f, 10.0f, 1);     // 12 tris

        // Subcase 3a: Start async load of heavy_A.stl, then IMMEDIATELY switch to Project B (NO STL!)
        dstScan->clear();
        dstHud.setCropBoxEnabled(false);
        dstHud.setLiveSliceEnabled(false);
        dstLoader.loadAsync(stlHeavyAPath);
        assert(dstLoader.isLoading());
        dstBridge.applyCommittedMetadata(loadedMeta, /*asyncScanDispatched=*/true, false);

        // User immediately opens Project B (no STL): cancel loader + clear scan state + commit empty metadata!
        dstLoader.cancelAsync();
        dstScan->clear();
        dstHud.setCropBoxEnabled(false);
        Model::ProjectMetadataV2 metaNoStl;
        assert(dstBridge.stageExtraMetadataForLoad(metaNoStl, &err));
        dstBridge.applyCommittedMetadata(metaNoStl, /*asyncScanDispatched=*/false, false);

        // Let background worker finish completely
        for (int i = 0; i < 40; ++i) {
            QThread::msleep(10);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
        assert(!dstLoader.isLoading());
        assert(!dstScan->hasRawMesh());
        assert(!dstScan->cropActive);
        assert(!dstHud.isCropBoxEnabled());

        // Subcase 3b: Start async load of heavy_A.stl (scale=2.0), then IMMEDIATELY supersede with light_B.stl (scale=3.5)!
        dstLoader.loadAsync(stlHeavyAPath);
        assert(dstLoader.isLoading());
        dstBridge.applyCommittedMetadata(loadedMeta, /*asyncScanDispatched=*/true, false);

        Model::ProjectMetadataV2 metaC;
        metaC.scanRef.filePath = stlLightBPath;
        metaC.scanState.hasState = true;
        metaC.scanState.transform.scale = 3.5;
        metaC.scanState.cropActive = false;

        dstLoader.cancelAsync();
        dstScan->clear();
        dstLoader.loadAsync(stlLightBPath);
        assert(dstLoader.isLoading());
        assert(dstBridge.stageExtraMetadataForLoad(metaC, &err));
        dstBridge.applyCommittedMetadata(metaC, /*asyncScanDispatched=*/true, false);

        waitForLoaderIdle(dstLoader);
        assert(dstScan->hasRawMesh());
        assert(dstScan->rawMesh->triangleCount() == 12); // MUST be light_B.stl, NOT heavy_A.stl (48,000)!
        assert(std::abs(dstScan->transform.scale - 3.5) <= 1e-12); // MUST be metaC's 3.5, NOT metaA's 2.0!
        assert(!dstHud.isCropBoxEnabled());
    }
}

} // namespace

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    testTwoPhaseAsyncSessionRestoreDatumIdempotenceAndRapidCancel();
    std::cout << "PASS: Stage0SessionBridgeTest (all 3 suites)" << std::endl;
    return 0;
}
