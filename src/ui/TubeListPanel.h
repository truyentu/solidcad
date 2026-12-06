/**
 * @file TubeListPanel.h
 * @brief Panel displaying list of tubes in roll cage project
 *
 * Features:
 * - List of all tubes with name, status icons
 * - Selection sync with 3D view
 * - Context menu for tube operations
 * - Drag-drop reordering
 * - Visibility toggle per tube
 */

#pragma once

#include <QWidget>
#include <QModelIndex>

// Forward declarations
class RollCageProject;
class MultiTubeManager;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QMenu;
class QToolBar;

/**
 * @class TubeListPanel
 * @brief Displays and manages list of tubes in the project
 */
class TubeListPanel : public QWidget
{
    Q_OBJECT

public:
    explicit TubeListPanel(QWidget* parent = nullptr);
    ~TubeListPanel() override;

    // === Project Connection ===

    /**
     * @brief Set the project to display
     */
    void setProject(RollCageProject* project);

    /**
     * @brief Set the multi-tube manager for selection sync
     */
    void setMultiTubeManager(MultiTubeManager* manager);

    /**
     * @brief Get currently selected tube ID
     * @return Selected tube ID, or -1 if none
     */
    int selectedTubeId() const;

    /**
     * @brief Select a tube in the list
     */
    void selectTube(int tubeId);

    /**
     * @brief Enable/disable finish button (during drawing mode)
     */
    void setFinishEnabled(bool enabled);

    /**
     * @brief Enable/disable Phase 2 buttons (during TANGENT point mode)
     */
    void setPhase2Enabled(bool enabled);

    /**
     * @brief Enable/disable draw button (during drawing/editing modes)
     */
    void setDrawButtonEnabled(bool enabled);

signals:
    // Tube selection changed
    void tubeSelected(int tubeId);

    // Request to add new tube
    void addTubeRequested();

    // Request to remove tube
    void removeTubeRequested(int tubeId);

    // Request to duplicate tube
    void duplicateTubeRequested(int tubeId);

    // Request to rename tube
    void renameTubeRequested(int tubeId);

    // Request to edit tube geometry
    void editTubeRequested(int tubeId);

    // Request to draw new tube (interactive centerline)
    void drawTubeRequested();

    // Request to finish drawing tube
    void finishTubeRequested();

    // Phase 2: Request to add straight section between selected TANGENT points
    void addStraightSectionRequested();

    // Phase 2: Request to add arc section between selected TANGENT points
    void addArcSectionRequested();

    // Request to toggle visibility
    void toggleVisibilityRequested(int tubeId);

    // Request to rebuild tube
    void rebuildTubeRequested(int tubeId);

    // Export requests
    void exportTubeSTEPRequested(int tubeId);
    void exportTubeSTLRequested(int tubeId);
    void exportTubeIGESRequested(int tubeId);

public slots:
    // Refresh the list from project
    void refreshList();

    // Update single item
    void updateTubeItem(int tubeId);

private slots:
    // List interactions
    void onItemSelectionChanged();
    void onItemDoubleClicked(QListWidgetItem* item);
    void onContextMenuRequested(const QPoint& pos);

    // Button actions
    void onAddTubeClicked();
    void onRemoveTubeClicked();
    void onDuplicateTubeClicked();
    void onMoveUpClicked();
    void onMoveDownClicked();

    // Project signals
    void onTubeAdded(int tubeId);
    void onTubeRemoved(int tubeId);
    void onTubeModified(int tubeId);

    // Manager signals
    void onManagerSelectionChanged(int tubeId);

private:
    void setupUI();
    void setupConnections();
    void createContextMenu();

    QListWidgetItem* findItemByTubeId(int tubeId) const;
    int getTubeIdFromItem(QListWidgetItem* item) const;
    void updateItemAppearance(QListWidgetItem* item, int tubeId);
    QString getTubeStatusIcon(int tubeId) const;

    // UI Components
    QToolBar* m_toolbar;
    QListWidget* m_listWidget;

    // Toolbar buttons
    QPushButton* m_addBtn;
    QPushButton* m_drawBtn;
    QPushButton* m_finishBtn;
    QPushButton* m_straightBtn;  // Phase 2: Add straight section
    QPushButton* m_arcBtn;       // Phase 2: Add arc section
    QPushButton* m_removeBtn;
    QPushButton* m_duplicateBtn;
    QPushButton* m_moveUpBtn;
    QPushButton* m_moveDownBtn;

    // Context menu
    QMenu* m_contextMenu;

    // Connections
    RollCageProject* m_project = nullptr;
    MultiTubeManager* m_tubeManager = nullptr;

    // State
    bool m_updatingSelection = false;
};
