// src/viewer/SubDCagePicker.cpp
#include "viewer/SubDCagePicker.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <set>
#include <unordered_set>

namespace TubeCAD::AppShell {

namespace {

constexpr double kPi = 3.14159265358979323846;

double pointToSegmentDist2D(const Eigen::Vector2d& p,
                            const Eigen::Vector2d& a,
                            const Eigen::Vector2d& b,
                            double& outT)
{
    const Eigen::Vector2d ab = b - a;
    const double len2 = ab.squaredNorm();
    if (len2 <= 1e-12) {
        outT = 0.0;
        return (p - a).norm();
    }
    outT = std::clamp((p - a).dot(ab) / len2, 0.0, 1.0);
    return (p - (a + outT * ab)).norm();
}

bool rayTriangleIntersect(const Eigen::Vector3d& orig,
                          const Eigen::Vector3d& dir,
                          const Eigen::Vector3d& v0,
                          const Eigen::Vector3d& v1,
                          const Eigen::Vector3d& v2,
                          double& outT)
{
    const Eigen::Vector3d e1 = v1 - v0;
    const Eigen::Vector3d e2 = v2 - v0;
    const Eigen::Vector3d pvec = dir.cross(e2);
    const double det = e1.dot(pvec);
    if (std::abs(det) < 1e-10) return false;
    const double invDet = 1.0 / det;
    const Eigen::Vector3d tvec = orig - v0;
    const double u = tvec.dot(pvec) * invDet;
    if (u < -1e-6 || u > 1.0 + 1e-6) return false;
    const Eigen::Vector3d qvec = tvec.cross(e1);
    const double v = dir.dot(qvec) * invDet;
    if (v < -1e-6 || u + v > 1.0 + 1e-6) return false;
    const double t = e2.dot(qvec) * invDet;
    if (t <= 1e-6) return false;
    outT = t;
    return true;
}

uint64_t canonicalEdge(int a, int b) noexcept
{
    return SubDCore::SubDCage::makeEdgeKey(a, b);
}

} // namespace

uint32_t SubDCagePicker::selectionMaskForContext(SubDPickContext ctx, SubDFilterMode filter) noexcept
{
    using Cat = TubeCAD::Viewer::SelectionCategory;
    const uint32_t gizmo = TubeCAD::Viewer::selectionMaskBit(Cat::GizmoHandle);
    switch (ctx) {
    case SubDPickContext::SubDEditIdle: {
        uint32_t m = gizmo;
        if (filter == SubDFilterMode::Any || filter == SubDFilterMode::Vertex) m |= TubeCAD::Viewer::selectionMaskBit(Cat::SubDVertex);
        if (filter == SubDFilterMode::Any || filter == SubDFilterMode::Edge)   m |= TubeCAD::Viewer::selectionMaskBit(Cat::SubDEdge);
        if (filter == SubDFilterMode::Any || filter == SubDFilterMode::Face)   m |= TubeCAD::Viewer::selectionMaskBit(Cat::SubDFace);
        return m;
    }
    case SubDPickContext::QuadDrawOrRoi:
        return gizmo | Cat::SubDVertex | Cat::SubDEdge | Cat::ScanMeshTriangle;
    case SubDPickContext::FlattenPinMatch:
        return gizmo | Cat::SubDVertex | Cat::SubDEdge | Cat::SubDFace | Cat::BRepEdge | Cat::BRepFace;
    case SubDPickContext::KeepOut:
        return Cat::ScanMeshTriangle | Cat::BRepFace | Cat::TubeBody;
    }
    return gizmo | Cat::SubDVertex | Cat::SubDEdge | Cat::SubDFace;
}

SubDPickResult SubDCagePicker::pickElement(
    const SubDCore::SubDCage& cage,
    const Eigen::Vector3d& rayOrigin,
    const Eigen::Vector3d& rayDir,
    const ProjectFn& projectToScreen,
    const QPoint& mousePx,
    SubDFilterMode filter,
    double snapRadiusPx)
{
    SubDPickResult result;
    if (cage.empty() || !projectToScreen) return result;

    const Eigen::Vector3d unitD = (rayDir.norm() > 1e-12) ? rayDir.normalized() : Eigen::Vector3d(0, 0, -1);
    const Eigen::Vector2d mouse2D(static_cast<double>(mousePx.x()), static_cast<double>(mousePx.y()));
    const double tolPx = std::max(1.0, snapRadiusPx);

    TubeCAD::Viewer::SelectionArbitrator arb;
    arb.setSelectionMask(selectionMaskForContext(SubDPickContext::SubDEditIdle, filter));
    arb.setSnapRadiusPx(tolPx);

    std::vector<Eigen::Vector2d> screenPts(cage.vertexCount(), Eigen::Vector2d::Zero());
    std::vector<uint8_t> screenOk(cage.vertexCount(), 0U);
    for (int vi = 0; vi < static_cast<int>(cage.vertexCount()); ++vi) {
        Eigen::Vector2d sp;
        if (projectToScreen(cage.vertices()[static_cast<size_t>(vi)], sp)) {
            screenPts[static_cast<size_t>(vi)] = sp;
            screenOk[static_cast<size_t>(vi)] = 1U;
        }
    }

    std::vector<TubeCAD::Viewer::PickCandidate> cands;
    std::vector<SubDCore::EdgePair> edgeList;

    // 1. Vertices (Tier 2)
    if (filter == SubDFilterMode::Any || filter == SubDFilterMode::Vertex) {
        for (int vi = 0; vi < static_cast<int>(cage.vertexCount()); ++vi) {
            if (!screenOk[static_cast<size_t>(vi)]) continue;
            const double dPx = (screenPts[static_cast<size_t>(vi)] - mouse2D).norm();
            if (dPx > tolPx) continue;
            const Eigen::Vector3d& wp = cage.vertices()[static_cast<size_t>(vi)];
            const double depth = (wp - rayOrigin).dot(unitD);
            if (depth <= 1e-6) continue;
            TubeCAD::Viewer::PickCandidate c;
            c.category = TubeCAD::Viewer::SelectionCategory::SubDVertex;
            c.entityId = vi;
            c.screenDistPx = dPx;
            c.rayDepth = depth;
            c.worldX = wp.x(); c.worldY = wp.y(); c.worldZ = wp.z();
            cands.push_back(c);
        }
    }

    // 2. Edges (Tier 3)
    if (filter == SubDFilterMode::Any || filter == SubDFilterMode::Edge) {
        std::unordered_set<uint64_t> seenEdges;
        for (const auto& f : cage.faces()) {
            const int n = static_cast<int>(f.size());
            for (int i = 0; i < n; ++i) {
                const int a = f[static_cast<size_t>(i)];
                const int b = f[static_cast<size_t>((i + 1) % n)];
                const uint64_t ek = canonicalEdge(a, b);
                if (!seenEdges.insert(ek).second) continue;
                if (a < 0 || b < 0 || a >= static_cast<int>(cage.vertexCount()) ||
                    b >= static_cast<int>(cage.vertexCount())) continue;
                if (!screenOk[static_cast<size_t>(a)] || !screenOk[static_cast<size_t>(b)]) continue;
                double t2d = 0.0;
                const double dPx = pointToSegmentDist2D(mouse2D, screenPts[static_cast<size_t>(a)],
                                                        screenPts[static_cast<size_t>(b)], t2d);
                if (dPx > tolPx) continue;
                const Eigen::Vector3d wp = (1.0 - t2d) * cage.vertices()[static_cast<size_t>(a)] +
                                           t2d * cage.vertices()[static_cast<size_t>(b)];
                const double depth = (wp - rayOrigin).dot(unitD);
                if (depth <= 1e-6) continue;
                const int eIdx = static_cast<int>(edgeList.size());
                edgeList.emplace_back(std::min(a, b), std::max(a, b));
                TubeCAD::Viewer::PickCandidate c;
                c.category = TubeCAD::Viewer::SelectionCategory::SubDEdge;
                c.entityId = eIdx;
                c.screenDistPx = dPx;
                c.rayDepth = depth;
                c.worldX = wp.x(); c.worldY = wp.y(); c.worldZ = wp.z();
                cands.push_back(c);
            }
        }
    }

    // 3. Faces (Tier 4 via exact ray-triangle fan intersection)
    if (filter == SubDFilterMode::Any || filter == SubDFilterMode::Face) {
        for (int fi = 0; fi < static_cast<int>(cage.faceCount()); ++fi) {
            const auto& f = cage.faces()[static_cast<size_t>(fi)];
            if (f.size() < 3ULL) continue;
            double bestT = std::numeric_limits<double>::infinity();
            for (size_t k = 1; k + 1 < f.size(); ++k) {
                double tHit = 0.0;
                if (rayTriangleIntersect(rayOrigin, unitD,
                                         cage.vertices()[static_cast<size_t>(f[0])],
                                         cage.vertices()[static_cast<size_t>(f[k])],
                                         cage.vertices()[static_cast<size_t>(f[k + 1])], tHit)) {
                    bestT = std::min(bestT, tHit);
                }
            }
            if (std::isfinite(bestT)) {
                const Eigen::Vector3d wp = rayOrigin + bestT * unitD;
                TubeCAD::Viewer::PickCandidate c;
                c.category = TubeCAD::Viewer::SelectionCategory::SubDFace;
                c.entityId = fi;
                c.screenDistPx = 0.0;
                c.rayDepth = bestT;
                c.worldX = wp.x(); c.worldY = wp.y(); c.worldZ = wp.z();
                cands.push_back(c);
            }
        }
    }

    const auto best = arb.resolveBest(cands);
    if (!best.has_value()) return result;

    result.worldPoint = Eigen::Vector3d(best->worldX, best->worldY, best->worldZ);
    result.screenDistPx = best->screenDistPx;
    result.rayDepth = best->rayDepth;
    if (best->category == TubeCAD::Viewer::SelectionCategory::SubDVertex) {
        result.kind = SubDPickKind::Vertex;
        result.vertexIdx = best->entityId;
    } else if (best->category == TubeCAD::Viewer::SelectionCategory::SubDEdge &&
               best->entityId >= 0 && best->entityId < static_cast<int>(edgeList.size())) {
        result.kind = SubDPickKind::Edge;
        result.edge = edgeList[static_cast<size_t>(best->entityId)];
    } else if (best->category == TubeCAD::Viewer::SelectionCategory::SubDFace) {
        result.kind = SubDPickKind::Face;
        result.faceIdx = best->entityId;
    }
    return result;
}

std::vector<SubDCore::EdgePair> SubDCagePicker::selectEdgeLoop(
    const SubDCore::SubDCage& cage,
    SubDCore::EdgePair seedEdge)
{
    std::vector<SubDCore::EdgePair> loop;
    if (seedEdge.first < 0 || seedEdge.second < 0 || seedEdge.first == seedEdge.second) return loop;

    // Build vertex -> adjacent edges and edge -> adjacent faces maps
    std::unordered_map<int, std::vector<int>> vNeighbors;
    std::unordered_map<uint64_t, std::vector<int>> edgeFaces;
    for (int fi = 0; fi < static_cast<int>(cage.faceCount()); ++fi) {
        const auto& f = cage.faces()[static_cast<size_t>(fi)];
        const int n = static_cast<int>(f.size());
        for (int i = 0; i < n; ++i) {
            const int a = f[static_cast<size_t>(i)];
            const int b = f[static_cast<size_t>((i + 1) % n)];
            edgeFaces[canonicalEdge(a, b)].push_back(fi);
            auto& na = vNeighbors[a];
            if (std::find(na.begin(), na.end(), b) == na.end()) na.push_back(b);
            auto& nb = vNeighbors[b];
            if (std::find(nb.begin(), nb.end(), a) == nb.end()) nb.push_back(a);
        }
    }
    if (edgeFaces.find(canonicalEdge(seedEdge.first, seedEdge.second)) == edgeFaces.end()) return loop;

    std::unordered_set<uint64_t> visited;
    auto pushEdge = [&](int a, int b) {
        const uint64_t k = canonicalEdge(a, b);
        if (visited.insert(k).second) loop.emplace_back(std::min(a, b), std::max(a, b));
    };
    pushEdge(seedEdge.first, seedEdge.second);

    auto walkDir = [&](int prevV, int curV) {
        for (int step = 0; step < 512; ++step) {
            const auto& nbrs = vNeighbors[curV];
            if (nbrs.size() != 4ULL) break; // Stop at extraordinary / corner vertices
            const auto& prevFaces = edgeFaces[canonicalEdge(prevV, curV)];
            int nextV = -1;
            for (int cand : nbrs) {
                if (cand == prevV) continue;
                const auto& candFaces = edgeFaces[canonicalEdge(curV, cand)];
                bool sharesFace = false;
                for (int pf : prevFaces) {
                    if (std::find(candFaces.begin(), candFaces.end(), pf) != candFaces.end()) {
                        sharesFace = true;
                        break;
                    }
                }
                if (!sharesFace) { nextV = cand; break; }
            }
            if (nextV < 0) break;
            if (!visited.insert(canonicalEdge(curV, nextV)).second) break;
            loop.emplace_back(std::min(curV, nextV), std::max(curV, nextV));
            prevV = curV;
            curV = nextV;
        }
    };

    walkDir(seedEdge.first, seedEdge.second);
    walkDir(seedEdge.second, seedEdge.first);
    return loop;
}

std::vector<SubDCore::EdgePair> SubDCagePicker::selectEdgeRing(
    const SubDCore::SubDCage& cage,
    SubDCore::EdgePair seedEdge)
{
    std::vector<SubDCore::EdgePair> ring;
    if (seedEdge.first < 0 || seedEdge.second < 0 || seedEdge.first == seedEdge.second) return ring;

    std::unordered_map<uint64_t, std::vector<int>> edgeFaces;
    for (int fi = 0; fi < static_cast<int>(cage.faceCount()); ++fi) {
        const auto& f = cage.faces()[static_cast<size_t>(fi)];
        const int n = static_cast<int>(f.size());
        for (int i = 0; i < n; ++i) {
            edgeFaces[canonicalEdge(f[static_cast<size_t>(i)], f[static_cast<size_t>((i + 1) % n)])].push_back(fi);
        }
    }
    const uint64_t seedKey = canonicalEdge(seedEdge.first, seedEdge.second);
    if (edgeFaces.find(seedKey) == edgeFaces.end()) return ring;

    std::unordered_set<uint64_t> visitedEdges{seedKey};
    std::unordered_set<int> visitedFaces;
    std::queue<SubDCore::EdgePair> q;
    q.push({std::min(seedEdge.first, seedEdge.second), std::max(seedEdge.first, seedEdge.second)});
    ring.push_back(q.front());

    while (!q.empty()) {
        const auto cur = q.front();
        q.pop();
        for (int fi : edgeFaces[canonicalEdge(cur.first, cur.second)]) {
            if (!visitedFaces.insert(fi).second) continue;
            const auto& f = cage.faces()[static_cast<size_t>(fi)];
            if (f.size() != 4ULL) continue;
            for (int i = 0; i < 4; ++i) {
                const int a = f[static_cast<size_t>(i)];
                const int b = f[static_cast<size_t>((i + 1) % 4)];
                if (canonicalEdge(a, b) == canonicalEdge(cur.first, cur.second)) {
                    const int oa = f[static_cast<size_t>((i + 2) % 4)];
                    const int ob = f[static_cast<size_t>((i + 3) % 4)];
                    const uint64_t ok = canonicalEdge(oa, ob);
                    if (visitedEdges.insert(ok).second) {
                        const SubDCore::EdgePair opp{std::min(oa, ob), std::max(oa, ob)};
                        ring.push_back(opp);
                        q.push(opp);
                    }
                    break;
                }
            }
        }
    }
    return ring;
}

std::unordered_map<int, double> SubDCagePicker::computeSoftSelectionWeights(
    const SubDCore::SubDCage& cage,
    const std::vector<int>& seedVertices,
    double radiusMm)
{
    std::unordered_map<int, double> weights;
    const int nVerts = static_cast<int>(cage.vertexCount());
    for (int sv : seedVertices) {
        if (sv >= 0 && sv < nVerts) weights[sv] = 1.0;
    }
    if (radiusMm <= 1e-6 || weights.empty()) return weights;

    for (int vi = 0; vi < nVerts; ++vi) {
        if (weights.count(vi) > 0) continue;
        double minDist = std::numeric_limits<double>::infinity();
        const Eigen::Vector3d& p = cage.vertices()[static_cast<size_t>(vi)];
        for (int sv : seedVertices) {
            if (sv < 0 || sv >= nVerts) continue;
            minDist = std::min(minDist, (p - cage.vertices()[static_cast<size_t>(sv)]).norm());
        }
        if (minDist < radiusMm) {
            const double w = 0.5 * (1.0 + std::cos(kPi * (minDist / radiusMm)));
            if (w > 1e-4) weights[vi] = w;
        }
    }
    return weights;
}

double SubDCagePicker::adjustSoftRadiusMm(double currentRadiusMm, int wheelDeltaSteps) noexcept
{
    if (wheelDeltaSteps == 0) return std::clamp(currentRadiusMm, 0.0, 500.0);
    const double step = (currentRadiusMm < 20.0) ? 2.5 : 5.0;
    return std::clamp(currentRadiusMm + step * static_cast<double>(wheelDeltaSteps), 0.0, 500.0);
}

} // namespace TubeCAD::AppShell
