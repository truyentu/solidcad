// tests/Unit/test_scan_prep_tools.cpp
// Headless TDD for all 6 interactive Scan & Prep tools via CommandRegistry + InteractionCoordinator + QUndoStack.

#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanPrepOps.h>
#include <scan/ScanPrepTools.h>
#include <scan/ScanToolState.h>

#include <QCoreApplication>
#include <QUndoStack>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

namespace {

using namespace TubeCAD::App;
using namespace TubeCAD::Scan;

constexpr double kPi = 3.14159265358979323846;

void pushTri(std::vector<float>& v, const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c)
{
    v.insert(v.end(), {float(a.x()), float(a.y()), float(a.z()),
                       float(b.x()), float(b.y()), float(b.z()),
                       float(c.x()), float(c.y()), float(c.z())});
}

void appendBox(std::vector<float>& verts, const Eigen::Vector3d& lo, const Eigen::Vector3d& hi)
{
    const Eigen::Vector3d p[8] = {
        {lo.x(), lo.y(), lo.z()}, {hi.x(), lo.y(), lo.z()}, {hi.x(), hi.y(), lo.z()}, {lo.x(), hi.y(), lo.z()},
        {lo.x(), lo.y(), hi.z()}, {hi.x(), lo.y(), hi.z()}, {hi.x(), hi.y(), hi.z()}, {lo.x(), hi.y(), hi.z()}
    };
    const int f[12][3] = {
        {0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
        {2, 3, 7}, {2, 7, 6}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}
    };
    for (const auto& t : f) pushTri(verts, p[t[0]], p[t[1]], p[t[2]]);
}

void appendCylinder(std::vector<float>& verts, double r, double z0, double z1, int nRad, int nH)
{
    auto pt = [&](int i, int j) {
        const double a = 2.0 * kPi * double(i % nRad) / double(nRad);
        const double z = z0 + (z1 - z0) * double(j) / double(nH);
        return Eigen::Vector3d(r * std::cos(a), r * std::sin(a), z);
    };
    for (int j = 0; j < nH; ++j) {
        for (int i = 0; i < nRad; ++i) {
            pushTri(verts, pt(i, j), pt(i + 1, j), pt(i + 1, j + 1));
            pushTri(verts, pt(i, j), pt(i + 1, j + 1), pt(i, j + 1));
        }
    }
    const Eigen::Vector3d bot(0.0, 0.0, z0), top(0.0, 0.0, z1);
    for (int i = 0; i < nRad; ++i) {
        pushTri(verts, bot, pt(i + 1, 0), pt(i, 0));
        pushTri(verts, top, pt(i, nH), pt(i + 1, nH));
    }
}

void appendSubdividedBox(std::vector<float>& verts, const Eigen::Matrix3d& rot, const Eigen::Vector3d& tr,
                         const Eigen::Vector3d& lo, const Eigen::Vector3d& hi, int segs)
{
    auto emitFace = [&](const Eigen::Vector3d& o, const Eigen::Vector3d& du, const Eigen::Vector3d& dv) {
        for (int i = 0; i < segs; ++i) {
            const double u0 = double(i) / segs, u1 = double(i + 1) / segs;
            for (int j = 0; j < segs; ++j) {
                const double v0 = double(j) / segs, v1 = double(j + 1) / segs;
                const Eigen::Vector3d a = rot * (o + u0 * du + v0 * dv) + tr;
                const Eigen::Vector3d b = rot * (o + u1 * du + v0 * dv) + tr;
                const Eigen::Vector3d c = rot * (o + u1 * du + v1 * dv) + tr;
                const Eigen::Vector3d d = rot * (o + u0 * du + v1 * dv) + tr;
                pushTri(verts, a, b, c);
                pushTri(verts, a, c, d);
            }
        }
    };
    const Eigen::Vector3d dx(hi.x() - lo.x(), 0, 0), dy(0, hi.y() - lo.y(), 0), dz(0, 0, hi.z() - lo.z());
    emitFace(lo, dy, dx); emitFace(lo + dz, dx, dy);
    emitFace(lo, dx, dz); emitFace(lo + dy, dz, dx);
    emitFace(lo, dz, dy); emitFace(lo + dx, dy, dz);
}

std::shared_ptr<const ImmutableRawMesh> buildMainWithNoiseIslands()
{
    std::vector<float> verts;
    appendCylinder(verts, 50.0, 0.0, 200.0, 32, 14);
    appendBox(verts, {140.0, 0.0, 10.0}, {145.0, 5.0, 15.0});
    appendBox(verts, {-145.0, 20.0, 50.0}, {-140.0, 25.0, 55.0});
    appendBox(verts, {0.0, 150.0, 90.0}, {5.0, 155.0, 95.0});
    return ImmutableRawMesh::fromTriangleSoup(verts, {});
}

std::shared_ptr<const ImmutableRawMesh> buildRotatedSymmetricFrame(const Eigen::Matrix3d& rot, const Eigen::Vector3d& tr)
{
    std::vector<float> verts;
    appendSubdividedBox(verts, rot, tr, {-300.0, -180.0, 0.0}, {420.0, -140.0, 40.0}, 4);
    appendSubdividedBox(verts, rot, tr, {-300.0,  140.0, 0.0}, {420.0,  180.0, 40.0}, 4);
    appendSubdividedBox(verts, rot, tr, {-260.0, -175.0, 40.0}, {-210.0, -145.0, 260.0}, 3);
    appendSubdividedBox(verts, rot, tr, {-260.0,  145.0, 40.0}, {-210.0,  175.0, 260.0}, 3);
    appendSubdividedBox(verts, rot, tr, {280.0, -195.0, 40.0}, {340.0, -135.0, 170.0}, 3);
    appendSubdividedBox(verts, rot, tr, {280.0,  135.0, 40.0}, {340.0,  195.0, 170.0}, 3);
    appendSubdividedBox(verts, rot, tr, {360.0, -140.0, 10.0}, {400.0,  140.0, 35.0}, 3);
    appendSubdividedBox(verts, rot, tr, {-250.0, -145.0, 220.0}, {-220.0, 145.0, 255.0}, 3);
    return ImmutableRawMesh::fromTriangleSoup(verts, {});
}

void registerAllScanTools(CommandRegistry& registry, const std::shared_ptr<ScanSessionState>& state)
{
    registry.registerTool([state]() { return std::make_unique<CaliperScaleTool>(state); });
    registry.registerTool([state]() { return std::make_unique<CropBoxTool>(state); });
    registry.registerTool([state]() { return std::make_unique<CleanIslandsTool>(state); });
    registry.registerTool([state]() { return std::make_unique<Align321Tool>(state); });
    registry.registerTool([state]() { return std::make_unique<SymmetryPlaneTool>(state); });
    registry.registerTool([state]() { return std::make_unique<Measure3DTool>(state); });
}

void testPrepTools()
{
    std::cout << "[1/3] Testing CaliperScaleTool, CropBoxTool & CleanIslandsTool + Undo/Redo...\n";
    auto raw = buildMainWithNoiseIslands();
    assert(raw != nullptr);
    const uint64_t digest0 = raw->contentDigest64();
    auto bvh = ScanBvh::build(raw);

    auto state = std::make_shared<ScanSessionState>();
    state->resetForNewMesh(raw);
    state->bvh = bvh;
    int displayUpdates = 0;
    state->onDisplayChanged = [&displayUpdates]() { ++displayUpdates; };

    CommandRegistry reg;
    registerAllScanTools(reg, state);
    QUndoStack undoStack;
    InteractionCoordinator coord(reg, &undoStack);

    // 1. CaliperScaleTool -> scale 2.0 + Undo + Redo
    assert(coord.activateTool(QStringLiteral("scan.caliper")));
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 0.0, 0.0, 0.0, {}});
    assert(!coord.requestCommit()); // 1 point picked: waiting for second point
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 50.0, 0.0, 0.0, {}});
    coord.handlePropertyChanged(QStringLiteral("realDist"), 100.0);
    assert(coord.requestCommit());
    assert(std::abs(state->transform.scale - 2.0) <= 1e-6 && displayUpdates == 1);
    assert(coord.undo() && std::abs(state->transform.scale - 1.0) <= 1e-9);
    assert(coord.redo() && std::abs(state->transform.scale - 2.0) <= 1e-6);
    assert(coord.undo() && std::abs(state->transform.scale - 1.0) <= 1e-9);

    // 2. CropBoxTool -> custom bounds + filtered LOD strictly inside + Undo
    assert(coord.activateTool(QStringLiteral("scan.crop_box")));
    coord.handlePropertyChanged(QStringLiteral("minX"), -60.0);
    coord.handlePropertyChanged(QStringLiteral("maxX"), 60.0);
    coord.handlePropertyChanged(QStringLiteral("minY"), -60.0);
    coord.handlePropertyChanged(QStringLiteral("maxY"), 60.0);
    coord.handlePropertyChanged(QStringLiteral("minZ"), 40.0);
    coord.handlePropertyChanged(QStringLiteral("maxZ"), 160.0);
    assert(coord.requestCommit());
    assert(state->cropActive && state->cropBox.valid);
    const DisplayLodMesh cropped = buildFilteredLod(*raw, bvh.get(), &state->cropBox, nullptr, 400000U);
    assert(cropped.lodTriangleCount > 0ULL && cropped.lodTriangleCount < raw->triangleCount());
    for (size_t i = 0; i < cropped.vertices.size(); i += 3) {
        assert(cropped.vertices[i + 0] >= state->cropBox.min[0] - 1e-4f && cropped.vertices[i + 0] <= state->cropBox.max[0] + 1e-4f);
        assert(cropped.vertices[i + 1] >= state->cropBox.min[1] - 1e-4f && cropped.vertices[i + 1] <= state->cropBox.max[1] + 1e-4f);
        assert(cropped.vertices[i + 2] >= state->cropBox.min[2] - 1e-4f && cropped.vertices[i + 2] <= state->cropBox.max[2] + 1e-4f);
    }
    assert(coord.undo() && !state->cropActive);

    // 2b. CropBoxTool operates in World mm coordinates after 1000x metric scale
    std::vector<float> meterVerts;
    appendBox(meterVerts, {0.0, 0.0, 0.0}, {1.0, 1.0, 1.0});
    auto meterRaw = ImmutableRawMesh::fromTriangleSoup(meterVerts, {});
    auto meterState = std::make_shared<ScanSessionState>();
    meterState->resetForNewMesh(meterRaw);
    meterState->transform.scale = 1000.0;
    CommandRegistry meterReg;
    registerAllScanTools(meterReg, meterState);
    QUndoStack meterUndo;
    InteractionCoordinator meterCoord(meterReg, &meterUndo);
    assert(meterCoord.activateTool(QStringLiteral("scan.crop_box")));
    const auto cropSchema = meterCoord.activeTool()->propertySchema();
    const auto* minXField = std::get_if<NumericExprField>(cropSchema.findFieldByKey(QStringLiteral("minX")));
    assert(minXField != nullptr && std::abs(minXField->defaultVal - 150.0) <= 1e-2);
    meterCoord.handlePropertyChanged(QStringLiteral("minX"), 200.0);
    meterCoord.handlePropertyChanged(QStringLiteral("maxX"), 800.0);
    meterCoord.handlePropertyChanged(QStringLiteral("minY"), 200.0);
    meterCoord.handlePropertyChanged(QStringLiteral("maxY"), 800.0);
    meterCoord.handlePropertyChanged(QStringLiteral("minZ"), 200.0);
    meterCoord.handlePropertyChanged(QStringLiteral("maxZ"), 800.0);
    assert(meterCoord.requestCommit());
    assert(meterState->cropActive && meterState->cropBox.valid);
    assert(std::abs(meterState->cropBox.min[0] - 0.2f) <= 1e-4f && std::abs(meterState->cropBox.max[0] - 0.8f) <= 1e-4f);

    // 3. CleanIslandsTool -> hides 3 detached boxes + Undo restores empty flags
    assert(coord.activateTool(QStringLiteral("scan.clean_islands")));
    coord.handlePropertyChanged(QStringLiteral("minRatioPct"), 0.5);
    coord.handlePropertyChanged(QStringLiteral("minTris"), 500.0);
    assert(coord.requestCommit());
    assert(state->hiddenIslandCount == 3ULL && state->hiddenTriangleCount == 36ULL);
    assert(state->hiddenTriangleFlags.size() == raw->triangleCount());
    assert(coord.undo() && state->hiddenTriangleFlags.empty() && state->hiddenIslandCount == 0ULL);
    assert(coord.redo() && state->hiddenIslandCount == 3ULL);
    assert(raw->contentDigest64() == digest0 && ImmutableRawMesh::computeDigest64(raw->vertices()) == digest0);
    std::cout << "  PASS: Caliper, CropBox & CleanIslands verified.\n";
}

void testAlignAndSymmetryTools()
{
    std::cout << "[2/3] Testing Align321Tool & SymmetryPlaneTool (ICP + PartDocument Undo/Redo)...\n";
    const Eigen::Matrix3d rot =
        (Eigen::AngleAxisd(21.0 * kPi / 180.0, Eigen::Vector3d::UnitZ()) *
         Eigen::AngleAxisd(-14.0 * kPi / 180.0, Eigen::Vector3d::UnitY()) *
         Eigen::AngleAxisd(27.0 * kPi / 180.0, Eigen::Vector3d::UnitX())).toRotationMatrix();
    const Eigen::Vector3d trans(210.0, -150.0, 80.0);
    auto raw = buildRotatedSymmetricFrame(rot, trans);
    const uint64_t digest0 = raw->contentDigest64();
    auto bvh = ScanBvh::build(raw);

    TubeCAD::Model::PartDocument doc;
    assert(doc.referencePlanes().size() == 3ULL);

    auto state = std::make_shared<ScanSessionState>();
    state->resetForNewMesh(raw);
    state->bvh = bvh;
    state->partDocument = &doc;
    int planeCallbackCount = 0;
    state->onReferencePlaneCreated = [&planeCallbackCount](const QString&, const TubeCAD::Geometry::Plane&) { ++planeCallbackCount; };

    CommandRegistry reg;
    registerAllScanTools(reg, state);
    QUndoStack undoStack;
    InteractionCoordinator coord(reg, &undoStack);

    // 4. Align321Tool -> verify pick slot & pick sync, reject Primary == Secondary (ERR_PARALLEL_AXES), then commit Y-Up / X-Fwd + Undo
    assert(coord.activateTool(QStringLiteral("scan.align_321")));
    assert(coord.activeTool()->propertySchema().pickSlotCount() == 1);
    const Eigen::Vector3d sampleWorld = rot * Eigen::Vector3d(0.0, -160.0, 40.0) + trans;
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, sampleWorld.x(), sampleWorld.y(), sampleWorld.z(), {}});
    const auto* alignMetrics = dynamic_cast<const IScanToolMetrics*>(coord.activeTool());
    assert(alignMetrics != nullptr && alignMetrics->livePickCount() == 1);
    const auto synced = alignMetrics->syncedCardProperties();
    bool sawOx = false, sawPrimaryCustom = false;
    for (const auto& [k, v] : synced) {
        if (k == QLatin1String("ox")) sawOx = (std::abs(std::get<double>(v) - std::round(sampleWorld.x() * 100.0) / 100.0) <= 1e-6);
        if (k == QLatin1String("primary")) sawPrimaryCustom = (std::get<int>(v) == 3);
    }
    assert(sawOx && sawPrimaryCustom);
    coord.handlePropertyChanged(QStringLiteral("primary"), 0);   // Z
    coord.handlePropertyChanged(QStringLiteral("secondary"), 2); // Z (parallel!)
    assert(!coord.requestCommit());
    assert(coord.activeTool() != nullptr);
    assert(!coord.lastValidation().valid && !coord.lastValidation().diagnostics.empty());
    assert(coord.lastValidation().diagnostics[0].code == QLatin1String("ERR_PARALLEL_AXES"));

    coord.handlePropertyChanged(QStringLiteral("primary"), 1);   // Y-Up
    coord.handlePropertyChanged(QStringLiteral("secondary"), 0); // X-Fwd
    coord.handlePropertyChanged(QStringLiteral("ox"), 10.0);
    coord.handlePropertyChanged(QStringLiteral("oy"), 20.0);
    coord.handlePropertyChanged(QStringLiteral("oz"), 30.0);
    assert(coord.requestCommit());
    const Eigen::Matrix3d R = state->transform.alignmentMatrix.block<3, 3>(0, 0);
    assert((R.transpose() * R - Eigen::Matrix3d::Identity()).cwiseAbs().maxCoeff() <= 1e-12);
    assert(std::abs(R.determinant() - 1.0) <= 1e-12);
    assert(state->transform.rawToWorld({10.0, 20.0, 30.0}).norm() <= 1e-9);
    assert((R * Eigen::Vector3d::UnitY() - Eigen::Vector3d::UnitZ()).norm() <= 1e-9);
    assert(coord.undo() && state->transform.isIdentity());

    // 5. SymmetryPlaneTool -> ICP refinement adds ReferencePlane <= 0.1 deg, Undo removes, Redo restores
    assert(coord.activateTool(QStringLiteral("scan.symmetry_plane")));
    const Eigen::Vector3d pL = rot * Eigen::Vector3d(-12.0, -154.0, 22.0) + trans;
    const Eigen::Vector3d pR = rot * Eigen::Vector3d( 14.0,  166.0, 15.0) + trans;
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, pL.x(), pL.y(), pL.z(), {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, pR.x(), pR.y(), pR.z(), {}});
    coord.handlePropertyChanged(QStringLiteral("useIcp"), true);
    assert(coord.requestCommit());
    assert(planeCallbackCount == 1 && doc.referencePlanes().size() == 4ULL);

    const auto* rp = doc.referencePlaneByName(QStringLiteral("SymmetryPlane"));
    assert(rp != nullptr);
    const Eigen::Vector3d trueN = (rot * Eigen::Vector3d::UnitY()).normalized();
    const Eigen::Vector3d fitN(rp->plane.normal().x(), rp->plane.normal().y(), rp->plane.normal().z());
    const double angErrDeg = std::acos(std::clamp(std::abs(fitN.normalized().dot(trueN)), 0.0, 1.0)) * (180.0 / kPi);
    const Eigen::Vector3d fitO(rp->plane.origin().x(), rp->plane.origin().y(), rp->plane.origin().z());
    const double offErrMm = std::abs((fitO - trans).dot(trueN));
    assert(angErrDeg <= 0.1 && offErrMm <= 0.05);

    assert(coord.undo() && doc.referencePlanes().size() == 3ULL && doc.referencePlaneByName(QStringLiteral("SymmetryPlane")) == nullptr);
    assert(coord.redo() && doc.referencePlanes().size() == 4ULL && doc.referencePlaneByName(QStringLiteral("SymmetryPlane")) != nullptr);

    // 5b. SymmetryPlaneTool -> manual offsetX after 2 picks overrides picked pair (never silently ignored)
    assert(coord.activateTool(QStringLiteral("scan.symmetry_plane")));
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, -100.0, 0.0, 0.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 100.0, 0.0, 0.0, {}});
    coord.handlePropertyChanged(QStringLiteral("offsetX"), 42.5);
    coord.handlePropertyChanged(QStringLiteral("useIcp"), false);
    const auto* symMetrics = dynamic_cast<const IScanToolMetrics*>(coord.activeTool());
    assert(symMetrics != nullptr && symMetrics->livePickCount() == 0);
    assert(coord.requestCommit());
    const auto* rpManual = doc.referencePlaneByName(QStringLiteral("SymmetryPlane_2"));
    assert(rpManual != nullptr && std::abs(rpManual->plane.origin().x() - 42.5) <= 1e-6);
    assert(coord.undo());

    assert(raw->contentDigest64() == digest0 && ImmutableRawMesh::computeDigest64(raw->vertices()) == digest0);
    std::cout << "  PASS: Align321 & SymmetryPlane ICP (angErr=" << angErrDeg << " deg) verified.\n";
}

void testMeasure3DTool()
{
    std::cout << "[3/3] Testing Measure3DTool distance, angle & 3-point radius live metrics...\n";
    auto state = std::make_shared<ScanSessionState>();
    CommandRegistry reg;
    registerAllScanTools(reg, state);
    QUndoStack undoStack;
    InteractionCoordinator coord(reg, &undoStack);

    assert(coord.activateTool(QStringLiteral("scan.measure")));
    auto* metrics = dynamic_cast<IScanToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr);

    // Distance mode: (0,0,0) -> (3,4,12) = 13.000 mm
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 0.0, 0.0, 0.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 3.0, 4.0, 12.0, {}});
    assert(metrics->liveMetricText().contains(QStringLiteral("13.000")));

    // Angle mode: 90.00 deg
    coord.handlePropertyChanged(QStringLiteral("mode"), 1);
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 10.0, 0.0, 0.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 0.0, 0.0, 0.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 0.0, 10.0, 0.0, {}});
    assert(metrics->liveMetricText().contains(QStringLiteral("90.00")));

    // 3-Pt Radius mode: R = 25.000, D = 50.000
    coord.handlePropertyChanged(QStringLiteral("mode"), 2);
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 25.0, 0.0, 0.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 0.0, 25.0, 0.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, -25.0, 0.0, 0.0, {}});
    assert(metrics->liveMetricText().contains(QStringLiteral("25.000")));
    assert(metrics->liveMetricText().contains(QStringLiteral("50.000")));

    // Collinear points -> warning
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 0.0, 0.0, 0.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 5.0, 5.0, 0.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 10.0, 10.0, 0.0, {}});
    assert(coord.activeTool()->validate().hasWarnings());
    std::cout << "  PASS: Measure3DTool live distance / angle / 3-pt circle verified.\n";
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    testPrepTools();
    testAlignAndSymmetryTools();
    testMeasure3DTool();
    std::cout << "ALL ScanPrepToolsTest CHECKS PASSED!\n";
    return 0;
}
