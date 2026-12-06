// libs/TubeCAD.SubDCore/src/WheelArchEnvelopeBuilder.cpp
// Layer 1 parametric 4-Wheel Arch Swept Envelope builder (Q4: HARD LIMIT < 200 lines!).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

namespace TubeCAD::SubDCore {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
constexpr double kDegToRad = kPi / 180.0;

double wrapAnglePi(double a) noexcept
{
    while (a > kPi) a -= kTwoPi;
    while (a < -kPi) a += kTwoPi;
    return a;
}

double rectRadiusAt(double L, double h, double psi) noexcept
{
    return std::min(L / std::max(std::abs(std::cos(psi)), 1e-12),
                    h / std::max(std::abs(std::sin(psi)), 1e-12));
}

// Closed-form radial outer envelope of rectangle [-L,L]x[-h,h] swept over [-thetaMax, +thetaMax].
double sweptRectRadiusAt(double L, double h, double thetaMax, double phi) noexcept
{
    double rBest = std::max(rectRadiusAt(L, h, phi - thetaMax), rectRadiusAt(L, h, phi + thetaMax));
    const double alpha = std::atan2(h, L);
    const double rCorner = std::hypot(L, h);
    for (double ca : {alpha, -alpha, kPi - alpha, -kPi + alpha}) {
        if (std::abs(wrapAnglePi(phi - ca)) <= thetaMax + 1e-9) rBest = std::max(rBest, rCorner);
    }
    return rBest;
}

std::vector<double> buildRingAngles(double R, double h, double thetaMax)
{
    constexpr int kUniform = 32;
    std::vector<double> phis;
    phis.reserve(kUniform + 18);
    for (int i = 0; i < kUniform; ++i) phis.push_back(kTwoPi * static_cast<double>(i) / kUniform);
    const double alpha = std::atan2(h, R);
    for (double ca : {alpha, -alpha, kPi - alpha, -kPi + alpha, 0.5 * kPi, -0.5 * kPi}) {
        for (double dt : {-thetaMax, 0.0, thetaMax}) {
            double a = std::fmod(ca + dt, kTwoPi);
            if (a < 0.0) a += kTwoPi;
            phis.push_back(a);
        }
    }
    std::sort(phis.begin(), phis.end());
    std::vector<double> uniq;
    for (double a : phis) {
        if (uniq.empty() || (a - uniq.back()) > 1e-4) uniq.push_back(a);
    }
    if (uniq.size() >= 2ULL && (kTwoPi - uniq.back() + uniq.front()) <= 1e-4) uniq.pop_back();
    return uniq;
}

WheelArchEnvelope buildSingleWheel(const std::string& name, const Eigen::Vector3d& hub,
                                   double R, double h, double bump, double rebound, double steerDeg)
{
    WheelArchEnvelope env;
    env.name = name;
    env.hubCenter = hub;
    env.steerDeg = steerDeg;

    const double thetaMax = std::abs(steerDeg) * kDegToRad;
    const std::vector<double> phis = buildRingAngles(R, h, thetaMax);
    const int nPhi = static_cast<int>(phis.size());

    struct Slice { double z; double L; };
    std::vector<Slice> slices;
    constexpr int kCapRings = 6;
    // Include b=0 (bottom tread footprint at z_bot) & b=pi/2 (top tread footprint at z_top)
    // so top/bottom tire shoulders (+/-W/2 swept by +/-steerDeg) are enclosed with 0 undercut!
    for (int i = 0; i <= kCapRings; ++i) {
        const double b = 0.5 * kPi * static_cast<double>(i) / kCapRings;
        slices.push_back({hub.z() - rebound - R * std::cos(b), std::max(0.05, R * std::sin(b))});
    }
    if (bump + rebound > 1e-3) slices.push_back({hub.z() + bump, R});
    for (int i = 1; i <= kCapRings; ++i) {
        const double b = 0.5 * kPi * static_cast<double>(i) / kCapRings;
        slices.push_back({hub.z() + bump + R * std::sin(b), std::max(0.05, R * std::cos(b))});
    }

    const int nRings = static_cast<int>(slices.size());
    env.mesh.vertices.reserve(static_cast<size_t>(nRings * nPhi + 2));
    for (const auto& sl : slices) {
        for (double phi : phis) {
            const double r = sweptRectRadiusAt(sl.L, h, thetaMax, phi);
            env.mesh.vertices.emplace_back(hub.x() + r * std::cos(phi), hub.y() + r * std::sin(phi), sl.z);
        }
    }
    const int botPole = static_cast<int>(env.mesh.vertices.size());
    env.mesh.vertices.emplace_back(hub.x(), hub.y(), hub.z() - rebound - R);
    const int topPole = static_cast<int>(env.mesh.vertices.size());
    env.mesh.vertices.emplace_back(hub.x(), hub.y(), hub.z() + bump + R);

    for (int r = 0; r + 1 < nRings; ++r) {
        for (int k = 0; k < nPhi; ++k) {
            const int kn = (k + 1) % nPhi;
            const int v00 = r * nPhi + k, v10 = r * nPhi + kn;
            const int v11 = (r + 1) * nPhi + kn, v01 = (r + 1) * nPhi + k;
            env.mesh.triangles.push_back({v00, v10, v11});
            env.mesh.triangles.push_back({v00, v11, v01});
        }
    }
    const int lastBase = (nRings - 1) * nPhi;
    for (int k = 0; k < nPhi; ++k) {
        const int kn = (k + 1) % nPhi;
        env.mesh.triangles.push_back({botPole, kn, k});
        env.mesh.triangles.push_back({topPole, lastBase + k, lastBase + kn});
    }
    env.isClosedWatertight = true;
    return env;
}

} // namespace

std::array<Eigen::Vector3d, 8> WheelArchEnvelopeBuilder::computeExtremeCorners(
    const Eigen::Vector3d& hubCenter, double tireOdMm, double tireWidthMm,
    double bumpMm, double reboundMm, double steerDeg)
{
    const double R = 0.5 * tireOdMm, h = 0.5 * tireWidthMm;
    const double th = std::abs(steerDeg) * kDegToRad;
    const double c = std::cos(th), s = std::sin(th);
    auto rotPt = [&](double lx, double ly, double signTh, double z) -> Eigen::Vector3d {
        const double st = signTh * s;
        return {hubCenter.x() + lx * c - ly * st, hubCenter.y() + lx * st + ly * c, z};
    };
    const double zHi = hubCenter.z() + bumpMm, zLo = hubCenter.z() - reboundMm;
    return {
        rotPt(+R, +h, +1.0, zHi), rotPt(+R, -h, -1.0, zHi),
        rotPt(-R, +h, -1.0, zHi), rotPt(-R, -h, +1.0, zHi),
        rotPt(+R, +h, +1.0, zLo), rotPt(+R, -h, -1.0, zLo),
        rotPt(-R, +h, -1.0, zLo), rotPt(-R, -h, +1.0, zLo)
    };
}

WheelArchBuildResult WheelArchEnvelopeBuilder::buildFourWheelEnvelopes(const WheelArchParams& p)
{
    const auto t0 = std::chrono::steady_clock::now();
    WheelArchBuildResult res;
    const bool valid =
        std::isfinite(p.tireOdMm) && p.tireOdMm > 0.0 &&
        std::isfinite(p.tireWidthMm) && p.tireWidthMm > 0.0 &&
        std::isfinite(p.bumpMm) && p.bumpMm >= 0.0 &&
        std::isfinite(p.reboundMm) && p.reboundMm >= 0.0 &&
        std::isfinite(p.frontSteerDeg) && std::abs(p.frontSteerDeg) <= 55.0 &&
        std::isfinite(p.rearSteerDeg) && std::abs(p.rearSteerDeg) <= 55.0 &&
        std::isfinite(p.wheelbaseMm) && p.wheelbaseMm > 0.0 &&
        std::isfinite(p.trackFrontMm) && p.trackFrontMm > 0.0 &&
        std::isfinite(p.trackRearMm) && p.trackRearMm > 0.0 &&
        std::isfinite(p.hubZMm) && p.chassisOrigin.allFinite();
    if (!valid) {
        res.diagnosticCode = "ERR_INVALID_WHEEL_ARCH_PARAMS";
        res.errorMessage = "ERR_INVALID_WHEEL_ARCH_PARAMS: non-physical or non-finite wheel arch parameters.";
        return res;
    }

    const double R = 0.5 * p.tireOdMm, h = 0.5 * p.tireWidthMm;
    const double halfWB = 0.5 * p.wheelbaseMm, halfTF = 0.5 * p.trackFrontMm, halfTR = 0.5 * p.trackRearMm;
    const Eigen::Vector3d o = p.chassisOrigin;
    res.envelopes.reserve(4);
    res.envelopes.push_back(buildSingleWheel("FL", o + Eigen::Vector3d(+halfWB, +halfTF, p.hubZMm), R, h, p.bumpMm, p.reboundMm, p.frontSteerDeg));
    res.envelopes.push_back(buildSingleWheel("FR", o + Eigen::Vector3d(+halfWB, -halfTF, p.hubZMm), R, h, p.bumpMm, p.reboundMm, p.frontSteerDeg));
    res.envelopes.push_back(buildSingleWheel("RL", o + Eigen::Vector3d(-halfWB, +halfTR, p.hubZMm), R, h, p.bumpMm, p.reboundMm, p.rearSteerDeg));
    res.envelopes.push_back(buildSingleWheel("RR", o + Eigen::Vector3d(-halfWB, -halfTR, p.hubZMm), R, h, p.bumpMm, p.reboundMm, p.rearSteerDeg));
    res.ok = true;
    res.buildTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::SubDCore
