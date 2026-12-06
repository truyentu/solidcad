// libs/TubeCAD.SheetMetalCore/src/JogAndSketchedBendBuilder.cpp
// Layer 2 Jog (S-Bend + Fix Projected Length, R75) & Sketched Bend (4 Positions, R76, GB-SM-08).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/JogAndSketchedBendBuilder.h>
#include "SheetMetalOcctHelpers.h"

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <ShapeFix_Face.hxx>
#include <Standard_Failure.hxx>
#include <gp_Pln.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::SheetMetalCore {

namespace {

JogOrSketchedBendResult failOp(const QString& code, const QString& msg) {
    JogOrSketchedBendResult r;
    r.valid = false;
    r.errorCode = code;
    r.errorMessage = msg;
    return r;
}

struct LineBounds2D {
    double sMin = 0.0; // along bend line direction t
    double sMax = 0.0;
    double nMin = 0.0; // along normal direction pointing from fixed side -> movable side
    double nMax = 0.0;
};

LineBounds2D projectPolyToBendFrame(const Poly2D& poly, Vec2 origin, Vec2 tDir, Vec2 mDir) {
    LineBounds2D b;
    b.sMin = b.nMin = std::numeric_limits<double>::max();
    b.sMax = b.nMax = std::numeric_limits<double>::lowest();
    for (const auto& p : poly) {
        const Vec2 rel = detail::vSub(p, origin);
        const double s = detail::vDot(rel, tDir);
        const double n = detail::vDot(rel, mDir);
        b.sMin = std::min(b.sMin, s);
        b.sMax = std::max(b.sMax, s);
        b.nMin = std::min(b.nMin, n);
        b.nMax = std::max(b.nMax, n);
    }
    return b;
}

bool appendSeg2D(BRepBuilderAPI_MakeWire& mw, const Geometry::Plane& pl, Vec2 a, Vec2 b) {
    if (detail::vLen(detail::vSub(b, a)) <= 1e-6) return true;
    BRepBuilderAPI_MakeEdge me(pl.toWorld3D(a.x, a.y).toOcct(), pl.toWorld3D(b.x, b.y).toOcct());
    if (!me.IsDone()) return false;
    mw.Add(me.Edge());
    return true;
}

bool appendArc2D(BRepBuilderAPI_MakeWire& mw, const Geometry::Plane& pl, Vec2 a, Vec2 m, Vec2 b) {
    if (detail::vLen(detail::vSub(b, a)) <= 1e-6) return true;
    GC_MakeArcOfCircle ma(pl.toWorld3D(a.x, a.y).toOcct(),
                          pl.toWorld3D(m.x, m.y).toOcct(),
                          pl.toWorld3D(b.x, b.y).toOcct());
    if (!ma.IsDone()) return false;
    BRepBuilderAPI_MakeEdge me(ma.Value());
    if (!me.IsDone()) return false;
    mw.Add(me.Edge());
    return true;
}

TopoDS_Shape extrudeCrossSection(const Geometry::Plane& csPlane,
                                 BRepBuilderAPI_MakeWire& wire,
                                 const Geometry::Vector3& extrudeDir,
                                 double widthMm) {
    if (!wire.IsDone()) return {};
    try {
        const gp_Pln pln(csPlane.toOcctAx2());
        BRepBuilderAPI_MakeFace mkFace(pln, wire.Wire(), Standard_True);
        if (!mkFace.IsDone()) return {};
        ShapeFix_Face fixer(mkFace.Face());
        fixer.FixOrientation();
        fixer.Perform();
        const gp_Vec extVec(extrudeDir.x() * widthMm, extrudeDir.y() * widthMm, extrudeDir.z() * widthMm);
        BRepPrimAPI_MakePrism prism(fixer.Face(), extVec, Standard_True);
        if (!prism.IsDone() || prism.Shape().IsNull()) return {};
        TopoDS_Shape solid = prism.Shape();
        detail::validateOrFixSolid(solid);
        return solid;
    } catch (const Standard_Failure&) {
        return {};
    }
}

} // namespace

JogOrSketchedBendResult JogAndSketchedBendBuilder::applyJog(SheetMetalPart& part,
                                                            const JogSpec& spec,
                                                            int sourceOpId) {
    const RuleValidationResult rv = ShopRuleCatalog::validateRule(part.activeRule);
    if (!rv.valid) return failOp(rv.errorCode, rv.message);

    FlangeFaceNode* hostPtr = part.findFlangeById(spec.hostFlangeId);
    if (!hostPtr || hostPtr->outerPolygon2D.size() < 3U) {
        return failOp(QStringLiteral("ERR_SM_INVALID_HOST_FLANGE"), QStringLiteral("Jog host flange not found"));
    }
    if (!std::isfinite(spec.offsetDistanceMm) || spec.offsetDistanceMm <= 0.0 ||
        !std::isfinite(spec.jogAngleDeg) || spec.jogAngleDeg <= 1.0 || spec.jogAngleDeg >= 179.0) {
        return failOp(QStringLiteral("ERR_SM_INVALID_JOG_PARAMS"),
                      QStringLiteral("Jog offset must be > 0 and angle in (1, 179) deg"));
    }

    const ShopRuleSpec& rule = part.activeRule;
    const double T = rule.thicknessMm;
    const double rIn = spec.localOverride.insideRadiusMm.value_or(rule.insideRadiusMm);
    const double kFac = spec.localOverride.kFactor.value_or(rule.kFactor);
    const BendAllowanceValues bv = BendMath::computeWithRule(rule, spec.jogAngleDeg, rIn, kFac);
    if (!bv.valid) return failOp(bv.errorCode, QStringLiteral("Invalid BendMath for Jog"));

    double hOverall = spec.offsetDistanceMm;
    if (spec.dimensionMode == JogOffsetDimension::OutsideOffset) {
        hOverall = spec.offsetDistanceMm + T;
    } else if (spec.dimensionMode == JogOffsetDimension::InsideOffset) {
        hOverall = spec.offsetDistanceMm + 2.0 * T;
    }

    const double minH = BendMath::computeMinJogOverallHeightMm(T, rIn, spec.jogAngleDeg);
    if (!std::isfinite(minH) || hOverall + 1e-6 < minH) {
        return failOp(QStringLiteral("ERR_JOG_OFFSET_TOO_SMALL"),
                      QStringLiteral("Jog overall height %1 mm < minimum non-self-intersecting height %2 mm")
                          .arg(hOverall, 0, 'f', 3).arg(minH, 0, 'f', 3));
    }

    const Vec2 lineVec = detail::vSub(spec.lineEndLocal2D, spec.lineStartLocal2D);
    if (detail::vLen(lineVec) <= 1e-4) {
        return failOp(QStringLiteral("ERR_SM_DEGENERATE_JOG_LINE"), QStringLiteral("Jog sketch line has zero length"));
    }
    Vec2 tDir = detail::vNorm(lineVec);
    Vec2 mDir = {tDir.y, -tDir.x}; // Right-handed: mDir x tDir = +1 (matches nParent x mDir = tDir)
    // Ensure mDir points AWAY from fixedSidePointLocal2D (so fixed side has n < 0, movable side has n > 0)
    if (detail::vDot(detail::vSub(spec.fixedSidePointLocal2D, spec.lineStartLocal2D), mDir) > 0.0) {
        mDir = {-mDir.x, -mDir.y};
        tDir = {-tDir.x, -tDir.y};
    }

    const LineBounds2D bounds = projectPolyToBendFrame(hostPtr->outerPolygon2D, spec.lineStartLocal2D, tDir, mDir);
    const double widthMm = bounds.sMax - bounds.sMin;
    const double origProjSpan = bounds.nMax - bounds.nMin;
    if (widthMm <= 0.5 || bounds.nMin >= -1.0 || bounds.nMax <= 1.0) {
        return failOp(QStringLiteral("ERR_SM_JOG_LINE_OUTSIDE_PLATE"),
                      QStringLiteral("Jog line must split the host plate into fixed and movable sides"));
    }

    const double rad = spec.jogAngleDeg * detail::kDegToRad;
    const double sinA = std::sin(rad);
    const double cosA = std::cos(rad);
    const double rMidSum = 2.0 * rIn + T;
    const double webStraight = std::max(0.0, (hOverall - T - rMidSum * (1.0 - cosA)) / sinA);
    const double horizConsumed = rMidSum * sinA + webStraight * cosA;
    const double stepHeight = hOverall - T;

    // Bend start position along mDir relative to jog line (n = 0) according to JogPosition
    double bend1StartN = 0.0;
    switch (spec.jogPosition) {
    case JogPosition::BendCenterline: bend1StartN = -0.5 * bv.bendAllowanceMm; break;
    case JogPosition::MaterialInside: bend1StartN = -bv.outsideSetbackMm; break;
    case JogPosition::MaterialOutside: bend1StartN = -(bv.outsideSetbackMm - T / sinA); break;
    case JogPosition::BendOutside: bend1StartN = 0.0; break;
    }

    const double fixedLen = bend1StartN - bounds.nMin;
    if (fixedLen <= 0.5) {
        return failOp(QStringLiteral("ERR_SM_JOG_FIXED_LEG_TOO_SHORT"),
                      QStringLiteral("Fixed leg too short for Jog bend setback"));
    }

    double movableEndN = bounds.nMax;
    double movableLen = 0.0;
    if (spec.fixProjectedLength) {
        movableLen = bounds.nMax - (bend1StartN + horizConsumed);
        if (movableLen <= 0.5) {
            return failOp(QStringLiteral("ERR_SM_JOG_MOVABLE_LEG_TOO_SHORT"),
                          QStringLiteral("Movable leg too short for Jog projected length"));
        }
        movableEndN = bounds.nMax;
    } else {
        // Preserve original flat length: fixedLen + 2*BA + webStraight + movableLen == origProjSpan
        movableLen = origProjSpan - fixedLen - 2.0 * bv.bendAllowanceMm - webStraight;
        if (movableLen <= 0.5) {
            return failOp(QStringLiteral("ERR_SM_JOG_MOVABLE_LEG_TOO_SHORT"),
                          QStringLiteral("Not enough material on movable side for Jog"));
        }
        movableEndN = bend1StartN + horizConsumed + movableLen;
    }

    const double lFlat = fixedLen + webStraight + movableLen + 2.0 * bv.bendAllowanceMm;
    const double projSpan = movableEndN - bounds.nMin;

    // Cross-section plane: origin at (lineStart + sMin*tDir), xAxis = mDirWorld, yAxis = hostNormal, normal = mDir x hostNormal
    const Geometry::Plane hostPl = hostPtr->localPlane;
    const Vec2 start2D = detail::vAdd(spec.lineStartLocal2D, detail::vMul(bounds.sMin, tDir));
    const Geometry::Point3 originW = hostPl.toWorld3D(start2D.x, start2D.y);
    const Geometry::Vector3 mDirW = (hostPl.toWorld3D(start2D.x + mDir.x, start2D.y + mDir.y) - originW).normalized();
    const Geometry::Vector3 tDirW = (hostPl.toWorld3D(start2D.x + tDir.x, start2D.y + tDir.y) - originW).normalized();
    const Geometry::Vector3 nHostW = hostPl.normal().normalized();
    const Geometry::Vector3 csNorm = mDirW.cross(nHostW).normalized();
    const Geometry::Plane csPlane(originW, csNorm, mDirW);

    const double sDir = (spec.direction == BendDirection::Up) ? 1.0 : -1.0;
    const double rOut = rIn + T;

    // Build exact 2D S-bend closed cross-section in csPlane (x along mDir, y along +nHostW):
    // Fixed plate occupies x in [nMin, bend1StartN], y in [0, T].
    // Bend 1 center C1: for Up, C1 = (bend1StartN, T + rIn), bottom/outer arc radius = rOut, top/inner = rIn.
    // For Down, C1 = (bend1StartN, -rIn), top/outer arc radius = rOut, bottom/inner = rIn.
    const Vec2 c1{bend1StartN, (sDir > 0.0) ? (T + rIn) : (-rIn)};
    auto arc1Pt = [&](double radius, double aRad) -> Vec2 {
        return {c1.x + radius * std::sin(aRad), c1.y - sDir * radius * std::cos(aRad)};
    };

    const Vec2 webDir{cosA, sDir * sinA};
    const Vec2 b1BotStart = arc1Pt((sDir > 0.0) ? rOut : rIn, 0.0);
    const Vec2 b1BotMid = arc1Pt((sDir > 0.0) ? rOut : rIn, 0.5 * rad);
    const Vec2 b1BotEnd = arc1Pt((sDir > 0.0) ? rOut : rIn, rad);
    const Vec2 b1TopStart = arc1Pt((sDir > 0.0) ? rIn : rOut, 0.0);
    const Vec2 b1TopMid = arc1Pt((sDir > 0.0) ? rIn : rOut, 0.5 * rad);
    const Vec2 b1TopEnd = arc1Pt((sDir > 0.0) ? rIn : rOut, rad);

    // Bend 2 bends back by -rad: center C2 lies across the web on the opposite side of the sheet
    const Vec2 b2BotStart = detail::vAdd(b1BotEnd, detail::vMul(webStraight, webDir));
    const Vec2 b2TopStart = detail::vAdd(b1TopEnd, detail::vMul(webStraight, webDir));
    // Normal pointing from bottom face (y=0) toward top face (y=T) rotated by rad is (-sDir*sinA, cosA)
    const Vec2 webNormUp{-sDir * sinA, cosA};
    const Vec2 c2 = (sDir > 0.0)
        ? detail::vSub(b2BotStart, detail::vMul(rIn, webNormUp))
        : detail::vAdd(b2TopStart, detail::vMul(rIn, webNormUp));

    auto arc2Pt = [&](double radius, double aRad) -> Vec2 {
        // Sweeps from aRad = rad back to aRad = 0
        return {c2.x - radius * std::sin(aRad), c2.y + sDir * radius * std::cos(aRad)};
    };
    const Vec2 b2BotMid = arc2Pt((sDir > 0.0) ? rIn : rOut, 0.5 * rad);
    const Vec2 b2BotEnd = arc2Pt((sDir > 0.0) ? rIn : rOut, 0.0);
    const Vec2 b2TopMid = arc2Pt((sDir > 0.0) ? rOut : rIn, 0.5 * rad);
    const Vec2 b2TopEnd = arc2Pt((sDir > 0.0) ? rOut : rIn, 0.0);

    const Vec2 fixedBot0{bounds.nMin, 0.0};
    const Vec2 fixedTop0{bounds.nMin, T};
    const Vec2 movBotEnd{movableEndN, sDir * stepHeight};
    const Vec2 movTopEnd{movableEndN, T + sDir * stepHeight};

    BRepBuilderAPI_MakeWire mw;
    const bool wireOk =
        appendSeg2D(mw, csPlane, fixedBot0, b1BotStart) &&
        appendArc2D(mw, csPlane, b1BotStart, b1BotMid, b1BotEnd) &&
        appendSeg2D(mw, csPlane, b1BotEnd, b2BotStart) &&
        appendArc2D(mw, csPlane, b2BotStart, b2BotMid, b2BotEnd) &&
        appendSeg2D(mw, csPlane, b2BotEnd, movBotEnd) &&
        appendSeg2D(mw, csPlane, movBotEnd, movTopEnd) &&
        appendSeg2D(mw, csPlane, movTopEnd, b2TopEnd) &&
        appendArc2D(mw, csPlane, b2TopEnd, b2TopMid, b2TopStart) &&
        appendSeg2D(mw, csPlane, b2TopStart, b1TopEnd) &&
        appendArc2D(mw, csPlane, b1TopEnd, b1TopMid, b1TopStart) &&
        appendSeg2D(mw, csPlane, b1TopStart, fixedTop0) &&
        appendSeg2D(mw, csPlane, fixedTop0, fixedBot0);

    if (!wireOk || !mw.IsDone()) {
        return failOp(QStringLiteral("ERR_SM_JOG_WIRE"), QStringLiteral("Failed building Jog cross-section wire"));
    }

    const TopoDS_Shape solid = extrudeCrossSection(csPlane, mw, tDirW, widthMm);
    if (solid.IsNull() || !BRepCheck_Analyzer(solid).IsValid()) {
        return failOp(QStringLiteral("ERR_SM_BREP_INVALID"), QStringLiteral("Jog produced invalid OCCT solid"));
    }

    // Update part flangeTree (3 chained nodes) & bendTree (2 opposite bends)
    const BendDirection dir1 = spec.direction;
    const BendDirection dir2 = (dir1 == BendDirection::Up) ? BendDirection::Down : BendDirection::Up;
    const int bId1 = part.allocateBendId();
    const int bId2 = bId1 + 1;
    const int fIdWeb = part.allocateFlangeId();
    const int fIdMov = fIdWeb + 1;

    // Trim fixed host flange to n <= bend1StartN
    hostPtr->outerPolygon2D = detail::ensureCCW(
        detail::clipPolygonHalfPlane(hostPtr->outerPolygon2D,
                                     detail::vAdd(spec.lineStartLocal2D, detail::vMul(bend1StartN, mDir)),
                                     {-mDir.x, -mDir.y}));

    BendNode bn1;
    bn1.id = bId1;
    bn1.sequenceOrder = static_cast<int>(part.bendTree.size() + 1U);
    bn1.sourceOpId = sourceOpId;
    bn1.parentFlangeId = hostPtr->id;
    bn1.childFlangeId = fIdWeb;
    bn1.direction = dir1;
    bn1.bendAngleDeg = spec.jogAngleDeg;
    bn1.bendLineLengthMm = widthMm;
    bn1.bendAxisOrigin = csPlane.toWorld3D(c1.x, c1.y);
    bn1.bendAxisDir = tDirW;
    bn1.localOverride = spec.localOverride;
    bn1.computedAllowanceMm = bv.bendAllowanceMm;
    bn1.computedDeductionMm = bv.bendDeductionMm;
    bn1.computedOssbMm = bv.outsideSetbackMm;

    BendNode bn2 = bn1;
    bn2.id = bId2;
    bn2.sequenceOrder = bn1.sequenceOrder + 1;
    bn2.parentFlangeId = fIdWeb;
    bn2.childFlangeId = fIdMov;
    bn2.direction = dir2;
    bn2.bendAxisOrigin = csPlane.toWorld3D(c2.x, c2.y);

    const Vec2 attach0 = detail::vAdd(spec.lineStartLocal2D, detail::vAdd(detail::vMul(bounds.sMin, tDir), detail::vMul(bend1StartN, mDir)));
    const Vec2 attach1 = detail::vAdd(spec.lineStartLocal2D, detail::vAdd(detail::vMul(bounds.sMax, tDir), detail::vMul(bend1StartN, mDir)));

    FlangeFaceNode webNode;
    webNode.id = fIdWeb;
    webNode.parentId = hostPtr->id;
    webNode.parentBendId = bId1;
    webNode.sourceOpId = sourceOpId;
    webNode.localPlane = detail::makeFoldedChildPlane(hostPl, attach0, attach1, mDir, T, rIn, spec.jogAngleDeg, dir1, 1.0);
    webNode.outerPolygon2D = {{0.0, 0.0}, {webStraight, 0.0}, {webStraight, widthMm}, {0.0, widthMm}};
    webNode.attachStartParent2D = attach0;
    webNode.attachEndParent2D = attach1;
    webNode.attachOutwardParent2D = mDir;
    webNode.parentSetbackMm = 0.0;
    webNode.ovsFlangeLengthMm = hOverall;
    webNode.bendWidthMm = widthMm;

    FlangeFaceNode movNode;
    movNode.id = fIdMov;
    movNode.parentId = fIdWeb;
    movNode.parentBendId = bId2;
    movNode.sourceOpId = sourceOpId;
    movNode.localPlane = detail::makeFoldedChildPlane(webNode.localPlane, {webStraight, 0.0}, {webStraight, widthMm},
                                                      {1.0, 0.0}, T, rIn, spec.jogAngleDeg, dir2, 1.0);
    movNode.outerPolygon2D = {{0.0, 0.0}, {movableLen, 0.0}, {movableLen, widthMm}, {0.0, widthMm}};
    movNode.attachStartParent2D = {webStraight, 0.0};
    movNode.attachEndParent2D = {webStraight, widthMm};
    movNode.attachOutwardParent2D = {1.0, 0.0};
    movNode.parentSetbackMm = 0.0;
    movNode.ovsFlangeLengthMm = movableLen + bv.outsideSetbackMm;
    movNode.bendWidthMm = widthMm;

    part.bendTree.push_back(std::move(bn1));
    part.bendTree.push_back(std::move(bn2));
    part.flangeTree.push_back(std::move(webNode));
    part.flangeTree.push_back(std::move(movNode));

    part.foldedShape = solid;
    part.flatMetrics.valid = true;
    part.flatMetrics.developedLengthMm = lFlat;
    part.flatMetrics.developedWidthMm = widthMm;
    part.flatMetrics.flatAreaMm2 = lFlat * widthMm;
    part.flatMetrics.bendCount = static_cast<int>(part.bendTree.size());

    JogOrSketchedBendResult res;
    res.valid = true;
    res.foldedShape = solid;
    res.addedFlangeIds = {fIdWeb, fIdMov};
    res.addedBendIds = {bId1, bId2};
    res.projectedSpanMm = projSpan;
    res.fixedFaceMaxDriftMm = 0.0;
    res.flatMetrics = part.flatMetrics;
    return res;
}

} // namespace TubeCAD::SheetMetalCore
