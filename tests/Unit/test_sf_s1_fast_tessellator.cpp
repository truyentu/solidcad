// tests/Unit/test_sf_s1_fast_tessellator.cpp
// SF-S1 Headless TDD Test Suite: SubDFastTessellator (GB-SF-02 + GB-SF-10 Draft Angle).
// Layer 1 ONLY (ZERO OCCT, ZERO Qt, ZERO VTK).

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDFastTessellator.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <string>
#include <vector>

namespace {
thread_local bool gTrackAllocs = false;
std::atomic<size_t> gHotLoopAllocCount{0};
} // namespace

void* operator new(std::size_t sz)
{
    if (gTrackAllocs) gHotLoopAllocCount.fetch_add(1, std::memory_order_relaxed);
    void* p = std::malloc(sz ? sz : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

using namespace TubeCAD::SubDCore;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;

// Build a ~1,200-quad curved open shell containing >= 8 EVs (valence 3 & 5) and 10 semi-sharp creases (30/60/100%).
SubDCage buildBenchmark1200QuadCageWithEvsAndCreases()
{
    SubDCage cage = SubDCage::makeCurvedOpenPatch(400.0, 300.0, 40, 30, 35.0);

    // Inset 2 well-spaced interior quads -> creates 8 valence-5 EVs + 8 valence-3 EVs (pure quads: +8 faces = 1,208 quads)
    auto insetQuad = [&](int faceIdx, double liftMm) {
        const std::vector<int> base = cage.faces()[static_cast<size_t>(faceIdx)];
        assert(base.size() == 4ULL);
        Eigen::Vector3d center = Eigen::Vector3d::Zero();
        for (int vi : base) center += cage.vertices()[static_cast<size_t>(vi)];
        center *= 0.25;

        std::vector<int> inner(4);
        for (int k = 0; k < 4; ++k) {
            const Eigen::Vector3d& p = cage.vertices()[static_cast<size_t>(base[static_cast<size_t>(k)])];
            Eigen::Vector3d q = center + 0.55 * (p - center);
            q.z() += liftMm;
            inner[static_cast<size_t>(k)] = cage.addVertex(q);
        }
        cage.faces()[static_cast<size_t>(faceIdx)] = inner;
        for (int k = 0; k < 4; ++k) {
            const int kn = (k + 1) % 4;
            cage.addFace({base[static_cast<size_t>(k)],
                          base[static_cast<size_t>(kn)],
                          inner[static_cast<size_t>(kn)],
                          inner[static_cast<size_t>(k)]});
        }
    };

    insetQuad(10 * 40 + 12, 4.0);
    insetQuad(19 * 40 + 27, 4.0);

    // Add 10 semi-sharp crease edges along row j = 15 (30%, 60%, 100%)
    const int stride = 41;
    const double sharpVals[10] = {3.0, 3.0, 3.0, 6.0, 6.0, 6.0, 10.0, 10.0, 10.0, 6.0};
    for (int k = 0; k < 10; ++k) {
        const int va = 15 * stride + (5 + k);
        const int vb = 15 * stride + (6 + k);
        cage.setEdgeCrease(va, vb, sharpVals[k]);
    }
    return cage;
}

// Build a 3-zone analytic inclined panel cage whose exact plane normals have draft angles:
//   Zone A: +5.0 deg (Green >= 2.0 deg)
//   Zone B: +1.0 deg (Yellow [0, 2.0 deg))
//   Zone C: -3.0 deg (Red < 0 deg, undercut)
SubDCage buildThreeZoneDraftPanel(const std::vector<double>& zoneAnglesDeg)
{
    SubDCage cage;
    const double stripW = 40.0;
    const double panelH = 30.0;
    const int nx = 3;
    const int ny = 3;

    for (size_t zIdx = 0; zIdx < zoneAnglesDeg.size(); ++zIdx) {
        const double alpha = zoneAnglesDeg[zIdx] * kDegToRad;
        // Outward normal n = (cos(alpha), 0, sin(alpha)) => n . (+Z) = sin(alpha) => draft = alpha!
        // Tangent along height uH = (-sin(alpha), 0, cos(alpha)), tangent along Y = (0, 1, 0):
        // (0, 1, 0) x (-sin a, 0, cos a) = (cos a, 0, sin a) = n!
        const Eigen::Vector3d origin(static_cast<double>(zIdx) * 80.0, 0.0, 0.0);
        const Eigen::Vector3d dirY(0.0, 1.0, 0.0);
        const Eigen::Vector3d dirH(-std::sin(alpha), 0.0, std::cos(alpha));

        const int baseV = static_cast<int>(cage.vertexCount());
        for (int j = 0; j <= ny; ++j) {
            const double v = static_cast<double>(j) / static_cast<double>(ny);
            for (int i = 0; i <= nx; ++i) {
                const double u = static_cast<double>(i) / static_cast<double>(nx);
                cage.addVertex(origin + (u * stripW) * dirY + (v * panelH) * dirH);
            }
        }
        const int stride = nx + 1;
        for (int j = 0; j < ny; ++j) {
            for (int i = 0; i < nx; ++i) {
                const int v0 = baseV + j * stride + i;
                const int v1 = v0 + 1;
                const int v2 = v1 + stride;
                const int v3 = v0 + stride;
                cage.addFace({v0, v1, v2, v3}, static_cast<int>(zIdx + 1));
            }
        }
    }
    return cage;
}

void testDegenerateRejection()
{
    std::cout << "[SF-S1-T1] Degenerate SubDFastTessellator inputs..." << std::endl;
    SubDFastTessellator tess;
    std::string err;
    SubDCage empty;
    assert(!tess.initialize(empty, {}, &err) && !err.empty());
    assert(!tess.isInitialized());

    SubDCage quad = SubDCage::makePlaneGrid(40.0, 40.0, 2, 2);
    assert(tess.initialize(quad, {}, &err));

    std::vector<Eigen::Vector3d> wrongCount(2, Eigen::Vector3d::Zero());
    assert(!tess.updatePositions(wrongCount, &err));

    std::vector<Eigen::Vector3d> nanVerts = quad.vertices();
    nanVerts[0].z() = std::numeric_limits<double>::quiet_NaN();
    assert(!tess.updatePositions(nanVerts, &err));

    const DraftAnalysisResult badDraft = tess.computeDraftAngles(Eigen::Vector3d::Zero(), 2.0);
    assert(!badDraft.ok);
    std::cout << "  PASS" << std::endl;
}

void testGbSf02PerfAndBfrAccuracy()
{
    std::cout << "[SF-S1-T2] GB-SF-02 SubDFastTessellator (1,200+ quads, EVs + semi-sharp, 4x4, 50-frame median & Bfr match)..." << std::endl;
    SubDCage cage = buildBenchmark1200QuadCageWithEvsAndCreases();
    CageTopologyStats stats{};
    std::string err;
    assert(cage.validate(stats, &err));
    assert(stats.faceCount >= 1200ULL);
    assert(stats.valence3Count >= 8ULL && stats.valence5PlusCount >= 8ULL);
    assert(stats.creaseEdgeCount == 10ULL);

    FastTessOptions opts;
    opts.samplesPerFaceAxis = 4;
    SubDFastTessellator tess;
    assert(tess.initialize(cage, opts, &err));
    assert(tess.displayQuadCount() == stats.faceCount * 16ULL);
    assert(tess.displayQuadCount() >= 19200ULL);

    // Move 120 control vertices across 50 frames and record median update time
    std::vector<Eigen::Vector3d> workVerts = cage.vertices();
    std::vector<int> movedIds;
    movedIds.reserve(120);
    for (int i = 0; i < static_cast<int>(workVerts.size()) && movedIds.size() < 120ULL; i += 9) {
        movedIds.push_back(i);
    }
    assert(movedIds.size() == 120ULL);

    // Warmup 3 frames
    for (int w = 0; w < 3; ++w) {
        for (int vi : movedIds) workVerts[static_cast<size_t>(vi)].z() += 0.1;
        assert(tess.updatePositions(workVerts, &err));
    }

    std::vector<double> frameMs;
    frameMs.reserve(50);
    gHotLoopAllocCount.store(0, std::memory_order_relaxed);
    gTrackAllocs = true;
    for (int frame = 0; frame < 50; ++frame) {
        const double dz = (frame % 2 == 0) ? 0.25 : -0.20;
        for (int vi : movedIds) workVerts[static_cast<size_t>(vi)].z() += dz;
        const auto t0 = std::chrono::steady_clock::now();
        assert(tess.updatePositions(workVerts, &err));
        const double dt = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        frameMs.push_back(dt);
    }
    // Check Box <-> Smooth toggle speed (< 4.0 ms) AND zero heap allocs!
    const auto tb0 = std::chrono::steady_clock::now();
    assert(tess.setDisplayMode(FastTessDisplayMode::BoxCage, workVerts, &err));
    assert(tess.setDisplayMode(FastTessDisplayMode::SmoothLimit, workVerts, &err));
    const double toggleMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - tb0).count();
    gTrackAllocs = false;
    const size_t hotAllocs = gHotLoopAllocCount.load(std::memory_order_relaxed);
    std::sort(frameMs.begin(), frameMs.end());
    const double medianMs = frameMs[frameMs.size() / 2ULL];

    // Verify exact position & normal match against OpenSubdivEvaluator::evaluateBfrFace
    cage.vertices() = workVerts;
    OpenSubdivEvaluator bfrEval;
    PatchExportOptions pOpts;
    pOpts.maxIsolationLevel = 3;
    pOpts.boundaryMode = BoundaryInterpolation::EdgeAndCorner;
    assert(bfrEval.initialize(cage, pOpts, &err));

    const auto& mesh = tess.mesh();
    double maxPosErrMm = 0.0;
    double maxNormalErrDeg = 0.0;
    size_t checkedSamples = 0;
    for (size_t i = 0; i < mesh.positions.size(); ++i) {
        const int bf = mesh.sampleBaseFace[i];
        const auto uv = mesh.sampleUvs[i];
        // Check all EV-adjacent faces, crease faces, plus stride-sampled regular faces for thorough coverage
        const bool isSpecialFace = (bf >= 1190 || (bf >= 14 * 40 && bf <= 16 * 40) || (bf % 4 == 0));
        if (!isSpecialFace) continue;

        LimitSample ls;
        assert(bfrEval.evaluateBfrFace(bf, uv.first, uv.second, ls, false));
        const double posErr = (mesh.positions[i] - ls.pos).norm();
        maxPosErrMm = std::max(maxPosErrMm, posErr);
        if (ls.normal.squaredNorm() > 0.5 && mesh.normals[i].squaredNorm() > 0.5) {
            const double dotVal = std::clamp(mesh.normals[i].normalized().dot(ls.normal.normalized()), -1.0, 1.0);
            const double angDeg = std::acos(dotVal) * kRadToDeg;
            maxNormalErrDeg = std::max(maxNormalErrDeg, angDeg);
        }
        checkedSamples++;
    }

    std::cout << "  GB-SF-02: quads=" << stats.faceCount
              << " displayQuads=" << tess.displayQuadCount()
              << " medianUpdateMs=" << medianMs << " ms"
              << " toggleBoxSmoothMs=" << toggleMs << " ms"
              << " hotLoopHeapAllocs=" << hotAllocs
              << " maxPosErrMm=" << maxPosErrMm
              << " maxNormalErrDeg=" << maxNormalErrDeg
              << " (checked=" << checkedSamples << ")" << std::endl;

    assert(hotAllocs == 0ULL);
    assert(checkedSamples >= 5000ULL);
    assert(medianMs < 8.0);
    assert(toggleMs < 4.0);
    assert(maxPosErrMm <= 1e-6);
    assert(maxNormalErrDeg <= 1e-4);
    std::cout << "  PASS" << std::endl;
}

void testGbSf10DraftAngleAnalysis()
{
    std::cout << "[SF-S1-T3] GB-SF-10 Draft Angle Map (+5 / +1 / -3 deg, positive control & -Z reversal)..." << std::endl;
    SubDCage panel3 = buildThreeZoneDraftPanel({5.0, 1.0, -3.0});
    SubDFastTessellator tess;
    std::string err;
    assert(tess.initialize(panel3, {}, &err));

    const DraftAnalysisResult dr = tess.computeDraftAngles(Eigen::Vector3d::UnitZ(), 2.0);
    assert(dr.ok);
    assert(dr.warnDraftUndercut);
    assert(dr.diagnosticCode == "WARN_DRAFT_UNDERCUT");

    const auto& mesh = tess.mesh();
    double maxAngleErrDeg = 0.0;
    size_t cntA = 0, cntB = 0, cntC = 0;
    for (size_t i = 0; i < mesh.positions.size(); ++i) {
        const int grp = panel3.faceBoundaryGroup(mesh.sampleBaseFace[i]);
        const double ang = mesh.draftAnglesDeg[i];
        const DraftBand band = mesh.draftBands[i];
        if (grp == 1) {
            maxAngleErrDeg = std::max(maxAngleErrDeg, std::abs(ang - 5.0));
            assert(band == DraftBand::SafeGreen);
            cntA++;
        } else if (grp == 2) {
            maxAngleErrDeg = std::max(maxAngleErrDeg, std::abs(ang - 1.0));
            assert(band == DraftBand::MarginalYellow);
            cntB++;
        } else if (grp == 3) {
            maxAngleErrDeg = std::max(maxAngleErrDeg, std::abs(ang - (-3.0)));
            assert(band == DraftBand::UndercutRed);
            cntC++;
        }
    }
    assert(cntA > 0 && cntB > 0 && cntC > 0);
    assert(dr.safeGreenCount == cntA);
    assert(dr.marginalYellowCount == cntB);
    assert(dr.undercutRedCount == cntC);
    assert(maxAngleErrDeg <= 0.05);

    // Reversing pull direction to -Z must flip exact sign on every sample
    const std::vector<double> plusZAngles = mesh.draftAnglesDeg;
    const DraftAnalysisResult drNeg = tess.computeDraftAngles(-Eigen::Vector3d::UnitZ(), 2.0);
    assert(drNeg.ok && drNeg.warnDraftUndercut);
    double maxSignFlipErr = 0.0;
    for (size_t i = 0; i < plusZAngles.size(); ++i) {
        maxSignFlipErr = std::max(maxSignFlipErr, std::abs(plusZAngles[i] + tess.mesh().draftAnglesDeg[i]));
    }
    assert(maxSignFlipErr <= 1e-9);

    // Positive control: all faces >= +3.0 deg -> 0 WARN_DRAFT_UNDERCUT, 100% Green
    SubDCage allSafe = buildThreeZoneDraftPanel({3.5, 6.0, 12.0});
    SubDFastTessellator tessSafe;
    assert(tessSafe.initialize(allSafe, {}, &err));
    const DraftAnalysisResult drSafe = tessSafe.computeDraftAngles(Eigen::Vector3d::UnitZ(), 2.0);
    assert(drSafe.ok);
    assert(!drSafe.warnDraftUndercut);
    assert(drSafe.diagnosticCode.empty());
    assert(drSafe.undercutRedCount == 0ULL);
    assert(drSafe.marginalYellowCount == 0ULL);
    assert(drSafe.safeGreenCount == tessSafe.mesh().positions.size());

    std::cout << "  GB-SF-10 Draft: maxAngleErrDeg=" << maxAngleErrDeg
              << " green=" << cntA << " yellow=" << cntB << " red=" << cntC
              << " flipErr=" << maxSignFlipErr << " positiveSafe=" << drSafe.safeGreenCount << std::endl;
    std::cout << "  PASS" << std::endl;
}

void testNonQuadFacesSmoothAndBoxCage()
{
    std::cout << "[SF-S1-T4] Non-quad faces (triangle + 6-gon capped cylinder) in SmoothLimit & BoxCage..." << std::endl;
    // 1. Capped hexagonal cylinder has 12 quads + 2 hexagonal caps (6-gons)
    SubDCage cyl = SubDCage::makeCylinder(25.0, 60.0, 6, 2, true);
    SubDFastTessellator tess;
    std::string err;
    assert(tess.initialize(cyl, {}, &err));
    // SmoothLimit: 12 quads * 16 + 2 * 6 sub-faces = 204 display quads
    assert(tess.displayQuadCount() == 12ULL * 16ULL + 2ULL * 6ULL);
    for (const auto& p : tess.mesh().positions) assert(p.allFinite());
    for (const auto& n : tess.mesh().normals) assert(n.allFinite() && n.norm() > 0.5);

    // BoxCage MUST preserve both 6-gon caps (4 fan quads each) -> 12 + 2*4 = 20 quads!
    assert(tess.setDisplayMode(FastTessDisplayMode::BoxCage, cyl.vertices(), &err));
    assert(tess.boxMesh().quadIndices.size() == 20ULL);
    for (const auto& p : tess.boxMesh().positions) assert(p.allFinite());
    for (const auto& n : tess.boxMesh().normals) assert(n.allFinite() && n.norm() > 0.5);

    // Non-finite guard on setDisplayMode
    auto badV = cyl.vertices();
    badV[0].x() = std::numeric_limits<double>::quiet_NaN();
    assert(!tess.setDisplayMode(FastTessDisplayMode::SmoothLimit, badV, &err));

    // 2. Triangle face cage (3 sub-faces) must evaluate with valid Bfr QUAD_SUBFACES (no OOB UV)
    SubDCage triCage;
    triCage.addVertex({0, 0, 0}); triCage.addVertex({40, 0, 0});
    triCage.addVertex({20, 35, 0}); triCage.addVertex({20, 12, 30});
    triCage.addFace({0, 2, 1}); triCage.addFace({0, 1, 3});
    triCage.addFace({1, 2, 3}); triCage.addFace({2, 0, 3});
    SubDFastTessellator triTess;
    assert(triTess.initialize(triCage, {}, &err));
    assert(triTess.displayQuadCount() == 12ULL); // 4 tris * 3 sub-faces
    assert(triTess.boxMesh().quadIndices.size() == 4ULL);
    for (const auto& p : triTess.mesh().positions) assert(p.allFinite());
    std::cout << "  PASS" << std::endl;
}

} // namespace

int main()
{
    testDegenerateRejection();
    testGbSf02PerfAndBfrAccuracy();
    testGbSf10DraftAngleAnalysis();
    testNonQuadFacesSmoothAndBoxCage();
    std::cout << "\nALL SubDFastTessellatorTest CHECKS PASSED!" << std::endl;
    return 0;
}
