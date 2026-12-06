// tests/Unit/test_sf_s2_diagnostic_thicken.cpp
// SF-S2 Headless TDD Test Suite: Diagnostic Thicken, Clamped Verts, Mold Offset & Composite Tags.
// Covers GB-SF-NEG-01 & GB-SF-10 (Mold Clearance Offset -0.30 mm).
// Layer 1 ONLY (ZERO OCCT, ZERO Qt, ZERO VTK).

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace TubeCAD::SubDCore;

namespace {

constexpr double kPi = 3.14159265358979323846;

// Build an open V-shaped shell bent 90 deg around a cylindrical arc of radius R (inward normal points toward arc center!)
SubDCage makeFilletedVBendShell(double radiusMm, double legLenMm, double widthY, int arcSegs, int ny)
{
    SubDCage cage;
    const int legSegs = 3;
    std::vector<Eigen::Vector2d> profileXZ;
    // Left straight leg along -X approaching arc start at (-R, 0)
    for (int i = 0; i < legSegs; ++i) {
        const double s = legLenMm * (1.0 - static_cast<double>(i) / legSegs);
        profileXZ.emplace_back(-radiusMm - s, 0.0);
    }
    // 90-deg circular arc centered at (-R, -R): theta from pi/2 down to 0
    // Outward normal points away from (-R, -R), inward (-normal) converges toward (-R, -R)!
    for (int i = 0; i <= arcSegs; ++i) {
        const double th = 0.5 * kPi * (1.0 - static_cast<double>(i) / arcSegs);
        profileXZ.emplace_back(-radiusMm + radiusMm * std::cos(th), -radiusMm + radiusMm * std::sin(th));
    }
    // Right straight leg going down along -Z from (0, -R)
    for (int i = 1; i <= legSegs; ++i) {
        const double s = legLenMm * (static_cast<double>(i) / legSegs);
        profileXZ.emplace_back(0.0, -radiusMm - s);
    }

    const int nxPts = static_cast<int>(profileXZ.size());
    for (int j = 0; j <= ny; ++j) {
        const double y = (static_cast<double>(j) / ny - 0.5) * widthY;
        for (int i = 0; i < nxPts; ++i) {
            cage.addVertex({profileXZ[static_cast<size_t>(i)].x(), y, profileXZ[static_cast<size_t>(i)].y()});
        }
    }
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i + 1 < nxPts; ++i) {
            const int v0 = j * nxPts + i;
            const int v1 = v0 + 1;
            const int v2 = v1 + nxPts;
            const int v3 = v0 + nxPts;
            // Winding (v0, v1, v2, v3) -> outward normal points (+Z on top leg, +X on right leg, away from (-R,-R)!)
            cage.addFace({v0, v1, v2, v3}, 0);
        }
    }
    return cage;
}

void testGbSfNeg01TightFilletClampedVsSafeControl()
{
    std::cout << "[SF-S2-TH1] GB-SF-NEG-01 Diagnostic Thicken (R=1.2 mm t=3.0 mm clamped vs R=8.0 mm 0 clamped)..." << std::endl;

    // 1. Tight fillet R = 1.20 mm, t = 3.00 mm inward (threshold 0.7 * 3.0 = 2.10 mm) -> MUST emit WARN_THICKEN_CLAMPED!
    SubDCage tightV = makeFilletedVBendShell(1.20, 20.0, 40.0, 4, 4);
    ThickenOptions opts;
    opts.thicknessMm = 3.00;
    opts.inward = true;
    opts.rimProfile = RimProfile::SoftBevel;
    opts.clampWarnRatio = 0.70;

    const ThickenResult trTight = SubDCageThickener::thicken(tightV, opts);
    std::cout << "  R=1.2 mm, t=3.0 mm: ok=" << trTight.ok
              << " warnClamped=" << trTight.warnClamped
              << " code=" << trTight.diagnosticCode
              << " clampedVerts=" << trTight.clampedVertexIndices.size()
              << " minT=" << trTight.minMeasuredThicknessMm << " mm" << std::endl;

    assert(trTight.ok);
    assert(trTight.stats.isClosedManifold);
    assert(trTight.stats.nonManifoldEdgeCount == 0ULL);
    assert(trTight.warnClamped);
    assert(trTight.diagnosticCode == "WARN_THICKEN_CLAMPED");
    assert(!trTight.clampedVertexIndices.empty());
    assert(trTight.clampedVertexCount == static_cast<int>(trTight.clampedVertexIndices.size()));
    assert(trTight.perVertexThicknessMm.size() == tightV.vertexCount());
    assert(trTight.minMeasuredThicknessMm < 2.10);
    for (int vi : trTight.clampedVertexIndices) {
        assert(vi >= 0 && vi < static_cast<int>(trTight.perVertexThicknessMm.size()));
        assert(trTight.perVertexThicknessMm[static_cast<size_t>(vi)] < 2.10);
    }
    assert(SubDTopologyOps::checkSelfIntersection(trTight.closedCage).ok);

    // 2. Positive control: smooth fillet R = 8.00 mm with same t = 3.00 mm -> 0 clamped vertices!
    SubDCage safeV = makeFilletedVBendShell(8.00, 20.0, 40.0, 4, 4);
    const ThickenResult trSafe = SubDCageThickener::thicken(safeV, opts);
    std::cout << "  R=8.0 mm, t=3.0 mm (control): ok=" << trSafe.ok
              << " warnClamped=" << trSafe.warnClamped
              << " clampedVerts=" << trSafe.clampedVertexIndices.size()
              << " minT=" << trSafe.minMeasuredThicknessMm << " mm" << std::endl;

    assert(trSafe.ok);
    assert(trSafe.stats.isClosedManifold);
    assert(!trSafe.warnClamped);
    assert(trSafe.diagnosticCode.empty());
    assert(trSafe.clampedVertexCount == 0);
    assert(trSafe.clampedVertexIndices.empty());
    assert(trSafe.minMeasuredThicknessMm >= 2.80);
    std::cout << "  PASS" << std::endl;
}

void testGbSf10MoldClearanceOffsetAndCompositeTags()
{
    std::cout << "[SF-S2-TH2] GB-SF-10 Mold Clearance Offset (-0.30 mm, t=3.00 mm) + Composite Tags & RimProfiles..." << std::endl;

    SubDCage shell = SubDCage::makeCurvedOpenPatch(120.0, 100.0, 6, 5, 16.0);
    // Tag center 2x2 faces as SubDFlatPad and front row faces as SubDFlange!
    const std::vector<int> padFaces = {2 * 6 + 2, 2 * 6 + 3, 3 * 6 + 2, 3 * 6 + 3};
    const std::vector<int> flangeFaces = {0, 1, 2, 3, 4, 5};
    for (int fi : padFaces) {
        shell.setFaceBoundaryGroup(fi, SubDCage::packFaceGroup(SubDCage::kSkinNone, SubDCage::kRegionFlatPad));
    }
    for (int fi : flangeFaces) {
        shell.setFaceBoundaryGroup(fi, SubDCage::packFaceGroup(SubDCage::kSkinNone, SubDCage::kRegionFlange));
    }

    // 1. Mold Clearance Offset = -0.30 mm, t = 3.00 mm, inward = true, SoftBevel (2.5)
    ThickenOptions mOpts;
    mOpts.thicknessMm = 3.00;
    mOpts.inward = true;
    mOpts.rimProfile = RimProfile::SoftBevel;
    mOpts.moldClearanceOffsetMm = -0.30;

    const ThickenResult tr = SubDCageThickener::thicken(shell, mOpts);
    assert(tr.ok && tr.stats.isClosedManifold && tr.stats.nonManifoldEdgeCount == 0ULL);

    // Measure exact outer skin shift (-0.300 +/- 0.010 mm) AND preserved wall thickness (3.00 +/- 0.05 mm)
    const size_t nBase = shell.vertexCount();
    double minShift = 1e9, maxShift = -1e9;
    double minWall = 1e9, maxWall = 0.0;
    for (size_t i = 0; i < nBase; ++i) {
        const Eigen::Vector3d& pOrig = shell.vertices()[i];
        const Eigen::Vector3d& pOut = tr.closedCage.vertices()[i];
        const Eigen::Vector3d& pIn = tr.closedCage.vertices()[i + nBase];
        const Eigen::Vector3d dWall = pOut - pIn;
        const double wLen = dWall.norm();
        assert(wLen > 1e-6);
        const Eigen::Vector3d nEst = dWall / wLen;
        const double signedShift = (pOut - pOrig).dot(nEst);
        minShift = std::min(minShift, signedShift);
        maxShift = std::max(maxShift, signedShift);
        minWall = std::min(minWall, tr.perVertexThicknessMm[i]);
        maxWall = std::max(maxWall, tr.perVertexThicknessMm[i]);
    }
    std::cout << "  GB-SF-10 Mold Offset (-0.30 mm): shift=[" << minShift << ", " << maxShift
              << "] mm, wallT=[" << minWall << ", " << maxWall << "] mm (mean="
              << tr.meanMeasuredThicknessMm << " mm)" << std::endl;

    assert(std::abs(minShift - (-0.30)) <= 0.010);
    assert(std::abs(maxShift - (-0.30)) <= 0.010);
    assert(std::abs(tr.meanMeasuredThicknessMm - 3.00) <= 0.05);
    assert(minWall >= 2.95 && maxWall <= 3.05);

    // 2. Verify composite packedGroup preserved FlatPad & Flange on BOTH Outer & Inner skins!
    int outerPadCnt = 0, innerPadCnt = 0, outerFlangeCnt = 0, innerFlangeCnt = 0, rimCnt = 0;
    for (int f = 0; f < static_cast<int>(tr.closedCage.faceCount()); ++f) {
        const int grp = tr.closedCage.faceBoundaryGroup(f);
        const int skin = SubDCage::unpackSkinLayer(grp);
        const int reg = SubDCage::unpackUserRegion(grp);
        if (skin == SubDCage::kSkinOuter && reg == SubDCage::kRegionFlatPad) outerPadCnt++;
        if (skin == SubDCage::kSkinInner && reg == SubDCage::kRegionFlatPad) innerPadCnt++;
        if (skin == SubDCage::kSkinOuter && reg == SubDCage::kRegionFlange) outerFlangeCnt++;
        if (skin == SubDCage::kSkinInner && reg == SubDCage::kRegionFlange) innerFlangeCnt++;
        if (skin == SubDCage::kSkinRim) rimCnt++;
    }
    assert(outerPadCnt == 4 && innerPadCnt == 4);
    assert(outerFlangeCnt == 6 && innerFlangeCnt == 6);
    assert(rimCnt == 22); // 2*(6+5) boundary edges

    // SoftBevel rim crease must be 2.5!
    const auto emSoft = tr.closedCage.buildEdgeMap();
    int softRimCreases = 0;
    for (const auto& kv : tr.closedCage.edgeCreases()) {
        if (std::abs(kv.second - 2.5) <= 1e-6) softRimCreases++;
    }
    assert(softRimCreases == 44); // 22 outer + 22 inner rim edges

    // 3. RimProfile::Rounded (rimCrease == 0.0, 2-ring rim) MUST STILL set edgeBoundaryTag on all rim edges!
    ThickenOptions rOpts = mOpts;
    rOpts.rimProfile = RimProfile::Rounded;
    rOpts.moldClearanceOffsetMm = 0.0;
    const ThickenResult trRound = SubDCageThickener::thicken(shell, rOpts);
    assert(trRound.ok && trRound.stats.isClosedManifold);
    assert(trRound.stats.creaseEdgeCount == 0ULL);
    assert(trRound.closedCage.edgeBoundaryTags().size() >= 44ULL); // Unconditional edgeBoundaryTag even when crease == 0!

    // 4. RimProfile::Flat (rimCrease == 10.0)
    ThickenOptions fOpts = rOpts;
    fOpts.rimProfile = RimProfile::Flat;
    const ThickenResult trFlat = SubDCageThickener::thicken(shell, fOpts);
    assert(trFlat.ok && trFlat.stats.hardCreaseEdgeCount == 44ULL);

    // 5. Outward thicken (inward = false) + Mold Offset: base rim edges MUST be tagged kSkinInner,
    //    and opposite (outer) rim edges MUST be tagged kSkinOuter (regression for swapped tag bug!)
    ThickenOptions outOpts = mOpts;
    outOpts.inward = false;
    outOpts.moldClearanceOffsetMm = +0.30;
    const ThickenResult trOut = SubDCageThickener::thicken(shell, outOpts);
    assert(trOut.ok && trOut.stats.isClosedManifold && std::abs(trOut.meanMeasuredThicknessMm - 3.00) <= 0.05);
    const auto shellEdges = shell.buildEdgeMap();
    const int nBaseInt = static_cast<int>(shell.vertexCount());
    int checkedOutRim = 0;
    for (const auto& kv : shellEdges) {
        if (kv.second.incidentFaces.size() != 1ULL) continue;
        const int u = kv.second.v0, v = kv.second.v1;
        assert(trOut.closedCage.edgeBoundaryTag(u, v) == SubDCage::kSkinInner);
        assert(trOut.closedCage.edgeBoundaryTag(u + nBaseInt, v + nBaseInt) == SubDCage::kSkinOuter);
        checkedOutRim++;
    }
    assert(checkedOutRim == 22);

    std::cout << "  Composite tags OK (FlatPad 4/4, Flange 6/6, Rounded edgeBoundaryTags="
              << trRound.closedCage.edgeBoundaryTags().size() << ", outwardRimTags=" << checkedOutRim << ")" << std::endl;
    std::cout << "  PASS" << std::endl;
}

} // namespace

int main()
{
    testGbSfNeg01TightFilletClampedVsSafeControl();
    testGbSf10MoldClearanceOffsetAndCompositeTags();
    std::cout << "\nALL SubDDiagnosticThickenTest CHECKS PASSED!" << std::endl;
    return 0;
}
