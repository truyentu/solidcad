/**
 * @file LiveSectionOverlay.cpp
 * @brief Renders coral-orange 3D section polylines and manages hardware vtkPlane Auto-Clip
 */

#include "LiveSectionOverlay.h"

#include "VTKViewerWidget.h"

#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkDoubleArray.h>
#include <vtkIdTypeArray.h>
#include <vtkMapper.h>
#include <vtkNew.h>
#include <vtkPlane.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <cmath>

LiveSectionOverlay::LiveSectionOverlay(VTKViewerWidget* viewerWidget, QObject* parent)
    : QObject(parent)
    , m_viewerWidget(viewerWidget)
{
    m_mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    m_mapper->ScalarVisibilityOff();
    m_mapper->SetResolveCoincidentTopologyToPolygonOffset();
    m_mapper->SetRelativeCoincidentTopologyLineOffsetParameters(-1.0, -4.0);

    m_actor = vtkSmartPointer<vtkActor>::New();
    m_actor->SetMapper(m_mapper);
    m_actor->PickableOff();
    m_actor->SetVisibility(0);

    if (vtkProperty* prop = m_actor->GetProperty()) {
        prop->SetColor(1.0, 0.34, 0.13);
        prop->SetLineWidth(2.6f);
        prop->SetLighting(false);
        prop->SetOpacity(1.0);
    }

    m_clipPlane = vtkSmartPointer<vtkPlane>::New();
    m_clipPlane->SetOrigin(0.0, 0.0, 0.0);
    m_clipPlane->SetNormal(0.0, 0.0, -1.0);

    if (vtkRenderer* ren = m_viewerWidget ? m_viewerWidget->getRenderer() : nullptr) {
        ren->AddActor(m_actor);
        m_actorAdded = true;
    }
}

LiveSectionOverlay::~LiveSectionOverlay()
{
    if (m_viewerWidget) {
        if (vtkActor* meshActor = m_viewerWidget->meshActor()) {
            if (vtkMapper* mapper = meshActor->GetMapper()) {
                mapper->RemoveAllClippingPlanes();
            }
        }
        if (m_actorAdded && m_actor) {
            if (vtkRenderer* ren = m_viewerWidget->getRenderer()) {
                ren->RemoveActor(m_actor);
            }
        }
    }
    m_actorAdded = false;
}

void LiveSectionOverlay::setSectionPolylines(const std::vector<std::vector<Eigen::Vector3d>>& polylines)
{
    size_t totalPts = 0ULL;
    size_t validLines = 0ULL;
    for (const auto& pl : polylines) {
        if (pl.size() >= 2ULL) {
            totalPts += pl.size();
            ++validLines;
        }
    }

    if (validLines == 0ULL || totalPts < 2ULL) {
        m_sectionVisible = false;
        if (m_actor) m_actor->SetVisibility(0);
        renderIfVisible();
        return;
    }

    vtkNew<vtkDoubleArray> coords;
    coords->SetNumberOfComponents(3);
    coords->SetNumberOfTuples(static_cast<vtkIdType>(totalPts));
    double* dst = coords->GetPointer(0);

    vtkNew<vtkIdTypeArray> offsets;
    offsets->SetNumberOfValues(static_cast<vtkIdType>(validLines + 1ULL));
    vtkIdType* offPtr = offsets->GetPointer(0);

    vtkNew<vtkIdTypeArray> connectivity;
    connectivity->SetNumberOfValues(static_cast<vtkIdType>(totalPts));
    vtkIdType* connPtr = connectivity->GetPointer(0);

    size_t ptCursor = 0ULL;
    size_t lineCursor = 0ULL;
    for (const auto& pl : polylines) {
        if (pl.size() < 2ULL) continue;
        offPtr[lineCursor++] = static_cast<vtkIdType>(ptCursor);
        for (const auto& p : pl) {
            const double x = std::isfinite(p.x()) ? p.x() : 0.0;
            const double y = std::isfinite(p.y()) ? p.y() : 0.0;
            const double z = std::isfinite(p.z()) ? p.z() : 0.0;
            dst[ptCursor * 3ULL + 0ULL] = x;
            dst[ptCursor * 3ULL + 1ULL] = y;
            dst[ptCursor * 3ULL + 2ULL] = z;
            connPtr[ptCursor] = static_cast<vtkIdType>(ptCursor);
            ++ptCursor;
        }
    }
    offPtr[lineCursor] = static_cast<vtkIdType>(ptCursor);

    vtkNew<vtkPoints> points;
    points->SetData(coords);

    vtkNew<vtkCellArray> lines;
    lines->SetData(offsets, connectivity);

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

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
    m_sectionVisible = true;
    renderIfVisible();
}

void LiveSectionOverlay::setAutoClipPlane(bool enabled, const Eigen::Vector3d& origin, const Eigen::Vector3d& normal)
{
    m_autoClipEnabled = enabled;
    if (origin.allFinite()) m_clipOrigin = origin;
    if (normal.allFinite() && normal.squaredNorm() > 1e-12) m_clipNormal = normal.normalized();
    applyAutoClipToMapper(true);
}

void LiveSectionOverlay::reapplyAutoClip()
{
    applyAutoClipToMapper(true);
}

void LiveSectionOverlay::clear()
{
    m_sectionVisible = false;
    m_autoClipEnabled = false;
    if (m_actor) m_actor->SetVisibility(0);
    applyAutoClipToMapper(true);
}

void LiveSectionOverlay::applyAutoClipToMapper(bool triggerRender)
{
    if (!m_viewerWidget) return;
    vtkActor* meshActor = m_viewerWidget->meshActor();
    vtkMapper* mapper = meshActor ? meshActor->GetMapper() : nullptr;
    if (!mapper) {
        if (triggerRender) renderIfVisible();
        return;
    }

    mapper->RemoveAllClippingPlanes();
    if (m_autoClipEnabled && m_clipPlane) {
        Eigen::Vector3d clipN = m_clipNormal.squaredNorm() > 1e-12
            ? m_clipNormal.normalized() : Eigen::Vector3d::UnitZ();
        if (vtkRenderer* ren = m_viewerWidget->getRenderer()) {
            if (vtkCamera* cam = ren->GetActiveCamera()) {
                double camPos[3] = {0.0, 0.0, 0.0};
                cam->GetPosition(camPos);
                const Eigen::Vector3d toCam(camPos[0] - m_clipOrigin.x(),
                                            camPos[1] - m_clipOrigin.y(),
                                            camPos[2] - m_clipOrigin.z());
                if (toCam.dot(clipN) >= 0.0) clipN = -clipN;
            }
        }
        m_clipPlane->SetOrigin(m_clipOrigin.x(), m_clipOrigin.y(), m_clipOrigin.z());
        m_clipPlane->SetNormal(clipN.x(), clipN.y(), clipN.z());
        m_clipPlane->Modified();
        mapper->AddClippingPlane(m_clipPlane);
    }
    mapper->Modified();
    if (triggerRender) renderIfVisible();
}

void LiveSectionOverlay::renderIfVisible()
{
    if (m_viewerWidget && m_viewerWidget->isVisible() && m_viewerWidget->renderWindow()) {
        m_viewerWidget->renderWindow()->Render();
    }
}
