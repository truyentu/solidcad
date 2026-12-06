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
#include <TopoDS_Face.hxx>
#include <gp_Pln.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>
#include <gp_Pnt.hxx>
#include <core/tube/TubeConversionOverlay.h>
#include <core/import/step/OdBoundaryMapper.h>
#include <vector>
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
    void setRawRayPickMode(bool enabled);
    bool isRawRayPickMode() const { return m_rawRayPickMode; }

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

    // Mesh visibility and custom interactor style
    void setMeshVisible(bool visible);
    bool isMeshVisible() const;
    void setCustomInteractorStyle(vtkInteractorObserver* style);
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
    void setPreviewSourceShape(const TopoDS_Shape& shape);
    void setPreviewStraightShape(const TopoDS_Shape& shape,
                                 const gp_Trsf& previewTransform = gp_Trsf());
    void setFeatureCorrespondence(
        const std::vector<TubeCAD::Import::MappedBoundaryFeature>& features,
        const gp_Trsf& straightTransform = gp_Trsf());
    void highlightFeature(const QString& featureId);
    void clearSolidWorksPayloadPreview();

    // Tube conversion overlays (Spec 05 §4). Separate actors, never written
    // back into any shape.
    void setCenterlineOverlay(const std::vector<gp_Pnt>& polyline);
    void setBendMarkers(const std::vector<TubeCAD::Tube::BendMarker>& markers,
                        double outerRadiusMm);
    void setDatumOverlay(const TubeCAD::Tube::TubeDatum& datum,
                         const std::vector<gp_Pnt>& thetaZeroLine,
                         double outerRadiusMm);
    void clearTubeOverlays();

    /**
     * @brief Set visibility of the feature shape actor
     * @param visible true to show, false to hide
     *
     * Used to hide 3D features when entering sketch edit mode
     */
    void setFeatureShapeVisible(bool visible);
    bool isFeatureShapeVisible() const;
    vtkActor* featureShapeActor() const { return m_featureShapeActor; }

    // === Face Picking ===

    /**
     * @brief Information about a picked face
     */
    struct PickedFaceInfo {
        TopoDS_Face face;       ///< The picked face (may be null)
        gp_Pln plane;           ///< Plane geometry (valid only if isPlanar)
        bool isPlanar = false;  ///< True if face is a flat plane
        bool isValid = false;   ///< True if a face was actually picked
    };

    /**
     * @brief Pick a face at the given screen coordinates
     * @param screenX, screenY Screen coordinates
     * @return Information about the picked face
     */
    PickedFaceInfo pickFaceAtScreenPos(int screenX, int screenY) const;

    /**
     * @brief Get face at VTK cell index
     * @param cellIndex The VTK cell (triangle) index
     * @return Face index (0-based) or -1 if not found
     */
    int getFaceIndexAtCell(vtkIdType cellIndex) const;

    /**
     * @brief Get TopoDS_Face by index
     * @param faceIndex 0-based face index
     * @return The face, or null face if invalid
     */
    TopoDS_Face getFaceByIndex(int faceIndex) const;

    /**
     * @brief Get number of faces in current shape
     */
    int faceCount() const { return static_cast<int>(m_faceList.size()); }

    /**
     * @brief Enable/disable face selection mode
     * When enabled, clicking on feature shape will emit faceClicked signal
     */
    void setFaceSelectionModeEnabled(bool enabled);
    bool isFaceSelectionModeEnabled() const { return m_faceSelectionMode; }
#endif

signals:
    void pointPicked(double x, double y, double z);
    void viewportRayPicked(double ox, double oy, double oz, double dx, double dy, double dz);
    void cellPicked(vtkIdType cellId);
    void centerlinePicked(double x, double y, double z,
                          double axisX, double axisY, double axisZ,
                          double radius);
    void actorPicked(vtkActor* actor, double x, double y, double z);
    void planeOrientRequested(double normalX, double normalY, double normalZ,
                               double centerX, double centerY, double centerZ);
#ifdef TUBECAD_NEW_MODEL
    void facePicked(int faceIndex, bool isPlanar);
    void faceClicked(int screenX, int screenY);  ///< Emitted when face is clicked during selection mode
#endif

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
    bool m_rawRayPickMode = false;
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
    vtkSmartPointer<vtkActor> m_previewSourceActor;
    vtkSmartPointer<vtkActor> m_previewStraightActor;

    // Overlay props grouped by kind so each setter replaces only its own.
    std::vector<vtkSmartPointer<vtkProp>> m_centerlineOverlayProps;
    std::vector<vtkSmartPointer<vtkProp>> m_bendOverlayProps;
    std::vector<vtkSmartPointer<vtkProp>> m_datumOverlayProps;
    struct FeatureOverlayEntry {
        QString id;
        std::vector<vtkSmartPointer<vtkActor>> actors;
    };
    std::vector<FeatureOverlayEntry> m_featureOverlayEntries;
    void replaceOverlayProps(std::vector<vtkSmartPointer<vtkProp>>& slot,
                             std::vector<vtkSmartPointer<vtkProp>> props);

    vtkSmartPointer<vtkActor> createShapeActor(const TopoDS_Shape& shape,
                                               double red,
                                               double green,
                                               double blue,
                                               double opacity,
                                               const gp_Vec& offset,
                                               bool pickable,
                                               bool updateFaceMappings);

    // Face picking support
    struct FaceMapping {
        TopoDS_Face face;
        vtkIdType startCell;
        vtkIdType endCell;  // exclusive
    };
    std::vector<FaceMapping> m_faceMappings;
    std::vector<TopoDS_Face> m_faceList;  // All faces for quick access

    // Face selection mode
    bool m_faceSelectionMode = false;
#endif
};
