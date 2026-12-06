#include "StraightTubeStepWriter.h"

#include <BRepMesh_IncrementalMesh.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <Interface_Static.hxx>
#include <STEPControl_Controller.hxx>
#include <STEPControl_StepModelType.hxx>
#include <STEPControl_Writer.hxx>
#include <StlAPI_Writer.hxx>
#include <QFile>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>

namespace TubeCAD::Export {

namespace {
QJsonArray stringListToJson(const QStringList& values) {
    QJsonArray array;
    for (const QString& value : values) {
        array.append(value);
    }
    return array;
}

QJsonArray pointToJson(const gp_Pnt& point) {
    QJsonArray array;
    array.append(point.X());
    array.append(point.Y());
    array.append(point.Z());
    return array;
}

QJsonArray pointListToJson(const std::vector<gp_Pnt>& points) {
    QJsonArray array;
    for (const gp_Pnt& point : points) {
        array.append(pointToJson(point));
    }
    return array;
}

QJsonArray materialPointListToJson(const std::vector<MaterialPoint>& points) {
    QJsonArray array;
    for (const MaterialPoint& point : points) {
        QJsonObject object;
        object.insert(QStringLiteral("sMm"), point.sMm);
        object.insert(QStringLiteral("thetaRad"), point.thetaRad);
        object.insert(QStringLiteral("radiusMm"), point.radiusMm);
        array.append(object);
    }
    return array;
}

QJsonObject classifiedLoopToJson(const ClassifiedNotchLoop& loop) {
    QJsonObject object;
    object.insert(QStringLiteral("id"), loop.id);
    object.insert(QStringLiteral("sourceFeature"), loop.sourceFeature);
    object.insert(QStringLiteral("role"), notchLoopRoleName(loop.role));
    object.insert(QStringLiteral("pointCount"), static_cast<int>(loop.bentPoints.size()));
    object.insert(QStringLiteral("averageRadiusMm"), loop.averageRadiusMm);
    object.insert(QStringLiteral("targetRadiusMm"), loop.targetRadiusMm);
    object.insert(QStringLiteral("radiusErrorMm"), loop.radiusErrorMm);
    return object;
}

QJsonArray classifiedLoopListToJson(const std::vector<ClassifiedNotchLoop>& loops) {
    QJsonArray array;
    for (const ClassifiedNotchLoop& loop : loops) {
        array.append(classifiedLoopToJson(loop));
    }
    return array;
}

QJsonObject materialLoopToJson(const MaterialNotchLoop& loop) {
    QJsonObject object;
    object.insert(QStringLiteral("id"), loop.id);
    object.insert(QStringLiteral("sourceFeature"), loop.sourceFeature);
    object.insert(QStringLiteral("role"), notchLoopRoleName(loop.role));
    object.insert(QStringLiteral("sourcePointCount"), static_cast<int>(loop.bentPoints.size()));
    object.insert(QStringLiteral("mappedPointCount"), static_cast<int>(loop.materialPoints.size()));
    object.insert(QStringLiteral("mappingFailureCount"), loop.mappingFailureCount);
    object.insert(QStringLiteral("radiusAverageMm"), loop.radiusAverageMm);
    object.insert(QStringLiteral("sMinMm"), loop.sMinMm);
    object.insert(QStringLiteral("sMaxMm"), loop.sMaxMm);
    object.insert(QStringLiteral("thetaMinRad"), loop.thetaMinRad);
    object.insert(QStringLiteral("thetaMaxRad"), loop.thetaMaxRad);
    object.insert(QStringLiteral("thetaSpanRad"), loop.thetaSpanRad);
    object.insert(QStringLiteral("bentPoints"), pointListToJson(loop.bentPoints));
    object.insert(QStringLiteral("materialPoints"), materialPointListToJson(loop.materialPoints));
    object.insert(QStringLiteral("straightPreviewPoints"), pointListToJson(loop.straightPreviewPoints));
    return object;
}

QJsonObject parametricStatsToJson(const ParametricEndCopeStats& stats) {
    QJsonObject object;
    object.insert(QStringLiteral("thetaSampleCount"), stats.thetaSampleCount);
    object.insert(QStringLiteral("axialSampleCount"), stats.axialSampleCount);
    object.insert(QStringLiteral("outerSampleCount"), stats.outerSampleCount);
    object.insert(QStringLiteral("innerSampleCount"), stats.innerSampleCount);
    object.insert(QStringLiteral("sideHoleCount"), stats.sideHoleCount);
    object.insert(QStringLiteral("sideHoleCellCount"), stats.sideHoleCellCount);
    object.insert(QStringLiteral("sideHoleBoundaryBandCount"), stats.sideHoleBoundaryBandCount);
    object.insert(QStringLiteral("faceCount"), stats.faceCount);
    object.insert(QStringLiteral("sMinMm"), stats.sMinMm);
    object.insert(QStringLiteral("sMaxMm"), stats.sMaxMm);
    return object;
}

QJsonObject shapeStatsToJson(const ShapeDiagnosticStats& stats) {
    QJsonObject object;
    object.insert(QStringLiteral("present"), stats.present);
    object.insert(QStringLiteral("solidCount"), stats.solidCount);
    object.insert(QStringLiteral("faceCount"), stats.faceCount);
    object.insert(QStringLiteral("xMinMm"), stats.xMinMm);
    object.insert(QStringLiteral("yMinMm"), stats.yMinMm);
    object.insert(QStringLiteral("zMinMm"), stats.zMinMm);
    object.insert(QStringLiteral("xMaxMm"), stats.xMaxMm);
    object.insert(QStringLiteral("yMaxMm"), stats.yMaxMm);
    object.insert(QStringLiteral("zMaxMm"), stats.zMaxMm);
    object.insert(QStringLiteral("xSpanMm"), stats.xMaxMm - stats.xMinMm);
    object.insert(QStringLiteral("ySpanMm"), stats.yMaxMm - stats.yMinMm);
    object.insert(QStringLiteral("zSpanMm"), stats.zMaxMm - stats.zMinMm);
    return object;
}

QJsonObject laserPathStatsToJson(const OuterSurfaceLaserPathStats& stats) {
    QJsonObject object;
    object.insert(QStringLiteral("id"), stats.id);
    object.insert(QStringLiteral("sourcePointCount"), stats.sourcePointCount);
    object.insert(QStringLiteral("sampledPointCount"), stats.sampledPointCount);
    object.insert(QStringLiteral("usesOuterSurfaceOnly"), stats.usesOuterSurfaceOnly);
    object.insert(QStringLiteral("ignoredInnerLoop"), stats.ignoredInnerLoop);
    object.insert(QStringLiteral("isClosed"), stats.isClosed);
    object.insert(QStringLiteral("maxSegmentLengthMm"), stats.maxSegmentLengthMm);
    object.insert(QStringLiteral("developedLengthMm"), stats.developedLengthMm);
    object.insert(QStringLiteral("sMinMm"), stats.sMinMm);
    object.insert(QStringLiteral("sMaxMm"), stats.sMaxMm);
    object.insert(QStringLiteral("thetaMinRad"), stats.thetaMinRad);
    object.insert(QStringLiteral("thetaMaxRad"), stats.thetaMaxRad);
    object.insert(QStringLiteral("developedPoints"), materialPointListToJson(stats.developedPoints));
    object.insert(QStringLiteral("straightPoints"), pointListToJson(stats.straightPoints));
    return object;
}

QJsonObject outerSurfaceCutStatsToJson(const OuterSurfaceCutStats& stats) {
    QJsonObject object;
    object.insert(QStringLiteral("kind"), outerSurfaceCutKindName(stats.kind));
    object.insert(QStringLiteral("touchesStart"), stats.touchesStart);
    object.insert(QStringLiteral("touchesEnd"), stats.touchesEnd);
    object.insert(QStringLiteral("isClosed"), stats.isClosed);
    object.insert(QStringLiteral("usesOuterSurfaceOnly"), stats.usesOuterSurfaceOnly);
    object.insert(QStringLiteral("sourcePointCount"), stats.sourcePointCount);
    object.insert(QStringLiteral("outerCandidatePointCount"), stats.outerCandidatePointCount);
    object.insert(QStringLiteral("droppedPointCount"), stats.droppedPointCount);
    object.insert(QStringLiteral("chainCount"), stats.chainCount);
    object.insert(QStringLiteral("sMinMm"), stats.sMinMm);
    object.insert(QStringLiteral("sMaxMm"), stats.sMaxMm);
    object.insert(QStringLiteral("thetaMinRad"), stats.thetaMinRad);
    object.insert(QStringLiteral("thetaMaxRad"), stats.thetaMaxRad);
    object.insert(QStringLiteral("thetaSpanRad"), stats.thetaSpanRad);
    object.insert(QStringLiteral("maxSourceSegmentLengthMm"), stats.maxSourceSegmentLengthMm);
    object.insert(QStringLiteral("warnings"), stringListToJson(stats.warnings));
    return object;
}
}

QJsonObject StepWriteSettings::toJson() const {
    QJsonObject object;
    object.insert(QStringLiteral("schema"), schema);
    object.insert(QStringLiteral("unit"), unit);
    object.insert(QStringLiteral("precisionMode"), precisionMode);
    object.insert(QStringLiteral("precisionValue"), precisionValue);
    return object;
}

QJsonObject StraightTubeReport::toJson() const {
    QJsonArray bendZoneArray;
    for (const BendZone& zone : bendZones) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), zone.id);
        object.insert(QStringLiteral("sStartMm"), zone.sStartMm);
        object.insert(QStringLiteral("sEndMm"), zone.sEndMm);
        object.insert(QStringLiteral("bendAngleDeg"), zone.bendAngleDeg);
        object.insert(QStringLiteral("radiusMm"), zone.radiusMm);
        bendZoneArray.append(object);
    }

    QJsonArray notchArray;
    for (const MappedNotchLoop& notch : notches) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), notch.id);
        object.insert(QStringLiteral("sourceFeature"), notch.sourceFeature);
        object.insert(QStringLiteral("reconstructionMode"), notch.reconstructionMode);
        object.insert(QStringLiteral("parametricRebuild"), parametricStatsToJson(notch.parametricStats));
        object.insert(QStringLiteral("laserPath"), laserPathStatsToJson(notch.laserPath));
        object.insert(QStringLiteral("outerSurfaceCut"), outerSurfaceCutStatsToJson(notch.outerSurfaceCut));
        object.insert(QStringLiteral("classifiedLoops"), classifiedLoopListToJson(notch.classifiedLoops));
        if (notch.outerMaterialLoop) {
            object.insert(QStringLiteral("outerMaterialLoop"), materialLoopToJson(*notch.outerMaterialLoop));
        }
        if (notch.innerMaterialLoop) {
            object.insert(QStringLiteral("innerMaterialLoop"), materialLoopToJson(*notch.innerMaterialLoop));
        }
        object.insert(QStringLiteral("sourcePointCount"), static_cast<int>(notch.bentPoints.size()));
        object.insert(QStringLiteral("mappedPointCount"), static_cast<int>(notch.materialPoints.size()));
        object.insert(QStringLiteral("mappingFailureCount"), notch.mappingFailureCount);
        object.insert(QStringLiteral("sMinMm"), notch.sMinMm);
        object.insert(QStringLiteral("sMaxMm"), notch.sMaxMm);
        object.insert(QStringLiteral("overlapsBend"), notch.overlapsBend);
        object.insert(QStringLiteral("cutToolCreated"), notch.cutToolCreated);
        object.insert(QStringLiteral("booleanCutSucceeded"), notch.booleanCutSucceeded);
        object.insert(QStringLiteral("shapeAfter"), shapeStatsToJson(notch.shapeAfterStats));
        object.insert(QStringLiteral("overlapBendIds"), stringListToJson(notch.overlapBendIds));
        object.insert(QStringLiteral("warnings"), stringListToJson(notch.warnings));
        object.insert(QStringLiteral("cutWarnings"), stringListToJson(notch.cutWarnings));
        object.insert(QStringLiteral("bentPoints"), pointListToJson(notch.bentPoints));
        object.insert(QStringLiteral("materialPoints"), materialPointListToJson(notch.materialPoints));
        object.insert(QStringLiteral("straightPreviewPoints"), pointListToJson(notch.straightPreviewPoints));
        notchArray.append(object);
    }

    QJsonObject object;
    object.insert(QStringLiteral("tubeId"), tubeId);
    object.insert(QStringLiteral("tubeName"), tubeName);
    object.insert(QStringLiteral("outerDiameterMm"), outerDiameterMm);
    object.insert(QStringLiteral("wallThicknessMm"), wallThicknessMm);
    object.insert(QStringLiteral("developedLengthMm"), developedLengthMm);
    object.insert(QStringLiteral("cutNormalizationMode"), cutNormalizationMode);
    object.insert(QStringLiteral("bendCompensationMode"), bendCompensationMode);
    object.insert(QStringLiteral("previewGeometryMode"), previewGeometryMode);
    object.insert(QStringLiteral("previewGeometryFallbackUsed"), previewGeometryFallbackUsed);
    object.insert(QStringLiteral("previewGeometryWarnings"), stringListToJson(previewGeometryWarnings));
    object.insert(QStringLiteral("camSafeStep"), camSafeStep);
    object.insert(QStringLiteral("camSafeFaceCount"), camSafeFaceCount);
    object.insert(QStringLiteral("camSafeCylindricalSurfaceCount"), camSafeCylindricalSurfaceCount);
    object.insert(QStringLiteral("camSafeWarnings"), stringListToJson(camSafeWarnings));
    object.insert(QStringLiteral("bendZones"), bendZoneArray);
    object.insert(QStringLiteral("notches"), notchArray);
    object.insert(QStringLiteral("finalShape"), shapeStatsToJson(finalShapeStats));
    object.insert(QStringLiteral("warnings"), stringListToJson(warnings));
    object.insert(QStringLiteral("outputFiles"), stringListToJson(outputFiles));
    return object;
}

bool StraightTubeStepWriter::writeStep(const TopoDS_Shape& tubeShape,
                                       const std::vector<TopoDS_Shape>& markerShapes,
                                       const QString& path,
                                       bool includeAnnotations,
                                       QStringList& warnings) const {
    return writeStep(tubeShape, markerShapes, path, includeAnnotations,
                     StepWriteSettings{}, warnings);
}

bool StraightTubeStepWriter::writeStep(const TopoDS_Shape& tubeShape,
                                       const std::vector<TopoDS_Shape>& markerShapes,
                                       const QString& path,
                                       bool includeAnnotations,
                                       const StepWriteSettings& settings,
                                       QStringList& warnings) const {
    if (tubeShape.IsNull()) {
        warnings << QStringLiteral("Cannot write STEP: tube shape is null.");
        return false;
    }

    if (!STEPControl_Controller::Init()) {
        warnings << QStringLiteral("Failed to initialize OCCT STEP controller.");
        return false;
    }

    const QByteArray schema = settings.schema.toLatin1();
    const QByteArray unit = settings.unit.toLatin1();
    if (!Interface_Static::SetCVal("write.step.schema", schema.constData()) ||
        !Interface_Static::SetCVal("write.step.unit", unit.constData()) ||
        !Interface_Static::SetIVal("write.precision.mode", settings.precisionMode) ||
        !Interface_Static::SetRVal("write.precision.val", settings.precisionValue) ||
        !Interface_Static::SetIVal("write.surfacecurve.mode", 0)) {
        warnings << QStringLiteral("Failed to set one or more OCCT STEP writer parameters.");
        return false;
    }

    STEPControl_Writer writer;
    if (writer.Transfer(tubeShape, STEPControl_AsIs) != IFSelect_RetDone) {
        warnings << QStringLiteral("Failed to transfer tube shape to STEP writer.");
        return false;
    }

    bool transferredMarkers = false;
    if (includeAnnotations) {
        for (const TopoDS_Shape& markerShape : markerShapes) {
            if (markerShape.IsNull()) {
                continue;
            }
            writer.Transfer(markerShape, STEPControl_AsIs);
            transferredMarkers = true;
        }
    }

    if (transferredMarkers) {
        warnings << QStringLiteral("STEP annotation colors are not available in MVP writer; marker geometry was exported without guaranteed color.");
    }

    const QByteArray encodedPath = QFile::encodeName(path);
    const bool success = writer.Write(encodedPath.constData()) == IFSelect_RetDone;
    if (!success) {
        warnings << QStringLiteral("Failed to write STEP file: %1").arg(path);
    }
    return success;
}

bool StraightTubeStepWriter::writeStl(const TopoDS_Shape& tubeShape, const QString& path, QString& errorMessage) const {
    errorMessage.clear();
    if (tubeShape.IsNull()) {
        errorMessage = QStringLiteral("Cannot write STL: tube shape is null.");
        return false;
    }

    BRepMesh_IncrementalMesh mesh(tubeShape, 0.5);
    mesh.Perform();
    if (!mesh.IsDone()) {
        errorMessage = QStringLiteral("Failed to mesh tube shape for STL export.");
        return false;
    }

    StlAPI_Writer writer;
    const QByteArray encodedPath = QFile::encodeName(path);
    if (!writer.Write(tubeShape, encodedPath.constData())) {
        errorMessage = QStringLiteral("Failed to write STL file: %1").arg(path);
        return false;
    }
    return true;
}

bool StraightTubeStepWriter::writeReport(const StraightTubeReport& report, const QString& path, QString& errorMessage) const {
    errorMessage.clear();
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        errorMessage = QStringLiteral("Failed to open report file for writing: %1").arg(path);
        return false;
    }

    const QByteArray payload = QJsonDocument(report.toJson()).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        errorMessage = QStringLiteral("Failed to write complete report file: %1").arg(path);
        return false;
    }
    return true;
}

}
