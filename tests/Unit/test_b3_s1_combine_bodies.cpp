// tests/Unit/test_b3_s1_combine_bodies.cpp
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <solid/CombineBodiesTool.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <GProp_GProps.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QUndoStack>

#include <cassert>
#include <cmath>
#include <iostream>

using namespace TubeCAD::Geometry;
using namespace TubeCAD::Model;
using namespace TubeCAD::App;

namespace {

double volumeOf(const TopoDS_Shape& s)
{
    assert(!s.IsNull());
    GProp_GProps props;
    BRepGProp::VolumeProperties(s, props);
    return props.Mass();
}

ExtrudeFeature* makeBox(PartDocument& doc, double x0, double y0, double w, double h, double depth, const QString& name)
{
    auto* sk = doc.addSketch(Plane::XY());
    auto* p0 = sk->addPoint(x0, y0);
    auto* p1 = sk->addPoint(x0 + w, y0);
    auto* p2 = sk->addPoint(x0 + w, y0 + h);
    auto* p3 = sk->addPoint(x0, y0 + h);
    sk->addLine(p0, p1);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p0);
    sk->recompute();
    auto feat = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    feat->setSketch(sk);
    feat->setDepth(depth);
    feat->setName(name);
    feat->setMergeResult(false);
    auto* raw = feat.get();
    doc.addFeature(std::move(feat));
    doc.recompute();
    assert(raw->hasShape());
    return raw;
}

void testCombineAddSubtractCommonAndKeepTools()
{
    PartDocument doc;
    auto* mainBox = makeBox(doc, 0.0, 0.0, 60.0, 40.0, 20.0, QStringLiteral("MainPlate"));
    auto* toolA = makeBox(doc, 10.0, 10.0, 15.0, 15.0, 30.0, QStringLiteral("ToolA"));
    auto* toolB = makeBox(doc, 35.0, 10.0, 15.0, 15.0, 30.0, QStringLiteral("ToolB"));
    const double vMain = volumeOf(mainBox->shape()); // 60*40*20 = 48000
    assert(std::abs(vMain - 48000.0) < 1.0);
    assert(doc.bodyRegistry().activeCount() == 3);

    // 1. Subtract 2 tools simultaneously with Keep Tool Bodies = true via CombineBodiesTool + UndoStack
    QUndoStack undo;
    CombineBodiesTool tool(&doc);
    ToolContext ctx;
    tool.onActivate(ctx);
    tool.setMainFeatureId(mainBox->id());
    tool.clearTools();
    assert(tool.toggleToolFeatureId(toolA->id()));
    assert(tool.toggleToolFeatureId(toolB->id()));
    tool.onPropertyChanged(QStringLiteral("operation"), static_cast<int>(BooleanType::Cut));
    tool.onPropertyChanged(QStringLiteral("keepToolBodies"), true);
    assert(tool.validate().valid);

    bool isCut = false;
    const TopoDS_Shape prevShape = tool.buildPreviewShape(isCut);
    assert(isCut);
    assert(!prevShape.IsNull());

    auto cmd = tool.commit();
    assert(cmd != nullptr);
    undo.push(cmd.release());

    auto* comb = dynamic_cast<BooleanFeature*>(doc.features().back());
    assert(comb != nullptr);
    assert(comb->keepToolBodies());
    assert(BRepCheck_Analyzer(comb->shape()).IsValid());

    // Expected remaining volume: 48000 - 2 * (15 * 15 * 20) = 48000 - 9000 = 39000 mm^3
    const double vSub = volumeOf(comb->shape());
    assert(std::abs(vSub - 39000.0) < 5.0);
    assert(std::abs(volumeOf(prevShape) - vSub) < 1e-2); // Preview == Commit!

    // Keep Tool Bodies = ON -> Main consumed, both Tools remain active + Combine result = 3 active bodies!
    assert(doc.bodyRegistry().activeCount() == 3);

    // Undo restores original 3 boxes cleanly
    undo.undo();
    assert(doc.bodyRegistry().activeCount() == 3);
    assert(doc.features().size() == 3);

    // Redo restores Combine
    undo.redo();
    assert(doc.bodyRegistry().activeCount() == 3);
    comb = dynamic_cast<BooleanFeature*>(doc.features().back());
    assert(comb != nullptr);

    // Toggle Keep Tool Bodies = OFF -> only 1 active body remains
    comb->setKeepToolBodies(false);
    doc.markDirty(comb->id());
    doc.recompute();
    assert(doc.bodyRegistry().activeCount() == 1);

    // Switch to Union (Add) -> single fused solid, volume > vMain
    comb->setBooleanType(BooleanType::Union);
    doc.markDirty(comb->id());
    doc.recompute();
    assert(BRepCheck_Analyzer(comb->shape()).IsValid());
    const double vUnion = volumeOf(comb->shape());
    // 48000 + 2 * (15 * 15 * 10 protruding above z=20) = 52500
    assert(std::abs(vUnion - 52500.0) < 5.0);

    // Common (Intersection) on non-intersecting pair (toolA & toolB are disjoint) must fail cleanly
    BooleanFeature disjointCommon(999);
    disjointCommon.setFirstShape(toolA);
    disjointCommon.setSecondShape(toolB);
    disjointCommon.setBooleanType(BooleanType::Intersection);
    assert(!disjointCommon.recompute());
    assert(!disjointCommon.errorMessage().isEmpty());

    // Common on overlapping pair (mainBox & toolA) must equal 15*15*20 = 4500 mm^3
    BooleanFeature overlapCommon(998);
    overlapCommon.setFirstShape(mainBox);
    overlapCommon.setSecondShape(toolA);
    overlapCommon.setBooleanType(BooleanType::Intersection);
    assert(overlapCommon.recompute());
    assert(BRepCheck_Analyzer(overlapCommon.shape()).IsValid());
    assert(std::abs(volumeOf(overlapCommon.shape()) - 4500.0) < 2.0);
}

void testTubeSaddleCutAndRoundTripPersistence()
{
    PartDocument doc;
    auto* bracket = makeBox(doc, -25.0, -15.0, 50.0, 30.0, 20.0, QStringLiteral("Bracket"));
    const double vBracket = volumeOf(bracket->shape()); // 50*30*20 = 30000

    // External Roll Cage Tube cylinder (Ø20 mm, axis along Y at X=0, Z=20 -> half-saddle cut!)
    gp_Ax2 tubeAx(gp_Pnt(0.0, -40.0, 20.0), gp_Dir(0.0, 1.0, 0.0));
    const TopoDS_Shape tubeShape = BRepPrimAPI_MakeCylinder(tubeAx, 10.0, 80.0).Shape();

    CombineBodiesTool tool(&doc);
    ToolContext ctx;
    tool.onActivate(ctx);
    tool.setMainFeatureId(bracket->id());
    tool.clearTools();
    assert(tool.toggleExternalTubeTool(42, tubeShape, QStringLiteral("Main Hoop Ø20")));
    tool.onPropertyChanged(QStringLiteral("operation"), static_cast<int>(BooleanType::Cut));
    assert(tool.validate().valid);
    assert(tool.toolChipLabels().size() == 1);

    auto cmd = tool.commit();
    assert(cmd != nullptr);
    QUndoStack undo;
    undo.push(cmd.release());

    auto* saddle = dynamic_cast<BooleanFeature*>(doc.features().back());
    assert(saddle != nullptr);
    assert(BRepCheck_Analyzer(saddle->shape()).IsValid());
    // Half cylinder removed: 0.5 * pi * 10^2 * 30 = 4712.39 mm^3
    const double expectedVol = vBracket - 0.5 * M_PI * 100.0 * 30.0;
    const double actualVol = volumeOf(saddle->shape());
    assert(std::abs(actualVol - expectedVol) < 15.0);

    // Save & reload .tcproj v2 round-trip (offline without live TubeFrameAssembly -> inline fallback!)
    const QString tmpPath = QDir::temp().filePath(QStringLiteral("tubecad_b3_s1_saddle_test.tcproj"));
    QFile::remove(tmpPath);
    QString err;
    ProjectMetadataV2 meta;
    assert(ProjectSerializerV2::saveToFile(doc, meta, tmpPath, &err));

    PartDocument loaded;
    ProjectMetadataV2 metaOut;
    assert(ProjectSerializerV2::loadFromFile(loaded, metaOut, tmpPath, &err));
    QFile::remove(tmpPath);

    assert(loaded.features().size() == 2);
    auto* loadedBool = dynamic_cast<BooleanFeature*>(loaded.features().back());
    assert(loadedBool != nullptr);
    assert(loadedBool->hasShape());
    assert(loadedBool->externalTubeMemberIds().size() == 1);
    assert(loadedBool->externalTubeMemberIds().front() == 42);
    assert(std::abs(volumeOf(loadedBool->shape()) - actualVol) < 2.0);

    // Dynamic tube rebind: grow tube radius from R=10 to R=12 -> saddle volume decreases further!
    const TopoDS_Shape biggerTube = BRepPrimAPI_MakeCylinder(tubeAx, 12.0, 80.0).Shape();
    assert(loadedBool->rebindExternalToolShape(42, biggerTube));
    loaded.markDirty(loadedBool->id());
    loaded.recompute();
    assert(volumeOf(loadedBool->shape()) < actualVol - 1000.0);

    // FeatureRegistry contract must remain exactly 17 definitions!
    assert(FeatureRegistry::instance().allDefinitions().size() == 17);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testCombineAddSubtractCommonAndKeepTools();
    testTubeSaddleCutAndRoundTripPersistence();
    std::cout << "[PASS] StageB3CombineBodiesTest (Add/Subtract/Common, KeepTools, Multi-Tool, Tube Saddle Cut + Rebind, .tcproj v2/v3, 17-Def Registry)\n";
    return 0;
}
