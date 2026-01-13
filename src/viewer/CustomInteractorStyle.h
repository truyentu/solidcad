/**
 * @file CustomInteractorStyle.h
 * @brief Custom VTK interactor style with picking support
 */

#pragma once

#include <QObject>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkSmartPointer.h>

class vtkCellPicker;
class vtkStaticCellLocator;
class vtkPolyData;
class vtkActor;
class vtkSphereSource;
class SnapPicker;
class PclBridge;
class SegmentManager;
class QUndoStack;

/**
 * @class CustomInteractorStyle
 * @brief Interactor style with picking on mesh
 *
 * Inherits from vtkInteractorStyleTrackballCamera for camera controls.
 * Adds picking functionality on mouse click.
 * Phase 2: SnapPicker integration with Local RANSAC for snap-to-centerline.
 */
class CustomInteractorStyle : public QObject, public vtkInteractorStyleTrackballCamera
{
    Q_OBJECT

public:
    static CustomInteractorStyle* New();
    vtkTypeMacro(CustomInteractorStyle, vtkInteractorStyleTrackballCamera);

    // Set mesh data for picking
    void SetMeshData(vtkPolyData* polyData);

    // Set PCL components for snap-to-centerline (Phase 2)
    void SetPclBridge(PclBridge* bridge);
    void SetSnapPicker(SnapPicker* picker);

    // Enable/disable picking mode
    void SetPickingEnabled(bool enabled);
    bool IsPickingEnabled() const { return m_pickingEnabled; }

    // Enable/disable snap-to-centerline
    void SetSnapEnabled(bool enabled);
    bool IsSnapEnabled() const { return m_snapEnabled; }

    // Set tube diameter for surface-to-centerline offset
    void SetTubeDiameter(double diameter);
    double GetTubeDiameter() const { return m_tubeDiameter; }

    // Segment Manager for interactive drawing
    void SetSegmentManager(SegmentManager* manager);
    SegmentManager* GetSegmentManager() const { return m_segmentManager; }

    // Undo stack for command-based operations
    void SetUndoStack(QUndoStack* stack);
    QUndoStack* GetUndoStack() const { return m_undoStack; }

    // Enable/disable segment drawing mode
    void SetSegmentModeEnabled(bool enabled);
    bool IsSegmentModeEnabled() const { return m_segmentModeEnabled; }

    // Enable/disable drag mode (vs add mode)
    void SetDragModeEnabled(bool enabled);
    bool IsDragModeEnabled() const { return m_dragModeEnabled; }

    // Override mouse events
    void OnLeftButtonDown() override;
    void OnLeftButtonUp() override;
    void OnRightButtonDown() override;
    void OnMouseMove() override;

signals:
    void pointPicked(double x, double y, double z);
    void centerlinePicked(double x, double y, double z, double axisX, double axisY, double axisZ, double radius);
    void cellPicked(vtkIdType cellId);
    void pointHovered(double x, double y, double z);

    // Segment mode signals
    void segmentPointAdded(int index, double x, double y, double z);
    void segmentPointMoved(int index, double x, double y, double z);
    void segmentPointSelected(int index);

protected:
    CustomInteractorStyle();
    ~CustomInteractorStyle() override;

private:
    void performPick(int x, int y);
    void performSnapPick(int x, int y);
    bool performSegmentPick(int x, int y);  // Returns true if point was added
    void showPickMarker(double x, double y, double z);
    void hidePickMarker();

    vtkSmartPointer<vtkCellPicker> m_picker;
    vtkSmartPointer<vtkStaticCellLocator> m_locator;
    vtkSmartPointer<vtkActor> m_pickMarkerActor;
    vtkSmartPointer<vtkSphereSource> m_pickMarkerSource;

    // Phase 2 - RANSAC snap
    PclBridge* m_pclBridge = nullptr;
    SnapPicker* m_snapPicker = nullptr;

    // Segment Manager
    SegmentManager* m_segmentManager = nullptr;

    // Undo stack
    QUndoStack* m_undoStack = nullptr;

    bool m_pickingEnabled = false;
    bool m_snapEnabled = false;
    bool m_segmentModeEnabled = false;
    bool m_dragModeEnabled = false;
    bool m_locatorBuilt = false;
    double m_tubeDiameter = 50.0;

    // Drag state
    bool m_isDragging = false;
    int m_dragPointIndex = -1;
    int m_lastMouseX = 0;
    int m_lastMouseY = 0;
    double m_dragStartPos[3] = {0, 0, 0};  // Position before drag started
};
