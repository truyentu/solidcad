// libs/TubeCAD.Model/src/Sketch/SketchProjectionAndFit.cpp
#include <TubeCAD/Model/Sketch/SketchProjectionAndFit.h>
#include "ClosedProfileMath.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRep_Tool.hxx>
#include <GeomAbs_CurveType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

namespace {

using Detail::ccwDelta;
using Detail::kPi;
using Detail::kTwoPi;
using Detail::wrap2Pi;
using Detail::wrapPi;

constexpr double kGeomTol = 1e-4;

bool finiteVec2(const Eigen::Vector2d& v) { return std::isfinite(v.x()) && std::isfinite(v.y()); }
bool finiteVec3(const Eigen::Vector3d& v) { return std::isfinite(v.x()) && std::isfinite(v.y()) && std::isfinite(v.z()); }

} // namespace

SketchOpResult SketchProjectionAndFit::project3DShapeToSketch(Sketch& sketch,
                                                              const TopoDS_Shape& shape,
                                                              bool asConstruction)
{
    SketchOpResult res;
    if (shape.IsNull()) {
        res.errorCode = "ERR_NULL_SHAPE";
        return res;
    }

    const Geometry::Plane& plane = sketch.plane();
    const Geometry::Vector3 planeN = plane.normal();
    auto proj2D = [&](const gp_Pnt& p) -> Eigen::Vector2d {
        const auto [u, v] = plane.toLocal2D(Geometry::Point3(p));
        return Eigen::Vector2d(u, v);
    };

    std::vector<SketchPoint*> ptCache;
    auto getOrAddPt = [&](const Eigen::Vector2d& p) -> SketchPoint* {
        for (SketchPoint* ex : ptCache) {
            if (std::hypot(ex->x() - p.x(), ex->y() - p.y()) <= kGeomTol) return ex;
        }
        SketchPoint* np = sketch.addPoint(p.x(), p.y());
        np->setConstruction(asConstruction);
        ptCache.push_back(np);
        return np;
    };

    struct SegRec { Eigen::Vector2d a, b; };
    struct CircRec { Eigen::Vector2d c; double r; };
    struct ArcRec { Eigen::Vector2d c; double r, a0, a1; };
    std::vector<SegRec> seenSegs;
    std::vector<CircRec> seenCircs;
    std::vector<ArcRec> seenArcs;

    auto emitUniqueLine = [&](const Eigen::Vector2d& a, const Eigen::Vector2d& b) {
        if (!finiteVec2(a) || !finiteVec2(b) || (b - a).norm() <= kGeomTol) return;
        for (const auto& s : seenSegs) {
            const bool fwd = ((s.a - a).norm() <= kGeomTol && (s.b - b).norm() <= kGeomTol);
            const bool rev = ((s.a - b).norm() <= kGeomTol && (s.b - a).norm() <= kGeomTol);
            if (fwd || rev) return;
        }
        seenSegs.push_back({a, b});
        SketchLine* l = sketch.addLine(getOrAddPt(a), getOrAddPt(b));
        l->setConstruction(asConstruction);
        res.createdEntityIds.push_back(l->id());
    };

    try {
        TopTools_IndexedMapOfShape edgeMap;
        TopExp::MapShapes(shape, TopAbs_EDGE, edgeMap);

        for (int i = 1; i <= edgeMap.Extent(); ++i) {
            const TopoDS_Edge edge = TopoDS::Edge(edgeMap(i));
            if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;

            BRepAdaptor_Curve curve(edge);
            const double t0 = curve.FirstParameter();
            const double t1 = curve.LastParameter();
            if (!std::isfinite(t0) || !std::isfinite(t1) || (t1 - t0) <= 1e-9) continue;

            const GeomAbs_CurveType kind = curve.GetType();
            if (kind == GeomAbs_Line) {
                emitUniqueLine(proj2D(curve.Value(t0)), proj2D(curve.Value(t1)));
            } else if (kind == GeomAbs_Circle) {
                const gp_Circ circ = curve.Circle();
                const gp_Dir cN = circ.Axis().Direction();
                const double dotN = cN.X() * planeN.x() + cN.Y() * planeN.y() + cN.Z() * planeN.z();
                const double r = circ.Radius();

                if (std::abs(dotN) > 0.99999 && r > kGeomTol) {
                    const Eigen::Vector2d cen = proj2D(circ.Location());
                    const double span = t1 - t0;
                    if (std::abs(span - kTwoPi) <= 1e-4) {
                        bool dup = false;
                        for (const auto& c : seenCircs) {
                            if ((c.c - cen).norm() <= kGeomTol && std::abs(c.r - r) <= kGeomTol) {
                                dup = true; break;
                            }
                        }
                        if (!dup) {
                            seenCircs.push_back({cen, r});
                            SketchCircle* sc = sketch.addCircle(getOrAddPt(cen), r);
                            sc->setConstruction(asConstruction);
                            res.createdEntityIds.push_back(sc->id());
                        }
                    } else {
                        const Eigen::Vector2d pS = proj2D(curve.Value(t0));
                        const Eigen::Vector2d pM = proj2D(curve.Value(0.5 * (t0 + t1)));
                        const Eigen::Vector2d pE = proj2D(curve.Value(t1));
                        const double aS = std::atan2(pS.y() - cen.y(), pS.x() - cen.x());
                        const double aM = std::atan2(pM.y() - cen.y(), pM.x() - cen.x());
                        const double aE = std::atan2(pE.y() - cen.y(), pE.x() - cen.x());
                        const bool fwdCCW = (wrap2Pi(aM - aS) < ccwDelta(aS, aE));
                        const Eigen::Vector2d arcS = fwdCCW ? pS : pE;
                        const Eigen::Vector2d arcE = fwdCCW ? pE : pS;
                        const double sa = wrap2Pi(fwdCCW ? aS : aE);
                        const double ea = wrap2Pi(fwdCCW ? aE : aS);

                        bool dup = false;
                        for (const auto& a : seenArcs) {
                            if ((a.c - cen).norm() <= kGeomTol && std::abs(a.r - r) <= kGeomTol &&
                                std::abs(wrapPi(a.a0 - sa)) <= 1e-4 && std::abs(wrapPi(a.a1 - ea)) <= 1e-4) {
                                dup = true; break;
                            }
                        }
                        if (!dup && (arcE - arcS).norm() > kGeomTol) {
                            seenArcs.push_back({cen, r, sa, ea});
                            SketchArc* saEnt = sketch.addArc(getOrAddPt(cen), getOrAddPt(arcS), getOrAddPt(arcE));
                            saEnt->setConstruction(asConstruction);
                            res.createdEntityIds.push_back(saEnt->id());
                        }
                    }
                } else {
                    const int steps = std::max(16, static_cast<int>(std::ceil((t1 - t0) / (5.0 * kPi / 180.0))));
                    Eigen::Vector2d prev = proj2D(curve.Value(t0));
                    for (int s = 1; s <= steps; ++s) {
                        const double t = t0 + (t1 - t0) * (static_cast<double>(s) / static_cast<double>(steps));
                        const Eigen::Vector2d cur = proj2D(curve.Value(t));
                        emitUniqueLine(prev, cur);
                        prev = cur;
                    }
                }
            } else {
                constexpr int kSamples = 32;
                Eigen::Vector2d prev = proj2D(curve.Value(t0));
                for (int s = 1; s <= kSamples; ++s) {
                    const double t = t0 + (t1 - t0) * (static_cast<double>(s) / static_cast<double>(kSamples));
                    const Eigen::Vector2d cur = proj2D(curve.Value(t));
                    emitUniqueLine(prev, cur);
                    prev = cur;
                }
            }
        }
    } catch (const Standard_Failure&) {
        res.errorCode = "ERR_OCCT_PROJECTION_FAILED";
        return res;
    }

    res.success = !res.createdEntityIds.empty();
    if (!res.success) res.errorCode = "ERR_NOTHING_PROJECTED";
    return res;
}

SketchOpResult SketchProjectionAndFit::project3DPointsOrAxisToSketch(
    Sketch& sketch,
    const Eigen::Vector3d& point3D,
    const std::optional<Eigen::Vector3d>& axisDir3D,
    double axisHalfLengthMm,
    bool asConstruction)
{
    SketchOpResult res;
    if (!finiteVec3(point3D) || !std::isfinite(axisHalfLengthMm) || axisHalfLengthMm <= kGeomTol) {
        res.errorCode = "ERR_INVALID_INPUT";
        return res;
    }

    const Geometry::Plane& plane = sketch.plane();
    std::optional<Eigen::Vector2d> unitDir2D;
    if (axisDir3D.has_value()) {
        if (!finiteVec3(*axisDir3D) || axisDir3D->norm() <= 1e-9) {
            res.errorCode = "ERR_INVALID_AXIS";
            return res;
        }
        const Eigen::Vector3d dUnit = axisDir3D->normalized();
        const Geometry::Vector3 uAxis = plane.xAxis();
        const Geometry::Vector3 vAxis = plane.yAxis();
        const Eigen::Vector2d dir2D(
            dUnit.x() * uAxis.x() + dUnit.y() * uAxis.y() + dUnit.z() * uAxis.z(),
            dUnit.x() * vAxis.x() + dUnit.y() * vAxis.y() + dUnit.z() * vAxis.z());
        if (dir2D.norm() <= 1e-6) {
            res.errorCode = "ERR_INVALID_AXIS";
            return res;
        }
        unitDir2D = dir2D.normalized();
    }

    const auto [u0, v0] = plane.toLocal2D(Geometry::Point3(point3D.x(), point3D.y(), point3D.z()));
    SketchPoint* pt = sketch.addPoint(u0, v0);
    pt->setConstruction(asConstruction);
    res.createdEntityIds.push_back(pt->id());

    if (unitDir2D.has_value()) {
        const Eigen::Vector2d pA = Eigen::Vector2d(u0, v0) - axisHalfLengthMm * (*unitDir2D);
        const Eigen::Vector2d pB = Eigen::Vector2d(u0, v0) + axisHalfLengthMm * (*unitDir2D);
        SketchPoint* aPt = sketch.addPoint(pA.x(), pA.y());
        SketchPoint* bPt = sketch.addPoint(pB.x(), pB.y());
        aPt->setConstruction(asConstruction);
        bPt->setConstruction(asConstruction);
        SketchLine* axisLine = sketch.addLine(aPt, bPt);
        axisLine->setConstruction(asConstruction);
        res.createdEntityIds.push_back(axisLine->id());
    }

    res.success = true;
    return res;
}

} // namespace TubeCAD::Model
