// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/HlrSvgExporter.h
// Layer 2 Exact OCCT TKHLR 2x2 Orthographic Visible + Hidden-Line SVG Exporter (AD-04, ZERO VTK/QtGui/QtWidgets).
#pragma once

#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QString>

namespace TubeCAD::Workspace {

struct HlrSvgExportOptions {
    int canvasSizePx = 1024;
    int curveSampleCount = 24;
};

struct HlrSvgExportReport {
    bool success = false;
    QString errorMessage;
    QString outputPath;
    QString svgContent;
    int visibleSegmentCount = 0;
    int hiddenSegmentCount = 0;
    double exportTimeMs = 0.0;
};

class HlrSvgExporter {
public:
    static HlrSvgExportReport exportQuadSheetSvg(
        const CadWorkspaceDocument& ws,
        const QString& outputSvgPath = QString(),
        const HlrSvgExportOptions& opts = {});
};

} // namespace TubeCAD::Workspace
