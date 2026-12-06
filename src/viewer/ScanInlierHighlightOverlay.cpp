// src/viewer/ScanInlierHighlightOverlay.cpp
// Stage B-4 (B4-04): Translucent cyan (#06B6D4) inlier triangle highlight over the active STL mesh.
#include "ScanInlierHighlightOverlay.h"

#include "VTKViewerWidget.h"

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanTransform.h>

#include <vtkActor.h>
#include <vtkCellArray.h>
#include <vtkDoubleArray.h>
#include <vtkIdTypeArray.h>
#include <vtkNew.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

ScanInlierHighlightOverlay::ScanInlierHighlightOverlay(VTKViewerWidget* viewerWidget, QObject* parent)
    : QObject(parent)
    , m_viewerWidget(viewerWidget)
{
    m_mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    m_mapper->ScalarVisibilityOff();
    m_mapper->SetResolveCoincidentTopologyToPolygonOffset();
    m_mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-2.0, -2.0);

    m_actor = vtkSmartPointer<vtkActor>::New();
    m_actor->SetMapper(m_mapper);
    m_actor->PickableOff();
    m_actor->SetVisibility(0);

    if (vtkProperty* prop = m_actor->GetProperty()) {
        // Cyan #06B6D4
        prop->SetColor(6.0 / 255.0, 182.0 / 255.0, 212.0 / 255.0);
        prop->SetOpacity(0.62);
        prop->SetLighting(false);
    }

    if (vtkRenderer* ren = m_viewerWidget ? m_viewerWidget->getRenderer() : nullptr) {
        ren->AddActor(m_actor);
        m_actorAdded = true;
    }
}

ScanInlierHighlightOverlay::~ScanInlierHighlightOverlay()
{
    // Safe teardown: detach actor without triggering Render() on a tearing-down OpenGL context.
    if (m_actorAdded && m_actor && m_viewerWidget) {
        if (vtkRenderer* ren = m_viewerWidget->getRenderer()) {
            ren->RemoveActor(m_actor);
        }
    }
    m_actorAdded = false;
}

void ScanInlierHighlightOverlay::setInlierTriangles(
    const TubeCAD::Scan::ImmutableRawMesh* rawMesh,
    const TubeCAD::Scan::ScanTransform& transform,
    const std::vector<uint32_t>& triangleIndices)
{
    if (!rawMesh || rawMesh->empty() || triangleIndices.empty()) {
        clear();
        return;
    }

    const uint64_t totalRawTris = rawMesh->triangleCount();
    const float* verts = rawMesh->vertexData();
    if (!verts || totalRawTris == 0ULL) {
        clear();
        return;
    }

    std::vector<uint32_t> validTris;
    validTris.reserve(std::min<size_t>(triangleIndices.size(), 60000ULL));
    for (uint32_t t : triangleIndices) {
        if (static_cast<uint64_t>(t) < totalRawTris) {
            validTris.push_back(t);
            if (validTris.size() >= 60000ULL) break;
        }
    }
    if (validTris.empty()) {
        clear();
        return;
    }

    const size_t triCount = validTris.size();
    const size_t ptCount = triCount * 3ULL;

    vtkNew<vtkDoubleArray> coords;
    coords->SetNumberOfComponents(3);
    coords->SetNumberOfTuples(static_cast<vtkIdType>(ptCount));
    double* dst = coords->GetPointer(0);

    vtkNew<vtkIdTypeArray> offsets;
    offsets->SetNumberOfValues(static_cast<vtkIdType>(triCount + 1ULL));
    vtkIdType* offPtr = offsets->GetPointer(0);

    vtkNew<vtkIdTypeArray> conn;
    conn->SetNumberOfValues(static_cast<vtkIdType>(ptCount));
    vtkIdType* connPtr = conn->GetPointer(0);

    for (size_t i = 0; i < triCount; ++i) {
        const float* tv = verts + static_cast<size_t>(validTris[i]) * 9ULL;
        const size_t basePt = i * 3ULL;
        offPtr[i] = static_cast<vtkIdType>(basePt);
        for (size_t k = 0; k < 3ULL; ++k) {
            const Eigen::Vector3d w = transform.rawToWorld({
                double(tv[k * 3ULL + 0ULL]),
                double(tv[k * 3ULL + 1ULL]),
                double(tv[k * 3ULL + 2ULL])});
            const size_t pIdx = basePt + k;
            dst[pIdx * 3ULL + 0ULL] = std::isfinite(w.x()) ? w.x() : 0.0;
            dst[pIdx * 3ULL + 1ULL] = std::isfinite(w.y()) ? w.y() : 0.0;
            dst[pIdx * 3ULL + 2ULL] = std::isfinite(w.z()) ? w.z() : 0.0;
            connPtr[pIdx] = static_cast<vtkIdType>(pIdx);
        }
    }
    offPtr[triCount] = static_cast<vtkIdType>(ptCount);

    vtkNew<vtkPoints> points;
    points->SetData(coords);

    vtkNew<vtkCellArray> polys;
    polys->SetData(offsets, conn);

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetPolys(polys);

    m_mapper->SetInputData(polyData);
    m_mapper->Modified();

    if (m_actor) {
        if (!m_actorAdded) {
            if (vtkRenderer* ren = m_viewerWidget ? m_viewerWidget->getRenderer() : nullptr) {
                ren->AddActor(m_actor);
                m_actorAdded = true;
            }
        }
        m_actor->SetVisibility(1);
    }
    m_visible = true;
    m_highlightedCount = static_cast<int>(triCount);
    renderIfVisible();
}

void ScanInlierHighlightOverlay::clear()
{
    const bool wasVisible = m_visible;
    m_visible = false;
    m_highlightedCount = 0;
    if (m_actor) m_actor->SetVisibility(0);
    if (wasVisible) renderIfVisible();
}

void ScanInlierHighlightOverlay::renderIfVisible()
{
    if (m_viewerWidget && m_viewerWidget->isVisible() && m_viewerWidget->renderWindow()) {
        m_viewerWidget->renderWindow()->Render();
    }
}
