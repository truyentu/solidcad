/**
 * @file DraggablePointWidget.h
 * @brief Interactive draggable point widget for centerline editing
 *
 * Allows user to:
 * - Click to place a point (offset to centerline)
 * - Drag to adjust position
 * - Visual feedback (sphere + highlight on hover)
 */

#pragma once

#include <QObject>
#include <vtkSmartPointer.h>
#include <vtkSphereSource.h>
#include <vtkActor.h>
#include <vtkPolyDataMapper.h>
#include <array>

class vtkRenderer;
class vtkRenderWindowInteractor;

/**
 * @class DraggablePointWidget
 * @brief A single draggable point in 3D space
 */
class DraggablePointWidget : public QObject
{
    Q_OBJECT

public:
    explicit DraggablePointWidget(vtkRenderer* renderer, QObject* parent = nullptr);
    ~DraggablePointWidget() override;

    // Position
    void setPosition(double x, double y, double z);
    void getPosition(double& x, double& y, double& z) const;
    std::array<double, 3> position() const;

    // Appearance
    void setRadius(double radius);
    double radius() const { return m_radius; }

    void setColor(double r, double g, double b);
    void setSelectedColor(double r, double g, double b);
    void setHoverColor(double r, double g, double b);

    // State
    void setSelected(bool selected);
    bool isSelected() const { return m_selected; }

    void setHovered(bool hovered);
    bool isHovered() const { return m_hovered; }

    void setVisible(bool visible);
    bool isVisible() const { return m_visible; }

    void setDraggable(bool draggable);
    bool isDraggable() const { return m_draggable; }

    // Index for identification
    void setIndex(int index) { m_index = index; }
    int index() const { return m_index; }

    // Actor access (for picking)
    vtkActor* actor() const { return m_actor; }

    // Update visual appearance
    void updateAppearance();

signals:
    void positionChanged(int index, double x, double y, double z);
    void clicked(int index);
    void dragStarted(int index);
    void dragEnded(int index);

private:
    vtkRenderer* m_renderer;

    vtkSmartPointer<vtkSphereSource> m_sphereSource;
    vtkSmartPointer<vtkPolyDataMapper> m_mapper;
    vtkSmartPointer<vtkActor> m_actor;

    double m_position[3] = {0, 0, 0};
    double m_radius = 5.0;

    double m_normalColor[3] = {1.0, 0.3, 0.3};      // Red
    double m_selectedColor[3] = {0.0, 1.0, 0.0};    // Green
    double m_hoverColor[3] = {1.0, 1.0, 0.0};       // Yellow

    bool m_selected = false;
    bool m_hovered = false;
    bool m_visible = true;
    bool m_draggable = true;

    int m_index = -1;
};
