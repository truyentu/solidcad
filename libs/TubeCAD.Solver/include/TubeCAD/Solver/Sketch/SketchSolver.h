// libs/TubeCAD.Solver/include/TubeCAD/Solver/Sketch/SketchSolver.h
#pragma once

#include "ConstraintTypes.h"
#include <TubeCAD/Geometry/Math/Point3.h>
#include <vector>
#include <memory>

namespace TubeCAD::Solver {

/**
 * @brief 2D Sketch constraint solver
 *
 * Provides interface for solving geometric constraints.
 * When TUBECAD_HAS_SOLVESPACE is defined, uses SolveSpace library.
 * Otherwise uses a stub implementation.
 */
class SketchSolver {
public:
    SketchSolver();
    ~SketchSolver();

    // Non-copyable
    SketchSolver(const SketchSolver&) = delete;
    SketchSolver& operator=(const SketchSolver&) = delete;

    // Movable
    SketchSolver(SketchSolver&&) noexcept;
    SketchSolver& operator=(SketchSolver&&) noexcept;

    // === Entity Management ===

    /**
     * @brief Add a point entity
     * @param x X coordinate
     * @param y Y coordinate
     * @return Entity ID
     */
    int addPoint(double x, double y);

    /**
     * @brief Add a line entity
     * @param startPointId ID of start point
     * @param endPointId ID of end point
     * @return Entity ID
     */
    int addLine(int startPointId, int endPointId);

    /**
     * @brief Add a circle entity
     * @param centerPointId ID of center point
     * @param radius Circle radius
     * @return Entity ID
     */
    int addCircle(int centerPointId, double radius);

    /**
     * @brief Add an arc entity
     * @param centerPointId ID of center point
     * @param startPointId ID of start point on arc
     * @param endPointId ID of end point on arc
     * @return Entity ID
     */
    int addArc(int centerPointId, int startPointId, int endPointId);

    // === Constraint Management ===

    /**
     * @brief Add a constraint
     * @param type Constraint type
     * @param entity1 First entity ID
     * @param entity2 Second entity ID (optional, -1 if not used)
     * @param value Constraint value (for dimensional constraints)
     * @return Constraint ID
     */
    int addConstraint(ConstraintType type, int entity1, int entity2 = -1, double value = 0.0);

    /**
     * @brief Add a 3-entity or flagged constraint (e.g. Symmetric across axis, Min/Max rim distance)
     */
    int addConstraint3(ConstraintType type, int entity1, int entity2 = -1,
                       int entity3 = -1, double value = 0.0, int flags = 0);

    /**
     * @brief Inject a raw SolveSpace constraint type code (for process-safety / fatal-error tests)
     */
    int addRawSlvsConstraintForTest(int rawSlvsType, int entity1, int entity2 = -1, double value = 0.0);

    /**
     * @brief Remove a constraint
     * @param constraintId ID of constraint to remove
     */
    void removeConstraint(int constraintId);

    /**
     * @brief Remove an entity and all its constraints
     * @param entityId ID of entity to remove
     */
    void removeEntity(int entityId);

    // === Solving ===

    /**
     * @brief Solve the constraint system
     * @return Result containing success status and DOF
     */
    ConstraintResult solve();

    // === Results ===

    /**
     * @brief Get point coordinates after solving
     * @param pointId ID of point
     * @return Point coordinates (z = 0 for 2D)
     */
    Geometry::Point3 getPoint(int pointId) const;
    void setPoint(int pointId, double x, double y);

    /**
     * @brief Get radius after solving
     * @param circleId ID of circle or arc
     * @return Radius value
     */
    double getRadius(int circleId) const;
    double getCircleRadius(int circleId) const { return getRadius(circleId); }
    void setRadius(int circleId, double radius);

    // === State ===

    /**
     * @brief Get current degrees of freedom
     */
    int degreesOfFreedom() const;

    /**
     * @brief Check if solver has SolveSpace backend
     */
    bool hasSolveSpaceBackend() const;

    /**
     * @brief Clear all entities and constraints
     */
    void clear();

    /**
     * @brief Get number of entities
     */
    int entityCount() const;

    /**
     * @brief Get number of constraints
     */
    int constraintCount() const;

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace TubeCAD::Solver
