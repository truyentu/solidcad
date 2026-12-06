/**
 * @file SolidToolController.h
 * @brief Coordinates interactive 3D solid tools, WrenchClearanceOverlay, FloatingCommandCard and PartDocument
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

#include <functional>
#include <memory>
#include <unordered_set>

class FeatureTreeWidget;
class FusionShellController;
class QUndoStack;
class SolidFeaturePreviewOverlay;
class VTKViewerWidget;
class WrenchClearanceOverlay;

namespace TubeCAD::Model {
class PartDocument;
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <scan/ScanToolState.h>
#endif

class SolidToolController : public QObject
{
    Q_OBJECT

public:
    explicit SolidToolController(
        TubeCAD::Model::PartDocument* partDocument,
        FusionShellController* fusionShell,
        VTKViewerWidget* vtkWidget,
        FeatureTreeWidget* featureTreeWidget,
        QUndoStack* undoStack = nullptr,
        QObject* parent = nullptr);
    ~SolidToolController() override;

    void setBeforeActivateHook(std::function<void()> hook) { m_beforeActivateHook = std::move(hook); }
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    void setScanSessionState(std::shared_ptr<TubeCAD::App::ScanSessionState> scanState);
    TubeCAD::App::IInteractiveTool* activeInteractiveTool() const { return m_coordinator ? m_coordinator->activeTool() : nullptr; }
    TubeCAD::App::InteractionCoordinator* coordinator() const { return m_coordinator.get(); }
    SolidFeaturePreviewOverlay* featurePreviewOverlay() const { return m_featurePreviewOverlay.get(); }
#endif
    void forceRefreshViews() { refreshDocumentViews(false); }
    void refreshLivePreview() { syncWrenchPreview(); }
    bool activateTool(const QString& commandId);
    bool activateToolForSketch(const QString& commandId, int sketchId);
    bool hasActiveTool() const;
    QString activeCommandId() const;
    void cancelActiveTool();
    bool commitActiveTool();
    void clearHiddenBodies() { m_hiddenBodyIds.clear(); }
    void onScanBvhReady();

signals:
    void statusMessage(const QString& message);
    void solidBodyUpdated();
    void activeToolLifecycleChanged(const QString& commandId);
    void holePositionSketchRequested(int targetFeatureId, const QString& hostFaceLabel);

private:
    void registerSolidTools();
    void wireCoordinatorAndCard();
    void syncLiveMetricBanner();
    void syncCardProperties();
    void syncWrenchPreview();
    void restoreTemporaryPicking();
    void applyVisibleBodiesToViewport(bool resetViewIfFirstBody);
    void refreshDocumentViews(bool resetViewIfFirstBody);

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    static TubeCAD::App::PropertyValue variantToPropertyValue(const QVariant& value);
    void onActiveToolChanged(const QString& commandId);
    void onValidationChanged(const TubeCAD::App::ValidationSummary& summary);
    void onCardPropertyChanged(const QString& key, const QVariant& value);
    void onViewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz);
    void onPointPicked(double x, double y, double z);
    void onSolidBodyVisibilityChanged(int bodyId, bool visible);

    std::shared_ptr<TubeCAD::App::ScanSessionState> m_scanState;
    std::unique_ptr<WrenchClearanceOverlay> m_wrenchOverlay;
    std::unique_ptr<SolidFeaturePreviewOverlay> m_featurePreviewOverlay;
    TubeCAD::App::CommandRegistry m_registry;
    std::unique_ptr<TubeCAD::App::InteractionCoordinator> m_coordinator;
#endif

    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<FeatureTreeWidget> m_featureTreeWidget;
    QPointer<QUndoStack> m_undoStack;
    std::function<void()> m_beforeActivateHook;
    QString m_lastDiagnosticMessage;
    bool m_deferRecomputeRefresh = false;
    bool m_refreshDeferred = false;
    bool m_tempPickingActive = false;
    bool m_pickingBeforeTool = false;
    bool m_inPlacePreviewActive = false;
    bool m_cancellingTool = false;
    std::unordered_set<int> m_hiddenBodyIds;
};
