// libs/TubeCAD.SubDCore/src/SubDTopoCreaseFlattenCheck.cpp
// Layer 1 Sub-D crease brush, Auto-Fade Dart Tips (10->3->1->0), FlattenToPlane (<=0.01 mm) & PaintRelax.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Eigenvalues>
#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

Eigen::Vector3d computeFaceNewell(const std::vector<Eigen::Vector3d>& V, const std::vector<int>& f)
{
    Eigen::Vector3d n = Eigen::Vector3d::Zero();
    for (size_t i = 0; i < f.size(); ++i) {
        const auto& a = V[static_cast<size_t>(f[i])];
        const auto& b = V[static_cast<size_t>(f[(i + 1ULL) % f.size()])];
        n.x() += (a.y() - b.y()) * (a.z() + b.z());
        n.y() += (a.z() - b.z()) * (a.x() + b.x());
        n.z() += (a.x() - b.x()) * (a.y() + b.y());
    }
    const double l = n.norm();
    if (l > 1e-12) return n / l;
    return Eigen::Vector3d::Zero();
}

} // namespace

TopoOpResult SubDTopologyOps::paintCrease(SubDCage& cage,
                                          const std::vector<EdgePair>& edges,
                                          double creasePercent,
                                          bool autoFade)
{
    TopoOpResult res;
    if (cage.empty() || edges.empty() || !std::isfinite(creasePercent)) {
        res.errorMessage = "paintCrease: empty cage/edges or non-finite creasePercent.";
        return res;
    }

    const double sharpness = std::clamp(creasePercent, 0.0, 100.0) * 0.1;
    const auto edgeMap = cage.buildEdgeMap();
    for (const auto& ep : edges) {
        if (edgeMap.find(SubDCage::makeEdgeKey(ep.first, ep.second)) == edgeMap.end()) continue;
        cage.setEdgeCrease(ep.first, ep.second, sharpness);
        res.createdEdges.push_back(ep);
    }

    if (autoFade) {
        const TopoOpResult fadeRes = autoFadeDartTips(cage);
        res.fadedDartTipCount = fadeRes.fadedDartTipCount;
    }

    res.ok = true;
    return res;
}

TopoOpResult SubDTopologyOps::autoFadeDartTips(SubDCage& cage, const AutoFadeDartOptions& opts)
{
    TopoOpResult res;
    if (cage.empty()) return res;

    const auto isBdyVert = cage.computeBoundaryVertexMask();
    const auto edgeMap = cage.buildEdgeMap();

    // Build adjacency of strong crease edges (sharpness >= minTipSharpness)
    struct CreaseEdge {
        int a = -1;
        int b = -1;
        double sharpness = 0.0;
    };
    std::vector<CreaseEdge> strongEdges;
    std::unordered_map<int, std::vector<size_t>> vToCrease;
    for (const auto& kv : cage.edgeCreases()) {
        if (kv.second < opts.minTipSharpness) continue;
        if (edgeMap.find(kv.first) == edgeMap.end()) continue;
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        const size_t idx = strongEdges.size();
        strongEdges.push_back({a, b, kv.second});
        vToCrease[a].push_back(idx);
        vToCrease[b].push_back(idx);
    }

    // Track per-edge target faded sharpness (use minimum if two dart tips meet on a short chain)
    std::vector<double> targetSharp(strongEdges.size(), -1.0);
    auto setMinSharp = [&](size_t eIdx, double s) {
        if (targetSharp[eIdx] < 0.0 || s < targetSharp[eIdx]) targetSharp[eIdx] = s;
    };

    // Identify every interior RULE_DART vertex (degree == 1 in strong crease graph & NOT on open boundary)
    for (const auto& kv : vToCrease) {
        const int tipV = kv.first;
        if (kv.second.size() != 1ULL) continue;
        if (opts.fadePreserveBoundaryEnds && isBdyVert[static_cast<size_t>(tipV)]) continue;

        res.fadedDartTipCount++;

        // Walk up to 2 edges inward from tipV along the degree-2 crease chain
        const size_t e0 = kv.second[0];
        const int v1 = (strongEdges[e0].a == tipV) ? strongEdges[e0].b : strongEdges[e0].a;
        const auto& inc1 = vToCrease[v1];

        // Single isolated interior crease edge (both ends degree 1 & interior) -> soft semi-sharp 3.0
        if (inc1.size() == 1ULL && (!opts.fadePreserveBoundaryEnds || !isBdyVert[static_cast<size_t>(v1)])) {
            setMinSharp(e0, opts.singleEdgeSharpness);
            continue;
        }

        // Fade tip edge to tipSharpness (1.0)
        setMinSharp(e0, opts.tipSharpness);

        // If chain continues cleanly through v1 (deg == 2), check next edge e1
        if (inc1.size() == 2ULL) {
            const size_t e1 = (inc1[0] == e0) ? inc1[1] : inc1[0];
            const int v2 = (strongEdges[e1].a == v1) ? strongEdges[e1].b : strongEdges[e1].a;
            const bool v2IsPreservedBdy = opts.fadePreserveBoundaryEnds && isBdyVert[static_cast<size_t>(v2)];
            // Only fade step-1 edge (to 3.0) if v2 is NOT a preserved boundary end
            if (!v2IsPreservedBdy) {
                setMinSharp(e1, opts.step1Sharpness);
            }
        }
    }

    for (size_t i = 0; i < strongEdges.size(); ++i) {
        if (targetSharp[i] >= 0.0) {
            cage.setEdgeCrease(strongEdges[i].a, strongEdges[i].b, targetSharp[i]);
        }
    }

    res.ok = true;
    return res;
}

FlattenResult SubDTopologyOps::flattenToPlane(SubDCage& cage,
                                              const std::vector<int>& faceIndices,
                                              const FlattenOptions& opts)
{
    FlattenResult res;
    if (cage.empty() || faceIndices.empty()) {
        res.errorMessage = "flattenToPlane: empty cage or face selection.";
        return res;
    }

    const int nF = static_cast<int>(cage.faceCount());
    std::unordered_set<int> selFaces;
    std::unordered_set<int> selVerts;
    for (int fi : faceIndices) {
        if (fi >= 0 && fi < nF) {
            selFaces.insert(fi);
            for (int vi : cage.faces()[static_cast<size_t>(fi)]) selVerts.insert(vi);
        }
    }
    if (selVerts.size() < 3ULL) {
        res.errorMessage = "flattenToPlane: need at least 3 distinct vertices.";
        return res;
    }

    // 1. Determine target plane (origin + unit normal)
    Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
    for (int vi : selVerts) centroid += cage.vertices()[static_cast<size_t>(vi)];
    centroid /= static_cast<double>(selVerts.size());

    Eigen::Vector3d origin = centroid;
    Eigen::Vector3d normal = Eigen::Vector3d::UnitZ();

    if (opts.mode == FlattenPlaneMode::WorldX) {
        normal = Eigen::Vector3d::UnitX();
    } else if (opts.mode == FlattenPlaneMode::WorldY) {
        normal = Eigen::Vector3d::UnitY();
    } else if (opts.mode == FlattenPlaneMode::WorldZ) {
        normal = Eigen::Vector3d::UnitZ();
    } else if (opts.mode == FlattenPlaneMode::ExplicitPlane) {
        if (!opts.planeOrigin.allFinite() || !opts.planeNormal.allFinite() || opts.planeNormal.norm() <= 1e-12) {
            res.errorMessage = "flattenToPlane: invalid explicit plane.";
            return res;
        }
        origin = opts.planeOrigin;
        normal = opts.planeNormal.normalized();
    } else {
        // PCA Best-Fit plane via smallest eigenvector of covariance matrix
        Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
        for (int vi : selVerts) {
            const Eigen::Vector3d d = cage.vertices()[static_cast<size_t>(vi)] - centroid;
            cov += d * d.transpose();
        }
        Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> eig(cov);
        if (eig.info() != Eigen::Success) {
            res.errorMessage = "flattenToPlane: PCA eigen decomposition failed.";
            return res;
        }
        normal = eig.eigenvectors().col(0).normalized();
        // Align PCA normal with average Newell normal of selected faces
        Eigen::Vector3d avgN = Eigen::Vector3d::Zero();
        for (int fi : selFaces) avgN += computeFaceNewell(cage.vertices(), cage.faces()[static_cast<size_t>(fi)]);
        if (avgN.dot(normal) < 0.0) normal = -normal;
    }

    // Measure pre-flatten deviation
    for (int vi : selVerts) {
        const double d = std::abs((cage.vertices()[static_cast<size_t>(vi)] - origin).dot(normal));
        res.maxSignedDistBeforeMm = std::max(res.maxSignedDistBeforeMm, d);
    }

    // Collect vertices to project (selected face vertices + optional 1-ring for exact Catmull-Clark limit flatness)
    std::unordered_set<int> projectVerts = selVerts;
    if (opts.includeOneRingForLimitFlatness) {
        for (const auto& f : cage.faces()) {
            bool touches = false;
            for (int vi : f) if (selVerts.count(vi)) { touches = true; break; }
            if (touches) {
                for (int vi : f) projectVerts.insert(vi);
            }
        }
    }

    for (int vi : projectVerts) {
        Eigen::Vector3d& p = cage.vertices()[static_cast<size_t>(vi)];
        p -= (p - origin).dot(normal) * normal;
    }

    for (int vi : selVerts) {
        const double d = std::abs((cage.vertices()[static_cast<size_t>(vi)] - origin).dot(normal));
        res.maxSignedDistAfterMm = std::max(res.maxSignedDistAfterMm, d);
    }

    // Tag selected faces as SubDFlatPad and mark perimeter edges with edgeBoundaryTag
    if (opts.tagAsSubDFlatPad) {
        const int packedPad = SubDCage::packFaceGroup(SubDCage::kSkinNone, SubDCage::kRegionFlatPad);
        std::unordered_map<uint64_t, int> edgeUseInPad;
        for (int fi : selFaces) {
            cage.setFaceBoundaryGroup(fi, packedPad);
            const auto& fv = cage.faces()[static_cast<size_t>(fi)];
            for (size_t k = 0; k < fv.size(); ++k) {
                edgeUseInPad[SubDCage::makeEdgeKey(fv[k], fv[(k + 1ULL) % fv.size()])]++;
            }
        }
        for (const auto& kv : edgeUseInPad) {
            if (kv.second == 1) {
                const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
                cage.setEdgeBoundaryTag(a, b, SubDCage::kRegionFlatPad);
            }
        }
    }

    res.planeOrigin = origin;
    res.planeNormal = normal;
    res.ok = true;
    return res;
}

TopoOpResult SubDTopologyOps::paintRelax(SubDCage& cage,
                                         const std::vector<int>& vertexIndices,
                                         double strength,
                                         int iterations,
                                         bool lockBoundary)
{
    TopoOpResult res;
    if (cage.empty() || vertexIndices.empty() || !std::isfinite(strength)) {
        res.errorMessage = "paintRelax: invalid inputs.";
        return res;
    }

    const double lam = std::clamp(strength, 0.01, 0.90);
    const int iters = std::clamp(iterations, 1, 20);
    const auto isBdy = cage.computeBoundaryVertexMask();
    const auto edgeMap = cage.buildEdgeMap();

    std::vector<std::vector<int>> adj(cage.vertexCount());
    for (const auto& kv : edgeMap) {
        adj[static_cast<size_t>(kv.second.v0)].push_back(kv.second.v1);
        adj[static_cast<size_t>(kv.second.v1)].push_back(kv.second.v0);
    }

    std::vector<Eigen::Vector3d> vNormals(cage.vertexCount(), Eigen::Vector3d::Zero());
    for (const auto& f : cage.faces()) {
        const Eigen::Vector3d fn = computeFaceNewell(cage.vertices(), f);
        for (int vi : f) vNormals[static_cast<size_t>(vi)] += fn;
    }
    for (auto& n : vNormals) {
        if (n.norm() > 1e-12) n.normalize();
    }

    for (int it = 0; it < iters; ++it) {
        const std::vector<Eigen::Vector3d> prev = cage.vertices();
        for (int vi : vertexIndices) {
            if (vi < 0 || vi >= static_cast<int>(cage.vertexCount())) continue;
            if (lockBoundary && isBdy[static_cast<size_t>(vi)]) continue;
            const auto& nb = adj[static_cast<size_t>(vi)];
            if (nb.empty()) continue;
            Eigen::Vector3d avg = Eigen::Vector3d::Zero();
            for (int j : nb) avg += prev[static_cast<size_t>(j)];
            avg /= static_cast<double>(nb.size());

            Eigen::Vector3d delta = avg - prev[static_cast<size_t>(vi)];
            // Project onto tangent plane to avoid curvature shrinkage
            const Eigen::Vector3d& n = vNormals[static_cast<size_t>(vi)];
            if (n.squaredNorm() > 0.5) delta -= delta.dot(n) * n;
            cage.vertices()[static_cast<size_t>(vi)] = prev[static_cast<size_t>(vi)] + lam * delta;
        }
    }
    res.ok = true;
    return res;
}

} // namespace TubeCAD::SubDCore
