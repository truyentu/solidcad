// tests/Unit/test_c2_s2_verifier_shs_and_snapshot.cpp
// C2-S2 TDD Verification: VerifierLoop SHS/RHS Box-Cope, TigTorch SHS/RHS, EndCap & CutList Oracles, Snapshot v2.
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/TubeCore/TubeDfmClearance.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadContextSnapshot.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <gp_Pnt.hxx>

#include <QJsonArray>
#include <QJsonObject>

#include <cmath>
#include <iostream>

using namespace TubeCAD;
using namespace TubeCAD::Model;
using namespace TubeCAD::TubeCore;
using namespace TubeCAD::Workspace;

namespace {

int g_failures = 0;

void check(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

bool hasDiagCode(const SandboxVerifyReport& rep, const QString& code)
{
    for (const auto& d : rep.diagnostics) {
        if (d.code == code) return true;
    }
    return false;
}

WorkspaceDomainOp makeRhsTubeOp(int symId, const QString& name,
                                Eigen::Vector3d p0, Eigen::Vector3d p1,
                                double w = 60.0, double h = 40.0, double wall = 3.0)
{
    WorkspaceDomainOp op;
    op.domainTypeId = QStringLiteral("tube.cut_weld_member");
    op.name = name;
    op.params.setInt(QStringLiteral("symbolicMemberId"), symId);
    op.params.setVec3(QStringLiteral("startPoint"), p0);
    op.params.setVec3(QStringLiteral("endPoint"), p1);
    op.params.setString(QStringLiteral("sectionProfile"), QStringLiteral("RHS"));
    op.params.setLength(QStringLiteral("sectionWidthMm"), w);
    op.params.setLength(QStringLiteral("sectionHeightMm"), h);
    op.params.setLength(QStringLiteral("wallThicknessMm"), wall);
    op.params.setString(QStringLiteral("alignment"), QStringLiteral("TopFlush"));
    return op;
}

void testRhsUnnotchedVsNotchedReward10()
{
    // 1. Unnotched RHS 60x40x3 T-junction -> MUST catch DFM_UNNOTCHED_TUBE_INTERSECTION!
    CadWorkspaceDocument wsUn;
    CadTransaction txUn;
    txUn.ops.push_back(makeRhsTubeOp(-101, QStringLiteral("Hdr"), {0, 0, 0}, {320, 0, 0}));
    txUn.ops.push_back(makeRhsTubeOp(-102, QStringLiteral("Br"), {160, 0, 0}, {160, 260, 0}));
    VerifyOptions opts;
    opts.checkStlClearance = false;
    opts.checkAllCylindricalBoltHoles = false;
    const auto repUn = VerifierLoop::verifyCandidateTransaction(wsUn, txUn, opts);
    check(repUn.geometryValid && repUn.unnotchedIntersectionCount >= 1, "Unnotched RHS detects real clash");
    check(hasDiagCode(repUn, QStringLiteral("DFM_UNNOTCHED_TUBE_INTERSECTION")), "Emits DFM_UNNOTCHED_TUBE_INTERSECTION");
    check(repUn.rewardTotal < 10.0, "Unnotched RHS penalized below 10.0");

    // 2. Properly notched RHS 60x40x3 + EndCap(Auto) + CornerGusset(Both) -> MUST hit rewardTotal == 10.0!
    CadWorkspaceDocument wsOk;
    CadTransaction txOk = txUn;
    WorkspaceDomainOp nOp;
    nOp.domainTypeId = QStringLiteral("tube.notch");
    nOp.name = QStringLiteral("BoxCope");
    nOp.params.setObjectRef(QStringLiteral("branchId"), -102);
    nOp.params.setObjectRef(QStringLiteral("headerId"), -101);
    nOp.params.setLength(QStringLiteral("weldGapMm"), 1.0);
    txOk.ops.push_back(nOp);

    WorkspaceDomainOp capOp;
    capOp.domainTypeId = QStringLiteral("tube.end_cap");
    capOp.name = QStringLiteral("RhsAutoEndCap");
    capOp.params.setObjectRef(QStringLiteral("tubeId"), -102);
    capOp.params.setString(QStringLiteral("endSelect"), QStringLiteral("Auto"));
    txOk.ops.push_back(capOp);

    const auto repOk = VerifierLoop::verifyCandidateTransaction(wsOk, txOk, opts);
    if (repOk.rewardTotal < 9.99) {
        std::cerr << "  RHS Notched reward=" << repOk.rewardTotal << "\n";
        for (const auto& d : repOk.diagnostics) {
            std::cerr << "   diag: " << d.code.toStdString() << " | " << d.message.toStdString() << "\n";
        }
    }
    check(repOk.pha1Passed && repOk.geometryValid && repOk.dfmAllClear, "Notched RHS + Auto EndCap passes VerifierLoop");
    check(std::abs(repOk.rewardTotal - 10.0) < 1e-6, "Notched RHS + Auto EndCap achieves rewardTotal == 10.0 (0 false positives)");
    check(!hasDiagCode(repOk, QStringLiteral("DFM_LASER_INNER_WALL_PENETRATION")), "No round Laser ID false positive on Box OD Cope");
    check(!hasDiagCode(repOk, QStringLiteral("DFM_TIG_TORCH_BLOCKED")), "No TIG torch false positive on RHS junction");
    check(repOk.tigBlockedJunctionCount == 0, "tigBlockedJunctionCount == 0 on RHS");

    // 3. Direct TigTorchClearanceChecker check on RHS junction -> 100% seam points accessible!
    ExecutedCadTransaction exec;
    QString err;
    check(BRepTopologyExtractor::resolveTransactionHandles(txOk, wsOk, &err), "Resolve RHS txOk");
    auto ctx = wsOk.makeContext();
    check(CadTransactionExecutor::execute(txOk, ctx, exec, &err), "Exec RHS txOk");
    const auto* hdr = wsOk.tubeAssembly().member(1);
    const auto* br = wsOk.tubeAssembly().member(2);
    check(hdr != nullptr && br != nullptr, "RHS members 1 & 2 exist");
    if (hdr && br) {
        const auto tig = TigTorchClearanceChecker::checkJunction(*br, *hdr, nullptr, {}, TigTorchSpec{});
        check(tig.valid && tig.allAccessible, "TigTorchClearanceChecker RHS seam 100% accessible");
    }

    // 4. Snapshot v2 metadata: RHS profile, notchJoints, slotCuts & lastMeasureResult
    WorkspaceDomainOp gOp;
    gOp.domainTypeId = QStringLiteral("tube.corner_gusset");
    gOp.name = QStringLiteral("RhsGusset");
    gOp.params.setObjectRef(QStringLiteral("tubeAId"), 1);
    gOp.params.setObjectRef(QStringLiteral("tubeBId"), 2);
    gOp.params.setBool(QStringLiteral("applyTabSlot"), true);
    gOp.params.setString(QStringLiteral("tabTargetMode"), QStringLiteral("Both"));
    CadTransaction txG;
    txG.ops.push_back(gOp);
    check(CadTransactionExecutor::execute(txG, ctx, exec, &err), "Exec RHS gusset for snapshot");

    SnapshotCaptureOptions snapOpts;
    snapOpts.detailLevel = SnapshotDetailLevel::Standard;
    snapOpts.lastMeasureResult = QJsonObject{
        {QStringLiteral("kind"), QStringLiteral("PairDistance")},
        {QStringLiteral("minDistanceMm"), 42.5}
    };
    const auto snap = CadContextSnapshotBuilder::capture(wsOk, snapOpts);
    const QJsonObject j = snap.toJson();
    const QJsonObject gs = j.value(QStringLiteral("globalAndScan")).toObject();
    check(gs.contains(QStringLiteral("lastMeasureResult")), "Snapshot includes lastMeasureResult");
    check(std::abs(gs.value(QStringLiteral("lastMeasureResult")).toObject().value(QStringLiteral("minDistanceMm")).toDouble() - 42.5) < 1e-6,
          "lastMeasureResult value preserved in snapshot");

    const QJsonObject cg = j.value(QStringLiteral("centerline_graph")).toObject();
    check(cg.value(QStringLiteral("notchJoints")).toArray().size() >= 1, "centerline_graph exports notchJoints");
    check(cg.value(QStringLiteral("slotCuts")).toArray().size() == 2, "centerline_graph exports 2 slotCuts");
    bool sawRhs = false;
    for (const auto& mv : cg.value(QStringLiteral("members")).toArray()) {
        const auto mo = mv.toObject();
        if (mo.value(QStringLiteral("sectionProfile")).toString() == QLatin1String("RHS") &&
            std::abs(mo.value(QStringLiteral("sectionWidthMm")).toDouble() - 60.0) < 0.01 &&
            mo.value(QStringLiteral("alignment")).toString() == QLatin1String("TopFlush")) {
            sawRhs = true;
        }
    }
    check(sawRhs, "centerline_graph exports RHS sectionProfile/width/alignment");
}

void testEndCapNegativeAndOpenTubeParity()
{
    // 1. Open-end round tubes without ANY EndCap MUST still score 10.0 (E13 Eval v1 parity!)
    CadWorkspaceDocument wsOpen;
    CadTransaction txOpen;
    WorkspaceDomainOp t1;
    t1.domainTypeId = QStringLiteral("tube.cut_weld_member");
    t1.name = QStringLiteral("RoundHdr");
    t1.params.setInt(QStringLiteral("symbolicMemberId"), -101);
    t1.params.setVec3(QStringLiteral("startPoint"), {0, 0, 0});
    t1.params.setVec3(QStringLiteral("endPoint"), {240, 0, 0});
    t1.params.setLength(QStringLiteral("outerDiameterMm"), 38.0);
    t1.params.setLength(QStringLiteral("wallThicknessMm"), 2.5);
    txOpen.ops.push_back(t1);

    WorkspaceDomainOp t2 = t1;
    t2.name = QStringLiteral("RoundBr");
    t2.params.setInt(QStringLiteral("symbolicMemberId"), -102);
    t2.params.setVec3(QStringLiteral("startPoint"), {120, 0, 0});
    t2.params.setVec3(QStringLiteral("endPoint"), {120, 200, 0});
    txOpen.ops.push_back(t2);

    WorkspaceDomainOp nOp;
    nOp.domainTypeId = QStringLiteral("tube.notch");
    nOp.name = QStringLiteral("NotchRound");
    nOp.params.setObjectRef(QStringLiteral("branchId"), -102);
    nOp.params.setObjectRef(QStringLiteral("headerId"), -101);
    txOpen.ops.push_back(nOp);

    VerifyOptions opts;
    opts.checkStlClearance = false;
    opts.checkAllCylindricalBoltHoles = false;
    const auto repOpen = VerifierLoop::verifyCandidateTransaction(wsOpen, txOpen, opts);
    check(std::abs(repOpen.rewardTotal - 10.0) < 1e-6, "Open-end round tubes without EndCap still score 10.0 (E13)");

    // 2. Negative EndCap checks: detached flat plate AND non-flat sphere named EndCap
    ExecutedCadTransaction exec;
    QString err;
    auto ctx = wsOpen.makeContext();
    check(CadTransactionExecutor::execute(txOpen, ctx, exec, &err), "Exec open tubes");

    auto detachedCap = std::make_unique<ImportedBodyFeature>(wsOpen.partDocument().nextObjectId());
    detachedCap->setName(QStringLiteral("FloatingEndCap"));
    detachedCap->setImportedShape(BRepPrimAPI_MakeBox(gp_Pnt(500, 500, 500), 40.0, 40.0, 3.0).Shape());
    wsOpen.partDocument().addFeature(std::move(detachedCap));

    auto sphereCap = std::make_unique<ImportedBodyFeature>(wsOpen.partDocument().nextObjectId());
    sphereCap->setName(QStringLiteral("NonFlatEndCap"));
    sphereCap->setImportedShape(BRepPrimAPI_MakeSphere(gp_Pnt(120, 200, 0), 18.0).Shape());
    wsOpen.partDocument().addFeature(std::move(sphereCap));
    wsOpen.partDocument().recompute();

    const auto repBad = VerifierLoop::evaluateWorkspace(wsOpen, opts);
    check(hasDiagCode(repBad, QStringLiteral("DFM_ENDCAP_DETACHED")), "Detached EndCap triggers DFM_ENDCAP_DETACHED");
    check(hasDiagCode(repBad, QStringLiteral("DFM_ENDCAP_NOT_FLAT_DXF")), "Non-flat EndCap triggers DFM_ENDCAP_NOT_FLAT_DXF");
}

} // namespace

int main()
{
    testRhsUnnotchedVsNotchedReward10();
    testEndCapNegativeAndOpenTubeParity();

    if (g_failures > 0) {
        std::cerr << "[SUMMARY] CopilotV2VerifierShsAndSnapshotTest FAILED (" << g_failures << " failures)\n";
        return 1;
    }
    std::cout << "[PASS] CopilotV2VerifierShsAndSnapshotTest (all checks passed)\n";
    return 0;
}
