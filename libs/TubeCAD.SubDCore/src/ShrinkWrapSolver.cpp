// libs/TubeCAD.SubDCore/src/ShrinkWrapSolver.cpp
// Layer 1 fast Gauss-Newton point-to-plane Shrink Wrap solver (EIGEN_MPL2_ONLY, open-shell & anti-fold safe).

#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>

#include "ShrinkWrapDeviationAndZones.h"
#include "ShrinkWrapHelpers.h"

#include <Eigen/Geometry>
#include <Eigen/IterativeLinearSolvers>
#include <Eigen/SparseCore>
#if !defined(__EMSCRIPTEN__)
#include <Eigen/SparseLU>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

constexpr double kDegToRad = 3.14159265358979323846 / 180.0;

void evalStencilPointAndNormal(const LimitStencilRow& st,
                               const std::vector<Eigen::Vector3d>& verts,
                               Eigen::Vector3d& outP,
                               Eigen::Vector3d& outN)
{
    outP.setZero();
    Eigen::Vector3d du = Eigen::Vector3d::Zero();
    Eigen::Vector3d dv = Eigen::Vector3d::Zero();
    for (size_t k = 0; k < st.cvIndices.size(); ++k) {
        const auto& v = verts[static_cast<size_t>(st.cvIndices[k])];
        outP += st.wP[k] * v;
        du += st.wDu[k] * v;
        dv += st.wDv[k] * v;
    }
    const Eigen::Vector3d c = du.cross(dv);
    const double cl = c.norm();
    if (cl > 1e-12) outN = c / cl;
    else outN.setZero();
}

bool runGaussNewtonStage(SubDCage& cage,
                         const std::shared_ptr<const Scan::ScanBvh>& bvh,
                         const Detail::PointSpatialHash& holeHash,
                         const ShrinkWrapOptions& opts,
                         int maxIters,
                         std::vector<ShrinkWrapIterationStat>& history,
                         double& outTotalSolveMs,
                         std::string* errorOut)
{
    OpenSubdivEvaluator eval;
    PatchExportOptions pOpts;
    pOpts.maxIsolationLevel = opts.maxIsolationLevel;
    pOpts.boundaryMode = opts.boundaryMode;
    if (!eval.initialize(cage, pOpts, errorOut)) return false;

    std::vector<Detail::SampleSpec> samples;
    Detail::buildSampleStencils(cage, eval, opts.samplesPerFaceAxis, samples);
    if (samples.empty()) {
        if (errorOut) *errorOut = "ShrinkWrapSolver generated zero limit samples.";
        return false;
    }

    const auto bdyTriples = Detail::extractSmoothBoundaryTriples(cage);
    const auto isBdyVert = cage.computeBoundaryVertexMask();
    const int nV = static_cast<int>(cage.vertexCount());
    const int nDof = 3 * nV;
    const double minCosAngle = std::cos(std::clamp(opts.maxNormalAngleDeg, 5.0, 89.0) * kDegToRad);

    double normalSign = 1.0;
    {
        int posVotes = 0, negVotes = 0;
        for (const auto& sp : samples) {
            Eigen::Vector3d p, n;
            evalStencilPointAndNormal(sp.stencil, cage.vertices(), p, n);
            if (n.squaredNorm() < 0.5) continue;
            Scan::ClosestPointHit hit;
            if (bvh->closestPoint(p, hit, opts.maxSearchDistMm)) {
                if (n.dot(hit.normal) >= 0.0) posVotes++;
                else negVotes++;
            }
        }
        if (negVotes > posVotes) normalSign = -1.0;
    }

    const std::vector<Eigen::Vector3d> initVerts = cage.vertices();
    std::vector<int> symCenterVerts;
    if (opts.useSymmetryPlane) {
        const double symTol = std::max(opts.symmetryPlane.weldToleranceMm, 1e-4);
        for (int i = 0; i < nV; ++i) {
            if (std::abs(SubDSymmetryOps::signedDistanceToPlane(initVerts[static_cast<size_t>(i)], opts.symmetryPlane)) <= symTol) {
                symCenterVerts.push_back(i);
            }
        }
    }
    Eigen::VectorXd x(nDof);
    for (int i = 0; i < nV; ++i) {
        x[3 * i + 0] = initVerts[static_cast<size_t>(i)].x();
        x[3 * i + 1] = initVerts[static_cast<size_t>(i)].y();
        x[3 * i + 2] = initVerts[static_cast<size_t>(i)].z();
    }

    std::vector<Eigen::Vector3d> initVertNormals(static_cast<size_t>(nV), Eigen::Vector3d::Zero());
    std::vector<double> minEdgeLen(static_cast<size_t>(nV), 10.0);
    for (const auto& f : cage.faces()) {
        const Eigen::Vector3d fnN = Detail::computeFaceNewell(initVerts, f);
        for (size_t k = 0; k < f.size(); ++k) {
            const int a = f[k], b = f[(k + 1) % f.size()];
            initVertNormals[static_cast<size_t>(a)] += fnN;
            const double el = (initVerts[static_cast<size_t>(b)] - initVerts[static_cast<size_t>(a)]).norm();
            if (el > 1e-6) {
                minEdgeLen[static_cast<size_t>(a)] = std::min(minEdgeLen[static_cast<size_t>(a)], el);
                minEdgeLen[static_cast<size_t>(b)] = std::min(minEdgeLen[static_cast<size_t>(b)], el);
            }
        }
    }
    for (auto& n : initVertNormals) {
        if (n.norm() > 1e-12) n.normalize();
    }

    const double wLmSq = std::max(opts.lmDamping * 5.0, 1e-4);
    const auto zones = Detail::classifySampleZones(cage, samples, opts);
    const auto effW = Detail::resolveEffectiveShrinkWeights(opts);
    Eigen::VectorXd AtbBdyTan;
    const Eigen::SparseMatrix<double> AtA_const = Detail::buildConstantRegularizer(
        cage, samples, bdyTriples, isBdyVert, initVertNormals, initVerts, opts, wLmSq, AtbBdyTan,
        opts.respectPinFreePull ? &zones.isInteriorFreePullVert : nullptr);

    using Triplet = Eigen::Triplet<double>;
    std::vector<Triplet> triplets;
    const double extraPlateW = std::max(0.0, effW.wThinPlate * (0.02 - 0.0005));

    for (int iter = 0; iter < maxIters; ++iter) {
        triplets.clear();
        triplets.reserve(samples.size() * 24ULL);
        std::vector<double> rhsVals;
        rhsVals.reserve(samples.size() * 4ULL);
        int row = 0;

        auto pushRow = [&](const std::vector<std::pair<int, double>>& entries, double rhs, double w) {
            if (w <= 0.0 || entries.empty()) return;
            for (const auto& kv : entries) {
                if (std::abs(kv.second) > 1e-14) triplets.emplace_back(row, kv.first, w * kv.second);
            }
            rhsVals.push_back(w * rhs);
            row++;
        };

        ShrinkWrapIterationStat stat;
        stat.iteration = static_cast<int>(history.size());
        double sumSqErr = 0.0, maxErr = 0.0;
        std::vector<std::pair<int, double>> rowBuf;
        rowBuf.reserve(64);

        for (size_t spIdx = 0; spIdx < samples.size(); ++spIdx) {
            const auto& sp = samples[spIdx];
            const double zoneW = zones.sampleWeights[spIdx];
            if (zoneW <= 0.0) {
                continue; // Free-Pull zone exempt from scan suction & extra thin-plate flattening!
            }
            Eigen::Vector3d pS, nS;
            evalStencilPointAndNormal(sp.stencil, cage.vertices(), pS, nS);

            bool valid = false;
            Scan::ClosestPointHit hit;
            if (nS.squaredNorm() > 0.5 && bvh->closestPoint(pS, hit, opts.maxSearchDistMm)) {
                const Eigen::Vector3d targetN = (normalSign * hit.normal).normalized();
                const double cosA = nS.dot(targetN);
                if (cosA < minCosAngle) {
                    stat.rejectedAngleSamples++;
                } else if (!holeHash.empty() && holeHash.hasPointWithin(hit.position, opts.holeRimExcludeRadiusMm)) {
                    stat.rejectedHoleRimSamples++;
                } else {
                    valid = true;
                    stat.validSamples++;
                    sumSqErr += hit.distance * hit.distance;
                    maxErr = std::max(maxErr, hit.distance);

                    const double prevRms = history.empty() ? 2.0 : history.back().rmsErrorMm;
                    const double huberDelta = std::max(1.2, 2.0 * prevRms);
                    const double wHuber = (iter >= 2 && hit.distance > huberDelta)
                        ? std::sqrt(huberDelta / hit.distance) : 1.0;
                    const double wZoneSqrt = std::sqrt(zoneW);
                    const double wP2P = std::sqrt(opts.wPointToPlane) * wHuber * wZoneSqrt;
                    rowBuf.clear();
                    for (size_t k = 0; k < sp.stencil.cvIndices.size(); ++k) {
                        const int cv = sp.stencil.cvIndices[k];
                        const double w = sp.stencil.wP[k];
                        rowBuf.emplace_back(3 * cv + 0, w * targetN.x());
                        rowBuf.emplace_back(3 * cv + 1, w * targetN.y());
                        rowBuf.emplace_back(3 * cv + 2, w * targetN.z());
                    }
                    pushRow(rowBuf, targetN.dot(hit.position), wP2P);

                    const double tanScale = sp.isBoundary ? 0.0 : (opts.wTangentAnchor * 0.05 * zoneW);
                    if (tanScale > 1e-9) {
                        const double wTan = std::sqrt(tanScale) * wHuber;
                        for (int d = 0; d < 3; ++d) {
                            rowBuf.clear();
                            for (size_t k = 0; k < sp.stencil.cvIndices.size(); ++k)
                                rowBuf.emplace_back(3 * sp.stencil.cvIndices[k] + d, sp.stencil.wP[k]);
                            pushRow(rowBuf, hit.position[d], wTan);
                        }
                    }
                }
            } else {
                stat.rejectedDistSamples++;
            }

            if (!valid && !sp.isBoundary && !sp.stencil.wDuu.empty() && extraPlateW > 0.0) {
                const double wS = std::sqrt(extraPlateW);
                const double wM = std::sqrt(2.0 * extraPlateW);
                for (int d = 0; d < 3; ++d) {
                    rowBuf.clear();
                    for (size_t k = 0; k < sp.stencil.cvIndices.size(); ++k)
                        rowBuf.emplace_back(3 * sp.stencil.cvIndices[k] + d, sp.stencil.wDuu[k]);
                    pushRow(rowBuf, 0.0, wS);

                    rowBuf.clear();
                    for (size_t k = 0; k < sp.stencil.cvIndices.size(); ++k)
                        rowBuf.emplace_back(3 * sp.stencil.cvIndices[k] + d, sp.stencil.wDuv[k]);
                    pushRow(rowBuf, 0.0, wM);

                    rowBuf.clear();
                    for (size_t k = 0; k < sp.stencil.cvIndices.size(); ++k)
                        rowBuf.emplace_back(3 * sp.stencil.cvIndices[k] + d, sp.stencil.wDvv[k]);
                    pushRow(rowBuf, 0.0, wS);
                }
            }
        }

        if (stat.validSamples == 0) {
            if (errorOut) *errorOut = "ShrinkWrapSolver: zero valid scan correspondences found.";
            return false;
        }
        stat.rmsErrorMm = std::sqrt(sumSqErr / static_cast<double>(stat.validSamples));
        stat.maxErrorMm = maxErr;

        Eigen::SparseMatrix<double> Adata(row, nDof);
        Adata.setFromTriplets(triplets.begin(), triplets.end());
        Eigen::VectorXd bData(row);
        for (int r = 0; r < row; ++r) bData[r] = rhsVals[static_cast<size_t>(r)];

        const auto ts0 = std::chrono::steady_clock::now();
        Eigen::SparseMatrix<double> AtA = AtA_const + (Adata.transpose() * Adata);
        Eigen::VectorXd Atb = AtbBdyTan + wLmSq * x + (Adata.transpose() * bData);
        Eigen::VectorXd xNext;

#if !defined(__EMSCRIPTEN__)
        if (opts.solverKind == SparseSolverKind::SparseLU) {
            Eigen::SparseLU<Eigen::SparseMatrix<double>> lu;
            lu.compute(AtA);
            if (lu.info() != Eigen::Success) {
                if (errorOut) *errorOut = "ShrinkWrapSolver SparseLU factorization failed.";
                return false;
            }
            xNext = lu.solve(Atb);
            if (lu.info() != Eigen::Success || !xNext.allFinite()) {
                if (errorOut) *errorOut = "ShrinkWrapSolver SparseLU solve failed.";
                return false;
            }
        } else
#endif
        {
            Eigen::ConjugateGradient<Eigen::SparseMatrix<double>, Eigen::Lower | Eigen::Upper,
                                     Eigen::DiagonalPreconditioner<double>> cg;
            cg.setMaxIterations(500);
            cg.setTolerance(1e-9);
            cg.compute(AtA);
            if (cg.info() != Eigen::Success) {
                if (errorOut) *errorOut = "ShrinkWrapSolver ConjugateGradient compute failed.";
                return false;
            }
            xNext = cg.solveWithGuess(Atb, x);
            if (!xNext.allFinite()) {
                if (errorOut) *errorOut = "ShrinkWrapSolver ConjugateGradient produced non-finite values.";
                return false;
            }
        }
        stat.solveTimeMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - ts0).count();
        outTotalSolveMs += stat.solveTimeMs;

        // Edge-scaled trust region + per-face anti-fold backtracking (prevents quad inversion!)
        const std::vector<Eigen::Vector3d> prevVerts = cage.vertices();
        std::vector<Eigen::Vector3d> prevFaceN(cage.faceCount());
        for (size_t fi = 0; fi < cage.faceCount(); ++fi) {
            prevFaceN[fi] = Detail::computeFaceNewell(prevVerts, cage.faces()[fi]);
        }
        std::vector<Eigen::Vector3d> deltas(static_cast<size_t>(nV));
        for (int i = 0; i < nV; ++i) {
            Eigen::Vector3d delta(xNext[3 * i + 0] - prevVerts[static_cast<size_t>(i)].x(),
                                  xNext[3 * i + 1] - prevVerts[static_cast<size_t>(i)].y(),
                                  xNext[3 * i + 2] - prevVerts[static_cast<size_t>(i)].z());
            const double cap = std::min(4.0, std::max(0.8, 0.45 * minEdgeLen[static_cast<size_t>(i)]));
            const double dLen = delta.norm();
            if (dLen > cap) delta *= (cap / dLen);
            deltas[static_cast<size_t>(i)] = delta;
        }

        std::vector<double> stepScale(static_cast<size_t>(nV), 1.0);
        std::vector<Eigen::Vector3d> candVerts(static_cast<size_t>(nV));
        std::vector<uint8_t> dampMask(static_cast<size_t>(nV), 0);
        for (int bt = 0; bt < 8; ++bt) {
            for (int i = 0; i < nV; ++i) {
                candVerts[static_cast<size_t>(i)] = prevVerts[static_cast<size_t>(i)] +
                                                    stepScale[static_cast<size_t>(i)] * deltas[static_cast<size_t>(i)];
            }
            bool anyBad = false;
            std::fill(dampMask.begin(), dampMask.end(), 0);
            for (size_t fi = 0; fi < cage.faceCount(); ++fi) {
                const auto& f = cage.faces()[fi];
                if (!Detail::isFaceStepSafe(prevVerts, candVerts, f, prevFaceN[fi])) {
                    for (int vi : f) dampMask[static_cast<size_t>(vi)] = 1;
                    anyBad = true;
                }
            }
            if (!anyBad) break;
            for (int i = 0; i < nV; ++i) {
                if (dampMask[static_cast<size_t>(i)]) {
                    stepScale[static_cast<size_t>(i)] = (bt == 7) ? 0.0 : (stepScale[static_cast<size_t>(i)] * 0.5);
                }
            }
        }

        for (int i = 0; i < nV; ++i) {
            const Eigen::Vector3d next = prevVerts[static_cast<size_t>(i)] +
                                         stepScale[static_cast<size_t>(i)] * deltas[static_cast<size_t>(i)];
            x[3 * i + 0] = next.x();
            x[3 * i + 1] = next.y();
            x[3 * i + 2] = next.z();
            cage.vertices()[static_cast<size_t>(i)] = next;
        }
        if (opts.useSymmetryPlane) {
            for (int ci : symCenterVerts) {
                cage.vertices()[static_cast<size_t>(ci)] =
                    SubDSymmetryOps::projectOntoPlane(cage.vertices()[static_cast<size_t>(ci)], opts.symmetryPlane);
            }
            SubDSymmetryOps::enforceCenterlineG1(cage, opts.symmetryPlane);
            for (int i = 0; i < nV; ++i) {
                x[3 * i + 0] = cage.vertices()[static_cast<size_t>(i)].x();
                x[3 * i + 1] = cage.vertices()[static_cast<size_t>(i)].y();
                x[3 * i + 2] = cage.vertices()[static_cast<size_t>(i)].z();
            }
        }
        history.push_back(stat);
    }
    return true;
}

} // namespace

std::vector<Eigen::Vector3d> ShrinkWrapSolver::detectInteriorHoleRimPoints(
    const Scan::ImmutableRawMesh& mesh,
    double weldTolMm)
{
    return Detail::detectInteriorHoleRimPointsImpl(mesh, weldTolMm);
}

ShrinkWrapResult ShrinkWrapSolver::solve(
    const SubDCage& initialCage,
    const std::shared_ptr<const Scan::ScanBvh>& targetBvh,
    const ShrinkWrapOptions& opts)
{
    const auto t0 = std::chrono::steady_clock::now();
    ShrinkWrapResult res;

    if (!targetBvh || targetBvh->empty()) {
        res.errorMessage = "ShrinkWrapSolver requires a non-empty target ScanBvh.";
        return res;
    }
    CageTopologyStats inStats{};
    if (!initialCage.validate(inStats, &res.errorMessage)) return res;

    const double areaBefore = Detail::computeCageArea(initialCage);
    SubDCage working = initialCage;
    Detail::PointSpatialHash holeHash(opts.interiorHoleRimPoints, std::max(opts.holeRimExcludeRadiusMm, 1.0));

    const int iters0 = std::clamp(opts.maxIterations, 1, 20);
    if (!runGaussNewtonStage(working, targetBvh, holeHash, opts, iters0,
                             res.history, res.totalSolveTimeMs, &res.errorMessage)) {
        return res;
    }

    if (opts.bakeLevel1Offset) {
        OpenSubdivEvaluator eval0;
        PatchExportOptions pOpts;
        pOpts.maxIsolationLevel = opts.maxIsolationLevel;
        pOpts.boundaryMode = opts.boundaryMode;
        if (eval0.initialize(working, pOpts, &res.errorMessage)) {
            SubDCage lvl1;
            if (eval0.subdivideUniformOnce(lvl1, &res.errorMessage)) {
                working = std::move(lvl1);
                const int iters1 = std::clamp(opts.level1Iterations, 1, 10);
                if (!runGaussNewtonStage(working, targetBvh, holeHash, opts, iters1,
                                         res.history, res.totalSolveTimeMs, &res.errorMessage)) {
                    return res;
                }
            }
        }
    }

    OpenSubdivEvaluator finalEval;
    PatchExportOptions fOpts;
    fOpts.maxIsolationLevel = opts.maxIsolationLevel;
    fOpts.boundaryMode = opts.boundaryMode;
    if (!finalEval.initialize(working, fOpts, &res.errorMessage)) return res;

    std::vector<Detail::SampleSpec> finalSamples;
    Detail::buildSampleStencils(working, finalEval, std::max(opts.samplesPerFaceAxis, 3), finalSamples);
    double finalNormalSign = 1.0;
    {
        int posV = 0, negV = 0;
        for (const auto& sp : finalSamples) {
            Eigen::Vector3d pS, nS;
            evalStencilPointAndNormal(sp.stencil, working.vertices(), pS, nS);
            Scan::ClosestPointHit hit;
            if (nS.squaredNorm() > 0.5 && targetBvh->closestPoint(pS, hit, opts.maxSearchDistMm)) {
                if (nS.dot(hit.normal) >= 0.0) posV++;
                else negV++;
            }
        }
        if (negV > posV) finalNormalSign = -1.0;
    }
    res.deviationMap = Detail::computeSignedDeviationMap(
        working, finalSamples, *targetBvh, holeHash, opts, finalNormalSign);

    const double areaAfter = Detail::computeCageArea(working);
    res.initialRmsErrorMm = res.history.empty() ? 0.0 : res.history.front().rmsErrorMm;
    res.finalRmsErrorMm = res.deviationMap.rmsMm;
    res.finalMaxErrorMm = res.deviationMap.maxMm;
    res.validFinalSampleCount = res.deviationMap.validSampleCount;
    res.boundaryShrinkRatio = (areaBefore > 1e-9) ? ((areaBefore - areaAfter) / areaBefore) : 0.0;
    res.fittedCage = std::move(working);
    res.ok = (res.validFinalSampleCount > 0);
    res.totalTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::SubDCore
