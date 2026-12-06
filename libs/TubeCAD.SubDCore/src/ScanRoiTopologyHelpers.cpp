// libs/TubeCAD.SubDCore/src/ScanRoiTopologyHelpers.cpp
// Private Layer 1 topology helpers for ScanRoiMeshCleaner.

#include "ScanRoiTopologyHelpers.h"

#include <TubeCAD/SubDCore/SubDCage.h>

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace TubeCAD::SubDCore::Detail {

size_t splitPinchVerticesInPlace(std::vector<Eigen::Vector3d>& V,
                                 std::vector<std::array<int, 3>>& T)
{
    std::vector<std::vector<int>> vertTris(V.size());
    for (int ti = 0; ti < static_cast<int>(T.size()); ++ti) {
        for (int k = 0; k < 3; ++k) {
            vertTris[static_cast<size_t>(T[static_cast<size_t>(ti)][static_cast<size_t>(k)])].push_back(ti);
        }
    }

    size_t splitCount = 0;
    const size_t origVertCount = V.size();
    for (size_t vi = 0; vi < origVertCount; ++vi) {
        const auto& incident = vertTris[vi];
        if (incident.size() <= 1ULL) continue;

        const size_t kN = incident.size();
        std::vector<std::pair<int, int>> otherVerts(kN);
        for (size_t i = 0; i < kN; ++i) {
            const auto& tri = T[static_cast<size_t>(incident[i])];
            int a = -1, b = -1;
            for (int m = 0; m < 3; ++m) {
                if (tri[static_cast<size_t>(m)] != static_cast<int>(vi)) {
                    if (a < 0) a = tri[static_cast<size_t>(m)];
                    else b = tri[static_cast<size_t>(m)];
                }
            }
            otherVerts[i] = {a, b};
        }

        std::vector<int> fanId(kN, -1);
        int numFans = 0;
        for (size_t i = 0; i < kN; ++i) {
            if (fanId[i] >= 0) continue;
            std::vector<size_t> stack = {i};
            fanId[i] = numFans;
            while (!stack.empty()) {
                const size_t cur = stack.back();
                stack.pop_back();
                const int ca = otherVerts[cur].first;
                const int cb = otherVerts[cur].second;
                for (size_t j = 0; j < kN; ++j) {
                    if (fanId[j] >= 0) continue;
                    const int oa = otherVerts[j].first;
                    const int ob = otherVerts[j].second;
                    if (ca == oa || ca == ob || cb == oa || cb == ob) {
                        fanId[j] = numFans;
                        stack.push_back(j);
                    }
                }
            }
            numFans++;
        }

        if (numFans <= 1) continue;
        splitCount++;
        for (int f = 1; f < numFans; ++f) {
            const int newVi = static_cast<int>(V.size());
            V.push_back(V[vi]);
            for (size_t i = 0; i < kN; ++i) {
                if (fanId[i] != f) continue;
                auto& tri = T[static_cast<size_t>(incident[i])];
                for (int m = 0; m < 3; ++m) {
                    if (tri[static_cast<size_t>(m)] == static_cast<int>(vi)) {
                        tri[static_cast<size_t>(m)] = newVi;
                    }
                }
            }
        }
    }
    return splitCount;
}

size_t countPinchVertices(size_t nV, const std::vector<std::array<int, 3>>& T)
{
    std::vector<std::vector<int>> vt(nV);
    for (int ti = 0; ti < static_cast<int>(T.size()); ++ti) {
        for (int k = 0; k < 3; ++k) {
            vt[static_cast<size_t>(T[static_cast<size_t>(ti)][static_cast<size_t>(k)])].push_back(ti);
        }
    }
    size_t pinch = 0;
    for (size_t vi = 0; vi < nV; ++vi) {
        const auto& inc = vt[vi];
        if (inc.size() <= 1ULL) continue;
        std::vector<bool> vis(inc.size(), false);
        std::vector<size_t> st = {0};
        vis[0] = true;
        size_t reached = 1;
        while (!st.empty()) {
            const size_t c = st.back(); st.pop_back();
            const auto& tc = T[static_cast<size_t>(inc[c])];
            for (size_t j = 0; j < inc.size(); ++j) {
                if (vis[j]) continue;
                const auto& tj = T[static_cast<size_t>(inc[j])];
                int shared = 0;
                for (int a : tc) for (int b : tj) if (a == b) shared++;
                if (shared >= 2) { vis[j] = true; st.push_back(j); reached++; }
            }
        }
        if (reached < inc.size()) pinch++;
    }
    return pinch;
}

std::vector<BoundaryLoopInfo> extractDirectedBoundaryLoops(
    const std::vector<Eigen::Vector3d>& V,
    const std::vector<std::array<int, 3>>& T,
    size_t& outBoundaryEdgeCount)
{
    outBoundaryEdgeCount = 0;
    struct DirEdgeRec { uint64_t key; int a; int b; };
    std::vector<DirEdgeRec> edges;
    edges.reserve(T.size() * 3ULL);
    for (const auto& t : T) {
        for (int k = 0; k < 3; ++k) {
            const int a = t[static_cast<size_t>(k)];
            const int b = t[static_cast<size_t>((k + 1) % 3)];
            edges.push_back({SubDCage::makeEdgeKey(a, b), a, b});
        }
    }
    std::sort(edges.begin(), edges.end(), [](const DirEdgeRec& x, const DirEdgeRec& y) { return x.key < y.key; });

    std::unordered_map<int, std::vector<int>> nextMap;
    for (size_t i = 0; i < edges.size(); ) {
        size_t j = i + 1;
        while (j < edges.size() && edges[j].key == edges[i].key) ++j;
        if (j - i == 1ULL) {
            nextMap[edges[i].b].push_back(edges[i].a);
            outBoundaryEdgeCount++;
        }
        i = j;
    }

    std::unordered_set<uint64_t> usedDirEdge;
    std::vector<BoundaryLoopInfo> loops;
    for (const auto& kv : nextMap) {
        const int startV = kv.first;
        for (int firstNext : kv.second) {
            const uint64_t dir0 = (static_cast<uint64_t>(static_cast<uint32_t>(startV)) << 32ULL) |
                                  static_cast<uint32_t>(firstNext);
            if (usedDirEdge.count(dir0)) continue;

            BoundaryLoopInfo loop;
            int cur = startV;
            int nxt = firstNext;
            bool closed = false;
            while (true) {
                const uint64_t dk = (static_cast<uint64_t>(static_cast<uint32_t>(cur)) << 32ULL) |
                                    static_cast<uint32_t>(nxt);
                if (!usedDirEdge.insert(dk).second) break;
                loop.orderedVerts.push_back(cur);
                loop.perimeterMm += (V[static_cast<size_t>(nxt)] - V[static_cast<size_t>(cur)]).norm();
                cur = nxt;
                if (cur == startV) { closed = true; break; }
                const auto it = nextMap.find(cur);
                if (it == nextMap.end()) break;
                int picked = -1;
                for (int cand : it->second) {
                    const uint64_t cdk = (static_cast<uint64_t>(static_cast<uint32_t>(cur)) << 32ULL) |
                                         static_cast<uint32_t>(cand);
                    if (!usedDirEdge.count(cdk)) { picked = cand; break; }
                }
                if (picked < 0) break;
                nxt = picked;
            }
            if (closed && loop.orderedVerts.size() >= 3ULL) {
                loops.push_back(std::move(loop));
            }
        }
    }
    return loops;
}

void compactTriMeshVertices(std::vector<Eigen::Vector3d>& V,
                            std::vector<std::array<int, 3>>& T)
{
    std::vector<int> remap(V.size(), -1);
    std::vector<Eigen::Vector3d> compactV;
    compactV.reserve(V.size());
    for (auto& tri : T) {
        for (int k = 0; k < 3; ++k) {
            const int old = tri[static_cast<size_t>(k)];
            if (remap[static_cast<size_t>(old)] < 0) {
                remap[static_cast<size_t>(old)] = static_cast<int>(compactV.size());
                compactV.push_back(V[static_cast<size_t>(old)]);
            }
            tri[static_cast<size_t>(k)] = remap[static_cast<size_t>(old)];
        }
    }
    V.swap(compactV);
}

} // namespace TubeCAD::SubDCore::Detail
