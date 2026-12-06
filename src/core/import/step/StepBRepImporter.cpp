#include "StepBRepImporter.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <STEPControl_Reader.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <QFileInfo>
#include <QJsonArray>

namespace TubeCAD::Import {
namespace {

void countTopologyAndSurfaces(const TopoDS_Shape& shape, StepImportReport& report) {
    for (TopExp_Explorer ex(shape, TopAbs_SOLID); ex.More(); ex.Next()) {
        ++report.solidCount;
    }
    for (TopExp_Explorer ex(shape, TopAbs_SHELL); ex.More(); ex.Next()) {
        ++report.shellCount;
    }
    for (TopExp_Explorer ex(shape, TopAbs_EDGE); ex.More(); ex.Next()) {
        ++report.edgeCount;
    }
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        ++report.faceCount;
        const TopoDS_Face face = TopoDS::Face(ex.Current());
        BRepAdaptor_Surface adaptor(face);
        switch (adaptor.GetType()) {
            case GeomAbs_Cylinder:
                ++report.cylindricalFaceCount;
                break;
            case GeomAbs_Torus:
                ++report.toroidalFaceCount;
                break;
            case GeomAbs_Plane:
                ++report.planeFaceCount;
                break;
            case GeomAbs_BSplineSurface:
                ++report.bsplineFaceCount;
                break;
            default:
                break;
        }
    }
}

QJsonArray stringListToJson(const QStringList& values) {
    QJsonArray array;
    for (const QString& value : values) {
        array.append(value);
    }
    return array;
}

} // namespace

QJsonObject StepImportReport::toJson() const {
    QJsonObject object;
    object.insert(QStringLiteral("success"), success);
    object.insert(QStringLiteral("errorMessage"), errorMessage);
    object.insert(QStringLiteral("stepPath"), stepPath);
    object.insert(QStringLiteral("rootCount"), rootCount);
    object.insert(QStringLiteral("transferredRootCount"), transferredRootCount);
    object.insert(QStringLiteral("solidCount"), solidCount);
    object.insert(QStringLiteral("shellCount"), shellCount);
    object.insert(QStringLiteral("faceCount"), faceCount);
    object.insert(QStringLiteral("edgeCount"), edgeCount);
    object.insert(QStringLiteral("cylindricalFaceCount"), cylindricalFaceCount);
    object.insert(QStringLiteral("toroidalFaceCount"), toroidalFaceCount);
    object.insert(QStringLiteral("planeFaceCount"), planeFaceCount);
    object.insert(QStringLiteral("bsplineFaceCount"), bsplineFaceCount);
    object.insert(QStringLiteral("shapeValid"), shapeValid);
    object.insert(QStringLiteral("warnings"), stringListToJson(warnings));
    return object;
}

StepImportResult StepBRepImporter::importFile(const QString& stepPath) const {
    StepImportResult result;
    result.report.stepPath = stepPath;

    const QFileInfo info(stepPath);
    if (!info.exists() || !info.isFile()) {
        result.report.errorMessage = QStringLiteral("STEP file does not exist: %1").arg(stepPath);
        return result;
    }

    STEPControl_Reader reader;
    const IFSelect_ReturnStatus status = reader.ReadFile(stepPath.toUtf8().constData());
    if (status != IFSelect_RetDone) {
        result.report.errorMessage = QStringLiteral("Failed to read STEP file: %1").arg(stepPath);
        return result;
    }

    result.report.rootCount = reader.NbRootsForTransfer();
    result.report.transferredRootCount = reader.TransferRoots();
    result.shape = reader.OneShape();
    if (result.shape.IsNull()) {
        result.report.errorMessage = QStringLiteral("STEP transfer produced an empty shape: %1").arg(stepPath);
        return result;
    }

    countTopologyAndSurfaces(result.shape, result.report);
    result.report.shapeValid = BRepCheck_Analyzer(result.shape).IsValid();
    if (!result.report.shapeValid) {
        result.report.warnings << QStringLiteral("Imported STEP shape is not BRepCheck-valid.");
    }
    if (result.report.cylindricalFaceCount == 0 && result.report.toroidalFaceCount == 0) {
        result.report.warnings << QStringLiteral("No analytic cylindrical or toroidal faces detected.");
    }

    result.report.success = true;
    return result;
}

} // namespace TubeCAD::Import
