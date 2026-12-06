// libs/TubeCAD.Model/src/Sketch/SketchSmartFit.cpp
#include <TubeCAD/Model/Sketch/SketchProjectionAndFit.h>
#include "ClosedProfileMath.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <Eigen/Eigenvalues>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace {

using Detail::cross2;
using Detail::kPi;
using Detail::kTwoPi;
using Detail::wrap2Pi;
using Detail::wrapPi;

constexpr double kGeomTol = 1e-4;

bool finiteVec2(const Eigen::Vector2d& v) { return std::isfinite(v.x()) && std::isfinite(v.y()); }

struct LineFit {
    bool valid = false;
    Eigen::Vector2d mean{0.0, 0.0};
    Eigen::Vector2d dir{1.0, 0.0};
    double rms = 0.0, maxErr = 0.0, sse = 0.0;
};

struct CircleFit {
    bool valid = false;
    Eigen::Vector2d center{0.0, 0.0};
    double radius = 0.0, rms = 0.0, maxErr = 0.0, sse = 0.0, signedSweep = 0.0;
};

struct FittedSegment {
    bool isArc = false, ccw = true;
    size_t i0 = 0, i1 = 0;
    Eigen::Vector2d lineMean{0.0, 0.0}, lineDir{1.0, 0.0}, center{0.0, 0.0};
    double radius = 0.0, rms = 0.0, sse = 0.0;
};

LineFit fitLinePCA(const std::vector<Eigen::Vector2d>& pts, size_t i0, size_t i1)
{
    if (i1 <= i0 || i1 >= pts.size()) return {};
    const size_t n = i1 - i0 + 1;
    Eigen::Vector2d mean(0.0, 0.0);
    for (size_t k = i0; k <= i1; ++k) mean += pts[k];
    mean /= static_cast<double>(n);

    Eigen::Matrix2d cov = Eigen::Matrix2d::Zero();
    for (size_t k = i0; k <= i1; ++k) {
        const Eigen::Vector2d d = pts[k] - mean;
        cov += d * d.transpose();
    }
    cov /= static_cast<double>(n);

    Eigen::SelfAdjointEigenSolver<Eigen::Matrix2d> eig(cov);
    if (eig.info() != Eigen::Success) return {};
    Eigen::Vector2d dir = eig.eigenvectors().col(1);
    const Eigen::Vector2d chord = pts[i1] - pts[i0];
    if (chord.norm() > 1e-9 && dir.dot(chord) < 0.0) dir = -dir;
    const Eigen::Vector2d normal(-dir.y(), dir.x());

    double sse = 0.0, maxE = 0.0;
    for (size_t k = i0; k <= i1; ++k) {
        const double e = std::abs((pts[k] - mean).dot(normal));
        sse += e * e;
        maxE = std::max(maxE, e);
    }
    return {true, mean, dir, std::sqrt(sse / static_cast<double>(n)), maxE, sse};
}

CircleFit fitCircleTaubin(const std::vector<Eigen::Vector2d>& pts, size_t i0, size_t i1,
                          double minR, double maxR, bool fullLoop)
{
    if (i1 <= i0 + 1 || i1 >= pts.size()) return {};
    const size_t n = i1 - i0 + 1;
    Eigen::Vector2d mean(0.0, 0.0);
    for (size_t k = i0; k <= i1; ++k) mean += pts[k];
    mean /= static_cast<double>(n);

    double Mxx = 0.0, Myy = 0.0, Mxy = 0.0, Mxz = 0.0, Myz = 0.0, Mzz = 0.0;
    for (size_t k = i0; k <= i1; ++k) {
        const double u = pts[k].x() - mean.x(), v = pts[k].y() - mean.y(), z = u * u + v * v;
        Mxx += u * u; Myy += v * v; Mxy += u * v;
        Mxz += u * z; Myz += v * z; Mzz += z * z;
    }
    const double invN = 1.0 / static_cast<double>(n);
    Mxx *= invN; Myy *= invN; Mxy *= invN; Mxz *= invN; Myz *= invN; Mzz *= invN;
    const double Mz = Mxx + Myy;
    if (!std::isfinite(Mz) || Mz <= 1e-12) return {};

    Eigen::Matrix3d M;
    M << (Mzz - Mz * Mz), Mxz, Myz, Mxz, Mxx, Mxy, Myz, Mxy, Myy;
    const Eigen::Vector3d dScale(1.0 / (2.0 * std::sqrt(Mz)), 1.0, 1.0);
    Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> eig(dScale.asDiagonal() * M * dScale.asDiagonal());
    if (eig.info() != Eigen::Success) return {};

    const Eigen::Vector3d w = dScale.asDiagonal() * eig.eigenvectors().col(0);
    const double A = w(0), B = w(1), C = w(2);
    if (!std::isfinite(A) || std::abs(A) <= 1e-11 * std::max(1.0, std::hypot(B, C))) return {};

    const double uc = -B / (2.0 * A), vc = -C / (2.0 * A);
    const double rSq = uc * uc + vc * vc + Mz;
    if (!std::isfinite(rSq) || rSq <= 0.0) return {};
    const double R = std::sqrt(rSq);
    if (!std::isfinite(R) || R < minR || R > maxR) return {};

    const Eigen::Vector2d center(mean.x() + uc, mean.y() + vc);
    double sse = 0.0, maxE = 0.0;
    for (size_t k = i0; k <= i1; ++k) {
        const double e = std::abs((pts[k] - center).norm() - R);
        sse += e * e;
        maxE = std::max(maxE, e);
    }

    double sweep = 0.0;
    if (!fullLoop) {
        double prevAng = std::atan2(pts[i0].y() - center.y(), pts[i0].x() - center.x());
        for (size_t k = i0 + 1; k <= i1; ++k) {
            const double ang = std::atan2(pts[k].y() - center.y(), pts[k].x() - center.x());
            const double dAng = wrapPi(ang - prevAng);
            if (std::abs(dAng) > 2.2) return {};
            sweep += dAng;
            prevAng = ang;
        }
    } else {
        std::vector<double> angs;
        angs.reserve(n);
        for (size_t k = i0; k <= i1; ++k) {
            angs.push_back(wrap2Pi(std::atan2(pts[k].y() - center.y(), pts[k].x() - center.x())));
        }
        std::sort(angs.begin(), angs.end());
        double maxGap = 0.0;
        for (size_t k = 0; k < angs.size(); ++k) {
            const double gap = (k + 1 < angs.size()) ? (angs[k + 1] - angs[k])
                                                     : (kTwoPi - angs.back() + angs.front());
            maxGap = std::max(maxGap, gap);
        }
        sweep = kTwoPi - maxGap;
    }
    return {true, center, R, std::sqrt(sse / static_cast<double>(n)), maxE, sse, sweep};
}

void rdpRange(const std::vector<Eigen::Vector2d>& pts, size_t i0, size_t i1, double eps,
              std::vector<size_t>& outIdx)
{
    if (i1 <= i0 + 1) return;
    const Eigen::Vector2d seg = pts[i1] - pts[i0];
    const double segLen = seg.norm();
    size_t bestK = i0;
    double bestDist = -1.0;
    for (size_t k = i0 + 1; k < i1; ++k) {
        const double d = (segLen > 1e-12) ? (std::abs(cross2(pts[k] - pts[i0], seg)) / segLen)
                                          : (pts[k] - pts[i0]).norm();
        if (d > bestDist) { bestDist = d; bestK = k; }
    }
    if (bestDist > eps) {
        rdpRange(pts, i0, bestK, eps, outIdx);
        outIdx.push_back(bestK);
        rdpRange(pts, bestK, i1, eps, outIdx);
    }
}

std::vector<size_t> simplifyRdpIndices(const std::vector<Eigen::Vector2d>& pts,
                                       size_t i0, size_t i1, double eps)
{
    std::vector<size_t> out = {i0};
    rdpRange(pts, i0, i1, eps, out);
    out.push_back(i1);
    return out;
}

bool isSharpTurn(const Eigen::Vector2d& prev, const Eigen::Vector2d& cur,
                 const Eigen::Vector2d& next, double threshDeg)
{
    const Eigen::Vector2d v1 = cur - prev;
    const Eigen::Vector2d v2 = next - cur;
    if (v1.norm() <= 1e-7 || v2.norm() <= 1e-7) return false;
    return (std::atan2(std::abs(cross2(v1, v2)), v1.dot(v2)) * 180.0 / kPi) > threshDeg;
}

FittedSegment makeBestPrimitive(const std::vector<Eigen::Vector2d>& pts,
                                size_t i0, size_t i1, const SmartFitOptions& opts)
{
    FittedSegment seg;
    seg.i0 = i0;
    seg.i1 = i1;
    const LineFit lf = fitLinePCA(pts, i0, i1);
    const CircleFit cf = fitCircleTaubin(pts, i0, i1, opts.minRadiusMm, opts.maxRadiusMm, false);
    const double arcDeg = std::abs(cf.signedSweep) * 180.0 / kPi;

    if (cf.valid && lf.valid && arcDeg >= opts.minArcAngleDeg &&
        std::abs(cf.signedSweep) < kTwoPi - 1e-3 && cf.rms < opts.arcAdvantageRatio * lf.rms) {
        seg.isArc = true;
        seg.center = cf.center;
        seg.radius = cf.radius;
        seg.ccw = (cf.signedSweep >= 0.0);
        seg.rms = cf.rms;
        seg.sse = cf.sse;
    } else {
        seg.isArc = false;
        seg.lineMean = lf.valid ? lf.mean : 0.5 * (pts[i0] + pts[i1]);
        seg.lineDir = lf.valid ? lf.dir : (pts[i1] - pts[i0]).normalized();
        seg.rms = lf.valid ? lf.rms : 0.0;
        seg.sse = lf.valid ? lf.sse : 0.0;
    }
    return seg;
}

bool fitsCleanlyForScan(const std::vector<Eigen::Vector2d>& pts, size_t i0, size_t i1,
                        const SmartFitOptions& opts, double rmsTol, double maxTol)
{
    const LineFit lf = fitLinePCA(pts, i0, i1);
    if (lf.valid && lf.rms <= rmsTol && lf.maxErr <= maxTol) return true;
    const CircleFit cf = fitCircleTaubin(pts, i0, i1, opts.minRadiusMm, opts.maxRadiusMm, false);
    return cf.valid && cf.rms <= rmsTol && cf.maxErr <= maxTol && std::abs(cf.signedSweep) < kTwoPi - 1e-3;
}

void fitSmoothChain(const std::vector<Eigen::Vector2d>& pts, size_t i0, size_t i1,
                    const SmartFitOptions& opts, std::vector<FittedSegment>& out)
{
    const double rmsTol = std::max(0.06, 1.5 * opts.rdpEpsilonMm);
    const double maxTol = std::max(0.12, 2.5 * opts.rdpEpsilonMm);
    const double chainTol = std::max(0.15, 3.0 * opts.rdpEpsilonMm);

    size_t cur = i0;
    while (cur < i1) {
        if (i1 - cur <= 2) { out.push_back(makeBestPrimitive(pts, cur, i1, opts)); break; }
        const FittedSegment whole = makeBestPrimitive(pts, cur, i1, opts);
        if (whole.rms <= rmsTol && fitsCleanlyForScan(pts, cur, i1, opts, rmsTol, maxTol)) {
            out.push_back(whole);
            break;
        }

        size_t bestEnd = cur + 1;
        int missStreak = 0;
        for (size_t k = cur + 2; k <= i1; ++k) {
            if (fitsCleanlyForScan(pts, cur, k, opts, rmsTol, maxTol)) { bestEnd = k; missStreak = 0; }
            else if (++missStreak >= 4) break;
        }

        if (bestEnd <= cur + 1) {
            if (whole.rms <= chainTol) { out.push_back(whole); break; }
            size_t splitK = cur + (i1 - cur) / 2;
            const Eigen::Vector2d chord = pts[i1] - pts[cur];
            const double cLen = chord.norm();
            double bestD = -1.0;
            for (size_t k = cur + 1; k < i1; ++k) {
                const double d = (cLen > 1e-9) ? (std::abs(cross2(pts[k] - pts[cur], chord)) / cLen)
                                               : (pts[k] - pts[cur]).norm();
                if (d > bestD) { bestD = d; splitK = k; }
            }
            fitSmoothChain(pts, cur, splitK, opts, out);
            cur = splitK;
            continue;
        }
        out.push_back(makeBestPrimitive(pts, cur, bestEnd, opts));
        cur = bestEnd;
    }
}

void mergeAndRefineSegments(const std::vector<Eigen::Vector2d>& pts,
                            const SmartFitOptions& opts,
                            std::vector<FittedSegment>& segs)
{
    if (segs.size() < 2) return;
    const double rmsTol = std::max(0.06, 1.5 * opts.rdpEpsilonMm);
    const double maxTol = std::max(0.12, 2.5 * opts.rdpEpsilonMm);

    bool merged = true;
    while (merged && segs.size() >= 2) {
        merged = false;
        for (size_t i = 0; i + 1 < segs.size(); ++i) {
            if (segs[i].i1 != segs[i + 1].i0) continue;
            const FittedSegment comb = makeBestPrimitive(pts, segs[i].i0, segs[i + 1].i1, opts);
            if (comb.isArc == segs[i].isArc && comb.isArc == segs[i + 1].isArc &&
                comb.rms <= rmsTol && fitsCleanlyForScan(pts, comb.i0, comb.i1, opts, rmsTol, maxTol)) {
                segs[i] = comb;
                segs.erase(segs.begin() + static_cast<std::ptrdiff_t>(i + 1));
                merged = true;
                break;
            }
        }
    }

    for (size_t i = 0; i + 1 < segs.size(); ++i) {
        if (segs[i].i1 != segs[i + 1].i0) continue;
        const size_t lo = segs[i].i0 + (segs[i].isArc ? 3 : 2);
        const size_t minR = segs[i + 1].isArc ? 3u : 2u;
        if (segs[i + 1].i1 <= lo + minR) continue;
        const size_t hi = segs[i + 1].i1 - minR;

        size_t bestK = segs[i].i1;
        FittedSegment bestL = segs[i], bestR = segs[i + 1];
        double bestCost = bestL.sse + bestR.sse;
        const size_t winLo = (bestK > 12) ? std::max(lo, bestK - 12) : lo;
        const size_t winHi = std::min(hi, bestK + 12);
        for (size_t k = winLo; k <= winHi; ++k) {
            const FittedSegment candL = makeBestPrimitive(pts, segs[i].i0, k, opts);
            const FittedSegment candR = makeBestPrimitive(pts, k, segs[i + 1].i1, opts);
            if (candL.sse + candR.sse < bestCost - 1e-12) {
                bestCost = candL.sse + candR.sse; bestK = k; bestL = candL; bestR = candR;
            }
        }
        segs[i] = bestL;
        segs[i + 1] = bestR;
    }
}

Eigen::Vector2d snapToArc(const FittedSegment& arc, const Eigen::Vector2d& p)
{
    const Eigen::Vector2d d = p - arc.center;
    return (d.norm() > 1e-9) ? (arc.center + arc.radius * d.normalized()) : p;
}

Eigen::Vector2d computeJunctionPoint(const FittedSegment& a, const FittedSegment& b,
                                     const Eigen::Vector2d& rawPt, double snapTol)
{
    if (!a.isArc && !b.isArc) {
        const double denom = cross2(a.lineDir, b.lineDir);
        if (std::abs(denom) > 1e-6) {
            const Eigen::Vector2d hit = a.lineMean + (cross2(b.lineMean - a.lineMean, b.lineDir) / denom) * a.lineDir;
            if ((hit - rawPt).norm() <= snapTol) return hit;
        }
        return rawPt;
    }
    if (a.isArc && !b.isArc) return snapToArc(a, rawPt);
    if (!a.isArc && b.isArc) return snapToArc(b, rawPt);

    const Eigen::Vector2d diff = b.center - a.center;
    const double dist = diff.norm();
    if (dist > 1e-9 && dist <= a.radius + b.radius + snapTol &&
        dist >= std::abs(a.radius - b.radius) - snapTol) {
        const double x = (a.radius * a.radius - b.radius * b.radius + dist * dist) / (2.0 * dist);
        const double h = std::sqrt(std::max(0.0, a.radius * a.radius - x * x));
        const Eigen::Vector2d u = diff / dist, v(-u.y(), u.x());
        const Eigen::Vector2d p1 = a.center + x * u + h * v, p2 = a.center + x * u - h * v;
        const Eigen::Vector2d best = ((p1 - rawPt).squaredNorm() <= (p2 - rawPt).squaredNorm()) ? p1 : p2;
        if ((best - rawPt).norm() <= snapTol) return best;
    }
    return snapToArc(a, rawPt);
}

} // namespace

SmartFitResult SketchProjectionAndFit::smartFitPolylineToSketch(
    Sketch& sketch,
    const std::vector<Eigen::Vector2d>& polyline2D,
    bool closed,
    const SmartFitOptions& opts)
{
    SmartFitResult res;
    std::vector<Eigen::Vector2d> pts;
    pts.reserve(polyline2D.size() + 1);
    for (const auto& p : polyline2D) {
        if (finiteVec2(p) && (pts.empty() || (pts.back() - p).norm() > 1e-6)) pts.push_back(p);
    }
    if (closed && pts.size() >= 2 && (pts.front() - pts.back()).norm() <= kGeomTol) pts.pop_back();
    if (pts.size() < (closed ? 3u : 2u)) { res.errorCode = "ERR_INSUFFICIENT_POINTS"; return res; }

    // Step 0: Full closed circle check
    if (closed && pts.size() >= 6) {
        const CircleFit full = fitCircleTaubin(pts, 0, pts.size() - 1, opts.minRadiusMm, opts.maxRadiusMm, true);
        if (full.valid && full.rms <= std::max(0.15, 2.0 * opts.rdpEpsilonMm) &&
            (full.signedSweep * 180.0 / kPi) >= 300.0) {
            SketchPoint* cPt = sketch.addPoint(full.center.x(), full.center.y());
            cPt->setConstruction(opts.construction);
            SketchCircle* circ = sketch.addCircle(cPt, full.radius);
            circ->setConstruction(opts.construction);
            res.success = true;
            res.circleCount = 1;
            res.maxRmsMm = full.rms;
            res.createdEntityIds.push_back(circ->id());
            return res;
        }
    }

    // Step 1 & 2: RDP simplification + sharp corner detection (> cornerAngleDeg)
    const double eps = std::max(1e-4, opts.rdpEpsilonMm);
    std::vector<size_t> corners;
    if (closed) {
        size_t farIdx = 1;
        double maxD2 = -1.0;
        for (size_t i = 1; i < pts.size(); ++i) {
            const double d2 = (pts[i] - pts[0]).squaredNorm();
            if (d2 > maxD2) { maxD2 = d2; farIdx = i; }
        }
        std::vector<Eigen::Vector2d> closedPts = pts;
        closedPts.push_back(pts.front());
        std::vector<size_t> rdpIdx = simplifyRdpIndices(closedPts, 0, farIdx, eps);
        const std::vector<size_t> rdpB = simplifyRdpIndices(closedPts, farIdx, pts.size(), eps);
        for (size_t j = 1; j + 1 < rdpB.size(); ++j) rdpIdx.push_back(rdpB[j]);

        const size_t kc = rdpIdx.size();
        for (size_t j = 0; j < kc; ++j) {
            if (isSharpTurn(pts[rdpIdx[(j + kc - 1) % kc]], pts[rdpIdx[j]],
                            pts[rdpIdx[(j + 1) % kc]], opts.cornerAngleDeg)) {
                corners.push_back(rdpIdx[j]);
            }
        }
        if (!corners.empty()) {
            const size_t rot = corners.front();
            std::rotate(pts.begin(), pts.begin() + static_cast<std::ptrdiff_t>(rot), pts.end());
            for (size_t& c : corners) c = (c + pts.size() - rot) % pts.size();
            std::sort(corners.begin(), corners.end());
            corners.erase(std::unique(corners.begin(), corners.end()), corners.end());
        } else {
            corners.push_back(0);
        }
        pts.push_back(pts.front());
        corners.push_back(pts.size() - 1);
    } else {
        const std::vector<size_t> rdpIdx = simplifyRdpIndices(pts, 0, pts.size() - 1, eps);
        corners.push_back(0);
        for (size_t j = 1; j + 1 < rdpIdx.size(); ++j) {
            if (isSharpTurn(pts[rdpIdx[j - 1]], pts[rdpIdx[j]], pts[rdpIdx[j + 1]], opts.cornerAngleDeg)) {
                corners.push_back(rdpIdx[j]);
            }
        }
        corners.push_back(pts.size() - 1);
    }

    // Step 3: Fit each smooth sub-chain, refine boundaries, and wrap-merge smooth closed loops
    std::vector<FittedSegment> segs;
    for (size_t ci = 0; ci + 1 < corners.size(); ++ci) {
        std::vector<FittedSegment> chainSegs;
        fitSmoothChain(pts, corners[ci], corners[ci + 1], opts, chainSegs);
        mergeAndRefineSegments(pts, opts, chainSegs);
        for (auto& s : chainSegs) segs.push_back(s);
    }
    if (closed && segs.size() >= 3 && segs.front().isArc == segs.back().isArc) {
        std::vector<Eigen::Vector2d> wrapPts;
        for (size_t k = segs.back().i0; k <= segs.back().i1; ++k) wrapPts.push_back(pts[k]);
        for (size_t k = segs.front().i0 + 1; k <= segs.front().i1; ++k) wrapPts.push_back(pts[k]);
        const double rmsTol = std::max(0.06, 1.5 * opts.rdpEpsilonMm);
        const double maxTol = std::max(0.12, 2.5 * opts.rdpEpsilonMm);
        const FittedSegment comb = makeBestPrimitive(wrapPts, 0, wrapPts.size() - 1, opts);
        if (comb.isArc == segs.front().isArc && comb.rms <= rmsTol &&
            fitsCleanlyForScan(wrapPts, 0, wrapPts.size() - 1, opts, rmsTol, maxTol)) {
            segs.front() = comb;
            segs.front().i0 = segs.back().i0;
            segs.pop_back();
        }
    }
    if (segs.empty()) { res.errorCode = "ERR_FIT_FAILED"; return res; }
    if (closed && segs.size() < 2) {
        if (segs[0].isArc && pts.size() >= 4) {
            const CircleFit full = fitCircleTaubin(pts, 0, pts.size() - 2, opts.minRadiusMm, opts.maxRadiusMm, true);
            if (full.valid && full.rms <= std::max(0.15, 2.0 * opts.rdpEpsilonMm) &&
                (full.signedSweep * 180.0 / kPi) >= 300.0) {
                SketchPoint* cPt = sketch.addPoint(full.center.x(), full.center.y());
                cPt->setConstruction(opts.construction);
                SketchCircle* circ = sketch.addCircle(cPt, full.radius);
                circ->setConstruction(opts.construction);
                res.success = true;
                res.circleCount = 1;
                res.maxRmsMm = full.rms;
                res.createdEntityIds.push_back(circ->id());
                return res;
            }
        }
        res.errorCode = "ERR_FIT_FAILED";
        return res;
    }
    if (closed && segs.size() == 2 && !segs[0].isArc && !segs[1].isArc) {
        res.errorCode = "ERR_FIT_FAILED";
        return res;
    }

    // Step 4: Chain endpoints cleanly with shared SketchPoint* vertices
    const double snapTol = std::max(0.5, 5.0 * opts.rdpEpsilonMm);
    const size_t nSegs = segs.size();
    const size_t nVerts = closed ? nSegs : (nSegs + 1);
    std::vector<Eigen::Vector2d> vertPos(nVerts);
    for (size_t i = 0; i < nVerts; ++i) {
        if (closed) vertPos[i] = computeJunctionPoint(segs[(i + nSegs - 1) % nSegs], segs[i], pts[segs[i].i0], snapTol);
        else if (i == 0) vertPos[i] = segs.front().isArc ? snapToArc(segs.front(), pts[segs.front().i0]) : pts[segs.front().i0];
        else if (i == nSegs) vertPos[i] = segs.back().isArc ? snapToArc(segs.back(), pts[segs.back().i1]) : pts[segs.back().i1];
        else vertPos[i] = computeJunctionPoint(segs[i - 1], segs[i], pts[segs[i].i0], snapTol);
    }

    std::vector<bool> emitSeg(nSegs, false);
    size_t validSegCount = 0;
    for (size_t i = 0; i < nSegs; ++i) {
        const size_t i0 = i, i1 = closed ? ((i + 1) % nSegs) : (i + 1);
        if (i0 == i1 || !finiteVec2(vertPos[i0]) || !finiteVec2(vertPos[i1])) continue;
        if ((vertPos[i1] - vertPos[i0]).norm() <= kGeomTol) continue;
        if (segs[i].isArc && (!finiteVec2(segs[i].center) || segs[i].radius <= kGeomTol)) continue;
        emitSeg[i] = true;
        ++validSegCount;
    }
    if (validSegCount == 0) { res.errorCode = "ERR_FIT_FAILED"; return res; }

    std::vector<SketchPoint*> verts(nVerts, nullptr);
    auto getVert = [&](size_t idx) -> SketchPoint* {
        if (!verts[idx]) {
            verts[idx] = sketch.addPoint(vertPos[idx].x(), vertPos[idx].y());
            verts[idx]->setConstruction(opts.construction);
        }
        return verts[idx];
    };

    for (size_t i = 0; i < nSegs; ++i) {
        if (!emitSeg[i]) continue;
        const auto& s = segs[i];
        SketchPoint* v0 = getVert(i);
        SketchPoint* v1 = getVert(closed ? ((i + 1) % nSegs) : (i + 1));
        if (!v0 || !v1 || v0 == v1) continue;
        res.maxRmsMm = std::max(res.maxRmsMm, s.rms);
        if (s.isArc) {
            SketchPoint* cPt = sketch.addPoint(s.center.x(), s.center.y());
            cPt->setConstruction(opts.construction);
            SketchArc* arc = s.ccw ? sketch.addArc(cPt, v0, v1) : sketch.addArc(cPt, v1, v0);
            arc->setConstruction(opts.construction);
            res.createdEntityIds.push_back(arc->id());
            res.arcCount++;
        } else {
            SketchLine* line = sketch.addLine(v0, v1);
            line->setConstruction(opts.construction);
            res.createdEntityIds.push_back(line->id());
            res.lineCount++;
        }
    }

    res.success = !res.createdEntityIds.empty();
    if (!res.success) res.errorCode = "ERR_FIT_FAILED";
    return res;
}

} // namespace TubeCAD::Model
