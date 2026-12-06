/**
 * @file MainWindowWorkbenchWiring.cpp
 * @brief Implements MainWindow docks, controllers/undo setup, Fusion ribbon bindings, and signal wiring
 */

#include "MainWindowWorkbenchWiring.h"

#include "BentStepWorkflowController.h"
#include "DatumSelectionCoordinator.h"
#include "FusionShellController.h"
#include "MainWindow.h"
#include "ProjectPersistenceController.h"
#include "ScanDatumController.h"
#include "ScanPrepController.h"
#include "SegmentWorkflowController.h"
#include "SketchConstraintController.h"
#include "SketchFabController.h"
#include "SketchSessionController.h"
#include "SolidToolController.h"
#include "SolidWorksInspireWiring.h"
#include "SolidWorksPayloadController.h"
#include "StlImportController.h"
#include "TubeFrameController.h"
#include "TubePanelController.h"
#include "core/datum/DatumManager.h"
#include "core/occt/RollCageProject.h"
#include "ui/DatumPanel.h"
#include "ui/RollCageDock.h"
#include "ui/SketchToolbar.h"
#include "ui/TubeFeatureListPanel.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/SegmentManager.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/VTKViewerWidget.h"
#include "viewer/VtkStlLoader.h"

#include <QAction>
#include <QTabBar>
#include <QDockWidget>
#include <QFileInfo>
#include <QHash>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QObject>
#include <QShortcut>
#include <QTabWidget>
#include <QUndoStack>

#include <memory>
#include <type_traits>
#include <utility>

#ifdef TUBECAD_NEW_MODEL
#include "ui/FeaturePropertyPanel.h"
#include "ui/FeatureTreeWidget.h"
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#endif

namespace TubeCAD::AppShell {

void setupMainWindowDocks(MainWindowWorkbenchRefs& r)
{
    MainWindow* mw = r.mainWindow;
    if (!mw) return;

    *r.sceneBrowserDock = r.fusionShell ? r.fusionShell->buildSceneBrowserDock() : nullptr;
    if (*r.sceneBrowserDock) mw->addDockWidget(Qt::LeftDockWidgetArea, *r.sceneBrowserDock);

    *r.propertiesDock = new QDockWidget(QObject::tr("Properties"), mw);
    (*r.propertiesDock)->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    (*r.propertiesDock)->setWidget(new QLabel(QObject::tr("Select an entity in the Scene Browser or Viewport.")));
    mw->addDockWidget(Qt::RightDockWidgetArea, *r.propertiesDock); (*r.propertiesDock)->hide();

    *r.tubeFeatureListDock = new QDockWidget(QObject::tr("Tube Feature Correspondence"), mw);
    (*r.tubeFeatureListDock)->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    *r.tubeFeatureListPanel = new TubeFeatureListPanel(*r.tubeFeatureListDock);
    (*r.tubeFeatureListDock)->setWidget(*r.tubeFeatureListPanel);
    mw->addDockWidget(Qt::RightDockWidgetArea, *r.tubeFeatureListDock); (*r.tubeFeatureListDock)->hide();
    QObject::connect(*r.tubeFeatureListPanel, &TubeFeatureListPanel::featureSelected, mw, [vtk = r.vtkWidget](const QString& id) {
#ifdef TUBECAD_NEW_MODEL
        if (vtk) vtk->highlightFeature(id);
#else
        Q_UNUSED(vtk); Q_UNUSED(id);
#endif
    });

#ifdef TUBECAD_NEW_MODEL
    *r.partDocument = new TubeCAD::Model::PartDocument(mw);
    (*r.partDocument)->setName(QStringLiteral("Untitled"));
    *r.sketchVisualizer = new SketchVisualizer(r.vtkWidget->getRenderer(), mw);
    *r.referencePlaneVisualizer = new ReferencePlaneVisualizer(r.vtkWidget->getRenderer(), mw);
    (*r.referencePlaneVisualizer)->setPartDocument(*r.partDocument);
    (*r.referencePlaneVisualizer)->setVisible(true);

    *r.sketchInteractorStyle = vtkSmartPointer<SketchInteractorStyle>::New();
    (*r.sketchInteractorStyle)->SetDefaultRenderer(r.vtkWidget->getRenderer());
    (*r.sketchInteractorStyle)->SetVisualizer(*r.sketchVisualizer);

    *r.featureTreeDock = new QDockWidget(QObject::tr("Feature Tree"), mw);
    (*r.featureTreeDock)->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    *r.featureTreeWidget = new FeatureTreeWidget(*r.featureTreeDock);
    (*r.featureTreeWidget)->setMinimumWidth(200);
    (*r.featureTreeDock)->setWidget(*r.featureTreeWidget);
    mw->addDockWidget(Qt::LeftDockWidgetArea, *r.featureTreeDock);

    *r.featurePropertyDock = new QDockWidget(QObject::tr("Feature Properties"), mw);
    (*r.featurePropertyDock)->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    *r.featurePropertyPanel = new FeaturePropertyPanel(*r.featurePropertyDock);
    (*r.featurePropertyPanel)->setMinimumWidth(200);
    (*r.featurePropertyDock)->setWidget(*r.featurePropertyPanel);
    mw->addDockWidget(Qt::RightDockWidgetArea, *r.featurePropertyDock); (*r.featurePropertyDock)->hide();
#endif

    *r.rollCageDock = new RollCageDock(mw);
    RollCageDock* rcDock = *r.rollCageDock;
    rcDock->setWindowTitle(QObject::tr("Roll Cage"));
    rcDock->setMinimumWidth(240);
    rcDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    mw->addDockWidget(Qt::LeftDockWidgetArea, rcDock);
    rcDock->setRenderer(r.vtkWidget->getRenderer());
    rcDock->setViewerWidget(r.vtkWidget);
    rcDock->setProject(r.rollCageProject);
#ifdef TUBECAD_NEW_MODEL
    rcDock->hideAllDatumPlanes();
#endif

    auto statusCb = r.statusCallback;
    QObject::connect(r.vtkWidget, &VTKViewerWidget::pointPicked, mw, [mw, rcDock](double x, double y, double z) {
        if (rcDock && !mw->hasActiveWorkbenchTool()) rcDock->onPointPickedFromMesh(x, y, z);
    });
    QObject::connect(r.vtkWidget, &VTKViewerWidget::actorPicked, rcDock, &RollCageDock::onActorPicked);
    QObject::connect(r.vtkWidget, &VTKViewerWidget::pickedPointDragged, rcDock, &RollCageDock::onPickedPointDragged);
    QObject::connect(rcDock, &RollCageDock::newProjectRequested, mw, [statusCb]() { if (statusCb) statusCb(QObject::tr("New Roll Cage project created")); });
    QObject::connect(rcDock, &RollCageDock::statusMessage, mw, [statusCb](const QString& m) { if (statusCb) statusCb(m); });
    QObject::connect(rcDock, &RollCageDock::errorMessage, mw, [mw, statusCb](const QString& e) {
        QMessageBox::warning(mw, QObject::tr("Roll Cage Error"), e);
        if (statusCb) statusCb(QObject::tr("Error: %1").arg(e));
    });

    mw->setTabPosition(Qt::LeftDockWidgetArea, QTabWidget::North);
    if (*r.sceneBrowserDock) {
#ifdef TUBECAD_NEW_MODEL
        if (*r.featureTreeDock) mw->tabifyDockWidget(*r.sceneBrowserDock, *r.featureTreeDock);
#endif
        if (rcDock) mw->tabifyDockWidget(*r.sceneBrowserDock, rcDock);
        (*r.sceneBrowserDock)->raise();
        for (QTabBar* tb : mw->findChildren<QTabBar*>()) {
            tb->setElideMode(Qt::ElideNone);
            tb->setUsesScrollButtons(false);
        }
        mw->resizeDocks({*r.sceneBrowserDock}, {308}, Qt::Horizontal);
    }
}

void setupMainWindowControllersAndUndo(MainWindowWorkbenchRefs& r)
{
    MainWindow* mw = r.mainWindow;
    if (!mw) return;

    *r.undoStack = new QUndoStack(mw);
    QUndoStack* undo = *r.undoStack;
    undo->setUndoLimit(100);
    *r.undoAction = undo->createUndoAction(mw, QObject::tr("&Undo")); (*r.undoAction)->setShortcuts(QKeySequence::Undo);
    *r.redoAction = undo->createRedoAction(mw, QObject::tr("&Redo")); (*r.redoAction)->setShortcuts(QKeySequence::Redo);

    auto* editMenu = new QMenu(QObject::tr("&Edit"), mw);
    editMenu->addAction(*r.undoAction); editMenu->addAction(*r.redoAction);
    const QList<QAction*> actions = mw->menuBar()->actions();
    if (actions.size() > 1) mw->menuBar()->insertMenu(actions.at(1), editMenu); else mw->menuBar()->addMenu(editMenu);

    auto statusCb = r.statusCallback;
    QObject::connect(undo, &QUndoStack::canUndoChanged, mw, [undo, statusCb](bool can) { if (can && statusCb) statusCb(QStringLiteral("Can undo: %1").arg(undo->undoText())); });
    QObject::connect(undo, &QUndoStack::canRedoChanged, mw, [undo, statusCb](bool can) { if (can && statusCb) statusCb(QStringLiteral("Can redo: %1").arg(undo->redoText())); });
    QObject::connect(undo, &QUndoStack::cleanChanged, mw, [mw](bool clean) {
        QString title = mw->windowTitle();
        if (clean) title.remove(QStringLiteral(" *")); else if (!title.endsWith(QStringLiteral(" *"))) title += QStringLiteral(" *");
        mw->setWindowTitle(title);
    });
    if (r.vtkWidget) r.vtkWidget->setUndoStack(undo);
    if (r.segmentController) r.segmentController->setUndoStack(undo);

#ifdef TUBECAD_NEW_MODEL
    *r.solidToolController = new SolidToolController(*r.partDocument, r.fusionShell, r.vtkWidget, *r.featureTreeWidget, undo, mw);
    *r.scanPrepController = new ScanPrepController(*r.partDocument, r.fusionShell, r.vtkWidget, r.stlLoader, *r.referencePlaneVisualizer, undo, mw);
#ifdef TUBECAD_HAS_FUSION_SHELL
    (*r.solidToolController)->setScanSessionState((*r.scanPrepController)->sessionState());
    QObject::connect(*r.scanPrepController, &ScanPrepController::scanBvhReady, *r.solidToolController, &SolidToolController::onScanBvhReady);
#endif
    *r.scanDatumController = new ScanDatumController(*r.partDocument, r.rollCageProject ? r.rollCageProject->datumManager() : nullptr,
        r.fusionShell, r.vtkWidget, *r.referencePlaneVisualizer, *r.scanPrepController, undo, mw);
    *r.sketchFabController = new SketchFabController(*r.partDocument, r.fusionShell, r.vtkWidget, *r.sketchVisualizer,
        *r.sketchInteractorStyle, *r.sketchConstraintController, r.sketchToolbar, *r.scanPrepController, undo, mw);
    *r.tubeFrameController = new TubeFrameController(r.fusionShell, r.vtkWidget, undo, mw);
    (*r.tubeFrameController)->setPartDocument(*r.partDocument);
#ifdef TUBECAD_HAS_FUSION_SHELL
    (*r.tubeFrameController)->setScanSessionState((*r.scanPrepController)->sessionState());
    QObject::connect(*r.scanPrepController, &ScanPrepController::scanBvhReady, *r.tubeFrameController, &TubeFrameController::onScanBvhReady);
#endif
    (*r.scanPrepController)->setPolygonCountUpdater(r.polygonCountCallback);

    SolidToolController* st = *r.solidToolController; ScanPrepController* sp = *r.scanPrepController;
    ScanDatumController* sd = *r.scanDatumController; SketchFabController* sf = *r.sketchFabController;
    TubeFrameController* tf = *r.tubeFrameController;
    auto cancelOthers = [mw, st, sp, sd, sf, tf](QObject* keep) {
        if (mw) { mw->onTogglePicking(false); mw->onToggleSnap(false); }
        if (sd && keep != sd) sd->dismissPlaneContextUi();
        if (keep != st && st) st->cancelActiveTool();
        if (keep != sp && sp) sp->cancelActiveTool();
        if (keep != sd && sd) sd->cancelActiveTool();
        if (keep != sf && sf) sf->cancelActiveTool();
        if (keep != tf && tf) tf->cancelActiveTool();
    };
    st->setBeforeActivateHook([st, cancelOthers]() { cancelOthers(st); });
    sp->setBeforeActivateHook([sp, cancelOthers]() { cancelOthers(sp); });
    sd->setBeforeActivateHook([sd, cancelOthers]() { cancelOthers(sd); });
    sf->setBeforeActivateHook([sf, cancelOthers]() { cancelOthers(sf); });
    tf->setBeforeActivateHook([tf, cancelOthers]() { cancelOthers(tf); });

    SketchSessionController::Deps sDeps;
    sDeps.parentWidget = mw; sDeps.vtkWidget = r.vtkWidget; sDeps.fusionShell = r.fusionShell;
    sDeps.sketchToolbar = r.sketchToolbar; sDeps.partDocument = *r.partDocument;
    sDeps.featureTreeWidget = *r.featureTreeWidget; sDeps.referencePlaneVisualizer = *r.referencePlaneVisualizer;
    sDeps.sketchVisualizer = *r.sketchVisualizer; sDeps.sketchFabController = sf;
    sDeps.sketchInteractorStyle = *r.sketchInteractorStyle;
    sDeps.cancelActiveToolsCallback = [cancelOthers]() { cancelOthers(nullptr); };
    *r.sketchSessionController = new SketchSessionController(std::move(sDeps), mw);

    sd->attachSelectionWorkbench(
        *r.featureTreeWidget, *r.sketchSessionController,
        [mw]() { return mw && mw->hasActiveWorkbenchTool(); },
        [ss = *r.sketchSessionController]() { return ss && ss->currentSketch() != nullptr; });
#ifdef TUBECAD_HAS_FUSION_SHELL
    sf->setExternalDatumProviders(
        [sd]() { return sd ? sd->externalDatumPoints() : std::vector<TubeCAD::App::ExternalDatumPoint3D>{}; },
        [sd]() { return sd ? sd->externalDatumAxes() : std::vector<TubeCAD::App::ExternalDatumAxis3D>{}; });
#endif
#endif

    StlImportController::Deps stlDeps;
    stlDeps.parentWidget = mw; stlDeps.vtkWidget = r.vtkWidget; stlDeps.stlLoader = r.stlLoader;
    stlDeps.progressBar = r.progressBar; stlDeps.fusionShell = r.fusionShell; stlDeps.tubePanelController = r.tubePanelController;
    stlDeps.statusCallback = r.statusCallback; stlDeps.polygonCountCallback = r.polygonCountCallback;
    stlDeps.windowTitleCallback = [mw](const QString& t) { mw->setWindowTitle(t); };
    stlDeps.clearScanStateCallback = [sd = *r.scanDatumController, sp = *r.scanPrepController, tf = *r.tubeFrameController]() {
        if (sd) sd->clearDatumOverlay();
        if (sp) sp->clearScanState();
        if (tf) tf->clearScanDfmState();
    };
    *r.stlImportController = new StlImportController(std::move(stlDeps), mw);

    ProjectPersistenceController::Deps d;
    d.parentWidget = mw; d.vtkWidget = r.vtkWidget; d.stlLoader = r.stlLoader;
    d.segmentManager = r.segmentManager; d.rollCageProject = r.rollCageProject;
    d.tubePanelController = r.tubePanelController; d.segmentController = r.segmentController;
    d.fusionShell = r.fusionShell; d.undoStack = undo;
#ifdef TUBECAD_NEW_MODEL
    d.partDocument = *r.partDocument; d.featureTreeWidget = *r.featureTreeWidget; d.featurePropertyPanel = *r.featurePropertyPanel;
    d.referencePlaneVisualizer = *r.referencePlaneVisualizer; d.scanPrepController = *r.scanPrepController; d.scanDatumController = *r.scanDatumController; d.tubeFrameController = *r.tubeFrameController;
#endif
    StlImportController* stlCtrl = *r.stlImportController;
    d.currentStlPathProvider = [stlCtrl]() { return stlCtrl ? stlCtrl->currentFilePath() : QString(); };
    d.loadStlCallback = [mw](const QString& path) { mw->loadSTLFile(path); };
    d.clearScanStateCallback = [stlCtrl, sd = *r.scanDatumController, sp = *r.scanPrepController,
                                tf = *r.tubeFrameController, polyCb = r.polygonCountCallback]() {
        if (stlCtrl) stlCtrl->clearCurrentFilePath();
        if (sd) sd->clearDatumOverlay();
        if (sp) sp->clearScanState();
        if (tf) tf->clearScanDfmState();
        if (polyCb) polyCb(0, 0, false);
    };
    d.beforeProjectReloadCallback = [tf = *r.tubeFrameController, sf = *r.sketchFabController, sd = *r.scanDatumController,
                                     sp = *r.scanPrepController, st = *r.solidToolController, ss = *r.sketchSessionController
#ifdef TUBECAD_NEW_MODEL
                                     , fp = *r.featurePropertyPanel, ft = *r.featureTreeWidget
#endif
                                     ]() {
#ifdef TUBECAD_NEW_MODEL
        if (tf) tf->clearSession();
        if (sf) sf->cancelActiveTool();
        if (sd) { sd->cancelActiveTool(); sd->clearSessionDatums(); }
        if (sp) sp->cancelActiveTool();
        if (st) { st->cancelActiveTool(); st->clearHiddenBodies(); }
        if (ss) ss->teardownForReload();
        if (fp) fp->clearFeature();
        if (ft) ft->clear();
#else
        Q_UNUSED(tf); Q_UNUSED(sf); Q_UNUSED(sd); Q_UNUSED(sp); Q_UNUSED(st); Q_UNUSED(ss);
#endif
    };
    *r.persistenceController = new ProjectPersistenceController(std::move(d), mw);
}

void wireMainWindowRibbonCommands(const MainWindowWorkbenchRefs& r)
{
    MainWindow* mw = r.mainWindow;
    if (!mw || !r.fusionShell) return;
    auto bind = [fs = r.fusionShell](const char* id, std::function<void(bool)> fn) {
        fs->registerCommand(QString::fromLatin1(id), std::move(fn));
    };

    bind("scan.import_stl", [mw](bool) { mw->onImportSTL(); });
    bind("scan.open_project", [mw](bool) { mw->onOpenProject(); });
    bind("scan.save_project", [mw](bool) { mw->onSaveProject(); });
#ifdef TUBECAD_NEW_MODEL
    for (const char* id : {"scan.caliper", "scan.crop_box", "scan.clean_islands", "scan.align_321", "scan.symmetry_plane"}) {
        bind(id, [sp = *r.scanPrepController, cmd = QString::fromLatin1(id)](bool) { if (sp) sp->activateTool(cmd); });
    }
#endif
    bind("scan.xray", [mw](bool on) { mw->onToggleXRay(on); });
    bind("scan.reset_view", [mw](bool) { mw->onResetCamera(); });
    bind("scan.iso_view", [mw](bool) { mw->onViewIsometric(); });

#ifdef TUBECAD_NEW_MODEL
    for (const char* id : {"datum.fit_plane", "datum.fit_cylinder", "datum.stud_bolt", "datum.sphere_target",
                           "datum.point", "datum.line_2pt", "datum.construct_plane", "datum.live_slice"}) {
        bind(id, [sd = *r.scanDatumController, cmd = QString::fromLatin1(id)](bool) { if (sd) sd->activateTool(cmd); });
    }
#endif
    bind("datum.pick_point", [mw](bool on) { mw->onTogglePicking(on); });
    bind("datum.snap_centerline", [mw](bool on) { mw->onToggleSnap(on); });
    bind("datum.auto_centerline", [mw](bool) { mw->onAutoExtractCenterline(); });
    bind("datum.iso", [mw](bool) { mw->onViewIsometric(); });
    bind("datum.front", [mw](bool) { mw->onViewFront(); });
    bind("datum.top", [mw](bool) { mw->onViewTop(); });
    bind("datum.right", [mw](bool) { mw->onViewRight(); });

#ifdef TUBECAD_NEW_MODEL
    bind("datum.new_sketch", [ss = *r.sketchSessionController](bool) { if (ss) ss->onNewSketch(); });
    bind("part.new_sketch", [ss = *r.sketchSessionController](bool) { if (ss) ss->onNewSketch(); });
    for (const char* id : {"part.extrude", "part.cut_extrude", "part.revolve", "part.sweep", "part.loft",
                           "part.hole_wizard", "part.offset_face", "part.shell", "part.split_body",
                           "part.pattern_3d", "part.transform_body", "part.fillet", "part.chamfer"}) {
        bind(id, [st = *r.solidToolController, cmd = QString::fromLatin1(id)](bool) { if (st) st->activateTool(cmd); });
    }
#endif
    bind("part.undo", [act = *r.undoAction](bool) { if (act) act->trigger(); });
    bind("part.redo", [act = *r.redoAction](bool) { if (act) act->trigger(); });

#ifdef TUBECAD_NEW_MODEL
    for (const char* id : {"tube.bent_tube", "tube.cut_weld", "tube.quick_notch", "tube.auto_notch_all",
                           "tube.mirror_tube", "tube.corner_gusset", "tube.welding_jig", "tube.dfm_check"}) {
        bind(id, [tf = *r.tubeFrameController, cmd = QString::fromLatin1(id)](bool) { if (tf) tf->activateTool(cmd); });
    }
#endif
    bind("tube.roll_cage", [dock = *r.rollCageDock, cb = r.statusCallback](bool) {
        if (dock) { dock->show(); dock->raise(); if (cb) cb(QObject::tr("Roll Cage Designer active")); }
    });
    bind("tube.panel", [tp = r.tubePanelController](bool checked) { if (tp && tp->dockWidget()) tp->dockWidget()->setVisible(checked); });
    bind("tube.build", [mw](bool) { mw->onBuildTube(); });
    bind("tube.line", [mw](bool) { mw->onCreateLineSegment(); });
    bind("tube.arc", [mw](bool) { mw->onCreateArcSegment(); });
    bind("tube.tangent_arc", [mw](bool) { mw->onCreateTangentArc(); });
    bind("tube.export_step", [mw](bool) { mw->onExportSTEP(); });
    bind("tube.export_lra", [mw](bool) { mw->onExportLRA(); });

#ifdef TUBECAD_NEW_MODEL
    bind("part.import_step", [mw](bool) { mw->onImportHardwareSTEP(); });
    bind("export.part_step", [mw](bool) { mw->onExportPartSTEP(); });
    bind("export.flat_dxf", [mw](bool) { mw->onExportFlatPlateDXF(); });
#endif
    bind("export.import_bent", [bs = r.bentStepController](bool) { if (bs) bs->onImportBentStep(); });
    bind("export.convert_bent", [bs = r.bentStepController](bool) { if (bs) bs->onConvertBentToStraight(); });
    bind("export.step_only", [bs = r.bentStepController](bool) { if (bs) bs->onConvertStepOnlyTube(); });
    bind("export.sw_payload", [sw = r.solidWorksController](bool) { if (sw) sw->onImportSolidWorksTubePayload(); });
    bind("export.selected_straight", [sw = r.solidWorksController](bool) { if (sw) sw->onExportSelectedStraightNotchedTube(); });
    bind("export.all_straight", [sw = r.solidWorksController](bool) { if (sw) sw->onExportAllStraightNotchedTubes(); });
    bind("export.undo", [act = *r.undoAction](bool) { if (act) act->trigger(); });
    bind("export.redo", [act = *r.redoAction](bool) { if (act) act->trigger(); });

#ifdef TUBECAD_NEW_MODEL
    bind("sketch.line", [ss = *r.sketchSessionController](bool) { if (ss) ss->onSketchLineTool(); });   bind("sketch.rect", [ss = *r.sketchSessionController](bool) { if (ss) ss->onSketchRectangleTool(); });
    bind("sketch.circle", [ss = *r.sketchSessionController](bool) { if (ss) ss->onSketchCircleTool(); }); bind("sketch.arc", [ss = *r.sketchSessionController](bool) { if (ss) ss->onSketchArcTool(); });
    bind("sketch.trim", [ss = *r.sketchSessionController](bool) { if (ss) ss->onSketchTrimTool(); });   bind("sketch.dim", [ss = *r.sketchSessionController](bool) { if (ss) ss->onSketchSmartDimensionTool(); });
    bind("sketch.toggle_construction", [sf = *r.sketchFabController](bool) { if (sf) sf->toggleSelectedConstruction(); });
    bind("sketch.slice_stl", [sf = *r.sketchFabController](bool) { if (sf) sf->sliceStlOnActiveSketchPlane(); });
    bind("sketch.normal_to", [ss = *r.sketchSessionController](bool) { if (ss) ss->onNormalToActiveOrSelected(); });
    auto finishSketchAndStartFeature = [ss = *r.sketchSessionController, st = *r.solidToolController, fs = r.fusionShell](const char* solidCmd) {
        if (!ss || !st) return;
        const int skId = ss->currentSketch() ? ss->currentSketch()->id() : -1;
        if (ss->currentSketch()) ss->onCloseSketch();
        if (fs && fs->ribbonBar()) fs->ribbonBar()->setActiveTab(TubeCAD::App::WorkflowTab::Solid3D);
        st->activateToolForSketch(QString::fromLatin1(solidCmd), skId);
    };
    bind("sketch.to_extrude", [finishSketchAndStartFeature](bool) { finishSketchAndStartFeature("part.extrude"); });
    bind("sketch.to_cut", [finishSketchAndStartFeature](bool) { finishSketchAndStartFeature("part.cut_extrude"); });
    bind("sketch.to_revolve", [finishSketchAndStartFeature](bool) { finishSketchAndStartFeature("part.revolve"); });
    for (const char* id : {"sketch.slot", "sketch.polygon", "sketch.offset", "sketch.mouse_hole", "sketch.smart_fit_stl", "sketch.project_3d"}) {
        bind(id, [sf = *r.sketchFabController, cmd = QString::fromLatin1(id)](bool) { if (sf) sf->activateTool(cmd); });
    }
    SketchConstraintController* sc = *r.sketchConstraintController;
    bind("sketch.coincident", [sc](bool) { if (sc) sc->onCoincidentConstraint(); }); bind("sketch.horiz", [sc](bool) { if (sc) sc->onHorizontalConstraint(); });
    bind("sketch.vert", [sc](bool) { if (sc) sc->onVerticalConstraint(); });       bind("sketch.parallel", [sc](bool) { if (sc) sc->onParallelConstraint(); });
    bind("sketch.perp", [sc](bool) { if (sc) sc->onPerpendicularConstraint(); });    bind("sketch.equal", [sc](bool) { if (sc) sc->onEqualConstraint(); });
    bind("sketch.distance", [sc](bool) { if (sc) sc->onDistanceConstraint(); });     bind("sketch.angle", [sc](bool) { if (sc) sc->onAngleConstraint(); });
    bind("sketch.radius", [sc](bool) { if (sc) sc->onRadiusConstraint(); });         bind("sketch.fix", [sc](bool) { if (sc) sc->onFixConstraint(); });
#endif

    r.fusionShell->populateDefaultWorkflowTabs();
}

void wireMainWindowConnections(const MainWindowWorkbenchRefs& r)
{
    MainWindow* mw = r.mainWindow;
    if (!mw) return;
    auto statusCb = r.statusCallback;
    auto wireStatus = [mw, statusCb](auto* ctrl) {
        if (ctrl) QObject::connect(ctrl, &std::remove_pointer_t<decltype(ctrl)>::statusMessage, mw, [statusCb](const QString& m) { if (statusCb) statusCb(m); });
    };

    QObject::connect(new QShortcut(QKeySequence(Qt::Key_Escape), mw), &QShortcut::activated, mw, &MainWindow::onEscapePressed);
    QObject::connect(r.vtkWidget, &VTKViewerWidget::pointPicked, mw, &MainWindow::onAddPIPoint);
    QObject::connect(r.vtkWidget, &VTKViewerWidget::centerlinePicked, mw, &MainWindow::onAddCenterlinePoint);

    wireStatus(r.solidWorksController); wireStatus(r.bentStepController);
    wireStatus(r.tubePanelController); wireStatus(r.segmentController);
    wireStatus(*r.persistenceController); wireStatus(r.fusionShell);
    QObject::connect(r.solidWorksController, &SolidWorksPayloadController::payloadImported, mw, [fs = r.fusionShell](const QString& n) {
        if (fs) fs->recordTubeAdded(QStringLiteral("sw_") + n, QStringLiteral("SW Tube: %1").arg(n));
    });
    QObject::connect(r.bentStepController, &BentStepWorkflowController::bentStepImported, mw, [fs = r.fusionShell](const QString& f) { if (fs) fs->recordBentStepLoaded(f); });
    QObject::connect(r.tubePanelController, &TubePanelController::tubeBuilt, mw, [fs = r.fusionShell](const QString& l) { if (fs) fs->recordTubeAdded(QStringLiteral("built_tube"), l); });
    if (QDockWidget* tubeDock = r.tubePanelController->dockWidget()) {
        QObject::connect(tubeDock, &QDockWidget::visibilityChanged, mw, [fs = r.fusionShell](bool v) { if (fs) fs->setRibbonActionChecked(QStringLiteral("tube.panel"), v); });
    }
    if (*r.persistenceController) {
        QObject::connect(*r.persistenceController, &ProjectPersistenceController::projectPathChanged, mw, [mw](const QString& p) {
            mw->setWindowTitle(QStringLiteral("TubeCAD — Scan-Referenced Fabrication CAD — %1").arg(QFileInfo(p).fileName()));
        });
    }

    QObject::connect(r.fusionShell, &FusionShellController::themeDisplayUpdated, mw, [act = *r.themeToggleAction](const QString& n) {
        if (act) act->setText(QObject::tr("Theme: %1 (Switch Photo Booth / Dark Sky)").arg(n));
    });
    QObject::connect(r.fusionShell, &FusionShellController::stlTransparencySynced, r.tubePanelController, &TubePanelController::setTransparentMeshChecked);
#ifdef TUBECAD_NEW_MODEL
    QObject::connect(r.fusionShell, &FusionShellController::datumPlanesVisibilityRequested, mw, [rpv = *r.referencePlaneVisualizer, d = *r.rollCageDock](bool v) {
        if (d) d->hideAllDatumPlanes();
        if (rpv) rpv->setVisible(v);
    });
    if (r.rollCageProject && r.rollCageProject->datumManager()) {
        DatumManager* dm = r.rollCageProject->datumManager();
        auto dmToDoc = std::make_shared<QHash<int, int>>();
        auto resolveDocId = [dm, doc = *r.partDocument, dmToDoc](int dmId) -> int {
            if (dmToDoc->contains(dmId)) return dmToDoc->value(dmId);
            const DatumPlane* pl = dm ? dm->getPlane(dmId) : nullptr;
            if (!pl || !doc) return 0;
            if (pl->isStandard() && std::abs(pl->offsetDistance) < 1e-6) {
                if (pl->standardType == StandardPlane::XY) return -1;
                if (pl->standardType == StandardPlane::XZ) return -2;
                if (pl->standardType == StandardPlane::YZ) return -3;
            }
            if (const auto* rp = doc->referencePlaneByName(pl->name)) return rp->id;
            return 0;
        };
        auto syncPlanesUi = [rpv = *r.referencePlaneVisualizer, sp = *r.scanPrepController, sd = *r.scanDatumController](bool makeVis) {
            if (rpv) { rpv->updateAll(); if (makeVis) rpv->setVisible(true); }
            if (sp && sp->sessionState() && sp->sessionState()->onReferencePlanesChanged) sp->sessionState()->onReferencePlanesChanged();
            else if (sd && sd->selectionCoordinator()) sd->selectionCoordinator()->appendDatumsToBrowser();
        };
        QObject::connect(dm, &DatumManager::planeCreated, mw, [dm, doc = *r.partDocument, d = *r.rollCageDock, dmToDoc, syncPlanesUi](int dmId) {
            if (d) d->hideAllDatumPlanes();
            const DatumPlane* pl = dm ? dm->getPlane(dmId) : nullptr;
            if (!pl || !doc || (pl->isStandard() && std::abs(pl->offsetDistance) < 1e-6)) return;
            const gp_Pnt o = pl->plane.Location(); const gp_Dir n = pl->plane.Axis().Direction(); const gp_Dir x = pl->plane.XAxis().Direction();
            const TubeCAD::Geometry::Plane gPl({o.X(), o.Y(), o.Z()}, {n.X(), n.Y(), n.Z()}, {x.X(), x.Y(), x.Z()});
            for (const auto& ex : doc->referencePlanes()) {
                if (ex.name == pl->name && std::abs(ex.plane.normal().normalized().dot(gPl.normal().normalized())) >= 0.9995 &&
                    std::abs(ex.plane.signedDistance(gPl.origin())) <= 1e-2) { (*dmToDoc)[dmId] = ex.id; return; }
            }
            (*dmToDoc)[dmId] = doc->addReferencePlane(pl->name, gPl);
            syncPlanesUi(true);
        });
        QObject::connect(dm, &DatumManager::planeModified, mw, [dm, sd = *r.scanDatumController, d = *r.rollCageDock, resolveDocId](int dmId) {
            if (d) d->hideAllDatumPlanes();
            const DatumPlane* pl = dm ? dm->getPlane(dmId) : nullptr;
            const int docId = resolveDocId(dmId);
            if (pl && docId != 0 && sd && sd->selectionCoordinator()) {
                sd->selectionCoordinator()->handleDatumVisibilityToggled(DatumSelectionCoordinator::planeIdToBrowserId(docId), pl->isVisible);
            }
        });
        QObject::connect(dm, &DatumManager::planeRemoved, mw, [doc = *r.partDocument, d = *r.rollCageDock, dmToDoc, resolveDocId, syncPlanesUi](int dmId) {
            if (d) d->hideAllDatumPlanes();
            const int docId = dmToDoc->contains(dmId) ? dmToDoc->take(dmId) : resolveDocId(dmId);
            if (doc && docId > 0 && doc->removeReferencePlane(docId)) syncPlanesUi(false);
        });
        if (*r.rollCageDock) {
            if (auto* dp = (*r.rollCageDock)->findChild<DatumPanel*>()) {
                QObject::connect(dp, &DatumPanel::planeSelected, mw, [sd = *r.scanDatumController, d = *r.rollCageDock, resolveDocId](int dmId) {
                    if (d) d->hideAllDatumPlanes();
                    const int docId = resolveDocId(dmId);
                    if (docId != 0 && sd && sd->selectionCoordinator()) sd->selectionCoordinator()->selectPlaneById(docId);
                });
            }
        }
    }
#else
    QObject::connect(r.fusionShell, &FusionShellController::datumPlanesVisibilityRequested, mw, [d = *r.rollCageDock](bool v) { if (d) v ? d->showAllDatumPlanes() : d->hideAllDatumPlanes(); });
#endif
    QObject::connect(r.fusionShell, &FusionShellController::cropBoxToggledRequested, mw, [sp = *r.scanPrepController](bool on) { if (sp) sp->handleHudCropBoxToggled(on); });
    QObject::connect(r.fusionShell, &FusionShellController::liveSliceToggledRequested, mw, [sd = *r.scanDatumController](bool on) { if (sd) sd->handleHudLiveSliceToggled(on); });
    QObject::connect(r.fusionShell, &FusionShellController::autoClipToggledRequested, mw, [sd = *r.scanDatumController](bool on) { if (sd) sd->handleHudAutoClipToggled(on); });

#ifdef TUBECAD_NEW_MODEL
    QObject::connect(r.fusionShell, &FusionShellController::referencePlanesVisibilityRequested, mw, [rpv = *r.referencePlaneVisualizer](bool v) { if (rpv) rpv->setVisible(v); });
    QObject::connect(r.fusionShell, &FusionShellController::featureShapeVisibilityRequested, mw, [vtk = r.vtkWidget](bool v) { if (vtk) vtk->setFeatureShapeVisible(v); });
    TubeCAD::Model::PartDocument* doc = *r.partDocument; FeatureTreeWidget* ft = *r.featureTreeWidget; FeaturePropertyPanel* fp = *r.featurePropertyPanel;
    QObject::connect(doc, &TubeCAD::Model::PartDocument::featureAdded, mw, [doc, ft, fs = r.fusionShell](int id) { if (auto* f = doc->feature(id)) { ft->addFeature(f); if (fs) fs->recordFeatureAdded(id, f->name()); } });
    QObject::connect(doc, &TubeCAD::Model::PartDocument::featureRemoved, mw, [ft, fp, fs = r.fusionShell](int id) { if (fp) fp->clearFeature(); ft->removeFeature(id); if (fs) fs->recordFeatureRemoved(id); });
    QObject::connect(doc, &TubeCAD::Model::PartDocument::featureModified, mw, [ft](int id) { ft->updateFeature(id); });
    QObject::connect(ft, &FeatureTreeWidget::featureSelected, fp, &FeaturePropertyPanel::setFeature);
    QObject::connect(fp, &FeaturePropertyPanel::featureModified, mw, [doc, ft](int id) { doc->recompute(); ft->updateFeature(id); });
    wireStatus(*r.sketchConstraintController); wireStatus(*r.solidToolController); wireStatus(*r.scanPrepController);
    wireStatus(*r.scanDatumController); wireStatus(*r.sketchFabController); wireStatus(*r.tubeFrameController);
    if (*r.sketchSessionController) {
        QObject::connect(*r.sketchSessionController, &SketchSessionController::sketchModeEntered, mw, [mw, sd = *r.scanDatumController]() {
            if (sd) sd->dismissPlaneContextUi();
            mw->enterSketchMode();
        });
        QObject::connect(*r.sketchSessionController, &SketchSessionController::sketchModeExited, mw, &MainWindow::enterNormalMode);
        wireStatus(*r.sketchSessionController);
    }
    if (r.sketchToolbar && *r.sketchConstraintController) {
        SketchConstraintController* sc = *r.sketchConstraintController;
        QObject::connect(r.sketchToolbar, &SketchToolbar::coincidentConstraint, sc, &SketchConstraintController::onCoincidentConstraint);
        QObject::connect(r.sketchToolbar, &SketchToolbar::horizontalConstraint, sc, &SketchConstraintController::onHorizontalConstraint);
        QObject::connect(r.sketchToolbar, &SketchToolbar::verticalConstraint, sc, &SketchConstraintController::onVerticalConstraint);
        QObject::connect(r.sketchToolbar, &SketchToolbar::parallelConstraint, sc, &SketchConstraintController::onParallelConstraint);
        QObject::connect(r.sketchToolbar, &SketchToolbar::perpendicularConstraint, sc, &SketchConstraintController::onPerpendicularConstraint);
        QObject::connect(r.sketchToolbar, &SketchToolbar::equalConstraint, sc, &SketchConstraintController::onEqualConstraint);
        QObject::connect(r.sketchToolbar, &SketchToolbar::distanceConstraint, sc, &SketchConstraintController::onDistanceConstraint);
        QObject::connect(r.sketchToolbar, &SketchToolbar::angleConstraint, sc, &SketchConstraintController::onAngleConstraint);
        QObject::connect(r.sketchToolbar, &SketchToolbar::radiusConstraint, sc, &SketchConstraintController::onRadiusConstraint);
        QObject::connect(r.sketchToolbar, &SketchToolbar::fixConstraint, sc, &SketchConstraintController::onFixConstraint);
    }
    wireSolidWorksInspirePackages(r);
    if (r.vtkWidget) r.vtkWidget->setViewIsometric();
#endif
}

} // namespace TubeCAD::AppShell
