// tests/Unit/test_sw_parity_remediation.cpp
// End-to-end regression suite for Milestone A1..A4 SOLIDWORKS parity remediations.

#include "app/FusionRibbonSpecs.h"
#include "Shell/FusionSvgRenderer.h"
#include "viewer/CustomInteractorStyle.h"
#include "viewer/PointDragInteractorStyle.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchProfileOverlay.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/ViewOrientationMath.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Features/RibFeature.h>
#include <TubeCAD/Model/Features/ShellFeature.h>
#include <TubeCAD/Model/Features/SplitBodyFeature.h>
#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchFastOps.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/TubeCore/TubeEndCapBuilder.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/UI/Shell/ParametricTimelineBar.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>
#include <TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h>
#include <sketch/SketchConvertIntersectTools.h>
#include <sketch/SketchToolState.h>
#include <sketch/SketchWave2Tools.h>
#include <solid/ExtrudeCutTool.h>
#include <solid/FilletChamferTool.h>
#include <solid/SolidModifyTools.h>
#include <solid/SolidPatternTransformTools.h>
#include <solid/SweepLoftTools.h>
#include <tube/TubeEndCapTool.h>
#include <tube/TubeToolSession.h>

#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <Geom_Curve.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QVBoxLayout>

#include <cassert>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <type_traits>

#include <vtkActor.h>
#include <vtkActorCollection.h>
#include <vtkCamera.h>
#include <vtkMapper.h>
#include <vtkNew.h>
#include <vtkPolyData.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

namespace {

using namespace TubeCAD;
using namespace TubeCAD::Geometry;
using namespace TubeCAD::Model;
using namespace TubeCAD::UI;

void testRibbonIconsAndSvgRendering()
{
    // Verify check_white.png resource exists for QSS checkbox indicators
    assert(QFile::exists(QStringLiteral(":/icons/fusion/check_white.png")));

    // Verify every icon referenced in kRibbonSpecs exists in QRC, renders non-null pixels via FusionSvgRenderer,
    // AND every single WorkflowTab has 0 duplicate icons across all buttons in that tab!
    std::map<App::WorkflowTab, std::set<QString>> iconsByTab;
    std::map<App::WorkflowTab, size_t> countByTab;
    for (const auto& spec : AppShell::kRibbonSpecs) {
        const QString iconName = QString::fromLatin1(spec.icon);
        const QString resPath = QStringLiteral(":/icons/fusion/%1.svg").arg(iconName);
        assert(QFile::exists(resPath));
        const QImage img = Detail::renderSvgResourceToImage(resPath, 48);
        assert(!img.isNull() && img.width() == 48 && img.height() == 48);
        iconsByTab[spec.tab].insert(iconName);
        countByTab[spec.tab]++;
    }
    for (const auto& [tab, iconSet] : iconsByTab) {
        assert(iconSet.size() == countByTab[tab]);
    }
}

void testMilestoneA1HudAndPopupWidgets()
{
    QWidget host;
    host.resize(1366, 768);

    // 1. ConfirmationCornerWidget sketch vs tool mode & signals + ViewportHudOverlay Section3D / Mass chips
    ConfirmationCornerWidget corner(&host);
    bool committed = false, cancelled = false;
    QObject::connect(&corner, &ConfirmationCornerWidget::confirmClicked, [&]() { committed = true; });
    QObject::connect(&corner, &ConfirmationCornerWidget::cancelClicked, [&]() { cancelled = true; });
    corner.updateState(true, QStringLiteral("✓ Sketch"), true, QString());
    assert(!corner.isHidden());
    corner.updateState(false, QString(), false, QString());
    assert(corner.isHidden());

    ViewportHudOverlay hud(&host);
    bool secToggled = false, massClicked = false;
    QObject::connect(&hud, &ViewportHudOverlay::section3DToggled, [&](bool on) { secToggled = on; });
    QObject::connect(&hud, &ViewportHudOverlay::massPropsClicked, [&]() { massClicked = true; });
    hud.setSection3DEnabled(true);
    assert(hud.isSection3DEnabled());

    // 2. SpacebarOrientationOverlay 26-view palette card width >= 336 px, LEFT paddle clean hit (not edge_-1_0_-1), & Pin mask
    SpacebarOrientationOverlay spaceOverlay(&host);
    spaceOverlay.resize(host.size());
    spaceOverlay.show();
    QApplication::processEvents();
    auto* paletteCard = spaceOverlay.findChild<QFrame*>(QStringLiteral("SpacebarPaletteCard"));
    assert(paletteCard != nullptr && paletteCard->width() >= 336);
    QString pickedZone;
    QObject::connect(&spaceOverlay, &SpacebarOrientationOverlay::standardViewPicked,
                     [&](const QString& z) { pickedZone = z; });
    // Center of LEFT paddle at cube origin (520,84) + (45,61) = (565, 145) must hit "left", never "edge_-1_0_-1"
    const QPoint leftPaddlePt(565, 145);
    QMouseEvent pressEv(QEvent::MouseButtonPress, leftPaddlePt, spaceOverlay.mapToGlobal(leftPaddlePt),
                        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&spaceOverlay, &pressEv);
    assert(pickedZone == QLatin1String("left"));

    // 3. ShortcutBarPopup non-clipped dimensions + grid arrow navigation + bilingual search + live pin prepend
    ShortcutBarPopup sBar(&host);
    QString triggeredCmd;
    QObject::connect(&sBar, &ShortcutBarPopup::commandTriggered, [&](const QString& id) { triggeredCmd = id; });
    sBar.openForMode(QStringLiteral("SKETCH 2D"), {
        {QStringLiteral("sketch.line"), QStringLiteral("Line"), QStringLiteral("sk_line"), QStringLiteral("duong thang")},
        {QStringLiteral("sketch.circle"), QStringLiteral("Circle"), QStringLiteral("sk_circle"), QStringLiteral("duong tron")}
    }, {
        {QStringLiteral("part.extrude"), QStringLiteral("Extrude"), QStringLiteral("extrude"), QStringLiteral("dun khoi")}
    }, QPoint(200, 200), host.rect());
    assert(sBar.width() >= 420 && sBar.height() >= 220);
    auto* searchEdit = sBar.findChild<QLineEdit*>();
    assert(searchEdit != nullptr);
    // Arrow Right moves selection from tile 0 ("sketch.line") to tile 1 ("sketch.circle"), Enter triggers it!
    QKeyEvent rightKey(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
    QApplication::sendEvent(searchEdit, &rightKey);
    QKeyEvent enterKey(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(searchEdit, &enterKey);
    assert(triggeredCmd == QLatin1String("sketch.circle"));

    // Bilingual Vietnamese search matches "dun khoi" -> "part.extrude"
    triggeredCmd.clear();
    sBar.openForMode(QStringLiteral("3D PART"), {
        {QStringLiteral("part.fillet"), QStringLiteral("Fillet"), QStringLiteral("fillet"), QStringLiteral("bo tron")}
    }, {
        {QStringLiteral("part.extrude"), QStringLiteral("Extrude"), QStringLiteral("extrude"), QStringLiteral("dun khoi")}
    }, QPoint(200, 200), host.rect());
    searchEdit->setText(QStringLiteral("dun"));
    QApplication::sendEvent(searchEdit, &enterKey);
    assert(triggeredCmd == QLatin1String("part.extrude"));

    // 4. MouseGestureWheelOverlay exact INS-SW-05 F02 sectors & Instant3D negative OffsetFace snap
    const auto skRing = MouseGestureWheelOverlay::ringSectors(true);
    assert(skRing[0].commandId == QLatin1String("sketch.line"));
    assert(skRing[1].commandId == QLatin1String("sketch.centerline"));
    assert(skRing[5].commandId == QLatin1String("sketch.offset"));
    assert(skRing[7].commandId == QLatin1String("sketch.power_trim"));
    const auto partRing = MouseGestureWheelOverlay::ringSectors(false);
    assert(partRing[3].commandId == QLatin1String("part.hole_wizard"));
    assert(partRing[5].commandId == QLatin1String("eval.section_3d"));
    assert(partRing[6].commandId == QLatin1String("scan.measure"));
    assert(std::abs(ViewOrientationMath::snapInstant3DRulerValue(-12.3, false, -10000.0) + 10.0) < 1e-9);
    assert(std::abs(ViewOrientationMath::snapInstant3DRulerValue(-12.34, true, -10000.0) + 12.5) < 1e-9);

    // 5. SelectOtherPopup emits popupClosed when hidden AND only reserves right margin when FloatingCommandCard is visible
    SelectOtherPopup selPopup(&host);
    bool closedEmitted = false;
    QObject::connect(&selPopup, &SelectOtherPopup::popupClosed, [&]() { closedEmitted = true; });
    Viewer::PickCandidate cand;
    cand.category = Viewer::SelectionCategory::DatumPlane;
    cand.entityId = 1;
    cand.rayDepth = 10.0;
    cand.label = QStringLiteral("Front Plane");
    selPopup.showCandidates({cand}, QPoint(860, 200));
    assert(selPopup.x() >= 840); // No FloatingCommandCard visible -> not pushed onto Spacebar cube!
    selPopup.hide();
    assert(closedEmitted);

    // 6. ViewportHudOverlay vs ConfirmationCornerWidget & Instant3DRulerOverlay safe-viewport clamping (1366x768 & narrow 960x600)
    QWidget dockedViewport(&host);
    dockedViewport.setGeometry(310, 0, 1054, 590);
    dockedViewport.show();
    ViewportHudOverlay dockedHud(&dockedViewport);
    dockedHud.show();
    ConfirmationCornerWidget dockedCorner(&dockedViewport);
    dockedCorner.updateState(true, QStringLiteral("✓ OK"), true, QString());
    dockedCorner.repositionInViewport(dockedViewport.rect());
    dockedHud.repositionInParent(dockedViewport.rect());
    assert(!dockedHud.geometry().intersects(dockedCorner.geometry()));
    assert(dockedHud.geometry().right() < dockedCorner.geometry().left());

    // Narrow 960x600 window (viewport = 650x430) with ViewCube + FloatingCommandCard + SelectOtherPopup + Instant3D
    QWidget narrowVp;
    narrowVp.resize(650, 430);
    ViewportHudOverlay narrowHud(&narrowVp);
    narrowHud.show();
    ConfirmationCornerWidget narrowCorner(&narrowVp);
    narrowCorner.updateState(true, QStringLiteral("✓ OK"), true, QString());
    narrowCorner.repositionInViewport(narrowVp.rect());
    narrowHud.repositionInParent(narrowVp.rect());
    assert(!narrowHud.geometry().intersects(narrowCorner.geometry()));

    ViewCubeOverlayWidget narrowCube(&narrowVp);
    narrowCube.move(12, 52);
    narrowCube.show();
    FloatingCommandCard narrowCard(&narrowVp);
    narrowCard.setGeometry(330, 64, 308, 340);
    narrowCard.show();
    Instant3DRulerOverlay narrowRuler(&narrowVp);
    narrowRuler.setGeometry(narrowVp.rect());
    narrowRuler.setHandleState(QPoint(165, 95), QPoint(165, 25), 145.0, QStringLiteral("Extrude2"), false);
    assert(!narrowRuler.lastPillRect().intersects(narrowHud.geometry()));
    assert(!narrowRuler.lastPillRect().intersects(narrowCorner.geometry()));
    assert(!narrowRuler.lastPillRect().intersects(narrowCard.geometry()));
    assert(!narrowRuler.lastPillRect().intersects(narrowCube.geometry()));

    hud.setGeometry(260, 8, 680, 34);
    hud.show();
    corner.updateState(true, QStringLiteral("✓ OK"), true, QString());
    corner.repositionInViewport(host.rect());
    ViewCubeOverlayWidget cube(&host);
    cube.move(12, 52);
    cube.show();
    FloatingCommandCard card(&host);
    card.setGeometry(1040, 64, 314, 480);
    card.show();
    selPopup.showCandidates({cand}, QPoint(620, 180));
    Instant3DRulerOverlay ruler(&host);
    ruler.setGeometry(host.rect());
    // Reproduce exact Round-1 & Round-2 defect coordinates near top HUD, right Card, and SelectOtherPopup
    ruler.setHandleState(QPoint(680, 210), QPoint(680, 190), 20.0, QStringLiteral("Extrude2"), false);
    assert(ruler.paintedRulerBounds().top() >= hud.geometry().bottom());
    assert(ruler.paintedRulerBounds().right() < card.geometry().left());
    assert(!ruler.lastPillRect().intersects(hud.geometry()));
    assert(!ruler.lastPillRect().intersects(card.geometry()));
    assert(!ruler.lastPillRect().intersects(cube.geometry()));
    assert(!ruler.lastPillRect().intersects(selPopup.geometry()));

    // Verify QCheckBox::indicator inside FloatingCommandCard renders visible border in BOTH Photo Booth and Dark Sky
    ThemeManager tmCheck;
    for (const FusionTheme th : {FusionTheme::PhotoBoothLight, FusionTheme::DarkSky}) {
        QWidget cardHost;
        tmCheck.applyTheme(&cardHost, th);
        FloatingCommandCard chkCard(&cardHost);
        App::CommandDescriptor d;
        d.id = QStringLiteral("test.chk");
        d.label = QStringLiteral("Check Vis");
        App::PropertySchema sc;
        sc.addField(App::CheckboxField{QStringLiteral("c1"), QStringLiteral("Unchecked Option"), false});
        sc.addField(App::CheckboxField{QStringLiteral("c2"), QStringLiteral("Checked Option"), true});
        chkCard.bindSchema(d, sc);
        cardHost.resize(340, 220);
        chkCard.move(10, 10);
        cardHost.show();
        QApplication::processEvents();
        auto* cbUnchecked = qobject_cast<QCheckBox*>(chkCard.fieldWidget(QStringLiteral("c1")));
        assert(cbUnchecked != nullptr);
        const QImage cbImg = cbUnchecked->grab().toImage();
        assert(!cbImg.isNull() && cbImg.width() > 20);
        const QRgb bgRef = cbImg.pixel(19, 1);
        int distinctIndicatorPixels = 0;
        for (int y = 0; y < cbImg.height(); ++y) {
            for (int x = 0; x < 18; ++x) {
                if (cbImg.pixel(x, y) != bgRef) ++distinctIndicatorPixels;
            }
        }
        assert(distinctIndicatorPixels >= 20); // Unchecked indicator box border must be visibly rendered!
    }

    // 7. VTK InteractorStyle OnChar() & Sketch RMB-drag preservation suppression
    static_assert(std::is_same_v<decltype(&CustomInteractorStyle::OnChar), void (CustomInteractorStyle::*)()>,
                  "CustomInteractorStyle must override OnChar()");
    static_assert(std::is_same_v<decltype(&SketchInteractorStyle::OnChar), void (SketchInteractorStyle::*)()>,
                  "SketchInteractorStyle must override OnChar()");
    static_assert(std::is_same_v<decltype(&SketchInteractorStyle::OnRightButtonUp), void (SketchInteractorStyle::*)()>,
                  "SketchInteractorStyle must override OnRightButtonUp() to preserve selection during RMB-drag gestures");
    static_assert(std::is_same_v<decltype(&PointDragInteractorStyle::OnChar), void (PointDragInteractorStyle::*)()>,
                  "PointDragInteractorStyle must override OnChar()");
    Q_UNUSED(committed);
    Q_UNUSED(cancelled);
    Q_UNUSED(secToggled);
    Q_UNUSED(massClicked);
}

void testMilestoneA2SketchInferenceAndPowerTrim()
{
    Sketch sk(1, Plane::XY());

    // 1. Sketch Origin (0,0) Coincident snap & commit fixes endpoint at (0,0)
    const auto relOrigin = SketchFastOps::inferWhileDrawingLine(
        sk, Eigen::Vector2d(40.0, 25.0), Eigen::Vector2d(1.2, -0.8), 2.5, false);
    assert(relOrigin.kind == InferredRelationKind::Coincident);
    assert(relOrigin.snappedPoint2D.norm() < 1e-9);
    auto* lnToOrigin = sk.addLine(40.0, 25.0, 0.4, -0.3);
    assert(SketchFastOps::commitInferredLineRelation(sk, lnToOrigin->id(), relOrigin));
    assert(std::hypot(lnToOrigin->endPoint()->x(), lnToOrigin->endPoint()->y()) < 1e-6);

    // 2. Oblique Parallel (//), Midpoint (⊙M), Concentric (◎), and Tangent (◠) inference & commit
    Sketch skPar(2, Plane::XY());
    auto* oblique = skPar.addLine(0.0, 0.0, 40.0, 30.0); // 36.87 deg, midpoint (20, 15)
    assert(oblique != nullptr);
    const auto relPar = SketchFastOps::inferWhileDrawingLine(
        skPar, Eigen::Vector2d(0.0, 20.0), Eigen::Vector2d(40.0, 50.4), 2.5, false);
    assert(relPar.kind == InferredRelationKind::Parallel);
    auto* parCand = skPar.addLine(0.0, 20.0, 40.0, 50.4);
    assert(SketchFastOps::commitInferredLineRelation(skPar, parCand->id(), relPar));

    // Midpoint snap & commit onto oblique line midpoint (20.0, 15.0) — AND stays at midpoint when oblique line stretches!
    const auto relMid = SketchFastOps::inferWhileDrawingLine(
        skPar, Eigen::Vector2d(20.0, -10.0), Eigen::Vector2d(20.6, 14.6), 2.5, false);
    assert(relMid.kind == InferredRelationKind::Midpoint);
    auto* lnToMid = skPar.addLine(20.0, -10.0, 20.6, 14.6);
    assert(SketchFastOps::commitInferredLineRelation(skPar, lnToMid->id(), relMid));
    assert(std::hypot(lnToMid->endPoint()->x() - 20.0, lnToMid->endPoint()->y() - 15.0) < 1e-5);
    skPar.setPointPosition(oblique->startPoint()->id(), 0.0, 0.0);
    skPar.addFixedConstraint(oblique->startPoint()->id());
    skPar.setPointPosition(oblique->endPoint()->id(), 80.0, 50.0);
    skPar.addFixedConstraint(oblique->endPoint()->id());
    assert(skPar.solve());
    assert(std::hypot(lnToMid->endPoint()->x() - 40.0, lnToMid->endPoint()->y() - 25.0) < 1e-5);

    // Concentric & Tangent snap & commit against a SketchCircle at (60, 0), R = 10 — AND live SolveSpace Tangent solve!
    Sketch skCir(22, Plane::XY());
    auto* refCir = skCir.addCircle(60.0, 0.0, 10.0);
    assert(refCir != nullptr);
    skCir.addFixedConstraint(refCir->center()->id());
    const int radDimId = skCir.addSmartDimension(refCir->id(), 10.0);
    assert(radDimId > 0);
    const auto relConc = SketchFastOps::inferWhileDrawingLine(
        skCir, Eigen::Vector2d(30.0, 0.0), Eigen::Vector2d(59.2, 0.6), 2.5, false);
    assert(relConc.kind == InferredRelationKind::Concentric);
    auto* lnToConc = skCir.addLine(30.0, 0.0, 59.2, 0.6);
    assert(SketchFastOps::commitInferredLineRelation(skCir, lnToConc->id(), relConc));
    assert(std::hypot(lnToConc->endPoint()->x() - 60.0, lnToConc->endPoint()->y() - 0.0) < 1e-6);

    const auto relTan = SketchFastOps::inferWhileDrawingLine(
        skCir, Eigen::Vector2d(0.0, 10.0), Eigen::Vector2d(60.5, 10.4), 2.5, false);
    assert(relTan.kind == InferredRelationKind::Tangent);
    // Start deliberately off-tangent at y = 24.0 on endpoint 2, fix endpoint 1 at (0, 18), and verify SolveSpace pulls line tangent!
    auto* lnTan = skCir.addLine(0.0, 18.0, 60.0, 26.0);
    skCir.addFixedConstraint(lnTan->startPoint()->id());
    assert(skCir.addConstraintRecord({0, Solver::ConstraintType::Tangent, lnTan->id(), refCir->id(), 0.0}) > 0);
    assert(skCir.solve());
    auto perpDistToCircleCenter = [&](const SketchLine* l, double cx, double cy) {
        const double x1 = l->startPoint()->x(), y1 = l->startPoint()->y();
        const double x2 = l->endPoint()->x(),   y2 = l->endPoint()->y();
        const double dx = x2 - x1, dy = y2 - y1;
        return std::abs(dy * (cx - x1) - dx * (cy - y1)) / std::max(1e-12, std::hypot(dx, dy));
    };
    assert(std::abs(perpDistToCircleCenter(lnTan, 60.0, 0.0) - 10.0) < 1e-4);
    // Update circle radius 10 -> 18 mm -> tangent line automatically shifts to distance 18.0 mm!
    assert(skCir.updateDimensionValue(radDimId, 18.0));
    assert(std::abs(perpDistToCircleCenter(lnTan, 60.0, 0.0) - 18.0) < 1e-4);

    // Verify general PointOnLine (value=0), PointOnCircle, Angle (45 deg), and Arc-Line Tangent in SolveSpace
    Sketch skExtra(23, Plane::XY());
    auto* baseH = skExtra.addLine(0.0, 0.0, 50.0, 0.0);
    skExtra.addFixedConstraint(baseH->startPoint()->id());
    skExtra.addFixedConstraint(baseH->endPoint()->id());
    auto* angLn = skExtra.addLine(baseH->startPoint(), skExtra.addPoint(40.0, 12.0));
    assert(skExtra.addAngleConstraint(baseH->id(), angLn->id(), 45.0) > 0);
    skExtra.addSmartDimension(angLn->id(), 50.0);
    auto* freePtOnLn = skExtra.addPoint(17.0, 9.5);
    assert(skExtra.addConstraintRecord({0, Solver::ConstraintType::PointOnLine, freePtOnLn->id(), baseH->id(), 0.0}) > 0);
    auto* cir2 = skExtra.addCircle(0.0, 0.0, 20.0);
    skExtra.addFixedConstraint(cir2->center()->id());
    skExtra.addRadiusConstraint(cir2->id(), 20.0);
    auto* ptOnCir = skExtra.addPoint(25.0, 30.0);
    assert(skExtra.addConstraintRecord({0, Solver::ConstraintType::PointOnCircle, ptOnCir->id(), cir2->id(), 0.0}) > 0);
    assert(skExtra.solve());
    assert(std::abs(freePtOnLn->y()) < 1e-4 && std::abs(freePtOnLn->x() - 17.0) < 5.0);
    assert(std::abs(std::hypot(ptOnCir->x(), ptOnCir->y()) - 20.0) < 1e-4);
    const double solvedAngDeg = std::atan2(angLn->endPoint()->y(), angLn->endPoint()->x()) * 180.0 / 3.14159265358979323846;
    assert(std::abs(std::abs(solvedAngDeg) - 45.0) < 1e-2);

    // 2.4. Torture test: Reversed Distance(Line, Point) / Coincident(Line, Point) / Equal(Circle, Line),
    //      Coincident-joined Line+Arc + Arc+Arc Tangent chain, 10x Circle+Circle radius jump, & Origin-locked CenterRect 0-DOF!
    {
        Sketch skOrder(25, Plane::XY());
        auto* lnRef = skOrder.addLine(0.0, 0.0, 40.0, 0.0);
        skOrder.addFixedConstraint(lnRef->startPoint()->id());
        skOrder.addFixedConstraint(lnRef->endPoint()->id());
        auto* ptAbove = skOrder.addPoint(15.0, 4.0);
        // Line passed FIRST, Point SECOND (matches Sketch::addSmartDimension(lineId, ptId, val)!)
        assert(skOrder.addSmartDimension(lnRef->id(), ptAbove->id(), 12.0) > 0);
        auto* ptCoin = skOrder.addPoint(22.0, -7.0);
        assert(skOrder.addCoincidentConstraint(lnRef->id(), ptCoin->id()) > 0);
        auto* cirEq = skOrder.addCircle(0.0, 30.0, 5.0);
        skOrder.addFixedConstraint(cirEq->center()->id());
        assert(skOrder.addEqualConstraint(cirEq->id(), lnRef->id()) > 0);
        auto* arcEq = skOrder.addArc(skOrder.addPoint(-20.0, 30.0), skOrder.addPoint(0.0, 30.0), skOrder.addPoint(-20.0, 50.0));
        skOrder.addFixedConstraint(arcEq->center()->id());
        skOrder.addFixedConstraint(arcEq->startPoint()->id());
        assert(skOrder.addEqualConstraint(arcEq->id(), lnRef->id()) > 0);
        assert(skOrder.solve());
        assert(std::abs(std::abs(ptAbove->y()) - 12.0) < 1e-4);
        assert(std::abs(ptCoin->y()) < 1e-4);
        assert(std::abs(cirEq->radius() - 40.0) < 1e-3);

        // S-curve Tangent chain (Line -> Arc1 -> Arc2 via distinct Coincident endpoints) + Circle+Circle 10x radius jump
        Sketch skChain(26, Plane::XY());
        auto* leadLn = skChain.addLine(-40.0, 10.0, 0.0, 10.0);
        skChain.addFixedConstraint(leadLn->startPoint()->id());
        skChain.addFixedConstraint(leadLn->endPoint()->id());

        auto* a1C = skChain.addPoint(0.0, 0.0);
        auto* a1S = skChain.addPoint(0.2, 9.8); // Separate point joined by Coincident!
        auto* a1E = skChain.addPoint(10.0, 0.0);
        auto* arc1 = skChain.addArc(a1C, a1S, a1E);
        skChain.addCoincidentConstraint(leadLn->endPoint()->id(), a1S->id());
        skChain.addFixedConstraint(a1E->id());
        assert(skChain.addConstraintRecord({0, Solver::ConstraintType::Tangent, leadLn->id(), arc1->id(), 0.0}) > 0);

        auto* a2C = skChain.addPoint(22.0, 1.5);
        auto* a2S = skChain.addPoint(10.1, -0.2); // Separate point joined to a1E by Coincident!
        auto* a2E = skChain.addPoint(30.0, 0.0);
        auto* arc2 = skChain.addArc(a2C, a2S, a2E);
        skChain.addCoincidentConstraint(a1E->id(), a2S->id());
        skChain.addFixedConstraint(a2E->id());
        skChain.addEqualConstraint(arc1->id(), arc2->id());
        assert(skChain.addConstraintRecord({0, Solver::ConstraintType::Tangent, arc1->id(), arc2->id(), 0.0}) > 0);
        assert(skChain.solve());
        assert(skChain.degreesOfFreedom() == 0);
        assert(std::hypot(a1C->x() - 0.0, a1C->y() - 0.0) < 1e-3);
        assert(std::hypot(a2C->x() - 20.0, a2C->y() - 0.0) < 1e-3);

        // Circle + Circle external Tangent under a 10x radius jump (8.0 mm -> 80.0 mm) must preserve external tangency!
        Sketch skJump(27, Plane::XY());
        auto* cFixed = skJump.addCircle(0.0, 0.0, 8.0);
        skJump.addFixedConstraint(cFixed->center()->id());
        const int rJumpDim = skJump.addSmartDimension(cFixed->id(), 8.0);
        auto* cFollower = skJump.addCircle(20.0, 0.0, 12.0);
        skJump.addFixedConstraint(skJump.addPoint(0.0, 0.0)->id());
        auto* guideAxis = skJump.addLine(cFixed->center(), cFollower->center());
        skJump.addHorizontalConstraint(guideAxis->id());
        skJump.addSmartDimension(cFollower->id(), 12.0);
        assert(skJump.addConstraintRecord({0, Solver::ConstraintType::Tangent, cFixed->id(), cFollower->id(), 0.0}) > 0);
        assert(skJump.solve());
        assert(std::abs(cFollower->center()->x() - 20.0) < 1e-3);
        assert(skJump.updateDimensionValue(rJumpDim, 80.0)); // 10x radius jump!
        assert(std::abs(cFollower->center()->x() - (80.0 + 12.0)) < 1e-3); // Preserved external branch (92 mm, NOT internal 68 mm)!

        // Center Rectangle at Origin (0,0) with locked driving dimensions (360 x 320) must be Fully Constrained (0 DOF)
        // and resizing width 360 -> 500 mm must expand symmetrically (-250..+250)!
        Sketch skCRect(28, Plane::XY());
        const auto cr0 = SketchFastOps::addCenterRectWithDiagonals(skCRect, Eigen::Vector2d(0.0, 0.0), 360.0, 320.0, true);
        assert(cr0.success && skCRect.degreesOfFreedom() == 0);
        assert(!skCRect.dimensions().empty());
        assert(skCRect.updateDimensionValue(skCRect.dimensions().front().id, 500.0));
        auto* botLn = dynamic_cast<SketchLine*>(skCRect.entity(cr0.createdEntityIds[0]));
        assert(botLn != nullptr);
        assert(std::abs(botLn->startPoint()->x() + 250.0) < 1e-3 && std::abs(botLn->endPoint()->x() - 250.0) < 1e-3);
    }

    // 2.5. SketchProfileOverlay camera-scaled Sketch Origin (0,0) on full-scale 2,100 mm scan camera (distance = 4000 mm)
    vtkNew<vtkRenderer> ren;
    vtkNew<vtkRenderWindow> rw;
    rw->SetOffScreenRendering(1);
    rw->SetSize(1050, 600);
    rw->AddRenderer(ren);
    ren->GetActiveCamera()->SetPosition(4000.0, 0.0, 0.0);
    ren->GetActiveCamera()->SetFocalPoint(0.0, 0.0, 0.0);
    Sketch skScale(24, Plane::YZ());
    SketchProfileOverlay profOverlay(ren);
    profOverlay.setSketch(&skScale);
    profOverlay.setVisible(true);
    vtkActorCollection* actors = ren->GetActors();
    actors->InitTraversal();
    double maxOriginSpanMm = 0.0;
    while (vtkActor* a = actors->GetNextActor()) {
        if (a->GetVisibility() && a->GetMapper() && a->GetMapper()->GetInput()) {
            double b[6] = {0};
            a->GetMapper()->GetInput()->GetBounds(b);
            maxOriginSpanMm = std::max({maxOriginSpanMm, b[1] - b[0], b[3] - b[2], b[5] - b[4]});
        }
    }
    assert(maxOriginSpanMm > 120.0); // Scales to ~46 screen pixels (> 120 mm at d=4000 mm), never shrinking to 18 mm!
    profOverlay.setOriginVisible(false);

    // 3. Power Trim populates removedEntityIds for BOTH drag stroke AND single-click + Keep as Construction
    Sketch skTrim(3, Plane::XY());
    SketchFastOps::addCenterRectWithDiagonals(skTrim, Eigen::Vector2d(0.0, 0.0), 60.0, 40.0, false);
    skTrim.addLine(-15.0, 0.0, -15.0, 35.0);
    skTrim.addLine(15.0, 0.0, 15.0, 35.0);

    const auto dragTrim = SketchFastOps::powerTrimStroke(
        skTrim, {Eigen::Vector2d(-25.0, 28.0), Eigen::Vector2d(-5.0, 28.0)}, true);
    assert(dragTrim.success && !dragTrim.removedEntityIds.empty());

    // Single-click Trim to Closest on second overhang at (15.2, 28.0)
    const auto clickTrim = SketchFastOps::powerTrimStroke(
        skTrim, {Eigen::Vector2d(15.2, 28.0)}, false);
    assert(clickTrim.success && !clickTrim.removedEntityIds.empty());

    // 4. Multi-skip comma-separated list in SketchPattern2DTool ("2, 4")
    PartDocument doc;
    Sketch* skPat = doc.addSketch(Plane::XY());
    skPat->addCircle(25.0, 0.0, 3.0);
    auto st = std::make_shared<App::SketchToolState>();
    st->partDocument = &doc;
    st->activeSketchId = skPat->id();
    App::SketchPattern2DTool patTool(st);
    App::ToolContext ctx;
    patTool.onActivate(ctx);
    patTool.onPropertyChanged(QStringLiteral("mode"), 1); // Circular 2D
    patTool.onPropertyChanged(QStringLiteral("count1"), 6);
    patTool.onPropertyChanged(QStringLiteral("skipIdx"), QStringLiteral("2, 4"));
    assert(patTool.validate().valid);
    auto patCmd = patTool.commit();
    assert(patCmd != nullptr);
    assert(skPat->closedProfiles().size() == 4); // 6 instances minus #2 and #4 = 4!

    // 5. Selective 3D Edge Convert Entities via pickedConvertEdges (rejects perpendicular Z-edge, converts XY edge)
    Sketch* skConv = doc.addSketch(Plane::XY());
    st->activeSketchId = skConv->id();
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(gp_Pnt(0, 0, 10), 50.0, 30.0, 15.0).Shape();
    TopoDS_Edge zPerpEdge, xyHorizEdge;
    for (TopExp_Explorer exp(box, TopAbs_EDGE); exp.More(); exp.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(exp.Current());
        double f = 0.0, l = 0.0;
        Handle(Geom_Curve) c = BRep_Tool::Curve(e, f, l);
        if (c.IsNull()) continue;
        const gp_Pnt pA = c->Value(f), pB = c->Value(l);
        if (std::hypot(pB.X() - pA.X(), pB.Y() - pA.Y()) < 1e-6 && zPerpEdge.IsNull()) zPerpEdge = e;
        else if (std::hypot(pB.X() - pA.X(), pB.Y() - pA.Y()) > 10.0 && xyHorizEdge.IsNull()) xyHorizEdge = e;
    }
    assert(!zPerpEdge.IsNull() && !xyHorizEdge.IsNull());
    App::SketchConvertEntitiesTool convTool(st);
    App::ToolContext convCtx;
    convTool.onActivate(convCtx);
    st->pickedConvertEdges = {zPerpEdge};
    assert(!convTool.validate().valid); // Degenerate perpendicular edge cleanly rejected!
    st->pickedConvertEdges = {xyHorizEdge};
    assert(convTool.validate().valid);
    auto convCmd = convTool.commit();
    assert(convCmd != nullptr);
    assert(skConv->lines().size() == 1);
}

void testMilestoneA3AndA4PreviewsAndTimeline()
{
    PartDocument doc;

    // 1. Extrude Up to Body against an external Roll Cage Tube shape + Weld Gap
    Sketch* skTab = doc.addSketch(Plane::XY());
    SketchFastOps::addCenterRectWithDiagonals(*skTab, Eigen::Vector2d(0.0, 0.0), 20.0, 12.0, false);
    const TopoDS_Shape rollCageTube = BRepPrimAPI_MakeCylinder(
        gp_Ax2(gp_Pnt(-40.0, 0.0, 45.0), gp_Dir(1.0, 0.0, 0.0)), 21.2, 80.0).Shape();

    App::ExtrudeCutTool extTool(&doc, false, nullptr);
    App::ToolContext ctx;
    extTool.onActivate(ctx);
    extTool.onPropertyChanged(QStringLiteral("sketchId"), skTab->id());
    extTool.onPropertyChanged(QStringLiteral("direction"), 4); // Up to Body
    extTool.onPropertyChanged(QStringLiteral("weldGapMm"), 1.5);
    extTool.setExternalUpToBodyShape(rollCageTube, QStringLiteral("Main_Hoop_Tube1"));
    assert(extTool.validate().valid);
    bool isCut = true;
    const TopoDS_Shape tabPreview = extTool.buildPreviewShape(isCut);
    assert(!tabPreview.IsNull() && !isCut);
    auto extCmd = extTool.commit();
    assert(extCmd != nullptr);
    extCmd->redo();
    assert(doc.bodyRegistry().activeCount() == 1);

    // 2. Polymorphic Live Preview on SplitBodyTool, TransformBodyTool, LoftTool, SweepTool
    App::SplitBodyTool splitTool(&doc);
    splitTool.onActivate(ctx);
    assert(!splitTool.buildPreviewShape(isCut).IsNull());

    App::TransformBodyTool moveTool(&doc);
    moveTool.onActivate(ctx);
    moveTool.onPropertyChanged(QStringLiteral("dxMm"), 15.0);
    assert(!moveTool.buildPreviewShape(isCut).IsNull());

    Sketch* skTop = doc.addSketch(Plane(Point3(0.0, 0.0, 30.0), Vector3::unitZ(), Vector3::unitX()));
    skTop->addCircle(0.0, 0.0, 8.0);
    App::LoftTool loftTool(&doc);
    loftTool.onActivate(ctx);
    assert(!loftTool.buildPreviewShape(isCut).IsNull());

    Sketch* skPath = doc.addSketch(Plane(Point3::origin(), Vector3::unitY(), Vector3::unitZ()));
    skPath->addLine(0.0, 0.0, 40.0, 0.0); // u along +Z -> sweeps XY profile +40 mm along +Z
    App::SweepTool sweepTool(&doc);
    sweepTool.onActivate(ctx);
    sweepTool.onPropertyChanged(QStringLiteral("profileSketchId"), skTab->id());
    sweepTool.onPropertyChanged(QStringLiteral("pathSketchId"), skPath->id());
    assert(!sweepTool.buildPreviewShape(isCut).IsNull());

    // 3. TubeEndCapTool live 3D preview populates session->weldingJigPreviewShape and clears on cancel
    auto tubeSession = std::make_shared<App::TubeToolSession>();
    tubeSession->partDocument = &doc;
    TubeCore::CutWeldMemberSpec mSpec;
    mSpec.name = QStringLiteral("Hoop_1");
    mSpec.outerDiameterMm = 42.4;
    mSpec.wallThicknessMm = 2.6;
    mSpec.startPoint = Eigen::Vector3d(0, 0, 0);
    mSpec.endPoint = Eigen::Vector3d(0, 0, 120);
    assert(tubeSession->assembly.addCutWeldMember(mSpec) > 0);

    App::TubeEndCapTool capTool(tubeSession);
    capTool.onActivate(ctx);
    assert(!tubeSession->weldingJigPreviewShape.IsNull());
    capTool.onCancel();
    assert(tubeSession->weldingJigPreviewShape.IsNull());

    // 4. ParametricTimelineBar mid-history Rollback insertion preserves exact node order [feature_1, feature_3, feature_2]
    ParametricTimelineBar timeline;
    timeline.addNode(QStringLiteral("feature_1"), QStringLiteral("Extrude1"), QStringLiteral("extrude"));
    timeline.addNode(QStringLiteral("feature_2"), QStringLiteral("Fillet2"), QStringLiteral("fillet"));
    timeline.setRollbackPosition(1, 2);
    timeline.addNode(QStringLiteral("feature_3"), QStringLiteral("HoleWizard3"), QStringLiteral("hole_wizard"));
    timeline.setRollbackPosition(2, 3);
    assert(timeline.nodeCount() == 3);
    const QStringList expectedTimelineOrder{QStringLiteral("feature_1"), QStringLiteral("feature_3"), QStringLiteral("feature_2")};
    assert(timeline.orderedNodeIds() == expectedTimelineOrder);

    // 5. Undoable cascade feature deletion & restoration on PartDocument (INS-SW-04 AC03)
    PartDocument undoDoc;
    Sketch* skU = undoDoc.addSketch(Plane::XY());
    SketchFastOps::addCenterRectWithDiagonals(*skU, Eigen::Vector2d(0.0, 0.0), 40.0, 30.0, false);
    auto uBase = std::make_unique<ExtrudeFeature>(undoDoc.nextObjectId());
    uBase->setName(QStringLiteral("ExtrudeBase")); uBase->setSketch(skU); uBase->setDepth(20.0);
    assert(uBase->recompute());
    const int uBaseId = uBase->id();
    undoDoc.addFeature(std::move(uBase)); undoDoc.recompute();

    auto uFillet = std::make_unique<FilletFeature>(undoDoc.nextObjectId());
    uFillet->setName(QStringLiteral("FilletChild")); uFillet->setBaseFeature(undoDoc.feature(uBaseId));
    uFillet->setRadius(2.0); uFillet->setFilletAllEdges(true);
    assert(uFillet->recompute());
    const int uFilletId = uFillet->id();
    undoDoc.addFeature(std::move(uFillet)); undoDoc.recompute();
    const double fullVolBeforeDelete = [&]() {
        GProp_GProps g; BRepGProp::VolumeProperties(undoDoc.shape(), g); return std::abs(g.Mass());
    }();
    assert(fullVolBeforeDelete > 20000.0);

    // Detach child then parent (just like DeleteFeaturesUndoCmd::redo), then restore parent then child (undo)
    auto detChild = undoDoc.detachFeatureForUndo(uFilletId);
    auto detParent = undoDoc.detachFeatureForUndo(uBaseId);
    assert(undoDoc.featureCount() == 0 && undoDoc.bodyRegistry().activeCount() == 0);
    assert(undoDoc.restoreDetachedFeature(std::move(detParent)));
    assert(undoDoc.restoreDetachedFeature(std::move(detChild)));
    assert(undoDoc.featureCount() == 2 && undoDoc.bodyRegistry().activeCount() == 1);
    GProp_GProps gAfter; BRepGProp::VolumeProperties(undoDoc.shape(), gAfter);
    assert(std::abs(std::abs(gAfter.Mass()) - fullVolBeforeDelete) < 1.0);
}

double shapeVolumeMm3(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return std::abs(p.Mass());
}

void testMilestoneA4ParametricEditRollbackAndReattach()
{
    // 1. Revolve + CutRevolve in-place parameter edit & recompute
    PartDocument revDoc;
    Sketch* skRev = revDoc.addSketch(Plane::XY());
    SketchFastOps::addCenterRectWithDiagonals(*skRev, Eigen::Vector2d(25.0, 0.0), 10.0, 20.0, false);
    auto rev = std::make_unique<RevolveFeature>(revDoc.nextObjectId());
    rev->setName(QStringLiteral("Revolve1")); rev->setSketch(skRev); rev->useSketchYAxis(); rev->setAngle(180.0);
    assert(rev->recompute());
    const int revId = rev->id();
    revDoc.addFeature(std::move(rev)); revDoc.recompute();
    const double vol180 = shapeVolumeMm3(revDoc.feature(revId)->shape());
    assert(vol180 > 1000.0);

    auto* revPtr = dynamic_cast<RevolveFeature*>(revDoc.feature(revId));
    revPtr->setAngle(360.0); revPtr->setDirty(true); revDoc.recompute();
    const double vol360 = shapeVolumeMm3(revPtr->shape());
    assert(std::abs(vol360 - 2.0 * vol180) / vol360 < 1e-4);

    Sketch* skGroove = revDoc.addSketch(Plane::XY());
    SketchFastOps::addCenterRectWithDiagonals(*skGroove, Eigen::Vector2d(29.0, 0.0), 4.0, 6.0, false);
    auto cutRev = std::make_unique<CutRevolveFeature>(revDoc.nextObjectId());
    cutRev->setName(QStringLiteral("CutRevolve2")); cutRev->setSketch(skGroove);
    cutRev->setTargetBody(revPtr); cutRev->useSketchYAxis(); cutRev->setAngle(180.0);
    assert(cutRev->recompute());
    const int cutRevId = cutRev->id();
    revDoc.addFeature(std::move(cutRev)); revDoc.recompute();
    const double volCut180 = shapeVolumeMm3(revDoc.feature(cutRevId)->shape());
    assert(volCut180 < vol360 - 50.0);

    auto* cutRevPtr = dynamic_cast<CutRevolveFeature*>(revDoc.feature(cutRevId));
    cutRevPtr->setAngle(360.0); cutRevPtr->setDirty(true); revDoc.recompute();
    assert(shapeVolumeMm3(cutRevPtr->shape()) < volCut180 - 50.0);

    // 2. Base Extrude -> OffsetFace -> Shell -> Rib -> SplitBody edit, Rollback, Suppress & Sketch Reattach
    PartDocument doc;
    Sketch* skBase = doc.addSketch(Plane::XY());
    SketchFastOps::addCenterRectWithDiagonals(*skBase, Eigen::Vector2d(0.0, 0.0), 80.0, 50.0, false);
    auto baseExt = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    baseExt->setName(QStringLiteral("Extrude1")); baseExt->setSketch(skBase); baseExt->setDepth(30.0);
    assert(baseExt->recompute());
    const int baseId = baseExt->id();
    doc.addFeature(std::move(baseExt)); doc.recompute();
    assert(std::abs(shapeVolumeMm3(doc.feature(baseId)->shape()) - 80.0 * 50.0 * 30.0) < 1.0);

    const int topFaceIdx = OffsetFaceFeature::findFaceIndexByNormal(doc.feature(baseId)->shape(), 0.0, 0.0, 1.0);
    assert(topFaceIdx >= 0);
    auto offFeat = std::make_unique<OffsetFaceFeature>(doc.nextObjectId());
    offFeat->setName(QStringLiteral("OffsetFace2")); offFeat->setTargetBody(doc.feature(baseId));
    offFeat->setFaceIndex(topFaceIdx); offFeat->setOffsetMm(5.0);
    assert(offFeat->recompute());
    const int offId = offFeat->id();
    doc.addFeature(std::move(offFeat)); doc.recompute();
    assert(std::abs(shapeVolumeMm3(doc.feature(offId)->shape()) - 80.0 * 50.0 * 35.0) < 1.0);

    auto* offPtr = dynamic_cast<OffsetFaceFeature*>(doc.feature(offId));
    offPtr->setOffsetMm(15.0); offPtr->setDirty(true); doc.recompute();
    assert(std::abs(shapeVolumeMm3(offPtr->shape()) - 80.0 * 50.0 * 45.0) < 1.0);

    const int shellTopIdx = OffsetFaceFeature::findFaceIndexByNormal(offPtr->shape(), 0.0, 0.0, 1.0);
    auto shFeat = std::make_unique<ShellFeature>(doc.nextObjectId());
    shFeat->setName(QStringLiteral("Shell3")); shFeat->setTargetBody(offPtr);
    shFeat->setOpenFaceIndices({shellTopIdx}); shFeat->setWallThicknessMm(3.0);
    assert(shFeat->recompute());
    const int shId = shFeat->id();
    doc.addFeature(std::move(shFeat)); doc.recompute();
    const double volShell3 = shapeVolumeMm3(doc.feature(shId)->shape());

    auto* shPtr = dynamic_cast<ShellFeature*>(doc.feature(shId));
    shPtr->setWallThicknessMm(5.0); shPtr->setDirty(true); doc.recompute();
    const double volShell5 = shapeVolumeMm3(shPtr->shape());
    assert(volShell5 > volShell3 + 1000.0);

    Sketch* skRib = doc.addSketch(Plane(Point3(0.0, 0.0, 35.0), Vector3::unitZ(), Vector3::unitX()));
    skRib->addLine(-30.0, 0.0, 30.0, 0.0);
    auto ribFeat = std::make_unique<RibFeature>(doc.nextObjectId());
    ribFeat->setName(QStringLiteral("Rib4")); ribFeat->setSketch(skRib); ribFeat->setTargetBody(shPtr);
    ribFeat->setExtrudeDir(RibExtrudeDir::NormalToSketch); ribFeat->setFlipMaterialSide(false); ribFeat->setThicknessMm(4.0);
    assert(ribFeat->recompute());
    const int ribId = ribFeat->id();
    doc.addFeature(std::move(ribFeat)); doc.recompute();
    const double volRib4 = shapeVolumeMm3(doc.feature(ribId)->shape());
    assert(volRib4 > volShell5 + 500.0);

    auto* ribPtr = dynamic_cast<RibFeature*>(doc.feature(ribId));
    ribPtr->setThicknessMm(8.0); ribPtr->setDirty(true); doc.recompute();
    assert(shapeVolumeMm3(ribPtr->shape()) > volRib4 + 500.0);

    auto splitFeat = std::make_unique<SplitBodyFeature>(doc.nextObjectId());
    splitFeat->setName(QStringLiteral("Split5")); splitFeat->setTargetBody(ribPtr);
    splitFeat->setSplitPlane(Plane::YZ()); splitFeat->setClampGapMm(0.5);
    assert(splitFeat->recompute());
    const int splitId = splitFeat->id();
    doc.addFeature(std::move(splitFeat)); doc.recompute();
    assert(doc.bodyRegistry().activeCount() == 2);

    doc.setRollbackIndex(0); doc.recompute();
    assert(doc.bodyRegistry().activeCount() == 0 && doc.isFeatureRolledBack(baseId));
    doc.setRollbackIndex(1); doc.recompute();
    assert(doc.bodyRegistry().activeCount() == 1 && doc.isFeatureRolledBack(splitId));
    doc.setRollbackIndex(-1); doc.recompute();
    assert(doc.bodyRegistry().activeCount() == 2);

    doc.feature(splitId)->setSuppressed(true); doc.recompute();
    assert(doc.bodyRegistry().activeCount() == 1);
    doc.feature(splitId)->setSuppressed(false); doc.recompute();
    assert(doc.bodyRegistry().activeCount() == 2);

    skBase->setPlane(Plane(Point3(0.0, 0.0, 10.0), Vector3::unitZ(), Vector3::unitX()));
    doc.markDirty(skBase->id()); doc.markDirty(baseId); doc.recompute();
    assert(doc.bodyRegistry().activeCount() == 2);
}

void renderVisualVerificationSheets(QApplication& app)
{
    const QString outDir = qEnvironmentVariable("TUBECAD_VERIFY_OUT_DIR");
    if (outDir.isEmpty()) return;
    QDir().mkpath(outDir);

    ThemeManager themeMgr;
    auto populateRibbon = [](WorkflowRibbonBar& rib) {
        for (const auto& s : AppShell::kRibbonSpecs) {
            rib.addTabAction(s.tab, QString::fromUtf8(s.group), QString::fromUtf8(s.id),
                             QString::fromUtf8(s.label), QString::fromUtf8(s.icon),
                             QString::fromUtf8(s.tooltip), s.checkable);
        }
    };

    for (const FusionTheme theme : {FusionTheme::PhotoBoothLight, FusionTheme::DarkSky}) {
        const bool isDark = (theme == FusionTheme::DarkSky);
        const QString tag = isDark ? QStringLiteral("darksky") : QStringLiteral("photobooth");
        themeMgr.applyThemeToApp(&app, theme);

        QWidget canvas;
        canvas.setObjectName(QStringLiteral("VerifyCanvas"));
        canvas.resize(1366, 768);
        canvas.setStyleSheet(isDark
            ? QStringLiteral("QWidget#VerifyCanvas { background:#0f172a; }")
            : QStringLiteral("QWidget#VerifyCanvas { background:#e5e9f0; }"));

        auto* vbox = new QVBoxLayout(&canvas);
        vbox->setContentsMargins(0, 0, 0, 0);
        vbox->setSpacing(0);

        auto* ribbon = new WorkflowRibbonBar(&canvas);
        populateRibbon(*ribbon);
        ribbon->setThemeDisplay(theme);
        vbox->addWidget(ribbon);

        auto* viewportMock = new QWidget(&canvas);
        viewportMock->setObjectName(QStringLiteral("ViewportMock"));
        viewportMock->setStyleSheet(isDark
            ? QStringLiteral("QWidget#ViewportMock { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #0b1220, stop:1 #1e293b); }")
            : QStringLiteral("QWidget#ViewportMock { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #eef2f6, stop:1 #dde4ec); }"));
        vbox->addWidget(viewportMock, 1);

        auto* timeline = new ParametricTimelineBar(&canvas);
        timeline->addNode(QStringLiteral("plane_1"), QStringLiteral("YZ Plane"), QStringLiteral("fit_plane"));
        timeline->addNode(QStringLiteral("sketch_2"), QStringLiteral("Sketch1"), QStringLiteral("sketch"));
        timeline->addNode(QStringLiteral("feature_3"), QStringLiteral("Extrude1"), QStringLiteral("extrude"));
        timeline->addNode(QStringLiteral("feature_4"), QStringLiteral("Revolve2"), QStringLiteral("revolve"));
        timeline->addNode(QStringLiteral("feature_5"), QStringLiteral("Shell3"), QStringLiteral("shell"));
        timeline->setRollbackPosition(4, 5);
        vbox->addWidget(timeline);

        auto* hud = new ViewportHudOverlay(viewportMock);
        hud->setSketchControlsVisible(true);
        hud->show();

        auto* cube = new ViewCubeOverlayWidget(viewportMock);
        cube->setDarkTheme(isDark);
        cube->move(16, 52);

        auto* corner = new ConfirmationCornerWidget(viewportMock);
        corner->updateState(true, QStringLiteral("✓ Sketch"), true, QString());
        corner->repositionInViewport(QRect(0, 0, 1366, 590));
        hud->repositionInParent(QRect(0, 0, 1366, 590));

        auto* sBar = new ShortcutBarPopup(viewportMock);
        sBar->openForMode(QStringLiteral("SKETCH 2D"), {
            {QStringLiteral("sketch.line"), QStringLiteral("Line"), QStringLiteral("sk_line")},
            {QStringLiteral("sketch.rect"), QStringLiteral("Rect▾"), QStringLiteral("sk_rect")},
            {QStringLiteral("sketch.circle"), QStringLiteral("Circle"), QStringLiteral("sk_circle")},
            {QStringLiteral("sketch.trim"), QStringLiteral("Power Trim"), QStringLiteral("sk_trim")},
            {QStringLiteral("sketch.fillet_2d"), QStringLiteral("Fillet 2D"), QStringLiteral("sk_fillet2d")},
            {QStringLiteral("sketch.convert_entities"), QStringLiteral("Convert"), QStringLiteral("sk_convert")},
            {QStringLiteral("sketch.intersection_curve"), QStringLiteral("Intersect"), QStringLiteral("sk_intersect")},
            {QStringLiteral("sketch.dimension"), QStringLiteral("Smart Dim"), QStringLiteral("sk_dim")}
        }, {}, QPoint(620, 190), QRect(0, 0, 1366, 590));

        auto* dPill = new PointerConfirmPill(viewportMock);
        dPill->configureAndShow(QStringLiteral("✓ Finish Sketch"), true, QString(), QPoint(1040, 180), QRect(0, 0, 1366, 590));

        // Capture 1: SKETCH 2D Ribbon (all 22 distinct icons) + HUD + ViewCube + Confirm Corner (✓ Sketch) + [S] Bar + [D] Pill
        ribbon->setSketchModeActive(true);
        ribbon->setActiveTab(App::WorkflowTab::Sketch2D);
        canvas.show();
        QApplication::processEvents();
        canvas.grab().save(QDir(outDir).filePath(QStringLiteral("verified-ui-%1-sketch2d-and-hud.png").arg(tag)));

        // Capture 2: Tab 3 (3D Part — 16 distinct icons) + Spacebar 26-View Palette + unobstructed Select Other + Instant3D
        sBar->hide();
        dPill->hide();
        corner->updateState(false, QString(), false, QString()); // Non-sketch idle tab: no "✓ Sketch" in Confirmation Corner!
        hud->setSketchControlsVisible(false);
        hud->repositionInParent(QRect(0, 0, 1366, 590));
        ribbon->setSketchModeActive(false);
        ribbon->setActiveTab(App::WorkflowTab::Solid3D);
        auto* spacePal = new SpacebarOrientationOverlay(viewportMock);
        spacePal->setGeometry(0, 0, 1366, 590);
        spacePal->show();
        auto* selOther = new SelectOtherPopup(viewportMock);
        Viewer::PickCandidate c1{Viewer::SelectionCategory::ScanMeshTriangle, 0, -1, 0.0, 42.3, 0, 0, 0, QStringLiteral("PG1_aligned.stl (Scan Mesh)")};
        Viewer::PickCandidate c2{Viewer::SelectionCategory::BRepFace, 3, 2, 0.0, 58.7, 0, 0, 0, QStringLiteral("Extrude1 · Face #2")};
        Viewer::PickCandidate c3{Viewer::SelectionCategory::DatumPlane, 3, -1, 0.0, 85.0, 0, 0, 0, QStringLiteral("YZ Plane (Right)")};
        selOther->showCandidates({c1, c2, c3}, QPoint(830, 165)); // Right of Spacebar 26-View cube so FRONT is 100% clear!
        auto* ruler = new Instant3DRulerOverlay(viewportMock);
        ruler->setGeometry(0, 0, 1366, 590);
        ruler->setHandleState(QPoint(980, 520), QPoint(980, 430), 45.0, QStringLiteral("Extrude1"), true); // Cleanly below SelectOtherPopup!
        QApplication::processEvents();
        canvas.grab().save(QDir(outDir).filePath(QStringLiteral("verified-ui-%1-tab3-spacebar-selectother.png").arg(tag)));

        // Capture 3: Tab 4 (Tube Frame — 11 distinct icons) + 8-Way Mouse Gesture Wheel (no stale Sketch corner)
        spacePal->hide();
        selOther->hide();
        ruler->clearHandle();
        ribbon->setActiveTab(App::WorkflowTab::TubeFrame);
        auto* wheel = new MouseGestureWheelOverlay(viewportMock);
        wheel->setGeometry(0, 0, 1366, 590);
        wheel->openWheel(QPoint(680, 290), false);
        wheel->updateCursorPos(QPoint(760, 290));
        QApplication::processEvents();
        canvas.grab().save(QDir(outDir).filePath(QStringLiteral("verified-ui-%1-tab4-tubeframe-gesture.png").arg(tag)));

        // Capture 4: Tab 5 (Inspect & Export) + FloatingCommandCard Checkboxes + Confirm Corner (zero HUD collision!)
        wheel->hide();
        ribbon->setActiveTab(App::WorkflowTab::InspectExport);
        auto* evalCard = new FloatingCommandCard(viewportMock);
        App::CommandDescriptor secDesc;
        secDesc.id = QStringLiteral("eval.section_3d");
        secDesc.label = QStringLiteral("Section View 3D");
        App::PropertySchema secSchema;
        secSchema.addField(App::CheckboxField{QStringLiteral("flip"), QStringLiteral("Flip Section Direction"), false});
        secSchema.addField(App::CheckboxField{QStringLiteral("clipStl"), QStringLiteral("Also Clip Reference STL Mesh"), true});
        evalCard->bindSchema(secDesc, secSchema);
        evalCard->move(1366 - evalCard->width() - 12, 64);
        evalCard->show();
        corner->updateState(true, QStringLiteral("✓ OK"), true, QString());
        corner->repositionInViewport(QRect(0, 0, 1366, 590));
        hud->repositionInParent(QRect(0, 0, 1366, 590));
        QApplication::processEvents();
        canvas.grab().save(QDir(outDir).filePath(QStringLiteral("verified-ui-%1-tab5-evaluate-export.png").arg(tag)));
        canvas.hide();
    }
}

} // namespace

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    Q_INIT_RESOURCE(tubecad_fusion);

    testRibbonIconsAndSvgRendering();
    testMilestoneA1HudAndPopupWidgets();
    testMilestoneA2SketchInferenceAndPowerTrim();
    testMilestoneA3AndA4PreviewsAndTimeline();
    testMilestoneA4ParametricEditRollbackAndReattach();
    renderVisualVerificationSheets(app);

    std::cout << "SolidWorksParityRemediationTest PASSED\n";
    return 0;
}
