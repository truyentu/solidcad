/**
 * @file SketchInteractorStyle.cpp
 * @brief VTK interactor style for 2D sketch editing, SOLIDWORKS Smart Dimension (Ø Circle), Hover & Delete/Esc
 */

#include "SketchInteractorStyle.h"

#ifdef TUBECAD_NEW_MODEL

#include "SketchVisualizer.h"

#include <TubeCAD/Model/Sketch/DimensionInfo.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <vtkCamera.h>
#include <vtkCoordinate.h>
#include <vtkObjectFactory.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>

#include <QDateTime>

#include <algorithm>
#include <cmath>
#include <vector>

vtkStandardNewMacro(SketchInteractorStyle);

SketchInteractorStyle::SketchInteractorStyle() = default;
SketchInteractorStyle::~SketchInteractorStyle() = default;

void SketchInteractorStyle::SetSketch(TubeCAD::Model::Sketch* sketch)
{
    CancelOperation();
    m_sketch = sketch;
    m_selectedEntityId = -1;
}

void SketchInteractorStyle::SetVisualizer(SketchVisualizer* visualizer) { m_visualizer = visualizer; }

void SketchInteractorStyle::setDimensionUndoHooks(SmartDim1CommitFn add1, SmartDim2CommitFn add2, DimEditCommitFn editDim)
{
    m_addDim1Hook = std::move(add1);
    m_addDim2Hook = std::move(add2);
    m_editDimHook = std::move(editDim);
}

void SketchInteractorStyle::setSmartDimensionDriverHooks(SmartDimClickFn onClick, SmartDimMoveFn onMove,
                                                         SmartDimBoolFn onRmb, SmartDimBoolFn onCancel,
                                                         SmartDimBoolFn hasPending, DimDblClickFn onDblClick)
{
    m_smartDimClickFn = std::move(onClick);
    m_smartDimMoveFn = std::move(onMove);
    m_smartDimRmbFn = std::move(onRmb);
    m_smartDimCancelFn = std::move(onCancel);
    m_smartDimHasPendingFn = std::move(hasPending);
    m_dimDblClickFn = std::move(onDblClick);
}

void SketchInteractorStyle::SetTool(SketchTool tool)
{
    if (m_tool != tool) {
        CancelOperation();
        if (m_visualizer) m_visualizer->setHoverEntity(-1);
        m_tool = tool;
        emit toolChanged(tool);
    }
}

void SketchInteractorStyle::CancelOperation()
{
    const bool hadDrawing = m_isDrawing;
    const bool hadDimPick = (m_dimensionFirstEntity >= 0) || (m_smartDimCancelFn && m_smartDimCancelFn());
    if (m_isDragging) {
        m_isDragging = false;
        m_dragPoint = nullptr;
        if (m_sketch) emit pointDragCancelled(m_sketch->id());
    }
    m_isDrawing = false;
    m_drawStep = 0;
    m_lastPoint = nullptr;
    m_dimensionFirstEntity = -1;
    if (m_visualizer) {
        m_visualizer->hidePreview();
        if (hadDimPick) m_visualizer->clearHighlight();
    }
    if (hadDrawing || hadDimPick) emit drawingEnded();
}

bool SketchInteractorStyle::HasPendingOperation() const
{
    return (m_isDrawing && m_drawStep > 0) || (m_dimensionFirstEntity >= 0) ||
           (m_smartDimHasPendingFn && m_smartDimHasPendingFn());
}

void SketchInteractorStyle::CompleteOperation() { CancelOperation(); }

void SketchInteractorStyle::OnLeftButtonDown()
{
    if (!m_sketch) {
        vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
        return;
    }

    int* pos = this->GetInteractor()->GetEventPosition();
    double sketchX = 0.0, sketchY = 0.0;
    if (!screenToSketch(pos[0], pos[1], sketchX, sketchY)) {
        vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
        return;
    }

    if (m_gridSnapEnabled) applyGridSnap(sketchX, sketchY);
    if (m_pointSnapEnabled) {
        if (auto* snapPoint = tryPointSnap(sketchX, sketchY)) {
            sketchX = snapPoint->x();
            sketchY = snapPoint->y();
        }
    }

    switch (m_tool) {
    case SketchTool::None:           handleSelectionClick(pos[0], pos[1]); break;
    case SketchTool::Line:           handleLineClick(sketchX, sketchY); break;
    case SketchTool::Circle:         handleCircleClick(sketchX, sketchY); break;
    case SketchTool::Arc:            handleArcClick(sketchX, sketchY); break;
    case SketchTool::Rectangle:      handleRectangleClick(sketchX, sketchY); break;
    case SketchTool::Trim:           handleTrimClick(sketchX, sketchY); break;
    case SketchTool::Offset:         handleOffsetClick(sketchX, sketchY); break;
    case SketchTool::SmartDimension: handleSmartDimensionClick(pos[0], pos[1]); break;
    }
}

void SketchInteractorStyle::OnLeftButtonUp()
{
    if (m_isDragging) {
        const int skId = m_sketch ? m_sketch->id() : -1;
        const int ptId = m_dragPoint ? m_dragPoint->id() : -1;
        m_isDragging = false;
        m_dragPoint = nullptr;
        if (m_sketch) m_sketch->solve();
        if (m_visualizer) { m_visualizer->updateAll(); m_visualizer->updateDimensions(); }
        if (skId >= 0) emit pointDragFinished(skId, ptId);
        emit sketchModified();
    } else {
        vtkInteractorStyleTrackballCamera::OnLeftButtonUp();
    }
}

void SketchInteractorStyle::OnRightButtonDown()
{
    if (auto* iren = this->GetInteractor()) {
        int* pos = iren->GetEventPosition();
        m_rmbPressX = pos[0];
        m_rmbPressY = pos[1];
    }
}

void SketchInteractorStyle::OnRightButtonUp()
{
    if (auto* iren = this->GetInteractor()) {
        int* pos = iren->GetEventPosition();
        if (std::hypot(pos[0] - m_rmbPressX, pos[1] - m_rmbPressY) >= 12.0) return;
    }
    if (m_tool == SketchTool::SmartDimension && m_smartDimRmbFn && m_smartDimRmbFn()) {
        return;
    }
    if (HasPendingOperation()) {
        CancelOperation();
    } else if (m_tool != SketchTool::None) {
        SetTool(SketchTool::None);
    } else {
        m_selectedEntityId = -1;
        if (m_visualizer) {
            m_visualizer->clearHighlight();
            m_visualizer->setDimensionSelected(-1, false);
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
    double sketchX = 0.0, sketchY = 0.0;
    if (!screenToSketch(pos[0], pos[1], sketchX, sketchY)) {
        vtkInteractorStyleTrackballCamera::OnMouseMove();
        return;
    }

    if (m_gridSnapEnabled) applyGridSnap(sketchX, sketchY);
    if (m_pointSnapEnabled) {
        if (auto* snapPoint = tryPointSnap(sketchX, sketchY)) {
            sketchX = snapPoint->x();
            sketchY = snapPoint->y();
        }
    }

    if (m_isDragging && m_dragPoint) {
        const int ptId = m_dragPoint->id();
        m_sketch->setPointPosition(ptId, sketchX, sketchY);
        m_sketch->solve(); // Stage-1 fast 60 FPS solve (calculateFaileds=0 + Slvs_System::dragged)
        if (m_visualizer) { m_visualizer->updateAll(); m_visualizer->updateDimensions(); }
        emit pointDragUpdated(m_sketch->id(), ptId);
        return;
    }

    if (m_isDrawing && m_visualizer) {
        updatePreview(sketchX, sketchY);
    }
    if (m_tool == SketchTool::SmartDimension && m_smartDimMoveFn) {
        m_smartDimMoveFn(pos[0], pos[1], sketchX, sketchY, isShiftPressed());
    }

    // SOLIDWORKS pre-selection orange hover in Select, Smart Dimension, Trim, and Offset tools
    if (m_visualizer) {
        const bool allowEntityHover = (m_tool == SketchTool::None ||
                                       m_tool == SketchTool::SmartDimension ||
                                       m_tool == SketchTool::Trim ||
                                       m_tool == SketchTool::Offset);
        if (allowEntityHover) {
            const int hoverEntity = m_visualizer->findEntityAtScreenPos(pos[0], pos[1], m_pointSnapTolerance);
            m_visualizer->setHoverEntity(hoverEntity);
        }

        const int hoveredDim = m_visualizer->findDimensionAtScreenPos(pos[0], pos[1]);
        if (hoveredDim != m_lastHoveredDimensionId) {
            if (m_lastHoveredDimensionId >= 0) m_visualizer->setDimensionHovered(m_lastHoveredDimensionId, false);
            if (hoveredDim >= 0) m_visualizer->setDimensionHovered(hoveredDim, true);
            m_lastHoveredDimensionId = hoveredDim;
        }
    }

    vtkInteractorStyleTrackballCamera::OnMouseMove();
}

void SketchInteractorStyle::OnKeyPress()
{
    auto* iren = this->GetInteractor();
    const char* keySym = iren ? iren->GetKeySym() : nullptr;
    if (!keySym) return;

    const std::string key(keySym);
    if (key == "Escape") {
        if (m_tool == SketchTool::SmartDimension && m_smartDimRmbFn && m_smartDimRmbFn()) {
        return;
    }
    if (HasPendingOperation()) {
            CancelOperation();
        } else if (m_tool != SketchTool::None) {
            SetTool(SketchTool::None);
        } else if (m_visualizer) {
            m_selectedEntityId = -1;
            m_visualizer->clearHighlight();
            m_visualizer->setDimensionSelected(-1, false);
            emit entitySelected(-1);
        }
    } else if (key == "Return" || key == "KP_Enter") {
        CompleteOperation();
    } else if ((key == "Delete" || key == "BackSpace") && !HasPendingOperation()) {
        deleteSelectedSketchItems();
    }
}

bool SketchInteractorStyle::screenToSketch(int screenX, int screenY, double& sketchX, double& sketchY)
{
    auto* renderer = this->GetDefaultRenderer();
    if (!renderer || !m_sketch) return false;

    double nearWorld[4] = {0.0, 0.0, 0.0, 1.0};
    renderer->SetDisplayPoint(static_cast<double>(screenX), static_cast<double>(screenY), 0.0);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(nearWorld);
    if (std::abs(nearWorld[3]) < 1e-12) return false;

    double farWorld[4] = {0.0, 0.0, 0.0, 1.0};
    renderer->SetDisplayPoint(static_cast<double>(screenX), static_cast<double>(screenY), 1.0);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(farWorld);
    if (std::abs(farWorld[3]) < 1e-12) return false;

    const TubeCAD::Geometry::Point3 pNear(
        nearWorld[0] / nearWorld[3], nearWorld[1] / nearWorld[3], nearWorld[2] / nearWorld[3]);
    const TubeCAD::Geometry::Point3 pFar(
        farWorld[0] / farWorld[3], farWorld[1] / farWorld[3], farWorld[2] / farWorld[3]);

    TubeCAD::Geometry::Point3 hit;
    const auto& plane = m_sketch->plane();
    if (!plane.intersectRay(pNear, pFar - pNear, hit)) return false;

    const auto [u, v] = plane.toLocal2D(hit);
    sketchX = u;
    sketchY = v;
    return true;
}

void SketchInteractorStyle::applyGridSnap(double& x, double& y)
{
    x = std::round(x / m_gridSpacing) * m_gridSpacing;
    y = std::round(y / m_gridSpacing) * m_gridSpacing;
}

TubeCAD::Model::SketchPoint* SketchInteractorStyle::tryPointSnap(double x, double y)
{
    auto* renderer = this->GetDefaultRenderer();
    if (!m_sketch || !renderer) return nullptr;

    const auto& plane = m_sketch->plane();
    const auto lift = plane.normal() * 0.05;
    const auto inputPt = plane.toWorld3D(x, y) + lift;
    double inputDisplay[3];
    renderer->SetWorldPoint(inputPt.x(), inputPt.y(), inputPt.z(), 1.0);
    renderer->WorldToDisplay();
    renderer->GetDisplayPoint(inputDisplay);

    for (auto* point : m_sketch->points()) {
        const auto worldPt = plane.toWorld3D(point->x(), point->y()) + lift;
        double displayPos[3];
        renderer->SetWorldPoint(worldPt.x(), worldPt.y(), worldPt.z(), 1.0);
        renderer->WorldToDisplay();
        renderer->GetDisplayPoint(displayPos);
        if (std::hypot(displayPos[0] - inputDisplay[0], displayPos[1] - inputDisplay[1]) < m_pointSnapTolerance) {
            return point;
        }
    }
    return nullptr;
}

void SketchInteractorStyle::applyOrthoConstraint(double startX, double startY, double& endX, double& endY)
{
    if (std::abs(endX - startX) > std::abs(endY - startY)) endY = startY;
    else endX = startX;
}

void SketchInteractorStyle::handleLineClick(double x, double y)
{
    if (!m_sketch) return;
    if (!m_isDrawing) {
        m_isDrawing = true; m_drawStep = 1; m_drawPoints[0] = x; m_drawPoints[1] = y;
        m_lastPoint = tryPointSnap(x, y);
        if (!m_lastPoint) m_lastPoint = m_sketch->addPoint(x, y);
        emit drawingStarted();
    } else {
        if (isShiftPressed()) applyOrthoConstraint(m_drawPoints[0], m_drawPoints[1], x, y);
        TubeCAD::Model::SketchPoint* endPoint = tryPointSnap(x, y);
        if (!endPoint) endPoint = m_sketch->addPoint(x, y);
        m_sketch->addLine(m_lastPoint, endPoint);
        m_drawPoints[0] = x; m_drawPoints[1] = y; m_lastPoint = endPoint;
        if (m_visualizer) { m_visualizer->updateAll(); m_visualizer->hidePreview(); }
        emit sketchModified();
    }
}

void SketchInteractorStyle::handleCircleClick(double x, double y)
{
    if (!m_sketch) return;
    if (!m_isDrawing) {
        m_isDrawing = true; m_drawStep = 1; m_drawPoints[0] = x; m_drawPoints[1] = y;
        emit drawingStarted();
    } else {
        const double radius = std::hypot(x - m_drawPoints[0], y - m_drawPoints[1]);
        if (radius > 0.1) {
            m_sketch->addCircle(m_drawPoints[0], m_drawPoints[1], radius);
            if (m_visualizer) m_visualizer->updateAll();
            emit sketchModified();
        }
        CancelOperation();
    }
}

void SketchInteractorStyle::handleArcClick(double x, double y)
{
    if (!m_sketch) return;
    if (!m_isDrawing) {
        m_isDrawing = true; m_drawStep = 1; m_drawPoints[0] = x; m_drawPoints[1] = y;
        emit drawingStarted();
    } else if (m_drawStep == 1) {
        m_drawStep = 2; m_drawPoints[2] = x; m_drawPoints[3] = y;
    } else {
        auto* center = m_sketch->addPoint(m_drawPoints[0], m_drawPoints[1]);
        auto* start = m_sketch->addPoint(m_drawPoints[2], m_drawPoints[3]);
        auto* end = m_sketch->addPoint(x, y);
        m_sketch->addArc(center, start, end);
        if (m_visualizer) m_visualizer->updateAll();
        emit sketchModified();
        CancelOperation();
    }
}

void SketchInteractorStyle::handleRectangleClick(double x, double y)
{
    if (!m_sketch) return;
    if (!m_isDrawing) {
        m_isDrawing = true; m_drawStep = 1; m_drawPoints[0] = x; m_drawPoints[1] = y;
        emit drawingStarted();
    } else {
        const double x1 = m_drawPoints[0], y1 = m_drawPoints[1];
        auto* p1 = m_sketch->addPoint(x1, y1); auto* p2 = m_sketch->addPoint(x, y1);
        auto* p3 = m_sketch->addPoint(x, y);  auto* p4 = m_sketch->addPoint(x1, y);
        m_sketch->addLine(p1, p2); m_sketch->addLine(p2, p3);
        m_sketch->addLine(p3, p4); m_sketch->addLine(p4, p1);
        if (m_visualizer) m_visualizer->updateAll();
        emit sketchModified();
        CancelOperation();
    }
}

int SketchInteractorStyle::selectEntityAtScreenPos(int screenX, int screenY, bool toggleCtrl)
{
    if (!m_visualizer) return -1;

    const int dimHit = m_visualizer->findDimensionAtScreenPos(screenX, screenY);
    if (dimHit >= 0 && !toggleCtrl) {
        m_selectedEntityId = -1;
        m_visualizer->clearHighlight();
        m_visualizer->setDimensionSelected(dimHit, true);
        return -1;
    }
    m_visualizer->setDimensionSelected(-1, false);

    int entityId = m_visualizer->findPointAtScreenPos(screenX, screenY, m_pointSnapTolerance);
    if (entityId < 0) {
        entityId = m_visualizer->findEntityAtScreenPos(screenX, screenY, m_pointSnapTolerance);
    }

    if (toggleCtrl) {
        if (entityId >= 0) m_visualizer->toggleSelection(entityId);
    } else {
        m_selectedEntityId = entityId;
        m_visualizer->highlightEntity(entityId);
    }
    emit entitySelected(entityId);
    return entityId;
}

int SketchInteractorStyle::deleteSelectedSketchItems()
{
    if (!m_sketch || !m_visualizer) return 0;
    int removed = 0;

    const int selDim = m_visualizer->selectedDimensionId();
    if (selDim >= 0) {
        if (m_sketch->removeDimension(selDim)) {
            m_visualizer->setDimensionSelected(-1, false);
            ++removed;
        }
    }

    const auto selSet = m_visualizer->selectedEntityIds();
    std::vector<int> ids(selSet.begin(), selSet.end());
    if (ids.empty() && m_selectedEntityId >= 0) ids.push_back(m_selectedEntityId);

    // Remove curves (Line/Circle/Arc) before standalone Points so curve removal stays clean
    std::sort(ids.begin(), ids.end(), [this](int a, int b) {
        auto* ea = m_sketch->entity(a);
        auto* eb = m_sketch->entity(b);
        const bool pa = ea && ea->type() == TubeCAD::Model::SketchEntityType::Point;
        const bool pb = eb && eb->type() == TubeCAD::Model::SketchEntityType::Point;
        return pa < pb;
    });

    for (int id : ids) {
        if (m_sketch->entity(id) && m_sketch->removeEntity(id)) ++removed;
    }
    if (removed == 0 && !m_sketch->conflictingConstraintIds().empty()) {
        if (m_sketch->removeConstraint(m_sketch->conflictingConstraintIds().back())) ++removed;
    }

    if (removed > 0) {
        m_selectedEntityId = -1;
        m_visualizer->clearHighlight();
        m_sketch->solve();
        m_visualizer->updateAll();
        m_visualizer->updateDimensions();
        emit sketchModified();
        emit entitySelected(-1);
    }
    return removed;
}

void SketchInteractorStyle::handleSelectionClick(int screenX, int screenY)
{
    if (!m_visualizer) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int ddx = screenX - m_lastClickX, ddy = screenY - m_lastClickY;
    const bool isDoubleClick = (now - m_lastClickTime < 500) && (ddx * ddx + ddy * ddy < 100);
    m_lastClickTime = now; m_lastClickX = screenX; m_lastClickY = screenY;

    if (isDoubleClick && m_visualizer->findDimensionAtScreenPos(screenX, screenY) >= 0) {
        handleDimensionDoubleClick(screenX, screenY);
        return;
    }

    const bool ctrlPressed = isCtrlPressed() || m_persistentMultiSelect;
    const int entityId = selectEntityAtScreenPos(screenX, screenY, ctrlPressed);
    if (!ctrlPressed && entityId >= 0 && m_sketch) {
        if (auto* entity = m_sketch->entity(entityId);
            entity && entity->type() == TubeCAD::Model::SketchEntityType::Point) {
            m_isDragging = true;
            m_dragPoint = static_cast<TubeCAD::Model::SketchPoint*>(entity);
            m_dragStartX = m_dragPoint->x();
            m_dragStartY = m_dragPoint->y();
            emit pointDragStarted(m_sketch->id(), m_dragPoint->id());
        }
    }
}

void SketchInteractorStyle::handleTrimClick(double x, double y)
{
    if (!m_sketch || !m_visualizer) return;
    double minDist = 1e9;
    TubeCAD::Model::SketchLine* nearestLine = nullptr;

    for (auto* line : m_sketch->lines()) {
        const double x1 = line->startPoint()->x(), y1 = line->startPoint()->y();
        const double x2 = line->endPoint()->x(), y2 = line->endPoint()->y();
        const double dx = x2 - x1, dy = y2 - y1;
        const double len2 = dx * dx + dy * dy;
        if (len2 < 1e-10) continue;
        const double t = std::clamp(((x - x1) * dx + (y - y1) * dy) / len2, 0.0, 1.0);
        const double dist = std::hypot(x - (x1 + t * dx), y - (y1 + t * dy));
        if (dist < minDist) {
            minDist = dist;
            nearestLine = line;
        }
    }

    if (nearestLine && minDist < 10.0) {
        m_sketch->removeEntity(nearestLine->id());
        m_visualizer->updateAll();
        emit sketchModified();
    }
}

void SketchInteractorStyle::handleOffsetClick(double x, double y)
{
    Q_UNUSED(x);
    Q_UNUSED(y);
}

void SketchInteractorStyle::updatePreview(double x, double y)
{
    if (!m_visualizer) return;
    const double startX = m_drawPoints[0], startY = m_drawPoints[1];
    if (isShiftPressed() && m_tool == SketchTool::Line) {
        applyOrthoConstraint(startX, startY, x, y);
    }

    switch (m_tool) {
    case SketchTool::Line:
        m_visualizer->showPreviewLine(startX, startY, x, y);
        break;
    case SketchTool::Circle:
        m_visualizer->showPreviewCircle(startX, startY, std::hypot(x - startX, y - startY));
        break;
    case SketchTool::Arc:
        if (m_drawStep == 1) {
            m_visualizer->showPreviewCircle(startX, startY, std::hypot(x - startX, y - startY));
        } else if (m_drawStep == 2) {
            const double sx = m_drawPoints[2], sy = m_drawPoints[3];
            m_visualizer->showPreviewArc(
                startX, startY,
                std::atan2(sy - startY, sx - startX),
                std::atan2(y - startY, x - startX),
                std::hypot(sx - startX, sy - startY));
        }
        break;
    case SketchTool::Rectangle:
        break; // 4-edge Corner Rectangle preview rendered cleanly by SketchDrawToolOps overlay
    default:
        break;
    }
}

bool SketchInteractorStyle::isShiftPressed()
{
    return this->GetInteractor() && this->GetInteractor()->GetShiftKey() != 0;
}

bool SketchInteractorStyle::isCtrlPressed()
{
    return this->GetInteractor() && this->GetInteractor()->GetControlKey() != 0;
}

void SketchInteractorStyle::handleSmartDimensionClick(int screenX, int screenY)
{
    if (!m_sketch || !m_visualizer) return;

    const qint64 currentTime = QDateTime::currentMSecsSinceEpoch();
    const int dx = screenX - m_lastClickX, dy = screenY - m_lastClickY;
    const bool isDoubleClick = (currentTime - m_lastClickTime < 500) && (dx * dx + dy * dy < 100);
    m_lastClickTime = currentTime;
    m_lastClickX = screenX;
    m_lastClickY = screenY;

    if (isDoubleClick && m_visualizer->findDimensionAtScreenPos(screenX, screenY) >= 0) {
        handleDimensionDoubleClick(screenX, screenY);
        return;
    }

    double sketchX = 0.0, sketchY = 0.0;
    screenToSketch(screenX, screenY, sketchX, sketchY);
    if (m_smartDimClickFn) {
        m_smartDimClickFn(screenX, screenY, sketchX, sketchY, isShiftPressed());
        return;
    }

    // Headless fallback without UI driver (strictly non-blocking, zero QInputDialog)
    const int entityId = m_visualizer->findEntityAtScreenPos(screenX, screenY, m_pointSnapTolerance);
    if (entityId < 0) {
        m_dimensionFirstEntity = -1;
        m_visualizer->clearHighlight();
        return;
    }
    m_visualizer->highlightEntity(entityId);
    emit entitySelected(entityId);
}

void SketchInteractorStyle::handleDimensionDoubleClick(int screenX, int screenY)
{
    if (!m_sketch || !m_visualizer) return;
    const int dimId = m_visualizer->findDimensionAtScreenPos(screenX, screenY);
    const TubeCAD::Model::DimensionInfo* dim = (dimId >= 0) ? m_sketch->dimension(dimId) : nullptr;
    if (!dim) return;
    emit dimensionEditRequested(dimId, dim->value);
    if (m_dimDblClickFn) {
        m_dimDblClickFn(dimId, screenX, screenY);
    }
}

#endif // TUBECAD_NEW_MODEL
