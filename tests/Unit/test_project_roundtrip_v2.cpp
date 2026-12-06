// tests/Unit/test_project_roundtrip_v2.cpp
#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Solver/Sketch/SketchSolver.h>
#include <solid/ExtrudeCutTool.h>
#include <solid/FilletChamferTool.h>
#include <solid/RevolveTool.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <Interface_Static.hxx>
#include <STEPControl_Controller.hxx>
#include <STEPControl_Reader.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <gp_Ax1.hxx>
#include <gp_Trsf.hxx>

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUndoStack>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

namespace {

using namespace TubeCAD;

constexpr double kPi = 3.14159265358979323846;

double shapeVolume(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return std::abs(props.Mass());
}

int countUnique(const TopoDS_Shape& shape, TopAbs_ShapeEnum type)
{
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, type, map);
    return map.Extent();
}

Geometry::Plane makeOblique37Plane()
{
    gp_Trsf rot;
    rot.SetRotation(gp_Ax1(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(1.0, 1.0, 0.0)), 37.0 * kPi / 180.0);
    const gp_Dir n = gp_Dir(0.0, 0.0, 1.0).Transformed(rot);
    // Deliberately twist xAxis by 22 deg inside the oblique plane to verify 3-arg frame preservation.
    gp_Trsf twist;
    twist.SetRotation(gp_Ax1(gp_Pnt(0.0, 0.0, 0.0), n), 22.0 * kPi / 180.0);
    const gp_Dir x = gp_Dir(1.0, 0.0, 0.0).Transformed(rot).Transformed(twist);
    return Geometry::Plane(
        Geometry::Point3(12.0, -8.0, 17.0),
        Geometry::Vector3(n.X(), n.Y(), n.Z()),
        Geometry::Vector3(x.X(), x.Y(), x.Z()));
}

void assertPlanesEqual(const Geometry::Plane& a, const Geometry::Plane& b, double tol)
{
    assert(a.origin().distanceTo(b.origin()) <= tol);
    assert((a.normal() - b.normal()).length() <= tol);
    assert((a.xAxis() - b.xAxis()).length() <= tol);
    assert((a.yAxis() - b.yAxis()).length() <= tol);
}

struct BuiltBracketResult {
    Geometry::Plane obliquePlane;
    int refPlaneId = -1;
    int sketch1Id = -1;
    int sketch2Id = -1;
    int extrudeId = -1;
    int cutId = -1;
    int filletId = -1;
    double bossVolume = 0.0;
    double afterCutVolume = 0.0;
    double finalVolume = 0.0;
};

BuiltBracketResult buildObliqueBracket(Model::PartDocument& doc, QUndoStack& undoStack)
{
    BuiltBracketResult out;
    doc.setName(QStringLiteral("Oblique37Bracket"));
    out.obliquePlane = makeOblique37Plane();
    out.refPlaneId = doc.addReferencePlane(QStringLiteral("Oblique37"), out.obliquePlane);

    // Sketch 1: Perturbed 40x20 rectangle solved via SolveSpace to DOF == 0
    auto* sk1 = doc.addSketch(out.obliquePlane);
    sk1->setName(QStringLiteral("BaseRectSketch"));
    out.sketch1Id = sk1->id();
    auto* p1 = sk1->addPoint(0.0, 0.0);
    auto* p2 = sk1->addPoint(35.0, 3.0);
    auto* p3 = sk1->addPoint(38.0, 23.0);
    auto* p4 = sk1->addPoint(-2.0, 18.0);
    auto* l1 = sk1->addLine(p1, p2);
    auto* l2 = sk1->addLine(p2, p3);
    auto* l3 = sk1->addLine(p3, p4);
    auto* l4 = sk1->addLine(p4, p1);

    assert(sk1->addFixedConstraint(p1->id()) > 0);
    assert(sk1->addHorizontalConstraint(l1->id()) > 0);
    assert(sk1->addVerticalConstraint(l2->id()) > 0);
    assert(sk1->addHorizontalConstraint(l3->id()) > 0);
    assert(sk1->addVerticalConstraint(l4->id()) > 0);
    assert(sk1->addDistanceConstraint(p1->id(), p2->id(), 40.0) > 0);
    assert(sk1->addDistanceConstraint(p2->id(), p3->id(), 20.0) > 0);
    assert(sk1->solve());
    assert(sk1->degreesOfFreedom() == 0);
    assert(sk1->constraints().size() == 7);

    // Register solid tools on unified CommandRegistry + InteractionCoordinator + QUndoStack
    App::CommandRegistry registry;
    assert(registry.registerTool([&doc]() { return std::make_unique<App::ExtrudeCutTool>(&doc, false); }));
    assert(registry.registerTool([&doc]() { return std::make_unique<App::ExtrudeCutTool>(&doc, true); }));
    assert(registry.registerTool([&doc]() { return std::make_unique<App::RevolveTool>(&doc); }));
    assert(registry.registerTool([&doc]() { return std::make_unique<App::FilletChamferTool>(&doc, false); }));
    assert(registry.registerTool([&doc]() { return std::make_unique<App::FilletChamferTool>(&doc, true); }));

    App::InteractionCoordinator coord(registry, &undoStack);

    // Step 1: Boss Symmetric Extrude depth=16 -> 40*20*16 = 12800.0 mm^3
    assert(coord.activateTool(QStringLiteral("part.extrude")));
    coord.handlePropertyChanged(QStringLiteral("direction"), 1); // Symmetric
    coord.handlePropertyChanged(QStringLiteral("depth"), QStringLiteral("16 mm"));
    assert(!coord.lastValidation().hasErrors());
    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeCount() == 1);
    out.bossVolume = shapeVolume(doc.shape());
    assert(std::abs(out.bossVolume - 12800.0) <= 1e-2);
    out.extrudeId = doc.features().back()->id();

    // Step 2: Sketch 2 (Circle R=4 on oblique 37 deg) + ThroughAll Cut
    auto* sk2 = doc.addSketch(out.obliquePlane);
    sk2->setName(QStringLiteral("ThroughHoleSketch"));
    out.sketch2Id = sk2->id();
    auto* center = sk2->addPoint(20.0, 10.0);
    auto* circle = sk2->addCircle(center, 4.0);
    assert(sk2->addFixedConstraint(center->id()) > 0);
    assert(sk2->addRadiusConstraint(circle->id(), 4.0) > 0);
    assert(sk2->solve());
    assert(sk2->degreesOfFreedom() == 0);

    assert(coord.activateTool(QStringLiteral("part.cut_extrude")));
    coord.handlePropertyChanged(QStringLiteral("throughAll"), true);
    assert(!coord.lastValidation().hasErrors());
    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(doc.bodyRegistry().consumedCount() == 1);
    out.afterCutVolume = shapeVolume(doc.shape());
    const double expectedCutVol = 12800.0 - kPi * 16.0 * 16.0;
    assert(std::abs(out.afterCutVolume - expectedCutVol) <= 0.2);
    out.cutId = doc.features().back()->id();

    // Step 3: Fillet R=1.5 across all edges
    assert(coord.activateTool(QStringLiteral("part.fillet")));
    coord.handlePropertyChanged(QStringLiteral("size"), 1.5);
    coord.handlePropertyChanged(QStringLiteral("allEdges"), true);
    assert(!coord.lastValidation().hasErrors());
    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(doc.bodyRegistry().consumedCount() == 2);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid());
    out.finalVolume = shapeVolume(doc.shape());
    assert(out.finalVolume < out.afterCutVolume - 5.0);
    assert(out.finalVolume > 10000.0);
    out.filletId = doc.features().back()->id();

    return out;
}

void runFullTestSuites()
{
    Solver::SketchSolver probe;
    assert(probe.hasSolveSpaceBackend());

    QTemporaryDir tempDir;
    assert(tempDir.isValid());

    // Create a dummy scan marker file in tempDir so relative-path resolution can also be verified
    const QString dummyScanPath = tempDir.filePath(QStringLiteral("scan_ref_sample.stl"));
    {
        QFile f(dummyScanPath);
        assert(f.open(QIODevice::WriteOnly));
        f.write("solid dummy\nendsolid dummy\n");
    }

    // === Suite 1: Oblique 37 deg + Unified QUndoStack + .tcproj Save/Load Round-Trip ===
    std::cout << "[Suite 1] Oblique 37 deg bracket + Undo/Redo 2 steps + .tcproj v2 round-trip..." << std::endl;
    Model::PartDocument doc;
    QUndoStack undoStack;
    const BuiltBracketResult built = buildObliqueBracket(doc, undoStack);

    // Undo 2 steps (Fillet -> Cut -> Boss Symmetric Extrude 12800.0 mm^3)
    assert(undoStack.count() == 3);
    assert(undoStack.canUndo());
    undoStack.undo(); // back to Cut
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - built.afterCutVolume) <= 1e-2);

    assert(undoStack.canUndo());
    undoStack.undo(); // back to Boss Symmetric Extrude
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - 12800.0) <= 1e-2);

    // Redo 2 steps -> exact V_final restored
    assert(undoStack.canRedo());
    undoStack.redo();
    assert(undoStack.canRedo());
    undoStack.redo();
    assert(doc.bodyRegistry().activeCount() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - built.finalVolume) <= 1e-3);

    // Save .tcproj with ScanRef & TopoRef metadata
    const QString tcprojPath = tempDir.filePath(QStringLiteral("oblique_bracket.tcproj"));
    Model::ProjectMetadataV2 saveMeta;
    saveMeta.scanRef.filePath = dummyScanPath;
    saveMeta.scanRef.originalTriangles = 1200000;
    saveMeta.scanRef.displayTriangles = 380000;
    saveMeta.topoRefs.push_back(Model::TopoRefResolver::capturePrismCapRef(
        doc.bodyRegistry().activeBodies().front().bodyId,
        built.filletId,
        Model::TopoRole::TopCap,
        doc.shape(),
        built.obliquePlane.normal()));

    QString saveErr;
    assert(Model::ProjectSerializerV2::saveToFile(doc, saveMeta, tcprojPath, &saveErr));
    assert(saveErr.isEmpty());
    assert(QFile::exists(tcprojPath));

    // Load into a completely empty fresh PartDocument
    Model::PartDocument reloadedDoc;
    Model::ProjectMetadataV2 loadMeta;
    QString loadErr;
    assert(Model::ProjectSerializerV2::loadFromFile(reloadedDoc, loadMeta, tcprojPath, &loadErr));
    assert(loadErr.isEmpty());

    reloadedDoc.rebuild();
    assert(reloadedDoc.bodyRegistry().activeCount() == 1);
    assert(BRepCheck_Analyzer(reloadedDoc.shape()).IsValid());
    const double reloadedVol = shapeVolume(reloadedDoc.shape());
    assert(std::abs(reloadedVol - built.finalVolume) <= 1e-3);

    // Verify exact oblique 37 deg reference plane & sketch frame (zero axis twist!)
    const auto* reloadedRefPlane = reloadedDoc.referencePlane(built.refPlaneId);
    assert(reloadedRefPlane != nullptr);
    assert(reloadedRefPlane->name == QStringLiteral("Oblique37"));
    assertPlanesEqual(reloadedRefPlane->plane, built.obliquePlane, 1e-9);

    auto* reloadedSk1 = reloadedDoc.sketch(built.sketch1Id);
    assert(reloadedSk1 != nullptr);
    assertPlanesEqual(reloadedSk1->plane(), built.obliquePlane, 1e-9);
    assert(reloadedSk1->solve());
    assert(reloadedSk1->degreesOfFreedom() == 0);
    assert(reloadedSk1->constraints().size() == 7);

    auto* reloadedSk2 = reloadedDoc.sketch(built.sketch2Id);
    assert(reloadedSk2 != nullptr);
    assertPlanesEqual(reloadedSk2->plane(), built.obliquePlane, 1e-9);
    assert(reloadedSk2->solve());
    assert(reloadedSk2->degreesOfFreedom() == 0);

    // Verify timeline features & metadata preserved
    assert(reloadedDoc.featureCount() == 3);
    assert(reloadedDoc.feature(built.extrudeId) != nullptr);
    assert(reloadedDoc.feature(built.extrudeId)->typeName() == QStringLiteral("ExtrudeFeature"));
    assert(reloadedDoc.feature(built.cutId) != nullptr);
    assert(reloadedDoc.feature(built.cutId)->typeName() == QStringLiteral("CutExtrudeFeature"));
    assert(reloadedDoc.feature(built.filletId) != nullptr);
    assert(reloadedDoc.feature(built.filletId)->typeName() == QStringLiteral("FilletFeature"));
    assert(loadMeta.scanRef.filePath == dummyScanPath);
    assert(loadMeta.scanRef.relativePath == QStringLiteral("scan_ref_sample.stl"));
    assert(loadMeta.scanRef.originalTriangles == 1200000);
    assert(loadMeta.scanRef.displayTriangles == 380000);
    assert(loadMeta.topoRefs.size() == 1);

    // Verify relative-path ScanRef fallback when stored absolute path is missing
    {
        QJsonObject movedJson = Model::ProjectSerializerV2::serializeToJson(doc, saveMeta, tcprojPath);
        QJsonObject scanObj = movedJson.value(QStringLiteral("scanRef")).toObject();
        scanObj[QStringLiteral("filePath")] = QStringLiteral("Z:/nonexistent_drive_path/scan_ref_sample.stl");
        movedJson[QStringLiteral("scanRef")] = scanObj;
        Model::PartDocument relDoc;
        Model::ProjectMetadataV2 relMeta;
        assert(Model::ProjectSerializerV2::deserializeFromJson(movedJson, relDoc, relMeta, tcprojPath));
        assert(QFileInfo(relMeta.scanRef.filePath).canonicalFilePath() == QFileInfo(dummyScanPath).canonicalFilePath());
    }

    // === Suite 2: StepPartExporter + OCCT STEPControl_Reader Readback ===
    std::cout << "[Suite 2] StepPartExporter active-body export & OCCT STEPControl_Reader readback..." << std::endl;
    const QString stepPath = tempDir.filePath(QStringLiteral("reloaded_bracket.step"));
    const auto exportRes = Model::StepPartExporter::exportDocument(reloadedDoc, stepPath);
    assert(exportRes.ok);
    assert(exportRes.exportedBodyCount == 1);
    assert(std::abs(exportRes.totalVolumeMm3 - built.finalVolume) <= 1e-3);
    assert(QFile::exists(stepPath));

    STEPControl_Reader reader;
    const QByteArray encodedStep = QFile::encodeName(stepPath);
    assert(reader.ReadFile(encodedStep.constData()) == IFSelect_RetDone);
    assert(reader.TransferRoots() > 0);
    const TopoDS_Shape stepShape = reader.OneShape();
    assert(!stepShape.IsNull());
    assert(countUnique(stepShape, TopAbs_SOLID) == 1);
    assert(BRepCheck_Analyzer(stepShape).IsValid());
    assert(std::abs(shapeVolume(stepShape) - built.finalVolume) <= 1e-2);

    // === Suite 3: Negative / Corruption / Empty-Document Error Guards ===
    std::cout << "[Suite 3] Negative cases: corrupt JSON, schemaVersion 99, missing file, empty STEP export..." << std::endl;
    const int featuresBeforeNegative = reloadedDoc.featureCount();
    const double volBeforeNegative = shapeVolume(reloadedDoc.shape());

    // 3a. Corrupt JSON
    const QString corruptPath = tempDir.filePath(QStringLiteral("corrupt.tcproj"));
    {
        QFile f(corruptPath);
        assert(f.open(QIODevice::WriteOnly));
        f.write("{ broken json !!!");
    }
    QString err;
    Model::ProjectMetadataV2 badMeta;
    assert(!Model::ProjectSerializerV2::loadFromFile(reloadedDoc, badMeta, corruptPath, &err));
    assert(!err.isEmpty());
    assert(reloadedDoc.featureCount() == featuresBeforeNegative);
    assert(std::abs(shapeVolume(reloadedDoc.shape()) - volBeforeNegative) <= 1e-6);

    // 3b. Unsupported schemaVersion = 99
    const QString badVerPath = tempDir.filePath(QStringLiteral("schema99.tcproj"));
    {
        QFile f(badVerPath);
        assert(f.open(QIODevice::WriteOnly));
        f.write(R"({"schemaVersion": 99, "format": "TubeCAD.Project.v2", "document": {"name": "Bad"}})");
    }
    err.clear();
    assert(!Model::ProjectSerializerV2::loadFromFile(reloadedDoc, badMeta, badVerPath, &err));
    assert(!err.isEmpty());
    assert(reloadedDoc.featureCount() == featuresBeforeNegative);

    // 3c. Missing file
    err.clear();
    assert(!Model::ProjectSerializerV2::loadFromFile(
        reloadedDoc, badMeta, tempDir.filePath(QStringLiteral("does_not_exist.tcproj")), &err));
    assert(!err.isEmpty());
    assert(reloadedDoc.featureCount() == featuresBeforeNegative);

    // 3d. Empty document STEP export
    Model::PartDocument emptyDoc;
    const auto emptyExport = Model::StepPartExporter::exportDocument(
        emptyDoc, tempDir.filePath(QStringLiteral("empty.step")));
    assert(!emptyExport.ok);
    assert(emptyExport.exportedBodyCount == 0);
    assert(!emptyExport.errorMessage.isEmpty());

    // === Suite 4: Batch 04 Hardening Regressions (Cycles, Dangling Refs, Out-of-Order, Gapped Sketch IDs, STEP Unit/Dir) ===
    std::cout << "[Suite 4] Hardening regressions: cycles, dangling refs, gapped sketch IDs, STEP unit/dir..." << std::endl;
    auto parseObj = [](const char* raw) -> QJsonObject {
        return QJsonDocument::fromJson(QByteArray(raw)).object();
    };

    // 4a. Cyclic feature JSON (Fillet 10 -> Fillet 11 -> Fillet 10) must fail & leave populated doc untouched
    const QJsonObject cyclicJson = parseObj(R"({
        "schemaVersion": 2, "format": "TubeCAD.Project.v2", "document": {"name": "Cyclic"},
        "features": [
            {"id": 10, "name": "FilletA", "type": "FilletFeature", "baseFeatureId": 11, "radius": 1.0, "filletAllEdges": true},
            {"id": 11, "name": "FilletB", "type": "FilletFeature", "baseFeatureId": 10, "radius": 1.0, "filletAllEdges": true}
        ]
    })");
    err.clear();
    assert(!Model::ProjectSerializerV2::deserializeFromJson(cyclicJson, reloadedDoc, badMeta, QString(), &err));
    assert(!err.isEmpty());
    assert(reloadedDoc.featureCount() == featuresBeforeNegative);
    assert(std::abs(shapeVolume(reloadedDoc.shape()) - volBeforeNegative) <= 1e-6);

    // 4b. Dangling sketch & dangling feature references must fail & leave populated doc untouched
    const QJsonObject danglingSketchJson = parseObj(R"({
        "schemaVersion": 2, "format": "TubeCAD.Project.v2", "document": {"name": "DanglingSketch"},
        "features": [
            {"id": 10, "name": "Ext", "type": "ExtrudeFeature", "sketchId": 999, "depth": 10.0}
        ]
    })");
    err.clear();
    assert(!Model::ProjectSerializerV2::deserializeFromJson(danglingSketchJson, reloadedDoc, badMeta, QString(), &err));
    assert(!err.isEmpty());
    assert(reloadedDoc.featureCount() == featuresBeforeNegative);
    assert(std::abs(shapeVolume(reloadedDoc.shape()) - volBeforeNegative) <= 1e-6);

    const QJsonObject danglingFeatJson = parseObj(R"({
        "schemaVersion": 2, "format": "TubeCAD.Project.v2", "document": {"name": "DanglingFeat"},
        "features": [
            {"id": 10, "name": "Fil", "type": "FilletFeature", "baseFeatureId": 888, "radius": 1.0}
        ]
    })");
    err.clear();
    assert(!Model::ProjectSerializerV2::deserializeFromJson(danglingFeatJson, reloadedDoc, badMeta, QString(), &err));
    assert(!err.isEmpty());
    assert(reloadedDoc.featureCount() == featuresBeforeNegative);
    assert(std::abs(shapeVolume(reloadedDoc.shape()) - volBeforeNegative) <= 1e-6);

    // 4c. Out-of-order JSON features (Fillet -> Cut -> Extrude) still consume base bodies topologically
    {
        QJsonObject reversedJson = Model::ProjectSerializerV2::serializeToJson(doc, saveMeta, tcprojPath);
        const QJsonArray origFeats = reversedJson.value(QStringLiteral("features")).toArray();
        QJsonArray revFeats;
        for (int i = origFeats.size() - 1; i >= 0; --i) revFeats.append(origFeats.at(i));
        reversedJson[QStringLiteral("features")] = revFeats;
        Model::PartDocument revDoc;
        Model::ProjectMetadataV2 revMeta;
        err.clear();
        assert(Model::ProjectSerializerV2::deserializeFromJson(reversedJson, revDoc, revMeta, tcprojPath, &err));
        assert(revDoc.bodyRegistry().activeCount() == 1);
        assert(revDoc.bodyRegistry().consumedCount() == 2);
        assert(std::abs(shapeVolume(revDoc.shape()) - built.finalVolume) <= 1e-3);
    }

    // 4d. Gapped Sketch IDs (1, 3, 5): missing ID 2 rejected, removeConstraint(missingId) preserves living constraints
    {
        Model::Sketch gapped(1, Geometry::Plane::XY());
        assert(gapped.addPointWithId(1, 0.0, 0.0) != nullptr);
        assert(gapped.addPointWithId(3, 20.0, 0.0) != nullptr);
        assert(gapped.addPointWithId(5, 20.0, 10.0) != nullptr);
        assert(gapped.addFixedConstraint(2) == -1);
        assert(gapped.addDistanceConstraint(1, 2, 10.0) == -1);
        assert(gapped.addConstraintRecord({5, Solver::ConstraintType::Fixed, 1, -1, 0.0}) == 5);
        assert(gapped.addConstraintRecord({7, Solver::ConstraintType::Distance, 1, 3, 25.0}) == 7);
        assert(gapped.constraints().size() == 2);
        // ID 1 collides with SolveSpace internal solver ID of constraint 5; must return false & keep constraint 5 alive.
        assert(!gapped.removeConstraint(1));
        assert(!gapped.removeConstraint(999));
        assert(gapped.constraints().size() == 2);
        assert(gapped.solve());
        auto* p3 = static_cast<Model::SketchPoint*>(gapped.entity(3));
        assert(p3 != nullptr && std::abs(std::hypot(p3->x(), p3->y()) - 25.0) <= 1e-4);
    }

    // 4e. StepPartExporter rejects "??" unit & directory path and preserves prior write.step.unit
    {
        STEPControl_Controller::Init();
        assert(Interface_Static::SetCVal("write.step.unit", "INCH") == Standard_True);
        Model::StepExportOptions badUnitOpts;
        badUnitOpts.unit = QStringLiteral("??");
        const auto badUnitRes = Model::StepPartExporter::exportDocument(
            reloadedDoc, tempDir.filePath(QStringLiteral("bad_unit.step")), badUnitOpts);
        assert(!badUnitRes.ok && badUnitRes.exportedBodyCount == 0 && !badUnitRes.errorMessage.isEmpty());
        assert(QString::fromLatin1(Interface_Static::CVal("write.step.unit")) == QLatin1String("INCH"));

        const auto dirRes = Model::StepPartExporter::exportDocument(reloadedDoc, tempDir.path());
        assert(!dirRes.ok && dirRes.exportedBodyCount == 0 && !dirRes.errorMessage.isEmpty());
        assert(QString::fromLatin1(Interface_Static::CVal("write.step.unit")) == QLatin1String("INCH"));

        const auto okRestoreRes = Model::StepPartExporter::exportDocument(
            reloadedDoc, tempDir.filePath(QStringLiteral("restore_unit.step")));
        assert(okRestoreRes.ok && okRestoreRes.exportedBodyCount == 1);
        assert(QString::fromLatin1(Interface_Static::CVal("write.step.unit")) == QLatin1String("INCH"));
        Interface_Static::SetCVal("write.step.unit", "MM");
    }

    std::cout << "PASS: ProjectRoundTripV2Test (all 4 suites passed; V_final="
              << built.finalVolume << " mm^3)." << std::endl;
}

int writeDemoProject(const QString& tcprojPath, const QString& stlPath)
{
    Model::PartDocument doc;
    QUndoStack undoStack;
    const BuiltBracketResult built = buildObliqueBracket(doc, undoStack);

    Model::ProjectMetadataV2 meta;
    if (!stlPath.isEmpty()) {
        meta.scanRef.filePath = QFileInfo(stlPath).absoluteFilePath();
    }
    meta.topoRefs.push_back(Model::TopoRefResolver::capturePrismCapRef(
        doc.bodyRegistry().activeBodies().front().bodyId,
        built.filletId, Model::TopoRole::TopCap, doc.shape(), built.obliquePlane.normal()));

    QString err;
    if (!Model::ProjectSerializerV2::saveToFile(doc, meta, tcprojPath, &err)) {
        std::cerr << "FAIL: Could not write demo project: " << err.toStdString() << std::endl;
        return 1;
    }

    Model::PartDocument verifyDoc;
    Model::ProjectMetadataV2 verifyMeta;
    if (!Model::ProjectSerializerV2::loadFromFile(verifyDoc, verifyMeta, tcprojPath, &err)) {
        std::cerr << "FAIL: Demo project failed reload verification: " << err.toStdString() << std::endl;
        return 1;
    }
    const double vol = shapeVolume(verifyDoc.shape());
    assert(std::abs(vol - built.finalVolume) <= 1e-3);
    std::cout << "WROTE DEMO: " << tcprojPath.toStdString()
              << " (activeBodies=" << verifyDoc.bodyRegistry().activeCount()
              << ", volume=" << vol << " mm^3)" << std::endl;
    return 0;
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() >= 3 && args.at(1) == QLatin1String("--write-demo")) {
        const QString stlArg = (args.size() >= 4) ? args.at(3) : QString();
        return writeDemoProject(args.at(2), stlArg);
    }

    runFullTestSuites();
    return 0;
}
