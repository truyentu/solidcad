// tests/Unit/test_sm_s3_tab_slot.cpp
// SM-S3 Headless TDD Suite: GB-SM-11 (Unified Tab & Slot: Sheet<->Tube RHS 60x40x3 & Sheet<->Sheet,
// 3 Equal Spacing tabs 15x3mm, slots 15.200x2.200 +/- 0.050mm synced to TubeSlotCutSpec, clearance >= 0.095mm).
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/SheetMetalCore/SheetTabAndSlotBridge.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>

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

void testGbSm11SheetToRhsTubeTabAndSlot() {
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));

    // Build RHS 60 x 40 x 3.0 mm tube along X from (0,0,0) to (200,0,0), top face at z = +20.0 mm
    TubeCore::TubeFrameAssembly tubeAsm;
    TubeCore::CutWeldMemberSpec rhs;
    rhs.name = QStringLiteral("ChassisRail_RHS60x40");
    rhs.startPoint = Eigen::Vector3d(0.0, 0.0, 0.0);
    rhs.endPoint = Eigen::Vector3d(200.0, 0.0, 0.0);
    rhs.sectionProfile = TubeCore::TubeSectionProfile::RectangularRhs;
    rhs.sectionWidthMm = 60.0;
    rhs.sectionHeightMm = 40.0;
    rhs.wallThicknessMm = 3.0;
    rhs.outerDiameterMm = 40.0;
    QString err;
    const int rhsId = tubeAsm.addCutWeldMember(rhs, &err);
    expect(rhsId > 0, "RHS 60x40x3 tube created");
    expect(BRepCheck_Analyzer(tubeAsm.member(rhsId)->activeShape()).IsValid(), "RHS BRepCheck PASS");

    // Build vertical Sheet Metal flange (T=2.0 mm, X in [20, 180], Z in [20, 80], centered on Y=0: Y in [-1, +1])
    // Bottom edge (edge 0: (20,0)->(180,0) in hostPlane) sits flush on RHS top face (z = +20.0 mm)!
    SheetMetalPart sheet;
    sheet.id = 1;
    sheet.name = QStringLiteral("RhsGussetPlate");
    sheet.activeRule = rule;
    BaseFlangeSpec bf;
    bf.isOpenContour = false;
    bf.hostPlane = Geometry::Plane(Geometry::Point3(0.0, -1.0, 20.0),
                                   Geometry::Vector3(0.0, 1.0, 0.0),
                                   Geometry::Vector3(1.0, 0.0, 0.0));
    // In this plane: xAxis=(1,0,0)=+X, normal=(0,1,0)=+Y, yAxis=normal x xAxis=(0,0,-1)=-Z!
    // So v in [-60, 0] puts the plate at Z in [+20, +80], with bottom edge at v=0 (Z=20) pointing toward +v (-Z into RHS)!
    bf.closedLoops2D = {{{20.0, -60.0}, {180.0, -60.0}, {180.0, 0.0}, {20.0, 0.0}}};
    SheetOpRecord op;
    op.id = 1;
    op.kind = SheetOpKind::BaseFlange;
    op.baseFlange = bf;
    sheet.operations.push_back(op);
    expect(sheet.rebuild(&err), "Vertical sheet plate rebuild");

    SheetTabAndSlotSpec ts;
    ts.tabFlangeId = 0;
    ts.tabEdgeIndex = 2; // Edge at v=0: (180,0)->(20,0) flush on RHS top wall z=20!
    ts.spacingMode = TabSpacingMode::EqualSpacing;
    ts.instanceCount = 3;
    ts.startOffsetMm = 20.0;
    ts.endOffsetMm = 20.0;
    ts.tabLengthMm = 15.0;
    ts.tabHeightMm = 3.0;
    ts.slotClearanceMm = 0.10;

    const SheetTabAndSlotResult res = SheetTabAndSlotBridge::applySheetToTube(sheet, tubeAsm, rhsId, ts, 2);
    expect(res.valid, "GB-SM-11 Sheet<->RHS Tab & Slot valid");
    expect(res.createdTabCount == 3, "GB-SM-11 created exactly 3 tabs");
    expect(res.addedTubeSlotCutIds.size() == 3U && tubeAsm.slotCuts().size() == 3U,
           "GB-SM-11 synced 3 TubeSlotCutSpec entries to TubeFrameAssembly");
    expect(BRepCheck_Analyzer(res.tabbedSheetShape).IsValid(), "GB-SM-11 tabbed sheet BRepCheck PASS");
    expect(BRepCheck_Analyzer(res.slottedReceiverShape).IsValid(), "GB-SM-11 slotted RHS BRepCheck PASS");

    expectNear(res.measuredTabLengthMm, 15.000, 0.010, "GB-SM-11 Tab Length = 15.000 mm");
    expectNear(res.measuredTabHeightMm, 3.000, 0.010, "GB-SM-11 Tab Height = 3.000 mm");
    expectNear(res.measuredSlotLengthMm, 15.200, 0.050, "GB-SM-11 RHS Slot Length = 15.200 +/- 0.050 mm");
    expectNear(res.measuredSlotWidthMm, 2.200, 0.050, "GB-SM-11 RHS Slot Width = 2.200 +/- 0.050 mm");
    expect(res.minClearanceMm >= 0.095, "GB-SM-11 zero interference clearance >= 0.095 mm");
    expect(sheet.flangeTree[0].tabs2D.size() == 3U, "GB-SM-11 recorded 3 2D flat tabs for DXF");

    std::cout << "[PASS] GB-SM-11 Sheet<->Tube RHS 60x40x3 Tab & Slot (3x 15.200x2.200 mm, TubeSlotCutSpec)\n";
}

void testSheetToSheetTabAndSlotAndSkipInstance() {
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));
    // Receiver horizontal plate: X in [0, 160], Y in [-40, 40], Z in [0, 2]
    SheetMetalPart receiver;
    receiver.id = 2;
    receiver.activeRule = rule;
    BaseFlangeSpec rbf;
    rbf.closedLoops2D = {{{0.0, -40.0}, {160.0, -40.0}, {160.0, 40.0}, {0.0, 40.0}}};
    rbf.hostPlane = Geometry::Plane();
    SheetOpRecord rop;
    rop.id = 1; rop.kind = SheetOpKind::BaseFlange; rop.baseFlange = rbf;
    receiver.operations.push_back(rop);
    QString err;
    expect(receiver.rebuild(&err), "Receiver sheet built");

    // Vertical tab plate sitting on top of receiver (Z in [2, 62], Y in [-1, 1], X in [10, 150])
    SheetMetalPart tabPart;
    tabPart.id = 1;
    tabPart.activeRule = rule;
    BaseFlangeSpec tbf;
    tbf.hostPlane = Geometry::Plane(Geometry::Point3(0.0, -1.0, 2.0),
                                    Geometry::Vector3(0.0, 1.0, 0.0),
                                    Geometry::Vector3(1.0, 0.0, 0.0));
    tbf.closedLoops2D = {{{10.0, -60.0}, {150.0, -60.0}, {150.0, 0.0}, {10.0, 0.0}}};
    SheetOpRecord top;
    top.id = 1; top.kind = SheetOpKind::BaseFlange; top.baseFlange = tbf;
    tabPart.operations.push_back(top);
    expect(tabPart.rebuild(&err), "Tab sheet built");

    SheetTabAndSlotSpec ts;
    ts.tabFlangeId = 0;
    ts.tabEdgeIndex = 2;
    ts.instanceCount = 3;
    ts.skipInstances = {2}; // Skip middle instance -> 2 tabs & 2 slots
    ts.startOffsetMm = 15.0;
    ts.endOffsetMm = 15.0;
    ts.tabLengthMm = 15.0;
    ts.tabHeightMm = 2.0;
    ts.slotClearanceMm = 0.10;

    const SheetTabAndSlotResult res = SheetTabAndSlotBridge::applySheetToSheet(tabPart, receiver, 0, ts, 2);
    expect(res.valid && res.createdTabCount == 2, "Sheet<->Sheet Tab & Slot with skip instance #2 -> 2 tabs");
    expect(BRepCheck_Analyzer(res.tabbedSheetShape).IsValid(), "Sheet<->Sheet tabbed valid");
    expect(BRepCheck_Analyzer(res.slottedReceiverShape).IsValid(), "Sheet<->Sheet slotted receiver valid");
    expect(receiver.flangeTree[0].openings2D.size() == 2U, "Receiver sheet recorded 2 slot openings for Flat DXF");
    expectNear(res.measuredSlotLengthMm, 15.200, 0.050, "Sheet<->Sheet slot length = 15.200 mm");
    expectNear(res.measuredSlotWidthMm, 2.200, 0.050, "Sheet<->Sheet slot width = 2.200 mm");

    std::cout << "[PASS] Sheet<->Sheet Tab & Slot + Skip Instance + Receiver Flat Openings\n";
}

} // namespace

int main() {
    testGbSm11SheetToRhsTubeTabAndSlot();
    testSheetToSheetTabAndSlotAndSkipInstance();
    std::cout << "[ALL PASS] SheetMetalTabSlotTest (SM-S3)\n";
    return 0;
}
