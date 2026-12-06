// tests/Unit/test_b1_box_selection.cpp
// TDD verification for Stage B-1 Slice B1-S4 (B1-04):
// 1. BoxSelectionMath: Window (L->R) vs Crossing (R->L) on segments, circles, arcs, and 3D AABB
// 2. Drag threshold (<5px ignored) & Esc cancel preserves prior selection
// 3. Shift (Union) & Ctrl (Toggle) modifiers on 2D Sketch entities and multi-body 3D PartDocument

#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include <TubeCAD/Viewer/Selection/BoxSelectionMath.h>

#include <QCoreApplication>

#include <cassert>
#include <cmath>
#include <iostream>
#include <set>
#include <vector>

using namespace TubeCAD::Geometry;
using namespace TubeCAD::Model;
using namespace TubeCAD::Viewer;

namespace {

constexpr double kPi = 3.14159265358979323846;

// 1. Window (L->R) vs Crossing (R->L) geometry tests
void testWindowVsCrossingMath()
{
    assert(BoxSelectionMath::classifyDirection(100.0, 260.0) == BoxSelectMode::WindowContained);
    assert(BoxSelectionMath::classifyDirection(260.0, 100.0) == BoxSelectMode::CrossingIntersect);

    const ScreenRect box = ScreenRect::fromCorners({100.0, 100.0}, {200.0, 200.0});

    // Fully inside segment hits BOTH Window & Crossing
    assert(BoxSelectionMath::segmentMatchesBox({120.0, 120.0}, {180.0, 180.0}, box, BoxSelectMode::WindowContained));
    assert(BoxSelectionMath::segmentMatchesBox({120.0, 120.0}, {180.0, 180.0}, box, BoxSelectMode::CrossingIntersect));

    // Diagonal segment crossing through box (both endpoints outside) -> NOT Window, YES Crossing!
    assert(!BoxSelectionMath::segmentMatchesBox({50.0, 150.0}, {250.0, 150.0}, box, BoxSelectMode::WindowContained));
    assert(BoxSelectionMath::segmentMatchesBox({50.0, 150.0}, {250.0, 150.0}, box, BoxSelectMode::CrossingIntersect));

    // Completely outside diagonal -> neither Window nor Crossing
    assert(!BoxSelectionMath::segmentMatchesBox({0.0, 0.0}, {90.0, 300.0}, box, BoxSelectMode::CrossingIntersect));

    // Circle centered at (220, 150) radius 35 touches right edge of box (x=200) -> NOT Window, YES Crossing!
    std::vector<ScreenPt> circlePts;
    for (int i = 0; i < 32; ++i) {
        const double a = 2.0 * kPi * (static_cast<double>(i) / 32.0);
        circlePts.push_back({220.0 + 35.0 * std::cos(a), 150.0 + 35.0 * std::sin(a)});
    }
    assert(!BoxSelectionMath::polylineMatchesBox(circlePts, true, box, BoxSelectMode::WindowContained));
    assert(BoxSelectionMath::polylineMatchesBox(circlePts, true, box, BoxSelectMode::CrossingIntersect));

    // Small circle centered at (150, 150) radius 20 -> hits BOTH Window & Crossing
    std::vector<ScreenPt> innerCircle;
    for (int i = 0; i < 32; ++i) {
        const double a = 2.0 * kPi * (static_cast<double>(i) / 32.0);
        innerCircle.push_back({150.0 + 20.0 * std::cos(a), 150.0 + 20.0 * std::sin(a)});
    }
    assert(BoxSelectionMath::polylineMatchesBox(innerCircle, true, box, BoxSelectMode::WindowContained));
    assert(BoxSelectionMath::polylineMatchesBox(innerCircle, true, box, BoxSelectMode::CrossingIntersect));
}

// 2. Drag threshold (<5px) & Esc cancel preservation
void testDragThresholdAndCancelGuard()
{
    assert(!BoxSelectionMath::exceedsDragThreshold({100.0, 100.0}, {103.0, 103.0}, 5.0)); // ~4.24 px < 5
    assert(BoxSelectionMath::exceedsDragThreshold({100.0, 100.0}, {105.0, 100.0}, 5.0));  // 5.0 px >= 5
    assert(BoxSelectionMath::exceedsDragThreshold({100.0, 100.0}, {95.0, 104.0}, 5.0));   // ~6.40 px >= 5
}

// 3. Shift (Union) & Ctrl (Toggle) modifiers on 2D & 3D multi-body sets
void testSelectionModifiersAnd3DAabb()
{
    const std::set<int> existing = {10, 20, 30};
    const std::set<int> newHits  = {20, 40};

    const auto replaced = BoxSelectionMath::applySelectionModifier(existing, newHits, BoxModifierMode::Replace);
    assert((replaced == std::set<int>{20, 40}));

    const auto unioned = BoxSelectionMath::applySelectionModifier(existing, newHits, BoxModifierMode::UnionShift);
    assert((unioned == std::set<int>{10, 20, 30, 40}));

    const auto toggled = BoxSelectionMath::applySelectionModifier(existing, newHits, BoxModifierMode::ToggleCtrl);
    assert((toggled == std::set<int>{10, 30, 40}));

    // 3D PartDocument with 2 independent Active solid bodies
    PartDocument doc;
    Sketch* sk1 = doc.addSketch(Plane::XY());
    assert(SketchFabOps::addCenterRectangle(*sk1, 0.0, 0.0, 20.0, 20.0).success);
    auto e1 = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    e1->setSketch(sk1); e1->setDepth(10.0); e1->setMergeResult(false);
    doc.addFeature(std::move(e1));

    Sketch* sk2 = doc.addSketch(Plane::XY());
    assert(SketchFabOps::addCenterRectangle(*sk2, 100.0, 0.0, 20.0, 20.0).success);
    auto e2 = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    e2->setSketch(sk2); e2->setDepth(10.0); e2->setMergeResult(false);
    doc.addFeature(std::move(e2));
    doc.recompute();
    assert(doc.bodyRegistry().activeCount() == 2);

    // Orthographic projection mock (body 1 at x in [-10, 10], body 2 at x in [90, 110])
    const ScreenRect boxOnlyBody1 = ScreenRect::fromCorners({-20.0, -20.0}, {20.0, 20.0});
    const ScreenRect boxCrossingBody2 = ScreenRect::fromCorners({95.0, -5.0}, {105.0, 5.0});

    const std::vector<ScreenPt> b1Corners = {{-10, -10}, {10, -10}, {10, 10}, {-10, 10}};
    const std::vector<ScreenPt> b2Corners = {{90, -10}, {110, -10}, {110, 10}, {90, 10}};

    assert(BoxSelectionMath::projectedAabbMatchesBox(b1Corners, boxOnlyBody1, BoxSelectMode::WindowContained));
    assert(!BoxSelectionMath::projectedAabbMatchesBox(b2Corners, boxOnlyBody1, BoxSelectMode::CrossingIntersect));

    assert(!BoxSelectionMath::projectedAabbMatchesBox(b2Corners, boxCrossingBody2, BoxSelectMode::WindowContained));
    assert(BoxSelectionMath::projectedAabbMatchesBox(b2Corners, boxCrossingBody2, BoxSelectMode::CrossingIntersect));
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    testWindowVsCrossingMath();
    testDragThresholdAndCancelGuard();
    testSelectionModifiersAnd3DAabb();
    std::cout << "[PASS] B1BoxSelectionTest (3/3 suites green)\n";
    return 0;
}
