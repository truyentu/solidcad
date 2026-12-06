/**
 * @file Instant3DManipulatorOps.cpp
 * @brief Face & sharp-edge geometry extraction, handle resolution (Extrude/Offset/Push-Pull/Sketch/Fillet/Chamfer/Revolve), and snapping
 */

#include "Instant3DManipulatorOps.h"
#include "Instant3DManipulatorInternal.h"

#include <Eigen/Geometry>

#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Core/ViewOrientationMath.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Geom2d_Curve.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_ListIteratorOfListOfShape.hxx>
#include <TopoDS.hxx>
#include <gp_Ax1.hxx>
#include <gp_Dir.hxx>
#include <gp_Pln.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::AppShell {

namespace Detail {

Eigen::Vector3d sketchProfileAnchor3D(const TubeCAD::Model::Sketch& sk)
{
    const auto& pl = sk.plane();
    const auto profs = sk.closedProfiles();
    if (!profs.empty() && !profs.front().outerPolygon2D.empty()) {
        Eigen::Vector2d c = Eigen::Vector2d::Zero();
        for (const auto& pt : profs.front().outerPolygon2D) c += pt;
        c /= static_cast<double>(profs.front().outerPolygon2D.size());
        const auto w = pl.toWorld3D(c.x(), c.y());
        return Eigen::Vector3d(w.x(), w.y(), w.z());
    }
    return Eigen::Vector3d(pl.origin().x(), pl.origin().y(), pl.origin().z());
}

void resolveDepth1AndFlip(const Instant3DHandleSpec& startSpec, double snappedVal,
                          double& outDepth, bool& outFlip)
{
    const bool crossedZero = (snappedVal < 0.0);
    outFlip = crossedZero ? !startSpec.startFlipped : startSpec.startFlipped;
    outDepth = std::max(0.5, std::abs(snappedVal));
}

} // namespace Detail

namespace {

void resolveEdgeModifierAnchor(const TopoDS_Shape& shape, const std::vector<TubeCAD::Model::TopoRef>& refs,
                               Eigen::Vector3d& outBase, Eigen::Vector3d& outDir)
{
    Bnd_Box box; BRepBndLib::Add(shape, box);
    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0; box.Get(x0, y0, z0, x1, y1, z1);
    const Eigen::Vector3d center(0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1));
    if (!refs.empty()) {
        const auto& c = refs.front().centroid;
        outBase = Eigen::Vector3d(c[0], c[1], c[2]);
        const Eigen::Vector3d d = outBase - center;
        outDir = (d.norm() > 1e-6) ? d.normalized() : Eigen::Vector3d(1.0, 1.0, 1.0).normalized();
    } else {
        outBase = Eigen::Vector3d(x1, y1, z1);
        outDir = Eigen::Vector3d(1.0, 1.0, 1.0).normalized();
    }
}

bool evalFaceNormalAtEdgeParam(const TopoDS_Face& face, const TopoDS_Edge& rawEdge, double uParam,
                               Eigen::Vector3d& outCent, Eigen::Vector3d& outNorm)
{
    if (face.IsNull()) return false;
    try {
        GProp_GProps props; BRepGProp::SurfaceProperties(face, props);
        const gp_Pnt c = props.CentreOfMass();
        outCent = Eigen::Vector3d(c.X(), c.Y(), c.Z());
        const TopoDS_Face rawFace = TopoDS::Face(face.Oriented(TopAbs_FORWARD));
        BRepAdaptor_Surface surf(rawFace);
        const bool rev = (face.Orientation() == TopAbs_REVERSED);
        if (surf.GetType() == GeomAbs_Plane) {
            gp_Dir n = surf.Plane().Axis().Direction(); if (rev) n.Reverse();
            outNorm = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
            return true;
        }
        double u = 0.5 * (surf.FirstUParameter() + surf.LastUParameter());
        double v = 0.5 * (surf.FirstVParameter() + surf.LastVParameter());
        double cf = 0.0, cl = 0.0;
        if (const Handle(Geom2d_Curve) pc = BRep_Tool::CurveOnSurface(rawEdge, rawFace, cf, cl); !pc.IsNull()) {
            const gp_Pnt2d uv = pc->Value(uParam); u = uv.X(); v = uv.Y();
        }
        BRepLProp_SLProps slp(surf, u, v, 1, 1e-6);
        if (slp.IsNormalDefined()) {
            gp_Dir n = slp.Normal(); if (rev) n.Reverse();
            outNorm = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
            return true;
        }
    } catch (const Standard_Failure&) {}
    return false;
}

Eigen::Vector3d resolveRevolveTangentDir(const TubeCAD::Model::Sketch& sk,
                                         bool useX, bool useY, bool useAutoCLine,
                                         const gp_Ax1& fallbackAx, bool reversed,
                                         const Eigen::Vector3d& anchor)
{
    const auto& pl = sk.plane();
    gp_Ax1 ax = fallbackAx;
    if (useAutoCLine) TubeCAD::Model::RevolveFeature::resolveAutoCenterlineAxis(sk, ax);
    else if (useX) {
        const auto x = pl.xAxis().normalized();
        ax = gp_Ax1(gp_Pnt(pl.origin().x(), pl.origin().y(), pl.origin().z()), gp_Dir(x.x(), x.y(), x.z()));
    } else if (useY) {
        const auto y = pl.yAxis().normalized();
        ax = gp_Ax1(gp_Pnt(pl.origin().x(), pl.origin().y(), pl.origin().z()), gp_Dir(y.x(), y.y(), y.z()));
    }
    const Eigen::Vector3d axO(ax.Location().X(), ax.Location().Y(), ax.Location().Z());
    const Eigen::Vector3d axD = Eigen::Vector3d(ax.Direction().X(), ax.Direction().Y(), ax.Direction().Z()).normalized();
    const Eigen::Vector3d rad = anchor - (axO + axD * (anchor - axO).dot(axD));
    Eigen::Vector3d tang = axD.cross(rad);
    if (tang.norm() <= 1e-6) {
        const auto n = pl.normal().normalized();
        tang = Eigen::Vector3d(n.x(), n.y(), n.z());
    } else {
        tang.normalize();
    }
    return reversed ? -tang : tang;
}

} // namespace

ProjectedHandleAxis2D Instant3DManipulatorOps::projectHandleAxisToScreen(
    const Instant3DHandleSpec& spec, const Eigen::Vector3d& cameraPosWorld, const WorldToScreenFunc& worldToScreenF)
{
    ProjectedHandleAxis2D res;
    if (!worldToScreenF || !spec.baseWorld.allFinite() || !spec.dirWorld.allFinite()) return res;
    const double dirNorm = spec.dirWorld.norm();
    if (dirNorm <= 1e-9) return res;
    const Eigen::Vector3d unitDir3D = (spec.dirWorld / dirNorm) * (spec.displaySpanMm < 0.0 ? -1.0 : 1.0);

    QPointF baseF, refEndF;
    if (!worldToScreenF(spec.baseWorld, baseF)) return res;
    const double camDist = cameraPosWorld.allFinite() ? std::max(80.0, (spec.baseWorld - cameraPosWorld).norm()) : 400.0;
    const double refWorldLen = std::clamp(0.18 * camDist, 60.0, 800.0);
    if (!worldToScreenF(spec.baseWorld + unitDir3D * refWorldLen, refEndF)) return res;

    const QPointF dirVec = refEndF - baseF;
    const double dirLenPx = std::hypot(dirVec.x(), dirVec.y());
    if (dirLenPx >= 1.2) { res.unitScreenDir = dirVec / dirLenPx; res.pixelsPerMm = std::max(0.25, dirLenPx / refWorldLen); }
    else { res.unitScreenDir = QPointF(0.0, -1.0); res.pixelsPerMm = 1.2; }

    const double spanMm = std::max(12.0, std::abs(spec.displaySpanMm));
    QPointF rawTipF = baseF + res.unitScreenDir * 48.0;
    const double projSpanPx = worldToScreenF(spec.baseWorld + unitDir3D * spanMm, rawTipF)
        ? std::hypot(rawTipF.x() - baseF.x(), rawTipF.y() - baseF.y()) : 0.0;
    const QPointF exactTipF = baseF + res.unitScreenDir * std::max(48.0, projSpanPx);
    res.valid = true;
    res.basePx = QPoint(static_cast<int>(std::lround(baseF.x())), static_cast<int>(std::lround(baseF.y())));
    res.tipPx = QPoint(static_cast<int>(std::lround(exactTipF.x())), static_cast<int>(std::lround(exactTipF.y())));
    return res;
}

TopoDS_Face Instant3DManipulatorOps::faceAtIndex(const TopoDS_Shape& shape, int faceIndex)
{
    if (shape.IsNull() || faceIndex < 0) return TopoDS_Face();
    int idx = 0;
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next(), ++idx)
        if (idx == faceIndex) return TopoDS::Face(exp.Current());
    return TopoDS_Face();
}

bool Instant3DManipulatorOps::computeFaceCentroidAndNormal(
    const TopoDS_Shape& shape, int faceIndex,
    Eigen::Vector3d& outCentroid, Eigen::Vector3d& outOutwardNormal, bool& outIsPlanar)
{
    const TopoDS_Face face = faceAtIndex(shape, faceIndex);
    if (face.IsNull()) return false;
    try {
        GProp_GProps props; BRepGProp::SurfaceProperties(face, props);
        const gp_Pnt c = props.CentreOfMass();
        outCentroid = Eigen::Vector3d(c.X(), c.Y(), c.Z());
        if (!outCentroid.allFinite()) return false;
        BRepAdaptor_Surface surf(face);
        const bool reversed = (face.Orientation() == TopAbs_REVERSED);
        if (surf.GetType() == GeomAbs_Plane) {
            outIsPlanar = true;
            gp_Dir n = surf.Plane().Axis().Direction(); if (reversed) n.Reverse();
            outOutwardNormal = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
            const gp_Pnt plnLoc = surf.Plane().Location();
            outCentroid -= outOutwardNormal * (outCentroid - Eigen::Vector3d(plnLoc.X(), plnLoc.Y(), plnLoc.Z())).dot(outOutwardNormal);
            return true;
        }
        outIsPlanar = false;
        BRepLProp_SLProps slp(surf, 0.5 * (surf.FirstUParameter() + surf.LastUParameter()),
                              0.5 * (surf.FirstVParameter() + surf.LastVParameter()), 1, 1e-6);
        if (slp.IsNormalDefined()) {
            gp_Dir n = slp.Normal(); if (reversed) n.Reverse();
            outOutwardNormal = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
        } else outOutwardNormal = Eigen::Vector3d::UnitZ();
        return true;
    } catch (const Standard_Failure&) { return false; }
}

bool Instant3DManipulatorOps::extractPlanarSketchFrameFromFace(
    const TopoDS_Shape& shape, int faceIndex, TubeCAD::Geometry::Plane& outPlane)
{
    Eigen::Vector3d centroid, outwardNormal;
    bool isPlanar = false;
    if (!computeFaceCentroidAndNormal(shape, faceIndex, centroid, outwardNormal, isPlanar) || !isPlanar) return false;
    try {
        const gp_Pln orientedPln(gp_Pnt(centroid.x(), centroid.y(), centroid.z()),
                                 gp_Dir(outwardNormal.x(), outwardNormal.y(), outwardNormal.z()));
        const gp_Dir xDir = orientedPln.XAxis().Direction();
        outPlane = TubeCAD::Geometry::Plane(
            TubeCAD::Geometry::Point3(centroid.x(), centroid.y(), centroid.z()),
            TubeCAD::Geometry::Vector3(outwardNormal.x(), outwardNormal.y(), outwardNormal.z()),
            TubeCAD::Geometry::Vector3(xDir.X(), xDir.Y(), xDir.Z()));
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

bool Instant3DManipulatorOps::buildSharpEdgeContext(
    const TopoDS_Shape& shape, int featureId, int bodyId,
    const TopoDS_Edge& edge, SelectedSolidEdgeContext& outCtx,
    const TubeCAD::Model::FeatureShapeHistory* shapeHistory)
{
    if (shape.IsNull() || edge.IsNull() || BRep_Tool::Degenerated(edge)) return false;
    try {
        TopTools_IndexedDataMapOfShapeListOfShape edgeFaceMap;
        TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeFaceMap);
        if (!edgeFaceMap.Contains(edge)) return false;
        const auto& adjFaces = edgeFaceMap.FindFromKey(edge);
        if (adjFaces.Extent() < 2) return false;
        const TopoDS_Face f1 = TopoDS::Face(adjFaces.First());
        TopoDS_Face f2;
        for (TopTools_ListIteratorOfListOfShape it(adjFaces); it.More(); it.Next()) {
            const TopoDS_Face cand = TopoDS::Face(it.Value());
            if (cand.IsSame(f1)) continue;
            if (f2.IsNull()) f2 = cand;
            else if (!cand.IsSame(f2)) return false;
        }
        if (f2.IsNull()) return false;

        const TopoDS_Edge rawEdge = TopoDS::Edge(edge.Oriented(TopAbs_FORWARD));
        BRepAdaptor_Curve curve(rawEdge);
        const double uMid = 0.5 * (curve.FirstParameter() + curve.LastParameter());
        gp_Pnt pMid; gp_Vec vTan;
        curve.D1(uMid, pMid, vTan);
        if (vTan.Magnitude() <= 1e-7) return false;
        const Eigen::Vector3d mid(pMid.X(), pMid.Y(), pMid.Z());
        const Eigen::Vector3d tRaw = Eigen::Vector3d(vTan.X(), vTan.Y(), vTan.Z()).normalized();

        Eigen::Vector3d c1, n1, c2, n2;
        if (!evalFaceNormalAtEdgeParam(f1, rawEdge, uMid, c1, n1) ||
            !evalFaceNormalAtEdgeParam(f2, rawEdge, uMid, c2, n2) || n1.dot(n2) > 0.992) return false;

        auto inFaceDir = [&](const TopoDS_Face& f, const Eigen::Vector3d& n, const Eigen::Vector3d& fb, const Eigen::Vector3d& c) {
            for (TopExp_Explorer ex(f, TopAbs_EDGE); ex.More(); ex.Next()) {
                if (!ex.Current().IsSame(edge)) continue;
                const Eigen::Vector3d u = n.cross((ex.Current().Orientation() == TopAbs_REVERSED) ? -tRaw : tRaw);
                if (u.norm() > 1e-6) return u.normalized();
            }
            Eigen::Vector3d u = n.cross(tRaw); u = (u.norm() > 1e-6) ? u.normalized() : fb;
            return ((c - mid).dot(u) < 0.0) ? -u : u;
        };
        const Eigen::Vector3d u1 = inFaceDir(f1, n1, -n2, c1), u2 = inFaceDir(f2, n2, -n1, c2);

        Eigen::Vector3d bisec = u1 + u2;
        if (bisec.norm() <= 1e-6) bisec = -(n1 + n2);
        bisec = (bisec.norm() > 1e-6) ? bisec.normalized() : Eigen::Vector3d(1.0, 1.0, 1.0).normalized();

        outCtx.featureId = featureId;
        outCtx.bodyId = bodyId;
        outCtx.edgeRef = TubeCAD::Model::SolidEdgeSelector::captureEdgeRef(bodyId, featureId, edge, shape, shapeHistory);
        outCtx.midpointWorld = mid;
        outCtx.setbackDir1World = u1;
        outCtx.setbackDir2World = u2;
        outCtx.bisectorDirWorld = bisec;
        if (outCtx.label.isEmpty()) outCtx.label = QStringLiteral("3D Sharp Edge");
        return true;
    } catch (const Standard_Failure&) { return false; }
}

Instant3DResolvedHandles Instant3DManipulatorOps::resolveIdleHandles(
    TubeCAD::Model::PartDocument* doc, int selectedFeatureId, int selectedSketchId,
    const std::optional<SelectedSolidFaceContext>& selectedFace,
    const std::optional<SelectedSolidEdgeContext>& selectedEdge)
{
    Instant3DResolvedHandles out;
    if (!doc) return out;

    // 0. Selected Sharp 3D Solid Edge -> Fillet R / Chamfer D / Asymmetric Chamfer D1 x D2
    if (selectedEdge.has_value() && selectedEdge->featureId >= 0) {
        if (auto* feat = doc->feature(selectedEdge->featureId);
            feat && !feat->isSuppressed() && !doc->isFeatureRolledBack(feat->id()) && feat->hasShape()) {
            const auto& ec = *selectedEdge;
            if (ec.mode == EdgeInstantMode::Fillet) {
                out.primary = {Instant3DTargetKind::SharpEdgeFillet, feat->id(), -1, -1, ec.midpointWorld, ec.bisectorDirWorld, 0.0, 26.0, false, QStringLiteral("Fillet R"), QStringLiteral("mm"), ec.edgeRef};
                return out;
            }
            if (ec.mode == EdgeInstantMode::ChamferSym) {
                out.primary = {Instant3DTargetKind::SharpEdgeChamferSym, feat->id(), -1, -1, ec.midpointWorld, ec.bisectorDirWorld, 0.0, 26.0, false, QStringLiteral("Chamfer D"), QStringLiteral("mm"), ec.edgeRef};
                return out;
            }
            out.primary = {Instant3DTargetKind::SharpEdgeChamferD1, feat->id(), -1, -1, ec.midpointWorld, ec.setbackDir1World, 0.0, 26.0, false, QStringLiteral("Chamfer D1"), QStringLiteral("mm"), ec.edgeRef};
            out.secondary = {Instant3DTargetKind::SharpEdgeChamferD2, feat->id(), -1, -1, ec.midpointWorld, ec.setbackDir2World, 0.0, 26.0, false, QStringLiteral("Chamfer D2"), QStringLiteral("mm"), ec.edgeRef};
            return out;
        }
    }

    auto bindUnconsumedSketch = [&](TubeCAD::Model::Sketch* sk) -> bool {
        if (!sk || !sk->isClosed() || doc->isSketchUsedByFeature(sk)) return false;
        const auto n = sk->plane().normal().normalized();
        out.primary = {Instant3DTargetKind::SketchToExtrude, -1, sk->id(), -1, Detail::sketchProfileAnchor3D(*sk),
                       Eigen::Vector3d(n.x(), n.y(), n.z()), 0.0, 30.0, false, QStringLiteral("%1 -> Extrude").arg(sk->name()), QStringLiteral("mm")};
        return true;
    };

    auto resolveOffIdx = [](const TubeCAD::Model::OffsetFaceFeature* off) -> int {
        if (off->faceRef().isValidRef()) {
            const TopoDS_Shape& pShape = off->targetBody()->shape();
            const auto r = TubeCAD::Model::TopoRefResolver::resolveFace(
                off->faceRef(), pShape, off->targetBody()->id(), off->targetBody()->shapeHistory());
            int k = 0;
            if (r.isValid()) for (TopExp_Explorer ex(pShape, TopAbs_FACE); ex.More(); ex.Next(), ++k)
                if (ex.Current().IsSame(r.shape)) return k;
        }
        return off->faceIndex();
    };

    auto bindFeatureDefault = [&](TubeCAD::Model::IFeature* cand) -> bool {
        if (!cand || cand->isSuppressed() || doc->isFeatureRolledBack(cand->id())) return false;

        if (auto* ext = dynamic_cast<TubeCAD::Model::ExtrudeFeature*>(cand); ext && ext->sketch()) {
            const auto& pl = ext->sketch()->plane();
            const Eigen::Vector3d skNorm = Eigen::Vector3d(pl.normal().x(), pl.normal().y(), pl.normal().z()).normalized();
            const Eigen::Vector3d effDir = ext->flipDirection() ? -skNorm : skNorm;
            const Eigen::Vector3d base = Detail::sketchProfileAnchor3D(*ext->sketch());

            if (ext->directionMode() == TubeCAD::Model::ExtrudeDirection::Symmetric) {
                const double half = std::max(12.0, 0.5 * ext->depth());
                out.primary = {Instant3DTargetKind::ExtrudeSymmetric, ext->id(), -1, -1,
                               base, skNorm, ext->depth(), half, false, ext->name(), QStringLiteral("mm")};
                out.secondary = {Instant3DTargetKind::ExtrudeSymmetric, ext->id(), -1, -1,
                                 base, -skNorm, ext->depth(), half, false,
                                 QStringLiteral("%1 (Sym)").arg(ext->name()), QStringLiteral("mm")};
                return true;
            }
            if (ext->directionMode() == TubeCAD::Model::ExtrudeDirection::TwoSides) {
                out.primary = {Instant3DTargetKind::ExtrudeDepth1, ext->id(), -1, -1,
                               base, effDir, ext->depth(), std::max(12.0, ext->depth()),
                               ext->flipDirection(), QStringLiteral("%1 Dir 1").arg(ext->name()), QStringLiteral("mm")};
                out.secondary = {Instant3DTargetKind::ExtrudeDepth2, ext->id(), -1, -1,
                                 base, -effDir, ext->depth2(), std::max(16.0, ext->depth2()),
                                 false, QStringLiteral("%1 Dir 2").arg(ext->name()), QStringLiteral("mm")};
                return true;
            }
            if (ext->directionMode() == TubeCAD::Model::ExtrudeDirection::Normal) {
                out.primary = {Instant3DTargetKind::ExtrudeDepth1, ext->id(), -1, -1,
                               base, effDir, ext->depth(), std::max(12.0, ext->depth()),
                               ext->flipDirection(), ext->name(), QStringLiteral("mm")};
                return true;
            }
        }

        if (auto* cut = dynamic_cast<TubeCAD::Model::CutExtrudeFeature*>(cand);
            cut && cut->sketch() && !cut->isThroughAll()) {
            const auto& pl = cut->sketch()->plane();
            const Eigen::Vector3d skNorm = Eigen::Vector3d(pl.normal().x(), pl.normal().y(), pl.normal().z()).normalized();
            const Eigen::Vector3d effDir = cut->isFlipDirection() ? -skNorm : skNorm;
            out.primary = {Instant3DTargetKind::ExtrudeDepth1, cut->id(), -1, -1,
                           Detail::sketchProfileAnchor3D(*cut->sketch()), effDir, cut->depth(),
                           std::max(12.0, cut->depth()), cut->isFlipDirection(), cut->name(), QStringLiteral("mm")};
            return true;
        }

        if (auto* off = dynamic_cast<TubeCAD::Model::OffsetFaceFeature*>(cand);
            off && off->targetBody() && off->targetBody()->hasShape()) {
            const int fIdx = resolveOffIdx(off);
            Eigen::Vector3d fc = Eigen::Vector3d::Zero(), fn = Eigen::Vector3d::UnitZ();
            bool planar = false;
            if (!computeFaceCentroidAndNormal(off->targetBody()->shape(), fIdx, fc, fn, planar)) return false;
            out.primary = {Instant3DTargetKind::OffsetFaceNormal, off->id(), -1, fIdx,
                           fc + fn * off->offsetMm(), fn, off->offsetMm(), std::max(16.0, std::abs(off->offsetMm())),
                           false, off->name(), QStringLiteral("mm")};
            return true;
        }

        if (auto* fil = dynamic_cast<TubeCAD::Model::FilletFeature*>(cand); fil && fil->hasShape()) {
            Eigen::Vector3d base, dir;
            resolveEdgeModifierAnchor(fil->shape(), fil->edgeRefs(), base, dir);
            out.primary = {Instant3DTargetKind::FilletRadius, fil->id(), -1, -1,
                           base, dir, fil->radius(), std::clamp(fil->radius() * 4.0, 18.0, 48.0),
                           false, QStringLiteral("%1 R").arg(fil->name()), QStringLiteral("mm")};
            return true;
        }

        if (auto* ch = dynamic_cast<TubeCAD::Model::ChamferFeature*>(cand); ch && ch->hasShape()) {
            Eigen::Vector3d base, dir;
            resolveEdgeModifierAnchor(ch->shape(), ch->edgeRefs(), base, dir);
            out.primary = {Instant3DTargetKind::ChamferDistance, ch->id(), -1, -1,
                           base, dir, ch->distance(), std::clamp(ch->distance() * 4.0, 18.0, 48.0),
                           false, ch->hasExplicitDistance2() ? QStringLiteral("%1 D1").arg(ch->name()) : QStringLiteral("%1 D").arg(ch->name()),
                           QStringLiteral("mm")};
            if (ch->hasExplicitDistance2()) {
                const Eigen::Vector3d ortho = (std::abs(dir.z()) < 0.9) ? dir.cross(Eigen::Vector3d::UnitZ()).normalized()
                                                                        : dir.cross(Eigen::Vector3d::UnitX()).normalized();
                out.secondary = {Instant3DTargetKind::ChamferDistance2, ch->id(), -1, -1,
                                 base, ortho, ch->distance2(), std::clamp(ch->distance2() * 4.0, 18.0, 48.0),
                                 false, QStringLiteral("%1 D2").arg(ch->name()), QStringLiteral("mm")};
            }
            return true;
        }

        if (auto* rev = dynamic_cast<TubeCAD::Model::RevolveFeature*>(cand); rev && rev->sketch()) {
            const Eigen::Vector3d base = Detail::sketchProfileAnchor3D(*rev->sketch());
            const Eigen::Vector3d tDir = resolveRevolveTangentDir(*rev->sketch(), rev->usesSketchXAxis(), rev->usesSketchYAxis(), rev->usesAutoCenterline(), rev->axis(), rev->isReverseDirection(), base);
            out.primary = {Instant3DTargetKind::RevolveAngle, rev->id(), -1, -1, base, tDir, rev->angle(), 32.0, false, rev->name(), QStringLiteral("°")};
            return true;
        }
        if (auto* crev = dynamic_cast<TubeCAD::Model::CutRevolveFeature*>(cand); crev && crev->sketch()) {
            const Eigen::Vector3d base = Detail::sketchProfileAnchor3D(*crev->sketch());
            const Eigen::Vector3d tDir = resolveRevolveTangentDir(*crev->sketch(), crev->usesSketchXAxis(), crev->usesSketchYAxis(), crev->usesAutoCenterline(), crev->axis(), crev->isReverseDirection(), base);
            out.primary = {Instant3DTargetKind::RevolveAngle, crev->id(), -1, -1, base, tDir, crev->angle(), 32.0, false, crev->name(), QStringLiteral("°")};
            return true;
        }
        return false;
    };

    if (selectedFace.has_value() && selectedFace->featureId >= 0 && selectedFace->faceIndex >= 0) {
        auto* feat = doc->feature(selectedFace->featureId);
        if (feat && !feat->isSuppressed() && !doc->isFeatureRolledBack(feat->id()) && feat->hasShape()) {
            const Eigen::Vector3d fNorm = selectedFace->outwardNormalWorld.normalized();
            if (auto* ext = dynamic_cast<TubeCAD::Model::ExtrudeFeature*>(feat);
                ext && ext->sketch() && ext->directionMode() <= TubeCAD::Model::ExtrudeDirection::TwoSides) {
                const auto& pl = ext->sketch()->plane();
                const Eigen::Vector3d skNorm = Eigen::Vector3d(pl.normal().x(), pl.normal().y(), pl.normal().z()).normalized();
                const Eigen::Vector3d effDir = ext->flipDirection() ? -skNorm : skNorm;
                if (selectedFace->isPlanar && fNorm.dot(effDir) > 0.985 && bindFeatureDefault(ext)) return out;
                if (selectedFace->isPlanar && ext->directionMode() == TubeCAD::Model::ExtrudeDirection::TwoSides &&
                    fNorm.dot(-effDir) > 0.985 && bindFeatureDefault(ext)) return out;
            }
            if (auto* off = dynamic_cast<TubeCAD::Model::OffsetFaceFeature*>(feat);
                off && off->targetBody() && off->targetBody()->hasShape()) {
                Eigen::Vector3d bc, bn; bool bp = false;
                if (computeFaceCentroidAndNormal(off->targetBody()->shape(), resolveOffIdx(off), bc, bn, bp) &&
                    fNorm.dot(bn) > 0.985 && bindFeatureDefault(off)) return out;
            }
            if (selectedFace->isPlanar) {
                std::optional<TubeCAD::Model::TopoRef> fRef = selectedFace->faceRef.isValidRef()
                    ? std::optional<TubeCAD::Model::TopoRef>(selectedFace->faceRef) : std::nullopt;
                out.primary = {Instant3DTargetKind::SideFacePushPull, feat->id(), -1, selectedFace->faceIndex,
                               selectedFace->centroidWorld, fNorm, 0.0, 28.0, false,
                               selectedFace->label.isEmpty() ? QStringLiteral("%1 Push/Pull").arg(feat->name()) : selectedFace->label,
                               QStringLiteral("mm"), std::nullopt, fRef};
                return out;
            }
        }
    }

    if (selectedSketchId >= 0 && bindUnconsumedSketch(doc->sketch(selectedSketchId))) return out;
    if (selectedFeatureId >= 0 && bindFeatureDefault(doc->feature(selectedFeatureId))) return out;
    if (!doc->sketches().empty()) {
        auto* latestSk = doc->sketches().back();
        const int latestFeatId = (!doc->features().empty() && doc->features().back()) ? doc->features().back()->id() : -1;
        if (latestSk && latestSk->id() > latestFeatId && bindUnconsumedSketch(latestSk)) return out;
    }
    const auto feats = doc->features();
    for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
        if (bindFeatureDefault(*it)) return out;
    }
    return out;
}

double Instant3DManipulatorOps::snapDraggedValue(
    const Instant3DHandleSpec& startSpec, double rawDeltaUnits, bool fineShift)
{
    const double rawVal = startSpec.currentValue + rawDeltaUnits;
    switch (startSpec.kind) {
    case Instant3DTargetKind::ExtrudeDepth1: {
        const double step = fineShift ? 0.5 : 5.0;
        double snapped = std::round(rawVal / step) * step;
        if (std::abs(snapped) < 0.5) snapped = (rawVal < 0.0) ? -step : step;
        return snapped;
    }
    case Instant3DTargetKind::ExtrudeDepth2:
    case Instant3DTargetKind::ExtrudeSymmetric:
        return TubeCAD::Model::ViewOrientationMath::snapInstant3DRulerValue(rawVal, fineShift, 1.0);
    case Instant3DTargetKind::OffsetFaceNormal:
    case Instant3DTargetKind::SideFacePushPull:
    case Instant3DTargetKind::SketchToExtrude: {
        const double step = fineShift ? 0.5 : 5.0;
        double snapped = std::round(rawVal / step) * step;
        if (startSpec.kind == Instant3DTargetKind::OffsetFaceNormal && std::abs(snapped) < 0.5) {
            snapped = (rawVal < 0.0) ? -0.5 : 0.5;
        }
        return snapped;
    }
    case Instant3DTargetKind::FilletRadius:
    case Instant3DTargetKind::ChamferDistance:
    case Instant3DTargetKind::ChamferDistance2:
    case Instant3DTargetKind::SharpEdgeFillet:
    case Instant3DTargetKind::SharpEdgeChamferSym:
    case Instant3DTargetKind::SharpEdgeChamferD1:
    case Instant3DTargetKind::SharpEdgeChamferD2: {
        const double step = fineShift ? 0.1 : 0.5;
        return std::max(step, std::round(std::abs(rawVal) / step) * step);
    }
    case Instant3DTargetKind::RevolveAngle: {
        const double step = fineShift ? 1.0 : 15.0;
        return std::clamp(std::round(rawVal / step) * step, 5.0, 360.0);
    }
    default:
        return rawVal;
    }
}

} // namespace TubeCAD::AppShell
