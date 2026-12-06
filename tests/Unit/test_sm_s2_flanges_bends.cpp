// tests/Unit/test_sm_s2_flanges_bends.cpp
// SM-S2 Headless TDD Suite: GB-SM-04 (Edge Flange 5 Pos / 3 Datums / Direct Edit),
// GB-SM-05 (Auto-Miter 0.50mm + Edit Profile + Auto-Relief), GB-SM-06 (Miter Flange 3 edges = 6 bends),
// GB-SM-07 (Hem 4 types: Closed/Open/TearDrop/Rolled), GB-SM-08 (Jog S-Bend + Sketched Bend 45 deg).
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/HemBuilder.h>
#include <TubeCAD/SheetMetalCore/JogAndSketchedBendBuilder.h>
#include <TubeCAD/SheetMetalCore/MiterFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

using namespace TubeCAD;
using namespace TubeCAD::SheetMetalCore;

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

void getBBox(const TopoDS_Shape& s, double& xMin, double& yMin, double& zMin,
             double& xMax, double& yMax, double& zMax) {
    Bnd_Box box;
    BRepBndLib::AddOptimal(s, box, Standard_True, Standard_False);
    box.Get(xMin, yMin, zMin, xMax, yMax, zMax);
}

SheetMetalPart makeRectBasePart(double lenX, double widthY, const ShopRuleSpec& rule) {
    SheetMetalPart part;
    part.id = 1;
    part.name = QStringLiteral("BasePlate");
    part.activeRule = rule;

    BaseFlangeSpec bf;
    bf.isOpenContour = false;
    bf.closedLoops2D = {{{0.0, 0.0}, {lenX, 0.0}, {lenX, widthY}, {0.0, widthY}}};
    bf.hostPlane = Geometry::Plane();

    SheetOpRecord op;
    op.id = 1;
    op.kind = SheetOpKind::BaseFlange;
    op.name = QStringLiteral("Base-Flange1");
    op.baseFlange = bf;
    part.operations.push_back(op);

    QString err;
    expect(part.rebuild(&err), "Base rectangular plate rebuild must succeed");
    expect(BRepCheck_Analyzer(part.foldedShape).IsValid(), "Base plate BRepCheck PASS");
    expect(!part.flangeTree.empty(), "Base plate must populate flangeTree");
    return part;
}

void testGbSm04EdgeFlangePositionsDatumsAndDirectEdit() {
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));

    // Edge index 1 is right edge (+X: (100,0) -> (100,80))
    auto runCase = [&](FlangePosition pos, FlangeLengthDatum datum,
                       double expectedXSpan, double expectedZSpan, double expectedLFlat, const char* tag) {
        SheetMetalPart part = makeRectBasePart(100.0, 80.0, rule);
        EdgeFlangeSpec ef;
        ef.parentFlangeId = 0;
        ef.edgeIndices = {1};
        ef.angleDeg = 90.0;
        ef.lengthMm = 40.0;
        ef.flangePosition = pos;
        ef.lengthDatum = datum;
        ef.direction = BendDirection::Up;

        const EdgeFlangeResult res = EdgeFlangeBuilder::apply(part, ef, nullptr, 2);
        expect(res.valid, tag);
        expect(BRepCheck_Analyzer(res.foldedShape).IsValid(), "GB-SM-04 BRepCheck PASS");
        expect(part.bendTree.size() == 1U, "GB-SM-04 generates 1 bend");

        double x0, y0, z0, x1, y1, z1;
        getBBox(res.foldedShape, x0, y0, z0, x1, y1, z1);
        expectNear(x1 - x0, expectedXSpan, 0.010, tag);
        expectNear(z1 - z0, expectedZSpan, 0.010, tag);
        expectNear(res.flatMetrics.developedLengthMm, expectedLFlat, 0.010, tag);
        return part;
    };

    // (a) Material Inside + OVS
    SheetMetalPart partMatIn = runCase(FlangePosition::MaterialInside, FlangeLengthDatum::OuterVirtualSharp,
                                       100.000, 40.000, 136.461, "GB-SM-04(a) MatInside OVS");
    // (b) Material Outside + OVS
    runCase(FlangePosition::MaterialOutside, FlangeLengthDatum::OuterVirtualSharp,
            102.000, 40.000, 138.461, "GB-SM-04(b) MatOutside OVS");
    // (c) Bend Outside + OVS
    runCase(FlangePosition::BendOutside, FlangeLengthDatum::OuterVirtualSharp,
            104.000, 40.000, 140.461, "GB-SM-04(c) BendOutside OVS");
    // (d) Inner Virtual Sharp = 40 -> outer height 42, L_flat = 138.461
    runCase(FlangePosition::MaterialInside, FlangeLengthDatum::InnerVirtualSharp,
            100.000, 42.000, 138.461, "GB-SM-04(d) MatInside IVS");

    // Verify remaining 2 positions & TangentBend datum also produce valid B-Rep
    runCase(FlangePosition::BendFromVirtualSharp, FlangeLengthDatum::OuterVirtualSharp,
            102.000, 40.000, 138.461, "GB-SM-04(e) BendFromVirtualSharp");
    runCase(FlangePosition::TangentToBend, FlangeLengthDatum::TangentBend,
            104.000, 40.000, 140.461, "GB-SM-04(f) TangentToBend + TangentDatum");

    // Instant3D direct edit (40->55 mm, 90->75 deg) & cancel/undo restore
    const SheetMetalPart undoSnap = partMatIn;
    const int childFlangeId = partMatIn.flangeTree.back().id;
    QString err;
    expect(EdgeFlangeBuilder::updateFlangeDirect(partMatIn, childFlangeId, 55.0, 75.0, &err),
           "GB-SM-04 Instant3D direct edit to 55mm / 75 deg");
    expect(BRepCheck_Analyzer(partMatIn.foldedShape).IsValid(), "GB-SM-04 edited BRepCheck PASS");
    expectNear(partMatIn.bendTree[0].bendAngleDeg, 75.0, 0.01, "GB-SM-04 edited angle 75 deg");
    expectNear(partMatIn.findFlangeById(childFlangeId)->ovsFlangeLengthMm, 55.0, 0.01, "GB-SM-04 edited length 55 mm");

    partMatIn = undoSnap;
    expectNear(partMatIn.findFlangeById(childFlangeId)->ovsFlangeLengthMm, 40.0, 1e-6, "GB-SM-04 undo restores 40 mm");

    // Degenerate rejection: invalid angle 180 deg
    SheetMetalPart badPart = makeRectBasePart(100.0, 80.0, rule);
    EdgeFlangeSpec badSpec;
    badSpec.edgeIndices = {1};
    badSpec.angleDeg = 180.0;
    badSpec.lengthMm = 40.0;
    const EdgeFlangeResult badRes = EdgeFlangeBuilder::apply(badPart, badSpec, nullptr, 2);
    expect(!badRes.valid && !badRes.errorCode.isEmpty(), "EdgeFlange must reject angle=180 deg");

    std::cout << "[PASS] GB-SM-04 Edge Flange 5 Positions, 3 Datums & Direct Edit\n";
}

void testGbSm05MultiEdgeAutoMiterEditProfileAndAutoRelief() {
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));
    SheetMetalPart part = makeRectBasePart(140.0, 90.0, rule);

    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0;
    ef.edgeIndices = {1, 2}; // Adjacent +X (90mm) and +Y (140mm) edges meeting at (140, 90)
    ef.angleDeg = 90.0;
    ef.lengthMm = 45.0;
    ef.flangePosition = FlangePosition::MaterialInside;
    ef.autoMiter = true;
    ef.miterGapMm = 0.50;
    ef.autoReliefEnabled = true;

    // Narrow edge #1 (index 1, length 90mm) by 15mm on both ends -> 60mm flange with Obround auto-relief
    EdgeFlangeEdgeProfileEdit edit1;
    edit1.edgeIndex = 1;
    edit1.startInsetMm = 15.0;
    edit1.endInsetMm = 15.0;
    ef.profileEdits.push_back(edit1);

    // First verify pure 2-adjacent-edge Auto-Miter (without narrowing) measures 0.500 +/- 0.010 mm gap!
    {
        SheetMetalPart miterPart = makeRectBasePart(140.0, 90.0, rule);
        EdgeFlangeSpec miterOnly = ef;
        miterOnly.profileEdits.clear();
        const EdgeFlangeResult mRes = EdgeFlangeBuilder::apply(miterPart, miterOnly, nullptr, 2);
        expect(mRes.valid, "GB-SM-05 Auto-Miter 2 adjacent edges valid");
        expect(BRepCheck_Analyzer(mRes.foldedShape).IsValid(), "GB-SM-05 Auto-Miter BRepCheck PASS");
        expect(miterPart.bendTree.size() == 2U, "GB-SM-05 Auto-Miter produces 2 bends");
        expectNear(mRes.measuredMinMiterGapMm, 0.500, 0.010, "GB-SM-05 measured 3D Auto-Miter gap = 0.500 mm");
    }

    // Now test Edit Flange Profile + Auto-Relief Obround depth >= T + R = 4.00 mm
    const EdgeFlangeResult res = EdgeFlangeBuilder::apply(part, ef, nullptr, 2);
    expect(res.valid, "GB-SM-05 Edit Profile + Auto-Relief valid");
    expect(BRepCheck_Analyzer(res.foldedShape).IsValid(), "GB-SM-05 Edit Profile BRepCheck PASS");
    expect(res.addedFlangeIds.size() == 2U, "GB-SM-05 added 2 flanges");
    const FlangeFaceNode* narrowed = part.findFlangeById(res.addedFlangeIds[0]);
    expect(narrowed != nullptr, "Narrowed flange exists");
    expect(narrowed->requiresRelief && narrowed->hasReliefCut, "GB-SM-05 Auto-Relief enabled on narrowed flange");
    expect(narrowed->reliefDepthMm >= rule.minReliefDepthMm() - 1e-6,
           "GB-SM-05 Obround Auto-Relief depth >= T+R (4.00 mm)");
    expectNear(narrowed->bendWidthMm, 60.0, 0.010, "GB-SM-05 narrowed flange width = 90 - 2*15 = 60 mm");

    std::cout << "[PASS] GB-SM-05 Multi-Edge Auto-Miter (0.500 mm) + Edit Profile + Auto-Relief\n";
}

void testGbSm06MiterFlangeThreeEdgesSixBends() {
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));
    SheetMetalPart part = makeRectBasePart(120.0, 80.0, rule);

    MiterFlangeSpec mf;
    mf.parentFlangeId = 0;
    mf.edgeIndices = {0, 1, 2}; // 3 consecutive edges: bottom (120), right (80), top (120)
    mf.profilePolyline2D = {{0.0, 0.0}, {0.0, 25.0}, {-15.0, 25.0}}; // 25mm up + 15mm inward return
    mf.flangePosition = FlangePosition::MaterialInside;
    mf.gapDistanceMm = 0.50;
    mf.startOffsetMm = 5.0;
    mf.endOffsetMm = 5.0;

    const MiterFlangeResult res = MiterFlangeBuilder::apply(part, mf, 2);
    expect(res.valid, "GB-SM-06 Miter Flange 3 edges valid");
    expect(BRepCheck_Analyzer(res.foldedShape).IsValid(), "GB-SM-06 BRepCheck PASS");
    expect(res.addedBendIds.size() == 6U && part.bendTree.size() == 6U,
           "GB-SM-06 must generate exactly 6 bends (3 base + 3 top return)");
    expectNear(res.measuredMinMiterGapMm, 0.500, 0.010, "GB-SM-06 miter gap = 0.500 mm");

    // Verify start/end offset = 5.0 mm on first and third base bends
    const FlangeFaceNode* firstFlange = part.findFlangeById(res.addedFlangeIds[0]);
    expect(firstFlange != nullptr, "First miter flange node exists");
    expectNear(firstFlange->attachStartOffsetMm, 5.0, 0.010, "GB-SM-06 start offset = 5.0 mm");
    expectNear(part.findFlangeById(res.addedFlangeIds[4])->attachEndOffsetMm, 5.0, 0.010,
               "GB-SM-06 end offset = 5.0 mm");

    std::cout << "[PASS] GB-SM-06 Miter Flange 3 Consecutive Edges (6 Bends, Gap 0.500 mm, Offset 5.0 mm)\n";
}

void testGbSm07HemAllFourTypes() {
    ShopRuleCatalog catalog = ShopRuleCatalog::createDefaultVnShopCatalog();
    const ShopRuleSpec steel = *catalog.findById(QStringLiteral("SS400-2.0-V16"));
    const ShopRuleSpec al5052 = *catalog.findById(QStringLiteral("AL5052-2.0-V16"));

    // (a) Closed Hem L=10.0 on SS400 + advisory warning on Al 5052
    {
        SheetMetalPart p = makeRectBasePart(100.0, 60.0, steel);
        HemSpec hs;
        hs.edgeIndices = {1};
        hs.type = HemType::Closed;
        hs.lengthMm = 10.0;
        const HemResult r = HemBuilder::apply(p, hs, 2);
        expect(r.valid && BRepCheck_Analyzer(r.foldedShape).IsValid(), "GB-SM-07(a) Closed Hem valid");
        expect(p.bendTree.size() == 1U, "Closed Hem 1 bend");
        expectNear(p.bendTree[0].bendAngleDeg, 180.0, 0.01, "Closed Hem angle 180 deg");

        SheetMetalPart pAl = makeRectBasePart(100.0, 60.0, al5052);
        const HemResult rAl = HemBuilder::apply(pAl, hs, 2);
        expect(rAl.valid && !rAl.warnings.isEmpty(), "GB-SM-07(a) Closed Hem on Al5052 emits advisory warning");
    }

    // (b) Open Hem L=10.0, Gap=1.50 (MatInside = 109.495 mm, BendOutside = 112.245 mm)
    {
        SheetMetalPart pIn = makeRectBasePart(100.0, 60.0, steel);
        HemSpec hs;
        hs.edgeIndices = {1};
        hs.type = HemType::Open;
        hs.position = HemPosition::MaterialInside;
        hs.lengthMm = 10.0;
        hs.gapMm = 1.50;
        const HemResult rIn = HemBuilder::apply(pIn, hs, 2);
        expect(rIn.valid && BRepCheck_Analyzer(rIn.foldedShape).IsValid(), "GB-SM-07(b) Open Hem MatIn valid");
        expectNear(rIn.flatMetrics.developedLengthMm, 109.495, 0.010, "GB-SM-07(b) Open Hem MatIn L_flat");

        SheetMetalPart pOut = makeRectBasePart(100.0, 60.0, steel);
        hs.position = HemPosition::BendOutside;
        const HemResult rOut = HemBuilder::apply(pOut, hs, 2);
        expect(rOut.valid && BRepCheck_Analyzer(rOut.foldedShape).IsValid(), "GB-SM-07(b) Open Hem BendOut valid");
        expectNear(rOut.flatMetrics.developedLengthMm, 112.245, 0.010, "GB-SM-07(b) Open Hem BendOut L_flat");
    }

    // (c) Tear Drop A=210 deg, R=1.50 mm
    {
        SheetMetalPart p = makeRectBasePart(100.0, 60.0, steel);
        HemSpec hs;
        hs.edgeIndices = {1};
        hs.type = HemType::TearDrop;
        hs.angleDeg = 210.0;
        hs.radiusMm = 1.50;
        const HemResult r = HemBuilder::apply(p, hs, 2);
        expect(r.valid && BRepCheck_Analyzer(r.foldedShape).IsValid(), "GB-SM-07(c) TearDrop Hem valid");
        expectNear(p.bendTree[0].bendAngleDeg, 210.0, 0.01, "TearDrop angle 210 deg");
    }

    // (d) Rolled A=225 deg, R=2.00 mm
    {
        SheetMetalPart p = makeRectBasePart(100.0, 60.0, steel);
        HemSpec hs;
        hs.edgeIndices = {1};
        hs.type = HemType::Rolled;
        hs.angleDeg = 225.0;
        hs.radiusMm = 2.00;
        const HemResult r = HemBuilder::apply(p, hs, 2);
        expect(r.valid && BRepCheck_Analyzer(r.foldedShape).IsValid(), "GB-SM-07(d) Rolled Hem valid");
        expectNear(p.bendTree[0].bendAngleDeg, 225.0, 0.01, "Rolled angle 225 deg");
    }

    std::cout << "[PASS] GB-SM-07 Hem All 4 Types (Closed / Open / TearDrop / Rolled)\n";
}

void testGbSm08JogAndSketchedBend() {
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));

    // (a1) Jog Outside Offset = 12.00 mm, Angle 90 deg, Fix Projected Length ON -> L_flat = 158.922 mm
    {
        SheetMetalPart p = makeRectBasePart(150.0, 60.0, rule);
        JogSpec js;
        js.hostFlangeId = 0;
        js.lineStartLocal2D = {70.0, 0.0};
        js.lineEndLocal2D = {70.0, 60.0};
        js.fixedSidePointLocal2D = {20.0, 30.0};
        js.offsetDistanceMm = 12.0;
        js.dimensionMode = JogOffsetDimension::OutsideOffset;
        js.fixProjectedLength = true;
        js.jogAngleDeg = 90.0;

        const JogOrSketchedBendResult r = JogAndSketchedBendBuilder::applyJog(p, js, 2);
        expect(r.valid && BRepCheck_Analyzer(r.foldedShape).IsValid(), "GB-SM-08(a1) Jog OutsideOffset valid");
        expect(p.bendTree.size() == 2U, "Jog produces 2 opposite bends");
        expect(p.bendTree[0].direction != p.bendTree[1].direction, "Jog bends have opposite directions");
        expectNear(r.projectedSpanMm, 150.000, 0.010, "GB-SM-08(a1) Fix Projected X = 150.000 mm");
        expectNear(r.flatMetrics.developedLengthMm, 158.922, 0.010, "GB-SM-08(a1) Jog OutsideOffset L_flat = 158.922");
        expect(r.fixedFaceMaxDriftMm <= 1e-6, "GB-SM-08(a1) Fixed Face stationary <= 1e-6 mm");

        double x0, y0, z0, x1, y1, z1;
        getBBox(r.foldedShape, x0, y0, z0, x1, y1, z1);
        expectNear(x1 - x0, 150.000, 0.010, "GB-SM-08(a1) BBox X = 150.000 mm");
        expectNear(z1 - z0, 14.000, 0.010, "GB-SM-08(a1) BBox Z Overall = 14.000 mm");
    }

    // (a2) Jog Overall Dimension = 12.00 mm -> L_flat = 156.922 mm
    {
        SheetMetalPart p = makeRectBasePart(150.0, 60.0, rule);
        JogSpec js;
        js.hostFlangeId = 0;
        js.lineStartLocal2D = {70.0, 0.0};
        js.lineEndLocal2D = {70.0, 60.0};
        js.fixedSidePointLocal2D = {20.0, 30.0};
        js.offsetDistanceMm = 12.0;
        js.dimensionMode = JogOffsetDimension::OverallDimension;
        js.fixProjectedLength = true;
        js.jogAngleDeg = 90.0;

        const JogOrSketchedBendResult r = JogAndSketchedBendBuilder::applyJog(p, js, 2);
        expect(r.valid && BRepCheck_Analyzer(r.foldedShape).IsValid(), "GB-SM-08(a2) Jog Overall valid");
        expectNear(r.flatMetrics.developedLengthMm, 156.922, 0.010, "GB-SM-08(a2) Jog Overall L_flat = 156.922");
    }

    // (a3) Degenerate Jog: H_overall = 5.0 < min 8.0 -> rejected cleanly
    {
        SheetMetalPart p = makeRectBasePart(150.0, 60.0, rule);
        JogSpec js;
        js.lineStartLocal2D = {70.0, 0.0};
        js.lineEndLocal2D = {70.0, 60.0};
        js.fixedSidePointLocal2D = {20.0, 30.0};
        js.offsetDistanceMm = 5.0;
        js.dimensionMode = JogOffsetDimension::OverallDimension;
        const JogOrSketchedBendResult r = JogAndSketchedBendBuilder::applyJog(p, js, 2);
        expect(!r.valid && r.errorCode == QStringLiteral("ERR_JOG_OFFSET_TOO_SMALL"),
               "Jog rejects self-intersecting offset < 2*(R+T)");
    }

    // (b) Sketched Bend 45 deg at BendCenterline preserves L_flat = 150.000 mm
    {
        SheetMetalPart p = makeRectBasePart(150.0, 60.0, rule);
        SketchedBendSpec sb;
        sb.hostFlangeId = 0;
        sb.fixedSidePointLocal2D = {20.0, 30.0};
        SketchedBendLine ln;
        ln.startLocal2D = {75.0, 0.0};
        ln.endLocal2D = {75.0, 60.0};
        ln.bendAngleDeg = 45.0;
        ln.position = SketchedBendPosition::BendCenterline;
        sb.bendLines.push_back(ln);

        const JogOrSketchedBendResult r = JogAndSketchedBendBuilder::applySketchedBend(p, sb, 2);
        expect(r.valid && BRepCheck_Analyzer(r.foldedShape).IsValid(), "GB-SM-08(b) Sketched Bend 45 deg valid");
        expect(p.bendTree.size() == 1U, "Sketched Bend adds 1 bend");
        expectNear(p.bendTree[0].bendAngleDeg, 45.0, 0.01, "Sketched Bend angle = 45 deg");
        expectNear(r.flatMetrics.developedLengthMm, 150.000, 0.010, "GB-SM-08(b) Sketched Bend preserves L_flat = 150");
        expect(r.fixedFaceMaxDriftMm <= 1e-6, "GB-SM-08(b) Fixed Face stationary <= 1e-6 mm");
    }

    std::cout << "[PASS] GB-SM-08 Jog (Fix Projected S-Bend) & Sketched Bend 45 deg\n";
}

} // namespace

int main() {
    testGbSm04EdgeFlangePositionsDatumsAndDirectEdit();
    testGbSm05MultiEdgeAutoMiterEditProfileAndAutoRelief();
    testGbSm06MiterFlangeThreeEdgesSixBends();
    testGbSm07HemAllFourTypes();
    testGbSm08JogAndSketchedBend();
    std::cout << "[ALL PASS] SheetMetalFlangeTest (SM-S2)\n";
    return 0;
}
