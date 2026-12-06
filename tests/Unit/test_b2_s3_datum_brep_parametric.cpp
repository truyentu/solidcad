// tests/Unit/test_b2_s3_datum_brep_parametric.cpp
// Stage B-2 Slice B2-S3 (B2-03): Depth-sorted B-Rep Raycast & Parametric Reference Plane / Axis / Point
#include "app/SolidRaycastHelper.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/ReferenceDatumFeatures.h>
#include <TubeCAD/Model/Features/ReferenceDatumSolver.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/VerifierLoop.h>
#include <scan/ScanConstructPlaneTool.h>
#include <scan/ScanDatumPointLineTools.h>

#include <BRepBndLib.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Bnd_Box.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <gp_Ax2.hxx>

#include <QCoreApplication>
#include <QUndoStack>

#include <cmath>
#include <iostream>
#include <memory>

using namespace TubeCAD;
using namespace TubeCAD::Model;
using namespace TubeCAD::Geometry;

namespace {

int g_failCount = 0;

void expect(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failCount;
    } else {
        std::cout << "[PASS] " << msg << "\n";
    }
}

void addRectSketch(Sketch& sk, double x0, double y0, double x1, double y1)
{
    auto* p0 = sk.addPoint(x0, y0);
    auto* p1 = sk.addPoint(x1, y0);
    auto* p2 = sk.addPoint(x1, y1);
    auto* p3 = sk.addPoint(x0, y1);
    sk.addLine(p0, p1);
    sk.addLine(p1, p2);
    sk.addLine(p2, p3);
    sk.addLine(p3, p0);
    sk.recompute();
}

ExtrudeFeature* addTestExtrude(PartDocument& doc, Sketch* sk, double depthMm)
{
    auto feat = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    feat->setSketch(sk);
    feat->setDepth(depthMm);
    auto* ptr = feat.get();
    doc.addFeature(std::move(feat));
    doc.recompute();
    return ptr;
}

ReferencePlaneFeature* addTestRefPlane(
    PartDocument& doc, const QString& name, RefPlaneMode mode,
    const std::vector<DatumRefInput>& refs, double offsetMm = 0.0,
    double angleDeg = 0.0, bool flip = false, bool tanPerp = false)
{
    auto f = std::make_unique<ReferencePlaneFeature>(doc.nextObjectId());
    f->setName(name);
    f->setMode(mode);
    f->setReferences(refs);
    f->setOffsetMm(offsetMm);
    f->setAngleDeg(angleDeg);
    f->setFlipNormal(flip);
    f->setTangentPerpendicular(tanPerp);
    auto* ptr = f.get();
    doc.addFeature(std::move(f));
    doc.recompute();
    return ptr;
}

ReferenceAxisFeature* addTestRefAxis(
    PartDocument& doc, const QString& name, RefAxisMode mode, const std::vector<DatumRefInput>& refs)
{
    auto f = std::make_unique<ReferenceAxisFeature>(doc.nextObjectId());
    f->setName(name);
    f->setMode(mode);
    f->setReferences(refs);
    auto* ptr = f.get();
    doc.addFeature(std::move(f));
    doc.recompute();
    return ptr;
}

ReferencePointFeature* addTestRefPoint(
    PartDocument& doc, const QString& name, RefPointMode mode,
    const std::vector<DatumRefInput>& refs, const Eigen::Vector3d& xyz = Eigen::Vector3d::Zero(),
    double alongPct01 = 0.5)
{
    auto f = std::make_unique<ReferencePointFeature>(doc.nextObjectId());
    f->setName(name);
    f->setMode(mode);
    f->setReferences(refs);
    f->setManualXYZ(xyz);
    f->setAlongPercent(alongPct01);
    auto* ptr = f.get();
    doc.addFeature(std::move(f));
    doc.recompute();
    return ptr;
}

void testBRepDepthSortedRaycastAndCylinder()
{
    PartDocument doc;
    auto* sk = doc.addSketch(Plane::XY());
    addRectSketch(*sk, 0.0, 0.0, 60.0, 40.0);
    auto* ext = addTestExtrude(doc, sk, 20.0);
    expect(ext && ext->isValid(), "S3.1: Base 60x40x20 Extrude built");

    // Ray straight down from z=100 onto (30,20): must hit top face at z=20 (rayT == 80), NOT Top Plane at z=0 (rayT == 100)
    TubeCAD::AppShell::BRepFaceRayHit hit;
    const bool hitBox = TubeCAD::AppShell::raycastSolidBodyDetailed(
        ext->shape(), {30.0, 20.0, 100.0}, {0.0, 0.0, -1.0}, 1, ext->id(), 0, ext->shapeHistory(), hit);
    expect(hitBox && hit.surfaceType == GeomAbs_Plane && std::abs(hit.rayT - 80.0) < 1e-4 &&
               std::abs(hit.hitPointWorld.z() - 20.0) < 1e-4 && hit.faceRef.isValidRef(),
           "S3.1: B-Rep planar face raycast hits top face at z=20 (rayT=80 < TopPlane 100) with valid TopoRef v2");

    // Cylinder (simulating TubeFrameAssembly member along X, R=20mm, length 100mm)
    const TopoDS_Shape tube = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0.0, 0.0, 50.0), gp_Dir(1.0, 0.0, 0.0)), 20.0, 100.0).Shape();
    TubeCAD::AppShell::BRepFaceRayHit cylHit;
    const bool hitCyl = TubeCAD::AppShell::raycastSolidBodyDetailed(
        tube, {50.0, 0.0, 120.0}, {0.0, 0.0, -1.0}, -1, 7, 1, nullptr, cylHit);
    expect(hitCyl && cylHit.surfaceType == GeomAbs_Cylinder && std::abs(cylHit.radiusMm - 20.0) < 1e-4 &&
               std::abs(std::abs(cylHit.axisDirWorld.x()) - 1.0) < 1e-4 &&
               std::abs(cylHit.hitPointWorld.z() - 70.0) < 1e-4,
           "S3.1: Cylindrical Tube B-Rep raycast extracts exact radius=20mm, axis=+X, and surface z=70mm");

    // Edge & Vertex raycast
    TubeCAD::AppShell::BRepEdgeOrVertexRayHit evHit;
    const bool hitVtx = TubeCAD::AppShell::raycastSolidEdgeOrVertex(
        ext->shape(), {60.0, 40.0, 100.0}, {0.0, 0.0, -1.0}, 4.0, 82.0, 1, ext->id(), 0, ext->shapeHistory(), true, true, false, evHit);
    expect(hitVtx && evHit.kind == TubeCAD::AppShell::BRepEdgeOrVertexRayHit::Kind::Vertex &&
               (evHit.pointWorld - Eigen::Vector3d(60.0, 40.0, 20.0)).norm() < 1e-4,
           "S3.1: B-Rep Vertex raycast snaps exact corner (60,40,20)");

    TubeCAD::AppShell::BRepEdgeOrVertexRayHit edgeHit;
    const bool hitEdge = TubeCAD::AppShell::raycastSolidEdgeOrVertex(
        ext->shape(), {30.0, 0.0, 100.0}, {0.0, 0.0, -1.0}, 4.0, 82.0, 1, ext->id(), 0, ext->shapeHistory(), false, true, false, edgeHit);
    expect(hitEdge && edgeHit.kind == TubeCAD::AppShell::BRepEdgeOrVertexRayHit::Kind::LinearEdge &&
               std::abs(std::abs(edgeHit.dirWorld.x()) - 1.0) < 1e-4,
           "S3.1: B-Rep Linear Edge raycast extracts exact direction along X");
}

void testParametricRefPlaneCascadeAndModes()
{
    PartDocument doc;
    auto* sk1 = doc.addSketch(Plane::XY());
    addRectSketch(*sk1, 0.0, 0.0, 60.0, 40.0);
    auto* ext1 = addTestExtrude(doc, sk1, 10.0);
    expect(ext1 && ext1->isValid(), "S3.2: Base plate 10mm built");

    TubeCAD::AppShell::BRepFaceRayHit topHit;
    expect(TubeCAD::AppShell::raycastSolidBodyDetailed(
               ext1->shape(), {30.0, 20.0, 100.0}, {0.0, 0.0, -1.0}, 1, ext1->id(), 0, ext1->shapeHistory(), topHit),
           "S3.2: Captured top planar face TopoRef v2");

    DatumRefInput faceRef;
    faceRef.kind = DatumRefKind::PlanarFace;
    faceRef.sourceFeatureId = ext1->id();
    faceRef.topoRef = topHit.faceRef;
    faceRef.plane = Plane(Point3(30.0, 20.0, 10.0), Vector3(0.0, 0.0, 1.0));
    faceRef.label = QStringLiteral("TopFace");

    auto* rpFeat = addTestRefPlane(doc, QStringLiteral("OffsetFromTop"), RefPlaneMode::Offset, {faceRef}, 15.0);
    expect(rpFeat && rpFeat->isValid() && rpFeat->isDatumFeature() && rpFeat->linkedPlaneId() > 0,
           "S3.2: Parametric ReferencePlaneFeature created & linked to PartDocument plane");
    expect(std::abs(rpFeat->resolvedPlane().origin().z() - 25.0) < 1e-6,
           "S3.2: Initial Offset Plane sits at z = 10 + 15 = 25.000 mm");

    // Host Sketch2 + Extrude2 on that parametric Reference Plane!
    auto* sk2 = doc.addSketch(rpFeat->resolvedPlane());
    doc.attachSketchToReferencePlane(sk2->id(), rpFeat->linkedPlaneId());
    addRectSketch(*sk2, 10.0, 10.0, 30.0, 30.0);
    auto* ext2 = addTestExtrude(doc, sk2, 5.0);
    expect(ext2 && ext2->isValid(), "S3.2: Downstream Sketch2 + Extrude2 hosted on Offset Plane");

    // Now edit parent Extrude1 depth 10 -> 25 mm and verify full parametric cascade!
    ext1->setDepth(25.0);
    doc.markDirty(ext1->id());
    doc.recompute();
    expect(rpFeat->isValid() && ext2->isValid(),
           "S3.2: Recompute after Extrude1 thickness edit 10 -> 25 mm succeeds");
    expect(std::abs(rpFeat->resolvedPlane().origin().z() - 40.0) < 1e-6,
           "S3.2: Offset Plane tracks top face automatically to z = 25 + 15 = 40.000 mm (error 0.000 mm)");

    Bnd_Box b2;
    BRepBndLib::Add(ext2->shape(), b2);
    double x0, y0, z0, x1, y1, z1;
    b2.Get(x0, y0, z0, x1, y1, z1);
    expect(std::abs(z0 - 40.0) < 1e-3 && std::abs(z1 - 45.0) < 1e-3,
           "S3.2: Downstream Extrude2 cascades automatically to z = [40..45] mm");

    // Tangent to Cylinder mode (both parallel and perpendicular to XY plane)
    DatumRefInput cylRef;
    cylRef.kind = DatumRefKind::CylindricalFace;
    cylRef.point1 = {0.0, 0.0, 50.0};
    cylRef.axisDir = {1.0, 0.0, 0.0};
    cylRef.radiusMm = 20.0;
    DatumRefInput xyRef;
    xyRef.kind = DatumRefKind::ReferencePlane;
    xyRef.plane = Plane::XY();

    const auto tanPar = ReferenceDatumSolver::solvePlane(
        RefPlaneMode::TangentToCylinder, {cylRef, xyRef}, 0.0, 0.0, false, false, &doc);
    expect(tanPar.ok &&
               std::abs(tanPar.plane.origin().z() - 70.0) < 1e-6 &&
               std::abs(std::abs(tanPar.plane.normal().z()) - 1.0) < 1e-6,
           "S3.2: TangentToCylinder (Parallel to XY) produces plane tangent at z = 50 + 20 = 70.0 mm");

    const auto tanPerp = ReferenceDatumSolver::solvePlane(
        RefPlaneMode::TangentToCylinder, {cylRef, xyRef}, 0.0, 0.0, false, true, &doc);
    expect(tanPerp.ok &&
               std::abs(std::abs(tanPerp.plane.origin().y()) - 20.0) < 1e-6 &&
               std::abs(std::abs(tanPerp.plane.normal().y()) - 1.0) < 1e-6,
           "S3.2: TangentToCylinder (Perpendicular to XY) produces vertical tangent plane at |y| = 20.0 mm");
}

void testRefAxis5ModesAndRefPoint6Modes()
{
    PartDocument doc;
    auto* sk = doc.addSketch(Plane::XY());
    addRectSketch(*sk, 0.0, 0.0, 60.0, 40.0);
    auto* ext = addTestExtrude(doc, sk, 20.0);

    TubeCAD::AppShell::BRepFaceRayHit topHit;
    TubeCAD::AppShell::raycastSolidBodyDetailed(
        ext->shape(), {30.0, 20.0, 100.0}, {0.0, 0.0, -1.0}, 1, ext->id(), 0, ext->shapeHistory(), topHit);

    // Axis Mode 1: TwoPoints
    DatumRefInput p1; p1.kind = DatumRefKind::Point; p1.point1 = {0.0, 0.0, 0.0};
    DatumRefInput p2; p2.kind = DatumRefKind::Point; p2.point1 = {100.0, 0.0, 0.0};
    auto* ax2Pt = addTestRefAxis(doc, QStringLiteral("Ax_2Pt"), RefAxisMode::TwoPoints, {p1, p2});
    expect(ax2Pt && ax2Pt->isValid() && std::abs(ax2Pt->resolvedDirection().x() - 1.0) < 1e-6,
           "S3.3: ReferenceAxis TwoPoints resolves +X");

    // Axis Mode 2: CylindricalFace
    DatumRefInput cyl; cyl.kind = DatumRefKind::CylindricalFace; cyl.point1 = {5.0, 10.0, 15.0}; cyl.axisDir = {0.0, 1.0, 0.0}; cyl.radiusMm = 12.0;
    auto* axCyl = addTestRefAxis(doc, QStringLiteral("Ax_Cyl"), RefAxisMode::CylindricalOrConicalFace, {cyl});
    expect(axCyl && axCyl->isValid() && std::abs(axCyl->resolvedDirection().y() - 1.0) < 1e-6,
           "S3.3: ReferenceAxis CylindricalOrConicalFace resolves exact cylinder axis");

    // Axis Mode 3: TwoPlanes (XY & XZ -> X axis) + parallel planes rejection
    DatumRefInput plXY; plXY.kind = DatumRefKind::ReferencePlane; plXY.plane = Plane::XY();
    DatumRefInput plXZ; plXZ.kind = DatumRefKind::ReferencePlane; plXZ.plane = Plane(Point3(0.0, 0.0, 0.0), Vector3(0.0, 1.0, 0.0), Vector3(1.0, 0.0, 0.0));
    auto* ax2Pl = addTestRefAxis(doc, QStringLiteral("Ax_2Pl"), RefAxisMode::TwoPlanes, {plXY, plXZ});
    expect(ax2Pl && ax2Pl->isValid() && std::abs(std::abs(ax2Pl->resolvedDirection().x()) - 1.0) < 1e-6,
           "S3.3: ReferenceAxis TwoPlanes (XY ∩ XZ) resolves X-axis");

    DatumRefInput plXYOff; plXYOff.kind = DatumRefKind::ReferencePlane; plXYOff.plane = Plane(Point3(0.0, 0.0, 10.0), Vector3(0.0, 0.0, 1.0));
    const auto badAx = ReferenceDatumSolver::solveAxis(RefAxisMode::TwoPlanes, {plXY, plXYOff}, &doc);
    expect(!badAx.ok && badAx.errorMessage.contains(QStringLiteral("ERR_REF_PARALLEL_PLANES")),
           "S3.3: ReferenceAxis TwoPlanes rejects parallel planes with ERR_REF_PARALLEL_PLANES");

    // Axis Mode 4: LinearEdge
    DatumRefInput linEdge; linEdge.kind = DatumRefKind::LinearEdge; linEdge.point1 = {0.0, 0.0, 20.0}; linEdge.point2 = {60.0, 0.0, 20.0}; linEdge.axisDir = {1.0, 0.0, 0.0};
    auto* axEdge = addTestRefAxis(doc, QStringLiteral("Ax_Edge"), RefAxisMode::LinearEdge, {linEdge});
    expect(axEdge && axEdge->isValid() && std::abs(axEdge->resolvedDirection().x() - 1.0) < 1e-6,
           "S3.3: ReferenceAxis LinearEdge resolves edge direction");

    // Axis Mode 5: PointAndFace (perpendicular to face through point)
    DatumRefInput faceRef; faceRef.kind = DatumRefKind::PlanarFace; faceRef.sourceFeatureId = ext->id(); faceRef.topoRef = topHit.faceRef; faceRef.plane = Plane(Point3(30.0, 20.0, 20.0), Vector3(0.0, 0.0, 1.0));
    DatumRefInput pOff; pOff.kind = DatumRefKind::Point; pOff.point1 = {12.0, 8.0, 35.0};
    auto* axPtFace = addTestRefAxis(doc, QStringLiteral("Ax_PtFace"), RefAxisMode::PointAndFace, {pOff, faceRef});
    expect(axPtFace && axPtFace->isValid() && std::abs(std::abs(axPtFace->resolvedDirection().z()) - 1.0) < 1e-6,
           "S3.3: ReferenceAxis PointAndFace resolves normal +Z through point");

    // Point Mode: CenterOfFace -> (30, 20, 20)
    auto* ptFace = addTestRefPoint(doc, QStringLiteral("Pt_Face"), RefPointMode::CenterOfFace, {faceRef});
    expect(ptFace && ptFace->isValid() && (ptFace->resolvedPoint() - Eigen::Vector3d(30.0, 20.0, 20.0)).norm() < 1e-4,
           "S3.4: ReferencePoint CenterOfFace computes exact face centroid (30,20,20)");

    // Point Mode: ArcOrCircleCenter
    DatumRefInput arcRef; arcRef.kind = DatumRefKind::CurveEdge; arcRef.point1 = {15.0, 25.0, 5.0}; arcRef.radiusMm = 10.0;
    auto* ptArc = addTestRefPoint(doc, QStringLiteral("Pt_Arc"), RefPointMode::ArcOrCircleCenter, {arcRef});
    expect(ptArc && ptArc->isValid() && (ptArc->resolvedPoint() - Eigen::Vector3d(15.0, 25.0, 5.0)).norm() < 1e-6,
           "S3.4: ReferencePoint ArcOrCircleCenter extracts exact center");

    // Point Mode: Intersection (vertical line at (12, 8) with top face z=20 -> (12, 8, 20))
    DatumRefInput lineRef; lineRef.kind = DatumRefKind::DatumAxis; lineRef.point1 = {12.0, 8.0, 0.0}; lineRef.point2 = {12.0, 8.0, 50.0}; lineRef.axisDir = {0.0, 0.0, 1.0};
    auto* ptInt = addTestRefPoint(doc, QStringLiteral("Pt_Int"), RefPointMode::Intersection, {lineRef, faceRef});
    expect(ptInt && ptInt->isValid() && (ptInt->resolvedPoint() - Eigen::Vector3d(12.0, 8.0, 20.0)).norm() < 1e-4,
           "S3.4: ReferencePoint Intersection computes exact line-face intersection (12,8,20)");

    // Point Mode: AlongCurvePercent (25% along (0,0,20)->(60,0,20) == (15,0,20))
    auto* ptPct = addTestRefPoint(doc, QStringLiteral("Pt_25"), RefPointMode::AlongCurvePercent, {linEdge}, Eigen::Vector3d::Zero(), 0.25);
    expect(ptPct && ptPct->isValid() && (ptPct->resolvedPoint() - Eigen::Vector3d(15.0, 0.0, 20.0)).norm() < 1e-4,
           "S3.4: ReferencePoint AlongCurvePercent (25%) computes exact (15,0,20)");

    // Persistence round-trip (.tcproj v2/v3) for ReferencePlane/Axis/PointFeature!
    auto* rpF = addTestRefPlane(doc, QStringLiteral("Plane_RoundTrip"), RefPlaneMode::Offset, {faceRef}, 12.0);
    expect(rpF && rpF->isValid(), "S3.5: Added ReferencePlaneFeature for round-trip");

    const QJsonObject json = ProjectSerializerV2::serializeToJson(doc);
    PartDocument restored;
    ProjectMetadataV2 meta;
    QString err;
    expect(ProjectSerializerV2::deserializeFromJson(json, restored, meta, QString(), &err),
           "S3.5: ProjectSerializerV2 round-trip with ReferencePlane/Axis/Point succeeds");
    int refPlaneCnt = 0, refAxisCnt = 0, refPtCnt = 0;
    for (const auto* f : restored.features()) {
        if (f->typeName() == QLatin1String("ReferencePlaneFeature")) ++refPlaneCnt;
        if (f->typeName() == QLatin1String("ReferenceAxisFeature")) ++refAxisCnt;
        if (f->typeName() == QLatin1String("ReferencePointFeature")) ++refPtCnt;
    }
    expect(refPlaneCnt == 1 && refAxisCnt == 5 && refPtCnt == 4,
           "S3.5: Restored PartDocument preserves 1 ReferencePlane, 5 ReferenceAxis, 4 ReferencePoint features");
}

void testRegistryVerifierAndConstructPlaneTool()
{
    // Decision D2: FeatureRegistry::allDefinitions() remains == 17, datumDefinitions() == 3
    expect(FeatureRegistry::instance().allDefinitions().size() == 17,
           "S3.6: FeatureRegistry::allDefinitions().size() == 17 preserved for Web-P2");
    expect(FeatureRegistry::instance().datumDefinitions().size() == 3,
           "S3.6: FeatureRegistry::datumDefinitions().size() == 3 (Plane/Axis/Point)");

    // VerifierLoop exempts datum features from hasShape() while checking validity
    Workspace::CadWorkspaceDocument ws;
    auto* sk = ws.partDocument().addSketch(Plane::XY());
    addRectSketch(*sk, 0.0, 0.0, 50.0, 50.0);
    auto* ext = addTestExtrude(ws.partDocument(), sk, 10.0);
    DatumRefInput xyRef; xyRef.kind = DatumRefKind::ReferencePlane; xyRef.plane = Plane::XY();
    auto* rp = addTestRefPlane(ws.partDocument(), QStringLiteral("OffsetDatum"), RefPlaneMode::Offset, {xyRef}, 30.0);
    expect(ext && ext->isValid() && rp && rp->isValid(), "S3.6: Workspace with Solid + ReferencePlaneFeature valid");

    Workspace::VerifyOptions vopt;
    vopt.checkStlClearance = false;
    const auto rep = Workspace::VerifierLoop::evaluateWorkspace(ws, vopt);
    expect(rep.pha1Passed && rep.geometryValid,
           "S3.6: VerifierLoop PHA-1 PASSES with parametric ReferencePlaneFeature in PartDocument");

    // ConstructPlaneTool: 3 Reference Chips + Undo/Redo commit
    auto state = std::make_shared<App::ScanSessionState>();
    state->partDocument = &ws.partDocument();
    App::ConstructPlaneTool tool(state);
    const auto schema = tool.propertySchema();
    expect(schema.pickSlotCount() == 3, "S3.6: ConstructPlaneTool exposes 3 Reference Chip pick slots");
    tool.addTypedReference(xyRef, 0);
    expect(tool.chipLabelsForSlot(0).size() == 1, "S3.6: Reference Chip slot 0 populated");
    tool.onPropertyChanged(QStringLiteral("offset_mm"), 18.0);
    expect(tool.validate().valid, "S3.6: ConstructPlaneTool validates ready to commit");

    QUndoStack undo;
    const int beforeCount = static_cast<int>(ws.partDocument().features().size());
    auto cmd = tool.commit();
    expect(cmd != nullptr, "S3.6: ConstructPlaneTool commit returns Undo command");
    undo.push(cmd.release());
    expect(static_cast<int>(ws.partDocument().features().size()) == beforeCount + 1,
           "S3.6: ConstructPlaneTool commit adds parametric ReferencePlaneFeature");
    undo.undo();
    expect(static_cast<int>(ws.partDocument().features().size()) == beforeCount,
           "S3.6: Undo removes parametric ReferencePlaneFeature cleanly");
    undo.redo();
    expect(static_cast<int>(ws.partDocument().features().size()) == beforeCount + 1,
           "S3.6: Redo restores parametric ReferencePlaneFeature cleanly");
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testBRepDepthSortedRaycastAndCylinder();
    testParametricRefPlaneCascadeAndModes();
    testRefAxis5ModesAndRefPoint6Modes();
    testRegistryVerifierAndConstructPlaneTool();

    if (g_failCount == 0) {
        std::cout << "\nALL B2-S3 DATUM B-REP & PARAMETRIC TESTS PASSED!\n";
        return 0;
    }
    std::cerr << "\nB2-S3 FAILED: " << g_failCount << " assertion(s)\n";
    return 1;
}
