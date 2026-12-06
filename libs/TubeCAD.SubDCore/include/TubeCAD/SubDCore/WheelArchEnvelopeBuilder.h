// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h
// Layer 1 parametric 4-Wheel Arch Swept Envelope builder (Q4: .cpp < 200 lines, < 15 ms, <= 0.50 mm).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SubDCore/ScanRoiMeshCleaner.h>

#include <Eigen/Core>

#include <array>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

/**
 * @brief Parametric suspension + steering parameters for 4 vehicle wheel-arch keep-out envelopes.
 *
 * Vehicle frame convention (mm):
 *   +X = longitudinal forward (front axle at +wheelbase/2, rear axle at -wheelbase/2)
 *   +Y = lateral left         (left wheels at +track/2, right wheels at -track/2)
 *   +Z = vertical up          (hub center at hubZMm, bump = +Z, rebound = -Z)
 */
struct WheelArchParams {
    double tireOdMm = 680.0;
    double tireWidthMm = 245.0;
    double bumpMm = 90.0;
    double reboundMm = 70.0;
    double frontSteerDeg = 35.0; // Max +/- steer angle in [0, 55] deg
    double rearSteerDeg = 0.0;   // Max +/- steer angle in [0, 55] deg
    double wheelbaseMm = 2600.0;
    double trackFrontMm = 1580.0;
    double trackRearMm = 1600.0;
    double hubZMm = 340.0;
    Eigen::Vector3d chassisOrigin = Eigen::Vector3d::Zero();
};

struct WheelArchEnvelope {
    std::string name; // "FL", "FR", "RL", "RR"
    Eigen::Vector3d hubCenter = Eigen::Vector3d::Zero();
    double steerDeg = 0.0;
    CleanTriMesh mesh;
    bool isClosedWatertight = false;
};

struct WheelArchBuildResult {
    bool ok = false;
    std::vector<WheelArchEnvelope> envelopes; // Always 4 envelopes (FL, FR, RL, RR) when ok == true
    std::string diagnosticCode;               // "ERR_INVALID_WHEEL_ARCH_PARAMS" on invalid input
    std::string errorMessage;
    double buildTimeMs = 0.0;
};

class WheelArchEnvelopeBuilder {
public:
    static WheelArchBuildResult buildFourWheelEnvelopes(const WheelArchParams& params);

    // Analytic helper: returns the 8 swept extreme tire corners at (+/-steerDeg, +bump / -rebound)
    // for a wheel at hubCenter (used for verification & bounding analysis).
    static std::array<Eigen::Vector3d, 8> computeExtremeCorners(
        const Eigen::Vector3d& hubCenter,
        double tireOdMm,
        double tireWidthMm,
        double bumpMm,
        double reboundMm,
        double steerDeg);
};

} // namespace TubeCAD::SubDCore
