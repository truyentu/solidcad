// libs/TubeCAD.Workspace/src/SandboxRpcShopPackTools.cpp
// Layer 2 shared AI Co-Pilot v2 RPC tools: cad.cut_list_bom & cad.export_shop_pack (0% VTK/QtGui, WASM-safe).
#include "SandboxRpcCadTools.h"

#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/SheetMetalDxfExporter.h>
#include <TubeCAD/TubeCore/CutListGenerator.h>
#include <TubeCAD/TubeCore/ShopPackExporter.h>
#include <TubeCAD/TubeCore/ShopPackZipWriter.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr int kRpcApplicationError = -32000;
double round4(double v) noexcept { return std::isfinite(v) ? (std::round(v * 1e4) / 1e4) : 0.0; }

} // namespace

QJsonObject executeCadCutListBomRpc(const CadWorkspaceDocument& ws, const QJsonObject& params)
{
    const double density = std::clamp(params.value(QStringLiteral("densityGCm3")).toDouble(7.85), 0.1, 30.0);
    const auto rep = TubeCore::CutListGenerator::generate(&ws.partDocument(), &ws.tubeAssembly(), density);

    QJsonArray tubesArr;
    for (const auto& r : rep.tubeRows) {
        QJsonArray mids;
        for (int id : r.memberIds) mids.append(id);
        tubesArr.append(QJsonObject{
            {QStringLiteral("itemNo"), r.itemNo}, {QStringLiteral("qty"), r.qty},
            {QStringLiteral("typeLabel"), r.typeLabel}, {QStringLiteral("profileLabel"), r.profileLabel},
            {QStringLiteral("memberNames"), r.memberNames}, {QStringLiteral("memberIds"), mids},
            {QStringLiteral("cutOrDevLengthMm"), round4(r.cutOrDevLengthMm)},
            {QStringLiteral("bendCount"), r.bendCount}, {QStringLiteral("clrMm"), round4(r.clrMm)},
            {QStringLiteral("notchSummary"), r.notchSummary},
            {QStringLiteral("unitMassKg"), round4(r.unitMassKg)}, {QStringLiteral("totalMassKg"), round4(r.totalMassKg)}
        });
    }
    QJsonArray platesArr;
    for (const auto& p : rep.plateRows) {
        QJsonArray bids;
        for (int id : p.bodyIds) bids.append(id);
        platesArr.append(QJsonObject{
            {QStringLiteral("itemNo"), p.itemNo}, {QStringLiteral("qty"), p.qty},
            {QStringLiteral("name"), p.name}, {QStringLiteral("bodyNames"), p.bodyNames}, {QStringLiteral("bodyIds"), bids},
            {QStringLiteral("thicknessMm"), round4(p.thicknessMm)},
            {QStringLiteral("blankWidthMm"), round4(p.blankWidthMm)}, {QStringLiteral("blankLengthMm"), round4(p.blankLengthMm)},
            {QStringLiteral("holeCount"), p.holeCount}, {QStringLiteral("faceAreaMm2"), round4(p.faceAreaMm2)},
            {QStringLiteral("unitMassKg"), round4(p.unitMassKg)}, {QStringLiteral("totalMassKg"), round4(p.totalMassKg)}
        });
    }
    QJsonArray nonFlatArr;
    for (const auto& nf : rep.nonFlatRows) {
        nonFlatArr.append(QJsonObject{
            {QStringLiteral("bodyId"), nf.bodyId}, {QStringLiteral("name"), nf.name},
            {QStringLiteral("volumeMm3"), round4(nf.volumeMm3)}, {QStringLiteral("massKg"), round4(nf.massKg)},
            {QStringLiteral("nonFlatReason"), nf.nonFlatReason}
        });
    }

    QJsonObject out{
        {QStringLiteral("densityGCm3"), rep.densityGCm3},
        {QStringLiteral("tubeRows"), tubesArr},
        {QStringLiteral("plateRows"), platesArr},
        {QStringLiteral("nonFlatRows"), nonFlatArr},
        {QStringLiteral("totalTubeCount"), rep.totalTubeCount},
        {QStringLiteral("totalTubeLengthMm"), round4(rep.totalTubeLengthMm)},
        {QStringLiteral("totalTubeMassKg"), round4(rep.totalTubeMassKg)},
        {QStringLiteral("totalPlateCount"), rep.totalPlateCount},
        {QStringLiteral("totalPlateMassKg"), round4(rep.totalPlateMassKg)},
        {QStringLiteral("totalOtherSolidMassKg"), round4(rep.totalOtherSolidMassKg)},
        {QStringLiteral("grandTotalMassKg"), round4(rep.grandTotalMassKg)}
    };
    if (!ws.sheetMetalAssembly().empty()) {
        QJsonArray smRows;
        for (const auto& sp : ws.sheetMetalAssembly().parts()) {
            const auto fp = SheetMetalCore::FlatPatternEngine::computeFlatPattern(sp);
            const double bL = fp.valid ? fp.blankLengthMm : sp.flatMetrics.developedLengthMm;
            const double bW = fp.valid ? fp.blankWidthMm : sp.flatMetrics.developedWidthMm;
            smRows.append(QJsonObject{
                {QStringLiteral("partId"), sp.id},
                {QStringLiteral("handle"), QStringLiteral("SM%1").arg(sp.id)},
                {QStringLiteral("name"), sp.name},
                {QStringLiteral("ruleId"), sp.activeRule.id},
                {QStringLiteral("thicknessMm"), round4(sp.activeRule.thicknessMm)},
                {QStringLiteral("blankLengthMm"), round4(bL)},
                {QStringLiteral("blankWidthMm"), round4(bW)},
                {QStringLiteral("bendCount"), static_cast<int>(sp.bendTree.size())}
            });
        }
        out[QStringLiteral("sheetMetalPartCount")] = static_cast<int>(ws.sheetMetalAssembly().parts().size());
        out[QStringLiteral("sheetMetalRows")] = smRows;
    }
    if (params.value(QStringLiteral("includeCsv")).toBool(false)) {
        out[QStringLiteral("cutListCsv")] = TubeCore::CutListGenerator::formatCutListCsv(rep);
        out[QStringLiteral("ybcCsv")] = TubeCore::CutListGenerator::formatYbcTablesCsv(ws.tubeAssembly());
        if (!ws.sheetMetalAssembly().empty()) {
            out[QStringLiteral("bendTablesCsv")] = SheetMetalCore::SheetMetalDxfExporter::formatBendTablesCsv(ws.sheetMetalAssembly());
        }
    }
    return out;
}

QJsonObject executeCadExportShopPackRpc(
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
    TubeCore::ShopPackExportOptions opts;
    opts.packName = params.value(QStringLiteral("packName")).toString(QStringLiteral("TubeCAD_ShopPack"));
    opts.densityGCm3 = std::clamp(params.value(QStringLiteral("densityGCm3")).toDouble(7.85), 0.1, 30.0);
    opts.createZipArchive = params.value(QStringLiteral("createZipArchive")).toBool(true);
    opts.includeIndividualTubeSteps = params.value(QStringLiteral("includeIndividualTubeSteps")).toBool(true);
    opts.includeFlatPlateDxfs = params.value(QStringLiteral("includeFlatPlateDxfs")).toBool(true);
    opts.includeYbcCsv = params.value(QStringLiteral("includeYbcCsv")).toBool(true);

    const QString rawOutDir = params.value(QStringLiteral("outputDir")).toString(
        params.value(QStringLiteral("shopPackDir")).toString()).trimmed();
    const QString rawZipPath = params.value(QStringLiteral("zipOutputPath")).toString().trimmed();
    const bool hasDiskTarget = !rawOutDir.isEmpty() || !rawZipPath.isEmpty();

    if (hasDiskTarget && hostFsRestricted) {
        const QString checkPath = !rawOutDir.isEmpty() ? rawOutDir : rawZipPath;
        if (!hostPathValidator || !hostPathValidator(checkPath, outErrorMsg)) {
            if (outAppErrorCode) *outAppErrorCode = QStringLiteral("ERR_WS_HOST_FS_DISABLED");
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            return {};
        }
    }

    QStringList smWarnings;
    if (!ws.sheetMetalAssembly().empty() && opts.includeFlatPlateDxfs) {
        SheetMetalCore::SheetMetalDxfOptions smDxfOpts;
        smDxfOpts.forceExportOnSelfIntersection = params.value(QStringLiteral("forceExportOnSelfIntersection")).toBool(false);
        QString smErr;
        if (!SheetMetalCore::SheetMetalDxfExporter::appendAssemblyToShopPack(
                ws.sheetMetalAssembly(), opts, smDxfOpts, &smWarnings, &smErr)) {
            if (outAppErrorCode) {
                *outAppErrorCode = smErr.contains(QLatin1String("ERR_FLAT_SELF_INTERSECTION"))
                    ? QStringLiteral("ERR_FLAT_SELF_INTERSECTION") : QStringLiteral("ERR_SM_SHOP_PACK");
            }
            if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
            if (outErrorMsg) *outErrorMsg = smErr;
            return {};
        }
    }

#if defined(__EMSCRIPTEN__)
    const bool useInMemory = true;
#else
    const bool useInMemory = params.value(QStringLiteral("inMemoryZip")).toBool(!hasDiskTarget) || !hasDiskTarget;
#endif

    TubeCore::ShopPackExportResult res;
    if (useInMemory) {
        res = TubeCore::ShopPackExporter::exportFabricationPackToBytes(&ws.partDocument(), &ws.tubeAssembly(), opts);
    } else if (!rawOutDir.isEmpty()) {
        const QString effDir = hostPathResolver ? hostPathResolver(rawOutDir) : rawOutDir;
        res = TubeCore::ShopPackExporter::exportFabricationPack(&ws.partDocument(), &ws.tubeAssembly(), effDir, opts);
    } else {
        res = TubeCore::ShopPackExporter::exportFabricationPackToBytes(&ws.partDocument(), &ws.tubeAssembly(), opts);
        if (res.ok) {
            const QString effZip = hostPathResolver ? hostPathResolver(rawZipPath) : rawZipPath;
            QDir().mkpath(QFileInfo(effZip).absolutePath());
            QFile f(effZip);
            if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(res.zipBytes) != res.zipBytes.size()) {
                res.ok = false;
                res.errorMessage = QStringLiteral("Failed to write zipOutputPath '%1'.").arg(effZip);
            } else {
                res.zipFilePath = effZip;
            }
        }
    }

    if (!res.ok) {
        if (outRpcErrorCode) *outRpcErrorCode = kRpcApplicationError;
        if (outErrorMsg) *outErrorMsg = res.errorMessage;
        return {};
    }

    QJsonArray filesArr, warnArr;
    for (const QString& f : res.generatedFiles) filesArr.append(f);
    for (const QString& w : res.warnings) warnArr.append(w);
    for (const QString& w : smWarnings) warnArr.append(w);
    QJsonObject out{
        {QStringLiteral("ok"), true},
        {QStringLiteral("inMemory"), useInMemory},
        {QStringLiteral("packName"), opts.packName},
        {QStringLiteral("outputDir"), res.outputDir},
        {QStringLiteral("zipFilePath"), res.zipFilePath},
        {QStringLiteral("assemblyBodyCount"), res.assemblyBodyCount},
        {QStringLiteral("tubeStepCount"), res.tubeStepCount},
        {QStringLiteral("flatPlateDxfCount"), res.flatPlateDxfCount},
        {QStringLiteral("sheetMetalDxfCount"), res.sheetMetalDxfCount},
        {QStringLiteral("bentTubeYbcCount"), res.bentTubeYbcCount},
        {QStringLiteral("skippedNonFlatCount"), res.skippedNonFlatCount},
        {QStringLiteral("grandTotalMassKg"), round4(res.cutList.grandTotalMassKg)},
        {QStringLiteral("generatedFiles"), filesArr},
        {QStringLiteral("warnings"), warnArr}
    };

    if (!res.zipBytes.isEmpty()) {
        const std::uint32_t crc = TubeCore::ShopPackZipWriter::crc32(
            res.zipBytes.constData(), static_cast<std::size_t>(res.zipBytes.size()));
        out[QStringLiteral("zipByteLength")] = static_cast<qint64>(res.zipBytes.size());
        out[QStringLiteral("zipCrc32Hex")] = QStringLiteral("%1").arg(crc, 8, 16, QLatin1Char('0'));
        const bool returnTcex = params.value(QStringLiteral("returnBinaryTcex")).toBool(false);
        if (returnTcex && outPendingBinary != nullptr) {
            TcexHeaderV1 hdr{};
            hdr.version = 1U;
            hdr.formatEnum = 3U; // 3 = TCEX_ZIP
            hdr.rpcRequestId = rpcRequestId;
            QByteArray frame(reinterpret_cast<const char*>(&hdr), static_cast<qsizetype>(sizeof(hdr)));
            frame.append(res.zipBytes);
            *outPendingBinary = std::move(frame);
            out[QStringLiteral("hasBinaryAttachment")] = true;
            out[QStringLiteral("tcexFormat")] = QStringLiteral("ZIP");
            out[QStringLiteral("tcexFormatEnum")] = 3;
            out[QStringLiteral("rpcRequestId")] = static_cast<qint64>(rpcRequestId);
        } else if (params.value(QStringLiteral("includeZipBase64")).toBool(useInMemory)) {
            out[QStringLiteral("zipBase64")] = QString::fromLatin1(res.zipBytes.toBase64());
        }
    }
    return out;
}

} // namespace TubeCAD::Workspace::detail
