/**
 * @file SketchVisualizer.cpp
 * @brief VTK visualization for 2D Sketch entities
 */

#include "SketchVisualizer.h"
#include "SketchDimensionVisualBuilder.h"

#ifdef TUBECAD_NEW_MODEL

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/DimensionInfo.h>

#include <vtkSphereSource.h>
#include <vtkLineSource.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkPoints.h>
#include <vtkCellArray.h>
#include <vtkPolyData.h>
#include <vtkTubeFilter.h>
#include <vtkRenderWindow.h>
#include <vtkTextActor.h>
#include <vtkTextProperty.h>

#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace {

TubeCAD::Geometry::Point3 sketchToWorld(const TubeCAD::Model::Sketch* sketch,
                                        double u, double v, double lift = 0.05)
{
    if (!sketch) {
        return TubeCAD::Geometry::Point3(u, v, lift);
    }
    const auto& plane = sketch->plane();
    return plane.toWorld3D(u, v) + plane.normal() * lift;
}

void insertSketchPoint(vtkPoints* pts, const TubeCAD::Model::Sketch* sketch,
                       double u, double v, double lift = 0.05)
{
    const auto p = sketchToWorld(sketch, u, v, lift);
    pts->InsertNextPoint(p.x(), p.y(), p.z());
}

} // namespace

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

    // Update open endpoints & committed dimensions
    updateOpenEndpoints();
    updateDimensions();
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
    for (auto it = m_entityActors.begin(); it != m_entityActors.end(); ++it) m_renderer->RemoveActor(it.value());
    m_entityActors.clear();
    for (auto& actor : m_openEndpointActors) m_renderer->RemoveActor(actor);
    m_openEndpointActors.clear();
    clearConstraintVisuals();
    for (auto it = m_dimensionLineActors.begin(); it != m_dimensionLineActors.end(); ++it) m_renderer->RemoveActor(it.value());
    m_dimensionLineActors.clear();
    for (auto it = m_dimensionTextActors.begin(); it != m_dimensionTextActors.end(); ++it) m_renderer->RemoveActor2D(it.value());
    m_dimensionTextActors.clear();
    if (m_previewActor) {
        m_renderer->RemoveActor(m_previewActor);
        m_previewActor = nullptr;
    }
    m_selectedEntityIds.clear();
    m_hoverEntityId = -1;
    m_selectedDimensionId = -1;
    m_hoveredDimensionId = -1;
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
    for (auto it = m_dimensionLineActors.begin(); it != m_dimensionLineActors.end(); ++it) {
        it.value()->SetVisibility(visible ? 1 : 0);
    }
    for (auto it = m_dimensionTextActors.begin(); it != m_dimensionTextActors.end(); ++it) {
        it.value()->SetVisibility(visible ? 1 : 0);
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
    if (!m_sketch || !m_renderer || !m_renderer->GetActiveCamera()) return -1;

    const double lift = getSketchZ();
    for (auto* point : m_sketch->points()) {
        const auto p = sketchToWorld(m_sketch, point->x(), point->y(), lift);
        double displayPos[3];
        m_renderer->SetWorldPoint(p.x(), p.y(), p.z(), 1.0);
        m_renderer->WorldToDisplay();
        m_renderer->GetDisplayPoint(displayPos);

        const double dx = displayPos[0] - screenX;
        const double dy = displayPos[1] - screenY;
        if (std::sqrt(dx * dx + dy * dy) < tolerance) {
            return point->id();
        }
    }

    return -1;
}

int SketchVisualizer::findLineAtScreenPos(int screenX, int screenY, double tolerance) const
{
    if (!m_sketch || !m_renderer || !m_renderer->GetActiveCamera()) return -1;

    const double lift = getSketchZ();
    double minDist = 1e9;
    int nearestId = -1;

    for (auto* line : m_sketch->lines()) {
        const auto p1 = sketchToWorld(m_sketch, line->startPoint()->x(), line->startPoint()->y(), lift);
        const auto p2 = sketchToWorld(m_sketch, line->endPoint()->x(), line->endPoint()->y(), lift);
        double d1[3], d2[3];
        m_renderer->SetWorldPoint(p1.x(), p1.y(), p1.z(), 1.0);
        m_renderer->WorldToDisplay();
        m_renderer->GetDisplayPoint(d1);
        m_renderer->SetWorldPoint(p2.x(), p2.y(), p2.z(), 1.0);
        m_renderer->WorldToDisplay();
        m_renderer->GetDisplayPoint(d2);

        const double dx = d2[0] - d1[0];
        const double dy = d2[1] - d1[1];
        const double len2 = dx * dx + dy * dy;
        if (len2 < 1e-10) continue;

        const double t = std::max(0.0, std::min(1.0, ((screenX - d1[0]) * dx + (screenY - d1[1]) * dy) / len2));
        const double px = d1[0] + t * dx;
        const double py = d1[1] + t * dy;
        const double dist = std::sqrt((screenX - px) * (screenX - px) + (screenY - py) * (screenY - py));
        if (dist < minDist) {
            minDist = dist;
            nearestId = line->id();
        }
    }

    return (minDist < tolerance) ? nearestId : -1;
}

int SketchVisualizer::findEntityAtScreenPos(int screenX, int screenY, double tolerance) const
{
    if (int ptId = findPointAtScreenPos(screenX, screenY, tolerance); ptId >= 0) return ptId;
    if (int lnId = findLineAtScreenPos(screenX, screenY, tolerance); lnId >= 0) return lnId;
    if (!m_sketch || !m_renderer || !m_renderer->GetActiveCamera()) return -1;
    const double lift = getSketchZ();
    double bestDist = tolerance;
    int bestId = -1;
    for (auto* circle : m_sketch->circles()) {
        if (!circle || !circle->center()) continue;
        const auto cW = sketchToWorld(m_sketch, circle->center()->x(), circle->center()->y(), lift);
        const auto rW = sketchToWorld(m_sketch, circle->center()->x() + circle->radius(), circle->center()->y(), lift);
        double dc[3], dr[3];
        m_renderer->SetWorldPoint(cW.x(), cW.y(), cW.z(), 1.0); m_renderer->WorldToDisplay(); m_renderer->GetDisplayPoint(dc);
        m_renderer->SetWorldPoint(rW.x(), rW.y(), rW.z(), 1.0); m_renderer->WorldToDisplay(); m_renderer->GetDisplayPoint(dr);
        const double radPx = std::hypot(dr[0] - dc[0], dr[1] - dc[1]);
        const double d = std::abs(std::hypot(screenX - dc[0], screenY - dc[1]) - radPx);
        if (d < bestDist) { bestDist = d; bestId = circle->id(); }
    }
    for (auto* arc : m_sketch->arcs()) {
        if (!arc || !arc->center()) continue;
        const auto cW = sketchToWorld(m_sketch, arc->center()->x(), arc->center()->y(), lift);
        const auto rW = sketchToWorld(m_sketch, arc->center()->x() + arc->radius(), arc->center()->y(), lift);
        double dc[3], dr[3];
        m_renderer->SetWorldPoint(cW.x(), cW.y(), cW.z(), 1.0); m_renderer->WorldToDisplay(); m_renderer->GetDisplayPoint(dc);
        m_renderer->SetWorldPoint(rW.x(), rW.y(), rW.z(), 1.0); m_renderer->WorldToDisplay(); m_renderer->GetDisplayPoint(dr);
        const double radPx = std::hypot(dr[0] - dc[0], dr[1] - dc[1]);
        const double d = std::abs(std::hypot(screenX - dc[0], screenY - dc[1]) - radPx);
        if (d < bestDist) { bestDist = d; bestId = arc->id(); }
    }
    return bestId;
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

    const double lift = getSketchZ();
    for (auto* point : openPoints) {
        // Create red sphere marker for open endpoint
        const auto p = sketchToWorld(m_sketch, point->x(), point->y(), lift);
        auto sphereSource = vtkSmartPointer<vtkSphereSource>::New();
        sphereSource->SetCenter(p.x(), p.y(), p.z());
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
    if (!m_renderer) return;
    hidePreview();

    const double lift = getSketchZ();
    const auto p1 = sketchToWorld(m_sketch, x1, y1, lift);
    const auto p2 = sketchToWorld(m_sketch, x2, y2, lift);

    auto lineSource = vtkSmartPointer<vtkLineSource>::New();
    lineSource->SetPoint1(p1.x(), p1.y(), p1.z());
    lineSource->SetPoint2(p2.x(), p2.y(), p2.z());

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
    if (!m_renderer) return;
    hidePreview();

    const double lift = getSketchZ();
    const int segments = 64;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    for (int i = 0; i <= segments; ++i) {
        double angle = 2.0 * M_PI * i / segments;
        insertSketchPoint(points, m_sketch, cx + radius * std::cos(angle), cy + radius * std::sin(angle), lift);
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
    if (!m_renderer) return;
    hidePreview();

    const double lift = getSketchZ();
    const int segments = 32;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    double angleSpan = endAngle - startAngle;
    if (angleSpan < 0) angleSpan += 2.0 * M_PI;

    for (int i = 0; i <= segments; ++i) {
        double t = static_cast<double>(i) / segments;
        double angle = startAngle + t * angleSpan;
        insertSketchPoint(points, m_sketch, cx + radius * std::cos(angle), cy + radius * std::sin(angle), lift);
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
    const auto p = sketchToWorld(m_sketch, point->x(), point->y(), getSketchZ());
    auto sphereSource = vtkSmartPointer<vtkSphereSource>::New();
    sphereSource->SetCenter(p.x(), p.y(), p.z());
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
    const double lift = getSketchZ();
    const auto p1 = sketchToWorld(m_sketch, line->startPoint()->x(), line->startPoint()->y(), lift);
    const auto p2 = sketchToWorld(m_sketch, line->endPoint()->x(), line->endPoint()->y(), lift);

    auto lineSource = vtkSmartPointer<vtkLineSource>::New();
    lineSource->SetPoint1(p1.x(), p1.y(), p1.z());
    lineSource->SetPoint2(p2.x(), p2.y(), p2.z());

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(lineSource->GetOutputPort());

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetLineWidth(m_lineWidth);

    return actor;
}

vtkSmartPointer<vtkActor> SketchVisualizer::createCircleActor(TubeCAD::Model::SketchCircle* circle)
{
    const double lift = getSketchZ();
    double cx = circle->center()->x();
    double cy = circle->center()->y();
    double radius = circle->radius();
    const int segments = 64;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    for (int i = 0; i <= segments; ++i) {
        double angle = 2.0 * M_PI * i / segments;
        insertSketchPoint(points, m_sketch, cx + radius * std::cos(angle), cy + radius * std::sin(angle), lift);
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
    const double lift = getSketchZ();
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
        insertSketchPoint(points, m_sketch, cx + radius * std::cos(angle), cy + radius * std::sin(angle), lift);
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
    const bool isSel = highlighted || (m_selectedEntityIds.find(entityId) != m_selectedEntityIds.end());
    double bg[3] = {0.95, 0.96, 0.97};
    if (m_renderer) m_renderer->GetBackground(bg);
    const bool darkBg = (0.299 * bg[0] + 0.587 * bg[1] + 0.114 * bg[2]) < 0.42;
    const int dof = m_sketch->degreesOfFreedom();
    double stateCol[3] = {darkBg ? 0.22 : m_normalColor[0], darkBg ? 0.72 : m_normalColor[1], darkBg ? 0.97 : m_normalColor[2]};
    if (dof < 0) { stateCol[0] = 0.94; stateCol[1] = 0.27; stateCol[2] = 0.27; }
    else if (dof == 0 && m_sketch->entityCount() > 0) {
        stateCol[0] = darkBg ? 0.93 : 0.06; stateCol[1] = darkBg ? 0.95 : 0.09; stateCol[2] = darkBg ? 0.98 : 0.16;
    }
    const double* color = isSel ? m_selectedColor : (hovered ? m_hoverColor : (entity->isConstruction() ? m_constructionColor : stateCol));
    actor->GetProperty()->SetColor(color[0], color[1], color[2]);
    const bool isCurve = (entity->type() != TubeCAD::Model::SketchEntityType::Point);
    if (isCurve) actor->GetProperty()->SetLineWidth(isSel ? 4.5f : (hovered ? 3.5f : static_cast<float>(m_lineWidth)));
    actor->GetProperty()->SetLineStipplePattern((entity->isConstruction() && isCurve) ? 0xAAAA : 0xFFFF);
    actor->SetVisibility((entity->isConstruction() && !m_constructionVisible) ? 0 : (m_visible ? 1 : 0));
}

void SketchVisualizer::render()
{
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->Render();
    }
}

double SketchVisualizer::getSketchZ() const
{
    return 0.05;  // Slight lift along sketch plane normal to prevent z-fighting
}

// === Constraint Visualization ===

void SketchVisualizer::setConstraintsVisible(bool visible)
{
    if (m_constraintsVisible == visible) return;
    m_constraintsVisible = visible;
    for (auto& actor : m_constraintActors) actor->SetVisibility(visible && m_visible ? 1 : 0);
    render();
}

void SketchVisualizer::updateConstraints()
{
    clearConstraintVisuals();
    if (!m_sketch || !m_constraintsVisible) return;
    // Screen-space SOLIDWORKS green relation badges are rendered by SketchFastAssistant overlay.
    render();
}

void SketchVisualizer::showHorizontalConstraint(double x, double y)
{
    if (!m_renderer) return;

    const double lift = getSketchZ() + 0.01;  // Slightly above sketch

    // Create horizontal line symbol "H" using lines
    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    double size = 5.0;  // Icon size in mm

    // "H" shape
    insertSketchPoint(points, m_sketch, x - size/2, y - size/2, lift);  // 0: left bottom
    insertSketchPoint(points, m_sketch, x - size/2, y + size/2, lift);  // 1: left top
    insertSketchPoint(points, m_sketch, x - size/2, y, lift);           // 2: left middle
    insertSketchPoint(points, m_sketch, x + size/2, y, lift);           // 3: right middle
    insertSketchPoint(points, m_sketch, x + size/2, y - size/2, lift);  // 4: right bottom
    insertSketchPoint(points, m_sketch, x + size/2, y + size/2, lift);  // 5: right top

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

    const double lift = getSketchZ() + 0.01;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    double size = 5.0;

    // "V" shape
    insertSketchPoint(points, m_sketch, x - size/2, y + size/2, lift);  // 0: left top
    insertSketchPoint(points, m_sketch, x, y - size/2, lift);           // 1: bottom center
    insertSketchPoint(points, m_sketch, x + size/2, y + size/2, lift);  // 2: right top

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

    const auto p = sketchToWorld(m_sketch, x, y, getSketchZ() + 0.01);

    // Small circle with cross
    auto sphereSource = vtkSmartPointer<vtkSphereSource>::New();
    sphereSource->SetCenter(p.x(), p.y(), p.z());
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

    const double lift = getSketchZ() + 0.01;

    // Draw "=" symbol at midpoint
    double mx = (x1 + x2) / 2;
    double my = (y1 + y2) / 2;

    auto points = vtkSmartPointer<vtkPoints>::New();
    auto lines = vtkSmartPointer<vtkCellArray>::New();

    double size = 4.0;
    double gap = 1.5;

    // Top line of "="
    insertSketchPoint(points, m_sketch, mx - size/2, my + gap/2, lift);
    insertSketchPoint(points, m_sketch, mx + size/2, my + gap/2, lift);

    // Bottom line of "="
    insertSketchPoint(points, m_sketch, mx - size/2, my - gap/2, lift);
    insertSketchPoint(points, m_sketch, mx + size/2, my - gap/2, lift);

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
    Q_UNUSED(distance);
    if (!m_renderer) return;

    const double lift = getSketchZ() + 0.01;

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
    insertSketchPoint(points, m_sketch, ox1, oy1, lift);  // 0
    insertSketchPoint(points, m_sketch, ox2, oy2, lift);  // 1

    // Extension lines
    insertSketchPoint(points, m_sketch, x1, y1, lift);    // 2
    insertSketchPoint(points, m_sketch, ox1, oy1, lift);  // 3
    insertSketchPoint(points, m_sketch, x2, y2, lift);    // 4
    insertSketchPoint(points, m_sketch, ox2, oy2, lift);  // 5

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

    insertSketchPoint(points, m_sketch, ax1, ay1, lift);  // 6
    insertSketchPoint(points, m_sketch, ax2, ay2, lift);  // 7

    // Right arrow (at point 1)
    double bx1 = ox2 - arrowLen * (ux * std::cos(arrowAngle) - uy * std::sin(arrowAngle));
    double by1 = oy2 - arrowLen * (ux * std::sin(arrowAngle) + uy * std::cos(arrowAngle));
    double bx2 = ox2 - arrowLen * (ux * std::cos(-arrowAngle) - uy * std::sin(-arrowAngle));
    double by2 = oy2 - arrowLen * (ux * std::sin(-arrowAngle) + uy * std::cos(-arrowAngle));

    insertSketchPoint(points, m_sketch, bx1, by1, lift);  // 8
    insertSketchPoint(points, m_sketch, bx2, by2, lift);  // 9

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

// === Dimension Visualization ===

void SketchVisualizer::updateDimensions()
{
    if (!m_sketch || !m_renderer) return;

    for (auto it = m_dimensionLineActors.begin(); it != m_dimensionLineActors.end(); ++it) {
        m_renderer->RemoveActor(it.value());
    }
    m_dimensionLineActors.clear();

    for (auto it = m_dimensionTextActors.begin(); it != m_dimensionTextActors.end(); ++it) {
        m_renderer->RemoveActor2D(it.value());
    }
    m_dimensionTextActors.clear();

    for (const auto& dim : m_sketch->dimensions()) {
        createDimensionActors(dim);
    }
    render();
}

void SketchVisualizer::createDimensionActors(const TubeCAD::Model::DimensionInfo& dim)
{
    if (!m_renderer || !m_sketch) return;
    const double lift = getSketchZ() + 0.02;
    const bool isSel = (dim.id == m_selectedDimensionId);
    const bool isHov = (!isSel && dim.id == m_hoveredDimensionId);
    auto built = TubeCAD::Viewer::buildSketchDimensionActors(
        m_sketch, m_renderer, dim, lift, m_visible, isSel, isHov);
    if (built.lineActor) {
        m_renderer->AddActor(built.lineActor);
        m_dimensionLineActors[dim.id] = built.lineActor;
    }
    if (built.textActor) {
        m_renderer->AddActor2D(built.textActor);
        m_dimensionTextActors[dim.id] = built.textActor;
    }
}

void SketchVisualizer::updateDimensionActor(int dimId)
{
    if (!m_sketch || !m_renderer) return;
    const TubeCAD::Model::DimensionInfo* dim = m_sketch->dimension(dimId);
    if (!dim) return;

    // Remove old actors
    if (m_dimensionLineActors.contains(dimId)) {
        m_renderer->RemoveActor(m_dimensionLineActors[dimId]);
        m_dimensionLineActors.remove(dimId);
    }
    if (m_dimensionTextActors.contains(dimId)) {
        m_renderer->RemoveActor2D(m_dimensionTextActors[dimId]);
        m_dimensionTextActors.remove(dimId);
    }

    // Recreate
    createDimensionActors(*dim);
    render();
}

int SketchVisualizer::findDimensionAtScreenPos(int screenX, int screenY, double tolerance) const
{
    if (!m_sketch) return -1;

    // Check each dimension text actor for hit
    for (auto it = m_dimensionTextActors.begin(); it != m_dimensionTextActors.end(); ++it) {
        int dimId = it.key();
        auto textActor = it.value();

        // Get text actor position
        double* pos = textActor->GetPosition();

        // Simple distance check (could be improved with actual text bounds)
        double dx = screenX - pos[0];
        double dy = screenY - pos[1];
        double dist = std::sqrt(dx * dx + dy * dy);

        if (dist < tolerance) {
            return dimId;
        }
    }

    return -1;
}

void SketchVisualizer::setDimensionSelected(int dimId, bool selected)
{
    const int prevSel = m_selectedDimensionId;
    if (selected) {
        m_selectedDimensionId = dimId;
    } else if (dimId < 0 || m_selectedDimensionId == dimId) {
        m_selectedDimensionId = -1;
    }
    if (prevSel >= 0 && prevSel != m_selectedDimensionId) updateDimensionActor(prevSel);
    if (dimId >= 0) updateDimensionActor(dimId);
    render();
}

void SketchVisualizer::setDimensionHovered(int dimId, bool hovered)
{
    const int prevHov = m_hoveredDimensionId;
    if (hovered) {
        m_hoveredDimensionId = dimId;
    } else if (dimId < 0 || m_hoveredDimensionId == dimId) {
        m_hoveredDimensionId = -1;
    }
    if (prevHov >= 0 && prevHov != m_hoveredDimensionId) updateDimensionActor(prevHov);
    if (dimId >= 0) updateDimensionActor(dimId);
    render();
}

#endif // TUBECAD_NEW_MODEL
