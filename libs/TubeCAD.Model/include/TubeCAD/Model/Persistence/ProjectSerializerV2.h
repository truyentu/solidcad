// libs/TubeCAD.Model/include/TubeCAD/Model/Persistence/ProjectSerializerV2.h
#pragma once

#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanTransform.h>

#include <Eigen/Core>
#include <QJsonObject>
#include <QString>

#include <cstdint>
#include <vector>

namespace TubeCAD::Model {

class PartDocument;

struct ProjectScanRef {
    QString filePath;
    QString relativePath;
    qint64 originalTriangles = 0;
    qint64 displayTriangles = 0;
};

struct ProjectDatumPointV2 {
    QString name;
    Eigen::Vector3d position = Eigen::Vector3d::Zero();
    bool visible = true;
};

struct ProjectDatumAxisV2 {
    QString name;
    Eigen::Vector3d p1 = Eigen::Vector3d::Zero();
    Eigen::Vector3d p2 = Eigen::Vector3d(0.0, 0.0, 50.0);
    bool visible = true;
};

struct ProjectScanStateV2 {
    bool hasState = false;
    Scan::ScanTransform transform;
    bool cropActive = false;
    Scan::BoundingBox3f cropBox;
    std::vector<std::uint8_t> hiddenTriangleFlags;
    std::uint64_t hiddenIslandCount = 0;
    std::uint64_t hiddenTriangleCount = 0;
    bool liveSectionActive = false;
    bool liveSectionAutoClip = false;
    Eigen::Vector3d liveSectionOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d liveSectionNormal = Eigen::Vector3d::UnitZ();
    std::vector<ProjectDatumPointV2> datumPoints;
    std::vector<ProjectDatumAxisV2> datumAxes;

    bool empty() const noexcept
    {
        return !hasState && datumPoints.empty() && datumAxes.empty();
    }
};

struct ProjectMetadataV2 {
    ProjectScanRef scanRef;
    ProjectScanStateV2 scanState;
    QJsonObject tubeFrameData;
    QJsonObject legacyTubeData;
    QJsonObject rollCageData;
    std::vector<TopoRef> topoRefs;
    bool embedCachedBrepZ = true;
    std::vector<QString> loadWarnings;
};

/**
 * @brief Layer-2 headless JSON serializer for TubeCAD Project v2 (.tcproj).
 *
 * Atomically saves and restores PartDocument parametric history (custom oblique
 * reference planes, sketches with SolveSpace constraints/dimensions, all active
 * and suppressed solid/tube features, rollback bar position, TopoRefs, ScanRef,
 * ScanSessionState + 3D Datums, TubeFrameAssembly JSON, and legacy payloads).
 */
class ProjectSerializerV2 {
public:
    static constexpr int kSchemaVersion = 2;

    static QJsonObject serializeToJson(
        const PartDocument& doc,
        const ProjectMetadataV2& meta = {},
        const QString& projectFilePath = QString());

    static bool deserializeFromJson(
        const QJsonObject& root,
        PartDocument& doc,
        ProjectMetadataV2& metaOut,
        const QString& projectFilePath = QString(),
        QString* errorOut = nullptr);

    static bool saveToFile(
        const PartDocument& doc,
        const ProjectMetadataV2& meta,
        const QString& path,
        QString* errorOut = nullptr);

    static bool loadFromFile(
        PartDocument& doc,
        ProjectMetadataV2& metaOut,
        const QString& path,
        QString* errorOut = nullptr);
};

} // namespace TubeCAD::Model
