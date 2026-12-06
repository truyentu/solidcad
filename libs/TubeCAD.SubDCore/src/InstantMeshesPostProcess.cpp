// libs/TubeCAD.SubDCore/src/InstantMeshesPostProcess.cpp
// Private Layer 1 topology post-processing for extracted quad meshes (manifold, winding, pinches, doublets, holes).

#include "InstantMeshesPostProcess.h"

#include <TubeCAD/SubDCore/SubDCage.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>

namespace TubeCAD::SubDCore::Detail {

Eigen::Vector3d computePolyNormal(const std::vector<Eigen::Vector3d>& verts,
                                  const std::vector<int>& face)
{
    if (face.size() < 3ULL) return Eigen::Vector3d::Zero();
    Eigen::Vector3d n = Eigen::Vector3d::Zero();
    const auto& p0 = verts[static_cast<size_t>(face[0])];
    for (size_t k = 1; k + 1 < face.size(); ++k) {
        n += (verts[static_cast<size_t>(face[k])] - p0)
                 .cross(verts[static_cast<size_t>(face[k + 1])] - p0);
    }
    const double len = n.norm();
    if (len > 1e-12) return n / len;
    return Eigen::Vector3d::Zero();
}

void isolateLargestManifoldAndCompact(std::vector<Eigen::Vector3d>& verts,
                                      std::vector<std::vector<int>>& faces,
                                      std::vector<int>& outOrigVertIds)
{
    if (faces.empty()) return;

    std::unordered_map<uint64_t, int> edgeUse;
    std::vector<std::vector<int>> manifoldFaces;
    manifoldFaces.reserve(faces.size());
    for (const auto& f : faces) {
        bool ok = true;
        for (size_t k = 0; k < f.size(); ++k) {
            if (edgeUse[SubDCage::makeEdgeKey(f[k], f[(k + 1) % f.size()])] >= 2) {
                ok = false;
                break;
            }
        }
        if (!ok) continue;
        for (size_t k = 0; k < f.size(); ++k) {
            edgeUse[SubDCage::makeEdgeKey(f[k], f[(k + 1) % f.size()])]++;
        }
        manifoldFaces.push_back(f);
    }
    faces.swap(manifoldFaces);
    if (faces.empty()) return;

    const size_t nF = faces.size();
    std::unordered_map<uint64_t, std::vector<int>> edgeToFaces;
    for (int fi = 0; fi < static_cast<int>(nF); ++fi) {
        const auto& f = faces[static_cast<size_t>(fi)];
        for (size_t k = 0; k < f.size(); ++k) {
            edgeToFaces[SubDCage::makeEdgeKey(f[k], f[(k + 1) % f.size()])].push_back(fi);
        }
    }

    std::vector<bool> vis(nF, false);
    std::vector<int> bestComp;
    for (int fi = 0; fi < static_cast<int>(nF); ++fi) {
        if (vis[static_cast<size_t>(fi)]) continue;
        std::vector<int> comp = {fi};
        vis[static_cast<size_t>(fi)] = true;
        for (size_t q = 0; q < comp.size(); ++q) {
            const auto& cf = faces[static_cast<size_t>(comp[q])];
            for (size_t k = 0; k < cf.size(); ++k) {
                for (int nb : edgeToFaces[SubDCage::makeEdgeKey(cf[k], cf[(k + 1) % cf.size()])]) {
                    if (!vis[static_cast<size_t>(nb)]) {
                        vis[static_cast<size_t>(nb)] = true;
                        comp.push_back(nb);
                    }
                }
            }
        }
        if (comp.size() > bestComp.size()) bestComp.swap(comp);
    }

    std::vector<std::vector<int>> keptFaces;
    keptFaces.reserve(bestComp.size());
    for (int idx : bestComp) keptFaces.push_back(std::move(faces[static_cast<size_t>(idx)]));
    faces.swap(keptFaces);

    std::vector<int> remap(verts.size(), -1);
    std::vector<Eigen::Vector3d> newVerts;
    outOrigVertIds.clear();
    for (auto& f : faces) {
        for (int& vi : f) {
            if (remap[static_cast<size_t>(vi)] < 0) {
                remap[static_cast<size_t>(vi)] = static_cast<int>(newVerts.size());
                newVerts.push_back(verts[static_cast<size_t>(vi)]);
                outOrigVertIds.push_back(vi);
            }
            vi = remap[static_cast<size_t>(vi)];
        }
    }
    verts.swap(newVerts);
}

void orientSplitPinchesAndCollapseDoublets(std::vector<Eigen::Vector3d>& verts,
                                           std::vector<std::vector<int>>& faces,
                                           std::vector<int>& origVertIds)
{
    if (faces.empty()) return;

    // 1. Propagate consistent CCW winding across shared edges via BFS
    const size_t nF = faces.size();
    std::unordered_map<uint64_t, std::vector<int>> edgeToFaces;
    edgeToFaces.reserve(nF * 4ULL);
    for (int fi = 0; fi < static_cast<int>(nF); ++fi) {
        const auto& f = faces[static_cast<size_t>(fi)];
        for (size_t k = 0; k < f.size(); ++k) {
            edgeToFaces[SubDCage::makeEdgeKey(f[k], f[(k + 1) % f.size()])].push_back(fi);
        }
    }
    auto hasDirectedEdge = [](const std::vector<int>& f, int a, int b) {
        for (size_t k = 0; k < f.size(); ++k) {
            if (f[k] == a && f[(k + 1) % f.size()] == b) return true;
        }
        return false;
    };
    std::vector<bool> vis(nF, false);
    for (int seed = 0; seed < static_cast<int>(nF); ++seed) {
        if (vis[static_cast<size_t>(seed)]) continue;
        std::vector<int> q = {seed};
        vis[static_cast<size_t>(seed)] = true;
        for (size_t qi = 0; qi < q.size(); ++qi) {
            const int cur = q[qi];
            const auto curCopy = faces[static_cast<size_t>(cur)];
            for (size_t k = 0; k < curCopy.size(); ++k) {
                const int a = curCopy[k];
                const int b = curCopy[(k + 1) % curCopy.size()];
                for (int nb : edgeToFaces[SubDCage::makeEdgeKey(a, b)]) {
                    if (nb == cur || vis[static_cast<size_t>(nb)]) continue;
                    if (hasDirectedEdge(faces[static_cast<size_t>(nb)], a, b)) {
                        std::reverse(faces[static_cast<size_t>(nb)].begin(),
                                     faces[static_cast<size_t>(nb)].end());
                    }
                    vis[static_cast<size_t>(nb)] = true;
                    q.push_back(nb);
                }
            }
        }
    }

    // 2. Split non-manifold pinch vertices (> 1 edge-connected face fan) with small tangent separation
    for (int pass = 0; pass < 4; ++pass) {
        std::vector<std::vector<int>> vFaces(verts.size());
        for (int fi = 0; fi < static_cast<int>(faces.size()); ++fi) {
            for (int vi : faces[static_cast<size_t>(fi)]) {
                vFaces[static_cast<size_t>(vi)].push_back(fi);
            }
        }
        bool anySplit = false;
        const size_t origN = verts.size();
        for (size_t vi = 0; vi < origN; ++vi) {
            const auto& inc = vFaces[vi];
            if (inc.size() <= 1ULL) continue;
            auto shareEdgeAtV = [&](int fA, int fB) {
                const auto& a = faces[static_cast<size_t>(fA)];
                const auto& b = faces[static_cast<size_t>(fB)];
                int nA[2] = {-1, -1}, nB[2] = {-1, -1};
                for (size_t k = 0; k < a.size(); ++k) {
                    if (a[k] == static_cast<int>(vi)) {
                        nA[0] = a[(k + a.size() - 1) % a.size()];
                        nA[1] = a[(k + 1) % a.size()];
                        break;
                    }
                }
                for (size_t k = 0; k < b.size(); ++k) {
                    if (b[k] == static_cast<int>(vi)) {
                        nB[0] = b[(k + b.size() - 1) % b.size()];
                        nB[1] = b[(k + 1) % b.size()];
                        break;
                    }
                }
                return (nA[0] >= 0 && (nA[0] == nB[0] || nA[0] == nB[1])) ||
                       (nA[1] >= 0 && (nA[1] == nB[0] || nA[1] == nB[1]));
            };

            std::vector<std::vector<int>> fans;
            std::vector<bool> used(inc.size(), false);
            for (size_t s = 0; s < inc.size(); ++s) {
                if (used[s]) continue;
                std::vector<int> fan;
                std::vector<size_t> st = {s};
                used[s] = true;
                while (!st.empty()) {
                    const size_t cIdx = st.back();
                    st.pop_back();
                    fan.push_back(inc[cIdx]);
                    for (size_t j = 0; j < inc.size(); ++j) {
                        if (!used[j] && shareEdgeAtV(inc[cIdx], inc[j])) {
                            used[j] = true;
                            st.push_back(j);
                        }
                    }
                }
                fans.push_back(std::move(fan));
            }
            if (fans.size() <= 1ULL) continue;

            anySplit = true;
            const Eigen::Vector3d pOrig = verts[vi];
            const int origId = (vi < origVertIds.size()) ? origVertIds[vi] : -1;
            auto shiftTowardFan = [&](const std::vector<int>& fan) -> Eigen::Vector3d {
                Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
                for (int fi : fan) {
                    Eigen::Vector3d fc = Eigen::Vector3d::Zero();
                    for (int u : faces[static_cast<size_t>(fi)]) fc += verts[static_cast<size_t>(u)];
                    fc /= static_cast<double>(faces[static_cast<size_t>(fi)].size());
                    centroid += fc;
                }
                centroid /= static_cast<double>(fan.size());
                const Eigen::Vector3d dir = centroid - pOrig;
                const double dist = dir.norm();
                if (dist <= 1e-9) return pOrig;
                const double step = std::min(0.25 * dist, std::clamp(0.08 * dist, 0.4, 1.5));
                return pOrig + (step / dist) * dir;
            };

            verts[vi] = shiftTowardFan(fans[0]);
            for (size_t fk = 1; fk < fans.size(); ++fk) {
                const int newV = static_cast<int>(verts.size());
                verts.push_back(shiftTowardFan(fans[fk]));
                origVertIds.push_back(origId);
                for (int fi : fans[fk]) {
                    for (int& u : faces[static_cast<size_t>(fi)]) {
                        if (u == static_cast<int>(vi)) u = newV;
                    }
                }
            }
        }
        if (!anySplit) break;
    }

    // 3. Collapse interior valence-2 quad doublets ([a, v, b, c] + [b, v, a, d] -> [a, d, b, c])
    for (int pass = 0; pass < 8; ++pass) {
        std::vector<std::vector<int>> vFaces(verts.size());
        std::unordered_map<uint64_t, int> eCnt;
        for (int fi = 0; fi < static_cast<int>(faces.size()); ++fi) {
            const auto& f = faces[static_cast<size_t>(fi)];
            for (size_t k = 0; k < f.size(); ++k) {
                vFaces[static_cast<size_t>(f[k])].push_back(fi);
                eCnt[SubDCage::makeEdgeKey(f[k], f[(k + 1) % f.size()])]++;
            }
        }
        std::vector<bool> bdyV(verts.size(), false);
        for (const auto& kv : eCnt) {
            if (kv.second == 1) {
                const auto pr = SubDCage::unpackEdgeKey(kv.first);
                bdyV[static_cast<size_t>(pr.first)] = true;
                bdyV[static_cast<size_t>(pr.second)] = true;
            }
        }

        std::vector<bool> faceRemoved(faces.size(), false);
        std::vector<bool> faceTouched(faces.size(), false);
        bool anyMerged = false;
        for (size_t vi = 0; vi < verts.size(); ++vi) {
            if (bdyV[vi] || vFaces[vi].size() != 2ULL) continue;
            const int f0Idx = vFaces[vi][0];
            const int f1Idx = vFaces[vi][1];
            if (faceTouched[static_cast<size_t>(f0Idx)] || faceTouched[static_cast<size_t>(f1Idx)]) continue;
            const auto& f0 = faces[static_cast<size_t>(f0Idx)];
            const auto& f1 = faces[static_cast<size_t>(f1Idx)];
            if (f0.size() != 4ULL || f1.size() != 4ULL) continue;

            int p0 = -1, p1 = -1;
            for (int k = 0; k < 4; ++k) {
                if (f0[static_cast<size_t>(k)] == static_cast<int>(vi)) p0 = k;
                if (f1[static_cast<size_t>(k)] == static_cast<int>(vi)) p1 = k;
            }
            if (p0 < 0 || p1 < 0) continue;
            const int a = f0[static_cast<size_t>((p0 + 3) % 4)];
            const int b = f0[static_cast<size_t>((p0 + 1) % 4)];
            const int c = f0[static_cast<size_t>((p0 + 2) % 4)];
            const int b1 = f1[static_cast<size_t>((p1 + 3) % 4)];
            const int a1 = f1[static_cast<size_t>((p1 + 1) % 4)];
            const int d = f1[static_cast<size_t>((p1 + 2) % 4)];
            if (b1 != b || a1 != a || c == d || c == a || c == b || d == a || d == b) continue;

            faces[static_cast<size_t>(f0Idx)] = {a, d, b, c};
            faceRemoved[static_cast<size_t>(f1Idx)] = true;
            faceTouched[static_cast<size_t>(f0Idx)] = true;
            faceTouched[static_cast<size_t>(f1Idx)] = true;
            anyMerged = true;
        }
        if (!anyMerged) break;

        std::vector<std::vector<int>> kept;
        kept.reserve(faces.size());
        for (size_t fi = 0; fi < faces.size(); ++fi) {
            if (!faceRemoved[fi]) kept.push_back(std::move(faces[fi]));
        }
        faces.swap(kept);

        std::vector<int> remap(verts.size(), -1);
        std::vector<Eigen::Vector3d> newV;
        std::vector<int> newOrig;
        for (auto& f : faces) {
            for (int& u : f) {
                if (remap[static_cast<size_t>(u)] < 0) {
                    remap[static_cast<size_t>(u)] = static_cast<int>(newV.size());
                    newV.push_back(verts[static_cast<size_t>(u)]);
                    newOrig.push_back((static_cast<size_t>(u) < origVertIds.size()) ? origVertIds[static_cast<size_t>(u)] : -1);
                }
                u = remap[static_cast<size_t>(u)];
            }
        }
        verts.swap(newV);
        origVertIds.swap(newOrig);
    }
}

int patchSmallInternalHoles(std::vector<Eigen::Vector3d>& verts,
                            std::vector<std::vector<int>>& faces,
                            std::vector<int>& origVertIds,
                            int maxHoleEdges,
                            bool pureQuad)
{
    std::unordered_map<uint64_t, int> edgeCounts;
    for (const auto& f : faces) {
        for (size_t k = 0; k < f.size(); ++k) {
            edgeCounts[SubDCage::makeEdgeKey(f[k], f[(k + 1) % f.size()])]++;
        }
    }

    std::unordered_map<int, std::vector<int>> nextMap;
    for (const auto& f : faces) {
        for (size_t k = 0; k < f.size(); ++k) {
            const int a = f[k];
            const int b = f[(k + 1) % f.size()];
            if (edgeCounts[SubDCage::makeEdgeKey(a, b)] == 1) nextMap[b].push_back(a);
        }
    }
    if (nextMap.empty()) return 0;

    struct Loop { std::vector<int> v; double perim = 0.0; };
    std::vector<Loop> loops;
    std::unordered_set<uint64_t> usedDir;
    for (const auto& kv : nextMap) {
        for (int fn : kv.second) {
            const uint64_t k0 = (static_cast<uint64_t>(static_cast<uint32_t>(kv.first)) << 32ULL) |
                                static_cast<uint32_t>(fn);
            if (usedDir.count(k0)) continue;
            Loop lp;
            int cur = kv.first, nxt = fn;
            bool closed = false;
            while (true) {
                const uint64_t dk = (static_cast<uint64_t>(static_cast<uint32_t>(cur)) << 32ULL) |
                                    static_cast<uint32_t>(nxt);
                if (!usedDir.insert(dk).second) break;
                lp.v.push_back(cur);
                lp.perim += (verts[static_cast<size_t>(nxt)] - verts[static_cast<size_t>(cur)]).norm();
                cur = nxt;
                if (cur == kv.first) { closed = true; break; }
                auto it = nextMap.find(cur);
                if (it == nextMap.end()) break;
                int picked = -1;
                for (int cand : it->second) {
                    const uint64_t cdk = (static_cast<uint64_t>(static_cast<uint32_t>(cur)) << 32ULL) |
                                         static_cast<uint32_t>(cand);
                    if (!usedDir.count(cdk)) { picked = cand; break; }
                }
                if (picked < 0) break;
                nxt = picked;
            }
            if (closed && lp.v.size() >= 3ULL) loops.push_back(std::move(lp));
        }
    }
    if (loops.size() <= 1ULL) return 0;

    size_t outerIdx = 0;
    for (size_t i = 1; i < loops.size(); ++i) {
        if (loops[i].perim > loops[outerIdx].perim) outerIdx = i;
    }

    int patched = 0;
    for (size_t i = 0; i < loops.size(); ++i) {
        if (i == outerIdx) continue;
        const auto& lv = loops[i].v;
        const int sz = static_cast<int>(lv.size());
        if (sz < 3 || sz > maxHoleEdges) continue;
        // Guard against figure-8 loops with repeated vertices
        std::unordered_set<int> uniqVerts(lv.begin(), lv.end());
        if (static_cast<int>(uniqVerts.size()) != sz) continue;
        if (sz == 4) {
            faces.push_back({lv[0], lv[1], lv[2], lv[3]});
            patched++;
        } else if (sz == 3 && !pureQuad) {
            faces.push_back({lv[0], lv[1], lv[2]});
            patched++;
        } else if (sz == 6) {
            // Pick an unused chord diagonal (0-3, 1-4, or 2-5) to prevent non-manifold edge creation
            int chordStart = -1;
            double bestLen = std::numeric_limits<double>::infinity();
            for (int s = 0; s < 3; ++s) {
                const uint64_t ek = SubDCage::makeEdgeKey(lv[static_cast<size_t>(s)],
                                                          lv[static_cast<size_t>(s + 3)]);
                if (edgeCounts.find(ek) != edgeCounts.end()) continue;
                const double len = (verts[static_cast<size_t>(lv[static_cast<size_t>(s)])] -
                                    verts[static_cast<size_t>(lv[static_cast<size_t>(s + 3)])]).norm();
                if (len < bestLen) {
                    bestLen = len;
                    chordStart = s;
                }
            }
            if (chordStart >= 0) {
                const int s = chordStart;
                faces.push_back({lv[static_cast<size_t>(s)], lv[static_cast<size_t>((s + 1) % 6)],
                                 lv[static_cast<size_t>((s + 2) % 6)], lv[static_cast<size_t>((s + 3) % 6)]});
                faces.push_back({lv[static_cast<size_t>(s)], lv[static_cast<size_t>((s + 3) % 6)],
                                 lv[static_cast<size_t>((s + 4) % 6)], lv[static_cast<size_t>((s + 5) % 6)]});
                edgeCounts[SubDCage::makeEdgeKey(lv[static_cast<size_t>(s)],
                                                 lv[static_cast<size_t>((s + 3) % 6)])] += 2;
                patched++;
            }
        } else if (sz == 8) {
            Eigen::Vector3d c = Eigen::Vector3d::Zero();
            for (int vi : lv) c += verts[static_cast<size_t>(vi)];
            c /= static_cast<double>(sz);
            const int cid = static_cast<int>(verts.size());
            verts.push_back(c);
            origVertIds.push_back(-1);
            for (int k = 0; k < 8; k += 2) {
                faces.push_back({cid, lv[static_cast<size_t>(k)],
                                 lv[static_cast<size_t>((k + 1) % 8)],
                                 lv[static_cast<size_t>((k + 2) % 8)]});
            }
            patched++;
        } else if (!pureQuad) {
            Eigen::Vector3d c = Eigen::Vector3d::Zero();
            for (int vi : lv) c += verts[static_cast<size_t>(vi)];
            c /= static_cast<double>(sz);
            const int cid = static_cast<int>(verts.size());
            verts.push_back(c);
            origVertIds.push_back(-1);
            for (int k = 0; k < sz; ++k) {
                faces.push_back({cid, lv[static_cast<size_t>(k)], lv[static_cast<size_t>((k + 1) % sz)]});
            }
            patched++;
        }
    }
    return patched;
}

} // namespace TubeCAD::SubDCore::Detail
