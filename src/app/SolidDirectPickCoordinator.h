// src/app/SolidDirectPickCoordinator.h
// INS-SW-03, INS-SW-07 & Wave 1/2: 3D edge/sketch-line/contour/face/body/plane picking & live preview sync.
#pragma once

#include <Eigen/Core>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QString>

class DocumentSketchesOverlay;
class FusionShellController;
class QPushButton;
class ReferencePlaneVisualizer;
class SolidToolController;
class TubeFrameController;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
}
namespace TubeCAD::AppShell {
class Surface3DCurveOverlay;
}

class SolidDirectPickCoordinator : public QObject
{
    Q_OBJECT
public:
    explicit SolidDirectPickCoordinator(
        TubeCAD::Model::PartDocument* partDocument,
        SolidToolController* solidController,
        FusionShellController* fusionShell,
        VTKViewerWidget* vtkWidget,
        QObject* parent = nullptr);
    ~SolidDirectPickCoordinator() override;

    void setTubeFrameController(TubeFrameController* tubeController);
    void setViewportOverlays(DocumentSketchesOverlay* sketchesOverlay, ReferencePlaneVisualizer* refPlaneVis);
    void setSurface3DCurveOverlay(TubeCAD::AppShell::Surface3DCurveOverlay* overlay);
    bool tryPickSweep3DCurve(const Eigen::Vector3d& rayO, const Eigen::Vector3d& unitD);
    void refreshExtendedPreview();
    void updateFlipArrowButtonPosition();

    void applySketchSelection(int sketchId);
    void applyPlaneSelection(int planeId);
    void applyFeatureBodySelection(int featureId);
    void applyTubeMemberSelection(int memberId);

signals:
    void statusMessage(const QString& message);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void onActiveToolChanged(const QString& commandId);
    void onViewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz);
    void onFlipDirectionClicked();
    void releasePickOverride();

    // Extended Wave 1/2 handlers (implemented in SolidDirectPickExtended.cpp)
    void handleExtendedViewportHover(const QPoint& qtPos);
    bool tryHandleExtendedRayPick(const Eigen::Vector3d& rayO, const Eigen::Vector3d& unitD);
    void syncExtendedToolVisuals();
    void clearExtendedToolVisuals();

    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<SolidToolController> m_solidController;
    QPointer<TubeFrameController> m_tubeController;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<DocumentSketchesOverlay> m_docSketchesOverlay;
    QPointer<ReferencePlaneVisualizer> m_refPlaneVis;
    TubeCAD::AppShell::Surface3DCurveOverlay* m_surfaceCurveOverlay = nullptr;
    QPointer<QPushButton> m_flipArrowBtn;

    bool m_rayOverrideActive = false;
    bool m_prevPickingEnabled = false;
    bool m_hasArrowTipWorld = false;
    Eigen::Vector3d m_arrowTipWorld = Eigen::Vector3d::Zero();
    QPoint m_lastHoverQtPos{-1, -1};
    unsigned long m_cameraObserverTag = 0;
};
