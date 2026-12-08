// libs/TubeCAD.SurfaceBRep/src/OcctPatchPacking.cpp
// Private Layer 2 helper: Exact 12-pole-overlap rectangular M x N regular C2 Face Packing.

#include "OcctPatchPacking.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

namespace TubeCAD::SurfaceBRep::Detail {

namespace {

constexpr double kPoleMatchTolMm = 1e-5;
constexpr double kEdgeHashCellMm = 0.05;

struct OrientedPatch {
    int patchIdx = -1;
    int rot = 0; // 0, 1, 2, 3 CCW 90-deg turns
    std::array<Eigen::Vector3d, 16> poles{};
    uint8_t boundaryMask = 0;
    uint8_t transitionMask = 0;
    uint8_t hardCreaseMask = 0;
    int depth = 0;
    int groupTag = 0;
    int baseFaceId = -1;
};

inline uint8_t rotateMaskCCW(uint8_t mask, int rot) noexcept
{
    uint8_t out = 0;
    for (int b = 0; b < 4; ++b) {
        if (mask & (1U << b)) {
            out |= static_cast<uint8_t>(1U << ((b + rot) & 3));
        }
    }
    return out;
}

OrientedPatch makeOrientedPatch(const SubDCore::BSplinePatchData& pd, int patchIdx, int rot)
{
    OrientedPatch op;
    op.patchIdx = patchIdx;
    op.rot = rot & 3;
    op.poles = pd.controlPoints;
    for (int k = 0; k < op.rot; ++k) {
        std::array<Eigen::Vector3d, 16> next{};
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                next[4 * r + c] = op.poles[4 * (3 - c) + r];
            }
        }
        op.poles = next;
    }
    op.boundaryMask = rotateMaskCCW(pd.boundaryMask, op.rot);
    op.transitionMask = rotateMaskCCW(pd.transitionMask, op.rot);
    op.hardCreaseMask = rotateMaskCCW(pd.hardCreaseEdgeMask, op.rot);
    op.depth = pd.depth;
    op.groupTag = pd.boundaryGroupTag;
    op.baseFaceId = pd.baseFaceId;
    return op;
}

// Corner index in 4x4 grid for corner k in {0:(1,1), 1:(1,2), 2:(2,2), 3:(2,1)}
Eigen::Vector3d edgeMidpoint(const std::array<Eigen::Vector3d, 16>& p, int edgeIdx)
{
    static constexpr int kCorners[4] = {5, 6, 10, 9};
    const int c0 = kCorners[edgeIdx & 3];
    const int c1 = kCorners[(edgeIdx + 1) & 3];
    return 0.5 * (p[c0] + p[c1]);
}

bool seamBlocked(const OrientedPatch& p, int edgeBit) noexcept
{
    const uint8_t bit = static_cast<uint8_t>(1U << (edgeBit & 3));
    return ((p.boundaryMask | p.transitionMask | p.hardCreaseMask) & bit) != 0U;
}

bool matchesEast(const OrientedPatch& left, const OrientedPatch& right) noexcept
{
    if (left.depth != right.depth || left.groupTag != right.groupTag) return false;
    if (seamBlocked(left, 1) || seamBlocked(right, 3)) return false;
    for (int r = 0; r < 4; ++r) {
        for (int k = 0; k < 3; ++k) {
            if ((left.poles[4 * r + (k + 1)] - right.poles[4 * r + k]).squaredNorm() > kPoleMatchTolMm * kPoleMatchTolMm) {
                return false;
            }
        }
    }
    return true;
}

bool matchesNorth(const OrientedPatch& south, const OrientedPatch& north) noexcept
{
    if (south.depth != north.depth || south.groupTag != north.groupTag) return false;
    if (seamBlocked(south, 2) || seamBlocked(north, 0)) return false;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 4; ++c) {
            if ((south.poles[4 * (r + 1) + c] - north.poles[4 * r + c]).squaredNorm() > kPoleMatchTolMm * kPoleMatchTolMm) {
                return false;
            }
        }
    }
    return true;
}

struct CellKey {
    int64_t x = 0;
    int64_t y = 0;
    int64_t z = 0;
    bool operator==(const CellKey& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct CellKeyHash {
    size_t operator()(const CellKey& k) const noexcept
    {
        uint64_t h = static_cast<uint64_t>(k.x) * 73856093ULL
                   ^ static_cast<uint64_t>(k.y) * 19349663ULL
                   ^ static_cast<uint64_t>(k.z) * 83492791ULL;
        h ^= (h >> 33);
        h *= 0xff51afd7ed558ccdULL;
        return static_cast<size_t>(h ^ (h >> 33));
    }
};

CellKey quantizePoint(const Eigen::Vector3d& p)
{
    return {
        static_cast<int64_t>(std::llround(p.x() / kEdgeHashCellMm)),
        static_cast<int64_t>(std::llround(p.y() / kEdgeHashCellMm)),
        static_cast<int64_t>(std::llround(p.z() / kEdgeHashCellMm))
    };
}

struct EdgeCandidate {
    int patchIdx = -1;
    int edgeIdx = 0;
};

using EdgeHashMap = std::unordered_map<CellKey, std::vector<EdgeCandidate>, CellKeyHash>;

// Find an unvisited regular neighbor patch adjacent to `anchor` along direction `dir` (0=S,1=E,2=N,3=W)
bool findNeighbor(const std::vector<SubDCore::BSplinePatchData>& patches,
                  const EdgeHashMap& edgeHash,
                  const std::vector<uint8_t>& used,
                  const OrientedPatch& anchor,
                  int dir,
                  OrientedPatch& outNeighbor)
{
    if (seamBlocked(anchor, dir)) return false;
    const Eigen::Vector3d mid = edgeMidpoint(anchor.poles, dir);
    const CellKey base = quantizePoint(mid);
    const int targetOppEdge = (dir + 2) & 3; // E(1)->W(3), W(3)->E(1), N(2)->S(0), S(0)->N(2)

    for (int dx = -1; dx <= 1; ++dx) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dz = -1; dz <= 1; ++dz) {
                const auto it = edgeHash.find({base.x + dx, base.y + dy, base.z + dz});
                if (it == edgeHash.end()) continue;
                for (const auto& cand : it->second) {
                    if (used[static_cast<size_t>(cand.patchIdx)] != 0U) continue;
                    if (cand.patchIdx == anchor.patchIdx) continue;
                    // Strict composite group isolation: never merge patches with different boundaryGroupTag
                    const auto& candPatch = patches[static_cast<size_t>(cand.patchIdx)];
                    if (candPatch.boundaryGroupTag != anchor.groupTag) continue;
                    // Rotate cand so that cand.edgeIdx lands at targetOppEdge
                    const int rot = (targetOppEdge - cand.edgeIdx + 4) & 3;
                    const OrientedPatch op = makeOrientedPatch(candPatch, cand.patchIdx, rot);
                    bool ok = false;
                    if (dir == 1) ok = matchesEast(anchor, op);
                    else if (dir == 3) ok = matchesEast(op, anchor);
                    else if (dir == 2) ok = matchesNorth(anchor, op);
                    else if (dir == 0) ok = matchesNorth(op, anchor);
                    if (ok) {
                        outNeighbor = op;
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

PackedRegularBlock assembleSingleBlock(const SubDCore::BSplinePatchData& pd, int patchIdx)
{
    PackedRegularBlock b;
    b.numSpansU = 1;
    b.numSpansV = 1;
    b.uniformPolesRowMajor.assign(pd.controlPoints.begin(), pd.controlPoints.end());
    b.bottomTransition = {(pd.transitionMask & 1U) != 0U};
    b.rightTransition = {(pd.transitionMask & 2U) != 0U};
    b.topTransition = {(pd.transitionMask & 4U) != 0U};
    b.leftTransition = {(pd.transitionMask & 8U) != 0U};
    b.bottomOpen = {((pd.boundaryMask & 1U) != 0U) && ((pd.hardCreaseEdgeMask & 1U) == 0U)};
    b.rightOpen = {((pd.boundaryMask & 2U) != 0U) && ((pd.hardCreaseEdgeMask & 2U) == 0U)};
    b.topOpen = {((pd.boundaryMask & 4U) != 0U) && ((pd.hardCreaseEdgeMask & 4U) == 0U)};
    b.leftOpen = {((pd.boundaryMask & 8U) != 0U) && ((pd.hardCreaseEdgeMask & 8U) == 0U)};
    b.memberPatchIndices = {patchIdx};
    b.groupTag = pd.boundaryGroupTag;
    if (pd.baseFaceId >= 0) {
        b.baseFaceIds = {pd.baseFaceId};
    }
    b.isRegular = pd.isRegular;
    return b;
}

PackedRegularBlock assembleGridBlock(const std::vector<std::vector<OrientedPatch>>& grid)
{
    const int nV = static_cast<int>(grid.size());
    const int nU = static_cast<int>(grid[0].size());
    PackedRegularBlock b;
    b.numSpansU = nU;
    b.numSpansV = nV;
    b.groupTag = grid[0][0].groupTag;
    b.isRegular = true;
    b.uniformPolesRowMajor.assign(static_cast<size_t>((nV + 3) * (nU + 3)), Eigen::Vector3d::Zero());
    b.bottomTransition.resize(static_cast<size_t>(nU), false);
    b.topTransition.resize(static_cast<size_t>(nU), false);
    b.rightTransition.resize(static_cast<size_t>(nV), false);
    b.leftTransition.resize(static_cast<size_t>(nV), false);
    b.bottomOpen.resize(static_cast<size_t>(nU), false);
    b.topOpen.resize(static_cast<size_t>(nU), false);
    b.rightOpen.resize(static_cast<size_t>(nV), false);
    b.leftOpen.resize(static_cast<size_t>(nV), false);

    const int stride = nU + 3;
    for (int rv = 0; rv < nV; ++rv) {
        for (int cu = 0; cu < nU; ++cu) {
            const auto& op = grid[static_cast<size_t>(rv)][static_cast<size_t>(cu)];
            b.memberPatchIndices.push_back(op.patchIdx);
            if (op.baseFaceId >= 0) {
                b.baseFaceIds.push_back(op.baseFaceId);
            }
            for (int pr = 0; pr < 4; ++pr) {
                for (int pc = 0; pc < 4; ++pc) {
                    b.uniformPolesRowMajor[static_cast<size_t>((rv + pr) * stride + (cu + pc))] =
                        op.poles[4 * pr + pc];
                }
            }
            if (rv == 0) {
                b.bottomTransition[static_cast<size_t>(cu)] = (op.transitionMask & 1U) != 0U;
                b.bottomOpen[static_cast<size_t>(cu)] = ((op.boundaryMask & 1U) != 0U) && ((op.hardCreaseMask & 1U) == 0U);
            }
            if (rv == nV - 1) {
                b.topTransition[static_cast<size_t>(cu)] = (op.transitionMask & 4U) != 0U;
                b.topOpen[static_cast<size_t>(cu)] = ((op.boundaryMask & 4U) != 0U) && ((op.hardCreaseMask & 4U) == 0U);
            }
            if (cu == nU - 1) {
                b.rightTransition[static_cast<size_t>(rv)] = (op.transitionMask & 2U) != 0U;
                b.rightOpen[static_cast<size_t>(rv)] = ((op.boundaryMask & 2U) != 0U) && ((op.hardCreaseMask & 2U) == 0U);
            }
            if (cu == 0) {
                b.leftTransition[static_cast<size_t>(rv)] = (op.transitionMask & 8U) != 0U;
                b.leftOpen[static_cast<size_t>(rv)] = ((op.boundaryMask & 8U) != 0U) && ((op.hardCreaseMask & 8U) == 0U);
            }
        }
    }
    std::sort(b.baseFaceIds.begin(), b.baseFaceIds.end());
    b.baseFaceIds.erase(std::unique(b.baseFaceIds.begin(), b.baseFaceIds.end()), b.baseFaceIds.end());
    return b;
}

} // namespace

PackingOutput packRegularPatches(const std::vector<SubDCore::BSplinePatchData>& patches,
                                 bool enablePacking)
{
    PackingOutput out;
    const int nPatches = static_cast<int>(patches.size());
    for (const auto& pd : patches) {
        if (pd.isRegular) out.regularPatchCount++;
        else out.irregularPatchCount++;
    }

    if (!enablePacking) {
        out.blocks.reserve(patches.size());
        for (int i = 0; i < nPatches; ++i) {
            out.blocks.push_back(assembleSingleBlock(patches[static_cast<size_t>(i)], i));
        }
        return out;
    }

    // Build spatial edge-midpoint index over regular patches only
    EdgeHashMap edgeHash;
    edgeHash.reserve(patches.size() * 4ULL + 32ULL);
    for (int i = 0; i < nPatches; ++i) {
        const auto& pd = patches[static_cast<size_t>(i)];
        if (!pd.isRegular) continue;
        for (int e = 0; e < 4; ++e) {
            const uint8_t bit = static_cast<uint8_t>(1U << e);
            if (((pd.boundaryMask | pd.transitionMask | pd.hardCreaseEdgeMask) & bit) != 0U) continue;
            edgeHash[quantizePoint(edgeMidpoint(pd.controlPoints, e))].push_back({i, e});
        }
    }

    std::vector<uint8_t> used(static_cast<size_t>(nPatches), 0U);
    for (int seed = 0; seed < nPatches; ++seed) {
        if (used[static_cast<size_t>(seed)] != 0U) continue;
        const auto& pd = patches[static_cast<size_t>(seed)];
        if (!pd.isRegular) {
            used[static_cast<size_t>(seed)] = 1U;
            out.blocks.push_back(assembleSingleBlock(pd, seed));
            continue;
        }

        used[static_cast<size_t>(seed)] = 1U;
        std::vector<std::vector<OrientedPatch>> grid(1, {makeOrientedPatch(pd, seed, 0)});

        bool grew = true;
        while (grew) {
            grew = false;

            // Try growing East (+U)
            {
                const size_t nV = grid.size();
                std::vector<OrientedPatch> newCol(nV);
                std::vector<int> claimed;
                bool ok = true;
                for (size_t r = 0; r < nV; ++r) {
                    if (!findNeighbor(patches, edgeHash, used, grid[r].back(), 1, newCol[r])) {
                        ok = false;
                        break;
                    }
                    if (r > 0 && !matchesNorth(newCol[r - 1], newCol[r])) {
                        ok = false;
                        break;
                    }
                    used[static_cast<size_t>(newCol[r].patchIdx)] = 1U;
                    claimed.push_back(newCol[r].patchIdx);
                }
                for (size_t r = 0; ok && r < nV; ++r) {
                    if (matchesEast(newCol[r], grid[r].front())) ok = false; // Prevent 360-deg self-seam in +U
                }
                if (ok) {
                    for (size_t r = 0; r < nV; ++r) grid[r].push_back(newCol[r]);
                    grew = true;
                } else {
                    for (int id : claimed) used[static_cast<size_t>(id)] = 0U;
                }
            }

            // Try growing West (-U)
            {
                const size_t nV = grid.size();
                std::vector<OrientedPatch> newCol(nV);
                std::vector<int> claimed;
                bool ok = true;
                for (size_t r = 0; r < nV; ++r) {
                    if (!findNeighbor(patches, edgeHash, used, grid[r].front(), 3, newCol[r])) {
                        ok = false;
                        break;
                    }
                    if (r > 0 && !matchesNorth(newCol[r - 1], newCol[r])) {
                        ok = false;
                        break;
                    }
                    used[static_cast<size_t>(newCol[r].patchIdx)] = 1U;
                    claimed.push_back(newCol[r].patchIdx);
                }
                for (size_t r = 0; ok && r < nV; ++r) {
                    if (matchesEast(grid[r].back(), newCol[r])) ok = false; // Prevent 360-deg self-seam in -U
                }
                if (ok) {
                    for (size_t r = 0; r < nV; ++r) grid[r].insert(grid[r].begin(), newCol[r]);
                    grew = true;
                } else {
                    for (int id : claimed) used[static_cast<size_t>(id)] = 0U;
                }
            }

            // Try growing North (+V)
            {
                const size_t nU = grid[0].size();
                std::vector<OrientedPatch> newRow(nU);
                std::vector<int> claimed;
                bool ok = true;
                for (size_t c = 0; c < nU; ++c) {
                    if (!findNeighbor(patches, edgeHash, used, grid.back()[c], 2, newRow[c])) {
                        ok = false;
                        break;
                    }
                    if (c > 0 && !matchesEast(newRow[c - 1], newRow[c])) {
                        ok = false;
                        break;
                    }
                    used[static_cast<size_t>(newRow[c].patchIdx)] = 1U;
                    claimed.push_back(newRow[c].patchIdx);
                }
                for (size_t c = 0; ok && c < nU; ++c) {
                    if (matchesNorth(newRow[c], grid.front()[c])) ok = false; // Prevent 360-deg self-seam in +V
                }
                if (ok) {
                    grid.push_back(std::move(newRow));
                    grew = true;
                } else {
                    for (int id : claimed) used[static_cast<size_t>(id)] = 0U;
                }
            }

            // Try growing South (-V)
            {
                const size_t nU = grid[0].size();
                std::vector<OrientedPatch> newRow(nU);
                std::vector<int> claimed;
                bool ok = true;
                for (size_t c = 0; c < nU; ++c) {
                    if (!findNeighbor(patches, edgeHash, used, grid.front()[c], 0, newRow[c])) {
                        ok = false;
                        break;
                    }
                    if (c > 0 && !matchesEast(newRow[c - 1], newRow[c])) {
                        ok = false;
                        break;
                    }
                    used[static_cast<size_t>(newRow[c].patchIdx)] = 1U;
                    claimed.push_back(newRow[c].patchIdx);
                }
                for (size_t c = 0; ok && c < nU; ++c) {
                    if (matchesNorth(grid.back()[c], newRow[c])) ok = false; // Prevent 360-deg self-seam in -V
                }
                if (ok) {
                    grid.insert(grid.begin(), std::move(newRow));
                    grew = true;
                } else {
                    for (int id : claimed) used[static_cast<size_t>(id)] = 0U;
                }
            }
        }

        out.blocks.push_back(assembleGridBlock(grid));
    }

    return out;
}

} // namespace TubeCAD::SurfaceBRep::Detail
