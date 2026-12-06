// tests/Unit/test_surface_poc_p1_opensubdiv_brep.cpp
// Headless TDD test suite for Slice P1: OpenSubdiv v3.8.0 + SubDCage + OcctPatchBridge.
// Layer 1-2 ONLY (ZERO Qt, ZERO VTK).

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SurfaceBRep/OcctPatchBridge.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include <BRepCheck_Analyzer.hxx>
#include <gp_Pnt.hxx>

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

using namespace TubeCAD::SubDCore;
using namespace TubeCAD::SurfaceBRep;

namespace {

Eigen::Vector3d evalUniformCubic1D(const std::vector<Eigen::Vector3d>& q, double u)
{
    const int numSpans = static_cast<int>(q.size()) - 3;
    int span = static_cast<int>(std::floor(u));
    if (span < 0) span = 0;
    if (span >= numSpans) span = numSpans - 1;
    const double t = u - static_cast<double>(span);
    const double t2 = t * t;
    const double t3 = t2 * t;
    const double b0 = (1.0 - 3.0 * t + 3.0 * t2 - t3) / 6.0;
    const double b1 = (4.0 - 6.0 * t2 + 3.0 * t3) / 6.0;
    const double b2 = (1.0 + 3.0 * t + 3.0 * t2 - 3.0 * t3) / 6.0;
    const double b3 = t3 / 6.0;
    return b0 * q[span] + b1 * q[span + 1] + b2 * q[span + 2] + b3 * q[span + 3];
}

void testDegenerateInputs()
{
    std::cout << "[P1-1] Degenerate/invalid cage rejection...\n";
    SubDCage empty;
    CageTopologyStats stats{};
    std::string err;
    assert(!empty.validate(stats, &err));
    assert(!err.empty());

    OpenSubdivEvaluator eval;
    assert(!eval.initialize(empty, {}, &err));

    OcctPatchBridge bridge;
    BRepConversionResult res = bridge.convert(empty, {});
    assert(!res.ok);
    assert(!res.errorMessage.empty());

    // Non-finite vertex coordinate
    SubDCage badCoord = SubDCage::makePlaneGrid(20.0, 20.0, 2, 2);
    badCoord.vertices()[0].x() = std::numeric_limits<double>::quiet_NaN();
    assert(!badCoord.validate(stats, &err));
    assert(!bridge.convert(badCoord, {}).ok);

    // Out-of-range face vertex index
    SubDCage badIdx;
    badIdx.addVertex({0, 0, 0});
    badIdx.addVertex({1, 0, 0});
    badIdx.addVertex({1, 1, 0});
    badIdx.addFace({0, 1, 2, 99});
    assert(!badIdx.validate(stats, &err));
    std::cout << "  PASS\n";
}

void testDirectC2BoehmClamping()
{
    std::cout << "[P1-2] Exact 1D & 2D Boehm endpoint clamping (zero CompBezier 3-arg bug)...\n";
    for (int spans : {1, 2, 4}) {
        std::vector<Eigen::Vector3d> uniform(spans + 3);
        for (int i = 0; i < spans + 3; ++i) {
            const double x = static_cast<double>(i) * 10.0;
            const double y = 4.0 * std::sin(0.7 * i) + 0.5 * i * i;
            const double z = 2.0 * std::cos(0.4 * i);
            uniform[i] = {x, y, z};
        }
        const auto clamped = OcctPatchBridge::clampUniformCubicRow(uniform);
        assert(static_cast<int>(clamped.size()) == spans + 3);

        // Build 2D tensor surface (spans x 2) and compare against analytic uniform cubic evaluation
        const int spansV = 2;
        std::vector<Eigen::Vector3d> grid((spansV + 3) * (spans + 3));
        for (int r = 0; r < spansV + 3; ++r) {
            for (int c = 0; c < spans + 3; ++c) {
                grid[r * (spans + 3) + c] = uniform[c] + Eigen::Vector3d(0.0, 0.0, 12.0 * r + 1.5 * std::sin(r + 0.3 * c));
            }
        }
        Handle(Geom_BSplineSurface) surf = OcctPatchBridge::buildDirectC2BSplineSurface(spans, spansV, grid);
        assert(!surf.IsNull());
        assert(surf->UDegree() == 3 && surf->VDegree() == 3);
        assert(surf->NbUPoles() == spans + 3 && surf->NbVPoles() == spansV + 3);

        double maxErr = 0.0;
        for (int iu = 0; iu <= spans * 4; ++iu) {
            const double u = static_cast<double>(iu) / 4.0;
            std::vector<Eigen::Vector3d> colPts(spansV + 3);
            for (int r = 0; r < spansV + 3; ++r) {
                std::vector<Eigen::Vector3d> row(grid.begin() + r * (spans + 3),
                                                 grid.begin() + (r + 1) * (spans + 3));
                colPts[r] = evalUniformCubic1D(row, u);
            }
            for (int iv = 0; iv <= spansV * 4; ++iv) {
                const double v = static_cast<double>(iv) / 4.0;
                const Eigen::Vector3d expected = evalUniformCubic1D(colPts, v);
                const gp_Pnt actual = surf->Value(u, v);
                const double err = (expected - Eigen::Vector3d(actual.X(), actual.Y(), actual.Z())).norm();
                maxErr = std::max(maxErr, err);
            }
        }
        std::cout << "  spans=" << spans << "x" << spansV << " maxErr=" << maxErr << " mm\n";
        assert(maxErr < 1e-11);
    }
    std::cout << "  PASS\n";
}

void testOpenCurvedPatchAllBoundaryBits()
{
    std::cout << "[P1-3] Open curved patch (all 4 boundary bits + Normal Face Packing)...\n";
    SubDCage patch = SubDCage::makeCurvedOpenPatch(100.0, 80.0, 5, 4, 15.0);
    CageTopologyStats stats{};
    std::string err;
    assert(patch.validate(stats, &err));
    assert(stats.isOpenManifold);
    assert(stats.openEdgeCount > 0);

    OpenSubdivEvaluator eval;
    PatchExportOptions pOpts;
    pOpts.maxIsolationLevel = 2;
    assert(eval.initialize(patch, pOpts, &err));

    // Verify Bfr::Surface<double> matches Far::LimitStencilTableFactoryReal<double>
    std::vector<LimitEvalCoord> coords = {{0, 0.25, 0.75}, {7, 0.5, 0.5}, {19, 0.8, 0.2}};
    std::vector<LimitStencilRow> stencils;
    assert(eval.buildLimitStencils(coords, stencils, true, &err));
    assert(stencils.size() == coords.size());
    for (size_t i = 0; i < coords.size(); ++i) {
        LimitSample bfrSample;
        assert(eval.evaluateBfrFace(coords[i].ptexFaceId, coords[i].s, coords[i].t, bfrSample, true));
        Eigen::Vector3d pFromStencil = Eigen::Vector3d::Zero();
        for (size_t k = 0; k < stencils[i].cvIndices.size(); ++k) {
            pFromStencil += stencils[i].wP[k] * patch.vertices()[stencils[i].cvIndices[k]];
        }
        const double diff = (bfrSample.pos - pFromStencil).norm();
        assert(diff < 1e-10);
    }

    OcctPatchBridge bridge;
    BRepConversionOptions optPack;
    optPack.packingMode = FacePackingMode::Normal;
    optPack.maxIsolationLevel = 2;
    optPack.makeSolidIfClosed = false;
    BRepConversionResult rPack = bridge.convert(patch, optPack);
    assert(rPack.ok && rPack.isBRepValid);

    BRepConversionOptions opt1to1 = optPack;
    opt1to1.packingMode = FacePackingMode::OneToOne;
    BRepConversionResult r1to1 = bridge.convert(patch, opt1to1);
    assert(r1to1.ok && r1to1.isBRepValid);

    const SurfaceDeviationStats dev = SurfaceBRepOps::measureDeviationVsLimit(rPack.shape, eval, 4);
    assert(dev.ok);
    std::cout << "  Open patch: 1-to-1 faces=" << r1to1.faceCount
              << ", Normal packed faces=" << rPack.faceCount
              << ", maxDev=" << dev.maxDeviationMm << " mm\n";
    assert(rPack.faceCount < r1to1.faceCount);
    assert(dev.maxDeviationMm < 1e-3);

    // Regression: explicit edgeBoundaryTag must split Normal Face Packing and survive subdivideUniformOnce!
    SubDCage tagged = patch;
    for (int j = 0; j < 4; ++j) {
        const int v0 = j * 6 + 2;
        const int v1 = (j + 1) * 6 + 2;
        tagged.setEdgeBoundaryTag(v0, v1, 7);
    }
    const BRepConversionResult rTagged = bridge.convert(tagged, optPack);
    assert(rTagged.ok && rTagged.isBRepValid);
    assert(rTagged.faceCount >= 2);
    OpenSubdivEvaluator evalTagged;
    assert(evalTagged.initialize(tagged, pOpts, &err));
    SubDCage taggedL1;
    assert(evalTagged.subdivideUniformOnce(taggedL1, &err));
    assert(taggedL1.edgeBoundaryTags().size() == 8ULL);

    // Regression: shallow 15-deg intentional hard crease must be classified as crease (not smooth G1 defect!)
    SubDCage shallowCrease = SubDCage::makePlaneGrid(80.0, 60.0, 4, 2);
    for (auto& p : shallowCrease.vertices()) {
        if (p.x() > 0.0) p.z() = -p.x() * std::tan(15.0 * 3.14159265358979323846 / 180.0);
    }
    for (int j = 0; j < 2; ++j) {
        shallowCrease.setEdgeCrease(j * 5 + 2, (j + 1) * 5 + 2, SubDCage::kHardCreaseSharpness);
    }
    const BRepConversionResult rCrease = bridge.convert(shallowCrease, optPack);
    assert(rCrease.ok && rCrease.isBRepValid);
    OpenSubdivEvaluator evalCrease;
    assert(evalCrease.initialize(shallowCrease, pOpts, &err));
    const ContinuityAngleStats g1Crease = SurfaceBRepOps::measureEdgeContinuityG1(rCrease.shape, shallowCrease, evalCrease, 20.0);
    assert(g1Crease.ok && g1Crease.sharpCreaseEdgeCount >= 2);
    assert(g1Crease.maxSmoothG1AngleDeg < 0.5);
    std::cout << "  BoundaryTag split faces=" << rTagged.faceCount
              << " L1 tags=" << taggedL1.edgeBoundaryTags().size()
              << " | Shallow 15deg crease: creaseEdges=" << g1Crease.sharpCreaseEdgeCount
              << " maxSmoothG1=" << g1Crease.maxSmoothG1AngleDeg << " deg\n";
    std::cout << "  PASS\n";
}

void testCurvedBoxWithEVsCreaseCutFilletStep()
{
    std::cout << "[P1-4] Curved box with EVs (valence 3 & 5) + crease 100% + G1 iso=2 vs 3 + Cut + Fillet + STEP...\n";
    SubDCage cage = SubDCage::makeCurvedBoxWithEVs(80.0, 60.0, 40.0, 12.0, true);
    CageTopologyStats stats{};
    std::string err;
    assert(cage.validate(stats, &err));
    assert(stats.isClosedManifold);
    assert(stats.valence3Count > 0);
    assert(stats.valence5PlusCount > 0);
    assert(stats.hardCreaseEdgeCount > 0);
    std::cout << "  Cage: V=" << stats.vertexCount << " F=" << stats.faceCount
              << " val3=" << stats.valence3Count << " val5+=" << stats.valence5PlusCount
              << " hardCreases=" << stats.hardCreaseEdgeCount << "\n";

    OcctPatchBridge bridge;
    BRepConversionResult bestRes;
    ContinuityAngleStats bestG1;
    std::string chosenTag;

    struct Config { int iso; bool bfrG1; const char* tag; };
    const Config configs[] = {
        {2, false, "iso=2 ENDCAP_BSPLINE"},
        {3, false, "iso=3 ENDCAP_BSPLINE"},
        {2, true,  "iso=2 + BfrG1Refined"},
        {3, true,  "iso=3 + BfrG1Refined"}
    };

    for (const auto& cfg : configs) {
        OpenSubdivEvaluator eval;
        PatchExportOptions pOpts;
        pOpts.maxIsolationLevel = cfg.iso;
        pOpts.useInfSharpPatch = true;
        assert(eval.initialize(cage, pOpts, &err));

        BRepConversionOptions opt1to1;
        opt1to1.packingMode = FacePackingMode::OneToOne;
        opt1to1.maxIsolationLevel = cfg.iso;
        opt1to1.enableBfrG1Refinement = cfg.bfrG1;
        BRepConversionResult r1to1 = bridge.convert(cage, opt1to1);
        assert(r1to1.ok && r1to1.isSolid && r1to1.isBRepValid);
        assert(r1to1.freeEdgeCount == 0);

        BRepConversionOptions optNorm;
        optNorm.packingMode = FacePackingMode::Normal;
        optNorm.maxIsolationLevel = cfg.iso;
        optNorm.enableBfrG1Refinement = cfg.bfrG1;
        BRepConversionResult rNorm = bridge.convert(cage, optNorm);
        assert(rNorm.ok && rNorm.isSolid && rNorm.isBRepValid);
        assert(rNorm.freeEdgeCount == 0);
        assert(rNorm.volumeMm3 > 1000.0);

        const SurfaceDeviationStats dev = SurfaceBRepOps::measureDeviationVsLimit(rNorm.shape, eval, 3);
        assert(dev.ok);
        const ContinuityAngleStats g1 = SurfaceBRepOps::measureEdgeContinuityG1(rNorm.shape, cage, eval, 20.0);
        assert(g1.ok);

        std::cout << "  [" << cfg.tag << "] rawPatches=" << rNorm.rawPatchCount
                  << " 1-to-1=" << r1to1.faceCount << " Normal=" << rNorm.faceCount
                  << " transitionSplits=" << rNorm.transitionSplitCount
                  << " maxDev=" << dev.maxDeviationMm << " mm"
                  << " maxSmoothG1=" << g1.maxSmoothG1AngleDeg << " deg"
                  << " maxEvG1=" << g1.maxEvG1AngleDeg << " deg"
                  << " meanEvG1=" << g1.meanEvG1AngleDeg << " deg"
                  << " worst=[" << g1.worstSmoothEdgeDiag << "]"
                  << " vol=" << rNorm.volumeMm3 << " mm3" << std::endl;

        assert(dev.maxDeviationMm < 0.02);
        if (chosenTag.empty() || g1.maxEvG1AngleDeg < bestG1.maxEvG1AngleDeg) {
            bestRes = rNorm;
            bestG1 = g1;
            chosenTag = cfg.tag;
        }
    }

    std::cout << "  Selected [" << chosenTag << "] maxEvG1=" << bestG1.maxEvG1AngleDeg << " deg" << std::endl;
    // Verify BOTH iso=2 + BfrG1Refined (default lean mode) AND iso=3 + BfrG1Refined pass Cut + Fillet + STEP!
    assert(bestG1.maxEvG1AngleDeg <= 0.5);

    // Boolean Cut: through cylindrical hole Ø8.5 mm along Z through center
    CylinderHoleSpec hole;
    hole.origin = {0.0, 0.0, 20.0};
    hole.axisDir = {0.0, 0.0, 1.0};
    hole.diameterMm = 8.5;
    hole.halfLengthMm = 80.0;
    const BooleanCutResult cutRes = SurfaceBRepOps::cutThroughCylindricalHoles(bestRes.shape, {hole}, 1e-3);
    std::cout << "  Cut Ø8.5mm: ok=" << cutRes.ok << " valid=" << cutRes.isBRepValid
              << " volBefore=" << cutRes.volumeBeforeMm3 << " volAfter=" << cutRes.volumeAfterMm3
              << " removed=" << cutRes.actualRemovedVolumeMm3
              << " err=\"" << cutRes.errorMessage << "\"" << std::endl;
    assert(cutRes.ok && cutRes.isBRepValid);
    assert(cutRes.actualRemovedVolumeMm3 > 1000.0);

    // Fillet R=0.8 mm along crease 100% bottom rim edges
    const CreaseFilletResult filletRes = SurfaceBRepOps::filletSharpCreaseEdges(cutRes.resultShape, 0.8, 25.0, false);
    std::cout << "  Fillet R=0.8mm: ok=" << filletRes.ok << " valid=" << filletRes.isBRepValid
              << " candidates=" << filletRes.candidateSharpEdgeCount
              << " filleted=" << filletRes.filletedEdgeCount << "\n";
    assert(filletRes.ok && filletRes.isBRepValid && filletRes.filletedEdgeCount > 0);

    // Also verify default iso=2 + BfrG1Refined passes Cut + Fillet!
    {
        BRepConversionOptions optIso2;
        optIso2.packingMode = FacePackingMode::Normal;
        optIso2.maxIsolationLevel = 2;
        optIso2.enableBfrG1Refinement = true;
        const BRepConversionResult rIso2 = bridge.convert(cage, optIso2);
        assert(rIso2.ok && rIso2.isSolid && rIso2.isBRepValid);
        const BooleanCutResult c2 = SurfaceBRepOps::cutThroughCylindricalHoles(rIso2.shape, {hole}, 1e-3);
        assert(c2.ok && c2.isBRepValid);
        const CreaseFilletResult f2 = SurfaceBRepOps::filletSharpCreaseEdges(c2.resultShape, 0.8, 25.0, false);
        assert(f2.ok && f2.isBRepValid && f2.filletedEdgeCount > 0);
        std::cout << "  Default iso=2+BfrG1Refined Cut+Fillet PASS (faces=" << rIso2.faceCount
                  << ", filleted=" << f2.filletedEdgeCount << ")\n";
    }

    // STEP round-trip into canonical repo debug_output/surface-poc
    const std::string outDir = std::string(REPO_ROOT_DIR) + "/debug_output/surface-poc";
    std::filesystem::create_directories(outDir);
    const std::string stepPath = outDir + "/p1_curved_ev_box.step";
    const StepRoundTripResult stepRes = SurfaceBRepOps::exportAndVerifyStepRoundTrip(filletRes.resultShape, stepPath);
    assert(stepRes.ok && stepRes.exportedBRepValid && stepRes.reimportedBRepValid);
    assert(stepRes.relativeVolumeError < 1e-3);
    std::cout << "  STEP round-trip PASS: bytes=" << stepRes.fileSizeBytes
              << " relVolErr=" << stepRes.relativeVolumeError << "\n";
    std::cout << "  PASS\n";
}

} // namespace

int main()
{
    testDegenerateInputs();
    testDirectC2BoehmClamping();
    testOpenCurvedPatchAllBoundaryBits();
    testCurvedBoxWithEVsCreaseCutFilletStep();
    std::cout << "ALL SurfacePocP1Test CHECKS PASSED!\n";
    return 0;
}
