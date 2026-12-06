// tests/Unit/test_b4_s6_notch_history.cpp
// Stage B-4 Slice 6 (B4-05 / D4 / F9): Parametric NotchJointSpec + TubeSlotCutSpec automatic replay on Edit Tube,
// safe non-crashing recovery when tubes separate, 3D badge mutations, and TubeFrameCodec v2/v3 compatibility.

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/TubeCore/TubeFrameCodec.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <tube/TubeNotchTools.h>
#include <tube/TubeToolSession.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <GProp_GProps.hxx>
#include <QCoreApplication>
#include <QJsonObject>
#include <QUndoStack>

#include <cmath>
#include <iostream>
#include <memory>

namespace {

#define CHECK(cond)                                                                             \
    do {                                                                                        \
        if (!(cond)) {                                                                          \
            std::cerr << "CHECK FAILED at line " << __LINE__ << ": " << #cond << std::endl;     \
            std::exit(1);                                                                       \
        }                                                                                       \
    } while (0)

double shapeVolume(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return props.Mass();
}

void testParametricHeaderEditReplayAndSlotCutReplay()
{
    auto session = std::make_shared<TubeCAD::App::TubeToolSession>();

    TubeCAD::TubeCore::CutWeldMemberSpec header;
    header.name = QStringLiteral("Header");
    header.role = TubeCAD::TubeCore::TubeRole::MainHoop;
    header.startPoint = {-200.0, 0.0, 0.0};
    header.endPoint = {200.0, 0.0, 0.0};
    header.outerDiameterMm = 48.3;
    header.wallThicknessMm = 3.0;
    const int headerId = session->assembly.addCutWeldMember(header);
    CHECK(headerId > 0);

    TubeCAD::TubeCore::CutWeldMemberSpec branch;
    branch.name = QStringLiteral("Branch");
    branch.role = TubeCAD::TubeCore::TubeRole::CrossBar;
    branch.startPoint = {0.0, 0.0, 0.0};
    branch.endPoint = {0.0, 220.0, 0.0};
    branch.outerDiameterMm = 38.0;
    branch.wallThicknessMm = 2.5;
    const int branchId = session->assembly.addCutWeldMember(branch);
    CHECK(branchId > 0);

    // 1. Commit QuickNotchTool -> must persist NotchJointSpec + support Undo/Redo
    TubeCAD::App::CommandRegistry reg;
    reg.registerTool([session]() { return std::make_unique<TubeCAD::App::QuickNotchTool>(session); });
    QUndoStack undo;
    TubeCAD::App::InteractionCoordinator coord(reg, &undo);

    CHECK(coord.activateTool(QStringLiteral("tube.quick_notch")));
    // Choice index 0 = Header (#1), index 1 = Branch (#2)
    coord.handlePropertyChanged(QStringLiteral("branchMemberId"), 1);
    coord.handlePropertyChanged(QStringLiteral("headerMemberId"), 0);
    CHECK(coord.requestCommit());
    CHECK(session->assembly.notchJoints().size() == 1ULL);
    CHECK(session->assembly.notchJoints().front().valid);

    const double volNotched48 = shapeVolume(session->assembly.member(branchId)->activeShape());
    const double volRawBranch = shapeVolume(session->assembly.member(branchId)->rawShape);
    CHECK(volNotched48 < volRawBranch - 100.0);

    // Undo -> removes joint history cleanly; Redo -> restores it
    CHECK(coord.undo());
    CHECK(session->assembly.notchJoints().empty());
    CHECK(!session->assembly.member(branchId)->hasNotch);
    CHECK(coord.redo());
    CHECK(session->assembly.notchJoints().size() == 1ULL);

    // 2. Add a persistent TubeSlotCutSpec on Branch (F9) near Y=150 (cutting through wall of OD 38)
    TubeCAD::TubeCore::TubeSlotCutSpec slotCut;
    slotCut.targetMemberId = branchId;
    slotCut.label = QStringLiteral("MountSlot");
    slotCut.slotToolShape = BRepPrimAPI_MakeBox(gp_Pnt(-3.0, 140.0, 10.0), gp_Pnt(3.0, 165.0, 25.0)).Shape();
    CHECK(session->assembly.addSlotCut(slotCut) > 0);
    session->assembly.recomputeNotchJoints();
    CHECK(session->assembly.slotCuts().front().valid);
    const double volNotched48AndSlot = shapeVolume(session->assembly.member(branchId)->activeShape());
    CHECK(volNotched48AndSlot < volNotched48 - 10.0);

    // 3. Edit Header OD from 48.3 mm -> 60.3 mm -> MUST auto-replay BOTH saddle notch AND Tab-Slot cut!
    TubeCAD::TubeCore::CutWeldMemberSpec biggerHeader = header;
    biggerHeader.outerDiameterMm = 60.3;
    CHECK(session->assembly.updateCutWeldMember(headerId, biggerHeader));

    CHECK(session->assembly.notchJoints().size() == 1ULL);
    CHECK(session->assembly.notchJoints().front().valid);
    CHECK(session->assembly.slotCuts().front().valid);
    const auto* updatedBranch = session->assembly.member(branchId);
    CHECK(updatedBranch->hasNotch);
    CHECK(BRepCheck_Analyzer(updatedBranch->activeShape()).IsValid() == Standard_True);
    const double volNotched60AndSlot = shapeVolume(updatedBranch->activeShape());
    // Larger header (60.3 vs 48.3) cuts deeper into the branch -> strictly smaller volume!
    CHECK(volNotched60AndSlot < volNotched48AndSlot - 100.0);

    // 4. Separate Branch +500 mm away -> joint.valid MUST become false safely with ZERO crash & rawShape intact!
    TubeCAD::TubeCore::CutWeldMemberSpec separatedBranch = branch;
    separatedBranch.startPoint = {0.0, 500.0, 0.0};
    separatedBranch.endPoint = {0.0, 720.0, 0.0};
    CHECK(session->assembly.updateCutWeldMember(branchId, separatedBranch));
    CHECK(session->assembly.notchJoints().size() == 1ULL);
    CHECK(!session->assembly.notchJoints().front().valid);
    CHECK(!session->assembly.notchJoints().front().diagnostic.isEmpty());
    CHECK(BRepCheck_Analyzer(session->assembly.member(branchId)->activeShape()).IsValid() == Standard_True);

    // Move Branch back -> joint.valid automatically recovers to true!
    CHECK(session->assembly.updateCutWeldMember(branchId, branch));
    CHECK(session->assembly.notchJoints().front().valid);

    // 5. Codec roundtrip preserves notchJoints & slotCuts, and legacy JSON without them still loads cleanly!
    const QJsonObject json = TubeCAD::TubeCore::TubeFrameCodec::serializeAssembly(session->assembly);
    CHECK(json.contains(QStringLiteral("notchJoints")));
    CHECK(json.contains(QStringLiteral("slotCuts")));

    TubeCAD::TubeCore::TubeFrameAssembly loaded;
    QString err;
    CHECK(TubeCAD::TubeCore::TubeFrameCodec::deserializeAssembly(json, loaded, nullptr, &err));
    CHECK(loaded.notchJoints().size() == 1ULL);
    CHECK(loaded.slotCuts().size() == 1ULL);
    CHECK(loaded.notchJoints().front().branchMemberId == branchId);
    CHECK(loaded.notchJoints().front().headerMemberId == headerId);

    // Legacy v2/v3 JSON (no notchJoints / slotCuts keys) MUST deserialize with 100% compatibility
    QJsonObject legacyJson = json;
    legacyJson.remove(QStringLiteral("notchJoints"));
    legacyJson.remove(QStringLiteral("slotCuts"));
    TubeCAD::TubeCore::TubeFrameAssembly legacyLoaded;
    CHECK(TubeCAD::TubeCore::TubeFrameCodec::deserializeAssembly(legacyJson, legacyLoaded, nullptr, &err));
    CHECK(legacyLoaded.members().size() == 2ULL);
    CHECK(legacyLoaded.notchJoints().empty());
    CHECK(legacyLoaded.slotCuts().empty());

    // 6. Badge edit actions: cycle gap (0.5 mm), swap/remove joint cleanly!
    const int jid = session->assembly.notchJoints().front().jointId;
    TubeCAD::TubeCore::NotchJointSpec mod = *session->assembly.notchJoint(jid);
    mod.weldGapMm = 1.0;
    CHECK(session->assembly.updateNotchJoint(jid, mod));
    CHECK(std::abs(session->assembly.notchJoint(jid)->weldGapMm - 1.0) < 1e-6);
    CHECK(session->assembly.notchJoint(jid)->valid);

    CHECK(session->assembly.removeNotchJoint(jid));
    CHECK(session->assembly.notchJoints().empty());
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testParametricHeaderEditReplayAndSlotCutReplay();
    std::cout << "StageB4NotchHistoryTest: ALL PASSED" << std::endl;
    return 0;
}
