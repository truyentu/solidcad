/**
 * @file MainWindow.cpp
 * @brief Thin top-level application shell hosting the Fusion 360 5-Zone UI and workflow controllers
 */

#include "MainWindow.h"

#include "BentStepWorkflowController.h"
#include "FusionShellController.h"
#include "MainWindowMenuHelper.h"
#include "MainWindowWorkbenchWiring.h"
#include "ProjectPersistenceController.h"
#include "ScanDatumController.h"
#include "ScanPrepController.h"
#include "SegmentWorkflowController.h"
#include "SketchConstraintController.h"
#include "SketchFabController.h"
#include "SketchSessionController.h"
#include "SolidToolController.h"
#include "SolidWorksPayloadController.h"
#include "SpatialCopilotController.h"
#include "StlImportController.h"
#include "TubeFrameController.h"
#include "TubePanelController.h"
#include "core/occt/RollCageProject.h"
#include "core/occt/TubeBuilder.h"
#include "ui/RollCageDock.h"
#include "ui/SketchToolbar.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/SegmentManager.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/VTKViewerWidget.h"
#include "viewer/VtkCenterlineExtractor.h"
#include "viewer/VtkStlLoader.h"
#include <QAction>
#include <QCloseEvent>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QGuiApplication>
#include <QLabel>
#include <QProgressBar>
#include <QScreen>
#include <QSignalBlocker>
#include <QStatusBar>
#include <algorithm>

#ifdef TUBECAD_NEW_MODEL
#include "ui/FeaturePropertyPanel.h"
#include "ui/FeatureTreeWidget.h"
#endif

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("TubeCAD — Scan-Referenced Fabrication CAD"));
    setMinimumSize(1024, 640);
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        resize(std::min(1440, std::max(1024, avail.width() - 16)),
               std::min(900, std::max(640, avail.height() - 40)));
        move(avail.topLeft());
        if (avail.width() <= 1440 || avail.height() <= 900) setWindowState(windowState() | Qt::WindowMaximized);
    } else {
        resize(1280, 720);
    }

    setupUI();
    auto refs = makeWorkbenchRefs();
    TubeCAD::AppShell::setupMainWindowControllersAndUndo(refs);
    TubeCAD::AppShell::wireMainWindowRibbonCommands(refs);
    TubeCAD::AppShell::wireMainWindowConnections(refs);

    if (m_fusionShell) m_fusionShell->applyDefaultTheme();
    setAcceptDrops(true);
    updateStatusBar(tr("Ready — Import an STL scan or create a Sketch to begin"));
}

MainWindow::~MainWindow()
{
    if (m_vtkWidget) { m_vtkWidget->restoreDefaultInteractorStyle(); m_vtkWidget->setSegmentManager(nullptr); }
#ifdef TUBECAD_NEW_MODEL
    if (m_featurePropertyPanel) m_featurePropertyPanel->clearFeature();
    if (m_featureTreeWidget) m_featureTreeWidget->clear();
    if (m_sketchSessionController) m_sketchSessionController->shutdown();
    if (m_sketchInteractorStyle) {
        m_sketchInteractorStyle->SetSketch(nullptr);
        m_sketchInteractorStyle->SetVisualizer(nullptr);
        m_sketchInteractorStyle = nullptr;
    }
#endif
    delete m_persistenceController;   m_persistenceController = nullptr;
    delete m_stlImportController;     m_stlImportController = nullptr;
    delete m_sketchSessionController; m_sketchSessionController = nullptr;
    delete m_sketchFabController;     m_sketchFabController = nullptr;
    delete m_scanDatumController;     m_scanDatumController = nullptr;
    delete m_scanPrepController;      m_scanPrepController = nullptr;
    delete m_solidToolController;     m_solidToolController = nullptr;
    delete m_tubeFrameController;     m_tubeFrameController = nullptr;
    delete m_rollCageDock;            m_rollCageDock = nullptr;
#ifdef TUBECAD_NEW_MODEL
    delete m_referencePlaneVisualizer; m_referencePlaneVisualizer = nullptr;
    delete m_sketchVisualizer;         m_sketchVisualizer = nullptr;
#endif
    delete m_segmentManager;          m_segmentManager = nullptr;
    delete m_segmentController;       m_segmentController = nullptr;
    delete m_tubePanelController;     m_tubePanelController = nullptr;
    delete m_bentStepController;      m_bentStepController = nullptr;
    delete m_fusionShell;             m_fusionShell = nullptr;
    delete m_tubeBuilder;             m_tubeBuilder = nullptr;
}

bool MainWindow::hasActiveWorkbenchTool() const
{
    return (m_scanPrepController && m_scanPrepController->hasActiveTool()) ||
           (m_scanDatumController && m_scanDatumController->hasActiveTool()) ||
           (m_solidToolController && m_solidToolController->hasActiveTool()) ||
           (m_sketchFabController && m_sketchFabController->hasActiveTool()) ||
           (m_tubeFrameController && m_tubeFrameController->hasActiveTool());
}

void MainWindow::setupUI()
{
    m_vtkWidget = new VTKViewerWidget(this);
    m_stlLoader = new StlLoader(this);
    m_tubeBuilder = new TubeBuilder();
    m_centerlineExtractor = new CenterlineExtractor(this);
    m_segmentManager = new SegmentManager(m_vtkWidget->getRenderer(), this);
    m_vtkWidget->setSegmentManager(m_segmentManager);
    m_rollCageProject = new RollCageProject(this);

    m_fusionShell = new FusionShellController(this, m_vtkWidget, this);
    setCentralWidget(m_fusionShell->buildCentralFiveZoneContainer());
    setupStatusBar();

    addToolBarBreak(Qt::TopToolBarArea);
    m_sketchToolbar = new SketchToolbar(this);
    addToolBar(Qt::TopToolBarArea, m_sketchToolbar);
    m_sketchToolbar->hide();

    m_tubePanelController = new TubePanelController(
        this, m_vtkWidget, m_stlLoader, m_tubeBuilder, m_centerlineExtractor, m_segmentManager, m_progressBar, this);
    if (QDockWidget* tubeDock = m_tubePanelController->dockWidget()) {
        addDockWidget(Qt::RightDockWidgetArea, tubeDock);
        tubeDock->hide();
    }
    m_segmentController = new SegmentWorkflowController(
        this, m_vtkWidget, m_segmentManager, m_tubeBuilder, m_tubePanelController,
        [this]() { return m_stlImportController ? m_stlImportController->currentFilePath() : QString(); }, this);
    m_solidWorksController = new SolidWorksPayloadController(this, m_vtkWidget, m_rollCageProject, this);
    m_bentStepController = new BentStepWorkflowController(this, m_vtkWidget, nullptr, nullptr, this);

    auto refs = makeWorkbenchRefs();
    TubeCAD::AppShell::setupMainWindowDocks(refs);
    m_bentStepController->setFeatureListWidgets(m_tubeFeatureListDock, m_tubeFeatureListPanel);

#ifdef TUBECAD_NEW_MODEL
    m_sketchConstraintController = new SketchConstraintController(
        this, m_sketchVisualizer, m_sketchToolbar,
        [this]() { return m_sketchSessionController ? m_sketchSessionController->currentSketch() : nullptr; }, this);
#endif
    setupMenuBar();
    m_bentStepController->setExportActions(m_exportBentStraightAction, m_exportBentYbcAction, m_exportBentReportAction);
}

void MainWindow::setupMenuBar()
{
    TubeCAD::AppShell::MainWindowMenuDeps deps;
    deps.mainWindow = this; deps.solidWorksController = m_solidWorksController;
    deps.bentStepController = m_bentStepController; deps.fusionShell = m_fusionShell;
    deps.vtkWidget = m_vtkWidget; deps.segmentManager = m_segmentManager;
    deps.rollCageDock = m_rollCageDock; deps.tubePanelController = m_tubePanelController;
    deps.sceneBrowserDock = m_sceneBrowserDock; deps.propertiesDock = m_propertiesDock;
    deps.tubeFeatureListDock = m_tubeFeatureListDock;
#ifdef TUBECAD_NEW_MODEL
    deps.featureTreeDock = m_featureTreeDock; deps.featurePropertyDock = m_featurePropertyDock;
#endif
    deps.statusCallback = [this](const QString& msg) { updateStatusBar(msg); };
    deps.newSketchCallback = [this]() { if (m_sketchSessionController) m_sketchSessionController->onNewSketch(); };
    deps.activateSolidToolCallback = [this](const QString& id) { if (m_solidToolController) m_solidToolController->activateTool(id); };

    TubeCAD::AppShell::MainWindowMenuActions actions;
    TubeCAD::AppShell::populateMainWindowMenus(deps, actions);
    m_panelsMenu = actions.panelsMenu; m_themeToggleAction = actions.themeToggleAction;
    m_xrayAction = actions.xrayAction; m_pickAction = actions.pickAction; m_snapAction = actions.snapAction;
    m_exportBentStraightAction = actions.exportBentStraightAction;
    m_exportBentYbcAction = actions.exportBentYbcAction; m_exportBentReportAction = actions.exportBentReportAction;
}

void MainWindow::setupStatusBar()
{
    m_statusLabel = new QLabel(tr("Ready"), this);
    m_polygonLabel = new QLabel(tr("Polygons: 0"), this);
    m_progressBar = new QProgressBar(this);
    m_progressBar->setMaximumWidth(150);
    m_progressBar->setVisible(false);
    statusBar()->addWidget(m_statusLabel, 1);
    statusBar()->addPermanentWidget(m_progressBar);
    statusBar()->addPermanentWidget(m_polygonLabel);
    statusBar()->hide();
}

TubeCAD::AppShell::MainWindowWorkbenchRefs MainWindow::makeWorkbenchRefs()
{
    TubeCAD::AppShell::MainWindowWorkbenchRefs r;
    r.mainWindow = this; r.vtkWidget = m_vtkWidget; r.stlLoader = m_stlLoader;
    r.tubeBuilder = m_tubeBuilder; r.centerlineExtractor = m_centerlineExtractor;
    r.segmentManager = m_segmentManager; r.rollCageProject = m_rollCageProject;
    r.fusionShell = m_fusionShell; r.solidWorksController = m_solidWorksController;
    r.bentStepController = m_bentStepController; r.tubePanelController = m_tubePanelController;
    r.segmentController = m_segmentController; r.sketchToolbar = m_sketchToolbar; r.progressBar = m_progressBar;
    r.sceneBrowserDock = &m_sceneBrowserDock; r.propertiesDock = &m_propertiesDock;
    r.tubeFeatureListDock = &m_tubeFeatureListDock; r.tubeFeatureListPanel = &m_tubeFeatureListPanel;
    r.rollCageDock = &m_rollCageDock; r.undoStack = &m_undoStack; r.undoAction = &m_undoAction;
    r.redoAction = &m_redoAction; r.themeToggleAction = &m_themeToggleAction;
    r.persistenceController = &m_persistenceController; r.stlImportController = &m_stlImportController;
    r.solidToolController = &m_solidToolController; r.scanPrepController = &m_scanPrepController;
    r.scanDatumController = &m_scanDatumController; r.sketchConstraintController = &m_sketchConstraintController;
    r.sketchFabController = &m_sketchFabController; r.sketchSessionController = &m_sketchSessionController;
    r.tubeFrameController = &m_tubeFrameController;
#ifdef TUBECAD_NEW_MODEL
    r.partDocument = &m_partDocument; r.featureTreeDock = &m_featureTreeDock;
    r.featureTreeWidget = &m_featureTreeWidget; r.featurePropertyDock = &m_featurePropertyDock;
    r.featurePropertyPanel = &m_featurePropertyPanel; r.sketchInteractorStyle = &m_sketchInteractorStyle;
    r.sketchVisualizer = &m_sketchVisualizer; r.referencePlaneVisualizer = &m_referencePlaneVisualizer;
#endif
    r.statusCallback = [this](const QString& msg) { updateStatusBar(msg); };
    r.polygonCountCallback = [this](qint64 d, qint64 o, bool dec) { updatePolygonCount(d, o, dec); };
    return r;
}

// === Delegated File, View, Segment & Tube Slots ===

void MainWindow::onImportSTL() { if (m_stlImportController) m_stlImportController->onImportSTL(); }
void MainWindow::loadSTLFile(const QString& p) { if (m_stlImportController) m_stlImportController->loadSTLFile(p); }
void MainWindow::onImportHardwareSTEP() { if (m_persistenceController) m_persistenceController->importHardwareStep(); }
void MainWindow::onSaveProject() { if (m_persistenceController) m_persistenceController->saveProject(); }
void MainWindow::onOpenProject() { if (m_persistenceController) m_persistenceController->openProject(); }
void MainWindow::openProjectFile(const QString& p) { if (m_persistenceController) m_persistenceController->openProjectFile(p, false); }
void MainWindow::onExportPartSTEP() { if (m_persistenceController) m_persistenceController->exportPartStep(); }
void MainWindow::onExportFlatPlateDXF() { if (m_persistenceController) m_persistenceController->exportFlatPlateDxf(); }
void MainWindow::onExportSTEP() { if (m_tubePanelController) m_tubePanelController->onExportSTEP(); }
void MainWindow::onExportLRA() { if (m_tubePanelController) m_tubePanelController->onExportLRA(); }

void MainWindow::onToggleXRay(bool enabled)
{
#ifdef TUBECAD_NEW_MODEL
    if (m_currentMode == HybridAppMode::Sketch && m_sketchFabController) {
        if (m_xrayAction) { const QSignalBlocker b(m_xrayAction); m_xrayAction->setChecked(m_xrayEnabled); }
        if (m_fusionShell) m_fusionShell->setRibbonActionChecked(QStringLiteral("scan.xray"), m_xrayEnabled);
        m_sketchFabController->toggleSelectedConstruction();
        return;
    }
#endif
    m_xrayEnabled = enabled;
    if (m_xrayAction) { const QSignalBlocker b(m_xrayAction); m_xrayAction->setChecked(enabled); }
    if (m_fusionShell) { m_fusionShell->setRibbonActionChecked(QStringLiteral("scan.xray"), enabled); m_fusionShell->setStlOpacityUi(enabled ? 0.3 : 1.0); }
    m_vtkWidget->setXRayMode(enabled);
    updateStatusBar(enabled ? tr("X-Ray mode enabled") : tr("X-Ray mode disabled"));
}

void MainWindow::onResetCamera() { m_vtkWidget->resetCamera(); }
void MainWindow::onViewFront() { m_vtkWidget->setViewFront(); }
void MainWindow::onViewTop() { m_vtkWidget->setViewTop(); }
void MainWindow::onViewRight() { m_vtkWidget->setViewRight(); }
void MainWindow::onViewIsometric() { m_vtkWidget->setViewIsometric(); }

void MainWindow::onTogglePicking(bool enabled)
{
    m_pickingEnabled = enabled;
    if (m_pickAction) { const QSignalBlocker b(m_pickAction); m_pickAction->setChecked(enabled); }
    if (m_fusionShell) m_fusionShell->setRibbonActionChecked(QStringLiteral("datum.pick_point"), enabled);
    m_vtkWidget->setPickingEnabled(enabled);
    updateStatusBar(enabled ? tr("Picking enabled — Click on mesh to select points") : tr("Picking disabled"));
}

void MainWindow::onToggleSnap(bool enabled)
{
    m_snapEnabled = enabled;
    if (m_snapAction) { const QSignalBlocker b(m_snapAction); m_snapAction->setChecked(enabled); }
    if (m_fusionShell) m_fusionShell->setRibbonActionChecked(QStringLiteral("datum.snap_centerline"), enabled);
    m_vtkWidget->setSnapEnabled(enabled);
    updateStatusBar(enabled ? tr("Snap mode enabled — Click on tube surface to snap to centerline") : tr("Snap mode disabled"));
}

void MainWindow::onAutoExtractCenterline() { if (m_tubePanelController) m_tubePanelController->onAutoExtractCenterline(); }
void MainWindow::onSegmentModeChanged(int i) { if (m_segmentController) m_segmentController->onSegmentModeChanged(i); }
void MainWindow::onCreateLineSegment() { if (m_segmentController) m_segmentController->onCreateLineSegment(); }
void MainWindow::onCreateArcSegment() { if (m_segmentController) m_segmentController->onCreateArcSegment(); }
void MainWindow::onCreateTangentArc() { if (m_segmentController) m_segmentController->onCreateTangentArc(); }
void MainWindow::onDeleteSelectedPoint() { if (m_segmentController) m_segmentController->onDeleteSelectedPoint(); }
void MainWindow::onClearAllSegments() { if (m_segmentController) m_segmentController->onClearAllSegments(); }
void MainWindow::onExportSegmentsSTEP() { if (m_segmentController) m_segmentController->onExportSegmentsSTEP(); }
void MainWindow::onRemovePIPoint() { if (m_tubePanelController) m_tubePanelController->onRemovePIPoint(); }
void MainWindow::onClearPIPoints() { if (m_tubePanelController) m_tubePanelController->onClearPIPoints(); }
void MainWindow::onBuildTube() { if (m_tubePanelController) m_tubePanelController->onBuildTube(); }

void MainWindow::onAddPIPoint(double x, double y, double z)
{
    if (m_pickingEnabled && m_tubePanelController && !hasActiveWorkbenchTool()) m_tubePanelController->addPIPoint(x, y, z);
}

void MainWindow::onAddCenterlinePoint(double x, double y, double z, double ax, double ay, double az, double r)
{
    if ((m_pickingEnabled || m_snapEnabled) && m_tubePanelController && !hasActiveWorkbenchTool()) {
        m_tubePanelController->addCenterlinePoint(x, y, z, ax, ay, az, r);
    }
}

void MainWindow::updateStatusBar(const QString& msg)
{
    if (m_statusLabel) m_statusLabel->setText(msg);
    if (m_fusionShell) m_fusionShell->setPromptText(msg);
}

void MainWindow::updatePolygonCount(qint64 display, qint64 original, bool decimated)
{
    const QString text = decimated
        ? QStringLiteral("%1 raw / %2 LOD").arg(FusionShellController::formatCompactTriangleCount(original),
                                                FusionShellController::formatCompactTriangleCount(display))
        : QStringLiteral("%L1 tris").arg(display);
    if (m_polygonLabel) m_polygonLabel->setText(QStringLiteral("Polygons: %1").arg(text));
    if (m_fusionShell) m_fusionShell->setPolygonStatus(text);
}

void MainWindow::closeEvent(QCloseEvent* e) { e->accept(); }
void MainWindow::dragEnterEvent(QDragEnterEvent* e) { if (m_stlImportController) m_stlImportController->handleDragEnterEvent(e); }
void MainWindow::dropEvent(QDropEvent* e) { if (m_stlImportController) m_stlImportController->handleDropEvent(e); }

void MainWindow::setAppMode(HybridAppMode mode)
{
    if (m_currentMode == mode) return;
    m_currentMode = mode;
    if (mode == HybridAppMode::Normal) enterNormalMode();
    else if (mode == HybridAppMode::Sketch) enterSketchMode();
    else if (mode == HybridAppMode::Tube) enterTubeMode();
    emit appModeChanged(mode);
}

void MainWindow::enterNormalMode()
{
    m_currentMode = HybridAppMode::Normal;
    if (m_fusionShell) m_fusionShell->setSketchModeActive(false);
    if (m_sketchToolbar) m_sketchToolbar->hide();
    if (m_rollCageDock) m_rollCageDock->setEnabled(true);
    updateStatusBar(tr("Normal Mode — 3D navigation and selection"));
}

void MainWindow::enterSketchMode()
{
    m_currentMode = HybridAppMode::Sketch;
    if (m_fusionShell) m_fusionShell->setSketchModeActive(true);
    if (m_rollCageDock) m_rollCageDock->setEnabled(false);
    updateStatusBar(tr("Sketch Mode — 2D drawing with constraints"));
}

void MainWindow::enterTubeMode()
{
    m_currentMode = HybridAppMode::Tube;
    if (m_fusionShell) { m_fusionShell->setSketchModeActive(false); m_fusionShell->setModeBadge(QStringLiteral("TUBE"), false); }
    if (m_sketchToolbar) m_sketchToolbar->hide();
    if (m_rollCageDock) m_rollCageDock->setEnabled(true);
    updateStatusBar(tr("Tube Mode — Click on STL mesh to draw tubes"));
}

void MainWindow::onEscapePressed()
{
#ifdef TUBECAD_NEW_MODEL
    if (auto* copilot = findChild<TubeCAD::SpatialCopilotController*>(); copilot && copilot->handleEscapeShortcut()) return;
    if (m_sketchSessionController && m_sketchSessionController->cancelPendingPlaneSelection()) { updateStatusBar(tr("Sketch plane selection cancelled")); return; }
    if (m_sketchFabController && m_sketchFabController->hasActiveTool()) { m_sketchFabController->cancelActiveTool(); return; }
    if (m_scanDatumController && m_scanDatumController->hasActiveTool()) { m_scanDatumController->cancelActiveTool(); return; }
    if (m_scanPrepController && m_scanPrepController->hasActiveTool()) { m_scanPrepController->cancelActiveTool(); return; }
    if (m_solidToolController && m_solidToolController->hasActiveTool()) { m_solidToolController->cancelActiveTool(); return; }
    if (m_tubeFrameController && m_tubeFrameController->hasActiveTool()) { m_tubeFrameController->cancelActiveTool(); return; }
    if (m_currentMode == HybridAppMode::Sketch && m_sketchSessionController) { m_sketchSessionController->handleSketchEscape(); return; }
#endif
    setAppMode(HybridAppMode::Normal);
}
