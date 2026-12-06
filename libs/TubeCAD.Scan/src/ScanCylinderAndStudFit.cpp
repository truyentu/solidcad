// libs/TubeCAD.Scan/src/ScanCylinderAndStudFit.cpp
// Pure C++17 + Eigen3 Cylinder RANSAC+LM (5-DOF/4-DOF) & 1-Click Stud/Bolt extractor (Spec 10 §1.4).

#include <TubeCAD/Scan/ScanPrimitiveFitter.h>
#include "ScanInternalUtils.h"

#include <Eigen/Cholesky>
#include <Eigen/QR>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <utility>
#include <vector>

namespace TubeCAD::Scan {

namespace {

using namespace detail;

bool circumcircle2D(const Eigen::Vector2d& a, const Eigen::Vector2d& b, const Eigen::Vector2d& c,
                    Eigen::Vector2d& outCenter, double& outRadius) noexcept
{
    const double d = 2.0 * (a.x() * (b.y() - c.y()) + b.x() * (c.y() - a.y()) + c.x() * (a.y() - b.y()));
    if (std::abs(d) <= 1e-12) return false;
    const double a2 = a.squaredNorm(), b2 = b.squaredNorm(), c2 = c.squaredNorm();
    outCenter = Eigen::Vector2d(
        (a2 * (b.y() - c.y()) + b2 * (c.y() - a.y()) + c2 * (a.y() - b.y())) / d,
        (a2 * (c.x() - b.x()) + b2 * (a.x() - c.x()) + c2 * (b.x() - a.x())) / d);
    outRadius = (a - outCenter).norm();
    return outCenter.allFinite() && std::isfinite(outRadius) && outRadius > 1e-9;
}

bool fitAlgebraicCircle2D(const std::vector<Eigen::Vector2d>& pts, Eigen::Vector2d& outCenter, double& outRadius)
{
    if (pts.size() < 3ULL) return false;
    Eigen::Vector2d mean = Eigen::Vector2d::Zero();
    for (const auto& p : pts) mean += p;
    mean /= static_cast<double>(pts.size());

    Eigen::Matrix3d ata = Eigen::Matrix3d::Zero();
    Eigen::Vector3d atb = Eigen::Vector3d::Zero();
    for (const auto& p : pts) {
        const Eigen::Vector2d q = p - mean;
        const Eigen::Vector3d row(2.0 * q.x(), 2.0 * q.y(), 1.0);
        ata.noalias() += row * row.transpose();
        atb.noalias() += row * q.squaredNorm();
    }
    const Eigen::Vector3d sol = ata.colPivHouseholderQr().solve(atb);
    const double rSq = sol[2] + sol[0] * sol[0] + sol[1] * sol[1];
    if (!sol.allFinite() || !std::isfinite(rSq) || rSq <= 1e-12) return false;
    outCenter = mean + sol.head<2>();
    outRadius = std::sqrt(rSq);
    return outCenter.allFinite() && std::isfinite(outRadius);
}

struct CylinderHypothesis {
    bool valid = false;
    Eigen::Vector3d origin = Eigen::Vector3d::Zero();
    Eigen::Vector3d axis = Eigen::Vector3d::UnitZ();
    double radius = 0.0;
    size_t inlierCount = 0ULL;
    double msacScore = std::numeric_limits<double>::infinity();
};

void evaluateCandidate(const std::vector<Eigen::Vector3d>& pts, const std::vector<Eigen::Vector3d>& norms,
                       const std::vector<size_t>& evalIdx, const Eigen::Vector3d& axis,
                       const Eigen::Vector3d& u, const Eigen::Vector3d& v, const Eigen::Vector2d& c2d,
                       double radius, const CylinderFitOptions& opts, CylinderHypothesis& best) noexcept
{
    if (!c2d.allFinite() || !std::isfinite(radius) || radius < opts.minRadiusMm || radius > opts.maxRadiusMm) return;
    const double thresh = opts.distanceThresholdMm, threshSq = thresh * thresh;
    size_t inliers = 0ULL;
    double msac = 0.0;
    for (size_t idx : evalIdx) {
        if (std::abs(norms[idx].dot(axis)) >= opts.maxNormalAxisDot) { msac += threshSq; continue; }
        const double err = std::abs(std::hypot(pts[idx].dot(u) - c2d.x(), pts[idx].dot(v) - c2d.y()) - radius);
        if (err <= thresh) { ++inliers; msac += err * err; } else { msac += threshSq; }
    }
    if (inliers > best.inlierCount || (inliers == best.inlierCount && msac < best.msacScore)) {
        best = CylinderHypothesis{true, c2d.x() * u + c2d.y() * v, axis, radius, inliers, msac};
    }
}

void collectCylinderInliers(const std::vector<Eigen::Vector3d>& pts, const std::vector<Eigen::Vector3d>& norms,
                            const Eigen::Vector3d& origin, const Eigen::Vector3d& axis, double radius,
                            const CylinderFitOptions& opts, std::vector<size_t>& outInliers)
{
    outInliers.clear();
    outInliers.reserve(pts.size());
    for (size_t i = 0; i < pts.size(); ++i) {
        if (std::abs(norms[i].dot(axis)) >= opts.maxNormalAxisDot) continue;
        const Eigen::Vector3d d = pts[i] - origin;
        if (std::abs((d - d.dot(axis) * axis).norm() - radius) <= opts.distanceThresholdMm) outInliers.push_back(i);
    }
}

double evalCylinderCost(const std::vector<Eigen::Vector3d>& pts, const std::vector<size_t>& inliers,
                        const Eigen::Vector3d& origin, const Eigen::Vector3d& axis, double radius) noexcept
{
    double sumSq = 0.0;
    for (size_t idx : inliers) {
        const Eigen::Vector3d d = pts[idx] - origin;
        const double f = (d - d.dot(axis) * axis).norm() - radius;
        sumSq += f * f;
    }
    return sumSq;
}

void recenterOriginOnInliers(const std::vector<Eigen::Vector3d>& pts, const std::vector<size_t>& inliers,
                             const Eigen::Vector3d& axis, Eigen::Vector3d& origin) noexcept
{
    if (inliers.empty()) return;
    double meanS = 0.0;
    for (size_t idx : inliers) meanS += (pts[idx] - origin).dot(axis);
    origin += (meanS / static_cast<double>(inliers.size())) * axis;
}

void refineCylinderLm(const std::vector<Eigen::Vector3d>& pts, const std::vector<size_t>& inliers,
                      const CylinderFitOptions& opts, Eigen::Vector3d& origin, Eigen::Vector3d& axis,
                      double& radius, int maxIters)
{
    const bool lockedRadius = (opts.lockedRadiusMm > 0.0);
    if (lockedRadius) radius = opts.lockedRadiusMm;
    recenterOriginOnInliers(pts, inliers, axis, origin);

    double cost = evalCylinderCost(pts, inliers, origin, axis, radius), lambda = 1e-3;
    for (int iter = 0; iter < maxIters; ++iter) {
        Eigen::Vector3d u, v;
        buildOrthonormalFrame(axis, u, v);
        Eigen::Matrix<double, 5, 5> H5 = Eigen::Matrix<double, 5, 5>::Zero();
        Eigen::Matrix<double, 5, 1> g5 = Eigen::Matrix<double, 5, 1>::Zero();
        for (size_t idx : inliers) {
            const Eigen::Vector3d d = pts[idx] - origin;
            const double z = d.dot(axis);
            const Eigen::Vector3d rVec = d - z * axis;
            const double rho = rVec.norm();
            if (rho <= 1e-12) continue;
            const Eigen::Vector3d rHat = rVec / rho;
            const double ru = rHat.dot(u), rv = rHat.dot(v);
            Eigen::Matrix<double, 5, 1> J;
            J << -ru, -rv, -z * ru, -z * rv, -1.0;
            H5.noalias() += J * J.transpose();
            g5.noalias() += J * (rho - radius);
        }

        bool accepted = false;
        for (int tries = 0; tries < 8; ++tries) {
            Eigen::Matrix<double, 5, 1> delta = Eigen::Matrix<double, 5, 1>::Zero();
            if (lockedRadius) {
                Eigen::Matrix4d H4 = H5.topLeftCorner<4, 4>();
                for (int k = 0; k < 4; ++k) H4(k, k) += lambda * std::max(H4(k, k), 1e-6) + 1e-12;
                delta.head<4>() = H4.ldlt().solve(-g5.head<4>());
            } else {
                Eigen::Matrix<double, 5, 5> Hd = H5;
                for (int k = 0; k < 5; ++k) Hd(k, k) += lambda * std::max(Hd(k, k), 1e-6) + 1e-12;
                delta = Hd.ldlt().solve(-g5);
            }
            if (!delta.allFinite()) { lambda *= 5.0; continue; }

            const Eigen::Vector3d cTrial = origin + delta[0] * u + delta[1] * v;
            Eigen::Vector3d aTrial = axis + delta[2] * u + delta[3] * v;
            const double aLen = aTrial.norm();
            const double rTrial = lockedRadius ? opts.lockedRadiusMm : (radius + delta[4]);
            if (!cTrial.allFinite() || !std::isfinite(aLen) || aLen <= 1e-12 ||
                !std::isfinite(rTrial) || rTrial < opts.minRadiusMm || rTrial > opts.maxRadiusMm) {
                lambda *= 5.0; continue;
            }
            aTrial /= aLen;
            const double newCost = evalCylinderCost(pts, inliers, cTrial, aTrial, rTrial);
            if (newCost < cost) {
                const double dE = cost - newCost;
                origin = cTrial; axis = aTrial; radius = rTrial;
                recenterOriginOnInliers(pts, inliers, axis, origin);
                cost = newCost;
                lambda = std::max(1e-9, lambda * 0.3);
                accepted = true;
                if (dE < 1e-9) return;
                break;
            }
            lambda = std::min(1e9, lambda * 5.0);
        }
        if (!accepted) break;
    }
}

double computeArcCoverageDeg(const std::vector<Eigen::Vector3d>& pts, const std::vector<size_t>& inliers,
                             const Eigen::Vector3d& origin, const Eigen::Vector3d& axis)
{
    if (inliers.size() < 2ULL) return 0.0;
    Eigen::Vector3d u, v;
    buildOrthonormalFrame(axis, u, v);
    std::vector<double> angles;
    angles.reserve(inliers.size());
    for (size_t idx : inliers) {
        const Eigen::Vector3d d = pts[idx] - origin;
        const double x = d.dot(u), y = d.dot(v);
        if (x * x + y * y > 1e-18) angles.push_back(std::atan2(y, x));
    }
    if (angles.size() < 2ULL) return 0.0;
    std::sort(angles.begin(), angles.end());
    double maxGap = (angles.front() + 2.0 * kPi) - angles.back();
    for (size_t i = 1; i < angles.size(); ++i) maxGap = std::max(maxGap, angles[i] - angles[i - 1ULL]);
    return std::clamp((2.0 * kPi - maxGap) * (180.0 / kPi), 0.0, 360.0);
}

std::string suggestMetricThread(double diameterMm)
{
    static constexpr std::array<std::pair<const char*, double>, 8> kThreads = {{
        {"M5", 5.0}, {"M6", 6.0}, {"M8", 8.0}, {"M10", 10.0},
        {"M12", 12.0}, {"M14", 14.0}, {"M16", 16.0}, {"M20", 20.0}
    }};
    const char* bestName = "Custom";
    double bestDiff = std::numeric_limits<double>::infinity();
    for (const auto& t : kThreads) {
        const double diff = std::abs(diameterMm - t.second);
        if (diff < bestDiff) { bestDiff = diff; bestName = t.first; }
    }
    return (bestDiff <= 1.2) ? std::string(bestName) : std::string("Custom");
}

} // namespace

CylinderFitResult fitCylinderRansacLm(const std::vector<Eigen::Vector3d>& points,
                                      const std::vector<Eigen::Vector3d>& normals,
                                      const CylinderFitOptions& opts)
{
    CylinderFitResult res;
    if (points.size() != normals.size()) { res.errorCode = "ERR_MISMATCHED_NORMALS"; return res; }

    std::vector<Eigen::Vector3d> pts, norms;
    pts.reserve(points.size()); norms.reserve(normals.size());
    for (size_t i = 0; i < points.size(); ++i) {
        if (!points[i].allFinite() || !normals[i].allFinite()) continue;
        const double nLen = normals[i].norm();
        if (!std::isfinite(nLen) || nLen <= 1e-12) continue;
        pts.push_back(points[i]);
        norms.push_back(normals[i] / nLen);
    }
    const size_t n = pts.size();
    if (n < 6ULL) { res.errorCode = "ERR_INSUFFICIENT_POINTS"; return res; }
    if (opts.lockedRadiusMm < 0.0 || !std::isfinite(opts.lockedRadiusMm)) {
        res.errorCode = "ERR_INVALID_LOCKED_RADIUS";
        return res;
    }

    std::vector<size_t> evalIdx;
    const size_t stride = std::max<size_t>(1ULL, n / 4000ULL);
    evalIdx.reserve((n + stride - 1ULL) / stride);
    for (size_t i = 0; i < n; i += stride) evalIdx.push_back(i);

    std::mt19937 rng(opts.seed);
    std::uniform_int_distribution<size_t> dist(0ULL, n - 1ULL);
    const int maxRansac = std::max(1, opts.maxRansacIterations);
    const bool lockedRadius = (opts.lockedRadiusMm > 0.0);
    CylinderHypothesis best;

    for (int iter = 0; iter < maxRansac; ++iter) {
        const size_t i1 = dist(rng), i2 = dist(rng);
        if (i1 == i2) continue;
        const Eigen::Vector3d cross = norms[i1].cross(norms[i2]);
        const double crossLen = cross.norm();
        if (!std::isfinite(crossLen) || crossLen <= 0.15) continue;

        const Eigen::Vector3d axis = cross / crossLen;
        Eigen::Vector3d u, v;
        buildOrthonormalFrame(axis, u, v);
        const Eigen::Vector2d q1(pts[i1].dot(u), pts[i1].dot(v));
        const Eigen::Vector2d q2(pts[i2].dot(u), pts[i2].dot(v));
        Eigen::Vector2d m1(norms[i1].dot(u), norms[i1].dot(v));
        Eigen::Vector2d m2(norms[i2].dot(u), norms[i2].dot(v));
        if (m1.norm() <= 1e-6 || m2.norm() <= 1e-6) continue;
        m1.normalize(); m2.normalize();

        if (lockedRadius) {
            const double R = opts.lockedRadiusMm;
            evaluateCandidate(pts, norms, evalIdx, axis, u, v, 0.5 * ((q1 - R * m1) + (q2 - R * m2)), R, opts, best);
            evaluateCandidate(pts, norms, evalIdx, axis, u, v, 0.5 * ((q1 + R * m1) + (q2 + R * m2)), R, opts, best);
            continue;
        }

        const double det = m1.x() * (-m2.y()) - m1.y() * (-m2.x());
        if (std::abs(det) > 0.1) {
            const Eigen::Vector2d dq = q2 - q1;
            const double t1 = (dq.x() * (-m2.y()) - dq.y() * (-m2.x())) / det;
            const double t2 = (m1.x() * dq.y() - m1.y() * dq.x()) / det;
            if (std::isfinite(t1) && std::isfinite(t2) && (t1 * t2 > 0.0)) {
                const double r1 = std::abs(t1), r2 = std::abs(t2);
                if (std::abs(r1 - r2) <= 0.35 * std::max(r1, r2) + 2.0) {
                    evaluateCandidate(pts, norms, evalIdx, axis, u, v,
                                      0.5 * ((q1 + t1 * m1) + (q2 + t2 * m2)), 0.5 * (r1 + r2), opts, best);
                }
            }
        }

        const size_t i3 = dist(rng);
        if (i3 != i1 && i3 != i2 && std::abs(norms[i3].dot(axis)) < opts.maxNormalAxisDot) {
            Eigen::Vector2d c2d; double rEst = 0.0;
            if (circumcircle2D(q1, q2, Eigen::Vector2d(pts[i3].dot(u), pts[i3].dot(v)), c2d, rEst)) {
                evaluateCandidate(pts, norms, evalIdx, axis, u, v, c2d, rEst, opts, best);
            }
        }
    }
    if (!best.valid) { res.errorCode = "ERR_CYLINDER_NOT_FOUND"; return res; }

    std::vector<size_t> inliers;
    collectCylinderInliers(pts, norms, best.origin, best.axis, best.radius, opts, inliers);
    if (inliers.size() < 6ULL) { res.errorCode = "ERR_CYLINDER_INSUFFICIENT_INLIERS"; return res; }

    Eigen::Vector3d origin = best.origin, axis = best.axis;
    double radius = lockedRadius ? opts.lockedRadiusMm : best.radius;

    if (!lockedRadius) {
        Eigen::Vector3d u, v;
        buildOrthonormalFrame(axis, u, v);
        std::vector<Eigen::Vector2d> proj;
        proj.reserve(inliers.size());
        for (size_t idx : inliers) proj.emplace_back(pts[idx].dot(u), pts[idx].dot(v));
        Eigen::Vector2d cAlg; double rAlg = 0.0;
        if (fitAlgebraicCircle2D(proj, cAlg, rAlg) && rAlg >= opts.minRadiusMm && rAlg <= opts.maxRadiusMm) {
            const Eigen::Vector3d algOrig = cAlg.x() * u + cAlg.y() * v;
            if (evalCylinderCost(pts, inliers, algOrig, axis, rAlg) < evalCylinderCost(pts, inliers, origin, axis, radius)) {
                origin = algOrig; radius = rAlg;
            }
        }
    }

    refineCylinderLm(pts, inliers, opts, origin, axis, radius, std::max(1, opts.maxLmIterations));
    std::vector<size_t> refinedInliers;
    collectCylinderInliers(pts, norms, origin, axis, radius, opts, refinedInliers);
    if (refinedInliers.size() >= 6ULL) {
        inliers.swap(refinedInliers);
        refineCylinderLm(pts, inliers, opts, origin, axis, radius, 5);
    }

    double zMin = std::numeric_limits<double>::infinity(), zMax = -std::numeric_limits<double>::infinity(), sumSq = 0.0;
    for (size_t idx : inliers) {
        const Eigen::Vector3d d = pts[idx] - origin;
        const double z = d.dot(axis);
        zMin = std::min(zMin, z); zMax = std::max(zMax, z);
        const double err = (d - z * axis).norm() - radius;
        sumSq += err * err;
    }
    res.valid = true;
    res.axisOrigin = origin + 0.5 * (zMin + zMax) * axis;
    res.axisDirection = axis;
    res.radiusMm = radius;
    res.lengthMm = std::max(0.0, zMax - zMin);
    res.rmsErrorMm = std::sqrt(sumSq / static_cast<double>(inliers.size()));
    res.arcCoverageDeg = computeArcCoverageDeg(pts, inliers, res.axisOrigin, res.axisDirection);
    res.inlierCount = inliers.size();
    res.inlierRatio = static_cast<double>(inliers.size()) / static_cast<double>(n);
    if (res.arcCoverageDeg < 60.0) res.warningCode = "WARN_LOW_ARC_COVERAGE";
    return res;
}

StudBoltResult extractStudBolt(const ImmutableRawMesh& mesh, const ScanBvh& bvh,
                               const Eigen::Vector3d& clickPoint, const StudBoltOptions& opts)
{
    StudBoltResult res;
    if (mesh.empty() || bvh.empty() || bvh.mesh().get() != &mesh ||
        !clickPoint.allFinite() || !std::isfinite(opts.searchRadiusMm) || opts.searchRadiusMm <= 1e-6) {
        res.errorCode = "ERR_INVALID_INPUT";
        return res;
    }

    std::vector<uint32_t> localTris;
    ScanBvh::QueryFilter radiusFilter;
    if (opts.filter) {
        radiusFilter.cropBox = opts.filter->cropBox;
        radiusFilter.hiddenFlags = opts.filter->hiddenFlags;
    }
    bvh.queryRadius(clickPoint, opts.searchRadiusMm, localTris, opts.filter ? &radiusFilter : nullptr);
    if (localTris.size() < 12ULL) { res.errorCode = "ERR_INSUFFICIENT_LOCAL_MESH"; return res; }

    const float* verts = mesh.vertexData();
    const float* normals = mesh.faceNormalData();
    std::vector<Eigen::Vector3d> triNormals(localTris.size()), triCentroids(localTris.size());
    for (size_t i = 0; i < localTris.size(); ++i) {
        triNormals[i] = loadUnitFaceNormal(verts, normals, localTris[i]);
        triCentroids[i] = loadTriCentroid(verts, localTris[i]);
    }

    const size_t probeStep = std::max<size_t>(1ULL, localTris.size() / 32ULL);
    Eigen::Vector3d dominantNormal = Eigen::Vector3d::Zero();
    size_t dominantCount = 0ULL;
    for (size_t i = 0; i < localTris.size(); i += probeStep) {
        if (triNormals[i].squaredNorm() <= 1e-12) continue;
        size_t cnt = 0ULL;
        for (const auto& n : triNormals) { if (std::abs(n.dot(triNormals[i])) > 0.90) ++cnt; }
        if (cnt > dominantCount) { dominantCount = cnt; dominantNormal = triNormals[i]; }
    }

    const double shaftTol = (std::isfinite(opts.shaftDistanceTolMm) && opts.shaftDistanceTolMm > 0.0)
        ? opts.shaftDistanceTolMm : 0.8;
    const double fallbackTol = (std::isfinite(opts.fallbackShaftDistanceTolMm) && opts.fallbackShaftDistanceTolMm > 0.0)
        ? opts.fallbackShaftDistanceTolMm : 1.5;
    const double refineMargin = (std::isfinite(opts.shaftRefineMarginMm) && opts.shaftRefineMarginMm > 0.0)
        ? opts.shaftRefineMarginMm : 2.0;
    const double radialClearance = (std::isfinite(opts.baseRadialClearanceMm) && opts.baseRadialClearanceMm >= 0.0)
        ? opts.baseRadialClearanceMm : 0.5;
    const double baseMinSigma = (std::isfinite(opts.baseMinSigmaMm) && opts.baseMinSigmaMm > 0.0)
        ? opts.baseMinSigmaMm : 0.02;

    CylinderFitOptions cylOpts;
    cylOpts.seed = 42U; cylOpts.maxRansacIterations = 300; cylOpts.distanceThresholdMm = shaftTol;
    cylOpts.minRadiusMm = opts.minShaftRadiusMm; cylOpts.maxRadiusMm = opts.maxShaftRadiusMm;

    CylinderFitResult shaftFit;
    std::vector<Eigen::Vector3d> shaftPts, shaftNorms;
    if (dominantCount * 100ULL >= localTris.size() * 15ULL && dominantNormal.squaredNorm() > 0.5) {
        std::vector<uint32_t> shaftTris;
        for (size_t i = 0; i < localTris.size(); ++i) {
            if (triNormals[i].squaredNorm() > 0.5 && std::abs(triNormals[i].dot(dominantNormal)) < 0.45) {
                shaftTris.push_back(localTris[i]);
            }
        }
        if (shaftTris.size() >= 6ULL) {
            collectUniqueVerticesFromTriangles(mesh, shaftTris, shaftPts, &shaftNorms);
            shaftFit = fitCylinderRansacLm(shaftPts, shaftNorms, cylOpts);
        }
    }

    if (!shaftFit.valid) {
        cylOpts.distanceThresholdMm = fallbackTol;
        shaftFit = fitCylinderRansacLm(triCentroids, triNormals, cylOpts);
        if (shaftFit.valid) {
            std::vector<uint32_t> refTris;
            for (size_t i = 0; i < localTris.size(); ++i) {
                if (std::abs(triNormals[i].dot(shaftFit.axisDirection)) >= 0.45) continue;
                const Eigen::Vector3d d = triCentroids[i] - shaftFit.axisOrigin;
                if (std::abs((d - d.dot(shaftFit.axisDirection) * shaftFit.axisDirection).norm() - shaftFit.radiusMm) <= refineMargin) {
                    refTris.push_back(localTris[i]);
                }
            }
            if (refTris.size() >= 6ULL) {
                collectUniqueVerticesFromTriangles(mesh, refTris, shaftPts, &shaftNorms);
                const auto polished = fitCylinderRansacLm(shaftPts, shaftNorms, cylOpts);
                if (polished.valid) shaftFit = polished;
            }
        }
    }
    if (!shaftFit.valid) { res.errorCode = "ERR_STUD_SHAFT_FIT_FAILED"; return res; }

    const bool filterFrontBase = opts.filter && opts.filter->frontFacingOnly &&
        opts.filter->viewToCameraDir.allFinite() && opts.filter->viewToCameraDir.squaredNorm() > 0.5;
    const Eigen::Vector3d viewToCam = filterFrontBase ? opts.filter->viewToCameraDir.normalized() : Eigen::Vector3d::Zero();
    const double minFacingCos = filterFrontBase ? opts.filter->minFacingCos : -2.0;

    std::vector<uint32_t> frontOuterBaseTris, frontAllBaseTris, outerBaseTris, allBaseTris;
    for (size_t i = 0; i < localTris.size(); ++i) {
        if (std::abs(triNormals[i].dot(shaftFit.axisDirection)) <= 0.90) continue;
        const Eigen::Vector3d d = triCentroids[i] - shaftFit.axisOrigin;
        const bool isOuter = (d - d.dot(shaftFit.axisDirection) * shaftFit.axisDirection).norm() > shaftFit.radiusMm + radialClearance;
        allBaseTris.push_back(localTris[i]);
        if (isOuter) outerBaseTris.push_back(localTris[i]);
        if (filterFrontBase && triNormals[i].dot(viewToCam) > minFacingCos) {
            frontAllBaseTris.push_back(localTris[i]);
            if (isOuter) frontOuterBaseTris.push_back(localTris[i]);
        }
    }
    const auto& chosenBaseTris = (frontOuterBaseTris.size() >= 3ULL) ? frontOuterBaseTris
                               : (frontAllBaseTris.size() >= 3ULL) ? frontAllBaseTris
                               : (outerBaseTris.size() >= 3ULL) ? outerBaseTris
                               : allBaseTris;
    if (chosenBaseTris.size() < 2ULL) { res.errorCode = "ERR_STUD_BASE_NOT_FOUND"; return res; }

    std::vector<Eigen::Vector3d> basePts;
    collectUniqueVerticesFromTriangles(mesh, chosenBaseTris, basePts, nullptr);
    PlaneFitOptions baseOpts;
    baseOpts.minSigmaMm = baseMinSigma;
    if (filterFrontBase) baseOpts.preferredNormalHint = viewToCam;
    const PlaneFitResult baseFit = fitPlaneIrls(basePts, baseOpts);
    if (!baseFit.valid) { res.errorCode = "ERR_STUD_BASE_FIT_FAILED"; return res; }

    const double denom = shaftFit.axisDirection.dot(baseFit.normal);
    if (!std::isfinite(denom) || std::abs(denom) < 0.5) { res.errorCode = "ERR_STUD_AXIS_PARALLEL_BASE"; return res; }

    const double tHit = (baseFit.origin - shaftFit.axisOrigin).dot(baseFit.normal) / denom;
    const Eigen::Vector3d basePoint = shaftFit.axisOrigin + tHit * shaftFit.axisDirection;
    Eigen::Vector3d axisDir = shaftFit.axisDirection;
    double meanAxial = 0.0;
    if (!shaftPts.empty()) {
        for (const auto& p : shaftPts) meanAxial += (p - basePoint).dot(axisDir);
        meanAxial /= static_cast<double>(shaftPts.size());
    } else {
        meanAxial = (shaftFit.axisOrigin - basePoint).dot(axisDir);
    }
    if (meanAxial < 0.0) axisDir = -axisDir;

    res.valid = true;
    res.basePoint = basePoint;
    res.axisDirection = axisDir;
    res.shaftRadiusMm = shaftFit.radiusMm;
    res.suggestedThread = suggestMetricThread(2.0 * shaftFit.radiusMm);
    res.shaftRmsMm = shaftFit.rmsErrorMm;
    res.baseRmsMm = baseFit.rmsErrorMm;
    res.shaftInliers = shaftFit.inlierCount;
    res.baseInliers = baseFit.inlierCount;
    return res;
}

} // namespace TubeCAD::Scan
