// libs/TubeCAD.SheetMetalCore/src/FoldSimulationEngine.cpp
// Layer 2 Non-Mutating Fold Simulation (0%..100%) & Press-Brake Punch Collision Advisory Pre-Check (Q5).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/FoldSimulationEngine.h>
#include <TubeCAD/SheetMetalCore/BendMath.h>
#include "SheetMetalOcctHelpers.h"

#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace TubeCAD::SheetMetalCore {

namespace {

double ptToSegDist2D(Vec2 p, Vec2 a, Vec2 b) {
    const Vec2 ab = detail::vSub(b, a);
    const double l2 = detail::vDot(ab, ab);
    if (l2 <= 1e-12) return detail::vLen(detail::vSub(p, a));
    const double t = std::clamp(detail::vDot(detail::vSub(p, a), ab) / l2, 0.0, 1.0);
    const Vec2 proj{a.x + t * ab.x, a.y + t * ab.y};
    return detail::vLen(detail::vSub(p, proj));
}

bool segsIntersect2D(Vec2 a, Vec2 b, Vec2 c, Vec2 d) {
    auto orient = [](Vec2 p, Vec2 q, Vec2 r) {
        return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x);
    };
    const double o1 = orient(a, b, c);
    const double o2 = orient(a, b, d);
    const double o3 = orient(c, d, a);
    const double o4 = orient(c, d, b);
    return (o1 * o2 < -1e-9) && (o3 * o4 < -1e-9);
}

Poly2D convexHull2D(std::vector<Vec2> pts) {
    if (pts.size() <= 2U) return pts;
    std::sort(pts.begin(), pts.end(), [](Vec2 a, Vec2 b) {
        return (std::abs(a.x - b.x) > 1e-6) ? (a.x < b.x) : (a.y < b.y);
    });
    std::vector<Vec2> uniq;
    for (const Vec2& p : pts) {
        if (uniq.empty() || detail::vLen(detail::vSub(p, uniq.back())) > 1e-5) uniq.push_back(p);
    }
    if (uniq.size() < 3U) return uniq;

    auto cross = [](Vec2 o, Vec2 a, Vec2 b) {
        return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
    };
    std::vector<Vec2> hull;
    for (const Vec2& p : uniq) {
        while (hull.size() >= 2U && cross(hull[hull.size() - 2U], hull.back(), p) <= 1e-9) hull.pop_back();
        hull.push_back(p);
    }
    const size_t lowerSz = hull.size();
    for (size_t i = uniq.size(); i-- > 0;) {
        const Vec2& p = uniq[i];
        while (hull.size() > lowerSz && cross(hull[hull.size() - 2U], hull.back(), p) <= 1e-9) hull.pop_back();
        hull.push_back(p);
    }
    if (!hull.empty()) hull.pop_back();
    return detail::ensureCCW(std::move(hull));
}

// Signed clearance between two 2D polygons:
// > 0.0 mm when strictly separated (exact min Euclidean distance),
// < 0.0 mm when overlapping (negative overlap metric).
double signedClearancePolys2D(const Poly2D& a, const Poly2D& b) {
    if (a.size() < 3U || b.size() < 3U) return 1e9;
    const double area = detail::convexOrGeneralPolyIntersectArea2D(a, b);
    if (area > 1e-3) {
        // Estimate penetration depth from overlap area / min characteristic width
        return -std::max(0.25, std::sqrt(area) * 0.5);
    }
    double best = std::numeric_limits<double>::max();
    const size_t na = a.size();
    const size_t nb = b.size();
    for (size_t i = 0; i < na; ++i) {
        const Vec2 a0 = a[i], a1 = a[(i + 1U) % na];
        for (size_t j = 0; j < nb; ++j) {
            const Vec2 b0 = b[j], b1 = b[(j + 1U) % nb];
            if (segsIntersect2D(a0, a1, b0, b1)) return -0.1;
            best = std::min(best, ptToSegDist2D(a0, b0, b1));
            best = std::min(best, ptToSegDist2D(b0, a0, a1));
        }
    }
    return best;
}

std::vector<Poly2D> buildPunchPolygons(PunchProfileType type, double uFlip) {
    auto mirror = [&](Poly2D p) -> Poly2D {
        for (Vec2& v : p) v.x *= uFlip;
        return detail::ensureCCW(std::move(p));
    };

    if (type == PunchProfileType::Straight) {
        // Standard Amada/Promecam H=105 mm Straight Punch (body width 20 mm, u in [-10, +10])
        return {mirror({
            {0.0, 0.0}, {2.0, 4.0}, {10.0, 14.0}, {10.0, 105.0},
            {-10.0, 105.0}, {-10.0, 14.0}, {-2.0, 4.0}
        })};
    }

    // Standard Deep Swan-Neck / Gooseneck Punch decomposed into 4 convex sub-polygons:
    // Slim nose + angled offset neck clearing return flange + vertical column + upper ram beam.
    return {
        mirror({{0.0, 0.0}, {1.6, 3.0}, {1.6, 11.0}, {-1.6, 11.0}, {-1.6, 3.0}}),
        mirror({{-1.6, 11.0}, {1.6, 4.6}, {36.0, 39.0}, {30.0, 42.6}}),
        mirror({{30.0, 39.0}, {36.0, 39.0}, {36.0, 74.0}, {30.0, 74.0}}),
        mirror({{-10.0, 70.0}, {36.0, 70.0}, {36.0, 105.0}, {-10.0, 105.0}})
    };
}

FoldSimFrameState evaluatePoseWithAngles(
    const SheetMetalPart& part,
    const std::map<int, double>& angleByBendId,
    double progress01,
    bool buildPreviewShape) {
    FoldSimFrameState state;
    state.advisoryOnly = true;
    state.advisoryLabel = QStringLiteral("Advisory Pre-Check");
    state.progress01 = progress01;
    state.bendAngleDegById = angleByBendId;

    if (part.flangeTree.empty()) return state;
    const double T = part.activeRule.thicknessMm;

    std::map<int, std::vector<const FlangeFaceNode*>> childrenByParent;
    for (const auto& fn : part.flangeTree) {
        if (fn.parentId >= 0) childrenByParent[fn.parentId].push_back(&fn);
    }

    const FlangeFaceNode& root = part.flangeTree[0];
    state.flangePlaneById[root.id] = root.localPlane;

    std::queue<int> q;
    q.push(root.id);
    while (!q.empty()) {
        const int curId = q.front();
        q.pop();
        const Geometry::Plane& parentPlane = state.flangePlaneById.at(curId);

        auto it = childrenByParent.find(curId);
        if (it == childrenByParent.end()) continue;
        for (const FlangeFaceNode* child : it->second) {
            const BendNode* bend = part.findBendById(child->parentBendId);
            if (!bend) continue;

            const double effR = bend->effectiveRadiusMm(part.activeRule);
            const double effK = bend->effectiveKFactor(part.activeRule);
            double curAng = bend->bendAngleDeg;
            auto ait = angleByBendId.find(bend->id);
            if (ait != angleByBendId.end()) curAng = ait->second;
            if (bend->edgeState == BendEdgeState::Rip) curAng = 0.0;

            const Vec2 outN = detail::vNorm(child->attachOutwardParent2D);
            const Vec2 pTan0 = detail::vSub(child->attachStartParent2D, detail::vMul(child->parentSetbackMm, outN));
            const Vec2 pTan1 = detail::vSub(child->attachEndParent2D, detail::vMul(child->parentSetbackMm, outN));

            Geometry::Plane childPlane;
            if (curAng <= 1e-4) {
                const double ba = (bend->computedAllowanceMm > 1e-9 || bend->isHem)
                    ? bend->computedAllowanceMm
                    : BendMath::compute(T, effR, effK, bend->bendAngleDeg).bendAllowanceMm;
                const Geometry::Point3 w0 = parentPlane.toWorld3D(pTan0.x, pTan0.y);
                const Geometry::Point3 wOut = parentPlane.toWorld3D(pTan0.x + outN.x, pTan0.y + outN.y);
                const Geometry::Vector3 worldOut = (wOut - w0).normalized();
                const Geometry::Point3 cOrg = w0 + worldOut * ba;
                childPlane = Geometry::Plane(cOrg, parentPlane.normal(), worldOut);
            } else {
                childPlane = detail::makeFoldedChildPlane(
                    parentPlane, pTan0, pTan1, outN, T, effR, curAng, bend->direction, 1.0);
            }

            state.flangePlaneById[child->id] = childPlane;
            q.push(child->id);
        }
    }

    // Compute exact 3D bounding box across all flanges (both z=0 and z=T surfaces)
    double minX = 1e30, maxX = -1e30;
    double minY = 1e30, maxY = -1e30;
    double minZ = 1e30, maxZ = -1e30;

    BRep_Builder builder;
    TopoDS_Compound comp;
    if (buildPreviewShape) builder.MakeCompound(comp);

    for (const auto& fn : part.flangeTree) {
        auto pit = state.flangePlaneById.find(fn.id);
        if (pit == state.flangePlaneById.end()) continue;
        const Geometry::Plane& pl = pit->second;
        const Geometry::Vector3 n = pl.normal().normalized();

        for (const Vec2& p : fn.outerPolygon2D) {
            const Geometry::Point3 w0 = pl.toWorld3D(p.x, p.y);
            const Geometry::Point3 w1 = w0 + n * T;
            for (const Geometry::Point3& w : {w0, w1}) {
                minX = std::min(minX, w.x()); maxX = std::max(maxX, w.x());
                minY = std::min(minY, w.y()); maxY = std::max(maxY, w.y());
                minZ = std::min(minZ, w.z()); maxZ = std::max(maxZ, w.z());
            }
        }

        if (buildPreviewShape) {
            if (!fn.isRolledArcOnly && fn.outerPolygon2D.size() >= 3U) {
                const TopoDS_Shape wall = detail::extrudePlanarPolygon(pl, fn.outerPolygon2D, {}, T, 0.0);
                if (!wall.IsNull()) builder.Add(comp, wall);
            }
            if (fn.parentId >= 0) {
                const BendNode* bend = part.findBendById(fn.parentBendId);
                auto ppIt = state.flangePlaneById.find(fn.parentId);
                if (bend && ppIt != state.flangePlaneById.end() && bend->edgeState != BendEdgeState::Rip) {
                    const double ang = angleByBendId.count(bend->id) ? angleByBendId.at(bend->id) : bend->bendAngleDeg;
                    if (ang > 0.2) {
                        const Vec2 outN = detail::vNorm(fn.attachOutwardParent2D);
                        const Vec2 pTan0 = detail::vSub(fn.attachStartParent2D, detail::vMul(fn.parentSetbackMm, outN));
                        const Vec2 pTan1 = detail::vSub(fn.attachEndParent2D, detail::vMul(fn.parentSetbackMm, outN));
                        const TopoDS_Shape bendSolid = detail::buildCylindricalBendSolid(
                            ppIt->second, pTan0, pTan1, outN, T,
                            bend->effectiveRadiusMm(part.activeRule), ang, bend->direction, 0.0, 0.0);
                        if (!bendSolid.IsNull()) builder.Add(comp, bendSolid);
                    }
                }
            }
        }
    }

    if (minX <= maxX) {
        state.minX = minX; state.maxX = maxX;
        state.minY = minY; state.maxY = maxY;
        state.minZ = minZ; state.maxZ = maxZ;
        state.bboxHeightZMm = maxZ - minZ;
        if (buildPreviewShape) state.previewShape = comp;
        state.valid = true;
    }
    return state;
}

} // namespace

FoldSimFrameState FoldSimulationEngine::simulateGlobalProgress(
    const SheetMetalPart& part,
    double progress01,
    bool buildPreviewShape) {
    const double t = std::clamp(progress01, 0.0, 1.0);
    std::map<int, double> angles;
    for (const auto& b : part.bendTree) {
        angles[b.id] = (b.edgeState == BendEdgeState::Rip) ? 0.0 : (t * b.bendAngleDeg);
    }
    return evaluatePoseWithAngles(part, angles, t, buildPreviewShape);
}

FoldSimCollisionReport FoldSimulationEngine::checkSequentialPunchCollisions(
    const SheetMetalPart& part,
    PunchProfileType punchType) {
    FoldSimCollisionReport rep;
    rep.advisoryOnly = true;
    rep.advisoryLabel = QStringLiteral("Advisory Pre-Check");
    rep.punchType = punchType;

    if (part.flangeTree.empty()) return rep;

    // Sort active bends by (sequenceOrder, id)
    std::vector<const BendNode*> seqBends;
    for (const auto& b : part.bendTree) {
        if (b.edgeState != BendEdgeState::Rip) seqBends.push_back(&b);
    }
    std::sort(seqBends.begin(), seqBends.end(), [](const BendNode* a, const BendNode* b) {
        return (a->sequenceOrder != b->sequenceOrder) ? (a->sequenceOrder < b->sequenceOrder) : (a->id < b->id);
    });

    const double T = part.activeRule.thicknessMm;
    const std::vector<Poly2D> punchPos = buildPunchPolygons(punchType, +1.0);
    const std::vector<Poly2D> punchNeg = buildPunchPolygons(punchType, -1.0);

    rep.valid = true;
    for (size_t stepIdx = 0; stepIdx < seqBends.size(); ++stepIdx) {
        const BendNode* curBend = seqBends[stepIdx];
        const FlangeFaceNode* childFn = part.findFlangeById(curBend->childFlangeId);
        const FlangeFaceNode* parentFn = part.findFlangeById(curBend->parentFlangeId);
        if (!childFn || !parentFn) continue;

        FoldSimStepCheck stepRes;
        stepRes.sequenceOrder = curBend->sequenceOrder;
        stepRes.bendId = curBend->id;
        stepRes.minClearanceMm = 1e9;

        // Sweep bend progress 25%, 50%, 75%, 100% while earlier bends are 100% and later bends are 0%
        // Evaluate each fixed punch mounting orientation (+u or -u) consistently across the ENTIRE stroke!
        double worstPosClr = 1e9;
        double posWorstFrac = 1.0;
        double worstNegClr = 1e9;
        double negWorstFrac = 1.0;

        for (const double frac : {0.25, 0.50, 0.75, 1.00}) {
            std::map<int, double> angles;
            for (size_t k = 0; k < seqBends.size(); ++k) {
                if (k < stepIdx) angles[seqBends[k]->id] = seqBends[k]->bendAngleDeg;
                else if (k == stepIdx) angles[seqBends[k]->id] = frac * seqBends[k]->bendAngleDeg;
                else angles[seqBends[k]->id] = 0.0;
            }

            const FoldSimFrameState frame = evaluatePoseWithAngles(part, angles, frac, false);
            if (!frame.valid) continue;
            const auto pIt = frame.flangePlaneById.find(parentFn->id);
            const auto cIt = frame.flangePlaneById.find(childFn->id);
            if (pIt == frame.flangePlaneById.end() || cIt == frame.flangePlaneById.end()) continue;

            const Geometry::Plane& pPl = pIt->second;
            const Geometry::Plane& cPl = cIt->second;

            const Vec2 outN = detail::vNorm(childFn->attachOutwardParent2D);
            const Vec2 pTan0 = detail::vSub(childFn->attachStartParent2D, detail::vMul(childFn->parentSetbackMm, outN));
            const Vec2 pTan1 = detail::vSub(childFn->attachEndParent2D, detail::vMul(childFn->parentSetbackMm, outN));

            const Geometry::Point3 wTan0 = pPl.toWorld3D(pTan0.x, pTan0.y);
            const Geometry::Point3 wTan1 = pPl.toWorld3D(pTan1.x, pTan1.y);
            const Geometry::Vector3 axVec = wTan1 - wTan0;
            const double bendLen = axVec.length();
            const Geometry::Vector3 axHat = (bendLen > 1e-6) ? (axVec / bendLen) : Geometry::Vector3(0.0, 0.0, 1.0);

            const Geometry::Point3 wOutPt = pPl.toWorld3D(pTan0.x + outN.x, pTan0.y + outN.y);
            const Geometry::Vector3 outDir = (wOutPt - wTan0).normalized();
            const Geometry::Vector3 parentDir = outDir * (-1.0);
            const Geometry::Vector3 childDir = cPl.xAxis().normalized();
            const Geometry::Vector3 nParent = pPl.normal().normalized();

            Geometry::Vector3 vRaw = parentDir + childDir;
            const double vNormLen = vRaw.length();
            if (vNormLen <= 1e-4) continue;
            const Geometry::Vector3 vHat = vRaw / vNormLen;
            Geometry::Vector3 uRaw = childDir - parentDir;
            const double uNormLen = uRaw.length();
            if (uNormLen <= 1e-4) continue;
            const Geometry::Vector3 uHat = uRaw / uNormLen;

            const double sDir = (curBend->direction == BendDirection::Up) ? 1.0 : -1.0;
            const double rIn = curBend->effectiveRadiusMm(part.activeRule);
            const Geometry::Point3 tanMid = wTan0 + axVec * 0.5;
            const double cy = (sDir > 0.0) ? (T + rIn) : (-rIn);
            const Geometry::Point3 arcCenter = tanMid + nParent * cy;
            const Geometry::Point3 apex = arcCenter - vHat * rIn;

            // Project every non-adjacent flange overlapping the segmented punch's axial span [0, bendLen]
            std::vector<Poly2D> obstaclePolys;
            for (const auto& fn : part.flangeTree) {
                if (fn.id == parentFn->id || fn.id == childFn->id) continue;
                auto fIt = frame.flangePlaneById.find(fn.id);
                if (fIt == frame.flangePlaneById.end()) continue;
                const Geometry::Plane& fPl = fIt->second;
                const Geometry::Vector3 fnNorm = fPl.normal().normalized();

                double axMin = 1e30, axMax = -1e30;
                std::vector<Vec2> projPts;
                projPts.reserve(fn.outerPolygon2D.size() * 2U);
                for (const Vec2& lp : fn.outerPolygon2D) {
                    const Geometry::Point3 w0 = fPl.toWorld3D(lp.x, lp.y);
                    const Geometry::Point3 w1 = w0 + fnNorm * T;
                    for (const Geometry::Point3& w : {w0, w1}) {
                        const double axCoord = (w - wTan0).dot(axHat);
                        axMin = std::min(axMin, axCoord);
                        axMax = std::max(axMax, axCoord);
                        const Geometry::Vector3 rel = w - apex;
                        projPts.push_back({rel.dot(uHat), rel.dot(vHat)});
                    }
                }
                if (bendLen > 1e-3 && (std::min(axMax, bendLen) - std::max(axMin, 0.0)) <= 0.5) {
                    continue; // Outside segmented punch axial span (e.g. perpendicular end walls of a 4-sided tray)
                }
                const Poly2D hull = convexHull2D(std::move(projPts));
                if (hull.size() >= 3U) obstaclePolys.push_back(hull);
            }

            if (obstaclePolys.empty()) continue;

            auto evalOrientation = [&](const std::vector<Poly2D>& punchParts) -> double {
                double worstClr = 1e9;
                for (const auto& pp : punchParts) {
                    for (const auto& obs : obstaclePolys) {
                        worstClr = std::min(worstClr, signedClearancePolys2D(pp, obs));
                    }
                }
                return worstClr;
            };

            const double clrPos = evalOrientation(punchPos);
            if (clrPos < worstPosClr) {
                worstPosClr = clrPos;
                posWorstFrac = frac;
            }
            if (punchType == PunchProfileType::Gooseneck) {
                const double clrNeg = evalOrientation(punchNeg);
                if (clrNeg < worstNegClr) {
                    worstNegClr = clrNeg;
                    negWorstFrac = frac;
                }
            }
        }

        if (punchType == PunchProfileType::Gooseneck && worstNegClr > worstPosClr) {
            stepRes.minClearanceMm = worstNegClr;
            stepRes.collisionProgress01 = negWorstFrac;
            stepRes.collisionBendAngleDeg = negWorstFrac * curBend->bendAngleDeg;
        } else {
            stepRes.minClearanceMm = worstPosClr;
            stepRes.collisionProgress01 = posWorstFrac;
            stepRes.collisionBendAngleDeg = posWorstFrac * curBend->bendAngleDeg;
        }

        if (stepRes.minClearanceMm > 1e8) {
            stepRes.minClearanceMm = 50.0; // Wide open, no non-adjacent flange obstacles
        }
        if (stepRes.minClearanceMm < 0.0) {
            stepRes.hasCollision = true;
            stepRes.warningCode = QStringLiteral("WARN_PUNCH_COLLISION");
            stepRes.message = QStringLiteral("Advisory Pre-Check: %1 collides during Bend #%2 (Seq #%3) at %4 deg (clearance = %5 mm).")
                .arg(punchType == PunchProfileType::Straight ? QStringLiteral("Straight Punch") : QStringLiteral("Gooseneck Punch"))
                .arg(curBend->id).arg(curBend->sequenceOrder)
                .arg(stepRes.collisionBendAngleDeg, 0, 'f', 1)
                .arg(stepRes.minClearanceMm, 0, 'f', 2);
            rep.hasCollision = true;
            rep.warningCode = QStringLiteral("WARN_PUNCH_COLLISION");
        }
        rep.globalMinClearanceMm = std::min(rep.globalMinClearanceMm, stepRes.minClearanceMm);
        rep.steps.push_back(std::move(stepRes));
    }

    if (rep.globalMinClearanceMm > 1e8) rep.globalMinClearanceMm = 50.0;
    return rep;
}

double FoldSimulationEngine::measureMaxFlangeDeviationMm(
    const SheetMetalPart& part,
    const FoldSimFrameState& frame) {
    if (!frame.valid) return 1e9;
    double maxDev = 0.0;
    for (const auto& fn : part.flangeTree) {
        auto it = frame.flangePlaneById.find(fn.id);
        if (it == frame.flangePlaneById.end()) return 1e9;
        const Geometry::Plane& refPl = fn.localPlane;
        const Geometry::Plane& simPl = it->second;
        for (const Vec2& p : fn.outerPolygon2D) {
            const Geometry::Point3 wRef = refPl.toWorld3D(p.x, p.y);
            const Geometry::Point3 wSim = simPl.toWorld3D(p.x, p.y);
            maxDev = std::max(maxDev, (wSim - wRef).length());
        }
    }
    return maxDev;
}

} // namespace TubeCAD::SheetMetalCore
