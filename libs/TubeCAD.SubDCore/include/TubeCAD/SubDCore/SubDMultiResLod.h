// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDMultiResLod.h
// Layer 1 pure C++17 + Eigen3 Multi-Resolution Local-Frame Darboux LOD (SF-24, L0 <-> L1 <-> L2).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/ISubDEvaluator.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Core>

#include <memory>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

struct LocalFrameDelta {
    int vertexIndex = -1;
    Eigen::Vector3d localUvnMm = Eigen::Vector3d::Zero(); // (du, dv, dn) in local Darboux frame
};

struct MultiResLodLevel {
    int level = 1; // Strictly 1 or 2 (SF-24b EXCLUDE prohibits LOD 3-4)
    std::vector<LocalFrameDelta> sparseDeltas; // Stored only where |localUvnMm| > sparseThresholdMm
};

struct MultiResLodHierarchy {
    SubDCage baseCage;               // L0 authoritative control cage
    int activeEditLevel = 0;         // 0, 1, or 2
    std::vector<MultiResLodLevel> levels;
};

struct DarbouxFrame {
    Eigen::Vector3d tu = Eigen::Vector3d::UnitX();
    Eigen::Vector3d tv = Eigen::Vector3d::UnitY();
    Eigen::Vector3d n = Eigen::Vector3d::UnitZ();
};

struct MultiResLodOptions {
    static constexpr int kMaxAllowedLevel = 2;
    static constexpr int kDefaultMaxQuadBudget = 8000;

    int maxQuadBudget = kDefaultMaxQuadBudget;
    BoundaryInterpolation boundaryMode = BoundaryInterpolation::EdgeAndCorner;
    double sparseThresholdMm = 1e-10; // Prunes untouched zeros while guaranteeing <= 1e-9 mm round-trip
};

struct MultiResLodResult {
    bool ok = false;
    SubDCage cage;
    CageTopologyStats stats;
    int level = 0;
    size_t storedDeltaCount = 0;
    double maxRoundTripErrorMm = 0.0;
    double rmsBeforeMm = 0.0;
    double rmsAfterMm = 0.0;
    std::string diagnosticCode; // "ERR_LOD_FACE_BUDGET_EXCEEDED" when level > 2 or predicted quads > budget
    std::string errorMessage;
};

class SubDMultiResLod {
public:
    // Predicts face count after subdividing baseCage uniformly to targetLevel (0, 1, or 2).
    static size_t predictFaceCount(const SubDCage& baseCage, int targetLevel) noexcept;

    // Deterministic per-vertex Darboux frame (tu, tv, n):
    // n = area-weighted face normal, tu = projection of lowest-index neighbor edge, tv = n x tu.
    static std::vector<DarbouxFrame> computeVertexLocalFrames(const SubDCage& cage);

    // Reconstructs world-space SubDCage at targetLevel (0, 1, or 2) from L0 + local-frame deltas.
    static MultiResLodResult reconstructLevel(const MultiResLodHierarchy& hierarchy,
                                              int targetLevel,
                                              const MultiResLodOptions& opts = {});

    // Encodes world-space edited cage at targetLevel (1 or 2) into sparse local Darboux deltas.
    static MultiResLodResult encodeDetailsFromWorld(MultiResLodHierarchy& hierarchy,
                                                    int targetLevel,
                                                    const SubDCage& editedWorldCage,
                                                    const MultiResLodOptions& opts = {});

    // Runs ShrinkWrapSolver at targetLevel (1 or 2) and bakes the residual into sparse Darboux deltas.
    static MultiResLodResult bakeShrinkWrapToLod(MultiResLodHierarchy& hierarchy,
                                                 int targetLevel,
                                                 const std::shared_ptr<const Scan::ScanBvh>& targetBvh,
                                                 const ShrinkWrapOptions& shrinkWrapOpts = {},
                                                 const MultiResLodOptions& lodOpts = {});

    // Clears stored detail levels >= fromLevel (default 1 clears L1 & L2) and clamps activeEditLevel.
    static void clearLod(MultiResLodHierarchy& hierarchy, int fromLevel = 1);
};

} // namespace TubeCAD::SubDCore
