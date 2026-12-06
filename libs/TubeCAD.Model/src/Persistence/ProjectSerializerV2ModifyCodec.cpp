// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2ModifyCodec.cpp
#include "ProjectSerializerV2Codec.h"
#include "ProjectSerializerV2B3ExtCodec.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>
#include <TubeCAD/Model/Features/ShellFeature.h>
#include <TubeCAD/Model/Features/SplitBodyFeature.h>
#include <TubeCAD/Model/Features/TransformBodyFeature.h>

#include <climits>
#include <cmath>
#include <utility>
#include <vector>

namespace TubeCAD::Model::detail {

namespace {

constexpr int kMaxPatternCount = 256;

void setErr(QString* out, const QString& msg) { if (out) *out = msg; }

constexpr std::pair<Pattern3DMode, const char*> kPattern3DModeNames[] = {
    {Pattern3DMode::Mirror, "Mirror"},
    {Pattern3DMode::Linear, "Linear"},
    {Pattern3DMode::Circular, "Circular"},
};

QString patternModeToString(Pattern3DMode mode)
{
    for (const auto& entry : kPattern3DModeNames) {
        if (entry.first == mode) return QString::fromLatin1(entry.second);
    }
    return QStringLiteral("Linear");
}

bool parsePatternMode(const QString& text, Pattern3DMode& out)
{
    for (const auto& entry : kPattern3DModeNames) {
        if (text == QLatin1String(entry.second)) {
            out = entry.first;
            return true;
        }
    }
    return false;
}

bool readStrictNonNegativeArrayInt(const QJsonValue& v, int& out)
{
    if (!v.isDouble()) return false;
    const double d = v.toDouble();
    if (!std::isfinite(d) || std::trunc(d) != d || d < 0.0 || d > static_cast<double>(INT_MAX)) {
        return false;
    }
    out = static_cast<int>(d);
    return true;
}

bool readTargetBodyId(const QJsonObject& fo, int fid, const char* typeLabel, int& outTargetId, QString* errorOut)
{
    if (!readStrictInt(fo, QStringLiteral("targetBodyFeatureId"), outTargetId, true, -1, errorOut) ||
        !isValidPositiveId(outTargetId)) {
        setErr(errorOut, QStringLiteral("Invalid targetBodyFeatureId on %1 %2.")
            .arg(QLatin1String(typeLabel)).arg(fid));
        return false;
    }
    return true;
}

} // namespace

bool serializeModifyFeature(const IFeature& feat, QJsonObject& obj)
{
    if (const auto* off = dynamic_cast<const OffsetFaceFeature*>(&feat)) {
        obj[QStringLiteral("targetBodyFeatureId")] = off->targetBody() ? off->targetBody()->id() : -1;
        obj[QStringLiteral("faceIndex")] = off->faceIndex();
        if (off->hasFaceRef()) {
            obj[QStringLiteral("faceRef")] = topoRefToJson(off->faceRef());
        }
        if (!off->extraFaceRefs().empty()) {
            QJsonArray extraArr;
            for (const auto& r : off->extraFaceRefs()) {
                if (r.isValidRef()) extraArr.append(topoRefToJson(r));
            }
            if (!extraArr.isEmpty()) obj[QStringLiteral("extraFaceRefs")] = extraArr;
        }
        obj[QStringLiteral("offsetMm")] = off->offsetMm();
        return true;
    }
    if (const auto* sh = dynamic_cast<const ShellFeature*>(&feat)) {
        obj[QStringLiteral("targetBodyFeatureId")] = sh->targetBody() ? sh->targetBody()->id() : -1;
        obj[QStringLiteral("wallThicknessMm")] = sh->wallThicknessMm();
        QJsonArray openIdx;
        for (int idx : sh->openFaceIndices()) openIdx.append(idx);
        obj[QStringLiteral("openFaceIndices")] = openIdx;
        if (!sh->openFaceRefs().empty()) {
            QJsonArray openRefs;
            for (const auto& r : sh->openFaceRefs()) openRefs.append(topoRefToJson(r));
            obj[QStringLiteral("openFaceRefs")] = openRefs;
        }
        obj[QStringLiteral("outward")] = sh->isOutward();
        obj[QStringLiteral("hollowCavity")] = sh->isHollowCavity();
        return true;
    }
    if (const auto* sp = dynamic_cast<const SplitBodyFeature*>(&feat)) {
        obj[QStringLiteral("targetBodyFeatureId")] = sp->targetBody() ? sp->targetBody()->id() : -1;
        obj[QStringLiteral("splitPlane")] = planeToJson(sp->splitPlane());
        obj[QStringLiteral("clampGapMm")] = sp->clampGapMm();
        return true;
    }
    if (const auto* pat = dynamic_cast<const Pattern3DFeature*>(&feat)) {
        obj[QStringLiteral("targetBodyFeatureId")] = pat->targetBody() ? pat->targetBody()->id() : -1;
        obj[QStringLiteral("mode")] = patternModeToString(pat->mode());
        obj[QStringLiteral("mirrorPlane")] = planeToJson(pat->mirrorPlane());
        const auto ld = pat->linearDirection();
        obj[QStringLiteral("linearDirection")] = vec3ToJson(ld.x(), ld.y(), ld.z());
        obj[QStringLiteral("linearSpacingMm")] = pat->linearSpacingMm();
        obj[QStringLiteral("count")] = pat->count();
        const auto ao = pat->axisOrigin();
        const auto ad = pat->axisDirection();
        obj[QStringLiteral("axisOrigin")] = vec3ToJson(ao.x(), ao.y(), ao.z());
        obj[QStringLiteral("axisDirection")] = vec3ToJson(ad.x(), ad.y(), ad.z());
        obj[QStringLiteral("totalAngleDeg")] = pat->totalAngleDeg();
        obj[QStringLiteral("equalSpacing")] = pat->isEqualSpacing();
        obj[QStringLiteral("fuseWithParent")] = pat->fuseWithParent();
        serializePattern3DExtFields(*pat, obj);
        return true;
    }
    if (const auto* imp = dynamic_cast<const ImportedBodyFeature*>(&feat)) {
        const QString stepPath = imp->sourceStepPath();
        if (!stepPath.trimmed().isEmpty()) {
            obj[QStringLiteral("sourceStepPath")] = stepPath;
        } else {
            const TopoDS_Shape& shape = !imp->importedShape().IsNull() ? imp->importedShape() : imp->shape();
            QString b64;
            if (encodeInlineBrepSolid(shape, b64)) {
                obj[QStringLiteral("inlineBrepZ")] = b64;
            }
        }
        return true;
    }
    if (const auto* xf = dynamic_cast<const TransformBodyFeature*>(&feat)) {
        obj[QStringLiteral("targetBodyFeatureId")] = xf->targetBody() ? xf->targetBody()->id() : -1;
        const auto tr = xf->translationMm();
        const auto rot = xf->rotationEulerDeg();
        const auto piv = xf->pivotPoint();
        obj[QStringLiteral("translationMm")] = vec3ToJson(tr.x(), tr.y(), tr.z());
        obj[QStringLiteral("rotationEulerDeg")] = vec3ToJson(rot.x(), rot.y(), rot.z());
        obj[QStringLiteral("useCustomPivot")] = xf->useCustomPivot();
        obj[QStringLiteral("pivotPoint")] = vec3ToJson(piv.x(), piv.y(), piv.z());
        obj[QStringLiteral("alignEnabled")] = xf->isAlignEnabled();
        obj[QStringLiteral("fromPlane")] = planeToJson(xf->fromPlane());
        obj[QStringLiteral("toPlane")] = planeToJson(xf->toPlane());
        serializeTransformBodyExtFields(*xf, obj);
        return true;
    }
    return false;
}

bool deserializeModifyFeature(
    const QString& ftype, int fid, const QJsonObject& fo, PartDocument& /*doc*/,
    std::unique_ptr<IFeature>& outFeat, int& outPendingTargetId, QString* errorOut)
{
    outPendingTargetId = -1;

    if (ftype == QLatin1String("OffsetFaceFeature")) {
        int targetId = -1;
        int faceIdx = 0;
        double offsetMm = 5.0;
        const bool hasRefJson = fo.contains(QStringLiteral("faceRef"));
        if (!readTargetBodyId(fo, fid, "OffsetFaceFeature", targetId, errorOut) ||
            !readStrictInt(fo, QStringLiteral("faceIndex"), faceIdx, !hasRefJson, 0, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("offsetMm"), offsetMm, true, 5.0, errorOut)) {
            return false;
        }
        if ((!hasRefJson && faceIdx < 0) || std::abs(offsetMm) <= 1e-6) {
            setErr(errorOut, QStringLiteral("Invalid faceIndex or offsetMm on OffsetFaceFeature %1.").arg(fid));
            return false;
        }
        TopoRef faceRef;
        if (hasRefJson) {
            if (!fo.value(QStringLiteral("faceRef")).isObject() ||
                !jsonToTopoRef(fo.value(QStringLiteral("faceRef")).toObject(), faceRef, errorOut)) {
                setErr(errorOut, QStringLiteral("Invalid faceRef on OffsetFaceFeature %1.").arg(fid));
                return false;
            }
            if (!faceRef.isValidRef() && faceIdx < 0) {
                setErr(errorOut, QStringLiteral("OffsetFaceFeature %1 has neither valid faceRef nor faceIndex.").arg(fid));
                return false;
            }
        }
        auto feat = std::make_unique<OffsetFaceFeature>(fid);
        feat->setFaceIndex(faceIdx);
        if (hasRefJson && faceRef.isValidRef()) {
            feat->setFaceRef(faceRef);
        }
        if (fo.contains(QStringLiteral("extraFaceRefs"))) {
            if (!fo.value(QStringLiteral("extraFaceRefs")).isArray()) {
                setErr(errorOut, QStringLiteral("extraFaceRefs must be an array on OffsetFaceFeature %1.").arg(fid));
                return false;
            }
            std::vector<TopoRef> extras;
            for (const QJsonValue& rv : fo.value(QStringLiteral("extraFaceRefs")).toArray()) {
                TopoRef r;
                if (!rv.isObject() || !jsonToTopoRef(rv.toObject(), r, errorOut)) {
                    setErr(errorOut, QStringLiteral("Invalid TopoRef in extraFaceRefs on OffsetFaceFeature %1.").arg(fid));
                    return false;
                }
                if (r.isValidRef()) extras.push_back(r);
            }
            if (!extras.empty()) feat->setExtraFaceRefs(extras);
        }
        feat->setOffsetMm(offsetMm);
        outPendingTargetId = targetId;
        outFeat = std::move(feat);
        return true;
    }

    if (ftype == QLatin1String("ShellFeature")) {
        int targetId = -1;
        double wallThick = 3.0;
        if (!readTargetBodyId(fo, fid, "ShellFeature", targetId, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("wallThicknessMm"), wallThick, true, 3.0, errorOut)) {
            return false;
        }
        if (wallThick <= 1e-4) {
            setErr(errorOut, QStringLiteral("Invalid wallThicknessMm on ShellFeature %1.").arg(fid));
            return false;
        }
        std::vector<int> openIndices;
        const QString idxKey = fo.contains(QStringLiteral("openFaceIndices"))
            ? QStringLiteral("openFaceIndices")
            : (fo.contains(QStringLiteral("faceIndices")) ? QStringLiteral("faceIndices") : QString());
        if (!idxKey.isEmpty()) {
            if (!fo.value(idxKey).isArray()) {
                setErr(errorOut, QStringLiteral("%1 must be an array on ShellFeature %2.").arg(idxKey).arg(fid));
                return false;
            }
            for (const QJsonValue& v : fo.value(idxKey).toArray()) {
                int idx = -1;
                if (!readStrictNonNegativeArrayInt(v, idx)) {
                    setErr(errorOut, QStringLiteral("Invalid openFaceIndex on ShellFeature %1.").arg(fid));
                    return false;
                }
                openIndices.push_back(idx);
            }
        }
        std::vector<TopoRef> openRefs;
        if (fo.contains(QStringLiteral("openFaceRefs"))) {
            if (!fo.value(QStringLiteral("openFaceRefs")).isArray()) {
                setErr(errorOut, QStringLiteral("openFaceRefs must be an array on ShellFeature %1.").arg(fid));
                return false;
            }
            for (const QJsonValue& rv : fo.value(QStringLiteral("openFaceRefs")).toArray()) {
                TopoRef r;
                if (!rv.isObject() || !jsonToTopoRef(rv.toObject(), r, errorOut)) {
                    setErr(errorOut, QStringLiteral("Invalid TopoRef in openFaceRefs on ShellFeature %1.").arg(fid));
                    return false;
                }
                if (r.isValidRef()) openRefs.push_back(r);
            }
        }
        auto feat = std::make_unique<ShellFeature>(fid);
        feat->setWallThicknessMm(wallThick);
        if (fo.value(QStringLiteral("hollowCavity")).toBool(false)) {
            feat->setHollowCavity(true);
        } else {
            feat->setOpenFaceIndices(openIndices);
            if (!openRefs.empty()) {
                feat->setOpenFaceRefs(openRefs);
            }
        }
        feat->setOutward(fo.value(QStringLiteral("outward")).toBool(false));
        outPendingTargetId = targetId;
        outFeat = std::move(feat);
        return true;
    }

    if (ftype == QLatin1String("SplitBodyFeature")) {
        int targetId = -1;
        double clampGap = 0.0;
        Geometry::Plane splitPlane;
        if (!readTargetBodyId(fo, fid, "SplitBodyFeature", targetId, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("clampGapMm"), clampGap, false, 0.0, errorOut)) {
            return false;
        }
        if (clampGap < 0.0 ||
            !fo.value(QStringLiteral("splitPlane")).isObject() ||
            !jsonToPlane(fo.value(QStringLiteral("splitPlane")).toObject(), splitPlane)) {
            setErr(errorOut, QStringLiteral("Invalid splitPlane or clampGapMm on SplitBodyFeature %1.").arg(fid));
            return false;
        }
        auto feat = std::make_unique<SplitBodyFeature>(fid);
        feat->setSplitPlane(splitPlane);
        feat->setClampGapMm(clampGap);
        outPendingTargetId = targetId;
        outFeat = std::move(feat);
        return true;
    }

    if (ftype == QLatin1String("Pattern3DFeature")) {
        int targetId = -1;
        int count = 2;
        double spacing = 25.0;
        double totalAngle = 360.0;
        if (!readTargetBodyId(fo, fid, "Pattern3DFeature", targetId, errorOut) ||
            !readStrictInt(fo, QStringLiteral("count"), count, false, 2, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("linearSpacingMm"), spacing, false, 25.0, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("totalAngleDeg"), totalAngle, false, 360.0, errorOut)) {
            return false;
        }
        Pattern3DMode mode = Pattern3DMode::Linear;
        if (fo.contains(QStringLiteral("mode")) &&
            !parsePatternMode(fo.value(QStringLiteral("mode")).toString(), mode)) {
            setErr(errorOut, QStringLiteral("Invalid Pattern3D mode on feature %1.").arg(fid));
            return false;
        }
        if ((mode != Pattern3DMode::Mirror && count < 2) || count > kMaxPatternCount) {
            setErr(errorOut, QStringLiteral("Pattern3D count must be between 2 and %1 on feature %2.")
                .arg(kMaxPatternCount).arg(fid));
            return false;
        }

        Geometry::Plane mirrorPlane = Geometry::Plane::YZ();
        if (fo.contains(QStringLiteral("mirrorPlane"))) {
            if (!fo.value(QStringLiteral("mirrorPlane")).isObject() ||
                !jsonToPlane(fo.value(QStringLiteral("mirrorPlane")).toObject(), mirrorPlane)) {
                setErr(errorOut, QStringLiteral("Invalid mirrorPlane on Pattern3DFeature %1.").arg(fid));
                return false;
            }
        }
        double ldx = 1.0, ldy = 0.0, ldz = 0.0;
        if (fo.contains(QStringLiteral("linearDirection")) &&
            !jsonToVec3(fo.value(QStringLiteral("linearDirection")), ldx, ldy, ldz)) {
            setErr(errorOut, QStringLiteral("Invalid linearDirection on Pattern3DFeature %1.").arg(fid));
            return false;
        }
        double aox = 0.0, aoy = 0.0, aoz = 0.0;
        double adx = 0.0, ady = 0.0, adz = 1.0;
        if (fo.contains(QStringLiteral("axisOrigin")) &&
            !jsonToVec3(fo.value(QStringLiteral("axisOrigin")), aox, aoy, aoz)) {
            setErr(errorOut, QStringLiteral("Invalid axisOrigin on Pattern3DFeature %1.").arg(fid));
            return false;
        }
        if (fo.contains(QStringLiteral("axisDirection")) &&
            !jsonToVec3(fo.value(QStringLiteral("axisDirection")), adx, ady, adz)) {
            setErr(errorOut, QStringLiteral("Invalid axisDirection on Pattern3DFeature %1.").arg(fid));
            return false;
        }

        auto feat = std::make_unique<Pattern3DFeature>(fid);
        feat->setMode(mode);
        feat->setMirrorPlane(mirrorPlane);
        feat->setLinearDirection(Geometry::Vector3(ldx, ldy, ldz));
        feat->setLinearSpacingMm(spacing);
        feat->setCount(count);
        feat->setAxisOrigin(Geometry::Point3(aox, aoy, aoz));
        feat->setAxisDirection(Geometry::Vector3(adx, ady, adz));
        feat->setTotalAngleDeg(totalAngle);
        feat->setEqualSpacing(fo.value(QStringLiteral("equalSpacing")).toBool(true));
        feat->setFuseWithParent(fo.value(QStringLiteral("fuseWithParent")).toBool(false));
        std::vector<int> unusedSeeds;
        if (!deserializePattern3DExtFields(fo, *feat, unusedSeeds, errorOut)) return false;
        outPendingTargetId = targetId;
        outFeat = std::move(feat);
        return true;
    }

    if (ftype == QLatin1String("ImportedBodyFeature")) {
        auto feat = std::make_unique<ImportedBodyFeature>(fid);
        const QString stepPath = fo.value(QStringLiteral("sourceStepPath")).toString();
        feat->setSourceStepPath(stepPath);
        if (stepPath.trimmed().isEmpty() && fo.contains(QStringLiteral("inlineBrepZ"))) {
            TopoDS_Shape shape;
            if (!decodeInlineBrepSolid(
                    fo.value(QStringLiteral("inlineBrepZ")),
                    QStringLiteral("ImportedBodyFeature %1").arg(fid), shape, errorOut)) {
                return false;
            }
            feat->setImportedShape(shape);
        }
        outFeat = std::move(feat);
        return true;
    }

    if (ftype == QLatin1String("TransformBodyFeature")) {
        int targetId = -1;
        if (!readTargetBodyId(fo, fid, "TransformBodyFeature", targetId, errorOut)) return false;

        double tx = 0.0, ty = 0.0, tz = 0.0;
        double rx = 0.0, ry = 0.0, rz = 0.0;
        double px = 0.0, py = 0.0, pz = 0.0;
        if (fo.contains(QStringLiteral("translationMm")) &&
            !jsonToVec3(fo.value(QStringLiteral("translationMm")), tx, ty, tz)) {
            setErr(errorOut, QStringLiteral("Invalid translationMm on TransformBodyFeature %1.").arg(fid));
            return false;
        }
        if (fo.contains(QStringLiteral("rotationEulerDeg")) &&
            !jsonToVec3(fo.value(QStringLiteral("rotationEulerDeg")), rx, ry, rz)) {
            setErr(errorOut, QStringLiteral("Invalid rotationEulerDeg on TransformBodyFeature %1.").arg(fid));
            return false;
        }
        if (fo.contains(QStringLiteral("pivotPoint")) &&
            !jsonToVec3(fo.value(QStringLiteral("pivotPoint")), px, py, pz)) {
            setErr(errorOut, QStringLiteral("Invalid pivotPoint on TransformBodyFeature %1.").arg(fid));
            return false;
        }

        Geometry::Plane fromPln = Geometry::Plane::XY();
        Geometry::Plane toPln = Geometry::Plane::XY();
        const bool alignEnabled = fo.value(QStringLiteral("alignEnabled")).toBool(false);
        if (fo.contains(QStringLiteral("fromPlane"))) {
            if (!fo.value(QStringLiteral("fromPlane")).isObject() ||
                !jsonToPlane(fo.value(QStringLiteral("fromPlane")).toObject(), fromPln)) {
                setErr(errorOut, QStringLiteral("Invalid fromPlane on TransformBodyFeature %1.").arg(fid));
                return false;
            }
        }
        if (fo.contains(QStringLiteral("toPlane"))) {
            if (!fo.value(QStringLiteral("toPlane")).isObject() ||
                !jsonToPlane(fo.value(QStringLiteral("toPlane")).toObject(), toPln)) {
                setErr(errorOut, QStringLiteral("Invalid toPlane on TransformBodyFeature %1.").arg(fid));
                return false;
            }
        }

        auto feat = std::make_unique<TransformBodyFeature>(fid);
        feat->setTranslationMm(Geometry::Vector3(tx, ty, tz));
        feat->setRotationEulerDeg(Geometry::Vector3(rx, ry, rz));
        feat->setUseCustomPivot(fo.value(QStringLiteral("useCustomPivot")).toBool(false));
        feat->setPivotPoint(Geometry::Point3(px, py, pz));
        feat->setAlignEnabled(alignEnabled);
        feat->setAlignPlanes(fromPln, toPln);
        if (!deserializeTransformBodyExtFields(fo, *feat, errorOut)) return false;
        outPendingTargetId = targetId;
        outFeat = std::move(feat);
        return true;
    }

    setErr(errorOut, QStringLiteral("Unknown feature type '%1'.").arg(ftype));
    return false;
}

bool linkModifyFeatureTarget(IFeature* feat, IFeature* target)
{
    if (auto* off = dynamic_cast<OffsetFaceFeature*>(feat)) {
        off->setTargetBody(target);
        return true;
    }
    if (auto* sh = dynamic_cast<ShellFeature*>(feat)) {
        sh->setTargetBody(target);
        return true;
    }
    if (auto* sp = dynamic_cast<SplitBodyFeature*>(feat)) {
        sp->setTargetBody(target);
        return true;
    }
    if (auto* pat = dynamic_cast<Pattern3DFeature*>(feat)) {
        pat->setTargetBody(target);
        return true;
    }
    if (auto* xf = dynamic_cast<TransformBodyFeature*>(feat)) {
        xf->setTargetBody(target);
        return true;
    }
    return false;
}

} // namespace TubeCAD::Model::detail
