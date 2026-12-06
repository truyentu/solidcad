// src/app/SpatialCopilotController.h
// Layer 4 Spatial Co-Pilot UX Coordinator (L0..L3, NamedPipe Bridge, Ghost 3D Preview, Tab Commit, DPO Trace).
#pragma once

#include "SpatialCopilotOverlays.h"

#include <TubeCAD/Model/Analysis/UniversalMeasureEngine.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/FlightRecorder.h>
#include <TubeCAD/Workspace/LocalIpcBridge.h>

#include <Eigen/Core>

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class QEvent;
class QShortcut;
class QUndoStack;
class QWidget;
class SolidFeaturePreviewOverlay;
class vtkRenderer;

namespace TubeCAD {

class SpatialCopilotController : public QObject {
    Q_OBJECT

public:
    explicit SpatialCopilotController(
        Workspace::CadWorkspaceDocument* workspaceDoc,
        QUndoStack* undoStack,
        Workspace::FlightRecorder* recorder,
        QWidget* viewportHost,
        vtkRenderer* renderer = nullptr,
        QObject* parent = nullptr);
    ~SpatialCopilotController() override;

    // Mode management (L0 Offline is strict startup default)
    Workspace::CopilotLevel level() const noexcept;
    void setLevel(Workspace::CopilotLevel level);

    Workspace::CadWorkspaceDocument* workspaceDocument() const noexcept { return m_workspace; }
    Workspace::LocalIpcBridge* ipcBridge() const noexcept { return m_ipcBridge; }
    CopilotModeStripWidget* modeStripWidget() const noexcept { return m_modeStrip; }
    CopilotGhostBannerWidget* ghostBannerWidget() const noexcept { return m_ghostBanner; }
    CopilotCtrlKPaletteWidget* ctrlKPaletteWidget() const noexcept { return m_ctrlKPalette; }

    // Workbench hooks (keeps MainWindow.cpp == 380 untouched)
    void setSyncAllViewsCallback(std::function<void()> cb) { m_syncViewsCb = std::move(cb); }
    void appendSyncAllViewsCallback(std::function<void()> cb)
    {
        if (!cb) return;
        auto prev = std::move(m_syncViewsCb);
        m_syncViewsCb = [prev = std::move(prev), next = std::move(cb)]() {
            if (prev) prev();
            next();
        };
    }
    void setTuneInCardCallback(std::function<void(int createdFeatureId, const Model::CadTransaction&)> cb)
    {
        m_hasTuneV2Handler = false;
        m_tuneInCardCb = [cb = std::move(cb)](int featId, const std::vector<int>&, const Model::CadTransaction& tx) {
            if (cb) cb(featId, tx);
        };
    }
    void setTuneInCardV2Callback(std::function<void(int createdFeatureId, const std::vector<int>& createdTubeIds, const Model::CadTransaction&)> cb)
    {
        m_hasTuneV2Handler = static_cast<bool>(cb);
        m_tuneInCardCb = std::move(cb);
    }
    void setStatusMessageCallback(std::function<void(const QString&)> cb) { m_statusMsgCb = std::move(cb); }
    void applyTheme(bool darkSky);
    void notifyScanUpdated();
    void cancelActiveQueryAndClearGhost();
    void setActiveSelectionHints(std::vector<Workspace::ActiveSelectionHint> hints);
    void setLastMeasureResult(const Model::MeasureResult& result);
    void selectBodyOrTubeForContext(int featureId, int bodyIdHint = -1, int tubeMemberId = -1, int sheetPartId = -1);
    void refreshContextIndicators() { updateCtrlKContextChip(); if (level() >= Workspace::CopilotLevel::L1_SilentAssist) evaluateSilentAssist(); }

    // L1: Silent DFM & Constraint Assistant (0 sidecar, 0 IPC)
    void evaluateSilentAssist();
    QString probeScanBoltSuggestion(const Eigen::Vector3d& worldPt, double searchRadiusMm = 15.0);
    void clearBoltSuggestion();
    const SilentAssistHint& currentSilentHint() const noexcept { return m_currentHint; }
    bool applyCurrentSilentHint();

    // L2: Contextual 3D Ghost Auto-Complete
    bool hasActiveGhostPreview() const noexcept { return m_activeGhost.has_value(); }
    bool ghostDfmVerified() const noexcept;
    const Workspace::GhostProposal& activeGhostProposal() const;
    bool proposeContextualAutoComplete();
    bool acceptGhostPreview();
    void rejectGhostPreview();
    bool handleEscapeShortcut();
    bool tuneGhostInCommandCard();
    void dismissGhostOnUserAction();

    // L3: Ctrl+K Goal-Directed ROI Agent Palette
    void openCtrlKPalette();
    void closeCtrlKPalette();
    void cancelPendingSidecarQuery();
    bool submitCtrlKPrompt(const QString& prompt, const QString& modelSpec = QStringLiteral("mock-deterministic"));
    bool isSidecarRunning() const noexcept;

signals:
    void levelChanged(TubeCAD::Workspace::CopilotLevel level);
    void ghostProposalStaged();
    void ghostProposalAccepted();
    void ghostProposalRejected();
    void sidecarQueryFailed(const QString& errorMessage);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool onStageGhostFromBridge(const Workspace::GhostProposal& proposal, QString* errorOut);
    bool onCommitFromBridge(const Model::CadTransaction& resolvedTx, QString* errorOut,
                            std::vector<int>* outCreatedIds = nullptr,
                            std::vector<int>* outCreatedTubeIds = nullptr,
                            Model::CadTransaction* outExecutedTx = nullptr);
    void clearGhostVisualsOnly();
    void stopSidecarProcess();
    void archivePendingQueueForPid(qint64 killedPid);
    void updateCtrlKContextChip();
    void syncLiveSessionManifest(bool forceInactive = false);

    static QString findPython3Executable();
    static QString findWorkerExecutable();
    static QString findSidecarCliScript();

    Workspace::CadWorkspaceDocument* m_workspace = nullptr;
    QPointer<QUndoStack> m_undoStack;
    Workspace::FlightRecorder* m_recorder = nullptr;
    QPointer<QWidget> m_viewportHost;

    Workspace::LocalIpcBridge* m_ipcBridge = nullptr;
    QPointer<CopilotModeStripWidget> m_modeStrip;
    QPointer<CopilotGhostBannerWidget> m_ghostBanner;
    QPointer<CopilotCtrlKPaletteWidget> m_ctrlKPalette;
    std::unique_ptr<SolidFeaturePreviewOverlay> m_ghostOverlay;

    QShortcut* m_scCtrlK = nullptr;
    QPointer<QProcess> m_sidecarProcess;
    std::uint64_t m_queryGeneration = 0;

    SilentAssistHint m_currentHint;
    SilentAssistHint m_boltHint;
    std::optional<Workspace::GhostProposal> m_activeGhost;
    Workspace::GhostProposal m_emptyGhost;

    std::function<void()> m_syncViewsCb;
    std::function<void(int, const std::vector<int>&, const Model::CadTransaction&)> m_tuneInCardCb;
    bool m_hasTuneV2Handler = false;
    std::function<void(const QString&)> m_statusMsgCb;
    QString m_lastMeasureChipText;
};

} // namespace TubeCAD
