// libs/TubeCAD.Workspace/src/SandboxRpcSurfaceWave2Tools.cpp
// Layer 2 Surface/Sub-D Wave 2 RPC diagnostic tools & 11 domainOpSchemas (0% VTK/QtGui, WASM-safe).
#include "SandboxRpcSurfaceWave2Tools.h"
#include "WorkspaceSurfaceDomainOps.h"
#include "WorkspaceSurfaceWave2Ops.h"

#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/SubDDimensionSolver.h>
#include <TubeCAD/SubDCore/SubDMultiResLod.h>
#include <TubeCAD/SubDCore/SubDPowerShellOps.h>

#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr int kRpcInvalidParams = -32602;
double r4(double v) noexcept { return std::isfinite(v) ? (std::round(v * 1e4) / 1e4) : 0.0; }

int parseOptFeatId(const QJsonObject& params)
{
    const QJsonValue v = params.contains(QStringLiteral("featureId"))
        ? params.value(QStringLiteral("featureId")) : params.value(QStringLiteral("feature"));
    if (v.isDouble()) return v.toInt(-1);
    if (v.isString()) {
        QString s = v.toString().trimmed();
        if (s.startsWith(QLatin1String("Feature_"), Qt::CaseInsensitive)) s = s.mid(8);
        else if (s.startsWith(QLatin1String("SURF"), Qt::CaseInsensitive)) s = s.mid(4);
        else if (s.startsWith(QLatin1Char('B'), Qt::CaseInsensitive)) s = s.mid(1);
        bool ok = false;
        const int id = s.toInt(&ok);
        return ok ? id : -1;
    }
    return -1;
}

std::vector<const Model::SubDSurfaceFeature*> collectSubDTargets(
    const CadWorkspaceDocument& ws, int reqId, int* outRpcErr, QString* outAppCode, QString* outMsg)
{
    std::vector<const Model::SubDSurfaceFeature*> out;
    const auto& doc = ws.partDocument();
    if (reqId > 0) {
        if (const auto* sf = dynamic_cast<const Model::SubDSurfaceFeature*>(doc.feature(reqId))) { out.push_back(sf); return out; }
        if (const auto* br = doc.bodyRegistry().findBody(reqId)) {
            if (const auto* sf = dynamic_cast<const Model::SubDSurfaceFeature*>(doc.feature(br->sourceFeatureId))) { out.push_back(sf); return out; }
        }
        if (outAppCode) *outAppCode = QStringLiteral("ERR_SURFACE_FEATURE_NOT_FOUND");
        if (outRpcErr) *outRpcErr = kRpcInvalidParams;
        if (outMsg) *outMsg = QStringLiteral("ERR_SURFACE_FEATURE_NOT_FOUND: Feature %1 not found.").arg(reqId);
        return {};
    }
    for (const auto* f : doc.features()) {
        if (const auto* sf = dynamic_cast<const Model::SubDSurfaceFeature*>(f)) {
            if (!sf->isSuppressed() && !doc.isFeatureRolledBack(sf->id())) out.push_back(sf);
        }
    }
    return out;
}

} // namespace

void appendSurfaceWave2ToolsListJson(QJsonArray& ioTools)
{
    auto mk = [](const char* name, const char* desc) {
        return QJsonObject{
            {QStringLiteral("name"), QLatin1String(name)},
            {QStringLiteral("description"), QLatin1String(desc)},
            {QStringLiteral("inputSchema"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}}}
        };
    };
    ioTools.append(mk("cad.surface_lod_info",
                      "Inspect Multi-Res Local-Frame Darboux LOD (L0/L1/L2) quad counts, sparse deltas, and Web Lite 2,000q soft budget."));
    ioTools.append(mk("cad.surface_dimension_check",
                      "Evaluate Dimension-Driven Sub-D parametric constraints and report max distance/angle residuals and conflict IDs."));
    ioTools.append(mk("cad.surface_curve3d_info",
                      "Inspect SubD3DCurveFeature C2 cubic B-Spline wires (validity, length, max deviation <= 0.01 mm, sharp corners)."));
    ioTools.append(mk("cad.surface_power_shell_check",
                      "Run Power Shell 5.0 diagnostic (variable region thicknesses, pierced open faces, relief count, OuterSkin drift <= 0.02 mm)."));
    ioTools.append(mk("cad.surface_get_cage",
                      "Read evaluated Sub-D control cage (vertices, faces, edgeCreases, pinnedVertices, faceRegions, optional per-vertex deviation map) without mutating Undo."));
}

void appendSurfaceWave2DomainOpSchemasJson(QJsonArray& ioSchemas)
{
    auto opObj = [](const char* id, const char* label, const QJsonArray& fields) {
        return QJsonObject{
            {QStringLiteral("domainTypeId"), QLatin1String(id)},
            {QStringLiteral("displayName"), QLatin1String(label)},
            {QStringLiteral("tab"), QStringLiteral("Surface")},
            {QStringLiteral("parameters"), fields}
        };
    };
    auto pf = [](const char* k, const char* lbl, const char* kind, const QJsonValue& dv) {
        return QJsonObject{
            {QStringLiteral("key"), QLatin1String(k)},
            {QStringLiteral("displayLabel"), QLatin1String(lbl)},
            {QStringLiteral("kind"), QLatin1String(kind)},
            {QStringLiteral("defaultVal"), dv}
        };
    };
    ioSchemas.append(opObj("surface.subd_torus", "Sub-D Torus", {pf("majorRadiusMm","Major R","LengthMm",40.0), pf("minorRadiusMm","Minor r","LengthMm",12.0), pf("majorSegs","Major Segs","Integer",16), pf("minorSegs","Minor Segs","Integer",10)}));
    ioSchemas.append(opObj("surface.subd_cone", "Sub-D Cone / Frustum", {pf("bottomRadiusMm","Bottom R","LengthMm",25.0), pf("topRadiusMm","Top R","LengthMm",0.0), pf("heightMm","Height","LengthMm",50.0), pf("pureQuadCap","Pure Quad Cap","Boolean",true)}));
    ioSchemas.append(opObj("surface.subd_draw_on_plane", "Sub-D Draw on Plane", {pf("mode","Mode","EnumChoice","PolygonGridFill"), pf("nx","NX","Integer",4), pf("ny","NY","Integer",4)}));
    ioSchemas.append(opObj("surface.subd_align_geom", "Sub-D Geometric Alignment", {pf("mode","Mode","EnumChoice","Collinear"), pf("equalLengthMode","Equal Mode","EnumChoice","Mean"), pf("respectPinned","Respect Pin","Boolean",true)}));
    ioSchemas.append(opObj("surface.subd_deform", "Sub-D Deformer", {pf("mode","Deformer","EnumChoice","Bend"), pf("angleDeg","Angle","AngleDeg",90.0), pf("startScale","Start Scale","LengthMm",1.0), pf("endScale","End Scale","LengthMm",0.6)}));
    ioSchemas.append(opObj("surface.subd_quadize", "Sub-D Quadize", {pf("allowBreakHardCreases","Break Creases","Boolean",false), pf("maxDihedralAngleDeg","Max Dihedral","AngleDeg",45.0)}));
    ioSchemas.append(opObj("surface.subd_multires_lod", "Sub-D Multi-Res LOD", {pf("action","Action","EnumChoice","SetLevel"), pf("level","Level","Integer",1), pf("maxQuadBudget","Max Quads","Integer",8000)}));
    ioSchemas.append(opObj("surface.subd_g2_match", "Sub-D G2 Curvature Match", {pf("g0TolMm","G0 Tol","LengthMm",0.05), pf("g1TolDeg","G1 Tol","AngleDeg",0.5), pf("g2RelTol","G2 Rel Tol","LengthMm",0.05)}));
    ioSchemas.append(opObj("surface.subd_3d_curve", "Sub-D Extract 3D Curve", {pf("selectionMode","Edges","EnumChoice","Explicit"), pf("samplesPerEdge","Samples","Integer",9), pf("sharpBreakDeg","Sharp Break","AngleDeg",35.0)}));
    ioSchemas.append(opObj("surface.subd_power_shell", "Sub-D Power Shell 5.0", {pf("thicknessMm","Base T","LengthMm",2.5), pf("inward","Inward","Boolean",true), pf("maxTransitionSlopeMmPerEdge","Max Slope","LengthMm",0.50), pf("enableLocalPinchRelief","Pinch Relief","Boolean",true)}));
    ioSchemas.append(opObj("surface.subd_dimension_solve", "Dimension-Driven Sub-D", {pf("enabled","Enabled","Boolean",true), pf("distTolMm","Dist Tol","LengthMm",0.01), pf("angleTolDeg","Angle Tol","AngleDeg",0.05)}));
    ioSchemas.append(opObj("surface.subd_cage_edit", "Interactive Sub-D Cage Edit", {pf("action","Action","EnumChoice","MoveVertices"), pf("useActiveLod","Use LOD","Boolean",true), pf("extrudeDistanceMm","Extrude","LengthMm",10.0), pf("regionId","Region","Integer",0)}));
}

QJsonObject dispatchSandboxSurfaceWave2ToolRpc(
    const CadWorkspaceDocument& ws,
    const QString& method,
    const QJsonObject& params,
    bool* outHandled,
    int* outRpcErrorCode,
    QString* outAppErrorCode,
    QString* outErrorMsg)
{
    if (outHandled) *outHandled = true;

    // 1. cad.surface_lod_info
    if (method == QLatin1String("cad.surface_lod_info")) {
        const auto targets = collectSubDTargets(ws, parseOptFeatId(params), outRpcErrorCode, outAppErrorCode, outErrorMsg);
        if (outRpcErrorCode && *outRpcErrorCode != 0) return {};
        QJsonArray arr;
        int maxActiveLvl = 0;
        int totalDeltas = 0;
        bool anyWebLiteSoftWarn = false;
        for (const auto* sf : targets) {
            const auto& lodOpt = sf->wave2Ext().multiResLod;
            const int activeLvl = lodOpt.has_value() ? lodOpt->activeEditLevel : 0;
            const int baseQuads = static_cast<int>(sf->cage().faceCount());
            const int predL1 = static_cast<int>(SubDCore::SubDMultiResLod::predictFaceCount(sf->cage(), 1));
            const int predL2 = static_cast<int>(SubDCore::SubDMultiResLod::predictFaceCount(sf->cage(), 2));
            int deltaCount = 0;
            if (lodOpt.has_value()) {
                for (const auto& lv : lodOpt->levels) deltaCount += static_cast<int>(lv.sparseDeltas.size());
            }
            const bool softWarn = (activeLvl >= 2 && predL2 > 2000);
            if (softWarn) anyWebLiteSoftWarn = true;
            maxActiveLvl = std::max(maxActiveLvl, activeLvl);
            totalDeltas += deltaCount;
            arr.append(QJsonObject{
                {QStringLiteral("featureId"), sf->id()}, {QStringLiteral("name"), sf->name()},
                {QStringLiteral("hasLod"), lodOpt.has_value()}, {QStringLiteral("activeEditLevel"), activeLvl},
                {QStringLiteral("baseQuadCount"), baseQuads}, {QStringLiteral("predictedL1Quads"), predL1},
                {QStringLiteral("predictedL2Quads"), predL2}, {QStringLiteral("storedDeltaCount"), deltaCount},
                {QStringLiteral("webLiteSoftBudgetExceeded"), softWarn}
            });
        }
        return QJsonObject{
            {QStringLiteral("ok"), true}, {QStringLiteral("featureCount"), static_cast<int>(targets.size())},
            {QStringLiteral("maxActiveEditLevel"), maxActiveLvl}, {QStringLiteral("totalStoredDeltaCount"), totalDeltas},
            {QStringLiteral("webLiteSoftBudgetExceeded"), anyWebLiteSoftWarn}, {QStringLiteral("features"), arr}
        };
    }

    // 2. cad.surface_dimension_check
    if (method == QLatin1String("cad.surface_dimension_check")) {
        const auto targets = collectSubDTargets(ws, parseOptFeatId(params), outRpcErrorCode, outAppErrorCode, outErrorMsg);
        if (outRpcErrorCode && *outRpcErrorCode != 0) return {};
        bool allOk = true;
        double maxDist = 0.0, maxAng = 0.0;
        int totalCons = 0;
        QJsonArray arr;
        for (const auto* sf : targets) {
            const auto& ext = sf->wave2Ext();
            if (!ext.dimensionsEnabled || ext.dimensionConstraints.empty()) {
                arr.append(QJsonObject{{QStringLiteral("featureId"), sf->id()}, {QStringLiteral("enabled"), false}, {QStringLiteral("constraintCount"), 0}, {QStringLiteral("ok"), true}});
                continue;
            }
            SubDCore::SubDDimensionSolveOptions dOpts = ext.dimensionSolveOptions;
            if (!dOpts.useSymmetryPlane && sf->symmetryPlane().has_value()) { dOpts.useSymmetryPlane = true; dOpts.symmetryPlane = *sf->symmetryPlane(); }
            const auto res = SubDCore::SubDDimensionSolver::solve(sf->cage(), ext.dimensionConstraints, dOpts);
            if (!res.ok) allOk = false;
            maxDist = std::max(maxDist, res.maxDistResidualMm);
            maxAng = std::max(maxAng, res.maxAngleResidualDeg);
            totalCons += static_cast<int>(ext.dimensionConstraints.size());
            QJsonArray conf;
            for (int cid : res.conflictingConstraintIds) conf.append(cid);
            arr.append(QJsonObject{
                {QStringLiteral("featureId"), sf->id()}, {QStringLiteral("enabled"), true},
                {QStringLiteral("ok"), res.ok}, {QStringLiteral("constraintCount"), static_cast<int>(ext.dimensionConstraints.size())},
                {QStringLiteral("maxDistResidualMm"), r4(res.maxDistResidualMm)},
                {QStringLiteral("maxAngleResidualDeg"), r4(res.maxAngleResidualDeg)},
                {QStringLiteral("diagnosticCode"), QString::fromStdString(res.diagnosticCode)},
                {QStringLiteral("conflictingConstraintIds"), conf}
            });
        }
        return QJsonObject{
            {QStringLiteral("ok"), allOk}, {QStringLiteral("featureCount"), static_cast<int>(targets.size())},
            {QStringLiteral("totalConstraintCount"), totalCons}, {QStringLiteral("maxDistResidualMm"), r4(maxDist)},
            {QStringLiteral("maxAngleResidualDeg"), r4(maxAng)}, {QStringLiteral("features"), arr}
        };
    }

    // 3. cad.surface_curve3d_info
    if (method == QLatin1String("cad.surface_curve3d_info")) {
        const int reqId = parseOptFeatId(params);
        const auto& doc = ws.partDocument();
        QJsonArray arr;
        bool allValid = true;
        double maxDev = 0.0, totalLen = 0.0;
        for (const auto* f : doc.features()) {
            const auto* crv = dynamic_cast<const Model::SubD3DCurveFeature*>(f);
            if (!crv || crv->isSuppressed() || doc.isFeatureRolledBack(crv->id())) continue;
            if (reqId > 0 && crv->id() != reqId) continue;
            if (!crv->isValid() || !crv->hasShape()) allValid = false;
            maxDev = std::max(maxDev, crv->maxDeviationMm());
            totalLen += crv->totalLengthMm();
            arr.append(QJsonObject{
                {QStringLiteral("featureId"), crv->id()}, {QStringLiteral("name"), crv->name()},
                {QStringLiteral("sourceFeatureId"), crv->sourceFeature() ? crv->sourceFeature()->id() : -1},
                {QStringLiteral("isValid"), crv->isValid()}, {QStringLiteral("isClosed"), crv->isClosed()},
                {QStringLiteral("edgeCount"), crv->edgeCount()}, {QStringLiteral("totalLengthMm"), r4(crv->totalLengthMm())},
                {QStringLiteral("maxDeviationMm"), r4(crv->maxDeviationMm())},
                {QStringLiteral("sharpCornerCount"), static_cast<int>(crv->sharpCornerPoints3D().size())}
            });
        }
        if (reqId > 0 && arr.isEmpty()) {
            if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_SURFACE_FEATURE_NOT_FOUND");
            if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
            if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_SURFACE_FEATURE_NOT_FOUND: SubD3DCurveFeature %1 not found.").arg(reqId);
            return {};
        }
        return QJsonObject{
            {QStringLiteral("ok"), allValid}, {QStringLiteral("curveCount"), arr.size()},
            {QStringLiteral("totalLengthMm"), r4(totalLen)}, {QStringLiteral("maxDeviationMm"), r4(maxDev)},
            {QStringLiteral("curves"), arr}
        };
    }

    // 4. cad.surface_power_shell_check
    if (method == QLatin1String("cad.surface_power_shell_check")) {
        const auto targets = collectSubDTargets(ws, parseOptFeatId(params), outRpcErrorCode, outAppErrorCode, outErrorMsg);
        if (outRpcErrorCode && *outRpcErrorCode != 0) return {};
        bool allOk = true;
        int totalPierced = 0, totalRelieved = 0;
        double maxDrift = 0.0, maxSlope = 0.0;
        QJsonArray arr;
        for (const auto* sf : targets) {
            SubDCore::PowerShellOptions ps = sf->wave2Ext().powerShellOptions.value_or(SubDCore::PowerShellOptions{});
            if (!sf->wave2Ext().powerShellOptions.has_value()) ps.baseOptions = sf->thickenOptions();
            const auto res = SubDCore::SubDPowerShellOps::shell(effectiveSubDCageForQuery(*sf), ps);
            if (!res.thicken.ok) allOk = false;
            totalPierced += res.piercedFaceCount;
            totalRelieved += res.relievedVertexCount;
            maxDrift = std::max(maxDrift, res.maxOuterSkinDriftMm);
            maxSlope = std::max(maxSlope, res.maxTransitionSlopeMeasuredMm);
            QJsonObject regMeans;
            for (const auto& kv : res.meanThicknessByRegionMm) regMeans[QString::number(kv.first)] = r4(kv.second);
            arr.append(QJsonObject{
                {QStringLiteral("featureId"), sf->id()}, {QStringLiteral("ok"), res.thicken.ok},
                {QStringLiteral("piercedFaceCount"), res.piercedFaceCount},
                {QStringLiteral("relievedVertexCount"), res.relievedVertexCount},
                {QStringLiteral("maxOuterSkinDriftMm"), r4(res.maxOuterSkinDriftMm)},
                {QStringLiteral("maxTransitionSlopeMeasuredMm"), r4(res.maxTransitionSlopeMeasuredMm)},
                {QStringLiteral("minMeasuredThicknessMm"), r4(res.thicken.minMeasuredThicknessMm)},
                {QStringLiteral("meanMeasuredThicknessMm"), r4(res.thicken.meanMeasuredThicknessMm)},
                {QStringLiteral("maxMeasuredThicknessMm"), r4(res.thicken.maxMeasuredThicknessMm)},
                {QStringLiteral("warnClamped"), res.thicken.warnClamped},
                {QStringLiteral("meanThicknessByRegionMm"), regMeans}
            });
        }
        return QJsonObject{
            {QStringLiteral("ok"), allOk}, {QStringLiteral("featureCount"), static_cast<int>(targets.size())},
            {QStringLiteral("piercedFaceCount"), totalPierced}, {QStringLiteral("relievedVertexCount"), totalRelieved},
            {QStringLiteral("maxOuterSkinDriftMm"), r4(maxDrift)}, {QStringLiteral("maxTransitionSlopeMeasuredMm"), r4(maxSlope)},
            {QStringLiteral("features"), arr}
        };
    }

    if (outHandled) *outHandled = false;
    return {};
}

} // namespace TubeCAD::Workspace::detail
