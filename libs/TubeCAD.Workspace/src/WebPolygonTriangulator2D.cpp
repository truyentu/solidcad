// libs/TubeCAD.Workspace/src/WebPolygonTriangulator2D.cpp
// Pure Layer 2 C++17 + Eigen3 2D Multi-Hole Polygon Bridge & Ear-Clipping Triangulator (ZERO VTK/QtGui).

#include <TubeCAD/Workspace/WebSceneTessellator.h>
#include "WebScenePolygonTriangulator.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace TubeCAD::Workspace {

namespace {

double cross2D(const Eigen::Vector2d& a, const Eigen::Vector2d& b, const Eigen::Vector2d& c) noexcept
{
    return (b.x() - a.x()) * (c.y() - a.y()) - (b.y() - a.y()) * (c.x() - a.x());
}

double signedArea2x(const std::vector<Eigen::Vector2d>& ring) noexcept
{
    double s = 0.0;
    const std::size_t n = ring.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& a = ring[i];
        const auto& b = ring[(i + 1ULL) % n];
        s += a.x() * b.y() - b.x() * a.y();
    }
    return s;
}

bool cleanRing2D(const std::vector<Eigen::Vector2d>& raw, bool wantCcw, std::vector<Eigen::Vector2d>& out)
{
    out.clear();
    out.reserve(raw.size());
    for (const auto& p : raw) {
        if (!std::isfinite(p.x()) || !std::isfinite(p.y())) return false;
        if (!out.empty() && (p - out.back()).squaredNorm() <= 1e-16) continue;
        out.push_back(p);
    }
    while (out.size() >= 2ULL && (out.back() - out.front()).squaredNorm() <= 1e-16) {
        out.pop_back();
    }
    bool removedAny = true;
    while (removedAny && out.size() >= 3ULL) {
        removedAny = false;
        const std::size_t n = out.size();
        for (std::size_t i = 0; i < n; ++i) {
            const auto& a = out[(i + n - 1ULL) % n];
            const auto& b = out[i];
            const auto& c = out[(i + 1ULL) % n];
            const double la = (b - a).norm();
            const double lb = (c - b).norm();
            if (la <= 1e-9 || lb <= 1e-9 || std::abs(cross2D(a, b, c)) <= 1e-11 * std::max(1.0, la * lb)) {
                out.erase(out.begin() + static_cast<std::ptrdiff_t>(i));
                removedAny = true;
                break;
            }
        }
    }
    if (out.size() < 3ULL) return false;
    const double a2 = signedArea2x(out);
    if (!std::isfinite(a2) || std::abs(a2) <= 1e-9) return false;
    if ((wantCcw && a2 < 0.0) || (!wantCcw && a2 > 0.0)) {
        std::reverse(out.begin(), out.end());
    }
    return true;
}

bool properSegmentsIntersect2D(const Eigen::Vector2d& a, const Eigen::Vector2d& b,
                               const Eigen::Vector2d& c, const Eigen::Vector2d& d) noexcept
{
    const double o1 = cross2D(a, b, c);
    const double o2 = cross2D(a, b, d);
    const double o3 = cross2D(c, d, a);
    const double o4 = cross2D(c, d, b);
    return ((o1 > 1e-10 && o2 < -1e-10) || (o1 < -1e-10 && o2 > 1e-10)) &&
           ((o3 > 1e-10 && o4 < -1e-10) || (o3 < -1e-10 && o4 > 1e-10));
}

bool ringHasSelfIntersection(const std::vector<Eigen::Vector2d>& ring) noexcept
{
    const std::size_t n = ring.size();
    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t iNext = (i + 1ULL) % n;
        for (std::size_t j = i + 2ULL; j < n; ++j) {
            if (i == 0ULL && j + 1ULL == n) continue;
            const std::size_t jNext = (j + 1ULL) % n;
            if (properSegmentsIntersect2D(ring[i], ring[iNext], ring[j], ring[jNext])) return true;
        }
    }
    return false;
}

bool pointInOrOnTriangle2D(const Eigen::Vector2d& p,
                           const Eigen::Vector2d& a,
                           const Eigen::Vector2d& b,
                           const Eigen::Vector2d& c) noexcept
{
    // Ensure CCW ordering of (a, b, c) for half-plane test
    if (cross2D(a, b, c) >= 0.0) {
        return cross2D(a, b, p) >= -1e-10 && cross2D(b, c, p) >= -1e-10 && cross2D(c, a, p) >= -1e-10;
    }
    return cross2D(a, c, p) >= -1e-10 && cross2D(c, b, p) >= -1e-10 && cross2D(b, a, p) >= -1e-10;
}

bool spliceHoleViaRightmostBridge(std::vector<Eigen::Vector2d>& outerCcw,
                                  const std::vector<Eigen::Vector2d>& holeCw)
{
    std::size_t holeIdx = 0ULL;
    for (std::size_t i = 1ULL; i < holeCw.size(); ++i) {
        if (holeCw[i].x() > holeCw[holeIdx].x() ||
            (std::abs(holeCw[i].x() - holeCw[holeIdx].x()) <= 1e-12 && holeCw[i].y() < holeCw[holeIdx].y())) {
            holeIdx = i;
        }
    }
    const Eigen::Vector2d M = holeCw[holeIdx];
    const std::size_t n = outerCcw.size();

    double bestX = std::numeric_limits<double>::infinity();
    std::size_t candIdx = n;
    for (std::size_t i = 0; i < n; ++i) {
        const Eigen::Vector2d& A = outerCcw[i];
        const Eigen::Vector2d& B = outerCcw[(i + 1ULL) % n];
        if ((A - M).squaredNorm() <= 1e-16) { candIdx = i; bestX = M.x(); break; }
        if ((B - M).squaredNorm() <= 1e-16) { candIdx = (i + 1ULL) % n; bestX = M.x(); break; }

        if ((A.y() > M.y()) == (B.y() > M.y())) continue;
        const double dy = B.y() - A.y();
        if (std::abs(dy) <= 1e-15) continue;
        const double xInt = A.x() + ((M.y() - A.y()) / dy) * (B.x() - A.x());
        if (xInt >= M.x() - 1e-9 && xInt < bestX) {
            bestX = xInt;
            candIdx = (A.x() >= B.x()) ? i : ((i + 1ULL) % n);
        }
    }
    if (candIdx >= n) return false;

    const Eigen::Vector2d I(bestX, M.y());
    const Eigen::Vector2d P = outerCcw[candIdx];
    std::size_t visibleIdx = candIdx;
    if ((P - I).squaredNorm() > 1e-16 && (P - M).squaredNorm() > 1e-16) {
        double bestCos = -2.0;
        double bestDistSq = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < n; ++i) {
            const Eigen::Vector2d& prev = outerCcw[(i + n - 1ULL) % n];
            const Eigen::Vector2d& curr = outerCcw[i];
            const Eigen::Vector2d& next = outerCcw[(i + 1ULL) % n];
            if (cross2D(prev, curr, next) > 1e-11) continue; // Only reflex/collinear vertices can block (M, I, P)
            if ((curr - M).squaredNorm() <= 1e-16 || (curr - P).squaredNorm() <= 1e-16) continue;
            if (!pointInOrOnTriangle2D(curr, M, I, P)) continue;

            const Eigen::Vector2d d = curr - M;
            const double dSq = d.squaredNorm();
            if (dSq <= 1e-18) continue;
            const double cosAng = std::abs(d.x()) / std::sqrt(dSq); // Minimize angle with +X ray
            if (cosAng > bestCos + 1e-12 || (std::abs(cosAng - bestCos) <= 1e-12 && dSq < bestDistSq)) {
                bestCos = cosAng;
                bestDistSq = dSq;
                visibleIdx = i;
            }
        }
    }

    std::vector<Eigen::Vector2d> merged;
    merged.reserve(n + holeCw.size() + 2ULL);
    for (std::size_t i = 0; i <= visibleIdx; ++i) merged.push_back(outerCcw[i]);
    for (std::size_t k = 0; k < holeCw.size(); ++k) {
        merged.push_back(holeCw[(holeIdx + k) % holeCw.size()]);
    }
    merged.push_back(holeCw[holeIdx]);
    for (std::size_t i = visibleIdx; i < n; ++i) merged.push_back(outerCcw[i]);
    outerCcw.swap(merged);
    return true;
}

} // namespace

bool detail::triangulatePolygonWithHoles2DImpl(
    const std::vector<Eigen::Vector2d>& outerPolygon2D,
    const std::vector<std::vector<Eigen::Vector2d>>& innerPolygons2D,
    std::vector<Eigen::Vector2d>& outVertices2D,
    std::vector<std::uint32_t>& outTriIndices)
{
    outVertices2D.clear();
    outTriIndices.clear();

    std::vector<Eigen::Vector2d> merged;
    if (!cleanRing2D(outerPolygon2D, /*wantCcw=*/true, merged)) return false;
    if (ringHasSelfIntersection(merged)) return false;

    struct HoleItem {
        double maxX = -std::numeric_limits<double>::infinity();
        std::vector<Eigen::Vector2d> ringCw;
    };
    std::vector<HoleItem> holes;
    holes.reserve(innerPolygons2D.size());
    for (const auto& rawHole : innerPolygons2D) {
        HoleItem item;
        if (!cleanRing2D(rawHole, /*wantCcw=*/false, item.ringCw)) continue;
        if (ringHasSelfIntersection(item.ringCw)) return false;
        for (const auto& p : item.ringCw) item.maxX = std::max(item.maxX, p.x());
        holes.push_back(std::move(item));
    }
    std::sort(holes.begin(), holes.end(), [](const HoleItem& a, const HoleItem& b) {
        return a.maxX > b.maxX;
    });

    for (const auto& h : holes) {
        if (!spliceHoleViaRightmostBridge(merged, h.ringCw)) return false;
    }

    std::vector<std::uint32_t> V(merged.size());
    std::iota(V.begin(), V.end(), 0U);
    outTriIndices.reserve(merged.size() * 3ULL);

    for (double eps : {1e-10, -1e-11}) {
        std::size_t idx = 0ULL;
        std::size_t stallCount = 0ULL;
        while (V.size() > 3ULL && stallCount < V.size()) {
            const std::size_t n = V.size();
            const std::uint32_t iPrev = V[(idx + n - 1ULL) % n];
            const std::uint32_t iCurr = V[idx % n];
            const std::uint32_t iNext = V[(idx + 1ULL) % n];
            const auto& a = merged[iPrev];
            const auto& b = merged[iCurr];
            const auto& c = merged[iNext];
            const double area2 = cross2D(a, b, c);
            if (area2 > eps) {
                bool blocked = false;
                if (area2 > 1e-12) {
                    for (std::size_t k = 0; k < n; ++k) {
                        const std::uint32_t vi = V[k];
                        const auto& p = merged[vi];
                        if ((p - a).squaredNorm() <= 1e-16 ||
                            (p - b).squaredNorm() <= 1e-16 ||
                            (p - c).squaredNorm() <= 1e-16) {
                            continue; // Skip bridge-twin coincident vertices!
                        }
                        if (pointInOrOnTriangle2D(p, a, b, c)) {
                            blocked = true;
                            break;
                        }
                    }
                }
                if (!blocked) {
                    if (area2 > 1e-12) {
                        outTriIndices.insert(outTriIndices.end(), {iPrev, iCurr, iNext});
                    }
                    V.erase(V.begin() + static_cast<std::ptrdiff_t>(idx % n));
                    stallCount = 0ULL;
                    continue;
                }
            }
            ++idx;
            ++stallCount;
        }
        if (V.size() <= 3ULL) break;
    }

    if (V.size() > 3ULL) {
        outTriIndices.clear();
        return false;
    }
    if (V.size() == 3ULL && cross2D(merged[V[0]], merged[V[1]], merged[V[2]]) > 1e-12) {
        outTriIndices.insert(outTriIndices.end(), {V[0], V[1], V[2]});
    }
    if (outTriIndices.empty()) return false;

    outVertices2D = std::move(merged);
    return true;
}

bool WebSceneTessellator::triangulatePolygonWithHoles2D(
    const std::vector<Eigen::Vector2d>& outerPolygon2D,
    const std::vector<std::vector<Eigen::Vector2d>>& innerPolygons2D,
    std::vector<Eigen::Vector2d>& outVertices2D,
    std::vector<std::uint32_t>& outTriIndices)
{
    return detail::triangulatePolygonWithHoles2DImpl(
        outerPolygon2D, innerPolygons2D, outVertices2D, outTriIndices);
}

} // namespace TubeCAD::Workspace
