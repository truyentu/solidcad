/**
 * @file CustomInteractorStyle.cpp
 * @brief Custom VTK interactor style implementation
 */

#include "CustomInteractorStyle.h"
#include "core/pcl/SnapPicker.h"
#include "core/pcl/PclBridge.h"
#include "SegmentManager.h"
#include "commands/TubeCommands.h"

#include <QUndoStack>

#include <algorithm>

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

    // Build locator for fast picking
    m_locator->SetDataSet(polyData);
    m_locator->BuildLocator();
    m_locatorBuilt = true;

    // Add locator to picker
    m_picker->AddLocator(m_locator);

    // Adjust pick marker size based on model bounds
    double bounds[6];
    polyData->GetBounds(bounds);
    double maxDim = std::max({
        bounds[1] - bounds[0],
        bounds[3] - bounds[2],
        bounds[5] - bounds[4]
    });
    m_pickMarkerSource->SetRadius(maxDim * 0.01);  // 1% of model size
}

void CustomInteractorStyle::SetPclBridge(PclBridge* bridge)
{
    m_pclBridge = bridge;
}

void CustomInteractorStyle::SetSnapPicker(SnapPicker* picker)
{
    m_snapPicker = picker;
}

void CustomInteractorStyle::SetPickingEnabled(bool enabled)
{
    m_pickingEnabled = enabled;

    if (!enabled) {
        hidePickMarker();
    }
}

void CustomInteractorStyle::SetSnapEnabled(bool enabled)
{
    m_snapEnabled = enabled;
}

void CustomInteractorStyle::SetTubeDiameter(double diameter)
{
    m_tubeDiameter = diameter;
}

void CustomInteractorStyle::SetSegmentManager(SegmentManager* manager)
{
    m_segmentManager = manager;
}

void CustomInteractorStyle::SetUndoStack(QUndoStack* stack)
{
    m_undoStack = stack;
}

void CustomInteractorStyle::SetSegmentModeEnabled(bool enabled)
{
    m_segmentModeEnabled = enabled;
    if (!enabled) {
        m_isDragging = false;
        m_dragPointIndex = -1;
    }
}

void CustomInteractorStyle::SetDragModeEnabled(bool enabled)
{
    m_dragModeEnabled = enabled;
    if (!enabled) {
        m_isDragging = false;
        m_dragPointIndex = -1;
    }
}

void CustomInteractorStyle::OnLeftButtonDown()
{
    int* clickPos = this->GetInteractor()->GetEventPosition();
    m_lastMouseX = clickPos[0];
    m_lastMouseY = clickPos[1];

    // Check for Ctrl key (for multi-select)
    bool ctrlPressed = this->GetInteractor()->GetControlKey();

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

    // Standard picking mode
    if (m_pickingEnabled && m_locatorBuilt) {
        if (m_snapEnabled && m_snapPicker && m_snapPicker->isReady()) {
            // Use snap picking (snaps to centerline)
            performSnapPick(clickPos[0], clickPos[1]);
        } else {
            // Use regular picking (surface point)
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

void CustomInteractorStyle::OnLeftButtonUp()
{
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

        // Get the picked cell to compute normal
        vtkPolyData* polyData = vtkPolyData::SafeDownCast(m_locator->GetDataSet());

        double centerlinePoint[3] = {surfacePoint[0], surfacePoint[1], surfacePoint[2]};

        if (polyData && m_tubeDiameter > 0) {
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

        // Emit signal with centerline point
        emit pointPicked(centerlinePoint[0], centerlinePoint[1], centerlinePoint[2]);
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

        vtkPolyData* polyData = vtkPolyData::SafeDownCast(m_locator->GetDataSet());
        if (polyData && m_tubeDiameter > 0) {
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
