/**
 * @file CenterlineVisualizer.h
 * @brief VTK visualization for tube centerline points and segments
 *
 * Renders centerline with:
 * - Different glyph shapes/colors per point state
 * - Line/arc segments with appropriate styles
 * - Selection and hover highlighting
 */

#pragma once

#include <QObject>
#include <vtkSmartPointer.h>
#include <vtkActor.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkGlyph3D.h>
#include <vtkSphereSource.h>
#include <vtkCubeSource.h>
#include <vector>

// Forward declarations
class TubeCenterline;
class vtkRenderer;
class vtkUnsignedCharArray;
class vtkCellArray;

/**
 * @class CenterlineVisualizer
 * @brief Renders tube centerline in VTK viewer
 */
class CenterlineVisualizer : public QObject
{
    Q_OBJECT

public:
    explicit CenterlineVisualizer(QObject* parent = nullptr);
    ~CenterlineVisualizer() override;

    /**
     * @brief Set the renderer to draw into
     */
    void setRenderer(vtkRenderer* renderer);

    /**
     * @brief Set the centerline to visualize
     */
    void setCenterline(TubeCenterline* centerline);

    /**
     * @brief Refresh visualization from centerline data
     */
    void update();

    /**
     * @brief Show/hide the visualization
     */
    void setVisible(bool visible);
    bool isVisible() const;

    /**
     * @brief Set selected point index (-1 for none)
     */
    void setSelectedPoint(int index);
    int selectedPoint() const { return m_selectedPointIndex; }

    /**
     * @brief Multi-selection support for Phase 2
     */
    std::vector<int> selectedPoints() const { return m_selectedPoints; }
    void addToSelection(int index);
    void removeFromSelection(int index);
    void toggleSelection(int index);
    void clearSelection();
    bool isSelected(int index) const;

    /**
     * @brief Set hovered point index (-1 for none)
     */
    void setHoveredPoint(int index);
    int hoveredPoint() const { return m_hoveredPointIndex; }

    /**
     * @brief Pick point at screen position
     * @param x Screen X
     * @param y Screen Y
     * @return Point index, or -1 if none
     */
    int pickPoint(int screenX, int screenY);

    // === Visual Settings ===

    void setAnchorColor(double r, double g, double b);
    void setFixedColor(double r, double g, double b);
    void setFlexibleColor(double r, double g, double b);
    void setTangentColor(double r, double g, double b);
    void setSelectedColor(double r, double g, double b);

    void setPointSize(double size);
    void setLineWidth(double width);

signals:
    void pointClicked(int index);
    void pointHovered(int index);

private:
    void setupPipeline();
    void updatePointsData();
    void updateSegmentsData();
    void addToRenderer();
    void removeFromRenderer();
    void performDeferredUpdate();  // Actually execute the update

    // VTK Components
    vtkRenderer* m_renderer = nullptr;

    // Point visualization
    vtkSmartPointer<vtkPoints> m_vtkPoints;
    vtkSmartPointer<vtkPolyData> m_pointsPolyData;
    vtkSmartPointer<vtkUnsignedCharArray> m_pointColors;
    vtkSmartPointer<vtkSphereSource> m_sphereSource;
    vtkSmartPointer<vtkGlyph3D> m_pointGlyph;
    vtkSmartPointer<vtkPolyDataMapper> m_pointMapper;
    vtkSmartPointer<vtkActor> m_pointActor;

    // Segment visualization
    vtkSmartPointer<vtkPoints> m_segmentPoints;
    vtkSmartPointer<vtkCellArray> m_segmentLines;
    vtkSmartPointer<vtkPolyData> m_segmentsPolyData;
    vtkSmartPointer<vtkUnsignedCharArray> m_segmentColors;
    vtkSmartPointer<vtkPolyDataMapper> m_segmentMapper;
    vtkSmartPointer<vtkActor> m_segmentActor;

    // Data
    TubeCenterline* m_centerline = nullptr;

    // State
    int m_selectedPointIndex = -1;
    std::vector<int> m_selectedPoints;  // Multi-selection for Phase 2
    int m_hoveredPointIndex = -1;
    bool m_visible = true;
    bool m_addedToRenderer = false;
    bool m_updating = false;  // Re-entrancy guard
    bool m_updatePending = false;  // Debounce: another update is waiting
    QTimer* m_debounceTimer = nullptr;  // Timer for debouncing updates

    // Colors (RGB 0-255)
    unsigned char m_anchorColor[3] = {255, 0, 0};       // Red
    unsigned char m_fixedColor[3] = {0, 102, 204};      // Blue
    unsigned char m_flexibleColor[3] = {0, 204, 0};     // Green
    unsigned char m_tangentColor[3] = {255, 165, 0};    // Orange
    unsigned char m_selectedColor[3] = {255, 255, 0};   // Yellow
    unsigned char m_confirmedLineColor[3] = {0, 102, 204};  // Blue
    unsigned char m_previewLineColor[3] = {0, 204, 0};      // Green

    // Sizes
    double m_pointSize = 3.0;  // Reduced from 10.0 to 30%
    double m_lineWidth = 2.0;
};
