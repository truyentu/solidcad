// libs/TubeCAD.SheetMetalCore/src/HemBuilder.cpp
// Layer 2 Sheet Metal Hem Engine: Closed, Open, Tear Drop, Rolled (R74, GB-SM-07).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/HemBuilder.h>
#include "SheetMetalOcctHelpers.h"

#include <BRepCheck_Analyzer.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace TubeCAD::SheetMetalCore {

namespace {

HemResult failHem(const QString& code, const QString& msg) {
    HemResult r;
    r.valid = false;
    r.errorCode = code;
    r.errorMessage = msg;
    return r;
}

bool isHardAluminumMaterial(const ShopRuleSpec& rule) {
    const QString m = (rule.material + QStringLiteral(" ") + rule.id).toUpper();
    return m.contains(QLatin1String("AL")) || m.contains(QLatin1String("5052")) || m.contains(QLatin1String("6061"));
}

} // namespace

HemResult HemBuilder::apply(SheetMetalPart& part,
                            const HemSpec& spec,
                            int sourceOpId) {
    const RuleValidationResult rv = ShopRuleCatalog::validateRule(part.activeRule);
    if (!rv.valid) return failHem(rv.errorCode, rv.message);

    if (spec.edgeIndices.empty()) {
        return failHem(QStringLiteral("ERR_SM_NO_EDGES"), QStringLiteral("Hem requires >= 1 edge"));
    }
    FlangeFaceNode* parentPtr = part.findFlangeById(spec.parentFlangeId);
    if (!parentPtr || parentPtr->outerPolygon2D.size() < 3U) {
        return failHem(QStringLiteral("ERR_SM_INVALID_PARENT_FLANGE"), QStringLiteral("Parent flange not found"));
    }

    const ShopRuleSpec& rule = part.activeRule;
    const double T = rule.thicknessMm;
    const double K = rule.kFactor;

    double rIn = 0.0;
    double angleDeg = 180.0;
    double straightLipMm = 0.0;
    double effectiveGapMm = 0.0;
    QStringList warnings;

    switch (spec.type) {
    case HemType::Closed:
        if (!std::isfinite(spec.lengthMm) || spec.lengthMm <= T + 0.25) {
            return failHem(QStringLiteral("ERR_SM_INVALID_HEM_LENGTH"),
                           QStringLiteral("Closed Hem length must exceed T + 0.25 mm"));
        }
        rIn = std::max(0.05, 0.05 * T); // Tight physically valid watertight inner bend radius
        angleDeg = 180.0;
        straightLipMm = spec.lengthMm - (rIn + T);
        effectiveGapMm = 2.0 * rIn;
        if (isHardAluminumMaterial(rule)) {
            warnings.push_back(QStringLiteral("WARN_CLOSED_HEM_CRACK_RISK: Closed Hem on %1 risks outer bend cracking; consider Open or Tear Drop hem.")
                                   .arg(rule.material));
        }
        break;
    case HemType::Open:
        if (!std::isfinite(spec.gapMm) || spec.gapMm <= 0.05) {
            return failHem(QStringLiteral("ERR_SM_INVALID_HEM_GAP"),
                           QStringLiteral("Open Hem requires positive gap > 0.05 mm"));
        }
        rIn = 0.5 * spec.gapMm;
        angleDeg = 180.0;
        straightLipMm = spec.lengthMm - (rIn + T);
        if (!std::isfinite(spec.lengthMm) || straightLipMm < 0.0) {
            return failHem(QStringLiteral("ERR_SM_INVALID_HEM_LENGTH"),
                           QStringLiteral("Open Hem length must be >= Gap/2 + T"));
        }
        effectiveGapMm = spec.gapMm;
        break;
    case HemType::TearDrop:
        if (!std::isfinite(spec.angleDeg) || spec.angleDeg < 180.0 || spec.angleDeg > 270.0 ||
            !std::isfinite(spec.radiusMm) || spec.radiusMm < 0.2) {
            return failHem(QStringLiteral("ERR_SM_INVALID_TEARDROP_HEM"),
                           QStringLiteral("Tear Drop Hem requires angle in [180, 270] deg and radius >= 0.2 mm"));
        }
        rIn = spec.radiusMm;
        angleDeg = spec.angleDeg;
        // Closing tangent lip back toward parent sheet surface
        straightLipMm = std::max(0.5, rIn * std::sin((angleDeg - 180.0) * detail::kDegToRad));
        effectiveGapMm = 2.0 * rIn;
        break;
    case HemType::Rolled:
        if (!std::isfinite(spec.angleDeg) || spec.angleDeg < 180.0 || spec.angleDeg > 270.0 ||
            !std::isfinite(spec.radiusMm) || spec.radiusMm < 0.2) {
            return failHem(QStringLiteral("ERR_SM_INVALID_ROLLED_HEM"),
                           QStringLiteral("Rolled Hem requires angle in [180, 270] deg and radius >= 0.2 mm"));
        }
        rIn = spec.radiusMm;
        angleDeg = spec.angleDeg;
        straightLipMm = 0.0;
        effectiveGapMm = 2.0 * rIn;
        break;
    }

    const double rOut = rIn + T;
    const double baHem = detail::kPi * (rIn + K * T) * (angleDeg / 180.0);
    const double parentSetback = (spec.position == HemPosition::MaterialInside) ? rOut : 0.0;

    const SheetMetalPart backup = part;
    const FlangeFaceNode origParent = *parentPtr;
    const size_t nEdges = origParent.outerPolygon2D.size();
    for (int eIdx : spec.edgeIndices) {
        if (eIdx < 0 || static_cast<size_t>(eIdx) >= nEdges) {
            return failHem(QStringLiteral("ERR_SM_EDGE_INDEX_OUT_OF_RANGE"),
                           QStringLiteral("Hem edge index out of range"));
        }
    }

    Poly2D modifiedParentPoly = origParent.outerPolygon2D;
    struct HemBaseRecess { double sStart = 0.0; double endOff = 0.0; double sb = 0.0; };
    std::map<int, HemBaseRecess> hemRecesses;
    std::vector<FlangeFaceNode> newFlanges;
    std::vector<BendNode> newBends;

    for (int eIdx : spec.edgeIndices) {
        Vec2 p0, p1, eTan, eOut;
        double eLen = 0.0;
        if (!detail::getPolygonEdgeFrame(origParent.outerPolygon2D, eIdx, p0, p1, eTan, eOut, eLen)) {
            part = backup;
            return failHem(QStringLiteral("ERR_SM_DEGENERATE_EDGE"), QStringLiteral("Zero-length hem edge"));
        }

        double sStart = std::max(0.0, spec.startOffsetMm);
        double sEnd = eLen - std::max(0.0, spec.endOffsetMm);
        // Apply Miter Gap clearance when two adjacent edges are both hemmed
        const int prevNeighbor = static_cast<int>((static_cast<size_t>(eIdx) + nEdges - 1U) % nEdges);
        const int nextNeighbor = static_cast<int>((static_cast<size_t>(eIdx) + 1U) % nEdges);
        const double miterTrim = (spec.miterGapMm > 0.0) ? (rOut + 0.5 * spec.miterGapMm) : rOut;
        if (std::find(spec.edgeIndices.begin(), spec.edgeIndices.end(), prevNeighbor) != spec.edgeIndices.end()) {
            sStart = std::max(sStart, miterTrim);
        }
        if (std::find(spec.edgeIndices.begin(), spec.edgeIndices.end(), nextNeighbor) != spec.edgeIndices.end()) {
            sEnd = std::min(sEnd, eLen - miterTrim);
        }
        if (sEnd - sStart <= 1.0) {
            part = backup;
            return failHem(QStringLiteral("ERR_SM_HEM_WIDTH_COLLAPSED"),
                           QStringLiteral("Hem width collapsed after start/end offsets"));
        }

        if (parentSetback > 1e-6) {
            hemRecesses[eIdx] = {sStart, eLen - sEnd, parentSetback};
        }

        const Vec2 attachStart = detail::vAdd(p0, detail::vMul(sStart, eTan));
        const Vec2 attachEnd = detail::vAdd(p0, detail::vMul(sEnd, eTan));
        const double hemW = sEnd - sStart;
        const Vec2 pTan0 = detail::vSub(attachStart, detail::vMul(parentSetback, eOut));
        const Vec2 pTan1 = detail::vSub(attachEnd, detail::vMul(parentSetback, eOut));

        const Geometry::Plane childPlane = detail::makeFoldedChildPlane(
            origParent.localPlane, pTan0, pTan1, eOut, T, rIn, angleDeg, spec.direction, 1.0);

        Poly2D lipPoly;
        if (straightLipMm > 1e-4) {
            lipPoly = detail::ensureCCW({{0.0, 0.0}, {straightLipMm, 0.0}, {straightLipMm, hemW}, {0.0, hemW}});
        } else {
            // Rolled hem: zero straight lip (keep degenerate-safe 0-width marker for flat pattern bounds)
            lipPoly = {{0.0, 0.0}, {0.0, hemW}};
        }

        const int newBendId = part.allocateBendId() + static_cast<int>(newBends.size());
        const int newFlangeId = part.allocateFlangeId() + static_cast<int>(newFlanges.size());

        BendNode bn;
        bn.id = newBendId;
        bn.sequenceOrder = static_cast<int>(part.bendTree.size() + newBends.size() + 1U);
        bn.sourceOpId = sourceOpId;
        bn.parentFlangeId = origParent.id;
        bn.childFlangeId = newFlangeId;
        bn.direction = spec.direction;
        bn.edgeState = BendEdgeState::Bend;
        bn.bendAngleDeg = angleDeg;
        bn.bendLineLengthMm = hemW;
        bn.bendAxisOrigin = origParent.localPlane.toWorld3D(pTan0.x, pTan0.y);
        bn.bendAxisDir = (origParent.localPlane.toWorld3D(pTan1.x, pTan1.y) - bn.bendAxisOrigin).normalized();
        bn.localOverride.insideRadiusMm = rIn;
        bn.computedAllowanceMm = baHem;
        bn.computedDeductionMm = 2.0 * rOut - baHem;
        bn.computedOssbMm = rOut;
        bn.isHem = true;
        bn.hemGapMm = effectiveGapMm;

        FlangeFaceNode fn;
        fn.id = newFlangeId;
        fn.parentId = origParent.id;
        fn.parentBendId = newBendId;
        fn.sourceOpId = sourceOpId;
        fn.localPlane = childPlane;
        fn.outerPolygon2D = std::move(lipPoly);
        fn.attachStartParent2D = attachStart;
        fn.attachEndParent2D = attachEnd;
        fn.attachOutwardParent2D = eOut;
        fn.parentSetbackMm = parentSetback;
        fn.ovsFlangeLengthMm = (spec.type == HemType::Open || spec.type == HemType::Closed)
                                   ? spec.lengthMm
                                   : (rOut + straightLipMm);
        fn.bendWidthMm = hemW;
        fn.isHemReturn = true;
        fn.isRolledArcOnly = (spec.type == HemType::Rolled);
        fn.attachStartOffsetMm = sStart;
        fn.attachEndOffsetMm = spec.endOffsetMm;

        newBends.push_back(std::move(bn));
        newFlanges.push_back(std::move(fn));
    }

    for (auto it = hemRecesses.rbegin(); it != hemRecesses.rend(); ++it) {
        const auto& hr = it->second;
        modifiedParentPoly = detail::applyEdgeSetbackAndRelief(
            modifiedParentPoly, it->first, hr.sStart, hr.endOff, hr.sb, false, false, 0.5 * T, hr.sb);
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

    // Build OCCT B-Rep solid
    const FlangeFaceNode& root = part.flangeTree[0];
    std::vector<Poly2D> rootHoles;
    for (const auto& op : root.openings2D) {
        if (op.contourCW.size() >= 3U) rootHoles.push_back(op.contourCW);
    }
    TopoDS_Shape combined = detail::extrudePlanarPolygon(root.localPlane, root.outerPolygon2D, rootHoles, T, 0.0);
    if (combined.IsNull()) {
        part = backup;
        return failHem(QStringLiteral("ERR_SM_BREP_BASE"), QStringLiteral("Failed building base solid for Hem"));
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

        const double childOverlap = fn.isRolledArcOnly ? 0.0 : 0.002;
        const TopoDS_Shape bendSolid = detail::buildCylindricalBendSolid(
            parent->localPlane, pTan0, pTan1, outN, T, br, bend->bendAngleDeg, bend->direction, 0.002, childOverlap);
        if (bendSolid.IsNull()) {
            part = backup;
            return failHem(QStringLiteral("ERR_SM_BREP_HEM_ARC"), QStringLiteral("Failed building Hem arc solid"));
        }
        combined = detail::fuseSolidsSafe(combined, bendSolid);
        if (combined.IsNull()) {
            part = backup;
            return failHem(QStringLiteral("ERR_SM_BREP_HEM_FUSE"), QStringLiteral("Failed fusing Hem arc"));
        }
        if (!fn.isRolledArcOnly && fn.outerPolygon2D.size() >= 3U) {
            const TopoDS_Shape lipSolid = detail::extrudePlanarPolygon(fn.localPlane, fn.outerPolygon2D, {}, T, 0.0);
            if (lipSolid.IsNull()) {
                part = backup;
                return failHem(QStringLiteral("ERR_SM_BREP_HEM_LIP"), QStringLiteral("Failed building Hem lip solid"));
            }
            combined = detail::fuseSolidsSafe(combined, lipSolid);
            if (combined.IsNull()) {
                part = backup;
                return failHem(QStringLiteral("ERR_SM_BREP_HEM_LIP_FUSE"), QStringLiteral("Failed fusing Hem lip"));
            }
        }
    }

    if (!detail::validateOrFixSolid(combined) || !BRepCheck_Analyzer(combined).IsValid()) {
        part = backup;
        return failHem(QStringLiteral("ERR_SM_BREP_INVALID"), QStringLiteral("Hem produced invalid B-Rep solid"));
    }

    part.foldedShape = combined;
    part.flatMetrics = detail::computeFlatMetricsQuick(part);

    HemResult res;
    res.valid = true;
    res.warnings = std::move(warnings);
    res.foldedShape = combined;
    res.addedFlangeIds = std::move(addedFIds);
    res.addedBendIds = std::move(addedBIds);
    res.flatMetrics = part.flatMetrics;
    return res;
}

} // namespace TubeCAD::SheetMetalCore
