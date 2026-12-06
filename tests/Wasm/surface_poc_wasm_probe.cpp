// tests/Wasm/surface_poc_wasm_probe.cpp
// Isolated Emscripten 3.1.56 WASM compile, full P1-P3 execution & bundle-delta probe for TubeCAD Surface POC.
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SurfaceBRep/OcctPatchBridge.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#ifdef TUBECAD_SURFACE_POC_HAS_P2
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#endif

#ifdef TUBECAD_SURFACE_POC_HAS_P3
#include <TubeCAD/SubDCore/InstantMeshesAdapter.h>
#include <TubeCAD/SubDCore/ScanRoiMeshCleaner.h>
#endif

#include <emscripten/emscripten.h>
#include <cmath>
#include <cstdio>
#include <vector>

extern "C" {

EMSCRIPTEN_KEEPALIVE
int tc_surface_poc_smoke()
{
    using namespace TubeCAD::Scan;
    using namespace TubeCAD::SubDCore;
    using namespace TubeCAD::SurfaceBRep;

    // 1. Slice P1: OpenSubdiv v3.8.0 + Direct C2 Boehm Face Packing + OcctEvG1Refiner
    SubDCage cage = SubDCage::makeCurvedBoxWithEVs(80.0, 60.0, 40.0, 12.0, true);
    OcctPatchBridge bridge;
    BRepConversionOptions opts;
    opts.packingMode = FacePackingMode::Normal;
    opts.maxIsolationLevel = 2;
    opts.enableBfrG1Refinement = true;
    const BRepConversionResult res = bridge.convert(cage, opts);
    if (!res.ok || !res.isSolid || !res.isBRepValid || res.freeEdgeCount != 0) {
        std::printf("WASM P1 FAIL: %s\n", res.errorMessage.c_str());
        return 1;
    }
    std::printf("WASM P1 PASS: faces=%d (raw=%d) vol=%.2f mm3\n",
                res.faceCount, res.rawPatchCount, res.volumeMm3);

    // Build synthetic curved triangle soup (used by P2 ShrinkWrap & P3 Cleaner/InstantMeshes)
    std::vector<float> soup;
    const int gx = 12, gy = 12;
    soup.reserve(static_cast<size_t>(gx * gy) * 18ULL);
    auto pt = [&](int i, int j) -> Eigen::Vector3d {
        const double x = (static_cast<double>(i) / gx - 0.5) * 80.0;
        const double y = (static_cast<double>(j) / gy - 0.5) * 60.0;
        const double z = 8.0 * std::cos(x * 0.03) * std::cos(y * 0.03);
        return {x, y, z};
    };
    auto pushTri = [&](const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c) {
        for (const auto& p : {a, b, c}) {
            soup.push_back(static_cast<float>(p.x()));
            soup.push_back(static_cast<float>(p.y()));
            soup.push_back(static_cast<float>(p.z()));
        }
    };
    for (int j = 0; j < gy; ++j) {
        for (int i = 0; i < gx; ++i) {
            const auto p00 = pt(i, j), p10 = pt(i + 1, j), p11 = pt(i + 1, j + 1), p01 = pt(i, j + 1);
            pushTri(p00, p10, p11);
            pushTri(p00, p11, p01);
        }
    }

#ifdef TUBECAD_SURFACE_POC_HAS_P3
    // 2. Slice P3a: ScanRoiMeshCleaner (weld + DSU + boundary analysis in WASM)
    RoiCleanOptions cOpts;
    cOpts.weldTolMm = 1e-4;
    cOpts.smoothBoundaryIterations = 1;
    const RoiCleanResult cleaned = ScanRoiMeshCleaner::cleanTriangleSoup(soup, cOpts);
    if (!cleaned.ok || cleaned.nonManifoldEdgesAfter != 0 || cleaned.pinchVerticesAfter != 0) {
        std::printf("WASM P3 Cleaner FAIL: %s\n", cleaned.errorMessage.c_str());
        return 30;
    }
    std::printf("WASM P3 Cleaner PASS: tris=%zu timeMs=%.1f\n",
                cleaned.mesh.triangles.size(), cleaned.cleanTimeMs);

    // 3. Slice P3b: Single-threaded InstantMeshesAdapter (0 std::thread, with ScanBvh smoothIterations=1)
    InstantMeshesAdapter remesher;
    QuadRemeshOptions qOpts;
    qOpts.targetFaces = 64;
    qOpts.pureQuad = true;
    qOpts.alignToBoundaries = true;
    qOpts.deterministic = true;
    qOpts.smoothIterations = 1;
    const QuadRemeshResult qr = remesher.remesh(cleaned.mesh, qOpts);
    if (!qr.ok || qr.quadRatio < 0.95) {
        std::printf("WASM P3 InstantMeshes FAIL: %s\n", qr.errorMessage.c_str());
        return 31;
    }
    std::printf("WASM P3 InstantMeshes PASS: F=%zu quadRatio=%.3f timeMs=%.1f\n",
                qr.cage.faceCount(), qr.quadRatio, qr.remeshTimeMs);
#endif

#ifdef TUBECAD_SURFACE_POC_HAS_P2
    // 4. Slice P2a: ShrinkWrapSolver (BOTH Eigen::ConjugateGradient AND Eigen::SparseLU in WASM!)
#ifdef TUBECAD_SURFACE_POC_HAS_P3
    auto rawScan = cleaned.mesh.toImmutableRawMesh();
#else
    auto rawScan = ImmutableRawMesh::fromTriangleSoup(soup, {});
#endif
    ScanBvhBuildOptions bvhOpts;
    bvhOpts.forceSingleThread = true;
    auto scanBvh = ScanBvh::build(rawScan, bvhOpts);
    SubDCage initPatch = SubDCage::makePlaneGrid(80.0, 60.0, 4, 4);
    for (auto& v : initPatch.vertices()) {
        v.z() = 8.0 * std::cos(v.x() * 0.03) * std::cos(v.y() * 0.03) + 1.0;
    }
    ShrinkWrapOptions swCg;
    swCg.maxIterations = 4;
    swCg.samplesPerFaceAxis = 3;
    swCg.solverKind = SparseSolverKind::ConjugateGradient;
    const ShrinkWrapResult srCg = ShrinkWrapSolver::solve(initPatch, scanBvh, swCg);
    if (!srCg.ok || srCg.finalRmsErrorMm > 0.15) {
        std::printf("WASM P2 ShrinkWrap CG FAIL: rms=%.4f err=%s\n",
                    srCg.finalRmsErrorMm, srCg.errorMessage.c_str());
        return 21;
    }
    ShrinkWrapOptions swLu = swCg;
    swLu.solverKind = SparseSolverKind::SparseLU;
    const ShrinkWrapResult srLu = ShrinkWrapSolver::solve(initPatch, scanBvh, swLu);
    if (!srLu.ok || srLu.finalRmsErrorMm > 0.15) {
        std::printf("WASM P2 ShrinkWrap SparseLU FAIL: rms=%.4f err=%s\n",
                    srLu.finalRmsErrorMm, srLu.errorMessage.c_str());
        return 22;
    }
    std::printf("WASM P2 ShrinkWrap PASS: CG rms=%.4f mm (%.1f ms) | SparseLU rms=%.4f mm (%.1f ms)\n",
                srCg.finalRmsErrorMm, srCg.totalTimeMs, srLu.finalRmsErrorMm, srLu.totalTimeMs);

    // 5. Slice P2b: SubDCageThickener -> Watertight OCCT Solid
    ThickenOptions tOpts;
    tOpts.thicknessMm = 2.5;
    const ThickenResult tr = SubDCageThickener::thicken(srCg.fittedCage, tOpts);
    if (!tr.ok || !tr.stats.isClosedManifold) {
        std::printf("WASM P2 Thicken FAIL: %s\n", tr.errorMessage.c_str());
        return 23;
    }
    const BRepConversionResult solidRes = bridge.convert(tr.closedCage, opts);
    if (!solidRes.ok || !solidRes.isSolid || !solidRes.isBRepValid || solidRes.freeEdgeCount != 0) {
        std::printf("WASM P2->P1 Solid FAIL: %s\n", solidRes.errorMessage.c_str());
        return 24;
    }
    std::printf("WASM P2 Thicken->Solid PASS: closed V=%zu F=%zu meanT=%.3f mm | solid faces=%d vol=%.1f mm3\n",
                tr.stats.vertexCount, tr.stats.faceCount, tr.meanMeasuredThicknessMm,
                solidRes.faceCount, solidRes.volumeMm3);
#endif

    return 0;
}

} // extern "C"
