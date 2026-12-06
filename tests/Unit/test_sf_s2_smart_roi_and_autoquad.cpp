// tests/Unit/test_sf_s2_smart_roi_and_autoquad.cpp
// SF-S2 Headless TDD Test Suite: ScanSmartRoiOps + SurfacePg1AutoQuad (GB-SF-01).
// Layer 1 ONLY (ZERO OCCT, ZERO Qt, ZERO VTK).

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/StlStreamIngestor.h>
#include <TubeCAD/SubDCore/InstantMeshesAdapter.h>
#include <TubeCAD/SubDCore/ScanSmartRoiOps.h>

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

// Synthetic 120-deg curved cylinder shell (R=50 mm, far beyond 1.5 mm planarity!) + sharp 55-deg side flange
// + tiny 8-edge pinhole (<= 30) + real bolt hole (~16 edges, pinned via keepHoleLoopIds!) + stray island.
std::shared_ptr<const ImmutableRawMesh> makeCurvedShellWithHolesAndRidge()
{
    std::vector<float> verts, normals;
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

    const int nu = 48, nv = 32;
    const double R = 50.0;
    const double maxAng = 60.0 * kPi / 180.0; // Total 120 deg arc -> sagitta = R*(1-cos 60) = 25 mm >> 1.5 mm!
    const double lenY = 120.0;

    auto evalCyl = [&](int i, int j) -> Eigen::Vector3d {
        const double ang = (static_cast<double>(i) / nu - 0.5) * 2.0 * maxAng;
        const double y = (static_cast<double>(j) / nv - 0.5) * lenY;
        return {R * std::sin(ang), y, R * std::cos(ang)};
    };

    for (int j = 0; j < nv; ++j) {
        for (int i = 0; i < nu; ++i) {
            // Tiny 2x2 pinhole (8 edges) around (i=10..11, j=10..11)
            if (i >= 10 && i < 12 && j >= 10 && j < 12) continue;
            // Real bolt hole (4x4 = 16 edges, <= 30 edges -> MUST be kept open by keepHoleLoopIds!) at (i=30..33, j=16..19)
            if (i >= 30 && i < 34 && j >= 16 && j < 20) continue;
            const auto p00 = evalCyl(i, j);
            const auto p10 = evalCyl(i + 1, j);
            const auto p11 = evalCyl(i + 1, j + 1);
            const auto p01 = evalCyl(i, j + 1);
            pushTri(p00, p10, p11);
            pushTri(p00, p11, p01);
        }
    }

    // Attach a sharp 55-deg ridge flange along the right border (i = nu) so CurvedSurfaceFlood stops cleanly!
    const Eigen::Vector3d edgeDir(std::cos(maxAng + 55.0 * kPi / 180.0), 0.0, -std::sin(maxAng + 55.0 * kPi / 180.0));
    for (int j = 0; j < nv; ++j) {
        const auto a0 = evalCyl(nu, j);
        const auto a1 = evalCyl(nu, j + 1);
        const auto b0 = a0 + 25.0 * edgeDir;
        const auto b1 = a1 + 25.0 * edgeDir;
        pushTri(a0, b0, b1);
        pushTri(a0, b1, a1);
    }

    return ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
}

void runScanSmartRoiTest()
{
    std::cout << "=== ScanSmartRoiTest ===" << std::endl;
    auto raw = makeCurvedShellWithHolesAndRidge();
    const uint64_t origDigest = raw->contentDigest64();
    auto bvh = ScanBvh::build(raw);
    assert(bvh && !bvh->empty());

    // 1. CurvedSurfaceFlood (planarityTol = inf, stepAngle = 18 deg) floods entire 120-deg cylinder & stops at 55-deg ridge!
    SmartRoiOptions floodOpts;
    floodOpts.mode = SmartRoiMode::CurvedSurfaceFlood;
    floodOpts.curvedFlood.seedPoint = {0.0, 0.0, 50.0};
    floodOpts.curvedFlood.maxDihedralDeg = 18.0;
    floodOpts.cleanOpts.fillPinholes = true;
    floodOpts.cleanOpts.maxPinholeBoundaryEdges = 30;

    const SmartRoiResult analyzed = ScanSmartRoiOps::analyzeHoles(*raw, *bvh, floodOpts);
    assert(analyzed.ok);
    assert(analyzed.detectedHoles.size() == 2ULL); // pinhole (8 edges) + bolt hole (16 edges)
    // Verify entire 120-deg cylinder was flooded (~3032 tris), excluding the 64-tri 55-deg flange!
    assert(analyzed.selectedRawTriangleCount >= 2950ULL && analyzed.selectedRawTriangleCount <= 3060ULL);

    // Preserve the larger bolt hole via keepHoleLoopIds while filling the smaller pinhole!
    int boltHoleId = -1;
    double bestPerim = 0.0;
    for (const auto& h : analyzed.detectedHoles) {
        if (h.perimeterMm > bestPerim) { bestPerim = h.perimeterMm; boltHoleId = h.loopId; }
    }
    assert(boltHoleId >= 0);
    floodOpts.keepHoleLoopIds = {boltHoleId};

    const SmartRoiResult floodRes = ScanSmartRoiOps::extractAndClean(*raw, *bvh, floodOpts);
    assert(floodRes.ok);
    assert(floodRes.pinholesFilledCount == 1ULL);
    assert(floodRes.preservedHoleLoopCount == 1ULL);
    assert(floodRes.infoHolesPreserved);
    assert(floodRes.diagnosticCode == "INFO_HOLES_PRESERVED");
    assert(!floodRes.mesh.interiorHoleRimPoints.empty());
    assert(floodRes.cleanStats.nonManifoldEdgesAfter == 0ULL);
    assert(floodRes.cleanStats.pinchVerticesAfter == 0ULL);
    assert(raw->contentDigest64() == origDigest); // Zero-copy immutability!

    // 2. Lasso frustum mode (orthographic XY polygon looking down -Z)
    SmartRoiOptions lassoOpts;
    lassoOpts.mode = SmartRoiMode::Lasso;
    lassoOpts.lasso.origin = {0.0, 0.0, 200.0};
    lassoOpts.lasso.right = Eigen::Vector3d::UnitX();
    lassoOpts.lasso.up = Eigen::Vector3d::UnitY();
    lassoOpts.lasso.forward = -Eigen::Vector3d::UnitZ();
    lassoOpts.lasso.orthographic = true;
    lassoOpts.lasso.polygon2D = {{-35.0, -45.0}, {35.0, -45.0}, {35.0, 45.0}, {-35.0, 45.0}};
    lassoOpts.lasso.antiBleedFrontOnly = true;
    const SmartRoiResult lassoRes = ScanSmartRoiOps::extractAndClean(*raw, *bvh, lassoOpts);
    assert(lassoRes.ok && lassoRes.selectedRawTriangleCount > 500ULL);

    // 2b. Perspective Lasso frustum (orthographic = false) + zero-axis rejection!
    SmartRoiOptions perspOpts = lassoOpts;
    perspOpts.lasso.orthographic = false;
    perspOpts.lasso.origin = {0.0, 0.0, 180.0}; // camera 130 mm above R=50 cylinder apex
    perspOpts.lasso.polygon2D = {{-0.35, -0.35}, {0.35, -0.35}, {0.35, 0.35}, {-0.35, 0.35}}; // tan(FOV/2) coords
    perspOpts.lasso.antiBleedFrontOnly = true;
    const SmartRoiResult perspRes = ScanSmartRoiOps::extractAndClean(*raw, *bvh, perspOpts);
    assert(perspRes.ok && perspRes.selectedRawTriangleCount > 200ULL && perspRes.cleanStats.nonManifoldEdgesAfter == 0ULL);

    SmartRoiOptions badAxisOpts = perspOpts;
    badAxisOpts.lasso.right = Eigen::Vector3d::Zero();
    const SmartRoiResult badAxisRes = ScanSmartRoiOps::extractAndClean(*raw, *bvh, badAxisOpts);
    assert(!badAxisRes.ok && badAxisRes.diagnosticCode == "ERR_ROI_EMPTY_OR_DEGENERATE");

    // 3. PlaneCut mode (keeps y >= 0)
    SmartRoiOptions planeOpts;
    planeOpts.mode = SmartRoiMode::PlaneCut;
    planeOpts.planeCut.origin = {0.0, 0.0, 0.0};
    planeOpts.planeCut.normal = Eigen::Vector3d::UnitY();
    const SmartRoiResult planeRes = ScanSmartRoiOps::extractAndClean(*raw, *bvh, planeOpts);
    assert(planeRes.ok && planeRes.selectedRawTriangleCount > 1000ULL);

    // 4. Empty ROI MUST be blocked with ERR_ROI_EMPTY_OR_DEGENERATE
    SmartRoiOptions emptyOpts;
    emptyOpts.mode = SmartRoiMode::Box;
    emptyOpts.box.min[0] = 500.0f; emptyOpts.box.max[0] = 600.0f;
    emptyOpts.box.min[1] = 500.0f; emptyOpts.box.max[1] = 600.0f;
    emptyOpts.box.min[2] = 500.0f; emptyOpts.box.max[2] = 600.0f;
    emptyOpts.box.valid = true;
    const SmartRoiResult emptyRes = ScanSmartRoiOps::extractAndClean(*raw, *bvh, emptyOpts);
    assert(!emptyRes.ok);
    assert(emptyRes.diagnosticCode == "ERR_ROI_EMPTY_OR_DEGENERATE");
    assert(raw->contentDigest64() == origDigest);

    std::cout << "  SmartROI: floodTris=" << floodRes.selectedRawTriangleCount
              << " pinholesFilled=" << floodRes.pinholesFilledCount
              << " holesPreserved=" << floodRes.preservedHoleLoopCount
              << " lassoTris=" << lassoRes.selectedRawTriangleCount
              << " planeTris=" << planeRes.selectedRawTriangleCount << std::endl;
    std::cout << "  ScanSmartRoiTest PASS!" << std::endl;
}

void runSurfacePg1AutoQuadTest()
{
    std::cout << "=== SurfacePg1AutoQuadTest (GB-SF-01 on PG1_aligned.stl + R=16 Control) ===" << std::endl;
    const std::string pg1Path = std::string(REPO_ROOT_DIR) + "/PG1_aligned.stl";
    assert(std::filesystem::exists(pg1Path));

    auto raw = loadStlStreaming(pg1Path);
    assert(raw && raw->triangleCount() == 7328641ULL);
    const uint64_t origDigest = raw->contentDigest64();
    auto bvh = ScanBvh::build(raw);
    assert(bvh && !bvh->empty());

    // ROI A (-Z fairing): X in [-320, -40], Y in [200, 500], Z <= -60 via Smart Scan ROI Lasso frustum!
    SmartRoiOptions roiOpts;
    roiOpts.mode = SmartRoiMode::Lasso;
    roiOpts.lasso.origin = {-180.0, 350.0, -500.0};
    roiOpts.lasso.right = Eigen::Vector3d::UnitX();
    roiOpts.lasso.up = Eigen::Vector3d::UnitY();
    roiOpts.lasso.forward = Eigen::Vector3d::UnitZ(); // Looking from -Z toward -Z fairing
    roiOpts.lasso.orthographic = true;
    roiOpts.lasso.polygon2D = {{-140.0, -150.0}, {140.0, -150.0}, {140.0, 150.0}, {-140.0, 150.0}};
    roiOpts.lasso.broadphaseBox.min[0] = -320.0f; roiOpts.lasso.broadphaseBox.max[0] = -40.0f;
    roiOpts.lasso.broadphaseBox.min[1] =  200.0f; roiOpts.lasso.broadphaseBox.max[1] = 500.0f;
    roiOpts.lasso.broadphaseBox.min[2] = -1000.0f; roiOpts.lasso.broadphaseBox.max[2] = -60.0f;
    roiOpts.lasso.broadphaseBox.valid = true;
    roiOpts.lasso.antiBleedFrontOnly = false;
    roiOpts.cleanOpts.weldTolMm = 1e-4;
    roiOpts.cleanOpts.isolateLargestComponent = true;
    roiOpts.cleanOpts.splitPinchVertices = true;
    roiOpts.cleanOpts.fillPinholes = true;
    roiOpts.cleanOpts.maxPinholeBoundaryEdges = 30;
    roiOpts.cleanOpts.smoothBoundaryIterations = 2;
    roiOpts.cleanOpts.sharpCreaseAngleDeg = 35.0;

    const SmartRoiResult roiA = ScanSmartRoiOps::extractAndClean(*raw, *bvh, roiOpts);
    std::cout << "  [ROI A Clean] rawSel=" << roiA.selectedRawTriangleCount
              << " cleanTris=" << roiA.mesh.triangles.size()
              << " cleanMs=" << roiA.cleanStats.cleanTimeMs
              << " totalRoiMs=" << roiA.totalTimeMs
              << " nonManif=" << roiA.cleanStats.nonManifoldEdgesAfter
              << " pinch=" << roiA.cleanStats.pinchVerticesAfter << std::endl;
    assert(roiA.ok);
    assert(roiA.infoScanLodActive); // > 2M triangles triggers INFO_SCAN_LOD_ACTIVE
    assert(roiA.cleanStats.nonManifoldEdgesAfter == 0ULL);
    assert(roiA.cleanStats.pinchVerticesAfter == 0ULL);
    assert(roiA.cleanStats.cleanTimeMs < 1500.0);
    assert(raw->contentDigest64() == origDigest); // ImmutableRawMesh 0 mutation!

    // Auto-Quad Wrap (500q, 35 deg, multi-scale +-1.8 mm filter)
    InstantMeshesAdapter adapter;
    QuadRemeshOptions qOpts;
    qOpts.targetFaces = 500;
    qOpts.creaseAngleDeg = 35.0;
    qOpts.alignToBoundaries = true;
    qOpts.pureQuad = true;
    qOpts.deterministic = true;
    qOpts.minCreaseChainEdges = 3;
    qOpts.pruneShortCreaseSpurs = true;

    const QuadRemeshResult qr = adapter.remesh(roiA.mesh, qOpts);
    std::cout << "  PG1 ROI A: cleanTris=" << roiA.mesh.triangles.size()
              << " cleanMs=" << roiA.cleanStats.cleanTimeMs
              << " holesPreserved=" << roiA.preservedHoleLoopCount
              << " | AutoQuad: F=" << qr.stats.faceCount
              << " quadRatio=" << (qr.quadRatio * 100.0) << "%"
              << " hardCreases=" << qr.stats.hardCreaseEdgeCount
              << " remeshMs=" << qr.remeshTimeMs << " ms" << std::endl;

    assert(qr.ok);
    assert(qr.quadRatio >= 0.9999);
    assert(qr.stats.nonManifoldEdgeCount == 0ULL);
    assert(qr.stats.hardCreaseEdgeCount <= 12ULL);
    assert(qr.remeshTimeMs < 2500.0);

    // Anti-false-positive control: Smooth R=16 mm curved fairing with +-0.2 mm noise spikes -> 0 false creases!
    {
        const int nu = 48, nv = 36;
        const double R = 16.0, halfArc = 1.25, lenY = 120.0;
        std::vector<float> soup;
        auto evalPt = [&](int i, int j) -> Eigen::Vector3d {
            const double th = (static_cast<double>(i) / nu - 0.5) * 2.0 * halfArc;
            const double y = (static_cast<double>(j) / nv - 0.5) * lenY;
            const double spike = (((i * 17 + j * 31) % 23) == 0) ? 0.20 : ((((i * 13 + j * 7) % 29) == 0) ? -0.20 : 0.0);
            const double r = R + spike;
            return {r * std::sin(th), y, r * std::cos(th)};
        };
        auto pushT = [&](const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c) {
            for (const auto& p : {a, b, c}) {
                soup.push_back(static_cast<float>(p.x()));
                soup.push_back(static_cast<float>(p.y()));
                soup.push_back(static_cast<float>(p.z()));
            }
        };
        for (int j = 0; j < nv; ++j) {
            for (int i = 0; i < nu; ++i) {
                const auto p00 = evalPt(i, j), p10 = evalPt(i + 1, j), p11 = evalPt(i + 1, j + 1), p01 = evalPt(i, j + 1);
                pushT(p00, p10, p11); pushT(p00, p11, p01);
            }
        }
        const RoiCleanResult clSmooth = ScanRoiMeshCleaner::cleanTriangleSoup(soup, {});
        assert(clSmooth.ok);
        QuadRemeshOptions qSmooth = qOpts;
        qSmooth.targetFaces = 96;
        qSmooth.useSymmetryGuide = true;
        qSmooth.symOrigin = Eigen::Vector3d::Zero();
        qSmooth.symNormal = Eigen::Vector3d::UnitX();
        const QuadRemeshResult qrSmooth = adapter.remesh(clSmooth.mesh, qSmooth);
        std::cout << "  R=16 Control (+-0.2 mm noise + symGuide): F=" << qrSmooth.stats.faceCount
                  << " hardCreases=" << qrSmooth.stats.hardCreaseEdgeCount << std::endl;
        assert(qrSmooth.ok && qrSmooth.quadRatio >= 0.9999 && qrSmooth.stats.hardCreaseEdgeCount == 0ULL);
    }

    // CurvedSurfaceFlood directly on real 7.33M-tri PG1_aligned.stl (localized searchBox + maxRadiusMm)
    {
        SmartRoiOptions pg1Flood;
        pg1Flood.mode = SmartRoiMode::CurvedSurfaceFlood;
        pg1Flood.curvedFlood.seedPoint = roiA.mesh.vertices[roiA.mesh.vertices.size() / 2ULL];
        pg1Flood.curvedFlood.maxDihedralDeg = 22.0;
        pg1Flood.curvedFlood.maxRadiusMm = 80.0;
        pg1Flood.curvedFlood.searchBox = roiOpts.lasso.broadphaseBox;
        pg1Flood.cleanOpts = roiOpts.cleanOpts;
        const SmartRoiResult pg1FlRes = ScanSmartRoiOps::extractAndClean(*raw, *bvh, pg1Flood);
        std::cout << "  PG1 CurvedSurfaceFlood (R=80mm, 22 deg): rawSel=" << pg1FlRes.selectedRawTriangleCount
                  << " cleanTris=" << pg1FlRes.mesh.triangles.size()
                  << " timeMs=" << pg1FlRes.totalTimeMs << " ms" << std::endl;
        assert(pg1FlRes.ok && pg1FlRes.selectedRawTriangleCount > 5000ULL);
        assert(pg1FlRes.cleanStats.nonManifoldEdgesAfter == 0ULL && pg1FlRes.cleanStats.pinchVerticesAfter == 0ULL);
    }

    assert(raw->contentDigest64() == origDigest);
    std::cout << "  SurfacePg1AutoQuadTest PASS!" << std::endl;
}

} // namespace

int main(int argc, char** argv)
{
    std::string mode = (argc > 1) ? std::string(argv[1]) : std::string("--all");
    if (mode == "--roi") {
        runScanSmartRoiTest();
    } else if (mode == "--pg1") {
        runSurfacePg1AutoQuadTest();
    } else {
        runScanSmartRoiTest();
        runSurfacePg1AutoQuadTest();
    }
    return 0;
}
