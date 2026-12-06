// libs/TubeCAD.SubDCore/src/SubDTopoSelfIntersection.cpp
// Layer 1 fast 1-ring fold/bowtie check (< 2 ms) & non-local BVH triangle-triangle self-intersection check.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <unordered_set>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

Eigen::Vector3d computeFaceNewell(const std::vector<Eigen::Vector3d>& V, const std::vector<int>& f)
{
    Eigen::Vector3d n = Eigen::Vector3d::Zero();
    for (size_t i = 0; i < f.size(); ++i) {
        const auto& a = V[static_cast<size_t>(f[i])];
        const auto& b = V[static_cast<size_t>(f[(i + 1ULL) % f.size()])];
        n.x() += (a.y() - b.y()) * (a.z() + b.z());
        n.y() += (a.z() - b.z()) * (a.x() + b.x());
        n.z() += (a.x() - b.x()) * (a.y() + b.y());
    }
    const double l = n.norm();
    if (l > 1e-12) return n / l;
    return Eigen::Vector3d::Zero();
}

double cross2D(const Eigen::Vector2d& a, const Eigen::Vector2d& b) noexcept
{
    return a.x() * b.y() - a.y() * b.x();
}

bool segsCross2D(const Eigen::Vector2d& a0, const Eigen::Vector2d& a1,
                 const Eigen::Vector2d& b0, const Eigen::Vector2d& b1) noexcept
{
    const Eigen::Vector2d r = a1 - a0;
    const Eigen::Vector2d s = b1 - b0;
    const double rxs = cross2D(r, s);
    if (std::abs(rxs) <= 1e-12) return false;
    const double t = cross2D(b0 - a0, s) / rxs;
    const double u = cross2D(b0 - a0, r) / rxs;
    return (t > 1e-6 && t < 1.0 - 1e-6 && u > 1e-6 && u < 1.0 - 1e-6);
}

bool isQuadBowtie(const std::vector<Eigen::Vector3d>& V, const std::vector<int>& f,
                  const Eigen::Vector3d& refNormal)
{
    if (f.size() != 4ULL) return false;
    const Eigen::Vector3d n = (refNormal.squaredNorm() > 0.5) ? refNormal.normalized() : Eigen::Vector3d::UnitZ();
    const Eigen::Vector3d ref = (std::abs(n.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
    const Eigen::Vector3d uAx = n.cross(ref).normalized();
    const Eigen::Vector3d vAx = n.cross(uAx).normalized();

    Eigen::Vector2d q[4];
    for (int k = 0; k < 4; ++k) {
        const auto& p = V[static_cast<size_t>(f[static_cast<size_t>(k)])];
        q[k] = {p.dot(uAx), p.dot(vAx)};
    }
    return segsCross2D(q[0], q[1], q[2], q[3]) || segsCross2D(q[1], q[2], q[3], q[0]);
}

bool segmentIntersectsTriangle(const Eigen::Vector3d& p0, const Eigen::Vector3d& p1,
                               const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c)
{
    const Eigen::Vector3d dir = p1 - p0;
    const Eigen::Vector3d e1 = b - a;
    const Eigen::Vector3d e2 = c - a;
    const Eigen::Vector3d pvec = dir.cross(e2);
    const double det = e1.dot(pvec);
    if (std::abs(det) <= 1e-12) return false;
    const double invDet = 1.0 / det;
    const Eigen::Vector3d tvec = p0 - a;
    const double u = tvec.dot(pvec) * invDet;
    if (u < -1e-6 || u > 1.0 + 1e-6) return false;
    const Eigen::Vector3d qvec = tvec.cross(e1);
    const double v = dir.dot(qvec) * invDet;
    if (v < -1e-6 || u + v > 1.0 + 1e-6) return false;
    const double t = e2.dot(qvec) * invDet;
    return (t > 1e-5 && t < 1.0 - 1e-5);
}

bool trianglesProperlyIntersect(const std::array<Eigen::Vector3d, 3>& tA,
                                const std::array<Eigen::Vector3d, 3>& tB)
{
    for (int d = 0; d < 3; ++d) {
        const double minA = std::min({tA[0][d], tA[1][d], tA[2][d]});
        const double maxA = std::max({tA[0][d], tA[1][d], tA[2][d]});
        const double minB = std::min({tB[0][d], tB[1][d], tB[2][d]});
        const double maxB = std::max({tB[0][d], tB[1][d], tB[2][d]});
        if (maxA < minB - 1e-7 || maxB < minA - 1e-7) return false;
    }

    for (int k = 0; k < 3; ++k) {
        if (segmentIntersectsTriangle(tA[static_cast<size_t>(k)], tA[static_cast<size_t>((k + 1) % 3)],
                                      tB[0], tB[1], tB[2])) {
            return true;
        }
        if (segmentIntersectsTriangle(tB[static_cast<size_t>(k)], tB[static_cast<size_t>((k + 1) % 3)],
                                      tA[0], tA[1], tA[2])) {
            return true;
        }
    }
    return false;
}

} // namespace

SelfIntersectionCheckResult SubDTopologyOps::checkOneRingFold(
    const SubDCage& cage,
    const std::vector<Eigen::Vector3d>& prevVertices,
    const std::vector<int>& movedVertices)
{
    const auto t0 = std::chrono::steady_clock::now();
    SelfIntersectionCheckResult res;
    if (cage.empty()) return res;

    const bool hasPrev = (prevVertices.size() == cage.vertexCount());
    std::vector<int> facesToCheck;
    if (movedVertices.empty()) {
        facesToCheck.resize(cage.faceCount());
        for (size_t fi = 0; fi < cage.faceCount(); ++fi) facesToCheck[fi] = static_cast<int>(fi);
    } else {
        std::unordered_set<int> movedSet(movedVertices.begin(), movedVertices.end());
        for (size_t fi = 0; fi < cage.faceCount(); ++fi) {
            for (int vi : cage.faces()[fi]) {
                if (movedSet.count(vi)) {
                    facesToCheck.push_back(static_cast<int>(fi));
                    break;
                }
            }
        }
    }

    const auto& V = cage.vertices();
    for (int fi : facesToCheck) {
        const auto& f = cage.faces()[static_cast<size_t>(fi)];
        if (f.size() < 3ULL) continue;
        const Eigen::Vector3d curN = computeFaceNewell(V, f);
        const Eigen::Vector3d refN = hasPrev ? computeFaceNewell(prevVertices, f) : curN;

        bool bad = false;
        if (curN.squaredNorm() < 0.5) {
            bad = true;
        } else if (hasPrev && refN.squaredNorm() > 0.5 && curN.dot(refN) < 0.25) {
            bad = true;
        } else if (isQuadBowtie(V, f, hasPrev ? refN : curN)) {
            bad = true;
        } else {
            const size_t fn = f.size();
            const Eigen::Vector3d nRef = (refN.squaredNorm() > 0.5) ? refN : curN;
            for (size_t k = 0; k < fn; ++k) {
                const auto& pPrev = V[static_cast<size_t>(f[(k + fn - 1ULL) % fn])];
                const auto& pCurr = V[static_cast<size_t>(f[k])];
                const auto& pNext = V[static_cast<size_t>(f[(k + 1ULL) % fn])];
                const Eigen::Vector3d cr = (pNext - pCurr).cross(pPrev - pCurr);
                const double cl = cr.norm();
                if (cl > 1e-10 && (cr / cl).dot(nRef) < -0.05) {
                    bad = true;
                    break;
                }
            }
        }

        if (bad) {
            res.hasOneRingFold = true;
            res.invalidFaceIndices.push_back(fi);
        }
    }

    if (res.hasOneRingFold) {
        res.ok = false;
        res.diagnosticCode = "ERR_SUBD_SELF_INTERSECT";
        res.errorMessage = "ERR_SUBD_SELF_INTERSECT: 1-ring face fold or bowtie detected.";
    }
    res.checkTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

SelfIntersectionCheckResult SubDTopologyOps::checkSelfIntersection(
    const SubDCage& cage,
    const std::vector<Eigen::Vector3d>* prevVertices)
{
    const auto t0 = std::chrono::steady_clock::now();
    SelfIntersectionCheckResult res;
    if (cage.empty()) return res;

    if (prevVertices && prevVertices->size() == cage.vertexCount()) {
        res = checkOneRingFold(cage, *prevVertices, {});
    } else {
        res = checkOneRingFold(cage, {}, {});
    }

    std::unordered_set<int> badFaces(res.invalidFaceIndices.begin(), res.invalidFaceIndices.end());

    const auto& V = cage.vertices();
    struct CageTri {
        int faceIdx = -1;
        std::array<int, 3> vIds = {-1, -1, -1};
        std::array<Eigen::Vector3d, 3> pts{};
        Scan::BoundingBox3f box;
    };
    std::vector<CageTri> tris;
    std::vector<float> flatVerts;
    std::vector<float> flatNormals;
    tris.reserve(cage.faceCount() * 2ULL);
    flatVerts.reserve(cage.faceCount() * 18ULL);
    flatNormals.reserve(cage.faceCount() * 6ULL);

    for (int fi = 0; fi < static_cast<int>(cage.faceCount()); ++fi) {
        const auto& f = cage.faces()[static_cast<size_t>(fi)];
        if (f.size() < 3ULL) continue;
        for (size_t k = 1; k + 1ULL < f.size(); ++k) {
            const int ia = f[0], ib = f[k], ic = f[k + 1ULL];
            const auto& a = V[static_cast<size_t>(ia)];
            const auto& b = V[static_cast<size_t>(ib)];
            const auto& c = V[static_cast<size_t>(ic)];
            Eigen::Vector3d n = (b - a).cross(c - a);
            const double len = n.norm();
            if (len <= 1e-12) continue;
            n /= len;

            CageTri ct;
            ct.faceIdx = fi;
            ct.vIds = {ia, ib, ic};
            ct.pts = {a, b, c};
            ct.box.valid = true;
            for (int d = 0; d < 3; ++d) {
                ct.box.min[d] = static_cast<float>(std::min({a[d], b[d], c[d]}) - 1e-4);
                ct.box.max[d] = static_cast<float>(std::max({a[d], b[d], c[d]}) + 1e-4);
            }
            tris.push_back(ct);

            for (const auto& p : {a, b, c}) {
                flatVerts.push_back(static_cast<float>(p.x()));
                flatVerts.push_back(static_cast<float>(p.y()));
                flatVerts.push_back(static_cast<float>(p.z()));
            }
            flatNormals.push_back(static_cast<float>(n.x()));
            flatNormals.push_back(static_cast<float>(n.y()));
            flatNormals.push_back(static_cast<float>(n.z()));
        }
    }

    if (tris.size() >= 2ULL) {
        auto raw = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(flatVerts), std::move(flatNormals));
        Scan::ScanBvhBuildOptions bOpts;
        bOpts.forceSingleThread = true;
        auto bvh = Scan::ScanBvh::build(raw, bOpts);
        if (bvh && !bvh->empty()) {
            std::vector<uint32_t> cands;
            for (size_t i = 0; i < tris.size(); ++i) {
                cands.clear();
                bvh->queryBox(tris[i].box, cands);
                for (uint32_t j : cands) {
                    if (j <= i) continue;
                    const auto& tA = tris[i];
                    const auto& tB = tris[j];
                    if (tA.faceIdx == tB.faceIdx) continue;
                    bool sharesVert = false;
                    for (int va : tA.vIds) {
                        for (int vb : tB.vIds) {
                            if (va == vb) { sharesVert = true; break; }
                        }
                        if (sharesVert) break;
                    }
                    if (sharesVert) continue;
                    if (trianglesProperlyIntersect(tA.pts, tB.pts)) {
                        res.hasNonLocalSelfIntersect = true;
                        badFaces.insert(tA.faceIdx);
                        badFaces.insert(tB.faceIdx);
                    }
                }
            }
        }
    }

    if (res.hasOneRingFold || res.hasNonLocalSelfIntersect) {
        res.ok = false;
        res.diagnosticCode = "ERR_SUBD_SELF_INTERSECT";
        res.errorMessage = res.hasNonLocalSelfIntersect
            ? "ERR_SUBD_SELF_INTERSECT: non-local self-intersection detected."
            : "ERR_SUBD_SELF_INTERSECT: 1-ring face fold detected.";
        res.invalidFaceIndices.assign(badFaces.begin(), badFaces.end());
        std::sort(res.invalidFaceIndices.begin(), res.invalidFaceIndices.end());
    }
    res.checkTimeMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    return res;
}

} // namespace TubeCAD::SubDCore
