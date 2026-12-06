// src/app/SpatialCopilotController.cpp
// Layer 4 Spatial Co-Pilot UX Coordinator (L0..L3 Lifecycle, Ghost 3D Preview, Tab Commit & DPO Trace).
#include "SpatialCopilotController.h"

#include "viewer/SolidFeaturePreviewOverlay.h"

#include <TubeCAD/App/Commands/CadTransactionUndoCommand.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>

#include <QAbstractSpinBox>
#include <QApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QShortcut>
#include <QTextEdit>
#include <QUndoStack>

#include <cmath>

namespace TubeCAD {

namespace {

bool isTextInputWidget(const QWidget* w)
{
    if (!w) return false;
    return qobject_cast<const QLineEdit*>(w) != nullptr ||
           qobject_cast<const QAbstractSpinBox*>(w) != nullptr ||
           qobject_cast<const QTextEdit*>(w) != nullptr ||
           qobject_cast<const QPlainTextEdit*>(w) != nullptr;
}

bool isTunableDomainOp(const QString& domainTypeId)
{
    return domainTypeId == QLatin1String("tube.bent_member") ||
           domainTypeId == QLatin1String("tube.cut_weld_member") ||
           domainTypeId == QLatin1String("tube.sketch_chain") ||
           domainTypeId == QLatin1String("tube.corner_gusset") ||
           domainTypeId == QLatin1String("tube.tab_and_slot");
}

double round4(double v) noexcept { return std::isfinite(v) ? (std::round(v * 1e4) / 1e4) : 0.0; }

QJsonArray vec3Json(const Eigen::Vector3d& v) { return QJsonArray{round4(v.x()), round4(v.y()), round4(v.z())}; }

} // namespace

SpatialCopilotController::SpatialCopilotController(
    Workspace::CadWorkspaceDocument* workspaceDoc,
    QUndoStack* undoStack,
    Workspace::FlightRecorder* recorder,
    QWidget* viewportHost,
    vtkRenderer* renderer,
    QObject* parent)
    : QObject(parent)
    , m_workspace(workspaceDoc)
    , m_undoStack(undoStack)
    , m_recorder(recorder)
    , m_viewportHost(viewportHost)
    , m_ipcBridge(new Workspace::LocalIpcBridge(workspaceDoc, this))
{
    m_ipcBridge->setStageGhostCallback([this](const Workspace::GhostProposal& p, QString* err) {
        return onStageGhostFromBridge(p, err);
    });
    m_ipcBridge->setCommitUndoableCallback([this](const Model::CadTransaction& tx, QString* err) {
        return onCommitFromBridge(tx, err);
    });

    m_modeStrip = new CopilotModeStripWidget();
    connect(m_modeStrip, &CopilotModeStripWidget::levelSelected, this, &SpatialCopilotController::setLevel);
    connect(m_modeStrip, &CopilotModeStripWidget::ctrlKRequested, this, &SpatialCopilotController::openCtrlKPalette);
    connect(m_modeStrip, &CopilotModeStripWidget::silentHintActionClicked, this, &SpatialCopilotController::applyCurrentSilentHint);

    if (m_viewportHost) {
        m_ghostBanner = new CopilotGhostBannerWidget(m_viewportHost);
        connect(m_ghostBanner, &CopilotGhostBannerWidget::acceptClicked, this, &SpatialCopilotController::acceptGhostPreview);
        connect(m_ghostBanner, &CopilotGhostBannerWidget::tuneInCardClicked, this, &SpatialCopilotController::tuneGhostInCommandCard);
        connect(m_ghostBanner, &CopilotGhostBannerWidget::rejectClicked, this, &SpatialCopilotController::rejectGhostPreview);

        m_ctrlKPalette = new CopilotCtrlKPaletteWidget(m_viewportHost);
        connect(m_ctrlKPalette, &CopilotCtrlKPaletteWidget::submitPromptRequested,
                this, &SpatialCopilotController::submitCtrlKPrompt);
        connect(m_ctrlKPalette, &CopilotCtrlKPaletteWidget::cancelRequested,
                this, &SpatialCopilotController::cancelPendingSidecarQuery);
        connect(m_ctrlKPalette, &CopilotCtrlKPaletteWidget::closeRequested,
                this, &SpatialCopilotController::closeCtrlKPalette);

        m_viewportHost->installEventFilter(this);

        if (QWidget* win = m_viewportHost->window()) {
            m_scCtrlK = new QShortcut(QKeySequence(QStringLiteral("Ctrl+K")), win);
            m_scCtrlK->setContext(Qt::WindowShortcut);
            connect(m_scCtrlK, &QShortcut::activated, this, &SpatialCopilotController::openCtrlKPalette);
        }
    }

    if (renderer) {
        m_ghostOverlay = std::make_unique<SolidFeaturePreviewOverlay>(renderer, this);
    }

    if (qApp) {
        qApp->installEventFilter(this);
    }
}

SpatialCopilotController::~SpatialCopilotController()
{
    syncLiveSessionManifest(true);
    stopSidecarProcess();
    clearGhostVisualsOnly();
    if (m_modeStrip && !m_modeStrip->parentWidget()) {
        delete m_modeStrip.data();
    }
}

Workspace::CopilotLevel SpatialCopilotController::level() const noexcept
{
    return m_ipcBridge ? m_ipcBridge->level() : Workspace::CopilotLevel::L0_Offline;
}

void SpatialCopilotController::setLevel(Workspace::CopilotLevel newLevel)
{
    if (!m_ipcBridge || m_ipcBridge->level() == newLevel) return;

    if (newLevel == Workspace::CopilotLevel::L0_Offline) {
        ++m_queryGeneration;
        stopSidecarProcess();
        clearGhostVisualsOnly();
        closeCtrlKPalette();
        m_currentHint = {};
        m_boltHint = {};
        if (m_modeStrip) m_modeStrip->setSilentHint(m_currentHint);
    } else if (newLevel == Workspace::CopilotLevel::L1_SilentAssist) {
        ++m_queryGeneration;
        stopSidecarProcess();
        clearGhostVisualsOnly();
        closeCtrlKPalette();
    }

    m_ipcBridge->setLevel(newLevel);
    if (m_modeStrip) m_modeStrip->setLevel(newLevel);
    syncLiveSessionManifest();

    if (newLevel >= Workspace::CopilotLevel::L1_SilentAssist) {
        evaluateSilentAssist();
    }
    if (newLevel == Workspace::CopilotLevel::L2_GhostAutoComplete && !hasActiveGhostPreview()) {
        proposeContextualAutoComplete();
    }

    if (m_statusMsgCb) {
        m_statusMsgCb(QStringLiteral("Spatial Co-Pilot: %1").arg(Workspace::copilotLevelDisplayName(newLevel)));
    }
    emit levelChanged(newLevel);
}

void SpatialCopilotController::applyTheme(bool darkSky)
{
    if (m_modeStrip) m_modeStrip->applyTheme(darkSky);
    if (m_ghostBanner) m_ghostBanner->applyTheme(darkSky);
    if (m_ctrlKPalette) m_ctrlKPalette->applyTheme(darkSky);
}

void SpatialCopilotController::notifyScanUpdated()
{
    if (m_ipcBridge) m_ipcBridge->syncScanSharedMemory();
    syncLiveSessionManifest();
    updateCtrlKContextChip();
    if (level() >= Workspace::CopilotLevel::L1_SilentAssist) {
        evaluateSilentAssist();
    }
}

void SpatialCopilotController::cancelActiveQueryAndClearGhost()
{
    ++m_queryGeneration;
    stopSidecarProcess();
    clearGhostVisualsOnly();
    if (m_ctrlKPalette) {
        m_ctrlKPalette->setBusyState(false, QStringLiteral("Ready — Non-destructive Ghost Preview verified by C++ Sandbox Worker."));
        m_ctrlKPalette->hide();
    }
    m_currentHint = {};
    m_boltHint = {};
    if (m_ipcBridge) {
        m_ipcBridge->setActiveUserSelection({});
        m_ipcBridge->setLastMeasureResult({});
        m_ipcBridge->clearRoiBoxMm();
    }
    m_lastMeasureChipText.clear();
    updateCtrlKContextChip();
    if (level() >= Workspace::CopilotLevel::L1_SilentAssist) {
        evaluateSilentAssist();
    } else if (m_modeStrip) {
        m_modeStrip->setSilentHint(m_currentHint);
    }
}

void SpatialCopilotController::setActiveSelectionHints(std::vector<Workspace::ActiveSelectionHint> hints)
{
    if (m_ipcBridge) {
        m_ipcBridge->setActiveUserSelection(std::move(hints));
    }
    updateCtrlKContextChip();
}

void SpatialCopilotController::setLastMeasureResult(const Model::MeasureResult& res)
{
    if (!res.valid) {
        m_lastMeasureChipText.clear();
        if (m_ipcBridge) m_ipcBridge->setLastMeasureResult({});
        updateCtrlKContextChip();
        return;
    }
    QJsonObject o{
        {QStringLiteral("valid"), true},
        {QStringLiteral("isPair"), res.isPair},
        {QStringLiteral("entity1Label"), res.entity1Label},
        {QStringLiteral("entity2Label"), res.entity2Label},
        {QStringLiteral("displayedDistanceMm"), round4(res.displayedDistanceMm)},
        {QStringLiteral("minDistanceMm"), round4(res.minDistanceMm)},
        {QStringLiteral("point1World"), vec3Json(res.point1World)},
        {QStringLiteral("point2World"), vec3Json(res.point2World)},
        {QStringLiteral("deltaMm"), vec3Json(res.deltaMm)},
        {QStringLiteral("normalOrAxisWorld"), vec3Json(res.normalOrAxisWorld)},
        {QStringLiteral("summary"), res.formatStatusBarSummary()}
    };
    if (res.hasLength) o[QStringLiteral("lengthMm")] = round4(res.lengthMm);
    if (res.hasDiameter) { o[QStringLiteral("diameterMm")] = round4(res.diameterMm); o[QStringLiteral("radiusMm")] = round4(res.radiusMm); }
    if (res.hasArea) { o[QStringLiteral("areaMm2")] = round4(res.areaMm2); o[QStringLiteral("perimeterMm")] = round4(res.perimeterMm); }
    if (res.hasCenterToCenter) { o[QStringLiteral("centerToCenterMm")] = round4(res.centerToCenterMm); o[QStringLiteral("maxExtentMm")] = round4(res.maxExtentMm); }
    if (res.hasAngle) o[QStringLiteral("angleDeg")] = round4(res.angleDeg);
    if (m_ipcBridge) m_ipcBridge->setLastMeasureResult(o);
    m_lastMeasureChipText = QStringLiteral("\U0001F4CF %1").arg(res.formatStatusBarSummary());
    updateCtrlKContextChip();
}

void SpatialCopilotController::selectBodyOrTubeForContext(int featureId, int bodyIdHint, int tubeMemberId, int sheetPartId)
{
    if (!m_workspace || !m_ipcBridge) return;
    std::vector<Workspace::ActiveSelectionHint> hints;
    const auto topo = Workspace::BRepTopologyExtractor::extract(*m_workspace);
    for (const auto& ent : topo.entities) {
        if (sheetPartId > 0 && ent.isSheetMetal && ent.objectId == sheetPartId) {
            hints.push_back({ent.handle, QStringLiteral("SheetMetalPart"), ent.centerOfMassMm});
            break;
        }
        if (tubeMemberId > 0 && ent.isTubeMember && ent.objectId == tubeMemberId) {
            hints.push_back({ent.handle, QStringLiteral("TubeMember"), ent.centerOfMassMm});
            break;
        }
        if (!ent.isTubeMember && !ent.isSheetMetal && ((bodyIdHint > 0 && ent.objectId == bodyIdHint) ||
                                                       (featureId > 0 && ent.ownerFeatureId == featureId))) {
            hints.push_back({ent.handle, QStringLiteral("SolidBody"), ent.centerOfMassMm});
            break;
        }
    }
    setActiveSelectionHints(std::move(hints));
}

bool SpatialCopilotController::ghostDfmVerified() const noexcept
{
    return m_activeGhost.has_value() &&
           m_activeGhost->verifyReport.pha1Passed &&
           m_activeGhost->verifyReport.dfmAllClear;
}

const Workspace::GhostProposal& SpatialCopilotController::activeGhostProposal() const
{
    return m_activeGhost.has_value() ? *m_activeGhost : m_emptyGhost;
}

bool SpatialCopilotController::onStageGhostFromBridge(const Workspace::GhostProposal& proposal, QString*)
{
    m_activeGhost = proposal;
    if (m_ghostOverlay && !proposal.previewShape.IsNull()) {
        m_ghostOverlay->setPreviewShape(proposal.previewShape, proposal.isCutPreview, false);
    }
    if (m_ghostBanner) {
        QStringList diagLines;
        for (const auto& d : proposal.verifyReport.diagnostics) {
            diagLines.append(QStringLiteral("[%1] %2: %3").arg(d.severity, d.code, d.message));
        }
        const bool verified = proposal.verifyReport.pha1Passed && proposal.verifyReport.dfmAllClear;
        bool hasEditableFeature = false;
        for (const auto& op : proposal.resolvedTx.ops) {
            if (std::holds_alternative<Model::CreateFeatureOp>(op)) {
                hasEditableFeature = true;
                break;
            }
            if (m_hasTuneV2Handler) {
                if (const auto* dop = std::get_if<Model::WorkspaceDomainOp>(&op); dop && isTunableDomainOp(dop->domainTypeId)) {
                    hasEditableFeature = true;
                    break;
                }
            }
        }
        m_ghostBanner->setProposalSummary(
            proposal.resolvedTx.intentSummary,
            verified,
            proposal.verifyReport.rewardTotal,
            diagLines.isEmpty() ? QStringLiteral("All 5 Shop-Floor DFM Oracles Passed") : diagLines.join('\n'),
            hasEditableFeature);
        m_ghostBanner->show();
        m_ghostBanner->repositionInViewport(m_viewportHost);
    }
    if (m_statusMsgCb) {
        const bool verified = proposal.verifyReport.pha1Passed && proposal.verifyReport.dfmAllClear;
        m_statusMsgCb(QStringLiteral("Ghost Preview Staged (%1): %2 — Tab to Accept, Esc to Reject")
                          .arg(verified ? QStringLiteral("DFM Verified") : QStringLiteral("DFM Warnings"),
                               proposal.resolvedTx.intentSummary));
    }
    emit ghostProposalStaged();
    return true;
}

bool SpatialCopilotController::onCommitFromBridge(const Model::CadTransaction& resolvedTx,
                                                  QString* errorOut,
                                                  std::vector<int>* outCreatedIds,
                                                  std::vector<int>* outCreatedTubeIds,
                                                  Model::CadTransaction* outExecutedTx)
{
    if (!m_workspace) return false;
    clearGhostVisualsOnly();
    if (m_undoStack) {
        auto* cmd = new App::CadTransactionUndoCommand(
            &m_workspace->partDocument(), resolvedTx, resolvedTx.intentSummary,
            m_recorder, m_syncViewsCb, m_workspace);
        m_undoStack->push(cmd);
        if (!cmd->succeeded() && errorOut) *errorOut = cmd->lastError();
        if (cmd->succeeded()) {
            if (outCreatedIds) *outCreatedIds = cmd->createdFeatureIds();
            if (outCreatedTubeIds) *outCreatedTubeIds = cmd->createdTubeMemberIds();
            if (outExecutedTx) *outExecutedTx = cmd->transaction();
        }
        return cmd->succeeded();
    }
    Model::ExecutedCadTransaction exec;
    const bool ok = m_workspace->executeTransaction(resolvedTx, &exec, errorOut);
    if (ok) {
        if (outCreatedIds) *outCreatedIds = exec.createdFeatureIds();
        if (outCreatedTubeIds) *outCreatedTubeIds = exec.createdTubeMemberIds();
        if (outExecutedTx) *outExecutedTx = exec.transaction();
        if (m_syncViewsCb) m_syncViewsCb();
    }
    return ok;
}

bool SpatialCopilotController::acceptGhostPreview()
{
    if (!m_activeGhost.has_value() || !m_workspace) return false;
    const Workspace::GhostProposal prop = std::move(*m_activeGhost);
    clearGhostVisualsOnly();

    QString err;
    const bool ok = onCommitFromBridge(prop.resolvedTx, &err);
    if (ok) {
        if (m_statusMsgCb) {
            m_statusMsgCb(QStringLiteral("Committed Ghost Proposal: %1 (Ctrl+Z to Undo)").arg(prop.resolvedTx.intentSummary));
        }
        emit ghostProposalAccepted();
    }
    return ok;
}

void SpatialCopilotController::rejectGhostPreview()
{
    if (!m_activeGhost.has_value()) return;
    const Workspace::GhostProposal prop = std::move(*m_activeGhost);
    clearGhostVisualsOnly();

    if (m_recorder && m_recorder->isEnabled()) {
        m_recorder->recordGhostProposalRejected(prop.resolvedTx, prop.contextStateHash);
    }
    if (m_statusMsgCb) {
        m_statusMsgCb(QStringLiteral("Dismissed Ghost Preview (logged DPO preference candidate)."));
    }
    emit ghostProposalRejected();
}

bool SpatialCopilotController::handleEscapeShortcut()
{
    if (m_ctrlKPalette && m_ctrlKPalette->isVisible()) {
        closeCtrlKPalette();
        return true;
    }
    if (hasActiveGhostPreview()) {
        rejectGhostPreview();
        return true;
    }
    return false;
}

bool SpatialCopilotController::tuneGhostInCommandCard()
{
    if (!m_activeGhost.has_value() || !m_workspace) return false;
    const Workspace::GhostProposal prop = std::move(*m_activeGhost);
    clearGhostVisualsOnly();

    QString err;
    std::vector<int> createdIds;
    std::vector<int> createdTubeIds;
    Model::CadTransaction executedTx = prop.resolvedTx;
    const bool ok = onCommitFromBridge(prop.resolvedTx, &err, &createdIds, &createdTubeIds, &executedTx);
    if (!ok) return false;

    const int targetFeatId = createdIds.empty() ? -1 : createdIds.back();
    if (m_tuneInCardCb) {
        m_tuneInCardCb(targetFeatId, createdTubeIds, executedTx);
    }
    if (m_statusMsgCb) {
        m_statusMsgCb(QStringLiteral("Tuning Ghost Proposal in Command Card: %1").arg(prop.resolvedTx.intentSummary));
    }
    emit ghostProposalAccepted();
    return true;
}

void SpatialCopilotController::dismissGhostOnUserAction()
{
    if (hasActiveGhostPreview()) {
        rejectGhostPreview();
    }
}

void SpatialCopilotController::clearGhostVisualsOnly()
{
    m_activeGhost.reset();
    if (m_ghostOverlay) m_ghostOverlay->clear();
    if (m_ghostBanner) m_ghostBanner->hide();
}

void SpatialCopilotController::openCtrlKPalette()
{
    if (level() != Workspace::CopilotLevel::L3_GoalAgent) {
        setLevel(Workspace::CopilotLevel::L3_GoalAgent);
    }
    updateCtrlKContextChip();
    if (m_ctrlKPalette) {
        m_ctrlKPalette->show();
        m_ctrlKPalette->repositionInViewport(m_viewportHost);
        m_ctrlKPalette->focusPromptInput();
    }
}

void SpatialCopilotController::cancelPendingSidecarQuery()
{
    if (!isSidecarRunning() && (!m_ctrlKPalette || !m_ctrlKPalette->isBusy())) return;
    ++m_queryGeneration;
    stopSidecarProcess();
    if (m_ctrlKPalette) {
        m_ctrlKPalette->setBusyState(false, QStringLiteral("Cancelled — Ready for next prompt."));
        if (m_ctrlKPalette->isVisible()) m_ctrlKPalette->focusPromptInput();
    }
    if (m_statusMsgCb) {
        m_statusMsgCb(QStringLiteral("Spatial Co-Pilot: Cancelled pending Ctrl+K query."));
    }
}

void SpatialCopilotController::closeCtrlKPalette()
{
    if (isSidecarRunning() || (m_ctrlKPalette && m_ctrlKPalette->isBusy())) {
        cancelPendingSidecarQuery();
    }
    if (m_ctrlKPalette) m_ctrlKPalette->hide();
}

void SpatialCopilotController::updateCtrlKContextChip()
{
    if (!m_ctrlKPalette || !m_workspace) return;
    QStringList parts;
    if (m_ipcBridge && !m_ipcBridge->activeUserSelection().empty()) {
        parts.append(QStringLiteral("%1 Selected").arg(m_ipcBridge->activeUserSelection().size()));
    }
    if (!m_lastMeasureChipText.isEmpty()) {
        parts.append(m_lastMeasureChipText);
    }
    if (m_workspace->rawScanMesh() && !m_workspace->rawScanMesh()->empty()) {
        parts.append(QStringLiteral("STL Zero-Copy SHM"));
    }
    const int bodies = m_workspace->partDocument().bodyRegistry().activeCount();
    if (bodies > 0) parts.append(QStringLiteral("%1 Bodies").arg(bodies));
    const int tubes = static_cast<int>(m_workspace->tubeAssembly().members().size());
    if (tubes > 0) parts.append(QStringLiteral("%1 Tubes").arg(tubes));
    const int sheets = static_cast<int>(m_workspace->sheetMetalAssembly().parts().size());
    if (sheets > 0) parts.append(QStringLiteral("%1 Sheet").arg(sheets));
    m_ctrlKPalette->setContextBadgeText(parts.isEmpty() ? QStringLiteral("ROI: Active Scene") : parts.join(QStringLiteral(" · ")));
}

bool SpatialCopilotController::isSidecarRunning() const noexcept
{
    return m_sidecarProcess && m_sidecarProcess->state() != QProcess::NotRunning;
}

void SpatialCopilotController::stopSidecarProcess()
{
    if (m_sidecarProcess) {
        m_sidecarProcess->disconnect(this);
        const qint64 pid = m_sidecarProcess->processId();
        if (m_sidecarProcess->state() != QProcess::NotRunning) {
            m_sidecarProcess->kill();
            m_sidecarProcess->waitForFinished(2000);
        }
        if (pid > 0) {
            archivePendingQueueForPid(pid);
        }
        m_sidecarProcess->deleteLater();
        m_sidecarProcess.clear();
    }
}

bool SpatialCopilotController::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_viewportHost && event && event->type() == QEvent::Resize) {
        if (m_ghostBanner && m_ghostBanner->isVisible()) m_ghostBanner->repositionInViewport(m_viewportHost);
        if (m_ctrlKPalette && m_ctrlKPalette->isVisible()) m_ctrlKPalette->repositionInViewport(m_viewportHost);
    }

    if (event && event->type() == QEvent::KeyPress) {
        if (QApplication::activePopupWidget() != nullptr || QApplication::activeModalWidget() != nullptr) {
            return QObject::eventFilter(watched, event);
        }
        if (auto* w = qobject_cast<QWidget*>(watched); w && m_viewportHost && m_viewportHost->window() &&
            w->window() != m_viewportHost->window()) {
            return QObject::eventFilter(watched, event);
        }
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Tab && ke->modifiers() == Qt::NoModifier && hasActiveGhostPreview()) {
            if (!isTextInputWidget(QApplication::focusWidget())) {
                acceptGhostPreview();
                return true;
            }
        }
        if (ke->key() == Qt::Key_Escape && handleEscapeShortcut()) {
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

} // namespace TubeCAD
