// libs/TubeCAD.Scan/src/LiveSectionSlicer.cpp
// Pure C++17 + Eigen3 BVH-accelerated live plane section slicer & O(S) polyline stitcher (Spec 10 §1.5).

#include <TubeCAD/Scan/LiveSectionSlicer.h>
#include "ScanInternalUtils.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace TubeCAD::Scan {

namespace {

using namespace detail;
constexpr uint32_t kNone = std::numeric_limits<uint32_t>::max();
constexpr uint64_t kEmptyEdge = std::numeric_limits<uint64_t>::max();
constexpr double kPlaneEps = 1e-12;

class EdgeKeySet {
public:
    explicit EdgeKeySet(size_t expectedEdges)
    {
        size_t cap = 256ULL;
        const size_t wanted = std::max<size_t>(256ULL, expectedEdges * 2ULL);
        while (cap < wanted) cap <<= 1ULL;
        m_keys.assign(cap, kEmptyEdge);
        m_mask = cap - 1ULL;
    }

    bool insert(uint64_t key)
    {
        if ((m_count + 1ULL) * 10ULL > m_keys.size() * 6ULL) rehash(m_keys.size() * 2ULL);
        size_t pos = static_cast<size_t>(splitmix64(key)) & m_mask;
        while (true) {
            uint64_t& slot = m_keys[pos];
            if (slot == kEmptyEdge) { slot = key; ++m_count; return true; }
            if (slot == key) return false;
            pos = (pos + 1ULL) & m_mask;
        }
    }

private:
    void rehash(size_t newCap)
    {
        std::vector<uint64_t> next(newCap, kEmptyEdge);
        const size_t nextMask = newCap - 1ULL;
        for (uint64_t k : m_keys) {
            if (k == kEmptyEdge) continue;
            size_t pos = static_cast<size_t>(splitmix64(k)) & nextMask;
            while (next[pos] != kEmptyEdge) pos = (pos + 1ULL) & nextMask;
            next[pos] = k;
        }
        m_keys.swap(next);
        m_mask = nextMask;
    }

    std::vector<uint64_t> m_keys;
    size_t m_mask = 0ULL;
    size_t m_count = 0ULL;
};

void buildPlaneFrame(const Eigen::Vector3d& unitNormal, const Eigen::Vector3d* preferredUAxis,
                     Eigen::Vector3d& outU, Eigen::Vector3d& outV) noexcept
{
    if (preferredUAxis && preferredUAxis->allFinite()) {
        const Eigen::Vector3d proj = *preferredUAxis - preferredUAxis->dot(unitNormal) * unitNormal;
        const double len = proj.norm();
        if (std::isfinite(len) && len > 1e-9) {
            outU = proj / len;
            outV = unitNormal.cross(outU).normalized();
            return;
        }
    }
    buildOrthonormalFrame(unitNormal, outU, outV);
}

bool intersectTriangleWithPlane(const float* triVerts, const Eigen::Vector3d& planeOrigin,
                                const Eigen::Vector3d& unitNormal,
                                Eigen::Vector3d& outA, Eigen::Vector3d& outB) noexcept
{
    const Eigen::Vector3d v[3] = {
        {static_cast<double>(triVerts[0]), static_cast<double>(triVerts[1]), static_cast<double>(triVerts[2])},
        {static_cast<double>(triVerts[3]), static_cast<double>(triVerts[4]), static_cast<double>(triVerts[5])},
        {static_cast<double>(triVerts[6]), static_cast<double>(triVerts[7]), static_cast<double>(triVerts[8])}
    };
    const double s[3] = {
        (v[0] - planeOrigin).dot(unitNormal),
        (v[1] - planeOrigin).dot(unitNormal),
        (v[2] - planeOrigin).dot(unitNormal)
    };

    int zeroIdx[3], zeroCount = 0;
    for (int k = 0; k < 3; ++k) { if (std::abs(s[k]) <= kPlaneEps) zeroIdx[zeroCount++] = k; }

    if (zeroCount == 3) return false;
    if (zeroCount == 2) {
        outA = v[zeroIdx[0]];
        outB = v[zeroIdx[1]];
        return (outB - outA).squaredNorm() > 1e-18;
    }
    if (zeroCount == 1) {
        const int z = zeroIdx[0], a = (z + 1) % 3, b = (z + 2) % 3;
        if ((s[a] > kPlaneEps && s[b] < -kPlaneEps) || (s[a] < -kPlaneEps && s[b] > kPlaneEps)) {
            outA = v[z];
            outB = v[a] + (s[a] / (s[a] - s[b])) * (v[b] - v[a]);
            return (outB - outA).squaredNorm() > 1e-18;
        }
        return false;
    }

    Eigen::Vector3d hits[2];
    int hitCount = 0;
    for (int e = 0; e < 3; ++e) {
        const int a = e, b = (e + 1) % 3;
        if ((s[a] > 0.0) != (s[b] > 0.0)) {
            hits[hitCount++] = v[a] + (s[a] / (s[a] - s[b])) * (v[b] - v[a]);
            if (hitCount == 2) break;
        }
    }
    if (hitCount != 2) return false;
    outA = hits[0];
    outB = hits[1];
    return (outB - outA).squaredNorm() > 1e-18;
}

} // namespace

LiveSectionResult sliceMeshWithPlane(const ImmutableRawMesh& mesh, const ScanBvh& bvh,
                                     const Eigen::Vector3d& planeOrigin, const Eigen::Vector3d& planeNormal,
                                     const ScanBvh::QueryFilter* filter, const Eigen::Vector3d* preferredUAxis)
{
    const auto t0 = std::chrono::steady_clock::now();
    LiveSectionResult res;
    if (mesh.empty() || bvh.empty() || bvh.mesh().get() != &mesh ||
        !planeOrigin.allFinite() || !planeNormal.allFinite()) {
        return res;
    }
    const double nLen = planeNormal.norm();
    if (!std::isfinite(nLen) || nLen <= 1e-12) return res;

    const Eigen::Vector3d unitNormal = planeNormal / nLen;
    Eigen::Vector3d uAxis, vAxis;
    buildPlaneFrame(unitNormal, preferredUAxis, uAxis, vAxis);

    res.valid = true;
    res.planeOrigin = planeOrigin;
    res.planeNormal = unitNormal;
    res.uAxis = uAxis;
    res.vAxis = vAxis;

    std::vector<uint32_t> candidateTris;
    bvh.queryPlane(planeOrigin, unitNormal, candidateTris, filter);
    if (candidateTris.empty()) {
        res.buildTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return res;
    }

    const BoundingBox3f& bounds = mesh.bounds();
    const double invTol = 1.0 / computeWeldTolerance(bounds, 1e-7, 1e-4);
    const double ox = static_cast<double>(bounds.min[0]), oy = static_cast<double>(bounds.min[1]), oz = static_cast<double>(bounds.min[2]);

    QuantizedPointIdTable pointTable(candidateTris.size());
    EdgeKeySet edgeSet(candidateTris.size());
    std::vector<Eigen::Vector3d> nodePos;
    std::vector<std::pair<uint32_t, uint32_t>> segments;
    nodePos.reserve(candidateTris.size());
    segments.reserve(candidateTris.size());

    auto getNodeId = [&](const Eigen::Vector3d& p) -> uint32_t {
        bool inserted = false;
        const uint32_t id = pointTable.getOrInsert(
            quantizeCoord(p.x(), ox, invTol), quantizeCoord(p.y(), oy, invTol), quantizeCoord(p.z(), oz, invTol), inserted);
        if (inserted) nodePos.push_back(p);
        return id;
    };

    const float* verts = mesh.vertexData();
    for (uint32_t triIdx : candidateTris) {
        Eigen::Vector3d pA, pB;
        if (!intersectTriangleWithPlane(verts + static_cast<size_t>(triIdx) * 9ULL, planeOrigin, unitNormal, pA, pB)) {
            continue;
        }
        const uint32_t u = getNodeId(pA), v = getNodeId(pB);
        if (u == v) continue;
        const uint64_t eKey = (static_cast<uint64_t>(std::min(u, v)) << 32ULL) | static_cast<uint64_t>(std::max(u, v));
        if (edgeSet.insert(eKey)) segments.emplace_back(u, v);
    }

    res.rawSegmentCount = segments.size();
    if (segments.empty()) {
        res.buildTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return res;
    }

    const size_t numNodes = nodePos.size(), numSegs = segments.size();
    std::vector<uint32_t> head(numNodes, kNone), degree(numNodes, 0U);
    std::vector<uint32_t> heTo(numSegs * 2ULL), heSeg(numSegs * 2ULL), heNext(numSegs * 2ULL);

    auto addHalfEdge = [&](uint32_t heIdx, uint32_t from, uint32_t to, uint32_t segIdx) noexcept {
        heTo[heIdx] = to; heSeg[heIdx] = segIdx; heNext[heIdx] = head[from];
        head[from] = heIdx; ++degree[from];
    };
    for (uint32_t s = 0; s < static_cast<uint32_t>(numSegs); ++s) {
        addHalfEdge(s * 2U, segments[s].first, segments[s].second, s);
        addHalfEdge(s * 2U + 1U, segments[s].second, segments[s].first, s);
    }

    std::vector<uint8_t> segUsed(numSegs, 0U);
    std::vector<uint32_t> chain;

    auto emitChain = [&](uint32_t startNode, uint32_t firstHe) {
        chain.clear();
        segUsed[heSeg[firstHe]] = 1U;
        uint32_t prev = startNode, curr = heTo[firstHe];
        chain.push_back(startNode);
        bool closed = false;

        while (true) {
            if (curr == startNode) { if (chain.size() >= 3ULL) closed = true; break; }
            chain.push_back(curr);
            const Eigen::Vector3d inDir = (nodePos[curr] - nodePos[prev]).normalized();
            uint32_t bestHe = kNone;
            double bestDot = -2.0;
            for (uint32_t he = head[curr]; he != kNone; he = heNext[he]) {
                if (segUsed[heSeg[he]] != 0U) continue;
                const Eigen::Vector3d outVec = nodePos[heTo[he]] - nodePos[curr];
                const double len = outVec.norm();
                const double dot = (len > 1e-12) ? inDir.dot(outVec / len) : -1.0;
                if (bestHe == kNone || dot > bestDot) { bestDot = dot; bestHe = he; }
            }
            if (bestHe == kNone) break;
            segUsed[heSeg[bestHe]] = 1U;
            prev = curr;
            curr = heTo[bestHe];
        }

        if (chain.size() < 2ULL) return;
        SectionPolyline poly;
        poly.closed = closed;
        poly.points3D.reserve(chain.size());
        poly.points2D.reserve(chain.size());
        for (uint32_t nid : chain) {
            const Eigen::Vector3d& p = nodePos[nid];
            const Eigen::Vector3d rel = p - planeOrigin;
            poly.points3D.push_back(p);
            poly.points2D.emplace_back(rel.dot(uAxis), rel.dot(vAxis));
        }
        res.polylines.push_back(std::move(poly));
    };

    for (uint32_t v = 0; v < static_cast<uint32_t>(numNodes); ++v) {
        if (degree[v] == 0U || degree[v] == 2U) continue;
        for (uint32_t he = head[v]; he != kNone; he = heNext[he]) {
            if (segUsed[heSeg[he]] == 0U) emitChain(v, he);
        }
    }
    for (uint32_t s = 0; s < static_cast<uint32_t>(numSegs); ++s) {
        if (segUsed[s] == 0U) emitChain(segments[s].first, s * 2U);
    }

    res.buildTimeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::Scan
