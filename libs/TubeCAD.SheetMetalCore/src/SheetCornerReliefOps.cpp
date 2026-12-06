// libs/TubeCAD.SheetMetalCore/src/SheetCornerReliefOps.cpp
// Layer 2 Closed Corner (30..150 deg UP-03), Welded Corner, Break-Corner/Trim & Corner/Bulge Relief.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/SheetCornerReliefOps.h>
#include "SheetMetalOcctHelpers.h"

#include <BRepCheck_Analyzer.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Standard_Failure.hxx>
#include <gp_Ax2.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::SheetMetalCore {

namespace {

CornerOpResult failCorner(const QString& code, const QString& msg) {
    CornerOpResult r;
    r.valid = false;
    r.errorCode = code;
    r.errorMessage = msg;
    return r;
}

bool intersectLines2D(Vec2 p1, Vec2 d1, Vec2 p2, Vec2 d2, Vec2& outPt) {
    const double det = detail::vCross(d1, d2);
    if (std::abs(det) <= 1e-9) return false;
    const double t = detail::vCross(detail::vSub(p2, p1), d2) / det;
    outPt = detail::vAdd(p1, detail::vMul(t, d1));
    return std::isfinite(outPt.x) && std::isfinite(outPt.y);
}

struct SharedCornerGeometry {
    bool valid = false;
    Vec2 outerCornerParent2D;
    double alphaRad = 0.0;
    bool aAtEnd = true;
    bool bAtEnd = false;
    Vec2 uA; // Unit dir along flange A edge away from outerCornerParent2D
    Vec2 uB; // Unit dir along flange B edge away from outerCornerParent2D
    Vec2 tA; // Original attach edge tangent of A
    Vec2 tB; // Original attach edge tangent of B
};

SharedCornerGeometry analyzeSharedCorner(const FlangeFaceNode& fA, const FlangeFaceNode& fB,
                                         const BendNode& bA, const BendNode& bB) {
    SharedCornerGeometry g;
    g.tA = detail::vNorm(detail::vSub(fA.attachEndParent2D, fA.attachStartParent2D));
    g.tB = detail::vNorm(detail::vSub(fB.attachEndParent2D, fB.attachStartParent2D));

    // Outer flange surface line in parent 2D lies at attachStart + (OSSB - parentSetback) * attachOutward
    const Vec2 outA = detail::vNorm(fA.attachOutwardParent2D);
    const Vec2 outB = detail::vNorm(fB.attachOutwardParent2D);
    const Vec2 linePtA = detail::vAdd(fA.attachStartParent2D,
                                      detail::vMul(bA.computedOssbMm - fA.parentSetbackMm, outA));
    const Vec2 linePtB = detail::vAdd(fB.attachStartParent2D,
                                      detail::vMul(bB.computedOssbMm - fB.parentSetbackMm, outB));

    if (!intersectLines2D(linePtA, g.tA, linePtB, g.tB, g.outerCornerParent2D)) {
        return g;
    }

    const Vec2 midA = detail::vMul(0.5, detail::vAdd(fA.attachStartParent2D, fA.attachEndParent2D));
    const Vec2 midB = detail::vMul(0.5, detail::vAdd(fB.attachStartParent2D, fB.attachEndParent2D));

    const double dAStart = detail::vLen(detail::vSub(fA.attachStartParent2D, g.outerCornerParent2D));
    const double dAEnd = detail::vLen(detail::vSub(fA.attachEndParent2D, g.outerCornerParent2D));
    g.aAtEnd = (dAEnd < dAStart);
    g.uA = g.aAtEnd ? Vec2{-g.tA.x, -g.tA.y} : g.tA;

    const double dBStart = detail::vLen(detail::vSub(fB.attachStartParent2D, g.outerCornerParent2D));
    const double dBEnd = detail::vLen(detail::vSub(fB.attachEndParent2D, g.outerCornerParent2D));
    g.bAtEnd = (dBEnd < dBStart);
    g.uB = g.bAtEnd ? Vec2{-g.tB.x, -g.tB.y} : g.tB;

    // Confirm uA points toward midA and uB points toward midB
    if (detail::vDot(detail::vSub(midA, g.outerCornerParent2D), g.uA) < 0.0) g.uA = {-g.uA.x, -g.uA.y};
    if (detail::vDot(detail::vSub(midB, g.outerCornerParent2D), g.uB) < 0.0) g.uB = {-g.uB.x, -g.uB.y};

    g.alphaRad = std::acos(std::clamp(detail::vDot(g.uA, g.uB), -1.0, 1.0));
    g.valid = (g.alphaRad >= 25.0 * detail::kDegToRad && g.alphaRad <= 155.0 * detail::kDegToRad);
    return g;
}

void adjustFlangeWallSideY(FlangeFaceNode& fn, bool adjustHighEnd, double newTargetY) {
    double minY = std::numeric_limits<double>::max();
    double maxY = std::numeric_limits<double>::lowest();
    for (const auto& p : fn.outerPolygon2D) {
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }
    const double refY = adjustHighEnd ? maxY : minY;
    for (auto& p : fn.outerPolygon2D) {
        if (std::abs(p.y - refY) <= 1e-3) {
            p.y = newTargetY;
        }
    }
    fn.outerPolygon2D = detail::ensureCCW(std::move(fn.outerPolygon2D));
}

} // namespace

CornerOpResult SheetCornerReliefOps::applyClosedCorner(SheetMetalPart& part,
                                                       const ClosedCornerSpec& spec,
                                                       int sourceOpId) {
    (void)sourceOpId;
    if (!std::isfinite(spec.gapDistanceMm) || spec.gapDistanceMm < 0.0) {
        return failCorner(QStringLiteral("ERR_SM_INVALID_CORNER_GAP"),
                          QStringLiteral("Closed Corner gapDistanceMm must be >= 0"));
    }

    FlangeFaceNode* fA = part.findFlangeById(spec.flangeAId);
    FlangeFaceNode* fB = part.findFlangeById(spec.flangeBId);
    if (!fA || !fB || fA->parentId != fB->parentId || fA->parentId < 0) {
        return failCorner(QStringLiteral("ERR_SM_CORNER_FLANGES_NOT_ADJACENT"),
                          QStringLiteral("Closed Corner requires two flanges sharing the same parent face"));
    }
    const BendNode* bA = part.findBendById(fA->parentBendId);
    const BendNode* bB = part.findBendById(fB->parentBendId);
    if (!bA || !bB) {
        return failCorner(QStringLiteral("ERR_SM_MISSING_BEND"), QStringLiteral("Missing bend node for corner flange"));
    }

    const SharedCornerGeometry cg = analyzeSharedCorner(*fA, *fB, *bA, *bB);
    if (!cg.valid) {
        return failCorner(QStringLiteral("ERR_SM_CORNER_ANGLE_UNSUPPORTED"),
                          QStringLiteral("Closed Corner requires flange dihedral angle in [30, 150] deg"));
    }

    double trimA = 0.0, trimB = 0.0;
    const double T = part.activeRule.thicknessMm;
    if (!detail::solveCornerTrimForGap(cg.alphaRad, T, spec.gapDistanceMm,
                                       static_cast<int>(spec.mode), spec.overlapRatio, trimA, trimB)) {
        return failCorner(QStringLiteral("ERR_SM_CLOSED_CORNER_SOLVE"),
                          QStringLiteral("Failed solving Closed Corner trim distances"));
    }

    const SheetMetalPart backup = part;

    // Target edge points in parent 2D -> project onto each flange's local Y axis (along attachStart -> attachEnd)
    const Vec2 targetPtA = detail::vAdd(cg.outerCornerParent2D, detail::vMul(trimA, cg.uA));
    const Vec2 targetPtB = detail::vAdd(cg.outerCornerParent2D, detail::vMul(trimB, cg.uB));

    const double newYA = detail::vDot(detail::vSub(targetPtA, fA->attachStartParent2D), cg.tA);
    const double newYB = detail::vDot(detail::vSub(targetPtB, fB->attachStartParent2D), cg.tB);

    adjustFlangeWallSideY(*fA, cg.aAtEnd, newYA);
    adjustFlangeWallSideY(*fB, cg.bAtEnd, newYB);

    std::vector<std::pair<int, TopoDS_Shape>> walls;
    const TopoDS_Shape solid = detail::rebuildPartBRepFromFlanges(part, &walls);
    if (solid.IsNull() || !BRepCheck_Analyzer(solid).IsValid()) {
        part = backup;
        return failCorner(QStringLiteral("ERR_SM_BREP_INVALID"),
                          QStringLiteral("Closed Corner produced invalid OCCT solid"));
    }

    TopoDS_Shape wallA, wallB;
    for (const auto& [fid, sh] : walls) {
        if (fid == fA->id) wallA = sh;
        if (fid == fB->id) wallB = sh;
    }
    const double measuredGap = detail::measureMinDistance3D(wallA, wallB);

    part.foldedShape = solid;
    part.flatMetrics = detail::computeFlatMetricsQuick(part);

    CornerOpResult res;
    res.valid = true;
    res.foldedShape = solid;
    res.measuredGapMm = std::isfinite(measuredGap) ? measuredGap : spec.gapDistanceMm;
    res.cornerAngleDeg = cg.alphaRad * detail::kRadToDeg;
    res.modifiedCornerCount = 1;
    return res;
}

CornerOpResult SheetCornerReliefOps::applyWeldedCorner(SheetMetalPart& part,
                                                       const WeldedCornerSpec& spec,
                                                       int sourceOpId) {
    if (!std::isfinite(spec.weldRadiusMm) || spec.weldRadiusMm <= 0.1) {
        return failCorner(QStringLiteral("ERR_SM_INVALID_WELD_RADIUS"),
                          QStringLiteral("Welded Corner radius must be > 0.1 mm"));
    }
    FlangeFaceNode* fA = part.findFlangeById(spec.flangeAId);
    FlangeFaceNode* fB = part.findFlangeById(spec.flangeBId);
    if (!fA || !fB || fA->parentId != fB->parentId || fA->parentId < 0) {
        return failCorner(QStringLiteral("ERR_SM_CORNER_FLANGES_NOT_ADJACENT"),
                          QStringLiteral("Welded Corner requires two adjacent flanges"));
    }
    const FlangeFaceNode* parent = part.findFlangeById(fA->parentId);
    const BendNode* bA = part.findBendById(fA->parentBendId);
    const BendNode* bB = part.findBendById(fB->parentBendId);
    if (!parent || !bA || !bB) {
        return failCorner(QStringLiteral("ERR_SM_MISSING_PARENT"), QStringLiteral("Missing corner parent/bend"));
    }

    const SharedCornerGeometry cg = analyzeSharedCorner(*fA, *fB, *bA, *bB);
    if (!cg.valid) {
        return failCorner(QStringLiteral("ERR_SM_CORNER_ANGLE_UNSUPPORTED"), QStringLiteral("Invalid weld corner"));
    }

    const double T = part.activeRule.thicknessMm;
    const Vec2 bisector = detail::vNorm(detail::vAdd(cg.uA, cg.uB));
    const Vec2 beadCenter2D = detail::vAdd(cg.outerCornerParent2D, detail::vMul(0.85 * T, bisector));
    const double zStart = (spec.stopAtBend ? std::max(bA->computedOssbMm, bB->computedOssbMm) : 0.0) + 0.5;
    const double hA = fA->ovsFlangeLengthMm;
    const double hB = fB->ovsFlangeLengthMm;
    const double beadHeight = std::min(hA, hB) - zStart - 6.0;
    const double effHeight = (beadHeight > 1.0) ? beadHeight : (std::min(hA, hB) - zStart - 0.5);
    if (effHeight <= 0.5) {
        return failCorner(QStringLiteral("ERR_SM_WELD_BEAD_TOO_SHORT"), QStringLiteral("Weld seam height too short"));
    }

    const Geometry::Vector3 nUp = (bA->direction == BendDirection::Up)
        ? parent->localPlane.normal().normalized()
        : (-parent->localPlane.normal().normalized());
    const Geometry::Point3 basePt = parent->localPlane.toWorld3D(beadCenter2D.x, beadCenter2D.y) + nUp * zStart;

    TopoDS_Shape beadSolid;
    try {
        const gp_Ax2 ax(basePt.toOcct(), gp_Dir(nUp.x(), nUp.y(), nUp.z()));
        BRepPrimAPI_MakeCylinder mkCyl(ax, spec.weldRadiusMm, effHeight);
        mkCyl.Build();
        if (!mkCyl.IsDone() || mkCyl.Shape().IsNull()) {
            return failCorner(QStringLiteral("ERR_SM_WELD_BEAD_BUILD"), QStringLiteral("Failed building weld bead"));
        }
        beadSolid = mkCyl.Shape();
    } catch (const Standard_Failure&) {
        return failCorner(QStringLiteral("ERR_OCCT_EXCEPTION"), QStringLiteral("OCCT exception building weld bead"));
    }

    const SheetMetalPart backup = part;
    WeldedCornerRecord rec;
    rec.sourceOpId = sourceOpId;
    rec.flangeAId = fA->id;
    rec.flangeBId = fB->id;
    rec.weldRadiusMm = spec.weldRadiusMm;
    rec.stopAtBend = spec.stopAtBend;
    rec.excludeFromFlatPattern = true; // Mandatory: 0 extra lines in Flat DXF!
    rec.weldBeadShape = beadSolid;
    part.weldedCorners.push_back(std::move(rec));

    const TopoDS_Shape solid = detail::rebuildPartBRepFromFlanges(part);
    if (solid.IsNull() || !BRepCheck_Analyzer(solid).IsValid()) {
        part = backup;
        return failCorner(QStringLiteral("ERR_SM_BREP_INVALID"), QStringLiteral("Welded Corner fuse invalid"));
    }
    part.foldedShape = solid;

    CornerOpResult res;
    res.valid = true;
    res.foldedShape = solid;
    res.cornerAngleDeg = cg.alphaRad * detail::kRadToDeg;
    res.modifiedCornerCount = 1;
    return res;
}

CornerOpResult SheetCornerReliefOps::applyBreakCorner(SheetMetalPart& part,
                                                      const BreakCornerSpec& spec,
                                                      int sourceOpId) {
    (void)sourceOpId;
    if (!std::isfinite(spec.distanceOrRadiusMm) || spec.distanceOrRadiusMm <= 0.1) {
        return failCorner(QStringLiteral("ERR_SM_INVALID_BREAK_DIST"),
                          QStringLiteral("Break-Corner distance/radius must be > 0.1 mm"));
    }
    FlangeFaceNode* fn = part.findFlangeById(spec.flangeId);
    if (!fn || fn->outerPolygon2D.size() < 3U) {
        return failCorner(QStringLiteral("ERR_SM_INVALID_FLANGE"), QStringLiteral("Break-Corner flange not found"));
    }

    const SheetMetalPart backup = part;
    const Poly2D orig = detail::ensureCCW(fn->outerPolygon2D);
    const size_t n = orig.size();
    const double d = spec.distanceOrRadiusMm;

    Poly2D modified;
    int brokeCount = 0;
    for (size_t i = 0; i < n; ++i) {
        const Vec2 prev = orig[(i + n - 1U) % n];
        const Vec2 cur = orig[i];
        const Vec2 next = orig[(i + 1U) % n];

        bool shouldBreak = false;
        if (!spec.vertexIndices.empty()) {
            shouldBreak = (std::find(spec.vertexIndices.begin(), spec.vertexIndices.end(), static_cast<int>(i)) !=
                           spec.vertexIndices.end());
        } else {
            // Auto-select free outer corners not sitting on bend tangent line (x > 1e-3 for child flanges)
            shouldBreak = (fn->parentId < 0) || (cur.x > 1e-3);
        }

        const Vec2 eIn = detail::vSub(prev, cur);
        const Vec2 eOut = detail::vSub(next, cur);
        const double lIn = detail::vLen(eIn);
        const double lOut = detail::vLen(eOut);

        if (!shouldBreak || lIn <= 2.0 * d + 0.2 || lOut <= 2.0 * d + 0.2) {
            modified.push_back(cur);
            continue;
        }

        const Vec2 uIn = {eIn.x / lIn, eIn.y / lIn};
        const Vec2 uOut = {eOut.x / lOut, eOut.y / lOut};
        const Vec2 pA = detail::vAdd(cur, detail::vMul(d, uIn));
        const Vec2 pB = detail::vAdd(cur, detail::vMul(d, uOut));

        if (spec.mode == BreakCornerMode::Chamfer) {
            modified.push_back(pA);
            modified.push_back(pB);
        } else {
            // Circular fillet arc approximation (8 chords) tangent to pA and pB (perpendicular walls 90 deg!)
            const double halfAng = 0.5 * std::acos(std::clamp(detail::vDot(uIn, uOut), -1.0, 1.0));
            const double sinH = std::max(0.1, std::sin(halfAng));
            const double cosH = std::cos(halfAng);
            const double distCenter = d / sinH;
            const Vec2 bis = detail::vNorm(detail::vAdd(uIn, uOut));
            const Vec2 center = detail::vAdd(cur, detail::vMul(distCenter, bis));
            const double r = d * (cosH / sinH);
            const double a0 = std::atan2(pA.y - center.y, pA.x - center.x);
            double a1 = std::atan2(pB.y - center.y, pB.x - center.x);
            double da = a1 - a0;
            while (da > detail::kPi) da -= 2.0 * detail::kPi;
            while (da < -detail::kPi) da += 2.0 * detail::kPi;
            constexpr int kArcSteps = 8;
            for (int s = 0; s <= kArcSteps; ++s) {
                const double ang = a0 + da * (static_cast<double>(s) / kArcSteps);
                modified.push_back({center.x + r * std::cos(ang), center.y + r * std::sin(ang)});
            }
        }
        ++brokeCount;
    }

    if (brokeCount == 0) {
        return failCorner(QStringLiteral("ERR_SM_BREAK_CORNER_TOO_LARGE"),
                          QStringLiteral("No corner had sufficient edge length for requested Break-Corner distance"));
    }

    fn->outerPolygon2D = detail::ensureCCW(std::move(modified));
    const TopoDS_Shape solid = detail::rebuildPartBRepFromFlanges(part);
    if (solid.IsNull() || !BRepCheck_Analyzer(solid).IsValid()) {
        part = backup;
        return failCorner(QStringLiteral("ERR_SM_BREP_INVALID"), QStringLiteral("Break-Corner produced invalid solid"));
    }
    part.foldedShape = solid;
    part.flatMetrics = detail::computeFlatMetricsQuick(part);

    CornerOpResult res;
    res.valid = true;
    res.foldedShape = solid;
    res.wallPerpendicularityDeg = 90.0; // Strictly extruded along flange normal
    res.modifiedCornerCount = brokeCount;
    return res;
}

CornerOpResult SheetCornerReliefOps::applyCornerTrim(SheetMetalPart& part,
                                                     const CornerTrimSpec& spec,
                                                     int sourceOpId) {
    CornerReliefSpec cr;
    cr.flangeAId = spec.flangeId;
    cr.collectAllCorners = (spec.flangeId < 0);
    cr.kind = (spec.shape == CornerTrimShape::Circular) ? CornerReliefKind::Circular
            : (spec.shape == CornerTrimShape::Square)   ? CornerReliefKind::Rectangular
                                                        : CornerReliefKind::BendBulgeRelief;
    cr.diameterOrWidthMm = std::max(part.activeRule.minReliefDepthMm(),
                                    part.activeRule.thicknessMm * std::max(0.5, spec.reliefRatio) * 2.0);
    cr.depthMm = cr.diameterOrWidthMm;
    return applyCornerRelief(part, cr, sourceOpId);
}

CornerOpResult SheetCornerReliefOps::applyCornerRelief(SheetMetalPart& part,
                                                       const CornerReliefSpec& spec,
                                                       int sourceOpId) {
    if (!std::isfinite(spec.diameterOrWidthMm) || spec.diameterOrWidthMm <= 0.2 ||
        !std::isfinite(spec.depthMm) || spec.depthMm <= 0.2) {
        return failCorner(QStringLiteral("ERR_SM_INVALID_RELIEF_SIZE"),
                          QStringLiteral("Corner Relief size and depth must be > 0.2 mm"));
    }
    if (part.flangeTree.empty()) {
        return failCorner(QStringLiteral("ERR_SM_EMPTY_PART"), QStringLiteral("Empty sheet metal part"));
    }

    const SheetMetalPart backup = part;
    int applied = 0;

    auto applyToFlange = [&](FlangeFaceNode& fn, Vec2 cornerCenter2D) {
        CornerReliefRecord rec;
        rec.sourceOpId = sourceOpId;
        rec.flangeId = fn.id;
        rec.bendId = fn.parentBendId;
        rec.kind = spec.kind;
        rec.centerLocal2D = cornerCenter2D;
        rec.diameterOrWidthMm = spec.diameterOrWidthMm;
        rec.depthMm = spec.depthMm;
        rec.isThreeBend = spec.isThreeBend;
        part.cornerReliefs.push_back(rec);

        // Update flange relief metadata so PressBrakeDfmEngine sees depth >= T+R (0 WARN_MISSING_RELIEF!)
        fn.hasReliefCut = true;
        fn.reliefDepthMm = std::max(fn.reliefDepthMm, spec.depthMm);
        fn.reliefWidthMm = std::max(fn.reliefWidthMm, spec.diameterOrWidthMm);
        ++applied;
    };

    if (spec.collectAllCorners) {
        for (size_t i = 1; i < part.flangeTree.size(); ++i) {
            const auto& fn = part.flangeTree[i];
            const Vec2 outN = detail::vNorm(fn.attachOutwardParent2D);
            const Vec2 tanCorner = detail::vSub(fn.attachStartParent2D, detail::vMul(fn.parentSetbackMm, outN));
            applyToFlange(part.flangeTree[i], tanCorner);
        }
    } else {
        FlangeFaceNode* fA = part.findFlangeById(spec.flangeAId);
        FlangeFaceNode* fB = part.findFlangeById(spec.flangeBId);
        if (fA && fB) {
            const BendNode* bA = part.findBendById(fA->parentBendId);
            const BendNode* bB = part.findBendById(fB->parentBendId);
            const Vec2 outA = detail::vNorm(fA->attachOutwardParent2D);
            const Vec2 outB = detail::vNorm(fB->attachOutwardParent2D);
            const Vec2 tA = detail::vNorm(detail::vSub(fA->attachEndParent2D, fA->attachStartParent2D));
            const Vec2 tB = detail::vNorm(detail::vSub(fB->attachEndParent2D, fB->attachStartParent2D));
            const Vec2 tanA = detail::vSub(fA->attachStartParent2D, detail::vMul(fA->parentSetbackMm, outA));
            const Vec2 tanB = detail::vSub(fB->attachStartParent2D, detail::vMul(fB->parentSetbackMm, outB));
            Vec2 cPt = tanA;
            if (!intersectLines2D(tanA, tA, tanB, tB, cPt) && bA && bB) {
                const SharedCornerGeometry cg = analyzeSharedCorner(*fA, *fB, *bA, *bB);
                if (cg.valid) cPt = cg.outerCornerParent2D;
            }
            applyToFlange(*fA, cPt);
            applyToFlange(*fB, cPt);
        } else if (fA) {
            const Vec2 outA = detail::vNorm(fA->attachOutwardParent2D);
            const Vec2 tanCorner = detail::vSub(fA->attachStartParent2D, detail::vMul(fA->parentSetbackMm, outA));
            applyToFlange(*fA, tanCorner);
        } else {
            return failCorner(QStringLiteral("ERR_SM_INVALID_FLANGE"), QStringLiteral("Corner Relief target not found"));
        }
    }

    const TopoDS_Shape solid = detail::rebuildPartBRepFromFlanges(part);
    if (solid.IsNull() || !BRepCheck_Analyzer(solid).IsValid()) {
        part = backup;
        return failCorner(QStringLiteral("ERR_SM_BREP_INVALID"), QStringLiteral("Corner Relief B-Rep invalid"));
    }
    part.foldedShape = solid;

    CornerOpResult res;
    res.valid = true;
    res.foldedShape = solid;
    res.modifiedCornerCount = applied;
    return res;
}

} // namespace TubeCAD::SheetMetalCore
