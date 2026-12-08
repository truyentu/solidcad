// libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/OcctSubD3DCurveExtractor.h
// Layer 2 headless OCCT Sub-D Edge Chain -> C2 Cubic B-Spline TopoDS_Wire extractor (SF-28, GB-SF-W2-09).
// STRICT LAYER PURITY: ZERO Qt, ZERO VTK, EIGEN_MPL2_ONLY.
#pragma once

#include <TubeCAD/SubDCore/ISubDEvaluator.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Core>
#include <TopoDS_Wire.hxx>

#include <string>
#include <vector>

namespace TubeCAD::SurfaceBRep {

struct SubD3DCurveExtractOptions {
    int samplesPerEdge = 9;
    double approxTolMm = 0.005;
    double maxAllowedDeviationMm = 0.01;
    double hardCreaseThreshold = SubDCore::SubDCage::kHardCreaseSharpness; // >= 10.0
    double sharpBreakDeg = 35.0;
    SubDCore::BoundaryInterpolation boundaryMode = SubDCore::BoundaryInterpolation::EdgeAndCorner;
    int maxIsolationLevel = 2;
};

struct SubD3DCurveExtractResult {
    bool ok = false;
    TopoDS_Wire wire;
    bool isClosed = false;
    bool isBRepValid = false;
    int edgeCount = 0;
    double totalLengthMm = 0.0;
    double maxDeviationMm = 0.0;
    std::vector<SubDCore::EdgePair> orderedEdges;
    std::vector<int> sharpCornerVertexIndices;
    std::vector<Eigen::Vector3d> sharpCornerPoints3D;
    std::string diagnosticCode;
    std::string errorMessage;
};

class OcctSubD3DCurveExtractor {
public:
    // Orders connected cage edges (open chain or closed loop), evaluates exact Catmull-Clark limit
    // points via OpenSubdivEvaluator::evaluateBfrFace, splits at hard corners (>= 10.0 crease or
    // > sharpBreakDeg), fits C2 cubic B-Splines (<= 0.01 mm), and validates TopoDS_Wire via BRepCheck.
    static SubD3DCurveExtractResult extract(
        const SubDCore::SubDCage& cage,
        const std::vector<SubDCore::EdgePair>& edges,
        const SubD3DCurveExtractOptions& opts = {});
};

} // namespace TubeCAD::SurfaceBRep
