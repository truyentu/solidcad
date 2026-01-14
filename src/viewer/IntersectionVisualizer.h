/**
 * @file IntersectionVisualizer.h
 * @brief Visualizes tube intersection curves in VTK
 *
 * Features:
 * - Display intersection curves as colored lines
 * - Show node points with spheres
 * - Display intersection angles
 * - Toggle visibility
 */

#pragma once

#include <QObject>
#include <QMap>
#include <vtkSmartPointer.h>
#include <array>

// Forward declarations - VTK
class vtkRenderer;
class vtkActor;
class vtkPolyData;
class vtkPolyDataMapper;
class vtkSphereSource;
class vtkPoints;
class vtkCellArray;

// Forward declarations - OCCT
class TopoDS_Wire;
class TopoDS_Edge;

// Forward declarations - Project
class RollCageProject;
struct CageNode;
struct IntersectionResult;

/**
 * @class IntersectionVisualizer
 * @brief Displays intersection curves and nodes in VTK scene
 */
class IntersectionVisualizer : public QObject
{
    Q_OBJECT

public:
    explicit IntersectionVisualizer(vtkRenderer* renderer, QObject* parent = nullptr);
    ~IntersectionVisualizer() override;

    // === Project Connection ===

    /**
     * @brief Set project to visualize
     */
    void setProject(RollCageProject* project);

    // === Visualization Control ===

    /**
     * @brief Update all visualizations from project data
     */
    void updateAll();

    /**
     * @brief Clear all visualizations
     */
    void clearAll();

    /**
     * @brief Set visibility of intersection curves
     */
    void setCurvesVisible(bool visible);
    bool areCurvesVisible() const { return m_curvesVisible; }

    /**
     * @brief Set visibility of node spheres
     */
    void setNodesVisible(bool visible);
    bool areNodesVisible() const { return m_nodesVisible; }

    // === Appearance ===

    /**
     * @brief Set color for intersection curves
     */
    void setCurveColor(double r, double g, double b);

    /**
     * @brief Set line width for curves
     */
    void setCurveLineWidth(double width);

    /**
     * @brief Set color for node spheres
     */
    void setNodeColor(double r, double g, double b);

    /**
     * @brief Set size of node spheres
     */
    void setNodeSize(double size);

    /**
     * @brief Set color for gusset-required nodes
     */
    void setGussetNodeColor(double r, double g, double b);

    // === Specific Visualizations ===

    /**
     * @brief Visualize a single intersection result
     */
    void showIntersection(const IntersectionResult& result,
                          const QString& label = "");

    /**
     * @brief Clear a specific intersection visualization
     */
    void clearIntersection(const QString& label);

    /**
     * @brief Highlight a specific node
     */
    void highlightNode(int nodeId);

    /**
     * @brief Clear node highlight
     */
    void clearNodeHighlight();

signals:
    void nodeClicked(int nodeId);
    void curveClicked(int tubeId1, int tubeId2);

private:
    /**
     * @brief Create visualization for project nodes
     */
    void updateNodeVisualization();

    /**
     * @brief Create visualization for intersection curves
     */
    void updateCurveVisualization();

    /**
     * @brief Convert OCCT wire to VTK polydata
     */
    vtkSmartPointer<vtkPolyData> wireToPolyData(const TopoDS_Wire& wire);

    /**
     * @brief Convert OCCT edge to VTK polydata
     */
    vtkSmartPointer<vtkPolyData> edgeToPolyData(const TopoDS_Edge& edge);

    /**
     * @brief Create sphere actor for a node
     */
    vtkSmartPointer<vtkActor> createNodeActor(const CageNode& node);

    // Renderer (not owned)
    vtkRenderer* m_renderer;

    // Project connection
    RollCageProject* m_project = nullptr;

    // Actors
    vtkSmartPointer<vtkActor> m_curvesActor;
    vtkSmartPointer<vtkActor> m_nodesActor;
    QMap<int, vtkSmartPointer<vtkActor>> m_nodeActors;
    QMap<QString, vtkSmartPointer<vtkActor>> m_labeledIntersections;

    // Highlight
    int m_highlightedNodeId = -1;
    vtkSmartPointer<vtkActor> m_highlightActor;

    // Visibility
    bool m_curvesVisible = true;
    bool m_nodesVisible = true;

    // Appearance
    std::array<double, 3> m_curveColor = {1.0, 0.0, 0.0};  // Red
    double m_curveLineWidth = 2.0;
    std::array<double, 3> m_nodeColor = {0.0, 1.0, 0.0};   // Green
    double m_nodeSize = 5.0;
    std::array<double, 3> m_gussetNodeColor = {1.0, 0.5, 0.0};  // Orange
};
