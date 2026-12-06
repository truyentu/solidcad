// tests/Unit/test_sf_s1_symmetry_and_primitives.cpp
// SF-S1 Headless TDD Test Suite: SubDSymmetryOps (GB-SF-04) & SubDPrimitivesExt (GB-SF-06 Loft/OffsetWrap).
// Layer 1 ONLY (ZERO OCCT, ZERO Qt, ZERO VTK).

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDPrimitivesExt.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace TubeCAD::Scan;
using namespace TubeCAD::SubDCore;

namespace {

constexpr double kPi = 3.14159265358979323846;

std::shared_ptr<const ScanBvh> makeTubeKeepOutBvh(double radiusMm, double lengthMm)
{
    std::vector<float> verts, normals;
    const int nSeg = 32, nLen = 8;
    auto pushTri = [&](const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c) {
        Eigen::Vector3d n = (b - a).cross(c - a);
        const double l = n.norm();
        if (l <= 1e-12) return;
        n /= l;
        for (const auto& p : {a, b, c}) {
            verts.push_back(static_cast<float>(p.x()));
            verts.push_back(static_cast<float>(p.y()));
            verts.push_back(static_cast<float>(p.z()));
        }
        normals.push_back(static_cast<float>(n.x()));
        normals.push_back(static_cast<float>(n.y()));
        normals.push_back(static_cast<float>(n.z()));
    };
    for (int j = 0; j < nLen; ++j) {
        const double y0 = (static_cast<double>(j) / nLen - 0.5) * lengthMm;
        const double y1 = (static_cast<double>(j + 1) / nLen - 0.5) * lengthMm;
        for (int i = 0; i < nSeg; ++i) {
            const double a0 = 2.0 * kPi * static_cast<double>(i) / nSeg;
            const double a1 = 2.0 * kPi * static_cast<double>(i + 1) / nSeg;
            const Eigen::Vector3d p00(radiusMm * std::cos(a0), y0, radiusMm * std::sin(a0));
            const Eigen::Vector3d p10(radiusMm * std::cos(a1), y0, radiusMm * std::sin(a1));
            const Eigen::Vector3d p11(radiusMm * std::cos(a1), y1, radiusMm * std::sin(a1));
            const Eigen::Vector3d p01(radiusMm * std::cos(a0), y1, radiusMm * std::sin(a0));
            // Outward CCW winding: (p11 - p00) x (p10 - p00) -> (+cos a, 0, +sin a)
            pushTri(p00, p11, p10);
            pushTri(p00, p01, p11);
        }
    }
    auto raw = ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    return ScanBvh::build(raw);
}

void runSubDSymmetryOpsTest()
{
    std::cout << "=== SubDSymmetryOpsTest (GB-SF-04 Live Symmetry) ===" << std::endl;

    // Build half fairing along +X side of YZ plane (X = 0) with 9 centerline vertices (ny = 8 -> 9 rows!)
    // Column 0 lies along X = 0 with deterministic noise in [-0.35, +0.35] mm.
    // Column 1 is placed at X = 1.20 mm (> weldTol 0.50 mm) to prove NO false-positive snapping!
    SubDCage half;
    const int nx = 4, ny = 8;
    const double xCols[5] = {0.0, 1.20, 25.0, 60.0, 100.0};
    const double noiseX[9] = {0.31, -0.28, 0.19, -0.35, 0.14, -0.22, 0.34, -0.17, 0.26};
    for (int j = 0; j <= ny; ++j) {
        const double y = (static_cast<double>(j) / ny - 0.5) * 240.0;
        for (int i = 0; i <= nx; ++i) {
            const double x = (i == 0) ? noiseX[j] : xCols[i];
            const double z = 30.0 * std::cos(0.4 * kPi * x / 100.0) * std::cos(0.35 * kPi * y / 120.0);
            half.addVertex({x, y, z});
        }
    }
    const int stride = nx + 1;
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            const int v0 = j * stride + i;
            half.addFace({v0, v0 + 1, v0 + 1 + stride, v0 + stride});
        }
    }

    SymmetryPlaneSpec spec;
    spec.origin = Eigen::Vector3d::Zero();
    spec.normal = Eigen::Vector3d::UnitX();
    spec.mode = SymmetryMode::MirrorDuplicate;
    spec.weldToleranceMm = 0.50;
    spec.lockG1Tangent = true;
    spec.softClampCenterline = true;

    const SymmetryResult sr = SubDSymmetryOps::applyLiveSymmetry(half, spec);
    assert(sr.ok);
    assert(sr.warnSymmetryWelded);
    assert(sr.diagnosticCode == "WARN_SYMMETRY_WELDED");
    assert(sr.weldedVertexCount == 9);
    assert(sr.centerlineVertexIndices.size() == 9ULL);
    assert(sr.maxCenterlineResidualMm <= 1e-6);
    assert(sr.stats.nonManifoldEdgeCount == 0ULL);
    assert(sr.stats.quadRatio >= 0.999);
    assert(sr.symmetricCage.faceCount() == half.faceCount() * 2ULL);

    // Anti-false-positive: vertices at x = 1.20 mm (> 0.50 mm weldTol) MUST NOT be pulled to X = 0!
    for (int j = 0; j <= ny; ++j) {
        const int vCol1 = j * stride + 1;
        assert(std::abs(sr.symmetricCage.vertices()[static_cast<size_t>(vCol1)].x() - 1.20) <= 1e-6);
    }

    // Soft-clamp drag across symmetry plane: dragging centerline vertex to -5.0 mm clamps to 0.0 mm
    bool clamped = false;
    const Eigen::Vector3d oldPt(0.0, 20.0, 25.0);
    const Eigen::Vector3d draggedPt(-5.0, 20.0, 25.0);
    const Eigen::Vector3d clampedPt = SubDSymmetryOps::clampDragAcrossPlane(oldPt, draggedPt, spec, true, &clamped);
    assert(clamped);
    assert(std::abs(clampedPt.x()) <= 1e-9);

    // Dragging non-centerline vertex across plane from +1.20 mm to -5.0 mm also soft-clamps to 0.0 mm!
    bool clampedCross = false;
    const Eigen::Vector3d crossPt = SubDSymmetryOps::clampDragAcrossPlane({1.2, 0.0, 10.0}, {-5.0, 0.0, 10.0}, spec, false, &clampedCross);
    assert(clampedCross && std::abs(crossPt.x()) <= 1e-9);

    // G1 continuity across symmetry plane <= 0.10 deg along 100% of centerline!
    assert(sr.maxCenterlineG1Deg <= 0.10);

    // KeepBothHalves preserves both halves independently for asymmetric edits (e.g. exhaust cutout)
    SubDCage indep = SubDSymmetryOps::disableSymmetryKeepBothHalves(sr.symmetricCage);
    assert(indep.faceCount() == sr.symmetricCage.faceCount());
    indep.vertices()[1].z() += 5.0; // Mutate right side only
    CageTopologyStats indepSt{};
    assert(indep.validate(indepSt));

    // Also test oblique non-origin ICP Symmetry Plane + InternalSymmetry with 3.5 mm asymmetry + on-plane septum skip
    {
        SymmetryPlaneSpec obl;
        obl.origin = {15.0, -10.0, 5.0};
        obl.normal = Eigen::Vector3d(0.8, 0.6, 0.0).normalized();
        obl.mode = SymmetryMode::MirrorDuplicate;
        obl.weldToleranceMm = 0.50;
        obl.lockG1Tangent = true;
        const Eigen::Vector3d nS = obl.normal;
        const Eigen::Vector3d uS(-nS.y(), nS.x(), 0.0);
        const Eigen::Vector3d vS = Eigen::Vector3d::UnitZ();

        SubDCage halfObl;
        for (int j = 0; j <= 3; ++j) {
            for (int i = 0; i <= 2; ++i) {
                const double dn = (i == 0) ? ((j % 2 == 0) ? 0.25 : -0.20) : (i * 25.0);
                halfObl.addVertex(obl.origin + dn * nS + (j * 20.0) * uS + (8.0 * std::cos(dn / 40.0)) * vS);
            }
        }
        for (int j = 0; j < 3; ++j) {
            for (int i = 0; i < 2; ++i) {
                const int v0 = j * 3 + i;
                halfObl.addFace({v0, v0 + 1, v0 + 4, v0 + 3});
            }
        }
        const SymmetryResult srObl = SubDSymmetryOps::applyLiveSymmetry(halfObl, obl);
        assert(srObl.ok && srObl.weldedVertexCount == 4 && srObl.maxCenterlineResidualMm <= 1e-6);
        assert(srObl.maxCenterlineG1Deg <= 0.10);

        // InternalSymmetry with 3.5 mm perturbation on one half + 0.15 mm centerline drift
        SubDCage asym = srObl.symmetricCage;
        asym.vertices()[1] += 3.5 * vS; // > 2 mm old pairTol!
        asym.vertices()[0] += 0.15 * nS; // centerline drift within weldTol
        SymmetryPlaneSpec intSpec = obl;
        intSpec.mode = SymmetryMode::InternalSymmetry;
        const SymmetryResult srInt = SubDSymmetryOps::applyLiveSymmetry(asym, intSpec);
        assert(srInt.ok && srInt.weldedVertexCount >= 1 && srInt.maxCenterlineResidualMm <= 1e-6);
        assert(srInt.maxCenterlineG1Deg <= 0.10);
    }

    std::cout << "  GB-SF-04 Symmetry: welded=" << sr.weldedVertexCount
              << " maxCenterResidualMm=" << sr.maxCenterlineResidualMm
              << " maxG1Deg=" << sr.maxCenterlineG1Deg
              << " faces=" << sr.symmetricCage.faceCount() << std::endl;
    std::cout << "  SubDSymmetryOpsTest PASS!" << std::endl;
}

void runSubDPrimitivesExtTest()
{
    std::cout << "=== SubDPrimitivesExtTest (GB-SF-06 Loft & Offset Wrap) ===" << std::endl;

    auto makeCircleProfile = [](const std::string& name, double z, double rx, double ry, int n, bool closed) {
        LoftProfileLoop loop;
        loop.name = name;
        loop.closed = closed;
        for (int i = 0; i < n; ++i) {
            const double ang = 2.0 * kPi * static_cast<double>(i) / n;
            loop.points.emplace_back(rx * std::cos(ang), ry * std::sin(ang), z);
        }
        return loop;
    };

    // 1. Valid Sub-D Loft from 3 closed profiles
    std::vector<LoftProfileLoop> validProfiles = {
        makeCircleProfile("Sketch_Bottom", 0.0, 60.0, 40.0, 16, true),
        makeCircleProfile("Sketch_Mid", 50.0, 45.0, 35.0, 20, true),
        makeCircleProfile("Sketch_Top", 100.0, 30.0, 25.0, 12, true)
    };
    SubDLoftOptions lOpts;
    lOpts.uSpans = 12;
    lOpts.vSpansPerSeg = 2;
    const SubDLoftResult lr = SubDPrimitivesExt::makeSubDLoft(validProfiles, lOpts);
    assert(lr.ok);
    assert(lr.stats.quadRatio >= 0.999);
    assert(lr.stats.nonManifoldEdgeCount == 0ULL);
    assert(lr.stats.faceCount == 12ULL * 4ULL);

    // 2. Negative Loft checks -> ERR_LOFT_OPEN_OR_MISMATCH
    // (a) < 2 profiles
    const SubDLoftResult r1 = SubDPrimitivesExt::makeSubDLoft({validProfiles[0]}, lOpts);
    assert(!r1.ok && r1.diagnosticCode == "ERR_LOFT_OPEN_OR_MISMATCH");

    // (b) Mixed closed + open profile
    LoftProfileLoop openProf = makeCircleProfile("Sketch_OpenBad", 50.0, 40.0, 30.0, 10, false);
    const SubDLoftResult rOpen = SubDPrimitivesExt::makeSubDLoft({validProfiles[0], openProf}, lOpts);
    assert(!rOpen.ok && rOpen.diagnosticCode == "ERR_LOFT_OPEN_OR_MISMATCH");
    assert(rOpen.failedProfileName == "Sketch_OpenBad");

    // (c) Self-intersecting bowtie profile
    LoftProfileLoop bowtie;
    bowtie.name = "Sketch_SelfCross";
    bowtie.closed = true;
    bowtie.points = {{0,0,50}, {40,40,50}, {40,0,50}, {0,40,50}};
    const SubDLoftResult rCross = SubDPrimitivesExt::makeSubDLoft({validProfiles[0], bowtie}, lOpts);
    assert(!rCross.ok && rCross.diagnosticCode == "ERR_LOFT_OPEN_OR_MISMATCH");
    assert(rCross.failedProfileName == "Sketch_SelfCross");

    // 3. Offset Wrap (+12 mm around Ø32 tube Keep-Out BVH)
    auto tubeBvh = makeTubeKeepOutBvh(16.0, 120.0);
    OffsetWrapOptions owOpts;
    owOpts.offsetMm = 12.0;
    owOpts.targetQuads = 120;
    owOpts.coverage = OffsetWrapCoverage::FullWrap;
    const OffsetWrapResult owr = SubDPrimitivesExt::makeOffsetWrap(tubeBvh, owOpts);
    assert(owr.ok);
    assert(owr.stats.quadRatio >= 0.999);
    assert(owr.stats.nonManifoldEdgeCount == 0ULL);
    assert(owr.stats.isClosedManifold);
    assert(owr.minClearanceMm >= 11.5 && owr.minClearanceMm <= 25.0);

    // 3b. OffsetWrap with HalfSymmetry + oblique symmetryPlane & FullWrap with useSymmetryPlane=true
    OffsetWrapOptions symOw = owOpts;
    symOw.useSymmetryPlane = true;
    symOw.symOrigin = Eigen::Vector3d::Zero();
    symOw.symNormal = Eigen::Vector3d::UnitX();
    const OffsetWrapResult owSymFull = SubDPrimitivesExt::makeOffsetWrap(tubeBvh, symOw);
    assert(owSymFull.ok && owSymFull.stats.quadRatio >= 0.999 && owSymFull.minClearanceMm >= 11.5 && owSymFull.minClearanceMm <= 25.0);

    OffsetWrapOptions halfOw = symOw;
    halfOw.coverage = OffsetWrapCoverage::HalfSymmetry;
    halfOw.symOrigin = {5.0, 0.0, 0.0};
    halfOw.symNormal = Eigen::Vector3d(0.8, 0.0, 0.6).normalized();
    const OffsetWrapResult owHalf = SubDPrimitivesExt::makeOffsetWrap(tubeBvh, halfOw);
    assert(owHalf.ok && owHalf.stats.quadRatio >= 0.999 && owHalf.minClearanceMm >= 11.5);
    // All vertices must lie strictly on the +symNormal side of symOrigin
    for (const auto& p : owHalf.cage.vertices()) {
        assert((p - halfOw.symOrigin).dot(halfOw.symNormal) > 0.0);
    }

    // 3c. 90-degree bent elbow Sub-D Loft (orthogonal profile planes -> no twist!)
    {
        LoftProfileLoop p0 = makeCircleProfile("Elbow0", 0.0, 20.0, 20.0, 12, true);
        LoftProfileLoop p1;
        p1.name = "Elbow90";
        p1.closed = true;
        for (int i = 0; i < 12; ++i) {
            const double ang = 2.0 * kPi * static_cast<double>(i) / 12.0;
            p1.points.emplace_back(60.0, 20.0 * std::sin(ang), 60.0 - 20.0 * std::cos(ang));
        }
        const SubDLoftResult elbow = SubDPrimitivesExt::makeSubDLoft({p0, p1}, lOpts);
        assert(elbow.ok && elbow.stats.quadRatio >= 0.999);
        OpenSubdivEvaluator ev;
        assert(ev.initialize(elbow.cage));
    }

    // Also test TopHood open wrap & degenerate rejection
    OffsetWrapOptions hoodOpts = owOpts;
    hoodOpts.coverage = OffsetWrapCoverage::TopHood;
    const OffsetWrapResult hoodRes = SubDPrimitivesExt::makeOffsetWrap(tubeBvh, hoodOpts);
    assert(hoodRes.ok && hoodRes.stats.quadRatio >= 0.999 && hoodRes.stats.isOpenManifold);

    OffsetWrapOptions badOw = owOpts;
    badOw.offsetMm = -5.0;
    assert(!SubDPrimitivesExt::makeOffsetWrap(tubeBvh, badOw).ok);
    assert(!SubDPrimitivesExt::makeOffsetWrap(nullptr, owOpts).ok);

    std::cout << "  GB-SF-06 PrimitivesExt: loftFaces=" << lr.stats.faceCount
              << " offsetWrapFaces=" << owr.stats.faceCount
              << " minClr=" << owr.minClearanceMm << " mm" << std::endl;
    std::cout << "  SubDPrimitivesExtTest PASS!" << std::endl;
}

} // namespace

int main(int argc, char** argv)
{
    std::string mode = (argc > 1) ? std::string(argv[1]) : std::string("--all");
    if (mode == "--sym") {
        runSubDSymmetryOpsTest();
    } else if (mode == "--prim") {
        runSubDPrimitivesExtTest();
    } else {
        runSubDSymmetryOpsTest();
        runSubDPrimitivesExtTest();
    }
    return 0;
}
