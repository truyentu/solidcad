/**
 * @file OriginVisualizer.cpp
 * @brief Implementation of VTK origin axes visualization
 */

#include "OriginVisualizer.h"

#include <vtkAxesActor.h>
#include <vtkOrientationMarkerWidget.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkProperty.h>
#include <vtkCaptionActor2D.h>
#include <vtkTextProperty.h>

OriginVisualizer::OriginVisualizer(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
    createOriginAxes();
}

OriginVisualizer::~OriginVisualizer()
{
    if (m_renderer && m_axesActor) {
        m_renderer->RemoveActor(m_axesActor);
    }

    if (m_orientationWidget) {
        m_orientationWidget->SetEnabled(false);
    }
}

void OriginVisualizer::setInteractor(vtkRenderWindowInteractor* interactor)
{
    m_interactor = interactor;
    createOrientationWidget();
}

void OriginVisualizer::createOriginAxes()
{
    if (!m_renderer) return;

    // Create axes actor for world origin
    m_axesActor = vtkSmartPointer<vtkAxesActor>::New();
    m_axesActor->SetTotalLength(m_axisLength, m_axisLength, m_axisLength);
    m_axesActor->SetShaftTypeToCylinder();
    m_axesActor->SetCylinderRadius(0.02);
    m_axesActor->SetConeRadius(0.15);

    // Configure axis labels
    m_axesActor->SetXAxisLabelText("X");
    m_axesActor->SetYAxisLabelText("Y");
    m_axesActor->SetZAxisLabelText("Z");

    // Label properties
    vtkTextProperty* xLabelProp = m_axesActor->GetXAxisCaptionActor2D()->GetCaptionTextProperty();
    xLabelProp->SetColor(1.0, 0.2, 0.2);  // Red
    xLabelProp->SetFontSize(14);
    xLabelProp->SetBold(true);
    xLabelProp->SetShadow(false);
    xLabelProp->SetItalic(false);

    vtkTextProperty* yLabelProp = m_axesActor->GetYAxisCaptionActor2D()->GetCaptionTextProperty();
    yLabelProp->SetColor(0.2, 0.8, 0.2);  // Green
    yLabelProp->SetFontSize(14);
    yLabelProp->SetBold(true);
    yLabelProp->SetShadow(false);
    yLabelProp->SetItalic(false);

    vtkTextProperty* zLabelProp = m_axesActor->GetZAxisCaptionActor2D()->GetCaptionTextProperty();
    zLabelProp->SetColor(0.2, 0.2, 1.0);  // Blue
    zLabelProp->SetFontSize(14);
    zLabelProp->SetBold(true);
    zLabelProp->SetShadow(false);
    zLabelProp->SetItalic(false);

    // Position at origin
    m_axesActor->SetPosition(0, 0, 0);

    // Add to renderer
    m_renderer->AddActor(m_axesActor);
}

void OriginVisualizer::createOrientationWidget()
{
    if (!m_interactor) return;

    // Create orientation axes for corner widget
    m_orientationAxes = vtkSmartPointer<vtkAxesActor>::New();
    m_orientationAxes->SetShaftTypeToCylinder();
    m_orientationAxes->SetXAxisLabelText("X");
    m_orientationAxes->SetYAxisLabelText("Y");
    m_orientationAxes->SetZAxisLabelText("Z");
    m_orientationAxes->SetTotalLength(1.0, 1.0, 1.0);

    // Label properties for orientation widget
    vtkTextProperty* xProp = m_orientationAxes->GetXAxisCaptionActor2D()->GetCaptionTextProperty();
    xProp->SetColor(1.0, 0.2, 0.2);
    xProp->SetFontSize(10);
    xProp->SetBold(true);

    vtkTextProperty* yProp = m_orientationAxes->GetYAxisCaptionActor2D()->GetCaptionTextProperty();
    yProp->SetColor(0.2, 0.8, 0.2);
    yProp->SetFontSize(10);
    yProp->SetBold(true);

    vtkTextProperty* zProp = m_orientationAxes->GetZAxisCaptionActor2D()->GetCaptionTextProperty();
    zProp->SetColor(0.2, 0.2, 1.0);
    zProp->SetFontSize(10);
    zProp->SetBold(true);

    // Create orientation marker widget (corner indicator)
    m_orientationWidget = vtkSmartPointer<vtkOrientationMarkerWidget>::New();
    m_orientationWidget->SetOrientationMarker(m_orientationAxes);
    m_orientationWidget->SetInteractor(m_interactor);
    m_orientationWidget->SetViewport(0.0, 0.0, 0.15, 0.15);  // Bottom-left corner
    m_orientationWidget->SetEnabled(m_orientationWidgetVisible);
    m_orientationWidget->InteractiveOff();  // Don't allow dragging
}

void OriginVisualizer::setVisible(bool visible)
{
    m_isVisible = visible;

    if (m_axesActor) {
        m_axesActor->SetVisibility(visible ? 1 : 0);
        render();
    }
}

bool OriginVisualizer::isVisible() const
{
    return m_isVisible;
}

void OriginVisualizer::setAxisLength(double length)
{
    m_axisLength = length;

    if (m_axesActor) {
        m_axesActor->SetTotalLength(length, length, length);
        render();
    }
}

void OriginVisualizer::setLineWidth(double width)
{
    m_lineWidth = width;
    // vtkAxesActor doesn't have direct line width control
    // Would need custom implementation for that
}

void OriginVisualizer::update()
{
    render();
}

void OriginVisualizer::setOrientationWidgetVisible(bool visible)
{
    m_orientationWidgetVisible = visible;

    if (m_orientationWidget) {
        m_orientationWidget->SetEnabled(visible);
        render();
    }
}

bool OriginVisualizer::isOrientationWidgetVisible() const
{
    return m_orientationWidgetVisible;
}

void OriginVisualizer::render()
{
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->Render();
    }
}
