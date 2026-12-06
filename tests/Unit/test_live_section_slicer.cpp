// tests/Unit/test_live_section_slicer.cpp
// Headless Layer-1 TDD & PG1_aligned.stl benchmark for LiveSectionSlicer (M1-05, Spec 10 §1.5 & §5.3).

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/LiveSectionSlicer.h>
#include <TubeCAD/Scan/ScanBvh.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace {

using namespace TubeCAD::Scan;
constexpr double kPi = 3.14159265358979323846;

void pushTri(std::vector<float>& verts,
             const Eigen::Vector3d& a,
             const Eigen::Vector3d& b,
             const Eigen::Vector3d& c)
{
    verts.insert(verts.end(), {
        static_cast<float>(a.x()), static_cast<float>(a.y()), static_cast<float>(a.z()),
        static_cast<float>(b.x()), static_cast<float>(b.y()), static_cast<float>(b.z()),
        static_cast<float>(c.x()), static_cast<float>(c.y()), static_cast<float>(c.z())
    });
}

void appendBox(std::vector<float>& verts, const Eigen::Vector3d& lo, const Eigen::Vector3d& hi)
{
    const Eigen::Vector3d p[8] = {
        {lo.x(), lo.y(), lo.z()}, {hi.x(), lo.y(), lo.z()}, {hi.x(), hi.y(), lo.z()}, {lo.x(), hi.y(), lo.z()},
        {lo.x(), lo.y(), hi.z()}, {hi.x(), lo.y(), hi.z()}, {hi.x(), hi.y(), hi.z()}, {lo.x(), hi.y(), hi.z()}
    };
    const int f[12][3] = {
        {0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
        {2, 3, 7}, {2, 7, 6}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}
    };
    for (const auto& t : f) pushTri(verts, p[t[0]], p[t[1]], p[t[2]]);
}

void verifyPlaneFrameConsistency(const LiveSectionResult& sec)
{
    assert(sec.valid);
    assert(std::abs(sec.uAxis.norm() - 1.0) <= 1e-9);
    assert(std::abs(sec.vAxis.norm() - 1.0) <= 1e-9);
    assert(std::abs(sec.planeNormal.norm() - 1.0) <= 1e-9);
    assert(std::abs(sec.uAxis.cross(sec.vAxis).dot(sec.planeNormal) - 1.0) <= 1e-9);
    for (const auto& poly : sec.polylines) {
        assert(poly.points3D.size() == poly.points2D.size());
        assert(poly.points3D.size() >= 2ULL);
        for (size_t i = 0; i < poly.points3D.size(); ++i) {
            const Eigen::Vector3d& p = poly.points3D[i];
            const Eigen::Vector2d& uv = poly.points2D[i];
            assert(std::abs((p - sec.planeOrigin).dot(sec.planeNormal)) <= 1e-5);
            const Eigen::Vector3d recon = sec.planeOrigin + uv.x() * sec.uAxis + uv.y() * sec.vAxis;
            assert((recon - p).norm() <= 1e-5);
        }
    }
}

void testSphereSliceExact()
{
    std::cout << "[1/4] Testing LiveSectionSlicer on closed sphere (R=50 mm, z=30 mm -> r=40.0 mm)...\n";
    const double R = 50.0;
    const Eigen::Vector3d center(10.0, -20.0, 5.0);
    constexpr int kLon = 128;

    // Build closed sphere with latitude bands including exact theta = acos(30/50) so ring lies on exact analytic sphere
    std::vector<double> thetas;
    constexpr int kLat = 40;
    const double targetTheta = std::acos(30.0 / R);
    for (int i = 0; i <= kLat; ++i) {
        thetas.push_back(kPi * static_cast<double>(i) / kLat);
    }
    thetas.push_back(targetTheta);
    std::sort(thetas.begin(), thetas.end());
    thetas.erase(std::unique(thetas.begin(), thetas.end(),
                             [](double a, double b) { return std::abs(a - b) < 1e-5; }),
                 thetas.end());

    auto spherePt = [&](double th, int j) {
        const double phi = 2.0 * kPi * (static_cast<double>(j % kLon) / kLon);
        return center + Eigen::Vector3d(R * std::sin(th) * std::cos(phi),
                                        R * std::sin(th) * std::sin(phi),
                                        R * std::cos(th));
    };

    std::vector<float> verts;
    for (size_t i = 0; i + 1 < thetas.size(); ++i) {
        const double t0 = thetas[i], t1 = thetas[i + 1];
        for (int j = 0; j < kLon; ++j) {
            if (i == 0) {
                pushTri(verts, spherePt(t0, 0), spherePt(t1, j), spherePt(t1, j + 1));
            } else if (i + 2 == thetas.size()) {
                pushTri(verts, spherePt(t0, j), spherePt(t1, 0), spherePt(t0, j + 1));
            } else {
                pushTri(verts, spherePt(t0, j), spherePt(t1, j), spherePt(t1, j + 1));
                pushTri(verts, spherePt(t0, j), spherePt(t1, j + 1), spherePt(t0, j + 1));
            }
        }
    }

    auto mesh = ImmutableRawMesh::fromTriangleSoup(verts, {});
    auto bvh = ScanBvh::build(mesh);

    const Eigen::Vector3d planeOrig = center + Eigen::Vector3d(0.0, 0.0, 30.0);
    const LiveSectionResult sec = sliceMeshWithPlane(*mesh, *bvh, planeOrig, Eigen::Vector3d::UnitZ());
    verifyPlaneFrameConsistency(sec);
    assert(sec.polylines.size() == 1ULL);
    assert(sec.polylines[0].closed);
    assert(sec.polylines[0].points3D.size() == static_cast<size_t>(kLon));

    double maxErr = 0.0;
    for (const auto& p : sec.polylines[0].points3D) {
        const double r = std::hypot(p.x() - center.x(), p.y() - center.y());
        const double err = std::max(std::abs(r - 40.0), std::abs(p.z() - planeOrig.z()));
        maxErr = std::max(maxErr, err);
    }
    assert(maxErr <= 1e-4);
    std::cout << "  PASS: Sphere z=30 slice closed loop (" << sec.polylines[0].points3D.size()
              << " pts), maxAnalyticErr=" << std::scientific << maxErr << std::fixed << " mm.\n";
}

void testTiltedCylinderSliceExact()
{
    std::cout << "[2/4] Testing LiveSectionSlicer on tilted closed cylinder (R=25 mm, oblique slice)...\n";
    const double R = 25.0;
    const Eigen::Vector3d cOrig(-15.0, 22.0, 40.0);
    const Eigen::Vector3d axis = Eigen::Vector3d(0.35, -0.45, 0.82).normalized();
    const Eigen::Vector3d u = Eigen::Vector3d::UnitZ().cross(axis).normalized();
    const Eigen::Vector3d v = axis.cross(u).normalized();

    // Fine radial resolution so even diagonal edge crossings have sagitta < 6e-5 mm < 1e-4 mm
    constexpr int kRad = 1440;
    const double z0 = -50.0, z1 = 50.0;
    auto pt = [&](int i, double z) {
        const double a = 2.0 * kPi * (static_cast<double>(i % kRad) / kRad);
        return cOrig + z * axis + R * (std::cos(a) * u + std::sin(a) * v);
    };

    std::vector<float> verts;
    verts.reserve(static_cast<size_t>(kRad) * 4ULL * 9ULL);
    const Eigen::Vector3d bot = cOrig + z0 * axis;
    const Eigen::Vector3d top = cOrig + z1 * axis;
    for (int i = 0; i < kRad; ++i) {
        pushTri(verts, pt(i, z0), pt(i + 1, z0), pt(i + 1, z1));
        pushTri(verts, pt(i, z0), pt(i + 1, z1), pt(i, z1));
        pushTri(verts, bot, pt(i + 1, z0), pt(i, z0));
        pushTri(verts, top, pt(i, z1), pt(i + 1, z1));
    }

    auto mesh = ImmutableRawMesh::fromTriangleSoup(verts, {});
    auto bvh = ScanBvh::build(mesh);

    // Oblique slice plane tilted 20 deg from cylinder axis -> exact analytic ellipse on cylinder R=25
    const Eigen::Vector3d planeN = (axis * std::cos(20.0 * kPi / 180.0) + u * std::sin(20.0 * kPi / 180.0)).normalized();
    const LiveSectionResult sec = sliceMeshWithPlane(*mesh, *bvh, cOrig + 5.0 * axis, planeN);
    verifyPlaneFrameConsistency(sec);
    assert(sec.polylines.size() == 1ULL);
    assert(sec.polylines[0].closed);
    assert(sec.polylines[0].points3D.size() >= static_cast<size_t>(kRad));

    double maxErr = 0.0;
    for (const auto& p : sec.polylines[0].points3D) {
        const Eigen::Vector3d d = p - cOrig;
        const double radial = (d - d.dot(axis) * axis).norm();
        const double planeDist = std::abs((p - (cOrig + 5.0 * axis)).dot(planeN));
        maxErr = std::max(maxErr, std::max(std::abs(radial - R), planeDist));
    }
    assert(maxErr <= 1e-4);
    std::cout << "  PASS: Tilted cylinder oblique slice closed loop (" << sec.polylines[0].points3D.size()
              << " pts), maxAnalyticErr=" << std::scientific << maxErr << std::fixed << " mm.\n";
}

void testBoxSliceAndCropBoxFilter()
{
    std::cout << "[3/4] Testing LiveSectionSlicer on 100x60x40 mm box + CropBox & error guards...\n";
    std::vector<float> verts;
    appendBox(verts, {0.0, 0.0, 0.0}, {100.0, 60.0, 40.0});
    auto mesh = ImmutableRawMesh::fromTriangleSoup(verts, {});
    auto bvh = ScanBvh::build(mesh);

    const LiveSectionResult sec = sliceMeshWithPlane(*mesh, *bvh, {50.0, 30.0, 20.0}, Eigen::Vector3d::UnitZ());
    verifyPlaneFrameConsistency(sec);
    assert(sec.polylines.size() == 1ULL);
    assert(sec.polylines[0].closed);

    double perimeter = 0.0;
    double maxErr = 0.0;
    const auto& pts = sec.polylines[0].points3D;
    for (size_t i = 0; i < pts.size(); ++i) {
        const auto& p = pts[i];
        const auto& q = pts[(i + 1ULL) % pts.size()];
        perimeter += (q - p).norm();
        const double dBox = std::min({std::abs(p.x() - 0.0), std::abs(p.x() - 100.0),
                                      std::abs(p.y() - 0.0), std::abs(p.y() - 60.0)});
        maxErr = std::max(maxErr, std::max(dBox, std::abs(p.z() - 20.0)));
    }
    assert(maxErr <= 1e-4);
    assert(std::abs(perimeter - 320.0) <= 1e-4); // 2*(100+60) = 320 mm

    // CropBox covering only the x=100 face must restrict slice cleanly
    BoundingBox3f crop{{90.0f, -5.0f, -5.0f}, {105.0f, 65.0f, 45.0f}, true};
    ScanBvh::QueryFilter qf;
    qf.cropBox = &crop;
    const LiveSectionResult cropped = sliceMeshWithPlane(*mesh, *bvh, {50.0, 30.0, 20.0}, Eigen::Vector3d::UnitZ(), &qf);
    verifyPlaneFrameConsistency(cropped);
    assert(cropped.rawSegmentCount > 0ULL && cropped.rawSegmentCount < sec.rawSegmentCount);
    assert(!cropped.polylines.empty() && !cropped.polylines[0].closed);

    // Mismatched mesh / zero normal guard
    auto otherMesh = ImmutableRawMesh::fromTriangleSoup(verts, {});
    assert(!sliceMeshWithPlane(*otherMesh, *bvh, {50, 30, 20}, Eigen::Vector3d::UnitZ()).valid);
    assert(!sliceMeshWithPlane(*mesh, *bvh, {50, 30, 20}, Eigen::Vector3d::Zero()).valid);
    std::cout << "  PASS: Box perimeter=" << std::setprecision(4) << perimeter
              << " mm, maxErr=" << std::scientific << maxErr << std::fixed
              << " mm, CropBox reduced segments " << sec.rawSegmentCount << " -> " << cropped.rawSegmentCount << ".\n";
}

int runRealStlSliceBenchmark(const std::string& stlPath)
{
    std::cout << "=== Real STL LiveSectionSlicer Benchmark: " << stlPath << " ===\n";
    std::string err;
    auto raw = ImmutableRawMesh::loadFromFile(stlPath, &err);
    if (!raw) {
        std::cerr << "FAIL: loadFromFile: " << err << "\n";
        return 1;
    }
    auto bvh = ScanBvh::build(raw);
    assert(bvh != nullptr && !bvh->empty());

    const BoundingBox3f& b = raw->bounds();
    const Eigen::Vector3d center(
        0.5 * (static_cast<double>(b.min[0]) + static_cast<double>(b.max[0])),
        0.5 * (static_cast<double>(b.min[1]) + static_cast<double>(b.max[1])),
        0.5 * (static_cast<double>(b.min[2]) + static_cast<double>(b.max[2])));

    // Realistic 300x300x300 mm Workzone CropBox centered on the scan
    BoundingBox3f crop;
    crop.min[0] = static_cast<float>(center.x() - 150.0);
    crop.max[0] = static_cast<float>(center.x() + 150.0);
    crop.min[1] = static_cast<float>(center.y() - 150.0);
    crop.max[1] = static_cast<float>(center.y() + 150.0);
    crop.min[2] = static_cast<float>(center.z() - 150.0);
    crop.max[2] = static_cast<float>(center.z() + 150.0);
    crop.valid = true;

    ScanBvh::QueryFilter qf;
    qf.cropBox = &crop;

    const double offsets[5] = {-60.0, -30.0, 0.0, 30.0, 60.0};
    double totalMs = 0.0;
    size_t totalSegs = 0ULL;
    size_t totalPolys = 0ULL;
    size_t totalPts = 0ULL;

    for (int i = 0; i < 5; ++i) {
        const Eigen::Vector3d orig = center + Eigen::Vector3d(0.0, 0.0, offsets[i]);
        const LiveSectionResult sec = sliceMeshWithPlane(*raw, *bvh, orig, Eigen::Vector3d::UnitZ(), &qf);
        assert(sec.valid);
        totalMs += sec.buildTimeMs;
        totalSegs += sec.rawSegmentCount;
        totalPolys += sec.polylines.size();
        size_t pts = 0ULL;
        for (const auto& pl : sec.polylines) pts += pl.points3D.size();
        totalPts += pts;
        std::cout << "  Slice[" << i << "] zOffset=" << std::setw(5) << offsets[i]
                  << " mm: time=" << std::fixed << std::setprecision(2) << sec.buildTimeMs
                  << " ms, segs=" << sec.rawSegmentCount
                  << ", polylines=" << sec.polylines.size()
                  << ", pts=" << pts << "\n";
    }

    const double avgMs = totalMs / 5.0;
    std::cout << "  SUMMARY: rawTris=" << raw->triangleCount()
              << ", bvhBuildMs=" << std::setprecision(1) << bvh->buildTimeMs()
              << ", avgSliceMs=" << std::setprecision(2) << avgMs
              << " ms (< 50 ms gate), avgSegs=" << (totalSegs / 5ULL)
              << ", avgPolylines=" << (totalPolys / 5ULL)
              << ", avgPts=" << (totalPts / 5ULL) << "\n";
    assert(totalSegs > 0ULL && totalPolys > 0ULL);
    assert(avgMs < 50.0);
    return 0;
}

} // namespace

int main(int argc, char* argv[])
{
    if (argc >= 3 && std::string(argv[1]) == "--bench-slice") {
        return runRealStlSliceBenchmark(argv[2]);
    }
    testSphereSliceExact();
    testTiltedCylinderSliceExact();
    testBoxSliceAndCropBoxFilter();
    std::cout << "[4/4] ALL LiveSectionSlicerTest CHECKS PASSED!\n";
    return 0;
}
