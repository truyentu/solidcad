/**
 * @file PointDragInteractorStyle.h
 * @brief Custom VTK interactor style for dragging centerline points
 *
 * Extends trackball camera with:
 * - Point picking on click
 * - Drag flexible points in 3D space
 * - Mesh picking for anchor placement
 */

#pragma once

#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkSmartPointer.h>
#include <gp_Pnt.hxx>
#include <chrono>

class TubeCenterline;
class CenterlineVisualizer;
class TubePreviewManager;
class vtkCellPicker;
class vtkPointPicker;
class vtkRenderer;
class vtkActor;

/**
 * @class PointDragInteractorStyle
 * @brief Interactor style supporting point drag operations
 */
class PointDragInteractorStyle : public vtkInteractorStyleTrackballCamera
{
public:
    static PointDragInteractorStyle* New();
    vtkTypeMacro(PointDragInteractorStyle, vtkInteractorStyleTrackballCamera);

    /**
     * @brief Set the centerline to edit
     */
    void SetCenterline(TubeCenterline* centerline);
    TubeCenterline* GetCenterline() const { return m_centerline; }

    /**
     * @brief Set the visualizer for point picking
     */
    void SetVisualizer(CenterlineVisualizer* visualizer);
    CenterlineVisualizer* GetVisualizer() const { return m_visualizer; }

    /**
     * @brief Set the mesh actor for anchor point picking
     */
    void SetMeshActor(vtkActor* actor);
    vtkActor* GetMeshActor() const { return m_meshActor; }

    /**
     * @brief Set the tube preview manager for opacity toggle
     */
    void SetTubePreviewManager(TubePreviewManager* manager) { m_tubePreview = manager; }
    TubePreviewManager* GetTubePreviewManager() const { return m_tubePreview; }

    /**
     * @brief Enable/disable centerline editing mode
     */
    void SetEditingEnabled(bool enabled) { m_editingEnabled = enabled; }
    bool IsEditingEnabled() const { return m_editingEnabled; }

    /**
     * @brief Set whether we're placing an anchor point
     */
    void SetPlacingAnchor(bool placing) { m_placingAnchor = placing; }
    bool IsPlacingAnchor() const { return m_placingAnchor; }

    // Mouse & key event overrides (OnChar suppressed to prevent VTK '3' stereo anaglyph / 'w' / 'q')
    void OnLeftButtonDown() override;
    void OnLeftButtonUp() override;
    void OnMouseMove() override;
    void OnRightButtonDown() override;
    void OnKeyPress() override;
    void OnChar() override {}
    void OnLeftButtonDoubleClick() override;

    /**
     * @brief Set phase 2 mode (TANGENT point editing)
     */
    void SetPhase2Mode(bool enabled) { m_phase2Mode = enabled; }
    bool IsPhase2Mode() const { return m_phase2Mode; }

protected:
    PointDragInteractorStyle();
    ~PointDragInteractorStyle() override;

private:
    PointDragInteractorStyle(const PointDragInteractorStyle&) = delete;
    void operator=(const PointDragInteractorStyle&) = delete;

    /**
     * @brief Pick a point from the centerline
     * @return Point index or -1
     */
    int pickCenterlinePoint(int x, int y);

    /**
     * @brief Pick a segment from the centerline
     * @param x Screen X
     * @param y Screen Y
     * @param parameter Output parameter [0,1] along segment
     * @return Segment index, or -1
     */
    int pickCenterlineSegment(int x, int y, double& parameter);

    /**
     * @brief Handle double-click to add TANGENT point
     */
    void handleDoubleClick(int x, int y);

    /**
     * @brief Pick a cell from the mesh
     * @param cellId Output cell ID
     * @param worldPos Output world position
     * @param baryU, baryV, baryW Output barycentric coordinates
     * @return true if picked
     */
    bool pickMeshCell(int x, int y, vtkIdType& cellId, double worldPos[3],
                      double& baryU, double& baryV, double& baryW);

    /**
     * @brief Calculate 3D position on drag plane from screen coords
     */
    void screenToWorld(int x, int y, double worldPos[3]);

    // Components
    TubeCenterline* m_centerline = nullptr;
    CenterlineVisualizer* m_visualizer = nullptr;
    vtkActor* m_meshActor = nullptr;
    TubePreviewManager* m_tubePreview = nullptr;

    // Pickers
    vtkSmartPointer<vtkCellPicker> m_cellPicker;
    vtkSmartPointer<vtkPointPicker> m_pointPicker;

    // State
    bool m_editingEnabled = false;
    bool m_placingAnchor = false;
    bool m_phase2Mode = false;  // Phase 2: TANGENT point editing
    bool m_dragging = false;
    int m_dragPointIndex = -1;
    double m_dragPlaneNormal[3] = {0, 0, 1};
    double m_dragPlaneOrigin[3] = {0, 0, 0};

    // TANGENT point constrained drag data
    int m_constrainedSegmentIndex = -1;
    gp_Pnt m_constraintLineStart;
    gp_Pnt m_constraintLineEnd;

    // Manual double-click detection
    std::chrono::steady_clock::time_point m_lastClickTime;
    int m_lastClickX = -1;
    int m_lastClickY = -1;
    static constexpr int DOUBLE_CLICK_TIME_MS = 400;
    static constexpr int DOUBLE_CLICK_DIST = 5;
};
