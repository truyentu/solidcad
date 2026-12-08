// src/app/SurfaceSubDUiWiring.cpp
#include "SurfaceSubDUiWiring.h"

#include "FusionShellController.h"
#include "MainWindow.h"
#include "MainWindowWorkbenchWiring.h"
#include "ParametricHistoryController.h"
#include "ProjectPersistenceController.h"
#include "SelectOtherAndGestureController.h"
#include "SheetMetalTriViewController.h"
#include "SketchSessionController.h"
#include "SolidDirectPickCoordinator.h"
#include "SolidToolController.h"
#include "SpatialCopilotController.h"
#include "SpatialCopilotLiveContextWiring.h"
#include "SurfaceFeatureEditBridge.h"
#include "SurfaceSubDController.h"
#include "SurfaceWave2Controller.h"
#include "SurfaceWorkflowController.h"
#include "TubeFrameController.h"
#include "viewer/VTKViewerWidget.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>
#include <TubeCAD/UI/Shell/ModernHeaderBar.h>
#include <surface/SurfaceToolSession.h>

#include <QPointer>
#include <QStringList>
#include <QUndoStack>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::AppShell {

SurfaceSubDController* installSurfaceSubDUi(
    const MainWindowWorkbenchRefs& r,
    ParametricHistoryController* historyCtrl,
    SelectOtherAndGestureController* selGestureCtrl,
    CadEvaluateAndSketchPlaneController* evalCtrl)
{
    Q_UNUSED(evalCtrl);
    if (!r.mainWindow || !r.fusionShell) return nullptr;

    auto* doc = r.partDocument ? *r.partDocument : nullptr;
    auto* undo = r.undoStack ? *r.undoStack : nullptr;
    auto* solidCtrl = r.solidToolController ? *r.solidToolController : nullptr;
    auto* tubeCtrl = r.tubeFrameController ? *r.tubeFrameController : nullptr;
    auto* sketchCtrl = r.sketchSessionController ? *r.sketchSessionController : nullptr;
    auto* persistCtrl = r.persistenceController ? *r.persistenceController : nullptr;

    auto* ctrl = new SurfaceSubDController(r.fusionShell, r.vtkWidget, doc, undo, r.mainWindow);
    auto* wfCtrl = new SurfaceWorkflowController(ctrl, r.fusionShell, r.vtkWidget, doc, undo, r.mainWindow);

    auto* ribbon = r.mainWindow->findChild<TubeCAD::UI::CommandManagerBarV2*>();
    auto* header = r.mainWindow->findChild<TubeCAD::UI::ModernHeaderBar*>();
    auto* sidebar = r.mainWindow->findChild<TubeCAD::UI::DualZoneSidebarPanel*>();
    auto* statusBar = r.mainWindow->findChild<TubeCAD::UI::EngineeringStatusBarV2*>();
    auto* copilot = r.mainWindow->findChild<TubeCAD::SpatialCopilotController*>();
    auto* sheetTriView = r.mainWindow->findChild<SheetMetalTriViewController*>();

    ctrl->setCommandManagerBar(ribbon);
    ctrl->setHeaderBar(header);
    ctrl->setSidebar(sidebar);
    ctrl->setStatusBar(statusBar);
    ctrl->setSelectionGestureController(selGestureCtrl);
    ctrl->setSpatialCopilotController(copilot);
    ctrl->setSolidToolController(solidCtrl);
    ctrl->setHistoryController(historyCtrl);
    if (tubeCtrl && tubeCtrl->session() && tubeCtrl->session()->scanState) {
        ctrl->setScanSessionState(tubeCtrl->session()->scanState);
    }

    // Wire INS-SF-03 & INS-SF-04 Workflow Controller (InspectionStrip, Keep-Out/WheelArch, ShrinkWrap, Thicken, Async Workers, Boss)
    wfCtrl->setViewportHost(r.vtkWidget);
    wfCtrl->setHeaderBar(header);
    wfCtrl->setSidebar(sidebar);
    wfCtrl->setStatusBar(statusBar);
    wfCtrl->setSolidToolController(solidCtrl);
    wfCtrl->setHistoryController(historyCtrl);
    wfCtrl->setSheetMetalTriViewController(sheetTriView);
    wfCtrl->setPersistenceController(persistCtrl);

    // Wire Surface Wave 2 companion controller via DI hooks (0 lines into SurfaceWorkflowController.cpp == 550)
    SurfaceWave2HostHooks w2Hooks;
    w2Hooks.session = ctrl->session();
    w2Hooks.partDoc = doc;
    w2Hooks.undoStack = undo;
    w2Hooks.modelingCards = ctrl->modelingCards();
    w2Hooks.workflowCards = wfCtrl->workflowCards();
    w2Hooks.thickenCard = wfCtrl->thickenCard();
    w2Hooks.cageOverlay = ctrl->overlay();
    w2Hooks.analysisOverlay = wfCtrl->analysisOverlay();
    w2Hooks.isInSubDEditMode = [ctrl]() { return ctrl->isInSubDEditMode(); };
    w2Hooks.enterSubDEditMode = [ctrl]() { return ctrl->enterSubDEditMode(-1); };
    w2Hooks.syncOverlayTopology = [ctrl]() { ctrl->syncOverlayTopology(); };
    w2Hooks.syncTriadToSelection = [ctrl]() { ctrl->setSelectedVertices(ctrl->session() ? ctrl->session()->selectedVertices : std::vector<int>{}); };
    w2Hooks.syncHeaderAndStatus = [ctrl]() { ctrl->syncHeaderAndStatus(); };
    w2Hooks.onCageEdited = [wfCtrl]() { wfCtrl->onCageEditedNotifyWorker(); };
    w2Hooks.hideSiblingCards = [ctrl, wfCtrl]() {
        if (wfCtrl) wfCtrl->hideAllWorkflowCards();
        if (ctrl && ctrl->modelingCards()) ctrl->modelingCards()->hideAllCards();
    };
    w2Hooks.openShrinkWrapCard = [wfCtrl]() { if (wfCtrl) wfCtrl->handleCommand(QStringLiteral("surf.shrink_wrap")); };
    w2Hooks.dismissGhost = [copilot]() { if (copilot) copilot->dismissGhostOnUserAction(); };
    w2Hooks.hideFoldSim = [sheetTriView]() { if (sheetTriView && sheetTriView->isFoldSimVisible()) sheetTriView->toggleFoldSim(false); };
    w2Hooks.refreshPartViews = [solidCtrl, historyCtrl, shell = r.fusionShell]() {
        if (solidCtrl) solidCtrl->forceRefreshViews();
        if (historyCtrl) historyCtrl->syncTreeAndTimelineState();
        if (shell) emit shell->sceneBrowserDataChanged();
    };
    w2Hooks.setPromptText = [shell = r.fusionShell](const QString& m) { if (shell) shell->setPromptText(m); };
    w2Hooks.commitConvertedResult = [ctrl](const TubeCAD::SurfaceBRep::BRepConversionResult& res, const QString& sha) {
        return ctrl && ctrl->commitConvertedResultFromWorker(res, sha);
    };

    auto* w2Ctrl = new SurfaceWave2Controller(std::move(w2Hooks), r.vtkWidget, r.mainWindow);
    w2Ctrl->setViewportHost(r.vtkWidget);
    w2Ctrl->setHeaderBar(header);
    w2Ctrl->connectSiblingCards();
    if (auto* solidPick = r.mainWindow->findChild<SolidDirectPickCoordinator*>()) {
        solidPick->setSurface3DCurveOverlay(w2Ctrl->curveOverlay());
    }
    if (sheetTriView) {
        QObject::connect(sheetTriView, &SheetMetalTriViewController::foldSimVisibilityChanged,
                         w2Ctrl, &SurfaceWave2Controller::onSheetMetalFoldSimVisibilityChanged);
    }

    ctrl->setWorkflowCommandHandler([wfCtrl, w2Ctrl](const QString& cid, bool checked) {
        if (w2Ctrl && w2Ctrl->handleCommand(cid, checked)) return true;
        if (w2Ctrl) w2Ctrl->hideAllWave2Cards();
        return wfCtrl && wfCtrl->handleCommand(cid, checked);
    });
    ctrl->setWorkflowShortcutHandler([wfCtrl](int qtKey) {
        return wfCtrl->handleShortcut(qtKey);
    });
    ctrl->setAsyncFinishHandler([wfCtrl, w2Ctrl]() {
        if (w2Ctrl && w2Ctrl->shouldHandleAsyncFinish()) {
            return w2Ctrl->startAsyncFinishConvert();
        }
        return wfCtrl->startAsyncFinishConvert();
    });
    ctrl->setCageEditedHandler([wfCtrl, w2Ctrl]() {
        wfCtrl->onCageEditedNotifyWorker();
        if (w2Ctrl) w2Ctrl->onHostCageEdited();
    });
    ctrl->setHasWorkflowCardCallback([wfCtrl, w2Ctrl]() {
        return (wfCtrl && wfCtrl->hasVisibleWorkflowCard()) || (w2Ctrl && w2Ctrl->hasVisibleWave2Card());
    });
    ctrl->setHideWorkflowCardsCallback([wfCtrl, w2Ctrl]() {
        if (wfCtrl) wfCtrl->hideAllWorkflowCards();
        if (w2Ctrl) w2Ctrl->hideAllWave2Cards();
    });

    QObject::connect(ctrl, &SurfaceSubDController::subDModeChanged,
                     wfCtrl, &SurfaceWorkflowController::onSubDModeChanged);
    QObject::connect(ctrl, &SurfaceSubDController::subDModeChanged,
                     w2Ctrl, &SurfaceWave2Controller::onSubDModeChanged);
    QObject::connect(ctrl, &SurfaceSubDController::subDFeatureCommitted,
                     w2Ctrl, [w2Ctrl](int) { w2Ctrl->syncDocumentCurvesToOverlay(); });
    if (doc) {
        QObject::connect(doc, &TubeCAD::Model::PartDocument::recomputeFinished, w2Ctrl, [ctrl, w2Ctrl]() {
            if (ctrl && !ctrl->isInSubDEditMode() && w2Ctrl) w2Ctrl->syncDocumentCurvesToOverlay();
        });
    }
    if (persistCtrl) {
        QObject::connect(persistCtrl, &ProjectPersistenceController::projectPathChanged, w2Ctrl, [w2Ctrl](const QString&) {
            if (w2Ctrl) w2Ctrl->syncDocumentCurvesToOverlay();
        });
    }
    QObject::connect(ctrl, &SurfaceSubDController::boxSmoothToggled,
                     wfCtrl, &SurfaceWorkflowController::syncBoxSmoothIndicator);
    QObject::connect(ctrl, &SurfaceSubDController::boxSmoothToggled,
                     w2Ctrl, [w2Ctrl](bool) { if (w2Ctrl) w2Ctrl->onBoxSmoothToggled(); });
    QObject::connect(ctrl, &SurfaceSubDController::subDSessionCancelled,
                     wfCtrl, &SurfaceWorkflowController::cancelActiveAsyncWorkers);
    QObject::connect(ctrl, &SurfaceSubDController::subDSessionCancelled,
                     w2Ctrl, &SurfaceWave2Controller::cancelActiveAsyncWorkers);
    QObject::connect(wfCtrl, &SurfaceWorkflowController::statusMessage,
                     r.fusionShell, &FusionShellController::statusMessage);
    QObject::connect(w2Ctrl, &SurfaceWave2Controller::statusMessage,
                     r.fusionShell, &FusionShellController::statusMessage);

    ctrl->setBeforeEnterSubDHook([solidCtrl, tubeCtrl, sketchCtrl, sheetTriView]() {
        if (solidCtrl && solidCtrl->hasActiveTool()) solidCtrl->cancelActiveTool();
        if (tubeCtrl && tubeCtrl->hasActiveTool()) tubeCtrl->cancelActiveTool();
        if (sketchCtrl && sketchCtrl->currentSketch()) sketchCtrl->onCloseSketch();
        if (sheetTriView && sheetTriView->isFoldSimVisible()) sheetTriView->toggleFoldSim(false);
    });

    // Persistence hooks: wait for async B-Rep/Trim/Split workers before Ctrl+S / Export STEP, default Q2 cachedBrepZ ON
    if (persistCtrl) {
        persistCtrl->setEmbedCachedBrepZDefault(true);
        persistCtrl->setSurfaceBeforeSaveHook([wfCtrl, w2Ctrl]() {
            const bool a = wfCtrl ? wfCtrl->waitForIdleBeforeSave(15000) : true;
            const bool b = w2Ctrl ? w2Ctrl->waitForIdleBeforeSave(15000) : true;
            return a && b;
        });
    }

    // Dual-theme sync & viewport resize (0 lines added to ModernShellWiring.cpp)
    const bool isDarkInit = r.fusionShell->currentThemeDisplayName().contains(QLatin1String("Dark"), Qt::CaseInsensitive);
    ctrl->applyTheme(isDarkInit);
    wfCtrl->applyTheme(isDarkInit);
    w2Ctrl->applyTheme(isDarkInit);
    QObject::connect(r.fusionShell, &FusionShellController::themeDisplayUpdated, ctrl, [ctrl, wfCtrl, w2Ctrl](const QString& name) {
        const bool dark = name.contains(QLatin1String("Dark"), Qt::CaseInsensitive);
        ctrl->applyTheme(dark);
        wfCtrl->applyTheme(dark);
        w2Ctrl->applyTheme(dark);
    });
    QObject::connect(r.fusionShell, &FusionShellController::viewportResized, wfCtrl, [wfCtrl, w2Ctrl](const QRect&) {
        wfCtrl->handleViewportResized();
        w2Ctrl->handleViewportResized();
    });
    QObject::connect(ctrl, &SurfaceSubDController::statusMessage, r.fusionShell, &FusionShellController::statusMessage);

    if (ribbon) {
        QObject::connect(ribbon, &TubeCAD::UI::CommandManagerBarV2::finishSubDRequested,
                         ctrl, &SurfaceSubDController::finishSubDSession);
    }
    if (sidebar) {
        QObject::connect(sidebar, &TubeCAD::UI::DualZoneSidebarPanel::entityKeepOutToggled, wfCtrl,
                         &SurfaceWorkflowController::onSidebarKeepOutToggled);
    }

    // Bridge ParametricHistoryController double-click / RMB edit & Re-attach Reference
    if (historyCtrl) {
        auto* editBridge = new SurfaceFeatureEditBridge(doc, historyCtrl, ctrl, r.mainWindow);
        QObject::connect(editBridge, &SurfaceFeatureEditBridge::statusMessage,
                         r.fusionShell, &FusionShellController::statusMessage);
        historyCtrl->setSurfaceEditHandler([editBridge](int fid) {
            return editBridge->handleEditFeatureIfSurface(fid);
        });
        historyCtrl->setReattachRefHandler([editBridge](int fid) {
            return editBridge->reattachMissingReference(fid);
        });
    }

    // Register all 17 Surface / Sub-D Ribbon commands + split sub-actions
    const QStringList surfaceCmds = {
        QStringLiteral("surf.new_or_finish"),
        QStringLiteral("surf.convert_settings"),
        QStringLiteral("surf.keep_open_shell"),
        QStringLiteral("surf.cancel_session"),
        QStringLiteral("surf.create_prim"),
        QStringLiteral("surf.create_plane"),
        QStringLiteral("surf.create_box"),
        QStringLiteral("surf.create_cylinder"),
        QStringLiteral("surf.create_loft"),
        QStringLiteral("surf.create_offset_wrap"),
        QStringLiteral("surf.smart_roi"),
        QStringLiteral("surf.auto_quad_wrap"),
        QStringLiteral("surf.edit_cage"),
        QStringLiteral("surf.quad_draw"),
        QStringLiteral("surf.loop_knife"),
        QStringLiteral("surf.bridge_fill"),
        QStringLiteral("surf.return_flange"),
        QStringLiteral("surf.crease_brush"),
        QStringLiteral("surf.live_symmetry"),
        QStringLiteral("surf.flatten_pin"),
        QStringLiteral("surf.keep_out"),
        QStringLiteral("surf.shrink_wrap"),
        QStringLiteral("surf.thicken"),
        QStringLiteral("surf.trim_split"),
        QStringLiteral("surf.overbuild_trim"),
        QStringLiteral("surf.split_panels"),
        QStringLiteral("surf.fairing_boss")
    };
    QPointer<TubeCAD::SpatialCopilotController> cmdCopPtr(copilot);
    for (const QString& cid : surfaceCmds) {
        r.fusionShell->registerCommand(cid, [ctrl, w2Ctrl, cid, cmdCopPtr](bool checked) {
            if (cmdCopPtr) cmdCopPtr->dismissGhostOnUserAction();
            if (w2Ctrl) w2Ctrl->hideAllWave2Cards();
            ctrl->handleCommand(cid, checked);
            if (w2Ctrl && cid == QLatin1String("surf.thicken")) w2Ctrl->syncThickenCardPowerShellUi();
        });
    }
    if (persistCtrl) {
        r.fusionShell->registerCommand(QStringLiteral("surf.export_step"), [persistCtrl, cmdCopPtr](bool) {
            if (cmdCopPtr) cmdCopPtr->dismissGhostOnUserAction();
            persistCtrl->exportPartStep();
        });
    }

    // Register 4 Wave 2 Ribbon flyout sub-actions + 6/6 live Wave 2 Command Finder [S] commands (0 new top-level Ribbon buttons)
    const QStringList wave2LiveCmds = {
        QStringLiteral("surf.create_torus"),
        QStringLiteral("surf.create_cone"),
        QStringLiteral("surf.draw_on_plane"),
        QStringLiteral("surf.extract_3d_curve"),
        QStringLiteral("surf.wave2.torus_cone"),
        QStringLiteral("surf.wave2.align_collinear"),
        QStringLiteral("surf.wave2.curve_deform"),
        QStringLiteral("surf.wave2.bake_lod"),
        QStringLiteral("surf.wave2.g2_match"),
        QStringLiteral("surf.wave2.dimension_subd")
    };
    for (const QString& wid : wave2LiveCmds) {
        r.fusionShell->registerCommand(wid, [w2Ctrl, wid, cmdCopPtr](bool checked) {
            if (cmdCopPtr) cmdCopPtr->dismissGhostOnUserAction();
            if (w2Ctrl) w2Ctrl->handleCommand(wid, checked);
        });
    }

    // Bidirectional live sync: SurfaceSubDController <-> SpatialCopilotController (0 lines added to SpatialCopilotController.cpp).
    auto syncingSurface = std::make_shared<bool>(false);
    QPointer<SurfaceSubDController> ctrlPtr(ctrl);
    QPointer<SurfaceWorkflowController> wfPtr(wfCtrl);
    QPointer<SurfaceWave2Controller> w2Ptr(w2Ctrl);
    QPointer<TubeCAD::SpatialCopilotController> copPtr(copilot);
    auto* wsDoc = copPtr ? copPtr->workspaceDocument() : nullptr;

    if (copPtr && wsDoc) {
        QObject::connect(ctrl, &SurfaceSubDController::subDFeatureCommitted, copPtr.data(),
                         [wsDoc, copPtr, syncingSurface](int featureId) {
            if (*syncingSurface || !wsDoc || !copPtr) return;
            syncSurfaceLiveContextToCopilot(*wsDoc, copPtr.data(), featureId);
        });
        QObject::connect(ctrl, &SurfaceSubDController::subDModeChanged, copPtr.data(),
                         [wsDoc, copPtr, syncingSurface](bool active) {
            if (*syncingSurface || !copPtr) return;
            if (active) copPtr->dismissGhostOnUserAction();
            if (wsDoc) syncSurfaceLiveContextToCopilot(*wsDoc, copPtr.data(), -1);
            else copPtr->refreshContextIndicators();
        });
        copPtr->appendSyncAllViewsCallback([ctrlPtr, wfPtr, w2Ptr, wsDoc, syncingSurface]() {
            if (!ctrlPtr || !wsDoc) return;
            *syncingSurface = true;
            if (ctrlPtr->isInSubDEditMode()) ctrlPtr->cancelSubDSession();
            if (wfPtr) wfPtr->hideAllWorkflowCards();
            if (w2Ptr) {
                w2Ptr->hideAllWave2Cards();
                w2Ptr->syncDocumentCurvesToOverlay();
            }
            ctrlPtr->refreshRibbonCommandStates();
            *syncingSurface = false;
        });
        if (sidebar) {
            QObject::connect(sidebar, &TubeCAD::UI::DualZoneSidebarPanel::entitySelected,
                             copPtr.data(), [wsDoc, copPtr, doc](const QString& id) {
                if (!copPtr || !wsDoc || !doc) return;
                if (id.startsWith(QLatin1String("surface_body_")) || id.startsWith(QLatin1String("surf_")) ||
                    id.startsWith(QLatin1String("subd_"))) {
                    const int numIdx = id.lastIndexOf(QLatin1Char('_'));
                    const int fid = (numIdx >= 0) ? id.mid(numIdx + 1).toInt() : -1;
                    syncSurfaceLiveContextToCopilot(*wsDoc, copPtr.data(), fid);
                } else if (id.startsWith(QLatin1String("body_"))) {
                    const int bid = id.mid(5).toInt();
                    if (const auto* body = doc->bodyRegistry().findBody(bid)) {
                        const auto* sf = doc->feature(body->sourceFeatureId);
                        const bool isSurfBody = body->kind == Model::BodyKind::SurfaceShell ||
                            dynamic_cast<const Model::SubDSurfaceFeature*>(sf) != nullptr ||
                            dynamic_cast<const Model::SurfaceTrimFeature*>(sf) != nullptr ||
                            dynamic_cast<const Model::SplitPanelsFeature*>(sf) != nullptr;
                        if (isSurfBody) {
                            syncSurfaceLiveContextToCopilot(*wsDoc, copPtr.data(), body->sourceFeatureId);
                        }
                    }
                }
            });
        }
    }

    ctrl->refreshRibbonCommandStates();

    // CRITICAL LIFO ORDER: install outermost EventFilter LAST after all other app filters
    ctrl->installEventFilterLifo();
    return ctrl;
}

} // namespace TubeCAD::AppShell
#else
namespace TubeCAD::AppShell {
SurfaceSubDController* installSurfaceSubDUi(
    const MainWindowWorkbenchRefs&, ParametricHistoryController*,
    SelectOtherAndGestureController*, CadEvaluateAndSketchPlaneController*) { return nullptr; }
} // namespace TubeCAD::AppShell
#endif
