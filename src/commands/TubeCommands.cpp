/**
 * @file TubeCommands.cpp
 * @brief Implementation of Undo/Redo commands for TubeCAD
 */

#include "TubeCommands.h"
#include "viewer/SegmentManager.h"
#include "../core/occt/RollCageProject.h"
#include "../core/tube/TubeCenterline.h"
#include "../core/tube/CenterlinePoint.h"

// ============================================================
// Base Command Class
// ============================================================

TubeCommand::TubeCommand(SegmentManager* manager, const QString& text, QUndoCommand* parent)
    : QUndoCommand(text, parent)
    , m_manager(manager)
{
}

// ============================================================
// Helper Functions
// ============================================================

namespace {

PointSnapshot capturePoint(SegmentManager* manager, int index) {
    PointSnapshot snapshot;
    snapshot.index = index;
    if (manager->getPoint(index, snapshot.x, snapshot.y, snapshot.z)) {
        return snapshot;
    }
    return PointSnapshot();
}

SegmentSnapshot captureSegment(SegmentManager* manager, int index) {
    SegmentSnapshot snapshot;
    const Segment* seg = manager->getSegment(index);
    if (!seg) return snapshot;

    snapshot.index = index;
    snapshot.type = (seg->type == SegmentType::Line) ? 0 : 1;
    snapshot.pointIndices = seg->pointIndices;
    snapshot.centerX = seg->centerX;
    snapshot.centerY = seg->centerY;
    snapshot.centerZ = seg->centerZ;
    snapshot.radius = seg->radius;
    snapshot.startAngle = seg->startAngle;
    snapshot.endAngle = seg->endAngle;
    snapshot.normal = seg->normal;
    snapshot.isValid = seg->isValid;

    return snapshot;
}

std::vector<SegmentSnapshot> captureSegmentsWithPoint(SegmentManager* manager, int pointIndex) {
    std::vector<SegmentSnapshot> result;

    for (int i = 0; i < manager->segmentCount(); ++i) {
        const Segment* seg = manager->getSegment(i);
        if (!seg) continue;

        // Check if this segment references the point
        for (int idx : seg->pointIndices) {
            if (idx == pointIndex) {
                result.push_back(captureSegment(manager, i));
                break;
            }
        }
    }

    return result;
}

} // anonymous namespace

// ============================================================
// AddPointCommand
// ============================================================

AddPointCommand::AddPointCommand(SegmentManager* manager, double x, double y, double z,
                                 QUndoCommand* parent)
    : TubeCommand(manager, QObject::tr("Add Point"), parent)
    , m_x(x), m_y(y), m_z(z)
    , m_pointIndex(-1)
{
}

void AddPointCommand::redo() {
    m_pointIndex = m_manager->addPoint(m_x, m_y, m_z);
}

void AddPointCommand::undo() {
    if (m_pointIndex >= 0) {
        m_manager->removePoint(m_pointIndex);
    }
}

// ============================================================
// RemovePointCommand
// ============================================================

RemovePointCommand::RemovePointCommand(SegmentManager* manager, int pointIndex,
                                       QUndoCommand* parent)
    : TubeCommand(manager, QObject::tr("Remove Point"), parent)
    , m_pointIndex(pointIndex)
{
    // Capture current state for undo
    m_pointBackup = capturePoint(manager, pointIndex);
    m_segmentBackups = captureSegmentsWithPoint(manager, pointIndex);
}

void RemovePointCommand::redo() {
    // Remove segments first (they depend on point)
    // Remove in reverse order to maintain indices
    for (auto it = m_segmentBackups.rbegin(); it != m_segmentBackups.rend(); ++it) {
        m_manager->removeSegment(it->index);
    }

    // Remove point
    m_manager->removePoint(m_pointIndex);
}

void RemovePointCommand::undo() {
    // Restore point
    int newIndex = m_manager->addPoint(m_pointBackup.x, m_pointBackup.y, m_pointBackup.z);

    // Note: Index might have changed. For simplicity, we assume indices are stable.
    // A more robust implementation would use IDs instead of indices.

    // Restore segments
    for (const auto& segSnap : m_segmentBackups) {
        if (segSnap.type == 0 && segSnap.pointIndices.size() >= 2) {
            // Line segment
            m_manager->createLineSegment(segSnap.pointIndices[0], segSnap.pointIndices[1]);
        } else if (segSnap.type == 1 && segSnap.pointIndices.size() >= 3) {
            // Arc segment
            m_manager->createArcSegment(segSnap.pointIndices[0],
                                        segSnap.pointIndices[1],
                                        segSnap.pointIndices[2]);
        }
    }

    m_manager->updateVisualization();
}

// ============================================================
// MovePointCommand
// ============================================================

MovePointCommand::MovePointCommand(SegmentManager* manager, int pointIndex,
                                   double newX, double newY, double newZ,
                                   QUndoCommand* parent)
    : TubeCommand(manager, QObject::tr("Move Point"), parent)
    , m_pointIndex(pointIndex)
    , m_newX(newX), m_newY(newY), m_newZ(newZ)
{
    // Capture old position
    manager->getPoint(pointIndex, m_oldX, m_oldY, m_oldZ);
}

void MovePointCommand::redo() {
    m_manager->updatePoint(m_pointIndex, m_newX, m_newY, m_newZ);
    m_manager->updateVisualization();
}

void MovePointCommand::undo() {
    m_manager->updatePoint(m_pointIndex, m_oldX, m_oldY, m_oldZ);
    m_manager->updateVisualization();
}

int MovePointCommand::id() const {
    // Unique ID for merging: base + point index
    return MERGE_ID_BASE + m_pointIndex;
}

bool MovePointCommand::mergeWith(const QUndoCommand* other) {
    if (other->id() != id()) {
        return false;
    }

    const MovePointCommand* moveCmd = static_cast<const MovePointCommand*>(other);

    // Verify same point
    if (moveCmd->m_pointIndex != m_pointIndex) {
        return false;
    }

    // Keep old position from this command, update new position from other
    m_newX = moveCmd->m_newX;
    m_newY = moveCmd->m_newY;
    m_newZ = moveCmd->m_newZ;

    return true;
}

// ============================================================
// CreateLineSegmentCommand
// ============================================================

CreateLineSegmentCommand::CreateLineSegmentCommand(SegmentManager* manager,
                                                   int point1Index, int point2Index,
                                                   QUndoCommand* parent)
    : TubeCommand(manager, QObject::tr("Create Line Segment"), parent)
    , m_point1Index(point1Index)
    , m_point2Index(point2Index)
    , m_segmentIndex(-1)
{
}

void CreateLineSegmentCommand::redo() {
    m_segmentIndex = m_manager->createLineSegment(m_point1Index, m_point2Index);
}

void CreateLineSegmentCommand::undo() {
    if (m_segmentIndex >= 0) {
        m_manager->removeSegment(m_segmentIndex);
    }
}

// ============================================================
// CreateArcSegmentCommand
// ============================================================

CreateArcSegmentCommand::CreateArcSegmentCommand(SegmentManager* manager,
                                                 int startIdx, int midIdx, int endIdx,
                                                 QUndoCommand* parent)
    : TubeCommand(manager, QObject::tr("Create Arc Segment"), parent)
    , m_startIdx(startIdx)
    , m_midIdx(midIdx)
    , m_endIdx(endIdx)
    , m_segmentIndex(-1)
{
}

void CreateArcSegmentCommand::redo() {
    m_segmentIndex = m_manager->createArcSegment(m_startIdx, m_midIdx, m_endIdx);
}

void CreateArcSegmentCommand::undo() {
    if (m_segmentIndex >= 0) {
        m_manager->removeSegment(m_segmentIndex);
    }
}

// ============================================================
// CreateTangentArcCommand
// ============================================================

CreateTangentArcCommand::CreateTangentArcCommand(SegmentManager* manager,
                                                 int point1Idx, int point2Idx, double bendRadius,
                                                 QUndoCommand* parent)
    : TubeCommand(manager, QObject::tr("Create Tangent Arc"), parent)
    , m_point1Idx(point1Idx)
    , m_point2Idx(point2Idx)
    , m_bendRadius(bendRadius)
    , m_segmentIndex(-1)
    , m_midPointIndex(-1)
{
}

void CreateTangentArcCommand::redo() {
    m_segmentIndex = m_manager->createTangentArcFromPoints(m_point1Idx, m_point2Idx, m_bendRadius);

    // Note: createTangentArcFromPoints may create a mid point internally
    // A more sophisticated implementation would track this
}

void CreateTangentArcCommand::undo() {
    if (m_segmentIndex >= 0) {
        m_manager->removeSegment(m_segmentIndex);
    }

    // If a mid point was created, remove it too
    if (m_midPointIndex >= 0) {
        m_manager->removePoint(m_midPointIndex);
    }
}

// ============================================================
// RemoveSegmentCommand
// ============================================================

RemoveSegmentCommand::RemoveSegmentCommand(SegmentManager* manager, int segmentIndex,
                                           QUndoCommand* parent)
    : TubeCommand(manager, QObject::tr("Remove Segment"), parent)
    , m_segmentIndex(segmentIndex)
{
    // Capture segment for undo
    m_segmentBackup = captureSegment(manager, segmentIndex);
}

void RemoveSegmentCommand::redo() {
    m_manager->removeSegment(m_segmentIndex);
}

void RemoveSegmentCommand::undo() {
    // Recreate segment based on type
    if (m_segmentBackup.type == 0 && m_segmentBackup.pointIndices.size() >= 2) {
        // Line segment
        m_manager->createLineSegment(m_segmentBackup.pointIndices[0],
                                     m_segmentBackup.pointIndices[1]);
    } else if (m_segmentBackup.type == 1 && m_segmentBackup.pointIndices.size() >= 3) {
        // Arc segment
        m_manager->createArcSegment(m_segmentBackup.pointIndices[0],
                                    m_segmentBackup.pointIndices[1],
                                    m_segmentBackup.pointIndices[2]);
    }

    m_manager->updateVisualization();
}

// ============================================================
// ClearAllCommand
// ============================================================

ClearAllCommand::ClearAllCommand(SegmentManager* manager, QUndoCommand* parent)
    : TubeCommand(manager, QObject::tr("Clear All"), parent)
{
    // Capture all points
    for (int i = 0; i < manager->pointCount(); ++i) {
        m_pointBackups.push_back(capturePoint(manager, i));
    }

    // Capture all segments
    for (int i = 0; i < manager->segmentCount(); ++i) {
        m_segmentBackups.push_back(captureSegment(manager, i));
    }
}

void ClearAllCommand::redo() {
    m_manager->clearAll();
}

void ClearAllCommand::undo() {
    // Restore points first
    for (const auto& pt : m_pointBackups) {
        m_manager->addPoint(pt.x, pt.y, pt.z);
    }

    // Restore segments
    for (const auto& seg : m_segmentBackups) {
        if (seg.type == 0 && seg.pointIndices.size() >= 2) {
            m_manager->createLineSegment(seg.pointIndices[0], seg.pointIndices[1]);
        } else if (seg.type == 1 && seg.pointIndices.size() >= 3) {
            m_manager->createArcSegment(seg.pointIndices[0],
                                        seg.pointIndices[1],
                                        seg.pointIndices[2]);
        }
    }

    m_manager->updateVisualization();
}

// ============================================================
// ChangeTubeParamsCommand
// ============================================================

ChangeTubeParamsCommand::ChangeTubeParamsCommand(const TubeParams& oldParams,
                                                 const TubeParams& newParams,
                                                 std::function<void(const TubeParams&)> applyFunc,
                                                 QUndoCommand* parent)
    : QUndoCommand(QObject::tr("Change Tube Parameters"), parent)
    , m_oldParams(oldParams)
    , m_newParams(newParams)
    , m_applyFunc(applyFunc)
{
}

void ChangeTubeParamsCommand::redo() {
    if (m_applyFunc) {
        m_applyFunc(m_newParams);
    }
}

void ChangeTubeParamsCommand::undo() {
    if (m_applyFunc) {
        m_applyFunc(m_oldParams);
    }
}

// ============================================================
// Multi-Tube Project Commands (RollCageProject)
// ============================================================

// AddTubeMemberCommand

AddTubeMemberCommand::AddTubeMemberCommand(RollCageProject* project, const QString& tubeName,
                                           QUndoCommand* parent)
    : QUndoCommand(QObject::tr("Add Tube"), parent)
    , m_project(project)
    , m_tubeName(tubeName)
    , m_tubeId(-1)
{
}

void AddTubeMemberCommand::redo() {
    m_tubeId = m_project->addTube(m_tubeName);
}

void AddTubeMemberCommand::undo() {
    if (m_tubeId >= 0) {
        m_project->removeTube(m_tubeId);
    }
}

// RemoveTubeMemberCommand

RemoveTubeMemberCommand::RemoveTubeMemberCommand(RollCageProject* project, int tubeId,
                                                 QUndoCommand* parent)
    : QUndoCommand(QObject::tr("Remove Tube"), parent)
    , m_project(project)
    , m_tubeId(tubeId)
    , m_tubeBackup(nullptr)
{
    // Backup tube for undo
    const TubeMember* tube = project->getTube(tubeId);
    if (tube) {
        m_tubeBackup = std::make_unique<TubeMember>(*tube);
    }
}

void RemoveTubeMemberCommand::redo() {
    m_project->removeTube(m_tubeId);
}

void RemoveTubeMemberCommand::undo() {
    if (m_tubeBackup) {
        m_project->addTube(*m_tubeBackup);
    }
}

// MoveCenterlinePointCommand

MoveCenterlinePointCommand::MoveCenterlinePointCommand(TubeCenterline* centerline, int pointIndex,
                                                       double newX, double newY, double newZ,
                                                       QUndoCommand* parent)
    : QUndoCommand(QObject::tr("Move Point"), parent)
    , m_centerline(centerline)
    , m_pointIndex(pointIndex)
    , m_newX(newX), m_newY(newY), m_newZ(newZ)
{
    // Capture old position
    TubeCenterlinePoint* pt = centerline->getPoint(pointIndex);
    if (pt) {
        m_oldX = pt->position.X();
        m_oldY = pt->position.Y();
        m_oldZ = pt->position.Z();
    } else {
        m_oldX = m_oldY = m_oldZ = 0.0;
    }
}

void MoveCenterlinePointCommand::redo() {
    m_centerline->movePoint(m_pointIndex, gp_Pnt(m_newX, m_newY, m_newZ));
}

void MoveCenterlinePointCommand::undo() {
    m_centerline->movePoint(m_pointIndex, gp_Pnt(m_oldX, m_oldY, m_oldZ));
}

int MoveCenterlinePointCommand::id() const {
    return MERGE_ID_BASE + m_pointIndex;
}

bool MoveCenterlinePointCommand::mergeWith(const QUndoCommand* other) {
    if (other->id() != id()) {
        return false;
    }

    const MoveCenterlinePointCommand* moveCmd =
        static_cast<const MoveCenterlinePointCommand*>(other);

    if (moveCmd->m_pointIndex != m_pointIndex || moveCmd->m_centerline != m_centerline) {
        return false;
    }

    // Keep old position from this command, update new position from other
    m_newX = moveCmd->m_newX;
    m_newY = moveCmd->m_newY;
    m_newZ = moveCmd->m_newZ;

    return true;
}

// AddCenterlinePointCommand

AddCenterlinePointCommand::AddCenterlinePointCommand(TubeCenterline* centerline,
                                                     double x, double y, double z,
                                                     QUndoCommand* parent)
    : QUndoCommand(QObject::tr("Add Point"), parent)
    , m_centerline(centerline)
    , m_x(x), m_y(y), m_z(z)
    , m_pointIndex(-1)
{
}

void AddCenterlinePointCommand::redo() {
    m_pointIndex = m_centerline->addFixedPoint(gp_Pnt(m_x, m_y, m_z));
}

void AddCenterlinePointCommand::undo() {
    if (m_pointIndex >= 0) {
        m_centerline->deletePoint(m_pointIndex);
    }
}

// RemoveCenterlinePointCommand

RemoveCenterlinePointCommand::RemoveCenterlinePointCommand(TubeCenterline* centerline,
                                                           int pointIndex,
                                                           QUndoCommand* parent)
    : QUndoCommand(QObject::tr("Remove Point"), parent)
    , m_centerline(centerline)
    , m_pointIndex(pointIndex)
    , m_x(0), m_y(0), m_z(0)
    , m_pointType(0)
{
    // Backup point for undo
    const TubeCenterlinePoint* pt = centerline->getPoint(pointIndex);
    if (pt) {
        m_x = pt->position.X();
        m_y = pt->position.Y();
        m_z = pt->position.Z();
        m_pointType = static_cast<int>(pt->state);
    }
}

void RemoveCenterlinePointCommand::redo() {
    m_centerline->deletePoint(m_pointIndex);
}

void RemoveCenterlinePointCommand::undo() {
    // Note: This is a simplified undo - full undo would need to restore exact state
    // For now, just re-add a fixed point at the position
    m_centerline->addFixedPoint(gp_Pnt(m_x, m_y, m_z));
}