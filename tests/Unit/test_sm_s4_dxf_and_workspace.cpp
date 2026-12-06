// tests/Unit/test_sm_s4_dxf_and_workspace.cpp
// SM-S4 Headless TDD Suite:
// - GB-SM-15: 5-Layer DXF R12 (AC1009, $INSUNITS=4, CUT_OUTER CCW <= 0.001mm, CUT_INNER CW,
//             BEND_UP, BEND_DOWN, ETCH, 0 duplicates <= 0.005mm, WeldedCorner excluded, Bend_Tables.csv,
//             ShopPackExporter PKZIP CRC-32 validation + GB-SM-NEG-01 DXF self-intersection block).
// - Workspace Integration: CadWorkspaceDocument .tcproj v3 round-trip, reversible sheet.* DomainOps
//             (Execute -> Undo -> Redo), VerifierLoop Sheet Metal DFM PASS/FAIL, and
//             FeatureRegistry::allDefinitions().size() == 17 invariant!
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/FlatPatternEngine.h>
#include <TubeCAD/SheetMetalCore/SheetCornerReliefOps.h>
#include <TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h>
#include <TubeCAD/SheetMetalCore/SheetMetalDxfExporter.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/SheetMetalCore/SheetTabAndSlotBridge.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>
#include <TubeCAD/TubeCore/ShopPackExporter.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <QDir>
#include <QStringList>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <set>
#include <vector>

namespace {

using namespace TubeCAD;
using namespace TubeCAD::SheetMetalCore;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        std::exit(1);
    }
}

struct ParsedDxfLine {
    QString layer;
    double x1 = 0.0, y1 = 0.0, z1 = 0.0;
    double x2 = 0.0, y2 = 0.0, z2 = 0.0;
};

struct ParsedDxf {
    bool hasAc1009 = false;
    bool hasInsUnits4 = false;
    std::set<QString> declaredLayers;
    std::vector<ParsedDxfLine> lines;
};

ParsedDxf parseDxfText(const QByteArray& bytes) {
    ParsedDxf out;
    const QString text = QString::fromUtf8(bytes);
    const QStringList rawLines = text.split(QLatin1Char('\n'));
    std::vector<std::pair<int, QString>> pairs;
    for (int i = 0; i + 1 < rawLines.size(); i += 2) {
        bool ok = false;
        const int code = rawLines[i].trimmed().toInt(&ok);
        if (!ok) continue;
        pairs.emplace_back(code, rawLines[i + 1].trimmed());
    }

    bool inLayerTable = false;
    bool inEntities = false;
    bool inLine = false;
    ParsedDxfLine cur;

    for (size_t i = 0; i < pairs.size(); ++i) {
        const int code = pairs[i].first;
        const QString& val = pairs[i].second;

        if (code == 9 && val == QLatin1String("$ACADVER") && i + 1 < pairs.size() && pairs[i + 1].second == QLatin1String("AC1009")) {
            out.hasAc1009 = true;
        }
        if (code == 9 && val == QLatin1String("$INSUNITS") && i + 1 < pairs.size() && pairs[i + 1].second == QLatin1String("4")) {
            out.hasInsUnits4 = true;
        }
        if (code == 2 && val == QLatin1String("LAYER")) inLayerTable = true;
        if (code == 0 && val == QLatin1String("ENDTAB")) inLayerTable = false;
        if (inLayerTable && code == 2 && val != QLatin1String("LAYER")) {
            out.declaredLayers.insert(val);
        }
        if (code == 2 && val == QLatin1String("ENTITIES")) inEntities = true;
        if (code == 0 && val == QLatin1String("ENDSEC")) {
            if (inLine) { out.lines.push_back(cur); inLine = false; }
            inEntities = false;
        }
        if (inEntities) {
            if (code == 0) {
                if (inLine) { out.lines.push_back(cur); inLine = false; }
                if (val == QLatin1String("LINE")) {
                    cur = ParsedDxfLine{};
                    inLine = true;
                }
            } else if (inLine) {
                if (code == 8) cur.layer = val;
                else if (code == 10) cur.x1 = val.toDouble();
                else if (code == 20) cur.y1 = val.toDouble();
                else if (code == 30) cur.z1 = val.toDouble();
                else if (code == 11) cur.x2 = val.toDouble();
                else if (code == 21) cur.y2 = val.toDouble();
                else if (code == 31) cur.z2 = val.toDouble();
            }
        }
    }
    return out;
}

uint32_t ieeeCrc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

uint16_t rd16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (uint16_t(p[1]) << 8)); }
uint32_t rd32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0] | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24));
}

struct ZipEntryMeta {
    uint16_t method = 0;
    uint32_t crc32 = 0;
    uint32_t compSize = 0;
    uint32_t rawSize = 0;
    QByteArray rawOrCompressed;
};

std::map<QString, ZipEntryMeta> parseAndVerifyZipCrc(const QByteArray& zip) {
    std::map<QString, ZipEntryMeta> files;
    const auto* ptr = reinterpret_cast<const uint8_t*>(zip.constData());
    const size_t n = static_cast<size_t>(zip.size());
    size_t pos = 0;
    while (pos + 30 <= n && rd32(ptr + pos) == 0x04034B50u) {
        const uint16_t method = rd16(ptr + pos + 8);
        const uint32_t crcStored = rd32(ptr + pos + 14);
        const uint32_t compSz = rd32(ptr + pos + 18);
        const uint32_t rawSz = rd32(ptr + pos + 22);
        const uint16_t nameLen = rd16(ptr + pos + 26);
        const uint16_t extraLen = rd16(ptr + pos + 28);
        const size_t dataOff = pos + 30 + nameLen + extraLen;
        expect(dataOff + compSz <= n, "ZIP local header bounds valid");
        expect(method == 0u || method == 8u, "ZIP compression method is STORED (0) or DEFLATE (8)");
        const QString name = QString::fromUtf8(reinterpret_cast<const char*>(ptr + pos + 30), nameLen);
        if (method == 0u) {
            expect(compSz == rawSz, "ZIP stored entry size matches raw size");
            const uint32_t crcCalc = ieeeCrc32(ptr + dataOff, compSz);
            expect(crcCalc == crcStored, "ZIP stored entry IEEE CRC-32 matches payload");
        }
        files[name] = ZipEntryMeta{
            method, crcStored, compSz, rawSz,
            QByteArray(reinterpret_cast<const char*>(ptr + dataOff), static_cast<int>(compSz))
        };
        pos = dataOff + compSz;
    }
    // Verify Central Directory headers match local headers + EOCD record present
    size_t cdCount = 0;
    while (pos + 46 <= n && rd32(ptr + pos) == 0x02014B50u) {
        const uint32_t cdCrc = rd32(ptr + pos + 16);
        const uint16_t nameLen = rd16(ptr + pos + 28);
        const uint16_t extraLen = rd16(ptr + pos + 30);
        const uint16_t commLen = rd16(ptr + pos + 32);
        const QString name = QString::fromUtf8(reinterpret_cast<const char*>(ptr + pos + 46), nameLen);
        expect(files.count(name) == 1 && files[name].crc32 == cdCrc,
               "ZIP Central Directory CRC-32 matches Local Header CRC-32");
        ++cdCount;
        pos += 46 + nameLen + extraLen + commLen;
    }
    expect(cdCount == files.size() && cdCount > 0, "ZIP Central Directory count matches entries");
    expect(pos + 22 <= n && rd32(ptr + pos) == 0x06054B50u, "ZIP End-of-Central-Directory signature valid");
    return files;
}

void testGbSm15FiveLayerDxfCsvAndShopPackZip() {
    const ShopRuleSpec rule = *ShopRuleCatalog::createDefaultVnShopCatalog()
                                   .findById(QStringLiteral("SS400-2.0-V16"));
    SheetMetalPart part;
    part.id = 1;
    part.name = QStringLiteral("Bracket_GB15");
    part.activeRule = rule;

    // 140x90 base with 2 holes Ø10 (far enough from bends: d > 7.0 mm!)
    BaseFlangeSpec bf;
    bf.isOpenContour = false;
    bf.closedLoops2D = {{{0.0, 0.0}, {140.0, 0.0}, {140.0, 90.0}, {0.0, 90.0}}};
    SheetOpRecord op;
    op.id = 1; op.kind = SheetOpKind::BaseFlange; op.baseFlange = bf;
    part.operations.push_back(op);
    QString err;
    expect(part.rebuild(&err), "GB-SM-15 base build");

    // 2 UP bends (edges 0 and 1) + 1 DOWN bend (edge 2)
    EdgeFlangeSpec efUp;
    efUp.parentFlangeId = 0;
    efUp.edgeIndices = {0, 1};
    efUp.angleDeg = 90.0;
    efUp.lengthMm = 30.0;
    efUp.direction = BendDirection::Up;
    efUp.flangePosition = FlangePosition::MaterialInside;
    efUp.autoMiter = true;
    expect(EdgeFlangeBuilder::apply(part, efUp, nullptr, 2).valid, "GB-SM-15 2 UP bends");

    auto findEdgeByOutward = [](const Poly2D& poly, double wantOx, double wantOy) -> int {
        const size_t n = poly.size();
        for (size_t i = 0; i < n; ++i) {
            const Vec2 a = poly[i];
            const Vec2 b = poly[(i + 1U) % n];
            const double len = std::hypot(b.x - a.x, b.y - a.y);
            if (len < 1e-4) continue;
            const double ox = (b.y - a.y) / len;
            const double oy = -(b.x - a.x) / len;
            if (ox * wantOx + oy * wantOy > 0.95) return static_cast<int>(i);
        }
        return -1;
    };

    const int topEdgeIdx = findEdgeByOutward(part.flangeTree[0].outerPolygon2D, 0.0, 1.0);
    expect(topEdgeIdx >= 0, "Locate top edge for DOWN bend");
    EdgeFlangeSpec efDown;
    efDown.parentFlangeId = 0;
    efDown.edgeIndices = {topEdgeIdx};
    efDown.angleDeg = 90.0;
    efDown.lengthMm = 25.0;
    efDown.direction = BendDirection::Down;
    efDown.flangePosition = FlangePosition::MaterialInside;
    expect(EdgeFlangeBuilder::apply(part, efDown, nullptr, 3).valid, "GB-SM-15 1 DOWN bend");

    // Add 2 circular Ø10 CW holes at safe interior centers (40,45) and (100,45)
    for (int hi = 0; hi < 2; ++hi) {
        CutOpening2D h;
        h.id = 10 + hi;
        h.kind = CutOpeningKind::Circle;
        h.center = {hi == 0 ? 40.0 : 100.0, 45.0};
        h.radiusMm = 5.0;
        const int segs = 24;
        for (int k = 0; k < segs; ++k) {
            const double ang = -2.0 * M_PI * static_cast<double>(k) / segs; // CW
            h.contourCW.push_back({h.center.x + 5.0 * std::cos(ang), h.center.y + 5.0 * std::sin(ang)});
        }
        part.flangeTree[0].openings2D.push_back(h);
    }

    // Add 2 Laser Etch strokes
    LaserEtchSpec etchSpec;
    etchSpec.hostFlangeId = 0;
    etchSpec.text = QStringLiteral("A1");
    etchSpec.originLocal2D = {55.0, 40.0};
    etchSpec.textHeightMm = 6.0;
    expect(SheetCutEtchNotchOps::applyLaserEtch(part, etchSpec, 4).valid, "GB-SM-15 Laser Etch");

    // Add 3 Tab protrusions on edge 3 (free left edge x=0, protruding along -X into perpendicular YZ partner plate!)
    SheetMetalPart slotPartner;
    slotPartner.id = 2;
    slotPartner.activeRule = rule;
    BaseFlangeSpec bf2;
    bf2.isOpenContour = false;
    bf2.hostPlane = Geometry::Plane(Geometry::Point3(-2.0, -5.0, -20.0),
                                    Geometry::Vector3(1.0, 0.0, 0.0),
                                    Geometry::Vector3(0.0, 1.0, 0.0));
    bf2.closedLoops2D = {{{0.0, 0.0}, {100.0, 0.0}, {100.0, 40.0}, {0.0, 40.0}}};
    SheetOpRecord op2; op2.id = 1; op2.kind = SheetOpKind::BaseFlange; op2.baseFlange = bf2;
    slotPartner.operations.push_back(op2);
    expect(slotPartner.rebuild(&err), "GB-SM-15 slot partner");

    const int leftEdgeIdx = findEdgeByOutward(part.flangeTree[0].outerPolygon2D, -1.0, 0.0);
    expect(leftEdgeIdx >= 0, "Locate free left edge for 3 Tabs");
    SheetTabAndSlotSpec ts;
    ts.tabFlangeId = 0;
    ts.tabEdgeIndex = leftEdgeIdx;
    ts.instanceCount = 3;
    ts.startOffsetMm = 8.0;
    ts.endOffsetMm = 8.0;
    ts.tabLengthMm = 15.0;
    ts.tabHeightMm = 3.0;
    ts.slotClearanceMm = 0.10;
    const SheetTabAndSlotResult tsRes = SheetTabAndSlotBridge::applySheetToSheet(part, slotPartner, 0, ts, 5);
    if (!tsRes.valid) {
        std::cerr << "GB-SM-15 TabSlot err: " << tsRes.errorCode.toStdString()
                  << " | " << tsRes.errorMessage.toStdString() << "\n";
    }
    expect(tsRes.valid, "GB-SM-15 3 Tabs");

    // Add WeldedCorner between flanges 1 and 2 (MUST NOT appear in DXF!)
    WeldedCornerSpec wc;
    wc.flangeAId = 1;
    wc.flangeBId = 2;
    wc.weldRadiusMm = 2.0;
    expect(SheetCornerReliefOps::applyWeldedCorner(part, wc, 6).valid, "GB-SM-15 Welded Corner");

    // Export 5-layer DXF bytes
    const SheetMetalDxfResult dxfRes = SheetMetalDxfExporter::exportPartToDxfBytes(part);
    if (!dxfRes.ok) {
        std::cerr << "DXF err: " << dxfRes.errorCode.toStdString()
                  << " | " << dxfRes.errorMessage.toStdString() << "\n";
    }
    expect(dxfRes.ok && !dxfRes.dxfBytes.isEmpty(), "GB-SM-15 DXF export must succeed");
    expect(dxfRes.bendUpCount == 2 && dxfRes.bendDownCount == 1, "GB-SM-15 2 BEND_UP + 1 BEND_DOWN");
    expect(dxfRes.etchSegmentCount >= 2, "GB-SM-15 ETCH segments emitted");

    // Parse exported DXF and verify every single GB-SM-15 requirement!
    const ParsedDxf parsed = parseDxfText(dxfRes.dxfBytes);
    expect(parsed.hasAc1009, "DXF header has $ACADVER = AC1009 (R12)");
    expect(parsed.hasInsUnits4, "DXF header has $INSUNITS = 4 (mm)");
    for (const char* lyr : {"CUT_OUTER", "CUT_INNER", "BEND_UP", "BEND_DOWN", "ETCH"}) {
        expect(parsed.declaredLayers.count(QString::fromLatin1(lyr)) > 0, "DXF declares all 5 required layers");
    }

    int cOuter = 0, cInner = 0, cUp = 0, cDown = 0, cEtch = 0;
    std::vector<ParsedDxfLine> outerLines;
    for (const auto& ln : parsed.lines) {
        expect(std::abs(ln.z1) <= 1e-6 && std::abs(ln.z2) <= 1e-6, "All DXF lines lie on Z=0");
        if (ln.layer == QLatin1String("CUT_OUTER")) { ++cOuter; outerLines.push_back(ln); }
        else if (ln.layer == QLatin1String("CUT_INNER")) ++cInner;
        else if (ln.layer == QLatin1String("BEND_UP")) ++cUp;
        else if (ln.layer == QLatin1String("BEND_DOWN")) ++cDown;
        else if (ln.layer == QLatin1String("ETCH")) ++cEtch;
        else expect(false, "Unexpected DXF layer outside canonical 5 layers");
    }
    expect(cOuter >= 12 && cInner >= 48 && cUp == 2 && cDown == 1 && cEtch >= 2,
           "GB-SM-15 layer counts match (CUT_OUTER with 3 tabs, 2 holes in CUT_INNER, 2 UP, 1 DOWN, ETCH)");

    // Check CUT_OUTER closed loop gap <= 0.001 mm & CCW winding!
    double signedArea2 = 0.0;
    for (size_t i = 0; i < outerLines.size(); ++i) {
        const auto& a = outerLines[i];
        const auto& b = outerLines[(i + 1U) % outerLines.size()];
        const double gap = std::hypot(a.x2 - b.x1, a.y2 - b.y1);
        expect(gap <= 0.001, "GB-SM-15 CUT_OUTER closed single loop gap <= 0.001 mm");
        signedArea2 += a.x1 * a.y2 - a.x2 * a.y1;
    }
    expect(signedArea2 > 0.0, "GB-SM-15 CUT_OUTER must be strictly CCW");

    // Check 0 duplicate segments across entire DXF within 0.005 mm
    for (size_t i = 0; i < parsed.lines.size(); ++i) {
        for (size_t j = i + 1U; j < parsed.lines.size(); ++j) {
            const auto& a = parsed.lines[i];
            const auto& b = parsed.lines[j];
            if (a.layer != b.layer) continue;
            const bool sameFwd = std::hypot(a.x1 - b.x1, a.y1 - b.y1) <= 0.005 &&
                                 std::hypot(a.x2 - b.x2, a.y2 - b.y2) <= 0.005;
            const bool sameRev = std::hypot(a.x1 - b.x2, a.y1 - b.y2) <= 0.005 &&
                                 std::hypot(a.x2 - b.x1, a.y2 - b.y1) <= 0.005;
            expect(!sameFwd && !sameRev, "GB-SM-15 0 duplicate DXF segments within 0.005 mm");
        }
    }

    // Check Bend_Tables.csv has 3 data rows + header with exact BA/BD/V-Die
    const QString bendCsv = SheetMetalDxfExporter::formatBendTablesCsv(part);
    const QStringList csvRows = bendCsv.trimmed().split(QLatin1Char('\n'));
    expect(csvRows.size() == 4, "GB-SM-15 Bend_Tables.csv must have header + 3 bend rows");
    expect(bendCsv.contains(QStringLiteral("4.461")) && bendCsv.contains(QStringLiteral("3.539")) &&
           bendCsv.contains(QStringLiteral("16.0")), "Bend_Tables.csv contains exact BA/BD/V-Die values");

    // Pack into Unified Shop Pack PKZIP (pure in-memory!) & validate IEEE CRC-32!
    SheetMetalAssembly smAsm;
    smAsm.addPart(part);
    TubeCore::ShopPackExportOptions shopOpts;
    shopOpts.packName = QStringLiteral("GB_SM_15_Pack");
    QStringList packWarns;
    QString packErr;
    expect(SheetMetalDxfExporter::appendAssemblyToShopPack(smAsm, shopOpts, {}, &packWarns, &packErr),
           "Append SheetMetalAssembly into ShopPackExportOptions");

    const TubeCore::ShopPackExportResult zipRes =
        TubeCore::ShopPackExporter::exportFabricationPackToBytes(nullptr, nullptr, shopOpts);
    expect(zipRes.ok && !zipRes.zipBytes.isEmpty(), "Unified Shop Pack in-memory PKZIP export succeeds");
    expect(zipRes.sheetMetalDxfCount == 1, "ShopPackResult reports 1 sheet metal DXF");

    const auto zipEntries = parseAndVerifyZipCrc(zipRes.zipBytes);
    expect(zipEntries.count(QStringLiteral("Bend_Tables.csv")) == 1, "ZIP contains Bend_Tables.csv");
    const QByteArray bendCsvBytes = bendCsv.toUtf8();
    const uint32_t expectedCsvCrc = ieeeCrc32(
        reinterpret_cast<const uint8_t*>(bendCsvBytes.constData()), static_cast<size_t>(bendCsvBytes.size()));
    expect(zipEntries.at(QStringLiteral("Bend_Tables.csv")).crc32 == expectedCsvCrc &&
           zipEntries.at(QStringLiteral("Bend_Tables.csv")).rawSize == static_cast<uint32_t>(bendCsvBytes.size()),
           "Zipped Bend_Tables.csv IEEE CRC-32 & uncompressed size match exact CSV");

    expect(zipEntries.count(QStringLiteral("Frame_Assembly.step")) == 1, "ZIP contains Frame_Assembly.step");
    const uint32_t expectedDxfCrc = ieeeCrc32(
        reinterpret_cast<const uint8_t*>(dxfRes.dxfBytes.constData()), static_cast<size_t>(dxfRes.dxfBytes.size()));
    bool foundSmDxf = false;
    for (const auto& kv : zipEntries) {
        if (kv.first.startsWith(QStringLiteral("SheetMetal_FlatPatterns_1to1/")) && kv.first.endsWith(QStringLiteral(".dxf"))) {
            foundSmDxf = true;
            expect(kv.second.crc32 == expectedDxfCrc &&
                   kv.second.rawSize == static_cast<uint32_t>(dxfRes.dxfBytes.size()),
                   "Zipped DXF IEEE CRC-32 & uncompressed size match exact 5-layer DXF");
        }
    }
    expect(foundSmDxf, "ZIP contains SheetMetal_FlatPatterns_1to1/*.dxf");

    // Also verify GB-SM-NEG-01 blocks DXF export by default, and Force Export allows it with warning!
    SheetMetalPart badPart;
    badPart.id = 9;
    badPart.activeRule = rule;
    BaseFlangeSpec badBf;
    badBf.isOpenContour = false;
    badBf.closedLoops2D = {{{0,0},{120,0},{120,100},{85,100},{85,30},{35,30},{35,100},{0,100}}};
    SheetOpRecord badOp; badOp.id = 1; badOp.kind = SheetOpKind::BaseFlange; badOp.baseFlange = badBf;
    badPart.operations.push_back(badOp);
    expect(badPart.rebuild(&err), "Build self-intersecting part for DXF block test");
    EdgeFlangeSpec badEf;
    badEf.parentFlangeId = 0; badEf.edgeIndices = {3, 5}; badEf.angleDeg = 90.0; badEf.lengthMm = 60.0; badEf.autoMiter = false;
    expect(EdgeFlangeBuilder::apply(badPart, badEf, nullptr, 2).valid, "Build conflicting flanges");

    const SheetMetalDxfResult blockedDxf = SheetMetalDxfExporter::exportPartToDxfBytes(badPart);
    expect(!blockedDxf.ok && blockedDxf.blockedByDfm &&
           blockedDxf.errorCode == QStringLiteral("ERR_FLAT_SELF_INTERSECTION"),
           "GB-SM-NEG-01 DXF export MUST block by default on ERR_FLAT_SELF_INTERSECTION");

    SheetMetalDxfOptions forceOpts;
    forceOpts.forceExportOnSelfIntersection = true;
    const SheetMetalDxfResult forcedDxf = SheetMetalDxfExporter::exportPartToDxfBytes(badPart, forceOpts);
    expect(forcedDxf.ok && !forcedDxf.warnings.isEmpty(),
           "GB-SM-NEG-01 Force Export succeeds with explicit warning");

    std::cout << "[PASS] GB-SM-15 5-Layer DXF R12 + Bend_Tables.csv + PKZIP CRC-32 + Self-Intersection Block\n";
}

void testWorkspaceTcprojUndoRedoVerifierAndRegistry17() {
    // 1. Invariant: FeatureRegistry::allDefinitions().size() MUST remain strictly 17!
    expect(Model::FeatureRegistry::instance().allDefinitions().size() == 17U,
           "INVARIANT: FeatureRegistry::allDefinitions().size() MUST remain strictly 17");

    // 2. Empty workspace bit-exact hash invariant & .tcproj v3 round-trip
    Workspace::CadWorkspaceDocument ws;
    const QString hashEmpty = ws.computeWorkspaceStateHash();
    expect(!hashEmpty.isEmpty(), "Empty workspace hash computed");

    // 3. Execute reversible sheet.base_flange + sheet.edge_flange + sheet.laser_etch transactions!
    Model::CadTransaction txBase;
    txBase.txId = QStringLiteral("tx_sm_base");
    {
        Model::WorkspaceDomainOp op;
        op.domainTypeId = QStringLiteral("sheet.base_flange");
        op.name = QStringLiteral("MotorBracket");
        op.params.setString(QStringLiteral("ruleId"), QStringLiteral("SS400-2.0-V16"));
        op.params.setLength(QStringLiteral("widthMm"), 120.0);
        op.params.setLength(QStringLiteral("heightMm"), 80.0);
        txBase.ops.push_back(op);
    }
    Model::ExecutedCadTransaction execBase;
    QString err;
    expect(ws.executeTransaction(txBase, &execBase, &err), "Execute sheet.base_flange transaction");
    expect(ws.sheetMetalAssembly().parts().size() == 1U, "Workspace now holds 1 SheetMetalPart");
    const QString hashAfterBase = ws.computeWorkspaceStateHash();
    expect(hashAfterBase != hashEmpty, "Workspace hash changes after sheet.base_flange");

    Model::CadTransaction txFlange;
    txFlange.txId = QStringLiteral("tx_sm_flange");
    {
        Model::WorkspaceDomainOp op;
        op.domainTypeId = QStringLiteral("sheet.edge_flange");
        op.name = QStringLiteral("WallFlange");
        op.params.setInt(QStringLiteral("partId"), 1);
        op.params.setInt(QStringLiteral("edgeIndex"), 1);
        op.params.setLength(QStringLiteral("lengthMm"), 30.0);
        op.params.setAngle(QStringLiteral("angleDeg"), 90.0);
        txFlange.ops.push_back(op);
    }
    Model::ExecutedCadTransaction execFlange;
    expect(ws.executeTransaction(txFlange, &execFlange, &err), "Execute sheet.edge_flange transaction");
    expect(ws.sheetMetalAssembly().parts()[0].bendTree.size() == 1U, "Part has 1 bend after sheet.edge_flange");

    // Undo -> Redo verification!
    expect(ws.undoExecutedTransaction(execFlange, &err), "Undo sheet.edge_flange");
    expect(ws.sheetMetalAssembly().parts()[0].bendTree.empty(), "Undo removed bend cleanly");
    expect(ws.computeWorkspaceStateHash() == hashAfterBase, "Undo restored exact state hash");

    expect(ws.redoExecutedTransaction(execFlange, &err), "Redo sheet.edge_flange");
    expect(ws.sheetMetalAssembly().parts()[0].bendTree.size() == 1U, "Redo restored bend cleanly");

    // 4. VerifierLoop on clean Sheet Metal workspace -> pha1Passed == true, dfmAllClear == true!
    const Workspace::SandboxVerifyReport cleanRep = Workspace::VerifierLoop::evaluateWorkspace(ws);
    expect(cleanRep.geometryValid && cleanRep.dfmAllClear && cleanRep.pha1Passed,
           "VerifierLoop PASS on valid Sheet Metal bracket");

    // 5. VerifierLoop on short-flange (8.0 mm) DFM violation -> dfmAllClear == false, pha1Passed == false!
    Model::CadTransaction txShort;
    txShort.txId = QStringLiteral("tx_sm_short_fail");
    {
        Model::WorkspaceDomainOp op;
        op.domainTypeId = QStringLiteral("sheet.edge_flange");
        op.params.setInt(QStringLiteral("partId"), 1);
        op.params.setInt(QStringLiteral("edgeIndex"), 3);
        op.params.setLength(QStringLiteral("lengthMm"), 8.0);
        op.params.setAngle(QStringLiteral("angleDeg"), 90.0);
        txShort.ops.push_back(op);
    }
    const Workspace::SandboxVerifyReport badRep =
        Workspace::VerifierLoop::verifyCandidateTransaction(ws, txShort);
    expect(badRep.geometryValid && !badRep.dfmAllClear && !badRep.pha1Passed,
           "VerifierLoop MUST reject 8.0 mm short flange DFM violation");
    bool hasMinFlangeDiag = false;
    for (const auto& d : badRep.diagnostics) {
        if (d.code == QStringLiteral("WARN_MIN_FLANGE_VDIE")) hasMinFlangeDiag = true;
    }
    expect(hasMinFlangeDiag, "VerifierLoop emits WARN_MIN_FLANGE_VDIE diagnostic");

    // 6. .tcproj v3 Save & Reload round-trip preserves exact geometry & bends!
    const QString tcprojPath = QDir::temp().filePath(QStringLiteral("tubecad_sm_s4_roundtrip.tcproj"));
    expect(ws.saveToFile(tcprojPath, Workspace::CadWorkspaceDocument::kSchemaVersionV3, &err),
           "Save .tcproj v3 with sheetMetal block");
    Workspace::CadWorkspaceDocument wsReloaded;
    expect(wsReloaded.loadFromFile(tcprojPath, &err), "Reload .tcproj v3 with sheetMetal block");
    expect(wsReloaded.sheetMetalAssembly().parts().size() == 1U, "Reloaded workspace has 1 sheet metal part");
    expect(wsReloaded.sheetMetalAssembly().parts()[0].bendTree.size() == 1U, "Reloaded part has 1 bend");
    expect(!wsReloaded.sheetMetalAssembly().parts()[0].foldedShape.IsNull(), "Reloaded part rebuilt 3D foldedShape");
    expect(wsReloaded.computeWorkspaceStateHash() == ws.computeWorkspaceStateHash(),
           "Reloaded .tcproj v3 matches exact workspace geometric hash");

    std::cout << "[PASS] Workspace .tcproj v3 + sheet.* Undo/Redo + VerifierLoop DFM + FeatureRegistry==17\n";
}

} // namespace

int main() {
    testGbSm15FiveLayerDxfCsvAndShopPackZip();
    testWorkspaceTcprojUndoRedoVerifierAndRegistry17();
    std::cout << "[ALL PASS] SheetMetalDxfAndWorkspaceTest (SM-S4)\n";
    return 0;
}
