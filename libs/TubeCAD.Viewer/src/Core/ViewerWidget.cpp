// libs/TubeCAD.Viewer/src/Core/ViewerWidget.cpp
#include <TubeCAD/Viewer/Core/ViewerWidget.h>
#include <TubeCAD/Viewer/Selection/SelectionManager.h>
#include <TubeCAD/Viewer/Renderers/FeatureRenderer.h>
#include <TubeCAD/Viewer/Modes/NormalMode.h>
#include <TubeCAD/Viewer/Modes/SketchMode.h>
#include <TubeCAD/Viewer/Modes/TubeDrawingMode.h>
#include <TubeCAD/Viewer/Modes/PointEditMode.h>
#include <TubeCAD/Model/Documents/PartDocument.h>

#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkCellPicker.h>
#include <vtkCamera.h>
#include <vtkRenderWindowInteractor.h>

#include <QMouseEvent>
#include <QKeyEvent>
#include <QWheelEvent>

namespace TubeCAD::Viewer {

ViewerWidget::ViewerWidget(QWidget* parent)
    : QVTKOpenGLNativeWidget(parent)
{
    setupRenderer();
    setupInteractor();
    createModes();

    m_selectionManager = std::make_unique<SelectionManager>(m_renderer);
    m_featureRenderer = std::make_unique<FeatureRenderer>(m_renderer);

    // Start in normal mode
    setMode(ViewerModeType::Normal);
}

ViewerWidget::~ViewerWidget() = default;

void ViewerWidget::setupRenderer() {
    auto renWin = vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New();
    setRenderWindow(renWin);

    m_renderer = vtkSmartPointer<vtkRenderer>::New();
    m_renderer->SetBackground(0.2, 0.2, 0.2);  // Dark gray background
    m_renderer->SetBackground2(0.4, 0.4, 0.4);
    m_renderer->GradientBackgroundOn();

    renWin->AddRenderer(m_renderer);
}

void ViewerWidget::setupInteractor() {
    m_interactorStyle = vtkSmartPointer<vtkInteractorStyleTrackballCamera>::New();
    renderWindow()->GetInteractor()->SetInteractorStyle(m_interactorStyle);
}

void ViewerWidget::createModes() {
    m_normalMode = std::make_unique<NormalMode>(this);
    m_sketchMode = std::make_unique<SketchMode>(this);
    m_tubeDrawingMode = std::make_unique<TubeDrawingMode>(this);
    m_pointEditMode = std::make_unique<PointEditMode>(this);
}

vtkRenderWindow* ViewerWidget::renderWindow() const {
    return QVTKOpenGLNativeWidget::renderWindow();
}

void ViewerWidget::setMode(ViewerModeType mode) {
    if (m_currentMode) {
        m_currentMode->deactivate();
    }

    m_currentModeType = mode;

    switch (mode) {
        case ViewerModeType::Normal:
            m_currentMode = m_normalMode.get();
            break;
        case ViewerModeType::Sketch:
            m_currentMode = m_sketchMode.get();
            break;
        case ViewerModeType::TubeDrawing:
            m_currentMode = m_tubeDrawingMode.get();
            break;
        case ViewerModeType::PointEdit:
            m_currentMode = m_pointEditMode.get();
            break;
    }

    if (m_currentMode) {
        m_currentMode->activate();
    }

    emit modeChanged(mode);
}

void ViewerWidget::setDocument(Model::PartDocument* document) {
    m_document = document;
    m_featureRenderer->setDocument(document);
    updateDocumentDisplay();

    if (m_document) {
        connect(m_document, &Model::PartDocument::featureModified,
                this, &ViewerWidget::updateDocumentDisplay);
        connect(m_document, &Model::PartDocument::recomputeFinished,
                this, &ViewerWidget::updateDocumentDisplay);
    }
}

void ViewerWidget::updateDocumentDisplay() {
    if (m_featureRenderer) {
        m_featureRenderer->updateAll();
    }
    refresh();
}

std::optional<gp_Pnt> ViewerWidget::pickPointOnMesh(int screenX, int screenY) {
    auto picker = vtkSmartPointer<vtkCellPicker>::New();
    picker->SetTolerance(0.005);

    if (picker->Pick(screenX, screenY, 0, m_renderer)) {
        double* pos = picker->GetPickPosition();
        return gp_Pnt(pos[0], pos[1], pos[2]);
    }

    return std::nullopt;
}

int ViewerWidget::pickFeature(int screenX, int screenY) {
    auto picker = vtkSmartPointer<vtkCellPicker>::New();
    picker->SetTolerance(0.005);

    if (picker->Pick(screenX, screenY, 0, m_renderer)) {
        vtkActor* actor = picker->GetActor();
        if (actor && m_featureRenderer) {
            return m_featureRenderer->featureForActor(actor);
        }
    }
    return -1;
}

// Camera methods
void ViewerWidget::resetCamera() {
    m_renderer->ResetCamera();
    refresh();
}

void ViewerWidget::setViewFront() {
    auto camera = m_renderer->GetActiveCamera();
    camera->SetPosition(0, -1000, 0);
    camera->SetFocalPoint(0, 0, 0);
    camera->SetViewUp(0, 0, 1);
    resetCamera();
}

void ViewerWidget::setViewBack() {
    auto camera = m_renderer->GetActiveCamera();
    camera->SetPosition(0, 1000, 0);
    camera->SetFocalPoint(0, 0, 0);
    camera->SetViewUp(0, 0, 1);
    resetCamera();
}

void ViewerWidget::setViewLeft() {
    auto camera = m_renderer->GetActiveCamera();
    camera->SetPosition(-1000, 0, 0);
    camera->SetFocalPoint(0, 0, 0);
    camera->SetViewUp(0, 0, 1);
    resetCamera();
}

void ViewerWidget::setViewRight() {
    auto camera = m_renderer->GetActiveCamera();
    camera->SetPosition(1000, 0, 0);
    camera->SetFocalPoint(0, 0, 0);
    camera->SetViewUp(0, 0, 1);
    resetCamera();
}

void ViewerWidget::setViewTop() {
    auto camera = m_renderer->GetActiveCamera();
    camera->SetPosition(0, 0, 1000);
    camera->SetFocalPoint(0, 0, 0);
    camera->SetViewUp(0, 1, 0);
    resetCamera();
}

void ViewerWidget::setViewBottom() {
    auto camera = m_renderer->GetActiveCamera();
    camera->SetPosition(0, 0, -1000);
    camera->SetFocalPoint(0, 0, 0);
    camera->SetViewUp(0, 1, 0);
    resetCamera();
}

void ViewerWidget::setViewIsometric() {
    auto camera = m_renderer->GetActiveCamera();
    camera->SetPosition(1000, -1000, 1000);
    camera->SetFocalPoint(0, 0, 0);
    camera->SetViewUp(0, 0, 1);
    resetCamera();
}

void ViewerWidget::fitAll() {
    resetCamera();
}

void ViewerWidget::fitSelected() {
    // TODO: Fit camera to selected features
    resetCamera();
}

void ViewerWidget::setMeshVisible(bool visible) {
    m_meshVisible = visible;
    // TODO: Toggle mesh actor visibility
    refresh();
}

void ViewerWidget::setDatumVisible(bool visible) {
    m_datumVisible = visible;
    // TODO: Toggle datum actor visibility
    refresh();
}

void ViewerWidget::setOriginVisible(bool visible) {
    m_originVisible = visible;
    // TODO: Toggle origin actor visibility
    refresh();
}

void ViewerWidget::refresh() {
    renderWindow()->Render();
}

// Event forwarding to current mode
void ViewerWidget::mousePressEvent(QMouseEvent* event) {
    if (m_currentMode) {
        m_currentMode->onMousePress(event->x(), event->y(), event->button());
    }
    QVTKOpenGLNativeWidget::mousePressEvent(event);
}

void ViewerWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_currentMode) {
        m_currentMode->onMouseMove(event->x(), event->y());
    }
    QVTKOpenGLNativeWidget::mouseMoveEvent(event);
}

void ViewerWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (m_currentMode) {
        m_currentMode->onMouseRelease(event->x(), event->y(), event->button());
    }
    QVTKOpenGLNativeWidget::mouseReleaseEvent(event);
}

void ViewerWidget::wheelEvent(QWheelEvent* event) {
    QVTKOpenGLNativeWidget::wheelEvent(event);
    emit viewChanged();
}

void ViewerWidget::keyPressEvent(QKeyEvent* event) {
    if (m_currentMode) {
        m_currentMode->onKeyPress(event->key());
    }
    QVTKOpenGLNativeWidget::keyPressEvent(event);
}

} // namespace TubeCAD::Viewer
