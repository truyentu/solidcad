// libs/TubeCAD.SubDCore/src/SubDTopoExtrudeAndLoop.cpp
// Layer 1 Sub-D topology operators: extrudeFaces, extrudeEdges, buildReturnFlange.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

Eigen::Vector3d faceNewellNormal(const std::vector<Eigen::Vector3d>& V, const std::vector<int>& f)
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

Eigen::Vector3d faceCentroid(const std::vector<Eigen::Vector3d>& V, const std::vector<int>& f)
{
    Eigen::Vector3d c = Eigen::Vector3d::Zero();
    for (int vi : f) c += V[static_cast<size_t>(vi)];
    return f.empty() ? c : (c / static_cast<double>(f.size()));
}

std::vector<Eigen::Vector3d> computeVertexNormals(const SubDCage& cage)
{
    std::vector<Eigen::Vector3d> vn(cage.vertexCount(), Eigen::Vector3d::Zero());
    for (const auto& f : cage.faces()) {
        const Eigen::Vector3d fn = faceNewellNormal(cage.vertices(), f);
        for (int vi : f) vn[static_cast<size_t>(vi)] += fn;
    }
    for (auto& n : vn) {
        const double l = n.norm();
        if (l > 1e-12) n /= l;
        else n = Eigen::Vector3d::UnitZ();
    }
    return vn;
}

struct OrientedBorderEdge {
    int u = -1;
    int v = -1;
    int adjFace = -1;
};

// Filter to genuine open boundary edges and orient (u -> v) along their adjacent face's CCW half-edge.
std::vector<OrientedBorderEdge> extractOrientedOpenEdges(
    const SubDCage& cage,
    const std::vector<EdgePair>& inputEdges)
{
    const auto edgeMap = cage.buildEdgeMap();
    std::unordered_set<uint64_t> seen;
    std::vector<OrientedBorderEdge> out;
    for (const auto& ep : inputEdges) {
        const uint64_t key = SubDCage::makeEdgeKey(ep.first, ep.second);
        if (!seen.insert(key).second) continue;
        const auto it = edgeMap.find(key);
        if (it == edgeMap.end() || it->second.incidentFaces.size() != 1ULL) continue;
        const int fi = it->second.incidentFaces[0];
        const auto& fv = cage.faces()[static_cast<size_t>(fi)];
        for (size_t k = 0; k < fv.size(); ++k) {
            const int a = fv[k];
            const int b = fv[(k + 1ULL) % fv.size()];
            if (SubDCage::makeEdgeKey(a, b) == key) {
                out.push_back({a, b, fi});
                break;
            }
        }
    }
    return out;
}

// Group directed edges (u -> v) into ordered contiguous chains (open or closed).
std::vector<std::vector<OrientedBorderEdge>> orderEdgeChains(
    const std::vector<OrientedBorderEdge>& edges)
{
    std::unordered_map<int, std::vector<size_t>> outFrom;
    std::unordered_map<int, int> inDeg;
    for (size_t i = 0; i < edges.size(); ++i) {
        outFrom[edges[i].u].push_back(i);
        inDeg[edges[i].v]++;
    }
    std::vector<bool> used(edges.size(), false);
    std::vector<std::vector<OrientedBorderEdge>> chains;

    auto traceFrom = [&](size_t startIdx) {
        std::vector<OrientedBorderEdge> chain;
        size_t cur = startIdx;
        while (!used[cur]) {
            used[cur] = true;
            chain.push_back(edges[cur]);
            const int nextV = edges[cur].v;
            auto it = outFrom.find(nextV);
            if (it == outFrom.end()) break;
            size_t picked = edges.size();
            for (size_t cand : it->second) {
                if (!used[cand]) { picked = cand; break; }
            }
            if (picked >= edges.size()) break;
            cur = picked;
        }
        if (!chain.empty()) chains.push_back(std::move(chain));
    };

    // Start open chains first (vertices with inDeg == 0)
    for (size_t i = 0; i < edges.size(); ++i) {
        if (!used[i] && inDeg[edges[i].u] == 0) traceFrom(i);
    }
    // Then remaining closed loops
    for (size_t i = 0; i < edges.size(); ++i) {
        if (!used[i]) traceFrom(i);
    }
    return chains;
}

} // namespace

TopoOpResult SubDTopologyOps::extrudeFaces(SubDCage& cage,
                                           const std::vector<int>& faceIndices,
                                           const ExtrudeOptions& opts)
{
    TopoOpResult res;
    if (cage.empty() || faceIndices.empty() || !std::isfinite(opts.distanceMm)) {
        res.errorMessage = "extrudeFaces: empty selection or non-finite distance.";
        return res;
    }

    const int nF = static_cast<int>(cage.faceCount());
    std::unordered_set<int> selSet;
    for (int fi : faceIndices) {
        if (fi >= 0 && fi < nF) selSet.insert(fi);
    }
    if (selSet.empty()) {
        res.errorMessage = "extrudeFaces: no valid face indices.";
        return res;
    }

    // Collect selected vertices and perimeter directed edges (u -> v on selected face)
    std::unordered_set<int> selVerts;
    std::unordered_map<uint64_t, int> edgeUseInSel;
    for (int fi : selSet) {
        const auto& fv = cage.faces()[static_cast<size_t>(fi)];
        for (size_t k = 0; k < fv.size(); ++k) {
            selVerts.insert(fv[k]);
            edgeUseInSel[SubDCage::makeEdgeKey(fv[k], fv[(k + 1ULL) % fv.size()])]++;
        }
    }

    std::vector<std::pair<int, int>> perimEdges;
    for (int fi : selSet) {
        const auto& fv = cage.faces()[static_cast<size_t>(fi)];
        for (size_t k = 0; k < fv.size(); ++k) {
            const int a = fv[k];
            const int b = fv[(k + 1ULL) % fv.size()];
            if (edgeUseInSel[SubDCage::makeEdgeKey(a, b)] == 1) {
                perimEdges.emplace_back(a, b);
            }
        }
    }

    Eigen::Vector3d selCentroid = Eigen::Vector3d::Zero();
    std::unordered_map<int, Eigen::Vector3d> extrudeDir;
    for (int vi : selVerts) selCentroid += cage.vertices()[static_cast<size_t>(vi)];
    selCentroid /= static_cast<double>(selVerts.size());

    if (opts.useExplicitDirection && opts.direction.norm() > 1e-12) {
        const Eigen::Vector3d d = opts.direction.normalized();
        for (int vi : selVerts) extrudeDir[vi] = d;
    } else {
        for (int vi : selVerts) extrudeDir[vi] = Eigen::Vector3d::Zero();
        for (int fi : selSet) {
            const Eigen::Vector3d fn = faceNewellNormal(cage.vertices(), cage.faces()[static_cast<size_t>(fi)]);
            for (int vi : cage.faces()[static_cast<size_t>(fi)]) extrudeDir[vi] += fn;
        }
        for (auto& kv : extrudeDir) {
            const double l = kv.second.norm();
            if (l > 1e-12) kv.second /= l;
            else kv.second = Eigen::Vector3d::UnitZ();
        }
    }

    const int segs = std::clamp(opts.segments, 1, 16);
    const double scale = std::clamp(opts.scaleFactor, 0.05, 10.0);
    std::unordered_map<int, int> prevRing;
    for (int vi : selVerts) prevRing[vi] = vi;

    for (int s = 1; s <= segs; ++s) {
        const double frac = static_cast<double>(s) / static_cast<double>(segs);
        const double localScale = 1.0 + frac * (scale - 1.0);
        std::unordered_map<int, int> nextRing;
        for (int vi : selVerts) {
            const Eigen::Vector3d& p0 = cage.vertices()[static_cast<size_t>(vi)];
            const Eigen::Vector3d pScaled = selCentroid + localScale * (p0 - selCentroid);
            const Eigen::Vector3d pNew = pScaled + (frac * opts.distanceMm) * extrudeDir[vi];
            const int nv = cage.addVertex(pNew);
            nextRing[vi] = nv;
            res.createdVertices.push_back(nv);
        }
        for (const auto& pe : perimEdges) {
            const int a0 = prevRing[pe.first];
            const int b0 = prevRing[pe.second];
            const int a1 = nextRing[pe.first];
            const int b1 = nextRing[pe.second];
            const int nf = cage.addFace({a0, b0, b1, a1}, 0);
            res.createdFaces.push_back(nf);
        }
        prevRing.swap(nextRing);
    }

    // Reassign selected cap faces to the final top ring vertices
    for (int fi : selSet) {
        auto& fv = cage.faces()[static_cast<size_t>(fi)];
        for (int& vi : fv) vi = prevRing[vi];
    }

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

TopoOpResult SubDTopologyOps::extrudeEdges(SubDCage& cage,
                                           const std::vector<EdgePair>& boundaryEdges,
                                           const ExtrudeOptions& opts)
{
    TopoOpResult res;
    if (cage.empty() || boundaryEdges.empty() || !std::isfinite(opts.distanceMm)) {
        res.errorMessage = "extrudeEdges: empty edge selection or non-finite distance.";
        return res;
    }

    const auto openEdges = extractOrientedOpenEdges(cage, boundaryEdges);
    if (openEdges.empty()) {
        res.errorMessage = "extrudeEdges: no open boundary edges selected.";
        return res;
    }

    const auto vNormals = computeVertexNormals(cage);
    const int segs = std::clamp(opts.segments, 1, 16);
    const auto chains = orderEdgeChains(openEdges);

    for (const auto& chain : chains) {
        const bool isClosed = (chain.front().u == chain.back().v);
        std::vector<int> chainVerts;
        chainVerts.reserve(chain.size() + 1ULL);
        for (const auto& e : chain) chainVerts.push_back(e.u);
        if (!isClosed) chainVerts.push_back(chain.back().v);

        std::vector<Eigen::Vector3d> dirs(chainVerts.size(), Eigen::Vector3d::Zero());
        if (opts.useExplicitDirection && opts.direction.norm() > 1e-12) {
            const Eigen::Vector3d d = opts.direction.normalized();
            std::fill(dirs.begin(), dirs.end(), d);
        } else {
            for (size_t i = 0; i < chain.size(); ++i) {
                const Eigen::Vector3d& pu = cage.vertices()[static_cast<size_t>(chain[i].u)];
                const Eigen::Vector3d& pv = cage.vertices()[static_cast<size_t>(chain[i].v)];
                const Eigen::Vector3d t = (pv - pu).normalized();
                const Eigen::Vector3d fn = faceNewellNormal(cage.vertices(), cage.faces()[static_cast<size_t>(chain[i].adjFace)]);
                Eigen::Vector3d outDir = t.cross(fn);
                if (outDir.norm() > 1e-12) outDir.normalize();
                const Eigen::Vector3d fc = faceCentroid(cage.vertices(), cage.faces()[static_cast<size_t>(chain[i].adjFace)]);
                if (outDir.dot(0.5 * (pu + pv) - fc) < 0.0) outDir = -outDir;
                dirs[i] += outDir;
                dirs[(i + 1ULL) % chainVerts.size()] += outDir;
            }
            for (size_t i = 0; i < dirs.size(); ++i) {
                if (dirs[i].norm() > 1e-12) dirs[i].normalize();
                else dirs[i] = vNormals[static_cast<size_t>(chainVerts[i])];
            }
        }

        std::vector<int> prevRow = chainVerts;
        for (int s = 1; s <= segs; ++s) {
            const double stepDist = opts.distanceMm * (static_cast<double>(s) / static_cast<double>(segs));
            std::vector<int> nextRow(chainVerts.size());
            for (size_t i = 0; i < chainVerts.size(); ++i) {
                const Eigen::Vector3d p = cage.vertices()[static_cast<size_t>(chainVerts[i])] + stepDist * dirs[i];
                nextRow[i] = cage.addVertex(p);
                res.createdVertices.push_back(nextRow[i]);
            }
            for (size_t i = 0; i < chain.size(); ++i) {
                const size_t iNext = (i + 1ULL) % chainVerts.size();
                // Adjacent face had directed edge u -> v; new quad uses v -> u to keep consistent CCW outward normal
                const int nf = cage.addFace({prevRow[iNext], prevRow[i], nextRow[i], nextRow[iNext]}, 0);
                res.createdFaces.push_back(nf);
            }
            prevRow.swap(nextRow);
        }
    }

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

TopoOpResult SubDTopologyOps::buildReturnFlange(SubDCage& cage,
                                                const std::vector<EdgePair>& boundaryEdges,
                                                const ReturnFlangeOptions& opts)
{
    TopoOpResult res;
    if (cage.empty() || boundaryEdges.empty() ||
        !std::isfinite(opts.flangeWidthMm) || opts.flangeWidthMm <= 1e-3 ||
        !std::isfinite(opts.foldAngleDeg) || opts.foldAngleDeg <= 0.0 || opts.foldAngleDeg >= 180.0) {
        res.errorMessage = "buildReturnFlange: invalid width, fold angle, or empty edge list.";
        return res;
    }

    const auto openEdges = extractOrientedOpenEdges(cage, boundaryEdges);
    if (openEdges.empty()) {
        res.errorMessage = "buildReturnFlange: selected edges are not open boundary edges.";
        return res;
    }

    const auto vNormals = computeVertexNormals(cage);
    const double foldRad = opts.foldAngleDeg * kDegToRad;
    const double normalSign = opts.foldInward ? -1.0 : 1.0;
    const double creaseSharpness = std::clamp(opts.bendCreasePercent, 0.0, 100.0) * 0.1;
    const int spans = std::clamp(opts.depthSpans, 1, 4);
    const int flangeGroup = opts.tagAsSubDFlange
        ? SubDCage::packFaceGroup(SubDCage::kSkinNone, SubDCage::kRegionFlange)
        : 0;
    const Eigen::Vector3d pullDir = (opts.draftPullDir.norm() > 1e-12)
        ? opts.draftPullDir.normalized() : Eigen::Vector3d::UnitZ();

    const auto chains = orderEdgeChains(openEdges);
    for (const auto& chain : chains) {
        const bool isClosed = (chain.front().u == chain.back().v);
        std::vector<int> chainVerts;
        chainVerts.reserve(chain.size() + 1ULL);
        for (const auto& e : chain) chainVerts.push_back(e.u);
        if (!isClosed) chainVerts.push_back(chain.back().v);

        const size_t nCV = chainVerts.size();
        std::vector<Eigen::Vector3d> outInPlane(nCV, Eigen::Vector3d::Zero());
        std::vector<Eigen::Vector3d> tangentAvg(nCV, Eigen::Vector3d::Zero());

        for (size_t i = 0; i < chain.size(); ++i) {
            const size_t iNext = (i + 1ULL) % nCV;
            const Eigen::Vector3d& pu = cage.vertices()[static_cast<size_t>(chain[i].u)];
            const Eigen::Vector3d& pv = cage.vertices()[static_cast<size_t>(chain[i].v)];
            const Eigen::Vector3d t = (pv - pu).normalized();
            const Eigen::Vector3d fn = faceNewellNormal(cage.vertices(), cage.faces()[static_cast<size_t>(chain[i].adjFace)]);
            Eigen::Vector3d b = t.cross(fn);
            if (b.norm() > 1e-12) b.normalize();
            const Eigen::Vector3d fc = faceCentroid(cage.vertices(), cage.faces()[static_cast<size_t>(chain[i].adjFace)]);
            if (b.dot(0.5 * (pu + pv) - fc) < 0.0) b = -b;

            outInPlane[i] += b;
            outInPlane[iNext] += b;
            tangentAvg[i] += t;
            tangentAvg[iNext] += t;
        }

        std::vector<Eigen::Vector3d> flangeDir(nCV);
        for (size_t i = 0; i < nCV; ++i) {
            const Eigen::Vector3d n = vNormals[static_cast<size_t>(chainVerts[i])];
            Eigen::Vector3d b = (outInPlane[i].norm() > 1e-12) ? outInPlane[i].normalized() : Eigen::Vector3d::UnitX();
            b = (b - b.dot(n) * n);
            if (b.norm() > 1e-12) b.normalize();

            Eigen::Vector3d d = std::cos(foldRad) * b + normalSign * std::sin(foldRad) * n;
            if (opts.draftSafeAlign && tangentAvg[i].norm() > 1e-12) {
                const Eigen::Vector3d t = tangentAvg[i].normalized();
                // Face normal is proportional to (d x t); (d x t) . pullDir == d . (t x pullDir).
                const Eigen::Vector3d s = t.cross(pullDir);
                const double sLen = s.norm();
                const Eigen::Vector3d estFaceN = d.cross(t);
                const double estLen = estFaceN.norm();
                const double minSinDraft = std::sin(2.5 * kDegToRad);
                if (sLen > 1e-9 && estLen > 1e-12 && (estFaceN.dot(pullDir) / estLen) < minSinDraft) {
                    const Eigen::Vector3d sHat = s / sLen;
                    Eigen::Vector3d dNoS = d - d.dot(sHat) * sHat;
                    if (dNoS.norm() <= 1e-9) dNoS = (normalSign * n) - (normalSign * n).dot(sHat) * sHat;
                    if (dNoS.norm() > 1e-9) {
                        dNoS.normalize();
                        const double tiltSin = std::clamp(std::sin(3.0 * kDegToRad) / sLen,
                                                          std::sin(3.0 * kDegToRad), 0.70);
                        const double tiltCos = std::sqrt(std::max(0.0, 1.0 - tiltSin * tiltSin));
                        d = tiltCos * dNoS + tiltSin * sHat;
                    }
                }
            }
            flangeDir[i] = (d.norm() > 1e-12) ? d.normalized() : (normalSign * n);
        }

        // Anti-fold concave corner guard: clamp local width scale if extruded edge reverses direction
        std::vector<double> alpha(nCV, 1.0);
        if (opts.antiFoldClamp) {
            for (int pass = 0; pass < 4; ++pass) {
                bool changed = false;
                for (size_t i = 0; i < chain.size(); ++i) {
                    const size_t iNext = (i + 1ULL) % nCV;
                    const Eigen::Vector3d e0 = cage.vertices()[static_cast<size_t>(chainVerts[iNext])] -
                                               cage.vertices()[static_cast<size_t>(chainVerts[i])];
                    const double e0Sq = e0.squaredNorm();
                    if (e0Sq <= 1e-12) continue;
                    const Eigen::Vector3d de = (alpha[iNext] * opts.flangeWidthMm) * flangeDir[iNext] -
                                               (alpha[i] * opts.flangeWidthMm) * flangeDir[i];
                    const double proj = (e0 + de).dot(e0);
                    if (proj < 0.25 * e0Sq) {
                        const double denom = -de.dot(e0);
                        if (denom > 1e-12) {
                            const double sc = std::clamp((0.70 * e0Sq) / denom, 0.25, 0.95);
                            alpha[i] = std::max(0.20, alpha[i] * sc);
                            alpha[iNext] = std::max(0.20, alpha[iNext] * sc);
                            changed = true;
                        }
                    }
                }
                if (!changed) break;
            }
            for (double a : alpha) {
                if (a < 0.995) res.clampedCornerCount++;
            }
        }

        std::vector<int> prevRow = chainVerts;
        for (int s = 1; s <= spans; ++s) {
            const double frac = static_cast<double>(s) / static_cast<double>(spans);
            std::vector<int> nextRow(nCV);
            for (size_t i = 0; i < nCV; ++i) {
                const Eigen::Vector3d p = cage.vertices()[static_cast<size_t>(chainVerts[i])] +
                                          (frac * alpha[i] * opts.flangeWidthMm) * flangeDir[i];
                nextRow[i] = cage.addVertex(p);
                res.createdVertices.push_back(nextRow[i]);
            }
            for (size_t i = 0; i < chain.size(); ++i) {
                const size_t iNext = (i + 1ULL) % nCV;
                const int nf = cage.addFace({prevRow[iNext], prevRow[i], nextRow[i], nextRow[iNext]}, flangeGroup);
                res.createdFaces.push_back(nf);
            }
            prevRow.swap(nextRow);
        }

        // Tag & crease fold edges along the bend line
        for (const auto& e : chain) {
            if (creaseSharpness > 0.0) cage.setEdgeCrease(e.u, e.v, creaseSharpness);
            if (opts.tagAsSubDFlange) cage.setEdgeBoundaryTag(e.u, e.v, SubDCage::kRegionFlange);
            res.createdEdges.emplace_back(e.u, e.v);
        }
    }

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

} // namespace TubeCAD::SubDCore
