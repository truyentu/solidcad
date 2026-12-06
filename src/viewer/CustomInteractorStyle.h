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
class DatumManager;
class DatumVisualizer;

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
    void SetMeshActor(vtkActor* actor);
    void clearMeshLocator();

    // Set PCL components for snap-to-centerline (Phase 2)
    void SetPclBridge(PclBridge* bridge);
    void SetSnapPicker(SnapPicker* picker);

    // Enable/disable picking mode
    void SetPickingEnabled(bool enabled);
    bool IsPickingEnabled() const { return m_pickingEnabled; }
    void setRawRayPickMode(bool enabled);
    bool isRawRayPickMode() const { return m_rawRayPickMode; }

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

    // DatumManager for snap-to-axis
    void SetDatumManager(DatumManager* manager);
    DatumManager* GetDatumManager() const { return m_datumManager; }

    // DatumVisualizer for resize handles
    void SetDatumVisualizer(DatumVisualizer* visualizer);
    DatumVisualizer* GetDatumVisualizer() const { return m_datumVisualizer; }

    // Snap-to-axis tolerance (world units)
    void SetAxisSnapTolerance(double tolerance) { m_axisSnapTolerance = tolerance; }
    double GetAxisSnapTolerance() const { return m_axisSnapTolerance; }

    // Enable/disable segment drawing mode
    void SetSegmentModeEnabled(bool enabled);
    bool IsSegmentModeEnabled() const { return m_segmentModeEnabled; }

    // Enable/disable drag mode (vs add mode)
    void SetDragModeEnabled(bool enabled);
    bool IsDragModeEnabled() const { return m_dragModeEnabled; }

    // Enable/disable actor picking mode (for picking plane/axis actors)
    void SetActorPickingEnabled(bool enabled);
    bool IsActorPickingEnabled() const { return m_actorPickingEnabled; }

    // Enable/disable face selection mode (for sketch on face workflow)
    void SetFaceSelectionModeEnabled(bool enabled);
    bool IsFaceSelectionModeEnabled() const { return m_faceSelectionModeEnabled; }

    // Override mouse & legacy VTK char/key bindings (suppress '3' stereo anaglyph, 'w'/'s'/'q'/'e', etc.)
    void OnLeftButtonDown() override;
    void OnLeftButtonUp() override;
    void OnLeftButtonDoubleClick() override;
    void OnRightButtonDown() override;
    void OnMouseMove() override;
    void OnChar() override {}
    void OnKeyPress() override {}

signals:
    void pointPicked(double x, double y, double z);
    void viewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz);
    void centerlinePicked(double x, double y, double z, double axisX, double axisY, double axisZ, double radius);
    void cellPicked(vtkIdType cellId);
    void pointHovered(double x, double y, double z);
    void actorPicked(vtkActor* actor, double x, double y, double z);  // For plane/axis picking
    void planeOrientRequested(double normalX, double normalY, double normalZ,
                               double centerX, double centerY, double centerZ);  // Double-click on plane

    // Picked point drag signals (for datum creation mode)
    void pickedPointDragStarted(int index);
    void pickedPointDragged(int index, double x, double y, double z);
    void pickedPointDragEnded(int index, double x, double y, double z);

    // Segment mode signals
    void segmentPointAdded(int index, double x, double y, double z);
    void segmentPointMoved(int index, double x, double y, double z);
    void segmentPointSelected(int index);

    // Face selection mode signal (for sketch on face workflow)
    void faceClicked(int screenX, int screenY);

protected:
    CustomInteractorStyle();
    ~CustomInteractorStyle() override;

private:
    void performPick(int x, int y);
    void performSnapPick(int x, int y);
    bool performSegmentPick(int x, int y);  // Returns true if point was added
    void performActorPick(int x, int y);    // Pick any actor (for planes/axes)
    bool trySnapToAxis(double& x, double& y, double& z);  // Snap point to nearest axis
    void showPickMarker(double x, double y, double z);
    void hidePickMarker();

    vtkSmartPointer<vtkCellPicker> m_picker;
    vtkSmartPointer<vtkStaticCellLocator> m_locator;
    vtkActor* m_meshActor = nullptr;
    vtkSmartPointer<vtkActor> m_pickMarkerActor;
    vtkSmartPointer<vtkSphereSource> m_pickMarkerSource;

    // Phase 2 - RANSAC snap
    PclBridge* m_pclBridge = nullptr;
    SnapPicker* m_snapPicker = nullptr;

    // Segment Manager
    SegmentManager* m_segmentManager = nullptr;

    // Undo stack
    QUndoStack* m_undoStack = nullptr;

    // DatumManager for snap-to-axis
    DatumManager* m_datumManager = nullptr;

    // DatumVisualizer for resize handles
    DatumVisualizer* m_datumVisualizer = nullptr;

    bool m_pickingEnabled = false;
    bool m_rawRayPickMode = false;
    bool m_snapEnabled = false;
    bool m_segmentModeEnabled = false;
    bool m_dragModeEnabled = false;
    bool m_actorPickingEnabled = false;
    bool m_faceSelectionModeEnabled = false;  // For sketch on face workflow
    bool m_locatorBuilt = false;
    double m_tubeDiameter = 50.0;
    double m_axisSnapTolerance = 20.0;  // mm - snap distance for axis

    // Drag state
    bool m_isDragging = false;
    int m_dragPointIndex = -1;
    int m_lastMouseX = 0;
    int m_lastMouseY = 0;
    double m_dragStartPos[3] = {0, 0, 0};  // Position before drag started

    // Plane resize drag state
    bool m_isResizingPlane = false;
    int m_resizePlaneId = -1;
    int m_resizeHandleIndex = -1;     // 0=+X, 1=-X, 2=+Y, 3=-Y
    int m_resizeStartMouseX = 0;
    int m_resizeStartMouseY = 0;
    double m_resizeStartSize = 0.0;

    // Picked point drag state (for datum creation mode)
    bool m_isDraggingPickedPoint = false;
    int m_dragPickedPointIndex = -1;
    double m_dragPickedPointStartPos[3] = {0, 0, 0};
};
