// libs/TubeCAD.Workspace/src/SandboxRpcSurfaceTools.cpp
// Layer 2 Surface/Sub-D Wave 1 RPC tools (Keep-Out, Deviation Map, Thicken Check, STEP Export) & catalogs.
#include "SandboxRpcSurfaceTools.h"
#include "SandboxRpcSurfaceWave2Tools.h"
#include "WorkspaceSurfaceDomainOps.h"

#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/SubDCore/KeepOutClearanceEngine.h>
#include <TubeCAD/SubDCore/ShrinkWrapSolver.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SubDCore/SubDFastTessellator.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>
#include <TubeCAD/Workspace/TcmsFormatV1.h>

#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr int kRpcInvalidParams = -32602;
constexpr int kRpcApplicationError = -32000;

double round4(double v) noexcept { return std::isfinite(v) ? (std::round(v * 1e4) / 1e4) : 0.0; }

int parseOptionalFeatureId(const QJsonObject& params)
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

std::vector<const Model::SubDSurfaceFeature*> collectTargetSubDFeatures(
    const CadWorkspaceDocument& ws,
    int requestedId,
    int* outRpcErrorCode,
    QString* outAppErrorCode,
    QString* outErrorMsg)
{
    std::vector<const Model::SubDSurfaceFeature*> out;
    const auto& doc = ws.partDocument();
    if (requestedId > 0) {
        if (const auto* sf = dynamic_cast<const Model::SubDSurfaceFeature*>(doc.feature(requestedId))) {
            out.push_back(sf);
            return out;
        }
        if (const auto* br = doc.bodyRegistry().findBody(requestedId)) {
            if (const auto* sf = dynamic_cast<const Model::SubDSurfaceFeature*>(doc.feature(br->sourceFeatureId))) {
                out.push_back(sf);
                return out;
            }
        }
        if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_SURFACE_FEATURE_NOT_FOUND");
        if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
        if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_SURFACE_FEATURE_NOT_FOUND: Feature %1 not found.").arg(requestedId);
        return {};
    }
    for (const auto* f : doc.features()) {
        if (const auto* sf = dynamic_cast<const Model::SubDSurfaceFeature*>(f)) {
            if (!sf->isSuppressed() && !doc.isFeatureRolledBack(sf->id())) out.push_back(sf);
        }
    }
    return out;
}

int countQuasiUniformSixPoleEdgesInStep(const QByteArray& stepBytes)
{
    int count = 0;
    QString text = QString::fromLatin1(stepBytes);
    text.replace(QLatin1Char('\r'), QLatin1Char(' '));
    text.replace(QLatin1Char('\n'), QLatin1Char(' '));
    const QStringList stmts = text.split(QLatin1Char(';'));
    for (const QString& stmt : stmts) {
        if (!stmt.contains(QLatin1String("B_SPLINE_CURVE_WITH_KNOTS")) ||
            !stmt.contains(QLatin1String(".QUASI_UNIFORM_KNOTS."))) {
            continue;
        }
        const int keyPos = stmt.indexOf(QLatin1String("B_SPLINE_CURVE_WITH_KNOTS"));
        const int firstParen = stmt.indexOf(QLatin1Char('('), keyPos);
        const int poleStart = (firstParen >= 0) ? stmt.indexOf(QLatin1Char('('), firstParen + 1) : -1;
        const int poleEnd = (poleStart >= 0) ? stmt.indexOf(QLatin1Char(')'), poleStart + 1) : -1;
        if (poleStart >= 0 && poleEnd > poleStart) {
            const QString poles = stmt.mid(poleStart + 1, poleEnd - poleStart - 1);
            if (poles.count(QLatin1Char('#')) == 6) ++count;
        }
    }
    return count;
}

} // namespace

QJsonArray buildSurfaceToolsListJson()
{
    auto makeTool = [](const QString& name, const QString& desc) {
        return QJsonObject{
            {QStringLiteral("name"), name},
            {QStringLiteral("description"), desc},
            {QStringLiteral("inputSchema"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}}}
        };
    };
    QJsonArray tools{
        makeTool(QStringLiteral("cad.surface_keepout_check"),
                 QStringLiteral("Check effective clearance c_eff = d_signed - t_inward of Sub-D fairing(s) against Keep-Out solids, tubes, scans and 4-wheel arch envelopes.")),
        makeTool(QStringLiteral("cad.surface_deviation_map"),
                 QStringLiteral("Compute signed surface-to-scan deviation statistics (RMS, P95, P99, Max mm) for Sub-D fairing feature(s).")),
        makeTool(QStringLiteral("cad.surface_thicken_check"),
                 QStringLiteral("Run SubDCageThickener diagnostic check (min/mean/max thickness mm, WARN_THICKEN_CLAMPED vertices) on Sub-D fairing(s).")),
        makeTool(QStringLiteral("cad.surface_export_step"),
                 QStringLiteral("Export PartDocument Sub-D solid/surface bodies to STEP AP214/AP203 with Q3 allowSurfaceShells guard, TCEX_STEP binary attachment, and 0 6-pole knot check."))
    };
    appendSurfaceWave2ToolsListJson(tools);
    return tools;
}

QJsonArray buildSurfaceDomainOpSchemasJson()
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
    QJsonArray schemas{
        opObj("surface.subd_primitive", "Sub-D Primitive", {pf("primitiveKind","Kind","EnumChoice","CurvedPatch"), pf("sizeXMm","X","LengthMm",200.0), pf("sizeYMm","Y","LengthMm",150.0), pf("nx","NX","Integer",6), pf("ny","NY","Integer",6), pf("bulgeMm","Bulge","LengthMm",18.0)}),
        opObj("surface.subd_loft", "Sub-D Loft", {pf("uSpans","U Spans","Integer",12), pf("vSpansPerSeg","V Spans","Integer",2), pf("closedLoop","Closed","Boolean",false)}),
        opObj("surface.subd_offset_wrap", "Sub-D Offset Wrap", {pf("offsetMm","Offset","LengthMm",12.0), pf("targetQuads","Quads","Integer",120), pf("coverage","Coverage","EnumChoice","FullWrap")}),
        opObj("surface.scan_smart_roi", "Scan Smart ROI", {pf("mode","Mode","EnumChoice","Box"), pf("preserveHoles","Keep Holes","Boolean",true)}),
        opObj("surface.auto_quad_wrap", "Auto Quad Wrap", {pf("targetFaces","Target Quads","Integer",300), pf("creaseAngleDeg","Crease","AngleDeg",35.0), pf("pureQuad","Pure Quad","Boolean",true)}),
        opObj("surface.crease_edges", "Sub-D Crease Edges", {pf("selectionMode","Edges","EnumChoice","Boundary"), pf("creasePercent","Sharp %","LengthMm",80.0), pf("autoFadeDartTips","Fade Darts","Boolean",true)}),
        opObj("surface.live_symmetry", "Live Symmetry Plane", {pf("planeName","Plane","EnumChoice","YZ"), pf("mode","Mode","EnumChoice","MirrorDuplicate"), pf("weldToleranceMm","Weld Tol","LengthMm",0.5)}),
        opObj("surface.flatten_pad", "Flatten Mounting Pad", {pf("mode","Plane","EnumChoice","BestFit"), pf("regionRadiusMm","Radius","LengthMm",35.0), pf("tagAsSubDFlatPad","Tag FlatPad","Boolean",true)}),
        opObj("surface.keepout_guard", "Keep-Out Clearance Guard", {pf("minClearanceMm","Min Clr","LengthMm",15.0), pf("includeAllTubes","Tubes","Boolean",true), pf("includeScan","Scan","Boolean",false)}),
        opObj("surface.wheel_arch_envelopes", "4-Wheel Arch Envelopes", {pf("tireOdMm","Tire OD","LengthMm",680.0), pf("tireWidthMm","Width","LengthMm",245.0), pf("bumpMm","Bump","LengthMm",90.0), pf("frontSteerDeg","Steer","AngleDeg",35.0)}),
        opObj("surface.auto_push_out", "Auto Push-Out Clearance", {pf("minClearanceMm","Min Clr","LengthMm",15.0), pf("smoothWeight","Smooth","LengthMm",0.15), pf("maxIterations","Iters","Integer",12)}),
        opObj("surface.shrink_wrap", "Shrink Wrap to Scan", {pf("level","Level","EnumChoice","L0"), pf("maxIterations","Iters","Integer",5), pf("samplesPerFaceAxis","Samples","Integer",3)}),
        opObj("surface.subd_thicken", "Diagnostic Sub-D Thicken", {pf("thicknessMm","Wall T","LengthMm",2.5), pf("inward","Inward","Boolean",true), pf("rimProfile","Rim","EnumChoice","SoftBevel"), pf("preset","Preset","EnumChoice","Normal")}),
        opObj("surface.overbuild_trim", "Overbuild & Trim", {pf("projectionMode","Proj","EnumChoice","Bidirectional"), pf("trimAction","Action","EnumChoice","KeepSelected")}),
        opObj("surface.split_panels", "Split Panels + Gap", {pf("panelGapMm","Gap","LengthMm",4.0), pf("cornerJoinStyle","Corner","EnumChoice","Round")}),
        opObj("surface.fairing_boss", "Fairing Mounting Boss", {pf("bossDiameterMm","Dia","LengthMm",12.0), pf("upToBodyEmbedMm","Embed","LengthMm",0.40), pf("draftAngleDeg","Draft","AngleDeg",1.5), pf("enforceOuterSkinUntouched","Guard Outer","Boolean",true)})
    };
    appendSurfaceWave2DomainOpSchemasJson(schemas);
    return schemas;
}

QJsonObject dispatchSandboxSurfaceToolRpc(
    const CadWorkspaceDocument& ws,
    const QString& method,
    const QJsonObject& params,
    bool hostFsRestricted,
    const std::function<bool(const QString&, QString*)>& hostPathValidator,
    const std::function<QString(const QString&)>& hostPathResolver,
    std::uint64_t rpcRequestId,
    QByteArray* outPendingBinary,
    bool* outHandled,
    int* outRpcErrorCode,
    QString* outAppErrorCode,
    QString* outErrorMsg)
{
    if (outHandled) *outHandled = true;

    // 1. cad.surface_keepout_check
    if (method == QLatin1String("cad.surface_keepout_check")) {
        const auto targets = collectTargetSubDFeatures(
            ws, parseOptionalFeatureId(params), outRpcErrorCode, outAppErrorCode, outErrorMsg);
        if (outRpcErrorCode && *outRpcErrorCode != 0) return {};

        bool allClear = true;
        double globalMinClr = 1e9;
        int totalViolations = 0;
        QJsonArray diagCodes;
        QJsonArray featArr;

        for (const auto* sf : targets) {
            double defMinClr = 15.0;
            std::vector<SubDCore::WheelArchEnvelope> waEnvs;
            const auto sources = collectSurfaceKeepOutSources(ws, *sf, defMinClr, waEnvs);
            const double minClr = params.contains(QStringLiteral("minClearanceMm"))
                ? params.value(QStringLiteral("minClearanceMm")).toDouble(defMinClr) : defMinClr;

            QJsonObject fo{
                {QStringLiteral("featureId"), sf->id()},
                {QStringLiteral("name"), sf->name()},
                {QStringLiteral("keepOutRefCount"), static_cast<int>(sf->keepOutRefs().size())},
                {QStringLiteral("hasWheelArch"), sf->wheelArchParams().has_value()},
                {QStringLiteral("minRequiredClearanceMm"), round4(minClr)}
            };

            if (sources.empty() && waEnvs.empty()) {
                fo[QStringLiteral("checked")] = false;
                fo[QStringLiteral("allClear")] = true;
                fo[QStringLiteral("violatingVertexCount")] = 0;
                featArr.append(fo);
                continue;
            }

            SubDCore::KeepOutClearanceEngine eng;
            if (!eng.buildUnifiedBvh(sources, waEnvs)) {
                fo[QStringLiteral("checked")] = false;
                fo[QStringLiteral("allClear")] = false;
                allClear = false;
                featArr.append(fo);
                continue;
            }
            SubDCore::KeepOutQueryOptions qOpts;
            qOpts.minClearanceMm = std::max(0.0, minClr);
            qOpts.includeThickness = sf->thickenEnabled() && !sf->keepOpenShell();
            qOpts.inwardThicknessMm = qOpts.includeThickness ? sf->thickenOptions().thicknessMm : 0.0;
            const auto qRes = eng.queryClearance(effectiveSubDCageForQuery(*sf), qOpts);

            const bool collision = qRes.ok && qRes.minEffectiveClearanceMm < 0.0;
            const bool warn = qRes.ok && qRes.warnKeepOutClearance;
            const bool fClear = qRes.ok && !collision && !warn;
            if (!fClear) allClear = false;
            if (qRes.ok) globalMinClr = std::min(globalMinClr, qRes.minEffectiveClearanceMm);
            totalViolations += static_cast<int>(qRes.violatingVertices.size());

            QString dCode;
            if (collision) dCode = QStringLiteral("ERR_KEEPOUT_COLLISION");
            else if (warn) dCode = QStringLiteral("WARN_KEEPOUT_CLEARANCE");
            if (!dCode.isEmpty()) diagCodes.append(dCode);

            fo[QStringLiteral("checked")] = true;
            fo[QStringLiteral("allClear")] = fClear;
            fo[QStringLiteral("minEffectiveClearanceMm")] = round4(qRes.minEffectiveClearanceMm);
            fo[QStringLiteral("violatingVertexCount")] = static_cast<int>(qRes.violatingVertices.size());
            fo[QStringLiteral("diagnosticCode")] = dCode;
            fo[QStringLiteral("queryTimeMs")] = round4(qRes.queryTimeMs);
            featArr.append(fo);
        }

        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("featureCount"), static_cast<int>(targets.size())},
            {QStringLiteral("allClear"), allClear},
            {QStringLiteral("minEffectiveClearanceMm"), globalMinClr > 1e8 ? 0.0 : round4(globalMinClr)},
            {QStringLiteral("violatingVertexCount"), totalViolations},
            {QStringLiteral("diagnosticCodes"), diagCodes},
            {QStringLiteral("features"), featArr}
        };
    }

    // 2. cad.surface_deviation_map
    if (method == QLatin1String("cad.surface_deviation_map")) {
        const auto targets = collectTargetSubDFeatures(
            ws, parseOptionalFeatureId(params), outRpcErrorCode, outAppErrorCode, outErrorMsg);
        if (outRpcErrorCode && *outRpcErrorCode != 0) return {};

        Model::ParamBag bvhBag;
        if (params.contains(QStringLiteral("syntheticPreset"))) {
            bvhBag.setString(QStringLiteral("syntheticPreset"), params.value(QStringLiteral("syntheticPreset")).toString());
        }
        if (params.contains(QStringLiteral("sizeXMm"))) bvhBag.setLength(QStringLiteral("sizeXMm"), params.value(QStringLiteral("sizeXMm")).toDouble(240.0));
        if (params.contains(QStringLiteral("sizeYMm"))) bvhBag.setLength(QStringLiteral("sizeYMm"), params.value(QStringLiteral("sizeYMm")).toDouble(180.0));
        if (params.contains(QStringLiteral("bulgeMm"))) bvhBag.setLength(QStringLiteral("bulgeMm"), params.value(QStringLiteral("bulgeMm")).toDouble(22.0));
        auto targetBvh = buildOrFetchSurfaceTargetBvh(ws, bvhBag);

        double maxRms = 0.0, maxP95 = 0.0, maxP99 = 0.0, maxAbs = 0.0;
        int totalSamples = 0;
        QJsonArray featArr;

        for (const auto* sf : targets) {
            SubDCore::SubDFastTessellator tess;
            SubDCore::FastTessOptions tOpts;
            tOpts.samplesPerFaceAxis = std::clamp(params.value(QStringLiteral("samplesPerFaceAxis")).toInt(3), 2, 5);
            double rms = 0.0, p95 = 0.0, p99 = 0.0, mx = 0.0;
            int validN = 0;
            const SubDCore::SubDCage effCage = effectiveSubDCageForQuery(*sf);
            if (targetBvh && !effCage.empty() && tess.initialize(effCage, tOpts) && tess.updatePositions(effCage.vertices())) {
                const auto& mesh = tess.mesh();
                std::vector<double> absDists;
                absDists.reserve(mesh.positions.size());
                double sumSq = 0.0;
                for (size_t vi = 0; vi < mesh.positions.size(); ++vi) {
                    Scan::ClosestPointHit hit;
                    if (!targetBvh->closestPoint(mesh.positions[vi], hit)) continue;
                    const double d = std::abs(hit.distance);
                    if (!std::isfinite(d)) continue;
                    absDists.push_back(d);
                    sumSq += d * d;
                    mx = std::max(mx, d);
                }
                validN = static_cast<int>(absDists.size());
                if (validN > 0) {
                    std::sort(absDists.begin(), absDists.end());
                    rms = std::sqrt(sumSq / static_cast<double>(validN));
                    p95 = absDists[static_cast<size_t>(std::min<int>(validN - 1, static_cast<int>(0.95 * (validN - 1))))];
                    p99 = absDists[static_cast<size_t>(std::min<int>(validN - 1, static_cast<int>(0.99 * (validN - 1))))];
                }
            }
            maxRms = std::max(maxRms, rms);
            maxP95 = std::max(maxP95, p95);
            maxP99 = std::max(maxP99, p99);
            maxAbs = std::max(maxAbs, mx);
            totalSamples += validN;
            featArr.append(QJsonObject{
                {QStringLiteral("featureId"), sf->id()},
                {QStringLiteral("name"), sf->name()},
                {QStringLiteral("rmsMm"), round4(rms)},
                {QStringLiteral("p95Mm"), round4(p95)},
                {QStringLiteral("p99Mm"), round4(p99)},
                {QStringLiteral("maxMm"), round4(mx)},
                {QStringLiteral("sampleCount"), validN}
            });
        }

        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("featureCount"), static_cast<int>(targets.size())},
            {QStringLiteral("rmsMm"), round4(maxRms)},
            {QStringLiteral("p95Mm"), round4(maxP95)},
            {QStringLiteral("p99Mm"), round4(maxP99)},
            {QStringLiteral("maxMm"), round4(maxAbs)},
            {QStringLiteral("sampleCount"), totalSamples},
            {QStringLiteral("features"), featArr}
        };
    }

    // 3. cad.surface_thicken_check
    if (method == QLatin1String("cad.surface_thicken_check")) {
        const auto targets = collectTargetSubDFeatures(
            ws, parseOptionalFeatureId(params), outRpcErrorCode, outAppErrorCode, outErrorMsg);
        if (outRpcErrorCode && *outRpcErrorCode != 0) return {};

        bool anyClamped = false;
        int totalClamped = 0;
        double minT = 1e9, meanSum = 0.0, maxT = 0.0;
        int checkedCount = 0;
        QJsonArray featArr;

        for (const auto* sf : targets) {
            SubDCore::ThickenOptions to = sf->thickenOptions();
            if (params.contains(QStringLiteral("thicknessMm"))) {
                to.thicknessMm = params.value(QStringLiteral("thicknessMm")).toDouble(to.thicknessMm);
            }
            if (params.contains(QStringLiteral("inward"))) {
                to.inward = params.value(QStringLiteral("inward")).toBool(to.inward);
            }
            const auto tRes = SubDCore::SubDCageThickener::thicken(effectiveSubDCageForQuery(*sf), to);
            if (tRes.warnClamped) anyClamped = true;
            totalClamped += tRes.clampedVertexCount;
            if (tRes.ok) {
                minT = std::min(minT, tRes.minMeasuredThicknessMm);
                meanSum += tRes.meanMeasuredThicknessMm;
                maxT = std::max(maxT, tRes.maxMeasuredThicknessMm);
                ++checkedCount;
            }
            QJsonArray clampedIdx;
            for (int vi : tRes.clampedVertexIndices) clampedIdx.append(vi);
            featArr.append(QJsonObject{
                {QStringLiteral("featureId"), sf->id()},
                {QStringLiteral("name"), sf->name()},
                {QStringLiteral("ok"), tRes.ok},
                {QStringLiteral("targetThicknessMm"), round4(to.thicknessMm)},
                {QStringLiteral("warnClamped"), tRes.warnClamped},
                {QStringLiteral("clampedVertexCount"), tRes.clampedVertexCount},
                {QStringLiteral("clampedVertexIndices"), clampedIdx},
                {QStringLiteral("minMeasuredThicknessMm"), round4(tRes.minMeasuredThicknessMm)},
                {QStringLiteral("meanMeasuredThicknessMm"), round4(tRes.meanMeasuredThicknessMm)},
                {QStringLiteral("maxMeasuredThicknessMm"), round4(tRes.maxMeasuredThicknessMm)},
                {QStringLiteral("diagnosticCode"), QString::fromStdString(tRes.diagnosticCode)}
            });
        }

        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("featureCount"), static_cast<int>(targets.size())},
            {QStringLiteral("warnClamped"), anyClamped},
            {QStringLiteral("clampedVertexCount"), totalClamped},
            {QStringLiteral("minMeasuredThicknessMm"), checkedCount > 0 ? round4(minT) : 0.0},
            {QStringLiteral("meanMeasuredThicknessMm"), checkedCount > 0 ? round4(meanSum / checkedCount) : 0.0},
            {QStringLiteral("maxMeasuredThicknessMm"), checkedCount > 0 ? round4(maxT) : 0.0},
            {QStringLiteral("diagnosticCode"), anyClamped ? QStringLiteral("WARN_THICKEN_CLAMPED") : QString()},
            {QStringLiteral("features"), featArr}
        };
    }

    // 4. cad.surface_export_step
    if (method == QLatin1String("cad.surface_export_step")) {
        const QString rawOutPath = params.value(QStringLiteral("outputPath")).toString().trimmed();
        if (!rawOutPath.isEmpty() && hostFsRestricted) {
            if (!hostPathValidator || !hostPathValidator(rawOutPath, outErrorMsg)) {
                if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_WS_HOST_FS_DISABLED");
                if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
                return {};
            }
        }

        Model::StepExportOptions sOpts;
        sOpts.unit = params.value(QStringLiteral("unit")).toString(QStringLiteral("MM"));
        sOpts.activeBodiesOnly = params.value(QStringLiteral("activeBodiesOnly")).toBool(true);
        sOpts.validateBRep = params.value(QStringLiteral("validateBRep")).toBool(true);
        sOpts.allowSurfaceShells = params.value(QStringLiteral("allowSurfaceShells")).toBool(false);

        Model::StepExportResult res;
        QByteArray stepBytes;
#if defined(__EMSCRIPTEN__)
        res = Model::StepPartExporter::exportDocumentToBytes(ws.partDocument(), sOpts, &stepBytes);
#else
        if (!rawOutPath.isEmpty()) {
            const QString effPath = hostPathResolver ? hostPathResolver(rawOutPath) : rawOutPath;
            res = Model::StepPartExporter::exportDocument(ws.partDocument(), effPath, sOpts);
            if (res.ok && res.stepBytes.isEmpty()) {
                QByteArray memBytes;
                const auto memRes = Model::StepPartExporter::exportDocumentToBytes(ws.partDocument(), sOpts, &memBytes);
                if (memRes.ok) stepBytes = std::move(memBytes);
            } else {
                stepBytes = res.stepBytes;
            }
        } else {
            res = Model::StepPartExporter::exportDocumentToBytes(ws.partDocument(), sOpts, &stepBytes);
        }
#endif
        if (!res.ok) {
            if (outAppErrorCode) *outAppErrorCode = res.errorCode;
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) {
                const bool hasPrefix = !res.errorCode.isEmpty() && res.errorMessage.startsWith(res.errorCode);
                *outErrorMsg = (hasPrefix || res.errorCode.isEmpty())
                    ? res.errorMessage
                    : (res.errorCode + QStringLiteral(": ") + res.errorMessage);
            }
            return {};
        }

        const int sixPoleCount = countQuasiUniformSixPoleEdgesInStep(stepBytes);
        QJsonObject out{
            {QStringLiteral("ok"), true},
            {QStringLiteral("exportedBodyCount"), res.exportedBodyCount},
            {QStringLiteral("exportedShellCount"), res.exportedShellCount},
            {QStringLiteral("totalVolumeMm3"), round4(res.totalVolumeMm3)},
            {QStringLiteral("warningCode"), res.warningCode},
            {QStringLiteral("byteLength"), stepBytes.size()},
            {QStringLiteral("quasiUniformSixPoleCount"), sixPoleCount}
        };

        const bool returnTcex = params.value(QStringLiteral("returnBinaryTcex")).toBool(false);
        if (returnTcex && outPendingBinary != nullptr) {
            TcexHeaderV1 hdr{};
            hdr.version = 1U;
            hdr.formatEnum = 1U; // TCEX_STEP
            hdr.rpcRequestId = rpcRequestId;
            QByteArray frame(reinterpret_cast<const char*>(&hdr), static_cast<qsizetype>(sizeof(hdr)));
            frame.append(stepBytes);
            *outPendingBinary = std::move(frame);
            out[QStringLiteral("hasBinaryAttachment")] = true;
            out[QStringLiteral("rpcRequestId")] = static_cast<qint64>(rpcRequestId);
        } else if (params.value(QStringLiteral("includeStepBase64")).toBool(true)) {
            out[QStringLiteral("stepBase64")] = QString::fromLatin1(stepBytes.toBase64());
        }
        return out;
    }

    bool wave2Handled = false;
    QJsonObject wave2Res = dispatchSandboxSurfaceWave2ToolRpc(
        ws, method, params, &wave2Handled, outRpcErrorCode, outAppErrorCode, outErrorMsg);
    if (wave2Handled) return wave2Res;

    if (outHandled) *outHandled = false;
    return {};
}

} // namespace TubeCAD::Workspace::detail
