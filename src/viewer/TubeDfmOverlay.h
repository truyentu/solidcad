/**
 * @file TubeDfmOverlay.h
 * @brief Layer-3 VTK overlay rendering Green/Amber/Red DFM & TIG spheres and translucent amber Welding Jig preview
 */

#pragma once

#include <QObject>

#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

#include <vector>

class vtkActor;
class vtkPolyData;
class vtkRenderer;

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TopoDS_Shape.hxx>
#include <tube/TubeToolSession.h>
#endif

class TubeDfmOverlay : public QObject
{
    Q_OBJECT

public:
    explicit TubeDfmOverlay(vtkRenderer* renderer, QObject* parent = nullptr);
    ~TubeDfmOverlay() override;

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    void sync(const std::vector<TubeCAD::App::TubeDfmMarker>& markers,
              const TopoDS_Shape& jigPreviewShape);
#endif
    void clear();

    int markerCount() const noexcept { return m_markerCount; }
    bool hasJigPreview() const noexcept { return m_jigActor != nullptr; }

private:
    void clearActorsOnly();
    void renderIfReady();

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    static vtkSmartPointer<vtkActor> buildSphereGlyphActor(
        const std::vector<TubeCAD::App::TubeDfmMarker>& markers,
        bool tigOnly,
        double radiusMm);
    static vtkSmartPointer<vtkPolyData> shapeToPolyData(const TopoDS_Shape& shape);
#endif

    vtkWeakPointer<vtkRenderer> m_renderer;
    vtkSmartPointer<vtkActor> m_stlMarkerActor;
    vtkSmartPointer<vtkActor> m_tigMarkerActor;
    vtkSmartPointer<vtkActor> m_jigActor;
    int m_markerCount = 0;
};
