/**
 * @file SketchActiveToolBridge.cpp
 * @brief Binds SketchActiveToolIndicator across FusionShellController, SketchSessionController,
 *        SketchFastAssistant, SketchFabController, and QUndoStack
 */

#include "SketchActiveToolIndicator.h"

#include "FusionShellController.h"
#include "SketchFabController.h"
#include "SketchFastAssistant.h"
#include "SketchSessionController.h"
#include "viewer/SketchInteractorStyle.h"

#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <sketch/SketchToolState.h>

#include <QUndoStack>
#include <QWidget>

void SketchActiveToolIndicator::bindExtendedControllers(
    FusionShellController* fusionShell,
    SketchSessionController* sketchSession,
    SketchFastAssistant* fastAssistant,
    SketchFabController* fabController,
    QUndoStack* undoStack)
{
    m_fusionShell = fusionShell;
    m_ribbonCheckedSyncFn = [fs = m_fusionShell](const QString& id, bool checked) {
        if (fs) fs->setRibbonActionChecked(id, checked);
    };
    m_sketchSession = sketchSession;
    m_fastAssistant = fastAssistant;
    m_fabController = fabController;
    m_undoStack = undoStack;

    setExtraToolHooks(
        [this]() -> QString {
#ifdef TUBECAD_NEW_MODEL
            if (m_fabController && m_fabController->hasActiveTool()) {
                return m_fabController->activeCommandId();
            }
            if (m_fastAssistant) {
                switch (m_fastAssistant->activeCustomTool()) {
                case SketchFastAssistant::CustomTool::Centerline:  return QStringLiteral("sketch.centerline");
                case SketchFastAssistant::CustomTool::CenterRect:  return QStringLiteral("sketch.center_rect");
                case SketchFastAssistant::CustomTool::ThreePtRect: return QStringLiteral("sketch.three_pt_rect");
                case SketchFastAssistant::CustomTool::PowerTrim:   return QStringLiteral("sketch.power_trim");
                case SketchFastAssistant::CustomTool::None:        break;
                }
            }
#endif
            return QString();
        },
        [this]() {
#ifdef TUBECAD_NEW_MODEL
            if (m_fastAssistant && m_fastAssistant->hasCustomTool()) m_fastAssistant->clearCustomTool();
            if (m_fabController && m_fabController->hasActiveTool()) m_fabController->cancelActiveTool();
#endif
        },
        [this]() -> bool {
#ifdef TUBECAD_NEW_MODEL
            if (!m_sketchStyle || !m_sketchSession || !m_sketchSession->currentSketch()) return false;
            auto* sk = m_sketchSession->currentSketch();
            auto state = m_fabController ? m_fabController->sketchToolState() : nullptr;
            auto before = TubeCAD::App::captureSketchSnapshot(*sk);
            const int deleted = m_sketchStyle->deleteSelectedSketchItems();
            if (deleted <= 0) return false;
            auto after = TubeCAD::App::captureSketchSnapshot(*sk);
            if (m_undoStack && state) {
                m_undoStack->push(new TubeCAD::App::SketchEntitiesUndoCommand(
                    state, sk->id(), std::move(before), std::move(after),
                    tr("Delete Sketch Entities (%1)").arg(deleted), true));
            }
            if (m_fabController) m_fabController->refreshSketchOverlay(true);
            emit statusMessage(tr("Deleted %1 selected sketch item(s)").arg(deleted));
            return true;
#else
            return false;
#endif
        });

    if (m_sketchSession) {
        m_inSketchMode = (m_sketchSession->currentSketch() != nullptr);
        connect(m_sketchSession, &SketchSessionController::sketchModeEntered, this, [this]() { setInSketchMode(true); });
        connect(m_sketchSession, &SketchSessionController::sketchModeExited, this, [this]() { setInSketchMode(false); });
    }
    if (m_fastAssistant) {
        connect(m_fastAssistant, &SketchFastAssistant::customToolChanged, this, &SketchActiveToolIndicator::syncUi);
    }
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_fabController && m_fabController->coordinator()) {
        connect(m_fabController->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                this, [this](const QString&) { syncUi(); });
    }
#endif
    installToggleableRibbonWrappers();
    syncUi();
}

void SketchActiveToolIndicator::installToggleableRibbonWrappers()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_fusionShell) return;

    auto wrapModalCmd = [this](const char* rawId, std::function<void()> activateFn) {
        const QString cmdId = QString::fromLatin1(rawId);
        m_fusionShell->registerCommand(cmdId, [this, cmdId, fn = std::move(activateFn)](bool) {
            if (shouldToggleOffOnRetrigger(resolveAuthoritativeCommandId(), cmdId)) {
                deactivateActiveTool();
                emit statusMessage(tr("Tool deselected — Select / Drag mode active"));
                return;
            }
            if (m_fastAssistant && m_fastAssistant->hasCustomTool()) m_fastAssistant->clearCustomTool();
            if (m_fabController && m_fabController->hasActiveTool() &&
                m_fabController->activeCommandId() != cmdId) {
                m_fabController->cancelActiveTool();
            }
            fn();
            syncUi();
        });
    };

    if (m_sketchSession) {
        wrapModalCmd("sketch.line",   [ss = m_sketchSession]() { if (ss) ss->onSketchLineTool(); });
        wrapModalCmd("sketch.circle", [ss = m_sketchSession]() { if (ss) ss->onSketchCircleTool(); });
        wrapModalCmd("sketch.rect",   [ss = m_sketchSession]() { if (ss) ss->onSketchRectangleTool(); });
        wrapModalCmd("sketch.arc",    [ss = m_sketchSession]() { if (ss) ss->onSketchArcTool(); });
        wrapModalCmd("sketch.dim",    [ss = m_sketchSession]() { if (ss) ss->onSketchSmartDimensionTool(); });
    }
    if (m_fastAssistant) {
        wrapModalCmd("sketch.centerline",    [fa = m_fastAssistant]() { if (fa) fa->activateCenterlineTool(); });
        wrapModalCmd("sketch.center_rect",   [fa = m_fastAssistant]() { if (fa) fa->activateCenterRectTool(); });
        wrapModalCmd("sketch.three_pt_rect", [fa = m_fastAssistant]() { if (fa) fa->activateThreePtRectTool(); });
        wrapModalCmd("sketch.power_trim",    [fa = m_fastAssistant]() { if (fa) fa->activatePowerTrimTool(); });
        m_fusionShell->registerCommand(QStringLiteral("sketch.rect_flyout"), [this](bool) {
            if (m_fastAssistant) m_fastAssistant->showRectangleFlyoutMenu();
            syncUi();
        });
    }
    if (m_fabController) {
        for (const char* id : {"sketch.slot", "sketch.polygon", "sketch.fillet_2d", "sketch.chamfer_2d",
                               "sketch.offset", "sketch.mirror_2d", "sketch.pattern_2d",
                               "sketch.mouse_hole", "sketch.smart_fit_stl"}) {
            const QString cid = QString::fromLatin1(id);
            wrapModalCmd(id, [sf = m_fabController, cid]() { if (sf) sf->activateTool(cid); });
        }
        wrapModalCmd("sketch.convert_entities", [sf = m_fabController]() {
            if (sf) sf->activateTool(QStringLiteral("sketch.convert_entities"));
        });
        wrapModalCmd("sketch.intersection_curve", [sf = m_fabController]() {
            if (sf) sf->activateTool(QStringLiteral("sketch.intersection_curve"));
        });
    }
#endif
}
