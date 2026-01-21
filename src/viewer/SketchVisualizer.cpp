/**
 * @file SketchVisualizer.cpp
 * @brief VTK visualization for 2D Sketch entities
 */

#include "SketchVisualizer.h"

#ifdef TUBECAD_NEW_MODEL

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>

#include <vtkSphereSource.h>
#include <vtkLineSource.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkPoints.h>
#include <vtkCellArray.h>
#include <vtkPolyData.h>
#include <vtkTubeFilter.h>
#include <vtkRenderWindow.h>

#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

SketchVisualizer::SketchVisualizer(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
}

SketchVisualizer::~SketchVisualizer()
{
    clearAll();
}

void SketchVisualizer::setSketch(TubeCAD::Model::Sketch* sketch)
{
    if (m_sketch == sketch) return;

    clearAll();
    m_sketch = sketch;

    if (m_sketch) {
        updateAll();
    }
}

void SketchVisualizer::updateAll()
{
    if (!m_sketch || !m_renderer) return;

    // Remove existing actors
    for (auto it = m_entityActors.begin(); it != m_entityActors.end(); ++it) {
        m_renderer->RemoveActor(it.value());
    }
    m_entityActors.clear();

    // Create actors for all entities
    for (auto* entity : m_sketch->entities()) {
        vtkSmartPointer<vtkActor> actor;

        switch (entity->type()) {
        case TubeCAD::Model::SketchEntityType::Point:
            actor = createPointActor(static_cast<TubeCAD::Model::SketchPoint*>(entity));
            break;
        case TubeCAD::Model::SketchEntityType::Line:
            actor = createLineActor(static_cast<TubeCAD::Model::SketchLine*>(entity));
            break;
        case TubeCAD::Model::SketchEntityType::Circle:
            actor = createCircleActor(static_cast<TubeCAD::Model::SketchCircle*>(entity));
            break;
        case TubeCAD::Model::SketchEntityType::Arc:
            actor = createArcActor(static_cast<TubeCAD::Model::SketchArc*>(entity));
            break;
        default:
            continue;
        }

        if (actor) {
            m_entityActors[entity->id()] = actor;
            m_renderer->AddActor(actor);
            applyEntityStyle(entity->id(), false, false);
        }
    }

    // Update open endpoints
    updateOpenEndpoints();

    render();
}

void SketchVisualizer::updateEntity(int entityId)
{
    if (!m_sketch || !m_renderer) return;

    // Remove old actor
    if (m_entityActors.contains(entityId)) {
        m_renderer->RemoveActor(m_entityActors[entityId]);
        m_entityActors.remove(entityId);
    }

    // Find entity
    auto* entity = m_sketch->entity(entityId);
    if (!entity) return;

    vtkSmartPointer<vtkActor> actor;
    switch (entity->type()) {
    case TubeCAD::Model::SketchEntityType::Point:
        actor = createPointActor(static_cast<TubeCAD::Model::SketchPoint*>(entity));
        break;
    case TubeCAD::Model::SketchEntityType::Line:
        actor = createLineActor(static_cast<TubeCAD::Model::SketchLine*>(entity));
        break;
    case TubeCAD::Model::SketchEntityType::Circle:
        actor = createCircleActor(static_cast<TubeCAD::Model::SketchCircle*>(entity));
        break;
    case TubeCAD::Model::SketchEntityType::Arc:
        actor = createArcActor(static_cast<TubeCAD::Model::SketchArc*>(entity));
        break;
    default:
        return;
    }

    if (actor) {
        m_entityActors[entityId] = actor;
        m_renderer->AddActor(actor);
        applyEntityStyle(entityId, isSelected(entityId), entityId == m_hoverEntityId);
    }

    render();
}

void SketchVisualizer::clearAll()
{
    if (!m_renderer) return;

    // Remove entity actors
    for (auto it = m_entityActors.begin(); it != m_entityActors.end(); ++it) {
        m_renderer->RemoveActor(it.value());
    }
    m_entityActors.clear();

    // Remove open endpoint markers
    for (auto& actor : m_openEndpointActors) {
        m_renderer->RemoveActor(actor);
    }
    m_openEndpointActors.clear();

    // Remove preview
    if (m_previewActor) {
        m_renderer->RemoveActor(m_previewActor);
        m_previewActor = nullptr;
    }

    m_selectedEntityIds.clear();
    m_hoverEntityId = -1;

    render();
}

void SketchVisualizer::setVisible(bool visible)
{
    if (m_visible == visible) return;
    m_visible = visible;

    for (auto it = m_entityActors.begin(); it != m_entityActors.end(); ++it) {
        it.value()->SetVisibility(visible ? 1 : 0);
    }

    for (auto& actor : m_openEndpointActors) {
        actor->SetVisibility(visible && m_showOpenEndpoints ? 1 : 0);
    }

    render();
}

void SketchVisualizer::setConstructionVisible(bool visible)
{
    if (m_constructionVisible == visible) return;
    m_constructionVisible = visible;

    if (!m_sketch) return;

    for (auto it = m_entityActors.begin(); it != m_entityActors.end(); ++it) {
        auto* entity = m_sketch->entity(it.key());
        if (entity && entity->isConstruction()) {
            it.value()->SetVisibility(visible && m_visible ? 1 : 0);
        }
    }

    render();
}

void SketchVisualizer::highlightEntity(int entityId)
{
    // Clear old selection styling
    for (int id : m_selectedEntityIds) {
        if (m_entityActors.contains(id)) {
            applyEntityStyle(id, false, id == m_hoverEntityId);
        }
    }

    // Update selection set
    m_selectedEntityIds.clear();
    if (entityId >= 0) {
        m_selectedEntityIds.insert(entityId);
    }

    // Apply new selection styling
    if (entityId >= 0 && m_entityActors.contains(entityId)) {
        applyEntityStyle(entityId, true, false);
    }

    render();
}

void SketchVisualizer::setHoverEntity(int entityId)
{
    if (m_hoverEntityId == entityId) return;

    // Clear old hover
    if (m_hoverEntityId >= 0 && m_entityActors.contains(m_hoverEntityId)) {
        applyEntityStyle(m_hoverEntityId, isSelected(m_hoverEntityId), false);
    }

    m_hoverEntityId = entityId;

    // Apply new hover
    if (entityId >= 0 && m_entityActors.contains(entityId)) {
        applyEntityStyle(entityId, isSelected(entityId), true);
    }

    render();
}

void SketchVisualizer::clearHighlight()
{
    for (int id : m_selectedEntityIds) {
        if (m_entityActors.contains(id)) {
            applyEntityStyle(id, false, false);
        }
    }
    m_selectedEntityIds.clear();
    setHoverEntity(-1);
}

void SketchVisualizer::addToSelection(int entityId)
{
    if (entityId < 0 || !m_entityActors.contains(entityId)) return;

    m_selectedEntityIds.insert(entityId);
    applyEntityStyle(entityId, true, false);
    render();
}

void SketchVisualizer::removeFromSelection(int entityId)
{
    if (entityId < 0 || m_selectedEntityIds.find(entityId) == m_selectedEntityIds.end()) return;

    m_selectedEntityIds.erase(entityId);
    if (m_entityActors.contains(entityId)) {
        applyEntityStyle(entityId, false, entityId == m_hoverEntityId);
    }
    render();
}

void SketchVisualizer::toggleSelection(int entityId)
{
    if (entityId < 0) return;

    if (isSelected(entityId)) {
        removeFromSelection(entityId);
    } else {
        addToSelection(entityId);
    }
}

int SketchVisualizer::findEntityByActor(vtkActor* actor) const
{
    for (auto it = m_entityActors.begin(); it != m_entityActors.end(); ++it) {
        if (it.value().Get() == actor) {
            return it.key();
        }
    }
    return -1;
}

int SketchVisualizer::findPointAtScreenPos(int screenX, int screenY, double tolerance) const
{
    if (!m_sketch || !m_renderer) return -1;

    // Get camera for coordinate conversion
    auto* camera = m_renderer->GetActiveCamera();
    if (!camera) return -1;

    // Check each point
    for (auto* point : m_sketch->points()) {
        double worldPos[4] = { point->x(), point->y(), getSketchZ(), 1.0 };
        double displayPos[3];

        m_renderer->SetWorldPoint(worldPos);
        m_renderer->WorldToDisplay();
        m_renderer->GetDisplayPoint(displayPos);

        double dx = displayPos[0] - screenX;
        double dy = displayPos[1] - screenY;
        double dist = std::sqrt(dx * dx + dy * dy);

        if (dist < tolerance) {
            return point->id();
        }
    }

    return -1;
}

int SketchVisualizer::findLineAtScreenPos(int screenX, int screenY, double tolerance) const
{
    if (!m_sketch || !m_renderer) return -1;

    // Convert screen position to world coordinates on sketch plane
    double displayPos[3] = { static_cast<double>(screenX), static_cast<double>(screenY), 0 };
    m_renderer->SetDisplayPoint(displayPos);
    m_renderer->DisplayToWorld();
    double* worldPos = m_renderer->GetWorldPoint();
    if (worldPos[3] == 0.0) return -1;

    double clickX = worldPos[0] / worldPos[3];
    double clickY = worldPos[1] / worldPos[3];

    double minDist = 1e9;
    int nearestId = -1;

    for (auto* line : m_sketch->lines()) {
        double x1 = line->startPoint()->x();
        double y1 = line->startPoint()->y();
        double x2 = line->endPoint()->x();
        double y2 = line->endPoint()->y();

        // Distance from point to line segment
        double dx = x2 - x1;
        double dy = y2 - y1;
        double len2 = dx * dx + dy * dy;

        if (len2 < 1e-10) continue;

        double t = ((clickX - x1) * dx + (clickY - y1) * dy) / len2;
        t = std::max(0.0, std::min(1.0, t));

        double projX = x1 + t * dx;
        double projY = y1 + t * dy;

        double dist = std::sqrt((clickX - projX) * (clickX - projX) +
                                (clickY - projY) * (clickY - projY));

        if (dist < minDist) {
            minDist = dist;
            nearestId = line->id();
        }
    }

    // Convert world tolerance to approximate value (simplified)
    if (minDist < tolerance) {
        return nearestId;
    }

    return -1;
}

int SketchVisualizer::findEntityAtScreenPos(int screenX, int screenY, double tolerance) const
{
    // First try points (higher priority)
    int pointId = findPointAtScreenPos(screenX, screenY, tolerance);
    if (pointId >= 0) return pointId;

    // Then try lines
    int lineId = findLineAtScreenPos(screenX, screenY, tolerance);
    if (lineId >= 0) return lineId;

    // TODO: Add circle and arc detection

    return -1;
}

void SketchVisualizer::setNormalColor(double r, double g, double b)
{
    m_normalColor[0] = r;
    m_normalColor[1] = g;
    m_normalColor[2] = b;
    updateAll();
}

void SketchVisualizer::setConstructionColor(double r, double g, double b)
{
    m_constructionColor[0] = r;
    m_constructionColor[1] = g;
    m_constructionColor[2] = b;
    updateAll();
}

void SketchVisualizer::setSelectedColor(double r, double g, double b)
{
    m_selectedColor[0] = r;
    m_selectedColor[1] = g;
    m_selectedColor[2] = b;
    updateAll();
}

void SketchVisualizer::setHoverColor(double r, double g, double b)
{
    m_hoverColor[0] = r;
    m_hoverColor[1] = g;
    m_hoverColor[2] = b;
    updateAll();
}

void SketchVisualizer::showOpenEndpoints(bool show)
{
    if (m_showOpenEndpoints == show) return;
    m_showOpenEndpoints = show;
    updateOpenEndpoints();
}

void SketchVisualizer::updateOpenEndpoints()
{
    if (!m_renderer) return;

    // Remove existing markers
    for (auto& actor : m_openEndpointActors) {
        m_renderer->RemoveActor(actor);
    }
    m_openEndpointActors.clear();

    if (!m_sketch || !m_showOpenEndpoints || !m_visible) return;

    // Get open endpoints from sketch
    auto openPoints = m_sketch->openEndpoints();

    for (auto* point : openPoints) {
        // Create red sphere marker for open endpoint
        auto sphereSource = vtkSmartPointer<vtkSphereSource>::New();
        sphereSource->SetCenter(point->x(), point->y(), getSketchZ());
        sphereSource->SetRadius(m_pointRadius * 1.5);  // Slightly larger
        sphereSource->SetPhiResolution(16);
        sphereSource->SetThetaResolution(16);

        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputConnection(sphereSource->GetOutputPort());

        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper);
        actor->GetProperty()->SetColor(1.0, 0.0, 0.0);  // Red
        actor->GetProperty()->SetOpacity(0.7);

        m_renderer->AddActor(actor);
        m_openEndpointActors.push_back(actor);
    }

    render();
}

void SketchVisualizer::showPreviewLine(double x1, double y1, double x2, double y2)
{
    hidePreview();

    double z = getSketchZ();

    auto lineSource = vtkSmartPointer<vtkLineSource>::New();
    lineSource->SetPoint1(x1, y1, z);
    lineSource->SetPoint2(x2, y2, z);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(lineSource->GetOutputPort());

    m_previewActor = vtkSmartPointer<vtkActor>::New();
    m_previewActor->SetMapper(mapper);
    m_previewActor->GetProperty()->SetColor(0.5, 0.5, 1.0);  // Light blue
    m_previewActor->GetProperty()->SetLineWidth(m_lineWidth);
    m_previewActor->GetProperty()->SetLineStipplePattern(0xAAAA);  // Dashed
    m_previewActor->GetProperty()->SetOpacity(0.7);

    m_renderer->AddActor(m_previewActor);
    render();
}

void SketchVisualizer::showPreviewCircle(double cx, double cy, double radius)
{
    hidePreview();

    double z = getSketchZ();
    const int segments = 64;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    for (int i = 0; i <= segments; ++i) {
        double angle = 2.0 * M_PI * i / segments;
        double x = cx + radius * std::cos(angle);
        double y = cy + radius * std::sin(angle);
        points->InsertNextPoint(x, y, z);
    }

    lines->InsertNextCell(segments + 1);
    for (int i = 0; i <= segments; ++i) {
        lines->InsertCellPoint(i);
    }

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    m_previewActor = vtkSmartPointer<vtkActor>::New();
    m_previewActor->SetMapper(mapper);
    m_previewActor->GetProperty()->SetColor(0.5, 0.5, 1.0);
    m_previewActor->GetProperty()->SetLineWidth(m_lineWidth);
    m_previewActor->GetProperty()->SetOpacity(0.7);

    m_renderer->AddActor(m_previewActor);
    render();
}

void SketchVisualizer::showPreviewArc(double cx, double cy, double startAngle, double endAngle, double radius)
{
    hidePreview();

    double z = getSketchZ();
    const int segments = 32;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    double angleSpan = endAngle - startAngle;
    if (angleSpan < 0) angleSpan += 2.0 * M_PI;

    for (int i = 0; i <= segments; ++i) {
        double t = static_cast<double>(i) / segments;
        double angle = startAngle + t * angleSpan;
        double x = cx + radius * std::cos(angle);
        double y = cy + radius * std::sin(angle);
        points->InsertNextPoint(x, y, z);
    }

    lines->InsertNextCell(segments + 1);
    for (int i = 0; i <= segments; ++i) {
        lines->InsertCellPoint(i);
    }

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    m_previewActor = vtkSmartPointer<vtkActor>::New();
    m_previewActor->SetMapper(mapper);
    m_previewActor->GetProperty()->SetColor(0.5, 0.5, 1.0);
    m_previewActor->GetProperty()->SetLineWidth(m_lineWidth);
    m_previewActor->GetProperty()->SetOpacity(0.7);

    m_renderer->AddActor(m_previewActor);
    render();
}

void SketchVisualizer::hidePreview()
{
    if (m_previewActor && m_renderer) {
        m_renderer->RemoveActor(m_previewActor);
        m_previewActor = nullptr;
        render();
    }
}

vtkSmartPointer<vtkActor> SketchVisualizer::createPointActor(TubeCAD::Model::SketchPoint* point)
{
    auto sphereSource = vtkSmartPointer<vtkSphereSource>::New();
    sphereSource->SetCenter(point->x(), point->y(), getSketchZ());
    sphereSource->SetRadius(m_pointRadius);
    sphereSource->SetPhiResolution(16);
    sphereSource->SetThetaResolution(16);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(sphereSource->GetOutputPort());

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);

    return actor;
}

vtkSmartPointer<vtkActor> SketchVisualizer::createLineActor(TubeCAD::Model::SketchLine* line)
{
    double z = getSketchZ();

    auto lineSource = vtkSmartPointer<vtkLineSource>::New();
    lineSource->SetPoint1(line->startPoint()->x(), line->startPoint()->y(), z);
    lineSource->SetPoint2(line->endPoint()->x(), line->endPoint()->y(), z);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(lineSource->GetOutputPort());

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetLineWidth(m_lineWidth);

    return actor;
}

vtkSmartPointer<vtkActor> SketchVisualizer::createCircleActor(TubeCAD::Model::SketchCircle* circle)
{
    double z = getSketchZ();
    double cx = circle->center()->x();
    double cy = circle->center()->y();
    double radius = circle->radius();
    const int segments = 64;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    for (int i = 0; i <= segments; ++i) {
        double angle = 2.0 * M_PI * i / segments;
        double x = cx + radius * std::cos(angle);
        double y = cy + radius * std::sin(angle);
        points->InsertNextPoint(x, y, z);
    }

    lines->InsertNextCell(segments + 1);
    for (int i = 0; i <= segments; ++i) {
        lines->InsertCellPoint(i);
    }

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetLineWidth(m_lineWidth);

    return actor;
}

vtkSmartPointer<vtkActor> SketchVisualizer::createArcActor(TubeCAD::Model::SketchArc* arc)
{
    double z = getSketchZ();
    double cx = arc->center()->x();
    double cy = arc->center()->y();
    double radius = arc->radius();

    // Calculate start and end angles
    double startX = arc->startPoint()->x() - cx;
    double startY = arc->startPoint()->y() - cy;
    double endX = arc->endPoint()->x() - cx;
    double endY = arc->endPoint()->y() - cy;

    double startAngle = std::atan2(startY, startX);
    double endAngle = std::atan2(endY, endX);

    const int segments = 32;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    double angleSpan = endAngle - startAngle;
    if (angleSpan < 0) angleSpan += 2.0 * M_PI;

    for (int i = 0; i <= segments; ++i) {
        double t = static_cast<double>(i) / segments;
        double angle = startAngle + t * angleSpan;
        double x = cx + radius * std::cos(angle);
        double y = cy + radius * std::sin(angle);
        points->InsertNextPoint(x, y, z);
    }

    lines->InsertNextCell(segments + 1);
    for (int i = 0; i <= segments; ++i) {
        lines->InsertCellPoint(i);
    }

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetLineWidth(m_lineWidth);

    return actor;
}

void SketchVisualizer::applyEntityStyle(int entityId, bool highlighted, bool hovered)
{
    if (!m_entityActors.contains(entityId) || !m_sketch) return;

    auto actor = m_entityActors[entityId];
    auto* entity = m_sketch->entity(entityId);
    if (!entity) return;

    // Check if entity is in selection set (override highlighted parameter)
    bool isInSelection = m_selectedEntityIds.find(entityId) != m_selectedEntityIds.end();

    double* color;
    if (highlighted || isInSelection) {
        color = m_selectedColor;
    } else if (hovered) {
        color = m_hoverColor;
    } else if (entity->isConstruction()) {
        color = m_constructionColor;
    } else {
        color = m_normalColor;
    }

    actor->GetProperty()->SetColor(color[0], color[1], color[2]);

    // Construction geometry uses dashed lines
    if (entity->isConstruction() && entity->type() != TubeCAD::Model::SketchEntityType::Point) {
        actor->GetProperty()->SetLineStipplePattern(0xAAAA);
    } else {
        actor->GetProperty()->SetLineStipplePattern(0xFFFF);
    }

    // Hide construction if not visible
    if (entity->isConstruction() && !m_constructionVisible) {
        actor->SetVisibility(0);
    } else {
        actor->SetVisibility(m_visible ? 1 : 0);
    }
}

void SketchVisualizer::render()
{
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->Render();
    }
}

double SketchVisualizer::getSketchZ() const
{
    // For now, sketches are on Z=0 plane
    // Later this will use the sketch's plane
    return 0.01;  // Slight offset to prevent z-fighting
}

// === Constraint Visualization ===

void SketchVisualizer::setConstraintsVisible(bool visible)
{
    if (m_constraintsVisible == visible) return;
    m_constraintsVisible = visible;

    for (auto& actor : m_constraintActors) {
        actor->SetVisibility(visible && m_visible ? 1 : 0);
    }

    render();
}

void SketchVisualizer::updateConstraints()
{
    clearConstraintVisuals();

    if (!m_sketch || !m_constraintsVisible) return;

    // TODO: Query constraints from sketch and visualize them
    // For now, this is a placeholder - actual implementation would
    // iterate through sketch's constraints and call appropriate
    // show*Constraint methods based on constraint type

    render();
}

void SketchVisualizer::showHorizontalConstraint(double x, double y)
{
    if (!m_renderer) return;

    double z = getSketchZ() + 0.01;  // Slightly above sketch

    // Create horizontal line symbol "H" using lines
    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    double size = 5.0;  // Icon size in mm

    // "H" shape
    points->InsertNextPoint(x - size/2, y - size/2, z);  // 0: left bottom
    points->InsertNextPoint(x - size/2, y + size/2, z);  // 1: left top
    points->InsertNextPoint(x - size/2, y, z);           // 2: left middle
    points->InsertNextPoint(x + size/2, y, z);           // 3: right middle
    points->InsertNextPoint(x + size/2, y - size/2, z);  // 4: right bottom
    points->InsertNextPoint(x + size/2, y + size/2, z);  // 5: right top

    // Left vertical
    lines->InsertNextCell(2);
    lines->InsertCellPoint(0);
    lines->InsertCellPoint(1);

    // Horizontal bar
    lines->InsertNextCell(2);
    lines->InsertCellPoint(2);
    lines->InsertCellPoint(3);

    // Right vertical
    lines->InsertNextCell(2);
    lines->InsertCellPoint(4);
    lines->InsertCellPoint(5);

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(1.0, 0.5, 0.0);  // Orange
    actor->GetProperty()->SetLineWidth(2.0);

    m_renderer->AddActor(actor);
    m_constraintActors.push_back(actor);
}

void SketchVisualizer::showVerticalConstraint(double x, double y)
{
    if (!m_renderer) return;

    double z = getSketchZ() + 0.01;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    double size = 5.0;

    // "V" shape
    points->InsertNextPoint(x - size/2, y + size/2, z);  // 0: left top
    points->InsertNextPoint(x, y - size/2, z);           // 1: bottom center
    points->InsertNextPoint(x + size/2, y + size/2, z);  // 2: right top

    lines->InsertNextCell(3);
    lines->InsertCellPoint(0);
    lines->InsertCellPoint(1);
    lines->InsertCellPoint(2);

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(1.0, 0.5, 0.0);  // Orange
    actor->GetProperty()->SetLineWidth(2.0);

    m_renderer->AddActor(actor);
    m_constraintActors.push_back(actor);
}

void SketchVisualizer::showCoincidentConstraint(double x, double y)
{
    if (!m_renderer) return;

    double z = getSketchZ() + 0.01;

    // Small circle with cross
    auto sphereSource = vtkSmartPointer<vtkSphereSource>::New();
    sphereSource->SetCenter(x, y, z);
    sphereSource->SetRadius(2.0);
    sphereSource->SetPhiResolution(12);
    sphereSource->SetThetaResolution(12);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(sphereSource->GetOutputPort());

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(1.0, 0.0, 1.0);  // Magenta
    actor->GetProperty()->SetOpacity(0.8);

    m_renderer->AddActor(actor);
    m_constraintActors.push_back(actor);
}

void SketchVisualizer::showEqualConstraint(double x1, double y1, double x2, double y2)
{
    if (!m_renderer) return;

    double z = getSketchZ() + 0.01;

    // Draw "=" symbol at midpoint
    double mx = (x1 + x2) / 2;
    double my = (y1 + y2) / 2;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    double size = 4.0;
    double gap = 1.5;

    // Top line of "="
    points->InsertNextPoint(mx - size/2, my + gap/2, z);
    points->InsertNextPoint(mx + size/2, my + gap/2, z);

    // Bottom line of "="
    points->InsertNextPoint(mx - size/2, my - gap/2, z);
    points->InsertNextPoint(mx + size/2, my - gap/2, z);

    lines->InsertNextCell(2);
    lines->InsertCellPoint(0);
    lines->InsertCellPoint(1);

    lines->InsertNextCell(2);
    lines->InsertCellPoint(2);
    lines->InsertCellPoint(3);

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(0.0, 0.8, 0.0);  // Green
    actor->GetProperty()->SetLineWidth(2.0);

    m_renderer->AddActor(actor);
    m_constraintActors.push_back(actor);
}

void SketchVisualizer::showDistanceConstraint(double x1, double y1, double x2, double y2, double distance)
{
    if (!m_renderer) return;

    double z = getSketchZ() + 0.01;

    // Draw dimension line with arrows
    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    // Main dimension line (offset from geometry)
    double dx = x2 - x1;
    double dy = y2 - y1;
    double len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-6) return;

    // Perpendicular offset
    double px = -dy / len * 10.0;  // 10mm offset
    double py = dx / len * 10.0;

    double ox1 = x1 + px;
    double oy1 = y1 + py;
    double ox2 = x2 + px;
    double oy2 = y2 + py;

    // Main line
    points->InsertNextPoint(ox1, oy1, z);  // 0
    points->InsertNextPoint(ox2, oy2, z);  // 1

    // Extension lines
    points->InsertNextPoint(x1, y1, z);    // 2
    points->InsertNextPoint(ox1, oy1, z);  // 3
    points->InsertNextPoint(x2, y2, z);    // 4
    points->InsertNextPoint(ox2, oy2, z);  // 5

    // Arrow heads
    double arrowLen = 3.0;
    double arrowAngle = 0.3;  // radians

    double ux = dx / len;
    double uy = dy / len;

    // Left arrow (at point 0)
    double ax1 = ox1 + arrowLen * (ux * std::cos(arrowAngle) - uy * std::sin(arrowAngle));
    double ay1 = oy1 + arrowLen * (ux * std::sin(arrowAngle) + uy * std::cos(arrowAngle));
    double ax2 = ox1 + arrowLen * (ux * std::cos(-arrowAngle) - uy * std::sin(-arrowAngle));
    double ay2 = oy1 + arrowLen * (ux * std::sin(-arrowAngle) + uy * std::cos(-arrowAngle));

    points->InsertNextPoint(ax1, ay1, z);  // 6
    points->InsertNextPoint(ax2, ay2, z);  // 7

    // Right arrow (at point 1)
    double bx1 = ox2 - arrowLen * (ux * std::cos(arrowAngle) - uy * std::sin(arrowAngle));
    double by1 = oy2 - arrowLen * (ux * std::sin(arrowAngle) + uy * std::cos(arrowAngle));
    double bx2 = ox2 - arrowLen * (ux * std::cos(-arrowAngle) - uy * std::sin(-arrowAngle));
    double by2 = oy2 - arrowLen * (ux * std::sin(-arrowAngle) + uy * std::cos(-arrowAngle));

    points->InsertNextPoint(bx1, by1, z);  // 8
    points->InsertNextPoint(bx2, by2, z);  // 9

    // Dimension line
    lines->InsertNextCell(2);
    lines->InsertCellPoint(0);
    lines->InsertCellPoint(1);

    // Extension lines
    lines->InsertNextCell(2);
    lines->InsertCellPoint(2);
    lines->InsertCellPoint(3);

    lines->InsertNextCell(2);
    lines->InsertCellPoint(4);
    lines->InsertCellPoint(5);

    // Left arrow
    lines->InsertNextCell(3);
    lines->InsertCellPoint(6);
    lines->InsertCellPoint(0);
    lines->InsertCellPoint(7);

    // Right arrow
    lines->InsertNextCell(3);
    lines->InsertCellPoint(8);
    lines->InsertCellPoint(1);
    lines->InsertCellPoint(9);

    auto polyData = vtkSmartPointer<vtkPolyData>::New();
    polyData->SetPoints(points);
    polyData->SetLines(lines);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputData(polyData);

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(0.0, 0.5, 1.0);  // Blue
    actor->GetProperty()->SetLineWidth(1.5);

    m_renderer->AddActor(actor);
    m_constraintActors.push_back(actor);

    // Note: Adding text for dimension value would require vtkTextActor
    // which is more complex. For now, just show the lines.
}

void SketchVisualizer::clearConstraintVisuals()
{
    if (!m_renderer) return;

    for (auto& actor : m_constraintActors) {
        m_renderer->RemoveActor(actor);
    }
    m_constraintActors.clear();
}

#endif // TUBECAD_NEW_MODEL
