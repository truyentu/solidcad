// tests/Unit/test_tube_bent_vs_cutweld_and_clr.cpp
// Spec 10 §4.1 & §5.3 Headless TDD Gate: Dual Tube Semantics (DEC-SC-004), CLR Die Catalog & Min Clamp Validation
#include "../Support/RequireAssertions.h"

#include <TubeCAD/TubeCore/TubeDieCatalog.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>

#include <BRepCheck_Analyzer.hxx>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

using namespace TubeCAD::TubeCore;

namespace {

void testDieCatalog()
{
    TubeDieCatalog catalog;
    assert(catalog.count() >= 6);

    const auto die38 = catalog.findById(QStringLiteral("die_38x2_5"));
    assert(die38.has_value());
    assert(std::abs(die38->outerDiameterMm - 38.1) < 1e-6);
    assert(std::abs(die38->wallThicknessMm - 2.5) < 1e-6);
    assert(std::abs(die38->clrMm - 114.0) < 1e-6);
    assert(std::abs(die38->minClampLengthMm - 65.0) < 1e-6);

    const auto die48 = catalog.findById(QStringLiteral("die_48_3x3"));
    assert(die48.has_value());
    assert(std::abs(die48->outerDiameterMm - 48.3) < 1e-6);
    assert(std::abs(die48->wallThicknessMm - 3.0) < 1e-6);
    assert(std::abs(die48->clrMm - 145.0) < 1e-6);
    assert(std::abs(die48->minClampLengthMm - 75.0) < 1e-6);

    const auto matched = catalog.findMatching(38.0, 2.5, 0.35);
    assert(matched.has_value());
    assert(matched->id == QStringLiteral("die_38x2_5"));

    BendingDieSpec custom;
    custom.id = QStringLiteral("die_custom_42x2");
    custom.name = QStringLiteral("Custom 42x2 CLR 126");
    custom.outerDiameterMm = 42.0;
    custom.wallThicknessMm = 2.0;
    custom.clrMm = 126.0;
    custom.minClampLengthMm = 68.0;
    assert(catalog.addOrUpdateDie(custom));
    assert(catalog.findById(QStringLiteral("die_custom_42x2")).has_value());

    BendingDieSpec invalid = custom;
    invalid.id = QStringLiteral("die_invalid");
    invalid.clrMm = 15.0; // <= OD / 2
    assert(!catalog.addOrUpdateDie(invalid));

    std::cout << "[PASS] Test 1: TubeDieCatalog presets, lookup & validation\n";
}

void testMinClampViolationSegment2Gate()
{
    // Spec 10 §5.3 Gate: 3-bend BentTube (OD 38.1x2.5, CLR 114, minClamp 65)
    // All 3 bends are 90 deg -> setback T = 114 * tan(45 deg) = 114.0 mm.
    // Leg 0: 300 -> L0 = 300 - 114 = 186.0 mm (>= 65)
    // Leg 1: 400 -> L1 = 400 - 228 = 172.0 mm (>= 65)
    // Leg 2: 268 -> L2 = 268 - 228 =  40.0 mm (<  65)  <-- Segment #2 violation!
    // Leg 3: 300 -> L3 = 300 - 114 = 186.0 mm (>= 65)
    BentTubeSpec spec;
    spec.name = QStringLiteral("MinClampGateTube");
    spec.role = TubeRole::MainHoop;
    spec.dieId = QStringLiteral("die_38x2_5");
    spec.outerDiameterMm = 38.1;
    spec.wallThicknessMm = 2.5;
    spec.clrMm = 114.0;
    spec.minClampLengthMm = 65.0;
    spec.maxBendAngleDeg = 180.0;
    spec.piPoints = {
        Eigen::Vector3d(0.0, 0.0, 0.0),
        Eigen::Vector3d(0.0, 0.0, 300.0),
        Eigen::Vector3d(400.0, 0.0, 300.0),
        Eigen::Vector3d(400.0, 0.0, 32.0),
        Eigen::Vector3d(700.0, 0.0, 32.0)
    };

    const BentTubeValidationReport report = BentTubeValidator::validate(spec);
    assert(report.valid);
    assert(report.hasClampViolation);
    assert(report.errorCode == QStringLiteral("ERR_MIN_CLAMP_VIOLATION"));
    assert(report.straightSegments.size() == 4);
    assert(report.bendArcs.size() == 3);
    assert(std::abs(report.straightSegments[2].lengthMm - 40.0) < 1e-6);
    assert(report.straightSegments[2].isClampViolation);
    assert(!report.straightSegments[0].isClampViolation);
    assert(!report.straightSegments[1].isClampViolation);
    assert(!report.straightSegments[3].isClampViolation);

    const bool hasSeg2 = std::find(
        report.violatingSegmentIndices.begin(),
        report.violatingSegmentIndices.end(),
        2) != report.violatingSegmentIndices.end();
    assert(hasSeg2);
    assert(report.violatingSegmentIndices.size() == 1);

    // Must STILL build a valid hollow preview solid per Spec 10 §4.1!
    TopoDS_Shape previewSolid;
    QString err;
    const bool built = TubeSolidBuilder::buildBentTubeHollowSolid(spec, report, previewSolid, err);
    assert(built);
    assert(!previewSolid.IsNull());
    assert(BRepCheck_Analyzer(previewSolid).IsValid() == Standard_True);

    const double rOut = 0.5 * spec.outerDiameterMm;
    const double rIn = rOut - spec.wallThicknessMm;
    const double expectedVol = M_PI * (rOut * rOut - rIn * rIn) * report.totalDevelopedLengthMm;
    const double actualVol = TubeSolidBuilder::computeSolidVolumeMm3(previewSolid);
    const double relErr = std::abs(actualVol - expectedVol) / expectedVol;
    assert(relErr < 0.01);

    std::cout << "[PASS] Test 2 (Spec 10 §5.3 Gate): ERR_MIN_CLAMP_VIOLATION on segment #2"
              << " (L2=" << report.straightSegments[2].lengthMm
              << " mm < 65 mm, preview BRepCheck=VALID, volRelErr=" << relErr << ")\n";
}

void testValid3Bend3DMainHoopAndYbc()
{
    // 3-bend 3D tube (OD 48.3x3.0, CLR 145, minClamp 75), all L_i >= 100 mm.
    // Bend 0: Z -> X (90 deg, normal +Y)
    // Bend 1: X -> -Z (90 deg, normal +Y, rotation B = 0 deg)
    // Bend 2: -Z -> +Y (90 deg, normal +X, rotation B = +90 or -90 deg)
    BentTubeSpec spec;
    spec.name = QStringLiteral("Valid3DMainHoop");
    spec.role = TubeRole::MainHoop;
    spec.dieId = QStringLiteral("die_48_3x3");
    spec.outerDiameterMm = 48.3;
    spec.wallThicknessMm = 3.0;
    spec.clrMm = 145.0;
    spec.minClampLengthMm = 75.0;
    spec.maxBendAngleDeg = 180.0;
    spec.piPoints = {
        Eigen::Vector3d(0.0, 0.0, 0.0),
        Eigen::Vector3d(0.0, 0.0, 400.0),
        Eigen::Vector3d(500.0, 0.0, 400.0),
        Eigen::Vector3d(500.0, 0.0, 0.0),
        Eigen::Vector3d(500.0, 400.0, 0.0)
    };

    const BentTubeValidationReport report = BentTubeValidator::validate(spec);
    assert(report.valid);
    assert(!report.hasClampViolation);
    assert(report.errorCode.isEmpty());
    assert(report.ybcTable.size() == 3);

    // Check exact LRA / YBC values
    // T = 145.0 mm at each 90-deg bend:
    // L0 = 400 - 145 = 255, L1 = 500 - 290 = 210, L2 = 400 - 290 = 110, L3 = 400 - 145 = 255
    assert(std::abs(report.ybcTable[0].feedY_mm - 255.0) < 1e-6);
    assert(std::abs(report.ybcTable[0].bendC_deg - 90.0) < 1e-6);
    assert(std::abs(report.ybcTable[0].rotateB_deg - 0.0) < 1e-6);

    assert(std::abs(report.ybcTable[1].feedY_mm - 210.0) < 1e-6);
    assert(std::abs(report.ybcTable[1].bendC_deg - 90.0) < 1e-6);
    assert(std::abs(report.ybcTable[1].rotateB_deg - 0.0) < 1e-6);

    assert(std::abs(report.ybcTable[2].feedY_mm - 110.0) < 1e-6);
    assert(std::abs(report.ybcTable[2].bendC_deg - 90.0) < 1e-6);
    assert(std::abs(std::abs(report.ybcTable[2].rotateB_deg) - 90.0) < 1e-6);

    const double expectedDevLen = 255.0 + 210.0 + 110.0 + 255.0 + 3.0 * (145.0 * 0.5 * M_PI);
    assert(std::abs(report.totalDevelopedLengthMm - expectedDevLen) < 1e-6);

    TopoDS_Shape solid;
    QString err;
    assert(TubeSolidBuilder::buildBentTubeHollowSolid(spec, report, solid, err));
    assert(BRepCheck_Analyzer(solid).IsValid() == Standard_True);

    const double rOut = 0.5 * spec.outerDiameterMm;
    const double rIn = rOut - spec.wallThicknessMm;
    const double expectedVol = M_PI * (rOut * rOut - rIn * rIn) * report.totalDevelopedLengthMm;
    const double actualVol = TubeSolidBuilder::computeSolidVolumeMm3(solid);
    const double relErr = std::abs(actualVol - expectedVol) / expectedVol;
    assert(relErr < 0.01);

    std::cout << "[PASS] Test 3: Valid 3-bend 3D MainHoop YBC & BRep hollow volume"
              << " (devLen=" << report.totalDevelopedLengthMm
              << " mm, volRelErr=" << relErr << ")\n";
}

void testBendOverlapAndMaxAngleRejection()
{
    // Overlap: CLR = 145, two 90-deg bends separated by 200 mm < 2*145 = 290 mm -> L1 = -90 < 0!
    BentTubeSpec overlapSpec;
    overlapSpec.name = QStringLiteral("OverlapTube");
    overlapSpec.outerDiameterMm = 48.3;
    overlapSpec.wallThicknessMm = 3.0;
    overlapSpec.clrMm = 145.0;
    overlapSpec.minClampLengthMm = 75.0;
    overlapSpec.piPoints = {
        Eigen::Vector3d(0.0, 0.0, 0.0),
        Eigen::Vector3d(0.0, 0.0, 300.0),
        Eigen::Vector3d(200.0, 0.0, 300.0),
        Eigen::Vector3d(200.0, 0.0, 0.0)
    };

    const BentTubeValidationReport overlapReport = BentTubeValidator::validate(overlapSpec);
    assert(!overlapReport.valid);
    assert(overlapReport.errorCode == QStringLiteral("ERR_BEND_OVERLAP"));
    assert(!overlapReport.violatingSegmentIndices.empty());
    assert(overlapReport.violatingSegmentIndices.front() == 1);

    // Max bend angle exceeded (> 120 deg when limit = 120 deg)
    BentTubeSpec maxAngSpec;
    maxAngSpec.name = QStringLiteral("TooSharpBend");
    maxAngSpec.outerDiameterMm = 38.1;
    maxAngSpec.wallThicknessMm = 2.5;
    maxAngSpec.clrMm = 114.0;
    maxAngSpec.maxBendAngleDeg = 120.0;
    maxAngSpec.piPoints = {
        Eigen::Vector3d(0.0, 0.0, 0.0),
        Eigen::Vector3d(500.0, 0.0, 0.0),
        Eigen::Vector3d(100.0, 100.0, 0.0) // bend angle ~ 166 deg > 120 deg
    };
    const BentTubeValidationReport maxAngReport = BentTubeValidator::validate(maxAngSpec);
    assert(!maxAngReport.valid);
    assert(maxAngReport.errorCode == QStringLiteral("ERR_MAX_BEND_ANGLE_EXCEEDED"));

    std::cout << "[PASS] Test 4: ERR_BEND_OVERLAP & ERR_MAX_BEND_ANGLE_EXCEEDED rejection\n";
}

void testCutWeldDecSc004Invariant()
{
    TubeFrameAssembly assembly;

    BentTubeSpec bentSpec;
    bentSpec.name = QStringLiteral("MainHoop");
    bentSpec.role = TubeRole::MainHoop;
    bentSpec.outerDiameterMm = 48.3;
    bentSpec.wallThicknessMm = 3.0;
    bentSpec.clrMm = 145.0;
    bentSpec.minClampLengthMm = 75.0;
    bentSpec.piPoints = {
        Eigen::Vector3d(-400.0, 0.0, 0.0),
        Eigen::Vector3d(-400.0, 0.0, 600.0),
        Eigen::Vector3d(400.0, 0.0, 600.0),
        Eigen::Vector3d(400.0, 0.0, 0.0)
    };
    QString err;
    const int bentId = assembly.addBentTube(bentSpec, &err);
    assert(bentId > 0);
    assert(!assembly.ybcTableForMember(bentId).empty());
    assert(assembly.ybcTableForMember(bentId).size() == 2);

    CutWeldMemberSpec strut;
    strut.name = QStringLiteral("CrossBar");
    strut.role = TubeRole::CrossBar;
    strut.startPoint = Eigen::Vector3d(-400.0, 0.0, 300.0);
    strut.endPoint = Eigen::Vector3d(400.0, 0.0, 300.0);
    strut.outerDiameterMm = 38.0;
    strut.wallThicknessMm = 2.5;

    const int cutWeldId = assembly.addCutWeldMember(strut, &err);
    assert(cutWeldId > 0);
    assert(err.isEmpty());

    const TubeFrameMember* cwMember = assembly.member(cutWeldId);
    assert(cwMember != nullptr);
    assert(cwMember->kind == TubeMemberKind::CutWeldMember);
    assert(!cwMember->rawShape.IsNull());
    assert(BRepCheck_Analyzer(cwMember->rawShape).IsValid() == Standard_True);

    // Exact volume check: pi * (R_od^2 - R_id^2) * L
    const double rOut = 19.0;
    const double rIn = 16.5;
    const double length = 800.0;
    const double expectedVol = M_PI * (rOut * rOut - rIn * rIn) * length;
    const double actualVol = TubeSolidBuilder::computeSolidVolumeMm3(cwMember->rawShape);
    const double relErr = std::abs(actualVol - expectedVol) / expectedVol;
    assert(relErr < 1e-5);

    // Strict DEC-SC-004 invariant: CutWeldMember NEVER outputs YBC/LRA records.
    assert(assembly.ybcTableForMember(cutWeldId).empty());

    std::cout << "[PASS] Test 5: CutWeldMember exact hollow volume (relErr=" << relErr
              << ") & DEC-SC-004 empty YBC invariant\n";
}

} // namespace

int main()
{
    testDieCatalog();
    testMinClampViolationSegment2Gate();
    testValid3Bend3DMainHoopAndYbc();
    testBendOverlapAndMaxAngleRejection();
    testCutWeldDecSc004Invariant();

    std::cout << "ALL TubeBentVsCutWeldAndClrTest checks PASSED!\n";
    return 0;
}
