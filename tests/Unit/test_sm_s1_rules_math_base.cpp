// tests/Unit/test_sm_s1_rules_math_base.cpp
// SM-S1 Headless TDD Suite: ShopRuleCatalog, BendMath, SheetMetalModel, BaseFlangeBuilder,
// STL FitPlane Base Flange (GB-SM-13), Negative Rules (GB-SM-NEG-05), & SheetMetalCodec (.tcproj v3).
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanPrimitiveFitter.h>
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/BendMath.h>
#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>

#include <cmath>
#include <iostream>
#include <limits>
#include <vector>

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

double shapeVolumeMm3(const TopoDS_Shape& shape) {
    expect(!shape.IsNull(), "shape must not be null");
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return props.Mass();
}

void testVnShopPresetsAndGaugeCsv() {
    ShopRuleCatalog catalog = ShopRuleCatalog::createDefaultVnShopCatalog();
    expect(catalog.rules().size() == 6U, "Default VN shop catalog must contain 6 presets");

    const ShopRuleSpec* r2 = catalog.findById(QStringLiteral("SS400-2.0-V16"));
    expect(r2 != nullptr, "SS400-2.0-V16 preset must exist");
    expectNear(r2->thicknessMm, 2.0, 1e-9, "SS400-2.0 T");
    expectNear(r2->insideRadiusMm, 2.0, 1e-9, "SS400-2.0 R");
    expectNear(r2->vDieWidthMm, 16.0, 1e-9, "SS400-2.0 V-Die");
    expectNear(r2->kFactor, 0.42, 1e-9, "SS400-2.0 K");
    expectNear(r2->minFlangeLengthMm(), 11.2, 1e-6, "SS400-2.0 L_min = 0.7*V16");
    expectNear(r2->minHoleToBendMm(), 7.0, 1e-6, "SS400-2.0 Hole-to-Bend = 2.5T+R");
    expectNear(r2->minSlotToBendMm(), 10.0, 1e-6, "SS400-2.0 Slot-to-Bend = 4T+R");
    expectNear(r2->minReliefDepthMm(), 4.0, 1e-6, "SS400-2.0 Relief = T+R");

    expect(catalog.findById(QStringLiteral("SS400-1.5-V12")) != nullptr, "SS400-1.5-V12 present");
    expect(catalog.findById(QStringLiteral("SS400-3.0-V24")) != nullptr, "SS400-3.0-V24 present");
    expect(catalog.findById(QStringLiteral("SUS304-2.0-V16")) != nullptr, "SUS304-2.0-V16 present");
    expect(catalog.findById(QStringLiteral("AL5052-2.0-V16")) != nullptr, "AL5052-2.0-V16 present");
    expect(catalog.findById(QStringLiteral("SS400-5.0-V40")) != nullptr, "SS400-5.0-V40 present");

    std::vector<GaugeTableEntry> entries;
    QString err;
    const QString csv = QStringLiteral(
        "Gauge,ThicknessMm,RadiusMm,KFactor,VDieMm\n"
        "14G,1.897,2.0,0.42,16.0\n"
        "12G,2.657,3.0,0.43,24.0\n");
    expect(catalog.importGaugeCsvText(csv, entries, &err), "Gauge CSV import must succeed");
    expect(entries.size() == 2U, "Gauge CSV must parse 2 rows");
    expectNear(entries[0].thicknessMm, 1.897, 1e-6, "14G steel thickness");
    std::cout << "[PASS] SM-S1.1 VN Shop Rules (6 presets) & Gauge CSV\n";
}

void testGbSm01LBracket90AndVolume() {
    ShopRuleCatalog catalog = ShopRuleCatalog::createDefaultVnShopCatalog();
    const ShopRuleSpec rule = *catalog.findById(QStringLiteral("SS400-2.0-V16"));

    const BendAllowanceValues bv = BendMath::compute(2.0, 2.0, 0.42, 90.0);
    expect(bv.valid, "GB-SM-01 BendMath valid");
    expectNear(bv.neutralOffsetMm, 0.840, 0.001, "GB-SM-01 t = K*T");
    expectNear(bv.bendAllowanceMm, 4.461, 0.001, "GB-SM-01 BA");
    expectNear(bv.outsideSetbackMm, 4.000, 0.001, "GB-SM-01 OSSB");
    expectNear(bv.bendDeductionMm, 3.539, 0.001, "GB-SM-01 BD");

    const double lFlat = BendMath::computeTwoLegFlatLengthOvs(50.0, 50.0, 2.0, 2.0, 0.42, 90.0);
    expectNear(lFlat, 96.461, 0.010, "GB-SM-01 L_flat");

    BaseFlangeSpec spec;
    spec.isOpenContour = true;
    spec.openPolyline2D = {{0.0, 50.0}, {0.0, 0.0}, {50.0, 0.0}};
    spec.extrudeDepth1Mm = 80.0;
    spec.midPlane = true;

    const BaseFlangeBuildResult built = BaseFlangeBuilder::build(spec, rule, 1);
    expect(built.valid, "GB-SM-01 BaseFlange 3D build valid");
    expect(BRepCheck_Analyzer(built.foldedShape).IsValid(), "GB-SM-01 BRepCheck PASS");
    expect(built.bendNodes.size() == 1U, "GB-SM-01 must generate 1 BendNode");
    expectNear(built.flatMetrics.developedLengthMm, 96.461, 0.010, "GB-SM-01 built L_flat");
    expectNear(built.flatMetrics.developedWidthMm, 80.000, 0.010, "GB-SM-01 built W_flat");

    // Exact analytic 3D volume: (2*46*2 + pi/4*(4^2 - 2^2)) * 80 = 15473.982 mm^3
    const double expectedVol = (2.0 * 46.0 * 2.0 + 0.25 * kPi * (16.0 - 4.0)) * 80.0;
    const double actualVol = shapeVolumeMm3(built.foldedShape);
    expectNear(actualVol, expectedVol, expectedVol * 0.001, "GB-SM-01 3D volume within 0.1%");
    std::cout << "[PASS] GB-SM-01 L-Bracket 90 deg K-Factor & OCCT 3D Volume\n";
}

void testGbSm02ObtuseAcuteRuleSwitchAndLocalOverride() {
    ShopRuleCatalog catalog = ShopRuleCatalog::createDefaultVnShopCatalog();
    const ShopRuleSpec rule2 = *catalog.findById(QStringLiteral("SS400-2.0-V16"));
    const ShopRuleSpec rule3 = *catalog.findById(QStringLiteral("SS400-3.0-V24"));

    // (a) A = 60 deg (open interior 120 deg)
    const double lFlat60 = BendMath::computeTwoLegFlatLengthOvs(60.0, 60.0, 2.0, 2.0, 0.42, 60.0);
    expectNear(lFlat60, 118.355, 0.010, "GB-SM-02(a) 60 deg L_flat");

    // Build real 3D 60 deg & 135 deg L-brackets to verify non-90 deg analytic arcs
    {
        const double rad60 = 60.0 * kPi / 180.0;
        BaseFlangeSpec s60;
        s60.isOpenContour = true;
        s60.openPolyline2D = {{-60.0, 0.0}, {0.0, 0.0}, {60.0 * std::cos(rad60), 60.0 * std::sin(rad60)}};
        s60.extrudeDepth1Mm = 50.0;
        const BaseFlangeBuildResult b60 = BaseFlangeBuilder::build(s60, rule2, 1);
        expect(b60.valid && BRepCheck_Analyzer(b60.foldedShape).IsValid(), "GB-SM-02(a) 60 deg 3D valid");
        expectNear(b60.flatMetrics.developedLengthMm, 118.355, 0.010, "GB-SM-02(a) built L_flat");
    }

    // (b) A = 135 deg (acute interior 45 deg)
    const double lFlat135 = BendMath::computeTwoLegFlatLengthOvs(60.0, 60.0, 2.0, 2.0, 0.42, 135.0);
    expectNear(lFlat135, 107.378, 0.010, "GB-SM-02(b) 135 deg L_flat");
    {
        const double rad135 = 135.0 * kPi / 180.0;
        BaseFlangeSpec s135;
        s135.isOpenContour = true;
        s135.openPolyline2D = {{-60.0, 0.0}, {0.0, 0.0}, {60.0 * std::cos(rad135), 60.0 * std::sin(rad135)}};
        s135.extrudeDepth1Mm = 50.0;
        const BaseFlangeBuildResult b135 = BaseFlangeBuilder::build(s135, rule2, 1);
        expect(b135.valid && BRepCheck_Analyzer(b135.foldedShape).IsValid(), "GB-SM-02(b) 135 deg 3D valid");
        expectNear(b135.flatMetrics.developedLengthMm, 107.378, 0.010, "GB-SM-02(b) built L_flat");
    }

    // (c) Rule switch 2.0mm -> 3.0mm + Undo + Local Override preservation
    SheetMetalPart part;
    part.id = 1;
    part.name = QStringLiteral("LBracket60");
    part.activeRule = rule2;
    SheetOpRecord op;
    op.id = 1;
    op.kind = SheetOpKind::BaseFlange;
    op.name = QStringLiteral("Base-Flange1");
    BaseFlangeSpec l90;
    l90.isOpenContour = true;
    l90.openPolyline2D = {{0.0, 60.0}, {0.0, 0.0}, {60.0, 0.0}};
    l90.extrudeDepth1Mm = 50.0;
    op.baseFlange = l90;
    part.operations.push_back(op);
    QString err;
    expect(part.rebuild(&err), "GB-SM-02(c) initial rebuild 2.0mm");
    const double lFlatBefore = part.flatMetrics.developedLengthMm;
    expectNear(lFlatBefore, 116.461, 0.010, "GB-SM-02(c) 2.0mm L_flat");

    const SheetMetalPart undoSnapshot = part;
    RuleValidationResult val;
    expect(part.applyShopRule(rule3, true, &val), "GB-SM-02(c) apply 3.0mm rule");
    expectNear(part.flatMetrics.developedLengthMm, 114.739, 0.010, "GB-SM-02(c) 3.0mm L_flat");
    expect(BRepCheck_Analyzer(part.foldedShape).IsValid(), "GB-SM-02(c) 3.0mm BRepCheck");

    // Local K=0.35 override stays preserved on subsequent rule switch
    BendLocalOverride ov;
    ov.kFactor = 0.35;
    expect(part.setBendLocalOverride(part.bendTree[0].id, ov, &err), "Set local K=0.35 override");
    expect(part.applyShopRule(rule2, true, &val), "Switch back to 2.0mm keeping local override");
    expectNear(part.bendTree[0].effectiveKFactor(part.activeRule), 0.35, 1e-9, "Local K=0.35 preserved");

    // Undo restores exact 2.0mm state without local override
    part = undoSnapshot;
    expectNear(part.flatMetrics.developedLengthMm, lFlatBefore, 1e-6, "GB-SM-02(c) undo restore");

    // Also cross-verify Jog (GB-SM-08a) & Open Hem (GB-SM-07b) analytical equations in BendMath
    expectNear(BendMath::computeJogFlatLengthFixProjected(150.0, 12.0, JogOffsetDimension::OutsideOffset,
                                                          2.0, 2.0, 0.42, 90.0),
               158.922, 0.010, "BendMath Jog OutsideOffset 12 -> 158.922");
    expectNear(BendMath::computeJogFlatLengthFixProjected(150.0, 12.0, JogOffsetDimension::OverallDimension,
                                                          2.0, 2.0, 0.42, 90.0),
               156.922, 0.010, "BendMath Jog Overall 12 -> 156.922");
    expectNear(BendMath::computeMinJogOverallHeightMm(2.0, 2.0, 90.0), 8.000, 0.001, "BendMath Min Jog 90 deg");
    expectNear(BendMath::computeOpenHemFlatLength(100.0, 10.0, 1.5, HemPosition::MaterialInside, 2.0, 0.42),
               109.495, 0.010, "BendMath Open Hem MatInside -> 109.495");
    expectNear(BendMath::computeOpenHemFlatLength(100.0, 10.0, 1.5, HemPosition::BendOutside, 2.0, 0.42),
               112.245, 0.010, "BendMath Open Hem BendOutside -> 112.245");

    std::cout << "[PASS] GB-SM-02 Obtuse/Acute + Rule Switch + Local Override + Jog/Hem Math\n";
}

void testGbSm03OpenContourUProfileAndCodecRoundTrip() {
    SheetMetalAssembly assembly;
    const ShopRuleSpec rule = *assembly.ruleCatalog().findById(QStringLiteral("SS400-2.0-V16"));

    // Build directly from a Model::Sketch open U-profile (35 + 100 + 35 mm)
    Model::Sketch sketch(10, Geometry::Plane());
    auto* p0 = sketch.addPoint(0.0, 35.0);
    auto* p1 = sketch.addPoint(0.0, 0.0);
    auto* p2 = sketch.addPoint(100.0, 0.0);
    auto* p3 = sketch.addPoint(100.0, 35.0);
    sketch.addLine(p0, p1);
    sketch.addLine(p1, p2);
    sketch.addLine(p2, p3);

    BaseFlangeSpec spec;
    QString err;
    expect(BaseFlangeBuilder::extractSpecFromSketch(sketch, spec, &err), "Extract open U-sketch");
    expect(spec.isOpenContour, "U-sketch must be detected as open contour");
    expect(spec.openPolyline2D.size() == 4U, "U-sketch polyline must have 4 vertices");
    spec.extrudeDepth1Mm = 80.0;
    spec.midPlane = true;

    SheetMetalPart part;
    part.id = assembly.allocatePartId();
    part.name = QStringLiteral("Bracket_SM1");
    part.activeRule = rule;
    SheetOpRecord op;
    op.id = assembly.allocateOpId();
    op.kind = SheetOpKind::BaseFlange;
    op.name = QStringLiteral("Base-Flange1 (Contour)");
    op.baseFlange = spec;
    part.operations.push_back(op);
    expect(part.rebuild(&err), "GB-SM-03 U-profile rebuild");
    expect(BRepCheck_Analyzer(part.foldedShape).IsValid(), "GB-SM-03 BRepCheck PASS");
    expect(part.bendTree.size() == 2U, "GB-SM-03 must generate 2 BendNodes");
    expectNear(part.flatMetrics.developedLengthMm, 162.922, 0.010, "GB-SM-03 L_flat = 162.922");
    expectNear(part.flatMetrics.developedWidthMm, 80.000, 0.010, "GB-SM-03 W_flat = 80.000");

    const double volBefore = shapeVolumeMm3(part.foldedShape);
    const double expectedVol = (154.0 * 2.0 + 0.5 * kPi * (16.0 - 4.0)) * 80.0;
    expectNear(volBefore, expectedVol, expectedVol * 0.001, "GB-SM-03 3D volume exact");

    assembly.addPart(std::move(part));

    // Codec round-trip (.tcproj v3 sheetMetal block)
    const QJsonObject encoded = SheetMetalCodec::serializeAssembly(assembly);
    SheetMetalAssembly loaded;
    expect(SheetMetalCodec::deserializeAssembly(encoded, loaded, true, &err), "SheetMetalCodec roundtrip");
    expect(loaded.parts().size() == 1U, "Codec loaded 1 part");
    const SheetMetalPart& lp = loaded.parts()[0];
    expect(lp.bendTree.size() == 2U, "Codec loaded 2 bends");
    expectNear(lp.flatMetrics.developedLengthMm, 162.922, 0.001, "Codec preserved L_flat");
    expect(BRepCheck_Analyzer(lp.foldedShape).IsValid(), "Codec rebuilt valid B-Rep");
    expectNear(shapeVolumeMm3(lp.foldedShape), volBefore, 1e-3, "Codec preserved exact volume");
    std::cout << "[PASS] GB-SM-03 Open Contour U-Profile & SheetMetalCodec v3 Round-Trip\n";
}

void testGbSm13BaseOnTiltedStlFitPlaneAndClosedSketch() {
    // Synthesize a tilted 18 deg planar STL patch and fit it via Scan::fitPlaneIrls
    const double tiltRad = 18.0 * kPi / 180.0;
    const Eigen::Vector3d nTrue(std::sin(tiltRad), 0.0, std::cos(tiltRad));
    const Eigen::Vector3d uTrue(std::cos(tiltRad), 0.0, -std::sin(tiltRad));
    const Eigen::Vector3d vTrue(0.0, 1.0, 0.0);
    const Eigen::Vector3d originTrue(25.0, -10.0, 40.0);

    std::vector<float> verts;
    std::vector<float> normals;
    std::vector<Eigen::Vector3d> fitPts;
    const int grid = 4;
    for (int i = 0; i < grid; ++i) {
        for (int j = 0; j < grid; ++j) {
            const double u0 = i * 20.0, u1 = (i + 1) * 20.0;
            const double v0 = j * 20.0, v1 = (j + 1) * 20.0;
            auto pushPt = [&](double u, double v) {
                const Eigen::Vector3d p = originTrue + u * uTrue + v * vTrue;
                fitPts.push_back(p);
                verts.push_back(static_cast<float>(p.x()));
                verts.push_back(static_cast<float>(p.y()));
                verts.push_back(static_cast<float>(p.z()));
            };
            auto pushNorm = [&]() {
                normals.push_back(static_cast<float>(nTrue.x()));
                normals.push_back(static_cast<float>(nTrue.y()));
                normals.push_back(static_cast<float>(nTrue.z()));
            };
            pushPt(u0, v0); pushPt(u1, v0); pushPt(u1, v1); pushNorm();
            pushPt(u0, v0); pushPt(u1, v1); pushPt(u0, v1); pushNorm();
        }
    }
    const auto mesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    expect(mesh != nullptr && mesh->triangleCount() == 32ULL, "Synthetic tilted STL mesh valid");

    Scan::PlaneFitOptions opts;
    opts.preferredNormalHint = nTrue;
    const Scan::PlaneFitResult fit = Scan::fitPlaneIrls(fitPts, opts);
    expect(fit.valid && fit.rmsErrorMm < 0.01, "STL FitPlane1 18 deg valid");

    bool planeOk = false;
    const Geometry::Plane fitPlane = BaseFlangeBuilder::planeFromScanFit(fit, &planeOk);
    expect(planeOk, "planeFromScanFit succeeded");
    const double cosAngle = std::abs(fitPlane.normal().x() * nTrue.x() +
                                     fitPlane.normal().y() * nTrue.y() +
                                     fitPlane.normal().z() * nTrue.z());
    expectNear(cosAngle, 1.0, 1e-4, "FitPlane normal matches 18 deg STL plane");

    // Build closed rectangular Base Flange (120 x 80 x 2.0 mm) directly on tilted FitPlane1
    ShopRuleCatalog catalog = ShopRuleCatalog::createDefaultVnShopCatalog();
    const ShopRuleSpec rule = *catalog.findById(QStringLiteral("SS400-2.0-V16"));

    Model::Sketch closedSketch(20, fitPlane);
    auto* c0 = closedSketch.addPoint(0.0, 0.0);
    auto* c1 = closedSketch.addPoint(120.0, 0.0);
    auto* c2 = closedSketch.addPoint(120.0, 80.0);
    auto* c3 = closedSketch.addPoint(0.0, 80.0);
    closedSketch.addLine(c0, c1);
    closedSketch.addLine(c1, c2);
    closedSketch.addLine(c2, c3);
    closedSketch.addLine(c3, c0);

    const BaseFlangeBuildResult closedRes = BaseFlangeBuilder::buildFromSketch(
        closedSketch, rule, 80.0, true, false, QStringLiteral("FitPlane1 (STL 18 deg)"), 2);
    expect(closedRes.valid, "GB-SM-13 Closed BaseFlange on tilted STL FitPlane valid");
    expect(BRepCheck_Analyzer(closedRes.foldedShape).IsValid(), "GB-SM-13 BRepCheck PASS");
    expectNear(shapeVolumeMm3(closedRes.foldedShape), 120.0 * 80.0 * 2.0, 1.0, "GB-SM-13 closed plate volume");
    expectNear(closedRes.flatMetrics.developedLengthMm, 120.0, 0.01, "GB-SM-13 plate length");
    expectNear(closedRes.flatMetrics.developedWidthMm, 80.0, 0.01, "GB-SM-13 plate width");
    std::cout << "[PASS] GB-SM-13 Base Flange on 18 deg Tilted STL FitPlane\n";
}

void testGbSmNeg05InvalidRulesZeroMutationAndRegistry17() {
    ShopRuleCatalog catalog = ShopRuleCatalog::createDefaultVnShopCatalog();
    const size_t initialCount = catalog.rules().size();
    const ShopRuleSpec validBefore = catalog.activeRule();

    auto checkReject = [&](ShopRuleSpec bad, const char* label) {
        RuleValidationResult res;
        const bool ok = catalog.addOrUpdateRule(bad, &res);
        expect(!ok, label);
        expect(!res.valid && res.errorCode == QStringLiteral("ERR_INVALID_SM_RULE"), label);
        expect(!res.fieldName.isEmpty(), "ERR_INVALID_SM_RULE must report offending fieldName");
        expect(catalog.rules().size() == initialCount, "Zero mutation on catalog size");
        expectNear(catalog.activeRule().kFactor, validBefore.kFactor, 1e-12, "Active rule unchanged");
        expectNear(catalog.activeRule().thicknessMm, validBefore.thicknessMm, 1e-12, "Active T unchanged");
    };

    ShopRuleSpec r = validBefore;
    r.kFactor = 0.0; checkReject(r, "Reject K = 0.0");
    r = validBefore; r.kFactor = 1.05; checkReject(r, "Reject K = 1.05");
    r = validBefore; r.thicknessMm = -2.0; checkReject(r, "Reject T = -2.0");
    r = validBefore; r.insideRadiusMm = 0.0; checkReject(r, "Reject R = 0.0");
    r = validBefore; r.vDieWidthMm = 0.0; checkReject(r, "Reject V_die = 0");
    r = validBefore; r.kFactor = std::numeric_limits<double>::quiet_NaN(); checkReject(r, "Reject NaN K");
    r = validBefore; r.thicknessMm = std::numeric_limits<double>::infinity(); checkReject(r, "Reject Inf T");

    // Invariant Q3 Option A: FeatureRegistry solid definitions strictly unchanged at 17!
    expect(Model::FeatureRegistry::instance().allDefinitions().size() == 17U,
           "Q3 Option A invariant: FeatureRegistry::allDefinitions().size() MUST remain 17");
    std::cout << "[PASS] GB-SM-NEG-05 Invalid Shop Rules Zero-Mutation & FeatureRegistry == 17\n";
}

} // namespace

int main() {
    testVnShopPresetsAndGaugeCsv();
    testGbSm01LBracket90AndVolume();
    testGbSm02ObtuseAcuteRuleSwitchAndLocalOverride();
    testGbSm03OpenContourUProfileAndCodecRoundTrip();
    testGbSm13BaseOnTiltedStlFitPlaneAndClosedSketch();
    testGbSmNeg05InvalidRulesZeroMutationAndRegistry17();
    std::cout << "[ALL PASS] SheetMetalKernelTest (SM-S1)\n";
    return 0;
}
