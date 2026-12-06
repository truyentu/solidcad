// tests/Unit/test_scan_datum_tools.cpp
// Headless TDD for all 6 Tab-2 STL Datum/Fit/Slice tools via CommandRegistry + InteractionCoordinator + QUndoStack.

#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <scan/ScanDatumTools.h>
#include <scan/ScanToolState.h>

#include <QCoreApplication>
#include <QUndoStack>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <map>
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

void appendPlaneGrid(std::vector<float>& verts, const Eigen::Vector3d& origin,
                     const Eigen::Vector3d& u, const Eigen::Vector3d& v,
                     double halfExtent, int segs)
{
    for (int i = 0; i < segs; ++i) {
        const double s0 = -halfExtent + (2.0 * halfExtent * i) / segs;
        const double s1 = -halfExtent + (2.0 * halfExtent * (i + 1)) / segs;
        for (int j = 0; j < segs; ++j) {
            const double t0 = -halfExtent + (2.0 * halfExtent * j) / segs;
            const double t1 = -halfExtent + (2.0 * halfExtent * (j + 1)) / segs;
            const Eigen::Vector3d a = origin + s0 * u + t0 * v;
            const Eigen::Vector3d b = origin + s1 * u + t0 * v;
            const Eigen::Vector3d c = origin + s1 * u + t1 * v;
            const Eigen::Vector3d d = origin + s0 * u + t1 * v;
            pushTri(verts, a, b, c);
            pushTri(verts, a, c, d);
        }
    }
}

void appendCylinderShell(std::vector<float>& verts, const Eigen::Vector3d& center,
                         const Eigen::Matrix3d& rot, double r, double h0, double h1,
                         int nRad, int nH, double arcRad = 2.0 * kPi)
{
    const bool full = (arcRad >= 2.0 * kPi - 1e-6);
    auto pt = [&](int i, int j) -> Eigen::Vector3d {
        const double a = full ? (2.0 * kPi * double(i % nRad) / double(nRad))
                              : (arcRad * double(i) / double(nRad));
        const double z = h0 + (h1 - h0) * double(j) / double(nH);
        return center + rot * Eigen::Vector3d(r * std::cos(a), r * std::sin(a), z);
    };
    for (int j = 0; j < nH; ++j) {
        for (int i = 0; i < nRad; ++i) {
            pushTri(verts, pt(i, j), pt(i + 1, j), pt(i + 1, j + 1));
            pushTri(verts, pt(i, j), pt(i + 1, j + 1), pt(i, j + 1));
        }
    }
}

void appendSphereMesh(std::vector<float>& verts, const Eigen::Vector3d& center, double r, int nLat, int nLon)
{
    auto sp = [&](int iLat, int iLon) -> Eigen::Vector3d {
        const double phi = kPi * double(iLat) / double(nLat);
        const double theta = 2.0 * kPi * double(iLon % nLon) / double(nLon);
        return center + Eigen::Vector3d(r * std::sin(phi) * std::cos(theta),
                                        r * std::sin(phi) * std::sin(theta),
                                        r * std::cos(phi));
    };
    for (int i = 0; i < nLat; ++i) {
        for (int j = 0; j < nLon; ++j) {
            if (i > 0) pushTri(verts, sp(i, j), sp(i + 1, j), sp(i, j + 1));
            if (i + 1 < nLat) pushTri(verts, sp(i + 1, j), sp(i + 1, j + 1), sp(i, j + 1));
        }
    }
}

void registerAllDatumTools(CommandRegistry& reg, const std::shared_ptr<ScanSessionState>& st)
{
    reg.registerTool([st]() { return std::make_unique<FitPlaneTool>(st); });
    reg.registerTool([st]() { return std::make_unique<FitCylinderTool>(st); });
    reg.registerTool([st]() { return std::make_unique<StudBoltTool>(st); });
    reg.registerTool([st]() { return std::make_unique<SphereTargetTool>(st); });
    reg.registerTool([st]() { return std::make_unique<ConstructPlaneTool>(st); });
    reg.registerTool([st]() { return std::make_unique<LiveSectionTool>(st); });
}

struct RecordedAxis {
    QString name;
    QString kind;
    Eigen::Vector3d origin;
    Eigen::Vector3d dir;
    double radiusMm = 0.0;
};

void wireAxisRecorder(ScanSessionState& state, std::map<int, RecordedAxis>& axes, int& nextId)
{
    state.onDatumAxisAdded = [&axes, &nextId](const QString& name, const Eigen::Vector3d& origin,
                                              const Eigen::Vector3d& dir, double radiusMm, const QString& kind) -> int {
        const int id = nextId++;
        axes[id] = RecordedAxis{name, kind, origin, dir, radiusMm};
        return id;
    };
    state.onDatumAxisRemoved = [&axes](int id) { axes.erase(id); };
}

void testFitPlaneTool()
{
    std::cout << "[1/6] Testing FitPlaneTool (Magic Wand + Anti-Bleed + 3-Point + Undo/Redo)...\n";
    const Eigen::Matrix3d rot = (Eigen::AngleAxisd(25.0 * kPi / 180.0, Eigen::Vector3d::UnitX()) *
                                 Eigen::AngleAxisd(-18.0 * kPi / 180.0, Eigen::Vector3d::UnitY())).toRotationMatrix();
    const Eigen::Vector3d trueOrigin(12.0, -8.0, 20.0);
    const Eigen::Vector3d trueU = rot * Eigen::Vector3d::UnitX();
    const Eigen::Vector3d trueV = rot * Eigen::Vector3d::UnitY();
    const Eigen::Vector3d trueN = rot * Eigen::Vector3d::UnitZ();

    std::vector<float> verts;
    appendPlaneGrid(verts, trueOrigin, trueU, trueV, 40.0, 10);
    // Back-wall sheet 2 mm behind with reversed normal to verify camera-facing anti-bleed!
    appendPlaneGrid(verts, trueOrigin - 2.0 * trueN, trueV, trueU, 40.0, 10);
    auto raw = ImmutableRawMesh::fromTriangleSoup(verts, {});
    auto bvh = ScanBvh::build(raw);

    TubeCAD::Model::PartDocument doc;
    assert(doc.referencePlanes().size() == 3ULL);

    auto state = std::make_shared<ScanSessionState>();
    state->resetForNewMesh(raw);
    state->bvh = bvh;
    state->partDocument = &doc;
    int planesChangedCount = 0;
    state->onReferencePlanesChanged = [&planesChangedCount]() { ++planesChangedCount; };

    CommandRegistry reg;
    registerAllDatumTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);

    assert(coord.activateTool(QStringLiteral("datum.fit_plane")));
    state->lastCameraOriginRaw = trueOrigin + 150.0 * trueN;
    state->lastCameraDirRaw = -trueN;
    state->lastPickedTriangle = 0U;
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, trueOrigin.x(), trueOrigin.y(), trueOrigin.z(), {}});

    const auto* metrics = dynamic_cast<const IScanToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr && metrics->liveMetricText().contains(QStringLiteral("RMS:")));
    assert(coord.requestCommit());
    assert(doc.referencePlanes().size() == 4ULL);
    assert(state->lastFittedPlane.has_value());

    const auto* rp = doc.referencePlaneByName(QStringLiteral("Fitted Plane 1"));
    assert(rp != nullptr);
    const Eigen::Vector3d fitN(rp->plane.normal().x(), rp->plane.normal().y(), rp->plane.normal().z());
    const double angDeg = std::acos(std::clamp(std::abs(fitN.normalized().dot(trueN)), 0.0, 1.0)) * (180.0 / kPi);
    const Eigen::Vector3d fitO(rp->plane.origin().x(), rp->plane.origin().y(), rp->plane.origin().z());
    assert(angDeg <= 0.05 && std::abs((fitO - trueOrigin).dot(trueN)) <= 0.05);

    assert(coord.undo() && doc.referencePlanes().size() == 3ULL && !state->lastFittedPlane.has_value());
    assert(coord.redo() && doc.referencePlanes().size() == 4ULL && state->lastFittedPlane.has_value());
    assert(planesChangedCount >= 2);

    // 3-Point mode quick check
    assert(coord.activateTool(QStringLiteral("datum.fit_plane")));
    coord.handlePropertyChanged(QStringLiteral("mode"), 2);
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 0.0, 0.0, 10.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 20.0, 0.0, 10.0, {}});
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 0.0, 20.0, 10.0, {}});
    assert(coord.requestCommit() && doc.referencePlanes().size() == 5ULL);
    assert(coord.undo() && doc.referencePlanes().size() == 4ULL);
    std::cout << "  PASS: FitPlaneTool verified (angErr=" << angDeg << " deg).\n";
}

void testFitCylinderTool()
{
    std::cout << "[2/6] Testing FitCylinderTool (OD 48.3 + Low-Arc Warning + Undo/Redo)...\n";
    const Eigen::Matrix3d rot = Eigen::AngleAxisd(30.0 * kPi / 180.0, Eigen::Vector3d::UnitY()).toRotationMatrix();
    const Eigen::Vector3d center(5.0, -10.0, 15.0);
    const Eigen::Vector3d trueAxis = (rot * Eigen::Vector3d::UnitZ()).normalized();

    std::vector<float> verts;
    appendCylinderShell(verts, center, rot, 24.15, -60.0, 60.0, 48, 12);
    auto raw = ImmutableRawMesh::fromTriangleSoup(verts, {});
    auto bvh = ScanBvh::build(raw);

    auto state = std::make_shared<ScanSessionState>();
    state->resetForNewMesh(raw);
    state->bvh = bvh;
    std::map<int, RecordedAxis> axes;
    int nextId = 1;
    wireAxisRecorder(*state, axes, nextId);

    CommandRegistry reg;
    registerAllDatumTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);

    assert(coord.activateTool(QStringLiteral("datum.fit_cylinder")));
    coord.handlePropertyChanged(QStringLiteral("search_r"), 80.0);
    const Eigen::Vector3d hitPt = center + rot * Eigen::Vector3d(24.15, 0.0, 0.0);
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, hitPt.x(), hitPt.y(), hitPt.z(), {}});

    assert(coord.requestCommit() && axes.size() == 1ULL);
    const RecordedAxis& ax = axes.begin()->second;
    assert(ax.kind == QLatin1String("cylinder"));
    assert(std::abs(ax.radiusMm * 2.0 - 48.3) <= 0.2);
    const double angDeg = std::acos(std::clamp(std::abs(ax.dir.normalized().dot(trueAxis)), 0.0, 1.0)) * (180.0 / kPi);
    assert(angDeg <= 0.5);

    assert(coord.undo() && axes.empty());
    assert(coord.redo() && axes.size() == 1ULL);

    // Partial < 60 deg arc triggers DiagnosticSeverity::Warning
    std::vector<float> arcVerts;
    appendCylinderShell(arcVerts, Eigen::Vector3d::Zero(), Eigen::Matrix3d::Identity(), 24.15, -40.0, 40.0, 12, 8, 40.0 * kPi / 180.0);
    auto arcRaw = ImmutableRawMesh::fromTriangleSoup(arcVerts, {});
    auto arcBvh = ScanBvh::build(arcRaw);
    state->resetForNewMesh(arcRaw);
    state->bvh = arcBvh;
    assert(coord.activateTool(QStringLiteral("datum.fit_cylinder")));
    coord.handlePropertyChanged(QStringLiteral("search_r"), 80.0);
    coord.handlePropertyChanged(QStringLiteral("lock_d"), 48.3);
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, 24.15, 0.0, 0.0, {}});
    const auto* m = dynamic_cast<const IScanToolMetrics*>(coord.activeTool());
    assert(m != nullptr && m->liveMetricSeverity() == DiagnosticSeverity::Warning);
    assert(coord.activeTool()->validate().hasWarnings());
    std::cout << "  PASS: FitCylinderTool verified (OD=" << ax.radiusMm * 2.0 << " mm).\n";
}

void testStudBoltTool()
{
    std::cout << "[3/6] Testing StudBoltTool (1-Click M10 Stud + Undo/Redo)...\n";
    const Eigen::Matrix3d rot = Eigen::AngleAxisd(18.0 * kPi / 180.0, Eigen::Vector3d::UnitX()).toRotationMatrix();
    const Eigen::Vector3d baseOrigin(20.0, 10.0, -5.0);
    const Eigen::Vector3d u = rot * Eigen::Vector3d::UnitX();
    const Eigen::Vector3d v = rot * Eigen::Vector3d::UnitY();
    const Eigen::Vector3d n = rot * Eigen::Vector3d::UnitZ();

    std::vector<float> verts;
    appendPlaneGrid(verts, baseOrigin, u, v, 30.0, 14);
    appendCylinderShell(verts, baseOrigin, rot, 5.0, 0.0, 22.0, 32, 10);
    auto raw = ImmutableRawMesh::fromTriangleSoup(verts, {});
    auto bvh = ScanBvh::build(raw);

    auto state = std::make_shared<ScanSessionState>();
    state->resetForNewMesh(raw);
    state->bvh = bvh;
    std::map<int, RecordedAxis> axes;
    int nextId = 1;
    wireAxisRecorder(*state, axes, nextId);

    CommandRegistry reg;
    registerAllDatumTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);

    assert(coord.activateTool(QStringLiteral("datum.stud_bolt")));
    const Eigen::Vector3d clickPt = baseOrigin + 5.0 * u + 10.0 * n;
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, clickPt.x(), clickPt.y(), clickPt.z(), {}});

    const auto* m = dynamic_cast<const IScanToolMetrics*>(coord.activeTool());
    assert(m != nullptr && m->liveMetricText().contains(QStringLiteral("M10")));
    assert(coord.requestCommit() && axes.size() == 1ULL);
    const RecordedAxis& ax = axes.begin()->second;
    assert(ax.kind == QLatin1String("stud") && ax.name.contains(QStringLiteral("M10")));
    assert((ax.origin - baseOrigin).norm() <= 0.15);

    assert(coord.undo() && axes.empty());
    assert(coord.redo() && axes.size() == 1ULL);
    std::cout << "  PASS: StudBoltTool verified (baseErr=" << (ax.origin - baseOrigin).norm() << " mm).\n";
}

void testSphereTargetTool()
{
    std::cout << "[4/6] Testing SphereTargetTool (R=12.5 Calibration Sphere + Undo/Redo)...\n";
    const Eigen::Vector3d trueCenter(15.0, -25.0, 30.0);
    std::vector<float> verts;
    appendSphereMesh(verts, trueCenter, 12.5, 16, 32);
    auto raw = ImmutableRawMesh::fromTriangleSoup(verts, {});
    auto bvh = ScanBvh::build(raw);

    auto state = std::make_shared<ScanSessionState>();
    state->resetForNewMesh(raw);
    state->bvh = bvh;
    std::map<int, RecordedAxis> axes;
    int nextId = 1;
    wireAxisRecorder(*state, axes, nextId);

    CommandRegistry reg;
    registerAllDatumTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);

    assert(coord.activateTool(QStringLiteral("datum.sphere_target")));
    coord.handlePropertyChanged(QStringLiteral("search_r"), 30.0);
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, trueCenter.x() + 12.5, trueCenter.y(), trueCenter.z(), {}});
    assert(coord.requestCommit() && axes.size() == 1ULL);
    const RecordedAxis& sp = axes.begin()->second;
    assert(sp.kind == QLatin1String("sphere"));
    assert(std::abs(sp.radiusMm - 12.5) <= 0.1 && (sp.origin - trueCenter).norm() <= 0.1);

    assert(coord.undo() && axes.empty());
    assert(coord.redo() && axes.size() == 1ULL);
    std::cout << "  PASS: SphereTargetTool verified (R=" << sp.radiusMm << " mm).\n";
}

void testConstructPlaneTool()
{
    std::cout << "[5/6] Testing ConstructPlaneTool (Offset +30, Angle 45 deg, Midplane + Undo/Redo)...\n";
    TubeCAD::Model::PartDocument doc;
    auto state = std::make_shared<ScanSessionState>();
    state->partDocument = &doc;
    state->lastFittedPlane = TubeCAD::Geometry::Plane(
        TubeCAD::Geometry::Point3(0.0, 0.0, 40.0), TubeCAD::Geometry::Vector3(0.0, 0.0, 1.0));

    CommandRegistry reg;
    registerAllDatumTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);

    // Offset +30 mm on XY
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    coord.handlePropertyChanged(QStringLiteral("mode"), 0);
    coord.handlePropertyChanged(QStringLiteral("base"), 0);
    coord.handlePropertyChanged(QStringLiteral("offset"), 30.0);
    assert(coord.requestCommit() && doc.referencePlanes().size() == 4ULL);
    const auto* pOff = doc.referencePlaneByName(QStringLiteral("Offset Plane 1"));
    assert(pOff != nullptr && std::abs(pOff->plane.origin().z() - 30.0) <= 1e-6);
    assert(coord.undo() && doc.referencePlanes().size() == 3ULL);
    assert(coord.redo() && doc.referencePlanes().size() == 4ULL);

    // Angle 45 deg around X-axis on XY
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    coord.handlePropertyChanged(QStringLiteral("mode"), 1);
    coord.handlePropertyChanged(QStringLiteral("base"), 0);
    coord.handlePropertyChanged(QStringLiteral("angle"), 45.0);
    assert(coord.requestCommit() && doc.referencePlanes().size() == 5ULL);
    const auto* pAng = doc.referencePlaneByName(QStringLiteral("Angle Plane 1"));
    assert(pAng != nullptr);
    const Eigen::Vector3d nAng(pAng->plane.normal().x(), pAng->plane.normal().y(), pAng->plane.normal().z());
    const double angleFromZ = std::acos(std::clamp(std::abs(nAng.normalized().z()), 0.0, 1.0)) * (180.0 / kPi);
    assert(std::abs(angleFromZ - 45.0) <= 1e-4 && pAng->plane.origin().distanceTo(TubeCAD::Geometry::Point3::origin()) <= 1e-6);

    // Midplane between XY (Z=0) and lastFittedPlane (Z=40) -> Z=20
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    coord.handlePropertyChanged(QStringLiteral("mode"), 2);
    coord.handlePropertyChanged(QStringLiteral("base"), 0);
    assert(coord.requestCommit() && doc.referencePlanes().size() == 6ULL);
    const auto* pMid = doc.referencePlaneByName(QStringLiteral("Midplane 1"));
    assert(pMid != nullptr && std::abs(pMid->plane.origin().z() - 20.0) <= 1e-6);
    assert(coord.undo() && doc.referencePlanes().size() == 5ULL);
    assert(coord.redo() && doc.referencePlanes().size() == 6ULL);

    // Non-parallel Midplane bisector: z=0 at (0,0,0) and x=0 at (0,0,100) -> exact x + z = 0
    state->lastFittedPlane = TubeCAD::Geometry::Plane(
        TubeCAD::Geometry::Point3(0.0, 0.0, 100.0), TubeCAD::Geometry::Vector3(1.0, 0.0, 0.0));
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    coord.handlePropertyChanged(QStringLiteral("mode"), 2);
    coord.handlePropertyChanged(QStringLiteral("base"), 0);
    assert(coord.requestCommit() && doc.referencePlanes().size() == 7ULL);
    const auto* pBis = doc.referencePlaneByName(QStringLiteral("Midplane 2"));
    assert(pBis != nullptr);
    const Eigen::Vector3d bisO(pBis->plane.origin().x(), pBis->plane.origin().y(), pBis->plane.origin().z());
    const Eigen::Vector3d bisN = Eigen::Vector3d(pBis->plane.normal().x(), pBis->plane.normal().y(), pBis->plane.normal().z()).normalized();
    const Eigen::Vector3d expBisN = Eigen::Vector3d(1.0, 0.0, 1.0).normalized();
    assert(std::abs(std::abs(bisN.dot(expBisN)) - 1.0) <= 1e-9);
    assert(std::abs(bisO.dot(bisN)) <= 1e-9);
    std::cout << "  PASS: ConstructPlaneTool verified (Offset/Angle/Midplane + non-parallel bisector).\n";
}

void testLiveSectionTool()
{
    std::cout << "[6/6] Testing LiveSectionTool (Closed Polylines, Auto-Clip, Cancel Restore, Commit/Undo)...\n";
    std::vector<float> verts;
    appendSphereMesh(verts, Eigen::Vector3d::Zero(), 30.0, 16, 32);
    auto raw = ImmutableRawMesh::fromTriangleSoup(verts, {});
    auto bvh = ScanBvh::build(raw);

    auto state = std::make_shared<ScanSessionState>();
    state->resetForNewMesh(raw);
    state->bvh = bvh;
    int liveCallbacks = 0;
    state->onLiveSectionChanged = [&liveCallbacks]() { ++liveCallbacks; };

    CommandRegistry reg;
    registerAllDatumTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);

    assert(!state->liveSection.active);
    assert(coord.activateTool(QStringLiteral("datum.live_slice")));
    assert(state->liveSection.active && state->liveSection.autoClip);
    assert(!state->liveSection.polylinesWorld.empty() && state->liveSection.segmentCount >= 16ULL);
    const auto& loop = state->liveSection.polylinesWorld.front();
    assert(loop.size() >= 4ULL && (loop.front() - loop.back()).norm() <= 1e-4);
    assert(liveCallbacks >= 1);

    // Cancel restores previous inactive state
    coord.handleEscape();
    assert(!state->liveSection.active && !state->liveSection.autoClip && state->liveSection.polylinesWorld.empty());

    // Re-activate, slide offset, sync property, and Commit with keep_active=true
    assert(coord.activateTool(QStringLiteral("datum.live_slice")));
    coord.handlePropertyChanged(QStringLiteral("offset_slider"), 10.0);
    const auto* metrics = dynamic_cast<const IScanToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr && metrics->liveMetricText().contains(QStringLiteral("polylines")));
    bool syncedOffset = false;
    for (const auto& [k, v] : metrics->syncedCardProperties()) {
        if (k == QLatin1String("offset") && std::abs(std::get<double>(v) - 10.0) <= 1e-6) syncedOffset = true;
    }
    assert(syncedOffset);
    coord.handlePropertyChanged(QStringLiteral("keep_active"), true);
    assert(coord.requestCommit());
    assert(state->liveSection.active && state->liveSection.autoClip);
    assert(std::abs(state->liveSection.planeOriginWorld.z() - 10.0) <= 1e-6);
    assert(!state->liveSection.polylinesWorld.empty());

    assert(coord.undo() && !state->liveSection.active);
    assert(coord.redo() && state->liveSection.active);
    std::cout << "  PASS: LiveSectionTool verified (" << state->liveSection.segmentCount << " segs).\n";
}

void testMetricRawAndRotatedAlignmentEndToEnd()
{
    std::cout << "[7/7] Testing Metric Raw (scale=1000) + 3-2-1 Rotated Alignment end-to-end across all 6 tools...\n";
    ScanTransform xf;
    xf.scale = 1000.0; // raw meters -> world mm
    const Eigen::Matrix3d alignR =
        (Eigen::AngleAxisd(35.0 * kPi / 180.0, Eigen::Vector3d::UnitZ()) *
         Eigen::AngleAxisd(20.0 * kPi / 180.0, Eigen::Vector3d::UnitX())).toRotationMatrix();
    xf.alignmentMatrix = Eigen::Matrix4d::Identity();
    xf.alignmentMatrix.block<3, 3>(0, 0) = alignR;
    xf.alignmentMatrix.block<3, 1>(0, 3) = Eigen::Vector3d(120.0, -80.0, 45.0);

    // Build synthetic features in World mm, then map vertices into Raw meters via xf.worldToRaw
    std::vector<float> worldVerts;
    const Eigen::Vector3d studBaseW(0.0, 0.0, 0.0);
    // 2-sided thin sheet flange (front z=0 facing +Z, back z=-1.5 facing -Z) + M10 stud (R=5 mm, H=22 mm)
    appendPlaneGrid(worldVerts, studBaseW, Eigen::Vector3d::UnitX(), Eigen::Vector3d::UnitY(), 30.0, 14);
    appendPlaneGrid(worldVerts, studBaseW - Eigen::Vector3d(0.0, 0.0, 1.5),
                    Eigen::Vector3d::UnitY(), Eigen::Vector3d::UnitX(), 30.0, 14);
    appendCylinderShell(worldVerts, studBaseW, Eigen::Matrix3d::Identity(), 5.0, 0.0, 22.0, 32, 10);

    // Tilted tube cylinder OD 48.3 mm at (200, 0, 0)
    const Eigen::Matrix3d cylRot = Eigen::AngleAxisd(25.0 * kPi / 180.0, Eigen::Vector3d::UnitY()).toRotationMatrix();
    const Eigen::Vector3d cylCenterW(200.0, 0.0, 0.0);
    const Eigen::Vector3d cylAxisW = (cylRot * Eigen::Vector3d::UnitZ()).normalized();
    appendCylinderShell(worldVerts, cylCenterW, cylRot, 24.15, -60.0, 60.0, 48, 12);

    // Calibration sphere R=12.5 mm at (0, 200, 0) + far sphere at (500, 0, 0) for elongated X bounds
    const Eigen::Vector3d sphCenterW(0.0, 200.0, 0.0);
    appendSphereMesh(worldVerts, sphCenterW, 12.5, 16, 32);
    appendSphereMesh(worldVerts, Eigen::Vector3d(500.0, 0.0, 0.0), 25.0, 12, 24);

    std::vector<float> rawVerts(worldVerts.size());
    for (size_t i = 0; i < worldVerts.size(); i += 3ULL) {
        const Eigen::Vector3d r = xf.worldToRaw({worldVerts[i], worldVerts[i + 1], worldVerts[i + 2]});
        rawVerts[i] = float(r.x()); rawVerts[i + 1] = float(r.y()); rawVerts[i + 2] = float(r.z());
    }
    auto raw = ImmutableRawMesh::fromTriangleSoup(rawVerts, {});
    auto bvh = ScanBvh::build(raw);

    TubeCAD::Model::PartDocument doc;
    auto state = std::make_shared<ScanSessionState>();
    state->resetForNewMesh(raw);
    state->bvh = bvh;
    state->transform = xf;
    state->partDocument = &doc;
    std::map<int, RecordedAxis> axes;
    int nextId = 1;
    wireAxisRecorder(*state, axes, nextId);

    CommandRegistry reg;
    registerAllDatumTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);

    // Camera looking down -Z onto front flange in world mm -> transformed to raw meters
    Eigen::Vector3d camRawO, camRawD;
    assert(xf.worldRayToRaw({18.0, 0.0, 200.0}, {0.0, 0.0, -1.0}, camRawO, camRawD));
    state->lastCameraOriginRaw = camRawO;
    state->lastCameraDirRaw = camRawD;

    // 1. FitPlaneTool on metric rotated 2-sided flange -> lands on z=0, NOT z=-0.75!
    assert(coord.activateTool(QStringLiteral("datum.fit_plane")));
    coord.handleEntityPicked({kScanMeshSelectionMask, -1, -1, 18.0, 0.0, 0.0, {}});
    assert(coord.requestCommit());
    const auto* fitP = doc.referencePlaneByName(QStringLiteral("Fitted Plane 1"));
    assert(fitP != nullptr);
    const Eigen::Vector3d fitN(fitP->plane.normal().x(), fitP->plane.normal().y(), fitP->plane.normal().z());
    assert(std::abs(std::abs(fitN.normalized().z()) - 1.0) <= 1e-3);
    assert(std::abs(fitP->plane.origin().z()) <= 0.1);

    // 2. FitCylinderTool (OD 48.3 mm) + NaN pick guard
    assert(coord.activateTool(QStringLiteral("datum.fit_cylinder")));
    coord.handlePropertyChanged(QStringLiteral("search_r"), 80.0);
    const double qnan = std::numeric_limits<double>::quiet_NaN();
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, qnan, 0.0, 0.0, {}});
    assert(!coord.requestCommit());
    const Eigen::Vector3d cylPickW = cylCenterW + cylRot * Eigen::Vector3d(24.15, 0.0, 0.0);
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, cylPickW.x(), cylPickW.y(), cylPickW.z(), {}});
    assert(coord.requestCommit() && axes.size() == 1ULL);
    assert(std::abs(axes.rbegin()->second.radiusMm * 2.0 - 48.3) <= 0.25);
    assert(std::abs(axes.rbegin()->second.dir.normalized().dot(cylAxisW)) >= 0.999);

    // 3. StudBoltTool (M10 on 2-sided thin sheet flange in metric raw + rotated alignment!) + NaN guard
    assert(coord.activateTool(QStringLiteral("datum.stud_bolt")));
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, qnan, 0.0, 0.0, {}});
    assert(!coord.requestCommit());
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, 5.0, 0.0, 10.0, {}});
    assert(coord.requestCommit() && axes.size() == 2ULL);
    const RecordedAxis& studAx = axes.rbegin()->second;
    assert(studAx.kind == QLatin1String("stud") && studAx.name.contains(QStringLiteral("M10")));
    assert((studAx.origin - studBaseW).norm() <= 0.2); // Front flange at z=0, zero back-face averaging!
    assert(std::abs(studAx.radiusMm - 5.0) <= 0.15);

    // 4. SphereTargetTool (R=12.5 mm) + NaN guard
    assert(coord.activateTool(QStringLiteral("datum.sphere_target")));
    coord.handlePropertyChanged(QStringLiteral("search_r"), 30.0);
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, qnan, 0.0, 0.0, {}});
    assert(!coord.requestCommit());
    coord.handleEntityPicked({kScanMeshSelectionMask, 0, -1, sphCenterW.x() + 12.5, sphCenterW.y(), sphCenterW.z(), {}});
    assert(coord.requestCommit() && axes.size() == 3ULL);
    const RecordedAxis& sphAx = axes.rbegin()->second;
    assert(std::abs(sphAx.radiusMm - 12.5) <= 0.15 && (sphAx.origin - sphCenterW).norm() <= 0.15);

    // 5. ConstructPlaneTool (Offset +25 mm from Last Fit)
    assert(coord.activateTool(QStringLiteral("datum.construct_plane")));
    coord.handlePropertyChanged(QStringLiteral("mode"), 0);
    coord.handlePropertyChanged(QStringLiteral("base"), 3);
    coord.handlePropertyChanged(QStringLiteral("offset"), 25.0);
    assert(coord.requestCommit());
    const auto* offP = doc.referencePlaneByName(QStringLiteral("Offset Plane 1"));
    assert(offP != nullptr && std::abs(std::abs(offP->plane.origin().z()) - 25.0) <= 0.15);

    // 6. LiveSectionTool: dynamic slider range XY -> YZ + stale-mesh Undo/Redo guard
    assert(coord.activateTool(QStringLiteral("datum.live_slice")));
    assert(state->liveSection.active && !state->liveSection.polylinesWorld.empty());
    coord.handlePropertyChanged(QStringLiteral("axis"), 2); // YZ (X) spanning [-30, 525]
    const auto* lsMetrics = dynamic_cast<const IScanToolMetrics*>(coord.activeTool());
    assert(lsMetrics != nullptr);
    const auto ranges = lsMetrics->syncedSliderRanges();
    assert(ranges.size() == 1ULL && ranges[0].key == QLatin1String("offset_slider") && ranges[0].maxVal >= 540.0);
    coord.handlePropertyChanged(QStringLiteral("offset_slider"), 200.0);
    assert(coord.requestCommit() && state->liveSection.active && !state->liveSection.polylinesWorld.empty());

    // Simulate importing a new STL -> Undo/Redo must NEVER restore stale polylines or re-enable liveSection!
    std::vector<float> otherVerts;
    appendSphereMesh(otherVerts, Eigen::Vector3d::Zero(), 10.0, 8, 16);
    auto otherRaw = ImmutableRawMesh::fromTriangleSoup(otherVerts, {});
    state->resetForNewMesh(otherRaw);
    assert(!state->liveSection.active && state->liveSection.polylinesWorld.empty());
    assert(coord.undo());
    assert(!state->liveSection.active && state->liveSection.polylinesWorld.empty());
    assert(coord.redo());
    assert(!state->liveSection.active && state->liveSection.polylinesWorld.empty());

    std::cout << "  PASS: Metric raw (scale=1000) + 3-2-1 rotated alignment + stale-mesh Undo guard verified!\n";
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    testFitPlaneTool();
    testFitCylinderTool();
    testStudBoltTool();
    testSphereTargetTool();
    testConstructPlaneTool();
    testLiveSectionTool();
    testMetricRawAndRotatedAlignmentEndToEnd();
    std::cout << "ALL ScanDatumToolsTest CHECKS PASSED!\n";
    return 0;
}
