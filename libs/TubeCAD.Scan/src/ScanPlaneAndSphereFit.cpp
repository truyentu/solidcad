// libs/TubeCAD.Scan/src/ScanPlaneAndSphereFit.cpp
// Pure C++17 + Eigen3 Plane IRLS, Sphere IRLS, 3D Line PCA & Hole Center fitting (Spec 10 §1.3-§1.4).

#include <TubeCAD/Scan/ScanPrimitiveFitter.h>
#include "ScanInternalUtils.h"

#include <Eigen/Cholesky>
#include <Eigen/Eigenvalues>
#include <Eigen/QR>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::Scan {

namespace {

using namespace detail;

std::vector<Eigen::Vector3d> filterFinitePoints(const std::vector<Eigen::Vector3d>& input)
{
    std::vector<Eigen::Vector3d> out;
    out.reserve(input.size());
    for (const auto& p : input) {
        if (p.allFinite()) out.push_back(p);
    }
    return out;
}

void computeHuberWeights(const std::vector<double>& absRes, double minSigma, double huberK, double hardCutK,
                         size_t minInliers, std::vector<double>& outWeights, double& outHardT, bool& outUseHard)
{
    const double sigma = std::max(minSigma, kMadScale * computeMedian(absRes));
    const double huberT = huberK * sigma;
    outHardT = hardCutK * sigma;
    size_t underHard = 0ULL;
    for (double r : absRes) { if (r <= outHardT) ++underHard; }
    outUseHard = (underHard >= minInliers);
    outWeights.resize(absRes.size());
    for (size_t i = 0; i < absRes.size(); ++i) {
        const double r = absRes[i];
        if (outUseHard && r > outHardT) outWeights[i] = 0.0;
        else if (r <= huberT) outWeights[i] = 1.0;
        else outWeights[i] = huberT / r;
    }
}

void summarizeResiduals(const std::vector<double>& absRes, double minSigma, double hardCutK, size_t minInliers,
                        double& outRms, double& outMax, double& outRatio, size_t& outCount)
{
    const double hardT = hardCutK * std::max(minSigma, kMadScale * computeMedian(absRes));
    size_t underHard = 0ULL;
    for (double r : absRes) { if (r <= hardT) ++underHard; }
    const bool useInliers = (underHard >= minInliers);
    double sumSq = 0.0, maxErr = 0.0;
    size_t used = 0ULL;
    for (double r : absRes) {
        if (useInliers && r > hardT) continue;
        sumSq += r * r;
        if (r > maxErr) maxErr = r;
        ++used;
    }
    outCount = used;
    outRatio = absRes.empty() ? 0.0 : static_cast<double>(used) / static_cast<double>(absRes.size());
    outRms = (used > 0ULL) ? std::sqrt(sumSq / static_cast<double>(used)) : 0.0;
    outMax = maxErr;
}

bool computeWeightedPlane(const std::vector<Eigen::Vector3d>& pts, const std::vector<double>& weights,
                          Eigen::Vector3d& outOrigin, Eigen::Vector3d& outNormal)
{
    double wSum = 0.0;
    Eigen::Vector3d mean = Eigen::Vector3d::Zero();
    for (size_t i = 0; i < pts.size(); ++i) {
        if (weights[i] <= 0.0) continue;
        mean += weights[i] * pts[i];
        wSum += weights[i];
    }
    if (!std::isfinite(wSum) || wSum <= 1e-18) return false;
    mean /= wSum;

    Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
    for (size_t i = 0; i < pts.size(); ++i) {
        if (weights[i] <= 0.0) continue;
        const Eigen::Vector3d d = pts[i] - mean;
        cov.noalias() += weights[i] * (d * d.transpose());
    }
    cov /= wSum;

    Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> eig(cov);
    if (eig.info() != Eigen::Success) return false;
    const Eigen::Vector3d vals = eig.eigenvalues();
    if (!vals.allFinite() || vals[2] <= 1e-18 || vals[1] < 1e-8 * vals[2]) return false;
    const Eigen::Vector3d n = eig.eigenvectors().col(0).normalized();
    if (!n.allFinite()) return false;
    outOrigin = mean;
    outNormal = n;
    return true;
}

bool fitCircle2D(const std::vector<Eigen::Vector2d>& pts, Eigen::Vector2d& outCenter, double& outRadius)
{
    if (pts.size() < 3ULL) return false;
    Eigen::Vector2d mean = Eigen::Vector2d::Zero();
    for (const auto& p : pts) mean += p;
    mean /= static_cast<double>(pts.size());

    const Eigen::Index n = static_cast<Eigen::Index>(pts.size());
    Eigen::Matrix<double, Eigen::Dynamic, 3> A(n, 3);
    Eigen::VectorXd b(n);
    for (Eigen::Index i = 0; i < n; ++i) {
        const Eigen::Vector2d q = pts[static_cast<size_t>(i)] - mean;
        A(i, 0) = 2.0 * q.x(); A(i, 1) = 2.0 * q.y(); A(i, 2) = 1.0;
        b[i] = q.squaredNorm();
    }
    auto qr = A.colPivHouseholderQr();
    if (qr.rank() < 3) return false;
    const Eigen::Vector3d sol = qr.solve(b);
    const double rSq = sol[2] + sol[0] * sol[0] + sol[1] * sol[1];
    if (!sol.allFinite() || !std::isfinite(rSq) || rSq <= 1e-12) return false;

    Eigen::Vector2d c = mean + sol.head<2>();
    double r = std::sqrt(rSq);
    auto evalCost = [&](const Eigen::Vector2d& cc, double rr) noexcept {
        double s = 0.0;
        for (const auto& p : pts) { const double e = (p - cc).norm() - rr; s += e * e; }
        return s;
    };

    double lambda = 1e-3, cost = evalCost(c, r);
    for (int iter = 0; iter < 8; ++iter) {
        Eigen::Matrix3d H = Eigen::Matrix3d::Zero();
        Eigen::Vector3d g = Eigen::Vector3d::Zero();
        for (const auto& p : pts) {
            const Eigen::Vector2d diff = p - c;
            const double d = diff.norm();
            if (d <= 1e-12) continue;
            const Eigen::Vector3d J(-diff.x() / d, -diff.y() / d, -1.0);
            H.noalias() += J * J.transpose();
            g.noalias() += J * (d - r);
        }
        bool accepted = false;
        for (int tries = 0; tries < 6; ++tries) {
            Eigen::Matrix3d Hd = H;
            for (int k = 0; k < 3; ++k) Hd(k, k) += lambda * std::max(H(k, k), 1e-6) + 1e-12;
            const Eigen::Vector3d step = Hd.ldlt().solve(-g);
            if (!step.allFinite() || r + step[2] <= 1e-9) { lambda *= 5.0; continue; }
            const double nc = evalCost(c + step.head<2>(), r + step[2]);
            if (nc < cost) {
                const double dC = cost - nc;
                c += step.head<2>(); r += step[2]; cost = nc;
                lambda = std::max(1e-9, lambda * 0.3);
                accepted = true;
                if (dC < 1e-12) iter = 8;
                break;
            }
            lambda = std::min(1e9, lambda * 5.0);
        }
        if (!accepted) break;
    }
    if (!c.allFinite() || !std::isfinite(r) || r <= 1e-9) return false;
    outCenter = c;
    outRadius = r;
    return true;
}

} // namespace

PlaneFitResult fitPlaneIrls(const std::vector<Eigen::Vector3d>& points, const PlaneFitOptions& opts)
{
    PlaneFitResult res;
    const std::vector<Eigen::Vector3d> pts = filterFinitePoints(points);
    if (pts.size() < 3ULL) { res.errorCode = "ERR_INSUFFICIENT_POINTS"; return res; }

    const size_t n = pts.size();
    std::vector<double> weights(n, 1.0), absRes(n, 0.0);
    Eigen::Vector3d origin = Eigen::Vector3d::Zero(), normal = Eigen::Vector3d::UnitZ();
    if (!computeWeightedPlane(pts, weights, origin, normal)) {
        res.errorCode = "ERR_COLLINEAR_POINTS";
        return res;
    }

    const int maxIters = std::max(0, opts.maxIterations);
    const double minSigma = std::max(1e-6, opts.minSigmaMm);
    for (int iter = 0; iter < maxIters; ++iter) {
        for (size_t i = 0; i < n; ++i) absRes[i] = std::abs((pts[i] - origin).dot(normal));
        double hardT = 0.0; bool useHard = false;
        computeHuberWeights(absRes, minSigma, opts.huberK, opts.hardCutK, 3ULL, weights, hardT, useHard);
        Eigen::Vector3d nextOrigin, nextNormal;
        if (!computeWeightedPlane(pts, weights, nextOrigin, nextNormal)) break;
        if (nextNormal.dot(normal) < 0.0) nextNormal = -nextNormal;
        origin = nextOrigin;
        normal = nextNormal;
    }

    if (opts.preferredNormalHint.allFinite() && opts.preferredNormalHint.squaredNorm() > 1e-12 &&
        normal.dot(opts.preferredNormalHint) < 0.0) {
        normal = -normal;
    }
    for (size_t i = 0; i < n; ++i) absRes[i] = std::abs((pts[i] - origin).dot(normal));

    buildOrthonormalFrame(normal, res.uAxis, res.vAxis);
    res.valid = true;
    res.origin = origin;
    res.normal = normal;
    summarizeResiduals(absRes, minSigma, opts.hardCutK, 3ULL,
                       res.rmsErrorMm, res.maxErrorMm, res.inlierRatio, res.inlierCount);
    return res;
}

SphereFitResult fitSphereIrls(const std::vector<Eigen::Vector3d>& points, const SphereFitOptions& opts)
{
    SphereFitResult res;
    const std::vector<Eigen::Vector3d> pts = filterFinitePoints(points);
    if (pts.size() < 4ULL) { res.errorCode = "ERR_INSUFFICIENT_POINTS"; return res; }

    const size_t n = pts.size();
    Eigen::Vector3d mean = Eigen::Vector3d::Zero();
    for (const auto& p : pts) mean += p;
    mean /= static_cast<double>(n);

    const size_t stride = std::max<size_t>(1ULL, n / 20000ULL);
    const size_t initCount = (n + stride - 1ULL) / stride;
    Eigen::Matrix<double, Eigen::Dynamic, 4> A(static_cast<Eigen::Index>(initCount), 4);
    Eigen::VectorXd b(static_cast<Eigen::Index>(initCount));
    Eigen::Index row = 0;
    for (size_t i = 0; i < n; i += stride, ++row) {
        const Eigen::Vector3d q = pts[i] - mean;
        A(row, 0) = 2.0 * q.x(); A(row, 1) = 2.0 * q.y(); A(row, 2) = 2.0 * q.z(); A(row, 3) = 1.0;
        b[row] = q.squaredNorm();
    }

    auto qr = A.colPivHouseholderQr();
    if (qr.rank() < 4) { res.errorCode = "ERR_DEGENERATE_SPHERE"; return res; }
    const Eigen::Vector4d sol = qr.solve(b);
    const double rSq = sol[3] + sol.head<3>().squaredNorm();
    if (!sol.allFinite() || !std::isfinite(rSq) || rSq <= 1e-12) {
        res.errorCode = "ERR_DEGENERATE_SPHERE";
        return res;
    }

    Eigen::Vector3d center = mean + sol.head<3>();
    double radius = std::sqrt(rSq);
    const int maxIters = std::max(1, opts.maxIterations);
    const double minSigma = std::max(1e-6, opts.minSigmaMm);
    std::vector<double> absRes(n, 0.0), weights(n, 1.0);
    double lambda = 1e-3;

    auto evalWeightedCost = [&](const Eigen::Vector3d& c, double r) noexcept {
        double cost = 0.0;
        for (size_t i = 0; i < n; ++i) {
            if (weights[i] <= 0.0) continue;
            const double e = (pts[i] - c).norm() - r;
            cost += weights[i] * e * e;
        }
        return cost;
    };

    for (int iter = 0; iter < maxIters; ++iter) {
        for (size_t i = 0; i < n; ++i) absRes[i] = std::abs((pts[i] - center).norm() - radius);
        double hardT = 0.0; bool useHard = false;
        computeHuberWeights(absRes, minSigma, opts.huberK, opts.hardCutK, 4ULL, weights, hardT, useHard);

        const double cost = evalWeightedCost(center, radius);
        Eigen::Matrix4d H = Eigen::Matrix4d::Zero();
        Eigen::Vector4d g = Eigen::Vector4d::Zero();
        for (size_t i = 0; i < n; ++i) {
            if (weights[i] <= 0.0) continue;
            const Eigen::Vector3d diff = pts[i] - center;
            const double d = diff.norm();
            if (d <= 1e-12) continue;
            const Eigen::Vector4d J(-diff.x() / d, -diff.y() / d, -diff.z() / d, -1.0);
            H.noalias() += weights[i] * (J * J.transpose());
            g.noalias() += (weights[i] * (d - radius)) * J;
        }

        bool accepted = false;
        for (int tries = 0; tries < 8; ++tries) {
            Eigen::Matrix4d Hd = H;
            for (int k = 0; k < 4; ++k) Hd(k, k) += lambda * std::max(H(k, k), 1e-6) + 1e-12;
            const Eigen::Vector4d delta = Hd.ldlt().solve(-g);
            if (!delta.allFinite() || radius + delta[3] <= 1e-6) { lambda *= 5.0; continue; }
            const Eigen::Vector3d cTrial = center + delta.head<3>();
            const double rTrial = radius + delta[3];
            if (cTrial.allFinite() && evalWeightedCost(cTrial, rTrial) < cost) {
                center = cTrial; radius = rTrial;
                lambda = std::max(1e-9, lambda * 0.3);
                accepted = true;
                break;
            }
            lambda = std::min(1e9, lambda * 5.0);
        }
        if (!accepted && lambda >= 1e8) break;
    }

    if (!center.allFinite() || !std::isfinite(radius) || radius < opts.minRadiusMm || radius > opts.maxRadiusMm) {
        res.errorCode = "ERR_SPHERE_RADIUS_OUT_OF_RANGE";
        return res;
    }
    for (size_t i = 0; i < n; ++i) absRes[i] = std::abs((pts[i] - center).norm() - radius);
    res.valid = true;
    res.center = center;
    res.radiusMm = radius;
    summarizeResiduals(absRes, minSigma, opts.hardCutK, 4ULL,
                       res.rmsErrorMm, res.maxErrorMm, res.inlierRatio, res.inlierCount);
    return res;
}

LineFitResult fitLine3D(const std::vector<Eigen::Vector3d>& points)
{
    LineFitResult res;
    const std::vector<Eigen::Vector3d> pts = filterFinitePoints(points);
    if (pts.size() < 2ULL) { res.errorCode = "ERR_INSUFFICIENT_POINTS"; return res; }

    Eigen::Vector3d mean = Eigen::Vector3d::Zero();
    for (const auto& p : pts) mean += p;
    mean /= static_cast<double>(pts.size());

    Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
    for (const auto& p : pts) { const Eigen::Vector3d d = p - mean; cov.noalias() += d * d.transpose(); }
    cov /= static_cast<double>(pts.size());

    Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> eig(cov);
    if (eig.info() != Eigen::Success || !eig.eigenvalues().allFinite() || eig.eigenvalues()[2] <= 1e-12) {
        res.errorCode = "ERR_DEGENERATE_LINE";
        return res;
    }

    const Eigen::Vector3d dir = eig.eigenvectors().col(2).normalized();
    double minS = std::numeric_limits<double>::infinity(), maxS = -std::numeric_limits<double>::infinity();
    double sumPerpSq = 0.0;
    for (const auto& p : pts) {
        const Eigen::Vector3d d = p - mean;
        const double s = d.dot(dir);
        minS = std::min(minS, s); maxS = std::max(maxS, s);
        sumPerpSq += (d - s * dir).squaredNorm();
    }
    res.valid = true;
    res.origin = mean;
    res.direction = dir;
    res.lengthMm = std::max(0.0, maxS - minS);
    res.rmsErrorMm = std::sqrt(sumPerpSq / static_cast<double>(pts.size()));
    return res;
}

HoleFitResult extractHoleCenter(const ImmutableRawMesh& mesh, const ScanBvh& bvh, const TriangleAdjacency& adj,
                                const Eigen::Vector3d& clickPoint, double searchRadiusMm,
                                const ScanBvh::QueryFilter* filter)
{
    HoleFitResult res;
    if (mesh.empty() || bvh.empty() || bvh.mesh().get() != &mesh || adj.empty() ||
        adj.triangleCount() != mesh.triangleCount() || !clickPoint.allFinite() ||
        !std::isfinite(searchRadiusMm) || searchRadiusMm <= 1e-6) {
        res.errorCode = "ERR_INVALID_INPUT";
        return res;
    }

    std::vector<uint32_t> tris;
    bvh.queryRadius(clickPoint, searchRadiusMm, tris, filter);
    if (tris.empty()) { res.errorCode = "ERR_NO_TRIANGLES_IN_RADIUS"; return res; }

    const BoundingBox3f& b = mesh.bounds();
    const double invTol = 1.0 / computeWeldTolerance(b);
    const double ox = static_cast<double>(b.min[0]), oy = static_cast<double>(b.min[1]), oz = static_cast<double>(b.min[2]);

    QuantizedPointIdTable vertTable(std::max<size_t>(tris.size(), 64ULL));
    std::vector<Eigen::Vector3d> vertPos;
    std::vector<std::vector<uint32_t>> graph;
    std::unordered_set<uint64_t> edgeSet;
    const float* verts = mesh.vertexData();

    auto getVertId = [&](const float* p) -> uint32_t {
        bool inserted = false;
        const uint32_t id = vertTable.getOrInsert(
            quantizeCoord(p[0], ox, invTol), quantizeCoord(p[1], oy, invTol), quantizeCoord(p[2], oz, invTol), inserted);
        if (inserted) {
            vertPos.emplace_back(static_cast<double>(p[0]), static_cast<double>(p[1]), static_cast<double>(p[2]));
            graph.emplace_back();
        }
        return id;
    };

    for (uint32_t triIdx : tris) {
        const float* v = verts + static_cast<size_t>(triIdx) * 9ULL;
        for (int e = 0; e < 3; ++e) {
            if (!adj.isBoundaryEdge(triIdx, e)) continue;
            const uint32_t u = getVertId(v + static_cast<size_t>(e) * 3ULL);
            const uint32_t w = getVertId(v + static_cast<size_t>((e + 1) % 3) * 3ULL);
            if (u == w) continue;
            const uint64_t eKey = (static_cast<uint64_t>(std::min(u, w)) << 32ULL) | static_cast<uint64_t>(std::max(u, w));
            if (edgeSet.insert(eKey).second) { graph[u].push_back(w); graph[w].push_back(u); }
        }
    }
    if (vertPos.size() < 3ULL) { res.errorCode = "ERR_NO_BOUNDARY_LOOP"; return res; }

    std::vector<uint8_t> visited(vertPos.size(), 0U);
    std::vector<uint32_t> bestComp;
    bool bestClosed = false;
    double bestScore = std::numeric_limits<double>::infinity();

    for (uint32_t start = 0; start < static_cast<uint32_t>(vertPos.size()); ++start) {
        if (visited[start] != 0U || graph[start].empty()) continue;
        std::vector<uint32_t> comp{start};
        visited[start] = 1U;
        bool allDeg2 = true;
        double minDist = std::numeric_limits<double>::infinity();
        Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
        for (size_t h = 0; h < comp.size(); ++h) {
            const uint32_t u = comp[h];
            if (graph[u].size() != 2ULL) allDeg2 = false;
            minDist = std::min(minDist, (vertPos[u] - clickPoint).norm());
            centroid += vertPos[u];
            for (uint32_t w : graph[u]) {
                if (visited[w] == 0U) { visited[w] = 1U; comp.push_back(w); }
            }
        }
        if (comp.size() < 3ULL) continue;
        const bool isClosed = allDeg2 && comp.size() >= 4ULL;
        const double score = std::min(minDist, (centroid / static_cast<double>(comp.size()) - clickPoint).norm());
        if ((isClosed && !bestClosed) || (isClosed == bestClosed && score < bestScore)) {
            bestClosed = isClosed; bestScore = score; bestComp = std::move(comp);
        }
    }
    if (bestComp.size() < 3ULL) { res.errorCode = "ERR_NO_BOUNDARY_LOOP"; return res; }

    std::vector<Eigen::Vector3d> loopPts;
    loopPts.reserve(bestComp.size());
    for (uint32_t vid : bestComp) loopPts.push_back(vertPos[vid]);

    const PlaneFitResult plane = fitPlaneIrls(loopPts);
    if (!plane.valid) { res.errorCode = "ERR_HOLE_PLANE_FIT_FAILED"; return res; }

    std::vector<Eigen::Vector2d> pts2D;
    pts2D.reserve(loopPts.size());
    for (const auto& p : loopPts) {
        const Eigen::Vector3d d = p - plane.origin;
        pts2D.emplace_back(d.dot(plane.uAxis), d.dot(plane.vAxis));
    }

    Eigen::Vector2d center2D = Eigen::Vector2d::Zero();
    double radius = 0.0;
    if (!fitCircle2D(pts2D, center2D, radius)) { res.errorCode = "ERR_HOLE_CIRCLE_FIT_FAILED"; return res; }

    double sumSq = 0.0;
    for (size_t i = 0; i < loopPts.size(); ++i) {
        const double rErr = (pts2D[i] - center2D).norm() - radius;
        const double pErr = (loopPts[i] - plane.origin).dot(plane.normal);
        sumSq += rErr * rErr + pErr * pErr;
    }
    res.valid = true;
    res.center = plane.origin + center2D.x() * plane.uAxis + center2D.y() * plane.vAxis;
    res.axis = plane.normal;
    res.radiusMm = radius;
    res.rmsErrorMm = std::sqrt(sumSq / static_cast<double>(loopPts.size()));
    res.boundaryVertexCount = loopPts.size();
    return res;
}

} // namespace TubeCAD::Scan
