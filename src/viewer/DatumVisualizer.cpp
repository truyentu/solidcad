/**
 * @file DatumVisualizer.cpp
 * @brief Implementation of VTK visualization for datum geometry
 */

#include "DatumVisualizer.h"
#include "../core/datum/DatumManager.h"

// VTK
#include <vtkPlaneSource.h>
#include <vtkLineSource.h>
#include <vtkSphereSource.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkTransform.h>
#include <vtkTransformPolyDataFilter.h>
#include <vtkConeSource.h>
#include <vtkAppendPolyData.h>

#include <QDebug>
#include <cmath>

DatumVisualizer::DatumVisualizer(vtkRenderer* renderer, QObject* parent)
    : QObject(parent)
    , m_renderer(renderer)
{
}

DatumVisualizer::~DatumVisualizer()
{
    clearAll();
}

void DatumVisualizer::setDatumManager(DatumManager* manager)
{
    // Disconnect from old manager
    if (m_datumManager) {
        disconnect(m_datumManager, nullptr, this, nullptr);
        clearAll();
    }

    m_datumManager = manager;

    if (m_datumManager) {
        // Connect signals
        connect(m_datumManager, &DatumManager::planeCreated,
                this, &DatumVisualizer::onPlaneCreated);
        connect(m_datumManager, &DatumManager::planeRemoved,
                this, &DatumVisualizer::onPlaneRemoved);
        connect(m_datumManager, &DatumManager::planeModified,
                this, &DatumVisualizer::onPlaneModified);
        connect(m_datumManager, &DatumManager::axisCreated,
                this, &DatumVisualizer::onAxisCreated);
        connect(m_datumManager, &DatumManager::axisRemoved,
                this, &DatumVisualizer::onAxisRemoved);
        connect(m_datumManager, &DatumManager::axisModified,
                this, &DatumVisualizer::onAxisModified);

        // Initial update
        updateAll();
    }
}

// === Update ===

void DatumVisualizer::updatePlane(int id)
{
    if (!m_datumManager || !m_renderer) return;

    const DatumPlane* plane = m_datumManager->getPlane(id);
    if (!plane) {
        removePlaneActor(id);
        return;
    }

    // Remove old actor if exists
    removePlaneActor(id);

    // Create new actor
    auto actor = createPlaneActor(*plane);
    if (actor) {
        m_planeActors[id] = actor;
        m_renderer->AddActor(actor);
        applyPlaneVisualState(id, id == m_highlightedPlaneId);
    }
}

void DatumVisualizer::updateAxis(int id)
{
    if (!m_datumManager || !m_renderer) return;

    const DatumAxis* axis = m_datumManager->getAxis(id);
    if (!axis) {
        removeAxisActor(id);
        return;
    }

    // Remove old actor if exists
    removeAxisActor(id);

    // Create new actor
    auto actor = createAxisActor(*axis);
    if (actor) {
        m_axisActors[id] = actor;
        m_renderer->AddActor(actor);
    }
}

void DatumVisualizer::updateAll()
{
    if (!m_datumManager) return;

    // Update all planes
    for (const auto& plane : m_datumManager->planes()) {
        updatePlane(plane.id);
    }

    // Update all axes
    for (const auto& axis : m_datumManager->axes()) {
        updateAxis(axis.id);
    }

    render();
}

void DatumVisualizer::clearAll()
{
    if (!m_renderer) return;

    // Remove all plane actors
    for (auto it = m_planeActors.begin(); it != m_planeActors.end(); ++it) {
        m_renderer->RemoveActor(it.value());
    }
    m_planeActors.clear();

    // Remove all axis actors
    for (auto it = m_axisActors.begin(); it != m_axisActors.end(); ++it) {
        m_renderer->RemoveActor(it.value());
    }
    m_axisActors.clear();

    m_highlightedPlaneId = -1;
    m_highlightedAxisId = -1;
}

// === Visibility ===

void DatumVisualizer::setPlaneVisible(int id, bool visible)
{
    if (m_planeActors.contains(id)) {
        m_planeActors[id]->SetVisibility(visible ? 1 : 0);
        render();
    }
}

void DatumVisualizer::setAxisVisible(int id, bool visible)
{
    if (m_axisActors.contains(id)) {
        m_axisActors[id]->SetVisibility(visible ? 1 : 0);
        render();
    }
}

void DatumVisualizer::showAllPlanes()
{
    for (auto actor : m_planeActors) {
        actor->SetVisibility(1);
    }
    render();
}

void DatumVisualizer::hideAllPlanes()
{
    for (auto actor : m_planeActors) {
        actor->SetVisibility(0);
    }
    render();
}

void DatumVisualizer::showAllAxes()
{
    for (auto actor : m_axisActors) {
        actor->SetVisibility(1);
    }
    render();
}

void DatumVisualizer::hideAllAxes()
{
    for (auto actor : m_axisActors) {
        actor->SetVisibility(0);
    }
    render();
}

// === Highlight ===

void DatumVisualizer::highlightPlane(int id)
{
    // Clear previous highlight
    if (m_highlightedPlaneId >= 0 && m_highlightedPlaneId != id) {
        applyPlaneVisualState(m_highlightedPlaneId, false);
    }

    m_highlightedPlaneId = id;

    if (id >= 0) {
        applyPlaneVisualState(id, true);
    }

    render();
}

void DatumVisualizer::highlightAxis(int id)
{
    // Clear previous
    if (m_highlightedAxisId >= 0 && m_axisActors.contains(m_highlightedAxisId)) {
        auto actor = m_axisActors[m_highlightedAxisId];
        actor->GetProperty()->SetLineWidth(2.0);
    }

    m_highlightedAxisId = id;

    if (id >= 0 && m_axisActors.contains(id)) {
        auto actor = m_axisActors[id];
        actor->GetProperty()->SetLineWidth(4.0);
    }

    render();
}

void DatumVisualizer::clearHighlight()
{
    highlightPlane(-1);
    highlightAxis(-1);
}

// === Picking ===

int DatumVisualizer::findPlaneByActor(vtkActor* actor) const
{
    for (auto it = m_planeActors.begin(); it != m_planeActors.end(); ++it) {
        if (it.value().Get() == actor) {
            return it.key();
        }
    }
    return -1;
}

int DatumVisualizer::findAxisByActor(vtkActor* actor) const
{
    for (auto it = m_axisActors.begin(); it != m_axisActors.end(); ++it) {
        if (it.value().Get() == actor) {
            return it.key();
        }
    }
    return -1;
}

bool DatumVisualizer::isResizeHandle(vtkActor* actor, int& outPlaneId, int& outHandleIndex) const
{
    for (const auto& handle : m_resizeHandles) {
        if (handle.actor.Get() == actor) {
            outPlaneId = handle.planeId;
            outHandleIndex = handle.handleIndex;
            return true;
        }
    }
    return false;
}

// === Resize Handles ===

void DatumVisualizer::showResizeHandles(int planeId)
{
    // Remove existing handles
    if (m_resizeHandlesPlaneId >= 0) {
        removeResizeHandles();
    }

    createResizeHandles(planeId);
    m_resizeHandlesPlaneId = planeId;
    render();
}

void DatumVisualizer::hideResizeHandles()
{
    removeResizeHandles();
    m_resizeHandlesPlaneId = -1;
    render();
}

void DatumVisualizer::createResizeHandles(int planeId)
{
    if (!m_datumManager || !m_renderer) return;

    const DatumPlane* plane = m_datumManager->getPlane(planeId);
    if (!plane) return;

    // Get plane geometry
    gp_Pnt center = plane->plane.Location();
    gp_Dir normal = plane->plane.Axis().Direction();
    double size = plane->displaySize;

    // Create local coordinate system on the plane
    // Find two perpendicular directions on the plane
    gp_Dir xDir, yDir;
    if (std::abs(normal.Z()) < 0.99) {
        // Cross with Z to get X direction on plane
        gp_Vec crossVec = gp_Vec(0, 0, 1).Crossed(gp_Vec(normal));
        xDir = gp_Dir(crossVec);
    } else {
        // Normal is nearly Z, use X axis
        xDir = gp_Dir(1, 0, 0);
    }
    yDir = gp_Dir(gp_Vec(normal).Crossed(gp_Vec(xDir)));

    // Arrow parameters
    double arrowLength = size * 0.15;  // 15% of plane size
    double arrowRadius = size * 0.02;   // 2% of plane size
    double edgeOffset = size * 0.5;    // At edge of plane

    // Create 4 arrows: +X, -X, +Y, -Y
    struct HandleInfo {
        gp_Dir direction;
        gp_Pnt position;
    };

    std::vector<HandleInfo> handleInfos = {
        { xDir, gp_Pnt(center.X() + xDir.X() * edgeOffset,
                       center.Y() + xDir.Y() * edgeOffset,
                       center.Z() + xDir.Z() * edgeOffset) },  // +X
        { gp_Dir(-xDir.X(), -xDir.Y(), -xDir.Z()),
          gp_Pnt(center.X() - xDir.X() * edgeOffset,
                 center.Y() - xDir.Y() * edgeOffset,
                 center.Z() - xDir.Z() * edgeOffset) },  // -X
        { yDir, gp_Pnt(center.X() + yDir.X() * edgeOffset,
                       center.Y() + yDir.Y() * edgeOffset,
                       center.Z() + yDir.Z() * edgeOffset) },  // +Y
        { gp_Dir(-yDir.X(), -yDir.Y(), -yDir.Z()),
          gp_Pnt(center.X() - yDir.X() * edgeOffset,
                 center.Y() - yDir.Y() * edgeOffset,
                 center.Z() - yDir.Z() * edgeOffset) }   // -Y
    };

    for (int i = 0; i < 4; ++i) {
        const auto& info = handleInfos[i];

        // Create cone (arrow head) pointing outward
        auto cone = vtkSmartPointer<vtkConeSource>::New();
        cone->SetHeight(arrowLength);
        cone->SetRadius(arrowRadius);
        cone->SetResolution(12);
        cone->SetCenter(0, 0, 0);
        cone->Update();

        // Transform to position and orientation
        auto transform = vtkSmartPointer<vtkTransform>::New();
        transform->PostMultiply();

        // Rotate cone to point in handle direction
        // Default cone points in +X direction
        double dx = info.direction.X();
        double dy = info.direction.Y();
        double dz = info.direction.Z();

        // Calculate rotation from +X to target direction
        double angleY = -std::atan2(dz, std::sqrt(dx*dx + dy*dy)) * 180.0 / M_PI;
        double angleZ = std::atan2(dy, dx) * 180.0 / M_PI;

        transform->RotateY(angleY);
        transform->RotateZ(angleZ);

        // Move arrow tip to edge, cone center offset by half height
        double tipOffset = arrowLength * 0.5;
        transform->Translate(
            info.position.X() + info.direction.X() * tipOffset,
            info.position.Y() + info.direction.Y() * tipOffset,
            info.position.Z() + info.direction.Z() * tipOffset
        );

        auto transformFilter = vtkSmartPointer<vtkTransformPolyDataFilter>::New();
        transformFilter->SetInputConnection(cone->GetOutputPort());
        transformFilter->SetTransform(transform);
        transformFilter->Update();

        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputConnection(transformFilter->GetOutputPort());

        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper);

        // Yellow-orange color for handles
        actor->GetProperty()->SetColor(1.0, 0.7, 0.0);
        actor->GetProperty()->SetAmbient(0.3);
        actor->GetProperty()->SetDiffuse(0.7);
        actor->GetProperty()->SetSpecular(0.3);

        m_renderer->AddActor(actor);

        ResizeHandle handle;
        handle.actor = actor;
        handle.planeId = planeId;
        handle.handleIndex = i;
        m_resizeHandles.push_back(handle);
    }
}

void DatumVisualizer::removeResizeHandles()
{
    for (auto& handle : m_resizeHandles) {
        if (m_renderer && handle.actor) {
            m_renderer->RemoveActor(handle.actor);
        }
    }
    m_resizeHandles.clear();
}

// === Private Slots ===

void DatumVisualizer::onPlaneCreated(int id)
{
    updatePlane(id);
    render();
}

void DatumVisualizer::onPlaneRemoved(int id)
{
    removePlaneActor(id);
    if (m_highlightedPlaneId == id) {
        m_highlightedPlaneId = -1;
    }
    render();
}

void DatumVisualizer::onPlaneModified(int id)
{
    // Rebuild the plane actor to reflect changes (size, visibility, etc.)
    updatePlane(id);
    render();
}

void DatumVisualizer::onAxisCreated(int id)
{
    updateAxis(id);
    render();
}

void DatumVisualizer::onAxisRemoved(int id)
{
    removeAxisActor(id);
    if (m_highlightedAxisId == id) {
        m_highlightedAxisId = -1;
    }
    render();
}

void DatumVisualizer::onAxisModified(int id)
{
    if (m_datumManager) {
        const DatumAxis* axis = m_datumManager->getAxis(id);
        if (axis && m_axisActors.contains(id)) {
            m_axisActors[id]->SetVisibility(axis->isVisible ? 1 : 0);
            render();
        }
    }
}

// === Private Methods ===

vtkSmartPointer<vtkActor> DatumVisualizer::createPlaneActor(const DatumPlane& plane)
{
    // Get plane geometry
    gp_Pnt center = plane.plane.Location();
    gp_Dir normal = plane.plane.Axis().Direction();

    // Create a plane source
    auto planeSource = vtkSmartPointer<vtkPlaneSource>::New();

    double size = plane.displaySize;
    planeSource->SetOrigin(-size/2, -size/2, 0);
    planeSource->SetPoint1(size/2, -size/2, 0);
    planeSource->SetPoint2(-size/2, size/2, 0);
    planeSource->SetResolution(1, 1);
    planeSource->Update();

    // Transform to correct position and orientation
    auto transform = vtkSmartPointer<vtkTransform>::New();
    transform->PostMultiply();

    // Calculate rotation to align Z axis with plane normal
    double nx = normal.X();
    double ny = normal.Y();
    double nz = normal.Z();

    // Compute rotation angles
    // We need to rotate the XY plane (normal = Z) to match the target normal
    if (std::abs(nz - 1.0) > 1e-6) {  // Not already Z axis
        if (std::abs(nz + 1.0) > 1e-6) {  // Not -Z axis
            // General case: rotate around cross product of Z and normal
            double crossX = -ny;
            double crossY = nx;
            double crossMag = std::sqrt(crossX*crossX + crossY*crossY);
            if (crossMag > 1e-9) {
                double angle = std::acos(nz) * 180.0 / M_PI;
                transform->RotateWXYZ(angle, crossX/crossMag, crossY/crossMag, 0);
            }
        } else {
            // Normal is -Z, flip 180 around X
            transform->RotateX(180);
        }
    }

    // Translate to center position
    transform->Translate(center.X(), center.Y(), center.Z());

    auto transformFilter = vtkSmartPointer<vtkTransformPolyDataFilter>::New();
    transformFilter->SetInputConnection(planeSource->GetOutputPort());
    transformFilter->SetTransform(transform);
    transformFilter->Update();

    // Create mapper and actor
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(transformFilter->GetOutputPort());

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);

    // Set appearance for front face
    vtkProperty* prop = actor->GetProperty();
    prop->SetColor(plane.colorR, plane.colorG, plane.colorB);
    prop->SetOpacity(plane.opacity);
    prop->SetRepresentationToSurface();
    prop->SetEdgeVisibility(1);
    prop->SetEdgeColor(plane.colorR * 0.7, plane.colorG * 0.7, plane.colorB * 0.7);
    prop->SetLineWidth(1.5);
    prop->LightingOff();  // No shading for consistent appearance

    // Enable double-sided rendering for transparency from both sides
    prop->SetBackfaceCulling(0);  // Don't cull backfaces
    prop->SetFrontfaceCulling(0); // Don't cull frontfaces

    // Set backface property with same opacity for transparency from back
    auto backProp = vtkSmartPointer<vtkProperty>::New();
    backProp->SetColor(plane.colorR, plane.colorG, plane.colorB);
    backProp->SetOpacity(plane.opacity);
    backProp->SetEdgeVisibility(1);
    backProp->SetEdgeColor(plane.colorR * 0.7, plane.colorG * 0.7, plane.colorB * 0.7);
    backProp->SetLineWidth(1.5);
    backProp->LightingOff();
    actor->SetBackfaceProperty(backProp);

    // Ensure proper transparency rendering
    actor->SetForceOpaque(false);  // Allow transparency sorting

    actor->SetVisibility(plane.isVisible ? 1 : 0);

    return actor;
}

vtkSmartPointer<vtkActor> DatumVisualizer::createAxisActor(const DatumAxis& axis)
{
    gp_Pnt p1 = axis.point1;
    gp_Pnt p2 = axis.point2;

    // Extend the line
    gp_Vec v(p1, p2);
    double len = v.Magnitude();
    if (len < 1e-9) return nullptr;

    v.Normalize();
    double halfLen = axis.displayLength / 2.0;
    gp_Pnt mid((p1.X() + p2.X()) / 2, (p1.Y() + p2.Y()) / 2, (p1.Z() + p2.Z()) / 2);

    gp_Pnt start(mid.X() - v.X() * halfLen, mid.Y() - v.Y() * halfLen, mid.Z() - v.Z() * halfLen);
    gp_Pnt end(mid.X() + v.X() * halfLen, mid.Y() + v.Y() * halfLen, mid.Z() + v.Z() * halfLen);

    // Create line
    auto lineSource = vtkSmartPointer<vtkLineSource>::New();
    lineSource->SetPoint1(start.X(), start.Y(), start.Z());
    lineSource->SetPoint2(end.X(), end.Y(), end.Z());
    lineSource->Update();

    // Create mapper and actor
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(lineSource->GetOutputPort());

    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);

    // Set appearance
    vtkProperty* prop = actor->GetProperty();
    prop->SetColor(axis.colorR, axis.colorG, axis.colorB);
    prop->SetLineWidth(2.0);
    prop->SetOpacity(1.0);

    actor->SetVisibility(axis.isVisible ? 1 : 0);

    return actor;
}

void DatumVisualizer::removePlaneActor(int id)
{
    if (m_planeActors.contains(id)) {
        if (m_renderer) {
            m_renderer->RemoveActor(m_planeActors[id]);
        }
        m_planeActors.remove(id);
    }
}

void DatumVisualizer::removeAxisActor(int id)
{
    if (m_axisActors.contains(id)) {
        if (m_renderer) {
            m_renderer->RemoveActor(m_axisActors[id]);
        }
        m_axisActors.remove(id);
    }
}

void DatumVisualizer::applyPlaneVisualState(int id, bool highlighted)
{
    if (!m_planeActors.contains(id) || !m_datumManager) return;

    const DatumPlane* plane = m_datumManager->getPlane(id);
    if (!plane) return;

    auto actor = m_planeActors[id];
    vtkProperty* prop = actor->GetProperty();
    vtkProperty* backProp = actor->GetBackfaceProperty();

    double opacity, r, g, b, edgeR, edgeG, edgeB, lineWidth;

    if (highlighted) {
        // Brighter color for highlight, keep very transparent
        r = std::min(plane->colorR * 1.3, 1.0);
        g = std::min(plane->colorG * 1.3, 1.0);
        b = std::min(plane->colorB * 1.3, 1.0);
        opacity = std::min(plane->opacity + 0.05, 0.3);  // Max 0.3 to keep very transparent
        lineWidth = 3.0;
        edgeR = 1.0; edgeG = 0.8; edgeB = 0.0;  // Yellow edge
    } else {
        // Normal appearance - very transparent
        r = plane->colorR;
        g = plane->colorG;
        b = plane->colorB;
        opacity = plane->opacity;
        lineWidth = 1.5;
        edgeR = plane->colorR * 0.7;
        edgeG = plane->colorG * 0.7;
        edgeB = plane->colorB * 0.7;
    }

    // Apply to front face
    prop->SetColor(r, g, b);
    prop->SetOpacity(opacity);
    prop->SetLineWidth(lineWidth);
    prop->SetEdgeColor(edgeR, edgeG, edgeB);

    // Apply same settings to back face
    if (backProp) {
        backProp->SetColor(r, g, b);
        backProp->SetOpacity(opacity);
        backProp->SetLineWidth(lineWidth);
        backProp->SetEdgeColor(edgeR, edgeG, edgeB);
    }
}

void DatumVisualizer::render()
{
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->Render();
    }
}

// === Preview ===

void DatumVisualizer::showPreviewPlane(double x1, double y1, double z1,
                                        double x2, double y2, double z2,
                                        double x3, double y3, double z3)
{
    if (!m_renderer) return;

    // Remove existing preview
    hidePreviewPlane();

    // Calculate plane from 3 points
    // Vector v1 = p2 - p1
    double v1x = x2 - x1, v1y = y2 - y1, v1z = z2 - z1;
    // Vector v2 = p3 - p1
    double v2x = x3 - x1, v2y = y3 - y1, v2z = z3 - z1;

    // Normal = v1 x v2
    double nx = v1y * v2z - v1z * v2y;
    double ny = v1z * v2x - v1x * v2z;
    double nz = v1x * v2y - v1y * v2x;
    double nMag = std::sqrt(nx*nx + ny*ny + nz*nz);

    if (nMag < 1e-9) {
        // Collinear points, cannot create plane
        return;
    }

    nx /= nMag;
    ny /= nMag;
    nz /= nMag;

    // Center of the plane (centroid of 3 points)
    double cx = (x1 + x2 + x3) / 3.0;
    double cy = (y1 + y2 + y3) / 3.0;
    double cz = (z1 + z2 + z3) / 3.0;

    // Create plane source
    auto planeSource = vtkSmartPointer<vtkPlaneSource>::New();
    double size = m_defaultPlaneSize;
    planeSource->SetOrigin(-size/2, -size/2, 0);
    planeSource->SetPoint1(size/2, -size/2, 0);
    planeSource->SetPoint2(-size/2, size/2, 0);
    planeSource->SetResolution(1, 1);
    planeSource->Update();

    // Transform to position
    auto transform = vtkSmartPointer<vtkTransform>::New();
    transform->PostMultiply();

    // Rotate to match normal
    if (std::abs(nz - 1.0) > 1e-6) {
        if (std::abs(nz + 1.0) > 1e-6) {
            double crossX = -ny;
            double crossY = nx;
            double crossMag = std::sqrt(crossX*crossX + crossY*crossY);
            if (crossMag > 1e-9) {
                double angle = std::acos(nz) * 180.0 / M_PI;
                transform->RotateWXYZ(angle, crossX/crossMag, crossY/crossMag, 0);
            }
        } else {
            transform->RotateX(180);
        }
    }

    transform->Translate(cx, cy, cz);

    auto transformFilter = vtkSmartPointer<vtkTransformPolyDataFilter>::New();
    transformFilter->SetInputConnection(planeSource->GetOutputPort());
    transformFilter->SetTransform(transform);
    transformFilter->Update();

    // Create actor
    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(transformFilter->GetOutputPort());

    m_previewActor = vtkSmartPointer<vtkActor>::New();
    m_previewActor->SetMapper(mapper);

    // Preview appearance - dashed, very transparent, yellow/orange
    vtkProperty* prop = m_previewActor->GetProperty();
    prop->SetColor(1.0, 0.8, 0.2);  // Yellow-orange
    prop->SetOpacity(0.4);
    prop->SetRepresentationToSurface();
    prop->SetEdgeVisibility(1);
    prop->SetEdgeColor(1.0, 0.5, 0.0);  // Orange edge
    prop->SetLineWidth(2.0);
    prop->LightingOff();

    m_renderer->AddActor(m_previewActor);
    render();
}

void DatumVisualizer::hidePreviewPlane()
{
    if (m_previewActor && m_renderer) {
        m_renderer->RemoveActor(m_previewActor);
        m_previewActor = nullptr;
        render();
    }
}

bool DatumVisualizer::isPreviewVisible() const
{
    return m_previewActor != nullptr;
}

// === Picked Points Visualization ===

void DatumVisualizer::showPickedPoints(const std::vector<std::array<double, 3>>& points)
{
    if (!m_renderer) return;

    // Remove old picked point actors
    hidePickedPoints();

    // Create sphere actors for each point
    for (size_t i = 0; i < points.size(); ++i) {
        const auto& pt = points[i];

        auto sphereSource = vtkSmartPointer<vtkSphereSource>::New();
        sphereSource->SetCenter(pt[0], pt[1], pt[2]);
        sphereSource->SetRadius(m_pickedPointRadius);
        sphereSource->SetPhiResolution(16);
        sphereSource->SetThetaResolution(16);
        sphereSource->Update();

        auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
        mapper->SetInputConnection(sphereSource->GetOutputPort());

        auto actor = vtkSmartPointer<vtkActor>::New();
        actor->SetMapper(mapper);

        // Color: first point green, subsequent points yellow, last point red
        vtkProperty* prop = actor->GetProperty();
        if (i == 0) {
            prop->SetColor(0.2, 0.9, 0.2);  // Green for first point
        } else if (i == points.size() - 1 && points.size() > 1) {
            prop->SetColor(0.9, 0.3, 0.2);  // Red for last point
        } else {
            prop->SetColor(0.9, 0.9, 0.2);  // Yellow for middle points
        }
        prop->SetOpacity(0.9);

        m_renderer->AddActor(actor);
        m_pickedPointActors.push_back(actor);
    }

    render();
}

void DatumVisualizer::updatePickedPoint(int index, double x, double y, double z)
{
    if (index < 0 || index >= static_cast<int>(m_pickedPointActors.size())) return;
    if (!m_renderer) return;

    auto actor = m_pickedPointActors[index];
    if (!actor) return;

    // Remove old actor
    m_renderer->RemoveActor(actor);

    // Create new sphere at updated position
    auto sphereSource = vtkSmartPointer<vtkSphereSource>::New();
    sphereSource->SetCenter(x, y, z);
    sphereSource->SetRadius(m_pickedPointRadius);
    sphereSource->SetPhiResolution(16);
    sphereSource->SetThetaResolution(16);
    sphereSource->Update();

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(sphereSource->GetOutputPort());

    auto newActor = vtkSmartPointer<vtkActor>::New();
    newActor->SetMapper(mapper);

    // Preserve color
    vtkProperty* prop = newActor->GetProperty();
    size_t numPoints = m_pickedPointActors.size();
    if (index == 0) {
        prop->SetColor(0.2, 0.9, 0.2);  // Green
    } else if (index == static_cast<int>(numPoints) - 1 && numPoints > 1) {
        prop->SetColor(0.9, 0.3, 0.2);  // Red
    } else {
        prop->SetColor(0.9, 0.9, 0.2);  // Yellow
    }
    prop->SetOpacity(0.9);

    m_renderer->AddActor(newActor);
    m_pickedPointActors[index] = newActor;

    render();
}

void DatumVisualizer::hidePickedPoints()
{
    if (!m_renderer) return;

    for (auto& actor : m_pickedPointActors) {
        if (actor) {
            m_renderer->RemoveActor(actor);
        }
    }
    m_pickedPointActors.clear();

    render();
}

int DatumVisualizer::findPickedPointByActor(vtkActor* actor) const
{
    if (!actor) return -1;

    for (size_t i = 0; i < m_pickedPointActors.size(); ++i) {
        if (m_pickedPointActors[i].GetPointer() == actor) {
            return static_cast<int>(i);
        }
    }

    return -1;
}

int DatumVisualizer::findPickedPointAtScreenPos(int screenX, int screenY, double tolerance) const
{
    if (!m_renderer || m_pickedPointActors.empty()) return -1;

    int bestIndex = -1;
    double bestDistSq = tolerance * tolerance;

    for (size_t i = 0; i < m_pickedPointActors.size(); ++i) {
        vtkActor* actor = m_pickedPointActors[i].GetPointer();
        if (!actor) continue;

        // Get the center of the sphere (world coordinates)
        double* bounds = actor->GetBounds();
        double centerX = (bounds[0] + bounds[1]) / 2.0;
        double centerY = (bounds[2] + bounds[3]) / 2.0;
        double centerZ = (bounds[4] + bounds[5]) / 2.0;

        // Convert world to display coordinates
        m_renderer->SetWorldPoint(centerX, centerY, centerZ, 1.0);
        m_renderer->WorldToDisplay();
        double* displayPos = m_renderer->GetDisplayPoint();

        // Calculate screen distance
        double dx = displayPos[0] - screenX;
        double dy = displayPos[1] - screenY;
        double distSq = dx * dx + dy * dy;

        if (distSq < bestDistSq) {
            bestDistSq = distSq;
            bestIndex = static_cast<int>(i);
        }
    }

    return bestIndex;
}

bool DatumVisualizer::getPickedPointPosition(int index, double& x, double& y, double& z) const
{
    if (index < 0 || index >= static_cast<int>(m_pickedPointActors.size())) return false;

    vtkActor* actor = m_pickedPointActors[index].GetPointer();
    if (!actor) return false;

    // Get the center of the sphere (from bounds)
    double* bounds = actor->GetBounds();
    x = (bounds[0] + bounds[1]) / 2.0;
    y = (bounds[2] + bounds[3]) / 2.0;
    z = (bounds[4] + bounds[5]) / 2.0;

    return true;
}
