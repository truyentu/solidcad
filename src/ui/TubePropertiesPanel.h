/**
 * @file TubePropertiesPanel.h
 * @brief Panel for editing properties of selected tube
 *
 * Features:
 * - Name and part number editing
 * - Tube dimensions (OD, wall thickness)
 * - Material selection
 * - Centerline point list with editing
 * - Bend radii configuration
 * - Build status display
 */

#pragma once

#include <QWidget>

// Forward declarations
class RollCageProject;
struct TubeMember;
class QLineEdit;
class QDoubleSpinBox;
class QComboBox;
class QTableWidget;
class QPushButton;
class QLabel;
class QGroupBox;
class QFormLayout;

/**
 * @class TubePropertiesPanel
 * @brief Panel for viewing and editing tube properties
 */
class TubePropertiesPanel : public QWidget
{
    Q_OBJECT

public:
    explicit TubePropertiesPanel(QWidget* parent = nullptr);
    ~TubePropertiesPanel() override;

    // === Project Connection ===

    /**
     * @brief Set the project
     */
    void setProject(RollCageProject* project);

    /**
     * @brief Set the tube to display/edit
     * @param tubeId Tube ID, or -1 to clear
     */
    void setTube(int tubeId);

    /**
     * @brief Get currently displayed tube ID
     */
    int currentTubeId() const { return m_currentTubeId; }

signals:
    // Tube properties changed
    void tubeModified(int tubeId);

    // Request rebuild
    void rebuildRequested(int tubeId);

    // Request to add centerline point
    void addPointRequested(int tubeId);

    // Request to remove centerline point
    void removePointRequested(int tubeId, int pointIndex);

public slots:
    // Refresh display from tube data
    void refresh();

    // Clear the panel (no tube selected)
    void clear();

private slots:
    // Property changes
    void onNameChanged();
    void onPartNumberChanged();
    void onDiameterChanged(double value);
    void onWallThicknessChanged(double value);
    void onMaterialChanged(int index);

    // Centerline table
    void onPointCellChanged(int row, int column);
    void onAddPointClicked();
    void onRemovePointClicked();
    void onPointSelectionChanged();

    // Bend radii
    void onBendRadiusCellChanged(int row, int column);

    // Actions
    void onBuildClicked();

    // Project signals
    void onTubeModified(int tubeId);
    void onTubeBuilt(int tubeId, bool success);

private:
    void setupUI();
    void setupConnections();
    void updateFromTube(const TubeMember& tube);
    void updatePointsTable(const TubeMember& tube);
    void updateBendRadiiTable(const TubeMember& tube);
    void updateBuildStatus(const TubeMember& tube);
    void applyChangesToTube();

    // Block signals during programmatic updates
    void blockAllSignals(bool block);

    // UI Components - Basic Info
    QGroupBox* m_basicGroup;
    QLineEdit* m_nameEdit;
    QLineEdit* m_partNumberEdit;

    // UI Components - Dimensions
    QGroupBox* m_dimensionsGroup;
    QDoubleSpinBox* m_diameterSpin;
    QDoubleSpinBox* m_wallThicknessSpin;
    QComboBox* m_materialCombo;

    // UI Components - Centerline Points
    QGroupBox* m_pointsGroup;
    QTableWidget* m_pointsTable;
    QPushButton* m_addPointBtn;
    QPushButton* m_removePointBtn;

    // UI Components - Bend Radii
    QGroupBox* m_bendGroup;
    QTableWidget* m_bendRadiiTable;

    // UI Components - Status
    QGroupBox* m_statusGroup;
    QLabel* m_statusLabel;
    QLabel* m_lengthLabel;
    QLabel* m_weightLabel;
    QLabel* m_bendCountLabel;
    QPushButton* m_buildBtn;

    // Connections
    RollCageProject* m_project = nullptr;
    int m_currentTubeId = -1;

    // State
    bool m_updatingUI = false;
};
