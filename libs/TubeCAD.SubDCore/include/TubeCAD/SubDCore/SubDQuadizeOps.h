// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDQuadizeOps.h
// Layer 1 pure C++17 + Eigen3 mixed tri/ngon -> 100% quad manifold converter (SF-22).
// Preserves edgeCreases, faceBoundaryGroups, edgeBoundaryTags, pinnedVertices & freePullVertices.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>

#include <string>

namespace TubeCAD::SubDCore {

struct QuadizeOptions {
    bool allowBreakHardCreases = false;
    bool allowCrossBoundaryGroups = false;
    double maxDihedralAngleDeg = 45.0; // Max angle between two triangles paired in Phase 1
    double minQuadAngleDeg = 20.0;     // Reject degenerate paired quads sharper than this
};

struct QuadizeResult {
    bool ok = false;
    SubDCage cage;
    CageTopologyStats stats;
    int inputNonQuadCount = 0;
    int pairedTriangleQuads = 0;
    bool usedPhase2Subdivision = false;
    int preservedCreaseEdges = 0;
    int preservedPinnedCount = 0;
    std::string diagnosticCode;
    std::string errorMessage;
};

class SubDQuadizeOps {
public:
    static QuadizeResult quadizeCage(const SubDCage& input, const QuadizeOptions& opts = {});
};

} // namespace TubeCAD::SubDCore
