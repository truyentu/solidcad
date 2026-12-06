// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/ShrinkWrapSolver.h
// Layer 1 pure C++17 + Eigen3 (EIGEN_MPL2_ONLY) open-shell-safe Gauss-Newton Shrink Wrap solver.
#pragma once

#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/ISubDEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>

#include <Eigen/Core>

#include <memory>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

enum class SparseSolverKind : uint8_t {
    ConjugateGradient = 0, // Warm-started Eigen::ConjugateGradient (EIGEN_MPL2_ONLY)
    SparseLU = 1           // Direct Eigen::SparseLU (EIGEN_MPL2_ONLY)
};

struct ShrinkWrapOptions {
    int maxIterations = 5;
    int samplesPerFaceAxis = 3;
    int maxIsolationLevel = 2;
    BoundaryInterpolation boundaryMode = BoundaryInterpolation::EdgeAndCorner;
    double maxNormalAngleDeg = 60.0;
    double maxSearchDistMm = 15.0;
    double holeRimExcludeRadiusMm = 1.5;
    double wPointToPlane = 1.0;
    double wTangentAnchor = 0.08;
    double wBoundaryFairing = 0.25;
    double wThinPlate = 0.04;
    double lmDamping = 1e-3;
    bool bakeLevel1Offset = false;
    int level1Iterations = 5;
    SparseSolverKind solverKind = SparseSolverKind::ConjugateGradient;
    // Optional pre-identified interior scan hole-rim boundary edges/points to exclude from suction
    std::vector<Eigen::Vector3d> interiorHoleRimPoints;
    // SF-S2 Hybrid Pin / Free-Pull, Smooth-Fit slider & Live Symmetry G1 extensions
    bool respectPinFreePull = true;
    double pinWeight = 2.0;          // Higher attraction weight for pinnedVertices
    double smoothFitRatio = -1.0;    // [0..1] modulates wThinPlate/wBoundaryFairing; < 0 keeps explicit weights
    bool useSymmetryPlane = false;
    SymmetryPlaneSpec symmetryPlane;
};

struct SignedDeviationMap {
    std::vector<double> perSampleSignedMm;
    std::vector<Eigen::Vector3d> samplePositions;
    double rmsMm = 0.0;
    double p95Mm = 0.0;
    double p99Mm = 0.0;
    double maxMm = 0.0;
    double minSignedMm = 0.0;
    double maxSignedMm = 0.0;
    int validSampleCount = 0;
};

struct ShrinkWrapIterationStat {
    int iteration = 0;
    int validSamples = 0;
    int rejectedAngleSamples = 0;
    int rejectedHoleRimSamples = 0;
    int rejectedDistSamples = 0;
    double rmsErrorMm = 0.0;
    double maxErrorMm = 0.0;
    double solveTimeMs = 0.0;
};

struct ShrinkWrapResult {
    bool ok = false;
    SubDCage fittedCage;
    double initialRmsErrorMm = 0.0;
    double finalRmsErrorMm = 0.0;
    double finalMaxErrorMm = 0.0;
    double boundaryShrinkRatio = 0.0; // (areaBefore - areaAfter) / areaBefore
    int validFinalSampleCount = 0;
    double totalTimeMs = 0.0;
    double totalSolveTimeMs = 0.0;
    SignedDeviationMap deviationMap;
    std::vector<ShrinkWrapIterationStat> history;
    std::string errorMessage;
};

class ShrinkWrapSolver {
public:
    static ShrinkWrapResult solve(
        const SubDCage& initialCage,
        const std::shared_ptr<const Scan::ScanBvh>& targetBvh,
        const ShrinkWrapOptions& opts = {});

    // Helper: detect interior scan hole-rim points from a ScanBvh mesh (excluding the longest outer loop)
    static std::vector<Eigen::Vector3d> detectInteriorHoleRimPoints(
        const Scan::ImmutableRawMesh& mesh,
        double weldTolMm = 1e-3);
};

} // namespace TubeCAD::SubDCore
