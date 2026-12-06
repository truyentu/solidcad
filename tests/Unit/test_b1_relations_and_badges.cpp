// tests/Unit/test_b1_relations_and_badges.cpp
// TDD verification for Stage B-1 Slice B1-S2 (B1-02):
// - 10+ selection combinations in SketchRelationOps::evaluateValidRelations
// - Symmetric 2 points & 2 lines (anti-180-deg twist) & 2 circles across 30-deg Centerline
// - Collinear, Concentric, Midpoint, Tangent, Equal + degenerate crash/abort guard
// - SketchInContextRelationPopup clamping (1366x768), FloatingCommandCard avoidance, >120px auto-hide
// - SketchRelationBadgeOverlay hit-test, click select, single-constraint Delete + QUndoStack Undo/Redo

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

#include <QApplication>
#include <QUndoStack>
#include <QWidget>

#include "app/SketchConstraintController.h"
#include "app/SketchInContextRelationPopup.h"
#include "app/SketchRelationBadgeOverlay.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchRelationOps.h>

using namespace TubeCAD;
using namespace TubeCAD::Model;

namespace {

constexpr double kPi = 3.14159265358979323846;

bool nearVal(double a, double b, double tol = 1e-3)
{
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= tol;
}

bool hasKind(const std::vector<RelationOption>& opts, SketchRelationKind k)
{
    for (const auto& o : opts) {
        if (o.kind == k) return true;
    }
    return false;
}

// 1. Verify evaluateValidRelations matrix across 10+ combinations
void testRelationMatrixAllCombos()
{
    Sketch sk(1, Geometry::Plane::XY());
    auto* p1 = sk.addPoint(0.0, 0.0);
    auto* p2 = sk.addPoint(20.0, 10.0);
    auto* p3 = sk.addPoint(40.0, 0.0);
    auto* p4 = sk.addPoint(60.0, 10.0);
    auto* l1 = sk.addLine(p1, p2);
    auto* l2 = sk.addLine(p3, p4);
    auto* cl = sk.addLine(10.0, -50.0, 10.0, 50.0);
    cl->setConstruction(true);
    auto* c1 = sk.addCircle(50.0, 50.0, 15.0);
    auto* c2 = sk.addCircle(90.0, 50.0, 20.0);

    // 1 Point
    auto o1Pt = SketchRelationOps::evaluateValidRelations(sk, {p1->id()});
    assert(hasKind(o1Pt, SketchRelationKind::Fix));

    // 1 Line
    auto o1Ln = SketchRelationOps::evaluateValidRelations(sk, {l1->id()});
    assert(hasKind(o1Ln, SketchRelationKind::Horizontal));
    assert(hasKind(o1Ln, SketchRelationKind::Vertical));
    assert(hasKind(o1Ln, SketchRelationKind::Fix));
    assert(hasKind(o1Ln, SketchRelationKind::ToggleConstruction));

    // 2 Points
    auto o2Pt = SketchRelationOps::evaluateValidRelations(sk, {p1->id(), p2->id()});
    assert(hasKind(o2Pt, SketchRelationKind::Coincident));
    assert(hasKind(o2Pt, SketchRelationKind::Horizontal));
    assert(hasKind(o2Pt, SketchRelationKind::Vertical));

    // 1 Point + 1 Line
    auto oPtLn = SketchRelationOps::evaluateValidRelations(sk, {p3->id(), l1->id()});
    assert(hasKind(oPtLn, SketchRelationKind::Coincident));
    assert(hasKind(oPtLn, SketchRelationKind::Midpoint));

    // 1 Point + 1 Circle
    auto oPtCir = SketchRelationOps::evaluateValidRelations(sk, {p1->id(), c1->id()});
    assert(hasKind(oPtCir, SketchRelationKind::PointOnCurve));
    assert(hasKind(oPtCir, SketchRelationKind::Concentric));

    // 2 Lines
    auto o2Ln = SketchRelationOps::evaluateValidRelations(sk, {l1->id(), l2->id()});
    assert(hasKind(o2Ln, SketchRelationKind::Parallel));
    assert(hasKind(o2Ln, SketchRelationKind::Perpendicular));
    assert(hasKind(o2Ln, SketchRelationKind::Equal));
    assert(hasKind(o2Ln, SketchRelationKind::Collinear));

    // 1 Line + 1 Circle
    auto oLnCir = SketchRelationOps::evaluateValidRelations(sk, {l1->id(), c1->id()});
    assert(hasKind(oLnCir, SketchRelationKind::Tangent));

    // 2 Circles
    auto o2Cir = SketchRelationOps::evaluateValidRelations(sk, {c1->id(), c2->id()});
    assert(hasKind(o2Cir, SketchRelationKind::Equal));
    assert(hasKind(o2Cir, SketchRelationKind::Concentric));
    assert(hasKind(o2Cir, SketchRelationKind::Tangent));

    // 2 Points + Centerline
    auto oSymPts = SketchRelationOps::evaluateValidRelations(sk, {p1->id(), p3->id(), cl->id()});
    assert(hasKind(oSymPts, SketchRelationKind::Symmetric));

    // 2 Lines + Centerline
    auto oSymLines = SketchRelationOps::evaluateValidRelations(sk, {l1->id(), l2->id(), cl->id()});
    assert(hasKind(oSymLines, SketchRelationKind::Symmetric));

    // 2 Circles + Centerline
    auto oSymCirs = SketchRelationOps::evaluateValidRelations(sk, {c1->id(), c2->id(), cl->id()});
    assert(hasKind(oSymCirs, SketchRelationKind::Symmetric));

    // Invalid mixed triple (Point + Line + Circle) -> must not offer Symmetric
    auto oBad = SketchRelationOps::evaluateValidRelations(sk, {p1->id(), l1->id(), c1->id()});
    assert(!hasKind(oBad, SketchRelationKind::Symmetric));
}

// 2. Symmetric 2 points & 2 lines (anti-180-deg twist) & 2 circles across a 30-degree tilted Centerline
void testSymmetricAcrossTiltedCenterline()
{
    const double ang = 30.0 * kPi / 180.0;
    const double ux = std::cos(ang), uy = std::sin(ang);
    auto reflectAcrossAxis = [&](double x, double y) -> std::pair<double, double> {
        const double proj = x * ux + y * uy;
        return {2.0 * proj * ux - x, 2.0 * proj * uy - y};
    };

    // Case A: 2 Points + 30° Centerline
    {
        Sketch sk(1, Geometry::Plane::XY());
        auto* ax0 = sk.addPoint(0.0, 0.0);
        auto* ax1 = sk.addPoint(100.0 * ux, 100.0 * uy);
        auto* axis = sk.addLine(ax0, ax1);
        axis->setConstruction(true);
        sk.addFixedConstraint(ax0->id());
        sk.addFixedConstraint(ax1->id());

        auto* pA = sk.addPoint(20.0, 50.0);
        sk.addFixedConstraint(pA->id());
        auto* pB = sk.addPoint(55.0, -10.0); // rough initial guess

        const auto res = SketchRelationOps::applyRelation(sk, SketchRelationKind::Symmetric, {pA->id(), pB->id(), axis->id()});
        assert(res.success && res.createdConstraintIds.size() == 1);
        assert(sk.solve());

        const auto [rx, ry] = reflectAcrossAxis(pA->x(), pA->y());
        assert(nearVal(pB->x(), rx, 1e-4));
        assert(nearVal(pB->y(), ry, 1e-4));
    }

    // Case B: 2 Lines + 30° Centerline (L2 drawn in REVERSED endpoint order to verify anti-180° twist!)
    {
        Sketch sk(2, Geometry::Plane::XY());
        auto* ax0 = sk.addPoint(0.0, 0.0);
        auto* ax1 = sk.addPoint(100.0 * ux, 100.0 * uy);
        auto* axis = sk.addLine(ax0, ax1);
        axis->setConstruction(true);
        sk.addFixedConstraint(ax0->id());
        sk.addFixedConstraint(ax1->id());

        auto* a0 = sk.addPoint(10.0, 40.0);
        auto* a1 = sk.addPoint(40.0, 65.0);
        auto* l1 = sk.addLine(a0, a1);
        sk.addFixedConstraint(a0->id());
        sk.addFixedConstraint(a1->id());

        const auto [r0x, r0y] = reflectAcrossAxis(a0->x(), a0->y());
        const auto [r1x, r1y] = reflectAcrossAxis(a1->x(), a1->y());
        // Intentionally reverse b0/b1 near r1/r0 and perturb them
        auto* b0 = sk.addPoint(r1x + 4.0, r1y - 3.0);
        auto* b1 = sk.addPoint(r0x - 3.0, r0y + 5.0);
        auto* l2 = sk.addLine(b0, b1);

        const auto res = SketchRelationOps::applyRelation(sk, SketchRelationKind::Symmetric, {l1->id(), l2->id(), axis->id()});
        assert(res.success && res.createdConstraintIds.size() == 2);
        assert(sk.solve());
        // Must have paired b0 with a1 (r1) and b1 with a0 (r0) — ZERO 180° twist!
        assert(nearVal(b0->x(), r1x, 1e-4) && nearVal(b0->y(), r1y, 1e-4));
        assert(nearVal(b1->x(), r0x, 1e-4) && nearVal(b1->y(), r0y, 1e-4));
    }

    // Case C: 2 Circles + Centerline
    {
        Sketch sk(3, Geometry::Plane::XY());
        auto* ax0 = sk.addPoint(0.0, -50.0);
        auto* ax1 = sk.addPoint(0.0, 50.0);
        auto* axis = sk.addLine(ax0, ax1);
        axis->setConstruction(true);
        sk.addFixedConstraint(ax0->id());
        sk.addFixedConstraint(ax1->id());

        auto* c1 = sk.addCircle(30.0, 20.0, 12.0);
        sk.addFixedConstraint(c1->center()->id());
        sk.addRadiusConstraint(c1->id(), 12.0);
        auto* c2 = sk.addCircle(-24.0, 26.0, 8.0);

        const auto res = SketchRelationOps::applyRelation(sk, SketchRelationKind::Symmetric, {c1->id(), c2->id(), axis->id()});
        assert(res.success && res.createdConstraintIds.size() == 2);
        assert(sk.solve());
        assert(nearVal(c2->center()->x(), -30.0, 1e-4));
        assert(nearVal(c2->center()->y(), 20.0, 1e-4));
        assert(nearVal(c2->radius(), 12.0, 1e-4));
    }
}

// 3. Collinear, Concentric, Midpoint, Tangent, Equal + degenerate crash guard
void testCoreRelationsAndDegenerateGuards()
{
    Sketch sk(1, Geometry::Plane::XY());
    auto* a0 = sk.addPoint(0.0, 0.0);
    auto* a1 = sk.addPoint(40.0, 20.0);
    auto* l1 = sk.addLine(a0, a1);
    sk.addFixedConstraint(a0->id());
    sk.addFixedConstraint(a1->id());

    // Collinear
    auto* b0 = sk.addPoint(60.0, 35.0);
    auto* b1 = sk.addPoint(90.0, 52.0);
    auto* l2 = sk.addLine(b0, b1);
    assert(SketchRelationOps::applyRelation(sk, SketchRelationKind::Collinear, {l1->id(), l2->id()}).success);
    assert(sk.solve());
    // Line 1 is y = 0.5*x => b0 and b1 must lie on y = 0.5*x
    assert(nearVal(b0->y(), 0.5 * b0->x(), 1e-3));
    assert(nearVal(b1->y(), 0.5 * b1->x(), 1e-3));

    // Midpoint
    auto* midPt = sk.addPoint(12.0, 25.0);
    assert(SketchRelationOps::applyRelation(sk, SketchRelationKind::Midpoint, {midPt->id(), l1->id()}).success);
    assert(sk.solve());
    assert(nearVal(midPt->x(), 20.0, 1e-4) && nearVal(midPt->y(), 10.0, 1e-4));

    // Concentric + Equal
    auto* cir1 = sk.addCircle(80.0, -30.0, 15.0);
    sk.addFixedConstraint(cir1->center()->id());
    sk.addRadiusConstraint(cir1->id(), 15.0);
    auto* cir2 = sk.addCircle(86.0, -24.0, 9.0);
    assert(SketchRelationOps::applyRelation(sk, SketchRelationKind::Concentric, {cir1->id(), cir2->id()}).success);
    assert(SketchRelationOps::applyRelation(sk, SketchRelationKind::Equal, {cir1->id(), cir2->id()}).success);
    assert(sk.solve());
    assert(nearVal(cir2->center()->x(), 80.0, 1e-4) && nearVal(cir2->center()->y(), -30.0, 1e-4));
    assert(nearVal(cir2->radius(), 15.0, 1e-4));

    // Degenerate zero-length axis & identical points MUST reject cleanly without abort()
    auto* z0 = sk.addPoint(5.0, 5.0);
    auto* z1 = sk.addPoint(5.0, 5.0);
    auto* zeroAxis = sk.addLine(z0, z1);
    zeroAxis->setConstruction(true);
    assert(!SketchRelationOps::applyRelation(sk, SketchRelationKind::Symmetric, {a0->id(), b0->id(), zeroAxis->id()}).success);
    assert(!SketchRelationOps::applyRelation(sk, SketchRelationKind::Symmetric, {a0->id(), a0->id(), l1->id()}).success);
    assert(sk.solve());
}

// 4. Widget tests: SketchInContextRelationPopup (1366x768 clamp, avoid card, >120px auto-hide) &
//    SketchRelationBadgeOverlay (hover, click select, Delete single constraint + QUndoStack Undo/Redo)
void testPopupLayoutAndClickableBadgeDeleteUndo()
{
    QWidget viewport;
    viewport.resize(1366, 768);
    viewport.show();

    Sketch sk(1, Geometry::Plane::XY());
    auto* l1 = sk.addLine(0.0, 0.0, 60.0, 10.0);
    auto* l2 = sk.addLine(0.0, 40.0, 60.0, 50.0);
    const auto opts = SketchRelationOps::evaluateValidRelations(sk, {l1->id(), l2->id()});
    assert(opts.size() >= 4);

    SketchInContextRelationPopup popup(&viewport);
    const QRect fakeCard(1100, 60, 240, 320);

    // Anchor right at bottom-right corner colliding with card -> must clamp inside 1366x768 & NOT intersect fakeCard!
    popup.showNear(QPoint(1320, 300), opts, fakeCard);
    assert(popup.isVisible());
    assert(viewport.rect().contains(popup.geometry()));
    assert(!popup.geometry().intersects(fakeCard));

    // Auto-hide check: cursor inside or near (<=120px) stays open; >120px triggers auto-hide
    const QPoint center = popup.geometry().center();
    assert(!popup.shouldAutoHideForCursor(center, 120));
    assert(popup.shouldAutoHideForCursor(QPoint(10, 10), 120));
    popup.dismiss();
    assert(!popup.isVisible());

    // Interactive Badge Overlay + QUndoStack single-constraint Delete & Undo/Redo
    PartDocument doc;
    Sketch* docSk = doc.addSketch(Geometry::Plane::XY());
    auto* dl1 = docSk->addLine(0.0, 0.0, 80.0, 5.0);
    auto* dl2 = docSk->addLine(0.0, 30.0, 80.0, 35.0);

    QUndoStack undoStack;
    SketchConstraintController scCtrl(&viewport, nullptr, nullptr, [docSk]() { return docSk; });
    scCtrl.setUndoContext(&undoStack, &doc, nullptr, nullptr);

    const int cidH = scCtrl.addConstraintUndoable(Solver::ConstraintType::Horizontal, dl1->id(), -1, 0.0, QStringLiteral("Horizontal"));
    const int cidP = scCtrl.addConstraintUndoable(Solver::ConstraintType::Parallel, dl1->id(), dl2->id(), 0.0, QStringLiteral("Parallel"));
    assert(cidH > 0 && cidP > 0);
    assert(docSk->constraints().size() == 2);

    SketchRelationBadgeOverlay overlay(&viewport);
    int deletedCid = -1;
    QObject::connect(&overlay, &SketchRelationBadgeOverlay::deleteConstraintRequested,
                     &scCtrl, [&scCtrl, &deletedCid](int cid) {
                         if (scCtrl.removeConstraintUndoable(cid)) deletedCid = cid;
                     });

    auto mockProject = [](double u, double v, QPoint& out) -> bool {
        out = QPoint(static_cast<int>(200.0 + u * 2.0), static_cast<int>(400.0 - v * 2.0));
        return true;
    };
    overlay.refreshFromSketch(*docSk, mockProject);
    assert(overlay.badgeCount() == 2);

    // Hit-test the Parallel badge, select it, and press Delete -> removes ONLY cidP!
    const QRect parallelRect = overlay.badgeRectForConstraint(cidP);
    assert(!parallelRect.isEmpty());
    assert(overlay.hitTestConstraintAt(parallelRect.center()) == cidP);
    assert(overlay.selectConstraint(cidP));
    assert(overlay.selectedConstraintId() == cidP);
    assert(overlay.triggerDeleteSelected());
    assert(deletedCid == cidP);
    assert(docSk->constraints().size() == 1);
    assert(docSk->constraint(cidH) != nullptr);
    assert(docSk->constraint(cidP) == nullptr);

    // Undo restores cidP; Redo removes cidP again!
    undoStack.undo();
    assert(docSk->constraints().size() == 2);
    assert(docSk->constraint(cidP) != nullptr);
    undoStack.redo();
    assert(docSk->constraints().size() == 1);
    assert(docSk->constraint(cidP) == nullptr);
}

} // namespace

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testRelationMatrixAllCombos();
    testSymmetricAcrossTiltedCenterline();
    testCoreRelationsAndDegenerateGuards();
    testPopupLayoutAndClickableBadgeDeleteUndo();

    std::cout << "[PASS] B1RelationsAndBadgesTest (4/4 suites green)\n";
    return 0;
}
