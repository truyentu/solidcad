// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CpuOrthoIdShader.h
// Layer 2 Pure-CPU 2x2 Orthographic Z-Buffer + Face/Body ID-Buffer Shader & Visibility-Exact Set-of-Mark (AD-04, 0 OpenGL/VTK/QtGui).
#pragma once

#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <Eigen/Core>
#include <QByteArray>
#include <QString>
#include <QStringList>

#include <map>
#include <vector>

namespace TubeCAD::Workspace {

struct PlacedSomLabel {
    QString handle;      // "B1.F1", "B1.E5", "T1"
    QString viewId;      // "front" | "top" | "right" | "iso"
    int anchorX = 0;
    int anchorY = 0;
    int rectX = 0;
    int rectY = 0;
    int rectW = 0;
    int rectH = 0;
};

struct OrthoRenderOptions {
    int imageSizePx = 1024;          // 2x2 quad sheet -> 512x512 per view
    bool drawSomLabels = true;
    bool includeEdgeLabels = true;
    int maxLabelsPerTile = 16;
    int minVisibleFacePixels = 16;
    double linearDeflectionMm = 0.25;

    // Stage 4A Local 3D ROI Crop/Zoom for small holes/chamfers/fillets
    bool hasRoiBox = false;
    Eigen::Vector3d roiMinMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d roiMaxMm = Eigen::Vector3d::Zero();
    QStringList focusHandles;        // e.g. {"B1.F6", "B1.E9"}
    double roiPaddingRatio = 0.20;
};

struct CpuOrthoRenderReport {
    bool success = false;
    QString errorMessage;
    QString outputPath;
    int width = 0;
    int height = 0;
    double renderTimeMs = 0.0;
    QByteArray pngBytes;

    bool roiActive = false;
    Eigen::Vector3d effectiveRoiMinMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d effectiveRoiMaxMm = Eigen::Vector3d::Zero();

    std::vector<PlacedSomLabel> placedLabels;
    std::map<QString, QStringList> visibleFacesByView;
    std::map<QString, QStringList> visibleEdgesByView;
    std::map<QString, QStringList> visibleBodiesByView;
    std::map<QString, QStringList> occludedFacesByView;

    // Pure RFC 2083 + zlib decoder check (0 QtGui) verifying valid PNG structure & pixel content
    bool verifyDecodedPng(int* outWidth = nullptr,
                          int* outHeight = nullptr,
                          int* outNonBackgroundPixels = nullptr) const;
};

class CpuOrthoIdShader {
public:
    static CpuOrthoRenderReport renderQuadSheet(
        const CadWorkspaceDocument& ws,
        const QString& outputPngPath = QString(),
        const OrthoRenderOptions& opts = {},
        const BRepTopologyReport* precomputedTopo = nullptr);
};

} // namespace TubeCAD::Workspace
