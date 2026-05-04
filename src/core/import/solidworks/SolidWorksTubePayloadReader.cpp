#include "SolidWorksTubePayloadReader.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <IFSelect_ReturnStatus.hxx>
#include <STEPControl_Reader.hxx>

#include <cmath>

namespace TubeCAD::Import::SolidWorks {

namespace {

std::optional<gp_Pnt> readPoint(const QJsonValue& value) {
    const QJsonArray array = value.toArray();
    if (array.size() != 3) {
        return std::nullopt;
    }
    return gp_Pnt(array.at(0).toDouble(), array.at(1).toDouble(), array.at(2).toDouble());
}

std::optional<gp_Dir> readDir(const QJsonValue& value) {
    const QJsonArray array = value.toArray();
    if (array.size() != 3) {
        return std::nullopt;
    }

    try {
        return gp_Dir(array.at(0).toDouble(), array.at(1).toDouble(), array.at(2).toDouble());
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<std::vector<gp_Pnt>> readPointList(const QJsonValue& value) {
    const QJsonArray array = value.toArray();
    if (array.isEmpty()) {
        return std::nullopt;
    }

    std::vector<gp_Pnt> points;
    points.reserve(static_cast<size_t>(array.size()));
    for (const QJsonValue& pointValue : array) {
        auto point = readPoint(pointValue);
        if (!point) {
            return std::nullopt;
        }
        points.push_back(*point);
    }
    return points;
}

bool validDimensions(double outerDiameterMm, double wallThicknessMm) {
    return std::isfinite(outerDiameterMm) &&
           std::isfinite(wallThicknessMm) &&
           outerDiameterMm > 0.0 &&
           wallThicknessMm > 0.0 &&
           wallThicknessMm < outerDiameterMm * 0.5;
}

bool validBoundaryLoop(const PayloadNotchBoundaryLoop& loop) {
    return !loop.id.trimmed().isEmpty() && loop.points.size() >= 3;
}

std::optional<PayloadCutterSegment> readCutterSegment(const QJsonObject& object) {
    const QString type = object.value(QStringLiteral("type")).toString();
    PayloadCutterSegment segment;

    if (type == QStringLiteral("line")) {
        auto p1 = readPoint(object.value(QStringLiteral("p1")));
        auto p2 = readPoint(object.value(QStringLiteral("p2")));
        if (!p1 || !p2) {
            return std::nullopt;
        }
        segment.type = PayloadCutterSegmentType::Line;
        segment.p1 = *p1;
        segment.p2 = *p2;
        return segment;
    }

    if (type == QStringLiteral("arc")) {
        auto p1 = readPoint(object.value(QStringLiteral("p1")));
        auto p2 = readPoint(object.value(QStringLiteral("p2")));
        auto p3 = readPoint(object.value(QStringLiteral("p3")));
        auto center = readPoint(object.value(QStringLiteral("center")));
        auto normal = readDir(object.value(QStringLiteral("normal")));
        const double radius = object.value(QStringLiteral("radiusMm")).toDouble();
        if (!p1 || !p2 || !p3 || !center || !normal || !std::isfinite(radius) || radius <= 0.0) {
            return std::nullopt;
        }
        segment.type = PayloadCutterSegmentType::Arc;
        segment.p1 = *p1;
        segment.p2 = *p2;
        segment.p3 = *p3;
        segment.center = *center;
        segment.normal = *normal;
        segment.radiusMm = radius;
        return segment;
    }

    if (type == QStringLiteral("splinePolyline")) {
        auto points = readPointList(object.value(QStringLiteral("points")));
        if (!points || points->size() < 2) {
            return std::nullopt;
        }
        segment.type = PayloadCutterSegmentType::SplinePolyline;
        segment.points = *points;
        return segment;
    }

    if (type == QStringLiteral("circle")) {
        auto center = readPoint(object.value(QStringLiteral("center")));
        auto normal = readDir(object.value(QStringLiteral("normal")));
        const double radius = object.value(QStringLiteral("radiusMm")).toDouble();
        if (!center || !std::isfinite(radius) || radius <= 0.0) {
            return std::nullopt;
        }

        segment.type = PayloadCutterSegmentType::Circle;
        segment.center = *center;
        segment.normal = normal.value_or(gp_Dir(0, 0, 1));
        segment.radiusMm = radius;
        return segment;
    }

    return std::nullopt;
}

std::optional<PayloadCutterContour> readCutterContour(const QJsonObject& object) {
    PayloadCutterContour contour;
    contour.id = object.value(QStringLiteral("id")).toString();
    contour.sourceSketch = object.value(QStringLiteral("sourceSketch")).toString();
    contour.closed = object.value(QStringLiteral("closed")).toBool(false);
    if (contour.id.trimmed().isEmpty()) {
        return std::nullopt;
    }

    const QJsonArray segments = object.value(QStringLiteral("segments")).toArray();
    if (segments.isEmpty()) {
        return std::nullopt;
    }

    for (const QJsonValue& segmentValue : segments) {
        auto segment = readCutterSegment(segmentValue.toObject());
        if (!segment) {
            return std::nullopt;
        }
        contour.segments.push_back(*segment);
    }
    return contour;
}

} // namespace

std::optional<SolidWorksTubePayload> SolidWorksTubePayloadReader::readFolder(
    const QString& folderPath,
    QString& errorMessage) const {
    errorMessage.clear();

    const QDir dir(folderPath);
    if (!dir.exists()) {
        errorMessage = QStringLiteral("Payload folder does not exist: %1").arg(folderPath);
        return std::nullopt;
    }

    QFile metadataFile(dir.filePath(QStringLiteral("tube_metadata.json")));
    if (!metadataFile.open(QIODevice::ReadOnly)) {
        errorMessage = QStringLiteral("Cannot open tube_metadata.json in payload folder: %1").arg(folderPath);
        return std::nullopt;
    }

    return readJson(folderPath, metadataFile.readAll(), errorMessage);
}

TopoDS_Shape SolidWorksTubePayloadReader::importStepShape(
    const QString& stepPath,
    QString& errorMessage) const {
    errorMessage.clear();

    if (!QFile::exists(stepPath)) {
        errorMessage = QStringLiteral("STEP file does not exist: %1").arg(stepPath);
        return TopoDS_Shape();
    }

    STEPControl_Reader reader;
    const QByteArray encodedPath = QFile::encodeName(stepPath);
    const IFSelect_ReturnStatus status = reader.ReadFile(encodedPath.constData());
    if (status != IFSelect_RetDone) {
        errorMessage = QStringLiteral("Failed to read STEP file: %1").arg(stepPath);
        return TopoDS_Shape();
    }

    reader.TransferRoots();
    TopoDS_Shape shape = reader.OneShape();
    if (shape.IsNull()) {
        errorMessage = QStringLiteral("STEP file did not contain an importable shape: %1").arg(stepPath);
    }
    return shape;
}

std::optional<SolidWorksTubePayload> SolidWorksTubePayloadReader::readJson(
    const QString& folderPath,
    const QByteArray& jsonBytes,
    QString& errorMessage) const {
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        errorMessage = QStringLiteral("Invalid tube_metadata.json: %1").arg(parseError.errorString());
        return std::nullopt;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("schemaVersion")).toInt() != 1) {
        errorMessage = QStringLiteral("Unsupported SolidWorks payload schemaVersion.");
        return std::nullopt;
    }

    if (root.value(QStringLiteral("units")).toString() != QStringLiteral("mm")) {
        errorMessage = QStringLiteral("SolidWorks payload units must be mm.");
        return std::nullopt;
    }

    SolidWorksTubePayload payload;
    payload.schemaVersion = 1;
    payload.payloadFolder = folderPath;

    const QJsonObject source = root.value(QStringLiteral("source")).toObject();
    payload.sourceDocumentPath = source.value(QStringLiteral("documentPath")).toString();
    payload.bodyName = source.value(QStringLiteral("bodyName")).toString();

    const QString stepFile = root.value(QStringLiteral("stepFile")).toString();
    payload.stepPath = QDir(folderPath).filePath(stepFile);
    if (stepFile.isEmpty() || !QFile::exists(payload.stepPath)) {
        errorMessage = QStringLiteral("Payload STEP file is missing: %1").arg(stepFile);
        return std::nullopt;
    }

    const QJsonObject tube = root.value(QStringLiteral("tube")).toObject();
    payload.tubeId = tube.value(QStringLiteral("id")).toInt(1);
    payload.tubeName = tube.value(QStringLiteral("name")).toString(QStringLiteral("SolidWorks Tube"));
    payload.outerDiameterMm = tube.value(QStringLiteral("outerDiameterMm")).toDouble();
    payload.wallThicknessMm = tube.value(QStringLiteral("wallThicknessMm")).toDouble();
    if (!validDimensions(payload.outerDiameterMm, payload.wallThicknessMm)) {
        errorMessage = QStringLiteral("Invalid tube dimensions in SolidWorks payload.");
        return std::nullopt;
    }

    const QJsonArray segments = root.value(QStringLiteral("centerline")).toArray();
    if (segments.isEmpty()) {
        errorMessage = QStringLiteral("SolidWorks payload centerline is empty.");
        return std::nullopt;
    }

    for (const QJsonValue& segmentValue : segments) {
        const QJsonObject obj = segmentValue.toObject();
        const QString type = obj.value(QStringLiteral("type")).toString();
        PayloadSegment segment;

        if (type == QStringLiteral("line")) {
            auto p1 = readPoint(obj.value(QStringLiteral("p1")));
            auto p2 = readPoint(obj.value(QStringLiteral("p2")));
            if (!p1 || !p2) {
                errorMessage = QStringLiteral("Invalid line segment in SolidWorks payload.");
                return std::nullopt;
            }

            segment.type = PayloadSegmentType::Line;
            segment.p1 = *p1;
            segment.p2 = *p2;
        } else if (type == QStringLiteral("arc")) {
            auto p1 = readPoint(obj.value(QStringLiteral("p1")));
            auto p2 = readPoint(obj.value(QStringLiteral("p2")));
            auto p3 = readPoint(obj.value(QStringLiteral("p3")));
            auto center = readPoint(obj.value(QStringLiteral("center")));
            auto normal = readDir(obj.value(QStringLiteral("normal")));
            const double radius = obj.value(QStringLiteral("radiusMm")).toDouble();
            if (!p1 || !p2 || !p3 || !center || !normal || !std::isfinite(radius) || radius <= 0.0) {
                errorMessage = QStringLiteral("Invalid arc segment in SolidWorks payload.");
                return std::nullopt;
            }

            segment.type = PayloadSegmentType::Arc;
            segment.p1 = *p1;
            segment.p2 = *p2;
            segment.p3 = *p3;
            segment.center = *center;
            segment.normal = *normal;
            segment.radiusMm = radius;
        } else {
            errorMessage = QStringLiteral("Unknown SolidWorks centerline segment type: %1").arg(type);
            return std::nullopt;
        }

        payload.segments.push_back(segment);
    }

    const QJsonArray notches = root.value(QStringLiteral("notches")).toArray();
    for (const QJsonValue& notchValue : notches) {
        const QJsonObject notchObject = notchValue.toObject();
        PayloadNotch notch;
        notch.id = notchObject.value(QStringLiteral("id")).toString();
        notch.sourceFeature = notchObject.value(QStringLiteral("sourceFeature")).toString();
        notch.sourceSketch = notchObject.value(QStringLiteral("sourceSketch")).toString();
        notch.extraction = notchObject.value(QStringLiteral("extraction")).toString();
        if (notch.id.trimmed().isEmpty()) {
            errorMessage = QStringLiteral("SolidWorks notch entry is missing an id.");
            return std::nullopt;
        }

        auto readLoopsArray = [&](const QJsonArray& loopArray,
                                  const QString& notchId,
                                  std::vector<PayloadNotchBoundaryLoop>& out) -> bool {
            for (const QJsonValue& loopValue : loopArray) {
                const QJsonObject loopObject = loopValue.toObject();
                PayloadNotchBoundaryLoop loop;
                loop.id = loopObject.value(QStringLiteral("id")).toString();
                loop.extraction = loopObject.value(QStringLiteral("extraction")).toString();

                auto points = readPointList(loopObject.value(QStringLiteral("points")));
                if (!points) {
                    errorMessage = QStringLiteral("SolidWorks notch %1 has an invalid boundary loop.").arg(notchId);
                    return false;
                }
                loop.points = *points;

                if (!validBoundaryLoop(loop)) {
                    errorMessage = QStringLiteral("SolidWorks notch %1 boundary loop must have an id and at least three points.").arg(notchId);
                    return false;
                }
                out.push_back(loop);
            }
            return true;
        };

        const QJsonArray loops = notchObject.value(QStringLiteral("boundaryLoops")).toArray();
        if (!readLoopsArray(loops, notch.id, notch.boundaryLoops)) {
            return std::nullopt;
        }

        const QJsonArray odLoops = notchObject.value(QStringLiteral("odBoundaryLoops")).toArray();
        if (!readLoopsArray(odLoops, notch.id, notch.odBoundaryLoops)) {
            return std::nullopt;
        }

        const QJsonObject cutExtrudeObject = notchObject.value(QStringLiteral("cutExtrude")).toObject();
        if (!cutExtrudeObject.isEmpty() && cutExtrudeObject.value(QStringLiteral("available")).toBool(false)) {
            notch.cutExtrude.available = true;
            notch.cutExtrude.sourceFeatureType = cutExtrudeObject.value(QStringLiteral("sourceFeatureType")).toString();
            notch.cutExtrude.sourceSolidWorksFeature = cutExtrudeObject.value(QStringLiteral("sourceSolidWorksFeature")).toString();
            notch.cutExtrude.endCondition = cutExtrudeObject.value(QStringLiteral("endCondition")).toString();
            notch.cutExtrude.depthMm = cutExtrudeObject.value(QStringLiteral("depthMm")).toDouble();
            notch.cutExtrude.warning = cutExtrudeObject.value(QStringLiteral("diagnostics")).toObject()
                .value(QStringLiteral("warning")).toString();
            auto direction = readDir(cutExtrudeObject.value(QStringLiteral("direction")));
            if (direction) {
                notch.cutExtrude.direction = *direction;
            }

            const QJsonArray contours = cutExtrudeObject.value(QStringLiteral("contours")).toArray();
            for (const QJsonValue& contourValue : contours) {
                auto contour = readCutterContour(contourValue.toObject());
                if (!contour) {
                    errorMessage = QStringLiteral("SolidWorks notch %1 has an invalid cutExtrude contour.").arg(notch.id);
                    return std::nullopt;
                }
                notch.cutExtrude.contours.push_back(*contour);
            }
            if (notch.cutExtrude.contours.empty()) {
                errorMessage = QStringLiteral("SolidWorks notch %1 cutExtrude is available but has no valid contours.").arg(notch.id);
                return std::nullopt;
            }
        }

        payload.notches.push_back(notch);
    }

    return payload;
}

} // namespace TubeCAD::Import::SolidWorks
