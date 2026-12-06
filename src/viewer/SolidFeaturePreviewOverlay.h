/**
 * @file SolidFeaturePreviewOverlay.h
 * @brief Live translucent SolidWorks-style 3D B-Rep preview, Generated-face bevel highlight & selective 3D edge glow
 */

#pragma once

#include <Eigen/Core>
#include <QObject>

#include <TopoDS_Edge.hxx>
#include <TopoDS_Shape.hxx>
#include <vtkActor.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

#include <utility>
#include <vector>

class SolidFeaturePreviewOverlay : public QObject
{
    Q_OBJECT

public:
    explicit SolidFeaturePreviewOverlay(vtkRenderer* renderer, QObject* parent = nullptr);
    ~SolidFeaturePreviewOverlay() override;

    void setPreviewShape(const TopoDS_Shape& shape, bool isCut, bool isGeneratedFaceHighlight = false);
    void setDirectionArrow(bool visible, const Eigen::Vector3d& origin,
                           const Eigen::Vector3d& dir, double lengthMm = 28.0);
    void setHoveredEdge(const TopoDS_Edge& edge);
    void setSelectedEdges(const std::vector<TopoDS_Edge>& edges);
    void clearEdgeHighlights();
    void setInstanceMarkers(const std::vector<std::pair<Eigen::Vector3d, bool>>& markers);
    void clearInstanceMarkers();
    void setRemovedFacesHighlight(const TopoDS_Shape& facesCompound);
    void clear();

    vtkActor* previewFaceActor() const noexcept { return m_previewActor.Get(); }
    vtkActor* previewEdgeActor() const noexcept { return m_edgeActor.Get(); }

private:
    void removeActorNoRender();
    void removeArrowNoRender();
    void removeEdgeHighlightsNoRender();
    void removeInstanceMarkersNoRender();
    void removeRemovedFacesNoRender();
    void render();

    vtkWeakPointer<vtkRenderer> m_renderer;
    vtkSmartPointer<vtkActor> m_previewActor;
    vtkSmartPointer<vtkActor> m_edgeActor;
    vtkSmartPointer<vtkActor> m_arrowActor;
    vtkSmartPointer<vtkActor> m_hoveredEdgeActor;
    vtkSmartPointer<vtkActor> m_selectedEdgesActor;
    vtkSmartPointer<vtkActor> m_removedFacesActor;
    std::vector<vtkSmartPointer<vtkActor>> m_markerActors;
};
