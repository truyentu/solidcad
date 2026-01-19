/**
 * @file CenterlineVisualizerPool.h
 * @brief Manages multiple CenterlineVisualizers with state-based styling
 *
 * Provides pooled management for per-tube centerline visualizers,
 * with automatic styling based on tube state and active tube highlighting.
 */

#pragma once

#include <QObject>
#include <QMap>

// Forward declarations
class CenterlineVisualizer;
class TubeCenterline;
class vtkRenderer;
enum class TubeState;

/**
 * @enum CenterlineStyle
 * @brief Visual styles for centerline visualization
 */
enum class CenterlineStyle {
    ACTIVE,     // Currently being edited - bright colors
    FINISHED,   // Completed but not built - gray
    SELECTED,   // Selected in list - highlighted
    DIMMED,     // Background tubes - faded
    HIDDEN      // Not visible
};

/**
 * @class CenterlineVisualizerPool
 * @brief Manages multiple CenterlineVisualizers with state-based styling
 */
class CenterlineVisualizerPool : public QObject
{
    Q_OBJECT

public:
    explicit CenterlineVisualizerPool(vtkRenderer* renderer, QObject* parent = nullptr);
    ~CenterlineVisualizerPool() override;

    /**
     * @brief Get or create visualizer for a tube
     * @param tubeId Tube ID
     * @return Visualizer for the tube (creates if doesn't exist)
     */
    CenterlineVisualizer* getVisualizer(int tubeId);

    /**
     * @brief Set centerline for a tube (creates visualizer if needed)
     * @param tubeId Tube ID
     * @param centerline TubeCenterline to visualize (can be nullptr to clear)
     */
    void setCenterline(int tubeId, TubeCenterline* centerline);

    /**
     * @brief Remove visualizer for a tube
     * @param tubeId Tube ID
     */
    void removeVisualizer(int tubeId);

    /**
     * @brief Check if a visualizer exists for a tube
     * @param tubeId Tube ID
     * @return true if visualizer exists
     */
    bool hasVisualizer(int tubeId) const;

    /**
     * @brief Apply visual style to a tube's visualizer
     * @param tubeId Tube ID
     * @param style Style to apply
     */
    void applyStyle(int tubeId, CenterlineStyle style);

    /**
     * @brief Apply style based on tube state
     * @param tubeId Tube ID
     * @param state TubeState to derive style from
     */
    void applyStateStyle(int tubeId, TubeState state);

    /**
     * @brief Set which tube is actively being edited
     * Active tube gets ACTIVE style, others get dimmed
     * @param tubeId Active tube ID (-1 for none)
     */
    void setActiveTube(int tubeId);

    /**
     * @brief Get active tube ID
     * @return Active tube ID, or -1 if none
     */
    int activeTubeId() const { return m_activeTubeId; }

    /**
     * @brief Set visibility for a tube's visualizer
     * @param tubeId Tube ID
     * @param visible Visibility state
     */
    void setTubeVisible(int tubeId, bool visible);

    /**
     * @brief Update visibility based on tube states
     * DRAWING/FINISHED: visible, BUILT/TRIMMED: hidden
     * @param tubeStates Map of tube IDs to states
     */
    void updateVisibilityFromStates(const QMap<int, TubeState>& tubeStates);

    /**
     * @brief Update all visualizers
     */
    void updateAll();

    /**
     * @brief Clear all visualizers
     */
    void clear();

    /**
     * @brief Get all tube IDs with visualizers
     */
    QList<int> tubeIds() const;

    /**
     * @brief Get count of visualizers
     */
    int count() const { return m_visualizers.count(); }

signals:
    /**
     * @brief Emitted when a point is clicked in any visualizer
     * @param tubeId Tube ID
     * @param pointIndex Point index within the tube
     */
    void pointClicked(int tubeId, int pointIndex);

    /**
     * @brief Emitted when a point is hovered in any visualizer
     * @param tubeId Tube ID
     * @param pointIndex Point index within the tube
     */
    void pointHovered(int tubeId, int pointIndex);

private:
    /**
     * @brief Apply color scheme to a visualizer based on style
     */
    void applyColorScheme(CenterlineVisualizer* vis, CenterlineStyle style);

    /**
     * @brief Create a new visualizer for a tube
     */
    CenterlineVisualizer* createVisualizer(int tubeId);

    vtkRenderer* m_renderer;
    QMap<int, CenterlineVisualizer*> m_visualizers;
    int m_activeTubeId = -1;
};
