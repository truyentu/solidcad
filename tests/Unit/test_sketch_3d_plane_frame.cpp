// tests/Unit/test_sketch_3d_plane_frame.cpp
// TDD verification for B3-T1: Plane::project() signed distance & general 3D Sketch plane frame (SC-G0-02).

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Solver/Sketch/SketchSolver.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax1.hxx>
#include <gp_Trsf.hxx>

#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace {

using TubeCAD::Geometry::Plane;
using TubeCAD::Geometry::Point3;
using TubeCAD::Geometry::Vector3;
using TubeCAD::Model::ExtrudeFeature;
using TubeCAD::Model::Sketch;

struct NamedPlane {
    std::string name;
    Plane plane;
};

Plane makeOblique37Plane()
{
    // Rotate +Z normal by 37 degrees around axis (1, 1, 0) passing through origin, placed at (12, -8, 17).
    gp_Trsf rot;
    rot.SetRotation(gp_Ax1(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(1.0, 1.0, 0.0)), 37.0 * M_PI / 180.0);
    const gp_Dir n = gp_Dir(0.0, 0.0, 1.0).Transformed(rot);
    return Plane(Point3(12.0, -8.0, 17.0), Vector3(n.X(), n.Y(), n.Z()));
}

std::vector<NamedPlane> testPlanes()
{
    return {
        {"XY", Plane::XY()},
        {"XZ", Plane::XZ()},
        {"OffsetZ+25", Plane(Point3(10.0, -5.0, 25.0), Vector3::unitZ())},
        {"Oblique37", makeOblique37Plane()},
    };
}

void assertAllVerticesOnPlane(const TopoDS_Shape& shape, const Plane& plane, double tol)
{
    int count = 0;
    for (TopExp_Explorer exp(shape, TopAbs_VERTEX); exp.More(); exp.Next()) {
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(exp.Current()));
        const double sd = plane.signedDistance(Point3(p));
        assert(std::abs(sd) <= tol);
        ++count;
    }
    assert(count > 0);
}

void assertAllEdgeSamplesOnPlane(const TopoDS_Shape& shape, const Plane& plane, double tol)
{
    int edgeCount = 0;
    for (TopExp_Explorer exp(shape, TopAbs_EDGE); exp.More(); exp.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(exp.Current());
        BRepAdaptor_Curve curve(edge);
        const double u0 = curve.FirstParameter();
        const double u1 = curve.LastParameter();
        for (int i = 0; i <= 8; ++i) {
            const double u = u0 + (u1 - u0) * (static_cast<double>(i) / 8.0);
            const gp_Pnt pt = curve.Value(u);
            const double sd = plane.signedDistance(Point3(pt));
            assert(std::abs(sd) <= tol);
        }
        ++edgeCount;
    }
    assert(edgeCount > 0);
}

void testPlaneMathAndRayIntersection()
{
    std::cout << "[1/3] Testing Plane::signedDistance, project (+/-15), toWorld3D/toLocal2D, toOcctAx2, intersectRay...\n";

    for (const auto& entry : testPlanes()) {
        const Plane& pl = entry.plane;
        const Vector3 n = pl.normal();
        const Vector3 x = pl.xAxis();
        const Vector3 y = pl.yAxis();

        // Orthonormality & right-handedness
        assert(std::abs(n.length() - 1.0) <= 1e-12);
        assert(std::abs(x.length() - 1.0) <= 1e-12);
        assert(std::abs(y.length() - 1.0) <= 1e-12);
        assert(std::abs(x.dot(y)) <= 1e-12);
        assert(std::abs(x.dot(n)) <= 1e-12);
        assert(std::abs(y.dot(n)) <= 1e-12);
        assert((x.cross(y) - n).length() <= 1e-12);

        // toOcctAx2 matches plane frame
        const gp_Ax2 ax2 = pl.toOcctAx2();
        assert(ax2.Location().Distance(pl.origin().toOcct()) <= 1e-12);
        assert(ax2.Direction().Dot(gp_Dir(n.toOcct())) >= 1.0 - 1e-12);
        assert(ax2.XDirection().Dot(gp_Dir(x.toOcct())) >= 1.0 - 1e-12);
        assert(ax2.YDirection().Dot(gp_Dir(y.toOcct())) >= 1.0 - 1e-12);

        // Round-trip toLocal2D(toWorld3D(u, v)) and +/-15 projection on both sides
        const double coords[][2] = {{0.0, 0.0}, {13.5, -7.25}, {-42.0, 19.75}};
        for (const auto& uv : coords) {
            const Point3 onPlane = pl.toWorld3D(uv[0], uv[1]);
            assert(std::abs(pl.signedDistance(onPlane)) <= 1e-9);

            const auto [uBack, vBack] = pl.toLocal2D(onPlane);
            assert(std::abs(uBack - uv[0]) <= 1e-9);
            assert(std::abs(vBack - uv[1]) <= 1e-9);

            const Point3 posSide = onPlane + n * 15.0;
            const Point3 negSide = onPlane - n * 15.0;
            assert(std::abs(pl.signedDistance(posSide) - 15.0) <= 1e-9);
            assert(std::abs(pl.signedDistance(negSide) + 15.0) <= 1e-9);
            assert(std::abs(pl.distance(posSide) - 15.0) <= 1e-9);
            assert(std::abs(pl.distance(negSide) - 15.0) <= 1e-9);

            const Point3 projPos = pl.project(posSide);
            const Point3 projNeg = pl.project(negSide);
            assert(std::abs(pl.signedDistance(projPos)) <= 1e-9);
            assert(std::abs(pl.signedDistance(projNeg)) <= 1e-9);
            assert(projPos.distanceTo(onPlane) <= 1e-9);
            assert(projNeg.distanceTo(onPlane) <= 1e-9);

            // Oblique ray intersecting at onPlane
            const Vector3 rayDir = (x * 0.4 - y * 0.3 - n * 1.2);
            const Point3 rayOrigin = onPlane - rayDir * 7.5;
            Point3 hit;
            assert(pl.intersectRay(rayOrigin, rayDir, hit));
            assert(hit.distanceTo(onPlane) <= 1e-9);
            const auto [uh, vh] = pl.toLocal2D(hit);
            assert(std::abs(uh - uv[0]) <= 1e-9);
            assert(std::abs(vh - uv[1]) <= 1e-9);
        }

        // Parallel & zero-length ray rejection
        Point3 parallelHit;
        const Point3 offPlane = pl.origin() + n * 10.0;
        assert(!pl.intersectRay(offPlane, x * 2.0 + y * 3.0, parallelHit));
        assert(!pl.intersectRay(offPlane, Vector3::zero(), parallelHit));
    }
    std::cout << "  PASS: Plane frame math verified across all 4 planes.\n";
}

void testSketchEntitiesOn3DPlanes()
{
    std::cout << "[2/3] Testing Sketch::toWire/toFace (Rectangle, Circle, Arc) on XZ, Offset Z=+25, Oblique 37 deg...\n";

    const std::vector<NamedPlane> nonXyPlanes = {
        {"XZ", Plane::XZ()},
        {"OffsetZ+25", Plane(Point3(10.0, -5.0, 25.0), Vector3::unitZ())},
        {"Oblique37", makeOblique37Plane()},
    };

    for (const auto& entry : nonXyPlanes) {
        const Plane& pl = entry.plane;

        // 2a. Rectangle 20 x 10
        {
            Sketch rectSketch(1, pl);
            auto* p1 = rectSketch.addPoint(-5.0, -2.0);
            auto* p2 = rectSketch.addPoint(15.0, -2.0);
            auto* p3 = rectSketch.addPoint(15.0, 8.0);
            auto* p4 = rectSketch.addPoint(-5.0, 8.0);
            rectSketch.addLine(p1, p2);
            rectSketch.addLine(p2, p3);
            rectSketch.addLine(p3, p4);
            rectSketch.addLine(p4, p1);

            assert(rectSketch.isClosed());
            const TopoDS_Wire wire = rectSketch.toWire();
            assert(!wire.IsNull());
            assertAllVerticesOnPlane(wire, pl, 1e-6);

            const TopoDS_Face face = rectSketch.toFace();
            assert(!face.IsNull());
            assert(BRepCheck_Analyzer(face).IsValid());
            assertAllVerticesOnPlane(face, pl, 1e-6);

            GProp_GProps props;
            BRepGProp::SurfaceProperties(face, props);
            assert(std::abs(props.Mass() - 200.0) <= 1e-4);
        }

        // 2b. Circle R = 8
        {
            Sketch circSketch(2, pl);
            circSketch.addCircle(5.0, -3.0, 8.0);

            assert(circSketch.isClosed());
            const TopoDS_Wire wire = circSketch.toWire();
            assert(!wire.IsNull());
            assertAllVerticesOnPlane(wire, pl, 1e-6);
            assertAllEdgeSamplesOnPlane(wire, pl, 1e-6);

            const TopoDS_Face face = circSketch.toFace();
            assert(!face.IsNull());
            assert(BRepCheck_Analyzer(face).IsValid());
            assertAllVerticesOnPlane(face, pl, 1e-6);

            GProp_GProps props;
            BRepGProp::SurfaceProperties(face, props);
            const double expectedArea = M_PI * 64.0;
            assert(std::abs(props.Mass() - expectedArea) <= 1e-3);
        }

        // 2c. Arc R = 10, 90 degrees (open wire + closed D-sector face check)
        {
            Sketch arcSketch(3, pl);
            auto* c = arcSketch.addPoint(2.0, 3.0);
            auto* s = arcSketch.addPoint(12.0, 3.0);
            auto* e = arcSketch.addPoint(2.0, 13.0);
            arcSketch.addArc(c, s, e);

            const TopoDS_Wire wire = arcSketch.toWire();
            assert(!wire.IsNull());
            assert(BRepCheck_Analyzer(wire).IsValid());
            assertAllVerticesOnPlane(wire, pl, 1e-6);
            assertAllEdgeSamplesOnPlane(wire, pl, 1e-6);

            // Verify every sampled point along the 90 deg arc is at distance R=10 from 3D center
            const Point3 center3D = pl.toWorld3D(2.0, 3.0);
            for (TopExp_Explorer exp(wire, TopAbs_EDGE); exp.More(); exp.Next()) {
                BRepAdaptor_Curve curve(TopoDS::Edge(exp.Current()));
                const double u0 = curve.FirstParameter();
                const double u1 = curve.LastParameter();
                for (int i = 0; i <= 8; ++i) {
                    const double u = u0 + (u1 - u0) * (static_cast<double>(i) / 8.0);
                    const Point3 pt(curve.Value(u));
                    assert(std::abs(pt.distanceTo(center3D) - 10.0) <= 1e-6);
                }
            }

            GProp_GProps lprops;
            BRepGProp::LinearProperties(wire, lprops);
            assert(std::abs(lprops.Mass() - (10.0 * M_PI * 0.5)) <= 1e-3);

            // Close the arc with its chord -> closed D-shape face on 3D plane
            arcSketch.addLine(e, s);
            assert(arcSketch.isClosed());
            const TopoDS_Face dFace = arcSketch.toFace();
            assert(!dFace.IsNull());
            assert(BRepCheck_Analyzer(dFace).IsValid());
            assertAllVerticesOnPlane(dFace, pl, 1e-6);

            GProp_GProps dProps;
            BRepGProp::SurfaceProperties(dFace, dProps);
            const double expectedSegmentArea = (M_PI * 100.0 * 0.25) - 50.0;
            assert(std::abs(dProps.Mass() - expectedSegmentArea) <= 1e-3);
        }
    }
    std::cout << "  PASS: Rectangle, Circle, and Arc wires/faces verified on all 3D planes.\n";
}

void testSolveSpaceAndExtrudeOnObliquePlane()
{
    std::cout << "[3/3] Testing SolveSpace solve -> toFace -> ExtrudeFeature (depth=10) on oblique 37 deg plane...\n";

    TubeCAD::Solver::SketchSolver probe;
    assert(probe.hasSolveSpaceBackend());

    const Plane oblique = makeOblique37Plane();
    Sketch sketch(10, oblique);

    // Perturbed rectangle vertices -> SolveSpace must converge to exact 30 x 15
    auto* p1 = sketch.addPoint(0.0, 0.0);
    auto* p2 = sketch.addPoint(24.0, 3.5);
    auto* p3 = sketch.addPoint(27.0, 19.0);
    auto* p4 = sketch.addPoint(-2.5, 11.5);

    auto* l1 = sketch.addLine(p1, p2);
    auto* l2 = sketch.addLine(p2, p3);
    auto* l3 = sketch.addLine(p3, p4);
    auto* l4 = sketch.addLine(p4, p1);

    sketch.addFixedConstraint(p1->id());
    sketch.addHorizontalConstraint(l1->id());
    sketch.addVerticalConstraint(l2->id());
    sketch.addHorizontalConstraint(l3->id());
    sketch.addVerticalConstraint(l4->id());
    sketch.addDistanceConstraint(p1->id(), p2->id(), 30.0);
    sketch.addDistanceConstraint(p2->id(), p3->id(), 15.0);

    const bool solved = sketch.solve();
    assert(solved);
    assert(sketch.degreesOfFreedom() == 0);

    const double solvedW = std::abs(p2->x() - p1->x());
    const double solvedH = std::abs(p3->y() - p2->y());
    assert(std::abs(solvedW - 30.0) <= 1e-4);
    assert(std::abs(solvedH - 15.0) <= 1e-4);

    const TopoDS_Face face = sketch.toFace();
    assert(!face.IsNull());
    assert(BRepCheck_Analyzer(face).IsValid());
    assertAllVerticesOnPlane(face, oblique, 1e-6);

    GProp_GProps faceProps;
    BRepGProp::SurfaceProperties(face, faceProps);
    assert(std::abs(faceProps.Mass() - 450.0) <= 1e-3);

    ExtrudeFeature extrude(11);
    extrude.setSketch(&sketch);
    extrude.setDepth(10.0);
    assert(extrude.recompute());
    assert(extrude.hasShape());
    assert(BRepCheck_Analyzer(extrude.shape()).IsValid());

    GProp_GProps volProps;
    BRepGProp::VolumeProperties(extrude.shape(), volProps);
    assert(std::abs(volProps.Mass() - 4500.0) <= 1e-2);

    // Every vertex of the extruded solid lies at signedDistance 0 or +10 from the oblique plane
    int bottomCount = 0;
    int topCount = 0;
    for (TopExp_Explorer exp(extrude.shape(), TopAbs_VERTEX); exp.More(); exp.Next()) {
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(exp.Current()));
        const double sd = oblique.signedDistance(Point3(p));
        if (std::abs(sd) <= 1e-5) {
            ++bottomCount;
        } else if (std::abs(sd - 10.0) <= 1e-5) {
            ++topCount;
        } else {
            assert(false && "Extruded vertex not on bottom (0) or top (+10) oblique plane");
        }
    }
    assert(bottomCount >= 4 && topCount >= 4);

    std::cout << "  PASS: Oblique SolveSpace + Extrude volume = " << volProps.Mass() << " mm^3.\n";
}

void testSlotOnObliquePlaneAndCircleRadiusSolver()
{
    std::cout << "[4/4] Testing mixed Line+Arc slot on oblique plane & SolveSpace Circle Radius constraint...\n";
    const Plane oblique = makeOblique37Plane();

    // Mixed slot (2 parallel lines added first + 2 semicircular arcs) on oblique 37 deg plane
    {
        Sketch slot(20, oblique);
        auto* p1 = slot.addPoint(0.0, 0.0);
        auto* p2 = slot.addPoint(20.0, 0.0);
        auto* p3 = slot.addPoint(20.0, 10.0);
        auto* p4 = slot.addPoint(0.0, 10.0);
        auto* cRight = slot.addPoint(20.0, 5.0);
        auto* cLeft = slot.addPoint(0.0, 5.0);

        // Intentionally add the two disconnected parallel lines before the connecting arcs
        slot.addLine(p1, p2);
        slot.addLine(p3, p4);
        slot.addArc(cRight, p2, p3);
        slot.addArc(cLeft, p4, p1);

        assert(slot.isClosed());
        const TopoDS_Wire wire = slot.toWire();
        assert(!wire.IsNull());
        assert(BRepCheck_Analyzer(wire).IsValid());

        const TopoDS_Face face = slot.toFace();
        assert(!face.IsNull());
        assert(BRepCheck_Analyzer(face).IsValid());
        assertAllVerticesOnPlane(face, oblique, 1e-6);
        assertAllEdgeSamplesOnPlane(face, oblique, 1e-6);

        GProp_GProps props;
        BRepGProp::SurfaceProperties(face, props);
        const double expectedSlotArea = 20.0 * 10.0 + M_PI * 25.0;
        assert(std::abs(props.Mass() - expectedSlotArea) <= 1e-2);
    }

    // SolveSpace Circle Radius constraint -> read-back radius & synced DOF == 0
    {
        Sketch circSk(21, oblique);
        auto* center = circSk.addPoint(5.0, -3.0);
        auto* circle = circSk.addCircle(center, 4.0);
        circSk.addFixedConstraint(center->id());
        const int cId = circSk.addRadiusConstraint(circle->id(), 12.5);
        assert(cId > 0);
        assert(circSk.solve());
        assert(circSk.degreesOfFreedom() == 0);
        assert(std::abs(circle->radius() - 12.5) <= 1e-4);

        const TopoDS_Face face = circSk.toFace();
        assert(!face.IsNull());
        GProp_GProps props;
        BRepGProp::SurfaceProperties(face, props);
        assert(std::abs(props.Mass() - (M_PI * 12.5 * 12.5)) <= 1e-2);
    }
    std::cout << "  PASS: Oblique slot wire/face & SolveSpace circle radius constraint verified.\n";
}

} // namespace

int main()
{
    testPlaneMathAndRayIntersection();
    testSketchEntitiesOn3DPlanes();
    testSolveSpaceAndExtrudeOnObliquePlane();
    testSlotOnObliquePlaneAndCircleRadiusSolver();
    std::cout << "ALL Sketch3DPlaneFrameTest CHECKS PASSED!\n";
    return 0;
}
