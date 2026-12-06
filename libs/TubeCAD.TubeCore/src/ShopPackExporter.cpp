// libs/TubeCAD.TubeCore/src/ShopPackExporter.cpp
#include <TubeCAD/TubeCore/ShopPackExporter.h>
#include <TubeCAD/TubeCore/ShopPackZipWriter.h>

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <set>
#include <vector>

namespace TubeCAD::TubeCore {

namespace {

bool writeBytesAtomically(const QString& path, const QByteArray& data, QString& errOut)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        errOut = QStringLiteral("Cannot open '%1': %2").arg(path, file.errorString());
        return false;
    }
    if (file.write(data) != data.size()) {
        file.cancelWriting();
        errOut = QStringLiteral("Incomplete write to '%1'.").arg(path);
        return false;
    }
    if (!file.commit()) {
        errOut = QStringLiteral("Atomic commit failed for '%1': %2").arg(path, file.errorString());
        return false;
    }
    return true;
}

QString makeUniqueName(const QString& stem, std::set<QString>& usedLower)
{
    QString candidate = stem;
    int suffix = 2;
    while (usedLower.count(candidate.toLower()) > 0) {
        candidate = QStringLiteral("%1_%2").arg(stem).arg(suffix++);
    }
    usedLower.insert(candidate.toLower());
    return candidate;
}

} // namespace

QString ShopPackExporter::sanitizeFileStem(const QString& raw, const QString& fallback)
{
    QString out;
    out.reserve(raw.size());
    for (const QChar ch : raw.trimmed()) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('-')) {
            out.append(ch);
        } else if (ch.isSpace() || ch == QLatin1Char('.') || ch == QLatin1Char('/')) {
            if (!out.isEmpty() && out.back() != QLatin1Char('_')) out.append(QLatin1Char('_'));
        }
    }
    while (out.endsWith(QLatin1Char('_'))) out.chop(1);
    return out.isEmpty() ? fallback : out;
}

ShopPackExportResult ShopPackExporter::exportFabricationPack(
    const Model::PartDocument* doc,
    const TubeFrameAssembly* assembly,
    const QString& outputDir,
    const ShopPackExportOptions& opts)
{
    ShopPackExportResult res;
    res.outputDir = outputDir.trimmed();
    if (res.outputDir.isEmpty()) {
        res.errorMessage = QStringLiteral("Shop Pack output directory is empty.");
        return res;
    }

    QDir rootDir(res.outputDir);
    if (!rootDir.exists() && !rootDir.mkpath(QStringLiteral("."))) {
        res.errorMessage = QStringLiteral("Cannot create output directory '%1'.").arg(res.outputDir);
        return res;
    }

    res.cutList = CutListGenerator::generate(doc, assembly, opts.densityGCm3);

    // Collect combined assembly shapes (Active Solid Bodies + Tube Members)
    std::vector<TopoDS_Shape> assemblyShapes;
    if (doc) {
        for (const auto& b : doc->bodyRegistry().activeBodies()) {
            if (!b.shape.IsNull()) assemblyShapes.push_back(b.shape);
        }
    }
    if (assembly) {
        for (const auto& m : assembly->members()) {
            if (!m.activeShape().IsNull()) assemblyShapes.push_back(m.activeShape());
        }
    }
    for (const auto& extraS : opts.extraAssemblyShapes) {
        if (!extraS.IsNull()) assemblyShapes.push_back(extraS);
    }
    if (assemblyShapes.empty() && opts.extraFiles.empty()) {
        res.errorMessage = QStringLiteral("Nothing to export: no active solid bodies, tube members, or sheet metal parts.");
        return res;
    }

    ShopPackZipWriter zip;
    auto recordGenerated = [&](const QString& relPath, const QString& absPath) {
        res.generatedFiles.push_back(relPath);
        if (opts.createZipArchive) {
            QString zErr;
            if (!zip.addFile(relPath, absPath, &zErr)) {
                res.warnings.push_back(zErr);
            }
        }
    };

    // 1. Frame_Assembly.step
    if (!assemblyShapes.empty()) {
        Model::StepExportOptions sOpts;
        sOpts.unit = QStringLiteral("MM");
        sOpts.validateBRep = false;
        const QString rel = QStringLiteral("Frame_Assembly.step");
        const QString abs = rootDir.filePath(rel);
        const auto sRes = Model::StepPartExporter::exportShapes(assemblyShapes, abs, sOpts);
        if (!sRes.ok) {
            res.errorMessage = QStringLiteral("Frame_Assembly.step export failed: %1").arg(sRes.errorMessage);
            return res;
        }
        res.assemblyBodyCount = sRes.exportedBodyCount;
        recordGenerated(rel, abs);
    }

    // 2. Tubes_STEP/<name>.step (individual laser tube STEP files)
    if (opts.includeIndividualTubeSteps && assembly && !assembly->members().empty()) {
        rootDir.mkpath(QStringLiteral("Tubes_STEP"));
        std::set<QString> usedNames;
        Model::StepExportOptions tOpts;
        tOpts.unit = QStringLiteral("MM");
        tOpts.validateBRep = false;
        for (const auto& m : assembly->members()) {
            if (m.activeShape().IsNull()) continue;
            const QString stem = makeUniqueName(
                sanitizeFileStem(m.name(), QStringLiteral("Tube_%1").arg(m.id)), usedNames);
            const QString rel = QStringLiteral("Tubes_STEP/%1.step").arg(stem);
            const QString abs = rootDir.filePath(rel);
            const auto tRes = Model::StepPartExporter::exportShapes({m.activeShape()}, abs, tOpts);
            if (tRes.ok) {
                ++res.tubeStepCount;
                recordGenerated(rel, abs);
            } else {
                res.warnings.push_back(QStringLiteral("Skipped tube STEP '%1': %2").arg(m.name(), tRes.errorMessage));
            }
        }
    }

    // 3. YBC_Tables.csv (STRICT DEC-SC-004: BentTube ONLY, 0 CutWeld rows)
    if (opts.includeYbcCsv && assembly) {
        int bentCount = 0;
        for (const auto& m : assembly->members()) {
            if (m.kind == TubeMemberKind::BentTube) ++bentCount;
        }
        res.bentTubeYbcCount = bentCount;
        const QString ybcCsv = CutListGenerator::formatYbcTablesCsv(*assembly);
        const QString rel = QStringLiteral("YBC_Tables.csv");
        const QString abs = rootDir.filePath(rel);
        QString ioErr;
        if (!writeBytesAtomically(abs, ybcCsv.toUtf8(), ioErr)) {
            res.errorMessage = ioErr;
            return res;
        }
        recordGenerated(rel, abs);
    }

    // 4. FlatPlates_1to1/<name>_t<mm>_x<qty>.dxf
    if (opts.includeFlatPlateDxfs && !res.cutList.plateRows.empty()) {
        rootDir.mkpath(QStringLiteral("FlatPlates_1to1"));
        std::set<QString> usedPlateNames;
        for (const auto& p : res.cutList.plateRows) {
            const QString base = sanitizeFileStem(p.name, QStringLiteral("Plate_%1").arg(p.itemNo));
            const QString tStr = QString::number(p.thicknessMm, 'f', 1).replace(QLatin1Char('.'), QLatin1Char('p'));
            const QString stem = makeUniqueName(
                QStringLiteral("%1_t%2mm_x%3").arg(base, tStr).arg(p.qty), usedPlateNames);
            const QString rel = QStringLiteral("FlatPlates_1to1/%1.dxf").arg(stem);
            const QString abs = rootDir.filePath(rel);
            const auto dxfRes = Model::FlatPlateDxfExporter::exportShapeToDxf(p.representativeShape, abs);
            if (dxfRes.success) {
                ++res.flatPlateDxfCount;
                recordGenerated(rel, abs);
            } else {
                res.warnings.push_back(QStringLiteral("Skipped plate DXF '%1': %2").arg(p.name, dxfRes.errorMessage));
            }
        }
    }
    res.skippedNonFlatCount = static_cast<int>(res.cutList.nonFlatRows.size());
    for (const auto& nf : res.cutList.nonFlatRows) {
        res.warnings.push_back(
            QStringLiteral("Non-flat CNC solid '%1' excluded from 2D DXF (%2) — included in Frame_Assembly.step.")
                .arg(nf.name, nf.nonFlatReason));
    }

    // 5. CutList_BOM.csv
    {
        const QString csv = CutListGenerator::formatCutListCsv(res.cutList);
        const QString rel = QStringLiteral("CutList_BOM.csv");
        const QString abs = rootDir.filePath(rel);
        QString ioErr;
        if (!writeBytesAtomically(abs, csv.toUtf8(), ioErr)) {
            res.errorMessage = ioErr;
            return res;
        }
        recordGenerated(rel, abs);
    }

    // 5b. Extra domain files (e.g. SheetMetal_FlatPatterns_1to1/*.dxf + Bend_Tables.csv)
    for (const auto& ef : opts.extraFiles) {
        if (ef.relativePath.trimmed().isEmpty()) continue;
        const QString abs = rootDir.filePath(ef.relativePath);
        QFileInfo fi(abs);
        rootDir.mkpath(fi.dir().path());
        QString ioErr;
        if (!writeBytesAtomically(abs, ef.content, ioErr)) {
            res.errorMessage = ioErr;
            return res;
        }
        if (ef.isSheetMetalDxf) ++res.sheetMetalDxfCount;
        recordGenerated(ef.relativePath, abs);
    }

    // 6. Pack_Manifest.json
    {
        QJsonObject man;
        man[QStringLiteral("schema")] = QStringLiteral("tubecad.shop_pack.v1");
        man[QStringLiteral("packName")] = opts.packName;
        man[QStringLiteral("units")] = QStringLiteral("mm");
        man[QStringLiteral("densityGCm3")] = res.cutList.densityGCm3;
        man[QStringLiteral("assemblyBodyCount")] = res.assemblyBodyCount;
        man[QStringLiteral("tubeCount")] = res.cutList.totalTubeCount;
        man[QStringLiteral("bentTubeYbcCount")] = res.bentTubeYbcCount;
        man[QStringLiteral("tubeStepCount")] = res.tubeStepCount;
        man[QStringLiteral("flatPlateGroupCount")] = static_cast<int>(res.cutList.plateRows.size());
        man[QStringLiteral("flatPlateTotalQty")] = res.cutList.totalPlateCount;
        man[QStringLiteral("flatPlateDxfCount")] = res.flatPlateDxfCount;
        man[QStringLiteral("sheetMetalDxfCount")] = res.sheetMetalDxfCount;
        man[QStringLiteral("skippedNonFlatCount")] = res.skippedNonFlatCount;
        man[QStringLiteral("grandTotalMassKg")] = res.cutList.grandTotalMassKg;
        QJsonArray filesArr;
        for (const QString& f : res.generatedFiles) filesArr.append(f);
        filesArr.append(QStringLiteral("Pack_Manifest.json"));
        man[QStringLiteral("files")] = filesArr;
        QJsonArray warnArr;
        for (const QString& w : res.warnings) warnArr.append(w);
        man[QStringLiteral("warnings")] = warnArr;

        const QString rel = QStringLiteral("Pack_Manifest.json");
        const QString abs = rootDir.filePath(rel);
        QString ioErr;
        if (!writeBytesAtomically(abs, QJsonDocument(man).toJson(QJsonDocument::Indented), ioErr)) {
            res.errorMessage = ioErr;
            return res;
        }
        recordGenerated(rel, abs);
    }

    // 7. Optional PKZIP archive (D1: folder + .zip archive)
    if (opts.createZipArchive) {
        const QString zipName = sanitizeFileStem(opts.packName, QStringLiteral("TubeCAD_ShopPack")) + QStringLiteral(".zip");
        const QString zipAbs = rootDir.filePath(zipName);
        QString zErr;
        if (!zip.writeToFile(zipAbs, &zErr)) {
            res.errorMessage = zErr;
            return res;
        }
        res.zipFilePath = zipAbs;
    }

    res.ok = true;
    return res;
}

ShopPackExportResult ShopPackExporter::exportFabricationPackToBytes(
    const Model::PartDocument* doc,
    const TubeFrameAssembly* assembly,
    const ShopPackExportOptions& opts)
{
    ShopPackExportResult res;
    res.cutList = CutListGenerator::generate(doc, assembly, opts.densityGCm3);

    std::vector<TopoDS_Shape> assemblyShapes;
    if (doc) {
        for (const auto& b : doc->bodyRegistry().activeBodies()) {
            if (!b.shape.IsNull()) assemblyShapes.push_back(b.shape);
        }
    }
    if (assembly) {
        for (const auto& m : assembly->members()) {
            if (!m.activeShape().IsNull()) assemblyShapes.push_back(m.activeShape());
        }
    }
    for (const auto& extraS : opts.extraAssemblyShapes) {
        if (!extraS.IsNull()) assemblyShapes.push_back(extraS);
    }
    if (assemblyShapes.empty() && opts.extraFiles.empty()) {
        res.errorMessage = QStringLiteral("Nothing to export: no active solid bodies, tube members, or sheet metal parts.");
        return res;
    }

    ShopPackZipWriter zip;
    auto addMemFile = [&](const QString& relPath, const QByteArray& bytes) {
        res.generatedFiles.push_back(relPath);
        zip.addEntry(relPath, bytes);
    };

    // 1. Frame_Assembly.step (pure in-memory STEPControl_Writer::WriteStream)
    if (!assemblyShapes.empty()) {
        Model::StepExportOptions sOpts;
        sOpts.unit = QStringLiteral("MM");
        sOpts.validateBRep = false;
        QByteArray stepBytes;
        const auto sRes = Model::StepPartExporter::exportShapesToBytes(assemblyShapes, sOpts, &stepBytes);
        if (!sRes.ok || stepBytes.isEmpty()) {
            res.errorMessage = QStringLiteral("Frame_Assembly.step export failed: %1").arg(sRes.errorMessage);
            return res;
        }
        res.assemblyBodyCount = sRes.exportedBodyCount;
        addMemFile(QStringLiteral("Frame_Assembly.step"), stepBytes);
    }

    // 2. Tubes_STEP/<name>.step
    if (opts.includeIndividualTubeSteps && assembly && !assembly->members().empty()) {
        std::set<QString> usedNames;
        Model::StepExportOptions tOpts;
        tOpts.unit = QStringLiteral("MM");
        tOpts.validateBRep = false;
        for (const auto& m : assembly->members()) {
            if (m.activeShape().IsNull()) continue;
            const QString stem = makeUniqueName(
                sanitizeFileStem(m.name(), QStringLiteral("Tube_%1").arg(m.id)), usedNames);
            QByteArray tBytes;
            const auto tRes = Model::StepPartExporter::exportShapesToBytes({m.activeShape()}, tOpts, &tBytes);
            if (tRes.ok && !tBytes.isEmpty()) {
                ++res.tubeStepCount;
                addMemFile(QStringLiteral("Tubes_STEP/%1.step").arg(stem), tBytes);
            } else {
                res.warnings.push_back(QStringLiteral("Skipped tube STEP '%1': %2").arg(m.name(), tRes.errorMessage));
            }
        }
    }

    // 3. YBC_Tables.csv (STRICT DEC-SC-004: BentTube ONLY, 0 CutWeld rows)
    if (opts.includeYbcCsv && assembly) {
        int bentCount = 0;
        for (const auto& m : assembly->members()) {
            if (m.kind == TubeMemberKind::BentTube) ++bentCount;
        }
        res.bentTubeYbcCount = bentCount;
        addMemFile(QStringLiteral("YBC_Tables.csv"), CutListGenerator::formatYbcTablesCsv(*assembly).toUtf8());
    }

    // 4. FlatPlates_1to1/<name>_t<mm>_x<qty>.dxf
    if (opts.includeFlatPlateDxfs && !res.cutList.plateRows.empty()) {
        std::set<QString> usedPlateNames;
        for (const auto& p : res.cutList.plateRows) {
            const QString base = sanitizeFileStem(p.name, QStringLiteral("Plate_%1").arg(p.itemNo));
            const QString tStr = QString::number(p.thicknessMm, 'f', 1).replace(QLatin1Char('.'), QLatin1Char('p'));
            const QString stem = makeUniqueName(
                QStringLiteral("%1_t%2mm_x%3").arg(base, tStr).arg(p.qty), usedPlateNames);
            const auto dxfRes = Model::FlatPlateDxfExporter::exportShapeToDxfBytes(p.representativeShape);
            if (dxfRes.success && !dxfRes.dxfBytes.isEmpty()) {
                ++res.flatPlateDxfCount;
                addMemFile(QStringLiteral("FlatPlates_1to1/%1.dxf").arg(stem), dxfRes.dxfBytes);
            } else {
                res.warnings.push_back(QStringLiteral("Skipped plate DXF '%1': %2").arg(p.name, dxfRes.errorMessage));
            }
        }
    }
    res.skippedNonFlatCount = static_cast<int>(res.cutList.nonFlatRows.size());
    for (const auto& nf : res.cutList.nonFlatRows) {
        res.warnings.push_back(
            QStringLiteral("Non-flat CNC solid '%1' excluded from 2D DXF (%2) — included in Frame_Assembly.step.")
                .arg(nf.name, nf.nonFlatReason));
    }

    // 5. CutList_BOM.csv
    addMemFile(QStringLiteral("CutList_BOM.csv"), CutListGenerator::formatCutListCsv(res.cutList).toUtf8());

    // 5b. Extra domain files (e.g. SheetMetal_FlatPatterns_1to1/*.dxf + Bend_Tables.csv)
    for (const auto& ef : opts.extraFiles) {
        if (ef.relativePath.trimmed().isEmpty()) continue;
        if (ef.isSheetMetalDxf) ++res.sheetMetalDxfCount;
        addMemFile(ef.relativePath, ef.content);
    }

    // 6. Pack_Manifest.json
    {
        QJsonObject man;
        man[QStringLiteral("schema")] = QStringLiteral("tubecad.shop_pack.v1");
        man[QStringLiteral("packName")] = opts.packName;
        man[QStringLiteral("units")] = QStringLiteral("mm");
        man[QStringLiteral("densityGCm3")] = res.cutList.densityGCm3;
        man[QStringLiteral("assemblyBodyCount")] = res.assemblyBodyCount;
        man[QStringLiteral("tubeCount")] = res.cutList.totalTubeCount;
        man[QStringLiteral("bentTubeYbcCount")] = res.bentTubeYbcCount;
        man[QStringLiteral("tubeStepCount")] = res.tubeStepCount;
        man[QStringLiteral("flatPlateGroupCount")] = static_cast<int>(res.cutList.plateRows.size());
        man[QStringLiteral("flatPlateTotalQty")] = res.cutList.totalPlateCount;
        man[QStringLiteral("flatPlateDxfCount")] = res.flatPlateDxfCount;
        man[QStringLiteral("sheetMetalDxfCount")] = res.sheetMetalDxfCount;
        man[QStringLiteral("skippedNonFlatCount")] = res.skippedNonFlatCount;
        man[QStringLiteral("grandTotalMassKg")] = res.cutList.grandTotalMassKg;
        QJsonArray filesArr;
        for (const QString& f : res.generatedFiles) filesArr.append(f);
        filesArr.append(QStringLiteral("Pack_Manifest.json"));
        man[QStringLiteral("files")] = filesArr;
        QJsonArray warnArr;
        for (const QString& w : res.warnings) warnArr.append(w);
        man[QStringLiteral("warnings")] = warnArr;
        addMemFile(QStringLiteral("Pack_Manifest.json"), QJsonDocument(man).toJson(QJsonDocument::Indented));
    }

    res.zipBytes = zip.buildZipBytes();
    if (res.zipBytes.isEmpty()) {
        res.errorMessage = QStringLiteral("Failed to build in-memory Shop Pack PKZIP bytes.");
        return res;
    }
    res.ok = true;
    return res;
}

} // namespace TubeCAD::TubeCore
