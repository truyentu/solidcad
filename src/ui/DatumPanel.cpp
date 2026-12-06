/**
 * @file DatumPanel.cpp
 * @brief Implementation of SolidWorks-style datum geometry UI panel
 */

#include "DatumPanel.h"
#include "../core/datum/DatumManager.h"
#include "../viewer/DatumVisualizer.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QStackedWidget>
#include <QListWidget>
#include <QPushButton>
#include <QToolButton>
#include <QMenu>
#include <QLabel>
#include <QLineEdit>
#include <QDoubleSpinBox>
#include <QInputDialog>
#include <QMessageBox>
#include <QFrame>
#include <QBrush>

#include <array>

DatumPanel::DatumPanel(QWidget* parent)
    : QWidget(parent)
{
    setupUI();
    setupConnections();
    updateButtonStates();
}

DatumPanel::~DatumPanel() = default;

void DatumPanel::setupUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Create stacked widget for mode switching
    m_stackedWidget = new QStackedWidget();

    // Setup pages
    setupBrowsePage();
    setupCreationPage();

    m_stackedWidget->addWidget(m_browsePage);
    m_stackedWidget->addWidget(m_creationPage);
    m_stackedWidget->setCurrentIndex(0);  // Start in browse mode

    mainLayout->addWidget(m_stackedWidget);
}

void DatumPanel::setupBrowsePage()
{
    m_browsePage = new QWidget();
    auto* layout = new QVBoxLayout(m_browsePage);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(8);

    // === Planes Group ===
    m_planesGroup = new QGroupBox(tr("Reference Planes"));
    auto* planesLayout = new QVBoxLayout(m_planesGroup);
    planesLayout->setContentsMargins(4, 8, 4, 4);
    planesLayout->setSpacing(4);

    // Plane list
    m_planeList = new QListWidget();
    m_planeList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_planeList->setMaximumHeight(150);
    planesLayout->addWidget(m_planeList);

    // Create plane button with menu
    auto* planeButtonLayout = new QHBoxLayout();

    m_createPlaneBtn = new QToolButton();
    m_createPlaneBtn->setText(tr("Create Plane"));
    m_createPlaneBtn->setPopupMode(QToolButton::InstantPopup);
    m_createPlaneBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);

    m_createPlaneMenu = new QMenu(m_createPlaneBtn);
    m_createPlaneMenu->addAction(tr("XY Plane (Top)"), this, &DatumPanel::onCreateXYPlane);
    m_createPlaneMenu->addAction(tr("XZ Plane (Front)"), this, &DatumPanel::onCreateXZPlane);
    m_createPlaneMenu->addAction(tr("YZ Plane (Right)"), this, &DatumPanel::onCreateYZPlane);
    m_createPlaneMenu->addSeparator();
    m_createPlaneMenu->addAction(tr("Offset from Plane..."), this, &DatumPanel::onCreateOffsetPlane);
    m_createPlaneMenu->addAction(tr("Midplane (2 Planes)..."), this, &DatumPanel::onStartMidplaneBetweenPlanes);
    m_createPlaneMenu->addAction(tr("From 2 Axes..."), this, &DatumPanel::onStartPlaneFrom2Axes);
    m_createPlaneMenu->addSeparator();
    m_createPlaneMenu->addAction(tr("From 3 Points..."), this, &DatumPanel::onStartPlaneFrom3Points);
    m_createPlaneMenu->addAction(tr("Midplane (2 Points)..."), this, &DatumPanel::onStartMidplane);
    m_createPlaneBtn->setMenu(m_createPlaneMenu);

    planeButtonLayout->addWidget(m_createPlaneBtn);
    planeButtonLayout->addStretch();

    planesLayout->addLayout(planeButtonLayout);
    layout->addWidget(m_planesGroup);

    // === Axes Group ===
    m_axesGroup = new QGroupBox(tr("Reference Axes"));
    auto* axesLayout = new QVBoxLayout(m_axesGroup);
    axesLayout->setContentsMargins(4, 8, 4, 4);
    axesLayout->setSpacing(4);

    // Axis list
    m_axisList = new QListWidget();
    m_axisList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_axisList->setMaximumHeight(100);
    axesLayout->addWidget(m_axisList);

    // Create axis button
    auto* axisButtonLayout = new QHBoxLayout();

    m_createAxisBtn = new QToolButton();
    m_createAxisBtn->setText(tr("Create Axis"));
    m_createAxisBtn->setPopupMode(QToolButton::InstantPopup);
    m_createAxisBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);

    m_createAxisMenu = new QMenu(m_createAxisBtn);
    m_createAxisMenu->addAction(tr("From 2 Points..."), this, &DatumPanel::onStartAxisFrom2Points);
    m_createAxisBtn->setMenu(m_createAxisMenu);

    axisButtonLayout->addWidget(m_createAxisBtn);
    axisButtonLayout->addStretch();

    axesLayout->addLayout(axisButtonLayout);
    layout->addWidget(m_axesGroup);

    // === Action Buttons ===
    auto* actionLayout = new QHBoxLayout();
    actionLayout->setSpacing(4);

    m_deleteBtn = new QPushButton(tr("Delete"));
    m_deleteBtn->setToolTip(tr("Delete selected plane/axis"));
    actionLayout->addWidget(m_deleteBtn);

    m_toggleVisBtn = new QPushButton(tr("Toggle Vis"));
    m_toggleVisBtn->setToolTip(tr("Toggle visibility of selected"));
    actionLayout->addWidget(m_toggleVisBtn);

    layout->addLayout(actionLayout);

    // === Mirror Button ===
    m_mirrorBtn = new QPushButton(tr("Mirror Tube with Selected Plane"));
    m_mirrorBtn->setToolTip(tr("Mirror the selected tube across the selected plane"));
    layout->addWidget(m_mirrorBtn);

    // === Show/Hide All ===
    auto* visLayout = new QHBoxLayout();

    m_showAllBtn = new QPushButton(tr("Show All"));
    m_showAllBtn->setToolTip(tr("Show all planes"));
    visLayout->addWidget(m_showAllBtn);

    m_hideAllBtn = new QPushButton(tr("Hide All"));
    m_hideAllBtn->setToolTip(tr("Hide all planes"));
    visLayout->addWidget(m_hideAllBtn);

    layout->addLayout(visLayout);
    layout->addStretch();
}

void DatumPanel::setupCreationPage()
{
    m_creationPage = new QWidget();
    auto* layout = new QVBoxLayout(m_creationPage);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // === Header Frame (SolidWorks style - OK/Cancel at top) ===
    m_headerFrame = new QFrame();
    m_headerFrame->setFrameStyle(QFrame::StyledPanel | QFrame::Raised);
    m_headerFrame->setStyleSheet(
        "QFrame { background-color: #E8E8E8; border: 1px solid #C0C0C0; }"
    );

    auto* headerLayout = new QHBoxLayout(m_headerFrame);
    headerLayout->setContentsMargins(8, 6, 8, 6);
    headerLayout->setSpacing(8);

    // OK button with green checkmark
    m_okBtn = new QToolButton();
    m_okBtn->setText(QString::fromUtf8("\u2713"));  // Unicode checkmark
    m_okBtn->setToolTip(tr("Confirm and create"));
    m_okBtn->setStyleSheet(
        "QToolButton {"
        "  background-color: #4CAF50;"
        "  color: white;"
        "  font-size: 16px;"
        "  font-weight: bold;"
        "  border-radius: 4px;"
        "  padding: 4px 12px;"
        "  min-width: 32px;"
        "}"
        "QToolButton:hover { background-color: #45a049; }"
        "QToolButton:disabled { background-color: #A5D6A7; }"
    );
    m_okBtn->setEnabled(false);
    headerLayout->addWidget(m_okBtn);

    // Cancel button with red X
    m_cancelBtn = new QToolButton();
    m_cancelBtn->setText(QString::fromUtf8("\u2715"));  // Unicode X mark
    m_cancelBtn->setToolTip(tr("Cancel"));
    m_cancelBtn->setStyleSheet(
        "QToolButton {"
        "  background-color: #f44336;"
        "  color: white;"
        "  font-size: 16px;"
        "  font-weight: bold;"
        "  border-radius: 4px;"
        "  padding: 4px 12px;"
        "  min-width: 32px;"
        "}"
        "QToolButton:hover { background-color: #da190b; }"
    );
    headerLayout->addWidget(m_cancelBtn);

    headerLayout->addSpacing(12);

    // Title label
    m_creationTitle = new QLabel();
    m_creationTitle->setStyleSheet("font-weight: bold; font-size: 12px; background: transparent; border: none;");
    headerLayout->addWidget(m_creationTitle, 1);  // Stretch

    layout->addWidget(m_headerFrame);

    // === Content area ===
    auto* contentWidget = new QWidget();
    auto* contentLayout = new QVBoxLayout(contentWidget);
    contentLayout->setContentsMargins(8, 8, 8, 8);
    contentLayout->setSpacing(8);

    // Instructions
    m_creationInstructions = new QLabel();
    m_creationInstructions->setWordWrap(true);
    m_creationInstructions->setStyleSheet(
        "color: #555;"
        "font-style: italic;"
        "padding: 4px;"
        "background-color: #FFF8E1;"
        "border: 1px solid #FFE082;"
        "border-radius: 4px;"
    );
    contentLayout->addWidget(m_creationInstructions);

    // === References Group (SolidWorks style) ===
    m_referencesGroup = new QGroupBox(tr("References"));
    m_referencesGroup->setStyleSheet(
        "QGroupBox {"
        "  font-weight: bold;"
        "  border: 1px solid #B0B0B0;"
        "  border-radius: 4px;"
        "  margin-top: 8px;"
        "  padding-top: 4px;"
        "}"
        "QGroupBox::title {"
        "  subcontrol-origin: margin;"
        "  left: 8px;"
        "  padding: 0 4px;"
        "}"
    );

    auto* refLayout = new QVBoxLayout(m_referencesGroup);
    refLayout->setContentsMargins(4, 12, 4, 4);
    refLayout->setSpacing(2);

    // QListWidget for reference items (compact, fixed height per item)
    m_referencesList = new QListWidget();
    m_referencesList->setFixedHeight(90);  // ~3 items visible
    m_referencesList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_referencesList->setStyleSheet(
        "QListWidget {"
        "  border: 1px solid #C0C0C0;"
        "  border-radius: 2px;"
        "}"
        "QListWidget::item {"
        "  padding: 4px 8px;"
        "  border-bottom: 1px solid #E0E0E0;"
        "}"
        "QListWidget::item:selected {"
        "  background-color: #BBDEFB;"  // Light blue for active
        "  color: black;"
        "}"
    );
    refLayout->addWidget(m_referencesList);

    contentLayout->addWidget(m_referencesGroup);

    // === Offset Distance Group ===
    m_offsetGroup = new QGroupBox(tr("Offset Distance"));
    m_offsetGroup->setStyleSheet(
        "QGroupBox {"
        "  font-weight: bold;"
        "  border: 1px solid #B0B0B0;"
        "  border-radius: 4px;"
        "  margin-top: 8px;"
        "  padding-top: 4px;"
        "}"
        "QGroupBox::title {"
        "  subcontrol-origin: margin;"
        "  left: 8px;"
        "  padding: 0 4px;"
        "}"
    );

    auto* offsetLayout = new QHBoxLayout(m_offsetGroup);
    offsetLayout->setContentsMargins(8, 16, 8, 8);

    m_offsetSpin = new QDoubleSpinBox();
    m_offsetSpin->setRange(-10000, 10000);
    m_offsetSpin->setValue(50.0);
    m_offsetSpin->setSuffix(" mm");
    m_offsetSpin->setDecimals(2);
    m_offsetSpin->setStyleSheet("padding: 4px;");
    offsetLayout->addWidget(m_offsetSpin);

    contentLayout->addWidget(m_offsetGroup);
    m_offsetGroup->hide();

    contentLayout->addStretch();

    layout->addWidget(contentWidget, 1);

    // Legacy widgets - hidden but kept for compatibility
    for (int i = 0; i < MAX_SELECTION_POINTS; ++i) {
        m_selectionBoxes[i] = nullptr;
        m_selectionLabels[i] = nullptr;
        m_selectionEdits[i] = nullptr;
        m_clearBtns[i] = nullptr;
    }
    m_confirmBtn = nullptr;
}

void DatumPanel::setupConnections()
{
    // List selection
    connect(m_planeList, &QListWidget::itemSelectionChanged,
            this, &DatumPanel::onPlaneListSelectionChanged);
    connect(m_axisList, &QListWidget::itemSelectionChanged,
            this, &DatumPanel::onAxisListSelectionChanged);
    connect(m_planeList, &QListWidget::itemDoubleClicked,
            this, &DatumPanel::onPlaneItemDoubleClicked);

    // Action buttons
    connect(m_deleteBtn, &QPushButton::clicked, this, &DatumPanel::onDeleteSelected);
    connect(m_toggleVisBtn, &QPushButton::clicked, this, &DatumPanel::onToggleVisibility);
    connect(m_mirrorBtn, &QPushButton::clicked, this, &DatumPanel::onMirrorWithSelected);
    connect(m_showAllBtn, &QPushButton::clicked, this, &DatumPanel::onShowAllPlanes);
    connect(m_hideAllBtn, &QPushButton::clicked, this, &DatumPanel::onHideAllPlanes);

    // Creation mode buttons
    connect(m_okBtn, &QToolButton::clicked, this, &DatumPanel::onConfirmCreation);
    connect(m_cancelBtn, &QToolButton::clicked, this, &DatumPanel::onCancelCreation);

    // References list - click to select active slot
    connect(m_referencesList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        int row = m_referencesList->row(item);
        if (row >= 0 && row < m_requiredPoints) {
            m_activeSelectionIndex = row;
            updateSelectionBoxes();
        }
    });
}

void DatumPanel::setDatumManager(DatumManager* manager)
{
    if (m_datumManager) {
        disconnect(m_datumManager, nullptr, this, nullptr);
    }

    m_datumManager = manager;

    if (m_datumManager) {
        connect(m_datumManager, &DatumManager::planeCreated,
                this, &DatumPanel::onPlaneCreated);
        connect(m_datumManager, &DatumManager::planeRemoved,
                this, &DatumPanel::onPlaneRemoved);
        connect(m_datumManager, &DatumManager::axisCreated,
                this, &DatumPanel::onAxisCreated);
        connect(m_datumManager, &DatumManager::axisRemoved,
                this, &DatumPanel::onAxisRemoved);

        refreshLists();
    }
}

void DatumPanel::setDatumVisualizer(DatumVisualizer* visualizer)
{
    m_datumVisualizer = visualizer;
}

int DatumPanel::selectedPlaneId() const
{
    auto items = m_planeList->selectedItems();
    if (items.isEmpty()) return -1;
    return items.first()->data(Qt::UserRole).toInt();
}

int DatumPanel::selectedAxisId() const
{
    auto items = m_axisList->selectedItems();
    if (items.isEmpty()) return -1;
    return items.first()->data(Qt::UserRole).toInt();
}

bool DatumPanel::isInCreationMode() const
{
    return m_stackedWidget->currentIndex() == 1;
}

int DatumPanel::pointsNeeded() const
{
    if (!isInCreationMode()) return 0;
    return m_requiredPoints - static_cast<int>(m_pickedPoints.size());
}

void DatumPanel::refreshLists()
{
    m_planeList->clear();
    m_axisList->clear();

    if (!m_datumManager) return;

    // Add planes
    for (const auto& plane : m_datumManager->planes()) {
        auto* item = new QListWidgetItem(plane.name);
        item->setData(Qt::UserRole, plane.id);

        // Add visibility indicator
        if (!plane.isVisible) {
            item->setForeground(Qt::gray);
        }

        // Add locked indicator
        if (plane.isLocked) {
            item->setText(plane.name + " [Locked]");
        }

        m_planeList->addItem(item);
    }

    // Add axes
    for (const auto& axis : m_datumManager->axes()) {
        auto* item = new QListWidgetItem(axis.name);
        item->setData(Qt::UserRole, axis.id);

        if (!axis.isVisible) {
            item->setForeground(Qt::gray);
        }

        m_axisList->addItem(item);
    }

    updateButtonStates();
}

// === Mode Switching ===

void DatumPanel::enterBrowseMode()
{
    m_creationMode = DatumCreationMode::None;
    m_requiredPoints = 0;
    m_pickedPoints.clear();
    m_pickedPlaneIds.clear();
    m_pickedAxisIds.clear();
    m_basePlaneIdForOffset = -1;

    m_stackedWidget->setCurrentIndex(0);

    // Hide picked points visualization
    if (m_datumVisualizer) {
        m_datumVisualizer->hidePickedPoints();
    }

    emit hidePreviewRequested();
    emit pickingModeExited();
    emit planePickingModeExited();
    emit axisPickingModeExited();
}

void DatumPanel::enterCreationMode(DatumCreationMode mode, int requiredPoints, const QString& title)
{
    m_creationMode = mode;
    m_requiredPoints = requiredPoints;
    m_pickedPoints.clear();
    m_pickedPoints.reserve(requiredPoints);
    m_pickedPlaneIds.clear();
    m_pickedAxisIds.clear();
    m_activeSelectionIndex = 0;

    // Update UI
    m_creationTitle->setText(title);

    QString instructions;
    switch (mode) {
        case DatumCreationMode::PlaneFrom3Points:
            instructions = tr("Click on the mesh to pick 3 points. The plane will pass through all 3 points.");
            break;
        case DatumCreationMode::Midplane2Points:
            instructions = tr("Click on the mesh to pick 2 points. The plane will be perpendicular at the midpoint.");
            break;
        case DatumCreationMode::Midplane2Planes:
            instructions = tr("Click on 2 planes in the 3D view. The midplane will be created between them.");
            break;
        case DatumCreationMode::AxisFrom2Points:
            instructions = tr("Click on the mesh to pick 2 points. The axis will pass through both points.");
            break;
        case DatumCreationMode::OffsetPlane:
            instructions = tr("Click on an existing plane in the 3D view to select it as base plane.");
            break;
        case DatumCreationMode::PlaneFrom2Axes:
            instructions = tr("Select 2 axes from the list. The plane will contain both axes.");
            break;
        default:
            break;
    }
    m_creationInstructions->setText(instructions);

    // Populate references list with empty slots
    m_referencesList->clear();
    QStringList referenceNames;
    if (mode == DatumCreationMode::PlaneFrom3Points) {
        referenceNames << tr("First Reference") << tr("Second Reference") << tr("Third Reference");
    } else if (mode == DatumCreationMode::Midplane2Points) {
        referenceNames << tr("First Point") << tr("Second Point");
    } else if (mode == DatumCreationMode::Midplane2Planes) {
        referenceNames << tr("First Plane") << tr("Second Plane");
    } else if (mode == DatumCreationMode::AxisFrom2Points) {
        referenceNames << tr("Start Point") << tr("End Point");
    } else if (mode == DatumCreationMode::OffsetPlane) {
        referenceNames << tr("Base Plane");
    } else if (mode == DatumCreationMode::PlaneFrom2Axes) {
        referenceNames << tr("First Axis") << tr("Second Axis");
    }

    for (int i = 0; i < requiredPoints && i < referenceNames.size(); ++i) {
        auto* item = new QListWidgetItem(referenceNames[i] + ": " + tr("<click to pick>"));
        item->setData(Qt::UserRole, i);  // Store index
        m_referencesList->addItem(item);
    }

    // Select first item as active
    if (m_referencesList->count() > 0) {
        m_referencesList->setCurrentRow(0);
    }

    // Show/hide groups
    m_referencesGroup->setVisible(requiredPoints > 0);
    m_offsetGroup->setVisible(mode == DatumCreationMode::OffsetPlane);

    updateSelectionBoxes();
    // NOTE: Don't override m_okBtn state here - updateSelectionBoxes() handles it correctly
    // For OffsetPlane mode, the button should be enabled immediately

    m_stackedWidget->setCurrentIndex(1);

    // Emit appropriate picking mode signal
    if (mode == DatumCreationMode::OffsetPlane || mode == DatumCreationMode::Midplane2Planes) {
        emit planePickingModeEntered();
    } else if (mode == DatumCreationMode::PlaneFrom2Axes) {
        emit axisPickingModeEntered();
    } else {
        emit pickingModeEntered();
    }
}

void DatumPanel::updateSelectionBoxes()
{
    // Special handling for OffsetPlane - shows plane name, not coordinates
    if (m_creationMode == DatumCreationMode::OffsetPlane) {
        if (m_referencesList->count() > 0) {
            QListWidgetItem* item = m_referencesList->item(0);
            if (item) {
                if (m_basePlaneIdForOffset >= 0 && m_datumManager) {
                    // Plane is picked - show plane name
                    const auto* plane = m_datumManager->getPlane(m_basePlaneIdForOffset);
                    QString planeName = plane ? plane->name : tr("Plane %1").arg(m_basePlaneIdForOffset);
                    item->setText(QString::fromUtf8("\u2713 ") + tr("Base Plane") + ": " + planeName);
                    item->setBackground(QBrush(QColor("#C8E6C9")));  // Light green
                    item->setForeground(QBrush(Qt::black));

                    // Update instructions
                    m_creationInstructions->setText(tr("Adjust offset distance and click OK to create."));
                } else {
                    // Waiting for plane pick
                    item->setText(QString::fromUtf8("\u2192 ") + tr("Base Plane") + ": " + tr("<click plane in 3D view>"));
                    item->setBackground(QBrush(QColor("#BBDEFB")));  // Light blue - ACTIVE
                    item->setForeground(QBrush(Qt::black));
                }
            }
        }

        // Enable OK only when plane is selected
        m_okBtn->setEnabled(m_basePlaneIdForOffset >= 0);
        return;
    }

    // Special handling for Midplane2Planes - shows plane names
    if (m_creationMode == DatumCreationMode::Midplane2Planes) {
        QStringList labels = {tr("First Plane"), tr("Second Plane")};

        for (int i = 0; i < m_referencesList->count() && i < 2; ++i) {
            QListWidgetItem* item = m_referencesList->item(i);
            if (!item) continue;

            if (i < static_cast<int>(m_pickedPlaneIds.size())) {
                // Plane is picked - show plane name
                int planeId = m_pickedPlaneIds[i];
                const auto* plane = m_datumManager ? m_datumManager->getPlane(planeId) : nullptr;
                QString planeName = plane ? plane->name : tr("Plane %1").arg(planeId);
                item->setText(QString::fromUtf8("\u2713 ") + labels[i] + ": " + planeName);
                item->setBackground(QBrush(QColor("#C8E6C9")));  // Light green
                item->setForeground(QBrush(Qt::black));
            } else if (i == static_cast<int>(m_pickedPlaneIds.size())) {
                // Next plane to pick - active state
                item->setText(QString::fromUtf8("\u2192 ") + labels[i] + ": " + tr("<click plane in 3D view>"));
                item->setBackground(QBrush(QColor("#BBDEFB")));  // Light blue - ACTIVE
                item->setForeground(QBrush(Qt::black));
            } else {
                // Waiting
                item->setText("   " + labels[i] + ": " + tr("<waiting>"));
                item->setBackground(QBrush(Qt::white));
                item->setForeground(QBrush(Qt::gray));
            }
        }

        // Enable OK when both planes are selected
        bool allPlanesCollected = static_cast<int>(m_pickedPlaneIds.size()) >= 2;
        if (allPlanesCollected) {
            m_creationInstructions->setText(tr("Click OK to create midplane between the two planes."));
        }
        m_okBtn->setEnabled(allPlanesCollected);
        return;
    }

    // Special handling for PlaneFrom2Axes - shows axis names
    if (m_creationMode == DatumCreationMode::PlaneFrom2Axes) {
        QStringList labels = {tr("First Axis"), tr("Second Axis")};

        for (int i = 0; i < m_referencesList->count() && i < 2; ++i) {
            QListWidgetItem* item = m_referencesList->item(i);
            if (!item) continue;

            if (i < static_cast<int>(m_pickedAxisIds.size())) {
                // Axis is picked - show axis name
                int axisId = m_pickedAxisIds[i];
                const auto* axis = m_datumManager ? m_datumManager->getAxis(axisId) : nullptr;
                QString axisName = axis ? axis->name : tr("Axis %1").arg(axisId);
                item->setText(QString::fromUtf8("\u2713 ") + labels[i] + ": " + axisName);
                item->setBackground(QBrush(QColor("#C8E6C9")));  // Light green
                item->setForeground(QBrush(Qt::black));
            } else if (i == static_cast<int>(m_pickedAxisIds.size())) {
                // Next axis to pick - active state
                item->setText(QString::fromUtf8("\u2192 ") + labels[i] + ": " + tr("<select axis from list>"));
                item->setBackground(QBrush(QColor("#BBDEFB")));  // Light blue - ACTIVE
                item->setForeground(QBrush(Qt::black));
            } else {
                // Waiting
                item->setText("   " + labels[i] + ": " + tr("<waiting>"));
                item->setBackground(QBrush(Qt::white));
                item->setForeground(QBrush(Qt::gray));
            }
        }

        // Enable OK when both axes are selected
        bool allAxesCollected = static_cast<int>(m_pickedAxisIds.size()) >= 2;
        if (allAxesCollected) {
            m_creationInstructions->setText(tr("Click OK to create plane containing both axes."));
        }
        m_okBtn->setEnabled(allAxesCollected);
        return;
    }

    // Update the references list items for point-based modes
    QStringList referenceNames;
    if (m_creationMode == DatumCreationMode::PlaneFrom3Points) {
        referenceNames << tr("First Reference") << tr("Second Reference") << tr("Third Reference");
    } else if (m_creationMode == DatumCreationMode::Midplane2Points) {
        referenceNames << tr("First Point") << tr("Second Point");
    } else if (m_creationMode == DatumCreationMode::AxisFrom2Points) {
        referenceNames << tr("Start Point") << tr("End Point");
    }

    for (int i = 0; i < m_referencesList->count(); ++i) {
        QListWidgetItem* item = m_referencesList->item(i);
        if (!item) continue;

        QString label = (i < referenceNames.size()) ? referenceNames[i] : tr("Point %1").arg(i + 1);

        if (i < static_cast<int>(m_pickedPoints.size())) {
            // Point is picked - show coordinates with checkmark
            QString coordStr = formatPoint(m_pickedPoints[i]);
            item->setText(QString::fromUtf8("\u2713 ") + label + ": " + coordStr);
            item->setBackground(QBrush(QColor("#C8E6C9")));  // Light green
            item->setForeground(QBrush(Qt::black));
        } else if (i == static_cast<int>(m_pickedPoints.size())) {
            // Next point to pick - active state
            item->setText(QString::fromUtf8("\u2192 ") + label + ": " + tr("<click to pick>"));
            item->setBackground(QBrush(QColor("#BBDEFB")));  // Light blue - ACTIVE
            item->setForeground(QBrush(Qt::black));
            m_activeSelectionIndex = i;
        } else {
            // Future point - waiting
            item->setText("   " + label + ": " + tr("<waiting>"));
            item->setBackground(QBrush(Qt::white));
            item->setForeground(QBrush(Qt::gray));
        }
    }

    // Enable OK when all points collected
    bool allPointsCollected = static_cast<int>(m_pickedPoints.size()) >= m_requiredPoints;
    m_okBtn->setEnabled(allPointsCollected);
}

QString DatumPanel::formatPoint(const gp_Pnt& pt) const
{
    return QString("(%1, %2, %3)")
        .arg(pt.X(), 0, 'f', 2)
        .arg(pt.Y(), 0, 'f', 2)
        .arg(pt.Z(), 0, 'f', 2);
}

// === Point Picking ===

void DatumPanel::onPointPicked(double x, double y, double z)
{
    if (!isInCreationMode()) return;
    if (m_creationMode == DatumCreationMode::OffsetPlane) return;  // No point picking for offset
    if (m_creationMode == DatumCreationMode::Midplane2Planes) return;  // No point picking for midplane
    if (m_creationMode == DatumCreationMode::PlaneFrom2Axes) return;  // No point picking for plane from axes

    if (static_cast<int>(m_pickedPoints.size()) >= m_requiredPoints) {
        return;  // Already have enough points
    }

    gp_Pnt newPoint(x, y, z);
    m_pickedPoints.push_back(newPoint);

    // Visualize picked points
    if (m_datumVisualizer) {
        std::vector<std::array<double, 3>> pointsArray;
        for (const auto& pt : m_pickedPoints) {
            pointsArray.push_back({pt.X(), pt.Y(), pt.Z()});
        }
        m_datumVisualizer->showPickedPoints(pointsArray);
    }

    updateSelectionBoxes();
    tryShowPreview();
}

void DatumPanel::onPlanePicked(int planeId)
{
    if (!isInCreationMode()) return;
    if (planeId < 0) return;

    // Handle OffsetPlane mode
    if (m_creationMode == DatumCreationMode::OffsetPlane) {
        m_basePlaneIdForOffset = planeId;

        // Highlight the picked plane
        if (m_datumVisualizer) {
            m_datumVisualizer->highlightPlane(planeId);
        }

        updateSelectionBoxes();

        // Exit plane picking mode, now user just needs to set offset and click OK
        emit planePickingModeExited();
        return;
    }

    // Handle Midplane2Planes mode
    if (m_creationMode == DatumCreationMode::Midplane2Planes) {
        // Don't add duplicate planes
        for (int id : m_pickedPlaneIds) {
            if (id == planeId) return;
        }

        // Add to picked planes (max 2)
        if (static_cast<int>(m_pickedPlaneIds.size()) < 2) {
            m_pickedPlaneIds.push_back(planeId);

            // Highlight the picked plane
            if (m_datumVisualizer) {
                m_datumVisualizer->highlightPlane(planeId);
            }

            updateSelectionBoxes();

            // If both planes collected, exit plane picking mode
            if (static_cast<int>(m_pickedPlaneIds.size()) >= 2) {
                emit planePickingModeExited();
            }
        }
        return;
    }
}

void DatumPanel::onAxisPicked(int axisId)
{
    if (!isInCreationMode()) return;
    if (axisId < 0) return;

    // Handle PlaneFrom2Axes mode
    if (m_creationMode == DatumCreationMode::PlaneFrom2Axes) {
        // Don't add duplicate axes
        for (int id : m_pickedAxisIds) {
            if (id == axisId) return;
        }

        // Add to picked axes (max 2)
        if (static_cast<int>(m_pickedAxisIds.size()) < 2) {
            m_pickedAxisIds.push_back(axisId);

            // Highlight the picked axis
            if (m_datumVisualizer) {
                m_datumVisualizer->highlightAxis(axisId);
            }

            updateSelectionBoxes();

            // If both axes collected, exit axis picking mode
            if (static_cast<int>(m_pickedAxisIds.size()) >= 2) {
                emit axisPickingModeExited();
            }
        }
        return;
    }
}

void DatumPanel::onPickedPointDragged(int index, double x, double y, double z)
{
    if (!isInCreationMode()) return;
    if (index < 0 || index >= static_cast<int>(m_pickedPoints.size())) return;

    // Update the picked point position
    m_pickedPoints[index].SetCoord(x, y, z);

    // Update selection boxes to show new coordinates
    updateSelectionBoxes();

    // Update preview if we have enough points
    tryShowPreview();
}

void DatumPanel::tryShowPreview()
{
    // Only show preview when we have enough points for a plane
    if (m_creationMode == DatumCreationMode::PlaneFrom3Points &&
        m_pickedPoints.size() >= 3) {
        emit previewPlaneRequested(m_pickedPoints[0], m_pickedPoints[1], m_pickedPoints[2]);
    }
    else if (m_creationMode == DatumCreationMode::Midplane2Points &&
             m_pickedPoints.size() >= 2) {
        // For midplane, create a preview at the midpoint
        gp_Pnt midpoint(
            (m_pickedPoints[0].X() + m_pickedPoints[1].X()) / 2.0,
            (m_pickedPoints[0].Y() + m_pickedPoints[1].Y()) / 2.0,
            (m_pickedPoints[0].Z() + m_pickedPoints[1].Z()) / 2.0
        );
        // Create perpendicular plane - use arbitrary third point for preview
        gp_Pnt p3(midpoint.X() + 100, midpoint.Y(), midpoint.Z());
        emit previewPlaneRequested(m_pickedPoints[0], m_pickedPoints[1], p3);
    }
}

void DatumPanel::onClearPoint(int index)
{
    if (index < 0 || index >= static_cast<int>(m_pickedPoints.size())) return;

    // Remove this point and all subsequent points
    m_pickedPoints.resize(index);
    updateSelectionBoxes();
    emit hidePreviewRequested();
}

// === Creation Actions (start picking mode) ===

void DatumPanel::onCreateXYPlane()
{
    if (!m_datumManager) return;

    bool ok;
    double offset = QInputDialog::getDouble(this, tr("XY Plane"),
        tr("Z offset (0 for origin):"), 0.0, -10000, 10000, 2, &ok);

    if (ok) {
        m_datumManager->createPlaneFromStandard(
            offset == 0.0 ? StandardPlane::XY : StandardPlane::XY_Offset, offset);
    }
}

void DatumPanel::onCreateXZPlane()
{
    if (!m_datumManager) return;

    bool ok;
    double offset = QInputDialog::getDouble(this, tr("XZ Plane"),
        tr("Y offset (0 for origin):"), 0.0, -10000, 10000, 2, &ok);

    if (ok) {
        m_datumManager->createPlaneFromStandard(
            offset == 0.0 ? StandardPlane::XZ : StandardPlane::XZ_Offset, offset);
    }
}

void DatumPanel::onCreateYZPlane()
{
    if (!m_datumManager) return;

    bool ok;
    double offset = QInputDialog::getDouble(this, tr("YZ Plane"),
        tr("X offset (0 for origin):"), 0.0, -10000, 10000, 2, &ok);

    if (ok) {
        m_datumManager->createPlaneFromStandard(
            offset == 0.0 ? StandardPlane::YZ : StandardPlane::YZ_Offset, offset);
    }
}

void DatumPanel::onCreateOffsetPlane()
{
    if (!m_datumManager) return;

    // Reset base plane - will be set when user clicks on a plane in 3D view
    m_basePlaneIdForOffset = -1;

    // Enter creation mode - user will pick a plane from 3D view
    enterCreationMode(DatumCreationMode::OffsetPlane, 1, tr("Create Offset Plane"));

    // Emit signal to enable plane picking in VTK
    emit planePickingModeEntered();
}

void DatumPanel::onStartPlaneFrom3Points()
{
    enterCreationMode(DatumCreationMode::PlaneFrom3Points, 3, tr("Create Plane from 3 Points"));
}

void DatumPanel::onStartMidplane()
{
    enterCreationMode(DatumCreationMode::Midplane2Points, 2, tr("Create Midplane (2 Points)"));
}

void DatumPanel::onStartMidplaneBetweenPlanes()
{
    enterCreationMode(DatumCreationMode::Midplane2Planes, 2, tr("Create Midplane (2 Planes)"));
}

void DatumPanel::onStartAxisFrom2Points()
{
    enterCreationMode(DatumCreationMode::AxisFrom2Points, 2, tr("Create Axis from 2 Points"));
}

void DatumPanel::onStartPlaneFrom2Axes()
{
    // Check if we have at least 2 axes
    if (!m_datumManager || m_datumManager->axisCount() < 2) {
        QMessageBox::information(this, tr("Create Plane from 2 Axes"),
            tr("Please create at least 2 axes first."));
        return;
    }
    enterCreationMode(DatumCreationMode::PlaneFrom2Axes, 2, tr("Create Plane from 2 Axes"));
}

// === Confirm/Cancel ===

void DatumPanel::onConfirmCreation()
{
    createDatumFromPoints();
    enterBrowseMode();
}

void DatumPanel::onCancelCreation()
{
    cancelCreation();
}

void DatumPanel::cancelCreation()
{
    enterBrowseMode();
}

void DatumPanel::createDatumFromPoints()
{
    if (!m_datumManager) return;

    int resultId = -1;

    switch (m_creationMode) {
        case DatumCreationMode::PlaneFrom3Points:
            if (m_pickedPoints.size() >= 3) {
                resultId = m_datumManager->createPlaneFrom3Points(
                    m_pickedPoints[0], m_pickedPoints[1], m_pickedPoints[2]);
                if (resultId < 0) {
                    QMessageBox::warning(this, tr("Error"),
                        tr("Failed to create plane. Points may be collinear."));
                }
            }
            break;

        case DatumCreationMode::Midplane2Points:
            if (m_pickedPoints.size() >= 2) {
                resultId = m_datumManager->createMidplane(
                    m_pickedPoints[0], m_pickedPoints[1]);
            }
            break;

        case DatumCreationMode::AxisFrom2Points:
            if (m_pickedPoints.size() >= 2) {
                resultId = m_datumManager->createAxisFrom2Points(
                    m_pickedPoints[0], m_pickedPoints[1]);
            }
            break;

        case DatumCreationMode::OffsetPlane:
            if (m_basePlaneIdForOffset >= 0) {
                resultId = m_datumManager->createOffsetPlane(
                    m_basePlaneIdForOffset, m_offsetSpin->value());
            }
            break;

        case DatumCreationMode::Midplane2Planes:
            if (m_pickedPlaneIds.size() >= 2) {
                resultId = m_datumManager->createMidplaneBetweenPlanes(
                    m_pickedPlaneIds[0], m_pickedPlaneIds[1]);
                if (resultId < 0) {
                    QMessageBox::warning(this, tr("Error"),
                        tr("Failed to create midplane. Planes may not be parallel."));
                }
            }
            break;

        case DatumCreationMode::PlaneFrom2Axes:
            if (m_pickedAxisIds.size() >= 2) {
                resultId = m_datumManager->createPlaneFrom2Axes(
                    m_pickedAxisIds[0], m_pickedAxisIds[1]);
                if (resultId < 0) {
                    QMessageBox::warning(this, tr("Error"),
                        tr("Failed to create plane. Axes may be parallel."));
                }
            }
            break;

        default:
            break;
    }

    if (resultId >= 0) {
        // Success - will refresh via signal
    }
}

// === List Selection ===

void DatumPanel::onPlaneListSelectionChanged()
{
    int id = selectedPlaneId();

    // Clear axis selection
    m_axisList->clearSelection();

    // Update visualizer highlight
    if (m_datumVisualizer) {
        m_datumVisualizer->highlightPlane(id);
    }

    updateButtonStates();
    emit planeSelected(id);
}

void DatumPanel::onAxisListSelectionChanged()
{
    int id = selectedAxisId();

    // Clear plane selection
    m_planeList->clearSelection();

    if (m_datumVisualizer) {
        m_datumVisualizer->highlightAxis(id);
    }

    updateButtonStates();
    emit axisSelected(id);
}

void DatumPanel::onPlaneItemDoubleClicked(QListWidgetItem* item)
{
    Q_UNUSED(item);
    // Toggle visibility on double-click
    onToggleVisibility();
}

// === Action Slots ===

void DatumPanel::onDeleteSelected()
{
    if (!m_datumManager) return;

    int planeId = selectedPlaneId();
    int axisId = selectedAxisId();

    if (planeId >= 0) {
        const DatumPlane* plane = m_datumManager->getPlane(planeId);
        if (plane && plane->isLocked) {
            QMessageBox::warning(this, tr("Cannot Delete"),
                tr("Standard planes cannot be deleted."));
            return;
        }
        m_datumManager->removePlane(planeId);
    } else if (axisId >= 0) {
        m_datumManager->removeAxis(axisId);
    }
}

void DatumPanel::onToggleVisibility()
{
    if (!m_datumManager) return;

    int planeId = selectedPlaneId();
    int axisId = selectedAxisId();

    if (planeId >= 0) {
        const DatumPlane* plane = m_datumManager->getPlane(planeId);
        if (plane) {
            m_datumManager->setPlaneVisible(planeId, !plane->isVisible);
            refreshLists();
        }
    } else if (axisId >= 0) {
        const DatumAxis* axis = m_datumManager->getAxis(axisId);
        if (axis) {
            m_datumManager->setAxisVisible(axisId, !axis->isVisible);
            refreshLists();
        }
    }
}

void DatumPanel::onMirrorWithSelected()
{
    int planeId = selectedPlaneId();
    if (planeId < 0) {
        QMessageBox::information(this, tr("Mirror"),
            tr("Please select a plane to mirror with."));
        return;
    }

    emit mirrorWithPlaneRequested(planeId);
}

void DatumPanel::onShowAllPlanes()
{
    if (m_datumManager) {
        m_datumManager->setAllPlanesVisible(true);
        refreshLists();
    }
}

void DatumPanel::onHideAllPlanes()
{
    if (m_datumManager) {
        m_datumManager->setAllPlanesVisible(false);
        refreshLists();
    }
}

// === Manager Signal Handlers ===

void DatumPanel::onPlaneCreated(int id)
{
    Q_UNUSED(id);
    refreshLists();
}

void DatumPanel::onPlaneRemoved(int id)
{
    Q_UNUSED(id);
    refreshLists();
}

void DatumPanel::onAxisCreated(int id)
{
    Q_UNUSED(id);
    refreshLists();
}

void DatumPanel::onAxisRemoved(int id)
{
    Q_UNUSED(id);
    refreshLists();
}

// === Private ===

void DatumPanel::updateButtonStates()
{
    bool hasPlaneSelection = selectedPlaneId() >= 0;
    bool hasAxisSelection = selectedAxisId() >= 0;
    bool hasSelection = hasPlaneSelection || hasAxisSelection;

    m_deleteBtn->setEnabled(hasSelection);
    m_toggleVisBtn->setEnabled(hasSelection);
    m_mirrorBtn->setEnabled(hasPlaneSelection);

    // Check if selected plane is locked
    if (hasPlaneSelection && m_datumManager) {
        const DatumPlane* plane = m_datumManager->getPlane(selectedPlaneId());
        m_deleteBtn->setEnabled(plane && !plane->isLocked);
    }
}
