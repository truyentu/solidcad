// tests/Unit/test_sketch_closed_profile.cpp
// Headless TDD verification for Wave 7A (B7-T1 / M2-01):
// Planar Half-Edge ClosedProfileFinder + SketchWireBuilder multi-hole 3D faces + Extrude.

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchWireBuilder.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Ax1.hxx>
#include <gp_Trsf.hxx>

#include <cassert>
#include <cmath>
#include <iostream>

namespace {

constexpr double kPi = 3.14159265358979323846;

using TubeCAD::Geometry::Plane;
using TubeCAD::Geometry::Point3;
using TubeCAD::Geometry::Vector3;
using TubeCAD::Model::ClosedProfileFinder;
using TubeCAD::Model::ExtrudeFeature;
using TubeCAD::Model::Sketch;
using TubeCAD::Model::SketchWireBuilder;

Plane makeOblique37TwistedPlane()
{
    gp_Trsf rot;
    rot.SetRotation(gp_Ax1(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(1.0, 1.0, 0.0)), 37.0 * kPi / 180.0);
    const gp_Dir n = gp_Dir(0.0, 0.0, 1.0).Transformed(rot);
    const gp_Dir xRef = gp_Dir(1.0, 0.25, -0.15).Transformed(rot);
    return Plane(Point3(12.0, -8.0, 17.0),
                 Vector3(n.X(), n.Y(), n.Z()),
                 Vector3(xRef.X(), xRef.Y(), xRef.Z()));
}

int countUnique(const TopoDS_Shape& shape, TopAbs_ShapeEnum kind)
{
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, kind, map);
    return map.Extent();
}

double faceSurfaceArea(const TopoDS_Face& face)
{
    GProp_GProps props;
    BRepGProp::SurfaceProperties(face, props);
    return std::abs(props.Mass());
}

void assertVerticesMatchPlaneFrame(const TopoDS_Shape& shape, const Plane& plane, double tol)
{
    const Point3 O = plane.origin();
    const Vector3 U = plane.xAxis();
    const Vector3 V = plane.yAxis();
    int vCount = 0;
    for (TopExp_Explorer exp(shape, TopAbs_VERTEX); exp.More(); exp.Next()) {
        const Point3 P(BRep_Tool::Pnt(TopoDS::Vertex(exp.Current())));
        const auto [u, v] = plane.toLocal2D(P);
        const Point3 reconstructed = O + U * u + V * v;
        assert(P.distanceTo(reconstructed) <= tol);
        assert(std::abs(plane.signedDistance(P)) <= tol);
        ++vCount;
    }
    assert(vCount > 0);
}

void assertEdgeSamplesOnPlane(const TopoDS_Shape& shape, const Plane& plane, double tol)
{
    int eCount = 0;
    for (TopExp_Explorer exp(shape, TopAbs_EDGE); exp.More(); exp.Next()) {
        BRepAdaptor_Curve curve(TopoDS::Edge(exp.Current()));
        const double t0 = curve.FirstParameter();
        const double t1 = curve.LastParameter();
        for (int i = 0; i <= 8; ++i) {
            const double t = t0 + (t1 - t0) * (static_cast<double>(i) / 8.0);
            const Point3 pt(curve.Value(t));
            assert(std::abs(plane.signedDistance(pt)) <= tol);
        }
        ++eCount;
    }
    assert(eCount > 0);
}

void addCenteredRect(Sketch& sk, double cx, double cy, double w, double h)
{
    auto* p1 = sk.addPoint(cx - 0.5 * w, cy - 0.5 * h);
    auto* p2 = sk.addPoint(cx + 0.5 * w, cy - 0.5 * h);
    auto* p3 = sk.addPoint(cx + 0.5 * w, cy + 0.5 * h);
    auto* p4 = sk.addPoint(cx - 0.5 * w, cy + 0.5 * h);
    sk.addLine(p1, p2);
    sk.addLine(p2, p3);
    sk.addLine(p3, p4);
    sk.addLine(p4, p1);
}

void testObliqueMultiHoleFaceAndExtrude()
{
    std::cout << "[1/4] Testing Oblique 37-deg multi-hole face (100x60 + 2 circular holes + construction line)...\n";
    const Plane oblique = makeOblique37TwistedPlane();
    Sketch sk(1, oblique);
    addCenteredRect(sk, 0.0, 0.0, 100.0, 60.0);
    sk.addCircle(-20.0, 0.0, 8.0);
    sk.addCircle(20.0, 0.0, 10.0);

    // Construction centerline crossing outer rectangle & both circles MUST be ignored
    auto* cLine = sk.addLine(-60.0, 0.0, 60.0, 0.0);
    cLine->setConstruction(true);

    assert(sk.isClosed());
    const auto profiles = sk.closedProfiles();
    assert(profiles.size() == 1);
    assert(profiles[0].innerHoleLoops.size() == 2);
    assert(profiles[0].innerPolygons2D.size() == 2);
    assert(std::abs(profiles[0].outerAreaMm2 - 6000.0) <= 1e-4);

    const double expectedNetArea = 6000.0 - kPi * (64.0 + 100.0);
    assert(std::abs(profiles[0].netAreaMm2 - expectedNetArea) <= 1e-3);

    const TopoDS_Face face = sk.toFace();
    assert(!face.IsNull());
    assert(countUnique(face, TopAbs_WIRE) == 3);
    assert(BRepCheck_Analyzer(face).IsValid());
    assert(std::abs(faceSurfaceArea(face) - expectedNetArea) <= 0.05);
    assertVerticesMatchPlaneFrame(face, oblique, 1e-6);
    assertEdgeSamplesOnPlane(face, oblique, 1e-6);

    std::cout << "  PASS: Multi-hole oblique face area = " << faceSurfaceArea(face)
              << " mm^2 (3 wires, BRepCheck valid).\n";

    std::cout << "[4/4] Testing ExtrudeFeature (depth = 10 mm) on 3-wire oblique multi-hole face...\n";
    ExtrudeFeature extrude(10);
    extrude.setSketch(&sk);
    extrude.setDepth(10.0);
    assert(extrude.recompute());
    assert(extrude.hasShape());
    assert(BRepCheck_Analyzer(extrude.shape()).IsValid());
    assert(countUnique(extrude.shape(), TopAbs_SOLID) == 1);

    GProp_GProps volProps;
    BRepGProp::VolumeProperties(extrude.shape(), volProps);
    const double expectedVolume = expectedNetArea * 10.0;
    assert(std::abs(std::abs(volProps.Mass()) - expectedVolume) <= 0.5);

    int bottomVerts = 0;
    int topVerts = 0;
    for (TopExp_Explorer exp(extrude.shape(), TopAbs_VERTEX); exp.More(); exp.Next()) {
        const Point3 pt(BRep_Tool::Pnt(TopoDS::Vertex(exp.Current())));
        const double sd = oblique.signedDistance(pt);
        if (std::abs(sd) <= 1e-5) ++bottomVerts;
        else if (std::abs(sd - 10.0) <= 1e-5) ++topVerts;
        else assert(false && "Extruded multi-hole vertex not on bottom (0) or top (+10) oblique plane");
    }
    assert(bottomVerts >= 6 && topVerts >= 6);
    std::cout << "  PASS: Extruded multi-hole solid volume = " << std::abs(volProps.Mass())
              << " mm^3 (expected " << expectedVolume << ").\n";
}

void testOverlappingSplitCellsAndDanglingPruning()
{
    std::cout << "[2/4] Testing Overlapping Split Cells (100x60 split at x=10) + Dangling Tail Pruning...\n";
    const Plane oblique = makeOblique37TwistedPlane();
    Sketch sk(2, oblique);
    addCenteredRect(sk, 0.0, 0.0, 100.0, 60.0);
    // Vertical line crossing top/bottom at x=10 with 15 mm dangling tails on both ends
    sk.addLine(10.0, -45.0, 10.0, 45.0);
    // Extra dangling stub sticking outward from left edge
    sk.addLine(-50.0, 0.0, -70.0, 0.0);

    assert(sk.hasSelfIntersections());
    assert(sk.openEndpoints().size() >= 3);
    assert(sk.isClosed());

    const auto profiles = sk.closedProfiles();
    assert(profiles.size() == 2);
    assert(profiles[0].innerHoleLoops.empty());
    assert(profiles[1].innerHoleLoops.empty());
    assert(std::abs(profiles[0].netAreaMm2 - 3600.0) <= 1e-3);
    assert(std::abs(profiles[1].netAreaMm2 - 2400.0) <= 1e-3);

    const auto faces = sk.toFaces();
    assert(faces.size() == 2);
    assert(BRepCheck_Analyzer(faces[0]).IsValid());
    assert(BRepCheck_Analyzer(faces[1]).IsValid());
    assert(std::abs(faceSurfaceArea(faces[0]) - 3600.0) <= 0.01);
    assert(std::abs(faceSurfaceArea(faces[1]) - 2400.0) <= 0.01);
    assertVerticesMatchPlaneFrame(faces[0], oblique, 1e-6);
    assertVerticesMatchPlaneFrame(faces[1], oblique, 1e-6);

    const TopoDS_Face f0 = sk.toFace(0);
    const TopoDS_Face f1 = sk.toFace(1);
    assert(!f0.IsNull() && !f1.IsNull());
    assert(std::abs(faceSurfaceArea(f0) - 3600.0) <= 0.01);
    assert(std::abs(faceSurfaceArea(f1) - 2400.0) <= 0.01);
    assert(sk.toFace(2).IsNull());

    const TopoDS_Shape allFaces = SketchWireBuilder::buildAllProfileFaces(sk);
    assert(!allFaces.IsNull());
    assert(allFaces.ShapeType() == TopAbs_COMPOUND);
    assert(countUnique(allFaces, TopAbs_FACE) == 2);

    std::cout << "  PASS: Split cells extracted cleanly (3600 mm^2 + 2400 mm^2), dangling tails pruned.\n";
}

void testMixedLineArcHoleAndCircleSplit()
{
    std::cout << "[3/4] Testing Line+Arc Slot with Inner Hole, Line-Circle Split & Concentric Island...\n";
    const Plane oblique = makeOblique37TwistedPlane();

    // 3a. Obround Slot (40x30 straight + two R=15 semicircles) + inner R=6 hole
    {
        Sketch slot(3, oblique);
        auto* pBL = slot.addPoint(-20.0, -15.0);
        auto* pBR = slot.addPoint(20.0, -15.0);
        auto* pTR = slot.addPoint(20.0, 15.0);
        auto* pTL = slot.addPoint(-20.0, 15.0);
        auto* cR = slot.addPoint(20.0, 0.0);
        auto* cL = slot.addPoint(-20.0, 0.0);
        slot.addLine(pBL, pBR);
        slot.addArc(cR, pBR, pTR);
        slot.addLine(pTR, pTL);
        slot.addArc(cL, pTL, pBL);
        slot.addCircle(0.0, 0.0, 6.0);

        const auto profiles = slot.closedProfiles();
        assert(profiles.size() == 1);
        assert(profiles[0].innerHoleLoops.size() == 1);
        const double expectedArea = 40.0 * 30.0 + kPi * (15.0 * 15.0 - 6.0 * 6.0);
        assert(std::abs(profiles[0].netAreaMm2 - expectedArea) <= 1e-3);

        const TopoDS_Face face = slot.toFace();
        assert(!face.IsNull());
        assert(countUnique(face, TopAbs_WIRE) == 2);
        assert(BRepCheck_Analyzer(face).IsValid());
        assert(std::abs(faceSurfaceArea(face) - expectedArea) <= 0.05);
        assertVerticesMatchPlaneFrame(face, oblique, 1e-6);
        assertEdgeSamplesOnPlane(face, oblique, 1e-6);
    }

    // 3b. Circle R=20 split by extending horizontal chord line -> 2 semicircular profiles
    {
        Sketch splitCirc(4, oblique);
        splitCirc.addCircle(0.0, 0.0, 20.0);
        splitCirc.addLine(-35.0, 0.0, 35.0, 0.0);

        const auto profiles = splitCirc.closedProfiles();
        assert(profiles.size() == 2);
        const double halfArea = 0.5 * kPi * 400.0;
        assert(std::abs(profiles[0].netAreaMm2 - halfArea) <= 1e-2);
        assert(std::abs(profiles[1].netAreaMm2 - halfArea) <= 1e-2);

        const auto faces = splitCirc.toFaces();
        assert(faces.size() == 2);
        for (const auto& f : faces) {
            assert(BRepCheck_Analyzer(f).IsValid());
            assert(std::abs(faceSurfaceArea(f) - halfArea) <= 0.05);
            assertVerticesMatchPlaneFrame(f, oblique, 1e-6);
        }
    }

    // 3c. Concentric 3-level island (100x60 outer, 50x30 hole, R=6 inner island)
    {
        Sketch island(5, oblique);
        addCenteredRect(island, 0.0, 0.0, 100.0, 60.0);
        addCenteredRect(island, 0.0, 0.0, 50.0, 30.0);
        island.addCircle(0.0, 0.0, 6.0);

        const auto profiles = island.closedProfiles();
        assert(profiles.size() == 2);
        assert(profiles[0].innerHoleLoops.size() == 1);
        assert(std::abs(profiles[0].netAreaMm2 - (6000.0 - 1500.0)) <= 1e-3);
        assert(profiles[1].innerHoleLoops.empty());
        assert(std::abs(profiles[1].netAreaMm2 - (kPi * 36.0)) <= 1e-3);

        const auto faces = island.toFaces();
        assert(faces.size() == 2);
        assert(countUnique(faces[0], TopAbs_WIRE) == 2);
        assert(countUnique(faces[1], TopAbs_WIRE) == 1);
        assert(BRepCheck_Analyzer(faces[0]).IsValid());
        assert(BRepCheck_Analyzer(faces[1]).IsValid());
    }

    std::cout << "  PASS: Mixed Line+Arc multi-hole, Line-Circle split, and 3-level island verified.\n";
}

void testDuplicateCircleAndWestSeamTangentTieBreak()
{
    std::cout << "[5/5] Testing Duplicate FullCircle Deduplication & West (+/-pi) Seam Tangent Curvature Tie-Break...\n";
    const Plane oblique = makeOblique37TwistedPlane();

    // 5a. Duplicate concentric identical FullCircle inside 100x60 plate -> deduplicated to 1 hole (2 wires, BRepCheck valid)
    {
        Sketch dupSk(6, oblique);
        addCenteredRect(dupSk, 0.0, 0.0, 100.0, 60.0);
        dupSk.addCircle(0.0, 0.0, 10.0);
        dupSk.addCircle(0.0, 0.0, 10.0);
        dupSk.addCircle(1e-6, -1e-6, 10.0 + 1e-6);

        const auto profiles = dupSk.closedProfiles();
        assert(profiles.size() == 1);
        assert(profiles[0].innerHoleLoops.size() == 1);
        const double expectedArea = 6000.0 - kPi * 100.0;
        assert(std::abs(profiles[0].netAreaMm2 - expectedArea) <= 1e-3);

        const TopoDS_Face face = dupSk.toFace();
        assert(!face.IsNull());
        assert(countUnique(face, TopAbs_WIRE) == 2);
        assert(BRepCheck_Analyzer(face).IsValid());
        assert(std::abs(faceSurfaceArea(face) - expectedArea) <= 0.05);
    }

    // 5b. Tangent Line + CW Arc meeting at west-pointing (-pi / +pi) vertex (both exact and +/-2e-7 seam-straddling)
    for (int variant = 0; variant < 2; ++variant) {
        const double eps = (variant == 0) ? 0.0 : 2e-6;
        Sketch sk(7 + variant, oblique);
        auto* p0 = sk.addPoint(0.0, 0.0);
        auto* p1 = sk.addPoint(0.0, 10.0);
        auto* p2 = sk.addPoint(-10.0 - eps, 10.0);
        auto* p3 = sk.addPoint(-10.0 - eps, eps);
        auto* cA = sk.addPoint(-eps, 10.0);

        sk.addLine(p0, p1);
        sk.addLine(p1, p2);
        sk.addLine(p2, p3);
        sk.addLine(p3, p0);
        sk.addArc(cA, p2, p0); // CCW from p2 (pi) to p0 (3pi/2 + 2e-7); reverse CW half-edge leaves p0 at -pi + 2e-7

        const auto profiles = sk.closedProfiles();
        assert(profiles.size() == 2);
        const double quarterArea = 0.25 * kPi * 100.0;
        const double spandrelArea = 100.0 - quarterArea;
        assert(std::abs(profiles[0].netAreaMm2 - quarterArea) <= 1e-2);
        assert(std::abs(profiles[1].netAreaMm2 - spandrelArea) <= 1e-2);

        const auto faces = sk.toFaces();
        assert(faces.size() == 2);
        assert(BRepCheck_Analyzer(faces[0]).IsValid());
        assert(BRepCheck_Analyzer(faces[1]).IsValid());
        assert(std::abs(faceSurfaceArea(faces[0]) - quarterArea) <= 0.05);
        assert(std::abs(faceSurfaceArea(faces[1]) - spandrelArea) <= 0.05);
    }

    std::cout << "  PASS: Duplicate FullCircle deduplicated (2 wires) & +/-pi west seam tangent faces exact.\n";
}

} // namespace

int main()
{
    testObliqueMultiHoleFaceAndExtrude();
    testOverlappingSplitCellsAndDanglingPruning();
    testMixedLineArcHoleAndCircleSplit();
    testDuplicateCircleAndWestSeamTangentTieBreak();
    std::cout << "ALL SketchClosedProfileTest CHECKS PASSED!\n";
    return 0;
}
