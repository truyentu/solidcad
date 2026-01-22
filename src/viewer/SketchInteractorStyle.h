/**
 * @file SketchInteractorStyle.h
 * @brief VTK interactor style for 2D sketch editing
 *
 * Handles mouse events for drawing and editing sketch entities.
 */

#pragma once

#ifdef TUBECAD_NEW_MODEL

#include <QObject>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkSmartPointer.h>

class vtkRenderer;
class SketchVisualizer;

namespace TubeCAD::Model {
class Sketch;
class SketchPoint;
}

/**
 * @brief Drawing tool types for sketch mode
 */
enum class SketchTool {
    None,       // Selection/navigation
    Line,       // Draw lines
    Rectangle,  // Draw rectangle (4 lines)
    Circle,     // Draw circle (center + radius)
    Arc,        // Draw arc (center + start + end)
    Trim,       // Trim entities at intersections
    Offset      // Offset entities
};

/**
 * @class SketchInteractorStyle
 * @brief Interactor for drawing and editing 2D sketches
 *
 * Features:
 * - Tool-based drawing (line, circle, arc, rectangle)
 * - Point selection and dragging
 * - Entity selection
 * - Snap to grid and points
 * - Orthogonal mode (shift for horizontal/vertical)
 */
class SketchInteractorStyle : public QObject, public vtkInteractorStyleTrackballCamera
{
    Q_OBJECT

public:
    static SketchInteractorStyle* New();
    vtkTypeMacro(SketchInteractorStyle, vtkInteractorStyleTrackballCamera);

    /**
     * @brief Set the sketch to edit
     */
    void SetSketch(TubeCAD::Model::Sketch* sketch);
    TubeCAD::Model::Sketch* GetSketch() const { return m_sketch; }

    /**
     * @brief Set the visualizer for visual feedback
     */
    void SetVisualizer(SketchVisualizer* visualizer);
    SketchVisualizer* GetVisualizer() const { return m_visualizer; }

    /**
     * @brief Set current drawing tool
     */
    void SetTool(SketchTool tool);
    SketchTool GetTool() const { return m_tool; }

    /**
     * @brief Enable/disable snap to grid
     */
    void SetGridSnapEnabled(bool enabled) { m_gridSnapEnabled = enabled; }
    bool IsGridSnapEnabled() const { return m_gridSnapEnabled; }

    /**
     * @brief Set grid snap spacing
     */
    void SetGridSpacing(double spacing) { m_gridSpacing = spacing; }
    double GetGridSpacing() const { return m_gridSpacing; }

    /**
     * @brief Enable/disable snap to existing points
     */
    void SetPointSnapEnabled(bool enabled) { m_pointSnapEnabled = enabled; }
    bool IsPointSnapEnabled() const { return m_pointSnapEnabled; }

    /**
     * @brief Set point snap tolerance (in pixels)
     */
    void SetPointSnapTolerance(double tolerance) { m_pointSnapTolerance = tolerance; }
    double GetPointSnapTolerance() const { return m_pointSnapTolerance; }

    /**
     * @brief Cancel current drawing operation
     */
    void CancelOperation();

    /**
     * @brief Check if there's a pending drawing operation
     * @return true if drawing is in progress (has pending points)
     */
    bool HasPendingOperation() const;

    /**
     * @brief Complete current drawing operation
     */
    void CompleteOperation();

    // Override mouse events
    void OnLeftButtonDown() override;
    void OnLeftButtonUp() override;
    void OnRightButtonDown() override;
    void OnMouseMove() override;
    void OnKeyPress() override;

signals:
    /**
     * @brief Emitted when sketch is modified
     */
    void sketchModified();

    /**
     * @brief Emitted when entity is selected
     */
    void entitySelected(int entityId);

    /**
     * @brief Emitted when tool changes
     */
    void toolChanged(SketchTool tool);

    /**
     * @brief Emitted when drawing operation starts
     */
    void drawingStarted();

    /**
     * @brief Emitted when drawing operation ends
     */
    void drawingEnded();

protected:
    SketchInteractorStyle();
    ~SketchInteractorStyle() override;

private:
    /**
     * @brief Convert screen coordinates to sketch plane coordinates
     */
    bool screenToSketch(int screenX, int screenY, double& sketchX, double& sketchY);

    /**
     * @brief Apply grid snap to coordinates
     */
    void applyGridSnap(double& x, double& y);

    /**
     * @brief Try to snap to existing point
     * @return Snapped point or nullptr if no snap
     */
    TubeCAD::Model::SketchPoint* tryPointSnap(double x, double y);

    /**
     * @brief Apply orthogonal constraint (horizontal/vertical)
     */
    void applyOrthoConstraint(double startX, double startY, double& endX, double& endY);

    /**
     * @brief Handle click for line tool
     */
    void handleLineClick(double x, double y);

    /**
     * @brief Handle click for circle tool
     */
    void handleCircleClick(double x, double y);

    /**
     * @brief Handle click for arc tool
     */
    void handleArcClick(double x, double y);

    /**
     * @brief Handle click for rectangle tool
     */
    void handleRectangleClick(double x, double y);

    /**
     * @brief Handle selection click
     */
    void handleSelectionClick(int screenX, int screenY);

    /**
     * @brief Handle click for trim tool
     */
    void handleTrimClick(double x, double y);

    /**
     * @brief Handle click for offset tool
     */
    void handleOffsetClick(double x, double y);

    /**
     * @brief Update preview based on current mouse position
     */
    void updatePreview(double x, double y);

    /**
     * @brief Check if shift key is pressed (for ortho mode)
     */
    bool isShiftPressed();

    /**
     * @brief Check if Ctrl key is pressed (for multi-select)
     */
    bool isCtrlPressed();

    TubeCAD::Model::Sketch* m_sketch = nullptr;
    SketchVisualizer* m_visualizer = nullptr;

    SketchTool m_tool = SketchTool::None;

    // Snap settings
    bool m_gridSnapEnabled = true;
    double m_gridSpacing = 10.0;  // mm
    bool m_pointSnapEnabled = true;
    double m_pointSnapTolerance = 15.0;  // pixels

    // Drawing state
    bool m_isDrawing = false;
    int m_drawStep = 0;  // Current step in multi-click operations
    double m_drawPoints[6] = {0};  // Up to 3 points (x, y pairs)
    TubeCAD::Model::SketchPoint* m_lastPoint = nullptr;  // For chained line drawing

    // Selection state
    int m_selectedEntityId = -1;

    // Drag state
    bool m_isDragging = false;
    TubeCAD::Model::SketchPoint* m_dragPoint = nullptr;
    double m_dragStartX = 0;
    double m_dragStartY = 0;
};

#endif // TUBECAD_NEW_MODEL
