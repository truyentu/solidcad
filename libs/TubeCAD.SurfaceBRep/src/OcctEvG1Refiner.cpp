// libs/TubeCAD.SurfaceBRep/src/OcctEvG1Refiner.cpp
// Private Layer 2 helper: C0-exact, G1-refined 3x3-span cubic B-Spline EV endcap surface
// using 1-step Bfr UV alignment, Point-to-Plane surface fit, and scale-invariant G1 tangent-plane constraints.

#include "OcctEvG1Refiner.h"

#include <TubeCAD/SurfaceBRep/OcctPatchBridge.h>

#include <Eigen/Cholesky>
#include <Eigen/Geometry>
#include <Standard_Failure.hxx>
#include <TColStd_Array1OfInteger.hxx>
#include <TColStd_Array1OfReal.hxx>
#include <TColgp_Array2OfPnt.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace TubeCAD::SurfaceBRep::Detail {

namespace {

constexpr double kKnots[10] = {
    0.0, 0.0, 0.0, 0.0,
    0.25, 0.75,
    1.0, 1.0, 1.0, 1.0
};

void boehmInsertOnUnitClamped(std::vector<double>& knots,
                              std::vector<Eigen::Vector3d>& poles,
                              double t)
{
    constexpr int p = 3;
    int k = -1;
    const int nK = static_cast<int>(knots.size());
    for (int i = p; i < nK - p; ++i) {
        if (knots[static_cast<size_t>(i)] <= t && t < knots[static_cast<size_t>(i + 1)]) {
            k = i;
            break;
        }
    }
    if (k < 0) return;
    const int nP = static_cast<int>(poles.size());
    std::vector<Eigen::Vector3d> next(static_cast<size_t>(nP + 1));
    for (int i = 0; i <= k - p; ++i) next[static_cast<size_t>(i)] = poles[static_cast<size_t>(i)];
    for (int i = k - p + 1; i <= k; ++i) {
        const double denom = knots[static_cast<size_t>(i + p)] - knots[static_cast<size_t>(i)];
        const double a = (std::abs(denom) > 1e-15) ? ((t - knots[static_cast<size_t>(i)]) / denom) : 0.0;
        next[static_cast<size_t>(i)] = (1.0 - a) * poles[static_cast<size_t>(i - 1)] + a * poles[static_cast<size_t>(i)];
    }
    for (int i = k + 1; i <= nP; ++i) next[static_cast<size_t>(i)] = poles[static_cast<size_t>(i - 1)];
    poles.swap(next);
    knots.insert(knots.begin() + (k + 1), t);
}

std::array<Eigen::Vector3d, 6> subdivideCubicBezierTo3Spans(const std::vector<Eigen::Vector3d>& bez4)
{
    std::vector<double> knots = {0.0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 1.0};
    std::vector<Eigen::Vector3d> poles = bez4;
    boehmInsertOnUnitClamped(knots, poles, 0.25);
    boehmInsertOnUnitClamped(knots, poles, 0.75);
    std::array<Eigen::Vector3d, 6> out{};
    for (int i = 0; i < 6; ++i) out[static_cast<size_t>(i)] = poles[static_cast<size_t>(i)];
    return out;
}

void evalBasis6(double u, double N[6])
{
    u = std::clamp(u, 0.0, 1.0);
    double b[9] = {};
    for (int i = 0; i < 9; ++i) {
        b[i] = (u == 1.0) ? ((i == 5) ? 1.0 : 0.0)
                          : ((kKnots[i] <= u && u < kKnots[i + 1]) ? 1.0 : 0.0);
    }
    for (int deg = 1; deg <= 3; ++deg) {
        double next[9] = {};
        const int count = 9 - deg;
        for (int i = 0; i < count; ++i) {
            const double d1 = kKnots[i + deg] - kKnots[i];
            const double d2 = kKnots[i + deg + 1] - kKnots[i + 1];
            double val = 0.0;
            if (d1 > 1e-15) val += ((u - kKnots[i]) / d1) * b[i];
            if (d2 > 1e-15) val += ((kKnots[i + deg + 1] - u) / d2) * b[i + 1];
            next[i] = val;
        }
        for (int i = 0; i < count; ++i) b[i] = next[i];
    }
    for (int i = 0; i < 6; ++i) N[i] = b[i];
}

inline int interiorIndex(int r, int c) noexcept { return (r - 1) * 4 + (c - 1); }

Eigen::Vector3d evalPoles6x6(const std::array<std::array<Eigen::Vector3d, 6>, 6>& P, double s, double t)
{
    double Ns[6], Nt[6];
    evalBasis6(s, Ns);
    evalBasis6(t, Nt);
    Eigen::Vector3d q = Eigen::Vector3d::Zero();
    for (int r = 0; r < 6; ++r) {
        for (int c = 0; c < 6; ++c) {
            q += (Nt[r] * Ns[c]) * P[static_cast<size_t>(r)][static_cast<size_t>(c)];
        }
    }
    return q;
}

Eigen::Vector3d evalNormal6x6(const std::array<std::array<Eigen::Vector3d, 6>, 6>& P, double s, double t)
{
    constexpr double h = 1e-4;
    const double s0 = std::max(0.0, s - h), s1 = std::min(1.0, s + h);
    const double t0 = std::max(0.0, t - h), t1 = std::min(1.0, t + h);
    const Eigen::Vector3d du = (evalPoles6x6(P, s1, t) - evalPoles6x6(P, s0, t)) / std::max(s1 - s0, 1e-9);
    const Eigen::Vector3d dv = (evalPoles6x6(P, s, t1) - evalPoles6x6(P, s, t0)) / std::max(t1 - t0, 1e-9);
    const Eigen::Vector3d n = du.cross(dv);
    const double len = n.norm();
    if (len > 1e-12) return n / len;
    return Eigen::Vector3d::Zero();
}

} // namespace

Handle(Geom_BSplineSurface) buildBfrG1RefinedEndcapSurface(
    const SubDCore::BSplinePatchData& patch,
    const SubDCore::OpenSubdivEvaluator& evaluator)
{
    if (!evaluator.isInitialized() || patch.baseFaceId < 0 || patch.nonQuadRoot) return {};

    // 1. Convert original 4x4 uniform B-spline patch -> 4x4 Bezier -> 6x6 3-span clamped B-Spline P0
    std::array<std::array<Eigen::Vector3d, 4>, 4> bez{};
    for (int r = 0; r < 4; ++r) {
        std::vector<Eigen::Vector3d> row(4);
        for (int c = 0; c < 4; ++c) row[static_cast<size_t>(c)] = patch.controlPoints[4 * r + c];
        const auto cl = OcctPatchBridge::clampUniformCubicRow(row);
        for (int c = 0; c < 4; ++c) bez[static_cast<size_t>(r)][static_cast<size_t>(c)] = cl[static_cast<size_t>(c)];
    }
    for (int c = 0; c < 4; ++c) {
        std::vector<Eigen::Vector3d> col(4);
        for (int r = 0; r < 4; ++r) col[static_cast<size_t>(r)] = bez[static_cast<size_t>(r)][static_cast<size_t>(c)];
        const auto cl = OcctPatchBridge::clampUniformCubicRow(col);
        for (int r = 0; r < 4; ++r) bez[static_cast<size_t>(r)][static_cast<size_t>(c)] = cl[static_cast<size_t>(r)];
    }

    std::array<std::array<Eigen::Vector3d, 6>, 4> mid6{};
    for (int r = 0; r < 4; ++r) {
        std::vector<Eigen::Vector3d> row(bez[static_cast<size_t>(r)].begin(), bez[static_cast<size_t>(r)].end());
        mid6[static_cast<size_t>(r)] = subdivideCubicBezierTo3Spans(row);
    }
    std::array<std::array<Eigen::Vector3d, 6>, 6> P0{};
    for (int c = 0; c < 6; ++c) {
        std::vector<Eigen::Vector3d> col(4);
        for (int r = 0; r < 4; ++r) col[static_cast<size_t>(r)] = mid6[static_cast<size_t>(r)][static_cast<size_t>(c)];
        const auto col6 = subdivideCubicBezierTo3Spans(col);
        for (int r = 0; r < 6; ++r) P0[static_cast<size_t>(r)][static_cast<size_t>(c)] = col6[static_cast<size_t>(r)];
    }

    // 2. Batch-evaluate Bfr::Surface<double> with 1-step tangential UV alignment to eliminate
    //    parametric-speed mismatch between ENDCAP_BSPLINE_BASIS and the Bfr eigenbasis near EVs.
    const double scale = 1.0 / static_cast<double>(1 << patch.depth);
    const double uMin = static_cast<double>(patch.uIndex) * scale;
    const double uMax = uMin + scale;
    const double vMin = static_cast<double>(patch.vIndex) * scale;
    const double vMax = vMin + scale;
    auto toBaseUV = [&](double s, double t) -> std::pair<double, double> {
        const double u = uMin + s * scale;
        const double v = vMin + t * scale;
        return {std::clamp(u, 1e-6, 1.0 - 1e-6), std::clamp(v, 1e-6, 1.0 - 1e-6)};
    };

    static constexpr double kEdgeTau[9] = {0.06, 0.14, 0.24, 0.36, 0.50, 0.64, 0.76, 0.86, 0.94};
    std::vector<std::pair<double, double>> initUvs;
    std::vector<Eigen::Vector3d> p0Pts;
    initUvs.reserve(49 + 36);
    p0Pts.reserve(49 + 36);

    for (int it = 1; it <= 7; ++it) {
        const double t = static_cast<double>(it) / 8.0;
        for (int is = 1; is <= 7; ++is) {
            const double s = static_cast<double>(is) / 8.0;
            initUvs.push_back(toBaseUV(s, t));
            p0Pts.push_back(evalPoles6x6(P0, s, t));
        }
    }
    for (double tau : kEdgeTau) { initUvs.push_back(toBaseUV(tau, 1e-4));        p0Pts.push_back(evalPoles6x6(P0, tau, 1e-4)); }
    for (double tau : kEdgeTau) { initUvs.push_back(toBaseUV(tau, 1.0 - 1e-4));  p0Pts.push_back(evalPoles6x6(P0, tau, 1.0 - 1e-4)); }
    for (double tau : kEdgeTau) { initUvs.push_back(toBaseUV(1e-4, tau));        p0Pts.push_back(evalPoles6x6(P0, 1e-4, tau)); }
    for (double tau : kEdgeTau) { initUvs.push_back(toBaseUV(1.0 - 1e-4, tau));  p0Pts.push_back(evalPoles6x6(P0, 1.0 - 1e-4, tau)); }

    std::vector<SubDCore::LimitSample> bfrInit;
    if (!evaluator.evaluateBfrFaceBatch(patch.baseFaceId, initUvs, bfrInit, false) ||
        bfrInit.size() != initUvs.size()) {
        return {};
    }

    // 1-step tangential Gauss-Newton projection of each P0 sample onto Bfr (u, v)
    std::vector<std::pair<double, double>> alignedUvs = initUvs;
    const double maxUvShift = 0.35 * scale;
    for (size_t i = 0; i < 49ULL; ++i) {
        const Eigen::Vector3d d = p0Pts[i] - bfrInit[i].pos;
        const Eigen::Vector3d& du = bfrInit[i].du;
        const Eigen::Vector3d& dv = bfrInit[i].dv;
        const double g00 = du.squaredNorm(), g01 = du.dot(dv), g11 = dv.squaredNorm();
        const double det = g00 * g11 - g01 * g01;
        if (det > 1e-16) {
            const double r0 = d.dot(du), r1 = d.dot(dv);
            const double dU = std::clamp((g11 * r0 - g01 * r1) / det, -maxUvShift, maxUvShift);
            const double dV = std::clamp((g00 * r1 - g01 * r0) / det, -maxUvShift, maxUvShift);
            alignedUvs[i].first  = std::clamp(initUvs[i].first  + dU, std::max(1e-6, uMin + 1e-5 * scale), std::min(1.0 - 1e-6, uMax - 1e-5 * scale));
            alignedUvs[i].second = std::clamp(initUvs[i].second + dV, std::max(1e-6, vMin + 1e-5 * scale), std::min(1.0 - 1e-6, vMax - 1e-5 * scale));
        }
    }
    for (int edge = 0; edge < 4; ++edge) {
        const size_t baseOffset = 49ULL + static_cast<size_t>(edge) * 9ULL;
        const bool alongU = (edge == 0 || edge == 1);
        for (int k = 0; k < 9; ++k) {
            const size_t idx = baseOffset + static_cast<size_t>(k);
            const Eigen::Vector3d d = p0Pts[idx] - bfrInit[idx].pos;
            const Eigen::Vector3d& tang = alongU ? bfrInit[idx].du : bfrInit[idx].dv;
            const double len2 = tang.squaredNorm();
            if (len2 > 1e-16) {
                const double dt = std::clamp(d.dot(tang) / len2, -maxUvShift, maxUvShift);
                if (alongU) {
                    alignedUvs[idx].first = std::clamp(initUvs[idx].first + dt,
                                                       std::max(1e-6, uMin + 1e-5 * scale),
                                                       std::min(1.0 - 1e-6, uMax - 1e-5 * scale));
                } else {
                    alignedUvs[idx].second = std::clamp(initUvs[idx].second + dt,
                                                        std::max(1e-6, vMin + 1e-5 * scale),
                                                        std::min(1.0 - 1e-6, vMax - 1e-5 * scale));
                }
            }
        }
    }

    std::vector<SubDCore::LimitSample> bfrSamples;
    if (!evaluator.evaluateBfrFaceBatch(patch.baseFaceId, alignedUvs, bfrSamples, false) ||
        bfrSamples.size() != alignedUvs.size()) {
        bfrSamples = std::move(bfrInit);
    }

    const uint8_t skipDerivMask = static_cast<uint8_t>(patch.boundaryMask | patch.hardCreaseEdgeMask);
    const double patchDiag = (P0[5][5] - P0[0][0]).norm() + (P0[5][0] - P0[0][5]).norm();
    const double maxAllowedPoleShift = std::max(0.25, 0.20 * patchDiag);

    // 3. Solve coupled 48-DOF (16 interior poles x 3) Point-to-Plane + Scale-Invariant G1 Tangent-Plane LS
    using Mat48 = Eigen::Matrix<double, 48, 48>;
    using Vec48 = Eigen::Matrix<double, 48, 1>;

    auto solveGeometricG1 = [&](double wG1, double wSurf,
                                std::array<std::array<Eigen::Vector3d, 6>, 6>& outP) -> bool {
        Mat48 AtA = Mat48::Zero();
        Vec48 AtB = Vec48::Zero();
        auto addScalarEq = [&](const Vec48& a, double rhs, double w) {
            const double w2 = w * w;
            AtA.noalias() += w2 * (a * a.transpose());
            AtB.noalias() += (w2 * rhs) * a;
        };

        // 3a. Interior Point-to-Plane equations: (S(s,t) - q_bfr) . n_bfr = 0 (zero tangential bias!)
        size_t idx = 0;
        for (int it = 1; it <= 7; ++it) {
            double Nt[6];
            evalBasis6(static_cast<double>(it) / 8.0, Nt);
            for (int is = 1; is <= 7; ++is) {
                double Ns[6];
                evalBasis6(static_cast<double>(is) / 8.0, Ns);
                const auto& ls = bfrSamples[idx++];
                if (ls.normal.squaredNorm() < 0.5) continue;
                const Eigen::Vector3d& n = ls.normal;
                Vec48 a = Vec48::Zero();
                Eigen::Vector3d known = Eigen::Vector3d::Zero();
                for (int r = 0; r < 6; ++r) {
                    for (int c = 0; c < 6; ++c) {
                        const double b = Nt[r] * Ns[c];
                        if (r >= 1 && r <= 4 && c >= 1 && c <= 4) {
                            const int off = 3 * interiorIndex(r, c);
                            a[off + 0] = b * n.x();
                            a[off + 1] = b * n.y();
                            a[off + 2] = b * n.z();
                        } else {
                            known += b * P0[static_cast<size_t>(r)][static_cast<size_t>(c)];
                        }
                    }
                }
                addScalarEq(a, (ls.pos - known).dot(n), wSurf);
            }
        }

        // 3b. Scale-invariant G1 Tangent-Plane equations along smooth internal edges only:
        //     (dS/d_perp) . n_bfr = 0  <=>  sum_j N(tau)[j] * (P_inner[j] - P_bdy[j]) . n_bfr = 0
        for (int edge = 0; edge < 4; ++edge) {
            const uint8_t bit = (edge == 0) ? 1U : (edge == 1) ? 4U : (edge == 2) ? 8U : 2U;
            if ((skipDerivMask & bit) != 0U || wG1 <= 0.0) continue;
            const size_t baseOffset = 49ULL + static_cast<size_t>(edge) * 9ULL;

            for (int k = 0; k < 9; ++k) {
                const double tau = kEdgeTau[k];
                const double cornerTaper = (k == 0 || k == 8) ? 0.55 : 1.0;
                const double wEdge = wG1 * cornerTaper;
                const auto& ls = bfrSamples[baseOffset + static_cast<size_t>(k)];
                if (ls.normal.squaredNorm() < 0.5) continue;
                const Eigen::Vector3d& n = ls.normal;
                double Ntau[6];
                evalBasis6(tau, Ntau);

                Vec48 a = Vec48::Zero();
                double rhs = 0.0;
                if (edge == 0 || edge == 1) {
                    const int rBdy = (edge == 0) ? 0 : 5;
                    const int rIn  = (edge == 0) ? 1 : 4;
                    for (int c = 0; c < 6; ++c) {
                        rhs += Ntau[c] * P0[static_cast<size_t>(rBdy)][static_cast<size_t>(c)].dot(n);
                        if (c >= 1 && c <= 4) {
                            const int off = 3 * interiorIndex(rIn, c);
                            a[off + 0] = Ntau[c] * n.x();
                            a[off + 1] = Ntau[c] * n.y();
                            a[off + 2] = Ntau[c] * n.z();
                        } else {
                            rhs -= Ntau[c] * P0[static_cast<size_t>(rIn)][static_cast<size_t>(c)].dot(n);
                        }
                    }
                } else {
                    const int cBdy = (edge == 2) ? 0 : 5;
                    const int cIn  = (edge == 2) ? 1 : 4;
                    for (int r = 0; r < 6; ++r) {
                        rhs += Ntau[r] * P0[static_cast<size_t>(r)][static_cast<size_t>(cBdy)].dot(n);
                        if (r >= 1 && r <= 4) {
                            const int off = 3 * interiorIndex(r, cIn);
                            a[off + 0] = Ntau[r] * n.x();
                            a[off + 1] = Ntau[r] * n.y();
                            a[off + 2] = Ntau[r] * n.z();
                        } else {
                            rhs -= Ntau[r] * P0[static_cast<size_t>(r)][static_cast<size_t>(cIn)].dot(n);
                        }
                    }
                }
                addScalarEq(a, rhs, wEdge);
            }
        }

        // 3c. Tangential-only pole anchor (pins poles tangentially to P0 -> zero sideways slip / lift-off!)
        //     plus mild isotropic regularization for strict SPD conditioning.
        constexpr double kTanPoleW = 2.5;
        constexpr double kRegW = 0.05;
        const double kRegW2 = kRegW * kRegW;
        static constexpr double kGrev[6] = {0.0, 1.0 / 12.0, 1.0 / 3.0, 2.0 / 3.0, 11.0 / 12.0, 1.0};
        for (int r = 1; r <= 4; ++r) {
            for (int c = 1; c <= 4; ++c) {
                const int off = 3 * interiorIndex(r, c);
                const auto& p = P0[static_cast<size_t>(r)][static_cast<size_t>(c)];
                for (int d = 0; d < 3; ++d) {
                    AtA(off + d, off + d) += kRegW2;
                    AtB[off + d] += kRegW2 * p[d];
                }
                const Eigen::Vector3d nPole = evalNormal6x6(P0, kGrev[c], kGrev[r]);
                if (nPole.squaredNorm() > 0.5) {
                    const Eigen::Vector3d ref = (std::abs(nPole.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
                    const Eigen::Vector3d t1 = nPole.cross(ref).normalized();
                    const Eigen::Vector3d t2 = nPole.cross(t1).normalized();
                    for (const Eigen::Vector3d& tk : {t1, t2}) {
                        Vec48 a = Vec48::Zero();
                        a[off + 0] = tk.x();
                        a[off + 1] = tk.y();
                        a[off + 2] = tk.z();
                        addScalarEq(a, p.dot(tk), kTanPoleW);
                    }
                }
            }
        }

        const Eigen::LDLT<Mat48> ldlt(AtA);
        if (ldlt.info() != Eigen::Success) return false;
        const Vec48 sol = ldlt.solve(AtB);
        if (!sol.allFinite()) return false;

        outP = P0;
        for (int r = 1; r <= 4; ++r) {
            for (int c = 1; c <= 4; ++c) {
                const int off = 3 * interiorIndex(r, c);
                const Eigen::Vector3d pNew(sol[off + 0], sol[off + 1], sol[off + 2]);
                if ((pNew - P0[static_cast<size_t>(r)][static_cast<size_t>(c)]).norm() > maxAllowedPoleShift) {
                    return false;
                }
                outP[static_cast<size_t>(r)][static_cast<size_t>(c)] = pNew;
            }
        }
        return true;
    };

    // True normal surface deviation against UV-aligned Bfr samples (poles are tangentially pinned to P0 -> zero lift-off)
    auto measureMaxSurfDev = [&](const std::array<std::array<Eigen::Vector3d, 6>, 6>& P) -> double {
        double maxD = 0.0;
        for (int it = 1; it <= 7; ++it) {
            const double t = static_cast<double>(it) / 8.0;
            for (int is = 1; is <= 7; ++is) {
                const double s = static_cast<double>(is) / 8.0;
                const size_t sIdx = static_cast<size_t>((it - 1) * 7 + (is - 1));
                const auto& ls = bfrSamples[sIdx];
                const Eigen::Vector3d diff = evalPoles6x6(P, s, t) - ls.pos;
                const double d = (ls.normal.squaredNorm() > 0.5) ? std::abs(diff.dot(ls.normal)) : diff.norm();
                maxD = std::max(maxD, d);
            }
        }
        return maxD;
    };

    auto measureEdgeNormalDeg = [&](const std::array<std::array<Eigen::Vector3d, 6>, 6>& P,
                                    bool creaseEdgesOnly) -> double {
        constexpr double kRad2Deg = 180.0 / 3.14159265358979323846;
        double maxAng = 0.0;
        for (int edge = 0; edge < 4; ++edge) {
            const uint8_t bit = (edge == 0) ? 1U : (edge == 1) ? 4U : (edge == 2) ? 8U : 2U;
            const bool isCreaseOrBdy = ((skipDerivMask & bit) != 0U);
            if (isCreaseOrBdy != creaseEdgesOnly) continue;
            const size_t baseOffset = 49ULL + static_cast<size_t>(edge) * 9ULL;
            for (int k : {0, 1, 3, 4, 5, 7, 8}) {
                const double tau = kEdgeTau[k];
                const double s = (edge == 0 || edge == 1) ? tau : (edge == 2 ? 1e-3 : 1.0 - 1e-3);
                const double t = (edge == 2 || edge == 3) ? tau : (edge == 0 ? 1e-3 : 1.0 - 1e-3);
                const Eigen::Vector3d& nRef = bfrSamples[baseOffset + static_cast<size_t>(k)].normal;
                if (nRef.squaredNorm() < 0.5) continue; // Skip degenerate reference sample; never disable guard!
                const Eigen::Vector3d nP = evalNormal6x6(P, s, t);
                if (nP.squaredNorm() < 0.5) return 180.0; // Always reject collapsed candidate normal
                const double ang = std::acos(std::clamp(nP.dot(nRef), -1.0, 1.0)) * kRad2Deg;
                maxAng = std::max(maxAng, ang);
            }
        }
        return maxAng;
    };

    // 4. Joint Surface-Deviation (< 0.012 mm) + Smooth-Edge G1 + Crease Anti-Fold Selection
    const double rawDev = measureMaxSurfDev(P0);
    const double rawSmoothAng = measureEdgeNormalDeg(P0, false);
    const double rawCreaseAng = measureEdgeNormalDeg(P0, true);
    const double dartSlack = (rawDev > 0.015) ? 10.0 : 0.5;
    const double maxSmoothAllowed = (rawSmoothAng < 15.0)
        ? std::min(15.0, std::max(rawSmoothAng + std::max(1.0, dartSlack), 2.0))
        : (rawSmoothAng + dartSlack);
    const double maxCreaseAllowed = (rawDev > 0.015)
        ? std::max(rawCreaseAng + 25.0, 45.0)
        : std::max(rawCreaseAng + 6.0, 20.0);

    std::array<std::array<Eigen::Vector3d, 6>, 6> bestP = P0;
    double bestDev = rawDev;
    double bestSmoothAng = rawSmoothAng;
    bool accepted = false;
    bool metDevGoal = (rawDev <= 0.012);

    struct WeightPair { double wG1; double wSurf; };
    static constexpr WeightPair kTries[6] = {
        {12.0, 3.0},
        {6.0,  4.0},
        {2.5,  5.0},
        {0.8,  6.0},
        {0.25, 8.0},
        {0.0,  12.0}
    };
    for (const auto& wp : kTries) {
        if (wp.wG1 < 0.5 && metDevGoal) break;
        std::array<std::array<Eigen::Vector3d, 6>, 6> cand;
        if (!solveGeometricG1(wp.wG1, wp.wSurf, cand)) continue;
        const double dev = measureMaxSurfDev(cand);
        const double smoothAng = measureEdgeNormalDeg(cand, false);
        const double creaseAng = measureEdgeNormalDeg(cand, true);
        if (smoothAng > maxSmoothAllowed || creaseAng > maxCreaseAllowed) continue;
        if (dev <= 0.012) {
            if (!metDevGoal || smoothAng < bestSmoothAng) {
                bestP = cand;
                bestDev = dev;
                bestSmoothAng = smoothAng;
                accepted = true;
                metDevGoal = true;
            }
            if (smoothAng <= 0.15) break;
        } else if (!metDevGoal && dev < bestDev) {
            bestP = cand;
            bestDev = dev;
            bestSmoothAng = smoothAng;
            accepted = true;
        }
    }
    if (!accepted) return {}; // Cleanly fall back to direct C2 ENDCAP_BSPLINE_BASIS

    // 5. Build 6x6 clamped cubic Geom_BSplineSurface on [0, 1] x [0, 1]
    TColgp_Array2OfPnt occtPoles(1, 6, 1, 6);
    for (int r = 0; r < 6; ++r) {
        for (int c = 0; c < 6; ++c) {
            const auto& p = bestP[static_cast<size_t>(r)][static_cast<size_t>(c)];
            occtPoles.SetValue(c + 1, r + 1, gp_Pnt(p.x(), p.y(), p.z()));
        }
    }

    // Exact dyadic knots {0, 0.25, 0.75, 1} avoid STEP decimal rounding (0.333333333333)
    // and prevent Parasolid .QUASI_UNIFORM_KNOTS. mismatch warnings on STEP import.
    TColStd_Array1OfReal knots(1, 4);
    TColStd_Array1OfInteger mults(1, 4);
    knots.SetValue(1, 0.0);  mults.SetValue(1, 4);
    knots.SetValue(2, 0.25); mults.SetValue(2, 1);
    knots.SetValue(3, 0.75); mults.SetValue(3, 1);
    knots.SetValue(4, 1.0);  mults.SetValue(4, 4);

    try {
        return new Geom_BSplineSurface(occtPoles, knots, knots, mults, mults, 3, 3);
    } catch (const Standard_Failure&) {
        return {};
    }
}

} // namespace TubeCAD::SurfaceBRep::Detail
