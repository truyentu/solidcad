// libs/TubeCAD.SubDCore/src/SubDDimensionSolver.cpp
// Layer 1 pure C++17 + Eigen3 Dimension-Driven Sub-D parametric solver (SF-31):
// Gauss-Newton + Harmonic Laplacian fairing with Pin & SymmetryPlaneSpec preservation.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, NO C++ EXCEPTIONS.

#include <TubeCAD/SubDCore/SubDDimensionSolver.h>

#include <Eigen/Geometry>
#include <Eigen/IterativeLinearSolvers>
#include <Eigen/SparseCore>
#if !defined(__EMSCRIPTEN__)
#include <Eigen/SparseLU>
#endif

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
constexpr double kDegToRad = kPi / 180.0;
constexpr double kRadToDeg = 180.0 / kPi;

bool validIdx(int vi, size_t nV) noexcept { return vi >= 0 && static_cast<size_t>(vi) < nV; }

bool solveDampedNormalEq(const Eigen::SparseMatrix<double>& J,
                         const Eigen::VectorXd& rhs,
                         double lambda,
                         Eigen::VectorXd& dxOut,
                         bool forceCg = false)
{
    const int nDof = static_cast<int>(J.cols());
    Eigen::SparseMatrix<double> H = J.transpose() * J;
    for (int i = 0; i < nDof; ++i) H.coeffRef(i, i) += lambda;
    const Eigen::VectorXd g = J.transpose() * rhs;

#if !defined(__EMSCRIPTEN__)
    if (!forceCg) {
        Eigen::SparseLU<Eigen::SparseMatrix<double>> lu;
        lu.compute(H);
        if (lu.info() != Eigen::Success) return false;
        dxOut = lu.solve(g);
        return (lu.info() == Eigen::Success) && dxOut.allFinite();
    }
#else
    (void)forceCg;
#endif
    Eigen::ConjugateGradient<Eigen::SparseMatrix<double>, Eigen::Lower | Eigen::Upper,
                             Eigen::DiagonalPreconditioner<double>> cg;
    cg.setMaxIterations(1200);
    cg.setTolerance(1e-12);
    cg.compute(H);
    if (cg.info() != Eigen::Success) return false;
    dxOut = cg.solve(g);
    return dxOut.allFinite();
}

struct EvalResiduals {
    double maxDistMm = 0.0;
    double maxAngleDeg = 0.0;
    double weightedEnergy = 0.0;
    std::vector<int> violatedIds;
};

EvalResiduals evaluateConstraints(const std::vector<Eigen::Vector3d>& V,
                                  const std::vector<SubDDimensionConstraint>& cons,
                                  double distTolMm,
                                  double angleTolDeg)
{
    EvalResiduals er;
    for (const auto& c : cons) {
        const double w = std::sqrt(std::max(c.weight, 1e-3));
        bool violated = false;
        if (c.kind == SubDDimConstraintKind::VertexDistanceMm ||
            c.kind == SubDDimConstraintKind::EdgeLengthMm) {
            const double d = (V[static_cast<size_t>(c.vB)] - V[static_cast<size_t>(c.vA)]).norm();
            const double r = std::abs(d - c.targetValue);
            er.maxDistMm = std::max(er.maxDistMm, r);
            er.weightedEnergy += (w * r) * (w * r);
            if (r > distTolMm) violated = true;
        } else if (c.kind == SubDDimConstraintKind::PlaneOffsetMm) {
            const Eigen::Vector3d nHat = c.planeNormal.normalized();
            for (int vi : c.vertexIndices) {
                const double s = (V[static_cast<size_t>(vi)] - c.planeOrigin).dot(nHat);
                const double r = std::abs(s - c.targetValue);
                er.maxDistMm = std::max(er.maxDistMm, r);
                er.weightedEnergy += (w * r) * (w * r);
                if (r > distTolMm) violated = true;
            }
        } else if (c.kind == SubDDimConstraintKind::EdgeAngleDeg) {
            const Eigen::Vector3d e1 = V[static_cast<size_t>(c.vB)] - V[static_cast<size_t>(c.vA)];
            const Eigen::Vector3d e2 = V[static_cast<size_t>(c.vD)] - V[static_cast<size_t>(c.vC)];
            const double l1 = e1.norm(), l2 = e2.norm();
            if (l1 <= 1e-9 || l2 <= 1e-9) {
                er.maxAngleDeg = 180.0;
                er.weightedEnergy += 1e6;
                violated = true;
            } else {
                const double cosA = std::clamp((e1 / l1).dot(e2 / l2), -1.0, 1.0);
                const double angDeg = std::acos(cosA) * kRadToDeg;
                const double rDeg = std::abs(angDeg - c.targetValue);
                const double rCos = cosA - std::cos(c.targetValue * kDegToRad);
                er.maxAngleDeg = std::max(er.maxAngleDeg, rDeg);
                er.weightedEnergy += (w * 20.0 * rCos) * (w * 20.0 * rCos);
                if (rDeg > angleTolDeg) violated = true;
            }
        }
        if (violated) er.violatedIds.push_back(c.id);
    }
    return er;
}

bool detectDirectConflicts(const std::vector<SubDDimensionConstraint>& cons,
                           double distTolMm,
                           std::vector<int>& outConflictIds)
{
    outConflictIds.clear();
    std::unordered_map<uint64_t, std::pair<int, double>> pairTargets;
    std::unordered_set<int> conflictSet;

    for (const auto& c : cons) {
        if (c.kind == SubDDimConstraintKind::VertexDistanceMm ||
            c.kind == SubDDimConstraintKind::EdgeLengthMm) {
            const uint64_t key = SubDCage::makeEdgeKey(c.vA, c.vB);
            const auto it = pairTargets.find(key);
            if (it != pairTargets.end()) {
                if (std::abs(it->second.second - c.targetValue) > distTolMm) {
                    conflictSet.insert(it->second.first);
                    conflictSet.insert(c.id);
                }
            } else {
                pairTargets[key] = {c.id, c.targetValue};
            }
        }
    }
    for (int id : conflictSet) outConflictIds.push_back(id);
    std::sort(outConflictIds.begin(), outConflictIds.end());
    return !outConflictIds.empty();
}

void addVecRow(std::vector<Eigen::Triplet<double>>& trips,
               std::vector<double>& rhs,
               int& row,
               const std::vector<int>& freeMap,
               int vertIdx,
               const Eigen::Vector3d& grad,
               double weight,
               double residualNeg)
{
    const int fi = freeMap[static_cast<size_t>(vertIdx)];
    if (fi >= 0) {
        for (int c = 0; c < 3; ++c) {
            const double val = weight * grad[c];
            if (std::abs(val) > 1e-15) trips.emplace_back(row, 3 * fi + c, val);
        }
    }
    rhs.push_back(weight * residualNeg);
    row++;
}

} // namespace

SubDDimensionSolveResult SubDDimensionSolver::solve(const SubDCage& inputCage,
                                                    const std::vector<SubDDimensionConstraint>& constraints,
                                                    const SubDDimensionSolveOptions& opts)
{
    SubDDimensionSolveResult res;
    res.solvedCage = inputCage; // Never mutate or lose original cage on error

    CageTopologyStats stats{};
    if (!inputCage.validate(stats, &res.errorMessage)) {
        res.diagnosticCode = "ERR_SUBD_DIM_INVALID";
        return res;
    }
    if (constraints.empty()) {
        res.ok = true;
        return res;
    }

    const size_t nV = inputCage.vertexCount();
    for (const auto& c : constraints) {
        if (!std::isfinite(c.targetValue) || !std::isfinite(c.weight) || c.weight <= 0.0) {
            res.diagnosticCode = "ERR_SUBD_DIM_INVALID";
            res.errorMessage = "Constraint " + std::to_string(c.id) + " has non-finite targetValue or weight.";
            return res;
        }
        if (c.kind == SubDDimConstraintKind::VertexDistanceMm ||
            c.kind == SubDDimConstraintKind::EdgeLengthMm) {
            if (!validIdx(c.vA, nV) || !validIdx(c.vB, nV) || c.vA == c.vB || c.targetValue <= 1e-6) {
                res.diagnosticCode = "ERR_SUBD_DIM_INVALID";
                res.errorMessage = "Distance/EdgeLength constraint " + std::to_string(c.id) + " has invalid vertices or target <= 0.";
                return res;
            }
        } else if (c.kind == SubDDimConstraintKind::PlaneOffsetMm) {
            if (c.vertexIndices.empty() || !c.planeOrigin.allFinite() || !c.planeNormal.allFinite() ||
                c.planeNormal.norm() <= 1e-9) {
                res.diagnosticCode = "ERR_SUBD_DIM_INVALID";
                res.errorMessage = "PlaneOffset constraint " + std::to_string(c.id) + " has empty vertices or invalid plane.";
                return res;
            }
            for (int vi : c.vertexIndices) {
                if (!validIdx(vi, nV)) {
                    res.diagnosticCode = "ERR_SUBD_DIM_INVALID";
                    res.errorMessage = "PlaneOffset constraint vertex out of range.";
                    return res;
                }
            }
        } else if (c.kind == SubDDimConstraintKind::EdgeAngleDeg) {
            if (!validIdx(c.vA, nV) || !validIdx(c.vB, nV) || !validIdx(c.vC, nV) || !validIdx(c.vD, nV) ||
                c.vA == c.vB || c.vC == c.vD || c.targetValue <= 1e-4 || c.targetValue >= 180.0 - 1e-4) {
                res.diagnosticCode = "ERR_SUBD_DIM_INVALID";
                res.errorMessage = "EdgeAngle constraint " + std::to_string(c.id) + " has invalid vertices or angle outside (0, 180).";
                return res;
            }
        }
    }

    if (opts.useSymmetryPlane &&
        (!opts.symmetryPlane.origin.allFinite() || !opts.symmetryPlane.normal.allFinite() ||
         opts.symmetryPlane.normal.norm() <= 1e-9)) {
        res.diagnosticCode = "ERR_SUBD_DIM_INVALID";
        res.errorMessage = "SymmetryPlaneSpec requires finite origin and non-zero normal.";
        return res;
    }

    if (detectDirectConflicts(constraints, opts.distTolMm, res.conflictingConstraintIds)) {
        res.diagnosticCode = "ERR_SUBD_DIM_OVERCONSTRAINED";
        res.errorMessage = "Conflicting dimension constraints detected on identical entity.";
        return res;
    }

    // Build free DOF map (excluding pinned vertices)
    std::vector<int> freeMap(nV, -1);
    std::vector<int> freeVerts;
    for (size_t i = 0; i < nV; ++i) {
        if (opts.respectPinned && inputCage.isVertexPinned(static_cast<int>(i))) continue;
        freeMap[i] = static_cast<int>(freeVerts.size());
        freeVerts.push_back(static_cast<int>(i));
    }

    const auto& V0 = inputCage.vertices();
    std::vector<Eigen::Vector3d> workV = V0;

    // Build 1-ring adjacency and initial differential Laplacian coordinates L0
    std::vector<std::vector<int>> adj(nV);
    for (const auto& f : inputCage.faces()) {
        const size_t fn = f.size();
        for (size_t k = 0; k < fn; ++k) {
            const int a = f[k], b = f[(k + 1ULL) % fn];
            adj[static_cast<size_t>(a)].push_back(b);
            adj[static_cast<size_t>(b)].push_back(a);
        }
    }
    std::vector<Eigen::Vector3d> L0(nV, Eigen::Vector3d::Zero());
    for (size_t i = 0; i < nV; ++i) {
        std::sort(adj[i].begin(), adj[i].end());
        adj[i].erase(std::unique(adj[i].begin(), adj[i].end()), adj[i].end());
        if (!adj[i].empty()) {
            Eigen::Vector3d mean = Eigen::Vector3d::Zero();
            for (int nb : adj[i]) mean += V0[static_cast<size_t>(nb)];
            L0[i] = V0[i] - mean / static_cast<double>(adj[i].size());
        }
    }

    // Identify symmetry centerline vertices & mirror pairs (match mirror pairs BEFORE wide weldTol centerline!)
    std::vector<int> symCenterVerts;
    std::vector<std::pair<int, int>> symMirrorPairs;
    Eigen::Vector3d symN = Eigen::Vector3d::UnitX();
    Eigen::Matrix3d reflectMat = Eigen::Matrix3d::Identity();
    if (opts.useSymmetryPlane) {
        symN = SubDSymmetryOps::unitNormal(opts.symmetryPlane);
        reflectMat = Eigen::Matrix3d::Identity() - 2.0 * (symN * symN.transpose());
        const double symTol = std::max(opts.symmetryPlane.weldToleranceMm, 1e-2);
        std::vector<uint8_t> matched(nV, 0);
        for (size_t i = 0; i < nV; ++i) {
            if (std::abs(SubDSymmetryOps::signedDistanceToPlane(V0[i], opts.symmetryPlane)) <= 1e-3) {
                symCenterVerts.push_back(static_cast<int>(i));
                matched[i] = 1;
            }
        }
        for (size_t i = 0; i < nV; ++i) {
            if (matched[i]) continue;
            const double absSd = std::abs(SubDSymmetryOps::signedDistanceToPlane(V0[i], opts.symmetryPlane));
            const Eigen::Vector3d refP = SubDSymmetryOps::reflectPoint(V0[i], opts.symmetryPlane);
            int bestJ = -1;
            double bestD = std::min(symTol, 1.99 * absSd);
            for (size_t j = i + 1ULL; j < nV; ++j) {
                if (matched[j]) continue;
                const double d = (V0[j] - refP).norm();
                if (d < bestD) { bestD = d; bestJ = static_cast<int>(j); }
            }
            if (bestJ >= 0) {
                symMirrorPairs.emplace_back(static_cast<int>(i), bestJ);
                matched[i] = 1;
                matched[static_cast<size_t>(bestJ)] = 1;
            } else if (absSd <= symTol) {
                symCenterVerts.push_back(static_cast<int>(i));
                matched[i] = 1;
            }
        }
    }

    auto measureSymError = [&](const std::vector<Eigen::Vector3d>& pts, double& outEnergy) -> double {
        outEnergy = 0.0;
        if (!opts.useSymmetryPlane) return 0.0;
        double maxE = 0.0;
        for (int vi : symCenterVerts) {
            const double sd = std::abs(SubDSymmetryOps::signedDistanceToPlane(pts[static_cast<size_t>(vi)], opts.symmetryPlane));
            maxE = std::max(maxE, sd);
            outEnergy += sd * sd;
        }
        for (const auto& pr : symMirrorPairs) {
            const Eigen::Vector3d refPi = SubDSymmetryOps::reflectPoint(pts[static_cast<size_t>(pr.first)], opts.symmetryPlane);
            const double d = (refPi - pts[static_cast<size_t>(pr.second)]).norm();
            maxE = std::max(maxE, d);
            outEnergy += d * d;
        }
        return maxE;
    };

    EvalResiduals curEval = evaluateConstraints(workV, constraints, opts.distTolMm, opts.angleTolDeg);
    double curSymEnergy = 0.0;
    double curSymErr = measureSymError(workV, curSymEnergy);
    const int nDof = static_cast<int>(freeVerts.size()) * 3;
    const int maxIters = std::clamp(opts.maxIterations, 1, 60);
    double lambda = std::max(opts.lmDamping, 1e-8);
    int itersRun = 0;

    if (nDof > 0 && (curEval.maxDistMm > opts.distTolMm * 0.05 || curEval.maxAngleDeg > opts.angleTolDeg * 0.05 ||
                     curSymErr > opts.distTolMm * 0.05)) {
        constexpr double wConstraintBase = 100.0;
        double maxConsW = wConstraintBase;
        for (const auto& c : constraints) maxConsW = std::max(maxConsW, wConstraintBase * std::sqrt(std::max(c.weight, 1e-3)));
        const double wSym = std::max(800.0, 2.0 * maxConsW);
        const double symMeritScale = (wSym / wConstraintBase) * (wSym / wConstraintBase);
        const double wLap = std::max(opts.wLaplacian, 0.0);
        const double wAnc = std::max(opts.wAnchor, 1e-6);

        for (int iter = 0; iter < maxIters; ++iter) {
            itersRun = iter + 1;
            std::vector<Eigen::Triplet<double>> trips;
            std::vector<double> rhsVals;
            int row = 0;

            // 1. Dimension constraints
            for (const auto& c : constraints) {
                const double wC = wConstraintBase * std::sqrt(std::max(c.weight, 1e-3));
                if (c.kind == SubDDimConstraintKind::VertexDistanceMm ||
                    c.kind == SubDDimConstraintKind::EdgeLengthMm) {
                    const Eigen::Vector3d d = workV[static_cast<size_t>(c.vB)] - workV[static_cast<size_t>(c.vA)];
                    const double len = d.norm();
                    const Eigen::Vector3d u = (len > 1e-9) ? Eigen::Vector3d(d / len) : Eigen::Vector3d::UnitX();
                    const int fA = freeMap[static_cast<size_t>(c.vA)];
                    const int fB = freeMap[static_cast<size_t>(c.vB)];
                    if (fB >= 0) for (int k = 0; k < 3; ++k) trips.emplace_back(row, 3 * fB + k, wC * u[k]);
                    if (fA >= 0) for (int k = 0; k < 3; ++k) trips.emplace_back(row, 3 * fA + k, -wC * u[k]);
                    rhsVals.push_back(wC * (c.targetValue - len));
                    row++;
                } else if (c.kind == SubDDimConstraintKind::PlaneOffsetMm) {
                    const Eigen::Vector3d nHat = c.planeNormal.normalized();
                    for (int vi : c.vertexIndices) {
                        const double s = (workV[static_cast<size_t>(vi)] - c.planeOrigin).dot(nHat);
                        addVecRow(trips, rhsVals, row, freeMap, vi, nHat, wC, c.targetValue - s);
                    }
                } else if (c.kind == SubDDimConstraintKind::EdgeAngleDeg) {
                    const Eigen::Vector3d e1 = workV[static_cast<size_t>(c.vB)] - workV[static_cast<size_t>(c.vA)];
                    const Eigen::Vector3d e2 = workV[static_cast<size_t>(c.vD)] - workV[static_cast<size_t>(c.vC)];
                    const double l1 = std::max(e1.norm(), 1e-9);
                    const double l2 = std::max(e2.norm(), 1e-9);
                    const Eigen::Vector3d u1 = e1 / l1;
                    const Eigen::Vector3d u2 = e2 / l2;
                    const double cosCur = std::clamp(u1.dot(u2), -1.0, 1.0);
                    const double cosTgt = std::cos(c.targetValue * kDegToRad);
                    Eigen::Vector3d g1 = (u2 - cosCur * u1) / l1;
                    Eigen::Vector3d g2 = (u1 - cosCur * u2) / l2;
                    if (g1.norm() <= 1e-9 && g2.norm() <= 1e-9) {
                        const Eigen::Vector3d alt = (std::abs(u1.x()) < 0.85) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
                        const Eigen::Vector3d perp = (alt - alt.dot(u1) * u1).normalized();
                        const double g2Sign = (cosCur >= 0.0) ? -1.0 : 1.0; // Antiparallel (180 deg) must bend same side!
                        g1 = perp / l1;
                        g2 = g2Sign * perp / l2;
                    }
                    const double wAng = wC * 20.0;
                    // Accumulate per-vertex gradient (handles shared vertices such as vA == vC seamlessly!)
                    std::unordered_map<int, Eigen::Vector3d> vGrad;
                    vGrad[c.vB] = g1;
                    vGrad[c.vA] = (vGrad.count(c.vA) ? vGrad[c.vA] : Eigen::Vector3d::Zero()) - g1;
                    vGrad[c.vD] = (vGrad.count(c.vD) ? vGrad[c.vD] : Eigen::Vector3d::Zero()) + g2;
                    vGrad[c.vC] = (vGrad.count(c.vC) ? vGrad[c.vC] : Eigen::Vector3d::Zero()) - g2;
                    for (const auto& kv : vGrad) {
                        const int fv = freeMap[static_cast<size_t>(kv.first)];
                        if (fv < 0) continue;
                        for (int k = 0; k < 3; ++k) {
                            if (std::abs(kv.second[k]) > 1e-15) trips.emplace_back(row, 3 * fv + k, wAng * kv.second[k]);
                        }
                    }
                    rhsVals.push_back(wAng * (cosTgt - cosCur));
                    row++;
                }
            }

            // 2. Symmetry centerline & mirror linear equations
            if (opts.useSymmetryPlane) {
                for (int vi : symCenterVerts) {
                    const double sd = SubDSymmetryOps::signedDistanceToPlane(workV[static_cast<size_t>(vi)], opts.symmetryPlane);
                    addVecRow(trips, rhsVals, row, freeMap, vi, symN, wSym, -sd);
                }
                for (const auto& pr : symMirrorPairs) {
                    const int i = pr.first, j = pr.second;
                    const Eigen::Vector3d refPi = SubDSymmetryOps::reflectPoint(workV[static_cast<size_t>(i)], opts.symmetryPlane);
                    const Eigen::Vector3d diff = refPi - workV[static_cast<size_t>(j)];
                    const int fi = freeMap[static_cast<size_t>(i)];
                    const int fj = freeMap[static_cast<size_t>(j)];
                    for (int r = 0; r < 3; ++r) {
                        if (fj >= 0) trips.emplace_back(row, 3 * fj + r, wSym);
                        if (fi >= 0) {
                            for (int c = 0; c < 3; ++c) {
                                const double val = -wSym * reflectMat(r, c);
                                if (std::abs(val) > 1e-15) trips.emplace_back(row, 3 * fi + c, val);
                            }
                        }
                        rhsVals.push_back(wSym * diff[r]);
                        row++;
                    }
                }
            }

            // 3. Harmonic Laplacian fairing preservation: L(p + dp) == L0
            if (wLap > 0.0) {
                for (size_t i = 0; i < nV; ++i) {
                    if (adj[i].empty()) continue;
                    const double invDeg = 1.0 / static_cast<double>(adj[i].size());
                    Eigen::Vector3d curMean = Eigen::Vector3d::Zero();
                    for (int nb : adj[i]) curMean += workV[static_cast<size_t>(nb)];
                    curMean *= invDeg;
                    const Eigen::Vector3d resL = L0[i] - (workV[i] - curMean);
                    const int fi = freeMap[i];
                    for (int k = 0; k < 3; ++k) {
                        if (fi >= 0) trips.emplace_back(row, 3 * fi + k, wLap);
                        for (int nb : adj[i]) {
                            const int fnb = freeMap[static_cast<size_t>(nb)];
                            if (fnb >= 0) trips.emplace_back(row, 3 * fnb + k, -wLap * invDeg);
                        }
                        rhsVals.push_back(wLap * resL[k]);
                        row++;
                    }
                }
            }

            // 4. Weak global anchor to V0 (keeps SPD system non-singular)
            for (size_t k = 0; k < freeVerts.size(); ++k) {
                const Eigen::Vector3d drift = V0[static_cast<size_t>(freeVerts[k])] - workV[static_cast<size_t>(freeVerts[k])];
                for (int c = 0; c < 3; ++c) {
                    trips.emplace_back(row, static_cast<int>(3 * k + c), wAnc);
                    rhsVals.push_back(wAnc * drift[c]);
                    row++;
                }
            }

            Eigen::SparseMatrix<double> J(row, nDof);
            J.setFromTriplets(trips.begin(), trips.end());
            Eigen::VectorXd rhs = Eigen::Map<const Eigen::VectorXd>(rhsVals.data(), row);
            Eigen::VectorXd dx;
            if (!solveDampedNormalEq(J, rhs, lambda, dx, opts.useIterativeCgSolver)) {
                lambda = std::min(1e3, lambda * 10.0);
                continue;
            }

            // Backtracking line search (joint constraint + symmetry merit)
            double step = 1.0;
            bool accepted = false;
            const double curMerit = curEval.weightedEnergy + symMeritScale * curSymEnergy;
            for (int ls = 0; ls < 6; ++ls) {
                std::vector<Eigen::Vector3d> cand = workV;
                for (size_t k = 0; k < freeVerts.size(); ++k) {
                    cand[static_cast<size_t>(freeVerts[k])] += step * Eigen::Vector3d(dx[3 * k + 0], dx[3 * k + 1], dx[3 * k + 2]);
                }
                const EvalResiduals candEval = evaluateConstraints(cand, constraints, opts.distTolMm, opts.angleTolDeg);
                double candSymEnergy = 0.0;
                const double candSymErr = measureSymError(cand, candSymEnergy);
                if (candEval.weightedEnergy + symMeritScale * candSymEnergy <= curMerit + 1e-8) {
                    workV.swap(cand);
                    curEval = candEval;
                    curSymEnergy = candSymEnergy;
                    curSymErr = candSymErr;
                    lambda = std::max(1e-8, lambda * 0.35);
                    accepted = true;
                    break;
                }
                step *= 0.5;
            }
            if (!accepted) lambda = std::min(1e4, lambda * 5.0);
            if (curEval.maxDistMm <= opts.distTolMm * 0.05 && curEval.maxAngleDeg <= opts.angleTolDeg * 0.05 &&
                curSymErr <= opts.distTolMm * 0.05) {
                break;
            }
        }
    }

    curEval = evaluateConstraints(workV, constraints, opts.distTolMm, opts.angleTolDeg);
    curSymErr = measureSymError(workV, curSymEnergy);
    res.maxDistResidualMm = curEval.maxDistMm;
    res.maxAngleResidualDeg = curEval.maxAngleDeg;
    res.iterations = itersRun;

    if (curEval.maxDistMm > opts.distTolMm || curEval.maxAngleDeg > opts.angleTolDeg ||
        (opts.useSymmetryPlane && curSymErr > opts.distTolMm)) {
        res.diagnosticCode = "ERR_SUBD_DIM_OVERCONSTRAINED";
        res.conflictingConstraintIds = curEval.violatedIds;
        if (res.conflictingConstraintIds.empty()) {
            for (const auto& c : constraints) res.conflictingConstraintIds.push_back(c.id);
        }
        res.errorMessage = "Dimension constraints are overconstrained or conflict with SymmetryPlaneSpec; cage unchanged.";
        res.solvedCage = inputCage;
        return res;
    }

    SubDCage outCage = inputCage;
    outCage.vertices() = std::move(workV);
    CageTopologyStats outStats{};
    if (!outCage.validate(outStats, &res.errorMessage)) {
        res.diagnosticCode = "ERR_SUBD_DIM_INVALID";
        res.solvedCage = inputCage;
        return res;
    }

    res.ok = true;
    res.solvedCage = std::move(outCage);
    return res;
}

} // namespace TubeCAD::SubDCore
