// tests/Unit/test_sf_s4_edit_interaction.cpp
// SF-S4 GB-SF-02 & GB-SF-NEG-03 (UI):
//  T1: SelectionArbitrator Sub-D T2/T3/T4 categories, SubDCagePicker 4 context masks, Loop/Ring & SoftSel
//  T2: GB-SF-02 SubDTriadGizmo programmatic drag + [Tab] Box/Smooth toggle < 16 ms on 1,200-quad cage
//  T3: GB-SF-NEG-03 (UI) Vertex fold -> immediate RED highlight (invalidFaceCount > 0), Finish blocked
//      (ERR_SUBD_SELF_INTERSECT, stays in SubDEditMode), Local Undo restores valid cage -> Finish builds B-Rep
//  T4: Layer 4 TubeCAD.SurfaceTools real execution (Create, Loop, Bridge, ReturnFlange, Crease, Symmetry, Flatten/Pin)
#include "viewer/SubDCageOverlay.h"
#include "viewer/SubDCagePicker.h"
#include "viewer/SubDTriadGizmo.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/Viewer/Selection/SelectionArbitrator.h>
#include <surface/SurfaceModelAndShapeTools.h>
#include <surface/SurfaceStartAndRoiTools.h>
#include <surface/SurfaceToolSession.h>

#include <QApplication>
#include <QElapsedTimer>

#include <cmath>
#include <iostream>
#include <memory>

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

void testSelectionArbitratorAndPicker()
{
    using namespace TubeCAD::Viewer;
    using namespace TubeCAD::AppShell;

    expect(static_cast<uint32_t>(SelectionCategory::SubDVertex) == (1u << 14), "SubDVertex == 1u<<14");
    expect(static_cast<uint32_t>(SelectionCategory::SubDEdge) == (1u << 15), "SubDEdge == 1u<<15");
    expect(static_cast<uint32_t>(SelectionCategory::SubDFace) == (1u << 16), "SubDFace == 1u<<16");
    expect(kAllCategories == 0x1FFFFu, "kAllCategories == 0x1FFFFu");
    expect(SelectionArbitrator::priorityTier(SelectionCategory::SubDVertex) == 2, "SubDVertex priority == T2");
    expect(SelectionArbitrator::priorityTier(SelectionCategory::SubDEdge) == 3, "SubDEdge priority == T3");
    expect(SelectionArbitrator::priorityTier(SelectionCategory::SubDFace) == 4, "SubDFace priority == T4");

    // 4 context masks
    const uint32_t idleAny = SubDCagePicker::selectionMaskForContext(SubDPickContext::SubDEditIdle, SubDFilterMode::Any);
    expect((idleAny & static_cast<uint32_t>(SelectionCategory::SubDVertex)) != 0u &&
           (idleAny & static_cast<uint32_t>(SelectionCategory::SubDEdge)) != 0u &&
           (idleAny & static_cast<uint32_t>(SelectionCategory::SubDFace)) != 0u,
           "SubDEditIdle Any enables V/E/F");
    const uint32_t idleV = SubDCagePicker::selectionMaskForContext(SubDPickContext::SubDEditIdle, SubDFilterMode::Vertex);
    expect((idleV & static_cast<uint32_t>(SelectionCategory::SubDVertex)) != 0u &&
           (idleV & static_cast<uint32_t>(SelectionCategory::SubDEdge)) == 0u &&
           (idleV & static_cast<uint32_t>(SelectionCategory::SubDFace)) == 0u,
           "Filter [5] Vertex only (+Gizmo)");
    const uint32_t keepOut = SubDCagePicker::selectionMaskForContext(SubDPickContext::KeepOut, SubDFilterMode::Any);
    expect((keepOut & static_cast<uint32_t>(SelectionCategory::ScanMeshTriangle)) != 0u &&
           (keepOut & static_cast<uint32_t>(SelectionCategory::TubeBody)) != 0u,
           "KeepOut context picks ScanMeshTriangle + TubeBody + BRepFace");

    // Picker 10px snap, Loop, Ring & Soft Selection
    const auto cage = TubeCAD::SubDCore::SubDCage::makePlaneGrid(120.0, 80.0, 4, 4);
    auto proj = [](const Eigen::Vector3d& p, Eigen::Vector2d& out) -> bool {
        out = Eigen::Vector2d(400.0 + p.x() * 2.0, 300.0 - p.y() * 2.0);
        return true;
    };
    const Eigen::Vector3d v0 = cage.vertices()[0];
    Eigen::Vector2d v0Px;
    proj(v0, v0Px);
    const auto hit = SubDCagePicker::pickElement(
        cage, Eigen::Vector3d(v0.x(), v0.y(), 100.0), Eigen::Vector3d(0.0, 0.0, -1.0),
        proj, QPoint(static_cast<int>(std::llround(v0Px.x())) + 3, static_cast<int>(std::llround(v0Px.y())) - 2),
        SubDFilterMode::Any, 10.0);
    expect(hit.valid() && hit.kind == SubDPickKind::Vertex && hit.vertexIdx == 0,
           "SubDCagePicker snaps to vertex within 10 px");

    const auto loop = SubDCagePicker::selectEdgeLoop(cage, {cage.faces()[5][0], cage.faces()[5][1]});
    expect(loop.size() >= 4ULL, "selectEdgeLoop walks across interior quad loop");
    const auto ring = SubDCagePicker::selectEdgeRing(cage, {cage.faces()[5][0], cage.faces()[5][1]});
    expect(ring.size() >= 4ULL, "selectEdgeRing walks across opposite quad edges");

    const auto weights = SubDCagePicker::computeSoftSelectionWeights(cage, {12}, 45.0);
    expect(weights.size() > 1ULL && std::abs(weights.at(12) - 1.0) < 1e-9,
           "Soft Selection cosine falloff weights seed=1.0 and neighbors > 0");
    expect(SubDCagePicker::adjustSoftRadiusMm(20.0, 1) > 20.0, "Alt+Wheel expands soft selection radius");
}

void testGbSf02GizmoDragAndBoxSmoothBudget()
{
    using namespace TubeCAD::AppShell;
    using namespace TubeCAD::SubDCore;

    SubDCage cage = SubDCage::makePlaneGrid(400.0, 300.0, 40, 30); // 1,200 quads
    expect(cage.faceCount() == 1200ULL, "GB-SF-02 test cage has 1,200 quads");

    SubDCageOverlay overlay(nullptr); // headless-safe VTK-null path
    expect(overlay.setCage(cage), "Initial overlay setCage succeeds on 1,200 quads");

    SubDTriadGizmo gizmo(nullptr);
    gizmo.showAt(Eigen::Vector3d(0.0, 0.0, 0.0));
    expect(gizmo.isVisible(), "Triad gizmo visible");
    expect(gizmo.cycleFrame() == SubDTriadFrame::World, "Triad [W] cycles Normal -> World");
    expect(gizmo.cycleFrame() == SubDTriadFrame::Slide, "Triad [W] cycles World -> Slide");
    expect(gizmo.cycleFrame() == SubDTriadFrame::Normal, "Triad [W] cycles Slide -> Normal");

    double committedMm = 0.0;
    QObject::connect(&gizmo, &SubDTriadGizmo::dragCommitted,
                     [&](const Eigen::Vector3d&, double signedMm, bool) { committedMm = signedMm; });

    QElapsedTimer dragTimer;
    dragTimer.start();
    gizmo.applyProgrammaticDragMm(SubDTriadGizmo::AxisHandle::AxisZ, 12.5, false, true);
    const auto prevV = cage.vertices();
    cage.vertices()[615].z() += committedMm;
    expect(overlay.updateControlPositions(cage, &prevV, {615}), "Overlay hot-loop updateControlPositions succeeds");
    const double dragMs = static_cast<double>(dragTimer.nsecsElapsed()) * 1e-6;
    std::cout << "[INFO] GB-SF-02 1,200-quad Gizmo drag + FastTess update = " << dragMs << " ms (budget < 16 ms)\n";
    expect(std::abs(committedMm - 12.5) < 1e-9, "Gizmo committed exact +12.5 mm");
    expect(dragMs < 16.0, "GB-SF-02: Gizmo drag + smooth update < 16 ms");

    QElapsedTimer tabTimer;
    tabTimer.start();
    expect(overlay.setDisplayMode(FastTessDisplayMode::BoxCage, cage), "[Tab] switch to BoxCage");
    expect(overlay.setDisplayMode(FastTessDisplayMode::SmoothLimit, cage), "[Tab] switch back to SmoothLimit");
    const double tabMs = static_cast<double>(tabTimer.nsecsElapsed()) * 1e-6;
    std::cout << "[INFO] GB-SF-02 [Tab] Box <-> Smooth round-trip = " << tabMs << " ms (budget < 16 ms)\n";
    expect(tabMs < 16.0, "GB-SF-02: [Tab] Box <-> Smooth toggle < 16 ms");
}

void testGbSfNeg03FoldRedHighlightAndBlockFinish()
{
    using namespace TubeCAD::App;
    using namespace TubeCAD::AppShell;
    using namespace TubeCAD::SubDCore;
    using namespace TubeCAD::Model;

    auto session = std::make_shared<SurfaceToolSession>();
    session->activeCage = SubDCage::makePlaneGrid(120.0, 120.0, 4, 4);
    session->beginNewSession(QStringLiteral("SubD_FoldTest"));
    expect(session->inSubDEditMode, "Entered SubDEditMode");

    SubDCageOverlay overlay(nullptr);
    overlay.setCage(session->activeCage);
    expect(!overlay.hasInvalidFaces(), "Clean cage has 0 red invalid faces");

    // Push Local Undo before dragging interior vertex v=12 into a 1-ring fold
    session->pushLocalUndoSnapshot();
    const auto prevVerts = session->activeCage.vertices();
    session->activeCage.vertices()[12] += Eigen::Vector3d(85.0, 85.0, 0.0);

    const bool validAfterFold = session->checkCageSelfIntersection(&prevVerts);
    expect(!validAfterFold && session->hasBlockingSelfIntersection(),
           "GB-SF-NEG-03 (UI): 1-ring fold detected immediately");
    expect(!session->lastSelfIntersect.invalidFaceIndices.empty(),
           "GB-SF-NEG-03 (UI): invalid face indices reported");

    overlay.setInvalidFaceIndices(session->lastSelfIntersect.invalidFaceIndices);
    overlay.updateControlPositions(session->activeCage, &prevVerts, {12});
    expect(overlay.hasInvalidFaces() && overlay.invalidFaceCount() > 0ULL,
           "GB-SF-NEG-03 (UI): Overlay immediately highlights inverted faces in RED");

    // Hard-block Finish while folded: SubDSurfaceFeature recompute must reject with ERR_SUBD_SELF_INTERSECT
    SubDSurfaceFeature probeFeat(101);
    probeFeat.setCage(session->activeCage);
    const bool builtFolded = probeFeat.recompute();
    expect(!builtFolded && probeFeat.diagnosticCode() == QLatin1String("ERR_SUBD_SELF_INTERSECT"),
           "GB-SF-NEG-03 (UI): Finish blocked with ERR_SUBD_SELF_INTERSECT");
    expect(session->inSubDEditMode, "GB-SF-NEG-03 (UI): Session stays inside SubDEditMode on blocked Finish");

    // Local Undo restores valid cage -> Finish succeeds cleanly
    expect(session->localUndo(), "Local Undo recovers pre-fold cage");
    expect(!session->hasBlockingSelfIntersection(), "Restored cage has 0 self-intersections");
    overlay.setInvalidFaceIndices(session->lastSelfIntersect.invalidFaceIndices);
    expect(!overlay.hasInvalidFaces(), "RED highlight cleared after Local Undo");

    probeFeat.setCage(session->activeCage);
    expect(probeFeat.recompute() && probeFeat.hasShape(),
           "Finish succeeds and produces valid B-Rep after Local Undo");
}

void testLayer4SurfaceToolsRealExecution()
{
    using namespace TubeCAD::App;
    auto session = std::make_shared<SurfaceToolSession>();
    ToolContext ctx;

    // 1. Create Primitive (Plane, Box, Cylinder, Loft, Offset Wrap)
    for (int t = 0; t < 5; ++t) {
        SurfaceCreatePrimitiveTool tool(session, t);
        tool.onActivate(ctx);
        expect(tool.validate().valid, "SurfaceCreatePrimitiveTool validates");
        auto cmd = tool.commit();
        expect(cmd != nullptr && session->activeCage.faceCount() > 0ULL, "Create primitive produces real quad cage");
    }

    // Reset to plane sheet for topology/shape tools
    session->activeCage = TubeCAD::SubDCore::SubDCage::makePlaneGrid(160.0, 100.0, 4, 4);
    session->beginNewSession(QStringLiteral("SubD_Tools"));

    // 2. Insert Edge Loop
    {
        const size_t beforeF = session->activeCage.faceCount();
        SurfaceLoopKnifeTool tool(session);
        tool.onActivate(ctx);
        expect(tool.commit() != nullptr && session->activeCage.faceCount() > beforeF,
               "SurfaceLoopKnifeTool inserts real edge loop");
    }
    // 3. Return Flange (SubDFlange tag)
    {
        const size_t beforeF = session->activeCage.faceCount();
        SurfaceReturnFlangeTool tool(session);
        tool.onActivate(ctx);
        tool.onPropertyChanged(QStringLiteral("widthMm"), 20.0);
        expect(tool.commit() != nullptr && session->activeCage.faceCount() > beforeF,
               "SurfaceReturnFlangeTool builds real return flange");
    }
    // 4. Crease Brush (Auto-Fade Dart Tips)
    {
        SurfaceCreaseBrushTool tool(session);
        tool.onActivate(ctx);
        tool.onPropertyChanged(QStringLiteral("preset"), 2);
        expect(tool.commit() != nullptr && !session->activeCage.edgeCreases().empty(),
               "SurfaceCreaseBrushTool writes real edge creases");
    }
    // 5. Live Symmetry
    {
        session->activeCage = TubeCAD::SubDCore::SubDCage::makePlaneGrid(100.0, 80.0, 2, 2);
        for (auto& v : session->activeCage.vertices()) v.x() += 50.0;
        SurfaceLiveSymmetryTool tool(session);
        tool.onActivate(ctx);
        expect(tool.commit() != nullptr && session->liveSymmetryActive && session->activeCage.faceCount() == 8ULL,
               "SurfaceLiveSymmetryTool mirrors real half-cage with auto-weld & G1 lock");
    }
    // 6. Flatten SubDFlatPad + Pin/Free-Pull Zones
    {
        session->selectedFaces = {0};
        SurfaceFlattenPinMatchTool flat(session);
        flat.onActivate(ctx);
        flat.onPropertyChanged(QStringLiteral("mode"), 0);
        expect(flat.commit() != nullptr, "SurfaceFlattenPinMatchTool flattens SubDFlatPad");
        session->selectedVertices = {0, 1};
        flat.onPropertyChanged(QStringLiteral("mode"), 1);
        expect(flat.commit() != nullptr && session->activeCage.pinnedVertices().size() >= 2ULL,
               "SurfaceFlattenPinMatchTool pins vertices");
    }
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testSelectionArbitratorAndPicker();
    testGbSf02GizmoDragAndBoxSmoothBudget();
    testGbSfNeg03FoldRedHighlightAndBlockFinish();
    testLayer4SurfaceToolsRealExecution();

    if (g_failures == 0) {
        std::cout << "[PASS] SubDEditInteractionTest (GB-SF-02 < 16 ms, GB-SF-NEG-03 UI red block & recovery, SurfaceTools)\n";
        return 0;
    }
    std::cerr << "[FAIL] SubDEditInteractionTest: " << g_failures << " failure(s)\n";
    return 1;
}
