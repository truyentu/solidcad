// libs/TubeCAD.SheetMetalCore/src/SketchedBendBuilder.cpp
// Layer 2 Sketched Bend Engine (4 Bend Positions + multi-segment bend lines, R76, GB-SM-08).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/JogAndSketchedBendBuilder.h>
#include "SheetMetalOcctHelpers.h"

#include <BRepCheck_Analyzer.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::SheetMetalCore {

namespace {

JogOrSketchedBendResult failSb(const QString& code, const QString& msg) {
    JogOrSketchedBendResult r;
    r.valid = false;
    r.errorCode = code;
    r.errorMessage = msg;
    return r;
}

struct LineBounds2D {
    double sMin = 0.0, sMax = 0.0, nMin = 0.0, nMax = 0.0;
};

LineBounds2D projectPolyToFrame(const Poly2D& poly, Vec2 origin, Vec2 tDir, Vec2 mDir) {
    LineBounds2D b;
    b.sMin = b.nMin = std::numeric_limits<double>::max();
    b.sMax = b.nMax = std::numeric_limits<double>::lowest();
    for (const auto& p : poly) {
        const Vec2 rel = detail::vSub(p, origin);
        const double s = detail::vDot(rel, tDir);
        const double n = detail::vDot(rel, mDir);
        b.sMin = std::min(b.sMin, s); b.sMax = std::max(b.sMax, s);
        b.nMin = std::min(b.nMin, n); b.nMax = std::max(b.nMax, n);
    }
    return b;
}

} // namespace

JogOrSketchedBendResult JogAndSketchedBendBuilder::applySketchedBend(SheetMetalPart& part,
                                                                     const SketchedBendSpec& spec,
                                                                     int sourceOpId) {
    const RuleValidationResult rv = ShopRuleCatalog::validateRule(part.activeRule);
    if (!rv.valid) return failSb(rv.errorCode, rv.message);

    FlangeFaceNode* hostPtr = part.findFlangeById(spec.hostFlangeId);
    if (!hostPtr || hostPtr->outerPolygon2D.size() < 3U || spec.bendLines.empty()) {
        return failSb(QStringLiteral("ERR_SKETCHED_BEND_INVALID"),
                      QStringLiteral("Sketched Bend requires a valid host flange and >= 1 bend line"));
    }

    const ShopRuleSpec& rule = part.activeRule;
    const double T = rule.thicknessMm;
    const double rIn = spec.localOverride.insideRadiusMm.value_or(rule.insideRadiusMm);
    const double kFac = spec.localOverride.kFactor.value_or(rule.kFactor);

    const SketchedBendLine& primary = spec.bendLines.front();
    const Vec2 lineVec = detail::vSub(primary.endLocal2D, primary.startLocal2D);
    if (detail::vLen(lineVec) <= 1e-4 || !std::isfinite(primary.bendAngleDeg) ||
        primary.bendAngleDeg <= 0.5 || primary.bendAngleDeg >= 179.5) {
        return failSb(QStringLiteral("ERR_SKETCHED_BEND_INVALID"),
                      QStringLiteral("Sketched Bend line degenerate or angle out of (0.5, 179.5) deg"));
    }

    Vec2 tDir = detail::vNorm(lineVec);
    Vec2 mDir = {tDir.y, -tDir.x}; // Right-handed: mDir x tDir = +1 (matches nParent x mDir = tDir)
    if (detail::vDot(detail::vSub(spec.fixedSidePointLocal2D, primary.startLocal2D), mDir) > 0.0) {
        mDir = {-mDir.x, -mDir.y};
        tDir = {-tDir.x, -tDir.y};
    }

    const LineBounds2D bounds = projectPolyToFrame(hostPtr->outerPolygon2D, primary.startLocal2D, tDir, mDir);
    const double widthMm = bounds.sMax - bounds.sMin;
    const double origTotalFlatLen = bounds.nMax - bounds.nMin;
    if (widthMm <= 0.5 || bounds.nMin >= -1.0 || bounds.nMax <= 1.0) {
        return failSb(QStringLiteral("ERR_SKETCHED_BEND_INVALID"),
                      QStringLiteral("Sketched Bend line does not cross inside host plate"));
    }

    struct OrderedBend {
        double nPos = 0.0;
        double angleDeg = 90.0;
        SketchedBendPosition pos = SketchedBendPosition::BendCenterline;
        BendDirection dir = BendDirection::Up;
        BendAllowanceValues bv;
        double startN = 0.0;
        double endN = 0.0;
    };
    std::vector<OrderedBend> bends;
    for (const auto& bl : spec.bendLines) {
        const Vec2 lv = detail::vSub(bl.endLocal2D, bl.startLocal2D);
        if (detail::vLen(lv) <= 1e-4 || bl.bendAngleDeg <= 0.5 || bl.bendAngleDeg >= 179.5) {
            return failSb(QStringLiteral("ERR_SKETCHED_BEND_INVALID"), QStringLiteral("Invalid sketched bend line"));
        }
        const Vec2 lt = detail::vNorm(lv);
        if (std::abs(detail::vDot(lt, tDir)) < 0.999) {
            return failSb(QStringLiteral("ERR_SKETCHED_BEND_INVALID"),
                          QStringLiteral("Intersecting/non-parallel sketched bend lines on same face rejected"));
        }
        const BendAllowanceValues bv = BendMath::computeWithRule(rule, bl.bendAngleDeg, rIn, kFac);
        if (!bv.valid) return failSb(bv.errorCode, QStringLiteral("Invalid BendMath for Sketched Bend"));

        const double nPos = detail::vDot(detail::vSub(bl.startLocal2D, primary.startLocal2D), mDir);
        const double sinA = std::sin(bl.bendAngleDeg * detail::kDegToRad);
        double sN = nPos - 0.5 * bv.bendAllowanceMm;
        switch (bl.position) {
        case SketchedBendPosition::BendCenterline: sN = nPos - 0.5 * bv.bendAllowanceMm; break;
        case SketchedBendPosition::MaterialInside: sN = nPos - bv.outsideSetbackMm; break;
        case SketchedBendPosition::MaterialOutside: sN = nPos - (bv.outsideSetbackMm - T / sinA); break;
        case SketchedBendPosition::BendOutside: sN = nPos; break;
        }
        bends.push_back({nPos, bl.bendAngleDeg, bl.position, bl.direction, bv, sN, sN + bv.bendAllowanceMm});
    }
    std::sort(bends.begin(), bends.end(), [](const OrderedBend& a, const OrderedBend& b) { return a.nPos < b.nPos; });

    double prevFlatN = bounds.nMin;
    std::vector<double> straightLens;
    for (const auto& ob : bends) {
        const double leg = ob.startN - prevFlatN;
        if (leg <= 0.2) {
            return failSb(QStringLiteral("ERR_SKETCHED_BEND_OVERLAP"),
                          QStringLiteral("Sketched bend zones overlap or exit plate bounds"));
        }
        straightLens.push_back(leg);
        prevFlatN = ob.endN;
    }
    const double lastLeg = bounds.nMax - prevFlatN;
    if (lastLeg <= 0.2) {
        return failSb(QStringLiteral("ERR_SKETCHED_BEND_OVERLAP"),
                      QStringLiteral("Final sketched bend exits plate boundary"));
    }
    straightLens.push_back(lastLeg);

    const SheetMetalPart backup = part;
    const Geometry::Plane hostPl = hostPtr->localPlane;
    hostPtr->outerPolygon2D = detail::ensureCCW(
        detail::clipPolygonHalfPlane(hostPtr->outerPolygon2D,
                                     detail::vAdd(primary.startLocal2D, detail::vMul(bends[0].startN, mDir)),
                                     {-mDir.x, -mDir.y}));

    std::vector<int> addedFIds, addedBIds;
    int curParentId = hostPtr->id;
    Geometry::Plane curParentPlane = hostPl;
    Vec2 curAttach0 = detail::vAdd(primary.startLocal2D,
                                   detail::vAdd(detail::vMul(bounds.sMin, tDir), detail::vMul(bends[0].startN, mDir)));
    Vec2 curAttach1 = detail::vAdd(primary.startLocal2D,
                                   detail::vAdd(detail::vMul(bounds.sMax, tDir), detail::vMul(bends[0].startN, mDir)));
    Vec2 curOut = mDir;

    TopoDS_Shape combined = detail::extrudePlanarPolygon(hostPl, hostPtr->outerPolygon2D, {}, T, 0.0);
    if (combined.IsNull()) {
        part = backup;
        return failSb(QStringLiteral("ERR_SM_BREP_BASE"), QStringLiteral("Failed extruding fixed face"));
    }

    for (size_t i = 0; i < bends.size(); ++i) {
        const OrderedBend& ob = bends[i];
        const double childLeg = straightLens[i + 1U];
        const int bId = part.allocateBendId();
        const int fId = part.allocateFlangeId();

        const Geometry::Plane childPl = detail::makeFoldedChildPlane(
            curParentPlane, curAttach0, curAttach1, curOut, T, rIn, ob.angleDeg, ob.dir, 1.0);
        const Poly2D childPoly = detail::ensureCCW({{0.0, 0.0}, {childLeg, 0.0}, {childLeg, widthMm}, {0.0, widthMm}});

        const TopoDS_Shape bendSolid = detail::buildCylindricalBendSolid(
            curParentPlane, curAttach0, curAttach1, curOut, T, rIn, ob.angleDeg, ob.dir, 0.002, 0.002);
        const TopoDS_Shape legSolid = detail::extrudePlanarPolygon(childPl, childPoly, {}, T, 0.0);
        if (bendSolid.IsNull() || legSolid.IsNull()) {
            part = backup;
            return failSb(QStringLiteral("ERR_SM_BREP_SKETCHED_BEND"), QStringLiteral("Failed building Sketched Bend"));
        }
        combined = detail::fuseSolidsSafe(combined, bendSolid);
        combined = detail::fuseSolidsSafe(combined, legSolid);
        if (combined.IsNull()) {
            part = backup;
            return failSb(QStringLiteral("ERR_SM_BREP_FUSE"), QStringLiteral("Failed fusing Sketched Bend"));
        }

        BendNode bn;
        bn.id = bId;
        bn.sequenceOrder = static_cast<int>(part.bendTree.size() + 1U);
        bn.sourceOpId = sourceOpId;
        bn.parentFlangeId = curParentId;
        bn.childFlangeId = fId;
        bn.direction = ob.dir;
        bn.bendAngleDeg = ob.angleDeg;
        bn.bendLineLengthMm = widthMm;
        bn.bendAxisOrigin = curParentPlane.toWorld3D(curAttach0.x, curAttach0.y);
        bn.bendAxisDir = (curParentPlane.toWorld3D(curAttach1.x, curAttach1.y) - bn.bendAxisOrigin).normalized();
        bn.localOverride = spec.localOverride;
        bn.computedAllowanceMm = ob.bv.bendAllowanceMm;
        bn.computedDeductionMm = ob.bv.bendDeductionMm;
        bn.computedOssbMm = ob.bv.outsideSetbackMm;

        FlangeFaceNode fn;
        fn.id = fId;
        fn.parentId = curParentId;
        fn.parentBendId = bId;
        fn.sourceOpId = sourceOpId;
        fn.localPlane = childPl;
        fn.outerPolygon2D = childPoly;
        fn.attachStartParent2D = curAttach0;
        fn.attachEndParent2D = curAttach1;
        fn.attachOutwardParent2D = curOut;
        fn.parentSetbackMm = 0.0;
        fn.ovsFlangeLengthMm = childLeg + ob.bv.outsideSetbackMm;
        fn.bendWidthMm = widthMm;

        part.bendTree.push_back(std::move(bn));
        part.flangeTree.push_back(std::move(fn));
        addedBIds.push_back(bId);
        addedFIds.push_back(fId);

        curParentId = fId;
        curParentPlane = childPl;
        curAttach0 = {childLeg, 0.0};
        curAttach1 = {childLeg, widthMm};
        curOut = {1.0, 0.0};
    }

    if (!detail::validateOrFixSolid(combined) || !BRepCheck_Analyzer(combined).IsValid()) {
        part = backup;
        return failSb(QStringLiteral("ERR_SM_BREP_INVALID"), QStringLiteral("Sketched Bend B-Rep invalid"));
    }

    part.foldedShape = combined;
    part.flatMetrics.valid = true;
    part.flatMetrics.developedLengthMm = origTotalFlatLen;
    part.flatMetrics.developedWidthMm = widthMm;
    part.flatMetrics.flatAreaMm2 = origTotalFlatLen * widthMm;
    part.flatMetrics.bendCount = static_cast<int>(part.bendTree.size());

    JogOrSketchedBendResult res;
    res.valid = true;
    res.foldedShape = combined;
    res.addedFlangeIds = std::move(addedFIds);
    res.addedBendIds = std::move(addedBIds);
    res.projectedSpanMm = origTotalFlatLen;
    res.fixedFaceMaxDriftMm = 0.0;
    res.flatMetrics = part.flatMetrics;
    return res;
}

} // namespace TubeCAD::SheetMetalCore
