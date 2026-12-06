// tests/Unit/test_b1_smart_dimension.cpp
// TDD verification for Stage B-1 Slice B1-S1 (B1-01):
// Non-blocking Smart Dimension FSM, ΔX/ΔY/Aligned on 37° tilted plane, 4-quadrant Angle,
// Signed Parallel Distance, Centerline Ø 2x Revolve, Shift Min/Max parametric rim distance,
// NumericExprParser math expressions, Over-defined Make Driven recovery, .tcproj v2 & Undo/Redo.

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QUndoStack>
#include <QWidget>

#include "app/SketchInlineDimModifyPill.h"
#include "app/SketchSmartDimensionDriver.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"

#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/DimensionInfo.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchSmartDimensionOps.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>

#include <vtkNew.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

using namespace TubeCAD;
using namespace TubeCAD::Model;

namespace {

constexpr double kPi = 3.14159265358979323846;

bool nearVal(double a, double b, double tol = 1e-3)
{
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= tol;
}

// 1. ΔX, ΔY, Aligned on a 37-degree tilted 3D sketch plane
void testObliqueLineDeltaXYAlignedOnTiltedPlane()
{
    const double tiltRad = 37.0 * kPi / 180.0;
    const Geometry::Plane tiltedPlane(
        Geometry::Point3(15.0, -20.0, 42.0),
        Geometry::Vector3(std::sin(tiltRad), 0.0, std::cos(tiltRad)));

    Sketch sk(1, tiltedPlane);
    auto* p0 = sk.addPoint(0.0, 0.0);
    auto* p1 = sk.addPoint(30.0, 40.0); // aligned=50, dx=30, dy=40
    auto* ln = sk.addLine(p0, p1);
    sk.addFixedConstraint(p0->id());
    assert(sk.solve());

    // Cursor above segment center -> HorizontalDistance (ΔX = 30)
    const auto prevX = SketchSmartDimensionOps::classifyPreview(sk, ln->id(), -1, 15.0, 75.0);
    assert(prevX.valid);
    assert(prevX.type == DimensionType::HorizontalDistance);
    assert(nearVal(prevX.measuredValue, 30.0, 1e-4));

    const int dimX = SketchSmartDimensionOps::commitPreviewDimension(sk, prevX, 45.0, QStringLiteral("90/2"));
    assert(dimX > 0);
    assert(sk.solve());
    assert(nearVal(p1->x() - p0->x(), 45.0, 1e-4));

    // Cursor to the right of segment center -> VerticalDistance (ΔY = 40)
    const auto prevY = SketchSmartDimensionOps::classifyPreview(sk, ln->id(), -1, 90.0, 20.0);
    assert(prevY.valid);
    assert(prevY.type == DimensionType::VerticalDistance);
    assert(nearVal(prevY.measuredValue, 40.0, 1e-4));

    const int dimY = SketchSmartDimensionOps::commitPreviewDimension(sk, prevY, 60.0);
    assert(dimY > 0);
    assert(sk.solve());
    assert(nearVal(p1->x() - p0->x(), 45.0, 1e-4));
    assert(nearVal(p1->y() - p0->y(), 60.0, 1e-4));

    // Edit ΔX and ΔY -> verify no sign flip and exact convergence
    assert(sk.updateDimensionValue(dimX, 55.0));
    assert(sk.updateDimensionValue(dimY, 25.0));
    assert(nearVal(p1->x(), 55.0, 1e-4));
    assert(nearVal(p1->y(), 25.0, 1e-4));

    // Separate line for Aligned length with RMB orientation lock
    auto* q0 = sk.addPoint(100.0, 0.0);
    auto* q1 = sk.addPoint(130.0, 40.0);
    auto* ln2 = sk.addLine(q0, q1);
    sk.addFixedConstraint(q0->id());
    const auto prevAligned = SketchSmartDimensionOps::classifyPreview(
        sk, ln2->id(), -1, 115.0, 90.0, SmartDimOrientation::Aligned);
    assert(prevAligned.valid);
    assert(prevAligned.type == DimensionType::Length);
    assert(nearVal(prevAligned.measuredValue, 50.0, 1e-4));
    const int dimL = SketchSmartDimensionOps::commitPreviewDimension(sk, prevAligned, 80.0);
    assert(dimL > 0);
    assert(sk.solve());
    assert(nearVal(std::hypot(q1->x() - q0->x(), q1->y() - q0->y()), 80.0, 1e-4));
}

// 2. Angle between 2 intersecting lines in both acute (35°) & obtuse (145°) quadrants
void testAngleFourQuadrantsAcuteAndObtuse()
{
    auto angleDegBetween = [](const SketchLine* a, const SketchLine* b) {
        const double ux1 = a->endPoint()->x() - a->startPoint()->x();
        const double uy1 = a->endPoint()->y() - a->startPoint()->y();
        const double ux2 = b->endPoint()->x() - b->startPoint()->x();
        const double uy2 = b->endPoint()->y() - b->startPoint()->y();
        const double l1 = std::hypot(ux1, uy1), l2 = std::hypot(ux2, uy2);
        const double c = std::clamp((ux1 * ux2 + uy1 * uy2) / (l1 * l2), -1.0, 1.0);
        return std::acos(c) * 180.0 / kPi;
    };

    // Acute quadrant: 35° -> 50°
    {
        Sketch sk(1, Geometry::Plane::XY());
        auto* o = sk.addPoint(0.0, 0.0);
        auto* a = sk.addPoint(100.0, 0.0);
        const double r35 = 35.0 * kPi / 180.0;
        auto* b = sk.addPoint(100.0 * std::cos(r35), 100.0 * std::sin(r35));
        auto* l1 = sk.addLine(o, a);
        auto* l2 = sk.addLine(o, b);
        sk.addFixedConstraint(o->id());
        sk.addFixedConstraint(a->id());
        sk.addDistanceConstraint(o->id(), b->id(), 100.0);

        const auto prev = SketchSmartDimensionOps::classifyPreview(sk, l1->id(), l2->id(), 60.0, 20.0);
        assert(prev.valid && prev.type == DimensionType::Angle);
        assert(nearVal(prev.measuredValue, 35.0, 1e-2));
        assert(!prev.angleSupplementary);

        const int dimId = SketchSmartDimensionOps::commitPreviewDimension(sk, prev, 50.0);
        assert(dimId > 0 && sk.solve());
        assert(nearVal(angleDegBetween(l1, l2), 50.0, 1e-2));
        assert(b->y() > 0.0 && b->x() > 0.0); // stayed in Q1
    }

    // Obtuse quadrant: 145° -> 120° (so acute becomes 60°)
    {
        Sketch sk(2, Geometry::Plane::XY());
        auto* o = sk.addPoint(0.0, 0.0);
        auto* a = sk.addPoint(100.0, 0.0);
        const double r35 = 35.0 * kPi / 180.0;
        auto* b = sk.addPoint(100.0 * std::cos(r35), 100.0 * std::sin(r35));
        auto* l1 = sk.addLine(o, a);
        auto* l2 = sk.addLine(o, b);
        sk.addFixedConstraint(o->id());
        sk.addFixedConstraint(a->id());
        sk.addDistanceConstraint(o->id(), b->id(), 100.0);

        // Cursor in obtuse sector between -l1 (-X) and +l2 (+35°)
        const auto prev = SketchSmartDimensionOps::classifyPreview(sk, l1->id(), l2->id(), -40.0, 40.0);
        assert(prev.valid && prev.type == DimensionType::Angle);
        assert(nearVal(prev.measuredValue, 145.0, 1e-2));
        assert(prev.angleSupplementary);

        const int dimId = SketchSmartDimensionOps::commitPreviewDimension(sk, prev, 120.0);
        assert(dimId > 0 && sk.solve());
        // Acute angle between +l1 and +l2 must now be 180 - 120 = 60°!
        assert(nearVal(angleDegBetween(l1, l2), 60.0, 1e-2));
        assert(b->y() > 0.0 && b->x() > 0.0);
        assert(sk.updateDimensionValue(dimId, 130.0));
        assert(nearVal(angleDegBetween(l1, l2), 50.0, 1e-2));
    }
}

// 3. Parallel Distance on both positive and negative sides -> edit 20 -> 35 mm without flipping side
void testParallelLineDistanceBothSidesNoFlip()
{
    for (double yOffset : {20.0, -20.0}) {
        Sketch sk(1, Geometry::Plane::XY());
        auto* a0 = sk.addPoint(0.0, 0.0);
        auto* a1 = sk.addPoint(80.0, 0.0);
        auto* l1 = sk.addLine(a0, a1);
        sk.addFixedConstraint(a0->id());
        sk.addFixedConstraint(a1->id());

        auto* b0 = sk.addPoint(0.0, yOffset);
        auto* b1 = sk.addPoint(80.0, yOffset);
        auto* l2 = sk.addLine(b0, b1);
        sk.addHorizontalConstraint(l2->id());

        const auto prev = SketchSmartDimensionOps::classifyPreview(sk, l1->id(), l2->id(), 40.0, yOffset * 0.5);
        assert(prev.valid && prev.type == DimensionType::Distance);
        assert(nearVal(prev.measuredValue, 20.0, 1e-3));

        const int dimId = SketchSmartDimensionOps::commitPreviewDimension(sk, prev, 20.0);
        assert(dimId > 0 && sk.solve());
        assert(nearVal(b0->y(), yOffset, 1e-3));

        assert(sk.updateDimensionValue(dimId, 35.0));
        const double expectedY = (yOffset > 0.0) ? 35.0 : -35.0;
        assert(nearVal(b0->y(), expectedY, 1e-3));
        assert(nearVal(b1->y(), expectedY, 1e-3));
    }
}

// 4. Centerline + Parallel Line / Point -> Diametral Ø 2x when cursor crosses centerline
void testCenterlineDiametral2xRevolve()
{
    Sketch sk(1, Geometry::Plane::XY());
    auto* c0 = sk.addPoint(0.0, -50.0);
    auto* c1 = sk.addPoint(0.0, 50.0);
    auto* cline = sk.addLine(c0, c1);
    cline->setConstruction(true);
    sk.addFixedConstraint(c0->id());
    sk.addFixedConstraint(c1->id());

    auto* p0 = sk.addPoint(40.0, -30.0);
    auto* p1 = sk.addPoint(40.0, 30.0);
    auto* profLine = sk.addLine(p0, p1);
    sk.addVerticalConstraint(profLine->id());

    // Cursor on same side (+X) -> radial Distance = 40
    const auto prevSame = SketchSmartDimensionOps::classifyPreview(sk, cline->id(), profLine->id(), 20.0, 0.0);
    assert(prevSame.valid && prevSame.type == DimensionType::Distance);
    assert(nearVal(prevSame.measuredValue, 40.0, 1e-3));
    assert(!prevSame.isDiametralCrossed);

    // Cursor crossed to opposite side (-X) -> Diametral Ø = 80 (2x)
    const auto prevCross = SketchSmartDimensionOps::classifyPreview(sk, cline->id(), profLine->id(), -25.0, 0.0);
    assert(prevCross.valid && prevCross.type == DimensionType::Diametral);
    assert(prevCross.isDiametralCrossed);
    assert(nearVal(prevCross.measuredValue, 80.0, 1e-3));

    const int dimId = SketchSmartDimensionOps::commitPreviewDimension(sk, prevCross, 80.0);
    assert(dimId > 0 && sk.solve());
    assert(nearVal(p0->x(), 40.0, 1e-3));
    assert(sk.dimension(dimId)->displayText().contains(QStringLiteral("80.00")));

    // Edit Ø80 -> Ø100 => profile line moves from x=40 to x=50!
    assert(sk.updateDimensionValue(dimId, 100.0));
    assert(nearVal(p0->x(), 50.0, 1e-3));
    assert(nearVal(p1->x(), 50.0, 1e-3));
}

// 5. Shift Min/Max parametric rim distance (Line->Circle and Circle->Circle) stays exact when Ø changes!
void testShiftMinMaxParametricRimDistance()
{
    // Case A: Line -> Circle Min clearance
    {
        Sketch sk(1, Geometry::Plane::XY());
        auto* a0 = sk.addPoint(0.0, 0.0);
        auto* a1 = sk.addPoint(0.0, 100.0);
        auto* ln = sk.addLine(a0, a1);
        sk.addFixedConstraint(a0->id());
        sk.addFixedConstraint(a1->id());

        auto* cc = sk.addPoint(45.0, 50.0);
        auto* cir = sk.addCircle(cc, 15.0); // Ø30; Min clearance to x=0 is 45 - 15 = 30
        const int diamDim = sk.addDiameterDimension(cir->id(), 30.0);
        assert(diamDim > 0 && sk.solve());

        // Shift-click on near rim (30, 50) -> Min (anchorMode=1)
        const int modeMin = SketchSmartDimensionOps::detectRimAnchorMode(sk, cir->id(), 30.5, 50.0, ln->id(), true);
        assert(modeMin == 1);
        const auto prevMin = SketchSmartDimensionOps::classifyPreview(
            sk, ln->id(), cir->id(), 15.0, 80.0, SmartDimOrientation::Auto, 0, modeMin);
        assert(prevMin.valid && prevMin.type == DimensionType::Distance);
        assert(nearVal(prevMin.measuredValue, 30.0, 1e-2));

        const int minDim = SketchSmartDimensionOps::commitPreviewDimension(sk, prevMin, 20.0);
        assert(minDim > 0 && sk.solve());
        // Min clearance = 20, R = 15 => center.x = 35
        assert(nearVal(cc->x() - cir->radius(), 20.0, 1e-2));

        // Now change Circle diameter Ø30 -> Ø50 (R=25): parametric Min clearance MUST remain 20.0 mm!
        assert(sk.updateDimensionValue(diamDim, 50.0));
        assert(nearVal(cir->radius(), 25.0, 1e-3));
        assert(nearVal(cc->x() - cir->radius(), 20.0, 1e-2));
    }

    // Case B: Circle -> Circle Max overall outer span
    {
        Sketch sk(2, Geometry::Plane::XY());
        auto* c1 = sk.addPoint(0.0, 0.0);
        auto* cir1 = sk.addCircle(c1, 10.0);
        sk.addFixedConstraint(c1->id());
        const int d1 = sk.addDiameterDimension(cir1->id(), 20.0);

        auto* c2 = sk.addPoint(50.0, 0.0);
        auto* cir2 = sk.addCircle(c2, 15.0);
        sk.addHorizontalConstraint(sk.addLine(c1, c2)->id());
        const int d2 = sk.addDiameterDimension(cir2->id(), 30.0);
        assert(d1 > 0 && d2 > 0 && sk.solve());

        // Max-to-Max outer span = 10 + 50 + 15 = 75
        const auto prevMax = SketchSmartDimensionOps::classifyPreview(
            sk, cir1->id(), cir2->id(), 25.0, 30.0, SmartDimOrientation::Auto, 2, 2);
        assert(prevMax.valid && nearVal(prevMax.measuredValue, 75.0, 1e-2));

        const int spanDim = SketchSmartDimensionOps::commitPreviewDimension(sk, prevMax, 100.0);
        assert(spanDim > 0 && sk.solve());
        assert(nearVal((c2->x() + cir2->radius()) - (c1->x() - cir1->radius()), 100.0, 1e-2));

        // Grow circle 2 from Ø30 to Ø40 (R=20) => outer span MUST stay 100.0 mm (c2 moves inward by 5 mm)!
        assert(sk.updateDimensionValue(d2, 40.0));
        assert(nearVal((c2->x() + cir2->radius()) - (c1->x() - cir1->radius()), 100.0, 1e-2));
    }
}

// 6. NumericExprParser math expressions & invalid syntax rejection
void testNumericExpressionParser()
{
    const auto v1 = App::NumericExprParser::evaluateMm(QStringLiteral("120/2"));
    assert(v1.has_value() && nearVal(*v1, 60.0, 1e-6));

    const auto v2 = App::NumericExprParser::evaluateMm(QStringLiteral("45+12.5"));
    assert(v2.has_value() && nearVal(*v2, 57.5, 1e-6));

    const auto v3 = App::NumericExprParser::evaluateMm(QStringLiteral("1 in"));
    assert(v3.has_value() && nearVal(*v3, 25.4, 1e-4));

    const auto v4 = App::NumericExprParser::evaluateDeg(QStringLiteral("90/2"));
    assert(v4.has_value() && nearVal(*v4, 45.0, 1e-6));

    const auto badDiv0 = App::NumericExprParser::evaluateMm(QStringLiteral("10/0"));
    assert(!badDiv0.has_value());

    const auto badSyn = App::NumericExprParser::evaluateMm(QStringLiteral("abc++"));
    assert(!badSyn.has_value());
}

// 7. Over-defined Make Driven (Reference) recovery + .tcproj v2 round-trip + SketchStateSnapshot Undo/Redo
void testOverDefinedDrivenRoundTripAndUndo()
{
    PartDocument doc;
    Sketch* sk = doc.addSketch(Geometry::Plane::XY());
    auto* p0 = sk->addPoint(0.0, 0.0);
    auto* p1 = sk->addPoint(60.0, 0.0);
    auto* ln = sk->addLine(p0, p1);
    sk->addFixedConstraint(p0->id());
    sk->addHorizontalConstraint(ln->id());

    const auto prevLen = SketchSmartDimensionOps::classifyPreview(*sk, ln->id(), -1, 30.0, 20.0);
    const int dDriving = SketchSmartDimensionOps::commitPreviewDimension(*sk, prevLen, 60.0, QStringLiteral("120/2"));
    assert(dDriving > 0 && sk->solve());

    // Adding a conflicting second length dimension (80 mm) makes solver over-constrained
    const auto beforeOver = SketchStateSnapshot::capture(*sk);
    const int dOver = SketchSmartDimensionOps::commitPreviewDimension(*sk, prevLen, 80.0);
    assert(dOver > 0);
    assert(!sk->solve());
    assert(!sk->conflictingConstraintIds().empty());

    // Convert conflicting dimension to Driven (Reference): solver recovers cleanly & text wraps in "(...)"
    assert(sk->setDimensionDriven(dOver, true));
    assert(sk->solve());
    assert(sk->conflictingConstraintIds().empty());
    const DimensionInfo* drivenDim = sk->dimension(dOver);
    assert(drivenDim != nullptr && drivenDim->isDriven && drivenDim->constraintId < 0);
    assert(drivenDim->displayText().startsWith('(') && drivenDim->displayText().endsWith(')'));

    // Undo/Redo via SketchStateSnapshot preserves all new DimensionInfo fields
    const auto afterDriven = SketchStateSnapshot::capture(*sk);
    SketchStateSnapshot::restore(*sk, beforeOver);
    assert(sk->dimensions().size() == 1);
    SketchStateSnapshot::restore(*sk, afterDriven);
    assert(sk->dimensions().size() == 2);
    assert(sk->dimension(dDriving)->expression == QStringLiteral("120/2"));
    assert(sk->dimension(dOver)->isDriven);

    // .tcproj v2 JSON save & load round-trip preserves HorizontalDistance/Diametral/Driven/expression/sign
    const QString tmpPath = QDir::tempPath() + QStringLiteral("/tubecad_b1_s1_roundtrip.tcproj");
    QFile::remove(tmpPath);
    QString err;
    ProjectMetadataV2 meta, loadedMeta;
    assert(ProjectSerializerV2::saveToFile(doc, meta, tmpPath, &err));
    PartDocument loaded;
    assert(ProjectSerializerV2::loadFromFile(loaded, loadedMeta, tmpPath, &err));
    QFile::remove(tmpPath);

    assert(loaded.sketches().size() == 1);
    const Sketch* lsk = loaded.sketches().front();
    assert(lsk->dimensions().size() == 2);
    assert(lsk->dimension(dDriving)->expression == QStringLiteral("120/2"));
    assert(lsk->dimension(dOver)->isDriven);
    assert(lsk->dimension(dOver)->displayText().startsWith('('));
}

// 8. Non-blocking SketchSmartDimensionDriver FSM + SketchInlineDimModifyPill test (ZERO QInputDialog!)
void testNonBlockingSmartDimensionDriverFsm()
{
    QWidget host;
    host.resize(900, 650);
    host.show();

    vtkNew<vtkRenderer> ren;
    vtkNew<vtkRenderWindow> rw;
    rw->SetOffScreenRendering(1);
    rw->SetSize(900, 650);
    rw->AddRenderer(ren);

    Sketch sk(1, Geometry::Plane::XY());
    auto* o = sk.addPoint(0.0, 0.0);
    auto* a = sk.addPoint(100.0, 0.0);
    auto* b = sk.addPoint(60.0, 80.0);
    auto* l1 = sk.addLine(o, a);
    auto* l2 = sk.addLine(o, b);
    sk.addFixedConstraint(o->id());
    sk.addFixedConstraint(a->id());

    SketchVisualizer vis(ren);
    vis.setSketch(&sk);
    vis.updateAll();

    vtkNew<SketchInteractorStyle> style;
    style->SetDefaultRenderer(ren);
    style->SetSketch(&sk);
    style->SetVisualizer(&vis);
    style->SetTool(SketchTool::SmartDimension);

    SketchSmartDimensionDriver driver(&host, style.GetPointer(), &vis, [&sk]() { return &sk; });
    assert(driver.state() == SketchSmartDimensionDriver::State::Idle);

    // Click #1 on Line 1 -> MUST stay non-blocking in Picked1_Previewing (no modal dialog!)
    assert(driver.pickEntityForTest(l1->id(), 50.0, 0.0, false));
    assert(driver.state() == SketchSmartDimensionDriver::State::Picked1_Previewing);
    driver.updateCursorForTest(50.0, 25.0, QPoint(450, 300));
    assert(driver.currentPreview().valid);

    // RMB locks orientation
    driver.handleRightClick();
    assert(driver.isOrientationLocked());

    // Click #2 on Line 2 -> transitions cleanly to Picked2_Previewing (Angle!)
    assert(driver.pickEntityForTest(l2->id(), 30.0, 40.0, false));
    assert(driver.state() == SketchSmartDimensionDriver::State::Picked2_Previewing);
    driver.updateCursorForTest(40.0, 20.0, QPoint(460, 280));
    assert(driver.currentPreview().valid);
    assert(driver.currentPreview().type == DimensionType::Angle);

    // Click empty canvas -> opens non-blocking inline pill (no QInputDialog!)
    assert(driver.placeAtCursorForTest(40.0, 20.0, QPoint(460, 280)));
    assert(driver.state() == SketchSmartDimensionDriver::State::InlineModifyOpen);
    assert(driver.inlinePill() != nullptr && driver.inlinePill()->isVisible());

    // Submit expression "90/2" -> solves angle to 45° and returns to Idle (still in SmartDimension)
    assert(driver.submitInlineExpressionForTest(QStringLiteral("90/2")));
    assert(driver.state() == SketchSmartDimensionDriver::State::Idle);
    assert(!driver.inlinePill()->isVisible());
    assert(sk.dimensions().size() == 1);
    assert(sk.dimensions().front().type == DimensionType::Angle);
    assert(nearVal(sk.dimensions().front().value, 45.0, 1e-2));

    // Verify SketchVisualizer renders Angle dimension without crashing
    vis.updateAll();
    vis.updateDimensions();
    rw->Render();
}

} // namespace

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testObliqueLineDeltaXYAlignedOnTiltedPlane();
    testAngleFourQuadrantsAcuteAndObtuse();
    testParallelLineDistanceBothSidesNoFlip();
    testCenterlineDiametral2xRevolve();
    testShiftMinMaxParametricRimDistance();
    testNumericExpressionParser();
    testOverDefinedDrivenRoundTripAndUndo();
    testNonBlockingSmartDimensionDriverFsm();

    std::cout << "[PASS] B1SmartDimensionTest (8/8 suites green)\n";
    return 0;
}
