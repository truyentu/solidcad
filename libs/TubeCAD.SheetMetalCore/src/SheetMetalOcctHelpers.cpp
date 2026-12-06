// libs/TubeCAD.SheetMetalCore/src/SheetMetalOcctHelpers.cpp
// Internal Layer-2 OCCT 7.9.0 B-Rep solid builders & FlangeTree synthesizer.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include "SheetMetalOcctHelpers.h"

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <ShapeFix_Face.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <queue>

namespace TubeCAD::SheetMetalCore::detail {

Geometry::Plane makeFoldedChildPlane(const Geometry::Plane& parentPlane,
                                     Vec2 tangentStartParent2D,
                                     Vec2 tangentEndParent2D,
                                     Vec2 outwardParent2D,
                                     double thicknessMm,
                                     double insideRadiusMm,
                                     double bendAngleDeg,
                                     BendDirection dir,
                                     double foldFactor) {
    const double f = std::clamp(foldFactor, 0.0, 1.0);
    const double thetaRad = bendAngleDeg * f * kDegToRad;
    const double sDir = (dir == BendDirection::Up) ? 1.0 : -1.0;

    const Geometry::Point3 p0 = parentPlane.toWorld3D(tangentStartParent2D.x, tangentStartParent2D.y);
    const Geometry::Point3 pOut = parentPlane.toWorld3D(
        tangentStartParent2D.x + outwardParent2D.x,
        tangentStartParent2D.y + outwardParent2D.y);
    const Geometry::Vector3 outDir = (pOut - p0).normalized();
    const Geometry::Vector3 nParent = parentPlane.normal().normalized();

    const double rOut = insideRadiusMm + thicknessMm;
    const double cAlongN = (sDir > 0.0) ? (thicknessMm + insideRadiusMm) : (-insideRadiusMm);
    const Geometry::Point3 centerWorld = p0 + nParent * cAlongN;

    const double c = std::cos(thetaRad);
    const double s = std::sin(thetaRad);
    const Geometry::Vector3 childOutDir = (outDir * c + nParent * (sDir * s)).normalized();
    const Geometry::Vector3 childNormal = (nParent * c - outDir * (sDir * s)).normalized();

    const Geometry::Point3 childOrigin = (sDir > 0.0)
        ? (centerWorld - childNormal * rOut)
        : (centerWorld + childNormal * insideRadiusMm);
    (void)tangentEndParent2D;
    return Geometry::Plane(childOrigin, childNormal, childOutDir);
}

TopoDS_Face makePlanarFace2D(const Geometry::Plane& plane,
                             const Poly2D& outerCCW,
                             const std::vector<Poly2D>& holesCW) {
    if (outerCCW.size() < 3U) return {};
    try {
        auto buildWire = [&](const Poly2D& pts) -> TopoDS_Wire {
            BRepBuilderAPI_MakeWire mw;
            for (size_t i = 0; i < pts.size(); ++i) {
                const Vec2 a = pts[i];
                const Vec2 b = pts[(i + 1U) % pts.size()];
                if (vLen(vSub(b, a)) <= 1e-5) continue;
                BRepBuilderAPI_MakeEdge me(plane.toWorld3D(a.x, a.y).toOcct(),
                                           plane.toWorld3D(b.x, b.y).toOcct());
                if (!me.IsDone()) return {};
                mw.Add(me.Edge());
            }
            return mw.IsDone() ? mw.Wire() : TopoDS_Wire{};
        };

        const TopoDS_Wire outerWire = buildWire(ensureCCW(outerCCW));
        if (outerWire.IsNull()) return {};

        const gp_Pln pln(plane.toOcctAx2());
        BRepBuilderAPI_MakeFace mkFace(pln, outerWire, Standard_True);
        if (!mkFace.IsDone()) return {};

        for (const auto& h : holesCW) {
            if (h.size() < 3U) continue;
            const TopoDS_Wire hw = buildWire(ensureCW(h));
            if (!hw.IsNull()) mkFace.Add(hw);
        }

        ShapeFix_Face fixer(mkFace.Face());
        fixer.FixOrientation();
        fixer.Perform();
        TopoDS_Face face = fixer.Face();
        GProp_GProps sp;
        BRepGProp::SurfaceProperties(face, sp);
        if (sp.Mass() <= 1e-6) face.Reverse();
        return face;
    } catch (const Standard_Failure&) {
        return {};
    }
}

TopoDS_Shape extrudePlanarPolygon(const Geometry::Plane& plane,
                                  const Poly2D& outerCCW,
                                  const std::vector<Poly2D>& holesCW,
                                  double depthPosMm,
                                  double depthNegMm) {
    const double total = depthPosMm + depthNegMm;
    if (total <= 1e-6) return {};
    const TopoDS_Face face = makePlanarFace2D(plane, outerCCW, holesCW);
    if (face.IsNull()) return {};
    try {
        const Geometry::Vector3 n = plane.normal().normalized();
        const gp_Vec nVec(n.x(), n.y(), n.z());
        TopoDS_Face startFace = face;
        if (std::abs(depthNegMm) > 1e-6) {
            gp_Trsf tr;
            tr.SetTranslation(-depthNegMm * nVec);
            BRepBuilderAPI_Transform xf(face, tr, Standard_True);
            if (!xf.IsDone()) return {};
            startFace = TopoDS::Face(xf.Shape());
        }
        BRepPrimAPI_MakePrism prism(startFace, total * nVec, Standard_True);
        if (!prism.IsDone() || prism.Shape().IsNull()) return {};
        return prism.Shape();
    } catch (const Standard_Failure&) {
        return {};
    }
}

namespace {

TopoDS_Shape buildArcBendPrism(const Geometry::Plane& parentPlane,
                               Vec2 tangentStartParent2D,
                               Vec2 tangentEndParent2D,
                               Vec2 outwardParent2D,
                               double cyInPlane,
                               double rInArc,
                               double rOutArc,
                               double bendAngleDeg,
                               BendDirection dir,
                               double overlapParentMm,
                               double overlapChildMm) {
    const double width = vLen(vSub(tangentEndParent2D, tangentStartParent2D));
    if (width <= 1e-4 || bendAngleDeg <= 0.1 || bendAngleDeg >= 359.0 ||
        rInArc <= 0.0 || rOutArc <= rInArc) {
        return {};
    }
    try {
        const Geometry::Point3 p0 = parentPlane.toWorld3D(tangentStartParent2D.x, tangentStartParent2D.y);
        const Geometry::Point3 p1 = parentPlane.toWorld3D(tangentEndParent2D.x, tangentEndParent2D.y);
        const Geometry::Vector3 axisDir = (p1 - p0).normalized();
        const Geometry::Point3 pOut = parentPlane.toWorld3D(
            tangentStartParent2D.x + outwardParent2D.x,
            tangentStartParent2D.y + outwardParent2D.y);
        const Geometry::Vector3 outDir = (pOut - p0).normalized();
        const Geometry::Vector3 nParent = parentPlane.normal().normalized();
        const Geometry::Plane csPlane(p0, outDir.cross(nParent).normalized(), outDir);

        const double sDir = (dir == BendDirection::Up) ? 1.0 : -1.0;
        const double thetaRad = bendAngleDeg * kDegToRad;
        auto arcPt = [&](double radius, double aRad) -> Vec2 {
            return {radius * std::sin(aRad), cyInPlane - sDir * radius * std::cos(aRad)};
        };

        const Vec2 outStart = arcPt(rOutArc, 0.0), outEnd = arcPt(rOutArc, thetaRad);
        const Vec2 inStart = arcPt(rInArc, 0.0), inEnd = arcPt(rInArc, thetaRad);
        const Vec2 endTan{std::cos(thetaRad), sDir * std::sin(thetaRad)};
        const Vec2 outStartExt{outStart.x - overlapParentMm, outStart.y};
        const Vec2 inStartExt{inStart.x - overlapParentMm, inStart.y};
        const Vec2 outEndExt = vAdd(outEnd, vMul(overlapChildMm, endTan));
        const Vec2 inEndExt = vAdd(inEnd, vMul(overlapChildMm, endTan));

        auto toPnt = [&](Vec2 q) -> gp_Pnt { return csPlane.toWorld3D(q.x, q.y).toOcct(); };
        auto addSeg = [&](BRepBuilderAPI_MakeWire& mw, Vec2 a, Vec2 b) -> bool {
            if (vLen(vSub(b, a)) <= 1e-6) return true;
            BRepBuilderAPI_MakeEdge me(toPnt(a), toPnt(b));
            if (!me.IsDone()) return false;
            mw.Add(me.Edge());
            return true;
        };
        auto addArc = [&](BRepBuilderAPI_MakeWire& mw, Vec2 a, Vec2 m, Vec2 b) -> bool {
            GC_MakeArcOfCircle ma(toPnt(a), toPnt(m), toPnt(b));
            if (!ma.IsDone()) return false;
            BRepBuilderAPI_MakeEdge me(ma.Value());
            if (!me.IsDone()) return false;
            mw.Add(me.Edge());
            return true;
        };
        auto addSweptArc = [&](BRepBuilderAPI_MakeWire& mw, double radius, double a0, double a1) -> bool {
            const int segs = (std::abs(a1 - a0) > 2.0) ? 2 : 1;
            for (int k = 0; k < segs; ++k) {
                const double t0 = a0 + (a1 - a0) * (static_cast<double>(k) / segs);
                const double t1 = a0 + (a1 - a0) * (static_cast<double>(k + 1) / segs);
                if (!addArc(mw, arcPt(radius, t0), arcPt(radius, 0.5 * (t0 + t1)), arcPt(radius, t1))) return false;
            }
            return true;
        };

        BRepBuilderAPI_MakeWire mw;
        if (!addSeg(mw, outStartExt, outStart) || !addSweptArc(mw, rOutArc, 0.0, thetaRad) ||
            !addSeg(mw, outEnd, outEndExt) || !addSeg(mw, outEndExt, inEndExt) ||
            !addSeg(mw, inEndExt, inEnd) || !addSweptArc(mw, rInArc, thetaRad, 0.0) ||
            !addSeg(mw, inStart, inStartExt) || !addSeg(mw, inStartExt, outStartExt) || !mw.IsDone()) {
            return {};
        }

        const gp_Pln pln(csPlane.toOcctAx2());
        BRepBuilderAPI_MakeFace mkFace(pln, mw.Wire(), Standard_True);
        if (!mkFace.IsDone()) return {};
        ShapeFix_Face fixer(mkFace.Face());
        fixer.FixOrientation();
        fixer.Perform();
        const gp_Vec extVec(axisDir.x() * width, axisDir.y() * width, axisDir.z() * width);
        BRepPrimAPI_MakePrism prism(fixer.Face(), extVec, Standard_True);
        return (prism.IsDone() && !prism.Shape().IsNull()) ? prism.Shape() : TopoDS_Shape{};
    } catch (const Standard_Failure&) {
        return {};
    }
}

} // namespace

TopoDS_Shape buildCylindricalBendSolid(const Geometry::Plane& parentPlane,
                                       Vec2 tangentStartParent2D,
                                       Vec2 tangentEndParent2D,
                                       Vec2 outwardParent2D,
                                       double thicknessMm,
                                       double insideRadiusMm,
                                       double bendAngleDeg,
                                       BendDirection dir,
                                       double overlapParentMm,
                                       double overlapChildMm) {
    const double cy = (dir == BendDirection::Up) ? (thicknessMm + insideRadiusMm) : (-insideRadiusMm);
    return buildArcBendPrism(parentPlane, tangentStartParent2D, tangentEndParent2D, outwardParent2D,
                             cy, insideRadiusMm, insideRadiusMm + thicknessMm, bendAngleDeg, dir,
                             overlapParentMm, overlapChildMm);
}

TopoDS_Shape buildCoaxialBendCutSolid(const Geometry::Plane& parentPlane,
                                      Vec2 tangentStartParent2D,
                                      Vec2 tangentEndParent2D,
                                      Vec2 outwardParent2D,
                                      double thicknessMm,
                                      double insideRadiusMm,
                                      double bendAngleDeg,
                                      BendDirection dir,
                                      double radialMarginMm) {
    const double cy = (dir == BendDirection::Up) ? (thicknessMm + insideRadiusMm) : (-insideRadiusMm);
    const double rInCut = std::max(0.05, insideRadiusMm - radialMarginMm);
    const double rOutCut = insideRadiusMm + thicknessMm + radialMarginMm;
    return buildArcBendPrism(parentPlane, tangentStartParent2D, tangentEndParent2D, outwardParent2D,
                             cy, rInCut, rOutCut, bendAngleDeg, dir, 1.0, 1.0);
}

TopoDS_Shape fuseSolidsSafe(const TopoDS_Shape& a, const TopoDS_Shape& b, double fuzzyMm) {
    if (a.IsNull()) return b;
    if (b.IsNull()) return a;
    try {
        BRepAlgoAPI_Fuse op(a, b);
        op.SetRunParallel(Standard_False);
        if (fuzzyMm > 0.0) op.SetFuzzyValue(fuzzyMm);
        op.Build();
        if (!op.IsDone() || op.Shape().IsNull()) return {};
        TopoDS_Shape res = op.Shape();
        validateOrFixSolid(res);
        return res;
    } catch (const Standard_Failure&) {
        return {};
    }
}

TopoDS_Shape cutSolidsSafe(const TopoDS_Shape& target, const TopoDS_Shape& tool, double fuzzyMm) {
    if (target.IsNull() || tool.IsNull()) return {};
    try {
        BRepAlgoAPI_Cut op(target, tool);
        op.SetRunParallel(Standard_False);
        if (fuzzyMm > 0.0) op.SetFuzzyValue(fuzzyMm);
        op.Build();
        if (!op.IsDone() || op.Shape().IsNull()) return {};
        TopoDS_Shape res = op.Shape();
        validateOrFixSolid(res);
        return res;
    } catch (const Standard_Failure&) {
        return {};
    }
}

bool validateOrFixSolid(TopoDS_Shape& shape) {
    if (shape.IsNull()) return false;
    if (BRepCheck_Analyzer(shape).IsValid() == Standard_True && computeSolidVolumeMm3(shape) > 1e-6) {
        return true;
    }
    try {
        ShapeFix_Shape fixer(shape);
        fixer.SetPrecision(1e-4);
        fixer.SetMaxTolerance(1e-2);
        fixer.Perform();
        TopoDS_Shape fixed = fixer.Shape();
        if (!fixed.IsNull() && BRepCheck_Analyzer(fixed).IsValid() == Standard_True &&
            computeSolidVolumeMm3(fixed) > 1e-6) {
            shape = fixed;
            return true;
        }
    } catch (const Standard_Failure&) {
    }
    return false;
}

double measureMinDistance3D(const TopoDS_Shape& a, const TopoDS_Shape& b) {
    if (a.IsNull() || b.IsNull()) return std::numeric_limits<double>::infinity();
    try {
        BRepExtrema_DistShapeShape ext(a, b);
        if (ext.IsDone() && ext.NbSolution() > 0 && std::isfinite(ext.Value())) {
            return ext.Value();
        }
    } catch (const Standard_Failure&) {
    }
    return std::numeric_limits<double>::infinity();
}

double computeSolidVolumeMm3(const TopoDS_Shape& shape) {
    if (shape.IsNull()) return 0.0;
    try {
        GProp_GProps props;
        BRepGProp::VolumeProperties(shape, props);
        const double v = std::abs(props.Mass());
        return std::isfinite(v) ? v : 0.0;
    } catch (const Standard_Failure&) {
        return 0.0;
    }
}

void propagateChildFlangePlanesBFS(SheetMetalPart& part, int startFlangeId) {
    if (part.flangeTree.empty()) return;
    const double T = part.activeRule.thicknessMm;
    std::map<int, std::vector<int>> childrenByParent;
    for (const auto& fn : part.flangeTree) {
        if (fn.parentId >= 0) childrenByParent[fn.parentId].push_back(fn.id);
    }
    std::queue<int> q;
    q.push(startFlangeId);
    while (!q.empty()) {
        const int pid = q.front();
        q.pop();
        const FlangeFaceNode* parent = part.findFlangeById(pid);
        if (!parent) continue;
        const Geometry::Plane pPlane = parent->localPlane;
        for (int cid : childrenByParent[pid]) {
            FlangeFaceNode* child = part.findFlangeById(cid);
            const BendNode* bend = child ? part.findBendById(child->parentBendId) : nullptr;
            if (!child || !bend) continue;
            const Vec2 outN = vNorm(child->attachOutwardParent2D);
            const Vec2 pTan0 = vSub(child->attachStartParent2D, vMul(child->parentSetbackMm, outN));
            const Vec2 pTan1 = vSub(child->attachEndParent2D, vMul(child->parentSetbackMm, outN));
            if (part.noBendsActive || bend->unfoldedInHistory || bend->edgeState == BendEdgeState::Rip) {
                const double ba = bend->computedAllowanceMm;
                child->localPlane = makeFoldedChildPlane(pPlane, vAdd(pTan0, vMul(ba, outN)),
                                                         vAdd(pTan1, vMul(ba, outN)), outN, T,
                                                         bend->effectiveRadiusMm(part.activeRule),
                                                         bend->bendAngleDeg, bend->direction, 0.0);
            } else {
                child->localPlane = makeFoldedChildPlane(pPlane, pTan0, pTan1, outN, T,
                                                         bend->effectiveRadiusMm(part.activeRule),
                                                         bend->bendAngleDeg, bend->direction, 1.0);
            }
            q.push(cid);
        }
    }
}

TopoDS_Shape rebuildPartBRepFromFlanges(const SheetMetalPart& part,
                                        std::vector<std::pair<int, TopoDS_Shape>>* outFlangeSolids) {
    if (part.flangeTree.empty()) return {};
    const double T = part.activeRule.thicknessMm;
    auto collectPlanarHoles = [](const FlangeFaceNode& fn) {
        std::vector<Poly2D> holes;
        for (const auto& op : fn.openings2D) {
            if (!op.spansBend && op.contourCW.size() >= 3U) holes.push_back(op.contourCW);
        }
        return holes;
    };

    const FlangeFaceNode& root = part.flangeTree[0];
    TopoDS_Shape combined = extrudePlanarPolygon(root.localPlane, root.outerPolygon2D, collectPlanarHoles(root), T, 0.0);
    if (combined.IsNull()) return {};
    if (outFlangeSolids) outFlangeSolids->push_back({root.id, combined});

    for (size_t i = 1; i < part.flangeTree.size(); ++i) {
        const FlangeFaceNode& fn = part.flangeTree[i];
        const FlangeFaceNode* parent = part.findFlangeById(fn.parentId);
        const BendNode* bend = part.findBendById(fn.parentBendId);
        if (!parent || !bend || bend->edgeState == BendEdgeState::Rip) continue;

        const double rIn = bend->effectiveRadiusMm(part.activeRule);
        const Vec2 outN = vNorm(fn.attachOutwardParent2D);
        const Vec2 pTan0 = vSub(fn.attachStartParent2D, vMul(fn.parentSetbackMm, outN));
        const Vec2 pTan1 = vSub(fn.attachEndParent2D, vMul(fn.parentSetbackMm, outN));

        const bool unfolded = part.noBendsActive || bend->unfoldedInHistory;
        if (!unfolded && bend->bendAngleDeg > 0.1) {
            const TopoDS_Shape bendSolid = buildCylindricalBendSolid(
                parent->localPlane, pTan0, pTan1, outN, T, rIn, bend->bendAngleDeg, bend->direction,
                0.002, fn.isRolledArcOnly ? 0.0 : 0.002);
            if (bendSolid.IsNull()) return {};
            combined = fuseSolidsSafe(combined, bendSolid);
            if (combined.IsNull()) return {};
        } else if (unfolded && bend->computedAllowanceMm > 1e-4) {
            const Poly2D strip = ensureCCW({
                vSub(pTan0, vMul(0.002, outN)), vAdd(pTan0, vMul(bend->computedAllowanceMm + 0.002, outN)),
                vAdd(pTan1, vMul(bend->computedAllowanceMm + 0.002, outN)), vSub(pTan1, vMul(0.002, outN))
            });
            const TopoDS_Shape stripSolid = extrudePlanarPolygon(parent->localPlane, strip, {}, T, 0.0);
            if (!stripSolid.IsNull()) combined = fuseSolidsSafe(combined, stripSolid);
        }

        if (!fn.isRolledArcOnly && fn.outerPolygon2D.size() >= 3U) {
            const TopoDS_Shape wallSolid = extrudePlanarPolygon(fn.localPlane, fn.outerPolygon2D, collectPlanarHoles(fn), T, 0.0);
            if (wallSolid.IsNull()) return {};
            if (outFlangeSolids) outFlangeSolids->push_back({fn.id, wallSolid});
            combined = fuseSolidsSafe(combined, wallSolid);
            if (combined.IsNull()) return {};
        }
    }

    // Re-apply bend-spanning Normal Cuts cleanly in both folded & unfolded states
    for (const auto& parent : part.flangeTree) {
        for (const auto& op : parent.openings2D) {
            if (!op.spansBend || op.contourCW.size() < 3U) continue;
            const BendNode* bend = (op.spannedBendId > 0) ? part.findBendById(op.spannedBendId) : nullptr;
            if (!bend) {
                for (const auto& b : part.bendTree) {
                    if (b.parentFlangeId == parent.id) { bend = &b; break; }
                }
            }
            const FlangeFaceNode* child = bend ? part.findFlangeById(bend->childFlangeId) : nullptr;
            if (!bend || !child) continue;
            if (part.noBendsActive || bend->unfoldedInHistory) {
                const TopoDS_Shape c = extrudePlanarPolygon(parent.localPlane, ensureCCW(op.contourCW), {}, T + 2.0, 2.0);
                if (!c.IsNull()) { const TopoDS_Shape n = cutSolidsSafe(combined, c); if (!n.IsNull()) combined = n; }
                continue;
            }
            const Vec2 outN = vNorm(child->attachOutwardParent2D);
            const Vec2 tan = vNorm(vSub(child->attachEndParent2D, child->attachStartParent2D));
            const Vec2 pTan0 = vSub(child->attachStartParent2D, vMul(child->parentSetbackMm, outN));
            double dMin = 1e30, dMax = -1e30, yMin = 1e30, yMax = -1e30;
            for (const Vec2& p : op.contourCW) {
                const Vec2 rel = vSub(p, pTan0);
                dMin = std::min(dMin, vDot(rel, outN)); dMax = std::max(dMax, vDot(rel, outN));
                yMin = std::min(yMin, vDot(rel, tan));  yMax = std::max(yMax, vDot(rel, tan));
            }
            const double ba = bend->computedAllowanceMm;
            if (dMin < -1e-4) {
                auto pt = [&](double d, double y) { return vAdd(pTan0, vAdd(vMul(d, outN), vMul(y, tan))); };
                const TopoDS_Shape pc = extrudePlanarPolygon(parent.localPlane, ensureCCW({pt(dMin, yMin), pt(0.5, yMin), pt(0.5, yMax), pt(dMin, yMax)}), {}, T + 2.0, 2.0);
                if (!pc.IsNull()) { const TopoDS_Shape n = cutSolidsSafe(combined, pc); if (!n.IsNull()) combined = n; }
            }
            if (dMax > ba + 1e-4) {
                const double cReach = dMax - ba;
                const TopoDS_Shape cc = extrudePlanarPolygon(child->localPlane, ensureCCW({{-0.5, yMin}, {cReach, yMin}, {cReach, yMax}, {-0.5, yMax}}), {}, T + 2.0, 2.0);
                if (!cc.IsNull()) { const TopoDS_Shape n = cutSolidsSafe(combined, cc); if (!n.IsNull()) combined = n; }
            }
            const TopoDS_Shape bc = buildCoaxialBendCutSolid(parent.localPlane, vAdd(pTan0, vMul(yMin, tan)),
                                                             vAdd(pTan0, vMul(yMax, tan)), outN, T,
                                                             bend->effectiveRadiusMm(part.activeRule), bend->bendAngleDeg, bend->direction, 1.0);
            if (!bc.IsNull()) { const TopoDS_Shape n = cutSolidsSafe(combined, bc); if (!n.IsNull()) combined = n; }
        }
    }

    // Re-apply physical Corner / Bend Bulge Relief cutouts on parent faces
    for (const auto& cr : part.cornerReliefs) {
        const FlangeFaceNode* tf = part.findFlangeById(cr.flangeId);
        const FlangeFaceNode* pf = (tf && tf->parentId >= 0) ? part.findFlangeById(tf->parentId) : &root;
        if (!pf) continue;
        const TopoDS_Shape rc = extrudePlanarPolygon(pf->localPlane, buildCornerReliefCutPoly2D(cr), {}, T + 2.0, 2.0);
        if (!rc.IsNull()) { const TopoDS_Shape n = cutSolidsSafe(combined, rc); if (!n.IsNull()) combined = n; }
    }

    for (const auto& fn : part.flangeTree) {
        for (const auto& tab : fn.tabs2D) {
            if (tab.tabPolyLocal2D.size() >= 3U) {
                const TopoDS_Shape ts = extrudePlanarPolygon(fn.localPlane, ensureCCW(tab.tabPolyLocal2D), {}, T, 0.0);
                if (!ts.IsNull()) combined = fuseSolidsSafe(combined, ts);
            }
        }
    }

    for (const auto& wc : part.weldedCorners) {
        if (!wc.weldBeadShape.IsNull()) combined = fuseSolidsSafe(combined, wc.weldBeadShape);
    }
    if (!validateOrFixSolid(combined)) return {};
    return combined;
}

} // namespace TubeCAD::SheetMetalCore::detail
