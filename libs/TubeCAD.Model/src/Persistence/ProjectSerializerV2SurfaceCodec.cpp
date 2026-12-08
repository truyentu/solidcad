// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SurfaceCodec.cpp
// Layer 2 .tcproj v3 feature codec for SubDSurfaceFeature, SurfaceTrimFeature, SplitPanelsFeature.
#include "ProjectSerializerV2SurfaceCodec.h"
#include "ProjectSerializerV2Codec.h"
#include "ProjectSerializerV2SurfaceCageCodec.h"
#include "ProjectSerializerV2SurfaceRecipesCodec.h"
#include "ProjectSerializerV2SurfaceWave2Codec.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepCheck_Analyzer.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>

#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace TubeCAD::Model::detail {

namespace {

bool validateCachedShapeAndProvenance(const TopoDS_Shape& cachedShape,
                                      const SurfaceBRep::FaceProvenanceMap& prov,
                                      QString& outReason)
{
    try {
        if (cachedShape.IsNull() || BRepCheck_Analyzer(cachedShape, Standard_False).IsValid() != Standard_True) {
            outReason = QStringLiteral("Cached B-Rep failed topology validity check.");
            return false;
        }
        TopTools_IndexedMapOfShape fMap;
        TopExp::MapShapes(cachedShape, TopAbs_FACE, fMap);
        const int nFaces = fMap.Extent();
        if (nFaces <= 0 || static_cast<int>(prov.size()) != nFaces) {
            outReason = QStringLiteral("cachedFaceProvenance size (%1) does not match cached B-Rep face count (%2).")
                .arg(static_cast<int>(prov.size())).arg(nFaces);
            return false;
        }
        std::vector<uint8_t> seen(static_cast<size_t>(nFaces + 1), 0U);
        for (const auto& entry : prov) {
            if (entry.faceIndex < 1 || entry.faceIndex > nFaces || seen[static_cast<size_t>(entry.faceIndex)] != 0U) {
                outReason = QStringLiteral("cachedFaceProvenance contains out-of-range or duplicate faceIndex %1.").arg(entry.faceIndex);
                return false;
            }
            seen[static_cast<size_t>(entry.faceIndex)] = 1U;
        }
        return true;
    } catch (const Standard_Failure&) {
        outReason = QStringLiteral("OCCT exception validating cached B-Rep.");
        return false;
    }
}

} // namespace

bool serializeSurfaceFeature(const IFeature& feature, bool embedCachedBrepZ, QJsonObject& obj)
{
    if (const auto* subd = dynamic_cast<const SubDSurfaceFeature*>(&feature)) {
        obj[QStringLiteral("cage")] = serializeSubDCage(subd->cage());
        obj[QStringLiteral("thickenEnabled")] = subd->thickenEnabled();
        obj[QStringLiteral("keepOpenShell")] = subd->keepOpenShell();

        const auto& th = subd->thickenOptions();
        obj[QStringLiteral("thickenOptions")] = QJsonObject{
            {QStringLiteral("thicknessMm"), th.thicknessMm},
            {QStringLiteral("inward"), th.inward},
            {QStringLiteral("maxEvenFactor"), th.maxEvenFactor},
            {QStringLiteral("enableTukeyFilter"), th.enableTukeyFilter},
            {QStringLiteral("enableSelfIntersectionGuard"), th.enableSelfIntersectionGuard},
            {QStringLiteral("flatRim"), th.flatRim},
            {QStringLiteral("rimCreaseSharpness"), th.rimCreaseSharpness},
            {QStringLiteral("rimProfile"), static_cast<int>(th.rimProfile)},
            {QStringLiteral("moldClearanceOffsetMm"), th.moldClearanceOffsetMm},
            {QStringLiteral("clampWarnRatio"), th.clampWarnRatio}
        };

        const auto& co = subd->convertOptions();
        obj[QStringLiteral("convertOptions")] = QJsonObject{
            {QStringLiteral("packingMode"), static_cast<int>(co.packingMode)},
            {QStringLiteral("maxIsolationLevel"), co.maxIsolationLevel},
            {QStringLiteral("useInfSharpPatch"), co.useInfSharpPatch},
            {QStringLiteral("boundaryMode"), static_cast<int>(co.boundaryMode)},
            {QStringLiteral("sewingToleranceMm"), co.sewingToleranceMm},
            {QStringLiteral("makeSolidIfClosed"), co.makeSolidIfClosed},
            {QStringLiteral("enableBfrG1Refinement"), co.enableBfrG1Refinement},
            {QStringLiteral("targetEvG1Deg"), co.targetEvG1Deg}
        };

        const auto& dc = subd->draftCheckConfig();
        obj[QStringLiteral("draftCheck")] = QJsonObject{
            {QStringLiteral("enabled"), dc.enabled},
            {QStringLiteral("pullDir"), vec3ToJson(dc.pullDir.x(), dc.pullDir.y(), dc.pullDir.z())},
            {QStringLiteral("minDraftDeg"), dc.minDraftDeg}
        };

        if (subd->symmetryPlane().has_value()) {
            obj[QStringLiteral("symmetryPlane")] = serializeSymmetrySpec(*subd->symmetryPlane());
        }
        serializeSurfaceRecipes(*subd, obj);
        if (subd->wheelArchParams().has_value()) {
            const auto& wa = *subd->wheelArchParams();
            obj[QStringLiteral("wheelArchParams")] = QJsonObject{
                {QStringLiteral("tireOdMm"), wa.tireOdMm}, {QStringLiteral("tireWidthMm"), wa.tireWidthMm},
                {QStringLiteral("bumpMm"), wa.bumpMm}, {QStringLiteral("reboundMm"), wa.reboundMm},
                {QStringLiteral("frontSteerDeg"), wa.frontSteerDeg}, {QStringLiteral("rearSteerDeg"), wa.rearSteerDeg},
                {QStringLiteral("wheelbaseMm"), wa.wheelbaseMm}, {QStringLiteral("trackFrontMm"), wa.trackFrontMm},
                {QStringLiteral("trackRearMm"), wa.trackRearMm}, {QStringLiteral("hubZMm"), wa.hubZMm},
                {QStringLiteral("chassisOrigin"), vec3ToJson(wa.chassisOrigin.x(), wa.chassisOrigin.y(), wa.chassisOrigin.z())}
            };
        }

        serializeSurfaceWave2Ext(subd->wave2Ext(), obj);

        if (embedCachedBrepZ && subd->hasShape()) {
            QString brepB64;
            if (encodeCachedBrepZ(subd->shape(), brepB64)) {
                obj[QStringLiteral("cageSha256")] = subd->computeCageSha256();
                obj[QStringLiteral("cachedIsSolid")] = subd->isSolid();
                obj[QStringLiteral("cachedBrepZ")] = brepB64;
                obj[QStringLiteral("cachedFaceProvenance")] = serializeProvenance(subd->faceProvenance());
            }
        }
        return true;
    }

    if (const auto* trim = dynamic_cast<const SurfaceTrimFeature*>(&feature)) {
        obj[QStringLiteral("targetFeatureId")] = trim->targetBody() ? trim->targetBody()->id() : -1;
        obj[QStringLiteral("trimSketchId")] = trim->trimSketch() ? trim->trimSketch()->id() : -1;
        obj[QStringLiteral("projectionMode")] = static_cast<int>(trim->projectionMode());
        const auto& cd = trim->customDirection();
        obj[QStringLiteral("customDirection")] = vec3ToJson(cd.x(), cd.y(), cd.z());
        obj[QStringLiteral("trimAction")] = static_cast<int>(trim->trimAction());
        obj[QStringLiteral("keepSidePositive2D")] = trim->keepSidePositive2D();
        obj[QStringLiteral("fuzzyTolMm")] = trim->fuzzyTolMm();
        obj[QStringLiteral("checkBoundarySpan")] = trim->checkBoundarySpan();
        if (!trim->explicitCurves().empty()) {
            obj[QStringLiteral("explicitPlane")] = serializeProjPlane(trim->explicitPlane());
            obj[QStringLiteral("explicitCurves")] = serializeCurves2D(trim->explicitCurves());
        }
        QJsonArray selPts;
        for (const auto& p : trim->selectionPoints3D()) selPts.append(vec3ToJson(p.x(), p.y(), p.z()));
        if (!selPts.isEmpty()) obj[QStringLiteral("selectionPoints3D")] = selPts;
        return true;
    }

    if (const auto* sp = dynamic_cast<const SplitPanelsFeature*>(&feature)) {
        obj[QStringLiteral("targetFeatureId")] = sp->targetBody() ? sp->targetBody()->id() : -1;
        obj[QStringLiteral("splitSketchId")] = sp->splitSketch() ? sp->splitSketch()->id() : -1;
        obj[QStringLiteral("projectionMode")] = static_cast<int>(sp->projectionMode());
        const auto& cd = sp->customDirection();
        obj[QStringLiteral("customDirection")] = vec3ToJson(cd.x(), cd.y(), cd.z());
        obj[QStringLiteral("panelGapMm")] = sp->panelGapMm();
        obj[QStringLiteral("cornerJoinStyle")] = static_cast<int>(sp->cornerJoinStyle());
        obj[QStringLiteral("fuzzyTolMm")] = sp->fuzzyTolMm();
        obj[QStringLiteral("nextUidSeed")] = static_cast<qint64>(sp->nextUidSeed());
        if (!sp->explicitCurves().empty()) {
            obj[QStringLiteral("explicitPlane")] = serializeProjPlane(sp->explicitPlane());
            obj[QStringLiteral("explicitCurves")] = serializeCurves2D(sp->explicitCurves());
        }
        QJsonArray prevArr;
        for (const auto& ps : sp->previousPanels()) {
            prevArr.append(QJsonObject{
                {QStringLiteral("uid"), static_cast<qint64>(ps.panelUid)},
                {QStringLiteral("normC"), vec3ToJson(ps.normalizedCentroid.x(), ps.normalizedCentroid.y(), ps.normalizedCentroid.z())},
                {QStringLiteral("normA"), ps.normalizedArea},
                {QStringLiteral("area"), ps.surfaceAreaMm2},
                {QStringLiteral("vol"), ps.volumeMm3}
            });
        }
        if (!prevArr.isEmpty()) obj[QStringLiteral("previousPanels")] = prevArr;
        return true;
    }
    if (const auto* crv = dynamic_cast<const SubD3DCurveFeature*>(&feature)) {
        serializeSubD3DCurveFeature(*crv, obj);
        return true;
    }
    return false;
}

bool deserializeSurfaceFeature(
    const QString& ftype, int fid, const QJsonObject& fo, PartDocument& doc,
    std::unique_ptr<IFeature>& outFeat, int& outPendingTargetId,
    std::vector<QString>& outWarnings, QString* errorOut)
{
    outPendingTargetId = -1;

    if (ftype == QLatin1String("SubDSurfaceFeature")) {
        auto subd = std::make_unique<SubDSurfaceFeature>(fid);
        SubDCore::SubDCage cage;
        if (!deserializeSubDCage(fo.value(QStringLiteral("cage")).toObject(), cage, errorOut)) return false;
        subd->setCage(cage);
        subd->setThickenEnabled(fo.value(QStringLiteral("thickenEnabled")).toBool(false));
        subd->setKeepOpenShell(fo.value(QStringLiteral("keepOpenShell")).toBool(false));

        if (fo.contains(QStringLiteral("thickenOptions"))) {
            const QJsonObject to = fo.value(QStringLiteral("thickenOptions")).toObject();
            SubDCore::ThickenOptions th;
            if (!readFiniteDouble(to, QStringLiteral("thicknessMm"), th.thicknessMm, false, 2.5, errorOut)) return false;
            th.inward = to.value(QStringLiteral("inward")).toBool(true);
            if (!readFiniteDouble(to, QStringLiteral("maxEvenFactor"), th.maxEvenFactor, false, 2.0, errorOut)) return false;
            th.enableTukeyFilter = to.value(QStringLiteral("enableTukeyFilter")).toBool(true);
            th.enableSelfIntersectionGuard = to.value(QStringLiteral("enableSelfIntersectionGuard")).toBool(true);
            th.flatRim = to.value(QStringLiteral("flatRim")).toBool(true);
            if (!readFiniteDouble(to, QStringLiteral("rimCreaseSharpness"), th.rimCreaseSharpness, false, -1.0, errorOut)) return false;
            th.rimProfile = static_cast<SubDCore::RimProfile>(std::clamp(to.value(QStringLiteral("rimProfile")).toInt(0), 0, 2));
            if (!readFiniteDouble(to, QStringLiteral("moldClearanceOffsetMm"), th.moldClearanceOffsetMm, false, 0.0, errorOut)) return false;
            if (!readFiniteDouble(to, QStringLiteral("clampWarnRatio"), th.clampWarnRatio, false, 0.70, errorOut)) return false;
            subd->setThickenOptions(th);
        }
        if (fo.contains(QStringLiteral("convertOptions"))) {
            const QJsonObject co = fo.value(QStringLiteral("convertOptions")).toObject();
            SurfaceBRep::BRepConversionOptions opt;
            opt.packingMode = static_cast<SurfaceBRep::FacePackingMode>(std::clamp(co.value(QStringLiteral("packingMode")).toInt(0), 0, 1));
            opt.maxIsolationLevel = co.value(QStringLiteral("maxIsolationLevel")).toInt(2);
            opt.useInfSharpPatch = co.value(QStringLiteral("useInfSharpPatch")).toBool(true);
            opt.boundaryMode = static_cast<SubDCore::BoundaryInterpolation>(std::clamp(co.value(QStringLiteral("boundaryMode")).toInt(1), 0, 1));
            if (!readFiniteDouble(co, QStringLiteral("sewingToleranceMm"), opt.sewingToleranceMm, false, 1e-3, errorOut)) return false;
            opt.makeSolidIfClosed = co.value(QStringLiteral("makeSolidIfClosed")).toBool(true);
            opt.enableBfrG1Refinement = co.value(QStringLiteral("enableBfrG1Refinement")).toBool(true);
            if (!readFiniteDouble(co, QStringLiteral("targetEvG1Deg"), opt.targetEvG1Deg, false, 0.5, errorOut)) return false;
            subd->setConvertOptions(opt);
        }
        if (fo.contains(QStringLiteral("draftCheck"))) {
            const QJsonObject dcObj = fo.value(QStringLiteral("draftCheck")).toObject();
            SurfaceDraftCheckConfig dc;
            dc.enabled = dcObj.value(QStringLiteral("enabled")).toBool(false);
            double dx = 0, dy = 0, dz = 1;
            if (jsonToVec3(dcObj.value(QStringLiteral("pullDir")), dx, dy, dz)) dc.pullDir = {dx, dy, dz};
            if (!readFiniteDouble(dcObj, QStringLiteral("minDraftDeg"), dc.minDraftDeg, false, 2.0, errorOut)) return false;
            subd->setDraftCheckConfig(dc);
        }
        if (fo.contains(QStringLiteral("symmetryPlane"))) {
            SubDCore::SymmetryPlaneSpec sp;
            if (!deserializeSymmetrySpec(fo.value(QStringLiteral("symmetryPlane")).toObject(), sp, errorOut)) return false;
            subd->setSymmetryPlane(sp);
        }
        if (!deserializeSurfaceRecipes(fo, *subd, errorOut)) return false;
        if (fo.contains(QStringLiteral("wheelArchParams"))) {
            const QJsonObject waObj = fo.value(QStringLiteral("wheelArchParams")).toObject();
            SubDCore::WheelArchParams wa;
            if (!readFiniteDouble(waObj, QStringLiteral("tireOdMm"), wa.tireOdMm, false, 680.0, errorOut)) return false;
            if (!readFiniteDouble(waObj, QStringLiteral("tireWidthMm"), wa.tireWidthMm, false, 245.0, errorOut)) return false;
            if (!readFiniteDouble(waObj, QStringLiteral("bumpMm"), wa.bumpMm, false, 90.0, errorOut)) return false;
            if (!readFiniteDouble(waObj, QStringLiteral("reboundMm"), wa.reboundMm, false, 70.0, errorOut)) return false;
            if (!readFiniteDouble(waObj, QStringLiteral("frontSteerDeg"), wa.frontSteerDeg, false, 35.0, errorOut)) return false;
            if (!readFiniteDouble(waObj, QStringLiteral("rearSteerDeg"), wa.rearSteerDeg, false, 0.0, errorOut)) return false;
            if (!readFiniteDouble(waObj, QStringLiteral("wheelbaseMm"), wa.wheelbaseMm, false, 2600.0, errorOut)) return false;
            if (!readFiniteDouble(waObj, QStringLiteral("trackFrontMm"), wa.trackFrontMm, false, 1580.0, errorOut)) return false;
            if (!readFiniteDouble(waObj, QStringLiteral("trackRearMm"), wa.trackRearMm, false, 1600.0, errorOut)) return false;
            if (!readFiniteDouble(waObj, QStringLiteral("hubZMm"), wa.hubZMm, false, 340.0, errorOut)) return false;
            double cx = 0, cy = 0, cz = 0;
            if (jsonToVec3(waObj.value(QStringLiteral("chassisOrigin")), cx, cy, cz)) wa.chassisOrigin = {cx, cy, cz};
            subd->setWheelArchParams(wa);
        }

        SubDWave2ExtState w2Ext;
        if (!deserializeSurfaceWave2Ext(fo, w2Ext, errorOut)) return false;
        if (w2Ext.hasAnyWave2Data()) subd->setWave2Ext(w2Ext);

        // Validate optional embedded cachedBrepZ with strict SHA-256 + streaming zip-bomb + BRepCheck + 100% provenance guard
        if (fo.contains(QStringLiteral("cachedBrepZ"))) {
            const QString fileSha = fo.value(QStringLiteral("cageSha256")).toString();
            const QString expectedSha = subd->computeCageSha256();
            if (fileSha.isEmpty() || fileSha != expectedSha) {
                outWarnings.push_back(QStringLiteral("ERR_CACHE_CORRUPT_OR_ZIPBOMB: Feature %1 cageSha256 mismatch; falling back to SubDCage rebuild.").arg(fid));
            } else {
                TopoDS_Shape cachedShape;
                QString reason;
                if (!decodeCachedBrepZGuarded(fo.value(QStringLiteral("cachedBrepZ")).toString(), cachedShape, reason)) {
                    outWarnings.push_back(QStringLiteral("ERR_CACHE_CORRUPT_OR_ZIPBOMB: Feature %1 %2 Falling back to SubDCage rebuild.").arg(fid).arg(reason));
                } else {
                    const auto prov = deserializeProvenance(fo.value(QStringLiteral("cachedFaceProvenance")).toArray());
                    QString provReason;
                    if (!validateCachedShapeAndProvenance(cachedShape, prov, provReason)) {
                        outWarnings.push_back(QStringLiteral("ERR_CACHE_CORRUPT_OR_ZIPBOMB: Feature %1 %2 Falling back to SubDCage rebuild.").arg(fid).arg(provReason));
                    } else {
                        const bool isSolid = fo.value(QStringLiteral("cachedIsSolid")).toBool(true);
                        subd->setCachedBrep(cachedShape, prov, fileSha, isSolid);
                    }
                }
            }
        }

        outFeat = std::move(subd);
        return true;
    }

    if (ftype == QLatin1String("SurfaceTrimFeature")) {
        auto trim = std::make_unique<SurfaceTrimFeature>(fid);
        outPendingTargetId = fo.value(QStringLiteral("targetFeatureId")).toInt(-1);
        const int skId = fo.value(QStringLiteral("trimSketchId")).toInt(-1);
        if (skId > 0) {
            Sketch* sk = doc.sketch(skId);
            if (!sk) {
                if (errorOut) *errorOut = QStringLiteral("SurfaceTrimFeature %1 references missing sketch %2.").arg(fid).arg(skId);
                return false;
            }
            trim->setTrimSketch(sk);
        }
        trim->setProjectionMode(static_cast<SurfaceBRep::ProjectionDirectionMode>(std::clamp(fo.value(QStringLiteral("projectionMode")).toInt(1), 0, 2)));
        double cx = 0, cy = 0, cz = 1;
        if (jsonToVec3(fo.value(QStringLiteral("customDirection")), cx, cy, cz)) trim->setCustomDirection({cx, cy, cz});
        trim->setTrimAction(static_cast<SurfaceBRep::TrimActionMode>(std::clamp(fo.value(QStringLiteral("trimAction")).toInt(0), 0, 1)));
        trim->setKeepSidePositive2D(fo.value(QStringLiteral("keepSidePositive2D")).toBool(true));
        double fuzzyTol = 1e-3;
        if (!readFiniteDouble(fo, QStringLiteral("fuzzyTolMm"), fuzzyTol, false, 1e-3, errorOut)) return false;
        trim->setFuzzyTolMm(fuzzyTol);
        trim->setCheckBoundarySpan(fo.value(QStringLiteral("checkBoundarySpan")).toBool(true));
        if (fo.contains(QStringLiteral("explicitCurves"))) {
            SurfaceBRep::ProjectionPlaneFrame pf;
            if (deserializeProjPlane(fo.value(QStringLiteral("explicitPlane")).toObject(), pf)) {
                trim->setExplicitCurves(pf, deserializeCurves2D(fo.value(QStringLiteral("explicitCurves")).toArray()));
            }
        }
        std::vector<Eigen::Vector3d> selPts;
        for (const QJsonValue& pv : fo.value(QStringLiteral("selectionPoints3D")).toArray()) {
            double x = 0, y = 0, z = 0;
            if (jsonToVec3(pv, x, y, z)) selPts.emplace_back(x, y, z);
        }
        if (!selPts.empty()) trim->setSelectionPoints3D(selPts);
        outFeat = std::move(trim);
        return true;
    }

    if (ftype == QLatin1String("SplitPanelsFeature")) {
        auto sp = std::make_unique<SplitPanelsFeature>(fid);
        outPendingTargetId = fo.value(QStringLiteral("targetFeatureId")).toInt(-1);
        const int skId = fo.value(QStringLiteral("splitSketchId")).toInt(-1);
        if (skId > 0) {
            Sketch* sk = doc.sketch(skId);
            if (!sk) {
                if (errorOut) *errorOut = QStringLiteral("SplitPanelsFeature %1 references missing sketch %2.").arg(fid).arg(skId);
                return false;
            }
            sp->setSplitSketch(sk);
        }
        sp->setProjectionMode(static_cast<SurfaceBRep::ProjectionDirectionMode>(std::clamp(fo.value(QStringLiteral("projectionMode")).toInt(1), 0, 2)));
        double cx = 0, cy = 0, cz = 1;
        if (jsonToVec3(fo.value(QStringLiteral("customDirection")), cx, cy, cz)) sp->setCustomDirection({cx, cy, cz});
        double panelGap = 4.0;
        if (!readFiniteDouble(fo, QStringLiteral("panelGapMm"), panelGap, false, 4.0, errorOut)) return false;
        sp->setPanelGapMm(panelGap);
        sp->setCornerJoinStyle(static_cast<SurfaceBRep::CornerJoinStyle>(std::clamp(fo.value(QStringLiteral("cornerJoinStyle")).toInt(0), 0, 1)));
        double fuzzyTol = 1e-3;
        if (!readFiniteDouble(fo, QStringLiteral("fuzzyTolMm"), fuzzyTol, false, 1e-3, errorOut)) return false;
        sp->setFuzzyTolMm(fuzzyTol);
        if (fo.contains(QStringLiteral("explicitCurves"))) {
            SurfaceBRep::ProjectionPlaneFrame pf;
            if (deserializeProjPlane(fo.value(QStringLiteral("explicitPlane")).toObject(), pf)) {
                sp->setExplicitCurves(pf, deserializeCurves2D(fo.value(QStringLiteral("explicitCurves")).toArray()));
            }
        }
        std::vector<SurfaceBRep::PanelSignature> sigs;
        for (const QJsonValue& sv : fo.value(QStringLiteral("previousPanels")).toArray()) {
            const QJsonObject so = sv.toObject();
            SurfaceBRep::PanelSignature ps;
            ps.panelUid = static_cast<uint64_t>(std::max<qint64>(0, so.value(QStringLiteral("uid")).toVariant().toLongLong()));
            double nx = 0, ny = 0, nz = 0;
            if (jsonToVec3(so.value(QStringLiteral("normC")), nx, ny, nz)) ps.normalizedCentroid = {nx, ny, nz};
            ps.normalizedArea = so.value(QStringLiteral("normA")).toDouble(0.0);
            ps.surfaceAreaMm2 = so.value(QStringLiteral("area")).toDouble(0.0);
            ps.volumeMm3 = so.value(QStringLiteral("vol")).toDouble(0.0);
            sigs.push_back(ps);
        }
        const uint64_t seed = static_cast<uint64_t>(std::max<qint64>(1, fo.value(QStringLiteral("nextUidSeed")).toVariant().toLongLong()));
        sp->setPreviousPanels(sigs, seed);
        outFeat = std::move(sp);
        return true;
    }

    if (ftype == QLatin1String("SubD3DCurveFeature")) {
        return deserializeSubD3DCurveFeature(fid, fo, outFeat, outPendingTargetId, errorOut);
    }

    return false;
}

bool linkSurfaceFeatureTarget(IFeature* feat, IFeature* target, bool* outHandled, QString* errorOut)
{
    if (outHandled) *outHandled = false;
    if (!feat) return false;
    if (auto* trim = dynamic_cast<SurfaceTrimFeature*>(feat)) {
        if (outHandled) *outHandled = true;
        trim->setTargetBody(target);
        return true;
    }
    if (auto* sp = dynamic_cast<SplitPanelsFeature*>(feat)) {
        if (outHandled) *outHandled = true;
        sp->setTargetBody(target);
        return true;
    }
    if (auto* crv = dynamic_cast<SubD3DCurveFeature*>(feat)) {
        if (outHandled) *outHandled = true;
        auto* srcSubd = dynamic_cast<SubDSurfaceFeature*>(target);
        if (!srcSubd) {
            if (errorOut) {
                *errorOut = QStringLiteral("SubD3DCurveFeature %1 references non-SubDSurfaceFeature target %2.")
                    .arg(crv->id()).arg(target ? target->id() : -1);
            }
            return false;
        }
        crv->setSourceFeature(srcSubd);
        return true;
    }
    return false;
}

} // namespace TubeCAD::Model::detail
