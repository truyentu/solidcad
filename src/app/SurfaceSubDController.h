// src/app/SurfaceSubDController.h
// Layer 4 Surface / Sub-D Session Controller (INS-SF-01 & INS-SF-02):
// Manages SubDEditMode lifecycle, atomic Feature undo, Local Cage Undo, Triad Gizmo, Overlay, Cards & LIFO EventFilter.
#pragma once

#include "SurfaceSubDEventFilter.h"
#include "SurfaceSubDModelingCards.h"
#include "viewer/SubDCageOverlay.h"
#include "viewer/SubDCagePicker.h"
#include "viewer/SubDTriadGizmo.h"

#include <TubeCAD/SurfaceBRep/ISubDToBRepBridge.h>

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <memory>
#include <optional>

class FusionShellController;
class ParametricHistoryController;
class QUndoStack;
class SelectOtherAndGestureController;
class SolidToolController;
class VTKViewerWidget;

namespace TubeCAD { class SpatialCopilotController; }
namespace TubeCAD::App { struct ScanSessionState; struct SurfaceToolSession; }
namespace TubeCAD::Model { class PartDocument; }
namespace TubeCAD::UI {
class CommandManagerBarV2;
class DualZoneSidebarPanel;
class EngineeringStatusBarV2;
class ModernHeaderBar;
}

namespace TubeCAD::AppShell {

class SurfaceSubDController : public QObject {
    Q_OBJECT
public:
    explicit SurfaceSubDController(
        FusionShellController* shell,
        VTKViewerWidget* vtkWidget,
        TubeCAD::Model::PartDocument* partDoc,
        QUndoStack* undoStack,
        QObject* parent = nullptr);
    ~SurfaceSubDController() override;

    void setCommandManagerBar(TubeCAD::UI::CommandManagerBarV2* ribbon);
    void setHeaderBar(TubeCAD::UI::ModernHeaderBar* header);
    void setSidebar(TubeCAD::UI::DualZoneSidebarPanel* sidebar);
    void setStatusBar(TubeCAD::UI::EngineeringStatusBarV2* statusBar);
    void setSelectionGestureController(SelectOtherAndGestureController* ctrl);
    void setSpatialCopilotController(TubeCAD::SpatialCopilotController* ctrl);
    void setSolidToolController(SolidToolController* ctrl);
    void setHistoryController(ParametricHistoryController* ctrl);
    void setScanSessionState(std::shared_ptr<TubeCAD::App::ScanSessionState> scanState);
    void setBeforeEnterSubDHook(std::function<void()> hook) { m_beforeEnterHook = std::move(hook); }
    void setWorkflowCommandHandler(std::function<bool(const QString&, bool)> fn) { m_workflowCmdHandler = std::move(fn); }
    void setWorkflowShortcutHandler(std::function<bool(int)> fn) { m_workflowShortcutHandler = std::move(fn); }
    void setAsyncFinishHandler(std::function<bool()> fn) { m_asyncFinishHandler = std::move(fn); }
    void setCageEditedHandler(std::function<void()> fn) { m_cageEditedHandler = std::move(fn); }
    void setHasWorkflowCardCallback(std::function<bool()> fn) { m_hasWorkflowCardCb = std::move(fn); }
    void setHideWorkflowCardsCallback(std::function<void()> fn) { m_hideWorkflowCardsCb = std::move(fn); }
    bool commitConvertedResultFromWorker(const TubeCAD::SurfaceBRep::BRepConversionResult& result,
                                         const QString& sourceCageSha256);
    void setViewportHost(QWidget* host);

    void installEventFilterLifo();
    void applyTheme(bool darkSky);

    // SubDEditMode lifecycle
    bool enterSubDEditMode(int existingFeatureId = -1, const QString& preferredName = QString());
    bool finishSubDSession();
    void cancelSubDSession();
    bool isInSubDEditMode() const noexcept;

    // Interactive modeling & command dispatch
    void handleCommand(const QString& cmdId, bool checked = false);
    void handleWave2RoadmapNotice(const QString& label, const QString& wave1Alternative = QString());
    void toggleBoxSmoothDisplay();
    bool dragSelectedVerticesMm(SubDTriadGizmo::AxisHandle axis, double deltaMm, bool additive = false);
    void setSelectionFilterMode(int modeIdx);
    void setSelectedVertices(const std::vector<int>& verts);
    void setSelectedEdges(const std::vector<SubDCore::EdgePair>& edges);
    void setSelectedFaces(const std::vector<int>& faces);
    bool performLocalUndo();
    bool performLocalRedo();
    void refreshRibbonCommandStates();
    void syncOverlayTopology();
    void syncHeaderAndStatus();

    // Inspection accessors (used by UI & TDD tests)
    std::shared_ptr<TubeCAD::App::SurfaceToolSession> session() const noexcept { return m_session; }
    SubDCageOverlay* overlay() const noexcept { return m_overlay.get(); }
    SubDTriadGizmo* triadGizmo() const noexcept { return m_triadGizmo.get(); }
    SurfaceSubDEventFilter* eventFilterObject() const noexcept { return m_eventFilter.get(); }
    SurfaceSubDModelingCards* modelingCards() const noexcept { return m_cards.get(); }
    QString activeSubToolId() const noexcept { return m_activeSubToolId; }
    QString lastErrorCode() const noexcept { return m_lastErrorCode; }
    QString lastDiagnosticMessage() const noexcept { return m_lastDiagnosticMessage; }
    double lastInteractionMs() const noexcept { return m_lastInteractionMs; }

signals:
    void statusMessage(const QString& message);
    void subDModeChanged(bool active);
    void subDFeatureCommitted(int featureId);
    void subDSessionCancelled();
    void boxSmoothToggled(bool smoothLimit);

private:
    void wireInternalSignals();
    void wireModelingCardSignals();
    void syncTriadToSelection();
    void restoreInstant3D();
    void handleSmartRoiApply(int modeIdx, double dihedralDeg, bool antiBleed,
                             bool fillPinholes, bool keepHoles, bool chainAutoQuad);
    void handleFlattenApply(int planeModeIdx, bool tagFlatPad);
    void handleZoneBrushMode(int zoneMode);
    void handleCadMatchApply(bool g1Continuous, bool deleteAndKnit);
    void handleRmbAction(const QString& actionKey);
    void handleSubDShortcut(int qtKey);
    void handleDeleteOrDissolve(bool dissolve);
    void updateStatus(const QString& msg);

    QPointer<FusionShellController> m_shell;
    QPointer<VTKViewerWidget> m_vtkWidget;
    QPointer<QWidget> m_viewportHost;
    QPointer<TubeCAD::Model::PartDocument> m_partDoc;
    QPointer<QUndoStack> m_undoStack;
    QPointer<TubeCAD::UI::CommandManagerBarV2> m_ribbon;
    QPointer<TubeCAD::UI::ModernHeaderBar> m_header;
    QPointer<TubeCAD::UI::DualZoneSidebarPanel> m_sidebar;
    QPointer<TubeCAD::UI::EngineeringStatusBarV2> m_statusBar;
    QPointer<SelectOtherAndGestureController> m_selGestureCtrl;
    QPointer<TubeCAD::SpatialCopilotController> m_copilotCtrl;
    QPointer<SolidToolController> m_solidCtrl;
    QPointer<ParametricHistoryController> m_historyCtrl;

    std::shared_ptr<TubeCAD::App::SurfaceToolSession> m_session;
    std::unique_ptr<SubDCageOverlay> m_overlay;
    std::unique_ptr<SubDTriadGizmo> m_triadGizmo;
    std::unique_ptr<SurfaceSubDEventFilter> m_eventFilter;
    std::unique_ptr<SurfaceSubDModelingCards> m_cards;

    std::function<void()> m_beforeEnterHook;
    std::function<bool(const QString&, bool)> m_workflowCmdHandler;
    std::function<bool(int)> m_workflowShortcutHandler;
    std::function<bool()> m_asyncFinishHandler;
    std::function<void()> m_cageEditedHandler;
    std::function<bool()> m_hasWorkflowCardCb;
    std::function<void()> m_hideWorkflowCardsCb;
    std::optional<TubeCAD::SurfaceBRep::BRepConversionResult> m_pendingWorkerBRep;
    QString m_pendingWorkerSha;
    bool m_bypassAsyncFinish = false;
    bool m_instant3DSuspended = false;
    bool m_instant3DWasEnabled = true;
    bool m_darkSky = false;
    QString m_activeSubToolId;
    QString m_lastErrorCode;
    QString m_lastDiagnosticMessage;
    double m_lastInteractionMs = 0.0;
    int m_nextSubDOrdinal = 1;
};

} // namespace TubeCAD::AppShell
