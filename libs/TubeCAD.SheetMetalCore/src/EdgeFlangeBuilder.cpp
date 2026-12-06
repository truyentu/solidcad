// libs/TubeCAD.SheetMetalCore/src/EdgeFlangeBuilder.cpp
// Layer 2 Edge Flange Engine: Multi-Edge Auto-Miter, 3 Datums, 5 Positions, Profile Edit, Up-to-STL.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include "SheetMetalOcctHelpers.h"

#include <BRepCheck_Analyzer.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace TubeCAD::SheetMetalCore {

namespace {

EdgeFlangeResult failEdge(const QString& code, const QString& msg) {
    EdgeFlangeResult r;
    r.valid = false;
    r.errorCode = code;
    r.errorMessage = msg;
    return r;
}

const EdgeFlangeEdgeProfileEdit* findProfileEdit(const EdgeFlangeSpec& spec, int edgeIdx) {
    for (const auto& ed : spec.profileEdits) {
        if (ed.edgeIndex == edgeIdx) return &ed;
    }
    return nullptr;
}

double computeEdgeStraightStartEndTrim(const FlangeFaceNode& parent,
                                       int edgeIndex,
                                       const std::vector<int>& allSelectedEdges,
                                       bool isEndVertex,
                                       double setbackMm,
                                       double thicknessMm,
                                       double miterGapMm,
                                       bool autoMiter,
                                       double& outWallCornerExtensionMm) {
    outWallCornerExtensionMm = 0.0;
    const size_t n = parent.outerPolygon2D.size();
    const int neighborEdge = isEndVertex
        ? static_cast<int>((static_cast<size_t>(edgeIndex) + 1U) % n)
        : static_cast<int>((static_cast<size_t>(edgeIndex) + n - 1U) % n);

    if (std::find(allSelectedEdges.begin(), allSelectedEdges.end(), neighborEdge) == allSelectedEdges.end()) {
        return 0.0;
    }

    Vec2 p0, p1, tA, outA, q0, q1, tB, outB;
    double lenA = 0.0, lenB = 0.0;
    if (!detail::getPolygonEdgeFrame(parent.outerPolygon2D, edgeIndex, p0, p1, tA, outA, lenA) ||
        !detail::getPolygonEdgeFrame(parent.outerPolygon2D, neighborEdge, q0, q1, tB, outB, lenB)) {
        return 0.0;
    }

    // Interior angle alpha between edge and neighborEdge at shared corner
    const Vec2 dirAwayA = isEndVertex ? Vec2{-tA.x, -tA.y} : tA;
    const Vec2 dirAwayB = isEndVertex ? tB : Vec2{-tB.x, -tB.y};
    const double alphaRad = std::acos(std::clamp(detail::vDot(dirAwayA, dirAwayB), -1.0, 1.0));
    const double cotHalf = 1.0 / std::max(0.1, std::tan(0.5 * alphaRad));

    // Bend cylinder must stop at the adjacent edge's setback line so two bend cylinders never collide
    const double bendTrim = std::max(0.0, setbackMm * cotHalf);

    if (autoMiter && miterGapMm >= 0.0) {
        double trimA = 0.0, trimB = 0.0;
        if (detail::solveCornerTrimForGap(alphaRad, thicknessMm, miterGapMm, 0 /*Butt*/, 1.0, trimA, trimB)) {
            // Wall extends from bendTrim back toward corner up to trimA (so distance between adjacent walls == miterGapMm)
            outWallCornerExtensionMm = std::max(0.0, bendTrim - trimA);
        }
    }
    return bendTrim;
}

} // namespace

EdgeFlangeResult EdgeFlangeBuilder::apply(SheetMetalPart& part,
                                          const EdgeFlangeSpec& spec,
                                          const EdgeFlangeScanTarget* scanTarget,
                                          int sourceOpId) {
    const RuleValidationResult rv = ShopRuleCatalog::validateRule(part.activeRule);
    if (!rv.valid) return failEdge(rv.errorCode, rv.message);

    if (spec.edgeIndices.empty()) {
        return failEdge(QStringLiteral("ERR_SM_NO_EDGES"), QStringLiteral("Edge Flange requires >= 1 edge"));
    }
    if (!std::isfinite(spec.angleDeg) || spec.angleDeg <= 0.5 || spec.angleDeg >= 179.5) {
        return failEdge(QStringLiteral("ERR_SM_INVALID_ANGLE"),
                        QStringLiteral("Edge Flange angle must be strictly inside (0.5, 179.5) deg"));
    }
    if (spec.endCondition != EdgeFlangeEndCondition::UpToStl &&
        (!std::isfinite(spec.lengthMm) || spec.lengthMm <= 0.5)) {
        return failEdge(QStringLiteral("ERR_SM_INVALID_LENGTH"), QStringLiteral("Edge Flange length must be > 0.5 mm"));
    }
    if (spec.endCondition == EdgeFlangeEndCondition::UpToStl && (!scanTarget || !scanTarget->isValid())) {
        return failEdge(QStringLiteral("ERR_STL_TARGET_INVALID"),
                        QStringLiteral("Up-to-STL Edge Flange requires a valid ScanBvh target"));
    }

    FlangeFaceNode* parentPtr = part.findFlangeById(spec.parentFlangeId);
    if (!parentPtr || parentPtr->outerPolygon2D.size() < 3U) {
        return failEdge(QStringLiteral("ERR_SM_INVALID_PARENT_FLANGE"),
                        QStringLiteral("Parent flange not found or degenerate"));
    }

    const SheetMetalPart backup = part;
    const ShopRuleSpec& rule = part.activeRule;
    const double T = rule.thicknessMm;
    const double rIn = spec.localOverride.insideRadiusMm.value_or(rule.insideRadiusMm);
    const double kFac = spec.localOverride.kFactor.value_or(rule.kFactor);
    const BendAllowanceValues bv = BendMath::computeWithRule(rule, spec.angleDeg, rIn, kFac);
    if (!bv.valid) return failEdge(bv.errorCode, QStringLiteral("Invalid BendMath values for Edge Flange"));

    const double baseShift = BendMath::computeFlangePositionBaseShiftMm(spec.flangePosition, T, rIn, spec.angleDeg);
    const double parentSetback = bv.outsideSetbackMm - baseShift;
    const double ovsLength = (spec.endCondition == EdgeFlangeEndCondition::UpToStl)
        ? spec.lengthMm
        : BendMath::computeFlangeOuterVirtualSharpLength(spec.lengthMm, spec.lengthDatum, T, rIn, spec.angleDeg);
    const double defaultStraightLen = ovsLength - bv.outsideSetbackMm;
    if (spec.endCondition != EdgeFlangeEndCondition::UpToStl && defaultStraightLen <= 0.05) {
        return failEdge(QStringLiteral("ERR_SM_FLANGE_TOO_SHORT_FOR_RADIUS"),
                        QStringLiteral("Flange length too short to accommodate inside bend radius + thickness"));
    }

    // Snapshot original parent geometry before adding setbacks on selected edges
    const FlangeFaceNode origParent = *parentPtr;
    const size_t nEdges = origParent.outerPolygon2D.size();
    for (int eIdx : spec.edgeIndices) {
        if (eIdx < 0 || static_cast<size_t>(eIdx) >= nEdges) {
            part = backup;
            return failEdge(QStringLiteral("ERR_SM_EDGE_INDEX_OUT_OF_RANGE"),
                            QStringLiteral("Selected edge index out of range"));
        }
    }

    // Track base polygon modifications across all selected edges (applied in descending edge index order!)
    Poly2D modifiedParentPoly = origParent.outerPolygon2D;
    struct PartialSetbackInfo {
        double startInset = 0.0;
        double endInset = 0.0;
        double setback = 0.0;
        bool startRel = false;
        bool endRel = false;
        double relW = 0.0;
        double relD = 0.0;
    };
    std::map<int, PartialSetbackInfo> partialEdgeSetbacks;
    std::map<int, double> fullEdgeSetback;
    std::vector<FlangeFaceNode> newFlanges;
    std::vector<BendNode> newBends;
    double stlMinClr = 0.0;
    double stlMaxClr = 0.0;

    for (int eIdx : spec.edgeIndices) {
        Vec2 p0, p1, eTan, eOut;
        double eLen = 0.0;
        if (!detail::getPolygonEdgeFrame(origParent.outerPolygon2D, eIdx, p0, p1, eTan, eOut, eLen)) {
            part = backup;
            return failEdge(QStringLiteral("ERR_SM_DEGENERATE_EDGE"), QStringLiteral("Zero-length flange edge"));
        }

        double startInset = 0.0;
        double endInset = 0.0;
        double startBevel = 0.0;
        double endBevel = 0.0;
        if (const auto* ed = findProfileEdit(spec, eIdx)) {
            startInset = std::max(0.0, ed->startInsetMm);
            endInset = std::max(0.0, ed->endInsetMm);
            startBevel = std::max(0.0, ed->startBevelMm);
            endBevel = std::max(0.0, ed->endBevelMm);
        }

        double startWallExt = 0.0;
        double endWallExt = 0.0;
        const double startBendTrim = (startInset > 1e-4) ? 0.0
            : computeEdgeStraightStartEndTrim(origParent, eIdx, spec.edgeIndices, false,
                                              std::max(0.0, parentSetback), T, spec.miterGapMm, spec.autoMiter, startWallExt);
        const double endBendTrim = (endInset > 1e-4) ? 0.0
            : computeEdgeStraightStartEndTrim(origParent, eIdx, spec.edgeIndices, true,
                                              std::max(0.0, parentSetback), T, spec.miterGapMm, spec.autoMiter, endWallExt);

        const double sStart = std::max(startInset, startBendTrim);
        const double sEnd = eLen - std::max(endInset, endBendTrim);
        if (sEnd - sStart <= 1.0) {
            part = backup;
            return failEdge(QStringLiteral("ERR_SM_FLANGE_WIDTH_COLLAPSED"),
                            QStringLiteral("Flange width collapsed after insets/miter trims"));
        }

        const bool isPartial = (startInset > 1e-4 || endInset > 1e-4);
        const AutoReliefShape rShape = spec.reliefShapeOverride.value_or(rule.reliefShape);
        const double rRatio = spec.reliefRatioOverride.value_or(rule.reliefRatio);
        const double rWidth = std::max(0.5 * T, rRatio * T);
        const double minRelDepth = rule.minReliefDepthMm();
        const double rDepth = spec.forcedReliefDepthMm.has_value()
            ? *spec.forcedReliefDepthMm
            : std::max(minRelDepth, std::max(0.0, parentSetback) + 0.5 * T);

        if (isPartial) {
            partialEdgeSetbacks[eIdx] = {
                startInset, endInset, std::max(0.0, parentSetback),
                spec.autoReliefEnabled && startInset > 1e-4,
                spec.autoReliefEnabled && endInset > 1e-4,
                rWidth, rDepth
            };
        } else {
            fullEdgeSetback[eIdx] = parentSetback;
        }

        const Vec2 attachStart = detail::vAdd(p0, detail::vMul(sStart, eTan));
        const Vec2 attachEnd = detail::vAdd(p0, detail::vMul(sEnd, eTan));
        const double bendW = sEnd - sStart;
        const Vec2 pTan0 = detail::vSub(attachStart, detail::vMul(parentSetback, eOut));
        const Vec2 pTan1 = detail::vSub(attachEnd, detail::vMul(parentSetback, eOut));

        const Geometry::Plane childPlane = detail::makeFoldedChildPlane(
            origParent.localPlane, pTan0, pTan1, eOut, T, rIn, spec.angleDeg, spec.direction, 1.0);

        // Construct child 2D polygon in childPlane: x = height along flange (0..L_straight), y = along bend (0..bendW)
        Poly2D childPoly;
        std::vector<double> stlHeights;
        double effectiveOvsLen = ovsLength;

        if (spec.endCondition == EdgeFlangeEndCondition::UpToStl) {
            const Geometry::Point3 wStart = origParent.localPlane.toWorld3D(pTan0.x, pTan0.y);
            const Geometry::Point3 wEnd = origParent.localPlane.toWorld3D(pTan1.x, pTan1.y);
            // Reference ray origin lies on child outer plane shifted back to parent base plane level (x = -OSSB)
            const Geometry::Point3 refStart = childPlane.toWorld3D(-bv.outsideSetbackMm, 0.0);
            const Geometry::Point3 refEnd = childPlane.toWorld3D(-bv.outsideSetbackMm, bendW);
            QString stlErr;
            if (!sampleStlEdgeProfile(origParent.localPlane, refStart, refEnd,
                                      childPlane.xAxis(), childPlane.normal(),
                                      T, spec.weldGapMm, bv.outsideSetbackMm, *scanTarget,
                                      stlHeights, stlMinClr, stlMaxClr, &stlErr)) {
                (void)wStart;
                (void)wEnd;
                part = backup;
                return failEdge(stlErr.isEmpty() ? QStringLiteral("ERR_STL_NO_INTERSECTION") : stlErr,
                                QStringLiteral("Up-to-STL ray sampling failed"));
            }
            // Build sloped polygonal boundary in childPlane (x = straight height, y = width station)
            childPoly.push_back({0.0, 0.0});
            const size_t ns = stlHeights.size();
            double sumH = 0.0;
            for (size_t k = 0; k < ns; ++k) {
                const double yk = bendW * static_cast<double>(k) / static_cast<double>(ns - 1U);
                childPoly.push_back({stlHeights[k], yk});
                sumH += stlHeights[k];
            }
            childPoly.push_back({0.0, bendW});
            childPoly = detail::ensureCCW(std::move(childPoly));
            effectiveOvsLen = (sumH / static_cast<double>(ns)) + bv.outsideSetbackMm;
        } else {
            const double yLo = -startWallExt;
            const double yHi = bendW + endWallExt;
            childPoly = {
                {0.0, yLo},
                {defaultStraightLen, yLo + startBevel},
                {defaultStraightLen, yHi - endBevel},
                {0.0, yHi}
            };
            childPoly = detail::ensureCCW(std::move(childPoly));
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
        bn.bendAngleDeg = spec.angleDeg;
        bn.bendLineLengthMm = bendW;
        bn.bendAxisOrigin = origParent.localPlane.toWorld3D(pTan0.x, pTan0.y);
        bn.bendAxisDir = (origParent.localPlane.toWorld3D(pTan1.x, pTan1.y) - bn.bendAxisOrigin).normalized();
        bn.localOverride = spec.localOverride;
        bn.computedAllowanceMm = bv.bendAllowanceMm;
        bn.computedDeductionMm = bv.bendDeductionMm;
        bn.computedOssbMm = bv.outsideSetbackMm;

        FlangeFaceNode fn;
        fn.id = newFlangeId;
        fn.parentId = origParent.id;
        fn.parentBendId = newBendId;
        fn.sourceOpId = sourceOpId;
        fn.localPlane = childPlane;
        fn.outerPolygon2D = std::move(childPoly);
        fn.attachStartParent2D = attachStart;
        fn.attachEndParent2D = attachEnd;
        fn.attachOutwardParent2D = eOut;
        fn.parentSetbackMm = parentSetback;
        fn.ovsFlangeLengthMm = effectiveOvsLen;
        fn.bendWidthMm = bendW;
        fn.requiresRelief = isPartial;
        fn.hasReliefCut = isPartial && spec.autoReliefEnabled;
        fn.reliefDepthMm = fn.hasReliefCut ? rDepth : 0.0;
        fn.reliefWidthMm = fn.hasReliefCut ? rWidth : 0.0;
        fn.reliefShape = rShape;
        fn.reliefAtStart = fn.hasReliefCut && startInset > 1e-4;
        fn.reliefAtEnd = fn.hasReliefCut && endInset > 1e-4;
        fn.attachStartOffsetMm = startInset;
        fn.attachEndOffsetMm = endInset;
        fn.stlProfileHeightsMm = std::move(stlHeights);

        newBends.push_back(std::move(bn));
        newFlanges.push_back(std::move(fn));
    }

    // Apply full-edge setbacks first (preserving vertex count/indices), then partial-edge setbacks in descending eIdx order
    if (!fullEdgeSetback.empty() || !partialEdgeSetbacks.empty()) {
        auto isConvexCCW = [](const Poly2D& poly) {
            const size_t n = poly.size();
            if (n < 3U) return false;
            for (size_t i = 0; i < n; ++i) {
                const Vec2 a = poly[i];
                const Vec2 b = poly[(i + 1U) % n];
                const Vec2 c = poly[(i + 2U) % n];
                if (detail::vCross(detail::vSub(b, a), detail::vSub(c, b)) < -1e-6) return false;
            }
            return true;
        };
        const bool convexParent = isConvexCCW(origParent.outerPolygon2D);

        if (convexParent && partialEdgeSetbacks.empty()) {
            for (const auto& [eIdx, sb] : fullEdgeSetback) {
                if (sb <= 1e-6) continue;
                Vec2 p0, p1, eTan, eOut;
                double eLen = 0.0;
                if (detail::getPolygonEdgeFrame(origParent.outerPolygon2D, eIdx, p0, p1, eTan, eOut, eLen)) {
                    const Vec2 planePt = detail::vSub(p0, detail::vMul(sb, eOut));
                    const Vec2 keepNormal = {-eOut.x, -eOut.y};
                    modifiedParentPoly = detail::clipPolygonHalfPlane(modifiedParentPoly, planePt, keepNormal);
                }
            }
        } else {
            // Descending original edge index guarantees earlier insertions never shift remaining lower edge indices!
            for (int ei = static_cast<int>(nEdges) - 1; ei >= 0; --ei) {
                if (auto pit = partialEdgeSetbacks.find(ei); pit != partialEdgeSetbacks.end()) {
                    const auto& ps = pit->second;
                    modifiedParentPoly = detail::applyEdgeSetbackAndRelief(
                        modifiedParentPoly, ei, ps.startInset, ps.endInset, ps.setback,
                        ps.startRel, ps.endRel, ps.relW, ps.relD);
                } else if (auto fit = fullEdgeSetback.find(ei); fit != fullEdgeSetback.end()) {
                    if (std::abs(fit->second) > 1e-6) {
                        modifiedParentPoly = detail::applyEdgeSetbackAndRelief(
                            modifiedParentPoly, ei, 0.0, 0.0, fit->second, false, false, 0.0, 0.0);
                    }
                }
            }
        }
        // Also handle negative setback (BendOutside / extending parent outward) on pure convex path
        if (convexParent && partialEdgeSetbacks.empty()) {
            for (auto it = fullEdgeSetback.rbegin(); it != fullEdgeSetback.rend(); ++it) {
                if (it->second >= -1e-6) continue;
                modifiedParentPoly = detail::applyEdgeSetbackAndRelief(
                    modifiedParentPoly, it->first, 0.0, 0.0, it->second, false, false, 0.0, 0.0);
            }
        }
        modifiedParentPoly = detail::ensureCCW(std::move(modifiedParentPoly));
    }

    part.findFlangeById(origParent.id)->outerPolygon2D = modifiedParentPoly;
    std::vector<int> addedFIds, addedBIds;
    for (auto& bn : newBends) {
        addedBIds.push_back(bn.id);
        part.bendTree.push_back(std::move(bn));
    }
    for (auto& fn : newFlanges) {
        addedFIds.push_back(fn.id);
        part.flangeTree.push_back(std::move(fn));
    }

    std::vector<std::pair<int, TopoDS_Shape>> builtWalls;
    const TopoDS_Shape solid = detail::rebuildPartBRepFromFlanges(part, &builtWalls);
    if (solid.IsNull() || !BRepCheck_Analyzer(solid).IsValid()) {
        part = backup;
        return failEdge(QStringLiteral("ERR_SM_BREP_INVALID"),
                        QStringLiteral("Edge Flange produced invalid OCCT B-Rep solid"));
    }

    // Measure actual 3D BRepExtrema minimum gap between adjacent new flanges
    double minGap = 0.0;
    if (addedFIds.size() >= 2U) {
        double bestGap = std::numeric_limits<double>::infinity();
        for (size_t i = 0; i < builtWalls.size(); ++i) {
            if (std::find(addedFIds.begin(), addedFIds.end(), builtWalls[i].first) == addedFIds.end()) continue;
            for (size_t j = i + 1; j < builtWalls.size(); ++j) {
                if (std::find(addedFIds.begin(), addedFIds.end(), builtWalls[j].first) == addedFIds.end()) continue;
                const double d = detail::measureMinDistance3D(builtWalls[i].second, builtWalls[j].second);
                if (std::isfinite(d)) bestGap = std::min(bestGap, d);
            }
        }
        if (std::isfinite(bestGap)) minGap = bestGap;
    }

    part.foldedShape = solid;
    part.flatMetrics = detail::computeFlatMetricsQuick(part);

    EdgeFlangeResult res;
    res.valid = true;
    res.foldedShape = solid;
    res.addedFlangeIds = std::move(addedFIds);
    res.addedBendIds = std::move(addedBIds);
    res.measuredMinMiterGapMm = minGap;
    res.minStlClearanceMm = stlMinClr;
    res.maxStlClearanceMm = stlMaxClr;
    res.flatMetrics = part.flatMetrics;
    return res;
}

bool EdgeFlangeBuilder::updateFlangeDirect(SheetMetalPart& part,
                                           int flangeId,
                                           double newLengthMm,
                                           double newAngleDeg,
                                           QString* errorOut) {
    if (!std::isfinite(newLengthMm) || newLengthMm <= 0.5 ||
        !std::isfinite(newAngleDeg) || newAngleDeg <= 0.5 || newAngleDeg >= 179.5) {
        if (errorOut) *errorOut = QStringLiteral("ERR_SM_INVALID_DIRECT_EDIT");
        return false;
    }
    FlangeFaceNode* fn = part.findFlangeById(flangeId);
    if (!fn || fn->parentId < 0) {
        if (errorOut) *errorOut = QStringLiteral("ERR_SM_UNKNOWN_FLANGE");
        return false;
    }
    BendNode* bend = part.findBendById(fn->parentBendId);
    const FlangeFaceNode* parent = part.findFlangeById(fn->parentId);
    if (!bend || !parent) {
        if (errorOut) *errorOut = QStringLiteral("ERR_SM_MISSING_PARENT_BEND");
        return false;
    }

    const SheetMetalPart backup = part;
    const ShopRuleSpec& rule = part.activeRule;
    const double rIn = bend->effectiveRadiusMm(rule);
    const double kFac = bend->effectiveKFactor(rule);
    const BendAllowanceValues bv = BendMath::computeWithRule(rule, newAngleDeg, rIn, kFac);
    if (!bv.valid) {
        if (errorOut) *errorOut = bv.errorCode;
        return false;
    }

    const double newStraight = newLengthMm - bv.outsideSetbackMm;
    if (newStraight <= 0.1) {
        if (errorOut) *errorOut = QStringLiteral("ERR_SM_FLANGE_TOO_SHORT_FOR_RADIUS");
        return false;
    }

    bend->bendAngleDeg = newAngleDeg;
    bend->computedAllowanceMm = bv.bendAllowanceMm;
    bend->computedDeductionMm = bv.bendDeductionMm;
    bend->computedOssbMm = bv.outsideSetbackMm;

    const Vec2 outN = detail::vNorm(fn->attachOutwardParent2D);
    const Vec2 pTan0 = detail::vSub(fn->attachStartParent2D, detail::vMul(fn->parentSetbackMm, outN));
    const Vec2 pTan1 = detail::vSub(fn->attachEndParent2D, detail::vMul(fn->parentSetbackMm, outN));
    fn->localPlane = detail::makeFoldedChildPlane(
        parent->localPlane, pTan0, pTan1, outN, rule.thicknessMm, rIn, newAngleDeg, bend->direction, 1.0);
    fn->ovsFlangeLengthMm = newLengthMm;
    detail::propagateChildFlangePlanesBFS(part, fn->id);

    // Rescale x coordinates of child polygon from old max X to newStraight
    double oldMaxX = 0.0;
    for (const auto& p : fn->outerPolygon2D) oldMaxX = std::max(oldMaxX, p.x);
    if (oldMaxX > 1e-6) {
        const double scaleX = newStraight / oldMaxX;
        for (auto& p : fn->outerPolygon2D) p.x *= scaleX;
    }

    const TopoDS_Shape solid = detail::rebuildPartBRepFromFlanges(part);
    if (solid.IsNull() || !BRepCheck_Analyzer(solid).IsValid()) {
        part = backup;
        if (errorOut) *errorOut = QStringLiteral("ERR_SM_BREP_INVALID");
        return false;
    }
    part.foldedShape = solid;
    part.flatMetrics = detail::computeFlatMetricsQuick(part);
    return true;
}

} // namespace TubeCAD::SheetMetalCore
