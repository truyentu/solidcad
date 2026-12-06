// libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/OcctCadBoundaryMatcher.h
// Layer 2 headless OCCT/Eigen G0/G1 CAD Boundary Matching & Delete-and-Knit (INS-SF-02/F08, GB-SF-05).
// STRICT LAYER PURITY: ZERO Qt, ZERO VTK, EIGEN_MPL2_ONLY.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Core>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <cstdint>
#include <string>
#include <vector>

namespace TubeCAD::SurfaceBRep {

enum class CadMatchContinuity : uint8_t {
    G0 = 0, // Position continuity <= g0TolMm
    G1 = 1  // Position + tangent continuity <= g1TolDeg
};

struct CadBoundaryMatchOptions {
    CadMatchContinuity continuity = CadMatchContinuity::G1;
    double tangentStrength = 1.0;
    bool flipTangent = false;
    double g0TolMm = 0.05;
    double g1TolDeg = 1.0;
    int samplesPerEdge = 5;
    int maxIterations = 16;
    double regularizationWeight = 1e-3;
};

struct CadBoundaryMatchResult {
    bool ok = false;
    SubDCore::SubDCage matchedCage;
    double maxG0ErrorMm = 0.0;
    double meanG0ErrorMm = 0.0;
    double maxG1AngleDeg = 0.0;
    double meanG1AngleDeg = 0.0;
    bool meetsG0Tol = false;
    bool meetsG1Tol = false;
    std::string diagnosticCode;
    std::string errorMessage;
};

struct DeleteAndKnitOptions {
    double sewingToleranceMm = 1e-3;
    bool makeSolidIfClosed = true;
};

struct DeleteAndKnitResult {
    bool ok = false;
    TopoDS_Shape resultShape;
    bool isSolid = false;
    bool isBRepValid = false;
    bool hasGapWarning = false;
    double maxGapMm = 0.0;
    std::vector<Eigen::Vector3d> gapLocations3D;
    std::string diagnosticCode; // "WARN_CAD_MATCH_GAP" when gap exceeds sewingToleranceMm
    std::string errorMessage;
};

class OcctCadBoundaryMatcher {
public:
    // Fits open boundary vertex chain of cage onto targetEdge (and optional targetFace for G1 normal)
    // using Eigen SparseLU Gauss-Newton over exact OpenSubdiv Bfr limit stencils.
    static CadBoundaryMatchResult matchBoundaryG0G1(
        const SubDCore::SubDCage& cage,
        const std::vector<int>& borderVertexChain,
        const TopoDS_Edge& targetEdge,
        const TopoDS_Face& targetFace = TopoDS_Face(),
        const CadBoundaryMatchOptions& opts = {});

    // Deletes facesToDelete from hostShape and sews replacementShape with sewingToleranceMm.
    // Never forces a broken Solid: if open seam gap > sewingToleranceMm, emits WARN_CAD_MATCH_GAP + 3D gap coords.
    static DeleteAndKnitResult deleteAndKnit(
        const TopoDS_Shape& hostShape,
        const std::vector<TopoDS_Face>& facesToDelete,
        const TopoDS_Shape& replacementShape,
        const DeleteAndKnitOptions& opts = {});
};

} // namespace TubeCAD::SurfaceBRep
