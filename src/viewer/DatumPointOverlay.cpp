/**
 * @file DatumPointOverlay.cpp
 * @brief Renders 3D Datum Points and SolidWorks Orange/Cyan-Blue highlight glows for Datum Points and Lines/Axes
 */

#include "DatumPointOverlay.h"

#include "core/datum/DatumManager.h"

#include <vtkAppendPolyData.h>
#include <vtkLineSource.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkSphereSource.h>
#include <vtkTextProperty.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr double kNormalPointRgb[3] = {0.96, 0.65, 0.12};
constexpr double kSwHoverRgb[3] = {1.0, 0.55, 0.0};
constexpr double kSwSelectedRgb[3] = {0.0, 0.72, 1.0};

bool projectWorldToDisplay(vtkRenderer* ren, const Eigen::Vector3d& w, double out[3])
{
    if (!ren || !w.allFinite()) return false;
    ren->SetWorldPoint(w.x(), w.y(), w.z(), 1.0);
    ren->WorldToDisplay();
    ren->GetDisplayPoint(out);
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}

vtkSmartPointer<vtkActor> makeCrossActor(const Eigen::Vector3d& p, double arm)
{
    auto append = vtkSmartPointer<vtkAppendPolyData>::New();
    const Eigen::Vector3d dirs[3] = {Eigen::Vector3d::UnitX(), Eigen::Vector3d::UnitY(), Eigen::Vector3d::UnitZ()};
    for (const auto& d : dirs) {
        auto line = vtkSmartPointer<vtkLineSource>::New();
        const Eigen::Vector3d a = p - d * arm;
        const Eigen::Vector3d b = p + d * arm;
        line->SetPoint1(a.x(), a.y(), a.z());
        line->SetPoint2(b.x(), b.y(), b.z());
        line->Update();
        append->AddInputData(line->GetOutput());
    }
    append->Update();

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(append->GetOutputPort());
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->LightingOff();
    actor->GetProperty()->SetLineWidth(2.0f);
    actor->SetPickable(0);
    return actor;
}

bool computeAxisEndpoints(const DatumAxis& axis, Eigen::Vector3d& outStart, Eigen::Vector3d& outEnd)
{
    const Eigen::Vector3d p1(axis.point1.X(), axis.point1.Y(), axis.point1.Z());
    const Eigen::Vector3d p2(axis.point2.X(), axis.point2.Y(), axis.point2.Z());
    const Eigen::Vector3d d = p2 - p1;
    const double len = d.norm();
    if (!std::isfinite(len) || len < 1e-9) return false;
    const Eigen::Vector3d u = d / len;
    const Eigen::Vector3d mid = 0.5 * (p1 + p2);
    const double halfLen = std::max(0.5 * axis.displayLength, 0.5 * len);
    outStart = mid - u * halfLen;
    outEnd = mid + u * halfLen;
    return outStart.allFinite() && outEnd.allFinite();
}

} // namespace

DatumPointOverlay::DatumPointOverlay(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
}

DatumPointOverlay::~DatumPointOverlay()
{
    removeAllActors();
}

void DatumPointOverlay::removeDraftActors()
{
    if (m_renderer) {
        for (const auto& prop : m_draftActors) {
            if (prop) m_renderer->RemoveViewProp(prop);
        }
    }
    m_draftActors.clear();
}

void DatumPointOverlay::removeAllActors()
{
    removeDraftActors();
    if (m_renderer) {
        for (auto it = m_points.cbegin(); it != m_points.cend(); ++it) {
            if (it->sphereActor) m_renderer->RemoveActor(it->sphereActor);
            if (it->crossActor) m_renderer->RemoveActor(it->crossActor);
            if (it->labelActor) m_renderer->RemoveActor(it->labelActor);
        }
        if (m_hoverAxisActor) m_renderer->RemoveActor(m_hoverAxisActor);
        if (m_selectedAxisActor) m_renderer->RemoveActor(m_selectedAxisActor);
        if (m_axisLabelActor) m_renderer->RemoveActor(m_axisLabelActor);
    }
    m_points.clear();
    m_hoverAxisActor = nullptr;
    m_selectedAxisActor = nullptr;
    m_axisLabelActor = nullptr;
    m_hoveredPointId = -1;
    m_selectedPointId = -1;
    m_hoveredAxisId = -1;
    m_selectedAxisId = -1;
}

int DatumPointOverlay::addPoint(const QString& name, const Eigen::Vector3d& position)
{
    if (!m_renderer || !position.allFinite()) return -1;
    const int id = m_nextPointId++;

    PointVisual vis;
    vis.data = {id, name.isEmpty() ? QStringLiteral("Datum Point %1").arg(id) : name, position, true};

    auto sphere = vtkSmartPointer<vtkSphereSource>::New();
    sphere->SetCenter(0.0, 0.0, 0.0);
    sphere->SetRadius(4.0);
    sphere->SetThetaResolution(18);
    sphere->SetPhiResolution(18);
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(sphere->GetOutputPort());

    vis.sphereActor = vtkSmartPointer<vtkActor>::New();
    vis.sphereActor->SetMapper(mapper);
    vis.sphereActor->SetPosition(position.x(), position.y(), position.z());
    vis.sphereActor->GetProperty()->LightingOff();
    vis.sphereActor->SetPickable(1);

    vis.crossActor = makeCrossActor(position, 9.0);

    vis.labelActor = vtkSmartPointer<vtkBillboardTextActor3D>::New();
    vis.labelActor->SetInput(vis.data.name.toUtf8().constData());
    vis.labelActor->SetPosition(position.x(), position.y(), position.z());
    vis.labelActor->SetDisplayOffset(8, 8);
    vis.labelActor->SetPickable(0);
    if (auto* tp = vis.labelActor->GetTextProperty()) {
        tp->SetFontSize(12);
        tp->SetBold(1);
        tp->ShadowOn();
    }

    m_renderer->AddActor(vis.sphereActor);
    m_renderer->AddActor(vis.crossActor);
    m_renderer->AddActor(vis.labelActor);
    m_points.insert(id, vis);

    applyPointStyle(id);
    updatePointVisibility(id);
    render();
    return id;
}

bool DatumPointOverlay::removePoint(int id)
{
    auto it = m_points.find(id);
    if (it == m_points.end()) return false;
    if (m_renderer) {
        if (it->sphereActor) m_renderer->RemoveActor(it->sphereActor);
        if (it->crossActor) m_renderer->RemoveActor(it->crossActor);
        if (it->labelActor) m_renderer->RemoveActor(it->labelActor);
    }
    m_points.erase(it);
    if (m_hoveredPointId == id) m_hoveredPointId = -1;
    if (m_selectedPointId == id) m_selectedPointId = -1;
    render();
    return true;
}

void DatumPointOverlay::clearPoints()
{
    if (m_renderer) {
        for (auto it = m_points.cbegin(); it != m_points.cend(); ++it) {
            if (it->sphereActor) m_renderer->RemoveActor(it->sphereActor);
            if (it->crossActor) m_renderer->RemoveActor(it->crossActor);
            if (it->labelActor) m_renderer->RemoveActor(it->labelActor);
        }
    }
    m_points.clear();
    m_hoveredPointId = -1;
    m_selectedPointId = -1;
    render();
}

void DatumPointOverlay::setPointVisible(int id, bool visible)
{
    auto it = m_points.find(id);
    if (it == m_points.end()) return;
    it->data.isVisible = visible;
    updatePointVisibility(id);
    render();
}

const DatumPointItem* DatumPointOverlay::point(int id) const
{
    auto it = m_points.constFind(id);
    return (it != m_points.constEnd()) ? &it->data : nullptr;
}

std::vector<DatumPointItem> DatumPointOverlay::points() const
{
    std::vector<DatumPointItem> out;
    out.reserve(static_cast<size_t>(m_points.size()));
    for (auto it = m_points.cbegin(); it != m_points.cend(); ++it) out.push_back(it->data);
    return out;
}

void DatumPointOverlay::setHoveredPoint(int id)
{
    const int next = m_points.contains(id) ? id : -1;
    if (m_hoveredPointId == next) return;
    const int prev = m_hoveredPointId;
    m_hoveredPointId = next;
    if (prev >= 0) { applyPointStyle(prev); updatePointVisibility(prev); }
    if (m_hoveredPointId >= 0) { applyPointStyle(m_hoveredPointId); updatePointVisibility(m_hoveredPointId); }
    render();
}

void DatumPointOverlay::setSelectedPoint(int id)
{
    const int next = m_points.contains(id) ? id : -1;
    if (m_selectedPointId == next) return;
    const int prev = m_selectedPointId;
    m_selectedPointId = next;
    if (prev >= 0) { applyPointStyle(prev); updatePointVisibility(prev); }
    if (m_selectedPointId >= 0) { applyPointStyle(m_selectedPointId); updatePointVisibility(m_selectedPointId); }
    render();
    emit pointSelectionChanged(m_selectedPointId);
}

void DatumPointOverlay::setHoveredAxis(int axisId)
{
    const int next = (m_datumManager && m_datumManager->getAxis(axisId)) ? axisId : -1;
    if (m_hoveredAxisId == next) return;
    m_hoveredAxisId = next;
    rebuildAxisGlowActor((m_hoveredAxisId >= 0 && m_hoveredAxisId != m_selectedAxisId) ? m_hoveredAxisId : -1, false);
    render();
}

void DatumPointOverlay::setSelectedAxis(int axisId)
{
    const int next = (m_datumManager && m_datumManager->getAxis(axisId)) ? axisId : -1;
    if (m_selectedAxisId == next) return;
    m_selectedAxisId = next;
    rebuildAxisGlowActor(m_selectedAxisId, true);
    if (m_hoveredAxisId == m_selectedAxisId) rebuildAxisGlowActor(-1, false);
    render();
    emit axisSelectionChanged(m_selectedAxisId);
}

void DatumPointOverlay::clearAllHighlights()
{
    setHoveredPoint(-1);
    setSelectedPoint(-1);
    setHoveredAxis(-1);
    setSelectedAxis(-1);
}

int DatumPointOverlay::findPointAtScreenPos(int screenX, int screenY, double tolerancePx) const
{
    if (!m_renderer || m_points.isEmpty()) return -1;
    double bestDist = tolerancePx;
    int bestId = -1;
    for (auto it = m_points.cbegin(); it != m_points.cend(); ++it) {
        if (!it->data.isVisible && it.key() != m_selectedPointId && it.key() != m_hoveredPointId) continue;
        double dp[3];
        if (!projectWorldToDisplay(m_renderer, it->data.position, dp)) continue;
        const double dist = std::hypot(dp[0] - screenX, dp[1] - screenY);
        if (dist < bestDist) {
            bestDist = dist;
            bestId = it.key();
        }
    }
    return bestId;
}

int DatumPointOverlay::findAxisAtScreenPos(int screenX, int screenY, double tolerancePx) const
{
    if (!m_renderer || !m_datumManager) return -1;
    double bestDist = tolerancePx;
    int bestId = -1;
    for (const auto& ax : m_datumManager->axes()) {
        if (!ax.isVisible && ax.id != m_selectedAxisId && ax.id != m_hoveredAxisId) continue;
        Eigen::Vector3d a, b;
        if (!computeAxisEndpoints(ax, a, b)) continue;
        double d1[3], d2[3];
        if (!projectWorldToDisplay(m_renderer, a, d1) || !projectWorldToDisplay(m_renderer, b, d2)) continue;
        const double dx = d2[0] - d1[0], dy = d2[1] - d1[1];
        const double len2 = dx * dx + dy * dy;
        if (len2 < 1e-6) continue;
        const double t = std::clamp(((screenX - d1[0]) * dx + (screenY - d1[1]) * dy) / len2, 0.0, 1.0);
        const double dist = std::hypot(screenX - (d1[0] + t * dx), screenY - (d1[1] + t * dy));
        if (dist < bestDist) {
            bestDist = dist;
            bestId = ax.id;
        }
    }
    return bestId;
}

void DatumPointOverlay::applyPointStyle(int id)
{
    auto it = m_points.find(id);
    if (it == m_points.end()) return;
    const bool sel = (id == m_selectedPointId);
    const bool hov = (id == m_hoveredPointId);
    const double* rgb = sel ? kSwSelectedRgb : (hov ? kSwHoverRgb : kNormalPointRgb);
    const double scale = sel ? 1.5 : (hov ? 1.3 : 1.0);

    if (it->sphereActor) {
        it->sphereActor->GetProperty()->SetColor(rgb[0], rgb[1], rgb[2]);
        it->sphereActor->SetScale(scale);
    }
    if (it->crossActor) {
        it->crossActor->GetProperty()->SetColor(rgb[0], rgb[1], rgb[2]);
        it->crossActor->GetProperty()->SetLineWidth(sel ? 3.5f : (hov ? 3.0f : 2.0f));
    }
    if (it->labelActor && it->labelActor->GetTextProperty()) {
        it->labelActor->GetTextProperty()->SetColor(rgb[0], rgb[1], rgb[2]);
        it->labelActor->GetTextProperty()->SetFontSize(sel ? 14 : (hov ? 13 : 12));
    }
}

void DatumPointOverlay::updatePointVisibility(int id)
{
    auto it = m_points.find(id);
    if (it == m_points.end()) return;
    const int vis = (it->data.isVisible || id == m_selectedPointId || id == m_hoveredPointId) ? 1 : 0;
    if (it->sphereActor) it->sphereActor->SetVisibility(vis);
    if (it->crossActor) it->crossActor->SetVisibility(vis);
    if (it->labelActor) it->labelActor->SetVisibility(vis);
}

void DatumPointOverlay::rebuildAxisGlowActor(int axisId, bool isSelected)
{
    if (!m_renderer) return;
    auto& slot = isSelected ? m_selectedAxisActor : m_hoverAxisActor;
    if (slot) { m_renderer->RemoveActor(slot); slot = nullptr; }
    if (isSelected && m_axisLabelActor) { m_renderer->RemoveActor(m_axisLabelActor); m_axisLabelActor = nullptr; }
    if (axisId < 0 || !m_datumManager) return;

    const DatumAxis* ax = m_datumManager->getAxis(axisId);
    if (!ax) return;
    Eigen::Vector3d a, b;
    if (!computeAxisEndpoints(*ax, a, b)) return;

    auto line = vtkSmartPointer<vtkLineSource>::New();
    line->SetPoint1(a.x(), a.y(), a.z());
    line->SetPoint2(b.x(), b.y(), b.z());
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(line->GetOutputPort());

    slot = vtkSmartPointer<vtkActor>::New();
    slot->SetMapper(mapper);
    const double* rgb = isSelected ? kSwSelectedRgb : kSwHoverRgb;
    slot->GetProperty()->SetColor(rgb[0], rgb[1], rgb[2]);
    slot->GetProperty()->SetLineWidth(isSelected ? 5.5f : 4.2f);
    slot->GetProperty()->LightingOff();
    slot->SetPickable(0);
    m_renderer->AddActor(slot);

    if (isSelected) {
        m_axisLabelActor = vtkSmartPointer<vtkBillboardTextActor3D>::New();
        m_axisLabelActor->SetInput(ax->name.toUtf8().constData());
        const Eigen::Vector3d mid = 0.5 * (a + b);
        m_axisLabelActor->SetPosition(mid.x(), mid.y(), mid.z());
        m_axisLabelActor->SetDisplayOffset(8, 8);
        m_axisLabelActor->SetPickable(0);
        if (auto* tp = m_axisLabelActor->GetTextProperty()) {
            tp->SetColor(kSwSelectedRgb[0], kSwSelectedRgb[1], kSwSelectedRgb[2]);
            tp->SetFontSize(13);
            tp->SetBold(1);
            tp->ShadowOn();
        }
        m_renderer->AddActor(m_axisLabelActor);
    }
}

int DatumPointOverlay::findPointNearWorldRay(
    const Eigen::Vector3d& rayOrigin, const Eigen::Vector3d& rayDir, double tolerancePx) const
{
    if (!m_renderer || m_points.isEmpty() || !rayOrigin.allFinite() || !rayDir.allFinite()) return -1;
    const double dirLen = rayDir.norm();
    if (dirLen < 1e-12) return -1;
    const Eigen::Vector3d u = rayDir / dirLen;

    double bestDist = tolerancePx;
    int bestId = -1;
    for (auto it = m_points.cbegin(); it != m_points.cend(); ++it) {
        if (!it->data.isVisible && it.key() != m_selectedPointId && it.key() != m_hoveredPointId) continue;
        const Eigen::Vector3d& p = it->data.position;
        const double t = (p - rayOrigin).dot(u);
        if (t <= 0.0) continue;
        const Eigen::Vector3d q = rayOrigin + u * t;
        double dpP[3], dpQ[3];
        if (!projectWorldToDisplay(m_renderer, p, dpP) || !projectWorldToDisplay(m_renderer, q, dpQ)) continue;
        const double distPx = std::hypot(dpP[0] - dpQ[0], dpP[1] - dpQ[1]);
        if (distPx < bestDist) {
            bestDist = distPx;
            bestId = it.key();
        }
    }
    return bestId;
}

int DatumPointOverlay::findAxisNearWorldRay(
    const Eigen::Vector3d& rayOrigin, const Eigen::Vector3d& rayDir, double tolerancePx) const
{
    if (!m_renderer || !m_datumManager || !rayOrigin.allFinite() || !rayDir.allFinite()) return -1;
    const double dirLen = rayDir.norm();
    if (dirLen < 1e-12) return -1;
    double dpRay[3];
    if (!projectWorldToDisplay(m_renderer, rayOrigin + (rayDir / dirLen) * 200.0, dpRay)) return -1;
    return findAxisAtScreenPos(static_cast<int>(std::lround(dpRay[0])),
                               static_cast<int>(std::lround(dpRay[1])), tolerancePx);
}

void DatumPointOverlay::clearDraftPreview()
{
    if (m_draftActors.empty()) return;
    removeDraftActors();
    render();
}

void DatumPointOverlay::setDraftPreview(
    const std::vector<DatumDraftPreviewPoint>& pts,
    const std::vector<DatumDraftPreviewSegment>& segs)
{
    if (!m_renderer) return;
    removeDraftActors();

    for (const auto& s : segs) {
        if (!s.start.allFinite() || !s.end.allFinite() || (s.end - s.start).norm() < 1e-6) continue;
        auto line = vtkSmartPointer<vtkLineSource>::New();
        line->SetPoint1(s.start.x(), s.start.y(), s.start.z());
        line->SetPoint2(s.end.x(), s.end.y(), s.end.z());
        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputConnection(line->GetOutputPort());
        mapper->SetResolveCoincidentTopologyToPolygonOffset();
        mapper->SetRelativeCoincidentTopologyLineOffsetParameters(-2.0, -2.0);

        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper);
        const double* rgb = s.isConstruction ? kSwHoverRgb : kSwSelectedRgb;
        actor->GetProperty()->SetColor(rgb[0], rgb[1], rgb[2]);
        actor->GetProperty()->SetLineWidth(s.isConstruction ? 2.5f : 5.0f);
        actor->GetProperty()->LightingOff();
        actor->SetPickable(0);
        m_renderer->AddViewProp(actor);
        m_draftActors.push_back(actor);

        if (!s.label.isEmpty()) {
            auto lbl = vtkSmartPointer<vtkBillboardTextActor3D>::New();
            lbl->SetInput(s.label.toUtf8().constData());
            const Eigen::Vector3d mid = 0.5 * (s.start + s.end);
            lbl->SetPosition(mid.x(), mid.y(), mid.z());
            lbl->SetDisplayOffset(10, 10);
            lbl->SetPickable(0);
            if (auto* tp = lbl->GetTextProperty()) {
                tp->SetColor(rgb[0], rgb[1], rgb[2]);
                tp->SetFontSize(13);
                tp->SetBold(1);
                tp->ShadowOn();
            }
            m_renderer->AddViewProp(lbl);
            m_draftActors.push_back(lbl);
        }
    }

    for (const auto& pt : pts) {
        if (!pt.position.allFinite()) continue;
        const double* rgb = pt.isResult ? kSwSelectedRgb : kSwHoverRgb;

        auto sphere = vtkSmartPointer<vtkSphereSource>::New();
        sphere->SetCenter(0.0, 0.0, 0.0);
        sphere->SetRadius(pt.isResult ? 6.0 : 5.2);
        sphere->SetThetaResolution(18);
        sphere->SetPhiResolution(18);
        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputConnection(sphere->GetOutputPort());
        mapper->SetResolveCoincidentTopologyToPolygonOffset();
        mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-2.0, -2.0);

        auto sphereActor = vtkSmartPointer<vtkActor>::New();
        sphereActor->SetMapper(mapper);
        sphereActor->SetPosition(pt.position.x(), pt.position.y(), pt.position.z());
        sphereActor->GetProperty()->SetColor(rgb[0], rgb[1], rgb[2]);
        sphereActor->GetProperty()->LightingOff();
        sphereActor->SetPickable(0);
        m_renderer->AddViewProp(sphereActor);
        m_draftActors.push_back(sphereActor);

        auto crossActor = makeCrossActor(pt.position, pt.isResult ? 15.0 : 12.0);
        crossActor->GetProperty()->SetColor(rgb[0], rgb[1], rgb[2]);
        crossActor->GetProperty()->SetLineWidth(pt.isResult ? 3.5f : 3.0f);
        m_renderer->AddViewProp(crossActor);
        m_draftActors.push_back(crossActor);

        if (!pt.label.isEmpty()) {
            auto lbl = vtkSmartPointer<vtkBillboardTextActor3D>::New();
            lbl->SetInput(pt.label.toUtf8().constData());
            lbl->SetPosition(pt.position.x(), pt.position.y(), pt.position.z());
            lbl->SetDisplayOffset(10, 10);
            lbl->SetPickable(0);
            if (auto* tp = lbl->GetTextProperty()) {
                tp->SetColor(rgb[0], rgb[1], rgb[2]);
                tp->SetFontSize(pt.isResult ? 14 : 13);
                tp->SetBold(1);
                tp->ShadowOn();
            }
            m_renderer->AddViewProp(lbl);
            m_draftActors.push_back(lbl);
        }
    }

    render();
}

void DatumPointOverlay::render()
{
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->Render();
    }
}
