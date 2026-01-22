/**
 * @file SketchInteractorStyle.cpp
 * @brief VTK interactor style for 2D sketch editing
 */

#include "SketchInteractorStyle.h"

#ifdef TUBECAD_NEW_MODEL

#include "SketchVisualizer.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>

#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkObjectFactory.h>
#include <vtkCamera.h>
#include <vtkCoordinate.h>

#include <cmath>

vtkStandardNewMacro(SketchInteractorStyle);

SketchInteractorStyle::SketchInteractorStyle()
{
}

SketchInteractorStyle::~SketchInteractorStyle()
{
}

void SketchInteractorStyle::SetSketch(TubeCAD::Model::Sketch* sketch)
{
    CancelOperation();
    m_sketch = sketch;
    m_selectedEntityId = -1;
}

void SketchInteractorStyle::SetVisualizer(SketchVisualizer* visualizer)
{
    m_visualizer = visualizer;
}

void SketchInteractorStyle::SetTool(SketchTool tool)
{
    if (m_tool != tool) {
        CancelOperation();
        m_tool = tool;
        emit toolChanged(tool);
    }
}

void SketchInteractorStyle::CancelOperation()
{
    if (m_isDrawing) {
        m_isDrawing = false;
        m_drawStep = 0;
        m_lastPoint = nullptr;

        if (m_visualizer) {
            m_visualizer->hidePreview();
        }

        emit drawingEnded();
    }
}

bool SketchInteractorStyle::HasPendingOperation() const
{
    return m_isDrawing && m_drawStep > 0;
}

void SketchInteractorStyle::CompleteOperation()
{
    CancelOperation();
}

void SketchInteractorStyle::OnLeftButtonDown()
{
    if (!m_sketch) {
        vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
        return;
    }

    int* pos = this->GetInteractor()->GetEventPosition();
    double sketchX, sketchY;

    if (!screenToSketch(pos[0], pos[1], sketchX, sketchY)) {
        vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
        return;
    }

    // Apply snapping
    if (m_gridSnapEnabled) {
        applyGridSnap(sketchX, sketchY);
    }

    // Check for point snap
    TubeCAD::Model::SketchPoint* snapPoint = nullptr;
    if (m_pointSnapEnabled) {
        snapPoint = tryPointSnap(sketchX, sketchY);
        if (snapPoint) {
            sketchX = snapPoint->x();
            sketchY = snapPoint->y();
        }
    }

    // Handle based on tool
    switch (m_tool) {
    case SketchTool::None:
        handleSelectionClick(pos[0], pos[1]);
        break;

    case SketchTool::Line:
        handleLineClick(sketchX, sketchY);
        break;

    case SketchTool::Circle:
        handleCircleClick(sketchX, sketchY);
        break;

    case SketchTool::Arc:
        handleArcClick(sketchX, sketchY);
        break;

    case SketchTool::Rectangle:
        handleRectangleClick(sketchX, sketchY);
        break;

    case SketchTool::Trim:
        handleTrimClick(sketchX, sketchY);
        break;

    case SketchTool::Offset:
        handleOffsetClick(sketchX, sketchY);
        break;
    }
}

void SketchInteractorStyle::OnLeftButtonUp()
{
    if (m_isDragging) {
        m_isDragging = false;
        m_dragPoint = nullptr;

        if (m_sketch) {
            m_sketch->solve();
        }

        if (m_visualizer) {
            m_visualizer->updateAll();
        }

        emit sketchModified();
    } else {
        vtkInteractorStyleTrackballCamera::OnLeftButtonUp();
    }
}

void SketchInteractorStyle::OnRightButtonDown()
{
    // Right-click completes or cancels current operation
    if (m_isDrawing) {
        // For line tool, finish chain
        if (m_tool == SketchTool::Line && m_drawStep > 0) {
            CancelOperation();
        } else {
            CancelOperation();
        }
    } else {
        // Context menu or deselect
        m_selectedEntityId = -1;
        if (m_visualizer) {
            m_visualizer->clearHighlight();
        }
        emit entitySelected(-1);
    }
}

void SketchInteractorStyle::OnMouseMove()
{
    if (!m_sketch) {
        vtkInteractorStyleTrackballCamera::OnMouseMove();
        return;
    }

    int* pos = this->GetInteractor()->GetEventPosition();
    double sketchX, sketchY;

    if (!screenToSketch(pos[0], pos[1], sketchX, sketchY)) {
        vtkInteractorStyleTrackballCamera::OnMouseMove();
        return;
    }

    // Apply snapping
    if (m_gridSnapEnabled) {
        applyGridSnap(sketchX, sketchY);
    }

    // Point snap for visual feedback
    if (m_pointSnapEnabled) {
        auto* snapPoint = tryPointSnap(sketchX, sketchY);
        if (snapPoint) {
            sketchX = snapPoint->x();
            sketchY = snapPoint->y();
        }
    }

    // Handle dragging
    if (m_isDragging && m_dragPoint) {
        m_dragPoint->setPosition(sketchX, sketchY);

        if (m_visualizer) {
            m_visualizer->updateAll();
        }
        return;
    }

    // Update preview during drawing
    if (m_isDrawing && m_visualizer) {
        updatePreview(sketchX, sketchY);
    }

    // Hover highlight
    if (m_tool == SketchTool::None && m_visualizer) {
        int hoverEntity = m_visualizer->findPointAtScreenPos(pos[0], pos[1], m_pointSnapTolerance);
        m_visualizer->setHoverEntity(hoverEntity);
    }

    vtkInteractorStyleTrackballCamera::OnMouseMove();
}

void SketchInteractorStyle::OnKeyPress()
{
    std::string key = this->GetInteractor()->GetKeySym();

    if (key == "Escape") {
        CancelOperation();
    } else if (key == "Return" || key == "KP_Enter") {
        CompleteOperation();
    }

    vtkInteractorStyleTrackballCamera::OnKeyPress();
}

bool SketchInteractorStyle::screenToSketch(int screenX, int screenY, double& sketchX, double& sketchY)
{
    auto* renderer = this->GetDefaultRenderer();
    if (!renderer) return false;

    // Convert screen to world coordinates
    // For now, assume sketch is on Z=0 plane
    double displayPos[3] = { static_cast<double>(screenX), static_cast<double>(screenY), 0 };

    renderer->SetDisplayPoint(displayPos);
    renderer->DisplayToWorld();

    double* worldPos = renderer->GetWorldPoint();
    if (worldPos[3] == 0.0) return false;

    // Get camera direction to compute intersection with Z=0 plane
    auto* camera = renderer->GetActiveCamera();
    if (!camera) return false;

    double* cameraPos = camera->GetPosition();
    double* focalPoint = camera->GetFocalPoint();

    // Ray direction
    double dx = worldPos[0] / worldPos[3] - cameraPos[0];
    double dy = worldPos[1] / worldPos[3] - cameraPos[1];
    double dz = worldPos[2] / worldPos[3] - cameraPos[2];

    // Intersect with Z=0 plane
    if (std::abs(dz) < 1e-10) {
        // Parallel to plane
        sketchX = worldPos[0] / worldPos[3];
        sketchY = worldPos[1] / worldPos[3];
    } else {
        double t = -cameraPos[2] / dz;
        sketchX = cameraPos[0] + t * dx;
        sketchY = cameraPos[1] + t * dy;
    }

    return true;
}

void SketchInteractorStyle::applyGridSnap(double& x, double& y)
{
    x = std::round(x / m_gridSpacing) * m_gridSpacing;
    y = std::round(y / m_gridSpacing) * m_gridSpacing;
}

TubeCAD::Model::SketchPoint* SketchInteractorStyle::tryPointSnap(double x, double y)
{
    if (!m_sketch || !this->GetDefaultRenderer()) return nullptr;

    auto* renderer = this->GetDefaultRenderer();

    // Check all points
    for (auto* point : m_sketch->points()) {
        // Convert point to screen coordinates
        double worldPos[4] = { point->x(), point->y(), 0.01, 1.0 };
        double displayPos[3];

        renderer->SetWorldPoint(worldPos);
        renderer->WorldToDisplay();
        renderer->GetDisplayPoint(displayPos);

        // Convert input to screen
        double inputWorld[4] = { x, y, 0.01, 1.0 };
        double inputDisplay[3];

        renderer->SetWorldPoint(inputWorld);
        renderer->WorldToDisplay();
        renderer->GetDisplayPoint(inputDisplay);

        // Check distance in screen space
        double dx = displayPos[0] - inputDisplay[0];
        double dy = displayPos[1] - inputDisplay[1];
        double dist = std::sqrt(dx * dx + dy * dy);

        if (dist < m_pointSnapTolerance) {
            return point;
        }
    }

    return nullptr;
}

void SketchInteractorStyle::applyOrthoConstraint(double startX, double startY, double& endX, double& endY)
{
    double dx = endX - startX;
    double dy = endY - startY;

    if (std::abs(dx) > std::abs(dy)) {
        // Horizontal
        endY = startY;
    } else {
        // Vertical
        endX = startX;
    }
}

void SketchInteractorStyle::handleLineClick(double x, double y)
{
    if (!m_sketch) return;

    if (!m_isDrawing) {
        // First click - start line
        m_isDrawing = true;
        m_drawStep = 1;
        m_drawPoints[0] = x;
        m_drawPoints[1] = y;

        // Check if clicking on existing point
        auto* snapPoint = tryPointSnap(x, y);
        if (snapPoint) {
            m_lastPoint = snapPoint;
        } else {
            m_lastPoint = m_sketch->addPoint(x, y);
        }

        emit drawingStarted();
    } else {
        // Subsequent click - complete line
        double startX = m_drawPoints[0];
        double startY = m_drawPoints[1];

        // Apply ortho if shift pressed
        if (isShiftPressed()) {
            applyOrthoConstraint(startX, startY, x, y);
        }

        // Create end point (or snap to existing)
        TubeCAD::Model::SketchPoint* endPoint = tryPointSnap(x, y);
        if (!endPoint) {
            endPoint = m_sketch->addPoint(x, y);
        }

        // Create line
        m_sketch->addLine(m_lastPoint, endPoint);

        // Continue chain
        m_drawPoints[0] = x;
        m_drawPoints[1] = y;
        m_lastPoint = endPoint;

        if (m_visualizer) {
            m_visualizer->updateAll();
            m_visualizer->hidePreview();
        }

        emit sketchModified();
    }
}

void SketchInteractorStyle::handleCircleClick(double x, double y)
{
    if (!m_sketch) return;

    if (!m_isDrawing) {
        // First click - set center
        m_isDrawing = true;
        m_drawStep = 1;
        m_drawPoints[0] = x;
        m_drawPoints[1] = y;

        emit drawingStarted();
    } else {
        // Second click - set radius
        double cx = m_drawPoints[0];
        double cy = m_drawPoints[1];
        double radius = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));

        if (radius > 0.1) {
            m_sketch->addCircle(cx, cy, radius);

            if (m_visualizer) {
                m_visualizer->updateAll();
            }

            emit sketchModified();
        }

        CancelOperation();
    }
}

void SketchInteractorStyle::handleArcClick(double x, double y)
{
    if (!m_sketch) return;

    if (!m_isDrawing) {
        // First click - set center
        m_isDrawing = true;
        m_drawStep = 1;
        m_drawPoints[0] = x;
        m_drawPoints[1] = y;

        emit drawingStarted();
    } else if (m_drawStep == 1) {
        // Second click - set start point
        m_drawStep = 2;
        m_drawPoints[2] = x;
        m_drawPoints[3] = y;
    } else {
        // Third click - set end point and create arc
        double cx = m_drawPoints[0];
        double cy = m_drawPoints[1];
        double startX = m_drawPoints[2];
        double startY = m_drawPoints[3];

        auto* center = m_sketch->addPoint(cx, cy);
        auto* start = m_sketch->addPoint(startX, startY);
        auto* end = m_sketch->addPoint(x, y);

        m_sketch->addArc(center, start, end);

        if (m_visualizer) {
            m_visualizer->updateAll();
        }

        emit sketchModified();
        CancelOperation();
    }
}

void SketchInteractorStyle::handleRectangleClick(double x, double y)
{
    if (!m_sketch) return;

    if (!m_isDrawing) {
        // First click - first corner
        m_isDrawing = true;
        m_drawStep = 1;
        m_drawPoints[0] = x;
        m_drawPoints[1] = y;

        emit drawingStarted();
    } else {
        // Second click - opposite corner
        double x1 = m_drawPoints[0];
        double y1 = m_drawPoints[1];
        double x2 = x;
        double y2 = y;

        // Create 4 corners
        auto* p1 = m_sketch->addPoint(x1, y1);
        auto* p2 = m_sketch->addPoint(x2, y1);
        auto* p3 = m_sketch->addPoint(x2, y2);
        auto* p4 = m_sketch->addPoint(x1, y2);

        // Create 4 lines
        m_sketch->addLine(p1, p2);
        m_sketch->addLine(p2, p3);
        m_sketch->addLine(p3, p4);
        m_sketch->addLine(p4, p1);

        if (m_visualizer) {
            m_visualizer->updateAll();
        }

        emit sketchModified();
        CancelOperation();
    }
}

void SketchInteractorStyle::handleSelectionClick(int screenX, int screenY)
{
    if (!m_visualizer) return;

    // Try to find entity at click position
    int entityId = m_visualizer->findPointAtScreenPos(screenX, screenY, m_pointSnapTolerance);

    // Also try to find lines/curves if no point found
    if (entityId < 0) {
        // TODO: Implement findEntityAtScreenPos for lines/circles
        // For now, only point selection works
    }

    bool ctrlPressed = isCtrlPressed();

    if (ctrlPressed) {
        // Ctrl+Click: Toggle selection
        if (entityId >= 0) {
            m_visualizer->toggleSelection(entityId);
        }
        // Don't clear selection when clicking empty space with Ctrl
    } else {
        // Normal click: Single selection
        m_selectedEntityId = entityId;
        m_visualizer->highlightEntity(entityId);
    }

    emit entitySelected(entityId);

    // Start drag if point selected (only for single selection)
    if (!ctrlPressed && entityId >= 0 && m_sketch) {
        auto* entity = m_sketch->entity(entityId);
        if (entity && entity->type() == TubeCAD::Model::SketchEntityType::Point) {
            m_isDragging = true;
            m_dragPoint = static_cast<TubeCAD::Model::SketchPoint*>(entity);
            m_dragStartX = m_dragPoint->x();
            m_dragStartY = m_dragPoint->y();
        }
    }
}

void SketchInteractorStyle::handleTrimClick(double x, double y)
{
    if (!m_sketch || !m_visualizer) return;

    // Find nearest entity to click point
    // For now, implement basic line trimming
    double minDist = 1e9;
    TubeCAD::Model::SketchLine* nearestLine = nullptr;

    for (auto* line : m_sketch->lines()) {
        // Calculate distance from point to line segment
        double x1 = line->startPoint()->x();
        double y1 = line->startPoint()->y();
        double x2 = line->endPoint()->x();
        double y2 = line->endPoint()->y();

        // Vector from start to end
        double dx = x2 - x1;
        double dy = y2 - y1;
        double len2 = dx * dx + dy * dy;

        if (len2 < 1e-10) continue;

        // Project point onto line
        double t = ((x - x1) * dx + (y - y1) * dy) / len2;
        t = std::max(0.0, std::min(1.0, t));

        double projX = x1 + t * dx;
        double projY = y1 + t * dy;

        double dist = std::sqrt((x - projX) * (x - projX) + (y - projY) * (y - projY));

        if (dist < minDist) {
            minDist = dist;
            nearestLine = line;
        }
    }

    // Only process if click is close enough
    if (nearestLine && minDist < 10.0) {  // 10mm tolerance
        // For now, just delete the line
        // Full implementation would find intersections and split
        m_sketch->removeEntity(nearestLine->id());
        m_visualizer->updateAll();
        emit sketchModified();
    }
}

void SketchInteractorStyle::handleOffsetClick(double x, double y)
{
    if (!m_sketch || !m_visualizer) return;

    // TODO: Implement offset tool
    // 1. Select entity on first click
    // 2. Drag to set offset distance
    // 3. Create new parallel entity

    // For now, just show that it's not implemented
    // The actual implementation would need:
    // - Entity selection
    // - Drag tracking
    // - Parallel curve creation
}

void SketchInteractorStyle::updatePreview(double x, double y)
{
    if (!m_visualizer) return;

    double startX = m_drawPoints[0];
    double startY = m_drawPoints[1];

    // Apply ortho constraint if shift pressed
    if (isShiftPressed() && m_tool == SketchTool::Line) {
        applyOrthoConstraint(startX, startY, x, y);
    }

    switch (m_tool) {
    case SketchTool::Line:
        m_visualizer->showPreviewLine(startX, startY, x, y);
        break;

    case SketchTool::Circle: {
        double radius = std::sqrt((x - startX) * (x - startX) + (y - startY) * (y - startY));
        m_visualizer->showPreviewCircle(startX, startY, radius);
        break;
    }

    case SketchTool::Arc:
        if (m_drawStep == 1) {
            // Preview from center to start
            double radius = std::sqrt((x - startX) * (x - startX) + (y - startY) * (y - startY));
            m_visualizer->showPreviewCircle(startX, startY, radius);
        } else if (m_drawStep == 2) {
            // Preview arc
            double cx = startX;
            double cy = startY;
            double sx = m_drawPoints[2];
            double sy = m_drawPoints[3];
            double radius = std::sqrt((sx - cx) * (sx - cx) + (sy - cy) * (sy - cy));
            double startAngle = std::atan2(sy - cy, sx - cx);
            double endAngle = std::atan2(y - cy, x - cx);
            m_visualizer->showPreviewArc(cx, cy, startAngle, endAngle, radius);
        }
        break;

    case SketchTool::Rectangle:
        // Show 4 preview lines
        m_visualizer->showPreviewLine(startX, startY, x, startY);  // Top
        // Note: For full rectangle preview, would need multiple lines
        // For now just show diagonal
        m_visualizer->showPreviewLine(startX, startY, x, y);
        break;

    default:
        break;
    }
}

bool SketchInteractorStyle::isShiftPressed()
{
    if (!this->GetInteractor()) return false;
    return this->GetInteractor()->GetShiftKey() != 0;
}

bool SketchInteractorStyle::isCtrlPressed()
{
    if (!this->GetInteractor()) return false;
    return this->GetInteractor()->GetControlKey() != 0;
}

#endif // TUBECAD_NEW_MODEL
