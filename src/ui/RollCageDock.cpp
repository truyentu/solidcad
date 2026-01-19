/**
 * @file RollCageDock.cpp
 * @brief Implementation of Roll Cage dock widget
 */

#include "RollCageDock.h"
#include "TubeListPanel.h"
#include "TubePropertiesPanel.h"
#include "../core/occt/RollCageProject.h"
#include "../core/tube/TubeCenterline.h"
#include "../viewer/MultiTubeManager.h"
#include "../viewer/IntersectionVisualizer.h"
#include "../viewer/CenterlineVisualizer.h"
#include "../viewer/PointDragInteractorStyle.h"
#include "../viewer/VTKViewerWidget.h"
#include "../viewer/TubePreviewManager.h"
#include "../commands/TubeCommands.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTabWidget>
#include <QToolBar>
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QProgressBar>
#include <QGroupBox>
#include <QInputDialog>
#include <QMessageBox>
#include <QFileDialog>
#include <QApplication>
#include <QDoubleSpinBox>
#include <QDialog>
#include <QDebug>
#include <QUndoStack>

#include <vtkRenderer.h>

RollCageDock::RollCageDock(QWidget* parent)
    : QDockWidget(tr("Roll Cage Designer"), parent)
{
    m_undoStack = new QUndoStack(this);
    setupUI();
    setupConnections();
}

RollCageDock::~RollCageDock()
{
    delete m_tubeManager;
    delete m_intersectionVis;
    delete m_centerlineVis;
    delete m_activeCenterline;
}

void RollCageDock::setupUI()
{
    QWidget* mainWidget = new QWidget(this);
    QVBoxLayout* mainLayout = new QVBoxLayout(mainWidget);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(4);

    // === Toolbar ===
    m_toolbar = new QToolBar(this);
    m_toolbar->setIconSize(QSize(20, 20));

    m_newProjectBtn = new QPushButton(tr("New"));
    m_newProjectBtn->setToolTip(tr("New Roll Cage Project"));
    m_toolbar->addWidget(m_newProjectBtn);

    m_toolbar->addSeparator();

    m_buildAllBtn = new QPushButton(tr("Build"));
    m_buildAllBtn->setToolTip(tr("Build All Tubes"));
    m_toolbar->addWidget(m_buildAllBtn);

    m_detectNodesBtn = new QPushButton(tr("Nodes"));
    m_detectNodesBtn->setToolTip(tr("Detect Intersection Nodes"));
    m_toolbar->addWidget(m_detectNodesBtn);

    m_trimBtn = new QPushButton(tr("Trim"));
    m_trimBtn->setToolTip(tr("Trim All Intersections"));
    m_toolbar->addWidget(m_trimBtn);

    m_toolbar->addSeparator();

    m_rebuildBtn = new QPushButton(tr("Rebuild All"));
    m_rebuildBtn->setToolTip(tr("Rebuild All (Build + Nodes + Trim)"));
    m_toolbar->addWidget(m_rebuildBtn);

    m_toolbar->addSeparator();

    m_exportStepBtn = new QPushButton(tr("Export STEP"));
    m_exportStepBtn->setToolTip(tr("Export all tubes to STEP file"));
    m_toolbar->addWidget(m_exportStepBtn);

    mainLayout->addWidget(m_toolbar);

    // === Tab Widget ===
    m_tabWidget = new QTabWidget(this);

    // Tube List Tab
    m_tubeListPanel = new TubeListPanel(this);
    m_tabWidget->addTab(m_tubeListPanel, tr("Tubes"));

    // Properties Tab
    m_tubePropertiesPanel = new TubePropertiesPanel(this);
    m_tabWidget->addTab(m_tubePropertiesPanel, tr("Properties"));

    mainLayout->addWidget(m_tabWidget, 1);  // Stretch

    // === View Options ===
    QGroupBox* viewGroup = new QGroupBox(tr("View Options"), this);
    QHBoxLayout* viewLayout = new QHBoxLayout(viewGroup);

    m_showNodesCheck = new QCheckBox(tr("Show Nodes"), this);
    m_showNodesCheck->setChecked(true);
    viewLayout->addWidget(m_showNodesCheck);

    m_showCurvesCheck = new QCheckBox(tr("Show Curves"), this);
    m_showCurvesCheck->setChecked(true);
    viewLayout->addWidget(m_showCurvesCheck);

    viewLayout->addStretch();

    mainLayout->addWidget(viewGroup);

    // === Bend Settings ===
    QGroupBox* bendGroup = new QGroupBox(tr("Bend Settings"), this);
    QVBoxLayout* bendLayout = new QVBoxLayout(bendGroup);

    // Default Bend Radius
    QHBoxLayout* radiusLayout = new QHBoxLayout();
    radiusLayout->addWidget(new QLabel(tr("Bend Radius (mm):"), this));
    m_bendRadiusSpin = new QDoubleSpinBox(this);
    m_bendRadiusSpin->setRange(10.0, 500.0);
    m_bendRadiusSpin->setValue(75.0);  // Default CLR
    m_bendRadiusSpin->setSingleStep(5.0);
    m_bendRadiusSpin->setToolTip(tr("Default centerline radius (CLR) for bends"));
    radiusLayout->addWidget(m_bendRadiusSpin);
    bendLayout->addLayout(radiusLayout);

    // Tube Diameter
    QHBoxLayout* diameterLayout = new QHBoxLayout();
    diameterLayout->addWidget(new QLabel(tr("Tube Diameter (mm):"), this));
    m_tubeDiameterSpin = new QDoubleSpinBox(this);
    m_tubeDiameterSpin->setRange(10.0, 200.0);
    m_tubeDiameterSpin->setValue(50.8);  // Default 2" OD
    m_tubeDiameterSpin->setSingleStep(1.0);
    m_tubeDiameterSpin->setToolTip(tr("Outer diameter of tube (applies to entire centerline)"));
    diameterLayout->addWidget(m_tubeDiameterSpin);
    bendLayout->addLayout(diameterLayout);

    // Weld Gap
    QHBoxLayout* weldGapLayout = new QHBoxLayout();
    weldGapLayout->addWidget(new QLabel(tr("Weld Gap (mm):"), this));
    m_weldGapSpin = new QDoubleSpinBox(this);
    m_weldGapSpin->setRange(0.0, 10.0);
    m_weldGapSpin->setValue(1.5);  // Default weld gap
    m_weldGapSpin->setSingleStep(0.5);
    m_weldGapSpin->setToolTip(tr("Gap between branch and header tubes after coping (for welding)"));
    weldGapLayout->addWidget(m_weldGapSpin);
    bendLayout->addLayout(weldGapLayout);

    // Auto-Arc Checkbox
    m_autoArcCheck = new QCheckBox(tr("Auto-Insert Arcs"), this);
    m_autoArcCheck->setChecked(true);
    m_autoArcCheck->setToolTip(tr("Automatically insert fillet arcs at junction points"));
    bendLayout->addWidget(m_autoArcCheck);

    // Angle Threshold
    QHBoxLayout* thresholdLayout = new QHBoxLayout();
    thresholdLayout->addWidget(new QLabel(tr("Angle Threshold:"), this));
    m_angleThresholdSpin = new QDoubleSpinBox(this);
    m_angleThresholdSpin->setRange(1.0, 45.0);
    m_angleThresholdSpin->setValue(10.0);  // Default threshold
    m_angleThresholdSpin->setSingleStep(1.0);
    m_angleThresholdSpin->setSuffix(tr(" deg"));
    m_angleThresholdSpin->setToolTip(tr("Minimum bend angle (degrees) to trigger auto-arc"));
    thresholdLayout->addWidget(m_angleThresholdSpin);
    bendLayout->addLayout(thresholdLayout);

    // Apply Radius To All Checkbox
    m_applyRadiusToAllCheck = new QCheckBox(tr("Apply Radius to All"), this);
    m_applyRadiusToAllCheck->setChecked(false);
    m_applyRadiusToAllCheck->setToolTip(tr("Use default bend radius for all bends without prompting"));
    bendLayout->addWidget(m_applyRadiusToAllCheck);

    mainLayout->addWidget(bendGroup);

    // === Status Panel ===
    m_statusPanel = new QWidget(this);
    QHBoxLayout* statusLayout = new QHBoxLayout(m_statusPanel);
    statusLayout->setContentsMargins(0, 0, 0, 0);

    m_tubeCountLabel = new QLabel(tr("Tubes: 0"), this);
    statusLayout->addWidget(m_tubeCountLabel);

    m_nodeCountLabel = new QLabel(tr("Nodes: 0"), this);
    statusLayout->addWidget(m_nodeCountLabel);

    statusLayout->addStretch();

    m_statusLabel = new QLabel(tr("Ready"), this);
    statusLayout->addWidget(m_statusLabel);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setFixedWidth(80);
    m_progressBar->setVisible(false);
    statusLayout->addWidget(m_progressBar);

    mainLayout->addWidget(m_statusPanel);

    setWidget(mainWidget);
    setMinimumWidth(280);
}

void RollCageDock::setupConnections()
{
    // Toolbar buttons
    connect(m_newProjectBtn, &QPushButton::clicked,
            this, &RollCageDock::onNewProject);
    connect(m_buildAllBtn, &QPushButton::clicked,
            this, &RollCageDock::onBuildAllTubes);
    connect(m_detectNodesBtn, &QPushButton::clicked,
            this, &RollCageDock::onDetectNodes);
    connect(m_trimBtn, &QPushButton::clicked,
            this, &RollCageDock::onTrimIntersections);
    connect(m_rebuildBtn, &QPushButton::clicked,
            this, &RollCageDock::onRebuildAll);
    connect(m_exportStepBtn, &QPushButton::clicked,
            this, &RollCageDock::onExportSTEP);

    // Tube list signals
    connect(m_tubeListPanel, &TubeListPanel::tubeSelected,
            this, &RollCageDock::onTubeSelected);
    connect(m_tubeListPanel, &TubeListPanel::addTubeRequested,
            this, &RollCageDock::onAddTube);
    connect(m_tubeListPanel, &TubeListPanel::removeTubeRequested,
            this, &RollCageDock::onRemoveTube);
    connect(m_tubeListPanel, &TubeListPanel::duplicateTubeRequested,
            this, &RollCageDock::onDuplicateTube);
    connect(m_tubeListPanel, &TubeListPanel::rebuildTubeRequested,
            this, &RollCageDock::onBuildTube);
    connect(m_tubeListPanel, &TubeListPanel::drawTubeRequested,
            this, &RollCageDock::onStartDrawingTube);
    connect(m_tubeListPanel, &TubeListPanel::finishTubeRequested,
            this, &RollCageDock::onFinishDrawingTube);

    // Phase 2: Tube section signals
    connect(m_tubeListPanel, &TubeListPanel::addStraightSectionRequested,
            this, &RollCageDock::onAddStraightSection);
    connect(m_tubeListPanel, &TubeListPanel::addArcSectionRequested,
            this, &RollCageDock::onAddArcSection);

    // Properties signals
    connect(m_tubePropertiesPanel, &TubePropertiesPanel::rebuildRequested,
            this, &RollCageDock::onBuildTube);
    connect(m_tubePropertiesPanel, &TubePropertiesPanel::addPointRequested,
            this, &RollCageDock::onAddPointToTube);
    connect(m_tubePropertiesPanel, &TubePropertiesPanel::removePointRequested,
            this, &RollCageDock::onRemovePointFromTube);

    // View options
    connect(m_showNodesCheck, &QCheckBox::toggled,
            this, &RollCageDock::onToggleNodeVisibility);
    connect(m_showCurvesCheck, &QCheckBox::toggled,
            this, &RollCageDock::onToggleCurveVisibility);

    // Bend Settings - connect to active centerline when drawing
    connect(m_bendRadiusSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double value) {
        if (m_activeCenterline) {
            m_activeCenterline->setDefaultBendRadius(value);
        }
    });
    connect(m_autoArcCheck, &QCheckBox::toggled,
            this, [this](bool checked) {
        if (m_activeCenterline) {
            m_activeCenterline->setAutoArcEnabled(checked);
        }
    });
    connect(m_angleThresholdSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double value) {
        if (m_activeCenterline) {
            m_activeCenterline->setAngleThreshold(value);
        }
    });
    connect(m_applyRadiusToAllCheck, &QCheckBox::toggled,
            this, [this](bool checked) {
        if (m_activeCenterline) {
            m_activeCenterline->setApplyRadiusToAll(checked);
        }
    });

    // Tube Diameter - update centerline and preview
    connect(m_tubeDiameterSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double value) {
        if (m_activeCenterline) {
            m_activeCenterline->setOuterDiameter(value);
        }
        // Update tube preview
        if (m_viewerWidget && m_viewerWidget->tubePreview()) {
            m_viewerWidget->tubePreview()->setTubeRadius(value / 2.0);
            m_viewerWidget->tubePreview()->updateVisualization();
            if (m_viewerWidget->renderWindow()) {
                m_viewerWidget->renderWindow()->Render();
            }
        }
    });

    // Weld Gap - update project setting
    connect(m_weldGapSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double value) {
        if (m_project) {
            m_project->setWeldGap(value);
        }
    });
}

void RollCageDock::setRenderer(vtkRenderer* renderer)
{
    m_renderer = renderer;

    // Create managers if renderer is valid
    if (m_renderer) {
        if (!m_tubeManager) {
            m_tubeManager = new MultiTubeManager(renderer, this);
        }
        if (!m_intersectionVis) {
            m_intersectionVis = new IntersectionVisualizer(renderer, this);
        }

        // Setup centerline visualization system
        setupCenterlineSystem();
    }

    // Connect to project if already set
    if (m_project) {
        if (m_tubeManager) {
            m_tubeManager->setProject(m_project);
        }
        if (m_intersectionVis) {
            m_intersectionVis->setProject(m_project);
        }
    }
}

void RollCageDock::setViewerWidget(VTKViewerWidget* viewer)
{
    m_viewerWidget = viewer;
}

void RollCageDock::setProject(RollCageProject* project)
{
    // Disconnect from old project
    if (m_project) {
        disconnect(m_project, nullptr, this, nullptr);
    }

    m_project = project;

    // Connect to new project
    if (m_project) {
        connect(m_project, &RollCageProject::projectModified,
                this, &RollCageDock::onProjectModified);
        connect(m_project, &RollCageProject::tubeBuilt,
                this, &RollCageDock::onTubeBuilt);
        connect(m_project, &RollCageProject::nodesDetected,
                this, &RollCageDock::onNodesDetected);
        connect(m_project, &RollCageProject::intersectionsTrimmed,
                this, &RollCageDock::onIntersectionsTrimmed);
        connect(m_project, &RollCageProject::errorOccurred,
                this, &RollCageDock::onProjectError);
    }

    // Update panels
    m_tubeListPanel->setProject(project);
    m_tubePropertiesPanel->setProject(project);

    // Update managers
    if (m_tubeManager) {
        m_tubeManager->setProject(project);
        m_tubeListPanel->setMultiTubeManager(m_tubeManager);
    }

    if (m_intersectionVis) {
        m_intersectionVis->setProject(project);
    }

    updateStatusDisplay();
}

// === Slots ===

void RollCageDock::onNewProject()
{
    QString name = QInputDialog::getText(this,
        tr("New Roll Cage Project"),
        tr("Project Name:"),
        QLineEdit::Normal,
        tr("New Roll Cage"));

    if (name.isEmpty()) {
        return;
    }

    // Create new project
    if (m_project) {
        m_project->clearAllTubes();
        m_project->setProjectName(name);
    }

    emit newProjectRequested();
    updateStatusDisplay();
}

void RollCageDock::onBuildAllTubes()
{
    if (!m_project) return;

    // Auto-finish drawing if still in centerline drawing mode
    if (m_centerlineDrawing && m_activeCenterline && m_activeCenterline->pointCount() >= 2) {
        qDebug() << "onBuildAllTubes: Auto-finishing centerline drawing before build";
        onFinishDrawingTube();
    }

    m_statusLabel->setText(tr("Building tubes..."));
    m_progressBar->setVisible(true);
    m_progressBar->setRange(0, 0);  // Indeterminate

    bool success = m_project->buildAllTubes();

    m_progressBar->setVisible(false);

    if (success) {
        m_statusLabel->setText(tr("Build complete"));
    } else {
        m_statusLabel->setText(tr("Build failed"));
    }

    if (m_tubeManager) {
        m_tubeManager->updateAllActors();
    }

    updateStatusDisplay();
}

void RollCageDock::onDetectNodes()
{
    if (!m_project) return;

    m_statusLabel->setText(tr("Detecting nodes..."));

    m_project->detectNodes();

    updateStatusDisplay();
}

void RollCageDock::onTrimIntersections()
{
    if (!m_project) return;

    m_statusLabel->setText(tr("Trimming intersections..."));
    m_progressBar->setVisible(true);
    m_progressBar->setRange(0, 0);

    bool success = m_project->trimAllIntersections();

    m_progressBar->setVisible(false);

    if (success) {
        m_statusLabel->setText(tr("Trim complete"));
    } else {
        m_statusLabel->setText(tr("Trim failed"));
    }

    if (m_tubeManager) {
        m_tubeManager->updateAllActors();
    }

    updateStatusDisplay();
}

void RollCageDock::onRebuildAll()
{
    if (!m_project) return;

    m_statusLabel->setText(tr("Rebuilding..."));
    m_progressBar->setVisible(true);
    m_progressBar->setRange(0, 0);

    bool success = m_project->rebuild();

    m_progressBar->setVisible(false);

    if (success) {
        m_statusLabel->setText(tr("Rebuild complete"));
    } else {
        m_statusLabel->setText(tr("Rebuild failed"));
    }

    if (m_tubeManager) {
        m_tubeManager->updateAllActors();
    }

    if (m_intersectionVis) {
        m_intersectionVis->updateAll();
    }

    updateStatusDisplay();
}

void RollCageDock::onExportSTEP()
{
    if (!m_project) return;

    // Check if any tubes are built
    bool hasBuiltTubes = false;
    for (int i = 0; i < m_project->tubeCount(); ++i) {
        const TubeMember* tube = m_project->getTubeAt(i);
        if (tube && tube->isBuilt) {
            hasBuiltTubes = true;
            break;
        }
    }

    if (!hasBuiltTubes) {
        QMessageBox::warning(this, tr("Export STEP"),
            tr("No tubes have been built yet.\nPlease build tubes first using the Build button."));
        return;
    }

    // Get save file path
    QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("Export STEP File"),
        QString(),
        tr("STEP Files (*.step *.stp);;All Files (*.*)")
    );

    if (filePath.isEmpty()) return;

    // Ensure extension
    if (!filePath.endsWith(".step", Qt::CaseInsensitive) &&
        !filePath.endsWith(".stp", Qt::CaseInsensitive)) {
        filePath += ".step";
    }

    m_statusLabel->setText(tr("Exporting STEP..."));
    QApplication::setOverrideCursor(Qt::WaitCursor);

    bool success = m_project->exportSTEP(filePath);

    QApplication::restoreOverrideCursor();

    if (success) {
        m_statusLabel->setText(tr("Export complete"));
        QMessageBox::information(this, tr("Export STEP"),
            tr("STEP file exported successfully:\n%1").arg(filePath));
        emit exportSTEPRequested();  // Notify MainWindow if needed
    } else {
        m_statusLabel->setText(tr("Export failed"));
        QMessageBox::critical(this, tr("Export STEP"),
            tr("Failed to export STEP file:\n%1").arg(m_project->lastError()));
    }
}

void RollCageDock::onAddTube()
{
    if (!m_project) return;

    QString name = generateNewTubeName();

    // Use undo command
    AddTubeMemberCommand* cmd = new AddTubeMemberCommand(m_project, name);
    m_undoStack->push(cmd);
    int tubeId = cmd->addedTubeId();

    // Select the new tube in list
    m_tubeListPanel->selectTube(tubeId);

    // Manually trigger selection update (since selectTube blocks signals)
    onTubeSelected(tubeId);

    m_tabWidget->setCurrentWidget(m_tubePropertiesPanel);

    updateStatusDisplay();
}

void RollCageDock::onRemoveTube(int tubeId)
{
    if (!m_project) return;

    const TubeMember* tube = m_project->getTube(tubeId);
    if (!tube) return;

    int result = QMessageBox::question(this,
        tr("Remove Tube"),
        tr("Remove tube '%1'?").arg(tube->name),
        QMessageBox::Yes | QMessageBox::No);

    if (result == QMessageBox::Yes) {
        // Use undo command
        m_undoStack->push(new RemoveTubeMemberCommand(m_project, tubeId));
        updateStatusDisplay();
    }
}

void RollCageDock::onDuplicateTube(int tubeId)
{
    if (!m_project) return;

    const TubeMember* source = m_project->getTube(tubeId);
    if (!source) return;

    TubeMember copy = *source;
    copy.id = 0;  // Will be auto-assigned
    copy.name = source->name + " (Copy)";
    copy.partNumber.clear();  // Will be auto-generated
    copy.solidShape = TopoDS_Shape();  // Clear built geometry
    copy.trimmedShape = TopoDS_Shape();
    copy.isBuilt = false;
    copy.isTrimmed = false;

    int newId = m_project->addTube(copy);
    m_tubeListPanel->selectTube(newId);

    updateStatusDisplay();
}

void RollCageDock::onBuildTube(int tubeId)
{
    if (!m_project) return;

    m_statusLabel->setText(tr("Building tube..."));

    bool success = m_project->buildTube(tubeId);

    if (success) {
        m_statusLabel->setText(tr("Tube built"));
        if (m_tubeManager) {
            m_tubeManager->updateTubeActor(tubeId);
        }
    } else {
        m_statusLabel->setText(tr("Build failed"));
    }
}

void RollCageDock::onAddPointToTube(int tubeId)
{
    if (!m_project) return;

    TubeMember* tube = m_project->getTube(tubeId);
    if (!tube) return;

    // Add point at origin or offset from last point
    gp_Pnt newPoint(0, 0, 0);
    if (!tube->centerlinePoints.empty()) {
        const gp_Pnt& last = tube->centerlinePoints.back();
        newPoint = gp_Pnt(last.X() + 100, last.Y(), last.Z());
    }

    tube->centerlinePoints.push_back(newPoint);
    tube->isBuilt = false;
    tube->isTrimmed = false;

    emit m_project->tubeModified(tubeId);
    m_tubePropertiesPanel->refresh();
}

void RollCageDock::onRemovePointFromTube(int tubeId, int pointIndex)
{
    if (!m_project) return;

    TubeMember* tube = m_project->getTube(tubeId);
    if (!tube) return;

    if (pointIndex >= 0 && pointIndex < static_cast<int>(tube->centerlinePoints.size())) {
        tube->centerlinePoints.erase(tube->centerlinePoints.begin() + pointIndex);
        tube->isBuilt = false;
        tube->isTrimmed = false;

        emit m_project->tubeModified(tubeId);
        m_tubePropertiesPanel->refresh();
    }
}

void RollCageDock::onToggleNodeVisibility(bool visible)
{
    if (m_intersectionVis) {
        m_intersectionVis->setNodesVisible(visible);
    }
}

void RollCageDock::onToggleCurveVisibility(bool visible)
{
    if (m_intersectionVis) {
        m_intersectionVis->setCurvesVisible(visible);
    }
}

void RollCageDock::onTubeSelected(int tubeId)
{
    m_selectedTubeId = tubeId;  // Track selected tube for point picking
    m_tubePropertiesPanel->setTube(tubeId);

    if (m_tubeManager) {
        m_tubeManager->selectTube(tubeId);
    }
}

void RollCageDock::onPointPickedFromMesh(double x, double y, double z)
{
    // Only add point if a tube is selected
    if (!m_project || m_selectedTubeId < 0) {
        m_statusLabel->setText(tr("Select a tube first"));
        return;
    }

    TubeMember* tube = m_project->getTube(m_selectedTubeId);
    if (!tube) {
        m_statusLabel->setText(tr("Invalid tube"));
        return;
    }

    // Add the picked point to tube's centerline
    gp_Pnt newPoint(x, y, z);
    tube->centerlinePoints.push_back(newPoint);
    tube->isBuilt = false;
    tube->isTrimmed = false;

    // Update UI
    emit m_project->tubeModified(m_selectedTubeId);
    m_tubePropertiesPanel->refresh();

    // Switch to Properties tab to show the new point
    m_tabWidget->setCurrentWidget(m_tubePropertiesPanel);

    m_statusLabel->setText(tr("Added point (%1, %2, %3)")
        .arg(x, 0, 'f', 1)
        .arg(y, 0, 'f', 1)
        .arg(z, 0, 'f', 1));
}

void RollCageDock::onProjectModified()
{
    updateStatusDisplay();
}

void RollCageDock::onTubeBuilt(int tubeId, bool success)
{
    Q_UNUSED(tubeId);
    Q_UNUSED(success);
    updateStatusDisplay();
}

void RollCageDock::onNodesDetected(int count)
{
    m_statusLabel->setText(tr("Detected %1 nodes").arg(count));
    updateStatusDisplay();
}

void RollCageDock::onIntersectionsTrimmed(int count)
{
    m_statusLabel->setText(tr("Trimmed %1 intersections").arg(count));
    updateStatusDisplay();
}

void RollCageDock::onProjectError(const QString& error)
{
    m_statusLabel->setText(tr("Error"));
    emit errorMessage(error);
}

void RollCageDock::updateStatusDisplay()
{
    if (!m_project) {
        m_tubeCountLabel->setText(tr("Tubes: 0"));
        m_nodeCountLabel->setText(tr("Nodes: 0"));
        return;
    }

    m_tubeCountLabel->setText(tr("Tubes: %1").arg(m_project->tubeCount()));
    m_nodeCountLabel->setText(tr("Nodes: %1").arg(m_project->nodeCount()));
}

QString RollCageDock::generateNewTubeName() const
{
    if (!m_project) {
        return tr("New Tube");
    }

    // Generate name like "Tube 1", "Tube 2", etc.
    int count = m_project->tubeCount() + 1;
    return tr("Tube %1").arg(count);
}

void RollCageDock::setupCenterlineSystem()
{
    if (!m_renderer) {
        return;
    }

    // Create centerline visualizer
    if (!m_centerlineVis) {
        m_centerlineVis = new CenterlineVisualizer(this);
        m_centerlineVis->setRenderer(m_renderer);
    }
}

void RollCageDock::startCenterlineDrawing()
{
    qDebug() << "startCenterlineDrawing: BEGIN";

    if (!m_renderer) {
        qDebug() << "startCenterlineDrawing: m_renderer is NULL";
        return;
    }
    if (!m_project) {
        qDebug() << "startCenterlineDrawing: m_project is NULL";
        return;
    }

    qDebug() << "startCenterlineDrawing: setupCenterlineSystem";
    // Ensure centerline system is setup
    setupCenterlineSystem();

    qDebug() << "startCenterlineDrawing: create TubeCenterline";
    // Create a new centerline for drawing
    if (m_activeCenterline) {
        delete m_activeCenterline;
        m_activeCenterline = nullptr;
    }
    m_activeCenterline = new TubeCenterline(this);

    // Apply current UI settings to the centerline
    m_activeCenterline->setDefaultBendRadius(m_bendRadiusSpin->value());
    m_activeCenterline->setOuterDiameter(m_tubeDiameterSpin->value());
    m_activeCenterline->setAutoArcEnabled(m_autoArcCheck->isChecked());
    m_activeCenterline->setAngleThreshold(m_angleThresholdSpin->value());
    m_activeCenterline->setApplyRadiusToAll(m_applyRadiusToAllCheck->isChecked());

    qDebug() << "startCenterlineDrawing: connect signals";
    // Connect signals
    connect(m_activeCenterline, &TubeCenterline::pointAdded,
            this, &RollCageDock::onCenterlinePointAdded);
    connect(m_activeCenterline, &TubeCenterline::centerlineChanged,
            this, &RollCageDock::onCenterlineChanged);
    connect(m_activeCenterline, &TubeCenterline::segmentsChanged,
            this, &RollCageDock::onCenterlineChanged);
    connect(m_activeCenterline, &TubeCenterline::centerlineCompleted,
            this, &RollCageDock::onFinishDrawingTube);
    connect(m_activeCenterline, &TubeCenterline::bendRadiusInputRequired,
            this, &RollCageDock::showBendRadiusDialog);

    qDebug() << "startCenterlineDrawing: setup visualizer, m_centerlineVis=" << m_centerlineVis;
    // Setup visualizer
    if (m_centerlineVis) {
        m_centerlineVis->setCenterline(m_activeCenterline);
        m_centerlineVis->setVisible(true);
    }

    // Setup tube preview manager for tube mesh visualization
    if (m_viewerWidget) {
        TubePreviewManager* tubePreview = m_viewerWidget->tubePreview();
        if (tubePreview) {
            tubePreview->clearPoints();
            tubePreview->setTubeRadius(m_activeCenterline->outerDiameter() / 2.0);
            tubePreview->setTubePreviewVisible(true);
            tubePreview->setPointsVisible(false);  // CenterlineVisualizer handles points
            tubePreview->setCenterlineVisible(false);  // CenterlineVisualizer handles lines
        }
    }

    qDebug() << "startCenterlineDrawing: setup interactor, m_viewerWidget=" << m_viewerWidget;
    // Create and configure the drawing interactor
    if (m_viewerWidget) {
        if (!m_drawingInteractor) {
            qDebug() << "startCenterlineDrawing: creating PointDragInteractorStyle";
            m_drawingInteractor = PointDragInteractorStyle::New();
            m_drawingInteractor->SetDefaultRenderer(m_renderer);
        }

        // Configure interactor with mesh actor for picking
        vtkActor* meshActor = m_viewerWidget->meshActor();
        qDebug() << "startCenterlineDrawing: meshActor=" << meshActor;
        if (meshActor) {
            m_drawingInteractor->SetMeshActor(meshActor);
        }
        m_drawingInteractor->SetCenterline(m_activeCenterline);
        m_drawingInteractor->SetVisualizer(m_centerlineVis);
        m_drawingInteractor->SetTubePreviewManager(m_viewerWidget->tubePreview());
        m_drawingInteractor->SetEditingEnabled(true);
        m_drawingInteractor->SetPlacingAnchor(true);
        m_drawingInteractor->SetPhase2Mode(false);  // Reset Phase 2 mode for new tube

        qDebug() << "startCenterlineDrawing: setCustomInteractorStyle";
        // Swap to drawing interactor
        m_viewerWidget->setCustomInteractorStyle(m_drawingInteractor);
    }

    m_centerlineDrawing = true;
    m_tubeListPanel->setFinishEnabled(true);
    m_statusLabel->setText(tr("Click on mesh to pick points. Press F or Finish to complete."));
    qDebug() << "startCenterlineDrawing: END";
}

void RollCageDock::stopCenterlineDrawing()
{
    m_centerlineDrawing = false;
    m_tubeListPanel->setFinishEnabled(false);

    // Restore default interactor style
    if (m_viewerWidget) {
        m_viewerWidget->restoreDefaultInteractorStyle();

        // Clear tube preview when stopping drawing
        TubePreviewManager* tubePreview = m_viewerWidget->tubePreview();
        if (tubePreview) {
            tubePreview->clearPoints();
            tubePreview->setVisible(false);
        }
    }

    // Disable drawing interactor
    if (m_drawingInteractor) {
        m_drawingInteractor->SetEditingEnabled(false);
        m_drawingInteractor->SetCenterline(nullptr);
        m_drawingInteractor->SetVisualizer(nullptr);
    }

    if (m_centerlineVis) {
        m_centerlineVis->setVisible(false);
        m_centerlineVis->setCenterline(nullptr);
    }

    m_statusLabel->setText(tr("Ready"));
}

void RollCageDock::onStartDrawingTube()
{
    qDebug() << "onStartDrawingTube: BEGIN, m_project=" << m_project << ", m_renderer=" << m_renderer;

    // Guard: Prevent starting new drawing while already drawing
    if (m_centerlineDrawing) {
        qDebug() << "onStartDrawingTube: Already in drawing mode, ignoring";
        return;
    }

    if (!m_project) {
        m_statusLabel->setText(tr("Create a project first"));
        return;
    }

    if (!m_renderer) {
        m_statusLabel->setText(tr("No renderer available"));
        qDebug() << "onStartDrawingTube: No renderer!";
        return;
    }

    // Add new tube first
    QString name = generateNewTubeName();
    qDebug() << "onStartDrawingTube: adding tube" << name;
    int tubeId = m_project->addTube(name);
    m_tubeListPanel->selectTube(tubeId);
    m_selectedTubeId = tubeId;

    // Start drawing mode
    qDebug() << "onStartDrawingTube: calling startCenterlineDrawing";
    startCenterlineDrawing();
    qDebug() << "onStartDrawingTube: END";
}

void RollCageDock::onFinishDrawingTube()
{
    if (!m_activeCenterline || !m_project || m_selectedTubeId < 0) {
        return;
    }

    // Finish the centerline (fixes last flexible point) - only if not already complete
    if (!m_activeCenterline->isComplete()) {
        m_activeCenterline->finish();
    }

    // Transfer points AND segments to the tube
    TubeMember* tube = m_project->getTube(m_selectedTubeId);
    if (tube) {
        // Legacy: polyline for compatibility
        tube->centerlinePoints = m_activeCenterline->toPointVector();

        // NEW: segments for WYSIWYG solid generation (Option B)
        tube->builderSegments = m_activeCenterline->toBuilderSegments();

        // Transfer tube dimensions from centerline settings
        tube->outerDiameter = m_activeCenterline->outerDiameter();

        tube->isBuilt = false;
        tube->isTrimmed = false;

        qDebug() << "onFinishDrawingTube: transferred"
                 << tube->centerlinePoints.size() << "points,"
                 << tube->builderSegments.size() << "segments,"
                 << "diameter=" << tube->outerDiameter;

        emit m_project->tubeModified(m_selectedTubeId);
    }

    // Stop Phase 1 drawing mode
    m_centerlineDrawing = false;
    m_tubeListPanel->setFinishEnabled(false);
    m_tubeListPanel->setPhase2Enabled(true);  // Enable Straight/Arc buttons

    // === PHASE 2: Enable segment editing mode ===
    // Keep the drawing interactor active but switch to Phase 2 mode
    if (m_drawingInteractor) {
        m_drawingInteractor->SetPlacingAnchor(false);
        m_drawingInteractor->SetEditingEnabled(true);  // Keep editing enabled
        m_drawingInteractor->SetPhase2Mode(true);      // Enable Phase 2 mode
        qDebug() << "Phase 2 mode enabled - double-click segments to add TANGENT points";
    }

    // Keep the custom interactor style active for Phase 2 editing
    // Don't restore default interactor yet

    // KEEP visualization visible - don't hide or clear centerline
    // The visualizer will continue showing the completed centerline

    // Refresh properties panel
    m_tubePropertiesPanel->refresh();
    m_tabWidget->setCurrentWidget(m_tubePropertiesPanel);

    m_statusLabel->setText(tr("Phase 2: Double-click segments to add TANGENT points, Ctrl+Click to select, then Create Line/Arc"));
}

void RollCageDock::onCancelDrawingTube()
{
    if (m_activeCenterline) {
        m_activeCenterline->clear();
    }

    stopCenterlineDrawing();

    // Optionally remove the empty tube
    if (m_project && m_selectedTubeId >= 0) {
        TubeMember* tube = m_project->getTube(m_selectedTubeId);
        if (tube && tube->centerlinePoints.empty()) {
            m_project->removeTube(m_selectedTubeId);
        }
    }

    m_statusLabel->setText(tr("Drawing cancelled"));
}

void RollCageDock::onCenterlinePointAdded(int index)
{
    Q_UNUSED(index);

    if (!m_activeCenterline) {
        return;
    }

    int count = m_activeCenterline->pointCount();

    if (count == 1) {
        // First point (anchor) was placed
        m_statusLabel->setText(tr("Anchor placed. Drag green point or right-click to confirm"));
    } else {
        m_statusLabel->setText(tr("Point %1 added. Right-click to confirm, or continue dragging")
            .arg(count));
    }
}

void RollCageDock::onCenterlineChanged()
{
    // Sync centerline points to TubePreviewManager for tube mesh visualization
    if (!m_activeCenterline || !m_viewerWidget) {
        return;
    }

    TubePreviewManager* tubePreview = m_viewerWidget->tubePreview();
    if (!tubePreview) {
        return;
    }

    // Clear existing preview points
    tubePreview->clearPoints();

    // Use toPointVector() to get centerline with arc samples included
    // This creates smooth tube at bends instead of sharp corners
    const auto polylinePoints = m_activeCenterline->toPointVector();
    qDebug() << "onCenterlineChanged() polylinePoints.size=" << polylinePoints.size();
    for (const auto& pt : polylinePoints) {
        tubePreview->addPoint(pt.X(), pt.Y(), pt.Z());
    }
    qDebug() << "onCenterlineChanged() after adding, tubePreview->pointCount()=" << tubePreview->pointCount();

    // Show tube preview if we have at least 2 points
    if (polylinePoints.size() >= 2) {
        tubePreview->setTubePreviewVisible(true);
        tubePreview->setVisible(true);
    }

    tubePreview->updateVisualization();
}

void RollCageDock::onAddStraightSection()
{
    if (!m_activeCenterline) {
        m_statusLabel->setText(tr("No active centerline"));
        return;
    }

    // Get selected TANGENT points from visualizer
    std::vector<int> selectedPoints;
    if (m_centerlineVis) {
        selectedPoints = m_centerlineVis->selectedPoints();
    }

    if (selectedPoints.size() != 2) {
        m_statusLabel->setText(tr("Select exactly 2 TANGENT points for straight section"));
        return;
    }

    // Verify both are TANGENT points
    int idx1 = selectedPoints[0];
    int idx2 = selectedPoints[1];
    TubeCenterlinePoint* pt1 = m_activeCenterline->getPoint(idx1);
    TubeCenterlinePoint* pt2 = m_activeCenterline->getPoint(idx2);

    if (!pt1 || !pt2) {
        m_statusLabel->setText(tr("Invalid point selection"));
        return;
    }

    if (pt1->state != PointState::TANGENT || pt2->state != PointState::TANGENT) {
        m_statusLabel->setText(tr("Both points must be TANGENT points"));
        return;
    }

    // Add straight section
    int sectionIdx = m_activeCenterline->addStraightSection(idx1, idx2);
    if (sectionIdx >= 0) {
        m_statusLabel->setText(tr("Straight section added between points %1 and %2")
            .arg(idx1).arg(idx2));

        // Clear selection
        if (m_centerlineVis) {
            m_centerlineVis->clearSelection();
        }
    } else {
        m_statusLabel->setText(tr("Failed to add straight section"));
    }
}

void RollCageDock::onAddArcSection()
{
    if (!m_activeCenterline) {
        m_statusLabel->setText(tr("No active centerline"));
        return;
    }

    // Get selected TANGENT points from visualizer
    std::vector<int> selectedPoints;
    if (m_centerlineVis) {
        selectedPoints = m_centerlineVis->selectedPoints();
    }

    if (selectedPoints.size() != 2) {
        m_statusLabel->setText(tr("Select exactly 2 TANGENT points for arc section"));
        return;
    }

    // Verify both are TANGENT points
    int idx1 = selectedPoints[0];
    int idx2 = selectedPoints[1];
    TubeCenterlinePoint* pt1 = m_activeCenterline->getPoint(idx1);
    TubeCenterlinePoint* pt2 = m_activeCenterline->getPoint(idx2);

    if (!pt1 || !pt2) {
        m_statusLabel->setText(tr("Invalid point selection"));
        return;
    }

    if (pt1->state != PointState::TANGENT || pt2->state != PointState::TANGENT) {
        m_statusLabel->setText(tr("Both points must be TANGENT points"));
        return;
    }

    // Ask for radius using QInputDialog
    bool ok = false;
    double radius = QInputDialog::getDouble(this,
        tr("Arc Section Radius"),
        tr("Enter bend radius (mm):"),
        50.0,      // default value
        1.0,       // min
        10000.0,   // max
        1,         // decimals
        &ok);

    if (!ok) {
        m_statusLabel->setText(tr("Arc section cancelled"));
        return;
    }

    // Add arc section
    int sectionIdx = m_activeCenterline->addArcSection(idx1, idx2, radius);
    if (sectionIdx >= 0) {
        m_statusLabel->setText(tr("Arc section (R=%1) added between points %2 and %3")
            .arg(radius, 0, 'f', 1).arg(idx1).arg(idx2));

        // Clear selection
        if (m_centerlineVis) {
            m_centerlineVis->clearSelection();
        }
    } else {
        m_statusLabel->setText(tr("Failed to add arc section"));
    }
}

void RollCageDock::showBendRadiusDialog(int flexiblePointIndex, double bendAngle, double defaultRadius)
{
    qDebug() << "showBendRadiusDialog: flexiblePointIndex=" << flexiblePointIndex
             << "bendAngle=" << bendAngle << "defaultRadius=" << defaultRadius;

    // Create custom dialog for bend radius input with "Apply to All" checkbox
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Bend Radius Required"));

    QVBoxLayout* layout = new QVBoxLayout(&dialog);

    // Info label
    QLabel* infoLabel = new QLabel(
        tr("Bend angle: %1 degrees\nEnter bend radius for this junction:")
            .arg(bendAngle, 0, 'f', 1),
        &dialog);
    layout->addWidget(infoLabel);

    // Radius input
    QHBoxLayout* radiusLayout = new QHBoxLayout();
    radiusLayout->addWidget(new QLabel(tr("Bend Radius (mm):"), &dialog));
    QDoubleSpinBox* radiusSpin = new QDoubleSpinBox(&dialog);
    radiusSpin->setRange(10.0, 500.0);
    radiusSpin->setValue(defaultRadius);
    radiusSpin->setSingleStep(5.0);
    radiusLayout->addWidget(radiusSpin);
    layout->addLayout(radiusLayout);

    // Apply to All checkbox
    QCheckBox* applyToAllCheck = new QCheckBox(tr("Apply this radius to all future bends"), &dialog);
    applyToAllCheck->setChecked(false);
    layout->addWidget(applyToAllCheck);

    // Buttons
    QHBoxLayout* buttonLayout = new QHBoxLayout();
    QPushButton* okBtn = new QPushButton(tr("OK"), &dialog);
    QPushButton* cancelBtn = new QPushButton(tr("Cancel"), &dialog);
    buttonLayout->addStretch();
    buttonLayout->addWidget(okBtn);
    buttonLayout->addWidget(cancelBtn);
    layout->addLayout(buttonLayout);

    connect(okBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, &dialog, &QDialog::reject);

    if (dialog.exec() == QDialog::Accepted) {
        double radius = radiusSpin->value();
        bool applyToAll = applyToAllCheck->isChecked();

        qDebug() << "showBendRadiusDialog: User accepted, radius=" << radius
                 << "applyToAll=" << applyToAll;

        // Update the Apply to All setting if user checked it
        if (applyToAll && m_activeCenterline) {
            m_activeCenterline->setApplyRadiusToAll(true);
            m_activeCenterline->setDefaultBendRadius(radius);
            m_applyRadiusToAllCheck->setChecked(true);
            m_bendRadiusSpin->setValue(radius);
        }

        // Fix the flexible point with the specified radius
        if (m_activeCenterline) {
            m_activeCenterline->fixCurrentFlexiblePoint(true, radius);
        }
    } else {
        qDebug() << "showBendRadiusDialog: User cancelled";
        // User cancelled - do nothing, point remains flexible
        m_statusLabel->setText(tr("Bend radius input cancelled"));
    }
}

// === App Mode Management ===

void RollCageDock::enterSelectMode()
{
    if (m_appMode == AppMode::Select) {
        return;  // Already in select mode
    }

    // Clean up from previous mode
    if (m_appMode == AppMode::DrawTube || m_appMode == AppMode::EditTube) {
        stopCenterlineDrawing();
    }

    m_appMode = AppMode::Select;
    m_editingTubeId = -1;
    m_drawingTubeId = -1;

    // Update UI state
    m_tubeListPanel->setDrawButtonEnabled(true);
    m_statusLabel->setText(tr("Select a tube or click Draw to create new"));

    emit appModeChanged(AppMode::Select);
    qDebug() << "RollCageDock: Entered Select mode";
}

void RollCageDock::enterDrawMode()
{
    if (m_appMode == AppMode::DrawTube) {
        return;  // Already in draw mode
    }

    // Clean up from previous mode
    if (m_appMode == AppMode::EditTube) {
        stopCenterlineDrawing();
    }

    m_appMode = AppMode::DrawTube;
    m_editingTubeId = -1;

    // Start drawing (this creates the tube and sets m_drawingTubeId)
    startCenterlineDrawing();

    // Update UI state
    m_tubeListPanel->setDrawButtonEnabled(false);

    emit appModeChanged(AppMode::DrawTube);
    qDebug() << "RollCageDock: Entered DrawTube mode, tubeId=" << m_drawingTubeId;
}

void RollCageDock::enterEditMode(int tubeId)
{
    if (m_appMode == AppMode::EditTube && m_editingTubeId == tubeId) {
        return;  // Already editing this tube
    }

    // Clean up from previous mode
    if (m_appMode == AppMode::DrawTube) {
        // Cancel current drawing if any
        onCancelDrawingTube();
    } else if (m_appMode == AppMode::EditTube) {
        stopCenterlineDrawing();
    }

    // Get the tube to edit
    if (!m_project) {
        m_statusLabel->setText(tr("No project available"));
        return;
    }

    TubeMember* tube = m_project->getTube(tubeId);
    if (!tube) {
        m_statusLabel->setText(tr("Tube not found"));
        return;
    }

    // Check if tube can be edited
    if (!tube->canEdit()) {
        // Warn user that editing will require rebuild
        QMessageBox::StandardButton reply = QMessageBox::question(
            this, tr("Edit Built Tube"),
            tr("This tube has been built. Editing will revert it to drawing state. Continue?"),
            QMessageBox::Yes | QMessageBox::No);

        if (reply != QMessageBox::Yes) {
            return;
        }

        // Revert state to DRAWING
        tube->state = TubeState::DRAWING;
        tube->isBuilt = false;
        tube->isTrimmed = false;
        tube->nullifyShapes();  // Clear geometry
    }

    m_appMode = AppMode::EditTube;
    m_editingTubeId = tubeId;
    m_drawingTubeId = -1;

    // Phase 6: Recreate centerline from builderSegments for editing
    // First setup the centerline system
    setupCenterlineSystem();

    if (m_activeCenterline && !tube->builderSegments.empty()) {
        // Restore centerline from saved segments
        if (m_activeCenterline->restoreFromBuilderSegments(tube->builderSegments)) {
            // Apply tube parameters
            m_activeCenterline->setOuterDiameter(tube->outerDiameter);
            m_activeCenterline->setDefaultBendRadius(m_bendRadiusSpin->value());

            // Update visualizer
            if (m_centerlineVis) {
                m_centerlineVis->setCenterline(m_activeCenterline);
                m_centerlineVis->update();
            }

            qDebug() << "RollCageDock: Restored centerline for editing, points="
                     << m_activeCenterline->pointCount();
        } else {
            qWarning() << "RollCageDock: Failed to restore centerline, starting fresh";
            startCenterlineDrawing();
        }
    } else {
        // No saved segments, start fresh drawing
        startCenterlineDrawing();
    }

    // Update UI state
    m_tubeListPanel->setDrawButtonEnabled(false);
    m_statusLabel->setText(tr("Editing tube: %1").arg(tube->name));

    emit appModeChanged(AppMode::EditTube);
    qDebug() << "RollCageDock: Entered EditTube mode, tubeId=" << tubeId;
}

