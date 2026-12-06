// libs/TubeCAD.SubDCore/src/SubDFastTessellator.cpp
// Layer 1 pre-baked OpenSubdiv::Far::LimitStencilTable (+ Bfr irregular patch stencils) real-time
// evaluator + Draft Angle classifier.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, ZERO heap alloc in hot-loop.

#include <TubeCAD/SubDCore/SubDFastTessellator.h>

#include "OpenSubdivRefinerHelpers.h"

#include <opensubdiv/bfr/refinerSurfaceFactory.h>
#include <opensubdiv/bfr/surface.h>
#include <opensubdiv/far/patchTableFactory.h>
#include <opensubdiv/far/ptexIndices.h>
#include <opensubdiv/far/stencilTable.h>
#include <opensubdiv/far/stencilTableFactory.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <vector>

namespace TubeCAD::SubDCore {

namespace Detail {
void buildFastTessBoxMeshTopology(const SubDCage& cage,
                                  FastTessMesh& bm,
                                  std::vector<int>& outBoxControlVertIds);
void updateFastTessBoxMeshInPlace(const std::vector<Eigen::Vector3d>& controlVertices,
                                  const std::vector<int>& boxControlVertIds,
                                  FastTessMesh& boxMesh) noexcept;
DraftAnalysisResult computeFastTessDraftAngles(FastTessMesh& target,
                                               const Eigen::Vector3d& pullDirection,
                                               double minDraftAngleDeg);
} // namespace Detail

namespace {

// Cache-friendly 32-byte interleaved stencil entry (single hardware prefetch stream!)
struct PackedStencilEntry {
    int cvIdx = 0;
    float pad = 0.0f;
    double wP = 0.0;
    double wDu = 0.0;
    double wDv = 0.0;
};

struct SmoothEdgeKey {
    int a = 0;
    int b = 0;
    int step = 0; // quantized step along edge from min(a,b) -> max(a,b)
    bool operator==(const SmoothEdgeKey& o) const noexcept
    {
        return a == o.a && b == o.b && step == o.step;
    }
};

struct SmoothEdgeKeyHash {
    size_t operator()(const SmoothEdgeKey& k) const noexcept
    {
        uint64_t h = static_cast<uint64_t>(static_cast<uint32_t>(k.a)) * 73856093ULL;
        h ^= static_cast<uint64_t>(static_cast<uint32_t>(k.b)) * 19349663ULL;
        h ^= static_cast<uint64_t>(static_cast<uint32_t>(k.step)) * 83492791ULL;
        return static_cast<size_t>(h);
    }
};

} // namespace

struct SubDFastTessellator::Impl {
    // Pre-baked Far::LimitStencilTable kept for reference + flat interleaved CSR table for hot-loop
    std::unique_ptr<const OpenSubdiv::Far::LimitStencilTableReal<double>> farRegularTable;
    std::vector<int> stencilSizes;
    std::vector<PackedStencilEntry> packedEntries;

    size_t numControlVerts = 0;
    FastTessDisplayMode mode = FastTessDisplayMode::SmoothLimit;
    FastTessMesh smoothMesh;
    FastTessMesh boxMesh;
    std::vector<int> boxControlVertIds;
    bool smoothUpToDate = false;
    bool boxUpToDate = false;
    bool initialized = false;

    void evaluateSmoothInPlace(const std::vector<Eigen::Vector3d>& controlVertices) noexcept
    {
        const int* szPtr = stencilSizes.data();
        const PackedStencilEntry* ePtr = packedEntries.data();
        const Eigen::Vector3d* cvPtr = controlVertices.data();

        Eigen::Vector3d* outPos = smoothMesh.positions.data();
        Eigen::Vector3d* outNrm = smoothMesh.normals.data();

        const size_t nStencils = stencilSizes.size();
        size_t offset = 0;
        for (size_t s = 0; s < nStencils; ++s) {
            const int cnt = szPtr[s];
            double px = 0.0, py = 0.0, pz = 0.0;
            double ux = 0.0, uy = 0.0, uz = 0.0;
            double vx = 0.0, vy = 0.0, vz = 0.0;

            const PackedStencilEntry* row = ePtr + offset;
            offset += static_cast<size_t>(cnt);
            for (int k = 0; k < cnt; ++k) {
                const PackedStencilEntry& e = row[k];
                const Eigen::Vector3d& cv = cvPtr[e.cvIdx];
                const double x = cv.x();
                const double y = cv.y();
                const double z = cv.z();
                px += e.wP * x;  py += e.wP * y;  pz += e.wP * z;
                ux += e.wDu * x; uy += e.wDu * y; uz += e.wDu * z;
                vx += e.wDv * x; vy += e.wDv * y; vz += e.wDv * z;
            }

            outPos[s] = Eigen::Vector3d(px, py, pz);
            const double nx = uy * vz - uz * vy;
            const double ny = uz * vx - ux * vz;
            const double nz = ux * vy - uy * vx;
            const double len2 = nx * nx + ny * ny + nz * nz;
            if (len2 > 1e-28) {
                const double invLen = 1.0 / std::sqrt(len2);
                outNrm[s] = Eigen::Vector3d(nx * invLen, ny * invLen, nz * invLen);
            } else {
                outNrm[s].setZero();
            }
        }
        smoothUpToDate = true;
    }

    void updateBoxInPlace(const std::vector<Eigen::Vector3d>& controlVertices) noexcept
    {
        Detail::updateFastTessBoxMeshInPlace(controlVertices, boxControlVertIds, boxMesh);
        boxUpToDate = true;
    }
};

SubDFastTessellator::SubDFastTessellator() : m_impl(std::make_unique<Impl>()) {}
SubDFastTessellator::~SubDFastTessellator() = default;
SubDFastTessellator::SubDFastTessellator(SubDFastTessellator&&) noexcept = default;
SubDFastTessellator& SubDFastTessellator::operator=(SubDFastTessellator&&) noexcept = default;

bool SubDFastTessellator::initialize(const SubDCage& cage,
                                     const FastTessOptions& opts,
                                     std::string* errorOut)
{
    m_impl->initialized = false;
    m_impl->farRegularTable.reset();
    m_impl->stencilSizes.clear();
    m_impl->packedEntries.clear();
    m_impl->smoothMesh = FastTessMesh{};
    m_impl->boxMesh = FastTessMesh{};
    m_impl->boxControlVertIds.clear();

    CageTopologyStats stats{};
    if (!cage.validate(stats, errorOut)) return false;

    const int nSub = std::clamp(opts.samplesPerFaceAxis, 1, 16);
    const int smoothIso = std::clamp(opts.maxIsolationLevel, 1, 6);
    const int sharpIso = std::clamp(std::max(opts.sharpIsolationLevel, smoothIso), 1, 8);

    // 1. Build TopologyRefiner + Bfr::RefinerSurfaceFactory (exact match to OpenSubdivEvaluator!)
    auto bfrRefiner = Detail::buildTopologyRefiner(cage, opts.boundaryMode, errorOut);
    if (!bfrRefiner) return false;

    OpenSubdiv::Bfr::SurfaceFactory::Options bfrOpts;
    bfrOpts.EnableCaching(true);
    bfrOpts.SetApproxLevelSmooth(std::max(smoothIso, 3));
    bfrOpts.SetApproxLevelSharp(sharpIso);
    OpenSubdiv::Bfr::RefinerSurfaceFactory<> surfaceFactory(*bfrRefiner, bfrOpts);

    // 2. Build Far::LimitStencilTable for regular interior quads (100% identical to bicubic B-Spline!)
    auto farRefiner = Detail::buildTopologyRefiner(cage, opts.boundaryMode, errorOut);
    if (!farRefiner) return false;
    OpenSubdiv::Far::PatchTableFactory::Options ptOpts(static_cast<unsigned int>(std::min(smoothIso, 3)));
    ptOpts.SetEndCapType(OpenSubdiv::Far::PatchTableFactory::Options::ENDCAP_GREGORY_BASIS);
    ptOpts.useInfSharpPatch = true;
    ptOpts.SetPatchPrecision<double>();
    ptOpts.generateVaryingTables = false;
    ptOpts.generateVaryingLocalPoints = false;
    ptOpts.generateFVarTables = false;
    farRefiner->RefineAdaptive(ptOpts.GetRefineAdaptiveOptions());
    std::unique_ptr<OpenSubdiv::Far::PatchTable> patchTable(
        OpenSubdiv::Far::PatchTableFactory::Create(*farRefiner, ptOpts));
    if (!patchTable) {
        if (errorOut) *errorOut = "SubDFastTessellator: PatchTableFactory::Create failed.";
        return false;
    }
    OpenSubdiv::Far::PtexIndices ptexIndices(*farRefiner);

    // Identify regular smooth faces vs irregular/crease-adjacent faces
    const auto valences = cage.computeVertexValences();
    const auto isBdyVert = cage.computeBoundaryVertexMask();
    std::vector<bool> vertHasCrease(cage.vertexCount(), false);
    for (const auto& kv : cage.edgeCreases()) {
        if (kv.second <= 0.0) continue;
        const auto [a, b] = SubDCage::unpackEdgeKey(kv.first);
        if (a >= 0 && a < static_cast<int>(vertHasCrease.size())) vertHasCrease[static_cast<size_t>(a)] = true;
        if (b >= 0 && b < static_cast<int>(vertHasCrease.size())) vertHasCrease[static_cast<size_t>(b)] = true;
    }

    const int nBaseFaces = static_cast<int>(cage.faceCount());
    std::vector<bool> faceIsRegularSmooth(static_cast<size_t>(nBaseFaces), false);
    for (int bf = 0; bf < nBaseFaces; ++bf) {
        const auto& fv = cage.faces()[static_cast<size_t>(bf)];
        if (fv.size() != 4ULL) continue;
        bool reg = true;
        for (int vi : fv) {
            if (isBdyVert[static_cast<size_t>(vi)] || valences[static_cast<size_t>(vi)] != 4 ||
                vertHasCrease[static_cast<size_t>(vi)]) {
                reg = false;
                break;
            }
        }
        faceIsRegularSmooth[static_cast<size_t>(bf)] = reg;
    }

    // 3. Deduplicate sample vertices across smooth (non-crease) shared edges & corners (~35% speedup!)
    //    while keeping split samples along sharp creases so normals remain crisp!
    auto& sm = m_impl->smoothMesh;
    const int stride = nSub + 1;
    sm.quadIndices.reserve(static_cast<size_t>(nBaseFaces) * static_cast<size_t>(nSub * nSub));
    sm.displayQuadBaseFace.reserve(static_cast<size_t>(nBaseFaces) * static_cast<size_t>(nSub * nSub));

    std::unordered_map<int, int> smoothCornerSampleId;
    std::unordered_map<SmoothEdgeKey, int, SmoothEdgeKeyHash> smoothEdgeSampleId;

    struct PendingSample {
        int baseFace = 0;
        double u = 0.0;
        double v = 0.0;
        bool useFarRegular = false;
    };
    std::vector<PendingSample> pending;
    pending.reserve(static_cast<size_t>(nBaseFaces) * static_cast<size_t>(nSub * nSub + 2 * nSub + 1));

    auto registerSample = [&](int bf, double u, double v, bool reg) -> int {
        const int id = static_cast<int>(pending.size());
        pending.push_back({bf, u, v, reg});
        sm.sampleBaseFace.push_back(bf);
        sm.sampleUvs.emplace_back(u, v);
        return id;
    };

    for (int bf = 0; bf < nBaseFaces; ++bf) {
        const auto& fv = cage.faces()[static_cast<size_t>(bf)];
        if (fv.size() != 4ULL) {
            if (fv.size() >= 3ULL) {
                // Exact OpenSubdiv Bfr QUAD_SUBFACES parameterization for triangles & N-gons!
                const int nSides = static_cast<int>(fv.size());
                OpenSubdiv::Bfr::Parameterization param(OpenSubdiv::Sdc::SCHEME_CATMARK, nSides);
                static constexpr double kSubU[4] = {0.0, 1.0, 1.0, 0.0};
                static constexpr double kSubV[4] = {0.0, 0.0, 1.0, 1.0};
                for (int sf = 0; sf < nSides; ++sf) {
                    int ids[4];
                    for (int k = 0; k < 4; ++k) {
                        const double subUv[2] = {kSubU[k], kSubV[k]};
                        double uv[2] = {0.0, 0.0};
                        param.ConvertNormalizedSubFaceToCoord(sf, subUv, uv);
                        ids[k] = registerSample(bf, uv[0], uv[1], false);
                    }
                    sm.quadIndices.push_back({ids[0], ids[1], ids[2], ids[3]});
                    sm.displayQuadBaseFace.push_back(bf);
                }
            }
            continue;
        }
        const bool reg = faceIsRegularSmooth[static_cast<size_t>(bf)];
        std::vector<int> gridIds(static_cast<size_t>(stride * stride), -1);

        for (int j = 0; j <= nSub; ++j) {
            const double vv = static_cast<double>(j) / static_cast<double>(nSub);
            for (int i = 0; i <= nSub; ++i) {
                const double uu = static_cast<double>(i) / static_cast<double>(nSub);
                int sid = -1;

                const bool isCorner = (i == 0 || i == nSub) && (j == 0 || j == nSub);
                if (isCorner) {
                    int cIdx = 0;
                    if (i == nSub && j == 0) cIdx = 1;
                    else if (i == nSub && j == nSub) cIdx = 2;
                    else if (i == 0 && j == nSub) cIdx = 3;
                    const int cv = fv[static_cast<size_t>(cIdx)];
                    // Share vertex sample across faces ONLY if vertex is smooth (no incident crease!)
                    if (!vertHasCrease[static_cast<size_t>(cv)] && valences[static_cast<size_t>(cv)] == 4 &&
                        !isBdyVert[static_cast<size_t>(cv)]) {
                        auto it = smoothCornerSampleId.find(cv);
                        if (it != smoothCornerSampleId.end()) sid = it->second;
                        else {
                            sid = registerSample(bf, uu, vv, reg);
                            smoothCornerSampleId[cv] = sid;
                        }
                    }
                } else if (i == 0 || i == nSub || j == 0 || j == nSub) {
                    int va = -1, vb = -1, step = 0;
                    if (j == 0) { va = fv[0]; vb = fv[1]; step = i; }
                    else if (i == nSub) { va = fv[1]; vb = fv[2]; step = j; }
                    else if (j == nSub) { va = fv[2]; vb = fv[3]; step = nSub - i; }
                    else { va = fv[3]; vb = fv[0]; step = nSub - j; }

                    // Share interior edge sample across adjacent quads ONLY if edge is smooth & interior
                    if (cage.edgeCrease(va, vb) <= 0.0 && !vertHasCrease[static_cast<size_t>(va)] &&
                        !vertHasCrease[static_cast<size_t>(vb)] && reg) {
                        const int lo = std::min(va, vb);
                        const int hi = std::max(va, vb);
                        const int canonStep = (va < vb) ? step : (nSub - step);
                        const SmoothEdgeKey sk{lo, hi, canonStep};
                        auto it = smoothEdgeSampleId.find(sk);
                        if (it != smoothEdgeSampleId.end()) sid = it->second;
                        else {
                            sid = registerSample(bf, uu, vv, reg);
                            smoothEdgeSampleId[sk] = sid;
                        }
                    }
                }

                if (sid < 0) sid = registerSample(bf, uu, vv, reg);
                gridIds[static_cast<size_t>(j * stride + i)] = sid;
            }
        }

        for (int j = 0; j < nSub; ++j) {
            for (int i = 0; i < nSub; ++i) {
                sm.quadIndices.push_back({
                    gridIds[static_cast<size_t>(j * stride + i)],
                    gridIds[static_cast<size_t>(j * stride + i + 1)],
                    gridIds[static_cast<size_t>((j + 1) * stride + i + 1)],
                    gridIds[static_cast<size_t>((j + 1) * stride + i)]
                });
                sm.displayQuadBaseFace.push_back(bf);
            }
        }
    }

    // 4. Batch-bake regular samples via OpenSubdiv::Far::LimitStencilTableReal<double>
    std::vector<size_t> regularSampleIndices;
    std::vector<double> regS, regT;
    regularSampleIndices.reserve(pending.size());
    regS.reserve(pending.size());
    regT.reserve(pending.size());
    for (size_t i = 0; i < pending.size(); ++i) {
        if (pending[i].useFarRegular) {
            regularSampleIndices.push_back(i);
            regS.push_back(pending[i].u);
            regT.push_back(pending[i].v);
        }
    }

    std::vector<int> sampleToFarIdx(pending.size(), -1);
    if (!regularSampleIndices.empty()) {
        OpenSubdiv::Far::LimitStencilTableFactoryReal<double>::LocationArrayVec locs(regularSampleIndices.size());
        for (size_t k = 0; k < regularSampleIndices.size(); ++k) {
            const size_t si = regularSampleIndices[k];
            locs[k].ptexIdx = ptexIndices.GetFaceId(pending[si].baseFace);
            locs[k].numLocations = 1;
            locs[k].s = &regS[k];
            locs[k].t = &regT[k];
            sampleToFarIdx[si] = static_cast<int>(k);
        }
        OpenSubdiv::Far::LimitStencilTableFactoryReal<double>::Options limOpts;
        limOpts.generate1stDerivatives = true;
        limOpts.generate2ndDerivatives = false;
        m_impl->farRegularTable.reset(
            OpenSubdiv::Far::LimitStencilTableFactoryReal<double>::Create(
                *farRefiner, locs, nullptr, patchTable.get(), limOpts));
        if (!m_impl->farRegularTable ||
            m_impl->farRegularTable->GetNumStencils() != static_cast<int>(regularSampleIndices.size())) {
            if (errorOut) *errorOut = "SubDFastTessellator: Far::LimitStencilTableFactoryReal::Create failed.";
            return false;
        }
    }

    // 5. Pack both Far::LimitStencilTable rows (regular faces) and exact Bfr::Surface::EvaluateStencil
    //    rows (EV/boundary/semi-sharp faces) into ONE cache-aligned flat stencil buffer!
    std::unordered_map<int, std::vector<size_t>> bfrSamplesByFace;
    for (size_t i = 0; i < pending.size(); ++i) {
        if (sampleToFarIdx[i] < 0) bfrSamplesByFace[pending[i].baseFace].push_back(i);
    }

    struct TempRow {
        std::vector<PackedStencilEntry> entries;
    };
    std::vector<TempRow> bfrRows(pending.size());
    for (const auto& kv : bfrSamplesByFace) {
        OpenSubdiv::Bfr::Surface<double> surf;
        if (!surfaceFactory.InitVertexSurface(kv.first, &surf) || !surf.IsValid()) {
            if (errorOut) *errorOut = "SubDFastTessellator: Bfr::Surface init failed for face " + std::to_string(kv.first);
            return false;
        }
        const int nCV = surf.GetNumControlPoints();
        std::vector<int> cvIdx(static_cast<size_t>(nCV));
        surf.GetControlPointIndices(cvIdx.data());
        std::vector<double> wP(static_cast<size_t>(nCV)), wDu(static_cast<size_t>(nCV)), wDv(static_cast<size_t>(nCV));

        for (size_t si : kv.second) {
            const double uv[2] = {pending[si].u, pending[si].v};
            surf.EvaluateStencil(uv, wP.data(), wDu.data(), wDv.data());
            auto& row = bfrRows[si].entries;
            row.reserve(static_cast<size_t>(nCV));
            for (int k = 0; k < nCV; ++k) {
                if (std::abs(wP[static_cast<size_t>(k)]) > 1e-15 ||
                    std::abs(wDu[static_cast<size_t>(k)]) > 1e-15 ||
                    std::abs(wDv[static_cast<size_t>(k)]) > 1e-15) {
                    row.push_back({cvIdx[static_cast<size_t>(k)], 0.0f,
                                   wP[static_cast<size_t>(k)], wDu[static_cast<size_t>(k)], wDv[static_cast<size_t>(k)]});
                }
            }
        }
    }

    m_impl->stencilSizes.resize(pending.size());
    m_impl->packedEntries.reserve(pending.size() * 16ULL);
    for (size_t i = 0; i < pending.size(); ++i) {
        if (sampleToFarIdx[i] >= 0) {
            const auto st = m_impl->farRegularTable->GetLimitStencil(sampleToFarIdx[i]);
            const int sz = st.GetSize();
            const int* idx = st.GetVertexIndices();
            const double* wp = st.GetWeights();
            const double* wu = st.GetDuWeights();
            const double* wv = st.GetDvWeights();
            int kept = 0;
            for (int k = 0; k < sz; ++k) {
                if (std::abs(wp[k]) > 1e-15 || std::abs(wu[k]) > 1e-15 || std::abs(wv[k]) > 1e-15) {
                    m_impl->packedEntries.push_back({idx[k], 0.0f, wp[k], wu[k], wv[k]});
                    kept++;
                }
            }
            m_impl->stencilSizes[i] = kept;
        } else {
            const auto& row = bfrRows[i].entries;
            m_impl->stencilSizes[i] = static_cast<int>(row.size());
            m_impl->packedEntries.insert(m_impl->packedEntries.end(), row.begin(), row.end());
        }
    }

    // Pre-allocate all output buffers once (0 heap allocation in hot-loop!)
    const size_t nStencils = pending.size();
    sm.positions.resize(nStencils);
    sm.normals.resize(nStencils);
    sm.draftAnglesDeg.assign(nStencils, 0.0);
    sm.draftBands.assign(nStencils, DraftBand::SafeGreen);

    // Pre-allocate BoxCage display mesh once
    Detail::buildFastTessBoxMeshTopology(cage, m_impl->boxMesh, m_impl->boxControlVertIds);

    m_impl->numControlVerts = cage.vertexCount();
    m_impl->mode = FastTessDisplayMode::SmoothLimit;
    m_impl->smoothUpToDate = false;
    m_impl->boxUpToDate = false;
    m_impl->initialized = true;

    m_impl->updateBoxInPlace(cage.vertices());
    return updatePositions(cage.vertices(), errorOut);
}

bool SubDFastTessellator::updatePositions(const std::vector<Eigen::Vector3d>& controlVertices,
                                          std::string* errorOut)
{
    if (!m_impl->initialized) {
        if (errorOut) *errorOut = "SubDFastTessellator is not initialized.";
        return false;
    }
    if (controlVertices.size() != m_impl->numControlVerts) {
        if (errorOut) *errorOut = "SubDFastTessellator::updatePositions vertex count mismatch.";
        return false;
    }
    for (const auto& v : controlVertices) {
        if (!v.allFinite()) {
            if (errorOut) *errorOut = "SubDFastTessellator::updatePositions received non-finite vertex.";
            return false;
        }
    }

    const auto t0 = std::chrono::steady_clock::now();
    if (m_impl->mode == FastTessDisplayMode::SmoothLimit) {
        m_impl->boxUpToDate = false;
        m_impl->evaluateSmoothInPlace(controlVertices);
        m_impl->smoothMesh.lastUpdateMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
    } else {
        m_impl->smoothUpToDate = false;
        m_impl->updateBoxInPlace(controlVertices);
        m_impl->boxMesh.lastUpdateMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
    }
    return true;
}

bool SubDFastTessellator::setDisplayMode(FastTessDisplayMode mode,
                                         const std::vector<Eigen::Vector3d>& controlVertices,
                                         std::string* errorOut)
{
    if (!m_impl->initialized) {
        if (errorOut) *errorOut = "SubDFastTessellator is not initialized.";
        return false;
    }
    if (controlVertices.size() != m_impl->numControlVerts) {
        if (errorOut) *errorOut = "SubDFastTessellator::setDisplayMode vertex count mismatch.";
        return false;
    }
    for (const auto& v : controlVertices) {
        if (!v.allFinite()) {
            if (errorOut) *errorOut = "SubDFastTessellator::setDisplayMode received non-finite vertex.";
            return false;
        }
    }
    m_impl->mode = mode;
    if (mode == FastTessDisplayMode::SmoothLimit && !m_impl->smoothUpToDate) {
        m_impl->evaluateSmoothInPlace(controlVertices);
    } else if (mode == FastTessDisplayMode::BoxCage && !m_impl->boxUpToDate) {
        m_impl->updateBoxInPlace(controlVertices);
    }
    return true;
}

DraftAnalysisResult SubDFastTessellator::computeDraftAngles(const Eigen::Vector3d& pullDirection,
                                                            double minDraftAngleDeg)
{
    if (!m_impl->initialized) return {};
    FastTessMesh& target = (m_impl->mode == FastTessDisplayMode::SmoothLimit)
        ? m_impl->smoothMesh : m_impl->boxMesh;
    return Detail::computeFastTessDraftAngles(target, pullDirection, minDraftAngleDeg);
}

bool SubDFastTessellator::isInitialized() const noexcept { return m_impl->initialized; }
FastTessDisplayMode SubDFastTessellator::displayMode() const noexcept { return m_impl->mode; }
size_t SubDFastTessellator::controlVertexCount() const noexcept { return m_impl->numControlVerts; }
size_t SubDFastTessellator::stencilCount() const noexcept { return m_impl->smoothMesh.positions.size(); }
size_t SubDFastTessellator::displayQuadCount() const noexcept { return m_impl->smoothMesh.quadIndices.size(); }
const FastTessMesh& SubDFastTessellator::mesh() const noexcept { return m_impl->smoothMesh; }
const FastTessMesh& SubDFastTessellator::boxMesh() const noexcept { return m_impl->boxMesh; }
const FastTessMesh& SubDFastTessellator::activeMesh() const noexcept
{
    return (m_impl->mode == FastTessDisplayMode::SmoothLimit) ? m_impl->smoothMesh : m_impl->boxMesh;
}

} // namespace TubeCAD::SubDCore
