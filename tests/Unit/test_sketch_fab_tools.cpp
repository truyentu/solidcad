// tests/Unit/test_sketch_fab_tools.cpp
// Headless TDD for all 6 TubeCAD.SketchTools interactive tools via CommandRegistry + InteractionCoordinator + QUndoStack.

#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <scan/ScanToolState.h>
#include <sketch/SketchFabTools.h>
#include <sketch/SketchToolState.h>

#include <QCoreApplication>
#include <QUndoStack>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Ax1.hxx>
#include <gp_Trsf.hxx>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;

using namespace TubeCAD::App;
using namespace TubeCAD::Geometry;
using namespace TubeCAD::Model;

Plane makeOblique37TwistedPlane()
{
    gp_Trsf rot;
    rot.SetRotation(gp_Ax1(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(1.0, 1.0, 0.0)), 37.0 * kPi / 180.0);
    const gp_Dir n = gp_Dir(0.0, 0.0, 1.0).Transformed(rot);
    const gp_Dir xRef = gp_Dir(1.0, 0.25, -0.15).Transformed(rot);
    return Plane(Point3(12.0, -8.0, 17.0), Vector3(n.X(), n.Y(), n.Z()), Vector3(xRef.X(), xRef.Y(), xRef.Z()));
}

int countUnique(const TopoDS_Shape& shape, TopAbs_ShapeEnum kind)
{
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, kind, map);
    return map.Extent();
}

double faceArea(const TopoDS_Face& face)
{
    GProp_GProps props;
    BRepGProp::SurfaceProperties(face, props);
    return std::abs(props.Mass());
}

void assertVerticesOnPlane(const TopoDS_Shape& shape, const Plane& plane, double tol)
{
    int count = 0;
    for (TopExp_Explorer exp(shape, TopAbs_VERTEX); exp.More(); exp.Next()) {
        assert(std::abs(plane.signedDistance(Point3(BRep_Tool::Pnt(TopoDS::Vertex(exp.Current()))))) <= tol);
        ++count;
    }
    assert(count > 0);
}

void registerAllSketchTools(CommandRegistry& reg, const std::shared_ptr<SketchToolState>& st)
{
    reg.registerTool([st]() { return std::make_unique<SketchSlotTool>(st); });
    reg.registerTool([st]() { return std::make_unique<SketchPolygonTool>(st); });
    reg.registerTool([st]() { return std::make_unique<SketchOffsetTool>(st); });
    reg.registerTool([st]() { return std::make_unique<SketchCornerReliefTool>(st); });
    reg.registerTool([st]() { return std::make_unique<SketchSmartFitStlTool>(st); });
    reg.registerTool([st]() { return std::make_unique<SketchProject3DTool>(st); });
}

void testSketchSlotTool()
{
    std::cout << "[1/6] Testing SketchSlotTool (40x12 oblique 37-deg + Undo/Redo)...\n";
    PartDocument doc;
    const Plane oblique = makeOblique37TwistedPlane();
    Sketch* sk = doc.addSketch(oblique);
    assert(sk != nullptr);

    auto state = std::make_shared<SketchToolState>();
    state->partDocument = &doc;
    state->activeSketchId = sk->id();
    int modifiedCount = 0;
    state->onSketchModified = [&modifiedCount](int) { ++modifiedCount; };

    CommandRegistry reg;
    registerAllSketchTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);

    // Must reject activation when not in sketch mode
    assert(!coord.activateTool(QStringLiteral("sketch.slot")));

    coord.enterSketchMode();
    assert(coord.activateTool(QStringLiteral("sketch.slot")));
    coord.handlePropertyChanged(QStringLiteral("cx"), 5.0);
    coord.handlePropertyChanged(QStringLiteral("cy"), -3.0);
    coord.handlePropertyChanged(QStringLiteral("length"), 40.0);
    coord.handlePropertyChanged(QStringLiteral("width"), 12.0);
    coord.handlePropertyChanged(QStringLiteral("angle"), 25.0);

    const auto* m = dynamic_cast<const ISketchToolMetrics*>(coord.activeTool());
    assert(m != nullptr && m->liveMetricKey() == QLatin1String("slot_status"));
    assert(coord.requestCommit());

    const auto profiles = sk->closedProfiles();
    assert(profiles.size() == 1ULL);
    const TopoDS_Face f = sk->toFace();
    assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
    assert(std::abs(faceArea(f) - (40.0 * 12.0 + kPi * 36.0)) <= 0.1);
    assertVerticesOnPlane(f, oblique, 1e-6);

    assert(coord.undo() && sk->entities().empty() && sk->closedProfiles().empty());
    assert(coord.redo() && sk->closedProfiles().size() == 1ULL);
    assert(modifiedCount >= 3);
    std::cout << "  PASS: SketchSlotTool verified.\n";
}

void testSketchPolygonTool()
{
    std::cout << "[2/6] Testing SketchPolygonTool (Hexagon R=20 + Undo/Redo)...\n";
    PartDocument doc;
    const Plane oblique = makeOblique37TwistedPlane();
    Sketch* sk = doc.addSketch(oblique);
    auto state = std::make_shared<SketchToolState>();
    state->partDocument = &doc;
    state->activeSketchId = sk->id();

    CommandRegistry reg;
    registerAllSketchTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);
    coord.enterSketchMode();

    assert(coord.activateTool(QStringLiteral("sketch.polygon")));
    coord.handlePropertyChanged(QStringLiteral("cx"), 6000.0);
    const auto outOfRange = coord.activeTool()->validate();
    assert(!outOfRange.valid && !outOfRange.diagnostics.empty());
    assert(outOfRange.diagnostics.front().code == QLatin1String("CENTER_OUT_OF_RANGE"));
    assert(!coord.requestCommit());
    coord.handlePropertyChanged(QStringLiteral("cx"), 0.0);
    coord.handlePropertyChanged(QStringLiteral("radius"), 20.0);
    coord.handlePropertyChanged(QStringLiteral("sides"), 6.0);
    coord.handlePropertyChanged(QStringLiteral("rot"), 15.0);
    assert(coord.requestCommit());

    assert(sk->lines().size() == 6ULL && sk->closedProfiles().size() == 1ULL);
    const TopoDS_Face f = sk->toFace();
    assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
    assert(std::abs(faceArea(f) - 1.5 * std::sqrt(3.0) * 400.0) <= 0.1);

    assert(coord.undo() && sk->entities().empty());
    assert(coord.redo() && sk->lines().size() == 6ULL && sk->closedProfiles().size() == 1ULL);
    std::cout << "  PASS: SketchPolygonTool verified.\n";
}

void testSketchOffsetTool()
{
    std::cout << "[3/6] Testing SketchOffsetTool (+5 mm -> 2 wires + collapse reject + Undo/Redo)...\n";
    PartDocument doc;
    const Plane oblique = makeOblique37TwistedPlane();
    Sketch* sk = doc.addSketch(oblique);
    assert(SketchFabOps::addCenterRectangle(*sk, 0.0, 0.0, 40.0, 20.0).success);

    auto state = std::make_shared<SketchToolState>();
    state->partDocument = &doc;
    state->activeSketchId = sk->id();

    CommandRegistry reg;
    registerAllSketchTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);
    coord.enterSketchMode();

    // Collapsing inward offset (-12 mm on 40x20 rect) must fail cleanly without mutating sketch
    assert(coord.activateTool(QStringLiteral("sketch.offset")));
    coord.handlePropertyChanged(QStringLiteral("profile_idx"), 0.0);
    coord.handlePropertyChanged(QStringLiteral("offset"), -12.0);
    assert(!coord.requestCommit());
    assert(sk->lines().size() == 4ULL);

    // Valid outward +5 mm offset -> 50x30 outer + 40x20 inner hole (2 wires!)
    coord.handlePropertyChanged(QStringLiteral("offset"), 5.0);
    assert(coord.requestCommit());

    const auto profs = sk->closedProfiles();
    assert(profs.size() == 1ULL && profs[0].innerHoleLoops.size() == 1ULL);
    const TopoDS_Face f = sk->toFace();
    assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid() && countUnique(f, TopAbs_WIRE) == 2);
    assert(std::abs(faceArea(f) - (1500.0 - 800.0)) <= 0.1);

    assert(coord.undo() && sk->lines().size() == 4ULL && sk->closedProfiles()[0].innerHoleLoops.empty());
    assert(coord.redo() && sk->lines().size() == 8ULL && sk->closedProfiles()[0].innerHoleLoops.size() == 1ULL);
    std::cout << "  PASS: SketchOffsetTool verified.\n";
}

void testSketchCornerReliefTool()
{
    std::cout << "[4/6] Testing SketchCornerReliefTool (Mouse Hole R=3 on Rect Corner + Undo/Redo)...\n";
    PartDocument doc;
    const Plane oblique = makeOblique37TwistedPlane();
    Sketch* sk = doc.addSketch(oblique);
    const auto rect = SketchFabOps::addCenterRectangle(*sk, 30.0, 20.0, 60.0, 40.0);
    assert(rect.success && rect.createdEntityIds.size() == 4ULL);

    auto state = std::make_shared<SketchToolState>();
    state->partDocument = &doc;
    state->activeSketchId = sk->id();
    state->selectedEntityIds = {rect.createdEntityIds[0], rect.createdEntityIds[3]};

    CommandRegistry reg;
    registerAllSketchTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);
    coord.enterSketchMode();

    assert(coord.activateTool(QStringLiteral("sketch.mouse_hole")));
    coord.handlePropertyChanged(QStringLiteral("radius"), 3.0);
    coord.handlePropertyChanged(QStringLiteral("bisector_offset"), 0.5);
    assert(coord.requestCommit());

    assert(sk->arcs().size() == 1ULL);
    const TopoDS_Face f = sk->toFace();
    assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
    assert(faceArea(f) > 2400.0 + 20.0);

    assert(coord.undo() && sk->arcs().empty() && std::abs(faceArea(sk->toFace()) - 2400.0) <= 1e-2);
    assert(coord.redo() && sk->arcs().size() == 1ULL && faceArea(sk->toFace()) > 2400.0 + 20.0);

    // Also verify automatic first-corner fallback when selection is empty
    state->selectedEntityIds.clear();
    assert(coord.activateTool(QStringLiteral("sketch.mouse_hole")));
    coord.handlePropertyChanged(QStringLiteral("radius"), 3.0);
    coord.handlePropertyChanged(QStringLiteral("bisector_offset"), 0.0);
    coord.handlePropertyChanged(QStringLiteral("apply_all"), true);
    assert(coord.requestCommit() && sk->arcs().size() == 2ULL);
    assert(BRepCheck_Analyzer(sk->toFace()).IsValid());
    std::cout << "  PASS: SketchCornerReliefTool verified.\n";
}

void testSketchSmartFitStlTool()
{
    std::cout << "[5/6] Testing SketchSmartFitStlTool (NO_LIVE_SLICE guard + Oblique 37-deg Bracket + Undo/Redo)...\n";
    PartDocument doc;
    const Plane oblique = makeOblique37TwistedPlane();
    Sketch* sk = doc.addSketch(oblique);

    auto scanState = std::make_shared<ScanSessionState>();
    auto state = std::make_shared<SketchToolState>();
    state->partDocument = &doc;
    state->activeSketchId = sk->id();
    state->scanState = scanState;

    CommandRegistry reg;
    registerAllSketchTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);
    coord.enterSketchMode();

    // Empty liveSection must return NO_LIVE_SLICE and reject commit
    assert(coord.activateTool(QStringLiteral("sketch.smart_fit_stl")));
    const auto emptyVal = coord.activeTool()->validate();
    assert(!emptyVal.valid && !emptyVal.diagnostics.empty());
    assert(emptyVal.diagnostics.front().code == QLatin1String("NO_LIVE_SLICE"));
    assert(!coord.requestCommit());
    coord.handleEscape();

    // Populate 3D noisy closed bracket section lying on the oblique 37-deg plane (4 lines + R=25 fillet arc)
    auto detNoise = [](int idx) { return 0.02 * std::sin(1.73 * static_cast<double>(idx) + 0.4); };
    std::vector<Eigen::Vector2d> poly2D;
    int idx = 0;
    for (int i = 0; i < 40; ++i) poly2D.emplace_back(static_cast<double>(i), detNoise(idx++));
    for (int i = 0; i < 45; ++i) {
        const double ang = -0.5 * kPi + (0.5 * kPi) * (static_cast<double>(i) / 45.0);
        const double r = 25.0 + detNoise(idx++);
        poly2D.emplace_back(40.0 + r * std::cos(ang), 25.0 + r * std::sin(ang));
    }
    for (int i = 0; i < 40; ++i) poly2D.emplace_back(65.0 + detNoise(idx++), 25.0 + static_cast<double>(i));
    for (int i = 0; i < 65; ++i) poly2D.emplace_back(65.0 - static_cast<double>(i), 65.0 + detNoise(idx++));
    for (int i = 0; i < 65; ++i) poly2D.emplace_back(detNoise(idx++), 65.0 - static_cast<double>(i));
    poly2D.push_back(poly2D.front()); // Closed polyline like LiveSectionSlicer output

    std::vector<Eigen::Vector3d> polyWorld;
    polyWorld.reserve(poly2D.size());
    for (const auto& p2 : poly2D) {
        const Point3 w = oblique.toWorld3D(p2.x(), p2.y());
        polyWorld.emplace_back(w.x(), w.y(), w.z());
    }
    scanState->liveSection.active = true;
    scanState->liveSection.polylinesWorld = {polyWorld};

    assert(coord.activateTool(QStringLiteral("sketch.smart_fit_stl")));
    coord.handlePropertyChanged(QStringLiteral("rdp_eps"), 0.05);
    coord.handlePropertyChanged(QStringLiteral("corner_deg"), 20.0);
    coord.handlePropertyChanged(QStringLiteral("min_pts"), 6.0);
    coord.handlePropertyChanged(QStringLiteral("as_construction"), false);
    assert(coord.requestCommit());

    assert(sk->lines().size() == 4ULL && sk->arcs().size() == 1ULL);
    assert(std::abs(sk->arcs()[0]->radius() - 25.0) <= 0.15);
    const TopoDS_Face f = sk->toFace();
    assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());

    assert(coord.undo() && sk->entities().empty());
    assert(coord.redo() && sk->lines().size() == 4ULL && sk->arcs().size() == 1ULL);
    std::cout << "  PASS: SketchSmartFitStlTool verified (4 lines + R=" << sk->arcs()[0]->radius() << " mm arc).\n";
}

void testSketchProject3DToolAndSafeDelete()
{
    std::cout << "[6/6] Testing SketchProject3DTool (Extruded 3D Box -> Oblique Sketch + Undo/Redo + Stale Delete Guard)...\n";
    PartDocument doc;
    Sketch* baseSk = doc.addSketch(Plane::XY());
    assert(SketchFabOps::addCenterRectangle(*baseSk, 0.0, 0.0, 50.0, 30.0).success);

    auto extrude = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    extrude->setSketch(baseSk);
    extrude->setDepth(20.0);
    doc.addFeature(std::move(extrude));
    doc.recompute();
    assert(doc.bodyRegistry().activeCount() == 1);

    const Plane oblique = makeOblique37TwistedPlane();
    Sketch* targetSk = doc.addSketch(oblique);
    auto state = std::make_shared<SketchToolState>();
    state->partDocument = &doc;
    state->activeSketchId = targetSk->id();

    CommandRegistry reg;
    registerAllSketchTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);
    coord.enterSketchMode();

    assert(coord.activateTool(QStringLiteral("sketch.project_3d")));
    coord.handlePropertyChanged(QStringLiteral("include_bodies"), true);
    coord.handlePropertyChanged(QStringLiteral("include_datums"), true);
    coord.handlePropertyChanged(QStringLiteral("as_construction"), true);
    assert(coord.requestCommit());

    assert(targetSk->lines().size() >= 6ULL);
    for (const auto* ent : targetSk->entities()) {
        assert(ent != nullptr && ent->isConstruction());
    }
    assert(targetSk->closedProfiles().empty()); // All projected entities are construction!

    assert(coord.undo() && targetSk->entities().empty());
    assert(coord.redo() && targetSk->lines().size() >= 6ULL);

    // Delete sketch while undo command remains on QUndoStack -> undo/redo MUST be safe (zero UAF)!
    assert(doc.removeSketch(targetSk));
    assert(coord.undo());
    assert(coord.redo());
    std::cout << "  PASS: SketchProject3DTool & stale-sketch Undo/Redo safety verified.\n";
}

void testUndoRedoAfterExitingSketchModeUpdatesPartDocument3D()
{
    std::cout << "[7/7] Testing Undo/Redo SketchSlotTool AFTER exiting Sketch Mode (activeSketchId == -1) updates 3D solid...\n";
    PartDocument doc;
    const Plane oblique = makeOblique37TwistedPlane();
    Sketch* sk = doc.addSketch(oblique);
    assert(sk != nullptr);
    assert(SketchFabOps::addCenterRectangle(*sk, 0.0, 0.0, 60.0, 40.0).success);

    auto extrude = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    ExtrudeFeature* extrudePtr = extrude.get();
    extrude->setSketch(sk);
    extrude->setDepth(10.0);
    doc.addFeature(std::move(extrude));
    doc.recompute();

    auto solidVolume = [](const TopoDS_Shape& shape) {
        GProp_GProps props;
        BRepGProp::VolumeProperties(shape, props);
        return std::abs(props.Mass());
    };
    const double baseVol = 60.0 * 40.0 * 10.0;
    const double slottedVol = (60.0 * 40.0 - (20.0 * 8.0 + kPi * 16.0)) * 10.0;
    assert(!doc.shape().IsNull() && BRepCheck_Analyzer(doc.shape()).IsValid());
    assert(std::abs(solidVolume(doc.shape()) - baseVol) <= 0.5);

    auto state = std::make_shared<SketchToolState>();
    state->partDocument = &doc;
    state->activeSketchId = sk->id();

    int lastModifiedSketchId = -1;
    int callbackCount = 0;
    state->onSketchModified = [&](int sketchId) {
        lastModifiedSketchId = sketchId;
        ++callbackCount;
        if (sketchId >= 0) {
            doc.markDirty(sketchId);
            doc.recompute();
        }
    };

    CommandRegistry reg;
    registerAllSketchTools(reg, state);
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);
    coord.enterSketchMode();

    assert(coord.activateTool(QStringLiteral("sketch.slot")));
    coord.handlePropertyChanged(QStringLiteral("cx"), 0.0);
    coord.handlePropertyChanged(QStringLiteral("cy"), 0.0);
    coord.handlePropertyChanged(QStringLiteral("length"), 20.0);
    coord.handlePropertyChanged(QStringLiteral("width"), 8.0);
    coord.handlePropertyChanged(QStringLiteral("angle"), 0.0);
    assert(coord.requestCommit());
    assert(lastModifiedSketchId == sk->id() && callbackCount == 1);
    assert(!doc.shape().IsNull() && BRepCheck_Analyzer(doc.shape()).IsValid());
    assert(std::abs(solidVolume(doc.shape()) - slottedVol) <= 0.5);

    // Exit Sketch Mode (activeSketchId = -1), then press Ctrl+Z / Ctrl+Y!
    coord.exitSketchMode();
    state->activeSketchId = -1;
    lastModifiedSketchId = -1;

    undo.undo();
    assert(lastModifiedSketchId == sk->id() && callbackCount == 2);
    assert(sk->lines().size() == 4ULL && sk->arcs().empty());
    assert(!doc.shape().IsNull() && BRepCheck_Analyzer(doc.shape()).IsValid());
    assert(std::abs(solidVolume(doc.shape()) - baseVol) <= 0.5);

    lastModifiedSketchId = -1;
    undo.redo();
    assert(lastModifiedSketchId == sk->id() && callbackCount == 3);
    assert(sk->lines().size() == 6ULL && sk->arcs().size() == 2ULL);
    assert(!doc.shape().IsNull() && BRepCheck_Analyzer(doc.shape()).IsValid());
    assert(std::abs(solidVolume(doc.shape()) - slottedVol) <= 0.5);

    // Even with no UI callback attached, SketchEntitiesUndoCommand::applySnapshot directly marks PartDocument dirty!
    state->onSketchModified = nullptr;
    assert(!extrudePtr->isDirty());
    undo.undo();
    assert(extrudePtr->isDirty());
    doc.recompute();
    assert(std::abs(solidVolume(doc.shape()) - baseVol) <= 0.5);
    std::cout << "  PASS: Post-exit Sketch Undo/Redo recomputes PartDocument 3D solid cleanly.\n";
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    testSketchSlotTool();
    testSketchPolygonTool();
    testSketchOffsetTool();
    testSketchCornerReliefTool();
    testSketchSmartFitStlTool();
    testSketchProject3DToolAndSafeDelete();
    testUndoRedoAfterExitingSketchModeUpdatesPartDocument3D();
    std::cout << "ALL SketchFabToolsTest CHECKS PASSED!\n";
    return 0;
}
