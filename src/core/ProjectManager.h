/**
 * @file ProjectManager.h
 * @brief Project save/load functionality for TubeCAD
 *
 * Saves and loads project state including:
 * - Points and segments
 * - Tube parameters
 * - STL file reference
 * - View state (optional)
 */

#pragma once

#include <QObject>
#include <QString>
#include <QJsonObject>
#include <QJsonArray>
#include <vector>
#include <array>

class SegmentManager;

/**
 * @brief Project data structure for serialization
 */
struct ProjectData {
    // Version
    QString version = "1.0";

    // Metadata
    QString created;
    QString modified;
    QString description;

    // STL file reference
    QString stlFilePath;
    QString stlRelativePath;

    // Tube parameters
    double outerDiameter = 50.0;
    double wallThickness = 2.0;
    double bendRadius = 75.0;

    // Points: id, x, y, z
    struct PointData {
        int id;
        double x, y, z;
        QString type;  // "point", "arc_mid", "arc_center"
    };
    std::vector<PointData> points;

    // Segments
    struct SegmentData {
        int id;
        int type;  // 0 = Line, 1 = Arc
        std::vector<int> pointIndices;

        // Arc parameters
        double centerX, centerY, centerZ;
        double radius;
        double startAngle, endAngle;
        std::array<double, 3> normal;
        bool isValid;
    };
    std::vector<SegmentData> segments;
};

/**
 * @class ProjectManager
 * @brief Manages project save/load operations
 */
class ProjectManager : public QObject
{
    Q_OBJECT

public:
    explicit ProjectManager(QObject* parent = nullptr);
    ~ProjectManager() = default;

    /**
     * @brief Save project to file
     * @param filePath Path to save file (.tubeproj)
     * @param segmentManager SegmentManager containing points/segments
     * @param stlFilePath Path to loaded STL file
     * @param outerDiameter Tube outer diameter
     * @param bendRadius Default bend radius
     * @return true on success
     */
    bool saveProject(const QString& filePath,
                     SegmentManager* segmentManager,
                     const QString& stlFilePath,
                     double outerDiameter,
                     double bendRadius);

    /**
     * @brief Load project from file
     * @param filePath Path to project file
     * @param segmentManager SegmentManager to populate
     * @param stlFilePath Output: Path to STL file to load
     * @param outerDiameter Output: Tube outer diameter
     * @param bendRadius Output: Default bend radius
     * @return true on success
     */
    bool loadProject(const QString& filePath,
                     SegmentManager* segmentManager,
                     QString& stlFilePath,
                     double& outerDiameter,
                     double& bendRadius);

    /**
     * @brief Get last error message
     */
    QString lastError() const { return m_lastError; }

    /**
     * @brief Get file filter for save/open dialogs
     */
    static QString fileFilter() { return tr("TubeCAD Project (*.tubeproj);;All Files (*)"); }

    /**
     * @brief Get default file extension
     */
    static QString defaultExtension() { return ".tubeproj"; }

signals:
    void projectSaved(const QString& filePath);
    void projectLoaded(const QString& filePath);
    void errorOccurred(const QString& error);

private:
    QJsonObject projectToJson(const ProjectData& data) const;
    bool jsonToProject(const QJsonObject& json, ProjectData& data);

    ProjectData captureProjectData(SegmentManager* segmentManager,
                                   const QString& stlFilePath,
                                   double outerDiameter,
                                   double bendRadius) const;

    bool applyProjectData(const ProjectData& data,
                          SegmentManager* segmentManager);

    QString m_lastError;
};
