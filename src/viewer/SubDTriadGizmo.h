// src/viewer/SubDTriadGizmo.h
// Layer 3 Interactive 3-Axis Sub-D Triad Gizmo (Normal / World / Slide [W]), on-cursor mm input, [A] Additive ghost.
#pragma once

#include <Eigen/Core>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>
#include <vtkSmartPointer.h>

#include <array>
#include <cstdint>
#include <vector>

class QEvent;
class QLineEdit;
class VTKViewerWidget;
class vtkActor;

namespace TubeCAD::AppShell {

enum class SubDTriadFrame : uint8_t {
    Normal = 0,
    World = 1,
    Slide = 2
};

class SubDTriadGizmo : public QObject {
    Q_OBJECT
public:
    enum class AxisHandle : int {
        None = -1,
        AxisX = 0, // Tangent U / World X (Red)
        AxisY = 1, // Tangent V / World Y (Green)
        AxisZ = 2  // Normal N / World Z (Blue)
    };

    explicit SubDTriadGizmo(VTKViewerWidget* vtkWidget, QObject* parent = nullptr);
    ~SubDTriadGizmo() override;

    void showAt(const Eigen::Vector3d& originWorld,
                const Eigen::Vector3d& axisX = Eigen::Vector3d::UnitX(),
                const Eigen::Vector3d& axisY = Eigen::Vector3d::UnitY(),
                const Eigen::Vector3d& axisZ = Eigen::Vector3d::UnitZ());
    void hide();
    bool isVisible() const noexcept { return m_visible; }
    bool isDragging() const noexcept { return m_dragHandle != AxisHandle::None; }

    void setFrame(SubDTriadFrame frame);
    SubDTriadFrame frame() const noexcept { return m_frame; }
    SubDTriadFrame cycleFrame();
    static QString frameName(SubDTriadFrame frame);

    void setAdditiveMode(bool additive);
    bool isAdditiveMode() const noexcept { return m_additiveMode; }
    void setAdditiveGhostPoints(const std::vector<Eigen::Vector3d>& quadLoopPts);

    // Direct programmatic / keyboard numeric entry (mm along active axis)
    void openNumericPopupAt(const QPoint& localPos, const QString& initialText = QString());
    void closeNumericPopup();
    bool isNumericPopupVisible() const noexcept;
    void applyProgrammaticDragMm(AxisHandle axis, double deltaMm, bool additive = false, bool commit = true);

    Eigen::Vector3d originWorld() const noexcept { return m_originWorld; }
    Eigen::Vector3d axisDirection(AxisHandle axis) const noexcept;
    AxisHandle lastActiveAxis() const noexcept { return m_lastActiveAxis; }

signals:
    void dragStarted(TubeCAD::AppShell::SubDTriadGizmo::AxisHandle axis, bool additive);
    void dragDeltaChanged(const Eigen::Vector3d& deltaWorldMm, double signedMm, bool additive);
    void dragCommitted(const Eigen::Vector3d& deltaWorldMm, double signedMm, bool additive);
    void dragCancelled();
    void frameChanged(TubeCAD::AppShell::SubDTriadFrame frame);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void rebuildActors();
    void removeActors();
    void updateHandleColors();
    AxisHandle hitTestScreen(const QPoint& qtPos) const;
    bool projectWorldToQt(const Eigen::Vector3d& worldPt, Eigen::Vector2d& outQt) const;

    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<QLineEdit> m_numericEdit;

    bool m_visible = false;
    bool m_additiveMode = false;
    SubDTriadFrame m_frame = SubDTriadFrame::Normal;
    Eigen::Vector3d m_originWorld = Eigen::Vector3d::Zero();
    std::array<Eigen::Vector3d, 3> m_axes = {
        Eigen::Vector3d::UnitX(), Eigen::Vector3d::UnitY(), Eigen::Vector3d::UnitZ()
    };
    double m_axisLenMm = 32.0;

    AxisHandle m_hoveredHandle = AxisHandle::None;
    AxisHandle m_dragHandle = AxisHandle::None;
    AxisHandle m_lastActiveAxis = AxisHandle::AxisZ;
    QPoint m_dragStartQt;
    Eigen::Vector2d m_dragAxisDirQt = Eigen::Vector2d::UnitY();
    double m_dragMmPerPx = 0.5;
    double m_currentDeltaMm = 0.0;

    vtkSmartPointer<vtkActor> m_pivotActor;
    std::array<vtkSmartPointer<vtkActor>, 3> m_axisActors;
    vtkSmartPointer<vtkActor> m_additiveGhostActor;
};

} // namespace TubeCAD::AppShell
