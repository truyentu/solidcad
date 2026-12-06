// libs/TubeCAD.SheetMetalCore/src/BaseFlangeBuilder.cpp
// Layer 2 OCCT 7.9.0 Base Flange / Tab (Closed Sketch + Open Contour Flange + STL FitPlane).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/BendMath.h>
#include "SheetMetalOcctHelpers.h"

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <ShapeFix_Face.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::SheetMetalCore {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kGeomEps = 1e-6;

Vec2 operator+(Vec2 a, Vec2 b) noexcept { return {a.x + b.x, a.y + b.y}; }
Vec2 operator-(Vec2 a, Vec2 b) noexcept { return {a.x - b.x, a.y - b.y}; }
Vec2 operator*(double s, Vec2 a) noexcept { return {s * a.x, s * a.y}; }
double dot2(Vec2 a, Vec2 b) noexcept { return a.x * b.x + a.y * b.y; }
double cross2(Vec2 a, Vec2 b) noexcept { return a.x * b.y - a.y * b.x; }
double len2(Vec2 a) noexcept { return std::hypot(a.x, a.y); }
Vec2 leftNormal(Vec2 d) noexcept { return {-d.y, d.x}; }

gp_Pnt toOcctWorld(const Geometry::Plane& plane, Vec2 p) {
    return plane.toWorld3D(p.x, p.y).toOcct();
}

TopoDS_Face makeOrientedPlanarFace(const Geometry::Plane& plane, const TopoDS_Wire& wire) {
    const gp_Pln pln(plane.toOcctAx2());
    BRepBuilderAPI_MakeFace mkFace(pln, wire, Standard_True);
    if (!mkFace.IsDone()) return {};
    ShapeFix_Face fixer(mkFace.Face());
    fixer.FixOrientation();
    fixer.Perform();
    TopoDS_Face face = fixer.Face();
    GProp_GProps sProps;
    BRepGProp::SurfaceProperties(face, sProps);
    if (sProps.Mass() <= kGeomEps) face.Reverse();
    return face;
}

TopoDS_Shape extrudePlanarFaceAlongPlaneNormal(const Geometry::Plane& plane,
                                               const TopoDS_Face& face,
                                               double depthPositive,
                                               double depthNegative) {
    const double totalDepth = depthPositive + depthNegative;
    if (totalDepth <= kGeomEps) return {};
    const Geometry::Vector3 n = plane.normal();
    const gp_Vec nVec(n.x(), n.y(), n.z());
    TopoDS_Face startFace = face;
    if (std::abs(depthNegative) > kGeomEps) {
        gp_Trsf shift;
        shift.SetTranslation(-depthNegative * nVec);
        BRepBuilderAPI_Transform xform(face, shift, Standard_True);
        if (!xform.IsDone()) return {};
        startFace = TopoDS::Face(xform.Shape());
    }
    BRepPrimAPI_MakePrism prism(startFace, totalDepth * nVec, Standard_True);
    return (prism.IsDone() && !prism.Shape().IsNull()) ? prism.Shape() : TopoDS_Shape{};
}

bool appendLineEdge(BRepBuilderAPI_MakeWire& wire, const Geometry::Plane& plane, Vec2 a, Vec2 b) {
    if (len2(b - a) <= 1e-5) {
        return true; // Coincident tangent points: skip zero-length straight segment
    }
    BRepBuilderAPI_MakeEdge mkEdge(toOcctWorld(plane, a), toOcctWorld(plane, b));
    if (!mkEdge.IsDone()) {
        return false;
    }
    wire.Add(mkEdge.Edge());
    return true;
}

bool appendArcEdge(BRepBuilderAPI_MakeWire& wire,
                   const Geometry::Plane& plane,
                   Vec2 pStart,
                   Vec2 pMid,
                   Vec2 pEnd) {
    if (len2(pEnd - pStart) <= 1e-5) {
        return true;
    }
    GC_MakeArcOfCircle mkArc(toOcctWorld(plane, pStart),
                             toOcctWorld(plane, pMid),
                             toOcctWorld(plane, pEnd));
    if (!mkArc.IsDone()) {
        return false;
    }
    BRepBuilderAPI_MakeEdge mkEdge(mkArc.Value());
    if (!mkEdge.IsDone()) {
        return false;
    }
    wire.Add(mkEdge.Edge());
    return true;
}

BaseFlangeBuildResult makeFailure(const QString& code, const QString& msg) {
    BaseFlangeBuildResult res;
    res.valid = false;
    res.errorCode = code;
    res.errorMessage = msg;
    return res;
}

BaseFlangeBuildResult buildClosedBaseFlange(const BaseFlangeSpec& spec, const ShopRuleSpec& rule) {
    if (spec.closedLoops2D.empty() || spec.closedLoops2D[0].size() < 3U) {
        return makeFailure(QStringLiteral("ERR_SM_EMPTY_LOOP"),
                           QStringLiteral("Closed Base Flange requires >= 3 loop vertices"));
    }

    try {
        auto buildLoopWire = [&](const std::vector<std::pair<double, double>>& pts) -> TopoDS_Wire {
            BRepBuilderAPI_MakeWire mw;
            for (size_t i = 0; i < pts.size(); ++i) {
                const auto& a = pts[i];
                const auto& b = pts[(i + 1U) % pts.size()];
                if (!appendLineEdge(mw, spec.hostPlane, {a.first, a.second}, {b.first, b.second})) {
                    return {};
                }
            }
            return mw.IsDone() ? mw.Wire() : TopoDS_Wire{};
        };

        const TopoDS_Wire outerWire = buildLoopWire(spec.closedLoops2D[0]);
        if (outerWire.IsNull()) {
            return makeFailure(QStringLiteral("ERR_SM_WIRE_BUILD"),
                               QStringLiteral("Failed to build outer closed loop wire"));
        }

        const gp_Pln pln(spec.hostPlane.toOcctAx2());
        BRepBuilderAPI_MakeFace mkFace(pln, outerWire, Standard_True);
        if (!mkFace.IsDone()) {
            return makeFailure(QStringLiteral("ERR_SM_FACE_BUILD"),
                               QStringLiteral("Failed to build planar base face"));
        }
        for (size_t h = 1; h < spec.closedLoops2D.size(); ++h) {
            if (spec.closedLoops2D[h].size() < 3U) {
                continue;
            }
            const TopoDS_Wire holeWire = buildLoopWire(spec.closedLoops2D[h]);
            if (!holeWire.IsNull()) {
                mkFace.Add(holeWire);
            }
        }
        ShapeFix_Face fixer(mkFace.Face());
        fixer.FixOrientation();
        fixer.Perform();
        const TopoDS_Face face = fixer.Face();

        double dPos = rule.thicknessMm;
        double dNeg = 0.0;
        if (spec.symmetricThickness) {
            dPos = 0.5 * rule.thicknessMm;
            dNeg = 0.5 * rule.thicknessMm;
        } else if (spec.reverseThicknessSide) {
            dPos = 0.0;
            dNeg = rule.thicknessMm;
        }

        const TopoDS_Shape solid = extrudePlanarFaceAlongPlaneNormal(spec.hostPlane, face, dPos, dNeg);
        if (solid.IsNull() || !BRepCheck_Analyzer(solid).IsValid()) {
            return makeFailure(QStringLiteral("ERR_SM_BREP_INVALID"),
                               QStringLiteral("Closed Base Flange produced invalid OCCT solid"));
        }

        double minU = std::numeric_limits<double>::max();
        double maxU = std::numeric_limits<double>::lowest();
        double minV = std::numeric_limits<double>::max();
        double maxV = std::numeric_limits<double>::lowest();
        for (const auto& pt : spec.closedLoops2D[0]) {
            minU = std::min(minU, pt.first);
            maxU = std::max(maxU, pt.first);
            minV = std::min(minV, pt.second);
            maxV = std::max(maxV, pt.second);
        }
        GProp_GProps areaProps;
        BRepGProp::SurfaceProperties(face, areaProps);

        BaseFlangeBuildResult res;
        res.valid = true;
        res.foldedShape = solid;
        res.flatMetrics.valid = true;
        res.flatMetrics.developedLengthMm = std::max(maxU - minU, maxV - minV);
        res.flatMetrics.developedWidthMm = std::min(maxU - minU, maxV - minV);
        res.flatMetrics.flatAreaMm2 = std::abs(areaProps.Mass());
        res.flatMetrics.bendCount = 0;

        FlangeFaceNode rootNode;
        rootNode.id = 0;
        rootNode.sourceOpId = 1;
        Geometry::Point3 baseOrigin = spec.hostPlane.origin();
        if (std::abs(dNeg) > kGeomEps) baseOrigin = baseOrigin - spec.hostPlane.normal() * dNeg;
        rootNode.localPlane = Geometry::Plane(baseOrigin, spec.hostPlane.normal(), spec.hostPlane.xAxis());
        for (const auto& pt : spec.closedLoops2D[0]) rootNode.outerPolygon2D.push_back({pt.first, pt.second});
        rootNode.outerPolygon2D = detail::ensureCCW(std::move(rootNode.outerPolygon2D));
        for (size_t h = 1; h < spec.closedLoops2D.size(); ++h) {
            CutOpening2D op;
            op.id = static_cast<int>(h);
            for (const auto& pt : spec.closedLoops2D[h]) op.contourCW.push_back({pt.first, pt.second});
            op.contourCW = detail::ensureCW(std::move(op.contourCW));
            rootNode.openings2D.push_back(std::move(op));
        }
        res.flangeTree.push_back(std::move(rootNode));
        return res;
    } catch (const Standard_Failure& ex) {
        return makeFailure(QStringLiteral("ERR_OCCT_EXCEPTION"),
                           QString::fromLatin1(ex.GetMessageString() ? ex.GetMessageString() : "OCCT failure"));
    }
}

BaseFlangeBuildResult buildOpenContourFlange(const BaseFlangeSpec& spec,
                                             const ShopRuleSpec& rule,
                                             int sourceOpId,
                                             const std::vector<BendLocalOverride>& bendOverrides) {
    const size_t nPts = spec.openPolyline2D.size();
    if (nPts < 2U) {
        return makeFailure(QStringLiteral("ERR_SM_OPEN_POLYLINE"),
                           QStringLiteral("Open contour flange requires >= 2 vertices"));
    }
    const double d1 = spec.extrudeDepth1Mm;
    const double d2 = spec.midPlane ? 0.0 : spec.extrudeDepth2Mm;
    if (!std::isfinite(d1) || d1 <= kGeomEps || !std::isfinite(d2) || d2 < 0.0) {
        return makeFailure(QStringLiteral("ERR_SM_INVALID_DEPTH"),
                           QStringLiteral("Extrude depth must be finite and positive"));
    }
    const double totalWidth = spec.midPlane ? d1 : (d1 + d2);
    const double depthPos = spec.midPlane ? (0.5 * d1) : d1;
    const double depthNeg = spec.midPlane ? (0.5 * d1) : d2;

    std::vector<Vec2> pts;
    pts.reserve(nPts);
    for (const auto& p : spec.openPolyline2D) {
        if (!std::isfinite(p.first) || !std::isfinite(p.second)) {
            return makeFailure(QStringLiteral("ERR_SM_NON_FINITE"),
                               QStringLiteral("Open contour contains non-finite vertex"));
        }
        pts.push_back({p.first, p.second});
    }

    const size_t nSegs = nPts - 1U;
    std::vector<Vec2> dirs(nSegs);
    std::vector<Vec2> norms(nSegs);
    std::vector<double> segLens(nSegs, 0.0);
    for (size_t i = 0; i < nSegs; ++i) {
        const Vec2 delta = pts[i + 1U] - pts[i];
        const double l = len2(delta);
        if (l <= 1e-4) {
            return makeFailure(QStringLiteral("ERR_SM_ZERO_SEG"),
                               QStringLiteral("Open contour contains zero-length segment"));
        }
        segLens[i] = l;
        dirs[i] = {delta.x / l, delta.y / l};
        norms[i] = leftNormal(dirs[i]);
    }

    // Determine natural thickness inward side from first non-collinear turn
    int sideSign = 1;
    for (size_t k = 1; k + 1U < nPts; ++k) {
        const double cr = cross2(dirs[k - 1U], dirs[k]);
        if (std::abs(cr) > 1e-6) {
            sideSign = (cr > 0.0) ? 1 : -1;
            break;
        }
    }
    if (spec.reverseThicknessSide) {
        sideSign = -sideSign;
    }

    const double T = rule.thicknessMm;
    const size_t nBends = (nPts >= 3U) ? (nPts - 2U) : 0U;

    struct CornerGeom {
        Vec2 baseIn;
        Vec2 baseMid;
        Vec2 baseOut;
        Vec2 offIn;
        Vec2 offMid;
        Vec2 offOut;
        Vec2 center;
        double setback = 0.0;
        double angleDeg = 0.0;
        int turnSign = 1;
        BendAllowanceValues allowance;
        BendLocalOverride overrideUsed;
    };

    std::vector<CornerGeom> corners(nBends);
    for (size_t bi = 0; bi < nBends; ++bi) {
        const size_t k = bi + 1U;
        const Vec2 dPrev = dirs[k - 1U];
        const Vec2 dNext = dirs[k];
        const double cosA = std::clamp(dot2(dPrev, dNext), -1.0, 1.0);
        const double angleRad = std::acos(cosA);
        const double angleDeg = angleRad * (180.0 / kPi);
        if (angleDeg < 0.5 || angleDeg > 179.5) {
            return makeFailure(QStringLiteral("ERR_SM_DEGENERATE_BEND_ANGLE"),
                               QStringLiteral("Bend angle must be in [0.5, 179.5] degrees"));
        }

        const double cr = cross2(dPrev, dNext);
        const int sTurn = (cr >= 0.0) ? 1 : -1;

        BendLocalOverride ov = spec.localOverride;
        if (bi < bendOverrides.size() && bendOverrides[bi].hasAny()) {
            ov = bendOverrides[bi];
        }
        const double rIn = ov.insideRadiusMm.value_or(rule.insideRadiusMm);
        const double kFac = ov.kFactor.value_or(rule.kFactor);
        const BendAllowanceValues bv = BendMath::computeWithRule(rule, angleDeg, rIn, kFac);
        if (!bv.valid) {
            return makeFailure(bv.errorCode, QStringLiteral("Invalid BendMath parameters"));
        }

        const bool sameSide = (sTurn == sideSign);
        const double rBase = sameSide ? (rIn + T) : rIn;
        const double rOff = sameSide ? rIn : (rIn + T);
        const double setback = rBase * std::tan(angleRad * 0.5);

        const Vec2 baseIn = pts[k] - setback * dPrev;
        const Vec2 baseOut = pts[k] + setback * dNext;
        const Vec2 center = baseIn + static_cast<double>(sTurn) * rBase * norms[k - 1U];
        const Vec2 offIn = baseIn + static_cast<double>(sideSign) * T * norms[k - 1U];
        const Vec2 offOut = baseOut + static_cast<double>(sideSign) * T * norms[k];

        const Vec2 rad1 = static_cast<double>(-sTurn) * norms[k - 1U];
        const Vec2 rad2 = static_cast<double>(-sTurn) * norms[k];
        const Vec2 radSum = rad1 + rad2;
        const double radSumLen = len2(radSum);
        if (radSumLen <= 1e-9) {
            return makeFailure(QStringLiteral("ERR_SM_ARC_MIDPOINT"),
                               QStringLiteral("Degenerate bend arc orientation"));
        }
        const Vec2 radMid = {radSum.x / radSumLen, radSum.y / radSumLen};

        CornerGeom cg;
        cg.baseIn = baseIn;
        cg.baseMid = center + rBase * radMid;
        cg.baseOut = baseOut;
        cg.offIn = offIn;
        cg.offMid = center + rOff * radMid;
        cg.offOut = offOut;
        cg.center = center;
        cg.setback = setback;
        cg.angleDeg = angleDeg;
        cg.turnSign = sTurn;
        cg.allowance = bv;
        cg.overrideUsed = ov;
        corners[bi] = cg;
    }

    // Validate straight leg remainders and sum exact developed flat length along neutral axis
    double developedLength = 0.0;
    for (size_t i = 0; i < nSegs; ++i) {
        const double subStart = (i > 0U) ? corners[i - 1U].setback : 0.0;
        const double subEnd = (i + 1U < nSegs) ? corners[i].setback : 0.0;
        const double straightLen = segLens[i] - subStart - subEnd;
        if (straightLen < -1e-4) {
            return makeFailure(QStringLiteral("ERR_SM_LEG_TOO_SHORT_FOR_RADIUS"),
                               QStringLiteral("Contour segment shorter than adjacent bend setbacks"));
        }
        developedLength += std::max(0.0, straightLen);
    }
    for (const auto& cg : corners) {
        developedLength += cg.allowance.bendAllowanceMm;
    }

    try {
        BRepBuilderAPI_MakeWire wire;
        Vec2 cur = pts.front();
        for (size_t bi = 0; bi < nBends; ++bi) {
            if (!appendLineEdge(wire, spec.hostPlane, cur, corners[bi].baseIn) ||
                !appendArcEdge(wire, spec.hostPlane, corners[bi].baseIn, corners[bi].baseMid, corners[bi].baseOut)) {
                return makeFailure(QStringLiteral("ERR_SM_WIRE_OUTER"),
                                   QStringLiteral("Failed constructing outer contour edges"));
            }
            cur = corners[bi].baseOut;
        }
        if (!appendLineEdge(wire, spec.hostPlane, cur, pts.back())) {
            return makeFailure(QStringLiteral("ERR_SM_WIRE_OUTER"),
                               QStringLiteral("Failed constructing final outer leg"));
        }

        const Vec2 endOff = pts.back() + static_cast<double>(sideSign) * T * norms.back();
        const Vec2 startOff = pts.front() + static_cast<double>(sideSign) * T * norms.front();
        if (!appendLineEdge(wire, spec.hostPlane, pts.back(), endOff)) {
            return makeFailure(QStringLiteral("ERR_SM_WIRE_CAP"), QStringLiteral("Failed constructing end cap"));
        }

        cur = endOff;
        for (size_t bi = nBends; bi > 0U; --bi) {
            const auto& cg = corners[bi - 1U];
            if (!appendLineEdge(wire, spec.hostPlane, cur, cg.offOut) ||
                !appendArcEdge(wire, spec.hostPlane, cg.offOut, cg.offMid, cg.offIn)) {
                return makeFailure(QStringLiteral("ERR_SM_WIRE_INNER"),
                                   QStringLiteral("Failed constructing inner offset edges"));
            }
            cur = cg.offIn;
        }
        if (!appendLineEdge(wire, spec.hostPlane, cur, startOff) ||
            !appendLineEdge(wire, spec.hostPlane, startOff, pts.front())) {
            return makeFailure(QStringLiteral("ERR_SM_WIRE_CAP"), QStringLiteral("Failed closing start cap"));
        }

        if (!wire.IsDone()) {
            return makeFailure(QStringLiteral("ERR_SM_WIRE_NOT_CLOSED"),
                               QStringLiteral("Open contour cross-section wire failed to close"));
        }

        const TopoDS_Face face = makeOrientedPlanarFace(spec.hostPlane, wire.Wire());
        if (face.IsNull()) {
            return makeFailure(QStringLiteral("ERR_SM_FACE_BUILD"),
                               QStringLiteral("Failed creating contour flange cross-section face"));
        }

        const TopoDS_Shape solid = extrudePlanarFaceAlongPlaneNormal(spec.hostPlane, face, depthPos, depthNeg);
        if (solid.IsNull() || !BRepCheck_Analyzer(solid).IsValid()) {
            return makeFailure(QStringLiteral("ERR_SM_BREP_INVALID"),
                               QStringLiteral("Open Contour Flange produced invalid OCCT solid"));
        }

        BaseFlangeBuildResult res;
        res.valid = true;
        res.foldedShape = solid;
        res.flatMetrics.valid = true;
        res.flatMetrics.developedLengthMm = developedLength;
        res.flatMetrics.developedWidthMm = totalWidth;
        res.flatMetrics.flatAreaMm2 = developedLength * totalWidth;
        res.flatMetrics.bendCount = static_cast<int>(nBends);

        res.bendNodes.reserve(nBends);
        for (size_t bi = 0; bi < nBends; ++bi) {
            const auto& cg = corners[bi];
            BendNode node;
            node.id = static_cast<int>(bi + 1U);
            node.sequenceOrder = static_cast<int>(bi + 1U);
            node.sourceOpId = sourceOpId;
            node.parentFlangeId = static_cast<int>(bi);
            node.childFlangeId = static_cast<int>(bi + 1U);
            node.direction = (cg.turnSign >= 0) ? BendDirection::Up : BendDirection::Down;
            node.edgeState = BendEdgeState::Bend;
            node.bendAngleDeg = cg.angleDeg;
            node.bendLineLengthMm = totalWidth;
            node.bendAxisOrigin = spec.hostPlane.toWorld3D(cg.center.x, cg.center.y);
            node.bendAxisDir = spec.hostPlane.normal();
            node.localOverride = cg.overrideUsed;
            node.computedAllowanceMm = cg.allowance.bendAllowanceMm;
            node.computedDeductionMm = cg.allowance.bendDeductionMm;
            node.computedOssbMm = cg.allowance.outsideSetbackMm;
            res.bendNodes.push_back(std::move(node));
        }
        // Populate chained flangeTree nodes matching the open contour legs
        for (size_t si = 0; si < nSegs; ++si) {
            const double subS = (si > 0U) ? corners[si - 1U].setback : 0.0;
            const double subE = (si + 1U < nSegs) ? corners[si].setback : 0.0;
            const double straightLen = std::max(0.0, segLens[si] - subS - subE);
            FlangeFaceNode fn;
            fn.id = static_cast<int>(si);
            fn.parentId = (si == 0U) ? -1 : static_cast<int>(si - 1U);
            fn.parentBendId = (si == 0U) ? -1 : static_cast<int>(si);
            fn.sourceOpId = sourceOpId;
            fn.ovsFlangeLengthMm = segLens[si];
            fn.bendWidthMm = totalWidth;
            fn.outerPolygon2D = {{0.0, 0.0}, {straightLen, 0.0}, {straightLen, totalWidth}, {0.0, totalWidth}};
            if (si > 0U) {
                const double prevSubS = (si >= 2U) ? corners[si - 2U].setback : 0.0;
                const double prevStraight = std::max(0.0, segLens[si - 1U] - prevSubS - corners[si - 1U].setback);
                fn.attachStartParent2D = {prevStraight, 0.0};
                fn.attachEndParent2D = {prevStraight, totalWidth};
                fn.attachOutwardParent2D = {1.0, 0.0};
                fn.parentSetbackMm = 0.0;
            }
            const Geometry::Point3 pStart = spec.hostPlane.toWorld3D(pts[si].x + subS * dirs[si].x,
                                                                     pts[si].y + subS * dirs[si].y) -
                                            spec.hostPlane.normal() * depthNeg;
            const Geometry::Vector3 xW = (spec.hostPlane.toWorld3D(dirs[si].x, dirs[si].y) -
                                          spec.hostPlane.toWorld3D(0.0, 0.0)).normalized();
            const Geometry::Vector3 nW = (spec.hostPlane.toWorld3D(sideSign * norms[si].x, sideSign * norms[si].y) -
                                          spec.hostPlane.toWorld3D(0.0, 0.0)).normalized();
            fn.localPlane = Geometry::Plane(pStart, nW, xW);
            res.flangeTree.push_back(std::move(fn));
        }
        return res;
    } catch (const Standard_Failure& ex) {
        return makeFailure(QStringLiteral("ERR_OCCT_EXCEPTION"),
                           QString::fromLatin1(ex.GetMessageString() ? ex.GetMessageString() : "OCCT failure"));
    }
}

} // namespace

BaseFlangeBuildResult BaseFlangeBuilder::build(const BaseFlangeSpec& spec,
                                               const ShopRuleSpec& rule,
                                               int sourceOpId,
                                               const std::vector<BendLocalOverride>& bendOverrides) {
    const RuleValidationResult val = ShopRuleCatalog::validateRule(rule);
    if (!val.valid) {
        return makeFailure(val.errorCode, val.message);
    }
    if (spec.isOpenContour) {
        return buildOpenContourFlange(spec, rule, sourceOpId, bendOverrides);
    }
    return buildClosedBaseFlange(spec, rule);
}

} // namespace TubeCAD::SheetMetalCore
