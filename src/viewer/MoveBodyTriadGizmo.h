// src/viewer/MoveBodyTriadGizmo.h
// Stage B-3 (B3-04e): Interactive 3D RGB Translation Arrow + Rotation Ring Triad Gizmo for Move/Copy Body.
#pragma once

#include <Eigen/Core>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <vtkSmartPointer.h>

#include <array>

class QEvent;
class VTKViewerWidget;
class vtkActor;

namespace TubeCAD::AppShell {

class MoveBodyTriadGizmo : public QObject {
    Q_OBJECT
public:
    enum class Handle : int {
        None = -1,
        TransX = 0, TransY = 1, TransZ = 2,
        RotX = 3, RotY = 4, RotZ = 5
    };

    explicit MoveBodyTriadGizmo(VTKViewerWidget* vtkWidget, QObject* parent = nullptr);
    ~MoveBodyTriadGizmo() override;

    void showAt(const Eigen::Vector3d& originWorld,
                double dxMm, double dyMm, double dzMm,
                double rxDeg, double ryDeg, double rzDeg);
    void hide();
    bool isVisible() const noexcept { return m_visible; }
    bool isDragging() const noexcept { return m_dragHandle != Handle::None; }

signals:
    void transformDragged(double dxMm, double dyMm, double dzMm,
                          double rxDeg, double ryDeg, double rzDeg);
    void dragFinished();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void rebuildActors();
    void updateHandleColors();
    void removeActors();
    Handle hitTestScreen(const QPoint& qtPos) const;
    bool projectWorldToQt(const Eigen::Vector3d& worldPt, Eigen::Vector2d& outQt) const;

    QPointer<VTKViewerWidget> m_vtkWidget;
    bool m_visible = false;
    Eigen::Vector3d m_originWorld = Eigen::Vector3d::Zero();
    double m_axisLenMm = 36.0;

    double m_dxMm = 0.0, m_dyMm = 0.0, m_dzMm = 0.0;
    double m_rxDeg = 0.0, m_ryDeg = 0.0, m_rzDeg = 0.0;

    Handle m_hoveredHandle = Handle::None;
    Handle m_dragHandle = Handle::None;
    QPoint m_dragStartQt;
    Eigen::Vector2d m_dragAxisDirQt = Eigen::Vector2d::UnitX();
    double m_dragMmPerPx = 1.0;
    std::array<double, 6> m_dragStartVals = {0, 0, 0, 0, 0, 0};

    vtkSmartPointer<vtkActor> m_pivotActor;
    std::array<vtkSmartPointer<vtkActor>, 6> m_handleActors; // 0..2 arrows, 3..5 rings
};

} // namespace TubeCAD::AppShell
