// tests/Unit/test_surface_poc_p3_remesh_cleaner.cpp
// Headless TDD test suite for Slice P3: ScanRoiMeshCleaner + InstantMeshesAdapter.
// Layer 1 ONLY (ZERO OCCT, ZERO Qt, ZERO VTK).

#include <TubeCAD/SubDCore/InstantMeshesAdapter.h>
#include <TubeCAD/SubDCore/ScanRoiMeshCleaner.h>

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace TubeCAD::SubDCore;

namespace {

// Build a synthetic open curved L-ridged fairing shell with:
//   - a sharp 55-deg feature ridge along x = 0 (testing crease_out -> Hard Edge 100%)
//   - a small 8-edge pinhole (testing fillPinholes)
//   - a disconnected stray island (testing isolateLargestComponent)
//   - a pinch (bowtie) vertex touching the main sheet at 1 shared vertex (testing splitPinchVertices)
std::vector<float> makeSyntheticDirtyRidgedShell(int nx, int ny)
{
    std::vector<float> triVerts;
    auto pushTri = [&](const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c) {
        for (const auto& p : {a, b, c}) {
            triVerts.push_back(static_cast<float>(p.x()));
            triVerts.push_back(static_cast<float>(p.y()));
            triVerts.push_back(static_cast<float>(p.z()));
        }
    };

    const double sx = 120.0, sy = 100.0;
    auto evalPt = [&](int i, int j) -> Eigen::Vector3d {
        const double x = (static_cast<double>(i) / nx - 0.5) * sx;
        const double y = (static_cast<double>(j) / ny - 0.5) * sy;
        // Sharp V-ridge at x = 0 (~55 deg dihedral) + gentle longitudinal arch along y
        const double z = 25.0 - 0.52 * std::abs(x) + 6.0 * std::cos(3.14159265358979323846 * y / 140.0);
        return {x, y, z};
    };

    const int holeI = nx / 4;
    const int holeJ = ny / 2;
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            // Punch a small 2x2 pinhole (8 boundary edges)
            if (i >= holeI && i < holeI + 2 && j >= holeJ && j < holeJ + 2) continue;
            // Also punch 1 cell at (2, 1) whose corner (2, 1) touches (1, 0) removed cell -> true in-component pinch!
            if ((i == 1 && j == 0) || (i == 2 && j == 1)) continue;
            const auto p00 = evalPt(i, j);
            const auto p10 = evalPt(i + 1, j);
            const auto p11 = evalPt(i + 1, j + 1);
            const auto p01 = evalPt(i, j + 1);
            pushTri(p00, p10, p11);
            pushTri(p00, p11, p01);
        }
    }

    // Add a degenerate zero-area triangle
    const auto p0 = evalPt(0, 0);
    pushTri(p0, p0, evalPt(1, 0));

    // Add a disconnected stray island (10 triangles floating 40 mm away)
    for (int k = 0; k < 10; ++k) {
        const Eigen::Vector3d o(120.0 + k * 2.0, 0.0, -30.0);
        pushTri(o, o + Eigen::Vector3d(2.0, 0.0, 0.0), o + Eigen::Vector3d(0.0, 2.0, 0.0));
    }
    return triVerts;
}

void testDegenerateInputs()
{
    std::cout << "[P3-1] Degenerate cleaner & remesher rejection..." << std::endl;
    std::vector<float> emptySoup;
    const RoiCleanResult cr = ScanRoiMeshCleaner::cleanTriangleSoup(emptySoup, {});
    assert(!cr.ok && !cr.errorMessage.empty());

    CleanTriMesh emptyMesh;
    InstantMeshesAdapter adapter;
    const QuadRemeshResult qr = adapter.remesh(emptyMesh, {});
    assert(!qr.ok && !qr.errorMessage.empty());
    std::cout << "  PASS" << std::endl;
}

void testCleanerAndRemeshOpenRidgedShell()
{
    std::cout << "[P3-2] ScanRoiMeshCleaner + InstantMeshesAdapter on open shell with sharp ridge, pinhole, pinch & stray island..." << std::endl;
    const auto dirtySoup = makeSyntheticDirtyRidgedShell(40, 32);

    RoiCleanOptions cOpts;
    cOpts.weldTolMm = 1e-4;
    cOpts.isolateLargestComponent = true;
    cOpts.splitPinchVertices = true;
    cOpts.fillPinholes = true;
    cOpts.maxPinholeBoundaryEdges = 30;
    cOpts.smoothBoundaryIterations = 1;
    cOpts.sharpCreaseAngleDeg = 35.0;

    const RoiCleanResult cleaned = ScanRoiMeshCleaner::cleanTriangleSoup(dirtySoup, cOpts);
    assert(cleaned.ok);
    std::cout << "  Cleaned: rawTris=" << cleaned.rawTriangleCount
              << " comps=" << cleaned.componentCount
              << " keptTris=" << cleaned.keptComponentTriangles
              << " finalTris=" << cleaned.mesh.triangles.size()
              << " degDropped=" << cleaned.degenerateTrianglesDropped
              << " pinchSplit=" << cleaned.pinchVerticesSplit
              << " pinchAfter=" << cleaned.pinchVerticesAfter
              << " pinholesFilled=" << cleaned.pinholesFilled
              << " nonManifAfter=" << cleaned.nonManifoldEdgesAfter
              << " bdyLoops=" << cleaned.boundaryLoopCount
              << " sharpEdges=" << cleaned.sharpFeatureEdgeCount
              << " timeMs=" << cleaned.cleanTimeMs << std::endl;

    assert(cleaned.componentCount >= 2);
    assert(cleaned.degenerateTrianglesDropped >= 1);
    assert(cleaned.nonManifoldEdgesAfter == 0);
    assert(cleaned.pinchVerticesSplit >= 1);
    assert(cleaned.pinchVerticesAfter == 0);
    assert(cleaned.pinholesFilled >= 1);
    assert(cleaned.boundaryLoopCount == 1); // Only outer perimeter loop remains after pinhole fill!
    assert(cleaned.sharpFeatureEdgeCount >= 20);

    // Run InstantMeshesAdapter (pure_quad = true, targetFaces = 360 -> internal /4, crease_out -> Hard Edge 100%)
    InstantMeshesAdapter adapter;
    QuadRemeshOptions qOpts;
    qOpts.targetFaces = 360;
    qOpts.creaseAngleDeg = 35.0;
    qOpts.alignToBoundaries = true;
    qOpts.pureQuad = true;
    qOpts.deterministic = true;
    qOpts.smoothIterations = 0;

    const QuadRemeshResult qr = adapter.remesh(cleaned.mesh, qOpts);
    assert(qr.ok);
    std::cout << "  InstantMeshes pure_quad: V=" << qr.stats.vertexCount
              << " F=" << qr.stats.faceCount
              << " quadRatio=" << (qr.quadRatio * 100.0) << "%"
              << " openEdges=" << qr.stats.openEdgeCount
              << " nonManif=" << qr.stats.nonManifoldEdgeCount
              << " hardCreases=" << qr.stats.hardCreaseEdgeCount
              << " holesPatched=" << qr.internalHolesPatched
              << " scale=" << qr.effectiveEdgeScaleMm << " mm"
              << " timeMs=" << qr.remeshTimeMs << " ms" << std::endl;

    // Gate P3 checks: < 5s, 100% quad with pure_quad, open manifold preserved, crease_out wired, target face range sane!
    assert(qr.remeshTimeMs < 5000.0);
    assert(qr.quadRatio >= 0.999);
    assert(qr.stats.isOpenManifold);
    assert(qr.stats.nonManifoldEdgeCount == 0);
    assert(qr.stats.hardCreaseEdgeCount > 0);
    assert(qr.stats.faceCount >= 120 && qr.stats.faceCount <= 900);

    // Verify no internal holes were punched inside the extracted quad cage (only 1 outer boundary loop!)
    const auto eMap = qr.cage.buildEdgeMap();
    std::unordered_map<int, std::vector<int>> bdyAdj;
    for (const auto& kv : eMap) {
        if (kv.second.incidentFaces.size() == 1ULL) {
            bdyAdj[kv.second.v0].push_back(kv.second.v1);
            bdyAdj[kv.second.v1].push_back(kv.second.v0);
        }
    }
    std::unordered_map<int, bool> vis;
    int extractedBdyLoops = 0;
    for (const auto& kv : bdyAdj) {
        if (vis[kv.first]) continue;
        extractedBdyLoops++;
        std::vector<int> st = {kv.first};
        vis[kv.first] = true;
        while (!st.empty()) {
            int u = st.back(); st.pop_back();
            for (int w : bdyAdj[u]) {
                if (!vis[w]) { vis[w] = true; st.push_back(w); }
            }
        }
    }
    std::cout << "  Extracted cage boundary loops=" << extractedBdyLoops << " (expected 1 = 0 internal holes)" << std::endl;
    assert(extractedBdyLoops == 1);

    // Also test quad-dominant mode (pureQuad = false -> quadRatio >= 95%)
    QuadRemeshOptions qDom = qOpts;
    qDom.pureQuad = false;
    qDom.targetFaces = 240;
    const QuadRemeshResult qrDom = adapter.remesh(cleaned.mesh, qDom);
    assert(qrDom.ok);
    std::cout << "  InstantMeshes quad-dominant: F=" << qrDom.stats.faceCount
              << " quadRatio=" << (qrDom.quadRatio * 100.0) << "%"
              << " timeMs=" << qrDom.remeshTimeMs << " ms" << std::endl;
    assert(qrDom.quadRatio >= 0.95);

    // Regression: exercise ScanBvh-backed reprojection smoothing (smoothIterations = 2)
    QuadRemeshOptions qSmooth = qOpts;
    qSmooth.smoothIterations = 2;
    const QuadRemeshResult qrSmooth = adapter.remesh(cleaned.mesh, qSmooth);
    assert(qrSmooth.ok && qrSmooth.quadRatio >= 0.999 && qrSmooth.stats.nonManifoldEdgeCount == 0);
    std::cout << "  InstantMeshes smoothIterations=2 (ScanBvh raycast): F=" << qrSmooth.stats.faceCount
              << " quadRatio=" << (qrSmooth.quadRatio * 100.0) << "% timeMs=" << qrSmooth.remeshTimeMs << " ms" << std::endl;
    std::cout << "  PASS" << std::endl;
}

// Regression test: a smooth R=16 mm curved fairing shell with isolated scan noise spikes must NOT
// get false Hard Edges from coarse quad discretization (>35 deg quad dihedral) or stray crease_out noise.
void testSmoothFilletAndNoisyScanCreaseRejection()
{
    std::cout << "[P3-3] Smooth R=16 mm curved fairing + isolated scan spikes must emit 0 false creases..." << std::endl;
    const int nu = 48, nv = 36;
    const double R = 16.0;
    const double halfArc = 1.25; // ~143 deg smooth cylindrical fairing bend (R=16 mm)
    const double lengthY = 120.0;

    auto evalSmooth = [&](int i, int j) -> Eigen::Vector3d {
        const double theta = (static_cast<double>(i) / nu - 0.5) * 2.0 * halfArc;
        const double y = (static_cast<double>(j) / nv - 0.5) * lengthY;
        double rLocal = R;
        // Inject 2 isolated single-vertex scan noise spikes (1.2 mm) away from each other
        if ((i == 16 && j == 12) || (i == 32 && j == 24)) {
            rLocal += 1.2;
        }
        return {rLocal * std::sin(theta), y, rLocal * std::cos(theta)};
    };

    std::vector<float> soup;
    auto pushTri = [&](const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c) {
        for (const auto& p : {a, b, c}) {
            soup.push_back(static_cast<float>(p.x()));
            soup.push_back(static_cast<float>(p.y()));
            soup.push_back(static_cast<float>(p.z()));
        }
    };
    for (int j = 0; j < nv; ++j) {
        for (int i = 0; i < nu; ++i) {
            const auto p00 = evalSmooth(i, j);
            const auto p10 = evalSmooth(i + 1, j);
            const auto p11 = evalSmooth(i + 1, j + 1);
            const auto p01 = evalSmooth(i, j + 1);
            pushTri(p00, p10, p11);
            pushTri(p00, p11, p01);
        }
    }

    RoiCleanOptions cOpts;
    cOpts.sharpCreaseAngleDeg = 35.0;
    const RoiCleanResult cleaned = ScanRoiMeshCleaner::cleanTriangleSoup(soup, cOpts);
    assert(cleaned.ok);

    InstantMeshesAdapter adapter;
    QuadRemeshOptions qOpts;
    qOpts.targetFaces = 96; // Coarse quads (~10 mm) -> quad dihedral across R=16 mm easily exceeds 35 deg!
    qOpts.creaseAngleDeg = 35.0;
    qOpts.alignToBoundaries = true;
    qOpts.pureQuad = true;
    qOpts.deterministic = true;
    qOpts.smoothIterations = 0;

    const QuadRemeshResult qr = adapter.remesh(cleaned.mesh, qOpts);
    assert(qr.ok && qr.stats.isOpenManifold);
    std::cout << "  Smooth R=16mm noisy shell: F=" << qr.stats.faceCount
              << " falseHardCreases=" << qr.stats.hardCreaseEdgeCount << " (expected 0)" << std::endl;
    assert(qr.stats.hardCreaseEdgeCount == 0);
    std::cout << "  PASS" << std::endl;
}

} // namespace

int main()
{
    testDegenerateInputs();
    testCleanerAndRemeshOpenRidgedShell();
    testSmoothFilletAndNoisyScanCreaseRejection();
    std::cout << "ALL SurfacePocP3Test CHECKS PASSED!" << std::endl;
    return 0;
}
