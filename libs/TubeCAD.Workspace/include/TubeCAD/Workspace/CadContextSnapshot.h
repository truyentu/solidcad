// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CadContextSnapshot.h
// Layer 2 4-Tier Hierarchical CadContextSnapshot v1 (Compact | Standard | Full, AD-02/AD-04, ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <Eigen/Core>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <vector>

namespace TubeCAD::Workspace {

enum class SnapshotDetailLevel {
    Compact = 0,
    Standard = 1,
    Full = 2
};

QString snapshotDetailLevelToString(SnapshotDetailLevel level);
SnapshotDetailLevel snapshotDetailLevelFromString(const QString& text);

struct ActiveSelectionHint {
    QString handle;
    QString category;
    Eigen::Vector3d pickedPointWorld = Eigen::Vector3d::Zero();
};

struct SnapshotCaptureOptions {
    SnapshotDetailLevel detailLevel = SnapshotDetailLevel::Standard;
    QString orthoQuadSheetPngPath;
    bool includeOrthoQuadPngBase64 = false;
    QString hlrHiddenLineSvgPath;
    bool includeHlrSvg = false;
    QString stlClearanceOverlayPngPath;
    std::vector<ActiveSelectionHint> activeUserSelection;
    QJsonObject lastMeasureResult;

    // Stage 4A Local 3D ROI Crop/Zoom options for CpuOrthoIdShader
    bool hasRoiBox = false;
    Eigen::Vector3d roiMinMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d roiMaxMm = Eigen::Vector3d::Zero();
    QStringList focusHandles;
    double roiPaddingRatio = 0.20;
    int maxLabelsPerTile = 16;
};

struct CadContextSnapshot {
    QString schemaVersion = QStringLiteral("cad_context_snapshot.v1");
    SnapshotDetailLevel detailLevel = SnapshotDetailLevel::Standard;
    QJsonObject globalAndScan;
    QJsonObject parametricDag;
    QJsonObject brepWingedGraph;
    QJsonObject centerlineGraph;
    QJsonObject visualSensors;
    QJsonArray structuredDiagnostics;
    BRepTopologyReport topologyReport;

    QJsonObject toJson() const;
};

class CadContextSnapshotBuilder {
public:
    static CadContextSnapshot capture(
        const CadWorkspaceDocument& ws,
        const SnapshotCaptureOptions& opts = {});
};

} // namespace TubeCAD::Workspace
