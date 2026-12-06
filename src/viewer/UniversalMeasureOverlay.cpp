// src/viewer/UniversalMeasureOverlay.cpp
#include "UniversalMeasureOverlay.h"

#include "VTKViewerWidget.h"

#include <QLabel>

#include <vtkCellArray.h>
#include <vtkLine.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkSphereSource.h>

#include <algorithm>
#include <cmath>

UniversalMeasureOverlay::UniversalMeasureOverlay(VTKViewerWidget* vtkWidget, QObject* parent)
    : QObject(parent)
    , m_vtkWidget(vtkWidget)
    , m_renderer(vtkWidget ? vtkWidget->getRenderer() : nullptr)
{
    if (m_vtkWidget) {
        m_calloutLabel = new QLabel(m_vtkWidget);
        m_calloutLabel->setObjectName(QStringLiteral("UniversalMeasureCallout"));
        m_calloutLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_calloutLabel->setStyleSheet(QStringLiteral(
            "QLabel#UniversalMeasureCallout {"
            "  background-color: rgba(15, 23, 42, 224);"
            "  color: #F8FAFC;"
            "  border: 1px solid #38BDF8;"
            "  border-radius: 6px;"
            "  padding: 3px 8px;"
            "  font-family: 'Segoe UI', 'Consolas', sans-serif;"
            "  font-size: 11px;"
            "  font-weight: 600;"
            "}"));
        m_calloutLabel->hide();
    }
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_endRenderCb = vtkSmartPointer<vtkCallbackCommand>::New();
        m_endRenderCb->SetCallback(&UniversalMeasureOverlay::onVtkRenderEnd);
        m_endRenderCb->SetClientData(this);
        m_endRenderTag = m_renderer->GetRenderWindow()->AddObserver(vtkCommand::EndEvent, m_endRenderCb);
    }
}

UniversalMeasureOverlay::~UniversalMeasureOverlay()
{
    if (m_renderer && m_renderer->GetRenderWindow() && m_endRenderTag != 0) {
        m_renderer->GetRenderWindow()->RemoveObserver(m_endRenderTag);
        m_endRenderTag = 0;
    }
    removeAllActorsNoRender();
    if (m_calloutLabel) m_calloutLabel->deleteLater();
}

vtkSmartPointer<vtkActor> UniversalMeasureOverlay::makeLineActor(
    const Eigen::Vector3d& a, const Eigen::Vector3d& b,
    double r, double g, double bl, float lineWidth, bool dashed)
{
    auto pts = vtkSmartPointer<vtkPoints>::New();
    auto cells = vtkSmartPointer<vtkCellArray>::New();
    const double len = (b - a).norm();
    if (dashed && len > 2.0) {
        const int segs = std::clamp(static_cast<int>(len / 3.0), 4, 40);
        const Eigen::Vector3d d = b - a;
        for (int i = 0; i < segs; i += 2) {
            const double t0 = static_cast<double>(i) / segs;
            const double t1 = std::min(1.0, static_cast<double>(i + 1) / segs);
            const Eigen::Vector3d p0 = a + d * t0;
            const Eigen::Vector3d p1 = a + d * t1;
            const vtkIdType id0 = pts->InsertNextPoint(p0.x(), p0.y(), p0.z());
            const vtkIdType id1 = pts->InsertNextPoint(p1.x(), p1.y(), p1.z());
            vtkIdType ids[2] = {id0, id1};
            cells->InsertNextCell(2, ids);
        }
    } else {
        const vtkIdType id0 = pts->InsertNextPoint(a.x(), a.y(), a.z());
        const vtkIdType id1 = pts->InsertNextPoint(b.x(), b.y(), b.z());
        vtkIdType ids[2] = {id0, id1};
        cells->InsertNextCell(2, ids);
    }

    auto pd = vtkSmartPointer<vtkPolyData>::New();
    pd->SetPoints(pts);
    pd->SetLines(cells);
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(pd);
    mapper->SetResolveCoincidentTopologyToPolygonOffset();

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->PickableOff();
    actor->GetProperty()->SetColor(r, g, bl);
    actor->GetProperty()->SetLineWidth(lineWidth);
    actor->GetProperty()->SetLighting(false);
    return actor;
}

vtkSmartPointer<vtkActor> UniversalMeasureOverlay::makeSphereActor(
    const Eigen::Vector3d& center, double radiusMm, double r, double g, double bl)
{
    vtkNew<vtkSphereSource> sph;
    sph->SetCenter(center.x(), center.y(), center.z());
    sph->SetRadius(radiusMm);
    sph->SetThetaResolution(16);
    sph->SetPhiResolution(16);
    sph->Update();

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(sph->GetOutput());
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->PickableOff();
    actor->GetProperty()->SetColor(r, g, bl);
    actor->GetProperty()->SetLighting(false);
    return actor;
}

void UniversalMeasureOverlay::removeAllActorsNoRender()
{
    if (!m_renderer) return;
    auto rm = [this](vtkSmartPointer<vtkActor>& a) {
        if (a) { m_renderer->RemoveActor(a); a = nullptr; }
    };
    rm(m_mainLineActor);
    rm(m_p1SphereActor);
    rm(m_p2SphereActor);
    rm(m_dxActor);
    rm(m_dyActor);
    rm(m_dzActor);
}

void UniversalMeasureOverlay::setMeasurement(const TubeCAD::Model::MeasureResult& result,
                                             bool showDeltaXyz,
                                             bool lightweightIdleMode)
{
    removeAllActorsNoRender();
    if (!result.valid || !m_renderer) {
        m_visible = false;
        if (m_calloutLabel) m_calloutLabel->hide();
        if (m_renderer && m_renderer->GetRenderWindow()) m_renderer->GetRenderWindow()->Render();
        return;
    }

    m_visible = true;
    const Eigen::Vector3d p1 = result.point1World;
    const Eigen::Vector3d p2 = result.point2World;
    const double dist = (p2 - p1).norm();
    const double dotR = std::clamp(dist * 0.025, 0.9, 3.0);

    m_p1SphereActor = makeSphereActor(p1, dotR, 0.98, 0.80, 0.08);
    m_renderer->AddActor(m_p1SphereActor);

    if (dist > 1e-4) {
        m_p2SphereActor = makeSphereActor(p2, dotR, 0.22, 0.74, 0.97);
        m_mainLineActor = makeLineActor(p1, p2, 0.98, 0.80, 0.08, lightweightIdleMode ? 2.2f : 3.0f, false);
        m_renderer->AddActor(m_p2SphereActor);
        m_renderer->AddActor(m_mainLineActor);

        if (showDeltaXyz && !lightweightIdleMode) {
            const Eigen::Vector3d px(p2.x(), p1.y(), p1.z());
            const Eigen::Vector3d pxy(p2.x(), p2.y(), p1.z());
            if (std::abs(p2.x() - p1.x()) > 1e-3) {
                m_dxActor = makeLineActor(p1, px, 0.94, 0.27, 0.27, 2.0f, true);
                m_renderer->AddActor(m_dxActor);
            }
            if (std::abs(p2.y() - p1.y()) > 1e-3) {
                m_dyActor = makeLineActor(px, pxy, 0.13, 0.77, 0.37, 2.0f, true);
                m_renderer->AddActor(m_dyActor);
            }
            if (std::abs(p2.z() - p1.z()) > 1e-3) {
                m_dzActor = makeLineActor(pxy, p2, 0.23, 0.51, 0.96, 2.0f, true);
                m_renderer->AddActor(m_dzActor);
            }
        }
        m_anchorWorld = 0.5 * (p1 + p2);
    } else {
        m_anchorWorld = p1;
    }

    if (m_calloutLabel) {
        const QString text = result.formatViewportLabel(showDeltaXyz && !lightweightIdleMode);
        if (!text.isEmpty() && !lightweightIdleMode) {
            m_calloutLabel->setText(text);
            m_calloutLabel->adjustSize();
            m_calloutLabel->show();
            m_calloutLabel->raise();
            updateLabelScreenPosition();
        } else {
            m_calloutLabel->hide();
        }
    }

    if (m_renderer->GetRenderWindow()) m_renderer->GetRenderWindow()->Render();
}

void UniversalMeasureOverlay::clear()
{
    removeAllActorsNoRender();
    m_visible = false;
    if (m_calloutLabel) m_calloutLabel->hide();
    if (m_renderer && m_renderer->GetRenderWindow()) m_renderer->GetRenderWindow()->Render();
}

void UniversalMeasureOverlay::onVtkRenderEnd(vtkObject*, unsigned long, void* clientData, void*)
{
    if (auto* self = static_cast<UniversalMeasureOverlay*>(clientData)) {
        if (self->m_visible && self->m_calloutLabel && self->m_calloutLabel->isVisible()) {
            self->updateLabelScreenPosition();
        }
    }
}

void UniversalMeasureOverlay::updateLabelScreenPosition()
{
    if (!m_visible || !m_calloutLabel || !m_vtkWidget || !m_renderer) return;
    m_renderer->SetWorldPoint(m_anchorWorld.x(), m_anchorWorld.y(), m_anchorWorld.z(), 1.0);
    m_renderer->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    m_renderer->GetDisplayPoint(dp);
    if (!std::isfinite(dp[0]) || !std::isfinite(dp[1])) return;

    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    const int qtX = static_cast<int>(std::lround(dp[0] / dpr)) - m_calloutLabel->width() / 2;
    const int qtY = m_vtkWidget->height() - 1 - static_cast<int>(std::lround(dp[1] / dpr)) - m_calloutLabel->height() - 10;
    const int cx = std::clamp(qtX, 8, std::max(8, m_vtkWidget->width() - m_calloutLabel->width() - 8));
    const int cy = std::clamp(qtY, 8, std::max(8, m_vtkWidget->height() - m_calloutLabel->height() - 8));
    m_calloutLabel->move(cx, cy);
}
