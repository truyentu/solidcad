// libs/TubeCAD.SurfaceBRep/src/OcctCadG2Helpers.cpp
// Internal OCCT target-surface II-form query, tangent frame, and G0/G1/G2 metric helpers.
// STRICT LAYER PURITY: ZERO Qt, ZERO VTK, EIGEN_MPL2_ONLY.

#include "OcctCadG2Helpers.h"

#include <BRepLProp_SLProps.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <Standard_Failure.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>

namespace TubeCAD::SurfaceBRep::detail {

void NormalEqBuilder::addRow(const std::vector<std::pair<int, double>>& row, double bVal)
{
    for (const auto& a : row) {
        rhs(a.first) += a.second * bVal;
        for (const auto& b : row) trips.emplace_back(a.first, b.first, a.second * b.second);
    }
}

bool solve2x2Sym(double e, double f, double g, double r0, double r1, double& a, double& b) noexcept
{
    const double det = e * g - f * f;
    if (!std::isfinite(det) || std::abs(det) <= 1e-14 * std::max(1.0, e * g)) return false;
    a = (g * r0 - f * r1) / det;
    b = (e * r1 - f * r0) / det;
    return std::isfinite(a) && std::isfinite(b);
}

bool evalTargetII(const TargetSurfQuery& q, const Eigen::Vector3d& d1, const Eigen::Vector3d& d2, double& out) noexcept
{
    if (!q.hasCurvature) return false;
    double a1 = 0.0, b1 = 0.0, a2 = 0.0, b2 = 0.0;
    if (!solve2x2Sym(q.Et, q.Ft, q.Gt, q.dU.dot(d1), q.dV.dot(d1), a1, b1)) return false;
    if (!solve2x2Sym(q.Et, q.Ft, q.Gt, q.dU.dot(d2), q.dV.dot(d2), a2, b2)) return false;
    out = a1 * a2 * q.Lt + (a1 * b2 + b1 * a2) * q.Mt + b1 * b2 * q.Nt;
    return std::isfinite(out);
}

bool queryTargetSurface(const Eigen::Vector3d& pt, const TargetCadContext& ctx, TargetSurfQuery& out)
{
    out = TargetSurfQuery{};
    const gp_Pnt gp(pt.x(), pt.y(), pt.z());
    try {
        if (!ctx.edgeCurve.IsNull()) {
            GeomAPI_ProjectPointOnCurve proj(gp, ctx.edgeCurve, ctx.eFirst, ctx.eLast);
            double bestParam = ctx.eFirst;
            gp_Pnt best = ctx.edgeCurve->Value(ctx.eFirst);
            double bestD2 = gp.SquareDistance(best);
            const gp_Pnt pEnd = ctx.edgeCurve->Value(ctx.eLast);
            if (const double dEnd = gp.SquareDistance(pEnd); dEnd < bestD2) {
                bestD2 = dEnd; best = pEnd; bestParam = ctx.eLast;
            }
            if (proj.NbPoints() > 0 && gp.SquareDistance(proj.NearestPoint()) < bestD2) {
                best = proj.NearestPoint(); bestParam = proj.LowerDistanceParameter();
            }
            out.point = {best.X(), best.Y(), best.Z()};
            gp_Pnt tp; gp_Vec td1;
            ctx.edgeCurve->D1(bestParam, tp, td1);
            const Eigen::Vector3d tVec(td1.X(), td1.Y(), td1.Z());
            if (tVec.allFinite() && tVec.norm() > 1e-12) {
                out.curveTangent = tVec.normalized();
                out.hasTangent = true;
            }
        } else if (!ctx.rawFaceSurf.IsNull()) {
            const gp_Pnt qLoc = ctx.faceLoc.IsIdentity() ? gp : gp.Transformed(ctx.faceLoc.Inverted().Transformation());
            GeomAPI_ProjectPointOnSurf proj(qLoc, ctx.rawFaceSurf);
            if (proj.NbPoints() <= 0) return false;
            gp_Pnt nearPt = proj.NearestPoint();
            if (!ctx.faceLoc.IsIdentity()) nearPt.Transform(ctx.faceLoc.Transformation());
            out.point = {nearPt.X(), nearPt.Y(), nearPt.Z()};
        } else {
            return false;
        }

        if (!ctx.rawFaceSurf.IsNull()) {
            gp_Pnt q(out.point.x(), out.point.y(), out.point.z());
            if (!ctx.faceLoc.IsIdentity()) q.Transform(ctx.faceLoc.Inverted().Transformation());
            GeomAPI_ProjectPointOnSurf sProj(q, ctx.rawFaceSurf);
            if (sProj.NbPoints() > 0) {
                Standard_Real su = 0.0, sv = 0.0;
                sProj.LowerDistanceParameters(su, sv);
                BRepLProp_SLProps slp(ctx.faceAdapt, su, sv, 2, 1e-6);
                if (slp.IsNormalDefined()) {
                    gp_Dir nd = slp.Normal();
                    if (ctx.targetFace.Orientation() == TopAbs_REVERSED) nd.Reverse();
                    if (ctx.flipNormal) nd.Reverse();
                    out.normal = Eigen::Vector3d(nd.X(), nd.Y(), nd.Z()).normalized();
                    out.hasNormal = out.normal.allFinite() && out.normal.norm() > 0.5;
                }
                if (out.hasNormal && slp.IsCurvatureDefined()) {
                    const gp_Vec du = slp.D1U(), dv = slp.D1V();
                    const gp_Vec duu = slp.D2U(), duv = slp.DUV(), dvv = slp.D2V();
                    out.dU = {du.X(), du.Y(), du.Z()};
                    out.dV = {dv.X(), dv.Y(), dv.Z()};
                    out.Et = out.dU.dot(out.dU);
                    out.Ft = out.dU.dot(out.dV);
                    out.Gt = out.dV.dot(out.dV);
                    out.Lt = out.normal.dot(Eigen::Vector3d(duu.X(), duu.Y(), duu.Z()));
                    out.Mt = out.normal.dot(Eigen::Vector3d(duv.X(), duv.Y(), duv.Z()));
                    out.Nt = out.normal.dot(Eigen::Vector3d(dvv.X(), dvv.Y(), dvv.Z()));
                    out.maxPrincipalAbsK = std::max(std::abs(slp.MaxCurvature()), std::abs(slp.MinCurvature()));
                    out.hasCurvature = std::isfinite(out.Lt) && std::isfinite(out.Mt) && std::isfinite(out.Nt) &&
                                       (out.Et * out.Gt - out.Ft * out.Ft > 1e-12);
                }
            }
        }
        return out.point.allFinite();
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool isWellConditionedNormal(const SubDCore::LimitSample& ls) noexcept
{
    const double dScale = ls.du.norm() * ls.dv.norm();
    if (dScale <= 1e-12) return false;
    return ls.du.cross(ls.dv).norm() > 1e-6 * dScale;
}

void evalStencil2nd(const SubDCore::LimitStencilRow& st, const std::vector<Eigen::Vector3d>& verts,
                    SubDCore::LimitSample& out)
{
    out = SubDCore::LimitSample{};
    out.hasSecondDerivs = (st.wDuu.size() == st.cvIndices.size());
    for (size_t k = 0; k < st.cvIndices.size(); ++k) {
        const auto& v = verts[static_cast<size_t>(st.cvIndices[k])];
        out.pos += st.wP[k] * v;
        out.du += st.wDu[k] * v;
        out.dv += st.wDv[k] * v;
        if (out.hasSecondDerivs) {
            out.duu += st.wDuu[k] * v;
            out.duv += st.wDuv[k] * v;
            out.dvv += st.wDvv[k] * v;
        }
    }
    if (isWellConditionedNormal(out)) {
        out.normal = out.du.cross(out.dv).normalized();
    }
}

bool computeTangentFrame(const Eigen::Vector3d& normal, const Eigen::Vector3d& prefAlong,
                         const Eigen::Vector3d& fallbackAlong, Eigen::Vector3d& outTb, Eigen::Vector3d& outTp) noexcept
{
    Eigen::Vector3d rawTb = prefAlong - normal * normal.dot(prefAlong);
    if (rawTb.norm() <= 1e-10) rawTb = fallbackAlong - normal * normal.dot(fallbackAlong);
    if (rawTb.norm() <= 1e-10) {
        const Eigen::Vector3d ref = (std::abs(normal.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
        rawTb = ref - normal * normal.dot(ref);
    }
    if (rawTb.norm() <= 1e-10) return false;
    outTb = rawTb.normalized();
    outTp = normal.cross(outTb);
    if (outTp.norm() <= 1e-10) return false;
    outTp.normalize();
    return true;
}

Eigen::Vector3d alignedNormal(const Eigen::Vector3d& nLocal, const Eigen::Vector3d& nRef) noexcept
{
    if (nLocal.norm() <= 0.5) return nRef;
    return (nLocal.dot(nRef) >= 0.0) ? nLocal : (-nLocal);
}

std::unordered_set<int> collectNextRing(const SubDCore::SubDCage& cage,
                                        const std::unordered_set<int>& seed,
                                        const std::unordered_set<int>& excl)
{
    std::unordered_set<int> out;
    for (const auto& fv : cage.faces()) {
        bool touches = false;
        for (int vi : fv) { if (seed.count(vi)) { touches = true; break; } }
        if (!touches) continue;
        for (int vi : fv) { if (!seed.count(vi) && !excl.count(vi)) out.insert(vi); }
    }
    return out;
}

void measureFinalG2Metrics(const SubDCore::OpenSubdivEvaluator& eval,
                           const std::vector<G2SampleSpec>& samples,
                           const TargetCadContext& ctx,
                           const CadG2MatchOptions& opts,
                           CadG2MatchResult& res)
{
    double sumG0 = 0.0, sumG1 = 0.0, sumG2Rel = 0.0;
    int countG0 = 0, countG1 = 0, countG2 = 0, countG2Rel = 0;
    bool allG2Ok = true;

    auto recordKappa = [&](const SubDCore::LimitSample& ls, const Eigen::Vector3d& nUse,
                           const Eigen::Vector3d& dir, double kTarget, double maxPrinK) {
        const double E = ls.du.dot(ls.du), F = ls.du.dot(ls.dv), G = ls.dv.dot(ls.dv);
        double a = 0.0, b = 0.0;
        if (!solve2x2Sym(E, F, G, ls.du.dot(dir), ls.dv.dot(dir), a, b)) return;
        const double denom = (a * ls.du + b * ls.dv).squaredNorm();
        if (denom <= 1e-10) return;
        const double kSubD = nUse.dot(a * a * ls.duu + 2.0 * a * b * ls.duv + b * b * ls.dvv) / denom;
        const double absDiff = std::abs(kSubD - kTarget);
        const double kDenom = (std::abs(kTarget) > 0.1 * maxPrinK) ? std::abs(kTarget) : maxPrinK;
        const bool hasRefK = (kDenom > 1e-5);
        res.maxG2AbsDiffInvMm = std::max(res.maxG2AbsDiffInvMm, absDiff);
        ++countG2;
        if (hasRefK) {
            const double relErr = absDiff / kDenom;
            res.maxG2RelError = std::max(res.maxG2RelError, relErr);
            sumG2Rel += relErr;
            ++countG2Rel;
            if (!(relErr <= opts.g2RelTol || absDiff <= opts.g2AbsTolInvMm)) allG2Ok = false;
        } else {
            // Flat / umbilical zero-curvature target: enforce absolute curvature tolerance strictly!
            if (!(absDiff <= opts.g2AbsTolInvMm)) allG2Ok = false;
        }
    };

    for (const auto& smp : samples) {
        SubDCore::LimitSample lsBdy, lsIn;
        if (!eval.evaluateBfrFace(smp.baseFaceIdx, smp.u, smp.v, lsBdy, /*need2ndDerivs=*/true)) continue;
        TargetSurfQuery tq;
        if (!queryTargetSurface(lsBdy.pos, ctx, tq)) continue;

        const double g0 = (lsBdy.pos - tq.point).norm();
        res.maxG0ErrorMm = std::max(res.maxG0ErrorMm, g0);
        sumG0 += g0;
        ++countG0;

        if (tq.hasNormal && isWellConditionedNormal(lsBdy) && lsBdy.normal.norm() > 0.5) {
            const double angDeg = std::acos(std::clamp(std::abs(lsBdy.normal.dot(tq.normal)), 0.0, 1.0)) * kG2RadToDeg;
            res.maxG1AngleDeg = std::max(res.maxG1AngleDeg, angDeg);
            sumG1 += angDeg;
            ++countG1;
        }
        if (tq.hasCurvature && lsBdy.hasSecondDerivs && smp.isEdgeInterior) {
            const bool crossIsV = (smp.localEdge == 0 || smp.localEdge == 2);
            Eigen::Vector3d tb, tp;
            if (!computeTangentFrame(tq.normal, tq.hasTangent ? tq.curveTangent : (crossIsV ? lsBdy.du : lsBdy.dv),
                                     crossIsV ? lsBdy.du : lsBdy.dv, tb, tp)) continue;
            double kB = 0.0, kP = 0.0;
            if (!smp.touchesOpenCorner && evalTargetII(tq, tb, tb, kB)) {
                const Eigen::Vector3d nBdy = alignedNormal(
                    isWellConditionedNormal(lsBdy) ? lsBdy.normal : Eigen::Vector3d::Zero(), tq.normal);
                recordKappa(lsBdy, nBdy, tb, kB, tq.maxPrincipalAbsK);
            }
            if (evalTargetII(tq, tp, tp, kP) &&
                eval.evaluateBfrFace(smp.baseFaceIdx, smp.uIn, smp.vIn, lsIn, /*need2ndDerivs=*/true)) {
                const Eigen::Vector3d nIn = alignedNormal(
                    isWellConditionedNormal(lsIn) ? lsIn.normal : Eigen::Vector3d::Zero(), tq.normal);
                Eigen::Vector3d tbIn, tpIn;
                if (computeTangentFrame(nIn, tb, crossIsV ? lsIn.du : lsIn.dv, tbIn, tpIn)) {
                    recordKappa(lsIn, nIn, tpIn, kP, tq.maxPrincipalAbsK);
                }
            }
        }
    }
    res.meanG0ErrorMm = (countG0 > 0) ? (sumG0 / static_cast<double>(countG0)) : 0.0;
    res.meanG1AngleDeg = (countG1 > 0) ? (sumG1 / static_cast<double>(countG1)) : 0.0;
    res.meanG2RelError = (countG2Rel > 0) ? (sumG2Rel / static_cast<double>(countG2Rel)) : 0.0;
    res.meetsG0Tol = (countG0 > 0) && (res.maxG0ErrorMm <= opts.g0TolMm);
    res.meetsG1Tol = (countG1 > 0) && (res.maxG1AngleDeg <= opts.g1TolDeg);
    res.meetsG2Tol = (countG2 > 0) && allG2Ok;
}

} // namespace TubeCAD::SurfaceBRep::detail
