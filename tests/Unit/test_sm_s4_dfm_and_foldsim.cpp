// tests/Unit/test_sm_s4_dfm_and_foldsim.cpp
// SM-S4 Headless TDD Suite:
// - GB-SM-14: Live Flat Pattern recompute (< 40 ms), inline Bend #2 R=3.0 K=0.45 (BA=6.126 mm) + Seq swap,
//             Fold Sim 0% (Z=T=2.000) -> 65% (58.50 deg) -> 100% (<= 0.010 mm vs 3D) with 0 mutation.
// - GB-SM-NEG-01: Flat Pattern Self-Intersection (2x 60mm inward flanges across 50mm gap -> > 100 mm^2).
// - GB-SM-NEG-02: Min Flange V-Die (8.00 mm FAIL vs 11.30 mm PASS for SS400-2.0-V16 L_min=11.20 mm).
// - GB-SM-NEG-03: Hole-to-Bend (5.20 mm FAIL, 7.20 mm PASS) & Slot-to-Bend (8.50 mm FAIL).
// - GB-SM-NEG-04: Missing / Shallow Relief (1.50 mm < 4.00 mm FAIL, >= 4.00 mm PASS).
// - GB-SM-NEG-07: Fold Sim Punch Collision (C-channel W=25, H=60, Return=20: Straight FAIL vs Gooseneck SAFE).
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/FoldSimulationEngine.h>
#include <TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h>
#include <TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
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

ShopRuleSpec defaultRule() {
    return *ShopRuleCatalog::createDefaultVnShopCatalog().findById(QStringLiteral("SS400-2.0-V16"));
}

SheetMetalPart makeRectBase(double w, double h, const ShopRuleSpec& rule) {
    SheetMetalPart p;
    p.id = 1;
    p.name = QStringLiteral("TestPart");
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
    expect(p.rebuild(&err), "Build rectangular base flange");
    return p;
}

void testGbSm14InlineEditAndFoldSim() {
    const ShopRuleSpec rule = defaultRule(); // T=2.0, R=2.0, K=0.42
    SheetMetalPart box = makeRectBase(140.0, 80.0, rule);

    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0;
    ef.edgeIndices = {0, 1, 2, 3};
    ef.angleDeg = 90.0;
    ef.lengthMm = 40.0;
    ef.flangePosition = FlangePosition::MaterialInside;
    ef.autoMiter = true;
    ef.miterGapMm = 0.50;
    const EdgeFlangeResult efRes = EdgeFlangeBuilder::apply(box, ef, nullptr, 2);
    expect(efRes.valid && box.bendTree.size() == 4U, "GB-SM-14 4-flange box setup");

    // Verify initial BA(Bend #2) = 4.461 mm
    const BendNode* b2Before = box.findBendById(2);
    expect(b2Before != nullptr, "Bend #2 exists");
    expectNear(b2Before->computedAllowanceMm, 4.461, 0.010, "Initial BA(B2) = 4.461 mm");

    // Inline edit: Bend #2 -> R=3.0, K=0.45 and swap Seq #2 <-> #3
    InlineBendEditSpec edit;
    edit.bendId = 2;
    edit.insideRadiusMm = 3.0;
    edit.kFactor = 0.45;
    edit.sequenceOrder = 3;
    edit.swapSequenceWithExisting = true;
    const InlineBendEditResult edRes = FlatPatternEngine::editBendInline(box, edit);
    if (!edRes.ok) {
        std::cerr << "editBendInline err: " << edRes.errorCode.toStdString()
                  << " | " << edRes.errorMessage.toStdString() << "\n";
    }
    expect(edRes.ok, "GB-SM-14 inline bend edit must succeed");
    expect(edRes.totalRecomputeMs < 40.0, "GB-SM-14 3D + 2D Tri-View recompute must be < 40 ms");
    expectNear(edRes.updatedAllowanceMm, 6.126, 0.010, "GB-SM-14 BA(R3, K0.45) = 6.126 +/- 0.010 mm");
    expect(box.findBendById(2)->sequenceOrder == 3, "GB-SM-14 Bend #2 sequence swapped to 3");
    expect(box.findBendById(3)->sequenceOrder == 2, "GB-SM-14 Bend #3 sequence swapped to 2");
    expect(edRes.flatPattern.valid && edRes.flatPattern.bendLines.size() == 4U,
           "GB-SM-14 live flat pattern valid with 4 bend lines");

    // Fold Simulation 0% -> 65% -> 100% (const ref -> 0 mutation!)
    const size_t opsBefore = box.operations.size();
    const double baBefore = box.findBendById(2)->computedAllowanceMm;

    const FoldSimFrameState f0 = FoldSimulationEngine::simulateGlobalProgress(box, 0.0, true);
    expect(f0.valid && f0.advisoryOnly, "Fold Sim t=0% valid and advisoryOnly=true");
    expect(f0.advisoryLabel == QStringLiteral("Advisory Pre-Check"), "Advisory Pre-Check label mandatory");
    expectNear(f0.bboxHeightZMm, 2.000, 0.010, "GB-SM-14 t=0% flat Z height = T = 2.000 mm");

    const FoldSimFrameState f65 = FoldSimulationEngine::simulateGlobalProgress(box, 0.65, true);
    expect(f65.valid && f65.bendAngleDegById.count(2) > 0, "Fold Sim t=65% valid");
    expectNear(f65.bendAngleDegById.at(2), 58.50, 0.05, "GB-SM-14 t=65% bend angle = 58.50 +/- 0.05 deg");

    const FoldSimFrameState f100 = FoldSimulationEngine::simulateGlobalProgress(box, 1.0, true);
    expect(f100.valid, "Fold Sim t=100% valid");
    const double dev100 = FoldSimulationEngine::measureMaxFlangeDeviationMm(box, f100);
    expect(dev100 <= 0.010, "GB-SM-14 t=100% must match stored 3D folded geometry <= 0.010 mm");

    expect(box.operations.size() == opsBefore && std::abs(box.findBendById(2)->computedAllowanceMm - baBefore) < 1e-9,
           "Fold Sim must not mutate SheetMetalPart");

    std::cout << "[PASS] GB-SM-14 Tri-View Inline Edit (" << edRes.totalRecomputeMs
              << " ms, BA=" << edRes.updatedAllowanceMm << " mm) & Fold Sim 0/65/100%\n";
}

void testGbSmNeg01FlatSelfIntersection() {
    const ShopRuleSpec rule = defaultRule();
    // U-shaped base plate with a 50.0 mm wide open slot (x in [35..85], y in [30..100])
    // Two opposing inner edges at x=35 (outward +X) and x=85 (outward -X), both length 70 mm!
    SheetMetalPart part;
    part.id = 1;
    part.name = QStringLiteral("SelfIntersectU");
    part.activeRule = rule;
    BaseFlangeSpec bf;
    bf.isOpenContour = false;
    bf.closedLoops2D = {{
        {0.0, 0.0}, {120.0, 0.0}, {120.0, 100.0}, {85.0, 100.0},
        {85.0, 30.0}, {35.0, 30.0}, {35.0, 100.0}, {0.0, 100.0}
    }};
    SheetOpRecord op;
    op.id = 1;
    op.kind = SheetOpKind::BaseFlange;
    op.baseFlange = bf;
    part.operations.push_back(op);
    QString err;
    expect(part.rebuild(&err), "Build U-shaped base for GB-SM-NEG-01");

    // Edges of CCW polygon:
    // 0: (0,0)->(120,0), 1: (120,0)->(120,100), 2: (120,100)->(85,100),
    // 3: (85,100)->(85,30) [outward -X into 50mm gap!],
    // 4: (85,30)->(35,30),
    // 5: (35,30)->(35,100) [outward +X into 50mm gap!]
    EdgeFlangeSpec ef;
    ef.parentFlangeId = 0;
    ef.edgeIndices = {3, 5}; // Two 60.0 mm flanges facing each other across the 50.0 mm gap!
    ef.angleDeg = 90.0;
    ef.lengthMm = 60.0;
    ef.flangePosition = FlangePosition::MaterialInside;
    ef.autoMiter = false;
    const EdgeFlangeResult r = EdgeFlangeBuilder::apply(part, ef, nullptr, 2);
    expect(r.valid, "GB-SM-NEG-01 3D folded part is valid (parallel walls 50mm apart)");

    const PressBrakeDfmReport dfm = PressBrakeDfmEngine::analyze(part);
    expect(!dfm.allClear && dfm.hasBlockingError, "GB-SM-NEG-01 must flag blocking DFM error");
    expect(dfm.hasCode(QStringLiteral("ERR_FLAT_SELF_INTERSECTION")),
           "GB-SM-NEG-01 must report ERR_FLAT_SELF_INTERSECTION");
    double overlapArea = 0.0;
    for (const auto& v : dfm.violations) {
        if (v.code == QStringLiteral("ERR_FLAT_SELF_INTERSECTION")) {
            overlapArea = std::max(overlapArea, v.actualValueMm);
        }
    }
    expect(overlapArea > 100.0, "GB-SM-NEG-01 flat overlap area must exceed 100 mm^2");
    std::cout << "[PASS] GB-SM-NEG-01 Flat Self-Intersection detected (overlap=" << overlapArea << " mm^2)\n";
}

void testGbSmNeg02MinFlangeVDie() {
    const ShopRuleSpec rule = defaultRule(); // T=2, R=2, V=16 -> L_min = max(10.0, 11.2) = 11.20 mm

    // Case A: Short flange 8.00 mm -> MUST FAIL WARN_MIN_FLANGE_VDIE
    SheetMetalPart shortPart = makeRectBase(100.0, 60.0, rule);
    EdgeFlangeSpec efShort;
    efShort.parentFlangeId = 0;
    efShort.edgeIndices = {1};
    efShort.angleDeg = 90.0;
    efShort.lengthMm = 8.00;
    efShort.flangePosition = FlangePosition::MaterialInside;
    expect(EdgeFlangeBuilder::apply(shortPart, efShort, nullptr, 2).valid, "Build 8mm short flange");

    const PressBrakeDfmReport repShort = PressBrakeDfmEngine::analyze(shortPart);
    expect(!repShort.allClear && repShort.hasCode(QStringLiteral("WARN_MIN_FLANGE_VDIE")),
           "GB-SM-NEG-02 8.00 mm flange must trigger WARN_MIN_FLANGE_VDIE");
    bool matchedReq = false;
    for (const auto& v : repShort.violations) {
        if (v.code == QStringLiteral("WARN_MIN_FLANGE_VDIE")) {
            expectNear(v.actualValueMm, 8.00, 0.05, "WARN_MIN_FLANGE_VDIE actual = 8.00 mm");
            expectNear(v.requiredValueMm, 11.20, 0.05, "WARN_MIN_FLANGE_VDIE required = 11.20 mm");
            matchedReq = true;
        }
    }
    expect(matchedReq, "WARN_MIN_FLANGE_VDIE violation values verified");

    // Case B: Positive boundary 11.30 mm -> MUST PASS (0 warnings)
    SheetMetalPart okPart = makeRectBase(100.0, 60.0, rule);
    EdgeFlangeSpec efOk = efShort;
    efOk.lengthMm = 11.30;
    expect(EdgeFlangeBuilder::apply(okPart, efOk, nullptr, 2).valid, "Build 11.30 mm flange");
    const PressBrakeDfmReport repOk = PressBrakeDfmEngine::analyze(okPart);
    expect(repOk.allClear && !repOk.hasCode(QStringLiteral("WARN_MIN_FLANGE_VDIE")),
           "GB-SM-NEG-02 11.30 mm flange must pass with 0 warnings");

    std::cout << "[PASS] GB-SM-NEG-02 Min Flange V-Die (8.00 FAIL / 11.30 PASS vs 11.20 mm)\n";
}

void testGbSmNeg03HoleAndSlotToBend() {
    const ShopRuleSpec rule = defaultRule(); // T=2, R=2 -> Hole min = 7.00 mm, Slot min = 10.00 mm
    // Base 100x60, Edge Flange on edge 1 (x=100, MatIn setback=4.0 -> bend tangent at x = 96.0 mm!)
    auto buildBracket = [&]() {
        SheetMetalPart p = makeRectBase(100.0, 60.0, rule);
        EdgeFlangeSpec ef;
        ef.parentFlangeId = 0;
        ef.edgeIndices = {1};
        ef.angleDeg = 90.0;
        ef.lengthMm = 30.0;
        ef.flangePosition = FlangePosition::MaterialInside;
        expect(EdgeFlangeBuilder::apply(p, ef, nullptr, 2).valid, "Build L-bracket for hole/slot DFM");
        return p;
    };

    // (a) Circle Ø10 (radius 5.0) at edge distance 5.20 mm from x=96.0 -> center X = 96.0 - 5.20 - 5.0 = 85.80 mm
    {
        SheetMetalPart p = buildBracket();
        CutOpening2D hole;
        hole.id = 101;
        hole.kind = CutOpeningKind::Circle;
        hole.center = {85.80, 30.0};
        hole.radiusMm = 5.0;
        p.flangeTree[0].openings2D.push_back(hole);

        const PressBrakeDfmReport rep = PressBrakeDfmEngine::analyze(p);
        expect(!rep.allClear && rep.hasCode(QStringLiteral("WARN_HOLE_TO_BEND")),
               "GB-SM-NEG-03(a) Hole at d=5.20 mm must trigger WARN_HOLE_TO_BEND");
        for (const auto& v : rep.violations) {
            if (v.code == QStringLiteral("WARN_HOLE_TO_BEND")) {
                expectNear(v.actualValueMm, 5.20, 0.05, "Hole distance = 5.20 mm");
                expectNear(v.requiredValueMm, 7.00, 0.05, "Hole required = 7.00 mm");
            }
        }
    }

    // (b) Slot 20x6 parallel to bend (vertical along Y, width 6 along X -> halfW=3) at edge d=8.50 mm
    //     -> center X = 96.0 - 8.50 - 3.0 = 84.50 mm, box X in [81.50..87.50], Y in [20..40]
    {
        SheetMetalPart p = buildBracket();
        CutOpening2D slot;
        slot.id = 102;
        slot.kind = CutOpeningKind::Slot;
        slot.center = {84.50, 30.0};
        slot.lengthMm = 20.0;
        slot.widthMm = 6.0;
        slot.contourCW = {{81.50, 20.0}, {81.50, 40.0}, {87.50, 40.0}, {87.50, 20.0}};
        p.flangeTree[0].openings2D.push_back(slot);

        const PressBrakeDfmReport rep = PressBrakeDfmEngine::analyze(p);
        expect(!rep.allClear && rep.hasCode(QStringLiteral("WARN_SLOT_TO_BEND")),
               "GB-SM-NEG-03(b) Slot at d=8.50 mm must trigger WARN_SLOT_TO_BEND");
        for (const auto& v : rep.violations) {
            if (v.code == QStringLiteral("WARN_SLOT_TO_BEND")) {
                expectNear(v.actualValueMm, 8.50, 0.05, "Slot distance = 8.50 mm");
                expectNear(v.requiredValueMm, 10.00, 0.05, "Slot required = 10.00 mm");
            }
        }
    }

    // (c) Circle Ø10 at edge distance 7.20 mm -> center X = 96.0 - 7.20 - 5.0 = 83.80 mm -> MUST PASS!
    {
        SheetMetalPart p = buildBracket();
        CutOpening2D hole;
        hole.id = 103;
        hole.kind = CutOpeningKind::Circle;
        hole.center = {83.80, 30.0};
        hole.radiusMm = 5.0;
        p.flangeTree[0].openings2D.push_back(hole);

        const PressBrakeDfmReport rep = PressBrakeDfmEngine::analyze(p);
        expect(rep.allClear && !rep.hasCode(QStringLiteral("WARN_HOLE_TO_BEND")),
               "GB-SM-NEG-03(c) Hole at d=7.20 mm must pass with 0 warnings");
    }

    std::cout << "[PASS] GB-SM-NEG-03 Hole-to-Bend (5.20 FAIL / 7.20 PASS) & Slot-to-Bend (8.50 FAIL)\n";
}

void testGbSmNeg04MissingRelief() {
    const ShopRuleSpec rule = defaultRule(); // T=2, R=2 -> required relief depth = T + R = 4.00 mm

    // Case A: Partial narrowed flange with forced shallow relief 1.50 mm < 4.00 mm -> MUST FAIL
    {
        SheetMetalPart p = makeRectBase(100.0, 80.0, rule);
        EdgeFlangeSpec ef;
        ef.parentFlangeId = 0;
        ef.edgeIndices = {1};
        ef.angleDeg = 90.0;
        ef.lengthMm = 30.0;
        ef.flangePosition = FlangePosition::MaterialInside;
        ef.autoReliefEnabled = true;
        ef.forcedReliefDepthMm = 1.50;
        ef.profileEdits = {{1, 15.0, 15.0, 0.0, 0.0}};
        expect(EdgeFlangeBuilder::apply(p, ef, nullptr, 2).valid, "Build partial flange with shallow 1.5mm relief");

        const PressBrakeDfmReport rep = PressBrakeDfmEngine::analyze(p);
        expect(!rep.allClear && rep.hasCode(QStringLiteral("WARN_MISSING_RELIEF")),
               "GB-SM-NEG-04 shallow 1.50 mm relief must trigger WARN_MISSING_RELIEF");
        for (const auto& v : rep.violations) {
            if (v.code == QStringLiteral("WARN_MISSING_RELIEF")) {
                expectNear(v.actualValueMm, 1.50, 0.05, "Shallow relief actual = 1.50 mm");
                expectNear(v.requiredValueMm, 4.00, 0.05, "Relief required = T+R = 4.00 mm");
            }
        }
    }

    // Case B: Auto-Relief disabled completely on partial flange -> MUST FAIL
    {
        SheetMetalPart p = makeRectBase(100.0, 80.0, rule);
        EdgeFlangeSpec ef;
        ef.parentFlangeId = 0;
        ef.edgeIndices = {1};
        ef.angleDeg = 90.0;
        ef.lengthMm = 30.0;
        ef.flangePosition = FlangePosition::MaterialInside;
        ef.autoReliefEnabled = false;
        ef.profileEdits = {{1, 15.0, 15.0, 0.0, 0.0}};
        expect(EdgeFlangeBuilder::apply(p, ef, nullptr, 2).valid, "Build partial flange with Auto-Relief OFF");

        const PressBrakeDfmReport rep = PressBrakeDfmEngine::analyze(p);
        expect(!rep.allClear && rep.hasCode(QStringLiteral("WARN_MISSING_RELIEF")),
               "GB-SM-NEG-04 Auto-Relief OFF must trigger WARN_MISSING_RELIEF");
    }

    // Case C: Standard Auto-Relief enabled (>= T+R = 4.0 mm) -> MUST PASS
    {
        SheetMetalPart p = makeRectBase(100.0, 80.0, rule);
        EdgeFlangeSpec ef;
        ef.parentFlangeId = 0;
        ef.edgeIndices = {1};
        ef.angleDeg = 90.0;
        ef.lengthMm = 30.0;
        ef.flangePosition = FlangePosition::MaterialInside;
        ef.autoReliefEnabled = true;
        ef.profileEdits = {{1, 15.0, 15.0, 0.0, 0.0}};
        expect(EdgeFlangeBuilder::apply(p, ef, nullptr, 2).valid, "Build partial flange with proper Auto-Relief");

        const PressBrakeDfmReport rep = PressBrakeDfmEngine::analyze(p);
        expect(rep.allClear && !rep.hasCode(QStringLiteral("WARN_MISSING_RELIEF")),
               "GB-SM-NEG-04 proper relief >= 4.0 mm must pass");
    }

    std::cout << "[PASS] GB-SM-NEG-04 Missing/Shallow Relief (1.50 FAIL / OFF FAIL / >=4.00 PASS)\n";
}

void testGbSmNeg07PunchCollisionStraightVsGooseneck() {
    const ShopRuleSpec rule = defaultRule(); // T=2.0, R=2.0
    // Deep narrow C-channel: Base Web W = 25.0 mm (along X), depth 100.0 mm (along Y),
    // Tall Wall H = 60.0 mm on edge 3 (x=0, Up 90 deg, Seq #1),
    // Inward Return lip = 20.0 mm on edge 1 (x=25, Up 90 deg, Seq #2 — last bend!)
    SheetMetalPart cChan = makeRectBase(25.0, 100.0, rule);

    EdgeFlangeSpec efWall;
    efWall.parentFlangeId = 0;
    efWall.edgeIndices = {3}; // Left edge (x = 0)
    efWall.angleDeg = 90.0;
    efWall.lengthMm = 60.0;
    efWall.flangePosition = FlangePosition::MaterialInside;
    expect(EdgeFlangeBuilder::apply(cChan, efWall, nullptr, 2).valid, "Build C-channel H=60 mm wall (Seq #1)");

    EdgeFlangeSpec efRet;
    efRet.parentFlangeId = 0;
    efRet.edgeIndices = {1}; // Right edge (x = 25)
    efRet.angleDeg = 90.0;
    efRet.lengthMm = 20.0;
    efRet.flangePosition = FlangePosition::MaterialInside;
    expect(EdgeFlangeBuilder::apply(cChan, efRet, nullptr, 3).valid, "Build C-channel Return=20 mm lip (Seq #2)");

    // Run Straight Punch check -> MUST detect WARN_PUNCH_COLLISION with minClearanceMm < 0
    const FoldSimCollisionReport straightRep =
        FoldSimulationEngine::checkSequentialPunchCollisions(cChan, PunchProfileType::Straight);
    expect(straightRep.valid && straightRep.advisoryOnly, "Straight Punch report valid & advisoryOnly=true");
    expect(straightRep.advisoryLabel == QStringLiteral("Advisory Pre-Check"), "Advisory Pre-Check label present");
    expect(straightRep.hasCollision, "GB-SM-NEG-07 Straight Punch MUST collide on W=25 H=60 Return=20 C-channel");
    expect(straightRep.warningCode == QStringLiteral("WARN_PUNCH_COLLISION"),
           "GB-SM-NEG-07 Straight Punch must emit WARN_PUNCH_COLLISION");
    expect(straightRep.globalMinClearanceMm < 0.0, "GB-SM-NEG-07 Straight Punch minClearanceMm < 0.0 mm");

    // Switch to Gooseneck Punch -> MUST clear with positive clearance!
    const FoldSimCollisionReport gooseRep =
        FoldSimulationEngine::checkSequentialPunchCollisions(cChan, PunchProfileType::Gooseneck);
    expect(gooseRep.valid && gooseRep.advisoryOnly, "Gooseneck Punch report valid & advisoryOnly=true");
    expect(!gooseRep.hasCollision && gooseRep.globalMinClearanceMm > 0.0,
           "GB-SM-NEG-07 Gooseneck Punch MUST report positive safe clearance");

    std::cout << "[PASS] GB-SM-NEG-07 Punch Collision (Straight=" << straightRep.globalMinClearanceMm
              << " mm FAIL vs Gooseneck=+" << gooseRep.globalMinClearanceMm << " mm SAFE, Advisory Pre-Check)\n";
}

} // namespace

int main(int argc, char** argv) {
    const bool onlyDfm = (argc > 1 && std::strcmp(argv[1], "--dfm") == 0);
    const bool onlySim = (argc > 1 && std::strcmp(argv[1], "--sim") == 0);
    if (!onlyDfm) {
        testGbSm14InlineEditAndFoldSim();
        testGbSmNeg07PunchCollisionStraightVsGooseneck();
    }
    if (!onlySim) {
        testGbSmNeg01FlatSelfIntersection();
        testGbSmNeg02MinFlangeVDie();
        testGbSmNeg03HoleAndSlotToBend();
        testGbSmNeg04MissingRelief();
    }
    std::cout << "[ALL PASS] SheetMetalDfmAndFoldSimTest (SM-S4)\n";
    return 0;
}
