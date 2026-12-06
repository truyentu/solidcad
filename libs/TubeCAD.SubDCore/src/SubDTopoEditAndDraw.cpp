// libs/TubeCAD.SubDCore/src/SubDTopoEditAndDraw.cpp
// Layer 1 Sub-D topology operators: sewBoundaryEdges, delete, dissolve, subdivide, flipNormals, quadDraw, wrapCylinder.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

constexpr double kPi = 3.14159265358979323846;

Eigen::Vector3d polyNormal(const std::vector<Eigen::Vector3d>& V, const std::vector<int>& f)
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

void compactUnusedVertices(SubDCage& cage)
{
    std::vector<int> remap(cage.vertexCount(), -1);
    std::vector<Eigen::Vector3d> newVerts;
    newVerts.reserve(cage.vertexCount());

    for (auto& f : cage.faces()) {
        for (int& vi : f) {
            if (remap[static_cast<size_t>(vi)] < 0) {
                remap[static_cast<size_t>(vi)] = static_cast<int>(newVerts.size());
                newVerts.push_back(cage.vertices()[static_cast<size_t>(vi)]);
            }
            vi = remap[static_cast<size_t>(vi)];
        }
    }

    const auto oldCreases = cage.edgeCreases();
    const auto oldTags = cage.edgeBoundaryTags();
    const auto oldPinned = cage.pinnedVertices();
    const auto oldFree = cage.freePullVertices();
    const auto oldFaces = cage.faces();
    const auto oldGroups = cage.faceBoundaryGroups();

    cage.clear();
    for (const auto& p : newVerts) cage.addVertex(p);
    for (size_t i = 0; i < oldFaces.size(); ++i) {
        const int g = (i < oldGroups.size()) ? oldGroups[i] : 0;
        cage.addFace(oldFaces[i], g);
    }
    for (const auto& kv : oldCreases) {
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        if (a >= 0 && b >= 0 && a < static_cast<int>(remap.size()) && b < static_cast<int>(remap.size())) {
            const int na = remap[static_cast<size_t>(a)];
            const int nb = remap[static_cast<size_t>(b)];
            if (na >= 0 && nb >= 0 && na != nb) cage.setEdgeCrease(na, nb, kv.second);
        }
    }
    for (const auto& kv : oldTags) {
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        if (a >= 0 && b >= 0 && a < static_cast<int>(remap.size()) && b < static_cast<int>(remap.size())) {
            const int na = remap[static_cast<size_t>(a)];
            const int nb = remap[static_cast<size_t>(b)];
            if (na >= 0 && nb >= 0 && na != nb) cage.setEdgeBoundaryTag(na, nb, kv.second);
        }
    }
    for (int pv : oldPinned) {
        if (pv >= 0 && pv < static_cast<int>(remap.size()) && remap[static_cast<size_t>(pv)] >= 0) {
            cage.setVertexPinned(remap[static_cast<size_t>(pv)], true);
        }
    }
    for (int fp : oldFree) {
        if (fp >= 0 && fp < static_cast<int>(remap.size()) && remap[static_cast<size_t>(fp)] >= 0) {
            cage.setVertexFreePull(remap[static_cast<size_t>(fp)], true);
        }
    }
}

} // namespace

TopoOpResult SubDTopologyOps::sewBoundaryEdges(SubDCage& cage,
                                               const std::vector<EdgePair>& edgesA,
                                               const std::vector<EdgePair>& edgesB,
                                               double sewTolMm)
{
    TopoOpResult res;
    if (cage.empty() || edgesA.empty() || edgesB.empty() || sewTolMm <= 0.0) {
        res.errorMessage = "sewBoundaryEdges: invalid inputs.";
        return res;
    }

    std::unordered_set<int> setA, setB;
    for (const auto& e : edgesA) { setA.insert(e.first); setA.insert(e.second); }
    for (const auto& e : edgesB) { setB.insert(e.first); setB.insert(e.second); }

    const double tol2 = sewTolMm * sewTolMm;
    std::vector<int> remap(cage.vertexCount());
    for (size_t i = 0; i < remap.size(); ++i) remap[i] = static_cast<int>(i);

    for (int va : setA) {
        int bestB = -1;
        double bestD2 = tol2;
        for (int vb : setB) {
            if (va == vb) continue;
            const double d2 = (cage.vertices()[static_cast<size_t>(va)] -
                               cage.vertices()[static_cast<size_t>(vb)]).squaredNorm();
            if (d2 <= bestD2) { bestD2 = d2; bestB = vb; }
        }
        if (bestB >= 0) {
            const Eigen::Vector3d mid = 0.5 * (cage.vertices()[static_cast<size_t>(va)] +
                                               cage.vertices()[static_cast<size_t>(bestB)]);
            cage.vertices()[static_cast<size_t>(va)] = mid;
            remap[static_cast<size_t>(bestB)] = va;
        }
    }

    std::vector<std::vector<int>> newFaces;
    std::vector<int> newGroups;
    for (size_t fi = 0; fi < cage.faceCount(); ++fi) {
        std::vector<int> nf;
        for (int vi : cage.faces()[fi]) {
            const int mv = remap[static_cast<size_t>(vi)];
            if (nf.empty() || nf.back() != mv) nf.push_back(mv);
        }
        if (nf.size() >= 2ULL && nf.front() == nf.back()) nf.pop_back();
        if (nf.size() >= 3ULL) {
            newFaces.push_back(std::move(nf));
            newGroups.push_back(cage.faceBoundaryGroup(static_cast<int>(fi)));
        }
    }
    cage.faces() = std::move(newFaces);
    for (size_t i = 0; i < newGroups.size(); ++i) cage.setFaceBoundaryGroup(static_cast<int>(i), newGroups[i]);
    compactUnusedVertices(cage);

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

TopoOpResult SubDTopologyOps::deleteSelection(SubDCage& cage, const CageSelectionSet& sel)
{
    TopoOpResult res;
    if (cage.empty()) {
        res.errorMessage = "deleteSelection: empty cage.";
        return res;
    }

    std::unordered_set<int> dropFaces(sel.faces.begin(), sel.faces.end());
    std::unordered_set<int> dropVerts(sel.vertices.begin(), sel.vertices.end());
    std::unordered_set<uint64_t> dropEdges;
    for (const auto& ep : sel.edges) dropEdges.insert(SubDCage::makeEdgeKey(ep.first, ep.second));

    std::vector<std::vector<int>> keptFaces;
    std::vector<int> keptGroups;
    for (int fi = 0; fi < static_cast<int>(cage.faceCount()); ++fi) {
        if (dropFaces.count(fi)) continue;
        const auto& fv = cage.faces()[static_cast<size_t>(fi)];
        bool remove = false;
        for (size_t k = 0; k < fv.size(); ++k) {
            if (dropVerts.count(fv[k]) || dropEdges.count(SubDCage::makeEdgeKey(fv[k], fv[(k + 1ULL) % fv.size()]))) {
                remove = true;
                break;
            }
        }
        if (!remove) {
            keptFaces.push_back(fv);
            keptGroups.push_back(cage.faceBoundaryGroup(fi));
        }
    }
    if (keptFaces.empty()) {
        res.errorMessage = "deleteSelection: cannot delete all faces.";
        return res;
    }
    cage.faces() = std::move(keptFaces);
    for (size_t i = 0; i < keptGroups.size(); ++i) cage.setFaceBoundaryGroup(static_cast<int>(i), keptGroups[i]);
    compactUnusedVertices(cage);

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

TopoOpResult SubDTopologyOps::dissolveSelection(SubDCage& cage, const CageSelectionSet& sel)
{
    TopoOpResult res;
    if (cage.empty() || sel.edges.empty()) {
        res.errorMessage = "dissolveSelection: requires at least one interior edge.";
        return res;
    }

    // Transactional working copy so partial failures never corrupt cage or desync faceBoundaryGroups!
    SubDCage work = cage;
    std::vector<int> groups = work.faceBoundaryGroups();
    if (groups.size() < work.faceCount()) groups.resize(work.faceCount(), 0);

    for (const auto& ep : sel.edges) {
        const auto edgeMap = work.buildEdgeMap();
        const uint64_t key = SubDCage::makeEdgeKey(ep.first, ep.second);
        const auto it = edgeMap.find(key);
        if (it == edgeMap.end() || it->second.incidentFaces.size() != 2ULL) {
            res.errorMessage = "dissolveSelection: cannot dissolve open boundary or non-manifold edge.";
            return res;
        }
        const int f0 = it->second.incidentFaces[0];
        const int f1 = it->second.incidentFaces[1];
        const auto& fv0 = work.faces()[static_cast<size_t>(f0)];
        const auto& fv1 = work.faces()[static_cast<size_t>(f1)];

        int idx0 = -1, idx1 = -1;
        for (size_t k = 0; k < fv0.size(); ++k) {
            if (SubDCage::makeEdgeKey(fv0[k], fv0[(k + 1ULL) % fv0.size()]) == key) { idx0 = static_cast<int>(k); break; }
        }
        for (size_t k = 0; k < fv1.size(); ++k) {
            if (SubDCage::makeEdgeKey(fv1[k], fv1[(k + 1ULL) % fv1.size()]) == key) { idx1 = static_cast<int>(k); break; }
        }
        if (idx0 < 0 || idx1 < 0) return res;

        std::vector<int> merged;
        const size_t n0 = fv0.size(), n1 = fv1.size();
        for (size_t k = 1; k < n0; ++k) merged.push_back(fv0[(static_cast<size_t>(idx0) + k) % n0]);
        for (size_t k = 1; k < n1; ++k) merged.push_back(fv1[(static_cast<size_t>(idx1) + k) % n1]);

        std::unordered_set<int> uniq(merged.begin(), merged.end());
        if (merged.size() < 3ULL || uniq.size() != merged.size()) {
            res.errorMessage = "dissolveSelection: merging faces produces invalid polygon.";
            return res;
        }

        work.faces()[static_cast<size_t>(f0)] = std::move(merged);
        work.faces().erase(work.faces().begin() + f1);
        groups.erase(groups.begin() + f1);
        work.clearEdgeCrease(ep.first, ep.second);
        work.setEdgeBoundaryTag(ep.first, ep.second, 0);
    }

    // Re-sync faceBoundaryGroups 1:1 with work.faces() before compaction
    for (size_t i = 0; i < groups.size(); ++i) {
        work.setFaceBoundaryGroup(static_cast<int>(i), groups[i]);
    }
    compactUnusedVertices(work);

    CageTopologyStats st{};
    res.ok = work.validate(st, &res.errorMessage);
    if (res.ok) cage = std::move(work);
    return res;
}

TopoOpResult SubDTopologyOps::subdivideSelection(SubDCage& cage, const std::vector<int>& faceIndices)
{
    TopoOpResult res;
    if (cage.empty() || faceIndices.empty()) {
        res.errorMessage = "subdivideSelection: empty selection.";
        return res;
    }

    std::unordered_set<int> selSet;
    for (int fi : faceIndices) {
        if (fi >= 0 && fi < static_cast<int>(cage.faceCount())) selSet.insert(fi);
    }
    if (selSet.empty()) return res;

    std::unordered_map<uint64_t, int> edgeMidVert;
    auto getEdgeMid = [&](int a, int b) -> int {
        const uint64_t key = SubDCage::makeEdgeKey(a, b);
        const auto it = edgeMidVert.find(key);
        if (it != edgeMidVert.end()) return it->second;
        const int mv = cage.addVertex(0.5 * (cage.vertices()[static_cast<size_t>(a)] +
                                             cage.vertices()[static_cast<size_t>(b)]));
        edgeMidVert[key] = mv;
        res.createdVertices.push_back(mv);
        return mv;
    };

    const size_t origFaceCount = cage.faceCount();
    for (int fi : selSet) {
        const auto fv = cage.faces()[static_cast<size_t>(fi)];
        const int grp = cage.faceBoundaryGroup(fi);
        const size_t fn = fv.size();
        Eigen::Vector3d cen = Eigen::Vector3d::Zero();
        for (int vi : fv) cen += cage.vertices()[static_cast<size_t>(vi)];
        cen /= static_cast<double>(fn);
        const int cv = cage.addVertex(cen);
        res.createdVertices.push_back(cv);

        std::vector<int> mids(fn);
        for (size_t k = 0; k < fn; ++k) mids[k] = getEdgeMid(fv[k], fv[(k + 1ULL) % fn]);

        for (size_t k = 0; k < fn; ++k) {
            const size_t kp = (k + fn - 1ULL) % fn;
            std::vector<int> subQ = {fv[k], mids[k], cv, mids[kp]};
            if (k == 0) cage.faces()[static_cast<size_t>(fi)] = std::move(subQ);
            else res.createdFaces.push_back(cage.addFace(subQ, grp));
        }
    }

    for (size_t fi = 0; fi < origFaceCount; ++fi) {
        if (selSet.count(static_cast<int>(fi))) continue;
        const auto& fv = cage.faces()[fi];
        std::vector<int> expanded;
        bool touched = false;
        for (size_t k = 0; k < fv.size(); ++k) {
            const int a = fv[k];
            const int b = fv[(k + 1ULL) % fv.size()];
            expanded.push_back(a);
            const auto it = edgeMidVert.find(SubDCage::makeEdgeKey(a, b));
            if (it != edgeMidVert.end()) {
                expanded.push_back(it->second);
                touched = true;
            }
        }
        if (touched) cage.faces()[fi] = std::move(expanded);
    }

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

TopoOpResult SubDTopologyOps::flipNormals(SubDCage& cage, const std::vector<int>& faceIndices)
{
    TopoOpResult res;
    if (cage.empty()) {
        res.errorMessage = "flipNormals: empty cage.";
        return res;
    }
    if (faceIndices.empty()) {
        for (auto& f : cage.faces()) std::reverse(f.begin(), f.end());
    } else {
        for (int fi : faceIndices) {
            if (fi >= 0 && fi < static_cast<int>(cage.faceCount())) {
                auto& f = cage.faces()[static_cast<size_t>(fi)];
                std::reverse(f.begin(), f.end());
            }
        }
    }
    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

TopoOpResult SubDTopologyOps::quadDrawAddQuad(SubDCage& cage,
                                              const std::array<Eigen::Vector3d, 4>& pts,
                                              const Eigen::Vector3d& hintNormal,
                                              double weldTolMm,
                                              int zoneTag)
{
    TopoOpResult res;
    for (const auto& p : pts) {
        if (!p.allFinite()) {
            res.errorMessage = "quadDrawAddQuad: non-finite corner point.";
            return res;
        }
    }

    const auto edgeMap = cage.buildEdgeMap();
    const double tol2 = std::max(weldTolMm, 0.0) * std::max(weldTolMm, 0.0);

    std::array<int, 4> ids = {-1, -1, -1, -1};
    std::vector<Eigen::Vector3d> newVertCoords;
    std::array<int, 4> pendingNewSlot = {-1, -1, -1, -1};

    for (int k = 0; k < 4; ++k) {
        int bestV = -1;
        double bestD2 = tol2;
        for (int vi = 0; vi < static_cast<int>(cage.vertexCount()); ++vi) {
            const double d2 = (cage.vertices()[static_cast<size_t>(vi)] - pts[static_cast<size_t>(k)]).squaredNorm();
            if (d2 <= bestD2) { bestD2 = d2; bestV = vi; }
        }
        if (bestV >= 0) {
            ids[static_cast<size_t>(k)] = bestV;
        } else {
            pendingNewSlot[static_cast<size_t>(k)] = static_cast<int>(newVertCoords.size());
            newVertCoords.push_back(pts[static_cast<size_t>(k)]);
        }
    }

    for (int k = 0; k < 4; ++k) {
        const int a = ids[static_cast<size_t>(k)];
        const int b = ids[static_cast<size_t>((k + 1) % 4)];
        if (a >= 0 && b >= 0) {
            if (a == b) {
                res.diagnosticCode = "ERR_SUBD_SELF_INTERSECT";
                res.errorMessage = "quadDrawAddQuad: degenerate duplicate corner after weld.";
                return res;
            }
            const auto it = edgeMap.find(SubDCage::makeEdgeKey(a, b));
            if (it != edgeMap.end() && it->second.incidentFaces.size() >= 2ULL) {
                res.diagnosticCode = "ERR_SUBD_SELF_INTERSECT";
                res.errorMessage = "ERR_SUBD_SELF_INTERSECT: cannot attach quad to interior edge with 2 faces.";
                return res;
            }
        }
    }

    for (int k = 0; k < 4; ++k) {
        if (ids[static_cast<size_t>(k)] < 0) {
            ids[static_cast<size_t>(k)] = cage.addVertex(newVertCoords[static_cast<size_t>(pendingNewSlot[static_cast<size_t>(k)])]);
            res.createdVertices.push_back(ids[static_cast<size_t>(k)]);
        }
    }

    std::vector<int> fv = {ids[0], ids[1], ids[2], ids[3]};
    const Eigen::Vector3d fn = polyNormal(cage.vertices(), fv);
    if (hintNormal.norm() > 1e-12 && fn.dot(hintNormal) < 0.0) {
        std::reverse(fv.begin(), fv.end());
    }
    const int nf = cage.addFace(fv, 0);
    res.createdFaces.push_back(nf);

    if (zoneTag == 1) {
        for (int vi : fv) cage.setVertexPinned(vi, true);
    } else if (zoneTag == 2) {
        for (int vi : fv) cage.setVertexFreePull(vi, true);
    }

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

SubDCage SubDTopologyOps::wrapAroundCylinder(const std::vector<Eigen::Vector3d>& spinePoints,
                                             double radiusMm,
                                             int radialSegs,
                                             int lengthSegs,
                                             double offsetMm)
{
    SubDCage cage;
    const double R = radiusMm + offsetMm;
    if (spinePoints.size() < 2ULL || !std::isfinite(R) || R <= 1e-3) return cage;

    radialSegs = std::clamp(radialSegs, 4, 48);
    lengthSegs = std::clamp(lengthSegs, 1, 64);

    std::vector<double> cum(spinePoints.size(), 0.0);
    for (size_t i = 1; i < spinePoints.size(); ++i) {
        cum[i] = cum[i - 1ULL] + (spinePoints[i] - spinePoints[i - 1ULL]).norm();
    }
    const double totalL = cum.back();
    if (totalL <= 1e-6) return cage;

    std::vector<Eigen::Vector3d> stations(static_cast<size_t>(lengthSegs + 1));
    for (int s = 0; s <= lengthSegs; ++s) {
        const double target = totalL * static_cast<double>(s) / static_cast<double>(lengthSegs);
        size_t seg = 0;
        while (seg + 1ULL < spinePoints.size() - 1ULL && cum[seg + 1ULL] < target) seg++;
        const double segL = std::max(cum[seg + 1ULL] - cum[seg], 1e-12);
        const double t = std::clamp((target - cum[seg]) / segL, 0.0, 1.0);
        stations[static_cast<size_t>(s)] = (1.0 - t) * spinePoints[seg] + t * spinePoints[seg + 1ULL];
    }

    Eigen::Vector3d prevT = (stations[1] - stations[0]).normalized();
    const Eigen::Vector3d seedRef = (std::abs(prevT.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
    Eigen::Vector3d frameU = prevT.cross(seedRef).normalized();
    Eigen::Vector3d frameV = prevT.cross(frameU).normalized();

    for (int s = 0; s <= lengthSegs; ++s) {
        Eigen::Vector3d curT = (s == 0) ? (stations[1] - stations[0])
            : (s == lengthSegs) ? (stations[static_cast<size_t>(s)] - stations[static_cast<size_t>(s - 1)])
            : (stations[static_cast<size_t>(s + 1)] - stations[static_cast<size_t>(s - 1)]);
        if (curT.norm() > 1e-12) curT.normalize();
        else curT = prevT;

        const Eigen::Vector3d rotAxis = prevT.cross(curT);
        const double sinA = rotAxis.norm();
        if (sinA > 1e-9) {
            const double ang = std::atan2(sinA, std::clamp(prevT.dot(curT), -1.0, 1.0));
            const Eigen::AngleAxisd rot(ang, rotAxis / sinA);
            frameU = (rot * frameU).normalized();
            frameV = curT.cross(frameU).normalized();
        }
        prevT = curT;

        for (int r = 0; r < radialSegs; ++r) {
            const double ang = 2.0 * kPi * static_cast<double>(r) / static_cast<double>(radialSegs);
            const Eigen::Vector3d pt = stations[static_cast<size_t>(s)] +
                                       R * (std::cos(ang) * frameU + std::sin(ang) * frameV);
            cage.addVertex(pt);
        }
    }

    for (int s = 0; s < lengthSegs; ++s) {
        for (int r = 0; r < radialSegs; ++r) {
            const int rn = (r + 1) % radialSegs;
            const int v0 = s * radialSegs + r;
            const int v1 = s * radialSegs + rn;
            const int v2 = (s + 1) * radialSegs + rn;
            const int v3 = (s + 1) * radialSegs + r;
            cage.addFace({v0, v1, v2, v3}, 0);
        }
    }
    return cage;
}

} // namespace TubeCAD::SubDCore
