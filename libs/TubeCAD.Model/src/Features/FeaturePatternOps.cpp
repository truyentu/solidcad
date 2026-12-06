// libs/TubeCAD.Model/src/Features/FeaturePatternOps.cpp
#include <TubeCAD/Model/Features/FeaturePatternOps.h>

#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Features/RibFeature.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepFilletAPI_MakeChamfer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <ShapeFix_Shape.hxx>
#include <ShapeFix_Solid.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::Model {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kMaxPatternCount = 256;

Eigen::Vector3d shapeCenter(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return Eigen::Vector3d::Zero();
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const gp_Pnt c = props.CentreOfMass();
    if (std::isfinite(c.X()) && std::isfinite(c.Y()) && std::isfinite(c.Z())) {
        return {c.X(), c.Y(), c.Z()};
    }
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    if (box.IsVoid()) return Eigen::Vector3d::Zero();
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    return {0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1)};
}

Eigen::Vector3d transformPoint(const Eigen::Vector3d& p, const gp_Trsf& t)
{
    gp_Pnt gp(p.x(), p.y(), p.z());
    gp.Transform(t);
    return {gp.X(), gp.Y(), gp.Z()};
}

Eigen::Vector3d transformUnitDir(const Eigen::Vector3d& d, const gp_Trsf& t)
{
    const Eigen::Vector3d o = transformPoint(Eigen::Vector3d::Zero(), t);
    const Eigen::Vector3d tip = transformPoint(d.normalized(), t);
    const Eigen::Vector3d out = tip - o;
    return out.norm() > 1e-12 ? out.normalized() : d.normalized();
}

double bodyDiagMm(const TopoDS_Shape& s)
{
    Bnd_Box box;
    BRepBndLib::Add(s, box);
    if (box.IsVoid()) return 200.0;
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    return std::max(50.0, Eigen::Vector3d(x1 - x0, y1 - y0, z1 - z0).norm());
}

TopoDS_Shape buildSingleHoleCutter(const HoleWizardFeature& hw,
                                   const Eigen::Vector3d& entryPt,
                                   const Eigen::Vector3d& axisIntoBody,
                                   double throughSpanMm)
{
    const double dia = hw.effectiveHoleDiameterMm();
    if (!std::isfinite(dia) || dia <= 0.1) return TopoDS_Shape();
    const double r = 0.5 * dia;
    const Eigen::Vector3d dir = axisIntoBody.normalized();
    const double depth = hw.isThroughAll() ? throughSpanMm : std::max(0.5, hw.depth());
    const double leadIn = 2.0;
    const Eigen::Vector3d startPt = entryPt - dir * leadIn;
    const gp_Ax2 ax(gp_Pnt(startPt.x(), startPt.y(), startPt.z()), gp_Dir(dir.x(), dir.y(), dir.z()));

    TopoDS_Shape mainCyl = BRepPrimAPI_MakeCylinder(ax, r, depth + leadIn + (hw.isThroughAll() ? 2.0 : 0.0)).Shape();
    const MetricBoltSpec* spec = lookupMetricBoltSpec(hw.boltSize());
    if (spec && hw.holeType() == HoleType::Counterbore && spec->cboreDiaMm > dia && spec->cboreDepthMm > 0.1) {
        TopoDS_Shape cb = BRepPrimAPI_MakeCylinder(ax, 0.5 * spec->cboreDiaMm, spec->cboreDepthMm + leadIn).Shape();
        BRepAlgoAPI_Fuse fuse(mainCyl, cb);
        fuse.SetFuzzyValue(1e-4);
        fuse.Build();
        if (fuse.IsDone() && !fuse.Shape().IsNull()) mainCyl = fuse.Shape();
    } else if (spec && hw.holeType() == HoleType::Countersink && spec->csinkDiaMm > dia) {
        const double halfAngRad = 0.5 * std::clamp(spec->csinkAngleDeg, 30.0, 140.0) * kPi / 180.0;
        const double csDepth = (0.5 * (spec->csinkDiaMm - dia)) / std::tan(halfAngRad);
        if (csDepth > 0.05) {
            const gp_Ax2 csAx(gp_Pnt(entryPt.x(), entryPt.y(), entryPt.z()), gp_Dir(dir.x(), dir.y(), dir.z()));
            TopoDS_Shape cone = BRepPrimAPI_MakeCone(csAx, 0.5 * spec->csinkDiaMm, r, csDepth).Shape();
            BRepAlgoAPI_Fuse fuse(mainCyl, cone);
            fuse.SetFuzzyValue(1e-4);
            fuse.Build();
            if (fuse.IsDone() && !fuse.Shape().IsNull()) mainCyl = fuse.Shape();
        }
    }
    return mainCyl;
}

TopoDS_Shape extractSeedToolSolid(IFeature* seed, bool& outIsCut, QString& errOut)
{
    outIsCut = false;
    if (auto* cut = dynamic_cast<CutExtrudeFeature*>(seed)) {
        outIsCut = true;
        return cut->buildCutterShape(&errOut);
    }
    if (auto* ext = dynamic_cast<ExtrudeFeature*>(seed)) {
        outIsCut = false;
        if (!ext->mergeResult() && ext->hasShape()) return ext->shape();
        // Rebuild isolated un-merged boss prism from same sketch/parameters
        ExtrudeFeature iso(-970);
        iso.setSketch(ext->sketch());
        iso.setDepth(ext->depth());
        iso.setDepth2(ext->depth2());
        iso.setDirectionMode(ext->directionMode());
        iso.setFlipDirection(ext->flipDirection());
        iso.setFromOffset(ext->fromOffset());
        iso.setDraftAngle(ext->draftAngle());
        iso.setDraftOutward(ext->draftOutward());
        iso.setThinFeatureSpec(ext->thinFeatureSpec());
        iso.setMergeResult(false);
        return iso.recompute() ? iso.shape() : TopoDS_Shape();
    }
    if (auto* rev = dynamic_cast<RevolveFeature*>(seed)) {
        outIsCut = false;
        if (!rev->mergeResult() && rev->hasShape()) return rev->shape();
        RevolveFeature iso(-969);
        iso.setSketch(rev->sketch());
        iso.setAngle(rev->angle());
        const gp_Ax1 ax = rev->axis();
        iso.setAxis(ax.Location().X(), ax.Location().Y(), ax.Location().Z(),
                    ax.Direction().X(), ax.Direction().Y(), ax.Direction().Z());
        if (rev->usesSketchXAxis()) iso.useSketchXAxis();
        else if (rev->usesSketchYAxis()) iso.useSketchYAxis();
        else if (rev->usesAutoCenterline()) iso.useAutoCenterline();
        else if (rev->usesSketchLineAxis()) iso.useSketchLineAxis(rev->axisSketchLineId());
        iso.setThinFeatureSpec(rev->thinFeatureSpec());
        iso.setMergeResult(false);
        return iso.recompute() ? iso.shape() : TopoDS_Shape();
    }
    if (auto* rib = dynamic_cast<RibFeature*>(seed)) {
        outIsCut = false;
        return rib->buildPreviewWebShape();
    }
    if (auto* cutRev = dynamic_cast<CutRevolveFeature*>(seed)) {
        outIsCut = true;
        RevolveFeature iso(-968);
        iso.setSketch(cutRev->sketch());
        iso.setAngle(cutRev->angle());
        const gp_Ax1 ax = cutRev->axis();
        iso.setAxis(ax.Location().X(), ax.Location().Y(), ax.Location().Z(),
                    ax.Direction().X(), ax.Direction().Y(), ax.Direction().Z());
        if (cutRev->usesSketchXAxis()) iso.useSketchXAxis();
        else if (cutRev->usesSketchYAxis()) iso.useSketchYAxis();
        else if (cutRev->usesAutoCenterline()) iso.useAutoCenterline();
        else if (cutRev->usesSketchLineAxis()) iso.useSketchLineAxis(cutRev->axisSketchLineId());
        iso.setMergeResult(false);
        return iso.recompute() ? iso.shape() : TopoDS_Shape();
    }
    return TopoDS_Shape();
}

bool edgeCentroidAndDir(const TopoDS_Edge& e, Eigen::Vector3d& outMid, Eigen::Vector3d& outDir)
{
    try {
        BRepAdaptor_Curve c(e);
        const double uMid = 0.5 * (c.FirstParameter() + c.LastParameter());
        gp_Pnt p;
        gp_Vec v;
        c.D1(uMid, p, v);
        outMid = {p.X(), p.Y(), p.Z()};
        outDir = v.Magnitude() > 1e-9 ? Eigen::Vector3d(v.X(), v.Y(), v.Z()).normalized() : Eigen::Vector3d::UnitX();
        return true;
    } catch (const Standard_Failure&) {
        return false;
    }
}

TopoDS_Edge findMatchingEdge(const TopoDS_Shape& shape,
                             const Eigen::Vector3d& targetMid,
                             const Eigen::Vector3d& targetDir)
{
    TopoDS_Edge best;
    double bestDist = 0.35;
    for (TopExp_Explorer exp(shape, TopAbs_EDGE); exp.More(); exp.Next()) {
        const TopoDS_Edge cand = TopoDS::Edge(exp.Current());
        Eigen::Vector3d cm, cd;
        if (!edgeCentroidAndDir(cand, cm, cd)) continue;
        const double d = (cm - targetMid).norm();
        if (d < bestDist && std::abs(cd.dot(targetDir)) > 0.96) {
            bestDist = d;
            best = cand;
        }
    }
    return best;
}

} // namespace

double FeaturePatternOps::signedVolume(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    const double v = props.Mass();
    return std::isfinite(v) ? v : 0.0;
}

bool FeaturePatternOps::ensureValidPositiveSolid(TopoDS_Shape& shape)
{
    if (shape.IsNull() || !TopExp_Explorer(shape, TopAbs_SOLID).More()) return false;
    auto checkFix = [](TopoDS_Shape& s) {
        if (s.IsNull()) return false;
        if (signedVolume(s) < 0.0) s.Reverse();
        return BRepCheck_Analyzer(s).IsValid() == Standard_True && signedVolume(s) > 1e-6;
    };
    if (checkFix(shape)) return true;
    if (shape.ShapeType() == TopAbs_SOLID) {
        ShapeFix_Solid fixSolid(TopoDS::Solid(shape));
        fixSolid.Perform();
        TopoDS_Shape fixed = fixSolid.Solid();
        if (checkFix(fixed)) { shape = fixed; return true; }
    }
    ShapeFix_Shape fixer(shape);
    fixer.SetPrecision(1e-4);
    fixer.Perform();
    TopoDS_Shape fixed = fixer.Shape();
    if (checkFix(fixed)) { shape = fixed; return true; }
    return false;
}

bool FeaturePatternOps::safeTransformShape(const TopoDS_Shape& src, const gp_Trsf& trsf,
                                           bool /*isMirror*/, TopoDS_Shape& outShape)
{
    BRepBuilderAPI_Transform xform(src, trsf, Standard_True);
    if (!xform.IsDone() || xform.Shape().IsNull()) return false;
    outShape = xform.Shape();
    return ensureValidPositiveSolid(outShape);
}

bool FeaturePatternOps::buildInstanceTransforms(const Pattern3DFeature& feat,
                                                std::vector<PatternInstanceTransform>& outTransforms,
                                                QString& errOut)
{
    outTransforms.clear();
    const Pattern3DMode mode = feat.mode();

    if (mode == Pattern3DMode::Mirror) {
        if (feat.mirrorPlane().normal().length() <= 1e-9) {
            errOut = QStringLiteral("Pattern3D mirror plane is degenerate");
            return false;
        }
        gp_Trsf mTrsf;
        mTrsf.SetMirror(feat.mirrorPlane().toOcctAx2());
        outTransforms.push_back({1, mTrsf, true});
        return true;
    }

    const int count1 = feat.count();
    if (count1 < 2 || count1 > kMaxPatternCount) {
        errOut = QStringLiteral("Pattern3D count must be between 2 and %1").arg(kMaxPatternCount);
        return false;
    }

    if (mode == Pattern3DMode::Linear) {
        if (!std::isfinite(feat.linearSpacingMm()) || std::abs(feat.linearSpacingMm()) <= 1e-6) {
            errOut = QStringLiteral("Pattern3D Linear spacing must be finite and non-zero");
            return false;
        }
        const double d1Len = feat.linearDirection().length();
        if (!std::isfinite(d1Len) || d1Len <= 1e-9) {
            errOut = QStringLiteral("Pattern3D Linear direction 1 is degenerate");
            return false;
        }
        const gp_Vec u1(feat.linearDirection().x() / d1Len,
                        feat.linearDirection().y() / d1Len,
                        feat.linearDirection().z() / d1Len);

        const bool useDir2 = feat.isDirection2Enabled() && feat.count2() >= 2;
        const int count2 = useDir2 ? std::clamp(feat.count2(), 1, kMaxPatternCount) : 1;
        gp_Vec u2(0.0, 1.0, 0.0);
        if (useDir2) {
            if (!std::isfinite(feat.linearSpacing2Mm()) || std::abs(feat.linearSpacing2Mm()) <= 1e-6) {
                errOut = QStringLiteral("Pattern3D Direction 2 spacing must be finite and non-zero");
                return false;
            }
            const double d2Len = feat.linearDirection2().length();
            if (!std::isfinite(d2Len) || d2Len <= 1e-9) {
                errOut = QStringLiteral("Pattern3D Direction 2 vector is degenerate");
                return false;
            }
            u2 = gp_Vec(feat.linearDirection2().x() / d2Len,
                        feat.linearDirection2().y() / d2Len,
                        feat.linearDirection2().z() / d2Len);
        }

        for (int j = 0; j < count2; ++j) {
            for (int i = 0; i < count1; ++i) {
                const int flatIdx = j * count1 + i;
                if (flatIdx == 0 || feat.isIndexSkipped(flatIdx)) continue;
                gp_Trsf t;
                t.SetTranslation(u1 * (feat.linearSpacingMm() * static_cast<double>(i)) +
                                 u2 * (feat.linearSpacing2Mm() * static_cast<double>(j)));
                outTransforms.push_back({flatIdx, t, false});
            }
        }
        return !outTransforms.empty();
    }

    // Circular Pattern around true (axisOrigin, axisDirection)
    if (!std::isfinite(feat.totalAngleDeg()) || std::abs(feat.totalAngleDeg()) <= 1e-6) {
        errOut = QStringLiteral("Pattern3D Circular angle must be finite and non-zero");
        return false;
    }
    const double axLen = feat.axisDirection().length();
    if (!std::isfinite(axLen) || axLen <= 1e-9) {
        errOut = QStringLiteral("Pattern3D Circular axis direction is degenerate");
        return false;
    }
    const gp_Ax1 axis(feat.axisOrigin().toOcct(),
                      gp_Dir(feat.axisDirection().x() / axLen,
                             feat.axisDirection().y() / axLen,
                             feat.axisDirection().z() / axLen));
    const bool isFullCircle = (std::abs(std::abs(feat.totalAngleDeg()) - 360.0) <= 1e-6);
    const double stepDeg = feat.isEqualSpacing()
        ? (isFullCircle ? (feat.totalAngleDeg() / static_cast<double>(count1))
                        : (feat.totalAngleDeg() / static_cast<double>(count1 - 1)))
        : feat.totalAngleDeg();
    const double stepRad = stepDeg * kPi / 180.0;

    for (int k = 1; k < count1; ++k) {
        if (feat.isIndexSkipped(k)) continue;
        gp_Trsf t;
        t.SetRotation(axis, stepRad * static_cast<double>(k));
        outTransforms.push_back({k, t, false});
    }
    if (outTransforms.empty()) {
        errOut = QStringLiteral("All Pattern3D instances were skipped");
        return false;
    }
    return true;
}

std::vector<PatternInstanceMarker> FeaturePatternOps::computeInstanceMarkers(
    const Pattern3DFeature& feat, const TopoDS_Shape& referenceShape)
{
    std::vector<PatternInstanceMarker> markers;
    if (referenceShape.IsNull() || feat.mode() == Pattern3DMode::Mirror) return markers;

    const Eigen::Vector3d seedCtr = shapeCenter(referenceShape);
    Pattern3DFeature noSkip = feat;
    noSkip.setSkippedIndices({});
    std::vector<PatternInstanceTransform> allXforms;
    QString dummyErr;
    if (!buildInstanceTransforms(noSkip, allXforms, dummyErr)) return markers;

    markers.reserve(allXforms.size());
    for (const auto& xf : allXforms) {
        markers.push_back({xf.flatIndex, transformPoint(seedCtr, xf.trsf), feat.isIndexSkipped(xf.flatIndex)});
    }
    return markers;
}

bool FeaturePatternOps::applyFeaturePatternOnBody(const Pattern3DFeature& feat,
                                                  const TopoDS_Shape& baseCopy,
                                                  const FeatureShapeHistory& baseHist,
                                                  const std::vector<PatternInstanceTransform>& transforms,
                                                  TopoDS_Shape& outShape,
                                                  FeatureShapeHistory& outHist,
                                                  QString& errOut)
{
    if (feat.seedFeatures().empty()) {
        errOut = QStringLiteral("Feature-scope Pattern/Mirror requires at least one seed feature");
        return false;
    }

    TopoDS_Shape acc = baseCopy;
    FeatureShapeHistory curHist = baseHist;
    const double throughSpan = bodyDiagMm(baseCopy) * 2.0;

    for (IFeature* seed : feat.seedFeatures()) {
        if (!seed) continue;

        if (auto* hw = dynamic_cast<HoleWizardFeature*>(seed)) {
            TopTools_ListOfShape cutters;
            const auto entries = hw->entryPoints();
            const Eigen::Vector3d baseAxis = hw->holeAxis();
            for (const auto& xf : transforms) {
                const Eigen::Vector3d newAxis = transformUnitDir(baseAxis, xf.trsf);
                for (const auto& ep : entries) {
                    const Eigen::Vector3d newEp = transformPoint(ep, xf.trsf);
                    TopoDS_Shape c = buildSingleHoleCutter(*hw, newEp, newAxis, throughSpan);
                    if (!c.IsNull()) cutters.Append(c);
                }
            }
            if (cutters.IsEmpty()) continue;
            BRepAlgoAPI_Cut cut;
            TopTools_ListOfShape args;
            args.Append(acc);
            cut.SetArguments(args);
            cut.SetTools(cutters);
            cut.SetFuzzyValue(1e-4);
            cut.SetNonDestructive(Standard_True);
            cut.Build();
            if (!cut.IsDone() || cut.HasErrors() || cut.Shape().IsNull()) {
                errOut = QStringLiteral("Feature pattern cut failed for HoleWizard '%1'").arg(hw->name());
                return false;
            }
            FeatureShapeHistory nextH;
            nextH.propagateFromParent(acc, &curHist, cut.History(), cut.Shape(), feat.id(), TopoRole::GenericFace);
            acc = cut.Shape();
            curHist = std::move(nextH);
            continue;
        }

        if (auto* fil = dynamic_cast<FilletFeature*>(seed)) {
            BRepFilletAPI_MakeFillet mk(acc);
            int matched = 0;
            for (const auto& ref : fil->edgeRefs()) {
                const Eigen::Vector3d c0(ref.centroid[0], ref.centroid[1], ref.centroid[2]);
                const Eigen::Vector3d t0(ref.normal[0], ref.normal[1], ref.normal[2]);
                for (const auto& xf : transforms) {
                    const TopoDS_Edge e = findMatchingEdge(acc, transformPoint(c0, xf.trsf), transformUnitDir(t0, xf.trsf));
                    if (!e.IsNull()) { mk.Add(fil->radius(), e); ++matched; }
                }
            }
            if (matched > 0) {
                mk.Build();
                if (!mk.IsDone() || mk.Shape().IsNull()) {
                    errOut = QStringLiteral("Feature pattern Fillet '%1' failed").arg(fil->name());
                    return false;
                }
                acc = mk.Shape();
            }
            continue;
        }

        if (auto* ch = dynamic_cast<ChamferFeature*>(seed)) {
            BRepFilletAPI_MakeChamfer mk(acc);
            TopTools_IndexedDataMapOfShapeListOfShape efMap;
            TopExp::MapShapesAndAncestors(acc, TopAbs_EDGE, TopAbs_FACE, efMap);
            int matched = 0;
            for (const auto& ref : ch->edgeRefs()) {
                const Eigen::Vector3d c0(ref.centroid[0], ref.centroid[1], ref.centroid[2]);
                const Eigen::Vector3d t0(ref.normal[0], ref.normal[1], ref.normal[2]);
                for (const auto& xf : transforms) {
                    const TopoDS_Edge e = findMatchingEdge(acc, transformPoint(c0, xf.trsf), transformUnitDir(t0, xf.trsf));
                    if (!e.IsNull() && efMap.Contains(e) && !efMap.FindFromKey(e).IsEmpty()) {
                        mk.Add(ch->distance(), e);
                        ++matched;
                    }
                }
            }
            if (matched > 0) {
                mk.Build();
                if (!mk.IsDone() || mk.Shape().IsNull()) {
                    errOut = QStringLiteral("Feature pattern Chamfer '%1' failed").arg(ch->name());
                    return false;
                }
                acc = mk.Shape();
            }
            continue;
        }

        bool isCut = false;
        QString extractErr;
        const TopoDS_Shape toolSolid = extractSeedToolSolid(seed, isCut, extractErr);
        if (toolSolid.IsNull()) {
            errOut = QStringLiteral("ERR_UNSUPPORTED_SEED_FEATURE: '%1' cannot be feature-patterned; switch Scope to Bodies.")
                .arg(seed->name());
            return false;
        }

        TopTools_ListOfShape instTools;
        for (const auto& xf : transforms) {
            TopoDS_Shape tShape;
            if (!safeTransformShape(toolSolid, xf.trsf, xf.isMirror, tShape)) {
                errOut = QStringLiteral("Failed to transform seed feature '%1' at instance #%2")
                    .arg(seed->name()).arg(xf.flatIndex);
                return false;
            }
            instTools.Append(tShape);
        }

        auto applyBoolOp = [&](BRepAlgoAPI_BooleanOperation& op, const char* kindLabel) -> bool {
            TopTools_ListOfShape args; args.Append(acc);
            op.SetArguments(args); op.SetTools(instTools);
            op.SetFuzzyValue(1e-4); op.SetNonDestructive(Standard_True);
            op.Build();
            if (!op.IsDone() || op.HasErrors() || op.Shape().IsNull()) {
                errOut = QStringLiteral("Feature pattern %1 failed for '%2'").arg(QString::fromLatin1(kindLabel), seed->name());
                return false;
            }
            FeatureShapeHistory nextH;
            nextH.propagateFromParent(acc, &curHist, op.History(), op.Shape(), feat.id(), TopoRole::GenericFace);
            acc = op.Shape();
            curHist = std::move(nextH);
            return true;
        };
        if (isCut) { BRepAlgoAPI_Cut cut; if (!applyBoolOp(cut, "cut")) return false; }
        else { BRepAlgoAPI_Fuse fuse; if (!applyBoolOp(fuse, "fuse")) return false; }
    }

    if (!ensureValidPositiveSolid(acc)) {
        errOut = QStringLiteral("Feature-scope Pattern/Mirror produced invalid B-Rep solid");
        return false;
    }
    outShape = acc;
    outHist = std::move(curHist);
    return true;
}

} // namespace TubeCAD::Model
