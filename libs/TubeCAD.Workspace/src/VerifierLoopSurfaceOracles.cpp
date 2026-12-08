// libs/TubeCAD.Workspace/src/VerifierLoopSurfaceOracles.cpp
// Layer 2 headless Surface / Sub-D VerifierLoop Oracles:
// (1) SurfaceBRepValid, (2) SubDSelfIntersect, (3) OuterSkinUntouched, (4) DraftUndercut, (5) KeepOut.
#include "VerifierLoopSurfaceOracles.h"
#include "WorkspaceSurfaceDomainOps.h"

#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/KeepOutClearanceEngine.h>
#include <TubeCAD/SubDCore/SubDDimensionSolver.h>
#include <TubeCAD/SubDCore/SubDFastTessellator.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <Poly_Triangulation.hxx>
#include <Standard_Failure.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

namespace TubeCAD::Workspace::detail {

namespace {

SubDCore::CleanTriMesh tessellateShapeToCleanTriMesh(const TopoDS_Shape& shape, double deflectionMm = 0.8)
{
    SubDCore::CleanTriMesh out;
    if (shape.IsNull()) return out;
    try {
        BRepMesh_IncrementalMesh mesher(shape, deflectionMm, Standard_False, 0.35, Standard_True);
        (void)mesher;
        for (TopExp_Explorer fExp(shape, TopAbs_FACE); fExp.More(); fExp.Next()) {
            const TopoDS_Face f = TopoDS::Face(fExp.Current());
            TopLoc_Location loc;
            const Handle(Poly_Triangulation) tri = BRep_Tool::Triangulation(f, loc);
            if (tri.IsNull() || tri->NbNodes() <= 0 || tri->NbTriangles() <= 0) continue;
            const gp_Trsf trsf = loc.Transformation();
            const int baseIdx = static_cast<int>(out.vertices.size());
            out.vertices.reserve(out.vertices.size() + static_cast<size_t>(tri->NbNodes()));
            for (int ni = 1; ni <= tri->NbNodes(); ++ni) {
                const gp_Pnt p = tri->Node(ni).Transformed(trsf);
                out.vertices.emplace_back(p.X(), p.Y(), p.Z());
            }
            const bool rev = (f.Orientation() == TopAbs_REVERSED);
            out.triangles.reserve(out.triangles.size() + static_cast<size_t>(tri->NbTriangles()));
            for (int ti = 1; ti <= tri->NbTriangles(); ++ti) {
                int n1 = 0, n2 = 0, n3 = 0;
                tri->Triangle(ti).Get(n1, n2, n3);
                if (rev) std::swap(n2, n3);
                out.triangles.push_back({baseIdx + n1 - 1, baseIdx + n2 - 1, baseIdx + n3 - 1});
            }
        }
    } catch (const Standard_Failure&) {
        out.vertices.clear();
        out.triangles.clear();
    }
    return out;
}

double runKeepOutQueryAndReport(const Model::SubDSurfaceFeature& subd,
                                const QString& srcId,
                                const QString& groupLabel,
                                const std::vector<SubDCore::KeepOutSourceMesh>& sources,
                                const std::vector<SubDCore::WheelArchEnvelope>& envelopes,
                                double minClearanceMm,
                                SandboxVerifyReport& rep)
{
    if (sources.empty() && envelopes.empty()) return 0.0;
    SubDCore::KeepOutClearanceEngine koEngine;
    if (!koEngine.buildUnifiedBvh(sources, envelopes)) return 0.0;
    SubDCore::KeepOutQueryOptions qOpts;
    qOpts.minClearanceMm = std::max(0.0, minClearanceMm);
    const bool usePowerShell = !subd.keepOpenShell() &&
        subd.wave2Ext().powerShellEnabled && subd.wave2Ext().powerShellOptions.has_value();
    if (usePowerShell) {
        const auto& ps = *subd.wave2Ext().powerShellOptions;
        qOpts.includeThickness = ps.baseOptions.inward;
        double maxT = ps.baseOptions.thicknessMm;
        for (const auto& [reg, t] : ps.regionThicknessMm) { (void)reg; maxT = std::max(maxT, t); }
        for (const auto& [fi, t] : ps.faceThicknessMm) { (void)fi; maxT = std::max(maxT, t); }
        qOpts.inwardThicknessMm = qOpts.includeThickness ? maxT : 0.0;
    } else {
        qOpts.includeThickness = subd.thickenEnabled() && !subd.keepOpenShell();
        qOpts.inwardThicknessMm = qOpts.includeThickness ? subd.thickenOptions().thicknessMm : 0.0;
    }
    const SubDCore::SubDCage queryCage = subd.wave2Ext().hasAnyWave2Data()
        ? subd.evaluatedSurfaceCage()
        : effectiveSubDCageForQuery(subd);
    const auto qRes = koEngine.queryClearance(queryCage, qOpts);
    if (qRes.ok && qRes.minEffectiveClearanceMm < 0.0) {
        appendVerifyDiag(
            rep, QStringLiteral("ERROR"),
            QStringLiteral("ERR_KEEPOUT_COLLISION"),
            srcId,
            QStringLiteral("Sub-D fairing penetrates %1 keep-out zone (min clearance %2 mm).")
                .arg(groupLabel).arg(qRes.minEffectiveClearanceMm, 0, 'f', 2),
            QJsonObject{{QStringLiteral("minEffectiveClearanceMm"), qRes.minEffectiveClearanceMm}});
        return 0.50;
    }
    if (qRes.ok && qRes.warnKeepOutClearance) {
        appendVerifyDiag(
            rep, QStringLiteral("WARN"),
            QStringLiteral("WARN_KEEPOUT_CLEARANCE"),
            srcId,
            QStringLiteral("Sub-D fairing violates %1 keep-out clearance (%2 mm < %3 mm).")
                .arg(groupLabel)
                .arg(qRes.minEffectiveClearanceMm, 0, 'f', 2)
                .arg(qOpts.minClearanceMm, 0, 'f', 1),
            QJsonObject{{QStringLiteral("minEffectiveClearanceMm"), qRes.minEffectiveClearanceMm}});
        return 0.15;
    }
    return 0.0;
}

} // namespace

bool inspectSurfaceShellBodyHealth(
    const Model::SolidBodyRecord& body,
    std::vector<TopoDS_Shape>& inoutCandidateShapes,
    SandboxVerifyReport& rep)
{
    if (body.shape.IsNull()) {
        appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_BREP_CONVERT_INVALID"),
                         QStringLiteral("B%1").arg(body.bodyId),
                         QStringLiteral("SurfaceShell body has null B-Rep shape."));
        return false;
    }

    try {
        TopExp_Explorer shellExp(body.shape, TopAbs_SHELL);
        if (!shellExp.More()) {
            appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_BREP_CONVERT_INVALID"),
                             QStringLiteral("B%1").arg(body.bodyId),
                             QStringLiteral("SurfaceShell body contains no TopAbs_SHELL."));
            return false;
        }
        if (BRepCheck_Analyzer(body.shape, Standard_False).IsValid() != Standard_True) {
            appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_BREP_CONVERT_INVALID"),
                             QStringLiteral("B%1").arg(body.bodyId),
                             QStringLiteral("SurfaceShell body failed BRepCheck_Analyzer."));
            return false;
        }
        Bnd_Box sBox;
        BRepBndLib::Add(body.shape, sBox);
        if (sBox.IsVoid() || sBox.SquareExtent() <= 1e-6) {
            appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_BREP_CONVERT_INVALID"),
                             QStringLiteral("B%1").arg(body.bodyId),
                             QStringLiteral("SurfaceShell body has degenerate surface area."));
            return false;
        }
        bool hasNonDegenerateFace = false;
        for (TopExp_Explorer fExp(body.shape, TopAbs_FACE); fExp.More(); fExp.Next()) {
            const TopoDS_Face f = TopoDS::Face(fExp.Current());
            BRepAdaptor_Surface s(f, Standard_False);
            const double uMid = 0.5 * (s.FirstUParameter() + s.LastUParameter());
            const double vMid = 0.5 * (s.FirstVParameter() + s.LastVParameter());
            gp_Pnt pm;
            gp_Vec dU, dV;
            s.D1(uMid, vMid, pm, dU, dV);
            if (dU.Crossed(dV).Magnitude() > 1e-8) {
                hasNonDegenerateFace = true;
                break;
            }
        }
        if (!hasNonDegenerateFace) {
            appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_BREP_CONVERT_INVALID"),
                             QStringLiteral("B%1").arg(body.bodyId),
                             QStringLiteral("SurfaceShell body has degenerate surface area."));
            return false;
        }
        inoutCandidateShapes.push_back(body.shape);
        return true;
    } catch (const Standard_Failure&) {
        appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_BREP_CONVERT_INVALID"),
                         QStringLiteral("B%1").arg(body.bodyId),
                         QStringLiteral("OCCT exception validating SurfaceShell body."));
        return false;
    }
}

double evaluateSurfaceDomainOracles(
    const CadWorkspaceDocument& ws,
    SandboxVerifyReport& rep)
{
    double penalty = 0.0;
    const auto& part = ws.partDocument();

    for (const Model::IFeature* feat : part.features()) {
        if (!feat || feat->isSuppressed() || part.isFeatureRolledBack(feat->id())) continue;

        // Oracle 3: OuterSkinUntouched on Fairing Boss ExtrudeFeature
        if (const auto* ext = dynamic_cast<const Model::ExtrudeFeature*>(feat)) {
            if (ext->enforceOuterSkinUntouched() &&
                ext->diagnosticCode() == QLatin1String("ERR_BOSS_BREACHED_OUTER_SKIN")) {
                appendVerifyDiag(rep, QStringLiteral("ERROR"),
                                 QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN"),
                                 QStringLiteral("Feature_%1").arg(ext->id()),
                                 ext->errorMessage());
                penalty += 1.0;
            }
            continue;
        }

        // Oracle 6 (Wave 2): SubD3DCurveFeature (BRepCheck valid & deviation <= 0.01 mm)
        if (const auto* crv = dynamic_cast<const Model::SubD3DCurveFeature*>(feat)) {
            const QString cSrcId = QStringLiteral("Feature_%1").arg(crv->id());
            if (!crv->isValid() || !crv->hasShape()) {
                appendVerifyDiag(rep, QStringLiteral("ERROR"),
                                 crv->diagnosticCode().isEmpty() ? QStringLiteral("ERR_SUBD_3D_CURVE_INVALID") : crv->diagnosticCode(),
                                 cSrcId,
                                 crv->errorMessage().isEmpty() ? QStringLiteral("SubD3DCurveFeature produced invalid wire.") : crv->errorMessage());
                penalty += 1.0;
                continue;
            }
            bool wireHealthy = false;
            try {
                TopExp_Explorer eExp(crv->shape(), TopAbs_EDGE);
                wireHealthy = eExp.More() == Standard_True &&
                              BRepCheck_Analyzer(crv->shape()).IsValid() == Standard_True;
            } catch (const Standard_Failure&) {
                wireHealthy = false;
            }
            if (!wireHealthy) {
                appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_SUBD_3D_CURVE_INVALID"),
                                 cSrcId, QStringLiteral("SubD3DCurveFeature TopoDS_Wire failed BRepCheck_Analyzer."));
                penalty += 1.0;
                continue;
            }
            if (!std::isfinite(crv->maxDeviationMm()) || crv->maxDeviationMm() > 0.01 + 1e-9) {
                appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_SUBD_3D_CURVE_DEVIATION"),
                                 cSrcId,
                                 QStringLiteral("SubD3DCurveFeature maxDeviationMm (%1 mm) exceeded 0.01 mm.")
                                     .arg(crv->maxDeviationMm(), 0, 'f', 4),
                                 QJsonObject{{QStringLiteral("maxDeviationMm"), crv->maxDeviationMm()}});
                penalty += 0.50;
            }
            continue;
        }

        const auto* subd = dynamic_cast<const Model::SubDSurfaceFeature*>(feat);
        if (!subd) continue;

        const QString srcId = QStringLiteral("Feature_%1").arg(subd->id());

        // Oracle 7 (Wave 2): DimensionSolver (maxDistResidualMm <= 0.01 mm, maxAngleResidualDeg <= 0.05 deg)
        if (subd->wave2Ext().dimensionsEnabled && !subd->wave2Ext().dimensionConstraints.empty()) {
            SubDCore::SubDDimensionSolveOptions dOpts = subd->wave2Ext().dimensionSolveOptions;
            if (!dOpts.useSymmetryPlane && subd->symmetryPlane().has_value()) {
                dOpts.useSymmetryPlane = true;
                dOpts.symmetryPlane = *subd->symmetryPlane();
            }
            const auto dimRes = SubDCore::SubDDimensionSolver::solve(
                subd->cage(), subd->wave2Ext().dimensionConstraints, dOpts);
            if (!dimRes.ok) {
                appendVerifyDiag(rep, QStringLiteral("ERROR"),
                                 dimRes.diagnosticCode.empty() ? QStringLiteral("ERR_SUBD_DIM_OVERCONSTRAINED")
                                                               : QString::fromStdString(dimRes.diagnosticCode),
                                 srcId,
                                 QString::fromStdString(dimRes.errorMessage));
                penalty += 1.0;
                continue;
            }
            if (!std::isfinite(dimRes.maxDistResidualMm) || dimRes.maxDistResidualMm > 0.01 + 1e-9 ||
                !std::isfinite(dimRes.maxAngleResidualDeg) || dimRes.maxAngleResidualDeg > 0.05 + 1e-9) {
                appendVerifyDiag(rep, QStringLiteral("ERROR"), QStringLiteral("ERR_SUBD_DIM_RESIDUAL_EXCEEDED"),
                                 srcId,
                                 QStringLiteral("Sub-D DimensionSolver residual exceeded tolerance (%1 mm / %2 deg).")
                                     .arg(dimRes.maxDistResidualMm, 0, 'f', 4)
                                     .arg(dimRes.maxAngleResidualDeg, 0, 'f', 3),
                                 QJsonObject{
                                     {QStringLiteral("maxDistResidualMm"), dimRes.maxDistResidualMm},
                                     {QStringLiteral("maxAngleResidualDeg"), dimRes.maxAngleResidualDeg}
                                 });
                penalty += 0.50;
            }
        }

        // Oracle 2: SubDSelfIntersect
        if (subd->diagnosticCode() == QLatin1String("ERR_SUBD_SELF_INTERSECT")) {
            appendVerifyDiag(rep, QStringLiteral("ERROR"),
                             QStringLiteral("ERR_SUBD_SELF_INTERSECT"),
                             srcId,
                             subd->errorMessage().isEmpty()
                                 ? QStringLiteral("Sub-D cage has 1-ring fold or self-intersection.")
                                 : subd->errorMessage());
            penalty += 1.0;
            continue;
        }
        const SubDCore::SubDCage effCage = subd->wave2Ext().hasAnyWave2Data()
            ? subd->evaluatedSurfaceCage()
            : effectiveSubDCageForQuery(*subd);
        if (!effCage.empty()) {
            const auto selfRes = SubDCore::SubDTopologyOps::checkSelfIntersection(effCage);
            if (!selfRes.ok) {
                appendVerifyDiag(rep, QStringLiteral("ERROR"),
                                 QStringLiteral("ERR_SUBD_SELF_INTERSECT"),
                                 srcId,
                                 QString::fromStdString(selfRes.errorMessage));
                penalty += 1.0;
                continue;
            }
        }

        // Oracle 1 (feature-level): SurfaceBRepValid
        if (subd->diagnosticCode() == QLatin1String("ERR_BREP_CONVERT_INVALID")) {
            appendVerifyDiag(rep, QStringLiteral("ERROR"),
                             QStringLiteral("ERR_BREP_CONVERT_INVALID"),
                             srcId,
                             subd->errorMessage());
            penalty += 1.0;
            continue;
        }

        // Oracle 4: DraftUndercut (when draftCheckConfig().enabled == true)
        if (subd->draftCheckConfig().enabled && !effCage.empty()) {
            SubDCore::SubDFastTessellator tess;
            SubDCore::FastTessOptions tOpts;
            tOpts.samplesPerFaceAxis = 2;
            if (tess.initialize(effCage, tOpts) && tess.updatePositions(effCage.vertices())) {
                const auto draft = tess.computeDraftAngles(
                    subd->draftCheckConfig().pullDir, subd->draftCheckConfig().minDraftDeg);
                if (draft.ok && draft.warnDraftUndercut) {
                    appendVerifyDiag(
                        rep, QStringLiteral("WARN"),
                        QStringLiteral("WARN_DRAFT_UNDERCUT"),
                        srcId,
                        QStringLiteral("Sub-D surface has %1 undercut samples (min draft %2 deg).")
                            .arg(static_cast<qulonglong>(draft.undercutRedCount))
                            .arg(draft.minDraftAngleDeg, 0, 'f', 2),
                        QJsonObject{
                            {QStringLiteral("undercutCount"), static_cast<qint64>(draft.undercutRedCount)},
                            {QStringLiteral("undercutAreaRatio"), draft.undercutAreaRatio},
                            {QStringLiteral("minDraftAngleDeg"), draft.minDraftAngleDeg}
                        });
                    penalty += 0.15;
                }
            }
        }

        // Oracle 5: KeepOut (WheelArchParams envelopes + explicit KeepOutRefs: Solid, Tube, Scan)
        if (!subd->cage().empty()) {
            if (subd->wheelArchParams().has_value()) {
                const auto waRes = SubDCore::WheelArchEnvelopeBuilder::buildFourWheelEnvelopes(*subd->wheelArchParams());
                if (waRes.ok && !waRes.envelopes.empty()) {
                    penalty += runKeepOutQueryAndReport(
                        *subd, srcId, QStringLiteral("wheel-arch"), {}, waRes.envelopes, 15.0, rep);
                }
            }

            // Group enabled explicit keepOutRefs by quantized minClearanceMm so each threshold is enforced exactly
            std::map<int, std::vector<SubDCore::KeepOutSourceMesh>> refGroups;
            for (const auto& kref : subd->keepOutRefs()) {
                if (!kref.enabled) continue;
                const int clrKey = static_cast<int>(std::llround(std::max(0.0, kref.minClearanceMm) * 1000.0));
                if (kref.sourceObjectId < 0) {
                    if (ws.rawScanMesh() && !ws.rawScanMesh()->empty()) {
                        SubDCore::KeepOutSourceMesh src;
                        src.name = kref.label.isEmpty() ? std::string("ScanMesh") : kref.label.toStdString();
                        src.rawMesh = ws.rawScanMesh();
                        src.isClosedObstacle = false;
                        refGroups[clrKey].push_back(std::move(src));
                    }
                    continue;
                }
                const auto* targetFeat = part.feature(kref.sourceObjectId);
                const bool validFeat = targetFeat && targetFeat->id() != subd->id() &&
                                       !targetFeat->isSuppressed() &&
                                       !part.isFeatureRolledBack(targetFeat->id()) &&
                                       targetFeat->hasShape();
                const auto* member = ws.tubeAssembly().member(kref.sourceObjectId);
                const bool validTube = member && !member->activeShape().IsNull();

                // Disambiguate when PartDocument and TubeFrameAssembly share numeric IDs by matching label first
                const bool preferTube = validTube && (!validFeat ||
                    (!kref.label.isEmpty() && member->name() == kref.label && targetFeat->name() != kref.label));

                if (preferTube) {
                    // Use solid (non-hollow) outer tube envelope so points inside the tube bore count as penetrating (< 0)!
                    TopoDS_Shape keepOutTubeShape;
                    QString tubeErr;
                    const double outerR = member->isBoxSection()
                        ? 0.5 * std::min(member->cutWeldSpec.sectionWidthMm, member->cutWeldSpec.sectionHeightMm)
                        : member->outerRadiusMm();
                    if (!TubeCore::TubeSolidBuilder::buildExtendedSolidCutter(*member, outerR, 0.0, keepOutTubeShape, tubeErr) ||
                        keepOutTubeShape.IsNull()) {
                        keepOutTubeShape = member->activeShape();
                    }
                    auto tri = tessellateShapeToCleanTriMesh(keepOutTubeShape);
                    if (!tri.empty()) {
                        SubDCore::KeepOutSourceMesh src;
                        src.name = kref.label.isEmpty() ? member->name().toStdString() : kref.label.toStdString();
                        src.triMesh = std::move(tri);
                        src.isClosedObstacle = true;
                        refGroups[clrKey].push_back(std::move(src));
                    }
                } else if (validFeat) {
                    auto tri = tessellateShapeToCleanTriMesh(targetFeat->shape());
                    if (!tri.empty()) {
                        SubDCore::KeepOutSourceMesh src;
                        src.name = kref.label.isEmpty() ? targetFeat->name().toStdString() : kref.label.toStdString();
                        src.triMesh = std::move(tri);
                        src.isClosedObstacle = true;
                        refGroups[clrKey].push_back(std::move(src));
                    }
                }
            }
            for (const auto& [clrKey, sources] : refGroups) {
                penalty += runKeepOutQueryAndReport(
                    *subd, srcId, QStringLiteral("explicit"), sources, {},
                    static_cast<double>(clrKey) / 1000.0, rep);
            }
        }
    }

    return penalty;
}

} // namespace TubeCAD::Workspace::detail
