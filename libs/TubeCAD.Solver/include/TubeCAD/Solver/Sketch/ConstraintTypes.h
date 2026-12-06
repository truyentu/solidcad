// libs/TubeCAD.Solver/include/TubeCAD/Solver/Sketch/ConstraintTypes.h
#pragma once

#include <string>
#include <vector>

namespace TubeCAD::Solver {

/**
 * @brief Types of geometric constraints
 */
enum class ConstraintType {
    // Point constraints
    Coincident,      // Two points are at the same location
    Fixed,           // Point is fixed at specific coordinates

    // Line constraints
    Horizontal,      // Line is horizontal
    Vertical,        // Line is vertical
    Parallel,        // Two lines are parallel
    Perpendicular,   // Two lines are perpendicular
    Equal,           // Two entities have equal length/radius

    // Point-Line constraints
    PointOnLine,     // Point lies on line
    PointOnCircle,   // Point lies on circle

    // Tangent
    Tangent,         // Two curves are tangent

    // Dimensional constraints
    Distance,           // Distance between two points, point-line, parallel lines, or circle/arc rim
    Angle,              // Angle between two lines
    Radius,             // Radius of circle/arc
    Diameter,           // Diameter of circle/arc
    HorizontalDistance, // Signed ΔX projection along workplane U axis
    VerticalDistance,   // Signed ΔY projection along workplane V axis

    // Extended geometric relations (Stage B-1)
    Symmetric,          // Two points symmetric across an axis line (entity1=ptA, entity2=ptB, entity3=axisLine)
    Collinear,          // Two lines are parallel and collinear
    Concentric          // Two circles/arcs (or point + circle/arc) share the same center
};

/**
 * @brief Result of constraint solving
 */
struct ConstraintResult {
    bool solved = false;           // Was the system solved successfully?
    int dof = 0;                   // Degrees of freedom remaining
    std::string message;           // Error or status message

    enum class Status {
        OK,
        Underconstrained,
        Overconstrained,
        InconsistentConstraints,
        SolverError
    };
    Status status = Status::OK;
    bool usedSecondStageDiagnosis = false;
    std::vector<int> conflictingConstraintIds; // Deduplicated sorted solver constraint IDs
};

/**
 * @brief Types of sketch entities
 */
enum class EntityType {
    Point,
    Line,
    Circle,
    Arc
};

} // namespace TubeCAD::Solver
