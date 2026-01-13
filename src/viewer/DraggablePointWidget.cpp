/**
 * @file DraggablePointWidget.cpp
 * @brief Implementation of draggable point widget
 */

#include "DraggablePointWidget.h"

#include <vtkRenderer.h>
#include <vtkProperty.h>

DraggablePointWidget::DraggablePointWidget(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
    // Create sphere source
    m_sphereSource = vtkSmartPointer<vtkSphereSource>::New();
    m_sphereSource->SetRadius(m_radius);
    m_sphereSource->SetPhiResolution(16);
    m_sphereSource->SetThetaResolution(16);
    m_sphereSource->SetCenter(0, 0, 0);

    // Create mapper
    m_mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    m_mapper->SetInputConnection(m_sphereSource->GetOutputPort());

    // Create actor
    m_actor = vtkSmartPointer<vtkActor>::New();
    m_actor->SetMapper(m_mapper);
    m_actor->GetProperty()->SetColor(m_normalColor);
    m_actor->GetProperty()->SetOpacity(0.9);

    // Add to renderer
    if (m_renderer) {
        m_renderer->AddActor(m_actor);
    }
}

DraggablePointWidget::~DraggablePointWidget()
{
    if (m_renderer && m_actor) {
        m_renderer->RemoveActor(m_actor);
    }
}

void DraggablePointWidget::setPosition(double x, double y, double z)
{
    m_position[0] = x;
    m_position[1] = y;
    m_position[2] = z;

    m_sphereSource->SetCenter(x, y, z);
    m_sphereSource->Modified();

    emit positionChanged(m_index, x, y, z);
}

void DraggablePointWidget::getPosition(double& x, double& y, double& z) const
{
    x = m_position[0];
    y = m_position[1];
    z = m_position[2];
}

std::array<double, 3> DraggablePointWidget::position() const
{
    return {m_position[0], m_position[1], m_position[2]};
}

void DraggablePointWidget::setRadius(double radius)
{
    m_radius = radius;
    m_sphereSource->SetRadius(radius);
    m_sphereSource->Modified();
}

void DraggablePointWidget::setColor(double r, double g, double b)
{
    m_normalColor[0] = r;
    m_normalColor[1] = g;
    m_normalColor[2] = b;
    updateAppearance();
}

void DraggablePointWidget::setSelectedColor(double r, double g, double b)
{
    m_selectedColor[0] = r;
    m_selectedColor[1] = g;
    m_selectedColor[2] = b;
    updateAppearance();
}

void DraggablePointWidget::setHoverColor(double r, double g, double b)
{
    m_hoverColor[0] = r;
    m_hoverColor[1] = g;
    m_hoverColor[2] = b;
    updateAppearance();
}

void DraggablePointWidget::setSelected(bool selected)
{
    m_selected = selected;
    updateAppearance();
}

void DraggablePointWidget::setHovered(bool hovered)
{
    m_hovered = hovered;
    updateAppearance();
}

void DraggablePointWidget::setVisible(bool visible)
{
    m_visible = visible;
    m_actor->SetVisibility(visible ? 1 : 0);
}

void DraggablePointWidget::setDraggable(bool draggable)
{
    m_draggable = draggable;
}

void DraggablePointWidget::updateAppearance()
{
    if (!m_actor) return;

    auto property = m_actor->GetProperty();

    if (m_selected) {
        property->SetColor(m_selectedColor);
        property->SetOpacity(1.0);
    } else if (m_hovered) {
        property->SetColor(m_hoverColor);
        property->SetOpacity(1.0);
    } else {
        property->SetColor(m_normalColor);
        property->SetOpacity(0.9);
    }
}
