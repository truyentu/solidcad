// libs/TubeCAD.SubDCore/src/SubDQuadizeOps.cpp
// Layer 1 pure C++17 + Eigen3 mixed tri/ngon -> 100% quad manifold converter (SF-22).
// Phase 1 pairs compatible adjacent triangles; Phase 2 performs midpoint-centroid quadization
// preserving 100% creases, boundary groups, boundary tags, pinned & free-pull vertices.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, NO C++ EXCEPTIONS.

#include <TubeCAD/SubDCore/SubDQuadizeOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRadToDeg = 180.0 / kPi;

Eigen::Vector3d triNormal(const std::vector<Eigen::Vector3d>& V, int a, int b, int c) noexcept
{
    const Eigen::Vector3d n = (V[static_cast<size_t>(b)] - V[static_cast<size_t>(a)])
                                  .cross(V[static_cast<size_t>(c)] - V[static_cast<size_t>(a)]);
    const double l = n.norm();
    if (l > 1e-12) return n / l;
    return Eigen::Vector3d::Zero();
}

// Given two triangles fA and fB sharing edge (u, v), orient quad (a0, a1, a2, a3) matching fA's winding.
bool buildMergedQuad(const std::vector<int>& fA,
                     const std::vector<int>& fB,
                     int sharedU,
                     int sharedV,
                     std::array<int, 4>& outQuad) noexcept
{
    if (fA.size() != 3ULL || fB.size() != 3ULL) return false;
    int posA = -1;
    int dirU = sharedU, dirV = sharedV;
    for (int k = 0; k < 3; ++k) {
        const int a = fA[static_cast<size_t>(k)];
        const int b = fA[static_cast<size_t>((k + 1) % 3)];
        if ((a == sharedU && b == sharedV) || (a == sharedV && b == sharedU)) {
            posA = k;
            dirU = a;
            dirV = b;
            break;
        }
    }
    if (posA < 0) return false;
    const int oppA = fA[static_cast<size_t>((posA + 2) % 3)];

    // Find opposite vertex in fB (must not be dirU or dirV, and fB should have opposite half-edge dirV -> dirU)
    int oppB = -1;
    bool bHasOppositeHalfEdge = false;
    for (int k = 0; k < 3; ++k) {
        const int a = fB[static_cast<size_t>(k)];
        const int b = fB[static_cast<size_t>((k + 1) % 3)];
        if (a == dirV && b == dirU) {
            bHasOppositeHalfEdge = true;
            oppB = fB[static_cast<size_t>((k + 2) % 3)];
            break;
        }
    }
    if (!bHasOppositeHalfEdge || oppB < 0 || oppB == oppA) return false;

    // fA = (dirU, dirV, oppA), fB = (dirV, dirU, oppB) -> merged CCW quad = (dirU, oppB, dirV, oppA)
    outQuad = {dirU, oppB, dirV, oppA};
    return true;
}

double scoreQuadQuality(const std::vector<Eigen::Vector3d>& V,
                        const std::array<int, 4>& q,
                        const Eigen::Vector3d& nA,
                        const Eigen::Vector3d& nB,
                        const QuadizeOptions& opts) noexcept
{
    if (nA.squaredNorm() < 0.5 || nB.squaredNorm() < 0.5) return -1.0;
    const double cosDih = std::clamp(nA.dot(nB), -1.0, 1.0);
    const double dihDeg = std::acos(cosDih) * kRadToDeg;
    if (dihDeg > opts.maxDihedralAngleDeg) return -1.0;

    const Eigen::Vector3d avgN = (nA + nB).normalized();
    double minAngDeg = 180.0;
    double angleDeviationSum = 0.0;
    for (int k = 0; k < 4; ++k) {
        const auto& pPrev = V[static_cast<size_t>(q[(k + 3) % 4])];
        const auto& pCurr = V[static_cast<size_t>(q[k])];
        const auto& pNext = V[static_cast<size_t>(q[(k + 1) % 4])];
        const Eigen::Vector3d e1 = pNext - pCurr;
        const Eigen::Vector3d e2 = pPrev - pCurr;
        const double l1 = e1.norm(), l2 = e2.norm();
        if (l1 <= 1e-9 || l2 <= 1e-9) return -1.0;
        // Strict convexity check relative to avgN
        if (e1.cross(e2).dot(avgN) <= 1e-9) return -1.0;
        const double angDeg = std::acos(std::clamp(e1.dot(e2) / (l1 * l2), -1.0, 1.0)) * kRadToDeg;
        minAngDeg = std::min(minAngDeg, angDeg);
        angleDeviationSum += std::abs(angDeg - 90.0);
    }
    if (minAngDeg < opts.minQuadAngleDeg) return -1.0;

    const double planarity = 1.0 - (dihDeg / std::max(opts.maxDihedralAngleDeg, 1.0));
    const double rectScore = std::max(0.0, 1.0 - angleDeviationSum / 360.0);
    return 0.55 * rectScore + 0.45 * planarity;
}

SubDCage runMidpointCentroidQuadize(const SubDCage& src)
{
    SubDCage out;
    const size_t nOrigV = src.vertexCount();
    const auto& V = src.vertices();

    // 1. Copy all original vertices & exact Pin / Free-Pull memberships
    for (size_t i = 0; i < nOrigV; ++i) {
        out.addVertex(V[i]);
    }
    for (int pv : src.pinnedVertices()) out.setVertexPinned(pv, true);
    for (int fv : src.freePullVertices()) out.setVertexFreePull(fv, true);

    // 2. Create 1 unique midpoint vertex per edge in deterministic sorted key order (Desktop <-> WASM parity)
    std::unordered_map<uint64_t, int> edgeMid;
    const auto edgeMap = src.buildEdgeMap();
    std::vector<uint64_t> sortedEdgeKeys;
    sortedEdgeKeys.reserve(edgeMap.size());
    for (const auto& kv : edgeMap) sortedEdgeKeys.push_back(kv.first);
    std::sort(sortedEdgeKeys.begin(), sortedEdgeKeys.end());
    edgeMid.reserve(edgeMap.size() * 2ULL + 8ULL);

    for (uint64_t eKey : sortedEdgeKeys) {
        const auto& inc = edgeMap.at(eKey);
        const int a = inc.v0;
        const int b = inc.v1;
        const int mId = out.addVertex(0.5 * (V[static_cast<size_t>(a)] + V[static_cast<size_t>(b)]));
        edgeMid[eKey] = mId;

        const double cr = src.edgeCrease(a, b);
        if (cr > 0.0) {
            out.setEdgeCrease(a, mId, cr);
            out.setEdgeCrease(mId, b, cr);
        }
        const int bTag = src.edgeBoundaryTag(a, b);
        if (bTag != 0) {
            out.setEdgeBoundaryTag(a, mId, bTag);
            out.setEdgeBoundaryTag(mId, b, bTag);
        }
        if (src.isVertexPinned(a) && src.isVertexPinned(b)) {
            out.setVertexPinned(mId, true);
        } else if (src.isVertexFreePull(a) && src.isVertexFreePull(b)) {
            out.setVertexFreePull(mId, true);
        }
    }

    // 3. Split every k-gon face into k pure quads around its centroid
    for (size_t fi = 0; fi < src.faceCount(); ++fi) {
        const auto& f = src.faces()[fi];
        const size_t fn = f.size();
        Eigen::Vector3d c = Eigen::Vector3d::Zero();
        bool allPinned = true;
        bool allFree = true;
        for (int vi : f) {
            c += V[static_cast<size_t>(vi)];
            if (!src.isVertexPinned(vi)) allPinned = false;
            if (!src.isVertexFreePull(vi)) allFree = false;
        }
        c /= static_cast<double>(fn);
        const int cId = out.addVertex(c);
        if (allPinned) out.setVertexPinned(cId, true);
        else if (allFree) out.setVertexFreePull(cId, true);

        const int grp = src.faceBoundaryGroup(static_cast<int>(fi));
        std::vector<int> mids(fn);
        for (size_t k = 0; k < fn; ++k) {
            mids[k] = edgeMid[SubDCage::makeEdgeKey(f[k], f[(k + 1ULL) % fn])];
        }
        for (size_t k = 0; k < fn; ++k) {
            const int prevMid = mids[(k + fn - 1ULL) % fn];
            out.addFace({f[k], mids[k], cId, prevMid}, grp);
        }
    }
    return out;
}

} // namespace

QuadizeResult SubDQuadizeOps::quadizeCage(const SubDCage& input, const QuadizeOptions& opts)
{
    QuadizeResult res;
    CageTopologyStats inStats{};
    if (!input.validate(inStats, &res.errorMessage)) {
        res.diagnosticCode = "ERR_QUADIZE_INVALID_CAGE";
        return res;
    }

    res.inputNonQuadCount = static_cast<int>(inStats.faceCount - inStats.quadFaceCount);
    if (res.inputNonQuadCount == 0) {
        res.ok = true;
        res.cage = input;
        res.stats = inStats;
        res.preservedCreaseEdges = static_cast<int>(inStats.creaseEdgeCount);
        res.preservedPinnedCount = static_cast<int>(input.pinnedVertices().size());
        return res;
    }

    // Phase 1: Score and greedily pair compatible adjacent triangles into quads
    struct PairCandidate {
        int fA = -1;
        int fB = -1;
        uint64_t sharedEdgeKey = 0;
        std::array<int, 4> quad{};
        double score = -1.0;
    };

    const auto& V = input.vertices();
    const auto edgeMap = input.buildEdgeMap();
    std::vector<PairCandidate> candidates;

    for (const auto& kv : edgeMap) {
        const auto& inc = kv.second;
        if (inc.incidentFaces.size() != 2ULL) continue;
        const int fA = inc.incidentFaces[0];
        const int fB = inc.incidentFaces[1];
        const auto& fvA = input.faces()[static_cast<size_t>(fA)];
        const auto& fvB = input.faces()[static_cast<size_t>(fB)];
        if (fvA.size() != 3ULL || fvB.size() != 3ULL) continue;

        if (!opts.allowBreakHardCreases &&
            input.edgeCrease(inc.v0, inc.v1) >= SubDCage::kHardCreaseSharpness - 1e-6) {
            continue;
        }
        if (input.edgeBoundaryTag(inc.v0, inc.v1) != 0) continue;
        if (!opts.allowCrossBoundaryGroups &&
            input.faceBoundaryGroup(fA) != input.faceBoundaryGroup(fB)) {
            continue;
        }

        std::array<int, 4> q{};
        if (!buildMergedQuad(fvA, fvB, inc.v0, inc.v1, q)) continue;
        const Eigen::Vector3d nA = triNormal(V, fvA[0], fvA[1], fvA[2]);
        const Eigen::Vector3d nB = triNormal(V, fvB[0], fvB[1], fvB[2]);
        const double sc = scoreQuadQuality(V, q, nA, nB, opts);
        if (sc >= 0.0) {
            candidates.push_back({fA, fB, kv.first, q, sc});
        }
    }

    std::sort(candidates.begin(), candidates.end(),
              [](const PairCandidate& a, const PairCandidate& b) {
                  if (std::abs(a.score - b.score) > 1e-12) return a.score > b.score;
                  return a.sharedEdgeKey < b.sharedEdgeKey;
              });

    std::vector<uint8_t> faceUsed(input.faceCount(), 0);
    std::unordered_set<uint64_t> dissolvedEdges;
    SubDCage phase1;
    for (const auto& p : V) phase1.addVertex(p);
    for (int pv : input.pinnedVertices()) phase1.setVertexPinned(pv, true);
    for (int fv : input.freePullVertices()) phase1.setVertexFreePull(fv, true);

    for (const auto& cand : candidates) {
        if (faceUsed[static_cast<size_t>(cand.fA)] || faceUsed[static_cast<size_t>(cand.fB)]) continue;
        faceUsed[static_cast<size_t>(cand.fA)] = 1;
        faceUsed[static_cast<size_t>(cand.fB)] = 1;
        dissolvedEdges.insert(cand.sharedEdgeKey);
        phase1.addFace({cand.quad[0], cand.quad[1], cand.quad[2], cand.quad[3]},
                       input.faceBoundaryGroup(cand.fA));
        res.pairedTriangleQuads++;
    }

    int remainingNonQuads = 0;
    for (size_t fi = 0; fi < input.faceCount(); ++fi) {
        if (faceUsed[fi]) continue;
        const auto& fv = input.faces()[fi];
        if (fv.size() != 4ULL) remainingNonQuads++;
        phase1.addFace(fv, input.faceBoundaryGroup(static_cast<int>(fi)));
    }

    // Preserve all non-dissolved edge creases and boundary tags onto Phase 1 cage
    for (const auto& kv : input.edgeCreases()) {
        if (dissolvedEdges.count(kv.first) > 0ULL) continue;
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        phase1.setEdgeCrease(a, b, kv.second);
    }
    for (const auto& kv : input.edgeBoundaryTags()) {
        if (dissolvedEdges.count(kv.first) > 0ULL) continue;
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        phase1.setEdgeBoundaryTag(a, b, kv.second);
    }

    // Phase 2: If any non-quads remain, perform global midpoint-centroid quadization for 100% quad manifold
    SubDCage finalCage;
    if (remainingNonQuads == 0) {
        res.usedPhase2Subdivision = false;
        finalCage = std::move(phase1);
    } else {
        res.usedPhase2Subdivision = true;
        finalCage = runMidpointCentroidQuadize(phase1);
    }

    res.ok = finalCage.validate(res.stats, &res.errorMessage) &&
             (res.stats.nonManifoldEdgeCount == 0ULL) &&
             (std::abs(res.stats.quadRatio - 1.0) <= 1e-12);
    if (res.ok) {
        res.preservedCreaseEdges = static_cast<int>(res.stats.creaseEdgeCount);
        res.preservedPinnedCount = static_cast<int>(finalCage.pinnedVertices().size());
        res.cage = std::move(finalCage);
    } else {
        res.diagnosticCode = "ERR_QUADIZE_FAILED";
    }
    return res;
}

} // namespace TubeCAD::SubDCore
