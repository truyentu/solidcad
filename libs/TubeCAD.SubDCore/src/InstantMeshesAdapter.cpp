// libs/TubeCAD.SubDCore/src/InstantMeshesAdapter.cpp
// Layer 1 headless Instant Meshes adapter (Desktop oneTBB 2021 + Emscripten WASM single-thread).

#include <TubeCAD/SubDCore/InstantMeshesAdapter.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>

#include "InstantMeshesPostProcess.h"

// Private thirdparty Instant Meshes headless core headers (zero GUI, zero bvh.cpp, zero Optimizer)
#include "bvh.h"
#include "dedge.h"
#include "extract.h"
#include "field.h"
#include "hierarchy.h"
#include "meshstats.h"
#include "normal.h"
#include "subdivide.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;

struct ScopedCoutSilencer {
#if !defined(__EMSCRIPTEN__)
    std::streambuf* prev = nullptr;
    std::ostringstream sink;
    ScopedCoutSilencer() { prev = std::cout.rdbuf(sink.rdbuf()); }
    ~ScopedCoutSilencer() { if (prev) std::cout.rdbuf(prev); }
#endif
};

struct ScanTriNormalSample {
    Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
    Eigen::Vector3d normal = Eigen::Vector3d::UnitZ();
    double area = 0.0;
};

struct CellKey3i {
    int x = 0, y = 0, z = 0;
    bool operator==(const CellKey3i& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct CellKey3iHash {
    size_t operator()(const CellKey3i& k) const noexcept
    {
        uint64_t h = static_cast<uint64_t>(static_cast<uint32_t>(k.x)) * 73856093ULL;
        h ^= static_cast<uint64_t>(static_cast<uint32_t>(k.y)) * 19349663ULL;
        h ^= static_cast<uint64_t>(static_cast<uint32_t>(k.z)) * 83492791ULL;
        return static_cast<size_t>(h);
    }
};

using ScanTriGrid = std::unordered_map<CellKey3i, std::vector<ScanTriNormalSample>, CellKey3iHash>;

// Index high-resolution input scan triangle centroids & area-weighted normals for
// multi-scale cross-edge dihedral evaluation (immune to STL triangle density & single-vertex spikes).
ScanTriGrid buildScanTriNormalGrid(const CleanTriMesh& inputMesh, double cellSizeMm,
                                   const Eigen::Vector3d& bbMin, const Eigen::Vector3d& bbMax)
{
    ScanTriGrid grid;
    const size_t nT = inputMesh.triangles.size();
    if (nT < 2ULL) return grid;
    const double invCell = 1.0 / std::max(cellSizeMm, 1.0);
    for (size_t ti = 0; ti < nT; ++ti) {
        const auto& t = inputMesh.triangles[ti];
        const Eigen::Vector3d& a = inputMesh.vertices[static_cast<size_t>(t[0])];
        const Eigen::Vector3d& b = inputMesh.vertices[static_cast<size_t>(t[1])];
        const Eigen::Vector3d& c = inputMesh.vertices[static_cast<size_t>(t[2])];
        const Eigen::Vector3d cen = (a + b + c) / 3.0;
        if (cen.x() < bbMin.x() || cen.x() > bbMax.x() ||
            cen.y() < bbMin.y() || cen.y() > bbMax.y() ||
            cen.z() < bbMin.z() || cen.z() > bbMax.z()) continue;
        const Eigen::Vector3d cross = (b - a).cross(c - a);
        const double len = cross.norm();
        if (len <= 1e-12) continue;
        const CellKey3i ck{
            static_cast<int>(std::floor(cen.x() * invCell)),
            static_cast<int>(std::floor(cen.y() * invCell)),
            static_cast<int>(std::floor(cen.z() * invCell))};
        grid[ck].push_back({cen, cross / len, 0.5 * len});
    }
    return grid;
}

bool averageScanNormalInSphere(const ScanTriGrid& grid,
                               const Eigen::Vector3d& center,
                               double cellSizeMm,
                               double radiusMm,
                               Eigen::Vector3d& outNormal)
{
    const double invCell = 1.0 / std::max(cellSizeMm, 1.0);
    const double r2 = radiusMm * radiusMm;
    const int cx = static_cast<int>(std::floor(center.x() * invCell));
    const int cy = static_cast<int>(std::floor(center.y() * invCell));
    const int cz = static_cast<int>(std::floor(center.z() * invCell));
    const int span = std::max(1, static_cast<int>(std::ceil(radiusMm * invCell)));

    Eigen::Vector3d sum = Eigen::Vector3d::Zero();
    int hits = 0;
    for (int dx = -span; dx <= span; ++dx) {
        for (int dy = -span; dy <= span; ++dy) {
            for (int dz = -span; dz <= span; ++dz) {
                const auto it = grid.find({cx + dx, cy + dy, cz + dz});
                if (it == grid.end()) continue;
                for (const auto& s : it->second) {
                    if ((s.centroid - center).squaredNorm() <= r2) {
                        sum += s.area * s.normal;
                        hits++;
                    }
                }
            }
        }
    }
    const double len = sum.norm();
    if (hits == 0 || len <= 1e-12) return false;
    outNormal = sum / len;
    return true;
}

// Measure local scan dihedral angle across a quad edge (pa, pb) using +/-delta mm transverse probes
// at 3 stations (t = 0.25, 0.50, 0.75) and returning their median. Separates smooth R>=12 mm fillets
// (~14..23 deg over +/-2 mm) from genuine sharp molded ridges/steps (35..120 deg over +/-2 mm).
double measureMultiScaleScanDihedralDeg(const ScanTriGrid& grid,
                                        double cellSizeMm,
                                        const Eigen::Vector3d& pa,
                                        const Eigen::Vector3d& pb,
                                        const Eigen::Vector3d& n0,
                                        const Eigen::Vector3d& n1)
{
    const Eigen::Vector3d ab = pb - pa;
    const double len = ab.norm();
    if (len <= 1e-6) return 0.0;
    const Eigen::Vector3d tangent = ab / len;
    Eigen::Vector3d nAvg = n0 + n1;
    if (nAvg.norm() <= 1e-9) return 0.0;
    nAvg.normalize();
    Eigen::Vector3d across = nAvg.cross(tangent);
    if (across.norm() <= 1e-9) return 0.0;
    across.normalize();

    const double delta = std::clamp(0.15 * len, 1.4, 1.8);
    const double discRad = 0.9 * delta;
    std::vector<double> samples;
    samples.reserve(3);
    for (double t : {0.25, 0.50, 0.75}) {
        const Eigen::Vector3d p = pa + t * ab;
        Eigen::Vector3d nL, nR;
        if (averageScanNormalInSphere(grid, p - delta * across, cellSizeMm, discRad, nL) &&
            averageScanNormalInSphere(grid, p + delta * across, cellSizeMm, discRad, nR)) {
            samples.push_back(std::acos(std::clamp(nL.dot(nR), -1.0, 1.0)) * kRadToDeg);
        }
    }
    if (samples.empty()) return 0.0;
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2ULL];
}

struct CandidateCreaseEdge {
    int a = -1;
    int b = -1;
    double angleDeg = 0.0;
};

// Filter noisy scan-mesh crease candidates:
//   1) Optionally prune 1-edge interior dead-end spurs off junction vertices (deg >= 3).
//   2) Keep only connected crease chains with >= minChainEdges and mean dihedral >= minChainMeanDeg.
std::vector<CandidateCreaseEdge> filterCreaseEdgeChains(
    const std::vector<CandidateCreaseEdge>& candidates,
    const std::vector<bool>& isBoundaryVertex,
    int minChainEdges,
    double minChainMeanDeg,
    bool pruneSpurs)
{
    if (candidates.empty()) return {};
    const size_t nC = candidates.size();
    std::vector<bool> alive(nC, true);

    if (pruneSpurs) {
        for (int pass = 0; pass < 4; ++pass) {
            std::unordered_map<int, int> deg;
            for (size_t i = 0; i < nC; ++i) {
                if (!alive[i]) continue;
                deg[candidates[i].a]++;
                deg[candidates[i].b]++;
            }
            bool removedAny = false;
            for (size_t i = 0; i < nC; ++i) {
                if (!alive[i]) continue;
                const int u = candidates[i].a;
                const int v = candidates[i].b;
                const bool uSpur = (deg[u] == 1 && !isBoundaryVertex[static_cast<size_t>(u)] && deg[v] >= 3);
                const bool vSpur = (deg[v] == 1 && !isBoundaryVertex[static_cast<size_t>(v)] && deg[u] >= 3);
                if (uSpur || vSpur) {
                    alive[i] = false;
                    removedAny = true;
                }
            }
            if (!removedAny) break;
        }
    }

    const int minEdges = std::max(1, minChainEdges);
    std::unordered_map<int, std::vector<size_t>> vToEdges;
    for (size_t i = 0; i < nC; ++i) {
        if (!alive[i]) continue;
        vToEdges[candidates[i].a].push_back(i);
        vToEdges[candidates[i].b].push_back(i);
    }

    std::vector<bool> vis(nC, false);
    std::vector<CandidateCreaseEdge> kept;
    kept.reserve(nC);
    for (size_t i = 0; i < nC; ++i) {
        if (!alive[i] || vis[i]) continue;
        std::vector<size_t> comp;
        std::vector<size_t> st = {i};
        vis[i] = true;
        double sumAng = 0.0;
        while (!st.empty()) {
            const size_t cur = st.back();
            st.pop_back();
            comp.push_back(cur);
            sumAng += candidates[cur].angleDeg;
            for (int v : {candidates[cur].a, candidates[cur].b}) {
                for (size_t nb : vToEdges[v]) {
                    if (alive[nb] && !vis[nb]) {
                        vis[nb] = true;
                        st.push_back(nb);
                    }
                }
            }
        }
        const double meanAng = sumAng / static_cast<double>(comp.size());
        if (static_cast<int>(comp.size()) >= minEdges && meanAng >= minChainMeanDeg) {
            for (size_t idx : comp) kept.push_back(candidates[idx]);
        }
    }
    return kept;
}

} // namespace

QuadRemeshResult InstantMeshesAdapter::remesh(const CleanTriMesh& inputMesh,
                                              const QuadRemeshOptions& opts) const
{
    const auto t0 = std::chrono::steady_clock::now();
    QuadRemeshResult res;

    if (inputMesh.empty() || inputMesh.triangles.size() < 2ULL) {
        res.errorMessage = "InstantMeshesAdapter requires a non-empty CleanTriMesh (>= 2 triangles).";
        return res;
    }
    if (opts.targetFaces < 4) {
        res.errorMessage = "QuadRemeshOptions::targetFaces must be >= 4.";
        return res;
    }

    try {
        ScopedCoutSilencer silence;

        const size_t nV = inputMesh.vertices.size();
        const size_t nF = inputMesh.triangles.size();
        MatrixXf V(3, static_cast<Eigen::Index>(nV));
        for (size_t i = 0; i < nV; ++i) {
            V.col(static_cast<Eigen::Index>(i)) = inputMesh.vertices[i].cast<Float>();
        }
        MatrixXu F(3, static_cast<Eigen::Index>(nF));
        for (size_t i = 0; i < nF; ++i) {
            F(0, static_cast<Eigen::Index>(i)) = static_cast<uint32_t>(inputMesh.triangles[i][0]);
            F(1, static_cast<Eigen::Index>(i)) = static_cast<uint32_t>(inputMesh.triangles[i][1]);
            F(2, static_cast<Eigen::Index>(i)) = static_cast<uint32_t>(inputMesh.triangles[i][2]);
        }

        const int rosy = 4;
        const int posy = 4;
        MeshStats stats = compute_mesh_stats(F, V, opts.deterministic);
        if (!std::isfinite(stats.mSurfaceArea) || stats.mSurfaceArea <= 1e-6f) {
            res.errorMessage = "Input mesh has degenerate zero surface area.";
            return res;
        }

        // CRITICAL: pure_quad = true applies midpoint quad subdivision (4x faces),
        // so divide targetFaces by 4 before computing edge scale!
        const int effectiveTargets = opts.pureQuad ? std::max(4, opts.targetFaces / 4) : opts.targetFaces;
        const Float faceArea = stats.mSurfaceArea / static_cast<Float>(effectiveTargets);
        const Float scale = std::sqrt(std::max(faceArea, 1e-6f));
        res.effectiveEdgeScaleMm = static_cast<double>(scale);

        VectorXu V2E, E2E;
        VectorXb boundary, nonManifold;
        if (stats.mMaximumEdgeLength * 2.0 > static_cast<double>(scale)) {
            build_dedge(F, V, V2E, E2E, boundary, nonManifold);
            const Float maxEdge = static_cast<Float>(std::max<double>(
                static_cast<double>(scale) * 0.5, stats.mAverageEdgeLength * 0.5));
            subdivide(F, V, V2E, E2E, boundary, nonManifold, maxEdge, opts.deterministic);
        }

        build_dedge(F, V, V2E, E2E, boundary, nonManifold);
        AdjacencyMatrix adj = generate_adjacency_matrix_uniform(F, V2E, E2E, nonManifold);

        MatrixXf N;
        std::set<uint32_t> creaseIn, creaseOut;
        if (opts.creaseAngleDeg > 0.0) {
            generate_crease_normals(F, V, V2E, E2E, boundary, nonManifold,
                                    static_cast<Float>(opts.creaseAngleDeg), N, creaseIn);
        } else {
            generate_smooth_normals(F, V, V2E, E2E, nonManifold, N);
        }

        VectorXf A;
        compute_dual_vertex_areas(F, V, V2E, E2E, nonManifold, A);

        MultiResolutionHierarchy mRes;
        mRes.setE2E(std::move(E2E));
        mRes.setAdj(std::move(adj));
        mRes.setF(std::move(F));
        mRes.setV(std::move(V));
        mRes.setA(std::move(A));
        mRes.setN(std::move(N));
        mRes.setScale(scale);
        mRes.build(opts.deterministic);
        mRes.resetSolution();

        const bool useSym = opts.useSymmetryGuide && opts.symOrigin.allFinite() && opts.symNormal.allFinite() && opts.symNormal.norm() > 1e-9;
        if (opts.alignToBoundaries || useSym) {
            mRes.clearConstraints();
            if (opts.alignToBoundaries) {
                const uint32_t nEdges = static_cast<uint32_t>(3 * mRes.F().cols());
                for (uint32_t i = 0; i < nEdges; ++i) {
                    if (mRes.E2E()[i] != INVALID) continue;
                    const uint32_t i0 = mRes.F()(i % 3, i / 3), i1 = mRes.F()((i + 1) % 3, i / 3);
                    const Vector3f p0 = mRes.V().col(i0), p1 = mRes.V().col(i1);
                    Vector3f edge = p1 - p0;
                    if (edge.squaredNorm() > 1e-12f) {
                        edge.normalize();
                        mRes.CO().col(i0) = p0; mRes.CO().col(i1) = p1;
                        mRes.CQ().col(i0) = mRes.CQ().col(i1) = edge;
                        mRes.CQw()[i0] = mRes.CQw()[i1] = mRes.COw()[i0] = mRes.COw()[i1] = 1.0f;
                    }
                }
            }
            if (useSym) {
                const Vector3f nS = opts.symNormal.normalized().cast<Float>(), oS = opts.symOrigin.cast<Float>();
                for (Eigen::Index vi = 0; vi < mRes.V().cols(); ++vi) {
                    const Vector3f p = mRes.V().col(vi), nV = mRes.N().col(vi), tS = nS - nS.dot(nV) * nV;
                    const Float d = (p - oS).dot(nS);
                    if (std::abs(d) <= 0.6f * scale && tS.squaredNorm() > 0.04f) {
                        mRes.CO().col(vi) = p - d * nS; mRes.CQ().col(vi) = tS.normalized();
                        mRes.COw()[vi] = mRes.CQw()[vi] = 1.0f;
                    }
                }
            }
            mRes.propagateConstraints(rosy, posy);
        }

        std::unique_ptr<BVH> bvh;
        if (opts.smoothIterations > 0) {
            bvh = std::make_unique<BVH>(&mRes.F(), &mRes.V(), &mRes.N(), stats.mAABB);
            bvh->build();
        }

        // Solve & extract; if complex multi-loop open borders cause Instant Meshes to drop
        // >30% of requested targetFaces, perform one fast area-calibrated scale retry (~0.35 s)
        // reusing the already-built hierarchy so targetFaces is honored accurately.
        std::vector<Eigen::Vector3d> verts;
        std::vector<std::vector<int>> faces;
        std::vector<int> origVertIds;
        Float activeScale = scale;
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (attempt == 1) {
                mRes.setScale(activeScale);
                mRes.resetSolution();
                res.effectiveEdgeScaleMm = static_cast<double>(activeScale);
                res.internalHolesPatched = 0;
            }
            optimize_hierarchical_sync(mRes, opts.extrinsic, rosy, posy, 4);

            MatrixXf O_extr, N_extr, Nf_extr;
            std::vector<std::vector<TaggedLink>> adj_extr;
            creaseOut.clear();
            extract_graph(mRes, opts.extrinsic, rosy, posy, adj_extr, O_extr, N_extr,
                          creaseIn, creaseOut, opts.deterministic);

            MatrixXu F_extr;
            extract_faces(adj_extr, O_extr, N_extr, Nf_extr, F_extr, posy,
                          mRes.scale(), creaseOut, true, opts.pureQuad,
                          bvh.get(), opts.smoothIterations);

            if (F_extr.cols() == 0 || O_extr.cols() == 0) {
                if (attempt == 0) {
                    res.errorMessage = "Instant Meshes extracted zero faces.";
                    return res;
                }
                break;
            }

            std::vector<Eigen::Vector3d> passVerts(static_cast<size_t>(O_extr.cols()));
            for (Eigen::Index i = 0; i < O_extr.cols(); ++i) {
                passVerts[static_cast<size_t>(i)] = O_extr.col(i).cast<double>();
            }
            std::vector<std::vector<int>> passFaces;
            passFaces.reserve(static_cast<size_t>(F_extr.cols()));
            for (Eigen::Index fi = 0; fi < F_extr.cols(); ++fi) {
                std::vector<int> fv;
                const int v0 = static_cast<int>(F_extr(0, fi));
                const int v1 = static_cast<int>(F_extr(1, fi));
                const int v2 = static_cast<int>(F_extr(2, fi));
                const int v3 = static_cast<int>(F_extr(3, fi));
                if (v0 == v1 || v1 == v2 || v2 == v0) continue;
                if (v2 == v3 || v3 == v0 || v3 == v1 || v3 < 0 || v3 >= static_cast<int>(passVerts.size())) {
                    fv = {v0, v1, v2};
                } else {
                    fv = {v0, v1, v2, v3};
                }
                if (Detail::computePolyNormal(passVerts, fv).squaredNorm() < 0.25) continue;
                passFaces.push_back(std::move(fv));
            }

            std::vector<int> passOrigIds;
            Detail::isolateLargestManifoldAndCompact(passVerts, passFaces, passOrigIds);
            Detail::orientSplitPinchesAndCollapseDoublets(passVerts, passFaces, passOrigIds);
            int passPatched = 0;
            if (opts.fillSmallExtractedHoles) {
                passPatched = Detail::patchSmallInternalHoles(
                    passVerts, passFaces, passOrigIds, opts.maxInternalHoleEdges, opts.pureQuad);
                if (passPatched > 0) {
                    Detail::orientSplitPinchesAndCollapseDoublets(passVerts, passFaces, passOrigIds);
                }
            }

            if (attempt == 0 || passFaces.size() > faces.size()) {
                verts = std::move(passVerts);
                faces = std::move(passFaces);
                origVertIds = std::move(passOrigIds);
                res.internalHolesPatched = passPatched;
            }
            if (attempt == 0 && !faces.empty() &&
                static_cast<double>(faces.size()) < 0.70 * static_cast<double>(opts.targetFaces)) {
                const double ratio = std::clamp(
                    std::sqrt(static_cast<double>(faces.size()) / static_cast<double>(opts.targetFaces)),
                    0.55, 0.90);
                activeScale = static_cast<Float>(static_cast<double>(scale) * ratio);
                continue;
            }
            break;
        }

        SubDCage cage;
        for (const auto& p : verts) cage.addVertex(p);
        for (const auto& f : faces) cage.addFace(f, 0);

        if (opts.creaseAngleDeg > 0.0) {
            const auto edgeMap = cage.buildEdgeMap();
            const auto isBoundaryVert = cage.computeBoundaryVertexMask();
            std::vector<Eigen::Vector3d> fNormals(cage.faceCount());
            for (size_t fi = 0; fi < cage.faceCount(); ++fi) {
                fNormals[fi] = Detail::computePolyNormal(cage.vertices(), cage.faces()[fi]);
            }
            const double minQuadDihedralDeg = std::max(25.0, 0.70 * opts.creaseAngleDeg);
            const double minChainMeanDeg = std::max(28.0, 0.80 * opts.creaseAngleDeg);
            struct RawCand { int a, b, f0, f1; double ang; };
            std::vector<RawCand> rawCands;
            Eigen::Vector3d bbMin = Eigen::Vector3d::Constant(1e30);
            Eigen::Vector3d bbMax = Eigen::Vector3d::Constant(-1e30);
            for (const auto& kv : edgeMap) {
                if (kv.second.incidentFaces.size() != 2ULL) continue;
                const int a = kv.second.v0, b = kv.second.v1;
                if (isBoundaryVert[static_cast<size_t>(a)] && isBoundaryVert[static_cast<size_t>(b)]) continue;
                const int f0 = kv.second.incidentFaces[0], f1 = kv.second.incidentFaces[1];
                const double angDeg = std::acos(std::clamp(fNormals[static_cast<size_t>(f0)].dot(
                                      fNormals[static_cast<size_t>(f1)]), -1.0, 1.0)) * kRadToDeg;
                if (angDeg < minQuadDihedralDeg) continue;
                rawCands.push_back({a, b, f0, f1, angDeg});
                bbMin = bbMin.cwiseMin(cage.vertices()[static_cast<size_t>(a)]).cwiseMin(cage.vertices()[static_cast<size_t>(b)]);
                bbMax = bbMax.cwiseMax(cage.vertices()[static_cast<size_t>(a)]).cwiseMax(cage.vertices()[static_cast<size_t>(b)]);
            }
            std::vector<CandidateCreaseEdge> candidates;
            if (!rawCands.empty()) {
                constexpr double kGridCellMm = 3.0;
                const ScanTriGrid triGrid = buildScanTriNormalGrid(
                    inputMesh, kGridCellMm, bbMin - Eigen::Vector3d::Constant(4.0), bbMax + Eigen::Vector3d::Constant(4.0));
                for (const auto& rc : rawCands) {
                    const double scanDihedralDeg = measureMultiScaleScanDihedralDeg(
                        triGrid, kGridCellMm, cage.vertices()[static_cast<size_t>(rc.a)],
                        cage.vertices()[static_cast<size_t>(rc.b)],
                        fNormals[static_cast<size_t>(rc.f0)], fNormals[static_cast<size_t>(rc.f1)]);
                    if (scanDihedralDeg >= opts.creaseAngleDeg) candidates.push_back({rc.a, rc.b, rc.ang});
                }
            }

            const auto filtered = filterCreaseEdgeChains(
                candidates, isBoundaryVert, opts.minCreaseChainEdges, minChainMeanDeg, opts.pruneShortCreaseSpurs);
            for (const auto& ce : filtered) {
                cage.setEdgeCrease(ce.a, ce.b, SubDCage::kHardCreaseSharpness);
                res.creaseEdgeCount++;
            }
        }

        res.ok = cage.validate(res.stats, &res.errorMessage);
        if (res.ok) {
            res.quadRatio = res.stats.quadRatio;
            res.cage = std::move(cage);
        }
    } catch (const std::exception& ex) {
        res.ok = false;
        res.errorMessage = std::string("InstantMeshesAdapter exception: ") + ex.what();
    }

    res.remeshTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::SubDCore
