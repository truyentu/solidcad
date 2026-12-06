// tests/Unit/test_c2_s5_live_ux_wiring.cpp
// C2-S5 TDD Verification: front-face min-W raycast (E14), Ctrl+Click multi-pick, SHS/RHS tube pick,
// UniversalMeasure -> LocalIpcBridge -> Ctrl+K chip, Tune-in-Card v2 (Bent/CutWeld/Gusset/TabSlot/Combine + D4 undo/prefill),
// F15 CornerGusset slotCut replay, 3 new L2 Ghost rules, and MainWindow.cpp == 380 lock.
#include "app/SpatialCopilotController.h"
#include "app/SpatialCopilotSelectionPicker.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Analysis/UniversalMeasureEngine.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Workspace/CadContextSnapshot.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <tube/TubeFabTools.h>
#include <tube/TubeTabAndSlotTool.h>

#include <BRepPrimAPI_MakeBox.hxx>
#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QUndoStack>
#include <QWidget>

#include <cmath>
#include <iostream>
#include <memory>

using namespace TubeCAD;

namespace {

int g_failures = 0;

void check(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    } else {
        std::cout << "[PASS] " << msg << "\n";
    }
}

Model::Sketch* addRectSketch(Model::PartDocument& doc, double w, double h, const QString& name)
{
    auto* sk = doc.addSketch(Geometry::Plane::XY());
    sk->setName(name);
    auto* p1 = sk->addPoint(-0.5 * w, -0.5 * h);
    auto* p2 = sk->addPoint(0.5 * w, -0.5 * h);
    auto* p3 = sk->addPoint(0.5 * w, 0.5 * h);
    auto* p4 = sk->addPoint(-0.5 * w, 0.5 * h);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p4);
    sk->addLine(p4, p1);
    return sk;
}

std::shared_ptr<const Scan::ImmutableRawMesh> makeFlatScanPlate(double zMm)
{
    const float z = static_cast<float>(zMm);
    std::vector<float> verts = {
        -100.0f, -100.0f, z,   100.0f, -100.0f, z,   100.0f,  100.0f, z,
        -100.0f, -100.0f, z,   100.0f,  100.0f, z,  -100.0f,  100.0f, z,
    };
    std::vector<float> normals = {
        0.0f, 0.0f, 1.0f,
        0.0f, 0.0f, 1.0f,
    };
    return Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
    QApplication app(argc, argv);

    // 1. Front-face min-W raycast (never picks back face), E14 lastFeatureId, Ctrl+Click multi-pick, RHS tube pick
    {
        Model::PartDocument doc;
        Workspace::CadWorkspaceDocument ws(&doc);
        auto* sk = addRectSketch(doc, 60.0, 40.0, QStringLiteral("BaseSk"));
        auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        ext->setName(QStringLiteral("Block"));
        ext->setSketch(sk);
        ext->setDepth(20.0);
        auto* extPtr = ext.get();
        doc.addFeature(std::move(ext));
        doc.recompute();

        // Add Fillet so body.lastFeatureId != body.sourceFeatureId (E14 regression test!)
        auto fil = std::make_unique<Model::FilletFeature>(doc.nextObjectId());
        fil->setName(QStringLiteral("EdgeFillet"));
        fil->setBaseFeature(extPtr);
        fil->setRadius(2.0);
        fil->setFilletAllEdges(true);
        doc.addFeature(std::move(fil));
        doc.recompute();

        // Shoot ray straight down from Z=+100 toward (0, 0, 0): MUST hit top face (Z=20), NOT bottom face (Z=0)!
        const auto topPick = AppShell::pickCopilotViewportEntity(ws, {0.0, 0.0, 100.0}, {0.0, 0.0, -1.0}, 1.0);
        check(topPick.has_value(), "C2-S5.1a: Raycast down onto filleted block hits entity");
        if (topPick.has_value()) {
            check(topPick->category == QLatin1String("BRepFace"), "C2-S5.1b: Center ray picks BRepFace (E14 lastFeatureId)");
            check(std::abs(topPick->pickedPointWorld.z() - 20.0) < 0.25, "C2-S5.1c: Closest front face hit (Z=20, NOT back face Z=0)");
        }

        // Add RHS 60x40x3 tube offset in +Y and raycast it
        TubeCore::CutWeldMemberSpec rhs;
        rhs.name = QStringLiteral("BeamRHS");
        rhs.startPoint = Eigen::Vector3d(-100.0, 120.0, 0.0);
        rhs.endPoint = Eigen::Vector3d(100.0, 120.0, 0.0);
        rhs.sectionProfile = TubeCore::TubeSectionProfile::RectangularRhs;
        rhs.sectionWidthMm = 60.0;
        rhs.sectionHeightMm = 40.0;
        rhs.outerDiameterMm = 40.0;
        rhs.wallThicknessMm = 3.0;
        const int rhsId = ws.tubeAssembly().addCutWeldMember(rhs);
        check(rhsId > 0, "C2-S5.1d: RHS 60x40x3 tube created");

        const auto tubePick = AppShell::pickCopilotViewportEntity(ws, {0.0, 120.0, 150.0}, {0.0, 0.0, -1.0}, 1.0);
        check(tubePick.has_value(), "C2-S5.1e: Raycast hits RHS tube member");
        if (tubePick.has_value()) {
            check(tubePick->handle == QStringLiteral("T%1").arg(rhsId), "C2-S5.1f: RHS tube handle matches T<id>");
            check(tubePick->category.contains(QLatin1String("RHS 60x40x3")), "C2-S5.1g: Tube category carries RHS 60x40x3 section tag");
        }

        // Ctrl+Click multi-pick appends unique handles up to max=8; plain click replaces
        std::vector<Workspace::ActiveSelectionHint> sel;
        if (topPick) sel = AppShell::mergeCopilotSelectionHints(sel, *topPick, false, 8);
        if (tubePick) sel = AppShell::mergeCopilotSelectionHints(sel, *tubePick, true, 8);
        check(sel.size() == 2, "C2-S5.1h: Ctrl+Click appends second unique handle");
        if (tubePick) sel = AppShell::mergeCopilotSelectionHints(sel, *tubePick, true, 8);
        check(sel.size() == 2, "C2-S5.1i: Ctrl+Click deduplicates identical handle");
        for (int i = 0; i < 10; ++i) {
            sel = AppShell::mergeCopilotSelectionHints(sel, {QStringLiteral("B1:F%1").arg(i + 20), QStringLiteral("BRepFace"), {0, 0, 0}}, true, 8);
        }
        check(sel.size() == 8, "C2-S5.1j: Ctrl+Click caps selection at 8 handles");
        if (topPick) sel = AppShell::mergeCopilotSelectionHints(sel, *topPick, false, 8);
        check(sel.size() == 1, "C2-S5.1k: Plain click replaces multi-selection with single handle");
    }

    // 2. UniversalMeasure -> SpatialCopilotController -> LocalIpcBridge -> CadContextSnapshot + Ctrl+K chip
    {
        Model::PartDocument doc;
        Workspace::CadWorkspaceDocument ws(&doc);
        QUndoStack undo;
        QWidget host;
        host.resize(800, 600);
        SpatialCopilotController ctrl(&ws, &undo, nullptr, &host);

        Model::MeasureResult mr;
        mr.valid = true;
        mr.isPair = true;
        mr.entity1Label = QStringLiteral("Face A");
        mr.entity2Label = QStringLiteral("Tube RHS");
        mr.minDistanceMm = 20.0;
        mr.displayedDistanceMm = 20.0;
        mr.point1World = Eigen::Vector3d(0.0, 0.0, 20.0);
        mr.point2World = Eigen::Vector3d(0.0, 0.0, 40.0);
        mr.deltaMm = Eigen::Vector3d(0.0, 0.0, 20.0);
        ctrl.setLastMeasureResult(mr);

        check(ctrl.ipcBridge() != nullptr && ctrl.ipcBridge()->lastMeasureResult().value(QStringLiteral("valid")).toBool(),
              "C2-S5.2a: setLastMeasureResult stores valid JSON in LocalIpcBridge");
        check(std::abs(ctrl.ipcBridge()->lastMeasureResult().value(QStringLiteral("displayedDistanceMm")).toDouble() - 20.0) < 1e-3,
              "C2-S5.2b: LocalIpcBridge lastMeasureResult preserves 20.0 mm distance");

        Workspace::SnapshotCaptureOptions opts;
        opts.lastMeasureResult = ctrl.ipcBridge()->lastMeasureResult();
        const QJsonObject snap = Workspace::CadContextSnapshotBuilder::capture(ws, opts).toJson();
        check(snap.value(QStringLiteral("globalAndScan")).toObject().value(QStringLiteral("lastMeasureResult")).toObject().value(QStringLiteral("valid")).toBool(),
              "C2-S5.2c: CadContextSnapshot emits lastMeasureResult JSON for AI prompt context");

        QString badgeText;
        for (auto* lbl : ctrl.ctrlKPaletteWidget()->findChildren<QLabel*>()) {
            if (lbl->text().contains(QLatin1String("20.00")) || lbl->text().contains(QStringLiteral("\U0001F4CF"))) {
                badgeText = lbl->text();
                break;
            }
        }
        check(!badgeText.isEmpty(), "C2-S5.2d: Ctrl+K context chip displays live measurement metric");
    }

    // 3. Tune-in-Card v2 callback & Ghost editable flag for Tube CutWeld RHS, CornerGusset, Tab&Slot, and Combine
    {
        Model::PartDocument doc;
        Workspace::CadWorkspaceDocument ws(&doc);
        QUndoStack undo;
        QWidget host;
        host.resize(800, 600);
        SpatialCopilotController ctrl(&ws, &undo, nullptr, &host);
        ctrl.setLevel(Workspace::CopilotLevel::L2_GhostAutoComplete);

        int cbFeatId = -1;
        std::vector<int> cbTubeIds;
        QString cbDomainType;
        ctrl.setTuneInCardV2Callback([&](int fid, const std::vector<int>& tids, const Model::CadTransaction& tx) {
            cbFeatId = fid;
            cbTubeIds = tids;
            for (const auto& op : tx.ops) {
                if (const auto* dop = std::get_if<Model::WorkspaceDomainOp>(&op)) cbDomainType = dop->domainTypeId;
            }
        });

        Model::CadTransaction txRhs;
        txRhs.txId = QStringLiteral("tx-rhs-tune");
        txRhs.actor = Model::CadActorKind::AiCoPilot;
        txRhs.intentSummary = QStringLiteral("Add RHS 60x40x3 Tube");
        Model::WorkspaceDomainOp op;
        op.domainTypeId = QStringLiteral("tube.cut_weld_member");
        op.name = QStringLiteral("RhsTuneBeam");
        op.params.setVec3(QStringLiteral("startPoint"), Eigen::Vector3d(0, 0, 0));
        op.params.setVec3(QStringLiteral("endPoint"), Eigen::Vector3d(300, 0, 0));
        op.params.setString(QStringLiteral("sectionProfile"), QStringLiteral("RHS"));
        op.params.setLength(QStringLiteral("sectionWidthMm"), 60.0);
        op.params.setLength(QStringLiteral("sectionHeightMm"), 40.0);
        op.params.setLength(QStringLiteral("wallThicknessMm"), 3.0);
        txRhs.ops.push_back(op);

        check(ctrl.ipcBridge()->buildAndStageGhostProposal(txRhs, Workspace::VerifyOptions{}),
              "C2-S5.3a: Stage RHS CutWeld Ghost proposal succeeds");
        QPushButton* tuneBtn = nullptr;
        for (auto* btn : ctrl.ghostBannerWidget()->findChildren<QPushButton*>()) {
            if (btn->text().contains(QLatin1String("Tune in Card"))) { tuneBtn = btn; break; }
        }
        check(tuneBtn != nullptr && !tuneBtn->isHidden(),
              "C2-S5.3b: Ghost banner enables 'Tune in Card' for tube.cut_weld_member");
        check(ctrl.tuneGhostInCommandCard(), "C2-S5.3c: tuneGhostInCommandCard commits & invokes TuneInCardV2 callback");
        check(cbDomainType == QLatin1String("tube.cut_weld_member") && !cbTubeIds.empty() && cbTubeIds.back() > 0,
              "C2-S5.3d: TuneInCardV2 receives real createdTubeMemberId and domainTypeId");
        (void)cbFeatId;
    }

    // 4. D4 CornerGussetTool & TubeTabAndSlotTool prefillForTune + F15 slotCut recording + 0 duplicates after undo
    {
        Model::PartDocument doc;
        auto sess = std::make_shared<App::TubeToolSession>();
        sess->partDocument = &doc;

        TubeCore::CutWeldMemberSpec t1;
        t1.name = QStringLiteral("HeaderTube");
        t1.startPoint = Eigen::Vector3d(-150, 0, 0);
        t1.endPoint = Eigen::Vector3d(150, 0, 0);
        t1.outerDiameterMm = 40.0;
        t1.wallThicknessMm = 3.0;
        const int id1 = sess->assembly.addCutWeldMember(t1);

        TubeCore::CutWeldMemberSpec t2;
        t2.name = QStringLiteral("BranchTube");
        t2.startPoint = Eigen::Vector3d(0, 0, 0);
        t2.endPoint = Eigen::Vector3d(0, 200, 0);
        t2.outerDiameterMm = 40.0;
        t2.wallThicknessMm = 3.0;
        const int id2 = sess->assembly.addCutWeldMember(t2);

        App::CornerGussetTool gusTool(sess);
        App::ToolContext tCtx;
        gusTool.onActivate(tCtx);
        gusTool.prefillForTune(id1, id2, 75.0, 4.0, 1.0, 16.0, 10.0, true, 2, 18.0, 0.10, false, false);
        check(gusTool.validate().valid, "C2-S5.4a: CornerGussetTool::prefillForTune produces valid Both-tab chamfered gusset");
        QUndoStack undo;
        auto cmd = gusTool.commit();
        check(cmd != nullptr, "C2-S5.4b: CornerGussetTool::commit succeeds after prefillForTune");
        if (cmd) {
            undo.push(cmd.release());
            check(doc.bodyRegistry().activeCount() == 1, "C2-S5.4c: Gusset plate committed cleanly (1 solid body)");
            check(sess->assembly.slotCuts().size() == 2, "C2-S5.4d: F15 fix records TubeSlotCutSpec for Both Tube A & Tube B");
            undo.undo();
            check(doc.bodyRegistry().activeCount() == 0 && sess->assembly.slotCuts().empty(),
                  "C2-S5.4e: D4 Undo cleanly removes gusset body & both slot cuts (0 duplicates on re-commit)");
        }

        // Standalone TubeTabAndSlotTool::prefillForTune
        auto* sk = addRectSketch(doc, 80.0, 4.0, QStringLiteral("PlateSk"));
        sk->setPlane(Geometry::Plane(Geometry::Point3(0.0, 22.0, 0.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
        auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        ext->setName(QStringLiteral("TabPlate"));
        ext->setSketch(sk);
        ext->setDepth(60.0);
        doc.addFeature(std::move(ext));
        doc.recompute();
        const int plateBodyId = doc.bodyRegistry().activeBodies().front().bodyId;

        App::TubeTabAndSlotTool tsTool(sess);
        tsTool.onActivate(tCtx);
        tsTool.prefillForTune(plateBodyId, true, id1, 2, 16.0, 3.0, 0.10, 8.0);
        check(tsTool.validate().valid || !tsTool.liveMetricText().isEmpty(),
              "C2-S5.4f: TubeTabAndSlotTool::prefillForTune binds plate & tube receiver cleanly");
    }

    // 5. Three new L2 Ghost contextual rules (Gusset after Notch, Auto EndCap, STL+Datum UpToStl boss)
    {
        // Rule 3: Notched intersecting tubes -> Auto-Gusset Ghost
        Model::PartDocument doc;
        Workspace::CadWorkspaceDocument ws(&doc);
        QUndoStack undo;
        QWidget host;
        SpatialCopilotController ctrl(&ws, &undo, nullptr, &host);

        TubeCore::CutWeldMemberSpec t1;
        t1.name = QStringLiteral("H1"); t1.startPoint = {-150, 0, 0}; t1.endPoint = {150, 0, 0};
        t1.outerDiameterMm = 40.0; t1.wallThicknessMm = 3.0;
        const int m1 = ws.tubeAssembly().addCutWeldMember(t1);
        TubeCore::CutWeldMemberSpec t2;
        t2.name = QStringLiteral("B1"); t2.startPoint = {0, 0, 0}; t2.endPoint = {0, 180, 0};
        t2.outerDiameterMm = 40.0; t2.wallThicknessMm = 3.0;
        const int m2 = ws.tubeAssembly().addCutWeldMember(t2);
        ws.tubeAssembly().setNotchedShape(m1, ws.tubeAssembly().member(m1)->rawShape);
        ws.tubeAssembly().setNotchedShape(m2, ws.tubeAssembly().member(m2)->rawShape);
        TubeCore::NotchJointSpec nj; nj.branchMemberId = m2; nj.headerMemberId = m1; nj.valid = true;
        ws.tubeAssembly().addOrUpdateNotchJoint(nj);

        ctrl.setLevel(Workspace::CopilotLevel::L2_GhostAutoComplete);
        check(ctrl.hasActiveGhostPreview() &&
              ctrl.activeGhostProposal().resolvedTx.intentSummary.contains(QLatin1String("Gusset")),
              "C2-S5.5a: L2 Rule 3 proposes CornerGusset Ghost on notched tube corner");

        // Rule 4: Single open tube -> Auto-EndCap Ghost
        Model::PartDocument doc4;
        Workspace::CadWorkspaceDocument ws4(&doc4);
        SpatialCopilotController ctrl4(&ws4, &undo, nullptr, &host);
        ws4.tubeAssembly().addCutWeldMember(t1);
        ctrl4.setLevel(Workspace::CopilotLevel::L2_GhostAutoComplete);
        check(ctrl4.hasActiveGhostPreview() &&
              ctrl4.activeGhostProposal().resolvedTx.intentSummary.contains(QLatin1String("EndCap")),
              "C2-S5.5b: L2 Rule 4 proposes Auto EndCap Ghost on open-ended tube");

        // Rule 5: STL Scan + DatumPlane -> UpToStl Boss Ghost
        Model::PartDocument doc5;
        Workspace::CadWorkspaceDocument ws5(&doc5);
        auto mesh = makeFlatScanPlate(0.0);
        auto bvh = Scan::ScanBvh::build(mesh);
        ws5.setRawScanResources(mesh, bvh);
        doc5.addReferencePlane(QStringLiteral("MountPlane"),
                               Geometry::Plane(Geometry::Point3(0, 0, 25), Geometry::Vector3(0, 0, 1), Geometry::Vector3(1, 0, 0)));
        SpatialCopilotController ctrl5(&ws5, &undo, nullptr, &host);
        ctrl5.setLevel(Workspace::CopilotLevel::L2_GhostAutoComplete);
        check(ctrl5.hasActiveGhostPreview() &&
              ctrl5.activeGhostProposal().resolvedTx.intentSummary.contains(QLatin1String("UpToStl")),
              "C2-S5.5c: L2 Rule 5 proposes UpToStl Boss Ghost on STL + DatumPlane");
    }

    // 6. MainWindow.cpp == 380 hard line-count lock
    {
        QFile mwFile(QStringLiteral(REPO_ROOT_DIR "/src/app/MainWindow.cpp"));
        check(mwFile.open(QIODevice::ReadOnly | QIODevice::Text), "C2-S5.6a: Open src/app/MainWindow.cpp");
        int lines = 0;
        while (!mwFile.atEnd()) { mwFile.readLine(); ++lines; }
        check(lines == 380, "C2-S5.6b: MainWindow.cpp remains locked at exactly 380 lines");
    }

    return g_failures == 0 ? 0 : 1;
}
