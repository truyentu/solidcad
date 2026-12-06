// libs/TubeCAD.SubDCore/src/SubDTopoBridgeFillDissolve.cpp
// Layer 1 Sub-D topology operators: bridgeEdgeLoops, quadFillHole, smartFill, mergeVertices.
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

bool extractOrderedBoundaryChain(const SubDCage& cage,
                                 const std::vector<EdgePair>& edges,
                                 std::vector<int>& outVerts,
                                 bool& outClosed,
                                 Eigen::Vector3d& outAvgNormal)
{
    outVerts.clear();
    outClosed = false;
    outAvgNormal.setZero();
    const auto edgeMap = cage.buildEdgeMap();

    struct DirE { int u, v; };
    std::vector<DirE> dirEdges;
    std::unordered_set<uint64_t> seen;
    for (const auto& ep : edges) {
        const uint64_t key = SubDCage::makeEdgeKey(ep.first, ep.second);
        if (!seen.insert(key).second) continue;
        const auto it = edgeMap.find(key);
        if (it == edgeMap.end() || it->second.incidentFaces.size() != 1ULL) continue;
        const int fi = it->second.incidentFaces[0];
        const auto& fv = cage.faces()[static_cast<size_t>(fi)];
        outAvgNormal += polyNormal(cage.vertices(), fv);
        for (size_t k = 0; k < fv.size(); ++k) {
            const int a = fv[k];
            const int b = fv[(k + 1ULL) % fv.size()];
            if (SubDCage::makeEdgeKey(a, b) == key) {
                dirEdges.push_back({a, b});
                break;
            }
        }
    }
    if (dirEdges.empty()) return false;
    if (outAvgNormal.norm() > 1e-12) outAvgNormal.normalize();

    std::unordered_map<int, int> nextV;
    std::unordered_map<int, int> inDeg;
    for (const auto& de : dirEdges) {
        nextV[de.u] = de.v;
        inDeg[de.v]++;
    }
    int startV = dirEdges.front().u;
    for (const auto& de : dirEdges) {
        if (inDeg[de.u] == 0) { startV = de.u; break; }
    }

    int cur = startV;
    std::unordered_set<int> vis;
    while (vis.insert(cur).second) {
        outVerts.push_back(cur);
        const auto it = nextV.find(cur);
        if (it == nextV.end()) break;
        cur = it->second;
        if (cur == startV) { outClosed = true; break; }
    }
    return outVerts.size() >= 2ULL;
}

bool edgeMatchesExistingFaceDirection(const SubDCage& cage, int u, int v)
{
    for (const auto& f : cage.faces()) {
        for (size_t k = 0; k < f.size(); ++k) {
            if (f[k] == u && f[(k + 1ULL) % f.size()] == v) return true;
        }
    }
    return false;
}

} // namespace

TopoOpResult SubDTopologyOps::bridgeEdgeLoops(SubDCage& cage,
                                              const std::vector<EdgePair>& loopA,
                                              const std::vector<EdgePair>& loopB,
                                              const BridgeOptions& opts)
{
    TopoOpResult res;
    if (cage.empty() || loopA.empty() || loopB.empty()) {
        res.errorMessage = "bridgeEdgeLoops: empty loop selection.";
        return res;
    }

    std::vector<int> vertsA, vertsB;
    bool closedA = false, closedB = false;
    Eigen::Vector3d nA, nB;
    if (!extractOrderedBoundaryChain(cage, loopA, vertsA, closedA, nA) ||
        !extractOrderedBoundaryChain(cage, loopB, vertsB, closedB, nB)) {
        res.errorMessage = "bridgeEdgeLoops: inputs must be valid open boundary edge chains.";
        return res;
    }
    if (closedA != closedB) {
        res.errorMessage = "bridgeEdgeLoops: cannot bridge an open chain with a closed loop.";
        return res;
    }

    // Standard bridge aligns chain A (u->v on face A, so twin on bridge is v->u) against chain B reversed
    std::vector<int> bAligned = vertsB;
    std::reverse(bAligned.begin(), bAligned.end());
    if (opts.flipDirection) std::reverse(bAligned.begin(), bAligned.end());

    // Auto-untwist: for closed loops keep consistent half-edge orientation and search all cyclic shifts;
    // for open chains choose forward vs reverse minimizing chord length.
    if (opts.autoUntwist) {
        auto pairCost = [&](const std::vector<int>& a, const std::vector<int>& b) {
            double c = 0.0;
            const size_t kMax = std::max(a.size(), b.size());
            for (size_t i = 0; i < kMax; ++i) {
                const size_t ia = (i * a.size()) / kMax;
                const size_t ib = (i * b.size()) / kMax;
                c += (cage.vertices()[static_cast<size_t>(a[ia])] -
                      cage.vertices()[static_cast<size_t>(b[ib])]).squaredNorm();
            }
            return c;
        };
        if (closedA && bAligned.size() >= 2ULL) {
            size_t bestSh = 0;
            double bestC = std::numeric_limits<double>::infinity();
            for (size_t sh = 0; sh < bAligned.size(); ++sh) {
                std::vector<int> rot = bAligned;
                std::rotate(rot.begin(), rot.begin() + static_cast<std::ptrdiff_t>(sh), rot.end());
                const double c = pairCost(vertsA, rot);
                if (c < bestC) { bestC = c; bestSh = sh; }
            }
            if (bestSh > 0) {
                std::rotate(bAligned.begin(), bAligned.begin() + static_cast<std::ptrdiff_t>(bestSh), bAligned.end());
            }
        } else if (!closedA) {
            std::vector<int> bRev = bAligned;
            std::reverse(bRev.begin(), bRev.end());
            if (pairCost(vertsA, bRev) < pairCost(vertsA, bAligned)) {
                bAligned.swap(bRev);
            }
        }
    }
    if (closedA && opts.twistOffset != 0 && !bAligned.empty()) {
        const int n = static_cast<int>(bAligned.size());
        const int sh = ((opts.twistOffset % n) + n) % n;
        std::rotate(bAligned.begin(), bAligned.begin() + sh, bAligned.end());
    }

    const int segs = std::clamp(opts.segments, 1, 16);
    const Eigen::Vector3d bulgeN = ((nA + nB).norm() > 1e-12) ? (nA + nB).normalized() : Eigen::Vector3d::UnitZ();
    const double tension = std::clamp(opts.tension, -1.0, 1.0);

    // Equal edge counts: pure quad bridge
    if (vertsA.size() == bAligned.size()) {
        const size_t nPts = vertsA.size();
        const size_t nEdges = closedA ? nPts : (nPts - 1ULL);
        std::vector<std::vector<int>> rows(static_cast<size_t>(segs + 1));
        rows[0] = vertsA;
        rows[static_cast<size_t>(segs)] = bAligned;
        for (int s = 1; s < segs; ++s) {
            const double t = static_cast<double>(s) / static_cast<double>(segs);
            const double arch = 4.0 * t * (1.0 - t) * tension;
            rows[static_cast<size_t>(s)].resize(nPts);
            for (size_t i = 0; i < nPts; ++i) {
                const auto& pA = cage.vertices()[static_cast<size_t>(vertsA[i])];
                const auto& pB = cage.vertices()[static_cast<size_t>(bAligned[i])];
                const double span = (pB - pA).norm();
                const Eigen::Vector3d pos = (1.0 - t) * pA + t * pB + (arch * 0.25 * span) * bulgeN;
                const int nv = cage.addVertex(pos);
                rows[static_cast<size_t>(s)][i] = nv;
                res.createdVertices.push_back(nv);
            }
        }
        // Choose consistent winding so bridge face's edge on A is twin of A's existing half-edge
        const bool flipWinding = edgeMatchesExistingFaceDirection(cage, rows[0][0], rows[0][1]);
        for (int s = 0; s < segs; ++s) {
            for (size_t i = 0; i < nEdges; ++i) {
                const size_t in = (i + 1ULL) % nPts;
                std::vector<int> q = flipWinding
                    ? std::vector<int>{rows[static_cast<size_t>(s)][in], rows[static_cast<size_t>(s)][i],
                                       rows[static_cast<size_t>(s + 1)][i], rows[static_cast<size_t>(s + 1)][in]}
                    : std::vector<int>{rows[static_cast<size_t>(s)][i], rows[static_cast<size_t>(s)][in],
                                       rows[static_cast<size_t>(s + 1)][in], rows[static_cast<size_t>(s + 1)][i]};
                res.createdFaces.push_back(cage.addFace(q, 0));
            }
        }
    } else {
        // Unequal edge counts: insert clean transition ring stepping from denser chain to sparser chain
        const bool aDenser = (vertsA.size() > bAligned.size());
        const auto& hi = aDenser ? vertsA : bAligned;
        const auto& lo = aDenser ? bAligned : vertsA;
        const size_t nHiE = closedA ? hi.size() : (hi.size() - 1ULL);
        const size_t nLoE = closedA ? lo.size() : (lo.size() - 1ULL);

        // Create an intermediate ring matching lo vertex count at t = 0.5
        std::vector<int> midRow(lo.size());
        for (size_t j = 0; j < lo.size(); ++j) {
            const size_t hiIdx = std::min<size_t>(hi.size() - 1U, (j * nHiE) / std::max<size_t>(1U, nLoE));
            const Eigen::Vector3d pos = 0.5 * (cage.vertices()[static_cast<size_t>(hi[hiIdx])] +
                                               cage.vertices()[static_cast<size_t>(lo[j])]);
            midRow[j] = cage.addVertex(pos);
            res.createdVertices.push_back(midRow[j]);
        }

        // Connect lo <-> midRow with pure quads
        const bool flipLo = edgeMatchesExistingFaceDirection(cage, lo[0], lo[1]);
        for (size_t j = 0; j < nLoE; ++j) {
            const size_t jn = (j + 1ULL) % lo.size();
            std::vector<int> q = flipLo
                ? std::vector<int>{lo[jn], lo[j], midRow[j], midRow[jn]}
                : std::vector<int>{lo[j], lo[jn], midRow[jn], midRow[j]};
            res.createdFaces.push_back(cage.addFace(q, 0));
        }

        // Connect hi <-> midRow via clean fan/quad transition faces with STRICTLY opposite midRow
        // half-edges (flipHi = !flipLo) so the bridged surface is always orientable for OpenSubdiv!
        const bool flipHi = !flipLo;
        size_t hiCursor = 0;
        for (size_t j = 0; j < nLoE; ++j) {
            const size_t jn = (j + 1ULL) % lo.size();
            const size_t hiEnd = ((j + 1ULL) * nHiE) / nLoE;
            const size_t hiSpan = std::max<size_t>(1ULL, hiEnd - hiCursor);
            if (hiSpan == 1ULL) {
                const size_t i0 = hiCursor % hi.size();
                const size_t i1 = (hiCursor + 1ULL) % hi.size();
                std::vector<int> q = flipHi
                    ? std::vector<int>{hi[i1], hi[i0], midRow[j], midRow[jn]}
                    : std::vector<int>{hi[i0], hi[i1], midRow[jn], midRow[j]};
                res.createdFaces.push_back(cage.addFace(q, 0));
            } else {
                // Split into hiSpan-1 triangles + 1 quad converging cleanly to midRow[j], midRow[jn]
                for (size_t s = 0; s < hiSpan; ++s) {
                    const size_t i0 = (hiCursor + s) % hi.size();
                    const size_t i1 = (hiCursor + s + 1ULL) % hi.size();
                    if (s + 1ULL < hiSpan) {
                        std::vector<int> tri = flipHi
                            ? std::vector<int>{hi[i1], hi[i0], midRow[j]}
                            : std::vector<int>{hi[i0], hi[i1], midRow[j]};
                        res.createdFaces.push_back(cage.addFace(tri, 0));
                    } else {
                        std::vector<int> q = flipHi
                            ? std::vector<int>{hi[i1], hi[i0], midRow[j], midRow[jn]}
                            : std::vector<int>{hi[i0], hi[i1], midRow[jn], midRow[j]};
                        res.createdFaces.push_back(cage.addFace(q, 0));
                    }
                }
            }
            hiCursor = hiEnd;
        }
    }

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

TopoOpResult SubDTopologyOps::quadFillHole(SubDCage& cage,
                                           const std::vector<int>& orderedBoundaryLoop,
                                           int rotationOffset)
{
    TopoOpResult res;
    const size_t L = orderedBoundaryLoop.size();
    if (L < 4ULL || (L % 2ULL) != 0ULL) {
        res.errorMessage = "quadFillHole: requires an even closed boundary loop with >= 4 vertices.";
        return res;
    }

    std::vector<int> loop = orderedBoundaryLoop;
    // Orient loop as missing twin half-edges of adjacent faces
    if (edgeMatchesExistingFaceDirection(cage, loop[0], loop[1])) {
        std::reverse(loop.begin(), loop.end());
    }
    const int rot = ((rotationOffset % static_cast<int>(L)) + static_cast<int>(L)) % static_cast<int>(L);
    if (rot > 0) std::rotate(loop.begin(), loop.begin() + rot, loop.end());

    if (L == 4ULL) {
        res.createdFaces.push_back(cage.addFace(loop, 0));
        CageTopologyStats st{};
        res.ok = cage.validate(st, &res.errorMessage);
        return res;
    }

    // Partition 2*M loop into 4 sides: bottom (a), right (b), top (a), left (b) with 2*(a + b) = L
    const size_t half = L / 2ULL;
    const size_t a = half / 2ULL;
    const size_t b = half - a;

    std::vector<std::vector<int>> grid(b + 1ULL, std::vector<int>(a + 1ULL, -1));
    for (size_t i = 0; i <= a; ++i) grid[0][i] = loop[i];
    for (size_t j = 0; j <= b; ++j) grid[j][a] = loop[a + j];
    for (size_t i = 0; i <= a; ++i) grid[b][a - i] = loop[a + b + i];
    for (size_t j = 0; j < b; ++j) grid[b - j][0] = loop[2ULL * a + b + j];

    // Bilinear Coons patch for smooth interior vertex placement
    const auto& V = cage.vertices();
    const Eigen::Vector3d c00 = V[static_cast<size_t>(grid[0][0])];
    const Eigen::Vector3d c10 = V[static_cast<size_t>(grid[0][a])];
    const Eigen::Vector3d c11 = V[static_cast<size_t>(grid[b][a])];
    const Eigen::Vector3d c01 = V[static_cast<size_t>(grid[b][0])];

    for (size_t j = 1; j < b; ++j) {
        const double v = static_cast<double>(j) / static_cast<double>(b);
        const Eigen::Vector3d leftP = V[static_cast<size_t>(grid[j][0])];
        const Eigen::Vector3d rightP = V[static_cast<size_t>(grid[j][a])];
        for (size_t i = 1; i < a; ++i) {
            const double u = static_cast<double>(i) / static_cast<double>(a);
            const Eigen::Vector3d botP = V[static_cast<size_t>(grid[0][i])];
            const Eigen::Vector3d topP = V[static_cast<size_t>(grid[b][i])];
            const Eigen::Vector3d bilin = (1.0 - u) * (1.0 - v) * c00 + u * (1.0 - v) * c10 +
                                          u * v * c11 + (1.0 - u) * v * c01;
            const Eigen::Vector3d pos = (1.0 - v) * botP + v * topP + (1.0 - u) * leftP + u * rightP - bilin;
            grid[j][i] = cage.addVertex(pos);
            res.createdVertices.push_back(grid[j][i]);
        }
    }

    for (size_t j = 0; j < b; ++j) {
        for (size_t i = 0; i < a; ++i) {
            res.createdFaces.push_back(cage.addFace({grid[j][i], grid[j][i + 1ULL],
                                                     grid[j + 1ULL][i + 1ULL], grid[j + 1ULL][i]}, 0));
        }
    }

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

TopoOpResult SubDTopologyOps::smartFill(SubDCage& cage, const std::vector<int>& orderedBoundaryLoop)
{
    TopoOpResult res;
    const size_t L = orderedBoundaryLoop.size();
    if (L < 3ULL) {
        res.errorMessage = "smartFill: requires at least 3 boundary vertices.";
        return res;
    }
    if (L >= 4ULL && (L % 2ULL) == 0ULL) {
        return quadFillHole(cage, orderedBoundaryLoop, 0);
    }

    std::vector<int> loop = orderedBoundaryLoop;
    if (edgeMatchesExistingFaceDirection(cage, loop[0], loop[1])) {
        std::reverse(loop.begin(), loop.end());
    }

    if (L == 3ULL) {
        res.createdFaces.push_back(cage.addFace(loop, 0));
    } else {
        Eigen::Vector3d cen = Eigen::Vector3d::Zero();
        for (int vi : loop) cen += cage.vertices()[static_cast<size_t>(vi)];
        cen /= static_cast<double>(L);
        const int cid = cage.addVertex(cen);
        res.createdVertices.push_back(cid);
        for (size_t k = 0; k < L; ++k) {
            res.createdFaces.push_back(cage.addFace({loop[k], loop[(k + 1ULL) % L], cid}, 0));
        }
    }

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

TopoOpResult SubDTopologyOps::mergeVertices(SubDCage& cage,
                                            const std::vector<int>& vertexIndices,
                                            MergeMode mode)
{
    TopoOpResult res;
    if (cage.empty() || vertexIndices.size() < 2ULL) {
        res.errorMessage = "mergeVertices: requires at least 2 vertices.";
        return res;
    }

    const int nV = static_cast<int>(cage.vertexCount());
    std::vector<int> uniq;
    std::unordered_set<int> mergeSet;
    for (int vi : vertexIndices) {
        if (vi >= 0 && vi < nV && mergeSet.insert(vi).second) uniq.push_back(vi);
    }
    if (uniq.size() < 2ULL) {
        res.errorMessage = "mergeVertices: requires at least 2 distinct valid vertices.";
        return res;
    }

    const int targetV = (mode == MergeMode::Last) ? uniq.back() : uniq.front();
    if (mode == MergeMode::Center) {
        Eigen::Vector3d c = Eigen::Vector3d::Zero();
        for (int vi : uniq) c += cage.vertices()[static_cast<size_t>(vi)];
        cage.vertices()[static_cast<size_t>(targetV)] = c / static_cast<double>(uniq.size());
    }

    std::vector<std::vector<int>> keptFaces;
    std::vector<int> keptGroups;
    for (size_t fi = 0; fi < cage.faceCount(); ++fi) {
        std::vector<int> nf;
        for (int vi : cage.faces()[fi]) {
            const int mapped = mergeSet.count(vi) ? targetV : vi;
            if (nf.empty() || nf.back() != mapped) nf.push_back(mapped);
        }
        if (nf.size() >= 2ULL && nf.front() == nf.back()) nf.pop_back();
        std::unordered_set<int> fUniq(nf.begin(), nf.end());
        if (nf.size() >= 3ULL && fUniq.size() == nf.size()) {
            keptFaces.push_back(std::move(nf));
            keptGroups.push_back(cage.faceBoundaryGroup(static_cast<int>(fi)));
        }
    }

    cage.faces() = std::move(keptFaces);
    for (size_t i = 0; i < keptGroups.size(); ++i) {
        cage.setFaceBoundaryGroup(static_cast<int>(i), keptGroups[i]);
    }
    compactUnusedVertices(cage);

    CageTopologyStats st{};
    res.ok = cage.validate(st, &res.errorMessage);
    return res;
}

} // namespace TubeCAD::SubDCore
