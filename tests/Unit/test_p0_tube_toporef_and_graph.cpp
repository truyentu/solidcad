// tests/Unit/test_p0_tube_toporef_and_graph.cpp
// Phase P0-1 Headless Geometric TDD (Positive + Negative Controls):
//   - TubeFeatureHistory & Tier 1/2 TopoRef v2 provenance across TubeSolidBuilder -> TubeNotchEngine -> TubeFrameMember
//   - BRepTopologyExtractor non-zero creatorFeatureId & non-null FeatureShapeHistory for T*.F*
//   - 100% TopoRef survival after Header OD edit (38.0 -> 42.0 mm) + re-notch
//   - Negative Control: deleted T2 returns Removed/NotFound and NEVER snaps to T1; cut-off cap returns StaleMissingRef
//   - BentTube semantic roles (TubeBendOuter, TubeBendInner) & centerline_graph JSON export (DEC-SC-004 compliant)

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/TubeCore/AutoNotchSolver.h>
#include <TubeCAD/TubeCore/CornerGussetAndTabSlot.h>
#include <TubeCAD/TubeCore/TubeFeatureHistory.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadContextSnapshot.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/TubeCenterlineGraphExporter.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>

#include <cassert>
#include <cmath>
#include <iostream>
#include <map>
#include <vector>

using namespace TubeCAD;

namespace {

const Workspace::BRepFaceNode* findFaceByRole(const Workspace::BodyWingedGraph& ent, const QString& roleName)
{
    for (const auto& f : ent.faces) {
        if (f.role == roleName) return &f;
    }
    return nullptr;
}

void testPositive_StraightHeaderBranchProvenanceAndOdCoEdit()
{
    std::cout << "[P0-1 Positive 1] Header+Branch ID Notch -> OD 38->42mm Co-Edit -> 100% TopoRef Survival...\n";

    Workspace::CadWorkspaceDocument ws;

    TubeCore::CutWeldMemberSpec hdrSpec;
    hdrSpec.name = QStringLiteral("HeaderTube");
    hdrSpec.role = TubeCore::TubeRole::MainHoop;
    hdrSpec.startPoint = Eigen::Vector3d(0.0, 0.0, 0.0);
    hdrSpec.endPoint = Eigen::Vector3d(400.0, 0.0, 0.0);
    hdrSpec.outerDiameterMm = 38.0;
    hdrSpec.wallThicknessMm = 2.5;
    const int hdrId = ws.tubeAssembly().addCutWeldMember(hdrSpec);
    assert(hdrId == 1);

    TubeCore::CutWeldMemberSpec brSpec;
    brSpec.name = QStringLiteral("BranchTube");
    brSpec.role = TubeCore::TubeRole::CrossBar;
    brSpec.startPoint = Eigen::Vector3d(200.0, 0.0, 0.0);
    brSpec.endPoint = Eigen::Vector3d(200.0, 260.0, 0.0);
    brSpec.outerDiameterMm = 30.0;
    brSpec.wallThicknessMm = 2.0;
    const int brId = ws.tubeAssembly().addCutWeldMember(brSpec);
    assert(brId == 2);

    // Capture T2 StartCap ref BEFORE notching (StartCap is at Y=0 inside header -> will be cut off!)
    const auto preNotchTopo = Workspace::BRepTopologyExtractor::extract(ws);
    const auto* t2Pre = preNotchTopo.findEntity(QStringLiteral("T2"));
    assert(t2Pre != nullptr);
    const auto* t2StartCapPre = findFaceByRole(*t2Pre, QStringLiteral("TubeStartCap"));
    assert(t2StartCapPre != nullptr);
    const Model::TopoRef cutOffCapRef = t2StartCapPre->topoRef;
    assert(cutOffCapRef.creatorFeatureId == TubeCore::tubeCreatorFeatureId(brId));

    // Apply InnerDiameter 4-axis Laser Cope notch on T2 against T1
    TubeCore::NotchRequest nreq;
    nreq.branchId = brId;
    nreq.headerId = hdrId;
    nreq.type = TubeCore::NotchType::Cope;
    nreq.wallMode = TubeCore::LaserWallMode::InnerDiameter;
    nreq.weldGapMm = 0.0;
    const auto nres = TubeCore::TubeNotchEngine::applyNotch(ws.tubeAssembly(), nreq);
    assert(nres.success && !nres.notchedShape.IsNull());
    assert(!nres.shapeHistory.stepHistory().IsNull());
    assert(ws.tubeAssembly().setNotchedShape(brId, nres.notchedShape, &nres.shapeHistory));

    // Verify extracted BRepTopologyReport has real creatorFeatureId and tube semantic roles
    const auto topoBefore = Workspace::BRepTopologyExtractor::extract(ws);
    const auto* t1Ent = topoBefore.findEntity(QStringLiteral("T1"));
    const auto* t2Ent = topoBefore.findEntity(QStringLiteral("T2"));
    assert(t1Ent != nullptr && t2Ent != nullptr);

    const auto* t1Outer = findFaceByRole(*t1Ent, QStringLiteral("TubeOuterWall"));
    const auto* t1Inner = findFaceByRole(*t1Ent, QStringLiteral("TubeInnerWall"));
    const auto* t2Outer = findFaceByRole(*t2Ent, QStringLiteral("TubeOuterWall"));
    const auto* t2Inner = findFaceByRole(*t2Ent, QStringLiteral("TubeInnerWall"));
    const auto* t2Notch = findFaceByRole(*t2Ent, QStringLiteral("TubeNotchCut"));
    const auto* t2EndCap = findFaceByRole(*t2Ent, QStringLiteral("TubeEndCap"));
    assert(t1Outer != nullptr && t1Inner != nullptr);
    assert(t2Outer != nullptr && t2Inner != nullptr && t2Notch != nullptr && t2EndCap != nullptr);

    // Zero creatorFeatureId = 0 regressions allowed!
    assert(t1Outer->topoRef.creatorFeatureId == TubeCore::tubeCreatorFeatureId(hdrId));
    assert(t1Inner->topoRef.creatorFeatureId == TubeCore::tubeCreatorFeatureId(hdrId));
    assert(t2Notch->topoRef.creatorFeatureId == TubeCore::tubeCreatorFeatureId(brId));
    assert(t2Notch->topoRef.role == Model::TopoRole::TubeNotchCut);

    // Negative sub-check: cut-off StartCap on T2 MUST be marked Removed in Tier 1 history!
    const auto* t2Mem = ws.tubeAssembly().member(brId);
    assert(t2Mem != nullptr);
    const auto capRes = Model::TopoRefResolver::resolveFace(
        cutOffCapRef, t2Mem->activeShape(), -1, &t2Mem->activeShapeHistory());
    assert(!capRes.isValid() && capRes.state == Model::TopoRefState::StaleMissingRef);
    assert(topoBefore.lookupHandle(cutOffCapRef, ws).isEmpty());

    // Capture all target handles before parametric OD change
    const Model::TopoRef refT1Outer = t1Outer->topoRef;
    const Model::TopoRef refT1Inner = t1Inner->topoRef;
    const Model::TopoRef refT2Outer = t2Outer->topoRef;
    const Model::TopoRef refT2Inner = t2Inner->topoRef;
    const Model::TopoRef refT2Notch = t2Notch->topoRef;
    const Model::TopoRef refT2EndCap = t2EndCap->topoRef;
    assert(!t2Ent->edges.empty());
    const Model::TopoRef refT2Edge = t2Ent->edges.front().topoRef;

    // Save/Load .tcproj + forkForSinglePreview() MUST preserve TubeNotchCut Tier 2 provenance!
    {
        QTemporaryDir tmpDir;
        assert(tmpDir.isValid());
        const QString projPath = tmpDir.filePath(QStringLiteral("p0_tube_provenance.tcproj"));
        QString ioErr;
        assert(ws.saveToFile(projPath, Workspace::CadWorkspaceDocument::kSchemaVersionV3, &ioErr));

        Workspace::CadWorkspaceDocument wsReloaded;
        assert(wsReloaded.loadFromFile(projPath, &ioErr));
        const auto* t2Rel = wsReloaded.tubeAssembly().member(brId);
        assert(t2Rel != nullptr && t2Rel->hasNotch);
        const auto relNotchRes = Model::TopoRefResolver::resolveFace(
            refT2Notch, t2Rel->activeShape(), -1, &t2Rel->activeShapeHistory());
        assert(relNotchRes.isValid());
        const auto topoRel = Workspace::BRepTopologyExtractor::extract(wsReloaded);
        assert(!topoRel.lookupHandle(refT2Notch, wsReloaded).isEmpty());

        auto forked = ws.forkForSinglePreview();
        const auto* t2Fork = forked->tubeAssembly().member(brId);
        assert(t2Fork != nullptr && t2Fork->hasNotch);
        const auto forkNotchRes = Model::TopoRefResolver::resolveFace(
            refT2Notch, t2Fork->activeShape(), -1, &t2Fork->activeShapeHistory());
        assert(forkNotchRes.isValid());
    }

    // Parametric Co-Edit: grow Header OD 38.0 -> 42.0 mm and re-notch T2!
    hdrSpec.outerDiameterMm = 42.0;
    assert(ws.tubeAssembly().updateCutWeldMember(hdrId, hdrSpec));
    ws.tubeAssembly().clearNotch(brId);
    const auto nres2 = TubeCore::TubeNotchEngine::applyNotch(ws.tubeAssembly(), nreq);
    assert(nres2.success && !nres2.notchedShape.IsNull());
    assert(ws.tubeAssembly().setNotchedShape(brId, nres2.notchedShape, &nres2.shapeHistory));

    const auto topoAfter = Workspace::BRepTopologyExtractor::extract(ws);
    const auto* t1AfterMem = ws.tubeAssembly().member(hdrId);
    const auto* t2AfterMem = ws.tubeAssembly().member(brId);
    assert(t1AfterMem != nullptr && t2AfterMem != nullptr);

    // 100% target handles MUST resolve via Tier 1/2 provenance to the right semantic faces!
    int danglingCount = 0;
    auto checkSurvives = [&](const Model::TopoRef& oldRef,
                             const TubeCore::TubeFrameMember& mem,
                             const QString& expectedRole,
                             double expectedRadiusMm = -1.0) {
        const auto resolved = Model::TopoRefResolver::resolveFace(
            oldRef, mem.activeShape(), -1, &mem.activeShapeHistory());
        if (!resolved.isValid()) {
            ++danglingCount;
            return;
        }
        const QString newHandle = topoAfter.lookupHandle(oldRef, ws);
        assert(!newHandle.isEmpty());
        const auto* ent = topoAfter.findEntity(QStringLiteral("T%1").arg(mem.id));
        assert(ent != nullptr);
        const Workspace::BRepFaceNode* matchedNode = nullptr;
        for (const auto& fn : ent->faces) {
            if (fn.id == newHandle) { matchedNode = &fn; break; }
        }
        assert(matchedNode != nullptr);
        assert(matchedNode->role == expectedRole);
        if (expectedRadiusMm > 0.0) {
            assert(std::abs(matchedNode->radiusMm - expectedRadiusMm) <= 0.05);
        }
    };

    checkSurvives(refT1Outer, *t1AfterMem, QStringLiteral("TubeOuterWall"), 21.0); // 42.0 / 2
    checkSurvives(refT1Inner, *t1AfterMem, QStringLiteral("TubeInnerWall"), 18.5); // (42 - 5) / 2
    checkSurvives(refT2Outer, *t2AfterMem, QStringLiteral("TubeOuterWall"), 15.0);
    checkSurvives(refT2Inner, *t2AfterMem, QStringLiteral("TubeInnerWall"), 13.0);
    checkSurvives(refT2Notch, *t2AfterMem, QStringLiteral("TubeNotchCut"));
    checkSurvives(refT2EndCap, *t2AfterMem, QStringLiteral("TubeEndCap"));
    assert(danglingCount == 0);

    // Negative Control: Delete T2 -> old T2 handles MUST report Removed/NotFound and NEVER match T1!
    const QString oldT2NotchHandle = t2Notch->id;
    assert(ws.tubeAssembly().removeMember(brId));
    const auto topoDeleted = Workspace::BRepTopologyExtractor::extract(ws);
    assert(!topoDeleted.lookupTopoRef(oldT2NotchHandle).has_value());
    assert(topoDeleted.lookupHandle(refT2Notch, ws).isEmpty());
    assert(topoDeleted.lookupHandle(refT2Outer, ws).isEmpty());

    // Even direct resolution of T2's TopoRef (Face & Edge) against T1's shape+history MUST fail (never mis-match T1)!
    const auto crossTubeCheck = Model::TopoRefResolver::resolveFace(
        refT2Outer, t1AfterMem->activeShape(), -1, &t1AfterMem->activeShapeHistory());
    assert(!crossTubeCheck.isValid() && crossTubeCheck.state == Model::TopoRefState::StaleMissingRef);
    const auto crossTubeEdgeCheck = Model::SolidEdgeSelector::resolveEdge(
        refT2Edge, t1AfterMem->activeShape(), &t1AfterMem->activeShapeHistory());
    assert(!crossTubeEdgeCheck.isValid() && crossTubeEdgeCheck.state == Model::TopoRefState::StaleMissingRef);

    // Verify VerifierLoop reports 0 danglingTopoRefCount on healthy workspace
    const auto vrep = Workspace::VerifierLoop::evaluateWorkspace(ws);
    assert(vrep.geometryValid && vrep.danglingTopoRefCount == 0);
}

void testPositive_BentTubeRolesAndCenterlineGraphJson()
{
    std::cout << "[P0-1 Positive 2] BentTube BendOuter/Inner Roles + centerline_graph JSON (1D FEA Ready)...\n";

    Workspace::CadWorkspaceDocument ws;

    TubeCore::BentTubeSpec bent;
    bent.name = QStringLiteral("MainDowntube");
    bent.role = TubeCore::TubeRole::MainHoop;
    bent.outerDiameterMm = 38.0;
    bent.wallThicknessMm = 2.5;
    bent.clrMm = 110.0;
    bent.minClampLengthMm = 65.0;
    bent.piPoints = {
        Eigen::Vector3d(0.0, 0.0, 0.0),
        Eigen::Vector3d(0.0, 0.0, 320.0),
        Eigen::Vector3d(340.0, 0.0, 320.0)
    };
    const int bentId = ws.tubeAssembly().addBentTube(bent);
    assert(bentId == 1);

    TubeCore::CutWeldMemberSpec brace;
    brace.name = QStringLiteral("CrossBrace");
    brace.role = TubeCore::TubeRole::CrossBar;
    brace.startPoint = Eigen::Vector3d(240.0, 0.0, 320.0);
    brace.endPoint = Eigen::Vector3d(240.0, 220.0, 320.0);
    brace.outerDiameterMm = 28.0;
    brace.wallThicknessMm = 2.0;
    const int braceId = ws.tubeAssembly().addCutWeldMember(brace);
    assert(braceId == 2);

    const auto autoRep = TubeCore::AutoNotchSolver::solve(ws.tubeAssembly());
    assert(autoRep.succeeded >= 1 && autoRep.failed == 0);

    const auto topo = Workspace::BRepTopologyExtractor::extract(ws);
    const auto* t1 = topo.findEntity(QStringLiteral("T1"));
    assert(t1 != nullptr);
    bool sawOuter = false, sawInner = false, sawBendOuter = false, sawBendInner = false;
    for (const auto& f : t1->faces) {
        if (f.role == QLatin1String("TubeOuterWall")) sawOuter = true;
        if (f.role == QLatin1String("TubeInnerWall")) sawInner = true;
        if (f.role == QLatin1String("TubeBendOuter")) sawBendOuter = true;
        if (f.role == QLatin1String("TubeBendInner")) sawBendInner = true;
    }
    assert(sawOuter && sawInner && sawBendOuter && sawBendInner);

    // Test standalone centerline_graph JSON + CadContextSnapshot inclusion
    const QJsonObject graph = Workspace::TubeCenterlineGraphExporter::exportGraph(ws);
    assert(graph.value(QStringLiteral("schemaVersion")).toString() == QLatin1String("tube_centerline_graph.v1"));
    assert(graph.value(QStringLiteral("memberCount")).toInt() == 2);
    assert(graph.value(QStringLiteral("junctionCount")).toInt() >= 1);

    const QJsonArray members = graph.value(QStringLiteral("members")).toArray();
    assert(members.size() == 2);
    const QJsonObject m1 = members[0].toObject();
    const QJsonObject m2 = members[1].toObject();
    assert(m1.value(QStringLiteral("kind")).toString() == QLatin1String("BentTube"));
    assert(m1.value(QStringLiteral("piPoints")).toArray().size() == 3);
    assert(std::abs(m1.value(QStringLiteral("odMm")).toDouble() - 38.0) < 1e-3);
    assert(m1.value(QStringLiteral("junctionNodes")).toArray().size() >= 1);
    const QJsonArray segs = m1.value(QStringLiteral("segments")).toArray();
    assert(segs.size() == 3);
    // Segments along a 1-bend tube MUST be path-ordered: [straight0, arc0, straight1] for 1D FEA meshing!
    assert(!segs[0].toObject().value(QStringLiteral("isArc")).toBool());
    assert(segs[1].toObject().value(QStringLiteral("isArc")).toBool());
    assert(!segs[2].toObject().value(QStringLiteral("isArc")).toBool());

    // Mirrored BentTube MUST retain non-empty rawShapeHistory (TubeOuterWall / TubeBendOuter)!
    const auto* origBent = ws.tubeAssembly().member(bentId);
    assert(origBent != nullptr);
    const auto mirRes = TubeCore::MirrorTubeOp::mirrorMember(
        *origBent, Geometry::Plane(Geometry::Point3(0.0, 0.0, 0.0), Geometry::Vector3::unitY()), 9, QStringLiteral("MainDowntubeMirror"));
    assert(mirRes.success);
    assert(mirRes.mirroredMember.rawShapeHistory.hasCreatorProvenance(TubeCore::tubeCreatorFeatureId(9)));

    // DEC-SC-004 check: CutWeldMember has start/end and ZERO clrMm/piPoints!
    assert(m2.value(QStringLiteral("kind")).toString() == QLatin1String("CutWeldMember"));
    assert(m2.value(QStringLiteral("start")).toArray().size() == 3);
    assert(m2.value(QStringLiteral("end")).toArray().size() == 3);
    assert(!m2.contains(QStringLiteral("clrMm")));
    assert(!m2.contains(QStringLiteral("piPoints")));

    const QJsonArray junctions = graph.value(QStringLiteral("junctionNodes")).toArray();
    assert(junctions.size() >= 1);
    const QJsonObject j0 = junctions[0].toObject();
    assert(j0.value(QStringLiteral("memberIds")).toArray().size() == 2);
    assert(std::abs(j0.value(QStringLiteral("intersectionAngleDeg")).toDouble() - 90.0) <= 1.0);

    // CadContextSnapshot Standard includes centerline_graph while Compact omits it
    const QJsonObject snapStd = Workspace::CadContextSnapshotBuilder::capture(
        ws, Workspace::SnapshotCaptureOptions{Workspace::SnapshotDetailLevel::Standard}).toJson();
    const QJsonObject snapCmp = Workspace::CadContextSnapshotBuilder::capture(
        ws, Workspace::SnapshotCaptureOptions{Workspace::SnapshotDetailLevel::Compact}).toJson();
    assert(snapStd.contains(QStringLiteral("centerline_graph")));
    assert(!snapCmp.contains(QStringLiteral("centerline_graph")));
}

} // namespace

int main()
{
    testPositive_StraightHeaderBranchProvenanceAndOdCoEdit();
    testPositive_BentTubeRolesAndCenterlineGraphJson();
    std::cout << "[P0TubeTopoRefAndGraphTest] ALL POSITIVE & NEGATIVE CONTROLS PASSED!\n";
    return 0;
}
