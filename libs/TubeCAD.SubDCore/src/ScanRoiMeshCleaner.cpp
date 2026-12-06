// libs/TubeCAD.SubDCore/src/ScanRoiMeshCleaner.cpp
// Layer 1 scan ROI crop, quantized weld, edge-connected isolation, pinch-split & pinhole repair.

#include <TubeCAD/SubDCore/ScanRoiMeshCleaner.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include "ScanRoiTopologyHelpers.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;

inline uint64_t splitmix64(uint64_t x) noexcept
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

struct QuantKey {
    int64_t x = 0, y = 0, z = 0;
    bool operator==(const QuantKey& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct QuantKeyHash {
    size_t operator()(const QuantKey& k) const noexcept
    {
        uint64_t h = splitmix64(static_cast<uint64_t>(k.x));
        h = splitmix64(h ^ (static_cast<uint64_t>(k.y) * 0x9e3779b97f4a7c15ULL));
        return static_cast<size_t>(splitmix64(h ^ (static_cast<uint64_t>(k.z) * 0xbf58476d1ce4e5b9ULL)));
    }
};

struct TriKey {
    int a = 0, b = 0, c = 0;
    bool operator==(const TriKey& o) const noexcept { return a == o.a && b == o.b && c == o.c; }
};

struct TriKeyHash {
    size_t operator()(const TriKey& k) const noexcept
    {
        uint64_t h = splitmix64(static_cast<uint64_t>(k.a));
        h = splitmix64(h ^ (static_cast<uint64_t>(k.b) * 0x9e3779b97f4a7c15ULL));
        return static_cast<size_t>(splitmix64(h ^ (static_cast<uint64_t>(k.c) * 0xbf58476d1ce4e5b9ULL)));
    }
};

class Dsu {
public:
    explicit Dsu(size_t n) : m_p(n), m_sz(n, 1U)
    {
        for (size_t i = 0; i < n; ++i) m_p[i] = static_cast<uint32_t>(i);
    }
    uint32_t find(uint32_t x) noexcept
    {
        while (m_p[x] != x) { m_p[x] = m_p[m_p[x]]; x = m_p[x]; }
        return x;
    }
    void unite(uint32_t a, uint32_t b) noexcept
    {
        a = find(a); b = find(b);
        if (a == b) return;
        if (m_sz[a] < m_sz[b]) std::swap(a, b);
        m_p[b] = a;
        m_sz[a] += m_sz[b];
    }
    uint32_t size(uint32_t r) const noexcept { return m_sz[r]; }
    uint32_t parent(uint32_t i) const noexcept { return m_p[i]; }
private:
    std::vector<uint32_t> m_p, m_sz;
};

struct TriNormal {
    Eigen::Vector3d n = Eigen::Vector3d::Zero();
    double area = 0.0;
};

TriNormal computeTriNormal(const std::vector<Eigen::Vector3d>& V, const std::array<int, 3>& t)
{
    const Eigen::Vector3d c = (V[static_cast<size_t>(t[1])] - V[static_cast<size_t>(t[0])])
        .cross(V[static_cast<size_t>(t[2])] - V[static_cast<size_t>(t[0])]);
    const double len = c.norm();
    if (len <= 1e-12) return {};
    return {c / len, 0.5 * len};
}

} // namespace

std::shared_ptr<const Scan::ImmutableRawMesh> CleanTriMesh::toImmutableRawMesh() const
{
    if (empty()) return nullptr;
    std::vector<float> verts;
    std::vector<float> normals;
    verts.reserve(triangles.size() * 9ULL);
    normals.reserve(triangles.size() * 3ULL);
    for (const auto& t : triangles) {
        const auto tn = computeTriNormal(vertices, t);
        if (tn.area <= 1e-12) continue;
        for (int k = 0; k < 3; ++k) {
            const auto& p = vertices[static_cast<size_t>(t[static_cast<size_t>(k)])];
            verts.push_back(static_cast<float>(p.x()));
            verts.push_back(static_cast<float>(p.y()));
            verts.push_back(static_cast<float>(p.z()));
        }
        normals.push_back(static_cast<float>(tn.n.x()));
        normals.push_back(static_cast<float>(tn.n.y()));
        normals.push_back(static_cast<float>(tn.n.z()));
    }
    return Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
}

RoiCleanResult ScanRoiMeshCleaner::cropAndClean(const Scan::ImmutableRawMesh& raw,
                                                const Scan::ScanBvh& bvh,
                                                const Scan::BoundingBox3f& roiBox,
                                                const RoiCleanOptions& opts)
{
    RoiCleanResult res;
    if (raw.empty() || bvh.empty() || !roiBox.valid) {
        res.errorMessage = "Empty raw mesh, empty BVH, or invalid ROI box.";
        return res;
    }

    std::vector<uint32_t> roiTris;
    bvh.queryBox(roiBox, roiTris);
    if (roiTris.empty()) {
        res.errorMessage = "ROI crop box selected zero triangles.";
        return res;
    }

    const float* vdata = raw.vertexData();
    std::vector<float> soup;
    soup.reserve(roiTris.size() * 9ULL);
    for (uint32_t ti : roiTris) {
        const float* vp = vdata + static_cast<size_t>(ti) * 9ULL;
        const float cx = (vp[0] + vp[3] + vp[6]) / 3.0f;
        const float cy = (vp[1] + vp[4] + vp[7]) / 3.0f;
        const float cz = (vp[2] + vp[5] + vp[8]) / 3.0f;
        if (cx < roiBox.min[0] || cx > roiBox.max[0] ||
            cy < roiBox.min[1] || cy > roiBox.max[1] ||
            cz < roiBox.min[2] || cz > roiBox.max[2]) {
            continue;
        }
        soup.insert(soup.end(), vp, vp + 9);
    }
    return cleanTriangleSoup(soup, opts);
}

RoiCleanResult ScanRoiMeshCleaner::cleanTriangleSoup(const std::vector<float>& triVerts9,
                                                     const RoiCleanOptions& opts)
{
    const auto t0 = std::chrono::steady_clock::now();
    RoiCleanResult res;
    if (triVerts9.size() < 9ULL || (triVerts9.size() % 9ULL) != 0ULL) {
        res.errorMessage = "Input triangle soup is empty or not a multiple of 9 floats.";
        return res;
    }

    const size_t nRawTris = triVerts9.size() / 9ULL;
    res.rawTriangleCount = nRawTris;

    const double invTol = 1.0 / std::max(opts.weldTolMm, 1e-6);
    std::unordered_map<QuantKey, int, QuantKeyHash> weldMap;
    weldMap.reserve(nRawTris);
    std::vector<Eigen::Vector3d> V;
    V.reserve(nRawTris / 2ULL + 16ULL);
    std::vector<std::array<int, 3>> T;
    T.reserve(nRawTris);
    std::unordered_set<TriKey, TriKeyHash> seenTris;
    seenTris.reserve(nRawTris);

    auto getWelded = [&](float fx, float fy, float fz) -> int {
        const QuantKey q{
            static_cast<int64_t>(std::llround(static_cast<double>(fx) * invTol)),
            static_cast<int64_t>(std::llround(static_cast<double>(fy) * invTol)),
            static_cast<int64_t>(std::llround(static_cast<double>(fz) * invTol))
        };
        const auto it = weldMap.find(q);
        if (it != weldMap.end()) return it->second;
        const int id = static_cast<int>(V.size());
        V.emplace_back(static_cast<double>(fx), static_cast<double>(fy), static_cast<double>(fz));
        weldMap.emplace(q, id);
        return id;
    };

    for (size_t i = 0; i < nRawTris; ++i) {
        const float* p = triVerts9.data() + i * 9ULL;
        bool finite = true;
        for (int m = 0; m < 9; ++m) if (!std::isfinite(p[m])) finite = false;
        if (!finite) { res.degenerateTrianglesDropped++; continue; }

        const int v0 = getWelded(p[0], p[1], p[2]);
        const int v1 = getWelded(p[3], p[4], p[5]);
        const int v2 = getWelded(p[6], p[7], p[8]);
        if (v0 == v1 || v1 == v2 || v2 == v0) { res.degenerateTrianglesDropped++; continue; }
        if (computeTriNormal(V, {v0, v1, v2}).area <= 1e-10) { res.degenerateTrianglesDropped++; continue; }

        int s[3] = {v0, v1, v2};
        std::sort(s, s + 3);
        if (!seenTris.insert({s[0], s[1], s[2]}).second) { res.degenerateTrianglesDropped++; continue; }
        T.push_back({v0, v1, v2});
    }
    if (T.empty()) {
        res.errorMessage = "All triangles were degenerate after welding.";
        return res;
    }

    if (opts.dropNonManifoldTriangles) {
        std::vector<std::pair<uint64_t, uint32_t>> edgeList;
        edgeList.reserve(T.size() * 3ULL);
        for (uint32_t ti = 0; ti < static_cast<uint32_t>(T.size()); ++ti) {
            edgeList.emplace_back(SubDCage::makeEdgeKey(T[ti][0], T[ti][1]), ti);
            edgeList.emplace_back(SubDCage::makeEdgeKey(T[ti][1], T[ti][2]), ti);
            edgeList.emplace_back(SubDCage::makeEdgeKey(T[ti][2], T[ti][0]), ti);
        }
        std::sort(edgeList.begin(), edgeList.end());
        std::vector<uint8_t> keepTri(T.size(), 1);
        for (size_t i = 0; i < edgeList.size(); ) {
            size_t j = i + 1;
            while (j < edgeList.size() && edgeList[j].first == edgeList[i].first) ++j;
            if (j - i > 2ULL) {
                for (size_t k = i + 2; k < j; ++k) keepTri[edgeList[k].second] = 0;
            }
            i = j;
        }
        std::vector<std::array<int, 3>> manifoldT;
        manifoldT.reserve(T.size());
        for (size_t ti = 0; ti < T.size(); ++ti) {
            if (keepTri[ti]) manifoldT.push_back(T[ti]);
        }
        T.swap(manifoldT);
    }

    // Edge-connected component isolation AFTER CROP (DSU on shared edges, flat sorted array -> 0 node mallocs!)
    {
        Dsu dsu(T.size());
        std::vector<std::pair<uint64_t, uint32_t>> edgeList;
        edgeList.reserve(T.size() * 3ULL);
        for (uint32_t ti = 0; ti < static_cast<uint32_t>(T.size()); ++ti) {
            for (int k = 0; k < 3; ++k) {
                edgeList.emplace_back(SubDCage::makeEdgeKey(T[ti][static_cast<size_t>(k)],
                                                            T[ti][static_cast<size_t>((k + 1) % 3)]), ti);
            }
        }
        std::sort(edgeList.begin(), edgeList.end());
        for (size_t i = 1; i < edgeList.size(); ++i) {
            if (edgeList[i].first == edgeList[i - 1].first) {
                dsu.unite(edgeList[i].second, edgeList[i - 1].second);
            }
        }
        uint32_t bestRoot = 0, bestSize = 0;
        double bestSeedDist2 = std::numeric_limits<double>::infinity();
        size_t compCount = 0;
        for (uint32_t ti = 0; ti < static_cast<uint32_t>(T.size()); ++ti) {
            if (dsu.parent(ti) == ti) {
                compCount++;
                if (!opts.useSeedPoint && dsu.size(ti) > bestSize) {
                    bestSize = dsu.size(ti);
                    bestRoot = ti;
                }
            }
            if (opts.useSeedPoint) {
                const Eigen::Vector3d c = (V[static_cast<size_t>(T[ti][0])] +
                                           V[static_cast<size_t>(T[ti][1])] +
                                           V[static_cast<size_t>(T[ti][2])]) / 3.0;
                const double d2 = (c - opts.seedPoint).squaredNorm();
                if (d2 < bestSeedDist2) { bestSeedDist2 = d2; bestRoot = dsu.find(ti); }
            }
        }
        res.componentCount = compCount;
        if (opts.isolateLargestComponent || opts.useSeedPoint) {
            std::vector<std::array<int, 3>> kept;
            kept.reserve(dsu.size(bestRoot));
            for (uint32_t ti = 0; ti < static_cast<uint32_t>(T.size()); ++ti) {
                if (dsu.find(ti) == bestRoot) kept.push_back(T[ti]);
            }
            T.swap(kept);
        }
        res.keptComponentTriangles = T.size();
    }

    Detail::compactTriMeshVertices(V, T);
    if (opts.splitPinchVertices) {
        res.pinchVerticesSplit = Detail::splitPinchVerticesInPlace(V, T);
    }

    if (opts.fillPinholes && opts.maxPinholeBoundaryEdges >= 3) {
        size_t bdyCnt = 0;
        const auto loops = Detail::extractDirectedBoundaryLoops(V, T, bdyCnt);
        if (loops.size() > 1ULL) {
            size_t outerIdx = 0;
            for (size_t i = 1; i < loops.size(); ++i) {
                if (loops[i].perimeterMm > loops[outerIdx].perimeterMm) outerIdx = i;
            }
            for (size_t i = 0; i < loops.size(); ++i) {
                if (i == outerIdx) continue;
                const auto& lv = loops[i].orderedVerts;
                if (static_cast<int>(lv.size()) > opts.maxPinholeBoundaryEdges) continue;
                std::unordered_set<int> uniqLoop(lv.begin(), lv.end());
                if (uniqLoop.size() != lv.size()) continue;
                if (lv.size() == 3ULL) {
                    if (computeTriNormal(V, {lv[0], lv[1], lv[2]}).area > 1e-10) {
                        T.push_back({lv[0], lv[1], lv[2]});
                        res.pinholesFilled++;
                        res.pinholeFillTrianglesAdded++;
                    }
                } else {
                    Eigen::Vector3d c = Eigen::Vector3d::Zero();
                    for (int vi : lv) c += V[static_cast<size_t>(vi)];
                    c /= static_cast<double>(lv.size());
                    const int cid = static_cast<int>(V.size());
                    V.push_back(c);
                    for (size_t k = 0; k < lv.size(); ++k) T.push_back({cid, lv[k], lv[(k + 1) % lv.size()]});
                    res.pinholesFilled++;
                    res.pinholeFillTrianglesAdded += lv.size();
                }
            }
        }
    }

    if (opts.smoothBoundaryIterations > 0 && opts.smoothBoundaryLambda > 0.0) {
        size_t bdyCnt = 0;
        const auto loops = Detail::extractDirectedBoundaryLoops(V, T, bdyCnt);
        if (!loops.empty()) {
            size_t outerIdx = 0;
            for (size_t i = 1; i < loops.size(); ++i) {
                if (loops[i].perimeterMm > loops[outerIdx].perimeterMm) outerIdx = i;
            }
            const auto& lv = loops[outerIdx].orderedVerts;
            const size_t L = lv.size();
            const double lam = std::clamp(opts.smoothBoundaryLambda, 0.0, 0.5);
            for (int it = 0; it < opts.smoothBoundaryIterations; ++it) {
                std::vector<Eigen::Vector3d> nextPos(L);
                for (size_t k = 0; k < L; ++k) {
                    const auto& pPrev = V[static_cast<size_t>(lv[(k + L - 1) % L])];
                    const auto& pCurr = V[static_cast<size_t>(lv[k])];
                    const auto& pNext = V[static_cast<size_t>(lv[(k + 1) % L])];
                    const Eigen::Vector3d e1 = pPrev - pCurr, e2 = pNext - pCurr;
                    const double l1 = e1.norm(), l2 = e2.norm();
                    if (l1 > 1e-9 && l2 > 1e-9 && (e1.dot(e2) / (l1 * l2)) < std::cos(125.0 / kRadToDeg)) {
                        nextPos[k] = (1.0 - lam) * pCurr + lam * 0.5 * (pPrev + pNext);
                    } else {
                        nextPos[k] = pCurr;
                    }
                }
                for (size_t k = 0; k < L; ++k) V[static_cast<size_t>(lv[k])] = nextPos[k];
            }
        }
    }

    Detail::compactTriMeshVertices(V, T);

    std::vector<std::pair<uint64_t, int>> finalEdges;
    finalEdges.reserve(T.size() * 3ULL);
    std::vector<Eigen::Vector3d> triNormals(T.size());
    for (int ti = 0; ti < static_cast<int>(T.size()); ++ti) {
        triNormals[static_cast<size_t>(ti)] = computeTriNormal(V, T[static_cast<size_t>(ti)]).n;
        for (int k = 0; k < 3; ++k) {
            finalEdges.emplace_back(SubDCage::makeEdgeKey(T[static_cast<size_t>(ti)][static_cast<size_t>(k)],
                                                          T[static_cast<size_t>(ti)][static_cast<size_t>((k + 1) % 3)]), ti);
        }
    }
    std::sort(finalEdges.begin(), finalEdges.end());
    for (size_t i = 0; i < finalEdges.size(); ) {
        size_t j = i + 1;
        while (j < finalEdges.size() && finalEdges[j].first == finalEdges[i].first) ++j;
        const size_t cnt = j - i;
        if (cnt > 2ULL) {
            res.nonManifoldEdgesAfter++;
        } else if (cnt == 2ULL) {
            const double d = std::clamp(triNormals[static_cast<size_t>(finalEdges[i].second)]
                                            .dot(triNormals[static_cast<size_t>(finalEdges[i + 1].second)]), -1.0, 1.0);
            if (std::acos(d) * kRadToDeg >= opts.sharpCreaseAngleDeg) res.sharpFeatureEdgeCount++;
        }
        i = j;
    }

    res.pinchVerticesAfter = Detail::countPinchVertices(V.size(), T);
    const auto finalLoops = Detail::extractDirectedBoundaryLoops(V, T, res.boundaryEdgeCount);
    res.boundaryLoopCount = finalLoops.size();
    if (finalLoops.size() > 1ULL) {
        size_t outerIdx = 0;
        for (size_t i = 1; i < finalLoops.size(); ++i) {
            if (finalLoops[i].perimeterMm > finalLoops[outerIdx].perimeterMm) outerIdx = i;
        }
        for (size_t i = 0; i < finalLoops.size(); ++i) {
            if (i == outerIdx) continue;
            const auto& lv = finalLoops[i].orderedVerts;
            for (size_t k = 0; k < lv.size(); ++k) {
                const auto& p0 = V[static_cast<size_t>(lv[k])];
                const auto& p1 = V[static_cast<size_t>(lv[(k + 1) % lv.size()])];
                res.mesh.interiorHoleRimPoints.push_back(p0);
                res.mesh.interiorHoleRimPoints.push_back(0.5 * (p0 + p1));
            }
        }
    }

    res.mesh.vertices = std::move(V);
    res.mesh.triangles = std::move(T);
    res.ok = !res.mesh.empty() && res.nonManifoldEdgesAfter == 0;
    res.cleanTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::SubDCore
