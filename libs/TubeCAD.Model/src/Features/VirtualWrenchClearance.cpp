// libs/TubeCAD.Model/src/Features/VirtualWrenchClearance.cpp
#include <TubeCAD/Model/Features/HoleWizardFeature.h>

#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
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
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::Model {

namespace {

Eigen::Vector3d buildPerpAxis(const Eigen::Vector3d& unitAxis)
{
    const Eigen::Vector3d ref = (std::abs(unitAxis.x()) < 0.9)
        ? Eigen::Vector3d(1.0, 0.0, 0.0)
        : Eigen::Vector3d(0.0, 1.0, 0.0);
    return unitAxis.cross(ref).normalized();
}

Eigen::Vector3d closestPointOnTriangle(const Eigen::Vector3d& p,
                                       const Eigen::Vector3d& a,
                                       const Eigen::Vector3d& b,
                                       const Eigen::Vector3d& c)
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

double segmentToSegmentDistSq(const Eigen::Vector3d& p1, const Eigen::Vector3d& q1,
                              const Eigen::Vector3d& p2, const Eigen::Vector3d& q2)
{
    const Eigen::Vector3d d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    const double a = d1.squaredNorm(), e = d2.squaredNorm(), f = d2.dot(r);
    double s = 0.0, t = 0.0;

    if (a <= 1e-24 && e <= 1e-24) return r.squaredNorm();
    if (a <= 1e-24) {
        t = std::clamp(f / e, 0.0, 1.0);
    } else {
        const double c = d1.dot(r);
        if (e <= 1e-24) {
            s = std::clamp(-c / a, 0.0, 1.0);
        } else {
            const double b = d1.dot(d2);
            const double denom = a * e - b * b;
            s = (denom > 1e-24) ? std::clamp((b * f - c * e) / denom, 0.0, 1.0) : 0.0;
            t = (b * s + f) / e;
            if (t < 0.0) {
                t = 0.0;
                s = std::clamp(-c / a, 0.0, 1.0);
            } else if (t > 1.0) {
                t = 1.0;
                s = std::clamp((b - c) / a, 0.0, 1.0);
            }
        }
    }
    return ((p1 + d1 * s) - (p2 + d2 * t)).squaredNorm();
}

bool segmentIntersectsTriangle(const Eigen::Vector3d& p0, const Eigen::Vector3d& p1,
                               const Eigen::Vector3d& a, const Eigen::Vector3d& b,
                               const Eigen::Vector3d& c)
{
    const Eigen::Vector3d dir = p1 - p0, e1 = b - a, e2 = c - a;
    const Eigen::Vector3d pvec = dir.cross(e2);
    const double det = e1.dot(pvec);
    if (std::abs(det) <= 1e-18) return false;
    const double invDet = 1.0 / det;
    const Eigen::Vector3d tvec = p0 - a;
    const double u = tvec.dot(pvec) * invDet;
    if (u < -1e-9 || u > 1.0 + 1e-9) return false;
    const Eigen::Vector3d qvec = tvec.cross(e1);
    const double v = dir.dot(qvec) * invDet;
    if (v < -1e-9 || u + v > 1.0 + 1e-9) return false;
    const double t = e2.dot(qvec) * invDet;
    return t >= -1e-9 && t <= 1.0 + 1e-9;
}

double segmentToTriangleDist(const Eigen::Vector3d& p0, const Eigen::Vector3d& p1,
                             const Eigen::Vector3d& a, const Eigen::Vector3d& b,
                             const Eigen::Vector3d& c)
{
    if (segmentIntersectsTriangle(p0, p1, a, b, c)) return 0.0;
    double bestSq = (closestPointOnTriangle(p0, a, b, c) - p0).squaredNorm();
    bestSq = std::min(bestSq, (closestPointOnTriangle(p1, a, b, c) - p1).squaredNorm());
    bestSq = std::min(bestSq, segmentToSegmentDistSq(p0, p1, a, b));
    bestSq = std::min(bestSq, segmentToSegmentDistSq(p0, p1, b, c));
    bestSq = std::min(bestSq, segmentToSegmentDistSq(p0, p1, c, a));
    return std::sqrt(std::max(0.0, bestSq));
}

void clipPolygonHalfSpace(std::vector<Eigen::Vector3d>& poly,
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
            const double alpha = std::clamp(-sc / (sn - sc), 0.0, 1.0);
            out.push_back(cur + alpha * (nxt - cur));
        }
    }
    poly.swap(out);
}

} // namespace

WrenchClearanceReport VirtualWrenchClearanceChecker::check(
    const Eigen::Vector3d& entryPointWorld,
    const Eigen::Vector3d& outwardAxisWorld,
    double socketRadiusMm,
    double socketLengthMm,
    const StlExtrudeTarget* stlTarget,
    const std::vector<TopoDS_Shape>& otherBodies)
{
    WrenchClearanceReport report;
    report.socketRadiusMm = socketRadiusMm;
    report.socketLengthMm = socketLengthMm;

    const double axisLen = outwardAxisWorld.norm();
    if (!entryPointWorld.allFinite() || !outwardAxisWorld.allFinite() ||
        !std::isfinite(axisLen) || axisLen <= 1e-9 ||
        !std::isfinite(socketRadiusMm) || socketRadiusMm <= 1e-3 ||
        !std::isfinite(socketLengthMm) || socketLengthMm <= 1.1) {
        report.clear = false;
        report.diagnosticMessage = QStringLiteral("Invalid wrench clearance query parameters");
        return report;
    }

    const Eigen::Vector3d uOut = outwardAxisWorld / axisLen;
    constexpr double kFlangeOffsetMm = 1.0;
    const Eigen::Vector3d p0 = entryPointWorld + kFlangeOffsetMm * uOut;
    const Eigen::Vector3d p1 = entryPointWorld + socketLengthMm * uOut;

    if (stlTarget && stlTarget->isValid()) {
        const Eigen::Vector3d u1 = buildPerpAxis(uOut);
        const Eigen::Vector3d u2 = uOut.cross(u1).normalized();
        const double boxR = socketRadiusMm + 25.0;

        Scan::BoundingBox3f rawBox;
        rawBox.min[0] = rawBox.min[1] = rawBox.min[2] = std::numeric_limits<float>::infinity();
        rawBox.max[0] = rawBox.max[1] = rawBox.max[2] = -std::numeric_limits<float>::infinity();
        rawBox.valid = true;

        for (int endIdx = 0; endIdx < 2; ++endIdx) {
            const Eigen::Vector3d base = (endIdx == 0) ? p0 : p1;
            for (int s1 = -1; s1 <= 1; s1 += 2) {
                for (int s2 = -1; s2 <= 1; s2 += 2) {
                    const Eigen::Vector3d wCorner = base + (s1 * boxR) * u1 + (s2 * boxR) * u2;
                    const Eigen::Vector3d rCorner = stlTarget->transform.worldToRaw(wCorner);
                    for (int a = 0; a < 3; ++a) {
                        const float v = static_cast<float>(rCorner[a]);
                        if (v < rawBox.min[a]) rawBox.min[a] = v;
                        if (v > rawBox.max[a]) rawBox.max[a] = v;
                    }
                }
            }
        }
        for (int a = 0; a < 3; ++a) {
            rawBox.min[a] -= 1e-3f;
            rawBox.max[a] += 1e-3f;
        }

        Scan::QueryFilter filter;
        filter.frontFacingOnly = false;
        if (stlTarget->cropBox.has_value() && stlTarget->cropBox->valid) {
            filter.cropBox = &(*stlTarget->cropBox);
        }
        if (stlTarget->hiddenFlags && !stlTarget->hiddenFlags->empty()) {
            filter.hiddenFlags = stlTarget->hiddenFlags.get();
        }

        std::vector<uint32_t> hitTris;
        stlTarget->bvh->queryBox(rawBox, hitTris, &filter);
        const float* verts = stlTarget->rawMesh->vertexData();

        std::vector<Eigen::Vector3d> poly;
        poly.reserve(6);
        for (uint32_t triIdx : hitTris) {
            const float* vp = verts + static_cast<size_t>(triIdx) * 9ULL;
            const Eigen::Vector3d w0 = stlTarget->transform.rawToWorld(Eigen::Vector3d(vp[0], vp[1], vp[2]));
            const Eigen::Vector3d w1 = stlTarget->transform.rawToWorld(Eigen::Vector3d(vp[3], vp[4], vp[5]));
            const Eigen::Vector3d w2 = stlTarget->transform.rawToWorld(Eigen::Vector3d(vp[6], vp[7], vp[8]));

            poly.clear();
            poly.push_back(w0);
            poly.push_back(w1);
            poly.push_back(w2);
            clipPolygonHalfSpace(poly, entryPointWorld, uOut, kFlangeOffsetMm, true);
            clipPolygonHalfSpace(poly, entryPointWorld, uOut, socketLengthMm, false);
            if (poly.size() < 3) continue;

            for (size_t k = 1; k + 1 < poly.size(); ++k) {
                const double dist = segmentToTriangleDist(p0, p1, poly[0], poly[k], poly[k + 1]);
                const double clearance = dist - socketRadiusMm;
                if (clearance < report.minStlClearanceMm) report.minStlClearanceMm = clearance;
                if (clearance < 0.0) report.stlCollision = true;
            }
        }
    }

    if (!otherBodies.empty()) {
        Eigen::Vector3d sMin, sMax;
        for (int a = 0; a < 3; ++a) {
            const double perpScale = std::sqrt(std::max(0.0, 1.0 - uOut[a] * uOut[a]));
            const double ext = socketRadiusMm * perpScale;
            sMin[a] = std::min(p0[a], p1[a]) - ext;
            sMax[a] = std::max(p0[a], p1[a]) + ext;
        }
        const Eigen::Vector3d qMin = sMin.array() - 2.5;
        const Eigen::Vector3d qMax = sMax.array() + 2.5;

        try {
            TopoDS_Shape lazySocketSolid;
            std::vector<Eigen::Vector3d> poly;
            poly.reserve(6);

            for (const TopoDS_Shape& other : otherBodies) {
                if (other.IsNull()) continue;
                Bnd_Box otherBox;
                BRepBndLib::Add(other, otherBox);
                if (!otherBox.IsVoid()) {
                    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
                    otherBox.Get(x0, y0, z0, x1, y1, z1);
                    const double dx = std::max({0.0, sMin.x() - x1, x0 - sMax.x()});
                    const double dy = std::max({0.0, sMin.y() - y1, y0 - sMax.y()});
                    const double dz = std::max({0.0, sMin.z() - z1, z0 - sMax.z()});
                    const double aabbDist = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (std::isfinite(aabbDist) && aabbDist > 2.0) {
                        if (aabbDist < report.minBodyClearanceMm) report.minBodyClearanceMm = aabbDist;
                        continue;
                    }
                }

                // Fast analytical slab-clipped triangle clearance (reuses existing Poly_Triangulation <= 0.25 mm if present)
                bool hasFaces = false;
                bool allMeshed = true;
                for (TopExp_Explorer fExp(other, TopAbs_FACE); fExp.More(); fExp.Next()) {
                    hasFaces = true;
                    TopLoc_Location loc;
                    const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(TopoDS::Face(fExp.Current()), loc);
                    if (tri.IsNull() || tri->Deflection() > 0.25) {
                        allMeshed = false;
                        break;
                    }
                }

                TopoDS_Shape meshSrc = other;
                bool meshReady = hasFaces && allMeshed;
                if (hasFaces && !allMeshed) {
                    BRepBuilderAPI_Copy copy(other, Standard_True);
                    if (copy.IsDone() && !copy.Shape().IsNull()) {
                        meshSrc = copy.Shape();
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
                        constexpr Standard_Boolean kMeshParallel = Standard_False;
#else
                        constexpr Standard_Boolean kMeshParallel = Standard_True;
#endif
                        BRepMesh_IncrementalMesh mesher(meshSrc, 0.10, Standard_False, 0.5, kMeshParallel);
                        meshReady = mesher.IsDone();
                    }
                }

                if (meshReady) {
                    struct WorldTri { Eigen::Vector3d v0, v1, v2, n; };
                    constexpr double inf = std::numeric_limits<double>::infinity();
                    int validTriCount = 0;
                    double minShapeGap = inf;
                    bool shapeCollided = false;

                    for (TopExp_Explorer fExp(meshSrc, TopAbs_FACE); fExp.More(); fExp.Next()) {
                        const TopoDS_Face face = TopoDS::Face(fExp.Current());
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
                            gp_Pnt a = tri->Node(i1), b = tri->Node(i2), c = tri->Node(i3);
                            a.Transform(trsf); b.Transform(trsf); c.Transform(trsf);
                            const Eigen::Vector3d v0(a.X(), a.Y(), a.Z()), v1(b.X(), b.Y(), b.Z()), v2(c.X(), c.Y(), c.Z());
                            const Eigen::Vector3d cr = (v1 - v0).cross(v2 - v0);
                            const double nLen = cr.norm();
                            if (!v0.allFinite() || !v1.allFinite() || !v2.allFinite() || !std::isfinite(nLen) || nLen <= 1e-10) continue;
                            ++validTriCount;
                            if (std::max({v0.x(), v1.x(), v2.x()}) < qMin.x() || std::min({v0.x(), v1.x(), v2.x()}) > qMax.x() ||
                                std::max({v0.y(), v1.y(), v2.y()}) < qMin.y() || std::min({v0.y(), v1.y(), v2.y()}) > qMax.y() ||
                                std::max({v0.z(), v1.z(), v2.z()}) < qMin.z() || std::min({v0.z(), v1.z(), v2.z()}) > qMax.z()) {
                                continue;
                            }
                            poly.assign({v0, v1, v2});
                            clipPolygonHalfSpace(poly, entryPointWorld, uOut, kFlangeOffsetMm - 0.10, true);
                            clipPolygonHalfSpace(poly, entryPointWorld, uOut, socketLengthMm + 0.10, false);
                            if (poly.size() < 3) continue;
                            for (size_t k = 1; k + 1 < poly.size(); ++k) {
                                const double dist = segmentToTriangleDist(p0, p1, poly[0], poly[k], poly[k + 1]);
                                const double gap = std::max(0.0, dist - socketRadiusMm);
                                if (gap < minShapeGap) minShapeGap = gap;
                                if (dist < socketRadiusMm + 0.12) shapeCollided = true;
                            }
                        }
                    }

                    if (validTriCount > 0) {
                        if (!shapeCollided && TopExp_Explorer(meshSrc, TopAbs_SOLID).More()) {
                            std::vector<WorldTri> enclosedTris;
                            Eigen::Vector3d mMin(inf, inf, inf), mMax(-inf, -inf, -inf);
                            for (TopExp_Explorer sExp(meshSrc, TopAbs_SOLID); sExp.More(); sExp.Next()) {
                                const TopoDS_Shape solid = sExp.Current();
                                TopTools_IndexedDataMapOfShapeListOfShape efMap;
                                TopExp::MapShapesAndAncestors(solid, TopAbs_EDGE, TopAbs_FACE, efMap);
                                bool closedSolid = true;
                                for (int e = 1; e <= efMap.Extent() && closedSolid; ++e) {
                                    const TopoDS_Edge edge = TopoDS::Edge(efMap.FindKey(e));
                                    if (!edge.IsNull() && !BRep_Tool::Degenerated(edge) && efMap(e).Extent() < 2) closedSolid = false;
                                }
                                if (!closedSolid) continue;
                                for (TopExp_Explorer fExp(solid, TopAbs_FACE); fExp.More(); fExp.Next()) {
                                    const TopoDS_Face face = TopoDS::Face(fExp.Current());
                                    TopLoc_Location loc;
                                    const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(face, loc);
                                    if (tri.IsNull()) continue;
                                    const gp_Trsf trsf = loc.Transformation();
                                    const bool rev = (face.Orientation() == TopAbs_REVERSED);
                                    for (int i = 1; i <= tri->NbTriangles(); ++i) {
                                        int i1 = 0, i2 = 0, i3 = 0;
                                        tri->Triangle(i).Get(i1, i2, i3);
                                        if (rev) std::swap(i2, i3);
                                        gp_Pnt a = tri->Node(i1), b = tri->Node(i2), c = tri->Node(i3);
                                        a.Transform(trsf); b.Transform(trsf); c.Transform(trsf);
                                        const Eigen::Vector3d v0(a.X(), a.Y(), a.Z()), v1(b.X(), b.Y(), b.Z()), v2(c.X(), c.Y(), c.Z());
                                        const Eigen::Vector3d cr = (v1 - v0).cross(v2 - v0);
                                        const double nLen = cr.norm();
                                        if (!v0.allFinite() || !v1.allFinite() || !v2.allFinite() || !std::isfinite(nLen) || nLen <= 1e-10) continue;
                                        mMin = mMin.cwiseMin(v0).cwiseMin(v1).cwiseMin(v2);
                                        mMax = mMax.cwiseMax(v0).cwiseMax(v1).cwiseMax(v2);
                                        enclosedTris.push_back({v0, v1, v2, cr / nLen});
                                    }
                                }
                            }
                            if (!enclosedTris.empty() &&
                                (p0.array() > mMin.array() + 1e-4).all() && (p0.array() < mMax.array() - 1e-4).all() &&
                                (p1.array() > mMin.array() + 1e-4).all() && (p1.array() < mMax.array() - 1e-4).all()) {
                                const Eigen::Vector3d pAxis1 = buildPerpAxis(uOut);
                                const Eigen::Vector3d pAxis2 = uOut.cross(pAxis1).normalized();
                                const std::array<Eigen::Vector3d, 6> dirs = {uOut, -uOut, pAxis1, -pAxis1, pAxis2, -pAxis2};
                                const double maxRayLen = (mMax - mMin).norm() + 10.0;
                                int outVotes = 0, inVotes = 0;
                                bool escaped = false;
                                for (const Eigen::Vector3d& rd : dirs) {
                                    double bestT = inf;
                                    const Eigen::Vector3d farPt = p0 + maxRayLen * rd;
                                    for (const WorldTri& wt : enclosedTris) {
                                        if (!segmentIntersectsTriangle(p0 + 1e-5 * rd, farPt, wt.v0, wt.v1, wt.v2)) continue;
                                        const double denom = wt.n.dot(rd);
                                        if (std::abs(denom) <= 1e-12) continue;
                                        const double t = (wt.v0 - p0).dot(wt.n) / denom;
                                        if (t > 1e-5 && t < bestT) bestT = t;
                                    }
                                    if (!std::isfinite(bestT)) { escaped = true; break; }
                                    double minNd = inf;
                                    for (const WorldTri& wt : enclosedTris) {
                                        const double denom = wt.n.dot(rd);
                                        if (std::abs(denom) <= 1e-12) continue;
                                        const double t = (wt.v0 - p0).dot(wt.n) / denom;
                                        if (t > 1e-5 && t <= bestT + 1e-4 &&
                                            segmentIntersectsTriangle(p0 + 1e-5 * rd, p0 + (bestT + 1e-3) * rd, wt.v0, wt.v1, wt.v2)) {
                                            minNd = std::min(minNd, denom);
                                        }
                                    }
                                    if (minNd < -1e-2) { ++inVotes; break; }
                                    if (minNd > 1e-2) ++outVotes;
                                }
                                if (!escaped && inVotes == 0 && outVotes >= 5) {
                                    minShapeGap = 0.0;
                                    shapeCollided = true;
                                }
                            }
                        }
                        if (minShapeGap < report.minBodyClearanceMm) report.minBodyClearanceMm = minShapeGap;
                        if (shapeCollided) report.bodyCollision = true;
                        continue;
                    }
                }

                // Fallback for non-face shapes (wire/edge/vertex obstacles)
                if (lazySocketSolid.IsNull()) {
                    const gp_Ax2 ax2(gp_Pnt(p0.x(), p0.y(), p0.z()), gp_Dir(uOut.x(), uOut.y(), uOut.z()));
                    BRepPrimAPI_MakeCylinder makeSocket(ax2, socketRadiusMm, socketLengthMm - kFlangeOffsetMm);
                    makeSocket.Build();
                    if (!makeSocket.IsDone() || makeSocket.Shape().IsNull()) {
                        report.bodyCollision = true;
                        report.clear = false;
                        report.diagnosticMessage = QStringLiteral("COLLISION: Failed to build virtual wrench socket solid");
                        break;
                    }
                    lazySocketSolid = makeSocket.Shape();
                }
                BRepExtrema_DistShapeShape distCalc(lazySocketSolid, other);
                if (!distCalc.IsDone() || distCalc.NbSolution() <= 0 || !std::isfinite(distCalc.Value())) {
                    report.bodyCollision = true;
                    report.clear = false;
                    report.diagnosticMessage = QStringLiteral("COLLISION: Wrench clearance distance check failed");
                    continue;
                }
                const double d = distCalc.Value();
                if (d < report.minBodyClearanceMm) report.minBodyClearanceMm = d;
                if (d < 0.1) report.bodyCollision = true;
            }
        } catch (const Standard_Failure& e) {
            report.bodyCollision = true;
            report.diagnosticMessage = QStringLiteral("Wrench clearance OCCT error: %1").arg(e.GetMessageString());
        }
    }

    report.clear = !report.stlCollision && !report.bodyCollision;
    if (report.diagnosticMessage.isEmpty()) {
        if (report.clear) {
            report.diagnosticMessage = QStringLiteral("Clear (socket R=%1 mm, L=%2 mm)")
                .arg(socketRadiusMm, 0, 'f', 1).arg(socketLengthMm, 0, 'f', 0);
        } else if (report.stlCollision && report.bodyCollision) {
            report.diagnosticMessage = QStringLiteral("COLLISION: Wrench blocked by STL (%1 mm) and solid body (%2 mm)")
                .arg(report.minStlClearanceMm, 0, 'f', 2).arg(report.minBodyClearanceMm, 0, 'f', 2);
        } else if (report.stlCollision) {
            report.diagnosticMessage = QStringLiteral("COLLISION: Wrench blocked by STL scan (clearance %1 mm)")
                .arg(report.minStlClearanceMm, 0, 'f', 2);
        } else {
            report.diagnosticMessage = QStringLiteral("COLLISION: Wrench blocked by adjacent solid body (gap %1 mm)")
                .arg(report.minBodyClearanceMm, 0, 'f', 2);
        }
    }
    return report;
}

} // namespace TubeCAD::Model
