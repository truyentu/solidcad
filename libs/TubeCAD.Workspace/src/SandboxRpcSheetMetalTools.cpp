// libs/TubeCAD.Workspace/src/SandboxRpcSheetMetalTools.cpp
// Layer 2 Sheet Metal Wave 3 RPC tools (cad.sheet_dfm, cad.sheet_bend_table, cad.export_sheet_dxf),
// catalogs & TCMS 3D bend/etch overlay segments (0% VTK/QtGui, WASM-safe).
#include "SandboxRpcSheetMetalTools.h"

#include <TubeCAD/Workspace/SandboxRpcEngine.h>

#include <TubeCAD/SheetMetalCore/BendMath.h>
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/FoldSimulationEngine.h>
#include <TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h>
#include <TubeCAD/SheetMetalCore/SheetMetalDxfExporter.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>

#include <algorithm>
#include <cmath>
#include <set>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr int kRpcInvalidParams = -32602;
constexpr int kRpcApplicationError = -32000;

double round4(double v) noexcept { return std::isfinite(v) ? (std::round(v * 1e4) / 1e4) : 0.0; }

int parseOptionalPartId(const QJsonObject& params)
{
    const QJsonValue v = params.contains(QStringLiteral("partId"))
        ? params.value(QStringLiteral("partId")) : params.value(QStringLiteral("part"));
    if (v.isDouble()) return v.toInt(-1);
    if (v.isString()) {
        QString s = v.toString().trimmed();
        if (s.startsWith(QLatin1String("SM"), Qt::CaseInsensitive)) s = s.mid(2);
        bool ok = false;
        const int id = s.toInt(&ok);
        return ok ? id : -1;
    }
    return -1;
}

double shapeVolumeMm3(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    try {
        GProp_GProps vp;
        BRepGProp::VolumeProperties(shape, vp);
        return std::isfinite(vp.Mass()) ? std::abs(vp.Mass()) : 0.0;
    } catch (const Standard_Failure&) {
        return 0.0;
    }
}

std::vector<const SheetMetalCore::SheetMetalPart*> collectTargetParts(
    const CadWorkspaceDocument& ws,
    int requestedPartId,
    int* outRpcErrorCode,
    QString* outAppErrorCode,
    QString* outErrorMsg)
{
    std::vector<const SheetMetalCore::SheetMetalPart*> targets;
    const auto& sm = ws.sheetMetalAssembly();
    if (requestedPartId > 0) {
        if (const auto* p = sm.findPartById(requestedPartId)) {
            targets.push_back(p);
            return targets;
        }
        if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_SM_PART_NOT_FOUND");
        if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
        if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_SM_PART_NOT_FOUND: Sheet metal partId %1 not found.").arg(requestedPartId);
        return {};
    }
    for (const auto& p : sm.parts()) targets.push_back(&p);
    return targets;
}

} // namespace

QJsonArray buildSheetMetalToolsListJson()
{
    auto makeTool = [](const QString& name, const QString& desc) {
        return QJsonObject{
            {QStringLiteral("name"), name},
            {QStringLiteral("description"), desc},
            {QStringLiteral("inputSchema"), QJsonObject{{QStringLiteral("type"), QStringLiteral("object")}}}
        };
    };
    return QJsonArray{
        makeTool(QStringLiteral("cad.sheet_dfm"), QStringLiteral("Run 4-rule Live Press-Brake DFM (Self-Intersection, V-Die Min Flange, Hole/Slot-to-Bend, Relief) and flat-pattern blank metrics on sheet metal parts.")),
        makeTool(QStringLiteral("cad.sheet_bend_table"), QStringLiteral("Return deterministic Sheet Metal Interactive Bend Table (Seq, Dir, Angle, R, K, BA, BD, V-Die, Bend/Rip) and Bend_Tables.csv.")),
        makeTool(QStringLiteral("cad.sheet_fold_sim"), QStringLiteral("Run non-mutating Sheet Metal fold simulation (progress01 0..1), optional sequential punch collision advisory pre-check, and optional TCMS preview.")),
        makeTool(QStringLiteral("cad.export_sheet_dxf"), QStringLiteral("Export 5-layer DXF R12 (AC1009, $INSUNITS=4: CUT_OUTER, CUT_INNER, BEND_UP, BEND_DOWN, ETCH) for a sheet metal part."))
    };
}

QJsonArray buildSheetMetalDomainOpSchemasJson()
{
    auto opObj = [](const char* id, const char* label, const QJsonArray& fields) {
        return QJsonObject{{QStringLiteral("domainTypeId"), QLatin1String(id)}, {QStringLiteral("displayName"), QLatin1String(label)},
                           {QStringLiteral("tab"), QStringLiteral("SheetMetal")}, {QStringLiteral("parameters"), fields}};
    };
    auto pf = [](const char* k, const char* lbl, const char* kind, const QJsonValue& dv) {
        return QJsonObject{{QStringLiteral("key"), QLatin1String(k)}, {QStringLiteral("displayLabel"), QLatin1String(lbl)},
                           {QStringLiteral("kind"), QLatin1String(kind)}, {QStringLiteral("defaultVal"), dv}};
    };
    return QJsonArray{
        opObj("sheet.set_rule", "Shop Sheet-Metal Rule", {pf("ruleId","Preset","String","SS400-2.0-V16"), pf("thicknessMm","T","LengthMm",2.0), pf("insideRadiusMm","R","LengthMm",2.0), pf("vDieWidthMm","V-Die","LengthMm",16.0), pf("kFactor","K","LengthMm",0.42)}),
        opObj("sheet.base_flange", "Base Flange / Tab", {pf("ruleId","Rule","String","SS400-2.0-V16"), pf("widthMm","W","LengthMm",100.0), pf("heightMm","H","LengthMm",60.0), pf("isOpenContour","Open","Boolean",false)}),
        opObj("sheet.edge_flange", "Edge Flange", {pf("edgeIndices","Edges","ObjectIdList",QJsonArray{0}), pf("lengthMm","L","LengthMm",40.0), pf("angleDeg","Angle","AngleDeg",90.0), pf("flangePosition","Position","EnumChoice","MaterialInside"), pf("lengthDatum","Datum","EnumChoice","OuterVirtualSharp"), pf("endCondition","End","EnumChoice","Blind")}),
        opObj("sheet.miter_flange", "Miter Flange", {pf("edgeIndices","Edges","ObjectIdList",QJsonArray{0,1}), pf("gapDistanceMm","Gap","LengthMm",0.5)}),
        opObj("sheet.hem", "Hem", {pf("hemType","Type","EnumChoice","Open"), pf("lengthMm","L","LengthMm",10.0), pf("gapMm","Gap","LengthMm",1.5)}),
        opObj("sheet.jog", "Jog", {pf("offsetHeightMm","Offset","LengthMm",12.0), pf("angleDeg","Angle","AngleDeg",90.0), pf("fixProjectedLength","FixProj","Boolean",true)}),
        opObj("sheet.sketched_bend", "Sketched Bend", {pf("bendLineXLocalMm","LineX","LengthMm",50.0), pf("angleDeg","Angle","AngleDeg",45.0)}),
        opObj("sheet.closed_corner", "Closed Corner", {pf("mode","Mode","EnumChoice","Butt"), pf("gapDistanceMm","Gap","LengthMm",0.5)}),
        opObj("sheet.break_corner", "Break Corner", {pf("distanceMm","Dist/R","LengthMm",5.0), pf("isFillet","Fillet","Boolean",false)}),
        opObj("sheet.corner_relief", "Corner Relief", {pf("kind","Kind","EnumChoice","BendBulgeRelief"), pf("diameterOrWidthMm","Size","LengthMm",4.5)}),
        opObj("sheet.normal_cut", "Normal Cut", {pf("centerX","X","LengthMm",40.0), pf("centerY","Y","LengthMm",30.0), pf("lengthMm","L","LengthMm",10.0), pf("widthMm","W","LengthMm",10.0)}),
        opObj("sheet.bend_notch", "Bend Notch", {pf("widthMm","W","LengthMm",3.0), pf("depthMm","D","LengthMm",2.0)}),
        opObj("sheet.laser_etch", "Laser Etch", {pf("text","Text","String","BRK-01"), pf("textHeightMm","Height","LengthMm",6.0)}),
        opObj("sheet.tab_and_slot", "Sheet Tab & Slot", {pf("instanceCount","Count","Integer",3), pf("tabLengthMm","TabL","LengthMm",15.0), pf("tabHeightMm","TabH","LengthMm",3.0), pf("slotClearanceMm","Clr","LengthMm",0.10)}),
        opObj("sheet.convert_solid", "Convert Solid to Sheet Metal", {pf("bodyId","Body","ObjectIdRef","B1"), pf("thicknessMm","T","LengthMm",2.0), pf("insideRadiusMm","R","LengthMm",2.0), pf("ripGapMm","Rip Gap","LengthMm",0.5), pf("keepOriginalBody","Keep Solid","Boolean",true)}),
        opObj("sheet.unfold_step", "Recognize & Unfold STEP", {pf("stepFilePath","STEP","String",""), pf("bodyId","Body","ObjectIdRef",""), pf("stepBase64","STEP RAM","String","")}),
        opObj("sheet.export_dxf", "Export Sheet 5-Layer DXF", {pf("forceExport","Force","Boolean",false)})
    };
}

QJsonArray buildSheetMetalRuleCatalogJson()
{
    const auto catalog = SheetMetalCore::ShopRuleCatalog::createDefaultVnShopCatalog();
    QJsonArray arr;
    for (const auto& r : catalog.rules()) {
        arr.append(QJsonObject{
            {QStringLiteral("id"), r.id},
            {QStringLiteral("displayName"), r.name},
            {QStringLiteral("materialName"), r.material},
            {QStringLiteral("thicknessMm"), round4(r.thicknessMm)},
            {QStringLiteral("insideRadiusMm"), round4(r.insideRadiusMm)},
            {QStringLiteral("vDieWidthMm"), round4(r.vDieWidthMm)},
            {QStringLiteral("kFactor"), round4(r.kFactor)},
            {QStringLiteral("defaultCornerGapMm"), round4(r.defaultCornerGapMm)}
        });
    }
    return arr;
}

QJsonObject executeCadSheetDfmRpc(const CadWorkspaceDocument& ws,
                                  const QJsonObject& params,
                                  int* outRpcErrorCode,
                                  QString* outAppErrorCode,
                                  QString* outErrorMsg)
{
    const int reqPartId = parseOptionalPartId(params);
    const auto targets = collectTargetParts(ws, reqPartId, outRpcErrorCode, outAppErrorCode, outErrorMsg);
    if (reqPartId > 0 && targets.empty()) return {};

    QJsonArray partsArr;
    QJsonArray allCodesArr;
    std::set<QString> seenCodes;
    bool allClear = true;
    bool anyBlocking = false;
    int totalBends = 0;
    double totalVol = 0.0;

    for (const auto* part : targets) {
        const auto fp = SheetMetalCore::FlatPatternEngine::computeFlatPattern(*part);
        const auto dfm = SheetMetalCore::PressBrakeDfmEngine::analyze(*part, fp.valid ? &fp : nullptr);
        const double vol = shapeVolumeMm3(part->foldedShape);
        totalVol += vol;
        totalBends += static_cast<int>(part->bendTree.size());
        if (!dfm.allClear) allClear = false;
        if (dfm.hasBlockingError) anyBlocking = true;

        QJsonArray violArr;
        for (const auto& v : dfm.violations) {
            if (seenCodes.insert(v.code).second) allCodesArr.append(v.code);
            violArr.append(QJsonObject{
                {QStringLiteral("severity"), v.severity == SheetMetalCore::DfmSeverity::Error
                    ? QStringLiteral("ERROR") : QStringLiteral("WARN")},
                {QStringLiteral("code"), v.code},
                {QStringLiteral("flangeId"), v.flangeId},
                {QStringLiteral("bendId"), v.bendId},
                {QStringLiteral("openingId"), v.openingId},
                {QStringLiteral("actualValueMm"), round4(v.actualValueMm)},
                {QStringLiteral("requiredValueMm"), round4(v.requiredValueMm)},
                {QStringLiteral("locationFlat2D"), QJsonArray{round4(v.locationFlat2D.x), round4(v.locationFlat2D.y)}},
                {QStringLiteral("location3D"), QJsonArray{round4(v.location3D.x()), round4(v.location3D.y()), round4(v.location3D.z())}},
                {QStringLiteral("message"), v.message},
                {QStringLiteral("suggestion"), v.suggestion}
            });
        }

        const double blankL = fp.valid ? fp.blankLengthMm : part->flatMetrics.developedLengthMm;
        const double blankW = fp.valid ? fp.blankWidthMm : part->flatMetrics.developedWidthMm;
        const double flatArea = blankL * blankW;
        partsArr.append(QJsonObject{
            {QStringLiteral("partId"), part->id},
            {QStringLiteral("handle"), QStringLiteral("SM%1").arg(part->id)},
            {QStringLiteral("name"), part->name},
            {QStringLiteral("ruleId"), part->activeRule.id},
            {QStringLiteral("thicknessMm"), round4(part->activeRule.thicknessMm)},
            {QStringLiteral("insideRadiusMm"), round4(part->activeRule.insideRadiusMm)},
            {QStringLiteral("vDieWidthMm"), round4(part->activeRule.vDieWidthMm)},
            {QStringLiteral("kFactor"), round4(part->activeRule.kFactor)},
            {QStringLiteral("blankLengthMm"), round4(blankL)},
            {QStringLiteral("blankWidthMm"), round4(blankW)},
            {QStringLiteral("flatAreaMm2"), round4(flatArea)},
            {QStringLiteral("volumeMm3"), round4(vol)},
            {QStringLiteral("bendCount"), static_cast<int>(part->bendTree.size())},
            {QStringLiteral("etchStrokeCount"), static_cast<int>(part->etchStrokes.size())},
            {QStringLiteral("allClear"), dfm.allClear},
            {QStringLiteral("hasBlockingError"), dfm.hasBlockingError},
            {QStringLiteral("errorCount"), dfm.errorCount},
            {QStringLiteral("warningCount"), dfm.warningCount},
            {QStringLiteral("violations"), violArr}
        });
    }

    return QJsonObject{
        {QStringLiteral("ok"), true},
        {QStringLiteral("partCount"), static_cast<int>(targets.size())},
        {QStringLiteral("totalBendCount"), totalBends},
        {QStringLiteral("totalVolumeMm3"), round4(totalVol)},
        {QStringLiteral("allClear"), allClear},
        {QStringLiteral("dfmAllClear"), allClear},
        {QStringLiteral("hasBlockingError"), anyBlocking},
        {QStringLiteral("violationCodes"), allCodesArr},
        {QStringLiteral("parts"), partsArr}
    };
}

QJsonObject executeCadSheetBendTableRpc(const CadWorkspaceDocument& ws,
                                        const QJsonObject& params,
                                        int* outRpcErrorCode,
                                        QString* outAppErrorCode,
                                        QString* outErrorMsg)
{
    const int reqPartId = parseOptionalPartId(params);
    const auto targets = collectTargetParts(ws, reqPartId, outRpcErrorCode, outAppErrorCode, outErrorMsg);
    if (reqPartId > 0 && targets.empty()) return {};

    QJsonArray partsArr;
    int totalBends = 0;
    for (const auto* part : targets) {
        SheetMetalCore::FlatPatternOptions fOpts;
        fOpts.buildMergedOuterContour = false;
        fOpts.includeBendNotches = false;
        const auto fp = SheetMetalCore::FlatPatternEngine::computeFlatPattern(*part, fOpts);
        const double blankL = fp.valid ? fp.blankLengthMm : part->flatMetrics.developedLengthMm;
        const double blankW = fp.valid ? fp.blankWidthMm : part->flatMetrics.developedWidthMm;

        std::vector<const SheetMetalCore::BendNode*> sorted;
        for (const auto& b : part->bendTree) sorted.push_back(&b);
        std::sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b) {
            return (a->sequenceOrder != b->sequenceOrder) ? (a->sequenceOrder < b->sequenceOrder) : (a->id < b->id);
        });

        QJsonArray bendsArr;
        for (const auto* b : sorted) {
            const double effR = b->effectiveRadiusMm(part->activeRule);
            const double effK = b->effectiveKFactor(part->activeRule);
            const auto bm = SheetMetalCore::BendMath::compute(part->activeRule.thicknessMm, effR, effK, b->bendAngleDeg);
            const double ba = (b->computedAllowanceMm > 1e-9 || b->isHem) ? b->computedAllowanceMm : bm.bendAllowanceMm;
            const double bd = (std::abs(b->computedDeductionMm) > 1e-9 || b->isHem) ? b->computedDeductionMm : bm.bendDeductionMm;
            const double ossb = (b->computedOssbMm > 1e-9) ? b->computedOssbMm : bm.outsideSetbackMm;
            bendsArr.append(QJsonObject{
                {QStringLiteral("bendId"), b->id},
                {QStringLiteral("seq"), b->sequenceOrder},
                {QStringLiteral("direction"), b->direction == SheetMetalCore::BendDirection::Up ? QStringLiteral("UP") : QStringLiteral("DOWN")},
                {QStringLiteral("angleDeg"), round4(b->bendAngleDeg)},
                {QStringLiteral("insideRadiusMm"), round4(effR)},
                {QStringLiteral("kFactor"), round4(effK)},
                {QStringLiteral("bendAllowanceMm"), round4(ba)},
                {QStringLiteral("bendDeductionMm"), round4(bd)},
                {QStringLiteral("ossbMm"), round4(ossb)},
                {QStringLiteral("vDieWidthMm"), round4(part->activeRule.vDieWidthMm)},
                {QStringLiteral("bendLineLengthMm"), round4(b->bendLineLengthMm)},
                {QStringLiteral("edgeState"), b->edgeState == SheetMetalCore::BendEdgeState::Rip ? QStringLiteral("RIP") : QStringLiteral("BEND")},
                {QStringLiteral("isHem"), b->isHem}
            });
            ++totalBends;
        }
        partsArr.append(QJsonObject{
            {QStringLiteral("partId"), part->id},
            {QStringLiteral("handle"), QStringLiteral("SM%1").arg(part->id)},
            {QStringLiteral("name"), part->name},
            {QStringLiteral("ruleId"), part->activeRule.id},
            {QStringLiteral("blankLengthMm"), round4(blankL)},
            {QStringLiteral("blankWidthMm"), round4(blankW)},
            {QStringLiteral("bendCount"), bendsArr.size()},
            {QStringLiteral("bends"), bendsArr}
        });
    }

    QJsonObject out{
        {QStringLiteral("ok"), true},
        {QStringLiteral("partCount"), static_cast<int>(targets.size())},
        {QStringLiteral("totalBendCount"), totalBends},
        {QStringLiteral("parts"), partsArr}
    };
    if (params.value(QStringLiteral("includeCsv")).toBool(true)) {
        const QString csv = (targets.size() == 1U)
            ? SheetMetalCore::SheetMetalDxfExporter::formatBendTablesCsv(*targets.front())
            : SheetMetalCore::SheetMetalDxfExporter::formatBendTablesCsv(ws.sheetMetalAssembly());
        out[QStringLiteral("bendTablesCsv")] = csv;
        out[QStringLiteral("csv")] = csv;
    }
    return out;
}

QJsonObject executeCadExportSheetDxfRpc(
    const CadWorkspaceDocument& ws,
    const QJsonObject& params,
    bool hostFsRestricted,
    const std::function<bool(const QString&, QString*)>& hostPathValidator,
    const std::function<QString(const QString&)>& hostPathResolver,
    std::uint64_t rpcRequestId,
    QByteArray* outPendingBinary,
    int* outRpcErrorCode,
    QString* outAppErrorCode,
    QString* outErrorMsg)
{
    const auto& sm = ws.sheetMetalAssembly();
    if (sm.empty()) {
        if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_SM_PART_NOT_FOUND");
        if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
        if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_SM_PART_NOT_FOUND: No sheet metal part in workspace.");
        return {};
    }

    const int reqPartId = parseOptionalPartId(params);
    const SheetMetalCore::SheetMetalPart* part = (reqPartId > 0) ? sm.findPartById(reqPartId) : &sm.parts().back();
    if (!part) {
        if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_SM_PART_NOT_FOUND");
        if (outRpcErrorCode) *outRpcErrorCode = kRpcInvalidParams;
        if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_SM_PART_NOT_FOUND: Sheet metal partId %1 not found.").arg(reqPartId);
        return {};
    }

    const QString rawOutPath = params.value(QStringLiteral("outputPath")).toString().trimmed();
    if (!rawOutPath.isEmpty() && hostFsRestricted) {
        if (!hostPathValidator || !hostPathValidator(rawOutPath, outErrorMsg)) {
            if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_WS_HOST_FS_DISABLED");
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            return {};
        }
    }

    SheetMetalCore::SheetMetalDxfOptions dOpts;
    dOpts.forceExportOnSelfIntersection = params.value(QStringLiteral("forceExportOnSelfIntersection")).toBool(false);

    SheetMetalCore::SheetMetalDxfResult res;
#if defined(__EMSCRIPTEN__)
    res = SheetMetalCore::SheetMetalDxfExporter::exportPartToDxfBytes(*part, dOpts);
#else
    if (!rawOutPath.isEmpty()) {
        const QString effPath = hostPathResolver ? hostPathResolver(rawOutPath) : rawOutPath;
        res = SheetMetalCore::SheetMetalDxfExporter::exportPartToDxfFile(*part, effPath, dOpts);
    } else {
        res = SheetMetalCore::SheetMetalDxfExporter::exportPartToDxfBytes(*part, dOpts);
    }
#endif

    if (!res.ok) {
        if (outAppErrorCode) *outAppErrorCode = res.errorCode;
        if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
        if (outErrorMsg) *outErrorMsg = res.errorCode + QStringLiteral(": ") + res.errorMessage;
        return {};
    }

    QJsonArray warnArr;
    for (const QString& w : res.warnings) warnArr.append(w);

    QJsonObject out{
        {QStringLiteral("ok"), true},
        {QStringLiteral("partId"), part->id},
        {QStringLiteral("handle"), QStringLiteral("SM%1").arg(part->id)},
        {QStringLiteral("blankLengthMm"), round4(res.flatPattern.blankLengthMm)},
        {QStringLiteral("blankWidthMm"), round4(res.flatPattern.blankWidthMm)},
        {QStringLiteral("outerSegmentCount"), res.outerSegmentCount},
        {QStringLiteral("innerSegmentCount"), res.innerSegmentCount},
        {QStringLiteral("bendUpCount"), res.bendUpCount},
        {QStringLiteral("bendDownCount"), res.bendDownCount},
        {QStringLiteral("etchSegmentCount"), res.etchSegmentCount},
        {QStringLiteral("byteLength"), res.dxfBytes.size()},
        {QStringLiteral("warnings"), warnArr}
    };

    const bool returnTcex = params.value(QStringLiteral("returnBinaryTcex")).toBool(false);
    if (returnTcex && outPendingBinary != nullptr) {
        TcexHeaderV1 hdr{};
        hdr.version = 1U;
        hdr.formatEnum = 2U; // TCEX_DXF
        hdr.rpcRequestId = rpcRequestId;
        QByteArray frame(reinterpret_cast<const char*>(&hdr), static_cast<qsizetype>(sizeof(hdr)));
        frame.append(res.dxfBytes);
        *outPendingBinary = std::move(frame);
        out[QStringLiteral("hasBinaryAttachment")] = true;
        out[QStringLiteral("rpcRequestId")] = static_cast<qint64>(rpcRequestId);
    } else if (params.value(QStringLiteral("includeDxfBase64")).toBool(true)) {
        out[QStringLiteral("dxfBase64")] = QString::fromLatin1(res.dxfBytes.toBase64());
    }
    return out;
}

void appendSheetMetalTcmsOverlayEdges(const CadWorkspaceDocument& ws,
                                      StringPoolBuilder& strPool,
                                      const std::vector<TcmsEntityRecord>& entityRecs,
                                      std::vector<TcmsEdgeSlotRecord>& ioEdgeSlots,
                                      std::vector<float>& ioSegPositions,
                                      std::vector<std::uint32_t>& ioSegToEdgeSlot,
                                      SceneBoundsAccumulator* outBounds)
{
    const auto& parts = ws.sheetMetalAssembly().parts();
    if (parts.empty() || entityRecs.empty()) return;

    for (const auto& part : parts) {
        if (part.foldedShape.IsNull()) continue;
        std::uint32_t entIdx = UINT32_MAX;
        for (std::uint32_t i = 0U; i < static_cast<std::uint32_t>(entityRecs.size()); ++i) {
            if ((entityRecs[i].entityFlags & 16U) != 0U &&
                entityRecs[i].objectId == static_cast<std::int32_t>(part.id)) {
                entIdx = i;
                break;
            }
        }
        if (entIdx == UINT32_MAX) continue;
        const QString pfx = QStringLiteral("SM%1").arg(part.id);

        // 1. Bend centerlines in 3D world space (BEND_UP bit 1 = 2U, BEND_DOWN bit 2 = 4U)
        for (const auto& bn : part.bendTree) {
            if (bn.edgeState == SheetMetalCore::BendEdgeState::Rip) continue;
            const double len = bn.bendLineLengthMm;
            if (!std::isfinite(len) || len <= 1e-4) continue;
            const Geometry::Vector3 dir = bn.bendAxisDir.normalized();
            if (dir.length() <= 1e-6) continue;
            const Geometry::Point3 pA = bn.bendAxisOrigin;
            const Geometry::Point3 pB = bn.bendAxisOrigin + dir * len;
            const bool isUp = (bn.direction == SheetMetalCore::BendDirection::Up);

            const auto slotIdx = static_cast<std::uint32_t>(ioEdgeSlots.size());
            TcmsEdgeSlotRecord es{};
            es.handleStrId = strPool.intern(QStringLiteral("%1.%2_%3")
                .arg(pfx, isUp ? QStringLiteral("BEND_UP") : QStringLiteral("BEND_DOWN")).arg(bn.id));
            es.entityIndex = entIdx;
            es.curveTypeEnum = 0U; // Line
            es.convexityEnum = 2U; // Smooth
            es.firstSegment = static_cast<std::uint32_t>(ioSegToEdgeSlot.size());
            es.segmentCount = 1U;
            es.lengthMm = static_cast<float>(len);
            es.radiusMm = static_cast<float>(bn.effectiveRadiusMm(part.activeRule));
            es.edgeFlags = isUp ? 2U : 4U;

            const float ax = static_cast<float>(pA.x()), ay = static_cast<float>(pA.y()), az = static_cast<float>(pA.z());
            const float bx = static_cast<float>(pB.x()), by = static_cast<float>(pB.y()), bz = static_cast<float>(pB.z());
            ioSegPositions.insert(ioSegPositions.end(), {ax, ay, az, bx, by, bz});
            ioSegToEdgeSlot.push_back(slotIdx);
            ioEdgeSlots.push_back(es);
            if (outBounds) { outBounds->expand(ax, ay, az); outBounds->expand(bx, by, bz); }
        }

        // 2. Native Laser Etch polylines in 3D world space (ETCH bit 3 = 8U)
        for (const auto& stroke : part.etchStrokes) {
            std::vector<Geometry::Point3> pts = stroke.points3D;
            if (pts.size() < 2U && stroke.pointsLocal2D.size() >= 2U) {
                if (const auto* fn = part.findFlangeById(stroke.hostFlangeId)) {
                    const Geometry::Vector3 lift = fn->localPlane.normal().normalized() * (part.activeRule.thicknessMm + 0.08);
                    for (const auto& uv : stroke.pointsLocal2D) {
                        pts.push_back(fn->localPlane.toWorld3D(uv.x, uv.y) + lift);
                    }
                }
            }
            if (pts.size() < 2U) continue;

            const auto slotIdx = static_cast<std::uint32_t>(ioEdgeSlots.size());
            TcmsEdgeSlotRecord es{};
            es.handleStrId = strPool.intern(QStringLiteral("%1.ETCH_%2").arg(pfx).arg(stroke.id));
            es.entityIndex = entIdx;
            es.curveTypeEnum = 0U;
            es.convexityEnum = 2U;
            es.firstSegment = static_cast<std::uint32_t>(ioSegToEdgeSlot.size());
            es.edgeFlags = 8U;

            double totalLen = 0.0;
            for (std::size_t k = 0; k + 1U < pts.size(); ++k) {
                const auto& a = pts[k];
                const auto& b = pts[k + 1U];
                const double segLen = std::hypot(b.x() - a.x(), std::hypot(b.y() - a.y(), b.z() - a.z()));
                if (!std::isfinite(segLen) || segLen <= 1e-6) continue;
                totalLen += segLen;
                const float ax = static_cast<float>(a.x()), ay = static_cast<float>(a.y()), az = static_cast<float>(a.z());
                const float bx = static_cast<float>(b.x()), by = static_cast<float>(b.y()), bz = static_cast<float>(b.z());
                ioSegPositions.insert(ioSegPositions.end(), {ax, ay, az, bx, by, bz});
                ioSegToEdgeSlot.push_back(slotIdx);
                ++es.segmentCount;
                if (outBounds) { outBounds->expand(ax, ay, az); outBounds->expand(bx, by, bz); }
            }
            if (es.segmentCount > 0U) {
                es.lengthMm = static_cast<float>(totalLen);
                ioEdgeSlots.push_back(es);
            }
        }
    }
}

} // namespace TubeCAD::Workspace::detail
