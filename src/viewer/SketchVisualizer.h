/**
 * @file SketchVisualizer.h
 * @brief VTK visualization for 2D Sketch entities
 *
 * Renders sketch geometry (points, lines, circles, arcs) in VTK viewer.
 * Supports construction geometry, selection highlighting, and editing feedback.
 */

#pragma once

#ifdef TUBECAD_NEW_MODEL

#include <QObject>
#include <QMap>
#include <set>

#include <vtkSmartPointer.h>
#include <vtkActor.h>
#include <vtkRenderer.h>
#include <vtkTextActor.h>

// Forward declarations
namespace TubeCAD::Model {
class Sketch;
class SketchPoint;
class SketchLine;
class SketchCircle;
class SketchArc;
class ISketchEntity;
struct DimensionInfo;
}

/**
 * @class SketchVisualizer
 * @brief Visualizes 2D Sketch entities in VTK
 *
 * Features:
 * - Points rendered as small spheres
 * - Lines rendered as tubes
 * - Circles and arcs rendered as polylines
 * - Construction geometry shown dashed
 * - Selection/hover highlighting
 * - Open endpoint markers
 */
class SketchVisualizer : public QObject
{
    Q_OBJECT

public:
    explicit SketchVisualizer(vtkRenderer* renderer, QObject* parent = nullptr);
    ~SketchVisualizer() override;

    /**
     * @brief Set the sketch to visualize
     */
    void setSketch(TubeCAD::Model::Sketch* sketch);

    /**
     * @brief Get current sketch
     */
    TubeCAD::Model::Sketch* sketch() const { return m_sketch; }

    // === Update ===

    /**
     * @brief Update visualization for all entities
     */
    void updateAll();

    /**
     * @brief Update a specific entity
     */
    void updateEntity(int entityId);

    /**
     * @brief Clear all actors
     */
    void clearAll();

    // === Visibility ===

    /**
     * @brief Show/hide all sketch geometry
     */
    void setVisible(bool visible);
    bool isVisible() const { return m_visible; }

    /**
     * @brief Show/hide construction geometry
     */
    void setConstructionVisible(bool visible);
    bool isConstructionVisible() const { return m_constructionVisible; }

    // === Selection ===

    /**
     * @brief Highlight an entity (selection)
     */
    void highlightEntity(int entityId);

    /**
     * @brief Set hover highlight for an entity
     */
    void setHoverEntity(int entityId);

    /**
     * @brief Clear all selection/hover highlights
     */
    void clearHighlight();

    /**
     * @brief Get selected entity ID (first selected, for backward compatibility)
     */
    int selectedEntityId() const {
        return m_selectedEntityIds.empty() ? -1 : *m_selectedEntityIds.begin();
    }

    /**
     * @brief Get all selected entity IDs
     */
    const std::set<int>& selectedEntityIds() const { return m_selectedEntityIds; }

    /**
     * @brief Check if entity is selected
     */
    bool isSelected(int entityId) const {
        return m_selectedEntityIds.find(entityId) != m_selectedEntityIds.end();
    }

    /**
     * @brief Add entity to selection (for Ctrl+Click)
     */
    void addToSelection(int entityId);

    /**
     * @brief Remove entity from selection
     */
    void removeFromSelection(int entityId);

    /**
     * @brief Toggle entity selection
     */
    void toggleSelection(int entityId);

    /**
     * @brief Get selection count
     */
    int selectionCount() const { return static_cast<int>(m_selectedEntityIds.size()); }

    // === Picking ===

    /**
     * @brief Find entity by actor
     * @return Entity ID or -1 if not found
     */
    int findEntityByActor(vtkActor* actor) const;

    /**
     * @brief Find point at screen position
     * @param screenX, screenY Screen coordinates
     * @param tolerance Tolerance in pixels
     * @return Point entity ID or -1
     */
    int findPointAtScreenPos(int screenX, int screenY, double tolerance = 10.0) const;

    /**
     * @brief Find line at screen position
     * @param screenX, screenY Screen coordinates
     * @param tolerance Tolerance in pixels
     * @return Line entity ID or -1
     */
    int findLineAtScreenPos(int screenX, int screenY, double tolerance = 10.0) const;

    /**
     * @brief Find any entity at screen position
     * @param screenX, screenY Screen coordinates
     * @param tolerance Tolerance in pixels
     * @return Entity ID or -1
     */
    int findEntityAtScreenPos(int screenX, int screenY, double tolerance = 10.0) const;

    // === Visual Settings ===

    void setPointRadius(double radius) { m_pointRadius = radius; updateAll(); }
    double pointRadius() const { return m_pointRadius; }

    void setLineWidth(double width) { m_lineWidth = width; updateAll(); }
    double lineWidth() const { return m_lineWidth; }

    void setNormalColor(double r, double g, double b);
    void setConstructionColor(double r, double g, double b);
    void setSelectedColor(double r, double g, double b);
    void setHoverColor(double r, double g, double b);

    // === Open Endpoints ===

    /**
     * @brief Show markers for open (unconnected) endpoints
     */
    void showOpenEndpoints(bool show);

    /**
     * @brief Update open endpoint markers based on sketch state
     */
    void updateOpenEndpoints();

    // === Preview ===

    /**
     * @brief Show preview line from start to current cursor position
     */
    void showPreviewLine(double x1, double y1, double x2, double y2);

    /**
     * @brief Show preview circle
     */
    void showPreviewCircle(double cx, double cy, double radius);

    /**
     * @brief Show preview arc
     */
    void showPreviewArc(double cx, double cy, double startAngle, double endAngle, double radius);

    /**
     * @brief Hide all previews
     */
    void hidePreview();

    // === Constraint Visualization ===

    /**
     * @brief Show/hide constraint icons
     */
    void setConstraintsVisible(bool visible);
    bool isConstraintsVisible() const { return m_constraintsVisible; }

    /**
     * @brief Update constraint visualization
     */
    void updateConstraints();

    /**
     * @brief Show horizontal constraint icon on a line
     */
    void showHorizontalConstraint(double x, double y);

    /**
     * @brief Show vertical constraint icon on a line
     */
    void showVerticalConstraint(double x, double y);

    /**
     * @brief Show coincident constraint icon at a point
     */
    void showCoincidentConstraint(double x, double y);

    /**
     * @brief Show equal constraint between two entities
     */
    void showEqualConstraint(double x1, double y1, double x2, double y2);

    /**
     * @brief Show distance dimension
     */
    void showDistanceConstraint(double x1, double y1, double x2, double y2, double distance);

    /**
     * @brief Clear all constraint visuals
     */
    void clearConstraintVisuals();

    // === Dimension Visualization ===

    /**
     * @brief Update dimension display from sketch
     */
    void updateDimensions();

    /**
     * @brief Find dimension at screen position
     * @return Dimension ID or -1 if not found
     */
    int findDimensionAtScreenPos(int screenX, int screenY, double tolerance = 15.0) const;

    /**
     * @brief Set dimension selection state
     */
    void setDimensionSelected(int dimId, bool selected);

    /**
     * @brief Set dimension hover state (show/hide on hover)
     */
    void setDimensionHovered(int dimId, bool hovered);

    /**
     * @brief Get currently hovered dimension ID
     */
    int hoveredDimensionId() const { return m_hoveredDimensionId; }

    /**
     * @brief Get currently selected dimension ID
     */
    int selectedDimensionId() const { return m_selectedDimensionId; }

private:
    /**
     * @brief Create actor for a point
     */
    vtkSmartPointer<vtkActor> createPointActor(TubeCAD::Model::SketchPoint* point);

    /**
     * @brief Create actor for a line
     */
    vtkSmartPointer<vtkActor> createLineActor(TubeCAD::Model::SketchLine* line);

    /**
     * @brief Create actor for a circle
     */
    vtkSmartPointer<vtkActor> createCircleActor(TubeCAD::Model::SketchCircle* circle);

    /**
     * @brief Create actor for an arc
     */
    vtkSmartPointer<vtkActor> createArcActor(TubeCAD::Model::SketchArc* arc);

    /**
     * @brief Apply color/style to entity actor
     */
    void applyEntityStyle(int entityId, bool highlighted, bool hovered);

    /**
     * @brief Create dimension visualization actors
     */
    void createDimensionActors(const TubeCAD::Model::DimensionInfo& dim);

    /**
     * @brief Update dimension actor position/text
     */
    void updateDimensionActor(int dimId);

    /**
     * @brief Render the scene
     */
    void render();

    /**
     * @brief Get Z coordinate for sketch plane
     */
    double getSketchZ() const;

    vtkRenderer* m_renderer = nullptr;
    TubeCAD::Model::Sketch* m_sketch = nullptr;

    // Entity actors (map entity ID -> actor)
    QMap<int, vtkSmartPointer<vtkActor>> m_entityActors;

    // Open endpoint markers
    std::vector<vtkSmartPointer<vtkActor>> m_openEndpointActors;
    bool m_showOpenEndpoints = true;

    // Preview actors
    vtkSmartPointer<vtkActor> m_previewActor;

    // Visual settings
    double m_pointRadius = 3.0;      // mm
    double m_lineWidth = 2.0;        // pixels
    double m_normalColor[3] = {0.01, 0.52, 0.78};        // SOLIDWORKS Under-defined Blue
    double m_constructionColor[3] = {0.96, 0.62, 0.04};  // SOLIDWORKS Virtual Sharp / Construction Amber
    double m_selectedColor[3] = {0.0, 0.72, 1.0};     // SolidWorks Selection Cyan-Blue
    double m_hoverColor[3] = {1.0, 0.55, 0.0};        // SolidWorks Pre-Selection Orange

    // State
    bool m_visible = true;
    bool m_constructionVisible = true;
    bool m_constraintsVisible = true;
    std::set<int> m_selectedEntityIds;
    int m_hoverEntityId = -1;

    // Constraint visualization actors
    std::vector<vtkSmartPointer<vtkActor>> m_constraintActors;

    // Dimension visualization
    QMap<int, vtkSmartPointer<vtkActor>> m_dimensionLineActors;
    QMap<int, vtkSmartPointer<vtkTextActor>> m_dimensionTextActors;
    int m_selectedDimensionId = -1;
    int m_hoveredDimensionId = -1;
    double m_dimensionColor[3] = {0.8, 0.4, 0.0};        // Orange
    double m_dimensionSelectedColor[3] = {0.0, 1.0, 0.0}; // Green
};

#endif // TUBECAD_NEW_MODEL
