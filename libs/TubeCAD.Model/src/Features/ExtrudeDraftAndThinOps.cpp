// libs/TubeCAD.Model/src/Features/ExtrudeDraftAndThinOps.cpp
// Layer 2 pure OCCT/Eigen Draft Angle & Thin Feature kernel (0% VTK / QtWidgets / QtGui).
#include <TubeCAD/Model/Features/ExtrudeDraftAndThinOps.h>

#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchArc.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchWireBuilder.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_DraftAngle.hxx>
#include <BRepOffsetAPI_MakeOffset.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_JoinType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;

double shapeVolume(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return p.Mass();
}

double faceArea(const TopoDS_Face& f)
{
    if (f.IsNull()) return 0.0;
    GProp_GProps p;
    BRepGProp::SurfaceProperties(f, p);
    return std::abs(p.Mass());
}

bool isValidSolidShape(const TopoDS_Shape& s)
{
    if (s.IsNull()) return false;
    TopExp_Explorer se(s, TopAbs_SOLID);
    if (!se.More()) return false;
    return BRepCheck_Analyzer(s).IsValid() == Standard_True && shapeVolume(s) > 1e-4;
}

void computeSignedOffsets(const ThinFeatureSpec& spec, double& outLeft, double& outRight)
{
    const double t1 = std::max(0.0, spec.thickness1Mm);
    const double t2 = std::max(0.0, spec.thickness2Mm);
    if (spec.mode == ThinDirectionMode::MidPlane) {
        outLeft = -0.5 * t1;
        outRight = 0.5 * t1;
    } else if (spec.mode == ThinDirectionMode::TwoDirection) {
        outLeft = spec.reverseDirection ? -t1 : -t2;
        outRight = spec.reverseDirection ? t2 : t1;
    } else {
        outLeft = spec.reverseDirection ? -t1 : 0.0;
        outRight = spec.reverseDirection ? 0.0 : t1;
    }
}

TopoDS_Wire buildClosed2DWireOnPlane(
    const Geometry::Plane& plane,
    const std::vector<Eigen::Vector2d>& pts2D)
{
    if (pts2D.size() < 3ULL) return TopoDS_Wire();
    BRepBuilderAPI_MakeWire mw;
    for (size_t i = 0; i < pts2D.size(); ++i) {
        const Eigen::Vector2d& a = pts2D[i];
        const Eigen::Vector2d& b = pts2D[(i + 1ULL) % pts2D.size()];
        if ((b - a).norm() <= 1e-6) continue;
        const Geometry::Point3 pa = plane.toWorld3D(a.x(), a.y());
        const Geometry::Point3 pb = plane.toWorld3D(b.x(), b.y());
        BRepBuilderAPI_MakeEdge me(gp_Pnt(pa.x(), pa.y(), pa.z()), gp_Pnt(pb.x(), pb.y(), pb.z()));
        if (me.IsDone()) mw.Add(me.Edge());
    }
    if (!mw.IsDone()) return TopoDS_Wire();
    return mw.Wire();
}

double signedPolygonArea2D(const std::vector<Eigen::Vector2d>& poly)
{
    double sum = 0.0;
    for (size_t i = 0; i < poly.size(); ++i) {
        const auto& a = poly[i];
        const auto& b = poly[(i + 1ULL) % poly.size()];
        sum += a.x() * b.y() - b.x() * a.y();
    }
    return 0.5 * sum;
}

struct OpenSeg2D {
    std::vector<Eigen::Vector2d> pts;
    double minRadiusMm = 1e9;
};

std::vector<OpenSeg2D> extractOpenSegments2D(const Sketch& sketch)
{
    std::vector<OpenSeg2D> segs;
    for (const SketchLine* ln : sketch.lines()) {
        if (!ln || ln->isConstruction() || !ln->startPoint() || !ln->endPoint()) continue;
        const Eigen::Vector2d a(ln->startPoint()->x(), ln->startPoint()->y());
        const Eigen::Vector2d b(ln->endPoint()->x(), ln->endPoint()->y());
        if ((b - a).norm() > 1e-5) segs.push_back({{a, b}, 1e9});
    }
    for (const SketchArc* arc : sketch.arcs()) {
        if (!arc || arc->isConstruction() || !arc->center() || !arc->startPoint() || !arc->endPoint()) continue;
        const double r = arc->radius();
        if (!std::isfinite(r) || r <= 1e-4) continue;
        const Eigen::Vector2d c(arc->center()->x(), arc->center()->y());
        const double a0 = arc->startAngle();
        const double a1 = arc->endAngle();
        double sweep = a1 - a0;
        if (sweep <= 1e-6) sweep += 2.0 * kPi;
        const int steps = std::max(8, static_cast<int>(std::ceil(sweep * 180.0 / kPi / 5.0)));
        OpenSeg2D s;
        s.minRadiusMm = r;
        s.pts.reserve(static_cast<size_t>(steps) + 1ULL);
        for (int i = 0; i <= steps; ++i) {
            const double ang = a0 + sweep * (static_cast<double>(i) / static_cast<double>(steps));
            s.pts.emplace_back(c.x() + r * std::cos(ang), c.y() + r * std::sin(ang));
        }
        segs.push_back(std::move(s));
    }
    return segs;
}

std::vector<std::vector<Eigen::Vector2d>> chainSegments(
    const std::vector<OpenSeg2D>& segs,
    double& outMinArcRadiusMm)
{
    outMinArcRadiusMm = 1e9;
    for (const auto& s : segs) outMinArcRadiusMm = std::min(outMinArcRadiusMm, s.minRadiusMm);

    std::vector<bool> used(segs.size(), false);
    std::vector<std::vector<Eigen::Vector2d>> chains;
    constexpr double kTol = 1e-2;

    for (size_t i = 0; i < segs.size(); ++i) {
        if (used[i] || segs[i].pts.size() < 2ULL) continue;
        used[i] = true;
        std::vector<Eigen::Vector2d> chain = segs[i].pts;
        bool grew = true;
        while (grew) {
            grew = false;
            for (size_t j = 0; j < segs.size(); ++j) {
                if (used[j] || segs[j].pts.size() < 2ULL) continue;
                const auto& sp = segs[j].pts;
                if ((chain.back() - sp.front()).norm() <= kTol) {
                    chain.insert(chain.end(), sp.begin() + 1, sp.end());
                    used[j] = true; grew = true;
                } else if ((chain.back() - sp.back()).norm() <= kTol) {
                    for (auto it = sp.rbegin() + 1; it != sp.rend(); ++it) chain.push_back(*it);
                    used[j] = true; grew = true;
                } else if ((chain.front() - sp.back()).norm() <= kTol) {
                    chain.insert(chain.begin(), sp.begin(), sp.end() - 1);
                    used[j] = true; grew = true;
                } else if ((chain.front() - sp.front()).norm() <= kTol) {
                    std::vector<Eigen::Vector2d> rev(sp.rbegin(), sp.rend() - 1);
                    chain.insert(chain.begin(), rev.begin(), rev.end());
                    used[j] = true; grew = true;
                }
            }
        }
        chains.push_back(std::move(chain));
    }
    return chains;
}

std::vector<Eigen::Vector2d> offsetOpenPolyline(
    const std::vector<Eigen::Vector2d>& chain,
    double offset)
{
    const size_t n = chain.size();
    std::vector<Eigen::Vector2d> out;
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if (i == 0) {
            Eigen::Vector2d d = (chain[1] - chain[0]).normalized();
            Eigen::Vector2d norm(-d.y(), d.x());
            out.push_back(chain[0] + norm * offset);
        } else if (i + 1ULL == n) {
            Eigen::Vector2d d = (chain[n - 1] - chain[n - 2]).normalized();
            Eigen::Vector2d norm(-d.y(), d.x());
            out.push_back(chain[n - 1] + norm * offset);
        } else {
            Eigen::Vector2d d1 = (chain[i] - chain[i - 1]).normalized();
            Eigen::Vector2d d2 = (chain[i + 1] - chain[i]).normalized();
            Eigen::Vector2d n1(-d1.y(), d1.x());
            Eigen::Vector2d n2(-d2.y(), d2.x());
            Eigen::Vector2d bis = n1 + n2;
            const double bl = bis.norm();
            if (bl < 1e-5) {
                out.push_back(chain[i] + n1 * offset);
            } else {
                bis /= bl;
                const double cosHalf = std::max(0.25, bis.dot(n1));
                const double miterScale = std::min(3.0, 1.0 / cosHalf);
                out.push_back(chain[i] + bis * (offset * miterScale));
            }
        }
    }
    return out;
}

TopoDS_Face makeRibbonFaceFromOpenChain(
    const Geometry::Plane& plane,
    const std::vector<Eigen::Vector2d>& chain,
    double offLeft,
    double offRight)
{
    if (chain.size() < 2ULL || std::abs(offRight - offLeft) <= 1e-6) return TopoDS_Face();
    const auto leftCurve = offsetOpenPolyline(chain, offRight);
    const auto rightCurve = offsetOpenPolyline(chain, offLeft);

    std::vector<Eigen::Vector2d> poly;
    poly.reserve(leftCurve.size() + rightCurve.size());
    for (const auto& p : leftCurve) poly.push_back(p);
    for (auto it = rightCurve.rbegin(); it != rightCurve.rend(); ++it) poly.push_back(*it);
    if (signedPolygonArea2D(poly) < 0.0) std::reverse(poly.begin(), poly.end());

    const TopoDS_Wire w = buildClosed2DWireOnPlane(plane, poly);
    if (w.IsNull()) return TopoDS_Face();
    const gp_Pln gPln(
        gp_Pnt(plane.origin().x(), plane.origin().y(), plane.origin().z()),
        gp_Dir(plane.normal().x(), plane.normal().y(), plane.normal().z()));
    BRepBuilderAPI_MakeFace mf(gPln, w, Standard_True);
    if (!mf.IsDone()) return TopoDS_Face();
    TopoDS_Face f = mf.Face();
    if (faceArea(f) <= 1e-4) return TopoDS_Face();
    return f;
}

TopoDS_Face makeClosedThinRibbonFace(
    const Geometry::Plane& plane,
    const TopoDS_Face& baseFace,
    double offLeft,
    double offRight)
{
    try {
        TopoDS_Wire outerW = BRepTools::OuterWire(baseFace);
        if (outerW.IsNull()) return TopoDS_Face();

        auto makeOffsetWire = [&](double dist) -> TopoDS_Wire {
            if (std::abs(dist) <= 1e-6) return outerW;
            BRepOffsetAPI_MakeOffset mo(baseFace, GeomAbs_Arc, Standard_False);
            mo.Perform(dist);
            if (!mo.IsDone()) return TopoDS_Wire();
            TopExp_Explorer we(mo.Shape(), TopAbs_WIRE);
            return we.More() ? TopoDS::Wire(we.Current()) : TopoDS_Wire();
        };

        const double outerDist = std::max(offLeft, offRight);
        const double innerDist = std::min(offLeft, offRight);
        TopoDS_Wire wOuter = makeOffsetWire(outerDist);
        TopoDS_Wire wInner = makeOffsetWire(innerDist);
        if (wOuter.IsNull() || wInner.IsNull()) return TopoDS_Face();

        const gp_Pln gPln(
            gp_Pnt(plane.origin().x(), plane.origin().y(), plane.origin().z()),
            gp_Dir(plane.normal().x(), plane.normal().y(), plane.normal().z()));
        BRepBuilderAPI_MakeFace mfOuter(gPln, wOuter, Standard_True);
        if (!mfOuter.IsDone()) return TopoDS_Face();
        BRepBuilderAPI_MakeFace mfInnerTest(gPln, wInner, Standard_True);
        if (!mfInnerTest.IsDone()) return TopoDS_Face();
        if (faceArea(mfOuter.Face()) <= faceArea(mfInnerTest.Face()) + 1e-4) return TopoDS_Face();

        BRepBuilderAPI_MakeFace mfFinal(mfOuter.Face());
        mfFinal.Add(TopoDS::Wire(wInner.Reversed()));
        if (!mfFinal.IsDone()) return TopoDS_Face();
        TopoDS_Face res = mfFinal.Face();
        if (BRepCheck_Analyzer(res).IsValid() != Standard_True) {
            BRepBuilderAPI_MakeFace mfAlt(mfOuter.Face());
            mfAlt.Add(wInner);
            if (mfAlt.IsDone() && BRepCheck_Analyzer(mfAlt.Face()).IsValid() == Standard_True) {
                res = mfAlt.Face();
            }
        }
        return (faceArea(res) > 1e-4) ? res : TopoDS_Face();
    } catch (const Standard_Failure&) {
        return TopoDS_Face();
    }
}

TopoDS_Shape buildFallbackTaperedSolid(
    const TopoDS_Shape& singleSolid,
    const gp_Vec& unitDir,
    double depth,
    double draftRad,
    bool draftOutward)
{
    try {
        // Find neutral planar cap face whose normal opposes pullDir (at the base of prism)
        TopoDS_Face baseFace;
        double bestDot = 1e9;
        for (TopExp_Explorer fe(singleSolid, TopAbs_FACE); fe.More(); fe.Next()) {
            TopoDS_Face f = TopoDS::Face(fe.Current());
            BRepAdaptor_Surface surf(f);
            if (surf.GetType() != GeomAbs_Plane) continue;
            gp_Dir fn = surf.Plane().Axis().Direction();
            if (f.Orientation() == TopAbs_REVERSED) fn.Reverse();
            const double d = fn.X() * unitDir.X() + fn.Y() * unitDir.Y() + fn.Z() * unitDir.Z();
            if (d < -0.95 && d < bestDot) {
                bestDot = d;
                baseFace = f;
            }
        }
        if (baseFace.IsNull()) return TopoDS_Shape();

        const double delta = (draftOutward ? 1.0 : -1.0) * depth * std::tan(draftRad);
        TopoDS_Wire baseWire = BRepTools::OuterWire(baseFace);
        BRepOffsetAPI_MakeOffset mo(baseFace, GeomAbs_Arc, Standard_False);
        mo.Perform(delta);
        if (!mo.IsDone()) return TopoDS_Shape();
        TopExp_Explorer we(mo.Shape(), TopAbs_WIRE);
        if (!we.More()) return TopoDS_Shape();
        TopoDS_Wire topWire = TopoDS::Wire(we.Current());

        gp_Trsf lift;
        lift.SetTranslation(unitDir * depth);
        topWire = TopoDS::Wire(BRepBuilderAPI_Transform(topWire, lift, Standard_True).Shape());

        BRepOffsetAPI_ThruSections loft(Standard_True, Standard_True, 1e-4);
        loft.AddWire(baseWire);
        loft.AddWire(topWire);
        loft.Build();
        if (!loft.IsDone() || !isValidSolidShape(loft.Shape())) return TopoDS_Shape();
        return loft.Shape();
    } catch (const Standard_Failure&) {
        return TopoDS_Shape();
    }
}

} // namespace

bool ExtrudeDraftAndThinOps::sketchHasOpenGeometry(const Sketch& sketch)
{
    if (sketch.isClosed()) return false;
    for (const SketchLine* ln : sketch.lines()) {
        if (ln && !ln->isConstruction()) return true;
    }
    for (const SketchArc* arc : sketch.arcs()) {
        if (arc && !arc->isConstruction()) return true;
    }
    return false;
}

std::vector<TopoDS_Face> ExtrudeDraftAndThinOps::buildThinProfileFaces(
    const Sketch& sketch,
    const ThinFeatureSpec& spec,
    QString* errorOut)
{
    std::vector<TopoDS_Face> result;
    if (!spec.enabled) return result;
    if (!std::isfinite(spec.thickness1Mm) || spec.thickness1Mm <= 1e-4) {
        if (errorOut) *errorOut = QStringLiteral("ERR_THIN_INVALID: Thin wall thickness T1 must be > 0.0001 mm.");
        return result;
    }
    if (spec.mode == ThinDirectionMode::TwoDirection &&
        (!std::isfinite(spec.thickness2Mm) || spec.thickness2Mm <= 1e-4)) {
        if (errorOut) *errorOut = QStringLiteral("ERR_THIN_INVALID: Thin wall thickness T2 must be > 0.0001 mm.");
        return result;
    }

    double offLeft = 0.0, offRight = 0.0;
    computeSignedOffsets(spec, offLeft, offRight);

    if (sketch.isClosed()) {
        const auto baseFaces = sketch.toFaces();
        for (const TopoDS_Face& bf : baseFaces) {
            if (bf.IsNull()) continue;
            TopoDS_Face rf = makeClosedThinRibbonFace(sketch.plane(), bf, offLeft, offRight);
            if (!rf.IsNull()) result.push_back(rf);
        }
        if (result.empty() && errorOut) {
            *errorOut = QStringLiteral("ERR_THIN_SELF_INTERSECT: Thin wall thickness exceeds closed profile inner radius.");
        }
        return result;
    }

    const auto segs = extractOpenSegments2D(sketch);
    if (segs.empty()) {
        if (errorOut) *errorOut = QStringLiteral("ERR_THIN_EMPTY: Sketch has no open lines or arcs for Thin Feature.");
        return result;
    }
    double minArcRadius = 1e9;
    const auto chains = chainSegments(segs, minArcRadius);
    const double maxHalfOff = std::max(std::abs(offLeft), std::abs(offRight));
    if (minArcRadius < 1e8 && maxHalfOff >= minArcRadius - 1e-3) {
        if (errorOut) {
            *errorOut = QStringLiteral("ERR_THIN_SELF_INTERSECT: Thin offset (%1 mm) >= arc radius (%2 mm).")
                .arg(maxHalfOff, 0, 'f', 2).arg(minArcRadius, 0, 'f', 2);
        }
        return result;
    }

    for (const auto& ch : chains) {
        TopoDS_Face rf = makeRibbonFaceFromOpenChain(sketch.plane(), ch, offLeft, offRight);
        if (!rf.IsNull()) result.push_back(rf);
    }
    if (result.empty() && errorOut) {
        *errorOut = QStringLiteral("ERR_THIN_BUILD_FAILED: Open sketch could not form a valid thin ribbon face.");
    }
    return result;
}

TopoDS_Shape ExtrudeDraftAndThinOps::applyDraftAngle(
    const TopoDS_Shape& prismShape, const Geometry::Plane& neutralPlane,
    const gp_Vec& pullUnitDir, double depthMm, double draftAngleDeg, bool draftOutward, QString* errorOut)
{
    if (prismShape.IsNull() || std::abs(draftAngleDeg) <= 1e-6) return prismShape;
    if (!std::isfinite(draftAngleDeg) || draftAngleDeg < 0.0 || draftAngleDeg >= 85.0) {
        if (errorOut) *errorOut = QStringLiteral("ERR_DRAFT_INVALID: Draft angle must be in [0, 85) degrees.");
        return TopoDS_Shape();
    }
    const double rad = draftAngleDeg * kPi / 180.0;
    const double signedRad = draftOutward ? -rad : rad;
    const gp_Dir pullDir(pullUnitDir.X(), pullUnitDir.Y(), pullUnitDir.Z());
    const gp_Pln neutralPln(gp_Pnt(neutralPlane.origin().x(), neutralPlane.origin().y(), neutralPlane.origin().z()), pullDir);
    BRep_Builder bld; TopoDS_Compound outComp; bld.MakeCompound(outComp); int solidCount = 0;

    for (TopExp_Explorer se(prismShape, TopAbs_SOLID); se.More(); se.Next()) {
        const TopoDS_Shape solid = se.Current();
        const double origVol = shapeVolume(solid);
        TopoDS_Shape drafted; bool occtOk = false;
        try {
            BRepOffsetAPI_DraftAngle da(solid); int addedSides = 0; bool okSides = true;
            for (TopExp_Explorer fe(solid, TopAbs_FACE); fe.More(); fe.Next()) {
                TopoDS_Face f = TopoDS::Face(fe.Current());
                BRepAdaptor_Surface surf(f);
                const GeomAbs_SurfaceType st = surf.GetType();
                if (st == GeomAbs_Plane && std::abs(surf.Plane().Axis().Direction().Dot(pullDir)) > 0.90) continue;
                if (st == GeomAbs_Plane || st == GeomAbs_Cylinder || st == GeomAbs_Cone) {
                    da.Add(f, pullDir, signedRad, neutralPln, Standard_True);
                    if (!da.AddDone()) { okSides = false; break; }
                    ++addedSides;
                } else { okSides = false; }
            }
            if (okSides && addedSides > 0) {
                da.Build();
                if (da.IsDone() && isValidSolidShape(da.Shape())) {
                    const double newVol = shapeVolume(da.Shape());
                    if (draftOutward ? (newVol > origVol) : (newVol < origVol && newVol > 1e-3)) { drafted = da.Shape(); occtOk = true; }
                }
            }
        } catch (const Standard_Failure&) { occtOk = false; }
        if (!occtOk) {
            drafted = buildFallbackTaperedSolid(solid, pullUnitDir, depthMm, rad, draftOutward);
            if (!isValidSolidShape(drafted)) {
                if (errorOut) *errorOut = QStringLiteral("ERR_DRAFT_APEX_COLLAPSE: Draft %1 deg collapses over %2 mm.").arg(draftAngleDeg, 0, 'f', 1).arg(depthMm, 0, 'f', 1);
                return TopoDS_Shape();
            }
        }
        bld.Add(outComp, drafted); ++solidCount;
    }
    if (solidCount == 0) return TopoDS_Shape();
    if (solidCount == 1) { TopExp_Explorer se(outComp, TopAbs_SOLID); return se.Current(); }
    return outComp;
}

bool ExtrudeDraftAndThinOps::checkThinFacesClearOfAxis(
    const std::vector<TopoDS_Face>& faces, const Geometry::Plane& sketchPlane,
    const gp_Ax1& revolAxis, QString* errorOut)
{
    const Eigen::Vector3d axO(revolAxis.Location().X(), revolAxis.Location().Y(), revolAxis.Location().Z());
    const Eigen::Vector3d axD(revolAxis.Direction().X(), revolAxis.Direction().Y(), revolAxis.Direction().Z());
    const Eigen::Vector3d nHat(sketchPlane.normal().x(), sketchPlane.normal().y(), sketchPlane.normal().z());
    if (std::abs(axD.dot(nHat.normalized())) > 1e-3) return true;
    const Eigen::Vector3d perp = nHat.normalized().cross(axD.normalized()).normalized();
    for (const TopoDS_Face& f : faces) {
        double minSd = std::numeric_limits<double>::infinity(), maxSd = -std::numeric_limits<double>::infinity();
        for (TopExp_Explorer ve(f, TopAbs_VERTEX); ve.More(); ve.Next()) {
            const gp_Pnt p = BRep_Tool::Pnt(TopoDS::Vertex(ve.Current()));
            const double sd = (Eigen::Vector3d(p.X(), p.Y(), p.Z()) - axO).dot(perp);
            minSd = std::min(minSd, sd); maxSd = std::max(maxSd, sd);
        }
        if (minSd < -1e-3 && maxSd > 1e-3) {
            if (errorOut) *errorOut = QStringLiteral("ERR_THIN_REVOLVE_AXIS_CROSS: Thin wall profile crosses the revolution axis.");
            return false;
        }
    }
    return true;
}

} // namespace TubeCAD::Model
