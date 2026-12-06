/**
 * @file SketchFabController.cpp
 * @brief Wires contextual SKETCH 2D FloatingCommandCard tools, SketchProfileOverlay & live SolveSpace DOF badge
 */

#include "SketchFabController.h"

#include "FusionShellController.h"
#include "ScanPrepController.h"
#include "SketchConstraintController.h"
#include "ui/SketchToolbar.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchProfileOverlay.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <QMetaType>
#include <QUndoStack>

#include <utility>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <scan/ScanDatumTools.h>
#include <sketch/SketchConvertIntersectTools.h>
#include <sketch/SketchFabTools.h>
#include <sketch/SketchWave2Tools.h>

SketchFabController::SketchFabController(
    TubeCAD::Model::PartDocument* partDocument,
    FusionShellController* fusionShell,
    VTKViewerWidget* vtkWidget,
    SketchVisualizer* sketchVisualizer,
    SketchInteractorStyle* sketchInteractorStyle,
    SketchConstraintController* sketchConstraintController,
    SketchToolbar* sketchToolbar,
    ScanPrepController* scanPrepController,
    QUndoStack* undoStack,
    QObject* parent)
    : QObject(parent)
    , m_partDocument(partDocument)
    , m_fusionShell(fusionShell)
    , m_vtkWidget(vtkWidget)
    , m_sketchVisualizer(sketchVisualizer)
    , m_sketchInteractorStyle(sketchInteractorStyle)
    , m_sketchConstraintController(sketchConstraintController)
    , m_sketchToolbar(sketchToolbar)
    , m_scanPrepController(scanPrepController)
    , m_undoStack(undoStack)
{
    m_state = std::make_shared<TubeCAD::App::SketchToolState>();
    m_state->partDocument = m_partDocument;
    m_state->activeSketchId = -1;
    if (m_scanPrepController) {
        m_state->scanState = m_scanPrepController->sessionState();
    }

    if (m_vtkWidget && m_vtkWidget->getRenderer()) {
        m_profileOverlay = std::make_unique<SketchProfileOverlay>(m_vtkWidget->getRenderer(), this);
        m_profileOverlay->setVisible(false);
    }

    QPointer<SketchFabController> self(this);
    m_state->onSketchModified = [self](int sketchId) {
        if (self) self->refreshSketchOverlay(true, sketchId);
    };

    registerSketchTools();
    m_coordinator = std::make_unique<TubeCAD::App::InteractionCoordinator>(
        m_registry, m_undoStack.data(), this);
    wireSignals();
}

SketchFabController::~SketchFabController()
{
    if (m_state) m_state->onSketchModified = nullptr;
    if (m_fusionShell) {
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            const bool owns = card->commandId().isEmpty() || m_registry.hasCommand(card->commandId());
            card->disconnect(this);
            if (owns) m_fusionShell->hideFloatingCommandCard();
        }
    }
    if (m_coordinator) {
        m_coordinator->disconnect(this);
        m_coordinator.reset();
    }
    if (m_profileOverlay) {
        m_profileOverlay->clear();
        m_profileOverlay.reset();
    }
    m_state.reset();
}

bool SketchFabController::activateTool(const QString& commandId)
{
    if (!m_coordinator || !m_state) return false;
    if (!m_state->activeSketch()) {
        emit statusMessage(tr("Enter Sketch mode first to use 2D fabrication tools"));
        return false;
    }
    if (m_beforeActivateHook) m_beforeActivateHook();
    if (m_sketchInteractorStyle && m_sketchInteractorStyle->GetTool() != SketchTool::None) {
        m_sketchInteractorStyle->SetTool(SketchTool::None);
    }
    if (m_scanPrepController && !m_state->scanState) {
        m_state->scanState = m_scanPrepController->sessionState();
    }
    syncSelectionToState();
    if (!m_coordinator->isInSketchMode()) {
        m_coordinator->enterSketchMode();
    }
    m_lastDiagnosticMessage.clear();
    return m_coordinator->activateTool(commandId);
}

bool SketchFabController::hasActiveTool() const
{
    return m_coordinator && m_coordinator->activeTool() != nullptr;
}

QString SketchFabController::activeCommandId() const
{
    return m_coordinator ? m_coordinator->activeCommandId() : QString();
}

void SketchFabController::cancelActiveTool()
{
    if (!hasActiveTool()) return;
    m_coordinator->handleEscape();
    hideOwnedCard();
    emit statusMessage(tr("Sketch tool cancelled"));
}

bool SketchFabController::commitActiveTool()
{
    if (!hasActiveTool()) return false;
    syncSelectionToState();
    const auto desc = m_coordinator->activeDescriptor();
    const QString label = desc.has_value() ? desc->label : QStringLiteral("Sketch tool");

    m_lastDiagnosticMessage.clear();
    if (!m_coordinator->requestCommit()) {
        if (!m_lastDiagnosticMessage.isEmpty()) {
            emit statusMessage(tr("%1: %2").arg(label, m_lastDiagnosticMessage));
        }
        return false;
    }
    hideOwnedCard();

    const int profiles = m_profileOverlay ? m_profileOverlay->profileCount() : 0;
    emit statusMessage(tr("%1 applied (%2 closed %3)")
        .arg(label).arg(profiles).arg(profiles == 1 ? tr("profile") : tr("profiles")));
    return true;
}

void SketchFabController::toggleSelectedConstruction()
{
    if (!m_state) return;
    auto* sketch = m_state->activeSketch();
    if (!sketch) {
        emit statusMessage(tr("Construction [X]: enter Sketch mode first"));
        return;
    }
    if (!m_sketchVisualizer || m_sketchVisualizer->selectedEntityIds().empty()) {
        emit statusMessage(tr("Construction [X]: select one or more sketch entities first"));
        return;
    }

    const auto selected = m_sketchVisualizer->selectedEntityIds();
    TubeCAD::App::SketchSnapshot before = TubeCAD::App::captureSketchSnapshot(*sketch);
    int toggled = 0;
    for (int id : selected) {
        if (auto* ent = sketch->entity(id)) {
            ent->setConstruction(!ent->isConstruction());
            ++toggled;
        }
    }
    if (toggled == 0) return;

    TubeCAD::App::SketchSnapshot after = TubeCAD::App::captureSketchSnapshot(*sketch);
    if (m_undoStack) {
        m_undoStack->push(new TubeCAD::App::SketchEntitiesUndoCommand(
            m_state, m_state->activeSketchId, std::move(before), std::move(after),
            tr("Toggle Construction (%1)").arg(toggled), true));
    } else {
        refreshSketchOverlay(true);
    }
    emit statusMessage(tr("Toggled construction geometry on %1 entity(s)").arg(toggled));
}

void SketchFabController::setExternalDatumProviders(
    std::function<std::vector<TubeCAD::App::ExternalDatumPoint3D>()> pointsFn,
    std::function<std::vector<TubeCAD::App::ExternalDatumAxis3D>()> axesFn)
{
    if (!m_state) return;
    m_state->externalPointsProvider = std::move(pointsFn);
    m_state->externalAxesProvider = std::move(axesFn);
}

void SketchFabController::sliceStlOnActiveSketchPlane()
{
    if (!m_state) return;
    auto* sketch = m_state->activeSketch();
    if (!sketch) { emit statusMessage(tr("Slice STL: enter Sketch mode first")); return; }
    if (m_scanPrepController && !m_state->scanState) m_state->scanState = m_scanPrepController->sessionState();
    auto scan = m_state->scanState;
    if (!scan || !scan->hasRawMesh() || !scan->bvh || scan->bvh->empty()) {
        emit statusMessage(tr("Slice STL: import an STL scan (and wait for BVH) first"));
        return;
    }
    const auto& pl = sketch->plane();
    const auto o = pl.origin();
    const auto n = pl.normal();
    const bool autoClip = m_fusionShell && m_fusionShell->viewportHud() && m_fusionShell->viewportHud()->isAutoClipEnabled();
    TubeCAD::App::sliceScanSessionWithPlane(*scan, {o.x(), o.y(), o.z()}, {n.x(), n.y(), n.z()}, autoClip);
    emit statusMessage(tr("STL sliced on %1 plane: %2 polylines ready — trace or click 'Fit STL'")
        .arg(sketch->name()).arg(static_cast<qulonglong>(scan->liveSection.polylinesWorld.size())));
}

void SketchFabController::onSketchEntered(int sketchId)
{
    if (!m_state) return;
    cancelActiveTool();
    m_state->activeSketchId = sketchId;
    m_state->selectedEntityIds.clear();
    if (m_scanPrepController) {
        m_state->scanState = m_scanPrepController->sessionState();
    }
    if (m_coordinator) {
        m_coordinator->enterSketchMode();
    }
    refreshSketchOverlay(false);
}

void SketchFabController::onSketchExited()
{
    cancelActiveTool();
    if (m_coordinator) {
        m_coordinator->exitSketchMode();
    }
    if (m_state) {
        m_state->activeSketchId = -1;
        m_state->selectedEntityIds.clear();
    }
    if (m_profileOverlay) {
        m_profileOverlay->clear();
        m_profileOverlay->setVisible(false);
    }
}

void SketchFabController::refreshSketchOverlay(bool notifyPartDocument, int sketchIdOverride)
{
    const int targetId = (sketchIdOverride >= 0)
        ? sketchIdOverride
        : (m_state ? m_state->activeSketchId : -1);

    if (notifyPartDocument && m_partDocument && targetId >= 0) {
        m_partDocument->markDirty(targetId);
        m_partDocument->recompute();
        emit sketchGeometryUpdated();
    }

    auto* sketch = m_state ? m_state->activeSketch() : nullptr;
    if (!sketch) {
        if (m_profileOverlay) {
            m_profileOverlay->clear();
            m_profileOverlay->setVisible(false);
        }
        return;
    }

    const bool solved = sketch->solve();
    if (m_sketchVisualizer) {
        m_sketchVisualizer->updateAll();
    }
    if (m_profileOverlay) {
        if (!m_profileOverlay->isVisible()) m_profileOverlay->setVisible(true);
        m_profileOverlay->setSketch(sketch);
    }
    if (m_sketchToolbar) {
        m_sketchToolbar->updateDOF(sketch->degreesOfFreedom());
    }
    updateSolveSpaceBadge(solved);

    if (hasActiveTool() && m_fusionShell) {
        syncSelectionToState();
        if (auto* card = m_fusionShell->floatingCommandCard(); card && m_coordinator->activeTool()) {
            card->setValidationSummary(m_coordinator->activeTool()->validate());
            syncCardMetrics();
        }
    }
}

void SketchFabController::registerSketchTools()
{
    const auto st = m_state;
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchSlotTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchPolygonTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchOffsetTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchCornerReliefTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchSmartFitStlTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchProject3DTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchConvertEntitiesTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchIntersectionCurveTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchFilletChamfer2DTool>(st, false); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchFilletChamfer2DTool>(st, true); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchMirror2DTool>(st); });
    m_registry.registerTool([st]() { return std::make_unique<TubeCAD::App::SketchPattern2DTool>(st); });
}

void SketchFabController::wireSignals()
{
    if (m_coordinator) {
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                this, &SketchFabController::onActiveToolChanged);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::validationChanged,
                this, &SketchFabController::onValidationChanged);
        connect(m_coordinator.get(), &TubeCAD::App::InteractionCoordinator::promptChanged,
                this, [this](const QString& p) { if (!p.isEmpty()) emit statusMessage(p); });
    }
    if (m_fusionShell) {
        if (auto* card = m_fusionShell->floatingCommandCard()) {
            connect(card, &TubeCAD::UI::FloatingCommandCard::propertyChanged,
                    this, &SketchFabController::onCardPropertyChanged);
            connect(card, &TubeCAD::UI::FloatingCommandCard::commitRequested,
                    this, [this]() { if (hasActiveTool()) commitActiveTool(); });
            connect(card, &TubeCAD::UI::FloatingCommandCard::cancelRequested,
                    this, [this]() { if (hasActiveTool()) cancelActiveTool(); });
        }
    }
    if (m_sketchInteractorStyle) {
        connect(m_sketchInteractorStyle.data(), &SketchInteractorStyle::toolChanged,
                this, [this](SketchTool tool) {
            if (tool != SketchTool::None && hasActiveTool()) cancelActiveTool();
        });
        connect(m_sketchInteractorStyle.data(), &SketchInteractorStyle::entitySelected,
                this, [this](int) {
            syncSelectionToState();
            if (hasActiveTool() && m_fusionShell) {
                if (auto* card = m_fusionShell->floatingCommandCard(); card && m_coordinator->activeTool()) {
                    card->setValidationSummary(m_coordinator->activeTool()->validate());
                    syncCardMetrics();
                }
            }
        });
    }
    if (m_sketchConstraintController) {
        connect(m_sketchConstraintController.data(), &SketchConstraintController::statusMessage,
                this, [this](const QString&) {
            if (m_state && m_state->activeSketch()) {
                refreshSketchOverlay(false);
            }
        });
    }
}

void SketchFabController::syncSelectionToState()
{
    if (!m_state) return;
    if (m_sketchVisualizer) {
        m_state->selectedEntityIds = m_sketchVisualizer->selectedEntityIds();
    } else {
        m_state->selectedEntityIds.clear();
    }
}

void SketchFabController::syncCardMetrics()
{
    if (!hasActiveTool() || !m_fusionShell) return;
    auto* card = m_fusionShell->floatingCommandCard();
    if (const auto* m = dynamic_cast<const TubeCAD::App::ISketchToolMetrics*>(m_coordinator->activeTool()); card && m) {
        card->setLiveMetric(m->liveMetricKey(), m->liveMetricText(), m->liveMetricSeverity());
    }
}

void SketchFabController::hideOwnedCard()
{
    if (!m_fusionShell) return;
    if (auto* card = m_fusionShell->floatingCommandCard();
        !card || card->commandId().isEmpty() || m_registry.hasCommand(card->commandId())) {
        m_fusionShell->hideFloatingCommandCard();
    }
}

void SketchFabController::updateSolveSpaceBadge(bool solved)
{
    if (!m_fusionShell || !m_state) return;
    auto* sketch = m_state->activeSketch();
    if (!sketch) return;

    const int dof = sketch->degreesOfFreedom();
    QString dofText;
    if (!solved || dof < 0) {
        dofText = QStringLiteral("Over-Constrained");
    } else if (dof == 0) {
        dofText = QStringLiteral("Fully Constrained (0 DOF)");
    } else {
        dofText = QStringLiteral("%1 DOF").arg(dof);
    }

    const int profCount = m_profileOverlay
        ? m_profileOverlay->profileCount()
        : static_cast<int>(sketch->closedProfiles().size());
    const QString badge = QStringLiteral("SKETCH 2D \u00B7 %1 \u00B7 %2 closed %3")
        .arg(dofText)
        .arg(profCount)
        .arg(profCount == 1 ? QStringLiteral("profile") : QStringLiteral("profiles"));
    m_fusionShell->setModeBadge(badge, true);
}

TubeCAD::App::PropertyValue SketchFabController::variantToPropertyValue(const QVariant& value)
{
    switch (value.typeId()) {
    case QMetaType::Bool: return value.toBool();
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong: return value.toInt();
    case QMetaType::Double:
    case QMetaType::Float: return value.toDouble();
    default: return value.toString();
    }
}

void SketchFabController::onActiveToolChanged(const QString& commandId)
{
    if (!m_fusionShell) return;
    auto* card = m_fusionShell->floatingCommandCard();
    if (!card) return;
    if (commandId.isEmpty() || !m_coordinator || !m_coordinator->activeTool()) {
        hideOwnedCard();
        return;
    }
    const auto desc = m_coordinator->activeDescriptor();
    auto* tool = m_coordinator->activeTool();
    if (!desc.has_value() || !tool) return;

    card->bindSchema(*desc, tool->propertySchema());
    card->setValidationSummary(tool->validate());
    syncCardMetrics();
    m_fusionShell->showFloatingCommandCard();
}

void SketchFabController::onValidationChanged(const TubeCAD::App::ValidationSummary& summary)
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

void SketchFabController::onCardPropertyChanged(const QString& key, const QVariant& value)
{
    if (!hasActiveTool()) return;
    m_coordinator->handlePropertyChanged(key, variantToPropertyValue(value));
    if (key == QLatin1String("mode") || key == QLatin1String("chamferMode")) {
        if (auto* card = m_fusionShell ? m_fusionShell->floatingCommandCard() : nullptr) {
            const auto desc = m_coordinator->activeDescriptor();
            if (desc.has_value()) card->bindSchema(*desc, m_coordinator->activeTool()->propertySchema());
        }
    }
    syncCardMetrics();
}
#else
SketchFabController::SketchFabController(
    TubeCAD::Model::PartDocument* doc, FusionShellController* shell, VTKViewerWidget* vtk,
    SketchVisualizer* vis, SketchInteractorStyle* style, SketchConstraintController* con,
    SketchToolbar* tb, ScanPrepController* prep, QUndoStack* undo, QObject* parent)
    : QObject(parent), m_partDocument(doc), m_fusionShell(shell), m_vtkWidget(vtk)
    , m_sketchVisualizer(vis), m_sketchInteractorStyle(style), m_sketchConstraintController(con)
    , m_sketchToolbar(tb), m_scanPrepController(prep), m_undoStack(undo) {}
SketchFabController::~SketchFabController() = default;
bool SketchFabController::activateTool(const QString&) { return false; }
bool SketchFabController::hasActiveTool() const { return false; }
QString SketchFabController::activeCommandId() const { return QString(); }
void SketchFabController::cancelActiveTool() {}
bool SketchFabController::commitActiveTool() { return false; }
void SketchFabController::toggleSelectedConstruction() {}
void SketchFabController::onSketchEntered(int) {}
void SketchFabController::onSketchExited() {}
void SketchFabController::refreshSketchOverlay(bool, int) {}
void SketchFabController::registerSketchTools() {}
void SketchFabController::wireSignals() {}
void SketchFabController::syncSelectionToState() {}
void SketchFabController::syncCardMetrics() {}
void SketchFabController::hideOwnedCard() {}
void SketchFabController::updateSolveSpaceBadge(bool) {}
#endif
