// libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/OcctCadG2CurvatureMatcher.h
// Layer 2 headless OCCT + Eigen MPL2 G2 Curvature Matcher (SF-28, GB-SF-W2-08, NEG-04).
// Uses OpenSubdivEvaluator (need2ndDerivs=true) + BRepLProp_SLProps(2) on 0/1/2-ring CVs.
// STRICT LAYER PURITY: ZERO Qt, ZERO VTK, EIGEN_MPL2_ONLY.
#pragma once

#include <TubeCAD/SubDCore/ISubDEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>

#include <string>
#include <vector>

namespace TubeCAD::SurfaceBRep {

struct CadG2MatchOptions {
    double g0TolMm = 0.05;
    double g1TolDeg = 0.5;
    double g2RelTol = 0.05;        // 5% relative normal curvature error
    double g2AbsTolInvMm = 0.002;  // 0.002 mm^-1 absolute fallback for near-zero curvature
    double wG0 = 100.0;
    double wG1 = 20.0;
    double wG2 = 4.0;
    double wFair = 1e-3;
    int samplesPerEdge = 5;
    int maxIterations = 24;
    bool flipTangent = false;
    bool respectPinned = true;
    SubDCore::BoundaryInterpolation boundaryMode = SubDCore::BoundaryInterpolation::EdgeAndCorner;
};

struct CadG2MatchResult {
    bool ok = false;
    SubDCore::SubDCage matchedCage;
    double maxG0ErrorMm = 0.0;
    double meanG0ErrorMm = 0.0;
    double maxG1AngleDeg = 0.0;
    double meanG1AngleDeg = 0.0;
    double maxG2RelError = 0.0;
    double meanG2RelError = 0.0;
    double maxG2AbsDiffInvMm = 0.0;
    bool meetsG0Tol = false;
    bool meetsG1Tol = false;
    bool meetsG2Tol = false;
    bool underconstrainedRing = false; // true when < 2 free interior rings -> WARN_G2_UNDERCONSTRAINED_RING
    int iterations = 0;
    int ring0Count = 0;
    int ring1Count = 0;
    int ring2Count = 0;
    std::string diagnosticCode; // "WARN_G2_UNDERCONSTRAINED_RING" | "WARN_CAD_MATCH_GAP" | "ERR_G2_INVALID_INPUT"
    std::string errorMessage;
};

class OcctCadG2CurvatureMatcher {
public:
    // Fits borderVertexChain (0/1/2-ring CVs) of cage to targetEdge/targetFace with G0/G1/G2 continuity.
    // Emits WARN_G2_UNDERCONSTRAINED_RING and degrades cleanly to G1+ when cage lacks a free 2-ring.
    static CadG2MatchResult matchBoundaryG2(
        const SubDCore::SubDCage& cage,
        const std::vector<int>& borderVertexChain,
        const TopoDS_Edge& targetEdge,
        const TopoDS_Face& targetFace,
        const CadG2MatchOptions& opts = {});
};

} // namespace TubeCAD::SurfaceBRep
