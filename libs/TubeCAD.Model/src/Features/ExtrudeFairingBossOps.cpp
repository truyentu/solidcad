// libs/TubeCAD.Model/src/Features/ExtrudeFairingBossOps.cpp
// Layer 2 UpToBody Fairing Boss engine: live target preference, draft angle, +embed clamp,
// ray-cast local wall thickness check, and OuterSkinUntouched hard invariant (GB-SF-07 / GB-SF-NEG-02).
#include "ExtrudeFairingBossOps.h"

#include <TubeCAD/Model/Features/ExtrudeDraftAndThinOps.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepGProp.hxx>
#include <BRepIntCurveSurface_Inter.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepTools.hxx>
#include <BRepTopAdaptor_FClass2d.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <GeomAdaptor_Curve.hxx>
#include <Geom_Line.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopAbs_State.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>
#include <gp_Trsf.hxx>

#include <Eigen/Core>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::Model::ExtrudeFairingBossOps {

namespace {

int countSolids(const TopoDS_Shape& shape)
{
    int n = 0;
    for (TopExp_Explorer exp(shape, TopAbs_SOLID); exp.More(); exp.Next()) ++n;
    return n;
}

bool hasValidSolid(const TopoDS_Shape& shape)
{
    if (shape.IsNull() || countSolids(shape) <= 0) return false;
    return BRepCheck_Analyzer(shape).IsValid() == Standard_True;
}

int countFaceWires(const TopoDS_Face& f)
{
    int n = 0;
    for (TopExp_Explorer w(f, TopAbs_WIRE); w.More(); w.Next()) ++n;
    return n;
}

double faceArea(const TopoDS_Face& f)
{
    GProp_GProps props;
    BRepGProp::SurfaceProperties(f, props);
    return props.Mass();
}

struct OuterFaceRecord {
    TopoDS_Face face;
    Bnd_Box bbox;
    double area = 0.0;
    int wireCount = 0;
    std::vector<Eigen::Vector3d> samples;
};

std::vector<OuterFaceRecord> collectOuterSkinRecords(const IFeature* targetFeat,
                                                     const TopoDS_Shape& targetShape,
                                                     const gp_Vec& unitDir)
{
    std::vector<OuterFaceRecord> out;
    if (targetShape.IsNull()) return out;

    const FeatureShapeHistory* hist = targetFeat ? targetFeat->shapeHistory() : nullptr;
    TopTools_IndexedMapOfShape fMap;
    TopExp::MapShapes(targetShape, TopAbs_FACE, fMap);

    auto appendFace = [&](const TopoDS_Face& f) {
        OuterFaceRecord rec;
        rec.face = f;
        BRepBndLib::Add(f, rec.bbox);
        rec.bbox.Enlarge(0.05);
        rec.area = faceArea(f);
        rec.wireCount = countFaceWires(f);
        Standard_Real u0 = 0.0, u1 = 0.0, v0 = 0.0, v1 = 0.0;
        BRepTools::UVBounds(f, u0, u1, v0, v1);
        BRepAdaptor_Surface surf(f, Standard_False);
        for (int iu = 1; iu <= 3; ++iu) {
            const double u = u0 + (u1 - u0) * (0.25 * static_cast<double>(iu));
            for (int iv = 1; iv <= 3; ++iv) {
                const double v = v0 + (v1 - v0) * (0.25 * static_cast<double>(iv));
                const gp_Pnt p = surf.Value(u, v);
                rec.samples.emplace_back(p.X(), p.Y(), p.Z());
            }
        }
        out.push_back(std::move(rec));
    };

    if (hist != nullptr) {
        for (int i = 1; i <= fMap.Extent(); ++i) {
            const TopoDS_Face f = TopoDS::Face(fMap(i));
            SemanticFaceKey k;
            if (hist->findFaceKey(f, k) &&
                (k.role == TopoRole::SubDOuterSkin || k.role == TopoRole::SubDFlatPad ||
                 k.role == TopoRole::SubDFlange)) {
                appendFace(f);
            }
        }
    }
    if (!out.empty()) return out;

    // Fallback for generic non-SubD targets: faces whose normal points along +unitDir
    const Eigen::Vector3d d(unitDir.X(), unitDir.Y(), unitDir.Z());
    for (int i = 1; i <= fMap.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(fMap(i));
        Standard_Real u0 = 0.0, u1 = 0.0, v0 = 0.0, v1 = 0.0;
        BRepTools::UVBounds(f, u0, u1, v0, v1);
        BRepAdaptor_Surface surf(f, Standard_False);
        gp_Pnt p;
        gp_Vec du, dv;
        surf.D1(0.5 * (u0 + u1), 0.5 * (v0 + v1), p, du, dv);
        gp_Vec n = du.Crossed(dv);
        if (n.Magnitude() <= 1e-12) continue;
        n.Normalize();
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
        if (Eigen::Vector3d(n.X(), n.Y(), n.Z()).dot(d) > 0.35) {
            appendFace(f);
        }
    }
    return out;
}

// Measures minimum local wall thickness and maximum local outer-skin reach above startFace via in-face + perimeter rays.
bool measureLocalWallThicknessAndReach(const TopoDS_Shape& stopper,
                                       const TopoDS_Shape& startFace,
                                       const gp_Vec& unitDir,
                                       double& outMinThicknessMm,
                                       double& outMaxOuterReachMm)
{
    outMinThicknessMm = std::numeric_limits<double>::infinity();
    outMaxOuterReachMm = 0.0;
    std::vector<gp_Pnt> rayOrigins;

    for (TopExp_Explorer fe(startFace, TopAbs_FACE); fe.More(); fe.Next()) {
        const TopoDS_Face f = TopoDS::Face(fe.Current());
        Standard_Real u0 = 0.0, u1 = 0.0, v0 = 0.0, v1 = 0.0;
        BRepTools::UVBounds(f, u0, u1, v0, v1);
        BRepAdaptor_Surface surf(f, Standard_False);
        BRepTopAdaptor_FClass2d fclass(f, 1e-6);
        for (int iu = 1; iu <= 5; ++iu) {
            const double u = u0 + (u1 - u0) * (static_cast<double>(iu) / 6.0);
            for (int iv = 1; iv <= 5; ++iv) {
                const double v = v0 + (v1 - v0) * (static_cast<double>(iv) / 6.0);
                if (fclass.Perform(gp_Pnt2d(u, v)) != TopAbs_OUT) {
                    rayOrigins.push_back(surf.Value(u, v));
                }
            }
        }
        TopTools_IndexedMapOfShape edgeMap;
        TopExp::MapShapes(f, TopAbs_EDGE, edgeMap);
        const int nEdges = std::max(1, edgeMap.Extent());
        const int ptsPerEdge = std::max(3, (12 + nEdges - 1) / nEdges);
        for (int ei = 1; ei <= edgeMap.Extent(); ++ei) {
            const TopoDS_Edge ed = TopoDS::Edge(edgeMap(ei));
            if (BRep_Tool::Degenerated(ed)) continue;
            BRepAdaptor_Curve c(ed);
            const double t0 = c.FirstParameter(), t1 = c.LastParameter();
            for (int k = 0; k < ptsPerEdge; ++k) {
                rayOrigins.push_back(c.Value(t0 + (t1 - t0) * (static_cast<double>(k) / static_cast<double>(ptsPerEdge))));
            }
        }
    }
    if (rayOrigins.empty()) return false;

    const gp_Dir dir(unitDir.X(), unitDir.Y(), unitDir.Z());
    BRepIntCurveSurface_Inter inter;
    inter.Load(stopper, 1e-4);

    int hitCount = 0;
    for (const gp_Pnt& ro : rayOrigins) {
        std::vector<double> hitParams;
        Handle(Geom_Line) line = new Geom_Line(ro, dir);
        inter.Init(GeomAdaptor_Curve(line));
        for (; inter.More(); inter.Next()) {
            const double w = inter.W();
            if (std::isfinite(w) && w > 1e-4) hitParams.push_back(w);
        }
        if (hitParams.size() < 2ULL) continue;
        std::sort(hitParams.begin(), hitParams.end());
        std::vector<double> uniq;
        for (double w : hitParams) {
            if (uniq.empty() || (w - uniq.back()) > 1e-3) uniq.push_back(w);
        }
        if (uniq.size() >= 2ULL) {
            const double localT = uniq[1] - uniq[0];
            if (localT > 1e-4) {
                outMinThicknessMm = std::min(outMinThicknessMm, localT);
                outMaxOuterReachMm = std::max(outMaxOuterReachMm, uniq[1]);
                ++hitCount;
            }
        }
    }
    return hitCount > 0 && std::isfinite(outMinThicknessMm);
}

bool verifyOuterSkinUntouched(const std::vector<OuterFaceRecord>& beforeOuter,
                              const TopoDS_Shape& preFuseBoss,
                              const TopoDS_Shape& fusedShape,
                              const Handle(BRepTools_History)& fuseHist)
{
    if (beforeOuter.empty() || fusedShape.IsNull()) return false;
    TopTools_IndexedMapOfShape fusedFaces;
    TopExp::MapShapes(fusedShape, TopAbs_FACE, fusedFaces);
    Bnd_Box bossBox;
    if (!preFuseBoss.IsNull()) {
        BRepBndLib::Add(preFuseBoss, bossBox);
        bossBox.Enlarge(0.05);
    }

    for (const auto& rec : beforeOuter) {
        // 1. Pre-fuse boss must stay strictly away from outer skin (AABB pre-filtered for heavy fairings)
        if (!preFuseBoss.IsNull() && !bossBox.IsOut(rec.bbox)) {
            BRepExtrema_DistShapeShape distCheck(preFuseBoss, rec.face);
            distCheck.Perform();
            if (distCheck.IsDone() && distCheck.Value() <= 0.02) {
                return false;
            }
        }

        // 2. Check OCCT Fuse history: outer face must NEVER be removed or split/punctured
        if (!fuseHist.IsNull() && fuseHist->IsRemoved(rec.face)) {
            return false;
        }
        TopoDS_Face afterFace;
        if (!fuseHist.IsNull()) {
            const TopTools_ListOfShape& mods = fuseHist->Modified(rec.face);
            if (!mods.IsEmpty()) {
                if (mods.Extent() != 1) return false;
                afterFace = TopoDS::Face(mods.First());
            }
        }
        if (afterFace.IsNull()) {
            if (!fusedFaces.Contains(rec.face)) return false;
            afterFace = rec.face;
        }
        // Exact unmodified TShape/Location handle survived Fuse intact -> bitwise 0.0 mm deviation
        if (afterFace.IsSame(rec.face)) continue;

        // 3. Exact wire count, area <= 1e-6 mm^2, and 3x3 UV surface deviation <= 1e-6 mm
        if (countFaceWires(afterFace) != rec.wireCount) return false;
        if (std::abs(faceArea(afterFace) - rec.area) > 1e-6) return false;

        TopLoc_Location loc;
        Handle(Geom_Surface) surf = BRep_Tool::Surface(afterFace, loc);
        if (surf.IsNull()) return false;
        if (!loc.IsIdentity()) surf = Handle(Geom_Surface)::DownCast(surf->Transformed(loc.Transformation()));
        for (const auto& pt : rec.samples) {
            GeomAPI_ProjectPointOnSurf proj(gp_Pnt(pt.x(), pt.y(), pt.z()), surf);
            if (proj.NbPoints() <= 0 || proj.LowerDistance() > 1e-6) return false;
        }
    }
    return true;
}

} // namespace

UpToBodyExecOutput executeUpToBody(const UpToBodyExecInput& in)
{
    UpToBodyExecOutput out;
    if (!in.sketchPlane || !in.profileShape || !in.builtProfiles) {
        out.errorMessage = QStringLiteral("Invalid UpToBody execution inputs.");
        return out;
    }

    // Explicit target_body stopper (e.g. UpToBody onto tube T1 while merging with base plate B1) takes
    // precedence when OuterSkinUntouched fairing mode is OFF; Fairing Boss mode always tracks LIVE
    // mergeTargetFeature shape so parametric Sub-D fairing edits (+6 mm bulge) auto-update the boss.
    const bool hasExplicitStopper = (in.fallbackUpToBodyShape && !in.fallbackUpToBodyShape->IsNull());
    TopoDS_Shape stopper;
    if (!in.enforceOuterSkinUntouched && hasExplicitStopper) {
        stopper = *in.fallbackUpToBodyShape;
    } else if (in.mergeTargetFeature && !in.mergeTargetFeature->isSuppressed() && in.mergeTargetFeature->hasShape()) {
        stopper = in.mergeTargetFeature->shape();
    } else if (hasExplicitStopper) {
        stopper = *in.fallbackUpToBodyShape;
    }
    if (stopper.IsNull()) {
        out.errorMessage = QStringLiteral("Up to Body requires a valid target solid or tube body");
        return out;
    }

    const gp_Vec unitDir = in.unitDir;
    const auto o = in.sketchPlane->origin();
    Bnd_Box tbox;
    BRepBndLib::Add(stopper, tbox);
    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    tbox.Get(x0, y0, z0, x1, y1, z1);
    double maxProj = 0.0;
    for (int ix = 0; ix < 2; ++ix)
        for (int iy = 0; iy < 2; ++iy)
            for (int iz = 0; iz < 2; ++iz) {
                const gp_Vec d((ix ? x1 : x0) - o.x(), (iy ? y1 : y0) - o.y(), (iz ? z1 : z0) - o.z());
                maxProj = std::max(maxProj, d.Dot(unitDir));
            }
    if (maxProj <= 1e-4) {
        out.errorMessage = QStringLiteral("Target body lies behind extrusion direction");
        return out;
    }

    TopoDS_Shape startFace = *in.profileShape;
    std::vector<BuiltProfileFace> upToProfiles = *in.builtProfiles;
    if (std::abs(in.fromOffsetMm) > 1e-9) {
        gp_Trsf fShift;
        fShift.SetTranslation(unitDir * in.fromOffsetMm);
        BRepBuilderAPI_Transform xf(startFace, fShift, Standard_True);
        startFace = xf.Shape();
        for (auto& up : upToProfiles) {
            try {
                up.face = TopoDS::Face(xf.ModifiedShape(up.face));
                for (auto& [ed, eid] : up.edgeSketchIds) {
                    (void)eid;
                    ed = TopoDS::Edge(xf.ModifiedShape(ed));
                }
            } catch (const Standard_Failure&) {
            }
        }
    }

    // Ray-cast local thickness & reach above startFace (avoids tall-fairing draft apex collapse and catches perimeter dimples)
    double minLocalT = 0.0;
    double maxLocalOuterReach = 0.0;
    const bool hasLocalWall = (in.enforceOuterSkinUntouched || std::abs(in.draftAngleDeg) > 1e-4)
        ? measureLocalWallThicknessAndReach(stopper, startFace, unitDir, minLocalT, maxLocalOuterReach)
        : false;

    // Hard safety guard on positive embed & local thickness BEFORE Boolean Cut/Fuse (GB-SF-07 & NEG-02)
    if (in.enforceOuterSkinUntouched) {
        if (!std::isfinite(in.upToBodyEmbedMm) || in.upToBodyEmbedMm < 0.0) {
            out.diagnosticCode = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN");
            out.errorMessage = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN: Invalid negative upToBodyEmbedMm.");
            return out;
        }
        if (in.upToBodyEmbedMm > 0.40 + 1e-9) {
            out.diagnosticCode = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN");
            out.errorMessage = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN: upToBodyEmbedMm (%1 mm) exceeds hard cap 0.40 mm.")
                .arg(in.upToBodyEmbedMm, 0, 'f', 3);
            return out;
        }
        if (const auto* subd = dynamic_cast<const SubDSurfaceFeature*>(in.mergeTargetFeature)) {
            if (subd->thickenEnabled() &&
                in.upToBodyEmbedMm > std::min(0.40, 0.40 * subd->thickenOptions().thicknessMm) + 1e-9) {
                out.diagnosticCode = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN");
                out.errorMessage = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN: embed (%1 mm) exceeds 0.40 * t (%2 mm).")
                    .arg(in.upToBodyEmbedMm, 0, 'f', 3)
                    .arg(0.40 * subd->thickenOptions().thicknessMm, 0, 'f', 3);
                return out;
            }
        }
        if (hasLocalWall) {
            const double maxAllowedEmbed = std::min(0.40, 0.40 * minLocalT);
            if (in.upToBodyEmbedMm > maxAllowedEmbed + 1e-9) {
                out.diagnosticCode = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN");
                out.errorMessage = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN: embed (%1 mm) exceeds 0.40 * local wall thickness (%2 mm).")
                    .arg(in.upToBodyEmbedMm, 0, 'f', 3).arg(minLocalT, 0, 'f', 3);
                return out;
            }
        }
    }

    const double signedShift = (in.upToBodyEmbedMm > 1e-6) ? (+in.upToBodyEmbedMm) : (-in.weldOffsetGapMm);
    const double fallbackLen = std::max(1.0, maxProj - in.fromOffsetMm) + 5.0;
    const double prismLen = (hasLocalWall && maxLocalOuterReach > 1e-3)
        ? std::min(fallbackLen, maxLocalOuterReach + std::max(0.0, signedShift) + 10.0)
        : fallbackLen;
    BRepPrimAPI_MakePrism longPrism(startFace, unitDir * prismLen, Standard_False);
    TopoDS_Shape prismShape = longPrism.Shape();
    FeatureShapeHistory prismHist;
    for (const auto& up : upToProfiles) {
        prismHist.recordPrismProvenance(in.featureId, up.profileIndex, up.face, up.edgeSketchIds, longPrism, up.outerAnchorEntityId);
    }

    // Apply mold-release draft angle BEFORE trimming against target body (GB-SF-07: 1.5 deg)
    if (std::abs(in.draftAngleDeg) > 1e-4) {
        const Geometry::Point3 shiftedOrigin(
            o.x() + unitDir.X() * in.fromOffsetMm,
            o.y() + unitDir.Y() * in.fromOffsetMm,
            o.z() + unitDir.Z() * in.fromOffsetMm);
        const Geometry::Plane neutralPlane(shiftedOrigin, in.sketchPlane->normal(), in.sketchPlane->xAxis());
        QString draftErr;
        const TopoDS_Shape drafted = ExtrudeDraftAndThinOps::applyDraftAngle(
            prismShape, neutralPlane, unitDir, prismLen, in.draftAngleDeg, in.draftOutward, &draftErr);
        if (drafted.IsNull()) {
            out.errorMessage = draftErr.isEmpty() ? QStringLiteral("Draft angle failed in UpToBody.") : draftErr;
            return out;
        }
        prismShape = drafted;
    }

    // Shift cutter: +unitDir * (+embed) embeds boss INSIDE inner wall; -unitDir * (+weldGap) backs off for weld clearance
    TopoDS_Shape cutter = stopper;
    if (std::abs(signedShift) > 1e-6) {
        gp_Trsf shiftTrsf;
        shiftTrsf.SetTranslation(unitDir * signedShift);
        cutter = BRepBuilderAPI_Transform(stopper, shiftTrsf, Standard_True).Shape();
    }

    BRepAlgoAPI_Cut copeCut;
    TopTools_ListOfShape args, tools;
    args.Append(prismShape);
    tools.Append(cutter);
    copeCut.SetArguments(args);
    copeCut.SetTools(tools);
    copeCut.SetFuzzyValue(1e-4);
    copeCut.SetNonDestructive(Standard_True);
    copeCut.Build();
    if (!copeCut.IsDone() || !hasValidSolid(copeCut.Shape())) {
        out.errorMessage = QStringLiteral("Up to Body Boolean trim failed");
        return out;
    }

    BRep_Builder bld;
    TopoDS_Compound kept;
    bld.MakeCompound(kept);
    int keptCount = 0;
    for (TopExp_Explorer se(copeCut.Shape(), TopAbs_SOLID); se.More(); se.Next()) {
        Bnd_Box sb;
        BRepBndLib::Add(se.Current(), sb);
        double sx0 = 0, sy0 = 0, sz0 = 0, sx1 = 0, sy1 = 0, sz1 = 0;
        sb.Get(sx0, sy0, sz0, sx1, sy1, sz1);
        double minProj = 1e18;
        for (int ix = 0; ix < 2; ++ix)
            for (int iy = 0; iy < 2; ++iy)
                for (int iz = 0; iz < 2; ++iz) {
                    const gp_Vec dv((ix ? sx1 : sx0) - o.x(), (iy ? sy1 : sy0) - o.y(), (iz ? sz1 : sz0) - o.z());
                    minProj = std::min(minProj, dv.Dot(unitDir));
                }
        if (minProj <= in.fromOffsetMm + 1.0) {
            bld.Add(kept, se.Current());
            ++keptCount;
        }
    }
    if (keptCount == 0 && in.enforceOuterSkinUntouched) {
        out.diagnosticCode = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN");
        out.errorMessage = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN: UpToBody trim left no base-anchored boss solid.");
        return out;
    }
    TopoDS_Shape candidate = (keptCount > 0) ? TopoDS_Shape(kept) : copeCut.Shape();
    FeatureShapeHistory cutHist;
    cutHist.propagateFromParent(prismShape, &prismHist, copeCut.History(), candidate, in.featureId, TopoRole::TopCap);

    bool fusedUpTo = false;
    const bool wantFuse = in.mergeResult && in.mergeTargetFeature &&
                          !in.mergeTargetFeature->isSuppressed() &&
                          in.mergeTargetFeature->hasShape() &&
                          (in.weldOffsetGapMm <= 1e-6 || in.upToBodyEmbedMm > 1e-6);

    if (wantFuse) {
        const TopoDS_Shape fuseTargetShape = in.mergeTargetFeature->shape();
        std::vector<OuterFaceRecord> preFuseOuter;
        if (in.enforceOuterSkinUntouched) {
            preFuseOuter = collectOuterSkinRecords(in.mergeTargetFeature, fuseTargetShape, unitDir);
        }

        BRepAlgoAPI_Fuse fuse;
        TopTools_ListOfShape fa, ft;
        fa.Append(fuseTargetShape);
        ft.Append(candidate);
        fuse.SetArguments(fa);
        fuse.SetTools(ft);
        fuse.SetFuzzyValue(1e-4);
        fuse.SetNonDestructive(Standard_True);
        fuse.Build();

        if (!fuse.IsDone() || !hasValidSolid(fuse.Shape()) ||
            (in.enforceOuterSkinUntouched && countSolids(fuse.Shape()) != 1)) {
            if (in.enforceOuterSkinUntouched) {
                out.diagnosticCode = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN");
                out.errorMessage = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN: Fairing boss Boolean Fuse failed; refusing unmerged fallback.");
                return out;
            }
        } else {
            const TopoDS_Shape fused = fuse.Shape();
            if (in.enforceOuterSkinUntouched &&
                !verifyOuterSkinUntouched(preFuseOuter, candidate, fused, fuse.History())) {
                out.diagnosticCode = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN");
                out.errorMessage = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN: Boss breached or mutated SubDOuterSkin beyond 1e-6 mm.");
                return out;
            }
            out.shapeHistory.propagateFromParent(
                fuseTargetShape, in.mergeTargetFeature->shapeHistory(), fuse.History(), fused);
            out.shapeHistory.mergeToolProvenance(candidate, cutHist, fuse.History(), fused);
            candidate = fused;
            fusedUpTo = true;
        }
    } else if (in.enforceOuterSkinUntouched) {
        out.diagnosticCode = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN");
        out.errorMessage = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN: enforceOuterSkinUntouched requires mergeResult with valid target body.");
        return out;
    }

    if (!fusedUpTo) out.shapeHistory = std::move(cutHist);
    out.shape = candidate;
    out.ok = true;
    return out;
}

} // namespace TubeCAD::Model::ExtrudeFairingBossOps
