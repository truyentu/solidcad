/**
 * @file ScanDatumController.cpp
 * @brief Wires Tab 2 STL Fit/Datum/Slice tools, real VTK Live Section overlay + Auto-Clip, and HUD controls
 */

#include "ScanDatumController.h"

#include "DatumBRepPickController.h"
#include "DatumConstructPickBridge.h"
#include "DatumSelectionCoordinator.h"
#include "FusionShellController.h"
#include "ScanPrepController.h"
#include "SketchSessionController.h"
#include "core/datum/DatumManager.h"
#include "ui/FeatureTreeWidget.h"
#include "viewer/DatumPointOverlay.h"
#include "viewer/LiveSectionOverlay.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <QMetaType>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
#include <utility>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <scan/ScanConstructPlaneTool.h>
#include <scan/ScanDatumPointLineTools.h>
#include <scan/ScanDatumTools.h>

#include <gp_Pnt.hxx>
#include <vtkCamera.h>
#include <vtkRenderer.h>

ScanDatumController::ScanDatumController(
    TubeCAD::Model::PartDocument* partDocument, DatumManager* datumManager,
    FusionShellController* fusionShell, VTKViewerWidget* vtkWidget,
    ReferencePlaneVisualizer* referencePlaneVisualizer, ScanPrepController* scanPrepController,
    QUndoStack* undoStack, QObject* parent)
    : QObject(parent), m_partDocument(partDocument), m_datumManager(datumManager)
    , m_fusionShell(fusionShell), m_vtkWidget(vtkWidget)
    , m_referencePlaneVisualizer(referencePlaneVisualizer), m_scanPrepController(scanPrepController)
    , m_undoStack(undoStack)
{
    m_state = (m_scanPrepController && m_scanPrepController->sessionState())
        ? m_scanPrepController->sessionState()
        : std::make_shared<TubeCAD::App::ScanSessionState>();
    if (!m_state->partDocument) m_state->partDocument = m_partDocument;

    if (m_vtkWidget) {
        m_liveSectionOverlay = std::make_unique<LiveSectionOverlay>(m_vtkWidget, this);
        m_datumPointOverlay = std::make_unique<DatumPointOverlay>(m_vtkWidget->getRenderer(), this);
        m_datumPointOverlay->setDatumManager(m_datumManager);
    }

    QPointer<ScanDatumController> self(this);
    m_state->onLiveSectionChanged = [self]() { if (self) self->syncLiveSectionOverlay(); };
    m_state->onDatumAxisAdded = [self](const QString& name, const Eigen::Vector3d& origin,
                                       const Eigen::Vector3d& dir, double radiusMm, const QString& kind) -> int {
        return (self && self->m_selectionCoordinator) ? self->m_selectionCoordinator->addDatumAxis(name, origin, dir, radiusMm, kind) : -1;
    };
    m_state->onDatumAxisRemoved = [self](int datumId) { if (self && self->m_selectionCoordinator) self->m_selectionCoordinator->removeDatumAxis(datumId); };
    m_state->onDatumPointAdded = [self](const QString& name, const Eigen::Vector3d& pos) -> int {
        return (self && self->m_selectionCoordinator) ? self->m_selectionCoordinator->addDatumPoint(name, pos) : -1;
    };
    m_state->onDatumPointRemoved = [self](int ptId) { if (self && self->m_selectionCoordinator) self->m_selectionCoordinator->removeDatumPoint(ptId); };
    m_state->onDatumDraftPreviewChanged = [self]() { if (self) self->syncDraftPreviewOverlay(); };

    auto prevPlaneCreated = m_state->onReferencePlaneCreated;
    m_state->onReferencePlaneCreated = [self, prevPlaneCreated](const QString& name, const TubeCAD::Geometry::Plane& pl) {
        if (prevPlaneCreated) prevPlaneCreated(name, pl);
        if (self && self->m_selectionCoordinator) {
            self->m_selectionCoordinator->appendDatumsToBrowser();
            QMetaObject::invokeMethod(self->m_selectionCoordinator.get(), [sc = self->m_selectionCoordinator.get(), name]() {
                if (sc) sc->selectPlaneByName(name);
            }, Qt::QueuedConnection);
        }
    };
    auto prevPlanesChanged = m_state->onReferencePlanesChanged;
    m_state->onReferencePlanesChanged = [self, prevPlanesChanged]() {
        if (prevPlanesChanged) prevPlanesChanged();
        if (self && self->m_selectionCoordinator) self->m_selectionCoordinator->appendDatumsToBrowser();
    };

    registerDatumTools();
    m_coordinator = std::make_unique<TubeCAD::App::InteractionCoordinator>(m_registry, m_undoStack.data(), this);
    wireSignals();
}

ScanDatumController::~ScanDatumController()
{
    restoreTemporaryPicking();
    if (m_state) {
        m_state->onLiveSectionChanged = nullptr; m_state->onDatumDraftPreviewChanged = nullptr;
        m_state->onDatumAxisAdded = nullptr; m_state->onDatumAxisRemoved = nullptr;
        m_state->onDatumPointAdded = nullptr; m_state->onDatumPointRemoved = nullptr;
    }
    if (m_fusionShell) {
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            const bool owns = card->commandId().isEmpty() || m_registry.hasCommand(card->commandId());
            card->disconnect(this); if (owns) m_fusionShell->hideFloatingCommandCard();
        }
    }
    m_selectionCoordinator.reset();
    if (m_coordinator) { m_coordinator->disconnect(this); m_coordinator.reset(); }
    if (m_datumPointOverlay) { m_datumPointOverlay->clearPoints(); m_datumPointOverlay.reset(); }
    if (m_liveSectionOverlay) { m_liveSectionOverlay->clear(); m_liveSectionOverlay.reset(); }
    m_state.reset();
}

bool ScanDatumController::activateTool(const QString& commandId)
{
    if (!m_coordinator) return false;
    if (m_beforeActivateHook) m_beforeActivateHook();
    m_lastDiagnosticMessage.clear();
    return m_coordinator->activateTool(commandId);
}

bool ScanDatumController::hasActiveTool() const { return m_coordinator && m_coordinator->activeTool() != nullptr; }
QString ScanDatumController::activeCommandId() const { return m_coordinator ? m_coordinator->activeCommandId() : QString(); }

void ScanDatumController::cancelActiveTool()
{
    if (!hasActiveTool()) return;
    m_coordinator->handleEscape(); restoreTemporaryPicking(); hideOwnedCard();
    emit statusMessage(tr("Datum tool cancelled"));
}

bool ScanDatumController::commitActiveTool()
{
    if (!hasActiveTool()) return false;
    const auto desc = m_coordinator->activeDescriptor();
    const QString cmdId = desc.has_value() ? desc->id : QString();
    const QString label = desc.has_value() ? desc->label : QStringLiteral("Datum tool");

    m_lastDiagnosticMessage.clear();
    if (!m_coordinator->requestCommit()) {
        if (!m_lastDiagnosticMessage.isEmpty()) emit statusMessage(tr("%1: %2").arg(label, m_lastDiagnosticMessage));
        return false;
    }
    restoreTemporaryPicking();
    hideOwnedCard();

    if (cmdId == QLatin1String("datum.live_slice") && m_state) {
        emit statusMessage(m_state->liveSection.active
            ? tr("Live Section active (%1 polylines)").arg(static_cast<qulonglong>(m_state->liveSection.polylinesWorld.size()))
            : tr("Live Section cleared"));
    } else if (cmdId == QLatin1String("datum.construct_plane")) {
        emit statusMessage(tr("Constructed reference plane added"));
    }
    return true;
}

static Eigen::Vector3d scanWorldCenter(const TubeCAD::App::ScanSessionState& st)
{
    const auto wb = TubeCAD::App::transformBoundsToWorld(st.rawMesh->bounds(), st.transform);
    if (!wb.valid) return Eigen::Vector3d::Zero();
    return {0.5 * (double(wb.min[0]) + double(wb.max[0])),
            0.5 * (double(wb.min[1]) + double(wb.max[1])),
            0.5 * (double(wb.min[2]) + double(wb.max[2]))};
}

void ScanDatumController::handleHudLiveSliceToggled(bool enabled)
{
    if (!m_state || !m_state->hasRawMesh()) {
        if (m_fusionShell && m_fusionShell->viewportHud()) m_fusionShell->viewportHud()->setLiveSliceEnabled(false);
        emit statusMessage(tr("Import an STL scan first to use Live Slice"));
        return;
    }
    if (enabled) {
        if (!m_state->bvh || m_state->bvh->empty()) {
            if (m_fusionShell && m_fusionShell->viewportHud()) m_fusionShell->viewportHud()->setLiveSliceEnabled(false);
            emit statusMessage(tr("Scan BVH is still building — wait a moment for Live Slice"));
            return;
        }
        if (!m_state->liveSection.active) {
            const bool keepAutoClip = m_fusionShell && m_fusionShell->viewportHud() && m_fusionShell->viewportHud()->isAutoClipEnabled();
            TubeCAD::App::sliceScanSessionWithPlane(*m_state, scanWorldCenter(*m_state), Eigen::Vector3d::UnitZ(), keepAutoClip);
        } else { syncLiveSectionOverlay(); }
        emit statusMessage(tr("Live Slice active: %1 polylines (%2 segs, %3 ms)")
            .arg(static_cast<qulonglong>(m_state->liveSection.polylinesWorld.size()))
            .arg(static_cast<qulonglong>(m_state->liveSection.segmentCount))
            .arg(m_state->liveSection.sliceTimeMs, 0, 'f', 1));
        return;
    }
    if (activeCommandId() == QLatin1String("datum.live_slice")) cancelActiveTool();
    m_state->liveSection = TubeCAD::App::LiveSectionState{};
    syncLiveSectionOverlay();
    emit statusMessage(tr("Live Slice disabled"));
}

void ScanDatumController::handleHudAutoClipToggled(bool enabled)
{
    if (!m_state || !m_state->hasRawMesh()) {
        if (m_fusionShell && m_fusionShell->viewportHud()) m_fusionShell->viewportHud()->setAutoClipEnabled(false);
        emit statusMessage(tr("Import an STL scan first to use Auto-Clip"));
        return;
    }
    if (enabled && (!m_state->bvh || m_state->bvh->empty())) {
        if (m_fusionShell && m_fusionShell->viewportHud()) m_fusionShell->viewportHud()->setAutoClipEnabled(false);
        emit statusMessage(tr("Scan BVH is still building — wait a moment for Auto-Clip"));
        return;
    }
    if (enabled && !m_state->liveSection.active) {
        TubeCAD::App::sliceScanSessionWithPlane(*m_state, scanWorldCenter(*m_state), Eigen::Vector3d::UnitZ(), true);
    } else {
        m_state->liveSection.autoClip = enabled && m_state->liveSection.active;
        syncLiveSectionOverlay();
    }
    if (activeCommandId() == QLatin1String("datum.live_slice")) {
        m_coordinator->handlePropertyChanged(QStringLiteral("auto_clip"), enabled);
        if (m_fusionShell && m_fusionShell->floatingCommandCard()) m_fusionShell->floatingCommandCard()->syncPropertyValue(QStringLiteral("auto_clip"), enabled);
        syncCardMetrics();
    }
    emit statusMessage(enabled ? tr("Auto-Clip active — hardware vtkPlane clipping foreground STL") : tr("Auto-Clip disabled"));
}

void ScanDatumController::clearDatumOverlay()
{
    if (hasActiveTool()) cancelActiveTool();
    if (m_state) m_state->liveSection = TubeCAD::App::LiveSectionState{};
    if (m_liveSectionOverlay) m_liveSectionOverlay->clear();
    if (m_fusionShell && m_fusionShell->viewportHud()) {
        m_fusionShell->viewportHud()->setLiveSliceEnabled(false);
        m_fusionShell->viewportHud()->setAutoClipEnabled(false);
    }
}

void ScanDatumController::clearSessionDatums()
{
    if (m_selectionCoordinator) m_selectionCoordinator->clearAllSelections();
    if (m_datumPointOverlay) m_datumPointOverlay->clearPoints();
    if (m_datumManager) m_datumManager->clearUserDatums();
}

void ScanDatumController::dismissPlaneContextUi() { if (m_selectionCoordinator) m_selectionCoordinator->clearAllSelections(); }
std::vector<TubeCAD::App::ExternalDatumPoint3D> ScanDatumController::externalDatumPoints() const { return DatumConstructPickBridge::collectExternalPoints(m_datumPointOverlay.get()); }
std::vector<TubeCAD::App::ExternalDatumAxis3D> ScanDatumController::externalDatumAxes() const { return DatumConstructPickBridge::collectExternalAxes(m_datumManager); }

void ScanDatumController::attachSelectionWorkbench(
    FeatureTreeWidget* featureTree, SketchSessionController* sketchSession,
    std::function<bool()> isWorkbenchToolActive, std::function<bool()> isSketchModeActive)
{
    DatumSelectionCoordinator::Deps deps;
    deps.partDocument = m_partDocument; deps.datumManager = m_datumManager;
    deps.fusionShell = m_fusionShell; deps.vtkWidget = m_vtkWidget;
    deps.referencePlaneVisualizer = m_referencePlaneVisualizer;
    deps.datumPointOverlay = m_datumPointOverlay.get();
    deps.featureTreeWidget = featureTree; deps.sketchSessionController = sketchSession;
    deps.isWorkbenchToolActive = std::move(isWorkbenchToolActive);
    deps.isSketchModeActive = std::move(isSketchModeActive);
    QPointer<ScanDatumController> self(this);
    deps.onDatumPointPickedForActiveTool = [self](const QString& name, const Eigen::Vector3d& pos) -> bool {
        if (!self || !self->hasActiveTool()) return false;
        const QString cmd = self->activeCommandId();
        if (cmd != QLatin1String("datum.point") && cmd != QLatin1String("datum.line_2pt") &&
            cmd != QLatin1String("datum.construct_plane") && cmd != QLatin1String("datum.fit_plane")) return false;
        self->injectPickedWorldPoint(pos, name); return true;
    };
    deps.onDatumPlanePickedForActiveTool = [self](int planeId, const QString& name) -> bool {
        if (!self || !DatumConstructPickBridge::tryConsumeTreePlanePick(self->m_coordinator.get(), self->activeCommandId(), planeId, name)) return false;
        self->syncCardProperties(); self->syncCardMetrics(); emit self->statusMessage(tr("Picked reference plane: %1").arg(name)); return true;
    };
    deps.onDatumAxisPickedForActiveTool = [self](const QString& name, const Eigen::Vector3d& p1, const Eigen::Vector3d& p2) -> bool {
        if (!self || !DatumConstructPickBridge::tryConsumeTreeAxisPick(self->m_coordinator.get(), self->activeCommandId(), name, p1, p2)) return false;
        self->syncCardProperties(); self->syncCardMetrics(); emit self->statusMessage(tr("Picked reference line/axis: %1").arg(name)); return true;
    };
    deps.onSliceStlOnPlaneRequested = [self](int planeId) {
        if (!self || !self->m_state) return;
        QString plName;
        const bool autoClip = self->m_fusionShell && self->m_fusionShell->viewportHud() && self->m_fusionShell->viewportHud()->isAutoClipEnabled();
        if (DatumConstructPickBridge::sliceStlByPlaneId(self->m_state.get(), self->m_partDocument, planeId, autoClip, plName)) {
            emit self->statusMessage(tr("Live Slice aligned to %1 (%2 polylines)").arg(plName).arg(qulonglong(self->m_state->liveSection.polylinesWorld.size())));
        } else { emit self->statusMessage(tr("Import an STL scan (and wait for BVH) before slicing")); }
    };
    m_selectionCoordinator = std::make_unique<DatumSelectionCoordinator>(std::move(deps), this);
    connect(m_selectionCoordinator.get(), &DatumSelectionCoordinator::statusMessage, this, &ScanDatumController::statusMessage);
}

void ScanDatumController::registerDatumTools()
{
    const auto st = m_state;
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::FitPlaneTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::FitCylinderTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::StudBoltTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SphereTargetTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::DatumPointTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::DatumLineTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::ConstructPlaneTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::LiveSectionTool>(st); });
}

void ScanDatumController::wireSignals()
{
    if (m_vtkWidget) connect(m_vtkWidget.data(), &VTKViewerWidget::viewportRayPicked, this, &ScanDatumController::onViewportRayPicked);
    if (m_coordinator) {
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::activeToolChanged, this, &ScanDatumController::onActiveToolChanged);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::validationChanged, this, &ScanDatumController::onValidationChanged);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::promptChanged, this, [this](const QString& p) { if (!p.isEmpty()) emit statusMessage(p); });
    }
    if (m_fusionShell) {
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged, this, &ScanDatumController::onCardPropertyChanged);
            connect(card, &TubeCAD::UI::FloatingCommandCard::commitRequested, this, [this]() { if (hasActiveTool()) commitActiveTool(); });
            connect(card, &TubeCAD::UI::FloatingCommandCard::cancelRequested, this, [this]() { if (hasActiveTool()) cancelActiveTool(); });
            connect(card, &TubeCAD::UI::FloatingCommandCard::pickSlotSelected, this, [this](int idx) {
                if (!hasActiveTool() || !m_coordinator) return;
                m_coordinator->setActivePickSlot(idx);
                if (auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr) {
                    card->setActivePickSlot(idx);
                }
            });
            connect(card, &TubeCAD::UI::FloatingCommandCard::selectionChipRemoved, this, [this](int slotIdx, int) {
                if (!hasActiveTool() || !m_coordinator) return;
                if (auto* cp = dynamic_cast<TubeCAD::App::ConstructPlaneTool*>(m_coordinator->activeTool())) {
                    cp->removeReferenceSlot(slotIdx);
                    m_coordinator->refreshActiveToolState();
                    syncCardMetrics();
                    emit statusMessage(tr("Cleared Reference %1").arg(slotIdx + 1));
                }
            });
        }
    }
}

void ScanDatumController::hideOwnedCard()
{
    if (!m_fusionShell) return;
    if (auto* card = m_fusionShell->floatingCommandCard();
        !card || card->commandId().isEmpty() || m_registry.hasCommand(card->commandId())) {
        m_fusionShell->hideFloatingCommandCard();
    }
}

void ScanDatumController::restoreTemporaryPicking()
{
    if (m_vtkWidget) m_vtkWidget->setRawRayPickMode(false);
    if (m_tempPickingActive && m_vtkWidget) m_vtkWidget->setPickingEnabled(m_pickingBeforeTool);
    m_tempPickingActive = false;
}

TubeCAD::App::PropertyValue ScanDatumController::variantToPropertyValue(const QVariant& value)
{
    switch (value.typeId()) {
    case QMetaType::Bool: return value.toBool();
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: return value.toInt();
    case QMetaType::Double: case QMetaType::Float: return value.toDouble();
    default: return value.toString();
    }
}

void ScanDatumController::onActiveToolChanged(const QString& commandId)
{
    if (!m_fusionShell) return;
    auto* card = m_fusionShell->floatingCommandCard();
    if (!card) return;
    if (commandId.isEmpty() || !m_coordinator || !m_coordinator->activeTool()) {
        if (m_state) m_state->clearDatumDraftPreview();
        restoreTemporaryPicking(); hideOwnedCard(); return;
    }
    const int preSelPlane = (commandId == QLatin1String("datum.construct_plane") && m_referencePlaneVisualizer) ? m_referencePlaneVisualizer->selectedPlaneId() : 0;
    const int preSelPt = (commandId == QLatin1String("datum.construct_plane") && m_datumPointOverlay) ? m_datumPointOverlay->selectedPointId() : -1;
    const int preSelAx = (commandId == QLatin1String("datum.construct_plane") && m_datumPointOverlay) ? m_datumPointOverlay->selectedAxisId() : -1;
    if (m_selectionCoordinator) m_selectionCoordinator->clearAllSelections();
    const auto desc = m_coordinator->activeDescriptor();
    auto* tool = m_coordinator->activeTool();
    if (!desc.has_value() || !tool) return;
    DatumConstructPickBridge::seedPreselection(m_coordinator.get(),
        preSelPlane, preSelPt, preSelAx, m_partDocument, m_datumPointOverlay.get(), m_datumManager);
    const auto schema = tool->propertySchema();
    card->bindSchema(*desc, schema);
    card->setValidationSummary(tool->validate());
    syncCardMetrics();
    m_fusionShell->showFloatingCommandCard();
    if (m_vtkWidget && schema.pickSlotCount() > 0) {
        if (!m_tempPickingActive) { m_pickingBeforeTool = m_vtkWidget->isPickingEnabled(); m_tempPickingActive = true; m_vtkWidget->setPickingEnabled(true); }
        m_vtkWidget->setRawRayPickMode(true);
    } else { restoreTemporaryPicking(); }
}

void ScanDatumController::onValidationChanged(const TubeCAD::App::ValidationSummary& summary)
{
    m_lastDiagnosticMessage.clear();
    for (const auto& d : summary.diagnostics) {
        if (d.severity == TubeCAD::App::DiagnosticSeverity::Error || m_lastDiagnosticMessage.isEmpty()) {
            m_lastDiagnosticMessage = d.message;
        }
    }
    if (!hasActiveTool() || !m_fusionShell) return;
    if (auto* card = m_fusionShell->floatingCommandCard()) {
        card->setValidationSummary(summary);
        syncCardMetrics();
        if (card->isVisible()) m_fusionShell->showFloatingCommandCard();
    }
}

void ScanDatumController::onCardPropertyChanged(const QString& key, const QVariant& value)
{
    if (!hasActiveTool()) return;
    m_coordinator->handlePropertyChanged(key, variantToPropertyValue(value));
    syncCardProperties();
    syncCardMetrics();
}

void ScanDatumController::injectPickedWorldPoint(const Eigen::Vector3d& worldPt, const QString& sourceName)
{
    if (!hasActiveTool() || !worldPt.allFinite()) return;
    m_coordinator->handleEntityPicked({TubeCAD::App::kScanMeshSelectionMask, -1, -1, worldPt.x(), worldPt.y(), worldPt.z(), sourceName});
    if (m_fusionShell && m_fusionShell->floatingCommandCard() && m_coordinator->activeTool()) {
        m_fusionShell->floatingCommandCard()->setValidationSummary(m_coordinator->activeTool()->validate());
    }
    syncCardProperties(); syncCardMetrics();
    if (!sourceName.isEmpty()) emit statusMessage(tr("Picked %1 (%2, %3, %4 mm)").arg(sourceName).arg(worldPt.x(), 0, 'f', 2).arg(worldPt.y(), 0, 'f', 2).arg(worldPt.z(), 0, 'f', 2));
}

void ScanDatumController::onViewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz)
{
    if (!hasActiveTool() || !m_state) return;
    const QString cmd = activeCommandId();
    const bool isDatumConstruct = (cmd == QLatin1String("datum.construct_plane") ||
        cmd == QLatin1String("datum.line_2pt") || cmd == QLatin1String("datum.point"));

    bool stlHitOk = false;
    TubeCAD::Scan::RayHit stlHit{};
    Eigen::Vector3d stlCamRaw = Eigen::Vector3d::Zero(), stlRawDir = Eigen::Vector3d::UnitZ();
    double stlWorldT = 1e30;
    const bool stlLocked = m_fusionShell && m_fusionShell->viewportHud() && m_fusionShell->viewportHud()->isStlLocked();
    if (!stlLocked && (!m_vtkWidget || m_vtkWidget->isMeshVisible())) {
        stlHitOk = TubeCAD::AppShell::DatumBRepPickController::raycastStlWorldRay(
            *m_state, m_vtkWidget, {ox, oy, oz}, {dx, dy, dz}, stlHit, stlCamRaw, stlRawDir, stlWorldT);
    }

    if (isDatumConstruct) {
        int modeIdx = 0;
        if (auto* cp = dynamic_cast<TubeCAD::App::ConstructPlaneTool*>(m_coordinator->activeTool())) modeIdx = cp->modeIndex();
        else if (auto* dl = dynamic_cast<TubeCAD::App::DatumLineTool*>(m_coordinator->activeTool())) modeIdx = dl->modeIndex();
        else if (auto* dp = dynamic_cast<TubeCAD::App::DatumPointTool*>(m_coordinator->activeTool())) modeIdx = dp->modeIndex();
        const auto brepPick = TubeCAD::AppShell::DatumBRepPickController::raycastForDatumTool(
            cmd, modeIdx, {ox, oy, oz}, {dx, dy, dz}, m_partDocument, m_tubeShapesProvider,
            m_datumPointOverlay.get(), m_datumManager, m_vtkWidget, m_referencePlaneVisualizer, stlWorldT);
        if (brepPick.hit) {
            auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr;
            if (TubeCAD::AppShell::DatumBRepPickController::dispatchPickToActiveTool(m_coordinator.get(), card, brepPick)) {
                syncCardProperties(); syncCardMetrics();
                if (!brepPick.statusMessage.isEmpty()) emit statusMessage(brepPick.statusMessage);
                return;
            }
        }
    } else if (m_datumPointOverlay && cmd == QLatin1String("datum.fit_plane")) {
        if (const int snapPtId = m_datumPointOverlay->findPointNearWorldRay({ox, oy, oz}, {dx, dy, dz}, 18.0); snapPtId >= 0) {
            if (const auto* pt = m_datumPointOverlay->point(snapPtId)) {
                m_datumPointOverlay->setSelectedPoint(snapPtId); injectPickedWorldPoint(pt->position, pt->name); return;
            }
        }
    }

    if (!m_state->hasRawMesh()) return;
    if (stlLocked || (m_vtkWidget && !m_vtkWidget->isMeshVisible())) {
        emit statusMessage(tr("STL scan is locked or hidden — unlock in HUD to pick")); return;
    }
    if (!m_state->bvh || m_state->bvh->empty()) {
        emit statusMessage(tr("Scan BVH is still building — wait ~2s for exact raw picking")); return;
    }
    if (!stlHitOk) return;
    m_state->lastPickedTriangle = stlHit.triangleIndex;
    m_state->lastCameraOriginRaw = stlCamRaw; m_state->lastCameraDirRaw = stlRawDir;
    const Eigen::Vector3d worldPt = m_state->transform.rawToWorld(stlHit.position);
    m_coordinator->handleEntityPicked({TubeCAD::App::kScanMeshSelectionMask, static_cast<int>(stlHit.triangleIndex), -1, worldPt.x(), worldPt.y(), worldPt.z(), QString()});
    if (m_fusionShell && m_fusionShell->floatingCommandCard() && m_coordinator->activeTool()) {
        m_fusionShell->floatingCommandCard()->setValidationSummary(m_coordinator->activeTool()->validate());
    }
    syncCardProperties(); syncCardMetrics();
}

void ScanDatumController::syncLiveSectionOverlay()
{
    if (!m_state) return;
    const auto& ls = m_state->liveSection;
    if (m_liveSectionOverlay) {
        if (ls.active) {
            m_liveSectionOverlay->setSectionPolylines(ls.polylinesWorld);
            m_liveSectionOverlay->setAutoClipPlane(ls.autoClip, ls.planeOriginWorld, ls.planeNormalWorld);
        } else { m_liveSectionOverlay->clear(); }
    }
    if (m_fusionShell && m_fusionShell->viewportHud()) {
        m_fusionShell->viewportHud()->setLiveSliceEnabled(ls.active);
        m_fusionShell->viewportHud()->setAutoClipEnabled(ls.active && ls.autoClip);
    }
}

void ScanDatumController::syncDraftPreviewOverlay()
{
    if (m_state) DatumConstructPickBridge::applyDraftPreviewToVisualizers(m_state->datumDraftPreview, m_referencePlaneVisualizer, m_datumPointOverlay.get());
}

void ScanDatumController::syncCardMetrics()
{
    if (!hasActiveTool() || !m_fusionShell) return;
    auto* card = m_fusionShell->floatingCommandCard();
    if (const auto* m = dynamic_cast<const TubeCAD::App::IScanToolMetrics*>(m_coordinator->activeTool()); card && m) {
        card->setLiveMetric(m->liveMetricKey(), m->liveMetricText(), m->liveMetricSeverity());
        if (const int count = m->livePickCount(); count >= 0) card->setPickSlotCount(0, count);
    }
    TubeCAD::AppShell::DatumBRepPickController::syncConstructPlaneChips(m_coordinator.get(), card);
}

void ScanDatumController::syncCardProperties()
{
    if (!hasActiveTool() || !m_fusionShell) return;
    auto* card = m_fusionShell->floatingCommandCard();
    const auto* m = dynamic_cast<const TubeCAD::App::IScanToolMetrics*>(m_coordinator->activeTool());
    if (!card || !m) return;
    for (const auto& sr : m->syncedSliderRanges()) card->setSliderRange(sr.key, sr.minVal, sr.maxVal, sr.currentVal);
    for (const auto& [key, propVal] : m->syncedCardProperties()) {
        QVariant qv; std::visit([&qv](const auto& v) { qv = QVariant::fromValue(v); }, propVal);
        card->syncPropertyValue(key, qv);
    }
}
#else
ScanDatumController::ScanDatumController(TubeCAD::Model::PartDocument* doc, DatumManager* dm, FusionShellController* shell,
    VTKViewerWidget* vtk, ReferencePlaneVisualizer* rpv, ScanPrepController* prep, QUndoStack* undo, QObject* parent)
    : QObject(parent), m_partDocument(doc), m_datumManager(dm), m_fusionShell(shell), m_vtkWidget(vtk)
    , m_referencePlaneVisualizer(rpv), m_scanPrepController(prep), m_undoStack(undo) {}
ScanDatumController::~ScanDatumController() = default;
bool ScanDatumController::activateTool(const QString&) { return false; }
bool ScanDatumController::hasActiveTool() const { return false; }
QString ScanDatumController::activeCommandId() const { return QString(); }
void ScanDatumController::cancelActiveTool() {} bool ScanDatumController::commitActiveTool() { return false; }
void ScanDatumController::handleHudLiveSliceToggled(bool) {} void ScanDatumController::handleHudAutoClipToggled(bool) {}
void ScanDatumController::clearDatumOverlay() {} void ScanDatumController::clearSessionDatums() {} void ScanDatumController::dismissPlaneContextUi() {}
void ScanDatumController::attachSelectionWorkbench(FeatureTreeWidget*, SketchSessionController*, std::function<bool()>, std::function<bool()>) {}
void ScanDatumController::registerDatumTools() {} void ScanDatumController::wireSignals() {}
void ScanDatumController::syncCardMetrics() {} void ScanDatumController::syncCardProperties() {}
void ScanDatumController::restoreTemporaryPicking() {} void ScanDatumController::hideOwnedCard() {}
#endif
