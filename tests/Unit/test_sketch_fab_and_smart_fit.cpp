// tests/Unit/test_sketch_fab_and_smart_fit.cpp
// Headless TDD verification for Wave 7B (B7-T2: M2-02 Fabrication 2D Tools & M2-03 Smart Fit + Project 3D).

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchProjectionAndFit.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Ax1.hxx>
#include <gp_Trsf.hxx>

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

namespace {

constexpr double kPi = 3.14159265358979323846;

using namespace TubeCAD::Geometry;
using namespace TubeCAD::Model;

Plane makeOblique37TwistedPlane()
{
    gp_Trsf rot;
    rot.SetRotation(gp_Ax1(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(1.0, 1.0, 0.0)), 37.0 * kPi / 180.0);
    const gp_Dir n = gp_Dir(0.0, 0.0, 1.0).Transformed(rot);
    const gp_Dir xRef = gp_Dir(1.0, 0.25, -0.15).Transformed(rot);
    return Plane(Point3(12.0, -8.0, 17.0), Vector3(n.X(), n.Y(), n.Z()), Vector3(xRef.X(), xRef.Y(), xRef.Z()));
}

int countUnique(const TopoDS_Shape& shape, TopAbs_ShapeEnum kind)
{
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, kind, map);
    return map.Extent();
}

double faceArea(const TopoDS_Face& face)
{
    GProp_GProps props;
    BRepGProp::SurfaceProperties(face, props);
    return std::abs(props.Mass());
}

void assertVerticesOnPlane(const TopoDS_Shape& shape, const Plane& plane, double tol)
{
    int count = 0;
    for (TopExp_Explorer exp(shape, TopAbs_VERTEX); exp.More(); exp.Next()) {
        assert(std::abs(plane.signedDistance(Point3(BRep_Tool::Pnt(TopoDS::Vertex(exp.Current()))))) <= tol);
        ++count;
    }
    assert(count > 0);
}

void testSlotPolygonAndCenterRectOblique()
{
    std::cout << "[1/6] Testing Slot, Regular Polygon & Center Rectangle on Oblique 37-deg Plane...\n";
    const Plane oblique = makeOblique37TwistedPlane();

    // 1a. Obround Slot (L=40, W=12 -> r=6), 30-deg rotated slot + outward offset (+4 mm), invalid slot
    {
        Sketch sk(1, oblique);
        const auto res = SketchFabOps::addSlot(sk, 0.0, 0.0, 40.0, 0.0, 12.0);
        assert(res.success && res.createdEntityIds.size() == 4);
        const TopoDS_Face f = sk.toFace();
        assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
        assert(std::abs(faceArea(f) - (40.0 * 12.0 + kPi * 36.0)) <= 0.1);
        assertVerticesOnPlane(f, oblique, 1e-6);

        Sketch skRot(101, oblique);
        const double ang = 30.0 * kPi / 180.0;
        assert(SketchFabOps::addSlot(skRot, 0.0, 0.0, 40.0 * std::cos(ang), 40.0 * std::sin(ang), 12.0).success);
        const auto offSlot = SketchFabOps::offsetClosedProfile2D(skRot, 0, 4.0);
        assert(offSlot.success && offSlot.createdEntityIds.size() == 4);
        const auto rotProfs = skRot.closedProfiles();
        assert(rotProfs.size() == 1 && std::abs(rotProfs[0].outerAreaMm2 - (40.0 * 20.0 + kPi * 100.0)) <= 0.15);
        assert(!SketchFabOps::addSlot(sk, 5.0, 5.0, 5.0, 5.0, 10.0).success);
    }
    // 1b. Regular Hexagon (R=20, sides=6)
    {
        Sketch sk(2, oblique);
        const auto res = SketchFabOps::addRegularPolygon(sk, 0.0, 0.0, 20.0, 6, 15.0);
        assert(res.success && res.createdEntityIds.size() == 6);
        const TopoDS_Face f = sk.toFace();
        assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
        assert(std::abs(faceArea(f) - 1.5 * std::sqrt(3.0) * 400.0) <= 0.1);
        assertVerticesOnPlane(f, oblique, 1e-6);
    }
    // 1c. Center Rectangle (50 x 30)
    {
        Sketch sk(3, oblique);
        const auto res = SketchFabOps::addCenterRectangle(sk, 5.0, -3.0, 50.0, 30.0);
        assert(res.success && res.createdEntityIds.size() == 4);
        const TopoDS_Face f = sk.toFace();
        assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
        assert(std::abs(faceArea(f) - 1500.0) <= 1e-3);
        assertVerticesOnPlane(f, oblique, 1e-6);
    }
    std::cout << "  PASS: Slot, Hexagon, and Center Rectangle valid on oblique 37-deg plane.\n";
}

void testTrimExtendAndOffset2D()
{
    std::cout << "[2/6] Testing Trim, Extend & Offset 2D (+5 mm / -3 mm / collapse reject)...\n";
    const Plane oblique = makeOblique37TwistedPlane();

    // 2a. Trim crossing tails + split middle + no-intersection removal
    {
        Sketch sk(4, oblique);
        assert(SketchFabOps::addCenterRectangle(sk, 0.0, 0.0, 40.0, 20.0).success);
        SketchLine* cross = sk.addLine(10.0, -25.0, 10.0, 25.0);
        const auto trimTop = SketchFabOps::trimLineAtPoint(sk, cross->id(), 10.0, 20.0);
        assert(trimTop.success && trimTop.createdEntityIds.size() == 1);
        const auto trimBot = SketchFabOps::trimLineAtPoint(sk, trimTop.createdEntityIds[0], 10.0, -20.0);
        assert(trimBot.success && trimBot.createdEntityIds.size() == 1);
        auto* trimmedLine = static_cast<SketchLine*>(sk.entity(trimBot.createdEntityIds[0]));
        assert(trimmedLine != nullptr);
        const double yMin = std::min(trimmedLine->startPoint()->y(), trimmedLine->endPoint()->y());
        const double yMax = std::max(trimmedLine->startPoint()->y(), trimmedLine->endPoint()->y());
        assert(std::abs(yMin + 10.0) <= 1e-5 && std::abs(yMax - 10.0) <= 1e-5 && !sk.hasSelfIntersections());
        const auto profs = sk.closedProfiles();
        assert(profs.size() == 2 && std::abs(profs[0].netAreaMm2 - 600.0) <= 1e-2 && std::abs(profs[1].netAreaMm2 - 200.0) <= 1e-2);

        SketchLine* horiz = sk.addLine(-30.0, 0.0, 30.0, 0.0);
        const auto splitMid = SketchFabOps::trimLineAtPoint(sk, horiz->id(), 0.0, 0.0);
        assert(splitMid.success && splitMid.createdEntityIds.size() == 2);

        SketchLine* stray = sk.addLine(50.0, 50.0, 70.0, 50.0);
        const auto delStray = SketchFabOps::trimLineAtPoint(sk, stray->id(), 60.0, 50.0);
        assert(delStray.success && delStray.createdEntityIds.empty() && delStray.removedEntityIds.size() == 1);
    }
    // 2b. Extend line to nearest boundary (line fromEnd=true & circle fromEnd=false)
    {
        Sketch sk(5, oblique);
        sk.addLine(25.0, -15.0, 25.0, 15.0);
        sk.addCircle(-20.0, 0.0, 8.0);
        SketchLine* stub = sk.addLine(0.0, 0.0, 12.0, 0.0);
        const auto ext = SketchFabOps::extendLineToNearestBoundary(sk, stub->id(), true);
        assert(ext.success && ext.createdEntityIds.size() == 1);
        auto* extL1 = static_cast<SketchLine*>(sk.entity(ext.createdEntityIds[0]));
        assert(extL1 && std::abs(extL1->endPoint()->x() - 25.0) <= 1e-5 && std::abs(extL1->endPoint()->y()) <= 1e-5);
        const auto extC = SketchFabOps::extendLineToNearestBoundary(sk, ext.createdEntityIds[0], false);
        assert(extC.success && extC.createdEntityIds.size() == 1);
        auto* extL2 = static_cast<SketchLine*>(sk.entity(extC.createdEntityIds[0]));
        assert(extL2 && std::abs(extL2->startPoint()->x() + 12.0) <= 1e-4);
    }
    // 2c. Offset 2D (+5 mm -> 50x30 = 1500 mm^2; -3 mm -> 34x14; -12 mm collapse rejected)
    {
        Sketch sk(6, oblique);
        const auto base = SketchFabOps::addCenterRectangle(sk, 0.0, 0.0, 40.0, 20.0);
        assert(base.success);
        const auto collapsed = SketchFabOps::offsetClosedProfile2D(sk, 0, -12.0);
        assert(!collapsed.success && collapsed.errorCode == "ERR_OFFSET_COLLAPSED");

        Sketch skIn(60, oblique);
        assert(SketchFabOps::addCenterRectangle(skIn, 0.0, 0.0, 40.0, 20.0).success);
        const auto shrunk = SketchFabOps::offsetClosedProfile2D(skIn, 0, -3.0);
        assert(shrunk.success && shrunk.createdEntityIds.size() == 4);
        assert(std::abs(skIn.closedProfiles()[0].netAreaMm2 - (800.0 - 34.0 * 14.0)) <= 1e-2);

        const auto expanded = SketchFabOps::offsetClosedProfile2D(sk, 0, 5.0);
        assert(expanded.success && expanded.createdEntityIds.size() == 4);
        const auto profs = sk.closedProfiles();
        assert(profs.size() == 1 && std::abs(profs[0].outerAreaMm2 - 1500.0) <= 1e-2);
        const TopoDS_Face f = sk.toFace();
        assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid() && countUnique(f, TopAbs_WIRE) == 2);

        for (int id : base.createdEntityIds) sk.removeEntity(id);
        const TopoDS_Face outerOnly = sk.toFace();
        assert(!outerOnly.IsNull() && BRepCheck_Analyzer(outerOnly).IsValid() && std::abs(faceArea(outerOnly) - 1500.0) <= 0.05);
    }
    std::cout << "  PASS: Trim, Extend, and Offset 2D verified.\n";
}

void testFilletAndCornerReliefMouseHole()
{
    std::cout << "[3/6] Testing Fillet 2D (R=5) & Corner Relief Mouse Hole (R=3, offset=0.5) + Extrude...\n";
    const Plane oblique = makeOblique37TwistedPlane();

    // 3a. Fillet R=5 on 60x40 rect + oversized rejection
    {
        Sketch sk(7, oblique);
        const auto rect = SketchFabOps::addCenterRectangle(sk, 30.0, 20.0, 60.0, 40.0);
        assert(rect.success);
        const auto tooBig = SketchFabOps::filletCorner2D(sk, rect.createdEntityIds[0], rect.createdEntityIds[3], 50.0);
        assert(!tooBig.success && tooBig.errorCode == "ERR_FILLET_TOO_LARGE");
        const auto fil = SketchFabOps::filletCorner2D(sk, rect.createdEntityIds[0], rect.createdEntityIds[3], 5.0);
        assert(fil.success && fil.createdEntityIds.size() == 3);
        const TopoDS_Face f = sk.toFace();
        assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
        assert(std::abs(faceArea(f) - (2400.0 - (25.0 - 0.25 * kPi * 25.0))) <= 0.05);
    }
    // 3b. Corner Relief ("Mouse Hole", R=3, offset=0.5) on 90-deg corner + Extrude(depth=5)
    {
        Sketch sk(8, oblique);
        const auto rect = SketchFabOps::addCenterRectangle(sk, 30.0, 20.0, 60.0, 40.0);
        const auto relief = SketchFabOps::addCornerReliefMouseHole(sk, rect.createdEntityIds[0], rect.createdEntityIds[3], 3.0, 0.5);
        assert(relief.success && relief.createdEntityIds.size() == 3);

        const double R = 3.0, d = 0.5 / std::sqrt(2.0);
        const double s = -d + std::sqrt(R * R - d * d);
        const double a1 = std::atan2(d, s + d);
        const double sweep = 2.0 * kPi - (0.5 * kPi - 2.0 * a1);
        const double expectedArea = 2400.0 + 0.5 * R * R * (sweep - std::sin(sweep)) - 0.5 * s * s;

        const TopoDS_Face f = sk.toFace();
        assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
        const double actualArea = faceArea(f);
        assert(actualArea > 2400.0 + 20.0 && std::abs(actualArea - expectedArea) <= 0.05);

        ExtrudeFeature extrude(80);
        extrude.setSketch(&sk);
        extrude.setDepth(5.0);
        assert(extrude.recompute() && extrude.hasShape() && BRepCheck_Analyzer(extrude.shape()).IsValid());
        assert(countUnique(extrude.shape(), TopAbs_SOLID) == 1);
        GProp_GProps volProps;
        BRepGProp::VolumeProperties(extrude.shape(), volProps);
        assert(std::abs(std::abs(volProps.Mass()) - expectedArea * 5.0) <= 0.5);
    }
    // 3c. Concave internal 90-deg L-bracket corner relief (R=3, offset=0.0)
    {
        Sketch sk(9, oblique);
        auto* p0 = sk.addPoint(0, 0); auto* p1 = sk.addPoint(60, 0); auto* p2 = sk.addPoint(60, 20);
        auto* p3 = sk.addPoint(30, 20); auto* p4 = sk.addPoint(30, 40); auto* p5 = sk.addPoint(0, 40);
        sk.addLine(p0, p1); sk.addLine(p1, p2);
        auto* lIn1 = sk.addLine(p2, p3); auto* lIn2 = sk.addLine(p3, p4);
        sk.addLine(p4, p5); sk.addLine(p5, p0);
        assert(SketchFabOps::addCornerReliefMouseHole(sk, lIn1->id(), lIn2->id(), 3.0, 0.0).success);
        const TopoDS_Face f = sk.toFace();
        assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
        assert(std::abs(faceArea(f) - (1800.0 - 0.75 * kPi * 9.0)) <= 0.05);
    }
    std::cout << "  PASS: Fillet 2D & Mouse Hole Corner Relief (convex + concave + Extrude) verified.\n";
}

void testMirrorAndPatterns2D()
{
    std::cout << "[4/6] Testing Mirror 2D (with Arc handedness) & Circular/Linear Patterns...\n";
    const Plane oblique = makeOblique37TwistedPlane();

    // 4a. Mirror right half of filleted plate across Y-axis (verifying reflected arc stays valid CCW)
    {
        Sketch sk(10, oblique);
        auto* pB0 = sk.addPoint(0, 0); auto* pB1 = sk.addPoint(20, 0); auto* pAE = sk.addPoint(25, 5);
        auto* pAC = sk.addPoint(20, 5); auto* pT1 = sk.addPoint(25, 30); auto* pT0 = sk.addPoint(0, 30);
        auto* l1 = sk.addLine(pB0, pB1); auto* a1 = sk.addArc(pAC, pB1, pAE);
        auto* l2 = sk.addLine(pAE, pT1); auto* l3 = sk.addLine(pT1, pT0);

        const auto mir = SketchFabOps::mirrorEntities2D(
            sk, {l1->id(), a1->id(), l2->id(), l3->id()}, Eigen::Vector2d(0, 0), Eigen::Vector2d(0, 1), true);
        assert(mir.success && mir.createdEntityIds.size() == 4);
        auto* mirArc = static_cast<SketchArc*>(sk.entity(mir.createdEntityIds[1]));
        assert(mirArc && mirArc->type() == SketchEntityType::Arc && std::abs(mirArc->sweepAngle() - 0.5 * kPi) <= 1e-6);

        const TopoDS_Face f = sk.toFace();
        assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
        const double halfArea = 25.0 * 30.0 - (25.0 - 0.25 * kPi * 25.0);
        assert(std::abs(faceArea(f) - 2.0 * halfArea) <= 0.1);
    }
    // 4b. Circular Pattern (4x R=4 bolt holes around PCD 60 inside OD 100 flange -> 5 wires!)
    {
        Sketch sk(11, oblique);
        sk.addCircle(0.0, 0.0, 50.0);
        SketchCircle* bolt = sk.addCircle(30.0, 0.0, 4.0);
        const auto pat = SketchFabOps::circularPattern2D(sk, {bolt->id()}, Eigen::Vector2d(0, 0), 4, 360.0);
        assert(pat.success && pat.createdEntityIds.size() == 3);
        const TopoDS_Face f = sk.toFace();
        assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid() && countUnique(f, TopAbs_WIRE) == 5);
        assert(std::abs(faceArea(f) - kPi * (2500.0 - 64.0)) <= 0.2);
    }
    // 4c. Linear Pattern (3x holes) & Mirror copy=false move
    {
        Sketch sk(12, oblique);
        SketchCircle* hole = sk.addCircle(0.0, 0.0, 3.0);
        const auto lin = SketchFabOps::linearPattern2D(sk, {hole->id()}, Eigen::Vector2d(20.0, 0.0), 3);
        assert(lin.success && lin.createdEntityIds.size() == 2 && sk.circles().size() == 3);
        const auto moved = SketchFabOps::mirrorEntities2D(sk, {hole->id()}, {0, -10}, {0, 10}, false);
        assert(moved.success && moved.createdEntityIds.size() == 1 && moved.removedEntityIds.size() == 1);
        assert(sk.circles().size() == 3);
    }
    std::cout << "  PASS: Mirror 2D (CCW arc), Circular Pattern (5 wires), and Linear Pattern verified.\n";
}

void testSmartFitPolyline()
{
    std::cout << "[5/6] Testing Smart Fit-Segment (Spec 10 §1.5 — noisy lines + R=25 arc + R=18 circle)...\n";
    const Plane oblique = makeOblique37TwistedPlane();
    auto detNoise = [](int idx) { return 0.02 * std::sin(1.73 * static_cast<double>(idx) + 0.4); };

    // 5a. Open noisy polyline: Straight (40mm) -> Tangent 90-deg R=25 arc -> Straight (40mm)
    {
        std::vector<Eigen::Vector2d> poly;
        int idx = 0;
        for (int i = 0; i <= 40; ++i) poly.emplace_back(static_cast<double>(i), detNoise(idx++));
        for (int i = 1; i <= 45; ++i) {
            const double ang = -0.5 * kPi + (0.5 * kPi) * (static_cast<double>(i) / 45.0);
            const double r = 25.0 + detNoise(idx++);
            poly.emplace_back(40.0 + r * std::cos(ang), 25.0 + r * std::sin(ang));
        }
        for (int i = 1; i <= 40; ++i) poly.emplace_back(65.0 + detNoise(idx++), 25.0 + static_cast<double>(i));

        Sketch sk(13, oblique);
        const auto fit = SketchProjectionAndFit::smartFitPolylineToSketch(sk, poly, false);
        assert(fit.success && fit.lineCount == 2 && fit.arcCount == 1 && fit.circleCount == 0);
        assert(fit.maxRmsMm <= 0.05 && sk.arcs().size() == 1 && std::abs(sk.arcs()[0]->radius() - 25.0) <= 0.15);
    }
    // 5b. Closed noisy filleted bracket (4 lines + 1 R=25 arc -> valid closed face!)
    {
        std::vector<Eigen::Vector2d> poly;
        int idx = 0;
        for (int i = 0; i < 40; ++i) poly.emplace_back(static_cast<double>(i), detNoise(idx++));
        for (int i = 0; i < 45; ++i) {
            const double ang = -0.5 * kPi + (0.5 * kPi) * (static_cast<double>(i) / 45.0);
            const double r = 25.0 + detNoise(idx++);
            poly.emplace_back(40.0 + r * std::cos(ang), 25.0 + r * std::sin(ang));
        }
        for (int i = 0; i < 40; ++i) poly.emplace_back(65.0 + detNoise(idx++), 25.0 + static_cast<double>(i));
        for (int i = 0; i < 65; ++i) poly.emplace_back(65.0 - static_cast<double>(i), 65.0 + detNoise(idx++));
        for (int i = 0; i < 65; ++i) poly.emplace_back(detNoise(idx++), 65.0 - static_cast<double>(i));

        Sketch sk(14, oblique);
        const auto fit = SketchProjectionAndFit::smartFitPolylineToSketch(sk, poly, true);
        assert(fit.success && fit.lineCount == 4 && fit.arcCount == 1 && fit.maxRmsMm <= 0.05);
        assert(std::abs(sk.arcs()[0]->radius() - 25.0) <= 0.15);
        const TopoDS_Face f = sk.toFace();
        assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
    }
    // 5c. Full closed noisy circle (R=18 mm, center=(12, -7))
    {
        std::vector<Eigen::Vector2d> poly;
        for (int i = 0; i < 72; ++i) {
            const double ang = 2.0 * kPi * (static_cast<double>(i) / 72.0);
            const double r = 18.0 + detNoise(i);
            poly.emplace_back(12.0 + r * std::cos(ang), -7.0 + r * std::sin(ang));
        }
        Sketch sk(15, oblique);
        const auto fit = SketchProjectionAndFit::smartFitPolylineToSketch(sk, poly, true);
        assert(fit.success && fit.circleCount == 1 && fit.lineCount == 0 && fit.arcCount == 0 && fit.maxRmsMm <= 0.05);
        assert(sk.circles().size() == 1 && std::abs(sk.circles()[0]->radius() - 18.0) <= 0.1);
        assert(std::hypot(sk.circles()[0]->center()->x() - 12.0, sk.circles()[0]->center()->y() + 7.0) <= 0.1);
    }
    // 5d. Smooth closed obround slot (zero sharp corners, start mid-line -> wrap-around merge!)
    {
        std::vector<Eigen::Vector2d> poly;
        int idx = 0;
        for (int i = 20; i < 40; ++i) poly.emplace_back(static_cast<double>(i), -10.0 + detNoise(idx++));
        for (int i = 0; i < 45; ++i) {
            const double a = -0.5 * kPi + kPi * (static_cast<double>(i) / 45.0);
            const double r = 10.0 + detNoise(idx++);
            poly.emplace_back(40.0 + r * std::cos(a), r * std::sin(a));
        }
        for (int i = 0; i < 40; ++i) poly.emplace_back(40.0 - static_cast<double>(i), 10.0 + detNoise(idx++));
        for (int i = 0; i < 45; ++i) {
            const double a = 0.5 * kPi + kPi * (static_cast<double>(i) / 45.0);
            const double r = 10.0 + detNoise(idx++);
            poly.emplace_back(r * std::cos(a), r * std::sin(a));
        }
        for (int i = 0; i < 20; ++i) poly.emplace_back(static_cast<double>(i), -10.0 + detNoise(idx++));

        Sketch sk(150, oblique);
        const auto fit = SketchProjectionAndFit::smartFitPolylineToSketch(sk, poly, true);
        assert(fit.success && fit.lineCount == 2 && fit.arcCount == 2 && fit.maxRmsMm <= 0.05);
        const TopoDS_Face f = sk.toFace();
        assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
    }
    // 5e. Degenerate <= 2-segment closed polylines -> NEVER emit v0 == v1 or zero-length entities!
    {
        Sketch skCollinear(151, oblique);
        const std::vector<Eigen::Vector2d> collinear = {{0.0, 0.0}, {10.0, 0.0}, {20.0, 0.0}};
        const auto failFit = SketchProjectionAndFit::smartFitPolylineToSketch(skCollinear, collinear, true);
        assert(!failFit.success && failFit.errorCode == "ERR_FIT_FAILED" && skCollinear.entities().empty());

        // Force 1-segment closed chain (no sharp corners) -> must still fail cleanly with 0 entities
        SmartFitOptions noSplitOpts;
        noSplitOpts.cornerAngleDeg = 180.0;
        const auto singleFit = SketchProjectionAndFit::smartFitPolylineToSketch(skCollinear, collinear, true, noSplitOpts);
        assert(!singleFit.success && singleFit.errorCode == "ERR_FIT_FAILED" && skCollinear.entities().empty());

        Sketch skTwoSeg(152, oblique);
        const std::vector<Eigen::Vector2d> backAndForth = {
            {0.0, 0.0}, {5.0, 0.0}, {10.0, 0.0}, {20.0, 0.0}, {10.0, 0.0}, {5.0, 0.0}};
        const auto twoFit = SketchProjectionAndFit::smartFitPolylineToSketch(skTwoSeg, backAndForth, true);
        assert(!twoFit.success && twoFit.errorCode == "ERR_FIT_FAILED" && skTwoSeg.entities().empty());

        // Valid 2-segment closed D-shape (1 straight chord + 1 R=15 semicircle) -> valid closed face, v0 != v1
        std::vector<Eigen::Vector2d> dShape;
        for (int i = 0; i < 30; ++i) dShape.emplace_back(-15.0 + static_cast<double>(i), 0.0);
        for (int i = 0; i < 45; ++i) {
            const double a = kPi * (static_cast<double>(i) / 45.0);
            dShape.emplace_back(15.0 * std::cos(a), 15.0 * std::sin(a));
        }
        Sketch skD(153, oblique);
        const auto dFit = SketchProjectionAndFit::smartFitPolylineToSketch(skD, dShape, true);
        assert(dFit.success && dFit.lineCount == 1 && dFit.arcCount == 1);
        for (const SketchLine* l : skD.lines()) assert(l->startPoint() != l->endPoint());
        for (const SketchArc* a : skD.arcs()) assert(a->startPoint() != a->endPoint());
        const TopoDS_Face dFace = skD.toFace();
        assert(!dFace.IsNull() && BRepCheck_Analyzer(dFace).IsValid());
    }
    std::cout << "  PASS: Smart Fit recovered noisy lines, R=25 arc, closed bracket, slot, circle & degenerate guards.\n";
}

void testProject3DSolidAndDatumOntoObliquePlane()
{
    std::cout << "[6/6] Testing Project 3D Solid & Datum onto Oblique 37-deg Plane...\n";
    const Plane oblique = makeOblique37TwistedPlane();

    const Plane srcPlane(oblique.origin() + oblique.normal() * 15.0, oblique.normal(), oblique.xAxis());
    Sketch srcSketch(16, srcPlane);
    assert(SketchFabOps::addCenterRectangle(srcSketch, 0.0, 0.0, 60.0, 40.0).success);
    srcSketch.addCircle(10.0, -5.0, 8.0);
    ExtrudeFeature extrude(160);
    extrude.setSketch(&srcSketch);
    extrude.setDepth(12.0);
    assert(extrude.recompute() && extrude.hasShape());

    Sketch target(17, oblique);
    const auto projRes = SketchProjectionAndFit::project3DShapeToSketch(target, extrude.shape(), true);
    assert(projRes.success && target.circles().size() == 1 && target.lines().size() == 4);
    for (int id : projRes.createdEntityIds) assert(target.entity(id)->isConstruction());
    assert(std::abs(target.circles()[0]->radius() - 8.0) <= 1e-5);
    assert(std::hypot(target.circles()[0]->center()->x() - 10.0, target.circles()[0]->center()->y() + 5.0) <= 1e-5);
    for (SketchLine* l : target.lines()) {
        for (SketchPoint* pt : {l->startPoint(), l->endPoint()}) {
            assert(std::abs(std::abs(pt->x()) - 30.0) <= 1e-5 && std::abs(std::abs(pt->y()) - 20.0) <= 1e-5);
        }
    }

    const TopoDS_Shape worldBox = BRepPrimAPI_MakeBox(gp_Pnt(5.0, 10.0, -4.0), 20.0, 15.0, 10.0).Shape();
    Sketch worldTarget(18, oblique);
    assert(SketchProjectionAndFit::project3DShapeToSketch(worldTarget, worldBox, true).success && worldTarget.lines().size() >= 6);
    std::vector<Eigen::Vector2d> analyticCorners;
    for (double x : {5.0, 25.0}) for (double y : {10.0, 25.0}) for (double z : {-4.0, 6.0}) {
        const auto [u, v] = oblique.toLocal2D(Point3(x, y, z));
        analyticCorners.emplace_back(u, v);
    }
    for (SketchLine* l : worldTarget.lines()) {
        for (SketchPoint* pt : {l->startPoint(), l->endPoint()}) {
            double best = 1e9;
            for (const auto& ac : analyticCorners) best = std::min(best, std::hypot(pt->x() - ac.x(), pt->y() - ac.y()));
            assert(best <= 1e-5);
        }
    }

    const Eigen::Vector3d datumPt(20.0, 5.0, 30.0), datumAxis(1.0, 2.0, -0.5);
    const auto datumRes = SketchProjectionAndFit::project3DPointsOrAxisToSketch(target, datumPt, datumAxis, 40.0, true);
    assert(datumRes.success && datumRes.createdEntityIds.size() == 2);
    const auto [expU, expV] = oblique.toLocal2D(Point3(datumPt.x(), datumPt.y(), datumPt.z()));
    auto* projPt = static_cast<SketchPoint*>(target.entity(datumRes.createdEntityIds[0]));
    auto* projAxis = static_cast<SketchLine*>(target.entity(datumRes.createdEntityIds[1]));
    assert(projPt && projAxis && projPt->isConstruction() && projAxis->isConstruction());
    assert(std::hypot(projPt->x() - expU, projPt->y() - expV) <= 1e-6);

    const Eigen::Vector3d dUnit = datumAxis.normalized();
    const Vector3 uAx = oblique.xAxis(), vAx = oblique.yAxis();
    const Eigen::Vector2d expDir = Eigen::Vector2d(
        dUnit.x() * uAx.x() + dUnit.y() * uAx.y() + dUnit.z() * uAx.z(),
        dUnit.x() * vAx.x() + dUnit.y() * vAx.y() + dUnit.z() * vAx.z()).normalized();
    const Eigen::Vector2d gotVec(projAxis->endPoint()->x() - projAxis->startPoint()->x(),
                                 projAxis->endPoint()->y() - projAxis->startPoint()->y());
    assert(std::abs(gotVec.norm() - 80.0) <= 1e-5 && std::abs(gotVec.normalized().dot(expDir) - 1.0) <= 1e-6);

    // Invalid zero or plane-normal axis MUST fail cleanly with 0 orphan points left in sketch!
    {
        Sketch emptySk(19, oblique);
        const auto zeroAx = SketchProjectionAndFit::project3DPointsOrAxisToSketch(
            emptySk, Eigen::Vector3d(5.0, 6.0, 7.0), Eigen::Vector3d::Zero(), 40.0, true);
        assert(!zeroAx.success && zeroAx.errorCode == "ERR_INVALID_AXIS");
        assert(emptySk.entities().empty() && emptySk.points().empty());

        const Vector3 n = oblique.normal();
        const auto normAx = SketchProjectionAndFit::project3DPointsOrAxisToSketch(
            emptySk, Eigen::Vector3d(5.0, 6.0, 7.0), Eigen::Vector3d(n.x(), n.y(), n.z()), 40.0, true);
        assert(!normAx.success && normAx.errorCode == "ERR_INVALID_AXIS");
        assert(emptySk.entities().empty() && emptySk.points().empty());

        const auto ptOnly = SketchProjectionAndFit::project3DPointsOrAxisToSketch(
            emptySk, Eigen::Vector3d(5.0, 6.0, 7.0), std::nullopt, 40.0, true);
        assert(ptOnly.success && emptySk.points().size() == 1 && emptySk.lines().empty());
    }
    std::cout << "  PASS: Project 3D Solid & Datum onto oblique 37-deg plane matched <= 1e-5 mm (0 orphan pts on invalid axis).\n";
}

} // namespace

int main()
{
    testSlotPolygonAndCenterRectOblique();
    testTrimExtendAndOffset2D();
    testFilletAndCornerReliefMouseHole();
    testMirrorAndPatterns2D();
    testSmartFitPolyline();
    testProject3DSolidAndDatumOntoObliquePlane();
    std::cout << "ALL SketchFabAndSmartFitTest CHECKS PASSED!\n";
    return 0;
}
