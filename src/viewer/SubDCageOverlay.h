// src/viewer/SubDCageOverlay.h
// Layer 3 Real-time Sub-D Cage & Smooth Limit VTK Overlay (< 4 ms in-place vtkPoints update via SubDFastTessellator).
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDFastTessellator.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Core>
#include <QPointer>
#include <vtkSmartPointer.h>

#include <optional>
#include <unordered_set>
#include <vector>

class VTKViewerWidget;
class vtkActor;
class vtkFloatArray;
class vtkPoints;
class vtkPolyData;
class vtkUnsignedCharArray;

namespace TubeCAD::AppShell {

class SubDCageOverlay {
public:
    explicit SubDCageOverlay(VTKViewerWidget* vtkWidget = nullptr);
    ~SubDCageOverlay();

    // Full topology rebuild (called only when cage topology or crease weights change)
    bool setCage(const SubDCore::SubDCage& cage);

    // Hot-loop position update (< 4 ms target: zero topology rebuild, in-place vtkPoints/vtkFloatArray update)
    bool updateControlPositions(const SubDCore::SubDCage& cage,
                                const std::vector<Eigen::Vector3d>* prevVertices = nullptr,
                                const std::vector<int>& movedVertices = {});

    // [Tab] Smooth Limit <-> Box Cage fast display toggle
    bool setDisplayMode(SubDCore::FastTessDisplayMode mode, const SubDCore::SubDCage& cage);
    SubDCore::FastTessDisplayMode displayMode() const noexcept { return m_displayMode; }

    void setSelection(const std::vector<int>& verts,
                      const std::vector<SubDCore::EdgePair>& edges,
                      const std::vector<int>& faces);
    void setInvalidFaceIndices(const std::vector<int>& invalidFaces);
    void setSymmetryPlane(const std::optional<SubDCore::SymmetryPlaneSpec>& spec,
                          const Eigen::Vector3d& bboxCenter,
                          double halfExtentMm = 140.0);
    void setScanPushBack(bool enabled);
    void setDarkTheme(bool darkSky);
    void setVisible(bool visible);
    void clear();

    bool isVisible() const noexcept { return m_visible; }
    double lastUpdateMs() const noexcept { return m_lastUpdateMs; }
    size_t invalidFaceCount() const noexcept { return m_invalidFaces.size(); }
    bool hasInvalidFaces() const noexcept { return !m_invalidFaces.empty(); }
    const SubDCore::SubDFastTessellator& tessellator() const noexcept { return m_tess; }

private:
    void rebuildSurfacePipeline();
    void updateSurfaceBuffersInPlace(const SubDCore::SubDCage& cage);
    void rebuildControlWireAndMarkers(const SubDCore::SubDCage& cage);
    void applySurfaceCellColors(const SubDCore::SubDCage& cage);
    void removeAllActors();
    void renderNow();

    QPointer<VTKViewerWidget> m_vtkWidget;
    SubDCore::SubDFastTessellator m_tess;
    SubDCore::FastTessDisplayMode m_displayMode = SubDCore::FastTessDisplayMode::SmoothLimit;

    bool m_visible = false;
    bool m_darkTheme = false;
    bool m_scanPushBack = false;
    double m_lastUpdateMs = 0.0;

    std::unordered_set<int> m_selVerts;
    std::unordered_set<uint64_t> m_selEdges;
    std::unordered_set<int> m_selFaces;
    std::unordered_set<int> m_invalidFaces;

    // Persistent VTK buffers for zero-reallocation smooth surface updates
    vtkSmartPointer<vtkPoints> m_surfPoints;
    vtkSmartPointer<vtkFloatArray> m_surfNormals;
    vtkSmartPointer<vtkUnsignedCharArray> m_surfCellColors;
    vtkSmartPointer<vtkPolyData> m_surfPolyData;
    vtkSmartPointer<vtkActor> m_surfActor;

    vtkSmartPointer<vtkActor> m_wireActor;
    vtkSmartPointer<vtkActor> m_vertMarkerActor;
    vtkSmartPointer<vtkActor> m_symPlaneActor;
};

} // namespace TubeCAD::AppShell
