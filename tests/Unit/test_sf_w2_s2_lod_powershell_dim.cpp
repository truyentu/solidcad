// tests/Unit/test_sf_w2_s2_lod_powershell_dim.cpp
// Surface / Sub-D Wave 2 W2-S2 Headless TDD Suite (SF-24, SF-31).
// Covers GB-SF-W2-05, GB-SF-W2-06, GB-SF-W2-07, GB-SF-W2-NEG-02 & GB-SF-W2-NEG-03.
// STRICT LAYER 1 PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/StlStreamIngestor.h>
#include <TubeCAD/SubDCore/InstantMeshesAdapter.h>
#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/ScanSmartRoiOps.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SubDCore/SubDDimensionSolver.h>
#include <TubeCAD/SubDCore/SubDMultiResLod.h>
#include <TubeCAD/SubDCore/SubDPowerShellOps.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using namespace TubeCAD::Scan;
using namespace TubeCAD::SubDCore;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;

std::shared_ptr<const ImmutableRawMesh> loadStlStreaming(const std::string& path)
{
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) return nullptr;
    const uint64_t totalBytes = static_cast<uint64_t>(ifs.tellg());
    ifs.seekg(0, std::ios::beg);
    StlStreamIngestor ingestor;
    std::string err;
    if (!ingestor.begin(totalBytes, &err)) return nullptr;
    std::vector<uint8_t> chunk(StlStreamIngestor::kRecommendedChunkBytes);
    while (ifs) {
        ifs.read(reinterpret_cast<char*>(chunk.data()), static_cast<std::streamsize>(chunk.size()));
        const std::streamsize got = ifs.gcount();
        if (got <= 0) break;
        if (!ingestor.pushChunk(chunk.data(), static_cast<size_t>(got), &err)) return nullptr;
    }
    return ingestor.finish(&err);
}

SubDCage makeFilletedVBendShell(double radiusMm, double legLenMm, double widthY, int arcSegs, int ny)
{
    SubDCage cage;
    const int legSegs = 3;
    std::vector<Eigen::Vector2d> profileXZ;
    for (int i = 0; i < legSegs; ++i) {
        const double s = legLenMm * (1.0 - static_cast<double>(i) / legSegs);
        profileXZ.emplace_back(-radiusMm - s, 0.0);
    }
    for (int i = 0; i <= arcSegs; ++i) {
        const double th = 0.5 * kPi * (1.0 - static_cast<double>(i) / arcSegs);
        profileXZ.emplace_back(-radiusMm + radiusMm * std::cos(th), -radiusMm + radiusMm * std::sin(th));
    }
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
            cage.addFace({v0, v0 + 1, v0 + 1 + nxPts, v0 + nxPts}, 0);
        }
    }
    return cage;
}

double maxCageDiffMm(const SubDCage& a, const SubDCage& b)
{
    assert(a.vertexCount() == b.vertexCount());
    double m = 0.0;
    for (size_t i = 0; i < a.vertexCount(); ++i) {
        m = std::max(m, (a.vertices()[i] - b.vertices()[i]).norm());
    }
    return m;
}

void testGbSfW2_05_MultiResLocalFrameLod()
{
    std::cout << "[W2-S2-1] GB-SF-W2-05 Multi-Res Local-Frame Darboux LOD (L0<->L1<->L2, rigid+local drag & PG1 Bake)..." << std::endl;

    // 1. Round-trip <= 1e-9 mm for L1 and L2 + sparse storage check
    MultiResLodHierarchy h;
    h.baseCage = SubDCage::makeCurvedOpenPatch(120.0, 90.0, 4, 3, 12.0);

    // Build L1, sculpt a localized rib ridge (+4.5 mm normal, +0.8 mm tangent) on 5 interior vertices
    const MultiResLodResult l1Base = SubDMultiResLod::reconstructLevel(h, 1);
    assert(l1Base.ok && l1Base.stats.faceCount == 48ULL);
    SubDCage l1Edited = l1Base.cage;
    const auto l1Frames = SubDMultiResLod::computeVertexLocalFrames(l1Base.cage);
    int sculptedL1 = 0;
    for (size_t i = 0; i < l1Edited.vertexCount(); ++i) {
        const auto& p = l1Edited.vertices()[i];
        if (std::abs(p.x()) < 22.0 && std::abs(p.y()) < 16.0) {
            l1Edited.vertices()[i] += 0.8 * l1Frames[i].tu - 0.5 * l1Frames[i].tv + 4.5 * l1Frames[i].n;
            sculptedL1++;
        }
    }
    assert(sculptedL1 >= 3);
    const MultiResLodResult enc1 = SubDMultiResLod::encodeDetailsFromWorld(h, 1, l1Edited);
    assert(enc1.ok && enc1.maxRoundTripErrorMm <= 1e-9);
    assert(enc1.storedDeltaCount == static_cast<size_t>(sculptedL1)); // Sparse: untouched vertices NOT stored!

    // Build L2 on top of L1, sculpt fine micro-emboss (+2.2 mm) on center region
    const MultiResLodResult l2Base = SubDMultiResLod::reconstructLevel(h, 2);
    assert(l2Base.ok && l2Base.stats.faceCount == 192ULL);
    SubDCage l2Edited = l2Base.cage;
    const auto l2Frames = SubDMultiResLod::computeVertexLocalFrames(l2Base.cage);
    std::vector<int> embossVerts;
    for (size_t i = 0; i < l2Edited.vertexCount(); ++i) {
        const auto& p = l2Edited.vertices()[i];
        if (std::hypot(p.x(), p.y()) < 18.0) {
            l2Edited.vertices()[i] += 2.2 * l2Frames[i].n + 0.4 * l2Frames[i].tu;
            embossVerts.push_back(static_cast<int>(i));
        }
    }
    assert(embossVerts.size() >= 4ULL);
    const MultiResLodResult enc2 = SubDMultiResLod::encodeDetailsFromWorld(h, 2, l2Edited);
    assert(enc2.ok && enc2.maxRoundTripErrorMm <= 1e-9);
    assert(enc2.storedDeltaCount == embossVerts.size());

    const MultiResLodResult rec2 = SubDMultiResLod::reconstructLevel(h, 2);
    assert(rec2.ok);
    const double rtErrL2 = maxCageDiffMm(rec2.cage, l2Edited);
    std::cout << "  L0->L1->L2 round-trip err=" << rtErrL2 << " mm (L1 deltas=" << enc1.storedDeltaCount
              << ", L2 deltas=" << enc2.storedDeltaCount << ")" << std::endl;
    assert(rtErrL2 <= 1e-9);

    // 2. Transform L0: translate +20 mm AND rotate 25 deg -> reconstructed L2 MUST preserve local detail <= 0.05 mm!
    const Eigen::Vector3d shift(12.0, -8.0, 20.0);
    const Eigen::AngleAxisd rot25(25.0 * kDegToRad, Eigen::Vector3d(0.3, 0.9, 0.2).normalized());
    MultiResLodHierarchy hMoved = h;
    for (auto& v : hMoved.baseCage.vertices()) {
        v = rot25 * v + shift;
    }
    const MultiResLodResult rec2Moved = SubDMultiResLod::reconstructLevel(hMoved, 2);
    assert(rec2Moved.ok);
    double maxRigidDetailErr = 0.0;
    for (size_t i = 0; i < l2Edited.vertexCount(); ++i) {
        const Eigen::Vector3d expected = rot25 * l2Edited.vertices()[i] + shift;
        maxRigidDetailErr = std::max(maxRigidDetailErr, (rec2Moved.cage.vertices()[i] - expected).norm());
    }
    std::cout << "  L0 drag (+20 mm & rot 25 deg): maxDetailPreserveErr=" << maxRigidDetailErr << " mm" << std::endl;
    assert(maxRigidDetailErr <= 0.05);

    // 2b. Non-rigid local pull on L0: measure that L2 detail amplitudes stay exact <= 0.05 mm in local Darboux frame
    MultiResLodHierarchy hLocalPull = h;
    for (auto& v : hLocalPull.baseCage.vertices()) {
        if (v.x() > 0.0) v.z() += 15.0 * (v.x() / 60.0);
    }
    const MultiResLodResult rec2Pulled = SubDMultiResLod::reconstructLevel(hLocalPull, 2);
    assert(rec2Pulled.ok);
    // Reconstruct smooth L2 reference (without L2 deltas) of hLocalPull and verify local detail magnitude matches
    MultiResLodHierarchy hLocalNoL2 = hLocalPull;
    SubDMultiResLod::clearLod(hLocalNoL2, 2);
    const MultiResLodResult ref2Pulled = SubDMultiResLod::reconstructLevel(hLocalNoL2, 2);
    assert(ref2Pulled.ok);
    double maxAmpDrift = 0.0;
    for (int vi : embossVerts) {
        const double ampOrig = (l2Edited.vertices()[static_cast<size_t>(vi)] - l2Base.cage.vertices()[static_cast<size_t>(vi)]).norm();
        const double ampPulled = (rec2Pulled.cage.vertices()[static_cast<size_t>(vi)] - ref2Pulled.cage.vertices()[static_cast<size_t>(vi)]).norm();
        maxAmpDrift = std::max(maxAmpDrift, std::abs(ampPulled - ampOrig));
    }
    assert(maxAmpDrift <= 0.05);

    // 3. Real PG1_aligned.stl Bake ShrinkWrap to LOD L1 & L2 -> RMS significantly improves vs L0!
    const std::string pg1Path = std::string(REPO_ROOT_DIR) + "/PG1_aligned.stl";
    assert(std::filesystem::exists(pg1Path));
    auto raw = loadStlStreaming(pg1Path);
    assert(raw && raw->triangleCount() == 7328641ULL);
    auto fullBvh = ScanBvh::build(raw);

    SmartRoiOptions roiOpts;
    roiOpts.mode = SmartRoiMode::Box;
    roiOpts.box.min[0] = -320.0f; roiOpts.box.max[0] = -40.0f;
    roiOpts.box.min[1] =  200.0f; roiOpts.box.max[1] = 500.0f;
    roiOpts.box.min[2] = -1000.0f; roiOpts.box.max[2] = -60.0f;
    roiOpts.box.valid = true;
    roiOpts.cleanOpts.weldTolMm = 1e-4;
    roiOpts.cleanOpts.isolateLargestComponent = true;
    roiOpts.cleanOpts.splitPinchVertices = true;
    roiOpts.cleanOpts.fillPinholes = true;
    roiOpts.cleanOpts.maxPinholeBoundaryEdges = 30;
    roiOpts.cleanOpts.smoothBoundaryIterations = 2;
    roiOpts.cleanOpts.sharpCreaseAngleDeg = 35.0;
    const SmartRoiResult roi = ScanSmartRoiOps::extractAndClean(*raw, *fullBvh, roiOpts);
    assert(roi.ok);

    InstantMeshesAdapter adapter;
    QuadRemeshOptions qOpts;
    qOpts.targetFaces = 240; // Coarse L0 (~240q -> L1 ~960q -> L2 ~3840q <= 8000!)
    qOpts.creaseAngleDeg = 35.0;
    qOpts.pureQuad = true;
    qOpts.deterministic = true;
    const QuadRemeshResult qr = adapter.remesh(roi.mesh, qOpts);
    assert(qr.ok && qr.quadRatio >= 0.9999);

    auto roiRaw = roi.mesh.toImmutableRawMesh();
    auto roiBvh = ScanBvh::build(roiRaw);
    assert(roiBvh && !roiBvh->empty());

    ShrinkWrapOptions swL0;
    swL0.maxIterations = 5;
    swL0.bakeLevel1Offset = false;
    swL0.samplesPerFaceAxis = 3;
    swL0.holeRimExcludeRadiusMm = 1.5;
    swL0.smoothFitRatio = 0.6;
    swL0.interiorHoleRimPoints = roi.mesh.interiorHoleRimPoints;
    const ShrinkWrapResult fitL0 = ShrinkWrapSolver::solve(qr.cage, roiBvh, swL0);
    assert(fitL0.ok);

    MultiResLodHierarchy pg1Lod;
    pg1Lod.baseCage = fitL0.fittedCage;
    ShrinkWrapOptions swBake = swL0;
    swBake.maxIterations = 4;
    const MultiResLodResult bakeL1 = SubDMultiResLod::bakeShrinkWrapToLod(pg1Lod, 1, roiBvh, swBake);
    assert(bakeL1.ok && bakeL1.maxRoundTripErrorMm <= 1e-9);
    ShrinkWrapOptions swBakeL2 = swBake;
    swBakeL2.maxIterations = 2;
    swBakeL2.samplesPerFaceAxis = 2;
    const MultiResLodResult bakeL2 = SubDMultiResLod::bakeShrinkWrapToLod(pg1Lod, 2, roiBvh, swBakeL2);
    assert(bakeL2.ok && bakeL2.maxRoundTripErrorMm <= 1e-9 && bakeL2.stats.faceCount <= 8000ULL);
    std::cout << "  PG1 Bake LOD: L0_RMS=" << fitL0.deviationMap.rmsMm
              << " mm -> L1_Baked_RMS=" << bakeL1.rmsAfterMm
              << " mm (" << bakeL1.stats.faceCount << "q) -> L2_Baked_RMS=" << bakeL2.rmsAfterMm
              << " mm (" << bakeL2.stats.faceCount << "q)" << std::endl;
    assert(bakeL1.rmsAfterMm < fitL0.deviationMap.rmsMm * 0.80);
    assert(bakeL2.rmsAfterMm <= bakeL1.rmsAfterMm + 0.02);

    // Clear LOD restores clean base-only hierarchy
    SubDMultiResLod::clearLod(pg1Lod, 1);
    assert(pg1Lod.levels.empty() && pg1Lod.activeEditLevel == 0);
    std::cout << "  PASS" << std::endl;
}

void testGbSfW2_06_PowerShellVariableTAndPiercing()
{
    std::cout << "[W2-S2-2] GB-SF-W2-06 Power Shell (Variable-t 2mm vs 4mm + 2 Open Faces + Auto-Relief)..." << std::endl;

    // 1. Closed box (14 x 6 x 6 -> enough width for clean 2mm vs 4mm core zones + <= 0.5 mm/edge transition)
    //    Pierce 2 open faces (1 on top +Z, 1 on +Y side) -> watertight closed solid cage, nonManifold == 0!
    SubDCage box = SubDCage::makeBox(140.0, 60.0, 60.0, 14, 4, 4);
    std::vector<int> openFaces;
    int topOpen = -1, sideOpen = -1;
    for (int f = 0; f < static_cast<int>(box.faceCount()); ++f) {
        const auto& fv = box.faces()[static_cast<size_t>(f)];
        Eigen::Vector3d c = Eigen::Vector3d::Zero();
        for (int vi : fv) c += box.vertices()[static_cast<size_t>(vi)];
        c /= static_cast<double>(fv.size());
        // Tag left half (x < 0) as Region 10 (2.0 mm), right half (x >= 0) as Region 20 (4.0 mm)
        const int regId = (c.x() < 0.0) ? 10 : 20;
        const int origGrp = box.faceBoundaryGroup(f);
        box.setFaceBoundaryGroup(f, SubDCage::packFaceGroup(SubDCage::kSkinNone, regId));
        if (origGrp == 2 && topOpen < 0 && std::abs(c.x() + 35.0) < 10.0 && std::abs(c.y()) < 12.0) {
            topOpen = f;
        }
        if (origGrp == 4 && sideOpen < 0 && std::abs(c.x() - 35.0) < 10.0 && std::abs(c.z() - 30.0) < 12.0) {
            sideOpen = f;
        }
    }
    assert(topOpen >= 0 && sideOpen >= 0 && topOpen != sideOpen);
    openFaces = {topOpen, sideOpen};

    PowerShellOptions psOpts;
    psOpts.baseOptions.thicknessMm = 2.5;
    psOpts.baseOptions.inward = true;
    psOpts.baseOptions.rimProfile = RimProfile::SoftBevel;
    psOpts.regionThicknessMm[10] = 2.0;
    psOpts.regionThicknessMm[20] = 4.0;
    psOpts.openFaceIndices = openFaces;
    psOpts.maxTransitionSlopeMmPerEdge = 0.50;
    psOpts.enableLocalPinchRelief = true;

    const PowerShellResult psRes = SubDPowerShellOps::shell(box, psOpts);
    assert(psRes.thicken.ok);
    assert(psRes.thicken.stats.isClosedManifold);
    assert(psRes.thicken.stats.nonManifoldEdgeCount == 0ULL);
    assert(psRes.piercedFaceCount == 2);
    assert(psRes.maxTransitionSlopeMeasuredMm <= 0.5001);
    assert(psRes.maxOuterSkinDriftMm <= 0.02);
    assert(SubDTopologyOps::checkSelfIntersection(psRes.thicken.closedCage).ok);

    // Verify core thickness per region matches 2.0 +/- 0.15 mm & 4.0 +/- 0.15 mm!
    const double tReg10 = psRes.coreThicknessByRegionMm.at(10);
    const double tReg20 = psRes.coreThicknessByRegionMm.at(20);
    std::cout << "  PowerShell (2 pierced faces, SoftBevel): faces=" << psRes.thicken.stats.faceCount
              << " reg10=" << tReg10 << " mm (target 2.0), reg20=" << tReg20 << " mm (target 4.0)"
              << " maxSlope=" << psRes.maxTransitionSlopeMeasuredMm << " mm/edge" << std::endl;
    assert(std::abs(tReg10 - 2.0) <= 0.15);
    assert(std::abs(tReg20 - 4.0) <= 0.15);

    // Also test RimProfile::Rounded on the same 2-pierced-face shell
    PowerShellOptions psRound = psOpts;
    psRound.baseOptions.rimProfile = RimProfile::Rounded;
    const PowerShellResult rRound = SubDPowerShellOps::shell(box, psRound);
    assert(rRound.thicken.ok && rRound.thicken.stats.isClosedManifold && rRound.thicken.stats.nonManifoldEdgeCount == 0ULL);
    OpenSubdivEvaluator eval;
    std::string err;
    assert(eval.initialize(rRound.thicken.closedCage, {}, &err));

    // 2. Auto-Relief Pass on concave V-bend fillet: OuterSkin drift <= 0.02 mm, minT improves or holds,
    //    and impossible tight fillet STILL triggers WARN_THICKEN_CLAMPED!
    SubDCage tightV = makeFilletedVBendShell(1.50, 20.0, 40.0, 4, 4);
    PowerShellOptions reliefOff;
    reliefOff.baseOptions.thicknessMm = 3.0;
    reliefOff.baseOptions.inward = true;
    reliefOff.enableLocalPinchRelief = false;
    const PowerShellResult noRelief = SubDPowerShellOps::shell(tightV, reliefOff);

    PowerShellOptions reliefOn = reliefOff;
    reliefOn.enableLocalPinchRelief = true;
    reliefOn.maxPinchReliefPasses = 6;
    const PowerShellResult withRelief = SubDPowerShellOps::shell(tightV, reliefOn);

    assert(noRelief.thicken.ok && withRelief.thicken.ok);
    assert(withRelief.thicken.stats.isClosedManifold && withRelief.thicken.stats.nonManifoldEdgeCount == 0ULL);
    assert(withRelief.maxOuterSkinDriftMm <= 0.02);
    assert(withRelief.relievedVertexCount > 0);
    assert(withRelief.thicken.minMeasuredThicknessMm > noRelief.thicken.minMeasuredThicknessMm + 0.05);
    assert(SubDTopologyOps::checkSelfIntersection(withRelief.thicken.closedCage).ok);
    // Extreme tight fillet R=1.0 mm, t=3.5 mm MUST still emit WARN_THICKEN_CLAMPED
    SubDCage impossibleV = makeFilletedVBendShell(1.0, 20.0, 40.0, 4, 4);
    PowerShellOptions impOpts = reliefOn;
    impOpts.baseOptions.thicknessMm = 3.5;
    const PowerShellResult impRes = SubDPowerShellOps::shell(impossibleV, impOpts);
    assert(impRes.thicken.ok && impRes.thicken.warnClamped && impRes.thicken.diagnosticCode == "WARN_THICKEN_CLAMPED");
    assert(impRes.maxOuterSkinDriftMm <= 0.02);
    std::cout << "  Auto-Relief (R=1.5 t=3.0): minT " << noRelief.thicken.minMeasuredThicknessMm
              << " -> " << withRelief.thicken.minMeasuredThicknessMm
              << " mm (relievedVerts=" << withRelief.relievedVertexCount
              << ", outerDrift=" << withRelief.maxOuterSkinDriftMm << " mm): PASS" << std::endl;
}

void testGbSfW2_07_DimensionDrivenSubD()
{
    std::cout << "[W2-S2-3] GB-SF-W2-07 Dimension-Driven Sub-D (Dist=120, Edge=30, Plane=15, Angle=90 + Pin & Sym)..." << std::endl;

    // Build symmetric 4x4 planar grid centered at X=0 (X in [-50, 50], Y in [-40, 40], Z = 0)
    // Stride = 5 (cols 0..4: x = -50, -25, 0, +25, +50; rows 0..4: y = -40, -20, 0, +20, +40)
    SubDCage cage = SubDCage::makePlaneGrid(100.0, 80.0, 4, 4);
    auto vid = [](int i, int j) { return j * 5 + i; };

    // Perturb corner angles so EdgeAngle=90 deg is genuinely non-trivial
    cage.vertices()[static_cast<size_t>(vid(1, 0))].x() -= 6.0;
    cage.vertices()[static_cast<size_t>(vid(3, 0))].x() += 6.0;
    cage.vertices()[static_cast<size_t>(vid(1, 1))].y() += 5.0;
    cage.vertices()[static_cast<size_t>(vid(3, 1))].y() += 5.0;

    // Pin centerline origin vertex vid(2, 2) = (0, 0, 0)
    const int pinV = vid(2, 2);
    cage.setVertexPinned(pinV, true);
    const Eigen::Vector3d pinBefore = cage.vertices()[static_cast<size_t>(pinV)];

    std::vector<SubDDimensionConstraint> cons;
    // 1. VertexDistanceMm = 120.0 mm across symmetric left/right outer corners vid(0, 4) <-> vid(4, 4)
    {
        SubDDimensionConstraint c;
        c.id = 1;
        c.kind = SubDDimConstraintKind::VertexDistanceMm;
        c.vA = vid(0, 4);
        c.vB = vid(4, 4);
        c.targetValue = 120.0;
        cons.push_back(c);
    }
    // 2. EdgeLengthMm = 30.0 mm on centerline vertical edge vid(2, 2) -> vid(2, 3)
    {
        SubDDimensionConstraint c;
        c.id = 2;
        c.kind = SubDDimConstraintKind::EdgeLengthMm;
        c.vA = vid(2, 2);
        c.vB = vid(2, 3);
        c.targetValue = 30.0;
        cons.push_back(c);
    }
    // 3. PlaneOffsetMm = 15.0 mm above Z=0 plane on symmetric raised ridge vertices vid(1, 3), vid(2, 3), vid(3, 3)
    {
        SubDDimensionConstraint c;
        c.id = 3;
        c.kind = SubDDimConstraintKind::PlaneOffsetMm;
        c.vertexIndices = {vid(1, 3), vid(2, 3), vid(3, 3)};
        c.planeOrigin = Eigen::Vector3d::Zero();
        c.planeNormal = Eigen::Vector3d::UnitZ();
        c.targetValue = 15.0;
        cons.push_back(c);
    }
    // 4. EdgeAngleDeg = 90.0 deg at symmetric front edge pair (vid(1,0)->vid(2,0)) vs (vid(1,0)->vid(1,1))
    {
        SubDDimensionConstraint c;
        c.id = 4;
        c.kind = SubDDimConstraintKind::EdgeAngleDeg;
        c.vA = vid(1, 0);
        c.vB = vid(2, 0);
        c.vC = vid(1, 0);
        c.vD = vid(1, 1);
        c.targetValue = 90.0;
        cons.push_back(c);
    }

    SubDDimensionSolveOptions sOpts;
    sOpts.maxIterations = 30;
    sOpts.distTolMm = 0.01;
    sOpts.angleTolDeg = 0.05;
    sOpts.respectPinned = true;
    sOpts.useSymmetryPlane = true;
    sOpts.symmetryPlane.origin = Eigen::Vector3d::Zero();
    sOpts.symmetryPlane.normal = Eigen::Vector3d::UnitX();
    sOpts.symmetryPlane.mode = SymmetryMode::InternalSymmetry;

    const SubDDimensionSolveResult res = SubDDimensionSolver::solve(cage, cons, sOpts);
    assert(res.ok);
    assert(res.maxDistResidualMm <= 0.01);
    assert(res.maxAngleResidualDeg <= 0.05);

    const auto& V = res.solvedCage.vertices();
    // Pin drift == 0.000 mm
    assert((V[static_cast<size_t>(pinV)] - pinBefore).norm() == 0.0);
    // Direct independent measurement of all 4 constraints
    const double d120 = (V[static_cast<size_t>(vid(4, 4))] - V[static_cast<size_t>(vid(0, 4))]).norm();
    const double e30 = (V[static_cast<size_t>(vid(2, 3))] - V[static_cast<size_t>(vid(2, 2))]).norm();
    assert(std::abs(d120 - 120.0) <= 0.01);
    assert(std::abs(e30 - 30.0) <= 0.01);
    for (int vi : {vid(1, 3), vid(2, 3), vid(3, 3)}) {
        assert(std::abs(V[static_cast<size_t>(vi)].z() - 15.0) <= 0.01);
    }
    const Eigen::Vector3d u1 = (V[static_cast<size_t>(vid(2, 0))] - V[static_cast<size_t>(vid(1, 0))]).normalized();
    const Eigen::Vector3d u2 = (V[static_cast<size_t>(vid(1, 1))] - V[static_cast<size_t>(vid(1, 0))]).normalized();
    const double ang90 = std::acos(std::clamp(u1.dot(u2), -1.0, 1.0)) * kRadToDeg;
    assert(std::abs(ang90 - 90.0) <= 0.05);

    // Verify X=0 mirror symmetry across the ENTIRE solved cage (left col i mirrors right col 4-i!)
    double maxSymErr = 0.0;
    for (int j = 0; j <= 4; ++j) {
        assert(std::abs(V[static_cast<size_t>(vid(2, j))].x()) <= 1e-4);
        for (int i = 0; i < 2; ++i) {
            const Eigen::Vector3d& pL = V[static_cast<size_t>(vid(i, j))];
            const Eigen::Vector3d& pR = V[static_cast<size_t>(vid(4 - i, j))];
            const Eigen::Vector3d mirrored(-pL.x(), pL.y(), pL.z());
            maxSymErr = std::max(maxSymErr, (pR - mirrored).norm());
        }
    }
    std::cout << "  DimensionSolver: iters=" << res.iterations
              << " maxDistRes=" << res.maxDistResidualMm << " mm"
              << " maxAngleRes=" << res.maxAngleResidualDeg << " deg"
              << " maxSymErr=" << maxSymErr << " mm (d=" << d120 << ", e=" << e30 << ", ang=" << ang90 << "): PASS" << std::endl;
    assert(maxSymErr <= 1e-3);
}

void testGbSfW2_Neg02_LodHardBudgetCap()
{
    std::cout << "[W2-S2-4] GB-SF-W2-NEG-02 Multi-Res LOD Hard Cap (level > 2 & faces > 8,000)..." << std::endl;

    MultiResLodHierarchy h;
    h.baseCage = SubDCage::makePlaneGrid(100.0, 100.0, 4, 4);

    // 1. Level 3 (> 2) -> ERR_LOD_FACE_BUDGET_EXCEEDED
    const auto rLvl3 = SubDMultiResLod::reconstructLevel(h, 3);
    assert(!rLvl3.ok && rLvl3.diagnosticCode == "ERR_LOD_FACE_BUDGET_EXCEEDED");

    const auto rLvlNeg = SubDMultiResLod::reconstructLevel(h, -1);
    assert(!rLvlNeg.ok && rLvlNeg.diagnosticCode == "ERR_LOD_FACE_BUDGET_EXCEEDED");

    const auto eLvl3 = SubDMultiResLod::encodeDetailsFromWorld(h, 3, h.baseCage);
    assert(!eLvl3.ok && eLvl3.diagnosticCode == "ERR_LOD_FACE_BUDGET_EXCEEDED");

    // 2. Base cage with 600 quads -> L2 = 600 * 16 = 9,600 > 8,000 -> ERR_LOD_FACE_BUDGET_EXCEEDED!
    MultiResLodHierarchy bigH;
    bigH.baseCage = SubDCage::makePlaneGrid(200.0, 200.0, 30, 20); // 600 quads
    assert(SubDMultiResLod::predictFaceCount(bigH.baseCage, 1) == 2400ULL);
    assert(SubDMultiResLod::predictFaceCount(bigH.baseCage, 2) == 9600ULL);

    const auto rBigL1 = SubDMultiResLod::reconstructLevel(bigH, 1);
    assert(rBigL1.ok && rBigL1.stats.faceCount == 2400ULL); // L1 = 2,400 <= 8,000 is allowed

    const auto rBigL2 = SubDMultiResLod::reconstructLevel(bigH, 2);
    assert(!rBigL2.ok && rBigL2.diagnosticCode == "ERR_LOD_FACE_BUDGET_EXCEEDED");

    const auto bBigL2 = SubDMultiResLod::bakeShrinkWrapToLod(bigH, 2, nullptr);
    assert(!bBigL2.ok && bBigL2.diagnosticCode == "ERR_LOD_FACE_BUDGET_EXCEEDED");

    std::cout << "  LOD Hard Cap (level=3, 9600>8000): ERR_LOD_FACE_BUDGET_EXCEEDED verified: PASS" << std::endl;
}

void testGbSfW2_Neg03_DimOverconstrainedAndPowerShellErrors()
{
    std::cout << "[W2-S2-5] GB-SF-W2-NEG-03 Overconstrained DimensionSolver (0 cage mutation) & PowerShell errors..." << std::endl;

    SubDCage cage = SubDCage::makePlaneGrid(100.0, 60.0, 2, 2);
    const SubDCage snapshot = cage;

    // 1. Direct conflicting EdgeLength constraints on same edge (0, 1): 50 mm AND 80 mm!
    SubDDimensionConstraint c1;
    c1.id = 101;
    c1.kind = SubDDimConstraintKind::EdgeLengthMm;
    c1.vA = 0; c1.vB = 1;
    c1.targetValue = 50.0;

    SubDDimensionConstraint c2 = c1;
    c2.id = 102;
    c2.targetValue = 80.0;

    const SubDDimensionSolveResult rDirect = SubDDimensionSolver::solve(cage, {c1, c2});
    assert(!rDirect.ok);
    assert(rDirect.diagnosticCode == "ERR_SUBD_DIM_OVERCONSTRAINED");
    assert(std::find(rDirect.conflictingConstraintIds.begin(), rDirect.conflictingConstraintIds.end(), 101) !=
           rDirect.conflictingConstraintIds.end());
    assert(std::find(rDirect.conflictingConstraintIds.begin(), rDirect.conflictingConstraintIds.end(), 102) !=
           rDirect.conflictingConstraintIds.end());
    assert(maxCageDiffMm(cage, snapshot) == 0.0);
    assert(maxCageDiffMm(rDirect.solvedCage, snapshot) == 0.0);

    // 2. Indirect triangle-inequality conflict: d(0,1)=20, d(1,2)=20, d(0,2)=90 (impossible!)
    SubDDimensionConstraint t1; t1.id = 201; t1.kind = SubDDimConstraintKind::VertexDistanceMm; t1.vA = 0; t1.vB = 1; t1.targetValue = 20.0;
    SubDDimensionConstraint t2; t2.id = 202; t2.kind = SubDDimConstraintKind::VertexDistanceMm; t2.vA = 1; t2.vB = 2; t2.targetValue = 20.0;
    SubDDimensionConstraint t3; t3.id = 203; t3.kind = SubDDimConstraintKind::VertexDistanceMm; t3.vA = 0; t3.vB = 2; t3.targetValue = 90.0;
    const SubDDimensionSolveResult rTri = SubDDimensionSolver::solve(cage, {t1, t2, t3});
    assert(!rTri.ok);
    assert(rTri.diagnosticCode == "ERR_SUBD_DIM_OVERCONSTRAINED");
    assert(!rTri.conflictingConstraintIds.empty());
    assert(maxCageDiffMm(cage, snapshot) == 0.0);
    assert(maxCageDiffMm(rTri.solvedCage, snapshot) == 0.0);

    // 2b. All vertices of a constraint pinned (0 free DOFs, violated target) -> ERR_SUBD_DIM_OVERCONSTRAINED & 0 mutation
    SubDCage pinnedCage = cage;
    pinnedCage.setVertexPinned(0, true);
    pinnedCage.setVertexPinned(1, true);
    SubDDimensionConstraint cPin;
    cPin.id = 301; cPin.kind = SubDDimConstraintKind::EdgeLengthMm; cPin.vA = 0; cPin.vB = 1; cPin.targetValue = 99.0;
    const SubDDimensionSolveResult rPin = SubDDimensionSolver::solve(pinnedCage, {cPin});
    assert(!rPin.ok && rPin.diagnosticCode == "ERR_SUBD_DIM_OVERCONSTRAINED");
    assert(std::find(rPin.conflictingConstraintIds.begin(), rPin.conflictingConstraintIds.end(), 301) !=
           rPin.conflictingConstraintIds.end());
    assert(maxCageDiffMm(rPin.solvedCage, pinnedCage) == 0.0);

    // 3. PowerShell on closed cage with 0 openFaceIndices must reject cleanly without crash
    SubDCage closedBox = SubDCage::makeBox(40.0, 40.0, 40.0, 2, 2, 2);
    PowerShellOptions badPs;
    badPs.baseOptions.thicknessMm = 2.0;
    const PowerShellResult rBadPs = SubDPowerShellOps::shell(closedBox, badPs);
    assert(!rBadPs.thicken.ok && !rBadPs.thicken.diagnosticCode.empty());

    std::cout << "  Overconstrained DimSolver (direct + triangle conflict, 0.000 mm mutation) & PowerShell guard: PASS" << std::endl;
}

void testReviewerAdversarialProbesW2S2()
{
    std::cout << "[W2-S2-6] Reviewer Adversarial Edge-Case Probes..." << std::endl;
    int failures = 0;
    auto check = [&](const char* name, bool cond) {
        if (!cond) {
            std::cout << "  [FAIL] " << name << std::endl;
            failures++;
        } else {
            std::cout << "  [OK]   " << name << std::endl;
        }
    };

    // Probe 1: PowerShell large thickness jump (1 mm vs 10 mm) MUST respect maxTransitionSlopeMmPerEdge <= 0.50!
    {
        SubDCage grid = SubDCage::makePlaneGrid(240.0, 40.0, 24, 2);
        for (int f = 0; f < static_cast<int>(grid.faceCount()); ++f) {
            const auto& fv = grid.faces()[static_cast<size_t>(f)];
            double cx = 0.0;
            for (int vi : fv) cx += grid.vertices()[static_cast<size_t>(vi)].x();
            cx /= fv.size();
            grid.setFaceBoundaryGroup(f, SubDCage::packFaceGroup(SubDCage::kSkinNone, (cx < 0.0) ? 1 : 2));
        }
        PowerShellOptions ps;
        ps.baseOptions.thicknessMm = 2.0;
        ps.regionThicknessMm[1] = 1.0;
        ps.regionThicknessMm[2] = 10.0;
        ps.maxTransitionSlopeMmPerEdge = 0.50;
        const auto r = SubDPowerShellOps::shell(grid, ps);
        std::cout << "    PowerShell 1mm->10mm maxSlope=" << r.maxTransitionSlopeMeasuredMm << " mm/edge" << std::endl;
        check("PowerShell 1mm->10mm satisfies maxTransitionSlope <= 0.50 mm/edge",
              r.thicken.ok && r.maxTransitionSlopeMeasuredMm <= 0.5005);
    }

    // Probe 2: PowerShell piercing 2 ADJACENT faces (merged window) & 2 VERTEX-TOUCHING faces (pinch!)
    {
        SubDCage box = SubDCage::makeBox(80.0, 80.0, 40.0, 4, 4, 2);
        // Find top faces on a 4x4 grid indexed by (cx, cy)
        std::vector<int> topGrid(16, -1);
        for (int f = 0; f < static_cast<int>(box.faceCount()); ++f) {
            if (box.faceBoundaryGroup(f) != 2) continue;
            Eigen::Vector3d c = Eigen::Vector3d::Zero();
            for (int vi : box.faces()[static_cast<size_t>(f)]) c += box.vertices()[static_cast<size_t>(vi)];
            c /= 4.0;
            const int ix = std::clamp(static_cast<int>((c.x() + 40.0) / 20.0), 0, 3);
            const int iy = std::clamp(static_cast<int>((c.y() + 40.0) / 20.0), 0, 3);
            topGrid[static_cast<size_t>(iy * 4 + ix)] = f;
        }
        // Adjacent faces (1,1) and (2,1) -> merged rectangular opening
        PowerShellOptions psAdj;
        psAdj.baseOptions.thicknessMm = 2.5;
        psAdj.baseOptions.rimProfile = RimProfile::Rounded;
        psAdj.openFaceIndices = {topGrid[5], topGrid[6]};
        const auto rAdj = SubDPowerShellOps::shell(box, psAdj);
        check("PowerShell piercing 2 adjacent faces (Rounded rim) watertight & no self-int",
              rAdj.thicken.ok && rAdj.thicken.stats.isClosedManifold &&
              rAdj.thicken.stats.nonManifoldEdgeCount == 0ULL &&
              SubDTopologyOps::checkSelfIntersection(rAdj.thicken.closedCage).ok);

        // Checkerboard pinch faces (1,1) and (2,2) -> touch at single vertex -> MUST reject with ERR_POWERSHELL_INVALID_PIERCE!
        PowerShellOptions psPinch = psAdj;
        psPinch.openFaceIndices = {topGrid[5], topGrid[10]};
        const auto rPinch = SubDPowerShellOps::shell(box, psPinch);
        check("PowerShell piercing 2 vertex-touching faces rejects with ERR_POWERSHELL_INVALID_PIERCE",
              !rPinch.thicken.ok && rPinch.thicken.diagnosticCode == "ERR_POWERSHELL_INVALID_PIERCE");
    }

    // Probe 3: PowerShell on OPEN cage + piercing an interior face (2 boundary loops: outer + hole!) + Rounded Auto-Relief
    {
        SubDCage openPatch = SubDCage::makeCurvedOpenPatch(100.0, 100.0, 4, 4, 8.0);
        PowerShellOptions psOpen;
        psOpen.baseOptions.thicknessMm = 2.5;
        psOpen.baseOptions.rimProfile = RimProfile::Rounded;
        psOpen.openFaceIndices = {5}; // interior face of 4x4 grid!
        const auto rOpen = SubDPowerShellOps::shell(openPatch, psOpen);
        check("PowerShell open cage + pierced interior hole (Rounded) watertight",
              rOpen.thicken.ok && rOpen.thicken.stats.isClosedManifold &&
              rOpen.thicken.stats.nonManifoldEdgeCount == 0ULL &&
              SubDTopologyOps::checkSelfIntersection(rOpen.thicken.closedCage).ok);

        // Tight V-bend with RimProfile::Rounded + Auto-Relief
        SubDCage tightV = makeFilletedVBendShell(1.50, 20.0, 40.0, 4, 4);
        PowerShellOptions psVRound;
        psVRound.baseOptions.thicknessMm = 3.0;
        psVRound.baseOptions.inward = true;
        psVRound.baseOptions.rimProfile = RimProfile::Rounded;
        psVRound.enableLocalPinchRelief = true;
        const auto rVRound = SubDPowerShellOps::shell(tightV, psVRound);
        check("PowerShell tight V-bend with RimProfile::Rounded + Auto-Relief no self-int",
              rVRound.thicken.ok && rVRound.thicken.stats.isClosedManifold &&
              SubDTopologyOps::checkSelfIntersection(rVRound.thicken.closedCage).ok);
    }

    // Probe 4: DimensionSolver EdgeAngleDeg = 90 deg on two 180-deg antiparallel collinear edges sharing vA == vC!
    {
        SubDCage grid = SubDCage::makePlaneGrid(100.0, 60.0, 2, 2);
        // Bottom row vertices 0=(-50,-30,0), 1=(0,-30,0), 2=(50,-30,0):
        // Edges (1->0) and (1->2) are 180 deg antiparallel! Ask for 90 deg!
        SubDDimensionConstraint c;
        c.id = 401;
        c.kind = SubDDimConstraintKind::EdgeAngleDeg;
        c.vA = 1; c.vB = 0;
        c.vC = 1; c.vD = 2;
        c.targetValue = 90.0;
        const auto r = SubDDimensionSolver::solve(grid, {c});
        std::cout << "    DimSolver 180-deg antiparallel -> 90 deg: ok=" << r.ok
                  << " angRes=" << r.maxAngleResidualDeg << " iters=" << r.iterations << std::endl;
        check("DimensionSolver resolves 180-deg antiparallel edges -> 90 deg cleanly",
              r.ok && r.maxAngleResidualDeg <= 0.05);
    }

    // Probe 5: DimensionSolver asymmetric high-weight constraints under active SymmetryPlaneSpec MUST fail (not silently break symmetry!)
    {
        SubDCage grid = SubDCage::makePlaneGrid(100.0, 80.0, 4, 4);
        auto vid = [](int i, int j) { return j * 5 + i; };
        SubDDimensionConstraint cL;
        cL.id = 501; cL.kind = SubDDimConstraintKind::PlaneOffsetMm;
        cL.vertexIndices = {vid(0, 2)}; cL.planeNormal = Eigen::Vector3d::UnitZ();
        cL.targetValue = 10.0; cL.weight = 100.0;
        SubDDimensionConstraint cR = cL;
        cR.id = 502; cR.vertexIndices = {vid(4, 2)}; cR.targetValue = 11.0; cR.weight = 100.0;

        SubDDimensionSolveOptions sOpts;
        sOpts.useSymmetryPlane = true;
        sOpts.symmetryPlane.origin = Eigen::Vector3d::Zero();
        sOpts.symmetryPlane.normal = Eigen::Vector3d::UnitX();
        const auto r = SubDDimensionSolver::solve(grid, {cL, cR}, sOpts);
        const double symErr = (r.solvedCage.vertices()[static_cast<size_t>(vid(4, 2))] -
                               Eigen::Vector3d(-r.solvedCage.vertices()[static_cast<size_t>(vid(0, 2))].x(),
                                                r.solvedCage.vertices()[static_cast<size_t>(vid(0, 2))].y(),
                                                r.solvedCage.vertices()[static_cast<size_t>(vid(0, 2))].z())).norm();
        std::cout << "    DimSolver asymmetric high-weight under Symmetry: ok=" << r.ok
                  << " symErr=" << symErr << " code=" << r.diagnosticCode << std::endl;
        check("DimensionSolver rejects asymmetric constraints breaking SymmetryPlaneSpec",
              !r.ok && r.diagnosticCode == "ERR_SUBD_DIM_OVERCONSTRAINED" && symErr <= 1e-9);
        // Probe 5b: Asymmetric VERY high-weight constraint (w=10000 >> wSym=800) under SymmetryPlaneSpec!
        SubDDimensionConstraint cL2 = cL; cL2.weight = 10000.0; cL2.targetValue = 10.0;
        SubDDimensionConstraint cR2 = cR; cR2.weight = 10000.0; cR2.targetValue = 10.4;
        const auto r2 = SubDDimensionSolver::solve(grid, {cL2, cR2}, sOpts);
        const double symErr2 = (r2.solvedCage.vertices()[static_cast<size_t>(vid(4, 2))] -
                                Eigen::Vector3d(-r2.solvedCage.vertices()[static_cast<size_t>(vid(0, 2))].x(),
                                                 r2.solvedCage.vertices()[static_cast<size_t>(vid(0, 2))].y(),
                                                 r2.solvedCage.vertices()[static_cast<size_t>(vid(0, 2))].z())).norm();
        std::cout << "    DimSolver asymmetric w=10000 under Symmetry: ok=" << r2.ok
                  << " symErr=" << symErr2 << " distRes=" << r2.maxDistResidualMm << std::endl;
        check("DimensionSolver rejects w=10000 asymmetric constraints breaking SymmetryPlaneSpec",
              !r2.ok && r2.diagnosticCode == "ERR_SUBD_DIM_OVERCONSTRAINED" && symErr2 <= 1e-9);
    }

    // Probe 8: WASM ConjugateGradient solver path on GB-SF-W2-07 & larger 8x8 symmetric cage
    {
        SubDCage cage = SubDCage::makePlaneGrid(100.0, 80.0, 8, 8);
        auto vid = [](int i, int j) { return j * 9 + i; };
        cage.vertices()[static_cast<size_t>(vid(2, 0))].x() -= 5.0;
        cage.vertices()[static_cast<size_t>(vid(6, 0))].x() += 5.0;
        cage.vertices()[static_cast<size_t>(vid(2, 1))].y() += 4.0;
        cage.vertices()[static_cast<size_t>(vid(6, 1))].y() += 4.0;
        cage.setVertexPinned(vid(4, 4), true);

        std::vector<SubDDimensionConstraint> cons;
        { SubDDimensionConstraint c; c.id = 1; c.kind = SubDDimConstraintKind::VertexDistanceMm; c.vA = vid(0, 8); c.vB = vid(8, 8); c.targetValue = 120.0; cons.push_back(c); }
        { SubDDimensionConstraint c; c.id = 2; c.kind = SubDDimConstraintKind::EdgeLengthMm; c.vA = vid(4, 4); c.vB = vid(4, 5); c.targetValue = 15.0; cons.push_back(c); }
        { SubDDimensionConstraint c; c.id = 3; c.kind = SubDDimConstraintKind::PlaneOffsetMm; c.vertexIndices = {vid(3, 6), vid(4, 6), vid(5, 6)}; c.planeNormal = Eigen::Vector3d::UnitZ(); c.targetValue = 12.0; cons.push_back(c); }
        { SubDDimensionConstraint c; c.id = 4; c.kind = SubDDimConstraintKind::EdgeAngleDeg; c.vA = vid(2, 0); c.vB = vid(3, 0); c.vC = vid(2, 0); c.vD = vid(2, 1); c.targetValue = 90.0; cons.push_back(c); }

        SubDDimensionSolveOptions sOpts;
        sOpts.useSymmetryPlane = true;
        sOpts.symmetryPlane.origin = Eigen::Vector3d::Zero();
        sOpts.symmetryPlane.normal = Eigen::Vector3d::UnitX();
        sOpts.useIterativeCgSolver = true;
        const auto rCg = SubDDimensionSolver::solve(cage, cons, sOpts);
        std::cout << "    WASM-CG DimSolver 8x8 (243 DOFs) + Sym: ok=" << rCg.ok
                  << " distRes=" << rCg.maxDistResidualMm << " angRes=" << rCg.maxAngleResidualDeg
                  << " iters=" << rCg.iterations << std::endl;
        check("WASM-CG DimSolver 8x8 + Symmetry converges <= 0.01 mm & <= 0.05 deg",
              rCg.ok && rCg.maxDistResidualMm <= 0.01 && rCg.maxAngleResidualDeg <= 0.05);
    }

    // Probe 6: DimensionSolver narrow symmetric cage (mirror vertices at x = +/-0.35 mm < default weldTol 0.50 mm!)
    {
        SubDCage narrow = SubDCage::makePlaneGrid(1.4, 20.0, 2, 2); // cols at x = -0.7, 0.0, +0.7
        // Scale X by 0.5 -> cols at x = -0.35, 0.0, +0.35 (both +/-0.35 < default weldToleranceMm=0.50!)
        for (auto& v : narrow.vertices()) v.x() *= 0.5;
        SubDDimensionConstraint c;
        c.id = 601; c.kind = SubDDimConstraintKind::EdgeLengthMm;
        c.vA = 1; c.vB = 4; // centerline edge along Y
        c.targetValue = 12.0;
        SubDDimensionSolveOptions sOpts;
        sOpts.useSymmetryPlane = true;
        sOpts.symmetryPlane.origin = Eigen::Vector3d::Zero();
        sOpts.symmetryPlane.normal = Eigen::Vector3d::UnitX();
        const auto r = SubDDimensionSolver::solve(narrow, {c}, sOpts);
        const double xSpan = r.solvedCage.vertices()[2].x() - r.solvedCage.vertices()[0].x();
        std::cout << "    DimSolver narrow +/-0.35mm under default weldTol=0.50: ok=" << r.ok
                  << " xSpan=" << xSpan << " (expected ~0.70)" << std::endl;
        check("DimensionSolver preserves narrow +/-0.35mm mirror pairs without collapsing to X=0",
              r.ok && std::abs(xSpan - 0.70) < 0.05);
    }

    // Probe 7: MultiResLod encodeDetailsFromWorld rejects mismatched face connectivity (same V/F counts, different faces)
    {
        MultiResLodHierarchy h;
        h.baseCage = SubDCage::makePlaneGrid(40.0, 40.0, 2, 2);
        const auto l1 = SubDMultiResLod::reconstructLevel(h, 1);
        SubDCage badTopo = l1.cage;
        std::reverse(badTopo.faces()[0].begin(), badTopo.faces()[0].end()); // flip face 0 winding!
        const auto enc = SubDMultiResLod::encodeDetailsFromWorld(h, 1, badTopo);
        std::cout << "    MultiResLod mismatched face connectivity: ok=" << enc.ok << " code=" << enc.diagnosticCode << std::endl;
        check("MultiResLod rejects editedWorldCage with mismatched face connectivity",
              !enc.ok && enc.diagnosticCode == "ERR_LOD_TOPOLOGY_MISMATCH");
    }

    std::cout << "  W2-S2 Adversarial probe failures: " << failures << std::endl;
    assert(failures == 0);
}

} // namespace

int main()
{
    testGbSfW2_05_MultiResLocalFrameLod();
    testGbSfW2_06_PowerShellVariableTAndPiercing();
    testGbSfW2_07_DimensionDrivenSubD();
    testGbSfW2_Neg02_LodHardBudgetCap();
    testGbSfW2_Neg03_DimOverconstrainedAndPowerShellErrors();
    testReviewerAdversarialProbesW2S2();
    std::cout << "\nALL SubDWave2LodPowerShellDimTest CHECKS PASSED!" << std::endl;
    return 0;
}
