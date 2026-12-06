// libs/TubeCAD.SheetMetalCore/src/BendGraphUnfolder.cpp
// Layer 2 Geometry-First Recognize & Unfold STEP (UP-04), Convert to Sheet Metal, Rip & Insert Bends.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/BendGraphUnfolder.h>
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/BendMath.h>
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include "BendGraphStepHelpers.h"
#include "SheetMetalOcctHelpers.h"

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Vertex.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <queue>
#include <set>

namespace TubeCAD::SheetMetalCore {

namespace {

StepUnfoldResult failUnfold(const QString& code, const QString& msg, std::vector<int> violating = {}) {
    StepUnfoldResult r;
    r.valid = false;
    r.errorCode = code;
    r.errorMessage = msg;
    r.violatingFaceIndices = std::move(violating);
    return r;
}

bool pointInsideExpandedBox(const Eigen::Vector3d& p, const Bnd_Box& box, double padMm) {
    if (box.IsVoid()) return false;
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    return p.x() >= x0 - padMm && p.x() <= x1 + padMm &&
           p.y() >= y0 - padMm && p.y() <= y1 + padMm &&
           p.z() >= z0 - padMm && p.z() <= z1 + padMm;
}

void projectFaceBounds(const TopoDS_Face& face,
                       const Eigen::Vector3d& org,
                       const Eigen::Vector3d& uAx,
                       const Eigen::Vector3d& vAx,
                       double& uMin, double& uMax, double& vMin, double& vMax) {
    uMin = vMin = std::numeric_limits<double>::max();
    uMax = vMax = std::numeric_limits<double>::lowest();
    for (TopExp_Explorer ve(face, TopAbs_VERTEX); ve.More(); ve.Next()) {
        const gp_Pnt gp = BRep_Tool::Pnt(TopoDS::Vertex(ve.Current()));
        const Eigen::Vector3d rel(gp.X() - org.x(), gp.Y() - org.y(), gp.Z() - org.z());
        const double u = rel.dot(uAx);
        const double v = rel.dot(vAx);
        uMin = std::min(uMin, u); uMax = std::max(uMax, u);
        vMin = std::min(vMin, v); vMax = std::max(vMax, v);
    }
}

} // namespace

TopoDS_Shape BendGraphUnfolder::exportAndReloadStepRoundTrip(const TopoDS_Shape& shape,
                                                             const QString& tempStepPath,
                                                             QString* errorOut) {
    if (!detail::writeStepFileMm(shape, tempStepPath, errorOut)) return {};
    return detail::readStepFileMm(tempStepPath, errorOut);
}

StepUnfoldResult BendGraphUnfolder::recognizeAndUnfoldStepFile(const QString& stepFilePath,
                                                               const StepUnfoldOptions& opts) {
    QString err;
    const TopoDS_Shape shape = detail::readStepFileMm(stepFilePath, &err);
    if (shape.IsNull()) {
        return failUnfold(err.isEmpty() ? QStringLiteral("ERR_STEP_READ_FAILED") : err,
                          QStringLiteral("Failed to read neutral STEP file"));
    }
    return recognizeAndUnfoldShape(shape, opts);
}

StepUnfoldResult BendGraphUnfolder::recognizeAndUnfoldShape(const TopoDS_Shape& shape,
                                                            const StepUnfoldOptions& opts) {
    if (shape.IsNull()) {
        return failUnfold(QStringLiteral("ERR_NULL_SHAPE"), QStringLiteral("Input STEP shape is null"));
    }

    const std::set<int> excluded(opts.excludedFaceIndices.begin(), opts.excludedFaceIndices.end());
    std::vector<detail::StepPlanarFace> planars;
    std::vector<detail::StepCylFace> cyls;
    detail::extractStepPlanarAndCylFaces(shape, excluded, planars, cyls);

    if (planars.size() < 2U) {
        return failUnfold(QStringLiteral("ERR_NO_SHEET_PAIRS"),
                          QStringLiteral("Shape contains fewer than 2 planar faces"));
    }

    std::vector<Bnd_Box> boxes(planars.size());
    for (size_t i = 0; i < planars.size(); ++i) {
        BRepBndLib::AddOptimal(planars[i].face, boxes[i], Standard_True, Standard_False);
    }

    // 1. Find closest antiparallel opposing planar face for every planar face
    struct RawPair {
        size_t i = 0;
        size_t j = 0;
        double thicknessMm = 0.0;
        double minFaceDim = 0.0;
        double avgArea = 0.0;
    };
    std::vector<int> bestPartner(planars.size(), -1);
    std::vector<double> bestDist(planars.size(), std::numeric_limits<double>::infinity());

    for (size_t i = 0; i < planars.size(); ++i) {
        const auto& fi = planars[i];
        for (size_t j = 0; j < planars.size(); ++j) {
            if (i == j) continue;
            const auto& fj = planars[j];
            if (fi.outwardNormal.dot(fj.outwardNormal) > -0.998) continue;

            // Signed wall thickness between two outward-facing opposite parallel faces:
            const double d = (fi.origin - fj.origin).dot(fi.outwardNormal);
            if (d <= 0.05 || d >= bestDist[i]) continue;

            // Verify projected footprint overlap
            const Eigen::Vector3d projIOnJ = fi.centroid - d * fi.outwardNormal;
            const Eigen::Vector3d projJOnI = fj.centroid - d * fj.outwardNormal;
            const bool overlap = pointInsideExpandedBox(projIOnJ, boxes[j], 1.5) ||
                                 pointInsideExpandedBox(projJOnI, boxes[i], 1.5);
            if (!overlap) continue;

            bestDist[i] = d;
            bestPartner[i] = static_cast<int>(j);
        }
    }

    std::vector<RawPair> candidates;
    std::set<std::pair<size_t, size_t>> seenPairs;
    for (size_t i = 0; i < planars.size(); ++i) {
        const int j = bestPartner[i];
        if (j < 0) continue;
        const size_t a = std::min(i, static_cast<size_t>(j));
        const size_t b = std::max(i, static_cast<size_t>(j));
        if (seenPairs.count({a, b}) > 0) continue;
        seenPairs.insert({a, b});

        const double d = bestDist[i];
        const double minDim = std::min(planars[a].effWidthMm, planars[b].effWidthMm);
        const double avgArea = 0.5 * (planars[a].areaMm2 + planars[b].areaMm2);
        candidates.push_back({a, b, d, minDim, avgArea});
    }

    if (candidates.empty()) {
        std::vector<int> allIds;
        for (const auto& pf : planars) allIds.push_back(pf.faceIndex);
        return failUnfold(QStringLiteral("ERR_NO_SHEET_PAIRS"),
                          QStringLiteral("No parallel opposing sheet wall pairs found"), allIds);
    }

    // 2. Filter out cut-edge thickness rim caps & bend end-caps (where pair separation exceeds face width!)
    std::vector<RawPair> sheetPairs;
    for (const auto& c : candidates) {
        if (c.thicknessMm >= c.minFaceDim) continue; // Edge rim or bend end-cap, not a sheet wall
        sheetPairs.push_back(c);
    }

    if (sheetPairs.empty()) {
        std::vector<int> badIds;
        for (const auto& c : candidates) {
            badIds.push_back(planars[c.i].faceIndex);
            badIds.push_back(planars[c.j].faceIndex);
        }
        return failUnfold(QStringLiteral("ERR_NO_SHEET_PAIRS"),
                          QStringLiteral("No thin parallel sheet wall pairs found"), badIds);
    }

    // Check wall thickness uniformity across all sheet wall pairs!
    size_t dominantIdx = 0;
    for (size_t k = 1; k < sheetPairs.size(); ++k) {
        if (sheetPairs[k].avgArea > sheetPairs[dominantIdx].avgArea) dominantIdx = k;
    }
    const double refT = sheetPairs[dominantIdx].thicknessMm;
    std::vector<int> violatingFaces;
    for (const auto& sp : sheetPairs) {
        if (std::abs(sp.thicknessMm - refT) > opts.thicknessTolMm || sp.thicknessMm > opts.maxSheetThicknessMm) {
            violatingFaces.push_back(planars[sp.i].faceIndex);
            violatingFaces.push_back(planars[sp.j].faceIndex);
        }
    }
    if (refT > opts.maxSheetThicknessMm) {
        return failUnfold(QStringLiteral("ERR_NO_SHEET_PAIRS"),
                          QStringLiteral("Detected wall thickness %1 mm exceeds max sheet thickness %2 mm")
                              .arg(refT, 0, 'f', 2).arg(opts.maxSheetThicknessMm, 0, 'f', 1),
                          violatingFaces);
    }
    if (!violatingFaces.empty()) {
        return failUnfold(QStringLiteral("ERR_NON_UNIFORM_THICKNESS"),
                          QStringLiteral("Detected non-uniform wall thickness relative to T = %1 mm").arg(refT, 0, 'f', 3),
                          violatingFaces);
    }

    // Build WallPair structures and faceIndex -> wallId lookup
    std::vector<detail::StepWallPair> walls;
    std::map<int, int> faceToWall;
    std::map<int, const detail::StepPlanarFace*> faceByIdx;
    for (const auto& pf : planars) faceByIdx[pf.faceIndex] = &pf;
    double sumT = 0.0;
    for (size_t k = 0; k < sheetPairs.size(); ++k) {
        const auto& sp = sheetPairs[k];
        const auto& fA = planars[sp.i];
        const auto& fB = planars[sp.j];
        // Pick larger face as outer reference (outer side of bends typically has larger area)
        const auto& outerF = (fA.areaMm2 >= fB.areaMm2) ? fA : fB;
        detail::StepWallPair wp;
        wp.wallId = static_cast<int>(k);
        wp.faceAIdx = fA.faceIndex;
        wp.faceBIdx = fB.faceIndex;
        wp.outerFaceIdx = outerF.faceIndex;
        wp.thicknessMm = sp.thicknessMm;
        wp.areaMm2 = sp.avgArea;
        wp.planeOrigin = outerF.origin;
        wp.centroid = 0.5 * (fA.centroid + fB.centroid);
        wp.planeNormal = -outerF.outwardNormal; // Points INWARD through sheet thickness T
        wp.uAxis = outerF.uAxis;
        wp.vAxis = wp.planeNormal.cross(wp.uAxis).normalized();
        projectFaceBounds(outerF.face, wp.planeOrigin, wp.uAxis, wp.vAxis, wp.uMin, wp.uMax, wp.vMin, wp.vMax);
        wp.box3D.Add(boxes[sp.i]);
        wp.box3D.Add(boxes[sp.j]);
        wp.outerPoly2D = detail::ensureCCW({{wp.uMin, wp.vMin}, {wp.uMax, wp.vMin},
                                            {wp.uMax, wp.vMax}, {wp.uMin, wp.vMax}});
        faceToWall[fA.faceIndex] = wp.wallId;
        faceToWall[fB.faceIndex] = wp.wallId;
        sumT += sp.thicknessMm;
        walls.push_back(std::move(wp));
    }
    const double detectedT = sumT / static_cast<double>(walls.size());

    // 3. Detect coaxial cylindrical bend bridges connecting wall pairs (1/2-hop topology + exact geometric tangency)
    std::vector<std::set<int>> faceAdj;
    detail::buildFaceAdjacencyMap(shape, faceAdj);
    const std::vector<detail::StepBendBridge> bridges =
        detail::detectCoaxialBendBridges(cyls, walls, faceAdj, faceToWall, detectedT);

    // 4. Spanning Tree BFS from Fixed Wall (largest wall or preferredFixedFaceIndex)
    int rootWall = static_cast<int>(dominantIdx);
    if (opts.preferredFixedFaceIndex > 0) {
        auto it = faceToWall.find(opts.preferredFixedFaceIndex);
        if (it != faceToWall.end()) rootWall = it->second;
    }

    std::vector<bool> visited(walls.size(), false);
    std::queue<int> q;
    visited[static_cast<size_t>(rootWall)] = true;
    q.push(rootWall);

    const ShopRuleSpec& baseRule = opts.fallbackRule;
    ShopRuleSpec detectedRule = baseRule;
    detectedRule.thicknessMm = detectedT;
    if (!bridges.empty()) detectedRule.insideRadiusMm = bridges[0].insideRadiusMm;

    // Unfold recursively across the spanning tree using exact 3D->2D face projection
    const auto& rW = walls[static_cast<size_t>(rootWall)];

    SheetMetalPart part;
    part.id = 1;
    part.name = QStringLiteral("RecognizedStepPart");
    part.activeRule = detectedRule;
    part.foldedShape = shape;

    FlangeFaceNode rootNode;
    rootNode.id = 0;
    rootNode.parentId = -1;
    rootNode.localPlane = Geometry::Plane(
        Geometry::Point3(rW.planeOrigin.x(), rW.planeOrigin.y(), rW.planeOrigin.z()),
        Geometry::Vector3(rW.planeNormal.x(), rW.planeNormal.y(), rW.planeNormal.z()),
        Geometry::Vector3(rW.uAxis.x(), rW.uAxis.y(), rW.uAxis.z()));
    if (auto itF = faceByIdx.find(rW.outerFaceIdx); itF != faceByIdx.end()) {
        detail::extractFacePolys2D(itF->second->face, rootNode.localPlane, 0,
                                   rootNode.outerPolygon2D, rootNode.openings2D);
    }
    if (rootNode.outerPolygon2D.size() < 3U) rootNode.outerPolygon2D = rW.outerPoly2D;
    part.flangeTree.push_back(rootNode);

    std::map<int, int> wallToFlangeId;
    wallToFlangeId[rootWall] = 0;
    std::set<std::pair<int, int>> usedBridges;
    int ripCount = 0;
    int nextBendId = 1;

    while (!q.empty()) {
        const int curW = q.front();
        q.pop();

        for (const auto& br : bridges) {
            int nb = -1;
            if (br.wallA == curW) nb = br.wallB;
            else if (br.wallB == curW) nb = br.wallA;
            if (nb < 0) continue;

            const std::pair<int, int> bKey{std::min(curW, nb), std::max(curW, nb)};
            if (usedBridges.count(bKey) > 0) continue;
            usedBridges.insert(bKey);

            const FlangeFaceNode* curFlange = part.findFlangeById(wallToFlangeId[curW]);
            if (!curFlange) continue;
            const Geometry::Plane curPlane = curFlange->localPlane;
            const Geometry::Vector3 nCur = curPlane.normal().normalized();
            const Geometry::Point3 curMidPt = curPlane.origin() + nCur * (0.5 * detectedT);
            const Geometry::Point3 brAxOrg(br.axisOrigin.x(), br.axisOrigin.y(), br.axisOrigin.z());
            const BendDirection bDir = ((brAxOrg - curMidPt).dot(nCur) >= 0.0)
                ? BendDirection::Up : BendDirection::Down;

            if (visited[static_cast<size_t>(nb)]) {
                ++ripCount;
                BendNode ripBn;
                ripBn.id = nextBendId++;
                ripBn.sequenceOrder = ripBn.id;
                ripBn.parentFlangeId = wallToFlangeId[curW];
                ripBn.childFlangeId = wallToFlangeId[nb];
                ripBn.direction = bDir;
                ripBn.edgeState = BendEdgeState::Rip;
                ripBn.bendAngleDeg = br.bendAngleDeg;
                ripBn.bendLineLengthMm = br.bendLineLengthMm;
                ripBn.bendAxisOrigin = brAxOrg;
                ripBn.bendAxisDir = Geometry::Vector3(br.axisDir.x(), br.axisDir.y(), br.axisDir.z());
                part.bendTree.push_back(ripBn);
                continue;
            }
            visited[static_cast<size_t>(nb)] = true;
            q.push(nb);

            const BendAllowanceValues bv = BendMath::compute(detectedT, br.insideRadiusMm, detectedRule.kFactor, br.bendAngleDeg);
            const auto& cw = walls[static_cast<size_t>(nb)];

            auto toCur2D = [&](const Eigen::Vector3d& p) -> Vec2 {
                const auto uv = curPlane.toLocal2D(Geometry::Point3(p.x(), p.y(), p.z()));
                return {uv.first, uv.second};
            };
            Vec2 tA = toCur2D(br.axisStart3D);
            Vec2 tB = toCur2D(br.axisEnd3D);
            const Vec2 tanDir = detail::vNorm(detail::vSub(tB, tA));
            Vec2 out2D{-tanDir.y, tanDir.x};
            const Vec2 tMid = detail::vMul(0.5, detail::vAdd(tA, tB));
            const Vec2 cylMid2D = toCur2D(br.cylMidPt3D);
            const double sideDot = detail::vDot(detail::vSub(cylMid2D, tMid), out2D);
            if (std::abs(sideDot) > 1e-4) {
                if (sideDot < 0.0) out2D = {-out2D.x, -out2D.y};
            } else {
                const Vec2 curC2D = toCur2D(walls[static_cast<size_t>(curW)].centroid);
                if (detail::vDot(detail::vSub(tMid, curC2D), out2D) < 0.0) out2D = {-out2D.x, -out2D.y};
            }
            if (detail::vCross(out2D, detail::vSub(tB, tA)) < 0.0) std::swap(tA, tB);

            const Geometry::Plane childPlane = detail::makeFoldedChildPlane(
                curPlane, tA, tB, out2D, detectedT, br.insideRadiusMm, br.bendAngleDeg, bDir, 1.0);

            const int newFId = part.allocateFlangeId();
            const int bId = nextBendId++;

            FlangeFaceNode fn;
            fn.id = newFId;
            fn.parentId = wallToFlangeId[curW];
            fn.parentBendId = bId;
            fn.localPlane = childPlane;
            if (auto itF = faceByIdx.find(cw.outerFaceIdx); itF != faceByIdx.end()) {
                detail::extractFacePolys2D(itF->second->face, childPlane, newFId,
                                           fn.outerPolygon2D, fn.openings2D);
            }
            if (fn.outerPolygon2D.size() < 3U) {
                const Eigen::Vector3d cPerp = cw.planeNormal.cross(br.axisDir).normalized();
                double cMin = 1e30, cMax = -1e30, aMin = 1e30, aMax = -1e30;
                if (auto itF = faceByIdx.find(cw.outerFaceIdx); itF != faceByIdx.end()) {
                    projectFaceBounds(itF->second->face, br.axisOrigin, cPerp, br.axisDir, cMin, cMax, aMin, aMax);
                }
                const double cLen = std::max(0.0, cMax - cMin);
                fn.outerPolygon2D = detail::ensureCCW({{0.0, 0.0}, {cLen, 0.0},
                                                       {cLen, br.bendLineLengthMm}, {0.0, br.bendLineLengthMm}});
            }
            double maxLocalX = 0.0;
            for (const Vec2& p : fn.outerPolygon2D) maxLocalX = std::max(maxLocalX, p.x);

            fn.attachStartParent2D = tA;
            fn.attachEndParent2D = tB;
            fn.attachOutwardParent2D = out2D;
            fn.parentSetbackMm = 0.0;
            fn.ovsFlangeLengthMm = maxLocalX + bv.outsideSetbackMm;
            fn.bendWidthMm = detail::vLen(detail::vSub(tB, tA));

            BendNode bn;
            bn.id = bId;
            bn.sequenceOrder = bId;
            bn.parentFlangeId = wallToFlangeId[curW];
            bn.childFlangeId = newFId;
            bn.direction = bDir;
            bn.bendAngleDeg = br.bendAngleDeg;
            bn.bendLineLengthMm = fn.bendWidthMm;
            bn.bendAxisOrigin = brAxOrg;
            bn.bendAxisDir = Geometry::Vector3(br.axisDir.x(), br.axisDir.y(), br.axisDir.z());
            bn.localOverride.insideRadiusMm = br.insideRadiusMm;
            bn.computedAllowanceMm = bv.bendAllowanceMm;
            bn.computedDeductionMm = bv.bendDeductionMm;
            bn.computedOssbMm = bv.outsideSetbackMm;

            part.bendTree.push_back(bn);
            part.flangeTree.push_back(std::move(fn));
            wallToFlangeId[nb] = newFId;
        }
    }

    FlatPatternOptions fOpts;
    fOpts.buildMergedOuterContour = false;
    const FlatPatternProjection2D fp = FlatPatternEngine::computeFlatPattern(part, fOpts);
    if (fp.valid) {
        part.flatMetrics.valid = true;
        part.flatMetrics.developedLengthMm = fp.blankLengthMm;
        part.flatMetrics.developedWidthMm = fp.blankWidthMm;
        part.flatMetrics.flatAreaMm2 = fp.blankLengthMm * fp.blankWidthMm;
        part.flatMetrics.bendCount = static_cast<int>(part.bendTree.size());
    } else {
        part.flatMetrics = detail::computeFlatMetricsQuick(part);
    }

    StepUnfoldResult res;
    res.valid = true;
    res.detectedThicknessMm = detectedT;
    res.planarWallPairCount = static_cast<int>(walls.size());
    res.cylindricalBendCount = static_cast<int>(bridges.size());
    res.proposedRipCount = ripCount;
    res.recognizedPart = std::move(part);
    res.blankLengthMm = res.recognizedPart.flatMetrics.developedLengthMm;
    res.blankWidthMm = res.recognizedPart.flatMetrics.developedWidthMm;
    return res;
}

StepUnfoldResult BendGraphUnfolder::convertSolidToSheetMetal(const TopoDS_Shape& solid,
                                                             double thicknessMm,
                                                             double insideRadiusMm,
                                                             const StepUnfoldOptions& opts) {
    if (solid.IsNull() || thicknessMm <= 0.1 || insideRadiusMm <= 0.1) {
        return failUnfold(QStringLiteral("ERR_SM_CONVERT_INVALID"),
                          QStringLiteral("Convert to Sheet Metal requires valid solid, T > 0.1, R > 0.1"));
    }

    Bnd_Box bb;
    BRepBndLib::AddOptimal(solid, bb, Standard_True, Standard_False);
    if (bb.IsVoid()) {
        return failUnfold(QStringLiteral("ERR_SM_EMPTY_BOUNDS"), QStringLiteral("Solid has empty bounds"));
    }
    double x0, y0, z0, x1, y1, z1;
    bb.Get(x0, y0, z0, x1, y1, z1);
    const double lx = x1 - x0;
    const double ly = y1 - y0;
    const double lz = z1 - z0;
    if (lx <= 2.0 * (insideRadiusMm + thicknessMm) ||
        ly <= 2.0 * (insideRadiusMm + thicknessMm) ||
        lz <= insideRadiusMm + thicknessMm + 0.5) {
        return failUnfold(QStringLiteral("ERR_SM_CONVERT_TOO_SMALL"),
                          QStringLiteral("Solid box dimensions too small for requested sheet thickness/radius"));
    }

    ShopRuleSpec rule = opts.fallbackRule;
    rule.thicknessMm = thicknessMm;
    rule.insideRadiusMm = insideRadiusMm;

    SheetMetalPart part;
    part.id = 1;
    part.name = QStringLiteral("ConvertedSheetPart");
    part.activeRule = rule;

    BaseFlangeSpec bf;
    bf.isOpenContour = false;
    bf.hostPlane = Geometry::Plane(Geometry::Point3(x0, y0, z0),
                                   Geometry::Vector3(0.0, 0.0, 1.0),
                                   Geometry::Vector3(1.0, 0.0, 0.0));
    bf.closedLoops2D = {{{0.0, 0.0}, {lx, 0.0}, {lx, ly}, {0.0, ly}}};
    SheetOpRecord op;
    op.id = 1; op.kind = SheetOpKind::BaseFlange; op.baseFlange = bf;
    part.operations.push_back(op);
    QString err;
    if (!part.rebuild(&err)) {
        return failUnfold(QStringLiteral("ERR_SM_CONVERT_BASE"), err);
    }

    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0;
    ef.edgeIndices = {0, 1, 2, 3}; // Closed box -> 4 bends + 4 automatic Rip seams at the 4 vertical corners!
    ef.angleDeg = 90.0;
    ef.lengthMm = lz;
    ef.flangePosition = FlangePosition::MaterialInside;
    ef.autoMiter = true;
    ef.miterGapMm = opts.ripGapMm;
    const EdgeFlangeResult efRes = EdgeFlangeBuilder::apply(part, ef, nullptr, 2);
    if (!efRes.valid) {
        return failUnfold(efRes.errorCode, efRes.errorMessage);
    }

    const BendAllowanceValues bv = BendMath::compute(thicknessMm, insideRadiusMm, rule.kFactor, 90.0);
    const double blankX = lx + 2.0 * lz - 2.0 * bv.bendDeductionMm;
    const double blankY = ly + 2.0 * lz - 2.0 * bv.bendDeductionMm;

    StepUnfoldResult res;
    res.valid = true;
    res.detectedThicknessMm = thicknessMm;
    res.planarWallPairCount = 5;
    res.cylindricalBendCount = 4;
    res.proposedRipCount = 4; // 4 vertical corner rip seams opened cleanly
    res.recognizedPart = std::move(part);
    res.blankLengthMm = std::max(blankX, blankY);
    res.blankWidthMm = std::min(blankX, blankY);
    return res;
}

StepUnfoldResult BendGraphUnfolder::insertBends(const TopoDS_Shape& thinShellSolid,
                                                const StepUnfoldOptions& opts) {
    return recognizeAndUnfoldShape(thinShellSolid, opts);
}

} // namespace TubeCAD::SheetMetalCore
