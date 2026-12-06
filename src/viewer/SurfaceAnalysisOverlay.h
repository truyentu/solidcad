// src/viewer/SurfaceAnalysisOverlay.h
// Layer 3 VTK Surface Analysis & Diagnostic Overlay (INS-SF-03 & INS-SF-04, headless-safe when vtkWidget == nullptr):
//  - Deviation Heatmap [H] (5-band Blue-Cyan-Green-Yellow-Red LUT)
//  - Zebra Reflection Stripes [Z] (< 4 ms vertex reflection stripe shader)
//  - Live Draft Angle Map (Red <0 / Yellow 0..min / Green >=min)
//  - Keep-Out Clearance Glow [K] + 4 Wheel Arch Envelopes wireframe (Q4)
//  - Red Clamped Vertex markers (WARN_THICKEN_CLAMPED) + [Locate Worst] camera focus
//  - Orange Dangling Endpoint markers (ERR_SPLIT_CURVE_INCOMPLETE)
//  - Crimson DiagnosticFallback faces (ERR_BREP_CONVERT_INVALID)
//  - Distinct per-panelUid pastel colors (Split Panels) & fast < 50 ms split strip preview
#pragma once

#include <TubeCAD/SubDCore/KeepOutClearanceEngine.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDFastTessellator.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>
#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>

#include <Eigen/Core>
#include <QPointer>
#include <vtkSmartPointer.h>

#include <array>
#include <cstdint>
#include <vector>

class VTKViewerWidget;
class vtkActor;
class vtkPoints;
class vtkPolyData;
class vtkUnsignedCharArray;

namespace TubeCAD::AppShell {

class SurfaceAnalysisOverlay {
public:
    explicit SurfaceAnalysisOverlay(VTKViewerWidget* vtkWidget = nullptr);
    ~SurfaceAnalysisOverlay();

    // Surface color inspection modes (radio-exclusive surface color actor)
    bool updateHeatmapOverlay(const SubDCore::SubDCage& cage,
                              const SubDCore::SignedDeviationMap& devMap,
                              double rangeMm = 0.50);
    bool updateZebraOverlay(const SubDCore::SubDCage& cage,
                            const Eigen::Vector3d& viewDir = Eigen::Vector3d(0.0, 0.0, 1.0),
                            int stripeCount = 16,
                            bool horizontal = true);
    SubDCore::DraftAnalysisResult updateDraftOverlay(const SubDCore::SubDCage& cage,
                                                     const Eigen::Vector3d& pullDir = Eigen::Vector3d::UnitZ(),
                                                     double minDraftDeg = 2.0);
    bool updateKeepOutGlow(const SubDCore::SubDCage& cage,
                           const SubDCore::KeepOutQueryResult& query,
                           double minClearanceMm = 10.0);
    void clearSurfaceColorOverlay();

    // 4 Wheel Arch Envelopes (Q4) translucent cyan wireframes
    void setWheelArchEnvelopes(const std::vector<SubDCore::WheelArchEnvelope>& envelopes);
    void clearWheelArchEnvelopes();

    // Red clamped vertices (GB-SF-NEG-01) & [Locate Worst] camera zoom-to
    void setClampedVertices(const SubDCore::SubDCage& cage, const std::vector<int>& clampedIndices);
    void clearClampedVertices();
    void focusCameraOnPoint(const Eigen::Vector3d& pt, double radiusMm = 45.0);

    // Orange dangling split-curve endpoints (ERR_SPLIT_CURVE_INCOMPLETE)
    void setOpenEndpointMarkers(const std::vector<Eigen::Vector3d>& pts);
    void clearOpenEndpointMarkers();

    // Crimson DiagnosticFallback faces (ERR_BREP_CONVERT_INVALID)
    void setDiagnosticErrorFaces(const SubDCore::SubDCage& cage, const std::vector<int>& badBaseFaces);
    void clearDiagnosticErrorFaces();

    // Distinct pastel panel actors (Split Panels + Gap) & fast < 50 ms strip preview
    void setSplitPanelsShapes(const std::vector<SurfaceBRep::SplitPanelPiece>& panels,
                              uint64_t highlightedPanelUid = 0);
    void clearSplitPanelsShapes();
    void setSplitStripPreview(const std::vector<std::vector<Eigen::Vector3d>>& polylines);
    void clearSplitStripPreview();

    void setDarkTheme(bool darkSky);
    void clearAll();

    // Headless inspection accessors for unit tests
    double lastUpdateMs() const noexcept { return m_lastUpdateMs; }
    int wheelArchEnvelopeCount() const noexcept { return m_wheelArchCount; }
    size_t clampedMarkerCount() const noexcept { return m_clampedMarkerCount; }
    size_t openEndpointMarkerCount() const noexcept { return m_openEndpointCount; }
    size_t diagnosticErrorFaceCount() const noexcept { return m_diagErrorFaceCount; }
    size_t splitPanelActorCount() const noexcept { return m_panelCount; }
    const std::vector<std::array<unsigned char, 3>>& lastVertexColorsRgb() const noexcept { return m_lastVertexColors; }

private:
    bool ensureTessellator(const SubDCore::SubDCage& cage);
    bool uploadColoredSurfaceMesh(const SubDCore::FastTessMesh& mesh,
                                  const std::vector<std::array<unsigned char, 3>>& ptRgb,
                                  double opacity = 0.94,
                                  bool renderImmediately = true);
    vtkSmartPointer<vtkActor> buildPointGlyphActor(const std::vector<Eigen::Vector3d>& pts,
                                                   unsigned char r, unsigned char g, unsigned char b,
                                                   float pointSize);
    void removeActor(vtkSmartPointer<vtkActor>& actor);
    void renderNow();

    QPointer<VTKViewerWidget> m_vtkWidget;
    SubDCore::SubDFastTessellator m_tess;
    uint64_t m_cachedTopoHash = 0;

    bool m_darkTheme = false;
    double m_lastUpdateMs = 0.0;
    int m_wheelArchCount = 0;
    size_t m_clampedMarkerCount = 0;
    size_t m_openEndpointCount = 0;
    size_t m_diagErrorFaceCount = 0;
    size_t m_panelCount = 0;
    std::vector<std::array<unsigned char, 3>> m_lastVertexColors;

    vtkSmartPointer<vtkPoints> m_colorPoints;
    vtkSmartPointer<vtkUnsignedCharArray> m_colorScalars;
    vtkSmartPointer<vtkPolyData> m_colorPolyData;
    vtkSmartPointer<vtkActor> m_colorActor;

    std::vector<vtkSmartPointer<vtkActor>> m_wheelArchActors;
    vtkSmartPointer<vtkActor> m_clampedActor;
    vtkSmartPointer<vtkActor> m_openEndActor;
    vtkSmartPointer<vtkActor> m_diagErrorActor;
    std::vector<vtkSmartPointer<vtkActor>> m_panelActors;
    vtkSmartPointer<vtkActor> m_stripPreviewActor;
};

} // namespace TubeCAD::AppShell
