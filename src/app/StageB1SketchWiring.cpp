// src/app/StageB1SketchWiring.cpp
// Centralized wiring for Stage B-1 slices (B1-S1 Smart Dimension Driver, B1-S2 Relations, B1-S3 Offset Canvas).
#include "StageB1SketchWiring.h"

#include "FusionShellController.h"
#include "MainWindow.h"
#include "MainWindowWorkbenchWiring.h"
#include "RepeatLastCommandTracker.h"
#include "SketchConstraintController.h"
#include "SketchDrawToolOps.h"
#include "SketchFabController.h"
#include "SketchFastAssistant.h"
#include "SketchGapMagnifierOverlay.h"
#include "SketchModifyCanvasDriver.h"
#include "SketchOffsetCanvasDriver.h"
#include "SketchRelationBadgeOverlay.h"
#include "SketchRelationPopupController.h"
#include "SketchSessionController.h"
#include "SketchSmartDimensionDriver.h"
#include "SolidToolController.h"
#include "ToolFirstWorkflowCoordinator.h"
#include "ViewportBoxSelectController.h"

#ifdef TUBECAD_NEW_MODEL
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/VTKViewerWidget.h"
#endif

#include <QObject>

namespace TubeCAD::AppShell {

void wireStageB1SketchEnhancements(const MainWindowWorkbenchRefs& r,
                                   SketchFastAssistant* sketchFast)
{
#ifdef TUBECAD_NEW_MODEL
    MainWindow* mw = r.mainWindow;
    if (!mw || !r.vtkWidget) return;

    auto statusCb = r.statusCallback;
    SketchSessionController* ss = r.sketchSessionController ? *r.sketchSessionController : nullptr;
    SketchInteractorStyle* style = r.sketchInteractorStyle ? r.sketchInteractorStyle->GetPointer() : nullptr;
    SketchVisualizer* vis = r.sketchVisualizer ? *r.sketchVisualizer : nullptr;
    SketchConstraintController* sc = r.sketchConstraintController ? *r.sketchConstraintController : nullptr;
    SketchFabController* fab = r.sketchFabController ? *r.sketchFabController : nullptr;

    // B1-S1: Non-blocking multi-entity Smart Dimension FSM + Inline Expression Pill
    auto* smartDimDriver = new SketchSmartDimensionDriver(
        r.vtkWidget, style, vis,
        [ss]() { return ss ? ss->currentSketch() : nullptr; },
        sc, mw);
    QObject::connect(smartDimDriver, &SketchSmartDimensionDriver::statusMessage, mw, [statusCb](const QString& m) {
        if (statusCb) statusCb(m);
    });
    if (sketchFast) {
        QObject::connect(smartDimDriver, &SketchSmartDimensionDriver::dimensionCommitted, sketchFast,
                         [sketchFast](int) { sketchFast->refreshCommittedBadges(); });
    }
    if (ss) {
        QObject::connect(ss, &SketchSessionController::sketchModeExited, smartDimDriver,
                         [smartDimDriver]() { smartDimDriver->cancelCurrentStep(); });
    }

    // B1-S2: In-Context Relation Popup, Onshape-style Add Relation & Click-to-Delete Badges
    auto* relCtrl = new SketchRelationPopupController(
        r.vtkWidget, r.fusionShell, style, vis, sc,
        [ss]() { return ss ? ss->currentSketch() : nullptr; }, mw);
    QObject::connect(relCtrl, &SketchRelationPopupController::statusMessage, mw, [statusCb](const QString& m) {
        if (statusCb) statusCb(m);
    });
    if (sketchFast) {
        QObject::connect(sketchFast, &SketchFastAssistant::committedBadgesRefreshRequested,
                         relCtrl, &SketchRelationPopupController::refreshBadges);
    }
    if (ss) {
        QObject::connect(ss, &SketchSessionController::sketchModeEntered, relCtrl,
                         [relCtrl]() { relCtrl->refreshBadges(); });
        QObject::connect(ss, &SketchSessionController::sketchModeExited, relCtrl, [relCtrl]() {
            relCtrl->setAddRelationMode(false);
            relCtrl->dismissPopup();
            relCtrl->refreshBadges();
        });
    }

    // B1-S3: Direct-canvas Offset Entities 2D live yellow preview + draggable yellow arrow handle
    auto* offsetDriver = new SketchOffsetCanvasDriver(
        r.vtkWidget, r.fusionShell, fab, vis,
        [ss]() { return ss ? ss->currentSketch() : nullptr; }, mw);
    QObject::connect(offsetDriver, &SketchOffsetCanvasDriver::statusMessage, mw, [statusCb](const QString& m) {
        if (statusCb) statusCb(m);
    });
    if (sketchFast) {
        QObject::connect(sketchFast, &SketchFastAssistant::committedBadgesRefreshRequested,
                         offsetDriver, &SketchOffsetCanvasDriver::refreshPreview);
    }
    if (ss) {
        QObject::connect(ss, &SketchSessionController::sketchModeExited,
                         offsetDriver, &SketchOffsetCanvasDriver::refreshPreview);
    }

    // B1-S4: 2-Direction Box Selection (Window L->R Blue Solid vs Crossing R->L Green Dashed) in 2D Sketch & 3D Part
    ViewportBoxSelectController::Deps boxDeps;
    boxDeps.vtkWidget = r.vtkWidget;
    boxDeps.fusionShell = r.fusionShell;
    boxDeps.partDocument = r.partDocument ? *r.partDocument : nullptr;
    boxDeps.sketchSession = ss;
    boxDeps.sketchStyle = style;
    boxDeps.sketchVisualizer = vis;
    boxDeps.sketchFab = fab;
    boxDeps.sketchFast = sketchFast;
    boxDeps.solidTools = r.solidToolController ? *r.solidToolController : nullptr;
    boxDeps.badgeOverlay = relCtrl->badgeOverlay();
    auto* boxSelect = new ViewportBoxSelectController(std::move(boxDeps), mw);
    QObject::connect(boxSelect, &ViewportBoxSelectController::statusMessage, mw, [statusCb](const QString& m) {
        if (statusCb) statusCb(m);
    });

    // B1-S5: Tool-First (Extrude/Cut/Revolve without Sketch -> Plane -> Sketch -> Auto-launch 3D) & Gap Magnifier
    auto* gapOverlay = new SketchGapMagnifierOverlay(
        r.vtkWidget,
        [vtk = r.vtkWidget]() { return vtk ? vtk->getRenderer() : nullptr; },
        [ss]() { return ss ? ss->currentSketch() : nullptr; }, mw);
    ToolFirstWorkflowCoordinator::Hooks tfHooks;
    tfHooks.partDocument = r.partDocument ? *r.partDocument : nullptr;
    tfHooks.gapOverlay = gapOverlay;
    tfHooks.currentSketch = [ss]() { return ss ? ss->currentSketch() : nullptr; };
    tfHooks.isPendingPlaneSelection = [ss]() { return ss && ss->isPendingPlaneSelection(); };
    tfHooks.startNewSketchPlaneSelection = [ss]() { if (ss) ss->onNewSketch(); };
    tfHooks.closeCurrentSketch = [ss]() { if (ss) ss->onCloseSketch(); };
    tfHooks.reopenSketchForEdit = [ss](TubeCAD::Model::Sketch* s) { if (ss && s) ss->onEditSketch(s); };
    tfHooks.activateSolidToolForSketch = [st = r.solidToolController ? *r.solidToolController : nullptr, fs = r.fusionShell](
                                             const QString& cmd, int skId) {
#ifdef TUBECAD_HAS_FUSION_SHELL
        if (fs && fs->ribbonBar()) fs->ribbonBar()->setActiveTab(TubeCAD::App::WorkflowTab::Solid3D);
#endif
        return st ? st->activateToolForSketch(cmd, skId) : false;
    };
    tfHooks.runUndoableSketchMutation = [sc](const QString& label, std::function<bool(TubeCAD::Model::Sketch&)> fn) {
        return sc ? sc->runCustomSketchMutationUndoable(label, std::move(fn)) : false;
    };
    tfHooks.refreshSketchVisuals = [fab]() { if (fab) fab->refreshSketchOverlay(false); };
    tfHooks.setPromptText = [fs = r.fusionShell](const QString& msg) {
#ifdef TUBECAD_HAS_FUSION_SHELL
        if (fs) fs->setPromptText(msg);
#else
        Q_UNUSED(msg);
#endif
    };
    auto* toolFirst = new ToolFirstWorkflowCoordinator(std::move(tfHooks), mw);
    QObject::connect(toolFirst, &ToolFirstWorkflowCoordinator::statusMessage, mw, [statusCb](const QString& m) {
        if (statusCb) statusCb(m);
    });
    if (ss) {
        QObject::connect(ss, &SketchSessionController::pendingPlaneSelectionChanged,
                         toolFirst, &ToolFirstWorkflowCoordinator::onPendingPlaneSelectionChanged);
        QObject::connect(ss, &SketchSessionController::sketchModeEntered,
                         toolFirst, &ToolFirstWorkflowCoordinator::onSketchModeEntered);
        QObject::connect(ss, &SketchSessionController::sketchModeExited,
                         toolFirst, &ToolFirstWorkflowCoordinator::onSketchModeExited);
    }
    if (sketchFast) {
        QObject::connect(sketchFast, &SketchFastAssistant::committedBadgesRefreshRequested,
                         toolFirst, &ToolFirstWorkflowCoordinator::refreshPassiveDots);
    }

    // B1-S6: 2D Draw/Split Ops, Direct Canvas Pick + Live Preview for Modify 2D & Enter Repeat Last Command
    auto* drawOps = new SketchDrawToolOps(
        r.vtkWidget, style, vis, fab, sketchFast, sc,
        [ss]() { return ss ? ss->currentSketch() : nullptr; }, mw);
    QObject::connect(drawOps, &SketchDrawToolOps::statusMessage, mw, [statusCb](const QString& m) {
        if (statusCb) statusCb(m);
    });
    auto* modifyDriver = new SketchModifyCanvasDriver(
        r.vtkWidget, r.fusionShell, fab, vis,
        [ss]() { return ss ? ss->currentSketch() : nullptr; }, mw);
    QObject::connect(modifyDriver, &SketchModifyCanvasDriver::statusMessage, mw, [statusCb](const QString& m) {
        if (statusCb) statusCb(m);
    });
    if (sketchFast) {
        QObject::connect(sketchFast, &SketchFastAssistant::committedBadgesRefreshRequested,
                         modifyDriver, &SketchModifyCanvasDriver::refreshPreview);
    }
    if (ss) {
        QObject::connect(ss, &SketchSessionController::sketchModeExited, drawOps, [drawOps, modifyDriver]() {
            drawOps->clearExtraTool();
            modifyDriver->refreshPreview();
        });
    }

    RepeatLastCommandTracker::Hooks repHooks;
    repHooks.isInSketchMode = [ss]() { return ss && ss->currentSketch() != nullptr; };
    repHooks.isIdleForRepeat = [ss, style, fab, sketchFast, drawOps, boxSelect, smartDimDriver,
                                st = r.solidToolController ? *r.solidToolController : nullptr,
                                fs = r.fusionShell]() {
        if (boxSelect && (boxSelect->isDragging() || boxSelect->isArmed())) return false;
#ifdef TUBECAD_HAS_FUSION_SHELL
        if (fs) {
            if (auto* card = fs->floatingCommandCard(); card && card->isVisible()) return false;
        }
#endif
        if (ss && ss->currentSketch()) {
            if (style && style->GetTool() != SketchTool::None) return false;
            if (fab && fab->hasActiveTool()) return false;
            if (sketchFast && sketchFast->hasCustomTool()) return false;
            if (drawOps && (drawOps->activeExtraTool() != SketchDrawToolOps::ExtraTool::None || drawOps->hasPendingOperation())) return false;
            if (smartDimDriver && smartDimDriver->hasPendingOperation()) return false;
            return true;
        }
        if (ss && ss->isPendingPlaneSelection()) return false;
        if (st && st->hasActiveTool()) return false;
        return true;
    };
    repHooks.triggerCommand = [fs = r.fusionShell](const QString& id) {
        return fs ? fs->triggerCommand(id) : false;
    };
    auto* repeatTracker = new RepeatLastCommandTracker(std::move(repHooks), mw);
    QObject::connect(repeatTracker, &RepeatLastCommandTracker::statusMessage, mw, [statusCb](const QString& m) {
        if (statusCb) statusCb(m);
    });

#ifdef TUBECAD_HAS_FUSION_SHELL
    if (r.fusionShell) {
        QObject::connect(r.fusionShell, &FusionShellController::commandInvoked, repeatTracker,
                         [repeatTracker, ss](const QString& cmdId) {
                             repeatTracker->recordCommand(cmdId, ss && ss->currentSketch() != nullptr);
                         });
        QObject::connect(relCtrl, &SketchRelationPopupController::addRelationModeChanged, r.fusionShell,
                         [fs = r.fusionShell](bool en) {
                             if (fs) fs->setRibbonActionChecked(QStringLiteral("sketch.add_relation"), en);
                         });
        QObject::connect(drawOps, &SketchDrawToolOps::extraToolChanged, r.fusionShell,
                         [fs = r.fusionShell, drawOps]() {
                             if (!fs || !drawOps) return;
                             const QString active = drawOps->activeExtraCommandId();
                             for (const char* id : {"sketch.arc_3pt", "sketch.point", "sketch.split"}) {
                                 const QString cid = QString::fromLatin1(id);
                                 fs->setRibbonActionChecked(cid, active == cid);
                             }
                         });
        r.fusionShell->registerCommand(QStringLiteral("sketch.add_relation"), [relCtrl, sketchFast, drawOps](bool) {
            if (sketchFast) sketchFast->clearCustomTool();
            if (drawOps) drawOps->clearExtraTool();
            relCtrl->setAddRelationMode(!relCtrl->isAddRelationMode());
        });
        r.fusionShell->registerCommand(QStringLiteral("sketch.midpoint_line"), [drawOps](bool) {
            drawOps->activateExtraTool(SketchDrawToolOps::ExtraTool::MidpointLine);
        });
        r.fusionShell->registerCommand(QStringLiteral("sketch.arc_3pt"), [drawOps](bool) {
            drawOps->activateExtraTool(SketchDrawToolOps::ExtraTool::Arc3Pt);
        });
        r.fusionShell->registerCommand(QStringLiteral("sketch.arc_tangent"), [drawOps](bool) {
            drawOps->activateExtraTool(SketchDrawToolOps::ExtraTool::ArcTangent);
        });
        r.fusionShell->registerCommand(QStringLiteral("sketch.point"), [drawOps](bool) {
            drawOps->activateExtraTool(SketchDrawToolOps::ExtraTool::SketchPoint);
        });
        r.fusionShell->registerCommand(QStringLiteral("sketch.split"), [drawOps](bool) {
            drawOps->activateExtraTool(SketchDrawToolOps::ExtraTool::SplitEntity);
        });
        r.fusionShell->registerCommand(QStringLiteral("sketch.check_gaps"), [toolFirst](bool) {
            toolFirst->checkAndMagnifyGaps();
        });
        for (const char* cmdId : {"part.extrude", "part.cut_extrude", "part.revolve"}) {
            const QString id = QString::fromLatin1(cmdId);
            r.fusionShell->registerCommand(id, [toolFirst, id](bool) { toolFirst->invokeSolidFeatureCommand(id); });
        }
        r.fusionShell->registerCommand(QStringLiteral("sketch.to_extrude"), [toolFirst](bool) {
            toolFirst->finishSketchAndLaunchFeature(QStringLiteral("part.extrude"));
        });
        r.fusionShell->registerCommand(QStringLiteral("sketch.to_cut"), [toolFirst](bool) {
            toolFirst->finishSketchAndLaunchFeature(QStringLiteral("part.cut_extrude"));
        });
        r.fusionShell->registerCommand(QStringLiteral("sketch.to_revolve"), [toolFirst](bool) {
            toolFirst->finishSketchAndLaunchFeature(QStringLiteral("part.revolve"));
        });

        const bool isDark = r.fusionShell->currentThemeDisplayName().contains(QLatin1String("Dark"), Qt::CaseInsensitive);
        smartDimDriver->applyTheme(isDark);
        relCtrl->applyTheme(isDark);
        offsetDriver->applyTheme(isDark);
        boxSelect->applyTheme(isDark);
        toolFirst->applyTheme(isDark);
        drawOps->applyTheme(isDark);
        modifyDriver->applyTheme(isDark);
        QObject::connect(r.fusionShell, &FusionShellController::themeDisplayUpdated, smartDimDriver,
                         [smartDimDriver, relCtrl, offsetDriver, boxSelect, toolFirst, drawOps, modifyDriver](const QString& themeName) {
                             const bool dk = themeName.contains(QLatin1String("Dark"), Qt::CaseInsensitive);
                             smartDimDriver->applyTheme(dk);
                             relCtrl->applyTheme(dk);
                             offsetDriver->applyTheme(dk);
                             boxSelect->applyTheme(dk);
                             toolFirst->applyTheme(dk);
                             drawOps->applyTheme(dk);
                             modifyDriver->applyTheme(dk);
                         });
    }
#endif
#else
    Q_UNUSED(r);
    Q_UNUSED(sketchFast);
#endif
}

} // namespace TubeCAD::AppShell
