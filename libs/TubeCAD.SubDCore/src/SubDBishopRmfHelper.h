// libs/TubeCAD.SubDCore/src/SubDBishopRmfHelper.h
// Private Layer 1 Double-Reflection Bishop Rotation-Minimizing Frame (RMF) helper for SubDCageDeformers.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <Eigen/Core>

#include <vector>

namespace TubeCAD::SubDCore::Detail {

struct RmfSample {
    double arcS = 0.0;
    Eigen::Vector3d pos = Eigen::Vector3d::Zero();
    Eigen::Vector3d T = Eigen::Vector3d::UnitX();
    Eigen::Vector3d R = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d S = Eigen::Vector3d::UnitY();
};

bool buildBishopRmfTable(const std::vector<Eigen::Vector3d>& rawCurve,
                         const Eigen::Vector3d& initUpHint,
                         std::vector<RmfSample>& outSamples,
                         double& outMaxTwistJumpDeg);

void evaluateRmfAtArcLength(const std::vector<RmfSample>& table,
                            double s,
                            Eigen::Vector3d& outPos,
                            Eigen::Vector3d& outR,
                            Eigen::Vector3d& outS) noexcept;

} // namespace TubeCAD::SubDCore::Detail
