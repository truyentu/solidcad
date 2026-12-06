// libs/TubeCAD.Scan/src/ScanRegionGrowing.cpp
// Pure C++17 + Eigen3 triangle adjacency, anti-bleed Paint Brush & Magic Wand (Spec 10 §1.2).

#include <TubeCAD/Scan/ScanRegionGrowing.h>
#include "ScanInternalUtils.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace TubeCAD::Scan {

namespace {

using namespace detail;
constexpr uint64_t kEmptyEdgeKey = std::numeric_limits<uint64_t>::max();

class DirectedHalfEdgeTable {
public:
    explicit DirectedHalfEdgeTable(size_t expectedHalfEdges)
    {
        size_t cap = 1024ULL;
        const size_t wanted = std::max<size_t>(1024ULL, expectedHalfEdges * 2ULL);
        while (cap < wanted) cap <<= 1ULL;
        m_slots.assign(cap, Slot{kEmptyEdgeKey, 0U, 0U, 0U});
        m_mask = cap - 1ULL;
    }

    bool tryPairOpposite(uint32_t u, uint32_t v, uint32_t& outTri, uint8_t& outEdge) noexcept
    {
        const uint64_t oppKey = makeKey(v, u);
        size_t pos = static_cast<size_t>(splitmix64(oppKey)) & m_mask;
        while (true) {
            Slot& s = m_slots[pos];
            if (s.key == kEmptyEdgeKey) return false;
            if (s.key == oppKey) {
                if (s.paired != 0U) return false;
                s.paired = 1U;
                outTri = s.tri;
                outEdge = s.edge;
                return true;
            }
            pos = (pos + 1ULL) & m_mask;
        }
    }

    void insertIfAbsent(uint32_t u, uint32_t v, uint32_t tri, uint8_t edge)
    {
        if ((m_count + 1ULL) * 10ULL > m_slots.size() * 6ULL) rehash(m_slots.size() * 2ULL);
        const uint64_t key = makeKey(u, v);
        size_t pos = static_cast<size_t>(splitmix64(key)) & m_mask;
        while (true) {
            Slot& s = m_slots[pos];
            if (s.key == kEmptyEdgeKey) { s = Slot{key, tri, edge, 0U}; ++m_count; return; }
            if (s.key == key) return;
            pos = (pos + 1ULL) & m_mask;
        }
    }

private:
    struct Slot { uint64_t key; uint32_t tri; uint8_t edge; uint8_t paired; };
    static inline uint64_t makeKey(uint32_t u, uint32_t v) noexcept
    {
        return (static_cast<uint64_t>(u) << 32ULL) | static_cast<uint64_t>(v);
    }

    void rehash(size_t newCap)
    {
        std::vector<Slot> next(newCap, Slot{kEmptyEdgeKey, 0U, 0U, 0U});
        const size_t nextMask = newCap - 1ULL;
        for (const auto& s : m_slots) {
            if (s.key == kEmptyEdgeKey) continue;
            size_t pos = static_cast<size_t>(splitmix64(s.key)) & nextMask;
            while (next[pos].key != kEmptyEdgeKey) pos = (pos + 1ULL) & nextMask;
            next[pos] = s;
        }
        m_slots.swap(next);
        m_mask = nextMask;
    }

    std::vector<Slot> m_slots;
    size_t m_mask = 0ULL;
    size_t m_count = 0ULL;
};

inline bool triOverlapsBox(const float* verts, uint32_t triIdx, const BoundingBox3f& box) noexcept
{
    const float* v = verts + static_cast<size_t>(triIdx) * 9ULL;
    const float lo[3] = {std::min({v[0], v[3], v[6]}), std::min({v[1], v[4], v[7]}), std::min({v[2], v[5], v[8]})};
    const float hi[3] = {std::max({v[0], v[3], v[6]}), std::max({v[1], v[4], v[7]}), std::max({v[2], v[5], v[8]})};
    return lo[0] <= box.max[0] && hi[0] >= box.min[0] &&
           lo[1] <= box.max[1] && hi[1] >= box.min[1] &&
           lo[2] <= box.max[2] && hi[2] >= box.min[2];
}

struct ResolvedAntiBleed {
    bool active = false;
    bool checkOcclusion = false;
    Eigen::Vector3d cameraOrigin = Eigen::Vector3d::Zero();
    Eigen::Vector3d viewToCam = Eigen::Vector3d::UnitZ();
    double minFacingCos = 0.258819;
    double occlusionTolMm = 0.5;
    QueryFilter occlusionFilter;
};

ResolvedAntiBleed resolveAntiBleed(const AntiBleedCamera* camera, const QueryFilter* filter) noexcept
{
    ResolvedAntiBleed ab;
    if (!camera || !camera->viewToCameraDir.allFinite() || camera->viewToCameraDir.squaredNorm() <= 1e-24) {
        return ab;
    }
    ab.active = true;
    ab.viewToCam = camera->viewToCameraDir.normalized();
    ab.minFacingCos = std::cos(std::clamp(camera->maxFacingAngleDeg, 0.0, 180.0) * (kPi / 180.0));
    ab.occlusionTolMm = (std::isfinite(camera->occlusionToleranceMm) && camera->occlusionToleranceMm >= 0.0)
        ? camera->occlusionToleranceMm : 0.5;
    ab.checkOcclusion = camera->checkFrontSurfaceOcclusion && camera->cameraOrigin.allFinite();
    ab.cameraOrigin = camera->cameraOrigin;
    if (filter) {
        ab.occlusionFilter.cropBox = filter->cropBox;
        ab.occlusionFilter.hiddenFlags = filter->hiddenFlags;
    }
    ab.occlusionFilter.frontFacingOnly = true;
    ab.occlusionFilter.viewToCameraDir = ab.viewToCam;
    ab.occlusionFilter.minFacingCos = 0.0;
    return ab;
}

bool passesStaticFilters(uint32_t triIdx, const float* verts, const Eigen::Vector3d& normal,
                         const QueryFilter* filter, const ResolvedAntiBleed& ab) noexcept
{
    if (filter) {
        if (filter->hiddenFlags && triIdx < filter->hiddenFlags->size() && (*filter->hiddenFlags)[triIdx] != 0U) {
            return false;
        }
        if (filter->cropBox && filter->cropBox->valid && !triOverlapsBox(verts, triIdx, *filter->cropBox)) {
            return false;
        }
        if (filter->frontFacingOnly && filter->viewToCameraDir.allFinite() &&
            filter->viewToCameraDir.squaredNorm() > 1e-24 &&
            normal.dot(filter->viewToCameraDir.normalized()) <= filter->minFacingCos) {
            return false;
        }
    }
    return !(ab.active && normal.dot(ab.viewToCam) <= ab.minFacingCos);
}

bool passesOcclusionCheck(uint32_t triIdx, const Eigen::Vector3d& centroid,
                          const ScanBvh& bvh, const ResolvedAntiBleed& ab)
{
    if (!ab.checkOcclusion) return true;
    const Eigen::Vector3d toTri = centroid - ab.cameraOrigin;
    const double depth = toTri.norm();
    if (!std::isfinite(depth) || depth <= 1e-9) return true;
    RayHit hit;
    if (!bvh.raycast(ab.cameraOrigin, toTri / depth, hit, &ab.occlusionFilter)) return true;
    if (hit.triangleIndex == triIdx) return true;
    return (depth - hit.t) <= std::max(ab.occlusionTolMm, 1e-5 * depth);
}

} // namespace

TriangleAdjacency TriangleAdjacency::build(const ImmutableRawMesh& mesh)
{
    TriangleAdjacency adj;
    const uint64_t triCount64 = mesh.triangleCount();
    if (triCount64 == 0ULL || triCount64 > static_cast<uint64_t>(std::numeric_limits<int32_t>::max())) return adj;

    const uint32_t triCount = static_cast<uint32_t>(triCount64);
    adj.m_triangleCount = static_cast<size_t>(triCount);
    adj.m_neighbors.assign(static_cast<size_t>(triCount) * 3ULL, -1);

    const BoundingBox3f& b = mesh.bounds();
    const double invTol = 1.0 / computeWeldTolerance(b);
    const double ox = static_cast<double>(b.min[0]), oy = static_cast<double>(b.min[1]), oz = static_cast<double>(b.min[2]);

    QuantizedPointIdTable vertTable(std::max<size_t>(triCount / 2U, 512ULL));
    DirectedHalfEdgeTable edgeTable(std::max<size_t>(static_cast<size_t>(triCount) * 3ULL / 2ULL, 1024ULL));
    const float* verts = mesh.vertexData();

    for (uint32_t t = 0; t < triCount; ++t) {
        const float* v = verts + static_cast<size_t>(t) * 9ULL;
        uint32_t vid[3];
        for (int k = 0; k < 3; ++k) {
            bool inserted = false;
            vid[k] = vertTable.getOrInsert(
                quantizeCoord(v[k * 3 + 0], ox, invTol),
                quantizeCoord(v[k * 3 + 1], oy, invTol),
                quantizeCoord(v[k * 3 + 2], oz, invTol), inserted);
        }
        for (uint8_t e = 0; e < 3; ++e) {
            const uint32_t u = vid[e], w = vid[(e + 1U) % 3U];
            if (u == w) continue;
            uint32_t oppTri = 0U;
            uint8_t oppEdge = 0U;
            if (edgeTable.tryPairOpposite(u, w, oppTri, oppEdge)) {
                adj.m_neighbors[static_cast<size_t>(t) * 3ULL + e] = static_cast<int32_t>(oppTri);
                adj.m_neighbors[static_cast<size_t>(oppTri) * 3ULL + oppEdge] = static_cast<int32_t>(t);
            } else {
                edgeTable.insertIfAbsent(u, w, t, e);
            }
        }
    }
    return adj;
}

std::vector<uint32_t> paintBrushSelect(const ImmutableRawMesh& mesh, const ScanBvh& bvh,
                                       const Eigen::Vector3d& center, double radius,
                                       const PaintBrushOptions& opts)
{
    std::vector<uint32_t> result;
    if (mesh.empty() || bvh.empty() || bvh.mesh().get() != &mesh ||
        !center.allFinite() || !std::isfinite(radius) || radius < 0.0 || opts.maxTriangles == 0ULL) {
        return result;
    }

    const ResolvedAntiBleed ab = resolveAntiBleed(opts.camera, opts.filter);
    QueryFilter bvhFilter;
    if (opts.filter) bvhFilter = *opts.filter;
    if (ab.active && !bvhFilter.frontFacingOnly) {
        bvhFilter.frontFacingOnly = true;
        bvhFilter.viewToCameraDir = ab.viewToCam;
        bvhFilter.minFacingCos = ab.minFacingCos;
    }

    std::vector<uint32_t> candidates;
    bvh.queryRadius(center, radius, candidates, (opts.filter || ab.active) ? &bvhFilter : nullptr);
    if (candidates.empty()) return result;

    const float* verts = mesh.vertexData();
    const float* normals = mesh.faceNormalData();
    result.reserve(std::min(candidates.size(), opts.maxTriangles));

    for (uint32_t triIdx : candidates) {
        const Eigen::Vector3d n = loadUnitFaceNormal(verts, normals, triIdx);
        if (!passesStaticFilters(triIdx, verts, n, opts.filter, ab)) continue;
        if (ab.checkOcclusion && !passesOcclusionCheck(triIdx, loadTriCentroid(verts, triIdx), bvh, ab)) continue;
        result.push_back(triIdx);
    }

    if (result.size() > opts.maxTriangles) {
        auto distSq = [&](uint32_t t) noexcept { return (loadTriCentroid(verts, t) - center).squaredNorm(); };
        std::nth_element(result.begin(), result.begin() + static_cast<std::ptrdiff_t>(opts.maxTriangles), result.end(),
                         [&](uint32_t a, uint32_t b) { return distSq(a) < distSq(b); });
        result.resize(opts.maxTriangles);
    }
    return result;
}

std::vector<uint32_t> magicWandSelect(const ImmutableRawMesh& mesh, const ScanBvh& bvh,
                                      const TriangleAdjacency& adj, uint32_t seedTri,
                                      const MagicWandOptions& opts)
{
    std::vector<uint32_t> result;
    const uint64_t triCount64 = mesh.triangleCount();
    if (mesh.empty() || bvh.empty() || bvh.mesh().get() != &mesh || adj.empty() ||
        adj.triangleCount() != triCount64 || static_cast<uint64_t>(seedTri) >= triCount64 || opts.maxTriangles == 0ULL) {
        return result;
    }

    const float* verts = mesh.vertexData();
    const float* normals = mesh.faceNormalData();
    const ResolvedAntiBleed ab = resolveAntiBleed(opts.camera, opts.filter);

    const Eigen::Vector3d seedNormal = loadUnitFaceNormal(verts, normals, seedTri);
    if (seedNormal.squaredNorm() <= 1e-12) return result;
    const Eigen::Vector3d seedCentroid = loadTriCentroid(verts, seedTri);
    if (!passesStaticFilters(seedTri, verts, seedNormal, opts.filter, ab) ||
        !passesOcclusionCheck(seedTri, seedCentroid, bvh, ab)) {
        return result;
    }

    const double cosGlobal = std::cos(std::clamp(opts.globalAngleDeg, 0.0, 180.0) * (kPi / 180.0));
    const double cosStep = std::cos(std::clamp(opts.stepAngleDeg, 0.0, 180.0) * (kPi / 180.0));
    const double planarityTol = (std::isfinite(opts.planarityTolMm) && opts.planarityTolMm >= 0.0) ? opts.planarityTolMm : 1.5;

    std::vector<uint8_t> state(static_cast<size_t>(triCount64), 0U);
    state[seedTri] = 1U;
    result.push_back(seedTri);

    Eigen::Vector3d sumPos = seedCentroid, sumNormal = seedNormal;
    Eigen::Vector3d planeOrigin = seedCentroid, planeNormal = seedNormal;

    for (size_t head = 0; head < result.size() && result.size() < opts.maxTriangles; ++head) {
        const uint32_t curr = result[head];
        const Eigen::Vector3d currNormal = loadUnitFaceNormal(verts, normals, curr);
        for (int32_t nbSigned : adj.neighbors(curr)) {
            if (nbSigned < 0 || result.size() >= opts.maxTriangles) continue;
            const uint32_t nb = static_cast<uint32_t>(nbSigned);
            if (state[nb] != 0U) continue;

            const Eigen::Vector3d nbNormal = loadUnitFaceNormal(verts, normals, nb);
            if (nbNormal.squaredNorm() <= 1e-12 ||
                !passesStaticFilters(nb, verts, nbNormal, opts.filter, ab) ||
                nbNormal.dot(seedNormal) < cosGlobal) {
                state[nb] = 2U;
                continue;
            }
            if (nbNormal.dot(currNormal) < cosStep) continue;
            const Eigen::Vector3d nbCentroid = loadTriCentroid(verts, nb);
            if (std::abs((nbCentroid - planeOrigin).dot(planeNormal)) > planarityTol) continue;
            if (!passesOcclusionCheck(nb, nbCentroid, bvh, ab)) { state[nb] = 2U; continue; }

            state[nb] = 1U;
            result.push_back(nb);
            sumPos += nbCentroid;
            sumNormal += nbNormal;
            planeOrigin = sumPos / static_cast<double>(result.size());
            const double nLen = sumNormal.norm();
            if (nLen > 1e-12) planeNormal = sumNormal / nLen;
        }
    }
    return result;
}

void collectUniqueVerticesFromTriangles(const ImmutableRawMesh& mesh,
                                        const std::vector<uint32_t>& triIndices,
                                        std::vector<Eigen::Vector3d>& outPoints,
                                        std::vector<Eigen::Vector3d>* outNormals)
{
    outPoints.clear();
    if (outNormals) outNormals->clear();
    if (mesh.empty() || triIndices.empty()) return;

    const BoundingBox3f& b = mesh.bounds();
    const double invTol = 1.0 / computeWeldTolerance(b);
    const double ox = static_cast<double>(b.min[0]), oy = static_cast<double>(b.min[1]), oz = static_cast<double>(b.min[2]);

    QuantizedPointIdTable table(std::max<size_t>(triIndices.size(), 64ULL));
    std::vector<Eigen::Vector3d> fallbackNormals;
    outPoints.reserve(triIndices.size());
    if (outNormals) { outNormals->reserve(triIndices.size()); fallbackNormals.reserve(triIndices.size()); }

    const uint64_t triCount = mesh.triangleCount();
    const float* verts = mesh.vertexData();
    const float* normals = mesh.faceNormalData();

    for (uint32_t triIdx : triIndices) {
        if (static_cast<uint64_t>(triIdx) >= triCount) continue;
        const float* v = verts + static_cast<size_t>(triIdx) * 9ULL;
        const Eigen::Vector3d faceN = outNormals ? loadUnitFaceNormal(verts, normals, triIdx) : Eigen::Vector3d::Zero();
        for (int k = 0; k < 3; ++k) {
            bool inserted = false;
            const uint32_t id = table.getOrInsert(
                quantizeCoord(v[k * 3 + 0], ox, invTol),
                quantizeCoord(v[k * 3 + 1], oy, invTol),
                quantizeCoord(v[k * 3 + 2], oz, invTol), inserted);
            if (inserted) {
                outPoints.emplace_back(static_cast<double>(v[k * 3 + 0]),
                                       static_cast<double>(v[k * 3 + 1]),
                                       static_cast<double>(v[k * 3 + 2]));
                if (outNormals) { outNormals->push_back(faceN); fallbackNormals.push_back(faceN); }
            } else if (outNormals) {
                (*outNormals)[id] += faceN;
            }
        }
    }
    if (outNormals) {
        for (size_t i = 0; i < outNormals->size(); ++i) {
            const double len = (*outNormals)[i].norm();
            (*outNormals)[i] = (std::isfinite(len) && len > 1e-12) ? Eigen::Vector3d((*outNormals)[i] / len) : fallbackNormals[i];
        }
    }
}

} // namespace TubeCAD::Scan
