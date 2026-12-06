// libs/TubeCAD.Model/src/Features/ReferenceDatumAxisPointSolver.cpp
// Layer 2 pure math & OCCT B-Rep solver for parametric Reference Axis (5 modes) and Reference Point (6 modes).
#include <TubeCAD/Model/Features/ReferenceDatumSolver.h>

#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>

#include <BRepAdaptor_Curve.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Geometry>
#include <Eigen/LU>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace {

Eigen::Vector3d planeNormal(const Geometry::Plane& pl)
{
    return Eigen::Vector3d(pl.normal().x(), pl.normal().y(), pl.normal().z()).normalized();
}

Eigen::Vector3d planeOrigin(const Geometry::Plane& pl)
{
    return Eigen::Vector3d(pl.origin().x(), pl.origin().y(), pl.origin().z());
}

bool intersectTwoPlanes(
    const Geometry::Plane& p1, const Geometry::Plane& p2,
    Eigen::Vector3d& outOrigin, Eigen::Vector3d& outDir)
{
    const Eigen::Vector3d n1 = planeNormal(p1), n2 = planeNormal(p2);
    const Eigen::Vector3d d = n1.cross(n2);
    const double dNorm = d.norm();
    if (dNorm < 1e-5) return false;
    outDir = d / dNorm;
    const double d1 = n1.dot(planeOrigin(p1));
    const double d2 = n2.dot(planeOrigin(p2));
    const Eigen::Vector3d p0 = ((d1 * n2 - d2 * n1).cross(outDir)) / (-dNorm);
    const Eigen::Vector3d mid = 0.5 * (planeOrigin(p1) + planeOrigin(p2));
    outOrigin = p0 + outDir * (mid - p0).dot(outDir);
    return outOrigin.allFinite() && outDir.allFinite();
}

bool intersectThreePlanes(
    const Geometry::Plane& p1, const Geometry::Plane& p2, const Geometry::Plane& p3,
    Eigen::Vector3d& outPt)
{
    Eigen::Matrix3d A;
    A.row(0) = planeNormal(p1).transpose();
    A.row(1) = planeNormal(p2).transpose();
    A.row(2) = planeNormal(p3).transpose();
    if (std::abs(A.determinant()) < 1e-6) return false;
    const Eigen::Vector3d b(
        planeNormal(p1).dot(planeOrigin(p1)),
        planeNormal(p2).dot(planeOrigin(p2)),
        planeNormal(p3).dot(planeOrigin(p3)));
    outPt = A.fullPivLu().solve(b);
    return outPt.allFinite();
}

bool sampleCurveAtPercent(const TopoDS_Edge& edge, double pct01, Eigen::Vector3d& outPt)
{
    try {
        BRepAdaptor_Curve curve(edge);
        const double u0 = curve.FirstParameter(), u1 = curve.LastParameter();
        if (!std::isfinite(u0) || !std::isfinite(u1) || std::abs(u1 - u0) <= 1e-9) return false;
        const double totalLen = GCPnts_AbscissaPoint::Length(curve);
        if (std::isfinite(totalLen) && totalLen > 1e-6) {
            const double targetLen = std::clamp(pct01, 0.0, 1.0) * totalLen;
            GCPnts_AbscissaPoint ab(curve, targetLen, u0);
            if (ab.IsDone()) {
                const gp_Pnt p = curve.Value(ab.Parameter());
                outPt = {p.X(), p.Y(), p.Z()};
                return true;
            }
        }
        const gp_Pnt p = curve.Value(u0 + std::clamp(pct01, 0.0, 1.0) * (u1 - u0));
        outPt = {p.X(), p.Y(), p.Z()};
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

} // namespace

DatumAxisSolveResult ReferenceDatumSolver::solveAxis(
    RefAxisMode mode,
    const std::vector<DatumRefInput>& rawRefs,
    const PartDocument* doc)
{
    DatumAxisSolveResult res;
    std::vector<DatumRefInput> refs;
    for (const auto& r : rawRefs) {
        if (!r.isValid()) continue;
        DatumRefInput live;
        if (!resolveRefLive(r, doc, live, res.danglingTopoRef, res.errorMessage)) return res;
        refs.push_back(std::move(live));
    }

    if (mode == RefAxisMode::CylindricalOrConicalFace) {
        for (const auto& r : refs) {
            if (r.kind == DatumRefKind::CylindricalFace || r.kind == DatumRefKind::ConicalFace) {
                if (r.axisDir.norm() <= 1e-6) continue;
                res.ok = true;
                res.origin = r.point1;
                res.unitDir = r.axisDir.normalized();
                res.spanLengthMm = 120.0;
                return res;
            }
        }
        res.errorMessage = QStringLiteral("Select a cylindrical or conical B-Rep face / tube.");
        return res;
    }

    if (mode == RefAxisMode::TwoPlanes) {
        std::vector<Geometry::Plane> pls;
        for (const auto& r : refs) {
            if (r.kind == DatumRefKind::PlanarFace || r.kind == DatumRefKind::ReferencePlane) pls.push_back(r.plane);
        }
        if (pls.size() < 2) { res.errorMessage = QStringLiteral("Two Planes mode requires 2 non-parallel planes."); return res; }
        if (!intersectTwoPlanes(pls[0], pls[1], res.origin, res.unitDir)) {
            res.errorMessage = QStringLiteral("ERR_REF_PARALLEL_PLANES: Selected planes are parallel; intersection axis is undefined.");
            return res;
        }
        res.ok = true;
        res.spanLengthMm = 140.0;
        return res;
    }

    if (mode == RefAxisMode::LinearEdge) {
        for (const auto& r : refs) {
            if (r.kind == DatumRefKind::LinearEdge || r.kind == DatumRefKind::DatumAxis) {
                const Eigen::Vector3d d = r.point2 - r.point1;
                if (d.norm() > 1e-6) {
                    res.ok = true;
                    res.origin = 0.5 * (r.point1 + r.point2);
                    res.unitDir = d.normalized();
                    res.spanLengthMm = std::max(40.0, d.norm() * 1.4);
                    return res;
                }
            }
        }
        res.errorMessage = QStringLiteral("Select a linear B-Rep edge.");
        return res;
    }

    if (mode == RefAxisMode::PointAndFace) {
        const DatumRefInput* pt = nullptr;
        const DatumRefInput* pl = nullptr;
        for (const auto& r : refs) {
            if (r.kind == DatumRefKind::Point && !pt) pt = &r;
            if ((r.kind == DatumRefKind::PlanarFace || r.kind == DatumRefKind::ReferencePlane) && !pl) pl = &r;
        }
        if (!pt || !pl) { res.errorMessage = QStringLiteral("Point & Face mode requires 1 point and 1 planar face/plane."); return res; }
        res.ok = true;
        res.origin = pt->point1;
        res.unitDir = planeNormal(pl->plane);
        res.spanLengthMm = 120.0;
        return res;
    }

    // TwoPoints
    std::vector<Eigen::Vector3d> pts;
    for (const auto& r : refs) if (r.kind == DatumRefKind::Point) pts.push_back(r.point1);
    if (pts.size() < 2) { res.errorMessage = QStringLiteral("Two Points mode requires 2 distinct points."); return res; }
    const Eigen::Vector3d d = pts[1] - pts[0];
    if (d.norm() <= 1e-4) { res.errorMessage = QStringLiteral("Two points must be separated by > 0.0001 mm."); return res; }
    res.ok = true;
    res.origin = 0.5 * (pts[0] + pts[1]);
    res.unitDir = d.normalized();
    res.spanLengthMm = d.norm();
    return res;
}

DatumPointSolveResult ReferenceDatumSolver::solvePoint(
    RefPointMode mode,
    const std::vector<DatumRefInput>& rawRefs,
    const Eigen::Vector3d& manualXYZ,
    double alongPercent01,
    const PartDocument* doc)
{
    DatumPointSolveResult res;
    if (mode == RefPointMode::CoordinatesXYZ) {
        if (!manualXYZ.allFinite()) { res.errorMessage = QStringLiteral("Coordinates must be finite."); return res; }
        res.ok = true;
        res.pointWorld = manualXYZ;
        return res;
    }

    std::vector<DatumRefInput> refs;
    for (const auto& r : rawRefs) {
        if (!r.isValid()) continue;
        DatumRefInput live;
        if (!resolveRefLive(r, doc, live, res.danglingTopoRef, res.errorMessage)) return res;
        refs.push_back(std::move(live));
    }

    if (mode == RefPointMode::Midpoint) {
        std::vector<Eigen::Vector3d> pts;
        for (const auto& r : refs) if (r.kind == DatumRefKind::Point) pts.push_back(r.point1);
        if (pts.size() < 2) { res.errorMessage = QStringLiteral("Midpoint requires 2 points."); return res; }
        res.ok = true;
        res.pointWorld = 0.5 * (pts[0] + pts[1]);
        return res;
    }

    if (mode == RefPointMode::ArcOrCircleCenter) {
        for (const auto& r : refs) {
            if (r.kind == DatumRefKind::CurveEdge || r.kind == DatumRefKind::CylindricalFace || r.kind == DatumRefKind::Point) {
                res.ok = true;
                res.pointWorld = r.point1;
                return res;
            }
        }
        res.errorMessage = QStringLiteral("Select a circular edge / arc / cylindrical face.");
        return res;
    }

    if (mode == RefPointMode::CenterOfFace) {
        for (const auto& r : refs) {
            if (r.kind == DatumRefKind::PlanarFace || r.kind == DatumRefKind::CylindricalFace ||
                r.kind == DatumRefKind::ConicalFace || r.kind == DatumRefKind::ReferencePlane) {
                res.ok = true;
                res.pointWorld = (r.kind == DatumRefKind::ReferencePlane) ? planeOrigin(r.plane) : r.point1;
                return res;
            }
        }
        res.errorMessage = QStringLiteral("Select a B-Rep face or reference plane.");
        return res;
    }

    if (mode == RefPointMode::Intersection) {
        std::vector<Geometry::Plane> pls;
        std::vector<const DatumRefInput*> lns;
        for (const auto& r : refs) {
            if (r.kind == DatumRefKind::PlanarFace || r.kind == DatumRefKind::ReferencePlane) pls.push_back(r.plane);
            else if (r.kind == DatumRefKind::LinearEdge || r.kind == DatumRefKind::DatumAxis) lns.push_back(&r);
        }
        if (pls.size() >= 3) {
            if (!intersectThreePlanes(pls[0], pls[1], pls[2], res.pointWorld)) {
                res.errorMessage = QStringLiteral("Three planes do not meet at a unique point.");
                return res;
            }
            res.ok = true;
            return res;
        }
        if (!lns.empty() && !pls.empty()) {
            const Eigen::Vector3d o = lns[0]->point1;
            const Eigen::Vector3d d = lns[0]->axisDir.normalized();
            const Eigen::Vector3d n = planeNormal(pls[0]);
            const double denom = d.dot(n);
            if (std::abs(denom) < 1e-6) { res.errorMessage = QStringLiteral("Line/Axis is parallel to plane."); return res; }
            const double t = (planeOrigin(pls[0]) - o).dot(n) / denom;
            res.ok = true;
            res.pointWorld = o + t * d;
            return res;
        }
        if (lns.size() >= 2) {
            const Eigen::Vector3d p1 = lns[0]->point1, d1 = lns[0]->axisDir.normalized();
            const Eigen::Vector3d p2 = lns[1]->point1, d2 = lns[1]->axisDir.normalized();
            const Eigen::Vector3d cr = d1.cross(d2);
            const double crSq = cr.squaredNorm();
            if (crSq < 1e-8) { res.errorMessage = QStringLiteral("Lines are parallel."); return res; }
            const double t1 = ((p2 - p1).cross(d2)).dot(cr) / crSq;
            const double t2 = ((p2 - p1).cross(d1)).dot(cr) / crSq;
            const Eigen::Vector3d c1 = p1 + t1 * d1, c2 = p2 + t2 * d2;
            if ((c1 - c2).norm() > 0.5) { res.errorMessage = QStringLiteral("Lines are skew (> 0.5 mm apart)."); return res; }
            res.ok = true;
            res.pointWorld = 0.5 * (c1 + c2);
            return res;
        }
        res.errorMessage = QStringLiteral("Intersection requires (Line + Plane), (2 Lines), or (3 Planes).");
        return res;
    }

    // AlongCurvePercent
    for (const auto& r : refs) {
        if (r.kind == DatumRefKind::LinearEdge || r.kind == DatumRefKind::CurveEdge) {
            if (doc && r.sourceFeatureId > 0 && r.topoRef.isValidRef()) {
                if (const auto* src = doc->feature(r.sourceFeatureId); src && src->hasShape()) {
                    const auto er = SolidEdgeSelector::resolveEdge(r.topoRef, src->shape(), src->shapeHistory());
                    if (er.isValid() && !er.shape.IsNull() && er.shape.ShapeType() == TopAbs_EDGE) {
                        if (sampleCurveAtPercent(TopoDS::Edge(er.shape), alongPercent01, res.pointWorld)) {
                            res.ok = true;
                            return res;
                        }
                    }
                }
            }
            res.ok = true;
            res.pointWorld = r.point1 + std::clamp(alongPercent01, 0.0, 1.0) * (r.point2 - r.point1);
            return res;
        }
    }
    res.errorMessage = QStringLiteral("Along Curve % requires a B-Rep edge / curve.");
    return res;
}

} // namespace TubeCAD::Model
