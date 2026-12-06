// src/viewer/SheetMetalOverlay.h
// Layer-3 VTK overlay rendering SheetMetalAssembly 3D folded solids, flat 2D preview,
// translucent cyan/amber Ghost Previews, magenta Laser Etch strokes, and Press-Brake DFM markers.
#pragma once

#include <QObject>

#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

#include <unordered_map>
#include <unordered_set>
#include <vector>

class vtkActor;
class vtkPolyData;
class vtkRenderer;

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <sheetmetal/SheetToolSession.h>
#endif

class SheetMetalOverlay : public QObject
{
    Q_OBJECT

public:
    explicit SheetMetalOverlay(vtkRenderer* renderer, QObject* parent = nullptr);
    ~SheetMetalOverlay() override;

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    void syncAssembly(const TubeCAD::SheetMetalCore::SheetMetalAssembly& assembly,
                      bool flattenPreviewMode = false,
                      const std::unordered_set<int>& hiddenPartIds = {});
    void setGhostPreview(const TubeCAD::App::SheetGhostPreviewData& ghost);
    void clearGhostPreview();
#endif
    void clear();

    int partActorCount() const noexcept { return static_cast<int>(m_partActors.size()); }
    int decorationActorCount() const noexcept { return static_cast<int>(m_decorActors.size()); }
    int ghostActorCount() const noexcept { return static_cast<int>(m_ghostActors.size()); }

private:
    void clearPartActors();
    void clearDecorActors();
    void clearGhostActors();
    void renderIfReady();

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    static vtkSmartPointer<vtkPolyData> shapeToPolyData(const TopoDS_Shape& shape);
    vtkSmartPointer<vtkActor> makePolylineActor(
        const std::vector<Eigen::Vector3d>& pts,
        double r, double g, double b,
        double lineWidth) const;
    vtkSmartPointer<vtkActor> makeSphereMarkerActor(
        const Eigen::Vector3d& center,
        double radiusMm,
        double r, double g, double b) const;
#endif

    vtkWeakPointer<vtkRenderer> m_renderer;
    std::unordered_map<int, vtkSmartPointer<vtkActor>> m_partActors;
    std::vector<vtkSmartPointer<vtkActor>> m_decorActors;
    std::vector<vtkSmartPointer<vtkActor>> m_ghostActors;
};
