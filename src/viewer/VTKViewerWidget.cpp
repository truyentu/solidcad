/**
 * @file VTKViewerWidget.cpp
 * @brief VTK 3D Viewer Widget implementation
 */

#include "VTKViewerWidget.h"
#include "CustomInteractorStyle.h"
#include "TubePreviewManager.h"
#include "DatumVisualizer.h"
#include "viewer/VtkPclBridge.h"
#include "core/pcl/SnapPicker.h"
#include "core/datum/DatumManager.h"

#include <QUndoStack>
#include <QDebug>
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
#include <Poly_Triangle.hxx>
#include <TopLoc_Location.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <vtkPoints.h>
#include <vtkCellArray.h>
#include <vtkTriangle.h>
#include <vtkCellPicker.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkTextProperty.h>
#include <vtkProp.h>
#include <gp_Ax3.hxx>
#include <algorithm>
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
    , m_previewSourceActor(nullptr)
    , m_previewStraightActor(nullptr)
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

    // Enable alpha bit planes BEFORE attaching to Qt widget (required for depth peeling)
    m_renderWindow->SetAlphaBitPlanes(1);
    m_renderWindow->SetMultiSamples(0);  // Disable multisampling for depth peeling
    m_renderWindow->SetStereoCapableWindow(0);
    m_renderWindow->SetStereoRender(0);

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

    // Get the representation to configure lower-right cube anchor
    auto* rep = vtkCameraOrientationRepresentation::SafeDownCast(
        m_cameraOrientWidget->GetRepresentation());
    if (rep) rep->AnchorToLowerRight();

    // Enable the widget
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
    connect(m_interactorStyle.Get(), &CustomInteractorStyle::viewportRayPicked,
            this, &VTKViewerWidget::viewportRayPicked);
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

#ifdef TUBECAD_NEW_MODEL
    // Connect face selection signal (for sketch on face workflow)
    connect(m_interactorStyle.Get(), &CustomInteractorStyle::faceClicked,
            this, &VTKViewerWidget::faceClicked);
#endif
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
    m_interactorStyle->SetMeshActor(m_meshActor);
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
    if (m_interactorStyle) {
        m_interactorStyle->clearMeshLocator();
    }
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

void VTKViewerWidget::setPickingEnabled(bool enabled) { m_pickingEnabled = enabled; m_interactorStyle->SetPickingEnabled(enabled); }
void VTKViewerWidget::setRawRayPickMode(bool enabled) { m_rawRayPickMode = enabled; if (m_interactorStyle) m_interactorStyle->setRawRayPickMode(enabled); }
void VTKViewerWidget::setActorPickingEnabled(bool enabled) { m_actorPickingEnabled = enabled; m_interactorStyle->SetActorPickingEnabled(enabled); }
void VTKViewerWidget::setSnapEnabled(bool enabled) { m_snapEnabled = enabled; m_interactorStyle->SetSnapEnabled(enabled); }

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
vtkSmartPointer<vtkActor> VTKViewerWidget::createShapeActor(const TopoDS_Shape& shape,
                                                            double red,
                                                            double green,
                                                            double blue,
                                                            double opacity,
                                                            const gp_Vec& offset,
                                                            bool pickable,
                                                            bool updateFaceMappings)
{
    if (shape.IsNull()) {
        return nullptr;
    }

    if (updateFaceMappings) {
        m_faceMappings.clear();
        m_faceList.clear();
    }

    BRepMesh_IncrementalMesh mesher(shape, 0.1, false, 0.5, true);

    vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();
    vtkSmartPointer<vtkCellArray> triangles = vtkSmartPointer<vtkCellArray>::New();

    int pointOffset = 0;
    vtkIdType cellOffset = 0;

    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        TopoDS_Face face = TopoDS::Face(exp.Current());
        TopLoc_Location loc;
        Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
        if (tri.IsNull()) {
            continue;
        }

        FaceMapping mapping;
        if (updateFaceMappings) {
            m_faceList.push_back(face);
            mapping.face = face;
            mapping.startCell = cellOffset;
        }

        gp_Trsf trsf = loc.Transformation();
        const int nbNodes = tri->NbNodes();
        for (int i = 1; i <= nbNodes; ++i) {
            gp_Pnt p = tri->Node(i);
            p.Transform(trsf);
            p.Translate(offset);
            points->InsertNextPoint(p.X(), p.Y(), p.Z());
        }

        const int nbTriangles = tri->NbTriangles();
        for (int i = 1; i <= nbTriangles; ++i) {
            const Poly_Triangle& triangle = tri->Triangle(i);
            int n1 = 0;
            int n2 = 0;
            int n3 = 0;
            triangle.Get(n1, n2, n3);

            vtkSmartPointer<vtkTriangle> vtri = vtkSmartPointer<vtkTriangle>::New();
            vtri->GetPointIds()->SetId(0, pointOffset + n1 - 1);
            vtri->GetPointIds()->SetId(1, pointOffset + n2 - 1);
            vtri->GetPointIds()->SetId(2, pointOffset + n3 - 1);
            triangles->InsertNextCell(vtri);
            ++cellOffset;
        }

        if (updateFaceMappings) {
            mapping.endCell = cellOffset;
            m_faceMappings.push_back(mapping);
        }
        pointOffset += nbNodes;
    }

    if (points->GetNumberOfPoints() == 0) {
        return nullptr;
    }

    vtkSmartPointer<vtkPolyData> polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetPolys(triangles);

    vtkSmartPointer<vtkPolyDataMapper> mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    vtkSmartPointer<vtkActor> actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(red, green, blue);
    actor->GetProperty()->SetOpacity(opacity);
    actor->GetProperty()->SetAmbient(0.3);
    actor->GetProperty()->SetDiffuse(0.7);
    actor->GetProperty()->SetSpecular(0.2);
    actor->SetPickable(pickable ? 1 : 0);
    return actor;
}

void VTKViewerWidget::setPartDocumentShape(const TopoDS_Shape& shape)
{
    qDebug() << "[VTKViewerWidget::setPartDocumentShape] Starting, shape IsNull:" << shape.IsNull();

    // Remove existing actor
    if (m_featureShapeActor) {
        m_renderer->RemoveActor(m_featureShapeActor);
        m_featureShapeActor = nullptr;
    }

    if (shape.IsNull()) {
        qDebug() << "[VTKViewerWidget::setPartDocumentShape] Shape is null, returning";
        m_faceMappings.clear();
        m_faceList.clear();
        m_renderWindow->Render();
        return;
    }

    m_featureShapeActor = createShapeActor(shape, 0.7, 0.7, 0.85, 1.0, gp_Vec(0, 0, 0), true, true);
    if (!m_featureShapeActor) {
        qDebug() << "[VTKViewerWidget::setPartDocumentShape] ERROR: No actor created!";
        return;
    }

    m_renderer->AddActor(m_featureShapeActor);
    m_renderWindow->Render();

    qDebug() << "[VTKViewerWidget::setPartDocumentShape] Done, actor added to renderer";
}

void VTKViewerWidget::setFeatureShapeVisible(bool visible)
{
    if (m_featureShapeActor) {
        m_featureShapeActor->SetVisibility(visible ? 1 : 0);
        m_renderWindow->Render();
    }
}

bool VTKViewerWidget::isFeatureShapeVisible() const
{
    if (m_featureShapeActor) {
        return m_featureShapeActor->GetVisibility() != 0;
    }
    return false;
}

void VTKViewerWidget::setPreviewSourceShape(const TopoDS_Shape& shape)
{
    if (m_previewSourceActor) {
        m_renderer->RemoveActor(m_previewSourceActor);
        m_previewSourceActor = nullptr;
    }

    m_previewSourceActor = createShapeActor(shape, 0.6, 0.6, 0.6, 0.35, gp_Vec(0, 0, 0), false, false);
    if (m_previewSourceActor) {
        m_renderer->AddActor(m_previewSourceActor);
    }
    m_renderWindow->Render();
}

void VTKViewerWidget::setPreviewStraightShape(const TopoDS_Shape& shape,
                                                const gp_Trsf& previewTransform)
{
    if (m_previewStraightActor) {
        m_renderer->RemoveActor(m_previewStraightActor);
        m_previewStraightActor = nullptr;
    }

    gp_Vec offset(0, 0, 0);
    if (previewTransform.Form() == gp_Translation) {
        offset = previewTransform.TranslationPart();
    }
    m_previewStraightActor = createShapeActor(shape, 0.15, 0.65, 0.9, 1.0,
                                              offset, false, false);
    if (m_previewStraightActor) {
        m_renderer->AddActor(m_previewStraightActor);
    }
    m_renderWindow->Render();
}

void VTKViewerWidget::setFeatureCorrespondence(
    const std::vector<TubeCAD::Import::MappedBoundaryFeature>& features,
    const gp_Trsf& straightTransform)
{
    for (const auto& entry : m_featureOverlayEntries) {
        for (const auto& actor : entry.actors) {
            m_renderer->RemoveActor(actor);
        }
    }
    m_featureOverlayEntries.clear();

    gp_Vec straightOffset;
    if (straightTransform.Form() == gp_Translation) {
        straightOffset = straightTransform.TranslationPart();
    }
    auto makePolyline = [](const std::vector<gp_Pnt>& points,
                           const gp_Vec& offset) -> vtkSmartPointer<vtkActor> {
        if (points.size() < 2) return nullptr;
        auto vtkPointsData = vtkSmartPointer<vtkPoints>::New();
        for (const auto& point : points) {
            gp_Pnt displayed = point;
            displayed.Translate(offset);
            vtkPointsData->InsertNextPoint(displayed.X(), displayed.Y(), displayed.Z());
        }
        auto lines = vtkSmartPointer<vtkCellArray>::New();
        lines->InsertNextCell(static_cast<vtkIdType>(points.size()));
        for (vtkIdType index = 0; index < static_cast<vtkIdType>(points.size()); ++index) {
            lines->InsertCellPoint(index);
        }
        auto polyData = vtkSmartPointer<vtkPolyData>::New();
        polyData->SetPoints(vtkPointsData);
        polyData->SetLines(lines);
        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputData(polyData);
        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper);
        actor->GetProperty()->SetColor(0.95, 0.25, 0.1);
        actor->GetProperty()->SetLineWidth(4.0);
        actor->GetProperty()->LightingOff();
        actor->PickableOff();
        actor->SetVisibility(0);
        return actor;
    };

    for (const auto& feature : features) {
        FeatureOverlayEntry entry;
        entry.id = feature.id;
        if (auto sourceActor = makePolyline(feature.sourcePoints, gp_Vec(0, 0, 0))) {
            entry.actors.push_back(sourceActor);
            m_renderer->AddActor(sourceActor);
        }
        std::vector<gp_Pnt> straightPoints;
        straightPoints.reserve(feature.materialPoints.size());
        for (const auto& material : feature.materialPoints) {
            straightPoints.emplace_back(
                material.sMm,
                material.radiusMm * std::cos(material.thetaRad),
                material.radiusMm * std::sin(material.thetaRad));
        }
        if (auto straightActor = makePolyline(straightPoints, straightOffset)) {
            entry.actors.push_back(straightActor);
            m_renderer->AddActor(straightActor);
        }
        m_featureOverlayEntries.push_back(std::move(entry));
    }
    m_renderWindow->Render();
}

void VTKViewerWidget::highlightFeature(const QString& featureId)
{
    for (auto& entry : m_featureOverlayEntries) {
        const bool visible = entry.id == featureId;
        for (const auto& actor : entry.actors) {
            actor->SetVisibility(visible ? 1 : 0);
        }
    }
    m_renderWindow->Render();
}

void VTKViewerWidget::clearSolidWorksPayloadPreview()
{
    if (m_previewSourceActor) {
        m_renderer->RemoveActor(m_previewSourceActor);
        m_previewSourceActor = nullptr;
    }
    if (m_previewStraightActor) {
        m_renderer->RemoveActor(m_previewStraightActor);
        m_previewStraightActor = nullptr;
    }
    m_renderWindow->Render();
}

namespace {

vtkSmartPointer<vtkActor> makeOverlayPolyline(const std::vector<gp_Pnt>& pts,
                                              bool closed,
                                              double r, double g, double b,
                                              double lineWidth)
{
    if (pts.size() < 2) {
        return nullptr;
    }
    auto points = vtkSmartPointer<vtkPoints>::New();
    for (const gp_Pnt& p : pts) {
        points->InsertNextPoint(p.X(), p.Y(), p.Z());
    }
    auto lines = vtkSmartPointer<vtkCellArray>::New();
    const vtkIdType count = static_cast<vtkIdType>(pts.size());
    lines->InsertNextCell(closed ? count + 1 : count);
    for (vtkIdType i = 0; i < count; ++i) {
        lines->InsertCellPoint(i);
    }
    if (closed) {
        lines->InsertCellPoint(0);
    }
    auto poly = vtkSmartPointer<vtkPolyData>::New();
    poly->SetPoints(points);
    poly->SetLines(lines);
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(poly);
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(r, g, b);
    actor->GetProperty()->SetLineWidth(lineWidth);
    actor->GetProperty()->LightingOff();
    actor->PickableOff();
    return actor;
}

// Circle of `radius` around `center`, in the plane normal to `axis`.
std::vector<gp_Pnt> ringPoints(const gp_Pnt& center, const gp_Dir& axis, double radius)
{
    const gp_Ax3 frame(center, axis);
    const gp_Vec x(frame.XDirection());
    const gp_Vec y(frame.YDirection());
    std::vector<gp_Pnt> pts;
    constexpr int kSegments = 48;
    for (int i = 0; i < kSegments; ++i) {
        const double a = 2.0 * M_PI * i / kSegments;
        pts.push_back(center.Translated(x * (radius * std::cos(a)) + y * (radius * std::sin(a))));
    }
    return pts;
}

// Line-based arrow: shaft plus two head strokes in the plane of `side`.
std::vector<vtkSmartPointer<vtkActor>> makeOverlayArrow(const gp_Pnt& from,
                                                        const gp_Dir& dir,
                                                        const gp_Dir& side,
                                                        double length,
                                                        double r, double g, double b)
{
    const gp_Pnt tip = from.Translated(gp_Vec(dir) * length);
    const gp_Vec back = gp_Vec(dir) * (-0.2 * length);
    const gp_Vec wing = gp_Vec(side) * (0.1 * length);
    std::vector<vtkSmartPointer<vtkActor>> actors;
    for (const auto& pts : {std::vector<gp_Pnt>{from, tip},
                            std::vector<gp_Pnt>{tip, tip.Translated(back + wing)},
                            std::vector<gp_Pnt>{tip, tip.Translated(back - wing)}}) {
        if (auto actor = makeOverlayPolyline(pts, false, r, g, b, 3.0)) {
            actors.push_back(actor);
        }
    }
    return actors;
}

vtkSmartPointer<vtkBillboardTextActor3D> makeOverlayLabel(const QString& text,
                                                          const gp_Pnt& at,
                                                          double r, double g, double b)
{
    auto label = vtkSmartPointer<vtkBillboardTextActor3D>::New();
    label->SetInput(text.toUtf8().constData());
    label->SetPosition(at.X(), at.Y(), at.Z());
    label->GetTextProperty()->SetFontSize(16);
    label->GetTextProperty()->SetColor(r, g, b);
    label->GetTextProperty()->BoldOn();
    label->PickableOff();
    return label;
}

} // namespace

void VTKViewerWidget::replaceOverlayProps(std::vector<vtkSmartPointer<vtkProp>>& slot,
                                          std::vector<vtkSmartPointer<vtkProp>> props)
{
    for (const auto& prop : slot) {
        m_renderer->RemoveViewProp(prop);
    }
    slot = std::move(props);
    for (const auto& prop : slot) {
        m_renderer->AddViewProp(prop);
    }
    m_renderWindow->Render();
}

void VTKViewerWidget::setCenterlineOverlay(const std::vector<gp_Pnt>& polyline)
{
    std::vector<vtkSmartPointer<vtkProp>> props;
    if (auto actor = makeOverlayPolyline(polyline, false, 1.0, 0.85, 0.1, 2.5)) {
        props.push_back(actor);
    }
    replaceOverlayProps(m_centerlineOverlayProps, std::move(props));
}

void VTKViewerWidget::setBendMarkers(const std::vector<TubeCAD::Tube::BendMarker>& markers,
                                     double outerRadiusMm)
{
    const double ringRadius = std::max(1.0, outerRadiusMm * 1.15);
    std::vector<vtkSmartPointer<vtkProp>> props;
    for (const auto& marker : markers) {
        // sStart/sEnd rings bound the bend zone on the tube.
        if (auto start = makeOverlayPolyline(
                ringPoints(marker.startPoint, marker.startTangent, ringRadius),
                true, 1.0, 0.35, 0.1, 2.5)) {
            props.push_back(start);
        }
        if (auto end = makeOverlayPolyline(
                ringPoints(marker.endPoint, marker.endTangent, ringRadius),
                true, 1.0, 0.35, 0.1, 2.5)) {
            props.push_back(end);
        }
        // Bend plane normal arrow at the bend midpoint chord.
        const gp_Pnt mid((marker.startPoint.XYZ() + marker.endPoint.XYZ()) * 0.5);
        for (auto& arrow : makeOverlayArrow(mid, marker.planeNormal, marker.startTangent,
                                            ringRadius * 1.5, 0.9, 0.2, 0.9)) {
            props.push_back(arrow);
        }
        const QString text = QStringLiteral("%1  B=%2°  CLR=%3")
            .arg(marker.label)
            .arg(marker.bendAngleDeg, 0, 'f', 2)
            .arg(marker.clrMm, 0, 'f', 2);
        props.push_back(makeOverlayLabel(
            text, mid.Translated(gp_Vec(marker.planeNormal) * (ringRadius * 1.7)),
            1.0, 0.5, 0.2));
    }
    replaceOverlayProps(m_bendOverlayProps, std::move(props));
}

void VTKViewerWidget::setDatumOverlay(const TubeCAD::Tube::TubeDatum& datum,
                                      const std::vector<gp_Pnt>& thetaZeroLine,
                                      double outerRadiusMm)
{
    std::vector<vtkSmartPointer<vtkProp>> props;
    const gp_Vec zeroOffset = gp_Vec(datum.angularZero) * outerRadiusMm;
    // theta = 0 line on the OD from s = 0 to s = L, transported through bends.
    if (auto line = makeOverlayPolyline(thetaZeroLine, false, 0.1, 0.9, 0.2, 3.0)) {
        props.push_back(line);
    }
    const double arrowLength = std::max(10.0, outerRadiusMm * 2.0);
    for (auto& arrow : makeOverlayArrow(datum.origin, datum.feedDirection, datum.angularZero,
                                        arrowLength, 0.2, 0.6, 1.0)) {
        props.push_back(arrow);
    }
    for (auto& arrow : makeOverlayArrow(datum.origin, datum.angularZero, datum.feedDirection,
                                        outerRadiusMm * 1.4, 0.1, 0.9, 0.2)) {
        props.push_back(arrow);
    }
    const QString endName = datum.datumEndIndex == 0 ? QStringLiteral("A") : QStringLiteral("B");
    props.push_back(makeOverlayLabel(
        QStringLiteral("%1 (datum)  theta=0: %2").arg(endName, datum.angularZeroSource),
        datum.origin.Translated(gp_Vec(datum.feedDirection) * (-arrowLength * 0.5) + zeroOffset * 1.6),
        0.2, 0.9, 0.3));
    replaceOverlayProps(m_datumOverlayProps, std::move(props));
}

void VTKViewerWidget::clearTubeOverlays()
{
    replaceOverlayProps(m_centerlineOverlayProps, {});
    replaceOverlayProps(m_bendOverlayProps, {});
    replaceOverlayProps(m_datumOverlayProps, {});
}

VTKViewerWidget::PickedFaceInfo VTKViewerWidget::pickFaceAtScreenPos(int screenX, int screenY) const
{
    PickedFaceInfo result;
    result.isValid = false;
    result.isPlanar = false;

    if (!m_renderer || !isFeatureShapeVisible() || m_faceList.empty()) {
        return result;
    }

    vtkSmartPointer<vtkCellPicker> picker = vtkSmartPointer<vtkCellPicker>::New();
    picker->SetTolerance(0.005);
    picker->PickFromListOn();
    picker->AddPickList(m_featureShapeActor);

    if (picker->Pick(screenX, screenY, 0, m_renderer)) {
        vtkActor* pickedActor = picker->GetActor();

        // Check if we picked the feature shape actor
        if (pickedActor == m_featureShapeActor.GetPointer()) {
            vtkIdType cellId = picker->GetCellId();

            // Find which face this cell belongs to
            int faceIndex = getFaceIndexAtCell(cellId);
            if (faceIndex >= 0 && faceIndex < static_cast<int>(m_faceList.size())) {
                result.face = m_faceList[faceIndex];
                result.isValid = true;

                // Check if face is planar
                BRepAdaptor_Surface adaptor(result.face);
                if (adaptor.GetType() == GeomAbs_Plane) {
                    result.isPlanar = true;
                    result.plane = adaptor.Plane();

                    // Handle face orientation
                    if (result.face.Orientation() == TopAbs_REVERSED) {
                        result.plane = gp_Pln(result.plane.Location(),
                                               result.plane.Axis().Direction().Reversed());
                    }
                }
            }
        }
    }

    return result;
}

int VTKViewerWidget::getFaceIndexAtCell(vtkIdType cellIndex) const
{
    for (size_t i = 0; i < m_faceMappings.size(); ++i) {
        const FaceMapping& mapping = m_faceMappings[i];
        if (cellIndex >= mapping.startCell && cellIndex < mapping.endCell) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

TopoDS_Face VTKViewerWidget::getFaceByIndex(int faceIndex) const
{
    if (faceIndex >= 0 && faceIndex < static_cast<int>(m_faceList.size())) {
        return m_faceList[faceIndex];
    }
    return TopoDS_Face();
}

void VTKViewerWidget::setFaceSelectionModeEnabled(bool enabled)
{
    m_faceSelectionMode = enabled;
    m_interactorStyle->SetFaceSelectionModeEnabled(enabled);
}
#endif
