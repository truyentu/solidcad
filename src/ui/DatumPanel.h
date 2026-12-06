/**
 * @file DatumPanel.h
 * @brief UI panel for managing datum geometry (planes, axes)
 *
 * SolidWorks Property Manager style with:
 * - Browse Mode: List existing planes/axes
 * - Creation Mode: Selection boxes for picking points
 * - Live preview before committing
 */

#pragma once

#include <QWidget>
#include <QVector3D>
#include <gp_Pnt.hxx>

class DatumManager;
class DatumVisualizer;
class QStackedWidget;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QToolButton;
class QMenu;
class QGroupBox;
class QLabel;
class QDoubleSpinBox;
class QCheckBox;
class QLineEdit;
class QFrame;

/**
 * @enum DatumCreationMode
 * @brief Type of datum being created
 */
enum class DatumCreationMode {
    None,
    PlaneFrom3Points,
    Midplane2Points,
    Midplane2Planes,    // Midplane between 2 existing planes
    AxisFrom2Points,
    OffsetPlane,
    PlaneFrom2Axes      // Plane from 2 intersecting axes
};

/**
 * @class DatumPanel
 * @brief SolidWorks-style Property Manager for datum geometry
 */
class DatumPanel : public QWidget
{
    Q_OBJECT

public:
    explicit DatumPanel(QWidget* parent = nullptr);
    ~DatumPanel() override;

    /**
     * @brief Set the datum manager
     */
    void setDatumManager(DatumManager* manager);

    /**
     * @brief Set the datum visualizer for highlight sync and preview
     */
    void setDatumVisualizer(DatumVisualizer* visualizer);

    /**
     * @brief Get currently selected plane ID
     * @return Plane ID or -1 if none selected
     */
    int selectedPlaneId() const;

    /**
     * @brief Get currently selected axis ID
     * @return Axis ID or -1 if none selected
     */
    int selectedAxisId() const;

    /**
     * @brief Check if currently in creation mode (picking points)
     */
    bool isInCreationMode() const;

    /**
     * @brief Get the current creation mode type
     */
    DatumCreationMode creationMode() const { return m_creationMode; }

    /**
     * @brief Get number of points still needed for current creation
     */
    int pointsNeeded() const;

signals:
    /**
     * @brief Emitted when a plane is selected in browse mode
     */
    void planeSelected(int id);

    /**
     * @brief Emitted when an axis is selected
     */
    void axisSelected(int id);

    /**
     * @brief Emitted when user requests to mirror with selected plane
     */
    void mirrorWithPlaneRequested(int planeId);

    /**
     * @brief Emitted when entering creation mode - VTK should enable point picking
     */
    void pickingModeEntered();

    /**
     * @brief Emitted when exiting creation mode - VTK should disable point picking
     */
    void pickingModeExited();

    /**
     * @brief Emitted when plane picking mode is needed (for offset plane)
     */
    void planePickingModeEntered();

    /**
     * @brief Emitted when plane picking mode ends
     */
    void planePickingModeExited();

    /**
     * @brief Emitted when axis picking mode is needed (for plane from 2 axes)
     */
    void axisPickingModeEntered();

    /**
     * @brief Emitted when axis picking mode ends
     */
    void axisPickingModeExited();

    /**
     * @brief Emitted when preview plane should be shown/updated
     */
    void previewPlaneRequested(const gp_Pnt& p1, const gp_Pnt& p2, const gp_Pnt& p3);

    /**
     * @brief Emitted when preview should be hidden
     */
    void hidePreviewRequested();

public slots:
    /**
     * @brief Called when a point is picked from VTK viewer
     * @param x, y, z World coordinates of picked point
     */
    void onPointPicked(double x, double y, double z);

    /**
     * @brief Called when a plane is picked from VTK viewer (for offset plane mode)
     * @param planeId The ID of the picked plane
     */
    void onPlanePicked(int planeId);

    /**
     * @brief Called when an axis is picked from VTK viewer (for plane from 2 axes)
     * @param axisId The ID of the picked axis
     */
    void onAxisPicked(int axisId);

    /**
     * @brief Called when a picked point is dragged (for datum creation mode)
     * @param index The index of the point being dragged
     * @param x, y, z New world coordinates
     */
    void onPickedPointDragged(int index, double x, double y, double z);

    /**
     * @brief Refresh the plane/axis lists from manager
     */
    void refreshLists();

    /**
     * @brief Cancel current creation and return to browse mode
     */
    void cancelCreation();

private slots:
    // Creation actions (start picking mode)
    void onCreateXYPlane();
    void onCreateXZPlane();
    void onCreateYZPlane();
    void onCreateOffsetPlane();
    void onStartPlaneFrom3Points();
    void onStartMidplane();
    void onStartMidplaneBetweenPlanes();
    void onStartAxisFrom2Points();
    void onStartPlaneFrom2Axes();

    // Creation mode actions
    void onConfirmCreation();
    void onCancelCreation();
    void onClearPoint(int index);

    // List selection
    void onPlaneListSelectionChanged();
    void onAxisListSelectionChanged();
    void onPlaneItemDoubleClicked(QListWidgetItem* item);

    // Actions
    void onDeleteSelected();
    void onToggleVisibility();
    void onMirrorWithSelected();
    void onShowAllPlanes();
    void onHideAllPlanes();

    // Manager signals
    void onPlaneCreated(int id);
    void onPlaneRemoved(int id);
    void onAxisCreated(int id);
    void onAxisRemoved(int id);

private:
    void setupUI();
    void setupBrowsePage();
    void setupCreationPage();
    void setupConnections();
    void updateButtonStates();

    /**
     * @brief Switch to browse mode (page 0)
     */
    void enterBrowseMode();

    /**
     * @brief Switch to creation mode (page 1)
     * @param mode Type of datum to create
     * @param requiredPoints Number of points needed
     * @param title Title for the creation panel
     */
    void enterCreationMode(DatumCreationMode mode, int requiredPoints, const QString& title);

    /**
     * @brief Update selection box display
     */
    void updateSelectionBoxes();

    /**
     * @brief Try to show preview if enough points are collected
     */
    void tryShowPreview();

    /**
     * @brief Create the datum from collected points
     */
    void createDatumFromPoints();

    /**
     * @brief Format point for display in selection box
     */
    QString formatPoint(const gp_Pnt& pt) const;

    DatumManager* m_datumManager = nullptr;
    DatumVisualizer* m_datumVisualizer = nullptr;

    // Main stacked widget
    QStackedWidget* m_stackedWidget = nullptr;

    // === Page 0: Browse Mode ===
    QWidget* m_browsePage = nullptr;

    // Planes group
    QGroupBox* m_planesGroup = nullptr;
    QListWidget* m_planeList = nullptr;
    QToolButton* m_createPlaneBtn = nullptr;
    QMenu* m_createPlaneMenu = nullptr;

    // Axes group
    QGroupBox* m_axesGroup = nullptr;
    QListWidget* m_axisList = nullptr;
    QToolButton* m_createAxisBtn = nullptr;
    QMenu* m_createAxisMenu = nullptr;

    // Action buttons
    QPushButton* m_deleteBtn = nullptr;
    QPushButton* m_toggleVisBtn = nullptr;
    QPushButton* m_mirrorBtn = nullptr;
    QPushButton* m_showAllBtn = nullptr;
    QPushButton* m_hideAllBtn = nullptr;

    // === Page 1: Creation Mode ===
    QWidget* m_creationPage = nullptr;

    // Header with OK/Cancel buttons (SolidWorks style)
    QFrame* m_headerFrame = nullptr;
    QLabel* m_creationTitle = nullptr;
    QToolButton* m_okBtn = nullptr;
    QToolButton* m_cancelBtn = nullptr;

    // Instructions
    QLabel* m_creationInstructions = nullptr;

    // References group with QListWidget for selections
    QGroupBox* m_referencesGroup = nullptr;
    static constexpr int MAX_SELECTION_POINTS = 3;
    QListWidget* m_referencesList = nullptr;
    int m_activeSelectionIndex = 0;  // Which slot is currently active for picking

    // Offset input group (for offset plane)
    QGroupBox* m_offsetGroup = nullptr;
    QDoubleSpinBox* m_offsetSpin = nullptr;

    // Legacy - kept for compatibility but not used in new UI
    QGroupBox* m_selectionBoxes[MAX_SELECTION_POINTS] = {};
    QLabel* m_selectionLabels[MAX_SELECTION_POINTS] = {};
    QLineEdit* m_selectionEdits[MAX_SELECTION_POINTS] = {};
    QPushButton* m_clearBtns[MAX_SELECTION_POINTS] = {};
    QPushButton* m_confirmBtn = nullptr;

    // === State ===
    DatumCreationMode m_creationMode = DatumCreationMode::None;
    int m_requiredPoints = 0;
    std::vector<gp_Pnt> m_pickedPoints;
    int m_basePlaneIdForOffset = -1;  // For offset plane creation
    std::vector<int> m_pickedPlaneIds;  // For midplane between planes
    std::vector<int> m_pickedAxisIds;   // For plane from 2 axes
};
