/**
 * @file OriginVisualizer.h
 * @brief VTK visualization for origin axes (XYZ coordinate system)
 *
 * Renders the world origin with X, Y, Z axes as colored lines
 * with labels, similar to CAD software.
 */

#pragma once

#include <QObject>

#include <vtkSmartPointer.h>
#include <vtkActor.h>
#include <vtkRenderer.h>
#include <vtkAxesActor.h>
#include <vtkOrientationMarkerWidget.h>

class vtkRenderWindowInteractor;

/**
 * @brief Visualizes the world origin with XYZ axes
 *
 * Creates a 3D axes display at the world origin (0,0,0)
 * with colored lines: X=Red, Y=Green, Z=Blue
 */
class OriginVisualizer : public QObject
{
    Q_OBJECT

public:
    explicit OriginVisualizer(vtkRenderer* renderer, QObject* parent = nullptr);
    ~OriginVisualizer() override;

    /**
     * @brief Set the render window interactor for orientation widget
     */
    void setInteractor(vtkRenderWindowInteractor* interactor);

    /**
     * @brief Set visibility of the origin axes
     */
    void setVisible(bool visible);

    /**
     * @brief Check if origin axes are visible
     */
    bool isVisible() const;

    /**
     * @brief Set the length of the axes
     */
    void setAxisLength(double length);

    /**
     * @brief Set line width for the axes
     */
    void setLineWidth(double width);

    /**
     * @brief Update the visualization (call after camera changes)
     */
    void update();

    /**
     * @brief Show/hide the corner orientation widget
     */
    void setOrientationWidgetVisible(bool visible);

    /**
     * @brief Check if orientation widget is visible
     */
    bool isOrientationWidgetVisible() const;

private:
    void createOriginAxes();
    void createOrientationWidget();
    void render();

    vtkRenderer* m_renderer = nullptr;
    vtkRenderWindowInteractor* m_interactor = nullptr;

    // Main origin axes at world origin
    vtkSmartPointer<vtkAxesActor> m_axesActor;

    // Corner orientation marker widget
    vtkSmartPointer<vtkAxesActor> m_orientationAxes;
    vtkSmartPointer<vtkOrientationMarkerWidget> m_orientationWidget;

    double m_axisLength = 100.0;  // mm
    double m_lineWidth = 2.0;
    bool m_isVisible = true;
    bool m_orientationWidgetVisible = true;
};
