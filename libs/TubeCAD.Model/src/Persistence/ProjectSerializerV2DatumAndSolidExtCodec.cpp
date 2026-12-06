// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2DatumAndSolidExtCodec.cpp
// Layer 2 backward-compatible extended JSON serialization for Stage B-2 features (.tcproj v2/v3).
#include "ProjectSerializerV2Codec.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/ReferenceDatumFeatures.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

namespace TubeCAD::Model::detail {

namespace {

QString cutEndCondToString(CutEndCondition c)
{
    switch (c) {
    case CutEndCondition::ThroughAll:     return QStringLiteral("ThroughAll");
    case CutEndCondition::ThroughAllBoth: return QStringLiteral("ThroughAllBoth");
    case CutEndCondition::Blind:
    default:                              return QStringLiteral("Blind");
    }
}

bool parseCutEndCond(const QString& text, CutEndCondition& out)
{
    if (text == QLatin1String("Blind")) { out = CutEndCondition::Blind; return true; }
    if (text == QLatin1String("ThroughAll")) { out = CutEndCondition::ThroughAll; return true; }
    if (text == QLatin1String("ThroughAllBoth")) { out = CutEndCondition::ThroughAllBoth; return true; }
    return false;
}

QString cutDirModeToString(ExtrudeDirection dir)
{
    switch (dir) {
    case ExtrudeDirection::Symmetric: return QStringLiteral("Symmetric");
    case ExtrudeDirection::TwoSides:  return QStringLiteral("TwoSides");
    case ExtrudeDirection::Normal:
    default:                          return QStringLiteral("Normal");
    }
}

bool parseCutDirMode(const QString& text, ExtrudeDirection& out)
{
    if (text == QLatin1String("Normal")) { out = ExtrudeDirection::Normal; return true; }
    if (text == QLatin1String("Symmetric")) { out = ExtrudeDirection::Symmetric; return true; }
    if (text == QLatin1String("TwoSides")) { out = ExtrudeDirection::TwoSides; return true; }
    return false;
}

} // namespace

void serializeCutExtrudeExtFields(const CutExtrudeFeature& cut, QJsonObject& obj)
{
    obj[QStringLiteral("endCondition")] = cutEndCondToString(cut.endCondition());
    obj[QStringLiteral("directionMode")] = cutDirModeToString(cut.directionMode());
    if (std::abs(cut.depth2()) > 1e-9) {
        obj[QStringLiteral("depth2")] = cut.depth2();
    }
    if (std::abs(cut.fromOffset()) > 1e-9) {
        obj[QStringLiteral("fromOffsetMm")] = cut.fromOffset();
    }
    if (!cut.selectedProfileIndices().empty()) {
        obj[QStringLiteral("selectedProfileIndices")] = intVectorToJson(cut.selectedProfileIndices());
    }
    if (cut.isFlipSideToCut()) {
        obj[QStringLiteral("flipSideToCut")] = true;
    }
}

bool deserializeCutExtrudeExtFields(
    const QJsonObject& fo, CutExtrudeFeature& cut, QString* errorOut)
{
    // Decision D1: legacy v2 files with "throughAll": true and NO "endCondition" map to ThroughAllBoth.
    if (fo.contains(QStringLiteral("endCondition"))) {
        CutEndCondition cond = CutEndCondition::Blind;
        if (!parseCutEndCond(fo.value(QStringLiteral("endCondition")).toString(), cond)) {
            if (errorOut) *errorOut = QStringLiteral("Invalid CutExtrude endCondition.");
            return false;
        }
        cut.setEndCondition(cond);
    } else {
        cut.setThroughAll(fo.value(QStringLiteral("throughAll")).toBool(false));
    }

    if (fo.contains(QStringLiteral("directionMode"))) {
        ExtrudeDirection dir = ExtrudeDirection::Normal;
        if (!parseCutDirMode(fo.value(QStringLiteral("directionMode")).toString(), dir)) {
            if (errorOut) *errorOut = QStringLiteral("Invalid CutExtrude directionMode.");
            return false;
        }
        cut.setDirectionMode(dir);
    }

    double depth2 = 0.0, fromOffset = 0.0;
    if (!readFiniteDouble(fo, QStringLiteral("depth2"), depth2, false, 0.0, errorOut) ||
        !readFiniteDouble(fo, QStringLiteral("fromOffsetMm"), fromOffset, false, 0.0, errorOut)) {
        return false;
    }
    cut.setDepth2(depth2);
    cut.setFromOffset(fromOffset);

    if (fo.contains(QStringLiteral("selectedProfileIndices"))) {
        std::vector<int> selIdx;
        if (!jsonToNonNegIntVector(fo.value(QStringLiteral("selectedProfileIndices")), selIdx, errorOut)) {
            return false;
        }
        cut.setSelectedProfileIndices(selIdx);
    }
    cut.setFlipSideToCut(fo.value(QStringLiteral("flipSideToCut")).toBool(false));
    return true;
}

void serializeHoleWizardExtFields(const HoleWizardFeature& hole, QJsonObject& obj)
{
    obj[QStringLiteral("clearanceFit")] = HoleWizardHostOps::clearanceFitToString(hole.clearanceFit());
    obj[QStringLiteral("positionMode")] = HoleWizardHostOps::positionModeToString(hole.positionMode());
    if (hole.hostSupport().valid) {
        const auto& hs = hole.hostSupport();
        QJsonObject hObj;
        hObj[QStringLiteral("hostFaceRef")] = topoRefToJson(hs.hostFaceRef);
        hObj[QStringLiteral("refNormalWorld")] = vec3ToJson(hs.refNormalWorld[0], hs.refNormalWorld[1], hs.refNormalWorld[2]);
        hObj[QStringLiteral("refUAxisWorld")] = vec3ToJson(hs.refUAxisWorld[0], hs.refUAxisWorld[1], hs.refUAxisWorld[2]);
        obj[QStringLiteral("hostSupport")] = hObj;
    }
    if (!hole.localUVPositions().empty()) {
        QJsonArray uvArr;
        for (const auto& uv : hole.localUVPositions()) {
            uvArr.append(QJsonArray{uv.x(), uv.y()});
        }
        obj[QStringLiteral("localUVPositions")] = uvArr;
    }
    if (hole.twoEdgeOffset().has_value()) {
        const auto& c = *hole.twoEdgeOffset();
        QJsonObject eObj;
        eObj[QStringLiteral("edge1Ref")] = topoRefToJson(c.edge1Ref);
        eObj[QStringLiteral("edge2Ref")] = topoRefToJson(c.edge2Ref);
        eObj[QStringLiteral("dist1Mm")] = c.dist1Mm;
        eObj[QStringLiteral("dist2Mm")] = c.dist2Mm;
        eObj[QStringLiteral("sign1")] = c.sign1;
        eObj[QStringLiteral("sign2")] = c.sign2;
        obj[QStringLiteral("twoEdgeOffset")] = eObj;
    }
    if (hole.positionSketch()) {
        obj[QStringLiteral("positionSketchId")] = hole.positionSketch()->id();
    }
}

bool deserializeHoleWizardExtFields(
    const QJsonObject& fo, PartDocument& doc, HoleWizardFeature& hole, QString* errorOut)
{
    if (fo.contains(QStringLiteral("clearanceFit"))) {
        HoleClearanceFit fit = HoleClearanceFit::Normal;
        if (!HoleWizardHostOps::parseClearanceFit(fo.value(QStringLiteral("clearanceFit")).toString(), fit)) {
            if (errorOut) *errorOut = QStringLiteral("Invalid HoleWizard clearanceFit.");
            return false;
        }
        hole.setClearanceFit(fit);
    }
    if (fo.contains(QStringLiteral("positionMode"))) {
        HolePositionMode pm = HolePositionMode::LegacyWorldPoints;
        if (!HoleWizardHostOps::parsePositionMode(fo.value(QStringLiteral("positionMode")).toString(), pm)) {
            if (errorOut) *errorOut = QStringLiteral("Invalid HoleWizard positionMode.");
            return false;
        }
        hole.setPositionMode(pm);
    }
    if (fo.contains(QStringLiteral("hostSupport")) && fo.value(QStringLiteral("hostSupport")).isObject()) {
        const QJsonObject hObj = fo.value(QStringLiteral("hostSupport")).toObject();
        HoleHostSupport hs;
        if (!jsonToTopoRef(hObj.value(QStringLiteral("hostFaceRef")).toObject(), hs.hostFaceRef, errorOut)) {
            return false;
        }
        double nx = 0, ny = 0, nz = 1, ux = 1, uy = 0, uz = 0;
        if (jsonToVec3(hObj.value(QStringLiteral("refNormalWorld")), nx, ny, nz)) {
            hs.refNormalWorld = {nx, ny, nz};
        }
        if (jsonToVec3(hObj.value(QStringLiteral("refUAxisWorld")), ux, uy, uz)) {
            hs.refUAxisWorld = {ux, uy, uz};
        }
        hs.valid = hs.hostFaceRef.isValidRef();
        hole.setHostSupport(hs);
    }
    if (fo.contains(QStringLiteral("localUVPositions")) && fo.value(QStringLiteral("localUVPositions")).isArray()) {
        std::vector<Eigen::Vector2d> uvs;
        for (const QJsonValue& v : fo.value(QStringLiteral("localUVPositions")).toArray()) {
            const QJsonArray pair = v.toArray();
            if (pair.size() == 2 && pair[0].isDouble() && pair[1].isDouble()) {
                uvs.emplace_back(pair[0].toDouble(), pair[1].toDouble());
            }
        }
        hole.setLocalUVPositions(uvs);
    }
    if (fo.contains(QStringLiteral("twoEdgeOffset")) && fo.value(QStringLiteral("twoEdgeOffset")).isObject()) {
        const QJsonObject eObj = fo.value(QStringLiteral("twoEdgeOffset")).toObject();
        HoleEdgeOffsetConstraint c;
        if (!jsonToTopoRef(eObj.value(QStringLiteral("edge1Ref")).toObject(), c.edge1Ref, errorOut) ||
            !jsonToTopoRef(eObj.value(QStringLiteral("edge2Ref")).toObject(), c.edge2Ref, errorOut) ||
            !readFiniteDouble(eObj, QStringLiteral("dist1Mm"), c.dist1Mm, false, 15.0, errorOut) ||
            !readFiniteDouble(eObj, QStringLiteral("dist2Mm"), c.dist2Mm, false, 15.0, errorOut)) {
            return false;
        }
        c.sign1 = eObj.value(QStringLiteral("sign1")).toInt(1);
        c.sign2 = eObj.value(QStringLiteral("sign2")).toInt(1);
        hole.setTwoEdgeOffset(c);
    }
    if (fo.contains(QStringLiteral("positionSketchId"))) {
        const int skId = fo.value(QStringLiteral("positionSketchId")).toInt(-1);
        if (skId > 0) {
            if (auto* sk = doc.sketch(skId)) hole.setPositionSketch(sk);
        }
    }
    return true;
}

namespace {
QJsonArray datumRefsToJson(const std::vector<DatumRefInput>& refs)
{
    QJsonArray arr;
    for (const auto& r : refs) {
        QJsonObject o;
        o[QStringLiteral("kind")] = static_cast<int>(r.kind);
        o[QStringLiteral("sourceFeatureId")] = r.sourceFeatureId;
        o[QStringLiteral("referencePlaneId")] = r.referencePlaneId;
        if (r.topoRef.isValidRef()) o[QStringLiteral("topoRef")] = topoRefToJson(r.topoRef);
        o[QStringLiteral("plane")] = planeToJson(r.plane);
        o[QStringLiteral("point1")] = vec3ToJson(r.point1.x(), r.point1.y(), r.point1.z());
        o[QStringLiteral("point2")] = vec3ToJson(r.point2.x(), r.point2.y(), r.point2.z());
        o[QStringLiteral("axisDir")] = vec3ToJson(r.axisDir.x(), r.axisDir.y(), r.axisDir.z());
        o[QStringLiteral("radiusMm")] = r.radiusMm;
        o[QStringLiteral("label")] = r.label;
        arr.append(o);
    }
    return arr;
}

bool jsonToDatumRefs(const QJsonValue& val, std::vector<DatumRefInput>& out, QString* errorOut)
{
    out.clear();
    if (!val.isArray()) return true;
    for (const QJsonValue& rv : val.toArray()) {
        const QJsonObject o = rv.toObject();
        DatumRefInput r;
        r.kind = static_cast<DatumRefKind>(o.value(QStringLiteral("kind")).toInt(0));
        r.sourceFeatureId = o.value(QStringLiteral("sourceFeatureId")).toInt(-1);
        r.referencePlaneId = o.value(QStringLiteral("referencePlaneId")).toInt(0);
        if (o.contains(QStringLiteral("topoRef")) && o.value(QStringLiteral("topoRef")).isObject()) {
            if (!jsonToTopoRef(o.value(QStringLiteral("topoRef")).toObject(), r.topoRef, errorOut)) return false;
        }
        if (o.contains(QStringLiteral("plane")) && o.value(QStringLiteral("plane")).isObject()) {
            jsonToPlane(o.value(QStringLiteral("plane")).toObject(), r.plane);
        }
        double x = 0, y = 0, z = 0;
        if (jsonToVec3(o.value(QStringLiteral("point1")), x, y, z)) r.point1 = {x, y, z};
        if (jsonToVec3(o.value(QStringLiteral("point2")), x, y, z)) r.point2 = {x, y, z};
        if (jsonToVec3(o.value(QStringLiteral("axisDir")), x, y, z)) r.axisDir = {x, y, z};
        r.radiusMm = o.value(QStringLiteral("radiusMm")).toDouble(0.0);
        r.label = o.value(QStringLiteral("label")).toString();
        out.push_back(std::move(r));
    }
    return true;
}
} // namespace

bool serializeDatumFeature(const IFeature& feature, QJsonObject& obj)
{
    if (const auto* rp = dynamic_cast<const ReferencePlaneFeature*>(&feature)) {
        obj[QStringLiteral("linkedPlaneId")] = rp->linkedPlaneId();
        obj[QStringLiteral("mode")] = static_cast<int>(rp->mode());
        obj[QStringLiteral("offsetMm")] = rp->offsetMm();
        obj[QStringLiteral("angleDeg")] = rp->angleDeg();
        obj[QStringLiteral("flipNormal")] = rp->flipNormal();
        obj[QStringLiteral("tangentPerpendicular")] = rp->tangentPerpendicular();
        obj[QStringLiteral("refs")] = datumRefsToJson(rp->references());
        return true;
    }
    if (const auto* ra = dynamic_cast<const ReferenceAxisFeature*>(&feature)) {
        obj[QStringLiteral("mode")] = static_cast<int>(ra->mode());
        obj[QStringLiteral("refs")] = datumRefsToJson(ra->references());
        return true;
    }
    if (const auto* rpt = dynamic_cast<const ReferencePointFeature*>(&feature)) {
        obj[QStringLiteral("mode")] = static_cast<int>(rpt->mode());
        obj[QStringLiteral("alongPercent")] = rpt->alongPercent();
        const auto m = rpt->manualXYZ();
        obj[QStringLiteral("manualXYZ")] = vec3ToJson(m.x(), m.y(), m.z());
        obj[QStringLiteral("refs")] = datumRefsToJson(rpt->references());
        return true;
    }
    return false;
}

bool deserializeDatumFeature(
    const QString& ftype, int fid, const QJsonObject& fo, PartDocument& doc,
    std::unique_ptr<IFeature>& outFeat, QString* errorOut)
{
    std::vector<DatumRefInput> refs;
    if (!jsonToDatumRefs(fo.value(QStringLiteral("refs")), refs, errorOut)) return false;

    if (ftype == QLatin1String("ReferencePlaneFeature")) {
        auto rp = std::make_unique<ReferencePlaneFeature>(fid);
        rp->setOwnerDocument(&doc);
        rp->setLinkedPlaneId(fo.value(QStringLiteral("linkedPlaneId")).toInt(0));
        rp->setMode(static_cast<RefPlaneMode>(fo.value(QStringLiteral("mode")).toInt(1)));
        double off = 0.0, ang = 0.0;
        if (!readFiniteDouble(fo, QStringLiteral("offsetMm"), off, false, 0.0, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("angleDeg"), ang, false, 0.0, errorOut)) return false;
        rp->setOffsetMm(off);
        rp->setAngleDeg(ang);
        rp->setFlipNormal(fo.value(QStringLiteral("flipNormal")).toBool(false));
        rp->setTangentPerpendicular(fo.value(QStringLiteral("tangentPerpendicular")).toBool(false));
        rp->setReferences(refs);
        outFeat = std::move(rp);
        return true;
    }
    if (ftype == QLatin1String("ReferenceAxisFeature")) {
        auto ra = std::make_unique<ReferenceAxisFeature>(fid);
        ra->setOwnerDocument(&doc);
        ra->setMode(static_cast<RefAxisMode>(fo.value(QStringLiteral("mode")).toInt(0)));
        ra->setReferences(refs);
        outFeat = std::move(ra);
        return true;
    }
    if (ftype == QLatin1String("ReferencePointFeature")) {
        auto rpt = std::make_unique<ReferencePointFeature>(fid);
        rpt->setOwnerDocument(&doc);
        rpt->setMode(static_cast<RefPointMode>(fo.value(QStringLiteral("mode")).toInt(0)));
        double pct = 0.5;
        if (!readFiniteDouble(fo, QStringLiteral("alongPercent"), pct, false, 0.5, errorOut)) return false;
        rpt->setAlongPercent(pct);
        double x = 0, y = 0, z = 0;
        if (jsonToVec3(fo.value(QStringLiteral("manualXYZ")), x, y, z)) rpt->setManualXYZ({x, y, z});
        rpt->setReferences(refs);
        outFeat = std::move(rpt);
        return true;
    }
    return false;
}

namespace {
void writeThinSpec(const ThinFeatureSpec& spec, QJsonObject& obj)
{
    if (!spec.enabled) return;
    QJsonObject t;
    t[QStringLiteral("enabled")] = true;
    t[QStringLiteral("mode")] = static_cast<int>(spec.mode);
    t[QStringLiteral("thickness1Mm")] = spec.thickness1Mm;
    t[QStringLiteral("thickness2Mm")] = spec.thickness2Mm;
    t[QStringLiteral("reverseDirection")] = spec.reverseDirection;
    t[QStringLiteral("capEnds")] = spec.capEnds;
    t[QStringLiteral("capThicknessMm")] = spec.capThicknessMm;
    obj[QStringLiteral("thinFeature")] = t;
}

bool readThinSpec(const QJsonObject& fo, ThinFeatureSpec& spec, QString* errorOut)
{
    if (!fo.contains(QStringLiteral("thinFeature")) || !fo.value(QStringLiteral("thinFeature")).isObject()) {
        return true;
    }
    const QJsonObject t = fo.value(QStringLiteral("thinFeature")).toObject();
    spec.enabled = t.value(QStringLiteral("enabled")).toBool(false);
    spec.mode = static_cast<ThinDirectionMode>(std::clamp(t.value(QStringLiteral("mode")).toInt(1), 0, 2));
    if (!readFiniteDouble(t, QStringLiteral("thickness1Mm"), spec.thickness1Mm, false, 2.0, errorOut) ||
        !readFiniteDouble(t, QStringLiteral("thickness2Mm"), spec.thickness2Mm, false, 2.0, errorOut) ||
        !readFiniteDouble(t, QStringLiteral("capThicknessMm"), spec.capThicknessMm, false, 2.0, errorOut)) {
        return false;
    }
    spec.reverseDirection = t.value(QStringLiteral("reverseDirection")).toBool(false);
    spec.capEnds = t.value(QStringLiteral("capEnds")).toBool(false);
    return true;
}
} // namespace

void serializeExtrudeExtFields(const ExtrudeFeature& ext, QJsonObject& obj)
{
    if (ext.draftOutward()) obj[QStringLiteral("draftOutward")] = true;
    if (std::abs(ext.upToBodyEmbed()) > 1e-9) obj[QStringLiteral("upToBodyEmbedMm")] = ext.upToBodyEmbed();
    if (ext.enforceOuterSkinUntouched()) obj[QStringLiteral("enforceOuterSkinUntouched")] = true;
    writeThinSpec(ext.thinFeatureSpec(), obj);
}

bool deserializeExtrudeExtFields(const QJsonObject& fo, ExtrudeFeature& ext, QString* errorOut)
{
    ext.setDraftOutward(fo.value(QStringLiteral("draftOutward")).toBool(false));
    double embedMm = 0.0;
    if (!readFiniteDouble(fo, QStringLiteral("upToBodyEmbedMm"), embedMm, false, 0.0, errorOut)) return false;
    ext.setUpToBodyEmbed(embedMm);
    ext.setEnforceOuterSkinUntouched(fo.value(QStringLiteral("enforceOuterSkinUntouched")).toBool(false));
    ThinFeatureSpec thin;
    if (!readThinSpec(fo, thin, errorOut)) return false;
    if (thin.enabled) ext.setThinFeatureSpec(thin);
    return true;
}

void serializeRevolveExtFields(const RevolveFeature& rev, QJsonObject& obj)
{
    if (std::abs(rev.angle2()) > 1e-9) obj[QStringLiteral("angle2")] = rev.angle2();
    if (rev.mergeResult()) obj[QStringLiteral("mergeResult")] = true;
    if (rev.mergeTargetFeature()) obj[QStringLiteral("mergeTargetFeatureId")] = rev.mergeTargetFeature()->id();
    writeThinSpec(rev.thinFeatureSpec(), obj);
}

bool deserializeRevolveExtFields(const QJsonObject& fo, RevolveFeature& rev, int& outMergeTargetId, QString* errorOut)
{
    outMergeTargetId = -1;
    double angle2 = 0.0;
    if (!readFiniteDouble(fo, QStringLiteral("angle2"), angle2, false, 0.0, errorOut) ||
        !readStrictInt(fo, QStringLiteral("mergeTargetFeatureId"), outMergeTargetId, false, -1, errorOut)) {
        return false;
    }
    rev.setAngle2(angle2);
    rev.setMergeResult(fo.value(QStringLiteral("mergeResult")).toBool(false));
    ThinFeatureSpec thin;
    if (!readThinSpec(fo, thin, errorOut)) return false;
    if (thin.enabled) rev.setThinFeatureSpec(thin);
    return true;
}

} // namespace TubeCAD::Model::detail
