// libs/TubeCAD.SheetMetalCore/src/SheetMetalDxfExporter.cpp
// Layer 2 5-Layer ASCII DXF R12 (AC1009, $INSUNITS=4 mm), Bend_Tables.csv & ShopPack integration.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/SheetMetalDxfExporter.h>
#include "SheetMetalOcctHelpers.h"

#include <QSaveFile>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

namespace TubeCAD::SheetMetalCore {

namespace {

struct DxfSeg2D {
    QString layer;
    Vec2 a;
    Vec2 b;
};

bool isNearPt(Vec2 p, Vec2 q, double tol) {
    return std::hypot(p.x - q.x, p.y - q.y) <= tol;
}

bool isDupSeg(const DxfSeg2D& s, const std::vector<DxfSeg2D>& existing, double tol) {
    for (const auto& e : existing) {
        if (e.layer != s.layer) continue;
        if ((isNearPt(s.a, e.a, tol) && isNearPt(s.b, e.b, tol)) ||
            (isNearPt(s.a, e.b, tol) && isNearPt(s.b, e.a, tol))) {
            return true;
        }
    }
    return false;
}

void writeLayerDef(QTextStream& ts, const char* name, int aciColor, const char* lineType) {
    ts << "0\nLAYER\n2\n" << name << "\n70\n0\n62\n" << aciColor << "\n6\n" << lineType << "\n";
}

void writeLineEntity(QTextStream& ts, const DxfSeg2D& seg) {
    ts << "0\nLINE\n8\n" << seg.layer
       << "\n10\n" << QString::number(seg.a.x, 'f', 6)
       << "\n20\n" << QString::number(seg.a.y, 'f', 6)
       << "\n30\n0.000000"
       << "\n11\n" << QString::number(seg.b.x, 'f', 6)
       << "\n21\n" << QString::number(seg.b.y, 'f', 6)
       << "\n31\n0.000000\n";
}

QString sanitizeCsvField(const QString& s) {
    QString out = s;
    out.replace(QLatin1Char(','), QLatin1Char('_'));
    out.replace(QLatin1Char('\n'), QLatin1Char(' '));
    out.replace(QLatin1Char('\r'), QLatin1Char(' '));
    return out;
}

} // namespace

SheetMetalDxfResult SheetMetalDxfExporter::exportPartToDxfBytes(
    const SheetMetalPart& part,
    const SheetMetalDxfOptions& opts) {
    SheetMetalDxfResult res;
    FlatPatternOptions fOpts = opts.flatOptions;
    fOpts.buildMergedOuterContour = true;
    res.flatPattern = FlatPatternEngine::computeFlatPattern(part, fOpts);
    if (!res.flatPattern.valid || res.flatPattern.outerBoundaryCCW.size() < 3U) {
        res.errorCode = res.flatPattern.errorCode.isEmpty()
            ? QStringLiteral("ERR_SM_DXF_FLAT_FAILED") : res.flatPattern.errorCode;
        res.errorMessage = res.flatPattern.errorMessage.isEmpty()
            ? QStringLiteral("Failed to compute valid 2D flat pattern for DXF export") : res.flatPattern.errorMessage;
        return res;
    }

    res.dfmReport = PressBrakeDfmEngine::analyze(part, &res.flatPattern);
    if (res.dfmReport.hasBlockingError) {
        if (!opts.forceExportOnSelfIntersection) {
            res.ok = false;
            res.blockedByDfm = true;
            res.errorCode = QStringLiteral("ERR_FLAT_SELF_INTERSECTION");
            res.errorMessage = QStringLiteral("DXF export blocked due to flat pattern self-intersection (use Force Export to override).");
            return res;
        }
        res.warnings.push_back(QStringLiteral("FORCED EXPORT: Flat pattern has ERR_FLAT_SELF_INTERSECTION — verify blank before laser cutting!"));
    }

    const double offX = opts.normalizeOriginToZero ? res.flatPattern.minX : 0.0;
    const double offY = opts.normalizeOriginToZero ? res.flatPattern.minY : 0.0;
    auto shift = [&](Vec2 p) -> Vec2 { return {p.x - offX, p.y - offY}; };

    std::vector<DxfSeg2D> segs;
    auto pushSeg = [&](const QString& layer, Vec2 a, Vec2 b, int& counter) {
        if (detail::vLen(detail::vSub(b, a)) <= opts.dedupeTolMm) {
            ++res.dedupedSegmentCount;
            return;
        }
        DxfSeg2D s{layer, a, b};
        if (isDupSeg(s, segs, opts.dedupeTolMm)) {
            ++res.dedupedSegmentCount;
            return;
        }
        segs.push_back(std::move(s));
        ++counter;
    };

    // 1. CUT_OUTER (CCW single closed loop, gap <= 0.001 mm)
    {
        const Poly2D outer = detail::ensureCCW(res.flatPattern.outerBoundaryCCW);
        const size_t n = outer.size();
        std::vector<Vec2> cleanOuter;
        cleanOuter.reserve(n);
        for (const Vec2& p : outer) {
            const Vec2 sp = shift(p);
            if (cleanOuter.empty() || detail::vLen(detail::vSub(sp, cleanOuter.back())) > opts.dedupeTolMm) {
                cleanOuter.push_back(sp);
            }
        }
        if (cleanOuter.size() >= 2U && detail::vLen(detail::vSub(cleanOuter.front(), cleanOuter.back())) <= opts.dedupeTolMm) {
            cleanOuter.pop_back();
        }
        const size_t m = cleanOuter.size();
        for (size_t i = 0; i < m; ++i) {
            pushSeg(QStringLiteral("CUT_OUTER"), cleanOuter[i], cleanOuter[(i + 1U) % m], res.outerSegmentCount);
        }
    }

    // 2. CUT_INNER (CW closed inner loops: holes, slots, normal cuts)
    for (const auto& loop : res.flatPattern.innerCutLoopsCW) {
        if (loop.size() < 3U) continue;
        const Poly2D cw = detail::ensureCW(loop);
        const size_t n = cw.size();
        for (size_t i = 0; i < n; ++i) {
            pushSeg(QStringLiteral("CUT_INNER"), shift(cw[i]), shift(cw[(i + 1U) % n]), res.innerSegmentCount);
        }
    }

    // 3 & 4. BEND_UP / BEND_DOWN centerlines (skip Rips)
    for (const auto& bl : res.flatPattern.bendLines) {
        if (bl.isRip) continue;
        if (bl.isBendUp) {
            pushSeg(QStringLiteral("BEND_UP"), shift(bl.p0), shift(bl.p1), res.bendUpCount);
        } else {
            pushSeg(QStringLiteral("BEND_DOWN"), shift(bl.p0), shift(bl.p1), res.bendDownCount);
        }
    }

    // 5. ETCH (single-stroke laser etch polylines — never mixed into CUT_*)
    for (const auto& poly : res.flatPattern.etchPolylines) {
        for (size_t i = 0; i + 1U < poly.size(); ++i) {
            pushSeg(QStringLiteral("ETCH"), shift(poly[i]), shift(poly[i + 1U]), res.etchSegmentCount);
        }
    }

    const double extMaxX = std::max(0.0, res.flatPattern.maxX - offX);
    const double extMaxY = std::max(0.0, res.flatPattern.maxY - offY);

    QByteArray outBytes;
    QTextStream ts(&outBytes);
    ts.setEncoding(QStringConverter::Utf8);

    // HEADER (DXF R12 AC1009, $INSUNITS=4 mm, $MEASUREMENT=1 metric)
    ts << "0\nSECTION\n2\nHEADER\n"
       << "9\n$ACADVER\n1\nAC1009\n"
       << "9\n$INSUNITS\n70\n4\n"
       << "9\n$MEASUREMENT\n70\n1\n"
       << "9\n$EXTMIN\n10\n0.000000\n20\n0.000000\n30\n0.000000\n"
       << "9\n$EXTMAX\n10\n" << QString::number(extMaxX, 'f', 6)
       << "\n20\n" << QString::number(extMaxY, 'f', 6) << "\n30\n0.000000\n"
       << "0\nENDSEC\n";

    // TABLES (LTYPE + 5 canonical layers)
    ts << "0\nSECTION\n2\nTABLES\n"
       << "0\nTABLE\n2\nLTYPE\n70\n2\n"
       << "0\nLTYPE\n2\nCONTINUOUS\n70\n0\n3\nSolid line\n72\n65\n73\n0\n40\n0.0\n"
       << "0\nLTYPE\n2\nDASHED\n70\n0\n3\nDashed bend line\n72\n65\n73\n2\n40\n9.0\n49\n6.0\n49\n-3.0\n"
       << "0\nENDTAB\n"
       << "0\nTABLE\n2\nLAYER\n70\n5\n";
    writeLayerDef(ts, "CUT_OUTER", 7, "CONTINUOUS");
    writeLayerDef(ts, "CUT_INNER", 3, "CONTINUOUS");
    writeLayerDef(ts, "BEND_UP", 5, "DASHED");
    writeLayerDef(ts, "BEND_DOWN", 1, "DASHED");
    writeLayerDef(ts, "ETCH", 6, "CONTINUOUS");
    ts << "0\nENDTAB\n0\nENDSEC\n";

    // ENTITIES
    ts << "0\nSECTION\n2\nENTITIES\n";
    for (const auto& s : segs) {
        writeLineEntity(ts, s);
    }
    ts << "0\nENDSEC\n0\nEOF\n";
    ts.flush();

    res.dxfBytes = std::move(outBytes);
    res.ok = true;
    return res;
}

SheetMetalDxfResult SheetMetalDxfExporter::exportPartToDxfFile(
    const SheetMetalPart& part,
    const QString& outputPath,
    const SheetMetalDxfOptions& opts) {
    SheetMetalDxfResult res = exportPartToDxfBytes(part, opts);
    if (!res.ok) return res;

    QSaveFile file(outputPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        res.ok = false;
        res.errorCode = QStringLiteral("ERR_SM_DXF_IO");
        res.errorMessage = QStringLiteral("Cannot open DXF file '%1': %2").arg(outputPath, file.errorString());
        return res;
    }
    if (file.write(res.dxfBytes) != res.dxfBytes.size() || !file.commit()) {
        file.cancelWriting();
        res.ok = false;
        res.errorCode = QStringLiteral("ERR_SM_DXF_IO");
        res.errorMessage = QStringLiteral("Atomic write failed for DXF '%1'").arg(outputPath);
        return res;
    }
    return res;
}

QString SheetMetalDxfExporter::formatBendTablesCsv(const SheetMetalPart& part) {
    SheetMetalAssembly single;
    single.addPart(part);
    return formatBendTablesCsv(single);
}

QString SheetMetalDxfExporter::formatBendTablesCsv(const SheetMetalAssembly& assembly) {
    QString csv;
    QTextStream ts(&csv);
    ts << "PartName,BendID,Seq,Direction,Angle_deg,InsideRadius_mm,KFactor,BendAllowance_mm,BendDeduction_mm,VDie_mm,BendLength_mm,EdgeState,BlankLength_mm,BlankWidth_mm\n";

    for (const auto& part : assembly.parts()) {
        FlatPatternOptions fOpts;
        fOpts.buildMergedOuterContour = false;
        fOpts.includeBendNotches = false;
        const FlatPatternProjection2D fp = FlatPatternEngine::computeFlatPattern(part, fOpts);
        const double blankL = fp.valid ? fp.blankLengthMm : part.flatMetrics.developedLengthMm;
        const double blankW = fp.valid ? fp.blankWidthMm : part.flatMetrics.developedWidthMm;

        std::vector<const BendNode*> sorted;
        for (const auto& b : part.bendTree) sorted.push_back(&b);
        std::sort(sorted.begin(), sorted.end(), [](const BendNode* a, const BendNode* b) {
            return (a->sequenceOrder != b->sequenceOrder) ? (a->sequenceOrder < b->sequenceOrder) : (a->id < b->id);
        });
        const QString safePart = sanitizeCsvField(part.name.isEmpty() ? QStringLiteral("SheetMetal_%1").arg(part.id) : part.name);
        for (const BendNode* b : sorted) {
            const double effR = b->effectiveRadiusMm(part.activeRule);
            const double effK = b->effectiveKFactor(part.activeRule);
            const double ba = (b->computedAllowanceMm > 1e-9 || b->isHem)
                ? b->computedAllowanceMm
                : BendMath::compute(part.activeRule.thicknessMm, effR, effK, b->bendAngleDeg).bendAllowanceMm;
            const double bd = (std::abs(b->computedDeductionMm) > 1e-9 || b->isHem)
                ? b->computedDeductionMm
                : BendMath::compute(part.activeRule.thicknessMm, effR, effK, b->bendAngleDeg).bendDeductionMm;

            ts << safePart << ','
               << b->id << ','
               << b->sequenceOrder << ','
               << (b->direction == BendDirection::Up ? "UP" : "DOWN") << ','
               << QString::number(b->bendAngleDeg, 'f', 2) << ','
               << QString::number(effR, 'f', 3) << ','
               << QString::number(effK, 'f', 3) << ','
               << QString::number(ba, 'f', 3) << ','
               << QString::number(bd, 'f', 3) << ','
               << QString::number(part.activeRule.vDieWidthMm, 'f', 1) << ','
               << QString::number(b->bendLineLengthMm, 'f', 2) << ','
               << (b->edgeState == BendEdgeState::Rip ? "RIP" : "BEND") << ','
               << QString::number(blankL, 'f', 3) << ','
               << QString::number(blankW, 'f', 3) << '\n';
        }
    }
    return csv;
}

bool SheetMetalDxfExporter::appendAssemblyToShopPack(
    const SheetMetalAssembly& assembly,
    TubeCore::ShopPackExportOptions& inoutShopOpts,
    const SheetMetalDxfOptions& dxfOpts,
    QStringList* outWarnings,
    QString* errorOut) {
    if (assembly.empty()) return true;

    std::set<QString> usedNames;
    int exportedCount = 0;

    for (const auto& part : assembly.parts()) {
        if (!part.foldedShape.IsNull()) {
            inoutShopOpts.extraAssemblyShapes.push_back(part.foldedShape);
        }
        const SheetMetalDxfResult dxf = exportPartToDxfBytes(part, dxfOpts);
        if (!dxf.ok) {
            if (dxf.blockedByDfm) {
                if (errorOut) *errorOut = dxf.errorCode + QStringLiteral(": ") + dxf.errorMessage;
                return false;
            }
            if (outWarnings) {
                outWarnings->push_back(QStringLiteral("Skipped sheet DXF '%1': %2").arg(part.name, dxf.errorMessage));
            }
            continue;
        }
        if (outWarnings) {
            for (const QString& w : dxf.warnings) outWarnings->push_back(w);
        }

        const QString base = TubeCore::ShopPackExporter::sanitizeFileStem(
            part.name, QStringLiteral("SheetMetal_%1").arg(part.id));
        const QString tStr = QString::number(part.activeRule.thicknessMm, 'f', 1).replace(QLatin1Char('.'), QLatin1Char('p'));
        QString stem = QStringLiteral("%1_t%2mm").arg(base, tStr);
        int suffix = 2;
        while (usedNames.count(stem.toLower()) > 0) {
            stem = QStringLiteral("%1_t%2mm_%3").arg(base, tStr).arg(suffix++);
        }
        usedNames.insert(stem.toLower());

        inoutShopOpts.extraFiles.push_back({
            QStringLiteral("SheetMetal_FlatPatterns_1to1/%1.dxf").arg(stem),
            dxf.dxfBytes,
            true /*isSheetMetalDxf*/
        });
        ++exportedCount;
    }

    if (exportedCount > 0 || !assembly.parts().empty()) {
        inoutShopOpts.extraFiles.push_back({
            QStringLiteral("Bend_Tables.csv"),
            formatBendTablesCsv(assembly).toUtf8(),
            false
        });
    }
    return true;
}

} // namespace TubeCAD::SheetMetalCore
