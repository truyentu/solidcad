// src/viewer/SubDTriadGizmo.cpp
#include "viewer/SubDTriadGizmo.h"
#include "viewer/VTKViewerWidget.h"

#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>

#include <vtkActor.h>
#include <vtkArrowSource.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkCoordinate.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkSphereSource.h>
#include <vtkTransform.h>
#include <vtkTransformPolyDataFilter.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>

namespace TubeCAD::AppShell {

namespace {

constexpr double kRadToDeg = 57.295779513082320876;

vtkSmartPointer<vtkActor> makeArrowActor(const Eigen::Vector3d& origin,
                                         const Eigen::Vector3d& dirUnit,
                                         double lengthMm)
{
    auto src = vtkSmartPointer<vtkArrowSource>::New();
    src->SetTipLength(0.28);
    src->SetTipRadius(0.11);
    src->SetShaftRadius(0.038);
    src->SetTipResolution(18);
    src->SetShaftResolution(16);

    auto trsf = vtkSmartPointer<vtkTransform>::New();
    trsf->Translate(origin.x(), origin.y(), origin.z());
    const Eigen::Vector3d xAxis(1.0, 0.0, 0.0);
    const Eigen::Vector3d d = (dirUnit.norm() > 1e-12) ? dirUnit.normalized() : xAxis;
    const double dot = std::clamp(xAxis.dot(d), -1.0, 1.0);
    if (dot < -0.9999) {
        trsf->RotateWXYZ(180.0, 0.0, 0.0, 1.0);
    } else if (dot < 0.9999) {
        const Eigen::Vector3d rotAxis = xAxis.cross(d).normalized();
        trsf->RotateWXYZ(std::acos(dot) * kRadToDeg, rotAxis.x(), rotAxis.y(), rotAxis.z());
    }
    trsf->Scale(lengthMm, lengthMm, lengthMm);

    auto tf = vtkSmartPointer<vtkTransformPolyDataFilter>::New();
    tf->SetInputConnection(src->GetOutputPort());
    tf->SetTransform(trsf);
    tf->Update();

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(tf->GetOutputPort());
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->PickableOff();
    actor->GetProperty()->LightingOn();
    return actor;
}

double pointToSegDist2D(const Eigen::Vector2d& p, const Eigen::Vector2d& a, const Eigen::Vector2d& b)
{
    const Eigen::Vector2d ab = b - a;
    const double l2 = ab.squaredNorm();
    if (l2 < 1e-9) return (p - a).norm();
    const double t = std::clamp((p - a).dot(ab) / l2, 0.0, 1.0);
    return (p - (a + t * ab)).norm();
}

} // namespace

SubDTriadGizmo::SubDTriadGizmo(VTKViewerWidget* vtkWidget, QObject* parent)
    : QObject(parent)
    , m_vtkWidget(vtkWidget)
{
    if (m_vtkWidget) {
        m_vtkWidget->installEventFilter(this);
        m_numericEdit = new QLineEdit(m_vtkWidget);
        m_numericEdit->setObjectName(QStringLiteral("SubDTriadNumericInput"));
        m_numericEdit->setPlaceholderText(QStringLiteral("mm [Enter]"));
        m_numericEdit->setFixedSize(112, 26);
        m_numericEdit->setStyleSheet(QStringLiteral(
            "QLineEdit { background:#0F172A; color:#F8FAFC; border:1.5px solid #38BDF8; "
            "border-radius:5px; padding:2px 6px; font-weight:700; font-size:9pt; }"));
        m_numericEdit->hide();
        connect(m_numericEdit, &QLineEdit::returnPressed, this, [this]() {
            bool ok = false;
            const double val = m_numericEdit->text().trimmed().toDouble(&ok);
            closeNumericPopup();
            if (ok && std::isfinite(val)) {
                applyProgrammaticDragMm(m_lastActiveAxis, val, m_additiveMode, true);
            }
        });
        m_numericEdit->installEventFilter(this);
    }
}

SubDTriadGizmo::~SubDTriadGizmo()
{
    removeActors();
}

QString SubDTriadGizmo::frameName(SubDTriadFrame frame)
{
    switch (frame) {
    case SubDTriadFrame::Normal: return QStringLiteral("Normal");
    case SubDTriadFrame::World:  return QStringLiteral("World");
    case SubDTriadFrame::Slide:  return QStringLiteral("Slide");
    }
    return QStringLiteral("Normal");
}

void SubDTriadGizmo::showAt(const Eigen::Vector3d& originWorld,
                            const Eigen::Vector3d& axisX,
                            const Eigen::Vector3d& axisY,
                            const Eigen::Vector3d& axisZ)
{
    m_originWorld = originWorld;
    if (m_frame == SubDTriadFrame::World) {
        m_axes = {Eigen::Vector3d::UnitX(), Eigen::Vector3d::UnitY(), Eigen::Vector3d::UnitZ()};
    } else {
        const Eigen::Vector3d z = (axisZ.norm() > 1e-12) ? axisZ.normalized() : Eigen::Vector3d::UnitZ();
        Eigen::Vector3d x = (axisX.norm() > 1e-12) ? Eigen::Vector3d(axisX - axisX.dot(z) * z) : Eigen::Vector3d::Zero();
        if (x.norm() < 1e-9) {
            const Eigen::Vector3d up = (std::abs(z.z()) < 0.9) ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitX();
            x = up.cross(z);
        }
        x.normalize();
        const Eigen::Vector3d y = z.cross(x).normalized();
        m_axes = {x, y, z};
    }

    if (m_vtkWidget && m_vtkWidget->getRenderer() && m_vtkWidget->getRenderer()->GetActiveCamera()) {
        double camPos[3] = {0, 0, 0};
        m_vtkWidget->getRenderer()->GetActiveCamera()->GetPosition(camPos);
        const double dist = (Eigen::Vector3d(camPos[0], camPos[1], camPos[2]) - m_originWorld).norm();
        m_axisLenMm = std::clamp(dist * 0.14, 14.0, 90.0);
    }
    m_visible = true;
    rebuildActors();
}

void SubDTriadGizmo::hide()
{
    m_visible = false;
    m_dragHandle = AxisHandle::None;
    m_hoveredHandle = AxisHandle::None;
    closeNumericPopup();
    removeActors();
}

void SubDTriadGizmo::setFrame(SubDTriadFrame frame)
{
    if (m_frame == frame) return;
    m_frame = frame;
    if (m_visible) {
        if (m_frame == SubDTriadFrame::World) {
            m_axes = {Eigen::Vector3d::UnitX(), Eigen::Vector3d::UnitY(), Eigen::Vector3d::UnitZ()};
        }
        rebuildActors();
    }
    emit frameChanged(m_frame);
}

SubDTriadFrame SubDTriadGizmo::cycleFrame()
{
    const auto next = static_cast<SubDTriadFrame>((static_cast<int>(m_frame) + 1) % 3);
    setFrame(next);
    return m_frame;
}

void SubDTriadGizmo::setAdditiveMode(bool additive)
{
    if (m_additiveMode == additive) return;
    m_additiveMode = additive;
    updateHandleColors();
    if (!m_additiveMode && m_additiveGhostActor && m_vtkWidget && m_vtkWidget->getRenderer()) {
        m_vtkWidget->getRenderer()->RemoveActor(m_additiveGhostActor);
        m_additiveGhostActor = nullptr;
        if (m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
    }
}

void SubDTriadGizmo::setAdditiveGhostPoints(const std::vector<Eigen::Vector3d>& quadLoopPts)
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    if (m_additiveGhostActor) {
        m_vtkWidget->getRenderer()->RemoveActor(m_additiveGhostActor);
        m_additiveGhostActor = nullptr;
    }
    if (!m_additiveMode || quadLoopPts.size() < 3ULL) {
        if (m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
        return;
    }
    auto pts = vtkSmartPointer<vtkPoints>::New();
    auto cells = vtkSmartPointer<vtkCellArray>::New();
    for (const auto& p : quadLoopPts) pts->InsertNextPoint(p.x(), p.y(), p.z());
    cells->InsertNextCell(static_cast<vtkIdType>(quadLoopPts.size()));
    for (size_t i = 0; i < quadLoopPts.size(); ++i) cells->InsertCellPoint(static_cast<vtkIdType>(i));

    auto pd = vtkSmartPointer<vtkPolyData>::New();
    pd->SetPoints(pts);
    pd->SetPolys(cells);
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(pd);
    m_additiveGhostActor = vtkSmartPointer<vtkActor>::New();
    m_additiveGhostActor->SetMapper(mapper);
    m_additiveGhostActor->PickableOff();
    m_additiveGhostActor->GetProperty()->SetColor(0.96, 0.62, 0.04); // Amber ghost
    m_additiveGhostActor->GetProperty()->SetOpacity(0.42);
    m_additiveGhostActor->GetProperty()->EdgeVisibilityOn();
    m_additiveGhostActor->GetProperty()->SetEdgeColor(0.92, 0.35, 0.05);
    m_vtkWidget->getRenderer()->AddActor(m_additiveGhostActor);
    if (m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
}

void SubDTriadGizmo::openNumericPopupAt(const QPoint& localPos, const QString& initialText)
{
    if (!m_numericEdit || !m_vtkWidget) return;
    const int x = std::clamp(localPos.x() + 14, 8, std::max(8, m_vtkWidget->width() - m_numericEdit->width() - 8));
    const int y = std::clamp(localPos.y() - 32, 8, std::max(8, m_vtkWidget->height() - m_numericEdit->height() - 8));
    m_numericEdit->move(x, y);
    m_numericEdit->setText(initialText);
    m_numericEdit->show();
    m_numericEdit->raise();
    m_numericEdit->setFocus(Qt::PopupFocusReason);
    m_numericEdit->setCursorPosition(m_numericEdit->text().size());
}

void SubDTriadGizmo::closeNumericPopup()
{
    if (m_numericEdit && m_numericEdit->isVisible()) {
        m_numericEdit->hide();
        m_numericEdit->clear();
    }
}

bool SubDTriadGizmo::isNumericPopupVisible() const noexcept
{
    return m_numericEdit != nullptr && m_numericEdit->isVisible();
}

Eigen::Vector3d SubDTriadGizmo::axisDirection(AxisHandle axis) const noexcept
{
    const int idx = static_cast<int>(axis);
    if (idx < 0 || idx > 2) return Eigen::Vector3d::UnitZ();
    return m_axes[static_cast<size_t>(idx)];
}

void SubDTriadGizmo::applyProgrammaticDragMm(AxisHandle axis, double deltaMm, bool additive, bool commit)
{
    if (axis == AxisHandle::None || !std::isfinite(deltaMm)) return;
    m_lastActiveAxis = axis;
    const Eigen::Vector3d deltaWorld = axisDirection(axis) * deltaMm;
    m_currentDeltaMm = deltaMm;
    emit dragStarted(axis, additive);
    emit dragDeltaChanged(deltaWorld, deltaMm, additive);
    if (commit) {
        m_originWorld += deltaWorld;
        if (m_visible) rebuildActors();
        emit dragCommitted(deltaWorld, deltaMm, additive);
    }
}

void SubDTriadGizmo::removeActors()
{
    if (m_vtkWidget && m_vtkWidget->getRenderer()) {
        vtkRenderer* ren = m_vtkWidget->getRenderer();
        if (m_pivotActor) ren->RemoveActor(m_pivotActor);
        for (auto& a : m_axisActors) {
            if (a) ren->RemoveActor(a);
        }
        if (m_additiveGhostActor) ren->RemoveActor(m_additiveGhostActor);
    }
    m_pivotActor = nullptr;
    for (auto& a : m_axisActors) a = nullptr;
    m_additiveGhostActor = nullptr;
    if (m_vtkWidget && m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
}

void SubDTriadGizmo::rebuildActors()
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return;
    vtkRenderer* ren = m_vtkWidget->getRenderer();
    if (m_pivotActor) ren->RemoveActor(m_pivotActor);
    for (auto& a : m_axisActors) {
        if (a) ren->RemoveActor(a);
    }

    auto sph = vtkSmartPointer<vtkSphereSource>::New();
    sph->SetCenter(m_originWorld.x(), m_originWorld.y(), m_originWorld.z());
    sph->SetRadius(std::max(1.2, m_axisLenMm * 0.085));
    sph->SetThetaResolution(16);
    sph->SetPhiResolution(16);
    auto pMap = vtkSmartPointer<vtkPolyDataMapper>::New();
    pMap->SetInputConnection(sph->GetOutputPort());
    m_pivotActor = vtkSmartPointer<vtkActor>::New();
    m_pivotActor->SetMapper(pMap);
    m_pivotActor->PickableOff();
    ren->AddActor(m_pivotActor);

    for (int i = 0; i < 3; ++i) {
        m_axisActors[static_cast<size_t>(i)] = makeArrowActor(m_originWorld, m_axes[static_cast<size_t>(i)], m_axisLenMm);
        ren->AddActor(m_axisActors[static_cast<size_t>(i)]);
    }
    updateHandleColors();
    if (m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
}

void SubDTriadGizmo::updateHandleColors()
{
    static constexpr double kRgb[3][3] = {
        {0.93, 0.26, 0.26}, // X Red
        {0.06, 0.72, 0.51}, // Y Green
        {0.02, 0.59, 0.84}  // Z / Normal Cyan-Blue
    };
    if (m_pivotActor) {
        if (m_additiveMode) m_pivotActor->GetProperty()->SetColor(0.96, 0.62, 0.04);
        else m_pivotActor->GetProperty()->SetColor(0.05, 0.58, 0.53);
    }
    for (int i = 0; i < 3; ++i) {
        auto& a = m_axisActors[static_cast<size_t>(i)];
        if (!a) continue;
        const auto h = static_cast<AxisHandle>(i);
        if (h == m_dragHandle || h == m_hoveredHandle) {
            a->GetProperty()->SetColor(0.98, 0.75, 0.14); // Highlight amber
        } else {
            a->GetProperty()->SetColor(kRgb[i][0], kRgb[i][1], kRgb[i][2]);
        }
    }
    if (m_vtkWidget && m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();
}

bool SubDTriadGizmo::projectWorldToQt(const Eigen::Vector3d& worldPt, Eigen::Vector2d& outQt) const
{
    if (!m_vtkWidget || !m_vtkWidget->getRenderer()) return false;
    auto coord = vtkSmartPointer<vtkCoordinate>::New();
    coord->SetCoordinateSystemToWorld();
    coord->SetValue(worldPt.x(), worldPt.y(), worldPt.z());
    double* disp = coord->GetComputedDoubleDisplayValue(m_vtkWidget->getRenderer());
    if (!disp) return false;
    const double dpr = std::max(1.0, m_vtkWidget->devicePixelRatioF());
    const double qx = disp[0] / dpr;
    const double qy = static_cast<double>(m_vtkWidget->height()) - (disp[1] / dpr);
    outQt = Eigen::Vector2d(qx, qy);
    return std::isfinite(qx) && std::isfinite(qy);
}

SubDTriadGizmo::AxisHandle SubDTriadGizmo::hitTestScreen(const QPoint& qtPos) const
{
    if (!m_visible) return AxisHandle::None;
    Eigen::Vector2d o2;
    if (!projectWorldToQt(m_originWorld, o2)) return AxisHandle::None;
    const Eigen::Vector2d p(static_cast<double>(qtPos.x()), static_cast<double>(qtPos.y()));
    AxisHandle best = AxisHandle::None;
    double bestDist = 14.0;
    for (int i = 0; i < 3; ++i) {
        Eigen::Vector2d tip2;
        if (!projectWorldToQt(m_originWorld + m_axes[static_cast<size_t>(i)] * m_axisLenMm, tip2)) continue;
        const double d = pointToSegDist2D(p, o2, tip2);
        if (d < bestDist) {
            bestDist = d;
            best = static_cast<AxisHandle>(i);
        }
    }
    return best;
}

bool SubDTriadGizmo::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_numericEdit && event && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            closeNumericPopup();
            return true;
        }
        return false;
    }
    if (!m_visible || watched != m_vtkWidget || !event) return false;

    if (event->type() == QEvent::MouseMove) {
        auto* me = static_cast<QMouseEvent*>(event);
        const QPoint pos = me->position().toPoint();
        if (m_dragHandle != AxisHandle::None) {
            const Eigen::Vector2d dPx(static_cast<double>(pos.x() - m_dragStartQt.x()),
                                      static_cast<double>(pos.y() - m_dragStartQt.y()));
            m_currentDeltaMm = dPx.dot(m_dragAxisDirQt) * m_dragMmPerPx;
            emit dragDeltaChanged(axisDirection(m_dragHandle) * m_currentDeltaMm, m_currentDeltaMm, m_additiveMode);
            return true;
        }
        const AxisHandle hit = hitTestScreen(pos);
        if (hit != m_hoveredHandle) {
            m_hoveredHandle = hit;
            updateHandleColors();
        }
        return false;
    }

    if (event->type() == QEvent::MouseButtonPress) {
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() != Qt::LeftButton) return false;
        const QPoint pos = me->position().toPoint();
        const AxisHandle hit = hitTestScreen(pos);
        if (hit == AxisHandle::None) return false;
        m_dragHandle = hit;
        m_lastActiveAxis = hit;
        m_dragStartQt = pos;
        m_currentDeltaMm = 0.0;

        Eigen::Vector2d o2, tip2;
        if (projectWorldToQt(m_originWorld, o2) &&
            projectWorldToQt(m_originWorld + axisDirection(hit) * m_axisLenMm, tip2)) {
            const Eigen::Vector2d span = tip2 - o2;
            const double pxLen = std::max(8.0, span.norm());
            m_dragAxisDirQt = span / pxLen;
            m_dragMmPerPx = m_axisLenMm / pxLen;
        }
        updateHandleColors();
        emit dragStarted(m_dragHandle, m_additiveMode);
        return true;
    }

    if (event->type() == QEvent::MouseButtonRelease && m_dragHandle != AxisHandle::None) {
        const AxisHandle h = m_dragHandle;
        m_dragHandle = AxisHandle::None;
        const Eigen::Vector3d deltaWorld = axisDirection(h) * m_currentDeltaMm;
        m_originWorld += deltaWorld;
        rebuildActors();
        emit dragCommitted(deltaWorld, m_currentDeltaMm, m_additiveMode);
        return true;
    }

    return false;
}

} // namespace TubeCAD::AppShell
