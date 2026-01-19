/**
 * @file VTKViewerWidget.cpp
 * @brief VTK 3D Viewer Widget implementation
 */

#include "VTKViewerWidget.h"
#include "CustomInteractorStyle.h"
#include "TubePreviewManager.h"
#include "core/pcl/PclBridge.h"
#include "core/pcl/SnapPicker.h"

#include <QUndoStack>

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

VTKViewerWidget::VTKViewerWidget(QWidget* parent)
    : QVTKOpenGLNativeWidget(parent)
    , m_xrayEnabled(false)
    , m_pickingEnabled(false)
    , m_snapEnabled(false)
    , m_segmentModeEnabled(false)
    , m_originalOpacity(1.0)
    , m_useLOD(false)
    , m_tubeDiameter(50.0)
    , m_pclBridge(nullptr)
    , m_snapPicker(nullptr)
    , m_tubePreview(nullptr)
    , m_segmentManager(nullptr)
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

void VTKViewerWidget::setUndoStack(QUndoStack* stack)
{
    if (m_interactorStyle) {
        m_interactorStyle->SetUndoStack(stack);
    }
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
