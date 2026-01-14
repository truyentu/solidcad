/**
 * @file IntersectionVisualizer.cpp
 * @brief Implementation of intersection visualization
 */

#include "IntersectionVisualizer.h"
#include "../core/occt/RollCageProject.h"
#include "../core/occt/TubeIntersection.h"

// VTK
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkActor.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkPoints.h>
#include <vtkCellArray.h>
#include <vtkLine.h>
#include <vtkSphereSource.h>
#include <vtkAppendPolyData.h>
#include <vtkGlyph3D.h>

// OCCT
#include <TopoDS_Wire.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS.hxx>
#include <TopExp_Explorer.hxx>
#include <BRep_Tool.hxx>
#include <Geom_Curve.hxx>
#include <TopLoc_Location.hxx>

IntersectionVisualizer::IntersectionVisualizer(vtkRenderer* renderer,
                                                QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
}

IntersectionVisualizer::~IntersectionVisualizer()
{
    clearAll();
}

void IntersectionVisualizer::setProject(RollCageProject* project)
{
    m_project = project;

    if (m_project) {
        // Connect to project signals
        connect(m_project, &RollCageProject::nodesDetected,
                this, &IntersectionVisualizer::updateAll);
        connect(m_project, &RollCageProject::intersectionsTrimmed,
                this, &IntersectionVisualizer::updateAll);

        updateAll();
    } else {
        clearAll();
    }
}

void IntersectionVisualizer::updateAll()
{
    updateNodeVisualization();
    updateCurveVisualization();

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void IntersectionVisualizer::clearAll()
{
    // Remove node actors
    for (auto& actor : m_nodeActors) {
        if (m_renderer && actor) {
            m_renderer->RemoveActor(actor);
        }
    }
    m_nodeActors.clear();

    // Remove curves actor
    if (m_curvesActor && m_renderer) {
        m_renderer->RemoveActor(m_curvesActor);
    }
    m_curvesActor = nullptr;

    // Remove labeled intersections
    for (auto& actor : m_labeledIntersections) {
        if (m_renderer && actor) {
            m_renderer->RemoveActor(actor);
        }
    }
    m_labeledIntersections.clear();

    // Remove highlight
    if (m_highlightActor && m_renderer) {
        m_renderer->RemoveActor(m_highlightActor);
    }
    m_highlightActor = nullptr;

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void IntersectionVisualizer::setCurvesVisible(bool visible)
{
    m_curvesVisible = visible;

    if (m_curvesActor) {
        m_curvesActor->SetVisibility(visible ? 1 : 0);
    }

    for (auto& actor : m_labeledIntersections) {
        if (actor) {
            actor->SetVisibility(visible ? 1 : 0);
        }
    }

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void IntersectionVisualizer::setNodesVisible(bool visible)
{
    m_nodesVisible = visible;

    for (auto& actor : m_nodeActors) {
        if (actor) {
            actor->SetVisibility(visible ? 1 : 0);
        }
    }

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void IntersectionVisualizer::setCurveColor(double r, double g, double b)
{
    m_curveColor = {r, g, b};

    if (m_curvesActor) {
        m_curvesActor->GetProperty()->SetColor(r, g, b);
    }

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void IntersectionVisualizer::setCurveLineWidth(double width)
{
    m_curveLineWidth = width;

    if (m_curvesActor) {
        m_curvesActor->GetProperty()->SetLineWidth(width);
    }

    if (m_renderer) {
        m_renderer->GetRenderWindow()->Render();
    }
}

void IntersectionVisualizer::setNodeColor(double r, double g, double b)
{
    m_nodeColor = {r, g, b};
    updateNodeVisualization();
}

void IntersectionVisualizer::setNodeSize(double size)
{
    m_nodeSize = size;
    updateNodeVisualization();
}

void IntersectionVisualizer::setGussetNodeColor(double r, double g, double b)
{
    m_gussetNodeColor = {r, g, b};
    updateNodeVisualization();
}

void IntersectionVisualizer::showIntersection(const IntersectionResult& result,
                                               const QString& label)
{
    if (!result.hasIntersection || !m_renderer) {
        return;
    }

    // Remove existing if same label
    clearIntersection(label);

    // Create polydata from intersection curve
    vtkSmartPointer<vtkPolyData> polyData;

    if (!result.intersectionCurve.IsNull()) {
        polyData = wireToPolyData(result.intersectionCurve);
    } else if (!result.intersectionEdges.empty()) {
        // Combine edges into one polydata
        vtkSmartPointer<vtkAppendPolyData> appender =
            vtkSmartPointer<vtkAppendPolyData>::New();

        for (const TopoDS_Edge& edge : result.intersectionEdges) {
            vtkSmartPointer<vtkPolyData> edgeData = edgeToPolyData(edge);
            if (edgeData) {
                appender->AddInputData(edgeData);
            }
        }
        appender->Update();
        polyData = appender->GetOutput();
    }

    if (!polyData || polyData->GetNumberOfPoints() == 0) {
        return;
    }

    // Create actor
    vtkSmartPointer<vtkPolyDataMapper> mapper =
        vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    vtkSmartPointer<vtkActor> actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(m_curveColor[0], m_curveColor[1], m_curveColor[2]);
    actor->GetProperty()->SetLineWidth(m_curveLineWidth);
    actor->SetVisibility(m_curvesVisible ? 1 : 0);

    m_renderer->AddActor(actor);
    m_labeledIntersections[label] = actor;

    m_renderer->GetRenderWindow()->Render();
}

void IntersectionVisualizer::clearIntersection(const QString& label)
{
    if (m_labeledIntersections.contains(label)) {
        if (m_renderer) {
            m_renderer->RemoveActor(m_labeledIntersections[label]);
        }
        m_labeledIntersections.remove(label);
    }
}

void IntersectionVisualizer::highlightNode(int nodeId)
{
    clearNodeHighlight();

    if (!m_project || !m_renderer) {
        return;
    }

    // Find the node
    const CageNode* node = nullptr;
    for (const CageNode& n : m_project->nodes()) {
        if (n.id == nodeId) {
            node = &n;
            break;
        }
    }

    if (!node) {
        return;
    }

    m_highlightedNodeId = nodeId;

    // Create highlight sphere (larger than normal)
    vtkSmartPointer<vtkSphereSource> sphere =
        vtkSmartPointer<vtkSphereSource>::New();
    sphere->SetCenter(node->position.X(), node->position.Y(), node->position.Z());
    sphere->SetRadius(m_nodeSize * 1.5);
    sphere->SetPhiResolution(16);
    sphere->SetThetaResolution(16);
    sphere->Update();

    vtkSmartPointer<vtkPolyDataMapper> mapper =
        vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(sphere->GetOutputPort());

    m_highlightActor = vtkSmartPointer<vtkActor>::New();
    m_highlightActor->SetMapper(mapper);
    m_highlightActor->GetProperty()->SetColor(1.0, 1.0, 0.0);  // Yellow
    m_highlightActor->GetProperty()->SetOpacity(0.5);

    m_renderer->AddActor(m_highlightActor);
    m_renderer->GetRenderWindow()->Render();
}

void IntersectionVisualizer::clearNodeHighlight()
{
    m_highlightedNodeId = -1;

    if (m_highlightActor && m_renderer) {
        m_renderer->RemoveActor(m_highlightActor);
        m_highlightActor = nullptr;
        m_renderer->GetRenderWindow()->Render();
    }
}

// === Private Methods ===

void IntersectionVisualizer::updateNodeVisualization()
{
    // Remove existing node actors
    for (auto& actor : m_nodeActors) {
        if (m_renderer && actor) {
            m_renderer->RemoveActor(actor);
        }
    }
    m_nodeActors.clear();

    if (!m_project || !m_renderer) {
        return;
    }

    // Create actors for each node
    for (const CageNode& node : m_project->nodes()) {
        vtkSmartPointer<vtkActor> actor = createNodeActor(node);
        if (actor) {
            m_renderer->AddActor(actor);
            m_nodeActors[node.id] = actor;
        }
    }
}

void IntersectionVisualizer::updateCurveVisualization()
{
    // Remove existing curves actor
    if (m_curvesActor && m_renderer) {
        m_renderer->RemoveActor(m_curvesActor);
        m_curvesActor = nullptr;
    }

    // Intersection curves are typically shown via showIntersection()
    // This method can be extended to automatically extract curves
    // from the trimmed tubes if needed
}

vtkSmartPointer<vtkPolyData> IntersectionVisualizer::wireToPolyData(
    const TopoDS_Wire& wire)
{
    if (wire.IsNull()) {
        return nullptr;
    }

    vtkSmartPointer<vtkAppendPolyData> appender =
        vtkSmartPointer<vtkAppendPolyData>::New();

    for (TopExp_Explorer exp(wire, TopAbs_EDGE); exp.More(); exp.Next()) {
        TopoDS_Edge edge = TopoDS::Edge(exp.Current());
        vtkSmartPointer<vtkPolyData> edgeData = edgeToPolyData(edge);
        if (edgeData) {
            appender->AddInputData(edgeData);
        }
    }

    if (appender->GetNumberOfInputConnections(0) == 0) {
        return nullptr;
    }

    appender->Update();
    return appender->GetOutput();
}

vtkSmartPointer<vtkPolyData> IntersectionVisualizer::edgeToPolyData(
    const TopoDS_Edge& edge)
{
    if (edge.IsNull()) {
        return nullptr;
    }

    TopLoc_Location loc;
    Standard_Real first, last;
    Handle(Geom_Curve) curve = BRep_Tool::Curve(edge, loc, first, last);

    if (curve.IsNull()) {
        return nullptr;
    }

    // Sample the curve
    int numSamples = 50;
    vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();
    vtkSmartPointer<vtkCellArray> lines = vtkSmartPointer<vtkCellArray>::New();

    for (int i = 0; i <= numSamples; ++i) {
        double t = first + (last - first) * i / numSamples;
        gp_Pnt p = curve->Value(t);
        p.Transform(loc.Transformation());
        points->InsertNextPoint(p.X(), p.Y(), p.Z());

        if (i > 0) {
            vtkSmartPointer<vtkLine> line = vtkSmartPointer<vtkLine>::New();
            line->GetPointIds()->SetId(0, i - 1);
            line->GetPointIds()->SetId(1, i);
            lines->InsertNextCell(line);
        }
    }

    vtkSmartPointer<vtkPolyData> polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    return polyData;
}

vtkSmartPointer<vtkActor> IntersectionVisualizer::createNodeActor(
    const CageNode& node)
{
    vtkSmartPointer<vtkSphereSource> sphere =
        vtkSmartPointer<vtkSphereSource>::New();
    sphere->SetCenter(node.position.X(), node.position.Y(), node.position.Z());
    sphere->SetRadius(m_nodeSize);
    sphere->SetPhiResolution(12);
    sphere->SetThetaResolution(12);
    sphere->Update();

    vtkSmartPointer<vtkPolyDataMapper> mapper =
        vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(sphere->GetOutputPort());

    vtkSmartPointer<vtkActor> actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);

    // Color based on whether gusset is required
    if (node.requiresGusset) {
        actor->GetProperty()->SetColor(m_gussetNodeColor[0],
                                       m_gussetNodeColor[1],
                                       m_gussetNodeColor[2]);
    } else {
        actor->GetProperty()->SetColor(m_nodeColor[0],
                                       m_nodeColor[1],
                                       m_nodeColor[2]);
    }

    actor->SetVisibility(m_nodesVisible ? 1 : 0);

    return actor;
}
