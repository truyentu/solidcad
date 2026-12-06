#include <core/import/step/StepBRepImporter.h>
#include <core/import/step/StepOnlyTubeUnfolder.h>
#include <core/import/step/StepTubeBRepAnalyzer.h>

#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRep_Builder.hxx>
#include <BRepLib.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <GCE2d_MakeSegment.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Surface.hxx>
#include <STEPControl_Writer.hxx>
#include <STEPControl_StepModelType.hxx>
#include <TopoDS_Compound.hxx>

#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <cassert>
#include <cstdlib>
#include <iostream>
#include <vector>

#undef assert
#define assert(condition) \
    do { \
        if (!(condition)) { \
            std::cerr << "Assertion failed: " #condition << " at " << __FILE__ << ":" << __LINE__ << "\n"; \
            std::exit(1); \
        } \
    } while (false)

namespace {

TopoDS_Wire makePcurveWire(const std::vector<gp_Pnt2d>& points,
                           const Handle(Geom_CylindricalSurface)& surface) {
    Handle(Geom_Surface) baseSurface = surface;
    BRepBuilderAPI_MakeWire wireMaker;
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        GCE2d_MakeSegment segmentMaker(points[i], points[i + 1]);
        Handle(Geom2d_Curve) curve = segmentMaker.Value();
        BRepBuilderAPI_MakeEdge edgeMaker(curve, baseSurface);
        assert(edgeMaker.IsDone());
        wireMaker.Add(edgeMaker.Edge());
    }
    assert(wireMaker.IsDone());
    return wireMaker.Wire();
}

QString writeCylinderStep(QTemporaryDir& dir) {
    const QString path = dir.filePath(QStringLiteral("straight_cylinder.step"));
    const TopoDS_Shape shape = BRepPrimAPI_MakeCylinder(19.05, 120.0).Shape();
    STEPControl_Writer writer;
    assert(writer.Transfer(shape, STEPControl_AsIs) == IFSelect_RetDone);
    assert(writer.Write(path.toUtf8().constData()) == IFSelect_RetDone);
    return path;
}

QString writeTrimmedCylinderWithRectHoleStep(QTemporaryDir& dir) {
    constexpr double radius = 19.05;
    constexpr double length = 120.0;
    constexpr double twoPi = 6.28318530717958647692;

    const QString path = dir.filePath(QStringLiteral("trimmed_cylinder_rect_hole.step"));
    Handle(Geom_CylindricalSurface) surface =
        new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0)), radius);

    const TopoDS_Wire outerWire = makePcurveWire({
        gp_Pnt2d(0.0, 0.0),
        gp_Pnt2d(twoPi, 0.0),
        gp_Pnt2d(twoPi, length),
        gp_Pnt2d(0.0, length),
        gp_Pnt2d(0.0, 0.0),
    }, surface);

    const TopoDS_Wire holeWire = makePcurveWire({
        gp_Pnt2d(1.0, 40.0),
        gp_Pnt2d(1.4, 40.0),
        gp_Pnt2d(1.4, 65.0),
        gp_Pnt2d(1.0, 65.0),
        gp_Pnt2d(1.0, 40.0),
    }, surface);

    BRepBuilderAPI_MakeFace faceMaker(surface, outerWire, Standard_True);
    faceMaker.Add(holeWire);
    assert(faceMaker.IsDone());
    TopoDS_Shape shape = faceMaker.Shape();
    BRepLib::BuildCurves3d(shape);
    BRepLib::SameParameter(shape, 1.0e-5, Standard_True);

    STEPControl_Writer writer;
    assert(writer.Transfer(shape, STEPControl_AsIs) == IFSelect_RetDone);
    assert(writer.Write(path.toUtf8().constData()) == IFSelect_RetDone);
    return path;
}

TopoDS_Face makeCylindricalFace(double radius,
                                double uMin,
                                double uMax,
                                double vMin,
                                double vMax,
                                const std::vector<TopoDS_Wire>& innerWires = {}) {
    Handle(Geom_CylindricalSurface) surface =
        new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0)), radius);
    const TopoDS_Wire outerWire = makePcurveWire({
        gp_Pnt2d(uMin, vMin),
        gp_Pnt2d(uMax, vMin),
        gp_Pnt2d(uMax, vMax),
        gp_Pnt2d(uMin, vMax),
        gp_Pnt2d(uMin, vMin),
    }, surface);
    BRepBuilderAPI_MakeFace faceMaker(surface, outerWire, Standard_True);
    for (const TopoDS_Wire& innerWire : innerWires) {
        faceMaker.Add(innerWire);
    }
    assert(faceMaker.IsDone());
    TopoDS_Face face = faceMaker.Face();
    BRepLib::BuildCurves3d(face);
    BRepLib::SameParameter(face, 1.0e-5, Standard_True);
    return face;
}

TopoDS_Shape makeDominantOdCylinderWithCompetingCutterShape() {
    constexpr double radius = 19.05;
    constexpr double twoPi = 6.28318530717958647692;

    Handle(Geom_CylindricalSurface) tubeSurface =
        new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(0.0, 0.0, 1.0)), radius);
    const TopoDS_Wire holeWire = makePcurveWire({
        gp_Pnt2d(1.0, 40.0),
        gp_Pnt2d(1.4, 40.0),
        gp_Pnt2d(1.4, 65.0),
        gp_Pnt2d(1.0, 65.0),
        gp_Pnt2d(1.0, 40.0),
    }, tubeSurface);

    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);

    const TopoDS_Wire tubeOuterWire = makePcurveWire({
        gp_Pnt2d(0.0, 0.0),
        gp_Pnt2d(twoPi, 0.0),
        gp_Pnt2d(twoPi, 120.0),
        gp_Pnt2d(0.0, 120.0),
        gp_Pnt2d(0.0, 0.0),
    }, tubeSurface);
    BRepBuilderAPI_MakeFace tubeFaceMaker(tubeSurface, tubeOuterWire, Standard_True);
    tubeFaceMaker.Add(holeWire);
    assert(tubeFaceMaker.IsDone());
    TopoDS_Face tubeFace = tubeFaceMaker.Face();
    BRepLib::BuildCurves3d(tubeFace);
    BRepLib::SameParameter(tubeFace, 1.0e-5, Standard_True);

    builder.Add(compound, tubeFace);
    builder.Add(compound, makeCylindricalFace(23.08, 0.0, 0.9, 0.0, 38.0));
    return compound;
}

void testStepImporterReadsCylinderBRep() {
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString stepPath = writeCylinderStep(dir);

    TubeCAD::Import::StepBRepImporter importer;
    const TubeCAD::Import::StepImportResult result = importer.importFile(stepPath);

    assert(result.report.success);
    assert(result.report.errorMessage.isEmpty());
    assert(!result.shape.IsNull());
    assert(result.report.faceCount >= 3);
    assert(result.report.edgeCount > 0);
    assert(result.report.cylindricalFaceCount >= 1);
    assert(result.report.shapeValid);
}

void testStepImporterReportsMissingFile() {
    TubeCAD::Import::StepBRepImporter importer;
    const TubeCAD::Import::StepImportResult result = importer.importFile(QStringLiteral("missing_file.step"));

    assert(!result.report.success);
    assert(result.shape.IsNull());
    assert(result.report.errorMessage.contains(QStringLiteral("does not exist")));
}

void testAnalyzerFindsStraightCylinderOdFace() {
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString stepPath = writeCylinderStep(dir);

    TubeCAD::Import::StepBRepImporter importer;
    const TubeCAD::Import::StepImportResult imported = importer.importFile(stepPath);
    assert(imported.report.success);

    TubeCAD::Import::StepTubeBRepAnalyzer analyzer;
    const TubeCAD::Import::StepTubeAnalysisReport report = analyzer.analyze(imported.shape);

    assert(report.success);
    assert(report.odFaceCount == 1);
    assert(report.outerRadiusMm > 19.0 && report.outerRadiusMm < 19.1);
    assert(report.developedLengthMm > 119.0 && report.developedLengthMm < 121.0);
    assert(report.odFaceCount >= 1);
    assert(!report.faceCandidates.empty());
}

void testAnalyzerExtractsClosedSideHoleTrimLoop() {
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString stepPath = writeTrimmedCylinderWithRectHoleStep(dir);

    TubeCAD::Import::StepBRepImporter importer;
    const TubeCAD::Import::StepImportResult imported = importer.importFile(stepPath);
    assert(imported.report.success);

    TubeCAD::Import::StepTubeBRepAnalyzer analyzer;
    const TubeCAD::Import::StepTubeAnalysisReport report = analyzer.analyze(imported.shape);

    assert(report.success);
    assert(report.trimLoopCount == 1);
    assert(report.trimLoops.size() == 1);
    assert(report.trimLoops.front().closed);
    assert(report.trimLoops.front().materialPoints.size() >= 4);
    assert(report.trimLoops.front().materialPoints.front().sMm >= 39.0);
    assert(report.trimLoops.front().materialPoints.front().sMm <= 66.0);
}

void testAnalyzerChoosesDominantOdRadiusOverLargerCutterCylinder() {
    const TopoDS_Shape shape = makeDominantOdCylinderWithCompetingCutterShape();

    TubeCAD::Import::StepTubeBRepAnalyzer analyzer;
    const TubeCAD::Import::StepTubeAnalysisReport report = analyzer.analyze(shape);

    assert(report.success);
    assert(report.odFaceCount == 1);
    assert(report.outerRadiusMm > 19.0 && report.outerRadiusMm < 19.1);
    assert(report.developedLengthMm > 119.0 && report.developedLengthMm < 121.0);
    assert(report.trimLoopCount == 1);
}

void testStepOnlyUnfolderWritesAnalyticStraightStepWithSideHole() {
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString inputStep = writeTrimmedCylinderWithRectHoleStep(dir);
    const QString outputDir = dir.filePath(QStringLiteral("out"));
    QDir().mkpath(outputDir);

    TubeCAD::Import::StepOnlyTubeUnfolder unfolder;
    TubeCAD::Import::StepOnlyUnfoldOptions options;
    const TubeCAD::Import::StepOnlyUnfoldResult result = unfolder.unfold(inputStep, outputDir, options);

    assert(result.success);
    assert(!result.straightShape.IsNull());
    assert(result.outputStepPath.endsWith(QStringLiteral("straight.step")));
    assert(QFileInfo::exists(result.outputStepPath));
    assert(QFileInfo::exists(result.outputReportPath));
    assert(result.analysisReport.trimLoopCount == 1);
}

void testOptionalRealSolidWorksStepReportsOdFaces() {
    const QString path = QStringLiteral("debug_output/solidworks_addin/20260504_215110/payload/tube_trimmed.step");
    if (!QFileInfo::exists(path)) {
        std::cout << "Skipping optional real STEP smoke; file not found: "
                  << path.toStdString() << "\n";
        return;
    }

    TubeCAD::Import::StepBRepImporter importer;
    const TubeCAD::Import::StepImportResult imported = importer.importFile(path);
    assert(imported.report.success);

    TubeCAD::Import::StepTubeBRepAnalyzer analyzer;
    const TubeCAD::Import::StepTubeAnalysisReport report = analyzer.analyze(imported.shape);

    assert(report.faceCandidates.size() > 0);
    assert(imported.report.faceCount > 0);
    if (!report.success) {
        std::cout << "Real STEP analysis not complete yet: "
                  << report.errorMessage.toStdString() << "\n";
    } else {
        std::cout << "Real STEP OD faces: " << report.odFaceCount
                  << ", trim loops: " << report.trimLoopCount << "\n";
    }

    QDir().mkpath(QStringLiteral("debug_output"));
    QFile reportFile(QStringLiteral("debug_output/step_only_real_smoke_report.json"));
    if (reportFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QJsonObject object;
        object.insert(QStringLiteral("import"), imported.report.toJson());
        object.insert(QStringLiteral("analysis"), report.toJson());
        reportFile.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    }
}

void testOptionalRealSolidWorksStepUnfoldsStraightStep() {
    const QString inputPath = QStringLiteral("debug_output/solidworks_addin/20260504_215110/payload/tube_trimmed.step");
    if (!QFileInfo::exists(inputPath)) {
        std::cout << "Skipping optional real STEP unfold; file not found: "
                  << inputPath.toStdString() << "\n";
        return;
    }

    const QString outputDir = QStringLiteral("debug_output/step_only_real_unfold");
    QDir().mkpath(outputDir);

    TubeCAD::Import::StepOnlyTubeUnfolder unfolder;
    TubeCAD::Import::StepOnlyUnfoldOptions options;
    const TubeCAD::Import::StepOnlyUnfoldResult result = unfolder.unfold(inputPath, outputDir, options);

    assert(result.success);
    assert(QFileInfo::exists(result.outputStepPath));
    assert(QFileInfo::exists(result.outputReportPath));

    const QFileInfo stepInfo(result.outputStepPath);
    const QFileInfo reportInfo(result.outputReportPath);
    std::cout << "Real STEP unfold -> " << result.outputStepPath.toStdString()
              << " (" << stepInfo.size() << " bytes)"
              << ", report " << result.outputReportPath.toStdString()
              << " (" << reportInfo.size() << " bytes)"
              << ", trim loops " << result.analysisReport.trimLoopCount
              << ", OD faces " << result.analysisReport.odFaceCount
              << ", warnings " << result.warnings.size()
              << "\n";

    QJsonObject object = result.toJson();
    QDir().mkpath(QStringLiteral("debug_output"));
    QFile reportFile(QStringLiteral("debug_output/step_only_real_unfold_summary.json"));
    if (reportFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        reportFile.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    }
}

} // namespace

int main() {
    testStepImporterReadsCylinderBRep();
    testStepImporterReportsMissingFile();
    testAnalyzerFindsStraightCylinderOdFace();
    testAnalyzerExtractsClosedSideHoleTrimLoop();
    testAnalyzerChoosesDominantOdRadiusOverLargerCutterCylinder();
    testStepOnlyUnfolderWritesAnalyticStraightStepWithSideHole();
    testOptionalRealSolidWorksStepReportsOdFaces();
    testOptionalRealSolidWorksStepUnfoldsStraightStep();
    std::cout << "test_step_only_tube_unfolder passed\n";
    return 0;
}
