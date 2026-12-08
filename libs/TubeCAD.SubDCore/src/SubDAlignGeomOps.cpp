// libs/TubeCAD.SubDCore/src/SubDAlignGeomOps.cpp
// Layer 1 pure C++17 + Eigen3 geometric alignment operators (SF-10):
// Collinear, Parallel, Perpendicular & Equal Length via sparse least-squares with Pin protection.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, NO C++ EXCEPTIONS.

#include <TubeCAD/SubDCore/SubDAlignGeomOps.h>

#include <Eigen/Eigenvalues>
#include <Eigen/Geometry>
#include <Eigen/IterativeLinearSolvers>
#include <Eigen/SparseCore>
#if !defined(__EMSCRIPTEN__)
#include <Eigen/SparseLU>
#endif

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRadToDeg = 180.0 / kPi;
constexpr double kMinEdgeLenMm = 1e-6;

bool validVertex(int vi, size_t nVerts) noexcept { return vi >= 0 && static_cast<size_t>(vi) < nVerts; }

bool solveNormalSystem(const Eigen::SparseMatrix<double>& A, const Eigen::VectorXd& b, Eigen::VectorXd& xOut, bool forceCg = false)
{
    const Eigen::SparseMatrix<double> AtA = A.transpose() * A;
    const Eigen::VectorXd Atb = A.transpose() * b;
#if !defined(__EMSCRIPTEN__)
    if (!forceCg) {
        Eigen::SparseLU<Eigen::SparseMatrix<double>> lu;
        lu.compute(AtA);
        if (lu.info() != Eigen::Success) return false;
        xOut = lu.solve(Atb);
        return (lu.info() == Eigen::Success) && xOut.allFinite();
    }
#else
    (void)forceCg;
#endif
    Eigen::ConjugateGradient<Eigen::SparseMatrix<double>, Eigen::Lower | Eigen::Upper, Eigen::DiagonalPreconditioner<double>> cg;
    cg.setMaxIterations(1200);
    cg.setTolerance(1e-12);
    cg.compute(AtA);
    if (cg.info() != Eigen::Success) return false;
    xOut = cg.solve(Atb);
    return xOut.allFinite();
}

void buildOrthoBasis(const Eigen::Vector3d& u, Eigen::Vector3d& n1, Eigen::Vector3d& n2) noexcept
{
    const Eigen::Vector3d ref = (std::abs(u.x()) < 0.85) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
    n1 = (ref - ref.dot(u) * u).normalized();
    n2 = u.cross(n1).normalized();
}

void addLinearDotEq(std::vector<Eigen::Triplet<double>>& triplets, std::vector<double>& rhsVals, int& row,
                    double weight, int idxA, int idxB, const Eigen::Vector3d& coeff,
                    const Eigen::Vector3d& fixedA, const Eigen::Vector3d& fixedB, double targetDot)
{
    double rhs = targetDot;
    if (idxB >= 0) { for (int c = 0; c < 3; ++c) triplets.emplace_back(row, 3 * idxB + c, weight * coeff[c]); }
    else rhs -= coeff.dot(fixedB);
    if (idxA >= 0) { for (int c = 0; c < 3; ++c) triplets.emplace_back(row, 3 * idxA + c, -weight * coeff[c]); }
    else rhs += coeff.dot(fixedA);
    rhsVals.push_back(weight * rhs);
    row++;
}

int countMoved(const std::vector<Eigen::Vector3d>& a, const std::vector<Eigen::Vector3d>& b) noexcept
{
    int moved = 0;
    for (size_t i = 0; i < a.size(); ++i) if ((b[i] - a[i]).norm() > 1e-9) moved++;
    return moved;
}

bool validateAndCollectEdgeVerts(const SubDCage& cage, const std::vector<EdgePair>& edges, bool respectPinned,
                                 const std::unordered_set<int>* extraFixedVerts, std::unordered_map<int, int>& freeMap,
                                 std::vector<int>& freeVerts, double& outSumLen, double& outFirstLen)
{
    const size_t nV = cage.vertexCount();
    const auto& V = cage.vertices();
    outSumLen = 0.0;
    outFirstLen = 0.0;
    for (size_t i = 0; i < edges.size(); ++i) {
        const auto& ep = edges[i];
        if (!validVertex(ep.first, nV) || !validVertex(ep.second, nV)) return false;
        const double len = (V[static_cast<size_t>(ep.second)] - V[static_cast<size_t>(ep.first)]).norm();
        if (!std::isfinite(len) || len < kMinEdgeLenMm) return false;
        if (i == 0ULL) outFirstLen = len;
        outSumLen += len;
        for (int vi : {ep.first, ep.second}) {
            if (respectPinned && cage.isVertexPinned(vi)) continue;
            if (extraFixedVerts != nullptr && extraFixedVerts->count(vi) > 0ULL) continue;
            if (freeMap.find(vi) == freeMap.end()) {
                freeMap[vi] = static_cast<int>(freeVerts.size());
                freeVerts.push_back(vi);
            }
        }
    }
    return true;
}

bool applyAlignSymmetry(const SubDCage& cage, const std::vector<Eigen::Vector3d>& origV,
                        const SymmetryPlaneSpec& spec, bool respectPinned, double tolMm,
                        std::vector<Eigen::Vector3d>& work)
{
    if (!spec.origin.allFinite() || !spec.normal.allFinite() || spec.normal.norm() <= 1e-9) return false;
    const size_t nV = origV.size();
    const double symTol = std::max(spec.weldToleranceMm, 1e-2);
    std::vector<int> partner(nV, -1);
    std::vector<uint8_t> isCenter(nV, 0);
    for (size_t i = 0; i < nV; ++i) {
        if (partner[i] >= 0 || isCenter[i]) continue;
        const double sd = std::abs(SubDSymmetryOps::signedDistanceToPlane(origV[i], spec));
        if (sd <= 1e-3) { isCenter[i] = 1; continue; }
        const Eigen::Vector3d refP = SubDSymmetryOps::reflectPoint(origV[i], spec);
        int bestJ = -1;
        double bestD = std::min(symTol, 1.99 * sd);
        for (size_t j = i + 1ULL; j < nV; ++j) {
            if (partner[j] >= 0 || isCenter[j]) continue;
            const double d = (origV[j] - refP).norm();
            if (d < bestD) { bestD = d; bestJ = static_cast<int>(j); }
        }
        if (bestJ >= 0) { partner[i] = bestJ; partner[static_cast<size_t>(bestJ)] = static_cast<int>(i); }
        else if (sd <= symTol) { isCenter[i] = 1; }
    }
    for (size_t i = 0; i < nV; ++i) {
        const bool movedI = (work[i] - origV[i]).norm() > 1e-9;
        if (isCenter[i]) {
            if (movedI) {
                const double sdNow = std::abs(SubDSymmetryOps::signedDistanceToPlane(work[i], spec));
                if (sdNow > tolMm) work[i] = SubDSymmetryOps::projectOntoPlane(work[i], spec);
            }
            continue;
        }
        const int j = partner[i];
        if (j < 0 || static_cast<size_t>(j) < i) continue;
        const bool movedJ = (work[static_cast<size_t>(j)] - origV[static_cast<size_t>(j)]).norm() > 1e-9;
        if (!movedI && !movedJ) continue;
        if (movedI && !movedJ) {
            if (respectPinned && cage.isVertexPinned(j)) return false;
            work[static_cast<size_t>(j)] = SubDSymmetryOps::reflectPoint(work[i], spec);
        } else if (!movedI && movedJ) {
            if (respectPinned && cage.isVertexPinned(static_cast<int>(i))) return false;
            work[i] = SubDSymmetryOps::reflectPoint(work[static_cast<size_t>(j)], spec);
        } else {
            const Eigen::Vector3d refI = SubDSymmetryOps::reflectPoint(work[i], spec);
            if ((refI - work[static_cast<size_t>(j)]).norm() > std::max(tolMm, 1e-3)) return false;
        }
    }
    return true;
}

AlignGeomResult alignDirectionLinear(SubDCage& cage, EdgePair refEdge, const std::vector<EdgePair>& targetEdges,
                                     bool perpendicular, const AlignGeomOptions& opts)
{
    AlignGeomResult res;
    const size_t nV = cage.vertexCount();
    const auto& V = cage.vertices();
    if (!validVertex(refEdge.first, nV) || !validVertex(refEdge.second, nV) || targetEdges.empty()) {
        res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE";
        res.errorMessage = "Invalid reference edge or empty targetEdges.";
        return res;
    }
    const Eigen::Vector3d refVec = V[static_cast<size_t>(refEdge.second)] - V[static_cast<size_t>(refEdge.first)];
    const double refLen = refVec.norm();
    if (!refVec.allFinite() || refLen < kMinEdgeLenMm) {
        res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE";
        res.errorMessage = "Reference edge length < 1e-6 mm.";
        return res;
    }
    const Eigen::Vector3d uRef = refVec / refLen;
    Eigen::Vector3d n1, n2;
    buildOrthoBasis(uRef, n1, n2);

    std::unordered_map<int, int> freeMap;
    std::vector<int> freeVerts;
    double sumL = 0.0, firstL = 0.0;
    // Anchor reference edge endpoints so target edges sharing a vertex with refEdge never rotate refEdge
    const std::unordered_set<int> refFixed = {refEdge.first, refEdge.second};
    if (!validateAndCollectEdgeVerts(cage, targetEdges, opts.respectPinned, &refFixed, freeMap, freeVerts, sumL, firstL)) {
        res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE";
        res.errorMessage = "Target edge invalid or length < 1e-6 mm.";
        return res;
    }

    std::vector<Eigen::Vector3d> work = V;
    if (!freeVerts.empty()) {
        const int nDof = static_cast<int>(freeVerts.size()) * 3;
        std::vector<Eigen::Triplet<double>> trips;
        std::vector<double> rhsVals;
        int row = 0;
        constexpr double wStrict = 500.0, wSoft = 1.0, wAnc = 1e-2;

        for (const auto& ep : targetEdges) {
            const int idxA = freeMap.count(ep.first) ? freeMap[ep.first] : -1;
            const int idxB = freeMap.count(ep.second) ? freeMap[ep.second] : -1;
            const auto& pA = V[static_cast<size_t>(ep.first)];
            const auto& pB = V[static_cast<size_t>(ep.second)];
            const Eigen::Vector3d e0 = pB - pA;
            const double len0 = e0.norm();
            if (!perpendicular) {
                const double targetProj = ((e0.dot(uRef) >= 0.0) ? 1.0 : -1.0) * len0;
                addLinearDotEq(trips, rhsVals, row, wStrict, idxA, idxB, n1, pA, pB, 0.0);
                addLinearDotEq(trips, rhsVals, row, wStrict, idxA, idxB, n2, pA, pB, 0.0);
                addLinearDotEq(trips, rhsVals, row, wSoft, idxA, idxB, uRef, pA, pB, targetProj);
            } else {
                const Eigen::Vector3d ePerp = e0 - e0.dot(uRef) * uRef;
                const Eigen::Vector3d tgt = (ePerp.norm() > 1e-8) ? Eigen::Vector3d(ePerp.normalized() * len0)
                                                                  : Eigen::Vector3d(n1 * len0);
                addLinearDotEq(trips, rhsVals, row, wStrict, idxA, idxB, uRef, pA, pB, 0.0);
                addLinearDotEq(trips, rhsVals, row, wSoft, idxA, idxB, n1, pA, pB, tgt.dot(n1));
                addLinearDotEq(trips, rhsVals, row, wSoft, idxA, idxB, n2, pA, pB, tgt.dot(n2));
            }
        }
        for (size_t k = 0; k < freeVerts.size(); ++k) {
            const auto& p0 = V[static_cast<size_t>(freeVerts[k])];
            for (int c = 0; c < 3; ++c) {
                trips.emplace_back(row, static_cast<int>(3 * k + c), wAnc);
                rhsVals.push_back(wAnc * p0[c]);
                row++;
            }
        }

        Eigen::SparseMatrix<double> A(row, nDof);
        A.setFromTriplets(trips.begin(), trips.end());
        Eigen::VectorXd b = Eigen::Map<const Eigen::VectorXd>(rhsVals.data(), row);
        Eigen::VectorXd x;
        if (!solveNormalSystem(A, b, x, opts.useIterativeCgSolver)) {
            res.diagnosticCode = "ERR_ALIGN_OVERCONSTRAINED";
            return res;
        }
        for (size_t k = 0; k < freeVerts.size(); ++k) {
            work[static_cast<size_t>(freeVerts[k])] = {x[3 * k + 0], x[3 * k + 1], x[3 * k + 2]};
        }
    }

    if (opts.useSymmetryPlane &&
        !applyAlignSymmetry(cage, V, opts.symmetryPlane, opts.respectPinned, opts.distTolMm, work)) {
        res.diagnosticCode = "ERR_ALIGN_OVERCONSTRAINED";
        res.errorMessage = "Alignment conflicts with active SymmetryPlaneSpec.";
        return res;
    }

    const Eigen::Vector3d finalRefVec = work[static_cast<size_t>(refEdge.second)] - work[static_cast<size_t>(refEdge.first)];
    const double finalRefLen = finalRefVec.norm();
    if (finalRefLen < kMinEdgeLenMm) { res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE"; return res; }
    const Eigen::Vector3d uRefFinal = finalRefVec / finalRefLen;

    double maxAngErr = 0.0;
    for (const auto& ep : targetEdges) {
        const Eigen::Vector3d e = work[static_cast<size_t>(ep.second)] - work[static_cast<size_t>(ep.first)];
        const double len = e.norm();
        if (len < kMinEdgeLenMm) { res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE"; return res; }
        if (!perpendicular) {
            maxAngErr = std::max(maxAngErr, std::acos(std::clamp(std::abs((e / len).dot(uRefFinal)), 0.0, 1.0)) * kRadToDeg);
        } else {
            maxAngErr = std::max(maxAngErr, std::abs(std::acos(std::clamp((e / len).dot(uRefFinal), -1.0, 1.0)) * kRadToDeg - 90.0));
        }
    }
    if (maxAngErr > opts.angleTolDeg) {
        res.diagnosticCode = "ERR_ALIGN_OVERCONSTRAINED"; res.maxAngleErrorDeg = maxAngErr; return res;
    }
    res.movedVertexCount = countMoved(V, work); res.maxAngleErrorDeg = maxAngErr; res.iterations = 1; res.ok = true;
    cage.vertices() = std::move(work);
    return res;
}

} // namespace

AlignGeomResult SubDAlignGeomOps::alignCollinear(SubDCage& cage, const std::vector<int>& vertices, const AlignCollinearOptions& opts)
{
    AlignGeomResult res;
    const size_t nV = cage.vertexCount();
    std::vector<int> uniqueVerts;
    std::unordered_set<int> seen;
    for (int vi : vertices) {
        if (!validVertex(vi, nV)) { res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE"; return res; }
        if (seen.insert(vi).second) uniqueVerts.push_back(vi);
    }
    if (uniqueVerts.size() < 2ULL) { res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE"; return res; }

    const auto& V = cage.vertices();
    std::vector<int> pinned;
    if (opts.respectPinned) {
        for (int vi : uniqueVerts) if (cage.isVertexPinned(vi)) pinned.push_back(vi);
    }

    Eigen::Vector3d origin = Eigen::Vector3d::Zero(), dir = Eigen::Vector3d::Zero();
    auto fitPcaDir = [&](const Eigen::Vector3d& anchor) -> bool {
        Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
        for (int vi : uniqueVerts) {
            const Eigen::Vector3d d = V[static_cast<size_t>(vi)] - anchor;
            cov += d * d.transpose();
        }
        Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> eig(cov);
        if (eig.info() != Eigen::Success || eig.eigenvalues()[2] < 1e-12) return false;
        dir = eig.eigenvectors().col(2).normalized();
        return true;
    };

    if (pinned.size() >= 2ULL) {
        origin = V[static_cast<size_t>(pinned.front())];
        const Eigen::Vector3d span = V[static_cast<size_t>(pinned.back())] - origin;
        if (span.norm() < kMinEdgeLenMm) { res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE"; return res; }
        dir = span.normalized();
    } else if (pinned.size() == 1ULL) {
        origin = V[static_cast<size_t>(pinned[0])];
        if (!fitPcaDir(origin)) { res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE"; return res; }
    } else if (opts.useEndpointsLine) {
        origin = V[static_cast<size_t>(uniqueVerts.front())];
        const Eigen::Vector3d span = V[static_cast<size_t>(uniqueVerts.back())] - origin;
        if (span.norm() < kMinEdgeLenMm) { res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE"; return res; }
        dir = span.normalized();
    } else {
        for (int vi : uniqueVerts) origin += V[static_cast<size_t>(vi)];
        origin /= static_cast<double>(uniqueVerts.size());
        if (!fitPcaDir(origin)) { res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE"; return res; }
    }

    std::vector<Eigen::Vector3d> work = V;
    std::vector<double> tParams(uniqueVerts.size(), 0.0);
    for (size_t k = 0; k < uniqueVerts.size(); ++k) tParams[k] = (V[static_cast<size_t>(uniqueVerts[k])] - origin).dot(dir);

    if (opts.uniformSpacing && uniqueVerts.size() >= 3ULL) {
        std::vector<size_t> order(uniqueVerts.size());
        for (size_t k = 0; k < order.size(); ++k) order[k] = k;
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return tParams[a] < tParams[b]; });
        const double tMin = tParams[order.front()], tMax = tParams[order.back()];
        const size_t last = order.size() - 1ULL;
        for (size_t rank = 0; rank <= last; ++rank) {
            const int vi = uniqueVerts[order[rank]];
            if (opts.respectPinned && cage.isVertexPinned(vi)) continue;
            work[static_cast<size_t>(vi)] = origin + (tMin + (tMax - tMin) * (static_cast<double>(rank) / static_cast<double>(last))) * dir;
        }
    } else {
        for (size_t k = 0; k < uniqueVerts.size(); ++k) {
            const int vi = uniqueVerts[k];
            if (opts.respectPinned && cage.isVertexPinned(vi)) continue;
            work[static_cast<size_t>(vi)] = origin + tParams[k] * dir;
        }
    }

    if (opts.useSymmetryPlane &&
        !applyAlignSymmetry(cage, V, opts.symmetryPlane, opts.respectPinned, 1e-6, work)) {
        res.diagnosticCode = "ERR_ALIGN_OVERCONSTRAINED";
        res.errorMessage = "Collinear alignment conflicts with active SymmetryPlaneSpec.";
        return res;
    }

    double maxRes = 0.0;
    for (int vi : uniqueVerts) {
        const Eigen::Vector3d d = work[static_cast<size_t>(vi)] - origin;
        maxRes = std::max(maxRes, (d - d.dot(dir) * dir).norm());
    }
    if (maxRes > 1e-6) {
        res.diagnosticCode = "ERR_ALIGN_OVERCONSTRAINED";
        res.maxResidualMm = maxRes;
        res.errorMessage = "Collinear alignment overconstrained by pinned vertices or symmetry plane.";
        return res;
    }
    res.movedVertexCount = countMoved(V, work);
    res.maxResidualMm = maxRes;
    res.iterations = 1;
    res.ok = true;
    cage.vertices() = std::move(work);
    return res;
}

AlignGeomResult SubDAlignGeomOps::alignParallel(SubDCage& cage, EdgePair refEdge, const std::vector<EdgePair>& targetEdges, const AlignGeomOptions& opts)
{ return alignDirectionLinear(cage, refEdge, targetEdges, false, opts); }

AlignGeomResult SubDAlignGeomOps::alignPerpendicular(SubDCage& cage, EdgePair refEdge, const std::vector<EdgePair>& targetEdges, const AlignGeomOptions& opts)
{ return alignDirectionLinear(cage, refEdge, targetEdges, true, opts); }

AlignGeomResult SubDAlignGeomOps::alignEqualLength(SubDCage& cage, const std::vector<EdgePair>& edges, EqualLengthMode mode,
                                                   double explicitLengthMm, const AlignGeomOptions& opts)
{
    AlignGeomResult res;
    if (edges.empty() ||
        (mode == EqualLengthMode::TargetMm && (!std::isfinite(explicitLengthMm) || explicitLengthMm < kMinEdgeLenMm))) {
        res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE";
        return res;
    }

    std::unordered_map<int, int> freeMap;
    std::vector<int> freeVerts;
    double sumLen = 0.0, firstLen = 0.0;
    if (!validateAndCollectEdgeVerts(cage, edges, opts.respectPinned, nullptr, freeMap, freeVerts, sumLen, firstLen)) {
        res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE";
        return res;
    }

    const double targetLen = (mode == EqualLengthMode::TargetMm)
        ? explicitLengthMm
        : (mode == EqualLengthMode::ReferenceFirst ? firstLen : (sumLen / static_cast<double>(edges.size())));

    const auto& V = cage.vertices();
    std::vector<Eigen::Vector3d> work = V;
    auto evalEdgeErrs = [&](const std::vector<Eigen::Vector3d>& pts, double& outSumSq) -> double {
        double m = 0.0;
        outSumSq = 0.0;
        for (const auto& ep : edges) {
            const double r = (pts[static_cast<size_t>(ep.second)] - pts[static_cast<size_t>(ep.first)]).norm() - targetLen;
            m = std::max(m, std::abs(r));
            outSumSq += r * r;
        }
        return m;
    };

    double curSumSq = 0.0;
    double maxRes = evalEdgeErrs(work, curSumSq);
    int itersRun = 0;
    if (!freeVerts.empty() && maxRes > 1e-8) {
        const int nDof = static_cast<int>(freeVerts.size()) * 3;
        const int maxIter = std::clamp(opts.maxIterations, 1, 50);
        constexpr double wLen = 100.0, wAnc = 1e-3;
        double damping = 1e-3;

        for (int iter = 0; iter < maxIter; ++iter) {
            itersRun = iter + 1;
            std::vector<Eigen::Triplet<double>> trips;
            std::vector<double> rhsVals;
            int row = 0;
            for (const auto& ep : edges) {
                const Eigen::Vector3d d = work[static_cast<size_t>(ep.second)] - work[static_cast<size_t>(ep.first)];
                const double len = d.norm();
                if (len < 1e-9) { res.diagnosticCode = "ERR_ALIGN_DEGENERATE_EDGE"; return res; }
                const Eigen::Vector3d u = d / len;
                const int idxA = freeMap.count(ep.first) ? freeMap[ep.first] : -1;
                const int idxB = freeMap.count(ep.second) ? freeMap[ep.second] : -1;
                if (idxB >= 0) for (int c = 0; c < 3; ++c) trips.emplace_back(row, 3 * idxB + c, wLen * u[c]);
                if (idxA >= 0) for (int c = 0; c < 3; ++c) trips.emplace_back(row, 3 * idxA + c, -wLen * u[c]);
                rhsVals.push_back(wLen * (targetLen - len));
                row++;
            }
            for (size_t k = 0; k < freeVerts.size(); ++k) {
                const Eigen::Vector3d drift = V[static_cast<size_t>(freeVerts[k])] - work[static_cast<size_t>(freeVerts[k])];
                for (int c = 0; c < 3; ++c) {
                    trips.emplace_back(row, static_cast<int>(3 * k + c), damping);
                    rhsVals.push_back(0.0);
                    row++;
                    trips.emplace_back(row, static_cast<int>(3 * k + c), wAnc);
                    rhsVals.push_back(wAnc * drift[c]);
                    row++;
                }
            }

            Eigen::SparseMatrix<double> A(row, nDof);
            A.setFromTriplets(trips.begin(), trips.end());
            Eigen::VectorXd b = Eigen::Map<const Eigen::VectorXd>(rhsVals.data(), row);
            Eigen::VectorXd dx;
            if (!solveNormalSystem(A, b, dx, opts.useIterativeCgSolver)) break;

            double step = 1.0;
            bool accepted = false;
            for (int ls = 0; ls < 5; ++ls) {
                std::vector<Eigen::Vector3d> cand = work;
                for (size_t k = 0; k < freeVerts.size(); ++k) {
                    Eigen::Vector3d dp(dx[3 * k + 0], dx[3 * k + 1], dx[3 * k + 2]);
                    dp *= step;
                    const double cap = std::max(1.0, 0.5 * targetLen);
                    if (dp.norm() > cap) dp *= (cap / dp.norm());
                    cand[static_cast<size_t>(freeVerts[k])] += dp;
                }
                double cSumSq = 0.0;
                const double cRes = evalEdgeErrs(cand, cSumSq);
                if (cSumSq <= curSumSq + 1e-12 || cRes < maxRes) {
                    work.swap(cand);
                    curSumSq = cSumSq;
                    maxRes = cRes;
                    damping = std::max(1e-5, damping * 0.5);
                    accepted = true;
                    break;
                }
                step *= 0.5;
            }
            if (!accepted) damping = std::min(10.0, damping * 4.0);
            if (maxRes <= 1e-7) break;
        }
    }

    if (opts.useSymmetryPlane) {
        if (!applyAlignSymmetry(cage, V, opts.symmetryPlane, opts.respectPinned, opts.distTolMm, work)) {
            res.diagnosticCode = "ERR_ALIGN_OVERCONSTRAINED";
            res.errorMessage = "EqualLength conflicts with active SymmetryPlaneSpec.";
            return res;
        }
        maxRes = evalEdgeErrs(work, curSumSq);
    }

    if (maxRes > opts.distTolMm) {
        res.diagnosticCode = "ERR_ALIGN_OVERCONSTRAINED";
        res.maxResidualMm = maxRes;
        res.iterations = itersRun;
        return res;
    }
    res.movedVertexCount = countMoved(V, work);
    res.maxResidualMm = maxRes;
    res.iterations = itersRun;
    res.ok = true;
    cage.vertices() = std::move(work);
    return res;
}

} // namespace TubeCAD::SubDCore
