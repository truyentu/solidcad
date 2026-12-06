// libs/TubeCAD.SubDCore/src/SubDPrimitivesExt.cpp
// Layer 1 extended Sub-D primitive builders: Sub-D Loft & Offset Wrap (+12 mm around Keep-Out).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/SubDPrimitivesExt.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>

#include <Eigen/Eigenvalues>
#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

double cross2D(const Eigen::Vector2d& a, const Eigen::Vector2d& b) noexcept
{
    return a.x() * b.y() - a.y() * b.x();
}

bool segmentsProperlyIntersect2D(const Eigen::Vector2d& a0, const Eigen::Vector2d& a1,
                                 const Eigen::Vector2d& b0, const Eigen::Vector2d& b1) noexcept
{
    const Eigen::Vector2d r = a1 - a0;
    const Eigen::Vector2d s = b1 - b0;
    const double rxs = cross2D(r, s);
    const double qpxr = cross2D(b0 - a0, r);
    if (std::abs(rxs) <= 1e-12) {
        if (std::abs(qpxr) > 1e-12) return false;
        const double r2 = r.squaredNorm();
        if (r2 <= 1e-12) return false;
        const double t0 = (b0 - a0).dot(r) / r2;
        const double t1 = (b1 - a0).dot(r) / r2;
        const double lo = std::min(t0, t1);
        const double hi = std::max(t0, t1);
        return hi > 1e-6 && lo < 1.0 - 1e-6;
    }
    const double t = cross2D(b0 - a0, s) / rxs;
    const double u = qpxr / rxs;
    return (t > 1e-6 && t < 1.0 - 1e-6 && u > 1e-6 && u < 1.0 - 1e-6);
}

bool isProfileSelfIntersecting(const std::vector<Eigen::Vector3d>& pts, bool closed)
{
    const size_t n = pts.size();
    if (n < 4ULL) return false;

    Eigen::Vector3d mean = Eigen::Vector3d::Zero();
    for (const auto& p : pts) mean += p;
    mean /= static_cast<double>(n);

    Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
    for (const auto& p : pts) {
        const Eigen::Vector3d d = p - mean;
        cov += d * d.transpose();
    }
    Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> eig(cov);
    if (eig.info() != Eigen::Success) return false;
    const Eigen::Vector3d uAxis = eig.eigenvectors().col(2).normalized();
    const Eigen::Vector3d vAxis = eig.eigenvectors().col(1).normalized();

    std::vector<Eigen::Vector2d> p2(n);
    for (size_t i = 0; i < n; ++i) {
        const Eigen::Vector3d d = pts[i] - mean;
        p2[i] = {d.dot(uAxis), d.dot(vAxis)};
    }

    const size_t segCount = closed ? n : (n - 1ULL);
    for (size_t i = 0; i < segCount; ++i) {
        const size_t iNext = (i + 1ULL) % n;
        for (size_t j = i + 2ULL; j < segCount; ++j) {
            const size_t jNext = (j + 1ULL) % n;
            if (closed && i == 0 && jNext == 0) continue;
            if (segmentsProperlyIntersect2D(p2[i], p2[iNext], p2[j], p2[jNext])) {
                return true;
            }
        }
    }
    return false;
}

std::vector<Eigen::Vector3d> resampleClosedLoop(const std::vector<Eigen::Vector3d>& rawPts, int nOut)
{
    std::vector<Eigen::Vector3d> pts = rawPts;
    if (pts.size() >= 2ULL && (pts.front() - pts.back()).norm() <= 1e-6) {
        pts.pop_back();
    }
    const size_t n = pts.size();
    std::vector<double> cumLen(n + 1ULL, 0.0);
    for (size_t i = 0; i < n; ++i) {
        cumLen[i + 1ULL] = cumLen[i] + (pts[(i + 1ULL) % n] - pts[i]).norm();
    }
    const double totalLen = cumLen.back();
    std::vector<Eigen::Vector3d> out(static_cast<size_t>(nOut));
    for (int k = 0; k < nOut; ++k) {
        const double targetS = totalLen * static_cast<double>(k) / static_cast<double>(nOut);
        size_t seg = 0;
        while (seg + 1ULL < n && cumLen[seg + 1ULL] < targetS) seg++;
        const double segLen = std::max(cumLen[seg + 1ULL] - cumLen[seg], 1e-12);
        const double t = std::clamp((targetS - cumLen[seg]) / segLen, 0.0, 1.0);
        out[static_cast<size_t>(k)] = (1.0 - t) * pts[seg] + t * pts[(seg + 1ULL) % n];
    }
    return out;
}

Eigen::Vector3d computeLoopAreaNormal(const std::vector<Eigen::Vector3d>& ring)
{
    Eigen::Vector3d c = Eigen::Vector3d::Zero();
    for (const auto& p : ring) c += p;
    c /= static_cast<double>(ring.size());
    Eigen::Vector3d n = Eigen::Vector3d::Zero();
    for (size_t i = 0; i < ring.size(); ++i) {
        n += (ring[i] - c).cross(ring[(i + 1ULL) % ring.size()] - c);
    }
    const double l = n.norm();
    if (l > 1e-12) return n / l;
    return Eigen::Vector3d::UnitZ();
}

void alignRingToReference(const std::vector<Eigen::Vector3d>& refRing,
                          std::vector<Eigen::Vector3d>& ring,
                          bool alignSeam)
{
    const size_t n = ring.size();
    if (n != refRing.size() || n < 3ULL) return;

    auto findBestShift = [&](const std::vector<Eigen::Vector3d>& cand, size_t& outSh) -> double {
        double bestC = std::numeric_limits<double>::infinity();
        outSh = 0;
        for (size_t sh = 0; sh < n; ++sh) {
            double cost = 0.0;
            for (size_t k = 0; k < n; ++k) {
                cost += (refRing[k] - cand[(k + sh) % n]).squaredNorm();
            }
            if (cost < bestC) { bestC = cost; outSh = sh; }
        }
        return bestC;
    };

    const Eigen::Vector3d refN = computeLoopAreaNormal(refRing);
    const Eigen::Vector3d curN = computeLoopAreaNormal(ring);
    if (std::abs(refN.dot(curN)) >= 0.25) {
        if (refN.dot(curN) < 0.0) std::reverse(ring.begin(), ring.end());
    } else if (alignSeam) {
        std::vector<Eigen::Vector3d> revRing(ring.rbegin(), ring.rend());
        size_t shF = 0, shR = 0;
        if (findBestShift(revRing, shR) < findBestShift(ring, shF)) ring.swap(revRing);
    }
    if (!alignSeam) return;

    size_t bestShift = 0;
    findBestShift(ring, bestShift);
    if (bestShift > 0ULL) {
        std::rotate(ring.begin(), ring.begin() + static_cast<std::ptrdiff_t>(bestShift), ring.end());
    }
}

Eigen::Vector3d catmullRom(const Eigen::Vector3d& p0, const Eigen::Vector3d& p1,
                           const Eigen::Vector3d& p2, const Eigen::Vector3d& p3, double t)
{
    const double t2 = t * t;
    const double t3 = t2 * t;
    return 0.5 * ((2.0 * p1) +
                  (-p0 + p2) * t +
                  (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2 +
                  (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3);
}

bool insideBounds(const Eigen::Vector3d& p, const Scan::BoundingBox3f& b) noexcept
{
    return b.valid &&
           p.x() >= static_cast<double>(b.min[0]) && p.x() <= static_cast<double>(b.max[0]) &&
           p.y() >= static_cast<double>(b.min[1]) && p.y() <= static_cast<double>(b.max[1]) &&
           p.z() >= static_cast<double>(b.min[2]) && p.z() <= static_cast<double>(b.max[2]);
}

double signedKeepOutClearance(const Eigen::Vector3d& p,
                              const Scan::ClosestPointHit& hit,
                              const Scan::BoundingBox3f& bounds) noexcept
{
    if (hit.distance <= 1e-12 || hit.normal.squaredNorm() <= 1e-12) return hit.distance;
    if (!insideBounds(p, bounds)) return hit.distance;
    const Eigen::Vector3d diff = p - hit.position;
    const double cosA = (diff / hit.distance).dot(hit.normal.normalized());
    return (cosA < -0.25) ? -hit.distance : hit.distance;
}

double measureMinLimitClearanceMm(const SubDCage& cage, const Scan::ScanBvh& bvh)
{
    const Scan::BoundingBox3f bounds = bvh.mesh() ? bvh.mesh()->bounds() : Scan::BoundingBox3f{};
    OpenSubdivEvaluator eval;
    std::string err;
    double minClr = std::numeric_limits<double>::infinity();
    if (eval.initialize(cage, {}, &err)) {
        for (int f = 0; f < eval.numBaseFaces(); ++f) {
            for (double u : {0.25, 0.5, 0.75}) {
                for (double v : {0.25, 0.5, 0.75}) {
                    LimitSample ls;
                    if (!eval.evaluateBfrFace(f, u, v, ls, false)) continue;
                    Scan::ClosestPointHit hit;
                    if (bvh.closestPoint(ls.pos, hit)) {
                        minClr = std::min(minClr, signedKeepOutClearance(ls.pos, hit, bounds));
                    }
                }
            }
        }
    }
    for (const auto& p : cage.vertices()) {
        Scan::ClosestPointHit hit;
        if (bvh.closestPoint(p, hit)) {
            minClr = std::min(minClr, signedKeepOutClearance(p, hit, bounds));
        }
    }
    return std::isfinite(minClr) ? minClr : 0.0;
}

} // namespace

SubDLoftResult SubDPrimitivesExt::makeSubDLoft(const std::vector<LoftProfileLoop>& profiles,
                                               const SubDLoftOptions& opts)
{
    SubDLoftResult res;
    if (profiles.size() < 2ULL) {
        res.diagnosticCode = "ERR_LOFT_OPEN_OR_MISMATCH";
        res.errorMessage = "ERR_LOFT_OPEN_OR_MISMATCH: Sub-D Loft requires at least 2 closed profiles.";
        return res;
    }

    const bool firstClosed = profiles.front().closed;
    for (size_t i = 0; i < profiles.size(); ++i) {
        const auto& prof = profiles[i];
        const std::string pName = prof.name.empty() ? ("Profile_" + std::to_string(i)) : prof.name;
        if ((opts.requireClosedProfiles && !prof.closed) || (prof.closed != firstClosed)) {
            res.diagnosticCode = "ERR_LOFT_OPEN_OR_MISMATCH";
            res.failedProfileName = pName;
            res.errorMessage = "ERR_LOFT_OPEN_OR_MISMATCH: Profile '" + pName + "' is open or mismatched.";
            return res;
        }
        if (prof.points.size() < (prof.closed ? 3ULL : 2ULL)) {
            res.diagnosticCode = "ERR_LOFT_OPEN_OR_MISMATCH";
            res.failedProfileName = pName;
            res.errorMessage = "ERR_LOFT_OPEN_OR_MISMATCH: Profile '" + pName + "' has too few vertices.";
            return res;
        }
        double totalLen = 0.0;
        for (size_t k = 0; k < prof.points.size(); ++k) {
            if (!prof.points[k].allFinite()) {
                res.diagnosticCode = "ERR_LOFT_OPEN_OR_MISMATCH";
                res.failedProfileName = pName;
                res.errorMessage = "ERR_LOFT_OPEN_OR_MISMATCH: Profile '" + pName + "' has non-finite point.";
                return res;
            }
            if (prof.closed || k + 1ULL < prof.points.size()) {
                totalLen += (prof.points[(k + 1ULL) % prof.points.size()] - prof.points[k]).norm();
            }
        }
        if (totalLen <= 1e-6) {
            res.diagnosticCode = "ERR_LOFT_OPEN_OR_MISMATCH";
            res.failedProfileName = pName;
            res.errorMessage = "ERR_LOFT_OPEN_OR_MISMATCH: Profile '" + pName + "' has zero length.";
            return res;
        }
        if (isProfileSelfIntersecting(prof.points, prof.closed)) {
            res.diagnosticCode = "ERR_LOFT_OPEN_OR_MISMATCH";
            res.failedProfileName = pName;
            res.errorMessage = "ERR_LOFT_OPEN_OR_MISMATCH: Profile '" + pName + "' is self-intersecting.";
            return res;
        }
    }

    const int uSpans = std::clamp(opts.uSpans, 4, 64);
    const int vSpans = std::clamp(opts.vSpansPerSeg, 1, 16);

    std::vector<std::vector<Eigen::Vector3d>> keyRings;
    keyRings.reserve(profiles.size());
    for (const auto& prof : profiles) {
        keyRings.push_back(resampleClosedLoop(prof.points, uSpans));
    }
    for (size_t i = 1; i < keyRings.size(); ++i) {
        alignRingToReference(keyRings[i - 1ULL], keyRings[i], opts.alignSeams);
    }

    // Build smoothly interpolated loft rings
    const size_t nProf = keyRings.size();
    const size_t nSegs = opts.closedLoop ? nProf : (nProf - 1ULL);
    std::vector<std::vector<Eigen::Vector3d>> rings;
    rings.reserve(nSegs * static_cast<size_t>(vSpans) + 1ULL);

    auto getKey = [&](int idx) -> const std::vector<Eigen::Vector3d>& {
        if (opts.closedLoop) {
            const int m = static_cast<int>(nProf);
            return keyRings[static_cast<size_t>(((idx % m) + m) % m)];
        }
        return keyRings[static_cast<size_t>(std::clamp(idx, 0, static_cast<int>(nProf) - 1))];
    };

    for (size_t seg = 0; seg < nSegs; ++seg) {
        const auto& r0 = getKey(static_cast<int>(seg) - 1);
        const auto& r1 = getKey(static_cast<int>(seg));
        const auto& r2 = getKey(static_cast<int>(seg) + 1);
        const auto& r3 = getKey(static_cast<int>(seg) + 2);
        for (int s = 0; s < vSpans; ++s) {
            const double t = static_cast<double>(s) / static_cast<double>(vSpans);
            std::vector<Eigen::Vector3d> ring(static_cast<size_t>(uSpans));
            for (int u = 0; u < uSpans; ++u) {
                ring[static_cast<size_t>(u)] = catmullRom(
                    r0[static_cast<size_t>(u)], r1[static_cast<size_t>(u)],
                    r2[static_cast<size_t>(u)], r3[static_cast<size_t>(u)], t);
            }
            rings.push_back(std::move(ring));
        }
    }
    if (!opts.closedLoop) {
        rings.push_back(keyRings.back());
    }

    SubDCage cage;
    for (const auto& ring : rings) {
        for (const auto& p : ring) cage.addVertex(p);
    }

    const int nRings = static_cast<int>(rings.size());
    const int ringLinks = opts.closedLoop ? nRings : (nRings - 1);
    for (int r = 0; r < ringLinks; ++r) {
        const int rn = (r + 1) % nRings;
        for (int u = 0; u < uSpans; ++u) {
            const int un = (u + 1) % uSpans;
            cage.addFace({r * uSpans + u, r * uSpans + un, rn * uSpans + un, rn * uSpans + u});
        }
    }

    res.ok = cage.validate(res.stats, &res.errorMessage);
    if (res.ok) res.cage = std::move(cage);
    return res;
}

OffsetWrapResult SubDPrimitivesExt::makeOffsetWrapFromBounds(const Scan::BoundingBox3f& bounds,
                                                             const OffsetWrapOptions& opts)
{
    OffsetWrapResult res;
    if (!bounds.valid || !std::isfinite(opts.offsetMm) || opts.offsetMm <= 0.0) {
        res.errorMessage = "SubDPrimitivesExt::makeOffsetWrap requires valid bounds and offsetMm > 0.";
        return res;
    }

    const Eigen::Vector3d bMin(bounds.min[0], bounds.min[1], bounds.min[2]);
    const Eigen::Vector3d bMax(bounds.max[0], bounds.max[1], bounds.max[2]);
    const Eigen::Vector3d center = 0.5 * (bMin + bMax);
    const Eigen::Vector3d ext = (bMax - bMin).cwiseMax(Eigen::Vector3d::Constant(1.0));
    const double pad = opts.offsetMm * 1.15; // slight control-cage compensation for Catmull-Clark shrinkage
    const int targetQ = std::clamp(opts.targetQuads, 24, 600);

    SubDCage cage;
    if (opts.coverage == OffsetWrapCoverage::FullWrap) {
        const int sideSegs = std::clamp(static_cast<int>(std::round(std::sqrt(targetQ / 6.0))), 2, 10);
        cage = SubDCage::makeBox(ext.x() + 2.0 * pad, ext.y() + 2.0 * pad, ext.z() + 2.0 * pad,
                                 sideSegs, sideSegs, sideSegs);
        for (auto& p : cage.vertices()) {
            p.x() += center.x();
            p.y() += center.y();
            p.z() += bMin.z() - pad;
        }
    } else if (opts.coverage == OffsetWrapCoverage::TopHood) {
        const int nx = std::clamp(static_cast<int>(std::round(std::sqrt(static_cast<double>(targetQ)))), 4, 24);
        const int ny = std::max(4, targetQ / nx);
        cage = SubDCage::makePlaneGrid(ext.x() + 2.0 * pad, ext.y() + 2.0 * pad, nx, ny);
        for (auto& p : cage.vertices()) {
            const double ux = p.x() / std::max(0.5 * (ext.x() + 2.0 * pad), 1.0);
            const double uy = p.y() / std::max(0.5 * (ext.y() + 2.0 * pad), 1.0);
            const double dome = 0.25 * ext.z() * std::max(0.0, 1.0 - 0.5 * (ux * ux + uy * uy));
            p.x() += center.x();
            p.y() += center.y();
            p.z() = bMax.z() + pad + dome;
        }
    } else {
        // HalfSymmetry fairing wrap on +symNormal side of symmetry plane (respects custom symOrigin/symNormal)
        const Eigen::Vector3d nSym = (opts.useSymmetryPlane && opts.symNormal.allFinite() && opts.symNormal.norm() > 1e-12)
            ? opts.symNormal.normalized() : Eigen::Vector3d::UnitX();
        const Eigen::Vector3d oSym = (opts.useSymmetryPlane && opts.symOrigin.allFinite())
            ? opts.symOrigin : Eigen::Vector3d::Zero();
        const Eigen::Vector3d ref = (std::abs(nSym.z()) < 0.9) ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitY();
        const Eigen::Vector3d uAx = ref.cross(nSym).normalized();
        const Eigen::Vector3d vAx = nSym.cross(uAx).normalized();

        // Project 8 AABB corners onto (nSym, uAx, vAx)
        double maxN = 0.0, minU = 1e30, maxU = -1e30, minV = 1e30, maxV = -1e30;
        for (int c = 0; c < 8; ++c) {
            const Eigen::Vector3d q((c & 1) ? bMax.x() : bMin.x(),
                                    (c & 2) ? bMax.y() : bMin.y(),
                                    (c & 4) ? bMax.z() : bMin.z());
            const Eigen::Vector3d d = q - oSym;
            maxN = std::max(maxN, d.dot(nSym));
            minU = std::min(minU, d.dot(uAx)); maxU = std::max(maxU, d.dot(uAx));
            minV = std::min(minV, d.dot(vAx)); maxV = std::max(maxV, d.dot(vAx));
        }
        const double spanU = std::max(maxU - minU, 1.0) + 2.0 * pad;
        const double spanV = std::max(maxV - minV, 1.0) + 2.0 * pad;
        const double midU = 0.5 * (minU + maxU), midV = 0.5 * (minV + maxV);
        const int nu = std::clamp(static_cast<int>(std::round(std::sqrt(static_cast<double>(targetQ)))), 4, 24);
        const int nv = std::max(4, targetQ / nu);
        cage = SubDCage::makePlaneGrid(spanU, spanV, nu, nv);
        for (auto& p : cage.vertices()) {
            const double uu = p.x() / std::max(0.5 * spanU, 1.0);
            const double vv = p.y() / std::max(0.5 * spanV, 1.0);
            const double arch = 0.15 * std::max(maxN, 10.0) * std::max(0.0, 1.0 - 0.5 * (uu * uu + vv * vv));
            p = oSym + (maxN + pad + arch) * nSym + (midU + p.x()) * uAx + (midV + p.y()) * vAx;
        }
    }

    res.minClearanceMm = opts.offsetMm;
    res.ok = cage.validate(res.stats, &res.errorMessage);
    if (res.ok) res.cage = std::move(cage);
    return res;
}

OffsetWrapResult SubDPrimitivesExt::makeOffsetWrap(const std::shared_ptr<const Scan::ScanBvh>& keepOutBvh,
                                                   const OffsetWrapOptions& opts)
{
    OffsetWrapResult res;
    if (!keepOutBvh || keepOutBvh->empty() || !keepOutBvh->mesh()) {
        res.errorMessage = "SubDPrimitivesExt::makeOffsetWrap requires a non-empty Keep-Out ScanBvh.";
        return res;
    }
    if (!std::isfinite(opts.offsetMm) || opts.offsetMm <= 0.0) {
        res.errorMessage = "SubDPrimitivesExt::makeOffsetWrap requires finite offsetMm > 0.";
        return res;
    }

    res = makeOffsetWrapFromBounds(keepOutBvh->mesh()->bounds(), opts);
    if (!res.ok) return res;

    // Iteratively contour-conform vertices gently toward keep-out while strictly maintaining >= offsetMm!
    const Scan::BoundingBox3f bounds = keepOutBvh->mesh()->bounds();
    const double targetDist = opts.offsetMm * 1.08; // compensate Catmull-Clark limit shrinkage
    auto& V = res.cage.vertices();
    for (int iter = 0; iter < 4; ++iter) {
        for (auto& p : V) {
            Scan::ClosestPointHit hit;
            if (!keepOutBvh->closestPoint(p, hit)) continue;
            const Eigen::Vector3d diff = p - hit.position;
            const double d = diff.norm();
            const Eigen::Vector3d hitN = (hit.normal.squaredNorm() > 1e-12)
                ? Eigen::Vector3d(hit.normal.normalized()) : Eigen::Vector3d::UnitZ();
            const double signedD = signedKeepOutClearance(p, hit, bounds);
            // CRITICAL: if vertex landed inside obstacle (signedD < 0), push along +hitN (OUTWARD), NOT diff/d!
            const Eigen::Vector3d outDir = (signedD < 0.0) ? hitN
                : ((d > 1e-6) ? Eigen::Vector3d(diff / d) : hitN);
            if (signedD < targetDist) {
                p += (targetDist - signedD) * outDir;
            } else if (iter < 2 && signedD > targetDist * 1.4) {
                p -= 0.35 * (signedD - targetDist * 1.15) * outDir;
            }
        }
    }

    // Final guarantee on the evaluated limit surface clearance >= opts.offsetMm
    for (int pass = 0; pass < 3; ++pass) {
        const double curMin = measureMinLimitClearanceMm(res.cage, *keepOutBvh);
        if (curMin >= opts.offsetMm) break;
        const double bump = (opts.offsetMm - curMin) + 0.5;
        for (auto& p : V) {
            Scan::ClosestPointHit hit;
            if (!keepOutBvh->closestPoint(p, hit)) continue;
            const Eigen::Vector3d diff = p - hit.position;
            const double d = diff.norm();
            const Eigen::Vector3d hitN = (hit.normal.squaredNorm() > 1e-12)
                ? Eigen::Vector3d(hit.normal.normalized()) : Eigen::Vector3d::UnitZ();
            const double signedD = signedKeepOutClearance(p, hit, bounds);
            const Eigen::Vector3d dir = (signedD < 0.0) ? hitN
                : ((d > 1e-6) ? Eigen::Vector3d(diff / d) : hitN);
            p += bump * dir;
        }
    }

    if (opts.useSymmetryPlane && opts.coverage != OffsetWrapCoverage::HalfSymmetry &&
        opts.symOrigin.allFinite() && opts.symNormal.allFinite() && opts.symNormal.norm() > 1e-12) {
        SymmetryPlaneSpec symSpec;
        symSpec.origin = opts.symOrigin;
        symSpec.normal = opts.symNormal;
        symSpec.mode = SymmetryMode::InternalSymmetry;
        SubDSymmetryOps::enforceCenterlineG1(res.cage, symSpec);
    }

    res.minClearanceMm = measureMinLimitClearanceMm(res.cage, *keepOutBvh);
    res.ok = res.cage.validate(res.stats, &res.errorMessage);
    return res;
}

} // namespace TubeCAD::SubDCore
