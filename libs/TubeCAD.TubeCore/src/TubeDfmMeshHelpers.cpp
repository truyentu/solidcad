// libs/TubeCAD.TubeCore/src/TubeDfmMeshHelpers.cpp
#include "TubeDfmMeshHelpers.h"

#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <Bnd_Box.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_set>

namespace TubeCAD::TubeCore::detail {

namespace {

struct VoxelKey {
    int64_t x, y, z;
    bool operator==(const VoxelKey& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
    bool operator<(const VoxelKey& o) const noexcept { return (x != o.x) ? (x < o.x) : ((y != o.y) ? (y < o.y) : (z < o.z)); }
};

struct VoxelKeyHash {
    size_t operator()(const VoxelKey& k) const noexcept {
        return static_cast<size_t>((static_cast<uint64_t>(k.x) * 73856093ULL) ^
                                   (static_cast<uint64_t>(k.y) * 19349663ULL) ^
                                   (static_cast<uint64_t>(k.z) * 83492791ULL));
    }
};

struct EdgeKey {
    VoxelKey a, b;
    bool operator==(const EdgeKey& o) const noexcept { return a == o.a && b == o.b; }
};

struct EdgeKeyHash {
    size_t operator()(const EdgeKey& e) const noexcept {
        VoxelKeyHash vh;
        const size_t h1 = vh(e.a), h2 = vh(e.b);
        return h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2));
    }
};

inline EdgeKey makeEdgeKey(const Eigen::Vector3d& p0, const Eigen::Vector3d& p1) noexcept {
    VoxelKey a{static_cast<int64_t>(std::llround(p0.x() * 1e4)), static_cast<int64_t>(std::llround(p0.y() * 1e4)), static_cast<int64_t>(std::llround(p0.z() * 1e4))};
    VoxelKey b{static_cast<int64_t>(std::llround(p1.x() * 1e4)), static_cast<int64_t>(std::llround(p1.y() * 1e4)), static_cast<int64_t>(std::llround(p1.z() * 1e4))};
    if (b < a) std::swap(a, b);
    return {a, b};
}

Eigen::Vector3d buildPerpAxis(const Eigen::Vector3d& unitAxis)
{
    const Eigen::Vector3d ref = (std::abs(unitAxis.x()) < 0.9)
        ? Eigen::Vector3d::UnitX()
        : Eigen::Vector3d::UnitY();
    return unitAxis.cross(ref).normalized();
}

} // namespace

bool rayIntersectsTri(const Eigen::Vector3d& o, const Eigen::Vector3d& d,
                      const Eigen::Vector3d& a, const Eigen::Vector3d& b,
                      const Eigen::Vector3d& c, double& outT) noexcept
{
    const Eigen::Vector3d e1 = b - a, e2 = c - a;
    const Eigen::Vector3d pvec = d.cross(e2);
    const double det = e1.dot(pvec);
    if (std::abs(det) <= 1e-15) return false;
    const double invDet = 1.0 / det;
    const Eigen::Vector3d tvec = o - a;
    const double u = tvec.dot(pvec) * invDet;
    if (u < -1e-7 || u > 1.0 + 1e-7) return false;
    const Eigen::Vector3d qvec = tvec.cross(e1);
    const double v = d.dot(qvec) * invDet;
    if (v < -1e-7 || u + v > 1.0 + 1e-7) return false;
    const double t = e2.dot(qvec) * invDet;
    if (t <= 1e-6) return false;
    outT = t;
    return true;
}

Eigen::Vector3d closestPointOnTri(const Eigen::Vector3d& p,
                                  const Eigen::Vector3d& a,
                                  const Eigen::Vector3d& b,
                                  const Eigen::Vector3d& c) noexcept
{
    const Eigen::Vector3d ab = b - a, ac = c - a, ap = p - a;
    const double d1 = ab.dot(ap), d2 = ac.dot(ap);
    if (d1 <= 0.0 && d2 <= 0.0) return a;
    const Eigen::Vector3d bp = p - b;
    const double d3 = ab.dot(bp), d4 = ac.dot(bp);
    if (d3 >= 0.0 && d4 <= d3) return b;
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) {
        const double denom = d1 - d3;
        return a + ((std::abs(denom) > 1e-30) ? (d1 / denom) : 0.0) * ab;
    }
    const Eigen::Vector3d cp = p - c;
    const double d5 = ab.dot(cp), d6 = ac.dot(cp);
    if (d6 >= 0.0 && d5 <= d6) return c;
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) {
        const double denom = d2 - d6;
        return a + ((std::abs(denom) > 1e-30) ? (d2 / denom) : 0.0) * ac;
    }
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0) {
        const double denom = (d4 - d3) + (d5 - d6);
        return b + ((std::abs(denom) > 1e-30) ? ((d4 - d3) / denom) : 0.0) * (c - b);
    }
    const double sum = va + vb + vc;
    if (std::abs(sum) <= 1e-30) return a;
    const double invSum = 1.0 / sum;
    return a + ab * (vb * invSum) + ac * (vc * invSum);
}

void clipPolyHalfSpace(std::vector<Eigen::Vector3d>& poly,
                       const Eigen::Vector3d& origin,
                       const Eigen::Vector3d& axis,
                       double threshold,
                       bool keepGreater)
{
    if (poly.empty()) return;
    std::vector<Eigen::Vector3d> out;
    out.reserve(poly.size() + 1);
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const Eigen::Vector3d& cur = poly[i];
        const Eigen::Vector3d& nxt = poly[(i + 1) % n];
        const double sc = (cur - origin).dot(axis) - threshold;
        const double sn = (nxt - origin).dot(axis) - threshold;
        const bool inC = keepGreater ? (sc >= -1e-9) : (sc <= 1e-9);
        const bool inN = keepGreater ? (sn >= -1e-9) : (sn <= 1e-9);
        if (inC) out.push_back(cur);
        if (inC != inN && std::abs(sn - sc) > 1e-12) {
            out.push_back(cur + std::clamp(-sc / (sn - sc), 0.0, 1.0) * (nxt - cur));
        }
    }
    poly.swap(out);
}

bool edgeViolatesFrustum(const Eigen::Vector3d& eA, const Eigen::Vector3d& eB,
                         const Eigen::Vector3d& p0, const Eigen::Vector3d& axisDir,
                         double lengthMm, double r0, double r1) noexcept
{
    const Eigen::Vector3d relA = eA - p0, relB = eB - p0;
    const double tA = relA.dot(axisDir) / lengthMm;
    const double tB = relB.dot(axisDir) / lengthMm;
    const Eigen::Vector3d perpA = relA - (tA * lengthMm) * axisDir;
    const Eigen::Vector3d perpB = relB - (tB * lengthMm) * axisDir;
    const Eigen::Vector3d dPerp = perpB - perpA;
    const double rA = r0 + std::clamp(tA, 0.0, 1.0) * (r1 - r0);
    const double rB = r0 + std::clamp(tB, 0.0, 1.0) * (r1 - r0);
    const double dR = rB - rA;
    const double c2 = dPerp.squaredNorm() - dR * dR;
    const double c1 = 2.0 * (perpA.dot(dPerp) - rA * dR);
    const double c0 = perpA.squaredNorm() - rA * rA;
    auto evalF = [&](double u) { return (c2 * u + c1) * u + c0; };
    if (evalF(0.0) < 0.0 || evalF(1.0) < 0.0) return true;
    if (c2 > 1e-18) {
        const double uStar = std::clamp(-c1 / (2.0 * c2), 0.0, 1.0);
        if (evalF(uStar) < 0.0) return true;
    }
    return false;
}

Scan::QueryFilter buildDfmScanFilter(const StlClearanceContext& ctx)
{
    Scan::QueryFilter filter;
    filter.frontFacingOnly = false;
    if (ctx.cropBox.has_value() && ctx.cropBox->valid) filter.cropBox = &(*ctx.cropBox);
    if (ctx.hiddenFlags && !ctx.hiddenFlags->empty()) filter.hiddenFlags = ctx.hiddenFlags.get();
    return filter;
}

bool extractDfmShapeMesh(const TopoDS_Shape& shape,
                         double deflectionMm,
                         DfmShapeMesh& outMesh)
{
    outMesh = DfmShapeMesh{};
    if (shape.IsNull()) return false;
    try {
        BRepBuilderAPI_Copy copy(shape, Standard_True);
        if (!copy.IsDone() || copy.Shape().IsNull()) return false;
        TopoDS_Shape meshed = copy.Shape();
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
        constexpr Standard_Boolean kMeshParallel = Standard_False;
#else
        constexpr Standard_Boolean kMeshParallel = Standard_True;
#endif
        BRepMesh_IncrementalMesh mesher(meshed, deflectionMm, Standard_False, 0.5, kMeshParallel);
        if (!mesher.IsDone()) return false;

        constexpr double inf = std::numeric_limits<double>::infinity();
        Eigen::Vector3d bmin(inf, inf, inf), bmax(-inf, -inf, -inf);
        auto appendSubshapeTris = [](const TopoDS_Shape& sub, std::vector<DfmWorldTri>& sink,
                                     Eigen::Vector3d& mn, Eigen::Vector3d& mx) {
            for (TopExp_Explorer exp(sub, TopAbs_FACE); exp.More(); exp.Next()) {
                const TopoDS_Face face = TopoDS::Face(exp.Current());
                TopLoc_Location loc;
                const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
                if (tri.IsNull()) continue;
                const gp_Trsf trsf = loc.Transformation();
                const bool rev = (face.Orientation() == TopAbs_REVERSED);
                const int nbTris = tri->NbTriangles();
                for (int i = 1; i <= nbTris; ++i) {
                    int i1 = 0, i2 = 0, i3 = 0;
                    tri->Triangle(i).Get(i1, i2, i3);
                    if (rev) std::swap(i2, i3);
                    gp_Pnt p1 = tri->Node(i1), p2 = tri->Node(i2), p3 = tri->Node(i3);
                    p1.Transform(trsf); p2.Transform(trsf); p3.Transform(trsf);
                    const Eigen::Vector3d v0(p1.X(), p1.Y(), p1.Z()), v1(p2.X(), p2.Y(), p2.Z()), v2(p3.X(), p3.Y(), p3.Z());
                    const Eigen::Vector3d cross = (v1 - v0).cross(v2 - v0);
                    const double nLen = cross.norm();
                    if (!v0.allFinite() || !v1.allFinite() || !v2.allFinite() || !std::isfinite(nLen) || nLen <= 1e-10) continue;
                    mn = mn.cwiseMin(v0).cwiseMin(v1).cwiseMin(v2);
                    mx = mx.cwiseMax(v0).cwiseMax(v1).cwiseMax(v2);
                    sink.push_back({v0, v1, v2, cross / nLen});
                }
            }
        };
        appendSubshapeTris(meshed, outMesh.tris, bmin, bmax);
        if (outMesh.tris.empty()) return false;

        Eigen::Vector3d cmin(inf, inf, inf), cmax(-inf, -inf, -inf);
        for (TopExp_Explorer sExp(meshed, TopAbs_SOLID); sExp.More(); sExp.Next()) {
            const TopoDS_Shape solid = sExp.Current();
            TopTools_IndexedDataMapOfShapeListOfShape efMap;
            TopExp::MapShapesAndAncestors(solid, TopAbs_EDGE, TopAbs_FACE, efMap);
            bool hasFreeEdge = false;
            for (int e = 1; e <= efMap.Extent() && !hasFreeEdge; ++e) {
                const TopoDS_Edge edge = TopoDS::Edge(efMap.FindKey(e));
                if (!edge.IsNull() && !BRep_Tool::Degenerated(edge) && efMap(e).Extent() < 2) hasFreeEdge = true;
            }
            if (!hasFreeEdge) appendSubshapeTris(solid, outMesh.closedSolidTris, cmin, cmax);
        }
        outMesh.hasClosedSolid = !outMesh.closedSolidTris.empty();
        if (outMesh.hasClosedSolid) {
            outMesh.closedBboxMin = cmin;
            outMesh.closedBboxMax = cmax;
        }
        outMesh.bboxMin = bmin;
        outMesh.bboxMax = bmax;
        outMesh.bboxDiag = (bmax - bmin).norm();
        return true;
    } catch (const Standard_Failure&) {
        outMesh = DfmShapeMesh{};
        return false;
    }
}

void sampleDfmShapeTriangles(const std::vector<DfmWorldTri>& tris,
                             int shapeIdx,
                             double stepMm,
                             std::vector<DfmRawSample>& outSamples)
{
    const double cell = std::max(0.5, 0.6 * stepMm);
    const double invCell = 1.0 / cell;
    std::unordered_set<VoxelKey, VoxelKeyHash> seen;
    seen.reserve(tris.size() * 2 + 64);

    auto emitSample = [&](const Eigen::Vector3d& p, const Eigen::Vector3d& n) {
        const VoxelKey key{
            static_cast<int64_t>(std::llround(p.x() * invCell)),
            static_cast<int64_t>(std::llround(p.y() * invCell)),
            static_cast<int64_t>(std::llround(p.z() * invCell))};
        if (seen.insert(key).second) outSamples.push_back({p, n, shapeIdx});
    };

    for (const DfmWorldTri& t : tris) {
        emitSample(t.v0, t.normal);
        emitSample(t.v1, t.normal);
        emitSample(t.v2, t.normal);

        const Eigen::Vector3d edges[3][2] = {{t.v0, t.v1}, {t.v1, t.v2}, {t.v2, t.v0}};
        double maxLen = 0.0;
        for (int e = 0; e < 3; ++e) {
            const double len = (edges[e][1] - edges[e][0]).norm();
            maxLen = std::max(maxLen, len);
            const int segs = std::clamp(static_cast<int>(std::ceil(len / stepMm)), 1, 200);
            for (int k = 1; k < segs; ++k) {
                const double u = static_cast<double>(k) / static_cast<double>(segs);
                emitSample(edges[e][0] + u * (edges[e][1] - edges[e][0]), t.normal);
            }
        }

        const double area = 0.5 * (t.v1 - t.v0).cross(t.v2 - t.v0).norm();
        const double height = (maxLen > 1e-6) ? (2.0 * area / maxLen) : 0.0;
        if (height > stepMm) {
            const int rows = std::clamp(static_cast<int>(std::ceil(height / stepMm)), 1, 40);
            for (int r = 1; r < rows; ++r) {
                const double v = static_cast<double>(r) / static_cast<double>(rows);
                const Eigen::Vector3d left = t.v0 + v * (t.v2 - t.v0);
                const Eigen::Vector3d right = t.v1 + v * (t.v2 - t.v1);
                const int cols = std::clamp(static_cast<int>(std::ceil((right - left).norm() / stepMm)), 1, 40);
                for (int c = 1; c < cols; ++c) {
                    const double u = static_cast<double>(c) / static_cast<double>(cols);
                    emitSample(left + u * (right - left), t.normal);
                }
            }
        }
    }
}

void collectDfmShapeEdgeHits(const DfmShapeMesh& shapeMesh,
                             const StlClearanceContext& stlCtx,
                             const Scan::QueryFilter& filter,
                             std::vector<Eigen::Vector3d>& outEdgeHitsWorld)
{
    outEdgeHitsWorld.clear();
    const auto mesh = stlCtx.bvh ? stlCtx.bvh->mesh() : nullptr;
    if (!mesh || mesh->empty() || shapeMesh.tris.empty()) return;

    Scan::BoundingBox3f stlBounds = mesh->bounds();
    if (!stlBounds.valid) return;
    if (filter.cropBox && filter.cropBox->valid) {
        for (int a = 0; a < 3; ++a) {
            stlBounds.min[a] = std::max(stlBounds.min[a], filter.cropBox->min[a]);
            stlBounds.max[a] = std::min(stlBounds.max[a], filter.cropBox->max[a]);
            if (stlBounds.min[a] > stlBounds.max[a]) return;
        }
    }

    // Quick-reject whole CAD shape AABB against STL raw bounds.
    constexpr double inf = std::numeric_limits<double>::infinity();
    Eigen::Vector3d rawMin(inf, inf, inf), rawMax(-inf, -inf, -inf);
    for (int m = 0; m < 8; ++m) {
        const Eigen::Vector3d rc = stlCtx.transform.worldToRaw(Eigen::Vector3d(
            (m & 1) ? shapeMesh.bboxMax.x() : shapeMesh.bboxMin.x(),
            (m & 2) ? shapeMesh.bboxMax.y() : shapeMesh.bboxMin.y(),
            (m & 4) ? shapeMesh.bboxMax.z() : shapeMesh.bboxMin.z()));
        rawMin = rawMin.cwiseMin(rc);
        rawMax = rawMax.cwiseMax(rc);
    }
    for (int a = 0; a < 3; ++a) {
        if (rawMax[a] < static_cast<double>(stlBounds.min[a]) - 1e-3 ||
            rawMin[a] > static_cast<double>(stlBounds.max[a]) + 1e-3) return;
    }

    auto testSegment = [&](const Eigen::Vector3d& wA, const Eigen::Vector3d& wB) {
        const double worldLen = (wB - wA).norm();
        if (!std::isfinite(worldLen) || worldLen <= 1e-4) return;
        const Eigen::Vector3d rawA = stlCtx.transform.worldToRaw(wA), rawB = stlCtx.transform.worldToRaw(wB);
        for (int a = 0; a < 3; ++a) {
            if (std::max(rawA[a], rawB[a]) < static_cast<double>(stlBounds.min[a]) - 1e-4 ||
                std::min(rawA[a], rawB[a]) > static_cast<double>(stlBounds.max[a]) + 1e-4) return;
        }
        const Eigen::Vector3d deltaRaw = rawB - rawA;
        const double segLenRaw = deltaRaw.norm();
        if (!std::isfinite(segLenRaw) || segLenRaw <= 1e-6) return;
        const Eigen::Vector3d rawDir = deltaRaw / segLenRaw;
        const double epsRaw = std::max(1e-7, std::min(0.005, 0.1 * worldLen) * (segLenRaw / worldLen));
        double tCur = epsRaw;
        const double tMax = segLenRaw - epsRaw;
        for (int pass = 0; pass < 4 && tCur < tMax; ++pass) {
            Scan::RayHit hit;
            if (!stlCtx.bvh->raycast(rawA + tCur * rawDir, rawDir, hit, &filter)) break;
            const double tTotal = tCur + hit.t;
            if (tTotal > tMax) break;
            outEdgeHitsWorld.push_back(stlCtx.transform.rawToWorld(hit.position));
            tCur = tTotal + std::max(epsRaw, 1e-5 * segLenRaw);
        }
    };

    std::unordered_set<EdgeKey, EdgeKeyHash> seenEdges;
    seenEdges.reserve(shapeMesh.tris.size() * 2 + 32);
    for (const DfmWorldTri& tri : shapeMesh.tris) {
        if (seenEdges.insert(makeEdgeKey(tri.v0, tri.v1)).second) testSegment(tri.v0, tri.v1);
        if (seenEdges.insert(makeEdgeKey(tri.v1, tri.v2)).second) testSegment(tri.v1, tri.v2);
        if (seenEdges.insert(makeEdgeKey(tri.v2, tri.v0)).second) testSegment(tri.v2, tri.v0);

        const double l01 = (tri.v1 - tri.v0).norm(), l12 = (tri.v2 - tri.v1).norm(), l20 = (tri.v0 - tri.v2).norm();
        const Eigen::Vector3d *pS = &tri.v0, *p1 = &tri.v1, *p2 = &tri.v2;
        if (l20 <= l12 && l20 <= l01) { pS = &tri.v1; p1 = &tri.v2; p2 = &tri.v0; }
        else if (l01 <= l12 && l01 <= l20) { pS = &tri.v2; p1 = &tri.v0; p2 = &tri.v1; }
        const double maxLong = std::max((*p1 - *pS).norm(), (*p2 - *pS).norm());
        if (maxLong > 20.0) {
            const int slices = std::clamp(static_cast<int>(std::ceil(maxLong / 20.0)), 2, 40);
            for (int k = 1; k < slices; ++k) {
                const double u = static_cast<double>(k) / static_cast<double>(slices);
                testSegment(*pS + u * (*p1 - *pS), *pS + u * (*p2 - *pS));
            }
        }
    }
}

DfmWallSpans computeDfmWallSpansMm(const DfmShapeMesh& shapeMesh,
                                   const Eigen::Vector3d& p,
                                   const Eigen::Vector3d& inwardDir)
{
    struct Hit { double t; double nd; };
    std::vector<Hit> hits;
    hits.reserve(8);
    const double maxSpan = shapeMesh.maxSpanMm();
    const Eigen::Vector3d rayO = p + 0.02 * inwardDir;
    for (const DfmWorldTri& tri : shapeMesh.tris) {
        double t = 0.0;
        if (rayIntersectsTri(rayO, inwardDir, tri.v0, tri.v1, tri.v2, t) && (t + 0.02) <= maxSpan) {
            hits.push_back({t + 0.02, tri.normal.dot(inwardDir)});
        }
    }
    if (hits.empty()) return {};
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.t < b.t; });

    DfmWallSpans spans;
    size_t idx = 0;
    for (; idx < hits.size(); ++idx) {
        if (hits[idx].t > 0.05 && hits[idx].nd > 1e-2) {
            spans.firstExit = hits[idx].t;
            ++idx;
            break;
        }
    }
    if (spans.firstExit <= 0.0) return {};

    for (size_t j = idx; j < hits.size(); ++j) {
        if (hits[j].t > spans.firstExit + 0.05 && hits[j].nd < -1e-2) {
            for (size_t k = j + 1; k < hits.size(); ++k) {
                if (hits[k].t > hits[j].t + 0.05 && hits[k].nd > 1e-2) {
                    spans.secondExit = hits[k].t;
                    return spans;
                }
            }
            break;
        }
    }
    return spans;
}

bool tigFrustumHitsStl(const Eigen::Vector3d& weldPt,
                       const Eigen::Vector3d& dir,
                       const TigTorchSpec& spec,
                       const StlClearanceContext& stlCtx,
                       const Scan::QueryFilter& filter)
{
    const double L = spec.handleLengthMm - spec.cupStandoffMm;
    const double r0 = 0.5 * spec.cupDiameterMm;
    const double r1 = 0.5 * spec.handleDiameterMm;
    const Eigen::Vector3d p0 = weldPt + spec.cupStandoffMm * dir;
    const Eigen::Vector3d p1 = weldPt + spec.handleLengthMm * dir;

    const Eigen::Vector3d u1 = buildPerpAxis(dir);
    const Eigen::Vector3d u2 = dir.cross(u1).normalized();
    const double boxR = std::max(r0, r1) + 4.0;

    Scan::BoundingBox3f rawBox;
    rawBox.min[0] = rawBox.min[1] = rawBox.min[2] = std::numeric_limits<float>::infinity();
    rawBox.max[0] = rawBox.max[1] = rawBox.max[2] = -std::numeric_limits<float>::infinity();
    rawBox.valid = true;

    for (int endIdx = 0; endIdx < 2; ++endIdx) {
        const Eigen::Vector3d base = (endIdx == 0) ? p0 : p1;
        for (int s1 = -1; s1 <= 1; s1 += 2) {
            for (int s2 = -1; s2 <= 1; s2 += 2) {
                const Eigen::Vector3d rc = stlCtx.transform.worldToRaw(base + (s1 * boxR) * u1 + (s2 * boxR) * u2);
                for (int a = 0; a < 3; ++a) {
                    const float v = static_cast<float>(rc[a]);
                    if (v < rawBox.min[a]) rawBox.min[a] = v;
                    if (v > rawBox.max[a]) rawBox.max[a] = v;
                }
            }
        }
    }
    for (int a = 0; a < 3; ++a) { rawBox.min[a] -= 1e-3f; rawBox.max[a] += 1e-3f; }

    std::vector<uint32_t> hitTris;
    stlCtx.bvh->queryBox(rawBox, hitTris, &filter);
    const auto bvhMesh = stlCtx.bvh->mesh();
    if (!bvhMesh || bvhMesh->empty()) return false;
    const float* verts = bvhMesh->vertexData();

    std::vector<Eigen::Vector3d> poly;
    poly.reserve(6);
    for (uint32_t triIdx : hitTris) {
        const float* vp = verts + static_cast<size_t>(triIdx) * 9ULL;
        poly.clear();
        poly.push_back(stlCtx.transform.rawToWorld(Eigen::Vector3d(vp[0], vp[1], vp[2])));
        poly.push_back(stlCtx.transform.rawToWorld(Eigen::Vector3d(vp[3], vp[4], vp[5])));
        poly.push_back(stlCtx.transform.rawToWorld(Eigen::Vector3d(vp[6], vp[7], vp[8])));
        clipPolyHalfSpace(poly, weldPt, dir, spec.cupStandoffMm, true);
        clipPolyHalfSpace(poly, weldPt, dir, spec.handleLengthMm, false);
        if (poly.size() < 3) continue;

        for (size_t k = 1; k + 1 < poly.size(); ++k) {
            const Eigen::Vector3d& a = poly[0], &b = poly[k], &c = poly[k + 1];
            double hitT = 0.0;
            if (rayIntersectsTri(p0, dir, a, b, c, hitT) && hitT <= L) return true;
            if (edgeViolatesFrustum(a, b, p0, dir, L, r0, r1) ||
                edgeViolatesFrustum(b, c, p0, dir, L, r0, r1) ||
                edgeViolatesFrustum(c, a, p0, dir, L, r0, r1)) {
                return true;
            }
            for (int s = 0; s <= 4; ++s) {
                const double t = 0.25 * static_cast<double>(s);
                const Eigen::Vector3d axisPt = p0 + (t * L) * dir;
                const Eigen::Vector3d q = closestPointOnTri(axisPt, a, b, c);
                const double rHere = r0 + t * (r1 - r0);
                if ((q - axisPt).squaredNorm() < rHere * rHere) return true;
            }
        }
    }
    return false;
}

} // namespace TubeCAD::TubeCore::detail
