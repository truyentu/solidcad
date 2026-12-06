// libs/TubeCAD.SurfaceBRep/src/OcctCadBoundaryMatcher.cpp
// Layer 2 headless OCCT + Eigen MPL2 G0/G1 CAD Boundary Matcher & Delete-and-Knit (GB-SF-05).
// STRICT LAYER PURITY: ZERO Qt, ZERO VTK, EIGEN_MPL2_ONLY.

#include <TubeCAD/SurfaceBRep/OcctCadBoundaryMatcher.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_MapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Geometry>
#include <Eigen/SparseCore>
#include <Eigen/SparseLU>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::SurfaceBRep {

namespace {

constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;

struct BoundarySampleSpec {
    int baseFaceIdx = -1;
    int localEdge = 0; // 0:v=0, 1:u=1, 2:v=1, 3:u=0
    bool isChainEndpoint = false;
    SubDCore::LimitStencilRow stencil;
};

bool projectPointOnEdgeOrFace(const Eigen::Vector3d& pt,
                              const Handle(Geom_Curve)& edgeCurve,
                              double eFirst,
                              double eLast,
                              const Handle(Geom_Surface)& faceSurf,
                              const TopoDS_Face& targetFace,
                              bool flipNormal,
                              Eigen::Vector3d& outClosestPt,
                              Eigen::Vector3d& outCurveTangent,
                              bool& outHasTangent,
                              Eigen::Vector3d& outNormal,
                              bool& outHasNormal)
{
    outHasTangent = false;
    outHasNormal = false;
    const gp_Pnt gp(pt.x(), pt.y(), pt.z());
    try {
        if (!edgeCurve.IsNull()) {
            GeomAPI_ProjectPointOnCurve proj(gp, edgeCurve, eFirst, eLast);
            double bestParam = eFirst;
            gp_Pnt best = edgeCurve->Value(eFirst);
            double bestD2 = gp.SquareDistance(best);
            const gp_Pnt pEnd = edgeCurve->Value(eLast);
            if (const double dEnd = gp.SquareDistance(pEnd); dEnd < bestD2) {
                bestD2 = dEnd;
                best = pEnd;
                bestParam = eLast;
            }
            if (proj.NbPoints() > 0) {
                const gp_Pnt nearPt = proj.NearestPoint();
                if (gp.SquareDistance(nearPt) < bestD2) {
                    best = nearPt;
                    bestParam = proj.LowerDistanceParameter();
                }
            }
            outClosestPt = {best.X(), best.Y(), best.Z()};
            gp_Pnt tp;
            gp_Vec td1;
            edgeCurve->D1(bestParam, tp, td1);
            const Eigen::Vector3d tVec(td1.X(), td1.Y(), td1.Z());
            if (tVec.allFinite() && tVec.norm() > 1e-12) {
                outCurveTangent = tVec.normalized();
                outHasTangent = true;
            }
        } else if (!faceSurf.IsNull()) {
            GeomAPI_ProjectPointOnSurf proj(gp, faceSurf);
            if (proj.NbPoints() <= 0) return false;
            const gp_Pnt nearPt = proj.NearestPoint();
            outClosestPt = {nearPt.X(), nearPt.Y(), nearPt.Z()};
        } else {
            return false;
        }

        if (!faceSurf.IsNull()) {
            const gp_Pnt q(outClosestPt.x(), outClosestPt.y(), outClosestPt.z());
            GeomAPI_ProjectPointOnSurf sProj(q, faceSurf);
            if (sProj.NbPoints() > 0) {
                Standard_Real su = 0.0, sv = 0.0;
                sProj.LowerDistanceParameters(su, sv);
                BRepAdaptor_Surface adapt(targetFace, Standard_False);
                BRepLProp_SLProps slp(adapt, su, sv, 1, 1e-6);
                if (slp.IsNormalDefined()) {
                    gp_Dir nd = slp.Normal();
                    if (targetFace.Orientation() == TopAbs_REVERSED) nd.Reverse();
                    if (flipNormal) nd.Reverse();
                    outNormal = Eigen::Vector3d(nd.X(), nd.Y(), nd.Z()).normalized();
                    outHasNormal = outNormal.allFinite() && outNormal.norm() > 0.5;
                }
            }
        }
        return outClosestPt.allFinite();
    } catch (const Standard_Failure&) {
        return false;
    }
}

void evalStencil(const SubDCore::LimitStencilRow& st,
                 const std::vector<Eigen::Vector3d>& verts,
                 Eigen::Vector3d& outP,
                 Eigen::Vector3d& outDu,
                 Eigen::Vector3d& outDv)
{
    outP.setZero();
    outDu.setZero();
    outDv.setZero();
    for (size_t k = 0; k < st.cvIndices.size(); ++k) {
        const auto& v = verts[static_cast<size_t>(st.cvIndices[k])];
        outP += st.wP[k] * v;
        outDu += st.wDu[k] * v;
        outDv += st.wDv[k] * v;
    }
}

} // namespace

CadBoundaryMatchResult OcctCadBoundaryMatcher::matchBoundaryG0G1(
    const SubDCore::SubDCage& cage,
    const std::vector<int>& borderVertexChain,
    const TopoDS_Edge& targetEdge,
    const TopoDS_Face& targetFace,
    const CadBoundaryMatchOptions& opts)
{
    CadBoundaryMatchResult res;
    SubDCore::CageTopologyStats stats{};
    if (!cage.validate(stats, &res.errorMessage)) return res;
    if (borderVertexChain.size() < 2ULL) {
        res.errorMessage = "matchBoundaryG0G1 requires at least 2 border vertices.";
        return res;
    }
    if (targetEdge.IsNull() && targetFace.IsNull()) {
        res.errorMessage = "matchBoundaryG0G1 requires a valid targetEdge or targetFace.";
        return res;
    }

    std::unordered_set<int> borderVertSet;
    std::unordered_set<uint64_t> borderEdgeKeys;
    const int nV = static_cast<int>(cage.vertexCount());
    for (size_t i = 0; i < borderVertexChain.size(); ++i) {
        const int vi = borderVertexChain[i];
        if (vi < 0 || vi >= nV) {
            res.errorMessage = "Border vertex index out of range.";
            return res;
        }
        borderVertSet.insert(vi);
        if (i + 1ULL < borderVertexChain.size()) {
            borderEdgeKeys.insert(SubDCore::SubDCage::makeEdgeKey(vi, borderVertexChain[i + 1ULL]));
        }
    }

    Handle(Geom_Curve) edgeCurve;
    double eFirst = 0.0, eLast = 0.0;
    if (!targetEdge.IsNull()) {
        TopLoc_Location loc;
        edgeCurve = BRep_Tool::Curve(targetEdge, loc, eFirst, eLast);
        if (!edgeCurve.IsNull() && !loc.IsIdentity()) {
            edgeCurve = Handle(Geom_Curve)::DownCast(edgeCurve->Transformed(loc.Transformation()));
        }
    }
    Handle(Geom_Surface) faceSurf;
    if (!targetFace.IsNull()) {
        TopLoc_Location fLoc;
        faceSurf = BRep_Tool::Surface(targetFace, fLoc);
        if (!faceSurf.IsNull() && !fLoc.IsIdentity()) {
            faceSurf = Handle(Geom_Surface)::DownCast(faceSurf->Transformed(fLoc.Transformation()));
        }
    }

    SubDCore::OpenSubdivEvaluator eval;
    SubDCore::PatchExportOptions pOpts;
    pOpts.maxIsolationLevel = 2;
    if (!eval.initialize(cage, pOpts, &res.errorMessage)) return res;

    std::vector<BoundarySampleSpec> samples;
    std::unordered_set<int> freeVertSet = borderVertSet;
    const int nSamp = std::clamp(opts.samplesPerEdge, 5, 15);
    const bool wantG1 = (opts.continuity == CadMatchContinuity::G1) && !faceSurf.IsNull();

    const int chainStartVert = borderVertexChain.front();
    const int chainEndVert = borderVertexChain.back();
    const bool chainIsClosed = (chainStartVert == chainEndVert);

    for (size_t fi = 0; fi < cage.faceCount(); ++fi) {
        const auto& fv = cage.faces()[fi];
        if (fv.size() != 4ULL) continue;
        bool touchesBorder = false;
        for (int vi : fv) {
            if (borderVertSet.count(vi)) { touchesBorder = true; break; }
        }
        if (touchesBorder && wantG1) {
            for (int vi : fv) freeVertSet.insert(vi);
        }
        for (int e = 0; e < 4; ++e) {
            const int ev0 = fv[static_cast<size_t>(e)];
            const int ev1 = fv[static_cast<size_t>((e + 1) & 3)];
            const uint64_t ek = SubDCore::SubDCage::makeEdgeKey(ev0, ev1);
            if (borderEdgeKeys.count(ek) == 0ULL) continue;
            std::vector<std::pair<double, double>> uvs;
            uvs.reserve(static_cast<size_t>(nSamp));
            for (int s = 0; s < nSamp; ++s) {
                const double t = static_cast<double>(s) / static_cast<double>(nSamp - 1);
                double u = 0.0, v = 0.0;
                if (e == 0) { u = t; v = 0.0; }
                else if (e == 1) { u = 1.0; v = t; }
                else if (e == 2) { u = 1.0 - t; v = 1.0; }
                else { u = 0.0; v = 1.0 - t; }
                uvs.emplace_back(u, v);
            }
            std::vector<SubDCore::LimitStencilRow> stRows;
            if (!eval.evaluateBfrFaceStencils(static_cast<int>(fi), uvs, stRows, false)) continue;
            for (size_t s = 0; s < stRows.size(); ++s) {
                const bool atEnd0 = (s == 0ULL) && !chainIsClosed && (ev0 == chainStartVert || ev0 == chainEndVert);
                const bool atEnd1 = (s + 1ULL == stRows.size()) && !chainIsClosed && (ev1 == chainStartVert || ev1 == chainEndVert);
                samples.push_back({static_cast<int>(fi), e, atEnd0 || atEnd1, std::move(stRows[s])});
            }
        }
    }

    if (samples.empty()) {
        res.errorMessage = "No incident quad faces found along borderVertexChain.";
        return res;
    }

    std::vector<int> freeVerts(freeVertSet.begin(), freeVertSet.end());
    std::sort(freeVerts.begin(), freeVerts.end());
    std::unordered_map<int, int> vertToFreeIdx;
    for (size_t i = 0; i < freeVerts.size(); ++i) vertToFreeIdx[freeVerts[i]] = static_cast<int>(i);

    const int nFree = static_cast<int>(freeVerts.size());
    const int nDof = 3 * nFree;
    SubDCore::SubDCage workCage = cage;
    const int maxIters = std::clamp(opts.maxIterations, 1, 40);
    const double wG0 = 50.0;
    const double wG1Base = 80.0 * std::clamp(opts.tangentStrength, 0.2, 3.0);
    const double lmStepDamp = std::max(1e-6, opts.regularizationWeight * 0.1);

    for (int iter = 0; iter < maxIters; ++iter) {
        std::vector<Eigen::Triplet<double>> hTrips;
        hTrips.reserve(samples.size() * 96ULL + static_cast<size_t>(nDof));
        Eigen::VectorXd rhs = Eigen::VectorXd::Zero(nDof);

        auto addLinearRow = [&](const std::vector<std::pair<int, double>>& rowEntries, double bVal) {
            for (const auto& a : rowEntries) {
                rhs(a.first) += a.second * bVal;
                for (const auto& b : rowEntries) hTrips.emplace_back(a.first, b.first, a.second * b.second);
            }
        };

        for (const auto& smp : samples) {
            Eigen::Vector3d curP, curDu, curDv;
            evalStencil(smp.stencil, workCage.vertices(), curP, curDu, curDv);
            Eigen::Vector3d qCad, tCad, nCad;
            bool hasT = false, hasN = false;
            if (!projectPointOnEdgeOrFace(curP, edgeCurve, eFirst, eLast, faceSurf, targetFace,
                                          opts.flipTangent, qCad, tCad, hasT, nCad, hasN)) {
                continue;
            }

            // G0 position rows: anisotropic point-to-curve-line (free tangential slide on interior samples
            // allows border CVs to attain exact tangent handles at sharp corners!)
            const Eigen::Vector3d errP = qCad - curP;
            auto addDirPosRow = [&](const Eigen::Vector3d& dir, double weight) {
                std::vector<std::pair<int, double>> row;
                for (size_t k = 0; k < smp.stencil.cvIndices.size(); ++k) {
                    const auto it = vertToFreeIdx.find(smp.stencil.cvIndices[k]);
                    if (it == vertToFreeIdx.end()) continue;
                    const double wp = weight * smp.stencil.wP[k];
                    if (std::abs(wp) <= 1e-14) continue;
                    row.emplace_back(3 * it->second + 0, wp * dir.x());
                    row.emplace_back(3 * it->second + 1, wp * dir.y());
                    row.emplace_back(3 * it->second + 2, wp * dir.z());
                }
                if (!row.empty()) addLinearRow(row, weight * dir.dot(errP));
            };

            if (hasT && !smp.isChainEndpoint) {
                Eigen::Vector3d e1 = (hasN && std::abs(nCad.dot(tCad)) < 0.95)
                    ? (nCad - tCad * nCad.dot(tCad)).normalized()
                    : ((std::abs(tCad.x()) < 0.9 ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY())
                       .cross(tCad).normalized());
                const Eigen::Vector3d e2 = tCad.cross(e1).normalized();
                addDirPosRow(e1, wG0);
                addDirPosRow(e2, wG0);
                addDirPosRow(tCad, 0.002 * wG0);
            } else {
                for (int ax = 0; ax < 3; ++ax) {
                    std::vector<std::pair<int, double>> row;
                    for (size_t k = 0; k < smp.stencil.cvIndices.size(); ++k) {
                        const auto it = vertToFreeIdx.find(smp.stencil.cvIndices[k]);
                        if (it == vertToFreeIdx.end()) continue;
                        const double w = wG0 * smp.stencil.wP[k];
                        if (std::abs(w) > 1e-14) row.emplace_back(3 * it->second + ax, w);
                    }
                    if (!row.empty()) addLinearRow(row, wG0 * errP[ax]);
                }
            }

            // G1 tangent orthogonality rows: BOTH n_cad . dCross = 0 AND n_cad . dAlong = 0
            // (n_subd = dU x dV is parallel to n_cad iff both surface tangents are orthogonal to n_cad)
            if (wantG1 && hasN) {
                auto addTangentRow = [&](const std::vector<double>& wDeriv, const Eigen::Vector3d& dCur, double weight) {
                    const double scale = weight / std::max(1.0, dCur.norm());
                    std::vector<std::pair<int, double>> row;
                    for (size_t k = 0; k < smp.stencil.cvIndices.size(); ++k) {
                        const auto it = vertToFreeIdx.find(smp.stencil.cvIndices[k]);
                        if (it == vertToFreeIdx.end()) continue;
                        const double wc = scale * wDeriv[k];
                        if (std::abs(wc) <= 1e-14) continue;
                        row.emplace_back(3 * it->second + 0, wc * nCad.x());
                        row.emplace_back(3 * it->second + 1, wc * nCad.y());
                        row.emplace_back(3 * it->second + 2, wc * nCad.z());
                    }
                    if (!row.empty()) addLinearRow(row, -scale * nCad.dot(dCur));
                };
                const bool crossIsV = (smp.localEdge == 0 || smp.localEdge == 2);
                const double alongWeight = smp.isChainEndpoint ? (3.0 * wG1Base) : (1.5 * wG1Base);
                addTangentRow(crossIsV ? smp.stencil.wDv : smp.stencil.wDu,
                              crossIsV ? curDv : curDu, wG1Base);
                addTangentRow(crossIsV ? smp.stencil.wDu : smp.stencil.wDv,
                              crossIsV ? curDu : curDv, alongWeight);
            }
        }

        // Pure zero-bias Levenberg-Marquardt step damping (prevents nullspace drift without biasing G0/G1)
        for (int dof = 0; dof < nDof; ++dof) {
            hTrips.emplace_back(dof, dof, lmStepDamp);
        }

        Eigen::SparseMatrix<double> H(nDof, nDof);
        H.setFromTriplets(hTrips.begin(), hTrips.end());
        H.makeCompressed();

        Eigen::SparseLU<Eigen::SparseMatrix<double>> solver;
        solver.analyzePattern(H);
        solver.factorize(H);
        if (solver.info() != Eigen::Success) {
            res.errorMessage = "SparseLU factorization failed in OcctCadBoundaryMatcher.";
            return res;
        }
        const Eigen::VectorXd delta = solver.solve(rhs);
        if (solver.info() != Eigen::Success || !delta.allFinite()) {
            res.errorMessage = "SparseLU solve failed in OcctCadBoundaryMatcher.";
            return res;
        }

        double maxStep = 0.0;
        for (int i = 0; i < nFree; ++i) {
            const Eigen::Vector3d d(delta(3 * i + 0), delta(3 * i + 1), delta(3 * i + 2));
            workCage.vertices()[static_cast<size_t>(freeVerts[static_cast<size_t>(i)])] += d;
            maxStep = std::max(maxStep, d.norm());
        }
        if (maxStep < 1e-5) break;
    }

    double sumG0 = 0.0, sumG1 = 0.0;
    int countG0 = 0, countG1 = 0;
    for (const auto& smp : samples) {
        Eigen::Vector3d curP, curDu, curDv;
        evalStencil(smp.stencil, workCage.vertices(), curP, curDu, curDv);
        Eigen::Vector3d qCad, tCad, nCad;
        bool hasT = false, hasN = false;
        if (!projectPointOnEdgeOrFace(curP, edgeCurve, eFirst, eLast, faceSurf, targetFace,
                                      opts.flipTangent, qCad, tCad, hasT, nCad, hasN)) {
            continue;
        }
        const double g0 = (curP - qCad).norm();
        res.maxG0ErrorMm = std::max(res.maxG0ErrorMm, g0);
        sumG0 += g0;
        countG0++;

        if (wantG1 && hasN) {
            const Eigen::Vector3d nSubD = curDu.cross(curDv);
            const double len = nSubD.norm();
            if (len > 1e-12) {
                const double dot = std::clamp(std::abs((nSubD / len).dot(nCad)), 0.0, 1.0);
                const double angDeg = std::acos(dot) * kRadToDeg;
                res.maxG1AngleDeg = std::max(res.maxG1AngleDeg, angDeg);
                sumG1 += angDeg;
                countG1++;
            }
        }
    }

    res.meanG0ErrorMm = (countG0 > 0) ? (sumG0 / static_cast<double>(countG0)) : 0.0;
    res.meanG1AngleDeg = (countG1 > 0) ? (sumG1 / static_cast<double>(countG1)) : 0.0;
    res.meetsG0Tol = (countG0 > 0) && (res.maxG0ErrorMm <= opts.g0TolMm);
    res.meetsG1Tol = (!wantG1) || ((countG1 > 0) && (res.maxG1AngleDeg <= opts.g1TolDeg));
    res.matchedCage = std::move(workCage);
    res.ok = (countG0 > 0) && res.meetsG0Tol && res.meetsG1Tol;
    if (!res.ok) {
        res.diagnosticCode = "WARN_CAD_MATCH_GAP";
        res.errorMessage = "CAD boundary match exceeded G0/G1 tolerance.";
    }
    return res;
}

} // namespace TubeCAD::SurfaceBRep
