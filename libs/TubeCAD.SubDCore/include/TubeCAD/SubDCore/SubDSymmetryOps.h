// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDSymmetryOps.h
// Layer 1 Live Symmetry engine: ICP/Datum symmetry plane mirror, centerline auto-weld & G1 lock.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Core>

#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

enum class SymmetryMode : uint8_t {
    MirrorDuplicate = 0,
    InternalSymmetry = 1
};

struct SymmetryPlaneSpec {
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d normal = Eigen::Vector3d::UnitX(); // Default YZ plane (X = 0)
    SymmetryMode mode = SymmetryMode::MirrorDuplicate;
    double weldToleranceMm = 0.50;
    bool lockG1Tangent = true;
    bool softClampCenterline = true;
};

struct SymmetryResult {
    bool ok = false;
    SubDCage symmetricCage;
    CageTopologyStats stats;
    int weldedVertexCount = 0;
    std::vector<int> centerlineVertexIndices;
    double maxCenterlineResidualMm = 0.0;
    double maxCenterlineG1Deg = 0.0;
    bool warnSymmetryWelded = false;
    std::string diagnosticCode; // "WARN_SYMMETRY_WELDED" when weldedVertexCount > 0
    std::string message;
    std::string errorMessage;
};

class SubDSymmetryOps {
public:
    static Eigen::Vector3d unitNormal(const SymmetryPlaneSpec& plane) noexcept;
    static double signedDistanceToPlane(const Eigen::Vector3d& p, const SymmetryPlaneSpec& plane) noexcept;
    static Eigen::Vector3d projectOntoPlane(const Eigen::Vector3d& p, const SymmetryPlaneSpec& plane) noexcept;
    static Eigen::Vector3d reflectPoint(const Eigen::Vector3d& p, const SymmetryPlaneSpec& plane) noexcept;

    // Soft-clamps a vertex drag so it never crosses the symmetry plane into self-intersection.
    static Eigen::Vector3d clampDragAcrossPlane(const Eigen::Vector3d& oldPos,
                                                const Eigen::Vector3d& candidatePos,
                                                const SymmetryPlaneSpec& plane,
                                                bool isCenterlineVertex = false,
                                                bool* outWasClamped = nullptr) noexcept;

    // Applies MirrorDuplicate or InternalSymmetry with centerline auto-weld (|d| <= weldTol) & G1 lock.
    static SymmetryResult applyLiveSymmetry(const SubDCage& inputCage,
                                            const SymmetryPlaneSpec& spec = {});

    // Enforces exact centerline symmetry & tangent G1 continuity (<= 0.1 deg) on an existing cage.
    // Returns max measured centerline G1 tangent deviation in degrees.
    static double enforceCenterlineG1(SubDCage& cage, const SymmetryPlaneSpec& spec);

    // Disables symmetry while keeping both halves as independent editable geometry.
    static SubDCage disableSymmetryKeepBothHalves(const SubDCage& symmetricCage);
};

} // namespace TubeCAD::SubDCore
