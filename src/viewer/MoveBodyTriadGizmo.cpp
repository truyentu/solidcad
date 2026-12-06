// src/viewer/MoveBodyTriadGizmo.cpp
#include "viewer/MoveBodyTriadGizmo.h"
#include "viewer/VTKViewerWidget.h"

#include <QEvent>
#include <QMouseEvent>

#include <vtkActor.h>
#include <vtkAppendPolyData.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkConeSource.h>
#include <vtkCylinderSource.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkSphereSource.h>
#include <vtkTransform.h>
#include <vtkTransformPolyDataFilter.h>
#include <vtkTubeFilter.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::AppShell {

namespace {

constexpr double kPi = 3.14159265358979323846;

double distPointToSegment2D(const Eigen::Vector2d& p, const Eigen::Vector2d& a, const Eigen::Vector2d& b)
{
    const Eigen::Vector2d ab = b - a;
    const double len2 = ab.squaredNorm();
    if (len2 <= 1e-9) return (p - a).norm();
    const double t = std::clamp((p - a).dot(ab) / len2, 0.0, 1.0);
    return (p - (a + t * ab)).norm();
}

vtkSmartPointer<vtkPolyData> buildAxisArrowPoly(const Eigen::Vector3d& origin, int axisIdx, double lenMm)
{
    const double shaftLen = lenMm * 0.78;
    const double coneLen = lenMm * 0.24;
    const double shaftR = std::max(0.45, lenMm * 0.022);
    const double coneR = std::max(1.3, lenMm * 0.068);

    // Cylinder & Cone default along +Y / +X respectively; orient both cleanly along +X first then rotate
    vtkNew<vtkCylinderSource> cyl;
    cyl->SetResolution(14);
    cyl->SetRadius(shaftR);
    cyl->SetHeight(shaftLen);
    vtkNew<vtkTransform> cylTr;
    cylTr->Translate(0.5 * shaftLen, 0.0, 0.0);
    cylTr->RotateZ(-90.0);
    vtkNew<vtkTransformPolyDataFilter> cylXf;
    cylXf->SetInputConnection(cyl->GetOutputPort());
    cylXf->SetTransform(cylTr);

    vtkNew<vtkConeSource> cone;
    cone->SetResolution(16);
    cone->SetRadius(coneR);
    cone->SetHeight(coneLen);
    cone->SetDirection(1.0, 0.0, 0.0);
    cone->SetCenter(shaftLen + 0.5 * coneLen, 0.0, 0.0);

    vtkNew<vtkAppendPolyData> app;
    app->AddInputConnection(cylXf->GetOutputPort());
    app->AddInputConnection(cone->GetOutputPort());

    vtkNew<vtkTransform> orient;
    orient->Translate(origin.x(), origin.y(), origin.z());
    if (axisIdx == 1) orient->RotateZ(90.0);
    else if (axisIdx == 2) orient->RotateY(-90.0);

    vtkNew<vtkTransformPolyDataFilter> outXf;
    outXf->SetInputConnection(app->GetOutputPort());
    outXf->SetTransform(orient);
    outXf->Update();
    vtkSmartPointer<vtkPolyData> pd = vtkSmartPointer<vtkPolyData>::New();
    pd->DeepCopy(outXf->GetOutput());
    return pd;
}

vtkSmartPointer<vtkPolyData> buildRotationArcPoly(const Eigen::Vector3d& origin, int axisIdx, double radiusMm)
{
    vtkNew<vtkPoints> pts;
    vtkNew<vtkCellArray> lines;
    constexpr int kSegs = 40;
    // Draw clean 90-deg quadrant arc per axis so X/Y/Z rings stay uncluttered & easy to grab
    for (int i = 0; i <= kSegs; ++i) {
        const double ang = (0.12 + 0.76 * (static_cast<double>(i) / kSegs)) * (0.5 * kPi);
        const double c = radiusMm * std::cos(ang);
        const double s = radiusMm * std::sin(ang);
        Eigen::Vector3d p = origin;
        if (axisIdx == 0) p += Eigen::Vector3d(0.0, c, s);      // Rx in YZ
        else if (axisIdx == 1) p += Eigen::Vector3d(s, 0.0, c); // Ry in XZ
        else p += Eigen::Vector3d(c, s, 0.0);                   // Rz in XY
        pts->InsertNextPoint(p.x(), p.y(), p.z());
    }
    for (int i = 0; i < kSegs; ++i) {
        vtkIdType seg[2] = {i, i + 1};
        lines->InsertNextCell(2, seg);
    }
    vtkNew<vtkPolyData> poly;
    poly->SetPoints(pts);
    poly->SetLines(lines);

    vtkNew<vtkTubeFilter> tube;
    tube->SetInputData(poly);
    tube->SetRadius(std::max(0.45, radiusMm * 0.025));
    tube->SetNumberOfSides(10);
    tube->CappingOn();
    tube->Update();
    vtkSmartPointer<vtkPolyData> out = vtkSmartPointer<vtkPolyData>::New();
    out->DeepCopy(tube->GetOutput());
    return out;
}

void baseColorForHandle(int idx, double rgb[3])
{
    const int axis = idx % 3;
    if (axis == 0) { rgb[0] = 0.94; rgb[1] = 0.27; rgb[2] = 0.27; }      // Red X (#EF4444)
    else if (axis == 1) { rgb[0] = 0.13; rgb[1] = 0.77; rgb[2] = 0.37; } // Green Y (#22C55E)
    else { rgb[0] = 0.23; rgb[1] = 0.51; rgb[2] = 0.96; }                // Blue Z (#3B82F6)
}

} // namespace

MoveBodyTriadGizmo::MoveBodyTriadGizmo(VTKViewerWidget* vtkWidget, QObject* parent)
    : QObject(parent)
    , m_vtkWidget(vtkWidget)
{
    if (m_vtkWidget) m_vtkWidget->installEventFilter(this);
}

MoveBodyTriadGizmo::~MoveBodyTriadGizmo()
{
    hide();
    if (m_vtkWidget) m_vtkWidget->removeEventFilter(this);
}

void MoveBodyTriadGizmo::showAt(const Eigen::Vector3d& originWorld,
                                double dxMm, double dyMm, double dzMm,
                                double rxDeg, double ryDeg, double rzDeg)
{
    m_originWorld = originWorld;
    m_dxMm = dxMm; m_dyMm = dyMm; m_dzMm = dzMm;
    m_rxDeg = rxDeg; m_ryDeg = ryDeg; m_rzDeg = rzDeg;
    m_visible = true;

    if (m_vtkWidget && m_vtkWidget->getRenderer() && m_vtkWidget->getRenderer()->GetActiveCamera()) {
        double camPos[3] = {0, 0, 100};
        m_vtkWidget->getRenderer()->GetActiveCamera()->GetPosition(camPos);
        const double dist = (Eigen::Vector3d(camPos[0], camPos[1], camPos[2]) - originWorld).norm();
        m_axisLenMm = std::clamp(dist * 0.16, 18.0, 90.0);
    }
    rebuildActors();
}

void MoveBodyTriadGizmo::hide()
{
    m_visible = false;
    m_hoveredHandle = Handle::None;
    m_dragHandle = Handle::None;
    if (m_vtkWidget) m_vtkWidget->unsetCursor();
    removeActors();
}

void MoveBodyTriadGizmo::removeActors()
{
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (ren) {
        if (m_pivotActor) ren->RemoveActor(m_pivotActor);
        for (auto& act : m_handleActors) {
            if (act) ren->RemoveActor(act);
        }
        if (ren->GetRenderWindow()) ren->GetRenderWindow()->Render();
    }
    m_pivotActor = nullptr;
    for (auto& act : m_handleActors) act = nullptr;
}

void MoveBodyTriadGizmo::rebuildActors()
{
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!ren || !m_visible) return;

    auto ensureActor = [&](vtkSmartPointer<vtkActor>& slot, vtkPolyData* pd) {
        vtkNew<vtkPolyDataMapper> mapper;
        mapper->SetInputData(pd);
        if (!slot) {
            slot = vtkSmartPointer<vtkActor>::New();
            slot->PickableOff();
            slot->GetProperty()->SetAmbient(0.55);
            slot->GetProperty()->SetDiffuse(0.55);
            slot->GetProperty()->SetSpecular(0.15);
            ren->AddActor(slot);
        }
        slot->SetMapper(mapper);
    };

    vtkNew<vtkSphereSource> sph;
    sph->SetCenter(m_originWorld.x(), m_originWorld.y(), m_originWorld.z());
    sph->SetRadius(std::max(1.2, m_axisLenMm * 0.065));
    sph->SetThetaResolution(16);
    sph->SetPhiResolution(16);
    sph->Update();
    ensureActor(m_pivotActor, sph->GetOutput());
    m_pivotActor->GetProperty()->SetColor(0.95, 0.75, 0.15);

    const double ringR = m_axisLenMm * 0.72;
    for (int i = 0; i < 3; ++i) {
        auto arrowPd = buildAxisArrowPoly(m_originWorld, i, m_axisLenMm);
        ensureActor(m_handleActors[static_cast<size_t>(i)], arrowPd);
        auto arcPd = buildRotationArcPoly(m_originWorld, i, ringR);
        ensureActor(m_handleActors[static_cast<size_t>(i + 3)], arcPd);
    }
    updateHandleColors();
    if (ren->GetRenderWindow()) ren->GetRenderWindow()->Render();
}

void MoveBodyTriadGizmo::updateHandleColors()
{
    const Handle active = (m_dragHandle != Handle::None) ? m_dragHandle : m_hoveredHandle;
    for (int i = 0; i < 6; ++i) {
        auto& act = m_handleActors[static_cast<size_t>(i)];
        if (!act) continue;
        if (static_cast<int>(active) == i) {
            act->GetProperty()->SetColor(0.98, 0.84, 0.12); // Gold hover/drag highlight
        } else {
            double rgb[3];
            baseColorForHandle(i, rgb);
            act->GetProperty()->SetColor(rgb[0], rgb[1], rgb[2]);
        }
    }
}

bool MoveBodyTriadGizmo::projectWorldToQt(const Eigen::Vector3d& worldPt, Eigen::Vector2d& outQt) const
{
    vtkRenderer* ren = m_vtkWidget ? m_vtkWidget->getRenderer() : nullptr;
    if (!ren || !m_vtkWidget || m_vtkWidget->height() <= 0) return false;
    ren->SetWorldPoint(worldPt.x(), worldPt.y(), worldPt.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0, 0, 0};
    ren->GetDisplayPoint(dp);
    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    outQt = {dp[0] / dpr, static_cast<double>(m_vtkWidget->height()) - (dp[1] / dpr)};
    return outQt.allFinite();
}

MoveBodyTriadGizmo::Handle MoveBodyTriadGizmo::hitTestScreen(const QPoint& qtPos) const
{
    if (!m_visible) return Handle::None;
    const Eigen::Vector2d mp(qtPos.x(), qtPos.y());
    Eigen::Vector2d origQt;
    if (!projectWorldToQt(m_originWorld, origQt)) return Handle::None;

    Handle best = Handle::None;
    double bestDist = 14.0;

    // Test 3 translation arrows first
    const Eigen::Vector3d axes[3] = {Eigen::Vector3d::UnitX(), Eigen::Vector3d::UnitY(), Eigen::Vector3d::UnitZ()};
    for (int i = 0; i < 3; ++i) {
        Eigen::Vector2d tipQt;
        if (!projectWorldToQt(m_originWorld + axes[i] * m_axisLenMm, tipQt)) continue;
        const double d = distPointToSegment2D(mp, origQt, tipQt);
        if (d < bestDist) { bestDist = d; best = static_cast<Handle>(i); }
    }
    if (best != Handle::None) return best;

    // Test 3 rotation quadrant arcs
    const double ringR = m_axisLenMm * 0.72;
    for (int i = 0; i < 3; ++i) {
        Eigen::Vector2d prevQt;
        bool hasPrev = false;
        for (int s = 0; s <= 12; ++s) {
            const double ang = (0.12 + 0.76 * (static_cast<double>(s) / 12.0)) * (0.5 * kPi);
            const double c = ringR * std::cos(ang), sn = ringR * std::sin(ang);
            Eigen::Vector3d wp = m_originWorld;
            if (i == 0) wp += Eigen::Vector3d(0.0, c, sn);
            else if (i == 1) wp += Eigen::Vector3d(sn, 0.0, c);
            else wp += Eigen::Vector3d(c, sn, 0.0);
            Eigen::Vector2d curQt;
            if (!projectWorldToQt(wp, curQt)) continue;
            if (hasPrev) {
                const double d = distPointToSegment2D(mp, prevQt, curQt);
                if (d < bestDist) { bestDist = d; best = static_cast<Handle>(i + 3); }
            }
            prevQt = curQt;
            hasPrev = true;
        }
    }
    return best;
}

bool MoveBodyTriadGizmo::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_vtkWidget || !m_visible || !event) return QObject::eventFilter(watched, event);

    if (event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        const QPoint pos = me->position().toPoint();
        if (m_dragHandle != Handle::None) {
            const bool fine = (me->modifiers() & Qt::ShiftModifier) != 0;
            const Eigen::Vector2d deltaPx(pos.x() - m_dragStartQt.x(), pos.y() - m_dragStartQt.y());
            auto vals = m_dragStartVals;
            const int h = static_cast<int>(m_dragHandle);
            if (h < 3) {
                const double rawMm = deltaPx.dot(m_dragAxisDirQt) * m_dragMmPerPx;
                const double step = fine ? 0.1 : 1.0;
                vals[static_cast<size_t>(h)] = m_dragStartVals[static_cast<size_t>(h)] + std::round(rawMm / step) * step;
            } else {
                const double rawDeg = (deltaPx.x() - deltaPx.y()) * 0.45;
                const double step = fine ? 1.0 : 5.0;
                vals[static_cast<size_t>(h)] = std::clamp(
                    m_dragStartVals[static_cast<size_t>(h)] + std::round(rawDeg / step) * step, -360.0, 360.0);
            }
            m_dxMm = vals[0]; m_dyMm = vals[1]; m_dzMm = vals[2];
            m_rxDeg = vals[3]; m_ryDeg = vals[4]; m_rzDeg = vals[5];
            emit transformDragged(m_dxMm, m_dyMm, m_dzMm, m_rxDeg, m_ryDeg, m_rzDeg);
            return true;
        }
        if (me->buttons() == Qt::NoButton) {
            const Handle hit = hitTestScreen(pos);
            if (hit != m_hoveredHandle) {
                m_hoveredHandle = hit;
                updateHandleColors();
                if (m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
                if (hit != Handle::None) m_vtkWidget->setCursor(Qt::OpenHandCursor);
                else m_vtkWidget->unsetCursor();
            }
        }
    } else if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
            const QPoint pos = me->position().toPoint();
            const Handle hit = hitTestScreen(pos);
            if (hit != Handle::None) {
                m_dragHandle = hit;
                m_dragStartQt = pos;
                m_dragStartVals = {m_dxMm, m_dyMm, m_dzMm, m_rxDeg, m_ryDeg, m_rzDeg};
                const int h = static_cast<int>(hit);
                if (h < 3) {
                    const Eigen::Vector3d ax = (h == 0) ? Eigen::Vector3d::UnitX()
                        : ((h == 1) ? Eigen::Vector3d::UnitY() : Eigen::Vector3d::UnitZ());
                    Eigen::Vector2d oQt, tipQt;
                    if (projectWorldToQt(m_originWorld, oQt) && projectWorldToQt(m_originWorld + ax * m_axisLenMm, tipQt)) {
                        const Eigen::Vector2d diff = tipQt - oQt;
                        const double pxLen = std::max(8.0, diff.norm());
                        m_dragAxisDirQt = diff / pxLen;
                        m_dragMmPerPx = m_axisLenMm / pxLen;
                    }
                }
                m_vtkWidget->setCursor(Qt::ClosedHandCursor);
                updateHandleColors();
                if (m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
                return true;
            }
        }
    } else if (event->type() == QEvent::MouseButtonRelease && m_dragHandle != Handle::None) {
        m_dragHandle = Handle::None;
        m_vtkWidget->unsetCursor();
        updateHandleColors();
        if (m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
        emit dragFinished();
        return true;
    }

    return QObject::eventFilter(watched, event);
}

} // namespace TubeCAD::AppShell
