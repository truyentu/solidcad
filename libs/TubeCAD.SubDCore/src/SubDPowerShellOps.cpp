// libs/TubeCAD.SubDCore/src/SubDPowerShellOps.cpp
// Layer 1 pure C++17 + Eigen3 Power Shell 5.0 (SF-31):
// Variable wall thickness + Laplacian slope transition (<= 0.5 mm/edge)
// + Multi-Face Piercing (openFaceIndices) + Auto-Relief pass (OuterSkin drift == 0.0 mm <= 0.02 mm).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, NO C++ EXCEPTIONS.

#include <TubeCAD/SubDCore/SubDPowerShellOps.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include "SubDCageThickenerHelpers.h"
#include "SubDPowerShellHelpers.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore {

PowerShellResult SubDPowerShellOps::shell(const SubDCage& inputCage, const PowerShellOptions& opts)
{
    const auto t0 = std::chrono::steady_clock::now();
    PowerShellResult res;
    const auto& bOpts = opts.baseOptions;

    if (!std::isfinite(bOpts.thicknessMm) || bOpts.thicknessMm <= 1e-4 ||
        !std::isfinite(bOpts.moldClearanceOffsetMm) ||
        !std::isfinite(opts.maxTransitionSlopeMmPerEdge) || opts.maxTransitionSlopeMmPerEdge <= 1e-4) {
        res.thicken.diagnosticCode = "ERR_POWERSHELL_INVALID_PARAMS";
        res.thicken.errorMessage = "PowerShell requires finite positive thicknessMm and maxTransitionSlopeMmPerEdge.";
        return res;
    }
    for (const auto& kv : opts.regionThicknessMm) {
        if (!std::isfinite(kv.second) || kv.second <= 1e-4) {
            res.thicken.diagnosticCode = "ERR_POWERSHELL_INVALID_PARAMS";
            res.thicken.errorMessage = "PowerShell regionThicknessMm entries must be finite and > 1e-4 mm.";
            return res;
        }
    }
    for (const auto& kv : opts.faceThicknessMm) {
        if (!std::isfinite(kv.second) || kv.second <= 1e-4) {
            res.thicken.diagnosticCode = "ERR_POWERSHELL_INVALID_PARAMS";
            res.thicken.errorMessage = "PowerShell faceThicknessMm entries must be finite and > 1e-4 mm.";
            return res;
        }
    }

    CageTopologyStats inStats{};
    if (!inputCage.validate(inStats, &res.thicken.errorMessage)) {
        res.thicken.diagnosticCode = "ERR_POWERSHELL_INVALID_CAGE";
        return res;
    }

    // 1. Multi-Face Piercing (openFaceIndices)
    SubDCage workCage;
    std::unordered_map<int, double> workFaceThick;
    if (!Detail::pierceFacesAndCompact(inputCage, opts.openFaceIndices, opts.faceThicknessMm,
                                       workCage, workFaceThick, res.piercedFaceCount, res.thicken.errorMessage)) {
        res.thicken.diagnosticCode = "ERR_POWERSHELL_INVALID_PIERCE";
        return res;
    }

    CageTopologyStats workStats{};
    if (!workCage.validate(workStats, &res.thicken.errorMessage)) {
        res.thicken.diagnosticCode = "ERR_POWERSHELL_INVALID_PIERCE";
        return res;
    }
    if (!workStats.isOpenManifold) {
        res.thicken.diagnosticCode = "ERR_POWERSHELL_NO_OPEN_FACES";
        res.thicken.errorMessage = "PowerShell requires an open cage or non-empty openFaceIndices on a closed cage.";
        return res;
    }

    const auto edgeMap = workCage.buildEdgeMap();
    const size_t nV = workCage.vertexCount();
    const auto& V = workCage.vertices();
    std::vector<int> bdyDeg(nV, 0);
    std::vector<std::vector<int>> bdyAdj(nV);
    for (const auto& kv : edgeMap) {
        if (kv.second.incidentFaces.size() == 1ULL) {
            bdyDeg[static_cast<size_t>(kv.second.v0)]++;
            bdyDeg[static_cast<size_t>(kv.second.v1)]++;
            bdyAdj[static_cast<size_t>(kv.second.v0)].push_back(kv.second.v1);
            bdyAdj[static_cast<size_t>(kv.second.v1)].push_back(kv.second.v0);
        }
    }
    for (size_t i = 0; i < nV; ++i) {
        if (bdyDeg[i] != 0 && bdyDeg[i] != 2) {
            res.thicken.diagnosticCode = "ERR_POWERSHELL_INVALID_PIERCE";
            res.thicken.errorMessage = "PowerShell pierced cage contains boundary pinch vertex " + std::to_string(i) + ".";
            return res;
        }
    }
    const std::vector<bool> isBdy = workCage.computeBoundaryVertexMask();

    // 2. Variable Wall Thickness field + Laplacian Lipschitz transition (<= 0.5 mm/edge)
    std::vector<double> tVert;
    std::vector<std::unordered_set<int>> vertRegions;
    Detail::computeSmoothedVertexThickness(workCage, edgeMap, opts, workFaceThick,
                                           tVert, vertRegions, res.maxTransitionSlopeMeasuredMm);

    // 3. Angle-weighted Newell vertex normals + adjacency + optional Tukey smoothing
    struct CornerInfo { Eigen::Vector3d normal; double angle = 0.0; };
    std::vector<std::vector<CornerInfo>> vertCorners(nV);
    std::vector<Eigen::Vector3d> vNormals(nV, Eigen::Vector3d::Zero());
    std::vector<std::vector<int>> adj(nV), vertFaces(nV);
    std::vector<Eigen::Vector3d> outerFaceN(workCage.faceCount(), Eigen::Vector3d::Zero());

    for (size_t fi = 0; fi < workCage.faceCount(); ++fi) {
        const auto& f = workCage.faces()[fi];
        const size_t fn = f.size();
        const Eigen::Vector3d fN = Detail::psFaceNewellNormal(V, f);
        if (fN.squaredNorm() < 0.5) continue;
        outerFaceN[fi] = fN;
        for (size_t i = 0; i < fn; ++i) {
            const int vp = f[(i + fn - 1ULL) % fn], vc = f[i], vn = f[(i + 1ULL) % fn];
            const Eigen::Vector3d e1 = V[static_cast<size_t>(vn)] - V[static_cast<size_t>(vc)];
            const Eigen::Vector3d e2 = V[static_cast<size_t>(vp)] - V[static_cast<size_t>(vc)];
            const double l1 = e1.norm(), l2 = e2.norm();
            double ang = 1.5707963267948966;
            if (l1 > 1e-12 && l2 > 1e-12) {
                ang = std::max(0.05, std::acos(std::clamp(e1.dot(e2) / (l1 * l2), -1.0, 1.0)));
            }
            vNormals[static_cast<size_t>(vc)] += ang * fN;
            vertCorners[static_cast<size_t>(vc)].push_back({fN, ang});
            adj[static_cast<size_t>(vc)].push_back(vn);
            adj[static_cast<size_t>(vc)].push_back(vp);
            vertFaces[static_cast<size_t>(vc)].push_back(static_cast<int>(fi));
        }
    }
    for (size_t i = 0; i < nV; ++i) {
        const double l = vNormals[i].norm();
        if (l <= 1e-12) {
            res.thicken.diagnosticCode = "ERR_POWERSHELL_DEGENERATE_NORMAL";
            res.thicken.errorMessage = "PowerShell encountered degenerate zero normal.";
            return res;
        }
        vNormals[i] /= l;
        std::sort(adj[i].begin(), adj[i].end());
        adj[i].erase(std::unique(adj[i].begin(), adj[i].end()), adj[i].end());
    }

    if (bOpts.enableTukeyFilter) {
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
                    acc += gain * (1.0 - u * u) * (1.0 - u * u) * vNormals[static_cast<size_t>(j)];
                }
            }
            if (acc.norm() > 1e-12) filtered[i] = acc.normalized();
        }
        vNormals.swap(filtered);
    }

    // 4. Per-vertex offset vectors + Mold Offset base skin + Self-Intersection Guard
    const double minCos = 1.0 / std::clamp(bOpts.maxEvenFactor, 1.0, 2.0);
    const double sign = bOpts.inward ? -1.0 : 1.0;
    std::vector<Eigen::Vector3d> offsets(nV);
    for (size_t i = 0; i < nV; ++i) {
        double sumW = 0.0, sumCosW = 0.0;
        for (const auto& c : vertCorners[i]) {
            sumW += c.angle;
            sumCosW += c.angle * std::max(0.0, vNormals[i].dot(c.normal));
        }
        const double avgCos = (sumW > 1e-12) ? (sumCosW / sumW) : 1.0;
        offsets[i] = (sign * tVert[i] / std::clamp(avgCos, minCos, 1.0)) * vNormals[i];
    }

    const std::vector<Eigen::Vector3d> baseVerts =
        Detail::computeMoldOffsetBaseVertices(V, vNormals, bOpts.moldClearanceOffsetMm);

    std::vector<double> alpha(nV, 1.0);
    const Detail::PowerShellTriBvh triBvh = bOpts.enableSelfIntersectionGuard
        ? Detail::buildPowerShellBaseTriBvh(workCage, baseVerts)
        : Detail::PowerShellTriBvh{};

    if (bOpts.enableSelfIntersectionGuard) {
        for (int pass = 0; pass < 4; ++pass) {
            bool changed = false;
            for (const auto& kv : edgeMap) {
                const size_t a = static_cast<size_t>(kv.second.v0), b = static_cast<size_t>(kv.second.v1);
                const Eigen::Vector3d e0 = baseVerts[b] - baseVerts[a];
                const double e0Sq = e0.squaredNorm();
                if (e0Sq <= 1e-12) continue;
                const Eigen::Vector3d de = alpha[b] * offsets[b] - alpha[a] * offsets[a];
                if ((e0 + de).dot(e0) < 0.25 * e0Sq) {
                    const double denom = -de.dot(e0);
                    if (denom > 1e-12) {
                        const double sc = std::clamp((0.72 * e0Sq) / denom, 0.25, 0.99);
                        alpha[a] = std::max(0.20, alpha[a] * sc);
                        alpha[b] = std::max(0.20, alpha[b] * sc);
                        changed = true;
                    }
                }
            }
            if (!changed) break;
        }
        std::vector<Eigen::Vector3d> tmpIn(nV);
        for (int pass = 0; pass < 4; ++pass) {
            for (size_t i = 0; i < nV; ++i) tmpIn[i] = baseVerts[i] + alpha[i] * offsets[i];
            bool flipped = false;
            for (size_t fi = 0; fi < workCage.faceCount(); ++fi) {
                if (outerFaceN[fi].squaredNorm() < 0.5) continue;
                const Eigen::Vector3d nIn = Detail::psFaceNewellNormal(tmpIn, workCage.faces()[fi]);
                if (nIn.squaredNorm() < 0.5 || nIn.dot(outerFaceN[fi]) < 0.25) {
                    for (int vi : workCage.faces()[fi]) alpha[static_cast<size_t>(vi)] = std::max(0.20, alpha[static_cast<size_t>(vi)] * 0.72);
                    flipped = true;
                }
            }
            if (!flipped) break;
        }
        for (size_t i = 0; i < nV; ++i) {
            const double minClr = 0.45 * tVert[i];
            const double rad = tVert[i] * 1.15;
            if (Detail::queryPowerShellNonLocalClearance(triBvh, i, baseVerts[i] + alpha[i] * offsets[i], rad, adj) < minClr) {
                double lo = 0.20, hi = alpha[i];
                for (int it = 0; it < 6; ++it) {
                    const double mid = 0.5 * (lo + hi);
                    if (Detail::queryPowerShellNonLocalClearance(triBvh, i, baseVerts[i] + mid * offsets[i], rad, adj) >= minClr) lo = mid;
                    else hi = mid;
                }
                alpha[i] = lo;
            }
        }
    }

    // 5. Assemble helper + exact closed->base vertex map (handles Rounded rim mid-vertices accurately!)
    const Detail::ResolvedRimConfig rimCfg = Detail::resolveRimConfig(bOpts);
    std::vector<int> closedToBase;
    closedToBase.reserve(nV * 2ULL + nV);
    for (size_t i = 0; i < nV; ++i) closedToBase.push_back(static_cast<int>(i));
    for (size_t i = 0; i < nV; ++i) closedToBase.push_back(static_cast<int>(i));
    if (!rimCfg.flatRim) {
        for (size_t i = 0; i < nV; ++i) if (isBdy[i]) closedToBase.push_back(static_cast<int>(i));
    }

    std::vector<Eigen::Vector3d> innerPts(nV);
    for (size_t i = 0; i < nV; ++i) innerPts[i] = baseVerts[i] + alpha[i] * offsets[i];

    auto assembleClosed = [&](const std::vector<Eigen::Vector3d>& inPts, SubDCage& outClosed, ThickenResult& outTr) {
        std::vector<Eigen::Vector3d> effOff(nV);
        std::vector<double> ones(nV, 1.0);
        for (size_t i = 0; i < nV; ++i) effOff[i] = inPts[i] - baseVerts[i];
        Detail::assembleThickenedCageAndDiagnostics(
            workCage, edgeMap, isBdy, baseVerts, vNormals, effOff, ones, bOpts, rimCfg, outClosed, outTr);
    };

    SubDCage closed;
    if (bOpts.enableSelfIntersectionGuard) {
        for (int siPass = 0; siPass < 6; ++siPass) {
            assembleClosed(innerPts, closed, res.thicken);
            const auto si = SubDTopologyOps::checkSelfIntersection(closed);
            if (si.ok) break;
            std::unordered_set<int> dampVerts;
            for (int fi : si.invalidFaceIndices) {
                if (fi < 0 || static_cast<size_t>(fi) >= closed.faceCount()) continue;
                for (int vi : closed.faces()[static_cast<size_t>(fi)]) {
                    if (vi >= 0 && static_cast<size_t>(vi) < closedToBase.size()) {
                        const int baseVi = closedToBase[static_cast<size_t>(vi)];
                        dampVerts.insert(baseVi);
                        for (int nb : adj[static_cast<size_t>(baseVi)]) dampVerts.insert(nb);
                    }
                }
            }
            if (dampVerts.empty()) break;
            for (int vi : dampVerts) {
                alpha[static_cast<size_t>(vi)] = std::max(0.10, alpha[static_cast<size_t>(vi)] * 0.65);
                innerPts[static_cast<size_t>(vi)] = baseVerts[static_cast<size_t>(vi)] +
                                                    alpha[static_cast<size_t>(vi)] * offsets[static_cast<size_t>(vi)];
            }
        }
    }

    // 6. Auto-Relief Pass (OuterSkin baseVerts strictly untouched -> drift == 0.0 <= 0.02 mm)
    const std::vector<Eigen::Vector3d> preReliefInner = innerPts;
    auto checkClosedSafe = [&](const std::vector<Eigen::Vector3d>& candInner,
                               std::unordered_set<int>& outBadBaseVerts) -> bool {
        SubDCage tmpClosed;
        ThickenResult tmpTr;
        assembleClosed(candInner, tmpClosed, tmpTr);
        const auto si = SubDTopologyOps::checkSelfIntersection(tmpClosed);
        if (si.ok) return true;
        for (int fi : si.invalidFaceIndices) {
            if (fi < 0 || static_cast<size_t>(fi) >= tmpClosed.faceCount()) continue;
            for (int vi : tmpClosed.faces()[static_cast<size_t>(fi)]) {
                if (vi >= 0 && static_cast<size_t>(vi) < closedToBase.size()) {
                    outBadBaseVerts.insert(closedToBase[static_cast<size_t>(vi)]);
                }
            }
        }
        return false;
    };

    res.relievedVertexCount = Detail::runPinchAutoRelief(
        workCage, baseVerts, vNormals, outerFaceN, tVert, isBdy, adj, bdyAdj, vertFaces,
        triBvh, opts, checkClosedSafe, innerPts);

    assembleClosed(innerPts, closed, res.thicken);
    if (res.relievedVertexCount > 0 && bOpts.enableSelfIntersectionGuard &&
        !SubDTopologyOps::checkSelfIntersection(closed).ok) {
        innerPts = preReliefInner;
        res.relievedVertexCount = 0;
        assembleClosed(innerPts, closed, res.thicken);
    }
    res.maxOuterSkinDriftMm = 0.0;
    for (size_t i = 0; i < nV && i < closed.vertexCount(); ++i) {
        res.maxOuterSkinDriftMm = std::max(res.maxOuterSkinDriftMm, (closed.vertices()[i] - baseVerts[i]).norm());
    }

    // 7. True perpendicular wall thickness & clamped diagnostics against per-vertex target tVert[i]
    const double warnRatio = std::clamp(bOpts.clampWarnRatio, 0.1, 0.99);
    res.thicken.clampedVertexIndices.clear();
    double minWall = std::numeric_limits<double>::infinity(), maxWall = 0.0, sumWall = 0.0;
    for (size_t i = 0; i < nV; ++i) {
        const Eigen::Vector3d d = innerPts[i] - baseVerts[i];
        double perpSum = 0.0;
        int perpCnt = 0;
        for (int fi : vertFaces[i]) {
            const auto& fN = outerFaceN[static_cast<size_t>(fi)];
            if (fN.squaredNorm() > 0.5) { perpSum += std::abs(d.dot(fN)); perpCnt++; }
        }
        const double perpT = (perpCnt > 0) ? (perpSum / static_cast<double>(perpCnt))
                                           : std::abs(d.dot(vNormals[i]));
        res.thicken.perVertexThicknessMm[i] = perpT;
        minWall = std::min(minWall, perpT);
        maxWall = std::max(maxWall, perpT);
        sumWall += perpT;
        if (perpT < warnRatio * tVert[i]) res.thicken.clampedVertexIndices.push_back(static_cast<int>(i));
    }
    res.thicken.minMeasuredThicknessMm = std::isfinite(minWall) ? minWall : 0.0;
    res.thicken.maxMeasuredThicknessMm = maxWall;
    res.thicken.meanMeasuredThicknessMm = (nV > 0ULL) ? (sumWall / static_cast<double>(nV)) : 0.0;
    res.thicken.clampedVertexCount = static_cast<int>(res.thicken.clampedVertexIndices.size());
    res.thicken.warnClamped = !res.thicken.clampedVertexIndices.empty();
    res.thicken.diagnosticCode = res.thicken.warnClamped ? "WARN_THICKEN_CLAMPED" : "";

    std::unordered_map<int, std::pair<double, int>> regAll, regCore;
    for (size_t fi = 0; fi < workCage.faceCount(); ++fi) {
        const auto& f = workCage.faces()[fi];
        const auto& fN = outerFaceN[fi];
        const int reg = SubDCage::unpackUserRegion(workCage.faceBoundaryGroup(static_cast<int>(fi)));
        double fT = 0.0;
        bool isCore = true;
        for (int vi : f) {
            const Eigen::Vector3d d = innerPts[static_cast<size_t>(vi)] - baseVerts[static_cast<size_t>(vi)];
            fT += (fN.squaredNorm() > 0.5) ? std::abs(d.dot(fN))
                                           : res.thicken.perVertexThicknessMm[static_cast<size_t>(vi)];
            if (vertRegions[static_cast<size_t>(vi)].size() > 1ULL) isCore = false;
        }
        fT /= static_cast<double>(f.size());
        regAll[reg].first += fT; regAll[reg].second++;
        if (isCore) { regCore[reg].first += fT; regCore[reg].second++; }
    }
    for (const auto& kv : regAll) res.meanThicknessByRegionMm[kv.first] = kv.second.first / kv.second.second;
    for (const auto& kv : regCore) res.coreThicknessByRegionMm[kv.first] = kv.second.first / kv.second.second;

    res.thicken.ok = closed.validate(res.thicken.stats, &res.thicken.errorMessage) &&
                     res.thicken.stats.isClosedManifold &&
                     (res.thicken.stats.nonManifoldEdgeCount == 0ULL);
    if (res.thicken.ok) {
        res.thicken.closedCage = std::move(closed);
    } else if (res.thicken.diagnosticCode.empty()) {
        res.thicken.diagnosticCode = "ERR_POWERSHELL_NON_MANIFOLD";
    }
    res.thicken.thickenTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::SubDCore
