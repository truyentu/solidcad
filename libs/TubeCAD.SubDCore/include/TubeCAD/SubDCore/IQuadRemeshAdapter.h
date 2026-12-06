// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/IQuadRemeshAdapter.h
// Layer 1 modular adapter interface for Auto Quad Wrap on open/closed scan meshes (K-REQ-04).
#pragma once

#include <TubeCAD/SubDCore/ScanRoiMeshCleaner.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include <string>

namespace TubeCAD::SubDCore {

struct QuadRemeshOptions {
    int targetFaces = 400;           // Desired final quad count (automatically /4 internally when pureQuad=true)
    double creaseAngleDeg = 35.0;    // < 0 disables crease detection
    bool alignToBoundaries = true;   // Align orientation/position fields to open shell borders
    bool pureQuad = true;            // Pure quad extraction (100% quads)
    bool deterministic = true;       // Reproducible extraction order
    bool extrinsic = true;
    int smoothIterations = 0;        // 0 = hand off reprojection to ShrinkWrapSolver; >0 uses ScanBvh
    bool fillSmallExtractedHoles = true; // Patch tiny internal holes punched by non-manifold cleanup
    int maxInternalHoleEdges = 8;
    int minCreaseChainEdges = 3;         // Minimum connected edges in a sharp crease chain (drops 1-2 edge scan noise)
    bool pruneShortCreaseSpurs = true;   // Prune 1-edge interior dead-end spurs off crease junctions
    // SF-S2 optional symmetry-plane orientation/position guide
    bool useSymmetryGuide = false;
    Eigen::Vector3d symOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d symNormal = Eigen::Vector3d::UnitX();
};

struct QuadRemeshResult {
    bool ok = false;
    SubDCage cage;
    CageTopologyStats stats;
    double quadRatio = 0.0;
    int creaseEdgeCount = 0;
    int internalHolesPatched = 0;
    double effectiveEdgeScaleMm = 0.0;
    double remeshTimeMs = 0.0;
    std::string errorMessage;
};

class IQuadRemeshAdapter {
public:
    virtual ~IQuadRemeshAdapter() = default;
    virtual std::string adapterName() const = 0;
    virtual QuadRemeshResult remesh(const CleanTriMesh& inputMesh,
                                    const QuadRemeshOptions& opts = {}) const = 0;
};

} // namespace TubeCAD::SubDCore
