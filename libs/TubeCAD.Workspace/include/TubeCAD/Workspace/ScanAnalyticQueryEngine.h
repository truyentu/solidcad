// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/ScanAnalyticQueryEngine.h
// Layer 2 On-Demand Point2CAD Analytic Scan Query Engine (< 5 ms on ImmutableRawMesh + ScanBvh, ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <Eigen/Core>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <vector>

namespace TubeCAD::Workspace {

enum class ScanQueryKind {
    FitPlane,
    FitCylinder,
    ExtractStud,
    Raycast,
    LiveSection
};

struct ScanQueryRequest {
    ScanQueryKind kind = ScanQueryKind::FitPlane;
    Eigen::Vector3d seedPointWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d directionWorld = Eigen::Vector3d::UnitZ();
    double radiusMm = 25.0;
    double rdpTolMm = 0.10;
    std::vector<Eigen::Vector3d> explicitPointsWorld;

    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject& obj, ScanQueryRequest& out, QString* errorOut = nullptr);
};

struct ScanQueryResult {
    bool valid = false;
    QString queryType;
    QString errorCode;
    QString warningCode;
    double elapsedMs = 0.0;

    Eigen::Vector3d originOrPointMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d normalOrAxis = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d uAxis = Eigen::Vector3d::UnitX();
    Eigen::Vector3d vAxis = Eigen::Vector3d::UnitY();

    double radiusMm = 0.0;
    double nominalDiaMm = 0.0;
    double lengthMm = 0.0;
    double rmsErrorMm = 0.0;
    double maxErrorMm = 0.0;
    double arcCoverageDeg = 0.0;
    double inlierRatio = 0.0;
    int inlierCount = 0;
    QString suggestedThread;

    bool hit = false;
    double distanceMm = 0.0;
    int triangleIndex = -1;

    int polylineCount = 0;
    int rawSegmentCount = 0;
    QJsonArray polylinesJson;

    QJsonObject toJson() const;
};

class ScanAnalyticQueryEngine {
public:
    static ScanQueryResult execute(const CadWorkspaceDocument& ws, const ScanQueryRequest& req);
    static ScanQueryResult executeJson(const CadWorkspaceDocument& ws, const QJsonObject& reqJson);
};

} // namespace TubeCAD::Workspace
