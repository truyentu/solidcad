// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/ShopPackExporter.h
// Layer-2 unified fabrication shop pack exporter (STEP + Tube STEP + YBC CSV + Flat DXF + BOM + Manifest + ZIP).
#pragma once

#include <TubeCAD/TubeCore/CutListGenerator.h>

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::TubeCore {

struct ShopPackExtraEntry {
    QString relativePath;
    QByteArray content;
    bool isSheetMetalDxf = false;
};

struct ShopPackExportOptions {
    QString packName = QStringLiteral("TubeCAD_ShopPack");
    double densityGCm3 = 7.85;
    bool createZipArchive = true;
    bool includeIndividualTubeSteps = true;
    bool includeFlatPlateDxfs = true;
    bool includeYbcCsv = true;
    std::vector<ShopPackExtraEntry> extraFiles;
    std::vector<TopoDS_Shape> extraAssemblyShapes;
};

struct ShopPackExportResult {
    bool ok = false;
    QString outputDir;
    QString zipFilePath;
    int assemblyBodyCount = 0;
    int tubeStepCount = 0;
    int flatPlateDxfCount = 0;
    int sheetMetalDxfCount = 0;
    int bentTubeYbcCount = 0;
    int skippedNonFlatCount = 0;
    QStringList generatedFiles; // relative paths inside outputDir
    QStringList warnings;
    QString errorMessage;
    CutListReport cutList;
    QByteArray zipBytes;
};

class ShopPackExporter {
public:
    static QString sanitizeFileStem(const QString& raw, const QString& fallback = QStringLiteral("item"));

    static ShopPackExportResult exportFabricationPack(
        const Model::PartDocument* doc,
        const TubeFrameAssembly* assembly,
        const QString& outputDir,
        const ShopPackExportOptions& opts = {});

    // Pure in-memory fabrication pack builder (0% host disk I/O — 100% WASM & Web Sandbox safe).
    static ShopPackExportResult exportFabricationPackToBytes(
        const Model::PartDocument* doc,
        const TubeFrameAssembly* assembly,
        const ShopPackExportOptions& opts = {});
};

} // namespace TubeCAD::TubeCore
