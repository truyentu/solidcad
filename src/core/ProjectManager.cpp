/**
 * @file ProjectManager.cpp
 * @brief Implementation of project save/load functionality
 */

#include "ProjectManager.h"
#include "viewer/SegmentManager.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDateTime>
#include <QFileInfo>
#include <QDir>

ProjectManager::ProjectManager(QObject* parent)
    : QObject(parent)
{
}

bool ProjectManager::saveProject(const QString& filePath,
                                  SegmentManager* segmentManager,
                                  const QString& stlFilePath,
                                  double outerDiameter,
                                  double bendRadius)
{
    m_lastError.clear();

    if (!segmentManager) {
        m_lastError = tr("Invalid segment manager");
        emit errorOccurred(m_lastError);
        return false;
    }

    try {
        // Capture current state
        ProjectData data = captureProjectData(segmentManager, stlFilePath,
                                               outerDiameter, bendRadius);

        // Convert to JSON
        QJsonObject json = projectToJson(data);

        // Write to file
        QJsonDocument doc(json);
        QFile file(filePath);

        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            m_lastError = tr("Cannot open file for writing: %1").arg(filePath);
            emit errorOccurred(m_lastError);
            return false;
        }

        file.write(doc.toJson(QJsonDocument::Indented));
        file.close();

        emit projectSaved(filePath);
        return true;

    } catch (const std::exception& e) {
        m_lastError = tr("Save error: %1").arg(e.what());
        emit errorOccurred(m_lastError);
        return false;
    }
}

bool ProjectManager::loadProject(const QString& filePath,
                                  SegmentManager* segmentManager,
                                  QString& stlFilePath,
                                  double& outerDiameter,
                                  double& bendRadius)
{
    m_lastError.clear();

    if (!segmentManager) {
        m_lastError = tr("Invalid segment manager");
        emit errorOccurred(m_lastError);
        return false;
    }

    try {
        // Read file
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            m_lastError = tr("Cannot open file for reading: %1").arg(filePath);
            emit errorOccurred(m_lastError);
            return false;
        }

        QByteArray data = file.readAll();
        file.close();

        // Parse JSON
        QJsonParseError parseError;
        QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);

        if (parseError.error != QJsonParseError::NoError) {
            m_lastError = tr("JSON parse error at %1: %2")
                .arg(parseError.offset)
                .arg(parseError.errorString());
            emit errorOccurred(m_lastError);
            return false;
        }

        // Convert from JSON
        ProjectData projectData;
        if (!jsonToProject(doc.object(), projectData)) {
            emit errorOccurred(m_lastError);
            return false;
        }

        // Apply to segment manager
        if (!applyProjectData(projectData, segmentManager)) {
            emit errorOccurred(m_lastError);
            return false;
        }

        // Output parameters
        stlFilePath = projectData.stlFilePath;
        outerDiameter = projectData.outerDiameter;
        bendRadius = projectData.bendRadius;

        emit projectLoaded(filePath);
        return true;

    } catch (const std::exception& e) {
        m_lastError = tr("Load error: %1").arg(e.what());
        emit errorOccurred(m_lastError);
        return false;
    }
}

ProjectData ProjectManager::captureProjectData(SegmentManager* segmentManager,
                                                const QString& stlFilePath,
                                                double outerDiameter,
                                                double bendRadius) const
{
    ProjectData data;

    // Metadata
    data.version = "1.0";
    data.modified = QDateTime::currentDateTime().toString(Qt::ISODate);

    // STL file
    data.stlFilePath = stlFilePath;
    if (!stlFilePath.isEmpty()) {
        QFileInfo fi(stlFilePath);
        data.stlRelativePath = fi.fileName();
    }

    // Tube parameters
    data.outerDiameter = outerDiameter;
    data.bendRadius = bendRadius;

    // Capture points
    int pointCount = segmentManager->pointCount();
    for (int i = 0; i < pointCount; ++i) {
        double x, y, z;
        if (segmentManager->getPoint(i, x, y, z)) {
            ProjectData::PointData pt;
            pt.id = i;
            pt.x = x;
            pt.y = y;
            pt.z = z;
            pt.type = "point";
            data.points.push_back(pt);
        }
    }

    // Capture segments
    int segCount = segmentManager->segmentCount();
    for (int i = 0; i < segCount; ++i) {
        const Segment* seg = segmentManager->getSegment(i);
        if (!seg) continue;

        ProjectData::SegmentData segData;
        segData.id = i;
        segData.type = (seg->type == SegmentType::Line) ? 0 : 1;
        segData.pointIndices = seg->pointIndices;
        segData.centerX = seg->centerX;
        segData.centerY = seg->centerY;
        segData.centerZ = seg->centerZ;
        segData.radius = seg->radius;
        segData.startAngle = seg->startAngle;
        segData.endAngle = seg->endAngle;
        segData.normal = seg->normal;
        segData.isValid = seg->isValid;

        data.segments.push_back(segData);
    }

    return data;
}

QJsonObject ProjectManager::projectToJson(const ProjectData& data) const
{
    QJsonObject root;

    // Version
    root["version"] = data.version;

    // Metadata
    QJsonObject metadata;
    metadata["modified"] = data.modified;
    metadata["application"] = "TubeCAD";
    metadata["description"] = data.description;
    root["metadata"] = metadata;

    // STL file reference
    QJsonObject stlFile;
    stlFile["path"] = data.stlFilePath;
    stlFile["relativePath"] = data.stlRelativePath;
    root["stlFile"] = stlFile;

    // Tube parameters
    QJsonObject tubeParams;
    tubeParams["outerDiameter"] = data.outerDiameter;
    tubeParams["wallThickness"] = data.wallThickness;
    tubeParams["bendRadius"] = data.bendRadius;
    tubeParams["units"] = "mm";
    root["tubeParameters"] = tubeParams;

    // Points
    QJsonArray pointsArray;
    for (const auto& pt : data.points) {
        QJsonObject pointObj;
        pointObj["id"] = pt.id;
        QJsonArray coords;
        coords.append(pt.x);
        coords.append(pt.y);
        coords.append(pt.z);
        pointObj["coordinates"] = coords;
        pointObj["type"] = pt.type;
        pointsArray.append(pointObj);
    }
    root["points"] = pointsArray;

    // Segments
    QJsonArray segmentsArray;
    for (const auto& seg : data.segments) {
        QJsonObject segObj;
        segObj["id"] = seg.id;
        segObj["type"] = (seg.type == 0) ? "line" : "arc";

        QJsonArray pointIndices;
        for (int idx : seg.pointIndices) {
            pointIndices.append(idx);
        }
        segObj["pointIndices"] = pointIndices;

        if (seg.type == 1) {  // Arc
            QJsonObject arcParams;
            QJsonArray center;
            center.append(seg.centerX);
            center.append(seg.centerY);
            center.append(seg.centerZ);
            arcParams["center"] = center;
            arcParams["radius"] = seg.radius;
            arcParams["startAngle"] = seg.startAngle;
            arcParams["endAngle"] = seg.endAngle;
            QJsonArray normal;
            normal.append(seg.normal[0]);
            normal.append(seg.normal[1]);
            normal.append(seg.normal[2]);
            arcParams["normal"] = normal;
            arcParams["isValid"] = seg.isValid;
            segObj["arcParameters"] = arcParams;
        }

        segmentsArray.append(segObj);
    }
    root["segments"] = segmentsArray;

    return root;
}

bool ProjectManager::jsonToProject(const QJsonObject& json, ProjectData& data)
{
    // Version check
    data.version = json["version"].toString();
    if (data.version.isEmpty()) {
        m_lastError = tr("Missing version in project file");
        return false;
    }

    // For now, only support version 1.0
    if (data.version != "1.0") {
        m_lastError = tr("Unsupported project version: %1").arg(data.version);
        return false;
    }

    // Metadata
    QJsonObject metadata = json["metadata"].toObject();
    data.modified = metadata["modified"].toString();
    data.description = metadata["description"].toString();

    // STL file
    QJsonObject stlFile = json["stlFile"].toObject();
    data.stlFilePath = stlFile["path"].toString();
    data.stlRelativePath = stlFile["relativePath"].toString();

    // Tube parameters
    QJsonObject tubeParams = json["tubeParameters"].toObject();
    data.outerDiameter = tubeParams["outerDiameter"].toDouble(50.0);
    data.wallThickness = tubeParams["wallThickness"].toDouble(2.0);
    data.bendRadius = tubeParams["bendRadius"].toDouble(75.0);

    // Points
    data.points.clear();
    QJsonArray pointsArray = json["points"].toArray();
    for (const QJsonValue& val : pointsArray) {
        QJsonObject obj = val.toObject();
        ProjectData::PointData pt;
        pt.id = obj["id"].toInt();
        QJsonArray coords = obj["coordinates"].toArray();
        if (coords.size() >= 3) {
            pt.x = coords[0].toDouble();
            pt.y = coords[1].toDouble();
            pt.z = coords[2].toDouble();
        }
        pt.type = obj["type"].toString("point");
        data.points.push_back(pt);
    }

    // Segments
    data.segments.clear();
    QJsonArray segmentsArray = json["segments"].toArray();
    for (const QJsonValue& val : segmentsArray) {
        QJsonObject obj = val.toObject();
        ProjectData::SegmentData seg;
        seg.id = obj["id"].toInt();
        seg.type = (obj["type"].toString() == "line") ? 0 : 1;

        QJsonArray pointIndices = obj["pointIndices"].toArray();
        for (const QJsonValue& idx : pointIndices) {
            seg.pointIndices.push_back(idx.toInt());
        }

        if (seg.type == 1) {  // Arc
            QJsonObject arcParams = obj["arcParameters"].toObject();
            QJsonArray center = arcParams["center"].toArray();
            if (center.size() >= 3) {
                seg.centerX = center[0].toDouble();
                seg.centerY = center[1].toDouble();
                seg.centerZ = center[2].toDouble();
            }
            seg.radius = arcParams["radius"].toDouble();
            seg.startAngle = arcParams["startAngle"].toDouble();
            seg.endAngle = arcParams["endAngle"].toDouble();
            QJsonArray normal = arcParams["normal"].toArray();
            if (normal.size() >= 3) {
                seg.normal[0] = normal[0].toDouble();
                seg.normal[1] = normal[1].toDouble();
                seg.normal[2] = normal[2].toDouble();
            }
            seg.isValid = arcParams["isValid"].toBool();
        }

        data.segments.push_back(seg);
    }

    return true;
}

bool ProjectManager::applyProjectData(const ProjectData& data,
                                       SegmentManager* segmentManager)
{
    // Clear existing data
    segmentManager->clearAll();

    // Add points
    for (const auto& pt : data.points) {
        segmentManager->addPoint(pt.x, pt.y, pt.z);
    }

    // Add segments
    for (const auto& seg : data.segments) {
        if (seg.type == 0) {  // Line
            if (seg.pointIndices.size() >= 2) {
                segmentManager->createLineSegment(seg.pointIndices[0],
                                                   seg.pointIndices[1]);
            }
        } else {  // Arc
            if (seg.pointIndices.size() >= 3) {
                segmentManager->createArcSegment(seg.pointIndices[0],
                                                  seg.pointIndices[1],
                                                  seg.pointIndices[2]);
            }
        }
    }

    // Update visualization
    segmentManager->updateVisualization();

    return true;
}
