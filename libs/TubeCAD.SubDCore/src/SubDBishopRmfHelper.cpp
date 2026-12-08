// libs/TubeCAD.SubDCore/src/SubDBishopRmfHelper.cpp
// Private Layer 1 Double-Reflection Bishop Rotation-Minimizing Frame (RMF) helper (Wang et al., ACM TOG 2008).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, NO C++ EXCEPTIONS.

#include "SubDBishopRmfHelper.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>

namespace TubeCAD::SubDCore::Detail {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRadToDeg = 180.0 / kPi;

Eigen::Vector3d catmullRomEval(const Eigen::Vector3d& p0,
                               const Eigen::Vector3d& p1,
                               const Eigen::Vector3d& p2,
                               const Eigen::Vector3d& p3,
                               double t) noexcept
{
    const double t2 = t * t;
    const double t3 = t2 * t;
    return 0.5 * ((2.0 * p1) +
                  (-p0 + p2) * t +
                  (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2 +
                  (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3);
}

} // namespace

bool buildBishopRmfTable(const std::vector<Eigen::Vector3d>& rawCurve,
                         const Eigen::Vector3d& initUpHint,
                         std::vector<RmfSample>& outSamples,
                         double& outMaxTwistJumpDeg)
{
    outSamples.clear();
    outMaxTwistJumpDeg = 0.0;
    if (rawCurve.size() < 2ULL) return false;

    std::vector<Eigen::Vector3d> ctrl;
    ctrl.reserve(rawCurve.size());
    for (const auto& p : rawCurve) {
        if (!p.allFinite()) return false;
        if (ctrl.empty() || (p - ctrl.back()).norm() > 1e-7) ctrl.push_back(p);
    }
    if (ctrl.size() < 2ULL) return false;

    std::vector<Eigen::Vector3d> dense;
    const int subSteps = (ctrl.size() >= 64ULL) ? 2 : std::max(4, static_cast<int>(128 / ctrl.size()));
    const size_t nSeg = ctrl.size() - 1ULL;
    dense.reserve(nSeg * static_cast<size_t>(subSteps) + 1ULL);
    for (size_t i = 0; i < nSeg; ++i) {
        const Eigen::Vector3d p1 = ctrl[i], p2 = ctrl[i + 1ULL];
        const Eigen::Vector3d p0 = (i > 0ULL) ? ctrl[i - 1ULL] : (2.0 * p1 - p2);
        const Eigen::Vector3d p3 = (i + 2ULL < ctrl.size()) ? ctrl[i + 2ULL] : (2.0 * p2 - p1);
        for (int s = 0; s < subSteps; ++s) {
            dense.push_back(catmullRomEval(p0, p1, p2, p3, static_cast<double>(s) / static_cast<double>(subSteps)));
        }
    }
    dense.push_back(ctrl.back());

    const size_t K = dense.size();
    outSamples.resize(K);
    double accum = 0.0;
    for (size_t i = 0; i < K; ++i) {
        outSamples[i].pos = dense[i];
        if (i > 0ULL) accum += (dense[i] - dense[i - 1ULL]).norm();
        outSamples[i].arcS = accum;
    }
    if (accum <= 1e-6) return false;

    for (size_t i = 0; i < K; ++i) {
        Eigen::Vector3d dt;
        if (i == 0ULL) dt = dense[1] - dense[0];
        else if (i + 1ULL == K) dt = dense[K - 1ULL] - dense[K - 2ULL];
        else dt = dense[i + 1ULL] - dense[i - 1ULL];
        const double l = dt.norm();
        outSamples[i].T = (l > 1e-12) ? Eigen::Vector3d(dt / l)
                                      : ((i > 0ULL) ? outSamples[i - 1ULL].T : Eigen::Vector3d::UnitX());
    }

    const Eigen::Vector3d& T0 = outSamples[0].T;
    Eigen::Vector3d r0 = initUpHint - initUpHint.dot(T0) * T0;
    if (r0.norm() <= 1e-8) {
        const Eigen::Vector3d alt = (std::abs(T0.x()) < 0.85) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
        r0 = alt - alt.dot(T0) * T0;
    }
    outSamples[0].R = r0.normalized();
    outSamples[0].S = T0.cross(outSamples[0].R).normalized();

    for (size_t i = 0; i + 1ULL < K; ++i) {
        const Eigen::Vector3d v1 = outSamples[i + 1ULL].pos - outSamples[i].pos;
        const double c1 = v1.squaredNorm();
        Eigen::Vector3d rNext = outSamples[i].R;
        if (c1 > 1e-18) {
            const Eigen::Vector3d rL = outSamples[i].R - (2.0 / c1) * v1.dot(outSamples[i].R) * v1;
            const Eigen::Vector3d tL = outSamples[i].T - (2.0 / c1) * v1.dot(outSamples[i].T) * v1;
            const Eigen::Vector3d v2 = outSamples[i + 1ULL].T - tL;
            const double c2 = v2.squaredNorm();
            rNext = (c2 > 1e-18) ? Eigen::Vector3d(rL - (2.0 / c2) * v2.dot(rL) * v2) : rL;
        }
        rNext = rNext - rNext.dot(outSamples[i + 1ULL].T) * outSamples[i + 1ULL].T;
        if (rNext.norm() <= 1e-12) rNext = outSamples[i].R;
        rNext.normalize();
        outSamples[i + 1ULL].R = rNext;
        outSamples[i + 1ULL].S = outSamples[i + 1ULL].T.cross(rNext).normalized();

        const double dotR = std::clamp(outSamples[i].R.dot(rNext), -1.0, 1.0);
        outMaxTwistJumpDeg = std::max(outMaxTwistJumpDeg, std::acos(dotR) * kRadToDeg);
    }
    return true;
}

void evaluateRmfAtArcLength(const std::vector<RmfSample>& table,
                            double s,
                            Eigen::Vector3d& outPos,
                            Eigen::Vector3d& outR,
                            Eigen::Vector3d& outS) noexcept
{
    const double totalLen = table.back().arcS;
    if (s <= 0.0) {
        outPos = table.front().pos + s * table.front().T;
        outR = table.front().R;
        outS = table.front().S;
        return;
    }
    if (s >= totalLen) {
        outPos = table.back().pos + (s - totalLen) * table.back().T;
        outR = table.back().R;
        outS = table.back().S;
        return;
    }

    auto it = std::lower_bound(table.begin(), table.end(), s,
                               [](const RmfSample& sm, double val) { return sm.arcS < val; });
    if (it == table.begin()) {
        outPos = table.front().pos; outR = table.front().R; outS = table.front().S;
        return;
    }
    const auto& hi = *it;
    const auto& lo = *(it - 1);
    const double t = std::clamp((s - lo.arcS) / std::max(hi.arcS - lo.arcS, 1e-12), 0.0, 1.0);
    outPos = (1.0 - t) * lo.pos + t * hi.pos;
    Eigen::Vector3d T = (1.0 - t) * lo.T + t * hi.T;
    T = (T.norm() > 1e-12) ? Eigen::Vector3d(T.normalized()) : lo.T;
    Eigen::Vector3d R = (1.0 - t) * lo.R + t * hi.R;
    R = R - R.dot(T) * T;
    if (R.norm() <= 1e-12) {
        const Eigen::Vector3d alt = (std::abs(T.x()) < 0.85) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
        R = alt - alt.dot(T) * T;
    }
    R.normalize();
    outR = R;
    outS = T.cross(R).normalized();
}

} // namespace TubeCAD::SubDCore::Detail
