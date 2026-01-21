// libs/TubeCAD.Solver/include/TubeCAD/Solver/Sketch/ConstraintTypes.h
#pragma once

#include <string>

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
    Distance,        // Distance between two points
    Angle,           // Angle between two lines
    Radius,          // Radius of circle/arc
    Diameter         // Diameter of circle/arc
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
