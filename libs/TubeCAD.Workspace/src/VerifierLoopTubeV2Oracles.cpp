// libs/TubeCAD.Workspace/src/VerifierLoopTubeV2Oracles.cpp
// Layer 2 AI Co-Pilot v2 DFM Oracles: SHS/RHS Box-Cope, EndCap, Cut-List & DEC-SC-004 (0% VTK/QtGui, WASM-safe).
#include "VerifierLoopTubeV2Oracles.h"

#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/TubeCore/CutListGenerator.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>

#include <BRepAlgoAPI_Common.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <Standard_Failure.hxx>

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::Workspace::detail {

namespace {

bool isNamedEndCapBody(const QString& name)
{
    return name.contains(QLatin1String("EndCap"), Qt::CaseInsensitive) ||
           name.contains(QLatin1String("End Cap"), Qt::CaseInsensitive) ||
           name.contains(QLatin1String("End_Cap"), Qt::CaseInsensitive);
}

} // namespace

bool isBoxSectionJunction(const TubeCore::TubeFrameMember& branch,
                          const TubeCore::TubeFrameMember& header)
{
    return branch.isBoxSection() || header.isBoxSection();
}

bool hasRealBoxTubeClash(const TubeCore::TubeFrameMember& branch,
                         const TubeCore::TubeFrameMember& header)
{
    if (branch.activeShape().IsNull() || header.activeShape().IsNull()) return false;
    try {
        BRepAlgoAPI_Common clashOp(branch.activeShape(), header.activeShape());
        clashOp.SetRunParallel(Standard_False);
        clashOp.Build();
        if (clashOp.IsDone() && !clashOp.Shape().IsNull()) {
            return TubeCore::TubeSolidBuilder::computeSolidVolumeMm3(clashOp.Shape()) > 1.0;
        }
    } catch (const Standard_Failure&) {
    }
    return false;
}

double evaluateEndCapAndCutListOracles(
    const CadWorkspaceDocument& ws,
    const std::vector<Model::SolidBodyRecord>& activeBodies,
    const std::vector<const TubeCore::TubeFrameMember*>& visibleTubes,
    SandboxVerifyReport& rep)
{
    double penalty = 0.0;

    // 1. EndCap Oracle (E13): ONLY checks existing EndCap bodies — NEVER penalizes open-end tubes without caps.
    for (const auto& b : activeBodies) {
        if (b.shape.IsNull() || !isNamedEndCapBody(b.name)) continue;

        const auto dxfRep = Model::FlatPlateDxfExporter::exportShapeToDxfBytes(b.shape);
        if (!dxfRep.success) {
            penalty += 0.40;
            appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("DFM_ENDCAP_NOT_FLAT_DXF"),
                QStringLiteral("B%1").arg(b.bodyId),
                QStringLiteral("EndCap '%1' is not laser-cuttable 1:1 flat plate: %2")
                    .arg(b.name, dxfRep.errorMessage));
        }

        if (!visibleTubes.empty()) {
            double bestDistMm = std::numeric_limits<double>::infinity();
            for (const auto* tm : visibleTubes) {
                if (!tm || tm->activeShape().IsNull()) continue;
                try {
                    BRepExtrema_DistShapeShape distTool(b.shape, tm->activeShape());
                    if (distTool.IsDone() && distTool.NbSolution() > 0) {
                        bestDistMm = std::min(bestDistMm, distTool.Value());
                    }
                } catch (const Standard_Failure&) {
                }
            }
            if (std::isfinite(bestDistMm) && bestDistMm > 5.0) {
                penalty += 0.40;
                appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("DFM_ENDCAP_DETACHED"),
                    QStringLiteral("B%1").arg(b.bodyId),
                    QStringLiteral("EndCap '%1' is %2 mm away from nearest tube (> 5.0 mm limit).")
                        .arg(b.name).arg(bestDistMm, 0, 'f', 2));
            }
        }
    }

    // 2. Cut-List & DEC-SC-004 Oracle (E13): penalizes ONLY real invariant errors (length <= 0 or CutWeld YBC leak).
    if (!visibleTubes.empty()) {
        const auto cutRep = TubeCore::CutListGenerator::generate(&ws.partDocument(), &ws.tubeAssembly());
        for (const auto& row : cutRep.tubeRows) {
            if (!std::isfinite(row.cutOrDevLengthMm) || row.cutOrDevLengthMm <= 0.0) {
                penalty += 0.45;
                appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("DFM_CUTLIST_ZERO_LENGTH"),
                    row.memberNames, QStringLiteral("Tube cut-list row '%1' has non-positive length.").arg(row.memberNames));
            }
            if (row.kind == TubeCore::TubeMemberKind::CutWeldMember && (row.clrMm > 1e-6 || row.bendCount > 0)) {
                penalty += 0.45;
                appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("DFM_DEC_SC_004_CUTWELD_YBC_LEAK"),
                    row.memberNames, QStringLiteral("CutWeld member '%1' leaked CLR/bend data into cut-list.").arg(row.memberNames));
            }
        }
        int bentCount = 0;
        for (const auto& m : ws.tubeAssembly().members()) {
            if (m.kind == TubeCore::TubeMemberKind::BentTube) ++bentCount;
        }
        const QString ybcCsv = TubeCore::CutListGenerator::formatYbcTablesCsv(ws.tubeAssembly());
        int ybcMemberHeaders = 0;
        for (const QString& line : ybcCsv.split(QLatin1Char('\n'))) {
            if (line.startsWith(QLatin1String("# Member:"))) ++ybcMemberHeaders;
        }
        if (ybcMemberHeaders > bentCount) {
            penalty += 0.45;
            appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("DFM_DEC_SC_004_YBC_CSV_LEAK"),
                QStringLiteral("YBC_Tables.csv"),
                QStringLiteral("YBC CSV contains more member blocks (%1) than BentTube members (%2).")
                    .arg(ybcMemberHeaders).arg(bentCount));
        }
    }

    return penalty;
}

} // namespace TubeCAD::Workspace::detail
