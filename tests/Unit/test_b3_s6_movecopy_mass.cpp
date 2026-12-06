// tests/Unit/test_b3_s6_movecopy_mass.cpp
// Stage B-3 Slice B3-S6: Move/Copy Body (Copy N, Point-to-Point, Face Mate Align, Triad delta, .tcproj)
// and Per-Body Mass Properties (single body vs All Active).
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Core/MassPropertiesCalculator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/TransformBodyFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <solid/MoveCopyBodyTool.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QUndoStack>

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace TubeCAD;

namespace {

double shapeVolume(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(s, props);
    return props.Mass();
}

gp_Pnt shapeCentroid(const TopoDS_Shape& s)
{
    GProp_GProps props;
    BRepGProp::VolumeProperties(s, props);
    return props.CentreOfMass();
}

Model::ExtrudeFeature* addBoxExtrude(Model::PartDocument& doc, double x0, double y0, double w, double h, double d)
{
    Model::Sketch* sk = doc.addSketch(Geometry::Plane::XY());
    auto* p0 = sk->addPoint(x0, y0);
    auto* p1 = sk->addPoint(x0 + w, y0);
    auto* p2 = sk->addPoint(x0 + w, y0 + h);
    auto* p3 = sk->addPoint(x0, y0 + h);
    sk->addLine(p0, p1); sk->addLine(p1, p2); sk->addLine(p2, p3); sk->addLine(p3, p0);

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(d);
    Model::ExtrudeFeature* ptr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();
    return ptr;
}

void testCopyCountAndUndoRedo()
{
    std::cout << "[B3-S6.1] TransformBodyTool Copy N=3 (1+3=4 active bodies, Undo/Redo, .tcproj round-trip)..." << std::endl;
    Model::PartDocument doc;
    addBoxExtrude(doc, 0.0, 0.0, 20.0, 20.0, 10.0); // 4000 mm^3, COM (10,10,5)
    assert(doc.bodyRegistry().activeCount() == 1);

    App::CommandRegistry reg;
    QUndoStack stack;
    reg.registerTool([&doc]() { return std::make_unique<App::TransformBodyTool>(&doc); });
    App::InteractionCoordinator coord(reg, &stack);
    assert(coord.activateTool(QStringLiteral("part.transform_body")));

    auto* tool = dynamic_cast<App::TransformBodyTool*>(coord.activeTool());
    assert(tool != nullptr);
    Eigen::Vector3d c0;
    assert(tool->bodyCenterWorld(c0));
    assert(std::abs(c0.x() - 10.0) < 1e-4 && std::abs(c0.y() - 10.0) < 1e-4 && std::abs(c0.z() - 5.0) < 1e-4);

    // Simulate Triad drag + Copy Count = 3
    tool->setTriadDelta(30.0, 0.0, 0.0, 0.0, 0.0, 0.0);
    coord.handlePropertyChanged(QStringLiteral("createCopy"), true);
    coord.handlePropertyChanged(QStringLiteral("copyCount"), 3);
    assert(!tool->replacesTargetBodyInPreview());
    assert(!coord.lastValidation().hasErrors());
    assert(coord.requestCommit());

    assert(doc.bodyRegistry().activeCount() == 4);
    double totalVol = 0.0;
    std::vector<double> cxList;
    for (const auto& b : doc.bodyRegistry().activeBodies()) {
        assert(BRepCheck_Analyzer(b.shape).IsValid() == Standard_True);
        assert(std::abs(shapeVolume(b.shape) - 4000.0) < 0.5);
        totalVol += shapeVolume(b.shape);
        cxList.push_back(shapeCentroid(b.shape).X());
    }
    std::sort(cxList.begin(), cxList.end());
    assert(std::abs(totalVol - 16000.0) < 1.0);
    assert(std::abs(cxList[0] - 10.0) < 1e-3);
    assert(std::abs(cxList[1] - 40.0) < 1e-3);
    assert(std::abs(cxList[2] - 70.0) < 1e-3);
    assert(std::abs(cxList[3] - 100.0) < 1e-3);

    // .tcproj v2 round-trip
    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString path = tmpDir.filePath(QStringLiteral("b3_s6_copy.tcproj"));
    Model::ProjectMetadataV2 meta;
    QString err;
    assert(Model::ProjectSerializerV2::saveToFile(doc, meta, path, &err));

    Model::PartDocument loaded;
    Model::ProjectMetadataV2 loadedMeta;
    assert(Model::ProjectSerializerV2::loadFromFile(loaded, loadedMeta, path, &err));
    assert(loaded.bodyRegistry().activeCount() == 4);
    assert(std::abs(shapeVolume(loaded.shape()) - 16000.0) < 1.0);

    // Undo -> 1, Redo -> 4
    assert(coord.undo());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(coord.redo());
    assert(doc.bodyRegistry().activeCount() == 4);
}

void testPointToPointAndFaceMateAlign()
{
    std::cout << "[B3-S6.2] Point-to-Point Move & Face Mate Align (Opposing vs Coplanar)..." << std::endl;
    // Point-to-Point
    {
        Model::PartDocument doc;
        addBoxExtrude(doc, 0.0, 0.0, 20.0, 20.0, 10.0);
        App::CommandRegistry reg;
        QUndoStack stack;
        reg.registerTool([&doc]() { return std::make_unique<App::TransformBodyTool>(&doc); });
        App::InteractionCoordinator coord(reg, &stack);
        assert(coord.activateTool(QStringLiteral("part.transform_body")));
        auto* tool = dynamic_cast<App::TransformBodyTool*>(coord.activeTool());
        tool->setFromPoint({0.0, 0.0, 0.0}, QStringLiteral("Origin"));
        tool->setToPoint({50.0, 25.0, 10.0}, QStringLiteral("Target"));
        assert(!coord.lastValidation().hasErrors());
        assert(coord.requestCommit());
        const gp_Pnt cg = shapeCentroid(doc.shape());
        assert(std::abs(cg.X() - 60.0) < 1e-3 && std::abs(cg.Y() - 35.0) < 1e-3 && std::abs(cg.Z() - 15.0) < 1e-3);
    }

    // Face Mate Align: opposing (flip=true) vs coplanar (flip=false)
    {
        Model::PartDocument doc;
        auto* box = addBoxExtrude(doc, 0.0, 0.0, 20.0, 20.0, 10.0); // z in [0, 10]
        const Geometry::Plane topFace({10.0, 10.0, 10.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
        const Geometry::Plane targetFace({10.0, 10.0, 40.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});

        Model::TransformBodyFeature oppFeat(doc.nextObjectId());
        oppFeat.setTargetBody(box);
        oppFeat.setAlignEnabled(true);
        oppFeat.setAlignFlipNormal(true);
        oppFeat.setAlignPlanes(topFace, targetFace);
        assert(oppFeat.recompute());
        assert(BRepCheck_Analyzer(oppFeat.shape()).IsValid() == Standard_True);
        const gp_Pnt cgOpp = shapeCentroid(oppFeat.shape());
        std::cout << "  Face Mate opposing COM.z=" << cgOpp.Z() << " (expected 45.0)" << std::endl;
        assert(std::abs(cgOpp.Z() - 45.0) < 1e-3);

        Model::TransformBodyFeature copFeat(doc.nextObjectId());
        copFeat.setTargetBody(box);
        copFeat.setAlignEnabled(true);
        copFeat.setAlignFlipNormal(false);
        copFeat.setAlignPlanes(topFace, targetFace);
        assert(copFeat.recompute());
        const gp_Pnt cgCop = shapeCentroid(copFeat.shape());
        std::cout << "  Face Mate coplanar COM.z=" << cgCop.Z() << " (expected 35.0)" << std::endl;
        assert(std::abs(cgCop.Z() - 35.0) < 1e-3);
    }
}

void testPerBodyMassProperties()
{
    std::cout << "[B3-S6.3] Per-Body Mass Properties (Single Body vs All Active)..." << std::endl;
    Model::PartDocument doc;
    addBoxExtrude(doc, 0.0, 0.0, 20.0, 20.0, 10.0);    // 4 cm^3 -> 31.4 g Steel, COM (10,10,5)
    addBoxExtrude(doc, 100.0, 0.0, 40.0, 20.0, 10.0);  // 8 cm^3 -> 62.8 g Steel, COM (120,10,5)
    assert(doc.bodyRegistry().activeCount() == 2);

    const auto repAll = Model::MassPropertiesCalculator::computeForDocument(doc, 7.85);
    assert(repAll.valid && repAll.solidBodyCount == 2);
    assert(std::abs(repAll.massGrams - 94.2) < 0.05);
    // Weighted COM.x = (4*10 + 8*120) / 12 = 1000 / 12 = 83.3333 mm
    assert(std::abs(repAll.centerOfMassMm.x() - (1000.0 / 12.0)) < 0.05);

    // Measure ONLY Body 1
    const auto& bodies = doc.bodyRegistry().activeBodies();
    const auto repOne = Model::MassPropertiesCalculator::computeForShapes({bodies.front().shape}, 7.85);
    assert(repOne.valid && repOne.solidBodyCount == 1);
    assert(std::abs(repOne.massGrams - 31.4) < 0.05);
    assert(std::abs(repOne.centerOfMassMm.x() - 10.0) < 1e-3);
    std::cout << "  All=" << repAll.massGrams << " g (COM.x=" << repAll.centerOfMassMm.x()
              << "), Single=" << repOne.massGrams << " g (COM.x=" << repOne.centerOfMassMm.x() << ")" << std::endl;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testCopyCountAndUndoRedo();
    testPointToPointAndFaceMateAlign();
    testPerBodyMassProperties();
    std::cout << "PASS: StageB3MoveCopyMassTest" << std::endl;
    return 0;
}
