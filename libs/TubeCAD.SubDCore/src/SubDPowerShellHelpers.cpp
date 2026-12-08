// libs/TubeCAD.SubDCore/src/SubDPowerShellHelpers.cpp
// Private Layer 1 companion helpers for SubDPowerShellOps.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, NO C++ EXCEPTIONS.

#include "SubDPowerShellHelpers.h"

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace TubeCAD::SubDCore::Detail {

namespace {

double pointToTriDistSq(const Eigen::Vector3d& p,
                        const Eigen::Vector3d& a,
                        const Eigen::Vector3d& b,
                        const Eigen::Vector3d& c) noexcept
{
    const Eigen::Vector3d ab = b - a, ac = c - a, ap = p - a;
    const double d1 = ab.dot(ap), d2 = ac.dot(ap);
    if (d1 <= 0.0 && d2 <= 0.0) return ap.squaredNorm();
    const Eigen::Vector3d bp = p - b;
    const double d3 = ab.dot(bp), d4 = ac.dot(bp);
    if (d3 >= 0.0 && d4 <= d3) return bp.squaredNorm();
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) {
        return (p - (a + (d1 / (d1 - d3)) * ab)).squaredNorm();
    }
    const Eigen::Vector3d cp = p - c;
    const double d5 = ab.dot(cp), d6 = ac.dot(cp);
    if (d6 >= 0.0 && d5 <= d6) return cp.squaredNorm();
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) {
        return (p - (a + (d2 / (d2 - d6)) * ac)).squaredNorm();
    }
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0) {
        return (p - (b + ((d4 - d3) / ((d4 - d3) + (d5 - d6))) * (c - b))).squaredNorm();
    }
    const double denom = 1.0 / (va + vb + vc);
    return (p - (a + ab * (vb * denom) + ac * (vc * denom))).squaredNorm();
}

} // namespace

Eigen::Vector3d psFaceNewellNormal(const std::vector<Eigen::Vector3d>& V,
                                   const std::vector<int>& f) noexcept
{
    Eigen::Vector3d n = Eigen::Vector3d::Zero();
    const size_t fn = f.size();
    for (size_t i = 0; i < fn; ++i) {
        const auto& a = V[static_cast<size_t>(f[i])];
        const auto& b = V[static_cast<size_t>(f[(i + 1ULL) % fn])];
        n.x() += (a.y() - b.y()) * (a.z() + b.z());
        n.y() += (a.z() - b.z()) * (a.x() + b.x());
        n.z() += (a.x() - b.x()) * (a.y() + b.y());
    }
    const double l = n.norm();
    if (l > 1e-12) return n / l;
    return Eigen::Vector3d::Zero();
}

PowerShellTriBvh buildPowerShellBaseTriBvh(const SubDCage& cage,
                                           const std::vector<Eigen::Vector3d>& verts)
{
    PowerShellTriBvh out;
    std::vector<float> vBuf, nBuf;
    vBuf.reserve(cage.faceCount() * 18ULL);
    nBuf.reserve(cage.faceCount() * 6ULL);
    for (const auto& f : cage.faces()) {
        for (size_t k = 1ULL; k + 1ULL < f.size(); ++k) {
            const int ia = f[0], ib = f[k], ic = f[k + 1ULL];
            const auto& a = verts[static_cast<size_t>(ia)];
            const auto& b = verts[static_cast<size_t>(ib)];
            const auto& c = verts[static_cast<size_t>(ic)];
            Eigen::Vector3d n = (b - a).cross(c - a);
            const double l = n.norm();
            if (l <= 1e-12) continue;
            n /= l;
            for (const auto& p : {a, b, c}) {
                vBuf.push_back(static_cast<float>(p.x()));
                vBuf.push_back(static_cast<float>(p.y()));
                vBuf.push_back(static_cast<float>(p.z()));
            }
            nBuf.push_back(static_cast<float>(n.x()));
            nBuf.push_back(static_cast<float>(n.y()));
            nBuf.push_back(static_cast<float>(n.z()));
            out.triVerts.push_back({ia, ib, ic});
            out.triPts.push_back({a, b, c});
        }
    }
    if (vBuf.empty()) return out;
    auto raw = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(vBuf), std::move(nBuf));
    if (!raw || raw->empty()) return out;
    Scan::ScanBvhBuildOptions bOpts;
    bOpts.forceSingleThread = true;
    out.bvh = Scan::ScanBvh::build(raw, bOpts);
    return out;
}

double queryPowerShellNonLocalClearance(const PowerShellTriBvh& triBvh,
                                        size_t vi,
                                        const Eigen::Vector3d& q,
                                        double searchRadiusMm,
                                        const std::vector<std::vector<int>>& adj)
{
    if (!triBvh.bvh || triBvh.bvh->empty()) return std::numeric_limits<double>::infinity();
    std::unordered_set<int> localRing;
    localRing.insert(static_cast<int>(vi));
    for (int nb : adj[vi]) localRing.insert(nb);
    std::vector<uint32_t> candTris;
    triBvh.bvh->queryRadius(q, searchRadiusMm, candTris);
    double bestSq = std::numeric_limits<double>::infinity();
    for (uint32_t ti : candTris) {
        const auto& tv = triBvh.triVerts[ti];
        if (localRing.count(tv[0]) || localRing.count(tv[1]) || localRing.count(tv[2])) continue;
        const auto& tp = triBvh.triPts[ti];
        bestSq = std::min(bestSq, pointToTriDistSq(q, tp[0], tp[1], tp[2]));
    }
    return std::isfinite(bestSq) ? std::sqrt(bestSq) : std::numeric_limits<double>::infinity();
}

bool pierceFacesAndCompact(const SubDCage& input,
                           const std::vector<int>& openFaceIndices,
                           const std::unordered_map<int, double>& inFaceThickness,
                           SubDCage& outWork,
                           std::unordered_map<int, double>& outFaceThickness,
                           int& outPiercedCount,
                           std::string& outErr)
{
    std::unordered_set<int> removeSet;
    for (int fi : openFaceIndices) {
        if (fi < 0 || fi >= static_cast<int>(input.faceCount())) {
            outErr = "PowerShell openFaceIndices contains out-of-range face index.";
            return false;
        }
        removeSet.insert(fi);
    }
    outPiercedCount = static_cast<int>(removeSet.size());
    if (removeSet.size() >= input.faceCount()) {
        outErr = "PowerShell cannot pierce all faces of the cage.";
        return false;
    }

    std::vector<int> oldToNew(input.vertexCount(), -1);
    outWork.clear();
    outFaceThickness.clear();

    for (int fi = 0; fi < static_cast<int>(input.faceCount()); ++fi) {
        if (removeSet.count(fi) > 0ULL) continue;
        const auto& f = input.faces()[static_cast<size_t>(fi)];
        std::vector<int> nf;
        nf.reserve(f.size());
        for (int vi : f) {
            int& mapped = oldToNew[static_cast<size_t>(vi)];
            if (mapped < 0) {
                mapped = outWork.addVertex(input.vertices()[static_cast<size_t>(vi)]);
                if (input.isVertexPinned(vi)) outWork.setVertexPinned(mapped, true);
                else if (input.isVertexFreePull(vi)) outWork.setVertexFreePull(mapped, true);
            }
            nf.push_back(mapped);
        }
        const int newFi = outWork.addFace(nf, input.faceBoundaryGroup(fi));
        const auto ftIt = inFaceThickness.find(fi);
        if (ftIt != inFaceThickness.end()) outFaceThickness[newFi] = ftIt->second;
    }

    for (const auto& kv : input.edgeCreases()) {
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        const int na = oldToNew[static_cast<size_t>(a)], nb = oldToNew[static_cast<size_t>(b)];
        if (na >= 0 && nb >= 0) outWork.setEdgeCrease(na, nb, kv.second);
    }
    for (const auto& kv : input.edgeBoundaryTags()) {
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        const int na = oldToNew[static_cast<size_t>(a)], nb = oldToNew[static_cast<size_t>(b)];
        if (na >= 0 && nb >= 0) outWork.setEdgeBoundaryTag(na, nb, kv.second);
    }
    return true;
}

void computeSmoothedVertexThickness(const SubDCage& workCage,
                                    const std::unordered_map<uint64_t, CageEdgeIncidence>& edgeMap,
                                    const PowerShellOptions& opts,
                                    const std::unordered_map<int, double>& workFaceThick,
                                    std::vector<double>& outTVert,
                                    std::vector<std::unordered_set<int>>& outVertRegions,
                                    double& outMaxSlopeMm)
{
    const size_t nV = workCage.vertexCount();
    outTVert.assign(nV, 0.0);
    outVertRegions.assign(nV, {});
    std::vector<int> cnt(nV, 0);

    for (size_t fi = 0; fi < workCage.faceCount(); ++fi) {
        const int reg = SubDCage::unpackUserRegion(workCage.faceBoundaryGroup(static_cast<int>(fi)));
        double tF = opts.baseOptions.thicknessMm;
        const auto ftIt = workFaceThick.find(static_cast<int>(fi));
        if (ftIt != workFaceThick.end()) tF = ftIt->second;
        else {
            const auto rtIt = opts.regionThicknessMm.find(reg);
            if (rtIt != opts.regionThicknessMm.end()) tF = rtIt->second;
        }
        for (int vi : workCage.faces()[fi]) {
            outTVert[static_cast<size_t>(vi)] += tF;
            cnt[static_cast<size_t>(vi)]++;
            outVertRegions[static_cast<size_t>(vi)].insert(reg);
        }
    }

    double minT = std::numeric_limits<double>::infinity(), maxT = 0.0;
    for (size_t i = 0; i < nV; ++i) {
        outTVert[i] = (cnt[i] > 0) ? (outTVert[i] / static_cast<double>(cnt[i])) : opts.baseOptions.thicknessMm;
        minT = std::min(minT, outTVert[i]);
        maxT = std::max(maxT, outTVert[i]);
    }
    std::vector<std::pair<uint64_t, std::pair<size_t, size_t>>> sortedEdges;
    sortedEdges.reserve(edgeMap.size());
    for (const auto& kv : edgeMap) {
        sortedEdges.push_back({kv.first, {static_cast<size_t>(kv.second.v0), static_cast<size_t>(kv.second.v1)}});
    }
    std::sort(sortedEdges.begin(), sortedEdges.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    if (maxT - minT > 1e-6 && !sortedEdges.empty()) {
        const double maxSlope = opts.maxTransitionSlopeMmPerEdge;
        const int maxSweeps = std::clamp(static_cast<int>(nV * 4ULL), 200, 4000);
        for (int sweep = 0; sweep < maxSweeps; ++sweep) {
            bool changed = false;
            const bool rev = ((sweep & 1) != 0);
            const size_t nE = sortedEdges.size();
            for (size_t idx = 0; idx < nE; ++idx) {
                const auto [u, v] = sortedEdges[rev ? (nE - 1ULL - idx) : idx].second;
                const double diff = outTVert[v] - outTVert[u];
                if (std::abs(diff) > maxSlope + 1e-9) {
                    const double step = 0.5 * (std::abs(diff) - maxSlope);
                    outTVert[u] += (diff > 0.0) ? step : -step;
                    outTVert[v] -= (diff > 0.0) ? step : -step;
                    changed = true;
                }
            }
            if (!changed) break;
        }
    }
    outMaxSlopeMm = 0.0;
    for (const auto& e : sortedEdges) {
        outMaxSlopeMm = std::max(outMaxSlopeMm, std::abs(outTVert[e.second.second] - outTVert[e.second.first]));
    }
}

int runPinchAutoRelief(const SubDCage& workCage,
                       const std::vector<Eigen::Vector3d>& baseVerts,
                       const std::vector<Eigen::Vector3d>& vNormals,
                       const std::vector<Eigen::Vector3d>& outerFaceN,
                       const std::vector<double>& tVert,
                       const std::vector<bool>& isBdy,
                       const std::vector<std::vector<int>>& adj,
                       const std::vector<std::vector<int>>& bdyAdj,
                       const std::vector<std::vector<int>>& vertFaces,
                       const PowerShellTriBvh& triBvh,
                       const PowerShellOptions& opts,
                       const ClosedSafeCheckFn& checkClosedSafe,
                       std::vector<Eigen::Vector3d>& ioInnerPts)
{
    if (!opts.enableLocalPinchRelief || opts.maxPinchReliefPasses <= 0) return 0;
    const size_t nV = baseVerts.size();
    const double warnRatio = std::clamp(opts.baseOptions.clampWarnRatio, 0.1, 0.99);
    const double sign = opts.baseOptions.inward ? -1.0 : 1.0;
    const int maxPasses = std::min(opts.maxPinchReliefPasses, 12);

    auto measurePerpWallT = [&](size_t i, const Eigen::Vector3d& pIn) -> double {
        const Eigen::Vector3d d = pIn - baseVerts[i];
        double s = 0.0;
        int c = 0;
        for (int fi : vertFaces[i]) {
            const auto& fN = outerFaceN[static_cast<size_t>(fi)];
            if (fN.squaredNorm() > 0.5) { s += std::abs(d.dot(fN)); c++; }
        }
        return (c > 0) ? (s / static_cast<double>(c)) : std::abs(d.dot(vNormals[i]));
    };

    std::unordered_set<int> relievedSet;
    for (int pass = 0; pass < maxPasses; ++pass) {
        const std::vector<Eigen::Vector3d> passStart = ioInnerPts;
        std::vector<int> passChanged;

        for (size_t i = 0; i < nV; ++i) {
            const double curT = measurePerpWallT(i, ioInnerPts[i]);
            if (curT >= warnRatio * tVert[i]) continue;
            const auto& nbrs = isBdy[i] ? bdyAdj[i] : adj[i];
            if (nbrs.empty()) continue;

            Eigen::Vector3d nbMean = Eigen::Vector3d::Zero();
            for (int nb : nbrs) nbMean += ioInnerPts[static_cast<size_t>(nb)];
            nbMean /= static_cast<double>(nbrs.size());
            const Eigen::Vector3d toMean = nbMean - ioInnerPts[i];
            const Eigen::Vector3d tanRelax = toMean - toMean.dot(vNormals[i]) * vNormals[i];
            const double deficit = std::max(0.0, tVert[i] - curT);
            const Eigen::Vector3d nPush = (sign * std::min(0.20 * tVert[i], deficit)) * vNormals[i];

            for (double frac : {0.8, 0.4, 0.2, 0.1}) {
                const Eigen::Vector3d cand = ioInnerPts[i] + (0.25 * frac) * tanRelax + frac * nPush;
                if (measurePerpWallT(i, cand) <= curT + 1e-4) continue;
                bool safe = true;
                for (int nb : adj[i]) {
                    const Eigen::Vector3d e0 = baseVerts[static_cast<size_t>(nb)] - baseVerts[i];
                    if ((ioInnerPts[static_cast<size_t>(nb)] - cand).dot(e0) < 0.20 * e0.squaredNorm()) {
                        safe = false; break;
                    }
                }
                if (!safe) continue;
                const Eigen::Vector3d saved = ioInnerPts[i];
                ioInnerPts[i] = cand;
                for (int fi : vertFaces[i]) {
                    if (outerFaceN[static_cast<size_t>(fi)].squaredNorm() < 0.5) continue;
                    const Eigen::Vector3d nIn = psFaceNewellNormal(ioInnerPts, workCage.faces()[static_cast<size_t>(fi)]);
                    if (nIn.squaredNorm() < 0.5 || nIn.dot(outerFaceN[static_cast<size_t>(fi)]) < 0.25) {
                        safe = false; break;
                    }
                }
                if (safe && opts.baseOptions.enableSelfIntersectionGuard &&
                    queryPowerShellNonLocalClearance(triBvh, i, cand, tVert[i] * 1.15, adj) < 0.35 * tVert[i]) {
                    safe = false;
                }
                if (safe) {
                    passChanged.push_back(static_cast<int>(i));
                    break;
                }
                ioInnerPts[i] = saved;
            }
        }
        if (passChanged.empty()) break;

        // Verify full closed-cage self-intersection; selectively roll back only colliding vertices
        std::unordered_set<int> badVerts;
        if (opts.baseOptions.enableSelfIntersectionGuard && checkClosedSafe && !checkClosedSafe(ioInnerPts, badVerts)) {
            for (int bv : badVerts) {
                if (bv >= 0 && static_cast<size_t>(bv) < nV) ioInnerPts[static_cast<size_t>(bv)] = passStart[static_cast<size_t>(bv)];
            }
            std::unordered_set<int> badAfter;
            if (!checkClosedSafe(ioInnerPts, badAfter)) {
                ioInnerPts = passStart;
                break;
            }
            bool anyKept = false;
            for (int vi : passChanged) {
                if (badVerts.count(vi) == 0ULL) { relievedSet.insert(vi); anyKept = true; }
            }
            if (!anyKept) break;
        } else {
            for (int vi : passChanged) relievedSet.insert(vi);
        }
    }
    return static_cast<int>(relievedSet.size());
}

} // namespace TubeCAD::SubDCore::Detail
