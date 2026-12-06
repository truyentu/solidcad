// tests/Unit/test_surface_poc_p2_thicken_shrinkwrap.cpp
// Headless TDD test suite for Slice P2: SubDCageThickener + ShrinkWrapSolver.
// Layer 1-2 ONLY (ZERO Qt, ZERO VTK).

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SurfaceBRep/OcctPatchBridge.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include <Eigen/Geometry>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace TubeCAD::Scan;
using namespace TubeCAD::SubDCore;
using namespace TubeCAD::SurfaceBRep;

namespace {

constexpr double kPi = 3.14159265358979323846;

double analyticSurfaceZ(double x, double y)
{
    return 18.0 * std::cos(kPi * x / 160.0) * std::cos(kPi * y / 130.0)
         + 3.5 * std::sin(kPi * x / 90.0) * std::cos(kPi * y / 110.0);
}

std::shared_ptr<const ImmutableRawMesh> makeSyntheticOpenScanWithHole(
    double sx, double sy, int nx, int ny,
    double holeCx, double holeCy, double holeRadius)
{
    std::vector<float> verts;
    std::vector<float> normals;
    verts.reserve(static_cast<size_t>(nx * ny) * 18ULL);
    normals.reserve(static_cast<size_t>(nx * ny) * 6ULL);

    auto pushTri = [&](const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c) {
        const Eigen::Vector3d mid = (a + b + c) / 3.0;
        if (holeRadius > 0.0 && std::hypot(mid.x() - holeCx, mid.y() - holeCy) < holeRadius) {
            return;
        }
        Eigen::Vector3d n = (b - a).cross(c - a);
        const double len = n.norm();
        if (len <= 1e-12) return;
        n /= len;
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
            const Eigen::Vector3d p00(x0, y0, analyticSurfaceZ(x0, y0));
            const Eigen::Vector3d p10(x1, y0, analyticSurfaceZ(x1, y0));
            const Eigen::Vector3d p11(x1, y1, analyticSurfaceZ(x1, y1));
            const Eigen::Vector3d p01(x0, y1, analyticSurfaceZ(x0, y1));
            pushTri(p00, p10, p11);
            pushTri(p00, p11, p01);
        }
    }
    return ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
}

void testDegenerateInputs()
{
    std::cout << "[P2-1] Degenerate Thicken & ShrinkWrap rejection..." << std::endl;
    // Closed box cannot be thickened as an open shell
    SubDCage closedBox = SubDCage::makeBox(40.0, 40.0, 20.0, 2, 2, 2);
    ThickenResult trClosed = SubDCageThickener::thicken(closedBox, {});
    assert(!trClosed.ok && !trClosed.errorMessage.empty());

    // Non-positive thickness
    SubDCage openPatch = SubDCage::makeCurvedOpenPatch(80.0, 60.0, 4, 4, 10.0);
    ThickenOptions badOpt;
    badOpt.thicknessMm = -1.0;
    assert(!SubDCageThickener::thicken(openPatch, badOpt).ok);

    // Null BVH / empty cage for ShrinkWrap
    ShrinkWrapResult srNull = ShrinkWrapSolver::solve(openPatch, nullptr, {});
    assert(!srNull.ok && !srNull.errorMessage.empty());
    SubDCage empty;
    assert(!ShrinkWrapSolver::solve(empty, nullptr, {}).ok);
    std::cout << "  PASS" << std::endl;
}

void testThickenOpenCurvedShellToWatertightSolid()
{
    std::cout << "[P2-2] SubDCageThickener (2.5 mm inward, flat rim valence=4, crease 100%, OCCT Solid)..." << std::endl;
    SubDCage open = SubDCage::makeCurvedOpenPatch(100.0, 80.0, 5, 4, 14.0);
    ThickenOptions tOpts;
    tOpts.thicknessMm = 2.5;
    tOpts.inward = true;
    tOpts.flatRim = true;
    tOpts.rimCreaseSharpness = SubDCage::kHardCreaseSharpness;

    const ThickenResult tr = SubDCageThickener::thicken(open, tOpts);
    assert(tr.ok);
    assert(tr.stats.isClosedManifold);
    assert(tr.stats.openEdgeCount == 0);
    assert(tr.stats.nonManifoldEdgeCount == 0);
    assert(tr.stats.hardCreaseEdgeCount >= 36); // 18 outer + 18 inner rim edges
    assert(std::abs(tr.meanMeasuredThicknessMm - 2.5) <= 0.15);

    // Verify all non-corner rim vertices have exact valence = 4
    const auto valences = tr.closedCage.computeVertexValences();
    const int nBase = static_cast<int>(open.vertexCount());
    const auto baseBdy = open.computeBoundaryVertexMask();
    const auto baseVal = open.computeVertexValences();
    int rimRegularCount = 0;
    for (int i = 0; i < nBase; ++i) {
        if (baseBdy[static_cast<size_t>(i)] && baseVal[static_cast<size_t>(i)] == 3) {
            assert(valences[static_cast<size_t>(i)] == 4);
            assert(valences[static_cast<size_t>(i + nBase)] == 4);
            rimRegularCount++;
        }
    }
    assert(rimRegularCount > 0);

    // Convert to watertight OCCT Solid
    OcctPatchBridge bridge;
    BRepConversionOptions bOpts;
    bOpts.packingMode = FacePackingMode::Normal;
    bOpts.maxIsolationLevel = 2;
    bOpts.enableBfrG1Refinement = true;
    const BRepConversionResult br = bridge.convert(tr.closedCage, bOpts);
    assert(br.ok && br.isSolid && br.isBRepValid);
    assert(br.freeEdgeCount == 0);
    assert(br.volumeMm3 > 15000.0 && br.volumeMm3 < 30000.0);

    std::cout << "  Thickened shell: V=" << tr.stats.vertexCount << " F=" << tr.stats.faceCount
              << " meanT=" << tr.meanMeasuredThicknessMm << " mm (min=" << tr.minMeasuredThicknessMm
              << ", max=" << tr.maxMeasuredThicknessMm << ")"
              << " OCCT faces=" << br.faceCount << " (raw=" << br.rawPatchCount << ")"
              << " vol=" << br.volumeMm3 << " mm3" << std::endl;

    // Regression: sharp 90-deg L-bend must NOT be falsely clamped to 0.63mm by own incident triangles in BVH guard!
    SubDCage lBend = SubDCage::makePlaneGrid(80.0, 60.0, 4, 3);
    for (auto& p : lBend.vertices()) {
        if (p.x() > 0.0) {
            const double d = p.x();
            p.x() = 0.0;
            p.z() = d;
        }
    }
    const ThickenResult trL = SubDCageThickener::thicken(lBend, tOpts);
    assert(trL.ok && trL.stats.isClosedManifold);
    assert(trL.minMeasuredThicknessMm >= 2.0);
    const BRepConversionResult brL = bridge.convert(trL.closedCage, bOpts);
    assert(brL.ok && brL.isSolid && brL.isBRepValid && brL.freeEdgeCount == 0);

    // Also verify outward (inward=false) and rounded 2-ring rim (flatRim=false)
    ThickenOptions tOut = tOpts;
    tOut.inward = false;
    tOut.flatRim = false;
    tOut.rimCreaseSharpness = 0.0;
    const ThickenResult trOut = SubDCageThickener::thicken(open, tOut);
    assert(trOut.ok && trOut.stats.isClosedManifold);
    assert(trOut.stats.faceCount == open.faceCount() * 2ULL + 18ULL * 2ULL); // 2 rim rings!
    const BRepConversionResult brOut = bridge.convert(trOut.closedCage, bOpts);
    assert(brOut.ok && brOut.isSolid && brOut.isBRepValid && brOut.freeEdgeCount == 0);
    std::cout << "  Sharp 90deg L-bend minT=" << trL.minMeasuredThicknessMm
              << " mm (clamped=" << trL.clampedVertexCount << ") | Outward rounded-rim faces="
              << brOut.faceCount << " vol=" << brOut.volumeMm3 << " mm3" << std::endl;
    std::cout << "  PASS" << std::endl;
}

void testShrinkWrapOpenShellWithHoleAndThicken()
{
    std::cout << "[P2-3] ShrinkWrapSolver on curved open scan WITH synthetic circular hole (CG vs SparseLU)..." << std::endl;
    const double sx = 120.0, sy = 90.0;
    const double holeCx = 6.0, holeCy = -4.0, holeR = 13.0;
    auto scanMesh = makeSyntheticOpenScanWithHole(sx, sy, 64, 48, holeCx, holeCy, holeR);
    auto scanBvh = ScanBvh::build(scanMesh);
    assert(scanBvh && !scanBvh->empty());

    const auto holeRimPts = ShrinkWrapSolver::detectInteriorHoleRimPoints(*scanMesh, 1e-3);
    std::cout << "  Scan tris=" << scanMesh->triangleCount()
              << " detected interior hole-rim vertices=" << holeRimPts.size() << std::endl;
    assert(!holeRimPts.empty());

    // Initial coarse 7x5 SubDCage placed on the analytic surface (so Catmull-Clark limit shrinks inward!)
    // plus small vertical offset perturbation (+1.2 mm)
    SubDCage initCage = SubDCage::makePlaneGrid(sx, sy, 7, 5);
    for (auto& v : initCage.vertices()) {
        v.z() = analyticSurfaceZ(v.x(), v.y()) + 1.2;
    }

    ShrinkWrapOptions optsCg;
    optsCg.maxIterations = 5;
    optsCg.samplesPerFaceAxis = 3;
    optsCg.maxNormalAngleDeg = 60.0;
    optsCg.holeRimExcludeRadiusMm = 2.0;
    optsCg.solverKind = SparseSolverKind::ConjugateGradient;
    optsCg.interiorHoleRimPoints = holeRimPts;

    const ShrinkWrapResult resCg = ShrinkWrapSolver::solve(initCage, scanBvh, optsCg);
    assert(resCg.ok);

    ShrinkWrapOptions optsLu = optsCg;
    optsLu.solverKind = SparseSolverKind::SparseLU;
    const ShrinkWrapResult resLu = ShrinkWrapSolver::solve(initCage, scanBvh, optsLu);
    assert(resLu.ok);

    std::cout << "  [ConjugateGradient] initRMS=" << resCg.initialRmsErrorMm
              << " -> finalRMS=" << resCg.finalRmsErrorMm
              << " mm, maxErr=" << resCg.finalMaxErrorMm
              << " mm, bdyShrink=" << (resCg.boundaryShrinkRatio * 100.0) << "%"
              << ", solveMs=" << resCg.totalSolveTimeMs << " ms (total=" << resCg.totalTimeMs << " ms)" << std::endl;
    for (const auto& h : resCg.history) {
        std::cout << "    iter=" << h.iteration << " valid=" << h.validSamples
                  << " rejAng=" << h.rejectedAngleSamples << " rejHole=" << h.rejectedHoleRimSamples
                  << " rejDist=" << h.rejectedDistSamples
                  << " rms=" << h.rmsErrorMm << " max=" << h.maxErrorMm << std::endl;
    }
    // Print worst 5 fitted limit samples vs scanBvh
    {
        OpenSubdivEvaluator dbgEval;
        std::string derr;
        dbgEval.initialize(resCg.fittedCage, {}, &derr);
        struct Worst { double d; Eigen::Vector3d p; double trueZ; int f; double u, v; };
        std::vector<Worst> ws;
        for (int f = 0; f < dbgEval.numBaseFaces(); ++f) {
            for (double u : {0.01, 0.5, 0.99}) {
                for (double v : {0.01, 0.5, 0.99}) {
                    LimitSample ls;
                    if (!dbgEval.evaluateBfrFace(f, u, v, ls, false)) continue;
                    ClosestPointHit hit;
                    if (scanBvh->closestPoint(ls.pos, hit, 15.0)) {
                        if (std::hypot(ls.pos.x() - holeCx, ls.pos.y() - holeCy) < holeR + 2.5) continue;
                        ws.push_back({hit.distance, ls.pos, analyticSurfaceZ(ls.pos.x(), ls.pos.y()), f, u, v});
                    }
                }
            }
        }
        std::sort(ws.begin(), ws.end(), [](const Worst& a, const Worst& b) { return a.d > b.d; });
        for (size_t i = 0; i < std::min<size_t>(6, ws.size()); ++i) {
            std::cout << "    worst[" << i << "] d=" << ws[i].d << " pos=(" << ws[i].p.x() << "," << ws[i].p.y()
                      << "," << ws[i].p.z() << ") trueZ=" << ws[i].trueZ << " f=" << ws[i].f
                      << " uv=(" << ws[i].u << "," << ws[i].v << ")" << std::endl;
        }
    }
    std::cout << "  [SparseLU]          initRMS=" << resLu.initialRmsErrorMm
              << " -> finalRMS=" << resLu.finalRmsErrorMm
              << " mm, maxErr=" << resLu.finalMaxErrorMm
              << " mm, bdyShrink=" << (resLu.boundaryShrinkRatio * 100.0) << "%"
              << ", solveMs=" << resLu.totalSolveTimeMs << " ms (total=" << resLu.totalTimeMs << " ms)" << std::endl;

    // Gate P2: RMS < 0.05 mm, boundary shrinkage <= 2%
    assert(resCg.finalRmsErrorMm < 0.05);
    assert(resLu.finalRmsErrorMm < 0.05);
    assert(std::abs(resCg.boundaryShrinkRatio) <= 0.02);
    assert(std::abs(resLu.boundaryShrinkRatio) <= 0.02);

    // Check smooth bridging right across the punched hole center (zero wrinkling / hole-rim collapse)
    OpenSubdivEvaluator eval;
    std::string err;
    assert(eval.initialize(resCg.fittedCage, {}, &err));
    double maxHoleBridgeErr = 0.0;
    int holeSamples = 0;
    for (int f = 0; f < eval.numBaseFaces(); ++f) {
        LimitSample ls;
        if (!eval.evaluateBfrFace(f, 0.5, 0.5, ls, false)) continue;
        if (std::hypot(ls.pos.x() - holeCx, ls.pos.y() - holeCy) < holeR) {
            const double trueZ = analyticSurfaceZ(ls.pos.x(), ls.pos.y());
            maxHoleBridgeErr = std::max(maxHoleBridgeErr, std::abs(ls.pos.z() - trueZ));
            holeSamples++;
        }
    }
    std::cout << "  Hole bridge check: samples=" << holeSamples
              << " maxErrVsTrueAnalytic=" << maxHoleBridgeErr << " mm" << std::endl;
    assert(holeSamples > 0);
    assert(maxHoleBridgeErr < 0.35);

    // Thicken the fitted open shell by 2.5 mm -> watertight OCCT Solid
    ThickenOptions tOpts;
    tOpts.thicknessMm = 2.5;
    tOpts.inward = true;
    const ThickenResult tr = SubDCageThickener::thicken(resCg.fittedCage, tOpts);
    assert(tr.ok && tr.stats.isClosedManifold);
    assert(std::abs(tr.meanMeasuredThicknessMm - 2.5) <= 0.15);

    OcctPatchBridge bridge;
    BRepConversionOptions bOpts;
    bOpts.packingMode = FacePackingMode::Normal;
    bOpts.maxIsolationLevel = 2;
    bOpts.enableBfrG1Refinement = true;
    const BRepConversionResult br = bridge.convert(tr.closedCage, bOpts);
    assert(br.ok && br.isSolid && br.isBRepValid && br.freeEdgeCount == 0 && br.volumeMm3 > 20000.0);
    std::cout << "  Fitted+Thickened OCCT Solid PASS: faces=" << br.faceCount
              << " (raw=" << br.rawPatchCount << "), freeEdges=" << br.freeEdgeCount
              << ", vol=" << br.volumeMm3 << " mm3" << std::endl;
    std::cout << "  PASS" << std::endl;
}

} // namespace

int main()
{
    testDegenerateInputs();
    testThickenOpenCurvedShellToWatertightSolid();
    testShrinkWrapOpenShellWithHoleAndThicken();
    std::cout << "ALL SurfacePocP2Test CHECKS PASSED!" << std::endl;
    return 0;
}
