// src/app/SheetMetalController.cpp
#include "SheetMetalController.h"

#include "FusionShellController.h"
#include "SheetMetalPullMiniBar.h"
#include "SheetMetalTriViewController.h"
#include "viewer/SheetMetalOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <QFileDialog>
#include <QMetaType>
#include <QUndoStack>

#include <cmath>
#include <utility>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/SheetMetalCore/BendMath.h>
#include <TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h>
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <sheetmetal/SheetBaseAndRulesTools.h>
#include <sheetmetal/SheetCornerAndCutTools.h>
#include <sheetmetal/SheetFlangeAndBendTools.h>
#include <sheetmetal/SheetTabSlotAndUnfoldTools.h>

namespace TubeCAD::AppShell {

SheetMetalController::SheetMetalController(
    FusionShellController* fusionShell,
    VTKViewerWidget* vtkWidget,
    QUndoStack* undoStack,
    QObject* parent)
    : QObject(parent)
    , m_fusionShell(fusionShell)
    , m_vtkWidget(vtkWidget)
    , m_undoStack(undoStack)
{
    m_session = std::make_shared<TubeCAD::App::SheetToolSession>();
    if (m_vtkWidget && m_vtkWidget->getRenderer()) {
        m_overlay = std::make_unique<SheetMetalOverlay>(m_vtkWidget->getRenderer(), this);
    }
    if (m_vtkWidget) {
        m_pullMiniBar = new SheetMetalPullMiniBar(m_vtkWidget);
        connect(m_pullMiniBar, &SheetMetalPullMiniBar::pullFlangeRequested, this, [this]() { activateTool(QStringLiteral("sheet.edge_flange")); });
        connect(m_pullMiniBar, &SheetMetalPullMiniBar::addHemRequested, this, [this]() { activateTool(QStringLiteral("sheet.hem")); });
        connect(m_pullMiniBar, &SheetMetalPullMiniBar::breakCornerRequested, this, [this]() { activateTool(QStringLiteral("sheet.break_corner")); });
        connect(m_pullMiniBar, &SheetMetalPullMiniBar::flipDirectionRequested, this, [this]() {
            toggleFlattenPreview(!m_session->flattenPreviewActive);
        });
    }

    const QPointer<SheetMetalController> self(this);
    m_session->onAssemblyChanged = [self]() { if (self) self->refreshAssemblyViews(); };
    m_session->onPreviewRefreshRequested = [self]() { if (self) self->syncGhostPreview(); };
    m_session->requestSavePathCallback = [self](const QString& suggested, const QString& filter) -> QString {
        QWidget* win = (self && self->m_vtkWidget) ? self->m_vtkWidget->window() : nullptr;
        return QFileDialog::getSaveFileName(win, QObject::tr("Export Sheet Metal File"), suggested, filter);
    };
    m_session->requestOpenPathCallback = [self](const QString& title, const QString& filter) -> QString {
        QWidget* win = (self && self->m_vtkWidget) ? self->m_vtkWidget->window() : nullptr;
        return QFileDialog::getOpenFileName(win, title, QString(), filter);
    };

    registerSheetTools();
    m_coordinator = std::make_unique<TubeCAD::App::InteractionCoordinator>(m_registry, m_undoStack.data(), this);
    wireSignals();
}

SheetMetalController::~SheetMetalController()
{
    if (m_session) {
        m_session->onAssemblyChanged = nullptr;
        m_session->onPreviewRefreshRequested = nullptr;
        m_session->requestSavePathCallback = nullptr;
        m_session->requestOpenPathCallback = nullptr;
    }
    m_overlay.reset();
    if (m_fusionShell) {
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            const bool owns = m_registry.hasCommand(card->commandId());
            card->disconnect(this);
            if (owns) m_fusionShell->hideFloatingCommandCard();
        }
    }
    if (m_coordinator) { m_coordinator->disconnect(this); m_coordinator.reset(); }
    m_session.reset();
}

void SheetMetalController::setPartDocument(TubeCAD::Model::PartDocument* partDocument)
{
    m_partDocument = partDocument;
    if (m_session) m_session->partDocument = partDocument;
}

void SheetMetalController::setTubeAssembly(TubeCAD::TubeCore::TubeFrameAssembly* tubeAssembly)
{
    if (m_session) m_session->tubeAssembly = tubeAssembly;
}

void SheetMetalController::setScanSessionState(std::shared_ptr<TubeCAD::App::ScanSessionState> scanState)
{
    if (m_session) m_session->scanState = std::move(scanState);
}

void SheetMetalController::setSidebar(TubeCAD::UI::DualZoneSidebarPanel* sidebar)
{
    m_sidebar = sidebar;
    if (m_sidebar) {
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::entityVisibilityToggled,
                this, [this](const QString& id, bool visible) {
            if (!id.startsWith(QLatin1String("sheet_part_"))) return;
            const int pid = id.mid(11).toInt();
            if (visible) m_hiddenPartIds.erase(pid);
            else m_hiddenPartIds.insert(pid);
            refreshAssemblyViews();
        });
        connect(m_sidebar, &TubeCAD::UI::DualZoneSidebarPanel::historyItemDoubleClicked,
                this, [this](const QString& id) {
            if (id == QLatin1String("sheet_root_rules")) activateTool(QStringLiteral("sheet.shop_rules"));
            else if (id == QLatin1String("sheet_flat_pattern")) {
                if (m_triViewCtrl) m_triViewCtrl->toggleTriView(!m_triViewCtrl->isTriViewVisible());
                else toggleFlattenPreview(!m_session->flattenPreviewActive);
            }
        });
    }
}

void SheetMetalController::setStatusBar(TubeCAD::UI::EngineeringStatusBarV2* statusBar) { m_statusBar = statusBar; }

void SheetMetalController::setTriViewController(SheetMetalTriViewController* triViewCtrl)
{
    m_triViewCtrl = triViewCtrl;
}

SheetMetalTriViewController* SheetMetalController::triViewController() const noexcept
{
    return m_triViewCtrl.data();
}

void SheetMetalController::setDarkTheme(bool dark)
{
    if (m_pullMiniBar) m_pullMiniBar->setDarkTheme(dark);
    if (m_triViewCtrl) m_triViewCtrl->setDarkTheme(dark);
}

void SheetMetalController::setPullMiniBarEnabled(bool enabled)
{
    if (m_pullMiniBar) m_pullMiniBar->setEnabledByPreference(enabled);
}

bool SheetMetalController::isPullMiniBarEnabled() const
{
    return m_pullMiniBar && m_pullMiniBar->isEnabledByPreference();
}

void SheetMetalController::registerSheetTools()
{
    auto reg = [this](TubeCAD::App::ToolFactory factory) {
        auto probe = factory();
        m_registry.registerTool(probe->descriptor(), std::move(factory));
    };

    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetBaseFlangeTool>(s); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetShopRulesTool>(s); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetEdgeFlangeTool>(s); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetMiterFlangeTool>(s); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetHemTool>(s, TubeCAD::SheetMetalCore::HemType::Open, QStringLiteral("sheet.hem")); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetHemTool>(s, TubeCAD::SheetMetalCore::HemType::TearDrop, QStringLiteral("sheet.hem_teardrop")); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetHemTool>(s, TubeCAD::SheetMetalCore::HemType::Rolled, QStringLiteral("sheet.hem_rolled")); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetJogAndSketchedBendTool>(s, TubeCAD::App::SheetJogAndSketchedBendTool::Mode::Jog); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetJogAndSketchedBendTool>(s, TubeCAD::App::SheetJogAndSketchedBendTool::Mode::SketchedBend); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetCornerOpTool>(s, TubeCAD::App::SheetCornerOpTool::Variant::ClosedCorner); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetCornerOpTool>(s, TubeCAD::App::SheetCornerOpTool::Variant::WeldedCorner); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetCornerOpTool>(s, TubeCAD::App::SheetCornerOpTool::Variant::BreakCorner); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetCornerOpTool>(s, TubeCAD::App::SheetCornerOpTool::Variant::CornerRelief); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetCutEtchNotchTool>(s, TubeCAD::App::SheetCutEtchNotchTool::Variant::NormalCut); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetCutEtchNotchTool>(s, TubeCAD::App::SheetCutEtchNotchTool::Variant::BendNotch); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetCutEtchNotchTool>(s, TubeCAD::App::SheetCutEtchNotchTool::Variant::LaserEtch); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetCutEtchNotchTool>(s, TubeCAD::App::SheetCutEtchNotchTool::Variant::UnfoldFold); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetTabAndSlotTool>(s); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetStepUnfoldTool>(s, TubeCAD::App::SheetStepUnfoldTool::Variant::ConvertSolid); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetStepUnfoldTool>(s, TubeCAD::App::SheetStepUnfoldTool::Variant::RecognizeStep); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetStepUnfoldTool>(s, TubeCAD::App::SheetStepUnfoldTool::Variant::RipInsertBends); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetEvaluateAndExportTool>(s, TubeCAD::App::SheetEvaluateAndExportTool::Variant::PressBrakeDfm); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetEvaluateAndExportTool>(s, TubeCAD::App::SheetEvaluateAndExportTool::Variant::DxfPackExport); });
    reg([s = m_session]() { return std::make_unique<TubeCAD::App::SheetEvaluateAndExportTool>(s, TubeCAD::App::SheetEvaluateAndExportTool::Variant::FoldSimulation); });
}

void SheetMetalController::wireSignals()
{
    connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::activeToolChanged,
            this, &SheetMetalController::onActiveToolChanged);
    connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::promptChanged,
            this, [this](const QString& text) {
        if (hasActiveTool() && !text.isEmpty()) {
            if (m_statusBar) m_statusBar->setPromptText(text, false);
            emit statusMessage(text);
        }
    });
    connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::validationChanged,
            this, &SheetMetalController::onValidationChanged);
    connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::viewportRefreshRequested,
            this, &SheetMetalController::syncGhostPreview);

    if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
        auto* card = m_fusionShell->floatingCommandCard();
        connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged,
                this, &SheetMetalController::onCardPropertyChanged);
        connect(card, &TubeCAD::UI::FloatingCommandCard::commitRequested, this, [this]() {
            if (hasActiveTool()) commitActiveTool();
        });
        connect(card, &TubeCAD::UI::FloatingCommandCard::cancelRequested, this, [this]() {
            if (hasActiveTool()) cancelActiveTool();
        });
    }
}

bool SheetMetalController::activateTool(const QString& commandId)
{
    if (!m_coordinator || !m_registry.hasCommand(commandId)) return false;
    if (m_beforeActivateHook) m_beforeActivateHook();
    if (m_pullMiniBar) m_pullMiniBar->hide();
    return m_coordinator->activateTool(commandId);
}

bool SheetMetalController::hasActiveTool() const { return m_coordinator && m_coordinator->activeTool() != nullptr; }
QString SheetMetalController::activeCommandId() const { return m_coordinator ? m_coordinator->activeCommandId() : QString(); }

void SheetMetalController::cancelActiveTool()
{
    if (!hasActiveTool()) return;
    const QString cmdId = activeCommandId();
    m_coordinator->handleEscape();
    if (m_overlay && !(m_triViewCtrl && m_triViewCtrl->isFoldSimVisible())) m_overlay->clearGhostPreview();
    if (m_fusionShell && !cmdId.isEmpty()) m_fusionShell->setRibbonActionChecked(cmdId, false);
    hideOwnedCard();
    if (m_triViewCtrl && m_triViewCtrl->isFoldSimVisible()) m_triViewCtrl->refreshAll();
    emit statusMessage(QStringLiteral("Sheet Metal command cancelled"));
}

bool SheetMetalController::commitActiveTool()
{
    if (!hasActiveTool()) return false;
    const QString cmdId = activeCommandId();
    const bool wasEmpty = m_session && m_session->assembly.parts().empty();
    if (!m_coordinator->requestCommit()) return false;
    if (m_overlay && !(m_triViewCtrl && m_triViewCtrl->isFoldSimVisible())) m_overlay->clearGhostPreview();
    if (m_fusionShell && !cmdId.isEmpty()) m_fusionShell->setRibbonActionChecked(cmdId, false);
    hideOwnedCard();
    refreshAssemblyViews();
    if (wasEmpty && m_session && !m_session->assembly.parts().empty() && m_vtkWidget) {
        m_vtkWidget->setViewIsometric();
        m_vtkWidget->resetCamera();
    }
    if (m_session && !m_session->lastStatusSummary.isEmpty()) {
        emit statusMessage(m_session->lastStatusSummary);
        m_session->lastStatusSummary.clear();
    } else {
        emit statusMessage(QStringLiteral("Sheet Metal committed: %1").arg(cmdId));
    }
    return true;
}

void SheetMetalController::toggleFlattenPreview(bool enabled)
{
    if (!m_session) return;
    m_session->flattenPreviewActive = enabled;
    if (auto* part = m_session->activePart()) {
        QString err;
        TubeCAD::SheetMetalCore::SheetCutEtchNotchOps::setNoBends(*part, enabled, &err);
    }
    if (m_fusionShell) m_fusionShell->setRibbonActionChecked(QStringLiteral("sheet.flatten_toggle"), enabled);
    refreshAssemblyViews();
    emit statusMessage(enabled ? QStringLiteral("Flat Pattern / No Bends preview ON")
                               : QStringLiteral("3D Folded Sheet-Metal view restored"));
}

void SheetMetalController::toggleTriViewPreview(bool enabled)
{
    if (m_triViewCtrl) {
        m_triViewCtrl->toggleTriView(enabled);
        return;
    }
    if (!m_session) return;
    m_session->triViewActive = enabled;
    m_session->flattenPreviewActive = enabled;
    if (m_fusionShell) m_fusionShell->setRibbonActionChecked(QStringLiteral("sheet.triview_toggle"), enabled);
    refreshAssemblyViews();
}

void SheetMetalController::handlePhase2RoadmapNotice(const QString& label)
{
    const QString msg = QStringLiteral("Planned Phase 2 Roadmap (DEC-SC-036): %1 is scheduled after Wave 3 Phase 1.").arg(label);
    if (m_statusBar) m_statusBar->setPromptText(msg, false);
    emit statusMessage(msg);
}

void SheetMetalController::onDomainTabActivated(bool isSheetMetalTab)
{
    if (!m_pullMiniBar || !m_vtkWidget) return;
    const bool overlayBusy = m_triViewCtrl && (m_triViewCtrl->isTriViewVisible() || m_triViewCtrl->isFoldSimVisible());
    if (isSheetMetalTab && !hasActiveTool() && !overlayBusy && m_session && m_session->activePart() != nullptr) {
        m_pullMiniBar->showNearViewportCenter(m_vtkWidget->rect());
    } else if (!isSheetMetalTab || overlayBusy) {
        m_pullMiniBar->hide();
    }
    syncStatusBarMetrics();
}

TubeCAD::App::PropertyValue SheetMetalController::variantToPropertyValue(const QVariant& value)
{
    const int tid = value.typeId();
    if (tid == QMetaType::Bool) return value.toBool();
    if (tid == QMetaType::Int || tid == QMetaType::LongLong) return value.toInt();
    if (tid == QMetaType::Double || tid == QMetaType::Float) return value.toDouble();
    return value.toString();
}

void SheetMetalController::onActiveToolChanged(const QString& commandId)
{
    if (commandId.isEmpty() || !m_coordinator || !m_coordinator->activeTool()) {
        if (m_overlay && !(m_triViewCtrl && m_triViewCtrl->isFoldSimVisible())) m_overlay->clearGhostPreview();
        return;
    }
    if (m_triViewCtrl) m_triViewCtrl->showDfmHud(false);
    if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
        auto* tool = m_coordinator->activeTool();
        m_fusionShell->floatingCommandCard()->bindSchema(tool->descriptor(), tool->propertySchema());
        m_fusionShell->showFloatingCommandCard();
        m_fusionShell->setRibbonActionChecked(commandId, true);
    }
    syncCardProperties();
    syncLiveMetricBanner();
    syncGhostPreview();
    if (m_session && m_session->assembly.parts().empty() && m_overlay && m_overlay->ghostActorCount() > 0 && m_vtkWidget) {
        m_vtkWidget->setViewIsometric();
        m_vtkWidget->resetCamera();
    }
}

void SheetMetalController::onValidationChanged(const TubeCAD::App::ValidationSummary& summary)
{
    if (!hasActiveTool() || !m_fusionShell || !m_fusionShell->floatingCommandCard()) return;
    m_fusionShell->floatingCommandCard()->setValidationSummary(summary);
    syncLiveMetricBanner();
    syncGhostPreview();
}

void SheetMetalController::onCardPropertyChanged(const QString& key, const QVariant& value)
{
    if (!hasActiveTool() || !m_coordinator) return;
    m_coordinator->handlePropertyChanged(key, variantToPropertyValue(value));
    syncCardProperties();
    syncLiveMetricBanner();
    syncGhostPreview();
}

void SheetMetalController::syncLiveMetricBanner()
{
    if (!hasActiveTool() || !m_fusionShell || !m_fusionShell->floatingCommandCard()) return;
    if (auto* m = dynamic_cast<TubeCAD::App::ISheetToolMetrics*>(m_coordinator->activeTool())) {
        m_fusionShell->floatingCommandCard()->setLiveMetric(QStringLiteral("status"), m->liveMetricText(), m->liveMetricSeverity());
    }
}

void SheetMetalController::syncCardProperties()
{
    if (!hasActiveTool() || !m_fusionShell || !m_fusionShell->floatingCommandCard()) return;
    auto* card = m_fusionShell->floatingCommandCard();
    if (auto* m = dynamic_cast<TubeCAD::App::ISheetToolMetrics*>(m_coordinator->activeTool())) {
        for (const auto& [k, v] : m->syncedCardProperties()) {
            if (const auto* d = std::get_if<double>(&v)) card->syncPropertyValue(k, *d);
            else if (const auto* i = std::get_if<int>(&v)) card->syncPropertyValue(k, *i);
            else if (const auto* b = std::get_if<bool>(&v)) card->syncPropertyValue(k, *b);
            else if (const auto* s = std::get_if<QString>(&v)) card->syncPropertyValue(k, *s);
        }
    }
}

void SheetMetalController::syncGhostPreview()
{
    if (!m_overlay) return;
    const bool keepFoldSim = m_triViewCtrl && m_triViewCtrl->isFoldSimVisible();
    if (!hasActiveTool() || !m_coordinator) {
        if (!keepFoldSim) m_overlay->clearGhostPreview();
        return;
    }
    if (auto* m = dynamic_cast<TubeCAD::App::ISheetToolMetrics*>(m_coordinator->activeTool())) {
        TubeCAD::App::SheetGhostPreviewData ghost;
        if (m->buildGhostPreview(ghost)) {
            m_overlay->setGhostPreview(ghost);
            return;
        }
    }
    if (!keepFoldSim) m_overlay->clearGhostPreview();
}

void SheetMetalController::hideOwnedCard()
{
    if (!m_fusionShell || !m_fusionShell->floatingCommandCard()) return;
    const QString cardCmd = m_fusionShell->floatingCommandCard()->commandId();
    if (cardCmd.isEmpty() || m_registry.hasCommand(cardCmd)) {
        m_fusionShell->hideFloatingCommandCard();
    }
    if (m_triViewCtrl && m_triViewCtrl->isTriViewVisible()) {
        m_triViewCtrl->showDfmHud(true);
    }
}

void SheetMetalController::appendSidebarHistoryEntries(std::vector<TubeCAD::UI::SidebarHistoryEntry>& outEntries) const
{
    if (!m_session || m_session->assembly.parts().empty()) return;
    const auto* part = m_session->activePart();
    if (!part) return;

    TubeCAD::UI::SidebarHistoryEntry root;
    root.id = QStringLiteral("sheet_root_rules");
    root.label = QStringLiteral("Sheet-Metal");
    root.iconName = QStringLiteral("sm_shop_rules");
    root.metricBadge = QStringLiteral("%1 %2mm").arg(part->activeRule.material.split(QLatin1Char(' ')).first()).arg(part->activeRule.thicknessMm, 0, 'f', 1);
    root.kindTag = QStringLiteral("sheet");
    outEntries.push_back(std::move(root));

    for (const auto& op : part->operations) {
        TubeCAD::UI::SidebarHistoryEntry fe;
        fe.id = QStringLiteral("sheet_op_%1").arg(op.id);
        fe.label = op.name.isEmpty() ? QStringLiteral("SheetOp%1").arg(op.id) : op.name;
        fe.iconName = (op.kind == TubeCAD::SheetMetalCore::SheetOpKind::BaseFlange) ? QStringLiteral("sm_base_flange")
                    : (op.kind == TubeCAD::SheetMetalCore::SheetOpKind::EdgeFlange) ? QStringLiteral("sm_edge_flange")
                    : (op.kind == TubeCAD::SheetMetalCore::SheetOpKind::Hem)        ? QStringLiteral("sm_hem")
                    : (op.kind == TubeCAD::SheetMetalCore::SheetOpKind::LaserEtch)  ? QStringLiteral("sm_laser_etch")
                                                                                    : QStringLiteral("sm_corners");
        fe.metricBadge = QStringLiteral("T%1 R%2").arg(part->activeRule.thicknessMm, 0, 'f', 1).arg(part->activeRule.insideRadiusMm, 0, 'f', 1);
        fe.kindTag = QStringLiteral("sheet");
        fe.suppressed = op.suppressed;
        outEntries.push_back(std::move(fe));
    }

    TubeCAD::UI::SidebarHistoryEntry flatNode;
    flatNode.id = QStringLiteral("sheet_flat_pattern");
    flatNode.label = (m_triViewCtrl && m_triViewCtrl->isTriViewVisible())
        ? QStringLiteral("Flat-Pattern1 (Live Sync)") : QStringLiteral("Flat-Pattern1");
    flatNode.iconName = QStringLiteral("sm_flatten");
    const bool flatActive = m_session->flattenPreviewActive || part->noBendsActive ||
                            (m_triViewCtrl && m_triViewCtrl->isTriViewVisible());
    flatNode.metricBadge = flatActive ? QStringLiteral("ACTIVE") : QStringLiteral("Suppressed");
    flatNode.kindTag = QStringLiteral("sheet");
    flatNode.suppressed = !flatActive;
    outEntries.push_back(std::move(flatNode));
}

void SheetMetalController::syncSidebarEntitiesAndDfm(TubeCAD::UI::DualZoneSidebarPanel* sidebar)
{
    if (!sidebar || !m_session) return;
    sidebar->clearEntityFolder(TubeCAD::UI::DualZoneSidebarPanel::EntityFolder::SheetMetalBodies);
    for (const auto& part : m_session->assembly.parts()) {
        const QString id = QStringLiteral("sheet_part_%1").arg(part.id);
        const QString label = QStringLiteral("%1 | %2x%3x%4")
            .arg(part.name)
            .arg(part.flatMetrics.developedLengthMm, 0, 'f', 1)
            .arg(part.flatMetrics.developedWidthMm, 0, 'f', 1)
            .arg(part.activeRule.thicknessMm, 0, 'f', 1);
        const QString badge = QStringLiteral("%1 Bends").arg(part.bendTree.size());
        const bool vis = (m_hiddenPartIds.count(part.id) == 0);
        const bool hasErr = (m_session->activePartId == part.id && m_session->lastDfmReport.hasBlockingError);
        sidebar->upsertEntity(TubeCAD::UI::DualZoneSidebarPanel::EntityFolder::SheetMetalBodies,
                              id, label, badge, vis, false, hasErr);
    }
    if (!m_session->assembly.parts().empty()) {
        if (m_session->lastDfmReport.allClear) {
            sidebar->setDfmStatus(QStringLiteral("DFM: Brake OK"), TubeCAD::App::DiagnosticSeverity::Info);
        } else {
            const int n = static_cast<int>(m_session->lastDfmReport.violations.size());
            const auto sev = m_session->lastDfmReport.hasBlockingError
                ? TubeCAD::App::DiagnosticSeverity::Error : TubeCAD::App::DiagnosticSeverity::Warning;
            sidebar->setDfmStatus(QStringLiteral("DFM: %1 Alert").arg(n), sev);
        }
    }
}

void SheetMetalController::syncStatusBarMetrics()
{
    if (!m_statusBar || !m_session) return;
    const auto* part = m_session->activePart();
    const auto& r = part ? part->activeRule : m_session->assembly.ruleCatalog().activeRule();
    if (part && part->flatMetrics.valid) {
        m_statusBar->setPromptText(
            QStringLiteral("Sheet Metal | %1 | T=%2mm R=%3mm K=%4 V%5 | Blank %6x%7 mm (%8 Bends)")
                .arg(part->name).arg(r.thicknessMm, 0, 'f', 1).arg(r.insideRadiusMm, 0, 'f', 1)
                .arg(r.kFactor, 0, 'f', 2).arg(static_cast<int>(std::llround(r.vDieWidthMm)))
                .arg(part->flatMetrics.developedLengthMm, 0, 'f', 1)
                .arg(part->flatMetrics.developedWidthMm, 0, 'f', 1)
                .arg(part->bendTree.size()),
            false);
    }
}

void SheetMetalController::restoreAssemblyState(const TubeCAD::SheetMetalCore::SheetMetalAssembly& assembly)
{
    if (!m_session) return;
    if (hasActiveTool()) cancelActiveTool();
    m_session->assembly = assembly;
    if (m_session->activePart() == nullptr) {
        m_session->activePartId = m_session->assembly.parts().empty() ? -1 : m_session->assembly.parts().back().id;
    }
    for (auto it = m_hiddenPartIds.begin(); it != m_hiddenPartIds.end();) {
        it = (m_session->assembly.findPartById(*it) == nullptr) ? m_hiddenPartIds.erase(it) : std::next(it);
    }
    refreshAssemblyViews();
}

void SheetMetalController::clearSession()
{
    if (!m_session) return;
    if (hasActiveTool()) cancelActiveTool();
    m_session->assembly.clear();
    m_session->activePartId = -1;
    m_session->flattenPreviewActive = false;
    m_session->foldSimActive = false;
    m_hiddenPartIds.clear();
    refreshAssemblyViews();
}

void SheetMetalController::refreshAssemblyViews()
{
    if (m_session) m_session->refreshMetricsAndDfm();
    if (m_overlay && m_session) {
        std::unordered_set<int> hidden = m_hiddenPartIds;
        if (m_session->foldSimActive && m_session->activePartId >= 0) {
            hidden.insert(m_session->activePartId);
        }
        m_overlay->syncAssembly(m_session->assembly, m_session->flattenPreviewActive, hidden);
    }
    syncSidebarEntitiesAndDfm(m_sidebar);
    syncStatusBarMetrics();
    emit assemblyUpdated();
}

} // namespace TubeCAD::AppShell
#endif
