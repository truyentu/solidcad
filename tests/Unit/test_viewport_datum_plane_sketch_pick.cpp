// tests/Unit/test_viewport_datum_plane_sketch_pick.cpp
// Regression & geometric picking tests for selecting Datum / Reference Planes directly in the 3D Viewport.

#include "../Support/RequireAssertions.h"

#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/SolidWorksViewportInteraction.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>

#include <QCoreApplication>

#include <vtkCamera.h>
#include <vtkNew.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <cmath>
#include <iostream>

namespace {

struct HeadlessViewport {
    vtkNew<vtkRenderer> renderer;
    vtkNew<vtkRenderWindow> window;

    HeadlessViewport(int width = 800, int height = 600)
    {
        window->SetOffScreenRendering(1);
        window->SetMultiSamples(0);
        window->SetSize(width, height);
        window->AddRenderer(renderer);
    }

    void lookFrom(double ex, double ey, double ez,
                  double fx, double fy, double fz,
                  double ux, double uy, double uz)
    {
        vtkCamera* cam = renderer->GetActiveCamera();
        cam->SetPosition(ex, ey, ez);
        cam->SetFocalPoint(fx, fy, fz);
        cam->SetViewUp(ux, uy, uz);
        cam->SetViewAngle(30.0);
        renderer->ResetCameraClippingRange(-2000.0, 2000.0, -2000.0, 2000.0, -2000.0, 2000.0);
    }

    void worldToDisplay(double wx, double wy, double wz, int& outX, int& outY)
    {
        renderer->SetWorldPoint(wx, wy, wz, 1.0);
        renderer->WorldToDisplay();
        double dp[3] = {0.0, 0.0, 0.0};
        renderer->GetDisplayPoint(dp);
        outX = static_cast<int>(std::lround(dp[0]));
        outY = static_cast<int>(std::lround(dp[1]));
    }
};

void testFaceOnAndDepthOrderedPlanePicking()
{
    HeadlessViewport vp(800, 600);
    vp.lookFrom(0.0, 0.0, 700.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0);

    TubeCAD::Model::PartDocument doc;
    ReferencePlaneVisualizer vis(vp.renderer);
    vis.setPartDocument(&doc);

    // Default visibility must be ON so user can pick datum planes directly in 3D without tree first
    assert(vis.isVisible());

    // Quadrant of Front Plane (-1, XY at Z=0) away from edge-on X=0 / Y=0 lines hits Front Plane (-1)
    int qx = 0, qy = 0;
    vp.worldToDisplay(45.0, 45.0, 0.0, qx, qy);
    assert(vis.findPlaneAtScreenPos(qx, qy) == -1);

    // Edge-on Top Plane (-2, Y=0, front edge at Z=+120) & Right Plane (-3, X=0, front edge at Z=+120)
    // are ALSO directly pickable in Front view without needing to hide Front Plane first!
    int topEdgeX = 0, topEdgeY = 0, rightEdgeX = 0, rightEdgeY = 0;
    vp.worldToDisplay(70.0, 0.0, 0.0, topEdgeX, topEdgeY);
    vp.worldToDisplay(0.0, 70.0, 0.0, rightEdgeX, rightEdgeY);
    assert(vis.findPlaneAtScreenPos(topEdgeX, topEdgeY) == -2);
    assert(vis.findPlaneAtScreenPos(rightEdgeX, rightEdgeY) == -3);

    // Add a constructed offset plane at Z = +90 mm (closer to camera at Z = +700)
    const int offsetId = doc.addReferencePlane(
        QStringLiteral("Offset Front +90"),
        TubeCAD::Geometry::Plane(
            TubeCAD::Geometry::Point3(0.0, 0.0, 90.0),
            TubeCAD::Geometry::Vector3(0.0, 0.0, 1.0)));
    assert(offsetId > 0);
    vis.updateAll();

    // Closest visible plane along ray at (45, 45) must win
    assert(vis.findPlaneAtScreenPos(qx, qy) == offsetId);

    // Hiding the front-most plane falls through cleanly to Front Plane (-1)
    vis.setPlaneVisible(offsetId, false);
    assert(vis.findPlaneAtScreenPos(qx, qy) == -1);

    // Clicking far outside all planes returns 0
    assert(vis.findPlaneAtScreenPos(10, 10) == 0);

    std::cout << "  [PASS] Face-on, depth-ordered, and visibility-filtered Datum Plane picking\n";
}

void testEdgeOnAndCornerLabelPlanePicking()
{
    HeadlessViewport vp(800, 600);
    // Exact Front view: Top Plane (-2, XZ at Y=0) and Right Plane (-3, YZ at X=0) are 100% EDGE-ON!
    vp.lookFrom(0.0, 0.0, 700.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0);

    TubeCAD::Model::PartDocument doc;
    ReferencePlaneVisualizer vis(vp.renderer);
    vis.setPartDocument(&doc);

    // Hide Front Plane (-1) so we isolate edge-on Top (-2) and Right (-3) planes
    vis.setPlaneVisible(-1, false);

    // Top Plane (-2, Y=0) projects to horizontal line through (60, 0, 0)
    int tx = 0, ty = 0;
    vp.worldToDisplay(60.0, 0.0, 0.0, tx, ty);
    assert(vis.findPlaneAtScreenPos(tx, ty) == -2);

    // Right Plane (-3, X=0) projects to vertical line through (0, 60, 0)
    int rx = 0, ry = 0;
    vp.worldToDisplay(0.0, 60.0, 0.0, rx, ry);
    assert(vis.findPlaneAtScreenPos(rx, ry) == -3);

    // Oblique custom fitted plane: clicking its 3D corner text label outside the quad must pick it!
    const TubeCAD::Geometry::Plane oblique(
        TubeCAD::Geometry::Point3(35.0, -25.0, 40.0),
        TubeCAD::Geometry::Vector3(0.35, -0.25, 0.90).normalized());
    const int fittedId = doc.addReferencePlane(QStringLiteral("Fitted Plane 1"), oblique);
    vis.updateAll();

    const auto xAx = oblique.xAxis().normalized();
    const auto yAx = oblique.yAxis().normalized();
    const double halfLbl = vis.effectivePlaneSize(*doc.referencePlane(fittedId)) * 0.52;
    const auto anchor = oblique.origin() + xAx * halfLbl + yAx * halfLbl;
    int lx = 0, ly = 0;
    vp.worldToDisplay(anchor.x(), anchor.y(), anchor.z(), lx, ly);
    // Offset +18 px right, +10 px up into the rendered billboard text box (outside the 0.50*size quad!)
    assert(vis.findPlaneAtScreenPos(lx + 18, ly + 10) == fittedId);

    std::cout << "  [PASS] Edge-on plane picking and 3D corner label picking\n";
}

void testLargeStlAdaptivePlaneSizing()
{
    HeadlessViewport vp(1000, 750);
    // Isometric camera zoomed out for the real PG1_aligned.stl motorcycle scan:
    // Actual rawBounds = [-831.7..+595.3] x [-642.9..+1199.7] x [-386.5..+379.7] mm (span = 1842.6 mm)
    vp.lookFrom(2200.0, -2200.0, 1700.0, 0.0, 200.0, 0.0, 0.0, 0.0, 1.0);

    TubeCAD::Model::PartDocument doc;
    ReferencePlaneVisualizer vis(vp.renderer);
    vis.setPartDocument(&doc);
    vis.adaptPlaneSizeToSceneSpan(1842.6);
    // Even with span-only adaptation, plane half-extent must exceed 0.5 * 1842.6 = 921.3 mm (size > 1842.6 mm)!
    assert(vis.planeSize() > 1950.0);

    // Camera is in (+X, -Y, +Z) octant: (650, -980, 0) is in the near quadrant of Front Plane (-1)
    int px = 0, py = 0;
    vp.worldToDisplay(650.0, -980.0, 0.0, px, py);
    assert(vis.findPlaneAtScreenPos(px, py) == -1);

    // Exact asymmetric bounds of real PG1_aligned.stl: [-831.7..+595.3] x [-642.9..+1199.7] x [-386.5..+379.7]
    vis.adaptPlaneSizeToWorldBounds(-831.74, -642.89, -386.45, 595.25, 1199.66, 379.70);
    assert(vis.planeSize() > 2450.0); // half > 1225 mm > +1199.66 mm!
    // From (+X, +Y, +Z) isometric octant, (640, +1250, 0) protrudes past both +595.25 and +1199.66 -> Front Plane (-1)
    vp.lookFrom(2200.0, 2200.0, 1700.0, 0.0, 200.0, 0.0, 0.0, 0.0, 1.0);
    vp.worldToDisplay(640.0, 1250.0, 0.0, px, py);
    assert(vis.findPlaneAtScreenPos(px, py) == -1);

    // Resetting scan restores compact default size
    vis.adaptPlaneSizeToSceneSpan(0.0);
    assert(std::abs(vis.planeSize() - 240.0) < 1e-6);

    std::cout << "  [PASS] Adaptive Datum Plane sizing for large STL scans\n";
}

void testZoomedInNearPlaneClippedEdgeOnPicking()
{
    HeadlessViewport vp(800, 600);
    // Camera zoomed in at Z = +80 mm (< half plane size 120 mm!), looking at origin in Front view.
    // Back corners of Top Plane (-2, Z in [-120, +120]) at Z = +120 are BEHIND the camera (Z = +80)!
    vp.lookFrom(0.0, 0.0, 80.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0);

    TubeCAD::Model::PartDocument doc;
    ReferencePlaneVisualizer vis(vp.renderer);
    vis.setPartDocument(&doc);
    vis.setPlaneVisible(-1, false); // Isolate edge-on Top (-2) and Right (-3) planes

    int tx = 0, ty = 0, rx = 0, ry = 0;
    vp.worldToDisplay(15.0, 0.0, 0.0, tx, ty);
    vp.worldToDisplay(0.0, 15.0, 0.0, rx, ry);
    assert(vis.findPlaneAtScreenPos(tx, ty) == -2);
    assert(vis.findPlaneAtScreenPos(rx, ry) == -3);

    std::cout << "  [PASS] Zoomed-in near-plane clipped edge-on Datum Plane picking\n";
}

void testFittedPlaneBehindExpandedDefaultPlanesAndParallelProjection()
{
    HeadlessViewport vp(1200, 800);
    // Isometric camera in (+X, -Y, +Z) octant looking at PG1_aligned.stl bounds
    vp.lookFrom(2200.0, -2200.0, 1700.0, 0.0, 200.0, 0.0, 0.0, 0.0, 1.0);

    TubeCAD::Model::PartDocument doc;
    ReferencePlaneVisualizer vis(vp.renderer);
    vis.setPartDocument(&doc);
    vis.adaptPlaneSizeToWorldBounds(-831.74, -642.89, -386.45, 595.25, 1199.66, 379.70);

    // Local Fitted Plane 1 in (-X, +Y, -Z) octant: behind ALL THREE giant 2,687 mm Front/Top/Right planes!
    const TubeCAD::Geometry::Plane fittedPlane(
        TubeCAD::Geometry::Point3(-180.0, 260.0, -90.0),
        TubeCAD::Geometry::Vector3(0.32, -0.45, 0.83).normalized());
    const int fittedId = doc.addReferencePlane(QStringLiteral("Fitted Plane 1"), fittedPlane);
    vis.updateAll();

    // 1. Clicking Fitted Plane 1's 3D billboard label through translucent Front/Top/Right MUST pick fittedId
    const double halfLbl = vis.effectivePlaneSize(*doc.referencePlane(fittedId)) * 0.52;
    const auto lblAnchor = fittedPlane.origin()
        + fittedPlane.xAxis().normalized() * halfLbl
        + fittedPlane.yAxis().normalized() * halfLbl;
    int lx = 0, ly = 0;
    vp.worldToDisplay(lblAnchor.x(), lblAnchor.y(), lblAnchor.z(), lx, ly);
    assert(vis.findPlaneAtScreenPos(lx + 24, ly + 10) == fittedId);

    // 2. Clicking Fitted Plane 1's compact local interior MUST beat giant 2,687 mm default plane backdrops
    int cx = 0, cy = 0;
    vp.worldToDisplay(-180.0, 260.0, -90.0, cx, cy);
    assert(vis.findPlaneAtScreenPos(cx, cy) == fittedId);

    // 3. Hiding Fitted Plane 1 falls through cleanly to a visible default plane
    vis.setPlaneVisible(fittedId, false);
    assert(vis.findPlaneAtScreenPos(cx, cy) < 0);

    // 4. Orthographic (Parallel) Projection picking (face-on + edge-on)
    vis.adaptPlaneSizeToSceneSpan(0.0);
    vp.lookFrom(0.0, 0.0, 700.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0);
    vtkCamera* cam = vp.renderer->GetActiveCamera();
    cam->ParallelProjectionOn();
    cam->SetParallelScale(180.0);
    vp.renderer->ResetCameraClippingRange(-2000.0, 2000.0, -2000.0, 2000.0, -2000.0, 2000.0);

    int px = 0, py = 0, ex = 0, ey = 0;
    vp.worldToDisplay(45.0, 45.0, 0.0, px, py);
    assert(vis.findPlaneAtScreenPos(px, py) == -1);
    vis.setPlaneVisible(-1, false);
    vp.worldToDisplay(45.0, 0.0, 0.0, ex, ey);
    assert(vis.findPlaneAtScreenPos(ex, ey) == -2);

    std::cout << "  [PASS] Local Fitted Plane behind expanded default planes + Parallel Projection picking\n";
}

void testSolidOcclusionAndHiDpiPlanePicking()
{
    // 1. Solid vs Datum Plane depth arbitration (fixes occluded back-border leak & coplanar solid face lock-out)
    assert(!SolidWorksGestureClassifier::isPlaneOccludedBySolid(true, false, 700.0, -1.0, true));  // No solid -> default plane wins
    assert(!SolidWorksGestureClassifier::isPlaneOccludedBySolid(true, false, 520.0, 680.0, false)); // Custom offset plane in front -> plane wins
    assert(SolidWorksGestureClassifier::isPlaneOccludedBySolid(true, false, 520.0, 560.0, true));   // Default Top/Right interior slicing solid -> solid wins!
    assert(!SolidWorksGestureClassifier::isPlaneOccludedBySolid(true, true, 520.0, 560.0, true));   // Default plane border/label in front of solid -> plane wins!
    assert(SolidWorksGestureClassifier::isPlaneOccludedBySolid(true, false, 700.0, 620.0, false));  // Solid in front of interior -> solid wins
    assert(SolidWorksGestureClassifier::isPlaneOccludedBySolid(true, true, 700.0, 620.0, true));    // Solid in front of back border/label -> solid wins!
    assert(SolidWorksGestureClassifier::isPlaneOccludedBySolid(true, false, 700.0, 700.0, false));  // Coplanar solid face vs interior -> solid wins!
    assert(!SolidWorksGestureClassifier::isPlaneOccludedBySolid(true, true, 700.0, 700.0, false));  // Coplanar border/label -> plane wins!

    // 2. HiDPI 200% (dpr = 2.0) border & 3D corner label hit-testing
    HeadlessViewport vp(1600, 1200);
    vp.lookFrom(0.0, 0.0, 700.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0);

    TubeCAD::Model::PartDocument doc;
    ReferencePlaneVisualizer vis(vp.renderer);
    vis.setPartDocument(&doc);
    vis.setPlaneVisible(-2, false);
    vis.setPlaneVisible(-3, false);

    // Outer right border of Front Plane (-1) at (+120, 0, 0): +13 physical px outside quad (> 8 px @ 1x, <= 16 px @ 2x)
    int bx = 0, by = 0;
    vp.worldToDisplay(120.0, 0.0, 0.0, bx, by);
    assert(vis.findPlaneAtScreenPos(bx + 13, by, 1.0) == 0);
    assert(vis.findPlaneAtScreenPos(bx + 13, by, 2.0) == -1);

    // 3D Corner Label of Front Plane at (+124.8, +124.8, 0): +76 physical px right, +44 physical px up at 2.0x
    int lx = 0, ly = 0;
    vp.worldToDisplay(124.8, 124.8, 0.0, lx, ly);
    assert(vis.findPlaneAtScreenPos(lx + 76, ly + 44, 1.0) == 0);
    assert(vis.findPlaneAtScreenPos(lx + 76, ly + 44, 2.0) == -1);

    std::cout << "  [PASS] Solid vs Datum Plane depth arbitration + 200% HiDPI border/label picking\n";
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    std::cout << "=== Running Viewport Datum Plane Sketch Pick Tests ===\n";
    testFaceOnAndDepthOrderedPlanePicking();
    testEdgeOnAndCornerLabelPlanePicking();
    testLargeStlAdaptivePlaneSizing();
    testZoomedInNearPlaneClippedEdgeOnPicking();
    testFittedPlaneBehindExpandedDefaultPlanesAndParallelProjection();
    testSolidOcclusionAndHiDpiPlanePicking();
    std::cout << "=== All Viewport Datum Plane Sketch Pick Tests PASSED ===\n";
    return 0;
}
