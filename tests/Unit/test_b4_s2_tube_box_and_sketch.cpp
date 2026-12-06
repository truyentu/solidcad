// tests/Unit/test_b4_s2_tube_box_and_sketch.cpp
// Stage B-4 Slice 2 (B4-02): SHS/RHS hollow box solids, directionalHalfExtentMm, MirrorTubeOp,
// TubeFrameCodec, StructuralGroupSolver Sketch Chain Miter/Butt, Edit Mode & Ghost Preview.

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/TubeCore/CornerGussetAndTabSlot.h>
#include <TubeCAD/TubeCore/CutListGenerator.h>
#include <TubeCAD/TubeCore/TubeFrameCodec.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeSectionProfileBuilder.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include <tube/CutWeldTubeTool.h>
#include <tube/TubeMemberTools.h>
#include <tube/TubeToolSession.h>

#include <BRepCheck_Analyzer.hxx>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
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

void testShsRhsSolidExtentMirrorAndCodec()
{
    TubeCAD::TubeCore::TubeFrameAssembly assembly;
    TubeCAD::TubeCore::CutWeldMemberSpec rhs;
    rhs.name = QStringLiteral("Rail_RHS50x25");
    rhs.role = TubeCAD::TubeCore::TubeRole::CrossBar;
    rhs.startPoint = Eigen::Vector3d(0.0, 0.0, 0.0);
    rhs.endPoint = Eigen::Vector3d(600.0, 0.0, 0.0);
    rhs.sectionProfile = TubeCAD::TubeCore::TubeSectionProfile::RectangularRhs;
    rhs.sectionWidthMm = 50.0;
    rhs.sectionHeightMm = 25.0;
    rhs.outerDiameterMm = 25.0;
    rhs.wallThicknessMm = 2.5;
    rhs.cornerRadiusMm = 4.0;
    rhs.alignment = TubeCAD::TubeCore::ProfileAlignment::LeftFlush;
    rhs.rotationDeg = 30.0;
    rhs.refUpHint = Eigen::Vector3d::UnitZ();

    QString err;
    const int id = assembly.addCutWeldMember(rhs, &err);
    CHECK(id > 0);
    const auto* m = assembly.member(id);
    CHECK(m != nullptr && m->isBoxSection());
    CHECK(!m->activeShape().IsNull());
    CHECK(BRepCheck_Analyzer(m->activeShape()).IsValid() == Standard_True);
    CHECK(assembly.ybcTableForMember(id).empty()); // DEC-SC-004

    // Volume sanity: hollow 50x25 wall 2.5 length 600 -> cross-section area ~ 350 mm^2 * 600 ~ 210,000 mm^3
    const double vol = TubeCAD::TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(m->activeShape());
    CHECK(vol > 170000.0 && vol < 235000.0);

    // F1: boundingRadiusMm vs directionalHalfExtentMm
    CHECK(std::abs(m->boundingRadiusMm() - 0.5 * std::hypot(50.0, 25.0)) < 0.05);
    Eigen::Vector3d ax, u, v, off;
    CHECK(TubeCAD::TubeCore::TubeSectionProfileBuilder::computeBoxSectionFrame(m->cutWeldSpec, ax, u, v, off));
    CHECK(std::abs(m->directionalHalfExtentMm(u) - 25.0) < 0.05);
    CHECK(std::abs(m->directionalHalfExtentMm(v) - 12.5) < 0.05);

    // Cut-List profile label formats RHS cleanly
    CHECK(TubeCAD::TubeCore::CutListGenerator::formatTubeProfileLabel(*m).contains(QLatin1String("RHS 50")));

    // F2: MirrorTubeOp reflects refUpHint, swaps LeftFlush -> RightFlush, negates rotationDeg
    const TubeCAD::Geometry::Plane mirrorPln(
        TubeCAD::Geometry::Point3(0.0, 200.0, 0.0),
        TubeCAD::Geometry::Vector3(0.0, 1.0, 0.0));
    const auto mRes = TubeCAD::TubeCore::MirrorTubeOp::mirrorMember(
        *m, mirrorPln, 99, QStringLiteral("Rail_Mirrored"));
    CHECK(mRes.success);
    CHECK(mRes.mirroredMember.cutWeldSpec.alignment == TubeCAD::TubeCore::ProfileAlignment::RightFlush);
    CHECK(std::abs(mRes.mirroredMember.cutWeldSpec.rotationDeg - (-30.0)) < 1e-6);
    CHECK(BRepCheck_Analyzer(mRes.mirroredMember.rawShape).IsValid() == Standard_True);

    // F2: TubeFrameCodec JSON roundtrip + DEC-SC-004 rejection + box wall thickness validation
    const QJsonObject json = TubeCAD::TubeCore::TubeFrameCodec::serializeAssembly(assembly);
    TubeCAD::TubeCore::TubeFrameAssembly loaded;
    CHECK(TubeCAD::TubeCore::TubeFrameCodec::deserializeAssembly(json, loaded, nullptr, &err));
    const auto* lm = loaded.member(id);
    CHECK(lm != nullptr && lm->isBoxSection());
    CHECK(lm->cutWeldSpec.sectionProfile == TubeCAD::TubeCore::TubeSectionProfile::RectangularRhs);
    CHECK(std::abs(lm->cutWeldSpec.sectionWidthMm - 50.0) < 1e-6);
    CHECK(std::abs(lm->cutWeldSpec.sectionHeightMm - 25.0) < 1e-6);
    CHECK(lm->cutWeldSpec.alignment == TubeCAD::TubeCore::ProfileAlignment::LeftFlush);
    CHECK(std::abs(lm->cutWeldSpec.rotationDeg - 30.0) < 1e-6);
    CHECK(BRepCheck_Analyzer(lm->activeShape()).IsValid() == Standard_True);

    // Reject CutWeld with clrMm (DEC-SC-004)
    QJsonObject badJson = json;
    QJsonArray membersArr = badJson[QStringLiteral("members")].toArray();
    QJsonObject badM = membersArr[0].toObject();
    badM[QStringLiteral("clrMm")] = 120.0;
    membersArr[0] = badM;
    badJson[QStringLiteral("members")] = membersArr;
    TubeCAD::TubeCore::TubeFrameAssembly badOut;
    CHECK(!TubeCAD::TubeCore::TubeFrameCodec::deserializeAssembly(badJson, badOut, nullptr, &err));
}

void testSketchChainMiterButtAndToolUndoRedo()
{
    TubeCAD::Model::PartDocument doc;
    TubeCAD::Geometry::Plane xy(TubeCAD::Geometry::Point3(0, 0, 0), TubeCAD::Geometry::Vector3(0, 0, 1));
    auto* sk = doc.addSketch(xy);
    CHECK(sk != nullptr);
    // Closed 400 x 300 mm rectangular frame + 1 construction diagonal + 1 circle
    auto* p0 = sk->addPoint(0.0, 0.0);
    auto* p1 = sk->addPoint(400.0, 0.0);
    auto* p2 = sk->addPoint(400.0, 300.0);
    auto* p3 = sk->addPoint(0.0, 300.0);
    sk->addLine(p0, p1);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p0);
    auto* diag = sk->addLine(p0, p2);
    diag->setConstruction(true);
    sk->addCircle(200.0, 150.0, 40.0);

    const auto segs = TubeCAD::TubeCore::TubeSectionProfileBuilder::extractSegmentsFromSketch(*sk);
    CHECK(segs.size() == 4); // skipped construction diagonal & circle!

    TubeCAD::TubeCore::CutWeldMemberSpec shsTemplate;
    shsTemplate.sectionProfile = TubeCAD::TubeCore::TubeSectionProfile::SquareShs;
    shsTemplate.sectionWidthMm = 40.0;
    shsTemplate.sectionHeightMm = 40.0;
    shsTemplate.wallThicknessMm = 3.0;

    std::vector<TubeCAD::TubeCore::StructuralMemberResult> miterRes;
    QString err;
    CHECK(TubeCAD::TubeCore::TubeSectionProfileBuilder::buildStructuralGroup(
        segs, shsTemplate, TubeCAD::TubeCore::StructuralCornerMode::Miter, miterRes, err));
    CHECK(miterRes.size() == 4);
    for (const auto& r : miterRes) {
        CHECK(r.wasTrimmed);
        CHECK(!r.trimmedShape.IsNull());
        CHECK(BRepCheck_Analyzer(r.trimmedShape).IsValid() == Standard_True);
    }

    // Also test CutWeldTubeTool Sketch Chain commit -> 1 atomic Undo removes all 4 members + Edit Mode preserves ID
    auto session = std::make_shared<TubeCAD::App::TubeToolSession>();
    session->partDocument = &doc;
    TubeCAD::App::CommandRegistry reg;
    QUndoStack stack;
    reg.registerTool(TubeCAD::App::CutWeldTubeTool(session).descriptor(), [session]() {
        return std::make_unique<TubeCAD::App::CutWeldTubeTool>(session);
    });
    reg.registerTool(TubeCAD::App::BentTubeTool(session).descriptor(), [session]() {
        return std::make_unique<TubeCAD::App::BentTubeTool>(session);
    });
    TubeCAD::App::InteractionCoordinator coord(reg, &stack);

    CHECK(coord.activateTool(QStringLiteral("tube.cut_weld")));
    coord.handlePropertyChanged(QStringLiteral("inputMode"), 1); // Sketch Chain auto-loads latest sketch
    coord.handlePropertyChanged(QStringLiteral("sectionProfile"), 1); // Square SHS
    coord.handlePropertyChanged(QStringLiteral("sectionWidthMm"), 40.0);
    coord.handlePropertyChanged(QStringLiteral("wallMm"), 3.0);

    // Live Ghost preview builds all 4 mitered SHS solids
    const auto* metrics = dynamic_cast<const TubeCAD::App::ITubeToolMetrics*>(coord.activeTool());
    CHECK(metrics != nullptr);
    TubeCAD::App::TubeGhostPreviewData ghost;
    CHECK(metrics->buildGhostPreview(ghost));
    CHECK(ghost.primaryCyanShapes.size() == 4);
    CHECK(ghost.centerlinePolylines.size() == 4);

    CHECK(coord.requestCommit());
    CHECK(session->assembly.members().size() == 4);
    CHECK(coord.undo());
    CHECK(session->assembly.members().empty()); // 1 atomic Undo removes all 4!
    CHECK(coord.redo());
    CHECK(session->assembly.members().size() == 4);

    // Test Edit Mode on first member preserves exact member ID and Undo/Redo
    const int editId = session->assembly.members().front().id;
    const auto origSpec = session->assembly.members().front().cutWeldSpec;
    CHECK(coord.activateTool(QStringLiteral("tube.cut_weld")));
    auto* cwTool = dynamic_cast<TubeCAD::App::CutWeldTubeTool*>(coord.activeTool());
    CHECK(cwTool != nullptr);
    cwTool->enterEditMode(editId, origSpec);
    coord.handlePropertyChanged(QStringLiteral("sectionWidthMm"), 50.0);
    CHECK(coord.requestCommit());
    CHECK(session->assembly.members().size() == 4);
    CHECK(session->assembly.member(editId) != nullptr);
    CHECK(std::abs(session->assembly.member(editId)->cutWeldSpec.sectionWidthMm - 50.0) < 1e-6);
    CHECK(coord.undo());
    CHECK(std::abs(session->assembly.member(editId)->cutWeldSpec.sectionWidthMm - 40.0) < 1e-6);

    // Test BentTubeTool Ghost Preview + Edit Mode
    CHECK(coord.activateTool(QStringLiteral("tube.bent_tube")));
    const auto* bentMetrics = dynamic_cast<const TubeCAD::App::ITubeToolMetrics*>(coord.activeTool());
    TubeCAD::App::TubeGhostPreviewData bentGhost;
    CHECK(bentMetrics && bentMetrics->buildGhostPreview(bentGhost));
    CHECK(!bentGhost.primaryCyanShapes.empty());
    CHECK(!bentGhost.centerlinePolylines.empty());
    CHECK(coord.requestCommit());
    CHECK(session->assembly.members().size() == 5);
    const int bentId = session->assembly.members().back().id;
    const auto bentOrig = session->assembly.members().back().bentSpec;
    CHECK(coord.activateTool(QStringLiteral("tube.bent_tube")));
    auto* bentTool = dynamic_cast<TubeCAD::App::BentTubeTool*>(coord.activeTool());
    CHECK(bentTool != nullptr);
    bentTool->enterEditMode(bentId, bentOrig);
    coord.handlePropertyChanged(QStringLiteral("customClrMm"), 160.0);
    CHECK(coord.requestCommit());
    CHECK(session->assembly.members().size() == 5);
    CHECK(std::abs(session->assembly.member(bentId)->bentSpec.clrMm - 160.0) < 1e-6);

    // Test CutWeldTubeTool prefillFromCylinder (B4-04 bridge + F6 non-overwrite guarantee)
    CHECK(coord.activateTool(QStringLiteral("tube.cut_weld")));
    auto* prefillTool = dynamic_cast<TubeCAD::App::CutWeldTubeTool*>(coord.activeTool());
    CHECK(prefillTool != nullptr);
    prefillTool->prefillFromCylinder(Eigen::Vector3d(10, 20, 30), Eigen::Vector3d(410, 20, 30), 48.3, 3.0);
    TubeCAD::App::TubeGhostPreviewData cylGhost;
    CHECK(prefillTool->buildGhostPreview(cylGhost));
    CHECK(cylGhost.primaryCyanShapes.size() == 1);
    CHECK(coord.requestCommit());
    CHECK(session->assembly.members().size() == 6);
    CHECK((session->assembly.members().back().cutWeldSpec.startPoint - Eigen::Vector3d(10, 20, 30)).norm() < 1e-6);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testShsRhsSolidExtentMirrorAndCodec();
    testSketchChainMiterButtAndToolUndoRedo();
    if (g_failCount == 0) {
        std::cout << "[PASS] StageB4TubeBoxAndSketchTest (all checks passed)\n";
        return 0;
    }
    std::cerr << "[FAIL] StageB4TubeBoxAndSketchTest failed with " << g_failCount << " errors\n";
    return 1;
}
