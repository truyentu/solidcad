// libs/TubeCAD.SurfaceBRep/src/OcctFootprintValidator.cpp
// Layer 2 headless 2D projected footprint extraction & curve completeness validation.

#include "OcctFootprintValidator.h"

#include <BRepIntCurveSurface_Inter.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <gp_Dir.hxx>
#include <gp_Lin.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <queue>
#include <unordered_set>

namespace TubeCAD::SurfaceBRep::Detail {

namespace {

constexpr double kPi = 3.14159265358979323846;

double cross2D(const Eigen::Vector2d& a, const Eigen::Vector2d& b) noexcept
{
    return a.x() * b.y() - a.y() * b.x();
}

double distSqPointToSegment2D(const Eigen::Vector2d& p,
                              const Eigen::Vector2d& a,
                              const Eigen::Vector2d& b,
                              Eigen::Vector2d* outClosest = nullptr) noexcept
{
    const Eigen::Vector2d ab = b - a;
    const double len2 = ab.squaredNorm();
    double t = 0.0;
    if (len2 > 1e-18) {
        t = std::clamp((p - a).dot(ab) / len2, 0.0, 1.0);
    }
    const Eigen::Vector2d q = a + t * ab;
    if (outClosest) *outClosest = q;
    return (p - q).squaredNorm();
}

bool pointInTriangle2D(const Eigen::Vector2d& p,
                       const Eigen::Vector2d& a,
                       const Eigen::Vector2d& b,
                       const Eigen::Vector2d& c,
                       double baryTol = -1e-9,
                       double* outU = nullptr,
                       double* outV = nullptr,
                       double* outW = nullptr) noexcept
{
    const Eigen::Vector2d v0 = b - a;
    const Eigen::Vector2d v1 = c - a;
    const Eigen::Vector2d v2 = p - a;
    const double denom = cross2D(v0, v1);
    if (std::abs(denom) <= 1e-14) return false;
    const double invD = 1.0 / denom;
    const double u = cross2D(v2, v1) * invD;
    const double v = cross2D(v0, v2) * invD;
    const double w = 1.0 - u - v;
    if (outU) *outU = u;
    if (outV) *outV = v;
    if (outW) *outW = w;
    return (u >= baryTol && v >= baryTol && w >= baryTol);
}

bool segmentsIntersect2D(const Eigen::Vector2d& a,
                         const Eigen::Vector2d& b,
                         const Eigen::Vector2d& c,
                         const Eigen::Vector2d& d) noexcept
{
    if (std::max(a.x(), b.x()) < std::min(c.x(), d.x()) - 1e-9 ||
        std::max(c.x(), d.x()) < std::min(a.x(), b.x()) - 1e-9 ||
        std::max(a.y(), b.y()) < std::min(c.y(), d.y()) - 1e-9 ||
        std::max(c.y(), d.y()) < std::min(a.y(), b.y()) - 1e-9) {
        return false;
    }
    const double d1 = cross2D(b - a, c - a);
    const double d2 = cross2D(b - a, d - a);
    const double d3 = cross2D(d - c, a - c);
    const double d4 = cross2D(d - c, b - c);
    if (((d1 > 1e-11 && d2 < -1e-11) || (d1 < -1e-11 && d2 > 1e-11)) &&
        ((d3 > 1e-11 && d4 < -1e-11) || (d3 < -1e-11 && d4 > 1e-11))) {
        return true;
    }
    constexpr double kTol2 = 1e-12;
    return distSqPointToSegment2D(c, a, b) <= kTol2 ||
           distSqPointToSegment2D(d, a, b) <= kTol2 ||
           distSqPointToSegment2D(a, c, d) <= kTol2 ||
           distSqPointToSegment2D(b, c, d) <= kTol2;
}

bool segmentIntersectsTri2D(const Eigen::Vector2d& p0,
                            const Eigen::Vector2d& p1,
                            const ProjectedTri2D& tri) noexcept
{
    const double segMinX = std::min(p0.x(), p1.x());
    const double segMaxX = std::max(p0.x(), p1.x());
    const double segMinY = std::min(p0.y(), p1.y());
    const double segMaxY = std::max(p0.y(), p1.y());
    if (segMaxX < tri.bbMin.x() - 1e-9 || segMinX > tri.bbMax.x() + 1e-9 ||
        segMaxY < tri.bbMin.y() - 1e-9 || segMinY > tri.bbMax.y() + 1e-9) {
        return false;
    }
    if (pointInTriangle2D(p0, tri.a, tri.b, tri.c) ||
        pointInTriangle2D(p1, tri.a, tri.b, tri.c)) {
        return true;
    }
    return segmentsIntersect2D(p0, p1, tri.a, tri.b) ||
           segmentsIntersect2D(p0, p1, tri.b, tri.c) ||
           segmentsIntersect2D(p0, p1, tri.c, tri.a);
}

double distSqPointToTri2D(const Eigen::Vector2d& p, const ProjectedTri2D& tri) noexcept
{
    if (pointInTriangle2D(p, tri.a, tri.b, tri.c)) return 0.0;
    const double d0 = distSqPointToSegment2D(p, tri.a, tri.b);
    const double d1 = distSqPointToSegment2D(p, tri.b, tri.c);
    const double d2 = distSqPointToSegment2D(p, tri.c, tri.a);
    return std::min({d0, d1, d2});
}

bool pointInSinglePolygon2D(const Eigen::Vector2d& p, const std::vector<Eigen::Vector2d>& pts)
{
    const size_t n = pts.size();
    if (n < 3ULL) return false;
    bool inside = false;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const Eigen::Vector2d& pi = pts[i];
        const Eigen::Vector2d& pj = pts[j];
        const bool cond = ((pi.y() > p.y()) != (pj.y() > p.y()));
        if (cond) {
            const double xInter = pj.x() + (p.y() - pj.y()) * (pi.x() - pj.x()) / (pi.y() - pj.y());
            if (p.x() < xInter) inside = !inside;
        }
    }
    return inside;
}

} // namespace

bool projectWorldPointAlongDir(const ProjectionPlaneFrame& plane,
                               const Eigen::Vector3d& projDir,
                               const Eigen::Vector3d& worldPt,
                               Eigen::Vector2d& outUv,
                               double& outW)
{
    const double denom = projDir.dot(plane.normal);
    if (std::abs(denom) < 1e-9) return false;
    const Eigen::Vector3d rel = worldPt - plane.origin;
    const double w = rel.dot(plane.normal) / denom;
    const Eigen::Vector3d onPlane = rel - w * projDir;
    outUv = Eigen::Vector2d(onPlane.dot(plane.uAxis), onPlane.dot(plane.vAxis));
    outW = w;
    return true;
}

ProjectedFootprint2D buildProjectedFootprint2D(const TopoDS_Shape& targetShape,
                                               const ProjectionPlaneFrame& plane,
                                               const Eigen::Vector3d& projDir,
                                               bool forwardOnly,
                                               double meshDeflectionMm)
{
    ProjectedFootprint2D fp;
    fp.plane = plane;
    fp.projDir = projDir;
    if (targetShape.IsNull() || !plane.isValid()) return fp;

    try {
        BRepMesh_IncrementalMesh mesher(targetShape, meshDeflectionMm, Standard_False, 0.5, Standard_True);
        mesher.Perform();
    } catch (const Standard_Failure&) {
        // Proceed with existing triangulation if any
    }

    double uMin = std::numeric_limits<double>::infinity();
    double uMax = -std::numeric_limits<double>::infinity();
    double vMin = std::numeric_limits<double>::infinity();
    double vMax = -std::numeric_limits<double>::infinity();
    double wMin = std::numeric_limits<double>::infinity();
    double wMax = -std::numeric_limits<double>::infinity();

    int faceIdx = 0;
    for (TopExp_Explorer exp(targetShape, TopAbs_FACE); exp.More(); exp.Next(), ++faceIdx) {
        const TopoDS_Face face = TopoDS::Face(exp.Current());
        fp.faces.push_back(face);

        TopLoc_Location loc;
        Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
        if (tri.IsNull() || tri->NbTriangles() == 0) continue;
        const gp_Trsf trsf = loc.Transformation();

        const int nbNodes = tri->NbNodes();
        std::vector<Eigen::Vector3d> pts3(static_cast<size_t>(nbNodes));
        std::vector<Eigen::Vector2d> pts2(static_cast<size_t>(nbNodes));
        std::vector<double> ws(static_cast<size_t>(nbNodes), 0.0);
        for (int ni = 1; ni <= nbNodes; ++ni) {
            gp_Pnt gp = tri->Node(ni);
            if (!loc.IsIdentity()) gp.Transform(trsf);
            const Eigen::Vector3d p3(gp.X(), gp.Y(), gp.Z());
            pts3[static_cast<size_t>(ni - 1)] = p3;
            Eigen::Vector2d uv;
            double w = 0.0;
            projectWorldPointAlongDir(plane, projDir, p3, uv, w);
            pts2[static_cast<size_t>(ni - 1)] = uv;
            ws[static_cast<size_t>(ni - 1)] = w;
        }

        const int nbTris = tri->NbTriangles();
        for (int ti = 1; ti <= nbTris; ++ti) {
            Standard_Integer i1 = 0, i2 = 0, i3 = 0;
            tri->Triangle(ti).Get(i1, i2, i3);
            const size_t k1 = static_cast<size_t>(i1 - 1);
            const size_t k2 = static_cast<size_t>(i2 - 1);
            const size_t k3 = static_cast<size_t>(i3 - 1);
            if (forwardOnly && ws[k1] < -1e-3 && ws[k2] < -1e-3 && ws[k3] < -1e-3) {
                continue;
            }
            ProjectedTri2D pt;
            pt.a = pts2[k1];
            pt.b = pts2[k2];
            pt.c = pts2[k3];
            pt.a3 = pts3[k1];
            pt.b3 = pts3[k2];
            pt.c3 = pts3[k3];
            pt.bbMin = pt.a.cwiseMin(pt.b).cwiseMin(pt.c);
            pt.bbMax = pt.a.cwiseMax(pt.b).cwiseMax(pt.c);
            pt.faceIndex = faceIdx;
            fp.tris.push_back(pt);

            uMin = std::min(uMin, pt.bbMin.x());
            uMax = std::max(uMax, pt.bbMax.x());
            vMin = std::min(vMin, pt.bbMin.y());
            vMax = std::max(vMax, pt.bbMax.y());
            wMin = std::min({wMin, ws[k1], ws[k2], ws[k3]});
            wMax = std::max({wMax, ws[k1], ws[k2], ws[k3]});
        }
    }

    if (fp.tris.empty() || !std::isfinite(uMin)) return fp;

    fp.uvMin = {uMin, vMin};
    fp.uvMax = {uMax, vMax};
    fp.wMin = wMin;
    fp.wMax = wMax;

    const double spanU = std::max(uMax - uMin, 1.0);
    const double spanV = std::max(vMax - vMin, 1.0);
    const double aspect = std::clamp(spanU / spanV, 0.25, 4.0);
    fp.gridNx = std::clamp(static_cast<int>(std::round(24.0 * std::sqrt(aspect))), 8, 64);
    fp.gridNy = std::clamp(static_cast<int>(std::round(24.0 / std::sqrt(aspect))), 8, 64);
    fp.cellW = spanU / static_cast<double>(fp.gridNx);
    fp.cellH = spanV / static_cast<double>(fp.gridNy);
    fp.gridCells.assign(static_cast<size_t>(fp.gridNx * fp.gridNy), {});

    for (int ti = 0; ti < static_cast<int>(fp.tris.size()); ++ti) {
        const auto& t = fp.tris[static_cast<size_t>(ti)];
        const int ix0 = std::clamp(static_cast<int>(std::floor((t.bbMin.x() - uMin) / fp.cellW)), 0, fp.gridNx - 1);
        const int ix1 = std::clamp(static_cast<int>(std::floor((t.bbMax.x() - uMin) / fp.cellW)), 0, fp.gridNx - 1);
        const int iy0 = std::clamp(static_cast<int>(std::floor((t.bbMin.y() - vMin) / fp.cellH)), 0, fp.gridNy - 1);
        const int iy1 = std::clamp(static_cast<int>(std::floor((t.bbMax.y() - vMin) / fp.cellH)), 0, fp.gridNy - 1);
        for (int iy = iy0; iy <= iy1; ++iy) {
            for (int ix = ix0; ix <= ix1; ++ix) {
                fp.gridCells[static_cast<size_t>(iy * fp.gridNx + ix)].push_back(ti);
            }
        }
    }

    fp.valid = true;
    return fp;
}

bool ProjectedFootprint2D::pointInsideOrNearFootprint(const Eigen::Vector2d& p, double marginMm) const
{
    if (!valid) return false;
    if (p.x() < uvMin.x() - marginMm || p.x() > uvMax.x() + marginMm ||
        p.y() < uvMin.y() - marginMm || p.y() > uvMax.y() + marginMm) {
        return false;
    }
    const double m2 = marginMm * marginMm;
    const int ix0 = std::clamp(static_cast<int>(std::floor((p.x() - marginMm - uvMin.x()) / cellW)), 0, gridNx - 1);
    const int ix1 = std::clamp(static_cast<int>(std::floor((p.x() + marginMm - uvMin.x()) / cellW)), 0, gridNx - 1);
    const int iy0 = std::clamp(static_cast<int>(std::floor((p.y() - marginMm - uvMin.y()) / cellH)), 0, gridNy - 1);
    const int iy1 = std::clamp(static_cast<int>(std::floor((p.y() + marginMm - uvMin.y()) / cellH)), 0, gridNy - 1);

    for (int iy = iy0; iy <= iy1; ++iy) {
        for (int ix = ix0; ix <= ix1; ++ix) {
            for (int ti : gridCells[static_cast<size_t>(iy * gridNx + ix)]) {
                const auto& t = tris[static_cast<size_t>(ti)];
                if (p.x() < t.bbMin.x() - marginMm || p.x() > t.bbMax.x() + marginMm ||
                    p.y() < t.bbMin.y() - marginMm || p.y() > t.bbMax.y() + marginMm) {
                    continue;
                }
                if (distSqPointToTri2D(p, t) <= m2) return true;
            }
        }
    }
    return false;
}

bool ProjectedFootprint2D::segmentIntersectsFootprint(const Eigen::Vector2d& p0,
                                                      const Eigen::Vector2d& p1) const
{
    if (!valid) return false;
    const double sMinX = std::min(p0.x(), p1.x());
    const double sMaxX = std::max(p0.x(), p1.x());
    const double sMinY = std::min(p0.y(), p1.y());
    const double sMaxY = std::max(p0.y(), p1.y());
    if (sMaxX < uvMin.x() - 1e-6 || sMinX > uvMax.x() + 1e-6 ||
        sMaxY < uvMin.y() - 1e-6 || sMinY > uvMax.y() + 1e-6) {
        return false;
    }

    const int ix0 = std::clamp(static_cast<int>(std::floor((sMinX - uvMin.x()) / cellW)), 0, gridNx - 1);
    const int ix1 = std::clamp(static_cast<int>(std::floor((sMaxX - uvMin.x()) / cellW)), 0, gridNx - 1);
    const int iy0 = std::clamp(static_cast<int>(std::floor((sMinY - uvMin.y()) / cellH)), 0, gridNy - 1);
    const int iy1 = std::clamp(static_cast<int>(std::floor((sMaxY - uvMin.y()) / cellH)), 0, gridNy - 1);

    for (int iy = iy0; iy <= iy1; ++iy) {
        for (int ix = ix0; ix <= ix1; ++ix) {
            for (int ti : gridCells[static_cast<size_t>(iy * gridNx + ix)]) {
                if (segmentIntersectsTri2D(p0, p1, tris[static_cast<size_t>(ti)])) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool ProjectedFootprint2D::pointTrappedInInteriorHole(const Eigen::Vector2d& p) const
{
    if (!valid) return false;
    if (p.x() <= uvMin.x() || p.x() >= uvMax.x() || p.y() <= uvMin.y() || p.y() >= uvMax.y()) {
        return false;
    }
    const double rayLen = (uvMax - uvMin).norm() + 10.0;
    // Fast path: 24 straight rays (every 15 deg) escape immediately for exterior / wide concave bays
    for (int k = 0; k < 24; ++k) {
        const double ang = static_cast<double>(k) * (kPi / 12.0);
        const Eigen::Vector2d q = p + rayLen * Eigen::Vector2d(std::cos(ang), std::sin(ang));
        if (!segmentIntersectsFootprint(p, q)) {
            return false; // Escaped cleanly to outside silhouette
        }
    }

    // Exact no-tunneling best-first grid escape search (distinguishes narrow/angled/curved open bays from closed holes)
    const double spanU = std::max(uvMax.x() - uvMin.x(), 1.0);
    const double spanV = std::max(uvMax.y() - uvMin.y(), 1.0);
    const double step = std::clamp(std::min(spanU, spanV) / 160.0, 0.75, 3.0);

    auto distToBorder = [&](const Eigen::Vector2d& q) -> double {
        return std::min({q.x() - uvMin.x(), uvMax.x() - q.x(),
                         q.y() - uvMin.y(), uvMax.y() - q.y()});
    };
    auto encodeCell = [](int gx, int gy) -> uint64_t {
        return (static_cast<uint64_t>(static_cast<uint32_t>(gx)) << 32) |
               static_cast<uint64_t>(static_cast<uint32_t>(gy));
    };

    struct Node {
        double prio;
        int gx;
        int gy;
        bool operator>(const Node& o) const noexcept { return prio > o.prio; }
    };
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> pq;
    std::unordered_set<uint64_t> visited;
    visited.reserve(1024);
    visited.insert(encodeCell(0, 0));
    pq.push({distToBorder(p), 0, 0});

    static constexpr int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static constexpr int kDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    constexpr int kMaxVisited = 12000;

    while (!pq.empty() && static_cast<int>(visited.size()) < kMaxVisited) {
        const Node cur = pq.top();
        pq.pop();
        const Eigen::Vector2d curPos = p + step * Eigen::Vector2d(cur.gx, cur.gy);

        for (int d = 0; d < 8; ++d) {
            const int nx = cur.gx + kDx[d];
            const int ny = cur.gy + kDy[d];
            const uint64_t key = encodeCell(nx, ny);
            if (visited.count(key) > 0ULL) continue;

            const Eigen::Vector2d nxtPos = p + step * Eigen::Vector2d(nx, ny);
            // Strict segment check prevents tunneling across arbitrarily thin shell walls
            if (segmentIntersectsFootprint(curPos, nxtPos)) continue;

            if (nxtPos.x() <= uvMin.x() || nxtPos.x() >= uvMax.x() ||
                nxtPos.y() <= uvMin.y() || nxtPos.y() >= uvMax.y()) {
                return false; // Found continuous exterior escape path through open bay!
            }
            visited.insert(key);
            pq.push({distToBorder(nxtPos), nx, ny});
        }
    }
    return true;
}

bool ProjectedFootprint2D::liftPointToSurface3D(const Eigen::Vector2d& p,
                                                bool forwardOnly,
                                                Eigen::Vector3d& outWorldPt) const
{
    outWorldPt = plane.toWorld(p, 0.0);
    if (!valid) return false;

    const int ix = std::clamp(static_cast<int>(std::floor((p.x() - uvMin.x()) / cellW)), 0, gridNx - 1);
    const int iy = std::clamp(static_cast<int>(std::floor((p.y() - uvMin.y()) / cellH)), 0, gridNy - 1);

    std::unordered_set<int> hitFaces;
    bool foundTriHit = false;
    double bestAbsW = std::numeric_limits<double>::infinity();
    Eigen::Vector3d bestTriPt = outWorldPt;

    for (int ti : gridCells[static_cast<size_t>(iy * gridNx + ix)]) {
        const auto& t = tris[static_cast<size_t>(ti)];
        double u = 0.0, v = 0.0, wBary = 0.0;
        if (!pointInTriangle2D(p, t.a, t.b, t.c, -1e-6, &u, &v, &wBary)) continue;
        const Eigen::Vector3d p3 = wBary * t.a3 + u * t.b3 + v * t.c3;
        Eigen::Vector2d dummyUv;
        double wCoord = 0.0;
        projectWorldPointAlongDir(plane, projDir, p3, dummyUv, wCoord);
        if (forwardOnly && wCoord < -1e-3) continue;
        if (t.faceIndex >= 0 && t.faceIndex < static_cast<int>(faces.size())) {
            hitFaces.insert(t.faceIndex);
        }
        if (std::abs(wCoord) < bestAbsW) {
            bestAbsW = std::abs(wCoord);
            bestTriPt = p3;
            foundTriHit = true;
        }
    }

    // Refine on exact OCCT B-Rep face(s) hit by the ray for sub-micron accuracy
    if (!hitFaces.empty()) {
        const Eigen::Vector3d rayOrigin = plane.toWorld(p, 0.0);
        const gp_Lin ray(gp_Pnt(rayOrigin.x(), rayOrigin.y(), rayOrigin.z()),
                         gp_Dir(projDir.x(), projDir.y(), projDir.z()));
        bool foundExact = false;
        double bestExactAbsW = std::numeric_limits<double>::infinity();
        Eigen::Vector3d bestExactPt = bestTriPt;
        try {
            for (int fIdx : hitFaces) {
                BRepIntCurveSurface_Inter inter;
                inter.Init(faces[static_cast<size_t>(fIdx)], ray, 1e-6);
                while (inter.More()) {
                    const gp_Pnt gp = inter.Pnt();
                    const Eigen::Vector3d p3(gp.X(), gp.Y(), gp.Z());
                    Eigen::Vector2d dummyUv;
                    double wCoord = 0.0;
                    projectWorldPointAlongDir(plane, projDir, p3, dummyUv, wCoord);
                    if (!forwardOnly || wCoord >= -1e-3) {
                        if (std::abs(wCoord) < bestExactAbsW) {
                            bestExactAbsW = std::abs(wCoord);
                            bestExactPt = p3;
                            foundExact = true;
                        }
                    }
                    inter.Next();
                }
            }
        } catch (const Standard_Failure&) {
            // Fall back to tessellated triangle hit
        }
        if (foundExact) {
            outWorldPt = bestExactPt;
            return true;
        }
    }

    if (foundTriHit) {
        outWorldPt = bestTriPt;
        return true;
    }
    return false;
}

} // namespace TubeCAD::SurfaceBRep::Detail
