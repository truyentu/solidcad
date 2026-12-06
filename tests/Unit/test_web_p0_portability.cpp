// tests/Unit/test_web_p0_portability.cpp
// Web-P0 Slice 1 Headless TDD Suite (Positive + Negative Controls):
//  1) ScanBvh single-threaded (forceSingleThread=true) vs multi-threaded parity across 1,000 rays (|dt| <= 1e-6 mm)
//  2) SlvsLinearArena (16-byte aligned, std::memset 0, O(1) FreeAllTemporary, DebugPrint) 1,000x 37° oblique Sketch
//     with 18 constraints + SlvsFatalErrorException recovery
//  3) FlightRecorder threadless synchronous flush mode (useBackgroundThread=false) + DPO pair extraction
//  4) In-memory STEP (WriteStream) & DXF R12 byte exporters + CadContextSnapshot includeOrthoQuadPngBase64
//  5) ScanSharedMemory negative controls (empty/non-existent mapping names)

#include "../Support/RequireAssertions.h"

#include "Sketch/SlvsLinearArena.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanSharedMemory.h>
#include <TubeCAD/Solver/Sketch/SketchSolver.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/Workspace/CadContextSnapshot.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/CpuOrthoIdShader.h>
#include <TubeCAD/Workspace/FlightRecorder.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <BRepPrimAPI_MakeSphere.hxx>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <limits>
#include <random>
#include <vector>

namespace SolveSpace::Platform {
void* AllocTemporary(size_t size);
void FreeAllTemporary();
void DebugPrint(const char* fmt, ...);
} // namespace SolveSpace::Platform

using namespace TubeCAD;

namespace {

constexpr double kPi = 3.14159265358979323846;

std::shared_ptr<const Scan::ImmutableRawMesh> buildWavyMesh(int nx, int ny)
{
    std::vector<float> verts;
    verts.reserve(static_cast<size_t>(nx) * static_cast<size_t>(ny) * 2ULL * 9ULL);

    auto heightAt = [](double x, double y) -> float {
        return static_cast<float>(12.0 * std::sin(0.045 * x) * std::cos(0.038 * y) +
                                  4.5 * std::sin(0.11 * (x + y)));
    };

    auto pushTri = [&](float x0, float y0, float z0,
                       float x1, float y1, float z1,
                       float x2, float y2, float z2) {
        verts.insert(verts.end(), {x0, y0, z0, x1, y1, z1, x2, y2, z2});
    };

    for (int ix = 0; ix < nx; ++ix) {
        const float x0 = -100.0f + 200.0f * (static_cast<float>(ix) / static_cast<float>(nx));
        const float x1 = -100.0f + 200.0f * (static_cast<float>(ix + 1) / static_cast<float>(nx));
        for (int iy = 0; iy < ny; ++iy) {
            const float y0 = -100.0f + 200.0f * (static_cast<float>(iy) / static_cast<float>(ny));
            const float y1 = -100.0f + 200.0f * (static_cast<float>(iy + 1) / static_cast<float>(ny));
            const float z00 = heightAt(x0, y0);
            const float z10 = heightAt(x1, y0);
            const float z11 = heightAt(x1, y1);
            const float z01 = heightAt(x0, y1);
            pushTri(x0, y0, z00, x1, y0, z10, x1, y1, z11);
            pushTri(x0, y0, z00, x1, y1, z11, x0, y1, z01);
        }
    }
    return Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), {});
}

void testScanBvhSingleVsMultiThreadAndShmNegative()
{
    std::cout << "[Web-P0 T1.1] ScanBvh forceSingleThread vs Multi-Thread (50k + 220k tris, 1000 rays)...\n";

    // 50,000-triangle mesh (requestedThreads=4 vs forceSingleThread=true)
    auto mesh50k = buildWavyMesh(250, 100); // 250 * 100 * 2 = 50,000 triangles
    assert(mesh50k && mesh50k->triangleCount() == 50000ULL);

    Scan::ScanBvhBuildOptions singleOpts;
    singleOpts.forceSingleThread = true;
    auto bvh50kSingle = Scan::ScanBvh::build(mesh50k, singleOpts);
    assert(bvh50kSingle && !bvh50kSingle->empty());
    assert(bvh50kSingle->buildThreadCount() == 1U);

    Scan::ScanBvhBuildOptions multiOpts;
    multiOpts.requestedThreads = 4U;
    auto bvh50kMulti = Scan::ScanBvh::build(mesh50k, multiOpts);
    assert(bvh50kMulti && !bvh50kMulti->empty());
    assert(bvh50kMulti->buildThreadCount() == 4U);

    // Also verify natural auto-parallel threshold (>= 200,000 triangles) vs forceSingleThread
    auto mesh220k = buildWavyMesh(250, 440); // 220,000 triangles
    assert(mesh220k && mesh220k->triangleCount() == 220000ULL);
    auto bvh220kMulti = Scan::ScanBvh::build(mesh220k);
    auto bvh220kSingle = Scan::ScanBvh::build(mesh220k, singleOpts);
    assert(bvh220kSingle && bvh220kMulti);
    assert(bvh220kSingle->buildThreadCount() == 1U);

    std::mt19937 rng(20261201U);
    std::uniform_real_distribution<double> xyDist(-125.0, 125.0);
    std::uniform_real_distribution<double> tiltDist(-0.35, 0.35);

    int hitCount50k = 0;
    int missCount50k = 0;
    for (int r = 0; r < 1000; ++r) {
        const Eigen::Vector3d origin(xyDist(rng), xyDist(rng), 60.0);
        const Eigen::Vector3d dir = Eigen::Vector3d(tiltDist(rng), tiltDist(rng), -1.0).normalized();

        Scan::RayHit hitS, hitM;
        const bool okS = bvh50kSingle->raycast(origin, dir, hitS);
        const bool okM = bvh50kMulti->raycast(origin, dir, hitM);
        assert(okS == okM);
        if (okS) {
            ++hitCount50k;
            assert(std::abs(hitS.t - hitM.t) <= 1e-6);
            assert((hitS.position - hitM.position).norm() <= 1e-5);
        } else {
            ++missCount50k;
        }

        Scan::RayHit hitS2, hitM2;
        const bool okS2 = bvh220kSingle->raycast(origin, dir, hitS2);
        const bool okM2 = bvh220kMulti->raycast(origin, dir, hitM2);
        assert(okS2 == okM2);
        if (okS2) {
            assert(std::abs(hitS2.t - hitM2.t) <= 1e-6);
        }
    }
    assert(hitCount50k > 500 && missCount50k > 50);

    // Negative controls: ScanSharedMemory empty & fake mapping names
    const auto emptyAttach = Scan::ScanSharedMemoryClient::attachReadOnly("");
    assert(!emptyAttach.valid && !emptyAttach.errorMessage.empty());

    const auto fakeAttach = Scan::ScanSharedMemoryClient::attachReadOnly("NonExistent_TubeCAD_WebP0_Shm_998877");
    assert(!fakeAttach.valid && !fakeAttach.errorMessage.empty());

    std::string pubErr;
    const auto badPub = Scan::ScanSharedMemoryPublisher::publish("", *mesh50k, *bvh50kSingle, &pubErr);
    assert(badPub == nullptr && !pubErr.empty());
}

void testSlvsLinearArena1000IterationsAndFatalRecovery()
{
    std::cout << "[Web-P0 T1.2] SlvsLinearArena zero-fill, 16B align, 1000x 37° 18-constraint Sketch & Fatal recovery...\n";

    Solver::SlvsLinearArenaStats::resetCountersForTest();
    SolveSpace::Platform::DebugPrint("Web-P0 SlvsLinearArena smoke %d", 2026);

    // Direct alignment + poison + zero-fill verification
    void* pFirst = SolveSpace::Platform::AllocTemporary(512);
    assert(pFirst != nullptr);
    assert((reinterpret_cast<std::uintptr_t>(pFirst) % 16U) == 0U);
    assert(Solver::SlvsLinearArenaStats::currentUsedBytes() >= 512U);

    Solver::SlvsLinearArenaStats::poisonRetainedSlabsForTest(0xA5U);
    SolveSpace::Platform::FreeAllTemporary();
    assert(Solver::SlvsLinearArenaStats::currentUsedBytes() == 0U);

    const std::size_t testSizes[] = {1U, 13U, 137U, 1024U, 0U};
    for (std::size_t sz : testSizes) {
        auto* bytes = static_cast<const std::uint8_t*>(SolveSpace::Platform::AllocTemporary(sz));
        assert(bytes != nullptr);
        assert((reinterpret_cast<std::uintptr_t>(bytes) % 16U) == 0U);
        for (std::size_t k = 0; k < sz; ++k) {
            assert(bytes[k] == 0U);
        }
    }
    SolveSpace::Platform::FreeAllTemporary();
    assert(Solver::SlvsLinearArenaStats::currentUsedBytes() == 0U);

    // Build an oblique 37-degree Sketch with 18 geometric & dimensional constraints (DOF == 0)
    const double tiltRad = 37.0 * kPi / 180.0;
    const Geometry::Plane obliquePlane(
        Geometry::Point3(15.0, -22.5, 40.0),
        Geometry::Vector3(std::sin(tiltRad), 0.0, std::cos(tiltRad)),
        Geometry::Vector3(std::cos(tiltRad), 0.0, -std::sin(tiltRad)));

    Model::Sketch sk(1, obliquePlane);
    assert(sk.id() == 1);

    auto* p0 = sk.addPoint(0.0, 0.0);
    auto* p1 = sk.addPoint(80.5, 0.2);
    auto* p2 = sk.addPoint(80.3, 34.6);
    auto* p3 = sk.addPoint(58.4, 50.3);
    auto* p4 = sk.addPoint(-0.2, 49.8);

    auto* lBottom = sk.addLine(p0, p1);
    auto* lRight  = sk.addLine(p1, p2);
    auto* lChamf  = sk.addLine(p2, p3);
    auto* lTop    = sk.addLine(p3, p4);
    auto* lLeft   = sk.addLine(p4, p0);

    auto* c1Pt = sk.addPoint(20.3, 19.7);
    auto* cir1 = sk.addCircle(c1Pt, 5.8);

    auto* c2Pt = sk.addPoint(54.7, 22.3);
    auto* cir2 = sk.addCircle(c2Pt, 6.2);

    auto* pRef = sk.addPoint(28.5, -20.0);
    auto* lRef = sk.addLine(p0, pRef);
    auto* cir3 = sk.addCircle(pRef, 4.7);

    // 18 independent constraints locking all 19 scalar unknowns (Fixed = 2 + 17 scalar = 19 -> 0 DOF):
    sk.addFixedConstraint(p0->id());                             // C1 (-2 DOF)
    sk.addHorizontalConstraint(lBottom->id());                   // C2 (-1 DOF)
    sk.addVerticalConstraint(lLeft->id());                       // C3 (-1 DOF)
    sk.addPerpendicularConstraint(lBottom->id(), lRight->id());  // C4 (-1 DOF)
    sk.addParallelConstraint(lTop->id(), lBottom->id());         // C5 (-1 DOF)
    sk.addDistanceConstraint(p0->id(), p1->id(), 80.0);          // C6 (-1 DOF)
    sk.addDistanceConstraint(p0->id(), p4->id(), 50.0);          // C7 (-1 DOF)
    sk.addDistanceConstraint(p1->id(), p2->id(), 35.0);          // C8 (-1 DOF)
    sk.addAngleConstraint(lTop->id(), lChamf->id(), 35.0);       // C9 (-1 DOF)
    sk.addRadiusConstraint(cir1->id(), 6.0);                     // C10 (-1 DOF)
    sk.addEqualConstraint(cir1->id(), cir2->id());               // C11 (-1 DOF)
    sk.addDistanceConstraint(c1Pt->id(), lLeft->id(), 20.0);     // C12 (-1 DOF)
    sk.addDistanceConstraint(c1Pt->id(), lBottom->id(), 20.0);   // C13 (-1 DOF)
    sk.addDistanceConstraint(c2Pt->id(), lLeft->id(), 55.0);     // C14 (-1 DOF)
    sk.addDistanceConstraint(c2Pt->id(), lBottom->id(), 22.0);   // C15 (-1 DOF)
    sk.addParallelConstraint(lRef->id(), lChamf->id());          // C16 (-1 DOF)
    sk.addEqualConstraint(lRef->id(), lRight->id());             // C17 (-1 DOF)
    sk.addDiameterDimension(cir3->id(), 10.0);                   // C18 (-1 DOF)
    assert(static_cast<int>(sk.constraints().size()) == 18);

    Solver::SlvsLinearArenaStats::resetCountersForTest();

    // Solve #1 (Reference)
    assert(sk.solve());
    assert(sk.degreesOfFreedom() == 0);
    assert(Solver::SlvsLinearArenaStats::allocCallCount() > 0ULL);
    assert(Solver::SlvsLinearArenaStats::resetCallCount() >= 1ULL);
    assert(Solver::SlvsLinearArenaStats::currentUsedBytes() == 0U);

    const std::size_t capAfterIter1 = Solver::SlvsLinearArenaStats::retainedCapacityBytes();
    assert(capAfterIter1 > 0U);

    const Geometry::Point3 refP2World = sk.plane().toWorld3D(p2->x(), p2->y());
    const Geometry::Point3 refP3World = sk.plane().toWorld3D(p3->x(), p3->y());
    const double refC2X = c2Pt->x();
    const double refC2Y = c2Pt->y();
    const double refR2 = cir2->radius();
    const double refR3 = cir3->radius();
    assert(std::abs(refR2 - 6.0) <= 1e-6);
    assert(std::abs(refR3 - 5.0) <= 1e-6);

    // Iterations #2 .. #1000 with slight initial perturbations & dirty arena reuse
    for (int iter = 2; iter <= 1000; ++iter) {
        const double jitter = 0.05 * std::sin(static_cast<double>(iter) * 0.37);
        sk.setPointPosition(p2->id(), 80.0 + jitter, 35.0 - jitter);
        sk.setPointPosition(p3->id(), 58.6 - jitter, 50.0 + jitter);
        sk.setPointPosition(c2Pt->id(), 55.0 + jitter, 22.0 - jitter);

        assert(sk.solve());
        assert(sk.degreesOfFreedom() == 0);
        assert(Solver::SlvsLinearArenaStats::currentUsedBytes() == 0U);

        const Geometry::Point3 curP2World = sk.plane().toWorld3D(p2->x(), p2->y());
        const Geometry::Point3 curP3World = sk.plane().toWorld3D(p3->x(), p3->y());
        assert(curP2World.distanceTo(refP2World) <= 1e-9);
        assert(curP3World.distanceTo(refP3World) <= 1e-9);
        assert(std::abs(c2Pt->x() - refC2X) <= 1e-9);
        assert(std::abs(c2Pt->y() - refC2Y) <= 1e-9);
        assert(std::abs(cir2->radius() - refR2) <= 1e-9);
        assert(std::abs(cir3->radius() - refR3) <= 1e-9);
    }

    assert(Solver::SlvsLinearArenaStats::resetCallCount() >= 1000ULL);
    assert(Solver::SlvsLinearArenaStats::retainedCapacityBytes() == capAfterIter1);

    // Negative Control: Force SlvsFatalErrorException via invalid raw constraint code 999999
    Solver::SketchSolver rawSolver;
    assert(rawSolver.hasSolveSpaceBackend());
    const int sp1 = rawSolver.addPoint(0.0, 0.0);
    const int sp2 = rawSolver.addPoint(25.0, 0.0);
    const int badCid = rawSolver.addRawSlvsConstraintForTest(999999, sp1, sp2, 10.0);
    const auto badRes = rawSolver.solve();
    assert(!badRes.solved);
    assert(badRes.status == Solver::ConstraintResult::Status::SolverError);
    assert(Solver::SlvsLinearArenaStats::currentUsedBytes() == 0U);

    // Subsequent valid solve must recover cleanly with zeroed arena memory
    rawSolver.removeConstraint(badCid);
    const int lnId = rawSolver.addLine(sp1, sp2);
    rawSolver.addConstraint(Solver::ConstraintType::Fixed, sp1);
    rawSolver.addConstraint(Solver::ConstraintType::Horizontal, lnId);
    rawSolver.addConstraint(Solver::ConstraintType::Distance, sp1, sp2, 42.0);
    const auto goodRes = rawSolver.solve();
    assert(goodRes.solved && goodRes.dof == 0);
    assert(std::abs(rawSolver.getPoint(sp2).x() - 42.0) <= 1e-9);
    assert(Solver::SlvsLinearArenaStats::currentUsedBytes() == 0U);

    // Negative Control 2: Near-SIZE_MAX allocation request must NOT wrap alignUp16 to 0 bytes
    bool caughtOverflow = false;
    try {
        (void)SolveSpace::Platform::AllocTemporary(std::numeric_limits<std::size_t>::max() - 3U);
    } catch (const std::exception&) {
        caughtOverflow = true;
    }
    assert(caughtOverflow);
    assert(Solver::SlvsLinearArenaStats::currentUsedBytes() == 0U);
}

void testFlightRecorderThreadlessSyncFlush()
{
    std::cout << "[Web-P0 T1.3] FlightRecorder synchronous threadless mode (useBackgroundThread=false)...\n";

    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString tracePath = tmpDir.filePath(QStringLiteral("webp0_sync.tctrace.jsonl"));

    Workspace::FlightRecorder recorder(tracePath, true, /*useBackgroundThread=*/false);
    assert(!recorder.usesBackgroundThread());
    assert(recorder.isEnabled());

    Workspace::CadWorkspaceDocument ws;
    ws.setFlightRecorder(&recorder);
    recorder.recordWorkspaceBaseline(ws.serializeToJson(), ws.computeWorkspaceStateHash());

    // Commit tx1 -> Undo tx1 -> Commit tx2 from same context -> triggers DPO pair synchronously!
    Model::CadTransaction tx1;
    tx1.txId = QStringLiteral("tx_rejected_1");
    tx1.intentSummary = QStringLiteral("Create sketch1");
    Model::CreateSketchOp skOp1;
    skOp1.sketchId = 1;
    skOp1.name = QStringLiteral("Sketch1");
    skOp1.plane = Geometry::Plane::XY();
    tx1.ops.push_back(skOp1);

    Model::ExecutedCadTransaction exec1;
    QString txErr;
    assert(ws.executeTransaction(tx1, &exec1, &txErr));
    assert(ws.undoExecutedTransaction(exec1, &txErr));

    Model::CadTransaction tx2 = tx1;
    tx2.txId = QStringLiteral("tx_chosen_2");
    tx2.intentSummary = QStringLiteral("Create sketch2 chosen");
    assert(ws.executeTransaction(tx2, nullptr, &txErr));

    recorder.recordShopVerifiedMilestone(ws.computeWorkspaceStateHash(), QStringLiteral("STEP_BYTES"));
    recorder.flush(); // Must NOT deadlock when useBackgroundThread == false!

    assert(recorder.dpoPairCount() == 1ULL);
    assert(recorder.droppedCount() == 0ULL);
    assert(recorder.enqueuedCount() >= 6ULL);
    assert(recorder.writtenCount() == recorder.enqueuedCount());

    QFile traceFile(tracePath);
    assert(traceFile.open(QIODevice::ReadOnly));
    const QList<QByteArray> lines = traceFile.readAll().split('\n');
    int validLines = 0;
    bool sawDpo = false;
    bool sawShop = false;
    for (const QByteArray& raw : lines) {
        if (raw.trimmed().isEmpty()) continue;
        const QJsonDocument doc = QJsonDocument::fromJson(raw);
        assert(doc.isObject());
        ++validLines;
        const QString kind = doc.object().value(QStringLiteral("kind")).toString();
        if (kind == QLatin1String("dpo_pair")) sawDpo = true;
        if (kind == QLatin1String("GOLD_SHOP_VERIFIED")) sawShop = true;
    }
    assert(validLines == static_cast<int>(recorder.writtenCount()));
    assert(sawDpo && sawShop);
    ws.setFlightRecorder(nullptr);
}

void testInMemoryStepDxfAndSnapshotBase64()
{
    std::cout << "[Web-P0 T1.4] In-memory STEP (WriteStream), Flat DXF R12 & Ortho PNG Base64 (0 disk files)...\n";

    Workspace::CadWorkspaceDocument ws;
    Model::PartDocument& part = ws.partDocument();

    // Negative controls on empty document / non-plate shape
    const auto emptyStep = Model::StepPartExporter::exportDocumentToBytes(part);
    assert(!emptyStep.ok && emptyStep.stepBytes.isEmpty());

    const auto emptyDxf = Model::FlatPlateDxfExporter::exportPartToDxfBytes(part);
    assert(!emptyDxf.success && emptyDxf.errorCode == QLatin1String("ERR_NO_ACTIVE_BODY"));

    const TopoDS_Shape sphere = BRepPrimAPI_MakeSphere(15.0).Shape();
    const auto sphereDxf = Model::FlatPlateDxfExporter::exportShapeToDxfBytes(sphere);
    assert(!sphereDxf.success && sphereDxf.errorCode == QLatin1String("ERR_NOT_A_FLAT_PLATE"));

    // Build an 80 x 50 x 6 mm flat plate with a Ø12 mm hole on an oblique 37° plane
    const double tiltRad = 37.0 * kPi / 180.0;
    const Geometry::Plane platePlane(
        Geometry::Point3(10.0, 20.0, 30.0),
        Geometry::Vector3(0.0, std::sin(tiltRad), std::cos(tiltRad)),
        Geometry::Vector3(1.0, 0.0, 0.0));

    Model::Sketch* sk = part.addSketch(platePlane);
    auto* p0 = sk->addPoint(0.0, 0.0);
    auto* p1 = sk->addPoint(80.0, 0.0);
    auto* p2 = sk->addPoint(80.0, 50.0);
    auto* p3 = sk->addPoint(0.0, 50.0);
    sk->addLine(p0, p1);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p0);
    auto* cHole = sk->addPoint(40.0, 25.0);
    sk->addCircle(cHole, 6.0);
    sk->recompute();

    auto ext = std::make_unique<Model::ExtrudeFeature>(part.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(6.0);
    part.addFeature(std::move(ext));
    part.recompute();
    assert(part.bodyRegistry().activeCount() == 1);

    const double expectedPlateVol = (80.0 * 50.0 - kPi * 36.0) * 6.0;
    QByteArray stepBytesOut;
    const auto stepRes = Model::StepPartExporter::exportDocumentToBytes(part, {}, &stepBytesOut);
    assert(stepRes.ok);
    assert(stepRes.exportedBodyCount == 1);
    assert(std::abs(stepRes.totalVolumeMm3 - expectedPlateVol) <= 1e-2);
    assert(!stepRes.stepBytes.isEmpty() && stepRes.stepBytes == stepBytesOut);
    assert(stepRes.stepBytes.contains("ISO-10303-21;"));
    assert(stepRes.stepBytes.contains("END-ISO-10303-21;"));

    // Also add a tube member T1 and export combined Part + Tube shapes via exportShapesToBytes
    TubeCore::CutWeldMemberSpec tubeSpec;
    tubeSpec.name = QStringLiteral("Strut1");
    tubeSpec.startPoint = Eigen::Vector3d(0.0, -50.0, 0.0);
    tubeSpec.endPoint = Eigen::Vector3d(200.0, -50.0, 0.0);
    tubeSpec.outerDiameterMm = 38.0;
    tubeSpec.wallThicknessMm = 2.5;
    const int tId = ws.tubeAssembly().addCutWeldMember(tubeSpec);
    assert(tId == 1);

    std::vector<TopoDS_Shape> combinedShapes;
    combinedShapes.push_back(part.bodyRegistry().activeBodies().front().shape);
    combinedShapes.push_back(ws.tubeAssembly().member(tId)->activeShape());
    const auto combStep = Model::StepPartExporter::exportShapesToBytes(combinedShapes);
    assert(combStep.ok && combStep.exportedBodyCount == 2);
    assert(combStep.totalVolumeMm3 > expectedPlateVol + 10000.0);
    assert(combStep.stepBytes.contains("MANIFOLD_SOLID_BREP"));

    // In-memory FlatPlateDxfExporter
    QByteArray dxfBytesOut;
    const auto dxfRes = Model::FlatPlateDxfExporter::exportPartToDxfBytes(part, -1, &dxfBytesOut);
    assert(dxfRes.success);
    assert(std::abs(dxfRes.thicknessMm - 6.0) <= 1e-4);
    assert(dxfRes.outerEntityCount == 4);
    assert(dxfRes.holeLoopCount == 1);
    assert(!dxfRes.dxfBytes.isEmpty() && dxfRes.dxfBytes == dxfBytesOut);
    assert(dxfRes.dxfBytes.contains("AC1009"));
    assert(dxfRes.dxfBytes.contains("CIRCLE"));

    // VerifierLoop expectFlatPlate=true runs completely in-memory
    Workspace::VerifyOptions vopts;
    vopts.expectFlatPlate = true;
    const auto vrep = Workspace::VerifierLoop::evaluateWorkspace(ws, vopts);
    assert(vrep.flatPlateValid && std::abs(vrep.flatPlateThicknessMm - 6.0) <= 1e-4);

    // CadContextSnapshot includeOrthoQuadPngBase64=true (with empty disk path -> 0 disk files!)
    Workspace::SnapshotCaptureOptions sopts;
    sopts.includeOrthoQuadPngBase64 = true;
    const auto snap = Workspace::CadContextSnapshotBuilder::capture(ws, sopts);
    const QString b64 = snap.visualSensors.value(QStringLiteral("orthoQuadSheetPngBase64")).toString();
    assert(!b64.isEmpty());
    assert(!snap.visualSensors.contains(QStringLiteral("orthoQuadSheetPng")));
    const QByteArray rawPng = QByteArray::fromBase64(b64.toLatin1());
    assert(rawPng.size() > 1024);
    assert(rawPng.startsWith("\x89PNG\r\n\x1a\n"));

    Workspace::CpuOrthoRenderReport verifyRep;
    verifyRep.pngBytes = rawPng;
    int pngW = 0, pngH = 0, nonBg = 0;
    assert(verifyRep.verifyDecodedPng(&pngW, &pngH, &nonBg));
    assert(pngW == 1024 && pngH == 1024 && nonBg > 500);
}

} // namespace

int main()
{
    testScanBvhSingleVsMultiThreadAndShmNegative();
    testSlvsLinearArena1000IterationsAndFatalRecovery();
    testFlightRecorderThreadlessSyncFlush();
    testInMemoryStepDxfAndSnapshotBase64();
    std::cout << "All WebP0PortabilityAndArenaTest assertions PASSED!\n";
    return 0;
}
