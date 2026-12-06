// src/app/UniversalMeasureController.h
#pragma once

#include <TubeCAD/Model/Analysis/UniversalMeasureEngine.h>

#include <Eigen/Core>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class FusionShellController;
class ReferencePlaneVisualizer;
class ScanDatumController;
class ScanPrepController;
class SolidToolController;
class TubeFrameController;
class UniversalMeasureOverlay;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::UI {
class EngineeringStatusBarV2;
}

class UniversalMeasureController : public QObject {
    Q_OBJECT

public:
    struct Deps {
        QPointer<TubeCAD::Model::PartDocument> partDocument;
        QPointer<FusionShellController> fusionShell;
        QPointer<VTKViewerWidget> vtkWidget;
        QPointer<SolidToolController> solidController;
        QPointer<TubeFrameController> tubeController;
        QPointer<ScanPrepController> scanPrepController;
        QPointer<ScanDatumController> scanDatumController;
        QPointer<ReferencePlaneVisualizer> refPlaneVis;
        QPointer<TubeCAD::UI::EngineeringStatusBarV2> statusBarV2;
        std::function<void()> beforeActivateHook;
    };

    explicit UniversalMeasureController(Deps deps, QObject* parent = nullptr);
    ~UniversalMeasureController() override;

    bool isActive() const noexcept { return m_active; }
    const TubeCAD::Model::MeasureResult& lastResult() const noexcept { return m_lastResult; }

public slots:
    void activate();
    void deactivate();
    void clearSelection();

    // Onshape-style Idle Instant Status Measure (works with no active tool)
    void handleIdleEntityPicked(const TubeCAD::Model::MeasureEntity& entity, bool ctrlHeld);
    void clearIdleMeasure();

signals:
    void statusMessage(const QString& message);
    void activeChanged(bool active);
    void measurementUpdated(const TubeCAD::Model::MeasureResult& result);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void bindCard();
    void syncCardAndOverlay();
    void restoreTemporaryPicking();
    void onViewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz);
    void onCardPropertyChanged(const QString& key, const QVariant& value);
    void onCardChipRemoved(int slotIndex, int chipIndex);
    void onCardCommit();
    void onCardCancel();
    std::optional<TubeCAD::Model::MeasureEntity> raycastUnifiedEntity(
        const Eigen::Vector3d& rayO, const Eigen::Vector3d& unitD) const;

    Deps m_deps;
    std::unique_ptr<UniversalMeasureOverlay> m_overlay;

    bool m_active = false;
    bool m_tempPickingActive = false;
    bool m_prevPickingEnabled = false;

    std::vector<TubeCAD::Model::MeasureEntity> m_pickedEntities;
    std::vector<TubeCAD::Model::MeasureEntity> m_idleEntities;
    TubeCAD::Model::MeasureDistanceMode m_distanceMode = TubeCAD::Model::MeasureDistanceMode::MinClearance;
    bool m_showDeltaXyz = true;
    bool m_copyOnOk = true;
    TubeCAD::Model::MeasureResult m_lastResult;
};
