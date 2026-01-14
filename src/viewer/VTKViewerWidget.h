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

    // Accessors
    vtkRenderer* getRenderer() const { return m_renderer; }
    CustomInteractorStyle* interactorStyle() const;
    vtkActor* meshActor() const { return vtkActor::SafeDownCast(m_meshActor); }

    /**
     * @brief Set a custom interactor style (for drawing mode)
     * @param style The new style to use, or nullptr to restore default
     */
    void setCustomInteractorStyle(vtkInteractorObserver* style);

    /**
     * @brief Restore the default interactor style
     */
    void restoreDefaultInteractorStyle();

signals:
    void pointPicked(double x, double y, double z);
    void cellPicked(vtkIdType cellId);
    void centerlinePicked(double x, double y, double z,
                          double axisX, double axisY, double axisZ,
                          double radius);

    // Segment mode signals
    void segmentPointAdded(int index, double x, double y, double z);
    void segmentPointMoved(int index, double x, double y, double z);
    void segmentPointSelected(int index);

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
};
