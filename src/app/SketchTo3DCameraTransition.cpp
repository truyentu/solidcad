// src/app/SketchTo3DCameraTransition.cpp
#include "SketchTo3DCameraTransition.h"
#include "viewer/VTKViewerWidget.h"

#include <QEvent>

#include <Eigen/Geometry>
#include <vtkCamera.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::AppShell {

namespace {

Eigen::Vector3d slerpUnit(const Eigen::Vector3d& a, const Eigen::Vector3d& b, double t)
{
    const Eigen::Vector3d ua = a.normalized();
    const Eigen::Vector3d ub = b.normalized();
    const double dot = std::clamp(ua.dot(ub), -1.0, 1.0);
    if (dot > 0.9999) return ub;
    const double theta = std::acos(dot);
    const double sinT = std::sin(theta);
    if (std::abs(sinT) < 1e-6) return ub;
    const double w0 = std::sin((1.0 - t) * theta) / sinT;
    const double w1 = std::sin(t * theta) / sinT;
    return (w0 * ua + w1 * ub).normalized();
}

} // namespace

SketchTo3DCameraTransition::SketchTo3DCameraTransition(VTKViewerWidget* vtkWidget, QObject* parent)
    : QObject(parent), m_vtkWidget(vtkWidget)
{
    m_timer.setInterval(16);
    connect(&m_timer, &QTimer::timeout, this, &SketchTo3DCameraTransition::onAnimationTick);
    if (m_vtkWidget) m_vtkWidget->installEventFilter(this);
}

SketchTo3DCameraTransition::~SketchTo3DCameraTransition()
{
    cancelAnimation();
    if (m_vtkWidget) m_vtkWidget->removeEventFilter(this);
}

bool SketchTo3DCameraTransition::shouldTriggerNormalToTrimetric(
    const Eigen::Vector3d& camPosition,
    const Eigen::Vector3d& focalPoint,
    const TubeCAD::Geometry::Plane& sketchPlane)
{
    const Eigen::Vector3d viewVec = camPosition - focalPoint;
    if (viewVec.norm() <= 1e-4) return false;
    const Eigen::Vector3d viewDir = viewVec.normalized();
    const Eigen::Vector3d skN(sketchPlane.normal().x(), sketchPlane.normal().y(), sketchPlane.normal().z());
    if (skN.norm() <= 1e-6) return false;
    return std::abs(viewDir.dot(skN.normalized())) > 0.94;
}

TrimetricCameraPose SketchTo3DCameraTransition::computeTrimetricPose(
    const Eigen::Vector3d& currentPos,
    const Eigen::Vector3d& focalPoint,
    const TubeCAD::Geometry::Plane& sketchPlane)
{
    TrimetricCameraPose pose;
    pose.focalPoint = focalPoint;
    const Eigen::Vector3d viewVec = currentPos - focalPoint;
    const double dist = std::max(50.0, viewVec.norm());
    const Eigen::Vector3d n = Eigen::Vector3d(sketchPlane.normal().x(), sketchPlane.normal().y(), sketchPlane.normal().z()).normalized();
    const Eigen::Vector3d u = Eigen::Vector3d(sketchPlane.xAxis().x(), sketchPlane.xAxis().y(), sketchPlane.xAxis().z()).normalized();
    const Eigen::Vector3d v = n.cross(u).normalized();
    const double sideSign = (viewVec.dot(n) >= 0.0) ? 1.0 : -1.0;

    // Trimetric vector tilted cleanly off-normal (~47 deg elevation, ~41 deg azimuth)
    const Eigen::Vector3d targetDir = (0.55 * u - 0.48 * v + 0.68 * sideSign * n).normalized();
    pose.position = focalPoint + targetDir * dist;
    pose.viewUp = (std::abs(targetDir.dot(Eigen::Vector3d::UnitZ())) < 0.92)
        ? Eigen::Vector3d::UnitZ()
        : v;
    return pose;
}

void SketchTo3DCameraTransition::triggerIfOrthogonalToSketch(const TubeCAD::Geometry::Plane& sketchPlane)
{
    cancelAnimation();
    if (!m_vtkWidget || !m_vtkWidget->isVisible()) return;
    vtkRenderer* ren = m_vtkWidget->getRenderer();
    vtkCamera* cam = ren ? ren->GetActiveCamera() : nullptr;
    if (!cam) return;

    double pos[3], foc[3], up[3];
    cam->GetPosition(pos);
    cam->GetFocalPoint(foc);
    cam->GetViewUp(up);
    const Eigen::Vector3d curPos(pos[0], pos[1], pos[2]);
    const Eigen::Vector3d curFoc(foc[0], foc[1], foc[2]);
    const Eigen::Vector3d curUp(up[0], up[1], up[2]);

    if (!shouldTriggerNormalToTrimetric(curPos, curFoc, sketchPlane)) return;

    const TrimetricCameraPose target = computeTrimetricPose(curPos, curFoc, sketchPlane);
    m_focal = curFoc;
    m_distance = (curPos - curFoc).norm();
    m_startDir = (curPos - curFoc).normalized();
    m_endDir = (target.position - target.focalPoint).normalized();
    m_startUp = curUp.norm() > 1e-6 ? curUp.normalized() : Eigen::Vector3d::UnitZ();
    m_endUp = target.viewUp.normalized();
    m_step = 0;
    m_timer.start();
}

void SketchTo3DCameraTransition::cancelAnimation()
{
    if (m_timer.isActive()) m_timer.stop();
}

bool SketchTo3DCameraTransition::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_vtkWidget && m_timer.isActive() && event) {
        const auto t = event->type();
        if (t == QEvent::MouseButtonPress || t == QEvent::Wheel) {
            cancelAnimation();
        }
    }
    return false;
}

void SketchTo3DCameraTransition::onAnimationTick()
{
    if (!m_vtkWidget) { cancelAnimation(); return; }
    vtkRenderer* ren = m_vtkWidget->getRenderer();
    vtkCamera* cam = ren ? ren->GetActiveCamera() : nullptr;
    if (!cam) { cancelAnimation(); return; }

    ++m_step;
    const double raw = std::clamp(static_cast<double>(m_step) / static_cast<double>(kTotalSteps), 0.0, 1.0);
    const double ease = 1.0 - std::pow(1.0 - raw, 3.0);

    const Eigen::Vector3d dir = slerpUnit(m_startDir, m_endDir, ease);
    const Eigen::Vector3d up = slerpUnit(m_startUp, m_endUp, ease);
    const Eigen::Vector3d pos = m_focal + dir * m_distance;

    cam->SetPosition(pos.x(), pos.y(), pos.z());
    cam->SetFocalPoint(m_focal.x(), m_focal.y(), m_focal.z());
    cam->SetViewUp(up.x(), up.y(), up.z());
    ren->ResetCameraClippingRange();
    if (m_vtkWidget->renderWindow()) m_vtkWidget->renderWindow()->Render();

    if (m_step >= kTotalSteps) cancelAnimation();
}

} // namespace TubeCAD::AppShell
