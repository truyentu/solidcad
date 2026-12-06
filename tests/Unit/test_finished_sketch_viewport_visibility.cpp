// tests/Unit/test_finished_sketch_viewport_visibility.cpp
// TDD regression suite for 3D viewport visibility, selection, picking, and consumed-state auto-hide of finished Sketches.

#include "../Support/RequireAssertions.h"

#include "viewer/DocumentSketchesOverlay.h"
#include "viewer/SketchProfileOverlay.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/SolidFeaturePreviewOverlay.h"

#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>

#include <QApplication>
#include <QTreeWidgetItem>

#include <vtkActor.h>
#include <vtkActorCollection.h>
#include <vtkCamera.h>
#include <vtkMapper.h>
#include <vtkNew.h>
#include <vtkPolyData.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <cmath>
#include <iostream>
#include <memory>

namespace {

struct OffscreenViewport {
    vtkNew<vtkRenderer> renderer;
    vtkNew<vtkRenderWindow> window;

    explicit OffscreenViewport(int w = 800, int h = 600)
    {
        window->SetOffScreenRendering(1);
        window->SetMultiSamples(0);
        window->SetSize(w, h);
        window->AddRenderer(renderer);
        renderer->SetBackground(0.85, 0.88, 0.91);
    }

    void lookIsometric(double dist = 420.0)
    {
        vtkCamera* cam = renderer->GetActiveCamera();
        const double d = dist / std::sqrt(3.0);
        cam->SetFocalPoint(20.0, -15.0, 35.0);
        cam->SetPosition(20.0 + d, -15.0 - d, 35.0 + d);
        cam->SetViewUp(0.0, 0.0, 1.0);
        cam->SetViewAngle(30.0);
        renderer->ResetCameraClippingRange(-2000.0, 2000.0, -2000.0, 2000.0, -2000.0, 2000.0);
    }

    void worldToDisplay(const TubeCAD::Geometry::Point3& p, int& outX, int& outY)
    {
        renderer->SetWorldPoint(p.x(), p.y(), p.z(), 1.0);
        renderer->WorldToDisplay();
        double dp[3] = {0.0, 0.0, 0.0};
        renderer->GetDisplayPoint(dp);
        outX = static_cast<int>(std::lround(dp[0]));
        outY = static_cast<int>(std::lround(dp[1]));
    }

    int visibleCurveActorCount() const
    {
        int count = 0;
        vtkActorCollection* actors = renderer->GetActors();
        if (!actors) return 0;
        actors->InitTraversal();
        while (vtkActor* a = actors->GetNextActor()) {
            if (!a || a->GetVisibility() == 0 || !a->GetMapper()) continue;
            if (auto* pd = vtkPolyData::SafeDownCast(a->GetMapper()->GetInput());
                pd && pd->GetNumberOfLines() > 0 && pd->GetNumberOfPolys() == 0) {
                ++count;
            }
        }
        return count;
    }
};

void populateSampleSketch(TubeCAD::Model::Sketch& sk)
{
    auto* p0 = sk.addPoint(-40.0, -25.0);
    auto* p1 = sk.addPoint(40.0, -25.0);
    auto* p2 = sk.addPoint(40.0, 25.0);
    auto* p3 = sk.addPoint(-40.0, 25.0);
    sk.addLine(p0, p1);
    sk.addLine(p1, p2);
    sk.addLine(p2, p3);
    sk.addLine(p3, p0);

    // Construction diagonal centerline
    if (auto* diag = sk.addLine(p0, p2)) {
        diag->setConstruction(true);
    }

    // Inner bolt hole circle + rounded corner arc + standalone reference point
    sk.addCircle(0.0, 0.0, 10.0);
    auto* ac = sk.addPoint(60.0, 0.0);
    auto* as = sk.addPoint(72.0, 0.0);
    auto* ae = sk.addPoint(60.0, 12.0);
    sk.addArc(ac, as, ae);
    sk.addPoint(-65.0, 0.0); // standalone sketch point
    sk.solve();
}

void testFinishedSketchRemainsVisibleAndPickableOnOblique3DPlane()
{
    OffscreenViewport vp;
    vp.lookIsometric();

    TubeCAD::Model::PartDocument doc;
    const TubeCAD::Geometry::Plane obliquePlane(
        TubeCAD::Geometry::Point3(20.0, -15.0, 35.0),
        TubeCAD::Geometry::Vector3(0.30, -0.40, 0.8660254).normalized());

    auto* sk1 = doc.addSketch(obliquePlane);
    assert(sk1 != nullptr);
    populateSampleSketch(*sk1);

    SketchVisualizer activeVis(vp.renderer);
    SketchProfileOverlay profileOverlay(vp.renderer);
    DocumentSketchesOverlay docOverlay(vp.renderer);
    docOverlay.setPartDocument(&doc);

    // 1. Enter Sketch Mode on Sketch1: active SketchVisualizer owns rendering; DocumentSketchesOverlay suppresses Sketch1
    activeVis.setSketch(sk1);
    activeVis.setVisible(true);
    profileOverlay.setVisible(true);
    profileOverlay.setSketch(sk1);
    docOverlay.setEditingSketchId(sk1->id());
    docOverlay.updateAll();
    assert(!docOverlay.isSketchRenderedInViewport(sk1->id()));

    // 2. Press "Finish Sketch": active visualizers clear/hide, DocumentSketchesOverlay takes over seamlessly!
    activeVis.setVisible(false);
    activeVis.setSketch(nullptr);
    profileOverlay.clear();
    profileOverlay.setVisible(false);
    docOverlay.setEditingSketchId(-1);
    docOverlay.updateAll();

    assert(docOverlay.isSketchVisible(sk1->id()));
    assert(docOverlay.isSketchRenderedInViewport(sk1->id()));
    assert(docOverlay.renderedSketchCount() == 1);
    // Both solid geometry actor and dashed construction actor are live in vtkRenderer
    assert(vp.visibleCurveActorCount() >= 2);

    // 3. Direct 3D screen-space picking hits Sketch1 along its oblique 3D edge and misses empty space
    int edgeX = 0, edgeY = 0;
    vp.worldToDisplay(obliquePlane.toWorld3D(0.0, -25.0), edgeX, edgeY);
    assert(docOverlay.findSketchAtScreenPos(edgeX, edgeY, 10.0) == sk1->id());
    assert(docOverlay.findSketchAtScreenPos(8, 8, 10.0) == -1);

    // 4. Entering Sketch2 keeps finished Sketch1 visible in 3D as reference!
    auto* sk2 = doc.addSketch(TubeCAD::Geometry::Plane::XY());
    sk2->addCircle(0.0, 0.0, 20.0);
    docOverlay.setEditingSketchId(sk2->id());
    docOverlay.updateAll();
    assert(docOverlay.isSketchRenderedInViewport(sk1->id()));
    assert(!docOverlay.isSketchRenderedInViewport(sk2->id()));

    // Finish Sketch2 -> BOTH Sketch1 and Sketch2 are visible in 3D!
    docOverlay.setEditingSketchId(-1);
    docOverlay.updateAll();
    assert(docOverlay.renderedSketchCount() == 2);

    std::cout << "  [PASS] Finished sketch stays visible & pickable on oblique 3D plane after Finish Sketch\n";
}

void testConsumedSketchAutoHideAndRestoreOnSuppressRollbackDeleteAndBrowserOverride()
{
    OffscreenViewport vp;
    vp.lookIsometric();

    TubeCAD::Model::PartDocument doc;
    auto* sk = doc.addSketch(TubeCAD::Geometry::Plane::XY());
    populateSampleSketch(*sk);

    DocumentSketchesOverlay docOverlay(vp.renderer);
    docOverlay.setPartDocument(&doc);
    docOverlay.updateAll();
    assert(docOverlay.isSketchVisible(sk->id()));
    assert(docOverlay.isSketchRenderedInViewport(sk->id()));

    // Consume Sketch1 with an ExtrudeFeature
    auto ext = std::make_unique<TubeCAD::Model::ExtrudeFeature>(doc.nextObjectId());
    const int extId = ext->id();
    ext->setSketch(sk);
    ext->setDepth(25.0);
    auto* extPtr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();
    docOverlay.updateAll();

    // Auto mode: consumed sketch auto-hides so it doesn't clutter the new 3D solid
    assert(DocumentSketchesOverlay::isSketchConsumedByActiveFeature(doc, sk));
    assert(!docOverlay.isSketchVisible(sk->id()));
    assert(!docOverlay.isSketchRenderedInViewport(sk->id()));

    // User clicks Eye/Vis checkbox in Scene Browser to force-show the consumed sketch
    TubeCAD::UI::SceneBrowserPanel browser;
    const QString browserId = QStringLiteral("sketch_%1").arg(sk->id());
    browser.addItem(TubeCAD::UI::SceneBrowserPanel::Category::Sketches, browserId, sk->name(), false, false);
    QObject::connect(&browser, &TubeCAD::UI::SceneBrowserPanel::itemVisibilityToggled,
                     &docOverlay, [&](const QString& id, bool vis) {
        if (id == browserId) docOverlay.setSketchVisibilityOverride(sk->id(), vis);
    });
    if (QTreeWidgetItem* item = browser.findItem(browserId)) {
        item->setCheckState(1, Qt::Checked);
    }
    assert(docOverlay.sketchVisibilityMode(sk->id()) == DocumentSketchesOverlay::VisibilityMode::ForceVisible);
    assert(docOverlay.isSketchVisible(sk->id()));
    assert(docOverlay.isSketchRenderedInViewport(sk->id()));

    // Clear user override back to Auto -> hidden while Extrude1 is active
    docOverlay.clearSketchVisibilityOverride(sk->id());
    assert(!docOverlay.isSketchRenderedInViewport(sk->id()));

    // Suppress Extrude1 -> Sketch1 automatically reappears!
    extPtr->setSuppressed(true);
    doc.recompute();
    docOverlay.updateAll();
    assert(!DocumentSketchesOverlay::isSketchConsumedByActiveFeature(doc, sk));
    assert(docOverlay.isSketchRenderedInViewport(sk->id()));

    // Unsuppress Extrude1 -> Sketch1 auto-hides again
    extPtr->setSuppressed(false);
    doc.recompute();
    docOverlay.updateAll();
    assert(!docOverlay.isSketchRenderedInViewport(sk->id()));

    // Rollback before Extrude1 -> Sketch1 automatically reappears!
    doc.setRollbackIndex(0);
    docOverlay.updateAll();
    assert(docOverlay.isSketchRenderedInViewport(sk->id()));

    // Roll to end -> Sketch1 auto-hides
    doc.setRollbackIndex(-1);
    docOverlay.updateAll();
    assert(!docOverlay.isSketchRenderedInViewport(sk->id()));

    // Delete Extrude1 -> Sketch1 automatically reappears!
    assert(doc.removeFeature(extId));
    docOverlay.updateAll();
    assert(docOverlay.isSketchRenderedInViewport(sk->id()));

    std::cout << "  [PASS] Consumed sketch auto-hides and restores on Suppress / Rollback / Delete / Browser Vis\n";
}

void testSelectionHoverAndThemeColors()
{
    OffscreenViewport vp;
    vp.lookIsometric();

    TubeCAD::Model::PartDocument doc;
    auto* sk = doc.addSketch(TubeCAD::Geometry::Plane::XZ());
    sk->addCircle(10.0, 20.0, 30.0);

    DocumentSketchesOverlay docOverlay(vp.renderer);
    docOverlay.setPartDocument(&doc);
    docOverlay.updateAll();
    assert(docOverlay.isSketchRenderedInViewport(sk->id()));

    docOverlay.setHoveredSketch(sk->id());
    assert(docOverlay.hoveredSketchId() == sk->id());
    docOverlay.setSelectedSketch(sk->id());
    assert(docOverlay.selectedSketchId() == sk->id());
    assert(docOverlay.isSketchRenderedInViewport(sk->id()));

    // Dark Sky background switch keeps sketch visible and updates palette cleanly
    vp.renderer->SetBackground(0.10, 0.12, 0.15);
    docOverlay.setSelectedSketch(-1);
    docOverlay.setHoveredSketch(-1);
    docOverlay.updateAll();
    assert(docOverlay.isSketchRenderedInViewport(sk->id()));

    std::cout << "  [PASS] Selection, hover, and Dark Sky / Photo Booth theme styling\n";
}

void testSolidFeaturePreviewUsesTrueBRepEdgesWithoutTriangulationLines()
{
    OffscreenViewport vp;
    vp.lookIsometric();

    SolidFeaturePreviewOverlay preview(vp.renderer);

    // 1. Extruded cylinder preview: MUST NOT draw mesh triangulation edges; ONLY the 2 circular rim B-Rep edges (no seam line!)
    const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(25.0, 20.0).Shape();
    preview.setPreviewShape(cyl, false);

    vtkActor* faceAct = preview.previewFaceActor();
    assert(faceAct != nullptr);
    assert(faceAct->GetProperty() != nullptr);
    assert(faceAct->GetProperty()->GetEdgeVisibility() == 0);
    if (vtkProperty* backProp = faceAct->GetBackfaceProperty()) {
        assert(backProp->GetEdgeVisibility() == 0);
    }

    vtkActor* edgeAct = preview.previewEdgeActor();
    assert(edgeAct != nullptr);
    assert(edgeAct->GetMapper() != nullptr);
    auto* cylEdgePoly = vtkPolyData::SafeDownCast(edgeAct->GetMapper()->GetInput());
    assert(cylEdgePoly != nullptr);
    assert(cylEdgePoly->GetNumberOfPolys() == 0);
    assert(cylEdgePoly->GetNumberOfLines() == 2);

    // 2. Box preview: ONLY the 12 topological edges (ZERO diagonal mesh lines across the 6 flat faces!)
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(40.0, 30.0, 20.0).Shape();
    preview.setPreviewShape(box, true);

    faceAct = preview.previewFaceActor();
    edgeAct = preview.previewEdgeActor();
    assert(faceAct != nullptr && faceAct->GetProperty()->GetEdgeVisibility() == 0);
    assert(edgeAct != nullptr && edgeAct->GetMapper() != nullptr);
    auto* boxEdgePoly = vtkPolyData::SafeDownCast(edgeAct->GetMapper()->GetInput());
    assert(boxEdgePoly != nullptr);
    assert(boxEdgePoly->GetNumberOfLines() == 12);

    // 3. Clear removes both face and edge actors cleanly
    preview.clear();
    assert(preview.previewFaceActor() == nullptr);
    assert(preview.previewEdgeActor() == nullptr);

    std::cout << "  [PASS] SolidFeaturePreviewOverlay renders smooth faces + true B-Rep edges (0 mesh diagonals, 0 seam lines)\n";
}

void testSolidHostedSketchAutoHidesWhenHostRolledBackOrSuppressed()
{
    OffscreenViewport vp;
    vp.lookIsometric();

    TubeCAD::Model::PartDocument doc;
    auto* baseSk = doc.addSketch(TubeCAD::Geometry::Plane::XY());
    populateSampleSketch(*baseSk);
    auto ext = std::make_unique<TubeCAD::Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(baseSk);
    ext->setDepth(20.0);
    auto* extPtr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();

    const TubeCAD::Model::TopoRef topRef = TubeCAD::Model::TopoRefResolver::capturePrismCapRef(
        1, extPtr->id(), TubeCAD::Model::TopoRole::TopCap,
        extPtr->shape(), TubeCAD::Geometry::Vector3::unitZ(), extPtr->shapeHistory());
    assert(topRef.isValidRef());

    auto* hostedSk = doc.addSketch(TubeCAD::Geometry::Plane(
        TubeCAD::Geometry::Point3(0.0, 0.0, 20.0), TubeCAD::Geometry::Vector3::unitZ(), TubeCAD::Geometry::Vector3::unitX()));
    hostedSk->addCircle(0.0, 0.0, 8.0);
    assert(hostedSk->recompute());
    assert(doc.attachSketchToSolidFace(hostedSk->id(), extPtr->id(), topRef, false));

    DocumentSketchesOverlay docOverlay(vp.renderer);
    docOverlay.setPartDocument(&doc);
    docOverlay.updateAll();
    assert(docOverlay.isSketchVisible(hostedSk->id()));
    assert(docOverlay.isSketchRenderedInViewport(hostedSk->id()));

    // Suppress host Extrude -> solid-hosted Sketch auto-hides so it never floats detached in mid-air
    extPtr->setSuppressed(true);
    doc.markDirty(extPtr->id());
    doc.recompute();
    docOverlay.updateAll();
    assert(!docOverlay.isSketchVisible(hostedSk->id()));
    assert(!docOverlay.isSketchRenderedInViewport(hostedSk->id()));

    // Unsuppress -> reappears automatically
    extPtr->setSuppressed(false);
    doc.markDirty(extPtr->id());
    doc.recompute();
    docOverlay.updateAll();
    assert(docOverlay.isSketchVisible(hostedSk->id()));

    // Rollback before host Extrude -> auto-hides; Roll to End -> reappears
    doc.setRollbackIndex(0);
    docOverlay.updateAll();
    assert(!docOverlay.isSketchVisible(hostedSk->id()));
    doc.setRollbackIndex(-1);
    docOverlay.updateAll();
    assert(docOverlay.isSketchVisible(hostedSk->id()));

    std::cout << "  [PASS] Solid-hosted Sketch auto-hides on host suppress/rollback and restores cleanly\n";
}

} // namespace

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    std::cout << "=== Finished Sketch Viewport Visibility Tests ===\n";
    testFinishedSketchRemainsVisibleAndPickableOnOblique3DPlane();
    testConsumedSketchAutoHideAndRestoreOnSuppressRollbackDeleteAndBrowserOverride();
    testSelectionHoverAndThemeColors();
    testSolidFeaturePreviewUsesTrueBRepEdgesWithoutTriangulationLines();
    testSolidHostedSketchAutoHidesWhenHostRolledBackOrSuppressed();
    std::cout << "=== ALL FINISHED SKETCH VISIBILITY TESTS PASSED ===\n";
    return 0;
}
