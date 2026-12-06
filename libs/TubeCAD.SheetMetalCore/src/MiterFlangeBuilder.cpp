// libs/TubeCAD.SheetMetalCore/src/MiterFlangeBuilder.cpp
// Layer 2 Miter Flange Engine: Multi-segment perpendicular profile swept around edge chain with Auto-Miter.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/MiterFlangeBuilder.h>
#include "SheetMetalOcctHelpers.h"

#include <BRepCheck_Analyzer.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace TubeCAD::SheetMetalCore {

namespace {

MiterFlangeResult failMiter(const QString& code, const QString& msg) {
    MiterFlangeResult r;
    r.valid = false;
    r.errorCode = code;
    r.errorMessage = msg;
    return r;
}

struct ProfileSegmentInfo {
    double legOvsLen = 0.0;
    double bendAngleDeg = 90.0;
    BendDirection bendDir = BendDirection::Up;
    bool foldsInward = true;
};

} // namespace

MiterFlangeResult MiterFlangeBuilder::apply(SheetMetalPart& part,
                                            const MiterFlangeSpec& spec,
                                            int sourceOpId) {
    const RuleValidationResult rv = ShopRuleCatalog::validateRule(part.activeRule);
    if (!rv.valid) return failMiter(rv.errorCode, rv.message);

    if (spec.edgeIndices.empty()) {
        return failMiter(QStringLiteral("ERR_SM_NO_EDGES"), QStringLiteral("Miter Flange requires >= 1 edge"));
    }
    if (spec.profilePolyline2D.size() < 2U) {
        return failMiter(QStringLiteral("ERR_SM_INVALID_PROFILE"),
                         QStringLiteral("Miter Flange profile requires >= 2 vertices"));
    }
    if (!std::isfinite(spec.gapDistanceMm) || spec.gapDistanceMm < 0.0 ||
        !std::isfinite(spec.startOffsetMm) || spec.startOffsetMm < 0.0 ||
        !std::isfinite(spec.endOffsetMm) || spec.endOffsetMm < 0.0) {
        return failMiter(QStringLiteral("ERR_SM_INVALID_MITER_PARAMS"),
                         QStringLiteral("Miter Flange gap and offsets must be non-negative finite values"));
    }

    FlangeFaceNode* parentPtr = part.findFlangeById(spec.parentFlangeId);
    if (!parentPtr || parentPtr->outerPolygon2D.size() < 3U) {
        return failMiter(QStringLiteral("ERR_SM_INVALID_PARENT_FLANGE"),
                         QStringLiteral("Parent flange not found"));
    }

    // Parse profilePolyline2D into sequential flange segments (starting from parent edge direction (+1, 0))
    std::vector<ProfileSegmentInfo> segs;
    Vec2 prevDir{1.0, 0.0}; // Parent plate extends outward along +x in profile plane
    for (size_t i = 0; i + 1U < spec.profilePolyline2D.size(); ++i) {
        const Vec2 delta = detail::vSub(spec.profilePolyline2D[i + 1U], spec.profilePolyline2D[i]);
        const double len = detail::vLen(delta);
        if (len <= 0.5) {
            return failMiter(QStringLiteral("ERR_SM_DEGENERATE_PROFILE_SEG"),
                             QStringLiteral("Miter profile segment too short"));
        }
        const Vec2 curDir = {delta.x / len, delta.y / len};
        const double cosA = std::clamp(detail::vDot(prevDir, curDir), -1.0, 1.0);
        const double angDeg = std::acos(cosA) * detail::kRadToDeg;
        if (angDeg < 1.0 || angDeg > 179.0) {
            return failMiter(QStringLiteral("ERR_SM_INVALID_MITER_ANGLE"),
                             QStringLiteral("Miter profile bend angle must be in (1, 179) deg"));
        }
        const double cr = detail::vCross(prevDir, curDir);
        ProfileSegmentInfo si;
        si.legOvsLen = len;
        si.bendAngleDeg = angDeg;
        si.bendDir = (cr >= 0.0) ? spec.direction
                                 : ((spec.direction == BendDirection::Up) ? BendDirection::Down : BendDirection::Up);
        si.foldsInward = (curDir.x < -0.1);
        segs.push_back(si);
        prevDir = curDir;
    }

    const SheetMetalPart backup = part;
    const FlangeFaceNode origParent = *parentPtr;
    const size_t nPolyEdges = origParent.outerPolygon2D.size();
    for (int eIdx : spec.edgeIndices) {
        if (eIdx < 0 || static_cast<size_t>(eIdx) >= nPolyEdges) {
            return failMiter(QStringLiteral("ERR_SM_EDGE_INDEX_OUT_OF_RANGE"),
                             QStringLiteral("Miter Flange edge index out of range"));
        }
    }
    for (size_t k = 0; k + 1U < spec.edgeIndices.size(); ++k) {
        const size_t a = static_cast<size_t>(spec.edgeIndices[k]);
        const size_t b = static_cast<size_t>(spec.edgeIndices[k + 1U]);
        const bool adjacent = ((a + 1U) % nPolyEdges == b) || ((b + 1U) % nPolyEdges == a);
        if (!adjacent) {
            return failMiter(QStringLiteral("ERR_SM_DISCONNECTED_CHAIN"),
                             QStringLiteral("Miter Flange edge chain must consist of consecutive adjacent edges"));
        }
    }

    const ShopRuleSpec& rule = part.activeRule;
    const double T = rule.thicknessMm;
    const double rIn = spec.localOverride.insideRadiusMm.value_or(rule.insideRadiusMm);
    const double kFac = spec.localOverride.kFactor.value_or(rule.kFactor);

    const BendAllowanceValues bv0 = BendMath::computeWithRule(rule, segs[0].bendAngleDeg, rIn, kFac);
    if (!bv0.valid) return failMiter(bv0.errorCode, QStringLiteral("Invalid primary Miter BendMath"));
    const double baseShift = BendMath::computeFlangePositionBaseShiftMm(
        spec.flangePosition, T, rIn, segs[0].bendAngleDeg);
    const double parentSetback0 = bv0.outsideSetbackMm - baseShift;

    // Precompute miter trims for consecutive edges in spec.edgeIndices
    const size_t mEdges = spec.edgeIndices.size();
    Poly2D modifiedParentPoly = origParent.outerPolygon2D;
    struct BaseEdgeRecess {
        double startInset = 0.0;
        double endInset = 0.0;
        double setback = 0.0;
    };
    std::map<int, BaseEdgeRecess> baseRecesses;
    std::vector<FlangeFaceNode> newFlanges;
    std::vector<BendNode> newBends;
    std::vector<std::pair<int, TopoDS_Shape>> wallSolids;

    // Build all segments per edge in chain
    for (size_t chainIdx = 0; chainIdx < mEdges; ++chainIdx) {
        const int eIdx = spec.edgeIndices[chainIdx];
        Vec2 p0, p1, eTan, eOut;
        double eLen = 0.0;
        if (!detail::getPolygonEdgeFrame(origParent.outerPolygon2D, eIdx, p0, p1, eTan, eOut, eLen)) {
            part = backup;
            return failMiter(QStringLiteral("ERR_SM_DEGENERATE_EDGE"), QStringLiteral("Degenerate edge"));
        }

        const bool hasPrev = (chainIdx > 0U);
        const bool hasNext = (chainIdx + 1U < mEdges);
        const double startInset = (!hasPrev) ? spec.startOffsetMm : 0.0;
        const double endInset = (!hasNext) ? spec.endOffsetMm : 0.0;

        auto cornerAngleWith = [&](int neighborEdge, bool atEnd) -> double {
            Vec2 q0, q1, tB, outB;
            double lB = 0.0;
            if (!detail::getPolygonEdgeFrame(origParent.outerPolygon2D, neighborEdge, q0, q1, tB, outB, lB)) {
                return 0.5 * detail::kPi;
            }
            const Vec2 dA = atEnd ? Vec2{-eTan.x, -eTan.y} : eTan;
            const Vec2 dB = atEnd ? tB : Vec2{-tB.x, -tB.y};
            return std::acos(std::clamp(detail::vDot(dA, dB), -1.0, 1.0));
        };

        double startBendTrim = 0.0, startWallExt = 0.0, startAlpha = 0.5 * detail::kPi;
        double endBendTrim = 0.0, endWallExt = 0.0, endAlpha = 0.5 * detail::kPi;

        if (hasPrev) {
            startAlpha = cornerAngleWith(spec.edgeIndices[chainIdx - 1U], false);
            const double cotHalf = 1.0 / std::max(0.1, std::tan(0.5 * startAlpha));
            startBendTrim = std::max(0.0, parentSetback0 * cotHalf);
            double trimA = 0.0, trimB = 0.0;
            if (detail::solveCornerTrimForGap(startAlpha, T, spec.gapDistanceMm, 0, 1.0, trimA, trimB)) {
                startWallExt = std::max(0.0, startBendTrim - trimA);
            }
        }
        if (hasNext) {
            endAlpha = cornerAngleWith(spec.edgeIndices[chainIdx + 1U], true);
            const double cotHalf = 1.0 / std::max(0.1, std::tan(0.5 * endAlpha));
            endBendTrim = std::max(0.0, parentSetback0 * cotHalf);
            double trimA = 0.0, trimB = 0.0;
            if (detail::solveCornerTrimForGap(endAlpha, T, spec.gapDistanceMm, 0, 1.0, trimA, trimB)) {
                endWallExt = std::max(0.0, endBendTrim - trimA);
            }
        }

        const double sStart = std::max(startInset, startBendTrim);
        const double sEnd = eLen - std::max(endInset, endBendTrim);
        if (sEnd - sStart <= 1.0) {
            part = backup;
            return failMiter(QStringLiteral("ERR_SM_MITER_WIDTH_COLLAPSED"),
                             QStringLiteral("Miter edge width collapsed after offsets/trims"));
        }

        if (parentSetback0 > 1e-6) {
            baseRecesses[eIdx] = {startInset, endInset, parentSetback0};
        }

        // Now chain all segments of profilePolyline2D along this edge
        int curParentId = origParent.id;
        Geometry::Plane curParentPlane = origParent.localPlane;
        Vec2 curAttachStart = detail::vAdd(p0, detail::vMul(sStart, eTan));
        Vec2 curAttachEnd = detail::vAdd(p0, detail::vMul(sEnd, eTan));
        Vec2 curAttachOut = eOut;
        double curParentSetback = parentSetback0;
        double curBendWidth = sEnd - sStart;
        double curStartWallExt = startWallExt;
        double curEndWallExt = endWallExt;

        for (size_t si = 0; si < segs.size(); ++si) {
            const ProfileSegmentInfo& seg = segs[si];
            const BendAllowanceValues bv = BendMath::computeWithRule(rule, seg.bendAngleDeg, rIn, kFac);
            if (!bv.valid) {
                part = backup;
                return failMiter(bv.errorCode, QStringLiteral("Invalid Miter segment BendMath"));
            }
            const bool hasChildSeg = (si + 1U < segs.size());
            const BendAllowanceValues nextBv = hasChildSeg
                ? BendMath::computeWithRule(rule, segs[si + 1U].bendAngleDeg, rIn, kFac)
                : BendAllowanceValues{};
            const double nextOssb = hasChildSeg ? nextBv.outsideSetbackMm : 0.0;
            const double straightLen = seg.legOvsLen - bv.outsideSetbackMm - nextOssb;
            if (straightLen <= 0.1) {
                part = backup;
                return failMiter(QStringLiteral("ERR_SM_MITER_SEG_TOO_SHORT"),
                                 QStringLiteral("Miter profile leg shorter than bend setbacks"));
            }

            const Vec2 pTan0 = detail::vSub(curAttachStart, detail::vMul(curParentSetback, curAttachOut));
            const Vec2 pTan1 = detail::vSub(curAttachEnd, detail::vMul(curParentSetback, curAttachOut));
            const Geometry::Plane childPlane = detail::makeFoldedChildPlane(
                curParentPlane, pTan0, pTan1, curAttachOut, T, rIn, seg.bendAngleDeg, seg.bendDir, 1.0);

            Poly2D childPoly;
            if (si == 0U) {
                const double yLo = -curStartWallExt;
                const double yHi = curBendWidth + curEndWallExt;
                childPoly = {{0.0, yLo}, {straightLen, yLo}, {straightLen, yHi}, {0.0, yHi}};
            } else {
                // Return flange mitered at 45 deg (or alpha/2) at corners shared with adjacent chain edges
                // At x = 0 (near bend tangent), inner corner starts at yLo0 / yHi0; moving inward (+x) miters by x*cot(alpha/2)
                const double miterGapInset = 0.5 * spec.gapDistanceMm / std::max(0.2, std::sin(0.5 * startAlpha));
                const double miterGapInsetEnd = 0.5 * spec.gapDistanceMm / std::max(0.2, std::sin(0.5 * endAlpha));
                const double startSlope = hasPrev ? (1.0 / std::max(0.1, std::tan(0.5 * startAlpha))) : 0.0;
                const double endSlope = hasNext ? (1.0 / std::max(0.1, std::tan(0.5 * endAlpha))) : 0.0;

                const double yLo0 = hasPrev ? (miterGapInset + bv.outsideSetbackMm * startSlope - curStartWallExt) : 0.0;
                const double yHi0 = hasNext ? (curBendWidth + curEndWallExt - miterGapInsetEnd - bv.outsideSetbackMm * endSlope) : curBendWidth;
                const double yLo1 = yLo0 + straightLen * startSlope;
                const double yHi1 = yHi0 - straightLen * endSlope;
                if (yHi1 <= yLo1 + 0.5) {
                    part = backup;
                    return failMiter(QStringLiteral("ERR_SM_MITER_RETURN_COLLAPSED"),
                                     QStringLiteral("Return flange miter bevels intersect"));
                }
                childPoly = {{0.0, yLo0}, {straightLen, yLo1}, {straightLen, yHi1}, {0.0, yHi0}};
            }
            childPoly = detail::ensureCCW(std::move(childPoly));

            const int newBendId = part.allocateBendId() + static_cast<int>(newBends.size());
            const int newFlangeId = part.allocateFlangeId() + static_cast<int>(newFlanges.size());

            BendNode bn;
            bn.id = newBendId;
            bn.sequenceOrder = static_cast<int>(part.bendTree.size() + newBends.size() + 1U);
            bn.sourceOpId = sourceOpId;
            bn.parentFlangeId = curParentId;
            bn.childFlangeId = newFlangeId;
            bn.direction = seg.bendDir;
            bn.edgeState = BendEdgeState::Bend;
            bn.bendAngleDeg = seg.bendAngleDeg;
            bn.bendLineLengthMm = curBendWidth;
            bn.bendAxisOrigin = curParentPlane.toWorld3D(pTan0.x, pTan0.y);
            bn.bendAxisDir = (curParentPlane.toWorld3D(pTan1.x, pTan1.y) - bn.bendAxisOrigin).normalized();
            bn.localOverride = spec.localOverride;
            bn.computedAllowanceMm = bv.bendAllowanceMm;
            bn.computedDeductionMm = bv.bendDeductionMm;
            bn.computedOssbMm = bv.outsideSetbackMm;

            FlangeFaceNode fn;
            fn.id = newFlangeId;
            fn.parentId = curParentId;
            fn.parentBendId = newBendId;
            fn.sourceOpId = sourceOpId;
            fn.localPlane = childPlane;
            fn.outerPolygon2D = childPoly;
            fn.attachStartParent2D = curAttachStart;
            fn.attachEndParent2D = curAttachEnd;
            fn.attachOutwardParent2D = curAttachOut;
            fn.parentSetbackMm = curParentSetback;
            fn.ovsFlangeLengthMm = seg.legOvsLen;
            fn.bendWidthMm = curBendWidth;
            fn.attachStartOffsetMm = (si == 0U) ? startInset : 0.0;
            fn.attachEndOffsetMm = (si == 0U) ? endInset : 0.0;

            newBends.push_back(std::move(bn));
            newFlanges.push_back(std::move(fn));

            // Advance parent state for next profile segment (attaches along top edge x = straightLen of this child)
            if (hasChildSeg) {
                const double yBendLo = hasPrev ? (0.5 * spec.gapDistanceMm / std::max(0.2, std::sin(0.5 * startAlpha)) +
                                                  nextOssb / std::max(0.1, std::tan(0.5 * startAlpha)) - curStartWallExt) : 0.0;
                const double yBendHi = hasNext ? (curBendWidth + curEndWallExt -
                                                  0.5 * spec.gapDistanceMm / std::max(0.2, std::sin(0.5 * endAlpha)) -
                                                  nextOssb / std::max(0.1, std::tan(0.5 * endAlpha))) : curBendWidth;
                curParentId = newFlangeId;
                curParentPlane = childPlane;
                curAttachStart = {straightLen, std::max(0.0, yBendLo)};
                curAttachEnd = {straightLen, std::min(curBendWidth, yBendHi)};
                curAttachOut = {1.0, 0.0};
                curParentSetback = 0.0;
                curBendWidth = curAttachEnd.y - curAttachStart.y;
                curStartWallExt = 0.0;
                curEndWallExt = 0.0;
            }
        }
    }

    // Apply all base edge recesses in strictly descending edge index order to prevent vertex index shifts
    for (auto it = baseRecesses.rbegin(); it != baseRecesses.rend(); ++it) {
        const auto& rec = it->second;
        modifiedParentPoly = detail::applyEdgeSetbackAndRelief(
            modifiedParentPoly, it->first, rec.startInset, rec.endInset, rec.setback,
            false, false, 0.5 * T, rec.setback);
    }

    part.findFlangeById(origParent.id)->outerPolygon2D = detail::ensureCCW(std::move(modifiedParentPoly));
    std::vector<int> addedFIds, addedBIds;
    for (auto& bn : newBends) {
        addedBIds.push_back(bn.id);
        part.bendTree.push_back(std::move(bn));
    }
    for (auto& fn : newFlanges) {
        addedFIds.push_back(fn.id);
        part.flangeTree.push_back(std::move(fn));
    }

    // Build OCCT B-Rep and measure actual 3D gap between adjacent primary wall solids
    const FlangeFaceNode& root = part.flangeTree[0];
    std::vector<Poly2D> rootHoles;
    for (const auto& op : root.openings2D) {
        if (op.contourCW.size() >= 3U) rootHoles.push_back(op.contourCW);
    }
    TopoDS_Shape combined = detail::extrudePlanarPolygon(root.localPlane, root.outerPolygon2D, rootHoles, T, 0.0);
    if (combined.IsNull()) {
        part = backup;
        return failMiter(QStringLiteral("ERR_SM_BREP_BASE"), QStringLiteral("Failed building base plate solid"));
    }

    for (size_t i = 1; i < part.flangeTree.size(); ++i) {
        const FlangeFaceNode& fn = part.flangeTree[i];
        const FlangeFaceNode* parent = part.findFlangeById(fn.parentId);
        const BendNode* bend = part.findBendById(fn.parentBendId);
        if (!parent || !bend) continue;

        const double br = bend->effectiveRadiusMm(rule);
        const Vec2 outN = detail::vNorm(fn.attachOutwardParent2D);
        const Vec2 pTan0 = detail::vSub(fn.attachStartParent2D, detail::vMul(fn.parentSetbackMm, outN));
        const Vec2 pTan1 = detail::vSub(fn.attachEndParent2D, detail::vMul(fn.parentSetbackMm, outN));

        const TopoDS_Shape bendSolid = detail::buildCylindricalBendSolid(
            parent->localPlane, pTan0, pTan1, outN, T, br, bend->bendAngleDeg, bend->direction, 0.002, 0.002);
        const TopoDS_Shape wallSolid = detail::extrudePlanarPolygon(fn.localPlane, fn.outerPolygon2D, {}, T, 0.0);
        if (bendSolid.IsNull() || wallSolid.IsNull()) {
            part = backup;
            return failMiter(QStringLiteral("ERR_SM_BREP_MITER"), QStringLiteral("Failed building miter bend/wall"));
        }
        if (fn.parentId == origParent.id) {
            wallSolids.push_back({fn.id, wallSolid});
        }
        combined = detail::fuseSolidsSafe(combined, bendSolid);
        combined = detail::fuseSolidsSafe(combined, wallSolid);
        if (combined.IsNull()) {
            part = backup;
            return failMiter(QStringLiteral("ERR_SM_BREP_FUSE"), QStringLiteral("Failed fusing miter flange"));
        }
    }

    if (!detail::validateOrFixSolid(combined) || !BRepCheck_Analyzer(combined).IsValid()) {
        part = backup;
        return failMiter(QStringLiteral("ERR_SM_BREP_INVALID"), QStringLiteral("Miter Flange B-Rep invalid"));
    }

    double minGap = spec.gapDistanceMm;
    if (wallSolids.size() >= 2U) {
        double best = std::numeric_limits<double>::infinity();
        for (size_t i = 0; i + 1U < wallSolids.size(); ++i) {
            const double d = detail::measureMinDistance3D(wallSolids[i].second, wallSolids[i + 1U].second);
            if (std::isfinite(d)) best = std::min(best, d);
        }
        if (std::isfinite(best)) minGap = best;
    }

    part.foldedShape = combined;
    part.flatMetrics = detail::computeFlatMetricsQuick(part);

    MiterFlangeResult res;
    res.valid = true;
    res.foldedShape = combined;
    res.addedFlangeIds = std::move(addedFIds);
    res.addedBendIds = std::move(addedBIds);
    res.measuredMinMiterGapMm = minGap;
    res.flatMetrics = part.flatMetrics;
    return res;
}

} // namespace TubeCAD::SheetMetalCore
