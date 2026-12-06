// libs/TubeCAD.SubDCore/src/KeepOutClearanceEngine.cpp
// Layer 1 Unified Keep-Out ScanBvh clearance checker + inverse-stencil Auto Push-Out solver.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK, EIGEN_MPL2_ONLY.

#include <TubeCAD/SubDCore/KeepOutClearanceEngine.h>
#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Geometry>
#include <Eigen/IterativeLinearSolvers>
#include <Eigen/SparseCore>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

void appendTriSoup(const CleanTriMesh& mesh,
                   bool isClosed,
                   std::vector<float>& outVerts,
                   std::vector<float>& outNormals,
                   std::vector<uint8_t>& outClosed)
{
    for (const auto& t : mesh.triangles) {
        const auto& a = mesh.vertices[static_cast<size_t>(t[0])];
        const auto& b = mesh.vertices[static_cast<size_t>(t[1])];
        const auto& c = mesh.vertices[static_cast<size_t>(t[2])];
        Eigen::Vector3d n = (b - a).cross(c - a);
        const double l = n.norm();
        if (l <= 1e-12) continue;
        n /= l;
        for (const auto& p : {a, b, c}) {
            outVerts.push_back(static_cast<float>(p.x()));
            outVerts.push_back(static_cast<float>(p.y()));
            outVerts.push_back(static_cast<float>(p.z()));
        }
        outNormals.push_back(static_cast<float>(n.x()));
        outNormals.push_back(static_cast<float>(n.y()));
        outNormals.push_back(static_cast<float>(n.z()));
        outClosed.push_back(isClosed ? 1U : 0U);
    }
}

void appendRawMesh(const Scan::ImmutableRawMesh& raw,
                   bool isClosed,
                   std::vector<float>& outVerts,
                   std::vector<float>& outNormals,
                   std::vector<uint8_t>& outClosed)
{
    const uint64_t nT = raw.triangleCount();
    const float* v = raw.vertexData();
    const float* n = raw.faceNormalData();
    outVerts.insert(outVerts.end(), v, v + nT * 9ULL);
    outNormals.insert(outNormals.end(), n, n + nT * 3ULL);
    outClosed.insert(outClosed.end(), static_cast<size_t>(nT), isClosed ? 1U : 0U);
}

// Compute signed distance to Unified Keep-Out BVH (< 0 inside closed obstacles, > 0 outside)
bool querySignedKeepOut(const Scan::ScanBvh& bvh,
                        const std::vector<uint8_t>& triIsClosed,
                        const Eigen::Vector3d& p,
                        double& outSignedDist,
                        Eigen::Vector3d& outPushDir,
                        Eigen::Vector3d& outHitPos,
                        Eigen::Vector3d& outHitNormal)
{
    Scan::ClosestPointHit hit;
    if (!bvh.closestPoint(p, hit)) return false;

    outHitPos = hit.position;
    outHitNormal = (hit.normal.norm() > 1e-12) ? Eigen::Vector3d(hit.normal.normalized()) : Eigen::Vector3d::UnitZ();

    const Eigen::Vector3d diff = p - hit.position;
    const double d = hit.distance;
    const bool closed = (hit.triangleIndex < triIsClosed.size()) && (triIsClosed[hit.triangleIndex] != 0U);

    double sign = 1.0;
    if (closed && d > 1e-7) {
        const double proj = (diff / d).dot(outHitNormal);
        if (proj < -0.15) {
            sign = -1.0;
        } else if (std::abs(proj) <= 0.15) {
            // Near a sharp edge/corner of a closed obstacle: fast odd-even ray parity tie-breaker
            int hits = 0;
            Eigen::Vector3d rayO = p + 1e-4 * Eigen::Vector3d(1.0, 0.137, 0.091).normalized();
            const Eigen::Vector3d rayD = Eigen::Vector3d(1.0, 0.137, 0.091).normalized();
            for (int step = 0; step < 8; ++step) {
                Scan::RayHit rh;
                if (!bvh.raycast(rayO, rayD, rh)) break;
                if (rh.triangleIndex < triIsClosed.size() && triIsClosed[rh.triangleIndex] != 0U) {
                    hits++;
                }
                rayO = rh.position + 1e-3 * rayD;
            }
            sign = (hits % 2 == 1) ? -1.0 : 1.0;
        }
    }

    outSignedDist = sign * d;
    if (sign < 0.0) {
        // Inside obstacle: push outward along obstacle normal (or toward closest surface)
        outPushDir = (d > 1e-6 && (hit.position - p).dot(outHitNormal) > 0.25 * d)
            ? Eigen::Vector3d((hit.position - p) / d)
            : outHitNormal;
    } else {
        outPushDir = (d > 1e-6) ? Eigen::Vector3d(diff / d) : outHitNormal;
    }
    return true;
}

std::vector<Eigen::Vector3d> computeCageVertexNormals(const SubDCage& cage)
{
    std::vector<Eigen::Vector3d> vn(cage.vertexCount(), Eigen::Vector3d::Zero());
    const auto& V = cage.vertices();
    for (const auto& f : cage.faces()) {
        if (f.size() < 3ULL) continue;
        Eigen::Vector3d n = Eigen::Vector3d::Zero();
        for (size_t i = 0; i < f.size(); ++i) {
            const auto& a = V[static_cast<size_t>(f[i])];
            const auto& b = V[static_cast<size_t>(f[(i + 1ULL) % f.size()])];
            n.x() += (a.y() - b.y()) * (a.z() + b.z());
            n.y() += (a.z() - b.z()) * (a.x() + b.x());
            n.z() += (a.x() - b.x()) * (a.y() + b.y());
        }
        const double l = n.norm();
        if (l > 1e-12) {
            n /= l;
            for (int vi : f) vn[static_cast<size_t>(vi)] += n;
        }
    }
    for (auto& n : vn) {
        const double l = n.norm();
        if (l > 1e-12) n /= l;
        else n = Eigen::Vector3d::UnitZ();
    }
    return vn;
}

// Traces along pushDir to find (a) true exit distance if p is deeply inside a closed obstacle,
// and (b) whether a SEPARATE opposing Keep-Out obstacle blocks the push (2-sided pinch!).
bool tracePushAndDetectPinch(const Scan::ScanBvh& bvh,
                             const std::vector<uint8_t>& triIsClosed,
                             const Eigen::Vector3d& p,
                             const Eigen::Vector3d& pushDir,
                             double targetDist,
                             double minRequiredDist,
                             double curSignedDist,
                             bool crossPiercing,
                             double& outSafeMove,
                             double& outRemDeficit)
{
    outRemDeficit = 0.0;
    outSafeMove = std::max(0.0, targetDist - curSignedDist);

    double exitDist = 0.0;
    double oppDist = std::numeric_limits<double>::infinity();
    bool entered = (curSignedDist < 0.0);
    double marched = entered ? 1e-3 : 0.05;
    Eigen::Vector3d rayO = p + marched * pushDir;

    for (int step = 0; step < 8; ++step) {
        Scan::RayHit rh;
        if (!bvh.raycast(rayO, pushDir, rh)) break;
        const double hitT = marched + rh.t;
        const bool isClosed = (rh.triangleIndex < triIsClosed.size()) && (triIsClosed[rh.triangleIndex] != 0U);
        const Eigen::Vector3d hn = (rh.normal.norm() > 1e-12)
            ? Eigen::Vector3d(rh.normal.normalized()) : Eigen::Vector3d::Zero();
        if (crossPiercing && !entered && isClosed && hn.dot(pushDir) < -0.05) {
            entered = true;
            marched = hitT + 0.05;
            rayO = p + marched * pushDir;
            continue;
        }
        // If inside a closed obstacle, a backface/exit hit (hn . pushDir > 0) exits our OWN obstacle!
        if (entered && isClosed && hn.dot(pushDir) > 0.05) {
            exitDist = hitT;
            marched = hitT + 0.05;
            rayO = p + marched * pushDir;
            continue;
        }
        oppDist = hitT;
        break;
    }

    if (entered && exitDist > 0.0) {
        // Need to exit the obstacle completely along pushDir, then clear by targetDist
        outSafeMove = exitDist + targetDist;
        if (std::isfinite(oppDist) && oppDist > exitDist) {
            const double airGap = oppDist - exitDist;
            if (airGap < 2.0 * targetDist - 1e-3) {
                outSafeMove = exitDist + 0.5 * airGap;
                outRemDeficit = std::max(0.0, minRequiredDist - 0.5 * airGap);
                return true;
            }
        }
        return false;
    }

    if (std::isfinite(oppDist)) {
        const double totalGap = curSignedDist + oppDist;
        if (totalGap < 2.0 * targetDist - 1e-3) {
            const double desiredCenterSigned = 0.5 * totalGap;
            outSafeMove = desiredCenterSigned - curSignedDist;
            outRemDeficit = std::max(0.0, minRequiredDist - desiredCenterSigned);
            return true;
        }
    }
    return false;
}

} // namespace

bool KeepOutClearanceEngine::buildUnifiedBvh(const std::vector<KeepOutSourceMesh>& sources,
                                             const std::vector<WheelArchEnvelope>& wheelEnvelopes,
                                             std::string* errorOut)
{
    m_unifiedMesh.reset();
    m_bvh.reset();
    m_triIsClosed.clear();

    std::vector<float> verts;
    std::vector<float> normals;
    for (const auto& src : sources) {
        if (src.rawMesh && !src.rawMesh->empty()) {
            appendRawMesh(*src.rawMesh, src.isClosedObstacle, verts, normals, m_triIsClosed);
        }
        if (!src.triMesh.empty()) {
            appendTriSoup(src.triMesh, src.isClosedObstacle, verts, normals, m_triIsClosed);
        }
    }
    for (const auto& env : wheelEnvelopes) {
        if (!env.mesh.empty()) {
            appendTriSoup(env.mesh, true, verts, normals, m_triIsClosed);
        }
    }

    if (verts.empty()) {
        if (errorOut) *errorOut = "KeepOutClearanceEngine: no Keep-Out obstacle geometry provided.";
        return false;
    }

    m_unifiedMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    if (!m_unifiedMesh || m_unifiedMesh->empty()) {
        if (errorOut) *errorOut = "KeepOutClearanceEngine: failed to build unified ImmutableRawMesh.";
        return false;
    }
    Scan::ScanBvhBuildOptions bOpts;
    bOpts.forceSingleThread = (m_unifiedMesh->triangleCount() < 50000ULL);
    m_bvh = Scan::ScanBvh::build(m_unifiedMesh, bOpts);
    if (!m_bvh || m_bvh->empty()) {
        if (errorOut) *errorOut = "KeepOutClearanceEngine: failed to build Unified ScanBvh.";
        return false;
    }
    return true;
}

bool KeepOutClearanceEngine::isReady() const noexcept { return m_bvh && !m_bvh->empty(); }

size_t KeepOutClearanceEngine::obstacleTriangleCount() const noexcept
{
    return m_unifiedMesh ? static_cast<size_t>(m_unifiedMesh->triangleCount()) : 0ULL;
}

KeepOutQueryResult KeepOutClearanceEngine::queryClearance(const SubDCage& cage,
                                                          const KeepOutQueryOptions& opts) const
{
    const auto t0 = std::chrono::steady_clock::now();
    KeepOutQueryResult res;
    if (!isReady() || cage.empty()) {
        res.errorMessage = "KeepOutClearanceEngine::queryClearance: engine not ready or cage empty.";
        return res;
    }

    const size_t nV = cage.vertexCount();
    const double tInward = opts.includeThickness ? std::max(0.0, opts.inwardThicknessMm) : 0.0;
    res.perVertexSignedDistMm.resize(nV, 0.0);
    res.perVertexEffectiveClearanceMm.resize(nV, 0.0);

    double minEff = std::numeric_limits<double>::infinity();
    for (size_t i = 0; i < nV; ++i) {
        double sd = 0.0;
        Eigen::Vector3d pushDir, hitP, hitN;
        if (querySignedKeepOut(*m_bvh, m_triIsClosed, cage.vertices()[i], sd, pushDir, hitP, hitN)) {
            const double cEff = sd - tInward;
            res.perVertexSignedDistMm[i] = sd;
            res.perVertexEffectiveClearanceMm[i] = cEff;
            minEff = std::min(minEff, cEff);
            if (cEff < opts.minClearanceMm) {
                res.violatingVertices.push_back(static_cast<int>(i));
            }
        }
    }

    res.minEffectiveClearanceMm = std::isfinite(minEff) ? minEff : 0.0;
    res.warnKeepOutClearance = !res.violatingVertices.empty();
    if (res.warnKeepOutClearance) res.diagnosticCode = "WARN_KEEPOUT_CLEARANCE";
    res.ok = true;
    res.queryTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

AutoPushOutResult KeepOutClearanceEngine::autoPushOut(const SubDCage& cage,
                                                      const AutoPushOutOptions& opts) const
{
    const auto t0 = std::chrono::steady_clock::now();
    AutoPushOutResult res;
    if (!isReady() || cage.empty()) {
        res.errorMessage = "KeepOutClearanceEngine::autoPushOut: engine not ready or cage empty.";
        return res;
    }

    KeepOutQueryOptions qOpts{opts.minClearanceMm, opts.includeThickness, opts.inwardThicknessMm};
    const KeepOutQueryResult qBefore = queryClearance(cage, qOpts);
    if (!qBefore.ok) {
        res.errorMessage = qBefore.errorMessage;
        return res;
    }

    res.minClearanceBeforeMm = qBefore.minEffectiveClearanceMm;
    res.pushedCage = cage;
    if (qBefore.violatingVertices.empty()) {
        res.minClearanceAfterMm = qBefore.minEffectiveClearanceMm;
        res.ok = res.pushedCage.validate(res.stats, &res.errorMessage);
        res.solveTimeMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        return res;
    }

    const int nV = static_cast<int>(cage.vertexCount());
    const double tInward = opts.includeThickness ? std::max(0.0, opts.inwardThicknessMm) : 0.0;
    const double targetSignedDist = opts.minClearanceMm + tInward + 0.25; // slight margin so limit surface >= 9.95 mm
    const auto shellNormals = computeCageVertexNormals(cage);
    const auto edgeMap = cage.buildEdgeMap();
    std::vector<std::vector<int>> adj(static_cast<size_t>(nV));
    for (const auto& kv : edgeMap) {
        adj[static_cast<size_t>(kv.second.v0)].push_back(kv.second.v1);
        adj[static_cast<size_t>(kv.second.v1)].push_back(kv.second.v0);
    }

    // Build limit stencils at every control vertex corner + face centers for accurate inverse-stencil push
    OpenSubdivEvaluator eval;
    std::string err;
    const bool hasEval = eval.initialize(res.pushedCage, {}, &err);
    std::vector<LimitStencilRow> vertStencils(static_cast<size_t>(nV));
    if (hasEval) {
        std::vector<bool> found(static_cast<size_t>(nV), false);
        static constexpr double kU[4] = {0.0, 1.0, 1.0, 0.0};
        static constexpr double kV[4] = {0.0, 0.0, 1.0, 1.0};
        for (int f = 0; f < static_cast<int>(res.pushedCage.faceCount()); ++f) {
            const auto& fv = res.pushedCage.faces()[static_cast<size_t>(f)];
            if (fv.size() != 4ULL) continue;
            for (int k = 0; k < 4; ++k) {
                const int vi = fv[static_cast<size_t>(k)];
                if (!found[static_cast<size_t>(vi)]) {
                    if (eval.evaluateBfrStencil(f, kU[k], kV[k], vertStencils[static_cast<size_t>(vi)], false)) {
                        found[static_cast<size_t>(vi)] = true;
                    }
                }
            }
        }
    }

    // Precompute Laplacian smoothness matrix L^T L for smooth fairing of pushed displacement delta
    using Triplet = Eigen::Triplet<double>;
    std::vector<Triplet> lapTrips;
    lapTrips.reserve(static_cast<size_t>(nV) * 6ULL);
    const double wSmooth = std::sqrt(std::clamp(opts.smoothWeight, 0.01, 2.0));
    for (int i = 0; i < nV; ++i) {
        const auto& nb = adj[static_cast<size_t>(i)];
        if (nb.empty()) continue;
        lapTrips.emplace_back(i, i, wSmooth);
        const double invDeg = -wSmooth / static_cast<double>(nb.size());
        for (int j : nb) lapTrips.emplace_back(i, j, invDeg);
    }
    Eigen::SparseMatrix<double> Lmat(nV, nV);
    Lmat.setFromTriplets(lapTrips.begin(), lapTrips.end());
    const Eigen::SparseMatrix<double> LtL = Lmat.transpose() * Lmat;

    std::vector<PinchedVertexInfo> lastPinched;
    const bool initialPierced = (qBefore.minEffectiveClearanceMm + tInward < 0.0);
    const int maxIters = std::clamp(opts.maxIterations, 1, 20);
    for (int iter = 0; iter < maxIters; ++iter) {
        lastPinched.clear();
        std::vector<Triplet> dataTrips;
        std::vector<Eigen::Vector3d> rhsTarget;
        int row = 0;
        bool anyViolation = false;

        for (int i = 0; i < nV; ++i) {
            if (opts.respectPinnedVertices && res.pushedCage.isVertexPinned(i)) {
                dataTrips.emplace_back(row, i, 4.0);
                rhsTarget.push_back(Eigen::Vector3d::Zero());
                row++;
                continue;
            }

            // Evaluate BOTH control vertex and limit vertex position; take the tighter (smaller) clearance!
            Eigen::Vector3d pCtrl = res.pushedCage.vertices()[static_cast<size_t>(i)];
            Eigen::Vector3d pLim = pCtrl;
            const auto& st = vertStencils[static_cast<size_t>(i)];
            if (!st.cvIndices.empty()) {
                pLim.setZero();
                for (size_t k = 0; k < st.cvIndices.size(); ++k) {
                    pLim += st.wP[k] * res.pushedCage.vertices()[static_cast<size_t>(st.cvIndices[k])];
                }
            }

            double sdCtrl = 0.0, sdLim = 0.0;
            Eigen::Vector3d dirCtrl, hpCtrl, hnCtrl, dirLim, hpLim, hnLim;
            const bool okC = querySignedKeepOut(*m_bvh, m_triIsClosed, pCtrl, sdCtrl, dirCtrl, hpCtrl, hnCtrl);
            const bool okL = querySignedKeepOut(*m_bvh, m_triIsClosed, pLim, sdLim, dirLim, hpLim, hnLim);
            if (!okC && !okL) continue;

            const bool useLim = okL && (!okC || sdLim < sdCtrl);
            const double sd = useLim ? sdLim : sdCtrl;
            const Eigen::Vector3d pEval = useLim ? pLim : pCtrl;
            Eigen::Vector3d pushDir = useLim ? dirLim : dirCtrl;
            const Eigen::Vector3d& sN = shellNormals[static_cast<size_t>(i)];
            bool crossPiercing = (sd < 0.0);
            if ((sd < 0.0 || initialPierced) && pushDir.dot(sN) < 0.05) {
                pushDir = sN;
                crossPiercing = true;
            }

            if (sd < targetSignedDist) {
                double maxSafeMove = targetSignedDist - sd;
                double remDeficit = 0.0;
                const bool pinched = tracePushAndDetectPinch(
                    *m_bvh, m_triIsClosed, pEval, pushDir, targetSignedDist,
                    opts.minClearanceMm + tInward, sd, crossPiercing, maxSafeMove, remDeficit);
                if (pinched && remDeficit > 1e-3) {
                    lastPinched.push_back({i, remDeficit});
                }
                if (std::abs(maxSafeMove) > 1e-3) anyViolation = true;

                const Eigen::Vector3d desiredDelta = maxSafeMove * pushDir;
                const double wPush = 2.5;
                if (useLim && !st.cvIndices.empty()) {
                    for (size_t k = 0; k < st.cvIndices.size(); ++k) {
                        dataTrips.emplace_back(row, st.cvIndices[k], wPush * st.wP[k]);
                    }
                } else {
                    dataTrips.emplace_back(row, i, wPush);
                }
                rhsTarget.push_back(wPush * desiredDelta);
                row++;
            } else {
                // Light anchor keeps unaffected vertices stationary
                dataTrips.emplace_back(row, i, 0.25);
                rhsTarget.push_back(Eigen::Vector3d::Zero());
                row++;
            }
        }

        if (!anyViolation) break;

        Eigen::SparseMatrix<double> Adata(row, nV);
        Adata.setFromTriplets(dataTrips.begin(), dataTrips.end());
        Eigen::SparseMatrix<double> AtA = LtL + (Adata.transpose() * Adata);
        for (int i = 0; i < nV; ++i) AtA.coeffRef(i, i) += 1e-4;

        Eigen::ConjugateGradient<Eigen::SparseMatrix<double>, Eigen::Lower | Eigen::Upper,
                                 Eigen::DiagonalPreconditioner<double>> cg;
        cg.setMaxIterations(300);
        cg.setTolerance(1e-8);
        cg.compute(AtA);
        if (cg.info() != Eigen::Success) break;

        Eigen::MatrixXd B(row, 3);
        for (int r = 0; r < row; ++r) B.row(r) = rhsTarget[static_cast<size_t>(r)].transpose();
        Eigen::MatrixXd AtB = Adata.transpose() * B;
        Eigen::MatrixXd dV(nV, 3);
        for (int d = 0; d < 3; ++d) dV.col(d) = cg.solve(AtB.col(d));
        if (!dV.allFinite()) break;

        // Apply displacement with 1-ring anti-fold backtracking
        const std::vector<Eigen::Vector3d> prevV = res.pushedCage.vertices();
        double scale = 1.0;
        for (int bt = 0; bt < 5; ++bt) {
            for (int i = 0; i < nV; ++i) {
                res.pushedCage.vertices()[static_cast<size_t>(i)] =
                    prevV[static_cast<size_t>(i)] + scale * dV.row(i).transpose();
            }
            if (SubDTopologyOps::checkOneRingFold(res.pushedCage, prevV).ok) break;
            scale *= 0.5;
            if (bt == 4) res.pushedCage.vertices() = prevV;
        }
    }

    const KeepOutQueryResult qAfter = queryClearance(res.pushedCage, qOpts);
    res.minClearanceAfterMm = qAfter.minEffectiveClearanceMm;

    for (int i = 0; i < nV; ++i) {
        const double disp = (res.pushedCage.vertices()[static_cast<size_t>(i)] -
                             cage.vertices()[static_cast<size_t>(i)]).norm();
        if (disp > 1e-6) res.movedVertexCount++;
        res.maxDisplacementMm = std::max(res.maxDisplacementMm, disp);
    }

    // Intrinsic 1-ring fold check (degenerate/bowtie/reflex) + true normal flip (>= 90 deg) vs initial cage
    // Note: smooth steep fairing walls (~75-85 deg over deep tubes) are valid after multi-step push-out,
    // while per-step anti-fold backtracking above guards every incremental displacement.
    const auto foldChk = SubDTopologyOps::checkOneRingFold(res.pushedCage, {});
    int foldCount = static_cast<int>(foldChk.invalidFaceIndices.size());
    std::unordered_set<int> badSet(foldChk.invalidFaceIndices.begin(), foldChk.invalidFaceIndices.end());
    for (size_t fi = 0; fi < res.pushedCage.faceCount(); ++fi) {
        if (badSet.count(static_cast<int>(fi))) continue;
        const auto& f = res.pushedCage.faces()[fi];
        if (f.size() < 3ULL) continue;
        Eigen::Vector3d nOrig = Eigen::Vector3d::Zero();
        Eigen::Vector3d nCur = Eigen::Vector3d::Zero();
        const Eigen::Vector3d& oRef = cage.vertices()[static_cast<size_t>(f[0])];
        const Eigen::Vector3d& cRef = res.pushedCage.vertices()[static_cast<size_t>(f[0])];
        for (size_t k = 1; k + 1ULL < f.size(); ++k) {
            const size_t i1 = static_cast<size_t>(f[k]);
            const size_t i2 = static_cast<size_t>(f[k + 1ULL]);
            nOrig += (cage.vertices()[i1] - oRef).cross(cage.vertices()[i2] - oRef);
            nCur += (res.pushedCage.vertices()[i1] - cRef).cross(res.pushedCage.vertices()[i2] - cRef);
        }
        if (nOrig.squaredNorm() > 1e-12 && nCur.squaredNorm() > 1e-12 &&
            nOrig.normalized().dot(nCur.normalized()) <= 0.0) {
            foldCount++;
        }
    }
    res.oneRingFoldCount = foldCount;

    res.pinchedVertices = std::move(lastPinched);
    res.warnPushOutPinched = !res.pinchedVertices.empty();
    if (res.warnPushOutPinched) res.diagnosticCode = "WARN_PUSHOUT_PINCHED";

    res.ok = res.pushedCage.validate(res.stats, &res.errorMessage);
    res.solveTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::SubDCore
