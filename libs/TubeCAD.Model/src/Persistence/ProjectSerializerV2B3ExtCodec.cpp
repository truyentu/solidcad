// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2B3ExtCodec.cpp
#include "ProjectSerializerV2B3ExtCodec.h"
#include "ProjectSerializerV2Codec.h"

#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>
#include <TubeCAD/Model/Features/TransformBodyFeature.h>

#include <QJsonArray>

namespace TubeCAD::Model::detail {

void serializeBooleanExtFields(const BooleanFeature& b, QJsonObject& obj)
{
    if (b.keepToolBodies()) {
        obj[QStringLiteral("keepToolBodies")] = true;
    }
    if (!b.extraToolShapes().empty()) {
        std::vector<int> extraIds;
        extraIds.reserve(b.extraToolShapes().size());
        for (const IFeature* tf : b.extraToolShapes()) {
            if (tf) extraIds.push_back(tf->id());
        }
        if (!extraIds.empty()) {
            obj[QStringLiteral("extraToolFeatureIds")] = intVectorToJson(extraIds);
        }
    }
    if (!b.externalToolShapes().empty()) {
        QJsonArray breps;
        for (const TopoDS_Shape& s : b.externalToolShapes()) {
            QString b64;
            if (!s.IsNull() && encodeInlineBrepSolid(s, b64)) {
                breps.append(b64);
            }
        }
        if (!breps.isEmpty()) {
            obj[QStringLiteral("externalToolBrepsZ")] = breps;
        }
        if (!b.externalTubeMemberIds().empty()) {
            obj[QStringLiteral("externalTubeMemberIds")] = intVectorToJson(b.externalTubeMemberIds());
        }
        if (!b.externalToolLabels().empty()) {
            QJsonArray lbls;
            for (const QString& l : b.externalToolLabels()) lbls.append(l);
            obj[QStringLiteral("externalToolLabels")] = lbls;
        }
    }
}

bool deserializeBooleanExtFields(const QJsonObject& fo,
                                 BooleanFeature& b,
                                 std::vector<int>& outExtraToolIds,
                                 QString* errorOut)
{
    outExtraToolIds.clear();
    if (fo.contains(QStringLiteral("keepToolBodies"))) {
        b.setKeepToolBodies(fo.value(QStringLiteral("keepToolBodies")).toBool(false));
    }
    if (fo.contains(QStringLiteral("extraToolFeatureIds"))) {
        if (!jsonToNonNegIntVector(fo.value(QStringLiteral("extraToolFeatureIds")), outExtraToolIds, errorOut)) {
            return false;
        }
    }
    if (fo.contains(QStringLiteral("externalToolBrepsZ"))) {
        const QJsonValue v = fo.value(QStringLiteral("externalToolBrepsZ"));
        if (!v.isArray()) {
            if (errorOut) *errorOut = QStringLiteral("Invalid externalToolBrepsZ array on BooleanFeature.");
            return false;
        }
        std::vector<TopoDS_Shape> extShapes;
        for (const QJsonValue& item : v.toArray()) {
            TopoDS_Shape s;
            if (!decodeInlineBrepSolid(item, QStringLiteral("BooleanFeature.externalTool"), s, errorOut)) {
                return false;
            }
            extShapes.push_back(s);
        }
        std::vector<int> tubeIds;
        if (fo.contains(QStringLiteral("externalTubeMemberIds"))) {
            if (!jsonToNonNegIntVector(fo.value(QStringLiteral("externalTubeMemberIds")), tubeIds, errorOut)) {
                return false;
            }
        }
        std::vector<QString> labels;
        if (fo.contains(QStringLiteral("externalToolLabels")) &&
            fo.value(QStringLiteral("externalToolLabels")).isArray()) {
            for (const QJsonValue& lv : fo.value(QStringLiteral("externalToolLabels")).toArray()) {
                labels.push_back(lv.toString());
            }
        }
        b.setExternalToolShapes(extShapes, tubeIds, labels);
    }
    return true;
}

void serializePattern3DExtFields(const Pattern3DFeature& pat, QJsonObject& obj)
{
    if (pat.scope() == PatternScope::Features) {
        obj[QStringLiteral("scope")] = QStringLiteral("Features");
    }
    if (!pat.seedFeatures().empty()) {
        std::vector<int> seedIds;
        for (const IFeature* s : pat.seedFeatures()) {
            if (s) seedIds.push_back(s->id());
        }
        if (!seedIds.empty()) obj[QStringLiteral("seedFeatureIds")] = intVectorToJson(seedIds);
    }
    if (pat.isDirection2Enabled()) {
        obj[QStringLiteral("dir2Enabled")] = true;
        const auto d2 = pat.linearDirection2();
        obj[QStringLiteral("linearDirection2")] = vec3ToJson(d2.x(), d2.y(), d2.z());
        obj[QStringLiteral("linearSpacing2Mm")] = pat.linearSpacing2Mm();
        obj[QStringLiteral("count2")] = pat.count2();
    }
    if (!pat.skippedIndices().empty()) {
        obj[QStringLiteral("skippedIndices")] = intVectorToJson(pat.skippedIndices());
    }
    if (pat.axisTopoRef().isValidRef()) {
        obj[QStringLiteral("axisTopoRef")] = topoRefToJson(pat.axisTopoRef());
    }
    if (pat.mirrorFaceRef().isValidRef()) {
        obj[QStringLiteral("mirrorFaceRef")] = topoRefToJson(pat.mirrorFaceRef());
    }
}

bool deserializePattern3DExtFields(const QJsonObject& fo,
                                   Pattern3DFeature& pat,
                                   std::vector<int>& outSeedFeatureIds,
                                   QString* errorOut)
{
    outSeedFeatureIds.clear();
    if (fo.contains(QStringLiteral("scope"))) {
        const QString sc = fo.value(QStringLiteral("scope")).toString();
        pat.setScope(sc.compare(QLatin1String("Features"), Qt::CaseInsensitive) == 0
            ? PatternScope::Features : PatternScope::Bodies);
    }
    if (fo.contains(QStringLiteral("seedFeatureIds"))) {
        if (!jsonToNonNegIntVector(fo.value(QStringLiteral("seedFeatureIds")), outSeedFeatureIds, errorOut)) {
            return false;
        }
    }
    if (fo.value(QStringLiteral("dir2Enabled")).toBool(false)) {
        pat.setDirection2Enabled(true);
        double dx = 0.0, dy = 1.0, dz = 0.0;
        if (fo.contains(QStringLiteral("linearDirection2")) &&
            jsonToVec3(fo.value(QStringLiteral("linearDirection2")), dx, dy, dz)) {
            pat.setLinearDirection2({dx, dy, dz});
        }
        double sp2 = 25.0;
        int c2 = 2;
        if (!readFiniteDouble(fo, QStringLiteral("linearSpacing2Mm"), sp2, false, 25.0, errorOut) ||
            !readStrictInt(fo, QStringLiteral("count2"), c2, false, 2, errorOut)) {
            return false;
        }
        pat.setLinearSpacing2Mm(sp2);
        pat.setCount2(c2);
    }
    if (fo.contains(QStringLiteral("skippedIndices"))) {
        std::vector<int> skipped;
        if (!jsonToNonNegIntVector(fo.value(QStringLiteral("skippedIndices")), skipped, errorOut)) {
            return false;
        }
        pat.setSkippedIndices(skipped);
    }
    if (fo.contains(QStringLiteral("axisTopoRef")) && fo.value(QStringLiteral("axisTopoRef")).isObject()) {
        TopoRef ref;
        if (jsonToTopoRef(fo.value(QStringLiteral("axisTopoRef")).toObject(), ref, errorOut)) {
            pat.setAxisTopoRef(ref);
        }
    }
    if (fo.contains(QStringLiteral("mirrorFaceRef")) && fo.value(QStringLiteral("mirrorFaceRef")).isObject()) {
        TopoRef ref;
        if (jsonToTopoRef(fo.value(QStringLiteral("mirrorFaceRef")).toObject(), ref, errorOut)) {
            pat.setMirrorFaceRef(ref);
        }
    }
    return true;
}

void serializeTransformBodyExtFields(const TransformBodyFeature& xf, QJsonObject& obj)
{
    if (xf.createCopy()) {
        obj[QStringLiteral("createCopy")] = true;
        obj[QStringLiteral("copyCount")] = xf.copyCount();
    }
    if (xf.alignFlipNormal()) {
        obj[QStringLiteral("alignFlipNormal")] = true;
    }
    if (xf.isPointToPointEnabled()) {
        obj[QStringLiteral("pointToPointEnabled")] = true;
        const auto fp = xf.fromPoint();
        const auto tp = xf.toPoint();
        obj[QStringLiteral("fromPoint")] = vec3ToJson(fp.x(), fp.y(), fp.z());
        obj[QStringLiteral("toPoint")] = vec3ToJson(tp.x(), tp.y(), tp.z());
    }
}

bool deserializeTransformBodyExtFields(const QJsonObject& fo,
                                       TransformBodyFeature& xf,
                                       QString* errorOut)
{
    if (fo.contains(QStringLiteral("createCopy"))) {
        xf.setCreateCopy(fo.value(QStringLiteral("createCopy")).toBool(false));
    }
    if (fo.contains(QStringLiteral("copyCount"))) {
        int cnt = 1;
        if (!readStrictInt(fo, QStringLiteral("copyCount"), cnt, false, 1, errorOut) || cnt < 1 || cnt > 64) {
            if (errorOut) *errorOut = QStringLiteral("Invalid copyCount on TransformBodyFeature.");
            return false;
        }
        xf.setCopyCount(cnt);
    }
    if (fo.contains(QStringLiteral("alignFlipNormal"))) {
        xf.setAlignFlipNormal(fo.value(QStringLiteral("alignFlipNormal")).toBool(false));
    }
    if (fo.value(QStringLiteral("pointToPointEnabled")).toBool(false)) {
        double fx = 0, fy = 0, fz = 0, tx = 0, ty = 0, tz = 0;
        if (!fo.contains(QStringLiteral("fromPoint")) || !fo.contains(QStringLiteral("toPoint")) ||
            !jsonToVec3(fo.value(QStringLiteral("fromPoint")), fx, fy, fz) ||
            !jsonToVec3(fo.value(QStringLiteral("toPoint")), tx, ty, tz)) {
            if (errorOut) *errorOut = QStringLiteral("Invalid fromPoint/toPoint on TransformBodyFeature.");
            return false;
        }
        xf.setPointToPointEnabled(true);
        xf.setPointToPoint({fx, fy, fz}, {tx, ty, tz});
    }
    return true;
}

} // namespace TubeCAD::Model::detail
