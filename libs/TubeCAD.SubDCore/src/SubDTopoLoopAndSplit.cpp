// libs/TubeCAD.SubDCore/src/SubDTopoLoopAndSplit.cpp
// Layer 1 Sub-D topology operators: insertEdgeLoop, offsetEdgeLoop, knifeSplit, chamferEdges.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

Eigen::Vector3d catmullRom1D(const Eigen::Vector3d& p0, const Eigen::Vector3d& p1,
                             const Eigen::Vector3d& p2, const Eigen::Vector3d& p3, double t)
{
    const double t2 = t * t;
    const double t3 = t2 * t;
    return 0.5 * ((2.0 * p1) +
                  (-p0 + p2) * t +
                  (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2 +
                  (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3);
}

} // namespace

TopoOpResult SubDTopologyOps::insertEdgeLoop(SubDCage& cage,
                                             int v0,
                                             int v1,
                                             const InsertLoopOptions& opts)
{
    TopoOpResult res;
    if (cage.empty() || v0 == v1 || v0 < 0 || v1 < 0) {
        res.errorMessage = "insertEdgeLoop: invalid seed edge.";
        return res;
    }

    const auto edgeMap = cage.buildEdgeMap();
    const uint64_t seedKey = SubDCage::makeEdgeKey(v0, v1);
    const auto seedIt = edgeMap.find(seedKey);
    if (seedIt == edgeMap.end()) {
        res.errorMessage = "insertEdgeLoop: seed edge not found in cage.";
        return res;
    }

    double tBase = std::clamp(opts.slideRatio, 0.05, 0.95);
    if (opts.snapMidpoint && std::abs(tBase - 0.5) <= 0.03) tBase = 0.5;
    res.snappedRatio = tBase;
    const int segs = std::clamp(opts.segments, 1, 8);

    struct RingStep {
        int faceIdx = -1;
        int e0a = -1, e0b = -1;
        int e1a = -1, e1b = -1;
    };

    auto walkDirection = [&](int startFace, int aIn, int bIn,
                             std::unordered_set<int>& visitedFaces) -> std::vector<RingStep> {
        std::vector<RingStep> steps;
        int curFace = startFace;
        int curA = aIn, curB = bIn;
        while (curFace >= 0 && visitedFaces.insert(curFace).second) {
            const auto& fv = cage.faces()[static_cast<size_t>(curFace)];
            if (fv.size() != 4ULL) break;
            int idxA = -1, idxB = -1;
            for (int k = 0; k < 4; ++k) {
                if (fv[static_cast<size_t>(k)] == curA) idxA = k;
                if (fv[static_cast<size_t>(k)] == curB) idxB = k;
            }
            if (idxA < 0 || idxB < 0) break;
            int oppA = -1, oppB = -1;
            if ((idxA + 1) % 4 == idxB) {
                oppA = fv[static_cast<size_t>((idxA + 3) % 4)];
                oppB = fv[static_cast<size_t>((idxB + 1) % 4)];
            } else if ((idxB + 1) % 4 == idxA) {
                oppA = fv[static_cast<size_t>((idxA + 1) % 4)];
                oppB = fv[static_cast<size_t>((idxB + 3) % 4)];
            } else {
                break;
            }
            steps.push_back({curFace, curA, curB, oppA, oppB});
            const auto oIt = edgeMap.find(SubDCage::makeEdgeKey(oppA, oppB));
            if (oIt == edgeMap.end() || oIt->second.incidentFaces.size() != 2ULL) break;
            const int nxtFace = (oIt->second.incidentFaces[0] == curFace)
                ? oIt->second.incidentFaces[1] : oIt->second.incidentFaces[0];
            curFace = nxtFace;
            curA = oppA;
            curB = oppB;
        }
        return steps;
    };

    std::unordered_set<int> visitedFaces;
    std::vector<RingStep> ring;
    if (!seedIt->second.incidentFaces.empty()) {
        ring = walkDirection(seedIt->second.incidentFaces[0], v0, v1, visitedFaces);
    }
    if (seedIt->second.incidentFaces.size() == 2ULL && !visitedFaces.count(seedIt->second.incidentFaces[1])) {
        auto backSteps = walkDirection(seedIt->second.incidentFaces[1], v0, v1, visitedFaces);
        std::reverse(backSteps.begin(), backSteps.end());
        for (auto& bs : backSteps) {
            std::swap(bs.e0a, bs.e1a);
            std::swap(bs.e0b, bs.e1b);
        }
        backSteps.insert(backSteps.end(), ring.begin(), ring.end());
        ring.swap(backSteps);
    }
    if (ring.empty()) {
        res.errorMessage = "insertEdgeLoop: seed edge is not incident to any quad face.";
        return res;
    }

    std::vector<std::vector<int>> vAdj(cage.vertexCount());
    for (const auto& kv : edgeMap) {
        vAdj[static_cast<size_t>(kv.second.v0)].push_back(kv.second.v1);
        vAdj[static_cast<size_t>(kv.second.v1)].push_back(kv.second.v0);
    }
    auto findContinuationPt = [&](int vEnd, int vOther) -> Eigen::Vector3d {
        const Eigen::Vector3d& pEnd = cage.vertices()[static_cast<size_t>(vEnd)];
        const Eigen::Vector3d dir = (pEnd - cage.vertices()[static_cast<size_t>(vOther)]).normalized();
        double bestDot = 0.25;
        Eigen::Vector3d bestPt = pEnd + (pEnd - cage.vertices()[static_cast<size_t>(vOther)]);
        for (int nb : vAdj[static_cast<size_t>(vEnd)]) {
            if (nb == vOther) continue;
            const Eigen::Vector3d d = (cage.vertices()[static_cast<size_t>(nb)] - pEnd);
            const double l = d.norm();
            if (l <= 1e-9) continue;
            const double dp = (d / l).dot(dir);
            if (dp > bestDot) {
                bestDot = dp;
                bestPt = cage.vertices()[static_cast<size_t>(nb)];
            }
        }
        return bestPt;
    };

    std::vector<double> ts(static_cast<size_t>(segs));
    if (segs == 1) {
        ts[0] = tBase;
    } else {
        const double pinch = std::clamp(opts.pinch, -0.8, 0.8);
        for (int s = 0; s < segs; ++s) {
            const double u = static_cast<double>(s + 1) / static_cast<double>(segs + 1);
            const double centered = (u - 0.5) * (1.0 - 0.5 * pinch) + tBase;
            ts[static_cast<size_t>(s)] = std::clamp(centered, 0.02, 0.98);
        }
    }

    std::unordered_map<uint64_t, std::vector<int>> splitMap;
    auto getEdgeSplitVerts = [&](int a, int b) -> std::vector<int> {
        const uint64_t key = SubDCage::makeEdgeKey(a, b);
        const auto it = splitMap.find(key);
        if (it != splitMap.end()) {
            std::vector<int> verts = it->second;
            if (a > b) std::reverse(verts.begin(), verts.end());
            return verts;
        }
        const int lo = std::min(a, b);
        const int hi = std::max(a, b);
        const Eigen::Vector3d pA = cage.vertices()[static_cast<size_t>(a)];
        const Eigen::Vector3d pB = cage.vertices()[static_cast<size_t>(b)];
        const Eigen::Vector3d pPrev = opts.preserveCurvature ? findContinuationPt(a, b) : (2.0 * pA - pB);
        const Eigen::Vector3d pNext = opts.preserveCurvature ? findContinuationPt(b, a) : (2.0 * pB - pA);

        std::vector<int> created(static_cast<size_t>(segs));
        for (int s = 0; s < segs; ++s) {
            const Eigen::Vector3d pos = opts.preserveCurvature
                ? catmullRom1D(pPrev, pA, pB, pNext, ts[static_cast<size_t>(s)])
                : ((1.0 - ts[static_cast<size_t>(s)]) * pA + ts[static_cast<size_t>(s)] * pB);
            created[static_cast<size_t>(s)] = cage.addVertex(pos);
            res.createdVertices.push_back(created[static_cast<size_t>(s)]);
        }

        const double oldCrease = cage.edgeCrease(lo, hi);
        const int oldTag = cage.edgeBoundaryTag(lo, hi);
        std::vector<int> chainIds;
        chainIds.push_back(a);
        for (int nv : created) chainIds.push_back(nv);
        chainIds.push_back(b);
        if (oldCrease > 0.0) {
            cage.clearEdgeCrease(lo, hi);
            for (size_t k = 0; k + 1ULL < chainIds.size(); ++k) {
                cage.setEdgeCrease(chainIds[k], chainIds[k + 1ULL], oldCrease);
            }
        }
        if (oldTag != 0) {
            cage.setEdgeBoundaryTag(lo, hi, 0);
            for (size_t k = 0; k + 1ULL < chainIds.size(); ++k) {
                cage.setEdgeBoundaryTag(chainIds[k], chainIds[k + 1ULL], oldTag);
            }
        }

        std::vector<int> canonical = created;
        if (a > b) std::reverse(canonical.begin(), canonical.end());
        splitMap[key] = std::move(canonical);
        return created;
    };

    for (const auto& step : ring) {
        const auto s0 = getEdgeSplitVerts(step.e0a, step.e0b);
        const auto s1 = getEdgeSplitVerts(step.e1a, step.e1b);

        const auto& oldF = cage.faces()[static_cast<size_t>(step.faceIdx)];
        const int grp = cage.faceBoundaryGroup(step.faceIdx);
        bool fwd = false;
        for (int k = 0; k < 4; ++k) {
            if (oldF[static_cast<size_t>(k)] == step.e0a && oldF[static_cast<size_t>((k + 1) % 4)] == step.e0b) {
                fwd = true;
                break;
            }
        }

        std::vector<int> row0, row1;
        row0.push_back(step.e0a);
        for (int v : s0) row0.push_back(v);
        row0.push_back(step.e0b);
        row1.push_back(step.e1a);
        for (int v : s1) row1.push_back(v);
        row1.push_back(step.e1b);

        for (int s = 0; s < segs; ++s) {
            res.createdEdges.emplace_back(s0[static_cast<size_t>(s)], s1[static_cast<size_t>(s)]);
        }

        for (size_t k = 0; k + 1ULL < row0.size(); ++k) {
            std::vector<int> nf = fwd
                ? std::vector<int>{row0[k], row0[k + 1ULL], row1[k + 1ULL], row1[k]}
                : std::vector<int>{row0[k + 1ULL], row0[k], row1[k], row1[k + 1ULL]};
            if (k == 0) {
                cage.faces()[static_cast<size_t>(step.faceIdx)] = std::move(nf);
            } else {
                const int fid = cage.addFace(nf, grp);
                res.createdFaces.push_back(fid);
            }
        }
    }

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

TopoOpResult SubDTopologyOps::offsetEdgeLoop(SubDCage& cage,
                                             const std::vector<EdgePair>& loopEdges,
                                             double offsetDistMm)
{
    TopoOpResult res;
    if (cage.empty() || loopEdges.empty() || !std::isfinite(offsetDistMm) || offsetDistMm <= 1e-4) {
        res.errorMessage = "offsetEdgeLoop: invalid loop edges or offset distance.";
        return res;
    }

    const EdgePair seed = loopEdges.front();
    const uint64_t seedKey = SubDCage::makeEdgeKey(seed.first, seed.second);
    const auto initMap = cage.buildEdgeMap();
    const auto initIt = initMap.find(seedKey);
    if (initIt == initMap.end() || initIt->second.incidentFaces.empty()) {
        res.errorMessage = "offsetEdgeLoop: seed edge not found.";
        return res;
    }

    const size_t nSides = initIt->second.incidentFaces.size();
    std::unordered_set<int> handledFaces;
    for (size_t side = 0; side < nSides; ++side) {
        // Refresh edgeMap before each side so a self-closing ring on side 0 never invalidates side 1!
        const auto curMap = cage.buildEdgeMap();
        const auto it = curMap.find(seedKey);
        if (it == curMap.end()) break;
        int perpA = -1, perpB = -1, chosenFace = -1;
        for (int fi : it->second.incidentFaces) {
            if (handledFaces.count(fi)) continue;
            const auto& fv = cage.faces()[static_cast<size_t>(fi)];
            if (fv.size() != 4ULL) continue;
            for (int k = 0; k < 4; ++k) {
                const int a = fv[static_cast<size_t>(k)];
                const int b = fv[static_cast<size_t>((k + 1) % 4)];
                if (SubDCage::makeEdgeKey(a, b) == seedKey) {
                    perpA = b;
                    perpB = fv[static_cast<size_t>((k + 2) % 4)];
                    chosenFace = fi;
                    break;
                }
            }
            if (chosenFace >= 0) break;
        }
        if (chosenFace < 0) continue;
        handledFaces.insert(chosenFace);
        const double len = (cage.vertices()[static_cast<size_t>(perpB)] -
                            cage.vertices()[static_cast<size_t>(perpA)]).norm();
        if (len <= 1e-9) continue;
        InsertLoopOptions ilOpts;
        ilOpts.slideRatio = std::clamp(offsetDistMm / len, 0.05, 0.45);
        ilOpts.snapMidpoint = false;
        ilOpts.preserveCurvature = true;
        const TopoOpResult sub = insertEdgeLoop(cage, perpA, perpB, ilOpts);
        if (!sub.ok) return sub;
        res.createdVertices.insert(res.createdVertices.end(), sub.createdVertices.begin(), sub.createdVertices.end());
        res.createdFaces.insert(res.createdFaces.end(), sub.createdFaces.begin(), sub.createdFaces.end());
        res.createdEdges.insert(res.createdEdges.end(), sub.createdEdges.begin(), sub.createdEdges.end());
    }
    if (res.createdFaces.empty()) {
        res.errorMessage = "offsetEdgeLoop: no adjacent quad faces found.";
        return res;
    }

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

TopoOpResult SubDTopologyOps::knifeSplit(SubDCage& cage, const std::vector<KnifePoint>& points)
{
    TopoOpResult res;
    if (cage.empty() || points.size() < 2ULL) {
        res.errorMessage = "knifeSplit: requires at least 2 cut points.";
        return res;
    }

    SubDCage work = cage;
    const int nOrigV = static_cast<int>(work.vertexCount());
    std::unordered_map<uint64_t, int> splitEdgeVert; // original edgeKey -> already created split vertex

    auto resolveCutPoint = [&](int fi, const KnifePoint& kp, int& outVertId, bool& outWasExisting) -> bool {
        outWasExisting = false;
        if (kp.edgeV0 < 0 || kp.edgeV1 < 0 || kp.edgeV0 >= nOrigV || kp.edgeV1 >= nOrigV || kp.edgeV0 == kp.edgeV1) {
            return false;
        }
        const uint64_t ek = SubDCage::makeEdgeKey(kp.edgeV0, kp.edgeV1);
        const auto sit = splitEdgeVert.find(ek);
        if (sit != splitEdgeVert.end()) {
            outVertId = sit->second;
            outWasExisting = true;
            return true;
        }
        const auto& fv = work.faces()[static_cast<size_t>(fi)];
        bool edgeFound = false;
        for (size_t k = 0; k < fv.size(); ++k) {
            if (SubDCage::makeEdgeKey(fv[k], fv[(k + 1ULL) % fv.size()]) == ek) { edgeFound = true; break; }
        }
        if (!edgeFound) return false;

        const double t = std::clamp(kp.edgeT, 0.05, 0.95);
        const Eigen::Vector3d pos = (1.0 - t) * work.vertices()[static_cast<size_t>(kp.edgeV0)] +
                                    t * work.vertices()[static_cast<size_t>(kp.edgeV1)];
        const int nv = work.addVertex(pos);
        res.createdVertices.push_back(nv);
        splitEdgeVert[ek] = nv;

        // Propagate crease & boundary tag onto both split half-edges
        const double oldCrease = work.edgeCrease(kp.edgeV0, kp.edgeV1);
        const int oldTag = work.edgeBoundaryTag(kp.edgeV0, kp.edgeV1);
        if (oldCrease > 0.0) {
            work.clearEdgeCrease(kp.edgeV0, kp.edgeV1);
            work.setEdgeCrease(kp.edgeV0, nv, oldCrease);
            work.setEdgeCrease(nv, kp.edgeV1, oldCrease);
        }
        if (oldTag != 0) {
            work.setEdgeBoundaryTag(kp.edgeV0, kp.edgeV1, 0);
            work.setEdgeBoundaryTag(kp.edgeV0, nv, oldTag);
            work.setEdgeBoundaryTag(nv, kp.edgeV1, oldTag);
        }

        // Insert nv into all incident faces (including fi and its neighbor across ek)
        const auto edgeMap = work.buildEdgeMap();
        const auto it = edgeMap.find(ek);
        if (it != edgeMap.end()) {
            for (int nfi : it->second.incidentFaces) {
                auto& nfv = work.faces()[static_cast<size_t>(nfi)];
                for (size_t k = 0; k < nfv.size(); ++k) {
                    if (SubDCage::makeEdgeKey(nfv[k], nfv[(k + 1ULL) % nfv.size()]) == ek) {
                        nfv.insert(nfv.begin() + static_cast<std::ptrdiff_t>(k + 1ULL), nv);
                        break;
                    }
                }
            }
        }
        outVertId = nv;
        return true;
    };

    for (size_t i = 0; i + 1ULL < points.size(); ++i) {
        const auto& p0 = points[i];
        const auto& p1 = points[i + 1ULL];
        const int fi = p0.faceIdx;
        if (fi < 0 || fi >= static_cast<int>(work.faceCount()) || p1.faceIdx != fi) continue;
        if (SubDCage::makeEdgeKey(p0.edgeV0, p0.edgeV1) == SubDCage::makeEdgeKey(p1.edgeV0, p1.edgeV1)) {
            res.errorMessage = "knifeSplit: cut endpoints lie on the same edge.";
            return res;
        }

        int nv0 = -1, nv1 = -1;
        bool ex0 = false, ex1 = false;
        if (!resolveCutPoint(fi, p0, nv0, ex0) || !resolveCutPoint(fi, p1, nv1, ex1) || nv0 == nv1) {
            continue;
        }

        const auto fv = work.faces()[static_cast<size_t>(fi)];
        const int grp = work.faceBoundaryGroup(fi);
        const size_t fn = fv.size();
        int idx0 = -1, idx1 = -1;
        for (size_t k = 0; k < fn; ++k) {
            if (fv[k] == nv0) idx0 = static_cast<int>(k);
            if (fv[k] == nv1) idx1 = static_cast<int>(k);
        }
        if (idx0 < 0 || idx1 < 0) continue;

        std::vector<int> polyA, polyB;
        for (size_t cur = static_cast<size_t>(idx0); ; cur = (cur + 1ULL) % fn) {
            polyA.push_back(fv[cur]);
            if (cur == static_cast<size_t>(idx1)) break;
        }
        for (size_t cur = static_cast<size_t>(idx1); ; cur = (cur + 1ULL) % fn) {
            polyB.push_back(fv[cur]);
            if (cur == static_cast<size_t>(idx0)) break;
        }
        if (polyA.size() < 3ULL || polyB.size() < 3ULL) continue;

        work.faces()[static_cast<size_t>(fi)] = std::move(polyA);
        const int nf = work.addFace(polyB, grp);
        res.createdFaces.push_back(nf);
        res.createdEdges.emplace_back(nv0, nv1);
    }

    if (res.createdFaces.empty()) {
        res.errorMessage = "knifeSplit: no valid face cuts were applied.";
        return res;
    }
    CageTopologyStats st{};
    res.ok = work.validate(st, &res.errorMessage);
    if (res.ok) cage = std::move(work);
    return res;
}

TopoOpResult SubDTopologyOps::chamferEdges(SubDCage& cage,
                                           const std::vector<EdgePair>& edges,
                                           double widthMm,
                                           int segments)
{
    TopoOpResult res;
    if (cage.empty() || edges.empty() || !std::isfinite(widthMm) || widthMm <= 1e-4) {
        res.errorMessage = "chamferEdges: invalid edges or width.";
        return res;
    }

    const int segs = std::clamp(segments, 1, 3);
    SubDCage work = cage;
    for (int s = 0; s < segs; ++s) {
        const double w = widthMm / static_cast<double>(s + 1);
        const TopoOpResult off = offsetEdgeLoop(work, edges, w);
        if (!off.ok) return off;
        res.createdVertices.insert(res.createdVertices.end(), off.createdVertices.begin(), off.createdVertices.end());
        res.createdFaces.insert(res.createdFaces.end(), off.createdFaces.begin(), off.createdFaces.end());
        res.createdEdges.insert(res.createdEdges.end(), off.createdEdges.begin(), off.createdEdges.end());
    }

    const auto edgeMap = work.buildEdgeMap();
    std::unordered_set<int> uniqVerts;
    for (const auto& ep : edges) {
        work.clearEdgeCrease(ep.first, ep.second);
        uniqVerts.insert(ep.first);
        uniqVerts.insert(ep.second);
    }
    const std::vector<Eigen::Vector3d> snapshot = work.vertices();
    const double blend = (segs == 1) ? 0.25 : 0.35;
    for (int vi : uniqVerts) {
        if (vi < 0 || vi >= static_cast<int>(snapshot.size())) continue;
        Eigen::Vector3d avg = Eigen::Vector3d::Zero();
        int cnt = 0;
        for (const auto& kv : edgeMap) {
            if (kv.second.v0 == vi) { avg += snapshot[static_cast<size_t>(kv.second.v1)]; cnt++; }
            else if (kv.second.v1 == vi) { avg += snapshot[static_cast<size_t>(kv.second.v0)]; cnt++; }
        }
        if (cnt > 0) {
            work.vertices()[static_cast<size_t>(vi)] =
                (1.0 - blend) * snapshot[static_cast<size_t>(vi)] + blend * (avg / static_cast<double>(cnt));
        }
    }

    CageTopologyStats st{};
    res.ok = work.validate(st, &res.errorMessage);
    if (res.ok) cage = std::move(work);
    return res;
}

} // namespace TubeCAD::SubDCore
