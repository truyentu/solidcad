// libs/TubeCAD.SheetMetalCore/src/FlatPatternEngine.cpp
// Layer 2 Live DFS Flat Pattern Engine (Fixed Face -> 2D Contour, Bend Lines, Etch, Tabs, Bend Notches)
// & Fast Inline Bend Table Editor (< 40 ms recompute).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/BendMath.h>
#include "FlatPatternUnion2D.h"
#include "SheetMetalOcctHelpers.h"

#include <BRep_Builder.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS_Compound.hxx>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <queue>

namespace TubeCAD::SheetMetalCore {

namespace {

struct Transform2D {
    Vec2 origin{0.0, 0.0};
    Vec2 xAxis{1.0, 0.0};
    Vec2 yAxis{0.0, 1.0};

    Vec2 mapPoint(Vec2 p) const noexcept {
        return {
            origin.x + p.x * xAxis.x + p.y * yAxis.x,
            origin.y + p.x * xAxis.y + p.y * yAxis.y
        };
    }

    Vec2 mapDir(Vec2 d) const noexcept {
        return {
            d.x * xAxis.x + d.y * yAxis.x,
            d.x * xAxis.y + d.y * yAxis.y
        };
    }
};

Poly2D transformPoly(const Transform2D& tf, const Poly2D& poly) {
    Poly2D out;
    out.reserve(poly.size());
    for (const Vec2& p : poly) out.push_back(tf.mapPoint(p));
    return out;
}

TopoDS_Shape rebuildPartBRepFastSingleFuse(const SheetMetalPart& part) {
    if (part.flangeTree.empty()) return {};
    const double T = part.activeRule.thicknessMm;
    try {
        // Fast watertight non-overlapping compound assembly for interactive < 40 ms Tri-View edits:
        // Zero overlap between tangent root/bend/wall solids -> exact volume, bbox, and BRepCheck valid!
        BRep_Builder builder;
        TopoDS_Compound comp;
        builder.MakeCompound(comp);

        const FlangeFaceNode& root = part.flangeTree[0];
        std::vector<Poly2D> rootHoles;
        for (const auto& op : root.openings2D) {
            if (!op.spansBend && op.contourCW.size() >= 3U) rootHoles.push_back(op.contourCW);
        }
        const TopoDS_Shape rootSolid = detail::extrudePlanarPolygon(root.localPlane, root.outerPolygon2D, rootHoles, T, 0.0);
        if (rootSolid.IsNull()) return {};
        builder.Add(comp, rootSolid);

        for (size_t i = 1; i < part.flangeTree.size(); ++i) {
            const FlangeFaceNode& fn = part.flangeTree[i];
            const FlangeFaceNode* parent = part.findFlangeById(fn.parentId);
            const BendNode* bend = part.findBendById(fn.parentBendId);
            if (!parent || !bend || bend->edgeState == BendEdgeState::Rip) continue;

            const double rIn = bend->effectiveRadiusMm(part.activeRule);
            const Vec2 outN = detail::vNorm(fn.attachOutwardParent2D);
            const Vec2 pTan0 = detail::vSub(fn.attachStartParent2D, detail::vMul(fn.parentSetbackMm, outN));
            const Vec2 pTan1 = detail::vSub(fn.attachEndParent2D, detail::vMul(fn.parentSetbackMm, outN));

            const double effAngle = (part.noBendsActive || bend->unfoldedInHistory) ? 0.0 : bend->bendAngleDeg;
            if (effAngle > 0.1) {
                const TopoDS_Shape bendSolid = detail::buildCylindricalBendSolid(
                    parent->localPlane, pTan0, pTan1, outN, T, rIn, effAngle, bend->direction,
                    0.0, 0.0);
                if (!bendSolid.IsNull()) builder.Add(comp, bendSolid);
            }
            if (!fn.isRolledArcOnly && fn.outerPolygon2D.size() >= 3U) {
                std::vector<Poly2D> holes;
                for (const auto& op : fn.openings2D) {
                    if (!op.spansBend && op.contourCW.size() >= 3U) holes.push_back(op.contourCW);
                }
                const TopoDS_Shape wallSolid = detail::extrudePlanarPolygon(fn.localPlane, fn.outerPolygon2D, holes, T, 0.0);
                if (!wallSolid.IsNull()) builder.Add(comp, wallSolid);
            }
        }
        for (const auto& wc : part.weldedCorners) {
            if (!wc.weldBeadShape.IsNull()) builder.Add(comp, wc.weldBeadShape);
        }
        return comp;
    } catch (const Standard_Failure&) {
    }
    return detail::rebuildPartBRepFromFlanges(part);
}

} // namespace

FlatPatternProjection2D FlatPatternEngine::computeFlatPattern(
    const SheetMetalPart& part,
    const FlatPatternOptions& opts) {
    const auto t0 = std::chrono::steady_clock::now();
    FlatPatternProjection2D out;
    out.grainDirectionDeg = opts.grainDirectionDeg;

    if (part.flangeTree.empty()) {
        out.errorCode = QStringLiteral("ERR_SM_EMPTY_FLANGE_TREE");
        out.errorMessage = QStringLiteral("Part contains no flanges to unfold");
        return out;
    }

    // Build parent -> children adjacency list
    std::map<int, std::vector<const FlangeFaceNode*>> childrenByParent;
    for (const auto& fn : part.flangeTree) {
        if (fn.parentId >= 0) childrenByParent[fn.parentId].push_back(&fn);
    }

    const FlangeFaceNode* root = part.findFlangeById(opts.fixedFlangeId);
    if (!root) root = &part.flangeTree[0];

    std::map<int, Transform2D> flatFrameByFlange;
    flatFrameByFlange[root->id] = Transform2D{};

    std::vector<Poly2D> unionPolys;
    std::vector<Poly2D> notchCutPolys;

    auto registerFlange = [&](const FlangeFaceNode& fn, const Transform2D& tf) {
        if (!fn.isRolledArcOnly && fn.outerPolygon2D.size() >= 3U) {
            Poly2D flatPoly = detail::ensureCCW(transformPoly(tf, fn.outerPolygon2D));
            FlatFlangePatch2D patch;
            patch.flangeId = fn.id;
            patch.parentFlangeId = fn.parentId;
            patch.parentBendId = fn.parentBendId;
            patch.polygonCCW = flatPoly;
            out.flangePatches.push_back(std::move(patch));
            unionPolys.push_back(std::move(flatPoly));
        }
        // Transform openings (holes, slots, normal cuts)
        for (const auto& op : fn.openings2D) {
            CutOpening2D flatOp = op;
            flatOp.center = tf.mapPoint(op.center);
            if (op.contourCW.size() >= 3U) {
                flatOp.contourCW = detail::ensureCW(transformPoly(tf, op.contourCW));
                out.innerCutLoopsCW.push_back(flatOp.contourCW);
            } else if (op.kind == CutOpeningKind::Circle && op.radiusMm > 0.05) {
                Poly2D circ;
                const int segs = 24;
                for (int k = 0; k < segs; ++k) {
                    const double ang = -2.0 * detail::kPi * static_cast<double>(k) / segs;
                    circ.push_back({flatOp.center.x + op.radiusMm * std::cos(ang),
                                    flatOp.center.y + op.radiusMm * std::sin(ang)});
                }
                flatOp.contourCW = detail::ensureCW(std::move(circ));
                out.innerCutLoopsCW.push_back(flatOp.contourCW);
            }
            out.flatOpenings.push_back(std::move(flatOp));
        }
        // Transform tab protrusions (slightly overlap host edge by 0.05 mm for clean union!)
        if (opts.includeTabProtrusions) {
            for (const auto& tab : fn.tabs2D) {
                if (tab.tabPolyLocal2D.size() >= 3U) {
                    const Vec2 outDir = detail::vNorm(tab.outwardDirLocal2D);
                    const Vec2 tanDir = detail::vNorm(detail::vSub(tab.edgeEndLocal2D, tab.edgeStartLocal2D));
                    const Vec2 mid = detail::vMul(0.5, detail::vAdd(tab.edgeStartLocal2D, tab.edgeEndLocal2D));
                    const double hl = 0.5 * tab.tabLengthMm;
                    const Poly2D overlapTab = detail::ensureCCW({
                        detail::vAdd(mid, detail::vAdd(detail::vMul(-hl, tanDir), detail::vMul(-0.05, outDir))),
                        detail::vAdd(mid, detail::vAdd(detail::vMul(hl, tanDir), detail::vMul(-0.05, outDir))),
                        detail::vAdd(mid, detail::vAdd(detail::vMul(hl, tanDir), detail::vMul(tab.tabHeightMm, outDir))),
                        detail::vAdd(mid, detail::vAdd(detail::vMul(-hl, tanDir), detail::vMul(tab.tabHeightMm, outDir)))
                    });
                    unionPolys.push_back(detail::ensureCCW(transformPoly(tf, overlapTab)));
                }
            }
        }
    };

    registerFlange(*root, flatFrameByFlange[root->id]);

    // BFS/DFS unfolding through flangeTree
    std::queue<int> q;
    q.push(root->id);
    while (!q.empty()) {
        const int curId = q.front();
        q.pop();
        const Transform2D parentTf = flatFrameByFlange[curId];

        auto it = childrenByParent.find(curId);
        if (it == childrenByParent.end()) continue;
        for (const FlangeFaceNode* child : it->second) {
            const BendNode* bend = part.findBendById(child->parentBendId);
            if (!bend) continue;

            const double effR = bend->effectiveRadiusMm(part.activeRule);
            const double effK = bend->effectiveKFactor(part.activeRule);
            const double ba = (bend->computedAllowanceMm > 1e-9 || bend->isHem)
                ? bend->computedAllowanceMm
                : BendMath::compute(part.activeRule.thicknessMm, effR, effK, bend->bendAngleDeg).bendAllowanceMm;

            const Vec2 outLocal = detail::vNorm(child->attachOutwardParent2D);
            const Vec2 tanLocal = detail::vNorm(detail::vSub(child->attachEndParent2D, child->attachStartParent2D));
            const Vec2 pTan0Local = detail::vSub(child->attachStartParent2D, detail::vMul(child->parentSetbackMm, outLocal));
            const Vec2 pTan1Local = detail::vSub(child->attachEndParent2D, detail::vMul(child->parentSetbackMm, outLocal));

            const Vec2 outFlat = detail::vNorm(parentTf.mapDir(outLocal));
            const Vec2 tanFlat = detail::vNorm(parentTf.mapDir(tanLocal));
            const Vec2 pTan0Flat = parentTf.mapPoint(pTan0Local);
            const Vec2 pTan1Flat = parentTf.mapPoint(pTan1Local);

            FlatBendLine2D bl;
            bl.bendId = bend->id;
            bl.sequenceOrder = bend->sequenceOrder;
            bl.isBendUp = (bend->direction == BendDirection::Up);
            bl.isRip = (bend->edgeState == BendEdgeState::Rip);
            bl.angleDeg = bend->bendAngleDeg;
            bl.insideRadiusMm = effR;
            bl.kFactor = effK;
            bl.bendAllowanceMm = ba;
            bl.bendDeductionMm = bend->computedDeductionMm;
            bl.normalDir = outFlat;
            bl.halfStripWidthMm = 0.5 * std::max(0.0, ba);
            bl.p0 = detail::vAdd(pTan0Flat, detail::vMul(0.5 * ba, outFlat));
            bl.p1 = detail::vAdd(pTan1Flat, detail::vMul(0.5 * ba, outFlat));
            out.bendLines.push_back(bl);

            if (bend->edgeState == BendEdgeState::Rip) continue;

            // Bend strip rectangle (overlap 0.005 mm into parent & child for watertight 2D boolean union)
            if (ba > 1e-4) {
                const double ov = 0.005;
                Poly2D strip = detail::ensureCCW({
                    detail::vSub(pTan0Flat, detail::vMul(ov, outFlat)),
                    detail::vSub(pTan1Flat, detail::vMul(ov, outFlat)),
                    detail::vAdd(pTan1Flat, detail::vMul(ba + ov, outFlat)),
                    detail::vAdd(pTan0Flat, detail::vMul(ba + ov, outFlat))
                });
                unionPolys.push_back(std::move(strip));
            }

            // Bend Notches (flat-only V / Circular / Rectangular cutouts at both bend ends)
            if (opts.includeBendNotches) {
                for (const auto& nr : part.bendNotches) {
                    if (nr.bendId == -1 || nr.bendId == bend->id) {
                        const Vec2 along = detail::vNorm(detail::vSub(bl.p1, bl.p0));
                        notchCutPolys.push_back(detail::buildBendNotchCutPoly(bl.p0, along, bl.normalDir, nr));
                        notchCutPolys.push_back(detail::buildBendNotchCutPoly(bl.p1, {-along.x, -along.y}, bl.normalDir, nr));
                        out.bendNotchCount += 2;
                    }
                }
            }

            Transform2D childTf;
            childTf.origin = detail::vAdd(pTan0Flat, detail::vMul(ba, outFlat));
            childTf.xAxis = outFlat;
            childTf.yAxis = tanFlat;
            flatFrameByFlange[child->id] = childTf;

            registerFlange(*child, childTf);
            q.push(child->id);
        }
    }

    // Apply physical Corner / Bend Bulge Relief cutouts into flat 2D outer boundary
    for (const auto& cr : part.cornerReliefs) {
        const FlangeFaceNode* tf = part.findFlangeById(cr.flangeId);
        const int hostId = (tf && tf->parentId >= 0) ? tf->parentId : root->id;
        auto fIt = flatFrameByFlange.find(hostId);
        if (fIt == flatFrameByFlange.end()) continue;
        const Poly2D cutLocal = detail::buildCornerReliefCutPoly2D(cr);
        if (cutLocal.size() >= 3U) {
            notchCutPolys.push_back(detail::ensureCCW(transformPoly(fIt->second, cutLocal)));
        }
    }

    // Transform Laser Etch strokes isometrically into flat 2D space
    for (const auto& etch : part.etchStrokes) {
        auto it = flatFrameByFlange.find(etch.hostFlangeId);
        if (it == flatFrameByFlange.end() || etch.pointsLocal2D.size() < 2U) continue;
        std::vector<Vec2> flatStroke;
        flatStroke.reserve(etch.pointsLocal2D.size());
        for (const Vec2& p : etch.pointsLocal2D) {
            flatStroke.push_back(it->second.mapPoint(p));
        }
        out.etchPolylines.push_back(std::move(flatStroke));
    }

    // Sort bend lines by sequence order
    std::sort(out.bendLines.begin(), out.bendLines.end(), [](const FlatBendLine2D& a, const FlatBendLine2D& b) {
        return (a.sequenceOrder != b.sequenceOrder) ? (a.sequenceOrder < b.sequenceOrder) : (a.bendId < b.bendId);
    });

    // Build merged CCW outer boundary
    if (opts.buildMergedOuterContour) {
        out.outerBoundaryCCW = detail::computeMergedOuterBoundary2D(unionPolys, notchCutPolys);
    }

    // Compute exact flat bounding box over outer boundary + all patches
    double minX = std::numeric_limits<double>::max();
    double maxX = std::numeric_limits<double>::lowest();
    double minY = std::numeric_limits<double>::max();
    double maxY = std::numeric_limits<double>::lowest();
    auto expand = [&](const Poly2D& poly) {
        for (const Vec2& p : poly) {
            minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
            minY = std::min(minY, p.y); maxY = std::max(maxY, p.y);
        }
    };
    if (!out.outerBoundaryCCW.empty()) expand(out.outerBoundaryCCW);
    for (const auto& up : unionPolys) expand(up);

    if (minX <= maxX && minY <= maxY) {
        out.minX = minX; out.maxX = maxX;
        out.minY = minY; out.maxY = maxY;
        const double sx = maxX - minX;
        const double sy = maxY - minY;
        out.blankLengthMm = std::max(sx, sy);
        out.blankWidthMm = std::min(sx, sy);
        out.valid = true;
    } else {
        out.errorCode = QStringLiteral("ERR_SM_FLAT_BOUNDS_EMPTY");
        out.errorMessage = QStringLiteral("Flat pattern projection produced empty bounds");
    }

    const auto t1 = std::chrono::steady_clock::now();
    out.computeTimeMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return out;
}

InlineBendEditResult FlatPatternEngine::editBendInline(
    SheetMetalPart& part,
    const InlineBendEditSpec& edit,
    const FlatPatternOptions& flatOpts) {
    const auto t0 = std::chrono::steady_clock::now();
    InlineBendEditResult res;

    BendNode* targetBend = part.findBendById(edit.bendId);
    if (!targetBend) {
        res.errorCode = QStringLiteral("ERR_SM_BEND_NOT_FOUND");
        res.errorMessage = QStringLiteral("Bend ID %1 not found").arg(edit.bendId);
        return res;
    }

    if (edit.insideRadiusMm.has_value() && (!std::isfinite(*edit.insideRadiusMm) || *edit.insideRadiusMm <= 0.05)) {
        res.errorCode = QStringLiteral("ERR_INVALID_SM_RULE");
        res.errorMessage = QStringLiteral("Inside bend radius must be finite and > 0.05 mm");
        return res;
    }
    if (edit.kFactor.has_value() && (!std::isfinite(*edit.kFactor) || *edit.kFactor <= 0.0 || *edit.kFactor >= 1.0)) {
        res.errorCode = QStringLiteral("ERR_INVALID_SM_RULE");
        res.errorMessage = QStringLiteral("K-Factor must lie strictly in (0, 1)");
        return res;
    }

    const bool geom3DChanged = edit.insideRadiusMm.has_value() || edit.edgeState.has_value();

    if (edit.insideRadiusMm.has_value()) targetBend->localOverride.insideRadiusMm = *edit.insideRadiusMm;
    if (edit.kFactor.has_value()) targetBend->localOverride.kFactor = *edit.kFactor;
    if (edit.edgeState.has_value()) targetBend->edgeState = *edit.edgeState;

    if (edit.sequenceOrder.has_value() && *edit.sequenceOrder > 0) {
        const int oldSeq = targetBend->sequenceOrder;
        const int newSeq = *edit.sequenceOrder;
        if (edit.swapSequenceWithExisting && oldSeq != newSeq) {
            for (auto& other : part.bendTree) {
                if (other.id != targetBend->id && other.sequenceOrder == newSeq) {
                    other.sequenceOrder = oldSeq;
                    break;
                }
            }
        }
        targetBend->sequenceOrder = newSeq;
    }

    const double T = part.activeRule.thicknessMm;
    const double oldOssb = targetBend->computedOssbMm;
    const double effR = targetBend->effectiveRadiusMm(part.activeRule);
    const double effK = targetBend->effectiveKFactor(part.activeRule);
    const BendAllowanceValues bv = BendMath::compute(T, effR, effK, targetBend->bendAngleDeg);
    targetBend->computedAllowanceMm = bv.bendAllowanceMm;
    targetBend->computedDeductionMm = bv.bendDeductionMm;
    targetBend->computedOssbMm = bv.outsideSetbackMm;

    if (geom3DChanged) {
        const double deltaOssb = targetBend->computedOssbMm - oldOssb;
        FlangeFaceNode* child = part.findFlangeById(targetBend->childFlangeId);
        FlangeFaceNode* parent = part.findFlangeById(targetBend->parentFlangeId);
        if (child && parent) {
            if (child->parentSetbackMm > 1e-4 && std::abs(deltaOssb) > 1e-6) {
                detail::shiftParentEdgeForSetbackDelta(*parent, *child, child->parentSetbackMm, deltaOssb);
                child->parentSetbackMm = std::max(0.0, child->parentSetbackMm + deltaOssb);
            }
            if (!child->isRolledArcOnly && !child->isHemReturn &&
                child->ovsFlangeLengthMm > 1e-4 && std::abs(deltaOssb) > 1e-6) {
                double oldMaxX = 0.0;
                for (const Vec2& p : child->outerPolygon2D) oldMaxX = std::max(oldMaxX, p.x);
                const double newStraight = std::max(0.2, child->ovsFlangeLengthMm - targetBend->computedOssbMm);
                if (oldMaxX > 1e-6) {
                    const double scaleX = newStraight / oldMaxX;
                    for (Vec2& p : child->outerPolygon2D) p.x *= scaleX;
                }
            }
            detail::propagateChildFlangePlanesBFS(part, parent->id);
        }
        const TopoDS_Shape rebuilt = rebuildPartBRepFastSingleFuse(part);
        if (!rebuilt.IsNull()) {
            part.foldedShape = rebuilt;
        }
    }

    res.flatPattern = computeFlatPattern(part, flatOpts);
    part.flatMetrics.valid = res.flatPattern.valid;
    part.flatMetrics.developedLengthMm = res.flatPattern.blankLengthMm;
    part.flatMetrics.developedWidthMm = res.flatPattern.blankWidthMm;
    part.flatMetrics.bendCount = static_cast<int>(part.bendTree.size());

    const auto t1 = std::chrono::steady_clock::now();
    res.totalRecomputeMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    res.updatedAllowanceMm = targetBend->computedAllowanceMm;
    res.updatedDeductionMm = targetBend->computedDeductionMm;
    res.ok = res.flatPattern.valid;
    if (!res.ok) {
        res.errorCode = res.flatPattern.errorCode;
        res.errorMessage = res.flatPattern.errorMessage;
    }
    return res;
}

} // namespace TubeCAD::SheetMetalCore
