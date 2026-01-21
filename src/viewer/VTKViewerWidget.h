/**
 * @file VTKViewerWidget.h
 * @brief VTK 3D Viewer Widget với Qt integration
 */

#pragma once

#include <QVTKOpenGLNativeWidget.h>
#include <vtkSmartPointer.h>
#include <vtkRenderer.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkActor.h>
#include <vtkPolyDataMapper.h>
#include <vtkLODActor.h>
#include <vtkCameraOrientationWidget.h>

#ifdef TUBECAD_NEW_MODEL
#include <TopoDS_Shape.hxx>
#endif

// Forward declarations
class vtkPolyData;
class vtkInteractorObserver;
class CustomInteractorStyle;
class PclBridge;
class SnapPicker;
class TubePreviewManager;
class SegmentManager;

/**
 * @class VTKViewerWidget
 * @brief Widget hiển thị 3D sử dụng VTK
 *
 * Hỗ trợ:
 * - Hiển thị mesh STL (với LOD cho file lớn)
 * - X-Ray mode (Depth Peeling)
 * - Point picking
 * - Standard camera views
 */
class VTKViewerWidget : public QVTKOpenGLNativeWidget
{
    Q_OBJECT

public:
    explicit VTKViewerWidget(QWidget* parent = nullptr);
    ~VTKViewerWidget() override;

    // Mesh operations
    void setMeshData(vtkSmartPointer<vtkPolyData> polyData);
    void setMeshData(vtkPolyData* polyData);  // Overload for raw pointer
    void clearMesh();

    // View modes
    void setXRayMode(bool enabled);
    bool isXRayMode() const { return m_xrayEnabled; }

    // Camera operations
    void resetCamera();
    void setViewFront();
    void setViewBack();
    void setViewTop();
    void setViewBottom();
    void setViewLeft();
    void setViewRight();
    void setViewIsometric();

    // Picking
    void setPickingEnabled(bool enabled);
    bool isPickingEnabled() const { return m_pickingEnabled; }

    // Actor picking (for picking plane/axis actors)
    void setActorPickingEnabled(bool enabled);
    bool isActorPickingEnabled() const { return m_actorPickingEnabled; }

    // Snap-to-centerline (Phase 2)
    void setSnapEnabled(bool enabled);
    bool isSnapEnabled() const { return m_snapEnabled; }

    // Tube Preview (Phase 5)
    void setTubeDiameter(double diameter);
    double tubeDiameter() const { return m_tubeDiameter; }
    TubePreviewManager* tubePreview() { return m_tubePreview; }

    // Mesh appearance
    void setMeshOpacity(double opacity);

    // Segment mode
    void setSegmentModeEnabled(bool enabled);
    bool isSegmentModeEnabled() const { return m_segmentModeEnabled; }
    void setSegmentManager(SegmentManager* manager);
    SegmentManager* segmentManager() { return m_segmentManager; }

    // Undo/Redo support
    void setUndoStack(class QUndoStack* stack);

    // DatumManager for snap-to-axis
    void setDatumManager(class DatumManager* manager);

    // DatumVisualizer for resize handles
    void setDatumVisualizer(class DatumVisualizer* visualizer);

    // Axis snap tolerance
    void setAxisSnapTolerance(double tolerance);
    double axisSnapTolerance() const;

    // Accessors
    vtkRenderer* getRenderer() const { return m_renderer; }
    CustomInteractorStyle* interactorStyle() const;
    vtkActor* meshActor() const { return vtkActor::SafeDownCast(m_meshActor); }

    /**
     * @brief Set mesh visibility
     * @param visible true to show, false to hide
     */
    void setMeshVisible(bool visible);

    /**
     * @brief Check if mesh is visible
     */
    bool isMeshVisible() const;

    /**
     * @brief Set a custom interactor style (for drawing mode)
     * @param style The new style to use, or nullptr to restore default
     */
    void setCustomInteractorStyle(vtkInteractorObserver* style);

    /**
     * @brief Restore the default interactor style
     */
    void restoreDefaultInteractorStyle();

    // === View Orientation ===

    /**
     * @brief Orient camera to look at a plane (plane normal facing camera)
     * @param normal The plane normal direction
     * @param center The plane center point
     */
    void orientCameraToPlane(double normalX, double normalY, double normalZ,
                              double centerX, double centerY, double centerZ);

    /**
     * @brief Enable/disable the camera orientation widget (ViewCube)
     */
    void setCameraOrientationWidgetVisible(bool visible);

#ifdef TUBECAD_NEW_MODEL
    /**
     * @brief Set and display a TopoDS_Shape from PartDocument
     * @param shape The OCCT shape to visualize
     */
    void setPartDocumentShape(const TopoDS_Shape& shape);
#endif

signals:
    void pointPicked(double x, double y, double z);
    void cellPicked(vtkIdType cellId);
    void centerlinePicked(double x, double y, double z,
                          double axisX, double axisY, double axisZ,
                          double radius);
    void actorPicked(vtkActor* actor, double x, double y, double z);
    void planeOrientRequested(double normalX, double normalY, double normalZ,
                               double centerX, double centerY, double centerZ);

    // Segment mode signals
    void segmentPointAdded(int index, double x, double y, double z);
    void segmentPointMoved(int index, double x, double y, double z);
    void segmentPointSelected(int index);

    // Picked point drag signals (for datum creation mode)
    void pickedPointDragStarted(int index);
    void pickedPointDragged(int index, double x, double y, double z);
    void pickedPointDragEnded(int index, double x, double y, double z);

private:
    void initialize();
    void setupRenderer();
    void setupInteractor();
    void setupLighting();
    void enableDepthPeeling();
    void initializeSnapSystem();

    // VTK Components
    vtkSmartPointer<vtkGenericOpenGLRenderWindow> m_renderWindow;
    vtkSmartPointer<vtkRenderer> m_renderer;
    vtkSmartPointer<CustomInteractorStyle> m_interactorStyle;

    // Mesh display - use LODActor for large meshes
    vtkSmartPointer<vtkLODActor> m_meshActor;
    vtkSmartPointer<vtkPolyDataMapper> m_meshMapper;

    // State
    bool m_xrayEnabled;
    bool m_pickingEnabled;
    bool m_actorPickingEnabled;
    bool m_snapEnabled;
    bool m_segmentModeEnabled;
    double m_originalOpacity;
    bool m_useLOD;
    double m_tubeDiameter;

    // Snap-to-centerline (Phase 2)
    PclBridge* m_pclBridge;
    SnapPicker* m_snapPicker;

    // Tube Preview (Phase 5)
    TubePreviewManager* m_tubePreview;

    // Segment Manager
    SegmentManager* m_segmentManager;

    // Camera Orientation Widget (ViewCube-like)
    vtkSmartPointer<vtkCameraOrientationWidget> m_cameraOrientWidget;

#ifdef TUBECAD_NEW_MODEL
    // Actor for displaying OCCT feature shapes
    vtkSmartPointer<vtkActor> m_featureShapeActor;
#endif
};
