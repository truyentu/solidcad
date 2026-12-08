// tests/Unit/test_sf_s1_topology_and_flange.cpp
// SF-S1 Headless TDD Test Suite: SubDTopologyOps, ReturnFlange, Crease Auto-Fade & OBJ Codec.
// Covers GB-SF-03, GB-SF-05 (Flatten), GB-SF-09 (Flange), GB-SF-NEG-03, SubDObjCodec.
// Layer 1 ONLY (ZERO OCCT, ZERO Qt, ZERO VTK).

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDObjCodec.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace TubeCAD::SubDCore;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRadToDeg = 180.0 / kPi;

void runSubDTopologyOpsTest()
{
    std::cout << "=== SubDTopologyOpsTest ===" << std::endl;

    // 1. ExtrudeFaces & ExtrudeEdges
    {
        SubDCage grid = SubDCage::makePlaneGrid(60.0, 60.0, 3, 3);
        ExtrudeOptions eOpts;
        eOpts.distanceMm = 15.0;
        eOpts.segments = 2;
        const TopoOpResult er = SubDTopologyOps::extrudeFaces(grid, {4}, eOpts);
        assert(er.ok);
        CageTopologyStats st{};
        assert(grid.validate(st) && st.quadRatio >= 0.999);
        assert(grid.faceCount() == 9ULL + 8ULL); // 4 sides * 2 segments

        // Extrude open boundary edge
        SubDCage sheet = SubDCage::makePlaneGrid(40.0, 40.0, 2, 2);
        std::vector<EdgePair> bdyEdges = {{0, 1}, {1, 2}};
        ExtrudeOptions eeOpts;
        eeOpts.distanceMm = 12.0;
        eeOpts.useExplicitDirection = true;
        eeOpts.direction = {0.0, -1.0, 0.0};
        const TopoOpResult eer = SubDTopologyOps::extrudeEdges(sheet, bdyEdges, eeOpts);
        assert(eer.ok);
        assert(sheet.validate(st) && st.quadRatio >= 0.999 && sheet.faceCount() == 6ULL);
    }

    // 2. InsertEdgeLoop (50% snap + preserveCurvature), OffsetEdgeLoop, KnifeSplit, ChamferEdges
    {
        SubDCage dome = SubDCage::makeCurvedOpenPatch(120.0, 80.0, 4, 4, 24.0);
        const double zCenterBefore = dome.vertices()[static_cast<size_t>(2 * 5 + 2)].z();
        InsertLoopOptions ilOpts;
        ilOpts.slideRatio = 0.515; // within +/-3% -> must snap to exact 0.50!
        ilOpts.snapMidpoint = true;
        ilOpts.preserveCurvature = true;
        const TopoOpResult ilr = SubDTopologyOps::insertEdgeLoop(dome, 0, 1, ilOpts);
        assert(ilr.ok);
        assert(std::abs(ilr.snappedRatio - 0.5) <= 1e-9);
        CageTopologyStats st{};
        assert(dome.validate(st) && st.quadRatio >= 0.999 && st.faceCount == 20ULL);
        // Verify preserveCurvature keeps midpoint above linear chord on convex dome
        double maxNewZ = -1e9;
        for (int vi : ilr.createdVertices) maxNewZ = std::max(maxNewZ, dome.vertices()[static_cast<size_t>(vi)].z());
        assert(maxNewZ > 0.5 * zCenterBefore);

        // OffsetEdgeLoop along an interior loop
        SubDCage g2 = SubDCage::makePlaneGrid(80.0, 80.0, 4, 4);
        std::vector<EdgePair> midLoop;
        for (int j = 0; j < 4; ++j) midLoop.push_back({j * 5 + 2, (j + 1) * 5 + 2});
        const TopoOpResult olr = SubDTopologyOps::offsetEdgeLoop(g2, midLoop, 4.0);
        assert(olr.ok && g2.validate(st) && st.quadRatio >= 0.999 && g2.faceCount() == 24ULL);

        // ChamferEdges (segments = 2 on multi-edge chain)
        SubDCage box = SubDCage::makeBox(40.0, 40.0, 40.0, 2, 2, 2);
        const auto bm = box.buildEdgeMap();
        EdgePair topEdge = bm.begin()->second.v0 < bm.begin()->second.v1
            ? EdgePair{bm.begin()->second.v0, bm.begin()->second.v1}
            : EdgePair{bm.begin()->second.v1, bm.begin()->second.v0};
        const size_t facesBeforeCh = box.faceCount();
        const TopoOpResult cr = SubDTopologyOps::chamferEdges(box, {topEdge}, 2.0, 2);
        assert(cr.ok && box.validate(st) && box.faceCount() > facesBeforeCh + 8ULL);

        // KnifeSplit across 2 adjacent quads sharing an edge + crease propagation + invalid rejection!
        SubDCage single = SubDCage::makePlaneGrid(40.0, 40.0, 2, 1);
        single.setEdgeCrease(1, 4, 8.0);
        KnifePoint kp0{0, 0, 1, 0.5, {-10.0, -20.0, 0.0}};
        KnifePoint kp1{0, 1, 4, 0.5, {0.0, 0.0, 0.0}};
        KnifePoint kp2{1, 1, 4, 0.5, {0.0, 0.0, 0.0}};
        KnifePoint kp3{1, 2, 5, 0.5, {20.0, 0.0, 0.0}};
        const TopoOpResult kr = SubDTopologyOps::knifeSplit(single, {kp0, kp1, kp2, kp3});
        assert(kr.ok && single.validate(st) && single.faceCount() == 4ULL && st.creaseEdgeCount == 2ULL);
        assert(!SubDTopologyOps::knifeSplit(single, {KnifePoint{99, 0, 1, 0.5, {}}, KnifePoint{99, 2, 3, 0.5, {}}}).ok);
    }

    // 3. Bridge (equal + unequal edge counts), QuadFill, SmartFill, Merge, Sew, Delete vs Dissolve, Subdivide, Flip, QuadDraw, WrapAround
    {
        // Bridge equal edge loops
        SubDCage twoSheets = SubDCage::makePlaneGrid(40.0, 40.0, 2, 2);
        const int off = static_cast<int>(twoSheets.vertexCount());
        SubDCage right = SubDCage::makePlaneGrid(40.0, 40.0, 2, 2);
        for (const auto& p : right.vertices()) twoSheets.addVertex(p + Eigen::Vector3d(80.0, 0.0, 0.0));
        for (const auto& f : right.faces()) twoSheets.addFace({f[0] + off, f[1] + off, f[2] + off, f[3] + off});
        std::vector<EdgePair> loopA = {{2, 5}, {5, 8}};
        std::vector<EdgePair> loopB = {{off + 0, off + 3}, {off + 3, off + 6}};
        BridgeOptions bOpts;
        bOpts.segments = 2;
        bOpts.autoUntwist = true;
        const TopoOpResult br = SubDTopologyOps::bridgeEdgeLoops(twoSheets, loopA, loopB, bOpts);
        CageTopologyStats st{};
        assert(br.ok && twoSheets.validate(st) && st.quadRatio >= 0.999);

        // Bridge UNEQUAL CLOSED loops (8 vs 5 rotated 90 deg!) -> orientable for OpenSubdivEvaluator!
        SubDCage cyl85 = SubDCage::makeCylinder(30.0, 20.0, 8, 1, false);
        const int off5 = static_cast<int>(cyl85.vertexCount());
        SubDCage top5 = SubDCage::makeCylinder(24.0, 20.0, 5, 1, false);
        for (const auto& p : top5.vertices()) cyl85.addVertex({-p.y(), p.x(), p.z() + 40.0}); // rotated 90 deg!
        for (const auto& f : top5.faces()) cyl85.addFace({f[0] + off5, f[1] + off5, f[2] + off5, f[3] + off5});
        std::vector<EdgePair> ring8, ring5;
        for (int i = 0; i < 8; ++i) ring8.push_back({8 + i, 8 + (i + 1) % 8});
        for (int i = 0; i < 5; ++i) ring5.push_back({off5 + i, off5 + (i + 1) % 5});
        const TopoOpResult brU = SubDTopologyOps::bridgeEdgeLoops(cyl85, ring8, ring5, bOpts);
        OpenSubdivEvaluator brEval;
        assert(brU.ok && cyl85.validate(st) && brEval.initialize(cyl85));

        // Delete creates a hole -> QuadFill fills 8-edge hole cleanly with 100% quads!
        SubDCage holeCage = SubDCage::makePlaneGrid(100.0, 100.0, 4, 4);
        assert(SubDTopologyOps::deleteSelection(holeCage, {{}, {}, {5, 6, 9, 10}}).ok && holeCage.faceCount() == 12ULL);
        const auto em = holeCage.buildEdgeMap();
        std::unordered_map<int, std::vector<int>> badj;
        for (const auto& kv : em) if (kv.second.incidentFaces.size() == 1ULL) {
            badj[kv.second.v0].push_back(kv.second.v1); badj[kv.second.v1].push_back(kv.second.v0);
        }
        std::unordered_set<int> vis; std::vector<int> holeLoop;
        for (const auto& kv : badj) {
            if (vis.count(kv.first)) continue;
            std::vector<int> loop; int cur = kv.first, prev = -1;
            while (cur >= 0 && vis.insert(cur).second) {
                loop.push_back(cur); int nxt = -1;
                for (int nb : badj[cur]) if (nb != prev && !vis.count(nb)) { nxt = nb; break; }
                prev = cur; cur = nxt;
            }
            if (loop.size() == 8ULL) { holeLoop = loop; break; }
        }
        assert(holeLoop.size() == 8ULL && SubDTopologyOps::quadFillHole(holeCage, holeLoop).ok);
        assert(holeCage.validate(st) && st.quadRatio >= 0.999 && st.faceCount == 16ULL);

        // SmartFill on 5-edge odd loop & Dissolve preserving faceBoundaryGroups + transactional rollback on failure!
        SubDCage oddCage = SubDCage::makePlaneGrid(60.0, 60.0, 2, 2);
        const int vMid = oddCage.addVertex({0.0, 35.0, 0.0});
        assert(SubDTopologyOps::smartFill(oddCage, {6, 7, 8, vMid}).ok);

        SubDCage dissCage = SubDCage::makePlaneGrid(60.0, 60.0, 2, 2);
        dissCage.setFaceBoundaryGroup(2, SubDCage::kRegionFlatPad);
        dissCage.setFaceBoundaryGroup(3, SubDCage::kRegionFlange);
        // Mixed valid+boundary dissolve MUST fail transactionally leaving cage intact!
        assert(!SubDTopologyOps::dissolveSelection(dissCage, {{}, {{1, 4}, {0, 1}}, {}}).ok);
        assert(dissCage.faceCount() == 4ULL && dissCage.faceBoundaryGroup(3) == SubDCage::kRegionFlange);
        // Dissolving (1,4) merges faces 0&1; faces 2&3 shift to 1&2 and MUST keep FlatPad & Flange!
        assert(SubDTopologyOps::dissolveSelection(dissCage, {{}, {{1, 4}}, {}}).ok);
        assert(dissCage.validate(st) && st.openEdgeCount == 8ULL && dissCage.faceCount() == 3ULL);
        assert(dissCage.faceBoundaryGroup(1) == SubDCage::kRegionFlatPad);
        assert(dissCage.faceBoundaryGroup(2) == SubDCage::kRegionFlange);

        // MergeVertices + SewBoundaryEdges + SubdivideSelection + FlipNormals
        SubDCage mCage = SubDCage::makePlaneGrid(40.0, 40.0, 2, 2);
        assert(SubDTopologyOps::mergeVertices(mCage, {0, 1}, MergeMode::Center).ok);
        assert(mCage.validate(st));

        SubDCage subCage = SubDCage::makePlaneGrid(60.0, 60.0, 3, 3);
        assert(SubDTopologyOps::subdivideSelection(subCage, {4}).ok);
        assert(subCage.validate(st) && st.nonManifoldEdgeCount == 0ULL && subCage.faceCount() > 9ULL);

        assert(SubDTopologyOps::flipNormals(subCage, {0}).ok);

        // QuadDrawAddQuad + non-manifold guard
        SubDCage qd;
        assert(SubDTopologyOps::quadDrawAddQuad(qd, {{{0,0,0},{20,0,0},{20,20,0},{0,20,0}}}, {0,0,1}).ok);
        assert(SubDTopologyOps::quadDrawAddQuad(qd, {{{20,0,0},{40,0,0},{40,20,0},{20,20,0}}}, {0,0,1}).ok);
        // Attempt to attach a 3rd face onto interior shared edge (20,0,0)-(20,20,0) -> MUST block!
        const TopoOpResult badQd = SubDTopologyOps::quadDrawAddQuad(
            qd, {{{20,0,0},{20,0,20},{20,20,20},{20,20,0}}}, {1,0,0});
        assert(!badQd.ok && badQd.diagnosticCode == "ERR_SUBD_SELF_INTERSECT");

        // Deterministic normal extrude (useExplicitDirection = false) MUST zero-init extrudeDir (no heap UB)
        for (int rep = 0; rep < 12; ++rep) {
            SubDCage extCage = SubDCage::makePlaneGrid(80.0, 80.0, 2, 2);
            ExtrudeOptions eOpts;
            eOpts.distanceMm = 15.0;
            eOpts.useExplicitDirection = false;
            const TopoOpResult er = SubDTopologyOps::extrudeFaces(extCage, {0}, eOpts);
            assert(er.ok && er.createdVertices.size() == 4ULL);
            for (int nv : er.createdVertices) {
                assert(std::abs(extCage.vertices()[static_cast<size_t>(nv)].z() - 15.0) < 1e-6);
            }
        }

        // WrapAroundCylinder along curved 3D spine
        std::vector<Eigen::Vector3d> spine;
        for (int i = 0; i <= 8; ++i) {
            const double t = static_cast<double>(i) / 8.0;
            spine.emplace_back(120.0 * t, 25.0 * std::sin(kPi * t), 10.0 * t);
        }
        SubDCage sleeve = SubDTopologyOps::wrapAroundCylinder(spine, 16.0, 8, 8, 12.0);
        assert(sleeve.validate(st) && st.quadRatio >= 0.999 && st.faceCount == 64ULL);
    }

    // 4. GB-SF-05 Flatten (SubDFlatPad <= 0.01 mm on control cage AND Catmull-Clark limit surface!)
    {
        SubDCage curved = SubDCage::makeCurvedOpenPatch(240.0, 240.0, 12, 12, 30.0);
        std::vector<int> padFaces = {5 * 12 + 5, 5 * 12 + 6, 6 * 12 + 5, 6 * 12 + 6};
        FlattenOptions fOpts;
        fOpts.mode = FlattenPlaneMode::BestFit;
        fOpts.tagAsSubDFlatPad = true;
        fOpts.includeOneRingForLimitFlatness = true;
        const FlattenResult fr = SubDTopologyOps::flattenToPlane(curved, padFaces, fOpts);
        assert(fr.ok);
        assert(fr.maxSignedDistBeforeMm > 0.2);
        assert(fr.maxSignedDistAfterMm <= 0.01);

        for (int fi : padFaces) {
            assert(SubDCage::unpackUserRegion(curved.faceBoundaryGroup(fi)) == SubDCage::kRegionFlatPad);
        }

        // Verify limit-surface flatness over ALL 4 pad faces <= 0.010 mm via OpenSubdivEvaluator!
        OpenSubdivEvaluator eval;
        std::string err;
        assert(eval.initialize(curved, {}, &err));
        double maxLimitDist = 0.0;
        for (int fi : padFaces) {
            for (double u : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                for (double v : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                    LimitSample ls;
                    assert(eval.evaluateBfrFace(fi, u, v, ls, false));
                    const double d = std::abs((ls.pos - fr.planeOrigin).dot(fr.planeNormal));
                    maxLimitDist = std::max(maxLimitDist, d);
                }
            }
        }
        std::cout << "  GB-SF-05 Flatten: before=" << fr.maxSignedDistBeforeMm
                  << " mm -> after=" << fr.maxSignedDistAfterMm
                  << " mm, limitMaxDist=" << maxLimitDist << " mm" << std::endl;
        assert(maxLimitDist <= 0.010);

        // PaintRelax smooths an interior spike without moving boundaries
        SubDCage rCage = SubDCage::makePlaneGrid(80.0, 80.0, 4, 4);
        const Eigen::Vector3d bdyBefore = rCage.vertices()[0];
        rCage.vertices()[12].x() += 8.0; // distort interior vertex (2,2)
        const double distBefore = std::abs(rCage.vertices()[12].x());
        assert(SubDTopologyOps::paintRelax(rCage, {0, 12}, 0.5, 3, true).ok);
        assert((rCage.vertices()[0] - bdyBefore).norm() <= 1e-12);
        assert(std::abs(rCage.vertices()[12].x()) < distBefore * 0.6);
    }

    // 5. GB-SF-NEG-03 (1-ring fold < 2 ms + non-local BVH self-intersection -> ERR_SUBD_SELF_INTERSECT)
    {
        SubDCage cage = SubDCage::makeCurvedOpenPatch(200.0, 150.0, 20, 15, 15.0);
        const std::vector<Eigen::Vector3d> prevV = cage.vertices();
        // Clean check -> 0 false positives
        const SelfIntersectionCheckResult cleanChk = SubDTopologyOps::checkSelfIntersection(cage, &prevV);
        assert(cleanChk.ok && cleanChk.invalidFaceIndices.empty() && cleanChk.diagnosticCode.empty());

        // (a) Pull 1 vertex across opposite edge -> 1-ring fold!
        const int targetV = 7 * 21 + 10;
        cage.vertices()[static_cast<size_t>(targetV)].x() += 25.0; // > 2.5x cell width -> flips neighbor quad
        const SelfIntersectionCheckResult foldChk = SubDTopologyOps::checkOneRingFold(cage, prevV, {targetV});
        std::cout << "  GB-SF-NEG-03 1-ring fold: ok=" << foldChk.ok
                  << " code=" << foldChk.diagnosticCode
                  << " invalidFaces=" << foldChk.invalidFaceIndices.size()
                  << " timeMs=" << foldChk.checkTimeMs << " ms" << std::endl;
        assert(!foldChk.ok);
        assert(foldChk.hasOneRingFold);
        assert(foldChk.diagnosticCode == "ERR_SUBD_SELF_INTERSECT");
        assert(!foldChk.invalidFaceIndices.empty());
        assert(foldChk.checkTimeMs < 2.0);

        // Restore -> error clears cleanly (0 false-positive!)
        cage.vertices() = prevV;
        const SelfIntersectionCheckResult restored = SubDTopologyOps::checkSelfIntersection(cage, &prevV);
        assert(restored.ok && restored.invalidFaceIndices.empty() && restored.diagnosticCode.empty());

        // (b) Non-local BVH self-intersection: U-channel with opposing walls where one patch stabs through the other
        SubDCage uWall = SubDCage::makePlaneGrid(120.0, 60.0, 12, 4);
        // Fold into a U-shape: i in [0..4] at z=0, i in [5..7] vertical at x=0, i in [8..12] overhead at z=30
        for (int j = 0; j <= 4; ++j) {
            for (int i = 0; i <= 12; ++i) {
                auto& p = uWall.vertices()[static_cast<size_t>(j * 13 + i)];
                const double y = p.y();
                if (i <= 4) p = { -10.0 * (4 - i), y, 0.0 };
                else if (i <= 7) p = { 0.0, y, 10.0 * (i - 4) };
                else p = { -10.0 * (i - 7), y, 30.0 };
            }
        }
        assert(SubDTopologyOps::checkSelfIntersection(uWall).ok);
        // Push an interior vertex of upper wall (i=10, j=2) straight down through z=0 lower wall (to z=-12)!
        uWall.vertices()[static_cast<size_t>(2 * 13 + 10)].z() = -12.0;
        const SelfIntersectionCheckResult nlChk = SubDTopologyOps::checkSelfIntersection(uWall);
        std::cout << "  GB-SF-NEG-03 BVH non-local: ok=" << nlChk.ok
                  << " nonLocal=" << nlChk.hasNonLocalSelfIntersect
                  << " code=" << nlChk.diagnosticCode
                  << " invalidFaces=" << nlChk.invalidFaceIndices.size() << std::endl;
        assert(!nlChk.ok);
        assert(nlChk.hasNonLocalSelfIntersect);
        assert(nlChk.diagnosticCode == "ERR_SUBD_SELF_INTERSECT");
        assert(nlChk.invalidFaceIndices.size() >= 2ULL);
    }

    // 6. SubDObjCodec round-trip & pure-quad validation
    {
        SubDCage orig = SubDCage::makeCurvedOpenPatch(100.0, 80.0, 4, 3, 12.0);
        std::string objText;
        const ObjCodecResult er = SubDObjCodec::exportQuadObjToString(orig, objText);
        assert(er.ok && !objText.empty());

        const ObjCodecResult ir = SubDObjCodec::importQuadObjFromString(objText);
        assert(ir.ok && ir.vertexCount == orig.vertexCount() && ir.faceCount == orig.faceCount());
        assert(ir.stats.quadRatio >= 0.999);
        double maxVErr = 0.0;
        for (size_t i = 0; i < orig.vertexCount(); ++i) {
            maxVErr = std::max(maxVErr, (orig.vertices()[i] - ir.cage.vertices()[i]).norm());
        }
        assert(maxVErr <= 1e-6);

        // Triangle OBJ must be rejected when requirePureQuad = true
        const std::string triObj = "v 0 0 0\nv 10 0 0\nv 0 10 0\nf 1 2 3\n";
        assert(!SubDObjCodec::importQuadObjFromString(triObj, {true, true}).ok);
    }

    std::cout << "  SubDTopologyOpsTest PASS!" << std::endl;
}

void runSubDReturnFlangeTest()
{
    std::cout << "=== SubDReturnFlangeTest (GB-SF-09 Flange) ===" << std::endl;
    // Master Shell 800 x 400 mm curved fairing, fold 20.0 mm return flange along 2 open borders
    SubDCage master = SubDCage::makeCurvedOpenPatch(800.0, 400.0, 16, 8, 45.0);
    const int stride = 17;
    std::vector<EdgePair> twoBorders;
    for (int i = 0; i < 16; ++i) {
        twoBorders.push_back({i, i + 1});                       // y = -200 border
        twoBorders.push_back({8 * stride + i, 8 * stride + i + 1}); // y = +200 border
    }

    ReturnFlangeOptions opts;
    opts.flangeWidthMm = 20.0;
    opts.foldAngleDeg = 90.0;
    opts.foldInward = true;
    opts.bendCreasePercent = 60.0; // sharpness = 6.0
    opts.depthSpans = 1;
    opts.tagAsSubDFlange = true;

    const TopoOpResult fr = SubDTopologyOps::buildReturnFlange(master, twoBorders, opts);
    assert(fr.ok);
    assert(fr.createdFaces.size() == 32ULL);

    CageTopologyStats st{};
    std::string err;
    assert(master.validate(st, &err));
    assert(st.quadRatio >= 0.999);
    assert(st.nonManifoldEdgeCount == 0ULL);

    // Check SubDFlange tag & fold edge crease = 6.0
    for (int fi : fr.createdFaces) {
        assert(SubDCage::unpackUserRegion(master.faceBoundaryGroup(fi)) == SubDCage::kRegionFlange);
    }
    for (const auto& ep : twoBorders) {
        assert(std::abs(master.edgeCrease(ep.first, ep.second) - 6.0) <= 1e-6);
        assert(master.edgeBoundaryTag(ep.first, ep.second) == SubDCage::kRegionFlange);
    }

    // Measure actual Return Flange width on evaluated Catmull-Clark limit surface (20.00 +/- 0.20 mm)
    OpenSubdivEvaluator eval;
    assert(eval.initialize(master, {}, &err));
    double minW = 1e9, maxW = 0.0, sumW = 0.0;
    for (int fi : fr.createdFaces) {
        // Measure distance across flange span along the fold->outer direction
        LimitSample s0, s1;
        assert(eval.evaluateBfrFace(fi, 0.5, 0.0, s0, false));
        assert(eval.evaluateBfrFace(fi, 0.5, 1.0, s1, false));
        const double w = (s1.pos - s0.pos).norm();
        minW = std::min(minW, w);
        maxW = std::max(maxW, w);
        sumW += w;
    }
    const double meanW = sumW / static_cast<double>(fr.createdFaces.size());
    std::cout << "  GB-SF-09 Return Flange: faces=" << fr.createdFaces.size()
              << " widthMin=" << minW << " mean=" << meanW << " max=" << maxW << " mm" << std::endl;
    assert(std::abs(meanW - 20.0) <= 0.20);
    assert(minW >= 19.6 && maxW <= 20.4);
    assert(SubDTopologyOps::checkSelfIntersection(master).ok);

    // Anti-fold concave corner check: tight concave U-border with flange width 25 mm
    SubDCage concave = SubDCage::makePlaneGrid(120.0, 120.0, 6, 6);
    // Curve the border into a tight concave bowl (radius ~12 mm)
    for (auto& p : concave.vertices()) {
        const double r = std::hypot(p.x(), p.y());
        p.z() = -0.025 * r * r; // concave upward bowl -> +Z normals converge inward!
    }
    std::vector<EdgePair> bdyLoop;
    const auto em = concave.buildEdgeMap();
    for (const auto& kv : em) {
        if (kv.second.incidentFaces.size() == 1ULL) bdyLoop.push_back({kv.second.v0, kv.second.v1});
    }
    ReturnFlangeOptions tightOpts = opts;
    tightOpts.flangeWidthMm = 25.0;
    tightOpts.foldInward = false; // fold toward +Z converging interior
    tightOpts.antiFoldClamp = true;
    const TopoOpResult frTight = SubDTopologyOps::buildReturnFlange(concave, bdyLoop, tightOpts);
    assert(frTight.ok && concave.validate(st));
    assert(SubDTopologyOps::checkSelfIntersection(concave).ok);

    // Draft-safe alignment check: 105-deg undercut inward fold MUST tilt to safe positive draft (>= +2 deg) & stay folded -Z!
    {
        SubDCage flat = SubDCage::makePlaneGrid(80.0, 80.0, 4, 4);
        std::vector<EdgePair> frontEdge = {{0, 1}, {1, 2}, {2, 3}, {3, 4}};
        ReturnFlangeOptions dsOpts = opts;
        dsOpts.foldAngleDeg = 105.0; // would be -15 deg undercut without draftSafeAlign!
        dsOpts.foldInward = true;
        dsOpts.draftSafeAlign = true;
        dsOpts.draftPullDir = Eigen::Vector3d::UnitZ();
        const TopoOpResult dsr = SubDTopologyOps::buildReturnFlange(flat, frontEdge, dsOpts);
        assert(dsr.ok && flat.validate(st));
        for (int fi : dsr.createdFaces) {
            const auto& fv = flat.faces()[static_cast<size_t>(fi)];
            const Eigen::Vector3d nF = (flat.vertices()[static_cast<size_t>(fv[1])] - flat.vertices()[static_cast<size_t>(fv[0])])
                .cross(flat.vertices()[static_cast<size_t>(fv[2])] - flat.vertices()[static_cast<size_t>(fv[0])]).normalized();
            const double draftDeg = std::asin(std::clamp(nF.dot(Eigen::Vector3d::UnitZ()), -1.0, 1.0)) * kRadToDeg;
            assert(draftDeg >= 2.0); // Safe green draft!
        }
        // Flange must still extend downward (-Z), not flip upward!
        double minNewZ = 1e9;
        for (int vi : dsr.createdVertices) minNewZ = std::min(minNewZ, flat.vertices()[static_cast<size_t>(vi)].z());
        assert(minNewZ < -15.0);
    }

    // Interior edges MUST be rejected
    SubDCage plain = SubDCage::makePlaneGrid(60.0, 60.0, 2, 2);
    assert(!SubDTopologyOps::buildReturnFlange(plain, {{1, 4}}, opts).ok);

    std::cout << "  SubDReturnFlangeTest PASS!" << std::endl;
}

void runSubDCreaseDartTest()
{
    std::cout << "=== SubDCreaseDartTest (GB-SF-03 Auto-Fade Dart Tips) ===" << std::endl;
    // 10x10 curved open shell (200x200 mm, bulge 25 mm), 5-edge interior crease chain (both tips interior RULE_DART)
    SubDCage cageFade = SubDCage::makeCurvedOpenPatch(200.0, 200.0, 10, 10, 25.0);
    const int stride = 11;
    std::vector<EdgePair> chain5;
    for (int k = 0; k < 5; ++k) {
        chain5.push_back({5 * stride + (2 + k), 5 * stride + (3 + k)});
    }

    // Counter-test WITHOUT auto-fade
    SubDCage cageRaw = cageFade;
    assert(SubDTopologyOps::paintCrease(cageRaw, chain5, 100.0, false).ok);
    for (const auto& ep : chain5) {
        assert(std::abs(cageRaw.edgeCrease(ep.first, ep.second) - 10.0) <= 1e-6);
    }

    // WITH Auto-Fade Dart Tips (10 -> 3 -> 1 -> 0)
    const TopoOpResult fadeRes = SubDTopologyOps::paintCrease(cageFade, chain5, 100.0, true);
    assert(fadeRes.ok);
    assert(fadeRes.fadedDartTipCount == 2);
    assert(std::abs(cageFade.edgeCrease(chain5[0].first, chain5[0].second) - 1.0) <= 1e-6);
    assert(std::abs(cageFade.edgeCrease(chain5[1].first, chain5[1].second) - 3.0) <= 1e-6);
    assert(std::abs(cageFade.edgeCrease(chain5[2].first, chain5[2].second) - 10.0) <= 1e-6);
    assert(std::abs(cageFade.edgeCrease(chain5[3].first, chain5[3].second) - 3.0) <= 1e-6);
    assert(std::abs(cageFade.edgeCrease(chain5[4].first, chain5[4].second) - 1.0) <= 1e-6);

    // Measure normal kink across the dart tip (faces on either side of edge just before tip vs tip edge)
    // Lift the ridge slightly so the crease has clear geometric dihedral
    for (int k = 0; k <= 5; ++k) {
        cageRaw.vertices()[static_cast<size_t>(5 * stride + (2 + k))].z() += 14.0;
        cageFade.vertices()[static_cast<size_t>(5 * stride + (2 + k))].z() += 14.0;
    }
    auto measureTipNormalJumpDeg = [&](const SubDCage& c) -> double {
        OpenSubdivEvaluator ev;
        std::string err;
        assert(ev.initialize(c, {}, &err));
        // Face below tip edge chain5[0]: row 4, col 2 -> faceIdx = 4*10 + 2
        // Face above tip edge chain5[0]: row 5, col 2 -> faceIdx = 5*10 + 2
        LimitSample lo, hi;
        assert(ev.evaluateBfrFace(4 * 10 + 2, 0.15, 0.999, lo, false));
        assert(ev.evaluateBfrFace(5 * 10 + 2, 0.15, 0.001, hi, false));
        const double d = std::clamp(lo.normal.normalized().dot(hi.normal.normalized()), -1.0, 1.0);
        return std::acos(d) * kRadToDeg;
    };

    const double rawJumpDeg = measureTipNormalJumpDeg(cageRaw);
    const double fadedJumpDeg = measureTipNormalJumpDeg(cageFade);
    std::cout << "  GB-SF-03 Dart tip normal jump: unfaded=" << rawJumpDeg
              << " deg vs auto-faded=" << fadedJumpDeg << " deg" << std::endl;
    assert(rawJumpDeg > 5.0);      // Counter-test proves hard dart creates sharp kink!
    assert(fadedJumpDeg < 1.5);    // Auto-Fade eliminates the kink (<= 1.5 deg)!

    // Boundary-end preservation: chain touching left open boundary (col 0..4) keeps col 0 edge at 10.0!
    SubDCage cageBdy = SubDCage::makeCurvedOpenPatch(200.0, 200.0, 10, 10, 25.0);
    std::vector<EdgePair> bdyChain;
    for (int k = 0; k < 5; ++k) {
        bdyChain.push_back({5 * stride + k, 5 * stride + (k + 1)});
    }
    const TopoOpResult bdyFade = SubDTopologyOps::paintCrease(cageBdy, bdyChain, 100.0, true);
    assert(bdyFade.ok && bdyFade.fadedDartTipCount == 1); // Only interior tip faded!
    assert(std::abs(cageBdy.edgeCrease(bdyChain[0].first, bdyChain[0].second) - 10.0) <= 1e-6); // Boundary end preserved!
    assert(std::abs(cageBdy.edgeCrease(bdyChain[1].first, bdyChain[1].second) - 10.0) <= 1e-6);
    assert(std::abs(cageBdy.edgeCrease(bdyChain[3].first, bdyChain[3].second) - 3.0) <= 1e-6);
    assert(std::abs(cageBdy.edgeCrease(bdyChain[4].first, bdyChain[4].second) - 1.0) <= 1e-6);

    std::cout << "  SubDCreaseDartTest PASS!" << std::endl;
}

} // namespace

int main(int argc, char** argv)
{
    std::string mode = (argc > 1) ? std::string(argv[1]) : std::string("--all");
    if (mode == "--topo") {
        runSubDTopologyOpsTest();
    } else if (mode == "--flange") {
        runSubDReturnFlangeTest();
    } else if (mode == "--crease") {
        runSubDCreaseDartTest();
    } else {
        runSubDTopologyOpsTest();
        runSubDReturnFlangeTest();
        runSubDCreaseDartTest();
    }
    return 0;
}
