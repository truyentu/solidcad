// libs/TubeCAD.SubDCore/src/SubDCageThickener.cpp
// Layer 1 control-cage thickening (Newell normals, k_even, Tukey filter, non-local BVH guard, flat/rounded rim).

#include <TubeCAD/SubDCore/SubDCageThickener.h>

#include "SubDCageThickenerHelpers.h"

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

struct CageTriBvhData {
    std::shared_ptr<const Scan::ScanBvh> bvh;
    std::vector<std::array<int, 3>> triVertIds;
    std::vector<std::array<Eigen::Vector3d, 3>> triPts;
};

CageTriBvhData buildCageTriangleBvh(const SubDCage& cage)
{
    CageTriBvhData out;
    std::vector<float> verts;
    std::vector<float> normals;
    verts.reserve(cage.faceCount() * 18ULL);
    normals.reserve(cage.faceCount() * 6ULL);
    out.triVertIds.reserve(cage.faceCount() * 2ULL);
    out.triPts.reserve(cage.faceCount() * 2ULL);

    const auto& V = cage.vertices();
    auto pushTri = [&](int ia, int ib, int ic) {
        const auto& a = V[static_cast<size_t>(ia)];
        const auto& b = V[static_cast<size_t>(ib)];
        const auto& c = V[static_cast<size_t>(ic)];
        Eigen::Vector3d n = (b - a).cross(c - a);
        const double len = n.norm();
        if (len <= 1e-12) return;
        n /= len;
        for (const auto& p : {a, b, c}) {
            verts.push_back(static_cast<float>(p.x()));
            verts.push_back(static_cast<float>(p.y()));
            verts.push_back(static_cast<float>(p.z()));
        }
        normals.push_back(static_cast<float>(n.x()));
        normals.push_back(static_cast<float>(n.y()));
        normals.push_back(static_cast<float>(n.z()));
        out.triVertIds.push_back({ia, ib, ic});
        out.triPts.push_back({a, b, c});
    };

    for (const auto& f : cage.faces()) {
        if (f.size() < 3ULL) continue;
        for (size_t k = 1; k + 1 < f.size(); ++k) {
            pushTri(f[0], f[k], f[k + 1]);
        }
    }
    if (verts.empty()) return out;
    auto raw = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    if (!raw || raw->empty()) return out;
    Scan::ScanBvhBuildOptions bOpts;
    bOpts.forceSingleThread = true; // fast & WASM-safe for control cages
    out.bvh = Scan::ScanBvh::build(raw, bOpts);
    return out;
}

double pointToTriangleDistSq(const Eigen::Vector3d& p,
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
        const double v = d1 / (d1 - d3);
        return (p - (a + v * ab)).squaredNorm();
    }

    const Eigen::Vector3d cp = p - c;
    const double d5 = ab.dot(cp), d6 = ac.dot(cp);
    if (d6 >= 0.0 && d5 <= d6) return cp.squaredNorm();

    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) {
        const double w = d2 / (d2 - d6);
        return (p - (a + w * ac)).squaredNorm();
    }

    const double va = d3 * d6 - d5 * d4;
    if (va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0) {
        const double w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return (p - (b + w * (c - b))).squaredNorm();
    }

    const double denom = 1.0 / (va + vb + vc);
    const double v = vb * denom;
    const double w = vc * denom;
    return (p - (a + ab * v + ac * w)).squaredNorm();
}

Eigen::Vector3d computeNewellNormal(const std::vector<Eigen::Vector3d>& V, const std::vector<int>& f)
{
    Eigen::Vector3d n = Eigen::Vector3d::Zero();
    const size_t fn = f.size();
    for (size_t i = 0; i < fn; ++i) {
        const Eigen::Vector3d& pCur = V[static_cast<size_t>(f[i])];
        const Eigen::Vector3d& pNxt = V[static_cast<size_t>(f[(i + 1) % fn])];
        n.x() += (pCur.y() - pNxt.y()) * (pCur.z() + pNxt.z());
        n.y() += (pCur.z() - pNxt.z()) * (pCur.x() + pNxt.x());
        n.z() += (pCur.x() - pNxt.x()) * (pCur.y() + pNxt.y());
    }
    const double len = n.norm();
    if (len > 1e-12) return n / len;
    return Eigen::Vector3d::Zero();
}

} // namespace

ThickenResult SubDCageThickener::thicken(const SubDCage& openCage, const ThickenOptions& opts)
{
    const auto t0 = std::chrono::steady_clock::now();
    ThickenResult res;

    if (!std::isfinite(opts.thicknessMm) || opts.thicknessMm <= 1e-4) {
        res.errorMessage = "ThickenOptions::thicknessMm must be finite and > 1e-4 mm.";
        return res;
    }
    if (!std::isfinite(opts.moldClearanceOffsetMm)) {
        res.errorMessage = "ThickenOptions::moldClearanceOffsetMm must be finite.";
        return res;
    }

    CageTopologyStats inStats{};
    if (!openCage.validate(inStats, &res.errorMessage)) return res;
    if (!inStats.isOpenManifold) {
        res.errorMessage = "SubDCageThickener requires an open manifold SubDCage (openEdgeCount > 0).";
        return res;
    }

    const auto edgeMap = openCage.buildEdgeMap();
    {
        std::vector<int> bdyDeg(openCage.vertexCount(), 0);
        for (const auto& kv : edgeMap) {
            if (kv.second.incidentFaces.size() == 1ULL) {
                bdyDeg[static_cast<size_t>(kv.second.v0)]++;
                bdyDeg[static_cast<size_t>(kv.second.v1)]++;
            }
        }
        for (size_t i = 0; i < bdyDeg.size(); ++i) {
            if (bdyDeg[i] != 0 && bdyDeg[i] != 2) {
                res.errorMessage = "SubDCageThickener: openCage has boundary pinch vertex " +
                                   std::to_string(i) + " (bdyDeg=" + std::to_string(bdyDeg[i]) + ").";
                return res;
            }
        }
    }

    const size_t nV = openCage.vertexCount();
    const auto& V = openCage.vertices();
    const auto isBdy = openCage.computeBoundaryVertexMask();

    // 1. Compute angle-weighted Newell vertex normals and 1-ring adjacency
    struct CornerInfo {
        Eigen::Vector3d normal;
        double angle = 0.0;
    };
    std::vector<std::vector<CornerInfo>> vertCorners(nV);
    std::vector<Eigen::Vector3d> vNormals(nV, Eigen::Vector3d::Zero());
    std::vector<std::vector<int>> adj(nV);
    std::vector<std::vector<int>> bdyAdj(nV);

    for (const auto& kv : edgeMap) {
        if (kv.second.incidentFaces.size() == 1ULL) {
            bdyAdj[static_cast<size_t>(kv.second.v0)].push_back(kv.second.v1);
            bdyAdj[static_cast<size_t>(kv.second.v1)].push_back(kv.second.v0);
        }
    }

    std::vector<Eigen::Vector3d> outerFaceNormals(openCage.faceCount(), Eigen::Vector3d::Zero());
    for (size_t fi = 0; fi < openCage.faceCount(); ++fi) {
        const auto& f = openCage.faces()[fi];
        const size_t fn = f.size();
        if (fn < 3ULL) continue;
        const Eigen::Vector3d faceN = computeNewellNormal(V, f);
        if (faceN.squaredNorm() < 0.5) continue;
        outerFaceNormals[fi] = faceN;

        for (size_t i = 0; i < fn; ++i) {
            const int vp = f[(i + fn - 1) % fn];
            const int vc = f[i];
            const int vn = f[(i + 1) % fn];
            const Eigen::Vector3d e1 = V[static_cast<size_t>(vn)] - V[static_cast<size_t>(vc)];
            const Eigen::Vector3d e2 = V[static_cast<size_t>(vp)] - V[static_cast<size_t>(vc)];
            const double l1 = e1.norm(), l2 = e2.norm();
            double ang = 1.5707963267948966;
            if (l1 > 1e-12 && l2 > 1e-12) {
                ang = std::max(0.05, std::acos(std::clamp(e1.dot(e2) / (l1 * l2), -1.0, 1.0)));
            }
            vNormals[static_cast<size_t>(vc)] += ang * faceN;
            vertCorners[static_cast<size_t>(vc)].push_back({faceN, ang});
            adj[static_cast<size_t>(vc)].push_back(vn);
            adj[static_cast<size_t>(vc)].push_back(vp);
        }
    }

    for (size_t i = 0; i < nV; ++i) {
        const double len = vNormals[i].norm();
        if (len <= 1e-12) {
            res.errorMessage = "Degenerate zero vertex normal encountered at vertex " + std::to_string(i);
            return res;
        }
        vNormals[i] /= len;
        auto& nb = adj[i];
        std::sort(nb.begin(), nb.end());
        nb.erase(std::unique(nb.begin(), nb.end()), nb.end());
    }

    // 2. Optional Tukey biweight IRLS normal smoothing (interior + gentle boundary-chain smoothing)
    if (opts.enableTukeyFilter) {
        std::vector<Eigen::Vector3d> filtered = vNormals;
        constexpr double kTukeyC = 0.65;
        for (size_t i = 0; i < nV; ++i) {
            const auto& nbrs = isBdy[i] ? bdyAdj[i] : adj[i];
            const double gain = isBdy[i] ? 0.25 : 0.35;
            Eigen::Vector3d acc = vNormals[i];
            for (int j : nbrs) {
                const double r = (vNormals[static_cast<size_t>(j)] - vNormals[i]).norm();
                if (r < kTukeyC) {
                    const double u = r / kTukeyC;
                    const double w = (1.0 - u * u) * (1.0 - u * u);
                    acc += gain * w * vNormals[static_cast<size_t>(j)];
                }
            }
            if (acc.norm() > 1e-12) filtered[i] = acc.normalized();
        }
        vNormals.swap(filtered);
    }

    // 3. Sharp-corner thickness compensation k_even in [1.0, maxEvenFactor]
    const double maxEven = std::clamp(opts.maxEvenFactor, 1.0, 2.0);
    const double minCos = 1.0 / maxEven;
    const double sign = opts.inward ? -1.0 : 1.0;

    std::vector<Eigen::Vector3d> offsets(nV, Eigen::Vector3d::Zero());
    for (size_t i = 0; i < nV; ++i) {
        double sumW = 0.0, sumCosW = 0.0;
        for (const auto& c : vertCorners[i]) {
            sumW += c.angle;
            sumCosW += c.angle * std::max(0.0, vNormals[i].dot(c.normal));
        }
        const double avgCos = (sumW > 1e-12) ? (sumCosW / sumW) : 1.0;
        const double kEven = 1.0 / std::clamp(avgCos, minCos, 1.0);
        offsets[i] = (sign * opts.thicknessMm * kEven) * vNormals[i];
    }

    // 3b. Shift base skin first by moldClearanceOffsetMm so opposite-skin offset preserves exact thickness t
    const std::vector<Eigen::Vector3d> baseVerts =
        Detail::computeMoldOffsetBaseVertices(V, vNormals, opts.moldClearanceOffsetMm);

    // 4. Anti-self-intersection guard on baseVerts -> baseVerts + alpha * offsets:
    //    (a) Non-compounding edge-inversion check
    //    (b) Inner-face normal-flip guard
    //    (c) Exact NON-INCIDENT BVH clearance (excludes vertex i and its 1-ring so own faces never falsely clamp!)
    std::vector<double> alpha(nV, 1.0);
    if (opts.enableSelfIntersectionGuard) {
        for (int pass = 0; pass < 4; ++pass) {
            bool changed = false;
            for (const auto& kv : edgeMap) {
                const size_t a = static_cast<size_t>(kv.second.v0);
                const size_t b = static_cast<size_t>(kv.second.v1);
                const Eigen::Vector3d e0 = baseVerts[b] - baseVerts[a];
                const double e0Sq = e0.squaredNorm();
                if (e0Sq <= 1e-12) continue;
                const Eigen::Vector3d de = alpha[b] * offsets[b] - alpha[a] * offsets[a];
                const double proj = (e0 + de).dot(e0);
                if (proj < 0.25 * e0Sq) {
                    const double denom = -de.dot(e0);
                    if (denom > 1e-12) {
                        const double scale = std::clamp((0.72 * e0Sq) / denom, 0.25, 0.99);
                        alpha[a] = std::max(0.20, alpha[a] * scale);
                        alpha[b] = std::max(0.20, alpha[b] * scale);
                        changed = true;
                    }
                }
            }
            if (!changed) break;
        }

        // Inner-face orientation guard: ensure no offset quad flips or folds > 75 deg relative to outer face
        std::vector<Eigen::Vector3d> innerPts(nV);
        for (int pass = 0; pass < 4; ++pass) {
            for (size_t i = 0; i < nV; ++i) innerPts[i] = baseVerts[i] + alpha[i] * offsets[i];
            bool anyFlipped = false;
            for (size_t fi = 0; fi < openCage.faceCount(); ++fi) {
                const auto& f = openCage.faces()[fi];
                if (f.size() < 3ULL || outerFaceNormals[fi].squaredNorm() < 0.5) continue;
                const Eigen::Vector3d nIn = computeNewellNormal(innerPts, f);
                if (nIn.squaredNorm() < 0.5 || nIn.dot(outerFaceNormals[fi]) < 0.25) {
                    for (int vi : f) alpha[static_cast<size_t>(vi)] = std::max(0.20, alpha[static_cast<size_t>(vi)] * 0.72);
                    anyFlipped = true;
                }
            }
            if (!anyFlipped) break;
        }

        // Non-local BVH clearance: only check triangles NOT touching vertex i or its 1-ring!
        SubDCage baseCageForBvh = openCage;
        baseCageForBvh.vertices() = baseVerts;
        const CageTriBvhData triBvh = buildCageTriangleBvh(baseCageForBvh);
        if (triBvh.bvh && !triBvh.bvh->empty()) {
            const double searchRad = opts.thicknessMm * 1.1;
            const double minNonLocalClear = 0.45 * opts.thicknessMm;
            std::vector<uint32_t> candTris;
            std::unordered_set<int> localRing;
            for (size_t i = 0; i < nV; ++i) {
                localRing.clear();
                localRing.insert(static_cast<int>(i));
                for (int nb : adj[i]) localRing.insert(nb);

                auto minNonLocalDist = [&](const Eigen::Vector3d& q) -> double {
                    candTris.clear();
                    triBvh.bvh->queryRadius(q, searchRad, candTris);
                    double bestSq = std::numeric_limits<double>::infinity();
                    for (uint32_t ti : candTris) {
                        const auto& tv = triBvh.triVertIds[ti];
                        if (localRing.count(tv[0]) || localRing.count(tv[1]) || localRing.count(tv[2])) continue;
                        const auto& tp = triBvh.triPts[ti];
                        bestSq = std::min(bestSq, pointToTriangleDistSq(q, tp[0], tp[1], tp[2]));
                    }
                    return std::isfinite(bestSq) ? std::sqrt(bestSq) : std::numeric_limits<double>::infinity();
                };

                const double d0 = minNonLocalDist(baseVerts[i] + alpha[i] * offsets[i]);
                if (d0 < minNonLocalClear) {
                    double lo = 0.20, hi = alpha[i];
                    for (int it = 0; it < 6; ++it) {
                        const double mid = 0.5 * (lo + hi);
                        if (minNonLocalDist(baseVerts[i] + mid * offsets[i]) >= minNonLocalClear) lo = mid;
                        else hi = mid;
                    }
                    alpha[i] = lo;
                }
            }
        }
    }

    // 5. Assemble closed manifold SubDCage + composite packedGroup + unconditional edgeBoundaryTag + clamped diagnostics
    SubDCage closed;
    const Detail::ResolvedRimConfig rimCfg = Detail::resolveRimConfig(opts);
    Detail::assembleThickenedCageAndDiagnostics(
        openCage, edgeMap, isBdy, baseVerts, vNormals, offsets, alpha, opts, rimCfg, closed, res);

    res.ok = closed.validate(res.stats, &res.errorMessage) && res.stats.isClosedManifold;
    if (res.ok) {
        res.closedCage = std::move(closed);
    } else if (res.errorMessage.empty()) {
        res.errorMessage = "Thickened SubDCage failed closed-manifold validation.";
    }
    res.thickenTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::SubDCore
