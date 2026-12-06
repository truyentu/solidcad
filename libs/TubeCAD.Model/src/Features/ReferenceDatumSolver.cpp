// libs/TubeCAD.Model/src/Features/ReferenceDatumSolver.cpp
// Layer 2 pure math & OCCT B-Rep solver for parametric Reference Plane / Axis / Point (0% VTK/QtGui).
#include <TubeCAD/Model/Features/ReferenceDatumSolver.h>

#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/SketchHostSupport.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepGProp.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <gp_Circ.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;

Geometry::Plane makePlaneFromOriginNormal(const Eigen::Vector3d& o, const Eigen::Vector3d& nRaw)
{
    const Eigen::Vector3d n = nRaw.normalized();
    const Eigen::Vector3d seed = (std::abs(n.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
    const Eigen::Vector3d u = (seed - n * seed.dot(n)).normalized();
    return Geometry::Plane(
        Geometry::Point3(o.x(), o.y(), o.z()),
        Geometry::Vector3(n.x(), n.y(), n.z()),
        Geometry::Vector3(u.x(), u.y(), u.z()));
}

Eigen::Vector3d planeNormal(const Geometry::Plane& pl)
{
    return Eigen::Vector3d(pl.normal().x(), pl.normal().y(), pl.normal().z()).normalized();
}

Eigen::Vector3d planeOrigin(const Geometry::Plane& pl)
{
    return Eigen::Vector3d(pl.origin().x(), pl.origin().y(), pl.origin().z());
}

} // namespace

bool ReferenceDatumSolver::resolveRefLive(
    const DatumRefInput& input,
    const PartDocument* doc,
    DatumRefInput& outLive,
    bool& outDangling,
    QString& outError)
{
    outLive = input;
    outDangling = false;
    if (!doc) return true;

    if (input.kind == DatumRefKind::ReferencePlane && input.referencePlaneId != 0) {
        if (const auto* rp = doc->referencePlane(input.referencePlaneId)) {
            outLive.plane = rp->plane;
            return true;
        }
        outDangling = true;
        outError = QStringLiteral("WARN_DANGLING_TOPOREF: Referenced plane #%1 not found.").arg(input.referencePlaneId);
        return false;
    }

    if (input.sourceFeatureId > 0 && input.topoRef.isValidRef()) {
        const IFeature* src = doc->feature(input.sourceFeatureId);
        if (!src || !src->hasShape()) {
            outDangling = true;
            outError = QStringLiteral("WARN_DANGLING_TOPOREF: Source feature #%1 has no shape.").arg(input.sourceFeatureId);
            return false;
        }
        if (input.kind == DatumRefKind::PlanarFace ||
            input.kind == DatumRefKind::CylindricalFace ||
            input.kind == DatumRefKind::ConicalFace) {
            const TopoResolveResult res = TopoRefResolver::resolveFace(
                input.topoRef, src->shape(), src->id(), src->shapeHistory());
            if (!res.isValid() || res.shape.IsNull() || res.shape.ShapeType() != TopAbs_FACE) {
                outDangling = true;
                outError = QStringLiteral("WARN_DANGLING_TOPOREF: Referenced B-Rep face could not be resolved.");
                return false;
            }
            const TopoDS_Face f = TopoDS::Face(res.shape);
            try {
                BRepAdaptor_Surface surf(f);
                GProp_GProps gp;
                BRepGProp::SurfaceProperties(f, gp);
                const gp_Pnt com = gp.CentreOfMass();
                if (input.kind == DatumRefKind::PlanarFace && surf.GetType() == GeomAbs_Plane) {
                    Geometry::Point3 c; Geometry::Vector3 n;
                    if (!SketchHostSupportOps::extractPlanarFaceCenterAndNormal(f, c, n)) return false;
                    outLive.plane = makePlaneFromOriginNormal({c.x(), c.y(), c.z()}, {n.x(), n.y(), n.z()});
                    outLive.point1 = {c.x(), c.y(), c.z()};
                    outLive.axisDir = {n.x(), n.y(), n.z()};
                    return true;
                }
                if (surf.GetType() == GeomAbs_Cylinder) {
                    const gp_Cylinder cyl = surf.Cylinder();
                    const gp_Ax1 ax = cyl.Axis();
                    outLive.point1 = {ax.Location().X(), ax.Location().Y(), ax.Location().Z()};
                    outLive.axisDir = Eigen::Vector3d(ax.Direction().X(), ax.Direction().Y(), ax.Direction().Z()).normalized();
                    outLive.radiusMm = cyl.Radius();
                    // Keep input.point2 as radial hint if finite, else face CoM
                    if (!outLive.point2.allFinite() || (outLive.point2 - outLive.point1).norm() < 1e-6) {
                        outLive.point2 = {com.X(), com.Y(), com.Z()};
                    }
                    return true;
                }
                if (surf.GetType() == GeomAbs_Cone) {
                    const gp_Cone cone = surf.Cone();
                    const gp_Ax1 ax = cone.Axis();
                    outLive.point1 = {ax.Location().X(), ax.Location().Y(), ax.Location().Z()};
                    outLive.axisDir = Eigen::Vector3d(ax.Direction().X(), ax.Direction().Y(), ax.Direction().Z()).normalized();
                    outLive.radiusMm = cone.RefRadius();
                    return true;
                }
                outLive.point1 = {com.X(), com.Y(), com.Z()};
                return true;
            } catch (const Standard_Failure&) {
                outDangling = true;
                outError = QStringLiteral("OCCT error evaluating referenced face.");
                return false;
            }
        }
        if (input.kind == DatumRefKind::LinearEdge || input.kind == DatumRefKind::CurveEdge) {
            const TopoResolveResult res = SolidEdgeSelector::resolveEdge(
                input.topoRef, src->shape(), src->shapeHistory());
            if (!res.isValid() || res.shape.IsNull() || res.shape.ShapeType() != TopAbs_EDGE) {
                outDangling = true;
                outError = QStringLiteral("WARN_DANGLING_TOPOREF: Referenced B-Rep edge could not be resolved.");
                return false;
            }
            const TopoDS_Edge e = TopoDS::Edge(res.shape);
            try {
                BRepAdaptor_Curve c(e);
                const gp_Pnt a = c.Value(c.FirstParameter()), b = c.Value(c.LastParameter());
                outLive.point1 = {a.X(), a.Y(), a.Z()};
                outLive.point2 = {b.X(), b.Y(), b.Z()};
                if (c.GetType() == GeomAbs_Circle) {
                    const gp_Circ circ = c.Circle();
                    outLive.point1 = {circ.Location().X(), circ.Location().Y(), circ.Location().Z()};
                    outLive.axisDir = Eigen::Vector3d(circ.Axis().Direction().X(), circ.Axis().Direction().Y(), circ.Axis().Direction().Z()).normalized();
                    outLive.radiusMm = circ.Radius();
                } else {
                    const Eigen::Vector3d d = outLive.point2 - outLive.point1;
                    if (d.norm() > 1e-9) outLive.axisDir = d.normalized();
                }
                return true;
            } catch (const Standard_Failure&) {
                outDangling = true;
                return false;
            }
        }
    }
    return true;
}

DatumPlaneSolveResult ReferenceDatumSolver::solvePlane(
    RefPlaneMode mode,
    const std::vector<DatumRefInput>& rawRefs,
    double offsetMm,
    double angleDeg,
    bool flipNormal,
    bool tangentPerpendicular,
    const PartDocument* doc)
{
    DatumPlaneSolveResult res;
    std::vector<DatumRefInput> refs;
    refs.reserve(rawRefs.size());
    for (const auto& r : rawRefs) {
        if (!r.isValid()) continue;
        DatumRefInput live;
        if (!resolveRefLive(r, doc, live, res.danglingTopoRef, res.errorMessage)) return res;
        refs.push_back(std::move(live));
    }

    auto finish = [&](Geometry::Plane pl, const QString& summary) {
        if (flipNormal) {
            const auto o = pl.origin();
            const auto n = pl.normal();
            const auto x = pl.xAxis();
            pl = Geometry::Plane(o, Geometry::Vector3(-n.x(), -n.y(), -n.z()), x);
        }
        res.ok = true;
        res.plane = pl;
        res.ruleSummary = summary;
        return res;
    };

    const auto isPlaneLike = [](const DatumRefInput& r) {
        return r.kind == DatumRefKind::PlanarFace || r.kind == DatumRefKind::ReferencePlane;
    };
    const auto isLineLike = [](const DatumRefInput& r) {
        return r.kind == DatumRefKind::LinearEdge || r.kind == DatumRefKind::DatumAxis;
    };

    // Detect Tangent to Cylinder automatically if first/any ref is Cylinder
    const DatumRefInput* cylRef = nullptr;
    for (const auto& r : refs) {
        if (r.kind == DatumRefKind::CylindricalFace) { cylRef = &r; break; }
    }
    if (mode == RefPlaneMode::TangentToCylinder || (mode == RefPlaneMode::Auto && cylRef != nullptr)) {
        if (!cylRef || cylRef->radiusMm <= 1e-6) {
            res.errorMessage = QStringLiteral("Tangent to Cylinder requires a valid cylindrical face.");
            return res;
        }
        const Eigen::Vector3d axO = cylRef->point1;
        const Eigen::Vector3d axD = cylRef->axisDir.normalized();
        const double R = cylRef->radiusMm;
        const DatumRefInput* secondPlane = nullptr;
        const DatumRefInput* secondPoint = nullptr;
        for (const auto& r : refs) {
            if (&r == cylRef) continue;
            if (isPlaneLike(r)) secondPlane = &r;
            else if (r.kind == DatumRefKind::Point) secondPoint = &r;
        }
        Eigen::Vector3d radial = Eigen::Vector3d::Zero();
        if (secondPlane) {
            const Eigen::Vector3d pn = planeNormal(secondPlane->plane);
            radial = tangentPerpendicular ? axD.cross(pn) : (pn - axD * pn.dot(axD));
            if (radial.norm() < 1e-5) {
                res.errorMessage = QStringLiteral("Second plane normal is parallel to cylinder axis.");
                return res;
            }
            radial.normalize();
            if (flipNormal) radial = -radial;
            const Eigen::Vector3d tanPt = axO + radial * R;
            res.ok = true;
            res.plane = makePlaneFromOriginNormal(tanPt, radial);
            res.ruleSummary = tangentPerpendicular ? QStringLiteral("Tangent to Cylinder (Perp)") : QStringLiteral("Tangent to Cylinder (Parallel)");
            return res;
        }
        if (secondPoint) {
            const Eigen::Vector3d proj = axO + axD * (secondPoint->point1 - axO).dot(axD);
            const Eigen::Vector3d toQ = secondPoint->point1 - proj;
            const double dist = toQ.norm();
            if (dist <= R + 1e-5) {
                res.errorMessage = QStringLiteral("Reference point lies inside or on cylinder; tangent undefined.");
                return res;
            }
            const Eigen::Vector3d e1 = toQ / dist;
            const Eigen::Vector3d e2 = axD.cross(e1).normalized();
            const double cosA = R / dist;
            const double sinA = std::sqrt(std::max(0.0, 1.0 - cosA * cosA));
            radial = (cosA * e1 + (flipNormal ? -sinA : sinA) * e2).normalized();
            const Eigen::Vector3d tanPt = proj + radial * R;
            res.ok = true;
            res.plane = makePlaneFromOriginNormal(tanPt, radial);
            res.ruleSummary = QStringLiteral("Tangent to Cylinder through Point");
            return res;
        }
        // Single cylinder ref: tangent at picked point radial direction
        const Eigen::Vector3d hint = cylRef->point2;
        const Eigen::Vector3d proj = axO + axD * (hint - axO).dot(axD);
        radial = hint - proj;
        if (radial.norm() < 1e-5) {
            const Eigen::Vector3d seed = (std::abs(axD.x()) < 0.9) ? Eigen::Vector3d::UnitX() : Eigen::Vector3d::UnitY();
            radial = seed - axD * seed.dot(axD);
        }
        radial.normalize();
        if (flipNormal) radial = -radial;
        const Eigen::Vector3d tanPt = proj + radial * R;
        res.ok = true;
        res.plane = makePlaneFromOriginNormal(tanPt, radial);
        res.ruleSummary = QStringLiteral("Tangent to Cylinder");
        return res;
    }

    // Collect typed refs
    std::vector<const DatumRefInput*> plRefs, ptRefs, lnRefs;
    for (const auto& r : refs) {
        if (isPlaneLike(r)) plRefs.push_back(&r);
        else if (r.kind == DatumRefKind::Point) ptRefs.push_back(&r);
        else if (isLineLike(r)) lnRefs.push_back(&r);
    }

    if (mode == RefPlaneMode::Through3Points || (mode == RefPlaneMode::Auto && ptRefs.size() >= 3)) {
        if (ptRefs.size() < 3) { res.errorMessage = QStringLiteral("Need 3 non-collinear points."); return res; }
        const Eigen::Vector3d a = ptRefs[0]->point1, b = ptRefs[1]->point1, c = ptRefs[2]->point1;
        const Eigen::Vector3d n = (b - a).cross(c - a);
        if (n.norm() < 1e-5) { res.errorMessage = QStringLiteral("Three points are collinear."); return res; }
        return finish(makePlaneFromOriginNormal((a + b + c) / 3.0, n), QStringLiteral("Through 3 Points"));
    }

    if (mode == RefPlaneMode::Midplane || (mode == RefPlaneMode::Auto && plRefs.size() >= 2)) {
        if (plRefs.size() < 2) { res.errorMessage = QStringLiteral("Midplane requires 2 planar references."); return res; }
        const Eigen::Vector3d o1 = planeOrigin(plRefs[0]->plane), n1 = planeNormal(plRefs[0]->plane);
        const Eigen::Vector3d o2 = planeOrigin(plRefs[1]->plane);
        Eigen::Vector3d n2 = planeNormal(plRefs[1]->plane);
        if (n1.dot(n2) < 0.0) n2 = -n2;
        const Eigen::Vector3d midN = (n1 + n2);
        if (midN.norm() < 1e-6) { res.errorMessage = QStringLiteral("Cannot compute midplane for opposing normals."); return res; }
        Eigen::Vector3d midO = 0.5 * (o1 + o2);
        const Eigen::Vector3d lineDir = n1.cross(n2);
        const double ldNorm = lineDir.norm();
        if (ldNorm > 1e-4) {
            // Non-parallel bisector must pass through exact line of intersection of the 2 planes
            const Eigen::Vector3d uDir = lineDir / ldNorm;
            const double d1 = n1.dot(o1), d2 = n2.dot(o2);
            const Eigen::Vector3d p0 = ((d1 * n2 - d2 * n1).cross(uDir)) / (-ldNorm);
            midO = p0 + uDir * (midO - p0).dot(uDir);
        }
        return finish(makePlaneFromOriginNormal(midO, midN), QStringLiteral("Midplane"));
    }

    if (mode == RefPlaneMode::ParallelAtPoint || (mode == RefPlaneMode::Auto && !plRefs.empty() && !ptRefs.empty())) {
        if (plRefs.empty() || ptRefs.empty()) { res.errorMessage = QStringLiteral("Requires 1 plane and 1 point."); return res; }
        return finish(makePlaneFromOriginNormal(ptRefs[0]->point1, planeNormal(plRefs[0]->plane)), QStringLiteral("Parallel at Point"));
    }

    if (mode == RefPlaneMode::AtAngle || (mode == RefPlaneMode::Auto && !plRefs.empty() && !lnRefs.empty())) {
        if (plRefs.empty() || lnRefs.empty()) { res.errorMessage = QStringLiteral("At Angle requires 1 plane and 1 axis/edge."); return res; }
        const Eigen::Vector3d axO = lnRefs[0]->point1;
        const Eigen::Vector3d axD = lnRefs[0]->axisDir.normalized();
        const Eigen::Vector3d n0 = planeNormal(plRefs[0]->plane);
        const double rad = angleDeg * kPi / 180.0;
        const Eigen::Vector3d nRot = n0 * std::cos(rad) + axD.cross(n0) * std::sin(rad) + axD * (axD.dot(n0)) * (1.0 - std::cos(rad));
        return finish(makePlaneFromOriginNormal(axO, nRot), QStringLiteral("At Angle %1 deg").arg(angleDeg, 0, 'f', 1));
    }

    if (mode == RefPlaneMode::NormalToCurveAtPoint || (mode == RefPlaneMode::Auto && !lnRefs.empty() && !ptRefs.empty())) {
        if (lnRefs.empty() || ptRefs.empty()) { res.errorMessage = QStringLiteral("Requires 1 edge/axis and 1 point."); return res; }
        return finish(makePlaneFromOriginNormal(ptRefs[0]->point1, lnRefs[0]->axisDir), QStringLiteral("Normal to Curve at Point"));
    }

    if (mode == RefPlaneMode::ThroughLineAndPoint) {
        if (lnRefs.empty() || ptRefs.empty()) { res.errorMessage = QStringLiteral("Requires 1 line/axis and 1 off-line point."); return res; }
        const Eigen::Vector3d n = lnRefs[0]->axisDir.cross(ptRefs.back()->point1 - lnRefs[0]->point1);
        if (n.norm() < 1e-5) { res.errorMessage = QStringLiteral("Point lies on the reference line."); return res; }
        return finish(makePlaneFromOriginNormal(lnRefs[0]->point1, n), QStringLiteral("Through Line & Point"));
    }

    // Offset from 1 plane (or default XY)
    const Geometry::Plane basePl = !plRefs.empty() ? plRefs[0]->plane : Geometry::Plane::XY();
    const Eigen::Vector3d n = planeNormal(basePl);
    const Eigen::Vector3d effN = flipNormal ? -n : n;
    const Eigen::Vector3d o = planeOrigin(basePl) + effN * offsetMm;
    res.ok = true;
    res.plane = Geometry::Plane(
        Geometry::Point3(o.x(), o.y(), o.z()),
        Geometry::Vector3(effN.x(), effN.y(), effN.z()),
        basePl.xAxis());
    res.ruleSummary = QStringLiteral("Offset %1 mm").arg(offsetMm, 0, 'f', 2);
    return res;
}

} // namespace TubeCAD::Model
