// tests/Unit/test_b4_s4_fab_notch_jig.cpp
// Stage B-4 Slice 4 (B4-03): Box CornerGusset flush contact + Nose Chamfer + Both Tab&Slot,
// Standalone TubeTabAndSlotTool (BooleanFeature preserving FeatureRegistry == 17),
// QuickNotch Red Waste Preview + Box OD auto-switch + Swap, Smart End Cap, Welding Jig obstacle avoidance & DFM banner.

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/TubeCore/CornerGussetAndTabSlot.h>
#include <TubeCAD/TubeCore/TabAndSlotAutoFrame.h>
#include <TubeCAD/TubeCore/TubeEndCapBuilder.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeNotchProfileAndPreview.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include <TubeCAD/TubeCore/WeldingJigStlBuilder.h>
#include <tube/TubeDfmAndJigTools.h>
#include <tube/TubeEndCapTool.h>
#include <tube/TubeFabTools.h>
#include <tube/TubeNotchTools.h>
#include <tube/TubeTabAndSlotTool.h>
#include <tube/TubeToolSession.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <QCoreApplication>
#include <QUndoStack>

#include <cmath>
#include <iostream>
#include <memory>

namespace {

int g_failCount = 0;

void check(bool cond, const char* expr, int line)
{
    if (!cond) {
        std::cerr << "[FAIL] line " << line << ": " << expr << "\n";
        ++g_failCount;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

void testBoxGussetChamferAndBothTabSlot()
{
    TubeCAD::TubeCore::TubeFrameAssembly assembly;
    TubeCAD::TubeCore::CutWeldMemberSpec shsA;
    shsA.name = QStringLiteral("SHS_Header");
    shsA.sectionProfile = TubeCAD::TubeCore::TubeSectionProfile::SquareShs;
    shsA.sectionWidthMm = 40.0; shsA.sectionHeightMm = 40.0;
    shsA.outerDiameterMm = 40.0; shsA.wallThicknessMm = 3.0;
    shsA.startPoint = Eigen::Vector3d(-200, 0, 0);
    shsA.endPoint = Eigen::Vector3d(200, 0, 0);
    const int idA = assembly.addCutWeldMember(shsA);

    TubeCAD::TubeCore::CutWeldMemberSpec shsB = shsA;
    shsB.name = QStringLiteral("SHS_Branch");
    shsB.startPoint = Eigen::Vector3d(0, 0, 0);
    shsB.endPoint = Eigen::Vector3d(0, 250, 0);
    const int idB = assembly.addCutWeldMember(shsB);
    CHECK(idA > 0 && idB > 0);

    // F1: Corner gusset on SHS 40x40 with 1.0mm weld gap must sit at ~1.0mm from tube (NOT 8.28mm!)
    TubeCAD::TubeCore::CornerGussetRequest gReq;
    gReq.legLengthMm = 80.0;
    gReq.thicknessMm = 4.0;
    gReq.weldGapMm = 1.0;
    gReq.chamferNoseMm = 10.0;
    const auto gRes = TubeCAD::TubeCore::CornerGussetBuilder::buildCornerGusset(
        *assembly.member(idA), *assembly.member(idB), gReq);
    CHECK(gRes.success && !gRes.gussetShape.IsNull());
    CHECK(BRepCheck_Analyzer(gRes.gussetShape).IsValid() == Standard_True);

    BRepExtrema_DistShapeShape distA(gRes.gussetShape, assembly.member(idA)->activeShape());
    CHECK(distA.IsDone() && std::abs(distA.Value() - 1.0) < 0.25);

    // FlatPlateDxfExporter must accept the chamfered gusset 1:1
    TubeCAD::Model::FlatPlateMetrics pm;
    CHECK(TubeCAD::Model::FlatPlateDxfExporter::analyzeFlatPlateShape(gRes.gussetShape, pm) && pm.isFlatPlate);

    // Welding Jig avoiding the gusset obstacle on SHS 40x40 junction
    TubeCAD::TubeCore::WeldingJigRequest jNoObs;
    jNoObs.avoidAdjacentSolids = false;
    const auto jigPlain = TubeCAD::TubeCore::WeldingJigStlBuilder::buildJunctionJig(
        *assembly.member(idA), *assembly.member(idB), jNoObs);
    CHECK(jigPlain.success && jigPlain.volumeMm3 > 1000.0);

    TubeCAD::TubeCore::WeldingJigRequest jAvoid;
    jAvoid.avoidAdjacentSolids = true;
    jAvoid.obstacleShapes = {gRes.gussetShape};
    const auto jigAvoid = TubeCAD::TubeCore::WeldingJigStlBuilder::buildJunctionJig(
        *assembly.member(idA), *assembly.member(idB), jAvoid);
    CHECK(jigAvoid.success && jigAvoid.volumeMm3 < jigPlain.volumeMm3 - 10.0);

    // D3: 2-Click Notch on SHS 40x40 with Laser ID -> auto-switches to Box OD Cope + red waste solid preview
    TubeCAD::TubeCore::NotchRequest nReq;
    nReq.branchId = idB; nReq.headerId = idA;
    nReq.type = TubeCAD::TubeCore::NotchType::Cope;
    nReq.wallMode = TubeCAD::TubeCore::LaserWallMode::InnerDiameter;
    nReq.weldGapMm = 0.5;
    const auto nPrev = TubeCAD::TubeCore::TubeNotchProfileAndPreview::buildNotchPreview(
        *assembly.member(idB), *assembly.member(idA), nReq);
    CHECK(nPrev.ok);
    CHECK(nPrev.autoSwitchedBoxOd);
    CHECK(!nPrev.keptBranchShape.IsNull());
    CHECK(!nPrev.removedWasteShape.IsNull());

    // Smart End Cap: detectBestOpenEnd picks FinishEnd (y=250) because StartEnd (y=0) meets Header!
    const auto bestEnd = TubeCAD::TubeCore::TubeEndCapBuilder::detectBestOpenEnd(*assembly.member(idB), assembly);
    CHECK(bestEnd == TubeCAD::TubeCore::TubeEndSelect::FinishEnd);
    TubeCAD::TubeCore::TubeEndCapRequest capReq;
    capReq.endSelect = bestEnd;
    capReq.direction = TubeCAD::TubeCore::TubeCapDirection::Outward;
    capReq.thicknessMm = 3.0;
    const auto capRes = TubeCAD::TubeCore::TubeEndCapBuilder::buildEndCap(*assembly.member(idB), capReq);
    CHECK(capRes.success && !capRes.capShape.IsNull());
    TubeCAD::Model::FlatPlateMetrics capPm;
    CHECK(TubeCAD::Model::FlatPlateDxfExporter::analyzeFlatPlateShape(capRes.capShape, capPm) && capPm.isFlatPlate);
}

void testStandaloneTabAndSlotToolAndFeatureRegistryInvariant()
{
    // D2: FeatureRegistry MUST stay strictly at 17 definitions!
    CHECK(TubeCAD::Model::FeatureRegistry::instance().allDefinitions().size() == 17);

    TubeCAD::Model::PartDocument doc;
    // Bracket plate 80 x 50 x 4 mm sitting 0.5mm off an SHS 40x40 tube along +Y (tube centered at Y=0 -> face at Y=+20)
    const TopoDS_Shape bracket = BRepPrimAPI_MakeBox(gp_Pnt(-40.0, 20.5, -2.0), gp_Pnt(40.0, 70.5, 2.0)).Shape();
    auto plateFeat = std::make_unique<TubeCAD::Model::ImportedBodyFeature>(doc.nextObjectId());
    plateFeat->setName(QStringLiteral("MountPlate"));
    plateFeat->setImportedShape(bracket);
    CHECK(plateFeat->recompute());
    doc.addFeature(std::move(plateFeat));
    doc.recompute();

    auto session = std::make_shared<TubeCAD::App::TubeToolSession>();
    session->partDocument = &doc;
    TubeCAD::TubeCore::CutWeldMemberSpec tubeSpec;
    tubeSpec.name = QStringLiteral("Rail_SHS");
    tubeSpec.sectionProfile = TubeCAD::TubeCore::TubeSectionProfile::SquareShs;
    tubeSpec.sectionWidthMm = 40.0; tubeSpec.sectionHeightMm = 40.0;
    tubeSpec.outerDiameterMm = 40.0; tubeSpec.wallThicknessMm = 3.0;
    tubeSpec.startPoint = Eigen::Vector3d(-150, 0, 0);
    tubeSpec.endPoint = Eigen::Vector3d(150, 0, 0);
    const int tid = session->assembly.addCutWeldMember(tubeSpec);
    CHECK(tid > 0);
    const double tubeVolBefore = TubeCAD::TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(session->assembly.member(tid)->activeShape());

    TubeCAD::App::CommandRegistry reg;
    QUndoStack stack;
    reg.registerTool(TubeCAD::App::TubeTabAndSlotTool(session).descriptor(), [session]() {
        return std::make_unique<TubeCAD::App::TubeTabAndSlotTool>(session);
    });
    reg.registerTool(TubeCAD::App::QuickNotchTool(session).descriptor(), [session]() {
        return std::make_unique<TubeCAD::App::QuickNotchTool>(session);
    });
    reg.registerTool(TubeCAD::App::TubeDfmCheckTool(session).descriptor(), [session]() {
        return std::make_unique<TubeCAD::App::TubeDfmCheckTool>(session);
    });
    TubeCAD::App::InteractionCoordinator coord(reg, &stack);

    CHECK(coord.activateTool(QStringLiteral("tube.tab_and_slot")));
    coord.handlePropertyChanged(QStringLiteral("tabCount"), 2);
    coord.handlePropertyChanged(QStringLiteral("tabWidthMm"), 16.0);
    coord.handlePropertyChanged(QStringLiteral("tabDepthMm"), 3.0);
    coord.handlePropertyChanged(QStringLiteral("clearanceMm"), 0.10);

    const auto* metrics = dynamic_cast<const TubeCAD::App::ITubeToolMetrics*>(coord.activeTool());
    TubeCAD::App::TubeGhostPreviewData ghost;
    CHECK(metrics && metrics->buildGhostPreview(ghost));
    CHECK(!ghost.primaryCyanShapes.empty() && !ghost.removedRedShapes.empty());

    CHECK(coord.requestCommit());
    // Plate received parametric BooleanFeature(Union), Tube received slot cut!
    CHECK(doc.featureCount() == 2);
    const double tubeVolAfter = TubeCAD::TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(session->assembly.member(tid)->activeShape());
    CHECK(tubeVolAfter < tubeVolBefore - 10.0);

    // Undo / Redo clean
    CHECK(coord.undo());
    CHECK(doc.featureCount() == 1);
    CHECK(std::abs(TubeCAD::TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(session->assembly.member(tid)->activeShape()) - tubeVolBefore) < 1.0);
    CHECK(coord.redo());
    CHECK(doc.featureCount() == 2);

    // F10: DFM banner has empty prefix label (no "DFM / TIG: DFM ALERT:" duplication)
    CHECK(coord.activateTool(QStringLiteral("tube.dfm_check")));
    const auto dfmSchema = coord.activeTool()->propertySchema();
    const auto* bannerField = dfmSchema.findFieldByKey(QStringLiteral("status"));
    CHECK(bannerField != nullptr);
    const auto* banner = std::get_if<TubeCAD::App::LiveMetricBanner>(bannerField);
    CHECK(banner != nullptr && banner->label.isEmpty());
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testBoxGussetChamferAndBothTabSlot();
    testStandaloneTabAndSlotToolAndFeatureRegistryInvariant();
    if (g_failCount == 0) {
        std::cout << "[PASS] StageB4FabNotchJigTest (all checks passed)\n";
        return 0;
    }
    std::cerr << "[FAIL] StageB4FabNotchJigTest failed with " << g_failCount << " errors\n";
    return 1;
}
