/**
 * @file MainWindowMenuHelper.cpp
 * @brief Populates MainWindow File, View, Tools, Features, and Help menus
 */

#include "MainWindowMenuHelper.h"

#include "BentStepWorkflowController.h"
#include "FusionShellController.h"
#include "MainWindow.h"
#include "SolidWorksPayloadController.h"
#include "TubePanelController.h"
#include "ui/RollCageDock.h"
#include "viewer/SegmentManager.h"
#include "viewer/TubePreviewManager.h"
#include "viewer/VTKViewerWidget.h"

#include <QAction>
#include <QDockWidget>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QObject>
#include <QPointer>

namespace TubeCAD::AppShell {

namespace {

template <typename Receiver, typename Slot>
QAction* addMenuAction(QMenu* menu, const QString& text, Receiver* receiver, Slot slot,
                       const QKeySequence& ks = {}, bool enabled = true)
{
    QAction* act = menu->addAction(text);
    if (!ks.isEmpty()) act->setShortcut(ks);
    act->setEnabled(enabled);
    QObject::connect(act, &QAction::triggered, receiver, slot);
    return act;
}

template <typename Receiver, typename Slot>
QAction* addToggleAction(QMenu* menu, const QString& text, Receiver* receiver, Slot slot,
                         const QKeySequence& ks)
{
    QAction* act = menu->addAction(text);
    act->setCheckable(true);
    if (!ks.isEmpty()) act->setShortcut(ks);
    QObject::connect(act, &QAction::toggled, receiver, slot);
    return act;
}

} // namespace

void populateMainWindowMenus(const MainWindowMenuDeps& deps, MainWindowMenuActions& out)
{
    MainWindow* mw = deps.mainWindow;
    if (!mw || !mw->menuBar()) return;

    auto reportStatus = [cb = deps.statusCallback](const QString& msg) {
        if (cb) cb(msg);
    };

    // === File Menu ===
    QMenu* fileMenu = mw->menuBar()->addMenu(QObject::tr("&File"));
    addMenuAction(fileMenu, QObject::tr("&Import STL..."), mw, &MainWindow::onImportSTL, QKeySequence::Open);
#ifdef TUBECAD_NEW_MODEL
    addMenuAction(fileMenu, QObject::tr("Import Hardware &STEP..."), mw, &MainWindow::onImportHardwareSTEP);
#endif
    addMenuAction(fileMenu, QObject::tr("Import SolidWorks Tube Payload..."),
                  deps.solidWorksController, &SolidWorksPayloadController::onImportSolidWorksTubePayload);
    addMenuAction(fileMenu, QObject::tr("Import Bent STEP..."),
                  deps.bentStepController, &BentStepWorkflowController::onImportBentStep);
    addMenuAction(fileMenu, QObject::tr("Convert Bent STEP to Straight Preview"),
                  deps.bentStepController, &BentStepWorkflowController::onConvertBentToStraight);
    out.exportBentStraightAction = addMenuAction(fileMenu, QObject::tr("Export Straight Surface..."),
                  deps.bentStepController, &BentStepWorkflowController::onExportBentStraightSurface, {}, false);
    out.exportBentYbcAction = addMenuAction(fileMenu, QObject::tr("Export YBC..."),
                  deps.bentStepController, &BentStepWorkflowController::onExportBentYbc, {}, false);
    out.exportBentReportAction = addMenuAction(fileMenu, QObject::tr("Export Report..."),
                  deps.bentStepController, &BentStepWorkflowController::onExportBentReport, {}, false);
    addMenuAction(fileMenu, QObject::tr("Convert STEP-only Tube..."),
                  deps.bentStepController, &BentStepWorkflowController::onConvertStepOnlyTube);
    fileMenu->addSeparator();
    addMenuAction(fileMenu, QObject::tr("&Open Project..."), mw, &MainWindow::onOpenProject,
                  QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    addMenuAction(fileMenu, QObject::tr("&Save Project..."), mw, &MainWindow::onSaveProject, QKeySequence::Save);
    fileMenu->addSeparator();
#ifdef TUBECAD_NEW_MODEL
    addMenuAction(fileMenu, QObject::tr("Export &Part STEP..."), mw, &MainWindow::onExportPartSTEP);
    addMenuAction(fileMenu, QObject::tr("Export Flat Plate &DXF (1:1)..."), mw, &MainWindow::onExportFlatPlateDXF);
#endif
    addMenuAction(fileMenu, QObject::tr("Export &STEP..."), mw, &MainWindow::onExportSTEP,
                  QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    addMenuAction(fileMenu, QObject::tr("Export &LRA..."), mw, &MainWindow::onExportLRA,
                  QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L));
    addMenuAction(fileMenu, QObject::tr("Export Selected as Straight Notched Tube..."),
                  deps.solidWorksController, &SolidWorksPayloadController::onExportSelectedStraightNotchedTube);
    addMenuAction(fileMenu, QObject::tr("Export All as Straight Notched Tubes..."),
                  deps.solidWorksController, &SolidWorksPayloadController::onExportAllStraightNotchedTubes);
    fileMenu->addSeparator();
    addMenuAction(fileMenu, QObject::tr("E&xit"), mw, &QMainWindow::close, QKeySequence::Quit);

    // === View Menu ===
    QMenu* viewMenu = mw->menuBar()->addMenu(QObject::tr("&View"));
    out.themeToggleAction = addMenuAction(viewMenu, QObject::tr("Theme: Photo Booth / Dark Sky"),
                                          deps.fusionShell, &FusionShellController::toggleTheme);
    viewMenu->addSeparator();
    out.xrayAction = addToggleAction(viewMenu, QObject::tr("&X-Ray Mode"), mw, &MainWindow::onToggleXRay, QKeySequence(Qt::Key_X));
    viewMenu->addSeparator();
    addMenuAction(viewMenu, QObject::tr("&Front"), mw, &MainWindow::onViewFront, QKeySequence(Qt::Key_1));
    addMenuAction(viewMenu, QObject::tr("&Top"), mw, &MainWindow::onViewTop, QKeySequence(Qt::Key_2));
    addMenuAction(viewMenu, QObject::tr("&Right"), mw, &MainWindow::onViewRight, QKeySequence(Qt::Key_3));
    addMenuAction(viewMenu, QObject::tr("&Isometric"), mw, &MainWindow::onViewIsometric, QKeySequence(Qt::Key_0));
    viewMenu->addSeparator();
    addMenuAction(viewMenu, QObject::tr("Reset &Camera"), mw, &MainWindow::onResetCamera, QKeySequence(Qt::Key_R));
    viewMenu->addSeparator();

    QMenu* visibilityMenu = viewMenu->addMenu(QObject::tr("Scene &Visibility"));
    auto addVisToggle = [mw, visibilityMenu](const QString& text, auto handler) {
        QAction* act = visibilityMenu->addAction(text);
        act->setCheckable(true);
        act->setChecked(true);
        QObject::connect(act, &QAction::toggled, mw, handler);
    };
    addVisToggle(QObject::tr("Datum Planes"), [dock = QPointer<RollCageDock>(deps.rollCageDock),
                                               fs = QPointer<FusionShellController>(deps.fusionShell), reportStatus](bool vis) {
#ifdef TUBECAD_NEW_MODEL
        if (dock) dock->hideAllDatumPlanes();
        if (fs) emit fs->referencePlanesVisibilityRequested(vis);
#else
        Q_UNUSED(fs);
        if (dock) vis ? dock->showAllDatumPlanes() : dock->hideAllDatumPlanes();
#endif
        reportStatus(vis ? QObject::tr("Planes visible") : QObject::tr("Planes hidden"));
    });
    addVisToggle(QObject::tr("Datum Axes"), [dock = QPointer<RollCageDock>(deps.rollCageDock), reportStatus](bool vis) {
        if (dock) vis ? dock->showAllDatumAxes() : dock->hideAllDatumAxes();
        reportStatus(vis ? QObject::tr("Axes visible") : QObject::tr("Axes hidden"));
    });
    addVisToggle(QObject::tr("STL Model"), [vtk = QPointer<VTKViewerWidget>(deps.vtkWidget), reportStatus](bool vis) {
        if (vtk) vtk->setMeshVisible(vis);
        reportStatus(vis ? QObject::tr("STL Model visible") : QObject::tr("STL Model hidden"));
    });
    addVisToggle(QObject::tr("Tubes && Points"), [vtk = QPointer<VTKViewerWidget>(deps.vtkWidget),
                                                  seg = QPointer<SegmentManager>(deps.segmentManager), reportStatus](bool vis) {
        if (TubePreviewManager* preview = vtk ? vtk->tubePreview() : nullptr) preview->setVisible(vis);
        if (seg) { seg->setPointsVisible(vis); seg->setSegmentsVisible(vis); }
        if (vtk && vtk->renderWindow()) vtk->renderWindow()->Render();
        reportStatus(vis ? QObject::tr("Tubes/Points visible") : QObject::tr("Tubes/Points hidden"));
    });

    out.panelsMenu = viewMenu->addMenu(QObject::tr("&Panels"));
    auto addPanelToggle = [&out](QDockWidget* dock) {
        if (dock && out.panelsMenu) out.panelsMenu->addAction(dock->toggleViewAction());
    };
    addPanelToggle(deps.sceneBrowserDock);
#ifdef TUBECAD_NEW_MODEL
    addPanelToggle(deps.featureTreeDock);
    addPanelToggle(deps.featurePropertyDock);
#endif
    addPanelToggle(deps.rollCageDock);
    if (deps.tubePanelController) addPanelToggle(deps.tubePanelController->dockWidget());
    addPanelToggle(deps.tubeFeatureListDock);
    addPanelToggle(deps.propertiesDock);

    // === Tools Menu ===
    QMenu* toolsMenu = mw->menuBar()->addMenu(QObject::tr("&Tools"));
    out.pickAction = addToggleAction(toolsMenu, QObject::tr("&Pick Points"), mw, &MainWindow::onTogglePicking, QKeySequence(Qt::Key_P));
    out.snapAction = addToggleAction(toolsMenu, QObject::tr("&Snap to Centerline"), mw, &MainWindow::onToggleSnap, QKeySequence(Qt::SHIFT | Qt::Key_S));
    toolsMenu->addSeparator();
    addMenuAction(toolsMenu, QObject::tr("&Auto Extract Centerline"), mw, &MainWindow::onAutoExtractCenterline,
                  QKeySequence(Qt::CTRL | Qt::Key_E));

#ifdef TUBECAD_NEW_MODEL
    // === Features Menu ===
    QMenu* featureMenu = mw->menuBar()->addMenu(QObject::tr("&Features"));
    QAction* newSketchAct = featureMenu->addAction(QObject::tr("New Sketch..."));
    newSketchAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K));
    QObject::connect(newSketchAct, &QAction::triggered, mw, [cb = deps.newSketchCallback]() { if (cb) cb(); });
    featureMenu->addSeparator();
    auto addSolidAct = [mw, featureMenu, activate = deps.activateSolidToolCallback](const QString& text, const char* cmdId) {
        QAction* act = featureMenu->addAction(text);
        QObject::connect(act, &QAction::triggered, mw, [activate, id = QString::fromLatin1(cmdId)]() { if (activate) activate(id); });
    };
    addSolidAct(QObject::tr("Extrude..."), "part.extrude");
    addSolidAct(QObject::tr("Cut Extrude..."), "part.cut_extrude");
    addSolidAct(QObject::tr("Revolve..."), "part.revolve");
    addSolidAct(QObject::tr("Sweep..."), "part.sweep");
    addSolidAct(QObject::tr("Loft..."), "part.loft");
    featureMenu->addSeparator();
    addSolidAct(QObject::tr("Hole Wizard..."), "part.hole_wizard");
    addSolidAct(QObject::tr("Offset Face..."), "part.offset_face");
    addSolidAct(QObject::tr("Shell..."), "part.shell");
    addSolidAct(QObject::tr("Split Body..."), "part.split_body");
    addSolidAct(QObject::tr("Pattern 3D..."), "part.pattern_3d");
    addSolidAct(QObject::tr("Move / Rotate..."), "part.transform_body");
    featureMenu->addSeparator();
    addSolidAct(QObject::tr("Fillet..."), "part.fillet");
    addSolidAct(QObject::tr("Chamfer..."), "part.chamfer");
#endif

    // === Help Menu ===
    QMenu* helpMenu = mw->menuBar()->addMenu(QObject::tr("&Help"));
    QAction* aboutAction = helpMenu->addAction(QObject::tr("&About TubeCAD"));
    QObject::connect(aboutAction, &QAction::triggered, mw, [mw]() {
        QMessageBox::about(mw, QObject::tr("About TubeCAD"),
            QObject::tr("<h3>TubeCAD — Scan-Referenced Fabrication CAD</h3>"
                        "<p>Reverse Engineering &amp; Parametric Tube Fabrication Suite</p>"
                        "<p>STL Scan &rarr; Datum &rarr; 3D Part &rarr; Tube Frame &rarr; STEP / DXF / LRA / YBC</p>"
                        "<p>&copy; 2026 TubeCAD Team</p>"));
    });
}

} // namespace TubeCAD::AppShell
