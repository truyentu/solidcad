// libs/TubeCAD.Model/src/Analysis/UniversalMeasureEngine.cpp
#include <TubeCAD/Model/Analysis/UniversalMeasureEngine.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Circ.hxx>
#include <gp_Cone.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Sphere.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace {

constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;

Eigen::Vector3d toEigen(const gp_Pnt& p) { return {p.X(), p.Y(), p.Z()}; }
Eigen::Vector3d toEigen(const gp_Dir& d) { return {d.X(), d.Y(), d.Z()}; }
Eigen::Vector3d toEigen(const gp_Vec& v) { return {v.X(), v.Y(), v.Z()}; }

TopoDS_Shape ensureShape(const MeasureEntity& e)
{
    if (!e.shape.IsNull()) return e.shape;
    return BRepBuilderAPI_MakeVertex(gp_Pnt(e.anchorPointWorld.x(), e.anchorPointWorld.y(), e.anchorPointWorld.z())).Vertex();
}

bool isCylOrCircle(MeasureEntityKind k)
{
    return k == MeasureEntityKind::CircularEdge ||
           k == MeasureEntityKind::CylindricalFace ||
           k == MeasureEntityKind::ConicalFace ||
           k == MeasureEntityKind::SphericalFace;
}

Eigen::Vector3d computeFaceOutwardNormal(const TopoDS_Face& face, double u, double v)
{
    BRepAdaptor_Surface surf(face, Standard_True);
    gp_Pnt p;
    gp_Vec du, dv;
    surf.D1(u, v, p, du, dv);
    gp_Vec n = du.Crossed(dv);
    if (n.Magnitude() <= 1e-12) return Eigen::Vector3d::UnitZ();
    n.Normalize();
    if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
    return toEigen(n);
}

void computeCenterAxisPairDistance(const MeasureEntity& a, const MeasureEntity& b,
                                   double& outC2C, Eigen::Vector3d& outP1, Eigen::Vector3d& outP2)
{
    const bool aIsAxis = (a.kind == MeasureEntityKind::CylindricalFace ||
                          a.kind == MeasureEntityKind::ConicalFace ||
                          a.kind == MeasureEntityKind::DatumAxis);
    const bool bIsAxis = (b.kind == MeasureEntityKind::CylindricalFace ||
                          b.kind == MeasureEntityKind::ConicalFace ||
                          b.kind == MeasureEntityKind::DatumAxis);

    if (aIsAxis && bIsAxis && a.hasAxisOrNormal && b.hasAxisOrNormal) {
        const Eigen::Vector3d d1 = a.axisOrNormalWorld.normalized();
        const Eigen::Vector3d d2 = b.axisOrNormalWorld.normalized();
        const Eigen::Vector3d w0 = a.axisOriginWorld - b.axisOriginWorld;
        const double bDot = d1.dot(d2);
        const double denom = 1.0 - bDot * bDot;
        if (denom < 1e-10) {
            // Parallel axes: project midpoint onto both lines
            const Eigen::Vector3d mid = 0.5 * (a.anchorPointWorld + b.anchorPointWorld);
            outP1 = a.axisOriginWorld + d1 * ((mid - a.axisOriginWorld).dot(d1));
            outP2 = b.axisOriginWorld + d2 * ((mid - b.axisOriginWorld).dot(d2));
            outC2C = (outP2 - outP1).norm();
            return;
        }
        const double d = d1.dot(w0);
        const double e = d2.dot(w0);
        const double sc = (bDot * e - d) / denom;
        const double tc = (e - bDot * d) / denom;
        outP1 = a.axisOriginWorld + sc * d1;
        outP2 = b.axisOriginWorld + tc * d2;
        outC2C = (outP2 - outP1).norm();
        return;
    }

    const Eigen::Vector3d c1 = a.hasCenter ? a.axisOriginWorld : a.anchorPointWorld;
    const Eigen::Vector3d c2 = b.hasCenter ? b.axisOriginWorld : b.anchorPointWorld;
    outP1 = c1;
    outP2 = c2;
    outC2C = (c2 - c1).norm();
}

} // namespace

MeasureEntity UniversalMeasureEngine::fromVertex(const TopoDS_Vertex& vertex,
                                                 const QString& domainTag,
                                                 const QString& label,
                                                 int sourceId)
{
    MeasureEntity e;
    if (vertex.IsNull()) return e;
    e.kind = MeasureEntityKind::Vertex;
    e.domainTag = domainTag;
    e.shape = vertex;
    e.anchorPointWorld = toEigen(BRep_Tool::Pnt(vertex));
    e.axisOriginWorld = e.anchorPointWorld;
    e.hasCenter = true;
    e.sourceId = sourceId;
    e.label = label.isEmpty() ? QStringLiteral("%1 Vertex").arg(domainTag) : label;
    return e;
}

MeasureEntity UniversalMeasureEngine::fromEdge(const TopoDS_Edge& edge,
                                               const QString& domainTag,
                                               const QString& label,
                                               int sourceId)
{
    MeasureEntity e;
    if (edge.IsNull()) return e;
    e.domainTag = domainTag;
    e.shape = edge;
    e.sourceId = sourceId;

    try {
        GProp_GProps lProps;
        BRepGProp::LinearProperties(edge, lProps);
        if (std::isfinite(lProps.Mass())) e.lengthMm = std::abs(lProps.Mass());

        BRepAdaptor_Curve curve(edge);
        const double u0 = curve.FirstParameter();
        const double u1 = curve.LastParameter();
        const double uMid = 0.5 * (u0 + u1);
        e.anchorPointWorld = toEigen(curve.Value(uMid));

        const GeomAbs_CurveType ctype = curve.GetType();
        if (ctype == GeomAbs_Line) {
            e.kind = MeasureEntityKind::LinearEdge;
            const gp_Lin lin = curve.Line();
            e.axisOriginWorld = toEigen(lin.Location());
            e.axisOrNormalWorld = toEigen(lin.Direction()).normalized();
            e.hasAxisOrNormal = true;
            e.label = label.isEmpty()
                ? QStringLiteral("%1 Edge (L=%2)").arg(domainTag).arg(e.lengthMm, 0, 'f', 2)
                : label;
        } else if (ctype == GeomAbs_Circle) {
            e.kind = MeasureEntityKind::CircularEdge;
            const gp_Circ circ = curve.Circle();
            e.radiusMm = circ.Radius();
            e.axisOriginWorld = toEigen(circ.Location());
            e.axisOrNormalWorld = toEigen(circ.Axis().Direction()).normalized();
            e.anchorPointWorld = e.axisOriginWorld;
            e.hasAxisOrNormal = true;
            e.hasCenter = true;
            e.label = label.isEmpty()
                ? QStringLiteral("%1 Circle Ø%2").arg(domainTag).arg(2.0 * e.radiusMm, 0, 'f', 2)
                : label;
        } else {
            e.kind = MeasureEntityKind::CurveEdge;
            gp_Pnt p;
            gp_Vec t;
            curve.D1(uMid, p, t);
            if (t.Magnitude() > 1e-9) {
                e.axisOrNormalWorld = toEigen(t).normalized();
                e.hasAxisOrNormal = true;
            }
            e.label = label.isEmpty()
                ? QStringLiteral("%1 Curve (L=%2)").arg(domainTag).arg(e.lengthMm, 0, 'f', 2)
                : label;
        }
    } catch (const Standard_Failure&) {
        e.kind = MeasureEntityKind::None;
    }
    return e;
}

MeasureEntity UniversalMeasureEngine::fromFace(const TopoDS_Face& face,
                                               const QString& domainTag,
                                               const QString& label,
                                               const Eigen::Vector3d& pickPointWorld,
                                               int sourceId)
{
    MeasureEntity e;
    if (face.IsNull()) return e;
    e.domainTag = domainTag;
    e.shape = face;
    e.sourceId = sourceId;

    try {
        GProp_GProps sProps;
        BRepGProp::SurfaceProperties(face, sProps);
        if (std::isfinite(sProps.Mass())) e.areaMm2 = std::abs(sProps.Mass());
        e.anchorPointWorld = pickPointWorld.isZero(1e-12) ? toEigen(sProps.CentreOfMass()) : pickPointWorld;

        double perim = 0.0;
        for (TopExp_Explorer exp(face, TopAbs_EDGE); exp.More(); exp.Next()) {
            GProp_GProps ep;
            BRepGProp::LinearProperties(TopoDS::Edge(exp.Current()), ep);
            if (std::isfinite(ep.Mass())) perim += std::abs(ep.Mass());
        }
        e.perimeterMm = perim;

        Standard_Real uMin = 0.0, uMax = 0.0, vMin = 0.0, vMax = 0.0;
        BRepTools::UVBounds(face, uMin, uMax, vMin, vMax);
        const double uMid = 0.5 * (uMin + uMax);
        const double vMid = 0.5 * (vMin + vMax);

        BRepAdaptor_Surface surf(face, Standard_True);
        const GeomAbs_SurfaceType st = surf.GetType();
        if (st == GeomAbs_Plane) {
            e.kind = MeasureEntityKind::PlanarFace;
            e.axisOriginWorld = e.anchorPointWorld;
            e.axisOrNormalWorld = computeFaceOutwardNormal(face, uMid, vMid);
            e.hasAxisOrNormal = true;
            e.label = label.isEmpty() ? QStringLiteral("%1 Planar Face").arg(domainTag) : label;
        } else if (st == GeomAbs_Cylinder) {
            e.kind = MeasureEntityKind::CylindricalFace;
            const gp_Cylinder cyl = surf.Cylinder();
            e.radiusMm = cyl.Radius();
            e.axisOriginWorld = toEigen(cyl.Axis().Location());
            e.axisOrNormalWorld = toEigen(cyl.Axis().Direction()).normalized();
            e.hasAxisOrNormal = true;
            e.hasCenter = true;
            const Eigen::Vector3d pSurf = toEigen(surf.Value(uMid, vMid));
            const Eigen::Vector3d nOut = computeFaceOutwardNormal(face, uMid, vMid);
            const Eigen::Vector3d proj = e.axisOriginWorld + e.axisOrNormalWorld * ((pSurf - e.axisOriginWorld).dot(e.axisOrNormalWorld));
            e.isInternalHole = (nOut.dot(pSurf - proj) < 0.0);
            if (pickPointWorld.isZero(1e-12)) e.anchorPointWorld = proj;
            e.label = label.isEmpty()
                ? QStringLiteral("%1 %2 Ø%3").arg(domainTag, e.isInternalHole ? QStringLiteral("Hole") : QStringLiteral("Cylinder"))
                      .arg(2.0 * e.radiusMm, 0, 'f', 2)
                : label;
        } else if (st == GeomAbs_Cone) {
            e.kind = MeasureEntityKind::ConicalFace;
            const gp_Cone cone = surf.Cone();
            e.radiusMm = cone.RefRadius();
            e.axisOriginWorld = toEigen(cone.Axis().Location());
            e.axisOrNormalWorld = toEigen(cone.Axis().Direction()).normalized();
            e.hasAxisOrNormal = true;
            e.hasCenter = true;
            e.label = label.isEmpty() ? QStringLiteral("%1 Conical Face").arg(domainTag) : label;
        } else if (st == GeomAbs_Sphere) {
            e.kind = MeasureEntityKind::SphericalFace;
            const gp_Sphere sph = surf.Sphere();
            e.radiusMm = sph.Radius();
            e.axisOriginWorld = toEigen(sph.Location());
            e.hasCenter = true;
            e.label = label.isEmpty()
                ? QStringLiteral("%1 Sphere Ø%2").arg(domainTag).arg(2.0 * e.radiusMm, 0, 'f', 2)
                : label;
        } else {
            e.kind = MeasureEntityKind::SolidBody;
            e.label = label.isEmpty() ? QStringLiteral("%1 Surface").arg(domainTag) : label;
        }
    } catch (const Standard_Failure&) {
        e.kind = MeasureEntityKind::None;
    }
    return e;
}

MeasureEntity UniversalMeasureEngine::fromPoint(const Eigen::Vector3d& pointWorld,
                                                MeasureEntityKind kind,
                                                const QString& domainTag,
                                                const QString& label,
                                                const Eigen::Vector3d& normalOrAxis,
                                                bool hasNormalOrAxis,
                                                int sourceId)
{
    MeasureEntity e;
    e.kind = kind;
    e.domainTag = domainTag;
    e.anchorPointWorld = pointWorld;
    e.axisOriginWorld = pointWorld;
    e.axisOrNormalWorld = normalOrAxis.norm() > 1e-9 ? normalOrAxis.normalized() : Eigen::Vector3d::UnitZ();
    e.hasAxisOrNormal = hasNormalOrAxis;
    e.hasCenter = true;
    e.sourceId = sourceId;
    e.label = label.isEmpty() ? QStringLiteral("%1 Point").arg(domainTag) : label;
    return e;
}

MeasureResult UniversalMeasureEngine::measureSingle(const MeasureEntity& entity)
{
    MeasureResult r;
    if (!entity.isValid()) return r;
    r.valid = true;
    r.isPair = false;
    r.entity1Label = entity.label;
    r.point1World = entity.hasCenter ? entity.axisOriginWorld : entity.anchorPointWorld;
    r.point2World = r.point1World;
    r.normalOrAxisWorld = entity.axisOrNormalWorld;

    if (entity.kind == MeasureEntityKind::LinearEdge || entity.kind == MeasureEntityKind::CurveEdge) {
        r.hasLength = true;
        r.lengthMm = entity.lengthMm;
        r.displayedDistanceMm = entity.lengthMm;
        if (entity.kind == MeasureEntityKind::LinearEdge && !entity.shape.IsNull()) {
            TopoDS_Vertex v1, v2;
            TopExp::Vertices(TopoDS::Edge(entity.shape), v1, v2);
            if (!v1.IsNull() && !v2.IsNull()) {
                r.point1World = toEigen(BRep_Tool::Pnt(v1));
                r.point2World = toEigen(BRep_Tool::Pnt(v2));
                r.deltaMm = r.point2World - r.point1World;
            }
        }
    } else if (isCylOrCircle(entity.kind)) {
        r.hasDiameter = (entity.radiusMm > 1e-9);
        r.radiusMm = entity.radiusMm;
        r.diameterMm = 2.0 * entity.radiusMm;
        r.displayedDistanceMm = r.diameterMm;
        if (entity.areaMm2 > 1e-9) {
            r.hasArea = true;
            r.areaMm2 = entity.areaMm2;
        }
    } else if (entity.kind == MeasureEntityKind::PlanarFace || entity.kind == MeasureEntityKind::SolidBody) {
        r.hasArea = (entity.areaMm2 > 1e-9);
        r.areaMm2 = entity.areaMm2;
        r.perimeterMm = entity.perimeterMm;
    }
    return r;
}

MeasureResult UniversalMeasureEngine::measurePair(const MeasureEntity& first,
                                                  const MeasureEntity& second,
                                                  MeasureDistanceMode mode)
{
    MeasureResult r;
    if (!first.isValid() || !second.isValid()) return r;
    r.valid = true;
    r.isPair = true;
    r.distanceMode = mode;
    r.entity1Label = first.label;
    r.entity2Label = second.label;

    // 1. Exact Minimum Distance via OCCT BRepExtrema_DistShapeShape
    try {
        const TopoDS_Shape s1 = ensureShape(first);
        const TopoDS_Shape s2 = ensureShape(second);
        BRepExtrema_DistShapeShape distCalc(s1, s2);
        if (distCalc.IsDone() && distCalc.NbSolution() > 0) {
            r.minDistanceMm = distCalc.Value();
            r.point1World = toEigen(distCalc.PointOnShape1(1));
            r.point2World = toEigen(distCalc.PointOnShape2(1));
        } else {
            r.point1World = first.anchorPointWorld;
            r.point2World = second.anchorPointWorld;
            r.minDistanceMm = (r.point2World - r.point1World).norm();
        }
    } catch (const Standard_Failure&) {
        r.point1World = first.anchorPointWorld;
        r.point2World = second.anchorPointWorld;
        r.minDistanceMm = (r.point2World - r.point1World).norm();
    }

    // 2. Angle between normals / axes
    if (first.hasAxisOrNormal && second.hasAxisOrNormal) {
        const double dotAbs = std::clamp(std::abs(first.axisOrNormalWorld.normalized().dot(
            second.axisOrNormalWorld.normalized())), 0.0, 1.0);
        r.angleDeg = std::acos(dotAbs) * kRadToDeg;
        r.supplementaryAngleDeg = 180.0 - r.angleDeg;
        r.hasAngle = true;

        // Parallel planar faces -> exact perpendicular distance (e.g. plate thickness)
        if ((first.kind == MeasureEntityKind::PlanarFace || first.kind == MeasureEntityKind::DatumPlane) &&
            (second.kind == MeasureEntityKind::PlanarFace || second.kind == MeasureEntityKind::DatumPlane) &&
            dotAbs > 0.9999) {
            const Eigen::Vector3d n1 = first.axisOrNormalWorld.normalized();
            r.parallelPlaneDistMm = std::abs((second.anchorPointWorld - first.anchorPointWorld).dot(n1));
            r.hasParallelPlaneDist = true;
            if (r.minDistanceMm > r.parallelPlaneDistMm + 1e-4) {
                r.minDistanceMm = r.parallelPlaneDistMm;
            }
        }
    }

    // 3. Center-to-Center & Min/Max clearance for circles / cylinders / spheres / points
    Eigen::Vector3d cP1 = r.point1World, cP2 = r.point2World;
    if ((isCylOrCircle(first.kind) || first.hasCenter) && (isCylOrCircle(second.kind) || second.hasCenter) &&
        (isCylOrCircle(first.kind) || isCylOrCircle(second.kind))) {
        double c2c = 0.0;
        computeCenterAxisPairDistance(first, second, c2c, cP1, cP2);
        r.hasCenterToCenter = true;
        r.centerToCenterMm = c2c;
        const double r1 = first.radiusMm;
        const double r2 = second.radiusMm;
        if (c2c < 1e-4 && r1 > 1e-9 && r2 > 1e-9) {
            // Concentric cylinders / circles
            r.minDistanceMm = std::abs(r1 - r2);
            r.maxExtentMm = r1 + r2;
        } else {
            const double clearAnalytic = c2c - r1 - r2;
            if (clearAnalytic >= 0.0 && (isCylOrCircle(first.kind) && isCylOrCircle(second.kind))) {
                r.minDistanceMm = std::min(r.minDistanceMm, clearAnalytic);
            }
            r.maxExtentMm = c2c + r1 + r2;
        }
    } else {
        r.maxExtentMm = r.minDistanceMm;
    }

    if (mode == MeasureDistanceMode::CenterToCenter && r.hasCenterToCenter) {
        r.displayedDistanceMm = r.centerToCenterMm;
        r.point1World = cP1;
        r.point2World = cP2;
    } else if (mode == MeasureDistanceMode::MaxExtent && r.hasCenterToCenter) {
        r.displayedDistanceMm = r.maxExtentMm;
        const Eigen::Vector3d dir = (cP2 - cP1).norm() > 1e-9
            ? (cP2 - cP1).normalized()
            : Eigen::Vector3d::UnitX();
        r.point1World = cP1 - dir * first.radiusMm;
        r.point2World = cP2 + dir * second.radiusMm;
    } else {
        r.displayedDistanceMm = r.minDistanceMm;
    }
    r.deltaMm = r.point2World - r.point1World;
    return r;
}

QString MeasureResult::formatStatusBarSummary() const
{
    if (!valid) return QString();
    if (!isPair) {
        if (hasDiameter) {
            return QStringLiteral("Ø %1 mm (R %2) | Ctr (%3, %4, %5)")
                .arg(diameterMm, 0, 'f', 2).arg(radiusMm, 0, 'f', 2)
                .arg(point1World.x(), 0, 'f', 1).arg(point1World.y(), 0, 'f', 1).arg(point1World.z(), 0, 'f', 1);
        }
        if (hasLength) {
            return QStringLiteral("L = %1 mm (ΔX %2 · ΔY %3 · ΔZ %4)")
                .arg(lengthMm, 0, 'f', 2)
                .arg(std::abs(deltaMm.x()), 0, 'f', 1).arg(std::abs(deltaMm.y()), 0, 'f', 1).arg(std::abs(deltaMm.z()), 0, 'f', 1);
        }
        if (hasArea) {
            return QStringLiteral("Area: %1 mm² | Perim: %2 mm")
                .arg(areaMm2, 0, 'f', 1).arg(perimeterMm, 0, 'f', 1);
        }
        return QStringLiteral("XYZ (%1, %2, %3) mm")
            .arg(point1World.x(), 0, 'f', 2).arg(point1World.y(), 0, 'f', 2).arg(point1World.z(), 0, 'f', 2);
    }
    QString s = QStringLiteral("Dist: %1 mm (ΔX %2 · ΔY %3 · ΔZ %4)")
        .arg(displayedDistanceMm, 0, 'f', 2)
        .arg(std::abs(deltaMm.x()), 0, 'f', 1).arg(std::abs(deltaMm.y()), 0, 'f', 1).arg(std::abs(deltaMm.z()), 0, 'f', 1);
    if (hasCenterToCenter) {
        s += QStringLiteral(" | C-C: %1 mm").arg(centerToCenterMm, 0, 'f', 2);
    }
    if (hasAngle) {
        s += QStringLiteral(" | ∠ %1°").arg(angleDeg, 0, 'f', 2);
    }
    return s;
}

QString MeasureResult::formatViewportLabel(bool includeDelta) const
{
    if (!valid) return QString();
    if (!isPair) return formatStatusBarSummary();
    const QString prefix = (distanceMode == MeasureDistanceMode::CenterToCenter && hasCenterToCenter)
        ? QStringLiteral("C-C")
        : ((distanceMode == MeasureDistanceMode::MaxExtent && hasCenterToCenter) ? QStringLiteral("Max") : QStringLiteral("Dist"));
    QString s = QStringLiteral("%1: %2 mm").arg(prefix).arg(displayedDistanceMm, 0, 'f', 2);
    if (includeDelta) {
        s += QStringLiteral("  |  ΔX %1  ΔY %2  ΔZ %3")
            .arg(deltaMm.x(), 0, 'f', 1).arg(deltaMm.y(), 0, 'f', 1).arg(deltaMm.z(), 0, 'f', 1);
    }
    if (hasAngle) s += QStringLiteral("  |  ∠%1°").arg(angleDeg, 0, 'f', 1);
    return s;
}

QString MeasureResult::formatCardSummary() const
{
    if (!valid) return QStringLiteral("Click 1 or 2 entities (B-Rep Face/Edge/Hole, Tube, Datum, or STL)");
    if (!isPair) {
        return QStringLiteral("%1\n%2").arg(entity1Label, formatStatusBarSummary());
    }
    QString out = QStringLiteral("Min Dist: %1 mm | ΔX %2 · ΔY %3 · ΔZ %4 mm")
        .arg(minDistanceMm, 0, 'f', 3)
        .arg(deltaMm.x(), 0, 'f', 2).arg(deltaMm.y(), 0, 'f', 2).arg(deltaMm.z(), 0, 'f', 2);
    if (hasCenterToCenter) {
        out += QStringLiteral("\nC-to-C: %1 mm | Max Extent: %2 mm")
            .arg(centerToCenterMm, 0, 'f', 3).arg(maxExtentMm, 0, 'f', 3);
    }
    if (hasParallelPlaneDist) {
        out += QStringLiteral("\nParallel Face Perp Dist: %1 mm").arg(parallelPlaneDistMm, 0, 'f', 3);
    }
    if (hasAngle) {
        out += QStringLiteral("\nAngle: %1° (Supp: %2°)").arg(angleDeg, 0, 'f', 2).arg(supplementaryAngleDeg, 0, 'f', 2);
    }
    return out;
}

QString MeasureResult::formatClipboardReport() const
{
    if (!valid) return QString();
    QString s = QStringLiteral("TubeCAD Universal Measure 3D\nEntity 1: %1\n").arg(entity1Label);
    if (isPair) s += QStringLiteral("Entity 2: %1\n").arg(entity2Label);
    s += formatCardSummary();
    return s;
}

} // namespace TubeCAD::Model
