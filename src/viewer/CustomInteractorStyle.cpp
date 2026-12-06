/**
 * @file CustomInteractorStyle.cpp
 * @brief Custom VTK interactor style implementation
 */

#include "CustomInteractorStyle.h"
#include "core/pcl/SnapPicker.h"
#include "viewer/VtkPclBridge.h"
#include "core/datum/DatumManager.h"
#include "DatumVisualizer.h"
#include "SegmentManager.h"
#include "commands/TubeCommands.h"

#include <QUndoStack>
#include <QDebug>

#include <algorithm>

#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>

#include <vtkObjectFactory.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkCellPicker.h>
#include <vtkStaticCellLocator.h>
#include <vtkPolyData.h>
#include <vtkActor.h>
#include <vtkSphereSource.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkTriangle.h>
#include <vtkCell.h>
#include <vtkCellTypes.h>
#include <vtkCamera.h>
#include <vtkPlane.h>
#include <vtkPropPicker.h>
#include <cmath>

vtkStandardNewMacro(CustomInteractorStyle);

CustomInteractorStyle::CustomInteractorStyle()
    : m_pickingEnabled(false)
    , m_snapEnabled(false)
    , m_locatorBuilt(false)
{
    // Create picker
    m_picker = vtkSmartPointer<vtkCellPicker>::New();
    m_picker->SetTolerance(0.005);

    // Create locator
    m_locator = vtkSmartPointer<vtkStaticCellLocator>::New();

    // Create pick marker (sphere)
    m_pickMarkerSource = vtkSmartPointer<vtkSphereSource>::New();
    m_pickMarkerSource->SetRadius(2.0);  // Will be adjusted based on model size
    m_pickMarkerSource->SetThetaResolution(16);
    m_pickMarkerSource->SetPhiResolution(16);

    auto mapper = vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(m_pickMarkerSource->GetOutputPort());

    m_pickMarkerActor = vtkSmartPointer<vtkActor>::New();
    m_pickMarkerActor->SetMapper(mapper);
    m_pickMarkerActor->GetProperty()->SetColor(1.0, 0.0, 0.0);  // Red
    m_pickMarkerActor->GetProperty()->SetOpacity(0.8);
    m_pickMarkerActor->SetVisibility(false);
}

CustomInteractorStyle::~CustomInteractorStyle() = default;

void CustomInteractorStyle::SetMeshData(vtkPolyData* polyData)
{
    if (!polyData) return;
    if (!m_locator) m_locator = vtkSmartPointer<vtkStaticCellLocator>::New();
    m_locator->SetDataSet(polyData);
    m_locator->BuildLocator();
    m_locatorBuilt = true;
    if (m_picker) {
        m_picker->RemoveAllLocators();
        m_picker->AddLocator(m_locator);
    }
    double bounds[6];
    polyData->GetBounds(bounds);
    const double maxDim = std::max({bounds[1] - bounds[0], bounds[3] - bounds[2], bounds[5] - bounds[4]});
    m_pickMarkerSource->SetRadius(std::max(maxDim * 0.01, 1e-3));
}

void CustomInteractorStyle::SetMeshActor(vtkActor* actor) { m_meshActor = actor; }

void CustomInteractorStyle::clearMeshLocator()
{
    if (m_picker) m_picker->RemoveAllLocators();
    m_locator = nullptr;
    m_meshActor = nullptr;
    m_locatorBuilt = false;
    hidePickMarker();
}

void CustomInteractorStyle::SetPclBridge(PclBridge* bridge) { m_pclBridge = bridge; }
void CustomInteractorStyle::SetSnapPicker(SnapPicker* picker) { m_snapPicker = picker; }
void CustomInteractorStyle::SetPickingEnabled(bool enabled) { m_pickingEnabled = enabled; if (!enabled) hidePickMarker(); }
void CustomInteractorStyle::setRawRayPickMode(bool enabled) { m_rawRayPickMode = enabled; }
void CustomInteractorStyle::SetSnapEnabled(bool enabled) { m_snapEnabled = enabled; }
void CustomInteractorStyle::SetTubeDiameter(double diameter) { m_tubeDiameter = diameter; }
void CustomInteractorStyle::SetSegmentManager(SegmentManager* manager) { m_segmentManager = manager; }
void CustomInteractorStyle::SetUndoStack(QUndoStack* stack) { m_undoStack = stack; }
void CustomInteractorStyle::SetDatumManager(DatumManager* manager) { m_datumManager = manager; }
void CustomInteractorStyle::SetDatumVisualizer(DatumVisualizer* visualizer) { m_datumVisualizer = visualizer; }
void CustomInteractorStyle::SetSegmentModeEnabled(bool enabled) { m_segmentModeEnabled = enabled; if (!enabled) { m_isDragging = false; m_dragPointIndex = -1; } }
void CustomInteractorStyle::SetDragModeEnabled(bool enabled) { m_dragModeEnabled = enabled; if (!enabled) { m_isDragging = false; m_dragPointIndex = -1; } }
void CustomInteractorStyle::SetActorPickingEnabled(bool enabled) { m_actorPickingEnabled = enabled; }
void CustomInteractorStyle::SetFaceSelectionModeEnabled(bool enabled) { m_faceSelectionModeEnabled = enabled; }

void CustomInteractorStyle::OnLeftButtonDown()
{
    int* clickPos = this->GetInteractor()->GetEventPosition();
    m_lastMouseX = clickPos[0];
    m_lastMouseY = clickPos[1];

    // Check for Ctrl key (for multi-select)
    bool ctrlPressed = this->GetInteractor()->GetControlKey();

    // Face selection mode - emit signal for sketch on face workflow
    if (m_faceSelectionModeEnabled) {
        emit faceClicked(clickPos[0], clickPos[1]);
        // Still allow camera rotation, don't return here
    }

    // Check segment mode first - handle point selection/dragging
    if (m_segmentModeEnabled && m_segmentManager) {

        if (m_dragModeEnabled) {
            // DRAG MODE: Allow selecting and dragging existing points
            int pointIdx = m_segmentManager->findPointAt(clickPos[0], clickPos[1], 15.0);

            if (pointIdx >= 0) {
                if (ctrlPressed) {
                    // Ctrl+click: toggle multi-selection
                    m_segmentManager->togglePointSelection(pointIdx);
                    emit segmentPointSelected(pointIdx);
                } else {
                    // Normal click: single select and start drag
                    m_segmentManager->setSelectedPoint(pointIdx);
                    m_isDragging = true;
                    m_dragPointIndex = pointIdx;

                    // Save position before drag for undo
                    m_segmentManager->getPoint(pointIdx,
                        m_dragStartPos[0], m_dragStartPos[1], m_dragStartPos[2]);
                    emit segmentPointSelected(pointIdx);
                }
                return; // Don't pass to parent - we're handling this
            }
            // In drag mode, clicking on empty area allows camera rotation
            // Fall through to parent handler
        } else {
            // ADD MODE: Click on mesh to add new points
            // First check if clicking on existing point (for selection)
            int pointIdx = m_segmentManager->findPointAt(clickPos[0], clickPos[1], 15.0);
            if (pointIdx >= 0) {
                if (ctrlPressed) {
                    // Ctrl+click: toggle multi-selection
                    m_segmentManager->togglePointSelection(pointIdx);
                } else {
                    // Normal click on point: just select it
                    m_segmentManager->setSelectedPoint(pointIdx);
                }
                emit segmentPointSelected(pointIdx);
                return;
            }

            // Click on mesh to add new point
            if (m_locatorBuilt) {
                bool pointAdded = performSegmentPick(clickPos[0], clickPos[1]);
                if (pointAdded) {
                    return; // Point was added, don't rotate camera
                }
            }
            // If no point added (clicked on empty area), fall through to camera rotation
        }
    }

    // Check if clicking on a picked point (for datum creation mode drag)
    // Use screen-space distance check instead of actor picking (mesh can block sphere picking)
    if (m_datumVisualizer && m_datumVisualizer->pickedPointCount() > 0) {
        int pointIndex = m_datumVisualizer->findPickedPointAtScreenPos(clickPos[0], clickPos[1], 20.0);
        if (pointIndex >= 0) {
            // Start dragging this picked point
            m_isDraggingPickedPoint = true;
            m_dragPickedPointIndex = pointIndex;

            qDebug() << "Started picked point drag: index=" << pointIndex;
            emit pickedPointDragStarted(pointIndex);
            return;  // Don't pass to parent - we're handling drag
        }
    }

    // Check if clicking on a plane resize handle first
    if (m_datumVisualizer && m_datumManager) {
        vtkRenderer* renderer = this->GetDefaultRenderer();
        if (renderer) {
            vtkSmartPointer<vtkPropPicker> propPicker = vtkSmartPointer<vtkPropPicker>::New();
            propPicker->Pick(clickPos[0], clickPos[1], 0, renderer);
            vtkActor* pickedActor = propPicker->GetActor();

            if (pickedActor) {
                int handlePlaneId = -1;
                int handleIndex = -1;
                if (m_datumVisualizer->isResizeHandle(pickedActor, handlePlaneId, handleIndex)) {
                    // Start plane resize drag
                    m_isResizingPlane = true;
                    m_resizePlaneId = handlePlaneId;
                    m_resizeHandleIndex = handleIndex;
                    m_resizeStartMouseX = clickPos[0];
                    m_resizeStartMouseY = clickPos[1];

                    const DatumPlane* plane = m_datumManager->getPlane(handlePlaneId);
                    if (plane) {
                        m_resizeStartSize = plane->displaySize;
                    }

                    qDebug() << "Started plane resize drag: plane=" << handlePlaneId
                             << "handle=" << handleIndex << "startSize=" << m_resizeStartSize;
                    return;  // Don't pass to parent - we're handling resize
                }
            }
        }
    }

    // Always try actor picking for planes/axes/handles
    // This allows selecting planes to show resize handles even in normal mode
    performActorPick(clickPos[0], clickPos[1]);

    // Standard picking mode
    if (m_pickingEnabled && m_rawRayPickMode) {
        if (vtkRenderer* renderer = this->GetDefaultRenderer()) {
            renderer->SetDisplayPoint(clickPos[0], clickPos[1], 0.0);
            renderer->DisplayToWorld();
            double* nearW = renderer->GetWorldPoint();
            if (nearW && std::abs(nearW[3]) > 1e-12) {
                const double ox = nearW[0] / nearW[3], oy = nearW[1] / nearW[3], oz = nearW[2] / nearW[3];
                renderer->SetDisplayPoint(clickPos[0], clickPos[1], 1.0);
                renderer->DisplayToWorld();
                double* farW = renderer->GetWorldPoint();
                if (farW && std::abs(farW[3]) > 1e-12) {
                    const double dx = farW[0] / farW[3] - ox;
                    const double dy = farW[1] / farW[3] - oy;
                    const double dz = farW[2] / farW[3] - oz;
                    const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (std::isfinite(len) && len > 1e-12) {
                        emit viewportRayPicked(ox, oy, oz, dx / len, dy / len, dz / len);
                    }
                }
            }
        }
    } else if (m_pickingEnabled && m_locatorBuilt) {
        if (m_snapEnabled && m_snapPicker && m_snapPicker->isReady()) {
            performSnapPick(clickPos[0], clickPos[1]);
        } else {
            performPick(clickPos[0], clickPos[1]);
        }
    }

    // Call parent for normal camera rotation
    vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
}

void CustomInteractorStyle::OnRightButtonDown()
{
    // Right click could be used for context menu in the future
    vtkInteractorStyleTrackballCamera::OnRightButtonDown();
}

void CustomInteractorStyle::OnLeftButtonDoubleClick()
{
    int* clickPos = this->GetInteractor()->GetEventPosition();

    // Check if double-clicked on a datum plane
    if (m_datumVisualizer && m_datumManager) {
        vtkRenderer* renderer = this->GetDefaultRenderer();
        if (renderer) {
            vtkSmartPointer<vtkPropPicker> propPicker = vtkSmartPointer<vtkPropPicker>::New();
            propPicker->Pick(clickPos[0], clickPos[1], 0, renderer);
            vtkActor* pickedActor = propPicker->GetActor();

            if (pickedActor) {
                // Check if it's a plane actor
                int planeId = m_datumVisualizer->findPlaneByActor(pickedActor);
                if (planeId >= 0) {
                    const DatumPlane* plane = m_datumManager->getPlane(planeId);
                    if (plane) {
                        // Get plane normal and center from gp_Pln
                        gp_Dir normal = plane->plane.Axis().Direction();
                        gp_Pnt center = plane->plane.Location();

                        qDebug() << "Double-click on plane" << planeId
                                 << "- orient camera to plane normal";

                        // Emit signal to orient camera
                        emit planeOrientRequested(
                            normal.X(), normal.Y(), normal.Z(),
                            center.X(), center.Y(), center.Z());
                        return;
                    }
                }
            }
        }
    }

    // Call parent for default behavior
    vtkInteractorStyleTrackballCamera::OnLeftButtonDoubleClick();
}

void CustomInteractorStyle::OnLeftButtonUp()
{
    // End picked point drag (for datum creation mode)
    if (m_isDraggingPickedPoint && m_dragPickedPointIndex >= 0) {
        qDebug() << "Ended picked point drag: index=" << m_dragPickedPointIndex;

        // Get final position from the visualizer
        // (position was updated during mouse move)
        // For now, emit with start position - caller should have tracked the final position
        emit pickedPointDragEnded(m_dragPickedPointIndex,
            m_dragPickedPointStartPos[0],
            m_dragPickedPointStartPos[1],
            m_dragPickedPointStartPos[2]);

        m_isDraggingPickedPoint = false;
        m_dragPickedPointIndex = -1;
        return;
    }

    // End plane resize drag
    if (m_isResizingPlane) {
        qDebug() << "Ended plane resize drag: plane=" << m_resizePlaneId;
        m_isResizingPlane = false;
        m_resizePlaneId = -1;
        m_resizeHandleIndex = -1;
        // Don't call parent - we handled this
        return;
    }

    if (m_isDragging && m_segmentManager && m_dragPointIndex >= 0) {
        // Get final position after drag
        double endX, endY, endZ;
        if (m_segmentManager->getPoint(m_dragPointIndex, endX, endY, endZ)) {
            // Check if position actually changed
            double dx = endX - m_dragStartPos[0];
            double dy = endY - m_dragStartPos[1];
            double dz = endZ - m_dragStartPos[2];
            double dist = std::sqrt(dx*dx + dy*dy + dz*dz);

            if (dist > 0.001 && m_undoStack) {
                // Position changed - create undo command
                // First restore to start position, then push command with new position
                m_segmentManager->updatePoint(m_dragPointIndex,
                    m_dragStartPos[0], m_dragStartPos[1], m_dragStartPos[2]);

                auto* cmd = new MovePointCommand(m_segmentManager, m_dragPointIndex,
                    endX, endY, endZ);
                m_undoStack->push(cmd);
            }
        }

        // Recalculate arc geometry after drag ends
        // Use point classification for proper handling
        PointType pointType = m_segmentManager->classifyPoint(m_dragPointIndex);

        switch (pointType) {
            case PointType::OuterEndpoint:
                // P0 or Pn dragged - recalculate affected bends with fixed radius
                {
                    std::vector<int> affected = m_segmentManager->findAffectedBends(m_dragPointIndex);
                    for (int bendIdx : affected) {
                        m_segmentManager->recalculateBendWithFixedRadius(bendIdx, m_dragPointIndex);
                    }
                    // Forward propagate if needed
                    if (!affected.empty()) {
                        int lastAffected = *std::max_element(affected.begin(), affected.end());
                        if (lastAffected + 1 < m_segmentManager->bendCount()) {
                            m_segmentManager->propagateForward(lastAffected + 1);
                        }
                    }
                }
                break;

            case PointType::SharedTangentPoint:
                // Shared tangent point between two bends
                m_segmentManager->handleSharedPointDrag(m_dragPointIndex);
                break;

            case PointType::TangentPoint:
                // Single bend tangent point - recalculate arc from tangent point
                m_segmentManager->recalculateArcFromTangentPoint(m_dragPointIndex);
                break;

            case PointType::Midpoint:
                // Midpoint dragged - currently not handled specially
                // Could restrict movement or recalculate in future
                break;

            case PointType::Unknown:
            default:
                // Fallback to legacy behavior for non-bend points
                m_segmentManager->recalculateArcFromTangentPoint(m_dragPointIndex);
                m_segmentManager->recalculateTangentArc(m_dragPointIndex);
                break;
        }

        // Ensure coplanarity for all affected bends
        m_segmentManager->recalculateBendCoplanarity(m_dragPointIndex);

        m_isDragging = false;
        m_dragPointIndex = -1;
        this->GetInteractor()->GetRenderWindow()->Render();
    }

    vtkInteractorStyleTrackballCamera::OnLeftButtonUp();
}

void CustomInteractorStyle::OnMouseMove()
{
    int* pos = this->GetInteractor()->GetEventPosition();

    // Handle picked point drag (for datum creation mode)
    // Use plane projection for smooth dragging (like segment mode)
    if (m_isDraggingPickedPoint && m_datumVisualizer && m_dragPickedPointIndex >= 0) {
        vtkRenderer* renderer = this->GetDefaultRenderer();
        if (renderer) {
            // Get current point position
            double px, py, pz;
            if (m_datumVisualizer->getPickedPointPosition(m_dragPickedPointIndex, px, py, pz)) {
                // Project mouse position onto plane perpendicular to camera
                vtkCamera* camera = renderer->GetActiveCamera();
                double* focalPoint = camera->GetFocalPoint();
                double* camPos = camera->GetPosition();

                // Camera direction
                double camDir[3] = {
                    focalPoint[0] - camPos[0],
                    focalPoint[1] - camPos[1],
                    focalPoint[2] - camPos[2]
                };

                // Create plane at point position, perpendicular to camera
                vtkSmartPointer<vtkPlane> plane = vtkSmartPointer<vtkPlane>::New();
                plane->SetOrigin(px, py, pz);
                plane->SetNormal(camDir);

                // Ray from camera through mouse position
                double rayOrigin[3];
                renderer->SetDisplayPoint(pos[0], pos[1], 0);
                renderer->DisplayToWorld();
                double* near = renderer->GetWorldPoint();
                rayOrigin[0] = near[0] / near[3];
                rayOrigin[1] = near[1] / near[3];
                rayOrigin[2] = near[2] / near[3];

                renderer->SetDisplayPoint(pos[0], pos[1], 1);
                renderer->DisplayToWorld();
                double* far = renderer->GetWorldPoint();
                double farPt[3] = {far[0] / far[3], far[1] / far[3], far[2] / far[3]};

                // Intersect ray with plane
                double t;
                double intersection[3];
                if (plane->IntersectWithLine(rayOrigin, farPt, t, intersection)) {
                    // Update the picked point visualization
                    m_datumVisualizer->updatePickedPoint(m_dragPickedPointIndex,
                        intersection[0], intersection[1], intersection[2]);

                    // Emit signal so DatumPanel can update its internal point data
                    emit pickedPointDragged(m_dragPickedPointIndex,
                        intersection[0], intersection[1], intersection[2]);

                    this->GetInteractor()->GetRenderWindow()->Render();
                }
            }
        }
        return;  // Don't pass to parent during drag
    }

    // Handle plane resize drag
    if (m_isResizingPlane && m_datumManager && m_datumVisualizer && m_resizePlaneId >= 0) {
        // Calculate mouse delta from start position
        int deltaX = pos[0] - m_resizeStartMouseX;
        int deltaY = pos[1] - m_resizeStartMouseY;

        // Use the dominant direction based on handle index
        // Handles 0,1 are horizontal (X), handles 2,3 are vertical (Y)
        int delta = (m_resizeHandleIndex == 0 || m_resizeHandleIndex == 1) ? deltaX : deltaY;

        // Inward handles (1, 3) should invert the delta
        if (m_resizeHandleIndex == 1 || m_resizeHandleIndex == 3) {
            delta = -delta;
        }

        // Scale factor: 1 pixel = 1mm
        double newSize = m_resizeStartSize + delta;

        // Clamp to reasonable range
        newSize = std::max(50.0, std::min(2000.0, newSize));

        // Update plane size
        m_datumManager->setPlaneDisplaySize(m_resizePlaneId, newSize);

        // Update resize handles position
        m_datumVisualizer->showResizeHandles(m_resizePlaneId);

        this->GetInteractor()->GetRenderWindow()->Render();
        return;  // Don't pass to parent during resize
    }

    // Handle dragging in segment mode
    if (m_isDragging && m_segmentModeEnabled && m_segmentManager && m_dragPointIndex >= 0) {
        vtkRenderer* renderer = this->GetDefaultRenderer();
        if (renderer) {
            // Get current point position
            double px, py, pz;
            if (m_segmentManager->getPoint(m_dragPointIndex, px, py, pz)) {
                // Project mouse position onto plane perpendicular to camera
                vtkCamera* camera = renderer->GetActiveCamera();
                double* focalPoint = camera->GetFocalPoint();
                double* camPos = camera->GetPosition();

                // Camera direction
                double camDir[3] = {
                    focalPoint[0] - camPos[0],
                    focalPoint[1] - camPos[1],
                    focalPoint[2] - camPos[2]
                };

                // Create plane at point position, perpendicular to camera
                vtkSmartPointer<vtkPlane> plane = vtkSmartPointer<vtkPlane>::New();
                plane->SetOrigin(px, py, pz);
                plane->SetNormal(camDir);

                // Convert display to world coords by picking on the plane
                double worldPos[4];
                vtkInteractorObserver::ComputeDisplayToWorld(
                    renderer, pos[0], pos[1], 0.5, worldPos);

                // Ray from camera through mouse position
                double rayOrigin[3], rayDir[3];
                renderer->SetDisplayPoint(pos[0], pos[1], 0);
                renderer->DisplayToWorld();
                double* near = renderer->GetWorldPoint();
                rayOrigin[0] = near[0] / near[3];
                rayOrigin[1] = near[1] / near[3];
                rayOrigin[2] = near[2] / near[3];

                renderer->SetDisplayPoint(pos[0], pos[1], 1);
                renderer->DisplayToWorld();
                double* far = renderer->GetWorldPoint();
                double farPt[3] = {far[0] / far[3], far[1] / far[3], far[2] / far[3]};

                rayDir[0] = farPt[0] - rayOrigin[0];
                rayDir[1] = farPt[1] - rayOrigin[1];
                rayDir[2] = farPt[2] - rayOrigin[2];

                // Intersect ray with plane
                double t;
                double intersection[3];
                if (plane->IntersectWithLine(rayOrigin, farPt, t, intersection)) {
                    m_segmentManager->updatePoint(m_dragPointIndex,
                        intersection[0], intersection[1], intersection[2]);
                    emit segmentPointMoved(m_dragPointIndex,
                        intersection[0], intersection[1], intersection[2]);

                    this->GetInteractor()->GetRenderWindow()->Render();
                }
            }
        }
        return; // Don't pass to parent during drag
    }

    // Handle hover in segment mode
    if (m_segmentModeEnabled && m_segmentManager && !m_isDragging) {
        int pointIdx = m_segmentManager->findPointAt(pos[0], pos[1], 15.0);
        m_segmentManager->setHoveredPoint(pointIdx);
        this->GetInteractor()->GetRenderWindow()->Render();
    }

    vtkInteractorStyleTrackballCamera::OnMouseMove();
}

void CustomInteractorStyle::performPick(int x, int y)
{
    vtkRenderer* renderer = this->GetDefaultRenderer();
    if (!renderer) return;

    // Perform pick
    m_picker->Pick(x, y, 0, renderer);

    vtkIdType cellId = m_picker->GetCellId();

    if (cellId >= 0) {
        double* pickPos = m_picker->GetPickPosition();
        double surfacePoint[3] = {pickPos[0], pickPos[1], pickPos[2]};

        // Get the picked cell to compute normal (guard actor & bounds to prevent OOB)
        vtkActor* pickedActor = m_picker->GetActor();
        vtkPolyData* polyData = (m_locator && m_locator->GetDataSet())
            ? vtkPolyData::SafeDownCast(m_locator->GetDataSet()) : nullptr;

        double centerlinePoint[3] = {surfacePoint[0], surfacePoint[1], surfacePoint[2]};

        if (polyData && m_tubeDiameter > 0 &&
            (!m_meshActor || pickedActor == m_meshActor) &&
            cellId >= 0 && cellId < polyData->GetNumberOfCells()) {
            vtkCell* cell = polyData->GetCell(cellId);

            if (cell && cell->GetCellType() == VTK_TRIANGLE) {
                // Get triangle vertices
                double p0[3], p1[3], p2[3];
                cell->GetPoints()->GetPoint(0, p0);
                cell->GetPoints()->GetPoint(1, p1);
                cell->GetPoints()->GetPoint(2, p2);

                // Compute triangle normal using VTK's utility
                double normal[3];
                vtkTriangle::ComputeNormal(p0, p1, p2, normal);

                // Offset by radius (diameter/2) inward (negative normal direction)
                // Centerline = SurfacePoint - Normal * Radius
                double radius = m_tubeDiameter / 2.0;
                centerlinePoint[0] = surfacePoint[0] - normal[0] * radius;
                centerlinePoint[1] = surfacePoint[1] - normal[1] * radius;
                centerlinePoint[2] = surfacePoint[2] - normal[2] * radius;
            }
        }

        // Show marker at centerline position
        showPickMarker(centerlinePoint[0], centerlinePoint[1], centerlinePoint[2]);

        // Try to snap to nearby axis
        double finalPoint[3] = {centerlinePoint[0], centerlinePoint[1], centerlinePoint[2]};
        if (trySnapToAxis(finalPoint[0], finalPoint[1], finalPoint[2])) {
            // Update marker to show snapped position
            showPickMarker(finalPoint[0], finalPoint[1], finalPoint[2]);
        }

        // Emit signal with final point (possibly snapped to axis)
        emit pointPicked(finalPoint[0], finalPoint[1], finalPoint[2]);
        emit cellPicked(cellId);
    }
}

void CustomInteractorStyle::performSnapPick(int x, int y)
{
    vtkRenderer* renderer = this->GetDefaultRenderer();
    if (!renderer) return;

    // First, do a regular pick to get surface point
    m_picker->Pick(x, y, 0, renderer);

    vtkIdType cellId = m_picker->GetCellId();

    if (cellId >= 0) {
        double* pickPos = m_picker->GetPickPosition();

        // Convert to Eigen
        Eigen::Vector3d surfacePoint(pickPos[0], pickPos[1], pickPos[2]);

        // Snap to centerline using RANSAC
        SnapResult result = m_snapPicker->snapToCenterline(surfacePoint);

        if (result.success) {
            // Show marker at centerline position
            showPickMarker(result.centerlinePoint.x(),
                          result.centerlinePoint.y(),
                          result.centerlinePoint.z());

            // Emit centerline signal with axis info
            emit centerlinePicked(
                result.centerlinePoint.x(),
                result.centerlinePoint.y(),
                result.centerlinePoint.z(),
                result.axisDirection.x(),
                result.axisDirection.y(),
                result.axisDirection.z(),
                result.radius
            );
        } else {
            // Fallback to surface point if snap fails
            showPickMarker(pickPos[0], pickPos[1], pickPos[2]);
            emit pointPicked(pickPos[0], pickPos[1], pickPos[2]);
        }

        emit cellPicked(cellId);
    }
}

bool CustomInteractorStyle::performSegmentPick(int x, int y)
{
    vtkRenderer* renderer = this->GetDefaultRenderer();
    if (!renderer || !m_segmentManager) return false;

    // Perform pick on mesh
    m_picker->Pick(x, y, 0, renderer);

    vtkIdType cellId = m_picker->GetCellId();

    if (cellId >= 0) {
        double* pickPos = m_picker->GetPickPosition();
        double surfacePoint[3] = {pickPos[0], pickPos[1], pickPos[2]};

        // Compute centerline point (offset by tube radius)
        double centerlinePoint[3] = {surfacePoint[0], surfacePoint[1], surfacePoint[2]};

        vtkActor* pickedActor = m_picker->GetActor();
        vtkPolyData* polyData = (m_locator && m_locator->GetDataSet())
            ? vtkPolyData::SafeDownCast(m_locator->GetDataSet()) : nullptr;
        if (polyData && m_tubeDiameter > 0 &&
            (!m_meshActor || pickedActor == m_meshActor) &&
            cellId >= 0 && cellId < polyData->GetNumberOfCells()) {
            vtkCell* cell = polyData->GetCell(cellId);

            if (cell && cell->GetCellType() == VTK_TRIANGLE) {
                double p0[3], p1[3], p2[3];
                cell->GetPoints()->GetPoint(0, p0);
                cell->GetPoints()->GetPoint(1, p1);
                cell->GetPoints()->GetPoint(2, p2);

                double normal[3];
                vtkTriangle::ComputeNormal(p0, p1, p2, normal);

                double radius = m_tubeDiameter / 2.0;
                centerlinePoint[0] = surfacePoint[0] - normal[0] * radius;
                centerlinePoint[1] = surfacePoint[1] - normal[1] * radius;
                centerlinePoint[2] = surfacePoint[2] - normal[2] * radius;
            }
        }

        // Add point to segment manager using undo command
        int pointIdx = -1;
        if (m_undoStack) {
            auto* cmd = new AddPointCommand(m_segmentManager,
                centerlinePoint[0], centerlinePoint[1], centerlinePoint[2]);
            m_undoStack->push(cmd);
            pointIdx = cmd->addedPointIndex();
        } else {
            // Fallback if no undo stack (shouldn't happen)
            pointIdx = m_segmentManager->addPoint(
                centerlinePoint[0], centerlinePoint[1], centerlinePoint[2]);
        }

        // Select the new point
        m_segmentManager->setSelectedPoint(pointIdx);

        emit segmentPointAdded(pointIdx,
            centerlinePoint[0], centerlinePoint[1], centerlinePoint[2]);
        emit segmentPointSelected(pointIdx);

        this->GetInteractor()->GetRenderWindow()->Render();
        return true;  // Point was added
    }

    return false;  // No mesh hit, allow camera rotation
}

void CustomInteractorStyle::performActorPick(int x, int y)
{
    vtkRenderer* renderer = this->GetDefaultRenderer();
    if (!renderer) return;

    // Use vtkPropPicker to pick any visible actor
    vtkSmartPointer<vtkPropPicker> propPicker = vtkSmartPointer<vtkPropPicker>::New();
    propPicker->Pick(x, y, 0, renderer);

    vtkActor* pickedActor = propPicker->GetActor();
    if (pickedActor) {
        double* pickPos = propPicker->GetPickPosition();
        emit actorPicked(pickedActor, pickPos[0], pickPos[1], pickPos[2]);
    }
}

void CustomInteractorStyle::showPickMarker(double x, double y, double z)
{
    m_pickMarkerSource->SetCenter(x, y, z);
    m_pickMarkerActor->SetVisibility(true);

    // Add to renderer if not already added
    vtkRenderer* renderer = this->GetDefaultRenderer();
    if (renderer && !renderer->HasViewProp(m_pickMarkerActor)) {
        renderer->AddActor(m_pickMarkerActor);
    }

    // Refresh
    this->GetInteractor()->GetRenderWindow()->Render();
}

void CustomInteractorStyle::hidePickMarker()
{
    m_pickMarkerActor->SetVisibility(false);

    if (this->GetInteractor()) {
        this->GetInteractor()->GetRenderWindow()->Render();
    }
}

bool CustomInteractorStyle::trySnapToAxis(double& x, double& y, double& z)
{
    if (!m_datumManager) {
        return false;
    }

    // Check if there are any axes to snap to
    if (m_datumManager->axisCount() == 0) {
        return false;
    }

    // Use OpenCASCADE gp_Pnt for the query
    gp_Pnt queryPoint(x, y, z);
    gp_Pnt projectedPoint;
    double distance;

    // Find the nearest axis within snap tolerance
    int axisId = m_datumManager->findNearestAxis(
        queryPoint, m_axisSnapTolerance, projectedPoint, distance);

    if (axisId >= 0) {
        // Snap to the projected point on the axis
        x = projectedPoint.X();
        y = projectedPoint.Y();
        z = projectedPoint.Z();

        // Change marker color to indicate snap (e.g., yellow)
        m_pickMarkerActor->GetProperty()->SetColor(1.0, 1.0, 0.0);  // Yellow

        qDebug() << "Snapped to axis" << axisId << "distance=" << distance;
        return true;
    }

    // No snap - restore normal marker color (red)
    m_pickMarkerActor->GetProperty()->SetColor(1.0, 0.2, 0.2);
    return false;
}
