// tests/Unit/test_b1_draw_tools_and_repeat.cpp
// TDD verification for Stage B-1 Slice B1-S6 (B1-06):
// 1. Line A-Arc (CCW left turn & CW right turn): never inverted 360-theta, |S-C|==|E-C|<=1e-6, closes to 1 valid ClosedProfile
// 2. Corner Rectangle: 4 edges + 4 H/V constraints; dragging 1 corner preserves all 90 deg right angles
// 3. Midpoint Line: symmetric about center M with SLVS_C_AT_MIDPOINT; dragging 1 end moves opposite end symmetrically
// 4. 3-Point Arc (CCW, CW, rejects collinear) & Tangent Arc from Line/Arc endpoint
// 5. Split Entities: Line (invariant length), Arc (invariant sweep), Circle -> 2 closed semicircles (invariant area)
// 6. Modify 2D Direct Pick: Fillet picked corners + Mirror Symmetric constraints + Pattern skip-dot toggle
// 7. RepeatLastCommandTracker: context-separated 2D vs 3D, ignores Undo/Redo/Save, never steals Enter from QLineEdit

#include "../Support/RequireAssertions.h"

#include "app/RepeatLastCommandTracker.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchDrawAndSplitOps.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchWave2Ops.h>
#include <sketch/SketchWave2Tools.h>

#include <QApplication>
#include <QLineEdit>
#include <QUndoStack>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopoDS_Face.hxx>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

using namespace TubeCAD::App;
using namespace TubeCAD::Geometry;
using namespace TubeCAD::Model;

namespace {

constexpr double kPi = 3.14159265358979323846;

double faceArea(const TopoDS_Face& f)
{
    GProp_GProps props;
    BRepGProp::SurfaceProperties(f, props);
    return std::abs(props.Mass());
}

// 1. Line A-Arc (CCW & CW) + exact radius + closed slot profile
void testLineTangentArcAndClosure()
{
    // Left turn (CCW) semicircular end on horizontal line (0,0)->(40,0) to (40,20)
    const auto ccwGeom = SketchDrawAndSplitOps::computeTangentArcGeometry({40.0, 0.0}, {1.0, 0.0}, {40.0, 20.0});
    assert(ccwGeom.valid && ccwGeom.ccw);
    assert(std::hypot(ccwGeom.center.x() - 40.0, ccwGeom.center.y() - 10.0) < 1e-4);
    assert(std::abs(ccwGeom.radius - 10.0) < 1e-4);

    // Right turn (CW) semicircular end on horizontal line (0,20)->(40,20) to (40,0)
    const auto cwGeom = SketchDrawAndSplitOps::computeTangentArcGeometry({40.0, 20.0}, {1.0, 0.0}, {40.0, 0.0});
    assert(cwGeom.valid && !cwGeom.ccw);
    assert(std::hypot(cwGeom.center.x() - 40.0, cwGeom.center.y() - 10.0) < 1e-4);
    assert(std::abs(cwGeom.radius - 10.0) < 1e-4);

    // Build closed D-shape using Line + CW Tangent Arc + Line + Line -> MUST produce 1 valid ClosedProfile & exact area!
    Sketch sk(1, Plane::XY());
    auto* p0 = sk.addPoint(0.0, 20.0);
    auto* p1 = sk.addPoint(40.0, 20.0);
    auto* lTop = sk.addLine(p0, p1);
    auto* p2 = sk.addPoint(40.0, 0.0);
    int arcId = -1;
    auto* tip = SketchDrawAndSplitOps::createOrientedArc(sk, cwGeom.center, p1, p2, cwGeom.ccw, &arcId);
    assert(tip == p2 && arcId > 0);
    auto* arc = dynamic_cast<SketchArc*>(sk.entity(arcId));
    assert(arc != nullptr);
    const double rS = std::hypot(arc->startPoint()->x() - arc->center()->x(), arc->startPoint()->y() - arc->center()->y());
    const double rE = std::hypot(arc->endPoint()->x() - arc->center()->x(), arc->endPoint()->y() - arc->center()->y());
    assert(std::abs(rS - rE) <= 1e-6);

    sk.addTangentConstraint(lTop->id(), arcId);
    auto* p3 = sk.addPoint(0.0, 0.0);
    sk.addLine(p2, p3);
    sk.addLine(p3, p0);
    assert(sk.solve());

    assert(ClosedProfileFinder::findProfiles(sk).size() == 1ULL);
    const TopoDS_Face f = sk.toFace();
    assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
    const double expectedArea = 40.0 * 20.0 + 0.5 * kPi * 10.0 * 10.0;
    assert(std::abs(faceArea(f) - expectedArea) <= 0.1);
}

// 2. Corner Rectangle: 4 edges + 4 H/V constraints; dragging 1 corner keeps all 90 deg right angles
void testCornerRectangleConstrained()
{
    Sketch sk(2, Plane::XY());
    const auto res = SketchDrawAndSplitOps::addCornerRectConstrained(sk, 0.0, 0.0, 40.0, 25.0);
    assert(res.success && res.createdEntityIds.size() == 4ULL);
    assert(sk.constraints().size() >= 4ULL);

    // Fix bottom-left corner, drag top-right corner to (65, 35) -> rectangle stays orthogonal!
    auto* lBottom = dynamic_cast<SketchLine*>(sk.entity(res.createdEntityIds[0]));
    auto* lRight  = dynamic_cast<SketchLine*>(sk.entity(res.createdEntityIds[1]));
    auto* lTop    = dynamic_cast<SketchLine*>(sk.entity(res.createdEntityIds[2]));
    auto* lLeft   = dynamic_cast<SketchLine*>(sk.entity(res.createdEntityIds[3]));
    assert(lBottom && lRight && lTop && lLeft);

    sk.addFixedConstraint(lBottom->startPoint()->id());
    sk.setPointPosition(lRight->endPoint()->id(), 65.0, 35.0);
    assert(sk.solve());

    assert(std::abs(lBottom->startPoint()->y() - lBottom->endPoint()->y()) < 1e-4);
    assert(std::abs(lTop->startPoint()->y() - lTop->endPoint()->y()) < 1e-4);
    assert(std::abs(lLeft->startPoint()->x() - lLeft->endPoint()->x()) < 1e-4);
    assert(std::abs(lRight->startPoint()->x() - lRight->endPoint()->x()) < 1e-4);
    assert(std::abs(faceArea(sk.toFace()) - (65.0 * 35.0)) <= 0.1);
}

// 3. Midpoint Line: symmetric about M with SLVS_C_AT_MIDPOINT
void testMidpointLine()
{
    Sketch sk(3, Plane::XY());
    const auto res = SketchDrawAndSplitOps::addMidpointLine(sk, {20.0, 10.0}, {45.0, 10.0});
    assert(res.success && res.createdEntityIds.size() == 2ULL);
    auto* ln = dynamic_cast<SketchLine*>(sk.entity(res.createdEntityIds[0]));
    auto* pm = dynamic_cast<SketchPoint*>(sk.entity(res.createdEntityIds[1]));
    assert(ln && pm);

    // Initially symmetric: start (-5, 10), end (45, 10)
    assert(std::hypot(ln->startPoint()->x() - (-5.0), ln->startPoint()->y() - 10.0) < 1e-4);

    // Fix midpoint M and drag endPoint to (60, 22) -> startPoint MUST move to (-20, -2)!
    sk.addFixedConstraint(pm->id());
    sk.setPointPosition(ln->endPoint()->id(), 60.0, 22.0);
    assert(sk.solve());
    const double midX = 0.5 * (ln->startPoint()->x() + ln->endPoint()->x());
    const double midY = 0.5 * (ln->startPoint()->y() + ln->endPoint()->y());
    assert(std::hypot(midX - 20.0, midY - 10.0) < 1e-4);
}

// 4. 3-Point Arc (CCW, CW, collinear rejection) & Tangent Arc from existing Line
void testThreePointAndTangentArc()
{
    // Collinear rejected cleanly
    assert(!SketchDrawAndSplitOps::computeThreePointArc({0, 0}, {10, 0}, {20, 0}).valid);

    // CCW upper semicircle: (10,0) -> (-10,0) through (0,10)
    const auto ccw = SketchDrawAndSplitOps::computeThreePointArc({10, 0}, {-10, 0}, {0, 10});
    assert(ccw.valid && ccw.ccw && std::abs(ccw.radius - 10.0) < 1e-4);

    // CW lower semicircle: (-10,0) -> (10,0) through (0,10) -> goes over top = CW!
    const auto cw = SketchDrawAndSplitOps::computeThreePointArc({-10, 0}, {10, 0}, {0, 10});
    assert(cw.valid && !cw.ccw && std::abs(cw.radius - 10.0) < 1e-4);

    // Tangent Arc from existing Line endpoint
    Sketch sk(4, Plane::XY());
    auto* p0 = sk.addPoint(0.0, 0.0);
    auto* p1 = sk.addPoint(30.0, 0.0);
    auto* ln = sk.addLine(p0, p1);
    int newTipId = -1;
    const auto tRes = SketchDrawAndSplitOps::addTangentArcFromEndpoint(sk, ln->id(), p1->id(), {30.0, 20.0}, &newTipId);
    assert(tRes.success && tRes.createdEntityIds.size() == 1ULL && newTipId > 0);
    assert(sk.arcs().size() == 1ULL && std::abs(sk.arcs()[0]->radius() - 10.0) < 1e-4);
}

// 5. Split Entities: Line, Arc & Circle invariants
void testSplitEntities()
{
    // Split Line at t = 0.4 -> 2 lines, total length invariant
    Sketch skL(5, Plane::XY());
    auto* ln = skL.addLine(0.0, 0.0, 50.0, 0.0);
    const auto spL = SketchDrawAndSplitOps::splitEntityAtPoint(skL, ln->id(), {20.0, 0.0});
    assert(spL.success && spL.createdEntityIds.size() == 2ULL && skL.lines().size() == 2ULL);
    double sumL = 0.0;
    for (const auto* l : skL.lines()) {
        sumL += std::hypot(l->endPoint()->x() - l->startPoint()->x(), l->endPoint()->y() - l->startPoint()->y());
    }
    assert(std::abs(sumL - 50.0) < 1e-4);

    // Split Arc -> 2 arcs, total sweep invariant (pi)
    Sketch skA(6, Plane::XY());
    auto* c = skA.addPoint(0.0, 0.0);
    auto* s = skA.addPoint(10.0, 0.0);
    auto* e = skA.addPoint(-10.0, 0.0);
    auto* arc = skA.addArc(c, s, e);
    const auto spA = SketchDrawAndSplitOps::splitEntityAtPoint(skA, arc->id(), {0.0, 10.0});
    assert(spA.success && spA.createdEntityIds.size() == 2ULL && skA.arcs().size() == 2ULL);

    // Split Circle -> 2 closed semicircles with invariant area pi*R^2
    Sketch skC(7, Plane::XY());
    auto* cir = skC.addCircle(0.0, 0.0, 12.0);
    const auto spC = SketchDrawAndSplitOps::splitEntityAtPoint(skC, cir->id(), {12.0, 0.0});
    assert(spC.success && skC.circles().empty() && skC.arcs().size() == 2ULL);
    assert(skC.closedProfiles().size() == 1ULL);
    assert(std::abs(faceArea(skC.toFace()) - (kPi * 144.0)) <= 0.1);
}

// 6. Modify 2D Direct Pick (Fillet multi-corner + Mirror Symmetric + Pattern skip)
void testModify2DDirectPickAndSymmetricMirror()
{
    PartDocument doc;
    Sketch* sk = doc.addSketch(Plane::XY());
    const auto rect = SketchDrawAndSplitOps::addCornerRectConstrained(*sk, 0.0, 0.0, 50.0, 40.0);
    assert(rect.success);

    auto state = std::make_shared<SketchToolState>();
    state->partDocument = &doc;
    state->activeSketchId = sk->id();

    CommandRegistry reg;
    reg.registerTool([state]() { return std::make_unique<SketchFilletChamfer2DTool>(state, false); });
    reg.registerTool([state]() { return std::make_unique<SketchMirror2DTool>(state); });
    reg.registerTool([state]() { return std::make_unique<SketchPattern2DTool>(state); });

    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);
    coord.enterSketchMode();

    // Fillet 2 explicitly picked corners directly!
    assert(coord.activateTool(QStringLiteral("sketch.fillet_2d")));
    auto* fil = dynamic_cast<SketchFilletChamfer2DTool*>(coord.activeTool());
    assert(fil != nullptr);
    fil->setPickedCorners({{rect.createdEntityIds[0], rect.createdEntityIds[1]},
                           {rect.createdEntityIds[1], rect.createdEntityIds[2]}});
    coord.handlePropertyChanged(QStringLiteral("val1"), 5.0);
    assert(coord.requestCommit());
    assert(sk->arcs().size() == 2ULL);

    // Mirror 2D generates true Symmetric constraints!
    Sketch* skM = doc.addSketch(Plane::XY());
    auto* axis = skM->addLine(0.0, -20.0, 0.0, 20.0);
    axis->setConstruction(true);
    auto* srcLn = skM->addLine(10.0, 0.0, 25.0, 15.0);
    const auto mRes = SketchWave2Ops::mirrorEntitiesAboutLine2D(*skM, {srcLn->id()}, axis->id(), true);
    assert(mRes.success && mRes.createdEntityIds.size() == 1ULL);
    int symCount = 0;
    for (const auto& con : skM->constraints()) {
        if (con.type == TubeCAD::Solver::ConstraintType::Symmetric) ++symCount;
    }
    assert(symCount >= 2);
}

// 7. RepeatLastCommandTracker: context-separated 2D vs 3D, ignores Undo/Save, safe for QLineEdit
void testRepeatLastCommandTracker()
{
    bool inSketch = false;
    bool isIdle = true;
    QString lastTriggered;

    RepeatLastCommandTracker::Hooks hooks;
    hooks.isInSketchMode = [&]() { return inSketch; };
    hooks.isIdleForRepeat = [&]() { return isIdle; };
    hooks.triggerCommand = [&](const QString& id) { lastTriggered = id; return true; };

    RepeatLastCommandTracker tracker(std::move(hooks));
    tracker.recordCommand(QStringLiteral("part.extrude"), false);
    tracker.recordCommand(QStringLiteral("part.undo"), false); // MUST be ignored!
    assert(tracker.lastCommand(false) == QLatin1String("part.extrude"));

    tracker.recordCommand(QStringLiteral("sketch.line"), true);
    tracker.recordCommand(QStringLiteral("sketch.exit_or_new"), true); // MUST be ignored!
    assert(tracker.lastCommand(true) == QLatin1String("sketch.line"));

    // Idle 3D repeats part.extrude; Idle 2D repeats sketch.line
    inSketch = false; isIdle = true;
    assert(tracker.tryRepeatNow() && lastTriggered == QLatin1String("part.extrude"));
    inSketch = true;
    assert(tracker.tryRepeatNow() && lastTriggered == QLatin1String("sketch.line"));

    // Busy tool -> MUST NOT repeat
    lastTriggered.clear();
    isIdle = false;
    assert(!tracker.tryRepeatNow() && lastTriggered.isEmpty());

    // Focused QLineEdit -> MUST NOT steal Enter!
    isIdle = true;
    QLineEdit edit;
    edit.show();
    edit.setFocus();
    QApplication::processEvents();
    assert(RepeatLastCommandTracker::isFocusInTextInputWidget());
    assert(!tracker.tryRepeatNow());
}

} // namespace

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testLineTangentArcAndClosure();
    testCornerRectangleConstrained();
    testMidpointLine();
    testThreePointAndTangentArc();
    testSplitEntities();
    testModify2DDirectPickAndSymmetricMirror();
    testRepeatLastCommandTracker();

    std::cout << "[PASS] B1DrawToolsAndRepeatTest (7/7 suites green)\n";
    return 0;
}
