// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/KeepOutClearanceEngine.h
// Layer 1 Unified Keep-Out ScanBvh clearance checker + stencil-based Auto Push-Out solver.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/ScanRoiMeshCleaner.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>

#include <Eigen/Core>

#include <memory>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

struct KeepOutSourceMesh {
    std::string name;
    std::shared_ptr<const Scan::ImmutableRawMesh> rawMesh; // Optional direct STL source
    CleanTriMesh triMesh;                                  // Optional tube/solid/wheel-arch source
    bool isClosedObstacle = true;                          // Enables signed penetration depth (< 0 inside)
};

struct KeepOutQueryOptions {
    double minClearanceMm = 10.0;
    bool includeThickness = true;
    double inwardThicknessMm = 2.5;
};

struct KeepOutQueryResult {
    bool ok = false;
    std::vector<double> perVertexSignedDistMm;
    std::vector<double> perVertexEffectiveClearanceMm; // c_eff = d_signed - t_inward
    std::vector<int> violatingVertices;
    double minEffectiveClearanceMm = 0.0;
    double queryTimeMs = 0.0;
    bool warnKeepOutClearance = false;
    std::string diagnosticCode; // "WARN_KEEPOUT_CLEARANCE" when violatingVertices non-empty
    std::string errorMessage;
};

struct PinchedVertexInfo {
    int vertexIndex = -1;
    double remainingDeficitMm = 0.0;
};

struct AutoPushOutOptions {
    double minClearanceMm = 10.0;
    bool includeThickness = true;
    double inwardThicknessMm = 2.5;
    double smoothWeight = 0.15;
    bool respectPinnedVertices = true;
    int maxIterations = 12;
};

struct AutoPushOutResult {
    bool ok = false;
    SubDCage pushedCage;
    CageTopologyStats stats;
    double minClearanceBeforeMm = 0.0;
    double minClearanceAfterMm = 0.0;
    double maxDisplacementMm = 0.0;
    int movedVertexCount = 0;
    int oneRingFoldCount = 0;
    bool warnPushOutPinched = false;
    std::vector<PinchedVertexInfo> pinchedVertices;
    std::string diagnosticCode; // "WARN_PUSHOUT_PINCHED" when trapped between opposing keep-outs
    std::string errorMessage;
    double solveTimeMs = 0.0;
};

class KeepOutClearanceEngine {
public:
    bool buildUnifiedBvh(const std::vector<KeepOutSourceMesh>& sources,
                         const std::vector<WheelArchEnvelope>& wheelEnvelopes = {},
                         std::string* errorOut = nullptr);

    bool isReady() const noexcept;
    size_t obstacleTriangleCount() const noexcept;
    std::shared_ptr<const Scan::ScanBvh> unifiedBvh() const noexcept { return m_bvh; }

    // Queries effective clearance c_eff(v) = d_signed(P_v) - t_inward (< 5 ms target / < 10 ms limit).
    KeepOutQueryResult queryClearance(const SubDCage& cage,
                                      const KeepOutQueryOptions& opts = {}) const;

    // Local inverse-stencil Auto Push-Out solver achieving min(dist - t) >= minClearance - 0.05 mm
    // with 0 1-ring folds and 2-sided pinch detection (WARN_PUSHOUT_PINCHED).
    AutoPushOutResult autoPushOut(const SubDCage& cage,
                                  const AutoPushOutOptions& opts = {}) const;

private:
    std::shared_ptr<const Scan::ImmutableRawMesh> m_unifiedMesh;
    std::shared_ptr<const Scan::ScanBvh> m_bvh;
    std::vector<uint8_t> m_triIsClosed;
};

} // namespace TubeCAD::SubDCore
