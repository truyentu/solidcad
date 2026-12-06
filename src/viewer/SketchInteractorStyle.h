/**
 * @file SketchInteractorStyle.h
 * @brief VTK interactor style for 2D sketch editing, Smart Dimension, Curve Selection & Delete/Esc UX
 */

#pragma once

#ifdef TUBECAD_NEW_MODEL

#include <QObject>
#include <functional>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkSmartPointer.h>

class vtkRenderer;
class SketchVisualizer;

namespace TubeCAD::Model {
class Sketch;
class SketchPoint;
}

enum class SketchTool {
    None,           // Selection / point dragging
    Line,           // Draw chained lines
    Rectangle,      // Draw 2-point corner rectangle
    Circle,         // Draw circle (center + radius)
    Arc,            // Draw centerpoint arc (center + start + end)
    Trim,           // Trim segment
    Offset,         // Offset entity
    SmartDimension  // SOLIDWORKS Smart Dimension (Ø for Circle, R for Arc, L/Dist/Angle)
};

class SketchInteractorStyle : public QObject, public vtkInteractorStyleTrackballCamera
{
    Q_OBJECT

public:
    static SketchInteractorStyle* New();
    vtkTypeMacro(SketchInteractorStyle, vtkInteractorStyleTrackballCamera);

    void SetSketch(TubeCAD::Model::Sketch* sketch);
    TubeCAD::Model::Sketch* GetSketch() const { return m_sketch; }

    void SetVisualizer(SketchVisualizer* visualizer);
    SketchVisualizer* GetVisualizer() const { return m_visualizer; }

    void SetTool(SketchTool tool);
    SketchTool GetTool() const { return m_tool; }

    void SetGridSnapEnabled(bool enabled) { m_gridSnapEnabled = enabled; }
    bool IsGridSnapEnabled() const { return m_gridSnapEnabled; }

    void SetGridSpacing(double spacing) { m_gridSpacing = spacing; }
    double GetGridSpacing() const { return m_gridSpacing; }

    void SetPointSnapEnabled(bool enabled) { m_pointSnapEnabled = enabled; }
    bool IsPointSnapEnabled() const { return m_pointSnapEnabled; }

    void SetPointSnapTolerance(double tolerance) { m_pointSnapTolerance = tolerance; }
    double GetPointSnapTolerance() const { return m_pointSnapTolerance; }

    void CancelOperation();
    bool HasPendingOperation() const;
    void CompleteOperation();

    int selectEntityAtScreenPos(int screenX, int screenY, bool toggleCtrl = false);
    int deleteSelectedSketchItems();

    using SmartDim1CommitFn = std::function<int(int entityId, bool asDiameter, double value)>;
    using SmartDim2CommitFn = std::function<int(int entity1Id, int entity2Id, double value)>;
    using DimEditCommitFn   = std::function<bool(int dimId, double newValue)>;
    void setDimensionUndoHooks(SmartDim1CommitFn add1, SmartDim2CommitFn add2, DimEditCommitFn editDim);

    using SmartDimClickFn   = std::function<bool(int screenX, int screenY, double sketchX, double sketchY, bool shiftHeld)>;
    using SmartDimMoveFn    = std::function<void(int screenX, int screenY, double sketchX, double sketchY, bool shiftHeld)>;
    using SmartDimBoolFn    = std::function<bool()>;
    using DimDblClickFn     = std::function<bool(int dimId, int screenX, int screenY)>;
    void setSmartDimensionDriverHooks(SmartDimClickFn onClick, SmartDimMoveFn onMove,
                                      SmartDimBoolFn onRmb, SmartDimBoolFn onCancel,
                                      SmartDimBoolFn hasPending, DimDblClickFn onDblClick);
    void setPersistentMultiSelect(bool enabled) { m_persistentMultiSelect = enabled; }
    bool isPersistentMultiSelect() const noexcept { return m_persistentMultiSelect; }

    // Suppress OnChar to block VTK '3' stereo anaglyph / 'w' / 's' / 'q' / 'e'
    void OnLeftButtonDown() override;
    void OnLeftButtonUp() override;
    void OnRightButtonDown() override;
    void OnRightButtonUp() override;
    void OnMouseMove() override;
    void OnKeyPress() override;
    void OnChar() override {}

signals:
    void sketchModified();
    void entitySelected(int entityId);
    void toolChanged(SketchTool tool);
    void drawingStarted();
    void drawingEnded();
    void dimensionEditRequested(int dimId, double currentValue);
    void pointDragStarted(int sketchId, int pointId);
    void pointDragUpdated(int sketchId, int pointId);
    void pointDragFinished(int sketchId, int pointId);
    void pointDragCancelled(int sketchId);

protected:
    SketchInteractorStyle();
    ~SketchInteractorStyle() override;

private:
    bool screenToSketch(int screenX, int screenY, double& sketchX, double& sketchY);
    void applyGridSnap(double& x, double& y);
    TubeCAD::Model::SketchPoint* tryPointSnap(double x, double y);
    void applyOrthoConstraint(double startX, double startY, double& endX, double& endY);

    void handleLineClick(double x, double y);
    void handleCircleClick(double x, double y);
    void handleArcClick(double x, double y);
    void handleRectangleClick(double x, double y);
    void handleSelectionClick(int screenX, int screenY);
    void handleTrimClick(double x, double y);
    void handleOffsetClick(double x, double y);
    void handleSmartDimensionClick(int screenX, int screenY);
    void handleDimensionDoubleClick(int screenX, int screenY);
    void updatePreview(double x, double y);

    bool isShiftPressed();
    bool isCtrlPressed();

    TubeCAD::Model::Sketch* m_sketch = nullptr;
    SketchVisualizer* m_visualizer = nullptr;
    SketchTool m_tool = SketchTool::None;

    bool m_gridSnapEnabled = true;
    double m_gridSpacing = 10.0;
    bool m_pointSnapEnabled = true;
    double m_pointSnapTolerance = 15.0;

    bool m_isDrawing = false;
    int m_drawStep = 0;
    double m_drawPoints[6] = {0};
    TubeCAD::Model::SketchPoint* m_lastPoint = nullptr;

    int m_selectedEntityId = -1;
    bool m_isDragging = false;
    TubeCAD::Model::SketchPoint* m_dragPoint = nullptr;
    double m_dragStartX = 0, m_dragStartY = 0;

    int m_dimensionFirstEntity = -1;
    qint64 m_lastClickTime = 0;
    int m_lastClickX = 0, m_lastClickY = 0, m_rmbPressX = 0, m_rmbPressY = 0;
    int m_lastHoveredDimensionId = -1;
    SmartDim1CommitFn m_addDim1Hook;
    SmartDim2CommitFn m_addDim2Hook;
    DimEditCommitFn m_editDimHook;
    SmartDimClickFn m_smartDimClickFn;
    SmartDimMoveFn m_smartDimMoveFn;
    SmartDimBoolFn m_smartDimRmbFn;
    SmartDimBoolFn m_smartDimCancelFn;
    SmartDimBoolFn m_smartDimHasPendingFn;
    DimDblClickFn m_dimDblClickFn;
    bool m_persistentMultiSelect = false;
};

#endif // TUBECAD_NEW_MODEL
