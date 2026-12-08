// libs/TubeCAD.SurfaceBRep/src/OcctCadG2CurvatureMatcher.cpp
// Layer 2 headless OCCT + Eigen MPL2 G2 Curvature Matcher (SF-28, GB-SF-W2-08, NEG-04).
// Uses OpenSubdivEvaluator (need2ndDerivs=true) + BRepLProp_SLProps(2) on 0/1/2-ring CVs.
// STRICT LAYER PURITY: ZERO Qt, ZERO VTK, EIGEN_MPL2_ONLY.

#include <TubeCAD/SurfaceBRep/OcctCadG2CurvatureMatcher.h>
#include "OcctCadG2Helpers.h"

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>

#include <BRep_Tool.hxx>
#include <TopLoc_Location.hxx>

#include <Eigen/Geometry>
#include <Eigen/SparseCore>
#if !defined(__EMSCRIPTEN__)
#include <Eigen/SparseLU>
#else
#include <Eigen/IterativeLinearSolvers>
#endif

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::SurfaceBRep {

namespace {

using namespace detail;

void addStencilVecRow(NormalEqBuilder& neq, const std::vector<int>& cvIdx,
                      const std::unordered_map<int, int>& v2f, const std::vector<double>& weights,
                      const Eigen::Vector3d& dir, double scale, double rhsVal)
{
    std::vector<std::pair<int, double>> row;
    row.reserve(cvIdx.size() * 3ULL);
    for (size_t k = 0; k < cvIdx.size(); ++k) {
        const auto it = v2f.find(cvIdx[k]);
        if (it == v2f.end()) continue;
        const double w = scale * weights[k];
        if (std::abs(w) <= 1e-14) continue;
        row.emplace_back(3 * it->second + 0, w * dir.x());
        row.emplace_back(3 * it->second + 1, w * dir.y());
        row.emplace_back(3 * it->second + 2, w * dir.z());
    }
    if (!row.empty()) neq.addRow(row, rhsVal);
}

void addG2BilinearRow(NormalEqBuilder& neq, const SubDCore::LimitStencilRow& st,
                      const std::unordered_map<int, int>& v2f, const Eigen::Vector3d& nRef,
                      const SubDCore::LimitSample& ls, double a1, double b1, double a2, double b2,
                      double targetII, double weight)
{
    const Eigen::Vector3d v1a = a1 * ls.du + b1 * ls.dv, v1b = a2 * ls.du + b2 * ls.dv;
    const double denA = v1a.squaredNorm(), denB = v1b.squaredNorm();
    if (denA <= 1e-10 || denB <= 1e-10) return;
    const double denAB = std::sqrt(denA * denB);
    const double sAB = 1.0 / std::sqrt(std::max(1e-12, (a1 * a1 + b1 * b1) * (a2 * a2 + b2 * b2)));
    const Eigen::Vector3d v2 = a1 * a2 * ls.duu + (a1 * b2 + b1 * a2) * ls.duv + b1 * b2 * ls.dvv;
    const double curII = nRef.dot(v2) / denAB;
    std::vector<std::pair<int, double>> row;
    row.reserve(st.cvIndices.size() * 3ULL);
    for (size_t k = 0; k < st.cvIndices.size(); ++k) {
        const auto it = v2f.find(st.cvIndices[k]);
        if (it == v2f.end()) continue;
        const double w2 = a1 * a2 * st.wDuu[k] + (a1 * b2 + b1 * a2) * st.wDuv[k] + b1 * b2 * st.wDvv[k];
        const double w1a = a1 * st.wDu[k] + b1 * st.wDv[k], w1b = a2 * st.wDu[k] + b2 * st.wDv[k];
        const Eigen::Vector3d g = (weight * sAB) * ((w2 / denAB) * nRef - curII * (w1a * v1a / denA + w1b * v1b / denB));
        if (g.squaredNorm() <= 1e-26) continue;
        row.emplace_back(3 * it->second + 0, g.x());
        row.emplace_back(3 * it->second + 1, g.y());
        row.emplace_back(3 * it->second + 2, g.z());
    }
    if (!row.empty()) neq.addRow(row, weight * sAB * (targetII - curII));
}

} // namespace

CadG2MatchResult OcctCadG2CurvatureMatcher::matchBoundaryG2(
    const SubDCore::SubDCage& cage, const std::vector<int>& borderVertexChain,
    const TopoDS_Edge& targetEdge, const TopoDS_Face& targetFace, const CadG2MatchOptions& opts)
{
    CadG2MatchResult res;
    SubDCore::CageTopologyStats stats{};
    if (!cage.validate(stats, &res.errorMessage)) {
        res.diagnosticCode = "ERR_G2_INVALID_INPUT";
        return res;
    }
    if (borderVertexChain.size() < 2ULL || targetFace.IsNull()) {
        res.diagnosticCode = "ERR_G2_INVALID_INPUT";
        res.errorMessage = "matchBoundaryG2 requires >= 2 border vertices and a valid targetFace.";
        return res;
    }

    const int nV = static_cast<int>(cage.vertexCount());
    std::unordered_set<int> ring0;
    std::unordered_set<uint64_t> borderEdgeKeys;
    for (size_t i = 0; i < borderVertexChain.size(); ++i) {
        const int vi = borderVertexChain[i];
        if (vi < 0 || vi >= nV) {
            res.diagnosticCode = "ERR_G2_INVALID_INPUT";
            res.errorMessage = "Border vertex index out of range.";
            return res;
        }
        ring0.insert(vi);
        if (i + 1ULL < borderVertexChain.size()) {
            borderEdgeKeys.insert(SubDCore::SubDCage::makeEdgeKey(vi, borderVertexChain[i + 1ULL]));
        }
    }
    const std::unordered_set<int> ring1 = collectNextRing(cage, ring0, {});
    const std::unordered_set<int> ring2 = collectNextRing(cage, ring1, ring0);

    TargetCadContext ctx;
    ctx.targetFace = targetFace;
    ctx.flipNormal = opts.flipTangent;
    if (!targetEdge.IsNull()) {
        TopLoc_Location loc;
        ctx.edgeCurve = BRep_Tool::Curve(targetEdge, loc, ctx.eFirst, ctx.eLast);
        if (!ctx.edgeCurve.IsNull() && !loc.IsIdentity()) {
            ctx.edgeCurve = Handle(Geom_Curve)::DownCast(ctx.edgeCurve->Transformed(loc.Transformation()));
        }
    }
    ctx.rawFaceSurf = BRep_Tool::Surface(targetFace, ctx.faceLoc);
    if (ctx.rawFaceSurf.IsNull()) {
        res.diagnosticCode = "ERR_G2_INVALID_INPUT";
        res.errorMessage = "targetFace has null Geom_Surface.";
        return res;
    }
    ctx.faceAdapt.Initialize(targetFace, Standard_False);

    SubDCore::OpenSubdivEvaluator eval;
    if (!eval.initialize(cage, SubDCore::PatchExportOptions{2, true, opts.boundaryMode}, &res.errorMessage)) {
        res.diagnosticCode = "ERR_G2_INVALID_INPUT";
        return res;
    }

    const auto bdyMask = cage.computeBoundaryVertexMask();
    const auto valences = cage.computeVertexValences();
    const bool isEdgeOnly = (opts.boundaryMode == SubDCore::BoundaryInterpolation::EdgeOnly);
    const int nSamp = std::clamp(opts.samplesPerEdge, 5, 13);
    const int chainStart = borderVertexChain.front();
    const int chainEnd = borderVertexChain.back();
    const bool chainIsClosed = (chainStart == chainEnd);

    std::vector<G2SampleSpec> samples;
    for (size_t fi = 0; fi < cage.faceCount(); ++fi) {
        const auto& fv = cage.faces()[fi];
        if (fv.size() != 4ULL) continue;
        for (int e = 0; e < 4; ++e) {
            const int ev0 = fv[static_cast<size_t>(e)];
            const int ev1 = fv[static_cast<size_t>((e + 1) & 3)];
            if (borderEdgeKeys.count(SubDCore::SubDCage::makeEdgeKey(ev0, ev1)) == 0ULL) continue;

            const bool v0OpenCorner = !chainIsClosed && bdyMask[static_cast<size_t>(ev0)] && valences[static_cast<size_t>(ev0)] == 2;
            const bool v1OpenCorner = !chainIsClosed && bdyMask[static_cast<size_t>(ev1)] && valences[static_cast<size_t>(ev1)] == 2;
            const bool edgeTouchesCorner = v0OpenCorner || v1OpenCorner;

            std::vector<std::pair<double, double>> uvs, uvsIn;
            uvs.reserve(static_cast<size_t>(nSamp));
            uvsIn.reserve(static_cast<size_t>(nSamp));
            for (int s = 0; s < nSamp; ++s) {
                double t = static_cast<double>(s) / static_cast<double>(nSamp - 1);
                // Under EdgeOnly, valence-2 open corners have parametric singularity (du = -dv => du x dv = 0);
                // nudge the corner sample slightly along the edge to obtain a well-conditioned limit normal.
                if (isEdgeOnly && s == 0 && v0OpenCorner) t = 0.04;
                if (isEdgeOnly && s == nSamp - 1 && v1OpenCorner) t = 0.96;
                const double u = (e == 0) ? t : ((e == 1) ? 1.0 : ((e == 2) ? 1.0 - t : 0.0));
                const double v = (e == 0) ? 0.0 : ((e == 1) ? t : ((e == 2) ? 1.0 : 1.0 - t));
                const double uI = (e == 0) ? t : ((e == 1) ? 0.0 : ((e == 2) ? 1.0 - t : 1.0));
                const double vI = (e == 0) ? 1.0 : ((e == 1) ? t : ((e == 2) ? 0.0 : 1.0 - t));
                uvs.emplace_back(u, v);
                uvsIn.emplace_back(uI, vI);
            }
            std::vector<SubDCore::LimitStencilRow> stRows, stRowsIn;
            if (!eval.evaluateBfrFaceStencils(static_cast<int>(fi), uvs, stRows, true)) continue;
            if (!eval.evaluateBfrFaceStencils(static_cast<int>(fi), uvsIn, stRowsIn, true)) continue;
            for (size_t s = 0; s < stRows.size(); ++s) {
                const bool end0 = (s == 0ULL) && !chainIsClosed && (ev0 == chainStart || ev0 == chainEnd);
                const bool end1 = (s + 1ULL == stRows.size()) && !chainIsClosed && (ev1 == chainStart || ev1 == chainEnd);
                samples.push_back({static_cast<int>(fi), e, uvs[s].first, uvs[s].second,
                                   uvsIn[s].first, uvsIn[s].second, end0 || end1,
                                   s > 0ULL && s + 1ULL < stRows.size(), edgeTouchesCorner,
                                   std::move(stRows[s]), std::move(stRowsIn[s])});
            }
        }
    }
    if (samples.empty()) {
        res.diagnosticCode = "ERR_G2_INVALID_INPUT";
        res.errorMessage = "No incident quad faces along borderVertexChain.";
        return res;
    }

    std::unordered_set<int> freeSet;
    auto addRing = [&](const std::unordered_set<int>& ring) {
        int cnt = 0;
        for (int vi : ring) {
            if (!opts.respectPinned || !cage.isVertexPinned(vi)) { freeSet.insert(vi); ++cnt; }
        }
        return cnt;
    };
    res.ring0Count = addRing(ring0);
    res.ring1Count = addRing(ring1);
    res.ring2Count = addRing(ring2);

    std::unordered_set<int> activeR2;
    for (const auto& smp : samples) {
        const auto& st = smp.stencilIn;
        if (st.wDuu.size() != st.cvIndices.size()) continue;
        for (size_t k = 0; k < st.cvIndices.size(); ++k) {
            const int cv = st.cvIndices[k];
            if (ring2.count(cv) && freeSet.count(cv) &&
                std::abs(st.wDuu[k]) + std::abs(st.wDuv[k]) + std::abs(st.wDvv[k]) > 1e-10) {
                activeR2.insert(cv);
            }
        }
    }
    res.underconstrainedRing = (res.ring1Count == 0 || activeR2.empty());
    if (freeSet.empty()) {
        res.diagnosticCode = res.underconstrainedRing ? "WARN_G2_UNDERCONSTRAINED_RING" : "ERR_G2_INVALID_INPUT";
        res.errorMessage = "All 0/1/2-ring CVs pinned.";
        return res;
    }

    std::vector<int> freeVerts(freeSet.begin(), freeSet.end());
    std::sort(freeVerts.begin(), freeVerts.end());
    std::unordered_map<int, int> v2f;
    for (size_t i = 0; i < freeVerts.size(); ++i) v2f[freeVerts[i]] = static_cast<int>(i);

    std::vector<std::vector<int>> vertNbrs(static_cast<size_t>(nV));
    double edgeLenSum = 0.0;
    int edgeLenCnt = 0;
    for (const auto& [ek, inc] : cage.buildEdgeMap()) {
        (void)ek;
        vertNbrs[static_cast<size_t>(inc.v0)].push_back(inc.v1);
        vertNbrs[static_cast<size_t>(inc.v1)].push_back(inc.v0);
        edgeLenSum += (cage.vertices()[static_cast<size_t>(inc.v0)] - cage.vertices()[static_cast<size_t>(inc.v1)]).norm();
        ++edgeLenCnt;
    }
    const double meanEdgeLen = (edgeLenCnt > 0) ? std::max(1.0, edgeLenSum / static_cast<double>(edgeLenCnt)) : 10.0;

    const int nFree = static_cast<int>(freeVerts.size());
    const int nDof = 3 * nFree;
    const int maxIters = std::clamp(opts.maxIterations, 1, 50);
    const double wG0 = std::max(1.0, opts.wG0);
    const double wG1 = std::max(0.5, opts.wG1);
    const double wG2 = std::max(0.1, opts.wG2);
    const double wFair = std::max(1e-6, opts.wFair);
    SubDCore::SubDCage workCage = cage;

    for (int iter = 0; iter < maxIters; ++iter) {
        res.iterations = iter + 1;
        NormalEqBuilder neq(nDof);
        neq.trips.reserve(samples.size() * 256ULL + static_cast<size_t>(nDof) * 4ULL);
        const double g2Ramp = (iter == 0) ? 0.35 : 1.0;
        const double lmStepDamp = std::max(0.05, 4.0 * std::pow(0.75, static_cast<double>(iter)));

        for (const auto& smp : samples) {
            SubDCore::LimitSample lsBdy, lsIn;
            evalStencil2nd(smp.stencil, workCage.vertices(), lsBdy);
            TargetSurfQuery tq;
            if (!queryTargetSurface(lsBdy.pos, ctx, tq)) continue;

            const Eigen::Vector3d errP = tq.point - lsBdy.pos;
            if (tq.hasTangent && !smp.isChainEndpoint) {
                Eigen::Vector3d e1 = (tq.hasNormal && std::abs(tq.normal.dot(tq.curveTangent)) < 0.95)
                    ? (tq.normal - tq.curveTangent * tq.normal.dot(tq.curveTangent)).normalized()
                    : ((std::abs(tq.curveTangent.x()) < 0.9 ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY())
                           .cross(tq.curveTangent).normalized());
                const Eigen::Vector3d e2 = tq.curveTangent.cross(e1).normalized();
                addStencilVecRow(neq, smp.stencil.cvIndices, v2f, smp.stencil.wP, e1, wG0, wG0 * e1.dot(errP));
                addStencilVecRow(neq, smp.stencil.cvIndices, v2f, smp.stencil.wP, e2, wG0, wG0 * e2.dot(errP));
                const double wT = (chainIsClosed ? 0.01 : 0.0005) * wG0;
                addStencilVecRow(neq, smp.stencil.cvIndices, v2f, smp.stencil.wP, tq.curveTangent, wT, wT * tq.curveTangent.dot(errP));
            } else if (!tq.hasTangent && tq.hasNormal) {
                // Direct face matching (null targetEdge): strong point-to-tangent-plane normal constraint
                // + gentle tangential anchor so CVs can glide along targetFace to satisfy G1/G2 cleanly.
                addStencilVecRow(neq, smp.stencil.cvIndices, v2f, smp.stencil.wP, tq.normal, wG0, wG0 * tq.normal.dot(errP));
                Eigen::Vector3d tb, tp;
                if (computeTangentFrame(tq.normal, lsBdy.du, lsBdy.dv, tb, tp)) {
                    const double wSlide = (smp.isChainEndpoint ? 0.15 : 0.01) * wG0;
                    addStencilVecRow(neq, smp.stencil.cvIndices, v2f, smp.stencil.wP, tb, wSlide, wSlide * tb.dot(errP));
                    addStencilVecRow(neq, smp.stencil.cvIndices, v2f, smp.stencil.wP, tp, wSlide, wSlide * tp.dot(errP));
                }
            } else {
                const Eigen::Vector3d ax3[3] = {Eigen::Vector3d::UnitX(), Eigen::Vector3d::UnitY(), Eigen::Vector3d::UnitZ()};
                for (int ax = 0; ax < 3; ++ax) {
                    addStencilVecRow(neq, smp.stencil.cvIndices, v2f, smp.stencil.wP, ax3[ax], wG0, wG0 * errP[ax]);
                }
            }

            const bool crossIsV = (smp.localEdge == 0 || smp.localEdge == 2);
            if (tq.hasNormal) {
                auto addOrthoG1Row = [&](const std::vector<double>& wDeriv, const Eigen::Vector3d& dCur, double wLocal) {
                    const double dLen = dCur.norm();
                    if (dLen <= 1e-10) return;
                    const Eigen::Vector3d dHat = dCur / dLen;
                    const Eigen::Vector3d nPerp = tq.normal - tq.normal.dot(dHat) * dHat;
                    Eigen::Vector3d weing = Eigen::Vector3d::Zero();
                    double ad = 0.0, bd = 0.0, cu = 0.0, cv = 0.0;
                    if (tq.hasCurvature && solve2x2Sym(tq.Et, tq.Ft, tq.Gt, tq.dU.dot(dCur), tq.dV.dot(dCur), ad, bd) &&
                        solve2x2Sym(tq.Et, tq.Ft, tq.Gt, tq.Lt * ad + tq.Mt * bd, tq.Mt * ad + tq.Nt * bd, cu, cv)) {
                        weing = -(cu * tq.dU + cv * tq.dV);
                    }
                    std::vector<std::pair<int, double>> row;
                    row.reserve(smp.stencil.cvIndices.size() * 3ULL);
                    for (size_t k = 0; k < smp.stencil.cvIndices.size(); ++k) {
                        const auto it = v2f.find(smp.stencil.cvIndices[k]);
                        if (it == v2f.end()) continue;
                        const Eigen::Vector3d g = wLocal * (wDeriv[k] * nPerp + smp.stencil.wP[k] * weing);
                        if (g.squaredNorm() <= 1e-26) continue;
                        row.emplace_back(3 * it->second + 0, g.x());
                        row.emplace_back(3 * it->second + 1, g.y());
                        row.emplace_back(3 * it->second + 2, g.z());
                    }
                    if (!row.empty()) neq.addRow(row, -wLocal * tq.normal.dot(dCur));
                };
                const Eigen::Vector3d& dCross = crossIsV ? lsBdy.dv : lsBdy.du;
                const Eigen::Vector3d& dAlong = crossIsV ? lsBdy.du : lsBdy.dv;
                const auto& wCross = crossIsV ? smp.stencil.wDv : smp.stencil.wDu;
                const auto& wAlong = crossIsV ? smp.stencil.wDu : smp.stencil.wDv;
                const double wEnd = smp.isChainEndpoint ? 2.5 : 0.75;
                addOrthoG1Row(wAlong, dAlong, (smp.isChainEndpoint ? 2.5 : 0.5) * wG1);
                // Gram-Schmidt orthogonalize dCross wrt dAlong so nearly collinear EdgeOnly corners keep full G1 rank!
                const double alongSq = dAlong.squaredNorm();
                const double cosAng = (alongSq > 1e-12 && dCross.norm() > 1e-12)
                    ? (dCross.dot(dAlong) / (std::sqrt(alongSq) * dCross.norm())) : 0.0;
                const double projAlpha = (alongSq > 1e-12) ? (dCross.dot(dAlong) / alongSq) : 0.0;
                const Eigen::Vector3d dCrossOrtho = dCross - projAlpha * dAlong;
                if (std::abs(cosAng) > 0.25 && dCrossOrtho.norm() > 1e-8) {
                    std::vector<double> wCrossOrtho(wCross.size(), 0.0);
                    for (size_t k = 0; k < wCross.size(); ++k) wCrossOrtho[k] = wCross[k] - projAlpha * wAlong[k];
                    const double scaleBoost = std::min(12.0, dCross.norm() / dCrossOrtho.norm());
                    addOrthoG1Row(wCrossOrtho, dCrossOrtho, wEnd * scaleBoost * wG1);
                } else {
                    addOrthoG1Row(wCross, dCross, (isEdgeOnly ? wEnd : 0.75) * wG1);
                }
            }

            if (!res.underconstrainedRing && tq.hasCurvature && lsBdy.hasSecondDerivs && smp.isEdgeInterior) {
                Eigen::Vector3d tb, tp;
                if (computeTangentFrame(tq.normal, tq.hasTangent ? tq.curveTangent : (crossIsV ? lsBdy.du : lsBdy.dv),
                                        crossIsV ? lsBdy.du : lsBdy.dv, tb, tp)) {
                    const double Eb = lsBdy.du.dot(lsBdy.du), Fb = lsBdy.du.dot(lsBdy.dv), Gb = lsBdy.dv.dot(lsBdy.dv);
                    const double wG2Eff = g2Ramp * 5.0 * wG2;
                    double ab = 0.0, bb = 0.0, ap = 0.0, bp = 0.0, kB = 0.0, kP = 0.0, tau = 0.0;
                    if (!smp.touchesOpenCorner &&
                        solve2x2Sym(Eb, Fb, Gb, lsBdy.du.dot(tb), lsBdy.dv.dot(tb), ab, bb) && evalTargetII(tq, tb, tb, kB)) {
                        addG2BilinearRow(neq, smp.stencil, v2f, tq.normal, lsBdy, ab, bb, ab, bb, kB, wG2Eff);
                        if (solve2x2Sym(Eb, Fb, Gb, lsBdy.du.dot(tp), lsBdy.dv.dot(tp), ap, bp) && evalTargetII(tq, tb, tp, tau)) {
                            addG2BilinearRow(neq, smp.stencil, v2f, tq.normal, lsBdy, ab, bb, ap, bp, tau, 0.5 * wG2Eff);
                        }
                    }
                    evalStencil2nd(smp.stencilIn, workCage.vertices(), lsIn);
                    if (lsIn.hasSecondDerivs && evalTargetII(tq, tp, tp, kP)) {
                        const Eigen::Vector3d nIn = alignedNormal(lsIn.normal, tq.normal);
                        Eigen::Vector3d tbIn, tpIn;
                        if (computeTangentFrame(nIn, tb, crossIsV ? lsIn.du : lsIn.dv, tbIn, tpIn)) {
                            const double Ei = lsIn.du.dot(lsIn.du), Fi = lsIn.du.dot(lsIn.dv), Gi = lsIn.dv.dot(lsIn.dv);
                            double api = 0.0, bpi = 0.0;
                            if (solve2x2Sym(Ei, Fi, Gi, lsIn.du.dot(tpIn), lsIn.dv.dot(tpIn), api, bpi)) {
                                addG2BilinearRow(neq, smp.stencilIn, v2f, nIn, lsIn, api, bpi, api, bpi, kP, wG2Eff);
                            }
                        }
                    }
                }
            }
        }

        for (int i = 0; i < nFree; ++i) {
            const int vi = freeVerts[static_cast<size_t>(i)];
            const auto& nbrs = vertNbrs[static_cast<size_t>(vi)];
            if (!ring0.count(vi) && !nbrs.empty()) {
                const double invN = 1.0 / static_cast<double>(nbrs.size());
                Eigen::Vector3d avg = Eigen::Vector3d::Zero();
                for (int nb : nbrs) avg += workCage.vertices()[static_cast<size_t>(nb)];
                const Eigen::Vector3d lap = avg * invN - workCage.vertices()[static_cast<size_t>(vi)];
                for (int ax = 0; ax < 3; ++ax) {
                    std::vector<std::pair<int, double>> row{{3 * i + ax, wFair}};
                    for (int nb : nbrs) {
                        if (const auto it = v2f.find(nb); it != v2f.end()) row.emplace_back(3 * it->second + ax, -wFair * invN);
                    }
                    neq.addRow(row, wFair * lap[ax]);
                }
            }
            for (int ax = 0; ax < 3; ++ax) neq.trips.emplace_back(3 * i + ax, 3 * i + ax, lmStepDamp);
        }

        Eigen::SparseMatrix<double> H(nDof, nDof);
        H.setFromTriplets(neq.trips.begin(), neq.trips.end());
        H.makeCompressed();
#if !defined(__EMSCRIPTEN__)
        Eigen::SparseLU<Eigen::SparseMatrix<double>> solver;
        solver.analyzePattern(H);
        solver.factorize(H);
        if (solver.info() != Eigen::Success) {
            res.diagnosticCode = "ERR_G2_SOLVER_FAILED";
            res.errorMessage = "SparseLU factorization failed.";
            return res;
        }
        const Eigen::VectorXd delta = solver.solve(neq.rhs);
        if (solver.info() != Eigen::Success || !delta.allFinite()) {
            res.diagnosticCode = "ERR_G2_SOLVER_FAILED";
            res.errorMessage = "SparseLU solve failed.";
            return res;
        }
#else
        Eigen::ConjugateGradient<Eigen::SparseMatrix<double>, Eigen::Lower | Eigen::Upper,
                                 Eigen::DiagonalPreconditioner<double>> solver;
        solver.setMaxIterations(1200);
        solver.setTolerance(1e-12);
        solver.compute(H);
        if (solver.info() != Eigen::Success) {
            res.diagnosticCode = "ERR_G2_SOLVER_FAILED";
            res.errorMessage = "CG factorization failed.";
            return res;
        }
        const Eigen::VectorXd delta = solver.solve(neq.rhs);
        if (!delta.allFinite()) {
            res.diagnosticCode = "ERR_G2_SOLVER_FAILED";
            res.errorMessage = "CG solve failed.";
            return res;
        }
#endif

        double maxRawStep = 0.0;
        for (int i = 0; i < nFree; ++i) {
            maxRawStep = std::max(maxRawStep, Eigen::Vector3d(delta(3 * i), delta(3 * i + 1), delta(3 * i + 2)).norm());
        }
        const double maxAllowedStep = std::max(0.05 * meanEdgeLen, 0.35 * meanEdgeLen * std::pow(0.85, static_cast<double>(iter)));
        const double stepScale = (maxRawStep > maxAllowedStep) ? (maxAllowedStep / maxRawStep) : 1.0;
        for (int i = 0; i < nFree; ++i) {
            workCage.vertices()[static_cast<size_t>(freeVerts[static_cast<size_t>(i)])] +=
                stepScale * Eigen::Vector3d(delta(3 * i), delta(3 * i + 1), delta(3 * i + 2));
        }
        if (maxRawStep * stepScale < 1e-5 && iter >= 2) break;
    }

    if (!eval.updateControlVertices(workCage.vertices(), &res.errorMessage)) {
        res.diagnosticCode = "ERR_G2_EVAL_FAILED";
        return res;
    }
    measureFinalG2Metrics(eval, samples, ctx, opts, res);
    res.matchedCage = std::move(workCage);
    if (res.underconstrainedRing) {
        res.diagnosticCode = "WARN_G2_UNDERCONSTRAINED_RING";
        res.ok = res.meetsG0Tol && res.meetsG1Tol;
        res.errorMessage = "Cage has < 2 free interior rings for G2 curvature control; solved best-effort G1+.";
    } else {
        res.ok = res.meetsG0Tol && res.meetsG1Tol && res.meetsG2Tol;
        if (!res.ok) {
            res.diagnosticCode = "WARN_CAD_MATCH_GAP";
            res.errorMessage = "G2 curvature match exceeded G0/G1/G2 tolerances.";
        }
    }
    return res;
}

} // namespace TubeCAD::SurfaceBRep
