// libs/TubeCAD.Workspace/src/VerifierLoopSheetMetalOracles.cpp
// Internal Layer 2 VerifierLoop Sheet Metal B-Rep & 4-Rule Press-Brake DFM Oracles (ZERO VTK/QtGui).
#include "VerifierLoopSheetMetalOracles.h"

#include <TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

#include <QJsonArray>
#include <QJsonObject>

#include <cmath>

namespace TubeCAD::Workspace::detail {

namespace {
constexpr std::size_t kMaxSheetMetalBends = 64U;
} // namespace

bool inspectSheetMetalBRepHealth(
    const CadWorkspaceDocument& ws,
    std::vector<TopoDS_Shape>& inoutCandidateShapes,
    SandboxVerifyReport& rep) {
    if (ws.sheetMetalAssembly().empty()) return true;
    bool allHealthy = true;

    for (const auto& part : ws.sheetMetalAssembly().parts()) {
        const QString srcId = QStringLiteral("SM%1").arg(part.id);
        if (part.bendTree.size() > kMaxSheetMetalBends) {
            allHealthy = false;
            appendVerifyDiag(
                rep, QStringLiteral("ERROR"), QStringLiteral("ERR_SM_MAX_BENDS_EXCEEDED"),
                srcId,
                QStringLiteral("Sheet metal part '%1' has %2 bends, exceeding the %3-bend verifier limit.")
                    .arg(part.name)
                    .arg(static_cast<int>(part.bendTree.size()))
                    .arg(static_cast<int>(kMaxSheetMetalBends)),
                QJsonObject{{QStringLiteral("bendCount"), static_cast<int>(part.bendTree.size())},
                            {QStringLiteral("maxBends"), static_cast<int>(kMaxSheetMetalBends)}});
        }
        if (part.foldedShape.IsNull()) {
            allHealthy = false;
            appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_SHEET_BREP_EMPTY"),
                             srcId, QStringLiteral("Sheet metal part '%1' has null folded 3D B-Rep.").arg(part.name));
            continue;
        }
        try {
            int solidCount = 0;
            for (TopExp_Explorer se(part.foldedShape, TopAbs_SOLID); se.More(); se.Next()) ++solidCount;
            double dangLen = 0.0;
            TopTools_IndexedDataMapOfShapeListOfShape edgeFaceMap;
            TopExp::MapShapesAndAncestors(part.foldedShape, TopAbs_EDGE, TopAbs_FACE, edgeFaceMap);
            for (int i = 1; i <= edgeFaceMap.Extent(); ++i) {
                const TopoDS_Edge edge = TopoDS::Edge(edgeFaceMap.FindKey(i));
                if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
                if (edgeFaceMap(i).Extent() < 2) {
                    GProp_GProps lp;
                    BRepGProp::LinearProperties(edge, lp);
                    if (std::isfinite(lp.Mass()) && lp.Mass() > 0.0) dangLen += lp.Mass();
                }
            }
            rep.danglingEdgeLengthMm += dangLen;

            GProp_GProps vp;
            BRepGProp::VolumeProperties(part.foldedShape, vp);
            const double vol = std::abs(vp.Mass());
            const bool checkOk = (BRepCheck_Analyzer(part.foldedShape, Standard_True).IsValid() == Standard_True) &&
                                 (solidCount > 0) && std::isfinite(vol) && (vol > 1e-6);
            if (!checkOk) {
                allHealthy = false;
                appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_SHEET_BREP_INVALID"),
                                 srcId, QStringLiteral("Sheet metal part '%1' failed BRepCheck validity.").arg(part.name));
                continue;
            }
            if (dangLen > 1e-4) {
                allHealthy = false;
                appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_SHEET_BREP_DANGLING_EDGES"),
                                 srcId, QStringLiteral("Sheet metal part '%1' has %2 mm of non-manifold/dangling edges.")
                                     .arg(part.name).arg(dangLen, 0, 'f', 3));
                continue;
            }
            rep.totalVolumeMm3 += vol;
            inoutCandidateShapes.push_back(part.foldedShape);
        } catch (const Standard_Failure&) {
            allHealthy = false;
            appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_SHEET_BREP_EXCEPTION"),
                             srcId, QStringLiteral("OCCT exception inspecting sheet metal part '%1'.").arg(part.name));
        }
    }
    return allHealthy;
}

double evaluateSheetMetalPressBrakeOracles(
    const CadWorkspaceDocument& ws,
    SandboxVerifyReport& rep) {
    if (ws.sheetMetalAssembly().empty()) return 0.0;
    double penalty = 0.0;

    for (const auto& part : ws.sheetMetalAssembly().parts()) {
        const QString srcId = QStringLiteral("SM%1").arg(part.id);
        if (part.bendTree.size() > kMaxSheetMetalBends) {
            penalty += 1.50;
        }
        const SheetMetalCore::PressBrakeDfmReport dfm = SheetMetalCore::PressBrakeDfmEngine::analyze(part);
        for (const auto& v : dfm.violations) {
            const bool isErr = (v.severity == SheetMetalCore::DfmSeverity::Error);
            penalty += isErr ? 0.80 : 0.35;
            QJsonObject details{
                {QStringLiteral("flangeId"), v.flangeId},
                {QStringLiteral("bendId"), v.bendId},
                {QStringLiteral("openingId"), v.openingId},
                {QStringLiteral("actualValueMm"), v.actualValueMm},
                {QStringLiteral("requiredValueMm"), v.requiredValueMm},
                {QStringLiteral("locationFlat2D"), QJsonArray{v.locationFlat2D.x, v.locationFlat2D.y}},
                {QStringLiteral("location3D"), QJsonArray{v.location3D.x(), v.location3D.y(), v.location3D.z()}},
                {QStringLiteral("suggestion"), v.suggestion}
            };
            appendVerifyDiag(rep,
                             isErr ? QStringLiteral("ERROR") : QStringLiteral("WARN"),
                             v.code,
                             srcId,
                             v.message,
                             std::move(details));
        }
    }
    return penalty;
}

} // namespace TubeCAD::Workspace::detail
