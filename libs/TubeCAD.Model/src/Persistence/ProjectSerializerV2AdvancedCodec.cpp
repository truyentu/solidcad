// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2AdvancedCodec.cpp
#include "ProjectSerializerV2Codec.h"

#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/RibFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <Eigen/Core>

#include <climits>
#include <cmath>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::Model::detail {

namespace {

void setErr(QString* out, const QString& msg) { if (out) *out = msg; }

constexpr std::pair<HoleType, const char*> kHoleTypeNames[] = {
    {HoleType::Simple, "Simple"},
    {HoleType::Counterbore, "Counterbore"},
    {HoleType::Countersink, "Countersink"},
    {HoleType::Tapped, "Tapped"},
};

QString holeTypeToString(HoleType type)
{
    for (const auto& entry : kHoleTypeNames) {
        if (entry.first == type) return QString::fromLatin1(entry.second);
    }
    return QStringLiteral("Simple");
}

bool parseHoleType(const QString& text, HoleType& out)
{
    for (const auto& entry : kHoleTypeNames) {
        if (text == QLatin1String(entry.second)) {
            out = entry.first;
            return true;
        }
    }
    return false;
}

Sketch* requireSketchRef(const PartDocument& doc, const QJsonObject& fo, const QString& key,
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

bool readStrictPositiveArrayInt(const QJsonValue& v, int& out)
{
    if (!v.isDouble()) return false;
    const double d = v.toDouble();
    if (!std::isfinite(d) || std::trunc(d) != d ||
        d < static_cast<double>(INT_MIN) || d > static_cast<double>(INT_MAX)) {
        return false;
    }
    const int iv = static_cast<int>(d);
    if (!isValidPositiveId(iv)) return false;
    out = iv;
    return true;
}

QJsonArray serializeEdgeRefList(const std::vector<TopoRef>& refs, const std::vector<TopoDS_Edge>& rawEdges,
                                bool allEdges, int baseId)
{
    QJsonArray arr;
    if (!refs.empty()) {
        for (const auto& r : refs) arr.append(topoRefToJson(r));
    } else if (!allEdges && !rawEdges.empty()) {
        for (const auto& e : rawEdges) {
            if (!e.IsNull()) arr.append(topoRefToJson(SolidEdgeSelector::captureEdgeRef(0, baseId, e)));
        }
    }
    return arr;
}

bool deserializeEdgeRefList(const QJsonObject& fo, std::vector<TopoRef>& outRefs, QString* errorOut)
{
    outRefs.clear();
    if (!fo.contains(QStringLiteral("edgeRefs"))) return true;
    if (!fo.value(QStringLiteral("edgeRefs")).isArray()) {
        setErr(errorOut, QStringLiteral("Field 'edgeRefs' must be a JSON array."));
        return false;
    }
    for (const QJsonValue& v : fo.value(QStringLiteral("edgeRefs")).toArray()) {
        if (!v.isObject()) { setErr(errorOut, QStringLiteral("Non-object entry in edgeRefs.")); return false; }
        TopoRef tr;
        if (!jsonToTopoRef(v.toObject(), tr, errorOut)) return false;
        outRefs.push_back(tr);
    }
    return true;
}

} // namespace

bool serializeAdvancedFeature(const IFeature& feat, QJsonObject& obj)
{
    if (const auto* fil = dynamic_cast<const FilletFeature*>(&feat)) {
        const int baseId = fil->baseFeature() ? fil->baseFeature()->id() : -1;
        obj[QStringLiteral("baseFeatureId")] = baseId;
        obj[QStringLiteral("radius")] = fil->radius();
        obj[QStringLiteral("filletAllEdges")] = fil->isFilletAllEdges();
        obj[QStringLiteral("tangentPropagation")] = fil->isTangentPropagation();
        const QJsonArray eArr = serializeEdgeRefList(fil->edgeRefs(), fil->edges(), fil->isFilletAllEdges(), baseId);
        if (!eArr.isEmpty()) obj[QStringLiteral("edgeRefs")] = eArr;
        if (fil->filletMode() == FilletMode::FullRound) {
            obj[QStringLiteral("filletMode")] = QStringLiteral("FullRound");
            QJsonArray fArr;
            for (const auto& fr : fil->fullRoundFaceRefs()) fArr.append(topoRefToJson(fr));
            obj[QStringLiteral("fullRoundFaceRefs")] = fArr;
        }
        return true;
    }
    if (const auto* ch = dynamic_cast<const ChamferFeature*>(&feat)) {
        const int baseId = ch->baseFeature() ? ch->baseFeature()->id() : -1;
        obj[QStringLiteral("baseFeatureId")] = baseId;
        obj[QStringLiteral("distance")] = ch->distance();
        obj[QStringLiteral("distance2")] = ch->distance2();
        obj[QStringLiteral("hasExplicitDistance2")] = ch->hasExplicitDistance2();
        obj[QStringLiteral("chamferAllEdges")] = ch->isChamferAllEdges();
        obj[QStringLiteral("tangentPropagation")] = ch->isTangentPropagation();
        obj[QStringLiteral("flipFaces")] = ch->isFlipFaces();
        if (ch->chamferMode() != ChamferMode::Symmetric) {
            obj[QStringLiteral("chamferMode")] = static_cast<int>(ch->chamferMode());
            obj[QStringLiteral("angleDeg")] = ch->angleDeg();
        }
        const QJsonArray eArr = serializeEdgeRefList(ch->edgeRefs(), ch->edges(), ch->isChamferAllEdges(), baseId);
        if (!eArr.isEmpty()) obj[QStringLiteral("edgeRefs")] = eArr;
        return true;
    }
    if (const auto* sw = dynamic_cast<const SweepFeature*>(&feat)) {
        obj[QStringLiteral("profileSketchId")] = sw->profileSketch() ? sw->profileSketch()->id() : -1;
        obj[QStringLiteral("pathSketchId")] = sw->pathSketch() ? sw->pathSketch()->id() : -1;
        obj[QStringLiteral("solid")] = true;
        if (sw->profileMode() == SweepProfileMode::CircularProfile) {
            obj[QStringLiteral("profileMode")] = QStringLiteral("CircularProfile");
            obj[QStringLiteral("circularDiameterMm")] = sw->circularDiameterMm();
            if (sw->thinWallThicknessMm() > 1e-6) obj[QStringLiteral("thinWallThicknessMm")] = sw->thinWallThicknessMm();
        }
        if (sw->mergeResult()) obj[QStringLiteral("mergeResult")] = true;
        if (sw->mergeTargetFeature()) obj[QStringLiteral("mergeTargetFeatureId")] = sw->mergeTargetFeature()->id();
        if (!sw->pathEdgeRefs().empty() && sw->pathSourceBody()) {
            obj[QStringLiteral("pathSourceBodyFeatureId")] = sw->pathSourceBody()->id();
            obj[QStringLiteral("pathEdgeRefs")] = serializeEdgeRefList(
                sw->pathEdgeRefs(), {}, false, sw->pathSourceBody()->id());
        }
        return true;
    }
    if (const auto* loft = dynamic_cast<const LoftFeature*>(&feat)) {
        QJsonArray sectionIds;
        for (const Sketch* sk : loft->sectionSketches()) {
            if (sk) sectionIds.append(sk->id());
        }
        obj[QStringLiteral("sectionSketchIds")] = sectionIds;
        obj[QStringLiteral("ruled")] = loft->isRuled();
        obj[QStringLiteral("solid")] = true;
        if (loft->startConstraint() == LoftEndConstraint::NormalToProfile) obj[QStringLiteral("startConstraint")] = 1;
        if (loft->endConstraint() == LoftEndConstraint::NormalToProfile) obj[QStringLiteral("endConstraint")] = 1;
        if (!loft->connectorPhaseOffsets().empty()) {
            QJsonArray ph; for (double p : loft->connectorPhaseOffsets()) ph.append(p);
            obj[QStringLiteral("connectorPhaseOffsets")] = ph;
        }
        if (!loft->guideSketches().empty()) {
            QJsonArray gIds; for (const Sketch* g : loft->guideSketches()) if (g) gIds.append(g->id());
            obj[QStringLiteral("guideSketchIds")] = gIds;
        }
        if (loft->mergeResult()) obj[QStringLiteral("mergeResult")] = true;
        if (loft->mergeTargetFeature()) obj[QStringLiteral("mergeTargetFeatureId")] = loft->mergeTargetFeature()->id();
        return true;
    }
    if (const auto* hole = dynamic_cast<const HoleWizardFeature*>(&feat)) {
        const Eigen::Vector3d entry = hole->entryPoint();
        const Eigen::Vector3d axis = hole->holeAxis();
        const auto allEntries = hole->entryPoints();
        obj[QStringLiteral("targetBodyFeatureId")] = hole->targetBody() ? hole->targetBody()->id() : -1;
        obj[QStringLiteral("boltSize")] = hole->boltSize();
        obj[QStringLiteral("holeType")] = holeTypeToString(hole->holeType());
        obj[QStringLiteral("entryPointWorld")] = vec3ToJson(entry.x(), entry.y(), entry.z());
        if (allEntries.size() > 1) {
            QJsonArray extraPts;
            for (size_t i = 1; i < allEntries.size(); ++i) {
                extraPts.append(vec3ToJson(allEntries[i].x(), allEntries[i].y(), allEntries[i].z()));
            }
            obj[QStringLiteral("extraEntryPointsWorld")] = extraPts;
        }
        obj[QStringLiteral("axisWorld")] = vec3ToJson(axis.x(), axis.y(), axis.z());
        obj[QStringLiteral("depthMm")] = hole->depth();
        obj[QStringLiteral("throughAll")] = hole->isThroughAll();
        obj[QStringLiteral("socketLengthMm")] = hole->socketLength();
        obj[QStringLiteral("customDiameterMm")] = hole->customDiameter();
        serializeHoleWizardExtFields(*hole, obj);
        return true;
    }
    if (const auto* rib = dynamic_cast<const RibFeature*>(&feat)) {
        obj[QStringLiteral("sketchId")] = rib->sketch() ? rib->sketch()->id() : -1;
        obj[QStringLiteral("targetBodyFeatureId")] = rib->targetBody() ? rib->targetBody()->id() : -1;
        obj[QStringLiteral("thicknessMm")] = rib->thicknessMm();
        obj[QStringLiteral("thicknessSide")] = static_cast<int>(rib->thicknessSide());
        obj[QStringLiteral("extrudeDir")] = static_cast<int>(rib->extrudeDir());
        obj[QStringLiteral("flipMaterialSide")] = rib->isFlipMaterialSide();
        if (std::abs(rib->draftAngleDeg()) > 1e-6) obj[QStringLiteral("draftAngleDeg")] = rib->draftAngleDeg();
        return true;
    }
    return false;
}

bool deserializeAdvancedFeature(
    const QString& ftype, int fid, const QJsonObject& fo, PartDocument& doc,
    std::unique_ptr<IFeature>& outFeat, int& outPendingTargetId, QString* errorOut)
{
    outPendingTargetId = -1;

    if (ftype == QLatin1String("FilletFeature")) {
        int baseId = -1;
        double radius = 2.0;
        std::vector<TopoRef> edgeRefs;
        if (!readStrictInt(fo, QStringLiteral("baseFeatureId"), baseId, true, -1, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("radius"), radius, false, 2.0, errorOut) ||
            !deserializeEdgeRefList(fo, edgeRefs, errorOut)) return false;
        if (!isValidPositiveId(baseId)) {
            setErr(errorOut, QStringLiteral("Invalid baseFeatureId %1 on Fillet %2.").arg(baseId).arg(fid));
            return false;
        }
        auto fil = std::make_unique<FilletFeature>(fid);
        fil->setRadius(radius);
        const bool defaultAll = edgeRefs.empty();
        fil->setFilletAllEdges(fo.contains(QStringLiteral("filletAllEdges"))
                                   ? fo.value(QStringLiteral("filletAllEdges")).toBool(defaultAll)
                                   : defaultAll);
        fil->setTangentPropagation(fo.value(QStringLiteral("tangentPropagation")).toBool(true));
        if (!edgeRefs.empty()) fil->setEdgeRefs(edgeRefs);
        if (fo.value(QStringLiteral("filletMode")).toString() == QLatin1String("FullRound")) {
            fil->setFilletMode(FilletMode::FullRound);
            std::vector<TopoRef> fRefs;
            if (fo.value(QStringLiteral("fullRoundFaceRefs")).isArray()) {
                for (const QJsonValue& fv : fo.value(QStringLiteral("fullRoundFaceRefs")).toArray()) {
                    TopoRef tr;
                    if (fv.isObject() && jsonToTopoRef(fv.toObject(), tr, errorOut)) fRefs.push_back(tr);
                }
            }
            fil->setFullRoundFaceRefs(fRefs);
            fil->setFilletAllEdges(false);
        }
        outPendingTargetId = baseId;
        outFeat = std::move(fil);
        return true;
    }

    if (ftype == QLatin1String("ChamferFeature")) {
        int baseId = -1;
        double d1 = 2.0, d2 = 2.0;
        std::vector<TopoRef> edgeRefs;
        if (!readStrictInt(fo, QStringLiteral("baseFeatureId"), baseId, true, -1, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("distance"), d1, false, 2.0, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("distance2"), d2, false, d1, errorOut) ||
            !deserializeEdgeRefList(fo, edgeRefs, errorOut)) return false;
        if (!isValidPositiveId(baseId)) {
            setErr(errorOut, QStringLiteral("Invalid baseFeatureId %1 on Chamfer %2.").arg(baseId).arg(fid));
            return false;
        }
        auto ch = std::make_unique<ChamferFeature>(fid);
        ch->setDistance(d1);
        if (fo.contains(QStringLiteral("chamferMode"))) {
            const int cm = fo.value(QStringLiteral("chamferMode")).toInt(0);
            if (cm == static_cast<int>(ChamferMode::DistanceAngle)) {
                double ang = 45.0;
                if (!readFiniteDouble(fo, QStringLiteral("angleDeg"), ang, false, 45.0, errorOut)) return false;
                ch->setAngleDeg(ang);
                ch->setChamferMode(ChamferMode::DistanceAngle);
            } else if (cm == static_cast<int>(ChamferMode::TwoDistances)) {
                ch->setDistance2(d2);
            }
        } else if (fo.value(QStringLiteral("hasExplicitDistance2")).toBool(false) || std::abs(d2 - d1) > 1e-12) {
            ch->setDistance2(d2);
        }
        const bool defaultAll = edgeRefs.empty();
        ch->setChamferAllEdges(fo.contains(QStringLiteral("chamferAllEdges"))
                                   ? fo.value(QStringLiteral("chamferAllEdges")).toBool(defaultAll)
                                   : defaultAll);
        ch->setTangentPropagation(fo.value(QStringLiteral("tangentPropagation")).toBool(true));
        ch->setFlipFaces(fo.value(QStringLiteral("flipFaces")).toBool(false));
        if (!edgeRefs.empty()) ch->setEdgeRefs(edgeRefs);
        outPendingTargetId = baseId;
        outFeat = std::move(ch);
        return true;
    }

    if (ftype == QLatin1String("SweepFeature")) {
        const bool isCirc = fo.value(QStringLiteral("profileMode")).toString() == QLatin1String("CircularProfile");
        Sketch* profile = nullptr;
        if (!isCirc) {
            profile = requireSketchRef(doc, fo, QStringLiteral("profileSketchId"), fid, errorOut);
            if (!profile) return false;
        }
        int pathSourceId = -1;
        if (fo.contains(QStringLiteral("pathSourceBodyFeatureId")) &&
            !readStrictInt(fo, QStringLiteral("pathSourceBodyFeatureId"), pathSourceId, false, -1, errorOut)) {
            return false;
        }
        const bool hasEdgePath = isValidPositiveId(pathSourceId);
        Sketch* path = nullptr;
        if (!hasEdgePath) {
            path = requireSketchRef(doc, fo, QStringLiteral("pathSketchId"), fid, errorOut);
            if (!path) return false;
            if (!isCirc && profile == path) {
                setErr(errorOut, QStringLiteral("SweepFeature %1 profile and path sketches must be distinct.").arg(fid));
                return false;
            }
        }
        auto sw = std::make_unique<SweepFeature>(fid);
        sw->setProfileMode(isCirc ? SweepProfileMode::CircularProfile : SweepProfileMode::SketchProfile);
        if (profile) sw->setProfileSketch(profile);
        if (path) sw->setPathSketch(path);
        if (hasEdgePath) {
            if (!fo.value(QStringLiteral("pathEdgeRefs")).isArray()) {
                setErr(errorOut, QStringLiteral("SweepFeature %1 missing 'pathEdgeRefs' array.").arg(fid));
                return false;
            }
            std::vector<TopoRef> pRefs;
            for (const QJsonValue& pv : fo.value(QStringLiteral("pathEdgeRefs")).toArray()) {
                if (!pv.isObject()) { setErr(errorOut, QStringLiteral("Non-object entry in pathEdgeRefs.")); return false; }
                TopoRef tr;
                if (!jsonToTopoRef(pv.toObject(), tr, errorOut)) return false;
                pRefs.push_back(tr);
            }
            if (pRefs.empty()) {
                setErr(errorOut, QStringLiteral("SweepFeature %1 has empty pathEdgeRefs.").arg(fid));
                return false;
            }
            sw->setPathEdgeRefs(pRefs, nullptr);
        }
        double dia = 20.0, wall = 0.0;
        if (!readFiniteDouble(fo, QStringLiteral("circularDiameterMm"), dia, false, 20.0, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("thinWallThicknessMm"), wall, false, 0.0, errorOut)) return false;
        sw->setCircularDiameterMm(dia);
        sw->setThinWallThicknessMm(wall);
        sw->setMergeResult(fo.value(QStringLiteral("mergeResult")).toBool(false));
        const int mt = fo.value(QStringLiteral("mergeTargetFeatureId")).toInt(-1);
        if (mt > 0) outPendingTargetId = mt;
        outFeat = std::move(sw);
        return true;
    }

    if (ftype == QLatin1String("LoftFeature")) {
        if (!fo.value(QStringLiteral("sectionSketchIds")).isArray()) {
            setErr(errorOut, QStringLiteral("LoftFeature %1 missing 'sectionSketchIds' array.").arg(fid));
            return false;
        }
        const QJsonArray arr = fo.value(QStringLiteral("sectionSketchIds")).toArray();
        if (arr.size() < 2) {
            setErr(errorOut, QStringLiteral("LoftFeature %1 requires at least 2 section sketches.").arg(fid));
            return false;
        }
        std::vector<Sketch*> sections;
        sections.reserve(static_cast<size_t>(arr.size()));
        std::unordered_set<int> seenIds;
        for (const QJsonValue& v : arr) {
            int sid = -1;
            if (!readStrictPositiveArrayInt(v, sid) || !seenIds.insert(sid).second) {
                setErr(errorOut, QStringLiteral("LoftFeature %1 has invalid or duplicate sectionSketchId.").arg(fid));
                return false;
            }
            Sketch* sk = doc.sketch(sid);
            if (!sk) {
                setErr(errorOut, QStringLiteral("LoftFeature %1 references missing sketch %2.").arg(fid).arg(sid));
                return false;
            }
            sections.push_back(sk);
        }
        auto loft = std::make_unique<LoftFeature>(fid);
        loft->setSectionSketches(sections);
        loft->setRuled(fo.value(QStringLiteral("ruled")).toBool(false));
        loft->setStartConstraint(fo.value(QStringLiteral("startConstraint")).toInt(0) == 1 ? LoftEndConstraint::NormalToProfile : LoftEndConstraint::None);
        loft->setEndConstraint(fo.value(QStringLiteral("endConstraint")).toInt(0) == 1 ? LoftEndConstraint::NormalToProfile : LoftEndConstraint::None);
        if (fo.contains(QStringLiteral("connectorPhaseOffsets")) && fo.value(QStringLiteral("connectorPhaseOffsets")).isArray()) {
            std::vector<double> ph;
            for (const QJsonValue& v : fo.value(QStringLiteral("connectorPhaseOffsets")).toArray()) {
                if (v.isDouble()) ph.push_back(v.toDouble());
            }
            loft->setConnectorPhaseOffsets(ph);
        }
        if (fo.contains(QStringLiteral("guideSketchIds")) && fo.value(QStringLiteral("guideSketchIds")).isArray()) {
            std::vector<Sketch*> guides;
            for (const QJsonValue& v : fo.value(QStringLiteral("guideSketchIds")).toArray()) {
                int gid = -1;
                if (readStrictPositiveArrayInt(v, gid)) {
                    if (auto* gsk = doc.sketch(gid)) guides.push_back(gsk);
                }
            }
            loft->setGuideSketches(guides);
        }
        loft->setMergeResult(fo.value(QStringLiteral("mergeResult")).toBool(false));
        const int mt = fo.value(QStringLiteral("mergeTargetFeatureId")).toInt(-1);
        if (mt > 0) outPendingTargetId = mt;
        outFeat = std::move(loft);
        return true;
    }

    if (ftype == QLatin1String("HoleWizardFeature")) {
        int targetId = -1;
        if (!readStrictInt(fo, QStringLiteral("targetBodyFeatureId"), targetId, true, -1, errorOut) ||
            !isValidPositiveId(targetId)) {
            setErr(errorOut, QStringLiteral("Invalid targetBodyFeatureId on HoleWizardFeature %1.").arg(fid));
            return false;
        }

        const QString boltSize = fo.value(QStringLiteral("boltSize")).toString(QStringLiteral("M10")).trimmed();
        if (boltSize.isEmpty()) {
            setErr(errorOut, QStringLiteral("Empty boltSize on HoleWizardFeature %1.").arg(fid));
            return false;
        }

        HoleType hType = HoleType::Simple;
        if (fo.contains(QStringLiteral("holeType")) &&
            !parseHoleType(fo.value(QStringLiteral("holeType")).toString(), hType)) {
            setErr(errorOut, QStringLiteral("Invalid holeType on HoleWizardFeature %1.").arg(fid));
            return false;
        }

        double ex = 0.0, ey = 0.0, ez = 0.0;
        double ax = 0.0, ay = 0.0, az = -1.0;
        if (!jsonToVec3(fo.value(QStringLiteral("entryPointWorld")), ex, ey, ez) ||
            !jsonToVec3(fo.value(QStringLiteral("axisWorld")), ax, ay, az)) {
            setErr(errorOut, QStringLiteral("Invalid entryPointWorld or axisWorld on HoleWizardFeature %1.").arg(fid));
            return false;
        }
        const Eigen::Vector3d axisVec(ax, ay, az);
        if (!axisVec.allFinite() || axisVec.norm() <= 1e-9) {
            setErr(errorOut, QStringLiteral("Degenerate axisWorld on HoleWizardFeature %1.").arg(fid));
            return false;
        }

        double depthMm = 20.0;
        double socketLengthMm = 50.0;
        double customDiaMm = 0.0;
        if (!readFiniteDouble(fo, QStringLiteral("depthMm"), depthMm, false, 20.0, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("socketLengthMm"), socketLengthMm, false, 50.0, errorOut) ||
            !readFiniteDouble(fo, QStringLiteral("customDiameterMm"), customDiaMm, false, 0.0, errorOut)) {
            return false;
        }
        const bool throughAll = fo.value(QStringLiteral("throughAll")).toBool(false);
        if ((!throughAll && depthMm <= 1e-4) || socketLengthMm <= 1.1 || customDiaMm < 0.0) {
            setErr(errorOut, QStringLiteral("Invalid numeric parameters on HoleWizardFeature %1.").arg(fid));
            return false;
        }

        auto hole = std::make_unique<HoleWizardFeature>(fid);
        hole->setBoltSize(boltSize);
        hole->setHoleType(hType);
        hole->setEntryPoint(Eigen::Vector3d(ex, ey, ez));
        if (fo.contains(QStringLiteral("extraEntryPointsWorld"))) {
            if (!fo.value(QStringLiteral("extraEntryPointsWorld")).isArray()) {
                setErr(errorOut, QStringLiteral("extraEntryPointsWorld must be an array on HoleWizardFeature %1.").arg(fid));
                return false;
            }
            for (const QJsonValue& pv : fo.value(QStringLiteral("extraEntryPointsWorld")).toArray()) {
                double px = 0.0, py = 0.0, pz = 0.0;
                if (!jsonToVec3(pv, px, py, pz)) {
                    setErr(errorOut, QStringLiteral("Invalid point in extraEntryPointsWorld on HoleWizardFeature %1.").arg(fid));
                    return false;
                }
                hole->addEntryPoint(Eigen::Vector3d(px, py, pz));
            }
        }
        hole->setHoleAxis(axisVec);
        hole->setDepth(depthMm);
        hole->setThroughAll(throughAll);
        hole->setSocketLength(socketLengthMm);
        if (customDiaMm > 0.0) hole->setCustomDiameter(customDiaMm);
        if (!deserializeHoleWizardExtFields(fo, doc, *hole, errorOut)) return false;
        outPendingTargetId = targetId;
        outFeat = std::move(hole);
        return true;
    }

    if (ftype == QLatin1String("RibFeature")) {
        Sketch* sk = requireSketchRef(doc, fo, QStringLiteral("sketchId"), fid, errorOut);
        if (!sk) return false;
        int targetId = -1;
        double thickMm = 6.0;
        int sideInt = 0, dirInt = 0;
        if (!readStrictInt(fo, QStringLiteral("targetBodyFeatureId"), targetId, true, -1, errorOut) ||
            !isValidPositiveId(targetId) ||
            !readFiniteDouble(fo, QStringLiteral("thicknessMm"), thickMm, false, 6.0, errorOut) ||
            !readStrictInt(fo, QStringLiteral("thicknessSide"), sideInt, false, 0, errorOut) ||
            !readStrictInt(fo, QStringLiteral("extrudeDir"), dirInt, false, 0, errorOut)) {
            return false;
        }
        if (thickMm <= 0.1 || sideInt < 0 || sideInt > 2 || dirInt < 0 || dirInt > 1) {
            setErr(errorOut, QStringLiteral("Invalid RibFeature parameters on %1.").arg(fid));
            return false;
        }
        auto rib = std::make_unique<RibFeature>(fid);
        rib->setSketch(sk);
        rib->setThicknessMm(thickMm);
        rib->setThicknessSide(static_cast<RibThicknessSide>(sideInt));
        rib->setExtrudeDir(static_cast<RibExtrudeDir>(dirInt));
        rib->setFlipMaterialSide(fo.value(QStringLiteral("flipMaterialSide")).toBool(false));
        double draftDeg = 0.0;
        if (!readFiniteDouble(fo, QStringLiteral("draftAngleDeg"), draftDeg, false, 0.0, errorOut)) return false;
        rib->setDraftAngleDeg(draftDeg);
        outPendingTargetId = targetId;
        outFeat = std::move(rib);
        return true;
    }

    setErr(errorOut, QStringLiteral("Unknown feature type '%1'.").arg(ftype));
    return false;
}

} // namespace TubeCAD::Model::detail
