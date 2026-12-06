// tests/Unit/test_stage2a_toporef_v2_and_host_face.cpp
#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Core/FeatureShapeHistory.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Documents/PartHistoryOps.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Features/RibFeature.h>
#include <TubeCAD/Model/Features/ShellFeature.h>
#include <TubeCAD/Model/Features/SplitBodyFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchHostSupport.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include "app/Instant3DManipulatorOps.h"
#include <solid/SolidModifyTools.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Elips.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUndoCommand>
#include <QUndoStack>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace TubeCAD;

namespace {

constexpr double kPi = 3.14159265358979323846;

double solidVolume(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    assert(BRepCheck_Analyzer(shape).IsValid() == Standard_True);
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return std::abs(props.Mass());
}

TopoDS_Edge findCircleEdgeAt(const TopoDS_Shape& shape, double targetZ, double targetR)
{
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(shape, TopAbs_EDGE, edges);
    for (int i = 1; i <= edges.Extent(); ++i) {
        const TopoDS_Edge e = TopoDS::Edge(edges(i));
        BRepAdaptor_Curve crv(e);
        if (crv.GetType() != GeomAbs_Circle) continue;
        const gp_Circ c = crv.Circle();
        if (std::abs(c.Location().Z() - targetZ) < 1e-2 && std::abs(c.Radius() - targetR) < 1e-2) {
            return e;
        }
    }
    return TopoDS_Edge();
}

TopoDS_Edge findLinearEdgeNear(const TopoDS_Shape& shape, const gp_Pnt& targetMid, double tol = 0.5)
{
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(shape, TopAbs_EDGE, edges);
    for (int i = 1; i <= edges.Extent(); ++i) {
        const TopoDS_Edge e = TopoDS::Edge(edges(i));
        GProp_GProps p;
        BRepGProp::LinearProperties(e, p);
        if (p.CentreOfMass().Distance(targetMid) <= tol) return e;
    }
    return TopoDS_Edge();
}

TopoDS_Face findPlanarFaceByNormalAndPoint(
    const TopoDS_Shape& shape, const gp_Dir& targetN, const gp_Pnt& nearCentroid, double posTol = 2.0)
{
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        const TopoDS_Face f = TopoDS::Face(exp.Current());
        BRepAdaptor_Surface surf(f);
        if (surf.GetType() != GeomAbs_Plane) continue;
        gp_Dir n = surf.Plane().Axis().Direction();
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
        if (n.Dot(targetN) < 0.98) continue;
        GProp_GProps p;
        BRepGProp::SurfaceProperties(f, p);
        if (p.CentreOfMass().Distance(nearCentroid) <= posTol) return f;
    }
    return TopoDS_Face();
}

struct RectSketchHandles {
    Model::Sketch* sketch = nullptr;
    Model::SketchPoint* p0 = nullptr;
    Model::SketchPoint* p1 = nullptr;
    Model::SketchPoint* p2 = nullptr;
    Model::SketchPoint* p3 = nullptr;
    Model::SketchLine* bottom = nullptr;
    Model::SketchLine* right = nullptr;
    Model::SketchLine* top = nullptr;
    Model::SketchLine* left = nullptr;
};

RectSketchHandles addRectSketch(Model::PartDocument& doc,
                                double x0, double y0, double w, double h,
                                const Geometry::Plane& pl = Geometry::Plane::XY())
{
    RectSketchHandles out;
    out.sketch = doc.addSketch(pl);
    out.p0 = out.sketch->addPoint(x0, y0);
    out.p1 = out.sketch->addPoint(x0 + w, y0);
    out.p2 = out.sketch->addPoint(x0 + w, y0 + h);
    out.p3 = out.sketch->addPoint(x0, y0 + h);
    out.bottom = out.sketch->addLine(out.p0, out.p1);
    out.right = out.sketch->addLine(out.p1, out.p2);
    out.top = out.sketch->addLine(out.p2, out.p3);
    out.left = out.sketch->addLine(out.p3, out.p0);
    assert(out.sketch->recompute());
    assert(out.sketch->isClosed());
    return out;
}

void resizeRectSketch(RectSketchHandles& r, double x0, double y0, double w, double h)
{
    r.sketch->setPointPosition(r.p0->id(), x0, y0);
    r.sketch->setPointPosition(r.p1->id(), x0 + w, y0);
    r.sketch->setPointPosition(r.p2->id(), x0 + w, y0 + h);
    r.sketch->setPointPosition(r.p3->id(), x0, y0 + h);
}

// === Suite 1: Closed Circle/Ellipse Seam, DihedralConvexity, & 3x-5x Scale Invariance ===
void testSuite1CircleSeamConvexityAndLargeScale()
{
    std::cout << "[Stage2A-1] Testing closed circle/ellipse seam, DihedralConvexity & 3x-5x scale..." << std::endl;

    // 1A. Closed circular hole rim with 90 deg and 137 deg OCCT seam rotation
    const TopoDS_Shape plate = BRepPrimAPI_MakeBox(gp_Pnt(0.0, 0.0, 0.0), 80.0, 60.0, 12.0).Shape();
    const gp_Ax2 ax0(gp_Pnt(40.0, 30.0, -2.0), gp_Dir(0.0, 0.0, 1.0), gp_Dir(1.0, 0.0, 0.0));
    const TopoDS_Shape holed0 = BRepAlgoAPI_Cut(plate, BRepPrimAPI_MakeCylinder(ax0, 8.0, 20.0).Shape()).Shape();
    const TopoDS_Edge topRim0 = findCircleEdgeAt(holed0, 12.0, 8.0);
    assert(!topRim0.IsNull());

    const Model::TopoRef rimRef = Model::SolidEdgeSelector::captureEdgeRef(1, 1, topRim0, holed0);
    assert(rimRef.geomKind == Model::TopoGeomKind::Circle);
    assert(rimRef.isClosedLoop);
    assert(std::abs(rimRef.curveRadius - 8.0) < 1e-4);
    assert(rimRef.convexity == Model::DihedralConvexity::Convex);

    const gp_Ax2 ax90(gp_Pnt(40.0, 30.0, -2.0), gp_Dir(0.0, 0.0, 1.0), gp_Dir(0.0, 1.0, 0.0));
    const TopoDS_Shape holed90 = BRepAlgoAPI_Cut(plate, BRepPrimAPI_MakeCylinder(ax90, 8.0, 20.0).Shape()).Shape();
    assert(Model::SolidEdgeSelector::resolveEdge(rimRef, holed90).isValid());

    const double ang137 = 137.0 * kPi / 180.0;
    const gp_Ax2 ax137(gp_Pnt(40.0, 30.0, -2.0), gp_Dir(0.0, 0.0, 1.0), gp_Dir(std::cos(ang137), std::sin(ang137), 0.0));
    const TopoDS_Shape holed137 = BRepAlgoAPI_Cut(plate, BRepPrimAPI_MakeCylinder(ax137, 8.0, 20.0).Shape()).Shape();
    assert(Model::SolidEdgeSelector::resolveEdge(rimRef, holed137).isValid());

    // 1B. Closed elliptical edge seam rotation
    const gp_Elips el0(gp_Ax2(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0), gp_Dir(1.0, 0.0, 0.0)), 14.0, 8.0);
    const TopoDS_Face elFace0 = BRepBuilderAPI_MakeFace(BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(el0).Edge()).Wire()).Face();
    const TopoDS_Shape elPrism0 = BRepPrimAPI_MakePrism(elFace0, gp_Vec(0.0, 0.0, 10.0), Standard_True).Shape();
    TopoDS_Edge elTopEdge0;
    for (TopExp_Explorer exp(elPrism0, TopAbs_EDGE); exp.More(); exp.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(exp.Current());
        BRepAdaptor_Curve crv(e);
        if (crv.GetType() == GeomAbs_Ellipse && std::abs(crv.Ellipse().Location().Z() - 10.0) < 1e-3) {
            elTopEdge0 = e;
            break;
        }
    }
    assert(!elTopEdge0.IsNull());
    const Model::TopoRef elRef = Model::SolidEdgeSelector::captureEdgeRef(1, 2, elTopEdge0, elPrism0);
    assert(elRef.geomKind == Model::TopoGeomKind::Ellipse);
    assert(elRef.isClosedLoop);

    // 1C. DihedralConvexity: Convex outer edge vs Concave step corner vs Smooth fillet boundary
    const TopoDS_Shape stepBase = BRepPrimAPI_MakeBox(gp_Pnt(0.0, 0.0, 0.0), 40.0, 40.0, 20.0).Shape();
    const TopoDS_Shape stepCut = BRepPrimAPI_MakeBox(gp_Pnt(20.0, -1.0, 10.0), 25.0, 42.0, 15.0).Shape();
    const TopoDS_Shape lStep = BRepAlgoAPI_Cut(stepBase, stepCut).Shape();
    const TopoDS_Edge outerEdge = findLinearEdgeNear(lStep, gp_Pnt(0.0, 20.0, 20.0));
    const TopoDS_Edge innerConcaveEdge = findLinearEdgeNear(lStep, gp_Pnt(20.0, 20.0, 10.0));
    assert(!outerEdge.IsNull() && !innerConcaveEdge.IsNull());
    assert(Model::SolidEdgeSelector::classifyEdgeConvexity(lStep, outerEdge) == Model::DihedralConvexity::Convex);
    assert(Model::SolidEdgeSelector::classifyEdgeConvexity(lStep, innerConcaveEdge) == Model::DihedralConvexity::Concave);

    // 1D. Parametric 4x length stretch (60 -> 240 mm) & 5x full scale (60x40x10 -> 300x200x50 mm)
    Model::PartDocument doc;
    RectSketchHandles rSk = addRectSketch(doc, 0.0, 0.0, 60.0, 40.0);
    auto* holeC = rSk.sketch->addCircle(30.0, 20.0, 6.0);
    assert(holeC != nullptr && rSk.sketch->recompute());

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(rSk.sketch);
    ext->setDepth(10.0);
    Model::ExtrudeFeature* extPtr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();
    assert(extPtr->shapeHistory() != nullptr);

    // Pick +X end top edge at (60, 20, 10) for Fillet R=3, and top hole circle at (30, 20, 10) for Chamfer D=1.5
    const TopoDS_Edge endTopEdge = findLinearEdgeNear(extPtr->shape(), gp_Pnt(60.0, 20.0, 10.0));
    assert(!endTopEdge.IsNull());
    const Model::TopoRef endEdgeRef = Model::SolidEdgeSelector::captureEdgeRef(
        1, extPtr->id(), endTopEdge, extPtr->shape(), extPtr->shapeHistory());

    // Also test pure Tier-3 normalized bbox fallback (without provenance keys)
    Model::TopoRef tier3OnlyEdgeRef = Model::SolidEdgeSelector::captureEdgeRef(1, extPtr->id(), endTopEdge, extPtr->shape(), nullptr);
    assert(tier3OnlyEdgeRef.hasBboxNormalized);

    auto fil = std::make_unique<Model::FilletFeature>(doc.nextObjectId());
    fil->setBaseFeature(extPtr);
    fil->setRadius(3.0);
    fil->setEdgeRefs({endEdgeRef});
    fil->setTangentPropagation(false);
    Model::FilletFeature* filPtr = fil.get();
    doc.addFeature(std::move(fil));

    const TopoDS_Edge holeRimEdge = findCircleEdgeAt(extPtr->shape(), 10.0, 6.0);
    assert(!holeRimEdge.IsNull());
    doc.recompute();
    assert(filPtr->isValid() && filPtr->unresolvedEdgeRefCount() == 0);

    // Check Smooth tangent edge on filleted shape
    int smoothCount = 0;
    for (TopExp_Explorer exp(filPtr->shape(), TopAbs_EDGE); exp.More(); exp.Next()) {
        if (Model::SolidEdgeSelector::classifyEdgeConvexity(filPtr->shape(), TopoDS::Edge(exp.Current())) ==
            Model::DihedralConvexity::Smooth) {
            ++smoothCount;
        }
    }
    assert(smoothCount >= 2);

    const TopoDS_Edge holeRimAfterFil = findCircleEdgeAt(filPtr->shape(), 10.0, 6.0);
    assert(!holeRimAfterFil.IsNull());
    const Model::TopoRef holeRimRef = Model::SolidEdgeSelector::captureEdgeRef(
        1, filPtr->id(), holeRimEdge, filPtr->shape(), filPtr->shapeHistory());

    auto ch = std::make_unique<Model::ChamferFeature>(doc.nextObjectId());
    ch->setBaseFeature(filPtr);
    ch->setDistance(1.5);
    ch->setEdgeRefs({holeRimRef});
    ch->setTangentPropagation(false);
    Model::ChamferFeature* chPtr = ch.get();
    doc.addFeature(std::move(ch));
    doc.recompute();
    assert(chPtr->isValid() && chPtr->unresolvedEdgeRefCount() == 0);

    // Stretch plate 4x in X (60 -> 240 mm) and relocate hole to (120, 20)
    resizeRectSketch(rSk, 0.0, 0.0, 240.0, 40.0);
    rSk.sketch->setPointPosition(holeC->center()->id(), 120.0, 20.0);
    doc.markDirty(rSk.sketch->id());
    doc.recompute();

    assert(filPtr->isValid() && filPtr->unresolvedEdgeRefCount() == 0);
    assert(chPtr->isValid() && chPtr->unresolvedEdgeRefCount() == 0);
    assert(Model::SolidEdgeSelector::resolveEdge(tier3OnlyEdgeRef, extPtr->shape(), nullptr).isValid());

    // Stretch full 5x (60x40x10 -> 300x200x50 mm)
    resizeRectSketch(rSk, 0.0, 0.0, 300.0, 200.0);
    rSk.sketch->setPointPosition(holeC->center()->id(), 150.0, 100.0);
    extPtr->setDepth(50.0);
    doc.markDirty(rSk.sketch->id());
    doc.markDirty(extPtr->id());
    doc.recompute();

    assert(filPtr->isValid() && filPtr->unresolvedEdgeRefCount() == 0);
    assert(chPtr->isValid() && chPtr->unresolvedEdgeRefCount() == 0);
    assert(Model::SolidEdgeSelector::resolveEdge(tier3OnlyEdgeRef, extPtr->shape(), nullptr).isValid());

    // Analytical volume check at 300x200x50 with R=6 hole, 1 filleted edge (L=200, R=3), 1 chamfered circular rim (R=6, D=1.5):
    // V_box = 300*200*50 = 3,000,000
    // V_hole = pi * 6^2 * 50 = 5654.866776
    // V_fillet_removed = (3^2 - pi*3^2/4) * 200 = 9 * (1 - pi/4) * 200 = 386.283206
    // V_hole_chamfer_removed = frustum(R1=6, R2=7.5, h=1.5) - cyl(R=6, h=1.5)
    //                        = (pi*1.5/3)*(36 + 45 + 56.25) - pi*36*1.5 = pi*0.5*(137.25 - 108) = 45.9457925
    const double expectedVol = 3000000.0
        - (kPi * 36.0 * 50.0)
        - (9.0 * (1.0 - 0.25 * kPi) * 200.0)
        - (0.5 * kPi * (137.25 - 108.0));
    const double actualVol = solidVolume(doc.shape());
    assert(std::abs(actualVol - expectedVol) <= 1e-2);
}

// === Suite 2: OffsetFaceFeature & ShellFeature TopoRef Migration + Legacy .tcproj Compatibility ===
void testSuite2OffsetFaceAndShellTopoRefMigration()
{
    std::cout << "[Stage2A-2] Testing OffsetFace & Shell TopoRef persistence + legacy .tcproj compat..." << std::endl;

    Model::PartDocument doc;
    RectSketchHandles baseSk = addRectSketch(doc, 0.0, 0.0, 80.0, 50.0);
    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(baseSk.sketch);
    ext->setDepth(20.0);
    Model::ExtrudeFeature* extPtr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();

    // Capture +X side wall (at X=80) for OffsetFace (+10 mm -> total X becomes 90 mm)
    const TopoDS_Face plusXFace = findPlanarFaceByNormalAndPoint(
        extPtr->shape(), gp_Dir(1.0, 0.0, 0.0), gp_Pnt(80.0, 25.0, 10.0));
    assert(!plusXFace.IsNull());
    const Model::TopoRef plusXRef = Model::TopoRefResolver::captureFaceRef(
        1, extPtr->id(), Model::TopoRole::SideWall, baseSk.right->id(),
        plusXFace, extPtr->shape(), extPtr->shapeHistory());

    auto off = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
    off->setTargetBody(extPtr);
    off->setFaceRef(plusXRef);
    off->setOffsetMm(10.0);
    Model::OffsetFaceFeature* offPtr = off.get();
    doc.addFeature(std::move(off));
    doc.recompute();
    assert(offPtr->isValid());
    assert(std::abs(solidVolume(offPtr->shape()) - (90.0 * 50.0 * 20.0)) <= 1e-3);

    // Capture Top face (at Z=20) on OffsetFace output for Shell (wall = 2.0 mm inward -> hollow open box)
    const TopoDS_Face topFace = findPlanarFaceByNormalAndPoint(
        offPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(45.0, 25.0, 20.0));
    assert(!topFace.IsNull());
    const Model::TopoRef topFaceRef = Model::TopoRefResolver::captureFaceRef(
        1, offPtr->id(), Model::TopoRole::TopCap, -1,
        topFace, offPtr->shape(), offPtr->shapeHistory());

    auto sh = std::make_unique<Model::ShellFeature>(doc.nextObjectId());
    sh->setTargetBody(offPtr);
    sh->setWallThicknessMm(2.0);
    sh->setOpenFaceRefs({topFaceRef});
    Model::ShellFeature* shPtr = sh.get();
    doc.addFeature(std::move(sh));
    doc.recompute();
    assert(shPtr->isValid());

    // Open-top box 90 x 50 x 20 with wall t=2: inner cavity is 86 x 46 x 18
    const double expectedShellVol1 = (90.0 * 50.0 * 20.0) - (86.0 * 46.0 * 18.0);
    assert(std::abs(solidVolume(doc.shape()) - expectedShellVol1) <= 1e-3);

    // Resize base sketch 80x50 -> 140x70 and depth 20 -> 30:
    // OffsetFace (+10 on +X) -> 150 x 70 x 30; Shell (t=2 open top) -> cavity 146 x 66 x 28
    resizeRectSketch(baseSk, 0.0, 0.0, 140.0, 70.0);
    extPtr->setDepth(30.0);
    doc.markDirty(baseSk.sketch->id());
    doc.markDirty(extPtr->id());
    doc.recompute();
    const double expectedShellVol2 = (150.0 * 70.0 * 30.0) - (146.0 * 66.0 * 28.0);
    assert(std::abs(solidVolume(doc.shape()) - expectedShellVol2) <= 1e-3);

    // Verify OffsetFaceTool & ShellTool commit with TopoRef
    {
        Model::PartDocument toolDoc;
        addRectSketch(toolDoc, 0.0, 0.0, 40.0, 30.0);
        auto e = std::make_unique<Model::ExtrudeFeature>(toolDoc.nextObjectId());
        e->setSketch(toolDoc.sketches().front());
        e->setDepth(15.0);
        const int eId = e->id();
        toolDoc.addFeature(std::move(e));
        toolDoc.recompute();

        App::OffsetFaceTool offTool(&toolDoc);
        App::ToolContext ctx;
        offTool.onActivate(ctx);
        assert(offTool.pickFaceByNormal(eId, Eigen::Vector3d(0.0, 0.0, 1.0)));
        offTool.onPropertyChanged(QStringLiteral("offsetMm"), 5.0);
        auto cmd1 = offTool.commit();
        assert(cmd1 != nullptr);
        cmd1->redo();
        auto* committedOff = dynamic_cast<Model::OffsetFaceFeature*>(toolDoc.features().back());
        assert(committedOff != nullptr && committedOff->hasFaceRef());

        App::ShellTool shTool(&toolDoc);
        shTool.onActivate(ctx);
        assert(shTool.toggleFaceByNormal(committedOff->id(), Eigen::Vector3d(0.0, 0.0, 1.0)));
        shTool.onPropertyChanged(QStringLiteral("wallThicknessMm"), 2.0);
        auto cmd2 = shTool.commit();
        assert(cmd2 != nullptr);
        cmd2->redo();
        auto* committedSh = dynamic_cast<Model::ShellFeature*>(toolDoc.features().back());
        assert(committedSh != nullptr && !committedSh->openFaceRefs().empty());
    }

    // Legacy .tcproj JSON backward compatibility (only faceIndex & faceIndices, no faceRef/openFaceRefs)
    Model::ProjectMetadataV2 meta;
    QJsonObject json = Model::ProjectSerializerV2::serializeToJson(doc, meta);
    QJsonArray featsArr = json.value(QStringLiteral("features")).toArray();
    for (int i = 0; i < featsArr.size(); ++i) {
        QJsonObject fo = featsArr[i].toObject();
        if (fo.value(QStringLiteral("type")).toString() == QLatin1String("OffsetFaceFeature")) {
            assert(fo.contains(QStringLiteral("faceRef")));
            fo.remove(QStringLiteral("faceRef"));
        } else if (fo.value(QStringLiteral("type")).toString() == QLatin1String("ShellFeature")) {
            assert(fo.contains(QStringLiteral("openFaceRefs")));
            const QJsonArray oldIdx = fo.value(QStringLiteral("openFaceIndices")).toArray();
            fo.remove(QStringLiteral("openFaceRefs"));
            fo.remove(QStringLiteral("openFaceIndices"));
            fo[QStringLiteral("faceIndices")] = oldIdx; // Test legacy alias key too!
        }
        featsArr[i] = fo;
    }
    json[QStringLiteral("features")] = featsArr;

    Model::PartDocument legacyLoaded;
    Model::ProjectMetadataV2 legacyMeta;
    QString loadErr;
    assert(Model::ProjectSerializerV2::deserializeFromJson(json, legacyLoaded, legacyMeta, QString(), &loadErr));
    assert(loadErr.isEmpty());
    assert(std::abs(solidVolume(legacyLoaded.shape()) - expectedShellVol2) <= 1e-3);
}

// === Suite 3: Parametric Sketch Host-Face Attachment, Tilt U-Axis Stability & .tcproj Round-Trip ===
void testSuite3ParametricHostFaceSketchAndRoundTrip()
{
    std::cout << "[Stage2A-3] Testing Sketch m_hostSupport (thickness, translation, oblique tilt & .tcproj)..." << std::endl;

    Model::PartDocument doc;
    // 1. Base block: 100 x 80 x 12 mm centered at (0, 0) on XY
    RectSketchHandles skBase = addRectSketch(doc, -50.0, -40.0, 100.0, 80.0, Geometry::Plane::XY());
    auto extBase = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    extBase->setSketch(skBase.sketch);
    extBase->setDepth(12.0);
    Model::ExtrudeFeature* extBasePtr = extBase.get();
    doc.addFeature(std::move(extBase));
    doc.recompute();

    // 2. Boss Sketch_2 (40 x 30 mm centered on top face at Z = 12) attached parametrically via TopoRef
    const TopoDS_Face baseTopFace = findPlanarFaceByNormalAndPoint(
        extBasePtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(0.0, 0.0, 12.0));
    assert(!baseTopFace.IsNull());
    const Model::TopoRef baseTopRef = Model::TopoRefResolver::captureFaceRef(
        1, extBasePtr->id(), Model::TopoRole::TopCap, -1,
        baseTopFace, extBasePtr->shape(), extBasePtr->shapeHistory());

    const Geometry::Plane initTopPlane(
        Geometry::Point3(0.0, 0.0, 12.0),
        Geometry::Vector3(0.0, 0.0, 1.0),
        Geometry::Vector3(1.0, 0.0, 0.0));
    RectSketchHandles skBoss = addRectSketch(doc, -20.0, -15.0, 40.0, 30.0, initTopPlane);
    assert(doc.attachSketchToSolidFace(skBoss.sketch->id(), extBasePtr->id(), baseTopRef, false));

    auto extBoss = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    extBoss->setSketch(skBoss.sketch);
    extBoss->setDepth(10.0);
    extBoss->setMergeResult(true);
    extBoss->setMergeTargetFeature(extBasePtr);
    Model::ExtrudeFeature* extBossPtr = extBoss.get();
    doc.addFeature(std::move(extBoss));
    doc.recompute();

    // Cycle guard: attaching base sketch skBase onto extBase (which depends on skBase) MUST fail!
    assert(!doc.attachSketchToSolidFace(skBase.sketch->id(), extBasePtr->id(), baseTopRef, false));

    // 3. Blind Hole Sketch_3 (R = 5 mm circle) hosted on Boss Top Face (at Z = 22) + CutExtrude (depth = 8 mm)
    const TopoDS_Face bossTopFace = findPlanarFaceByNormalAndPoint(
        extBossPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(0.0, 0.0, 22.0));
    assert(!bossTopFace.IsNull());
    const Model::TopoRef bossTopRef = Model::TopoRefResolver::captureFaceRef(
        1, extBossPtr->id(), Model::TopoRole::TopCap, -1,
        bossTopFace, extBossPtr->shape(), extBossPtr->shapeHistory());

    Model::Sketch* skHole = doc.addSketch(Geometry::Plane(
        Geometry::Point3(0.0, 0.0, 22.0),
        Geometry::Vector3(0.0, 0.0, 1.0),
        Geometry::Vector3(1.0, 0.0, 0.0)));
    skHole->addCircle(0.0, 0.0, 5.0);
    assert(skHole->recompute());
    assert(doc.attachSketchToSolidFace(skHole->id(), extBossPtr->id(), bossTopRef, false));

    auto cutHole = std::make_unique<Model::CutExtrudeFeature>(doc.nextObjectId());
    cutHole->setSketch(skHole);
    cutHole->setTargetBody(extBossPtr);
    cutHole->setDepth(8.0);
    cutHole->setFlipDirection(true); // Cut downward (-Z) into boss
    Model::CutExtrudeFeature* cutHolePtr = cutHole.get();
    doc.addFeature(std::move(cutHole));
    doc.recompute();
    assert(cutHolePtr->isValid());

    // 4. OffsetFace (+5 mm on +X wall of base at X = 50 -> X becomes 55, adding 5 * 80 * baseThickness)
    const TopoDS_Face basePlusX = findPlanarFaceByNormalAndPoint(
        cutHolePtr->shape(), gp_Dir(1.0, 0.0, 0.0), gp_Pnt(50.0, 0.0, 6.0));
    assert(!basePlusX.IsNull());
    const Model::TopoRef basePlusXRef = Model::TopoRefResolver::captureFaceRef(
        1, cutHolePtr->id(), Model::TopoRole::SideWall, skBase.right->id(),
        basePlusX, cutHolePtr->shape(), cutHolePtr->shapeHistory());

    auto offSide = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
    offSide->setTargetBody(cutHolePtr);
    offSide->setFaceRef(basePlusXRef);
    offSide->setOffsetMm(5.0);
    Model::OffsetFaceFeature* offSidePtr = offSide.get();
    doc.addFeature(std::move(offSide));

    // 5. Independent 2nd body with ShellFeature hosted on a top-face sketch to verify Shell in same project
    Model::Sketch* skPod = doc.addSketch(Geometry::Plane(
        Geometry::Point3(0.0, 0.0, 12.0),
        Geometry::Vector3(0.0, 0.0, 1.0),
        Geometry::Vector3(1.0, 0.0, 0.0)));
    {
        auto* q0 = skPod->addPoint(120.0, -20.0);
        auto* q1 = skPod->addPoint(160.0, -20.0);
        auto* q2 = skPod->addPoint(160.0, 20.0);
        auto* q3 = skPod->addPoint(120.0, 20.0);
        skPod->addLine(q0, q1); skPod->addLine(q1, q2); skPod->addLine(q2, q3); skPod->addLine(q3, q0);
        assert(skPod->recompute());
        assert(doc.attachSketchToSolidFace(skPod->id(), extBasePtr->id(), baseTopRef, false));
    }
    auto extPod = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    extPod->setSketch(skPod);
    extPod->setDepth(16.0);
    extPod->setMergeResult(false);
    Model::ExtrudeFeature* extPodPtr = extPod.get();
    doc.addFeature(std::move(extPod));
    doc.recompute();

    const TopoDS_Face podTop = findPlanarFaceByNormalAndPoint(
        extPodPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(140.0, 0.0, 28.0));
    assert(!podTop.IsNull());
    const Model::TopoRef podTopRef = Model::TopoRefResolver::captureFaceRef(
        2, extPodPtr->id(), Model::TopoRole::TopCap, -1,
        podTop, extPodPtr->shape(), extPodPtr->shapeHistory());

    auto shPod = std::make_unique<Model::ShellFeature>(doc.nextObjectId());
    shPod->setTargetBody(extPodPtr);
    shPod->setWallThicknessMm(2.0);
    shPod->setOpenFaceRefs({podTopRef});
    doc.addFeature(std::move(shPod));
    doc.recompute();

    auto expectedTotalVolume = [](double baseDepth) {
        // Body 1: (100 + 5) * 80 * baseDepth + (40 * 30 * 10) - (pi * 5^2 * 8)
        const double vBody1 = (105.0 * 80.0 * baseDepth) + (40.0 * 30.0 * 10.0) - (kPi * 25.0 * 8.0);
        // Body 2 (Pod shelled t=2 open top): 40*40*16 - 36*36*14
        const double vBody2 = (40.0 * 40.0 * 16.0) - (36.0 * 36.0 * 14.0);
        return vBody1 + vBody2;
    };

    assert(std::abs(solidVolume(doc.shape()) - expectedTotalVolume(12.0)) <= 1e-3);

    // Edit base thickness 12 -> 28 mm directly in memory!
    extBasePtr->setDepth(28.0);
    doc.markDirty(extBasePtr->id());
    doc.recompute();

    assert(std::abs(skBoss.sketch->plane().origin().z() - 28.0) <= 1e-6);
    assert(std::abs(skHole->plane().origin().z() - 38.0) <= 1e-6);
    assert(skBoss.sketch->plane().xAxis().dot(Geometry::Vector3(1.0, 0.0, 0.0)) > 0.999999);
    assert(std::abs(solidVolume(doc.shape()) - expectedTotalVolume(28.0)) <= 1e-3);

    // Round-trip save & load via .tcproj, then edit base thickness AGAIN (28 -> 42 mm)!
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString tcprojPath = tmpDir.filePath(QStringLiteral("stage2a_host_face.tcproj"));
    QString err;
    assert(Model::ProjectSerializerV2::saveToFile(doc, {}, tcprojPath, &err));

    Model::PartDocument loadedDoc;
    Model::ProjectMetadataV2 loadedMeta;
    assert(Model::ProjectSerializerV2::loadFromFile(loadedDoc, loadedMeta, tcprojPath, &err));
    assert(std::abs(solidVolume(loadedDoc.shape()) - expectedTotalVolume(28.0)) <= 1e-3);

    auto* loadedBase = dynamic_cast<Model::ExtrudeFeature*>(loadedDoc.feature(extBasePtr->id()));
    assert(loadedBase != nullptr);
    loadedBase->setDepth(42.0);
    loadedDoc.markDirty(loadedBase->id());
    loadedDoc.recompute();

    auto* loadedBossSk = loadedDoc.sketch(skBoss.sketch->id());
    auto* loadedHoleSk = loadedDoc.sketch(skHole->id());
    assert(loadedBossSk != nullptr && std::abs(loadedBossSk->plane().origin().z() - 42.0) <= 1e-6);
    assert(loadedHoleSk != nullptr && std::abs(loadedHoleSk->plane().origin().z() - 52.0) <= 1e-6);
    assert(std::abs(solidVolume(loadedDoc.shape()) - expectedTotalVolume(42.0)) <= 1e-3);

    // Oblique tilt test (tilt base ReferencePlane by 25 deg around X -> base solid tilts -> child Sketch tilts smoothly without 180 deg U-flip!)
    const int customRpId = loadedDoc.addReferencePlane(QStringLiteral("BaseDatum"), Geometry::Plane::XY());
    assert(Model::PartHistoryOps::reattachSketchToReferencePlane(loadedDoc, skBase.sketch->id(), customRpId, false, &err));

    const double tiltRad = 25.0 * kPi / 180.0;
    const Geometry::Plane tiltedDatum(
        Geometry::Point3(0.0, 0.0, 0.0),
        Geometry::Vector3(0.0, -std::sin(tiltRad), std::cos(tiltRad)),
        Geometry::Vector3(1.0, 0.0, 0.0));
    loadedDoc.addReferencePlaneWithId(customRpId, QStringLiteral("BaseDatum"), tiltedDatum, true);
    loadedDoc.recompute();

    // Rigid rotation of the entire assembly preserves exact total volume!
    assert(loadedBossSk->plane().normal().dot(tiltedDatum.normal()) >= 1.0 - 1e-7);
    assert(loadedBossSk->plane().xAxis().dot(Geometry::Vector3(1.0, 0.0, 0.0)) >= 0.999999);
    assert(std::abs(solidVolume(loadedDoc.shape()) - expectedTotalVolume(42.0)) <= 1e-3);
    (void)offSidePtr;
}

// === Suite 4: StaleMissingRef & Ambiguous Safety When Originating Entity Is Deleted ===
void testSuite4StaleMissingRefAndAmbiguousSafety()
{
    std::cout << "[Stage2A-4] Testing explicit StaleMissingRef & Ambiguous safety on entity deletion..." << std::endl;

    Model::PartDocument doc;
    RectSketchHandles sk = addRectSketch(doc, 0.0, 0.0, 80.0, 60.0);
    auto* hole1 = sk.sketch->addCircle(25.0, 30.0, 7.0);
    auto* hole2 = sk.sketch->addCircle(55.0, 30.0, 7.0);
    assert(hole1 && hole2 && sk.sketch->recompute());

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(sk.sketch);
    ext->setDepth(15.0);
    Model::ExtrudeFeature* extPtr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();

    // Fillet ONLY hole1's top circular rim (around X=25, Y=30, Z=15)
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(extPtr->shape(), TopAbs_EDGE, edges);
    TopoDS_Edge hole1TopEdge;
    for (int i = 1; i <= edges.Extent(); ++i) {
        const TopoDS_Edge e = TopoDS::Edge(edges(i));
        BRepAdaptor_Curve crv(e);
        if (crv.GetType() == GeomAbs_Circle &&
            std::abs(crv.Circle().Location().X() - 25.0) < 1e-2 &&
            std::abs(crv.Circle().Location().Z() - 15.0) < 1e-2) {
            hole1TopEdge = e;
            break;
        }
    }
    assert(!hole1TopEdge.IsNull());
    const Model::TopoRef hole1EdgeRef = Model::SolidEdgeSelector::captureEdgeRef(
        1, extPtr->id(), hole1TopEdge, extPtr->shape(), extPtr->shapeHistory());

    auto fil = std::make_unique<Model::FilletFeature>(doc.nextObjectId());
    fil->setBaseFeature(extPtr);
    fil->setRadius(1.5);
    fil->setEdgeRefs({hole1EdgeRef});
    fil->setTangentPropagation(false);
    Model::FilletFeature* filPtr = fil.get();
    doc.addFeature(std::move(fil));
    doc.recompute();
    assert(filPtr->isValid());

    // Now DELETE hole1 completely from Sketch! hole2 at (55, 30) still exists with identical radius 7.0!
    // TopoRef v2 MUST report StaleMissingRef and MUST NOT jump onto hole2!
    const int hole1CenterId = hole1->center()->id();
    assert(sk.sketch->removeEntity(hole1->id()));
    assert(sk.sketch->removeEntity(hole1CenterId));
    doc.markDirty(sk.sketch->id());
    doc.recompute();

    const Model::TopoResolveResult edgeAfterDel = Model::SolidEdgeSelector::resolveEdge(
        hole1EdgeRef, extPtr->shape(), extPtr->shapeHistory());
    assert(edgeAfterDel.state == Model::TopoRefState::StaleMissingRef);
    assert(!filPtr->isValid());
    assert(filPtr->unresolvedEdgeRefCount() == 1);

    // Also test deleting a solid boss face that hosts a child Sketch, OffsetFace, and Shell!
    Model::PartDocument bossDoc;
    RectSketchHandles baseSk = addRectSketch(bossDoc, 0.0, 0.0, 60.0, 60.0);
    // Add a separate island boss profile in the same sketch at [80..100] x [10..30]
    auto* b0 = baseSk.sketch->addPoint(80.0, 10.0);
    auto* b1 = baseSk.sketch->addPoint(100.0, 10.0);
    auto* b2 = baseSk.sketch->addPoint(100.0, 30.0);
    auto* b3 = baseSk.sketch->addPoint(80.0, 30.0);
    auto* bl0 = baseSk.sketch->addLine(b0, b1);
    auto* bl1 = baseSk.sketch->addLine(b1, b2);
    auto* bl2 = baseSk.sketch->addLine(b2, b3);
    auto* bl3 = baseSk.sketch->addLine(b3, b0);
    assert(baseSk.sketch->recompute());

    auto extIslands = std::make_unique<Model::ExtrudeFeature>(bossDoc.nextObjectId());
    extIslands->setSketch(baseSk.sketch);
    extIslands->setDepth(10.0);
    Model::ExtrudeFeature* extIslandsPtr = extIslands.get();
    bossDoc.addFeature(std::move(extIslands));
    bossDoc.recompute();

    // Capture the +X side wall of the island boss (created by bl1 at X=100, Y=20, Z=5)
    const TopoDS_Face islandWall = findPlanarFaceByNormalAndPoint(
        extIslandsPtr->shape(), gp_Dir(1.0, 0.0, 0.0), gp_Pnt(100.0, 20.0, 5.0));
    assert(!islandWall.IsNull());
    const Model::TopoRef islandWallRef = Model::TopoRefResolver::captureFaceRef(
        2, extIslandsPtr->id(), Model::TopoRole::SideWall, bl1->id(),
        islandWall, extIslandsPtr->shape(), extIslandsPtr->shapeHistory());

    Model::Sketch* childSk = bossDoc.addSketch(Geometry::Plane(
        Geometry::Point3(100.0, 20.0, 5.0),
        Geometry::Vector3(1.0, 0.0, 0.0),
        Geometry::Vector3(0.0, 1.0, 0.0)));
    childSk->addCircle(0.0, 0.0, 3.0);
    assert(childSk->recompute());
    assert(bossDoc.attachSketchToSolidFace(childSk->id(), extIslandsPtr->id(), islandWallRef, false));

    auto offIsland = std::make_unique<Model::OffsetFaceFeature>(bossDoc.nextObjectId());
    offIsland->setTargetBody(extIslandsPtr);
    offIsland->setFaceRef(islandWallRef);
    offIsland->setOffsetMm(4.0);
    Model::OffsetFaceFeature* offIslandPtr = offIsland.get();
    bossDoc.addFeature(std::move(offIsland));
    bossDoc.recompute();
    assert(offIslandPtr->isValid());
    assert(childSk->hostSupportState() == Model::TopoRefState::Valid);

    // Delete the island boss lines from baseSk! The main 60x60 block still has a +X face at X=60,
    // so a naive normal-only resolver would mistakenly offset X=60! TopoRef v2 MUST flag StaleMissingRef!
    bossDoc.markDirty(baseSk.sketch->id());
    baseSk.sketch->removeEntity(bl0->id());
    baseSk.sketch->removeEntity(bl1->id());
    baseSk.sketch->removeEntity(bl2->id());
    baseSk.sketch->removeEntity(bl3->id());
    baseSk.sketch->removeEntity(b0->id());
    baseSk.sketch->removeEntity(b1->id());
    baseSk.sketch->removeEntity(b2->id());
    baseSk.sketch->removeEntity(b3->id());
    bossDoc.recompute();

    const auto wallResolveAfterDel = Model::TopoRefResolver::resolveFace(
        islandWallRef, extIslandsPtr->shape(), -1, extIslandsPtr->shapeHistory());
    assert(wallResolveAfterDel.state == Model::TopoRefState::StaleMissingRef);
    assert(!offIslandPtr->isValid());
    assert(offIslandPtr->unresolvedFaceRefCount() == 1);
    assert(childSk->hostSupportState() == Model::TopoRefState::StaleMissingRef);
    assert(!childSk->isValid());

    // Ambiguous state test: un-provenanced ref equidistant between two identical coplanar top faces
    const TopoDS_Shape boxA = BRepPrimAPI_MakeBox(gp_Pnt(-30.0, -10.0, 0.0), 20.0, 20.0, 10.0).Shape();
    const TopoDS_Shape boxB = BRepPrimAPI_MakeBox(gp_Pnt(10.0, -10.0, 0.0), 20.0, 20.0, 10.0).Shape();
    TopoDS_Compound twinComp;
    BRep_Builder bld;
    bld.MakeCompound(twinComp);
    bld.Add(twinComp, boxA);
    bld.Add(twinComp, boxB);

    Model::TopoRef midRef;
    midRef.creatorFeatureId = 99;
    midRef.role = Model::TopoRole::TopCap;
    midRef.centroid = {0.0, 0.0, 10.0};
    midRef.normal = {0.0, 0.0, 1.0};
    midRef.areaOrLength = 400.0;
    const auto ambigRes = Model::TopoRefResolver::resolveFace(midRef, twinComp, 99, nullptr);
    assert(ambigRes.state == Model::TopoRefState::Ambiguous);
}

// === Suite 5: Adversarial Edge Cases (Null/Empty Inputs, Inward Pull Provenance, Offset Origin, Suppress & Detach/Restore) ===
void testSuite5AdversarialEdgeCases()
{
    std::cout << "[Stage2A-5] Testing adversarial edge cases (null inputs, inward pull, 2D offset origin, suppress & detach/restore)..." << std::endl;

    // 5A. Empty / Null boundary safety
    const Model::TopoRef emptyRef{};
    const TopoDS_Shape nullShape;
    assert(!Model::TopoRefResolver::resolveFace(emptyRef, nullShape).isValid());
    assert(!Model::SolidEdgeSelector::resolveEdge(emptyRef, nullShape).isValid());
    assert(Model::SolidEdgeSelector::classifyEdgeConvexity(nullShape, TopoDS_Edge()) == Model::DihedralConvexity::Unknown);

    // 5B. Inward Pull OffsetFace (-4 mm on TopCap) -> Hosted Sketch with non-zero 2D origin offset -> Suppress/Unsuppress & Detach/Restore
    Model::PartDocument doc;
    RectSketchHandles skBase = addRectSketch(doc, -30.0, -25.0, 60.0, 50.0);
    auto ext1 = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext1->setSketch(skBase.sketch);
    ext1->setDepth(20.0);
    Model::ExtrudeFeature* ext1Ptr = ext1.get();
    doc.addFeature(std::move(ext1));
    doc.recompute();

    const TopoDS_Face top0 = findPlanarFaceByNormalAndPoint(ext1Ptr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(0.0, 0.0, 20.0));
    assert(!top0.IsNull());
    const Model::TopoRef top0Ref = Model::TopoRefResolver::captureFaceRef(
        1, ext1Ptr->id(), Model::TopoRole::TopCap, -1, top0, ext1Ptr->shape(), ext1Ptr->shapeHistory());

    // Pull TopCap INWARD by -4 mm -> height becomes 16 mm
    auto pullOff = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
    pullOff->setTargetBody(ext1Ptr);
    pullOff->setFaceRef(top0Ref);
    pullOff->setOffsetMm(-4.0);
    Model::OffsetFaceFeature* pullOffPtr = pullOff.get();
    doc.addFeature(std::move(pullOff));
    doc.recompute();
    assert(pullOffPtr->isValid());
    assert(std::abs(solidVolume(pullOffPtr->shape()) - (60.0 * 50.0 * 16.0)) <= 1e-3);

    // Host a Sketch with OFF-CENTER origin (12, -8, 16) on the inward-pulled TopCap!
    const TopoDS_Face pulledTop = findPlanarFaceByNormalAndPoint(pullOffPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(0.0, 0.0, 16.0));
    assert(!pulledTop.IsNull());
    const Model::TopoRef pulledTopRef = Model::TopoRefResolver::captureFaceRef(
        1, pullOffPtr->id(), Model::TopoRole::TopCap, -1, pulledTop, pullOffPtr->shape(), pullOffPtr->shapeHistory());

    Model::Sketch* offOriginSk = doc.addSketch(Geometry::Plane(
        Geometry::Point3(12.0, -8.0, 16.0),
        Geometry::Vector3(0.0, 0.0, 1.0),
        Geometry::Vector3(1.0, 0.0, 0.0)));
    {
        auto* p0 = offOriginSk->addPoint(-5.0, -5.0);
        auto* p1 = offOriginSk->addPoint(5.0, -5.0);
        auto* p2 = offOriginSk->addPoint(5.0, 5.0);
        auto* p3 = offOriginSk->addPoint(-5.0, 5.0);
        offOriginSk->addLine(p0, p1); offOriginSk->addLine(p1, p2);
        offOriginSk->addLine(p2, p3); offOriginSk->addLine(p3, p0);
        assert(offOriginSk->recompute());
    }
    assert(doc.attachSketchToSolidFace(offOriginSk->id(), pullOffPtr->id(), pulledTopRef, false));
    assert(std::abs(offOriginSk->plane().origin().x() - 12.0) <= 1e-6);
    assert(std::abs(offOriginSk->plane().origin().y() - (-8.0)) <= 1e-6);

    auto boss2 = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    boss2->setSketch(offOriginSk);
    boss2->setDepth(6.0);
    boss2->setMergeResult(true);
    boss2->setMergeTargetFeature(pullOffPtr);
    Model::ExtrudeFeature* boss2Ptr = boss2.get();
    doc.addFeature(std::move(boss2));
    doc.recompute();

    const double expectedV16 = (60.0 * 50.0 * 16.0) + (10.0 * 10.0 * 6.0);
    assert(std::abs(solidVolume(doc.shape()) - expectedV16) <= 1e-3);

    // Change base height 20 -> 30 mm (inward pull -4 -> 26 mm) AND verify off-center Sketch origin moves to (12, -8, 26)!
    ext1Ptr->setDepth(30.0);
    doc.markDirty(ext1Ptr->id());
    doc.recompute();
    assert(std::abs(offOriginSk->plane().origin().x() - 12.0) <= 1e-6);
    assert(std::abs(offOriginSk->plane().origin().y() - (-8.0)) <= 1e-6);
    assert(std::abs(offOriginSk->plane().origin().z() - 26.0) <= 1e-6);
    const double expectedV26 = (60.0 * 50.0 * 26.0) + (10.0 * 10.0 * 6.0);
    assert(std::abs(solidVolume(doc.shape()) - expectedV26) <= 1e-3);

    // Suppress pullOff -> offOriginSk's host feature is suppressed -> boss2 must also deactivate cleanly!
    pullOffPtr->setSuppressed(true);
    doc.markDirty(pullOffPtr->id());
    doc.recompute();
    assert(std::abs(solidVolume(doc.shape()) - (60.0 * 50.0 * 30.0)) <= 1e-3);

    // Unsuppress pullOff -> full chain recovers exact volume!
    pullOffPtr->setSuppressed(false);
    doc.markDirty(pullOffPtr->id());
    doc.recompute();
    assert(std::abs(solidVolume(doc.shape()) - expectedV26) <= 1e-3);

    // Detach & Restore pullOff (Undo/Redo simulation) -> Sketch dependency must rebind & rebuild!
    const int pullId = pullOffPtr->id();
    auto detached = doc.detachFeatureForUndo(pullId);
    assert(detached.feature != nullptr);
    assert(doc.restoreDetachedFeature(std::move(detached)));
    ext1Ptr->setDepth(35.0);
    doc.markDirty(ext1Ptr->id());
    doc.recompute();
    const double expectedV31 = (60.0 * 50.0 * 31.0) + (10.0 * 10.0 * 6.0);
    assert(std::abs(solidVolume(doc.shape()) - expectedV31) <= 1e-3);
    assert(std::abs(offOriginSk->plane().origin().z() - 31.0) <= 1e-6);

    // Verify PartHistoryOps::allDownstreamDependentsOf traverses through hosted Sketch to boss2!
    const auto depsOfExt1 = Model::PartHistoryOps::allDownstreamDependentsOf(doc, ext1Ptr->id());
    assert(std::find(depsOfExt1.begin(), depsOfExt1.end(), boss2Ptr->id()) != depsOfExt1.end());

    // Mid-plane partial RevolveFeature provenance & TopCap TopoRef resolution across 120 -> 180 deg edit!
    {
        Model::PartDocument revDoc;
        Model::Sketch* revSk = revDoc.addSketch(Geometry::Plane(
            Geometry::Point3::origin(), Geometry::Vector3::unitY(), Geometry::Vector3::unitX()));
        auto* p0 = revSk->addPoint(20.0, -5.0);
        auto* p1 = revSk->addPoint(30.0, -5.0);
        auto* p2 = revSk->addPoint(30.0, 5.0);
        auto* p3 = revSk->addPoint(20.0, 5.0);
        revSk->addLine(p0, p1); revSk->addLine(p1, p2);
        revSk->addLine(p2, p3); revSk->addLine(p3, p0);
        assert(revSk->recompute());

        auto rev = std::make_unique<Model::RevolveFeature>(revDoc.nextObjectId());
        rev->setSketch(revSk);
        rev->setAxis(0.0, 0.0, 0.0, 0.0, 0.0, 1.0);
        rev->setAngle(120.0);
        rev->setMidPlane(true);
        Model::RevolveFeature* revPtr = rev.get();
        revDoc.addFeature(std::move(rev));
        revDoc.recompute();
        assert(revPtr->isValid());

        // Capture TopCap face from the 120-deg midplane revolve
        assert(revPtr->shapeHistory() != nullptr);
        TopoDS_Face topCap120;
        for (TopExp_Explorer exp(revPtr->shape(), TopAbs_FACE); exp.More(); exp.Next()) {
            const TopoDS_Face f = TopoDS::Face(exp.Current());
            Model::SemanticFaceKey key;
            if (revPtr->shapeHistory()->findFaceKey(f, key) && key.role == Model::TopoRole::TopCap) {
                topCap120 = f;
                break;
            }
        }
        assert(!topCap120.IsNull());
        const Model::TopoRef capRef = Model::TopoRefResolver::captureFaceRef(
            1, revPtr->id(), Model::TopoRole::TopCap, -1,
            topCap120, revPtr->shape(), revPtr->shapeHistory());

        // Change midplane revolve angle 120 -> 180 deg -> TopCap rotates 30 deg further, Tier-2 resolves it!
        revPtr->setAngle(180.0);
        revDoc.markDirty(revPtr->id());
        revDoc.recompute();
        assert(revPtr->isValid());
        const auto resCap = Model::TopoRefResolver::resolveFace(
            capRef, revPtr->shape(), revPtr->id(), revPtr->shapeHistory());
        assert(resCap.isValid());
        assert(resCap.diagnostic.contains(QStringLiteral("semantic provenance")));
    }
}

// === Suite 6: Reviewer Adversarial Breakage Regressions ===
void testSuite6ReviewerBreakageRegressions()
{
    std::cout << "[Stage2A-6] Testing reviewer breakage regressions (multi-island TopCap delete, multi-hole delete, concentric circle radius, SplitBody, Rib, removeReferencePlane, orphan Sketch .tcproj)..." << std::endl;

    // 6A. Deleting multi-profile island MUST report StaleMissingRef for its TopCap (both Island 1 deleted & Island 0 deleted)!
    {
        Model::PartDocument doc;
        RectSketchHandles sk = addRectSketch(doc, 0.0, 0.0, 60.0, 60.0);
        auto* q0 = sk.sketch->addPoint(80.0, 10.0);
        auto* q1 = sk.sketch->addPoint(100.0, 10.0);
        auto* q2 = sk.sketch->addPoint(100.0, 30.0);
        auto* q3 = sk.sketch->addPoint(80.0, 30.0);
        auto* ql0 = sk.sketch->addLine(q0, q1);
        auto* ql1 = sk.sketch->addLine(q1, q2);
        auto* ql2 = sk.sketch->addLine(q2, q3);
        auto* ql3 = sk.sketch->addLine(q3, q0);
        assert(sk.sketch->recompute());

        auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        ext->setSketch(sk.sketch);
        ext->setDepth(10.0);
        Model::ExtrudeFeature* extPtr = ext.get();
        doc.addFeature(std::move(ext));
        doc.recompute();

        const TopoDS_Face island1Top = findPlanarFaceByNormalAndPoint(
            extPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(90.0, 20.0, 10.0));
        const TopoDS_Face island0Top = findPlanarFaceByNormalAndPoint(
            extPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(30.0, 30.0, 10.0));
        assert(!island1Top.IsNull() && !island0Top.IsNull());

        const Model::TopoRef island1TopRef = Model::TopoRefResolver::captureFaceRef(
            2, extPtr->id(), Model::TopoRole::TopCap, -1,
            island1Top, extPtr->shape(), extPtr->shapeHistory());
        const Model::TopoRef island0TopRef = Model::TopoRefResolver::captureFaceRef(
            1, extPtr->id(), Model::TopoRole::TopCap, -1,
            island0Top, extPtr->shape(), extPtr->shapeHistory());

        auto off1 = std::make_unique<Model::OffsetFaceFeature>(doc.nextObjectId());
        off1->setTargetBody(extPtr);
        off1->setFaceRef(island1TopRef);
        off1->setOffsetMm(5.0);
        Model::OffsetFaceFeature* off1Ptr = off1.get();
        doc.addFeature(std::move(off1));

        Model::Sketch* skOnIsland1 = doc.addSketch(Geometry::Plane(
            Geometry::Point3(90.0, 20.0, 10.0),
            Geometry::Vector3(0.0, 0.0, 1.0),
            Geometry::Vector3(1.0, 0.0, 0.0)));
        skOnIsland1->addCircle(0.0, 0.0, 4.0);
        assert(skOnIsland1->recompute());
        assert(doc.attachSketchToSolidFace(skOnIsland1->id(), extPtr->id(), island1TopRef, false));
        doc.recompute();
        assert(off1Ptr->isValid());
        assert(skOnIsland1->hostSupportState() == Model::TopoRefState::Valid);

        // Delete Island 1 -> MUST NOT jump onto Island 0's TopCap!
        sk.sketch->removeEntity(ql0->id());
        sk.sketch->removeEntity(ql1->id());
        sk.sketch->removeEntity(ql2->id());
        sk.sketch->removeEntity(ql3->id());
        sk.sketch->removeEntity(q0->id());
        sk.sketch->removeEntity(q1->id());
        sk.sketch->removeEntity(q2->id());
        sk.sketch->removeEntity(q3->id());
        doc.markDirty(sk.sketch->id());
        doc.recompute();

        assert(Model::TopoRefResolver::resolveFace(
            island1TopRef, extPtr->shape(), extPtr->id(), extPtr->shapeHistory()).state ==
               Model::TopoRefState::StaleMissingRef);
        assert(!off1Ptr->isValid());
        assert(skOnIsland1->hostSupportState() == Model::TopoRefState::StaleMissingRef);
        assert(Model::TopoRefResolver::resolveFace(
            island0TopRef, extPtr->shape(), extPtr->id(), extPtr->shapeHistory()).isValid());

        // Symmetric check: delete Island 0 instead so Island 1 renumbers profileIndex 1 -> 0!
        Model::PartDocument docRenumber;
        RectSketchHandles skR = addRectSketch(docRenumber, 0.0, 0.0, 60.0, 60.0);
        auto* r0 = skR.sketch->addPoint(80.0, 10.0);
        auto* r1 = skR.sketch->addPoint(100.0, 10.0);
        auto* r2 = skR.sketch->addPoint(100.0, 30.0);
        auto* r3 = skR.sketch->addPoint(80.0, 30.0);
        skR.sketch->addLine(r0, r1); skR.sketch->addLine(r1, r2);
        skR.sketch->addLine(r2, r3); skR.sketch->addLine(r3, r0);
        assert(skR.sketch->recompute());
        auto extR = std::make_unique<Model::ExtrudeFeature>(docRenumber.nextObjectId());
        extR->setSketch(skR.sketch);
        extR->setDepth(10.0);
        Model::ExtrudeFeature* extRPtr = extR.get();
        docRenumber.addFeature(std::move(extR));
        docRenumber.recompute();

        const TopoDS_Face rIsl0Top = findPlanarFaceByNormalAndPoint(extRPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(30.0, 30.0, 10.0));
        const TopoDS_Face rIsl1Top = findPlanarFaceByNormalAndPoint(extRPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(90.0, 20.0, 10.0));
        const Model::TopoRef rIsl0Ref = Model::TopoRefResolver::captureFaceRef(1, extRPtr->id(), Model::TopoRole::TopCap, -1, rIsl0Top, extRPtr->shape(), extRPtr->shapeHistory());
        const Model::TopoRef rIsl1Ref = Model::TopoRefResolver::captureFaceRef(2, extRPtr->id(), Model::TopoRole::TopCap, -1, rIsl1Top, extRPtr->shape(), extRPtr->shapeHistory());

        skR.sketch->removeEntity(skR.bottom->id());
        skR.sketch->removeEntity(skR.right->id());
        skR.sketch->removeEntity(skR.top->id());
        skR.sketch->removeEntity(skR.left->id());
        skR.sketch->removeEntity(skR.p0->id());
        skR.sketch->removeEntity(skR.p1->id());
        skR.sketch->removeEntity(skR.p2->id());
        skR.sketch->removeEntity(skR.p3->id());
        docRenumber.markDirty(skR.sketch->id());
        docRenumber.recompute();

        assert(Model::TopoRefResolver::resolveFace(rIsl0Ref, extRPtr->shape(), extRPtr->id(), extRPtr->shapeHistory()).state ==
               Model::TopoRefState::StaleMissingRef);
        const auto survRes = Model::TopoRefResolver::resolveFace(rIsl1Ref, extRPtr->shape(), extRPtr->id(), extRPtr->shapeHistory());
        assert(survRes.isValid());
        GProp_GProps survProps;
        BRepGProp::SurfaceProperties(survRes.shape, survProps);
        assert(std::abs(survProps.CentreOfMass().X() - 90.0) <= 1e-2);
    }

    // 6B. Multi-hole HoleWizard: deleting Hole #2 MUST report StaleMissingRef and MUST NOT fillet Hole #1!
    {
        Model::PartDocument doc;
        addRectSketch(doc, 0.0, 0.0, 100.0, 60.0);
        auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        ext->setSketch(doc.sketches().front());
        ext->setDepth(12.0);
        Model::ExtrudeFeature* extPtr = ext.get();
        doc.addFeature(std::move(ext));

        auto hw = std::make_unique<Model::HoleWizardFeature>(doc.nextObjectId());
        hw->setTargetBody(extPtr);
        hw->setBoltSize(QStringLiteral("M10")); // clearanceDia = 11.0 -> R = 5.5
        hw->setThroughAll(true);
        hw->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
        hw->setEntryPoints({Eigen::Vector3d(20.0, 30.0, 12.0), Eigen::Vector3d(80.0, 30.0, 12.0)});
        Model::HoleWizardFeature* hwPtr = hw.get();
        doc.addFeature(std::move(hw));
        doc.recompute();
        assert(hwPtr->isValid());

        // Capture ONLY Hole #2's top rim at (80, 30, 12)
        TopoDS_Edge hole2Rim;
        TopTools_IndexedMapOfShape edges;
        TopExp::MapShapes(hwPtr->shape(), TopAbs_EDGE, edges);
        for (int i = 1; i <= edges.Extent(); ++i) {
            const TopoDS_Edge e = TopoDS::Edge(edges(i));
            BRepAdaptor_Curve crv(e);
            if (crv.GetType() == GeomAbs_Circle &&
                std::abs(crv.Circle().Location().X() - 80.0) < 1e-2 &&
                std::abs(crv.Circle().Location().Z() - 12.0) < 1e-2) {
                hole2Rim = e;
                break;
            }
        }
        assert(!hole2Rim.IsNull());
        const Model::TopoRef hole2Ref = Model::SolidEdgeSelector::captureEdgeRef(
            1, hwPtr->id(), hole2Rim, hwPtr->shape(), hwPtr->shapeHistory());

        auto fil = std::make_unique<Model::FilletFeature>(doc.nextObjectId());
        fil->setBaseFeature(hwPtr);
        fil->setRadius(1.2);
        fil->setEdgeRefs({hole2Ref});
        fil->setTangentPropagation(false);
        Model::FilletFeature* filPtr = fil.get();
        doc.addFeature(std::move(fil));
        doc.recompute();
        assert(filPtr->isValid());

        // Remove Hole #2, keeping only Hole #1 at (20, 30, 12)
        hwPtr->setEntryPoint(Eigen::Vector3d(20.0, 30.0, 12.0));
        doc.markDirty(hwPtr->id());
        doc.recompute();

        assert(Model::SolidEdgeSelector::resolveEdge(
            hole2Ref, hwPtr->shape(), hwPtr->shapeHistory()).state ==
               Model::TopoRefState::StaleMissingRef);
        assert(!filPtr->isValid());
        assert(filPtr->unresolvedEdgeRefCount() == 1);
    }

    // 6C. Concentric circular edges in Tier 3 (curveRadius invariance & rejection when inner hole is removed)
    {
        const gp_Ax2 cylAx(gp_Pnt(40.0, 30.0, 0.0), gp_Dir(0.0, 0.0, 1.0));
        const TopoDS_Shape outerDisk = BRepPrimAPI_MakeCylinder(cylAx, 24.0, 12.0).Shape();
        const gp_Ax2 holeAx(gp_Pnt(40.0, 30.0, -1.0), gp_Dir(0.0, 0.0, 1.0));
        const TopoDS_Shape ring = BRepAlgoAPI_Cut(
            outerDisk, BRepPrimAPI_MakeCylinder(holeAx, 6.0, 16.0).Shape()).Shape();
        const TopoDS_Edge innerTopRim = findCircleEdgeAt(ring, 12.0, 6.0);
        assert(!innerTopRim.IsNull());

        const Model::TopoRef innerRef = Model::SolidEdgeSelector::captureEdgeRef(1, 1, innerTopRim, ring, nullptr);
        assert(std::abs(innerRef.curveRadius - 6.0) < 1e-4);

        // On ring (both R=6 and R=24 present at identical center (40,30,12)), MUST pick R=6!
        const auto resolvedOnRing = Model::SolidEdgeSelector::resolveEdge(innerRef, ring, nullptr);
        assert(resolvedOnRing.isValid());
        assert(std::abs(BRepAdaptor_Curve(TopoDS::Edge(resolvedOnRing.shape)).Circle().Radius() - 6.0) < 1e-4);

        // On solid outerDisk (R=6 hole removed, R=24 outer rim still at (40,30,12)), MUST return StaleMissingRef!
        const auto resolvedWithoutHole = Model::SolidEdgeSelector::resolveEdge(innerRef, outerDisk, nullptr);
        assert(resolvedWithoutHole.state == Model::TopoRefState::StaleMissingRef);
    }

    // 6D. SplitBody multi-body Sketch reattachment + .tcproj round-trip + 3x stretch + Rib provenance preservation
    {
        Model::PartDocument doc;
        RectSketchHandles skBase = addRectSketch(doc, -50.0, -20.0, 100.0, 40.0);
        auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        ext->setSketch(skBase.sketch);
        ext->setDepth(12.0);
        Model::ExtrudeFeature* extPtr = ext.get();
        doc.addFeature(std::move(ext));

        auto split = std::make_unique<Model::SplitBodyFeature>(doc.nextObjectId());
        split->setTargetBody(extPtr);
        split->setSplitPlane(Geometry::Plane::YZ()); // Splits at X = 0 into X > 1 and X < -1
        split->setClampGapMm(2.0);
        Model::SplitBodyFeature* splitPtr = split.get();
        doc.addFeature(std::move(split));
        doc.recompute();
        assert(splitPtr->isValid());
        assert(splitPtr->shapeHistory() != nullptr);
        assert(doc.bodyRegistry().activeCount() == 2);

        // Pick top face of the negative-X half (around X = -25.5, Y = 0, Z = 12)
        const TopoDS_Face negHalfTop = findPlanarFaceByNormalAndPoint(
            splitPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(-25.5, 0.0, 12.0), 3.0);
        assert(!negHalfTop.IsNull());
        const Model::TopoRef negHalfTopRef = Model::TopoRefResolver::captureFaceRef(
            2, splitPtr->id(), Model::TopoRole::GenericFace, -1,
            negHalfTop, splitPtr->shape(), splitPtr->shapeHistory());

        const int tiltRpId = doc.addReferencePlane(QStringLiteral("TiltedInit"),
            Geometry::Plane(Geometry::Point3(0.0, 0.0, 30.0), Geometry::Vector3(0.0, 0.5, 0.8660254), Geometry::Vector3(1.0, 0.0, 0.0)));
        RectSketchHandles skChild = addRectSketch(doc, -5.0, -5.0, 10.0, 10.0, doc.referencePlane(tiltRpId)->plane);
        assert(doc.attachSketchToReferencePlane(skChild.sketch->id(), tiltRpId, false));

        // Reattach Sketch from inclined ReferencePlane onto negative-X half of SplitBody!
        QString reattachErr;
        assert(Model::PartHistoryOps::reattachSketchToSolidFace(
            doc, skChild.sketch->id(), splitPtr->id(), negHalfTopRef, false, &reattachErr));
        assert(skChild.sketch->plane().origin().x() < -10.0);
        assert(std::abs(skChild.sketch->plane().origin().z() - 12.0) <= 1e-5);

        // Stretch base block 3x (-150..150) and change height 12 -> 24 mm: MUST stay on negative-X half without Ambiguous!
        resizeRectSketch(skBase, -150.0, -20.0, 300.0, 40.0);
        extPtr->setDepth(24.0);
        doc.markDirty(skBase.sketch->id());
        doc.markDirty(extPtr->id());
        doc.recompute();
        assert(skChild.sketch->hostSupportState() == Model::TopoRefState::Valid);
        assert(skChild.sketch->plane().origin().x() < -50.0);
        assert(std::abs(skChild.sketch->plane().origin().z() - 24.0) <= 1e-5);
    }

    // 6E. PartDocument::removeReferencePlane MUST dirty hosted Sketch + child Extrude AND round-trip .tcproj cleanly!
    {
        Model::PartDocument doc;
        const int rpId = doc.addReferencePlane(QStringLiteral("TempDatum"),
            Geometry::Plane(Geometry::Point3(0.0, 0.0, 15.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
        RectSketchHandles sk = addRectSketch(doc, -10.0, -10.0, 20.0, 20.0, doc.referencePlane(rpId)->plane);
        assert(doc.attachSketchToReferencePlane(sk.sketch->id(), rpId, false));
        const int skId = sk.sketch->id();

        auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        ext->setSketch(sk.sketch);
        ext->setDepth(8.0);
        Model::ExtrudeFeature* extPtr = ext.get();
        const int extId = ext->id();
        doc.addFeature(std::move(ext));
        doc.recompute();
        assert(extPtr->isValid());

        assert(doc.removeReferencePlane(rpId));
        doc.recompute();
        assert(sk.sketch->hostSupportState() == Model::TopoRefState::StaleMissingRef);
        assert(!extPtr->isValid());

        // Saving & reloading a document with a removed custom ReferencePlane MUST NOT brick .tcproj reload!
        QTemporaryDir tmpDir;
        assert(tmpDir.isValid());
        const QString rpPath = tmpDir.filePath(QStringLiteral("orphan_refplane_sketch.tcproj"));
        QString rpErr;
        assert(Model::ProjectSerializerV2::saveToFile(doc, {}, rpPath, &rpErr));

        Model::PartDocument reloaded;
        Model::ProjectMetadataV2 reloadedMeta;
        assert(Model::ProjectSerializerV2::loadFromFile(reloaded, reloadedMeta, rpPath, &rpErr));
        assert(reloaded.sketch(skId) != nullptr);
        assert(reloaded.sketch(skId)->hostSupport().kind == Model::SketchHostKind::ReferencePlane);
        assert(reloaded.sketch(skId)->hostSupport().referencePlaneId == rpId);
        assert(reloaded.sketch(skId)->hostSupportState() == Model::TopoRefState::StaleMissingRef);
        assert(reloaded.feature(extId) != nullptr && !reloaded.feature(extId)->isValid());

        // Negative boundary checks: invalid referencePlaneId (0 or -4) MUST still be rejected!
        for (int badRpId : {0, -4}) {
            QJsonObject badJson = Model::ProjectSerializerV2::serializeToJson(doc, {});
            QJsonArray skArr = badJson.value(QStringLiteral("sketches")).toArray();
            assert(!skArr.isEmpty());
            QJsonObject s0 = skArr[0].toObject();
            QJsonObject ho = s0.value(QStringLiteral("hostSupport")).toObject();
            ho[QStringLiteral("referencePlaneId")] = badRpId;
            s0[QStringLiteral("hostSupport")] = ho;
            skArr[0] = s0;
            badJson[QStringLiteral("sketches")] = skArr;
            Model::PartDocument rejDoc;
            Model::ProjectMetadataV2 rejMeta;
            QString rejErr;
            assert(!Model::ProjectSerializerV2::deserializeFromJson(badJson, rejDoc, rejMeta, QString(), &rejErr));
        }
    }

    // 6F. Deleting host feature leaving an orphaned Sketch MUST NOT brick .tcproj save/load!
    {
        Model::PartDocument doc;
        addRectSketch(doc, 0.0, 0.0, 40.0, 40.0);
        auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        ext->setSketch(doc.sketches().front());
        ext->setDepth(10.0);
        Model::ExtrudeFeature* extPtr = ext.get();
        const int extId = ext->id();
        doc.addFeature(std::move(ext));
        doc.recompute();

        const TopoDS_Face topF = findPlanarFaceByNormalAndPoint(extPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(20.0, 20.0, 10.0));
        const Model::TopoRef topRef = Model::TopoRefResolver::captureFaceRef(
            1, extId, Model::TopoRole::TopCap, -1, topF, extPtr->shape(), extPtr->shapeHistory());

        Model::Sketch* orphanSk = doc.addSketch(Geometry::Plane(
            Geometry::Point3(20.0, 20.0, 10.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
        orphanSk->addCircle(0.0, 0.0, 5.0);
        assert(orphanSk->recompute());
        assert(doc.attachSketchToSolidFace(orphanSk->id(), extId, topRef, false));
        const int orphanSkId = orphanSk->id();

        // Delete Extrude_1 while orphanSk remains in document!
        assert(doc.removeFeature(extId));
        assert(orphanSk->hostSupportState() == Model::TopoRefState::StaleMissingRef);

        QTemporaryDir tmpDir;
        assert(tmpDir.isValid());
        const QString path = tmpDir.filePath(QStringLiteral("orphan_sketch.tcproj"));
        QString ioErr;
        assert(Model::ProjectSerializerV2::saveToFile(doc, {}, path, &ioErr));

        Model::PartDocument reloaded;
        Model::ProjectMetadataV2 reloadedMeta;
        assert(Model::ProjectSerializerV2::loadFromFile(reloaded, reloadedMeta, path, &ioErr));
        assert(reloaded.sketch(orphanSkId) != nullptr);
        assert(reloaded.sketch(orphanSkId)->hostSupportState() == Model::TopoRefState::StaleMissingRef);
    }

    // 6G. ShellInnerWall deletion safety + RibFeature provenance preservation + Rollback across nested hosted Sketches
    {
        Model::PartDocument doc;
        RectSketchHandles skBox = addRectSketch(doc, 0.0, 0.0, 60.0, 40.0);
        auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        ext->setSketch(skBox.sketch);
        ext->setDepth(20.0);
        Model::ExtrudeFeature* extPtr = ext.get();
        doc.addFeature(std::move(ext));
        doc.recompute();

        const TopoDS_Face openTop = findPlanarFaceByNormalAndPoint(extPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(30.0, 20.0, 20.0));
        const Model::TopoRef openTopRef = Model::TopoRefResolver::captureFaceRef(
            1, extPtr->id(), Model::TopoRole::TopCap, -1, openTop, extPtr->shape(), extPtr->shapeHistory());

        auto sh = std::make_unique<Model::ShellFeature>(doc.nextObjectId());
        sh->setTargetBody(extPtr);
        sh->setWallThicknessMm(3.0);
        sh->setOpenFaceRefs({openTopRef});
        Model::ShellFeature* shPtr = sh.get();
        doc.addFeature(std::move(sh));
        doc.recompute();
        assert(shPtr->isValid());

        // Capture +X side inner wall (at X = 57, inward normal = (-1, 0, 0))
        const TopoDS_Face eastInnerWall = findPlanarFaceByNormalAndPoint(
            shPtr->shape(), gp_Dir(-1.0, 0.0, 0.0), gp_Pnt(57.0, 20.0, 11.5), 2.5);
        assert(!eastInnerWall.IsNull());
        const Model::TopoRef eastInnerRef = Model::TopoRefResolver::captureFaceRef(
            1, shPtr->id(), Model::TopoRole::ShellInnerWall, -1,
            eastInnerWall, shPtr->shape(), shPtr->shapeHistory());

        // Add an internal Rib across the shelled box at Z = 15 from Y = 3 to Y = 37 (X = 25)
        Model::Sketch* ribSk = doc.addSketch(Geometry::Plane(
            Geometry::Point3(0.0, 0.0, 15.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
        ribSk->addLine(ribSk->addPoint(25.0, 1.0), ribSk->addPoint(25.0, 39.0));
        assert(ribSk->recompute());
        auto rib = std::make_unique<Model::RibFeature>(doc.nextObjectId());
        rib->setTargetBody(shPtr);
        rib->setSketch(ribSk);
        rib->setThicknessMm(3.0);
        rib->setExtrudeDir(Model::RibExtrudeDir::NormalToSketch);
        Model::RibFeature* ribPtr = rib.get();
        doc.addFeature(std::move(rib));
        doc.recompute();
        assert(ribPtr->isValid() && ribPtr->shapeHistory() != nullptr);
        assert(ribPtr->shapeHistory()->hasCreatorProvenance(extPtr->id()));
        assert(Model::TopoRefResolver::resolveFace(
            eastInnerRef, ribPtr->shape(), ribPtr->id(), ribPtr->shapeHistory()).isValid());

        // Cut away the entire +X end (X in [50..65]) -> eastInnerRef MUST report StaleMissingRef (not snap to rib or other inner walls)!
        RectSketchHandles skCut = addRectSketch(doc, 50.0, -5.0, 15.0, 50.0);
        auto cut = std::make_unique<Model::CutExtrudeFeature>(doc.nextObjectId());
        cut->setTargetBody(ribPtr);
        cut->setSketch(skCut.sketch);
        cut->setThroughAll(true);
        cut->setFlipDirection(false);
        Model::CutExtrudeFeature* cutPtr = cut.get();
        doc.addFeature(std::move(cut));
        doc.recompute();
        assert(cutPtr->isValid());
        assert(Model::TopoRefResolver::resolveFace(
            eastInnerRef, cutPtr->shape(), cutPtr->id(), cutPtr->shapeHistory()).state ==
               Model::TopoRefState::StaleMissingRef);

        // Rollback before Shell (ordinal 1) and roll back to end (-1) -> full chain stays valid!
        doc.setRollbackIndex(1);
        assert(std::abs(solidVolume(doc.shape()) - (60.0 * 40.0 * 20.0)) <= 1e-3);
        doc.setRollbackIndex(-1);
        assert(cutPtr->isValid());
    }

    // 6H. LoftFeature::recompute MUST recompute dirty section sketches & check hostSupportState() BEFORE coplanarity!
    {
        Model::PartDocument doc;
        RectSketchHandles sk0 = addRectSketch(doc, -15.0, -15.0, 30.0, 30.0, Geometry::Plane::XY());

        // Start sk1 on a ReferencePlane initially at Z = 0 (coplanar with sk0), then move ReferencePlane to Z = 40!
        // Before LoftFeature::recompute runs, sk1->isDirty() is true and sk1->plane() is still stale at Z = 0!
        const int rpId = doc.addReferencePlane(QStringLiteral("LoftSecDatum"), Geometry::Plane::XY());
        RectSketchHandles sk1 = addRectSketch(doc, -10.0, -10.0, 20.0, 20.0, doc.referencePlane(rpId)->plane);
        assert(doc.attachSketchToReferencePlane(sk1.sketch->id(), rpId, false));
        assert(sk1.sketch->recompute());

        doc.addReferencePlaneWithId(rpId, QStringLiteral("LoftSecDatum"),
            Geometry::Plane(Geometry::Point3(0.0, 0.0, 40.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)), true);
        assert(sk1.sketch->isDirty());

        auto loft = std::make_unique<Model::LoftFeature>(doc.nextObjectId());
        loft->setSectionSketches({sk0.sketch, sk1.sketch});
        loft->setRuled(true);
        // Direct LoftFeature::recompute() (as used in live preview before PartDocument::recompute) MUST succeed!
        assert(loft->recompute());
        assert(loft->isValid());
        // Truncated square pyramid h=40, A0=900, A1=400 -> V = (40/3)*(900 + sqrt(360000) + 400) = (40/3)*1900
        assert(std::abs(solidVolume(loft->shape()) - ((40.0 / 3.0) * 1900.0)) <= 1e-2);

        // Move ReferencePlane to Z = 0 (coplanar!) while sk1->plane() is still stale at Z = 40 -> MUST detect coplanarity!
        doc.addReferencePlaneWithId(rpId, QStringLiteral("LoftSecDatum"), Geometry::Plane::XY(), true);
        assert(sk1.sketch->isDirty());
        assert(!loft->recompute());
        assert(loft->errorMessage().contains(QStringLiteral("distinct planes")));

        // Delete ReferencePlane while sk1->plane() is coplanar at Z = 0 -> MUST report WARN_MISSING_TOPOREF, NOT coplanar!
        assert(doc.removeReferencePlane(rpId));
        assert(sk1.sketch->isDirty());
        assert(!loft->recompute());
        assert(loft->errorMessage().contains(QStringLiteral("WARN_MISSING_TOPOREF")));
    }

    // 6I. Instant3D buildSharpEdgeContext on closed circular edge (including [CylFace, TopFace, CylFace] seam list),
    //     cylinder vertical seam rejection, smooth fillet edge rejection, & multi-body SplitBody ownerShape!
    {
        // (a) Standard cylinder & centered hole closed circular edges
        const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0)), 12.0, 30.0).Shape();
        const TopoDS_Edge cylTopRim = findCircleEdgeAt(cyl, 30.0, 12.0);
        assert(!cylTopRim.IsNull());

        AppShell::SelectedSolidEdgeContext cylCtx;
        assert(AppShell::Instant3DManipulatorOps::buildSharpEdgeContext(cyl, 1, 1, cylTopRim, cylCtx));
        assert(cylCtx.edgeRef.geomKind == Model::TopoGeomKind::Circle);
        assert(cylCtx.edgeRef.isClosedLoop);

        // Vertical seam edge on cylinder ([CylFace, CylFace]) MUST NOT be treated as a sharp edge!
        for (TopExp_Explorer exp(cyl, TopAbs_EDGE); exp.More(); exp.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(exp.Current());
            if (BRepAdaptor_Curve(e).GetType() == GeomAbs_Line) {
                AppShell::SelectedSolidEdgeContext seamCtx;
                assert(!AppShell::Instant3DManipulatorOps::buildSharpEdgeContext(cyl, 1, 1, e, seamCtx));
            }
        }

        // Explicit [CylFace, TopFace, CylFace] ancestor ordering (where adjFaces.First().IsSame(adjFaces.Last()) is true!)
        TopoDS_Face cylLateralFace, cylTopFace;
        for (TopExp_Explorer exp(cyl, TopAbs_FACE); exp.More(); exp.Next()) {
            const TopoDS_Face f = TopoDS::Face(exp.Current());
            if (BRepAdaptor_Surface(f).GetType() == GeomAbs_Cylinder) cylLateralFace = f;
            else if (BRepAdaptor_Surface(f).GetType() == GeomAbs_Plane &&
                     std::abs(BRepAdaptor_Surface(f).Plane().Location().Z() - 30.0) < 1e-3) cylTopFace = f;
        }
        assert(!cylLateralFace.IsNull() && !cylTopFace.IsNull());
        TopoDS_Compound sandwichedComp;
        BRep_Builder compBuilder;
        compBuilder.MakeCompound(sandwichedComp);
        compBuilder.Add(sandwichedComp, cylLateralFace);
        compBuilder.Add(sandwichedComp, cylTopFace);
        compBuilder.Add(sandwichedComp, cylLateralFace);

        AppShell::SelectedSolidEdgeContext sandwichedCtx;
        assert(AppShell::Instant3DManipulatorOps::buildSharpEdgeContext(
            sandwichedComp, 1, 1, cylTopRim, sandwichedCtx));
        assert(sandwichedCtx.edgeRef.geomKind == Model::TopoGeomKind::Circle);

        // Centered hole in symmetric plate: setbackDir2World on TopFace MUST point into plate material (radially outward from hole), not into hole air!
        const TopoDS_Shape symPlate = BRepPrimAPI_MakeBox(gp_Pnt(-40.0, -30.0, 0.0), 80.0, 60.0, 12.0).Shape();
        const TopoDS_Shape symHoled = BRepAlgoAPI_Cut(
            symPlate, BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0.0, 0.0, -2.0), gp_Dir(0.0, 0.0, 1.0)), 8.0, 20.0).Shape()).Shape();
        const TopoDS_Edge symHoleRim = findCircleEdgeAt(symHoled, 12.0, 8.0);
        assert(!symHoleRim.IsNull());
        AppShell::SelectedSolidEdgeContext holeRimCtx;
        assert(AppShell::Instant3DManipulatorOps::buildSharpEdgeContext(symHoled, 1, 1, symHoleRim, holeRimCtx));
        const Eigen::Vector2d radialFromHole(holeRimCtx.midpointWorld.x(), holeRimCtx.midpointWorld.y());
        assert(radialFromHole.norm() > 7.9);
        // One setback points down the hole (-Z), the other points radially outward into the top plate (> 0 dot with radialFromHole)
        const double radialDot = std::max(
            Eigen::Vector2d(holeRimCtx.setbackDir1World.x(), holeRimCtx.setbackDir1World.y()).dot(radialFromHole.normalized()),
            Eigen::Vector2d(holeRimCtx.setbackDir2World.x(), holeRimCtx.setbackDir2World.y()).dot(radialFromHole.normalized()));
        assert(radialDot > 0.95);

        // Multi-body SplitBodyFeature sharp edge capture using feat->shape() + feat->shapeHistory() + Instant3D Fillet commit & 3x stretch!
        Model::PartDocument splitDoc;
        RectSketchHandles skBase = addRectSketch(splitDoc, -50.0, -20.0, 100.0, 40.0);
        auto ext = std::make_unique<Model::ExtrudeFeature>(splitDoc.nextObjectId());
        ext->setSketch(skBase.sketch);
        ext->setDepth(12.0);
        Model::ExtrudeFeature* extPtr = ext.get();
        splitDoc.addFeature(std::move(ext));

        auto split = std::make_unique<Model::SplitBodyFeature>(splitDoc.nextObjectId());
        split->setTargetBody(extPtr);
        split->setSplitPlane(Geometry::Plane::YZ()); // Split at X=0 with 2mm gap -> X in [1..50] and X in [-50..-1]
        split->setClampGapMm(2.0);
        Model::SplitBodyFeature* splitPtr = split.get();
        splitDoc.addFeature(std::move(split));
        splitDoc.recompute();
        assert(splitDoc.bodyRegistry().activeCount() == 2);

        // Pick the split cap top edge at X = -1, Y = 0, Z = 12 on the negative-X half body
        const TopoDS_Edge splitTopEdge = findLinearEdgeNear(splitPtr->resultBodies()[1], gp_Pnt(-1.0, 0.0, 12.0));
        assert(!splitTopEdge.IsNull());

        AppShell::SelectedSolidEdgeContext multiBodyEdgeCtx;
        assert(AppShell::Instant3DManipulatorOps::buildSharpEdgeContext(
            splitPtr->shape(), splitPtr->id(), 2, splitTopEdge, multiBodyEdgeCtx, splitPtr->shapeHistory()));
        assert(multiBodyEdgeCtx.edgeRef.hasBboxNormalized);
        // In full multi-body splitPtr->shape() [-50..+50], X = -1 has normalized X = 0.49 (NOT 1.0 from single-half [-50..-1]!)
        assert(std::abs(multiBodyEdgeCtx.edgeRef.bboxNormalizedCentroid[0] - 0.49) < 0.02);

        QUndoStack undo;
        const auto handles = AppShell::Instant3DManipulatorOps::resolveIdleHandles(
            &splitDoc, splitPtr->id(), -1, std::nullopt, multiBodyEdgeCtx);
        assert(handles.hasPrimary());
        const int filId = AppShell::Instant3DManipulatorOps::commitDragWithUndo(&splitDoc, &undo, handles.primary, 2.0);
        assert(filId > 0);
        auto* filFeat = dynamic_cast<Model::FilletFeature*>(splitDoc.feature(filId));
        assert(filFeat != nullptr && filFeat->isValid() && filFeat->unresolvedEdgeRefCount() == 0);

        // Stretch base 3x (-150..+150) -> Fillet on SplitBody negative-X split edge stays 100% resolved!
        resizeRectSketch(skBase, -150.0, -20.0, 300.0, 40.0);
        splitDoc.markDirty(skBase.sketch->id());
        splitDoc.recompute();
        assert(filFeat->isValid() && filFeat->unresolvedEdgeRefCount() == 0);
    }

    // 6J. Round-3 Reviewer Regressions:
    //     (1) Pattern3D (fuseWithParent=false, count 3 -> 2) MUST emit StaleMissingRef for deleted copy's edge/face
    //         instead of jumping to Copy #1, AND preserve provenance on surviving copies across upstream edits + .tcproj;
    //     (2) Closely-spaced multi-point HoleWizard (15 mm pitch) MUST emit StaleMissingRef when Hole #2 is removed;
    //     (3) SplitBody + SweepFeature (profile & path hosted on split faces incl. SplitCap) survives 180 deg SplitPlane flip;
    //     (4) Restoring a removed ReferencePlane via addReferencePlaneWithId after .tcproj reload heals orphaned Sketch + Loft/Extrude;
    //     (5) ChamferFeature flipFaces on closed circular seam edge & WARN_AMBIGUOUS_TOPOREF diagnostic on Fillet/Chamfer;
    //     (6) Suppressed OffsetFaceFeature (faceIndex=-1 + valid faceRef) .tcproj reload & non-manifold 3-face edge rejection.
    {
        // (1) Pattern3D multi-body (count = 3 -> seed + Copy #0 at X=60 + Copy #1 at X=120)
        Model::PartDocument patDoc;
        RectSketchHandles skSeed = addRectSketch(patDoc, 0.0, 0.0, 40.0, 40.0);
        auto* seedHole = skSeed.sketch->addCircle(20.0, 20.0, 6.0);
        assert(seedHole != nullptr && skSeed.sketch->recompute());

        auto extSeed = std::make_unique<Model::ExtrudeFeature>(patDoc.nextObjectId());
        extSeed->setSketch(skSeed.sketch);
        extSeed->setDepth(12.0);
        Model::ExtrudeFeature* extSeedPtr = extSeed.get();
        patDoc.addFeature(std::move(extSeed));

        auto pat = std::make_unique<Model::Pattern3DFeature>(patDoc.nextObjectId());
        pat->setTargetBody(extSeedPtr);
        pat->setMode(Model::Pattern3DMode::Linear);
        pat->setLinearDirection(Geometry::Vector3(1.0, 0.0, 0.0));
        pat->setLinearSpacingMm(60.0);
        pat->setCount(3); // Generates Copy #0 at X=[60..100] and Copy #1 at X=[120..160] (3 total active bodies)
        pat->setFuseWithParent(false);
        Model::Pattern3DFeature* patPtr = pat.get();
        patDoc.addFeature(std::move(pat));
        patDoc.recompute();
        assert(patPtr->isValid());
        assert(patDoc.bodyRegistry().activeCount() == 3);

        // Pick closed circular hole rim on Copy #1 (3rd body, center at X=140, Y=20, Z=12) via Instant3D
        TopoDS_Edge copy1HoleRim;
        for (TopExp_Explorer exp(patPtr->resultBodies()[1], TopAbs_EDGE); exp.More(); exp.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(exp.Current());
            BRepAdaptor_Curve crv(e);
            if (crv.GetType() == GeomAbs_Circle && std::abs(crv.Circle().Location().Z() - 12.0) < 1e-2) {
                copy1HoleRim = e;
                break;
            }
        }
        assert(!copy1HoleRim.IsNull());

        AppShell::SelectedSolidEdgeContext patEdgeCtx;
        patEdgeCtx.mode = AppShell::EdgeInstantMode::ChamferSym;
        assert(AppShell::Instant3DManipulatorOps::buildSharpEdgeContext(
            patPtr->shape(), patPtr->id(), 3, copy1HoleRim, patEdgeCtx, patPtr->shapeHistory()));

        // Also attach a Sketch onto Copy #1's top face (around X=140, Y=20, Z=12)
        const TopoDS_Face copy1TopFace = findPlanarFaceByNormalAndPoint(
            patPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(140.0, 20.0, 12.0), 5.0);
        assert(!copy1TopFace.IsNull());
        const Model::TopoRef copy1TopRef = Model::TopoRefResolver::captureFaceRef(
            3, patPtr->id(), Model::TopoRole::GenericFace, -1,
            copy1TopFace, patPtr->shape(), patPtr->shapeHistory());

        Model::Sketch* skOnCopy1 = patDoc.addSketch(Geometry::Plane(
            Geometry::Point3(140.0, 20.0, 12.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
        skOnCopy1->addCircle(0.0, 0.0, 2.5);
        assert(skOnCopy1->recompute());
        assert(patDoc.attachSketchToSolidFace(skOnCopy1->id(), patPtr->id(), copy1TopRef, false));

        QUndoStack patUndo;
        const auto patHandles = AppShell::Instant3DManipulatorOps::resolveIdleHandles(
            &patDoc, patPtr->id(), -1, std::nullopt, patEdgeCtx);
        assert(patHandles.hasPrimary());
        const int chId = AppShell::Instant3DManipulatorOps::commitDragWithUndo(&patDoc, &patUndo, patHandles.primary, 1.2);
        assert(chId > 0);
        auto* chOnCopy1 = dynamic_cast<Model::ChamferFeature*>(patDoc.feature(chId));
        assert(chOnCopy1 != nullptr && chOnCopy1->isValid() && chOnCopy1->unresolvedEdgeRefCount() == 0);

        // Decrease Pattern3D count 3 -> 2 (deleting Copy #1, leaving Seed + Copy #0):
        // BOTH ChamferFeature AND hosted Sketch MUST enter StaleMissingRef, NEVER jumping onto Copy #0!
        patPtr->setCount(2);
        patDoc.markDirty(patPtr->id());
        patDoc.recompute();
        assert(Model::SolidEdgeSelector::resolveEdge(
            patEdgeCtx.edgeRef, patPtr->shape(), patPtr->shapeHistory()).state ==
               Model::TopoRefState::StaleMissingRef);
        assert(!chOnCopy1->isValid() && chOnCopy1->unresolvedEdgeRefCount() == 1);
        assert(skOnCopy1->hostSupportState() == Model::TopoRefState::StaleMissingRef);

        // Restore count = 3, stretch spacing 3x (60 -> 180 mm), AND add a second hole to skSeed (changing face count!):
        // Copy #1's chamfer and hosted sketch MUST heal back to Valid at X = 380!
        auto* extraSeedHole = skSeed.sketch->addCircle(10.0, 10.0, 3.0);
        assert(extraSeedHole != nullptr);
        patPtr->setCount(3);
        patPtr->setLinearSpacingMm(180.0);
        patDoc.markDirty(skSeed.sketch->id());
        patDoc.markDirty(patPtr->id());
        patDoc.recompute();
        assert(chOnCopy1->isValid() && chOnCopy1->unresolvedEdgeRefCount() == 0);
        assert(skOnCopy1->hostSupportState() == Model::TopoRefState::Valid);
        assert(std::abs(skOnCopy1->plane().origin().x() - 380.0) < 2.0);

        // Round-trip .tcproj to verify SemanticFaceKey::instanceIndex serialization!
        QJsonObject patJson = Model::ProjectSerializerV2::serializeToJson(patDoc, {});
        Model::PartDocument patReloaded;
        Model::ProjectMetadataV2 patMeta;
        QString patErr;
        assert(Model::ProjectSerializerV2::deserializeFromJson(patJson, patReloaded, patMeta, QString(), &patErr));
        auto* relPat = dynamic_cast<Model::Pattern3DFeature*>(patReloaded.feature(patPtr->id()));
        auto* relCh = dynamic_cast<Model::ChamferFeature*>(patReloaded.feature(chId));
        assert(relPat && relCh && relCh->isValid());
        relPat->setCount(2);
        patReloaded.markDirty(relPat->id());
        patReloaded.recompute();
        assert(!relCh->isValid() && relCh->unresolvedEdgeRefCount() == 1);

        // (2) Closely-spaced multi-point HoleWizard (15 mm pitch on 100 mm plate): removing Hole #2 MUST report StaleMissingRef!
        Model::PartDocument hwDoc;
        addRectSketch(hwDoc, 0.0, 0.0, 100.0, 60.0);
        auto hwExt = std::make_unique<Model::ExtrudeFeature>(hwDoc.nextObjectId());
        hwExt->setSketch(hwDoc.sketches().front());
        hwExt->setDepth(12.0);
        Model::ExtrudeFeature* hwExtPtr = hwExt.get();
        hwDoc.addFeature(std::move(hwExt));

        auto hwClose = std::make_unique<Model::HoleWizardFeature>(hwDoc.nextObjectId());
        hwClose->setTargetBody(hwExtPtr);
        hwClose->setBoltSize(QStringLiteral("M10"));
        hwClose->setThroughAll(true);
        hwClose->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
        hwClose->setEntryPoints({Eigen::Vector3d(40.0, 30.0, 12.0), Eigen::Vector3d(55.0, 30.0, 12.0)});
        Model::HoleWizardFeature* hwClosePtr = hwClose.get();
        hwDoc.addFeature(std::move(hwClose));
        hwDoc.recompute();
        assert(hwClosePtr->isValid());

        TopoDS_Edge closeHole2Rim;
        for (TopExp_Explorer exp(hwClosePtr->shape(), TopAbs_EDGE); exp.More(); exp.Next()) {
            const TopoDS_Edge e = TopoDS::Edge(exp.Current());
            BRepAdaptor_Curve crv(e);
            if (crv.GetType() == GeomAbs_Circle &&
                std::abs(crv.Circle().Location().X() - 55.0) < 1e-2 &&
                std::abs(crv.Circle().Location().Z() - 12.0) < 1e-2) {
                closeHole2Rim = e;
                break;
            }
        }
        assert(!closeHole2Rim.IsNull());
        const Model::TopoRef closeHole2Ref = Model::SolidEdgeSelector::captureEdgeRef(
            1, hwClosePtr->id(), closeHole2Rim, hwClosePtr->shape(), hwClosePtr->shapeHistory());

        auto filClose = std::make_unique<Model::FilletFeature>(hwDoc.nextObjectId());
        filClose->setBaseFeature(hwClosePtr);
        filClose->setRadius(1.0);
        filClose->setEdgeRefs({closeHole2Ref});
        filClose->setTangentPropagation(false);
        Model::FilletFeature* filClosePtr = filClose.get();
        hwDoc.addFeature(std::move(filClose));
        hwDoc.recompute();
        assert(filClosePtr->isValid());

        hwClosePtr->setEntryPoint(Eigen::Vector3d(40.0, 30.0, 12.0));
        hwDoc.markDirty(hwClosePtr->id());
        hwDoc.recompute();
        assert(Model::SolidEdgeSelector::resolveEdge(
            closeHole2Ref, hwClosePtr->shape(), hwClosePtr->shapeHistory()).state ==
               Model::TopoRefState::StaleMissingRef);
        assert(!filClosePtr->isValid() && filClosePtr->unresolvedEdgeRefCount() == 1);

        // (3) SplitBody + SweepFeature (profileSketch on SplitCap X=-1, pathSketch on TopCap of +X half) + 180 deg SplitPlane flip!
        Model::PartDocument swDoc;
        RectSketchHandles swBaseSk = addRectSketch(swDoc, -40.0, -20.0, 80.0, 40.0);
        auto swBaseExt = std::make_unique<Model::ExtrudeFeature>(swDoc.nextObjectId());
        swBaseExt->setSketch(swBaseSk.sketch);
        swBaseExt->setDepth(20.0);
        Model::ExtrudeFeature* swBaseExtPtr = swBaseExt.get();
        swDoc.addFeature(std::move(swBaseExt));

        auto swSplit = std::make_unique<Model::SplitBodyFeature>(swDoc.nextObjectId());
        swSplit->setTargetBody(swBaseExtPtr);
        swSplit->setSplitPlane(Geometry::Plane(
            Geometry::Point3(0.0, 0.0, 0.0), Geometry::Vector3(1.0, 0.0, 0.0), Geometry::Vector3(0.0, 1.0, 0.0)));
        swSplit->setClampGapMm(2.0);
        Model::SplitBodyFeature* swSplitPtr = swSplit.get();
        swDoc.addFeature(std::move(swSplit));
        swDoc.recompute();
        assert(swSplitPtr->isValid());

        // Profile sketch hosted on negative-X half's SplitCap face (at X = -1, normal = +X)
        const TopoDS_Face negSplitCap = findPlanarFaceByNormalAndPoint(
            swSplitPtr->shape(), gp_Dir(1.0, 0.0, 0.0), gp_Pnt(-1.0, 0.0, 10.0), 2.0);
        assert(!negSplitCap.IsNull());
        const Model::TopoRef negSplitCapRef = Model::TopoRefResolver::captureFaceRef(
            2, swSplitPtr->id(), Model::TopoRole::SplitCap, -1,
            negSplitCap, swSplitPtr->shape(), swSplitPtr->shapeHistory());

        Model::Sketch* swProfSk = swDoc.addSketch(Geometry::Plane(
            Geometry::Point3(-1.0, 0.0, 20.0), Geometry::Vector3(1.0, 0.0, 0.0), Geometry::Vector3(0.0, 1.0, 0.0)));
        swProfSk->addCircle(0.0, 0.0, 2.5);
        assert(swProfSk->recompute());
        assert(swDoc.attachSketchToSolidFace(swProfSk->id(), swSplitPtr->id(), negSplitCapRef, false));

        // Path sketch hosted on positive-X half's TopCap face (at Z = 20, normal = +Z, X in [1..40])
        const TopoDS_Face posTopFace = findPlanarFaceByNormalAndPoint(
            swSplitPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(20.5, 0.0, 20.0), 2.0);
        assert(!posTopFace.IsNull());
        const Model::TopoRef posTopRef = Model::TopoRefResolver::captureFaceRef(
            1, swSplitPtr->id(), Model::TopoRole::TopCap, -1,
            posTopFace, swSplitPtr->shape(), swSplitPtr->shapeHistory());

        Model::Sketch* swPathSk = swDoc.addSketch(Geometry::Plane(
            Geometry::Point3(-1.0, 0.0, 20.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
        swPathSk->addLine(swPathSk->addPoint(0.0, 0.0), swPathSk->addPoint(25.0, 0.0));
        assert(swPathSk->recompute());
        assert(swDoc.attachSketchToSolidFace(swPathSk->id(), swSplitPtr->id(), posTopRef, false));

        auto sweep = std::make_unique<Model::SweepFeature>(swDoc.nextObjectId());
        sweep->setProfileSketch(swProfSk);
        sweep->setPathSketch(swPathSk);
        Model::SweepFeature* sweepPtr = sweep.get();
        swDoc.addFeature(std::move(sweep));
        swDoc.recompute();
        assert(sweepPtr->isValid());
        const double sweepVolBeforeFlip = solidVolume(sweepPtr->shape());
        assert(std::abs(sweepVolBeforeFlip - (kPi * 2.5 * 2.5 * 25.0)) <= 1e-2);

        // Flip SplitPlane normal 180 deg (+X -> -X): BOTH hosted sketches and SweepFeature MUST remain Valid!
        swSplitPtr->setSplitPlane(Geometry::Plane(
            Geometry::Point3(0.0, 0.0, 0.0), Geometry::Vector3(-1.0, 0.0, 0.0), Geometry::Vector3(0.0, 1.0, 0.0)));
        swDoc.markDirty(swSplitPtr->id());
        swDoc.recompute();
        assert(swProfSk->hostSupportState() == Model::TopoRefState::Valid);
        assert(swPathSk->hostSupportState() == Model::TopoRefState::Valid);
        assert(sweepPtr->isValid());
        assert(std::abs(solidVolume(sweepPtr->shape()) - sweepVolBeforeFlip) <= 1e-2);

        // (4) Restoring a deleted ReferencePlane via addReferencePlaneWithId after .tcproj reload heals Sketch + Loft/Extrude!
        Model::PartDocument healDoc;
        RectSketchHandles healSk0 = addRectSketch(healDoc, -12.0, -12.0, 24.0, 24.0, Geometry::Plane::XY());
        const Geometry::Plane healDatumPl(
            Geometry::Point3(0.0, 0.0, 30.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0));
        const int healRpId = healDoc.addReferencePlane(QStringLiteral("RestorableDatum"), healDatumPl);
        RectSketchHandles healSk1 = addRectSketch(healDoc, -8.0, -8.0, 16.0, 16.0, healDatumPl);
        assert(healDoc.attachSketchToReferencePlane(healSk1.sketch->id(), healRpId, false));
        const int healSk1Id = healSk1.sketch->id();

        auto healLoft = std::make_unique<Model::LoftFeature>(healDoc.nextObjectId());
        healLoft->setSectionSketches({healSk0.sketch, healSk1.sketch});
        healLoft->setRuled(true);
        const int healLoftId = healLoft->id();
        healDoc.addFeature(std::move(healLoft));
        healDoc.recompute();
        assert(healDoc.feature(healLoftId)->isValid());

        assert(healDoc.removeReferencePlane(healRpId));
        healDoc.recompute();
        assert(!healDoc.feature(healLoftId)->isValid());

        const QJsonObject orphanRpJson = Model::ProjectSerializerV2::serializeToJson(healDoc, {});
        Model::PartDocument healReloaded;
        Model::ProjectMetadataV2 healMeta;
        QString healErr;
        assert(Model::ProjectSerializerV2::deserializeFromJson(orphanRpJson, healReloaded, healMeta, QString(), &healErr));
        assert(healReloaded.sketch(healSk1Id)->hostSupportState() == Model::TopoRefState::StaleMissingRef);
        assert(!healReloaded.sketch(healSk1Id)->isDirty());
        assert(!healReloaded.feature(healLoftId)->isValid());

        // Restore the missing ReferencePlane with its original ID -> recompute() MUST heal Sketch + Loft!
        assert(healReloaded.addReferencePlaneWithId(healRpId, QStringLiteral("RestorableDatum"), healDatumPl, true) == healRpId);
        healReloaded.recompute();
        assert(healReloaded.sketch(healSk1Id)->hostSupportState() == Model::TopoRefState::Valid);
        assert(healReloaded.feature(healLoftId)->isValid());

        // (5) ChamferFeature flipFaces on closed circular edge adjacent to seam face + WARN_AMBIGUOUS_TOPOREF diagnostic!
        Model::PartDocument cylChDoc;
        Model::Sketch* cylSk = cylChDoc.addSketch(Geometry::Plane::XY());
        cylSk->addCircle(0.0, 0.0, 15.0);
        assert(cylSk->recompute());
        auto cylExt = std::make_unique<Model::ExtrudeFeature>(cylChDoc.nextObjectId());
        cylExt->setSketch(cylSk);
        cylExt->setDepth(30.0);
        Model::ExtrudeFeature* cylExtPtr = cylExt.get();
        cylChDoc.addFeature(std::move(cylExt));
        cylChDoc.recompute();

        const TopoDS_Edge cylTopEdge = findCircleEdgeAt(cylExtPtr->shape(), 30.0, 15.0);
        assert(!cylTopEdge.IsNull());
        const Model::TopoRef cylEdgeRef = Model::SolidEdgeSelector::captureEdgeRef(
            1, cylExtPtr->id(), cylTopEdge, cylExtPtr->shape(), cylExtPtr->shapeHistory());

        auto asymCh = std::make_unique<Model::ChamferFeature>(cylChDoc.nextObjectId());
        asymCh->setBaseFeature(cylExtPtr);
        asymCh->setDistance(1.0);
        asymCh->setDistance2(4.0);
        asymCh->setEdgeRefs({cylEdgeRef});
        asymCh->setTangentPropagation(false);
        asymCh->setFlipFaces(false);
        Model::ChamferFeature* asymChPtr = asymCh.get();
        cylChDoc.addFeature(std::move(asymCh));
        cylChDoc.recompute();
        assert(asymChPtr->isValid());
        const double volUnflipped = solidVolume(asymChPtr->shape());

        asymChPtr->setFlipFaces(true);
        cylChDoc.markDirty(asymChPtr->id());
        cylChDoc.recompute();
        assert(asymChPtr->isValid());
        const double volFlipped = solidVolume(asymChPtr->shape());
        // Pappus theorem exact delta between (d_axial=1, d_radial=4) and (d_axial=4, d_radial=1) on R=15 cylinder:
        // |dV| = pi * d1 * d2 * |d2 - d1| / 3 = 4 * pi ~= 12.56637 mm^3 (was 0.0 before seam-adjacent flipFaces fix).
        constexpr double kExpectedPappusDelta = 4.0 * 3.14159265358979323846;
        assert(std::abs(std::abs(volUnflipped - volFlipped) - kExpectedPappusDelta) <= 0.05);

        // Ambiguous edge ref diagnostic check on FilletFeature
        Model::PartDocument ambigEdgeDoc;
        RectSketchHandles symRect = addRectSketch(ambigEdgeDoc, -20.0, -10.0, 40.0, 20.0);
        auto symExt = std::make_unique<Model::ExtrudeFeature>(ambigEdgeDoc.nextObjectId());
        symExt->setSketch(symRect.sketch);
        symExt->setDepth(10.0);
        Model::ExtrudeFeature* symExtPtr = symExt.get();
        ambigEdgeDoc.addFeature(std::move(symExt));

        Model::TopoRef ambigEdgeRef;
        ambigEdgeRef.creatorFeatureId = symExtPtr->id();
        ambigEdgeRef.role = Model::TopoRole::GenericEdge;
        ambigEdgeRef.geomKind = Model::TopoGeomKind::Line;
        ambigEdgeRef.centroid = {0.0, 0.0, 10.0}; // Equidistant to Y=+10 and Y=-10 top X-parallel edges!
        ambigEdgeRef.normal = {1.0, 0.0, 0.0};
        ambigEdgeRef.areaOrLength = 40.0;

        auto ambigFil = std::make_unique<Model::FilletFeature>(ambigEdgeDoc.nextObjectId());
        ambigFil->setBaseFeature(symExtPtr);
        ambigFil->setRadius(2.0);
        ambigFil->setEdgeRefs({ambigEdgeRef});
        Model::FilletFeature* ambigFilPtr = ambigFil.get();
        ambigEdgeDoc.addFeature(std::move(ambigFil));
        ambigEdgeDoc.recompute();
        assert(!ambigFilPtr->isValid());
        assert(ambigFilPtr->errorMessage().contains(QStringLiteral("WARN_AMBIGUOUS_TOPOREF")));
        const auto diags = Model::PartHistoryOps::collectWhatIsWrongDiagnostics(ambigEdgeDoc);
        assert(!diags.empty() && diags.front().code == QStringLiteral("WARN_AMBIGUOUS_TOPOREF"));

        // (6a) Suppressed OffsetFaceFeature with faceIndex = -1 and valid faceRef MUST round-trip .tcproj cleanly!
        Model::PartDocument supOffDoc;
        RectSketchHandles supSk = addRectSketch(supOffDoc, 0.0, 0.0, 30.0, 30.0);
        auto supExt = std::make_unique<Model::ExtrudeFeature>(supOffDoc.nextObjectId());
        supExt->setSketch(supSk.sketch);
        supExt->setDepth(10.0);
        Model::ExtrudeFeature* supExtPtr = supExt.get();
        supOffDoc.addFeature(std::move(supExt));
        supOffDoc.recompute();

        const TopoDS_Face supTop = findPlanarFaceByNormalAndPoint(
            supExtPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(15.0, 15.0, 10.0));
        const Model::TopoRef supTopRef = Model::TopoRefResolver::captureFaceRef(
            1, supExtPtr->id(), Model::TopoRole::TopCap, -1, supTop, supExtPtr->shape(), supExtPtr->shapeHistory());

        auto supOff = std::make_unique<Model::OffsetFaceFeature>(supOffDoc.nextObjectId());
        supOff->setTargetBody(supExtPtr);
        supOff->setFaceIndex(-1);
        supOff->setFaceRef(supTopRef);
        supOff->setOffsetMm(5.0);
        supOff->setSuppressed(true);
        const int supOffId = supOff->id();
        supOffDoc.addFeature(std::move(supOff));
        supOffDoc.recompute();

        const QJsonObject supOffJson = Model::ProjectSerializerV2::serializeToJson(supOffDoc, {});
        Model::PartDocument supOffLoaded;
        Model::ProjectMetadataV2 supOffMeta;
        QString supOffErr;
        assert(Model::ProjectSerializerV2::deserializeFromJson(supOffJson, supOffLoaded, supOffMeta, QString(), &supOffErr));
        auto* relSupOff = dynamic_cast<Model::OffsetFaceFeature*>(supOffLoaded.feature(supOffId));
        assert(relSupOff != nullptr && relSupOff->isSuppressed() && relSupOff->hasFaceRef());
        relSupOff->setSuppressed(false);
        supOffLoaded.markDirty(supOffId);
        supOffLoaded.recompute();
        assert(relSupOff->isValid() && std::abs(solidVolume(supOffLoaded.shape()) - (30.0 * 30.0 * 15.0)) <= 1e-3);

        // (6b) Non-manifold 3-distinct-face edge MUST be rejected by Instant3DManipulatorOps::buildSharpEdgeContext!
        const TopoDS_Shape nmBox1 = BRepPrimAPI_MakeBox(gp_Pnt(0.0, 0.0, 0.0), 10.0, 10.0, 10.0).Shape();
        const TopoDS_Edge sharedEdge = findLinearEdgeNear(nmBox1, gp_Pnt(10.0, 5.0, 10.0));
        assert(!sharedEdge.IsNull());
        TopoDS_Vertex sv0, sv1;
        TopExp::Vertices(sharedEdge, sv0, sv1);
        const TopoDS_Vertex thirdV = BRepBuilderAPI_MakeVertex(gp_Pnt(15.0, 5.0, 15.0)).Vertex();
        BRepBuilderAPI_MakeWire finWire;
        finWire.Add(sharedEdge);
        finWire.Add(BRepBuilderAPI_MakeEdge(sv1, thirdV).Edge());
        finWire.Add(BRepBuilderAPI_MakeEdge(thirdV, sv0).Edge());
        const TopoDS_Face thirdFace = BRepBuilderAPI_MakeFace(finWire.Wire()).Face();
        TopoDS_Compound nonManifoldComp;
        BRep_Builder nmBuilder;
        nmBuilder.MakeCompound(nonManifoldComp);
        nmBuilder.Add(nonManifoldComp, nmBox1);
        nmBuilder.Add(nonManifoldComp, thirdFace);
        AppShell::SelectedSolidEdgeContext nmCtx;
        assert(!AppShell::Instant3DManipulatorOps::buildSharpEdgeContext(nonManifoldComp, 1, 1, sharedEdge, nmCtx));

        // (6c) Cross-normal reattach Undo sequence (sk->setPlane(oldPl) before reattachSketchToSolidFace)
        // MUST preserve off-center 2D origin (12, -8) instead of wiping it to (0, 0)!
        Model::PartDocument offReattachDoc;
        RectSketchHandles offBaseSk = addRectSketch(offReattachDoc, 0.0, 0.0, 30.0, 30.0);
        auto offBaseExt = std::make_unique<Model::ExtrudeFeature>(offReattachDoc.nextObjectId());
        offBaseExt->setSketch(offBaseSk.sketch);
        offBaseExt->setDepth(10.0);
        Model::ExtrudeFeature* offBaseExtPtr = offBaseExt.get();
        offReattachDoc.addFeature(std::move(offBaseExt));
        offReattachDoc.recompute();

        const TopoDS_Face offTopF = findPlanarFaceByNormalAndPoint(
            offBaseExtPtr->shape(), gp_Dir(0.0, 0.0, 1.0), gp_Pnt(15.0, 15.0, 10.0));
        const TopoDS_Face offSideF = findPlanarFaceByNormalAndPoint(
            offBaseExtPtr->shape(), gp_Dir(1.0, 0.0, 0.0), gp_Pnt(30.0, 15.0, 5.0));
        const Model::TopoRef offTopRef = Model::TopoRefResolver::captureFaceRef(
            1, offBaseExtPtr->id(), Model::TopoRole::TopCap, -1, offTopF, offBaseExtPtr->shape(), offBaseExtPtr->shapeHistory());
        const Model::TopoRef offSideRef = Model::TopoRefResolver::captureFaceRef(
            1, offBaseExtPtr->id(), Model::TopoRole::SideWall, -1, offSideF, offBaseExtPtr->shape(), offBaseExtPtr->shapeHistory());

        const Geometry::Plane offInitPl({27.0, 7.0, 10.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
        Model::Sketch* offChildSk = offReattachDoc.addSketch(offInitPl);
        assert(Model::PartHistoryOps::reattachSketchToSolidFace(offReattachDoc, offChildSk->id(), offBaseExtPtr->id(), offTopRef, false));
        assert((offChildSk->plane().origin() - Geometry::Point3(27.0, 7.0, 10.0)).length() <= 1e-6);
        const Geometry::Plane savedOldPl = offChildSk->plane();
        const Model::SketchHostSupport savedOldSup = offChildSk->hostSupport();

        // Forward reattach to orthogonal +X side face -> centers on side face
        assert(Model::PartHistoryOps::reattachSketchToSolidFace(offReattachDoc, offChildSk->id(), offBaseExtPtr->id(), offSideRef, false));
        assert((offChildSk->plane().origin() - Geometry::Point3(30.0, 15.0, 5.0)).length() <= 1e-6);

        // Undo sequence matching ParametricHistoryController::openEditSketchPlaneDialog applyOld:
        offChildSk->setPlane(savedOldPl);
        assert(Model::PartHistoryOps::reattachSketchToSolidFace(
            offReattachDoc, offChildSk->id(), savedOldSup.hostFeatureId, savedOldSup.faceRef, savedOldSup.flipNormal));
        assert((offChildSk->plane().origin() - Geometry::Point3(27.0, 7.0, 10.0)).length() <= 1e-6);
        assert(std::hypot(offChildSk->hostSupport().originOffsetLocal2D[0] - 12.0,
                          offChildSk->hostSupport().originOffsetLocal2D[1] - (-8.0)) <= 1e-6);
    }
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    testSuite1CircleSeamConvexityAndLargeScale();
    testSuite2OffsetFaceAndShellTopoRefMigration();
    testSuite3ParametricHostFaceSketchAndRoundTrip();
    testSuite4StaleMissingRefAndAmbiguousSafety();
    testSuite5AdversarialEdgeCases();
    testSuite6ReviewerBreakageRegressions();
    std::cout << "ALL STAGE 2A TESTS PASSED!" << std::endl;
    return 0;
}
