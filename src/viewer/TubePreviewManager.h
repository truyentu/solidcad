/**
 * @file TubePreviewManager.h
 * @brief Manages visualization of centerline points and tube preview
 *
 * Responsibilities:
 * - Display PI points as colored spheres
 * - Display centerline as polyline connecting points
 * - Display tube preview as transparent tube mesh
 * - Real-time update when points change
 */

#pragma once

#include <QObject>
#include <vtkSmartPointer.h>
#include <vector>
#include <array>

class vtkRenderer;
class vtkActor;
class vtkPoints;
class vtkPolyData;
class vtkGlyph3D;
class vtkTubeFilter;
class vtkSphereSource;
class vtkUnsignedCharArray;

/**
 * @class TubePreviewManager
 * @brief Manages centerline and tube preview visualization
 */
class TubePreviewManager : public QObject
{
    Q_OBJECT

public:
    explicit TubePreviewManager(vtkRenderer* renderer, QObject* parent = nullptr);
    ~TubePreviewManager() override;

    // === Point Management ===
    void addPoint(double x, double y, double z);
    void updatePoint(int index, double x, double y, double z);
    void removePoint(int index);
    void clearPoints();
    int pointCount() const;

    // Get point position
    bool getPoint(int index, double& x, double& y, double& z) const;

    // === Configuration ===
    void setTubeRadius(double radius);
    double tubeRadius() const { return m_tubeRadius; }

    void setPointSize(double size);
    double pointSize() const { return m_pointSize; }

    void setSelectedPointIndex(int index);
    int selectedPointIndex() const { return m_selectedIndex; }

    // === Visibility ===
    void setVisible(bool visible);
    bool isVisible() const { return m_visible; }

    void setPointsVisible(bool visible);
    bool isPointsVisible() const { return m_pointsVisible; }

    void setCenterlineVisible(bool visible);
    bool isCenterlineVisible() const { return m_centerlineVisible; }

    void setTubePreviewVisible(bool visible);
    bool isTubePreviewVisible() const { return m_tubePreviewVisible; }

    // === Opacity ===
    void setTubeOpacity(double opacity);
    double tubeOpacity() const { return m_tubeOpacity; }

    // === Colors ===
    void setPointColor(double r, double g, double b);
    void setSelectedPointColor(double r, double g, double b);
    void setCenterlineColor(double r, double g, double b);
    void setTubeColor(double r, double g, double b);

    // === Update Visualization ===
    void updateVisualization();

signals:
    void pointsChanged();

private:
    void createActors();
    void updatePointsActor();
    void updateCenterlineActor();
    void updateTubeActor();
    void updatePointColors();

    // Renderer (not owned)
    vtkRenderer* m_renderer;

    // Data
    vtkSmartPointer<vtkPoints> m_points;
    double m_tubeRadius;
    double m_pointSize;
    int m_selectedIndex;

    // Visibility flags
    bool m_visible;
    bool m_pointsVisible;
    bool m_centerlineVisible;
    bool m_tubePreviewVisible;
    double m_tubeOpacity;

    // Colors
    double m_pointColor[3];
    double m_selectedPointColor[3];
    double m_centerlineColor[3];
    double m_tubeColor[3];

    // Point visualization
    vtkSmartPointer<vtkSphereSource> m_sphereSource;
    vtkSmartPointer<vtkPolyData> m_pointsPolyData;
    vtkSmartPointer<vtkUnsignedCharArray> m_pointColors;
    vtkSmartPointer<vtkGlyph3D> m_pointsGlyph;
    vtkSmartPointer<vtkActor> m_pointsActor;

    // Centerline visualization
    vtkSmartPointer<vtkPolyData> m_centerlinePolyData;
    vtkSmartPointer<vtkActor> m_centerlineActor;

    // Tube preview
    vtkSmartPointer<vtkTubeFilter> m_tubeFilter;
    vtkSmartPointer<vtkActor> m_tubeActor;
};
