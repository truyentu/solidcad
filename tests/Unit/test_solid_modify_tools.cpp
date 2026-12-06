// tests/Unit/test_solid_modify_tools.cpp
#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <solid/SolidModifyTools.h>
#include <solid/SolidPatternTransformTools.h>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <gp_Pnt.hxx>

#include <QCoreApplication>
#include <QUndoStack>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <variant>

namespace {

using namespace TubeCAD;

double shapeVolume(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return std::abs(props.Mass());
}

gp_Pnt shapeCentroid(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return props.CentreOfMass();
}

Model::ExtrudeFeature* addBoxExtrude(Model::PartDocument& doc,
                                     double x0, double y0,
                                     double w, double h, double depth)
{
    Model::Sketch* sk = doc.addSketch(Geometry::Plane::XY());
    auto* p1 = sk->addPoint(x0, y0);
    auto* p2 = sk->addPoint(x0 + w, y0);
    auto* p3 = sk->addPoint(x0 + w, y0 + h);
    auto* p4 = sk->addPoint(x0, y0 + h);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p4);
    sk->addLine(p4, p1);
    assert(sk->isClosed());

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(depth);
    Model::ExtrudeFeature* ptr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();
    return ptr;
}

void registerModifyTools(App::CommandRegistry& reg, Model::PartDocument& doc)
{
    reg.registerTool([&doc]() { return std::make_unique<App::OffsetFaceTool>(&doc); });
    reg.registerTool([&doc]() { return std::make_unique<App::ShellTool>(&doc); });
    reg.registerTool([&doc]() { return std::make_unique<App::SplitBodyTool>(&doc); });
    reg.registerTool([&doc]() { return std::make_unique<App::Pattern3DTool>(&doc); });
    reg.registerTool([&doc]() { return std::make_unique<App::TransformBodyTool>(&doc); });
}

void testOffsetFaceTool()
{
    std::cout << "[Test 1] OffsetFaceTool (push top face +5 mm -> 18000 mm^3, Undo -> 12000, Redo -> 18000)..." << std::endl;
    Model::PartDocument doc;
    auto* box = addBoxExtrude(doc, 0.0, 0.0, 40.0, 30.0, 10.0);
    assert(std::abs(shapeVolume(doc.shape()) - 12000.0) < 0.5);

    const int topFaceIdx = Model::OffsetFaceFeature::findFaceIndexByNormal(box->shape(), 0.0, 0.0, 1.0);
    assert(topFaceIdx >= 0);

    App::CommandRegistry reg;
    QUndoStack stack;
    registerModifyTools(reg, doc);
    App::InteractionCoordinator coord(reg, &stack);

    assert(coord.activateTool(QStringLiteral("part.offset_face")));
    coord.handlePropertyChanged(QStringLiteral("faceIndex"), topFaceIdx);
    coord.handlePropertyChanged(QStringLiteral("offsetMm"), 0.0);
    assert(coord.lastValidation().hasErrors());
    assert(!coord.requestCommit());

    coord.handlePropertyChanged(QStringLiteral("offsetMm"), 5.0);
    assert(!coord.lastValidation().hasErrors());
    const auto* metrics = dynamic_cast<const App::ISolidToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr && metrics->liveMetricSeverity() == App::DiagnosticSeverity::Info);

    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    const double volAfter = shapeVolume(doc.shape());
    std::cout << "  [OffsetFaceTool] volAfter=" << volAfter << " mm^3" << std::endl;
    assert(std::abs(volAfter - 18000.0) < 0.5);

    assert(coord.undo());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - 12000.0) < 0.5);

    assert(coord.redo());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - 18000.0) < 0.5);
}

void testShellTool()
{
    std::cout << "[Test 2] ShellTool (40x40x30 box, wall=3 mm -> 16788 mm^3, Undo/Redo)..." << std::endl;
    Model::PartDocument doc;
    addBoxExtrude(doc, 0.0, 0.0, 40.0, 40.0, 30.0);
    assert(std::abs(shapeVolume(doc.shape()) - 48000.0) < 0.5);

    App::CommandRegistry reg;
    QUndoStack stack;
    registerModifyTools(reg, doc);
    App::InteractionCoordinator coord(reg, &stack);

    assert(coord.activateTool(QStringLiteral("part.shell")));
    coord.handlePropertyChanged(QStringLiteral("wallThicknessMm"), 0.0);
    assert(coord.lastValidation().hasErrors());
    assert(!coord.requestCommit());

    coord.handlePropertyChanged(QStringLiteral("wallThicknessMm"), 3.0);
    coord.handlePropertyChanged(QStringLiteral("openFaceIndex"), -1);
    coord.handlePropertyChanged(QStringLiteral("outward"), false);
    assert(!coord.lastValidation().hasErrors());

    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    const double volShell = shapeVolume(doc.shape());
    std::cout << "  [ShellTool] volShell=" << volShell << " mm^3 expected=16788 mm^3" << std::endl;
    assert(std::abs(volShell - 16788.0) / 16788.0 < 1e-4);

    assert(coord.undo());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - 48000.0) < 0.5);

    assert(coord.redo());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - 16788.0) / 16788.0 < 1e-4);
}

void testSplitBodyTool()
{
    std::cout << "[Test 3] SplitBodyTool (60x40x20 across YZ, clampGap=2.0 -> 2 bodies, Undo -> 1, Redo -> 2)..." << std::endl;
    Model::PartDocument doc;
    addBoxExtrude(doc, -30.0, -20.0, 60.0, 40.0, 20.0);
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - 48000.0) < 0.5);

    // Add a user datum plane to verify SplitBodyTool dynamically exposes it in planeChoice.
    doc.addReferencePlane(QStringLiteral("DatumClamp"),
                          Geometry::Plane(Geometry::Point3(5.0, 0.0, 0.0), Geometry::Vector3::unitX()));

    App::CommandRegistry reg;
    QUndoStack stack;
    registerModifyTools(reg, doc);
    App::InteractionCoordinator coord(reg, &stack);

    assert(coord.activateTool(QStringLiteral("part.split_body")));
    const auto schema = coord.activeTool()->propertySchema();
    const auto* planeField = schema.findFieldByKey(QStringLiteral("planeChoice"));
    assert(planeField != nullptr);
    const auto* toggle = std::get_if<App::SegmentedToggleField>(planeField);
    assert(toggle != nullptr && toggle->options.size() == 4);
    assert(toggle->options.contains(QStringLiteral("DatumClamp")));

    coord.handlePropertyChanged(QStringLiteral("planeChoice"), QStringLiteral("Right (YZ)"));
    coord.handlePropertyChanged(QStringLiteral("planeOffsetMm"), 0.0);
    coord.handlePropertyChanged(QStringLiteral("clampGapMm"), 2.0);
    assert(!coord.lastValidation().hasErrors());

    const auto* metrics = dynamic_cast<const App::ISolidToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr);
    assert(metrics->liveMetricText() == QStringLiteral("Split into 2 active bodies | Clamp Gap: 2.0 mm"));

    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeCount() == 2);
    double sumVol = 0.0;
    for (const auto& body : doc.bodyRegistry().activeBodies()) {
        assert(BRepCheck_Analyzer(body.shape).IsValid() == Standard_True);
        sumVol += shapeVolume(body.shape);
    }
    std::cout << "  [SplitBodyTool] activeCount=" << doc.bodyRegistry().activeCount()
              << " sumVol=" << sumVol << " mm^3" << std::endl;
    assert(std::abs(sumVol - 46400.0) / 46400.0 < 1e-4);

    assert(coord.undo());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - 48000.0) < 0.5);

    assert(coord.redo());
    assert(doc.bodyRegistry().activeCount() == 2);
}

void testPattern3DTool()
{
    std::cout << "[Test 4] Pattern3DTool (Mirror + Linear x3 + Circular x4 + Undo/Redo)..." << std::endl;

    // 4a. Mirror across YZ (X=0)
    {
        Model::PartDocument doc;
        addBoxExtrude(doc, 10.0, 0.0, 20.0, 20.0, 10.0);
        App::CommandRegistry reg;
        QUndoStack stack;
        registerModifyTools(reg, doc);
        App::InteractionCoordinator coord(reg, &stack);

        assert(coord.activateTool(QStringLiteral("part.pattern_3d")));
        coord.handlePropertyChanged(QStringLiteral("mode"), QStringLiteral("Mirror"));
        coord.handlePropertyChanged(QStringLiteral("planeOrAxis"), QStringLiteral("YZ (X)"));
        coord.handlePropertyChanged(QStringLiteral("fuseWithParent"), false);
        assert(!coord.lastValidation().hasErrors());
        assert(coord.requestCommit());

        assert(doc.bodyRegistry().activeCount() == 2);
        const auto bodies = doc.bodyRegistry().activeBodies();
        const gp_Pnt mirroredCg = shapeCentroid(bodies[1].shape);
        std::cout << "  [Pattern3D Mirror] activeCount=2 mirroredCg=("
                  << mirroredCg.X() << ", " << mirroredCg.Y() << ", " << mirroredCg.Z() << ")" << std::endl;
        assert(std::abs(mirroredCg.X() - (-20.0)) < 1e-4);

        assert(coord.undo());
        assert(doc.bodyRegistry().activeCount() == 1);
        assert(coord.redo());
        assert(doc.bodyRegistry().activeCount() == 2);

        // Verify Mirror mode maps spacingOrAngle directly to mirror plane offset
        assert(coord.activateTool(QStringLiteral("part.pattern_3d")));
        coord.handlePropertyChanged(QStringLiteral("mode"), QStringLiteral("Mirror"));
        coord.handlePropertyChanged(QStringLiteral("planeOrAxis"), QStringLiteral("YZ (X)"));
        coord.handlePropertyChanged(QStringLiteral("spacingOrAngle"), 50.0);
        const auto* mMetrics = dynamic_cast<const App::ISolidToolMetrics*>(coord.activeTool());
        assert(mMetrics != nullptr && mMetrics->liveMetricText().contains(QStringLiteral("50.0 mm")));
        assert(coord.requestCommit());
        assert(doc.bodyRegistry().activeCount() == 3);
    }

    // 4b. Linear count=3, spacing=30 along X
    {
        Model::PartDocument doc;
        addBoxExtrude(doc, 0.0, 0.0, 10.0, 10.0, 10.0);
        App::CommandRegistry reg;
        QUndoStack stack;
        registerModifyTools(reg, doc);
        App::InteractionCoordinator coord(reg, &stack);

        assert(coord.activateTool(QStringLiteral("part.pattern_3d")));
        coord.handlePropertyChanged(QStringLiteral("mode"), QStringLiteral("Linear"));
        coord.handlePropertyChanged(QStringLiteral("planeOrAxis"), QStringLiteral("YZ (X)"));
        coord.handlePropertyChanged(QStringLiteral("spacingOrAngle"), 30.0);
        coord.handlePropertyChanged(QStringLiteral("count"), 3);
        coord.handlePropertyChanged(QStringLiteral("fuseWithParent"), false);
        assert(!coord.lastValidation().hasErrors());
        assert(coord.requestCommit());

        assert(doc.bodyRegistry().activeCount() == 3);
        double totalVol = 0.0;
        for (const auto& b : doc.bodyRegistry().activeBodies()) {
            assert(BRepCheck_Analyzer(b.shape).IsValid() == Standard_True);
            totalVol += shapeVolume(b.shape);
        }
        std::cout << "  [Pattern3D Linear] activeCount=3 totalVol=" << totalVol << " mm^3" << std::endl;
        assert(std::abs(totalVol - 3000.0) < 1e-3);

        assert(coord.undo());
        assert(doc.bodyRegistry().activeCount() == 1);
        assert(coord.redo());
        assert(doc.bodyRegistry().activeCount() == 3);
    }

    // 4c. Circular count=4 around Z (auto-360 deg)
    {
        Model::PartDocument doc;
        addBoxExtrude(doc, 20.0, -5.0, 10.0, 10.0, 10.0);
        App::CommandRegistry reg;
        QUndoStack stack;
        registerModifyTools(reg, doc);
        App::InteractionCoordinator coord(reg, &stack);

        assert(coord.activateTool(QStringLiteral("part.pattern_3d")));
        coord.handlePropertyChanged(QStringLiteral("mode"), QStringLiteral("Circular"));
        coord.handlePropertyChanged(QStringLiteral("planeOrAxis"), QStringLiteral("XY (Z)"));
        coord.handlePropertyChanged(QStringLiteral("count"), 4);
        assert(!coord.lastValidation().hasErrors());
        assert(coord.requestCommit());
        assert(doc.bodyRegistry().activeCount() == 4);

        assert(coord.undo());
        assert(doc.bodyRegistry().activeCount() == 1);
        assert(coord.redo());
        assert(doc.bodyRegistry().activeCount() == 4);
    }
}

void testTransformBodyTool()
{
    std::cout << "[Test 5] TransformBodyTool (move (10,20,30) + rotZ 90 deg, volume & centroid + Undo/Redo)..." << std::endl;
    Model::PartDocument doc;
    addBoxExtrude(doc, 0.0, 0.0, 30.0, 20.0, 10.0);
    assert(std::abs(shapeVolume(doc.shape()) - 6000.0) < 0.5);
    const gp_Pnt cgBefore = shapeCentroid(doc.shape());
    assert(std::abs(cgBefore.X() - 15.0) < 1e-4 && std::abs(cgBefore.Y() - 10.0) < 1e-4 && std::abs(cgBefore.Z() - 5.0) < 1e-4);

    App::CommandRegistry reg;
    QUndoStack stack;
    registerModifyTools(reg, doc);
    App::InteractionCoordinator coord(reg, &stack);

    assert(coord.activateTool(QStringLiteral("part.transform_body")));
    // All-zero transform rejected
    assert(coord.lastValidation().hasErrors());
    assert(!coord.requestCommit());

    coord.handlePropertyChanged(QStringLiteral("dxMm"), 10.0);
    coord.handlePropertyChanged(QStringLiteral("dyMm"), 20.0);
    coord.handlePropertyChanged(QStringLiteral("dzMm"), 30.0);
    coord.handlePropertyChanged(QStringLiteral("rxDeg"), 0.0);
    coord.handlePropertyChanged(QStringLiteral("ryDeg"), 0.0);
    coord.handlePropertyChanged(QStringLiteral("rzDeg"), 90.0);
    assert(!coord.lastValidation().hasErrors());

    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(doc.shape()) - 6000.0) / 6000.0 < 1e-6);

    const gp_Pnt cgAfter = shapeCentroid(doc.shape());
    std::cout << "  [TransformBodyTool] cgAfter=(" << cgAfter.X() << ", " << cgAfter.Y() << ", " << cgAfter.Z() << ")" << std::endl;
    assert(std::abs(cgAfter.X() - 25.0) < 1e-4);
    assert(std::abs(cgAfter.Y() - 30.0) < 1e-4);
    assert(std::abs(cgAfter.Z() - 35.0) < 1e-4);

    Bnd_Box box;
    BRepBndLib::AddOptimal(doc.shape(), box, Standard_True, Standard_False);
    double xmin = 0, ymin = 0, zmin = 0, xmax = 0, ymax = 0, zmax = 0;
    box.Get(xmin, ymin, zmin, xmax, ymax, zmax);
    // 30x20 rotated 90 deg around Z -> 20x30!
    assert(std::abs((xmax - xmin) - 20.0) < 0.05);
    assert(std::abs((ymax - ymin) - 30.0) < 0.05);
    assert(std::abs((zmax - zmin) - 10.0) < 0.05);

    assert(coord.undo());
    const gp_Pnt cgUndo = shapeCentroid(doc.shape());
    assert(std::abs(cgUndo.X() - 15.0) < 1e-4 && std::abs(cgUndo.Y() - 10.0) < 1e-4 && std::abs(cgUndo.Z() - 5.0) < 1e-4);

    assert(coord.redo());
    const gp_Pnt cgRedo = shapeCentroid(doc.shape());
    assert(std::abs(cgRedo.X() - 25.0) < 1e-4 && std::abs(cgRedo.Y() - 30.0) < 1e-4 && std::abs(cgRedo.Z() - 35.0) < 1e-4);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testOffsetFaceTool();
    testShellTool();
    testSplitBodyTool();
    testPattern3DTool();
    testTransformBodyTool();
    std::cout << "ALL SolidModifyToolsTest assertions PASSED." << std::endl;
    return 0;
}
