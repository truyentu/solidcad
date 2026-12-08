// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SurfaceWave2Codec.cpp
// Layer 2 .tcproj v3 Wave 2 codec: SubDWave2ExtState ("wave2Ext") & SubD3DCurveFeature (GB-SF-W2-10, NEG-04).
#include "ProjectSerializerV2SurfaceWave2Codec.h"
#include "ProjectSerializerV2Codec.h"
#include "ProjectSerializerV2SurfaceCageCodec.h"
#include "ProjectSerializerV2SurfaceRecipesCodec.h"

#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>

#include <QJsonArray>

#include <algorithm>
#include <climits>
#include <cmath>
#include <utility>
#include <vector>

namespace TubeCAD::Model::detail {

namespace {

bool failErr(QString* errorOut, const QString& msg)
{
    if (errorOut) *errorOut = msg;
    return false;
}

bool readStrictBool(const QJsonObject& obj, const QString& key, bool& out, bool defaultVal, QString* errorOut)
{
    if (!obj.contains(key)) { out = defaultVal; return true; }
    if (!obj.value(key).isBool()) {
        return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Field '%1' must be boolean.").arg(key));
    }
    out = obj.value(key).toBool(defaultVal);
    return true;
}

bool readStrictIntValue(const QJsonValue& val, int& out)
{
    if (!val.isDouble()) return false;
    const double d = val.toDouble();
    if (!std::isfinite(d) || std::trunc(d) != d ||
        d < static_cast<double>(INT_MIN) || d > static_cast<double>(INT_MAX)) return false;
    out = static_cast<int>(d);
    return true;
}

bool readStrictDoubleValue(const QJsonValue& val, double& out)
{
    if (!val.isDouble()) return false;
    const double d = val.toDouble();
    if (!std::isfinite(d)) return false;
    out = d;
    return true;
}

QJsonObject serializeMultiResLod(const SubDCore::MultiResLodHierarchy& lod)
{
    QJsonArray lvlsArr;
    std::vector<const SubDCore::MultiResLodLevel*> sorted;
    for (const auto& l : lod.levels) sorted.push_back(&l);
    std::sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b) { return a->level < b->level; });

    for (const auto* lvl : sorted) {
        std::vector<SubDCore::LocalFrameDelta> deltas = lvl->sparseDeltas;
        std::sort(deltas.begin(), deltas.end(),
                  [](const auto& a, const auto& b) { return a.vertexIndex < b.vertexIndex; });
        QJsonArray dArr;
        for (const auto& d : deltas) {
            dArr.append(QJsonArray{d.vertexIndex, d.localUvnMm.x(), d.localUvnMm.y(), d.localUvnMm.z()});
        }
        lvlsArr.append(QJsonObject{{QStringLiteral("level"), lvl->level}, {QStringLiteral("sparseDeltas"), dArr}});
    }
    QJsonObject o{
        {QStringLiteral("activeEditLevel"), lod.activeEditLevel},
        {QStringLiteral("levels"), lvlsArr}
    };
    if (!lod.baseCage.empty()) o[QStringLiteral("baseCage")] = serializeSubDCage(lod.baseCage);
    return o;
}

bool deserializeMultiResLod(const QJsonObject& lo, SubDCore::MultiResLodHierarchy& out, QString* errorOut)
{
    out = SubDCore::MultiResLodHierarchy{};
    if (!readStrictInt(lo, QStringLiteral("activeEditLevel"), out.activeEditLevel, false, 0, errorOut) ||
        out.activeEditLevel < 0 || out.activeEditLevel > SubDCore::MultiResLodOptions::kMaxAllowedLevel) {
        return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: multiResLod.activeEditLevel must be in [0, 2]."));
    }
    if (lo.contains(QStringLiteral("baseCage"))) {
        if (!lo.value(QStringLiteral("baseCage")).isObject()) {
            return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: multiResLod.baseCage must be an object."));
        }
        if (!deserializeSubDCage(lo.value(QStringLiteral("baseCage")).toObject(), out.baseCage, errorOut)) return false;
    }
    if (lo.contains(QStringLiteral("levels"))) {
        if (!lo.value(QStringLiteral("levels")).isArray()) {
            return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: multiResLod.levels must be an array."));
        }
        uint8_t seenLevels = 0;
        for (const QJsonValue& lv : lo.value(QStringLiteral("levels")).toArray()) {
            if (!lv.isObject()) return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Non-object LOD level entry."));
            const QJsonObject lObj = lv.toObject();
            SubDCore::MultiResLodLevel lvl;
            if (!readStrictInt(lObj, QStringLiteral("level"), lvl.level, true, 1, errorOut) ||
                (lvl.level != 1 && lvl.level != 2)) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: LOD level must be 1 or 2."));
            }
            const uint8_t bit = static_cast<uint8_t>(1U << lvl.level);
            if ((seenLevels & bit) != 0U) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Duplicate LOD level entry."));
            }
            seenLevels |= bit;
            if (lObj.contains(QStringLiteral("sparseDeltas"))) {
                if (!lObj.value(QStringLiteral("sparseDeltas")).isArray()) {
                    return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: sparseDeltas must be an array."));
                }
                for (const QJsonValue& dv : lObj.value(QStringLiteral("sparseDeltas")).toArray()) {
                    if (!dv.isArray()) return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: sparseDelta entry must be an array."));
                    const QJsonArray da = dv.toArray();
                    int vIdx = -1;
                    double du = 0.0, dvv = 0.0, dn = 0.0;
                    if (da.size() != 4 || !readStrictIntValue(da[0], vIdx) || vIdx < 0 ||
                        !readStrictDoubleValue(da[1], du) || !readStrictDoubleValue(da[2], dvv) || !readStrictDoubleValue(da[3], dn)) {
                        return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Invalid or non-finite sparseDelta entry."));
                    }
                    lvl.sparseDeltas.push_back({vIdx, Eigen::Vector3d(du, dvv, dn)});
                }
            }
            out.levels.push_back(std::move(lvl));
        }
    }
    return true;
}

QJsonObject serializePowerShellOptions(const SubDCore::PowerShellOptions& ps)
{
    const auto& b = ps.baseOptions;
    QJsonObject baseObj{
        {QStringLiteral("thicknessMm"), b.thicknessMm}, {QStringLiteral("inward"), b.inward},
        {QStringLiteral("maxEvenFactor"), b.maxEvenFactor}, {QStringLiteral("enableTukeyFilter"), b.enableTukeyFilter},
        {QStringLiteral("enableSelfIntersectionGuard"), b.enableSelfIntersectionGuard}, {QStringLiteral("flatRim"), b.flatRim},
        {QStringLiteral("rimCreaseSharpness"), b.rimCreaseSharpness}, {QStringLiteral("rimProfile"), static_cast<int>(b.rimProfile)},
        {QStringLiteral("moldClearanceOffsetMm"), b.moldClearanceOffsetMm}, {QStringLiteral("clampWarnRatio"), b.clampWarnRatio}
    };

    auto mapToPairs = [](const std::unordered_map<int, double>& m) {
        std::vector<std::pair<int, double>> sorted(m.begin(), m.end());
        std::sort(sorted.begin(), sorted.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
        QJsonArray arr;
        for (const auto& kv : sorted) arr.append(QJsonArray{kv.first, kv.second});
        return arr;
    };

    return QJsonObject{
        {QStringLiteral("baseOptions"), baseObj},
        {QStringLiteral("regionThicknessMm"), mapToPairs(ps.regionThicknessMm)},
        {QStringLiteral("faceThicknessMm"), mapToPairs(ps.faceThicknessMm)},
        {QStringLiteral("openFaceIndices"), intVectorToJson(ps.openFaceIndices)},
        {QStringLiteral("maxTransitionSlopeMmPerEdge"), ps.maxTransitionSlopeMmPerEdge},
        {QStringLiteral("enableLocalPinchRelief"), ps.enableLocalPinchRelief},
        {QStringLiteral("maxPinchReliefPasses"), ps.maxPinchReliefPasses}
    };
}

bool deserializeThicknessPairs(const QJsonObject& obj, const QString& key,
                               std::unordered_map<int, double>& outMap, QString* errorOut)
{
    outMap.clear();
    if (!obj.contains(key)) return true;
    if (!obj.value(key).isArray()) {
        return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: '%1' must be an array.").arg(key));
    }
    for (const QJsonValue& pv : obj.value(key).toArray()) {
        if (!pv.isArray()) return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Non-array entry in '%1'.").arg(key));
        const QJsonArray pa = pv.toArray();
        int idx = -1; double t = 0.0;
        if (pa.size() != 2 || !readStrictIntValue(pa[0], idx) || idx < 0 ||
            !readStrictDoubleValue(pa[1], t) || t <= 1e-4) {
            return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Invalid thickness pair in '%1'.").arg(key));
        }
        outMap[idx] = t;
    }
    return true;
}

bool deserializePowerShellOptions(const QJsonObject& po, SubDCore::PowerShellOptions& out, QString* errorOut)
{
    out = SubDCore::PowerShellOptions{};
    if (po.contains(QStringLiteral("baseOptions"))) {
        if (!po.value(QStringLiteral("baseOptions")).isObject()) {
            return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: powerShellOptions.baseOptions must be an object."));
        }
        const QJsonObject bo = po.value(QStringLiteral("baseOptions")).toObject();
        auto& b = out.baseOptions;
        int rimInt = 0;
        if (!readFiniteDouble(bo, QStringLiteral("thicknessMm"), b.thicknessMm, false, 2.5, errorOut) || b.thicknessMm <= 1e-4 ||
            !readStrictBool(bo, QStringLiteral("inward"), b.inward, true, errorOut) ||
            !readFiniteDouble(bo, QStringLiteral("maxEvenFactor"), b.maxEvenFactor, false, 2.0, errorOut) || b.maxEvenFactor <= 0.0 ||
            !readStrictBool(bo, QStringLiteral("enableTukeyFilter"), b.enableTukeyFilter, true, errorOut) ||
            !readStrictBool(bo, QStringLiteral("enableSelfIntersectionGuard"), b.enableSelfIntersectionGuard, true, errorOut) ||
            !readStrictBool(bo, QStringLiteral("flatRim"), b.flatRim, true, errorOut) ||
            !readFiniteDouble(bo, QStringLiteral("rimCreaseSharpness"), b.rimCreaseSharpness, false, -1.0, errorOut) ||
            !readStrictInt(bo, QStringLiteral("rimProfile"), rimInt, false, 0, errorOut) || rimInt < 0 || rimInt > 2 ||
            !readFiniteDouble(bo, QStringLiteral("moldClearanceOffsetMm"), b.moldClearanceOffsetMm, false, 0.0, errorOut) ||
            !readFiniteDouble(bo, QStringLiteral("clampWarnRatio"), b.clampWarnRatio, false, 0.70, errorOut) ||
            b.clampWarnRatio <= 0.0 || b.clampWarnRatio > 1.0) {
            return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Invalid powerShellOptions.baseOptions field."));
        }
        b.rimProfile = static_cast<SubDCore::RimProfile>(rimInt);
    }
    if (!deserializeThicknessPairs(po, QStringLiteral("regionThicknessMm"), out.regionThicknessMm, errorOut) ||
        !deserializeThicknessPairs(po, QStringLiteral("faceThicknessMm"), out.faceThicknessMm, errorOut)) {
        return false;
    }
    if (po.contains(QStringLiteral("openFaceIndices"))) {
        if (!jsonToNonNegIntVector(po.value(QStringLiteral("openFaceIndices")), out.openFaceIndices, errorOut)) return false;
    }
    if (!readFiniteDouble(po, QStringLiteral("maxTransitionSlopeMmPerEdge"), out.maxTransitionSlopeMmPerEdge, false, 0.50, errorOut) ||
        out.maxTransitionSlopeMmPerEdge <= 0.0 ||
        !readStrictBool(po, QStringLiteral("enableLocalPinchRelief"), out.enableLocalPinchRelief, true, errorOut) ||
        !readStrictInt(po, QStringLiteral("maxPinchReliefPasses"), out.maxPinchReliefPasses, false, 6, errorOut) ||
        out.maxPinchReliefPasses < 0 || out.maxPinchReliefPasses > 64) {
        return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Invalid powerShellOptions numeric parameter."));
    }
    return true;
}

bool deserializeDimensionConstraints(const QJsonValue& arrVal,
                                     std::vector<SubDCore::SubDDimensionConstraint>& out,
                                     QString* errorOut)
{
    out.clear();
    if (!arrVal.isArray()) {
        return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: dimensionConstraints must be an array."));
    }
    for (const QJsonValue& cv : arrVal.toArray()) {
        if (!cv.isObject()) return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Non-object dimensionConstraint."));
        const QJsonObject co = cv.toObject();
        SubDCore::SubDDimensionConstraint c;
        int kindInt = -1;
        if (!readStrictInt(co, QStringLiteral("id"), c.id, false, 0, errorOut) ||
            !readStrictInt(co, QStringLiteral("kind"), kindInt, true, -1, errorOut) || kindInt < 0 || kindInt > 3 ||
            !readStrictInt(co, QStringLiteral("vA"), c.vA, false, -1, errorOut) ||
            !readStrictInt(co, QStringLiteral("vB"), c.vB, false, -1, errorOut) ||
            !readStrictInt(co, QStringLiteral("vC"), c.vC, false, -1, errorOut) ||
            !readStrictInt(co, QStringLiteral("vD"), c.vD, false, -1, errorOut) ||
            !readFiniteDouble(co, QStringLiteral("targetValue"), c.targetValue, true, 0.0, errorOut) ||
            !readFiniteDouble(co, QStringLiteral("weight"), c.weight, false, 1.0, errorOut) || c.weight <= 0.0) {
            return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Invalid dimensionConstraint field."));
        }
        c.kind = static_cast<SubDCore::SubDDimConstraintKind>(kindInt);
        if (c.kind == SubDCore::SubDDimConstraintKind::VertexDistanceMm ||
            c.kind == SubDCore::SubDDimConstraintKind::EdgeLengthMm) {
            if (c.vA < 0 || c.vB < 0 || c.vA == c.vB) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Distance/length constraint requires distinct non-negative vA and vB."));
            }
            if (c.targetValue <= 0.0) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Distance/length constraint targetValue must be > 0."));
            }
        }
        if (c.kind == SubDCore::SubDDimConstraintKind::EdgeAngleDeg) {
            if (c.vA < 0 || c.vB < 0 || c.vC < 0 || c.vD < 0 || c.vA == c.vB || c.vC == c.vD) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: EdgeAngleDeg requires valid non-degenerate edge vertex pairs."));
            }
            if (c.targetValue <= 0.0 || c.targetValue >= 180.0) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: EdgeAngleDeg targetValue must be in (0, 180)."));
            }
        }
        if (co.contains(QStringLiteral("vertexIndices"))) {
            if (!jsonToNonNegIntVector(co.value(QStringLiteral("vertexIndices")), c.vertexIndices, errorOut)) return false;
        }
        if (co.contains(QStringLiteral("planeOrigin"))) {
            double x = 0, y = 0, z = 0;
            if (!jsonToVec3(co.value(QStringLiteral("planeOrigin")), x, y, z)) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Invalid planeOrigin vector."));
            }
            c.planeOrigin = {x, y, z};
        }
        if (co.contains(QStringLiteral("planeNormal"))) {
            double x = 0, y = 0, z = 0;
            if (!jsonToVec3(co.value(QStringLiteral("planeNormal")), x, y, z)) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Invalid planeNormal vector."));
            }
            c.planeNormal = {x, y, z};
        }
        if (c.kind == SubDCore::SubDDimConstraintKind::PlaneOffsetMm) {
            if (c.vertexIndices.empty()) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: PlaneOffsetMm requires non-empty vertexIndices."));
            }
            if (c.planeNormal.norm() <= 1e-12) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Degenerate planeNormal on PlaneOffsetMm."));
            }
        }
        out.push_back(std::move(c));
    }
    return true;
}

} // namespace

void serializeSurfaceWave2Ext(const SubDWave2ExtState& ext, QJsonObject& obj)
{
    if (!ext.hasAnyWave2Data()) return;

    QJsonObject w2;
    w2[QStringLiteral("dimensionsEnabled")] = ext.dimensionsEnabled;
    w2[QStringLiteral("powerShellEnabled")] = ext.powerShellEnabled;

    if (ext.multiResLod.has_value()) {
        w2[QStringLiteral("multiResLod")] = serializeMultiResLod(*ext.multiResLod);
    }
    if (ext.powerShellOptions.has_value()) {
        w2[QStringLiteral("powerShellOptions")] = serializePowerShellOptions(*ext.powerShellOptions);
    }
    if (!ext.dimensionConstraints.empty()) {
        QJsonArray dArr;
        for (const auto& c : ext.dimensionConstraints) {
            QJsonObject co{
                {QStringLiteral("id"), c.id}, {QStringLiteral("kind"), static_cast<int>(c.kind)},
                {QStringLiteral("vA"), c.vA}, {QStringLiteral("vB"), c.vB},
                {QStringLiteral("vC"), c.vC}, {QStringLiteral("vD"), c.vD},
                {QStringLiteral("planeOrigin"), vec3ToJson(c.planeOrigin.x(), c.planeOrigin.y(), c.planeOrigin.z())},
                {QStringLiteral("planeNormal"), vec3ToJson(c.planeNormal.x(), c.planeNormal.y(), c.planeNormal.z())},
                {QStringLiteral("targetValue"), c.targetValue}, {QStringLiteral("weight"), c.weight}
            };
            if (!c.vertexIndices.empty()) co[QStringLiteral("vertexIndices")] = intVectorToJson(c.vertexIndices);
            dArr.append(co);
        }
        w2[QStringLiteral("dimensionConstraints")] = dArr;
    }
    const auto& dso = ext.dimensionSolveOptions;
    QJsonObject dsoObj{
        {QStringLiteral("maxIterations"), dso.maxIterations}, {QStringLiteral("distTolMm"), dso.distTolMm},
        {QStringLiteral("angleTolDeg"), dso.angleTolDeg}, {QStringLiteral("wLaplacian"), dso.wLaplacian},
        {QStringLiteral("wAnchor"), dso.wAnchor}, {QStringLiteral("lmDamping"), dso.lmDamping},
        {QStringLiteral("respectPinned"), dso.respectPinned}, {QStringLiteral("useSymmetryPlane"), dso.useSymmetryPlane}
    };
    if (dso.useSymmetryPlane) dsoObj[QStringLiteral("symmetryPlane")] = serializeSymmetrySpec(dso.symmetryPlane);
    w2[QStringLiteral("dimensionSolveOptions")] = dsoObj;

    obj[QStringLiteral("wave2Ext")] = w2;
}

bool deserializeSurfaceWave2Ext(const QJsonObject& fo, SubDWave2ExtState& outExt, QString* errorOut)
{
    outExt = SubDWave2ExtState{};
    if (!fo.contains(QStringLiteral("wave2Ext"))) return true;
    if (!fo.value(QStringLiteral("wave2Ext")).isObject()) {
        return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Field 'wave2Ext' must be a JSON object."));
    }
    const QJsonObject w2 = fo.value(QStringLiteral("wave2Ext")).toObject();
    if (!readStrictBool(w2, QStringLiteral("dimensionsEnabled"), outExt.dimensionsEnabled, false, errorOut) ||
        !readStrictBool(w2, QStringLiteral("powerShellEnabled"), outExt.powerShellEnabled, false, errorOut)) {
        return false;
    }

    if (w2.contains(QStringLiteral("multiResLod"))) {
        if (!w2.value(QStringLiteral("multiResLod")).isObject()) {
            return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: multiResLod must be an object."));
        }
        SubDCore::MultiResLodHierarchy lod;
        if (!deserializeMultiResLod(w2.value(QStringLiteral("multiResLod")).toObject(), lod, errorOut)) return false;
        outExt.multiResLod = std::move(lod);
    }
    if (w2.contains(QStringLiteral("powerShellOptions"))) {
        if (!w2.value(QStringLiteral("powerShellOptions")).isObject()) {
            return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: powerShellOptions must be an object."));
        }
        SubDCore::PowerShellOptions ps;
        if (!deserializePowerShellOptions(w2.value(QStringLiteral("powerShellOptions")).toObject(), ps, errorOut)) return false;
        outExt.powerShellOptions = std::move(ps);
    }
    if (w2.contains(QStringLiteral("dimensionConstraints"))) {
        if (!deserializeDimensionConstraints(w2.value(QStringLiteral("dimensionConstraints")),
                                             outExt.dimensionConstraints, errorOut)) return false;
    }
    if (w2.contains(QStringLiteral("dimensionSolveOptions"))) {
        if (!w2.value(QStringLiteral("dimensionSolveOptions")).isObject()) {
            return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: dimensionSolveOptions must be an object."));
        }
        const QJsonObject dso = w2.value(QStringLiteral("dimensionSolveOptions")).toObject();
        auto& o = outExt.dimensionSolveOptions;
        if (!readStrictInt(dso, QStringLiteral("maxIterations"), o.maxIterations, false, 30, errorOut) ||
            o.maxIterations < 1 || o.maxIterations > 200 ||
            !readFiniteDouble(dso, QStringLiteral("distTolMm"), o.distTolMm, false, 0.01, errorOut) || o.distTolMm <= 0.0 ||
            !readFiniteDouble(dso, QStringLiteral("angleTolDeg"), o.angleTolDeg, false, 0.05, errorOut) || o.angleTolDeg <= 0.0 ||
            !readFiniteDouble(dso, QStringLiteral("wLaplacian"), o.wLaplacian, false, 1e-2, errorOut) || o.wLaplacian < 0.0 ||
            !readFiniteDouble(dso, QStringLiteral("wAnchor"), o.wAnchor, false, 1e-4, errorOut) || o.wAnchor < 0.0 ||
            !readFiniteDouble(dso, QStringLiteral("lmDamping"), o.lmDamping, false, 1e-5, errorOut) || o.lmDamping < 0.0 ||
            !readStrictBool(dso, QStringLiteral("respectPinned"), o.respectPinned, true, errorOut) ||
            !readStrictBool(dso, QStringLiteral("useSymmetryPlane"), o.useSymmetryPlane, false, errorOut)) {
            return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Invalid dimensionSolveOptions field."));
        }
        if (dso.contains(QStringLiteral("symmetryPlane"))) {
            if (!dso.value(QStringLiteral("symmetryPlane")).isObject()) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: symmetryPlane must be an object."));
            }
            const QJsonObject spo = dso.value(QStringLiteral("symmetryPlane")).toObject();
            double ox = 0, oy = 0, oz = 0, nx = 0, ny = 0, nz = 0;
            if ((spo.contains(QStringLiteral("origin")) && !jsonToVec3(spo.value(QStringLiteral("origin")), ox, oy, oz)) ||
                (spo.contains(QStringLiteral("normal")) && !jsonToVec3(spo.value(QStringLiteral("normal")), nx, ny, nz)) ||
                !deserializeSymmetrySpec(spo, o.symmetryPlane, errorOut) ||
                o.symmetryPlane.normal.norm() <= 1e-12 || o.symmetryPlane.weldToleranceMm <= 0.0) {
                return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: Invalid or degenerate dimensionSolveOptions.symmetryPlane."));
            }
        }
    }
    if (outExt.powerShellEnabled && !outExt.powerShellOptions.has_value()) {
        return failErr(errorOut, QStringLiteral("ERR_WAVE2_EXT_INVALID: powerShellEnabled=true requires powerShellOptions."));
    }
    return true;
}

void serializeSubD3DCurveFeature(const SubD3DCurveFeature& crv, QJsonObject& obj)
{
    obj[QStringLiteral("sourceSubDFeatureId")] = crv.sourceFeature() ? crv.sourceFeature()->id() : -1;
    QJsonArray edgesArr;
    for (const auto& ep : crv.selectedEdges()) edgesArr.append(QJsonArray{ep.first, ep.second});
    obj[QStringLiteral("selectedEdges")] = edgesArr;
    const auto& eo = crv.extractOptions();
    obj[QStringLiteral("samplesPerEdge")] = eo.samplesPerEdge;
    obj[QStringLiteral("approxTolMm")] = eo.approxTolMm;
    obj[QStringLiteral("maxAllowedDeviationMm")] = eo.maxAllowedDeviationMm;
    obj[QStringLiteral("hardCreaseThreshold")] = eo.hardCreaseThreshold;
    obj[QStringLiteral("sharpBreakDeg")] = eo.sharpBreakDeg;
    obj[QStringLiteral("boundaryMode")] = static_cast<int>(eo.boundaryMode);
    obj[QStringLiteral("maxIsolationLevel")] = eo.maxIsolationLevel;
    obj[QStringLiteral("useActiveLodCage")] = crv.useActiveLodCage();
}

bool deserializeSubD3DCurveFeature(
    int fid, const QJsonObject& fo, std::unique_ptr<IFeature>& outFeat,
    int& outPendingSourceId, QString* errorOut)
{
    outPendingSourceId = -1;
    int srcId = -1;
    if (!readStrictInt(fo, QStringLiteral("sourceSubDFeatureId"), srcId, true, -1, errorOut) ||
        !isValidPositiveId(srcId)) {
        return failErr(errorOut, QStringLiteral("SubD3DCurveFeature %1 has invalid sourceSubDFeatureId.").arg(fid));
    }
    if (!fo.value(QStringLiteral("selectedEdges")).isArray()) {
        return failErr(errorOut, QStringLiteral("SubD3DCurveFeature %1 missing selectedEdges array.").arg(fid));
    }
    std::vector<SubDCore::EdgePair> edges;
    for (const QJsonValue& ev : fo.value(QStringLiteral("selectedEdges")).toArray()) {
        if (!ev.isArray()) return failErr(errorOut, QStringLiteral("SubD3DCurveFeature %1 has non-array edge entry.").arg(fid));
        const QJsonArray ea = ev.toArray();
        int v0 = -1, v1 = -1;
        if (ea.size() != 2 || !readStrictIntValue(ea[0], v0) || !readStrictIntValue(ea[1], v1) ||
            v0 < 0 || v1 < 0 || v0 == v1) {
            return failErr(errorOut, QStringLiteral("SubD3DCurveFeature %1 has invalid edge vertex pair.").arg(fid));
        }
        edges.emplace_back(v0, v1);
    }
    if (edges.empty()) {
        return failErr(errorOut, QStringLiteral("SubD3DCurveFeature %1 has empty selectedEdges.").arg(fid));
    }

    SurfaceBRep::SubD3DCurveExtractOptions eo;
    int bdyInt = 1;
    if (!readStrictInt(fo, QStringLiteral("samplesPerEdge"), eo.samplesPerEdge, false, 9, errorOut) ||
        eo.samplesPerEdge < 5 || eo.samplesPerEdge > 33 ||
        !readFiniteDouble(fo, QStringLiteral("approxTolMm"), eo.approxTolMm, false, 0.005, errorOut) || eo.approxTolMm <= 0.0 ||
        !readFiniteDouble(fo, QStringLiteral("maxAllowedDeviationMm"), eo.maxAllowedDeviationMm, false, 0.01, errorOut) ||
        eo.maxAllowedDeviationMm <= 0.0 ||
        !readFiniteDouble(fo, QStringLiteral("hardCreaseThreshold"), eo.hardCreaseThreshold, false, 10.0, errorOut) ||
        eo.hardCreaseThreshold <= 0.0 ||
        !readFiniteDouble(fo, QStringLiteral("sharpBreakDeg"), eo.sharpBreakDeg, false, 35.0, errorOut) ||
        eo.sharpBreakDeg <= 0.0 || eo.sharpBreakDeg > 180.0 ||
        !readStrictInt(fo, QStringLiteral("boundaryMode"), bdyInt, false, 1, errorOut) || bdyInt < 0 || bdyInt > 1 ||
        !readStrictInt(fo, QStringLiteral("maxIsolationLevel"), eo.maxIsolationLevel, false, 2, errorOut) ||
        eo.maxIsolationLevel < 1 || eo.maxIsolationLevel > 6) {
        return failErr(errorOut, QStringLiteral("SubD3DCurveFeature %1 has invalid extract options.").arg(fid));
    }
    eo.boundaryMode = static_cast<SubDCore::BoundaryInterpolation>(bdyInt);
    bool useLod = false;
    if (!readStrictBool(fo, QStringLiteral("useActiveLodCage"), useLod, false, errorOut)) return false;

    auto crv = std::make_unique<SubD3DCurveFeature>(fid);
    crv->setSelectedEdges(edges);
    crv->setExtractOptions(eo);
    crv->setUseActiveLodCage(useLod);
    outPendingSourceId = srcId;
    outFeat = std::move(crv);
    return true;
}

} // namespace TubeCAD::Model::detail
