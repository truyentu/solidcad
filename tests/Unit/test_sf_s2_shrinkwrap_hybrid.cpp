// tests/Unit/test_sf_s2_shrinkwrap_hybrid.cpp
// SF-S2 Headless TDD Test Suite: ShrinkWrap Hybrid Pin/Free-Pull + SignedDeviationMap (GB-SF-08 & GB-SF-01 L1).
// Layer 1 ONLY (ZERO OCCT, ZERO Qt, ZERO VTK).

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/StlStreamIngestor.h>
#include <TubeCAD/SubDCore/InstantMeshesAdapter.h>
#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/ScanSmartRoiOps.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCage.h>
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

double fenderZ(double x, double y)
{
    return 24.0 * std::cos(0.45 * kPi * x / 300.0) * std::cos(0.45 * kPi * y / 175.0);
}

std::shared_ptr<const ImmutableRawMesh> makeCurvedFenderScan(double sx, double sy, int nx, int ny)
{
    std::vector<float> verts, normals;
    verts.reserve(static_cast<size_t>(nx * ny) * 18ULL);
    normals.reserve(static_cast<size_t>(nx * ny) * 6ULL);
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
    for (int j = 0; j < ny; ++j) {
        const double y0 = (static_cast<double>(j) / ny - 0.5) * sy;
        const double y1 = (static_cast<double>(j + 1) / ny - 0.5) * sy;
        for (int i = 0; i < nx; ++i) {
            const double x0 = (static_cast<double>(i) / nx - 0.5) * sx;
            const double x1 = (static_cast<double>(i + 1) / nx - 0.5) * sx;
            const Eigen::Vector3d p00(x0, y0, fenderZ(x0, y0));
            const Eigen::Vector3d p10(x1, y0, fenderZ(x1, y0));
            const Eigen::Vector3d p11(x1, y1, fenderZ(x1, y1));
            const Eigen::Vector3d p01(x0, y1, fenderZ(x0, y1));
            pushTri(p00, p10, p11);
            pushTri(p00, p11, p01);
        }
    }
    return ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
}

double measureApexZ(const SubDCage& cage)
{
    OpenSubdivEvaluator eval;
    std::string err;
    assert(eval.initialize(cage, {}, &err));
    double maxZ = -1e9;
    static constexpr double kGrid[5] = {0.0, 0.25, 0.5, 0.75, 1.0};
    for (int f = 0; f < eval.numBaseFaces(); ++f) {
        for (double u : kGrid) {
            for (double v : kGrid) {
                LimitSample ls;
                if (eval.evaluateBfrFace(f, u, v, ls, false)) {
                    if (std::hypot(ls.pos.x(), ls.pos.y()) < 60.0) {
                        maxZ = std::max(maxZ, ls.pos.z());
                    }
                }
            }
        }
    }
    return maxZ;
}

double measurePinRegionRmsMm(const SubDCage& cage, const ScanBvh& bvh)
{
    OpenSubdivEvaluator eval;
    std::string err;
    assert(eval.initialize(cage, {}, &err));
    double sumSq = 0.0;
    int cnt = 0;
    for (int f = 0; f < eval.numBaseFaces(); ++f) {
        const auto& fv = cage.faces()[static_cast<size_t>(f)];
        bool allPinned = true;
        for (int vi : fv) if (!cage.isVertexPinned(vi)) allPinned = false;
        if (!allPinned) continue;
        for (double u : {0.25, 0.5, 0.75}) {
            for (double v : {0.25, 0.5, 0.75}) {
                LimitSample ls;
                if (!eval.evaluateBfrFace(f, u, v, ls, false)) continue;
                ClosestPointHit hit;
                if (bvh.closestPoint(ls.pos, hit, 20.0)) {
                    sumSq += hit.distance * hit.distance;
                    cnt++;
                }
            }
        }
    }
    assert(cnt > 0);
    return std::sqrt(sumSq / static_cast<double>(cnt));
}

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

void testGbSf08WidebodyHybridPinFreePull()
{
    std::cout << "[SF-S2-SW1] GB-SF-08 Widebody Hybrid Pin (RMS <= 0.15 mm) vs Free-Pull (+60 mm |dApex| <= 1.0 mm)..." << std::endl;
    const double sx = 600.0, sy = 350.0;
    auto scanMesh = makeCurvedFenderScan(sx, sy, 80, 48);
    auto scanBvh = ScanBvh::build(scanMesh);
    assert(scanBvh && !scanBvh->empty());

    // Build 16x10 quad cage over fender:
    //   - Outer border strip (|x| >= 225 or |y| >= 120): Pin (pinnedVertices) with small +1.5 mm initial gap to fit!
    //   - Center wheel-arch dome (|x| <= 130 && |y| <= 75): pulled +60.0 mm outward & tagged Free-Pull!
    SubDCage cage = SubDCage::makePlaneGrid(sx, sy, 16, 10);
    for (int vi = 0; vi < static_cast<int>(cage.vertexCount()); ++vi) {
        auto& p = cage.vertices()[static_cast<size_t>(vi)];
        const double zScan = fenderZ(p.x(), p.y());
        const bool isPinRim = (std::abs(p.x()) >= 220.0 || std::abs(p.y()) >= 115.0);
        const bool isFreeDome = (std::abs(p.x()) <= 135.0 && std::abs(p.y()) <= 75.0);

        if (isPinRim) {
            p.z() = zScan + 1.5; // Offset +1.5 mm -> ShrinkWrap must pull Pin rim to <= 0.15 mm!
            cage.setVertexPinned(vi, true);
        } else if (isFreeDome) {
            const double rx = p.x() / 160.0;
            const double ry = p.y() / 95.0;
            const double bump = 60.0 * std::cos(0.5 * kPi * rx) * std::cos(0.5 * kPi * ry);
            p.z() = zScan + bump;
            cage.setVertexFreePull(vi, true);
        } else {
            // Smooth transition ring between Pin and Free-Pull
            const double rx = std::clamp(std::abs(p.x()) / 220.0, 0.0, 1.0);
            const double ry = std::clamp(std::abs(p.y()) / 115.0, 0.0, 1.0);
            const double blend = std::max(0.0, 1.0 - std::max(rx, ry));
            p.z() = zScan + 35.0 * blend;
        }
    }

    const double initialApexZ = measureApexZ(cage);
    assert(initialApexZ > 70.0); // ~24 + 60 = 84 mm

    ShrinkWrapOptions opts;
    opts.maxIterations = 5;
    opts.bakeLevel1Offset = true;
    opts.level1Iterations = 3;
    opts.samplesPerFaceAxis = 3;
    opts.maxSearchDistMm = 85.0; // Large enough so counter-test pulls the +60 mm dome down!
    opts.respectPinFreePull = true;
    opts.smoothFitRatio = 0.5;

    const ShrinkWrapResult resHybrid = ShrinkWrapSolver::solve(cage, scanBvh, opts);
    assert(resHybrid.ok);

    const double pinRmsMm = measurePinRegionRmsMm(resHybrid.fittedCage, *scanBvh);
    const double finalApexZ = measureApexZ(resHybrid.fittedCage);
    const double apexDeltaMm = std::abs(finalApexZ - initialApexZ);
    const auto selfChk = SubDTopologyOps::checkSelfIntersection(resHybrid.fittedCage);

    // Counter-test: disable respectPinFreePull -> apex MUST drop > 10.0 mm!
    ShrinkWrapOptions optsNoMask = opts;
    optsNoMask.respectPinFreePull = false;
    optsNoMask.bakeLevel1Offset = false; // L0 alone already sucks apex down >> 10 mm!
    optsNoMask.maxIterations = 5;
    const ShrinkWrapResult resNoMask = ShrinkWrapSolver::solve(cage, scanBvh, optsNoMask);
    assert(resNoMask.ok);
    const double collapsedApexZ = measureApexZ(resNoMask.fittedCage);
    const double collapsedDropMm = std::abs(initialApexZ - collapsedApexZ);

    std::cout << "  GB-SF-08 Hybrid: pinRMS=" << pinRmsMm << " mm"
              << " initApexZ=" << initialApexZ << " finalApexZ=" << finalApexZ
              << " |dApex|=" << apexDeltaMm << " mm"
              << " devMap(RMS=" << resHybrid.deviationMap.rmsMm
              << ", P95=" << resHybrid.deviationMap.p95Mm
              << ", P99=" << resHybrid.deviationMap.p99Mm
              << ", Max=" << resHybrid.deviationMap.maxMm << ")"
              << " | CounterTest(maskOFF) drop=" << collapsedDropMm << " mm" << std::endl;

    assert(pinRmsMm <= 0.150);
    assert(apexDeltaMm <= 1.00);
    assert(selfChk.ok);
    assert(resHybrid.deviationMap.validSampleCount > 0);
    assert(resHybrid.deviationMap.p95Mm <= resHybrid.deviationMap.p99Mm + 1e-9);
    assert(resHybrid.deviationMap.p99Mm <= resHybrid.deviationMap.maxMm + 1e-9);
    assert(collapsedDropMm > 10.0);

    // 2. Symmetry G1 ShrinkWrap test: asymmetric scan perturbation around X=0 must preserve centerline |x| <= 1e-6 & G1 <= 0.10 deg!
    {
        SubDCage symInit = SubDCage::makePlaneGrid(200.0, 160.0, 8, 6);
        for (auto& v : symInit.vertices()) {
            v.z() = fenderZ(v.x(), v.y()) + 2.5;
        }
        // Asymmetric target scan (slightly shifted +0.4 mm in X so unconstrained solve pulls centerline off X=0!)
        auto asymScan = makeCurvedFenderScan(220.0, 180.0, 32, 24);
        std::vector<float> asymV(asymScan->vertexData(), asymScan->vertexData() + asymScan->triangleCount() * 9ULL);
        std::vector<float> asymN(asymScan->faceNormalData(), asymScan->faceNormalData() + asymScan->triangleCount() * 3ULL);
        for (size_t i = 0; i < asymV.size(); i += 3) asymV[i] += 0.45f; // +X asymmetry bias
        auto asymRaw = ImmutableRawMesh::fromTriangleSoup(std::move(asymV), std::move(asymN));
        auto asymBvh = ScanBvh::build(asymRaw);

        ShrinkWrapOptions symSw;
        symSw.maxIterations = 5;
        symSw.smoothFitRatio = 0.5;
        symSw.useSymmetryPlane = true;
        symSw.symmetryPlane.origin = Eigen::Vector3d::Zero();
        symSw.symmetryPlane.normal = Eigen::Vector3d::UnitX();
        symSw.symmetryPlane.mode = SymmetryMode::InternalSymmetry;
        symSw.symmetryPlane.weldToleranceMm = 0.50;
        symSw.symmetryPlane.lockG1Tangent = true;

        const ShrinkWrapResult swSym = ShrinkWrapSolver::solve(symInit, asymBvh, symSw);
        assert(swSym.ok && swSym.deviationMap.rmsMm <= 0.25);
        // Verify every original centerline vertex stayed locked at |x| <= 1e-6 mm & G1 <= 0.10 deg!
        for (size_t i = 0; i < symInit.vertexCount(); ++i) {
            if (std::abs(symInit.vertices()[i].x()) <= 1e-6) {
                assert(std::abs(swSym.fittedCage.vertices()[i].x()) <= 1e-6);
            }
        }
        const double symG1 = SubDSymmetryOps::enforceCenterlineG1(
            const_cast<SubDCage&>(swSym.fittedCage), symSw.symmetryPlane);
        assert(symG1 <= 0.10);

        // Smooth (0.0) vs Fit (1.0) slider behavior check: Fit=1.0 must achieve tighter or equal RMS than Smooth=0.0
        ShrinkWrapOptions swSmooth = symSw; swSmooth.useSymmetryPlane = false; swSmooth.smoothFitRatio = 0.0;
        ShrinkWrapOptions swTight = symSw;  swTight.useSymmetryPlane = false;  swTight.smoothFitRatio = 1.0;
        const ShrinkWrapResult rSm = ShrinkWrapSolver::solve(symInit, asymBvh, swSmooth);
        const ShrinkWrapResult rTg = ShrinkWrapSolver::solve(symInit, asymBvh, swTight);
        assert(rSm.ok && rTg.ok && rTg.deviationMap.rmsMm <= rSm.deviationMap.rmsMm + 1e-3);
    }
    std::cout << "  PASS" << std::endl;
}

void testGbSf01Pg1ShrinkWrapL1()
{
    std::cout << "[SF-S2-SW2] GB-SF-01 ShrinkWrap L1 + SignedDeviationMap on real PG1_aligned.stl ROI A..." << std::endl;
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
    qOpts.targetFaces = 500;
    qOpts.creaseAngleDeg = 35.0;
    qOpts.pureQuad = true;
    qOpts.deterministic = true;
    const QuadRemeshResult qr = adapter.remesh(roi.mesh, qOpts);
    assert(qr.ok && qr.quadRatio >= 0.9999);

    auto roiRaw = roi.mesh.toImmutableRawMesh();
    auto roiBvh = ScanBvh::build(roiRaw);
    assert(roiBvh && !roiBvh->empty());

    ShrinkWrapOptions swOpts;
    swOpts.maxIterations = 5;
    swOpts.bakeLevel1Offset = true;
    swOpts.level1Iterations = 5;
    swOpts.samplesPerFaceAxis = 3;
    swOpts.holeRimExcludeRadiusMm = 1.5;
    swOpts.smoothFitRatio = 0.5;
    swOpts.interiorHoleRimPoints = roi.mesh.interiorHoleRimPoints;

    const ShrinkWrapResult sw = ShrinkWrapSolver::solve(qr.cage, roiBvh, swOpts);
    std::cout << "  PG1 ShrinkWrap L1: RMS=" << sw.deviationMap.rmsMm
              << " mm, P95=" << sw.deviationMap.p95Mm
              << " mm, P99=" << sw.deviationMap.p99Mm
              << " mm, Max=" << sw.deviationMap.maxMm
              << " mm, totalMs=" << sw.totalTimeMs << " ms" << std::endl;
    assert(sw.ok);
    assert(sw.deviationMap.rmsMm <= 0.150);
    assert(sw.deviationMap.p95Mm <= 0.150);
    std::cout << "  PASS" << std::endl;
}

} // namespace

int main()
{
    testGbSf08WidebodyHybridPinFreePull();
    testGbSf01Pg1ShrinkWrapL1();
    std::cout << "\nALL ShrinkWrapHybridZoneTest CHECKS PASSED!" << std::endl;
    return 0;
}
