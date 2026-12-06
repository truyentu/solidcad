// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SurfaceRecipesCodec.cpp
// Layer 2 companion codec for full GB-SF-11 parameter round-trip of SubDSurfaceFeature recipes.
#include "ProjectSerializerV2SurfaceRecipesCodec.h"
#include "ProjectSerializerV2Codec.h"

#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>

#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace TubeCAD::Model::detail {

namespace {

QJsonObject serializeBBox3f(const Scan::BoundingBox3f& bb)
{
    return QJsonObject{
        {QStringLiteral("valid"), bb.valid},
        {QStringLiteral("min"), vec3ToJson(bb.min[0], bb.min[1], bb.min[2])},
        {QStringLiteral("max"), vec3ToJson(bb.max[0], bb.max[1], bb.max[2])}
    };
}

bool deserializeBBox3f(const QJsonObject& obj, Scan::BoundingBox3f& out)
{
    out = Scan::BoundingBox3f{};
    out.valid = obj.value(QStringLiteral("valid")).toBool(false);
    double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
    if (jsonToVec3(obj.value(QStringLiteral("min")), x0, y0, z0)) {
        out.min[0] = static_cast<float>(x0);
        out.min[1] = static_cast<float>(y0);
        out.min[2] = static_cast<float>(z0);
    }
    if (jsonToVec3(obj.value(QStringLiteral("max")), x1, y1, z1)) {
        out.max[0] = static_cast<float>(x1);
        out.max[1] = static_cast<float>(y1);
        out.max[2] = static_cast<float>(z1);
    }
    return true;
}

QJsonArray vec3ListToJson(const std::vector<Eigen::Vector3d>& pts)
{
    QJsonArray arr;
    for (const auto& p : pts) arr.append(vec3ToJson(p.x(), p.y(), p.z()));
    return arr;
}

std::vector<Eigen::Vector3d> jsonToVec3List(const QJsonArray& arr)
{
    std::vector<Eigen::Vector3d> out;
    out.reserve(static_cast<size_t>(arr.size()));
    for (const QJsonValue& v : arr) {
        double x = 0, y = 0, z = 0;
        if (jsonToVec3(v, x, y, z)) out.emplace_back(x, y, z);
    }
    return out;
}

QJsonObject serializeRoiOptions(const SubDCore::SmartRoiOptions& r)
{
    QJsonArray poly2d;
    for (const auto& p : r.lasso.polygon2D) { poly2d.append(p.x()); poly2d.append(p.y()); }
    QJsonObject lassoObj{
        {QStringLiteral("origin"), vec3ToJson(r.lasso.origin.x(), r.lasso.origin.y(), r.lasso.origin.z())},
        {QStringLiteral("right"), vec3ToJson(r.lasso.right.x(), r.lasso.right.y(), r.lasso.right.z())},
        {QStringLiteral("up"), vec3ToJson(r.lasso.up.x(), r.lasso.up.y(), r.lasso.up.z())},
        {QStringLiteral("forward"), vec3ToJson(r.lasso.forward.x(), r.lasso.forward.y(), r.lasso.forward.z())},
        {QStringLiteral("orthographic"), r.lasso.orthographic},
        {QStringLiteral("polygon2D"), poly2d},
        {QStringLiteral("broadphaseBox"), serializeBBox3f(r.lasso.broadphaseBox)},
        {QStringLiteral("antiBleedFrontOnly"), r.lasso.antiBleedFrontOnly},
        {QStringLiteral("maxFacingAngleDeg"), r.lasso.maxFacingAngleDeg}
    };
    QJsonObject planeObj{
        {QStringLiteral("origin"), vec3ToJson(r.planeCut.origin.x(), r.planeCut.origin.y(), r.planeCut.origin.z())},
        {QStringLiteral("normal"), vec3ToJson(r.planeCut.normal.x(), r.planeCut.normal.y(), r.planeCut.normal.z())},
        {QStringLiteral("broadphaseBox"), serializeBBox3f(r.planeCut.broadphaseBox)}
    };
    QJsonObject floodObj{
        {QStringLiteral("seedPoint"), vec3ToJson(r.curvedFlood.seedPoint.x(), r.curvedFlood.seedPoint.y(), r.curvedFlood.seedPoint.z())},
        {QStringLiteral("seedTriangleIndex"), r.curvedFlood.seedTriangleIndex == std::numeric_limits<uint32_t>::max()
                                                  ? static_cast<qint64>(-1)
                                                  : static_cast<qint64>(r.curvedFlood.seedTriangleIndex)},
        {QStringLiteral("maxDihedralDeg"), r.curvedFlood.maxDihedralDeg},
        {QStringLiteral("searchBox"), serializeBBox3f(r.curvedFlood.searchBox)},
        {QStringLiteral("maxTriangles"), static_cast<qint64>(r.curvedFlood.maxTriangles)}
    };
    if (std::isfinite(r.curvedFlood.maxRadiusMm)) {
        floodObj[QStringLiteral("maxRadiusMm")] = r.curvedFlood.maxRadiusMm;
    }
    QJsonObject cleanObj{
        {QStringLiteral("weldTolMm"), r.cleanOpts.weldTolMm},
        {QStringLiteral("isolateLargestComponent"), r.cleanOpts.isolateLargestComponent},
        {QStringLiteral("useSeedPoint"), r.cleanOpts.useSeedPoint},
        {QStringLiteral("seedPoint"), vec3ToJson(r.cleanOpts.seedPoint.x(), r.cleanOpts.seedPoint.y(), r.cleanOpts.seedPoint.z())},
        {QStringLiteral("splitPinchVertices"), r.cleanOpts.splitPinchVertices},
        {QStringLiteral("dropNonManifoldTriangles"), r.cleanOpts.dropNonManifoldTriangles},
        {QStringLiteral("fillPinholes"), r.cleanOpts.fillPinholes},
        {QStringLiteral("maxPinholeBoundaryEdges"), r.cleanOpts.maxPinholeBoundaryEdges},
        {QStringLiteral("smoothBoundaryIterations"), r.cleanOpts.smoothBoundaryIterations},
        {QStringLiteral("smoothBoundaryLambda"), r.cleanOpts.smoothBoundaryLambda},
        {QStringLiteral("sharpCreaseAngleDeg"), r.cleanOpts.sharpCreaseAngleDeg}
    };
    return QJsonObject{
        {QStringLiteral("mode"), static_cast<int>(r.mode)},
        {QStringLiteral("box"), serializeBBox3f(r.box)},
        {QStringLiteral("lasso"), lassoObj},
        {QStringLiteral("planeCut"), planeObj},
        {QStringLiteral("curvedFlood"), floodObj},
        {QStringLiteral("cleanOpts"), cleanObj},
        {QStringLiteral("keepHoleLoopIds"), intVectorToJson(r.keepHoleLoopIds)},
        {QStringLiteral("keepHoleNearPoints"), vec3ListToJson(r.keepHoleNearPoints)},
        {QStringLiteral("keepHoleMatchRadiusMm"), r.keepHoleMatchRadiusMm},
        {QStringLiteral("preserveNonPinholeHoles"), r.preserveNonPinholeHoles}
    };
}

bool deserializeRoiOptions(const QJsonObject& ro, SubDCore::SmartRoiOptions& out, QString* errorOut)
{
    out = SubDCore::SmartRoiOptions{};
    out.mode = static_cast<SubDCore::SmartRoiMode>(std::clamp(ro.value(QStringLiteral("mode")).toInt(0), 0, 3));
    if (ro.contains(QStringLiteral("box"))) deserializeBBox3f(ro.value(QStringLiteral("box")).toObject(), out.box);

    if (ro.contains(QStringLiteral("lasso"))) {
        const QJsonObject lo = ro.value(QStringLiteral("lasso")).toObject();
        double x = 0, y = 0, z = 0;
        if (jsonToVec3(lo.value(QStringLiteral("origin")), x, y, z)) out.lasso.origin = {x, y, z};
        if (jsonToVec3(lo.value(QStringLiteral("right")), x, y, z)) out.lasso.right = {x, y, z};
        if (jsonToVec3(lo.value(QStringLiteral("up")), x, y, z)) out.lasso.up = {x, y, z};
        if (jsonToVec3(lo.value(QStringLiteral("forward")), x, y, z)) out.lasso.forward = {x, y, z};
        out.lasso.orthographic = lo.value(QStringLiteral("orthographic")).toBool(true);
        const QJsonArray poly = lo.value(QStringLiteral("polygon2D")).toArray();
        for (int i = 0; i + 1 < poly.size(); i += 2) {
            const double px = poly[i].toDouble(std::numeric_limits<double>::quiet_NaN());
            const double py = poly[i + 1].toDouble(std::numeric_limits<double>::quiet_NaN());
            if (!std::isfinite(px) || !std::isfinite(py)) {
                if (errorOut) *errorOut = QStringLiteral("Non-finite point in roiOptions.lasso.polygon2D.");
                return false;
            }
            out.lasso.polygon2D.emplace_back(px, py);
        }
        if (lo.contains(QStringLiteral("broadphaseBox"))) {
            deserializeBBox3f(lo.value(QStringLiteral("broadphaseBox")).toObject(), out.lasso.broadphaseBox);
        }
        out.lasso.antiBleedFrontOnly = lo.value(QStringLiteral("antiBleedFrontOnly")).toBool(true);
        if (!readFiniteDouble(lo, QStringLiteral("maxFacingAngleDeg"), out.lasso.maxFacingAngleDeg, false, 85.0, errorOut)) return false;
    }
    if (ro.contains(QStringLiteral("planeCut"))) {
        const QJsonObject po = ro.value(QStringLiteral("planeCut")).toObject();
        double x = 0, y = 0, z = 0;
        if (jsonToVec3(po.value(QStringLiteral("origin")), x, y, z)) out.planeCut.origin = {x, y, z};
        if (jsonToVec3(po.value(QStringLiteral("normal")), x, y, z)) out.planeCut.normal = {x, y, z};
        if (po.contains(QStringLiteral("broadphaseBox"))) {
            deserializeBBox3f(po.value(QStringLiteral("broadphaseBox")).toObject(), out.planeCut.broadphaseBox);
        }
    }
    if (ro.contains(QStringLiteral("curvedFlood"))) {
        const QJsonObject fo = ro.value(QStringLiteral("curvedFlood")).toObject();
        double x = 0, y = 0, z = 0;
        if (jsonToVec3(fo.value(QStringLiteral("seedPoint")), x, y, z)) out.curvedFlood.seedPoint = {x, y, z};
        const qint64 seedIdx = fo.value(QStringLiteral("seedTriangleIndex")).toVariant().toLongLong();
        out.curvedFlood.seedTriangleIndex = (seedIdx < 0) ? std::numeric_limits<uint32_t>::max() : static_cast<uint32_t>(seedIdx);
        if (!readFiniteDouble(fo, QStringLiteral("maxDihedralDeg"), out.curvedFlood.maxDihedralDeg, false, 18.0, errorOut)) return false;
        if (fo.contains(QStringLiteral("maxRadiusMm")) && !fo.value(QStringLiteral("maxRadiusMm")).isNull()) {
            if (!readFiniteDouble(fo, QStringLiteral("maxRadiusMm"), out.curvedFlood.maxRadiusMm, false, 1e9, errorOut)) return false;
        } else {
            out.curvedFlood.maxRadiusMm = std::numeric_limits<double>::infinity();
        }
        if (fo.contains(QStringLiteral("searchBox"))) {
            deserializeBBox3f(fo.value(QStringLiteral("searchBox")).toObject(), out.curvedFlood.searchBox);
        }
        out.curvedFlood.maxTriangles = static_cast<size_t>(std::max<qint64>(1, fo.value(QStringLiteral("maxTriangles")).toVariant().toLongLong()));
    }
    if (ro.contains(QStringLiteral("cleanOpts"))) {
        const QJsonObject co = ro.value(QStringLiteral("cleanOpts")).toObject();
        if (!readFiniteDouble(co, QStringLiteral("weldTolMm"), out.cleanOpts.weldTolMm, false, 1e-4, errorOut)) return false;
        out.cleanOpts.isolateLargestComponent = co.value(QStringLiteral("isolateLargestComponent")).toBool(true);
        out.cleanOpts.useSeedPoint = co.value(QStringLiteral("useSeedPoint")).toBool(false);
        double x = 0, y = 0, z = 0;
        if (jsonToVec3(co.value(QStringLiteral("seedPoint")), x, y, z)) out.cleanOpts.seedPoint = {x, y, z};
        out.cleanOpts.splitPinchVertices = co.value(QStringLiteral("splitPinchVertices")).toBool(true);
        out.cleanOpts.dropNonManifoldTriangles = co.value(QStringLiteral("dropNonManifoldTriangles")).toBool(true);
        out.cleanOpts.fillPinholes = co.value(QStringLiteral("fillPinholes")).toBool(true);
        out.cleanOpts.maxPinholeBoundaryEdges = co.value(QStringLiteral("maxPinholeBoundaryEdges")).toInt(30);
        out.cleanOpts.smoothBoundaryIterations = co.value(QStringLiteral("smoothBoundaryIterations")).toInt(2);
        if (!readFiniteDouble(co, QStringLiteral("smoothBoundaryLambda"), out.cleanOpts.smoothBoundaryLambda, false, 0.35, errorOut)) return false;
        if (!readFiniteDouble(co, QStringLiteral("sharpCreaseAngleDeg"), out.cleanOpts.sharpCreaseAngleDeg, false, 35.0, errorOut)) return false;
    }
    for (const QJsonValue& iv : ro.value(QStringLiteral("keepHoleLoopIds")).toArray()) {
        out.keepHoleLoopIds.push_back(iv.toInt(-1));
    }
    out.keepHoleNearPoints = jsonToVec3List(ro.value(QStringLiteral("keepHoleNearPoints")).toArray());
    if (!readFiniteDouble(ro, QStringLiteral("keepHoleMatchRadiusMm"), out.keepHoleMatchRadiusMm, false, 8.0, errorOut)) return false;
    out.preserveNonPinholeHoles = ro.value(QStringLiteral("preserveNonPinholeHoles")).toBool(true);
    return true;
}

} // namespace

QJsonObject serializeSymmetrySpec(const SubDCore::SymmetryPlaneSpec& sp)
{
    return QJsonObject{
        {QStringLiteral("origin"), vec3ToJson(sp.origin.x(), sp.origin.y(), sp.origin.z())},
        {QStringLiteral("normal"), vec3ToJson(sp.normal.x(), sp.normal.y(), sp.normal.z())},
        {QStringLiteral("mode"), static_cast<int>(sp.mode)},
        {QStringLiteral("weldToleranceMm"), sp.weldToleranceMm},
        {QStringLiteral("lockG1Tangent"), sp.lockG1Tangent},
        {QStringLiteral("softClampCenterline"), sp.softClampCenterline}
    };
}

bool deserializeSymmetrySpec(const QJsonObject& obj, SubDCore::SymmetryPlaneSpec& out, QString* errorOut)
{
    out = SubDCore::SymmetryPlaneSpec{};
    double ox = 0, oy = 0, oz = 0, nx = 1, ny = 0, nz = 0;
    if (jsonToVec3(obj.value(QStringLiteral("origin")), ox, oy, oz)) out.origin = {ox, oy, oz};
    if (jsonToVec3(obj.value(QStringLiteral("normal")), nx, ny, nz)) out.normal = {nx, ny, nz};
    out.mode = static_cast<SubDCore::SymmetryMode>(std::clamp(obj.value(QStringLiteral("mode")).toInt(0), 0, 1));
    if (!readFiniteDouble(obj, QStringLiteral("weldToleranceMm"), out.weldToleranceMm, false, 0.5, errorOut)) return false;
    out.lockG1Tangent = obj.value(QStringLiteral("lockG1Tangent")).toBool(true);
    out.softClampCenterline = obj.value(QStringLiteral("softClampCenterline")).toBool(true);
    return true;
}

void serializeSurfaceRecipes(const SubDSurfaceFeature& subd, QJsonObject& obj)
{
    if (subd.roiOptions().has_value()) {
        obj[QStringLiteral("roiOptions")] = serializeRoiOptions(*subd.roiOptions());
    }
    if (subd.quadRemeshOptions().has_value()) {
        const auto& q = *subd.quadRemeshOptions();
        obj[QStringLiteral("quadRemeshOptions")] = QJsonObject{
            {QStringLiteral("targetFaces"), q.targetFaces},
            {QStringLiteral("creaseAngleDeg"), q.creaseAngleDeg},
            {QStringLiteral("alignToBoundaries"), q.alignToBoundaries},
            {QStringLiteral("pureQuad"), q.pureQuad},
            {QStringLiteral("deterministic"), q.deterministic},
            {QStringLiteral("extrinsic"), q.extrinsic},
            {QStringLiteral("smoothIterations"), q.smoothIterations},
            {QStringLiteral("fillSmallExtractedHoles"), q.fillSmallExtractedHoles},
            {QStringLiteral("maxInternalHoleEdges"), q.maxInternalHoleEdges},
            {QStringLiteral("minCreaseChainEdges"), q.minCreaseChainEdges},
            {QStringLiteral("pruneShortCreaseSpurs"), q.pruneShortCreaseSpurs},
            {QStringLiteral("useSymmetryGuide"), q.useSymmetryGuide},
            {QStringLiteral("symOrigin"), vec3ToJson(q.symOrigin.x(), q.symOrigin.y(), q.symOrigin.z())},
            {QStringLiteral("symNormal"), vec3ToJson(q.symNormal.x(), q.symNormal.y(), q.symNormal.z())}
        };
    }
    if (!subd.keepOutRefs().empty()) {
        QJsonArray koArr;
        for (const auto& k : subd.keepOutRefs()) {
            koArr.append(QJsonObject{
                {QStringLiteral("sourceObjectId"), k.sourceObjectId},
                {QStringLiteral("label"), k.label},
                {QStringLiteral("minClearanceMm"), k.minClearanceMm},
                {QStringLiteral("enabled"), k.enabled}
            });
        }
        obj[QStringLiteral("keepOutRefs")] = koArr;
    }
    if (subd.shrinkWrapOptions().has_value()) {
        const auto& sw = *subd.shrinkWrapOptions();
        QJsonObject swObj{
            {QStringLiteral("maxIterations"), sw.maxIterations},
            {QStringLiteral("samplesPerFaceAxis"), sw.samplesPerFaceAxis},
            {QStringLiteral("maxIsolationLevel"), sw.maxIsolationLevel},
            {QStringLiteral("boundaryMode"), static_cast<int>(sw.boundaryMode)},
            {QStringLiteral("maxNormalAngleDeg"), sw.maxNormalAngleDeg},
            {QStringLiteral("maxSearchDistMm"), sw.maxSearchDistMm},
            {QStringLiteral("holeRimExcludeRadiusMm"), sw.holeRimExcludeRadiusMm},
            {QStringLiteral("wPointToPlane"), sw.wPointToPlane},
            {QStringLiteral("wTangentAnchor"), sw.wTangentAnchor},
            {QStringLiteral("wBoundaryFairing"), sw.wBoundaryFairing},
            {QStringLiteral("wThinPlate"), sw.wThinPlate},
            {QStringLiteral("lmDamping"), sw.lmDamping},
            {QStringLiteral("bakeLevel1Offset"), sw.bakeLevel1Offset},
            {QStringLiteral("level1Iterations"), sw.level1Iterations},
            {QStringLiteral("solverKind"), static_cast<int>(sw.solverKind)},
            {QStringLiteral("interiorHoleRimPoints"), vec3ListToJson(sw.interiorHoleRimPoints)},
            {QStringLiteral("respectPinFreePull"), sw.respectPinFreePull},
            {QStringLiteral("pinWeight"), sw.pinWeight},
            {QStringLiteral("smoothFitRatio"), sw.smoothFitRatio},
            {QStringLiteral("useSymmetryPlane"), sw.useSymmetryPlane},
            {QStringLiteral("symmetryPlane"), serializeSymmetrySpec(sw.symmetryPlane)}
        };
        obj[QStringLiteral("shrinkWrapOptions")] = swObj;
    }
}

bool deserializeSurfaceRecipes(const QJsonObject& fo, SubDSurfaceFeature& subd, QString* errorOut)
{
    if (fo.contains(QStringLiteral("roiOptions"))) {
        SubDCore::SmartRoiOptions roi;
        if (!deserializeRoiOptions(fo.value(QStringLiteral("roiOptions")).toObject(), roi, errorOut)) return false;
        subd.setRoiOptions(roi);
    }
    if (fo.contains(QStringLiteral("quadRemeshOptions"))) {
        const QJsonObject qo = fo.value(QStringLiteral("quadRemeshOptions")).toObject();
        SubDCore::QuadRemeshOptions q;
        q.targetFaces = qo.value(QStringLiteral("targetFaces")).toInt(400);
        if (!readFiniteDouble(qo, QStringLiteral("creaseAngleDeg"), q.creaseAngleDeg, false, 35.0, errorOut)) return false;
        q.alignToBoundaries = qo.value(QStringLiteral("alignToBoundaries")).toBool(true);
        q.pureQuad = qo.value(QStringLiteral("pureQuad")).toBool(true);
        q.deterministic = qo.value(QStringLiteral("deterministic")).toBool(true);
        q.extrinsic = qo.value(QStringLiteral("extrinsic")).toBool(true);
        q.smoothIterations = qo.value(QStringLiteral("smoothIterations")).toInt(0);
        q.fillSmallExtractedHoles = qo.value(QStringLiteral("fillSmallExtractedHoles")).toBool(true);
        q.maxInternalHoleEdges = qo.value(QStringLiteral("maxInternalHoleEdges")).toInt(8);
        q.minCreaseChainEdges = qo.value(QStringLiteral("minCreaseChainEdges")).toInt(3);
        q.pruneShortCreaseSpurs = qo.value(QStringLiteral("pruneShortCreaseSpurs")).toBool(true);
        q.useSymmetryGuide = qo.value(QStringLiteral("useSymmetryGuide")).toBool(false);
        double x = 0, y = 0, z = 0;
        if (jsonToVec3(qo.value(QStringLiteral("symOrigin")), x, y, z)) q.symOrigin = {x, y, z};
        if (jsonToVec3(qo.value(QStringLiteral("symNormal")), x, y, z)) q.symNormal = {x, y, z};
        subd.setQuadRemeshOptions(q);
    }
    if (fo.contains(QStringLiteral("keepOutRefs"))) {
        std::vector<SurfaceKeepOutRef> refs;
        for (const QJsonValue& kv : fo.value(QStringLiteral("keepOutRefs")).toArray()) {
            const QJsonObject ko = kv.toObject();
            SurfaceKeepOutRef r;
            r.sourceObjectId = ko.value(QStringLiteral("sourceObjectId")).toInt(-1);
            r.label = ko.value(QStringLiteral("label")).toString();
            if (!readFiniteDouble(ko, QStringLiteral("minClearanceMm"), r.minClearanceMm, false, 15.0, errorOut)) return false;
            r.enabled = ko.value(QStringLiteral("enabled")).toBool(true);
            refs.push_back(std::move(r));
        }
        subd.setKeepOutRefs(refs);
    }
    if (fo.contains(QStringLiteral("shrinkWrapOptions"))) {
        const QJsonObject so = fo.value(QStringLiteral("shrinkWrapOptions")).toObject();
        SubDCore::ShrinkWrapOptions sw;
        sw.maxIterations = so.value(QStringLiteral("maxIterations")).toInt(5);
        sw.samplesPerFaceAxis = so.value(QStringLiteral("samplesPerFaceAxis")).toInt(3);
        sw.maxIsolationLevel = so.value(QStringLiteral("maxIsolationLevel")).toInt(2);
        sw.boundaryMode = static_cast<SubDCore::BoundaryInterpolation>(std::clamp(so.value(QStringLiteral("boundaryMode")).toInt(1), 0, 1));
        if (!readFiniteDouble(so, QStringLiteral("maxNormalAngleDeg"), sw.maxNormalAngleDeg, false, 60.0, errorOut)) return false;
        if (!readFiniteDouble(so, QStringLiteral("maxSearchDistMm"), sw.maxSearchDistMm, false, 15.0, errorOut)) return false;
        if (!readFiniteDouble(so, QStringLiteral("holeRimExcludeRadiusMm"), sw.holeRimExcludeRadiusMm, false, 1.5, errorOut)) return false;
        if (!readFiniteDouble(so, QStringLiteral("wPointToPlane"), sw.wPointToPlane, false, 1.0, errorOut)) return false;
        if (!readFiniteDouble(so, QStringLiteral("wTangentAnchor"), sw.wTangentAnchor, false, 0.08, errorOut)) return false;
        if (!readFiniteDouble(so, QStringLiteral("wBoundaryFairing"), sw.wBoundaryFairing, false, 0.25, errorOut)) return false;
        if (!readFiniteDouble(so, QStringLiteral("wThinPlate"), sw.wThinPlate, false, 0.04, errorOut)) return false;
        if (!readFiniteDouble(so, QStringLiteral("lmDamping"), sw.lmDamping, false, 1e-3, errorOut)) return false;
        sw.bakeLevel1Offset = so.value(QStringLiteral("bakeLevel1Offset")).toBool(false);
        sw.level1Iterations = so.value(QStringLiteral("level1Iterations")).toInt(5);
        sw.solverKind = static_cast<SubDCore::SparseSolverKind>(std::clamp(so.value(QStringLiteral("solverKind")).toInt(0), 0, 1));
        sw.interiorHoleRimPoints = jsonToVec3List(so.value(QStringLiteral("interiorHoleRimPoints")).toArray());
        sw.respectPinFreePull = so.value(QStringLiteral("respectPinFreePull")).toBool(true);
        if (!readFiniteDouble(so, QStringLiteral("pinWeight"), sw.pinWeight, false, 2.0, errorOut)) return false;
        if (!readFiniteDouble(so, QStringLiteral("smoothFitRatio"), sw.smoothFitRatio, false, -1.0, errorOut)) return false;
        sw.useSymmetryPlane = so.value(QStringLiteral("useSymmetryPlane")).toBool(false);
        if (so.contains(QStringLiteral("symmetryPlane"))) {
            if (!deserializeSymmetrySpec(so.value(QStringLiteral("symmetryPlane")).toObject(), sw.symmetryPlane, errorOut)) return false;
        }
        subd.setShrinkWrapOptions(sw);
    }
    return true;
}

} // namespace TubeCAD::Model::detail
