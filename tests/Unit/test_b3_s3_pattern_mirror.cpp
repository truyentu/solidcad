// tests/Unit/test_b3_s3_pattern_mirror.cpp
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FeaturePatternOps.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <solid/Mirror3DTool.h>
#include <solid/SolidPatternTransformTools.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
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
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return p.Mass();
}

Eigen::Vector3d centerOf(const TopoDS_Shape& s)
{
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    const gp_Pnt c = p.CentreOfMass();
    return {c.X(), c.Y(), c.Z()};
}

ExtrudeFeature* makeBox(PartDocument& doc, double x0, double y0, double w, double h, double depth, const QString& name)
{
    auto* sk = doc.addSketch(Plane::XY());
    auto* p0 = sk->addPoint(x0, y0);
    auto* p1 = sk->addPoint(x0 + w, y0);
    auto* p2 = sk->addPoint(x0 + w, y0 + h);
    auto* p3 = sk->addPoint(x0, y0 + h);
    sk->addLine(p0, p1); sk->addLine(p1, p2); sk->addLine(p2, p3); sk->addLine(p3, p0);
    sk->recompute();
    auto ext = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(depth);
    ext->setName(name);
    ext->setMergeResult(false);
    auto* raw = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();
    return raw;
}

void testCircularPatternOffOriginAndEqualVsInstanceSpacing()
{
    // Box centered at (100, 40, 5), rotate around off-origin axis (80, 40, 0) +Z (radius = 20 mm!)
    PartDocument doc;
    makeBox(doc, 95.0, 35.0, 10.0, 10.0, 10.0, QStringLiteral("Lug"));

    QUndoStack undo;
    Pattern3DTool tool(&doc);
    ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("patternType"), 1); // Circular
    tool.setPickedAxis3D(Point3(80.0, 40.0, 0.0), Vector3::unitZ(), QStringLiteral("Cyl @ (80,40,0)"));
    tool.onPropertyChanged(QStringLiteral("equalSpacing"), 1); // Equal spacing 360/4 = 90 deg
    tool.onPropertyChanged(QStringLiteral("spacingOrAngle"), 360.0);
    tool.onPropertyChanged(QStringLiteral("count"), 4);
    assert(tool.validate().valid);

    auto cmd = tool.commit();
    assert(cmd != nullptr);
    undo.push(cmd.release());

    assert(doc.bodyRegistry().activeCount() == 4);
    const auto bodies = doc.bodyRegistry().activeBodies();
    // Copy 1 (+90 deg around (80,40)): (100,40) -> (80, 60)
    // Copy 2 (+180 deg around (80,40)): (100,40) -> (60, 40)
    // Copy 3 (+270 deg around (80,40)): (100,40) -> (80, 20)
    const auto c1 = centerOf(bodies[1].shape);
    const auto c2 = centerOf(bodies[2].shape);
    const auto c3 = centerOf(bodies[3].shape);
    assert((c1 - Eigen::Vector3d(80.0, 60.0, 5.0)).norm() < 1e-3);
    assert((c2 - Eigen::Vector3d(60.0, 40.0, 5.0)).norm() < 1e-3);
    assert((c3 - Eigen::Vector3d(80.0, 20.0, 5.0)).norm() < 1e-3);

    // Instance Spacing mode: 3 instances with 30 deg step -> +30 deg, +60 deg (NOT 30/2 = 15 deg!)
    undo.undo();
    assert(doc.bodyRegistry().activeCount() == 1);
    Pattern3DTool stepTool(&doc);
    stepTool.onActivate(ctx);
    stepTool.onPropertyChanged(QStringLiteral("patternType"), 1);
    stepTool.setPickedAxis3D(Point3(80.0, 40.0, 0.0), Vector3::unitZ(), QStringLiteral("Cyl"));
    stepTool.onPropertyChanged(QStringLiteral("equalSpacing"), 0); // Instance Spacing
    stepTool.onPropertyChanged(QStringLiteral("spacingOrAngle"), 30.0);
    stepTool.onPropertyChanged(QStringLiteral("count"), 3);
    auto cmd2 = stepTool.commit();
    assert(cmd2 != nullptr);
    undo.push(cmd2.release());
    assert(doc.bodyRegistry().activeCount() == 3);
    const auto s2 = centerOf(doc.bodyRegistry().activeBodies()[2].shape);
    // +60 deg around (80, 40) at radius 20 -> (80 + 20*cos60, 40 + 20*sin60) = (90, 57.3205)
    assert(std::abs(s2.x() - 90.0) < 1e-3);
    assert(std::abs(s2.y() - (40.0 + 20.0 * std::sqrt(3.0) * 0.5)) < 1e-3);
}

void testLinear2DGridWithSkippedInstances()
{
    PartDocument doc;
    makeBox(doc, 0.0, 0.0, 10.0, 10.0, 10.0, QStringLiteral("Tile"));

    Pattern3DTool tool(&doc);
    ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("patternType"), 0); // Linear
    tool.onPropertyChanged(QStringLiteral("spacingOrAngle"), 20.0);
    tool.onPropertyChanged(QStringLiteral("count"), 3);
    tool.onPropertyChanged(QStringLiteral("dir2Enabled"), true);
    tool.onPropertyChanged(QStringLiteral("spacing2Mm"), 25.0);
    tool.onPropertyChanged(QStringLiteral("count2"), 2);
    // 3x2 = 6 total instances (indices 0..5). Skip indices 2 and 4 -> 4 active bodies remain!
    assert(tool.toggleSkippedInstance(2));
    assert(tool.toggleSkippedInstance(4));
    assert(tool.skipChipLabels().size() == 2);

    auto cmd = tool.commit();
    assert(cmd != nullptr);
    QUndoStack undo;
    undo.push(cmd.release());
    assert(doc.bodyRegistry().activeCount() == 4);
}

void testDedicatedMirror3DToolHasNoCountAndFeatureScopePattern()
{
    PartDocument doc;
    auto* plate = makeBox(doc, -50.0, -50.0, 100.0, 100.0, 10.0, QStringLiteral("Plate"));
    const double vPlate = volumeOf(plate->shape()); // 100000

    // Verify dedicated Mirror3DTool schema has NO 'count' field!
    Mirror3DTool mirTool(&doc);
    assert(mirTool.propertySchema().findFieldByKey(QStringLiteral("count")) == nullptr);

    // Add 1 M10 through-hole (Ø11 mm) at (25, 0, 10)
    auto hw = std::make_unique<HoleWizardFeature>(doc.nextObjectId());
    hw->setTargetBody(plate);
    hw->setBoltSize(QStringLiteral("M10"));
    hw->setHoleType(HoleType::Simple);
    hw->setEntryPoint({25.0, 0.0, 10.0});
    hw->setHoleAxis({0.0, 0.0, -1.0});
    hw->setThroughAll(true);
    auto* hwPtr = hw.get();
    doc.addFeature(std::move(hw));
    doc.recompute();
    const double vOneHole = volumeOf(hwPtr->shape());
    const double singleHoleVol = vPlate - vOneHole; // pi * 5.5^2 * 10 = ~950.33 mm^3
    assert(singleHoleVol > 900.0 && singleHoleVol < 1000.0);

    // Feature-Scope Circular Pattern: 4 holes around origin (0,0,0) +Z -> total 4 holes on 1 single plate body!
    Pattern3DTool patTool(&doc);
    ToolContext ctx;
    patTool.onActivate(ctx);
    patTool.onPropertyChanged(QStringLiteral("patternType"), 1); // Circular
    patTool.onPropertyChanged(QStringLiteral("scope"), 1);       // Features
    patTool.onPropertyChanged(QStringLiteral("targetFeatureId"), hwPtr->id());
    assert(patTool.toggleSeedFeatureId(hwPtr->id()));
    patTool.setPickedAxis3D(Point3(0.0, 0.0, 0.0), Vector3::unitZ(), QStringLiteral("Z Center"));
    patTool.onPropertyChanged(QStringLiteral("spacingOrAngle"), 360.0);
    patTool.onPropertyChanged(QStringLiteral("count"), 4);
    assert(patTool.validate().valid);

    QUndoStack undo;
    auto cmd = patTool.commit();
    assert(cmd != nullptr);
    undo.push(cmd.release());

    assert(doc.bodyRegistry().activeCount() == 1);
    const double vFourHoles = volumeOf(doc.bodyRegistry().activeBodies().front().shape);
    assert(BRepCheck_Analyzer(doc.bodyRegistry().activeBodies().front().shape).IsValid());
    // 4 holes removed total!
    assert(std::abs((vPlate - vFourHoles) - 4.0 * singleHoleVol) < 15.0);

    // Save & reload .tcproj v2 round-trip preserving Feature-Scope Pattern3D!
    const QString tmpPath = QDir::temp().filePath(QStringLiteral("tubecad_b3_s3_pattern_test.tcproj"));
    QFile::remove(tmpPath);
    QString err;
    ProjectMetadataV2 meta;
    assert(ProjectSerializerV2::saveToFile(doc, meta, tmpPath, &err));

    PartDocument loaded;
    ProjectMetadataV2 metaOut;
    assert(ProjectSerializerV2::loadFromFile(loaded, metaOut, tmpPath, &err));
    QFile::remove(tmpPath);

    assert(loaded.bodyRegistry().activeCount() == 1);
    assert(std::abs(volumeOf(loaded.bodyRegistry().activeBodies().front().shape) - vFourHoles) < 2.0);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testCircularPatternOffOriginAndEqualVsInstanceSpacing();
    testLinear2DGridWithSkippedInstances();
    testDedicatedMirror3DToolHasNoCountAndFeatureScopePattern();
    std::cout << "[PASS] StageB3PatternMirrorTest (Circular Off-Origin, Instance vs Equal Spacing, Linear 2D + Skip, Separate Mirror3D No-Count, Feature-Scope Pattern + .tcproj)\n";
    return 0;
}
