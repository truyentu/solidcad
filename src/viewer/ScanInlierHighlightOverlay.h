// src/viewer/ScanInlierHighlightOverlay.h
// Stage B-4 (B4-04): Live translucent cyan (#06B6D4) VTK overlay for fitted STL scan inlier triangles.
#pragma once

#include <QObject>
#include <QPointer>

#include <vtkSmartPointer.h>

#include <cstdint>
#include <vector>

class VTKViewerWidget;
class vtkActor;
class vtkPolyDataMapper;

namespace TubeCAD::Scan {
class ImmutableRawMesh;
struct ScanTransform;
}

class ScanInlierHighlightOverlay : public QObject
{
    Q_OBJECT

public:
    explicit ScanInlierHighlightOverlay(VTKViewerWidget* viewerWidget, QObject* parent = nullptr);
    ~ScanInlierHighlightOverlay() override;

    void setInlierTriangles(
        const TubeCAD::Scan::ImmutableRawMesh* rawMesh,
        const TubeCAD::Scan::ScanTransform& transform,
        const std::vector<uint32_t>& triangleIndices);
    void clear();

    bool isVisible() const noexcept { return m_visible; }
    int highlightedTriangleCount() const noexcept { return m_highlightedCount; }

private:
    void renderIfVisible();

    QPointer<VTKViewerWidget> m_viewerWidget;
    vtkSmartPointer<vtkPolyDataMapper> m_mapper;
    vtkSmartPointer<vtkActor> m_actor;
    bool m_actorAdded = false;
    bool m_visible = false;
    int m_highlightedCount = 0;
};
