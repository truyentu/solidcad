// libs/TubeCAD.Workspace/src/VerifierLoop.cpp
// Layer 2 Deterministic Geometry/Topology Gate & Reward Aggregator (R_total in [-10, +10], AD-03, ZERO VTK/QtGui).
#include <TubeCAD/Workspace/VerifierLoop.h>
#include "VerifierLoopInternal.h"
#include "VerifierLoopSheetMetalOracles.h"
#include "VerifierLoopSurfaceOracles.h"
#include "WorkspaceSurfaceDomainOps.h"

#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Workspace/ContractComplianceVerifier.h>
#include <TubeCAD/Workspace/CpuOrthoIdShader.h>
#include <TubeCAD/Workspace/HlrSvgExporter.h>

#include <BRepAlgoAPI_Check.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>

#include <QDir>
#include <QJsonArray>

#include <algorithm>
#include <cmath>
#include <exception>

namespace TubeCAD::Workspace {

namespace detail {

void appendVerifyDiag(SandboxVerifyReport& rep,
                      const QString& severity,
                      const QString& code,
                      const QString& src,
                      const QString& msg,
                      QJsonObject details)
{
    rep.diagnostics.push_back({severity, code, src, msg, std::move(details)});
}

} // namespace detail

namespace {

struct ShapeHealthMetrics {
    bool brepValid = false;
    int solidCount = 0;
    int faceCount = 0;
    double volumeMm3 = 0.0;
    double danglingEdgeLengthMm = 0.0;
    double selfIntersectionRatioPct = 0.0;
};

ShapeHealthMetrics inspectSingleBRepHealth(const TopoDS_Shape& shape, bool skipBopSelfIntersect = false)
{
    ShapeHealthMetrics m;
    if (shape.IsNull()) return m;

    try {
        for (TopExp_Explorer sExp(shape, TopAbs_SOLID); sExp.More(); sExp.Next()) ++m.solidCount;

        TopTools_IndexedMapOfShape faceMap;
        TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
        m.faceCount = faceMap.Extent();

        TopTools_IndexedDataMapOfShapeListOfShape edgeFaceMap;
        TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeFaceMap);
        for (int i = 1; i <= edgeFaceMap.Extent(); ++i) {
            const TopoDS_Edge edge = TopoDS::Edge(edgeFaceMap.FindKey(i));
            if (edge.IsNull() || BRep_Tool::Degenerated(edge)) continue;
            const TopTools_ListOfShape& adj = edgeFaceMap(i);
            if (adj.Extent() < 2) {
                GProp_GProps lp;
                BRepGProp::LinearProperties(edge, lp);
                if (std::isfinite(lp.Mass()) && lp.Mass() > 0.0) m.danglingEdgeLengthMm += lp.Mass();
            }
        }

        // Surface-derived solids already passed full geometric BRepCheck_Analyzer in OcctPatchBridge::convert;
        // topology-only verification here avoids re-projecting hundreds of high-span B-spline rim PCurves.
        BRepCheck_Analyzer analyzer(shape, skipBopSelfIntersect ? Standard_False : Standard_True);
        const bool checkOk = (analyzer.IsValid() == Standard_True);

        if (!skipBopSelfIntersect) {
            BRepAlgoAPI_Check siCheck;
            siCheck.SetRunParallel(detail::kOcctRunParallel);
            siCheck.SetData(shape, Standard_False /*bTestSE*/, Standard_True /*bTestSI*/);
            siCheck.Perform();
            if (!siCheck.IsValid()) {
                int faultyCount = 0;
                for (BOPAlgo_ListIteratorOfListOfCheckResult it(siCheck.Result()); it.More(); it.Next()) {
                    faultyCount += std::max(1, it.Value().GetFaultyShapes1().Extent());
                }
                m.selfIntersectionRatioPct = std::min(
                    100.0, (100.0 * static_cast<double>(faultyCount)) / std::max(1, m.faceCount));
            }
        }

        if (m.solidCount > 0) {
            GProp_GProps vp;
            const Standard_Real gkErr = skipBopSelfIntersect
                ? BRepGProp::VolumePropertiesGK(shape, vp, 1e-4, Standard_False, Standard_False, Standard_False, Standard_False)
                : -1.0;
            if (gkErr < 0.0 || !std::isfinite(vp.Mass())) {
                vp = GProp_GProps();
                BRepGProp::VolumeProperties(shape, vp);
            }
            m.volumeMm3 = std::abs(vp.Mass());
        }

        m.brepValid = checkOk && (m.solidCount > 0) && (m.volumeMm3 > 1e-6) &&
                      (m.danglingEdgeLengthMm <= 1e-4) && (m.selfIntersectionRatioPct <= 1e-6);
    } catch (const Standard_Failure&) {
        m.brepValid = false;
    }
    return m;
}

} // namespace

QJsonObject VerifyDiagnostic::toJson() const
{
    QJsonObject o{
        {QStringLiteral("severity"), severity},
        {QStringLiteral("code"), code},
        {QStringLiteral("sourceId"), sourceId},
        {QStringLiteral("message"), message}
    };
    if (!details.isEmpty()) o[QStringLiteral("details")] = details;
    return o;
}

QJsonObject SandboxVerifyReport::toJson() const
{
    QJsonArray diagsArr;
    for (const auto& d : diagnostics) diagsArr.append(d.toJson());
    QJsonArray conflictIds;
    for (int id : solveSpaceConflictIds) conflictIds.append(id);

    QJsonObject o{
        {QStringLiteral("pha1Passed"), pha1Passed},
        {QStringLiteral("geometryValid"), geometryValid},
        {QStringLiteral("dfmAllClear"), dfmAllClear},
        {QStringLiteral("rewardTotal"), rewardTotal},
        {QStringLiteral("sGeom"), sGeom},
        {QStringLiteral("sDfm"), sDfm},
        {QStringLiteral("sParametric"), sParametric},
        {QStringLiteral("totalVolumeMm3"), totalVolumeMm3},
        {QStringLiteral("danglingEdgeLengthMm"), danglingEdgeLengthMm},
        {QStringLiteral("selfIntersectionRatioPct"), selfIntersectionRatioPct},
        {QStringLiteral("solveSpaceConflictCount"), solveSpaceConflictCount},
        {QStringLiteral("solveSpaceConflictIds"), conflictIds},
        {QStringLiteral("danglingTopoRefCount"), danglingTopoRefCount},
        {QStringLiteral("dfmSummary"), QJsonObject{
            {QStringLiteral("bentTubeViolationCount"), bentTubeViolationCount},
            {QStringLiteral("unnotchedIntersectionCount"), unnotchedIntersectionCount},
            {QStringLiteral("maxLaserInnerPenetrationMm"), maxLaserInnerPenetrationMm},
            {QStringLiteral("minStlClearanceMm"), std::isfinite(minStlClearanceMm) && minStlClearanceMm < 1e8 ? minStlClearanceMm : 0.0},
            {QStringLiteral("stlCollisionCount"), stlCollisionCount},
            {QStringLiteral("wrenchCollisionCount"), wrenchCollisionCount},
            {QStringLiteral("tigBlockedJunctionCount"), tigBlockedJunctionCount},
            {QStringLiteral("flatPlateValid"), flatPlateValid},
            {QStringLiteral("flatPlateThicknessMm"), flatPlateThicknessMm}
        }},
        {QStringLiteral("diagnostics"), diagsArr}
    };
    if (hasContractReport) {
        o[QStringLiteral("contractPassed")] = contractPassed;
        o[QStringLiteral("contractCompliance")] = contractReportJson;
    }
    if (hasCadBBox) {
        o[QStringLiteral("cadBBoxMm")] = QJsonObject{
            {QStringLiteral("min"), QJsonArray{cadBBoxMinMm.x(), cadBBoxMinMm.y(), cadBBoxMinMm.z()}},
            {QStringLiteral("max"), QJsonArray{cadBBoxMaxMm.x(), cadBBoxMaxMm.y(), cadBBoxMaxMm.z()}}
        };
    }
    if (!orthoPngPath.isEmpty()) o[QStringLiteral("orthoPngPath")] = orthoPngPath;
    if (!hlrSvgPath.isEmpty()) o[QStringLiteral("hlrSvgPath")] = hlrSvgPath;
    if (!orthoPngBase64.isEmpty()) {
        o[QStringLiteral("orthoPngBase64")] = orthoPngBase64;
        o[QStringLiteral("orthoWidthPx")] = orthoWidthPx;
        o[QStringLiteral("orthoHeightPx")] = orthoHeightPx;
    }
    if (!hlrSvgContent.isEmpty()) {
        o[QStringLiteral("hlrSvgContent")] = hlrSvgContent;
        o[QStringLiteral("hlrVisibleSegmentCount")] = hlrVisibleSegmentCount;
        o[QStringLiteral("hlrHiddenSegmentCount")] = hlrHiddenSegmentCount;
    }
    if (!placedSomHandles.isEmpty()) {
        QJsonArray somArr;
        for (const QString& h : placedSomHandles) somArr.append(h);
        o[QStringLiteral("placedSomHandles")] = somArr;
    }
    return o;
}

SandboxVerifyReport VerifierLoop::evaluateRawShape(const TopoDS_Shape& shape, const VerifyOptions& opts)
{
    SandboxVerifyReport rep;
    const ShapeHealthMetrics m = inspectSingleBRepHealth(shape);
    rep.danglingEdgeLengthMm = m.danglingEdgeLengthMm;
    rep.selfIntersectionRatioPct = m.selfIntersectionRatioPct;
    rep.totalVolumeMm3 = m.volumeMm3;

    if (!m.brepValid) {
        rep.geometryValid = false;
        rep.pha1Passed = false;
        rep.rewardTotal = -10.0;
        if (m.danglingEdgeLengthMm > 1e-4) {
            detail::appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_DANGLING_EDGES"),
                QStringLiteral("RawShape"),
                QStringLiteral("Open shell / dangling edges detected (DangEL = %1 mm).").arg(m.danglingEdgeLengthMm, 0, 'f', 3));
        }
        if (m.selfIntersectionRatioPct > 1e-6) {
            detail::appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_SELF_INTERSECTION"),
                QStringLiteral("RawShape"),
                QStringLiteral("Self-intersecting B-Rep detected (SIR = %1%).").arg(m.selfIntersectionRatioPct, 0, 'f', 2));
        }
        if (rep.diagnostics.empty()) {
            detail::appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_BREP_INVALID"),
                QStringLiteral("RawShape"), QStringLiteral("Invalid or empty B-Rep solid."));
        }
        return rep;
    }

    rep.geometryValid = true;
    rep.pha1Passed = true;
    rep.dfmAllClear = true;
    rep.sGeom = 1.0;
    rep.sDfm = 1.0;
    rep.sParametric = 1.0;
    if (opts.expectedTargetVolumeMm3 > 1e-3) {
        const double relErr = std::abs(m.volumeMm3 - opts.expectedTargetVolumeMm3) / opts.expectedTargetVolumeMm3;
        rep.sGeom = std::clamp(1.0 - relErr, 0.0, 1.0);
    }
    rep.rewardTotal = std::clamp(4.0 * rep.sGeom + 4.0 * rep.sDfm + 2.0 * rep.sParametric, -10.0, 10.0);
    return rep;
}

SandboxVerifyReport VerifierLoop::evaluateWorkspace(const CadWorkspaceDocument& ws, const VerifyOptions& opts)
{
    SandboxVerifyReport rep;
    const Model::PartDocument& part = ws.partDocument();

    if (part.hasCircularDependency()) {
        rep.rewardTotal = -10.0;
        detail::appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_DAG_CYCLE"),
            QStringLiteral("PartDocument"), QStringLiteral("Circular dependency detected in parametric DAG."));
        return rep;
    }

    int totalSketches = 0, zeroDofSketches = 0;
    for (const Model::Sketch* sk : part.sketches()) {
        if (!sk) continue;
        ++totalSketches;
        if (sk->degreesOfFreedom() == 0) ++zeroDofSketches;
        if (!sk->conflictingConstraintIds().empty()) {
            for (int cid : sk->conflictingConstraintIds()) {
                rep.solveSpaceConflictIds.push_back(cid);
                ++rep.solveSpaceConflictCount;
            }
            detail::appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_SOLVESPACE_CONFLICT"),
                QStringLiteral("Sketch_%1").arg(sk->id()),
                QStringLiteral("SolveSpace conflicting constraints detected (%1).")
                    .arg(static_cast<int>(sk->conflictingConstraintIds().size())));
        }
        if (sk->hostSupportState() != Model::TopoRefState::Valid) {
            ++rep.danglingTopoRefCount;
            detail::appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("WARN_DANGLING_SKETCH_SUPPORT"),
                QStringLiteral("Sketch_%1").arg(sk->id()),
                sk->errorMessage().isEmpty()
                    ? QStringLiteral("Sketch host support degraded or dangling.")
                    : sk->errorMessage());
        }
    }

    int activeFeatureCount = 0;
    bool anyHardFeatureFailure = false;
    for (const Model::IFeature* feat : part.features()) {
        if (!feat || feat->isSuppressed() || part.isFeatureRolledBack(feat->id())) continue;
        const QString errMsg = feat->errorMessage();
        if (errMsg.contains(QLatin1String("TOPOREF"), Qt::CaseInsensitive)) {
            ++rep.danglingTopoRefCount;
            detail::appendVerifyDiag(rep, QStringLiteral("WARN"), QStringLiteral("WARN_DANGLING_TOPOREF"),
                QStringLiteral("Feature_%1").arg(feat->id()), errMsg);
        }
        if (feat->isDatumFeature()) {
            if (!feat->isValid()) {
                anyHardFeatureFailure = true;
                detail::appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_DATUM_REBUILD_FAILED"),
                    QStringLiteral("Feature_%1").arg(feat->id()),
                    errMsg.isEmpty() ? QStringLiteral("Datum feature failed to solve.") : errMsg);
            }
            continue;
        }
        ++activeFeatureCount;
        if (!feat->isValid() || !feat->hasShape()) {
            anyHardFeatureFailure = true;
            detail::appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_FEATURE_REBUILD_FAILED"),
                QStringLiteral("Feature_%1").arg(feat->id()),
                errMsg.isEmpty() ? QStringLiteral("Feature failed to build valid shape.") : errMsg);
        }
    }

    const auto activeBodies = part.bodyRegistry().activeBodies();
    const auto& hiddenTubes = ws.hiddenTubeMemberIds();
    std::vector<const TubeCore::TubeFrameMember*> visibleTubes;
    for (const auto& tm : ws.tubeAssembly().members()) {
        if (std::find(hiddenTubes.begin(), hiddenTubes.end(), tm.id) == hiddenTubes.end()) {
            visibleTubes.push_back(&tm);
        }
    }

    if (anyHardFeatureFailure || (activeBodies.empty() && visibleTubes.empty() && activeFeatureCount > 0)) {
        detail::evaluateSurfaceDomainOracles(ws, rep);
        rep.rewardTotal = -10.0;
        return rep;
    }

    std::vector<TopoDS_Shape> allCandidateShapes;
    bool allShapesHealthy = true;

    for (const auto& b : activeBodies) {
        if (b.kind == Model::BodyKind::SurfaceShell) {
            if (!detail::inspectSurfaceShellBodyHealth(b, allCandidateShapes, rep)) allShapesHealthy = false;
            continue;
        }
        const auto* srcF = part.feature(b.sourceFeatureId);
        const auto* lastF = part.feature(b.lastFeatureId);
        const bool isSurfSolid = dynamic_cast<const Model::SubDSurfaceFeature*>(srcF) != nullptr ||
                                 dynamic_cast<const Model::SurfaceTrimFeature*>(srcF) != nullptr ||
                                 dynamic_cast<const Model::SplitPanelsFeature*>(srcF) != nullptr ||
                                 dynamic_cast<const Model::SubDSurfaceFeature*>(lastF) != nullptr;
        const ShapeHealthMetrics m = inspectSingleBRepHealth(b.shape, isSurfSolid);
        rep.danglingEdgeLengthMm += m.danglingEdgeLengthMm;
        rep.selfIntersectionRatioPct = std::max(rep.selfIntersectionRatioPct, m.selfIntersectionRatioPct);
        rep.totalVolumeMm3 += m.volumeMm3;
        if (!m.brepValid) {
            allShapesHealthy = false;
            detail::appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_SOLID_BREP_INVALID"),
                QStringLiteral("B%1").arg(b.bodyId), QStringLiteral("Active solid body failed BRepCheck / DangEL / SIR gate."));
        } else {
            allCandidateShapes.push_back(b.shape);
        }
    }

    for (const auto* tm : visibleTubes) {
        if (tm->activeShape().IsNull()) {
            if (tm->kind == TubeCore::TubeMemberKind::BentTube && !tm->bentValidation.valid) {
                ++rep.bentTubeViolationCount;
                detail::appendVerifyDiag(rep, QStringLiteral("ERROR"),
                    tm->bentValidation.errorCode.isEmpty() ? QStringLiteral("ERR_BENT_TUBE_INVALID") : tm->bentValidation.errorCode,
                    QStringLiteral("T%1").arg(tm->id), tm->bentValidation.message);
            }
            allShapesHealthy = false;
            continue;
        }
        const ShapeHealthMetrics m = inspectSingleBRepHealth(tm->activeShape());
        rep.danglingEdgeLengthMm += m.danglingEdgeLengthMm;
        rep.selfIntersectionRatioPct = std::max(rep.selfIntersectionRatioPct, m.selfIntersectionRatioPct);
        rep.totalVolumeMm3 += m.volumeMm3;
        if (!m.brepValid) {
            allShapesHealthy = false;
            detail::appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_TUBE_BREP_INVALID"),
                QStringLiteral("T%1").arg(tm->id), QStringLiteral("Tube B-Rep failed manifold validity check."));
        } else {
            allCandidateShapes.push_back(tm->activeShape());
        }
    }

    if (!detail::inspectSheetMetalBRepHealth(ws, allCandidateShapes, rep)) {
        allShapesHealthy = false;
    }

    if (!allShapesHealthy || (allCandidateShapes.empty() && (activeFeatureCount > 0 || !visibleTubes.empty() || !ws.sheetMetalAssembly().empty()))) {
        rep.rewardTotal = -10.0;
        return rep;
    }

    if (allCandidateShapes.empty()) {
        rep.geometryValid = false;
        rep.pha1Passed = false;
        rep.rewardTotal = (rep.solveSpaceConflictCount > 0) ? -2.0 : 0.0;
        detail::appendVerifyDiag(rep, QStringLiteral("INFO"), QStringLiteral("INFO_EMPTY_SOLIDS"),
            QStringLiteral("Workspace"), QStringLiteral("Workspace contains no active solid bodies or tube members."));
        if (!opts.contractJson.isEmpty()) {
            rep.hasContractReport = true;
            const auto crep = ContractComplianceVerifier::evaluate(ws, opts.contractJson);
            rep.contractPassed = crep.contractPassed;
            rep.contractReportJson = crep.toJson();
            for (const auto& cd : crep.diagnostics) rep.diagnostics.push_back(cd);
            if (!rep.contractPassed) rep.rewardTotal = -10.0;
        }
        return rep;
    }

    try {
        Bnd_Box cadBox;
        for (const auto& s : allCandidateShapes) {
            if (!s.IsNull()) BRepBndLib::Add(s, cadBox);
        }
        if (!cadBox.IsVoid()) {
            double x0 = 0.0, y0 = 0.0, z0 = 0.0, x1 = 0.0, y1 = 0.0, z1 = 0.0;
            cadBox.Get(x0, y0, z0, x1, y1, z1);
            rep.hasCadBBox = true;
            rep.cadBBoxMinMm = Eigen::Vector3d(x0, y0, z0);
            rep.cadBBoxMaxMm = Eigen::Vector3d(x1, y1, z1);
        }
    } catch (const Standard_Failure&) {
    }

    rep.geometryValid = true;
    const double dfmPenalty = detail::evaluateAllShopFloorDfmOracles(
        ws, opts, activeBodies, visibleTubes, allCandidateShapes, rep)
        + detail::evaluateSheetMetalPressBrakeOracles(ws, rep)
        + detail::evaluateSurfaceDomainOracles(ws, rep);

    rep.sGeom = 1.0;
    if (opts.expectedTargetVolumeMm3 > 1e-3 && rep.totalVolumeMm3 > 0.0) {
        const double relErr = std::abs(rep.totalVolumeMm3 - opts.expectedTargetVolumeMm3) / opts.expectedTargetVolumeMm3;
        rep.sGeom = std::clamp(1.0 - relErr, 0.0, 1.0);
    }
    rep.sDfm = std::clamp(1.0 - dfmPenalty, 0.0, 1.0);
    rep.dfmAllClear = (dfmPenalty <= 1e-9);

    if (rep.solveSpaceConflictCount > 0 || rep.danglingTopoRefCount > 0) rep.sParametric = 0.0;
    else if (totalSketches == 0 || zeroDofSketches == totalSketches) rep.sParametric = 1.0;
    else rep.sParametric = 0.75 + 0.25 * (static_cast<double>(zeroDofSketches) / totalSketches);

    if (!opts.contractJson.isEmpty()) {
        rep.hasContractReport = true;
        rep.contractPassed = false; // Fail-Closed until verified
        const auto crep = ContractComplianceVerifier::evaluate(ws, opts.contractJson);
        rep.contractPassed = crep.contractPassed;
        rep.contractReportJson = crep.toJson();
        for (const auto& cd : crep.diagnostics) {
            rep.diagnostics.push_back(cd);
        }
    }

    rep.pha1Passed = rep.geometryValid &&
                     (rep.solveSpaceConflictCount == 0) &&
                     (rep.danglingTopoRefCount == 0) &&
                     rep.dfmAllClear &&
                     (!rep.hasContractReport || rep.contractPassed);
    rep.rewardTotal = std::clamp(4.0 * rep.sGeom + 4.0 * rep.sDfm + 2.0 * rep.sParametric, -10.0, 10.0);
    if (rep.hasContractReport && !rep.contractPassed) {
        rep.rewardTotal = std::min(rep.rewardTotal, -5.0);
    }

    const QString visDir = opts.visualOutputDir.trimmed();
    const bool wantDiskVisuals = rep.geometryValid && !visDir.isEmpty();
    const bool allowRamVisuals = rep.geometryValid && (!opts.visualSensorsOnlyOnPha1Pass || rep.pha1Passed);
    const bool wantOrtho = wantDiskVisuals || (allowRamVisuals && opts.includeOrthoPngBase64);
    const bool wantHlr = wantDiskVisuals || (allowRamVisuals && opts.includeHlrSvg);
    if (wantOrtho || wantHlr) {
        try {
            QString pngOut, svgOut;
            if (wantDiskVisuals) {
                QDir().mkpath(visDir);
                pngOut = QDir(visDir).filePath(QStringLiteral("verify_ortho_2x2.png"));
                svgOut = QDir(visDir).filePath(QStringLiteral("verify_hlr.svg"));
            }
            const int imgSize = std::clamp(opts.orthoImageSizePx, 256, 2048);
            if (wantOrtho) {
                OrthoRenderOptions oopts;
                oopts.imageSizePx = imgSize;
                oopts.hasRoiBox = opts.hasRoiBox;
                oopts.roiMinMm = opts.roiMinMm;
                oopts.roiMaxMm = opts.roiMaxMm;
                oopts.focusHandles = opts.focusHandles;
                const auto orthoRep = CpuOrthoIdShader::renderQuadSheet(ws, pngOut, oopts);
                if (orthoRep.success) {
                    if (!pngOut.isEmpty()) rep.orthoPngPath = pngOut;
                    if (allowRamVisuals && opts.includeOrthoPngBase64 && !orthoRep.pngBytes.isEmpty()) {
                        rep.orthoPngBase64 = QString::fromLatin1(orthoRep.pngBytes.toBase64());
                        rep.orthoWidthPx = orthoRep.width;
                        rep.orthoHeightPx = orthoRep.height;
                    }
                    for (const auto& lbl : orthoRep.placedLabels) {
                        if (!rep.placedSomHandles.contains(lbl.handle)) rep.placedSomHandles.append(lbl.handle);
                    }
                }
            }
            if (wantHlr) {
                HlrSvgExportOptions hopts;
                hopts.canvasSizePx = imgSize;
                const auto hlrRep = HlrSvgExporter::exportQuadSheetSvg(ws, svgOut, hopts);
                if (hlrRep.success) {
                    if (!svgOut.isEmpty()) rep.hlrSvgPath = svgOut;
                    if (allowRamVisuals && opts.includeHlrSvg && !hlrRep.svgContent.isEmpty()) {
                        rep.hlrSvgContent = hlrRep.svgContent;
                        rep.hlrVisibleSegmentCount = hlrRep.visibleSegmentCount;
                        rep.hlrHiddenSegmentCount = hlrRep.hiddenSegmentCount;
                    }
                }
            }
        } catch (const Standard_Failure&) {
        }
    }
    return rep;
}

SandboxVerifyReport VerifierLoop::verifyCandidateTransaction(
    const CadWorkspaceDocument& baselineWs,
    const Model::CadTransaction& candidateTx,
    const VerifyOptions& opts)
{
    try {
        auto sandboxClone = baselineWs.forkForSinglePreview();
        QString execErr;
        if (!sandboxClone->executeTransaction(candidateTx, nullptr, &execErr)) {
            SandboxVerifyReport failRep;
            failRep.rewardTotal = -10.0;
            detail::appendVerifyDiag(failRep, QStringLiteral("ERROR"), QStringLiteral("ERR_CANDIDATE_TX_FAILED"),
                candidateTx.txId.isEmpty() ? QStringLiteral("CandidateTx") : candidateTx.txId, execErr);
            return failRep;
        }
        return evaluateWorkspace(*sandboxClone, opts);
    } catch (const Standard_Failure& ex) {
        SandboxVerifyReport failRep;
        failRep.rewardTotal = -10.0;
        detail::appendVerifyDiag(failRep, QStringLiteral("ERROR"), QStringLiteral("ERR_OCCT_EXCEPTION"),
            candidateTx.txId.isEmpty() ? QStringLiteral("CandidateTx") : candidateTx.txId,
            QStringLiteral("OCCT exception during candidate verification: %1").arg(QLatin1String(ex.GetMessageString())));
        return failRep;
    } catch (const std::exception& ex) {
        SandboxVerifyReport failRep;
        failRep.rewardTotal = -10.0;
        detail::appendVerifyDiag(failRep, QStringLiteral("ERROR"), QStringLiteral("ERR_STD_EXCEPTION"),
            candidateTx.txId.isEmpty() ? QStringLiteral("CandidateTx") : candidateTx.txId,
            QStringLiteral("C++ exception during candidate verification: %1").arg(QString::fromLocal8Bit(ex.what())));
        return failRep;
    }
}

} // namespace TubeCAD::Workspace
