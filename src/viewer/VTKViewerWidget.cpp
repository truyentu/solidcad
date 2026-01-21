/**
 * @file VTKViewerWidget.cpp
 * @brief VTK 3D Viewer Widget implementation
 */

#include "VTKViewerWidget.h"
#include "CustomInteractorStyle.h"
#include "TubePreviewManager.h"
#include "DatumVisualizer.h"
#include "core/pcl/PclBridge.h"
#include "core/pcl/SnapPicker.h"
#include "core/datum/DatumManager.h"

#include <QUndoStack>
#include <cmath>

#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkCamera.h>
#include <vtkLight.h>
#include <vtkLightCollection.h>
#include <vtkPolyDataNormals.h>
#include <vtkLODActor.h>
#include <vtkStripper.h>
#include <vtkPointData.h>
#include <vtkCameraOrientationRepresentation.h>

#ifdef TUBECAD_NEW_MODEL
#include <BRepMesh_IncrementalMesh.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <TopLoc_Location.hxx>
#include <vtkPoints.h>
#include <vtkCellArray.h>
#include <vtkTriangle.h>
#endif

VTKViewerWidget::VTKViewerWidget(QWidget* parent)
    : QVTKOpenGLNativeWidget(parent)
    , m_xrayEnabled(false)
    , m_pickingEnabled(false)
    , m_actorPickingEnabled(false)
    , m_snapEnabled(false)
    , m_segmentModeEnabled(false)
    , m_originalOpacity(1.0)
    , m_useLOD(false)
    , m_tubeDiameter(50.0)
    , m_pclBridge(nullptr)
    , m_snapPicker(nullptr)
    , m_tubePreview(nullptr)
    , m_segmentManager(nullptr)
#ifdef TUBECAD_NEW_MODEL
    , m_featureShapeActor(nullptr)
#endif
{
    initialize();
}

VTKViewerWidget::~VTKViewerWidget()
{
    delete m_pclBridge;
    delete m_snapPicker;
    delete m_tubePreview;
}

void VTKViewerWidget::initialize()
{
    // 1. Create Render Window (MUST use Generic for Qt integration)
    m_renderWindow = vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New();

    // Enable alpha bit planes BEFORE attaching to Qt widget
    // This is required for depth peeling transparency to work
    m_renderWindow->SetAlphaBitPlanes(1);
    m_renderWindow->SetMultiSamples(0);  // Disable multisampling for depth peeling

    setRenderWindow(m_renderWindow);

    // 2. Setup renderer
    setupRenderer();

    // 3. Setup interactor style
    setupInteractor();

    // 4. Setup lighting
    setupLighting();

    // 5. Enable depth peeling for X-Ray mode
    enableDepthPeeling();

    // 6. Initialize snap system
    initializeSnapSystem();

    // 7. Initialize tube preview manager
    m_tubePreview = new TubePreviewManager(m_renderer, this);
    m_tubePreview->setTubeRadius(m_tubeDiameter / 2.0);

    // 8. Initialize camera orientation widget (ViewCube-like)
    m_cameraOrientWidget = vtkSmartPointer<vtkCameraOrientationWidget>::New();
    m_cameraOrientWidget->SetParentRenderer(m_renderer);

    // Get the representation to configure cube appearance
    auto* rep = vtkCameraOrientationRepresentation::SafeDownCast(
        m_cameraOrientWidget->GetRepresentation());
    if (rep) {
        // Configure the cube size (default is quite small)
        // The representation shows a 3D cube with face labels
        rep->AnchorToLowerRight();
    }

    // Enable the widget
    m_cameraOrientWidget->On();
    m_cameraOrientWidget->On();
}

void VTKViewerWidget::setupRenderer()
{
    m_renderer = vtkSmartPointer<vtkRenderer>::New();

    // Background - light gray (soft white)
    m_renderer->SetBackground(0.9, 0.9, 0.9);   // Light gray
    m_renderer->SetBackground2(0.95, 0.95, 0.95);  // Lighter
    m_renderer->GradientBackgroundOn();

    m_renderWindow->AddRenderer(m_renderer);
}

void VTKViewerWidget::setupInteractor()
{
    m_interactorStyle = vtkSmartPointer<CustomInteractorStyle>::New();
    m_interactorStyle->SetDefaultRenderer(m_renderer);

    auto interactor = m_renderWindow->GetInteractor();
    interactor->SetInteractorStyle(m_interactorStyle);

    // Connect picking signals
    connect(m_interactorStyle.Get(), &CustomInteractorStyle::pointPicked,
            this, &VTKViewerWidget::pointPicked);
    connect(m_interactorStyle.Get(), &CustomInteractorStyle::cellPicked,
            this, &VTKViewerWidget::cellPicked);
    connect(m_interactorStyle.Get(), &CustomInteractorStyle::actorPicked,
            this, &VTKViewerWidget::actorPicked);

    // Connect picked point drag signals (for datum creation mode)
    connect(m_interactorStyle.Get(), &CustomInteractorStyle::pickedPointDragStarted,
            this, &VTKViewerWidget::pickedPointDragStarted);
    connect(m_interactorStyle.Get(), &CustomInteractorStyle::pickedPointDragged,
            this, &VTKViewerWidget::pickedPointDragged);
    connect(m_interactorStyle.Get(), &CustomInteractorStyle::pickedPointDragEnded,
            this, &VTKViewerWidget::pickedPointDragEnded);

    // Connect plane orientation signal (double-click on plane)
    connect(m_interactorStyle.Get(), &CustomInteractorStyle::planeOrientRequested,
            this, &VTKViewerWidget::planeOrientRequested);
}

void VTKViewerWidget::setupLighting()
{
    // Remove default lights
    m_renderer->RemoveAllLights();

    // Key light (main) - follows camera
    auto keyLight = vtkSmartPointer<vtkLight>::New();
    keyLight->SetLightTypeToCameraLight();
    keyLight->SetPosition(1, 1, 1);
    keyLight->SetIntensity(0.7);
    keyLight->SetColor(1.0, 1.0, 1.0);
    m_renderer->AddLight(keyLight);

    // Fill light (softer, opposite side) - follows camera
    auto fillLight = vtkSmartPointer<vtkLight>::New();
    fillLight->SetLightTypeToCameraLight();
    fillLight->SetPosition(-1, 0.5, -1);
    fillLight->SetIntensity(0.5);
    fillLight->SetColor(0.9, 0.9, 1.0);
    m_renderer->AddLight(fillLight);

    // Back light (rim) - follows camera
    auto backLight = vtkSmartPointer<vtkLight>::New();
    backLight->SetLightTypeToCameraLight();
    backLight->SetPosition(0, -1, -0.5);
    backLight->SetIntensity(0.4);
    m_renderer->AddLight(backLight);

    // Ambient light - provides base illumination from all directions
    auto ambientLight = vtkSmartPointer<vtkLight>::New();
    ambientLight->SetLightTypeToCameraLight();
    ambientLight->SetPosition(0, 0, 1);
    ambientLight->SetIntensity(0.3);
    ambientLight->SetAmbientColor(1.0, 1.0, 1.0);
    ambientLight->SetDiffuseColor(0.3, 0.3, 0.3);
    m_renderer->AddLight(ambientLight);

    // Set global ambient lighting
    m_renderer->SetAmbient(0.2, 0.2, 0.2);
}

void VTKViewerWidget::enableDepthPeeling()
{
    // Note: SetAlphaBitPlanes and SetMultiSamples are called in initialize()
    // before setRenderWindow() - this is required for depth peeling to work

    // Enable depth peeling for correct transparency rendering
    m_renderer->SetUseDepthPeeling(1);
    m_renderer->SetMaximumNumberOfPeels(100);
    m_renderer->SetOcclusionRatio(0.1);

    // Enable FXAA for better edge quality
    m_renderer->SetUseFXAA(true);
}

void VTKViewerWidget::setMeshData(vtkPolyData* polyData)
{
    if (!polyData) return;
    setMeshData(vtkSmartPointer<vtkPolyData>(polyData));
}

void VTKViewerWidget::setMeshData(vtkSmartPointer<vtkPolyData> polyData)
{
    if (!polyData) return;

    vtkIdType numPolys = polyData->GetNumberOfPolys();
    m_useLOD = (numPolys > 500000);  // Use LOD for meshes > 500K triangles

    const bool isVeryLarge = numPolys > 2000000;  // > 2M
    const bool isLarge = numPolys > 500000;       // > 500K

    vtkSmartPointer<vtkPolyData> displayData = polyData;

    // Compute normals only if not already present and mesh is not huge
    if (!polyData->GetPointData()->GetNormals() && !isVeryLarge) {
        auto normals = vtkSmartPointer<vtkPolyDataNormals>::New();
        normals->SetInputData(polyData);
        normals->ComputePointNormalsOn();
        normals->ComputeCellNormalsOff();  // Skip cell normals for speed
        normals->SplittingOff();
        normals->Update();
        displayData = normals->GetOutput();
    }

    // Optimize geometry for GPU: convert to triangle strips for medium meshes
    // Skip for very large meshes - the overhead isn't worth it
    if (isLarge && !isVeryLarge) {
        auto stripper = vtkSmartPointer<vtkStripper>::New();
        stripper->SetInputData(displayData);
        stripper->Update();
        displayData = stripper->GetOutput();
    }

    // Create mapper with GPU optimizations
    m_meshMapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    m_meshMapper->SetInputData(displayData);
    m_meshMapper->ScalarVisibilityOff();

    // Enable static mode for unchanging geometry (improves VBO usage)
    m_meshMapper->StaticOn();

    // Create LOD actor for better performance with large meshes
    if (!m_meshActor) {
        m_meshActor = vtkSmartPointer<vtkLODActor>::New();
        m_renderer->AddActor(m_meshActor);
    }

    m_meshActor->SetMapper(m_meshMapper);

    // Configure LOD for large meshes - more aggressive for very large
    if (isVeryLarge) {
        m_meshActor->SetNumberOfCloudPoints(numPolys / 50);  // 2% as points
    } else if (m_useLOD) {
        m_meshActor->SetNumberOfCloudPoints(numPolys / 10);  // 10% as points
    }

    // Material properties
    auto property = m_meshActor->GetProperty();
    property->SetColor(0.53, 0.81, 0.98);     // Light sky blue
    property->SetAmbient(0.1);
    property->SetDiffuse(0.7);
    property->SetSpecular(0.3);
    property->SetSpecularPower(20);

    // Edge display (optional)
    property->EdgeVisibilityOff();

    // Update locator for picking
    m_interactorStyle->SetMeshData(polyData);

    // Initialize PclBridge for snap-to-centerline (use displayData which has normals)
    if (m_pclBridge) {
        m_pclBridge->initialize(displayData);
    }

    // Render
    m_renderWindow->Render();
}

void VTKViewerWidget::clearMesh()
{
    if (m_meshActor) {
        m_renderer->RemoveActor(m_meshActor);
        m_meshActor = nullptr;
        m_meshMapper = nullptr;
    }
    m_renderWindow->Render();
}

void VTKViewerWidget::setXRayMode(bool enabled)
{
    m_xrayEnabled = enabled;

    if (m_meshActor) {
        auto property = m_meshActor->GetProperty();

        if (enabled) {
            m_originalOpacity = property->GetOpacity();
            property->SetOpacity(0.3);
            property->EdgeVisibilityOn();
            property->SetEdgeColor(0.0, 0.0, 0.0);
            property->SetLineWidth(1.0);
        } else {
            property->SetOpacity(m_originalOpacity);
            property->EdgeVisibilityOff();
        }

        m_renderWindow->Render();
    }
}

void VTKViewerWidget::resetCamera()
{
    m_renderer->ResetCamera();
    m_renderWindow->Render();
}

void VTKViewerWidget::setViewFront()
{
    auto camera = m_renderer->GetActiveCamera();
    m_renderer->ResetCamera();

    double* focalPoint = camera->GetFocalPoint();
    double distance = camera->GetDistance();

    camera->SetPosition(focalPoint[0], focalPoint[1], focalPoint[2] + distance);
    camera->SetViewUp(0, 1, 0);

    m_renderer->ResetCameraClippingRange();
    m_renderWindow->Render();
}

void VTKViewerWidget::setViewBack()
{
    auto camera = m_renderer->GetActiveCamera();
    m_renderer->ResetCamera();

    double* focalPoint = camera->GetFocalPoint();
    double distance = camera->GetDistance();

    camera->SetPosition(focalPoint[0], focalPoint[1], focalPoint[2] - distance);
    camera->SetViewUp(0, 1, 0);

    m_renderer->ResetCameraClippingRange();
    m_renderWindow->Render();
}

void VTKViewerWidget::setViewTop()
{
    auto camera = m_renderer->GetActiveCamera();
    m_renderer->ResetCamera();

    double* focalPoint = camera->GetFocalPoint();
    double distance = camera->GetDistance();

    camera->SetPosition(focalPoint[0], focalPoint[1] + distance, focalPoint[2]);
    camera->SetViewUp(0, 0, -1);

    m_renderer->ResetCameraClippingRange();
    m_renderWindow->Render();
}

void VTKViewerWidget::setViewBottom()
{
    auto camera = m_renderer->GetActiveCamera();
    m_renderer->ResetCamera();

    double* focalPoint = camera->GetFocalPoint();
    double distance = camera->GetDistance();

    camera->SetPosition(focalPoint[0], focalPoint[1] - distance, focalPoint[2]);
    camera->SetViewUp(0, 0, 1);

    m_renderer->ResetCameraClippingRange();
    m_renderWindow->Render();
}

void VTKViewerWidget::setViewLeft()
{
    auto camera = m_renderer->GetActiveCamera();
    m_renderer->ResetCamera();

    double* focalPoint = camera->GetFocalPoint();
    double distance = camera->GetDistance();

    camera->SetPosition(focalPoint[0] - distance, focalPoint[1], focalPoint[2]);
    camera->SetViewUp(0, 1, 0);

    m_renderer->ResetCameraClippingRange();
    m_renderWindow->Render();
}

void VTKViewerWidget::setViewRight()
{
    auto camera = m_renderer->GetActiveCamera();
    m_renderer->ResetCamera();

    double* focalPoint = camera->GetFocalPoint();
    double distance = camera->GetDistance();

    camera->SetPosition(focalPoint[0] + distance, focalPoint[1], focalPoint[2]);
    camera->SetViewUp(0, 1, 0);

    m_renderer->ResetCameraClippingRange();
    m_renderWindow->Render();
}

void VTKViewerWidget::setViewIsometric()
{
    auto camera = m_renderer->GetActiveCamera();
    m_renderer->ResetCamera();

    double* focalPoint = camera->GetFocalPoint();
    double distance = camera->GetDistance();

    // Isometric: equal angles from all axes
    double d = distance / 1.732; // sqrt(3)
    camera->SetPosition(focalPoint[0] + d, focalPoint[1] + d, focalPoint[2] + d);
    camera->SetViewUp(0, 1, 0);

    m_renderer->ResetCameraClippingRange();
    m_renderWindow->Render();
}

void VTKViewerWidget::setPickingEnabled(bool enabled)
{
    m_pickingEnabled = enabled;
    m_interactorStyle->SetPickingEnabled(enabled);
}

void VTKViewerWidget::setActorPickingEnabled(bool enabled)
{
    m_actorPickingEnabled = enabled;
    m_interactorStyle->SetActorPickingEnabled(enabled);
}

void VTKViewerWidget::setSnapEnabled(bool enabled)
{
    m_snapEnabled = enabled;
    m_interactorStyle->SetSnapEnabled(enabled);
}

void VTKViewerWidget::initializeSnapSystem()
{
    // Create PclBridge for KdTree spatial search
    m_pclBridge = new PclBridge(this);

    // Create SnapPicker for RANSAC cylinder fitting
    m_snapPicker = new SnapPicker(this);
    m_snapPicker->setPclBridge(m_pclBridge);

    // Connect to interactor style
    m_interactorStyle->SetPclBridge(m_pclBridge);
    m_interactorStyle->SetSnapPicker(m_snapPicker);

    // Connect centerline picked signal
    connect(m_interactorStyle.Get(), &CustomInteractorStyle::centerlinePicked,
            this, &VTKViewerWidget::centerlinePicked);
}

void VTKViewerWidget::setTubeDiameter(double diameter)
{
    m_tubeDiameter = diameter;

    // Update interactor style for offset calculation
    m_interactorStyle->SetTubeDiameter(diameter);

    // Update tube preview
    if (m_tubePreview) {
        m_tubePreview->setTubeRadius(diameter / 2.0);
        m_tubePreview->updateVisualization();
        m_renderWindow->Render();
    }
}

void VTKViewerWidget::setMeshOpacity(double opacity)
{
    if (m_meshActor) {
        m_meshActor->GetProperty()->SetOpacity(opacity);
        m_renderWindow->Render();
    }
}

void VTKViewerWidget::setSegmentModeEnabled(bool enabled)
{
    m_segmentModeEnabled = enabled;
    m_interactorStyle->SetSegmentModeEnabled(enabled);
}

void VTKViewerWidget::setSegmentManager(SegmentManager* manager)
{
    m_segmentManager = manager;
    m_interactorStyle->SetSegmentManager(manager);

    // Connect signals from interactor style to VTKViewerWidget
    if (m_interactorStyle) {
        connect(m_interactorStyle.Get(), &CustomInteractorStyle::segmentPointAdded,
                this, &VTKViewerWidget::segmentPointAdded);
        connect(m_interactorStyle.Get(), &CustomInteractorStyle::segmentPointMoved,
                this, &VTKViewerWidget::segmentPointMoved);
        connect(m_interactorStyle.Get(), &CustomInteractorStyle::segmentPointSelected,
                this, &VTKViewerWidget::segmentPointSelected);
    }
}

CustomInteractorStyle* VTKViewerWidget::interactorStyle() const
{
    return m_interactorStyle.Get();
}

void VTKViewerWidget::setMeshVisible(bool visible)
{
    if (m_meshActor) {
        m_meshActor->SetVisibility(visible ? 1 : 0);
        m_renderWindow->Render();
    }
}

bool VTKViewerWidget::isMeshVisible() const
{
    if (m_meshActor) {
        return m_meshActor->GetVisibility() != 0;
    }
    return false;
}

void VTKViewerWidget::setUndoStack(QUndoStack* stack)
{
    if (m_interactorStyle) {
        m_interactorStyle->SetUndoStack(stack);
    }
}

void VTKViewerWidget::setDatumManager(DatumManager* manager)
{
    if (m_interactorStyle) {
        m_interactorStyle->SetDatumManager(manager);
    }
}

void VTKViewerWidget::setDatumVisualizer(DatumVisualizer* visualizer)
{
    if (m_interactorStyle) {
        m_interactorStyle->SetDatumVisualizer(visualizer);
    }
}

void VTKViewerWidget::setAxisSnapTolerance(double tolerance)
{
    if (m_interactorStyle) {
        m_interactorStyle->SetAxisSnapTolerance(tolerance);
    }
}

double VTKViewerWidget::axisSnapTolerance() const
{
    if (m_interactorStyle) {
        return m_interactorStyle->GetAxisSnapTolerance();
    }
    return 20.0;  // Default
}

void VTKViewerWidget::setCustomInteractorStyle(vtkInteractorObserver* style)
{
    if (!m_renderWindow) return;

    auto interactor = m_renderWindow->GetInteractor();
    if (!interactor) return;

    if (style) {
        interactor->SetInteractorStyle(style);
    } else {
        // Restore default
        restoreDefaultInteractorStyle();
    }
}

void VTKViewerWidget::restoreDefaultInteractorStyle()
{
    if (!m_renderWindow || !m_interactorStyle) return;

    auto interactor = m_renderWindow->GetInteractor();
    if (interactor) {
        interactor->SetInteractorStyle(m_interactorStyle);
    }
}

void VTKViewerWidget::orientCameraToPlane(double normalX, double normalY, double normalZ,
                                           double centerX, double centerY, double centerZ)
{
    if (!m_renderer) return;

    auto camera = m_renderer->GetActiveCamera();
    if (!camera) return;

    // Reset camera first to get proper distance
    m_renderer->ResetCamera();
    double distance = camera->GetDistance();

    // Position camera along the plane normal, looking at the center
    camera->SetFocalPoint(centerX, centerY, centerZ);
    camera->SetPosition(centerX + normalX * distance,
                        centerY + normalY * distance,
                        centerZ + normalZ * distance);

    // Calculate view up vector (perpendicular to normal)
    // Try to use world Y as up, unless normal is parallel to Y
    double upX = 0.0, upY = 1.0, upZ = 0.0;

    // Check if normal is close to Y axis
    double dotY = std::abs(normalY);
    if (dotY > 0.9) {
        // Normal is close to Y, use Z as up instead
        upX = 0.0;
        upY = 0.0;
        upZ = (normalY > 0) ? -1.0 : 1.0;
    }

    camera->SetViewUp(upX, upY, upZ);

    m_renderer->ResetCameraClippingRange();
    m_renderWindow->Render();
}

void VTKViewerWidget::setCameraOrientationWidgetVisible(bool visible)
{
    if (m_cameraOrientWidget) {
        if (visible) {
            m_cameraOrientWidget->On();
        } else {
            m_cameraOrientWidget->Off();
        }
        m_renderWindow->Render();
    }
}

#ifdef TUBECAD_NEW_MODEL
void VTKViewerWidget::setPartDocumentShape(const TopoDS_Shape& shape)
{
    // Remove existing actor
    if (m_featureShapeActor) {
        m_renderer->RemoveActor(m_featureShapeActor);
        m_featureShapeActor = nullptr;
    }

    if (shape.IsNull()) {
        m_renderWindow->Render();
        return;
    }

    // Mesh the shape
    BRepMesh_IncrementalMesh mesher(shape, 0.1, false, 0.5, true);

    // Create VTK data structures
    vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();
    vtkSmartPointer<vtkCellArray> triangles = vtkSmartPointer<vtkCellArray>::New();

    int pointOffset = 0;

    // Extract triangles from each face
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        TopoDS_Face face = TopoDS::Face(exp.Current());
        TopLoc_Location loc;
        Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);

        if (tri.IsNull()) continue;

        // Add nodes
        const TColgp_Array1OfPnt& nodes = tri->Nodes();
        for (int i = nodes.Lower(); i <= nodes.Upper(); i++) {
            gp_Pnt p = nodes(i).Transformed(loc);
            points->InsertNextPoint(p.X(), p.Y(), p.Z());
        }

        // Add triangles
        const Poly_Array1OfTriangle& tris = tri->Triangles();
        for (int i = tris.Lower(); i <= tris.Upper(); i++) {
            int n1, n2, n3;
            tris(i).Get(n1, n2, n3);

            vtkSmartPointer<vtkTriangle> vtri = vtkSmartPointer<vtkTriangle>::New();
            vtri->GetPointIds()->SetId(0, pointOffset + n1 - 1);
            vtri->GetPointIds()->SetId(1, pointOffset + n2 - 1);
            vtri->GetPointIds()->SetId(2, pointOffset + n3 - 1);
            triangles->InsertNextCell(vtri);
        }

        pointOffset += nodes.Size();
    }

    // Create polydata
    vtkSmartPointer<vtkPolyData> polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetPolys(triangles);

    // Create mapper and actor
    vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    m_featureShapeActor = vtkSmartPointer<vtkActor>::New();
    m_featureShapeActor->SetMapper(mapper);
    m_featureShapeActor->GetProperty()->SetColor(0.7, 0.7, 0.85);
    m_featureShapeActor->GetProperty()->SetAmbient(0.3);
    m_featureShapeActor->GetProperty()->SetDiffuse(0.7);
    m_featureShapeActor->GetProperty()->SetSpecular(0.2);

    m_renderer->AddActor(m_featureShapeActor);
    m_renderWindow->Render();
}
#endif
