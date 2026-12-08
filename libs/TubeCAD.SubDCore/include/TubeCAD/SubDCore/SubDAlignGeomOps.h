// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDAlignGeomOps.h
// Layer 1 pure C++17 + Eigen3 geometric alignment operators for Sub-D cages (SF-10):
// Collinear, Parallel, Perpendicular & Equal Length via sparse least-squares with Pin protection.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Core>

#include <cstdint>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

struct AlignCollinearOptions {
    bool useEndpointsLine = false; // false = PCA best-fit line; true = line through first & last vertex
    bool uniformSpacing = false;
    bool respectPinned = true;
    bool useSymmetryPlane = false;
    SymmetryPlaneSpec symmetryPlane;
};

struct AlignGeomOptions {
    bool respectPinned = true;
    int maxIterations = 25;
    double distTolMm = 0.01;
    double angleTolDeg = 0.01;
    bool useSymmetryPlane = false;
    SymmetryPlaneSpec symmetryPlane;
    bool useIterativeCgSolver = false; // Mirrors __EMSCRIPTEN__ CG solver path on Desktop for parity tests
};

enum class EqualLengthMode : uint8_t {
    Mean = 0,
    ReferenceFirst = 1,
    TargetMm = 2
};

struct AlignGeomResult {
    bool ok = false;
    int movedVertexCount = 0;
    int iterations = 0;
    double maxResidualMm = 0.0;
    double maxAngleErrorDeg = 0.0;
    std::string diagnosticCode; // "ERR_ALIGN_DEGENERATE_EDGE" or "ERR_ALIGN_OVERCONSTRAINED"
    std::string errorMessage;
};

class SubDAlignGeomOps {
public:
    static AlignGeomResult alignCollinear(SubDCage& cage,
                                          const std::vector<int>& vertices,
                                          const AlignCollinearOptions& opts = {});

    static AlignGeomResult alignParallel(SubDCage& cage,
                                         EdgePair refEdge,
                                         const std::vector<EdgePair>& targetEdges,
                                         const AlignGeomOptions& opts = {});

    static AlignGeomResult alignPerpendicular(SubDCage& cage,
                                              EdgePair refEdge,
                                              const std::vector<EdgePair>& targetEdges,
                                              const AlignGeomOptions& opts = {});

    static AlignGeomResult alignEqualLength(SubDCage& cage,
                                            const std::vector<EdgePair>& edges,
                                            EqualLengthMode mode = EqualLengthMode::Mean,
                                            double explicitLengthMm = 0.0,
                                            const AlignGeomOptions& opts = {});
};

} // namespace TubeCAD::SubDCore
