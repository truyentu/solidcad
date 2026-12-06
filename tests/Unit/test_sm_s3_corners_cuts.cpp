// tests/Unit/test_sm_s3_corners_cuts.cpp
// SM-S3 Headless TDD Suite: GB-SM-09 (Closed Corner 90 deg & 115 deg, Welded Corner, Break-Corner,
// Corner/Bulge Relief), GB-SM-10 (Normal Cut vs Unfold->Cut->Fold <= 0.010 mm, Bend Notch 4 V-notches,
// Native Laser Etch |dV| == 0, No Bends).
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/SheetCornerReliefOps.h>
#include <TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

using namespace TubeCAD;
using namespace TubeCAD::SheetMetalCore;

constexpr double kPi = 3.14159265358979323846;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        std::exit(1);
    }
}

void expectNear(double actual, double expected, double tol, const char* msg) {
    if (!std::isfinite(actual) || std::abs(actual - expected) > tol) {
        std::cerr << "[FAIL] " << msg << ": actual=" << actual
                  << ", expected=" << expected << ", tol=" << tol << "\n";
        std::exit(1);
    }
}

double shapeVol(const TopoDS_Shape& s) {
    GProp_GProps gp;
    BRepGProp::VolumeProperties(s, gp);
    return std::abs(gp.Mass());
}

SheetMetalPart makePolyBasePart(const std::vector<std::pair<double, double>>& loop, const ShopRuleSpec& rule) {
    SheetMetalPart part;
    part.id = 1;
    part.name = QStringLiteral("CornerPart");
    part.activeRule = rule;
    BaseFlangeSpec bf;
    bf.isOpenContour = false;
    bf.closedLoops2D = {loop};
    SheetOpRecord op;
    op.id = 1;
    op.kind = SheetOpKind::BaseFlange;
    op.baseFlange = bf;
    part.operations.push_back(op);
    QString err;
    expect(part.rebuild(&err), "Base poly part rebuild");
    return part;
}

void testGbSm09ClosedWeldedBreakAndBulgeRelief() {
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));

    // 1. 90 deg Closed Corner Butt Gap = 0.50 mm + Break-Corner Chamfer 5.0 mm + Circular Relief Ø4.5 + Welded Corner
    {
        SheetMetalPart part = makePolyBasePart({{0.0, 0.0}, {120.0, 0.0}, {120.0, 90.0}, {0.0, 90.0}}, rule);
        EdgeFlangeSpec ef;
        ef.parentFlangeId = 0;
        ef.edgeIndices = {1, 2}; // 90 deg corner at (120, 90)
        ef.angleDeg = 90.0;
        ef.lengthMm = 45.0;
        ef.autoMiter = false; // Leave open first, then close with ClosedCorner!
        const EdgeFlangeResult efRes = EdgeFlangeBuilder::apply(part, ef, nullptr, 2);
        expect(efRes.valid && efRes.addedFlangeIds.size() == 2U, "GB-SM-09 90 deg base + 2 flanges");

        ClosedCornerSpec cc;
        cc.flangeAId = efRes.addedFlangeIds[0];
        cc.flangeBId = efRes.addedFlangeIds[1];
        cc.mode = ClosedCornerMode::Butt;
        cc.gapDistanceMm = 0.50;
        const CornerOpResult ccRes = SheetCornerReliefOps::applyClosedCorner(part, cc, 3);
        expect(ccRes.valid && BRepCheck_Analyzer(ccRes.foldedShape).IsValid(), "GB-SM-09 90 deg ClosedCorner valid");
        expectNear(ccRes.cornerAngleDeg, 90.0, 0.05, "GB-SM-09 90 deg angle");
        expectNear(ccRes.measuredGapMm, 0.500, 0.010, "GB-SM-09 90 deg ClosedCorner gap = 0.500 mm");

        // Break-Corner Chamfer 5.0 mm -> 90 deg perpendicular wall
        BreakCornerSpec bc;
        bc.flangeId = efRes.addedFlangeIds[0];
        bc.mode = BreakCornerMode::Chamfer;
        bc.distanceOrRadiusMm = 5.0;
        const CornerOpResult bcRes = SheetCornerReliefOps::applyBreakCorner(part, bc, 4);
        expect(bcRes.valid && BRepCheck_Analyzer(bcRes.foldedShape).IsValid(), "GB-SM-09 Break-Corner Chamfer 5mm valid");
        expectNear(bcRes.wallPerpendicularityDeg, 90.0, 0.05, "GB-SM-09 Break-Corner wall 90 deg");

        // Corner Relief Circular Ø4.5 mm + Solid Edge Bend Bulge Relief
        CornerReliefSpec cr;
        cr.flangeAId = efRes.addedFlangeIds[0];
        cr.flangeBId = efRes.addedFlangeIds[1];
        cr.kind = CornerReliefKind::BendBulgeRelief;
        cr.diameterOrWidthMm = 4.5;
        cr.depthMm = 4.5;
        const CornerOpResult crRes = SheetCornerReliefOps::applyCornerRelief(part, cr, 5);
        expect(crRes.valid && BRepCheck_Analyzer(crRes.foldedShape).IsValid(), "GB-SM-09 Bend Bulge Relief valid");
        expect(!part.cornerReliefs.empty() && part.cornerReliefs.back().depthMm >= rule.minReliefDepthMm(),
               "GB-SM-09 Corner Relief recorded with depth >= T+R");

        // Welded Corner R=2.0 mm: appears on 3D solid, flagged excludeFromFlatPattern = true
        const double volBeforeWeld = shapeVol(part.foldedShape);
        WeldedCornerSpec wc;
        wc.flangeAId = efRes.addedFlangeIds[0];
        wc.flangeBId = efRes.addedFlangeIds[1];
        wc.weldRadiusMm = 2.0;
        const CornerOpResult wcRes = SheetCornerReliefOps::applyWeldedCorner(part, wc, 6);
        if (!wcRes.valid) std::cerr << "WeldedCorner err: " << wcRes.errorCode.toStdString() << " | " << wcRes.errorMessage.toStdString() << "\n";
        expect(wcRes.valid && BRepCheck_Analyzer(wcRes.foldedShape).IsValid(), "GB-SM-09 Welded Corner valid");
        expect(shapeVol(wcRes.foldedShape) > volBeforeWeld + 1.0, "GB-SM-09 Welded Corner adds 3D weld bead");
        expect(!part.weldedCorners.empty() && part.weldedCorners.back().excludeFromFlatPattern,
               "GB-SM-09 Welded Corner excluded from Flat DXF");
    }

    // 2. Non-90 deg (115 deg oblique corner — Solid Edge UP-03) Closed Corner Butt Gap = 0.500 +/- 0.010 mm!
    {
        // Build trapezoidal plate whose corner at vertex 2 has interior angle 115 deg:
        // v0=(0,0), v1=(120,0), v2=(120 + 80*cos(65), 80*sin(65))? Wait:
        // Interior angle at v1 between edge0 (v0->v1 along +X) and edge1 (v1->v2):
        // dirAway0 = (-1, 0), dirAway1 = (cos(65), sin(65)) -> dot = -cos(65) = cos(115) -> angle = 115 deg!!
        const double ang65 = 65.0 * kPi / 180.0;
        const double x2 = 120.0 + 90.0 * std::cos(ang65);
        const double y2 = 90.0 * std::sin(ang65);
        SheetMetalPart part115 = makePolyBasePart({{0.0, 0.0}, {120.0, 0.0}, {x2, y2}, {0.0, y2}}, rule);

        EdgeFlangeSpec ef;
        ef.parentFlangeId = 0;
        ef.edgeIndices = {0, 1}; // Meet at v1=(120,0) with interior angle = 115 deg!
        ef.angleDeg = 90.0;
        ef.lengthMm = 40.0;
        ef.autoMiter = false;
        const EdgeFlangeResult efRes = EdgeFlangeBuilder::apply(part115, ef, nullptr, 2);
        expect(efRes.valid && efRes.addedFlangeIds.size() == 2U, "GB-SM-09 115 deg flanges built");

        ClosedCornerSpec cc;
        cc.flangeAId = efRes.addedFlangeIds[0];
        cc.flangeBId = efRes.addedFlangeIds[1];
        cc.mode = ClosedCornerMode::Butt;
        cc.gapDistanceMm = 0.50;
        const CornerOpResult ccRes = SheetCornerReliefOps::applyClosedCorner(part115, cc, 3);
        expect(ccRes.valid && BRepCheck_Analyzer(ccRes.foldedShape).IsValid(), "GB-SM-09 115 deg ClosedCorner valid");
        expectNear(ccRes.cornerAngleDeg, 115.0, 0.05, "GB-SM-09 oblique corner angle = 115 deg");
        expectNear(ccRes.measuredGapMm, 0.500, 0.010, "GB-SM-09 115 deg ClosedCorner gap = 0.500 mm");
    }

    std::cout << "[PASS] GB-SM-09 Closed Corner (90 & 115 deg), Welded Corner, Break-Corner & Bend Bulge Relief\n";
}

void testGbSm10NormalCutUnfoldFoldBendNotchAndLaserEtch() {
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));

    // Build U-bracket (2 bends 90 deg) via Base + 2 opposite Edge Flanges
    auto makeUBracket = [&]() {
        SheetMetalPart p = makePolyBasePart({{0.0, 0.0}, {100.0, 0.0}, {100.0, 80.0}, {0.0, 80.0}}, rule);
        EdgeFlangeSpec ef;
        ef.parentFlangeId = 0;
        ef.edgeIndices = {1, 3}; // Two parallel 90 deg bends along Y (length 80 mm)
        ef.angleDeg = 90.0;
        ef.lengthMm = 45.0;
        const EdgeFlangeResult r = EdgeFlangeBuilder::apply(p, ef, nullptr, 2);
        expect(r.valid && p.bendTree.size() == 2U, "U-bracket 2 bends built");
        return p;
    };

    // Method A: Direct Normal Cut 30 x 10 mm spanning Bend #1
    SheetMetalPart partA = makeUBracket();
    const double volBeforeCut = shapeVol(partA.foldedShape);
    NormalCutSpec nc;
    nc.targetBendId = partA.bendTree[0].id;
    nc.kind = CutOpeningKind::Polygon;
    nc.center2D = {0.0, 40.0};
    nc.lengthMm = 30.0;
    nc.widthMm = 10.0;
    const NormalCutResult resA = SheetCutEtchNotchOps::applyNormalCut(partA, nc, 3);
    expect(resA.valid && BRepCheck_Analyzer(resA.foldedShape).IsValid(), "GB-SM-10 NormalCut across bend valid");
    expect(shapeVol(resA.foldedShape) < volBeforeCut - 400.0, "GB-SM-10 NormalCut removes material across bend");
    expectNear(resA.flatWallAngleDeg, 90.0, 0.05, "GB-SM-10 NormalCut flat wall 90 deg");

    // Method B: Unfold -> Cut -> Fold reference verification (matches NormalCut <= 0.010 mm!)
    SheetMetalPart partB = makeUBracket();
    UnfoldFoldSpec uf;
    uf.fixedFlangeId = 0;
    uf.bendIds = {partB.bendTree[0].id};
    uf.collectAllBends = false;
    const CutEtchOpResult unfoldRes = SheetCutEtchNotchOps::applyUnfold(partB, uf, 3);
    expect(unfoldRes.valid && BRepCheck_Analyzer(unfoldRes.foldedShape).IsValid(), "GB-SM-10 Unfold valid");
    const NormalCutResult resB = SheetCutEtchNotchOps::applyNormalCut(partB, nc, 4);
    expect(resB.valid, "GB-SM-10 Cut while unfolded valid");
    const CutEtchOpResult foldRes = SheetCutEtchNotchOps::applyFold(partB, uf, 5);
    expect(foldRes.valid && BRepCheck_Analyzer(foldRes.foldedShape).IsValid(), "GB-SM-10 Fold valid");

    expectNear(resA.flatCutLengthMm, resB.flatCutLengthMm, 0.010, "GB-SM-10 NormalCut vs Unfold->Cut->Fold length");
    expectNear(resA.flatCutWidthMm, resB.flatCutWidthMm, 0.010, "GB-SM-10 NormalCut vs Unfold->Cut->Fold width");

    // Bend Notch: Triangular 3x2 mm on all 2 bends -> 4 V-notches (flat-only, 0 3D volume change)
    const double volBeforeNotch = shapeVol(partA.foldedShape);
    BendNotchSpec bn;
    bn.collectAllBends = true;
    bn.shape = BendNotchShape::Triangular;
    bn.widthMm = 3.0;
    bn.depthMm = 2.0;
    const CutEtchOpResult notchRes = SheetCutEtchNotchOps::applyBendNotch(partA, bn, 6);
    expect(notchRes.valid && notchRes.addedNotchCount == 4, "GB-SM-10 BendNotch adds 4 V-notches on 2 bends");
    expectNear(shapeVol(partA.foldedShape), volBeforeNotch, 1e-6, "GB-SM-10 BendNotch flat-only (0 3D change)");

    // Native Laser Etch: "BRK-01" -> |dV| == 0.0, polylines generated
    const double volBeforeEtch = shapeVol(partA.foldedShape);
    LaserEtchSpec le;
    le.hostFlangeId = 0;
    le.source = LaserEtchSource::PartIdText;
    le.text = QStringLiteral("BRK-01");
    le.originLocal2D = {20.0, 35.0};
    le.textHeightMm = 6.0;
    const CutEtchOpResult etchRes = SheetCutEtchNotchOps::applyLaserEtch(partA, le, 7);
    expect(etchRes.valid && etchRes.addedEtchStrokeCount >= 6, "GB-SM-10 LaserEtch generates stick font strokes");
    expectNear(etchRes.volumeDeltaMm3, 0.0, 1e-12, "GB-SM-10 LaserEtch |dV| == 0");
    expectNear(shapeVol(partA.foldedShape), volBeforeEtch, 1e-9, "GB-SM-10 LaserEtch preserves exact 3D volume");

    // No Bends toggle & restore
    QString nbErr;
    expect(SheetCutEtchNotchOps::setNoBends(partA, true, &nbErr) && partA.noBendsActive, "NoBends ON");
    expect(SheetCutEtchNotchOps::setNoBends(partA, false, &nbErr) && !partA.noBendsActive, "NoBends OFF");

    std::cout << "[PASS] GB-SM-10 Normal Cut, Unfold/Fold/NoBends, Bend Notch (4 V) & Laser Etch (|dV|==0)\n";
}

} // namespace

int main() {
    testGbSm09ClosedWeldedBreakAndBulgeRelief();
    testGbSm10NormalCutUnfoldFoldBendNotchAndLaserEtch();
    std::cout << "[ALL PASS] SheetMetalCornerCutTest (SM-S3)\n";
    return 0;
}
