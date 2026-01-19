/**
 * @file PointDragInteractorStyle.cpp
 * @brief Implementation of PointDragInteractorStyle
 */

#include "PointDragInteractorStyle.h"
#include "CenterlineVisualizer.h"
#include "TubePreviewManager.h"
#include "../core/tube/TubeCenterline.h"

#include <vtkObjectFactory.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkRendererCollection.h>
#include <vtkCellPicker.h>
#include <vtkPointPicker.h>
#include <vtkCamera.h>
#include <vtkPlane.h>
#include <vtkActor.h>
#include <vtkMapper.h>
#include <vtkPolyData.h>
#include <vtkCell.h>
#include <vtkPoints.h>

#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <QDebug>
#include <algorithm>
#include <limits>
#include <cmath>
#include <cstdlib>

vtkStandardNewMacro(PointDragInteractorStyle);

PointDragInteractorStyle::PointDragInteractorStyle()
{
    m_cellPicker = vtkSmartPointer<vtkCellPicker>::New();
    m_cellPicker->SetTolerance(0.005);

    m_pointPicker = vtkSmartPointer<vtkPointPicker>::New();
    m_pointPicker->SetTolerance(0.01);
}

PointDragInteractorStyle::~PointDragInteractorStyle()
{
}

void PointDragInteractorStyle::SetCenterline(TubeCenterline* centerline)
{
    m_centerline = centerline;
}

void PointDragInteractorStyle::SetVisualizer(CenterlineVisualizer* visualizer)
{
    m_visualizer = visualizer;
}

void PointDragInteractorStyle::SetMeshActor(vtkActor* actor)
{
    m_meshActor = actor;

    if (m_meshActor) {
        m_cellPicker->AddPickList(m_meshActor);
        m_cellPicker->PickFromListOn();
    }
}

void PointDragInteractorStyle::OnLeftButtonDown()
{
    qDebug() << "OnLeftButtonDown: BEGIN, m_editingEnabled=" << m_editingEnabled
             << "m_phase2Mode=" << m_phase2Mode << "m_placingAnchor=" << m_placingAnchor;

    if (!m_editingEnabled) {
        // Normal camera rotation
        vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
        return;
    }

    if (!this->Interactor) {
        qDebug() << "OnLeftButtonDown: Interactor is NULL";
        return;
    }

    int x = this->Interactor->GetEventPosition()[0];
    int y = this->Interactor->GetEventPosition()[1];
    bool ctrlPressed = this->Interactor->GetControlKey();
    qDebug() << "OnLeftButtonDown: position=" << x << "," << y << "ctrl=" << ctrlPressed;

    // === PHASE 2 MODE: Only allow point selection, drag, and double-click for TANGENT ===
    if (m_phase2Mode) {
        // Manual double-click detection for adding TANGENT points
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastClickTime).count();
        int dx = std::abs(x - m_lastClickX);
        int dy = std::abs(y - m_lastClickY);

        qDebug() << "Phase2 Double-click check: elapsed=" << elapsed << "ms, dist=" << dx << "," << dy;

        if (elapsed < DOUBLE_CLICK_TIME_MS && dx < DOUBLE_CLICK_DIST && dy < DOUBLE_CLICK_DIST) {
            // This is a double-click - add TANGENT point on segment
            qDebug() << "Double-click detected! Calling handleDoubleClick";
            m_lastClickTime = std::chrono::steady_clock::time_point();  // Reset
            m_lastClickX = -1;
            m_lastClickY = -1;
            handleDoubleClick(x, y);
            return;
        }

        // Record this click for potential double-click
        m_lastClickTime = now;
        m_lastClickX = x;
        m_lastClickY = y;

        // Try to pick existing centerline point
        int pickedPoint = pickCenterlinePoint(x, y);
        qDebug() << "Phase2: pickedPoint=" << pickedPoint;

        if (pickedPoint >= 0 && m_centerline) {
            const TubeCenterlinePoint* pt = m_centerline->getPoint(pickedPoint);

            if (pt && pt->state == PointState::TANGENT) {
                if (ctrlPressed) {
                    // Ctrl+Click = toggle multi-selection
                    if (m_visualizer) {
                        m_visualizer->toggleSelection(pickedPoint);
                    }
                    qDebug() << "Phase2: toggled selection on TANGENT point" << pickedPoint;
                } else {
                    // Normal click = start constrained drag
                    qDebug() << "Phase2: starting constrained drag on TANGENT point" << pickedPoint;
                    m_dragging = true;
                    m_dragPointIndex = pickedPoint;
                    m_constrainedSegmentIndex = pt->constrainedToSegment;

                    // Get constraint line endpoints
                    if (m_constrainedSegmentIndex >= 0) {
                        const auto& segments = m_centerline->segments();
                        if (m_constrainedSegmentIndex < static_cast<int>(segments.size())) {
                            const DrawingSegment& seg = segments[m_constrainedSegmentIndex];
                            const TubeCenterlinePoint* p1 = m_centerline->getPoint(seg.startPointIdx);
                            const TubeCenterlinePoint* p2 = m_centerline->getPoint(seg.endPointIdx);
                            if (p1 && p2) {
                                m_constraintLineStart = p1->position;
                                m_constraintLineEnd = p2->position;
                            }
                        }
                    }

                    if (m_visualizer) {
                        m_visualizer->setSelectedPoint(pickedPoint);
                    }
                }
                return;
            } else if (pt && (pt->state == PointState::FIXED || pt->state == PointState::ANCHOR)) {
                // Click on FIXED/ANCHOR = just select (no drag in Phase 2)
                qDebug() << "Phase2: selected FIXED/ANCHOR point" << pickedPoint;
                if (m_visualizer) {
                    m_visualizer->setSelectedPoint(pickedPoint);
                }
                return;
            }
        }

        // Phase 2: Click on empty space = camera rotation (NO new point creation)
        vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
        return;
    }

    // === PHASE 1 MODE: Normal drawing workflow ===

    // Check if Shift key is pressed for Shift+Drag mode
    bool shiftPressed = this->Interactor->GetShiftKey();

    // FIRST: Try to pick existing centerline point (priority over mesh picking)
    int pickedPoint = pickCenterlinePoint(x, y);
    qDebug() << "Phase1: pickedPoint=" << pickedPoint << "shiftPressed=" << shiftPressed;

    if (pickedPoint >= 0 && m_centerline) {
        const TubeCenterlinePoint* pt = m_centerline->getPoint(pickedPoint);

        if (pt && pt->state == PointState::FLEXIBLE) {
            // Start dragging flexible point (no Shift needed)
            qDebug() << "Phase1: starting drag on FLEXIBLE point" << pickedPoint;
            m_dragging = true;
            m_dragPointIndex = pickedPoint;
            m_constrainedSegmentIndex = -1;

            // Set up drag plane perpendicular to camera view
            vtkRenderer* renderer = this->GetDefaultRenderer();
            if (renderer) {
                vtkCamera* camera = renderer->GetActiveCamera();
                camera->GetViewPlaneNormal(m_dragPlaneNormal);

                m_dragPlaneOrigin[0] = pt->position.X();
                m_dragPlaneOrigin[1] = pt->position.Y();
                m_dragPlaneOrigin[2] = pt->position.Z();
            }

            // Update selection
            if (m_visualizer) {
                m_visualizer->setSelectedPoint(pickedPoint);
            }
            return;
        } else if (pt && (pt->state == PointState::FIXED || pt->state == PointState::TANGENT)) {
            // FIXED/TANGENT point: can only drag with Shift key
            if (shiftPressed) {
                qDebug() << "Phase1: Shift+Drag on FIXED/TANGENT point" << pickedPoint;

                // Enable flag to allow movePoint() to accept FIXED/TANGENT
                m_centerline->setAllowFixedPointMove(true);

                m_dragging = true;
                m_dragPointIndex = pickedPoint;
                m_constrainedSegmentIndex = -1;

                // Set up drag plane perpendicular to camera view
                vtkRenderer* renderer = this->GetDefaultRenderer();
                if (renderer) {
                    vtkCamera* camera = renderer->GetActiveCamera();
                    camera->GetViewPlaneNormal(m_dragPlaneNormal);

                    m_dragPlaneOrigin[0] = pt->position.X();
                    m_dragPlaneOrigin[1] = pt->position.Y();
                    m_dragPlaneOrigin[2] = pt->position.Z();
                }

                // Update selection
                if (m_visualizer) {
                    m_visualizer->setSelectedPoint(pickedPoint);
                }
                return;
            } else {
                // No Shift: just select, no drag
                qDebug() << "Phase1: selected FIXED/TANGENT point" << pickedPoint << "(no Shift, no drag)";
                if (m_visualizer) {
                    m_visualizer->setSelectedPoint(pickedPoint);
                }
                return;
            }
        } else if (pt && pt->state == PointState::ANCHOR) {
            // ANCHOR: never draggable, even with Shift
            qDebug() << "Phase1: selected ANCHOR point" << pickedPoint << "(never draggable)";
            if (m_visualizer) {
                m_visualizer->setSelectedPoint(pickedPoint);
            }
            return;
        }
    }

    // SECOND: Picking point on mesh (only in Phase 1, when placing anchor)
    if (m_placingAnchor && m_centerline) {
        qDebug() << "Phase1: trying pickMeshCell, m_meshActor=" << m_meshActor;
        vtkIdType cellId;
        double worldPos[3];
        double baryU, baryV, baryW;

        if (pickMeshCell(x, y, cellId, worldPos, baryU, baryV, baryW)) {
            qDebug() << "Phase1: picked cell" << cellId << "at" << worldPos[0] << worldPos[1] << worldPos[2];
            gp_Pnt pickedPos(worldPos[0], worldPos[1], worldPos[2]);
            // Use addFixedPoint - creates FIXED point + FLEXIBLE for dragging
            qDebug() << "Phase1: calling addFixedPoint";
            m_centerline->addFixedPoint(pickedPos);
            qDebug() << "Phase1: addFixedPoint done";
            // Stay in placing mode to allow picking more points
            return;
        }
        qDebug() << "Phase1: pickMeshCell returned false";
    }

    // No point picked - normal camera rotation
    vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
}

void PointDragInteractorStyle::OnLeftButtonUp()
{
    if (m_dragging) {
        // Reset Shift+Drag mode flag when mouse is released
        if (m_centerline) {
            m_centerline->setAllowFixedPointMove(false);
        }

        m_dragging = false;
        m_dragPointIndex = -1;
        m_constrainedSegmentIndex = -1;
        return;
    }

    vtkInteractorStyleTrackballCamera::OnLeftButtonUp();
}

void PointDragInteractorStyle::OnMouseMove()
{
    if (!m_editingEnabled) {
        vtkInteractorStyleTrackballCamera::OnMouseMove();
        return;
    }

    if (!this->Interactor) {
        return;
    }

    int x = this->Interactor->GetEventPosition()[0];
    int y = this->Interactor->GetEventPosition()[1];

    // Dragging a point?
    if (m_dragging && m_dragPointIndex >= 0 && m_centerline) {
        double worldPos[3];
        screenToWorld(x, y, worldPos);

        gp_Pnt newPos(worldPos[0], worldPos[1], worldPos[2]);

        // Check if this is a constrained TANGENT point drag
        if (m_constrainedSegmentIndex >= 0) {
            // Project newPos onto the constraint line
            gp_Vec lineDir(m_constraintLineStart, m_constraintLineEnd);
            double lineLen = lineDir.Magnitude();
            if (lineLen > 1e-9) {
                lineDir.Normalize();

                // Vector from line start to new position
                gp_Vec toPoint(m_constraintLineStart, newPos);

                // Project onto line direction
                double projDist = toPoint.Dot(lineDir);

                // Clamp to [0, lineLen] to stay on segment
                projDist = std::max(0.0, std::min(projDist, lineLen));

                // Calculate constrained position
                newPos = gp_Pnt(
                    m_constraintLineStart.X() + projDist * lineDir.X(),
                    m_constraintLineStart.Y() + projDist * lineDir.Y(),
                    m_constraintLineStart.Z() + projDist * lineDir.Z()
                );

                // Update parameter on line
                TubeCenterlinePoint* pt = m_centerline->getPoint(m_dragPointIndex);
                if (pt) {
                    pt->parameterOnLine = projDist / lineLen;
                }
            }
        }

        m_centerline->movePoint(m_dragPointIndex, newPos);
        return;
    }

    // Hover detection
    int hoveredPoint = pickCenterlinePoint(x, y);
    if (m_visualizer) {
        m_visualizer->setHoveredPoint(hoveredPoint);
    }

    // Normal mouse move (camera pan with middle button, etc.)
    vtkInteractorStyleTrackballCamera::OnMouseMove();
}

void PointDragInteractorStyle::OnRightButtonDown()
{
    if (!m_editingEnabled || !m_centerline) {
        vtkInteractorStyleTrackballCamera::OnRightButtonDown();
        return;
    }

    if (!this->Interactor) {
        return;
    }

    // Right-click on flexible point = confirm (fix) it
    int x = this->Interactor->GetEventPosition()[0];
    int y = this->Interactor->GetEventPosition()[1];

    int pickedPoint = pickCenterlinePoint(x, y);

    if (pickedPoint >= 0) {
        const TubeCenterlinePoint* pt = m_centerline->getPoint(pickedPoint);

        if (pt && pt->state == PointState::FLEXIBLE) {
            // Fix the point and auto-create next flexible
            m_centerline->fixCurrentFlexiblePoint(true);
            return;
        }
    }

    vtkInteractorStyleTrackballCamera::OnRightButtonDown();
}

int PointDragInteractorStyle::pickCenterlinePoint(int x, int y)
{
    if (!m_visualizer) {
        return -1;
    }

    return m_visualizer->pickPoint(x, y);
}

bool PointDragInteractorStyle::pickMeshCell(int x, int y, vtkIdType& cellId,
                                             double worldPos[3],
                                             double& baryU, double& baryV, double& baryW)
{
    if (!m_meshActor) {
        return false;
    }

    vtkRenderer* renderer = this->GetDefaultRenderer();
    if (!renderer) {
        return false;
    }

    m_cellPicker->Pick(x, y, 0, renderer);

    cellId = m_cellPicker->GetCellId();
    if (cellId < 0) {
        return false;
    }

    // Get pick position
    m_cellPicker->GetPickPosition(worldPos);

    // Calculate barycentric coordinates
    vtkMapper* mapper = m_meshActor->GetMapper();
    if (!mapper) {
        baryU = baryV = baryW = 1.0 / 3.0;  // Default to centroid
        return true;
    }
    vtkPolyData* polyData = vtkPolyData::SafeDownCast(mapper->GetInput());
    if (!polyData) {
        baryU = baryV = baryW = 1.0 / 3.0;  // Default to centroid
        return true;
    }

    vtkCell* cell = polyData->GetCell(cellId);
    if (!cell || cell->GetNumberOfPoints() < 3) {
        baryU = baryV = baryW = 1.0 / 3.0;
        return true;
    }

    // Get triangle vertices
    vtkPoints* points = cell->GetPoints();
    double p0[3], p1[3], p2[3];
    points->GetPoint(0, p0);
    points->GetPoint(1, p1);
    points->GetPoint(2, p2);

    // Calculate barycentric coords using area method
    // v0 = p1 - p0, v1 = p2 - p0, v2 = worldPos - p0
    double v0[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]};
    double v1[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
    double v2[3] = {worldPos[0] - p0[0], worldPos[1] - p0[1], worldPos[2] - p0[2]};

    double dot00 = v0[0]*v0[0] + v0[1]*v0[1] + v0[2]*v0[2];
    double dot01 = v0[0]*v1[0] + v0[1]*v1[1] + v0[2]*v1[2];
    double dot02 = v0[0]*v2[0] + v0[1]*v2[1] + v0[2]*v2[2];
    double dot11 = v1[0]*v1[0] + v1[1]*v1[1] + v1[2]*v1[2];
    double dot12 = v1[0]*v2[0] + v1[1]*v2[1] + v1[2]*v2[2];

    double denom = dot00 * dot11 - dot01 * dot01;
    if (std::abs(denom) < 1e-12) {
        baryU = baryV = baryW = 1.0 / 3.0;
        return true;
    }

    baryV = (dot11 * dot02 - dot01 * dot12) / denom;
    baryW = (dot00 * dot12 - dot01 * dot02) / denom;
    baryU = 1.0 - baryV - baryW;

    return true;
}

void PointDragInteractorStyle::screenToWorld(int x, int y, double worldPos[3])
{
    vtkRenderer* renderer = this->GetDefaultRenderer();
    if (!renderer) {
        worldPos[0] = worldPos[1] = worldPos[2] = 0;
        return;
    }

    // Get camera position for ray
    vtkCamera* camera = renderer->GetActiveCamera();
    double cameraPos[3];
    camera->GetPosition(cameraPos);

    // Convert screen to world ray
    double displayPos[3] = {static_cast<double>(x), static_cast<double>(y), 0};
    double worldNear[4], worldFar[4];

    renderer->SetDisplayPoint(displayPos[0], displayPos[1], 0.0);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldNear);

    renderer->SetDisplayPoint(displayPos[0], displayPos[1], 1.0);
    renderer->DisplayToWorld();
    renderer->GetWorldPoint(worldFar);

    // Ray direction
    double rayDir[3] = {
        worldFar[0] / worldFar[3] - worldNear[0] / worldNear[3],
        worldFar[1] / worldFar[3] - worldNear[1] / worldNear[3],
        worldFar[2] / worldFar[3] - worldNear[2] / worldNear[3]
    };

    // Ray origin
    double rayOrigin[3] = {
        worldNear[0] / worldNear[3],
        worldNear[1] / worldNear[3],
        worldNear[2] / worldNear[3]
    };

    // Intersect with drag plane
    double denom = m_dragPlaneNormal[0] * rayDir[0] +
                   m_dragPlaneNormal[1] * rayDir[1] +
                   m_dragPlaneNormal[2] * rayDir[2];

    if (std::abs(denom) < 1e-12) {
        // Ray parallel to plane - use plane origin
        worldPos[0] = m_dragPlaneOrigin[0];
        worldPos[1] = m_dragPlaneOrigin[1];
        worldPos[2] = m_dragPlaneOrigin[2];
        return;
    }

    double t = ((m_dragPlaneOrigin[0] - rayOrigin[0]) * m_dragPlaneNormal[0] +
                (m_dragPlaneOrigin[1] - rayOrigin[1]) * m_dragPlaneNormal[1] +
                (m_dragPlaneOrigin[2] - rayOrigin[2]) * m_dragPlaneNormal[2]) / denom;

    worldPos[0] = rayOrigin[0] + t * rayDir[0];
    worldPos[1] = rayOrigin[1] + t * rayDir[1];
    worldPos[2] = rayOrigin[2] + t * rayDir[2];
}

void PointDragInteractorStyle::OnKeyPress()
{
    if (!this->Interactor) {
        vtkInteractorStyleTrackballCamera::OnKeyPress();
        return;
    }

    std::string key = this->Interactor->GetKeySym();
    qDebug() << "OnKeyPress:" << QString::fromStdString(key) << "m_phase2Mode=" << m_phase2Mode;

    // === TAB KEY: Toggle tube preview transparency (works in both phases) ===
    if (key == "Tab") {
        if (m_tubePreview) {
            double currentOpacity = m_tubePreview->tubeOpacity();
            // Toggle between transparent (0.3) and solid (1.0)
            double newOpacity = (currentOpacity < 0.9) ? 1.0 : 0.3;
            m_tubePreview->setTubeOpacity(newOpacity);
            m_tubePreview->updateVisualization();
            qDebug() << "Tab: Toggled tube opacity from" << currentOpacity << "to" << newOpacity;

            // Refresh render
            if (this->Interactor && this->Interactor->GetRenderWindow()) {
                this->Interactor->GetRenderWindow()->Render();
            }
        }
        return;
    }

    // === PHASE 2 MODE: Limited key handling ===
    if (m_phase2Mode) {
        // Delete key - remove selected TANGENT point
        if (key == "Delete" || key == "BackSpace") {
            if (m_visualizer && m_centerline) {
                int selectedIdx = m_visualizer->selectedPoint();
                if (selectedIdx >= 0) {
                    const TubeCenterlinePoint* pt = m_centerline->getPoint(selectedIdx);
                    if (pt && pt->state == PointState::TANGENT) {
                        qDebug() << "Phase2: Deleting TANGENT point" << selectedIdx;
                        m_centerline->deletePoint(selectedIdx);
                        m_visualizer->setSelectedPoint(-1);
                    }
                }
            }
            return;
        }

        // Escape - cancel drag or clear selection
        if (key == "Escape") {
            // If dragging, cancel the drag and reset flag
            if (m_dragging) {
                qDebug() << "Phase2: ESC pressed - canceling drag";
                if (m_centerline) {
                    m_centerline->setAllowFixedPointMove(false);
                }
                m_dragging = false;
                m_dragPointIndex = -1;
                m_constrainedSegmentIndex = -1;
            }
            if (m_visualizer) {
                m_visualizer->clearSelection();
                m_visualizer->setSelectedPoint(-1);
            }
            return;
        }

        // Space/Enter in Phase 2 - do nothing (no flexible points)
        if (key == "Return" || key == "space" || key == "KP_Enter") {
            qDebug() << "Phase2: Space/Enter ignored (no flexible points)";
            return;
        }

        // Other keys - pass to base
        vtkInteractorStyleTrackballCamera::OnKeyPress();
        return;
    }

    // === PHASE 1 MODE: Normal key handling ===

    // Delete key - remove selected point
    if (key == "Delete" || key == "BackSpace") {
        if (m_visualizer && m_centerline) {
            int selectedIdx = m_visualizer->selectedPoint();
            if (selectedIdx >= 0) {
                const TubeCenterlinePoint* pt = m_centerline->getPoint(selectedIdx);
                if (pt && pt->state != PointState::ANCHOR) {
                    // Can delete FIXED or FLEXIBLE points (not ANCHOR)
                    qDebug() << "Phase1: Deleting point" << selectedIdx;
                    m_centerline->deletePoint(selectedIdx);
                    m_visualizer->setSelectedPoint(-1);
                }
            }
        }
        return;
    }

    // Enter or Space - fix the current FLEXIBLE point
    if (key == "Return" || key == "space" || key == "KP_Enter") {
        if (m_centerline) {
            int flexIdx = m_centerline->flexiblePointIndex();
            if (flexIdx >= 0) {
                qDebug() << "Phase1: Requesting fix for flexible point" << flexIdx;
                // Use requestFixFlexiblePoint() instead of fixCurrentFlexiblePoint()
                // This will emit bendRadiusInputRequired signal if angle > threshold and !applyToAll
                bool result = m_centerline->requestFixFlexiblePoint();
                qDebug() << "Phase1: requestFixFlexiblePoint returned" << result;
            }
        }
        return;
    }

    // Escape - cancel drag or deselect
    if (key == "Escape") {
        // If dragging, cancel the drag and reset flag
        if (m_dragging) {
            qDebug() << "Phase1: ESC pressed - canceling drag";
            if (m_centerline) {
                m_centerline->setAllowFixedPointMove(false);
            }
            m_dragging = false;
            m_dragPointIndex = -1;
            m_constrainedSegmentIndex = -1;
        }
        if (m_visualizer) {
            m_visualizer->setSelectedPoint(-1);
        }
        return;
    }

    // F key - finish centerline (complete drawing)
    if (key == "f" || key == "F") {
        if (m_centerline) {
            qDebug() << "Finishing centerline";
            m_centerline->finish();
        }
        return;
    }

    vtkInteractorStyleTrackballCamera::OnKeyPress();
}

void PointDragInteractorStyle::handleDoubleClick(int x, int y)
{
    qDebug() << "handleDoubleClick: BEGIN at" << x << "," << y;

    if (!m_phase2Mode || !m_editingEnabled || !m_centerline) {
        qDebug() << "handleDoubleClick: conditions not met, m_phase2Mode=" << m_phase2Mode
                 << "m_editingEnabled=" << m_editingEnabled
                 << "m_centerline=" << (m_centerline != nullptr);
        return;
    }

    // Double-click on segment = add TANGENT point
    double parameter = 0.5;
    int segmentIdx = pickCenterlineSegment(x, y, parameter);

    qDebug() << "handleDoubleClick: pickCenterlineSegment returned" << segmentIdx;

    if (segmentIdx >= 0) {
        qDebug() << "handleDoubleClick: adding TANGENT point on segment" << segmentIdx
                 << "at parameter" << parameter;

        int newPointIdx = m_centerline->addTangentPoint(segmentIdx, parameter);
        qDebug() << "handleDoubleClick: addTangentPoint returned" << newPointIdx;

        if (newPointIdx >= 0 && m_visualizer) {
            m_visualizer->setSelectedPoint(newPointIdx);
        }
    } else {
        qDebug() << "handleDoubleClick: no segment picked";
    }
}

void PointDragInteractorStyle::OnLeftButtonDoubleClick()
{
    // DISABLED: VTK's double-click event duplicates our manual detection in OnLeftButtonDown()
    // We use manual double-click detection instead (more reliable timing control)
    // This prevents creating duplicate TANGENT points
    qDebug() << "OnLeftButtonDoubleClick: DISABLED (using manual detection in OnLeftButtonDown)";

    // Just pass to base class for camera interaction
    vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
}

int PointDragInteractorStyle::pickCenterlineSegment(int x, int y, double& parameter)
{
    qDebug() << "pickCenterlineSegment: BEGIN at" << x << "," << y;

    if (!m_centerline || !m_visualizer || !this->GetDefaultRenderer()) {
        qDebug() << "pickCenterlineSegment: missing dependencies:"
                 << "m_centerline=" << (m_centerline != nullptr)
                 << "m_visualizer=" << (m_visualizer != nullptr)
                 << "renderer=" << (this->GetDefaultRenderer() != nullptr);
        return -1;
    }

    vtkRenderer* renderer = this->GetDefaultRenderer();

    const auto& segments = m_centerline->segments();
    qDebug() << "pickCenterlineSegment: checking" << segments.size() << "segments";

    int closestSegment = -1;
    double closestDist = std::numeric_limits<double>::max();
    double closestParam = 0.5;

    // Tolerance for picking in SCREEN PIXELS
    double pickTolerancePixels = 15.0;

    for (size_t i = 0; i < segments.size(); ++i) {
        const DrawingSegment& seg = segments[i];
        qDebug() << "  Segment" << i << ": startIdx=" << seg.startPointIdx
                 << "endIdx=" << seg.endPointIdx << "confirmed=" << seg.confirmed;

        if (!seg.confirmed) {
            qDebug() << "    Skipping - not confirmed";
            continue;  // Only pick confirmed segments
        }

        const TubeCenterlinePoint* p1 = m_centerline->getPoint(seg.startPointIdx);
        const TubeCenterlinePoint* p2 = m_centerline->getPoint(seg.endPointIdx);
        if (!p1 || !p2) continue;

        // Convert segment endpoints to screen coordinates
        double worldStart[3] = {p1->position.X(), p1->position.Y(), p1->position.Z()};
        double worldEnd[3] = {p2->position.X(), p2->position.Y(), p2->position.Z()};

        renderer->SetWorldPoint(worldStart[0], worldStart[1], worldStart[2], 1.0);
        renderer->WorldToDisplay();
        double displayStart[3];
        renderer->GetDisplayPoint(displayStart);

        renderer->SetWorldPoint(worldEnd[0], worldEnd[1], worldEnd[2], 1.0);
        renderer->WorldToDisplay();
        double displayEnd[3];
        renderer->GetDisplayPoint(displayEnd);

        // Calculate distance from mouse (x,y) to line segment in screen space
        double dx = displayEnd[0] - displayStart[0];
        double dy = displayEnd[1] - displayStart[1];
        double segLenSq = dx * dx + dy * dy;

        double tSeg = 0.5;  // Default to middle

        if (segLenSq > 1e-9) {
            // Project mouse point onto line segment
            double mx = static_cast<double>(x) - displayStart[0];
            double my = static_cast<double>(y) - displayStart[1];
            tSeg = (mx * dx + my * dy) / segLenSq;
            tSeg = std::max(0.0, std::min(1.0, tSeg));  // Clamp to [0,1]
        }

        // Closest point on segment in screen space
        double closestX = displayStart[0] + tSeg * dx;
        double closestY = displayStart[1] + tSeg * dy;

        // Distance from mouse to closest point
        double distX = static_cast<double>(x) - closestX;
        double distY = static_cast<double>(y) - closestY;
        double dist = std::sqrt(distX * distX + distY * distY);

        qDebug() << "    Segment" << i << "screen distance=" << dist << "pixels, tolerance=" << pickTolerancePixels;

        if (dist < closestDist && dist < pickTolerancePixels) {
            closestDist = dist;
            closestSegment = static_cast<int>(i);
            closestParam = tSeg;
        }
    }

    if (closestSegment >= 0) {
        parameter = closestParam;
        qDebug() << "pickCenterlineSegment: picked segment" << closestSegment
                 << "at parameter" << parameter << "distance" << closestDist << "pixels";
    } else {
        qDebug() << "pickCenterlineSegment: no segment within tolerance";
    }

    return closestSegment;
}
