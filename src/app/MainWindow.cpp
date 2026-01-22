/**
 * @file MainWindow.cpp
 * @brief Main application window implementation
 */

#include "MainWindow.h"
#include "viewer/VTKViewerWidget.h"
#include "viewer/TubePreviewManager.h"
#include "viewer/SegmentManager.h"
#include "viewer/CustomInteractorStyle.h"
#include "viewer/OriginVisualizer.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
#include "core/stl/StlLoader.h"
#include "core/occt/TubeBuilder.h"
#include "core/occt/RollCageProject.h"
#include "core/centerline/CenterlineExtractor.h"
#include "core/ProjectManager.h"
#include "commands/TubeCommands.h"
#include "ui/RollCageDock.h"
#include "ui/ViewTogglePopup.h"
#include "ui/SketchToolbar.h"

#include <QMenuBar>
#include <QToolBar>
#include <QStatusBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QLabel>
#include <QProgressBar>
#include <QDockWidget>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QApplication>
#include <QListWidget>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QFormLayout>
#include <QComboBox>
#include <QCheckBox>
#include <QUndoView>
#include <QAction>

#include <vtkPolyData.h>

#include <QInputDialog>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TopoDS_Shape.hxx>
#include "ui/FeatureTreeWidget.h"
#include "ui/FeaturePropertyPanel.h"
#endif

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_vtkWidget(nullptr)
    , m_stlLoader(nullptr)
    , m_tubeBuilder(nullptr)
    , m_centerlineExtractor(nullptr)
    , m_segmentManager(nullptr)
    , m_projectManager(nullptr)
    , m_statusLabel(nullptr)
    , m_polygonLabel(nullptr)
    , m_progressBar(nullptr)
    , m_propertiesDock(nullptr)
    , m_sceneTreeDock(nullptr)
    , m_tubePanelDock(nullptr)
    , m_rollCageDock(nullptr)
    , m_rollCageProject(nullptr)
    , m_piPointList(nullptr)
    , m_diameterSpin(nullptr)
    , m_bendRadiusSpin(nullptr)
    , m_autoExtractBtn(nullptr)
    , m_buildButton(nullptr)
    , m_exportStepBtn(nullptr)
    , m_exportLraBtn(nullptr)
    , m_segmentModeCombo(nullptr)
    , m_createLineBtn(nullptr)
    , m_createArcBtn(nullptr)
    , m_deletePointBtn(nullptr)
    , m_clearSegmentsBtn(nullptr)
    , m_exportSegmentsBtn(nullptr)
    , m_transparentMeshCheck(nullptr)
    , m_dragModeCheck(nullptr)
    , m_xrayEnabled(false)
    , m_pickingEnabled(false)
    , m_snapEnabled(false)
    , m_undoStack(nullptr)
    , m_undoAction(nullptr)
    , m_redoAction(nullptr)
    , m_viewToggleBtn(nullptr)
    , m_viewTogglePopup(nullptr)
    , m_originVisualizer(nullptr)
    , m_sketchToolbar(nullptr)
#ifdef TUBECAD_NEW_MODEL
    , m_partDocument(nullptr)
    , m_currentSketch(nullptr)
    , m_featureTreeDock(nullptr)
    , m_featureTreeWidget(nullptr)
    , m_featurePropertyDock(nullptr)
    , m_featurePropertyPanel(nullptr)
    , m_newSketchAction(nullptr)
    , m_extrudeAction(nullptr)
    , m_cutExtrudeAction(nullptr)
    , m_revolveAction(nullptr)
    , m_filletAction(nullptr)
    , m_chamferAction(nullptr)
    , m_sketchInteractorStyle(nullptr)
    , m_sketchVisualizer(nullptr)
#endif
{
    setupUI();
    setupUndoRedo();
    setupViewToggle();
    createConnections();

    // Enable drag & drop
    setAcceptDrops(true);

    updateStatusBar("Ready - Import an STL file to begin");
}

MainWindow::~MainWindow()
{
    delete m_tubeBuilder;
    delete m_centerlineExtractor;
}

void MainWindow::setupUI()
{
    // Central widget - VTK Viewer
    m_vtkWidget = new VTKViewerWidget(this);
    setCentralWidget(m_vtkWidget);

    // STL Loader
    m_stlLoader = new StlLoader(this);

    // Tube Builder
    m_tubeBuilder = new TubeBuilder();

    // Centerline Extractor
    m_centerlineExtractor = new CenterlineExtractor(this);

    // Project Manager
    m_projectManager = new ProjectManager(this);

    // Segment Manager - create and connect to VTK widget
    m_segmentManager = new SegmentManager(m_vtkWidget->getRenderer(), this);
    m_vtkWidget->setSegmentManager(m_segmentManager);

    // Setup UI components
    setupMenuBar();
    setupToolBar();
    setupStatusBar();
    setupDockWidgets();
    setupTubePanel();

    // Initialize tube diameter in VTK widget from spinbox default value
    m_vtkWidget->setTubeDiameter(m_diameterSpin->value());

    // Initialize point radius proportional to tube diameter
    double initialPointRadius = m_diameterSpin->value() / 10.0;
    if (initialPointRadius < 1.0) initialPointRadius = 1.0;
    m_segmentManager->setPointRadius(initialPointRadius);

    // Connect segment manager signals
    connect(m_segmentManager, &SegmentManager::pointAdded, this, [this](int index) {
        updateSegmentButtons();
        updateStatusBar(QString("Added segment point #%1").arg(index + 1));
    });

    connect(m_segmentManager, &SegmentManager::selectionChanged, this, [this](int index) {
        m_deletePointBtn->setEnabled(index >= 0);
        updateSegmentButtons();
    });

    connect(m_segmentManager, &SegmentManager::multiSelectionChanged, this, [this](const std::vector<int>& selected) {
        // Enable Create Line when exactly 2 points selected
        m_createLineBtn->setEnabled(selected.size() == 2);
        // Enable Create Arc when exactly 3 points selected
        m_createArcBtn->setEnabled(selected.size() == 3);
        // Enable Create Tangent Arc when exactly 2 points selected
        m_createTangentArcBtn->setEnabled(selected.size() == 2);

        // Update status bar with selection info
        if (selected.size() > 1) {
            QString pts;
            for (size_t i = 0; i < selected.size(); ++i) {
                if (i > 0) pts += ", ";
                pts += QString::number(selected[i] + 1);
            }
            updateStatusBar(QString("Selected %1 points: [%2]").arg(selected.size()).arg(pts));
        }
    });

    connect(m_segmentManager, &SegmentManager::segmentCreated, this, [this](int index) {
        updateSegmentButtons();
        // Enable export button when we have segments
        m_exportSegmentsBtn->setEnabled(m_segmentManager->segmentCount() > 0);
        updateStatusBar(QString("Created segment #%1").arg(index + 1));
    });
}

void MainWindow::setupMenuBar()
{
    // === File Menu ===
    QMenu* fileMenu = menuBar()->addMenu(tr("&File"));

    QAction* importAction = fileMenu->addAction(tr("&Import STL..."));
    importAction->setShortcut(QKeySequence::Open);
    importAction->setIcon(QIcon::fromTheme("document-open"));
    connect(importAction, &QAction::triggered, this, &MainWindow::onImportSTL);

    fileMenu->addSeparator();

    QAction* openProjectAction = fileMenu->addAction(tr("&Open Project..."));
    openProjectAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    openProjectAction->setIcon(QIcon::fromTheme("document-open"));
    connect(openProjectAction, &QAction::triggered, this, &MainWindow::onOpenProject);

    QAction* saveProjectAction = fileMenu->addAction(tr("&Save Project..."));
    saveProjectAction->setShortcut(QKeySequence::Save);
    saveProjectAction->setIcon(QIcon::fromTheme("document-save"));
    connect(saveProjectAction, &QAction::triggered, this, &MainWindow::onSaveProject);

    fileMenu->addSeparator();

    QAction* exportStepAction = fileMenu->addAction(tr("Export &STEP..."));
    exportStepAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    exportStepAction->setEnabled(false); // Enable after Phase 3
    connect(exportStepAction, &QAction::triggered, this, &MainWindow::onExportSTEP);

    QAction* exportLraAction = fileMenu->addAction(tr("Export &LRA..."));
    exportLraAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L));
    exportLraAction->setEnabled(false); // Enable after Phase 3
    connect(exportLraAction, &QAction::triggered, this, &MainWindow::onExportLRA);

    fileMenu->addSeparator();

    QAction* exitAction = fileMenu->addAction(tr("E&xit"));
    exitAction->setShortcut(QKeySequence::Quit);
    connect(exitAction, &QAction::triggered, this, &QMainWindow::close);

    // === View Menu ===
    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));

    QAction* xrayAction = viewMenu->addAction(tr("&X-Ray Mode"));
    xrayAction->setCheckable(true);
    xrayAction->setShortcut(QKeySequence(Qt::Key_X));
    connect(xrayAction, &QAction::toggled, this, &MainWindow::onToggleXRay);

    viewMenu->addSeparator();

    QAction* frontAction = viewMenu->addAction(tr("&Front"));
    frontAction->setShortcut(QKeySequence(Qt::Key_1));
    connect(frontAction, &QAction::triggered, this, &MainWindow::onViewFront);

    QAction* topAction = viewMenu->addAction(tr("&Top"));
    topAction->setShortcut(QKeySequence(Qt::Key_2));
    connect(topAction, &QAction::triggered, this, &MainWindow::onViewTop);

    QAction* rightAction = viewMenu->addAction(tr("&Right"));
    rightAction->setShortcut(QKeySequence(Qt::Key_3));
    connect(rightAction, &QAction::triggered, this, &MainWindow::onViewRight);

    QAction* isoAction = viewMenu->addAction(tr("&Isometric"));
    isoAction->setShortcut(QKeySequence(Qt::Key_0));
    connect(isoAction, &QAction::triggered, this, &MainWindow::onViewIsometric);

    viewMenu->addSeparator();

    QAction* resetAction = viewMenu->addAction(tr("Reset &Camera"));
    resetAction->setShortcut(QKeySequence(Qt::Key_R));
    connect(resetAction, &QAction::triggered, this, &MainWindow::onResetCamera);

    // === Tools Menu ===
    QMenu* toolsMenu = menuBar()->addMenu(tr("&Tools"));

    QAction* pickAction = toolsMenu->addAction(tr("&Pick Points"));
    pickAction->setCheckable(true);
    pickAction->setShortcut(QKeySequence(Qt::Key_P));
    connect(pickAction, &QAction::toggled, this, &MainWindow::onTogglePicking);

    QAction* snapAction = toolsMenu->addAction(tr("&Snap to Centerline"));
    snapAction->setCheckable(true);
    snapAction->setShortcut(QKeySequence(Qt::Key_S));
    connect(snapAction, &QAction::toggled, this, &MainWindow::onToggleSnap);

    toolsMenu->addSeparator();

    QAction* autoExtractAction = toolsMenu->addAction(tr("&Auto Extract Centerline"));
    autoExtractAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    connect(autoExtractAction, &QAction::triggered, this, &MainWindow::onAutoExtractCenterline);

    // === Help Menu ===
    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));

    QAction* aboutAction = helpMenu->addAction(tr("&About TubeCAD"));
    connect(aboutAction, &QAction::triggered, this, [this]() {
        QMessageBox::about(this, tr("About TubeCAD"),
            tr("<h3>TubeCAD v1.0.0</h3>"
               "<p>Phan Mem Ky Thuat Nguoc Ong Dan</p>"
               "<p>Chuyen doi STL → STEP → LRA/YBC</p>"
               "<p>© 2026 TubeCAD Team</p>"));
    });

#ifdef TUBECAD_NEW_MODEL
    // === Feature Menu ===
    QMenu* featureMenu = menuBar()->addMenu(tr("&Features"));

    m_newSketchAction = featureMenu->addAction(tr("New Sketch..."));
    m_newSketchAction->setShortcut(QKeySequence("Ctrl+Shift+S"));
    connect(m_newSketchAction, &QAction::triggered, this, &MainWindow::onNewSketch);

    featureMenu->addSeparator();

    m_extrudeAction = featureMenu->addAction(tr("Extrude..."));
    m_extrudeAction->setEnabled(false);
    connect(m_extrudeAction, &QAction::triggered, this, &MainWindow::onExtrude);

    m_cutExtrudeAction = featureMenu->addAction(tr("Cut Extrude..."));
    m_cutExtrudeAction->setEnabled(false);
    connect(m_cutExtrudeAction, &QAction::triggered, this, &MainWindow::onCutExtrude);

    m_revolveAction = featureMenu->addAction(tr("Revolve..."));
    m_revolveAction->setEnabled(false);
    connect(m_revolveAction, &QAction::triggered, this, &MainWindow::onRevolve);

    featureMenu->addSeparator();

    m_filletAction = featureMenu->addAction(tr("Fillet..."));
    m_filletAction->setEnabled(false);
    connect(m_filletAction, &QAction::triggered, this, &MainWindow::onFillet);

    m_chamferAction = featureMenu->addAction(tr("Chamfer..."));
    m_chamferAction->setEnabled(false);
    connect(m_chamferAction, &QAction::triggered, this, &MainWindow::onChamfer);
#endif
}

void MainWindow::setupToolBar()
{
    QToolBar* toolbar = addToolBar(tr("Main Toolbar"));
    toolbar->setMovable(false);

    // Import
    QAction* importAction = toolbar->addAction(tr("Import STL"));
    importAction->setIcon(QIcon::fromTheme("document-open"));
    connect(importAction, &QAction::triggered, this, &MainWindow::onImportSTL);

    toolbar->addSeparator();

    // View modes
    QAction* xrayAction = toolbar->addAction(tr("X-Ray"));
    xrayAction->setCheckable(true);
    connect(xrayAction, &QAction::toggled, this, &MainWindow::onToggleXRay);

    QAction* resetCameraAction = toolbar->addAction(tr("Reset View"));
    connect(resetCameraAction, &QAction::triggered, this, &MainWindow::onResetCamera);

    toolbar->addSeparator();

    // Tools
    QAction* pickAction = toolbar->addAction(tr("Pick"));
    pickAction->setCheckable(true);
    connect(pickAction, &QAction::toggled, this, &MainWindow::onTogglePicking);

    QAction* snapAction = toolbar->addAction(tr("Snap"));
    snapAction->setCheckable(true);
    snapAction->setToolTip(tr("Snap to Centerline (S)"));
    connect(snapAction, &QAction::toggled, this, &MainWindow::onToggleSnap);

    toolbar->addSeparator();

    QAction* autoExtractAction = toolbar->addAction(tr("Auto Extract"));
    autoExtractAction->setToolTip(tr("Auto Extract Centerline (Ctrl+E)"));
    connect(autoExtractAction, &QAction::triggered, this, &MainWindow::onAutoExtractCenterline);

    // Create Sketch Toolbar (hidden by default, shown in Sketch mode)
    m_sketchToolbar = new SketchToolbar(this);
    addToolBar(Qt::TopToolBarArea, m_sketchToolbar);
    m_sketchToolbar->hide();

    // Sketch toolbar signals are connected in createConnections()
}

void MainWindow::setupStatusBar()
{
    m_statusLabel = new QLabel(tr("Ready"));
    m_polygonLabel = new QLabel(tr("Polygons: 0"));
    m_progressBar = new QProgressBar();
    m_progressBar->setMaximumWidth(150);
    m_progressBar->setVisible(false);

    statusBar()->addWidget(m_statusLabel, 1);
    statusBar()->addPermanentWidget(m_progressBar);
    statusBar()->addPermanentWidget(m_polygonLabel);
}

void MainWindow::setupDockWidgets()
{
    // Properties panel (Phase 4)
    m_propertiesDock = new QDockWidget(tr("Properties"), this);
    m_propertiesDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_propertiesDock->setWidget(new QLabel(tr("Properties Panel - Coming in Phase 4")));
    addDockWidget(Qt::RightDockWidgetArea, m_propertiesDock);
    m_propertiesDock->hide(); // Hide until Phase 4

    // Scene tree (Phase 4)
    m_sceneTreeDock = new QDockWidget(tr("Scene"), this);
    m_sceneTreeDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_sceneTreeDock->setWidget(new QLabel(tr("Scene Tree - Coming in Phase 4")));
    addDockWidget(Qt::LeftDockWidgetArea, m_sceneTreeDock);
    m_sceneTreeDock->hide(); // Hide until Phase 4

    // === Roll Cage Designer Dock ===
    // Create Roll Cage Project
    m_rollCageProject = new RollCageProject(this);

#ifdef TUBECAD_NEW_MODEL
    // Create new parametric document
    m_partDocument = new TubeCAD::Model::PartDocument(this);
    m_partDocument->setName("Untitled");

    // Create sketch visualization and interaction support
    m_sketchVisualizer = new SketchVisualizer(m_vtkWidget->getRenderer(), this);

    m_sketchInteractorStyle = vtkSmartPointer<SketchInteractorStyle>::New();
    m_sketchInteractorStyle->SetDefaultRenderer(m_vtkWidget->getRenderer());
    m_sketchInteractorStyle->SetVisualizer(m_sketchVisualizer);

    // Connect sketch interactor signals
    connect(m_sketchInteractorStyle, &SketchInteractorStyle::sketchModified,
            this, [this]() {
                if (m_sketchVisualizer) {
                    m_sketchVisualizer->updateAll();
                }
                // Update DOF display
                if (m_sketchToolbar && m_currentSketch) {
                    m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
                }
                updateFeatureVisualization();
            });

    connect(m_sketchInteractorStyle, &SketchInteractorStyle::drawingStarted,
            this, [this]() {
                updateStatusBar("Drawing...");
            });

    connect(m_sketchInteractorStyle, &SketchInteractorStyle::drawingEnded,
            this, [this]() {
                updateStatusBar("Drawing completed");
            });

    // Feature Tree dock
    m_featureTreeDock = new QDockWidget(tr("Feature Tree"), this);
    m_featureTreeWidget = new FeatureTreeWidget(m_featureTreeDock);
    m_featureTreeDock->setWidget(m_featureTreeWidget);
    addDockWidget(Qt::LeftDockWidgetArea, m_featureTreeDock);

    // Feature Property dock
    m_featurePropertyDock = new QDockWidget(tr("Properties"), this);
    m_featurePropertyPanel = new FeaturePropertyPanel(m_featurePropertyDock);
    m_featurePropertyDock->setWidget(m_featurePropertyPanel);
    addDockWidget(Qt::RightDockWidgetArea, m_featurePropertyDock);
#endif

    // Create Roll Cage Dock
    m_rollCageDock = new RollCageDock(this);
    m_rollCageDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    addDockWidget(Qt::LeftDockWidgetArea, m_rollCageDock);

    // Connect dock to VTK renderer, viewer widget, and project
    m_rollCageDock->setRenderer(m_vtkWidget->getRenderer());
    m_rollCageDock->setViewerWidget(m_vtkWidget);
    m_rollCageDock->setProject(m_rollCageProject);

    // Connect VTK picker to Roll Cage Dock for point picking
    connect(m_vtkWidget, &VTKViewerWidget::pointPicked,
            m_rollCageDock, &RollCageDock::onPointPickedFromMesh);

    // Connect actor picking for plane/axis selection
    connect(m_vtkWidget, &VTKViewerWidget::actorPicked,
            m_rollCageDock, &RollCageDock::onActorPicked);

    // Connect picked point drag for datum creation mode
    connect(m_vtkWidget, &VTKViewerWidget::pickedPointDragged,
            m_rollCageDock, &RollCageDock::onPickedPointDragged);

    // Connect dock signals
    connect(m_rollCageDock, &RollCageDock::newProjectRequested, this, [this]() {
        updateStatusBar(tr("New Roll Cage project created"));
    });

    connect(m_rollCageDock, &RollCageDock::errorMessage, this, [this](const QString& error) {
        QMessageBox::warning(this, tr("Roll Cage Error"), error);
        updateStatusBar(tr("Error: %1").arg(error));
    });
}

void MainWindow::setupTubePanel()
{
    m_tubePanelDock = new QDockWidget(tr("Tube Builder"), this);
    m_tubePanelDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    QWidget* panel = new QWidget();
    QVBoxLayout* layout = new QVBoxLayout(panel);

    // Parameters group
    QGroupBox* paramsGroup = new QGroupBox(tr("Tube Parameters"));
    QFormLayout* paramsLayout = new QFormLayout(paramsGroup);

    m_diameterSpin = new QDoubleSpinBox();
    m_diameterSpin->setRange(1, 500);
    m_diameterSpin->setValue(50);
    m_diameterSpin->setSuffix(" mm");
    m_diameterSpin->setDecimals(1);
    paramsLayout->addRow(tr("Outer Diameter:"), m_diameterSpin);

    m_bendRadiusSpin = new QDoubleSpinBox();
    m_bendRadiusSpin->setRange(10, 1000);
    m_bendRadiusSpin->setValue(75);
    m_bendRadiusSpin->setSuffix(" mm");
    m_bendRadiusSpin->setDecimals(1);
    paramsLayout->addRow(tr("Bend Radius (CLR):"), m_bendRadiusSpin);

    layout->addWidget(paramsGroup);

    // PI Points group
    QGroupBox* pointsGroup = new QGroupBox(tr("PI Points"));
    QVBoxLayout* pointsLayout = new QVBoxLayout(pointsGroup);

    m_piPointList = new QListWidget();
    m_piPointList->setMinimumHeight(150);
    pointsLayout->addWidget(m_piPointList);

    QHBoxLayout* pointButtonsLayout = new QHBoxLayout();
    QPushButton* removeBtn = new QPushButton(tr("Remove"));
    QPushButton* clearBtn = new QPushButton(tr("Clear All"));
    pointButtonsLayout->addWidget(removeBtn);
    pointButtonsLayout->addWidget(clearBtn);
    pointsLayout->addLayout(pointButtonsLayout);

    connect(removeBtn, &QPushButton::clicked, this, &MainWindow::onRemovePIPoint);
    connect(clearBtn, &QPushButton::clicked, this, &MainWindow::onClearPIPoints);

    layout->addWidget(pointsGroup);

    // === Segment Mode group (Interactive Drawing) ===
    QGroupBox* segmentGroup = new QGroupBox(tr("Segment Drawing"));
    QVBoxLayout* segmentLayout = new QVBoxLayout(segmentGroup);

    // Mode selector
    QHBoxLayout* modeLayout = new QHBoxLayout();
    modeLayout->addWidget(new QLabel(tr("Mode:")));
    m_segmentModeCombo = new QComboBox();
    m_segmentModeCombo->addItem(tr("Pick Points"), 0);
    m_segmentModeCombo->addItem(tr("Line (2 pts)"), 1);
    m_segmentModeCombo->addItem(tr("Arc (3 pts)"), 2);
    m_segmentModeCombo->setToolTip(tr("Select segment type to create"));
    connect(m_segmentModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onSegmentModeChanged);
    modeLayout->addWidget(m_segmentModeCombo);
    segmentLayout->addLayout(modeLayout);

    // Transparent mesh checkbox
    m_transparentMeshCheck = new QCheckBox(tr("Transparent Mesh"));
    m_transparentMeshCheck->setToolTip(tr("Make STL mesh semi-transparent for easier point adjustment"));
    connect(m_transparentMeshCheck, &QCheckBox::toggled, this, [this](bool checked) {
        m_vtkWidget->setMeshOpacity(checked ? 0.3 : 1.0);
    });
    segmentLayout->addWidget(m_transparentMeshCheck);

    // Drag mode checkbox
    m_dragModeCheck = new QCheckBox(tr("Drag Mode (adjust points)"));
    m_dragModeCheck->setToolTip(tr("ON: Click to drag existing points\nOFF: Click to add new points on mesh"));
    m_dragModeCheck->setChecked(false);  // Default: add mode
    connect(m_dragModeCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_vtkWidget->interactorStyle()) {
            m_vtkWidget->interactorStyle()->SetDragModeEnabled(checked);
        }
        updateStatusBar(checked ? tr("Drag Mode: Click and drag to move points")
                                : tr("Add Mode: Click on mesh to add new points"));
    });
    segmentLayout->addWidget(m_dragModeCheck);

    // Segment creation buttons
    QHBoxLayout* segBtnLayout = new QHBoxLayout();
    m_createLineBtn = new QPushButton(tr("Create Line"));
    m_createArcBtn = new QPushButton(tr("Create Arc"));
    m_createLineBtn->setEnabled(false);
    m_createArcBtn->setEnabled(false);
    m_createLineBtn->setToolTip(tr("Create line segment from 2 selected points"));
    m_createArcBtn->setToolTip(tr("Create arc segment from 3 selected points"));
    connect(m_createLineBtn, &QPushButton::clicked, this, &MainWindow::onCreateLineSegment);
    connect(m_createArcBtn, &QPushButton::clicked, this, &MainWindow::onCreateArcSegment);
    segBtnLayout->addWidget(m_createLineBtn);
    segBtnLayout->addWidget(m_createArcBtn);
    segmentLayout->addLayout(segBtnLayout);

    // Tangent arc button (for connecting two line segments)
    m_createTangentArcBtn = new QPushButton(tr("Create Tangent Arc"));
    m_createTangentArcBtn->setEnabled(false);
    m_createTangentArcBtn->setToolTip(tr("Create tangent arc between two line segments\n"
                                         "Select 2 line segments first, arc uses bend radius from Tube Diameter"));
    connect(m_createTangentArcBtn, &QPushButton::clicked, this, &MainWindow::onCreateTangentArc);
    segmentLayout->addWidget(m_createTangentArcBtn);

    // Delete and clear buttons
    QHBoxLayout* segClearLayout = new QHBoxLayout();
    m_deletePointBtn = new QPushButton(tr("Delete Point"));
    m_clearSegmentsBtn = new QPushButton(tr("Clear All"));
    m_deletePointBtn->setEnabled(false);
    connect(m_deletePointBtn, &QPushButton::clicked, this, &MainWindow::onDeleteSelectedPoint);
    connect(m_clearSegmentsBtn, &QPushButton::clicked, this, &MainWindow::onClearAllSegments);
    segClearLayout->addWidget(m_deletePointBtn);
    segClearLayout->addWidget(m_clearSegmentsBtn);
    segmentLayout->addLayout(segClearLayout);

    // Export segments as solid tube
    m_exportSegmentsBtn = new QPushButton(tr("Build && Export Segments"));
    m_exportSegmentsBtn->setEnabled(false);
    m_exportSegmentsBtn->setToolTip(tr("Build solid tube from Line/Arc segments and export to STEP file"));
    connect(m_exportSegmentsBtn, &QPushButton::clicked, this, &MainWindow::onExportSegmentsSTEP);
    segmentLayout->addWidget(m_exportSegmentsBtn);

    layout->addWidget(segmentGroup);

    // Build group
    QGroupBox* buildGroup = new QGroupBox(tr("Build & Export"));
    QVBoxLayout* buildLayout = new QVBoxLayout(buildGroup);

    m_autoExtractBtn = new QPushButton(tr("Auto Extract Centerline"));
    m_autoExtractBtn->setEnabled(false);
    m_autoExtractBtn->setToolTip(tr("Automatically extract centerline from loaded STL (Ctrl+E)"));
    connect(m_autoExtractBtn, &QPushButton::clicked, this, &MainWindow::onAutoExtractCenterline);
    buildLayout->addWidget(m_autoExtractBtn);

    m_buildButton = new QPushButton(tr("Build Tube"));
    m_buildButton->setEnabled(false);
    connect(m_buildButton, &QPushButton::clicked, this, &MainWindow::onBuildTube);
    buildLayout->addWidget(m_buildButton);

    QHBoxLayout* exportLayout = new QHBoxLayout();
    m_exportStepBtn = new QPushButton(tr("Export STEP"));
    m_exportLraBtn = new QPushButton(tr("Export LRA"));
    m_exportStepBtn->setEnabled(false);
    m_exportLraBtn->setEnabled(false);
    connect(m_exportStepBtn, &QPushButton::clicked, this, &MainWindow::onExportSTEP);
    connect(m_exportLraBtn, &QPushButton::clicked, this, &MainWindow::onExportLRA);
    exportLayout->addWidget(m_exportStepBtn);
    exportLayout->addWidget(m_exportLraBtn);
    buildLayout->addLayout(exportLayout);

    layout->addWidget(buildGroup);
    layout->addStretch();

    m_tubePanelDock->setWidget(panel);
    addDockWidget(Qt::RightDockWidgetArea, m_tubePanelDock);
}

void MainWindow::createConnections()
{
    // STL Loader signals
    connect(m_stlLoader, &StlLoader::loadStarted,
            this, &MainWindow::onStlLoadStarted);
    connect(m_stlLoader, &StlLoader::loadComplete,
            this, &MainWindow::onStlLoadComplete);
    connect(m_stlLoader, &StlLoader::loadError,
            this, &MainWindow::onStlLoadError);
    connect(m_stlLoader, &StlLoader::loadProgress,
            this, &MainWindow::onStlLoadProgress);

    // VTK Widget signals - picking now handled by RollCageDock
    // (Connection moved to setupDockWidgets for Roll Cage Designer)
    // Legacy PI Points panel uses centerlinePicked instead

    // Connect centerline picking (snap-to-centerline)
    connect(m_vtkWidget, &VTKViewerWidget::centerlinePicked,
            this, &MainWindow::onAddCenterlinePoint);

    // Centerline extractor signals
    connect(m_centerlineExtractor, &CenterlineExtractor::progressChanged,
            this, &MainWindow::onExtractionProgress);
    connect(m_centerlineExtractor, &CenterlineExtractor::extractionComplete,
            this, &MainWindow::onExtractionComplete);

    // Connect diameter spinbox to VTK viewer for surface-to-centerline offset
    connect(m_diameterSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            m_vtkWidget, &VTKViewerWidget::setTubeDiameter);

    // Also update SegmentManager tube preview radius when diameter changes
    connect(m_diameterSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double diameter) {
        if (m_segmentManager) {
            m_segmentManager->setTubeRadius(diameter / 2.0);
            // Also update point radius proportionally
            double pointRadius = diameter / 10.0;
            if (pointRadius < 1.0) pointRadius = 1.0;
            m_segmentManager->setPointRadius(pointRadius);
            m_vtkWidget->renderWindow()->Render();
        }
    });

#ifdef TUBECAD_NEW_MODEL
    // Connect PartDocument signals to FeatureTree
    connect(m_partDocument, &TubeCAD::Model::PartDocument::featureAdded,
            this, [this](int featureId) {
        if (auto* feature = m_partDocument->feature(featureId)) {
            m_featureTreeWidget->addFeature(feature);
        }
    });

    connect(m_partDocument, &TubeCAD::Model::PartDocument::featureRemoved,
            this, [this](int featureId) {
        m_featureTreeWidget->removeFeature(featureId);
    });

    connect(m_partDocument, &TubeCAD::Model::PartDocument::featureModified,
            this, [this](int featureId) {
        m_featureTreeWidget->updateFeature(featureId);
    });

    // Connect FeatureTree selection to PropertyPanel
    connect(m_featureTreeWidget, &FeatureTreeWidget::featureSelected,
            m_featurePropertyPanel, &FeaturePropertyPanel::setFeature);

    // Connect FeatureTree delete sketch request
    connect(m_featureTreeWidget, &FeatureTreeWidget::deleteSketchRequested,
            this, &MainWindow::onDeleteSketchRequested);

    // Connect FeatureTree sketch double-click to edit
    connect(m_featureTreeWidget, &FeatureTreeWidget::sketchDoubleClicked,
            this, &MainWindow::onEditSketch);

    // Connect PropertyPanel changes to document
    connect(m_featurePropertyPanel, &FeaturePropertyPanel::featureModified,
            this, [this](int featureId) {
        m_partDocument->recompute();
        m_featureTreeWidget->updateFeature(featureId);
    });

    // Connect sketch toolbar to sketch operations
    if (m_sketchToolbar) {
        connect(m_sketchToolbar, &SketchToolbar::closeSketch,
                this, &MainWindow::onCloseSketch);

        connect(m_sketchToolbar, &SketchToolbar::lineToolActivated,
                this, &MainWindow::onSketchLineTool);
        connect(m_sketchToolbar, &SketchToolbar::circleToolActivated,
                this, &MainWindow::onSketchCircleTool);
        connect(m_sketchToolbar, &SketchToolbar::rectangleToolActivated,
                this, &MainWindow::onSketchRectangleTool);
        connect(m_sketchToolbar, &SketchToolbar::arcToolActivated,
                this, &MainWindow::onSketchArcTool);
        connect(m_sketchToolbar, &SketchToolbar::trimToolActivated,
                this, &MainWindow::onSketchTrimTool);
        connect(m_sketchToolbar, &SketchToolbar::offsetToolActivated,
                this, &MainWindow::onSketchOffsetTool);

        // Constraint tool connections
        connect(m_sketchToolbar, &SketchToolbar::coincidentConstraint,
                this, &MainWindow::onCoincidentConstraint);
        connect(m_sketchToolbar, &SketchToolbar::horizontalConstraint,
                this, &MainWindow::onHorizontalConstraint);
        connect(m_sketchToolbar, &SketchToolbar::verticalConstraint,
                this, &MainWindow::onVerticalConstraint);
        connect(m_sketchToolbar, &SketchToolbar::parallelConstraint,
                this, &MainWindow::onParallelConstraint);
        connect(m_sketchToolbar, &SketchToolbar::perpendicularConstraint,
                this, &MainWindow::onPerpendicularConstraint);
        connect(m_sketchToolbar, &SketchToolbar::equalConstraint,
                this, &MainWindow::onEqualConstraint);
        connect(m_sketchToolbar, &SketchToolbar::distanceConstraint,
                this, &MainWindow::onDistanceConstraint);
        connect(m_sketchToolbar, &SketchToolbar::angleConstraint,
                this, &MainWindow::onAngleConstraint);
        connect(m_sketchToolbar, &SketchToolbar::radiusConstraint,
                this, &MainWindow::onRadiusConstraint);
        connect(m_sketchToolbar, &SketchToolbar::fixConstraint,
                this, &MainWindow::onFixConstraint);
    }
#endif
}

// === File Operations ===

void MainWindow::onImportSTL()
{
    QString filePath = QFileDialog::getOpenFileName(
        this,
        tr("Import STL File"),
        QString(),
        tr("STL Files (*.stl *.STL);;All Files (*.*)")
    );

    if (!filePath.isEmpty()) {
        loadSTLFile(filePath);
    }
}

void MainWindow::onSaveProject()
{
    QString filePath = m_currentProjectPath;

    if (filePath.isEmpty()) {
        QString defaultName = "project.tubeproj";
        if (!m_currentFilePath.isEmpty()) {
            QFileInfo fi(m_currentFilePath);
            defaultName = fi.baseName() + ".tubeproj";
        }

        filePath = QFileDialog::getSaveFileName(
            this,
            tr("Save Project"),
            defaultName,
            ProjectManager::fileFilter()
        );
    }

    if (filePath.isEmpty()) return;

    // Ensure correct extension
    if (!filePath.endsWith(".tubeproj", Qt::CaseInsensitive)) {
        filePath += ".tubeproj";
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);

    bool success = m_projectManager->saveProject(
        filePath,
        m_segmentManager,
        m_currentFilePath,
        m_diameterSpin->value(),
        m_bendRadiusSpin->value()
    );

    // Also save RollCageProject (tubes) alongside the main project
    if (success && m_rollCageProject && m_rollCageProject->tubeCount() > 0) {
        QString rollCagePath = filePath;
        rollCagePath.replace(".tubeproj", ".rollcage.json");
        if (!m_rollCageProject->saveProject(rollCagePath)) {
            qWarning() << "Failed to save RollCageProject to" << rollCagePath;
        }
    }

    QApplication::restoreOverrideCursor();

    if (success) {
        m_currentProjectPath = filePath;
        m_undoStack->setClean();
        updateStatusBar(QString("Project saved: %1").arg(filePath));
        QMessageBox::information(this, tr("Save Project"),
            tr("Project saved successfully to:\n%1").arg(filePath));
    } else {
        QMessageBox::critical(this, tr("Save Error"),
            tr("Failed to save project:\n%1").arg(m_projectManager->lastError()));
    }
}

void MainWindow::onOpenProject()
{
    QString filePath = QFileDialog::getOpenFileName(
        this,
        tr("Open Project"),
        QString(),
        ProjectManager::fileFilter()
    );

    if (filePath.isEmpty()) return;

    QApplication::setOverrideCursor(Qt::WaitCursor);

    QString stlFilePath;
    double outerDiameter, bendRadius;

    bool success = m_projectManager->loadProject(
        filePath,
        m_segmentManager,
        stlFilePath,
        outerDiameter,
        bendRadius
    );

    QApplication::restoreOverrideCursor();

    if (success) {
        m_currentProjectPath = filePath;

        // Also load RollCageProject (tubes) if exists
        QString rollCagePath = filePath;
        rollCagePath.replace(".tubeproj", ".rollcage.json");
        if (m_rollCageProject && QFile::exists(rollCagePath)) {
            if (m_rollCageProject->loadProject(rollCagePath)) {
                qDebug() << "Loaded RollCageProject with" << m_rollCageProject->tubeCount() << "tubes";
            } else {
                qWarning() << "Failed to load RollCageProject from" << rollCagePath;
            }
        }

        // Update UI with loaded parameters
        m_diameterSpin->setValue(outerDiameter);
        m_bendRadiusSpin->setValue(bendRadius);

        // Load STL file if exists
        if (!stlFilePath.isEmpty() && QFile::exists(stlFilePath)) {
            loadSTLFile(stlFilePath);
        } else if (!stlFilePath.isEmpty()) {
            // STL file not found - ask user
            QMessageBox::warning(this, tr("STL File Not Found"),
                tr("The STL file referenced in the project was not found:\n%1\n\n"
                   "Please import the STL file manually.").arg(stlFilePath));
        }

        // Clear undo stack for fresh start
        m_undoStack->clear();
        m_undoStack->setClean();

        // Update tube preview radius
        m_segmentManager->setTubeRadius(outerDiameter / 2.0);
        m_vtkWidget->setTubeDiameter(outerDiameter);

        // Set point radius proportional to tube diameter for visibility
        // Point radius = diameter / 10 (e.g., 50mm tube -> 5mm points)
        double pointRadius = outerDiameter / 10.0;
        if (pointRadius < 1.0) pointRadius = 1.0;  // Minimum 1mm
        m_segmentManager->setPointRadius(pointRadius);

        // Enable segment mode and drag mode if we have loaded points
        // This allows user to immediately edit the loaded points
        if (m_segmentManager->pointCount() > 0) {
            // Enable segment mode
            m_vtkWidget->setSegmentModeEnabled(true);

            // Enable drag mode for editing existing points
            m_dragModeCheck->setChecked(true);

            // Update segment buttons state
            updateSegmentButtons();
        }

        // Render
        m_vtkWidget->renderWindow()->Render();

        updateStatusBar(QString("Project loaded: %1 (%2 points, %3 segments)")
            .arg(QFileInfo(filePath).fileName())
            .arg(m_segmentManager->pointCount())
            .arg(m_segmentManager->segmentCount()));
    } else {
        QMessageBox::critical(this, tr("Load Error"),
            tr("Failed to load project:\n%1").arg(m_projectManager->lastError()));
    }
}

void MainWindow::loadSTLFile(const QString& filePath)
{
    m_currentFilePath = filePath;
    m_stlLoader->loadAsync(filePath);
}

void MainWindow::onStlLoadStarted(const QString& filePath)
{
    m_progressBar->setVisible(true);
    m_progressBar->setRange(0, 0); // Indeterminate
    updateStatusBar(QString("Loading: %1").arg(QFileInfo(filePath).fileName()));
    QApplication::setOverrideCursor(Qt::WaitCursor);
}

void MainWindow::onStlLoadComplete(vtkPolyData* data)
{
    m_progressBar->setVisible(false);
    QApplication::restoreOverrideCursor();

    if (data) {
        m_vtkWidget->setMeshData(data);
        m_vtkWidget->resetCamera();

        // Get detailed info from loader
        const auto& result = m_stlLoader->lastResult();

        QString statusMsg;
        if (result.wasDecimated) {
            statusMsg = QString("Loaded: %1 (Decimated: %L2 -> %L3 triangles)")
                .arg(QFileInfo(m_currentFilePath).fileName())
                .arg(result.originalTriangles)
                .arg(result.displayTriangles);
        } else {
            statusMsg = QString("Loaded: %1 (%L2 triangles)")
                .arg(QFileInfo(m_currentFilePath).fileName())
                .arg(result.displayTriangles);
        }

        updateStatusBar(statusMsg);
        updatePolygonCount(result.displayTriangles, result.originalTriangles, result.wasDecimated);

        // Enable auto extract button
        m_autoExtractBtn->setEnabled(true);

        setWindowTitle(QString("TubeCAD - %1").arg(QFileInfo(m_currentFilePath).fileName()));
    }
}

void MainWindow::onStlLoadProgress(int percent, const QString& stage)
{
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(percent);
    updateStatusBar(QString("Loading: %1 (%2%)").arg(stage).arg(percent));
}

void MainWindow::onStlLoadError(const QString& error)
{
    m_progressBar->setVisible(false);
    QApplication::restoreOverrideCursor();

    QMessageBox::critical(this, tr("Error"), tr("Failed to load STL: %1").arg(error));
    updateStatusBar("Error loading file");
}

void MainWindow::onExportSTEP()
{
    if (!m_tubeBuilder->validate()) {
        QMessageBox::warning(this, tr("Export STEP"),
            tr("No tube built. Build a tube first."));
        return;
    }

    QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Export STEP File"),
        QString(),
        tr("STEP Files (*.step *.stp);;All Files (*.*)")
    );

    if (!filePath.isEmpty()) {
        if (m_tubeBuilder->exportSTEP(filePath.toStdString())) {
            updateStatusBar(QString("Exported: %1").arg(QFileInfo(filePath).fileName()));
            QMessageBox::information(this, tr("Export STEP"),
                tr("STEP file exported successfully."));
        } else {
            QMessageBox::critical(this, tr("Export STEP"),
                tr("Failed to export STEP: %1").arg(QString::fromStdString(m_tubeBuilder->lastError())));
        }
    }
}

void MainWindow::onExportLRA()
{
    if (m_tubeBuilder->nodeCount() < 3) {
        QMessageBox::warning(this, tr("Export LRA"),
            tr("Need at least 3 PI points for LRA export."));
        return;
    }

    QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Export LRA File"),
        QString(),
        tr("CSV Files (*.csv);;All Files (*.*)")
    );

    if (!filePath.isEmpty()) {
        if (m_tubeBuilder->exportLRA(filePath.toStdString())) {
            updateStatusBar(QString("Exported: %1").arg(QFileInfo(filePath).fileName()));
            QMessageBox::information(this, tr("Export LRA"),
                tr("LRA file exported successfully."));
        } else {
            QMessageBox::critical(this, tr("Export LRA"),
                tr("Failed to export LRA: %1").arg(QString::fromStdString(m_tubeBuilder->lastError())));
        }
    }
}

// === View Operations ===

void MainWindow::onToggleXRay(bool enabled)
{
    m_xrayEnabled = enabled;
    m_vtkWidget->setXRayMode(enabled);
    updateStatusBar(enabled ? "X-Ray mode enabled" : "X-Ray mode disabled");
}

void MainWindow::onResetCamera()
{
    m_vtkWidget->resetCamera();
}

void MainWindow::onViewFront()
{
    m_vtkWidget->setViewFront();
}

void MainWindow::onViewTop()
{
    m_vtkWidget->setViewTop();
}

void MainWindow::onViewRight()
{
    m_vtkWidget->setViewRight();
}

void MainWindow::onViewIsometric()
{
    m_vtkWidget->setViewIsometric();
}

// === Tools ===

void MainWindow::onTogglePicking(bool enabled)
{
    m_pickingEnabled = enabled;
    m_vtkWidget->setPickingEnabled(enabled);
    updateStatusBar(enabled ? "Picking enabled - Click on mesh to select points" : "Picking disabled");
}

void MainWindow::onToggleSnap(bool enabled)
{
    m_snapEnabled = enabled;
    m_vtkWidget->setSnapEnabled(enabled);
    if (enabled) {
        updateStatusBar("Snap mode enabled - Click on tube surface to snap to centerline");
    } else {
        updateStatusBar("Snap mode disabled");
    }
}

// === Helpers ===

void MainWindow::updateStatusBar(const QString& message)
{
    m_statusLabel->setText(message);
}

void MainWindow::updatePolygonCount(qint64 display, qint64 original, bool decimated)
{
    if (decimated) {
        m_polygonLabel->setText(QString("Polygons: %L1 (orig: %L2)").arg(display).arg(original));
    } else {
        m_polygonLabel->setText(QString("Polygons: %L1").arg(display));
    }
}

// === Events ===

void MainWindow::closeEvent(QCloseEvent* event)
{
    // Could add save prompt here
    event->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        const QList<QUrl> urls = event->mimeData()->urls();
        for (const QUrl& url : urls) {
            if (url.toLocalFile().toLower().endsWith(".stl")) {
                event->acceptProposedAction();
                return;
            }
        }
    }
}

void MainWindow::dropEvent(QDropEvent* event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    for (const QUrl& url : urls) {
        QString filePath = url.toLocalFile();
        if (filePath.toLower().endsWith(".stl")) {
            loadSTLFile(filePath);
            break;
        }
    }
}

// === Tube Operations ===

void MainWindow::onAddPIPoint(double x, double y, double z)
{
    if (!m_pickingEnabled) return;

    double radius = m_bendRadiusSpin->value();
    m_tubeBuilder->addNode(x, y, z, radius);

    // Add to tube preview visualization
    TubePreviewManager* preview = m_vtkWidget->tubePreview();
    if (preview) {
        preview->addPoint(x, y, z);
        preview->setVisible(true);
    }

    updatePIPointList();

    updateStatusBar(QString("Added PI #%1: (%2, %3, %4)")
        .arg(m_tubeBuilder->nodeCount())
        .arg(x, 0, 'f', 2)
        .arg(y, 0, 'f', 2)
        .arg(z, 0, 'f', 2));
}

void MainWindow::onAddCenterlinePoint(double x, double y, double z,
                                       double axisX, double axisY, double axisZ,
                                       double radius)
{
    if (!m_pickingEnabled && !m_snapEnabled) return;

    // Use detected radius as bend radius, or default if detection failed
    double bendRadius = (radius > 0) ? radius : m_bendRadiusSpin->value();
    m_tubeBuilder->addNode(x, y, z, bendRadius);

    // Add to tube preview visualization
    TubePreviewManager* preview = m_vtkWidget->tubePreview();
    if (preview) {
        preview->addPoint(x, y, z);
        preview->setVisible(true);
    }

    updatePIPointList();

    updateStatusBar(QString("Added PI #%1 (centerline): (%2, %3, %4) R=%5 Axis=(%6,%7,%8)")
        .arg(m_tubeBuilder->nodeCount())
        .arg(x, 0, 'f', 2)
        .arg(y, 0, 'f', 2)
        .arg(z, 0, 'f', 2)
        .arg(radius, 0, 'f', 1)
        .arg(axisX, 0, 'f', 3)
        .arg(axisY, 0, 'f', 3)
        .arg(axisZ, 0, 'f', 3));
}

void MainWindow::onRemovePIPoint()
{
    int row = m_piPointList->currentRow();
    if (row >= 0 && row < static_cast<int>(m_tubeBuilder->nodeCount())) {
        m_tubeBuilder->removeNode(static_cast<size_t>(row));

        // Remove from tube preview visualization
        TubePreviewManager* preview = m_vtkWidget->tubePreview();
        if (preview) {
            preview->removePoint(row);
        }

        updatePIPointList();
        updateStatusBar(QString("Removed PI #%1").arg(row + 1));
    }
}

void MainWindow::onClearPIPoints()
{
    m_tubeBuilder->clearNodes();

    // Clear tube preview visualization
    TubePreviewManager* preview = m_vtkWidget->tubePreview();
    if (preview) {
        preview->clearPoints();
    }

    updatePIPointList();
    m_exportStepBtn->setEnabled(false);
    m_exportLraBtn->setEnabled(false);
    updateStatusBar("Cleared all PI points");
}

void MainWindow::onBuildTube()
{
    // Update tube parameters
    m_tubeBuilder->setOuterDiameter(m_diameterSpin->value());
    m_tubeBuilder->setDefaultBendRadius(m_bendRadiusSpin->value());

    QApplication::setOverrideCursor(Qt::WaitCursor);
    updateStatusBar("Building tube...");

    // Build centerline
    if (!m_tubeBuilder->buildCenterline()) {
        QApplication::restoreOverrideCursor();
        QMessageBox::critical(this, tr("Build Error"),
            tr("Failed to build centerline: %1").arg(
                QString::fromStdString(m_tubeBuilder->lastError())));
        return;
    }

    // Build solid pipe
    if (!m_tubeBuilder->buildSolidPipe()) {
        QApplication::restoreOverrideCursor();
        QMessageBox::critical(this, tr("Build Error"),
            tr("Failed to build solid pipe: %1").arg(
                QString::fromStdString(m_tubeBuilder->lastError())));
        return;
    }

    QApplication::restoreOverrideCursor();

    // Enable export buttons
    m_exportStepBtn->setEnabled(true);
    m_exportLraBtn->setEnabled(m_tubeBuilder->nodeCount() >= 3);

    updateStatusBar(QString("Tube built successfully - %1 PI points, D=%2mm, CLR=%3mm")
        .arg(m_tubeBuilder->nodeCount())
        .arg(m_tubeBuilder->outerDiameter())
        .arg(m_tubeBuilder->defaultBendRadius()));

    QMessageBox::information(this, tr("Build Complete"),
        tr("Tube built successfully!\n\nYou can now export to STEP or LRA format."));
}

void MainWindow::updatePIPointList()
{
    m_piPointList->clear();

    for (size_t i = 0; i < m_tubeBuilder->nodeCount(); ++i) {
        const auto& node = m_tubeBuilder->node(i);
        QString text = QString("PI#%1: (%2, %3, %4) R=%5")
            .arg(i + 1)
            .arg(node.position.X(), 0, 'f', 1)
            .arg(node.position.Y(), 0, 'f', 1)
            .arg(node.position.Z(), 0, 'f', 1)
            .arg(node.bendRadius, 0, 'f', 1);
        m_piPointList->addItem(text);
    }

    // Enable build button if we have at least 2 points
    m_buildButton->setEnabled(m_tubeBuilder->nodeCount() >= 2);
}

// === Auto Centerline Extraction ===

void MainWindow::onAutoExtractCenterline()
{
    // Get the loaded mesh data
    const auto& loaderResult = m_stlLoader->lastResult();
    vtkPolyData* meshData = loaderResult.originalData ? loaderResult.originalData.Get()
                                                       : loaderResult.data.Get();

    if (!meshData || meshData->GetNumberOfPoints() < 100) {
        QMessageBox::warning(this, tr("Auto Extract"),
            tr("Please load an STL file first."));
        return;
    }

    // Clear existing PI points
    m_tubeBuilder->clearNodes();

    // Clear tube preview as well
    TubePreviewManager* preview = m_vtkWidget->tubePreview();
    if (preview) {
        preview->clearPoints();
    }

    updatePIPointList();

    // Show progress
    m_progressBar->setVisible(true);
    m_progressBar->setRange(0, 100);
    m_autoExtractBtn->setEnabled(false);
    QApplication::setOverrideCursor(Qt::WaitCursor);

    updateStatusBar("Extracting centerline...");

    // Run extraction (synchronous for now, could be made async)
    ExtractionResult result = m_centerlineExtractor->extract(meshData);

    QApplication::restoreOverrideCursor();
    m_progressBar->setVisible(false);
    m_autoExtractBtn->setEnabled(true);

    if (!result.success) {
        QMessageBox::critical(this, tr("Extraction Error"),
            tr("Failed to extract centerline: %1").arg(result.errorMessage));
        updateStatusBar("Extraction failed");
        return;
    }

    // Add extracted centerline points to TubeBuilder
    // Use bend points + endpoints for PI points
    double defaultBendRadius = m_bendRadiusSpin->value();

    // Get preview manager for visualization
    TubePreviewManager* tubePreview = m_vtkWidget->tubePreview();

    // Always add first point
    if (!result.centerline.empty()) {
        const auto& first = result.centerline.front();
        m_tubeBuilder->addNode(first.position.x(), first.position.y(), first.position.z(),
                                defaultBendRadius);
        if (tubePreview) {
            tubePreview->addPoint(first.position.x(), first.position.y(), first.position.z());
        }
    }

    // Add bend points
    for (int bendIdx : result.bendIndices) {
        const auto& pt = result.centerline[bendIdx];
        // Calculate bend radius from curvature (1/curvature)
        double bendRadius = (pt.curvature > 0.001) ? (1.0 / pt.curvature) : defaultBendRadius;
        m_tubeBuilder->addNode(pt.position.x(), pt.position.y(), pt.position.z(), bendRadius);
        if (tubePreview) {
            tubePreview->addPoint(pt.position.x(), pt.position.y(), pt.position.z());
        }
    }

    // Always add last point
    if (result.centerline.size() > 1) {
        const auto& last = result.centerline.back();
        m_tubeBuilder->addNode(last.position.x(), last.position.y(), last.position.z(),
                                defaultBendRadius);
        if (tubePreview) {
            tubePreview->addPoint(last.position.x(), last.position.y(), last.position.z());
        }
    }

    // Show tube preview
    if (tubePreview && m_tubeBuilder->nodeCount() > 0) {
        tubePreview->setVisible(true);
    }

    updatePIPointList();

    // Update tube diameter from detected radius
    if (result.averageRadius > 0) {
        m_diameterSpin->setValue(result.averageRadius * 2.0);
    }

    updateStatusBar(QString("Extracted centerline: %1 points, %2 bends, avg radius=%3mm, length=%4mm")
        .arg(result.centerline.size())
        .arg(result.bendIndices.size())
        .arg(result.averageRadius, 0, 'f', 1)
        .arg(result.totalLength, 0, 'f', 1));

    QMessageBox::information(this, tr("Extraction Complete"),
        tr("Centerline extracted successfully!\n\n"
           "Points: %1\n"
           "Bends detected: %2\n"
           "Average radius: %3 mm\n"
           "Total length: %4 mm\n\n"
           "You can now Build Tube or adjust PI points manually.")
        .arg(result.centerline.size())
        .arg(result.bendIndices.size())
        .arg(result.averageRadius, 0, 'f', 1)
        .arg(result.totalLength, 0, 'f', 1));
}

void MainWindow::onExtractionProgress(int percent, const QString& stage)
{
    m_progressBar->setValue(percent);
    updateStatusBar(QString("Extracting: %1 (%2%)").arg(stage).arg(percent));
}

void MainWindow::onExtractionComplete(const ExtractionResult& result)
{
    Q_UNUSED(result);
    // Already handled in onAutoExtractCenterline (sync call)
}

// === Segment Mode Operations ===

void MainWindow::onSegmentModeChanged(int index)
{
    // Enable segment mode when any mode is selected
    bool enabled = (index >= 0);
    m_vtkWidget->setSegmentModeEnabled(enabled);

    // Update segment manager tube radius from diameter spin
    if (m_segmentManager) {
        m_segmentManager->setTubeRadius(m_diameterSpin->value() / 2.0);
    }

    updateStatusBar(QString("Segment mode: %1").arg(m_segmentModeCombo->currentText()));
}

void MainWindow::updateSegmentButtons()
{
    if (!m_segmentManager) return;

    // Button states are mainly controlled by multiSelectionChanged signal
    // This function is for initial state and when point count changes
    int pointCount = m_segmentManager->pointCount();
    int selectionCount = m_segmentManager->selectionCount();

    // Enable based on selection count
    m_createLineBtn->setEnabled(selectionCount == 2);
    m_createArcBtn->setEnabled(selectionCount == 3);
    m_createTangentArcBtn->setEnabled(selectionCount == 2);

    // Delete point requires selection
    m_deletePointBtn->setEnabled(m_segmentManager->selectedPoint() >= 0);
}

void MainWindow::onCreateLineSegment()
{
    if (!m_segmentManager) return;

    // Use selected points (need exactly 2)
    const auto& selected = m_segmentManager->selectedPoints();
    if (selected.size() != 2) {
        QMessageBox::warning(this, tr("Create Line"),
            tr("Please select exactly 2 points to create a line segment.\n"
               "Use Ctrl+Click to multi-select points."));
        return;
    }

    int p1 = selected[0];
    int p2 = selected[1];

    // Use undo command
    auto* cmd = new CreateLineSegmentCommand(m_segmentManager, p1, p2);
    m_undoStack->push(cmd);

    int segIdx = cmd->createdSegmentIndex();
    if (segIdx >= 0) {
        updateStatusBar(QString("Created line segment #%1 from points %2 to %3")
            .arg(segIdx + 1).arg(p1 + 1).arg(p2 + 1));
        m_segmentManager->clearSelection();
        m_vtkWidget->renderWindow()->Render();
    }
}

void MainWindow::onCreateArcSegment()
{
    if (!m_segmentManager) return;

    // Use selected points (need exactly 3)
    const auto& selected = m_segmentManager->selectedPoints();
    if (selected.size() != 3) {
        QMessageBox::warning(this, tr("Create Arc"),
            tr("Please select exactly 3 points to create an arc segment.\n"
               "Points should be: start, middle (on arc), end.\n"
               "Use Ctrl+Click to multi-select points."));
        return;
    }

    int p1 = selected[0];  // Start
    int p2 = selected[1];  // Middle (arc passes through)
    int p3 = selected[2];  // End

    // Use undo command
    auto* cmd = new CreateArcSegmentCommand(m_segmentManager, p1, p2, p3);
    m_undoStack->push(cmd);

    int segIdx = cmd->createdSegmentIndex();
    if (segIdx >= 0) {
        updateStatusBar(QString("Created arc segment #%1 through points %2, %3, %4")
            .arg(segIdx + 1).arg(p1 + 1).arg(p2 + 1).arg(p3 + 1));
        m_segmentManager->clearSelection();
        m_vtkWidget->renderWindow()->Render();
    } else {
        QMessageBox::warning(this, tr("Create Arc"),
            tr("Failed to create arc - points may be collinear."));
    }
}

void MainWindow::onCreateTangentArc()
{
    if (!m_segmentManager) return;

    // Need exactly 2 selected points (endpoints of line segments to connect)
    const auto& selected = m_segmentManager->selectedPoints();
    if (selected.size() != 2) {
        QMessageBox::warning(this, tr("Create Tangent Arc"),
            tr("Please select exactly 2 points to create a tangent arc.\n\n"
               "The 2 points must be endpoints of different line segments.\n"
               "The arc will connect these endpoints with tangent continuity.\n\n"
               "Use Ctrl+Click to multi-select points."));
        return;
    }

    int p1 = selected[0];
    int p2 = selected[1];

    // Use bend radius from UI
    double bendRadius = m_bendRadiusSpin->value();
    if (bendRadius <= 0) {
        bendRadius = m_diameterSpin->value();  // Default to diameter if bend radius not set
    }

    // Use undo command
    auto* cmd = new CreateTangentArcCommand(m_segmentManager, p1, p2, bendRadius);
    m_undoStack->push(cmd);

    int arcIdx = cmd->createdSegmentIndex();
    if (arcIdx >= 0) {
        updateStatusBar(QString("Created tangent arc #%1 between points %2 and %3 (R=%4)")
            .arg(arcIdx + 1).arg(p1 + 1).arg(p2 + 1).arg(bendRadius, 0, 'f', 1));
        m_segmentManager->clearSelection();
        m_vtkWidget->renderWindow()->Render();
    } else {
        QMessageBox::warning(this, tr("Create Tangent Arc"),
            tr("Failed to create tangent arc.\n\n"
               "Possible reasons:\n"
               "- Selected points are not endpoints of line segments\n"
               "- Points are on the same segment\n"
               "- Lines are parallel or collinear"));
    }
}

void MainWindow::onDeleteSelectedPoint()
{
    if (!m_segmentManager) return;

    int selected = m_segmentManager->selectedPoint();
    if (selected >= 0) {
        // Use undo command
        auto* cmd = new RemovePointCommand(m_segmentManager, selected);
        m_undoStack->push(cmd);

        m_deletePointBtn->setEnabled(false);
        updateStatusBar(QString("Deleted point #%1").arg(selected + 1));
        m_vtkWidget->renderWindow()->Render();
    }
}

void MainWindow::onClearAllSegments()
{
    if (!m_segmentManager) return;

    // Use undo command
    auto* cmd = new ClearAllCommand(m_segmentManager);
    m_undoStack->push(cmd);

    m_deletePointBtn->setEnabled(false);
    m_createLineBtn->setEnabled(false);
    m_createArcBtn->setEnabled(false);
    m_createTangentArcBtn->setEnabled(false);
    m_exportSegmentsBtn->setEnabled(false);
    updateStatusBar("Cleared all segments and points");
    m_vtkWidget->renderWindow()->Render();
}

void MainWindow::onExportSegmentsSTEP()
{
    if (!m_segmentManager || !m_tubeBuilder) return;

    // Get segments from SegmentManager
    auto segments = m_segmentManager->getSegmentsForExport();
    if (segments.empty()) {
        QMessageBox::warning(this, tr("Export Segments"),
            tr("No segments to export. Create Line and Arc segments first."));
        return;
    }

    // Set tube parameters
    m_tubeBuilder->setOuterDiameter(m_diameterSpin->value());
    m_tubeBuilder->setDefaultBendRadius(m_bendRadiusSpin->value());

    // Build solid pipe from segments using TOROIDAL_SURFACE for bends
    // This creates STEP AP203 compatible output (like SolidWorks)
    QApplication::setOverrideCursor(Qt::WaitCursor);

    if (!m_tubeBuilder->buildSolidPipeFromSegments(segments)) {
        QApplication::restoreOverrideCursor();
        QMessageBox::critical(this, tr("Build Error"),
            tr("Failed to build solid pipe from segments:\n%1")
            .arg(QString::fromStdString(m_tubeBuilder->lastError())));
        return;
    }

    QApplication::restoreOverrideCursor();

    // Ask for save location
    QString defaultName = "tube_from_segments.step";
    if (!m_currentFilePath.isEmpty()) {
        QFileInfo fi(m_currentFilePath);
        defaultName = fi.baseName() + "_segments.step";
    }

    QString filePath = QFileDialog::getSaveFileName(this,
        tr("Export Tube to STEP"),
        defaultName,
        tr("STEP Files (*.step *.stp)"));

    if (filePath.isEmpty()) return;

    // Export
    QApplication::setOverrideCursor(Qt::WaitCursor);

    if (m_tubeBuilder->exportSTEP(filePath.toStdString())) {
        QApplication::restoreOverrideCursor();
        updateStatusBar(QString("Exported tube to: %1").arg(filePath));
        QMessageBox::information(this, tr("Export Complete"),
            tr("Tube exported successfully to:\n%1").arg(filePath));
    } else {
        QApplication::restoreOverrideCursor();
        QMessageBox::critical(this, tr("Export Error"),
            tr("Failed to export STEP file:\n%1")
            .arg(QString::fromStdString(m_tubeBuilder->lastError())));
    }
}

// === Undo/Redo Setup ===

void MainWindow::setupUndoRedo()
{
    // Create undo stack
    m_undoStack = new QUndoStack(this);
    m_undoStack->setUndoLimit(100);  // Keep last 100 commands

    // Create undo/redo actions from stack
    m_undoAction = m_undoStack->createUndoAction(this, tr("&Undo"));
    m_undoAction->setShortcuts(QKeySequence::Undo);
    m_undoAction->setIcon(QIcon::fromTheme("edit-undo"));

    m_redoAction = m_undoStack->createRedoAction(this, tr("&Redo"));
    m_redoAction->setShortcuts(QKeySequence::Redo);
    m_redoAction->setIcon(QIcon::fromTheme("edit-redo"));

    // Add Edit menu after File menu
    QMenu* editMenu = new QMenu(tr("&Edit"), this);
    editMenu->addAction(m_undoAction);
    editMenu->addAction(m_redoAction);

    // Insert Edit menu after File menu
    QList<QAction*> actions = menuBar()->actions();
    if (!actions.isEmpty()) {
        menuBar()->insertMenu(actions.at(1), editMenu);  // After File menu
    } else {
        menuBar()->addMenu(editMenu);
    }

    // Connect undo stack signals for status bar updates
    connect(m_undoStack, &QUndoStack::canUndoChanged, this, [this](bool canUndo) {
        if (canUndo) {
            updateStatusBar(QString("Can undo: %1").arg(m_undoStack->undoText()));
        }
    });

    connect(m_undoStack, &QUndoStack::canRedoChanged, this, [this](bool canRedo) {
        if (canRedo) {
            updateStatusBar(QString("Can redo: %1").arg(m_undoStack->redoText()));
        }
    });

    // Clean state tracking
    connect(m_undoStack, &QUndoStack::cleanChanged, this, [this](bool clean) {
        QString title = windowTitle();
        if (clean) {
            title.remove(" *");
        } else if (!title.endsWith(" *")) {
            title += " *";
        }
        setWindowTitle(title);
    });

    // Connect undo stack to VTK widget for interactive operations
    if (m_vtkWidget) {
        m_vtkWidget->setUndoStack(m_undoStack);
    }
}

// === View Toggle Setup ===

void MainWindow::setupViewToggle()
{
    // No longer create OriginVisualizer - removed per user request
    m_originVisualizer = nullptr;

    // Create View Toggle popup
    m_viewTogglePopup = new ViewTogglePopup(this);

    // Add toggle items
    m_viewTogglePopup->addItem("planes", tr("Planes"), tr("Show/Hide datum planes"), true);
    m_viewTogglePopup->addItem("axes", tr("Axes"), tr("Show/Hide datum axes"), true);
    m_viewTogglePopup->addItem("stl", tr("STL Model"), tr("Show/Hide STL mesh model"), true);
    m_viewTogglePopup->addItem("tubes", tr("Tubes"), tr("Show/Hide tube previews and points"), true);

    // Connect toggle signals
    connect(m_viewTogglePopup, &ViewTogglePopup::itemToggled, this, [this](const QString& id, bool visible) {
        if (id == "planes") {
            // Toggle all datum planes via RollCageDock's DatumVisualizer
            if (m_rollCageDock) {
                if (visible) {
                    m_rollCageDock->showAllDatumPlanes();
                } else {
                    m_rollCageDock->hideAllDatumPlanes();
                }
            }
            updateStatusBar(visible ? tr("Planes visible") : tr("Planes hidden"));
        }
        else if (id == "axes") {
            // Toggle all datum axes
            if (m_rollCageDock) {
                if (visible) {
                    m_rollCageDock->showAllDatumAxes();
                } else {
                    m_rollCageDock->hideAllDatumAxes();
                }
            }
            updateStatusBar(visible ? tr("Axes visible") : tr("Axes hidden"));
        }
        else if (id == "stl") {
            // Toggle STL mesh model visibility
            if (m_vtkWidget) {
                m_vtkWidget->setMeshVisible(visible);
            }
            updateStatusBar(visible ? tr("STL Model visible") : tr("STL Model hidden"));
        }
        else if (id == "tubes") {
            // Toggle tube previews and segment points
            TubePreviewManager* preview = m_vtkWidget->tubePreview();
            if (preview) {
                preview->setVisible(visible);
            }
            if (m_segmentManager) {
                m_segmentManager->setPointsVisible(visible);
                m_segmentManager->setSegmentsVisible(visible);
            }
            m_vtkWidget->renderWindow()->Render();
            updateStatusBar(visible ? tr("Tubes/Points visible") : tr("Tubes/Points hidden"));
        }
    });

    // Create View Toggle button for toolbar
    m_viewToggleBtn = new QToolButton(this);
    m_viewToggleBtn->setText(tr("View"));
    m_viewToggleBtn->setToolTip(tr("Toggle visibility of planes, axes, origin, tubes"));
    m_viewToggleBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_viewToggleBtn->setPopupMode(QToolButton::InstantPopup);

    // Style the button
    m_viewToggleBtn->setStyleSheet(
        "QToolButton {"
        "  padding: 4px 8px;"
        "  border: 1px solid #aaa;"
        "  border-radius: 4px;"
        "  background-color: #f0f0f0;"
        "}"
        "QToolButton:hover {"
        "  background-color: #e0e0e0;"
        "}"
        "QToolButton::menu-indicator {"
        "  image: none;"
        "}"
    );

    // Connect button click to show popup
    connect(m_viewToggleBtn, &QToolButton::clicked, this, [this]() {
        QPoint pos = m_viewToggleBtn->mapToGlobal(
            QPoint(0, m_viewToggleBtn->height())
        );
        m_viewTogglePopup->showAt(pos);
    });

    // Add to toolbar
    QList<QToolBar*> toolbars = findChildren<QToolBar*>();
    if (!toolbars.isEmpty()) {
        QToolBar* mainToolbar = toolbars.first();
        mainToolbar->addSeparator();
        mainToolbar->addWidget(m_viewToggleBtn);
    }
}

// ============================================================================
// App Mode Switching
// ============================================================================

void MainWindow::setAppMode(HybridAppMode mode)
{
    if (m_currentMode == mode) {
        return;
    }

    m_currentMode = mode;

    switch (mode) {
    case HybridAppMode::Normal:
        enterNormalMode();
        break;
    case HybridAppMode::Sketch:
        enterSketchMode();
        break;
    case HybridAppMode::Tube:
        enterTubeMode();
        break;
    }

    emit appModeChanged(mode);
}

void MainWindow::enterNormalMode()
{
    updateStatusBar(tr("Normal Mode - 3D navigation and selection"));

    // Hide sketch toolbar
    if (m_sketchToolbar) {
        m_sketchToolbar->hide();
    }

    // Show normal toolbars, hide sketch-specific UI
    if (m_rollCageDock) {
        m_rollCageDock->setEnabled(true);
    }
}

void MainWindow::enterSketchMode()
{
    updateStatusBar(tr("Sketch Mode - 2D drawing with constraints"));

    // Show sketch toolbar
    if (m_sketchToolbar) {
        m_sketchToolbar->show();
    }

    // Hide tube dock in sketch mode
    if (m_rollCageDock) {
        m_rollCageDock->setEnabled(false);
    }
}

void MainWindow::enterTubeMode()
{
    updateStatusBar(tr("Tube Mode - Click on STL mesh to draw tubes"));

    // Hide sketch toolbar
    if (m_sketchToolbar) {
        m_sketchToolbar->hide();
    }

    // Enable tube drawing
    if (m_rollCageDock) {
        m_rollCageDock->setEnabled(true);
    }
}

void MainWindow::onEscapePressed()
{
#ifdef TUBECAD_NEW_MODEL
    // In sketch mode: cancel current drawing operation, don't exit sketch
    if (m_currentMode == HybridAppMode::Sketch) {
        if (m_sketchInteractorStyle) {
            bool hadPendingOperation = m_sketchInteractorStyle->HasPendingOperation();
            m_sketchInteractorStyle->CancelOperation();

            if (hadPendingOperation) {
                updateStatusBar("Operation cancelled");
            } else {
                // No pending operation -> deselect tool
                m_sketchInteractorStyle->SetTool(SketchTool::None);
                updateStatusBar("Tool deselected. Click Close Sketch to exit.");
            }
        }
        return;
    }
#endif

    // Return to Normal mode from other modes
    setAppMode(HybridAppMode::Normal);
}

#ifdef TUBECAD_NEW_MODEL
void MainWindow::onNewSketch()
{
    // Create sketch on XY plane (default)
    TubeCAD::Geometry::Plane xyPlane = TubeCAD::Geometry::Plane::XY();

    TubeCAD::Model::Sketch* sketch = m_partDocument->addSketch(xyPlane);
    if (!sketch) {
        QMessageBox::warning(this, tr("Error"), tr("Failed to create sketch"));
        return;
    }

    // Set current sketch
    m_currentSketch = sketch;

    // Add to feature tree
    m_featureTreeWidget->addSketch(sketch);

    // Enter sketch mode
    enterSketchMode();

    // Show sketch toolbar
    if (m_sketchToolbar) {
        m_sketchToolbar->setVisible(true);
        m_sketchToolbar->updateDOF(sketch->degreesOfFreedom());
    }

    updateStatusBar(QString("Editing %1").arg(sketch->name()));

    // Setup sketch visualization
    m_sketchVisualizer->setSketch(m_currentSketch);
    m_sketchVisualizer->setVisible(true);

    // Switch to sketch interactor style
    m_sketchInteractorStyle->SetSketch(m_currentSketch);
    m_sketchInteractorStyle->SetTool(SketchTool::None);
    m_vtkWidget->setCustomInteractorStyle(m_sketchInteractorStyle);

    // Orient camera to sketch plane (XY for now)
    m_vtkWidget->orientCameraToPlane(0, 0, 1, 0, 0, 0);
}

void MainWindow::onExtrude()
{
    // Get first closed sketch
    TubeCAD::Model::Sketch* sketch = nullptr;
    for (auto* s : m_partDocument->sketches()) {
        if (s->isClosed()) {
            sketch = s;
            break;
        }
    }

    if (!sketch) {
        QMessageBox::warning(this, tr("Error"),
            tr("No closed sketch available for extrusion"));
        return;
    }

    // Ask for depth
    bool ok;
    double depth = QInputDialog::getDouble(this, tr("Extrude"),
        tr("Extrusion depth (mm):"), 50.0, 0.1, 10000.0, 2, &ok);

    if (!ok) return;

    // Create extrude feature
    auto extrude = std::make_unique<TubeCAD::Model::ExtrudeFeature>(
        m_partDocument->featureCount() + 1);
    extrude->setSketch(sketch);
    extrude->setDepth(depth);

    // Add to document (this triggers recompute)
    m_partDocument->addFeature(std::move(extrude));
    m_partDocument->recompute();

    // Update visualization
    updateFeatureVisualization();

    updateStatusBar(QString("Created Extrude with depth %1mm").arg(depth));
}

void MainWindow::onCutExtrude()
{
    updateStatusBar("Cut Extrude clicked");
}

void MainWindow::onRevolve()
{
    updateStatusBar("Revolve clicked");
}

void MainWindow::onFillet()
{
    updateStatusBar("Fillet clicked");
}

void MainWindow::onChamfer()
{
    updateStatusBar("Chamfer clicked");
}

void MainWindow::onCloseSketch()
{
    if (m_currentSketch) {
        m_currentSketch->solve();

        // Cancel any active drawing operation
        if (m_sketchInteractorStyle) {
            m_sketchInteractorStyle->CancelOperation();
            m_sketchInteractorStyle->SetSketch(nullptr);
        }

        // Hide sketch visualization
        if (m_sketchVisualizer) {
            m_sketchVisualizer->setVisible(false);
            m_sketchVisualizer->setSketch(nullptr);
        }

        // Restore default interactor style
        m_vtkWidget->restoreDefaultInteractorStyle();

        m_currentSketch = nullptr;
    }

    enterNormalMode();
    if (m_sketchToolbar) {
        m_sketchToolbar->setVisible(false);
    }

    // Enable feature actions if sketch is closed
    bool hasClosedSketch = false;
    for (auto* sketch : m_partDocument->sketches()) {
        if (sketch->isClosed()) {
            hasClosedSketch = true;
            break;
        }
    }
    m_extrudeAction->setEnabled(hasClosedSketch);
    m_revolveAction->setEnabled(hasClosedSketch);

    updateStatusBar("Sketch closed");
}

void MainWindow::onEditSketch(TubeCAD::Model::Sketch* sketch)
{
    if (!sketch) return;

    // If already editing this sketch, do nothing
    if (m_currentSketch == sketch) {
        return;
    }

    // If editing another sketch, close it first
    if (m_currentSketch) {
        onCloseSketch();
    }

    // Set current sketch
    m_currentSketch = sketch;

    // Enter sketch mode
    enterSketchMode();

    // Show sketch toolbar
    if (m_sketchToolbar) {
        m_sketchToolbar->setVisible(true);
        m_sketchToolbar->updateDOF(sketch->degreesOfFreedom());
    }

    updateStatusBar(QString("Editing %1").arg(sketch->name()));

    // Setup sketch visualization - setSketch() calls updateAll() internally
    m_sketchVisualizer->setSketch(m_currentSketch);
    m_sketchVisualizer->setVisible(true);

    // Switch to sketch interactor style
    m_sketchInteractorStyle->SetSketch(m_currentSketch);
    m_sketchInteractorStyle->SetTool(SketchTool::None);
    m_vtkWidget->setCustomInteractorStyle(m_sketchInteractorStyle);

    // Orient camera to sketch plane
    auto plane = sketch->plane();
    m_vtkWidget->orientCameraToPlane(
        plane.normal().x(), plane.normal().y(), plane.normal().z(),
        plane.origin().x(), plane.origin().y(), plane.origin().z());
}

void MainWindow::onDeleteSketchRequested(TubeCAD::Model::Sketch* sketch)
{
    if (!sketch || !m_partDocument) return;

    // Check if sketch is used by any feature
    if (m_partDocument->isSketchUsedByFeature(sketch)) {
        QMessageBox::warning(this, tr("Cannot Delete Sketch"),
            tr("Sketch '%1' is used by a feature.\n"
               "Delete the dependent feature first.")
            .arg(sketch->name()));
        return;
    }

    // Confirmation dialog
    QMessageBox::StandardButton reply = QMessageBox::question(this,
        tr("Delete Sketch"),
        tr("Are you sure you want to delete sketch '%1'?\n"
           "This action cannot be undone.")
        .arg(sketch->name()),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);

    if (reply != QMessageBox::Yes) {
        return;
    }

    // If sketch is currently being edited, exit sketch mode first
    if (m_currentSketch == sketch) {
        if (m_sketchInteractorStyle) {
            m_sketchInteractorStyle->CancelOperation();
            m_sketchInteractorStyle->SetSketch(nullptr);
        }
        if (m_sketchVisualizer) {
            m_sketchVisualizer->setVisible(false);
            m_sketchVisualizer->setSketch(nullptr);
        }
        m_vtkWidget->restoreDefaultInteractorStyle();
        m_currentSketch = nullptr;
        enterNormalMode();
        if (m_sketchToolbar) {
            m_sketchToolbar->setVisible(false);
        }
    }

    // Remove from UI tree
    m_featureTreeWidget->removeSketch(sketch);

    // Remove from document
    m_partDocument->removeSketch(sketch);

    updateStatusBar(tr("Sketch deleted"));
}

void MainWindow::onSketchLineTool()
{
    if (!m_sketchInteractorStyle || !m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    m_sketchInteractorStyle->SetTool(SketchTool::Line);
    updateStatusBar("Line tool: Click to start, click again to place endpoints. Right-click to finish.");
}

void MainWindow::onSketchCircleTool()
{
    if (!m_sketchInteractorStyle || !m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    m_sketchInteractorStyle->SetTool(SketchTool::Circle);
    updateStatusBar("Circle tool: Click center, then click to set radius.");
}

void MainWindow::onSketchRectangleTool()
{
    if (!m_sketchInteractorStyle || !m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    m_sketchInteractorStyle->SetTool(SketchTool::Rectangle);
    updateStatusBar("Rectangle tool: Click first corner, then opposite corner.");
}

void MainWindow::onSketchArcTool()
{
    if (!m_sketchInteractorStyle || !m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    m_sketchInteractorStyle->SetTool(SketchTool::Arc);
    updateStatusBar("Arc tool: Click center, then start point, then end point.");
}

void MainWindow::onSketchTrimTool()
{
    if (!m_sketchInteractorStyle || !m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    m_sketchInteractorStyle->SetTool(SketchTool::Trim);
    updateStatusBar("Trim tool: Click on a line segment to remove it.");
}

void MainWindow::onSketchOffsetTool()
{
    if (!m_sketchInteractorStyle || !m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    m_sketchInteractorStyle->SetTool(SketchTool::Offset);
    updateStatusBar("Offset tool: Select an entity and drag to create offset (not fully implemented).");
}

// === Constraint Slots ===

void MainWindow::onCoincidentConstraint()
{
    if (!m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    if (!m_sketchVisualizer) return;

    const auto& selected = m_sketchVisualizer->selectedEntityIds();
    if (selected.size() != 2) {
        updateStatusBar("Coincident: Select exactly 2 points (use Ctrl+Click).");
        return;
    }

    auto it = selected.begin();
    int id1 = *it++;
    int id2 = *it;

    auto* e1 = m_currentSketch->entity(id1);
    auto* e2 = m_currentSketch->entity(id2);
    if (!e1 || !e2 ||
        e1->type() != TubeCAD::Model::SketchEntityType::Point ||
        e2->type() != TubeCAD::Model::SketchEntityType::Point) {
        updateStatusBar("Coincident: Please select two points.");
        return;
    }

    int constraintId = m_currentSketch->addCoincidentConstraint(id1, id2);
    if (constraintId > 0) {
        m_currentSketch->solve();
        m_sketchVisualizer->updateAll();
        m_sketchVisualizer->clearHighlight();
        updateStatusBar("Added coincident constraint.");

        if (m_sketchToolbar) {
            m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
        }
    } else {
        updateStatusBar("Failed to add coincident constraint.");
    }
}

void MainWindow::onHorizontalConstraint()
{
    if (!m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    if (!m_sketchVisualizer) return;

    int selectedId = m_sketchVisualizer->selectedEntityId();
    if (selectedId < 0) {
        updateStatusBar("Horizontal: Select a line to make horizontal.");
        return;
    }

    auto* entity = m_currentSketch->entity(selectedId);
    if (!entity || entity->type() != TubeCAD::Model::SketchEntityType::Line) {
        updateStatusBar("Horizontal: Please select a line.");
        return;
    }

    int constraintId = m_currentSketch->addHorizontalConstraint(selectedId);
    if (constraintId > 0) {
        m_currentSketch->solve();
        m_sketchVisualizer->updateAll();
        updateStatusBar(QString("Added horizontal constraint to line %1").arg(selectedId));

        // Update DOF display
        if (m_sketchToolbar) {
            m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
        }
    } else {
        updateStatusBar("Failed to add horizontal constraint.");
    }
}

void MainWindow::onVerticalConstraint()
{
    if (!m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    if (!m_sketchVisualizer) return;

    int selectedId = m_sketchVisualizer->selectedEntityId();
    if (selectedId < 0) {
        updateStatusBar("Vertical: Select a line to make vertical.");
        return;
    }

    auto* entity = m_currentSketch->entity(selectedId);
    if (!entity || entity->type() != TubeCAD::Model::SketchEntityType::Line) {
        updateStatusBar("Vertical: Please select a line.");
        return;
    }

    int constraintId = m_currentSketch->addVerticalConstraint(selectedId);
    if (constraintId > 0) {
        m_currentSketch->solve();
        m_sketchVisualizer->updateAll();
        updateStatusBar(QString("Added vertical constraint to line %1").arg(selectedId));

        if (m_sketchToolbar) {
            m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
        }
    } else {
        updateStatusBar("Failed to add vertical constraint.");
    }
}

void MainWindow::onParallelConstraint()
{
    if (!m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    if (!m_sketchVisualizer) return;

    const auto& selected = m_sketchVisualizer->selectedEntityIds();
    if (selected.size() != 2) {
        updateStatusBar("Parallel: Select exactly 2 lines (use Ctrl+Click).");
        return;
    }

    auto it = selected.begin();
    int id1 = *it++;
    int id2 = *it;

    auto* e1 = m_currentSketch->entity(id1);
    auto* e2 = m_currentSketch->entity(id2);
    if (!e1 || !e2 ||
        e1->type() != TubeCAD::Model::SketchEntityType::Line ||
        e2->type() != TubeCAD::Model::SketchEntityType::Line) {
        updateStatusBar("Parallel: Please select two lines.");
        return;
    }

    int constraintId = m_currentSketch->addParallelConstraint(id1, id2);
    if (constraintId > 0) {
        m_currentSketch->solve();
        m_sketchVisualizer->updateAll();
        m_sketchVisualizer->clearHighlight();
        updateStatusBar("Added parallel constraint.");

        if (m_sketchToolbar) {
            m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
        }
    } else {
        updateStatusBar("Failed to add parallel constraint.");
    }
}

void MainWindow::onPerpendicularConstraint()
{
    if (!m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    if (!m_sketchVisualizer) return;

    const auto& selected = m_sketchVisualizer->selectedEntityIds();
    if (selected.size() != 2) {
        updateStatusBar("Perpendicular: Select exactly 2 lines (use Ctrl+Click).");
        return;
    }

    auto it = selected.begin();
    int id1 = *it++;
    int id2 = *it;

    auto* e1 = m_currentSketch->entity(id1);
    auto* e2 = m_currentSketch->entity(id2);
    if (!e1 || !e2 ||
        e1->type() != TubeCAD::Model::SketchEntityType::Line ||
        e2->type() != TubeCAD::Model::SketchEntityType::Line) {
        updateStatusBar("Perpendicular: Please select two lines.");
        return;
    }

    int constraintId = m_currentSketch->addPerpendicularConstraint(id1, id2);
    if (constraintId > 0) {
        m_currentSketch->solve();
        m_sketchVisualizer->updateAll();
        m_sketchVisualizer->clearHighlight();
        updateStatusBar("Added perpendicular constraint.");

        if (m_sketchToolbar) {
            m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
        }
    } else {
        updateStatusBar("Failed to add perpendicular constraint.");
    }
}

void MainWindow::onEqualConstraint()
{
    if (!m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    if (!m_sketchVisualizer) return;

    const auto& selected = m_sketchVisualizer->selectedEntityIds();
    if (selected.size() != 2) {
        updateStatusBar("Equal: Select exactly 2 entities of same type (use Ctrl+Click).");
        return;
    }

    auto it = selected.begin();
    int id1 = *it++;
    int id2 = *it;

    auto* e1 = m_currentSketch->entity(id1);
    auto* e2 = m_currentSketch->entity(id2);
    if (!e1 || !e2) {
        updateStatusBar("Equal: Invalid selection.");
        return;
    }

    // Check that both entities are the same type (Line or Circle)
    if (e1->type() != e2->type()) {
        updateStatusBar("Equal: Please select two entities of the same type.");
        return;
    }

    if (e1->type() != TubeCAD::Model::SketchEntityType::Line &&
        e1->type() != TubeCAD::Model::SketchEntityType::Circle) {
        updateStatusBar("Equal: Please select two lines or two circles.");
        return;
    }

    int constraintId = m_currentSketch->addEqualConstraint(id1, id2);
    if (constraintId > 0) {
        m_currentSketch->solve();
        m_sketchVisualizer->updateAll();
        m_sketchVisualizer->clearHighlight();
        updateStatusBar("Added equal constraint.");

        if (m_sketchToolbar) {
            m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
        }
    } else {
        updateStatusBar("Failed to add equal constraint.");
    }
}

void MainWindow::onDistanceConstraint()
{
    if (!m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    if (!m_sketchVisualizer) return;

    int selectedId = m_sketchVisualizer->selectedEntityId();
    if (selectedId < 0) {
        updateStatusBar("Distance: Select a line to set its length, or two points for distance.");
        return;
    }

    auto* entity = m_currentSketch->entity(selectedId);
    if (!entity) {
        updateStatusBar("Distance: Invalid selection.");
        return;
    }

    if (entity->type() == TubeCAD::Model::SketchEntityType::Line) {
        // Ask for distance value
        bool ok;
        double distance = QInputDialog::getDouble(this, tr("Distance Constraint"),
            tr("Enter line length (mm):"), 100.0, 0.1, 10000.0, 2, &ok);

        if (ok) {
            // Get line endpoints
            auto* line = static_cast<TubeCAD::Model::SketchLine*>(entity);
            int startId = line->startPoint()->id();
            int endId = line->endPoint()->id();

            int constraintId = m_currentSketch->addDistanceConstraint(startId, endId, distance);
            if (constraintId > 0) {
                m_currentSketch->solve();
                m_sketchVisualizer->updateAll();
                updateStatusBar(QString("Set line length to %1mm").arg(distance));

                if (m_sketchToolbar) {
                    m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
                }
            }
        }
    } else {
        updateStatusBar("Distance: Please select a line or two points.");
    }
}

void MainWindow::onAngleConstraint()
{
    if (!m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    if (!m_sketchVisualizer) return;

    const auto& selected = m_sketchVisualizer->selectedEntityIds();
    if (selected.size() != 2) {
        updateStatusBar("Angle: Select exactly 2 lines (use Ctrl+Click).");
        return;
    }

    auto it = selected.begin();
    int id1 = *it++;
    int id2 = *it;

    auto* e1 = m_currentSketch->entity(id1);
    auto* e2 = m_currentSketch->entity(id2);
    if (!e1 || !e2 ||
        e1->type() != TubeCAD::Model::SketchEntityType::Line ||
        e2->type() != TubeCAD::Model::SketchEntityType::Line) {
        updateStatusBar("Angle: Please select two lines.");
        return;
    }

    // Prompt for angle value
    bool ok;
    double angle = QInputDialog::getDouble(this, tr("Angle Constraint"),
        tr("Enter angle (degrees):"), 90.0, 0.0, 360.0, 2, &ok);

    if (!ok) return;

    int constraintId = m_currentSketch->addAngleConstraint(id1, id2, angle);
    if (constraintId > 0) {
        m_currentSketch->solve();
        m_sketchVisualizer->updateAll();
        m_sketchVisualizer->clearHighlight();
        updateStatusBar(QString("Added angle constraint: %1 degrees.").arg(angle));

        if (m_sketchToolbar) {
            m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
        }
    } else {
        updateStatusBar("Failed to add angle constraint.");
    }
}

void MainWindow::onRadiusConstraint()
{
    if (!m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    if (!m_sketchVisualizer) return;

    int selectedId = m_sketchVisualizer->selectedEntityId();
    if (selectedId < 0) {
        updateStatusBar("Radius: Select a circle or arc to set its radius.");
        return;
    }

    auto* entity = m_currentSketch->entity(selectedId);
    if (!entity) {
        updateStatusBar("Radius: Invalid selection.");
        return;
    }

    if (entity->type() == TubeCAD::Model::SketchEntityType::Circle) {
        auto* circle = static_cast<TubeCAD::Model::SketchCircle*>(entity);
        bool ok;
        double radius = QInputDialog::getDouble(this, tr("Radius Constraint"),
            tr("Enter radius (mm):"), circle->radius(), 0.1, 10000.0, 2, &ok);

        if (ok) {
            int constraintId = m_currentSketch->addRadiusConstraint(selectedId, radius);
            if (constraintId > 0) {
                m_currentSketch->solve();
                m_sketchVisualizer->updateAll();
                updateStatusBar(QString("Set circle radius to %1mm").arg(radius));

                if (m_sketchToolbar) {
                    m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
                }
            } else {
                updateStatusBar("Failed to add radius constraint.");
            }
        }
    } else if (entity->type() == TubeCAD::Model::SketchEntityType::Arc) {
        auto* arc = static_cast<TubeCAD::Model::SketchArc*>(entity);
        bool ok;
        double radius = QInputDialog::getDouble(this, tr("Radius Constraint"),
            tr("Enter arc radius (mm):"), arc->radius(), 0.1, 10000.0, 2, &ok);

        if (ok) {
            int constraintId = m_currentSketch->addRadiusConstraint(selectedId, radius);
            if (constraintId > 0) {
                m_currentSketch->solve();
                m_sketchVisualizer->updateAll();
                updateStatusBar(QString("Set arc radius to %1mm").arg(radius));

                if (m_sketchToolbar) {
                    m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
                }
            } else {
                updateStatusBar("Failed to add radius constraint to arc.");
            }
        }
    } else {
        updateStatusBar("Radius: Please select a circle or arc.");
    }
}

void MainWindow::onFixConstraint()
{
    if (!m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    if (!m_sketchVisualizer) return;

    int selectedId = m_sketchVisualizer->selectedEntityId();
    if (selectedId < 0) {
        updateStatusBar("Fix: Select a point to fix its position.");
        return;
    }

    auto* entity = m_currentSketch->entity(selectedId);
    if (!entity || entity->type() != TubeCAD::Model::SketchEntityType::Point) {
        updateStatusBar("Fix: Please select a point.");
        return;
    }

    int constraintId = m_currentSketch->addFixedConstraint(selectedId);
    if (constraintId > 0) {
        m_currentSketch->solve();
        m_sketchVisualizer->updateAll();
        updateStatusBar(QString("Fixed point %1").arg(selectedId));

        if (m_sketchToolbar) {
            m_sketchToolbar->updateDOF(m_currentSketch->degreesOfFreedom());
        }
    } else {
        updateStatusBar("Failed to fix point.");
    }
}

void MainWindow::updateFeatureVisualization()
{
    // Get combined shape from document
    const TopoDS_Shape& shape = m_partDocument->shape();

    if (shape.IsNull()) {
        return;
    }

    // Convert OCCT shape to VTK and display
    m_vtkWidget->setPartDocumentShape(shape);
    updateStatusBar("Feature shape updated");
}
#endif
