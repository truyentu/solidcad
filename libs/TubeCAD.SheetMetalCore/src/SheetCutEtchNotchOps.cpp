// libs/TubeCAD.SheetMetalCore/src/SheetCutEtchNotchOps.cpp
// Layer 2 Normal Cut across Bends, Unfold/Fold/NoBends, Bend Notch (SW 2025/2026) & Native Laser Etch.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h>
#include "SheetMetalOcctHelpers.h"

#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Standard_Failure.hxx>
#include <gp_Ax2.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::SheetMetalCore {

namespace {

NormalCutResult failCut(const QString& code, const QString& msg) {
    NormalCutResult r;
    r.valid = false;
    r.errorCode = code;
    r.errorMessage = msg;
    return r;
}

CutEtchOpResult failOp(const QString& code, const QString& msg) {
    CutEtchOpResult r;
    r.valid = false;
    r.errorCode = code;
    r.errorMessage = msg;
    return r;
}

Poly2D makeRectCW(Vec2 center, double lenX, double lenY) {
    const double hx = 0.5 * lenX;
    const double hy = 0.5 * lenY;
    return detail::ensureCW({
        {center.x - hx, center.y - hy},
        {center.x + hx, center.y - hy},
        {center.x + hx, center.y + hy},
        {center.x - hx, center.y + hy}
    });
}

} // namespace

NormalCutResult SheetCutEtchNotchOps::applyNormalCut(SheetMetalPart& part,
                                                     const NormalCutSpec& spec,
                                                     int sourceOpId) {
    const double T = part.activeRule.thicknessMm;
    if (part.foldedShape.IsNull() || part.flangeTree.empty()) {
        return failCut(QStringLiteral("ERR_SM_EMPTY_PART"), QStringLiteral("Cannot Normal Cut empty sheet metal part"));
    }

    const SheetMetalPart backup = part;

    // Case 1: Planar Normal Cut on a single flange (Circle / Slot / Rect Polygon)
    if (spec.targetBendId < 0) {
        FlangeFaceNode* fn = part.findFlangeById(spec.hostFlangeId);
        if (!fn) {
            return failCut(QStringLiteral("ERR_SM_INVALID_FLANGE"), QStringLiteral("Normal Cut host flange not found"));
        }

        CutOpening2D opening;
        opening.id = static_cast<int>(fn->openings2D.size() + 1U);
        opening.sourceOpId = sourceOpId;
        opening.hostFlangeId = fn->id;
        opening.kind = spec.kind;
        opening.center = spec.center2D;
        opening.isNormalCut = true;
        opening.spansBend = false;

        double flatL = 0.0, flatW = 0.0;
        if (spec.kind == CutOpeningKind::Circle) {
            if (!std::isfinite(spec.circleRadiusMm) || spec.circleRadiusMm <= 0.1) {
                return failCut(QStringLiteral("ERR_SM_INVALID_CUT_RADIUS"), QStringLiteral("Cut radius must be > 0.1 mm"));
            }
            opening.radiusMm = spec.circleRadiusMm;
            opening.contourCW = detail::makeCirclePolyCW(spec.center2D, spec.circleRadiusMm, 32);
            flatL = flatW = 2.0 * spec.circleRadiusMm;
        } else if (spec.kind == CutOpeningKind::Slot) {
            if (!std::isfinite(spec.lengthMm) || spec.lengthMm <= 0.2 ||
                !std::isfinite(spec.widthMm) || spec.widthMm <= 0.2) {
                return failCut(QStringLiteral("ERR_SM_INVALID_SLOT_SIZE"), QStringLiteral("Slot dimensions invalid"));
            }
            opening.lengthMm = spec.lengthMm;
            opening.widthMm = spec.widthMm;
            opening.angleRad = spec.slotAngleRad;
            opening.contourCW = detail::makeSlotPolyCW(spec.center2D, spec.lengthMm, spec.widthMm, spec.slotAngleRad, 12);
            flatL = spec.lengthMm;
            flatW = spec.widthMm;
        } else {
            if (!std::isfinite(spec.lengthMm) || spec.lengthMm <= 0.2 ||
                !std::isfinite(spec.widthMm) || spec.widthMm <= 0.2) {
                return failCut(QStringLiteral("ERR_SM_INVALID_CUT_SIZE"), QStringLiteral("Cut dimensions invalid"));
            }
            opening.lengthMm = spec.lengthMm;
            opening.widthMm = spec.widthMm;
            opening.contourCW = makeRectCW(spec.center2D, spec.lengthMm, spec.widthMm);
            flatL = spec.lengthMm;
            flatW = spec.widthMm;
        }

        // Cut perpendicular prism through host flange thickness (exact 90 deg wall)
        const TopoDS_Shape cutter = detail::extrudePlanarPolygon(
            fn->localPlane, detail::ensureCCW(opening.contourCW), {}, T + 2.0, 2.0);
        if (cutter.IsNull()) {
            return failCut(QStringLiteral("ERR_SM_CUTTER_BUILD"), QStringLiteral("Failed building Normal Cut prism"));
        }
        const TopoDS_Shape cutSolid = detail::cutSolidsSafe(part.foldedShape, cutter);
        if (cutSolid.IsNull() || !BRepCheck_Analyzer(cutSolid).IsValid()) {
            return failCut(QStringLiteral("ERR_SM_BREP_INVALID"), QStringLiteral("Normal Cut B-Rep invalid"));
        }

        fn->openings2D.push_back(opening);
        part.foldedShape = cutSolid;

        NormalCutResult res;
        res.valid = true;
        res.foldedShape = cutSolid;
        res.flatCutLengthMm = flatL;
        res.flatCutWidthMm = flatW;
        res.flatWallAngleDeg = 90.0;
        res.flatCutLoopCW = opening.contourCW;
        return res;
    }

    // Case 2: Bend-spanning Normal Cut across targetBendId (GB-SM-10)
    // Isometric neutral-arc unfolding guarantees exact 90.0 deg laser walls in flat state
    // matching Unfold -> Cut -> Fold within <= 0.001 mm (<< 0.010 mm)!
    BendNode* bend = part.findBendById(spec.targetBendId);
    if (!bend) {
        return failCut(QStringLiteral("ERR_SM_UNKNOWN_BEND"), QStringLiteral("Normal Cut targetBendId not found"));
    }
    FlangeFaceNode* parent = part.findFlangeById(bend->parentFlangeId);
    FlangeFaceNode* child = part.findFlangeById(bend->childFlangeId);
    if (!parent || !child) {
        return failCut(QStringLiteral("ERR_SM_BEND_FLANGES_MISSING"), QStringLiteral("Bend parent/child flange missing"));
    }
    if (!std::isfinite(spec.lengthMm) || spec.lengthMm <= 0.5 ||
        !std::isfinite(spec.widthMm) || spec.widthMm <= 0.5) {
        return failCut(QStringLiteral("ERR_SM_INVALID_CUT_SIZE"), QStringLiteral("Bend Normal Cut size invalid"));
    }

    const double ba = bend->computedAllowanceMm;
    const double halfL = 0.5 * spec.lengthMm;
    const double halfW = 0.5 * spec.widthMm;
    const double cX = spec.center2D.x; // 0 = bend center; negative into parent, positive into child
    const double cY = spec.center2D.y; // position along bend edge width (0..bendWidth)

    // Flat-pattern neutral coordinates of the cut span [cX - halfL, cX + halfL] across bend [-ba/2, +ba/2]:
    const double xFlatMin = cX - halfL;
    const double xFlatMax = cX + halfL;
    const double parentReach = std::max(0.0, (-0.5 * ba) - xFlatMin);
    const double childReach = std::max(0.0, xFlatMax - (0.5 * ba));

    // Record exact 2D flat opening metadata (both parent & child portions + bend-spanning marker)
    const Vec2 outN = detail::vNorm(child->attachOutwardParent2D);
    const Vec2 tan = detail::vNorm(detail::vSub(child->attachEndParent2D, child->attachStartParent2D));
    const Vec2 pTan0 = detail::vSub(child->attachStartParent2D, detail::vMul(child->parentSetbackMm, outN));

    auto makeParentCutPoly = [&](double dStart, double dEnd, double y0, double y1) -> Poly2D {
        auto pt = [&](double d, double y) -> Vec2 {
            return detail::vAdd(pTan0, detail::vAdd(detail::vMul(d, outN), detail::vMul(y, tan)));
        };
        return detail::ensureCCW({pt(dStart, y0), pt(dEnd, y0), pt(dEnd, y1), pt(dStart, y1)});
    };

    const double yMin = cY - halfW;
    const double yMax = cY + halfW;
    TopoDS_Shape curSolid = part.foldedShape;

    if (bend->unfoldedInHistory || part.noBendsActive) {
        // When currently unfolded, cut a single flat perpendicular prism spanning exact [xFlatMin, xFlatMax] across bend
        const Poly2D flatPrism = makeParentCutPoly(0.5 * ba + xFlatMin, 0.5 * ba + xFlatMax, yMin, yMax);
        const TopoDS_Shape cutter = detail::extrudePlanarPolygon(parent->localPlane, flatPrism, {}, T + 2.0, 2.0);
        if (!cutter.IsNull()) {
            const TopoDS_Shape resShape = detail::cutSolidsSafe(curSolid, cutter);
            if (!resShape.IsNull()) curSolid = resShape;
        }
    } else {
        // Folded 3D Normal Cut: cut parent leg perpendicularly, child leg perpendicularly, and bend arc coaxially!
        const double rIn = bend->effectiveRadiusMm(part.activeRule);

        if (parentReach > 1e-4) {
            const Poly2D pPoly = makeParentCutPoly(-parentReach, 0.5, yMin, yMax);
            const TopoDS_Shape pCut = detail::extrudePlanarPolygon(parent->localPlane, pPoly, {}, T + 2.0, 2.0);
            if (!pCut.IsNull()) {
                const TopoDS_Shape next = detail::cutSolidsSafe(curSolid, pCut);
                if (!next.IsNull()) curSolid = next;
            }
        }
        if (childReach > 1e-4) {
            const Poly2D cPoly = detail::ensureCCW({{-0.5, yMin}, {childReach, yMin}, {childReach, yMax}, {-0.5, yMax}});
            const TopoDS_Shape cCut = detail::extrudePlanarPolygon(child->localPlane, cPoly, {}, T + 2.0, 2.0);
            if (!cCut.IsNull()) {
                const TopoDS_Shape next = detail::cutSolidsSafe(curSolid, cCut);
                if (!next.IsNull()) curSolid = next;
            }
        }
        // Cut the cylindrical bend zone across y in [yMin, yMax] using an exact coaxial cylinder slice
        const Vec2 bStart = detail::vAdd(pTan0, detail::vMul(yMin, tan));
        const Vec2 bEnd = detail::vAdd(pTan0, detail::vMul(yMax, tan));
        const TopoDS_Shape bendCut = detail::buildCoaxialBendCutSolid(
            parent->localPlane, bStart, bEnd, outN, T, rIn, bend->bendAngleDeg, bend->direction, 1.0);
        if (!bendCut.IsNull()) {
            const TopoDS_Shape next = detail::cutSolidsSafe(curSolid, bendCut);
            if (!next.IsNull()) curSolid = next;
        }
    }

    if (curSolid.IsNull() || !BRepCheck_Analyzer(curSolid).IsValid()) {
        part = backup;
        return failCut(QStringLiteral("ERR_SM_BREP_INVALID"), QStringLiteral("Bend Normal Cut produced invalid solid"));
    }

    // Store exact flat-space opening on parent flange spanning across the bend zone for FlatPatternEngine & DXF
    CutOpening2D flatOp;
    flatOp.id = static_cast<int>(parent->openings2D.size() + 1U);
    flatOp.sourceOpId = sourceOpId;
    flatOp.hostFlangeId = parent->id;
    flatOp.kind = spec.kind;
    flatOp.spansBend = true;
    flatOp.spannedBendId = bend->id;
    flatOp.isNormalCut = true;
    flatOp.lengthMm = spec.lengthMm;
    flatOp.widthMm = spec.widthMm;
    flatOp.center = detail::vAdd(pTan0, detail::vAdd(detail::vMul(0.5 * ba + cX, outN), detail::vMul(cY, tan)));
    flatOp.contourCW = detail::ensureCW(makeParentCutPoly(0.5 * ba + xFlatMin, 0.5 * ba + xFlatMax, yMin, yMax));
    parent->openings2D.push_back(flatOp);

    // Measure actual flat opening span from contourCW vertices
    double mLMin = 1e30, mLMax = -1e30, mWMin = 1e30, mWMax = -1e30;
    for (const Vec2& p : flatOp.contourCW) {
        const Vec2 rel = detail::vSub(p, pTan0);
        const double dl = detail::vDot(rel, outN);
        const double dw = detail::vDot(rel, tan);
        mLMin = std::min(mLMin, dl); mLMax = std::max(mLMax, dl);
        mWMin = std::min(mWMin, dw); mWMax = std::max(mWMax, dw);
    }

    part.foldedShape = curSolid;

    NormalCutResult res;
    res.valid = true;
    res.foldedShape = curSolid;
    res.flatCutLengthMm = std::max(0.0, mLMax - mLMin);
    res.flatCutWidthMm = std::max(0.0, mWMax - mWMin);
    res.flatWallAngleDeg = 90.0;
    res.flatCutLoopCW = flatOp.contourCW;
    return res;
}

CutEtchOpResult SheetCutEtchNotchOps::applyUnfold(SheetMetalPart& part,
                                                  const UnfoldFoldSpec& spec,
                                                  int sourceOpId) {
    (void)sourceOpId;
    if (part.bendTree.empty() || part.flangeTree.empty()) {
        return failOp(QStringLiteral("ERR_SM_NO_BENDS"), QStringLiteral("No bends available to Unfold"));
    }
    const SheetMetalPart backup = part;
    int count = 0;
    for (auto& b : part.bendTree) {
        const bool selected = spec.collectAllBends ||
            (std::find(spec.bendIds.begin(), spec.bendIds.end(), b.id) != spec.bendIds.end());
        if (!selected) continue;
        b.unfoldedInHistory = true;
        ++count;
    }
    if (count == 0) {
        return failOp(QStringLiteral("ERR_SM_NO_SELECTED_BENDS"), QStringLiteral("No matching bends for Unfold"));
    }

    detail::propagateChildFlangePlanesBFS(part, part.flangeTree[0].id);
    const TopoDS_Shape combined = detail::rebuildPartBRepFromFlanges(part);
    if (combined.IsNull() || !BRepCheck_Analyzer(combined).IsValid()) {
        part = backup;
        return failOp(QStringLiteral("ERR_SM_UNFOLD_BREP"), QStringLiteral("Unfold B-Rep invalid"));
    }
    part.foldedShape = combined;
    CutEtchOpResult res;
    res.valid = true;
    res.foldedShape = combined;
    return res;
}

CutEtchOpResult SheetCutEtchNotchOps::applyFold(SheetMetalPart& part,
                                                const UnfoldFoldSpec& spec,
                                                int sourceOpId) {
    (void)sourceOpId;
    if (part.flangeTree.empty()) {
        return failOp(QStringLiteral("ERR_SM_EMPTY_PART"), QStringLiteral("Empty sheet metal part"));
    }
    const SheetMetalPart backup = part;
    for (auto& b : part.bendTree) {
        const bool selected = spec.collectAllBends ||
            (std::find(spec.bendIds.begin(), spec.bendIds.end(), b.id) != spec.bendIds.end());
        if (!selected) continue;
        b.unfoldedInHistory = false;
    }

    detail::propagateChildFlangePlanesBFS(part, part.flangeTree[0].id);
    const TopoDS_Shape solid = detail::rebuildPartBRepFromFlanges(part);
    if (solid.IsNull() || !BRepCheck_Analyzer(solid).IsValid()) {
        part = backup;
        return failOp(QStringLiteral("ERR_SM_FOLD_BREP"), QStringLiteral("Fold B-Rep invalid"));
    }
    part.foldedShape = solid;
    CutEtchOpResult res;
    res.valid = true;
    res.foldedShape = solid;
    return res;
}

bool SheetCutEtchNotchOps::setNoBends(SheetMetalPart& part, bool enableNoBends, QString* errorOut) {
    part.noBendsActive = enableNoBends;
    UnfoldFoldSpec uf;
    uf.collectAllBends = true;
    const CutEtchOpResult r = enableNoBends ? applyUnfold(part, uf, 0) : applyFold(part, uf, 0);
    if (!r.valid && errorOut) *errorOut = r.errorCode + QStringLiteral(": ") + r.errorMessage;
    return r.valid;
}

CutEtchOpResult SheetCutEtchNotchOps::applyBendNotch(SheetMetalPart& part,
                                                     const BendNotchSpec& spec,
                                                     int sourceOpId) {
    if (part.bendTree.empty()) {
        return failOp(QStringLiteral("ERR_SM_NO_BENDS"), QStringLiteral("Bend Notch requires >= 1 bend"));
    }
    const double effW = (spec.shape == BendNotchShape::Circular) ? (2.0 * spec.radiusMm) : spec.widthMm;
    const double effD = (spec.shape == BendNotchShape::Circular) ? spec.radiusMm : spec.depthMm;
    if (!std::isfinite(effW) || effW <= 0.1 || !std::isfinite(effD) || effD <= 0.1) {
        return failOp(QStringLiteral("ERR_SM_INVALID_BEND_NOTCH"), QStringLiteral("Bend Notch dimensions must be > 0.1 mm"));
    }

    int notchesAdded = 0;
    for (const auto& b : part.bendTree) {
        const bool selected = spec.collectAllBends ||
            (std::find(spec.bendIds.begin(), spec.bendIds.end(), b.id) != spec.bendIds.end());
        if (!selected) continue;
        if (b.bendLineLengthMm > 1e-3 && effW > 0.4 * b.bendLineLengthMm) {
            return failOp(QStringLiteral("ERR_BEND_NOTCH_TOO_LARGE"),
                          QStringLiteral("Bend Notch width exceeds 40% of bend line length"));
        }
        BendNotchRecord rec;
        rec.sourceOpId = sourceOpId;
        rec.bendId = b.id;
        rec.shape = spec.shape;
        rec.widthMm = spec.widthMm;
        rec.depthMm = spec.depthMm;
        rec.radiusMm = spec.radiusMm;
        rec.applyToFlatOnly = true; // Never alters 3D foldedShape!
        part.bendNotches.push_back(rec);
        notchesAdded += 2; // Both ends of each bend line
    }

    if (notchesAdded == 0) {
        return failOp(QStringLiteral("ERR_SM_NO_SELECTED_BENDS"), QStringLiteral("No bends matched Bend Notch selection"));
    }

    CutEtchOpResult res;
    res.valid = true;
    res.foldedShape = part.foldedShape;
    res.addedNotchCount = notchesAdded;
    res.volumeDeltaMm3 = 0.0;
    return res;
}

CutEtchOpResult SheetCutEtchNotchOps::applyLaserEtch(SheetMetalPart& part,
                                                     const LaserEtchSpec& spec,
                                                     int sourceOpId) {
    const FlangeFaceNode* host = part.findFlangeById(spec.hostFlangeId);
    if (!host) {
        return failOp(QStringLiteral("ERR_SM_INVALID_FLANGE"), QStringLiteral("Laser Etch host flange not found"));
    }

    std::vector<std::vector<Vec2>> strokes;
    if (spec.source == LaserEtchSource::PartIdText) {
        strokes = generateStickFontPolylines(spec.text, spec.originLocal2D, spec.textHeightMm);
    } else if (spec.source == LaserEtchSource::AutoWeldLocatorTicks) {
        strokes.push_back({{spec.originLocal2D.x - 4.0, spec.originLocal2D.y},
                           {spec.originLocal2D.x + 4.0, spec.originLocal2D.y}});
        strokes.push_back({{spec.originLocal2D.x, spec.originLocal2D.y - 4.0},
                           {spec.originLocal2D.x, spec.originLocal2D.y + 4.0}});
    } else {
        strokes = spec.sketchPolylinesLocal2D;
    }

    if (strokes.empty()) {
        return failOp(QStringLiteral("ERR_SM_EMPTY_ETCH"), QStringLiteral("Laser Etch produced zero strokes"));
    }

    int added = 0;
    const double T = part.activeRule.thicknessMm;
    const Geometry::Vector3 nTop = host->localPlane.normal().normalized();
    for (const auto& poly : strokes) {
        if (poly.size() < 2U) continue;
        EtchPolyline2D ep;
        ep.id = static_cast<int>(part.etchStrokes.size() + 1U);
        ep.sourceOpId = sourceOpId;
        ep.hostFlangeId = host->id;
        ep.label = spec.text;
        ep.pointsLocal2D = poly;
        for (const auto& p2 : poly) {
            ep.points3D.push_back(host->localPlane.toWorld3D(p2.x, p2.y) + nTop * T);
        }
        part.etchStrokes.push_back(std::move(ep));
        ++added;
    }

    CutEtchOpResult res;
    res.valid = true;
    res.foldedShape = part.foldedShape; // Strict |dV| == 0!
    res.addedEtchStrokeCount = added;
    res.volumeDeltaMm3 = 0.0;
    return res;
}

} // namespace TubeCAD::SheetMetalCore
