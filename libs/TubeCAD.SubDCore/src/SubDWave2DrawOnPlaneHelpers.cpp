// libs/TubeCAD.SubDCore/src/SubDWave2DrawOnPlaneHelpers.cpp
// Private Layer 1 2D polygon validation, ear-clipping & quad-fill helpers for SubDWave2Primitives.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, NO C++ EXCEPTIONS.

#include "SubDWave2DrawOnPlaneHelpers.h"

#include <TubeCAD/SubDCore/SubDCage.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <unordered_map>

namespace TubeCAD::SubDCore::Detail {

namespace {

bool segmentsIntersect2D(const Eigen::Vector2d& a0, const Eigen::Vector2d& a1,
                         const Eigen::Vector2d& b0, const Eigen::Vector2d& b1) noexcept
{
    const Eigen::Vector2d r = a1 - a0;
    const Eigen::Vector2d s = b1 - b0;
    const double rxs = cross2D(r, s);
    const double qpxr = cross2D(b0 - a0, r);
    if (std::abs(rxs) <= 1e-12) {
        if (std::abs(qpxr) > 1e-10) return false;
        const double r2 = r.squaredNorm();
        if (r2 <= 1e-12) return false;
        const double t0 = (b0 - a0).dot(r) / r2;
        const double t1 = (b1 - a0).dot(r) / r2;
        return std::max(t0, t1) > 1e-7 && std::min(t0, t1) < 1.0 - 1e-7;
    }
    const double t = cross2D(b0 - a0, s) / rxs;
    const double u = qpxr / rxs;
    return (t >= -1e-7 && t <= 1.0 + 1e-7 && u >= -1e-7 && u <= 1.0 + 1e-7);
}

bool pointInTriangle2D(const Eigen::Vector2d& p,
                       const Eigen::Vector2d& a,
                       const Eigen::Vector2d& b,
                       const Eigen::Vector2d& c) noexcept
{
    return cross2D(b - a, p - a) >= -1e-9 &&
           cross2D(c - b, p - b) >= -1e-9 &&
           cross2D(a - c, p - c) >= -1e-9;
}

bool pointInPolygon2D(const Eigen::Vector2d& p, const std::vector<Eigen::Vector2d>& poly) noexcept
{
    bool inside = false;
    const size_t n = poly.size();
    for (size_t i = 0, j = n - 1ULL; i < n; j = i++) {
        const auto& pi = poly[i];
        const auto& pj = poly[j];
        const bool intersect = ((pi.y() > p.y()) != (pj.y() > p.y())) &&
            (p.x() < (pj.x() - pi.x()) * (p.y() - pi.y()) / (pj.y() - pi.y() + 1e-30) + pi.x());
        if (intersect) inside = !inside;
    }
    return inside;
}

Eigen::Vector2d closestPointOnPolygonBoundary(const Eigen::Vector2d& p,
                                              const std::vector<Eigen::Vector2d>& poly) noexcept
{
    double bestDistSq = std::numeric_limits<double>::infinity();
    Eigen::Vector2d bestPt = p;
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const auto& a = poly[i];
        const auto& b = poly[(i + 1ULL) % n];
        const Eigen::Vector2d ab = b - a;
        const double l2 = ab.squaredNorm();
        const double t = (l2 > 1e-18) ? std::clamp((p - a).dot(ab) / l2, 0.0, 1.0) : 0.0;
        const Eigen::Vector2d q = a + t * ab;
        const double d2 = (p - q).squaredNorm();
        if (d2 < bestDistSq) {
            bestDistSq = d2;
            bestPt = q;
        }
    }
    return bestPt;
}

} // namespace

double cross2D(const Eigen::Vector2d& a, const Eigen::Vector2d& b) noexcept
{
    return a.x() * b.y() - a.y() * b.x();
}

bool isPolygonSelfIntersecting2D(const std::vector<Eigen::Vector2d>& poly) noexcept
{
    const size_t n = poly.size();
    if (n < 4ULL) return false;
    for (size_t i = 0; i < n; ++i) {
        const size_t iNext = (i + 1ULL) % n;
        for (size_t j = i + 2ULL; j < n; ++j) {
            const size_t jNext = (j + 1ULL) % n;
            if (i == 0 && jNext == 0) continue;
            if (segmentsIntersect2D(poly[i], poly[iNext], poly[j], poly[jNext])) return true;
        }
    }
    return false;
}

double polygonSignedArea2D(const std::vector<Eigen::Vector2d>& poly) noexcept
{
    double sum = 0.0;
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) sum += cross2D(poly[i], poly[(i + 1ULL) % n]);
    return 0.5 * sum;
}

bool earClipTriangulateCCW(const std::vector<Eigen::Vector2d>& poly,
                           std::vector<std::array<int, 3>>& outTris)
{
    outTris.clear();
    const int n = static_cast<int>(poly.size());
    if (n < 3) return false;
    std::vector<int> idx(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) idx[static_cast<size_t>(i)] = i;

    int guard = n * n + 16;
    while (idx.size() > 3ULL && guard-- > 0) {
        const size_t m = idx.size();
        bool clipped = false;
        for (size_t k = 0; k < m; ++k) {
            const int iPrev = idx[(k + m - 1ULL) % m];
            const int iCurr = idx[k];
            const int iNext = idx[(k + 1ULL) % m];
            const auto& a = poly[static_cast<size_t>(iPrev)];
            const auto& b = poly[static_cast<size_t>(iCurr)];
            const auto& c = poly[static_cast<size_t>(iNext)];
            if (cross2D(b - a, c - a) <= 1e-10) continue;

            bool containsOther = false;
            for (size_t j = 0; j < m; ++j) {
                const int vj = idx[j];
                if (vj == iPrev || vj == iCurr || vj == iNext) continue;
                if (pointInTriangle2D(poly[static_cast<size_t>(vj)], a, b, c)) {
                    containsOther = true;
                    break;
                }
            }
            if (containsOther) continue;
            outTris.push_back({iPrev, iCurr, iNext});
            idx.erase(idx.begin() + static_cast<std::ptrdiff_t>(k));
            clipped = true;
            break;
        }
        if (!clipped) return false;
    }
    if (idx.size() == 3ULL) {
        const auto& a = poly[static_cast<size_t>(idx[0])];
        const auto& b = poly[static_cast<size_t>(idx[1])];
        const auto& c = poly[static_cast<size_t>(idx[2])];
        if (cross2D(b - a, c - a) > 1e-10) outTris.push_back({idx[0], idx[1], idx[2]});
    }
    return !outTris.empty();
}

void midpointQuadSplit2D(std::vector<Eigen::Vector2d>& pts,
                         std::vector<std::vector<int>>& faces)
{
    std::vector<Eigen::Vector2d> nextPts = pts;
    std::unordered_map<uint64_t, int> edgeMid;
    auto getEdgeMid = [&](int a, int b) -> int {
        const uint64_t key = SubDCage::makeEdgeKey(a, b);
        const auto it = edgeMid.find(key);
        if (it != edgeMid.end()) return it->second;
        const int id = static_cast<int>(nextPts.size());
        nextPts.push_back(0.5 * (pts[static_cast<size_t>(a)] + pts[static_cast<size_t>(b)]));
        edgeMid[key] = id;
        return id;
    };

    std::vector<std::vector<int>> nextFaces;
    nextFaces.reserve(faces.size() * 4ULL);
    for (const auto& f : faces) {
        const size_t fn = f.size();
        Eigen::Vector2d c = Eigen::Vector2d::Zero();
        for (int vi : f) c += pts[static_cast<size_t>(vi)];
        c /= static_cast<double>(fn);
        const int cId = static_cast<int>(nextPts.size());
        nextPts.push_back(c);

        std::vector<int> mids(fn);
        for (size_t i = 0; i < fn; ++i) mids[i] = getEdgeMid(f[i], f[(i + 1ULL) % fn]);
        for (size_t i = 0; i < fn; ++i) {
            nextFaces.push_back({f[i], mids[i], cId, mids[(i + fn - 1ULL) % fn]});
        }
    }
    pts.swap(nextPts);
    faces.swap(nextFaces);
}

bool tryBuildGridFill2D(const std::vector<Eigen::Vector2d>& poly,
                        int nx,
                        int ny,
                        std::vector<Eigen::Vector2d>& outPts,
                        std::vector<std::vector<int>>& outQuads)
{
    outPts.clear();
    outQuads.clear();
    double uMin = poly[0].x(), uMax = poly[0].x(), vMin = poly[0].y(), vMax = poly[0].y();
    for (const auto& p : poly) {
        uMin = std::min(uMin, p.x()); uMax = std::max(uMax, p.x());
        vMin = std::min(vMin, p.y()); vMax = std::max(vMax, p.y());
    }
    if (uMax - uMin <= 1e-6 || vMax - vMin <= 1e-6) return false;

    std::vector<uint8_t> cellIn(static_cast<size_t>(nx * ny), 0);
    int inCount = 0;
    for (int j = 0; j < ny; ++j) {
        const double vc = vMin + (static_cast<double>(j) + 0.5) * (vMax - vMin) / ny;
        for (int i = 0; i < nx; ++i) {
            const double uc = uMin + (static_cast<double>(i) + 0.5) * (uMax - uMin) / nx;
            if (pointInPolygon2D({uc, vc}, poly)) {
                cellIn[static_cast<size_t>(j * nx + i)] = 1;
                inCount++;
            }
        }
    }
    if (inCount < 2) return false;

    std::vector<uint8_t> vis(static_cast<size_t>(nx * ny), 0);
    std::queue<int> q;
    for (int idx = 0; idx < nx * ny; ++idx) {
        if (cellIn[static_cast<size_t>(idx)]) { vis[static_cast<size_t>(idx)] = 1; q.push(idx); break; }
    }
    int visited = 0;
    while (!q.empty()) {
        const int cur = q.front(); q.pop();
        visited++;
        const int ci = cur % nx, cj = cur / nx;
        const int di[4] = {-1, 1, 0, 0}, dj[4] = {0, 0, -1, 1};
        for (int d = 0; d < 4; ++d) {
            const int ni = ci + di[d], nj = cj + dj[d];
            if (ni < 0 || ni >= nx || nj < 0 || nj >= ny) continue;
            const int nIdx = nj * nx + ni;
            if (cellIn[static_cast<size_t>(nIdx)] && !vis[static_cast<size_t>(nIdx)]) {
                vis[static_cast<size_t>(nIdx)] = 1;
                q.push(nIdx);
            }
        }
    }
    if (visited != inCount) return false;

    const int stride = nx + 1;
    std::vector<int> gridToVert(static_cast<size_t>((nx + 1) * (ny + 1)), -1);
    auto getVert = [&](int i, int j) -> int {
        int& slot = gridToVert[static_cast<size_t>(j * stride + i)];
        if (slot >= 0) return slot;
        slot = static_cast<int>(outPts.size());
        outPts.emplace_back(uMin + (static_cast<double>(i) / nx) * (uMax - uMin),
                            vMin + (static_cast<double>(j) / ny) * (vMax - vMin));
        return slot;
    };
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            if (cellIn[static_cast<size_t>(j * nx + i)]) {
                outQuads.push_back({getVert(i, j), getVert(i + 1, j), getVert(i + 1, j + 1), getVert(i, j + 1)});
            }
        }
    }

    std::unordered_map<uint64_t, int> edgeUse;
    for (const auto& f : outQuads) {
        for (size_t k = 0; k < 4ULL; ++k) edgeUse[SubDCage::makeEdgeKey(f[k], f[(k + 1ULL) % 4ULL])]++;
    }
    std::vector<int> bdyDeg(outPts.size(), 0);
    std::vector<std::vector<int>> adj(outPts.size());
    for (const auto& kv : edgeUse) {
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        adj[static_cast<size_t>(a)].push_back(b);
        adj[static_cast<size_t>(b)].push_back(a);
        if (kv.second == 1) { bdyDeg[static_cast<size_t>(a)]++; bdyDeg[static_cast<size_t>(b)]++; }
        else if (kv.second > 2) { outPts.clear(); outQuads.clear(); return false; }
    }
    for (int d : bdyDeg) {
        if (d != 0 && d != 2) { outPts.clear(); outQuads.clear(); return false; }
    }

    for (size_t i = 0; i < outPts.size(); ++i) {
        if (bdyDeg[i] == 2) outPts[i] = closestPointOnPolygonBoundary(outPts[i], poly);
    }
    for (int iter = 0; iter < 6; ++iter) {
        std::vector<Eigen::Vector2d> next = outPts;
        for (size_t i = 0; i < outPts.size(); ++i) {
            if (bdyDeg[i] != 0 || adj[i].empty()) continue;
            Eigen::Vector2d avg = Eigen::Vector2d::Zero();
            for (int nb : adj[i]) avg += outPts[static_cast<size_t>(nb)];
            next[i] = avg / static_cast<double>(adj[i].size());
        }
        outPts.swap(next);
    }

    for (const auto& f : outQuads) {
        const auto& p0 = outPts[static_cast<size_t>(f[0])];
        const auto& p1 = outPts[static_cast<size_t>(f[1])];
        const auto& p2 = outPts[static_cast<size_t>(f[2])];
        const auto& p3 = outPts[static_cast<size_t>(f[3])];
        if (cross2D(p1 - p0, p2 - p0) <= 1e-6 || cross2D(p2 - p0, p3 - p0) <= 1e-6 ||
            cross2D(p2 - p1, p3 - p1) <= 1e-6 || cross2D(p0 - p3, p1 - p3) <= 1e-6) {
            outPts.clear();
            outQuads.clear();
            return false;
        }
    }
    return true;
}

} // namespace TubeCAD::SubDCore::Detail
