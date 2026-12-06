/**
 * @file TubeFrameController.cpp
 * @brief Wires TubeCAD.TubeTools + TubeFrameOverlay + TubeDfmOverlay + FloatingCommandCard + SceneBrowser
 */

#include "TubeFrameController.h"

#include "FusionShellController.h"
#include "TubeFrameControllerB4Ops.h"
#include "viewer/TubeDfmOverlay.h"
#include "viewer/TubeFrameOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <QFileDialog>
#include <QMetaType>
#include <QUndoStack>

#include <type_traits>
#include <utility>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <tube/CutWeldTubeTool.h>

namespace {
bool isTubeRayPickTool(const QString& cmd) { return TubeCAD::AppShell::shouldAcceptTubeMemberPick(cmd); }
bool isAssemblyDependentTool(const QString& cmd) { return isTubeRayPickTool(cmd) || cmd == QLatin1String("tube.auto_notch_all"); }
} // namespace

TubeFrameController::TubeFrameController(
    FusionShellController* fusionShell, VTKViewerWidget* vtkWidget, QUndoStack* undoStack, QObject* parent)
    : QObject(parent), m_fusionShell(fusionShell), m_vtkWidget(vtkWidget), m_undoStack(undoStack)
{
    m_session = std::make_shared<TubeCAD::App::TubeToolSession>();
    if (m_vtkWidget && m_vtkWidget->getRenderer()) {
        m_overlay = std::make_unique<TubeFrameOverlay>(m_vtkWidget->getRenderer(), this);
        m_dfmOverlay = std::make_unique<TubeDfmOverlay>(m_vtkWidget->getRenderer(), this);
    }
    const QPointer<TubeFrameController> self(this);
    m_session->onAssemblyChanged = [self]() { if (self) self->refreshAssemblyViews(); };
    m_session->onHighlightsChanged = [self]() { if (self) self->syncHighlights(); };
    m_session->onDfmVisualsChanged = [self]() { if (self) self->syncDfmVisuals(); };
    m_session->requestSaveStlPathCallback = [self](const QString& suggestedName) -> QString {
        QWidget* win = (self && self->m_vtkWidget) ? self->m_vtkWidget->window() : nullptr;
        return QFileDialog::getSaveFileName(
            win, QObject::tr("Export 3D-Printable Welding Jig STL"),
            suggestedName, QObject::tr("STL Files (*.stl);;All Files (*.*)"));
    };
    registerTubeTools();
    m_coordinator = std::make_unique<TubeCAD::App::InteractionCoordinator>(m_registry, m_undoStack.data(), this);
    wireSignals();
}

TubeFrameController::~TubeFrameController()
{
    restoreTemporaryPicking();
    if (m_session) {
        m_session->onAssemblyChanged = nullptr;
        m_session->onHighlightsChanged = nullptr;
        m_session->onDfmVisualsChanged = nullptr;
        m_session->requestSaveStlPathCallback = nullptr;
    }
    m_dfmOverlay.reset();
    m_overlay.reset();
    if (m_undoStack) m_undoStack->disconnect(this);
    if (m_fusionShell) {
        if (auto* browser = m_fusionShell->sceneBrowser()) browser->disconnect(this);
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            const bool owns = card->commandId().isEmpty() || m_registry.hasCommand(card->commandId());
            card->disconnect(this);
            if (owns) m_fusionShell->hideFloatingCommandCard();
        }
    }
    if (m_coordinator) { m_coordinator->disconnect(this); m_coordinator.reset(); }
    m_session.reset();
}

void TubeFrameController::setPartDocument(TubeCAD::Model::PartDocument* partDocument)
{
    m_partDocument = partDocument;
    if (m_session) m_session->partDocument = partDocument;
}

void TubeFrameController::setScanSessionState(std::shared_ptr<TubeCAD::App::ScanSessionState> scanState)
{
    if (m_session) m_session->scanState = std::move(scanState);
    onScanBvhReady();
}

void TubeFrameController::onScanBvhReady()
{
    if (!hasActiveTool() || activeCommandId() != QLatin1String("tube.dfm_check") || !m_coordinator) return;
    if (auto* metrics = dynamic_cast<TubeCAD::App::ITubeToolMetrics*>(m_coordinator->activeTool())) {
        metrics->refreshFromAssembly();
    }
    m_coordinator->refreshActiveToolState();
    syncLiveMetricBanner();
    syncDfmVisuals();
}

void TubeFrameController::clearScanDfmState()
{
    if (hasActiveTool() && activeCommandId() == QLatin1String("tube.dfm_check")) {
        cancelActiveTool();
    }
    if (m_session) {
        m_session->dfmMarkers.clear();
        m_session->lastDfmStatusText.clear();
        m_session->lastDfmSeverity = TubeCAD::App::DiagnosticSeverity::Info;
    }
    syncDfmVisuals();
}

bool TubeFrameController::activateTool(const QString& commandId)
{
    if (!m_coordinator) return false;
    if (m_beforeActivateHook) m_beforeActivateHook();
    m_lastDiagnosticMessage.clear();
    return m_coordinator->activateTool(commandId);
}

bool TubeFrameController::hasActiveTool() const { return m_coordinator && m_coordinator->activeTool() != nullptr; }
QString TubeFrameController::activeCommandId() const { return m_coordinator ? m_coordinator->activeCommandId() : QString(); }

void TubeFrameController::cancelActiveTool()
{
    if (!hasActiveTool()) return;
    m_coordinator->handleEscape();
    restoreTemporaryPicking();
    if (m_overlay) m_overlay->clearGhostPreview();
    if (m_session) m_session->clearViolationHighlights();
    syncDfmVisuals();
    hideOwnedCard();
    emit statusMessage(tr("Tube Frame command cancelled"));
}

bool TubeFrameController::commitActiveTool()
{
    if (!hasActiveTool() || !m_session) return false;
    const auto desc = m_coordinator->activeDescriptor();
    const QString cmdId = desc.has_value() ? desc->id : QString();
    const QString label = desc.has_value() ? desc->label : QStringLiteral("Tube Frame");
    const bool wasEmpty = m_session->assembly.members().empty();

    m_lastDiagnosticMessage.clear();
    if (!m_coordinator->requestCommit()) {
        if (!m_lastDiagnosticMessage.isEmpty()) emit statusMessage(tr("%1: %2").arg(label, m_lastDiagnosticMessage));
        return false;
    }

    restoreTemporaryPicking();
    if (m_overlay) m_overlay->clearGhostPreview();
    hideOwnedCard();
    if (wasEmpty && !m_session->assembly.members().empty() && m_vtkWidget) {
        m_vtkWidget->setViewIsometric();
        m_vtkWidget->resetCamera();
    }
    if (cmdId == QLatin1String("tube.dfm_check") && !m_session->lastDfmStatusText.isEmpty()) {
        if (auto* browser = m_fusionShell ? m_fusionShell->sceneBrowser() : nullptr) {
            browser->setDfmStatusText(m_session->lastDfmStatusText, m_session->lastDfmSeverity);
        }
        emit statusMessage(m_session->lastDfmStatusText);
    } else if (cmdId == QLatin1String("tube.auto_notch_all") && !m_session->lastAutoNotchSummary.isEmpty()) {
        emit statusMessage(m_session->lastAutoNotchSummary);
    } else if ((cmdId == QLatin1String("tube.corner_gusset") || cmdId == QLatin1String("tube.mirror_tube") ||
                cmdId == QLatin1String("tube.welding_jig") || cmdId == QLatin1String("tube.end_cap")) &&
               !m_session->lastFabSummary.isEmpty()) {
        emit statusMessage(m_session->lastFabSummary);
    } else {
        const int n = static_cast<int>(m_session->assembly.members().size());
        emit statusMessage(tr("%1 applied (%2 tube %3 in frame)").arg(label).arg(n).arg(n == 1 ? tr("member") : tr("members")));
    }
    return true;
}

void TubeFrameController::clearSession()
{
    cancelActiveTool();
    m_hiddenMemberIds.clear();
    if (m_session) {
        m_session->assembly.clear();
        m_session->clearViolationHighlights();
        m_session->dfmMarkers.clear();
        m_session->weldingJigPreviewShape = TopoDS_Shape();
        m_session->lastAutoNotchSummary.clear();
        m_session->lastFabSummary.clear();
        m_session->lastDfmStatusText.clear();
        m_session->lastDfmSeverity = TubeCAD::App::DiagnosticSeverity::Info;
    }
    if (m_overlay) m_overlay->clear();
    if (m_dfmOverlay) m_dfmOverlay->clear();
    if (auto* browser = m_fusionShell ? m_fusionShell->sceneBrowser() : nullptr) {
        for (const QString& id : m_browserItemIds) browser->removeItem(id);
        browser->setDfmStatusText(QStringLiteral("DFM: Ready"), TubeCAD::App::DiagnosticSeverity::Info);
    }
    m_browserItemIds.clear();
}

std::vector<int> TubeFrameController::hiddenMemberIds() const
{
    return std::vector<int>(m_hiddenMemberIds.begin(), m_hiddenMemberIds.end());
}

void TubeFrameController::restoreAssemblyState(
    TubeCAD::TubeCore::TubeFrameAssembly assembly, const std::vector<int>& hiddenIds)
{
    clearSession();
    for (int id : hiddenIds) m_hiddenMemberIds.insert(id);
    if (m_session) {
        m_session->assembly = std::move(assembly);
    }
    refreshAssemblyViews();
}

void TubeFrameController::registerTubeTools()
{
    TubeCAD::AppShell::registerTubeFrameTools(m_registry, m_session);
}

void TubeFrameController::wireSignals()
{
    if (m_coordinator) {
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::activeToolChanged, this, &TubeFrameController::onActiveToolChanged);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::validationChanged, this, &TubeFrameController::onValidationChanged);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::viewportRefreshRequested, this, &TubeFrameController::syncHighlights);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::promptChanged, this, [this](const QString& p) { if (!p.isEmpty()) emit statusMessage(p); });
    }
    if (m_vtkWidget) {
        connect(m_vtkWidget.data(), &VTKViewerWidget::viewportRayPicked, this, &TubeFrameController::onViewportRayPicked);
        connect(m_vtkWidget.data(), &VTKViewerWidget::pointPicked, this, &TubeFrameController::onPointPicked);
    }
    if (m_undoStack) {
        connect(m_undoStack.data(), &QUndoStack::indexChanged, this, &TubeFrameController::onUndoStackIndexChanged);
    }
    if (m_fusionShell) {
        if (auto* browser = m_fusionShell->sceneBrowser()) {
            connect(browser, &TubeCAD::UI::SceneBrowserPanel::itemVisibilityToggled, this, &TubeFrameController::onBrowserVisibilityToggled);
        }
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged, this, &TubeFrameController::onCardPropertyChanged);
            connect(card, &TubeCAD::UI::FloatingCommandCard::commitRequested, this, [this]() { if (hasActiveTool()) commitActiveTool(); });
            connect(card, &TubeCAD::UI::FloatingCommandCard::cancelRequested, this, [this]() { if (hasActiveTool()) cancelActiveTool(); });
        }
    }
}

void TubeFrameController::restoreTemporaryPicking()
{
    if (m_tempPickingActive && m_vtkWidget) {
        m_vtkWidget->setRawRayPickMode(false);
        m_vtkWidget->setPickingEnabled(m_pickingBeforeTool);
    }
    m_tempPickingActive = false;
}

void TubeFrameController::hideOwnedCard()
{
    if (!m_fusionShell) return;
    auto* card = m_fusionShell->floatingCommandCard();
    if (!card || card->commandId().isEmpty() || m_registry.hasCommand(card->commandId())) m_fusionShell->hideFloatingCommandCard();
}

TubeCAD::App::PropertyValue TubeFrameController::variantToPropertyValue(const QVariant& value)
{
    switch (value.typeId()) {
    case QMetaType::Bool: return value.toBool();
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: return value.toInt();
    case QMetaType::Double: case QMetaType::Float: return value.toDouble();
    default: return value.toString();
    }
}

void TubeFrameController::onActiveToolChanged(const QString& commandId)
{
    auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
    if (!card) return;
    if (commandId.isEmpty() || !m_coordinator || !m_coordinator->activeTool()) {
        restoreTemporaryPicking();
        if (m_overlay) m_overlay->clearGhostPreview();
        syncHighlights(); syncDfmVisuals(); hideOwnedCard(); return;
    }
    const auto desc = m_coordinator->activeDescriptor();
    auto* tool = m_coordinator->activeTool();
    if (!desc.has_value() || !tool) { hideOwnedCard(); return; }

    card->bindSchema(*desc, tool->propertySchema());
    card->setValidationSummary(tool->validate());
    syncLiveMetricBanner(); syncHighlights(); syncDfmVisuals(); syncGhostPreview();
    m_fusionShell->showFloatingCommandCard();

    const bool needsPointPick =
        (commandId == QLatin1String("tube.bent_tube") || commandId == QLatin1String("tube.cut_weld"));
    const bool needsRayPick = isTubeRayPickTool(commandId);
    if (m_vtkWidget && (needsRayPick || needsPointPick)) {
        if (!m_tempPickingActive) {
            m_pickingBeforeTool = m_vtkWidget->isPickingEnabled();
            m_tempPickingActive = true;
            m_vtkWidget->setPickingEnabled(true);
        }
        // Stage B-4: keep Smart Snap active and use raw ray picking for 6-tier multi-domain snapping!
        m_vtkWidget->setRawRayPickMode(true);
    } else {
        restoreTemporaryPicking();
    }
}

void TubeFrameController::onValidationChanged(const TubeCAD::App::ValidationSummary& summary)
{
    if (!hasActiveTool()) return;
    m_lastDiagnosticMessage.clear();
    for (const auto& d : summary.diagnostics) {
        if (d.severity == TubeCAD::App::DiagnosticSeverity::Error || m_lastDiagnosticMessage.isEmpty()) m_lastDiagnosticMessage = d.message;
    }
    if (auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr) {
        card->setValidationSummary(summary);
        syncLiveMetricBanner();
        if (card->isVisible()) m_fusionShell->showFloatingCommandCard();
    }
}

void TubeFrameController::onCardPropertyChanged(const QString& key, const QVariant& value)
{
    if (!hasActiveTool()) return;
    const QString cmd = activeCommandId();
    m_coordinator->handlePropertyChanged(key, variantToPropertyValue(value));
    if (TubeCAD::AppShell::needsTubeSchemaRebind(cmd, key)) {
        rebindActiveToolCard();
        return;
    }
    if (key == QLatin1String("dieId") || key == QLatin1String("presetOrPoints")) syncCardProperties();
    syncLiveMetricBanner(); syncHighlights(); syncDfmVisuals(); syncGhostPreview();
}

void TubeFrameController::onViewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz)
{
    if (!hasActiveTool() || !m_session) return;
    const QString cmd = activeCommandId();
    const Eigen::Vector3d rayO(ox, oy, oz), rayD(dx, dy, dz);
    if (!rayO.allFinite() || !rayD.allFinite() || rayD.norm() <= 1e-9) return;
    const Eigen::Vector3d unitD = rayD.normalized();

    if (cmd == QLatin1String("tube.bent_tube") || cmd == QLatin1String("tube.cut_weld")) {
        auto* cwTool = dynamic_cast<TubeCAD::App::CutWeldTubeTool*>(m_coordinator->activeTool());
        const bool chainMode = cwTool && cwTool->isSketchChainMode();
        const auto snap = TubeCAD::AppShell::resolveSmartTubeSnapPoint(
            rayO, unitD, m_session.get(), m_partDocument.data(), m_hiddenMemberIds, chainMode);
        if (!snap.valid) return;
        m_coordinator->handleEntityPicked(
            {0U, snap.pickedSketchId, -1, snap.pointWorld.x(), snap.pointWorld.y(), snap.pointWorld.z(), snap.snapSourceLabel});
        syncCardProperties(); syncLiveMetricBanner(); syncHighlights(); syncGhostPreview();
        return;
    }

    if (!isTubeRayPickTool(cmd)) return;
    Eigen::Vector3d bestPt = Eigen::Vector3d::Zero();
    QString bestName;
    const int bestMemberId = TubeCAD::AppShell::raycastTubeAssemblyMember(
        m_session.get(), m_hiddenMemberIds, rayO, unitD, bestPt, bestName);
    if (bestMemberId <= 0) return;
    m_coordinator->handleEntityPicked({0U, bestMemberId, -1, bestPt.x(), bestPt.y(), bestPt.z(), bestName});
    syncCardProperties(); syncLiveMetricBanner(); syncDfmVisuals(); syncGhostPreview();
}

void TubeFrameController::pickTubeMemberById(int memberId)
{
    if (!hasActiveTool() || !m_session || memberId <= 0) return;
    // F6 Guard: never inject sidebar member pre-selection as (0,0,0) into BentTubeTool or CutWeldTubeTool!
    if (!TubeCAD::AppShell::shouldAcceptTubeMemberPick(activeCommandId())) return;
    const auto* m = m_session->assembly.member(memberId);
    if (!m) return;
    m_coordinator->handleEntityPicked({0U, memberId, -1, 0.0, 0.0, 0.0, m->name()});
    syncCardProperties(); syncLiveMetricBanner(); syncDfmVisuals(); syncGhostPreview();
}

void TubeFrameController::rebindActiveToolCard()
{
    if (!hasActiveTool() || !m_coordinator) return;
    auto* tool = m_coordinator->activeTool();
    const auto desc = m_coordinator->activeDescriptor();
    auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
    if (!tool || !desc.has_value() || !card) return;
    card->bindSchema(*desc, tool->propertySchema());
    card->setValidationSummary(tool->validate());
    syncLiveMetricBanner(); syncHighlights(); syncDfmVisuals(); syncGhostPreview();
    m_fusionShell->showFloatingCommandCard();
}

void TubeFrameController::syncGhostPreview()
{
    if (!m_overlay) return;
    auto* tool = m_coordinator ? m_coordinator->activeTool() : nullptr;
    const auto* metrics = tool ? dynamic_cast<const TubeCAD::App::ITubeToolMetrics*>(tool) : nullptr;
    if (!metrics) { m_overlay->clearGhostPreview(); return; }
    TubeCAD::App::TubeGhostPreviewData ghost;
    if (metrics->buildGhostPreview(ghost)) m_overlay->setGhostPreview(ghost);
    else m_overlay->clearGhostPreview();
}

bool TubeFrameController::deleteTubeMemberUndoable(int memberId)
{
    return TubeCAD::AppShell::deleteTubeMemberUndoableOp(m_session, m_undoStack.data(), memberId);
}

void TubeFrameController::onPointPicked(double x, double y, double z)
{
    if (!hasActiveTool()) return;
    const QString cmd = activeCommandId();
    if (cmd != QLatin1String("tube.bent_tube") && cmd != QLatin1String("tube.cut_weld")) return;
    m_coordinator->handleEntityPicked({0U, -1, -1, x, y, z, QString()});
    syncCardProperties(); syncLiveMetricBanner(); syncHighlights(); syncGhostPreview();
}

void TubeFrameController::onBrowserVisibilityToggled(const QString& itemId, bool visible)
{
    if (!itemId.startsWith(QLatin1String("tubeframe_"))) return;
    bool ok = false;
    const int memberId = itemId.mid(10).toInt(&ok);
    if (!ok) return;
    if (visible) m_hiddenMemberIds.erase(memberId); else m_hiddenMemberIds.insert(memberId);
    if (m_overlay && m_session) m_overlay->syncAssembly(m_session->assembly, m_hiddenMemberIds);
}

void TubeFrameController::onUndoStackIndexChanged()
{
    if (!hasActiveTool() || !m_coordinator) return;
    if (m_coordinator->state() == TubeCAD::App::InteractionState::Committing) return;
    if (!isAssemblyDependentTool(activeCommandId())) return;
    auto* tool = m_coordinator->activeTool();
    const auto desc = m_coordinator->activeDescriptor();
    auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
    if (!tool || !desc.has_value() || !card) return;
    if (auto* metrics = dynamic_cast<TubeCAD::App::ITubeToolMetrics*>(tool)) {
        metrics->refreshFromAssembly();
    }
    card->bindSchema(*desc, tool->propertySchema());
    m_coordinator->refreshActiveToolState();
    syncLiveMetricBanner();
    syncDfmVisuals();
    if (card->isVisible()) m_fusionShell->showFloatingCommandCard();
}

void TubeFrameController::syncLiveMetricBanner()
{
    auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
    auto* tool = m_coordinator ? m_coordinator->activeTool() : nullptr;
    if (const auto* metrics = (card && tool) ? dynamic_cast<const TubeCAD::App::ITubeToolMetrics*>(tool) : nullptr) {
        card->setLiveMetric(QStringLiteral("status"), metrics->liveMetricText(), metrics->liveMetricSeverity());
    }
}

void TubeFrameController::syncCardProperties()
{
    auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
    const auto* metrics = (m_coordinator && card) ? dynamic_cast<const TubeCAD::App::ITubeToolMetrics*>(m_coordinator->activeTool()) : nullptr;
    if (!metrics) return;
    for (const auto& [key, propVal] : metrics->syncedCardProperties()) {
        std::visit([card, &key](const auto& v) {
            if constexpr (!std::is_same_v<std::decay_t<decltype(v)>, std::vector<TubeCAD::App::PickHit>>) {
                card->syncPropertyValue(key, QVariant::fromValue(v));
            }
        }, propVal);
    }
}

void TubeFrameController::syncHighlights()
{
    if (m_overlay && m_session) m_overlay->syncViolationHighlights(m_session->violationHighlights);
}

void TubeFrameController::syncDfmVisuals()
{
    if (!m_session) return;
    if (m_dfmOverlay) m_dfmOverlay->sync(m_session->dfmMarkers, m_session->weldingJigPreviewShape);
    syncDfmStatusBadge();
}

void TubeFrameController::syncDfmStatusBadge()
{
    if (!m_session) return;
    auto* browser = m_fusionShell ? m_fusionShell->sceneBrowser() : nullptr;
    if (!browser) return;
    if (!m_session->lastDfmStatusText.isEmpty()) {
        browser->setDfmStatusText(m_session->lastDfmStatusText, m_session->lastDfmSeverity);
        return;
    }
    for (const auto& m : m_session->assembly.members()) {
        if (m.kind == TubeCAD::TubeCore::TubeMemberKind::BentTube && m.bentValidation.hasClampViolation) {
            browser->setDfmStatusText(QStringLiteral("DFM: Min Clamp Violation"), TubeCAD::App::DiagnosticSeverity::Warning);
            return;
        }
    }
    if (!m_session->assembly.members().empty()) {
        browser->setDfmStatusText(QStringLiteral("DFM: Tube Frame OK (%1)").arg(static_cast<int>(m_session->assembly.members().size())),
                                  TubeCAD::App::DiagnosticSeverity::Info);
    } else {
        browser->setDfmStatusText(QStringLiteral("DFM: Ready"), TubeCAD::App::DiagnosticSeverity::Info);
    }
}

void TubeFrameController::refreshAssemblyViews()
{
    if (!m_session) return;
    if (m_overlay) {
        m_overlay->syncAssembly(m_session->assembly, m_hiddenMemberIds);
        m_overlay->syncViolationHighlights(m_session->violationHighlights);
    }
    if (auto* browser = m_fusionShell ? m_fusionShell->sceneBrowser() : nullptr) {
        using Cat = TubeCAD::UI::SceneBrowserPanel::Category;
        for (const QString& oldId : m_browserItemIds) browser->removeItem(oldId);
        m_browserItemIds.clear();
        for (const auto& m : m_session->assembly.members()) {
            const QString itemId = QStringLiteral("tubeframe_%1").arg(m.id);
            const QString label = TubeCAD::AppShell::formatCompactTubeSidebarLabel(m);
            browser->addItem(Cat::RollCageTubes, itemId, label, !m_hiddenMemberIds.count(m.id), false);
            m_browserItemIds.push_back(itemId);
        }
    }
    syncDfmStatusBadge();
    emit assemblyUpdated();
}
#else
TubeFrameController::TubeFrameController(FusionShellController* f, VTKViewerWidget* v, QUndoStack* u, QObject* p)
    : QObject(p), m_fusionShell(f), m_vtkWidget(v), m_undoStack(u) {}
TubeFrameController::~TubeFrameController() = default;
void TubeFrameController::setPartDocument(TubeCAD::Model::PartDocument* d) { m_partDocument = d; }
void TubeFrameController::onScanBvhReady() {} void TubeFrameController::clearScanDfmState() {}
bool TubeFrameController::activateTool(const QString&) { return false; }
bool TubeFrameController::hasActiveTool() const { return false; }
QString TubeFrameController::activeCommandId() const { return {}; }
void TubeFrameController::cancelActiveTool() {} bool TubeFrameController::commitActiveTool() { return false; }
void TubeFrameController::clearSession() {} std::vector<int> TubeFrameController::hiddenMemberIds() const { return {}; }
#ifdef TUBECAD_NEW_MODEL
void TubeFrameController::restoreAssemblyState(TubeCAD::TubeCore::TubeFrameAssembly, const std::vector<int>&) {}
#endif
void TubeFrameController::pickTubeMemberById(int) {} void TubeFrameController::rebindActiveToolCard() {}
void TubeFrameController::syncGhostPreview() {} bool TubeFrameController::deleteTubeMemberUndoable(int) { return false; }
void TubeFrameController::registerTubeTools() {} void TubeFrameController::wireSignals() {}
void TubeFrameController::syncLiveMetricBanner() {} void TubeFrameController::syncCardProperties() {}
void TubeFrameController::syncHighlights() {} void TubeFrameController::syncDfmVisuals() {}
void TubeFrameController::syncDfmStatusBadge() {} void TubeFrameController::refreshAssemblyViews() {}
void TubeFrameController::restoreTemporaryPicking() {} void TubeFrameController::hideOwnedCard() {}
#endif
