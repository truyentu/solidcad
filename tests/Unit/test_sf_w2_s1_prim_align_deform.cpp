// tests/Unit/test_sf_w2_s1_prim_align_deform.cpp
// Surface / Sub-D Wave 2 W2-S1 Headless TDD Suite (SF-02, SF-10, SF-22).
// Covers GB-SF-W2-01, GB-SF-W2-02, GB-SF-W2-03, GB-SF-W2-04 & GB-SF-W2-NEG-01.
// STRICT LAYER 1 PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/SubDAlignGeomOps.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageDeformers.h>
#include <TubeCAD/SubDCore/SubDFastTessellator.h>
#include <TubeCAD/SubDCore/SubDQuadizeOps.h>
#include <TubeCAD/SubDCore/SubDWave2Primitives.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

using namespace TubeCAD::SubDCore;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRadToDeg = 180.0 / kPi;

double computeLimitClosedVolumeMm3(const SubDCage& cage, int samplesPerAxis = 4)
{
    SubDFastTessellator tess;
    FastTessOptions fOpts;
    fOpts.samplesPerFaceAxis = samplesPerAxis;
    std::string err;
    assert(tess.initialize(cage, fOpts, &err));
    const auto& mesh = tess.mesh();
    double vol6 = 0.0;
    for (const auto& q : mesh.quadIndices) {
        const auto& p0 = mesh.positions[static_cast<size_t>(q[0])];
        const auto& p1 = mesh.positions[static_cast<size_t>(q[1])];
        const auto& p2 = mesh.positions[static_cast<size_t>(q[2])];
        const auto& p3 = mesh.positions[static_cast<size_t>(q[3])];
        vol6 += p0.dot(p1.cross(p2));
        vol6 += p0.dot(p2.cross(p3));
    }
    return vol6 / 6.0;
}

double maxCageVertexDeltaMm(const SubDCage& a, const SubDCage& b)
{
    assert(a.vertexCount() == b.vertexCount());
    double m = 0.0;
    for (size_t i = 0; i < a.vertexCount(); ++i) {
        m = std::max(m, (a.vertices()[i] - b.vertices()[i]).norm());
    }
    return m;
}

void testGbSfW2_01_ExtendedPrimitives()
{
    std::cout << "[W2-S1-1] GB-SF-W2-01 Torus, Cone (pureQuadCap) & DrawOnPlane (37 deg oblique)..." << std::endl;

    // 1. Torus on arbitrary tilted axis
    TorusPrimitiveOptions tOpts;
    tOpts.majorRadiusMm = 45.0;
    tOpts.minorRadiusMm = 14.0;
    tOpts.majorSegs = 20;
    tOpts.minorSegs = 12;
    tOpts.center = {15.0, -20.0, 30.0};
    tOpts.axis = Eigen::Vector3d(0.25, -0.40, 1.0).normalized();
    const Wave2PrimitiveResult tRes = SubDWave2Primitives::makeTorus(tOpts);
    assert(tRes.ok);
    assert(tRes.stats.isClosedManifold);
    assert(tRes.stats.nonManifoldEdgeCount == 0ULL);
    assert(std::abs(tRes.stats.quadRatio - 1.0) <= 1e-12);
    const double torusExactVol = 2.0 * kPi * kPi * tOpts.majorRadiusMm * tOpts.minorRadiusMm * tOpts.minorRadiusMm;
    const double torusLimitVol = computeLimitClosedVolumeMm3(tRes.cage, 4);
    const double torusVolRelErr = std::abs(torusLimitVol - torusExactVol) / torusExactVol;
    std::cout << "  Torus: faces=" << tRes.stats.faceCount << " limitVol=" << torusLimitVol
              << " exact=" << torusExactVol << " relErr=" << (torusVolRelErr * 100.0) << "%" << std::endl;
    assert(torusLimitVol > 0.0); // Outward CCW normals verified by positive signed volume
    assert(torusVolRelErr <= 0.015);

    // 2. Pointed Cone (topRadiusMm == 0, pureQuadCap == true -> micro-ring + pure quad cap)
    ConePrimitiveOptions cOpts;
    cOpts.bottomRadiusMm = 28.0;
    cOpts.topRadiusMm = 0.0;
    cOpts.heightMm = 60.0;
    cOpts.radialSegs = 16;
    cOpts.heightSegs = 4;
    cOpts.capped = true;
    cOpts.pureQuadCap = true;
    cOpts.baseCenter = {-10.0, 25.0, 5.0};
    cOpts.axis = Eigen::Vector3d(0.3, 0.2, 0.93).normalized();
    const Wave2PrimitiveResult cRes = SubDWave2Primitives::makeCone(cOpts);
    assert(cRes.ok);
    assert(cRes.stats.isClosedManifold);
    assert(cRes.stats.nonManifoldEdgeCount == 0ULL);
    assert(std::abs(cRes.stats.quadRatio - 1.0) <= 1e-12);
    const double coneExactVol = (kPi * cOpts.heightMm / 3.0) * (cOpts.bottomRadiusMm * cOpts.bottomRadiusMm);
    const double coneLimitVol = computeLimitClosedVolumeMm3(cRes.cage, 4);
    const double coneVolRelErr = std::abs(coneLimitVol - coneExactVol) / coneExactVol;
    std::cout << "  Pointed Cone (pureQuadCap): faces=" << cRes.stats.faceCount << " limitVol=" << coneLimitVol
              << " exact=" << coneExactVol << " relErr=" << (coneVolRelErr * 100.0) << "%" << std::endl;
    assert(coneLimitVol > 0.0);
    assert(coneVolRelErr <= 0.015);

    // 3. Frustum Cone (bottomRadiusMm=30, topRadiusMm=14, pureQuadCap == true)
    ConePrimitiveOptions fOpts = cOpts;
    fOpts.bottomRadiusMm = 30.0;
    fOpts.topRadiusMm = 14.0;
    fOpts.heightMm = 50.0;
    fOpts.radialSegs = 16;
    const Wave2PrimitiveResult fRes = SubDWave2Primitives::makeCone(fOpts);
    assert(fRes.ok && fRes.stats.isClosedManifold && std::abs(fRes.stats.quadRatio - 1.0) <= 1e-12);
    const double frustumExactVol = (kPi * fOpts.heightMm / 3.0) *
        (fOpts.bottomRadiusMm * fOpts.bottomRadiusMm +
         fOpts.bottomRadiusMm * fOpts.topRadiusMm +
         fOpts.topRadiusMm * fOpts.topRadiusMm);
    const double frustumLimitVol = computeLimitClosedVolumeMm3(fRes.cage, 4);
    const double frustumRelErr = std::abs(frustumLimitVol - frustumExactVol) / frustumExactVol;
    std::cout << "  Frustum Cone: limitVol=" << frustumLimitVol << " exact=" << frustumExactVol
              << " relErr=" << (frustumRelErr * 100.0) << "%" << std::endl;
    assert(frustumRelErr <= 0.015);

    // 4. DrawOnPlane on 37 deg oblique 3D plane (never hardcoded XY!)
    const double ang37 = 37.0 * kPi / 180.0;
    const Eigen::Vector3d pOrigin(22.0, -15.0, 48.0);
    const Eigen::Vector3d pU(std::cos(ang37), 0.0, std::sin(ang37));
    const Eigen::Vector3d pV(-std::sin(ang37) * 0.5, std::sqrt(0.75), std::cos(ang37) * 0.5);
    const Eigen::Vector3d uHat = pU.normalized();
    const Eigen::Vector3d vHat = (pV - pV.dot(uHat) * uHat).normalized();
    const Eigen::Vector3d nHat = uHat.cross(vHat).normalized();

    // 4a. QuadPatch4Corner
    DrawOnPlaneOptions dQuad;
    dQuad.planeOrigin = pOrigin;
    dQuad.planeU = pU;
    dQuad.planeV = pV;
    dQuad.mode = DrawOnPlaneMode::QuadPatch4Corner;
    dQuad.nx = 5;
    dQuad.ny = 4;
    dQuad.polygon2D = {{0.0, 0.0}, {80.0, 5.0}, {72.0, 55.0}, {-8.0, 48.0}};
    const Wave2PrimitiveResult dqRes = SubDWave2Primitives::makeDrawOnPlane(dQuad);
    assert(dqRes.ok && dqRes.stats.isOpenManifold && dqRes.stats.nonManifoldEdgeCount == 0ULL);
    assert(std::abs(dqRes.stats.quadRatio - 1.0) <= 1e-12);
    assert(dqRes.stats.faceCount == 20ULL);
    for (const auto& pt : dqRes.cage.vertices()) {
        assert(std::abs((pt - pOrigin).dot(nHat)) <= 1e-9);
    }

    // 4b. PolygonGridFill on concave L-shaped 6-gon on 37 deg oblique plane
    DrawOnPlaneOptions dPoly = dQuad;
    dPoly.mode = DrawOnPlaneMode::PolygonGridFill;
    dPoly.nx = 6;
    dPoly.ny = 6;
    dPoly.polygon2D = {
        {0.0, 0.0}, {90.0, 0.0}, {90.0, 35.0},
        {40.0, 35.0}, {40.0, 80.0}, {0.0, 80.0}
    };
    const Wave2PrimitiveResult dpRes = SubDWave2Primitives::makeDrawOnPlane(dPoly);
    assert(dpRes.ok && dpRes.stats.isOpenManifold && dpRes.stats.nonManifoldEdgeCount == 0ULL);
    assert(std::abs(dpRes.stats.quadRatio - 1.0) <= 1e-12);
    assert(dpRes.stats.faceCount >= 6ULL);
    for (const auto& pt : dpRes.cage.vertices()) {
        assert(std::abs((pt - pOrigin).dot(nHat)) <= 1e-9);
    }
    // Verify OpenSubdivEvaluator initializes cleanly on DrawOnPlane output
    OpenSubdivEvaluator eval;
    std::string err;
    assert(eval.initialize(dpRes.cage, {}, &err));

    // 4c. Convex pentagon & triangle on same 37 deg oblique plane
    DrawOnPlaneOptions dPent = dPoly;
    dPent.polygon2D = {{0.0, 0.0}, {40.0, 0.0}, {52.0, 32.0}, {20.0, 52.0}, {-12.0, 30.0}};
    const Wave2PrimitiveResult dPentRes = SubDWave2Primitives::makeDrawOnPlane(dPent);
    assert(dPentRes.ok && dPentRes.stats.isOpenManifold && std::abs(dPentRes.stats.quadRatio - 1.0) <= 1e-12);
    for (const auto& pt : dPentRes.cage.vertices()) assert(std::abs((pt - pOrigin).dot(nHat)) <= 1e-9);

    DrawOnPlaneOptions dTri = dPoly;
    dTri.polygon2D = {{0.0, 0.0}, {50.0, 0.0}, {22.0, 44.0}};
    const Wave2PrimitiveResult dTriRes = SubDWave2Primitives::makeDrawOnPlane(dTri);
    assert(dTriRes.ok && dTriRes.stats.isOpenManifold && std::abs(dTriRes.stats.quadRatio - 1.0) <= 1e-12);
    for (const auto& pt : dTriRes.cage.vertices()) assert(std::abs((pt - pOrigin).dot(nHat)) <= 1e-9);

    std::cout << "  DrawOnPlane 37 deg (QuadPatch 20q, Concave L-Poly " << dpRes.stats.faceCount
              << "q, Pentagon " << dPentRes.stats.faceCount << "q, Tri " << dTriRes.stats.faceCount << "q): PASS" << std::endl;
}

void testGbSfW2_02_GeometricAlignment()
{
    std::cout << "[W2-S1-2] GB-SF-W2-02 Align Collinear, Parallel, Perpendicular & Equal Length + Pin protection..." << std::endl;

    // 1. Align Collinear (<= 1e-6 mm) with pinned vertex 0 displacement
    {
        SubDCage cage = SubDCage::makePlaneGrid(100.0, 60.0, 4, 2);
        // Perturb bottom row vertices 0..4 out of collinearity
        const std::vector<int> row = {0, 1, 2, 3, 4};
        cage.vertices()[1] += Eigen::Vector3d(0.0, 4.2, 2.5);
        cage.vertices()[2] += Eigen::Vector3d(0.0, -5.8, -1.7);
        cage.vertices()[3] += Eigen::Vector3d(0.0, 3.1, 4.0);
        cage.setVertexPinned(0, true);
        cage.setVertexPinned(4, true);
        const Eigen::Vector3d pin0Before = cage.vertices()[0];
        const Eigen::Vector3d pin4Before = cage.vertices()[4];

        AlignCollinearOptions cOpts;
        cOpts.uniformSpacing = true;
        cOpts.respectPinned = true;
        const AlignGeomResult res = SubDAlignGeomOps::alignCollinear(cage, row, cOpts);
        assert(res.ok);
        assert(res.maxResidualMm <= 1e-6);
        assert((cage.vertices()[0] - pin0Before).norm() == 0.0);
        assert((cage.vertices()[4] - pin4Before).norm() == 0.0);
        // Verify exact line and uniform spacing
        const Eigen::Vector3d dir = (pin4Before - pin0Before).normalized();
        const double totalL = (pin4Before - pin0Before).norm();
        for (size_t k = 0; k < row.size(); ++k) {
            const Eigen::Vector3d d = cage.vertices()[static_cast<size_t>(row[k])] - pin0Before;
            const double perp = (d - d.dot(dir) * dir).norm();
            assert(perp <= 1e-6);
            assert(std::abs(d.dot(dir) - totalL * (static_cast<double>(k) / 4.0)) <= 1e-6);
        }
        // Also test PCA collinear with 0 pinned & 1 pinned anchor
        SubDCage cagePca = SubDCage::makePlaneGrid(100.0, 60.0, 4, 2);
        cagePca.vertices()[1].y() += 5.0;
        cagePca.vertices()[2].z() -= 4.0;
        cagePca.vertices()[3].y() -= 3.0;
        cagePca.setVertexPinned(0, true);
        const Eigen::Vector3d p0Fix = cagePca.vertices()[0];
        const AlignGeomResult r1Pin = SubDAlignGeomOps::alignCollinear(cagePca, row);
        assert(r1Pin.ok && r1Pin.maxResidualMm <= 1e-6 && (cagePca.vertices()[0] - p0Fix).norm() == 0.0);

        cagePca.setVertexPinned(0, false);
        cagePca.vertices()[2].y() += 7.0;
        const AlignGeomResult r0Pin = SubDAlignGeomOps::alignCollinear(cagePca, row);
        assert(r0Pin.ok && r0Pin.maxResidualMm <= 1e-6);

        std::cout << "  Collinear: maxRes=" << res.maxResidualMm << " mm (pin drift=0)" << std::endl;
    }

    // 2. Align Parallel on linked chain of 3 edges (<= 0.01 deg) with pinned anchor
    {
        SubDCage cage = SubDCage::makePlaneGrid(120.0, 80.0, 4, 2);
        // Reference edge along tilted direction (0 -> 1 tilted in Y & Z)
        cage.vertices()[1] += Eigen::Vector3d(0.0, 12.0, 8.0);
        const EdgePair refEdge{0, 1};
        const Eigen::Vector3d uRef = (cage.vertices()[1] - cage.vertices()[0]).normalized();

        // Target linked chain on top row: (10,11), (11,12), (12,13) with perturbed coords
        cage.vertices()[11] += Eigen::Vector3d(2.0, -7.0, 5.0);
        cage.vertices()[12] += Eigen::Vector3d(-3.0, 9.0, -4.0);
        cage.vertices()[13] += Eigen::Vector3d(1.0, -5.0, 6.0);
        cage.setVertexPinned(10, true);
        const Eigen::Vector3d pin10Before = cage.vertices()[10];

        const std::vector<EdgePair> chain = {{10, 11}, {11, 12}, {12, 13}};
        const AlignGeomResult res = SubDAlignGeomOps::alignParallel(cage, refEdge, chain);
        assert(res.ok);
        assert(res.maxAngleErrorDeg <= 0.01);
        assert((cage.vertices()[10] - pin10Before).norm() == 0.0);
        for (const auto& ep : chain) {
            const Eigen::Vector3d e = (cage.vertices()[static_cast<size_t>(ep.second)] -
                                       cage.vertices()[static_cast<size_t>(ep.first)]).normalized();
            const double angDeg = std::acos(std::clamp(std::abs(e.dot(uRef)), 0.0, 1.0)) * kRadToDeg;
            assert(angDeg <= 0.01);
        }
        std::cout << "  Parallel chain: maxAngleErr=" << res.maxAngleErrorDeg << " deg" << std::endl;
    }

    // 3. Align Perpendicular on linked chain (90.0 +/- 0.01 deg) with pinned anchor
    {
        SubDCage cage = SubDCage::makePlaneGrid(120.0, 80.0, 4, 2);
        cage.vertices()[1] += Eigen::Vector3d(0.0, 10.0, 5.0);
        const EdgePair refEdge{0, 1};
        const Eigen::Vector3d uRef = (cage.vertices()[1] - cage.vertices()[0]).normalized();

        // Target vertical/diagonal chain: (2, 7), (7, 12)
        cage.vertices()[7] += Eigen::Vector3d(8.0, 0.0, 4.0);
        cage.vertices()[12] += Eigen::Vector3d(-6.0, 0.0, -5.0);
        cage.setVertexPinned(2, true);
        const Eigen::Vector3d pin2Before = cage.vertices()[2];

        const std::vector<EdgePair> chain = {{2, 7}, {7, 12}};
        const AlignGeomResult res = SubDAlignGeomOps::alignPerpendicular(cage, refEdge, chain);
        assert(res.ok);
        assert(res.maxAngleErrorDeg <= 0.01);
        assert((cage.vertices()[2] - pin2Before).norm() == 0.0);
        for (const auto& ep : chain) {
            const Eigen::Vector3d e = (cage.vertices()[static_cast<size_t>(ep.second)] -
                                       cage.vertices()[static_cast<size_t>(ep.first)]).normalized();
            const double angDeg = std::acos(std::clamp(e.dot(uRef), -1.0, 1.0)) * kRadToDeg;
            assert(std::abs(angDeg - 90.0) <= 0.01);
        }
        std::cout << "  Perpendicular chain: maxAngleErr=" << res.maxAngleErrorDeg << " deg" << std::endl;
    }

    // 4. Align Equal Length on 4-edge linked chain (<= 0.01 mm) with pinned vertex
    {
        SubDCage cage = SubDCage::makePlaneGrid(120.0, 60.0, 4, 2);
        // Make chain edges (0,1), (1,2), (2,3), (3,4) unequal: ~18, ~42, ~22, ~38 mm
        cage.vertices()[1].x() = -42.0;
        cage.vertices()[2].x() = 0.0;
        cage.vertices()[2].y() = -24.0;
        cage.vertices()[3].x() = 22.0;
        cage.setVertexPinned(0, true);
        const Eigen::Vector3d pin0Before = cage.vertices()[0];

        const std::vector<EdgePair> chain = {{0, 1}, {1, 2}, {2, 3}, {3, 4}};
        const AlignGeomResult res = SubDAlignGeomOps::alignEqualLength(cage, chain, EqualLengthMode::TargetMm, 30.0);
        assert(res.ok);
        assert(res.maxResidualMm <= 0.01);
        assert((cage.vertices()[0] - pin0Before).norm() == 0.0);
        for (const auto& ep : chain) {
            const double len = (cage.vertices()[static_cast<size_t>(ep.second)] -
                                cage.vertices()[static_cast<size_t>(ep.first)]).norm();
            assert(std::abs(len - 30.0) <= 0.01);
        }

        // Also test Mean & ReferenceFirst modes on fresh unequal chains
        SubDCage cageMean = SubDCage::makePlaneGrid(120.0, 60.0, 4, 2);
        cageMean.vertices()[1].x() = -45.0;
        cageMean.vertices()[3].x() = 48.0;
        const AlignGeomResult resMean = SubDAlignGeomOps::alignEqualLength(cageMean, chain, EqualLengthMode::Mean);
        assert(resMean.ok && resMean.maxResidualMm <= 0.01);

        SubDCage cageRef = SubDCage::makePlaneGrid(120.0, 60.0, 4, 2);
        cageRef.vertices()[1].x() = -40.0; // first edge length = 20.0 mm
        cageRef.vertices()[3].x() = 42.0;
        const double refLen0 = (cageRef.vertices()[1] - cageRef.vertices()[0]).norm();
        const AlignGeomResult resRef = SubDAlignGeomOps::alignEqualLength(cageRef, chain, EqualLengthMode::ReferenceFirst);
        assert(resRef.ok && resRef.maxResidualMm <= 0.01);
        for (const auto& ep : chain) {
            const double l = (cageRef.vertices()[static_cast<size_t>(ep.second)] -
                              cageRef.vertices()[static_cast<size_t>(ep.first)]).norm();
            assert(std::abs(l - refLen0) <= 0.01);
        }
        std::cout << "  EqualLength (4-edge chain): maxRes=" << res.maxResidualMm
                  << " mm, iters=" << res.iterations << std::endl;
    }
}

void testGbSfW2_03_DeformersAndRmf()
{
    std::cout << "[W2-S1-3] GB-SF-W2-03 Bend 90 deg, Twist 45 deg, Taper 0.6, Hinge 3 steps & Curve Deform RMF..." << std::endl;

    // 1. Bend 90 deg preserving neutral axis arc length <= 0.01 mm
    {
        SubDCage strip = SubDCage::makePlaneGrid(100.0, 20.0, 20, 2);
        // Shift X from [-50, 50] to [0, 100] so neutral axis is y=0, z=0, x in [0, 100]
        for (auto& v : strip.vertices()) v.x() += 50.0;

        BendDeformOptions bOpts;
        bOpts.origin = {0.0, 0.0, 0.0};
        bOpts.spineAxis = Eigen::Vector3d::UnitX();
        bOpts.bendDir = Eigen::Vector3d::UnitZ();
        bOpts.angleDeg = 90.0;
        bOpts.useBounds = true;
        bOpts.minBoundMm = 0.0;
        bOpts.maxBoundMm = 100.0;
        const CageDeformResult bRes = SubDCageDeformers::deformBend(strip, bOpts);
        assert(bRes.ok && bRes.stats.isOpenManifold && std::abs(bRes.stats.quadRatio - 1.0) <= 1e-12);

        // Measure chord arc length along center row (j == 1 -> y == 0, 21 vertices: i=0..20)
        // Exact arc length of quarter circle of radius R = 100/(pi/2) = 63.661977 mm is 100.0 mm.
        // Verify exact radius R at every centerline vertex AND total true arc length!
        const double R = 100.0 / (0.5 * kPi);
        const Eigen::Vector3d center(0.0, 0.0, R);
        double maxRadialErr = 0.0;
        double sumExactArc = 0.0;
        const int stride = 21;
        for (int i = 0; i <= 20; ++i) {
            const Eigen::Vector3d& p = bRes.cage.vertices()[static_cast<size_t>(stride + i)];
            maxRadialErr = std::max(maxRadialErr, std::abs((p - center).norm() - R));
            if (i > 0) {
                const Eigen::Vector3d& prev = bRes.cage.vertices()[static_cast<size_t>(stride + i - 1)];
                const double chord = (p - prev).norm();
                const double dPhi = 2.0 * std::asin(std::clamp(chord / (2.0 * R), 0.0, 1.0));
                sumExactArc += R * dPhi;
            }
        }
        const double arcErr = std::abs(sumExactArc - 100.0);
        std::cout << "  Bend 90 deg: neutralArcErr=" << arcErr << " mm, maxRadialErr=" << maxRadialErr << " mm" << std::endl;
        assert(arcErr <= 0.01);
        assert(maxRadialErr <= 1e-9);
    }

    // 2. Twist 45 deg
    {
        SubDCage box = SubDCage::makeBox(30.0, 20.0, 80.0, 2, 2, 8);
        TwistDeformOptions twOpts;
        twOpts.origin = {0.0, 0.0, 0.0};
        twOpts.twistAxis = Eigen::Vector3d::UnitZ();
        twOpts.totalAngleDeg = 45.0;
        const CageDeformResult twRes = SubDCageDeformers::deformTwist(box, twOpts);
        assert(twRes.ok && twRes.stats.isClosedManifold && std::abs(twRes.stats.quadRatio - 1.0) <= 1e-12);

        // Verify bottom (z==0) rotated 0 deg and top (z==80) rotated +45 deg around Z
        for (size_t i = 0; i < box.vertexCount(); ++i) {
            const auto& p0 = box.vertices()[i];
            const auto& p1 = twRes.cage.vertices()[i];
            if (std::abs(p0.z()) <= 1e-6) {
                assert((p1 - p0).norm() <= 1e-9);
            } else if (std::abs(p0.z() - 80.0) <= 1e-6 && std::hypot(p0.x(), p0.y()) > 1.0) {
                const double a0 = std::atan2(p0.y(), p0.x());
                const double a1 = std::atan2(p1.y(), p1.x());
                double da = (a1 - a0) * kRadToDeg;
                while (da > 180.0) da -= 360.0;
                while (da < -180.0) da += 360.0;
                assert(std::abs(da - 45.0) <= 1e-6);
            }
        }
        std::cout << "  Twist 45 deg: PASS" << std::endl;
    }

    // 3. Taper 0.6
    {
        SubDCage box = SubDCage::makeBox(40.0, 40.0, 80.0, 2, 2, 4);
        TaperDeformOptions tpOpts;
        tpOpts.origin = {0.0, 0.0, 0.0};
        tpOpts.taperAxis = Eigen::Vector3d::UnitZ();
        tpOpts.startScale = 1.0;
        tpOpts.endScale = 0.6;
        const CageDeformResult tpRes = SubDCageDeformers::deformTaper(box, tpOpts);
        assert(tpRes.ok && tpRes.stats.isClosedManifold && std::abs(tpRes.stats.quadRatio - 1.0) <= 1e-12);
        for (size_t i = 0; i < box.vertexCount(); ++i) {
            const auto& p0 = box.vertices()[i];
            const auto& p1 = tpRes.cage.vertices()[i];
            if (std::abs(p0.z() - 80.0) <= 1e-6) {
                assert(std::abs(p1.x() - 0.6 * p0.x()) <= 1e-9);
                assert(std::abs(p1.y() - 0.6 * p0.y()) <= 1e-9);
            }
        }
        std::cout << "  Taper 0.6: PASS" << std::endl;
    }

    // 4. Hinge 3 steps (external axis AND on-edge axis): 100% quad, nonManifold == 0
    {
        SubDCage box = SubDCage::makeBox(40.0, 40.0, 40.0, 2, 2, 2);
        // Find top faces (group == 2, all z == 40)
        std::vector<int> topFaces;
        for (int f = 0; f < static_cast<int>(box.faceCount()); ++f) {
            if (box.faceBoundaryGroup(f) == 2) topFaces.push_back(f);
        }
        assert(topFaces.size() == 4ULL);

        // 4a. External hinge at x = 35, z = 40 along +Y, angle +90 deg bends top faces outward (+Z -> +X)
        HingeDeformOptions hOpts;
        hOpts.faceIndices = topFaces;
        hOpts.hingeP0 = {35.0, -20.0, 40.0};
        hOpts.hingeP1 = {35.0,  20.0, 40.0};
        hOpts.angleDeg = 90.0;
        hOpts.steps = 3;
        const CageDeformResult hRes = SubDCageDeformers::deformHinge(box, hOpts);
        assert(hRes.ok);
        assert(hRes.stats.isClosedManifold);
        assert(hRes.stats.nonManifoldEdgeCount == 0ULL);
        assert(std::abs(hRes.stats.quadRatio - 1.0) <= 1e-12);
        // Added 3 steps * 8 boundary edges = 24 new side quads!
        assert(hRes.stats.faceCount == box.faceCount() + 24ULL);
        OpenSubdivEvaluator eval;
        std::string err;
        assert(eval.initialize(hRes.cage, {}, &err));

        // 4b. On-edge hinge right along x = 20, z = 40
        HingeDeformOptions hOnEdge = hOpts;
        hOnEdge.hingeP0 = {20.0, -20.0, 40.0};
        hOnEdge.hingeP1 = {20.0,  20.0, 40.0};
        const CageDeformResult hEdgeRes = SubDCageDeformers::deformHinge(box, hOnEdge);
        assert(hEdgeRes.ok && hEdgeRes.stats.isClosedManifold);
        assert(hEdgeRes.stats.nonManifoldEdgeCount == 0ULL);
        assert(std::abs(hEdgeRes.stats.quadRatio - 1.0) <= 1e-12);
        assert(eval.initialize(hEdgeRes.cage, {}, &err));
        std::cout << "  Hinge 3 steps (external & on-edge): faces=" << hRes.stats.faceCount
                  << ", quadRatio=100%, nonManifold=0" << std::endl;
    }

    // 5. Curve Deform with Bishop RMF on a 3D S-curve with inflection point (0 Frenet flip!)
    {
        const int nX = 24;
        SubDCage bar = SubDCage::makeBox(120.0, 10.0, 10.0, nX, 1, 1);
        CurveDeformOptions cOpts;
        cOpts.sourceOrigin = {-60.0, 0.0, 5.0};
        cOpts.sourceAxis = Eigen::Vector3d::UnitX();
        cOpts.sourceUp = Eigen::Vector3d::UnitZ();
        cOpts.fitFullCurveLength = true;
        // 3D S-curve: inflects cleanly at t = 0.5 where curvature changes sign (Frenet flips 180 deg here!)
        const int nCurvePts = 41;
        for (int k = 0; k < nCurvePts; ++k) {
            const double t = static_cast<double>(k) / static_cast<double>(nCurvePts - 1);
            const double x = t * 140.0;
            const double y = 30.0 * std::sin(2.0 * kPi * t);
            const double z = 12.0 * std::sin(kPi * t);
            cOpts.curvePoints.emplace_back(x, y, z);
        }
        const CageDeformResult cRes = SubDCageDeformers::deformAlongCurve(bar, cOpts);
        assert(cRes.ok);
        assert(cRes.stats.isClosedManifold);
        assert(cRes.stats.nonManifoldEdgeCount == 0ULL);
        assert(std::abs(cRes.stats.quadRatio - 1.0) <= 1e-12);
        assert(cRes.maxTwistJumpDeg < 5.0);

        // Explicitly measure transverse "up" vector at every cross-section i=0..nX along the deformed bar:
        // If Frenet flipped 180 deg at the inflection point, dot(up[i], up[i+1]) would drop near -1.0!
        std::vector<Eigen::Vector3d> secUp(static_cast<size_t>(nX + 1));
        for (int i = 0; i <= nX; ++i) {
            const double targetX = -60.0 + 120.0 * (static_cast<double>(i) / nX);
            Eigen::Vector3d botMean = Eigen::Vector3d::Zero();
            Eigen::Vector3d topMean = Eigen::Vector3d::Zero();
            int botCnt = 0, topCnt = 0;
            for (size_t vi = 0; vi < bar.vertexCount(); ++vi) {
                if (std::abs(bar.vertices()[vi].x() - targetX) > 1e-4) continue;
                if (bar.vertices()[vi].z() < 5.0) { botMean += cRes.cage.vertices()[vi]; botCnt++; }
                else { topMean += cRes.cage.vertices()[vi]; topCnt++; }
            }
            assert(botCnt > 0 && topCnt > 0);
            secUp[static_cast<size_t>(i)] = ((topMean / topCnt) - (botMean / botCnt)).normalized();
        }
        double maxSecStepDeg = 0.0;
        for (int i = 0; i < nX; ++i) {
            const double d = std::clamp(secUp[static_cast<size_t>(i)].dot(secUp[static_cast<size_t>(i + 1)]), -1.0, 1.0);
            maxSecStepDeg = std::max(maxSecStepDeg, std::acos(d) * kRadToDeg);
        }
        std::cout << "  Curve Deform (3D S-Curve Bishop RMF): maxTwistJumpDeg=" << cRes.maxTwistJumpDeg
                  << " deg, maxCrossSectionStepDeg=" << maxSecStepDeg << " deg (0 Frenet flip!)" << std::endl;
        assert(maxSecStepDeg < 20.0); // Zero 180-deg flip!
    }
}

void testGbSfW2_04_QuadizeMixedMesh()
{
    std::cout << "[W2-S1-4] GB-SF-W2-04 Quadize (40% tris + 20% pentagons + 40% quads, creases=10, Pins)..." << std::endl;

    // Build a 10-face planar/curved manifold cage with EXACT composition:
    //   - 4 triangles (40%)
    //   - 2 pentagons (20%)
    //   - 4 quads (40%)
    // Strategy: start from a 4x2 grid of 8 quads (x in [0..40], y in [0..20]):
    //   - Split 2 quads diagonally -> 4 triangles (40% of 10 faces!)
    //   - Keep 4 quads -> 4 quads (40% of 10 faces!)
    //   - Insert a midpoint vertex along the outer boundary edge of 2 boundary quads -> 2 pentagons (20% of 10 faces!)
    // Total faces = 4 + 4 + 2 = 10 faces (40% tri, 20% pentagon, 40% quad)!
    SubDCage mixed;
    // Grid (5 cols x 3 rows) = 15 vertices
    for (int j = 0; j <= 2; ++j) {
        for (int i = 0; i <= 4; ++i) {
            const double x = i * 10.0;
            const double y = j * 10.0;
            const double z = 3.0 * std::sin(kPi * x / 40.0) * std::sin(kPi * y / 20.0);
            mixed.addVertex({x, y, z});
        }
    }
    auto vid = [](int i, int j) { return j * 5 + i; };
    // Add 2 extra boundary midpoints on top boundary (y=20) for cols 2 and 3 to form 2 pentagons
    const int midTop2 = mixed.addVertex({25.0, 20.0, 0.0});
    const int midTop3 = mixed.addVertex({35.0, 20.0, 0.0});

    // Col 0, Row 0 & Row 1: split each quad into 2 triangles (4 triangles total = 40%)
    mixed.addFace({vid(0, 0), vid(1, 0), vid(1, 1)}, 10);
    mixed.addFace({vid(0, 0), vid(1, 1), vid(0, 1)}, 10);
    mixed.addFace({vid(0, 1), vid(1, 1), vid(1, 2)}, 10);
    mixed.addFace({vid(0, 1), vid(1, 2), vid(0, 2)}, 10);

    // Col 1 (Row 0, Row 1) and Col 2..3 (Row 0): 4 quads (40%)
    mixed.addFace({vid(1, 0), vid(2, 0), vid(2, 1), vid(1, 1)}, 20);
    mixed.addFace({vid(1, 1), vid(2, 1), vid(2, 2), vid(1, 2)}, 20);
    mixed.addFace({vid(2, 0), vid(3, 0), vid(3, 1), vid(2, 1)}, 20);
    mixed.addFace({vid(3, 0), vid(4, 0), vid(4, 1), vid(3, 1)}, 20);

    // Col 2..3 (Row 1): 2 pentagons (20%)
    mixed.addFace({vid(2, 1), vid(3, 1), vid(3, 2), midTop2, vid(2, 2)}, 30);
    mixed.addFace({vid(3, 1), vid(4, 1), vid(4, 2), midTop3, vid(3, 2)}, 30);

    // Add hard creases (sharpness = 10.0) on diagonal AND interior/boundary edges + Pin + FreePull
    mixed.setEdgeCrease(vid(0, 0), vid(1, 1), SubDCage::kHardCreaseSharpness); // diagonal between two tris -> must NOT be broken!
    mixed.setEdgeCrease(vid(2, 0), vid(2, 1), SubDCage::kHardCreaseSharpness);
    mixed.setEdgeCrease(vid(2, 1), vid(2, 2), SubDCage::kHardCreaseSharpness);
    mixed.setVertexPinned(vid(0, 0), true);
    mixed.setVertexPinned(vid(2, 1), true);
    mixed.setVertexPinned(vid(4, 2), true);
    mixed.setVertexFreePull(vid(3, 1), true);

    CageTopologyStats inStats{};
    assert(mixed.validate(inStats));
    assert(inStats.faceCount == 10ULL && inStats.quadFaceCount == 4ULL); // 40% quad, 40% tri, 20% pentagon!

    const QuadizeResult qRes = SubDQuadizeOps::quadizeCage(mixed);
    assert(qRes.ok);
    assert(std::abs(qRes.stats.quadRatio - 1.0) <= 1e-12); // 100% quad!
    assert(qRes.stats.nonManifoldEdgeCount == 0ULL);
    assert(qRes.stats.isOpenManifold);
    assert(qRes.pairedTriangleQuads >= 1); // Uncreased diagonal triangle pair (vid(0,1)-vid(1,2)) paired in Phase 1!
    assert(qRes.usedPhase2Subdivision);    // Remaining creased tris + pentagons resolved cleanly in Phase 2!

    // Verify 100% hard crease preservation (exact total length of hard crease edges == input hard crease length!)
    auto sumHardCreaseLen = [](const SubDCage& c) {
        double sum = 0.0;
        for (const auto& kv : c.edgeCreases()) {
            if (kv.second >= SubDCage::kHardCreaseSharpness - 1e-6) {
                const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
                sum += (c.vertices()[static_cast<size_t>(b)] - c.vertices()[static_cast<size_t>(a)]).norm();
            }
        }
        return sum;
    };
    const double inCreaseLen = sumHardCreaseLen(mixed);
    const double outCreaseLen = sumHardCreaseLen(qRes.cage);
    assert(std::abs(outCreaseLen - inCreaseLen) <= 1e-6);

    // Verify 100% Pin preservation at exact 0.000 mm coordinates!
    for (int pv : mixed.pinnedVertices()) {
        const Eigen::Vector3d& pOrig = mixed.vertices()[static_cast<size_t>(pv)];
        bool foundExact = false;
        for (int opv : qRes.cage.pinnedVertices()) {
            if ((qRes.cage.vertices()[static_cast<size_t>(opv)] - pOrig).norm() <= 1e-9) {
                foundExact = true;
                break;
            }
        }
        assert(foundExact);
    }
    assert(!qRes.cage.freePullVertices().empty());

    // Verify OpenSubdivEvaluator initializes cleanly on quadized cage
    OpenSubdivEvaluator eval;
    std::string err;
    assert(eval.initialize(qRes.cage, {}, &err));

    // Also verify pure Phase-1 triangle pairing (4 tris -> 2 quads with ZERO Phase-2 subdivision!)
    SubDCage triOnly;
    triOnly.addVertex({0, 0, 0});
    triOnly.addVertex({10, 0, 0});
    triOnly.addVertex({20, 0, 0});
    triOnly.addVertex({0, 10, 0});
    triOnly.addVertex({10, 10, 0});
    triOnly.addVertex({20, 10, 0});
    triOnly.addFace({0, 1, 4});
    triOnly.addFace({0, 4, 3});
    triOnly.addFace({1, 2, 5});
    triOnly.addFace({1, 5, 4});
    const QuadizeResult qPure = SubDQuadizeOps::quadizeCage(triOnly);
    assert(qPure.ok && std::abs(qPure.stats.quadRatio - 1.0) <= 1e-12 && !qPure.usedPhase2Subdivision);
    assert(qPure.stats.faceCount == 2ULL && qPure.pairedTriangleQuads == 2);

    // Also verify closed-manifold mixed cage (triangulated box -> 100% closed quad manifold!)
    SubDCage closedMixed = SubDCage::makeBox(30.0, 30.0, 30.0, 1, 1, 1);
    const std::vector<int> f0 = closedMixed.faces()[0];
    closedMixed.faces()[0] = {f0[0], f0[1], f0[2]};
    closedMixed.addFace({f0[0], f0[2], f0[3]}, 1);
    closedMixed.setEdgeCrease(f0[0], f0[2], SubDCage::kHardCreaseSharpness); // force Phase 2 on closed mesh!
    const QuadizeResult qClosed = SubDQuadizeOps::quadizeCage(closedMixed);
    assert(qClosed.ok && qClosed.stats.isClosedManifold && qClosed.stats.nonManifoldEdgeCount == 0ULL);
    assert(std::abs(qClosed.stats.quadRatio - 1.0) <= 1e-12);
    std::cout << "  Quadize: mixed(10f -> " << qRes.stats.faceCount << "q, 100% quad, creaseLen=" << outCreaseLen
              << "==" << inCreaseLen << "), pureTriPair(4t -> 2q), closedMixed(" << qClosed.stats.faceCount << "q): PASS" << std::endl;
}

void testGbSfW2_Neg01_ErrorCodesAndZeroMutation()
{
    std::cout << "[W2-S1-5] GB-SF-W2-NEG-01 Negative error codes & 0 cage mutation..." << std::endl;

    // 1. Torus invalid params (r >= R, negative, low segs, NaN)
    {
        TorusPrimitiveOptions bad1; bad1.majorRadiusMm = 10.0; bad1.minorRadiusMm = 10.0;
        const auto r1 = SubDWave2Primitives::makeTorus(bad1);
        assert(!r1.ok && r1.diagnosticCode == "ERR_INVALID_TORUS_PARAMS");

        TorusPrimitiveOptions bad2; bad2.majorRadiusMm = 20.0; bad2.minorRadiusMm = -2.0;
        const auto r2 = SubDWave2Primitives::makeTorus(bad2);
        assert(!r2.ok && r2.diagnosticCode == "ERR_INVALID_TORUS_PARAMS");

        TorusPrimitiveOptions bad3; bad3.majorSegs = 5;
        const auto r3 = SubDWave2Primitives::makeTorus(bad3);
        assert(!r3.ok && r3.diagnosticCode == "ERR_INVALID_TORUS_PARAMS");

        TorusPrimitiveOptions bad4; bad4.majorRadiusMm = std::numeric_limits<double>::quiet_NaN();
        const auto r4 = SubDWave2Primitives::makeTorus(bad4);
        assert(!r4.ok && r4.diagnosticCode == "ERR_INVALID_TORUS_PARAMS");
    }

    // 2. Cone invalid params (h <= 0, both radii == 0, odd radialSegs with pureQuadCap, heightSegs < 2)
    {
        ConePrimitiveOptions c1; c1.heightMm = 0.0;
        assert(!SubDWave2Primitives::makeCone(c1).ok &&
               SubDWave2Primitives::makeCone(c1).diagnosticCode == "ERR_INVALID_CONE_PARAMS");

        ConePrimitiveOptions c2; c2.bottomRadiusMm = 0.0; c2.topRadiusMm = 0.0;
        assert(!SubDWave2Primitives::makeCone(c2).ok &&
               SubDWave2Primitives::makeCone(c2).diagnosticCode == "ERR_INVALID_CONE_PARAMS");

        ConePrimitiveOptions c3; c3.radialSegs = 7; c3.pureQuadCap = true;
        assert(!SubDWave2Primitives::makeCone(c3).ok &&
               SubDWave2Primitives::makeCone(c3).diagnosticCode == "ERR_INVALID_CONE_PARAMS");

        ConePrimitiveOptions c4; c4.heightSegs = 1;
        assert(!SubDWave2Primitives::makeCone(c4).ok &&
               SubDWave2Primitives::makeCone(c4).diagnosticCode == "ERR_INVALID_CONE_PARAMS");
    }

    // 3. DrawOnPlane invalid params (< 3 pts, self-intersecting bowtie, collinear plane axes)
    {
        DrawOnPlaneOptions d1;
        d1.polygon2D = {{0.0, 0.0}, {10.0, 0.0}};
        const auto r1 = SubDWave2Primitives::makeDrawOnPlane(d1);
        assert(!r1.ok && r1.diagnosticCode == "ERR_INVALID_DRAW_ON_PLANE");

        // Bowtie self-intersecting polygon
        DrawOnPlaneOptions d2;
        d2.polygon2D = {{0.0, 0.0}, {20.0, 20.0}, {20.0, 0.0}, {0.0, 20.0}};
        const auto r2 = SubDWave2Primitives::makeDrawOnPlane(d2);
        assert(!r2.ok && r2.diagnosticCode == "ERR_INVALID_DRAW_ON_PLANE");

        // Collinear plane U and V
        DrawOnPlaneOptions d3;
        d3.planeU = {1.0, 0.0, 0.0};
        d3.planeV = {2.0, 0.0, 0.0};
        d3.polygon2D = {{0, 0}, {10, 0}, {10, 10}, {0, 10}};
        const auto r3 = SubDWave2Primitives::makeDrawOnPlane(d3);
        assert(!r3.ok && r3.diagnosticCode == "ERR_INVALID_DRAW_ON_PLANE");
    }

    // 4. Taper degenerate scale (<= 0.05) -> ERR_DEFORM_DEGENERATE_SCALE
    {
        SubDCage box = SubDCage::makeBox(20.0, 20.0, 40.0, 2, 2, 2);
        TaperDeformOptions tBad;
        tBad.endScale = 0.0;
        const auto r1 = SubDCageDeformers::deformTaper(box, tBad);
        assert(!r1.ok && r1.diagnosticCode == "ERR_DEFORM_DEGENERATE_SCALE");

        tBad.endScale = 0.05; // strictly must be > 0.05
        const auto r2 = SubDCageDeformers::deformTaper(box, tBad);
        assert(!r2.ok && r2.diagnosticCode == "ERR_DEFORM_DEGENERATE_SCALE");
    }

    // 5. Align degenerate zero-length edge -> ERR_ALIGN_DEGENERATE_EDGE + ZERO mutation on cage!
    {
        SubDCage cage = SubDCage::makePlaneGrid(40.0, 40.0, 2, 2);
        cage.vertices()[1] = cage.vertices()[0]; // Zero-length reference edge (0, 1)
        const SubDCage snapshot = cage;

        const auto rp = SubDAlignGeomOps::alignParallel(cage, {0, 1}, {{3, 4}});
        assert(!rp.ok && rp.diagnosticCode == "ERR_ALIGN_DEGENERATE_EDGE");
        assert(maxCageVertexDeltaMm(cage, snapshot) == 0.0);

        const auto rPerp = SubDAlignGeomOps::alignPerpendicular(cage, {0, 1}, {{3, 4}});
        assert(!rPerp.ok && rPerp.diagnosticCode == "ERR_ALIGN_DEGENERATE_EDGE");
        assert(maxCageVertexDeltaMm(cage, snapshot) == 0.0);

        const auto rEq = SubDAlignGeomOps::alignEqualLength(cage, {{0, 1}, {3, 4}}, EqualLengthMode::Mean);
        assert(!rEq.ok && rEq.diagnosticCode == "ERR_ALIGN_DEGENERATE_EDGE");
        assert(maxCageVertexDeltaMm(cage, snapshot) == 0.0);

        const auto rCol = SubDAlignGeomOps::alignCollinear(cage, {0, 1});
        assert(!rCol.ok && rCol.diagnosticCode == "ERR_ALIGN_DEGENERATE_EDGE");
        assert(maxCageVertexDeltaMm(cage, snapshot) == 0.0);
    }

    std::cout << "  All negative ERR_* codes & 0-mutation verified: PASS" << std::endl;
}

void testReviewerAdversarialProbesW2S1()
{
    std::cout << "[W2-S1-6] Reviewer Adversarial Edge-Case Probes..." << std::endl;
    int failures = 0;
    auto check = [&](const char* name, bool cond) {
        if (!cond) {
            std::cout << "  [FAIL] " << name << std::endl;
            failures++;
        } else {
            std::cout << "  [OK]   " << name << std::endl;
        }
    };

    // Probe 1: DrawOnPlane QuadPatch4Corner concave/folded dart quad must be rejected!
    {
        DrawOnPlaneOptions d;
        d.mode = DrawOnPlaneMode::QuadPatch4Corner;
        d.nx = 1; d.ny = 1;
        d.polygon2D = {{0.0, 0.0}, {10.0, 0.0}, {10.0, 10.0}, {9.0, 1.0}};
        const auto r = SubDWave2Primitives::makeDrawOnPlane(d);
        check("DrawOnPlane QuadPatch4Corner rejects concave dart quad", !r.ok && r.diagnosticCode == "ERR_INVALID_DRAW_ON_PLANE");
    }

    // Probe 2: DrawOnPlane backtracking 180-deg adjacent overlapping edges must be rejected!
    {
        DrawOnPlaneOptions d;
        d.mode = DrawOnPlaneMode::PolygonGridFill;
        d.nx = 4; d.ny = 4;
        d.polygon2D = {{0.0, 0.0}, {10.0, 0.0}, {5.0, 0.0}, {5.0, 10.0}, {0.0, 10.0}};
        const auto r = SubDWave2Primitives::makeDrawOnPlane(d);
        check("DrawOnPlane rejects 180-deg backtracking adjacent edges", !r.ok && r.diagnosticCode == "ERR_INVALID_DRAW_ON_PLANE");
    }

    // Probe 3: DrawOnPlane polygon with collinear consecutive vertices on edge
    {
        DrawOnPlaneOptions d;
        d.mode = DrawOnPlaneMode::PolygonGridFill;
        d.nx = 4; d.ny = 4;
        d.polygon2D = {{0.0, 0.0}, {10.0, 0.0}, {20.0, 0.0}, {20.0, 20.0}, {10.0, 20.0}, {0.0, 20.0}};
        const auto r = SubDWave2Primitives::makeDrawOnPlane(d);
        double minFaceArea = 1e9;
        if (r.ok) {
            for (const auto& f : r.cage.faces()) {
                const auto& p0 = r.cage.vertices()[static_cast<size_t>(f[0])];
                const auto& p1 = r.cage.vertices()[static_cast<size_t>(f[1])];
                const auto& p2 = r.cage.vertices()[static_cast<size_t>(f[2])];
                const auto& p3 = r.cage.vertices()[static_cast<size_t>(f[3])];
                const double a = 0.5 * ((p1 - p0).cross(p2 - p0).norm() + (p2 - p0).cross(p3 - p0).norm());
                minFaceArea = std::min(minFaceArea, a);
            }
        }
        check("DrawOnPlane handles collinear consecutive vertices without zero-area faces",
              r.ok && std::abs(r.stats.quadRatio - 1.0) <= 1e-12 && minFaceArea > 1e-3);
    }

    // Probe 4: DrawOnPlane rotated 45-deg diamond must preserve polygon area (not chop off corners!)
    {
        DrawOnPlaneOptions d;
        d.mode = DrawOnPlaneMode::PolygonGridFill;
        d.nx = 4; d.ny = 4;
        d.polygon2D = {{0.0, -20.0}, {20.0, 0.0}, {0.0, 20.0}, {-20.0, 0.0}}; // exact area = 800 mm^2
        const auto r = SubDWave2Primitives::makeDrawOnPlane(d);
        double areaSum = 0.0;
        if (r.ok) {
            for (const auto& f : r.cage.faces()) {
                const auto& p0 = r.cage.vertices()[static_cast<size_t>(f[0])];
                const auto& p1 = r.cage.vertices()[static_cast<size_t>(f[1])];
                const auto& p2 = r.cage.vertices()[static_cast<size_t>(f[2])];
                const auto& p3 = r.cage.vertices()[static_cast<size_t>(f[3])];
                areaSum += 0.5 * ((p1 - p0).cross(p2 - p0).norm() + (p2 - p0).cross(p3 - p0).norm());
            }
        }
        std::cout << "    Diamond area=" << areaSum << " vs exact=800.0" << std::endl;
        check("DrawOnPlane rotated diamond preserves area within 5%", r.ok && std::abs(areaSum - 800.0) / 800.0 <= 0.05);
    }

    // Probe 5: Inverted Cone (bottomRadiusMm == 0, topRadiusMm == 25, pureQuadCap)
    {
        ConePrimitiveOptions invC;
        invC.bottomRadiusMm = 0.0;
        invC.topRadiusMm = 25.0;
        invC.heightMm = 50.0;
        invC.radialSegs = 16;
        invC.heightSegs = 4;
        invC.capped = true;
        invC.pureQuadCap = true;
        const auto r = SubDWave2Primitives::makeCone(invC);
        const double exactVol = (kPi * 50.0 / 3.0) * (25.0 * 25.0);
        const double vol = r.ok ? computeLimitClosedVolumeMm3(r.cage, 4) : 0.0;
        check("Inverted cone (bottomRadius=0, pureQuadCap) outward volume <= 1.5%",
              r.ok && r.stats.isClosedManifold && std::abs(r.stats.quadRatio - 1.0) <= 1e-12 &&
              vol > 0.0 && std::abs(vol - exactVol) / exactVol <= 0.015);
    }

    // Probe 6: alignCollinear with 3 non-collinear pinned vertices + perturbed free vertex -> reject cleanly & 0 mutation!
    {
        SubDCage cage = SubDCage::makePlaneGrid(100.0, 60.0, 4, 2);
        cage.vertices()[1].y() += 7.0; // Free vertex perturbed so mutation is detectable!
        cage.vertices()[2].y() += 20.0;
        cage.setVertexPinned(0, true);
        cage.setVertexPinned(2, true);
        cage.setVertexPinned(4, true);
        const SubDCage snap = cage;
        const auto r = SubDAlignGeomOps::alignCollinear(cage, {0, 1, 2, 3, 4});
        std::cout << "    3-non-collinear-pins alignCollinear: ok=" << r.ok << " maxRes=" << r.maxResidualMm
                  << " cageDelta=" << maxCageVertexDeltaMm(cage, snap) << std::endl;
        check("alignCollinear rejects 3 non-collinear pinned vertices with 0 mutation",
              !r.ok && r.diagnosticCode == "ERR_ALIGN_OVERCONSTRAINED" && maxCageVertexDeltaMm(cage, snap) == 0.0);
    }

    // Probe 7: alignPerpendicular when targetEdge shares a vertex with refEdge (squaring a quad corner!)
    {
        SubDCage cage = SubDCage::makePlaneGrid(100.0, 80.0, 2, 2);
        // Skew vertex 4 so edge (1, 4) is at ~60 deg to refEdge (0, 1)
        cage.vertices()[4] += Eigen::Vector3d(25.0, 0.0, 10.0);
        const auto r = SubDAlignGeomOps::alignPerpendicular(cage, {0, 1}, {{1, 4}});
        const Eigen::Vector3d eRef = (cage.vertices()[1] - cage.vertices()[0]).normalized();
        const Eigen::Vector3d eTgt = (cage.vertices()[4] - cage.vertices()[1]).normalized();
        const double actualAngDeg = std::acos(std::clamp(eRef.dot(eTgt), -1.0, 1.0)) * kRadToDeg;
        std::cout << "    Shared-vertex alignPerpendicular: ok=" << r.ok << " reportedErr=" << r.maxAngleErrorDeg
                  << " actualAngle=" << actualAngDeg << " deg" << std::endl;
        check("alignPerpendicular with shared refEdge vertex yields actual 90 +/- 0.01 deg",
              r.ok && std::abs(actualAngDeg - 90.0) <= 0.01);
    }

    // Probe 8: alignEqualLength converges in <= 20 iterations (spec limit!)
    {
        SubDCage cage = SubDCage::makePlaneGrid(120.0, 60.0, 4, 2);
        cage.vertices()[1].x() = -42.0;
        cage.vertices()[2].x() = 0.0;
        cage.vertices()[2].y() = -24.0;
        cage.vertices()[3].x() = 22.0;
        cage.setVertexPinned(0, true);
        AlignGeomOptions aOpts;
        aOpts.maxIterations = 15;
        const auto r = SubDAlignGeomOps::alignEqualLength(cage, {{0, 1}, {1, 2}, {2, 3}, {3, 4}},
                                                          EqualLengthMode::TargetMm, 30.0, aOpts);
        std::cout << "    EqualLength maxIters=15: ok=" << r.ok << " iters=" << r.iterations
                  << " maxRes=" << r.maxResidualMm << std::endl;
        check("alignEqualLength converges <= 0.01 mm in <= 15 iterations", r.ok && r.maxResidualMm <= 0.01 && r.iterations <= 15);
    }

    // Probe 9: deformHinge with axis passing through face centroid & diagonal vertex
    {
        SubDCage box = SubDCage::makeBox(40.0, 40.0, 40.0, 1, 1, 1);
        int topF = -1;
        for (int f = 0; f < static_cast<int>(box.faceCount()); ++f) {
            if (box.faceBoundaryGroup(f) == 2) { topF = f; break; }
        }
        HingeDeformOptions h;
        h.faceIndices = {topF};
        h.hingeP0 = {-20.0, -20.0, 40.0};
        h.hingeP1 = { 20.0,  20.0, 40.0}; // Diagonal right through centroid & 2 corners!
        h.angleDeg = 60.0;
        h.steps = 2;
        const auto r = SubDCageDeformers::deformHinge(box, h);
        bool hasZeroLenEdge = false;
        if (r.ok) {
            for (const auto& f : r.cage.faces()) {
                for (size_t k = 0; k < f.size(); ++k) {
                    const double l = (r.cage.vertices()[static_cast<size_t>(f[(k + 1) % f.size()])] -
                                      r.cage.vertices()[static_cast<size_t>(f[k])]).norm();
                    if (l < 1e-6) hasZeroLenEdge = true;
                }
            }
        }
        std::cout << "    Diagonal Hinge through centroid: ok=" << r.ok << " hasZeroLenEdge=" << hasZeroLenEdge << std::endl;
        check("deformHinge rejects or avoids zero-length collapsed edges on diagonal hinge", !r.ok || !hasZeroLenEdge);
    }

    // Probe 10: deformAlongCurve with straight segment between 2 opposite 90-deg bends + closed loop
    {
        SubDCage bar = SubDCage::makeBox(120.0, 8.0, 8.0, 24, 1, 1);
        CurveDeformOptions cOpts;
        cOpts.sourceOrigin = {-60.0, 0.0, 4.0};
        cOpts.sourceAxis = Eigen::Vector3d::UnitX();
        cOpts.sourceUp = Eigen::Vector3d::UnitZ();
        // Straight-bend-straight-opposite-bend (zero-curvature plateau!)
        cOpts.curvePoints = {
            {0, 0, 0}, {30, 0, 0}, {50, 15, 0}, {50, 45, 0}, {50, 75, 0}, {70, 90, 0}, {100, 90, 0}
        };
        const auto rStraight = SubDCageDeformers::deformAlongCurve(bar, cOpts);
        check("deformAlongCurve with straight plateau between opposite bends",
              rStraight.ok && rStraight.stats.isClosedManifold && rStraight.maxTwistJumpDeg < 10.0);

        // Closed circular loop
        cOpts.curvePoints.clear();
        for (int k = 0; k <= 32; ++k) {
            const double th = 2.0 * kPi * k / 32.0;
            cOpts.curvePoints.emplace_back(50.0 * std::cos(th), 50.0 * std::sin(th), 0.0);
        }
        const auto rLoop = SubDCageDeformers::deformAlongCurve(bar, cOpts);
        check("deformAlongCurve on closed 3D loop",
              rLoop.ok && rLoop.stats.isClosedManifold && rLoop.maxTwistJumpDeg < 10.0);
    }

    // Probe 11: Quadize on already-quad non-manifold cage MUST reject (not return ok=true!)
    {
        SubDCage nm;
        nm.addVertex({0, 0, 0}); nm.addVertex({10, 0, 0});
        nm.addVertex({10, 10, 0}); nm.addVertex({0, 10, 0});
        nm.addVertex({10, -10, 0}); nm.addVertex({0, -10, 0});
        nm.addVertex({10, 0, 10}); nm.addVertex({0, 0, 10});
        nm.addFace({0, 1, 2, 3});
        nm.addFace({1, 0, 5, 4});
        nm.addFace({0, 1, 6, 7}); // Edge (0,1) now has 3 incident faces -> non-manifold!
        const auto r = SubDQuadizeOps::quadizeCage(nm);
        std::cout << "    Quadize non-manifold already-quad cage: ok=" << r.ok << " nmEdges=" << r.stats.nonManifoldEdgeCount << std::endl;
        check("quadizeCage rejects non-manifold already-quad cage", !r.ok);
    }

    // Probe 12: WASM ConjugateGradient solver path on long 8-edge chain (Parallel, Perp, EqualLength)
    {
        SubDCage cage = SubDCage::makePlaneGrid(240.0, 80.0, 8, 2);
        cage.vertices()[1] += Eigen::Vector3d(0.0, 14.0, 9.0);
        std::vector<EdgePair> chain;
        for (int i = 0; i < 8; ++i) {
            const int v0 = 18 + i, v1 = 18 + i + 1;
            cage.vertices()[static_cast<size_t>(v1)] += Eigen::Vector3d((i % 2 ? 4.0 : -3.0), (i % 2 ? -8.0 : 9.0), (i % 3 ? 5.0 : -6.0));
            chain.emplace_back(v0, v1);
        }
        AlignGeomOptions cgOpts;
        cgOpts.useIterativeCgSolver = true;
        SubDCage cPar = cage;
        const auto rPar = SubDAlignGeomOps::alignParallel(cPar, {0, 1}, chain, cgOpts);
        std::cout << "    WASM-CG alignParallel 8-edge chain: ok=" << rPar.ok << " angErr=" << rPar.maxAngleErrorDeg << std::endl;
        check("WASM-CG alignParallel 8-edge chain <= 0.01 deg", rPar.ok && rPar.maxAngleErrorDeg <= 0.01);

        SubDCage cPerp = cage;
        const auto rPerp = SubDAlignGeomOps::alignPerpendicular(cPerp, {0, 1}, chain, cgOpts);
        std::cout << "    WASM-CG alignPerpendicular 8-edge chain: ok=" << rPerp.ok << " angErr=" << rPerp.maxAngleErrorDeg << std::endl;
        check("WASM-CG alignPerpendicular 8-edge chain <= 0.01 deg", rPerp.ok && rPerp.maxAngleErrorDeg <= 0.01);

        SubDCage cEq = cage;
        cEq.setVertexPinned(18, true);
        const auto rEq = SubDAlignGeomOps::alignEqualLength(cEq, chain, EqualLengthMode::TargetMm, 30.0, cgOpts);
        std::cout << "    WASM-CG alignEqualLength 8-edge chain: ok=" << rEq.ok << " maxRes=" << rEq.maxResidualMm
                  << " iters=" << rEq.iterations << std::endl;
        check("WASM-CG alignEqualLength 8-edge chain <= 0.01 mm", rEq.ok && rEq.maxResidualMm <= 0.01);
    }

    // Probe 13: DrawOnPlane PolygonGridFill trapezoid area preservation (no chopped corners)
    {
        DrawOnPlaneOptions d;
        d.mode = DrawOnPlaneMode::PolygonGridFill;
        d.nx = 4; d.ny = 4;
        d.polygon2D = {{0.0, 0.0}, {100.0, 0.0}, {60.0, 50.0}, {40.0, 50.0}}; // exact area = 0.5*(100+20)*50 = 3000 mm^2
        const auto r = SubDWave2Primitives::makeDrawOnPlane(d);
        double areaSum = 0.0;
        if (r.ok) {
            for (const auto& f : r.cage.faces()) {
                const auto& p0 = r.cage.vertices()[static_cast<size_t>(f[0])];
                const auto& p1 = r.cage.vertices()[static_cast<size_t>(f[1])];
                const auto& p2 = r.cage.vertices()[static_cast<size_t>(f[2])];
                const auto& p3 = r.cage.vertices()[static_cast<size_t>(f[3])];
                areaSum += 0.5 * ((p1 - p0).cross(p2 - p0).norm() + (p2 - p0).cross(p3 - p0).norm());
            }
        }
        std::cout << "    Trapezoid area=" << areaSum << " vs exact=3000.0" << std::endl;
        check("DrawOnPlane trapezoid preserves area within 5%", r.ok && std::abs(areaSum - 3000.0) / 3000.0 <= 0.05);
    }

    // Probe 14: SubDAlignGeomOps Live Symmetry (SymmetryPlaneSpec X=0 mirrors left-side alignment onto right side!)
    {
        SubDCage symCage = SubDCage::makePlaneGrid(100.0, 80.0, 4, 2); // cols 0..4: x = -50,-25,0,+25,+50
        symCage.vertices()[1] += Eigen::Vector3d(0.0, 6.0, 3.0);
        symCage.vertices()[3] += Eigen::Vector3d(0.0, 6.0, 3.0);
        symCage.setVertexPinned(0, true);
        symCage.setVertexPinned(2, true);
        symCage.setVertexPinned(4, true);
        AlignCollinearOptions symCol;
        symCol.useSymmetryPlane = true;
        symCol.symmetryPlane.origin = Eigen::Vector3d::Zero();
        symCol.symmetryPlane.normal = Eigen::Vector3d::UnitX();
        // Align left half {0, 1, 2} collinear -> right mirror vertex 3 must mirror vertex 1 automatically!
        const auto rSym = SubDAlignGeomOps::alignCollinear(symCage, {0, 1, 2}, symCol);
        const Eigen::Vector3d mirror1(-symCage.vertices()[1].x(), symCage.vertices()[1].y(), symCage.vertices()[1].z());
        const double symErr = (symCage.vertices()[3] - mirror1).norm();
        check("alignCollinear with Live Symmetry mirrors moved vertices across X=0",
              rSym.ok && rSym.maxResidualMm <= 1e-6 && symErr <= 1e-9);
    }

    std::cout << "  W2-S1 Adversarial probe failures: " << failures << std::endl;
    assert(failures == 0);
}

} // namespace

int main()
{
    testGbSfW2_01_ExtendedPrimitives();
    testGbSfW2_02_GeometricAlignment();
    testGbSfW2_03_DeformersAndRmf();
    testGbSfW2_04_QuadizeMixedMesh();
    testGbSfW2_Neg01_ErrorCodesAndZeroMutation();
    testReviewerAdversarialProbesW2S1();
    std::cout << "\nALL SubDWave2PrimAlignDeformTest CHECKS PASSED!" << std::endl;
    return 0;
}
