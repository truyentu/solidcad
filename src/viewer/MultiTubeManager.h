/**
 * @file MultiTubeManager.h
 * @brief Manages VTK actors for multiple tubes in roll cage project
 *
 * Responsibilities:
 * - Create and manage VTK actors for each tube
 * - Handle selection and highlighting
 * - Visibility control per tube
 * - Color management (normal, selected, highlighted states)
 * - Sync with RollCageProject data model
 */

#pragma once

#include <QObject>
#include <QMap>
#include <vtkSmartPointer.h>
#include <array>

// Forward declarations - VTK
class vtkRenderer;
class vtkActor;
class vtkPolyData;
class vtkPolyDataMapper;

// Forward declarations - OCCT
class TopoDS_Shape;

// Forward declarations - Project
class RollCageProject;
struct TubeMember;

/**
 * @struct TubeActorData
 * @brief Internal data for each tube's VTK representation
 */
struct TubeActorData {
    int tubeId = 0;
    vtkSmartPointer<vtkActor> actor;
    vtkSmartPointer<vtkPolyDataMapper> mapper;
    vtkSmartPointer<vtkPolyData> polyData;

    // Original color (for restore after highlighting)
    std::array<double, 3> baseColor = {0.7, 0.7, 0.7};
    double baseOpacity = 1.0;

    // State
    bool isVisible = true;
    bool isSelected = false;
    bool isHighlighted = false;
};

/**
 * @class MultiTubeManager
 * @brief Manages VTK visualization for multiple tubes
 *
 * Connects to RollCageProject and automatically updates VTK scene
 * when tubes are added, removed, or modified.
 */
class MultiTubeManager : public QObject
{
    Q_OBJECT

public:
    explicit MultiTubeManager(vtkRenderer* renderer, QObject* parent = nullptr);
    ~MultiTubeManager() override;

    // === Project Connection ===

    /**
     * @brief Set the roll cage project to sync with
     */
    void setProject(RollCageProject* project);

    /**
     * @brief Get current project
     */
    RollCageProject* project() const { return m_project; }

    // === Actor Management ===

    /**
     * @brief Create/update actor for a tube
     * @param tubeId ID of the tube
     * @return true if successful
     */
    bool updateTubeActor(int tubeId);

    /**
     * @brief Remove actor for a tube
     */
    void removeTubeActor(int tubeId);

    /**
     * @brief Update all tube actors from project data
     */
    void updateAllActors();

    /**
     * @brief Remove all tube actors
     */
    void clearAllActors();

    /**
     * @brief Check if tube has an actor
     */
    bool hasActor(int tubeId) const;

    /**
     * @brief Get actor for a tube
     */
    vtkActor* getActor(int tubeId) const;

    // === Selection ===

    /**
     * @brief Select a tube (visually highlight)
     * @param tubeId ID of tube to select, -1 to deselect all
     */
    void selectTube(int tubeId);

    /**
     * @brief Get currently selected tube ID
     * @return Selected tube ID, or -1 if none
     */
    int selectedTubeId() const { return m_selectedTubeId; }

    /**
     * @brief Deselect all tubes
     */
    void deselectAll();

    /**
     * @brief Toggle selection state
     */
    void toggleSelection(int tubeId);

    // === Highlighting (temporary visual state) ===

    /**
     * @brief Highlight a tube on hover
     * @param tubeId ID of tube to highlight, -1 to clear
     */
    void highlightTube(int tubeId);

    /**
     * @brief Clear all highlights
     */
    void clearHighlight();

    // === Visibility ===

    /**
     * @brief Set visibility for a specific tube
     */
    void setTubeVisible(int tubeId, bool visible);

    /**
     * @brief Get visibility state
     */
    bool isTubeVisible(int tubeId) const;

    /**
     * @brief Show all tubes
     */
    void showAll();

    /**
     * @brief Hide all tubes
     */
    void hideAll();

    /**
     * @brief Toggle visibility
     */
    void toggleVisibility(int tubeId);

    /**
     * @brief Set all tubes visible/invisible
     */
    void setAllVisible(bool visible);

    // === Appearance ===

    /**
     * @brief Set base color for a tube
     */
    void setTubeColor(int tubeId, double r, double g, double b);

    /**
     * @brief Set color for all tubes
     */
    void setAllTubesColor(double r, double g, double b);

    /**
     * @brief Set selection highlight color
     */
    void setSelectedColor(double r, double g, double b);

    /**
     * @brief Set hover highlight color
     */
    void setHighlightColor(double r, double g, double b);

    /**
     * @brief Set opacity for a tube
     */
    void setTubeOpacity(int tubeId, double opacity);

    /**
     * @brief Set opacity for all tubes
     */
    void setAllOpacity(double opacity);

    // === Display Mode ===

    enum class DisplayMode {
        Solid,          // Normal solid rendering
        Trimmed,        // Show trimmed shapes
        Both            // Show both original and trimmed
    };

    /**
     * @brief Set display mode
     */
    void setDisplayMode(DisplayMode mode);
    DisplayMode displayMode() const { return m_displayMode; }

    // === Picking Support ===

    /**
     * @brief Find tube ID from VTK actor
     * @return Tube ID, or -1 if not found
     */
    int findTubeIdByActor(vtkActor* actor) const;

    // === Statistics ===

    /**
     * @brief Get number of managed actors
     */
    int actorCount() const { return m_tubeActors.size(); }

signals:
    void tubeActorCreated(int tubeId);
    void tubeActorRemoved(int tubeId);
    void selectionChanged(int tubeId);
    void visibilityChanged(int tubeId, bool visible);

private slots:
    // Slots for project signals
    void onTubeAdded(int tubeId);
    void onTubeRemoved(int tubeId);
    void onTubeModified(int tubeId);
    void onTubeBuilt(int tubeId, bool success);

private:
    /**
     * @brief Convert OCCT shape to VTK polydata
     */
    vtkSmartPointer<vtkPolyData> shapeToPolyData(const TopoDS_Shape& shape);

    /**
     * @brief Create VTK actor for tube data
     */
    TubeActorData createTubeActor(const TubeMember& tube);

    /**
     * @brief Apply visual state to actor (selection, highlight)
     */
    void applyVisualState(TubeActorData& data);

    /**
     * @brief Update actor color based on states
     */
    void updateActorAppearance(TubeActorData& data);

    // Renderer (not owned)
    vtkRenderer* m_renderer;

    // Project connection
    RollCageProject* m_project = nullptr;

    // Actor storage
    QMap<int, TubeActorData> m_tubeActors;

    // Selection state
    int m_selectedTubeId = -1;
    int m_highlightedTubeId = -1;

    // Colors
    std::array<double, 3> m_defaultColor = {0.7, 0.7, 0.7};
    std::array<double, 3> m_selectedColor = {1.0, 0.5, 0.0};    // Orange
    std::array<double, 3> m_highlightColor = {0.8, 0.8, 1.0};   // Light blue

    // Display mode
    DisplayMode m_displayMode = DisplayMode::Trimmed;
};
