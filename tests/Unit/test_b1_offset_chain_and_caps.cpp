// tests/Unit/test_b1_offset_chain_and_caps.cpp
// TDD verification for Stage B-1 Slice B1-S3 (B1-03):
// 1. Open L-chain + Select Chain + Offset 5 mm -> clean mitered L-chain (NO NO_CLOSED_PROFILE error)
// 2. Open U-chain (Line+Arc+Line) + Bi-directional 4 mm + Cap Ends Arcs -> 1 valid closed profile, exact area <= 0.1 mm2
// 3. Single Line + Bi-directional 6 mm + Cap Ends Lines -> closed L x 12 rectangle extruding to valid 3D solid
// 4. Closed loop + Reverse + Make Base Construction -> base converted to construction, offset becomes main profile
// 5. Degenerate collapse -> ERR_OFFSET_COLLAPSED with sketch untouched
// 6. SketchOffsetTool (no Profile # field, PickSlotField, Progressive Disclosure hides Cap Ends on closed loop, Undo/Redo)

#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchChainOffsetOps.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <sketch/SketchOffset2DTool.h>
#include <sketch/SketchToolState.h>

#include <QCoreApplication>
#include <QUndoStack>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopoDS_Face.hxx>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

using namespace TubeCAD;
using namespace TubeCAD::App;
using namespace TubeCAD::Geometry;
using namespace TubeCAD::Model;

namespace {

constexpr double kPi = 3.14159265358979323846;

double faceArea(const TopoDS_Face& face)
{
    GProp_GProps props;
    BRepGProp::SurfaceProperties(face, props);
    return std::abs(props.Mass());
}

// 1. Open L-chain + Select Chain + Offset 5 mm
void testOpenLChainOffset()
{
    Sketch sk(1, Plane::XY());
    auto* p0 = sk.addPoint(0.0, 40.0);
    auto* p1 = sk.addPoint(0.0, 0.0);
    auto* p2 = sk.addPoint(50.0, 0.0);
    auto* l1 = sk.addLine(p0, p1);
    auto* l2 = sk.addLine(p1, p2);
    assert(l1 && l2);

    const auto chain = SketchChainOffsetOps::collectConnectedChain(sk, l1->id(), true);
    assert(chain.isValid() && !chain.isClosedLoop && chain.elements.size() == 2);

    OffsetChainOptions opts;
    opts.distanceMm = 5.0;
    opts.selectChain = true;
    opts.reverseDirection = false;
    opts.bidirectional = false;
    opts.capEnds = OffsetCapEnds::None;

    const auto prev = SketchChainOffsetOps::computeOffsetPreview(sk, l1->id(), opts);
    assert(prev.success && !prev.isClosedLoop && prev.primaryEdges.size() == 2);

    const auto res = SketchChainOffsetOps::commitOffsetChain(sk, l1->id(), opts);
    assert(res.success && res.createdEntityIds.size() == 2);
    assert(sk.lines().size() == 4);

    // Offset lines must share a clean mitered corner at (-5, -5)
    auto* nl1 = dynamic_cast<SketchLine*>(sk.entity(res.createdEntityIds[0]));
    auto* nl2 = dynamic_cast<SketchLine*>(sk.entity(res.createdEntityIds[1]));
    assert(nl1 && nl2);
    const double cornerGap = std::hypot(nl1->endPoint()->x() - nl2->startPoint()->x(),
                                        nl1->endPoint()->y() - nl2->startPoint()->y());
    assert(cornerGap < 1e-4);
    assert(std::abs(nl1->endPoint()->x() - (-5.0)) < 1e-3);
    assert(std::abs(nl1->endPoint()->y() - (-5.0)) < 1e-3);
}

// 2. Open U-chain (Line + Arc + Line) + Bi-directional 4 mm + Cap Ends Arcs -> 1 valid closed profile & exact area!
void testOpenUChainBidirectionalCapArcs()
{
    Sketch sk(1, Plane::XY());
    auto* p0 = sk.addPoint(0.0, 40.0);
    auto* p1 = sk.addPoint(0.0, 0.0);
    auto* pc = sk.addPoint(20.0, 0.0);
    auto* p2 = sk.addPoint(40.0, 0.0);
    auto* p3 = sk.addPoint(40.0, 40.0);
    auto* l1 = sk.addLine(p0, p1);
    auto* arc = sk.addArc(pc, p1, p2); // CCW lower semicircle: center (20,0), R=20, pi -> 2pi
    auto* l2 = sk.addLine(p2, p3);
    assert(l1 && arc && l2);

    OffsetChainOptions opts;
    opts.distanceMm = 4.0;
    opts.selectChain = true;
    opts.bidirectional = true;
    opts.capEnds = OffsetCapEnds::Arcs;

    const auto res = SketchChainOffsetOps::commitOffsetChain(sk, l1->id(), opts);
    assert(res.success);

    // Base U-chain should be converted to construction so the capped bidirectional slot forms 1 clean closed profile
    assert(l1->isConstruction() && arc->isConstruction() && l2->isConstruction());

    const auto profs = ClosedProfileFinder::findProfiles(sk);
    assert(profs.size() == 1ULL);
    const TopoDS_Face face = sk.toFace();
    assert(!face.IsNull() && BRepCheck_Analyzer(face).IsValid());

    // Analytical area: 2*(40*8) + 0.5*pi*(24^2 - 16^2) + 2*(0.5*pi*4^2) = 640 + 176*pi
    const double expectedArea = 640.0 + 176.0 * kPi;
    assert(std::abs(faceArea(face) - expectedArea) <= 0.1);
}

// 3. Single Line + Bi-directional 6 mm + Cap Ends Lines -> closed L x 12 rectangle -> valid 3D Extrude!
void testSingleLineBidirectionalCapLinesExtrude()
{
    PartDocument doc;
    Sketch* sk = doc.addSketch(Plane::XY());
    auto* ln = sk->addLine(0.0, 0.0, 50.0, 0.0);

    OffsetChainOptions opts;
    opts.distanceMm = 6.0;
    opts.selectChain = true;
    opts.bidirectional = true;
    opts.capEnds = OffsetCapEnds::Lines;

    const auto res = SketchChainOffsetOps::commitOffsetChain(*sk, ln->id(), opts);
    assert(res.success);
    assert(sk->closedProfiles().size() == 1ULL);

    const TopoDS_Face face = sk->toFace();
    assert(!face.IsNull() && BRepCheck_Analyzer(face).IsValid());
    assert(std::abs(faceArea(face) - (50.0 * 12.0)) <= 0.1);

    auto ext = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(10.0);
    doc.addFeature(std::move(ext));
    doc.recompute();
    assert(!doc.shape().IsNull() && BRepCheck_Analyzer(doc.shape()).IsValid());
}

// 4. Closed loop (Rectangle & Circle) + Reverse + Make Base Construction
void testClosedLoopReverseAndBaseConstruction()
{
    // Rectangle inward (-3 mm) with Make Base Construction
    Sketch sk(1, Plane::XY());
    const auto rect = SketchFabOps::addCenterRectangle(sk, 0.0, 0.0, 40.0, 20.0);
    assert(rect.success && rect.createdEntityIds.size() == 4);

    OffsetChainOptions opts;
    opts.distanceMm = 3.0;
    opts.selectChain = true;
    opts.reverseDirection = true; // inward
    opts.makeBaseConstruction = true;

    const auto res = SketchChainOffsetOps::commitOffsetChain(sk, rect.createdEntityIds[0], opts);
    assert(res.success);
    for (int id : rect.createdEntityIds) {
        assert(sk.entity(id)->isConstruction());
    }
    const auto profs = sk.closedProfiles();
    assert(profs.size() == 1ULL && profs[0].innerHoleLoops.empty());
    const TopoDS_Face f = sk.toFace();
    assert(!f.IsNull() && BRepCheck_Analyzer(f).IsValid());
    assert(std::abs(faceArea(f) - (34.0 * 14.0)) <= 0.1);

    // Circle outward (+5 mm)
    Sketch skC(2, Plane::XY());
    auto* cir = skC.addCircle(10.0, 5.0, 15.0);
    OffsetChainOptions cOpts;
    cOpts.distanceMm = 5.0;
    cOpts.makeBaseConstruction = true;
    assert(SketchChainOffsetOps::commitOffsetChain(skC, cir->id(), cOpts).success);
    assert(cir->isConstruction());
    assert(std::abs(faceArea(skC.toFace()) - (kPi * 20.0 * 20.0)) <= 0.1);
}

// 5. Degenerate collapse returns ERR_OFFSET_COLLAPSED without mutating Sketch
void testCollapseGuardAndLegacyOffsetPreserved()
{
    Sketch sk(1, Plane::XY());
    const auto rect = SketchFabOps::addCenterRectangle(sk, 0.0, 0.0, 20.0, 10.0);
    assert(rect.success);
    const size_t beforeLines = sk.lines().size();

    OffsetChainOptions opts;
    opts.distanceMm = 6.0; // > half-height (5 mm) => inward collapse!
    opts.selectChain = true;
    opts.reverseDirection = true;

    const auto prev = SketchChainOffsetOps::computeOffsetPreview(sk, rect.createdEntityIds[0], opts);
    assert(!prev.success && prev.errorCode == QLatin1String("ERR_OFFSET_COLLAPSED"));

    const auto res = SketchChainOffsetOps::commitOffsetChain(sk, rect.createdEntityIds[0], opts);
    assert(!res.success && res.errorCode == QLatin1String("ERR_OFFSET_COLLAPSED"));
    assert(sk.lines().size() == beforeLines);

    // Legacy SketchFabOps::offsetClosedProfile2D must stay 100% functional
    const auto legRes = SketchFabOps::offsetClosedProfile2D(sk, 0, 4.0);
    assert(legRes.success && sk.lines().size() == beforeLines + 4);
}

// 6. SketchOffsetTool schema (NO Profile #, PickSlotField, Progressive Disclosure Cap Ends) + Undo/Redo
void testSketchOffsetToolSchemaAndProgressiveDisclosure()
{
    PartDocument doc;
    Sketch* sk = doc.addSketch(Plane::XY());
    auto* openL1 = sk->addLine(0.0, 0.0, 40.0, 0.0);
    auto* openL2 = sk->addLine(40.0, 0.0, 40.0, 30.0);
    assert(openL1 && openL2);

    auto state = std::make_shared<SketchToolState>();
    state->partDocument = &doc;
    state->activeSketchId = sk->id();
    state->selectedEntityIds = {openL1->id()};

    CommandRegistry reg;
    reg.registerTool([state]() { return std::make_unique<SketchOffsetTool>(state); });
    QUndoStack undo;
    InteractionCoordinator coord(reg, &undo);
    coord.enterSketchMode();

    assert(coord.activateTool(QStringLiteral("sketch.offset")));
    auto* tool = dynamic_cast<SketchOffsetTool*>(coord.activeTool());
    assert(tool != nullptr);

    // Schema MUST NOT contain legacy "profile_idx" and MUST contain PickSlotField "chain" and "cap_ends" (open chain!)
    const PropertySchema openSchema = tool->propertySchema();
    assert(openSchema.findFieldByKey(QStringLiteral("profile_idx")) == nullptr);
    assert(openSchema.findPickSlotByKey(QStringLiteral("chain")) != nullptr);
    assert(openSchema.findFieldByKey(QStringLiteral("cap_ends")) != nullptr);

    // Bi-directional + Cap Ends Arcs commit & Undo/Redo on open L-chain
    coord.handlePropertyChanged(QStringLiteral("offset"), 3.0);
    coord.handlePropertyChanged(QStringLiteral("bidirectional"), true);
    coord.handlePropertyChanged(QStringLiteral("cap_ends"), 1); // Arcs
    assert(coord.requestCommit());
    assert(sk->closedProfiles().size() == 1ULL);
    assert(BRepCheck_Analyzer(sk->toFace()).IsValid());

    assert(coord.undo() && sk->closedProfiles().empty());
    assert(coord.redo() && sk->closedProfiles().size() == 1ULL);

    // Progressive Disclosure: when a closed circle is picked, "cap_ends" MUST be hidden!
    auto* cir = sk->addCircle(120.0, 0.0, 15.0);
    state->selectedEntityIds = {cir->id()};
    assert(coord.activateTool(QStringLiteral("sketch.offset")));
    auto* toolClosed = dynamic_cast<SketchOffsetTool*>(coord.activeTool());
    assert(toolClosed != nullptr);
    const PropertySchema closedSchema = toolClosed->propertySchema();
    assert(closedSchema.findFieldByKey(QStringLiteral("cap_ends")) == nullptr);
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    testOpenLChainOffset();
    testOpenUChainBidirectionalCapArcs();
    testSingleLineBidirectionalCapLinesExtrude();
    testClosedLoopReverseAndBaseConstruction();
    testCollapseGuardAndLegacyOffsetPreserved();
    testSketchOffsetToolSchemaAndProgressiveDisclosure();

    std::cout << "[PASS] B1OffsetChainAndCapsTest (6/6 suites green)\n";
    return 0;
}
