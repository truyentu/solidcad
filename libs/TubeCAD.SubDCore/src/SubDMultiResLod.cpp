// libs/TubeCAD.SubDCore/src/SubDMultiResLod.cpp
// Layer 1 pure C++17 + Eigen3 Multi-Resolution Local-Frame Darboux LOD (SF-24, L0 <-> L1 <-> L2).
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, NO C++ EXCEPTIONS.

#include <TubeCAD/SubDCore/SubDMultiResLod.h>

#include "OpenSubdivRefinerHelpers.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

const MultiResLodLevel* findLodLevel(const MultiResLodHierarchy& h, int level) noexcept
{
    for (const auto& lv : h.levels) {
        if (lv.level == level) return &lv;
    }
    return nullptr;
}

void upsertLodLevel(MultiResLodHierarchy& h, MultiResLodLevel lvlData)
{
    for (auto& lv : h.levels) {
        if (lv.level == lvlData.level) {
            lv = std::move(lvlData);
            return;
        }
    }
    h.levels.push_back(std::move(lvlData));
    std::sort(h.levels.begin(), h.levels.end(),
              [](const MultiResLodLevel& a, const MultiResLodLevel& b) { return a.level < b.level; });
}

void applySparseLocalDeltas(SubDCage& cage,
                            const std::vector<DarbouxFrame>& frames,
                            const MultiResLodLevel& lvlData) noexcept
{
    auto& V = cage.vertices();
    const size_t nV = V.size();
    if (frames.size() != nV) return;
    for (const auto& d : lvlData.sparseDeltas) {
        if (d.vertexIndex < 0 || static_cast<size_t>(d.vertexIndex) >= nV) continue;
        if (!d.localUvnMm.allFinite()) continue;
        const size_t vi = static_cast<size_t>(d.vertexIndex);
        const auto& fr = frames[vi];
        V[vi] += d.localUvnMm.x() * fr.tu + d.localUvnMm.y() * fr.tv + d.localUvnMm.z() * fr.n;
    }
}

bool checkBudget(const SubDCage& baseCage,
                 int targetLevel,
                 int minAllowedLevel,
                 const MultiResLodOptions& opts,
                 std::string& outCode,
                 std::string& outErr)
{
    if (targetLevel < minAllowedLevel || targetLevel > MultiResLodOptions::kMaxAllowedLevel) {
        outCode = "ERR_LOD_FACE_BUDGET_EXCEEDED";
        outErr = "Multi-Res LOD level must be strictly within [0, 2] (SF-24b prohibits LOD >= 3).";
        return false;
    }
    const int budget = std::max(1, opts.maxQuadBudget);
    const size_t predFaces = SubDMultiResLod::predictFaceCount(baseCage, targetLevel);
    if (predFaces > static_cast<size_t>(budget)) {
        outCode = "ERR_LOD_FACE_BUDGET_EXCEEDED";
        outErr = "Predicted LOD level " + std::to_string(targetLevel) + " face count (" +
                 std::to_string(predFaces) + ") exceeds hard budget (" + std::to_string(budget) + ").";
        return false;
    }
    return true;
}

} // namespace

size_t SubDMultiResLod::predictFaceCount(const SubDCage& baseCage, int targetLevel) noexcept
{
    if (targetLevel <= 0) return baseCage.faceCount();
    size_t l1Faces = 0;
    for (const auto& f : baseCage.faces()) {
        l1Faces += f.size();
    }
    if (targetLevel == 1) return l1Faces;
    constexpr size_t kMaxSafe = std::numeric_limits<size_t>::max() / 4ULL;
    size_t faces = l1Faces;
    for (int lvl = 2; lvl <= targetLevel; ++lvl) {
        if (faces > kMaxSafe) return std::numeric_limits<size_t>::max();
        faces *= 4ULL;
    }
    return faces;
}

std::vector<DarbouxFrame> SubDMultiResLod::computeVertexLocalFrames(const SubDCage& cage)
{
    const size_t nV = cage.vertexCount();
    const auto& V = cage.vertices();
    std::vector<DarbouxFrame> frames(nV);
    if (nV == 0ULL) return frames;

    std::vector<Eigen::Vector3d> areaNormals(nV, Eigen::Vector3d::Zero());
    std::vector<std::vector<int>> neighbors(nV);

    for (const auto& f : cage.faces()) {
        const size_t fn = f.size();
        if (fn < 3ULL) continue;

        // Exact area-weighted polygon vector area (rigid-motion equivariant!)
        Eigen::Vector3d vecArea = Eigen::Vector3d::Zero();
        const Eigen::Vector3d& p0 = V[static_cast<size_t>(f[0])];
        for (size_t k = 1ULL; k + 1ULL < fn; ++k) {
            const Eigen::Vector3d& pk = V[static_cast<size_t>(f[k])];
            const Eigen::Vector3d& pn = V[static_cast<size_t>(f[k + 1ULL])];
            vecArea += 0.5 * (pk - p0).cross(pn - p0);
        }

        for (size_t k = 0; k < fn; ++k) {
            const int vc = f[k];
            const int vn = f[(k + 1ULL) % fn];
            const int vp = f[(k + fn - 1ULL) % fn];
            areaNormals[static_cast<size_t>(vc)] += vecArea;
            neighbors[static_cast<size_t>(vc)].push_back(vn);
            neighbors[static_cast<size_t>(vc)].push_back(vp);
        }
    }

    for (size_t i = 0; i < nV; ++i) {
        auto& fr = frames[i];
        const double nLen = areaNormals[i].norm();
        fr.n = (nLen > 1e-12) ? Eigen::Vector3d(areaNormals[i] / nLen) : Eigen::Vector3d::UnitZ();

        auto& nbrs = neighbors[i];
        std::sort(nbrs.begin(), nbrs.end());
        nbrs.erase(std::unique(nbrs.begin(), nbrs.end()), nbrs.end());

        bool foundTu = false;
        for (int j : nbrs) {
            if (j < 0 || static_cast<size_t>(j) >= nV || static_cast<size_t>(j) == i) continue;
            const Eigen::Vector3d e = V[static_cast<size_t>(j)] - V[i];
            const Eigen::Vector3d eProj = e - e.dot(fr.n) * fr.n;
            const double pLen = eProj.norm();
            if (pLen > 1e-12) {
                fr.tu = eProj / pLen;
                foundTu = true;
                break;
            }
        }
        if (!foundTu) {
            const Eigen::Vector3d ref = (std::abs(fr.n.x()) < 0.85)
                ? Eigen::Vector3d::UnitX()
                : Eigen::Vector3d::UnitY();
            fr.tu = (ref - ref.dot(fr.n) * fr.n).normalized();
        }
        fr.tv = fr.n.cross(fr.tu).normalized();
    }
    return frames;
}

MultiResLodResult SubDMultiResLod::reconstructLevel(const MultiResLodHierarchy& hierarchy,
                                                    int targetLevel,
                                                    const MultiResLodOptions& opts)
{
    MultiResLodResult res;
    res.level = targetLevel;

    if (!checkBudget(hierarchy.baseCage, targetLevel, 0, opts, res.diagnosticCode, res.errorMessage)) {
        return res;
    }
    CageTopologyStats baseStats{};
    if (!hierarchy.baseCage.validate(baseStats, &res.errorMessage)) {
        res.diagnosticCode = "ERR_LOD_INVALID_BASE_CAGE";
        return res;
    }

    SubDCage cur = hierarchy.baseCage;
    for (int lvl = 1; lvl <= targetLevel; ++lvl) {
        SubDCage next;
        if (!Detail::subdivideUniformOnceImpl(cur, opts.boundaryMode, next, &res.errorMessage)) {
            res.diagnosticCode = "ERR_LOD_SUBDIVIDE_FAILED";
            return res;
        }
        const auto frames = computeVertexLocalFrames(next);
        const MultiResLodLevel* stored = findLodLevel(hierarchy, lvl);
        if (stored != nullptr) {
            applySparseLocalDeltas(next, frames, *stored);
            if (lvl == targetLevel) {
                res.storedDeltaCount = stored->sparseDeltas.size();
            }
        }
        cur = std::move(next);
    }

    res.ok = cur.validate(res.stats, &res.errorMessage);
    if (res.ok) {
        res.cage = std::move(cur);
    } else {
        res.diagnosticCode = "ERR_LOD_RECONSTRUCT_INVALID";
    }
    return res;
}

MultiResLodResult SubDMultiResLod::encodeDetailsFromWorld(MultiResLodHierarchy& hierarchy,
                                                          int targetLevel,
                                                          const SubDCage& editedWorldCage,
                                                          const MultiResLodOptions& opts)
{
    MultiResLodResult res;
    res.level = targetLevel;

    if (!checkBudget(hierarchy.baseCage, targetLevel, 1, opts, res.diagnosticCode, res.errorMessage)) {
        return res;
    }
    CageTopologyStats editStats{};
    if (!editedWorldCage.validate(editStats, &res.errorMessage)) {
        res.diagnosticCode = "ERR_LOD_INVALID_EDITED_CAGE";
        return res;
    }

    // Reconstruct parent level (targetLevel - 1) WITH any coarser deltas, then subdivide once for smooth reference
    const MultiResLodResult parentRes = reconstructLevel(hierarchy, targetLevel - 1, opts);
    if (!parentRes.ok) {
        res.diagnosticCode = parentRes.diagnosticCode;
        res.errorMessage = parentRes.errorMessage;
        return res;
    }

    SubDCage refBase;
    if (!Detail::subdivideUniformOnceImpl(parentRes.cage, opts.boundaryMode, refBase, &res.errorMessage)) {
        res.diagnosticCode = "ERR_LOD_SUBDIVIDE_FAILED";
        return res;
    }
    if (refBase.vertexCount() != editedWorldCage.vertexCount() ||
        refBase.faceCount() != editedWorldCage.faceCount() ||
        refBase.faces() != editedWorldCage.faces()) {
        res.diagnosticCode = "ERR_LOD_TOPOLOGY_MISMATCH";
        res.errorMessage = "Edited world cage topology does not match subdivided level " +
                           std::to_string(targetLevel) + ".";
        return res;
    }

    const auto frames = computeVertexLocalFrames(refBase);
    const double thresh = std::max(0.0, opts.sparseThresholdMm);
    MultiResLodLevel lvlData;
    lvlData.level = targetLevel;

    double maxRtErr = 0.0;
    const size_t nV = refBase.vertexCount();
    for (size_t i = 0; i < nV; ++i) {
        const Eigen::Vector3d diff = editedWorldCage.vertices()[i] - refBase.vertices()[i];
        const auto& fr = frames[i];
        const Eigen::Vector3d uvn(diff.dot(fr.tu), diff.dot(fr.tv), diff.dot(fr.n));
        Eigen::Vector3d rec = refBase.vertices()[i];
        if (uvn.norm() > thresh) {
            lvlData.sparseDeltas.push_back({static_cast<int>(i), uvn});
            rec += uvn.x() * fr.tu + uvn.y() * fr.tv + uvn.z() * fr.n;
        }
        maxRtErr = std::max(maxRtErr, (rec - editedWorldCage.vertices()[i]).norm());
    }

    res.storedDeltaCount = lvlData.sparseDeltas.size();
    res.maxRoundTripErrorMm = maxRtErr;
    upsertLodLevel(hierarchy, std::move(lvlData));
    hierarchy.activeEditLevel = targetLevel;

    res.ok = true;
    res.cage = editedWorldCage;
    res.stats = editStats;
    return res;
}

MultiResLodResult SubDMultiResLod::bakeShrinkWrapToLod(MultiResLodHierarchy& hierarchy,
                                                       int targetLevel,
                                                       const std::shared_ptr<const Scan::ScanBvh>& targetBvh,
                                                       const ShrinkWrapOptions& shrinkWrapOpts,
                                                       const MultiResLodOptions& lodOpts)
{
    MultiResLodResult res;
    res.level = targetLevel;

    if (!checkBudget(hierarchy.baseCage, targetLevel, 1, lodOpts, res.diagnosticCode, res.errorMessage)) {
        return res;
    }
    if (!targetBvh || targetBvh->empty()) {
        res.diagnosticCode = "ERR_LOD_EMPTY_TARGET_SCAN";
        res.errorMessage = "bakeShrinkWrapToLod requires a non-empty target ScanBvh.";
        return res;
    }

    const MultiResLodResult startRes = reconstructLevel(hierarchy, targetLevel, lodOpts);
    if (!startRes.ok) {
        res.diagnosticCode = startRes.diagnosticCode;
        res.errorMessage = startRes.errorMessage;
        return res;
    }

    ShrinkWrapOptions swOpts = shrinkWrapOpts;
    swOpts.bakeLevel1Offset = false; // We are already solving directly at targetLevel
    const ShrinkWrapResult swRes = ShrinkWrapSolver::solve(startRes.cage, targetBvh, swOpts);
    if (!swRes.ok) {
        res.diagnosticCode = "ERR_LOD_SHRINKWRAP_FAILED";
        res.errorMessage = swRes.errorMessage;
        return res;
    }

    MultiResLodResult encRes = encodeDetailsFromWorld(hierarchy, targetLevel, swRes.fittedCage, lodOpts);
    if (!encRes.ok) return encRes;

    encRes.rmsBeforeMm = swRes.initialRmsErrorMm;
    encRes.rmsAfterMm = swRes.deviationMap.rmsMm;
    return encRes;
}

void SubDMultiResLod::clearLod(MultiResLodHierarchy& hierarchy, int fromLevel)
{
    const int minKeep = std::max(1, fromLevel);
    hierarchy.levels.erase(
        std::remove_if(hierarchy.levels.begin(), hierarchy.levels.end(),
                       [minKeep](const MultiResLodLevel& lv) { return lv.level >= minKeep; }),
        hierarchy.levels.end());
    if (hierarchy.activeEditLevel >= minKeep) {
        hierarchy.activeEditLevel = std::max(0, minKeep - 1);
    }
}

} // namespace TubeCAD::SubDCore
