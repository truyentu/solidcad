// libs/TubeCAD.SubDCore/src/OpenSubdivEvaluator.cpp
// Layer 1 double-precision OpenSubdiv v3.8.0 evaluator (Bfr + Far::LimitStencil + Far::PatchTable).

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>

#include "OpenSubdivRefinerHelpers.h"

#include <opensubdiv/bfr/refinerSurfaceFactory.h>
#include <opensubdiv/bfr/surface.h>
#include <opensubdiv/far/patchBasis.h>
#include <opensubdiv/far/patchMap.h>
#include <opensubdiv/far/patchTableFactory.h>
#include <opensubdiv/far/primvarRefiner.h>
#include <opensubdiv/far/ptexIndices.h>
#include <opensubdiv/far/stencilTableFactory.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <memory>

namespace TubeCAD::SubDCore {

namespace {

struct OsdVec3d {
    double coords[3] = {0.0, 0.0, 0.0};

    void Clear(void* = nullptr) { coords[0] = coords[1] = coords[2] = 0.0; }
    void AddWithWeight(const OsdVec3d& src, double w)
    {
        coords[0] += w * src.coords[0];
        coords[1] += w * src.coords[1];
        coords[2] += w * src.coords[2];
    }
};

Eigen::Vector3d safeNormal(const Eigen::Vector3d& du, const Eigen::Vector3d& dv)
{
    const Eigen::Vector3d n = du.cross(dv);
    const double len = n.norm();
    if (len > 1e-14) return n / len;
    return Eigen::Vector3d::Zero();
}

} // namespace

struct OpenSubdivEvaluator::Impl {
    SubDCage cage;
    PatchExportOptions opts;
    std::unique_ptr<OpenSubdiv::Far::TopologyRefiner> bfrRefiner;
    std::unique_ptr<OpenSubdiv::Far::TopologyRefiner> adaptiveRefiner;
    std::unique_ptr<OpenSubdiv::Bfr::RefinerSurfaceFactory<>> surfaceFactory;
    std::unique_ptr<OpenSubdiv::Far::PatchTable> patchTable;
    std::unique_ptr<OpenSubdiv::Far::PatchMap> patchMap;
    std::unique_ptr<OpenSubdiv::Far::PtexIndices> ptexIndices;

    std::vector<double> baseFlatCoords;
    std::vector<OsdVec3d> allPatchVerts; // base + refined + local endcap points
    std::vector<int> ptexToBaseFace;
    int totalRefinedVerts = 0;
    bool initialized = false;

    void refreshPrimvars()
    {
        const int nBase = static_cast<int>(cage.vertexCount());
        baseFlatCoords.resize(static_cast<size_t>(nBase) * 3ULL);
        for (int i = 0; i < nBase; ++i) {
            const auto& v = cage.vertices()[static_cast<size_t>(i)];
            baseFlatCoords[static_cast<size_t>(i) * 3ULL + 0] = v.x();
            baseFlatCoords[static_cast<size_t>(i) * 3ULL + 1] = v.y();
            baseFlatCoords[static_cast<size_t>(i) * 3ULL + 2] = v.z();
        }

        const int numLocal = patchTable ? patchTable->GetNumLocalPoints() : 0;
        allPatchVerts.resize(static_cast<size_t>(totalRefinedVerts + numLocal));
        for (int i = 0; i < nBase; ++i) {
            const auto& v = cage.vertices()[static_cast<size_t>(i)];
            allPatchVerts[static_cast<size_t>(i)] = {v.x(), v.y(), v.z()};
        }

        OpenSubdiv::Far::PrimvarRefinerReal<double> primvarRefiner(*adaptiveRefiner);
        OsdVec3d const* src = allPatchVerts.data();
        for (int level = 1; level <= adaptiveRefiner->GetMaxLevel(); ++level) {
            OsdVec3d* dst = const_cast<OsdVec3d*>(src) + adaptiveRefiner->GetLevel(level - 1).GetNumVertices();
            primvarRefiner.Interpolate(level, src, dst);
            src = dst;
        }

        if (patchTable && numLocal > 0) {
            const auto* localStencils = patchTable->GetLocalPointStencilTable<double>();
            if (localStencils) {
                localStencils->UpdateValues(allPatchVerts.data(),
                                            allPatchVerts.data() + totalRefinedVerts);
            }
        }
    }
};

OpenSubdivEvaluator::OpenSubdivEvaluator() : m_impl(std::make_unique<Impl>()) {}
OpenSubdivEvaluator::~OpenSubdivEvaluator() = default;
OpenSubdivEvaluator::OpenSubdivEvaluator(OpenSubdivEvaluator&&) noexcept = default;
OpenSubdivEvaluator& OpenSubdivEvaluator::operator=(OpenSubdivEvaluator&&) noexcept = default;

bool OpenSubdivEvaluator::initialize(const SubDCage& cage,
                                     const PatchExportOptions& opts,
                                     std::string* errorOut)
{
    m_impl->initialized = false;
    CageTopologyStats stats{};
    if (!cage.validate(stats, errorOut)) {
        return false;
    }

    const int isoLevel = std::clamp(opts.maxIsolationLevel, 1, 6);
    m_impl->cage = cage;
    m_impl->opts = opts;
    m_impl->opts.maxIsolationLevel = isoLevel;

    // 1. Unrefined TopologyRefiner for Bfr::RefinerSurfaceFactory (lightweight local evaluation + cache)
    m_impl->bfrRefiner = Detail::buildTopologyRefiner(cage, opts.boundaryMode, errorOut);
    if (!m_impl->bfrRefiner) return false;

    OpenSubdiv::Bfr::SurfaceFactory::Options bfrOpts;
    bfrOpts.EnableCaching(true);
    bfrOpts.SetApproxLevelSmooth(std::max(isoLevel, 3));
    bfrOpts.SetApproxLevelSharp(6);
    m_impl->surfaceFactory = std::make_unique<OpenSubdiv::Bfr::RefinerSurfaceFactory<>>(
        *m_impl->bfrRefiner, bfrOpts);

    // 2. Adaptive TopologyRefiner + PatchTable (ENDCAP_BSPLINE_BASIS, double precision)
    m_impl->adaptiveRefiner = Detail::buildTopologyRefiner(cage, opts.boundaryMode, errorOut);
    if (!m_impl->adaptiveRefiner) return false;

    OpenSubdiv::Far::PatchTableFactory::Options ptOpts(static_cast<unsigned int>(isoLevel));
    ptOpts.SetEndCapType(OpenSubdiv::Far::PatchTableFactory::Options::ENDCAP_BSPLINE_BASIS);
    ptOpts.useInfSharpPatch = opts.useInfSharpPatch;
    ptOpts.SetPatchPrecision<double>();
    ptOpts.generateVaryingTables = false;
    ptOpts.generateVaryingLocalPoints = false;
    ptOpts.generateFVarTables = false;

    m_impl->adaptiveRefiner->RefineAdaptive(ptOpts.GetRefineAdaptiveOptions());

    m_impl->patchTable.reset(OpenSubdiv::Far::PatchTableFactory::Create(*m_impl->adaptiveRefiner, ptOpts));
    if (!m_impl->patchTable) {
        if (errorOut) *errorOut = "OpenSubdiv PatchTableFactory::Create failed.";
        return false;
    }
    m_impl->patchMap = std::make_unique<OpenSubdiv::Far::PatchMap>(*m_impl->patchTable);
    m_impl->ptexIndices = std::make_unique<OpenSubdiv::Far::PtexIndices>(*m_impl->adaptiveRefiner);

    const int nBaseFaces = static_cast<int>(cage.faceCount());
    const int nPtex = m_impl->ptexIndices->GetNumFaces();
    m_impl->ptexToBaseFace.assign(static_cast<size_t>(nPtex), 0);
    for (int bf = 0; bf < nBaseFaces; ++bf) {
        const int p0 = m_impl->ptexIndices->GetFaceId(bf);
        const int p1 = (bf + 1 < nBaseFaces) ? m_impl->ptexIndices->GetFaceId(bf + 1) : nPtex;
        for (int pf = p0; pf < p1; ++pf) {
            m_impl->ptexToBaseFace[static_cast<size_t>(pf)] = bf;
        }
    }

    m_impl->totalRefinedVerts = m_impl->adaptiveRefiner->GetNumVerticesTotal();
    m_impl->refreshPrimvars();
    m_impl->initialized = true;
    return true;
}

bool OpenSubdivEvaluator::updateControlVertices(const std::vector<Eigen::Vector3d>& newVertices,
                                                std::string* errorOut)
{
    if (!m_impl->initialized) {
        if (errorOut) *errorOut = "OpenSubdivEvaluator is not initialized.";
        return false;
    }
    if (newVertices.size() != m_impl->cage.vertexCount()) {
        if (errorOut) *errorOut = "Vertex count mismatch in updateControlVertices.";
        return false;
    }
    for (const auto& v : newVertices) {
        if (!v.allFinite()) {
            if (errorOut) *errorOut = "Non-finite vertex in updateControlVertices.";
            return false;
        }
    }
    m_impl->cage.vertices() = newVertices;
    m_impl->refreshPrimvars();
    return true;
}

bool OpenSubdivEvaluator::isInitialized() const noexcept { return m_impl->initialized; }
int OpenSubdivEvaluator::numBaseFaces() const noexcept { return static_cast<int>(m_impl->cage.faceCount()); }
int OpenSubdivEvaluator::numPtexFaces() const noexcept
{
    return m_impl->ptexIndices ? m_impl->ptexIndices->GetNumFaces() : 0;
}

bool OpenSubdivEvaluator::evaluateBfrFaceBatch(int baseFaceIdx,
                                               const std::vector<std::pair<double, double>>& uvs,
                                               std::vector<LimitSample>& outSamples,
                                               bool need2ndDerivs) const
{
    outSamples.clear();
    if (!m_impl->initialized || baseFaceIdx < 0 || baseFaceIdx >= numBaseFaces() || uvs.empty()) return false;

    OpenSubdiv::Bfr::Surface<double> surf;
    if (!m_impl->surfaceFactory->InitVertexSurface(baseFaceIdx, &surf) || !surf.IsValid()) return false;

    const OpenSubdiv::Bfr::Surface<double>::PointDescriptor desc(3, 3);
    std::vector<double> patchPts(static_cast<size_t>(surf.GetNumPatchPoints()) * 3ULL);
    surf.PreparePatchPoints(m_impl->baseFlatCoords.data(), desc, patchPts.data(), desc);

    outSamples.resize(uvs.size());
    for (size_t i = 0; i < uvs.size(); ++i) {
        const double uv[2] = {std::clamp(uvs[i].first, 0.0, 1.0), std::clamp(uvs[i].second, 0.0, 1.0)};
        double P[3] = {}, Du[3] = {}, Dv[3] = {}, Duu[3] = {}, Duv[3] = {}, Dvv[3] = {};
        if (need2ndDerivs) surf.Evaluate(uv, patchPts.data(), desc, P, Du, Dv, Duu, Duv, Dvv);
        else surf.Evaluate(uv, patchPts.data(), desc, P, Du, Dv);

        auto& s = outSamples[i];
        s.pos = {P[0], P[1], P[2]};
        s.du = {Du[0], Du[1], Du[2]};
        s.dv = {Dv[0], Dv[1], Dv[2]};
        s.duu = {Duu[0], Duu[1], Duu[2]};
        s.duv = {Duv[0], Duv[1], Duv[2]};
        s.dvv = {Dvv[0], Dvv[1], Dvv[2]};
        s.normal = safeNormal(s.du, s.dv);
        s.hasSecondDerivs = need2ndDerivs;
        if (!s.pos.allFinite()) return false;
    }
    return true;
}

bool OpenSubdivEvaluator::evaluateBfrFace(int baseFaceIdx, double u, double v,
                                          LimitSample& outSample,
                                          bool need2ndDerivs) const
{
    std::vector<LimitSample> batch;
    if (!evaluateBfrFaceBatch(baseFaceIdx, {{u, v}}, batch, need2ndDerivs) || batch.empty()) return false;
    outSample = batch[0];
    return true;
}

bool OpenSubdivEvaluator::evaluateBfrFaceStencils(int baseFaceIdx,
                                                  const std::vector<std::pair<double, double>>& uvs,
                                                  std::vector<LimitStencilRow>& outStencils,
                                                  bool need2ndDerivs) const
{
    outStencils.clear();
    if (!m_impl->initialized || baseFaceIdx < 0 || baseFaceIdx >= numBaseFaces() || uvs.empty()) return false;

    OpenSubdiv::Bfr::Surface<double> surf;
    if (!m_impl->surfaceFactory->InitVertexSurface(baseFaceIdx, &surf) || !surf.IsValid()) return false;

    const int nCV = surf.GetNumControlPoints();
    std::vector<int> cvIdx(static_cast<size_t>(nCV));
    surf.GetControlPointIndices(cvIdx.data());

    outStencils.resize(uvs.size());
    for (size_t i = 0; i < uvs.size(); ++i) {
        auto& row = outStencils[i];
        row.cvIndices = cvIdx;
        row.wP.assign(static_cast<size_t>(nCV), 0.0);
        row.wDu.assign(static_cast<size_t>(nCV), 0.0);
        row.wDv.assign(static_cast<size_t>(nCV), 0.0);
        const double uv[2] = {std::clamp(uvs[i].first, 0.0, 1.0), std::clamp(uvs[i].second, 0.0, 1.0)};
        if (need2ndDerivs) {
            row.wDuu.assign(static_cast<size_t>(nCV), 0.0);
            row.wDuv.assign(static_cast<size_t>(nCV), 0.0);
            row.wDvv.assign(static_cast<size_t>(nCV), 0.0);
            surf.EvaluateStencil(uv, row.wP.data(), row.wDu.data(), row.wDv.data(),
                                 row.wDuu.data(), row.wDuv.data(), row.wDvv.data());
        } else {
            surf.EvaluateStencil(uv, row.wP.data(), row.wDu.data(), row.wDv.data());
        }
    }
    return true;
}

bool OpenSubdivEvaluator::evaluateBfrStencil(int baseFaceIdx, double u, double v,
                                             LimitStencilRow& outStencil,
                                             bool need2ndDerivs) const
{
    std::vector<LimitStencilRow> batch;
    if (!evaluateBfrFaceStencils(baseFaceIdx, {{u, v}}, batch, need2ndDerivs) || batch.empty()) return false;
    outStencil = std::move(batch[0]);
    return true;
}

bool OpenSubdivEvaluator::buildLimitStencils(const std::vector<LimitEvalCoord>& coords,
                                             std::vector<LimitStencilRow>& outRows,
                                             bool need2ndDerivs,
                                             std::string* errorOut) const
{
    outRows.clear();
    if (!m_impl->initialized) {
        if (errorOut) *errorOut = "OpenSubdivEvaluator is not initialized.";
        return false;
    }
    if (coords.empty()) return true;

    const int nPtex = numPtexFaces();
    std::vector<double> sBuf(coords.size());
    std::vector<double> tBuf(coords.size());
    OpenSubdiv::Far::LimitStencilTableFactoryReal<double>::LocationArrayVec locs(coords.size());
    for (size_t i = 0; i < coords.size(); ++i) {
        if (coords[i].ptexFaceId < 0 || coords[i].ptexFaceId >= nPtex) {
            if (errorOut) *errorOut = "LimitEvalCoord ptexFaceId out of range.";
            return false;
        }
        sBuf[i] = std::clamp(coords[i].s, 0.0, 1.0);
        tBuf[i] = std::clamp(coords[i].t, 0.0, 1.0);
        locs[i].ptexIdx = coords[i].ptexFaceId;
        locs[i].numLocations = 1;
        locs[i].s = &sBuf[i];
        locs[i].t = &tBuf[i];
    }

    OpenSubdiv::Far::LimitStencilTableFactoryReal<double>::Options limOpts;
    limOpts.generate1stDerivatives = true;
    limOpts.generate2ndDerivatives = need2ndDerivs;

    std::unique_ptr<const OpenSubdiv::Far::LimitStencilTableReal<double>> table(
        OpenSubdiv::Far::LimitStencilTableFactoryReal<double>::Create(
            *m_impl->adaptiveRefiner, locs, nullptr, m_impl->patchTable.get(), limOpts));
    if (!table || table->GetNumStencils() != static_cast<int>(coords.size())) {
        if (errorOut) *errorOut = "OpenSubdiv LimitStencilTableFactoryReal<double>::Create failed.";
        return false;
    }

    outRows.resize(coords.size());
    for (size_t i = 0; i < coords.size(); ++i) {
        const auto st = table->GetLimitStencil(static_cast<int>(i));
        const int sz = st.GetSize();
        auto& row = outRows[i];
        row.cvIndices.assign(st.GetVertexIndices(), st.GetVertexIndices() + sz);
        row.wP.assign(st.GetWeights(), st.GetWeights() + sz);
        row.wDu.assign(st.GetDuWeights(), st.GetDuWeights() + sz);
        row.wDv.assign(st.GetDvWeights(), st.GetDvWeights() + sz);
        if (need2ndDerivs && st.GetDuuWeights()) {
            row.wDuu.assign(st.GetDuuWeights(), st.GetDuuWeights() + sz);
            row.wDuv.assign(st.GetDuvWeights(), st.GetDuvWeights() + sz);
            row.wDvv.assign(st.GetDvvWeights(), st.GetDvvWeights() + sz);
        }
    }
    return true;
}

void OpenSubdivEvaluator::applyPhantomBoundaryReflection(
    uint8_t boundaryMask, std::array<Eigen::Vector3d, 16>& p) noexcept
{
    if ((boundaryMask & 0x0Fu) == 0U) return;
    if (boundaryMask & 2U) { for (int r = 0; r < 4; ++r) p[4 * r + 3] = 2.0 * p[4 * r + 2] - p[4 * r + 1]; }
    if (boundaryMask & 8U) { for (int r = 0; r < 4; ++r) p[4 * r + 0] = 2.0 * p[4 * r + 1] - p[4 * r + 2]; }
    if (boundaryMask & 1U) { for (int c = 0; c < 4; ++c) p[0 + c] = 2.0 * p[4 + c] - p[8 + c]; }
    if (boundaryMask & 4U) { for (int c = 0; c < 4; ++c) p[12 + c] = 2.0 * p[8 + c] - p[4 + c]; }
}

bool OpenSubdivEvaluator::extractBSplinePatches(std::vector<BSplinePatchData>& outPatches,
                                                std::string* errorOut) const
{
    outPatches.clear();
    if (!m_impl->initialized || !m_impl->patchTable) {
        if (errorOut) *errorOut = "OpenSubdivEvaluator is not initialized.";
        return false;
    }

    const auto& pt = *m_impl->patchTable;
    outPatches.reserve(static_cast<size_t>(pt.GetNumPatchesTotal()));

    const int numArrays = pt.GetNumPatchArrays();
    for (int arr = 0; arr < numArrays; ++arr) {
        const auto desc = pt.GetPatchArrayDescriptor(arr);
        if (desc.GetType() != OpenSubdiv::Far::PatchDescriptor::REGULAR) {
            if (errorOut) *errorOut = "Unexpected non-REGULAR patch array in ENDCAP_BSPLINE_BASIS PatchTable.";
            return false;
        }
        const int numPatches = pt.GetNumPatches(arr);
        for (int pi = 0; pi < numPatches; ++pi) {
            const auto cvs = pt.GetPatchVertices(arr, pi);
            const auto param = pt.GetPatchParam(arr, pi);
            if (cvs.size() != 16) continue;

            BSplinePatchData pd;
            pd.ptexFaceId = param.GetFaceId();
            pd.baseFaceId = (pd.ptexFaceId >= 0 && pd.ptexFaceId < static_cast<int>(m_impl->ptexToBaseFace.size()))
                ? m_impl->ptexToBaseFace[static_cast<size_t>(pd.ptexFaceId)]
                : -1;
            pd.depth = static_cast<int>(param.GetDepth());
            pd.uIndex = static_cast<int>(param.GetU());
            pd.vIndex = static_cast<int>(param.GetV());
            pd.boundaryMask = static_cast<uint8_t>(param.GetBoundary() & 0x0Fu);
            pd.transitionMask = static_cast<uint8_t>(param.GetTransition() & 0x0Fu);
            pd.isRegular = param.IsRegular();
            pd.nonQuadRoot = param.NonQuadRoot();
            pd.boundaryGroupTag = (pd.baseFaceId >= 0) ? m_impl->cage.faceBoundaryGroup(pd.baseFaceId) : 0;

            // Populate hardCreaseEdgeMask for BOTH Hard Creases (>=10.0) and explicit Boundary edge tags
            if (pd.baseFaceId >= 0 && !pd.nonQuadRoot) {
                const auto& fv = m_impl->cage.faces()[static_cast<size_t>(pd.baseFaceId)];
                if (fv.size() == 4ULL) {
                    const int maxIdx = (1 << pd.depth) - 1;
                    auto isSeam = [&](int a, int b) {
                        return m_impl->cage.edgeCrease(a, b) >= SubDCage::kHardCreaseSharpness - 1e-6 ||
                               m_impl->cage.edgeBoundaryTag(a, b) != 0;
                    };
                    if (pd.vIndex == 0      && isSeam(fv[0], fv[1])) pd.hardCreaseEdgeMask |= 1U;
                    if (pd.uIndex == maxIdx && isSeam(fv[1], fv[2])) pd.hardCreaseEdgeMask |= 2U;
                    if (pd.vIndex == maxIdx && isSeam(fv[2], fv[3])) pd.hardCreaseEdgeMask |= 4U;
                    if (pd.uIndex == 0      && isSeam(fv[3], fv[0])) pd.hardCreaseEdgeMask |= 8U;
                }
            }

            for (int k = 0; k < 16; ++k) {
                const int idx = cvs[k];
                pd.controlPointIds[static_cast<size_t>(k)] = idx;
                const auto& v = m_impl->allPatchVerts[static_cast<size_t>(idx)];
                pd.controlPoints[static_cast<size_t>(k)] = {v.coords[0], v.coords[1], v.coords[2]};
            }
            applyPhantomBoundaryReflection(pd.boundaryMask, pd.controlPoints);
            outPatches.push_back(pd);
        }
    }
    return !outPatches.empty();
}

bool OpenSubdivEvaluator::evaluatePtexPoint(int ptexFaceId, double s, double t,
                                            LimitSample& outSample) const
{
    if (!m_impl->initialized || !m_impl->patchMap) return false;
    const auto* handle = m_impl->patchMap->FindPatch(ptexFaceId, s, t);
    if (!handle) return false;

    const auto cvs = m_impl->patchTable->GetPatchVertices(*handle);
    const auto param = m_impl->patchTable->GetPatchParam(*handle);
    const auto desc = m_impl->patchTable->GetPatchDescriptor(*handle);

    double wP[20] = {}, wDs[20] = {}, wDt[20] = {};
    const int nPts = OpenSubdiv::Far::internal::EvaluatePatchBasis<double>(
        desc.GetType(), param, s, t, wP, wDs, wDt);

    Eigen::Vector3d pos = Eigen::Vector3d::Zero();
    Eigen::Vector3d du = Eigen::Vector3d::Zero();
    Eigen::Vector3d dv = Eigen::Vector3d::Zero();
    for (int i = 0; i < nPts; ++i) {
        const auto& v = m_impl->allPatchVerts[static_cast<size_t>(cvs[i])];
        const Eigen::Vector3d pt(v.coords[0], v.coords[1], v.coords[2]);
        pos += wP[i] * pt;
        du += wDs[i] * pt;
        dv += wDt[i] * pt;
    }
    outSample.pos = pos;
    outSample.du = du;
    outSample.dv = dv;
    outSample.normal = safeNormal(du, dv);
    outSample.hasSecondDerivs = false;
    return pos.allFinite();
}

bool OpenSubdivEvaluator::subdivideUniformOnce(SubDCage& outSubdivided,
                                               std::string* errorOut) const
{
    outSubdivided.clear();
    if (!m_impl->initialized) {
        if (errorOut) *errorOut = "OpenSubdivEvaluator is not initialized.";
        return false;
    }
    return Detail::subdivideUniformOnceImpl(m_impl->cage, m_impl->opts.boundaryMode, outSubdivided, errorOut);
}

} // namespace TubeCAD::SubDCore
