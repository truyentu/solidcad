// tests/Unit/test_scan_primitive_fitting.cpp
// Headless Layer-1 TDD for ScanRegionGrowing (Anti-Bleed & Magic Wand) and ScanPrimitiveFitter (M1-04).

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanPrimitiveFitter.h>
#include <TubeCAD/Scan/ScanRegionGrowing.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>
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

void appendPlanarGrid(std::vector<float>& verts,
                      double xMin, double xMax,
                      double yMin, double yMax,
                      double zConst,
                      int nx, int ny,
                      bool flipWinding)
{
    for (int j = 0; j < ny; ++j) {
        const double y0 = yMin + (yMax - yMin) * (static_cast<double>(j) / ny);
        const double y1 = yMin + (yMax - yMin) * (static_cast<double>(j + 1) / ny);
        for (int i = 0; i < nx; ++i) {
            const double x0 = xMin + (xMax - xMin) * (static_cast<double>(i) / nx);
            const double x1 = xMin + (xMax - xMin) * (static_cast<double>(i + 1) / nx);
            const Eigen::Vector3d p00(x0, y0, zConst);
            const Eigen::Vector3d p10(x1, y0, zConst);
            const Eigen::Vector3d p11(x1, y1, zConst);
            const Eigen::Vector3d p01(x0, y1, zConst);
            if (!flipWinding) {
                pushTri(verts, p00, p10, p11);
                pushTri(verts, p00, p11, p01);
            } else {
                pushTri(verts, p00, p11, p10);
                pushTri(verts, p00, p01, p11);
            }
        }
    }
}

double angleDegBetween(const Eigen::Vector3d& a, const Eigen::Vector3d& b)
{
    const double d = std::clamp(std::abs(a.normalized().dot(b.normalized())), -1.0, 1.0);
    return std::acos(d) * (180.0 / kPi);
}

void testAntiBleedThinSheets()
{
    std::cout << "[1/6] Testing Anti-Bleed Paint Brush & Magic Wand on 1.0 mm two-sided thin sheets...\n";
    // Case A: Opposite-facing thin sheets (z=1.0 faces +Z, z=0.0 faces -Z)
    {
        std::vector<float> verts;
        appendPlanarGrid(verts, -20.0, 20.0, -20.0, 20.0, 1.0, 8, 8, false); // front: tris [0..127]
        const uint32_t frontCount = static_cast<uint32_t>(verts.size() / 9ULL);
        appendPlanarGrid(verts, -20.0, 20.0, -20.0, 20.0, 0.0, 8, 8, true);  // back:  tris [128..255]

        auto mesh = ImmutableRawMesh::fromTriangleSoup(verts, {});
        auto bvh = ScanBvh::build(mesh);
        auto adj = TriangleAdjacency::build(*mesh);

        AntiBleedCamera cam;
        cam.cameraOrigin = Eigen::Vector3d(0.0, 0.0, 100.0);
        cam.viewToCameraDir = Eigen::Vector3d(0.0, 0.0, 1.0);
        cam.maxFacingAngleDeg = 75.0;
        cam.checkFrontSurfaceOcclusion = true;
        cam.occlusionToleranceMm = 0.5;

        PaintBrushOptions pbOpts;
        pbOpts.camera = &cam;
        const auto brushed = paintBrushSelect(*mesh, *bvh, {0.0, 0.0, 1.0}, 10.0, pbOpts);
        assert(!brushed.empty());
        for (uint32_t t : brushed) assert(t < frontCount); // Zero back-wall bleed!

        MagicWandOptions mwOpts;
        mwOpts.camera = &cam;
        const auto wand = magicWandSelect(*mesh, *bvh, adj, 0U, mwOpts);
        assert(wand.size() == frontCount);
        for (uint32_t t : wand) assert(t < frontCount);
    }

    // Case B: Same-facing parallel sheets 1.0 mm apart (BOTH face +Z; occlusion must reject rear sheet!)
    {
        std::vector<float> verts;
        appendPlanarGrid(verts, -20.0, 20.0, -20.0, 20.0, 1.0, 8, 8, false); // front: [0..127]
        const uint32_t frontCount = static_cast<uint32_t>(verts.size() / 9ULL);
        appendPlanarGrid(verts, -20.0, 20.0, -20.0, 20.0, 0.0, 8, 8, false); // rear:  [128..255], ALSO +Z!

        auto mesh = ImmutableRawMesh::fromTriangleSoup(verts, {});
        auto bvh = ScanBvh::build(mesh);
        auto adj = TriangleAdjacency::build(*mesh);

        AntiBleedCamera cam;
        cam.cameraOrigin = Eigen::Vector3d(0.0, 0.0, 100.0);
        cam.viewToCameraDir = Eigen::Vector3d(0.0, 0.0, 1.0);
        cam.maxFacingAngleDeg = 75.0;
        cam.checkFrontSurfaceOcclusion = true;
        cam.occlusionToleranceMm = 0.5;

        PaintBrushOptions pbOpts;
        pbOpts.camera = &cam;
        const auto brushed = paintBrushSelect(*mesh, *bvh, {0.0, 0.0, 0.5}, 10.0, pbOpts);
        assert(!brushed.empty());
        for (uint32_t t : brushed) assert(t < frontCount); // Occlusion eliminated 100% of rear sheet!

        // Seeding directly on occluded rear sheet must return empty!
        MagicWandOptions mwOpts;
        mwOpts.camera = &cam;
        const auto rearWand = magicWandSelect(*mesh, *bvh, adj, frontCount + 10U, mwOpts);
        assert(rearWand.empty());
        const auto frontWand = magicWandSelect(*mesh, *bvh, adj, 0U, mwOpts);
        assert(frontWand.size() == frontCount);

        // Case C: Real chassis camera distance (depth = 1500.0 mm) on same-facing 1.0 mm sheets -> ZERO bleed!
        AntiBleedCamera farCam = cam;
        farCam.cameraOrigin = Eigen::Vector3d(0.0, 0.0, 1501.0);
        PaintBrushOptions farPbOpts;
        farPbOpts.camera = &farCam;
        const auto farBrushed = paintBrushSelect(*mesh, *bvh, {0.0, 0.0, 0.5}, 10.0, farPbOpts);
        assert(!farBrushed.empty());
        for (uint32_t t : farBrushed) assert(t < frontCount);
        MagicWandOptions farMwOpts;
        farMwOpts.camera = &farCam;
        assert(magicWandSelect(*mesh, *bvh, adj, frontCount + 10U, farMwOpts).empty());
        assert(magicWandSelect(*mesh, *bvh, adj, 0U, farMwOpts).size() == frontCount);
    }
    std::cout << "  PASS: Zero back-wall bleed on opposite/same-facing 1.0 mm sheets (incl. depth=1500 mm).\n";
}

void testMagicWandLBracket()
{
    std::cout << "[2/6] Testing Magic Wand 90-deg L-bracket crease stopping & CropBox/Hidden filters...\n";
    std::vector<float> verts;
    // Horizontal flange on z = 0, x in [0, 40], y in [0, 40], normal +Z
    appendPlanarGrid(verts, 0.0, 40.0, 0.0, 40.0, 0.0, 8, 8, false);
    const uint32_t horizCount = static_cast<uint32_t>(verts.size() / 9ULL);

    // Vertical wall on x = 0, y in [0, 40], z in [0, 40], sharing welded crease along x = 0, z = 0!
    // Outward normal +X (facing inside L) with opposite half-edges along the crease.
    for (int j = 0; j < 8; ++j) {
        const double y0 = 40.0 * (static_cast<double>(j) / 8.0);
        const double y1 = 40.0 * (static_cast<double>(j + 1) / 8.0);
        for (int k = 0; k < 8; ++k) {
            const double z0 = 40.0 * (static_cast<double>(k) / 8.0);
            const double z1 = 40.0 * (static_cast<double>(k + 1) / 8.0);
            const Eigen::Vector3d p00(0.0, y0, z0);
            const Eigen::Vector3d p10(0.0, y1, z0);
            const Eigen::Vector3d p11(0.0, y1, z1);
            const Eigen::Vector3d p01(0.0, y0, z1);
            pushTri(verts, p00, p10, p11);
            pushTri(verts, p00, p11, p01);
        }
    }

    auto mesh = ImmutableRawMesh::fromTriangleSoup(verts, {});
    auto bvh = ScanBvh::build(mesh);
    auto adj = TriangleAdjacency::build(*mesh);
    assert(adj.triangleCount() == mesh->triangleCount());

    // Confirm crease actually welded between horizontal and vertical walls
    bool foundCreaseNeighbor = false;
    for (uint32_t t = 0; t < horizCount; ++t) {
        for (int32_t nb : adj.neighbors(t)) {
            if (nb >= static_cast<int32_t>(horizCount)) foundCreaseNeighbor = true;
        }
    }
    assert(foundCreaseNeighbor);

    MagicWandOptions opts;
    opts.globalAngleDeg = 15.0;
    opts.stepAngleDeg = 8.0;
    opts.planarityTolMm = 1.5;
    const auto selected = magicWandSelect(*mesh, *bvh, adj, 0U, opts);
    assert(selected.size() == horizCount);
    for (uint32_t t : selected) assert(t < horizCount);

    // Verify unique vertex collection
    std::vector<Eigen::Vector3d> uniqPts, uniqNorms;
    collectUniqueVerticesFromTriangles(*mesh, selected, uniqPts, &uniqNorms);
    assert(uniqPts.size() == 81ULL && uniqNorms.size() == 81ULL);
    for (const auto& n : uniqNorms) assert(std::abs(n.z() - 1.0) <= 1e-6);

    // Verify CropBox restricts Magic Wand
    BoundingBox3f crop{{-1.0f, -1.0f, -1.0f}, {20.1f, 20.1f, 1.0f}, true};
    ScanBvh::QueryFilter qf;
    qf.cropBox = &crop;
    opts.filter = &qf;
    const auto cropped = magicWandSelect(*mesh, *bvh, adj, 0U, opts);
    assert(!cropped.empty() && cropped.size() < horizCount);
    std::cout << "  PASS: Magic Wand stopped cleanly at 90-deg bend (" << selected.size()
              << "/" << horizCount << " flange tris, 0 vertical wall tris).\n";
}

void testFitPlaneIrlsGate()
{
    std::cout << "[3/6] Testing fitPlaneIrls Spec 10 §5.3 gate (37-deg plane + 10% +5 mm outliers)...\n";
    const Eigen::Vector3d trueOrigin(12.5, -8.3, 41.0);
    const Eigen::AngleAxisd rot(37.0 * kPi / 180.0, Eigen::Vector3d(0.6, 0.8, 0.0).normalized());
    const Eigen::Vector3d trueU = rot * Eigen::Vector3d::UnitX();
    const Eigen::Vector3d trueV = rot * Eigen::Vector3d::UnitY();
    const Eigen::Vector3d trueN = rot * Eigen::Vector3d::UnitZ();

    std::mt19937 rng(2026U);
    std::uniform_real_distribution<double> uDist(-60.0, 60.0);
    std::normal_distribution<double> noise(0.0, 0.005);

    std::vector<Eigen::Vector3d> pts;
    pts.reserve(1000ULL);
    for (int i = 0; i < 1000; ++i) {
        const double u = uDist(rng);
        const double v = uDist(rng);
        const double offset = (i % 10 == 0) ? 5.0 : noise(rng); // 10% +5 mm outliers
        pts.push_back(trueOrigin + u * trueU + v * trueV + offset * trueN);
    }

    PlaneFitOptions opts;
    opts.preferredNormalHint = trueN;
    const PlaneFitResult fit = fitPlaneIrls(pts, opts);
    assert(fit.valid);
    assert(fit.normal.dot(trueN) > 0.0);
    const double angErrDeg = angleDegBetween(fit.normal, trueN);
    const double originDistErr = std::abs((fit.origin - trueOrigin).dot(trueN));
    assert(angErrDeg <= 0.05);
    assert(originDistErr <= 0.02);
    assert(fit.inlierRatio >= 0.88 && fit.inlierRatio <= 0.92);
    assert(std::abs(fit.uAxis.cross(fit.vAxis).dot(fit.normal) - 1.0) <= 1e-9);

    // Collinear rejection gate
    std::vector<Eigen::Vector3d> collinear;
    for (int i = 0; i < 20; ++i) collinear.emplace_back(1.0 + i * 2.0, -3.0 + i * 4.0, 5.0 - i * 1.0);
    const PlaneFitResult badCol = fitPlaneIrls(collinear);
    assert(!badCol.valid && badCol.errorCode == "ERR_COLLINEAR_POINTS");

    const PlaneFitResult badFew = fitPlaneIrls({{0, 0, 0}, {1, 0, 0}});
    assert(!badFew.valid && badFew.errorCode == "ERR_INSUFFICIENT_POINTS");
    std::cout << "  PASS: fitPlaneIrls angleErr=" << std::fixed << std::setprecision(5) << angErrDeg
              << " deg, originDistErr=" << originDistErr << " mm, inlierRatio=" << fit.inlierRatio << ".\n";
}

void testFitCylinderRansacLmGate()
{
    std::cout << "[4/6] Testing fitCylinderRansacLm Spec 10 §5.3 gate (OD 48.3 mm + 40-deg partial arc)...\n";
    const double trueR = 24.15;
    const Eigen::Vector3d trueOrigin(15.0, -22.0, 33.0);
    const Eigen::Vector3d trueAxis = Eigen::Vector3d(0.4, -0.5, 0.77).normalized();
    const Eigen::Vector3d trueU = Eigen::Vector3d::UnitZ().cross(trueAxis).normalized();
    const Eigen::Vector3d trueV = trueAxis.cross(trueU).normalized();

    std::mt19937 rng(4242U);
    std::normal_distribution<double> posNoise(0.0, 0.05);
    std::normal_distribution<double> normNoise(0.0, 0.02);

    // Full 360-deg cylinder with 0.05 mm Gaussian noise
    std::vector<Eigen::Vector3d> pts, norms;
    for (int iz = 0; iz < 20; ++iz) {
        const double z = -70.0 + 140.0 * (static_cast<double>(iz) / 19.0);
        for (int ia = 0; ia < 48; ++ia) {
            const double th = 2.0 * kPi * (static_cast<double>(ia) / 48.0);
            const Eigen::Vector3d radial = std::cos(th) * trueU + std::sin(th) * trueV;
            pts.push_back(trueOrigin + z * trueAxis + (trueR + posNoise(rng)) * radial);
            norms.push_back((radial + Eigen::Vector3d(normNoise(rng), normNoise(rng), normNoise(rng))).normalized());
        }
    }

    const CylinderFitResult fullFit = fitCylinderRansacLm(pts, norms);
    assert(fullFit.valid);
    const double radErr = std::abs(fullFit.radiusMm - trueR);
    const double axisAngErr = angleDegBetween(fullFit.axisDirection, trueAxis);
    const Eigen::Vector3d dOrig = fullFit.axisOrigin - trueOrigin;
    const double axisOffsetErr = (dOrig - dOrig.dot(trueAxis) * trueAxis).norm();
    assert(radErr <= 0.05);
    assert(axisAngErr <= 0.1);
    assert(axisOffsetErr <= 0.05);
    assert(fullFit.arcCoverageDeg > 330.0 && fullFit.warningCode.empty());

    // Partial 40-deg arc cylinder
    std::vector<Eigen::Vector3d> arcPts, arcNorms;
    for (int iz = 0; iz < 20; ++iz) {
        const double z = -60.0 + 120.0 * (static_cast<double>(iz) / 19.0);
        for (int ia = 0; ia < 24; ++ia) {
            const double th = (40.0 * kPi / 180.0) * (static_cast<double>(ia) / 23.0);
            const Eigen::Vector3d radial = std::cos(th) * trueU + std::sin(th) * trueV;
            arcPts.push_back(trueOrigin + z * trueAxis + (trueR + posNoise(rng)) * radial);
            arcNorms.push_back((radial + Eigen::Vector3d(normNoise(rng), normNoise(rng), normNoise(rng))).normalized());
        }
    }

    const CylinderFitResult freeArc = fitCylinderRansacLm(arcPts, arcNorms);
    assert(freeArc.valid);
    assert(freeArc.arcCoverageDeg < 60.0);
    assert(freeArc.warningCode == "WARN_LOW_ARC_COVERAGE");

    CylinderFitOptions lockedOpts;
    lockedOpts.lockedRadiusMm = trueR;
    const CylinderFitResult lockedArc = fitCylinderRansacLm(arcPts, arcNorms, lockedOpts);
    assert(lockedArc.valid);
    assert(std::abs(lockedArc.radiusMm - trueR) <= 1e-9);
    assert(lockedArc.warningCode == "WARN_LOW_ARC_COVERAGE");
    const Eigen::Vector3d dLocked = lockedArc.axisOrigin - trueOrigin;
    const double lockedCenterErr = (dLocked - dLocked.dot(trueAxis) * trueAxis).norm();
    const double lockedAxisErr = angleDegBetween(lockedArc.axisDirection, trueAxis);
    assert(lockedCenterErr <= 0.15 && lockedAxisErr <= 0.25);

    std::cout << "  PASS: Full cyl |dR|=" << std::setprecision(5) << radErr << " mm, axisErr=" << axisAngErr
              << " deg; 40-deg arc warn=" << freeArc.warningCode << ", lockedCenterErr=" << lockedCenterErr << " mm.\n";
}

void testExtractStudBoltGate()
{
    std::cout << "[5/6] Testing extractStudBolt Spec 10 §5.3 gate (M10 stud on tilted flange + 0.05 mm noise)...\n";
    const Eigen::Vector3d trueBase(25.0, -14.0, 18.0);
    const Eigen::AngleAxisd tilt(28.0 * kPi / 180.0, Eigen::Vector3d(0.7, -0.7, 0.0).normalized());
    const Eigen::Vector3d u = tilt * Eigen::Vector3d::UnitX();
    const Eigen::Vector3d v = tilt * Eigen::Vector3d::UnitY();
    const Eigen::Vector3d axis = tilt * Eigen::Vector3d::UnitZ();
    const double studR = 5.0;
    const double studH = 20.0;

    std::mt19937 rng(777U);
    std::normal_distribution<double> noise(0.0, 0.05);
    auto jitter = [&]() { return Eigen::Vector3d(noise(rng), noise(rng), noise(rng)); };

    std::vector<float> verts;
    // Tilted annular base flange (inner R=5.0, outer R=28.0) so triangles are clean outside stud
    constexpr int kRad = 48;
    constexpr int kRing = 6;
    std::vector<std::vector<Eigen::Vector3d>> flange(kRing + 1, std::vector<Eigen::Vector3d>(kRad));
    for (int ir = 0; ir <= kRing; ++ir) {
        const double r = studR + (28.0 - studR) * (static_cast<double>(ir) / kRing);
        for (int ia = 0; ia < kRad; ++ia) {
            const double th = 2.0 * kPi * (static_cast<double>(ia) / kRad);
            flange[ir][ia] = trueBase + r * (std::cos(th) * u + std::sin(th) * v) + jitter();
        }
    }
    for (int ir = 0; ir < kRing; ++ir) {
        for (int ia = 0; ia < kRad; ++ia) {
            const int inext = (ia + 1) % kRad;
            pushTri(verts, flange[ir][ia], flange[ir + 1][ia], flange[ir + 1][inext]);
            pushTri(verts, flange[ir][ia], flange[ir + 1][inext], flange[ir][inext]);
        }
    }

    // Stud shaft (R=5.0 mm, height 20 mm) + flat top cap
    constexpr int kH = 12;
    std::vector<std::vector<Eigen::Vector3d>> shaft(kH + 1, std::vector<Eigen::Vector3d>(kRad));
    for (int ih = 0; ih <= kH; ++ih) {
        const double h = studH * (static_cast<double>(ih) / kH);
        for (int ia = 0; ia < kRad; ++ia) {
            const double th = 2.0 * kPi * (static_cast<double>(ia) / kRad);
            shaft[ih][ia] = trueBase + h * axis + studR * (std::cos(th) * u + std::sin(th) * v) + jitter();
        }
    }
    for (int ih = 0; ih < kH; ++ih) {
        for (int ia = 0; ia < kRad; ++ia) {
            const int inext = (ia + 1) % kRad;
            pushTri(verts, shaft[ih][ia], shaft[ih][inext], shaft[ih + 1][inext]);
            pushTri(verts, shaft[ih][ia], shaft[ih + 1][inext], shaft[ih + 1][ia]);
        }
    }
    const Eigen::Vector3d topCenter = trueBase + studH * axis + jitter();
    for (int ia = 0; ia < kRad; ++ia) {
        pushTri(verts, topCenter, shaft[kH][ia], shaft[kH][(ia + 1) % kRad]);
    }

    auto mesh = ImmutableRawMesh::fromTriangleSoup(verts, {});
    auto bvh = ScanBvh::build(mesh);

    const Eigen::Vector3d clickPt = trueBase + 8.0 * axis + studR * u;
    const StudBoltResult stud = extractStudBolt(*mesh, *bvh, clickPt);
    assert(stud.valid);
    const double baseErr = (stud.basePoint - trueBase).norm();
    const double axisErr = std::acos(std::clamp(stud.axisDirection.dot(axis), -1.0, 1.0)) * (180.0 / kPi);
    const double rErr = std::abs(stud.shaftRadiusMm - studR);
    assert(baseErr <= 0.08);
    assert(axisErr <= 0.5);
    assert(rErr <= 0.05);
    assert(stud.suggestedThread == "M10");

    // 2-sided thin sheet flange (back face 1.5 mm behind, reversed winding): frontFacing filter prevents base averaging!
    std::vector<float> twoSidedVerts = verts;
    for (int ir = 0; ir < kRing; ++ir) {
        for (int ia = 0; ia < kRad; ++ia) {
            const int inext = (ia + 1) % kRad;
            const Eigen::Vector3d offset = -1.5 * axis;
            pushTri(twoSidedVerts, flange[ir][ia] + offset, flange[ir + 1][inext] + offset, flange[ir + 1][ia] + offset);
            pushTri(twoSidedVerts, flange[ir][ia] + offset, flange[ir][inext] + offset, flange[ir + 1][inext] + offset);
        }
    }
    auto twoSidedMesh = ImmutableRawMesh::fromTriangleSoup(twoSidedVerts, {});
    auto twoSidedBvh = ScanBvh::build(twoSidedMesh);
    ScanBvh::QueryFilter frontFilter;
    frontFilter.frontFacingOnly = true;
    frontFilter.viewToCameraDir = axis;
    StudBoltOptions frontOpts;
    frontOpts.filter = &frontFilter;
    const StudBoltResult studFront = extractStudBolt(*twoSidedMesh, *twoSidedBvh, clickPt, frontOpts);
    assert(studFront.valid);
    assert((studFront.basePoint - trueBase).norm() <= 0.12);
    std::cout << "  PASS: Stud M10 baseErr=" << std::setprecision(5) << baseErr << " mm, axisErr=" << axisErr
              << " deg, R=" << stud.shaftRadiusMm << " mm, thread=" << stud.suggestedThread << ".\n";
}

void testSphereHoleAndLine3D()
{
    std::cout << "[6/6] Testing fitSphereIrls, extractHoleCenter (OD 16 mm) & fitLine3D...\n";
    // 1. Calibration sphere R = 12.5 mm + 10% +5 mm outliers + 0.02 mm noise
    {
        const Eigen::Vector3d trueC(35.0, -18.0, 42.0);
        const double trueR = 12.5;
        std::mt19937 rng(999U);
        std::normal_distribution<double> noise(0.0, 0.02);
        std::vector<Eigen::Vector3d> pts;
        for (int i = 0; i < 400; ++i) {
            const double y = 1.0 - 2.0 * (static_cast<double>(i) + 0.5) / 400.0;
            const double rad = std::sqrt(std::max(0.0, 1.0 - y * y));
            const double phi = 2.0 * kPi * (static_cast<double>(i) * 0.61803398875);
            const Eigen::Vector3d dir(rad * std::cos(phi), y, rad * std::sin(phi));
            const double r = trueR + ((i % 10 == 0) ? 5.0 : noise(rng));
            pts.push_back(trueC + r * dir);
        }
        const SphereFitResult sph = fitSphereIrls(pts);
        assert(sph.valid);
        assert((sph.center - trueC).norm() <= 0.05);
        assert(std::abs(sph.radiusMm - trueR) <= 0.05);
        assert(sph.inlierRatio >= 0.85 && sph.inlierRatio <= 0.92);
    }

    // 2. Flat tilted plate with Ø16 mm (R = 8.0 mm) circular cutout
    {
        const Eigen::Vector3d holeC(10.0, -6.0, 15.0);
        const Eigen::AngleAxisd rot(22.0 * kPi / 180.0, Eigen::Vector3d(-0.5, 0.8, 0.2).normalized());
        const Eigen::Vector3d u = rot * Eigen::Vector3d::UnitX();
        const Eigen::Vector3d v = rot * Eigen::Vector3d::UnitY();
        const Eigen::Vector3d n = rot * Eigen::Vector3d::UnitZ();
        const double holeR = 8.0;
        const double outerR = 35.0;
        constexpr int kSeg = 48;

        std::vector<float> verts;
        for (int i = 0; i < kSeg; ++i) {
            const double a0 = 2.0 * kPi * (static_cast<double>(i) / kSeg);
            const double a1 = 2.0 * kPi * (static_cast<double>(i + 1) / kSeg);
            const Eigen::Vector3d in0 = holeC + holeR * (std::cos(a0) * u + std::sin(a0) * v);
            const Eigen::Vector3d in1 = holeC + holeR * (std::cos(a1) * u + std::sin(a1) * v);
            const Eigen::Vector3d out0 = holeC + outerR * (std::cos(a0) * u + std::sin(a0) * v);
            const Eigen::Vector3d out1 = holeC + outerR * (std::cos(a1) * u + std::sin(a1) * v);
            pushTri(verts, in0, out0, out1);
            pushTri(verts, in0, out1, in1);
        }
        auto mesh = ImmutableRawMesh::fromTriangleSoup(verts, {});
        auto bvh = ScanBvh::build(mesh);
        auto adj = TriangleAdjacency::build(*mesh);

        const HoleFitResult hole = extractHoleCenter(*mesh, *bvh, adj, holeC + holeR * u, 18.0);
        assert(hole.valid);
        assert((hole.center - holeC).norm() <= 0.05);
        assert(std::abs(hole.radiusMm - holeR) <= 0.05);
        assert(angleDegBetween(hole.axis, n) <= 0.1);
        assert(hole.boundaryVertexCount == static_cast<size_t>(kSeg));
    }

    // 3. 3D Line PCA fit
    {
        const Eigen::Vector3d lineOrig(-5.0, 12.0, 30.0);
        const Eigen::Vector3d lineDir = Eigen::Vector3d(0.3, -0.7, 0.65).normalized();
        std::mt19937 rng(321U);
        std::normal_distribution<double> jitter(0.0, 0.01);
        std::vector<Eigen::Vector3d> pts;
        for (int i = 0; i <= 100; ++i) {
            const double s = -50.0 + static_cast<double>(i);
            pts.push_back(lineOrig + s * lineDir + Eigen::Vector3d(jitter(rng), jitter(rng), jitter(rng)));
        }
        const LineFitResult line = fitLine3D(pts);
        assert(line.valid);
        assert(angleDegBetween(line.direction, lineDir) <= 0.1);
        const Eigen::Vector3d d = line.origin - lineOrig;
        assert((d - d.dot(lineDir) * lineDir).norm() <= 0.05);
        assert(std::abs(line.lengthMm - 100.0) <= 0.5);
        assert(!fitLine3D({{1, 1, 1}, {1, 1, 1}, {1, 1, 1}}).valid);
    }

    std::cout << "  PASS: fitSphereIrls, extractHoleCenter (OD 16 mm) & fitLine3D verified.\n";
}

} // namespace

int main()
{
    testAntiBleedThinSheets();
    testMagicWandLBracket();
    testFitPlaneIrlsGate();
    testFitCylinderRansacLmGate();
    testExtractStudBoltGate();
    testSphereHoleAndLine3D();
    std::cout << "ALL ScanPrimitiveFittingTest CHECKS PASSED!\n";
    return 0;
}
