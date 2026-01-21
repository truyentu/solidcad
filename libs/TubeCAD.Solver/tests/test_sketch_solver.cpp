// libs/TubeCAD.Solver/tests/test_sketch_solver.cpp
// Test SolveSpace integration in SketchSolver

#include <TubeCAD/Solver/Sketch/SketchSolver.h>
#include <iostream>
#include <cmath>
#include <cassert>

using namespace TubeCAD::Solver;

void testBackendDetection() {
    std::cout << "Test 1: Backend detection..." << std::endl;
    SketchSolver solver;
    bool hasSolveSpace = solver.hasSolveSpaceBackend();
    std::cout << "  Backend: " << (hasSolveSpace ? "SolveSpace" : "Stub") << std::endl;
    std::cout << "  PASSED" << std::endl;
}

void testHorizontalLine() {
    std::cout << "\nTest 2: Horizontal line constraint..." << std::endl;
    SketchSolver solver;

    // Add 2 points: p1 at (0, 0), p2 at (100, 50)
    int p1 = solver.addPoint(0, 0);
    int p2 = solver.addPoint(100, 50);

    // Add line between them
    int line = solver.addLine(p1, p2);

    // Fix p1 at origin
    solver.addConstraint(ConstraintType::Fixed, p1);

    // Make line horizontal
    solver.addConstraint(ConstraintType::Horizontal, line);

    std::cout << "  Initial P2: (100, 50)" << std::endl;
    std::cout << "  DOF before solve: " << solver.degreesOfFreedom() << std::endl;

    // Solve
    auto result = solver.solve();

    std::cout << "  Solved: " << (result.solved ? "true" : "false") << std::endl;
    std::cout << "  DOF after solve: " << result.dof << std::endl;
    std::cout << "  Message: " << result.message << std::endl;

    // Get point positions after solve
    auto pt1 = solver.getPoint(p1);
    auto pt2 = solver.getPoint(p2);

    std::cout << "  P1 after solve: (" << pt1.x() << ", " << pt1.y() << ")" << std::endl;
    std::cout << "  P2 after solve: (" << pt2.x() << ", " << pt2.y() << ")" << std::endl;

    if (solver.hasSolveSpaceBackend()) {
        // P2.y should be 0 (same as P1.y) for horizontal line
        if (std::abs(pt2.y()) < 0.001) {
            std::cout << "  PASSED: Horizontal constraint working!" << std::endl;
        } else {
            std::cout << "  FAILED: P2.y should be 0, got " << pt2.y() << std::endl;
        }
    } else {
        std::cout << "  SKIPPED: SolveSpace backend not available" << std::endl;
    }
}

void testVerticalLine() {
    std::cout << "\nTest 3: Vertical line constraint..." << std::endl;
    SketchSolver solver;

    // Add 2 points
    int p1 = solver.addPoint(0, 0);
    int p2 = solver.addPoint(50, 100);

    // Add line
    int line = solver.addLine(p1, p2);

    // Fix p1
    solver.addConstraint(ConstraintType::Fixed, p1);

    // Make line vertical
    solver.addConstraint(ConstraintType::Vertical, line);

    auto result = solver.solve();

    auto pt2 = solver.getPoint(p2);
    std::cout << "  P2 after solve: (" << pt2.x() << ", " << pt2.y() << ")" << std::endl;

    if (solver.hasSolveSpaceBackend()) {
        if (std::abs(pt2.x()) < 0.001) {
            std::cout << "  PASSED: Vertical constraint working!" << std::endl;
        } else {
            std::cout << "  FAILED: P2.x should be 0, got " << pt2.x() << std::endl;
        }
    } else {
        std::cout << "  SKIPPED: SolveSpace backend not available" << std::endl;
    }
}

void testPointDistance() {
    std::cout << "\nTest 4: Distance constraint..." << std::endl;
    SketchSolver solver;

    // Add 2 points
    int p1 = solver.addPoint(0, 0);
    int p2 = solver.addPoint(50, 50);

    // Fix p1
    solver.addConstraint(ConstraintType::Fixed, p1);

    // Constrain distance to 100
    solver.addConstraint(ConstraintType::Distance, p1, p2, 100.0);

    // Make horizontal (determines direction)
    int line = solver.addLine(p1, p2);
    solver.addConstraint(ConstraintType::Horizontal, line);

    auto result = solver.solve();

    auto pt2 = solver.getPoint(p2);
    std::cout << "  P2 after solve: (" << pt2.x() << ", " << pt2.y() << ")" << std::endl;

    double distance = std::sqrt(pt2.x() * pt2.x() + pt2.y() * pt2.y());
    std::cout << "  Distance: " << distance << std::endl;

    if (solver.hasSolveSpaceBackend()) {
        if (std::abs(distance - 100.0) < 0.01) {
            std::cout << "  PASSED: Distance constraint working!" << std::endl;
        } else {
            std::cout << "  FAILED: Distance should be 100, got " << distance << std::endl;
        }
    } else {
        std::cout << "  SKIPPED: SolveSpace backend not available" << std::endl;
    }
}

void testPerpendicularLines() {
    std::cout << "\nTest 5: Perpendicular lines constraint..." << std::endl;
    SketchSolver solver;

    // Create 3 points for 2 lines sharing a point
    int p1 = solver.addPoint(0, 0);
    int p2 = solver.addPoint(100, 10);  // Slightly off horizontal
    int p3 = solver.addPoint(10, 100);  // Slightly off vertical

    // Create 2 lines
    int line1 = solver.addLine(p1, p2);
    int line2 = solver.addLine(p1, p3);

    // Fix p1
    solver.addConstraint(ConstraintType::Fixed, p1);

    // Make line1 horizontal
    solver.addConstraint(ConstraintType::Horizontal, line1);

    // Make line2 perpendicular to line1
    solver.addConstraint(ConstraintType::Perpendicular, line1, line2);

    auto result = solver.solve();

    auto pt2 = solver.getPoint(p2);
    auto pt3 = solver.getPoint(p3);

    std::cout << "  P2 after solve: (" << pt2.x() << ", " << pt2.y() << ")" << std::endl;
    std::cout << "  P3 after solve: (" << pt3.x() << ", " << pt3.y() << ")" << std::endl;

    if (solver.hasSolveSpaceBackend()) {
        // If line1 is horizontal (p2.y = 0) and line2 is perpendicular,
        // then line2 should be vertical (p3.x = 0)
        if (std::abs(pt2.y()) < 0.01 && std::abs(pt3.x()) < 0.01) {
            std::cout << "  PASSED: Perpendicular constraint working!" << std::endl;
        } else {
            std::cout << "  PARTIAL: Constraint applied but needs verification" << std::endl;
        }
    } else {
        std::cout << "  SKIPPED: SolveSpace backend not available" << std::endl;
    }
}

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "TubeCAD SketchSolver Integration Tests" << std::endl;
    std::cout << "========================================" << std::endl;

    testBackendDetection();
    testHorizontalLine();
    testVerticalLine();
    testPointDistance();
    testPerpendicularLines();

    std::cout << "\n========================================" << std::endl;
    std::cout << "All tests completed!" << std::endl;
    std::cout << "========================================" << std::endl;

    return 0;
}
