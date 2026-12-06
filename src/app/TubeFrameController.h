/**
 * @file TubeFrameController.h
 * @brief Coordinates Tab 4 Tube Frame tools (Bent, Cut-Weld, Notch, Gusset, Mirror, Jig, DFM/TIG) & overlays
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

#include <functional>
#include <memory>
#include <unordered_set>
#include <vector>

class FusionShellController;
class QUndoStack;
class TubeDfmOverlay;
class TubeFrameOverlay;
class VTKViewerWidget;

namespace TubeCAD::Model {
class PartDocument;
}

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <scan/ScanToolState.h>
#include <tube/TubeToolSession.h>
#endif

class TubeFrameController : public QObject
{
    Q_OBJECT

public:
    explicit TubeFrameController(
        FusionShellController* fusionShell,
        VTKViewerWidget* vtkWidget,
        QUndoStack* undoStack = nullptr,
        QObject* parent = nullptr);
    ~TubeFrameController() override;

    void setBeforeActivateHook(std::function<void()> hook) { m_beforeActivateHook = std::move(hook); }
    void setPartDocument(TubeCAD::Model::PartDocument* partDocument);
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    void setScanSessionState(std::shared_ptr<TubeCAD::App::ScanSessionState> scanState);
#endif
    void onScanBvhReady();
    void clearScanDfmState();

    bool activateTool(const QString& commandId);
    bool hasActiveTool() const;
    QString activeCommandId() const;
    void cancelActiveTool();
    bool commitActiveTool();
    void clearSession();
    std::vector<int> hiddenMemberIds() const;
#ifdef TUBECAD_NEW_MODEL
    void restoreAssemblyState(TubeCAD::TubeCore::TubeFrameAssembly assembly, const std::vector<int>& hiddenIds);
#endif

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    std::shared_ptr<TubeCAD::App::TubeToolSession> session() const { return m_session; }
    TubeCAD::App::InteractionCoordinator* coordinator() const { return m_coordinator.get(); }
    TubeFrameOverlay* overlay() const { return m_overlay.get(); }
#endif
    void pickTubeMemberById(int memberId);
    void rebindActiveToolCard();
    void syncGhostPreview();
    bool deleteTubeMemberUndoable(int memberId);

signals:
    void statusMessage(const QString& message);
    void assemblyUpdated();

private:
    void registerTubeTools();
    void wireSignals();
    void syncLiveMetricBanner();
    void syncCardProperties();
    void syncHighlights();
    void syncDfmVisuals();
    void syncDfmStatusBadge();
    void refreshAssemblyViews();
    void restoreTemporaryPicking();
    void hideOwnedCard();

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    static TubeCAD::App::PropertyValue variantToPropertyValue(const QVariant& value);
    void onActiveToolChanged(const QString& commandId);
    void onValidationChanged(const TubeCAD::App::ValidationSummary& summary);
    void onCardPropertyChanged(const QString& key, const QVariant& value);
    void onViewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz);
    void onPointPicked(double x, double y, double z);
    void onBrowserVisibilityToggled(const QString& itemId, bool visible);
    void onUndoStackIndexChanged();

    std::shared_ptr<TubeCAD::App::TubeToolSession> m_session;
    TubeCAD::App::CommandRegistry m_registry;
    std::unique_ptr<TubeCAD::App::InteractionCoordinator> m_coordinator;
    std::unique_ptr<TubeFrameOverlay> m_overlay;
    std::unique_ptr<TubeDfmOverlay> m_dfmOverlay;
#endif

    QPointer<TubeCAD::Model::PartDocument> m_partDocument;
    QPointer<FusionShellController> m_fusionShell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<QUndoStack> m_undoStack;
    std::function<void()> m_beforeActivateHook;
    QString m_lastDiagnosticMessage;
    std::unordered_set<int> m_hiddenMemberIds;
    std::vector<QString> m_browserItemIds;
    bool m_tempPickingActive = false;
    bool m_pickingBeforeTool = false;
};
