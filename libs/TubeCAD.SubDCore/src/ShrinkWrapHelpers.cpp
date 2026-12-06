// libs/TubeCAD.SubDCore/src/ShrinkWrapHelpers.cpp
// Private Layer 1 helpers for ShrinkWrapSolver: spatial hash, hole-rim, batch stencils & regularizer.

#include "ShrinkWrapHelpers.h"
#include "ShrinkWrapDeviationAndZones.h"

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <utility>

namespace TubeCAD::SubDCore::Detail {

namespace {
constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
} // namespace

PointSpatialHash::PointSpatialHash(const std::vector<Eigen::Vector3d>& pts, double cellSize)
    : m_invCell(1.0 / std::max(cellSize, 1e-3))
{
    m_buckets.reserve(pts.size() * 2ULL + 16ULL);
    for (const auto& p : pts) m_buckets[keyOf(p)].push_back(p);
}

GridKey PointSpatialHash::keyOf(const Eigen::Vector3d& p) const
{
    return {
        static_cast<int64_t>(std::floor(p.x() * m_invCell)),
        static_cast<int64_t>(std::floor(p.y() * m_invCell)),
        static_cast<int64_t>(std::floor(p.z() * m_invCell))
    };
}

bool PointSpatialHash::hasPointWithin(const Eigen::Vector3d& q, double radius) const
{
    if (m_buckets.empty() || radius <= 0.0) return false;
    const double r2 = radius * radius;
    const GridKey c = keyOf(q);
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dz = -1; dz <= 1; ++dz) {
                const auto it = m_buckets.find({c.x + dx, c.y + dy, c.z + dz});
                if (it == m_buckets.end()) continue;
                for (const auto& p : it->second) {
                    if ((p - q).squaredNorm() <= r2) return true;
                }
            }
        }
    }
    return false;
}

std::vector<BoundaryTriple> extractSmoothBoundaryTriples(const SubDCage& cage)
{
    const auto edges = cage.buildEdgeMap();
    std::unordered_map<int, std::vector<int>> bdyAdj;
    for (const auto& kv : edges) {
        if (kv.second.incidentFaces.size() != 1ULL) continue;
        bdyAdj[kv.second.v0].push_back(kv.second.v1);
        bdyAdj[kv.second.v1].push_back(kv.second.v0);
    }

    std::vector<BoundaryTriple> triples;
    const auto& V = cage.vertices();
    for (const auto& kv : bdyAdj) {
        if (kv.second.size() != 2ULL) continue;
        const int v = kv.first, a = kv.second[0], b = kv.second[1];
        const Eigen::Vector3d e1 = (V[static_cast<size_t>(a)] - V[static_cast<size_t>(v)]).normalized();
        const Eigen::Vector3d e2 = (V[static_cast<size_t>(b)] - V[static_cast<size_t>(v)]).normalized();
        if (e1.dot(e2) > std::cos(130.0 * kDegToRad)) continue;
        triples.push_back({a, v, b});
    }
    return triples;
}

double computeCageArea(const SubDCage& cage)
{
    double area = 0.0;
    const auto& V = cage.vertices();
    for (const auto& f : cage.faces()) {
        if (f.size() < 3ULL) continue;
        const auto& p0 = V[static_cast<size_t>(f[0])];
        for (size_t k = 1; k + 1 < f.size(); ++k) {
            area += 0.5 * (V[static_cast<size_t>(f[k])] - p0)
                              .cross(V[static_cast<size_t>(f[k + 1])] - p0).norm();
        }
    }
    return area;
}

std::vector<Eigen::Vector3d> detectInteriorHoleRimPointsImpl(const Scan::ImmutableRawMesh& mesh,
                                                             double weldTolMm)
{
    std::vector<Eigen::Vector3d> holePts;
    if (mesh.empty()) return holePts;

    const double invTol = 1.0 / std::max(weldTolMm, 1e-5);
    const float* verts = mesh.vertexData();
    const uint64_t nTris = mesh.triangleCount();

    std::unordered_map<GridKey, int, GridKeyHash> weldMap;
    weldMap.reserve(static_cast<size_t>(nTris));
    std::vector<Eigen::Vector3d> uniqueVerts;
    uniqueVerts.reserve(static_cast<size_t>(nTris / 2ULL + 16ULL));

    auto getVertId = [&](float fx, float fy, float fz) -> int {
        const GridKey key{
            static_cast<int64_t>(std::llround(static_cast<double>(fx) * invTol)),
            static_cast<int64_t>(std::llround(static_cast<double>(fy) * invTol)),
            static_cast<int64_t>(std::llround(static_cast<double>(fz) * invTol))
        };
        const auto it = weldMap.find(key);
        if (it != weldMap.end()) return it->second;
        const int id = static_cast<int>(uniqueVerts.size());
        uniqueVerts.emplace_back(static_cast<double>(fx), static_cast<double>(fy), static_cast<double>(fz));
        weldMap.emplace(key, id);
        return id;
    };

    std::unordered_map<uint64_t, int> edgeCounts;
    edgeCounts.reserve(static_cast<size_t>(nTris * 2ULL));
    for (uint64_t t = 0; t < nTris; ++t) {
        const float* vp = verts + t * 9ULL;
        const int v0 = getVertId(vp[0], vp[1], vp[2]);
        const int v1 = getVertId(vp[3], vp[4], vp[5]);
        const int v2 = getVertId(vp[6], vp[7], vp[8]);
        if (v0 == v1 || v1 == v2 || v2 == v0) continue;
        edgeCounts[SubDCage::makeEdgeKey(v0, v1)]++;
        edgeCounts[SubDCage::makeEdgeKey(v1, v2)]++;
        edgeCounts[SubDCage::makeEdgeKey(v2, v0)]++;
    }

    std::unordered_map<int, std::vector<int>> bdyAdj;
    std::vector<std::pair<int, int>> bdyEdges;
    for (const auto& kv : edgeCounts) {
        if (kv.second != 1) continue;
        const auto pr = SubDCage::unpackEdgeKey(kv.first);
        bdyAdj[pr.first].push_back(pr.second);
        bdyAdj[pr.second].push_back(pr.first);
        bdyEdges.push_back(pr);
    }
    if (bdyEdges.empty()) return holePts;

    std::unordered_set<int> visited;
    struct LoopComp { std::vector<int> verts; double perimeter = 0.0; };
    std::vector<LoopComp> comps;
    for (const auto& kv : bdyAdj) {
        if (!visited.insert(kv.first).second) continue;
        LoopComp lc;
        std::vector<int> stack = {kv.first};
        while (!stack.empty()) {
            const int u = stack.back();
            stack.pop_back();
            lc.verts.push_back(u);
            for (int w : bdyAdj[u]) {
                lc.perimeter += 0.5 * (uniqueVerts[static_cast<size_t>(w)] - uniqueVerts[static_cast<size_t>(u)]).norm();
                if (visited.insert(w).second) stack.push_back(w);
            }
        }
        comps.push_back(std::move(lc));
    }
    if (comps.size() <= 1ULL) return holePts;

    size_t outerIdx = 0;
    for (size_t i = 1; i < comps.size(); ++i) {
        if (comps[i].perimeter > comps[outerIdx].perimeter) outerIdx = i;
    }

    std::unordered_set<int> holeVertSet;
    for (size_t i = 0; i < comps.size(); ++i) {
        if (i == outerIdx) continue;
        for (int v : comps[i].verts) {
            holeVertSet.insert(v);
            holePts.push_back(uniqueVerts[static_cast<size_t>(v)]);
        }
    }
    for (const auto& e : bdyEdges) {
        if (holeVertSet.count(e.first) && holeVertSet.count(e.second)) {
            holePts.push_back(0.5 * (uniqueVerts[static_cast<size_t>(e.first)] +
                                     uniqueVerts[static_cast<size_t>(e.second)]));
        }
    }
    return holePts;
}

Eigen::Vector3d computeFaceNewell(const std::vector<Eigen::Vector3d>& V, const std::vector<int>& f)
{
    Eigen::Vector3d n = Eigen::Vector3d::Zero();
    const size_t fn = f.size();
    for (size_t k = 0; k < fn; ++k) {
        const auto& a = V[static_cast<size_t>(f[k])];
        const auto& b = V[static_cast<size_t>(f[(k + 1) % fn])];
        n.x() += (a.y() - b.y()) * (a.z() + b.z());
        n.y() += (a.z() - b.z()) * (a.x() + b.x());
        n.z() += (a.x() - b.x()) * (a.y() + b.y());
    }
    const double len = n.norm();
    if (len > 1e-12) return n / len;
    return Eigen::Vector3d::Zero();
}

bool isFaceStepSafe(const std::vector<Eigen::Vector3d>& prevV,
                    const std::vector<Eigen::Vector3d>& candV,
                    const std::vector<int>& f,
                    const Eigen::Vector3d& prevFaceN)
{
    if (prevFaceN.squaredNorm() < 0.5) return true;
    const Eigen::Vector3d n = computeFaceNewell(candV, f);
    if (n.squaredNorm() < 0.5 || n.dot(prevFaceN) < 0.34) return false; // >70 deg flip or collapse
    const size_t fn = f.size();
    for (size_t k = 0; k < fn; ++k) {
        const size_t ip = static_cast<size_t>(f[(k + fn - 1) % fn]);
        const size_t ic = static_cast<size_t>(f[k]);
        const size_t in = static_cast<size_t>(f[(k + 1) % fn]);

        const Eigen::Vector3d pc = (prevV[in] - prevV[ic]).cross(prevV[ip] - prevV[ic]);
        const double pcl = pc.norm();
        const double prevDot = (pcl > 1e-10) ? (pc / pcl).dot(prevFaceN) : 0.0;

        const Eigen::Vector3d cc = (candV[in] - candV[ic]).cross(candV[ip] - candV[ic]);
        const double ccl = cc.norm();
        if (ccl <= 1e-10) {
            if (pcl > 1e-8) return false;
            continue;
        }
        const double candDot = (cc / ccl).dot(prevFaceN);
        if (prevDot > 0.05 && candDot < 0.02) return false;
        if (prevDot <= 0.05 && candDot < prevDot - 0.08) return false;
    }
    return true;
}

void buildSampleStencils(const SubDCage& cage,
                         const OpenSubdivEvaluator& eval,
                         int samplesPerAxis,
                         std::vector<SampleSpec>& outSamples)
{
    outSamples.clear();
    samplesPerAxis = std::max(2, samplesPerAxis);
    const auto edgeMap = cage.buildEdgeMap();
    const auto isBdyVert = cage.computeBoundaryVertexMask();
    std::vector<bool> cornerSampled(cage.vertexCount(), false);

    std::vector<std::pair<double, double>> faceUvs;
    std::vector<bool> faceIsBdy;
    std::vector<LimitStencilRow> faceStencils;

    for (int f = 0; f < static_cast<int>(cage.faceCount()); ++f) {
        const auto& fv = cage.faces()[static_cast<size_t>(f)];
        faceUvs.clear();
        faceIsBdy.clear();

        if (fv.size() != 4ULL) {
            faceUvs.emplace_back(0.5, 0.5);
            faceIsBdy.push_back(false);
        } else {
            for (int iu = 0; iu < samplesPerAxis; ++iu) {
                const double u = (static_cast<double>(iu) + 0.5) / static_cast<double>(samplesPerAxis);
                for (int iv = 0; iv < samplesPerAxis; ++iv) {
                    const double v = (static_cast<double>(iv) + 0.5) / static_cast<double>(samplesPerAxis);
                    faceUvs.emplace_back(u, v);
                    faceIsBdy.push_back(false);
                }
            }
            for (int e = 0; e < 4; ++e) {
                const int va = fv[static_cast<size_t>(e)];
                const int vb = fv[static_cast<size_t>((e + 1) % 4)];
                const auto it = edgeMap.find(SubDCage::makeEdgeKey(va, vb));
                if (it == edgeMap.end() || it->second.incidentFaces.size() != 1ULL) continue;
                static constexpr double kBdyT[3] = {0.2, 0.5, 0.8};
                for (double t : kBdyT) {
                    double u = 0.5, v = 0.5;
                    if (e == 0) { u = t; v = 1e-4; }
                    else if (e == 1) { u = 1.0 - 1e-4; v = t; }
                    else if (e == 2) { u = 1.0 - t; v = 1.0 - 1e-4; }
                    else { u = 1e-4; v = 1.0 - t; }
                    faceUvs.emplace_back(u, v);
                    faceIsBdy.push_back(true);
                }
            }
            static constexpr double kCornerU[4] = {1e-4, 1.0 - 1e-4, 1.0 - 1e-4, 1e-4};
            static constexpr double kCornerV[4] = {1e-4, 1e-4, 1.0 - 1e-4, 1.0 - 1e-4};
            for (int k = 0; k < 4; ++k) {
                const int vi = fv[static_cast<size_t>(k)];
                if (!isBdyVert[static_cast<size_t>(vi)] || cornerSampled[static_cast<size_t>(vi)]) continue;
                faceUvs.emplace_back(kCornerU[k], kCornerV[k]);
                faceIsBdy.push_back(true);
                cornerSampled[static_cast<size_t>(vi)] = true;
            }
        }

        if (eval.evaluateBfrFaceStencils(f, faceUvs, faceStencils, true) &&
            faceStencils.size() == faceUvs.size()) {
            for (size_t i = 0; i < faceUvs.size(); ++i) {
                outSamples.push_back({f, faceUvs[i].first, faceUvs[i].second,
                                      faceIsBdy[i], std::move(faceStencils[i])});
            }
        }
    }
}

Eigen::SparseMatrix<double> buildConstantRegularizer(
    const SubDCage& cage,
    const std::vector<SampleSpec>& samples,
    const std::vector<BoundaryTriple>& bdyTriples,
    const std::vector<bool>& isBdyVert,
    const std::vector<Eigen::Vector3d>& initVertNormals,
    const std::vector<Eigen::Vector3d>& initVerts,
    const ShrinkWrapOptions& opts,
    double wLmSq,
    Eigen::VectorXd& outAtbBdyTan,
    const std::vector<bool>* freePullAnchorMask)
{
    using Triplet = Eigen::Triplet<double>;
    const int nV = static_cast<int>(cage.vertexCount());
    const int nDof = 3 * nV;
    const EffectiveShrinkWeights effW = resolveEffectiveShrinkWeights(opts);

    // 1. Scalar thin-plate + boundary 2nd-order fairing (identical on X, Y, Z -> compute once!)
    std::vector<Triplet> scalarTrips;
    scalarTrips.reserve(samples.size() * 32ULL + bdyTriples.size() * 3ULL);
    int sRow = 0;

    if (effW.wThinPlate > 0.0) {
        const double basePlate = effW.wThinPlate * 0.0005;
        const double wS = std::sqrt(basePlate);
        const double wM = std::sqrt(2.0 * basePlate);
        for (const auto& sp : samples) {
            if (sp.isBoundary || sp.stencil.wDuu.empty()) continue;
            if (freePullAnchorMask && sp.baseFace >= 0 && sp.baseFace < static_cast<int>(cage.faceCount())) {
                bool allFree = true;
                for (int vi : cage.faces()[static_cast<size_t>(sp.baseFace)]) {
                    if (vi < 0 || vi >= static_cast<int>(freePullAnchorMask->size()) ||
                        !(*freePullAnchorMask)[static_cast<size_t>(vi)]) {
                        allFree = false;
                        break;
                    }
                }
                if (allFree) continue;
            }
            for (size_t k = 0; k < sp.stencil.cvIndices.size(); ++k) {
                const int cv = sp.stencil.cvIndices[k];
                if (std::abs(sp.stencil.wDuu[k]) > 1e-14) scalarTrips.emplace_back(sRow, cv, wS * sp.stencil.wDuu[k]);
                if (std::abs(sp.stencil.wDuv[k]) > 1e-14) scalarTrips.emplace_back(sRow + 1, cv, wM * sp.stencil.wDuv[k]);
                if (std::abs(sp.stencil.wDvv[k]) > 1e-14) scalarTrips.emplace_back(sRow + 2, cv, wS * sp.stencil.wDvv[k]);
            }
            sRow += 3;
        }
    }
    if (effW.wBoundaryFairing > 0.0) {
        const double wB = std::sqrt(effW.wBoundaryFairing * 0.001);
        for (const auto& bt : bdyTriples) {
            scalarTrips.emplace_back(sRow, bt.prev, wB);
            scalarTrips.emplace_back(sRow, bt.curr, -2.0 * wB);
            scalarTrips.emplace_back(sRow, bt.next, wB);
            sRow++;
        }
    }

    Eigen::SparseMatrix<double> Ks(nV, nV);
    if (sRow > 0) {
        Eigen::SparseMatrix<double> Rs(sRow, nV);
        Rs.setFromTriplets(scalarTrips.begin(), scalarTrips.end());
        Ks = Rs.transpose() * Rs;
    }

    // 2. Tangential-only umbrella fairing on smooth interior vertices (ZERO normal bias, prevents quad fold-over!)
    const auto edgeMap = cage.buildEdgeMap();
    std::vector<std::vector<int>> adj(static_cast<size_t>(nV));
    std::vector<bool> onCrease(static_cast<size_t>(nV), false);
    for (const auto& kv : edgeMap) {
        const int a = kv.second.v0, b = kv.second.v1;
        adj[static_cast<size_t>(a)].push_back(b);
        adj[static_cast<size_t>(b)].push_back(a);
        if (cage.edgeCrease(a, b) > 0.0) {
            onCrease[static_cast<size_t>(a)] = true;
            onCrease[static_cast<size_t>(b)] = true;
        }
    }
    std::vector<Triplet> tanFairTrips;
    tanFairTrips.reserve(static_cast<size_t>(nV) * 30ULL);
    int tfRow = 0;
    constexpr double kWTanUmbrella = 0.04;
    for (int i = 0; i < nV; ++i) {
        if (isBdyVert[static_cast<size_t>(i)] || onCrease[static_cast<size_t>(i)]) continue;
        if (freePullAnchorMask && i < static_cast<int>(freePullAnchorMask->size()) &&
            (*freePullAnchorMask)[static_cast<size_t>(i)]) continue;
        const auto& nb = adj[static_cast<size_t>(i)];
        if (nb.size() < 3ULL) continue;
        const Eigen::Vector3d& n = initVertNormals[static_cast<size_t>(i)];
        if (n.squaredNorm() < 0.5) continue;
        const Eigen::Vector3d ref = (std::abs(n.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
        const Eigen::Vector3d t1 = n.cross(ref).normalized();
        const Eigen::Vector3d t2 = n.cross(t1).normalized();
        const double invDeg = -1.0 / static_cast<double>(nb.size());
        for (const Eigen::Vector3d& tk : {t1, t2}) {
            for (int d = 0; d < 3; ++d) {
                if (std::abs(tk[d]) > 1e-14) tanFairTrips.emplace_back(tfRow, 3 * i + d, kWTanUmbrella * tk[d]);
            }
            for (int j : nb) {
                for (int d = 0; d < 3; ++d) {
                    if (std::abs(tk[d]) > 1e-14) tanFairTrips.emplace_back(tfRow, 3 * j + d, kWTanUmbrella * invDeg * tk[d]);
                }
            }
            tfRow++;
        }
    }
    Eigen::SparseMatrix<double> KtanFair(nDof, nDof);
    if (tfRow > 0) {
        Eigen::SparseMatrix<double> Rtf(tfRow, nDof);
        Rtf.setFromTriplets(tanFairTrips.begin(), tanFairTrips.end());
        KtanFair = Rtf.transpose() * Rtf;
    }

    // 3. Assemble combined constant AtA_const = blockDiag(Ks) + KtanFair + bdyTanAnchor + wLmSq*I
    std::vector<Triplet> dofTrips;
    dofTrips.reserve(static_cast<size_t>(Ks.nonZeros()) * 3ULL + static_cast<size_t>(nV) * 12ULL);
    for (int col = 0; col < Ks.outerSize(); ++col) {
        for (Eigen::SparseMatrix<double>::InnerIterator it(Ks, col); it; ++it) {
            const int r = it.row(), c = it.col();
            const double val = it.value();
            for (int d = 0; d < 3; ++d) dofTrips.emplace_back(3 * r + d, 3 * c + d, val);
        }
    }

    outAtbBdyTan = Eigen::VectorXd::Zero(nDof);
    const double wBdyTanSq = 0.45 * 0.45;
    const double wFreePullAnchorSq = 25.0;
    for (int i = 0; i < nV; ++i) {
        for (int d = 0; d < 3; ++d) dofTrips.emplace_back(3 * i + d, 3 * i + d, wLmSq);
        if (freePullAnchorMask && i < static_cast<int>(freePullAnchorMask->size()) &&
            (*freePullAnchorMask)[static_cast<size_t>(i)]) {
            const Eigen::Vector3d& p0 = initVerts[static_cast<size_t>(i)];
            for (int d = 0; d < 3; ++d) {
                dofTrips.emplace_back(3 * i + d, 3 * i + d, wFreePullAnchorSq);
                outAtbBdyTan[3 * i + d] += wFreePullAnchorSq * p0[d];
            }
            continue;
        }
        if (!isBdyVert[static_cast<size_t>(i)]) continue;
        const Eigen::Vector3d& n = initVertNormals[static_cast<size_t>(i)];
        if (n.squaredNorm() < 0.5) continue;
        const Eigen::Vector3d ref = (std::abs(n.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
        const Eigen::Vector3d t1 = n.cross(ref).normalized();
        const Eigen::Vector3d t2 = n.cross(t1).normalized();
        const Eigen::Vector3d& p0 = initVerts[static_cast<size_t>(i)];
        const Eigen::Matrix3d Ptan = wBdyTanSq * (t1 * t1.transpose() + t2 * t2.transpose());
        const Eigen::Vector3d rhs = Ptan * p0;
        for (int r = 0; r < 3; ++r) {
            outAtbBdyTan[3 * i + r] += rhs[r];
            for (int c = 0; c < 3; ++c) {
                if (std::abs(Ptan(r, c)) > 1e-14) dofTrips.emplace_back(3 * i + r, 3 * i + c, Ptan(r, c));
            }
        }
    }

    Eigen::SparseMatrix<double> AtA_const(nDof, nDof);
    AtA_const.setFromTriplets(dofTrips.begin(), dofTrips.end());
    if (KtanFair.nonZeros() > 0) AtA_const += KtanFair;
    return AtA_const;
}

} // namespace TubeCAD::SubDCore::Detail
