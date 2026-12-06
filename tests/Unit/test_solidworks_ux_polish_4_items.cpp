/**
 * @file test_solidworks_ux_polish_4_items.cpp
 * @brief Automated verification for the 4 SOLIDWORKS UX Polish slices:
 *   1. Sketch 2D Active Tool Feedback (checkable Ribbon specs, toggle-off, Pencil+Glyph cursor, HUD pill)
 *   2. Smart Dimension Ø Circle Diameter, Curve Selection, Persistent Dimension Opacity, Esc & Delete
 *   3. Coplanar Sketch-on-Face Depth Priority, 10px Sketch-vs-Face Arbitration & Sketch Context Toolbar
 *   4. Instant3D Sub-Pixel 3D Normal Projection (no <26px vertical snap) & Moving OffsetFace Anchor
 */

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

#include <QApplication>
#include <QPushButton>
#include <QToolButton>
#include <QWidget>

#include "app/FusionRibbonSpecs.h"
#include "app/Instant3DManipulatorOps.h"
#include "app/PlaneContextToolbar.h"
#include "app/SketchActiveToolIndicator.h"
#include "viewer/DocumentSketchesOverlay.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/SolidFaceSelectionOverlay.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>

#include <vtkActor.h>
#include <vtkActor2D.h>
#include <vtkActor2DCollection.h>
#include <vtkActorCollection.h>
#include <vtkCamera.h>
#include <vtkNew.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>
#include <vtkTextActor.h>
#include <vtkTextProperty.h>

using namespace TubeCAD;

namespace {

void testItem1SketchActiveToolFeedback()
{
    int modalCheckableCount = 0;
    for (const auto& spec : AppShell::kRibbonSpecs) {
        if (spec.tab != App::WorkflowTab::Sketch2D) continue;
        const QString id = QString::fromUtf8(spec.id);
        const bool isOneShot = (id == QLatin1String("sketch.toggle_construction") ||
                                id == QLatin1String("sketch.to_extrude") ||
                                id == QLatin1String("sketch.to_cut") ||
                                id == QLatin1String("sketch.to_revolve"));
        if (isOneShot) {
            assert(!spec.checkable && "One-shot Sketch actions must remain non-checkable");
        } else {
            assert(spec.checkable && "Modal Sketch 2D tools must be checkable for SOLIDWORKS active highlight");
            ++modalCheckableCount;
        }
    }
    assert(modalCheckableCount >= 18);

    QWidget viewportHost;
    viewportHost.resize(800, 600);
    viewportHost.show();

    UI::WorkflowRibbonBar ribbon;
    for (const auto& s : AppShell::kRibbonSpecs) {
        ribbon.addTabAction(s.tab, QString::fromUtf8(s.group), QString::fromUtf8(s.id),
                            QString::fromUtf8(s.label), QString::fromUtf8(s.icon),
                            QString::fromUtf8(s.tooltip), s.checkable);
    }
    ribbon.setSketchModeActive(true);
    ribbon.show();

    vtkNew<SketchInteractorStyle> style;
    Model::PartDocument doc;
    Model::Sketch* sk = doc.addSketch(Geometry::Plane(Geometry::Point3(0.0, 0.0, 0.0), Geometry::Vector3(0.0, 0.0, 1.0)));
    style->SetSketch(sk);

    SketchActiveToolIndicator indicator(&viewportHost, &ribbon, style.GetPointer());
    indicator.setInSketchMode(true);

    // Initially in Select mode -> no button checked, normal cursor, HUD pill hidden
    assert(indicator.activeCommandId().isEmpty());
    assert(!indicator.isHudPillVisible());
    assert(!ribbon.actionButton(QStringLiteral("sketch.circle"))->isChecked());

    // Activate Circle -> Ribbon button checked, custom BitmapCursor set, HUD pill visible
    style->SetTool(SketchTool::Circle);
    assert(indicator.activeCommandId() == QStringLiteral("sketch.circle"));
    assert(ribbon.actionButton(QStringLiteral("sketch.circle"))->isChecked());
    assert(viewportHost.cursor().shape() == Qt::BitmapCursor);
    assert(indicator.isHudPillVisible());
    assert(indicator.hudPillText().contains(QStringLiteral("Circle")));

    // Hot-switch directly to Line -> Circle unchecked, Line checked
    style->SetTool(SketchTool::Line);
    assert(indicator.activeCommandId() == QStringLiteral("sketch.line"));
    assert(!ribbon.actionButton(QStringLiteral("sketch.circle"))->isChecked());
    assert(ribbon.actionButton(QStringLiteral("sketch.line"))->isChecked());

    // Re-triggering the same active tool toggles it OFF to Select (SketchTool::None)
    assert(SketchActiveToolIndicator::shouldToggleOffOnRetrigger(
        indicator.activeCommandId(), QStringLiteral("sketch.line")));
    style->SetTool(SketchTool::None);
    assert(indicator.activeCommandId().isEmpty());
    assert(!ribbon.actionButton(QStringLiteral("sketch.line"))->isChecked());
    assert(!indicator.isHudPillVisible());
    assert(viewportHost.cursor().shape() != Qt::BitmapCursor);
}

void testItem2SmartDimensionDiameterPersistenceAndDelete()
{
    Model::PartDocument doc;
    Model::Sketch* sk = doc.addSketch(Geometry::Plane(Geometry::Point3(0.0, 0.0, 0.0), Geometry::Vector3(0.0, 0.0, 1.0)));
    auto* circle = sk->addCircle(10.0, 20.0, 25.0); // initial R=25 (Ø50)
    assert(circle != nullptr);

    // Negative/degenerate diameter must fail cleanly without mutating circle
    assert(sk->addDiameterDimension(circle->id(), 0.0) == -1);
    assert(sk->addDiameterDimension(circle->id(), -12.0) == -1);
    assert(std::abs(circle->radius() - 25.0) < 1e-6);

    // Positive SOLIDWORKS Ø Diameter dimension: Ø80.0 -> radius must solve to 40.0 mm
    const int dimId = sk->addDiameterDimension(circle->id(), 80.0);
    assert(dimId >= 0);
    assert(sk->solve());
    assert(std::abs(circle->radius() - 40.0) < 1e-4);
    const auto* dimInfo = sk->dimension(dimId);
    assert(dimInfo != nullptr);
    assert(dimInfo->type == Model::DimensionType::Diameter);
    assert(dimInfo->displayText().contains(QStringLiteral("80.00")));

    // Editing Ø dimension to 100.0 -> radius must solve to 50.0 mm
    assert(sk->updateDimensionValue(dimId, 100.0));
    assert(std::abs(circle->radius() - 50.0) < 1e-4);

    // Offscreen VTK check: Dimension actors MUST stay visible (opacity >= 0.85) even when NOT hovered
    vtkNew<vtkRenderer> ren;
    vtkNew<vtkRenderWindow> rw;
    rw->SetOffScreenRendering(1);
    rw->SetSize(400, 400);
    rw->AddRenderer(ren);

    SketchVisualizer vis(ren);
    vis.setSketch(sk);
    vis.setVisible(true);
    vis.updateAll();
    vis.updateDimensions();

    vis.setDimensionHovered(dimId, false);
    vtkActor2DCollection* a2d = ren->GetActors2D();
    a2d->InitTraversal();
    int visibleDimTexts = 0;
    while (vtkActor2D* act2d = a2d->GetNextItem()) {
        if (auto* txt = vtkTextActor::SafeDownCast(act2d)) {
            if (txt->GetTextProperty()->GetOpacity() >= 0.85) {
                ++visibleDimTexts;
            }
        }
    }
    assert(visibleDimTexts >= 1 && "Placed Smart Dimensions must remain visible without hovering");

    // Curve selection & Delete key in SketchInteractorStyle
    vtkNew<SketchInteractorStyle> style;
    style->SetDefaultRenderer(ren);
    style->SetSketch(sk);
    style->SetVisualizer(&vis);
    style->SetTool(SketchTool::None);

    ren->ResetCamera();
    rw->Render();

    // Project circle rim point (10 + 50, 20, 0) to VTK display coordinates and select it
    const auto rimWorld = sk->plane().toWorld3D(60.0, 20.0);
    ren->SetWorldPoint(rimWorld.x(), rimWorld.y(), rimWorld.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0, 0, 0};
    ren->GetDisplayPoint(dp);
    const int hitEntity = vis.findEntityAtScreenPos(static_cast<int>(std::lround(dp[0])),
                                                    static_cast<int>(std::lround(dp[1])), 15.0);
    assert(hitEntity == circle->id());

    assert(style->selectEntityAtScreenPos(static_cast<int>(std::lround(dp[0])),
                                          static_cast<int>(std::lround(dp[1]))) == circle->id());
    assert(!vis.selectedEntityIds().empty());

    // Delete selected entity removes circle (and its dependent dimension/constraints cleanly)
    const int deletedCount = style->deleteSelectedSketchItems();
    assert(deletedCount >= 1);
    assert(sk->circles().empty());
}

void testItem3CoplanarSketchOnFaceDepthAndToolbar()
{
    Model::PartDocument doc;
    Model::Sketch* baseSk = doc.addSketch(Geometry::Plane(Geometry::Point3(0.0, 0.0, 0.0), Geometry::Vector3(0.0, 0.0, 1.0)));
    auto* p0 = baseSk->addPoint(-50.0, -50.0);
    auto* p1 = baseSk->addPoint(50.0, -50.0);
    auto* p2 = baseSk->addPoint(50.0, 50.0);
    auto* p3 = baseSk->addPoint(-50.0, 50.0);
    baseSk->addLine(p0, p1);
    baseSk->addLine(p1, p2);
    baseSk->addLine(p2, p3);
    baseSk->addLine(p3, p0);

    auto ext = std::make_unique<Model::ExtrudeFeature>(1);
    ext->setSketch(baseSk);
    ext->setDepth(40.0);
    auto* extPtr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();
    assert(extPtr->hasShape());

    // Top planar face at Z = 40
    const int topFaceIdx = Model::OffsetFaceFeature::findFaceIndexByNormal(extPtr->shape(), 0.0, 0.0, 1.0);
    assert(topFaceIdx >= 0);
    Geometry::Plane topPlane;
    assert(AppShell::Instant3DManipulatorOps::extractPlanarSketchFrameFromFace(extPtr->shape(), topFaceIdx, topPlane));

    // Coplanar unconsumed circle sketch on top face (R = 18 mm)
    Model::Sketch* topSk = doc.addSketch(topPlane);
    topSk->addCircle(0.0, 0.0, 18.0);

    vtkNew<vtkRenderer> ren;
    vtkNew<vtkRenderWindow> rw;
    rw->SetOffScreenRendering(1);
    rw->SetSize(400, 400);
    rw->AddRenderer(ren);

    vtkCamera* cam = ren->GetActiveCamera();
    cam->SetPosition(0.0, 0.0, 220.0);
    cam->SetFocalPoint(0.0, 0.0, 40.0);
    cam->SetViewUp(0.0, 1.0, 0.0);
    ren->ResetCameraClippingRange();

    DocumentSketchesOverlay skOverlay(ren);
    skOverlay.setPartDocument(&doc);
    SolidFaceSelectionOverlay faceOverlay(ren);
    faceOverlay.setHoveredFace(AppShell::Instant3DManipulatorOps::faceAtIndex(extPtr->shape(), topFaceIdx));
    rw->Render();

    // Verify DocumentSketchesOverlay writes opaque depth on top of translucent SolidFaceSelectionOverlay
    assert(skOverlay.isSketchRenderedInViewport(topSk->id()));
    vtkActorCollection* actors = ren->GetActors();
    actors->InitTraversal();
    bool foundOpaqueSketchActor = false;
    while (vtkActor* a = actors->GetNextItem()) {
        if (a->GetVisibility() != 0 && a->GetForceOpaque() &&
            std::abs(a->GetProperty()->GetOpacity() - 1.0) < 1e-4 &&
            !a->GetProperty()->GetLighting()) {
            foundOpaqueSketchActor = true;
        }
    }
    assert(foundOpaqueSketchActor && "Coplanar finished sketch wires must force opaque depth priority over translucent face hover");

    // Spatial arbitration: on circle rim (18, 0, 40) -> Sketch hit (<= 10 px); at corner (42, 42, 40) -> no Sketch hit (> 10 px -> Face wins)
    const auto rimPt = topPlane.toWorld3D(18.0, 0.0);
    ren->SetWorldPoint(rimPt.x(), rimPt.y(), rimPt.z(), 1.0);
    ren->WorldToDisplay();
    double rimDp[3] = {0, 0, 0};
    ren->GetDisplayPoint(rimDp);
    assert(skOverlay.findSketchAtScreenPos(static_cast<int>(std::lround(rimDp[0])),
                                           static_cast<int>(std::lround(rimDp[1])), 10.0) == topSk->id());

    const auto farFacePt = topPlane.toWorld3D(42.0, 42.0);
    ren->SetWorldPoint(farFacePt.x(), farFacePt.y(), farFacePt.z(), 1.0);
    ren->WorldToDisplay();
    double farDp[3] = {0, 0, 0};
    ren->GetDisplayPoint(farDp);
    assert(skOverlay.findSketchAtScreenPos(static_cast<int>(std::lround(farDp[0])),
                                           static_cast<int>(std::lround(farDp[1])), 10.0) == -1);

    // Sketch Context Toolbar mode
    QWidget vpHost;
    vpHost.resize(800, 600);
    vpHost.show();
    PlaneContextToolbar bar(&vpHost);
    bar.showForSketch(topSk->id(), topSk->name());
    assert(bar.isVisible());
    assert(bar.isSketchMode());
    assert(bar.activeSketchId() == topSk->id());
}

void testItem4Instant3DSubPixelArrowAngleAndMovingOffsetAnchor()
{
    // Tilted 37-degree planar face with tiny 0.5 mm OffsetFace & zoomed-out camera (camDist = 1600 mm)
    const double tiltRad = 37.0 * 3.14159265358979323846 / 180.0;
    const Geometry::Vector3 tiltedN(std::cos(tiltRad), std::sin(tiltRad), 0.0);
    const Geometry::Plane tiltedPlane(Geometry::Point3(0.0, 0.0, 0.0), tiltedN);

    Model::PartDocument doc;
    Model::Sketch* sk = doc.addSketch(tiltedPlane);
    auto* p0 = sk->addPoint(-30.0, -20.0);
    auto* p1 = sk->addPoint(30.0, -20.0);
    auto* p2 = sk->addPoint(30.0, 20.0);
    auto* p3 = sk->addPoint(-30.0, 20.0);
    sk->addLine(p0, p1);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p0);

    auto ext = std::make_unique<Model::ExtrudeFeature>(1);
    ext->setSketch(sk);
    ext->setDepth(50.0);
    auto* extPtr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();

    const int capIdx = Model::OffsetFaceFeature::findFaceIndexByNormal(
        extPtr->shape(), tiltedN.x(), tiltedN.y(), tiltedN.z());
    assert(capIdx >= 0);

    Eigen::Vector3d origFc = Eigen::Vector3d::Zero(), origFn = Eigen::Vector3d::UnitX();
    bool planar = false;
    assert(AppShell::Instant3DManipulatorOps::computeFaceCentroidAndNormal(
        extPtr->shape(), capIdx, origFc, origFn, planar));

    auto off = std::make_unique<Model::OffsetFaceFeature>(2);
    off->setTargetBody(extPtr);
    off->setFaceIndex(capIdx);
    off->setOffsetMm(0.5); // Tiny 0.5 mm offset -> used to trigger < 26 px vertical snap bug!
    auto* offPtr = off.get();
    doc.addFeature(std::move(off));
    doc.recompute();
    assert(offPtr->hasShape());

    const auto resolved = AppShell::Instant3DManipulatorOps::resolveIdleHandles(&doc, offPtr->id(), -1, std::nullopt);
    assert(resolved.hasPrimary());
    // Moving anchor must sit at origFc + origFn * 0.5 (current face position)
    const Eigen::Vector3d expectedBase = origFc + origFn * 0.5;
    assert((resolved.primary.baseWorld - expectedBase).norm() < 1e-3);

    // Zoomed-out camera looking along -Z at distance 1600 mm -> 16 mm in 3D is only ~6 px on a 600px viewport!
    vtkNew<vtkRenderer> ren;
    vtkNew<vtkRenderWindow> rw;
    rw->SetOffScreenRendering(1);
    rw->SetSize(800, 600);
    rw->AddRenderer(ren);
    vtkCamera* cam = ren->GetActiveCamera();
    cam->SetFocalPoint(expectedBase.x(), expectedBase.y(), expectedBase.z());
    cam->SetPosition(expectedBase.x(), expectedBase.y(), expectedBase.z() + 1600.0);
    cam->SetViewUp(0.0, 1.0, 0.0);
    ren->ResetCameraClippingRange();
    rw->Render();

    auto projectWorldF = [&](const Eigen::Vector3d& wp, QPointF& outScreen) -> bool {
        ren->SetWorldPoint(wp.x(), wp.y(), wp.z(), 1.0);
        ren->WorldToDisplay();
        double dp[3] = {0.0, 0.0, 0.0};
        ren->GetDisplayPoint(dp);
        outScreen = QPointF(dp[0], 600.0 - dp[1]);
        return std::isfinite(outScreen.x()) && std::isfinite(outScreen.y());
    };

    const Eigen::Vector3d camPos(expectedBase.x(), expectedBase.y(), expectedBase.z() + 1600.0);
    const auto proj = AppShell::Instant3DManipulatorOps::projectHandleAxisToScreen(
        resolved.primary, camPos, projectWorldF);
    assert(proj.valid);

    const QPointF arrowVec(proj.tipPx - proj.basePx);
    const double arrowLen = std::hypot(arrowVec.x(), arrowVec.y());
    assert(arrowLen >= 44.0);

    // Expected screen direction for +tiltedN = (cos 37°, +sin 37°, 0) with Y-down Qt coordinates is (+cos 37°, -sin 37°)
    const QPointF expectedScreenDir(std::cos(tiltRad), -std::sin(tiltRad));
    const QPointF actualScreenDir = arrowVec / arrowLen;
    const double cosErr = actualScreenDir.x() * expectedScreenDir.x() + actualScreenDir.y() * expectedScreenDir.y();
    assert(cosErr >= 0.9995 && "Instant3D arrow must preserve exact 37-deg face normal within <1.8 deg (never snap vertical!)");

    // Degenerate case: camera looking dead-on parallel to dirWorld -> must remain finite and valid without NaN
    const Eigen::Vector3d headOnCamPos = expectedBase + origFn * 500.0;
    cam->SetPosition(headOnCamPos.x(), headOnCamPos.y(), headOnCamPos.z());
    cam->SetViewUp(0.0, 0.0, 1.0);
    ren->ResetCameraClippingRange();
    rw->Render();
    const auto headOnProj = AppShell::Instant3DManipulatorOps::projectHandleAxisToScreen(
        resolved.primary, headOnCamPos, projectWorldF);
    assert(headOnProj.valid);
    assert(std::hypot(headOnProj.tipPx.x() - headOnProj.basePx.x(),
                      headOnProj.tipPx.y() - headOnProj.basePx.y()) >= 40.0);
}

} // namespace

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testItem1SketchActiveToolFeedback();
    testItem2SmartDimensionDiameterPersistenceAndDelete();
    testItem3CoplanarSketchOnFaceDepthAndToolbar();
    testItem4Instant3DSubPixelArrowAngleAndMovingOffsetAnchor();

    std::cout << "[PASS] SolidWorksUxPolish4ItemsTest (Items 1..4 all green)\n";
    return 0;
}
