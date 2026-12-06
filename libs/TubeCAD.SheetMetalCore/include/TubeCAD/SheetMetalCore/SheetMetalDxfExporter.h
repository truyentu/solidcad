// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetMetalDxfExporter.h
// Layer 2 5-Layer ASCII DXF R12 (AC1009, $INSUNITS=4 mm), Bend_Tables.csv & ShopPack integration.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/TubeCore/ShopPackExporter.h>

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace TubeCAD::SheetMetalCore {

struct SheetMetalDxfOptions {
    bool forceExportOnSelfIntersection = false;
    bool normalizeOriginToZero = true;
    double dedupeTolMm = 0.005;
    double closureTolMm = 0.001;
    FlatPatternOptions flatOptions;
};

struct SheetMetalDxfResult {
    bool ok = false;
    bool blockedByDfm = false;
    QString errorCode;
    QString errorMessage;
    QStringList warnings;
    QByteArray dxfBytes;
    int outerSegmentCount = 0;
    int innerSegmentCount = 0;
    int bendUpCount = 0;
    int bendDownCount = 0;
    int etchSegmentCount = 0;
    int dedupedSegmentCount = 0;
    FlatPatternProjection2D flatPattern;
    PressBrakeDfmReport dfmReport;
};

class SheetMetalDxfExporter {
public:
    static SheetMetalDxfResult exportPartToDxfBytes(
        const SheetMetalPart& part,
        const SheetMetalDxfOptions& opts = {});

    static SheetMetalDxfResult exportPartToDxfFile(
        const SheetMetalPart& part,
        const QString& outputPath,
        const SheetMetalDxfOptions& opts = {});

    static QString formatBendTablesCsv(const SheetMetalPart& part);
    static QString formatBendTablesCsv(const SheetMetalAssembly& assembly);

    // Populates ShopPackExportOptions::extraFiles (SheetMetal_FlatPatterns_1to1/*.dxf + Bend_Tables.csv)
    // and extraAssemblyShapes (folded 3D B-Rep) without creating any TubeCore -> SheetMetalCore cycle.
    static bool appendAssemblyToShopPack(
        const SheetMetalAssembly& assembly,
        TubeCore::ShopPackExportOptions& inoutShopOpts,
        const SheetMetalDxfOptions& dxfOpts = {},
        QStringList* outWarnings = nullptr,
        QString* errorOut = nullptr);
};

} // namespace TubeCAD::SheetMetalCore
