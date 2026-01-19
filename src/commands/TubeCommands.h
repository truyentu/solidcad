/**
 * @file TubeCommands.h
 * @brief Undo/Redo command classes for TubeCAD
 *
 * Uses Qt QUndoCommand pattern for implementing undo/redo functionality.
 * Each command encapsulates a single undoable operation.
 */

#pragma once

#include <QUndoCommand>
#include <QString>
#include <array>
#include <vector>
#include <functional>
#include <memory>

// Forward declarations
class SegmentManager;
class RollCageProject;
class TubeCenterline;
struct Segment;
struct CenterlineSegment;
struct TubeMember;

/**
 * @brief Parameters for tube geometry
 */
struct TubeParams {
    double outerDiameter = 50.0;    // mm
    double wallThickness = 2.0;      // mm
    double defaultBendRadius = 75.0; // mm (1.5D typical)

    bool operator==(const TubeParams& other) const {
        return outerDiameter == other.outerDiameter &&
               wallThickness == other.wallThickness &&
               defaultBendRadius == other.defaultBendRadius;
    }

    bool operator!=(const TubeParams& other) const {
        return !(*this == other);
    }
};

/**
 * @brief Snapshot of a point's position
 */
struct PointSnapshot {
    int index;
    double x, y, z;

    PointSnapshot() : index(-1), x(0), y(0), z(0) {}
    PointSnapshot(int idx, double px, double py, double pz)
        : index(idx), x(px), y(py), z(pz) {}
};

/**
 * @brief Snapshot of a segment
 */
struct SegmentSnapshot {
    int index;
    int type;  // 0 = Line, 1 = Arc
    std::vector<int> pointIndices;

    // Arc parameters
    double centerX, centerY, centerZ;
    double radius;
    double startAngle, endAngle;
    std::array<double, 3> normal;
    bool isValid;

    SegmentSnapshot() : index(-1), type(0), centerX(0), centerY(0), centerZ(0),
                        radius(0), startAngle(0), endAngle(0),
                        normal({0, 0, 1}), isValid(false) {}
};

// ============================================================
// Base Command Class
// ============================================================

/**
 * @class TubeCommand
 * @brief Base class for all TubeCAD undo commands
 */
class TubeCommand : public QUndoCommand {
public:
    TubeCommand(SegmentManager* manager, const QString& text, QUndoCommand* parent = nullptr);
    virtual ~TubeCommand() = default;

protected:
    SegmentManager* m_manager;
};

// ============================================================
// Point Commands
// ============================================================

/**
 * @class AddPointCommand
 * @brief Command to add a new point
 */
class AddPointCommand : public TubeCommand {
public:
    AddPointCommand(SegmentManager* manager, double x, double y, double z,
                    QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

    int addedPointIndex() const { return m_pointIndex; }

private:
    double m_x, m_y, m_z;
    int m_pointIndex;  // Index assigned after adding
};

/**
 * @class RemovePointCommand
 * @brief Command to remove a point and associated segments
 */
class RemovePointCommand : public TubeCommand {
public:
    RemovePointCommand(SegmentManager* manager, int pointIndex,
                       QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

private:
    int m_pointIndex;
    PointSnapshot m_pointBackup;
    std::vector<SegmentSnapshot> m_segmentBackups;  // Segments that reference this point
};

/**
 * @class MovePointCommand
 * @brief Command to move a point (with command merging for drag operations)
 */
class MovePointCommand : public TubeCommand {
public:
    MovePointCommand(SegmentManager* manager, int pointIndex,
                     double newX, double newY, double newZ,
                     QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

    // Command merging for continuous drag operations
    int id() const override;
    bool mergeWith(const QUndoCommand* other) override;

private:
    int m_pointIndex;
    double m_oldX, m_oldY, m_oldZ;
    double m_newX, m_newY, m_newZ;

    static const int MERGE_ID_BASE = 1000;  // Merge ID = MERGE_ID_BASE + pointIndex
};

// ============================================================
// Segment Commands
// ============================================================

/**
 * @class CreateLineSegmentCommand
 * @brief Command to create a line segment between two points
 */
class CreateLineSegmentCommand : public TubeCommand {
public:
    CreateLineSegmentCommand(SegmentManager* manager, int point1Index, int point2Index,
                             QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

    int createdSegmentIndex() const { return m_segmentIndex; }

private:
    int m_point1Index;
    int m_point2Index;
    int m_segmentIndex;  // Index assigned after creation
};

/**
 * @class CreateArcSegmentCommand
 * @brief Command to create an arc segment through three points
 */
class CreateArcSegmentCommand : public TubeCommand {
public:
    CreateArcSegmentCommand(SegmentManager* manager,
                            int startIdx, int midIdx, int endIdx,
                            QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

    int createdSegmentIndex() const { return m_segmentIndex; }

private:
    int m_startIdx;
    int m_midIdx;
    int m_endIdx;
    int m_segmentIndex;
};

/**
 * @class CreateTangentArcCommand
 * @brief Command to create a tangent arc between two line endpoints
 */
class CreateTangentArcCommand : public TubeCommand {
public:
    CreateTangentArcCommand(SegmentManager* manager,
                            int point1Idx, int point2Idx, double bendRadius,
                            QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

    int createdSegmentIndex() const { return m_segmentIndex; }
    int createdMidPointIndex() const { return m_midPointIndex; }

private:
    int m_point1Idx;
    int m_point2Idx;
    double m_bendRadius;
    int m_segmentIndex;
    int m_midPointIndex;  // Arc's mid point (created automatically)
};

/**
 * @class RemoveSegmentCommand
 * @brief Command to remove a segment
 */
class RemoveSegmentCommand : public TubeCommand {
public:
    RemoveSegmentCommand(SegmentManager* manager, int segmentIndex,
                         QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

private:
    int m_segmentIndex;
    SegmentSnapshot m_segmentBackup;
};

// ============================================================
// Composite Commands
// ============================================================

/**
 * @class ClearAllCommand
 * @brief Command to clear all points and segments
 */
class ClearAllCommand : public TubeCommand {
public:
    ClearAllCommand(SegmentManager* manager, QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

private:
    std::vector<PointSnapshot> m_pointBackups;
    std::vector<SegmentSnapshot> m_segmentBackups;
};

// ============================================================
// Parameter Commands (for future TubeBuilder integration)
// ============================================================

/**
 * @class ChangeTubeParamsCommand
 * @brief Command to change tube parameters
 *
 * Note: This command works with TubeBuilder, not SegmentManager.
 * It's included here for completeness but requires TubeBuilder reference.
 */
class ChangeTubeParamsCommand : public QUndoCommand {
public:
    ChangeTubeParamsCommand(const TubeParams& oldParams, const TubeParams& newParams,
                            std::function<void(const TubeParams&)> applyFunc,
                            QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

private:
    TubeParams m_oldParams;
    TubeParams m_newParams;
    std::function<void(const TubeParams&)> m_applyFunc;
};

// ============================================================
// Multi-Tube Project Commands (RollCageProject)
// ============================================================

/**
 * @class AddTubeMemberCommand
 * @brief Command to add a new tube to the project
 */
class AddTubeMemberCommand : public QUndoCommand {
public:
    AddTubeMemberCommand(RollCageProject* project, const QString& tubeName,
                         QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

    int addedTubeId() const { return m_tubeId; }

private:
    RollCageProject* m_project;
    QString m_tubeName;
    int m_tubeId;
};

/**
 * @class RemoveTubeMemberCommand
 * @brief Command to remove a tube from the project
 */
class RemoveTubeMemberCommand : public QUndoCommand {
public:
    RemoveTubeMemberCommand(RollCageProject* project, int tubeId,
                            QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

private:
    RollCageProject* m_project;
    int m_tubeId;
    std::unique_ptr<TubeMember> m_tubeBackup;  // Stored copy for undo
};

/**
 * @class MoveCenterlinePointCommand
 * @brief Command to move a point in a TubeCenterline (with merging for drag)
 */
class MoveCenterlinePointCommand : public QUndoCommand {
public:
    MoveCenterlinePointCommand(TubeCenterline* centerline, int pointIndex,
                               double newX, double newY, double newZ,
                               QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

    int id() const override;
    bool mergeWith(const QUndoCommand* other) override;

private:
    TubeCenterline* m_centerline;
    int m_pointIndex;
    double m_oldX, m_oldY, m_oldZ;
    double m_newX, m_newY, m_newZ;

    static const int MERGE_ID_BASE = 2000;
};

/**
 * @class AddCenterlinePointCommand
 * @brief Command to add a point to a TubeCenterline
 */
class AddCenterlinePointCommand : public QUndoCommand {
public:
    AddCenterlinePointCommand(TubeCenterline* centerline,
                              double x, double y, double z,
                              QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

    int addedPointIndex() const { return m_pointIndex; }

private:
    TubeCenterline* m_centerline;
    double m_x, m_y, m_z;
    int m_pointIndex;
};

/**
 * @class RemoveCenterlinePointCommand
 * @brief Command to remove a point from a TubeCenterline
 */
class RemoveCenterlinePointCommand : public QUndoCommand {
public:
    RemoveCenterlinePointCommand(TubeCenterline* centerline, int pointIndex,
                                 QUndoCommand* parent = nullptr);

    void redo() override;
    void undo() override;

private:
    TubeCenterline* m_centerline;
    int m_pointIndex;
    double m_x, m_y, m_z;  // Backup for undo
    int m_pointType;       // Backup point type
};
