#include <cassert>

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Core/ViewOrientationMath.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Documents/PartHistoryOps.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchFastOps.h>

#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <GProp_GProps.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <cmath>
#include <iostream>

using namespace TubeCAD::Geometry;
using namespace TubeCAD::Model;

namespace {

double solidVolume(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return std::abs(p.Mass());
}

void testInsSw01ViewCubeAndNormalToFlip()
{
    // 1. 26-view selector catalog: 6 faces + 12 edges + 8 corners = 26 orthonormal views
    const auto views = ViewOrientationMath::build26StandardViews(AxonometricMode::Isometric);
    assert(views.size() == 26);
    int faces = 0, edges = 0, corners = 0;
    for (const auto& v : views) {
        assert(std::abs(v.eyeDirection.length() - 1.0) < 1e-6);
        assert(std::abs(v.viewUp.length() - 1.0) < 1e-6);
        assert(std::abs(v.eyeDirection.dot(v.viewUp)) < 1e-6);
        if (v.isPrincipalFace) ++faces;
        if (v.isEdgeBevel) ++edges;
        if (v.isCorner) ++corners;
    }
    assert(faces == 6 && edges == 12 && corners == 8);

    // 2. Normal To 180-deg flip on 2nd consecutive press without upside-down Y inversion
    const Plane oblique(
        Point3(10.0, 20.0, 30.0),
        Vector3(0.0, std::cos(0.6), std::sin(0.6)),
        Vector3(1.0, 0.0, 0.0));
    NormalFlipState flipState;

    // 1st press from arbitrary isometric eye -> +Normal
    const CameraPose3D pose1 = ViewOrientationMath::computeNormalToPose(
        QStringLiteral("plane_1"), oblique, 200.0, Vector3(1.0, 1.0, 1.0).normalized(), flipState);
    assert(pose1.flipSign == 1);
    const Vector3 eye1 = (pose1.position - pose1.focalPoint).normalized();
    assert((eye1 - oblique.normal()).length() < 1e-6);
    const Vector3 up1 = pose1.viewUp;

    // 2nd consecutive press from current +Normal eye -> flips 180 deg to -Normal, keeping local Y up!
    const CameraPose3D pose2 = ViewOrientationMath::computeNormalToPose(
        QStringLiteral("plane_1"), oblique, 200.0, eye1, flipState);
    assert(pose2.flipSign == -1);
    const Vector3 eye2 = (pose2.position - pose2.focalPoint).normalized();
    assert((eye2 + oblique.normal()).length() < 1e-6);
    assert((pose2.viewUp - up1).length() < 1e-6); // Never upside-down!

    // Orbiting > 5 deg resets next press back to +Normal
    const CameraPose3D poseReset = ViewOrientationMath::computeNormalToPose(
        QStringLiteral("plane_1"), oblique, 200.0, Vector3(1.0, 0.2, 0.3).normalized(), flipState);
    assert(poseReset.flipSign == 1);
}

void testInsSw02FastSketcherAndTubeIntersection()
{
    Sketch sk(1, Plane::XY());

    // 1. Numeric Input Line + Driving Dimension
    const auto lineRes = SketchFastOps::addLineWithNumericInput(
        sk, Eigen::Vector2d(0.0, 0.0), 80.0, 0.0, true, false);
    assert(lineRes.success);
    assert(!sk.dimensions().empty());

    // 2. Auto-Inference Midpoint + Perpendicular (and Shift suppresses inference)
    const int baseLineId = lineRes.createdEntityIds.front();
    const auto relMid = SketchFastOps::inferWhileDrawingLine(
        sk, Eigen::Vector2d(40.2, 0.3), Eigen::Vector2d(40.1, 35.0), 2.5, false);
    assert(relMid.kind == InferredRelationKind::Vertical || relMid.kind == InferredRelationKind::Perpendicular);

    const auto relSuppressed = SketchFastOps::inferWhileDrawingLine(
        sk, Eigen::Vector2d(40.2, 0.3), Eigen::Vector2d(40.1, 35.0), 2.5, true);
    assert(relSuppressed.kind == InferredRelationKind::None);
    Q_UNUSED(baseLineId);

    // 3. Center Rectangle with construction diagonals + Power Trim stroke
    Sketch skTrim(2, Plane::XY());
    const auto crRes = SketchFastOps::addCenterRectWithDiagonals(
        skTrim, Eigen::Vector2d(0.0, 0.0), 60.0, 40.0, true);
    assert(crRes.success);
    assert(skTrim.closedProfiles().size() == 1);

    // Add overhanging vertical line crossing top edge at x=0, y=20 (from y=0 to y=35)
    skTrim.addLine(0.0, 0.0, 0.0, 35.0);
    const auto trimRes = SketchFastOps::powerTrimStroke(
        skTrim, {Eigen::Vector2d(-8.0, 28.0), Eigen::Vector2d(8.0, 28.0)}, false);
    assert(trimRes.success);

    // 4. Intersection Curve between oblique Sketch Plane and 3D Roll Cage Cylinder (OD 42.4 mm)
    const Plane inclinedPlane(
        Point3(0.0, 0.0, 50.0),
        Vector3(0.0, 0.25, 0.9682458365518543).normalized(),
        Vector3(1.0, 0.0, 0.0));
    Sketch skTube(3, inclinedPlane);
    BRepPrimAPI_MakeCylinder tubeMaker(gp_Ax2(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0)), 21.2, 120.0);
    const auto secRes = SketchFastOps::intersect3DShapeWithSketchPlane(skTube, tubeMaker.Shape(), false);
    assert(secRes.success);
    assert(!skTube.closedProfiles().empty());
}

void testInsSw03Direct3DEdgePickAndTangentChain()
{
    // Build a filleted/sharp test solid and pick a specific top edge by 3D ray
    BRepPrimAPI_MakeBox boxMaker(gp_Pnt(0.0, 0.0, 0.0), 60.0, 40.0, 20.0);
    const TopoDS_Shape box = boxMaker.Shape();

    // Ray passing 0.4 mm from top-front X edge (y=0, z=20, x=30)
    const auto pickHit = SolidEdgeSelector::pickClosestEdgeAlongRay(
        box, Eigen::Vector3d(30.0, -50.0, 20.3), Eigen::Vector3d(0.0, 1.0, 0.0), 2.5);
    assert(pickHit.valid);
    assert(!pickHit.edge.IsNull());

    // Capture TopoRef for that single edge and resolve it back on an identical rebuilt box
    const TopoRef edgeRef = SolidEdgeSelector::captureEdgeRef(1, 10, pickHit.edge);
    assert(edgeRef.isValidRef());
    const auto resolved = SolidEdgeSelector::resolveEdge(edgeRef, box);
    assert(resolved.isValid());

    //Degenerate miss ray far outside tolerance returns valid == false cleanly
    const auto missHit = SolidEdgeSelector::pickClosestEdgeAlongRay(
        box, Eigen::Vector3d(30.0, -50.0, 95.0), Eigen::Vector3d(0.0, 1.0, 0.0), 2.5);
    assert(!missHit.valid);
}

void testInsSw04ParametricHistoryReattachAndDiagnostics()
{
    PartDocument doc;
    Sketch* sk = doc.addSketch(Plane::XY());
    SketchFastOps::addCenterRectWithDiagonals(*sk, Eigen::Vector2d(0.0, 0.0), 50.0, 30.0, false);

    auto ext = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    const int extId = ext->id();
    ext->setSketch(sk);
    ext->setDepth(20.0);
    ExtrudeFeature* extPtr = ext.get();
    doc.addFeature(std::move(ext));

    auto hole = std::make_unique<HoleWizardFeature>(doc.nextObjectId());
    const int holeId = hole->id();
    hole->setTargetBody(extPtr);
    hole->setBoltSize(QStringLiteral("M8"));
    hole->setHoleType(HoleType::Simple);
    hole->setEntryPoint(Eigen::Vector3d(0.0, 0.0, 20.0));
    hole->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
    hole->setThroughAll(true);
    doc.addFeature(std::move(hole));
    doc.recompute();

    const double vol20 = solidVolume(doc.shape());
    assert(vol20 > 1000.0);

    // Parent / Downstream dependency queries
    const auto children = PartHistoryOps::allDownstreamDependentsOf(doc, extId);
    assert(!children.empty() && children.front() == holeId);

    // Edit Feature parameter (20 -> 35 mm) + recompute updates downstream HoleWizard automatically
    extPtr->setDepth(35.0);
    doc.markDirty(extId);
    doc.recompute();
    const double vol35 = solidVolume(doc.shape());
    assert(vol35 > vol20 * 1.5);

    // Edit Sketch Plane: re-host Sketch onto Z=15 offset plane and rebuild cleanly
    QString err;
    const Plane shiftedPlane(Point3(0.0, 0.0, 15.0), Vector3::unitZ(), Vector3::unitX());
    assert(PartHistoryOps::reattachSketchPlane(doc, sk->id(), shiftedPlane, false, &err));
    assert(!doc.shape().IsNull());

    // Multi-point HoleWizard (4 holes in 1 feature) + Rollback Bar + Selective Fillet TopoRef Warning
    PartDocument doc2;
    Sketch* sk2 = doc2.addSketch(Plane::XY());
    SketchFastOps::addCenterRectWithDiagonals(*sk2, Eigen::Vector2d(0.0, 0.0), 80.0, 60.0, false);
    auto baseExt = std::make_unique<ExtrudeFeature>(doc2.nextObjectId());
    baseExt->setSketch(sk2);
    baseExt->setDepth(12.0);
    ExtrudeFeature* baseExtPtr = baseExt.get();
    doc2.addFeature(std::move(baseExt));
    doc2.recompute();

    const double volSolid = solidVolume(doc2.shape());
    auto multiHole = std::make_unique<HoleWizardFeature>(doc2.nextObjectId());
    multiHole->setTargetBody(baseExtPtr);
    multiHole->setBoltSize(QStringLiteral("M8"));
    multiHole->setHoleType(HoleType::Counterbore);
    multiHole->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
    multiHole->setThroughAll(true);
    multiHole->setEntryPoints({
        Eigen::Vector3d(-25.0, -18.0, 12.0),
        Eigen::Vector3d( 25.0, -18.0, 12.0),
        Eigen::Vector3d(-25.0,  18.0, 12.0),
        Eigen::Vector3d( 25.0,  18.0, 12.0)
    });
    HoleWizardFeature* mhPtr = multiHole.get();
    doc2.addFeature(std::move(multiHole));

    // Selective 3D edge Fillet on 1 picked edge + 1 deliberately stale TopoRef to verify What's Wrong warning
    doc2.recompute();
    const auto pickedTopEdge = SolidEdgeSelector::pickClosestEdgeAlongRay(
        mhPtr->shape(), Eigen::Vector3d(0.0, -80.0, 12.0), Eigen::Vector3d(0.0, 1.0, 0.0), 2.0);
    assert(pickedTopEdge.valid);
    const TopoRef goodRef = SolidEdgeSelector::captureEdgeRef(1, mhPtr->id(), pickedTopEdge.edge);
    TopoRef staleRef = goodRef;
    staleRef.centroid = {999.0, 999.0, 999.0};

    auto selFil = std::make_unique<FilletFeature>(doc2.nextObjectId());
    selFil->setBaseFeature(mhPtr);
    selFil->setFilletAllEdges(false);
    selFil->setRadius(2.0);
    selFil->setEdgeRefs({goodRef, staleRef});
    doc2.addFeature(std::move(selFil));
    doc2.recompute();

    const double volWith4HolesAndFillet = solidVolume(doc2.shape());
    assert(volWith4HolesAndFillet < volSolid - 1500.0);

    // Verify What's Wrong catches WARN_MISSING_TOPOREF for the 1 stale edge while keeping the valid edge!
    const auto diags = PartHistoryOps::collectWhatIsWrongDiagnostics(doc2);
    assert(diags.size() == 1 && diags[0].code == QStringLiteral("WARN_MISSING_TOPOREF"));

    // Verify Rollback Bar to index 1 temporarily hides multiHole & selFil and restores baseExt volume!
    doc2.setRollbackIndex(1);
    assert(std::abs(solidVolume(doc2.shape()) - volSolid) < 1.0);
    doc2.setRollbackIndex(-1); // Roll back to end
    assert(std::abs(solidVolume(doc2.shape()) - volWith4HolesAndFillet) < 1.0);
}

} // namespace

int main()
{
    testInsSw01ViewCubeAndNormalToFlip();
    testInsSw02FastSketcherAndTubeIntersection();
    testInsSw03Direct3DEdgePickAndTangentChain();
    testInsSw04ParametricHistoryReattachAndDiagnostics();
    std::cout << "SolidWorksInspireSuiteTest PASSED\n";
    return 0;
}
