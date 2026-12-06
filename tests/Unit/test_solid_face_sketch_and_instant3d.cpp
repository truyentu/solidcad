// tests/Unit/test_solid_face_sketch_and_instant3d.cpp
// TDD Regression Suite for Package A (Solid Face -> Sketch Selection & Multi-Axis Instant3D)
// and Package B (Sketch-to-Extrude & Fillet/Chamfer/Revolve Instant3D).

#include "../Support/RequireAssertions.h"

#include "app/Instant3DManipulatorOps.h"
#include "app/PlaneContextToolbar.h"
#include "viewer/SolidFaceSelectionOverlay.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <QApplication>
#include <QPushButton>
#include <QUndoStack>
#include <QWidget>

#include <vtkCamera.h>
#include <vtkNew.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <cmath>
#include <iostream>

namespace {

using namespace TubeCAD::AppShell;

struct OffscreenVtk {
    vtkNew<vtkRenderer> renderer;
    vtkNew<vtkRenderWindow> window;

    OffscreenVtk()
    {
        window->SetOffScreenRendering(1);
        window->SetMultiSamples(0);
        window->SetSize(800, 600);
        window->AddRenderer(renderer);
    }
};

double shapeVolume(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(s, props);
    return props.Mass();
}

void shapeBounds(const TopoDS_Shape& s, double& x0, double& y0, double& z0, double& x1, double& y1, double& z1)
{
    Bnd_Box box;
    BRepBndLib::Add(s, box);
    box.Get(x0, y0, z0, x1, y1, z1);
}

TubeCAD::Model::ExtrudeFeature* buildBaseBox(TubeCAD::Model::PartDocument& doc,
                                             double w = 100.0, double h = 80.0, double depth = 135.0)
{
    auto* sk = doc.addSketch(TubeCAD::Geometry::Plane::XY());
    auto* p0 = sk->addPoint(0.0, 0.0);
    auto* p1 = sk->addPoint(w, 0.0);
    auto* p2 = sk->addPoint(w, h);
    auto* p3 = sk->addPoint(0.0, h);
    sk->addLine(p0, p1);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p0);
    sk->solve();

    auto extOwned = std::make_unique<TubeCAD::Model::ExtrudeFeature>(doc.nextObjectId());
    auto* ext = extOwned.get();
    ext->setSketch(sk);
    ext->setDepth(depth);
    doc.addFeature(std::move(extOwned));
    doc.recompute();
    assert(ext->hasShape());
    return ext;
}

void testSolidFaceOverlayToolbarAndStackedSketchExtrude()
{
    OffscreenVtk vp;
    TubeCAD::Model::PartDocument doc;
    auto* baseExt = buildBaseBox(doc, 100.0, 80.0, 135.0);

    const int topFaceIdx = TubeCAD::Model::OffsetFaceFeature::findFaceIndexByNormal(baseExt->shape(), 0.0, 0.0, 1.0);
    const int rightFaceIdx = TubeCAD::Model::OffsetFaceFeature::findFaceIndexByNormal(baseExt->shape(), 1.0, 0.0, 0.0);
    assert(topFaceIdx >= 0 && rightFaceIdx >= 0);

    const TopoDS_Face topFace = Instant3DManipulatorOps::faceAtIndex(baseExt->shape(), topFaceIdx);
    const TopoDS_Face rightFace = Instant3DManipulatorOps::faceAtIndex(baseExt->shape(), rightFaceIdx);
    assert(!topFace.IsNull() && !rightFace.IsNull());

    // 1. SolidFaceSelectionOverlay highlights hover (orange) & click selection (cyan-blue) with 0 mesh diagonals
    SolidFaceSelectionOverlay faceOverlay(vp.renderer);
    faceOverlay.setHoveredFace(topFace);
    assert(faceOverlay.hasHoveredFace());
    assert(faceOverlay.hoveredFaceActor() != nullptr);
    assert(faceOverlay.hoveredFaceActor()->GetProperty()->GetEdgeVisibility() == 0);
    assert(faceOverlay.hoveredEdgeActor() != nullptr);
    auto* hovEdges = vtkPolyData::SafeDownCast(faceOverlay.hoveredEdgeActor()->GetMapper()->GetInput());
    assert(hovEdges != nullptr && hovEdges->GetNumberOfLines() == 4);

    faceOverlay.setSelectedFace(rightFace);
    assert(faceOverlay.hasSelectedFace());
    assert(faceOverlay.selectedFaceActor()->GetProperty()->GetEdgeVisibility() == 0);
    auto* selEdges = vtkPolyData::SafeDownCast(faceOverlay.selectedEdgeActor()->GetMapper()->GetInput());
    assert(selEdges != nullptr && selEdges->GetNumberOfLines() == 4);

    faceOverlay.clearAll();
    assert(!faceOverlay.hasHoveredFace() && !faceOverlay.hasSelectedFace());

    // 2. PlaneContextToolbar solid-face mode emits solidFaceSketchRequested & hides datum-only [Hide]
    QWidget viewportHost;
    viewportHost.resize(960, 640);
    viewportHost.show();
    PlaneContextToolbar bar(&viewportHost);
    bool sketchSignalFired = false;
    bool normalSignalFired = false;
    QObject::connect(&bar, &PlaneContextToolbar::solidFaceSketchRequested, [&]() { sketchSignalFired = true; });
    QObject::connect(&bar, &PlaneContextToolbar::solidFaceNormalToRequested, [&]() { normalSignalFired = true; });

    bar.showForSolidFace(QStringLiteral("Extrude1 · Planar Face"));
    assert(bar.isVisible());
    assert(bar.isSolidFaceMode());
    assert(bar.activePlaneId() == 0);
    for (QPushButton* btn : bar.findChildren<QPushButton*>()) {
        if (btn->text().contains(QStringLiteral("Hide"))) {
            assert(!btn->isVisibleTo(&bar));
        }
        if (btn->objectName() == QLatin1String("swPrimarySketchBtn")) {
            btn->click();
        }
    }
    assert(sketchSignalFired);
    (void)normalSignalFired;

    // 3. Extract planar sketch frame from top face (Z = 135, centered at (50, 40, 135)) -> stack Boss Extrude2 on top!
    TubeCAD::Geometry::Plane topSketchPlane;
    assert(Instant3DManipulatorOps::extractPlanarSketchFrameFromFace(baseExt->shape(), topFaceIdx, topSketchPlane));
    assert(std::abs(topSketchPlane.origin().x() - 50.0) < 1e-4);
    assert(std::abs(topSketchPlane.origin().y() - 40.0) < 1e-4);
    assert(std::abs(topSketchPlane.origin().z() - 135.0) < 1e-4);
    assert(topSketchPlane.normal().normalized().z() > 0.999);

    auto* sk2 = doc.addSketch(topSketchPlane);
    sk2->addCircle(0.0, 0.0, 15.0);
    sk2->solve();

    auto boss2Owned = std::make_unique<TubeCAD::Model::ExtrudeFeature>(doc.nextObjectId());
    auto* boss2 = boss2Owned.get();
    boss2->setSketch(sk2);
    boss2->setDepth(25.0);
    boss2->setMergeResult(true);
    boss2->setMergeTargetFeature(baseExt);
    doc.addFeature(std::move(boss2Owned));
    doc.recompute();
    assert(boss2->hasShape());
    const BRepCheck_Analyzer bossChk(boss2->shape());
    assert(bossChk.IsValid() == Standard_True);
    const double expectedVol = 100.0 * 80.0 * 135.0 + M_PI * 15.0 * 15.0 * 25.0;
    assert(std::abs(shapeVolume(boss2->shape()) - expectedVol) / expectedVol < 1e-4);

    // 4. Degenerate / curved face guard: cylindrical wall returns false for planar sketch frame without crashing
    const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(20.0, 40.0).Shape();
    int curvedIdx = -1;
    int idx = 0;
    for (TopExp_Explorer exp(cyl, TopAbs_FACE); exp.More(); exp.Next(), ++idx) {
        Eigen::Vector3d c, n;
        bool planar = true;
        if (Instant3DManipulatorOps::computeFaceCentroidAndNormal(cyl, idx, c, n, planar) && !planar) {
            curvedIdx = idx;
            break;
        }
    }
    assert(curvedIdx >= 0);
    TubeCAD::Geometry::Plane dummyPlane;
    assert(!Instant3DManipulatorOps::extractPlanarSketchFrameFromFace(cyl, curvedIdx, dummyPlane));

    std::cout << "  [PASS] Package A1: SolidFaceSelectionOverlay, PlaneContextToolbar solid-face mode, and stacked Sketch->Extrude\n";
}

void testInstant3DBidirectionalDualHandlesAndSideFacePushPull()
{
    TubeCAD::Model::PartDocument doc;
    QUndoStack undoStack;
    auto* ext = buildBaseBox(doc, 100.0, 80.0, 50.0); // X:[0,100], Y:[0,80], Z:[0,50], Vol = 400,000

    // 1. Flip-through-zero on ExtrudeFeature: drag from +50 mm across 0 to -35 mm -> flips direction & depth = 35 mm!
    const auto hNormal = Instant3DManipulatorOps::resolveIdleHandles(&doc, ext->id(), -1, std::nullopt);
    assert(hNormal.hasPrimary());
    assert(!hNormal.hasSecondary());
    assert(hNormal.primary.kind == Instant3DTargetKind::ExtrudeDepth1);
    assert(std::abs(hNormal.primary.currentValue - 50.0) < 1e-6);

    const double snappedNeg = Instant3DManipulatorOps::snapDraggedValue(hNormal.primary, -85.0, false);
    assert(std::abs(snappedNeg - (-35.0)) < 1e-6);
    assert(Instant3DManipulatorOps::applyLiveInPlaceDrag(&doc, hNormal.primary, snappedNeg));
    assert(ext->flipDirection() == true);
    assert(std::abs(ext->depth() - 35.0) < 1e-6);
    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    shapeBounds(ext->shape(), x0, y0, z0, x1, y1, z1);
    assert(std::abs(z0 - (-35.0)) < 1e-3 && std::abs(z1 - 0.0) < 1e-3);

    Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, hNormal.primary, snappedNeg);
    assert(undoStack.canUndo());
    undoStack.undo();
    assert(ext->flipDirection() == false && std::abs(ext->depth() - 50.0) < 1e-6);
    undoStack.redo();
    assert(ext->flipDirection() == true && std::abs(ext->depth() - 35.0) < 1e-6);
    undoStack.undo(); // Back to Z:[0, 50]

    // 2. Dual handles on TwoSides & Symmetric + Instant3DRulerOverlay secondary handle
    ext->setDirectionMode(TubeCAD::Model::ExtrudeDirection::TwoSides);
    ext->setDepth(40.0);
    ext->setDepth2(25.0);
    doc.markDirty(ext->id());
    doc.recompute();

    const auto hTwo = Instant3DManipulatorOps::resolveIdleHandles(&doc, ext->id(), -1, std::nullopt);
    assert(hTwo.hasPrimary() && hTwo.hasSecondary());
    assert(hTwo.primary.kind == Instant3DTargetKind::ExtrudeDepth1);
    assert(hTwo.secondary.kind == Instant3DTargetKind::ExtrudeDepth2);
    assert(std::abs(hTwo.secondary.currentValue - 25.0) < 1e-6);
    assert(hTwo.secondary.dirWorld.z() < -0.999);

    QWidget vpHost;
    vpHost.resize(800, 600);
    vpHost.show();
    TubeCAD::UI::Instant3DRulerOverlay ruler(&vpHost);
    ruler.setHandleState(QPoint(400, 260), QPoint(400, 180), 40.0, QStringLiteral("Dir 1"), false);
    ruler.setSecondaryHandleState(QPoint(400, 340), QPoint(400, 420), 25.0, QStringLiteral("Dir 2"), false);
    assert(ruler.isHandleActive() && ruler.isSecondaryHandleActive());
    assert(ruler.hitTestSecondaryHandle(ruler.secondaryTipScreenPos(), 24));

    const double newD2 = Instant3DManipulatorOps::snapDraggedValue(hTwo.secondary, +35.0, false); // 25 -> 60 mm
    assert(std::abs(newD2 - 60.0) < 1e-6);
    assert(Instant3DManipulatorOps::applyLiveInPlaceDrag(&doc, hTwo.secondary, newD2));
    Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, hTwo.secondary, newD2);
    shapeBounds(ext->shape(), x0, y0, z0, x1, y1, z1);
    assert(std::abs(z0 - (-60.0)) < 1e-3 && std::abs(z1 - 40.0) < 1e-3);
    undoStack.undo();
    assert(std::abs(ext->depth2() - 25.0) < 1e-6);

    // Restore Normal [0..50]
    ext->setDirectionMode(TubeCAD::Model::ExtrudeDirection::Normal);
    ext->setDepth(50.0);
    doc.markDirty(ext->id());
    doc.recompute();

    // 3. Side-Face Push-Pull (+X face outward +20 mm & -Y face inward -15 mm) + True Face-Normal OffsetFace
    const int plusXIdx = TubeCAD::Model::OffsetFaceFeature::findFaceIndexByNormal(ext->shape(), 1.0, 0.0, 0.0);
    assert(plusXIdx >= 0);
    Eigen::Vector3d fc, fn;
    bool planar = false;
    assert(Instant3DManipulatorOps::computeFaceCentroidAndNormal(ext->shape(), plusXIdx, fc, fn, planar));
    assert(planar && fn.x() > 0.999);

    SelectedSolidFaceContext selSide;
    selSide.featureId = ext->id();
    selSide.faceIndex = plusXIdx;
    selSide.isPlanar = true;
    selSide.centroidWorld = fc;
    selSide.outwardNormalWorld = fn;
    selSide.label = QStringLiteral("Extrude1 · Side Face");

    const auto hSide = Instant3DManipulatorOps::resolveIdleHandles(&doc, ext->id(), -1, selSide);
    assert(hSide.hasPrimary());
    assert(hSide.primary.kind == Instant3DTargetKind::SideFacePushPull);
    assert(hSide.primary.dirWorld.x() > 0.999); // Exact +X normal, NOT hardcoded +Z!

    bool isCutPreview = true;
    const TopoDS_Shape pushPreview = Instant3DManipulatorOps::buildTransientDragPreview(&doc, hSide.primary, 20.0, isCutPreview);
    assert(!pushPreview.IsNull() && !isCutPreview);
    assert(std::abs(shapeVolume(pushPreview) - 480000.0) < 1.0);

    const int createdOffId = Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, hSide.primary, 20.0);
    assert(createdOffId >= 0);
    auto* offFeat = dynamic_cast<TubeCAD::Model::OffsetFaceFeature*>(doc.feature(createdOffId));
    assert(offFeat != nullptr && offFeat->hasShape());
    assert(std::abs(shapeVolume(offFeat->shape()) - 480000.0) < 1.0);

    // Selecting the committed OffsetFaceFeature resolves true +X normal (NOT hardcoded +Z!)
    const auto hOff = Instant3DManipulatorOps::resolveIdleHandles(&doc, offFeat->id(), -1, std::nullopt);
    assert(hOff.hasPrimary());
    assert(hOff.primary.kind == Instant3DTargetKind::OffsetFaceNormal);
    assert(hOff.primary.dirWorld.x() > 0.999);

    // Pull -Y face inward by -15 mm (80 -> 65 mm => 120 * 65 * 50 = 390,000 mm³)
    const int minusYIdx = TubeCAD::Model::OffsetFaceFeature::findFaceIndexByNormal(offFeat->shape(), 0.0, -1.0, 0.0);
    assert(minusYIdx >= 0);
    assert(Instant3DManipulatorOps::computeFaceCentroidAndNormal(offFeat->shape(), minusYIdx, fc, fn, planar));
    SelectedSolidFaceContext selMinusY{offFeat->id(), -1, minusYIdx, true, fc, fn, QStringLiteral("Side -Y")};
    const auto hMinusY = Instant3DManipulatorOps::resolveIdleHandles(&doc, offFeat->id(), -1, selMinusY);
    assert(hMinusY.primary.kind == Instant3DTargetKind::SideFacePushPull);
    assert(hMinusY.primary.dirWorld.y() < -0.999);
    const int pullId = Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, hMinusY.primary, -15.0);
    assert(pullId >= 0);
    assert(std::abs(shapeVolume(doc.feature(pullId)->shape()) - 390000.0) < 1.0);

    // Full undo restores both OffsetFace operations cleanly
    undoStack.undo();
    assert(doc.feature(pullId) == nullptr);
    assert(std::abs(shapeVolume(doc.shape()) - 480000.0) < 1.0);
    undoStack.undo();
    assert(doc.feature(createdOffId) == nullptr);
    assert(std::abs(shapeVolume(doc.shape()) - 400000.0) < 1.0);

    std::cout << "  [PASS] Package A2: Instant3D flip-through-zero, TwoSides dual handles, and 3-axis side-face push-pull\n";
}

void testPackageBSketchToExtrudeAndFeatureHandles()
{
    TubeCAD::Model::PartDocument doc;
    QUndoStack undoStack;
    auto* baseExt = buildBaseBox(doc, 100.0, 80.0, 50.0); // Vol = 400,000 mm³

    // 1. Sketch on top face (Z = 50): Instant3D resolves SketchToExtrude handle automatically!
    const int topIdx = TubeCAD::Model::OffsetFaceFeature::findFaceIndexByNormal(baseExt->shape(), 0.0, 0.0, 1.0);
    assert(topIdx >= 0);
    TubeCAD::Geometry::Plane topPl;
    assert(Instant3DManipulatorOps::extractPlanarSketchFrameFromFace(baseExt->shape(), topIdx, topPl));

    auto* circleSk = doc.addSketch(topPl);
    circleSk->addCircle(0.0, 0.0, 12.0); // R = 12 mm at (50, 40, 50)
    circleSk->solve();

    const auto hSk = Instant3DManipulatorOps::resolveIdleHandles(&doc, -1, circleSk->id(), std::nullopt);
    assert(hSk.hasPrimary());
    assert(hSk.primary.kind == Instant3DTargetKind::SketchToExtrude);
    assert(hSk.primary.sketchId == circleSk->id());
    assert(hSk.primary.dirWorld.z() > 0.999);

    // 1a. Drag UP (+20 mm away from box) -> previews Boss (isCut = false) & commits merged Boss Extrude!
    bool isCut = true;
    const TopoDS_Shape bossPrev = Instant3DManipulatorOps::buildTransientDragPreview(&doc, hSk.primary, 20.0, isCut);
    assert(!bossPrev.IsNull() && !isCut);
    const int bossId = Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, hSk.primary, 20.0);
    assert(bossId >= 0);
    const double expectedBossVol = 400000.0 + M_PI * 12.0 * 12.0 * 20.0;
    assert(std::abs(shapeVolume(doc.shape()) - expectedBossVol) / expectedBossVol < 1e-4);

    // Undo removes the Boss Extrude and makes circleSk unconsumed again!
    undoStack.undo();
    assert(!doc.isSketchUsedByFeature(circleSk));

    // 1b. Drag DOWN (-20 mm INTO baseExt!) -> previews Cut (isCut = true) & commits CutExtrudeFeature!
    const TopoDS_Shape cutPrev = Instant3DManipulatorOps::buildTransientDragPreview(&doc, hSk.primary, -20.0, isCut);
    assert(!cutPrev.IsNull() && isCut);
    const int cutId = Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, hSk.primary, -20.0);
    assert(cutId >= 0);
    assert(dynamic_cast<TubeCAD::Model::CutExtrudeFeature*>(doc.feature(cutId)) != nullptr);
    const double expectedCutVol = 400000.0 - M_PI * 12.0 * 12.0 * 20.0;
    assert(std::abs(shapeVolume(doc.shape()) - expectedCutVol) / expectedCutVol < 1e-4);
    undoStack.undo();
    assert(std::abs(shapeVolume(doc.shape()) - 400000.0) < 1.0);

    // 2. FilletFeature Instant3D handle + excessive-radius safety guard + Undo
    auto filOwned = std::make_unique<TubeCAD::Model::FilletFeature>(doc.nextObjectId());
    auto* fil = filOwned.get();
    fil->setBaseFeature(baseExt);
    fil->setFilletAllEdges(true);
    fil->setRadius(3.0);
    doc.addFeature(std::move(filOwned));
    doc.recompute();
    assert(fil->hasShape());

    const auto hFil = Instant3DManipulatorOps::resolveIdleHandles(&doc, fil->id(), -1, std::nullopt);
    assert(hFil.hasPrimary() && hFil.primary.kind == Instant3DTargetKind::FilletRadius);
    assert(std::abs(hFil.primary.currentValue - 3.0) < 1e-6);

    const double newR = Instant3DManipulatorOps::snapDraggedValue(hFil.primary, 2.0, false); // 3.0 -> 5.0 mm
    assert(std::abs(newR - 5.0) < 1e-6);
    assert(Instant3DManipulatorOps::applyLiveInPlaceDrag(&doc, hFil.primary, newR));
    assert(std::abs(fil->radius() - 5.0) < 1e-6 && fil->hasShape());

    // Impossible 80 mm fillet on 50 mm box MUST fail gracefully and preserve last valid radius (5.0 mm)!
    assert(!Instant3DManipulatorOps::applyLiveInPlaceDrag(&doc, hFil.primary, 80.0));
    assert(std::abs(fil->radius() - 5.0) < 1e-6 && fil->hasShape());

    Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, hFil.primary, 5.0);
    undoStack.undo();
    assert(std::abs(fil->radius() - 3.0) < 1e-6);

    // 3. ChamferFeature Instant3D handle
    doc.removeFeature(fil->id());
    doc.recompute();
    auto chOwned = std::make_unique<TubeCAD::Model::ChamferFeature>(doc.nextObjectId());
    auto* ch = chOwned.get();
    ch->setBaseFeature(baseExt);
    ch->setChamferAllEdges(true);
    ch->setDistance(2.0);
    doc.addFeature(std::move(chOwned));
    doc.recompute();
    assert(ch->hasShape());

    const auto hCh = Instant3DManipulatorOps::resolveIdleHandles(&doc, ch->id(), -1, std::nullopt);
    assert(hCh.hasPrimary() && hCh.primary.kind == Instant3DTargetKind::ChamferDistance);
    assert(Instant3DManipulatorOps::applyLiveInPlaceDrag(&doc, hCh.primary, 4.0));
    assert(std::abs(ch->distance() - 4.0) < 1e-6 && ch->hasShape());
    Instant3DManipulatorOps::commitDragWithUndo(&doc, &undoStack, hCh.primary, 4.0);
    undoStack.undo();
    assert(std::abs(ch->distance() - 2.0) < 1e-6);

    // 4. RevolveFeature Instant3D angle handle (degrees, 15° snap, [5°, 360°] clamp)
    TubeCAD::Model::PartDocument revDoc;
    QUndoStack revUndo;
    auto* revSk = revDoc.addSketch(TubeCAD::Geometry::Plane::XY());
    auto* rp0 = revSk->addPoint(20.0, 0.0);
    auto* rp1 = revSk->addPoint(30.0, 0.0);
    auto* rp2 = revSk->addPoint(30.0, 15.0);
    auto* rp3 = revSk->addPoint(20.0, 15.0);
    revSk->addLine(rp0, rp1);
    revSk->addLine(rp1, rp2);
    revSk->addLine(rp2, rp3);
    revSk->addLine(rp3, rp0);
    revSk->solve();

    auto revOwned = std::make_unique<TubeCAD::Model::RevolveFeature>(revDoc.nextObjectId());
    auto* rev = revOwned.get();
    rev->setSketch(revSk);
    rev->useSketchYAxis();
    rev->setAngle(180.0);
    revDoc.addFeature(std::move(revOwned));
    revDoc.recompute();
    assert(rev->hasShape());
    const double vol180 = shapeVolume(rev->shape());

    const auto hRev = Instant3DManipulatorOps::resolveIdleHandles(&revDoc, rev->id(), -1, std::nullopt);
    assert(hRev.hasPrimary() && hRev.primary.kind == Instant3DTargetKind::RevolveAngle);
    assert(hRev.primary.unitSuffix == QStringLiteral("°"));
    assert(std::abs(hRev.primary.currentValue - 180.0) < 1e-6);

    const double newAng = Instant3DManipulatorOps::snapDraggedValue(hRev.primary, 90.0, false); // 180 -> 270°
    assert(std::abs(newAng - 270.0) < 1e-6);
    assert(Instant3DManipulatorOps::applyLiveInPlaceDrag(&revDoc, hRev.primary, newAng));
    assert(std::abs(rev->angle() - 270.0) < 1e-6);
    assert(std::abs(shapeVolume(rev->shape()) - 1.5 * vol180) / vol180 < 1e-3);

    Instant3DManipulatorOps::commitDragWithUndo(&revDoc, &revUndo, hRev.primary, newAng);
    revUndo.undo();
    assert(std::abs(rev->angle() - 180.0) < 1e-6);

    std::cout << "  [PASS] Package B: Sketch-to-Extrude (auto Boss vs Cut) + Fillet / Chamfer / Revolve Instant3D handles\n";
}

} // namespace

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    std::cout << "=== Solid Face Sketch & Multi-Directional Instant3D Tests ===\n";
    testSolidFaceOverlayToolbarAndStackedSketchExtrude();
    testInstant3DBidirectionalDualHandlesAndSideFacePushPull();
    testPackageBSketchToExtrudeAndFeatureHandles();
    std::cout << "=== ALL SOLID FACE SKETCH & INSTANT3D TESTS PASSED ===\n";
    return 0;
}
