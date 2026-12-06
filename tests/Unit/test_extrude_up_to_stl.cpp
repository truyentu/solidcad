// tests/Unit/test_extrude_up_to_stl.cpp
#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeUpToStl.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanTransform.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomLProp_SLProps.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopAbs_State.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Vec.hxx>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>

namespace {

using namespace TubeCAD;

constexpr double kPi = 3.14159265358979323846;

void appendTriangle(std::vector<float>& verts,
                    std::vector<float>& normals,
                    const Eigen::Vector3d& a,
                    const Eigen::Vector3d& b,
                    const Eigen::Vector3d& c)
{
    const Eigen::Vector3d n = (b - a).cross(c - a).normalized();
    const Eigen::Vector3d pts[3] = {a, b, c};
    for (const auto& p : pts) {
        verts.push_back(static_cast<float>(p.x()));
        verts.push_back(static_cast<float>(p.y()));
        verts.push_back(static_cast<float>(p.z()));
    }
    normals.push_back(static_cast<float>(n.x()));
    normals.push_back(static_cast<float>(n.y()));
    normals.push_back(static_cast<float>(n.z()));
}

Model::StlExtrudeTarget buildSurfaceTarget(
    double xMin, double xMax,
    double yMin, double yMax,
    int nx, int ny,
    const std::function<double(double, double)>& evalZ,
    const std::function<bool(double, double)>& keepCell = nullptr,
    const Scan::ScanTransform& transform = Scan::ScanTransform{})
{
    std::vector<float> verts;
    std::vector<float> normals;
    verts.reserve(static_cast<size_t>(nx * ny) * 18ULL);
    normals.reserve(static_cast<size_t>(nx * ny) * 6ULL);

    const double dx = (xMax - xMin) / static_cast<double>(nx);
    const double dy = (yMax - yMin) / static_cast<double>(ny);

    auto toRaw = [&](double x, double y, double z) {
        return transform.worldToRaw(Eigen::Vector3d(x, y, z));
    };

    for (int ix = 0; ix < nx; ++ix) {
        const double x0 = xMin + ix * dx;
        const double x1 = x0 + dx;
        const double xc = 0.5 * (x0 + x1);
        for (int iy = 0; iy < ny; ++iy) {
            const double y0 = yMin + iy * dy;
            const double y1 = y0 + dy;
            const double yc = 0.5 * (y0 + y1);
            if (keepCell && !keepCell(xc, yc)) continue;

            const Eigen::Vector3d p00 = toRaw(x0, y0, evalZ(x0, y0));
            const Eigen::Vector3d p10 = toRaw(x1, y0, evalZ(x1, y0));
            const Eigen::Vector3d p11 = toRaw(x1, y1, evalZ(x1, y1));
            const Eigen::Vector3d p01 = toRaw(x0, y1, evalZ(x0, y1));
            appendTriangle(verts, normals, p00, p10, p11);
            appendTriangle(verts, normals, p00, p11, p01);
        }
    }

    auto rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    assert(rawMesh && !rawMesh->empty());
    auto bvh = Scan::ScanBvh::build(rawMesh);
    assert(bvh && !bvh->empty());

    Model::StlExtrudeTarget target;
    target.rawMesh = rawMesh;
    target.bvh = bvh;
    target.transform = transform;
    return target;
}

void addCenteredSquare(Model::Sketch& sketch, double sideMm)
{
    const double h = 0.5 * sideMm;
    auto* p1 = sketch.addPoint(-h, -h);
    auto* p2 = sketch.addPoint(h, -h);
    auto* p3 = sketch.addPoint(h, h);
    auto* p4 = sketch.addPoint(-h, h);
    sketch.addLine(p1, p2);
    sketch.addLine(p2, p3);
    sketch.addLine(p3, p4);
    sketch.addLine(p4, p1);
}

void verifyEndCapClearance(const TopoDS_Shape& solid,
                           const std::function<double(double, double)>& evalStlZ,
                           double expectedGapMm,
                           double toleranceMm,
                           const char* label)
{
    assert(!solid.IsNull());
    assert(BRepCheck_Analyzer(solid).IsValid() == Standard_True);

    GProp_GProps volProps;
    BRepGProp::VolumeProperties(solid, volProps);
    assert(std::abs(volProps.Mass()) > 100.0);

    int sampleCount = 0;
    double minClear = std::numeric_limits<double>::infinity();
    double maxClear = -std::numeric_limits<double>::infinity();
    double maxAbsErr = 0.0;

    for (TopExp_Explorer fExp(solid, TopAbs_FACE); fExp.More(); fExp.Next()) {
        const TopoDS_Face face = TopoDS::Face(fExp.Current());
        GProp_GProps fProps;
        BRepGProp::SurfaceProperties(face, fProps);
        const gp_Pnt com = fProps.CentreOfMass();
        if (com.Z() < 1.0) continue; // Skip base cap on z = 0

        BRepAdaptor_Surface surf(face);
        double u1 = 0.0, u2 = 0.0, v1 = 0.0, v2 = 0.0;
        BRepTools::UVBounds(face, u1, u2, v1, v2);
        const double um = 0.5 * (u1 + u2), vm = 0.5 * (v1 + v2);
        GeomLProp_SLProps slProps(surf.Surface().Surface(), um, vm, 1, 1e-6);
        if (!slProps.IsNormalDefined()) continue;
        const gp_Dir n = slProps.Normal();
        if (std::abs(n.Z()) < 0.35) continue; // Skip vertical side walls

        BRepTopAdaptor_FClass2d fclass(face, 1e-4);
        constexpr int kSamples = 9;
        for (int iu = 0; iu < kSamples; ++iu) {
            const double u = u1 + (u2 - u1) * (static_cast<double>(iu) + 0.5) / kSamples;
            for (int iv = 0; iv < kSamples; ++iv) {
                const double v = v1 + (v2 - v1) * (static_cast<double>(iv) + 0.5) / kSamples;
                const TopAbs_State st = fclass.Perform(gp_Pnt2d(u, v));
                if (st != TopAbs_IN && st != TopAbs_ON) continue;

                const gp_Pnt p = surf.Value(u, v);
                const double clearance = evalStlZ(p.X(), p.Y()) - p.Z();
                minClear = std::min(minClear, clearance);
                maxClear = std::max(maxClear, clearance);
                maxAbsErr = std::max(maxAbsErr, std::abs(clearance - expectedGapMm));
                ++sampleCount;
            }
        }
    }

    std::cout << "  [" << label << "] samples=" << sampleCount
              << " clearance=[" << minClear << ", " << maxClear << "] mm"
              << " maxErr=" << maxAbsErr << " mm" << std::endl;

    assert(sampleCount >= 20);
    assert(maxAbsErr <= toleranceMm);
}

void testTiltedPlaneUpToStl()
{
    std::cout << "[Test 1] Tilted 25 deg plane STL + 40x40 square + gap=1.5 mm..." << std::endl;
    const double slope = std::tan(25.0 * kPi / 180.0);
    auto evalZ = [slope](double x, double /*y*/) { return 35.0 + slope * x; };
    const auto target = buildSurfaceTarget(-40.0, 40.0, -40.0, 40.0, 40, 40, evalZ);

    Model::Sketch sketch(1, Geometry::Plane::XY());
    addCenteredSquare(sketch, 40.0);
    assert(sketch.isClosed());

    Model::ExtrudeFeature ext(2);
    ext.setSketch(&sketch);
    ext.setDirectionMode(Model::ExtrudeDirection::UpToStl);
    ext.setWeldOffsetGap(1.5);
    ext.setStlTarget(target);
    assert(ext.recompute());
    assert(ext.hasShape());
    assert(ext.warningCode().isEmpty());

    verifyEndCapClearance(ext.shape(), evalZ, 1.5, 0.15, "TiltedPlane25deg");
}

void testCurvedCylinderUpToStl()
{
    std::cout << "[Test 2] Curved cylinder R=80 mm STL + 30x30 square + gap=1.5 mm..." << std::endl;
    constexpr double kR = 80.0;
    auto evalZ = [](double x, double /*y*/) {
        const double clamped = std::clamp(x, -kR + 1.0, kR - 1.0);
        return 30.0 + (kR - std::sqrt(kR * kR - clamped * clamped));
    };
    const auto target = buildSurfaceTarget(-35.0, 35.0, -35.0, 35.0, 56, 40, evalZ);

    Model::Sketch sketch(3, Geometry::Plane::XY());
    addCenteredSquare(sketch, 30.0);
    assert(sketch.isClosed());

    Model::ExtrudeFeature ext(4);
    ext.setSketch(&sketch);
    ext.setDirectionMode(Model::ExtrudeDirection::UpToStl);
    ext.setWeldOffsetGap(1.5);
    ext.setStlTarget(target);
    assert(ext.recompute());
    assert(ext.hasShape());
    assert(ext.warningCode().isEmpty());

    verifyEndCapClearance(ext.shape(), evalZ, 1.5, 0.15, "CurvedCylinderR80");
}

void testLocalScanHoleIdw()
{
    std::cout << "[Test 3] Tilted 25 deg STL with 20% missing center hole (IDW interpolation)..." << std::endl;
    const double slope = std::tan(25.0 * kPi / 180.0);
    auto evalZ = [slope](double x, double /*y*/) { return 35.0 + slope * x; };
    auto keepOutsideHole = [](double x, double y) {
        return !(std::abs(x) < 9.2 && std::abs(y) < 9.2); // ~21% area hole inside 40x40 footprint
    };
    const auto target = buildSurfaceTarget(-40.0, 40.0, -40.0, 40.0, 44, 44, evalZ, keepOutsideHole);

    Model::Sketch sketch(5, Geometry::Plane::XY());
    addCenteredSquare(sketch, 40.0);
    assert(sketch.isClosed());

    const TopoDS_Face face = sketch.toFace();
    const Model::UpToStlResult res = Model::buildExtrudeUpToStl(
        face, sketch.plane(), false, 1.5, target, 27);
    std::cout << "  [ScanHoleIDW] missRatio=" << res.missRatio
              << " warning=" << res.warningCode.toStdString() << std::endl;
    assert(res.success);
    assert(res.missRatio > 0.15 && res.missRatio <= 0.60);
    assert(res.warningCode == QStringLiteral("WARN_STL_HOLE_INTERPOLATED"));

    verifyEndCapClearance(res.solid, evalZ, 1.5, 0.15, "LocalScanHoleIDW");
}

void testNegativeCases()
{
    std::cout << "[Test 4] Negative cases (flipped ray, >70% missing support, gap > clearance)..." << std::endl;
    const double slope = std::tan(25.0 * kPi / 180.0);
    auto evalZ = [slope](double x, double /*y*/) { return 35.0 + slope * x; };
    const auto fullTarget = buildSurfaceTarget(-40.0, 40.0, -40.0, 40.0, 32, 32, evalZ);

    Model::Sketch sketch(6, Geometry::Plane::XY());
    addCenteredSquare(sketch, 40.0);
    const TopoDS_Face face = sketch.toFace();
    assert(!face.IsNull());

    // 4a. Flipped direction away from STL -> ERR_NO_STL_INTERSECTION
    const auto noHitRes = Model::buildExtrudeUpToStl(face, sketch.plane(), true, 1.5, fullTarget);
    assert(!noHitRes.success);
    assert(noHitRes.errorCode == QStringLiteral("ERR_NO_STL_INTERSECTION"));

    // 4b. STL missing >70% of 40x40 footprint -> ERR_INSUFFICIENT_STL_SUPPORT
    auto sparseKeep = [](double x, double /*y*/) { return x >= 12.0; }; // Only 20% of [-20, 20]
    const auto sparseTarget = buildSurfaceTarget(-40.0, 40.0, -40.0, 40.0, 40, 40, evalZ, sparseKeep);
    const auto sparseRes = Model::buildExtrudeUpToStl(face, sketch.plane(), false, 1.5, sparseTarget);
    std::cout << "  [SparseSTL] missRatio=" << sparseRes.missRatio
              << " error=" << sparseRes.errorCode.toStdString() << std::endl;
    assert(!sparseRes.success);
    assert(sparseRes.missRatio > 0.60);
    assert(sparseRes.errorCode == QStringLiteral("ERR_INSUFFICIENT_STL_SUPPORT"));

    // 4c. Weld gap exceeds minimum clearance -> ERR_GAP_EXCEEDS_CLEARANCE
    const auto gapTooBigRes = Model::buildExtrudeUpToStl(face, sketch.plane(), false, 40.0, fullTarget);
    assert(!gapTooBigRes.success);
    assert(gapTooBigRes.errorCode == QStringLiteral("ERR_GAP_EXCEEDS_CLEARANCE"));
}

void testScaledAndRotatedScanTransform()
{
    std::cout << "[Test 5] Metric scale=1000.0 + rotated 3-2-1 ScanTransform..." << std::endl;
    const double slope = std::tan(25.0 * kPi / 180.0);
    auto evalZ = [slope](double x, double /*y*/) { return 35.0 + slope * x; };

    Scan::ScanTransform xform;
    xform.scale = 1000.0; // Raw STL stored in meters, transformed to mm
    const Eigen::AngleAxisd rot(33.0 * kPi / 180.0, Eigen::Vector3d(1.0, 2.0, 1.0).normalized());
    xform.alignmentMatrix = Eigen::Matrix4d::Identity();
    xform.alignmentMatrix.block<3, 3>(0, 0) = rot.toRotationMatrix();
    xform.alignmentMatrix.block<3, 1>(0, 3) = Eigen::Vector3d(120.0, -45.0, 80.0);

    const auto target = buildSurfaceTarget(-40.0, 40.0, -40.0, 40.0, 40, 40, evalZ, nullptr, xform);

    Model::Sketch sketch(7, Geometry::Plane::XY());
    addCenteredSquare(sketch, 40.0);
    Model::ExtrudeFeature ext(8);
    ext.setSketch(&sketch);
    ext.setDirectionMode(Model::ExtrudeDirection::UpToStl);
    ext.setWeldOffsetGap(1.5);
    ext.setStlTarget(target);
    assert(ext.recompute());
    assert(ext.hasShape());
    assert(ext.warningCode().isEmpty());

    verifyEndCapClearance(ext.shape(), evalZ, 1.5, 0.15, "ScaledRotatedTransform");
}

void testOblique3DPlaneFlippedUpToStl()
{
    std::cout << "[Test 6] Oblique 3D sketch plane + flipDirection=true + gap=1.5 mm..." << std::endl;
    const Eigen::AngleAxisd rot(30.0 * kPi / 180.0, Eigen::Vector3d(1.0, 1.0, 0.0).normalized());
    const Eigen::Vector3d nVec = (rot * Eigen::Vector3d::UnitZ()).normalized();
    const Eigen::AngleAxisd twist(18.0 * kPi / 180.0, nVec);
    const Eigen::Vector3d xVec = (twist * (rot * Eigen::Vector3d::UnitX())).normalized();
    const Eigen::Vector3d origin(15.0, -10.0, 40.0);

    const Geometry::Plane obliquePlane(
        Geometry::Point3(origin.x(), origin.y(), origin.z()),
        Geometry::Vector3(nVec.x(), nVec.y(), nVec.z()),
        Geometry::Vector3(xVec.x(), xVec.y(), xVec.z()));

    // Place a tilted STL surface on the -normal side (depth along -normal = 32 + 0.25*u - 0.15*v)
    auto evalDepth = [](double u, double v) { return 32.0 + 0.25 * u - 0.15 * v; };
    const Eigen::Vector3d dHat = -nVec; // flipped extrusion direction

    std::vector<float> verts, normals;
    constexpr int nx = 36, ny = 36;
    const double uMin = -40.0, uMax = 40.0, vMin = -40.0, vMax = 40.0;
    const double du = (uMax - uMin) / nx, dv = (vMax - vMin) / ny;
    auto surfacePt = [&](double u, double v) {
        const Geometry::Point3 bp = obliquePlane.toWorld3D(u, v);
        return Eigen::Vector3d(bp.x(), bp.y(), bp.z()) + evalDepth(u, v) * dHat;
    };
    for (int ix = 0; ix < nx; ++ix) {
        const double u0 = uMin + ix * du, u1 = u0 + du;
        for (int iy = 0; iy < ny; ++iy) {
            const double v0 = vMin + iy * dv, v1 = v0 + dv;
            const auto p00 = surfacePt(u0, v0), p10 = surfacePt(u1, v0);
            const auto p11 = surfacePt(u1, v1), p01 = surfacePt(u0, v1);
            appendTriangle(verts, normals, p00, p10, p11);
            appendTriangle(verts, normals, p00, p11, p01);
        }
    }
    auto rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    auto bvh = Scan::ScanBvh::build(rawMesh);
    Model::StlExtrudeTarget target;
    target.rawMesh = rawMesh;
    target.bvh = bvh;

    Model::Sketch sketch(9, obliquePlane);
    addCenteredSquare(sketch, 36.0);
    assert(sketch.isClosed());

    Model::ExtrudeFeature ext(10);
    ext.setSketch(&sketch);
    ext.setDirectionMode(Model::ExtrudeDirection::UpToStl);
    ext.setFlipDirection(true);
    ext.setWeldOffsetGap(1.5);
    ext.setStlTarget(target);
    assert(ext.recompute());
    assert(ext.hasShape());
    assert(BRepCheck_Analyzer(ext.shape()).IsValid() == Standard_True);

    int endCapSamples = 0;
    double maxErr = 0.0;
    for (TopExp_Explorer vExp(ext.shape(), TopAbs_VERTEX); vExp.More(); vExp.Next()) {
        const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(vExp.Current()));
        const Eigen::Vector3d wp(p.X(), p.Y(), p.Z());
        const double proj = (wp - origin).dot(dHat);
        if (proj < 5.0) continue; // base cap vertices at proj == 0
        const auto [u, v] = obliquePlane.toLocal2D(Geometry::Point3(p.X(), p.Y(), p.Z()));
        const double clearance = evalDepth(u, v) - proj;
        maxErr = std::max(maxErr, std::abs(clearance - 1.5));
        ++endCapSamples;
    }
    std::cout << "  [Oblique3DFlipped] endCapVertices=" << endCapSamples << " maxErr=" << maxErr << " mm" << std::endl;
    assert(endCapSamples >= 4);
    assert(maxErr <= 0.15);
}

} // namespace

int main()
{
    testTiltedPlaneUpToStl();
    testCurvedCylinderUpToStl();
    testLocalScanHoleIdw();
    testNegativeCases();
    testScaledAndRotatedScanTransform();
    testOblique3DPlaneFlippedUpToStl();
    std::cout << "ALL ExtrudeUpToStlTest assertions PASSED." << std::endl;
    return 0;
}
