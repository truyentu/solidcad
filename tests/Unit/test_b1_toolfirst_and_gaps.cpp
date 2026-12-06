// tests/Unit/test_b1_toolfirst_and_gaps.cpp
// TDD verification for Stage B-1 Slice B1-S5 (B1-05):
// 1. Rectangle with 0.15 mm micro-gap -> 0 profiles -> diagnoseOpenContours detects 0.15 mm gap -> closeAllGaps -> 1 valid profile & face
// 2. Fixed endpoint protection: Fixed point stays anchored; free endpoint pulls to it; solve() returns true
// 3. Micro-segment (< 0.05 mm) & duplicate overlapping line detection/cleanup; Construction entities ignored
// 4. ToolFirstWorkflowCoordinator FSM: 0 sketch -> arms plane selection -> Esc disarms -> plane -> sketch -> Exit Sketch auto-launches part.extrude

#include "../Support/RequireAssertions.h"

#include "app/ToolFirstWorkflowCoordinator.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include <TubeCAD/Model/Sketch/SketchGapDiagnostics.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <QApplication>
#include <BRepCheck_Analyzer.hxx>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

using namespace TubeCAD::Geometry;
using namespace TubeCAD::Model;

namespace {

// 1. Rectangle with 0.15 mm micro-gap -> diagnose + 1-Click closeAllGaps -> 1 watertight closed profile & valid OCCT face
void testMicroGapDiagnosisAndClose()
{
    Sketch sk(1, Plane::XY());
    auto* p0 = sk.addPoint(0.0, 0.0);
    auto* p1 = sk.addPoint(50.0, 0.0);
    auto* p2 = sk.addPoint(50.0, 30.0);
    auto* p3 = sk.addPoint(0.0, 30.0);
    auto* p0Gap = sk.addPoint(0.15, 0.0);

    sk.addLine(p0Gap, p1);
    sk.addLine(p1, p2);
    sk.addLine(p2, p3);
    sk.addLine(p3, p0);

    assert(ClosedProfileFinder::findProfiles(sk).empty());

    const auto rep = SketchGapDiagnostics::diagnoseOpenContours(sk, 2.0);
    assert(rep.closedProfileCount == 0);
    assert(rep.openEndpoints.size() == 2ULL);
    assert(rep.microGaps.size() == 1ULL);
    assert(std::abs(rep.microGaps[0].gapMm - 0.15) <= 1e-4);

    const auto res = SketchGapDiagnostics::closeAllGaps(sk, 2.0);
    assert(res.success && res.closedGapCount == 1 && res.solverOk);
    assert(res.closedProfilesAfter == 1);
    assert(ClosedProfileFinder::findProfiles(sk).size() == 1ULL);

    const TopoDS_Face f = sk.toFace();
    assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
}

// 2. Fixed endpoint protection
void testFixedEndpointProtection()
{
    Sketch sk(2, Plane::XY());
    auto* p0Fixed = sk.addPoint(0.0, 0.0);
    sk.addFixedConstraint(p0Fixed->id());
    auto* p1 = sk.addPoint(40.0, 0.0);
    auto* p2 = sk.addPoint(40.0, 20.0);
    auto* p3 = sk.addPoint(0.0, 20.0);
    auto* pGapFree = sk.addPoint(0.0, 0.40);

    sk.addLine(p0Fixed, p1);
    sk.addLine(p1, p2);
    sk.addLine(p2, p3);
    sk.addLine(p3, pGapFree);

    assert(SketchGapDiagnostics::isPointFixed(sk, p0Fixed->id()));
    assert(!SketchGapDiagnostics::isPointFixed(sk, pGapFree->id()));

    const auto res = SketchGapDiagnostics::closeAllGaps(sk, 2.0);
    assert(res.success && res.closedGapCount == 1 && res.solverOk);
    assert(std::hypot(p0Fixed->x(), p0Fixed->y()) < 1e-4);
    assert(std::hypot(pGapFree->x(), pGapFree->y()) < 1e-4);
    assert(res.closedProfilesAfter == 1);
}

// 3. Micro-segment (<0.05 mm) & duplicate line cleanup; Construction entities ignored completely
void testMicroSegmentDuplicateAndConstructionFilter()
{
    Sketch sk(3, Plane::XY());
    const auto rect = SketchFabOps::addCenterRectangle(sk, 0.0, 0.0, 40.0, 20.0);
    assert(rect.success);

    auto* dup = sk.addLine(-20.0, -10.0, 20.0, -10.0);
    auto* micro = sk.addLine(5.0, 5.0, 5.02, 5.0);
    auto* cline = sk.addLine(-30.0, 0.0, 30.0, 0.0);
    cline->setConstruction(true);
    assert(dup && micro && cline);

    const auto rep = SketchGapDiagnostics::diagnoseOpenContours(sk, 2.0);
    assert(rep.duplicateEntityIds.size() == 1ULL);
    assert(rep.microSegmentIds.size() == 1ULL);
    assert(rep.openEndpoints.empty());

    const auto res = SketchGapDiagnostics::closeAllGaps(sk, 2.0);
    assert(res.success && res.removedDuplicates == 1 && res.removedMicroSegments == 1);
    assert(sk.entity(cline->id()) != nullptr);
    assert(res.closedProfilesAfter == 1);
}

// 4. ToolFirstWorkflowCoordinator FSM: 0 sketch -> arms plane selection -> Esc disarms -> plane -> sketch -> Exit auto-launches part.extrude
void testToolFirstWorkflowFsm()
{
    PartDocument doc;
    Sketch* activeSketch = nullptr;
    bool pendingPlane = false;
    QString launchedCmd;
    int launchedSketchId = -1;
    int reopenCount = 0;

    ToolFirstWorkflowCoordinator::Hooks hooks;
    hooks.partDocument = &doc;
    hooks.currentSketch = [&]() { return activeSketch; };
    hooks.isPendingPlaneSelection = [&]() { return pendingPlane; };
    hooks.startNewSketchPlaneSelection = [&]() { pendingPlane = true; };
    hooks.closeCurrentSketch = [&]() { activeSketch = nullptr; };
    hooks.reopenSketchForEdit = [&](Sketch* s) { activeSketch = s; ++reopenCount; };
    hooks.activateSolidToolForSketch = [&](const QString& cmd, int skId) {
        launchedCmd = cmd;
        launchedSketchId = skId;
        return true;
    };

    ToolFirstWorkflowCoordinator coord(std::move(hooks));

    // Step A: Empty doc (0 sketches) -> invoke part.extrude -> arms plane selection (no error!)
    assert(ToolFirstWorkflowCoordinator::findUnconsumedClosedSketch(&doc) == nullptr);
    assert(coord.invokeSolidFeatureCommand(QStringLiteral("part.extrude")));
    assert(pendingPlane && coord.hasPendingSolidCommand());
    assert(launchedCmd.isEmpty());

    // Step B: Esc cancels plane selection -> disarms cleanly without leaking state
    pendingPlane = false;
    coord.onPendingPlaneSelectionChanged(false);
    QApplication::processEvents();
    assert(!coord.hasPendingSolidCommand());

    // Step C: Invoke again -> pick plane -> enter Sketch -> draw open contour with 0.25mm gap -> Exit Sketch reopens for Gap Fix!
    assert(coord.invokeSolidFeatureCommand(QStringLiteral("part.extrude")));
    pendingPlane = false;
    activeSketch = doc.addSketch(Plane::XY());
    coord.onSketchModeEntered();
    auto* p0 = activeSketch->addPoint(0.0, 0.0);
    auto* p1 = activeSketch->addPoint(30.0, 0.0);
    auto* p2 = activeSketch->addPoint(30.0, 20.0);
    auto* p3 = activeSketch->addPoint(0.0, 20.0);
    auto* pGap = activeSketch->addPoint(0.25, 0.0);
    activeSketch->addLine(pGap, p1);
    activeSketch->addLine(p1, p2);
    activeSketch->addLine(p2, p3);
    activeSketch->addLine(p3, p0);

    Sketch* skPtr = activeSketch;
    activeSketch = nullptr;
    coord.onSketchModeExited();
    assert(reopenCount == 1 && activeSketch == skPtr);
    assert(coord.hasPendingSolidCommand() && launchedCmd.isEmpty());

    // Step D: Click 1-Click Close Gaps -> closes gap & auto-launches part.extrude with skPtr->id()!
    assert(coord.closeAllGapsUndoable());
    assert(activeSketch == nullptr);
    assert(!coord.hasPendingSolidCommand());
    assert(launchedCmd == QLatin1String("part.extrude"));
    assert(launchedSketchId == skPtr->id());

    // Step E: Decision #3 — unconsumed closed sketch launches directly; once consumed, arms Tool-First again!
    launchedCmd.clear();
    assert(coord.invokeSolidFeatureCommand(QStringLiteral("part.revolve")));
    assert(!coord.hasPendingSolidCommand() && launchedCmd == QLatin1String("part.revolve"));

    auto ext = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(skPtr);
    ext->setDepth(10.0);
    doc.addFeature(std::move(ext));
    doc.recompute();
    assert(ToolFirstWorkflowCoordinator::findUnconsumedClosedSketch(&doc) == nullptr);
}

} // namespace

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    testMicroGapDiagnosisAndClose();
    testFixedEndpointProtection();
    testMicroSegmentDuplicateAndConstructionFilter();
    testToolFirstWorkflowFsm();

    std::cout << "[PASS] B1ToolFirstAndGapsTest (4/4 suites green)\n";
    return 0;
}
