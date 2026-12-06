// src/app/SketchTo3DCameraTransition.h
// Smooth SLERP camera orbit from 2D Sketch Normal-To view to 3D Trimetric when opening Extrude/Cut/Revolve (B2-04d).
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>

#include <Eigen/Core>
#include <QObject>
#include <QPointer>
#include <QTimer>

class VTKViewerWidget;

namespace TubeCAD::AppShell {

struct TrimetricCameraPose {
    Eigen::Vector3d position = Eigen::Vector3d(100.0, 100.0, 100.0);
    Eigen::Vector3d focalPoint = Eigen::Vector3d::Zero();
    Eigen::Vector3d viewUp = Eigen::Vector3d::UnitZ();
};

class SketchTo3DCameraTransition : public QObject {
    Q_OBJECT

public:
    explicit SketchTo3DCameraTransition(VTKViewerWidget* vtkWidget, QObject* parent = nullptr);
    ~SketchTo3DCameraTransition() override;

    static bool shouldTriggerNormalToTrimetric(
        const Eigen::Vector3d& camPosition,
        const Eigen::Vector3d& focalPoint,
        const TubeCAD::Geometry::Plane& sketchPlane);

    static TrimetricCameraPose computeTrimetricPose(
        const Eigen::Vector3d& currentPos,
        const Eigen::Vector3d& focalPoint,
        const TubeCAD::Geometry::Plane& sketchPlane);

    void triggerIfOrthogonalToSketch(const TubeCAD::Geometry::Plane& sketchPlane);
    void cancelAnimation();
    bool isAnimating() const noexcept { return m_timer.isActive(); }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onAnimationTick();

private:
    QPointer<VTKViewerWidget> m_vtkWidget;
    QTimer m_timer;
    int m_step = 0;
    static constexpr int kTotalSteps = 14; // ~224 ms @ 16 ms
    Eigen::Vector3d m_focal = Eigen::Vector3d::Zero();
    Eigen::Vector3d m_startDir = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d m_endDir = Eigen::Vector3d(0.55, 0.48, 0.68).normalized();
    Eigen::Vector3d m_startUp = Eigen::Vector3d::UnitY();
    Eigen::Vector3d m_endUp = Eigen::Vector3d::UnitZ();
    double m_distance = 200.0;
};

} // namespace TubeCAD::AppShell
