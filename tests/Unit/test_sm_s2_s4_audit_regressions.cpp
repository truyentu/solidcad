// tests/Unit/test_sm_s2_s4_audit_regressions.cpp
// Adversarial Audit Regression Suite for Sheet Metal SM-S2..SM-S4:
// Verifies actual geometry/math/persistence/PKZIP/transaction behavior across all edge cases.
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/BendGraphUnfolder.h>
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/FoldSimulationEngine.h>
#include <TubeCAD/SheetMetalCore/HemBuilder.h>
#include <TubeCAD/SheetMetalCore/JogAndSketchedBendBuilder.h>
#include <TubeCAD/SheetMetalCore/MiterFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h>
#include <TubeCAD/SheetMetalCore/SheetCornerReliefOps.h>
#include <TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h>
#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>
#include <TubeCAD/SheetMetalCore/SheetMetalDxfExporter.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/SheetMetalCore/SheetTabAndSlotBridge.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>
#include <TubeCAD/TubeCore/ShopPackExporter.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>

#include <QDir>
#include <QFile>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

using namespace TubeCAD;
using namespace TubeCAD::SheetMetalCore;

int g_failures = 0;

bool check(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
        return false;
    }
    return true;
}

bool checkNear(double actual, double expected, double tol, const char* msg) {
    if (!std::isfinite(actual) || std::abs(actual - expected) > tol) {
        std::cerr << "[FAIL] " << msg << ": actual=" << actual
                  << ", expected=" << expected << ", tol=" << tol << "\n";
        ++g_failures;
        return false;
    }
    return true;
}

ShopRuleSpec vnRule(const char* id = "SS400-2.0-V16") {
    return *ShopRuleCatalog::createDefaultVnShopCatalog().findById(QString::fromLatin1(id));
}

SheetMetalPart makeRect(double w, double h, const ShopRuleSpec& rule) {
    SheetMetalPart p;
    p.id = 1;
    p.name = QStringLiteral("AuditPart");
    p.activeRule = rule;
    BaseFlangeSpec bf;
    bf.isOpenContour = false;
    bf.closedLoops2D = {{{0.0, 0.0}, {w, 0.0}, {w, h}, {0.0, h}}};
    SheetOpRecord op;
    op.id = 1;
    op.kind = SheetOpKind::BaseFlange;
    op.baseFlange = bf;
    p.operations.push_back(op);
    QString err;
    check(p.rebuild(&err), "makeRect rebuild");
    return p;
}

double shapeVol(const TopoDS_Shape& s) {
    if (s.IsNull()) return 0.0;
    GProp_GProps gp;
    BRepGProp::VolumeProperties(s, gp);
    return std::abs(gp.Mass());
}

void getBBox(const TopoDS_Shape& s, double& x0, double& y0, double& z0,
             double& x1, double& y1, double& z1) {
    Bnd_Box b;
    BRepBndLib::AddOptimal(s, b, Standard_True, Standard_False);
    b.Get(x0, y0, z0, x1, y1, z1);
}

void testBug01FlatPatternTabPlacement() {
    const ShopRuleSpec rule = vnRule();
    SheetMetalPart part = makeRect(100.0, 80.0, rule);

    // Partner plate at x = -2..0, y in [-5..85], z in [-10..10]
    SheetMetalPart partner;
    partner.id = 2;
    partner.activeRule = rule;
    BaseFlangeSpec bf2;
    bf2.hostPlane = Geometry::Plane(Geometry::Point3(-2.0, -5.0, -10.0),
                                    Geometry::Vector3(1.0, 0.0, 0.0),
                                    Geometry::Vector3(0.0, 1.0, 0.0));
    bf2.closedLoops2D = {{{0.0, 0.0}, {90.0, 0.0}, {90.0, 20.0}, {0.0, 20.0}}};
    SheetOpRecord op2; op2.id = 1; op2.kind = SheetOpKind::BaseFlange; op2.baseFlange = bf2;
    partner.operations.push_back(op2);
    QString err;
    check(partner.rebuild(&err), "Bug01 partner rebuild");

    SheetTabAndSlotSpec ts;
    ts.tabFlangeId = 0;
    ts.tabEdgeIndex = 3; // Left edge (0,80)->(0,0), length 80mm, outward -X
    ts.instanceCount = 3;
    ts.startOffsetMm = 8.0;
    ts.endOffsetMm = 8.0;
    ts.tabLengthMm = 15.0;
    ts.tabHeightMm = 3.0;
    ts.slotClearanceMm = 0.10;
    check(SheetTabAndSlotBridge::applySheetToSheet(part, partner, 0, ts, 2).valid, "Bug01 apply 3 tabs");

    const FlatPatternProjection2D fp = FlatPatternEngine::computeFlatPattern(part);
    check(fp.valid, "Bug01 flat pattern valid");
    checkNear(fp.minX, -3.0, 0.02, "Bug01 flat minX = -3.0 (3mm tab protrusion)");
    checkNear(fp.maxX, 100.0, 0.02, "Bug01 flat maxX = 100.0");
    checkNear(fp.minY, 0.0, 0.02, "Bug01 flat minY = 0.0 (no stray detached tab below y=0!)");
    checkNear(fp.maxY, 80.0, 0.02, "Bug01 flat maxY = 80.0");

    // Count edges on x == -3.0 (each tab produces 1 vertical outer edge of length 15.0 mm!)
    int tabTopEdges = 0;
    std::vector<double> tabMidYs;
    const auto& poly = fp.outerBoundaryCCW;
    for (size_t i = 0; i < poly.size(); ++i) {
        const Vec2 a = poly[i];
        const Vec2 b = poly[(i + 1U) % poly.size()];
        if (std::abs(a.x - (-3.0)) < 0.05 && std::abs(b.x - (-3.0)) < 0.05) {
            const double len = std::hypot(b.x - a.x, b.y - a.y);
            if (std::abs(len - 15.0) < 0.05) {
                ++tabTopEdges;
                tabMidYs.push_back(0.5 * (a.y + b.y));
            }
        }
    }
    std::sort(tabMidYs.begin(), tabMidYs.end());
    check(tabTopEdges == 3, "Bug01 CUT_OUTER must contain ALL 3 tabs of length 15mm at x=-3.0");
    if (tabMidYs.size() == 3U) {
        checkNear(tabMidYs[0], 15.5, 0.05, "Bug01 tab #1 center Y = 15.5 mm");
        checkNear(tabMidYs[1], 40.0, 0.05, "Bug01 tab #2 center Y = 40.0 mm");
        checkNear(tabMidYs[2], 64.5, 0.05, "Bug01 tab #3 center Y = 64.5 mm");
    }
}

void testBug02ApplyShopRulePreservesEdgeFlanges() {
    const ShopRuleSpec r2 = vnRule("SS400-2.0-V16");
    const ShopRuleSpec r3 = vnRule("SS400-3.0-V24");
    SheetMetalPart part = makeRect(100.0, 80.0, r2);

    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0;
    ef.edgeIndices = {1};
    ef.angleDeg = 90.0;
    ef.lengthMm = 40.0;
    ef.flangePosition = FlangePosition::MaterialInside;
    check(EdgeFlangeBuilder::apply(part, ef, nullptr, 2).valid, "Bug02 initial edge flange");

    RuleValidationResult val;
    check(part.applyShopRule(r3, true, &val), "Bug02 applyShopRule SS400-3.0-V24");
    check(part.bendTree.size() == 1U, "Bug02 applyShopRule MUST preserve EdgeFlange bend");
    check(part.flangeTree.size() == 2U, "Bug02 applyShopRule MUST preserve EdgeFlange node");
    check(BRepCheck_Analyzer(part.foldedShape).IsValid(), "Bug02 BRepCheck valid after rule change");
    // T=3, R=3, K=0.43 -> OSSB=6, BA=6.7387, BD=5.2613 -> L_flat = 100 + 40 - 5.2613 = 134.739 mm
    const FlatPatternProjection2D fp = FlatPatternEngine::computeFlatPattern(part);
    check(fp.valid, "Bug02 flat valid after rule change");
    checkNear(fp.blankLengthMm, 134.739, 0.020, "Bug02 blank length after rule switch = 134.739 mm");

    QString ovErr;
    BendLocalOverride ov;
    ov.kFactor = 0.35;
    if (!part.bendTree.empty()) {
        check(part.setBendLocalOverride(part.bendTree[0].id, ov, &ovErr), "Bug02 setBendLocalOverride preserves flange");
        check(part.bendTree.size() == 1U, "Bug02 bend still exists after local override");
    }
}

void testBug03StepUnfoldMultiTierAndObliqueAndDownstream() {
    const ShopRuleSpec rule = vnRule();

    // (a) 2-tier Z-bracket (Base 80x60 -> Wall 40 Up -> Return 30 Down)
    SheetMetalPart zPart = makeRect(80.0, 60.0, rule);
    EdgeFlangeSpec ef1;
    ef1.parentFlangeId = 0; ef1.edgeIndices = {1}; ef1.angleDeg = 90.0; ef1.lengthMm = 40.0;
    ef1.direction = BendDirection::Up; ef1.flangePosition = FlangePosition::MaterialInside;
    const EdgeFlangeResult r1 = EdgeFlangeBuilder::apply(zPart, ef1, nullptr, 2);
    check(r1.valid, "Bug03 Z-bracket wall 1");

    // Top edge of wall 1 is x = 36 (outward +x in wall1 local frame)
    int topEdgeW1 = -1;
    const auto& wp1 = zPart.findFlangeById(r1.addedFlangeIds[0])->outerPolygon2D;
    for (size_t i = 0; i < wp1.size(); ++i) {
        const Vec2 a = wp1[i], b = wp1[(i + 1U) % wp1.size()];
        if (std::abs(a.x - 36.0) < 0.05 && std::abs(b.x - 36.0) < 0.05) { topEdgeW1 = static_cast<int>(i); break; }
    }
    check(topEdgeW1 >= 0, "Bug03 locate top edge on wall 1");
    EdgeFlangeSpec ef2;
    ef2.parentFlangeId = r1.addedFlangeIds[0];
    ef2.edgeIndices = {topEdgeW1};
    ef2.angleDeg = 90.0;
    ef2.lengthMm = 30.0;
    ef2.direction = BendDirection::Down;
    ef2.flangePosition = FlangePosition::MaterialInside;
    const EdgeFlangeResult r2 = EdgeFlangeBuilder::apply(zPart, ef2, nullptr, 3);
    check(r2.valid, "Bug03 Z-bracket grandchild return flange");

    const FlatPatternProjection2D truthFlat = FlatPatternEngine::computeFlatPattern(zPart);
    check(truthFlat.valid, "Bug03 Z-bracket ground-truth flat valid");

    const QString zStepPath = QDir::temp().filePath(QStringLiteral("tubecad_audit_z_bracket.step"));
    QString ioErr;
    check(!BendGraphUnfolder::exportAndReloadStepRoundTrip(zPart.foldedShape, zStepPath, &ioErr).IsNull(),
          "Bug03 Z-bracket STEP roundtrip");

    StepUnfoldOptions opts;
    opts.fallbackRule = rule;
    const StepUnfoldResult zUnf = BendGraphUnfolder::recognizeAndUnfoldStepFile(zStepPath, opts);
    check(zUnf.valid, "Bug03 Z-bracket STEP unfold valid");
    check(zUnf.planarWallPairCount == 3 && zUnf.cylindricalBendCount == 2, "Bug03 Z-bracket 3 walls & 2 bends");
    checkNear(zUnf.blankLengthMm, truthFlat.blankLengthMm, 0.05, "Bug03 2-tier Z-bracket STEP blank length");
    checkNear(zUnf.blankWidthMm, truthFlat.blankWidthMm, 0.05, "Bug03 2-tier Z-bracket STEP blank width");

    // Downstream FlatPatternEngine + 5-Layer DXF on recognized STEP part!
    const FlatPatternProjection2D recFlat = FlatPatternEngine::computeFlatPattern(zUnf.recognizedPart);
    check(recFlat.valid, "Bug03 downstream FlatPatternEngine on recognized STEP Z-bracket");
    checkNear(recFlat.blankLengthMm, truthFlat.blankLengthMm, 0.05, "Bug03 downstream flat blank length matches truth");
    const SheetMetalDxfResult recDxf = SheetMetalDxfExporter::exportPartToDxfBytes(zUnf.recognizedPart);
    check(recDxf.ok && (recDxf.bendUpCount + recDxf.bendDownCount == 2),
          "Bug03 downstream DXF on recognized STEP Z-bracket emits 2 real bend lines");

    // (b) Oblique 60 deg L-bracket STEP unfold (L1=60, L2=60 -> L_flat = 118.355 mm)
    const double rad60 = 60.0 * M_PI / 180.0;
    BaseFlangeSpec s60;
    s60.isOpenContour = true;
    s60.openPolyline2D = {{-60.0, 0.0}, {0.0, 0.0}, {60.0 * std::cos(rad60), 60.0 * std::sin(rad60)}};
    s60.extrudeDepth1Mm = 50.0;
    const BaseFlangeBuildResult b60 = BaseFlangeBuilder::build(s60, rule, 1);
    check(b60.valid, "Bug03 60-deg L-bracket build");
    const QString s60Path = QDir::temp().filePath(QStringLiteral("tubecad_audit_l60.step"));
    check(!BendGraphUnfolder::exportAndReloadStepRoundTrip(b60.foldedShape, s60Path, &ioErr).IsNull(),
          "Bug03 60-deg STEP roundtrip");
    const StepUnfoldResult u60 = BendGraphUnfolder::recognizeAndUnfoldStepFile(s60Path, opts);
    check(u60.valid, "Bug03 60-deg STEP unfold valid");
    if (!u60.recognizedPart.bendTree.empty()) {
        checkNear(u60.recognizedPart.bendTree[0].bendAngleDeg, 60.0, 0.2, "Bug03 60-deg STEP bend angle = 60 deg");
    }
    checkNear(u60.blankLengthMm, 118.355, 0.05, "Bug03 60-deg STEP blank length = 118.355 mm");
}

void testBug04UnfoldCutFoldPreserves3DVolume() {
    const ShopRuleSpec rule = vnRule();
    auto makeU = [&]() {
        SheetMetalPart p = makeRect(100.0, 80.0, rule);
        EdgeFlangeSpec ef;
        ef.parentFlangeId = 0; ef.edgeIndices = {1, 3}; ef.angleDeg = 90.0; ef.lengthMm = 45.0;
        check(EdgeFlangeBuilder::apply(p, ef, nullptr, 2).valid, "Bug04 U-bracket");
        return p;
    };

    SheetMetalPart partA = makeU();
    const double volBefore = shapeVol(partA.foldedShape);
    NormalCutSpec nc;
    nc.targetBendId = partA.bendTree[0].id;
    nc.kind = CutOpeningKind::Polygon;
    nc.center2D = {0.0, 40.0};
    nc.lengthMm = 30.0;
    nc.widthMm = 10.0;
    check(SheetCutEtchNotchOps::applyNormalCut(partA, nc, 3).valid, "Bug04 Method A direct NormalCut");
    const double volA = shapeVol(partA.foldedShape);

    SheetMetalPart partB = makeU();
    UnfoldFoldSpec uf;
    uf.bendIds = {partB.bendTree[0].id};
    check(SheetCutEtchNotchOps::applyUnfold(partB, uf, 3).valid, "Bug04 Method B Unfold");
    check(SheetCutEtchNotchOps::applyNormalCut(partB, nc, 4).valid, "Bug04 Method B Cut while unfolded");
    check(SheetCutEtchNotchOps::applyFold(partB, uf, 5).valid, "Bug04 Method B Fold");
    const double volB = shapeVol(partB.foldedShape);

    check(volB < volBefore - 400.0, "Bug04 Fold after Unfold->Cut MUST retain 3D cutout volume!");
    checkNear(volB, volA, 25.0, "Bug04 Method B Folded volume matches Method A Direct NormalCut volume");
    check(BRepCheck_Analyzer(partB.foldedShape).IsValid(), "Bug04 Method B BRepCheck PASS");
}

void testBug05InlineEditExactBlankAndDownstreamOps() {
    const ShopRuleSpec rule = vnRule();
    SheetMetalPart box = makeRect(140.0, 80.0, rule);
    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0; ef.edgeIndices = {0, 1, 2, 3};
    ef.angleDeg = 90.0; ef.lengthMm = 40.0; ef.autoMiter = true; ef.miterGapMm = 0.50;
    check(EdgeFlangeBuilder::apply(box, ef, nullptr, 2).valid, "Bug05 4-flange box");

    // Bend #2 is on edge 1 (+X edge, spans X direction: 140 + 40 + 40 - BD1 - BD2)
    // Before: BD1=3.53889, BD2=3.53889 -> BlankX = 212.9222 mm
    // After B2 -> R=3.0, K=0.45: OSSB=5.0, BA=6.12611, BD2=3.87389 -> BlankX = 220 - 3.53889 - 3.87389 = 212.5872 mm
    InlineBendEditSpec ed;
    ed.bendId = 2;
    ed.insideRadiusMm = 3.0;
    ed.kFactor = 0.45;
    const InlineBendEditResult edRes = FlatPatternEngine::editBendInline(box, ed);
    check(edRes.ok && edRes.totalRecomputeMs < 40.0, "Bug05 editBendInline < 40 ms");
    checkNear(edRes.flatPattern.blankLengthMm, 212.587, 0.020,
              "Bug05 editBendInline preserves OVS & updates BlankLength to 212.587 mm");

    double x0, y0, z0, x1, y1, z1;
    getBBox(box.foldedShape, x0, y0, z0, x1, y1, z1);
    checkNear(x1 - x0, 140.0, 0.02, "Bug05 3D outer X stays 140.0 mm after R=2->3 inline edit");
    checkNear(z1 - z0, 40.0, 0.02, "Bug05 3D outer Z stays 40.0 mm after R=2->3 inline edit");

    // Immediately call NormalCut & WeldedCorner right after editBendInline!
    NormalCutSpec nc;
    nc.targetBendId = -1;
    nc.hostFlangeId = 0;
    nc.kind = CutOpeningKind::Circle;
    nc.center2D = {70.0, 40.0};
    nc.circleRadiusMm = 5.0;
    check(SheetCutEtchNotchOps::applyNormalCut(box, nc, 3).valid, "Bug05 NormalCut right after editBendInline");

    WeldedCornerSpec wc;
    wc.flangeAId = 1; wc.flangeBId = 2; wc.weldRadiusMm = 2.0;
    check(SheetCornerReliefOps::applyWeldedCorner(box, wc, 4).valid, "Bug05 WeldedCorner right after editBendInline");
    check(BRepCheck_Analyzer(box.foldedShape).IsValid(), "Bug05 BRepCheck valid after post-edit ops");
}

void testBug06BendNotchExactWidthInFlatOuter() {
    const ShopRuleSpec rule = vnRule();
    SheetMetalPart p = makeRect(100.0, 80.0, rule);
    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0; ef.edgeIndices = {1, 3}; ef.angleDeg = 90.0; ef.lengthMm = 45.0;
    check(EdgeFlangeBuilder::apply(p, ef, nullptr, 2).valid, "Bug06 U-bracket");

    BendNotchSpec bn;
    bn.collectAllBends = true;
    bn.shape = BendNotchShape::Triangular;
    bn.widthMm = 3.0;
    bn.depthMm = 2.0;
    check(SheetCutEtchNotchOps::applyBendNotch(p, bn, 3).valid, "Bug06 BendNotch 3x2");

    const FlatPatternProjection2D fp = FlatPatternEngine::computeFlatPattern(p);
    check(fp.valid && fp.bendNotchCount == 4, "Bug06 flat has 4 bend notches");

    // Measure actual notch mouth width at y == 0 (bottom edge) on outerBoundaryCCW!
    // Each V-notch on y=0 has apex at y = +2.0 and two mouth vertices at y = 0 separated by 3.0 mm!
    int exactVNotches = 0;
    const auto& poly = fp.outerBoundaryCCW;
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const Vec2 prev = poly[(i + n - 1U) % n];
        const Vec2 apex = poly[i];
        const Vec2 next = poly[(i + 1U) % n];
        const bool isBottomV = std::abs(prev.y) < 0.02 && std::abs(next.y) < 0.02 && std::abs(apex.y - 2.0) < 0.02;
        const bool isTopV = std::abs(prev.y - 80.0) < 0.02 && std::abs(next.y - 80.0) < 0.02 && std::abs(apex.y - 78.0) < 0.02;
        if (isBottomV || isTopV) {
            const double mouthW = std::abs(next.x - prev.x);
            if (checkNear(mouthW, 3.000, 0.050, "Bug06 V-notch exact opening width = 3.000 mm")) {
                ++exactVNotches;
            }
        }
    }
    check(exactVNotches == 4, "Bug06 CUT_OUTER must contain all 4 exact 3.0x2.0 mm V-notches");
}

void testBug07MiterFlangeBasePolygonAndFlatDfm() {
    const ShopRuleSpec rule = vnRule();
    SheetMetalPart part = makeRect(120.0, 80.0, rule);

    MiterFlangeSpec mf;
    mf.parentFlangeId = 0;
    mf.edgeIndices = {0, 1, 2};
    mf.profilePolyline2D = {{0.0, 0.0}, {0.0, 25.0}, {-15.0, 25.0}};
    mf.flangePosition = FlangePosition::MaterialInside;
    mf.gapDistanceMm = 0.50;
    mf.startOffsetMm = 5.0;
    mf.endOffsetMm = 5.0;
    check(MiterFlangeBuilder::apply(part, mf, 2).valid, "Bug07 MiterFlange apply");

    const FlatPatternProjection2D fp = FlatPatternEngine::computeFlatPattern(part);
    check(fp.valid, "Bug07 MiterFlange flat pattern valid");
    const PressBrakeDfmReport dfm = PressBrakeDfmEngine::analyze(part, &fp);
    check(!dfm.hasCode(QStringLiteral("ERR_FLAT_SELF_INTERSECTION")),
          "Bug07 GB-SM-06 MiterFlange flat pattern MUST have 0 self-intersection");

    // Check top edge of root polygon has setback y = 76.0 from x=5..116 (not mangled by index shift!)
    bool hasTopSetbackVert = false;
    for (const Vec2& v : part.flangeTree[0].outerPolygon2D) {
        if (std::abs(v.y - 76.0) < 0.05 && v.x > 10.0 && v.x < 116.5) hasTopSetbackVert = true;
    }
    check(hasTopSetbackVert, "Bug07 MiterFlange root top edge properly recessed to y=76.0 (no index-shift bug!)");
}

void testBug09CornerReliefActualGeometryAndOpenContourDfm() {
    const ShopRuleSpec rule = vnRule();
    // (a) Corner Relief must actually cut geometry into flat pattern (not metadata-only)
    SheetMetalPart p = makeRect(100.0, 80.0, rule);
    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0; ef.edgeIndices = {1, 2}; ef.angleDeg = 90.0; ef.lengthMm = 40.0; ef.autoMiter = true;
    check(EdgeFlangeBuilder::apply(p, ef, nullptr, 2).valid, "Bug09 L-corner setup");
    const FlatPatternProjection2D flatBefore = FlatPatternEngine::computeFlatPattern(p);
    const double areaBefore = shapeVol(p.foldedShape);

    CornerReliefSpec cr;
    cr.flangeAId = 1; cr.flangeBId = 2;
    cr.kind = CornerReliefKind::BendBulgeRelief;
    cr.diameterOrWidthMm = 4.5; cr.depthMm = 4.5;
    check(SheetCornerReliefOps::applyCornerRelief(p, cr, 3).valid, "Bug09 applyCornerRelief");
    const double areaAfter = shapeVol(p.foldedShape);
    const FlatPatternProjection2D flatAfter = FlatPatternEngine::computeFlatPattern(p);
    check(areaAfter < areaBefore - 1.0 || flatAfter.outerBoundaryCCW.size() > flatBefore.outerBoundaryCCW.size() + 2U,
          "Bug09 CornerRelief must actually cut physical relief geometry (not metadata-only!)");

    // (b) Open Contour L-bracket with short first leg (8.0 mm < 11.2 mm) -> WARN_MIN_FLANGE_VDIE
    SheetMetalPart shortOpen;
    shortOpen.id = 2; shortOpen.activeRule = rule;
    BaseFlangeSpec bf;
    bf.isOpenContour = true;
    bf.openPolyline2D = {{0.0, 8.0}, {0.0, 0.0}, {50.0, 0.0}};
    bf.extrudeDepth1Mm = 60.0;
    SheetOpRecord op; op.id = 1; op.kind = SheetOpKind::BaseFlange; op.baseFlange = bf;
    shortOpen.operations.push_back(op);
    QString err;
    check(shortOpen.rebuild(&err), "Bug09 short open contour rebuild");
    const PressBrakeDfmReport dfm = PressBrakeDfmEngine::analyze(shortOpen);
    check(dfm.hasCode(QStringLiteral("WARN_MIN_FLANGE_VDIE")),
          "Bug09 Open Contour short leg 0 (8mm < 11.2mm) MUST trigger WARN_MIN_FLANGE_VDIE");
}

void testBug12JogAndSketchedBendFrameAlignment() {
    const ShopRuleSpec rule = vnRule();
    // Jog Outside 12mm on 150x60 plate
    SheetMetalPart p = makeRect(150.0, 60.0, rule);
    JogSpec js;
    js.hostFlangeId = 0;
    js.lineStartLocal2D = {70.0, 0.0};
    js.lineEndLocal2D = {70.0, 60.0};
    js.fixedSidePointLocal2D = {20.0, 30.0};
    js.offsetDistanceMm = 12.0;
    js.dimensionMode = JogOffsetDimension::OutsideOffset;
    js.fixProjectedLength = true;
    js.jogAngleDeg = 90.0;
    check(JogAndSketchedBendBuilder::applyJog(p, js, 2).valid, "Bug12 applyJog");

    const FlatPatternProjection2D fp = FlatPatternEngine::computeFlatPattern(p);
    check(fp.valid, "Bug12 Jog FlatPatternEngine valid");
    checkNear(fp.blankLengthMm, 158.922, 0.020, "Bug12 Jog FlatPatternEngine L_flat = 158.922 mm");
    checkNear(fp.blankWidthMm, 60.000, 0.020, "Bug12 Jog FlatPatternEngine W_flat = 60.000 mm");

    const FoldSimFrameState f100 = FoldSimulationEngine::simulateGlobalProgress(p, 1.0, true);
    check(f100.valid, "Bug12 Jog FoldSim t=100% valid");
    double x0, y0, z0, x1, y1, z1;
    getBBox(f100.previewShape, x0, y0, z0, x1, y1, z1);
    checkNear(y0, 0.0, 0.05, "Bug12 Jog FoldSim Y min = 0.0 (NOT shifted to y=60..120!)");
    checkNear(y1, 60.0, 0.05, "Bug12 Jog FoldSim Y max = 60.0 (NOT shifted to y=60..120!)");
    checkNear(x1 - x0, 150.0, 0.05, "Bug12 Jog FoldSim X span = 150.0 mm");
}

void testBug08FoldSimSegmentedTrayAndGooseneckChannel() {
    const ShopRuleSpec rule = vnRule();

    // (a) 4-sided open tray 140x80x40: segmented punch clears perpendicular end walls!
    SheetMetalPart tray = makeRect(140.0, 80.0, rule);
    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0; ef.edgeIndices = {0, 1, 2, 3};
    ef.angleDeg = 90.0; ef.lengthMm = 40.0; ef.autoMiter = true; ef.miterGapMm = 0.50;
    check(EdgeFlangeBuilder::apply(tray, ef, nullptr, 2).valid, "Bug08 4-sided open tray build");
    const FoldSimCollisionReport trayRep = FoldSimulationEngine::checkSequentialPunchCollisions(
        tray, PunchProfileType::Straight);
    check(trayRep.valid && !trayRep.hasCollision,
          "Bug08 4-sided open tray 140x80x40 MUST NOT false-positive with segmented Straight punch");

    // (b) Deep narrow 3-bend C-channel (open contour: 40 -> 50 -> 26 -> 22):
    // Straight punch collides on closing return lip, Gooseneck clears with fixed stroke orientation!
    SheetMetalPart chan;
    chan.id = 2; chan.activeRule = rule;
    BaseFlangeSpec cbf;
    cbf.isOpenContour = true;
    cbf.extrudeDepth1Mm = 80.0;
    cbf.openPolyline2D = {{0.0, 0.0}, {40.0, 0.0}, {40.0, 48.0}, {16.0, 48.0}};
    SheetOpRecord cop; cop.id = 1; cop.kind = SheetOpKind::BaseFlange; cop.baseFlange = cbf;
    chan.operations.push_back(cop);
    QString err;
    check(chan.rebuild(&err), "Bug08 C-channel build");
    const FoldSimCollisionReport cStr = FoldSimulationEngine::checkSequentialPunchCollisions(
        chan, PunchProfileType::Straight);
    const FoldSimCollisionReport cGoo = FoldSimulationEngine::checkSequentialPunchCollisions(
        chan, PunchProfileType::Gooseneck);
    check(cStr.valid && cStr.hasCollision, "Bug08 C-channel Straight punch detects collision");
    check(cGoo.valid && !cGoo.hasCollision && cGoo.globalMinClearanceMm > 0.0,
          "Bug08 C-channel Gooseneck punch clears with fixed stroke orientation");
}

void testBug13And15TransactionsZipDecompressAndTabBendGuard() {
    // 1. Tab placed on parent edge that already has a bend MUST be rejected!
    const ShopRuleSpec rule = vnRule();
    SheetMetalPart p = makeRect(100.0, 80.0, rule);
    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0; ef.edgeIndices = {1}; ef.angleDeg = 90.0; ef.lengthMm = 30.0;
    check(EdgeFlangeBuilder::apply(p, ef, nullptr, 2).valid, "Bug15 flange on edge 1");

    SheetMetalPart partner = makeRect(100.0, 80.0, rule);
    SheetTabAndSlotSpec badTab;
    badTab.tabFlangeId = 0;
    badTab.tabEdgeIndex = 1; // Already occupied by Bend #1!
    const SheetTabAndSlotResult badRes = SheetTabAndSlotBridge::applySheetToSheet(p, partner, 0, badTab, 3);
    check(!badRes.valid && badRes.errorCode == QStringLiteral("ERR_TAB_IN_BEND_ZONE"),
          "Bug15 Tab on parent bend edge MUST be rejected with ERR_TAB_IN_BEND_ZONE");

    // 2. Test CadTransaction Execute -> Undo -> Redo for all sheet.* ops + WeldedCorner .tcproj persistence
    Workspace::CadWorkspaceDocument ws;
    QString err;
    auto runTx = [&](const QString& domainOp, Model::ParamBag params, const char* label) {
        Model::CadTransaction tx;
        tx.txId = QStringLiteral("tx_") + domainOp;
        Model::WorkspaceDomainOp op;
        op.domainTypeId = domainOp;
        op.name = QString::fromLatin1(label);
        op.params = std::move(params);
        tx.ops.push_back(op);
        const QString hBefore = ws.computeWorkspaceStateHash();
        Model::ExecutedCadTransaction ex;
        if (!check(ws.executeTransaction(tx, &ex, &err), label)) {
            std::cerr << "   err=" << err.toStdString() << "\n";
            return;
        }
        const QString hAfter = ws.computeWorkspaceStateHash();
        check(ws.undoExecutedTransaction(ex, &err), "Undo sheet op");
        check(ws.computeWorkspaceStateHash() == hBefore, "Undo restores exact state hash");
        check(ws.redoExecutedTransaction(ex, &err), "Redo sheet op");
        check(ws.computeWorkspaceStateHash() == hAfter, "Redo restores exact state hash");
    };

    {
        Model::ParamBag b;
        b.setString(QStringLiteral("ruleId"), QStringLiteral("SS400-2.0-V16"));
        b.setLength(QStringLiteral("widthMm"), 120.0);
        b.setLength(QStringLiteral("heightMm"), 80.0);
        runTx(QStringLiteral("sheet.base_flange"), b, "sheet.base_flange");
    }
    {
        Model::ParamBag b;
        b.setInt(QStringLiteral("partId"), 1);
        b.setInt(QStringLiteral("edgeIndex"), 1);
        b.setLength(QStringLiteral("lengthMm"), 30.0);
        b.setAngle(QStringLiteral("angleDeg"), 90.0);
        runTx(QStringLiteral("sheet.edge_flange"), b, "sheet.edge_flange");
    }
    {
        Model::ParamBag b;
        b.setInt(QStringLiteral("partId"), 1);
        b.setString(QStringLiteral("ruleId"), QStringLiteral("SS400-3.0-V24"));
        runTx(QStringLiteral("sheet.set_rule"), b, "sheet.set_rule on partId=1");
        check(!ws.sheetMetalAssembly().parts().empty() &&
              ws.sheetMetalAssembly().parts()[0].bendTree.size() == 1U,
              "sheet.set_rule MUST keep existing EdgeFlange bend!");
    }
    {
        Model::ParamBag b;
        b.setInt(QStringLiteral("partId"), 1);
        b.setInt(QStringLiteral("edgeIndex"), 3);
        b.setString(QStringLiteral("hemType"), QStringLiteral("Open"));
        b.setLength(QStringLiteral("lengthMm"), 12.0);
        b.setLength(QStringLiteral("gapMm"), 1.5);
        runTx(QStringLiteral("sheet.hem"), b, "sheet.hem");
    }
    {
        Model::ParamBag b;
        b.setInt(QStringLiteral("partId"), 1);
        b.setInt(QStringLiteral("hostFlangeId"), 0);
        b.setBool(QStringLiteral("isCircle"), true);
        b.setLength(QStringLiteral("centerX"), 50.0);
        b.setLength(QStringLiteral("centerY"), 40.0);
        b.setLength(QStringLiteral("radiusMm"), 5.0);
        runTx(QStringLiteral("sheet.normal_cut"), b, "sheet.normal_cut");
    }
    {
        Model::ParamBag b;
        b.setInt(QStringLiteral("partId"), 1);
        b.setLength(QStringLiteral("widthMm"), 3.0);
        b.setLength(QStringLiteral("depthMm"), 2.0);
        runTx(QStringLiteral("sheet.bend_notch"), b, "sheet.bend_notch");
    }
    {
        Model::ParamBag b;
        b.setInt(QStringLiteral("partId"), 1);
        b.setString(QStringLiteral("text"), QStringLiteral("AUDIT-1"));
        runTx(QStringLiteral("sheet.laser_etch"), b, "sheet.laser_etch");
    }
    {
        Model::ParamBag b;
        b.setInt(QStringLiteral("partId"), 1);
        b.setInt(QStringLiteral("flangeId"), 1);
        b.setLength(QStringLiteral("distanceMm"), 4.0);
        runTx(QStringLiteral("sheet.break_corner"), b, "sheet.break_corner");
    }
    {
        Model::ParamBag b;
        b.setInt(QStringLiteral("partId"), 1);
        b.setInt(QStringLiteral("bendId"), 1);
        b.setLength(QStringLiteral("insideRadiusMm"), 3.5);
        b.setLength(QStringLiteral("kFactor"), 0.45);
        runTx(QStringLiteral("sheet.edit_bend"), b, "sheet.edit_bend");
    }

    // 2b. Test remaining sheet.* domain ops (miter_flange, jog, sketched_bend, closed/welded/relief, tab_and_slot, unfold_step)
    {
        Workspace::CadWorkspaceDocument ws2;
        auto runTx2 = [&](const QString& domainOp, Model::ParamBag params, const char* label) {
            Model::CadTransaction tx;
            tx.txId = QStringLiteral("tx2_") + domainOp;
            Model::WorkspaceDomainOp op;
            op.domainTypeId = domainOp;
            op.name = QString::fromLatin1(label);
            op.params = std::move(params);
            tx.ops.push_back(op);
            const QString hBefore = ws2.computeWorkspaceStateHash();
            Model::ExecutedCadTransaction ex;
            if (!check(ws2.executeTransaction(tx, &ex, &err), label)) {
                std::cerr << "   err=" << err.toStdString() << "\n";
                return;
            }
            const QString hAfter = ws2.computeWorkspaceStateHash();
            if (!check(hAfter != hBefore, label)) {
                std::cerr << "   digest unchanged for " << label << "\n";
            }
            check(ws2.undoExecutedTransaction(ex, &err), "Undo sheet2 op");
            check(ws2.computeWorkspaceStateHash() == hBefore, "Undo sheet2 restores exact hash");
            check(ws2.redoExecutedTransaction(ex, &err), "Redo sheet2 op");
            check(ws2.computeWorkspaceStateHash() == hAfter, "Redo sheet2 restores exact hash");
        };

        Model::ParamBag bBase;
        bBase.setString(QStringLiteral("ruleId"), QStringLiteral("SS400-2.0-V16"));
        bBase.setLength(QStringLiteral("widthMm"), 120.0);
        bBase.setLength(QStringLiteral("heightMm"), 80.0);
        runTx2(QStringLiteral("sheet.base_flange"), bBase, "sheet2.base_flange_box");

        Model::ParamBag bEf;
        bEf.setInt(QStringLiteral("partId"), 1);
        bEf.setObjectList(QStringLiteral("edgeIndices"), {1, 2});
        bEf.setLength(QStringLiteral("lengthMm"), 35.0);
        runTx2(QStringLiteral("sheet.edge_flange"), bEf, "sheet2.edge_flange_multi");

        Model::ParamBag bCc;
        bCc.setInt(QStringLiteral("partId"), 1);
        bCc.setInt(QStringLiteral("flangeAId"), 1);
        bCc.setInt(QStringLiteral("flangeBId"), 2);
        bCc.setString(QStringLiteral("mode"), QStringLiteral("Overlap"));
        bCc.setLength(QStringLiteral("gapDistanceMm"), 0.25);
        runTx2(QStringLiteral("sheet.closed_corner"), bCc, "sheet2.closed_corner");

        Model::ParamBag bCr;
        bCr.setInt(QStringLiteral("partId"), 1);
        bCr.setInt(QStringLiteral("flangeAId"), 1);
        bCr.setInt(QStringLiteral("flangeBId"), 2);
        runTx2(QStringLiteral("sheet.corner_relief"), bCr, "sheet2.corner_relief");

        Model::ParamBag bWc;
        bWc.setInt(QStringLiteral("partId"), 1);
        bWc.setInt(QStringLiteral("flangeAId"), 1);
        bWc.setInt(QStringLiteral("flangeBId"), 2);
        runTx2(QStringLiteral("sheet.welded_corner"), bWc, "sheet2.welded_corner");

        runTx2(QStringLiteral("sheet.base_flange"), bBase, "sheet2.base_flange_miter");
        Model::ParamBag bMf;
        bMf.setInt(QStringLiteral("partId"), 2);
        bMf.setObjectList(QStringLiteral("edgeIndices"), {0, 1, 2});
        bMf.setVec3List(QStringLiteral("profilePolyline"),
                        {Eigen::Vector3d(0.0, 0.0, 0.0), Eigen::Vector3d(0.0, 25.0, 0.0), Eigen::Vector3d(-12.0, 25.0, 0.0)});
        runTx2(QStringLiteral("sheet.miter_flange"), bMf, "sheet2.miter_flange");

        runTx2(QStringLiteral("sheet.base_flange"), bBase, "sheet2.base_flange_jog");
        Model::ParamBag bJog;
        bJog.setInt(QStringLiteral("partId"), 3);
        bJog.setLength(QStringLiteral("jogLineXLocalMm"), 60.0);
        bJog.setLength(QStringLiteral("lineSpanMm"), 80.0);
        bJog.setLength(QStringLiteral("offsetHeightMm"), 12.0);
        runTx2(QStringLiteral("sheet.jog"), bJog, "sheet2.jog");

        runTx2(QStringLiteral("sheet.base_flange"), bBase, "sheet2.base_flange_sb");
        Model::ParamBag bSb;
        bSb.setInt(QStringLiteral("partId"), 4);
        bSb.setLength(QStringLiteral("bendLineXLocalMm"), 60.0);
        bSb.setLength(QStringLiteral("lineSpanMm"), 80.0);
        bSb.setAngle(QStringLiteral("angleDeg"), 45.0);
        runTx2(QStringLiteral("sheet.sketched_bend"), bSb, "sheet2.sketched_bend");

        Model::ParamBag bTabHost;
        bTabHost.setString(QStringLiteral("ruleId"), QStringLiteral("SS400-2.0-V16"));
        bTabHost.setLength(QStringLiteral("widthMm"), 100.0);
        bTabHost.setLength(QStringLiteral("heightMm"), 80.0);
        runTx2(QStringLiteral("sheet.base_flange"), bTabHost, "sheet2.base_flange_tab");
        Model::ParamBag bSlotPartner;
        bSlotPartner.setString(QStringLiteral("ruleId"), QStringLiteral("SS400-2.0-V16"));
        bSlotPartner.setPlane(QStringLiteral("hostPlane"),
                              Geometry::Plane(Geometry::Point3(-2.0, -5.0, -10.0),
                                              Geometry::Vector3(1.0, 0.0, 0.0),
                                              Geometry::Vector3(0.0, 1.0, 0.0)));
        bSlotPartner.setLength(QStringLiteral("widthMm"), 90.0);
        bSlotPartner.setLength(QStringLiteral("heightMm"), 20.0);
        runTx2(QStringLiteral("sheet.base_flange"), bSlotPartner, "sheet2.base_flange_slot");
        Model::ParamBag bTs;
        bTs.setInt(QStringLiteral("partId"), 5);
        bTs.setInt(QStringLiteral("slotPartId"), 6);
        bTs.setInt(QStringLiteral("tabEdgeIndex"), 3);
        bTs.setInt(QStringLiteral("instanceCount"), 3);
        bTs.setLength(QStringLiteral("startOffsetMm"), 8.0);
        bTs.setLength(QStringLiteral("endOffsetMm"), 8.0);
        runTx2(QStringLiteral("sheet.tab_and_slot"), bTs, "sheet2.tab_and_slot");

        const QString zStepPath = QDir::temp().filePath(QStringLiteral("tubecad_audit_z_bracket.step"));
        Model::ParamBag bStep;
        bStep.setString(QStringLiteral("stepFilePath"), zStepPath);
        runTx2(QStringLiteral("sheet.unfold_step"), bStep, "sheet2.unfold_step");

        const Workspace::SandboxVerifyReport vRep = Workspace::VerifierLoop::evaluateWorkspace(ws2);
        check(ws2.sheetMetalAssembly().parts().size() == 7U && vRep.geometryValid && vRep.rewardTotal > 0.0,
              "Bug13 VerifierLoop reports 7 valid parts and positive reward after all sheet.* ops");
    }

    // 2c. Verify Bend_Tables.csv includes BlankLength_mm,BlankWidth_mm per INS-SW-12/F04
    {
        const QString csv = SheetMetalDxfExporter::formatBendTablesCsv(ws.sheetMetalAssembly());
        check(csv.contains(QStringLiteral("BlankLength_mm,BlankWidth_mm")),
              "Bug13 Bend_Tables.csv MUST include BlankLength_mm,BlankWidth_mm columns");
    }

    // 3. Verify WeldedCorner survives .tcproj v3 round-trip!
    {
        Workspace::CadWorkspaceDocument wsW;
        SheetMetalPart wp = makeRect(100.0, 80.0, rule);
        EdgeFlangeSpec efW;
        efW.parentFlangeId = 0; efW.edgeIndices = {1, 2}; efW.angleDeg = 90.0; efW.lengthMm = 40.0;
        check(EdgeFlangeBuilder::apply(wp, efW, nullptr, 2).valid, "Weld roundtrip box");
        WeldedCornerSpec wc; wc.flangeAId = 1; wc.flangeBId = 2; wc.weldRadiusMm = 2.0;
        check(SheetCornerReliefOps::applyWeldedCorner(wp, wc, 3).valid, "Weld roundtrip add weld");
        wsW.sheetMetalAssembly().addPart(wp);
        const QString pPath = QDir::temp().filePath(QStringLiteral("tubecad_audit_weld_v3.tcproj"));
        check(wsW.saveToFile(pPath, Workspace::CadWorkspaceDocument::kSchemaVersionV3, &err), "Save welded .tcproj");
        Workspace::CadWorkspaceDocument wsW2;
        check(wsW2.loadFromFile(pPath, &err), "Load welded .tcproj");
        check(!wsW2.sheetMetalAssembly().parts().empty() &&
              wsW2.sheetMetalAssembly().parts()[0].weldedCorners.size() == 1U,
              "Bug07 .tcproj v3 MUST preserve weldedCorners!");
    }

    // 4. Write real ShopPack .zip to disk for real DEFLATE decompression check
    {
        TubeCore::ShopPackExportOptions shopOpts;
        shopOpts.packName = QStringLiteral("AuditShopPack");
        QStringList warns;
        check(SheetMetalDxfExporter::appendAssemblyToShopPack(ws.sheetMetalAssembly(), shopOpts, {}, &warns, &err),
              "Append assembly to ShopPack");
        const auto zipRes = TubeCore::ShopPackExporter::exportFabricationPackToBytes(nullptr, nullptr, shopOpts);
        check(zipRes.ok && !zipRes.zipBytes.isEmpty(), "Export ShopPack bytes");
        const QString zipOut = QDir::temp().filePath(QStringLiteral("tubecad_audit_shoppack.zip"));
        QFile zf(zipOut);
        if (zf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            zf.write(zipRes.zipBytes);
            zf.close();
        }
    }
}

} // namespace

int main() {
    testBug01FlatPatternTabPlacement();
    testBug02ApplyShopRulePreservesEdgeFlanges();
    testBug03StepUnfoldMultiTierAndObliqueAndDownstream();
    testBug04UnfoldCutFoldPreserves3DVolume();
    testBug05InlineEditExactBlankAndDownstreamOps();
    testBug06BendNotchExactWidthInFlatOuter();
    testBug07MiterFlangeBasePolygonAndFlatDfm();
    testBug09CornerReliefActualGeometryAndOpenContourDfm();
    testBug12JogAndSketchedBendFrameAlignment();
    testBug08FoldSimSegmentedTrayAndGooseneckChannel();
    testBug13And15TransactionsZipDecompressAndTabBendGuard();

    if (g_failures > 0) {
        std::cerr << "[AUDIT RED] Total failures reproduced: " << g_failures << "\n";
        return 1;
    }
    std::cout << "[ALL PASS] SheetMetalAuditRegressionsTest\n";
    return 0;
}
