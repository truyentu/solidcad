/**
 * @file SolidFaceSelectionOverlay.h
 * @brief SOLIDWORKS-style hover (orange) and click-selection (cyan-blue) VTK highlight for a single TopoDS_Face
 */

#pragma once

#include <QObject>

#include <TopoDS_Face.hxx>
#include <vtkActor.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>

class SolidFaceSelectionOverlay : public QObject
{
    Q_OBJECT

public:
    explicit SolidFaceSelectionOverlay(vtkRenderer* renderer, QObject* parent = nullptr);
    ~SolidFaceSelectionOverlay() override;

    void setHoveredFace(const TopoDS_Face& face);
    void setSelectedFace(const TopoDS_Face& face);
    void clearHover();
    void clearSelection();
    void clearAll();

    bool hasHoveredFace() const noexcept { return !m_hoveredFace.IsNull() && m_hoverFaceActor != nullptr; }
    bool hasSelectedFace() const noexcept { return !m_selectedFace.IsNull() && m_selFaceActor != nullptr; }
    const TopoDS_Face& hoveredFace() const noexcept { return m_hoveredFace; }
    const TopoDS_Face& selectedFace() const noexcept { return m_selectedFace; }

    vtkActor* hoveredFaceActor() const noexcept { return m_hoverFaceActor.Get(); }
    vtkActor* hoveredEdgeActor() const noexcept { return m_hoverEdgeActor.Get(); }
    vtkActor* selectedFaceActor() const noexcept { return m_selFaceActor.Get(); }
    vtkActor* selectedEdgeActor() const noexcept { return m_selEdgeActor.Get(); }

private:
    void rebuildActors(const TopoDS_Face& face, bool isSelection,
                       vtkSmartPointer<vtkActor>& faceAct,
                       vtkSmartPointer<vtkActor>& edgeAct);
    void removePairNoRender(vtkSmartPointer<vtkActor>& faceAct,
                            vtkSmartPointer<vtkActor>& edgeAct);
    void render();

    vtkWeakPointer<vtkRenderer> m_renderer;
    TopoDS_Face m_hoveredFace;
    TopoDS_Face m_selectedFace;
    vtkSmartPointer<vtkActor> m_hoverFaceActor;
    vtkSmartPointer<vtkActor> m_hoverEdgeActor;
    vtkSmartPointer<vtkActor> m_selFaceActor;
    vtkSmartPointer<vtkActor> m_selEdgeActor;
};
