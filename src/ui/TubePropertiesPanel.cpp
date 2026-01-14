/**
 * @file TubePropertiesPanel.cpp
 * @brief Implementation of tube properties panel
 */

#include "TubePropertiesPanel.h"
#include "../core/occt/RollCageProject.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QPushButton>
#include <QLabel>
#include <QHeaderView>

TubePropertiesPanel::TubePropertiesPanel(QWidget* parent)
    : QWidget(parent)
{
    setupUI();
    setupConnections();
    clear();
}

TubePropertiesPanel::~TubePropertiesPanel()
{
}

void TubePropertiesPanel::setupUI()
{
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(8);

    // === Basic Info Group ===
    m_basicGroup = new QGroupBox(tr("Basic Info"), this);
    QFormLayout* basicLayout = new QFormLayout(m_basicGroup);

    m_nameEdit = new QLineEdit(this);
    m_nameEdit->setPlaceholderText(tr("Tube name..."));
    basicLayout->addRow(tr("Name:"), m_nameEdit);

    m_partNumberEdit = new QLineEdit(this);
    m_partNumberEdit->setPlaceholderText(tr("Part number..."));
    basicLayout->addRow(tr("Part #:"), m_partNumberEdit);

    mainLayout->addWidget(m_basicGroup);

    // === Dimensions Group ===
    m_dimensionsGroup = new QGroupBox(tr("Dimensions"), this);
    QFormLayout* dimLayout = new QFormLayout(m_dimensionsGroup);

    m_diameterSpin = new QDoubleSpinBox(this);
    m_diameterSpin->setRange(5.0, 200.0);
    m_diameterSpin->setValue(50.8);  // 2 inch default
    m_diameterSpin->setSuffix(" mm");
    m_diameterSpin->setDecimals(2);
    dimLayout->addRow(tr("Outer Diameter:"), m_diameterSpin);

    m_wallThicknessSpin = new QDoubleSpinBox(this);
    m_wallThicknessSpin->setRange(0.5, 20.0);
    m_wallThicknessSpin->setValue(3.0);
    m_wallThicknessSpin->setSuffix(" mm");
    m_wallThicknessSpin->setDecimals(2);
    dimLayout->addRow(tr("Wall Thickness:"), m_wallThicknessSpin);

    m_materialCombo = new QComboBox(this);
    m_materialCombo->addItem(tr("DOM Steel (4130)"));
    m_materialCombo->addItem(tr("Mild Steel (1020)"));
    m_materialCombo->addItem(tr("Chromoly (4130N)"));
    m_materialCombo->addItem(tr("Aluminum (6061-T6)"));
    m_materialCombo->addItem(tr("Stainless (304)"));
    dimLayout->addRow(tr("Material:"), m_materialCombo);

    mainLayout->addWidget(m_dimensionsGroup);

    // === Centerline Points Group ===
    m_pointsGroup = new QGroupBox(tr("Centerline Points"), this);
    QVBoxLayout* pointsLayout = new QVBoxLayout(m_pointsGroup);

    m_pointsTable = new QTableWidget(this);
    m_pointsTable->setColumnCount(3);
    m_pointsTable->setHorizontalHeaderLabels({"X", "Y", "Z"});
    m_pointsTable->horizontalHeader()->setStretchLastSection(true);
    m_pointsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pointsTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pointsTable->setMinimumHeight(100);
    pointsLayout->addWidget(m_pointsTable);

    QHBoxLayout* pointBtnLayout = new QHBoxLayout();
    m_addPointBtn = new QPushButton(tr("+"), this);
    m_addPointBtn->setFixedWidth(30);
    m_addPointBtn->setToolTip(tr("Add Point"));
    m_removePointBtn = new QPushButton(tr("-"), this);
    m_removePointBtn->setFixedWidth(30);
    m_removePointBtn->setToolTip(tr("Remove Selected Point"));
    m_removePointBtn->setEnabled(false);
    pointBtnLayout->addWidget(m_addPointBtn);
    pointBtnLayout->addWidget(m_removePointBtn);
    pointBtnLayout->addStretch();
    pointsLayout->addLayout(pointBtnLayout);

    mainLayout->addWidget(m_pointsGroup);

    // === Bend Radii Group ===
    m_bendGroup = new QGroupBox(tr("Bend Radii"), this);
    QVBoxLayout* bendLayout = new QVBoxLayout(m_bendGroup);

    m_bendRadiiTable = new QTableWidget(this);
    m_bendRadiiTable->setColumnCount(2);
    m_bendRadiiTable->setHorizontalHeaderLabels({"Point", "Radius (mm)"});
    m_bendRadiiTable->horizontalHeader()->setStretchLastSection(true);
    m_bendRadiiTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_bendRadiiTable->setMinimumHeight(80);
    bendLayout->addWidget(m_bendRadiiTable);

    mainLayout->addWidget(m_bendGroup);

    // === Status Group ===
    m_statusGroup = new QGroupBox(tr("Status"), this);
    QFormLayout* statusLayout = new QFormLayout(m_statusGroup);

    m_statusLabel = new QLabel(tr("Not Built"), this);
    statusLayout->addRow(tr("Status:"), m_statusLabel);

    m_lengthLabel = new QLabel(tr("-"), this);
    statusLayout->addRow(tr("Cut Length:"), m_lengthLabel);

    m_weightLabel = new QLabel(tr("-"), this);
    statusLayout->addRow(tr("Weight:"), m_weightLabel);

    m_bendCountLabel = new QLabel(tr("-"), this);
    statusLayout->addRow(tr("Bends:"), m_bendCountLabel);

    m_buildBtn = new QPushButton(tr("Build Tube"), this);
    statusLayout->addRow("", m_buildBtn);

    mainLayout->addWidget(m_statusGroup);

    // Stretch at bottom
    mainLayout->addStretch();
}

void TubePropertiesPanel::setupConnections()
{
    // Basic info
    connect(m_nameEdit, &QLineEdit::editingFinished,
            this, &TubePropertiesPanel::onNameChanged);
    connect(m_partNumberEdit, &QLineEdit::editingFinished,
            this, &TubePropertiesPanel::onPartNumberChanged);

    // Dimensions
    connect(m_diameterSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &TubePropertiesPanel::onDiameterChanged);
    connect(m_wallThicknessSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &TubePropertiesPanel::onWallThicknessChanged);
    connect(m_materialCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &TubePropertiesPanel::onMaterialChanged);

    // Points table
    connect(m_pointsTable, &QTableWidget::cellChanged,
            this, &TubePropertiesPanel::onPointCellChanged);
    connect(m_pointsTable, &QTableWidget::itemSelectionChanged,
            this, &TubePropertiesPanel::onPointSelectionChanged);
    connect(m_addPointBtn, &QPushButton::clicked,
            this, &TubePropertiesPanel::onAddPointClicked);
    connect(m_removePointBtn, &QPushButton::clicked,
            this, &TubePropertiesPanel::onRemovePointClicked);

    // Bend radii table
    connect(m_bendRadiiTable, &QTableWidget::cellChanged,
            this, &TubePropertiesPanel::onBendRadiusCellChanged);

    // Build button
    connect(m_buildBtn, &QPushButton::clicked,
            this, &TubePropertiesPanel::onBuildClicked);
}

void TubePropertiesPanel::setProject(RollCageProject* project)
{
    if (m_project) {
        disconnect(m_project, nullptr, this, nullptr);
    }

    m_project = project;

    if (m_project) {
        connect(m_project, &RollCageProject::tubeModified,
                this, &TubePropertiesPanel::onTubeModified);
        connect(m_project, &RollCageProject::tubeBuilt,
                this, &TubePropertiesPanel::onTubeBuilt);
    }

    clear();
}

void TubePropertiesPanel::setTube(int tubeId)
{
    m_currentTubeId = tubeId;

    if (tubeId < 0 || !m_project) {
        clear();
        return;
    }

    const TubeMember* tube = m_project->getTube(tubeId);
    if (!tube) {
        clear();
        return;
    }

    m_updatingUI = true;
    updateFromTube(*tube);
    m_updatingUI = false;

    setEnabled(true);
}

void TubePropertiesPanel::refresh()
{
    if (m_currentTubeId >= 0) {
        setTube(m_currentTubeId);
    }
}

void TubePropertiesPanel::clear()
{
    m_currentTubeId = -1;

    m_updatingUI = true;

    m_nameEdit->clear();
    m_partNumberEdit->clear();
    m_diameterSpin->setValue(50.8);
    m_wallThicknessSpin->setValue(3.0);
    m_materialCombo->setCurrentIndex(0);
    m_pointsTable->setRowCount(0);
    m_bendRadiiTable->setRowCount(0);
    m_statusLabel->setText(tr("No Tube Selected"));
    m_lengthLabel->setText("-");
    m_weightLabel->setText("-");
    m_bendCountLabel->setText("-");

    m_updatingUI = false;

    setEnabled(false);
}

void TubePropertiesPanel::updateFromTube(const TubeMember& tube)
{
    // Basic info
    m_nameEdit->setText(tube.name);
    m_partNumberEdit->setText(tube.partNumber);

    // Dimensions
    m_diameterSpin->setValue(tube.outerDiameter);
    m_wallThicknessSpin->setValue(tube.wallThickness);

    // TODO: Map materialId to combo index
    m_materialCombo->setCurrentIndex(0);

    // Points
    updatePointsTable(tube);

    // Bend radii
    updateBendRadiiTable(tube);

    // Status
    updateBuildStatus(tube);
}

void TubePropertiesPanel::updatePointsTable(const TubeMember& tube)
{
    m_pointsTable->blockSignals(true);

    int rowCount = static_cast<int>(tube.centerlinePoints.size());
    m_pointsTable->setRowCount(rowCount);

    for (int i = 0; i < rowCount; ++i) {
        const gp_Pnt& pt = tube.centerlinePoints[i];

        QTableWidgetItem* xItem = new QTableWidgetItem(QString::number(pt.X(), 'f', 2));
        QTableWidgetItem* yItem = new QTableWidgetItem(QString::number(pt.Y(), 'f', 2));
        QTableWidgetItem* zItem = new QTableWidgetItem(QString::number(pt.Z(), 'f', 2));

        m_pointsTable->setItem(i, 0, xItem);
        m_pointsTable->setItem(i, 1, yItem);
        m_pointsTable->setItem(i, 2, zItem);
    }

    m_pointsTable->blockSignals(false);
}

void TubePropertiesPanel::updateBendRadiiTable(const TubeMember& tube)
{
    m_bendRadiiTable->blockSignals(true);

    // Bend radii apply to interior points (not first and last)
    int numBends = static_cast<int>(tube.centerlinePoints.size()) - 2;
    if (numBends < 0) numBends = 0;

    m_bendRadiiTable->setRowCount(numBends);

    for (int i = 0; i < numBends; ++i) {
        int pointIndex = i + 1;  // Skip first point

        QTableWidgetItem* pointItem = new QTableWidgetItem(QString("P%1").arg(pointIndex + 1));
        pointItem->setFlags(pointItem->flags() & ~Qt::ItemIsEditable);

        double radius = (i < static_cast<int>(tube.bendRadii.size()))
                            ? tube.bendRadii[i]
                            : tube.outerDiameter * 2.0;

        QTableWidgetItem* radiusItem = new QTableWidgetItem(QString::number(radius, 'f', 2));

        m_bendRadiiTable->setItem(i, 0, pointItem);
        m_bendRadiiTable->setItem(i, 1, radiusItem);
    }

    m_bendRadiiTable->blockSignals(false);
}

void TubePropertiesPanel::updateBuildStatus(const TubeMember& tube)
{
    if (tube.isTrimmed) {
        m_statusLabel->setText(tr("Trimmed"));
        m_statusLabel->setStyleSheet("color: green; font-weight: bold;");
    } else if (tube.isBuilt) {
        m_statusLabel->setText(tr("Built"));
        m_statusLabel->setStyleSheet("color: blue;");
    } else {
        m_statusLabel->setText(tr("Not Built"));
        m_statusLabel->setStyleSheet("color: gray;");
    }

    if (tube.isBuilt) {
        m_lengthLabel->setText(QString("%1 mm").arg(tube.cutLength, 0, 'f', 1));
        m_weightLabel->setText(QString("%1 kg").arg(tube.weight, 0, 'f', 3));
        m_bendCountLabel->setText(QString::number(tube.bendCount));
    } else {
        m_lengthLabel->setText("-");
        m_weightLabel->setText("-");
        m_bendCountLabel->setText("-");
    }

    m_buildBtn->setText(tube.isBuilt ? tr("Rebuild") : tr("Build Tube"));
}

void TubePropertiesPanel::blockAllSignals(bool block)
{
    m_nameEdit->blockSignals(block);
    m_partNumberEdit->blockSignals(block);
    m_diameterSpin->blockSignals(block);
    m_wallThicknessSpin->blockSignals(block);
    m_materialCombo->blockSignals(block);
    m_pointsTable->blockSignals(block);
    m_bendRadiiTable->blockSignals(block);
}

// === Slots ===

void TubePropertiesPanel::onNameChanged()
{
    if (m_updatingUI || m_currentTubeId < 0 || !m_project) return;

    TubeMember* tube = m_project->getTube(m_currentTubeId);
    if (tube && tube->name != m_nameEdit->text()) {
        tube->name = m_nameEdit->text();
        emit tubeModified(m_currentTubeId);
    }
}

void TubePropertiesPanel::onPartNumberChanged()
{
    if (m_updatingUI || m_currentTubeId < 0 || !m_project) return;

    TubeMember* tube = m_project->getTube(m_currentTubeId);
    if (tube && tube->partNumber != m_partNumberEdit->text()) {
        tube->partNumber = m_partNumberEdit->text();
        emit tubeModified(m_currentTubeId);
    }
}

void TubePropertiesPanel::onDiameterChanged(double value)
{
    if (m_updatingUI || m_currentTubeId < 0 || !m_project) return;

    TubeMember* tube = m_project->getTube(m_currentTubeId);
    if (tube && tube->outerDiameter != value) {
        tube->outerDiameter = value;
        tube->isBuilt = false;  // Need rebuild
        tube->isTrimmed = false;
        updateBuildStatus(*tube);
        emit tubeModified(m_currentTubeId);
    }
}

void TubePropertiesPanel::onWallThicknessChanged(double value)
{
    if (m_updatingUI || m_currentTubeId < 0 || !m_project) return;

    TubeMember* tube = m_project->getTube(m_currentTubeId);
    if (tube && tube->wallThickness != value) {
        tube->wallThickness = value;
        tube->isBuilt = false;
        tube->isTrimmed = false;
        updateBuildStatus(*tube);
        emit tubeModified(m_currentTubeId);
    }
}

void TubePropertiesPanel::onMaterialChanged(int index)
{
    if (m_updatingUI || m_currentTubeId < 0 || !m_project) return;

    TubeMember* tube = m_project->getTube(m_currentTubeId);
    if (tube) {
        // Map combo index to material ID
        QString materials[] = {"4130", "1020", "4130N", "6061-T6", "304"};
        if (index >= 0 && index < 5) {
            tube->materialId = materials[index];
            emit tubeModified(m_currentTubeId);
        }
    }
}

void TubePropertiesPanel::onPointCellChanged(int row, int column)
{
    if (m_updatingUI || m_currentTubeId < 0 || !m_project) return;

    TubeMember* tube = m_project->getTube(m_currentTubeId);
    if (!tube || row >= static_cast<int>(tube->centerlinePoints.size())) return;

    QTableWidgetItem* item = m_pointsTable->item(row, column);
    if (!item) return;

    bool ok;
    double value = item->text().toDouble(&ok);
    if (!ok) return;

    gp_Pnt& pt = tube->centerlinePoints[row];
    switch (column) {
        case 0: pt.SetX(value); break;
        case 1: pt.SetY(value); break;
        case 2: pt.SetZ(value); break;
    }

    tube->isBuilt = false;
    tube->isTrimmed = false;

    emit tubeModified(m_currentTubeId);
}

void TubePropertiesPanel::onAddPointClicked()
{
    if (m_currentTubeId >= 0) {
        emit addPointRequested(m_currentTubeId);
    }
}

void TubePropertiesPanel::onRemovePointClicked()
{
    if (m_currentTubeId < 0) return;

    int row = m_pointsTable->currentRow();
    if (row >= 0) {
        emit removePointRequested(m_currentTubeId, row);
    }
}

void TubePropertiesPanel::onPointSelectionChanged()
{
    m_removePointBtn->setEnabled(m_pointsTable->currentRow() >= 0);
}

void TubePropertiesPanel::onBendRadiusCellChanged(int row, int column)
{
    if (m_updatingUI || m_currentTubeId < 0 || !m_project || column != 1) return;

    TubeMember* tube = m_project->getTube(m_currentTubeId);
    if (!tube) return;

    QTableWidgetItem* item = m_bendRadiiTable->item(row, column);
    if (!item) return;

    bool ok;
    double value = item->text().toDouble(&ok);
    if (!ok || value <= 0) return;

    // Ensure bendRadii vector is sized correctly
    size_t numBends = tube->centerlinePoints.size() > 2
                          ? tube->centerlinePoints.size() - 2
                          : 0;
    if (tube->bendRadii.size() < numBends) {
        tube->bendRadii.resize(numBends, tube->outerDiameter * 2.0);
    }

    if (row < static_cast<int>(tube->bendRadii.size())) {
        tube->bendRadii[row] = value;
        tube->isBuilt = false;
        tube->isTrimmed = false;
        emit tubeModified(m_currentTubeId);
    }
}

void TubePropertiesPanel::onBuildClicked()
{
    if (m_currentTubeId >= 0) {
        emit rebuildRequested(m_currentTubeId);
    }
}

void TubePropertiesPanel::onTubeModified(int tubeId)
{
    if (tubeId == m_currentTubeId) {
        refresh();
    }
}

void TubePropertiesPanel::onTubeBuilt(int tubeId, bool success)
{
    if (tubeId == m_currentTubeId) {
        refresh();
    }
}
