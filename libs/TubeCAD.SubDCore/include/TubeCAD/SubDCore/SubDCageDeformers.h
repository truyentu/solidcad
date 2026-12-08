// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDCageDeformers.h
// Layer 1 pure C++17 + Eigen3 Sub-D control cage deformers (SF-22):
// Bend, Twist, Taper, Hinge (100% quad manifold) & Curve Deform (Bishop RMF).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Core>

#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

struct BendDeformOptions {
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d spineAxis = Eigen::Vector3d::UnitX();
    Eigen::Vector3d bendDir = Eigen::Vector3d::UnitZ();
    double angleDeg = 90.0;
    bool useBounds = false;
    double minBoundMm = 0.0;
    double maxBoundMm = 100.0;
    bool respectPinned = true;
};

struct TwistDeformOptions {
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d twistAxis = Eigen::Vector3d::UnitZ();
    double totalAngleDeg = 45.0;
    bool useBounds = false;
    double minBoundMm = 0.0;
    double maxBoundMm = 100.0;
    bool smoothFalloff = false;
    bool respectPinned = true;
};

struct TaperDeformOptions {
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d taperAxis = Eigen::Vector3d::UnitZ();
    double startScale = 1.0;
    double endScale = 0.6;
    bool useBounds = false;
    double minBoundMm = 0.0;
    double maxBoundMm = 100.0;
    bool respectPinned = true;
};

struct HingeDeformOptions {
    std::vector<int> faceIndices;
    Eigen::Vector3d hingeP0 = Eigen::Vector3d::Zero();
    Eigen::Vector3d hingeP1 = Eigen::Vector3d::UnitY();
    double angleDeg = 90.0;
    int steps = 3;
    bool rotateOnly = false;
};

struct CurveDeformOptions {
    std::vector<Eigen::Vector3d> curvePoints;
    Eigen::Vector3d sourceOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d sourceAxis = Eigen::Vector3d::UnitX();
    Eigen::Vector3d sourceUp = Eigen::Vector3d::UnitZ();
    bool fitFullCurveLength = true;
    double startOffsetMm = 0.0;
    bool respectPinned = true;
};

struct CageDeformResult {
    bool ok = false;
    SubDCage cage;
    CageTopologyStats stats;
    double maxTwistJumpDeg = 0.0; // Reported by deformAlongCurve (Bishop RMF continuity diagnostic)
    std::string diagnosticCode;   // ERR_DEFORM_DEGENERATE_SCALE / ERR_DEFORM_INVALID_PARAMS / ERR_DEFORM_INVALID_CURVE
    std::string errorMessage;
};

class SubDCageDeformers {
public:
    static CageDeformResult deformBend(const SubDCage& input, const BendDeformOptions& opts = {});
    static CageDeformResult deformTwist(const SubDCage& input, const TwistDeformOptions& opts = {});
    static CageDeformResult deformTaper(const SubDCage& input, const TaperDeformOptions& opts = {});
    static CageDeformResult deformHinge(const SubDCage& input, const HingeDeformOptions& opts);
    static CageDeformResult deformAlongCurve(const SubDCage& input, const CurveDeformOptions& opts);
};

} // namespace TubeCAD::SubDCore
