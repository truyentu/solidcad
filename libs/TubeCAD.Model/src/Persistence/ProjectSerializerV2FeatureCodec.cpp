// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2FeatureCodec.cpp
#include "ProjectSerializerV2Codec.h"
#include "ProjectSerializerV2B3ExtCodec.h"
#include "ProjectSerializerV2SurfaceCodec.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Features/RibFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Features/Tube/TubeFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <cmath>
#include <functional>
#include <memory>
#include <queue>
#include <unordered_map>
#include <utility>
#include <vector>

namespace TubeCAD::Model::detail {

namespace {

void setErr(QString* out, const QString& msg) { if (out) *out = msg; }

constexpr std::pair<ExtrudeDirection, const char*> kExtrudeDirNames[] = {
    {ExtrudeDirection::Normal, "Normal"},       {ExtrudeDirection::Symmetric, "Symmetric"},
    {ExtrudeDirection::TwoSides, "TwoSides"},   {ExtrudeDirection::Custom, "Custom"},
    {ExtrudeDirection::UpToStl, "UpToStl"},     {ExtrudeDirection::UpToBody, "UpToBody"},
};

QString extrudeDirToString(ExtrudeDirection dir)
{
    for (const auto& e : kExtrudeDirNames) {
        if (e.first == dir) return QString::fromLatin1(e.second);
    }
    return QStringLiteral("Normal");
}

bool parseExtrudeDir(const QString& text, ExtrudeDirection& out)
{
    for (const auto& e : kExtrudeDirNames) {
        if (text == QLatin1String(e.second)) {
            out = e.first;
            return true;
        }
    }
    return false;
}

template <typename RevolveT>
void writeRevolveAxis(QJsonObject& obj, const RevolveT& rev)
{
    if (rev.usesSketchLineAxis()) {
        obj[QStringLiteral("axisMode")] = QStringLiteral("SketchLine");
        obj[QStringLiteral("axisSketchLineId")] = rev.axisSketchLineId();
    } else {
        obj[QStringLiteral("axisMode")] = rev.usesAutoCenterline()
            ? QStringLiteral("AutoCenterline")
            : (rev.usesSketchXAxis()
                   ? QStringLiteral("SketchX")
                   : (rev.usesSketchYAxis() ? QStringLiteral("SketchY") : QStringLiteral("Custom")));
    }
    obj[QStringLiteral("midPlane")] = rev.isMidPlane();
    obj[QStringLiteral("reverseDirection")] = rev.isReverseDirection();
    if (!rev.selectedProfileIndices().empty()) {
        obj[QStringLiteral("selectedProfileIndices")] = intVectorToJson(rev.selectedProfileIndices());
    }
    const gp_Ax1 ax = rev.axis();
    obj[QStringLiteral("axisOrigin")] = vec3ToJson(ax.Location().X(), ax.Location().Y(), ax.Location().Z());
    obj[QStringLiteral("axisDirection")] = vec3ToJson(ax.Direction().X(), ax.Direction().Y(), ax.Direction().Z());
}

template <typename RevolveT>
bool readRevolveAxis(const QJsonObject& obj, RevolveT& rev, QString* errorOut)
{
    rev.setMidPlane(obj.value(QStringLiteral("midPlane")).toBool(false));
    rev.setReverseDirection(obj.value(QStringLiteral("reverseDirection")).toBool(false));
    if (obj.contains(QStringLiteral("selectedProfileIndices"))) {
        std::vector<int> selIdx;
        if (!jsonToNonNegIntVector(obj.value(QStringLiteral("selectedProfileIndices")), selIdx, errorOut)) {
            return false;
        }
        rev.setSelectedProfileIndices(selIdx);
    }
    const QString mode = obj.contains(QStringLiteral("axisMode"))
        ? obj.value(QStringLiteral("axisMode")).toString()
        : QStringLiteral("SketchX");
    if (mode == QLatin1String("AutoCenterline")) { rev.useAutoCenterline(); return true; }
    if (mode == QLatin1String("SketchX")) { rev.useSketchXAxis(); return true; }
    if (mode == QLatin1String("SketchY")) { rev.useSketchYAxis(); return true; }
    if (mode == QLatin1String("SketchLine")) {
        int lineId = -1;
        if (!readStrictInt(obj, QStringLiteral("axisSketchLineId"), lineId, true, -1, errorOut) || !isValidPositiveId(lineId)) {
            setErr(errorOut, QStringLiteral("Invalid axisSketchLineId on Revolve feature."));
            return false;
        }
        if (!rev.sketch() || !rev.sketch()->entity(lineId)) {
            setErr(errorOut, QStringLiteral("Revolve references missing sketch line %1.").arg(lineId));
            return false;
        }
        rev.useSketchLineAxis(lineId);
        return true;
    }
    if (mode == QLatin1String("Custom")) {
        double ox = 0, oy = 0, oz = 0, dx = 1, dy = 0, dz = 0;
        if (!jsonToVec3(obj.value(QStringLiteral("axisOrigin")), ox, oy, oz) ||
            !jsonToVec3(obj.value(QStringLiteral("axisDirection")), dx, dy, dz)) {
            setErr(errorOut, QStringLiteral("Invalid custom revolve axis vector."));
            return false;
        }
        const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!std::isfinite(len) || len <= 1e-12) {
            setErr(errorOut, QStringLiteral("Degenerate custom revolve axis direction."));
            return false;
        }
        rev.setAxis(ox, oy, oz, dx / len, dy / len, dz / len);
        return true;
    }
    setErr(errorOut, QStringLiteral("Unknown revolve axisMode '%1'.").arg(mode));
    return false;
}

Sketch* requireSketch(const PartDocument& doc, const QJsonObject& fo, const QString& key,
                      int fid, QString* errorOut)
{
    int sid = -1;
    if (!readStrictInt(fo, key, sid, true, -1, errorOut) || !isValidPositiveId(sid)) {
        setErr(errorOut, QStringLiteral("Feature %1 has invalid '%2'.").arg(fid).arg(key));
        return nullptr;
    }
    Sketch* sk = doc.sketch(sid);
    if (!sk) {
        setErr(errorOut, QStringLiteral("Feature %1 references missing sketch %2.").arg(fid).arg(sid));
        return nullptr;
    }
    return sk;
}

} // namespace

QJsonObject serializeFeature(const IFeature& feat, bool embedCachedBrepZ)
{
    QJsonObject obj{
        {QStringLiteral("id"), feat.id()},
        {QStringLiteral("name"), feat.name()},
        {QStringLiteral("type"), feat.typeName()},
        {QStringLiteral("suppressed"), feat.isSuppressed()}
    };
    if (const auto* ext = dynamic_cast<const ExtrudeFeature*>(&feat)) {
        obj[QStringLiteral("sketchId")] = ext->sketch() ? ext->sketch()->id() : -1;
        obj[QStringLiteral("depth")] = ext->depth();
        obj[QStringLiteral("depth2")] = ext->depth2();
        obj[QStringLiteral("directionMode")] = extrudeDirToString(ext->directionMode());
        const gp_Vec cd = ext->customDirection();
        obj[QStringLiteral("customDirection")] = vec3ToJson(cd.X(), cd.Y(), cd.Z());
        obj[QStringLiteral("draftAngle")] = ext->draftAngle();
        obj[QStringLiteral("weldOffsetGapMm")] = ext->weldOffsetGap();
        obj[QStringLiteral("fromOffsetMm")] = ext->fromOffset();
        obj[QStringLiteral("flipDirection")] = ext->flipDirection();
        obj[QStringLiteral("mergeResult")] = ext->mergeResult();
        obj[QStringLiteral("mergeTargetFeatureId")] = ext->mergeTargetFeature() ? ext->mergeTargetFeature()->id() : -1;
        if (!ext->selectedProfileIndices().empty()) {
            obj[QStringLiteral("selectedProfileIndices")] = intVectorToJson(ext->selectedProfileIndices());
        }
        if (ext->directionMode() == ExtrudeDirection::UpToBody && !ext->upToBodyShape().IsNull()) {
            QString b64;
            if (encodeInlineBrepSolid(ext->upToBodyShape(), b64)) obj[QStringLiteral("upToBodyBrepZ")] = b64;
        }
        serializeExtrudeExtFields(*ext, obj);
    } else if (const auto* cut = dynamic_cast<const CutExtrudeFeature*>(&feat)) {
        obj[QStringLiteral("sketchId")] = cut->sketch() ? cut->sketch()->id() : -1;
        obj[QStringLiteral("targetFeatureId")] = cut->targetBody() ? cut->targetBody()->id() : -1;
        obj[QStringLiteral("depth")] = cut->depth();
        obj[QStringLiteral("throughAll")] = cut->isThroughAll();
        obj[QStringLiteral("flipDirection")] = cut->isFlipDirection();
        serializeCutExtrudeExtFields(*cut, obj);
    } else if (const auto* rev = dynamic_cast<const RevolveFeature*>(&feat)) {
        obj[QStringLiteral("sketchId")] = rev->sketch() ? rev->sketch()->id() : -1;
        obj[QStringLiteral("angle")] = rev->angle();
        writeRevolveAxis(obj, *rev);
        serializeRevolveExtFields(*rev, obj);
    } else if (const auto* crev = dynamic_cast<const CutRevolveFeature*>(&feat)) {
        obj[QStringLiteral("sketchId")] = crev->sketch() ? crev->sketch()->id() : -1;
        obj[QStringLiteral("targetFeatureId")] = crev->targetBody() ? crev->targetBody()->id() : -1;
        obj[QStringLiteral("angle")] = crev->angle();
        writeRevolveAxis(obj, *crev);
    } else if (const auto* tube = dynamic_cast<const TubeFeature*>(&feat)) {
        obj[QStringLiteral("outerDiameter")] = tube->outerDiameter();
        obj[QStringLiteral("wallThickness")] = tube->wallThickness();
        obj[QStringLiteral("bendRadius")] = tube->bendRadius();
        obj[QStringLiteral("state")] = static_cast<int>(tube->state());
        obj[QStringLiteral("partNumber")] = tube->partNumber();
        obj[QStringLiteral("profileSketchId")] = tube->profileSketch() ? tube->profileSketch()->id() : -1;
        obj[QStringLiteral("pathSketchId")] = tube->pathSketch() ? tube->pathSketch()->id() : -1;
    } else if (const auto* b = dynamic_cast<const BooleanFeature*>(&feat)) {
        obj[QStringLiteral("firstFeatureId")] = b->firstShape() ? b->firstShape()->id() : -1;
        obj[QStringLiteral("secondFeatureId")] = b->secondShape() ? b->secondShape()->id() : -1;
        obj[QStringLiteral("booleanType")] = static_cast<int>(b->booleanType());
        serializeBooleanExtFields(*b, obj);
    } else {
        if (!serializeAdvancedFeature(feat, obj) && !serializeDatumFeature(feat, obj) &&
            !serializeSurfaceFeature(feat, embedCachedBrepZ, obj)) {
            serializeModifyFeature(feat, obj);
        }
    }
    return obj;
}

bool deserializeFeatures(const QJsonArray& featuresArray, PartDocument& doc, QString* errorOut, std::vector<QString>* outWarnings)
{
    std::vector<QString> localWarnings;
    auto& warnings = outWarnings ? *outWarnings : localWarnings;
    struct PendingLink { IFeature* feat = nullptr; int id1 = -1; int id2 = -1; bool isBinary = false; std::vector<int> extraIds; bool isSweepPath = false; };
    std::vector<PendingLink> pendingLinks;
    std::vector<std::unique_ptr<IFeature>> created;
    std::unordered_map<int, IFeature*> featById;

    for (const QJsonValue& val : featuresArray) {
        if (!val.isObject()) {
            setErr(errorOut, QStringLiteral("Non-object feature entry in project JSON."));
            return false;
        }
        const QJsonObject fo = val.toObject();
        int fid = -1;
        if (!readStrictInt(fo, QStringLiteral("id"), fid, true, -1, errorOut) || !isValidPositiveId(fid)) {
            setErr(errorOut, QStringLiteral("Invalid feature ID in project JSON."));
            return false;
        }
        if (featById.count(fid) != 0 || doc.sketch(fid) != nullptr) {
            setErr(errorOut, QStringLiteral("Duplicate or colliding feature ID %1.").arg(fid));
            return false;
        }
        if (fo.contains(QStringLiteral("suppressed")) && !fo.value(QStringLiteral("suppressed")).isBool()) {
            setErr(errorOut, QStringLiteral("Field 'suppressed' must be a boolean on feature %1.").arg(fid));
            return false;
        }
        const bool isSuppressed = fo.value(QStringLiteral("suppressed")).toBool(false);
        const QString fname = fo.value(QStringLiteral("name")).toString();
        const QString ftype = fo.value(QStringLiteral("type")).toString();
        std::unique_ptr<IFeature> feat;

        if (ftype == QLatin1String("ExtrudeFeature")) {
            Sketch* sk = requireSketch(doc, fo, QStringLiteral("sketchId"), fid, errorOut);
            if (!sk) return false;
            double depth = 10.0, depth2 = 0.0, draft = 0.0, weldGap = 0.0, fromOffset = 0.0;
            int mergeTargetId = -1;
            if (!readFiniteDouble(fo, QStringLiteral("depth"), depth, false, 10.0, errorOut) ||
                !readFiniteDouble(fo, QStringLiteral("depth2"), depth2, false, 0.0, errorOut) ||
                !readFiniteDouble(fo, QStringLiteral("draftAngle"), draft, false, 0.0, errorOut) ||
                !readFiniteDouble(fo, QStringLiteral("weldOffsetGapMm"), weldGap, false, 0.0, errorOut) ||
                !readFiniteDouble(fo, QStringLiteral("fromOffsetMm"), fromOffset, false, 0.0, errorOut) ||
                !readStrictInt(fo, QStringLiteral("mergeTargetFeatureId"), mergeTargetId, false, -1, errorOut)) return false;
            if (weldGap < 0.0) {
                setErr(errorOut, QStringLiteral("Negative weldOffsetGapMm on feature %1.").arg(fid));
                return false;
            }
            ExtrudeDirection dir = ExtrudeDirection::Normal;
            if (fo.contains(QStringLiteral("directionMode")) &&
                !parseExtrudeDir(fo.value(QStringLiteral("directionMode")).toString(), dir)) {
                setErr(errorOut, QStringLiteral("Invalid ExtrudeDirection for feature %1.").arg(fid));
                return false;
            }
            auto ext = std::make_unique<ExtrudeFeature>(fid);
            ext->setSketch(sk);
            ext->setDepth(depth);
            ext->setDepth2(depth2);
            ext->setDirectionMode(dir);
            if (fo.contains(QStringLiteral("customDirection"))) {
                double dx = 0, dy = 0, dz = 1;
                if (!jsonToVec3(fo.value(QStringLiteral("customDirection")), dx, dy, dz)) {
                    setErr(errorOut, QStringLiteral("Invalid customDirection for feature %1.").arg(fid));
                    return false;
                }
                ext->setCustomDirection(dx, dy, dz);
            }
            if (fo.contains(QStringLiteral("selectedProfileIndices"))) {
                std::vector<int> selIdx;
                if (!jsonToNonNegIntVector(fo.value(QStringLiteral("selectedProfileIndices")), selIdx, errorOut)) return false;
                ext->setSelectedProfileIndices(selIdx);
            }
            if (fo.contains(QStringLiteral("upToBodyBrepZ"))) {
                TopoDS_Shape upShape;
                if (!decodeInlineBrepSolid(fo.value(QStringLiteral("upToBodyBrepZ")),
                                           QStringLiteral("ExtrudeFeature %1").arg(fid), upShape, errorOut)) return false;
                ext->setUpToBodyShape(upShape);
            } else if (dir == ExtrudeDirection::UpToBody && mergeTargetId <= 0) {
                setErr(errorOut, QStringLiteral("ExtrudeFeature %1 with UpToBody requires upToBodyBrepZ or mergeTargetFeatureId.").arg(fid));
                return false;
            }
            ext->setDraftAngle(draft);
            ext->setWeldOffsetGap(weldGap);
            ext->setFromOffset(fromOffset);
            ext->setFlipDirection(fo.value(QStringLiteral("flipDirection")).toBool(false));
            ext->setMergeResult(fo.value(QStringLiteral("mergeResult")).toBool(false));
            if (!deserializeExtrudeExtFields(fo, *ext, errorOut)) return false;
            if (mergeTargetId > 0) pendingLinks.push_back({ext.get(), mergeTargetId, -1, false});
            feat = std::move(ext);
        } else if (ftype == QLatin1String("CutExtrudeFeature")) {
            Sketch* sk = requireSketch(doc, fo, QStringLiteral("sketchId"), fid, errorOut);
            if (!sk) return false;
            int targetId = -1;
            double depth = 10.0;
            if (!readStrictInt(fo, QStringLiteral("targetFeatureId"), targetId, true, -1, errorOut) ||
                !readFiniteDouble(fo, QStringLiteral("depth"), depth, false, 10.0, errorOut)) return false;
            if (!isValidPositiveId(targetId)) {
                setErr(errorOut, QStringLiteral("Invalid targetFeatureId %1 on feature %2.").arg(targetId).arg(fid));
                return false;
            }
            auto cut = std::make_unique<CutExtrudeFeature>(fid);
            cut->setSketch(sk);
            cut->setDepth(depth);
            cut->setFlipDirection(fo.value(QStringLiteral("flipDirection")).toBool(false));
            if (!deserializeCutExtrudeExtFields(fo, *cut, errorOut)) return false;
            pendingLinks.push_back({cut.get(), targetId, -1, false});
            feat = std::move(cut);
        } else if (ftype == QLatin1String("RevolveFeature")) {
            Sketch* sk = requireSketch(doc, fo, QStringLiteral("sketchId"), fid, errorOut);
            if (!sk) return false;
            double angle = 360.0;
            if (!readFiniteDouble(fo, QStringLiteral("angle"), angle, false, 360.0, errorOut)) return false;
            auto rev = std::make_unique<RevolveFeature>(fid);
            rev->setSketch(sk);
            rev->setAngle(angle);
            if (!readRevolveAxis(fo, *rev, errorOut)) return false;
            int revMergeTargetId = -1;
            if (!deserializeRevolveExtFields(fo, *rev, revMergeTargetId, errorOut)) return false;
            if (revMergeTargetId > 0) pendingLinks.push_back({rev.get(), revMergeTargetId, -1, false});
            feat = std::move(rev);
        } else if (ftype == QLatin1String("CutRevolveFeature")) {
            Sketch* sk = requireSketch(doc, fo, QStringLiteral("sketchId"), fid, errorOut);
            if (!sk) return false;
            int targetId = -1;
            double angle = 360.0;
            if (!readStrictInt(fo, QStringLiteral("targetFeatureId"), targetId, true, -1, errorOut) ||
                !readFiniteDouble(fo, QStringLiteral("angle"), angle, false, 360.0, errorOut)) return false;
            if (!isValidPositiveId(targetId)) {
                setErr(errorOut, QStringLiteral("Invalid targetFeatureId %1 on feature %2.").arg(targetId).arg(fid));
                return false;
            }
            auto crev = std::make_unique<CutRevolveFeature>(fid);
            crev->setSketch(sk);
            crev->setAngle(angle);
            if (!readRevolveAxis(fo, *crev, errorOut)) return false;
            pendingLinks.push_back({crev.get(), targetId, -1, false});
            feat = std::move(crev);
        } else if (ftype == QLatin1String("TubeFeature")) {
            double od = 50.8, wt = 3.0, br = 76.2;
            int stateInt = 0, psId = -1, lsId = -1;
            if (!readFiniteDouble(fo, QStringLiteral("outerDiameter"), od, false, 50.8, errorOut) ||
                !readFiniteDouble(fo, QStringLiteral("wallThickness"), wt, false, 3.0, errorOut) ||
                !readFiniteDouble(fo, QStringLiteral("bendRadius"), br, false, 76.2, errorOut) ||
                !readStrictInt(fo, QStringLiteral("state"), stateInt, false, 0, errorOut) ||
                !readStrictInt(fo, QStringLiteral("profileSketchId"), psId, false, -1, errorOut) ||
                !readStrictInt(fo, QStringLiteral("pathSketchId"), lsId, false, -1, errorOut)) return false;
            if (stateInt < static_cast<int>(TubeState::DRAWING) || stateInt > static_cast<int>(TubeState::TRIMMED)) {
                setErr(errorOut, QStringLiteral("Invalid TubeState %1 on feature %2.").arg(stateInt).arg(fid));
                return false;
            }
            auto tube = std::make_unique<TubeFeature>(fid);
            tube->setOuterDiameter(od);
            tube->setWallThickness(wt);
            tube->setBendRadius(br);
            tube->setState(static_cast<TubeState>(stateInt));
            tube->setPartNumber(fo.value(QStringLiteral("partNumber")).toString());
            if (psId != -1) {
                Sketch* ps = doc.sketch(psId);
                if (!ps) { setErr(errorOut, QStringLiteral("TubeFeature %1 references missing profileSketchId %2.").arg(fid).arg(psId)); return false; }
                tube->setProfileSketch(ps);
            }
            if (lsId != -1) {
                Sketch* ls = doc.sketch(lsId);
                if (!ls) { setErr(errorOut, QStringLiteral("TubeFeature %1 references missing pathSketchId %2.").arg(fid).arg(lsId)); return false; }
                tube->setPathSketch(ls);
            }
            feat = std::move(tube);
        } else if (ftype == QLatin1String("BooleanFeature")) {
            int bTypeInt = 0, id1 = -1, id2 = -1;
            if (!readStrictInt(fo, QStringLiteral("booleanType"), bTypeInt, false, 0, errorOut) ||
                !readStrictInt(fo, QStringLiteral("firstFeatureId"), id1, true, -1, errorOut) ||
                !readStrictInt(fo, QStringLiteral("secondFeatureId"), id2, false, -1, errorOut)) return false;
            if (bTypeInt < static_cast<int>(BooleanType::Union) || bTypeInt > static_cast<int>(BooleanType::Intersection)) {
                setErr(errorOut, QStringLiteral("Invalid BooleanType %1 on feature %2.").arg(bTypeInt).arg(fid));
                return false;
            }
            auto b = std::make_unique<BooleanFeature>(fid);
            b->setBooleanType(static_cast<BooleanType>(bTypeInt));
            std::vector<int> extraIds;
            if (!deserializeBooleanExtFields(fo, *b, extraIds, errorOut)) return false;
            if (!isValidPositiveId(id1) || (!isValidPositiveId(id2) && extraIds.empty() && b->externalToolShapes().empty())) {
                setErr(errorOut, QStringLiteral("Invalid BooleanFeature operand IDs on feature %1.").arg(fid));
                return false;
            }
            pendingLinks.push_back({b.get(), id1, id2, true, std::move(extraIds)});
            feat = std::move(b);
        } else if (ftype == QLatin1String("FilletFeature") ||
                   ftype == QLatin1String("ChamferFeature") ||
                   ftype == QLatin1String("SweepFeature") ||
                   ftype == QLatin1String("LoftFeature") ||
                   ftype == QLatin1String("HoleWizardFeature") ||
                   ftype == QLatin1String("RibFeature")) {
            int pendingTargetId = -1;
            if (!deserializeAdvancedFeature(ftype, fid, fo, doc, feat, pendingTargetId, errorOut)) return false;
            if (pendingTargetId >= 0) pendingLinks.push_back({feat.get(), pendingTargetId, -1, false});
            if (ftype == QLatin1String("SweepFeature")) {
                const int psId = fo.value(QStringLiteral("pathSourceBodyFeatureId")).toInt(-1);
                if (psId > 0) pendingLinks.push_back({feat.get(), psId, -1, false, {}, true});
            }
        } else if (ftype == QLatin1String("ReferencePlaneFeature") ||
                   ftype == QLatin1String("ReferenceAxisFeature") ||
                   ftype == QLatin1String("ReferencePointFeature")) {
            if (!deserializeDatumFeature(ftype, fid, fo, doc, feat, errorOut)) return false;
        } else if (ftype == QLatin1String("SubDSurfaceFeature") || ftype == QLatin1String("SurfaceTrimFeature") ||
                   ftype == QLatin1String("SplitPanelsFeature") || ftype == QLatin1String("SubD3DCurveFeature")) {
            int pendingTargetId = -1;
            if (!deserializeSurfaceFeature(ftype, fid, fo, doc, feat, pendingTargetId, warnings, errorOut)) return false;
            if (pendingTargetId >= 0) pendingLinks.push_back({feat.get(), pendingTargetId, -1, false});
        } else {
            int pendingTargetId = -1;
            if (!deserializeModifyFeature(ftype, fid, fo, doc, feat, pendingTargetId, errorOut)) return false;
            std::vector<int> extraIds;
            if (ftype == QLatin1String("Pattern3DFeature") && fo.contains(QStringLiteral("seedFeatureIds"))) {
                if (!jsonToNonNegIntVector(fo.value(QStringLiteral("seedFeatureIds")), extraIds, errorOut)) return false;
            }
            if (pendingTargetId >= 0) pendingLinks.push_back({feat.get(), pendingTargetId, -1, false, std::move(extraIds)});
        }

        if (!fname.isEmpty()) feat->setName(fname);
        feat->setSuppressed(isSuppressed);
        featById[fid] = feat.get();
        created.push_back(std::move(feat));
    }

    auto findFeat = [&](int id) -> IFeature* {
        const auto it = featById.find(id);
        return (it != featById.end()) ? it->second : nullptr;
    };

    std::unordered_map<int, int> inDegree;
    std::unordered_map<int, std::vector<int>> dependents;
    for (const auto& f : created) inDegree[f->id()] = 0;

    for (const auto& link : pendingLinks) {
        const int fid = link.feat->id();
        if (link.id1 == fid || (link.isBinary && link.id2 == fid)) {
            setErr(errorOut, QStringLiteral("Feature %1 cannot reference itself.").arg(fid));
            return false;
        }
        IFeature* f1 = findFeat(link.id1);
        if (!f1) {
            setErr(errorOut, QStringLiteral("Feature %1 references missing feature %2.").arg(fid).arg(link.id1));
            return false;
        }
        dependents[link.id1].push_back(fid);
        inDegree[fid]++;

        if (link.isBinary) {
            auto* b = static_cast<BooleanFeature*>(link.feat);
            b->setFirstShape(f1);
            if (isValidPositiveId(link.id2)) {
                if (link.id1 == link.id2) { setErr(errorOut, QStringLiteral("BooleanFeature %1 has duplicate dependency on feature %2.").arg(fid).arg(link.id1)); return false; }
                IFeature* f2 = findFeat(link.id2);
                if (!f2) { setErr(errorOut, QStringLiteral("BooleanFeature %1 references missing feature %2.").arg(fid).arg(link.id2)); return false; }
                dependents[link.id2].push_back(fid); inDegree[fid]++; b->setSecondShape(f2);
            }
            for (int eid : link.extraIds) {
                if (eid == fid || eid == link.id1) { setErr(errorOut, QStringLiteral("BooleanFeature %1 has invalid extra dependency %2.").arg(fid).arg(eid)); return false; }
                IFeature* fe = findFeat(eid);
                if (!fe) { setErr(errorOut, QStringLiteral("BooleanFeature %1 references missing feature %2.").arg(fid).arg(eid)); return false; }
                dependents[eid].push_back(fid); inDegree[fid]++; b->addExtraToolShape(fe);
            }
        } else if (auto* ext = dynamic_cast<ExtrudeFeature*>(link.feat)) {
            ext->setMergeTargetFeature(f1);
        } else if (auto* rev = dynamic_cast<RevolveFeature*>(link.feat)) {
            rev->setMergeTargetFeature(f1);
        } else if (auto* cut = dynamic_cast<CutExtrudeFeature*>(link.feat)) {
            cut->setTargetBody(f1);
        } else if (auto* crev = dynamic_cast<CutRevolveFeature*>(link.feat)) {
            crev->setTargetBody(f1);
        } else if (auto* fil = dynamic_cast<FilletFeature*>(link.feat)) {
            fil->setBaseFeature(f1);
        } else if (auto* ch = dynamic_cast<ChamferFeature*>(link.feat)) {
            ch->setBaseFeature(f1);
        } else if (auto* hole = dynamic_cast<HoleWizardFeature*>(link.feat)) {
            hole->setTargetBody(f1);
        } else if (auto* rib = dynamic_cast<RibFeature*>(link.feat)) {
            rib->setTargetBody(f1);
        } else if (auto* sw = dynamic_cast<SweepFeature*>(link.feat)) {
            if (link.isSweepPath) sw->setPathEdgeRefs(sw->pathEdgeRefs(), f1);
            else sw->setMergeTargetFeature(f1);
        } else if (auto* lf = dynamic_cast<LoftFeature*>(link.feat)) {
            lf->setMergeTargetFeature(f1);
        } else {
            bool surfaceHandled = false;
            if (!linkSurfaceFeatureTarget(link.feat, f1, &surfaceHandled, errorOut)) {
                if (surfaceHandled) return false;
                linkModifyFeatureTarget(link.feat, f1);
            }
            if (auto* pat = dynamic_cast<Pattern3DFeature*>(link.feat)) {
                for (int eid : link.extraIds) {
                    if (IFeature* fe = findFeat(eid); fe && eid != fid) {
                        if (eid != link.id1) { dependents[eid].push_back(fid); inDegree[fid]++; }
                        pat->addSeedFeature(fe);
                    }
                }
            }
        }
    }

    // Deterministic Kahn topological sort: reject any dependency cycle among features.
    std::priority_queue<int, std::vector<int>, std::greater<int>> ready;
    for (const auto& [id, deg] : inDegree) {
        if (deg == 0) ready.push(id);
    }
    size_t visited = 0;
    while (!ready.empty()) {
        const int cur = ready.top();
        ready.pop();
        ++visited;
        if (auto it = dependents.find(cur); it != dependents.end()) {
            for (int dep : it->second) {
                if (--inDegree[dep] == 0) ready.push(dep);
            }
        }
    }
    if (visited != created.size()) {
        setErr(errorOut, QStringLiteral("Circular dependency detected among features in project JSON."));
        return false;
    }

    for (auto& feat : created) {
        doc.addFeature(std::move(feat));
    }
    return true;
}

} // namespace TubeCAD::Model::detail
