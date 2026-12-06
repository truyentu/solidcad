// libs/TubeCAD.Scan/src/ScanAlignment.cpp
// Pure C++17 + Eigen3 3-2-1 vehicle alignment & Symmetric ICP symmetry plane solver.

#include <TubeCAD/Scan/ScanAlignment.h>

#include <Eigen/Cholesky>
#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::Scan {

namespace {

constexpr double kParallelDotLimit = 0.985;
constexpr size_t kMaxIcpSamples = 2000ULL;

struct SurfaceSample {
    Eigen::Vector3d pos;
    Eigen::Vector3d normal;
};

inline Eigen::Vector3d triangleCentroid(const float* verts, uint32_t triIdx) noexcept
{
    const float* v = verts + static_cast<size_t>(triIdx) * 9ULL;
    return Eigen::Vector3d(
        (double(v[0]) + double(v[3]) + double(v[6])) / 3.0,
        (double(v[1]) + double(v[4]) + double(v[7])) / 3.0,
        (double(v[2]) + double(v[5]) + double(v[8])) / 3.0);
}

inline Eigen::Vector3d loadFaceNormal(const float* normals, uint32_t triIdx) noexcept
{
    const float* n = normals + static_cast<size_t>(triIdx) * 3ULL;
    Eigen::Vector3d v(static_cast<double>(n[0]), static_cast<double>(n[1]), static_cast<double>(n[2]));
    const double len = v.norm();
    return (std::isfinite(len) && len > 1e-12) ? Eigen::Vector3d(v / len) : Eigen::Vector3d::Zero();
}

inline Eigen::Vector3d reflectPoint(const Eigen::Vector3d& p,
                                    const Eigen::Vector3d& origin,
                                    const Eigen::Vector3d& unitNormal) noexcept
{
    return p - (2.0 * (p - origin).dot(unitNormal)) * unitNormal;
}

inline Eigen::Vector3d reflectDir(const Eigen::Vector3d& d, const Eigen::Vector3d& unitNormal) noexcept
{
    return d - (2.0 * d.dot(unitNormal)) * unitNormal;
}

double computeMedian(std::vector<double> values)
{
    if (values.empty()) return 0.0;
    const size_t mid = values.size() / 2ULL;
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(mid), values.end());
    double med = values[mid];
    if ((values.size() % 2ULL) == 0ULL) {
        const auto maxLeft = std::max_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(mid));
        med = 0.5 * (med + *maxLeft);
    }
    return med;
}

std::vector<SurfaceSample> sampleSurface(const ImmutableRawMesh& raw,
                                         const ScanBvh& bvh,
                                         const BoundingBox3f* cropBox)
{
    std::vector<SurfaceSample> samples;
    const float* verts = raw.vertexData();
    const float* norms = raw.faceNormalData();

    if (cropBox != nullptr && cropBox->valid) {
        std::vector<uint32_t> tris;
        bvh.queryBox(*cropBox, tris, nullptr);
        if (tris.empty()) return samples;
        const size_t stride = std::max<size_t>(1ULL, tris.size() / kMaxIcpSamples);
        samples.reserve(std::min(tris.size(), kMaxIcpSamples));
        for (size_t i = 0; i < tris.size() && samples.size() < kMaxIcpSamples; i += stride) {
            samples.push_back(SurfaceSample{triangleCentroid(verts, tris[i]), loadFaceNormal(norms, tris[i])});
        }
        return samples;
    }

    const uint64_t triCount = raw.triangleCount();
    if (triCount == 0) return samples;
    const uint64_t stride = std::max<uint64_t>(1ULL, triCount / kMaxIcpSamples);
    samples.reserve(static_cast<size_t>(std::min<uint64_t>(triCount, kMaxIcpSamples)));
    for (uint64_t t = 0; t < triCount && samples.size() < kMaxIcpSamples; t += stride) {
        const uint32_t idx = static_cast<uint32_t>(t);
        samples.push_back(SurfaceSample{triangleCentroid(verts, idx), loadFaceNormal(norms, idx)});
    }
    return samples;
}

} // namespace

Align321Result computeAlign321(const Eigen::Vector3d& primaryPlaneNormal,
                               const Eigen::Vector3d& secondaryAxisDir,
                               const Eigen::Vector3d& originPoint,
                               bool flipPrimary,
                               bool flipSecondary)
{
    Align321Result res;
    if (!primaryPlaneNormal.allFinite() || !secondaryAxisDir.allFinite() || !originPoint.allFinite()) {
        res.errorCode = "ERR_NON_FINITE_INPUT";
        res.errorMessage = "3-2-1 alignment inputs contain non-finite values";
        return res;
    }
    const double n1 = primaryPlaneNormal.norm(), n2 = secondaryAxisDir.norm();
    if (!std::isfinite(n1) || n1 <= 1e-12) {
        res.errorCode = "ERR_ZERO_PRIMARY_NORMAL"; res.errorMessage = "Primary plane normal must be non-zero"; return res;
    }
    if (!std::isfinite(n2) || n2 <= 1e-12) {
        res.errorCode = "ERR_ZERO_SECONDARY_AXIS"; res.errorMessage = "Secondary axis direction must be non-zero"; return res;
    }

    Eigen::Vector3d zAxis = primaryPlaneNormal / n1;
    if (flipPrimary) zAxis = -zAxis;
    Eigen::Vector3d d2 = secondaryAxisDir / n2;
    if (flipSecondary) d2 = -d2;

    const double absDot = std::abs(d2.dot(zAxis));
    if (!std::isfinite(absDot) || absDot >= kParallelDotLimit) {
        res.errorCode = "ERR_PARALLEL_AXES"; res.errorMessage = "Secondary axis is nearly parallel to primary plane normal"; return res;
    }

    const Eigen::Vector3d xProj = d2 - d2.dot(zAxis) * zAxis;
    const double xLen = xProj.norm();
    if (!std::isfinite(xLen) || xLen <= 1e-12) {
        res.errorCode = "ERR_PARALLEL_AXES"; res.errorMessage = "Secondary axis projection onto primary plane is degenerate"; return res;
    }
    Eigen::Vector3d xAxis = xProj / xLen;
    Eigen::Vector3d yAxis = zAxis.cross(xAxis);
    const double yLen = yAxis.norm();
    if (!std::isfinite(yLen) || yLen <= 1e-12) {
        res.errorCode = "ERR_DEGENERATE_BASIS"; res.errorMessage = "Failed to construct orthonormal right-handed basis"; return res;
    }
    yAxis /= yLen;
    xAxis = yAxis.cross(zAxis).normalized();

    Eigen::Matrix3d rot;
    rot.row(0) = xAxis.transpose();
    rot.row(1) = yAxis.transpose();
    rot.row(2) = zAxis.transpose();

    Eigen::Matrix4d mat = Eigen::Matrix4d::Identity();
    mat.block<3, 3>(0, 0) = rot;
    mat.block<3, 1>(0, 3) = -rot * originPoint;
    if (!mat.allFinite()) {
        res.errorCode = "ERR_NON_FINITE_OUTPUT";
        res.errorMessage = "Computed alignment matrix is non-finite";
        return res;
    }

    res.ok = true;
    res.axisX = xAxis;
    res.axisY = yAxis;
    res.axisZ = zAxis;
    res.alignmentMatrix = mat;
    return res;
}

SymmetryPlaneResult computeSymmetryPlane(const Eigen::Vector3d& leftPoint,
                                         const Eigen::Vector3d& rightPoint,
                                         const ImmutableRawMesh* raw,
                                         const ScanBvh* bvh,
                                         const BoundingBox3f* cropBox,
                                         int icpIterations)
{
    SymmetryPlaneResult res;
    if (!leftPoint.allFinite() || !rightPoint.allFinite()) {
        res.errorMessage = "Symmetry seed points contain non-finite values";
        return res;
    }
    const Eigen::Vector3d diff = rightPoint - leftPoint;
    const double dist = diff.norm();
    if (!std::isfinite(dist) || dist <= 1e-6) {
        res.errorMessage = "Left and right symmetry seed points are coincident";
        return res;
    }

    Eigen::Vector3d origin = 0.5 * (leftPoint + rightPoint);
    Eigen::Vector3d normal = diff / dist;
    res.origin = origin;
    res.normal = normal;
    res.usedPairs = 1U;

    if (raw == nullptr || bvh == nullptr || raw->empty() || bvh->empty() ||
        bvh->mesh().get() != raw || icpIterations <= 0) {
        res.ok = true;
        return res;
    }

    const std::vector<SurfaceSample> samples = sampleSurface(*raw, *bvh, cropBox);
    if (samples.size() < 6ULL) {
        res.ok = true;
        return res;
    }

    const double bboxExtent = std::max<double>(
        static_cast<double>((cropBox && cropBox->valid) ? cropBox->maxExtent() : raw->bounds().maxExtent()), 1.0);
    const double hardMaxDist = 0.25 * bboxExtent;
    QueryFilter filter;
    filter.cropBox = (cropBox && cropBox->valid) ? cropBox : nullptr;
    const QueryFilter* filterPtr = filter.cropBox ? &filter : nullptr;

    struct MatchPair {
        Eigen::Vector3d p, q, nq;
        double err;
        bool normalConsistent;
    };
    std::vector<MatchPair> candidates;
    candidates.reserve(samples.size());
    std::vector<double> errors;
    errors.reserve(samples.size());

    const int maxIters = std::clamp(icpIterations, 1, 50);
    int performed = 0;

    for (int iter = 0; iter < maxIters; ++iter) {
        candidates.clear();
        errors.clear();
        size_t consistentCount = 0;

        for (const SurfaceSample& s : samples) {
            const Eigen::Vector3d reflected = reflectPoint(s.pos, origin, normal);
            ClosestPointHit hit;
            if (!bvh->closestPoint(reflected, hit, hardMaxDist, filterPtr)) continue;
            if (!std::isfinite(hit.distance) || !hit.position.allFinite()) continue;
            if ((hit.position - s.pos).squaredNorm() <= 1e-8) continue;
            Eigen::Vector3d nq = hit.normal;
            const double nqLen = nq.norm();
            if (!nq.allFinite() || !std::isfinite(nqLen) || nqLen <= 1e-12) continue;
            nq /= nqLen;
            const bool hasNp = (s.normal.squaredNorm() > 0.25);
            const bool normOk = !hasNp || (reflectDir(s.normal, normal).dot(nq) > 0.3);
            if (normOk) ++consistentCount;
            candidates.push_back(MatchPair{s.pos, hit.position, nq, hit.distance, normOk});
        }

        const bool useNormFilter = (consistentCount >= 6ULL);
        for (const MatchPair& mp : candidates) {
            if (!useNormFilter || mp.normalConsistent) errors.push_back(mp.err);
        }
        if (errors.size() < 6ULL) break;

        const double medianErr = computeMedian(errors);
        const double cutoff = std::min(hardMaxDist, 3.0 * std::max(medianErr, 1e-3));
        const double huberDelta = std::max(1.5 * medianErr, 0.05);

        const Eigen::Vector3d seed = (std::abs(normal.x()) < 0.9)
            ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
        const Eigen::Vector3d t1 = (seed - seed.dot(normal) * normal).normalized();
        const Eigen::Vector3d t2 = normal.cross(t1).normalized();

        // Point-to-plane Symmetric ICP Gauss-Newton step (deltaD, alpha, beta).
        Eigen::Matrix3d H = Eigen::Matrix3d::Zero();
        Eigen::Vector3d g = Eigen::Vector3d::Zero();
        Eigen::Vector3d meanMid = Eigen::Vector3d::Zero();
        size_t inlierCount = 0;

        for (const MatchPair& mp : candidates) {
            if ((useNormFilter && !mp.normalConsistent) || mp.err > cutoff) continue;
            const Eigen::Vector3d rel = mp.p - origin;
            const double s = rel.dot(normal);
            const double u1 = rel.dot(t1), u2 = rel.dot(t2);
            const double rPlane = (mp.p - (2.0 * s) * normal - mp.q).dot(mp.nq);
            const double absR = std::abs(rPlane);
            const double w = (absR <= huberDelta) ? 1.0 : (huberDelta / absR);
            const double nDot = normal.dot(mp.nq), t1Dot = t1.dot(mp.nq), t2Dot = t2.dot(mp.nq);

            const Eigen::Vector3d J(2.0 * nDot,
                                    -2.0 * (u1 * nDot + s * t1Dot),
                                    -2.0 * (u2 * nDot + s * t2Dot));
            H += w * (J * J.transpose());
            g += w * (-rPlane) * J;
            meanMid += 0.5 * (mp.p + mp.q);
            ++inlierCount;
        }
        if (inlierCount < 6ULL) break;
        meanMid /= static_cast<double>(inlierCount);

        for (int k = 0; k < 3; ++k) H(k, k) = H(k, k) * (1.0 + 1e-6) + 1e-9;
        const Eigen::Vector3d step = H.ldlt().solve(g);
        if (!step.allFinite()) break;

        const double deltaD = std::clamp(step(0), -hardMaxDist, hardMaxDist);
        const double alpha = std::clamp(step(1), -0.35, 0.35);
        const double beta = std::clamp(step(2), -0.35, 0.35);

        Eigen::Vector3d nextNormal = normal + alpha * t1 + beta * t2;
        const double nextLen = nextNormal.norm();
        if (!nextNormal.allFinite() || !std::isfinite(nextLen) || nextLen <= 1e-12) break;
        nextNormal /= nextLen;
        if (nextNormal.dot(normal) < 0.0) nextNormal = -nextNormal;

        const Eigen::Vector3d shiftedOrigin = origin + deltaD * normal;
        const Eigen::Vector3d nextOrigin =
            meanMid - ((meanMid - shiftedOrigin).dot(nextNormal)) * nextNormal;

        const double normalDelta = (nextNormal - normal).norm();
        origin = nextOrigin;
        normal = nextNormal;
        ++performed;
        if (normalDelta < 1e-7 && std::abs(deltaD) < 1e-6) break;
    }

    errors.clear();
    for (const SurfaceSample& s : samples) {
        const Eigen::Vector3d reflected = reflectPoint(s.pos, origin, normal);
        ClosestPointHit hit;
        if (bvh->closestPoint(reflected, hit, hardMaxDist, filterPtr) && std::isfinite(hit.distance)) {
            errors.push_back(hit.distance);
        }
    }
    double rms = 0.0;
    uint32_t finalPairs = 0;
    if (!errors.empty()) {
        const double cutoff = std::min(hardMaxDist, 3.0 * std::max(computeMedian(errors), 1e-3));
        double sqSum = 0.0;
        for (double e : errors) {
            if (e <= cutoff) { sqSum += e * e; ++finalPairs; }
        }
        if (finalPairs > 0U) rms = std::sqrt(sqSum / static_cast<double>(finalPairs));
    }

    res.ok = origin.allFinite() && normal.allFinite() && std::isfinite(rms);
    res.origin = origin;
    res.normal = normal;
    res.rmsSymmetryErrorMm = rms;
    res.usedPairs = (finalPairs > 0U) ? finalPairs : 1U;
    res.iterationsPerformed = performed;
    return res;
}

} // namespace TubeCAD::Scan
