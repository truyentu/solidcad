// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDDimensionSolver.h
// Layer 1 pure C++17 + Eigen3 Dimension-Driven Sub-D parametric solver (SF-31):
// VertexDistanceMm, EdgeLengthMm, PlaneOffsetMm, EdgeAngleDeg via Gauss-Newton + Harmonic Laplacian.
// Respects pinnedVertices & SymmetryPlaneSpec; rejects overconstrained systems with 0 cage mutation.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>

#include <Eigen/Core>

#include <cstdint>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

enum class SubDDimConstraintKind : uint8_t {
    VertexDistanceMm = 0, // ||P[vA] - P[vB]|| == targetValue (mm)
    EdgeLengthMm = 1,     // ||P[vA] - P[vB]|| == targetValue (mm)
    PlaneOffsetMm = 2,    // (P[vi] - planeOrigin) . unit(planeNormal) == targetValue (mm)
    EdgeAngleDeg = 3      // angle(P[vB] - P[vA], P[vD] - P[vC]) == targetValue (deg in (0, 180))
};

struct SubDDimensionConstraint {
    int id = 0;
    SubDDimConstraintKind kind = SubDDimConstraintKind::EdgeLengthMm;
    int vA = -1;
    int vB = -1;
    int vC = -1; // Second edge start for EdgeAngleDeg
    int vD = -1; // Second edge end for EdgeAngleDeg
    std::vector<int> vertexIndices; // Target vertices for PlaneOffsetMm
    Eigen::Vector3d planeOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d planeNormal = Eigen::Vector3d::UnitZ();
    double targetValue = 0.0; // mm for distance/length/offset; deg for EdgeAngleDeg
    double weight = 1.0;
};

struct SubDDimensionSolveOptions {
    int maxIterations = 30;
    double distTolMm = 0.01;
    double angleTolDeg = 0.05;
    double wLaplacian = 1e-2;
    double wAnchor = 1e-4;
    double lmDamping = 1e-5;
    bool respectPinned = true;
    bool useSymmetryPlane = false;
    SymmetryPlaneSpec symmetryPlane;
    bool useIterativeCgSolver = false; // Mirrors __EMSCRIPTEN__ CG solver path on Desktop for parity tests
};

struct SubDDimensionSolveResult {
    bool ok = false;
    SubDCage solvedCage;
    double maxDistResidualMm = 0.0;
    double maxAngleResidualDeg = 0.0;
    int iterations = 0;
    std::string diagnosticCode; // "ERR_SUBD_DIM_OVERCONSTRAINED" or "ERR_SUBD_DIM_INVALID"
    std::vector<int> conflictingConstraintIds;
    std::string errorMessage;
};

class SubDDimensionSolver {
public:
    static SubDDimensionSolveResult solve(const SubDCage& inputCage,
                                          const std::vector<SubDDimensionConstraint>& constraints,
                                          const SubDDimensionSolveOptions& opts = {});
};

} // namespace TubeCAD::SubDCore
