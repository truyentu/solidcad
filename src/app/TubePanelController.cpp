/**
 * @file TubePanelController.cpp
 * @brief Legacy Tube Builder dock UI, PI points, centerline extraction, and STEP/LRA export
 */

#include "TubePanelController.h"

#include "core/occt/TubeBuilder.h"
#include "viewer/CustomInteractorStyle.h"
#include "viewer/SegmentManager.h"
#include "viewer/TubePreviewManager.h"
#include "viewer/VTKViewerWidget.h"
#include "viewer/VtkCenterlineExtractor.h"
#include "viewer/VtkStlLoader.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QWidget>

#include <vtkPolyData.h>

TubePanelController::TubePanelController(QWidget* parentWidget,
                                         VTKViewerWidget* vtkWidget,
                                         StlLoader* stlLoader,
                                         TubeBuilder* tubeBuilder,
                                         CenterlineExtractor* centerlineExtractor,
                                         SegmentManager* segmentManager,
                                         QProgressBar* progressBar,
                                         QObject* parent)
    : QObject(parent)
    , m_parentWidget(parentWidget)
    , m_vtkWidget(vtkWidget)
    , m_stlLoader(stlLoader)
    , m_tubeBuilder(tubeBuilder)
    , m_centerlineExtractor(centerlineExtractor)
    , m_segmentManager(segmentManager)
    , m_progressBar(progressBar)
{
    buildDockPanel();

    if (m_vtkWidget) {
        m_vtkWidget->setTubeDiameter(m_diameterSpin->value());
    }
    if (m_segmentManager) {
        double initialPointRadius = m_diameterSpin->value() / 10.0;
        if (initialPointRadius < 1.0) initialPointRadius = 1.0;
        m_segmentManager->setPointRadius(initialPointRadius);
    }

    connect(m_diameterSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double diameter) {
        if (m_vtkWidget) {
            m_vtkWidget->setTubeDiameter(diameter);
        }
        if (m_segmentManager) {
            m_segmentManager->setTubeRadius(diameter / 2.0);
            double pointRadius = diameter / 10.0;
            if (pointRadius < 1.0) pointRadius = 1.0;
            m_segmentManager->setPointRadius(pointRadius);
            if (m_vtkWidget && m_vtkWidget->renderWindow()) {
                m_vtkWidget->renderWindow()->Render();
            }
        }
    });

    if (m_centerlineExtractor) {
        connect(m_centerlineExtractor, &CenterlineExtractor::progressChanged,
                this, &TubePanelController::onExtractionProgress);
        connect(m_centerlineExtractor, &CenterlineExtractor::extractionComplete,
                this, &TubePanelController::onExtractionComplete);
    }
}

TubePanelController::~TubePanelController()
{
    if (m_tubePanelDock && m_tubePanelDock->parent() == nullptr) {
        delete m_tubePanelDock;
    }
}

void TubePanelController::buildDockPanel()
{
    m_tubePanelDock = new QDockWidget(tr("Tube Builder"), m_parentWidget);
    m_tubePanelDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

    auto* panel = new QWidget(m_tubePanelDock);
    auto* layout = new QVBoxLayout(panel);

    auto* paramsGroup = new QGroupBox(tr("Tube Parameters"), panel);
    auto* paramsLayout = new QFormLayout(paramsGroup);

    m_diameterSpin = new QDoubleSpinBox(paramsGroup);
    m_diameterSpin->setRange(1, 500);
    m_diameterSpin->setValue(50);
    m_diameterSpin->setSuffix(QStringLiteral(" mm"));
    m_diameterSpin->setDecimals(1);
    paramsLayout->addRow(tr("Outer Diameter:"), m_diameterSpin);

    m_bendRadiusSpin = new QDoubleSpinBox(paramsGroup);
    m_bendRadiusSpin->setRange(10, 1000);
    m_bendRadiusSpin->setValue(75);
    m_bendRadiusSpin->setSuffix(QStringLiteral(" mm"));
    m_bendRadiusSpin->setDecimals(1);
    paramsLayout->addRow(tr("Bend Radius (CLR):"), m_bendRadiusSpin);
    layout->addWidget(paramsGroup);

    auto* pointsGroup = new QGroupBox(tr("PI Points"), panel);
    auto* pointsLayout = new QVBoxLayout(pointsGroup);

    m_piPointList = new QListWidget(pointsGroup);
    m_piPointList->setMinimumHeight(140);
    pointsLayout->addWidget(m_piPointList);

    auto* pointButtonsLayout = new QHBoxLayout();
    auto* removeBtn = new QPushButton(tr("Remove"), pointsGroup);
    auto* clearBtn = new QPushButton(tr("Clear All"), pointsGroup);
    pointButtonsLayout->addWidget(removeBtn);
    pointButtonsLayout->addWidget(clearBtn);
    pointsLayout->addLayout(pointButtonsLayout);
    connect(removeBtn, &QPushButton::clicked, this, &TubePanelController::onRemovePIPoint);
    connect(clearBtn, &QPushButton::clicked, this, &TubePanelController::onClearPIPoints);
    layout->addWidget(pointsGroup);

    auto* segmentGroup = new QGroupBox(tr("Segment Drawing"), panel);
    auto* segmentLayout = new QVBoxLayout(segmentGroup);

    auto* modeLayout = new QHBoxLayout();
    modeLayout->addWidget(new QLabel(tr("Mode:"), segmentGroup));
    m_segmentModeCombo = new QComboBox(segmentGroup);
    m_segmentModeCombo->addItem(tr("Pick Points"), 0);
    m_segmentModeCombo->addItem(tr("Line (2 pts)"), 1);
    m_segmentModeCombo->addItem(tr("Arc (3 pts)"), 2);
    m_segmentModeCombo->setToolTip(tr("Select segment type to create"));
    modeLayout->addWidget(m_segmentModeCombo);
    segmentLayout->addLayout(modeLayout);

    m_transparentMeshCheck = new QCheckBox(tr("Transparent Mesh"), segmentGroup);
    m_transparentMeshCheck->setToolTip(tr("Make STL mesh semi-transparent for easier point adjustment"));
    connect(m_transparentMeshCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_vtkWidget) m_vtkWidget->setMeshOpacity(checked ? 0.3 : 1.0);
    });
    segmentLayout->addWidget(m_transparentMeshCheck);

    m_dragModeCheck = new QCheckBox(tr("Drag Mode (adjust points)"), segmentGroup);
    m_dragModeCheck->setToolTip(tr("ON: Click to drag existing points\nOFF: Click to add new points on mesh"));
    m_dragModeCheck->setChecked(false);
    connect(m_dragModeCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (m_vtkWidget && m_vtkWidget->interactorStyle()) {
            m_vtkWidget->interactorStyle()->SetDragModeEnabled(checked);
        }
        emit statusMessage(checked ? tr("Drag Mode: Click and drag to move points")
                                   : tr("Add Mode: Click on mesh to add new points"));
    });
    segmentLayout->addWidget(m_dragModeCheck);

    auto* segBtnLayout = new QHBoxLayout();
    m_createLineBtn = new QPushButton(tr("Create Line"), segmentGroup);
    m_createArcBtn = new QPushButton(tr("Create Arc"), segmentGroup);
    m_createLineBtn->setEnabled(false);
    m_createArcBtn->setEnabled(false);
    m_createLineBtn->setToolTip(tr("Create line segment from 2 selected points"));
    m_createArcBtn->setToolTip(tr("Create arc segment from 3 selected points"));
    segBtnLayout->addWidget(m_createLineBtn);
    segBtnLayout->addWidget(m_createArcBtn);
    segmentLayout->addLayout(segBtnLayout);

    m_createTangentArcBtn = new QPushButton(tr("Create Tangent Arc"), segmentGroup);
    m_createTangentArcBtn->setEnabled(false);
    m_createTangentArcBtn->setToolTip(tr("Create tangent arc between two line segments\n"
                                         "Select 2 line segments first, arc uses bend radius from Tube Diameter"));
    segmentLayout->addWidget(m_createTangentArcBtn);

    auto* segClearLayout = new QHBoxLayout();
    m_deletePointBtn = new QPushButton(tr("Delete Point"), segmentGroup);
    m_clearSegmentsBtn = new QPushButton(tr("Clear All"), segmentGroup);
    m_deletePointBtn->setEnabled(false);
    segClearLayout->addWidget(m_deletePointBtn);
    segClearLayout->addWidget(m_clearSegmentsBtn);
    segmentLayout->addLayout(segClearLayout);

    m_exportSegmentsBtn = new QPushButton(tr("Build && Export Segments"), segmentGroup);
    m_exportSegmentsBtn->setEnabled(false);
    m_exportSegmentsBtn->setToolTip(tr("Build solid tube from Line/Arc segments and export to STEP file"));
    segmentLayout->addWidget(m_exportSegmentsBtn);
    layout->addWidget(segmentGroup);

    auto* buildGroup = new QGroupBox(tr("Build & Export"), panel);
    auto* buildLayout = new QVBoxLayout(buildGroup);

    m_autoExtractBtn = new QPushButton(tr("Auto Extract Centerline"), buildGroup);
    m_autoExtractBtn->setEnabled(false);
    m_autoExtractBtn->setToolTip(tr("Automatically extract centerline from loaded STL (Ctrl+E)"));
    connect(m_autoExtractBtn, &QPushButton::clicked, this, &TubePanelController::onAutoExtractCenterline);
    buildLayout->addWidget(m_autoExtractBtn);

    m_buildButton = new QPushButton(tr("Build Tube"), buildGroup);
    m_buildButton->setEnabled(false);
    connect(m_buildButton, &QPushButton::clicked, this, &TubePanelController::onBuildTube);
    buildLayout->addWidget(m_buildButton);

    auto* exportLayout = new QHBoxLayout();
    m_exportStepBtn = new QPushButton(tr("Export STEP"), buildGroup);
    m_exportLraBtn = new QPushButton(tr("Export LRA"), buildGroup);
    m_exportStepBtn->setEnabled(false);
    m_exportLraBtn->setEnabled(false);
    connect(m_exportStepBtn, &QPushButton::clicked, this, &TubePanelController::onExportSTEP);
    connect(m_exportLraBtn, &QPushButton::clicked, this, &TubePanelController::onExportLRA);
    exportLayout->addWidget(m_exportStepBtn);
    exportLayout->addWidget(m_exportLraBtn);
    buildLayout->addLayout(exportLayout);

    layout->addWidget(buildGroup);
    layout->addStretch();
    m_tubePanelDock->setWidget(panel);
}

double TubePanelController::outerDiameter() const
{
    return m_diameterSpin ? m_diameterSpin->value() : 50.0;
}

double TubePanelController::bendRadius() const
{
    return m_bendRadiusSpin ? m_bendRadiusSpin->value() : 75.0;
}

void TubePanelController::setOuterDiameter(double diameterMm)
{
    if (m_diameterSpin) m_diameterSpin->setValue(diameterMm);
}

void TubePanelController::setBendRadius(double bendRadiusMm)
{
    if (m_bendRadiusSpin) m_bendRadiusSpin->setValue(bendRadiusMm);
}

void TubePanelController::setAutoExtractEnabled(bool enabled)
{
    if (m_autoExtractBtn) m_autoExtractBtn->setEnabled(enabled);
}

void TubePanelController::setTransparentMeshChecked(bool checked)
{
    if (!m_transparentMeshCheck) return;
    const QSignalBlocker blocker(m_transparentMeshCheck);
    m_transparentMeshCheck->setChecked(checked);
}

void TubePanelController::setDragModeChecked(bool checked)
{
    if (m_dragModeCheck) m_dragModeCheck->setChecked(checked);
}

void TubePanelController::addPIPoint(double x, double y, double z)
{
    if (!m_tubeBuilder) return;
    m_tubeBuilder->addNode(x, y, z, bendRadius());

    if (TubePreviewManager* preview = m_vtkWidget ? m_vtkWidget->tubePreview() : nullptr) {
        preview->addPoint(x, y, z);
        preview->setVisible(true);
    }

    updatePIPointList();
    emit statusMessage(QStringLiteral("Added PI #%1: (%2, %3, %4)")
        .arg(m_tubeBuilder->nodeCount())
        .arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2));
}

void TubePanelController::addCenterlinePoint(double x, double y, double z,
                                             double axisX, double axisY, double axisZ,
                                             double radius)
{
    if (!m_tubeBuilder) return;
    const double clr = (radius > 0.0) ? radius : bendRadius();
    m_tubeBuilder->addNode(x, y, z, clr);

    if (TubePreviewManager* preview = m_vtkWidget ? m_vtkWidget->tubePreview() : nullptr) {
        preview->addPoint(x, y, z);
        preview->setVisible(true);
    }

    updatePIPointList();
    emit statusMessage(QStringLiteral("Added PI #%1 (centerline): (%2, %3, %4) R=%5 Axis=(%6,%7,%8)")
        .arg(m_tubeBuilder->nodeCount())
        .arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2)
        .arg(radius, 0, 'f', 1)
        .arg(axisX, 0, 'f', 3).arg(axisY, 0, 'f', 3).arg(axisZ, 0, 'f', 3));
}

void TubePanelController::onRemovePIPoint()
{
    if (!m_tubeBuilder || !m_piPointList) return;
    const int row = m_piPointList->currentRow();
    if (row >= 0 && row < static_cast<int>(m_tubeBuilder->nodeCount())) {
        m_tubeBuilder->removeNode(static_cast<size_t>(row));
        if (TubePreviewManager* preview = m_vtkWidget ? m_vtkWidget->tubePreview() : nullptr) {
            preview->removePoint(row);
        }
        updatePIPointList();
        emit statusMessage(QStringLiteral("Removed PI #%1").arg(row + 1));
    }
}

void TubePanelController::onClearPIPoints()
{
    if (!m_tubeBuilder) return;
    m_tubeBuilder->clearNodes();
    if (TubePreviewManager* preview = m_vtkWidget ? m_vtkWidget->tubePreview() : nullptr) {
        preview->clearPoints();
    }
    updatePIPointList();
    if (m_exportStepBtn) m_exportStepBtn->setEnabled(false);
    if (m_exportLraBtn) m_exportLraBtn->setEnabled(false);
    emit statusMessage(QStringLiteral("Cleared all PI points"));
}

void TubePanelController::onBuildTube()
{
    if (!m_tubeBuilder) return;
    m_tubeBuilder->setOuterDiameter(outerDiameter());
    m_tubeBuilder->setDefaultBendRadius(bendRadius());

    QApplication::setOverrideCursor(Qt::WaitCursor);
    emit statusMessage(QStringLiteral("Building tube..."));

    if (!m_tubeBuilder->buildCenterline()) {
        QApplication::restoreOverrideCursor();
        QMessageBox::critical(m_parentWidget, tr("Build Error"),
            tr("Failed to build centerline: %1").arg(QString::fromStdString(m_tubeBuilder->lastError())));
        return;
    }

    if (!m_tubeBuilder->buildSolidPipe()) {
        QApplication::restoreOverrideCursor();
        QMessageBox::critical(m_parentWidget, tr("Build Error"),
            tr("Failed to build solid pipe: %1").arg(QString::fromStdString(m_tubeBuilder->lastError())));
        return;
    }

    QApplication::restoreOverrideCursor();
    if (m_exportStepBtn) m_exportStepBtn->setEnabled(true);
    if (m_exportLraBtn) m_exportLraBtn->setEnabled(m_tubeBuilder->nodeCount() >= 3);

    const QString label = QStringLiteral("Tube D%1 / CLR%2")
        .arg(m_tubeBuilder->outerDiameter(), 0, 'f', 1)
        .arg(m_tubeBuilder->defaultBendRadius(), 0, 'f', 1);
    emit tubeBuilt(label);
    emit statusMessage(QStringLiteral("Tube built successfully - %1 PI points, D=%2mm, CLR=%3mm")
        .arg(m_tubeBuilder->nodeCount())
        .arg(m_tubeBuilder->outerDiameter())
        .arg(m_tubeBuilder->defaultBendRadius()));

    QMessageBox::information(m_parentWidget, tr("Build Complete"),
        tr("Tube built successfully!\n\nYou can now export to STEP or LRA format."));
}

void TubePanelController::updatePIPointList()
{
    if (!m_piPointList || !m_tubeBuilder) return;
    m_piPointList->clear();
    for (size_t i = 0; i < m_tubeBuilder->nodeCount(); ++i) {
        const auto& node = m_tubeBuilder->node(i);
        m_piPointList->addItem(QStringLiteral("PI#%1: (%2, %3, %4) R=%5")
            .arg(i + 1)
            .arg(node.position.X(), 0, 'f', 1)
            .arg(node.position.Y(), 0, 'f', 1)
            .arg(node.position.Z(), 0, 'f', 1)
            .arg(node.bendRadius, 0, 'f', 1));
    }
    if (m_buildButton) m_buildButton->setEnabled(m_tubeBuilder->nodeCount() >= 2);
}

void TubePanelController::onAutoExtractCenterline()
{
    if (!m_stlLoader || !m_tubeBuilder || !m_centerlineExtractor) return;

    const auto& loaderResult = m_stlLoader->lastResult();
    vtkPolyData* meshData = loaderResult.originalData ? loaderResult.originalData.Get()
                                                      : loaderResult.data.Get();
    if (!meshData || meshData->GetNumberOfPoints() < 100) {
        QMessageBox::warning(m_parentWidget, tr("Auto Extract"), tr("Please load an STL file first."));
        return;
    }

    m_tubeBuilder->clearNodes();
    if (TubePreviewManager* preview = m_vtkWidget ? m_vtkWidget->tubePreview() : nullptr) {
        preview->clearPoints();
    }
    updatePIPointList();

    if (m_progressBar) {
        m_progressBar->setVisible(true);
        m_progressBar->setRange(0, 100);
    }
    if (m_autoExtractBtn) m_autoExtractBtn->setEnabled(false);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    emit statusMessage(QStringLiteral("Extracting centerline..."));

    const ExtractionResult result = m_centerlineExtractor->extract(meshData);

    QApplication::restoreOverrideCursor();
    if (m_progressBar) m_progressBar->setVisible(false);
    if (m_autoExtractBtn) m_autoExtractBtn->setEnabled(true);

    if (!result.success) {
        QMessageBox::critical(m_parentWidget, tr("Extraction Error"),
            tr("Failed to extract centerline: %1").arg(result.errorMessage));
        emit statusMessage(QStringLiteral("Extraction failed"));
        return;
    }

    const double defaultBendRadius = bendRadius();
    TubePreviewManager* tubePreview = m_vtkWidget ? m_vtkWidget->tubePreview() : nullptr;

    if (!result.centerline.empty()) {
        const auto& first = result.centerline.front();
        m_tubeBuilder->addNode(first.position.x(), first.position.y(), first.position.z(), defaultBendRadius);
        if (tubePreview) tubePreview->addPoint(first.position.x(), first.position.y(), first.position.z());
    }
    for (int bendIdx : result.bendIndices) {
        const auto& pt = result.centerline[bendIdx];
        const double br = (pt.curvature > 0.001) ? (1.0 / pt.curvature) : defaultBendRadius;
        m_tubeBuilder->addNode(pt.position.x(), pt.position.y(), pt.position.z(), br);
        if (tubePreview) tubePreview->addPoint(pt.position.x(), pt.position.y(), pt.position.z());
    }
    if (result.centerline.size() > 1) {
        const auto& last = result.centerline.back();
        m_tubeBuilder->addNode(last.position.x(), last.position.y(), last.position.z(), defaultBendRadius);
        if (tubePreview) tubePreview->addPoint(last.position.x(), last.position.y(), last.position.z());
    }

    if (tubePreview && m_tubeBuilder->nodeCount() > 0) tubePreview->setVisible(true);
    updatePIPointList();
    if (result.averageRadius > 0) setOuterDiameter(result.averageRadius * 2.0);

    emit centerlineExtracted(static_cast<int>(result.centerline.size()),
                             static_cast<int>(result.bendIndices.size()));
    emit statusMessage(QStringLiteral("Extracted centerline: %1 points, %2 bends, avg radius=%3mm, length=%4mm")
        .arg(result.centerline.size()).arg(result.bendIndices.size())
        .arg(result.averageRadius, 0, 'f', 1).arg(result.totalLength, 0, 'f', 1));

    QMessageBox::information(m_parentWidget, tr("Extraction Complete"),
        tr("Centerline extracted successfully!\n\nPoints: %1\nBends detected: %2\n"
           "Average radius: %3 mm\nTotal length: %4 mm\n\n"
           "You can now Build Tube or adjust PI points manually.")
            .arg(result.centerline.size()).arg(result.bendIndices.size())
            .arg(result.averageRadius, 0, 'f', 1).arg(result.totalLength, 0, 'f', 1));
}

void TubePanelController::onExtractionProgress(int percent, const QString& stage)
{
    if (m_progressBar) m_progressBar->setValue(percent);
    emit statusMessage(QStringLiteral("Extracting: %1 (%2%)").arg(stage).arg(percent));
}

void TubePanelController::onExtractionComplete(const ExtractionResult& result)
{
    Q_UNUSED(result);
}

void TubePanelController::onExportSTEP()
{
    if (!m_tubeBuilder || !m_tubeBuilder->validate()) {
        QMessageBox::warning(m_parentWidget, tr("Export STEP"), tr("No tube built. Build a tube first."));
        return;
    }
    const QString filePath = QFileDialog::getSaveFileName(
        m_parentWidget, tr("Export STEP File"), QString(),
        tr("STEP Files (*.step *.stp);;All Files (*.*)"));
    if (filePath.isEmpty()) return;

    if (m_tubeBuilder->exportSTEP(filePath.toStdString())) {
        emit statusMessage(QStringLiteral("Exported: %1").arg(QFileInfo(filePath).fileName()));
        QMessageBox::information(m_parentWidget, tr("Export STEP"), tr("STEP file exported successfully."));
    } else {
        QMessageBox::critical(m_parentWidget, tr("Export STEP"),
            tr("Failed to export STEP: %1").arg(QString::fromStdString(m_tubeBuilder->lastError())));
    }
}

void TubePanelController::onExportLRA()
{
    if (!m_tubeBuilder || m_tubeBuilder->nodeCount() < 3) {
        QMessageBox::warning(m_parentWidget, tr("Export LRA"),
            tr("Need at least 3 PI points for LRA export."));
        return;
    }
    const QString filePath = QFileDialog::getSaveFileName(
        m_parentWidget, tr("Export LRA File"), QString(),
        tr("CSV Files (*.csv);;All Files (*.*)"));
    if (filePath.isEmpty()) return;

    if (m_tubeBuilder->exportLRA(filePath.toStdString())) {
        emit statusMessage(QStringLiteral("Exported: %1").arg(QFileInfo(filePath).fileName()));
        QMessageBox::information(m_parentWidget, tr("Export LRA"), tr("LRA file exported successfully."));
    } else {
        QMessageBox::critical(m_parentWidget, tr("Export LRA"),
            tr("Failed to export LRA: %1").arg(QString::fromStdString(m_tubeBuilder->lastError())));
    }
}
