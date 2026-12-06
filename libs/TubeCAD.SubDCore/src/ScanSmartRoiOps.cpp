// libs/TubeCAD.SubDCore/src/ScanSmartRoiOps.cpp
// Layer 1 zero-copy Smart Scan ROI (Box, Lasso frustum, Plane Cut, CurvedSurfaceFlood planarityTol=inf)
// with selective Fill Pinholes vs Keep Selected Holes.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/SubDCore/ScanSmartRoiOps.h>
#include <TubeCAD/SubDCore/SubDCage.h>

#include "ScanRoiTopologyHelpers.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr uint64_t kLodThresholdTris = 2000000ULL;

inline uint64_t mix64(uint64_t x) noexcept
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

struct QuantPtKey {
    int64_t x = 0, y = 0, z = 0;
    bool operator==(const QuantPtKey& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct QuantPtKeyHash {
    size_t operator()(const QuantPtKey& k) const noexcept
    {
        uint64_t h = mix64(static_cast<uint64_t>(k.x));
        h = mix64(h ^ (static_cast<uint64_t>(k.y) * 0x9e3779b97f4a7c15ULL));
        return static_cast<size_t>(mix64(h ^ (static_cast<uint64_t>(k.z) * 0xbf58476d1ce4e5b9ULL)));
    }
};

bool pointInPolygon2D(const Eigen::Vector2d& pt, const std::vector<Eigen::Vector2d>& poly) noexcept
{
    const size_t n = poly.size();
    if (n < 3ULL) return false;
    bool inside = false;
    for (size_t i = 0, j = n - 1ULL; i < n; j = i++) {
        const double yi = poly[i].y(), yj = poly[j].y();
        const double xi = poly[i].x(), xj = poly[j].x();
        const bool intersect = ((yi > pt.y()) != (yj > pt.y())) &&
                               (pt.x() < (xj - xi) * (pt.y() - yi) / (yj - yi) + xi);
        if (intersect) inside = !inside;
    }
    return inside;
}

Eigen::Vector3d rawTriCentroid(const float* vdata, uint32_t ti) noexcept
{
    const float* p = vdata + static_cast<size_t>(ti) * 9ULL;
    return {
        (static_cast<double>(p[0]) + p[3] + p[6]) / 3.0,
        (static_cast<double>(p[1]) + p[4] + p[7]) / 3.0,
        (static_cast<double>(p[2]) + p[5] + p[8]) / 3.0
    };
}

Eigen::Vector3d rawTriNormal(const float* vdata, uint32_t ti) noexcept
{
    const float* p = vdata + static_cast<size_t>(ti) * 9ULL;
    const Eigen::Vector3d a(p[0], p[1], p[2]);
    const Eigen::Vector3d b(p[3], p[4], p[5]);
    const Eigen::Vector3d c(p[6], p[7], p[8]);
    const Eigen::Vector3d cr = (b - a).cross(c - a);
    const double l = cr.norm();
    if (l > 1e-12) return cr / l;
    return Eigen::Vector3d::Zero();
}

std::vector<uint32_t> selectByBox(const Scan::ImmutableRawMesh& raw,
                                  const Scan::ScanBvh& bvh,
                                  const Scan::BoundingBox3f& box)
{
    if (!box.valid) return {};
    std::vector<uint32_t> cands;
    bvh.queryBox(box, cands);
    const float* vdata = raw.vertexData();
    std::vector<uint32_t> out;
    out.reserve(cands.size());
    for (uint32_t ti : cands) {
        const Eigen::Vector3d c = rawTriCentroid(vdata, ti);
        if (c.x() >= box.min[0] && c.x() <= box.max[0] &&
            c.y() >= box.min[1] && c.y() <= box.max[1] &&
            c.z() >= box.min[2] && c.z() <= box.max[2]) {
            out.push_back(ti);
        }
    }
    return out;
}

std::vector<uint32_t> selectByLasso(const Scan::ImmutableRawMesh& raw,
                                    const Scan::ScanBvh& bvh,
                                    const LassoFrustum& lasso)
{
    if (lasso.polygon2D.size() < 3ULL) return {};
    if (!lasso.origin.allFinite() || !lasso.right.allFinite() || !lasso.up.allFinite() || !lasso.forward.allFinite()) {
        return {};
    }
    if (lasso.right.norm() <= 1e-12 || lasso.up.norm() <= 1e-12 || lasso.forward.norm() <= 1e-12) {
        return {};
    }
    const Eigen::Vector3d rAx = lasso.right.normalized();
    const Eigen::Vector3d uAx = lasso.up.normalized();
    const Eigen::Vector3d fAx = lasso.forward.normalized();
    const Eigen::Vector3d toCam = -fAx;
    const double minFacingCos = std::cos(std::clamp(lasso.maxFacingAngleDeg, 5.0, 89.5) * kDegToRad);

    // 2D bounding box of polygon for instant reject
    double minU = lasso.polygon2D[0].x(), maxU = minU;
    double minV = lasso.polygon2D[0].y(), maxV = minV;
    for (const auto& pt : lasso.polygon2D) {
        minU = std::min(minU, pt.x()); maxU = std::max(maxU, pt.x());
        minV = std::min(minV, pt.y()); maxV = std::max(maxV, pt.y());
    }

    std::vector<uint32_t> cands;
    if (lasso.broadphaseBox.valid) {
        bvh.queryBox(lasso.broadphaseBox, cands);
    } else {
        const uint64_t nTris = raw.triangleCount();
        cands.resize(static_cast<size_t>(nTris));
        for (uint64_t i = 0; i < nTris; ++i) cands[static_cast<size_t>(i)] = static_cast<uint32_t>(i);
    }

    const float* vdata = raw.vertexData();
    std::vector<uint32_t> out;
    out.reserve(cands.size() / 2ULL + 16ULL);
    for (uint32_t ti : cands) {
        const Eigen::Vector3d c = rawTriCentroid(vdata, ti);
        if (lasso.broadphaseBox.valid) {
            if (c.x() < lasso.broadphaseBox.min[0] || c.x() > lasso.broadphaseBox.max[0] ||
                c.y() < lasso.broadphaseBox.min[1] || c.y() > lasso.broadphaseBox.max[1] ||
                c.z() < lasso.broadphaseBox.min[2] || c.z() > lasso.broadphaseBox.max[2]) {
                continue;
            }
        }
        const Eigen::Vector3d d = c - lasso.origin;
        const double depth = d.dot(fAx);
        if (!lasso.orthographic && depth <= 1e-6) continue;
        const double invScale = lasso.orthographic ? 1.0 : (1.0 / depth);
        const double pu = d.dot(rAx) * invScale;
        const double pv = d.dot(uAx) * invScale;
        if (pu < minU || pu > maxU || pv < minV || pv > maxV) continue;
        if (!pointInPolygon2D({pu, pv}, lasso.polygon2D)) continue;

        if (lasso.antiBleedFrontOnly) {
            const Eigen::Vector3d tn = rawTriNormal(vdata, ti);
            Eigen::Vector3d viewToCam = toCam;
            if (!lasso.orthographic) {
                const Eigen::Vector3d toOrigin = lasso.origin - c;
                const double dist = toOrigin.norm();
                if (dist > 1e-9) viewToCam = toOrigin / dist;
            }
            if (tn.squaredNorm() < 0.5 || tn.dot(viewToCam) < minFacingCos) continue;
        }
        out.push_back(ti);
    }
    return out;
}

std::vector<uint32_t> selectByPlaneCut(const Scan::ImmutableRawMesh& raw,
                                       const Scan::ScanBvh& bvh,
                                       const PlaneCutSpec& spec)
{
    if (!spec.origin.allFinite() || !spec.normal.allFinite() || spec.normal.norm() <= 1e-12) return {};
    const Eigen::Vector3d n = spec.normal.normalized();

    std::vector<uint32_t> cands;
    if (spec.broadphaseBox.valid) {
        bvh.queryBox(spec.broadphaseBox, cands);
    } else {
        const uint64_t nTris = raw.triangleCount();
        cands.resize(static_cast<size_t>(nTris));
        for (uint64_t i = 0; i < nTris; ++i) cands[static_cast<size_t>(i)] = static_cast<uint32_t>(i);
    }

    const float* vdata = raw.vertexData();
    std::vector<uint32_t> out;
    out.reserve(cands.size() / 2ULL + 16ULL);
    for (uint32_t ti : cands) {
        const Eigen::Vector3d c = rawTriCentroid(vdata, ti);
        if ((c - spec.origin).dot(n) >= 0.0) out.push_back(ti);
    }
    return out;
}

// CurvedSurfaceFlood: BFS across welded triangle edges with planarityTol = +inf (dihedral angle only!)
std::vector<uint32_t> selectByCurvedFlood(const Scan::ImmutableRawMesh& raw,
                                          const Scan::ScanBvh& bvh,
                                          const CurvedFloodOptions& opts)
{
    uint32_t seedTri = opts.seedTriangleIndex;
    Eigen::Vector3d seedPos = opts.seedPoint;
    if (seedTri >= raw.triangleCount()) {
        Scan::ClosestPointHit hit;
        if (!bvh.closestPoint(opts.seedPoint, hit)) return {};
        seedTri = hit.triangleIndex;
        seedPos = hit.position;
    } else {
        seedPos = rawTriCentroid(raw.vertexData(), seedTri);
    }

    // Gather localized candidate triangles (zero-copy via BVH when searchBox or maxRadius is set)
    std::vector<uint32_t> cands;
    if (opts.searchBox.valid) {
        bvh.queryBox(opts.searchBox, cands);
    } else if (std::isfinite(opts.maxRadiusMm) && opts.maxRadiusMm > 0.0) {
        bvh.queryRadius(seedPos, opts.maxRadiusMm, cands);
    } else {
        const uint64_t nTris = raw.triangleCount();
        cands.resize(static_cast<size_t>(nTris));
        for (uint64_t i = 0; i < nTris; ++i) cands[static_cast<size_t>(i)] = static_cast<uint32_t>(i);
    }
    if (cands.empty()) return {};

    // Ensure seedTri is present in local candidate index
    std::unordered_map<uint32_t, uint32_t> rawToLocal;
    rawToLocal.reserve(cands.size() * 2ULL);
    for (size_t i = 0; i < cands.size(); ++i) rawToLocal[cands[i]] = static_cast<uint32_t>(i);
    if (!rawToLocal.count(seedTri)) {
        rawToLocal[seedTri] = static_cast<uint32_t>(cands.size());
        cands.push_back(seedTri);
    }
    const uint32_t localSeed = rawToLocal[seedTri];

    // Build local welded vertex & edge adjacency ONLY on cands (0 mutation on ImmutableRawMesh)
    const float* vdata = raw.vertexData();
    const double invTol = 1e4; // 1e-4 mm weld
    std::unordered_map<QuantPtKey, int, QuantPtKeyHash> vMap;
    vMap.reserve(cands.size());
    int nextVid = 0;
    auto weldVert = [&](float fx, float fy, float fz) -> int {
        const QuantPtKey k{
            static_cast<int64_t>(std::llround(static_cast<double>(fx) * invTol)),
            static_cast<int64_t>(std::llround(static_cast<double>(fy) * invTol)),
            static_cast<int64_t>(std::llround(static_cast<double>(fz) * invTol))
        };
        auto [it, ins] = vMap.emplace(k, nextVid);
        if (ins) nextVid++;
        return it->second;
    };

    const size_t nLoc = cands.size();
    std::vector<Eigen::Vector3d> triNormals(nLoc);
    std::vector<double> triAreas(nLoc, 0.0);
    std::vector<std::array<uint32_t, 3>> triNbrs(nLoc, {UINT32_MAX, UINT32_MAX, UINT32_MAX});
    std::unordered_map<uint64_t, std::pair<uint32_t, uint8_t>> edgeOwner;
    edgeOwner.reserve(nLoc * 2ULL);

    for (uint32_t li = 0; li < static_cast<uint32_t>(nLoc); ++li) {
        const uint32_t rti = cands[li];
        const float* vp = vdata + static_cast<size_t>(rti) * 9ULL;
        const Eigen::Vector3d a(vp[0], vp[1], vp[2]), b(vp[3], vp[4], vp[5]), c(vp[6], vp[7], vp[8]);
        const Eigen::Vector3d cr = (b - a).cross(c - a);
        const double cl = cr.norm();
        if (cl > 1e-12) { triNormals[li] = cr / cl; triAreas[li] = 0.5 * cl; }
        const int vIds[3] = {
            weldVert(vp[0], vp[1], vp[2]),
            weldVert(vp[3], vp[4], vp[5]),
            weldVert(vp[6], vp[7], vp[8])
        };
        for (uint8_t e = 0; e < 3; ++e) {
            const uint64_t ek = SubDCage::makeEdgeKey(vIds[e], vIds[(e + 1) % 3]);
            auto [it, ins] = edgeOwner.emplace(ek, std::make_pair(li, e));
            if (!ins && it->second.first != UINT32_MAX) {
                const uint32_t other = it->second.first;
                const uint8_t otherE = it->second.second;
                triNbrs[li][e] = other;
                triNbrs[other][otherE] = li;
                it->second.first = UINT32_MAX; // Mark non-manifold edge so flood never jumps non-manifold wings
            }
        }
    }

    // 2-pass edge-preserving bilateral normal filter: suppresses raw handheld scan micro-triangle noise
    // while strictly preserving real sharp mechanical ridges (> bilatCutDeg)!
    const double bilatCutCos = std::cos(std::min(42.0, std::max(opts.maxDihedralDeg * 1.75, 25.0)) * kDegToRad);
    std::vector<Eigen::Vector3d> nextN(nLoc);
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t li = 0; li < nLoc; ++li) {
            const Eigen::Vector3d& nc = triNormals[li];
            if (nc.squaredNorm() < 0.5) { nextN[li] = nc; continue; }
            Eigen::Vector3d acc = nc * std::max(triAreas[li], 1e-9);
            for (int e = 0; e < 3; ++e) {
                const uint32_t nb = triNbrs[li][static_cast<size_t>(e)];
                if (nb == UINT32_MAX) continue;
                const Eigen::Vector3d& nn = triNormals[nb];
                if (nn.squaredNorm() >= 0.5 && nc.dot(nn) >= bilatCutCos) {
                    acc += nn * std::max(triAreas[nb], 1e-9);
                }
            }
            const double al = acc.norm();
            nextN[li] = (al > 1e-12) ? (acc / al) : nc;
        }
        triNormals.swap(nextN);
    }

    const double minCosStep = std::cos(std::clamp(opts.maxDihedralDeg, 1.0, 89.0) * kDegToRad);
    const double maxR2 = std::isfinite(opts.maxRadiusMm) ? (opts.maxRadiusMm * opts.maxRadiusMm) : std::numeric_limits<double>::infinity();

    std::vector<uint8_t> visited(nLoc, 0);
    std::queue<uint32_t> q;
    visited[localSeed] = 1;
    q.push(localSeed);

    std::vector<uint32_t> selected;
    selected.reserve(std::min(nLoc, opts.maxTriangles));

    while (!q.empty() && selected.size() < opts.maxTriangles) {
        const uint32_t cur = q.front();
        q.pop();
        selected.push_back(cands[cur]);
        const Eigen::Vector3d& nCur = triNormals[cur];
        if (nCur.squaredNorm() < 0.5) continue;

        for (int e = 0; e < 3; ++e) {
            const uint32_t nb = triNbrs[cur][static_cast<size_t>(e)];
            if (nb == UINT32_MAX || visited[nb]) continue;
            const Eigen::Vector3d& nNb = triNormals[nb];
            if (nNb.squaredNorm() < 0.5) continue;
            // Pure step dihedral check (planarityTol = +infinity -> floods arbitrary curved fairings!)
            if (nCur.dot(nNb) < minCosStep) continue;
            if (std::isfinite(maxR2)) {
                const Eigen::Vector3d cNb = rawTriCentroid(vdata, cands[nb]);
                if ((cNb - seedPos).squaredNorm() > maxR2) continue;
            }
            visited[nb] = 1;
            q.push(nb);
        }
    }
    return selected;
}

std::vector<float> extractTriangleSoupZeroCopy(const Scan::ImmutableRawMesh& raw,
                                               const std::vector<uint32_t>& triIndices)
{
    const float* vdata = raw.vertexData();
    std::vector<float> soup;
    soup.reserve(triIndices.size() * 9ULL);
    for (uint32_t ti : triIndices) {
        const float* vp = vdata + static_cast<size_t>(ti) * 9ULL;
        soup.insert(soup.end(), vp, vp + 9);
    }
    return soup;
}

SmartRoiResult runSmartRoiPipeline(const Scan::ImmutableRawMesh& raw,
                                   const Scan::ScanBvh& bvh,
                                   const SmartRoiOptions& opts,
                                   bool performFillAndFinalize)
{
    const auto t0 = std::chrono::steady_clock::now();
    SmartRoiResult res;
    res.infoScanLodActive = (raw.triangleCount() > kLodThresholdTris);

    if (raw.empty() || bvh.empty()) {
        res.diagnosticCode = "ERR_ROI_EMPTY_OR_DEGENERATE";
        res.errorMessage = "ERR_ROI_EMPTY_OR_DEGENERATE: raw scan mesh or BVH is empty.";
        return res;
    }

    const std::vector<uint32_t> rawTris = ScanSmartRoiOps::selectRawTriangles(raw, bvh, opts);
    res.selectedRawTriangleCount = rawTris.size();
    if (rawTris.empty()) {
        res.diagnosticCode = "ERR_ROI_EMPTY_OR_DEGENERATE";
        res.errorMessage = "ERR_ROI_EMPTY_OR_DEGENERATE: ROI selection matched zero triangles.";
        return res;
    }

    const std::vector<float> soup = extractTriangleSoupZeroCopy(raw, rawTris);

    // Run base topology clean WITHOUT auto-filling pinholes yet so we can separate Keep Holes vs Pinholes
    RoiCleanOptions cleanNoFill = opts.cleanOpts;
    cleanNoFill.fillPinholes = false;
    RoiCleanResult baseClean = ScanRoiMeshCleaner::cleanTriangleSoup(soup, cleanNoFill);
    if (!baseClean.ok || baseClean.mesh.empty()) {
        res.diagnosticCode = "ERR_ROI_EMPTY_OR_DEGENERATE";
        res.errorMessage = "ERR_ROI_EMPTY_OR_DEGENERATE: " + baseClean.errorMessage;
        return res;
    }

    auto& V = baseClean.mesh.vertices;
    auto& T = baseClean.mesh.triangles;

    size_t bdyEdgeCount = 0;
    const auto loops = Detail::extractDirectedBoundaryLoops(V, T, bdyEdgeCount);

    // Identify outer perimeter loop (longest perimeter) and build stable list of interior hole loops
    size_t outerIdx = 0;
    for (size_t i = 1; i < loops.size(); ++i) {
        if (loops[i].perimeterMm > loops[outerIdx].perimeterMm) outerIdx = i;
    }

    std::vector<size_t> interiorLoopIndices;
    for (size_t i = 0; i < loops.size(); ++i) {
        if (loops.size() > 1ULL && i == outerIdx) continue;
        if (loops.size() == 1ULL) continue; // Only outer border, 0 interior holes
        interiorLoopIndices.push_back(i);
    }

    // Sort interior holes deterministically by descending perimeter so loopIds are 100% stable
    std::sort(interiorLoopIndices.begin(), interiorLoopIndices.end(), [&](size_t a, size_t b) {
        return loops[a].perimeterMm > loops[b].perimeterMm;
    });

    const std::unordered_set<int> keepIds(opts.keepHoleLoopIds.begin(), opts.keepHoleLoopIds.end());
    const double matchR2 = opts.keepHoleMatchRadiusMm * opts.keepHoleMatchRadiusMm;

    res.detectedHoles.reserve(interiorLoopIndices.size());
    baseClean.mesh.interiorHoleRimPoints.clear();

    size_t filledTrisAdded = 0;
    for (size_t rank = 0; rank < interiorLoopIndices.size(); ++rank) {
        const auto& lp = loops[interiorLoopIndices[rank]];
        DetectedHoleLoop dh;
        dh.loopId = static_cast<int>(rank);
        dh.orderedVerts = lp.orderedVerts;
        dh.perimeterMm = lp.perimeterMm;
        dh.equivDiameterMm = lp.perimeterMm / kPi;
        for (int vi : lp.orderedVerts) dh.centroid += V[static_cast<size_t>(vi)];
        if (!lp.orderedVerts.empty()) dh.centroid /= static_cast<double>(lp.orderedVerts.size());
        dh.isPinhole = (static_cast<int>(lp.orderedVerts.size()) <= opts.cleanOpts.maxPinholeBoundaryEdges);

        bool mustKeep = keepIds.count(dh.loopId) > 0;
        if (!mustKeep && opts.preserveNonPinholeHoles && !dh.isPinhole) {
            mustKeep = true;
        }
        if (!mustKeep) {
            for (const auto& pt : opts.keepHoleNearPoints) {
                if ((dh.centroid - pt).squaredNorm() <= matchR2) { mustKeep = true; break; }
            }
        }

        if (!performFillAndFinalize || mustKeep || !opts.cleanOpts.fillPinholes || !dh.isPinhole) {
            dh.preserved = mustKeep || !dh.isPinhole || !opts.cleanOpts.fillPinholes;
            if (dh.preserved) {
                res.preservedHoleLoopCount++;
                const auto& lv = lp.orderedVerts;
                for (size_t k = 0; k < lv.size(); ++k) {
                    const auto& p0 = V[static_cast<size_t>(lv[k])];
                    const auto& p1 = V[static_cast<size_t>(lv[(k + 1ULL) % lv.size()])];
                    baseClean.mesh.interiorHoleRimPoints.push_back(p0);
                    baseClean.mesh.interiorHoleRimPoints.push_back(0.5 * (p0 + p1));
                }
            }
        } else {
            // Fill small pinhole loop (<= maxPinholeBoundaryEdges and NOT in keepHoleLoopIds)
            const auto& lv = lp.orderedVerts;
            std::unordered_set<int> uniq(lv.begin(), lv.end());
            if (uniq.size() == lv.size() && lv.size() >= 3ULL) {
                if (lv.size() == 3ULL) {
                    const double area2 = (V[static_cast<size_t>(lv[1])] - V[static_cast<size_t>(lv[0])])
                        .cross(V[static_cast<size_t>(lv[2])] - V[static_cast<size_t>(lv[0])]).norm();
                    if (area2 > 2e-10) {
                        T.push_back({lv[0], lv[1], lv[2]});
                        res.pinholesFilledCount++;
                        filledTrisAdded++;
                    }
                } else {
                    const int cid = static_cast<int>(V.size());
                    V.push_back(dh.centroid);
                    for (size_t k = 0; k < lv.size(); ++k) {
                        T.push_back({cid, lv[k], lv[(k + 1ULL) % lv.size()]});
                    }
                    res.pinholesFilledCount++;
                    filledTrisAdded += lv.size();
                }
            }
        }
        res.detectedHoles.push_back(std::move(dh));
    }

    if (res.pinholesFilledCount > 0) {
        Detail::compactTriMeshVertices(V, T);
        baseClean.pinholesFilled = res.pinholesFilledCount;
        baseClean.pinholeFillTrianglesAdded = filledTrisAdded;
        baseClean.pinchVerticesAfter = Detail::countPinchVertices(V.size(), T);
        const auto postLoops = Detail::extractDirectedBoundaryLoops(V, T, baseClean.boundaryEdgeCount);
        baseClean.boundaryLoopCount = postLoops.size();
    }

    if (res.preservedHoleLoopCount > 0) {
        res.infoHolesPreserved = true;
        res.diagnosticCode = "INFO_HOLES_PRESERVED";
    }

    res.mesh = std::move(baseClean.mesh);
    res.cleanStats = std::move(baseClean);
    res.ok = !res.mesh.empty() && res.cleanStats.nonManifoldEdgesAfter == 0ULL;
    res.totalTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace

std::vector<uint32_t> ScanSmartRoiOps::selectRawTriangles(const Scan::ImmutableRawMesh& raw,
                                                          const Scan::ScanBvh& bvh,
                                                          const SmartRoiOptions& opts)
{
    if (raw.empty() || bvh.empty()) return {};
    switch (opts.mode) {
    case SmartRoiMode::Box:
        return selectByBox(raw, bvh, opts.box);
    case SmartRoiMode::Lasso:
        return selectByLasso(raw, bvh, opts.lasso);
    case SmartRoiMode::PlaneCut:
        return selectByPlaneCut(raw, bvh, opts.planeCut);
    case SmartRoiMode::CurvedSurfaceFlood:
        return selectByCurvedFlood(raw, bvh, opts.curvedFlood);
    }
    return {};
}

SmartRoiResult ScanSmartRoiOps::analyzeHoles(const Scan::ImmutableRawMesh& raw,
                                             const Scan::ScanBvh& bvh,
                                             const SmartRoiOptions& opts)
{
    return runSmartRoiPipeline(raw, bvh, opts, false);
}

SmartRoiResult ScanSmartRoiOps::extractAndClean(const Scan::ImmutableRawMesh& raw,
                                                const Scan::ScanBvh& bvh,
                                                const SmartRoiOptions& opts)
{
    return runSmartRoiPipeline(raw, bvh, opts, true);
}

} // namespace TubeCAD::SubDCore
