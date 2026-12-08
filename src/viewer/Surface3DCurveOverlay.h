// src/viewer/Surface3DCurveOverlay.h
// Layer 3 VTK 3D Curve Overlay for SubD3DCurveFeature (SF-28, headless-safe when vtkWidget == nullptr):
//  - Renders C2 cubic B-Spline TopoDS_Wire in cyan (#06B6D4 Light / #22D3EE Dark, 2.5 px)
//  - Marks hard-crease / sharp-break corners in amber
//  - Supports direct 3D ray picking for SweepFeature path selection & highlight
#pragma once

#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>

#include <Eigen/Core>
#include <QPointer>
#include <TopoDS_Wire.hxx>
#include <vtkSmartPointer.h>

#include <array>
#include <unordered_map>
#include <vector>

class VTKViewerWidget;
class vtkActor;

namespace TubeCAD::AppShell {

class Surface3DCurveOverlay {
public:
    explicit Surface3DCurveOverlay(VTKViewerWidget* vtkWidget = nullptr);
    ~Surface3DCurveOverlay();

    bool upsertCurveFeature(const TubeCAD::Model::SubD3DCurveFeature& feature);
    bool upsertCurveWire(int featureId,
                         const TopoDS_Wire& wire,
                         const std::vector<Eigen::Vector3d>& sharpCorners = {},
                         const std::vector<TubeCAD::Model::TopoRef>& pathEdgeRefs = {});
    void removeCurve(int featureId);
    void setHighlightedCurve(int featureId);
    void setDarkTheme(bool darkSky);
    void setVisible(bool visible);
    void clearAll();

    // Direct 3D ray picking against displayed curves (feeds SweepFeature::setPathEdgeRefs)
    bool pickNearestCurve(const Eigen::Vector3d& rayOrigin,
                          const Eigen::Vector3d& rayDir,
                          double maxRayDistMm,
                          int& outFeatureId,
                          std::vector<TubeCAD::Model::TopoRef>* outPathEdgeRefs = nullptr) const;

    // Headless inspection accessors for unit tests
    size_t curveCount() const noexcept { return m_entries.size(); }
    size_t totalSamplePointCount() const noexcept;
    size_t sharpCornerCount() const noexcept;
    int highlightedFeatureId() const noexcept { return m_highlightedId; }
    bool isVisible() const noexcept { return m_visible; }
    float lineWidthPx() const noexcept { return 2.5f; }
    std::array<unsigned char, 3> activeLineColorRgb() const noexcept;
    bool hasCurve(int featureId) const noexcept { return m_entries.find(featureId) != m_entries.end(); }

private:
    struct CurveEntry {
        int featureId = -1;
        std::vector<std::vector<Eigen::Vector3d>> polylines;
        std::vector<Eigen::Vector3d> sharpCorners;
        std::vector<TubeCAD::Model::TopoRef> pathEdgeRefs;
        vtkSmartPointer<vtkActor> lineActor;
        vtkSmartPointer<vtkActor> cornerActor;
    };

    static std::vector<std::vector<Eigen::Vector3d>> sampleWirePolylines(const TopoDS_Wire& wire);
    void rebuildActors(CurveEntry& entry);
    void updateActorStyle(CurveEntry& entry);
    void detachEntryActors(CurveEntry& entry);
    void renderNow();

    QPointer<VTKViewerWidget> m_vtkWidget;
    std::unordered_map<int, CurveEntry> m_entries;
    int m_highlightedId = -1;
    bool m_darkTheme = false;
    bool m_visible = true;
};

} // namespace TubeCAD::AppShell
