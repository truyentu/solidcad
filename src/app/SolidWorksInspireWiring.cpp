// src/app/SolidWorksInspireWiring.cpp
#include "SolidWorksInspireWiring.h"

#include "CadEvaluateAndSketchPlaneController.h"
#include "DatumSelectionCoordinator.h"
#include "FinishedSketchViewportController.h"
#include "FusionShellController.h"
#include "MainWindow.h"
#include "MainWindowWorkbenchWiring.h"
#include "ModernShellWiring.h"
#include "ParametricHistoryController.h"
#include "ProjectPersistenceController.h"
#include "ScanDatumController.h"
#include "ScanPrepController.h"
#include "SelectOtherAndGestureController.h"
#include "SketchActiveToolIndicator.h"
#include "SketchConvertEdgeClickFilter.h"
#include "SketchFabController.h"
#include "SketchFastAssistant.h"
#include "SketchSessionController.h"
#include "SketchSlotPolyWorkbenchBridge.h"
#include "SolidDirectPickCoordinator.h"
#include "SolidFaceSketchCoordinator.h"
#include "SolidRaycastHelper.h"
#include "SolidToolController.h"
#include "StageB1SketchWiring.h"
#include "StageB2SolidDatumWiring.h"
#include "SurfaceSubDUiWiring.h"
#include "TubeFrameController.h"
#include "ViewAndShortcutController.h"
#include "WorkspaceStage2BWiring.h"

#include <QEvent>
#include <QMouseEvent>
#include <QObject>
#include <algorithm>

#ifdef TUBECAD_NEW_MODEL
#include "ui/FeatureTreeWidget.h"
#include "viewer/DatumPointOverlay.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/VTKViewerWidget.h"
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Shell/ParametricTimelineBar.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <vtkRenderer.h>
#endif

namespace TubeCAD::AppShell {

namespace {
#ifdef TUBECAD_NEW_MODEL
QString resolveBodyBrowserId(TubeCAD::Model::PartDocument* doc, int featureId, int bodyIdHint = -1)
{
    if (!doc) return QStringLiteral("feature_%1").arg(featureId);
    if (bodyIdHint >= 0) return QStringLiteral("body_%1").arg(bodyIdHint);
    for (const auto& b : doc->bodyRegistry().activeBodies()) {
        if (b.sourceFeatureId == featureId) return QStringLiteral("body_%1").arg(b.bodyId);
    }
    return QStringLiteral("feature_%1").arg(featureId);
}
#endif
} // namespace

void wireSolidWorksInspirePackages(const MainWindowWorkbenchRefs& r)
{
#ifdef TUBECAD_NEW_MODEL
    MainWindow* mw = r.mainWindow;
    if (!mw || !r.vtkWidget || !r.fusionShell || !r.partDocument || !*r.partDocument) return;

    auto statusCb = r.statusCallback;
    auto connectStatus = [mw, statusCb](auto* ctrl) {
        if (ctrl) {
            QObject::connect(ctrl, &std::remove_pointer_t<decltype(ctrl)>::statusMessage,
                             mw, [statusCb](const QString& m) { if (statusCb) statusCb(m); });
        }
    };

    FeatureTreeWidget* ft = r.featureTreeWidget ? *r.featureTreeWidget : nullptr;
    SketchSessionController* ss = r.sketchSessionController ? *r.sketchSessionController : nullptr;
    ReferencePlaneVisualizer* rpv = r.referencePlaneVisualizer ? *r.referencePlaneVisualizer : nullptr;
    TubeCAD::Model::PartDocument* doc = *r.partDocument;

    auto* viewCtrl = new ViewAndShortcutController(mw, r.vtkWidget, r.fusionShell, doc, ft, ss, rpv, mw);
    connectStatus(viewCtrl);

    auto* sketchFast = new SketchFastAssistant(
        doc, r.fusionShell, r.vtkWidget, ss,
        r.sketchFabController ? *r.sketchFabController : nullptr,
        r.sketchInteractorStyle ? r.sketchInteractorStyle->GetPointer() : nullptr,
        r.undoStack ? *r.undoStack : nullptr, mw);
    connectStatus(sketchFast);

    auto* solidPick = new SolidDirectPickCoordinator(
        doc, r.solidToolController ? *r.solidToolController : nullptr,
        r.fusionShell, r.vtkWidget, mw);
    if (r.tubeFrameController && *r.tubeFrameController) {
        solidPick->setTubeFrameController(*r.tubeFrameController);
    }
    connectStatus(solidPick);

    auto* historyCtrl = new ParametricHistoryController(
        doc, ft, r.fusionShell,
        r.solidToolController ? *r.solidToolController : nullptr,
        r.vtkWidget, r.undoStack ? *r.undoStack : nullptr, mw);
    connectStatus(historyCtrl);
    wireWorkspaceStage2B(r, historyCtrl, sketchFast);

    DatumSelectionCoordinator* dscEarly = (r.scanDatumController && *r.scanDatumController)
        ? (*r.scanDatumController)->selectionCoordinator() : nullptr;
    FinishedSketchViewportController::Deps fsvDeps;
    fsvDeps.vtkWidget = r.vtkWidget; fsvDeps.fusionShell = r.fusionShell;
    fsvDeps.partDocument = doc; fsvDeps.featureTree = ft;
    fsvDeps.sketchSession = ss; fsvDeps.sketchFab = r.sketchFabController ? *r.sketchFabController : nullptr;
    fsvDeps.solidController = r.solidToolController ? *r.solidToolController : nullptr;
    fsvDeps.solidPick = solidPick; fsvDeps.viewController = viewCtrl;
    fsvDeps.historyController = historyCtrl; fsvDeps.datumSelection = dscEarly;
    fsvDeps.referencePlaneVis = rpv;
    fsvDeps.persistenceController = r.persistenceController ? *r.persistenceController : nullptr;
    fsvDeps.isWorkbenchToolActive = [mw]() { return mw && mw->hasActiveWorkbenchTool(); };
    auto* finishedSketchCtrl = new FinishedSketchViewportController(std::move(fsvDeps), mw);
    solidPick->setViewportOverlays(finishedSketchCtrl->overlay(), rpv);
    connectStatus(finishedSketchCtrl);

    QObject::connect(viewCtrl, &ViewAndShortcutController::editFeatureRequestedFromBreadcrumb,
                     historyCtrl, &ParametricHistoryController::openEditFeatureCard);
    if (ss) {
        QObject::connect(historyCtrl, &ParametricHistoryController::timelineSketchEditRequested,
                         ss, &SketchSessionController::onEditSketch);
    }

    if (r.solidToolController && *r.solidToolController) {
        QObject::connect(*r.solidToolController, &SolidToolController::solidBodyUpdated, mw, [doc, viewCtrl]() {
            if (doc && !doc->features().empty() && doc->features().back()) viewCtrl->updateBreadcrumbsForFeature(doc->features().back()->id());
            else if (viewCtrl) viewCtrl->clearBreadcrumbs();
        });
    }

#ifdef TUBECAD_HAS_FUSION_SHELL
    if (r.sketchFabController && *r.sketchFabController && (*r.sketchFabController)->sketchToolState() &&
        r.tubeFrameController && *r.tubeFrameController) {
        TubeFrameController* tf = *r.tubeFrameController;
        (*r.sketchFabController)->sketchToolState()->externalShapesProvider = [tf]() {
            std::vector<TopoDS_Shape> shapes;
            if (tf && tf->session()) {
                for (const auto& m : tf->session()->assembly.members()) {
                    if (!m.activeShape().IsNull()) shapes.push_back(m.activeShape());
                }
            }
            return shapes;
        };
    }

    auto* selGestureCtrl = new SelectOtherAndGestureController(
        doc, r.fusionShell, r.vtkWidget, ft, ss,
        r.solidToolController ? *r.solidToolController : nullptr,
        r.tubeFrameController ? *r.tubeFrameController : nullptr,
        r.scanPrepController ? *r.scanPrepController : nullptr,
        r.undoStack ? *r.undoStack : nullptr, mw);
    selGestureCtrl->setHistoryController(historyCtrl);
    selGestureCtrl->setReferencePlaneVisualizer(rpv);
    finishedSketchCtrl->setSelectGestureController(selGestureCtrl);
    connectStatus(selGestureCtrl);

    auto* evalCtrl = new CadEvaluateAndSketchPlaneController(
        doc, r.fusionShell, r.vtkWidget,
        r.solidToolController ? *r.solidToolController : nullptr,
        r.tubeFrameController ? *r.tubeFrameController : nullptr, mw);
    connectStatus(evalCtrl);
    if (ss) {
        QObject::connect(ss, &SketchSessionController::sketchModeEntered, mw,
                         [fs = r.fusionShell, historyCtrl, evalCtrl, viewCtrl]() {
            historyCtrl->cancelEditIfActive();
            evalCtrl->closeEvalCardIfActive();
            if (fs) fs->hideFloatingCommandCard();
            if (viewCtrl) viewCtrl->syncConfirmationCorner();
        });
        QObject::connect(ss, &SketchSessionController::sketchModeExited,
                         evalCtrl, &CadEvaluateAndSketchPlaneController::reapplySectionClipIfActive);
    }
    if (r.fusionShell && r.fusionShell->viewportHud()) {
        auto* hud = r.fusionShell->viewportHud();
        QObject::connect(hud, &TubeCAD::UI::ViewportHudOverlay::section3DToggled, mw,
                         [evalCtrl](bool on) { evalCtrl->toggleSectionView3D(on); });
        QObject::connect(hud, &TubeCAD::UI::ViewportHudOverlay::massPropsClicked,
                         evalCtrl, &CadEvaluateAndSketchPlaneController::openMassPropertiesCard);
    }

    // Mutual cancellation across all FloatingCommandCard owners (Solid/Scan/Datum/Sketch/Tube <-> History Edit <-> Evaluate)
    ScanPrepController* spPtr = r.scanPrepController ? *r.scanPrepController : nullptr;
    ScanDatumController* sdPtr = r.scanDatumController ? *r.scanDatumController : nullptr;
    SketchFabController* sfPtr = r.sketchFabController ? *r.sketchFabController : nullptr;
    TubeFrameController* tfPtr = r.tubeFrameController ? *r.tubeFrameController : nullptr;
    historyCtrl->setBeforeOpenCardHook([evalCtrl, spPtr, sdPtr, sfPtr, tfPtr]() {
        evalCtrl->closeEvalCardIfActive();
        if (spPtr) spPtr->cancelActiveTool();
        if (sdPtr) sdPtr->cancelActiveTool();
        if (sfPtr) sfPtr->cancelActiveTool();
        if (tfPtr) tfPtr->cancelActiveTool();
    });
    evalCtrl->setBeforeOpenCardHook([historyCtrl, spPtr, sdPtr, sfPtr]() {
        historyCtrl->cancelEditIfActive();
        if (spPtr) spPtr->cancelActiveTool();
        if (sdPtr) sdPtr->cancelActiveTool();
        if (sfPtr) sfPtr->cancelActiveTool();
    });
    auto cancelHistoryAndEval = [historyCtrl, evalCtrl](const QString& cmd) {
        if (!cmd.isEmpty() && cmd != QLatin1String("eval.section_3d") && cmd != QLatin1String("eval.mass_props")) {
            historyCtrl->cancelEditIfActive();
            evalCtrl->closeEvalCardIfActive();
        }
    };
    if (r.solidToolController && *r.solidToolController && (*r.solidToolController)->coordinator())
        QObject::connect((*r.solidToolController)->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged, mw, cancelHistoryAndEval);
    if (tfPtr && tfPtr->coordinator())
        QObject::connect(tfPtr->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged, mw, cancelHistoryAndEval);
    if (r.fusionShell && r.fusionShell->ribbonBar()) {
        QObject::connect(r.fusionShell->ribbonBar(), &TubeCAD::UI::WorkflowRibbonBar::commandTriggered, mw,
                         [fs = r.fusionShell, historyCtrl, evalCtrl](const QString&) {
            auto* card = fs ? fs->floatingCommandCard() : nullptr;
            if (!card) return;
            if (card->commandId() != QLatin1String("history.edit_feature")) historyCtrl->cancelEditIfActive();
            if (card->commandId() != QLatin1String("eval.section_3d") &&
                card->commandId() != QLatin1String("eval.mass_props")) evalCtrl->closeEvalCardIfActive();
        });
    }

    // 3-Way Selection Synchronization: Scene Browser <-> Feature Tree <-> 3D Viewport <-> Timeline <-> Breadcrumbs
    DatumSelectionCoordinator* dsc = (r.scanDatumController && *r.scanDatumController)
        ? (*r.scanDatumController)->selectionCoordinator() : nullptr;

    auto selectFeatureEverywhere = [doc, ft, fs = r.fusionShell, dsc, viewCtrl, selGestureCtrl](int fId, int bodyIdHint = -1) {
        if (fId < 0) return;
        if (dsc) dsc->dismissPlaneToolbarOnly();
        if (ft) ft->selectFeatureItem(fId);
        if (fs && fs->sceneBrowser()) fs->sceneBrowser()->selectItemById(resolveBodyBrowserId(doc, fId, bodyIdHint));
        if (fs && fs->timelineBar()) fs->timelineBar()->setSelectedNode(QStringLiteral("feature_%1").arg(fId));
        if (viewCtrl) viewCtrl->updateBreadcrumbsForFeature(fId);
        if (selGestureCtrl) selGestureCtrl->setSelectedFeatureForInstant3D(fId);
    };

    SolidFaceSketchCoordinator::Deps sfcDeps;
    sfcDeps.partDocument = doc; sfcDeps.vtkWidget = r.vtkWidget;
    sfcDeps.datumSelection = dsc; sfcDeps.referencePlaneVis = rpv;
    sfcDeps.datumPointOverlay = sdPtr ? sdPtr->datumPointOverlay() : nullptr;
    sfcDeps.sketchSession = ss; sfcDeps.viewController = viewCtrl;
    sfcDeps.selectGestureController = selGestureCtrl; sfcDeps.finishedSketchController = finishedSketchCtrl;
    sfcDeps.isWorkbenchToolActive = [mw]() { return mw && mw->hasActiveWorkbenchTool(); };
    sfcDeps.isSketchModeActive = [ss]() { return ss && ss->currentSketch() != nullptr; };
    sfcDeps.selectFeatureEverywhere = selectFeatureEverywhere;
    sfcDeps.sliceStlOnFacePlane = [sdPtr](const TubeCAD::Geometry::Plane&, const QString&) {
        if (sdPtr) sdPtr->activateTool(QStringLiteral("datum.live_slice"));
    };
    sfcDeps.statusCallback = statusCb;
    auto* solidFaceCoord = new SolidFaceSketchCoordinator(std::move(sfcDeps), mw);
    QObject::connect(finishedSketchCtrl, &FinishedSketchViewportController::viewportSketchSelected,
                     mw, [solidFaceCoord](int) { solidFaceCoord->clearFaceSelection(); });

    QObject::connect(selGestureCtrl, &SelectOtherAndGestureController::instant3DCreatedFeature, mw,
                     [selectFeatureEverywhere](int newId) { selectFeatureEverywhere(newId, -1); });

    if (dsc) {
        QObject::connect(dsc, &DatumSelectionCoordinator::planeSelectionChanged, mw,
                         [viewCtrl, solidPick, selGestureCtrl](int plId) {
            if (viewCtrl) viewCtrl->setSelectedPlaneId(plId);
            if (solidPick) solidPick->applyPlaneSelection(plId);
            if (plId != 0 && selGestureCtrl) selGestureCtrl->setSelectedSolidFaceForInstant3D(std::nullopt);
        });
        QObject::connect(viewCtrl, &ViewAndShortcutController::breadcrumbPlaneActivated,
                         dsc, &DatumSelectionCoordinator::selectPlaneById);
        QObject::connect(dsc, &DatumSelectionCoordinator::viewportSelectOtherRequested,
                         selGestureCtrl, &SelectOtherAndGestureController::triggerSelectOtherAtPos);
        QObject::connect(dsc, &DatumSelectionCoordinator::sketchBrowserSelected, mw,
                         [ft, fs = r.fusionShell, viewCtrl, solidPick, selGestureCtrl, solidFaceCoord](int skId) {
            solidFaceCoord->clearFaceSelection();
            if (ft) ft->selectSketchItem(skId);
            if (fs && fs->timelineBar()) fs->timelineBar()->setSelectedNode(QStringLiteral("sketch_%1").arg(skId));
            if (viewCtrl) viewCtrl->updateBreadcrumbsForSketch(skId);
            if (solidPick) solidPick->applySketchSelection(skId);
            if (selGestureCtrl) selGestureCtrl->setSelectedSketchForInstant3D(skId);
        });
        QObject::connect(dsc, &DatumSelectionCoordinator::solidOrFeatureBrowserSelected, mw,
                         [doc, selectFeatureEverywhere, solidPick, solidFaceCoord](int fId, int bId) {
            solidFaceCoord->clearFaceSelection();
            if (fId < 0 && bId >= 0 && doc) {
                for (const auto& b : doc->bodyRegistry().activeBodies()) {
                    if (b.bodyId == bId) { fId = b.sourceFeatureId; break; }
                }
            }
            if (fId >= 0) {
                selectFeatureEverywhere(fId, bId);
                if (solidPick) solidPick->applyFeatureBodySelection(fId);
            }
        });
        QObject::connect(dsc, &DatumSelectionCoordinator::viewportSolidBodyClicked, mw,
                         [solidFaceCoord](const QPoint& vpPos, int vx, int vy) {
            solidFaceCoord->handleSolidBodyClicked(vpPos, vx, vy);
        });
    }

    if (ft) {
        QObject::connect(ft, &FeatureTreeWidget::sketchSelected, mw,
                         [fs = r.fusionShell, dsc, solidPick, selGestureCtrl, solidFaceCoord](TubeCAD::Model::Sketch* sk) {
            if (!sk) return;
            solidFaceCoord->clearFaceSelection();
            if (dsc) dsc->dismissPlaneToolbarOnly();
            if (fs && fs->sceneBrowser()) fs->sceneBrowser()->selectItemById(QStringLiteral("sketch_%1").arg(sk->id()));
            if (fs && fs->timelineBar()) fs->timelineBar()->setSelectedNode(QStringLiteral("sketch_%1").arg(sk->id()));
            if (solidPick) solidPick->applySketchSelection(sk->id());
            if (selGestureCtrl) selGestureCtrl->setSelectedSketchForInstant3D(sk->id());
        });
        QObject::connect(ft, &FeatureTreeWidget::featureSelected, mw,
                         [doc, fs = r.fusionShell, dsc, selGestureCtrl, solidPick, solidFaceCoord](TubeCAD::Model::IFeature* f) {
            if (!f) return;
            solidFaceCoord->clearFaceSelection();
            if (dsc) dsc->dismissPlaneToolbarOnly();
            if (fs && fs->sceneBrowser()) fs->sceneBrowser()->selectItemById(resolveBodyBrowserId(doc, f->id()));
            if (fs && fs->timelineBar()) fs->timelineBar()->setSelectedNode(QStringLiteral("feature_%1").arg(f->id()));
            if (selGestureCtrl) selGestureCtrl->setSelectedFeatureForInstant3D(f->id());
            if (solidPick) solidPick->applyFeatureBodySelection(f->id());
        });
    }

    // Pre-selection & Roll Cage Tube Browser Post-selection into SolidToolController & TubeFrameController
    auto lastTubeMemberId = std::make_shared<int>(-1);
    if (r.fusionShell && r.fusionShell->sceneBrowser()) {
        auto* sb = r.fusionShell->sceneBrowser();
        QObject::connect(sb, &TubeCAD::UI::SceneBrowserPanel::itemSelected, mw,
                         [solidPick, tfPtr, lastTubeMemberId](const QString& itemId) {
            if (itemId.startsWith(QLatin1String("tubeframe_"))) {
                bool ok = false;
                const int mId = itemId.mid(10).toInt(&ok);
                if (ok && mId > 0) {
                    *lastTubeMemberId = mId;
                    if (solidPick) solidPick->applyTubeMemberSelection(mId);
                    if (tfPtr && tfPtr->hasActiveTool()) tfPtr->pickTubeMemberById(mId);
                }
            }
        });
        QObject::connect(sb, &TubeCAD::UI::SceneBrowserPanel::itemDoubleClicked, mw,
                         [doc, historyCtrl](const QString& itemId) {
            if (itemId.startsWith(QLatin1String("feature_"))) {
                historyCtrl->openEditFeatureCard(itemId.mid(8).toInt());
            } else if (itemId.startsWith(QLatin1String("body_")) && doc) {
                const int bid = itemId.mid(5).toInt();
                for (const auto& b : doc->bodyRegistry().activeBodies()) {
                    if (b.bodyId == bid && b.sourceFeatureId >= 0) { historyCtrl->openEditFeatureCard(b.sourceFeatureId); break; }
                }
            }
        });
        QObject::connect(sb, &TubeCAD::UI::SceneBrowserPanel::itemContextMenuRequested,
                         historyCtrl, &ParametricHistoryController::showBrowserContextMenu);
    }
    if (r.solidToolController && *r.solidToolController && (*r.solidToolController)->coordinator()) {
        QObject::connect((*r.solidToolController)->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged, mw,
                         [ft, rpv, selGestureCtrl, solidPick, lastTubeMemberId](const QString& cmd) {
            if (cmd.isEmpty() || !solidPick) return;
            if (ft && ft->currentItem()) {
                const QString t = ft->currentItem()->data(0, Qt::UserRole + 1).toString();
                if (t == QLatin1String("Sketch")) {
                    if (auto* sk = static_cast<TubeCAD::Model::Sketch*>(ft->currentItem()->data(0, Qt::UserRole).value<void*>())) {
                        solidPick->applySketchSelection(sk->id());
                    }
                } else if (t == QLatin1String("Plane")) {
                    const int plId = ft->currentItem()->data(0, Qt::UserRole).toInt();
                    if (plId != 0) solidPick->applyPlaneSelection(plId);
                } else if (!t.isEmpty()) {
                    const int fid = ft->currentItem()->data(0, Qt::UserRole).toInt();
                    if (fid > 0) solidPick->applyFeatureBodySelection(fid);
                }
            }
            if (selGestureCtrl && selGestureCtrl->selectedFeatureId() > 0) {
                solidPick->applyFeatureBodySelection(selGestureCtrl->selectedFeatureId());
            }
            if (rpv && rpv->selectedPlaneId() != 0) {
                solidPick->applyPlaneSelection(rpv->selectedPlaneId());
            }
            if (*lastTubeMemberId > 0 && cmd == QLatin1String("part.extrude")) {
                solidPick->applyTubeMemberSelection(*lastTubeMemberId);
            }
        });
    }
    if (r.tubeFrameController && *r.tubeFrameController && (*r.tubeFrameController)->coordinator()) {
        TubeFrameController* tf = *r.tubeFrameController;
        QObject::connect(tf->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged, mw,
                         [tf, lastTubeMemberId](const QString& cmd) {
            if (!cmd.isEmpty() && *lastTubeMemberId > 0) tf->pickTubeMemberById(*lastTubeMemberId);
        });
    }

    QObject::connect(selGestureCtrl, &SelectOtherAndGestureController::planeCandidatePicked, mw, [ss, dsc](int plId) {
        if (ss && ss->isPendingPlaneSelection()) ss->onPlaneSelected(plId);
        else if (dsc) dsc->selectPlaneById(plId);
    });
    QObject::connect(selGestureCtrl, &SelectOtherAndGestureController::featureCandidatePicked, mw, [selectFeatureEverywhere](int fId) {
        selectFeatureEverywhere(fId, -1);
    });
    QObject::connect(historyCtrl, &ParametricHistoryController::timelineNodeSelected, mw,
                     [ft, fs = r.fusionShell, viewCtrl, selectFeatureEverywhere](const QString& nid) {
        if (nid.startsWith(QLatin1String("feature_"))) {
            selectFeatureEverywhere(nid.mid(8).toInt(), -1);
        } else if (nid.startsWith(QLatin1String("sketch_"))) {
            const int skId = nid.mid(7).toInt();
            if (ft) ft->selectSketchItem(skId);
            if (fs && fs->sceneBrowser()) fs->sceneBrowser()->selectItemById(nid);
            if (viewCtrl) viewCtrl->updateBreadcrumbsForSketch(skId);
        }
    });

    QObject::connect(selGestureCtrl, &SelectOtherAndGestureController::gestureCommandDispatched,
                     mw, [fs = r.fusionShell, ss](const QString& cmd) {
        if (cmd == QLatin1String("sketch.finish")) {
            if (ss) ss->onCloseSketch();
        } else if (fs) {
            fs->triggerCommand(cmd);
        }
    });

    r.fusionShell->registerCommand(QStringLiteral("sketch.centerline"), [sketchFast](bool) { sketchFast->activateCenterlineTool(); });
    r.fusionShell->registerCommand(QStringLiteral("sketch.center_rect"), [sketchFast](bool) { sketchFast->activateCenterRectTool(); });
    r.fusionShell->registerCommand(QStringLiteral("sketch.three_pt_rect"), [sketchFast](bool) { sketchFast->activateThreePtRectTool(); });
    r.fusionShell->registerCommand(QStringLiteral("sketch.rect_flyout"), [sketchFast](bool) { sketchFast->showRectangleFlyoutMenu(); });
    r.fusionShell->registerCommand(QStringLiteral("sketch.power_trim"), [sketchFast](bool) { sketchFast->activatePowerTrimTool(); });
    r.fusionShell->registerCommand(QStringLiteral("sketch.normal_to"), [viewCtrl](bool) { viewCtrl->triggerNormalTo(); });

    r.fusionShell->registerCommand(QStringLiteral("part.select_other"), [selGestureCtrl](bool) { selGestureCtrl->triggerSelectOtherAtCursor(); });
    r.fusionShell->registerCommand(QStringLiteral("part.instant3d"), [selGestureCtrl](bool checked) { selGestureCtrl->setInstant3DEnabled(checked); });
    r.fusionShell->registerCommand(QStringLiteral("eval.section_3d"), [evalCtrl](bool checked) { evalCtrl->toggleSectionView3D(checked); });
    r.fusionShell->registerCommand(QStringLiteral("eval.mass_props"), [evalCtrl](bool) { evalCtrl->openMassPropertiesCard(); });

    if (r.solidToolController && *r.solidToolController) {
        SolidToolController* sc = *r.solidToolController;
        r.fusionShell->registerCommand(QStringLiteral("part.rib"), [sc](bool) { sc->activateTool(QStringLiteral("part.rib")); });
    }
    if (r.tubeFrameController && *r.tubeFrameController) {
        TubeFrameController* tc = *r.tubeFrameController;
        r.fusionShell->registerCommand(QStringLiteral("tube.end_cap"), [tc](bool) { tc->activateTool(QStringLiteral("tube.end_cap")); });
    }
    if (r.sketchFabController && *r.sketchFabController) {
        SketchFabController* sf = *r.sketchFabController;
        sf->setBeforeActivateHook([sketchFast]() { sketchFast->clearCustomTool(); });
        r.fusionShell->registerCommand(QStringLiteral("sketch.convert_entities"), [sf, vtk = r.vtkWidget](bool) {
            if (vtk) vtk->setFeatureShapeVisible(true);
            sf->activateTool(QStringLiteral("sketch.convert_entities"));
        });
        r.fusionShell->registerCommand(QStringLiteral("sketch.intersection_curve"), [sf, vtk = r.vtkWidget](bool) {
            if (vtk) vtk->setFeatureShapeVisible(true);
            sf->activateTool(QStringLiteral("sketch.intersection_curve"));
        });
        r.fusionShell->registerCommand(QStringLiteral("sketch.fillet_2d"), [sf](bool) { sf->activateTool(QStringLiteral("sketch.fillet_2d")); });
        r.fusionShell->registerCommand(QStringLiteral("sketch.chamfer_2d"), [sf](bool) { sf->activateTool(QStringLiteral("sketch.chamfer_2d")); });
        r.fusionShell->registerCommand(QStringLiteral("sketch.mirror_2d"), [sf](bool) { sf->activateTool(QStringLiteral("sketch.mirror_2d")); });
        r.fusionShell->registerCommand(QStringLiteral("sketch.pattern_2d"), [sf](bool) { sf->activateTool(QStringLiteral("sketch.pattern_2d")); });
        installSketchConvertEdgeClickFilter(r.vtkWidget, sf, doc, statusCb, mw);
    }

    auto* sketchToolInd = new SketchActiveToolIndicator(
        r.vtkWidget, r.fusionShell ? r.fusionShell->ribbonBar() : nullptr,
        r.sketchInteractorStyle ? r.sketchInteractorStyle->GetPointer() : nullptr, mw);
    sketchToolInd->bindExtendedControllers(
        r.fusionShell, ss, sketchFast,
        r.sketchFabController ? *r.sketchFabController : nullptr,
        r.undoStack ? *r.undoStack : nullptr);
    connectStatus(sketchToolInd);
    installSlotPolyWorkbenchBridge(
        r.vtkWidget, r.fusionShell, ss,
        r.sketchFabController ? *r.sketchFabController : nullptr,
        r.undoStack ? *r.undoStack : nullptr, statusCb, mw);
    installModernShellV2(r, viewCtrl, historyCtrl, evalCtrl, dsc);
    wireStageB1SketchEnhancements(r, sketchFast);
    wireStageB2SolidAndDatum(r, selGestureCtrl, evalCtrl);
    installSurfaceSubDUi(r, historyCtrl, selGestureCtrl, evalCtrl);
#endif
#else
    Q_UNUSED(r);
#endif
}

} // namespace TubeCAD::AppShell
