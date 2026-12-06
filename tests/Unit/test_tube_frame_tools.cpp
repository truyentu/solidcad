// tests/Unit/test_tube_frame_tools.cpp
// Headless Interactive Tool Suite for TubeCAD.TubeTools (BentTubeTool, CutWeldTubeTool,
// QuickNotchTool, AutoNotchAllTool) via CommandRegistry + InteractionCoordinator + QUndoStack.
#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include <tube/TubeMemberTools.h>
#include <tube/TubeNotchTools.h>
#include <tube/TubeToolSession.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <gp_Pnt.hxx>

#include <QCoreApplication>
#include <QUndoStack>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace {

using namespace TubeCAD;

Eigen::Vector3d shapeCom(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const gp_Pnt p = props.CentreOfMass();
    return Eigen::Vector3d(p.X(), p.Y(), p.Z());
}

void registerAllTubeTools(
    App::CommandRegistry& reg,
    const std::shared_ptr<App::TubeToolSession>& session)
{
    reg.registerTool([session]() { return std::make_unique<App::BentTubeTool>(session); });
    reg.registerTool([session]() { return std::make_unique<App::CutWeldTubeTool>(session); });
    reg.registerTool([session]() { return std::make_unique<App::QuickNotchTool>(session); });
    reg.registerTool([session]() { return std::make_unique<App::AutoNotchAllTool>(session); });
}

void testBentTubeToolAndMinClamp()
{
    std::cout << "[Test 1] BentTubeTool (3-bend valid + Undo/Redo + Short-Clamp 40mm ERR_MIN_CLAMP_VIOLATION + Overlap block)...\n";
    auto session = std::make_shared<App::TubeToolSession>();
    int assemblyChanges = 0;
    session->onAssemblyChanged = [&assemblyChanges]() { ++assemblyChanges; };

    App::CommandRegistry reg;
    QUndoStack stack;
    registerAllTubeTools(reg, session);
    App::InteractionCoordinator coord(reg, &stack);

    // 1a. Normal valid 3-bend hoop
    assert(coord.activateTool(QStringLiteral("tube.bent_tube")));
    const auto* metrics = dynamic_cast<const App::ITubeToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr);
    assert(metrics->liveMetricSeverity() == App::DiagnosticSeverity::Info);
    assert(metrics->liveMetricText().contains(QStringLiteral("Bendable")));
    assert(session->violationHighlights.empty());
    assert(!coord.lastValidation().hasErrors());

    assert(coord.requestCommit());
    assert(session->assembly.members().size() == 1);
    assert(assemblyChanges == 1);

    const int bentId = session->assembly.members().front().id;
    const auto* member = session->assembly.member(bentId);
    assert(member != nullptr);
    assert(member->kind == TubeCore::TubeMemberKind::BentTube);
    assert(!member->activeShape().IsNull());
    assert(BRepCheck_Analyzer(member->activeShape()).IsValid() == Standard_True);
    const auto ybc = session->assembly.ybcTableForMember(bentId);
    assert(ybc.size() == 3);
    const double volValid = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(member->activeShape());
    assert(volValid > 1e5);

    // Undo removes BentTube, Redo restores it
    assert(coord.undo());
    assert(session->assembly.members().empty());
    assert(coord.redo());
    assert(session->assembly.members().size() == 1);
    assert(session->assembly.member(bentId) != nullptr);
    assert(BRepCheck_Analyzer(session->assembly.member(bentId)->activeShape()).IsValid() == Standard_True);

    // 1b. Short-clamp configuration (40 mm < 65 mm) -> ERR_MIN_CLAMP_VIOLATION + red highlight + still buildable!
    assert(coord.activateTool(QStringLiteral("tube.bent_tube")));
    coord.handlePropertyChanged(QStringLiteral("dieId"), QStringLiteral("die_38x2_5"));
    coord.handlePropertyChanged(QStringLiteral("presetOrPoints"), QStringLiteral("Short-Clamp Test (40mm)"));

    const auto* clampMetrics = dynamic_cast<const App::ITubeToolMetrics*>(coord.activeTool());
    assert(clampMetrics != nullptr);
    assert(clampMetrics->liveMetricText().contains(QStringLiteral("ERR_MIN_CLAMP_VIOLATION")));
    assert(clampMetrics->liveMetricText().contains(QStringLiteral("40.0")));
    assert(clampMetrics->liveMetricSeverity() == App::DiagnosticSeverity::Error);
    assert(!session->violationHighlights.empty());
    const double hlLen = (session->violationHighlights.front().end - session->violationHighlights.front().start).norm();
    assert(std::abs(hlLen - 40.0) < 1e-4);

    // Per Spec 10 §4.1: Min Clamp violation is warning-level in commit validation so preview solid can still be built.
    assert(!coord.lastValidation().hasErrors());
    assert(coord.lastValidation().hasWarnings());
    assert(coord.requestCommit());
    assert(session->assembly.members().size() == 2);
    const auto& shortMember = session->assembly.members().back();
    assert(shortMember.bentValidation.hasClampViolation);
    assert(BRepCheck_Analyzer(shortMember.activeShape()).IsValid() == Standard_True);
    assert(coord.undo());
    assert(session->assembly.members().size() == 1);

    // 1c. Severe bend overlap -> Error blocks commit
    assert(coord.activateTool(QStringLiteral("tube.bent_tube")));
    coord.handlePropertyChanged(QStringLiteral("midFlatMm"), 100.0);
    assert(coord.lastValidation().hasErrors());
    assert(!coord.requestCommit());
    coord.handleEscape();
    assert(session->violationHighlights.empty());

    std::cout << "  [PASS] BentTubeTool valid vol=" << volValid << " mm^3, Short-Clamp hlLen=" << hlLen << " mm\n";
}

void testCutWeldTubeTool()
{
    std::cout << "[Test 2] CutWeldTubeTool (DEC-SC-004 zero CLR/YBC + 2-click pick + Undo/Redo)...\n";
    auto session = std::make_shared<App::TubeToolSession>();
    App::CommandRegistry reg;
    QUndoStack stack;
    registerAllTubeTools(reg, session);
    App::InteractionCoordinator coord(reg, &stack);

    assert(coord.activateTool(QStringLiteral("tube.cut_weld")));
    const auto schema = coord.activeTool()->propertySchema();
    assert(schema.findFieldByKey(QStringLiteral("dieId")) == nullptr);
    assert(schema.findFieldByKey(QStringLiteral("customClrMm")) == nullptr);
    assert(schema.findFieldByKey(QStringLiteral("customMinClampMm")) == nullptr);

    coord.handlePropertyChanged(QStringLiteral("odMm"), 38.0);
    coord.handlePropertyChanged(QStringLiteral("wallMm"), 2.5);
    coord.handleEntityPicked({0U, -1, -1, -300.0, 0.0, 250.0, {}});
    coord.handleEntityPicked({0U, -1, -1, 300.0, 0.0, 250.0, {}});

    const auto* metrics = dynamic_cast<const App::ITubeToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr);
    assert(metrics->liveMetricSeverity() == App::DiagnosticSeverity::Info);
    assert(metrics->liveMetricText().contains(QStringLiteral("600.0 mm")));
    assert(metrics->liveMetricText().contains(QStringLiteral("No CLR/YBC")));

    assert(coord.requestCommit());
    assert(session->assembly.members().size() == 1);
    const int cwId = session->assembly.members().front().id;
    const auto* cw = session->assembly.member(cwId);
    assert(cw != nullptr && cw->kind == TubeCore::TubeMemberKind::CutWeldMember);
    assert(BRepCheck_Analyzer(cw->activeShape()).IsValid() == Standard_True);
    assert(session->assembly.ybcTableForMember(cwId).empty());

    assert(coord.undo());
    assert(session->assembly.members().empty());
    assert(coord.redo());
    assert(session->assembly.members().size() == 1);
    assert(session->assembly.ybcTableForMember(cwId).empty());

    std::cout << "  [PASS] CutWeldTubeTool solid valid, YBC strictly empty (DEC-SC-004)\n";
}

void testQuickNotchToolIdOdFlipAndMiter()
{
    std::cout << "[Test 3] QuickNotchTool (60 deg Laser ID + gap=1.0 + Undo/Redo + OD + Flip + Miter)...\n";
    auto session = std::make_shared<App::TubeToolSession>();
    App::CommandRegistry reg;
    QUndoStack stack;
    registerAllTubeTools(reg, session);
    App::InteractionCoordinator coord(reg, &stack);

    // Build vertical header OD 48.3x3.0 and 60-deg branch OD 38x2.5
    TubeCore::CutWeldMemberSpec header;
    header.name = QStringLiteral("Header48");
    header.role = TubeCore::TubeRole::MainHoop;
    header.startPoint = Eigen::Vector3d(0.0, 0.0, -350.0);
    header.endPoint = Eigen::Vector3d(0.0, 0.0, 350.0);
    header.outerDiameterMm = 48.3;
    header.wallThicknessMm = 3.0;
    const int headerId = session->assembly.addCutWeldMember(header);

    const double alphaRad = 60.0 * (M_PI / 180.0);
    const Eigen::Vector3d bDir(std::sin(alphaRad), 0.0, std::cos(alphaRad));
    TubeCore::CutWeldMemberSpec branch;
    branch.name = QStringLiteral("Branch38");
    branch.role = TubeCore::TubeRole::CrossBar;
    branch.startPoint = -300.0 * bDir;
    branch.endPoint = 40.0 * bDir;
    branch.outerDiameterMm = 38.0;
    branch.wallThicknessMm = 2.5;
    const int branchId = session->assembly.addCutWeldMember(branch);

    const double volBefore = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(branchId)->activeShape());
    assert(!session->assembly.member(branchId)->hasNotch);

    // 3a. 60-deg Laser ID with weldGap = 1.0 mm + Undo/Redo (clicking branch twice keeps waiting for header)
    assert(coord.activateTool(QStringLiteral("tube.quick_notch")));
    coord.handleEntityPicked({0U, branchId, -1, -120.0, 0.0, -60.0, QStringLiteral("Branch38")});
    coord.handleEntityPicked({0U, branchId, -1, -100.0, 0.0, -50.0, QStringLiteral("Branch38")});
    coord.handleEntityPicked({0U, headerId, -1, 0.0, 0.0, 0.0, QStringLiteral("Header48")});
    coord.handlePropertyChanged(QStringLiteral("notchType"), QStringLiteral("Cope"));
    coord.handlePropertyChanged(QStringLiteral("wallMode"), QStringLiteral("Laser ID (4-Axis)"));
    coord.handlePropertyChanged(QStringLiteral("weldGapMm"), 1.0);

    const auto* metrics = dynamic_cast<const App::ITubeToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr && metrics->liveMetricSeverity() == App::DiagnosticSeverity::Info);
    assert(metrics->liveMetricText().contains(QStringLiteral("Laser ID")));
    assert(metrics->liveMetricText().contains(QStringLiteral("ID Pen: 0.00 mm")));
    assert(metrics->liveMetricText().contains(QStringLiteral("60.0")));
    assert(metrics->liveMetricText().contains(QStringLiteral("1.0 mm")));

    assert(coord.requestCommit());
    const auto* notchedBranch = session->assembly.member(branchId);
    assert(notchedBranch != nullptr && notchedBranch->hasNotch);
    assert(BRepCheck_Analyzer(notchedBranch->activeShape()).IsValid() == Standard_True);
    const double volIdNotched = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(notchedBranch->activeShape());
    assert(volIdNotched < volBefore - 100.0);

    // Undo MUST restore exact un-notched volume & hasNotch == false
    assert(coord.undo());
    assert(!session->assembly.member(branchId)->hasNotch);
    const double volAfterUndo = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(branchId)->activeShape());
    assert(std::abs(volAfterUndo - volBefore) < 1e-4);

    // Redo restores exact notched solid
    assert(coord.redo());
    assert(session->assembly.member(branchId)->hasNotch);
    const double volAfterRedo = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(branchId)->activeShape());
    assert(std::abs(volAfterRedo - volIdNotched) < 1e-4);

    // Undo back to clean state and verify Laser OD produces higher retained volume than Laser ID
    assert(coord.undo());
    assert(coord.activateTool(QStringLiteral("tube.quick_notch")));
    coord.handlePropertyChanged(QStringLiteral("branchMemberId"), QStringLiteral("#%1").arg(branchId));
    coord.handlePropertyChanged(QStringLiteral("headerMemberId"), QStringLiteral("#%1").arg(headerId));
    coord.handlePropertyChanged(QStringLiteral("wallMode"), QStringLiteral("Laser OD"));
    coord.handlePropertyChanged(QStringLiteral("weldGapMm"), 1.0);
    const auto* odMetrics = dynamic_cast<const App::ITubeToolMetrics*>(coord.activeTool());
    assert(odMetrics != nullptr && odMetrics->liveMetricText().contains(QStringLiteral("OD Wall Intrusion")));
    assert(coord.requestCommit());
    const double volOdNotched = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(branchId)->activeShape());
    assert(BRepCheck_Analyzer(session->assembly.member(branchId)->activeShape()).IsValid() == Standard_True);
    assert(volIdNotched < volOdNotched - 50.0);

    // 3b. Flip Keep Side on a through-crossing branch
    TubeCore::CutWeldMemberSpec throughBranch;
    throughBranch.name = QStringLiteral("ThroughBranch");
    throughBranch.startPoint = Eigen::Vector3d(-250.0, 0.0, 120.0);
    throughBranch.endPoint = Eigen::Vector3d(250.0, 0.0, 120.0);
    throughBranch.outerDiameterMm = 38.0;
    throughBranch.wallThicknessMm = 2.5;
    const int throughId = session->assembly.addCutWeldMember(throughBranch);

    assert(coord.activateTool(QStringLiteral("tube.quick_notch")));
    coord.handlePropertyChanged(QStringLiteral("branchMemberId"), QStringLiteral("#%1").arg(throughId));
    coord.handlePropertyChanged(QStringLiteral("headerMemberId"), QStringLiteral("#%1").arg(headerId));
    coord.handlePropertyChanged(QStringLiteral("flipKeepSide"), false);
    assert(coord.requestCommit());
    const Eigen::Vector3d comNormal = shapeCom(session->assembly.member(throughId)->activeShape());

    assert(coord.undo());
    assert(coord.activateTool(QStringLiteral("tube.quick_notch")));
    coord.handlePropertyChanged(QStringLiteral("branchMemberId"), QStringLiteral("#%1").arg(throughId));
    coord.handlePropertyChanged(QStringLiteral("headerMemberId"), QStringLiteral("#%1").arg(headerId));
    coord.handlePropertyChanged(QStringLiteral("flipKeepSide"), true);
    assert(coord.requestCommit());
    const Eigen::Vector3d comFlipped = shapeCom(session->assembly.member(throughId)->activeShape());
    assert(comNormal.x() * comFlipped.x() < -1000.0);

    // 3c. Miter 90-deg corner + Undo/Redo
    TubeCore::CutWeldMemberSpec mA;
    mA.name = QStringLiteral("MiterA");
    mA.startPoint = Eigen::Vector3d(-250.0, 400.0, 0.0);
    mA.endPoint = Eigen::Vector3d(30.0, 400.0, 0.0);
    mA.outerDiameterMm = 38.0;
    mA.wallThicknessMm = 2.5;
    const int mAId = session->assembly.addCutWeldMember(mA);

    TubeCore::CutWeldMemberSpec mB;
    mB.name = QStringLiteral("MiterB");
    mB.startPoint = Eigen::Vector3d(0.0, 150.0, 0.0);
    mB.endPoint = Eigen::Vector3d(0.0, 430.0, 0.0);
    mB.outerDiameterMm = 38.0;
    mB.wallThicknessMm = 2.5;
    const int mBId = session->assembly.addCutWeldMember(mB);

    assert(coord.activateTool(QStringLiteral("tube.quick_notch")));
    coord.handlePropertyChanged(QStringLiteral("branchMemberId"), QStringLiteral("#%1").arg(mAId));
    coord.handlePropertyChanged(QStringLiteral("headerMemberId"), QStringLiteral("#%1").arg(mBId));
    coord.handlePropertyChanged(QStringLiteral("notchType"), QStringLiteral("Miter"));
    coord.handlePropertyChanged(QStringLiteral("weldGapMm"), 0.5);
    assert(coord.requestCommit());
    assert(session->assembly.member(mAId)->hasNotch);
    assert(BRepCheck_Analyzer(session->assembly.member(mAId)->activeShape()).IsValid() == Standard_True);
    assert(coord.undo());
    assert(!session->assembly.member(mAId)->hasNotch);
    assert(coord.redo());
    assert(session->assembly.member(mAId)->hasNotch);

    std::cout << "  [PASS] QuickNotchTool volBefore=" << volBefore
              << " volID=" << volIdNotched << " volOD=" << volOdNotched
              << " flipCOM.x=(" << comNormal.x() << " vs " << comFlipped.x() << ")\n";
}

void testAutoNotchAllTool()
{
    std::cout << "[Test 4] AutoNotchAllTool (3-tube mini frame: MainHoop + CrossBar + DoorBar + atomic Undo/Redo)...\n";
    auto session = std::make_shared<App::TubeToolSession>();
    App::CommandRegistry reg;
    QUndoStack stack;
    registerAllTubeTools(reg, session);
    App::InteractionCoordinator coord(reg, &stack);

    TubeCore::BentTubeSpec hoop;
    hoop.name = QStringLiteral("MainHoop");
    hoop.role = TubeCore::TubeRole::MainHoop;
    hoop.outerDiameterMm = 48.3;
    hoop.wallThicknessMm = 3.0;
    hoop.clrMm = 145.0;
    hoop.minClampLengthMm = 75.0;
    hoop.piPoints = {
        Eigen::Vector3d(-400.0, 0.0, 0.0),
        Eigen::Vector3d(-400.0, 0.0, 750.0),
        Eigen::Vector3d(400.0, 0.0, 750.0),
        Eigen::Vector3d(400.0, 0.0, 0.0)
    };
    const int hoopId = session->assembly.addBentTube(hoop);

    TubeCore::CutWeldMemberSpec crossBar;
    crossBar.name = QStringLiteral("CrossBar");
    crossBar.role = TubeCore::TubeRole::CrossBar;
    crossBar.startPoint = Eigen::Vector3d(-410.0, 0.0, 350.0);
    crossBar.endPoint = Eigen::Vector3d(410.0, 0.0, 350.0);
    crossBar.outerDiameterMm = 38.0;
    crossBar.wallThicknessMm = 2.5;
    const int crossId = session->assembly.addCutWeldMember(crossBar);

    TubeCore::CutWeldMemberSpec doorBar;
    doorBar.name = QStringLiteral("DoorBar");
    doorBar.role = TubeCore::TubeRole::DoorBar;
    doorBar.startPoint = Eigen::Vector3d(-400.0, 300.0, 200.0);
    doorBar.endPoint = Eigen::Vector3d(-400.0, -10.0, 510.0);
    doorBar.outerDiameterMm = 38.0;
    doorBar.wallThicknessMm = 2.5;
    const int doorId = session->assembly.addCutWeldMember(doorBar);

    const double crossVolRaw = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(crossId)->activeShape());
    const double doorVolRaw = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(doorId)->activeShape());

    assert(coord.activateTool(QStringLiteral("tube.auto_notch_all")));
    const auto* metrics = dynamic_cast<const App::ITubeToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr && metrics->liveMetricSeverity() == App::DiagnosticSeverity::Info);
    assert(metrics->liveMetricText().contains(QStringLiteral("Detected 3 junctions across 3 tubes")));

    coord.handlePropertyChanged(QStringLiteral("wallMode"), QStringLiteral("Laser ID (4-Axis)"));
    coord.handlePropertyChanged(QStringLiteral("weldGapMm"), 0.0);
    assert(coord.requestCommit());

    assert(session->lastAutoNotchSummary == QStringLiteral("Auto-Notch: 3/3 junctions notched"));
    assert(!session->assembly.member(hoopId)->hasNotch);
    assert(session->assembly.member(crossId)->hasNotch);
    assert(session->assembly.member(doorId)->hasNotch);

    for (const auto& m : session->assembly.members()) {
        assert(BRepCheck_Analyzer(m.activeShape()).IsValid() == Standard_True);
    }
    const double crossVolNotched = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(crossId)->activeShape());
    const double doorVolNotched = TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(doorId)->activeShape());
    assert(crossVolNotched < crossVolRaw - 500.0);
    assert(doorVolNotched < doorVolRaw - 500.0);

    // Atomic Undo restores ALL prior un-notched shapes AND lastAutoNotchSummary
    assert(coord.undo());
    assert(session->lastAutoNotchSummary.isEmpty());
    for (const auto& m : session->assembly.members()) {
        assert(!m.hasNotch);
    }
    assert(std::abs(TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(crossId)->activeShape()) - crossVolRaw) < 1e-4);
    assert(std::abs(TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(doorId)->activeShape()) - doorVolRaw) < 1e-4);

    // Redo reapplies all notches cleanly
    assert(coord.redo());
    assert(!session->assembly.member(hoopId)->hasNotch);
    assert(session->assembly.member(crossId)->hasNotch);
    assert(session->assembly.member(doorId)->hasNotch);
    assert(std::abs(TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(
        session->assembly.member(crossId)->activeShape()) - crossVolNotched) < 1e-4);

    std::cout << "  [PASS] AutoNotchAllTool summary=\"" << session->lastAutoNotchSummary.toStdString()
              << "\" crossVol=(" << crossVolRaw << " -> " << crossVolNotched << ")\n";
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testBentTubeToolAndMinClamp();
    testCutWeldTubeTool();
    testQuickNotchToolIdOdFlipAndMiter();
    testAutoNotchAllTool();
    std::cout << "ALL TubeFrameToolsTest assertions PASSED!\n";
    return 0;
}
