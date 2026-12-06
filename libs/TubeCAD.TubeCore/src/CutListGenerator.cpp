// libs/TubeCAD.TubeCore/src/CutListGenerator.cpp
#include <TubeCAD/TubeCore/CutListGenerator.h>
#include <TubeCAD/TubeCore/TubeSectionProfileBuilder.h>

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::TubeCore {

namespace {

double computeShapeVolumeMm3(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    try {
        GProp_GProps props;
        BRepGProp::VolumeProperties(shape, props);
        const double v = props.Mass();
        return (std::isfinite(v) && v > 0.0) ? v : 0.0;
    } catch (...) {
        return 0.0;
    }
}

double volumeMm3ToMassKg(double volMm3, double densityGCm3)
{
    if (!std::isfinite(volMm3) || volMm3 <= 0.0 || !std::isfinite(densityGCm3) || densityGCm3 <= 0.0) {
        return 0.0;
    }
    // 1 cm^3 = 1000 mm^3; 1 kg = 1000 g -> mass_kg = vol_mm3 * density_g_cm3 * 1e-6
    return volMm3 * densityGCm3 * 1e-6;
}

double computeMemberLengthMm(const TubeFrameMember& m)
{
    if (m.kind == TubeMemberKind::BentTube) {
        if (m.bentValidation.totalDevelopedLengthMm > 1e-6) {
            return m.bentValidation.totalDevelopedLengthMm;
        }
        double len = 0.0;
        const auto& pts = m.bentSpec.piPoints;
        for (std::size_t i = 1; i < pts.size(); ++i) {
            len += (pts[i] - pts[i - 1]).norm();
        }
        return len;
    }
    return (m.cutWeldSpec.endPoint - m.cutWeldSpec.startPoint).norm();
}

QString csvEscape(const QString& field)
{
    if (!field.contains(QLatin1Char(',')) && !field.contains(QLatin1Char('"')) &&
        !field.contains(QLatin1Char('\n')) && !field.contains(QLatin1Char('\r'))) {
        return field;
    }
    QString out = field;
    out.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QStringLiteral("\"%1\"").arg(out);
}

QString numFmt(double v, int prec = 2)
{
    return QString::number((std::abs(v) < 1e-9) ? 0.0 : v, 'f', prec);
}

bool tubeRowsMatch(const TubeCutListRow& a,
                   const TubeFrameMember& m,
                   const QString& profile,
                   double lenMm,
                   int bends,
                   double clrMm,
                   const QString& notchStr)
{
    if (a.kind != m.kind) return false;
    if (a.profileLabel != profile) return false;
    if (a.bendCount != bends) return false;
    if (a.notchSummary != notchStr) return false;
    if (std::abs(a.cutOrDevLengthMm - lenMm) > 0.5) return false;
    if (m.kind == TubeMemberKind::BentTube && std::abs(a.clrMm - clrMm) > 0.2) return false;
    return true;
}

bool plateRowsMatch(const PlateCutListRow& a, const Model::FlatPlateMetrics& pm)
{
    if (std::abs(a.thicknessMm - pm.thicknessMm) > 0.1) return false;
    if (std::abs(a.blankWidthMm - pm.blankWidthMm) > 0.5) return false;
    if (std::abs(a.blankLengthMm - pm.blankLengthMm) > 0.5) return false;
    if (a.holeCount != pm.holeLoopCount) return false;
    if (std::abs(a.faceAreaMm2 - pm.faceAreaMm2) > 5.0) return false;
    return true;
}

} // namespace

QString CutListGenerator::formatTubeProfileLabel(const TubeFrameMember& member)
{
    if (member.isBoxSection()) {
        const double w = TubeSectionProfileBuilder::effectiveWidthMm(member.cutWeldSpec);
        const double h = TubeSectionProfileBuilder::effectiveHeightMm(member.cutWeldSpec);
        const QString tag = (member.cutWeldSpec.sectionProfile == TubeSectionProfile::SquareShs)
            ? QStringLiteral("SHS") : QStringLiteral("RHS");
        return QStringLiteral("%1 %2\u00D7%3\u00D7%4")
            .arg(tag).arg(w, 0, 'f', 0).arg(h, 0, 'f', 0).arg(member.wallThicknessMm(), 0, 'f', 1);
    }
    return QStringLiteral("CHS \u00D8%1\u00D7%2")
        .arg(member.outerDiameterMm(), 0, 'f', 1)
        .arg(member.wallThicknessMm(), 0, 'f', 1);
}

CutListReport CutListGenerator::generate(
    const Model::PartDocument* doc,
    const TubeFrameAssembly* assembly,
    double densityGCm3)
{
    CutListReport report;
    report.densityGCm3 = (std::isfinite(densityGCm3) && densityGCm3 > 0.0) ? densityGCm3 : 7.85;

    // 1. Group TubeFrameAssembly members
    if (assembly) {
        for (const auto& m : assembly->members()) {
            const QString profile = formatTubeProfileLabel(m);
            const double lenMm = computeMemberLengthMm(m);
            const int bends = (m.kind == TubeMemberKind::BentTube)
                ? static_cast<int>(m.bentValidation.bendArcs.size()) : 0;
            const double clrMm = (m.kind == TubeMemberKind::BentTube) ? m.bentSpec.clrMm : 0.0;
            const QString notchStr = m.hasNotch ? QStringLiteral("Notched") : QStringLiteral("Plain");
            const double unitMassKg = volumeMm3ToMassKg(computeShapeVolumeMm3(m.activeShape()), report.densityGCm3);

            bool merged = false;
            for (auto& row : report.tubeRows) {
                if (tubeRowsMatch(row, m, profile, lenMm, bends, clrMm, notchStr)) {
                    ++row.qty;
                    row.memberIds.push_back(m.id);
                    if (!row.memberNames.isEmpty()) row.memberNames += QStringLiteral(", ");
                    row.memberNames += m.name();
                    row.totalMassKg += unitMassKg;
                    row.unitMassKg = row.totalMassKg / static_cast<double>(row.qty);
                    merged = true;
                    break;
                }
            }
            if (!merged) {
                TubeCutListRow row;
                row.qty = 1;
                row.kind = m.kind;
                row.typeLabel = (m.kind == TubeMemberKind::BentTube)
                    ? QStringLiteral("Bent Tube") : QStringLiteral("Cut-Weld");
                row.profileLabel = profile;
                row.memberNames = m.name();
                row.memberIds.push_back(m.id);
                row.cutOrDevLengthMm = lenMm;
                row.bendCount = bends;
                row.clrMm = clrMm;
                row.notchSummary = notchStr;
                row.unitMassKg = unitMassKg;
                row.totalMassKg = unitMassKg;
                report.tubeRows.push_back(std::move(row));
            }
            ++report.totalTubeCount;
            report.totalTubeLengthMm += lenMm;
            report.totalTubeMassKg += unitMassKg;
        }
        for (std::size_t i = 0; i < report.tubeRows.size(); ++i) {
            report.tubeRows[i].itemNo = static_cast<int>(i + 1);
        }
    }

    // 2. Analyze & group Active Solid Bodies (Flat Plates vs Non-Flat CNC Solids)
    if (doc) {
        const auto bodies = doc->bodyRegistry().activeBodies();
        for (const auto& body : bodies) {
            if (body.shape.IsNull()) continue;
            const double volMm3 = computeShapeVolumeMm3(body.shape);
            const double massKg = volumeMm3ToMassKg(volMm3, report.densityGCm3);

            Model::FlatPlateMetrics pm;
            if (Model::FlatPlateDxfExporter::analyzeFlatPlateShape(body.shape, pm) && pm.isFlatPlate) {
                bool merged = false;
                for (auto& row : report.plateRows) {
                    if (plateRowsMatch(row, pm)) {
                        ++row.qty;
                        row.bodyIds.push_back(body.bodyId);
                        if (!row.bodyNames.isEmpty()) row.bodyNames += QStringLiteral(", ");
                        row.bodyNames += body.name;
                        row.totalMassKg += massKg;
                        row.unitMassKg = row.totalMassKg / static_cast<double>(row.qty);
                        merged = true;
                        break;
                    }
                }
                if (!merged) {
                    PlateCutListRow row;
                    row.qty = 1;
                    row.name = body.name;
                    row.bodyNames = body.name;
                    row.bodyIds.push_back(body.bodyId);
                    row.thicknessMm = pm.thicknessMm;
                    row.blankWidthMm = pm.blankWidthMm;
                    row.blankLengthMm = pm.blankLengthMm;
                    row.holeCount = pm.holeLoopCount;
                    row.faceAreaMm2 = pm.faceAreaMm2;
                    row.unitMassKg = massKg;
                    row.totalMassKg = massKg;
                    row.representativeShape = body.shape;
                    report.plateRows.push_back(std::move(row));
                }
                ++report.totalPlateCount;
                report.totalPlateMassKg += massKg;
            } else {
                NonFlatSolidRow nr;
                nr.bodyId = body.bodyId;
                nr.name = body.name;
                nr.volumeMm3 = volMm3;
                nr.massKg = massKg;
                nr.nonFlatReason = pm.errorMessage.isEmpty()
                    ? QStringLiteral("Non-flat 3D solid (STEP only)")
                    : pm.errorMessage;
                report.nonFlatRows.push_back(std::move(nr));
                report.totalOtherSolidMassKg += massKg;
            }
        }
        for (std::size_t i = 0; i < report.plateRows.size(); ++i) {
            report.plateRows[i].itemNo = static_cast<int>(i + 1);
        }
    }

    report.grandTotalMassKg = report.totalTubeMassKg + report.totalPlateMassKg + report.totalOtherSolidMassKg;
    return report;
}

QString CutListGenerator::formatCutListCsv(const CutListReport& report)
{
    QString out;
    out += QChar(0xFEFF); // UTF-8 BOM for Microsoft Excel
    out += QStringLiteral("Category,Item,Qty,Name,Type,Profile/Blank,Length/Thickness (mm),Bends/Holes,CLR/Area,Notch/Note,Unit Mass (kg),Total Mass (kg)\n");

    for (const auto& r : report.tubeRows) {
        const QString clrStr = (r.kind == TubeMemberKind::BentTube)
            ? QStringLiteral("R%1").arg(numFmt(r.clrMm, 1))
            : QStringLiteral("-");
        out += QStringLiteral("Tube,%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11\n")
            .arg(r.itemNo)
            .arg(r.qty)
            .arg(csvEscape(r.memberNames))
            .arg(csvEscape(r.typeLabel))
            .arg(csvEscape(r.profileLabel))
            .arg(numFmt(r.cutOrDevLengthMm, 1))
            .arg(r.bendCount)
            .arg(csvEscape(clrStr))
            .arg(csvEscape(r.notchSummary))
            .arg(numFmt(r.unitMassKg, 3))
            .arg(numFmt(r.totalMassKg, 3));
    }

    for (const auto& p : report.plateRows) {
        const QString blank = QStringLiteral("%1 x %2 mm")
            .arg(numFmt(p.blankWidthMm, 1))
            .arg(numFmt(p.blankLengthMm, 1));
        out += QStringLiteral("Flat Plate,%1,%2,%3,Laser DXF 1:1,%4,%5,%6,%7 mm2,DXF Eligible,%8,%9\n")
            .arg(p.itemNo)
            .arg(p.qty)
            .arg(csvEscape(p.bodyNames))
            .arg(csvEscape(blank))
            .arg(numFmt(p.thicknessMm, 2))
            .arg(p.holeCount)
            .arg(numFmt(p.faceAreaMm2, 1))
            .arg(numFmt(p.unitMassKg, 3))
            .arg(numFmt(p.totalMassKg, 3));
    }

    for (std::size_t i = 0; i < report.nonFlatRows.size(); ++i) {
        const auto& s = report.nonFlatRows[i];
        out += QStringLiteral("CNC Solid,%1,1,%2,3D Solid (STEP),Vol %3 mm3,-,-,-,%4,%5,%5\n")
            .arg(static_cast<int>(i + 1))
            .arg(csvEscape(s.name))
            .arg(numFmt(s.volumeMm3, 1))
            .arg(csvEscape(s.nonFlatReason))
            .arg(numFmt(s.massKg, 3));
    }

    return out;
}

QString CutListGenerator::formatYbcTablesCsv(const TubeFrameAssembly& assembly)
{
    QString out;
    out += QChar(0xFEFF);
    out += QStringLiteral("Tube,ID,Role,OD_mm,Wall_mm,CLR_mm,DevLength_mm,Bend,Y_Feed_mm,B_Rotate_deg,C_Bend_deg\n");

    // Strict DEC-SC-004 invariant: skip all CutWeldMember entries (0 CutWeld rows guaranteed).
    for (const auto& m : assembly.members()) {
        if (m.kind != TubeMemberKind::BentTube) continue;
        const auto ybc = assembly.ybcTableForMember(m.id);
        const QString roleName = tubeRoleDisplayName(m.role());
        const double devLen = computeMemberLengthMm(m);
        for (const auto& rec : ybc) {
            out += QStringLiteral("%1,%2,%3,%4,%5,%6,%7,%8,%9,%10,%11\n")
                .arg(csvEscape(m.name()))
                .arg(m.id)
                .arg(csvEscape(roleName))
                .arg(numFmt(m.bentSpec.outerDiameterMm, 2))
                .arg(numFmt(m.bentSpec.wallThicknessMm, 2))
                .arg(numFmt(rec.clr_mm, 2))
                .arg(numFmt(devLen, 2))
                .arg(rec.bendIndex)
                .arg(numFmt(rec.feedY_mm, 2))
                .arg(numFmt(rec.rotateB_deg, 2))
                .arg(numFmt(rec.bendC_deg, 2));
        }
    }
    return out;
}

} // namespace TubeCAD::TubeCore
