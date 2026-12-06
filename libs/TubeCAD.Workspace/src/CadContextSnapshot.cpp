// libs/TubeCAD.Workspace/src/CadContextSnapshot.cpp
// Layer 2 4-Tier Hierarchical CadContextSnapshot v1 (Compact | Standard | Full, AD-02/AD-04, ZERO VTK/QtGui).
#include <TubeCAD/Workspace/CadContextSnapshot.h>

#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h>
#include <TubeCAD/Workspace/CpuOrthoIdShader.h>
#include <TubeCAD/Workspace/HlrSvgExporter.h>
#include <TubeCAD/Workspace/ScanAnalyticQueryEngine.h>
#include <TubeCAD/Workspace/TubeCenterlineGraphExporter.h>

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Workspace {

namespace {

QJsonArray vec3Arr(double x, double y, double z)
{
    return QJsonArray{
        std::round(x * 1e4) / 1e4,
        std::round(y * 1e4) / 1e4,
        std::round(z * 1e4) / 1e4
    };
}

QJsonArray mat4ToJson(const Eigen::Matrix4d& m)
{
    QJsonArray rows;
    for (int r = 0; r < 4; ++r) {
        rows.append(QJsonArray{m(r, 0), m(r, 1), m(r, 2), m(r, 3)});
    }
    return rows;
}

void transformRawBox8CornersToWorld(const Scan::BoundingBox3f& rb,
                                    const Scan::ScanTransform& xf,
                                    Eigen::Vector3d& outMin,
                                    Eigen::Vector3d& outMax)
{
    outMin = Eigen::Vector3d::Constant(1e30);
    outMax = Eigen::Vector3d::Constant(-1e30);
    for (int mask = 0; mask < 8; ++mask) {
        const Eigen::Vector3d rawCorner(
            (mask & 1) ? rb.max[0] : rb.min[0],
            (mask & 2) ? rb.max[1] : rb.min[1],
            (mask & 4) ? rb.max[2] : rb.min[2]);
        const Eigen::Vector3d w = xf.rawToWorld(rawCorner);
        outMin = outMin.cwiseMin(w);
        outMax = outMax.cwiseMax(w);
    }
}

} // namespace

QString snapshotDetailLevelToString(SnapshotDetailLevel level)
{
    switch (level) {
        case SnapshotDetailLevel::Compact:  return QStringLiteral("Compact");
        case SnapshotDetailLevel::Standard: return QStringLiteral("Standard");
        case SnapshotDetailLevel::Full:     return QStringLiteral("Full");
    }
    return QStringLiteral("Standard");
}

SnapshotDetailLevel snapshotDetailLevelFromString(const QString& text)
{
    if (text.compare(QLatin1String("Compact"), Qt::CaseInsensitive) == 0) return SnapshotDetailLevel::Compact;
    if (text.compare(QLatin1String("Full"), Qt::CaseInsensitive) == 0) return SnapshotDetailLevel::Full;
    return SnapshotDetailLevel::Standard;
}

QJsonObject CadContextSnapshot::toJson() const
{
    QJsonObject o{
        {QStringLiteral("schemaVersion"), schemaVersion},
        {QStringLiteral("detailLevel"), snapshotDetailLevelToString(detailLevel)},
        {QStringLiteral("units"), QJsonObject{
            {QStringLiteral("length"), QStringLiteral("mm")},
            {QStringLiteral("angle"), QStringLiteral("deg")}
        }},
        {QStringLiteral("globalAndScan"), globalAndScan},
        {QStringLiteral("parametricDag"), parametricDag},
        {QStringLiteral("brepWingedGraph"), brepWingedGraph},
        {QStringLiteral("visualSensors"), visualSensors},
        {QStringLiteral("structuredDiagnostics"), structuredDiagnostics}
    };
    if (detailLevel != SnapshotDetailLevel::Compact && !centerlineGraph.isEmpty() &&
        centerlineGraph.value(QStringLiteral("memberCount")).toInt() > 0) {
        o[QStringLiteral("centerline_graph")] = centerlineGraph;
    }
    return o;
}

CadContextSnapshot CadContextSnapshotBuilder::capture(
    const CadWorkspaceDocument& ws,
    const SnapshotCaptureOptions& opts)
{
    CadContextSnapshot snap;
    snap.detailLevel = opts.detailLevel;
    const int dl = static_cast<int>(opts.detailLevel);

    snap.topologyReport = BRepTopologyExtractor::extract(ws);

    // === Tier 1: Global Frame & Scan Reference ===
    Bnd_Box worldBox;
    for (const auto& b : ws.partDocument().bodyRegistry().activeBodies()) {
        if (!b.shape.IsNull()) BRepBndLib::Add(b.shape, worldBox);
    }
    for (const auto& tm : ws.tubeAssembly().members()) {
        if (!tm.activeShape().IsNull()) BRepBndLib::Add(tm.activeShape(), worldBox);
    }
    for (const auto& sp : ws.sheetMetalAssembly().parts()) {
        if (!sp.foldedShape.IsNull()) BRepBndLib::Add(sp.foldedShape, worldBox);
    }
    if (ws.rawScanMesh() && ws.rawScanMesh()->bounds().valid) {
        Eigen::Vector3d wMin, wMax;
        transformRawBox8CornersToWorld(ws.rawScanMesh()->bounds(), ws.scanState().transform, wMin, wMax);
        worldBox.Update(wMin.x(), wMin.y(), wMin.z(), wMax.x(), wMax.y(), wMax.z());
    }

    QJsonObject bboxJson;
    if (!worldBox.IsVoid()) {
        double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
        worldBox.Get(x0, y0, z0, x1, y1, z1);
        bboxJson[QStringLiteral("min")] = vec3Arr(x0, y0, z0);
        bboxJson[QStringLiteral("max")] = vec3Arr(x1, y1, z1);
    }

    const bool scanLoaded = (ws.rawScanMesh() != nullptr && !ws.rawScanMesh()->empty());
    QJsonObject globalScan{
        {QStringLiteral("worldBBoxMm"), bboxJson},
        {QStringLiteral("scanLoaded"), scanLoaded},
        {QStringLiteral("scanTriangleCount"), scanLoaded ? static_cast<qint64>(ws.rawScanMesh()->triangleCount()) : 0},
        {QStringLiteral("scanSharedMemoryMapped"), scanLoaded ? ws.rawScanMesh()->isSharedMemoryMapped() : false}
    };
    if (dl >= 1) {
        globalScan[QStringLiteral("scanTransformMatrix4x4")] = mat4ToJson(ws.scanState().transform.worldMatrix());
        if (ws.scanState().cropActive && ws.scanState().cropBox.valid) {
            Eigen::Vector3d cwMin, cwMax;
            transformRawBox8CornersToWorld(ws.scanState().cropBox, ws.scanState().transform, cwMin, cwMax);
            globalScan[QStringLiteral("activeCropBoxMm")] = QJsonObject{
                {QStringLiteral("min"), vec3Arr(cwMin.x(), cwMin.y(), cwMin.z())},
                {QStringLiteral("max"), vec3Arr(cwMax.x(), cwMax.y(), cwMax.z())}
            };
        }
        if (ws.scanState().liveSectionActive && scanLoaded && ws.scanBvh()) {
            ScanQueryRequest sreq;
            sreq.kind = ScanQueryKind::LiveSection;
            sreq.seedPointWorld = ws.scanState().liveSectionOrigin;
            sreq.directionWorld = ws.scanState().liveSectionNormal;
            sreq.rdpTolMm = 0.10;
            const auto sres = ScanAnalyticQueryEngine::execute(ws, sreq);
            if (sres.valid) {
                globalScan[QStringLiteral("liveSectionPolylines2D")] = QJsonArray{
                    QJsonObject{
                        {QStringLiteral("originMm"), vec3Arr(sreq.seedPointWorld.x(), sreq.seedPointWorld.y(), sreq.seedPointWorld.z())},
                        {QStringLiteral("normal"), vec3Arr(sreq.directionWorld.x(), sreq.directionWorld.y(), sreq.directionWorld.z())},
                        {QStringLiteral("rdpTolMm"), sreq.rdpTolMm},
                        {QStringLiteral("loops"), sres.polylinesJson}
                    }
                };
            }
        }
        QJsonArray datumsArr;
        for (const auto& rp : ws.partDocument().referencePlanes()) {
            if (dl == 1 && rp.isDefault) continue;
            const auto& o = rp.plane.origin();
            const auto& n = rp.plane.normal();
            datumsArr.append(QJsonObject{
                {QStringLiteral("id"), QStringLiteral("DatumPlane_%1").arg(rp.id)},
                {QStringLiteral("name"), rp.name},
                {QStringLiteral("isDefault"), rp.isDefault},
                {QStringLiteral("origin"), vec3Arr(o.x(), o.y(), o.z())},
                {QStringLiteral("normal"), vec3Arr(n.x(), n.y(), n.z())}
            });
        }
        int dpIdx = 0;
        for (const auto& dp : ws.scanState().datumPoints) {
            datumsArr.append(QJsonObject{
                {QStringLiteral("id"), QStringLiteral("DatumPoint_%1").arg(++dpIdx)},
                {QStringLiteral("name"), dp.name},
                {QStringLiteral("origin"), vec3Arr(dp.position.x(), dp.position.y(), dp.position.z())}
            });
        }
        int daIdx = 0;
        for (const auto& da : ws.scanState().datumAxes) {
            const Eigen::Vector3d diff = da.p2 - da.p1;
            const Eigen::Vector3d dir = diff.norm() > 1e-12 ? Eigen::Vector3d(diff.normalized()) : Eigen::Vector3d(0.0, 0.0, 1.0);
            datumsArr.append(QJsonObject{
                {QStringLiteral("id"), QStringLiteral("DatumAxis_%1").arg(++daIdx)},
                {QStringLiteral("name"), da.name},
                {QStringLiteral("origin"), vec3Arr(da.p1.x(), da.p1.y(), da.p1.z())},
                {QStringLiteral("axis"), vec3Arr(dir.x(), dir.y(), dir.z())}
            });
        }
        globalScan[QStringLiteral("extractedDatums")] = datumsArr;
    }

    QJsonArray selArr;
    for (const auto& s : opts.activeUserSelection) {
        selArr.append(QJsonObject{
            {QStringLiteral("handle"), s.handle},
            {QStringLiteral("category"), s.category},
            {QStringLiteral("pickedPointWorld"), vec3Arr(s.pickedPointWorld.x(), s.pickedPointWorld.y(), s.pickedPointWorld.z())}
        });
    }
    globalScan[QStringLiteral("activeUserSelection")] = selArr;
    if (!opts.lastMeasureResult.isEmpty()) {
        globalScan[QStringLiteral("lastMeasureResult")] = opts.lastMeasureResult;
    }
    snap.globalAndScan = std::move(globalScan);

    // === Tier 2: Parametric DAG & Active Bodies ===
    QJsonArray dagNodes;
    for (Model::Sketch* sk : ws.partDocument().sketches()) {
        if (!sk) continue;
        const bool hasConflicts = !sk->conflictingConstraintIds().empty();
        QString supportLabel = QStringLiteral("FreePlane");
        const auto& hs = sk->hostSupport();
        if (hs.kind == Model::SketchHostKind::ReferencePlane) {
            supportLabel = QStringLiteral("DatumPlane_%1").arg(hs.referencePlaneId);
        } else if (hs.kind == Model::SketchHostKind::SolidFace) {
            const QString fh = snap.topologyReport.lookupHandle(hs.faceRef, ws);
            supportLabel = fh.isEmpty() ? QStringLiteral("Feature_%1.Face").arg(hs.hostFeatureId) : fh;
        }
        const bool isConsumed = ws.partDocument().isSketchUsedByFeature(sk);
        QJsonObject so{
            {QStringLiteral("id"), sk->id()},
            {QStringLiteral("name"), sk->name().isEmpty() ? QStringLiteral("Sketch%1").arg(sk->id()) : sk->name()},
            {QStringLiteral("type"), QStringLiteral("sketch")},
            {QStringLiteral("support"), supportLabel},
            {QStringLiteral("consumed"), isConsumed},
            {QStringLiteral("dof"), sk->degreesOfFreedom()},
            {QStringLiteral("closedProfiles"), static_cast<int>(sk->closedProfiles().size())},
            {QStringLiteral("entityCount"), static_cast<int>(sk->entities().size())},
            {QStringLiteral("hasConflicts"), hasConflicts}
        };
        if (dl >= 2) {
            so[QStringLiteral("constraintCount")] = static_cast<int>(sk->constraints().size());
            so[QStringLiteral("dimensionCount")] = static_cast<int>(sk->dimensions().size());
        }
        dagNodes.append(so);

        if (sk->hostSupportState() != Model::TopoRefState::Valid) {
            snap.structuredDiagnostics.append(QJsonObject{
                {QStringLiteral("severity"), QStringLiteral("WARN")},
                {QStringLiteral("code"), sk->hostSupportState() == Model::TopoRefState::Ambiguous
                    ? QStringLiteral("WARN_AMBIGUOUS_TOPOREF")
                    : QStringLiteral("WARN_MISSING_TOPOREF")},
                {QStringLiteral("sourceId"), QStringLiteral("Sketch_%1").arg(sk->id())},
                {QStringLiteral("message"), sk->errorMessage()}
            });
        }

        if (hasConflicts) {
            QJsonArray cids;
            for (int cid : sk->conflictingConstraintIds()) cids.append(cid);
            snap.structuredDiagnostics.append(QJsonObject{
                {QStringLiteral("severity"), QStringLiteral("ERROR")},
                {QStringLiteral("code"), QStringLiteral("ERR_SOLVESPACE_CONFLICT")},
                {QStringLiteral("sourceId"), QStringLiteral("Sketch_%1").arg(sk->id())},
                {QStringLiteral("conflictingConstraintIds"), cids}
            });
        }
    }

    for (const Model::IFeature* feat : ws.partDocument().features()) {
        if (!feat) continue;
        const auto* def = Model::FeatureRegistry::instance().findByFeature(*feat);
        const QString statusStr = feat->isSuppressed()
            ? QStringLiteral("SUPPRESSED")
            : (ws.partDocument().isFeatureRolledBack(feat->id())
                   ? QStringLiteral("ROLLED_BACK")
                   : (feat->isValid() ? QStringLiteral("OK") : QStringLiteral("ERROR")));
        QJsonObject fo{
            {QStringLiteral("id"), feat->id()},
            {QStringLiteral("name"), feat->name()},
            {QStringLiteral("type"), def ? def->typeId() : feat->typeName()},
            {QStringLiteral("status"), statusStr}
        };
        if (dl >= 1 && def) {
            fo[QStringLiteral("params")] = def->extractParams(*feat).toJson();
        }
        if (const auto* subd = dynamic_cast<const Model::SubDSurfaceFeature*>(feat)) {
            fo[QStringLiteral("quadCount")] = static_cast<int>(subd->cage().faceCount());
            fo[QStringLiteral("isOpenShell")] = subd->isOpenShell();
            fo[QStringLiteral("thickenEnabled")] = subd->thickenEnabled();
            fo[QStringLiteral("thicknessMm")] = subd->thickenOptions().thicknessMm;
            fo[QStringLiteral("keepOutRefCount")] = static_cast<int>(subd->keepOutRefs().size());
            fo[QStringLiteral("hasWheelArch")] = subd->wheelArchParams().has_value();
            if (!subd->diagnosticCode().isEmpty()) fo[QStringLiteral("diagnosticCode")] = subd->diagnosticCode();
        }
        dagNodes.append(fo);

        if (!feat->isSuppressed() && (!feat->isValid() || !feat->errorMessage().isEmpty())) {
            snap.structuredDiagnostics.append(QJsonObject{
                {QStringLiteral("severity"), feat->isValid() ? QStringLiteral("WARN") : QStringLiteral("ERROR")},
                {QStringLiteral("code"), feat->isValid() ? QStringLiteral("WARN_FEATURE_DIAGNOSTIC") : QStringLiteral("ERR_FEATURE_INVALID")},
                {QStringLiteral("sourceId"), QStringLiteral("Feature_%1").arg(feat->id())},
                {QStringLiteral("message"), feat->errorMessage()}
            });
        }
    }

    for (const auto& tm : ws.tubeAssembly().members()) {
        QJsonObject to{
            {QStringLiteral("id"), tm.id},
            {QStringLiteral("handle"), QStringLiteral("T%1").arg(tm.id)},
            {QStringLiteral("type"), tm.kind == TubeCore::TubeMemberKind::BentTube
                ? QStringLiteral("tube.bent_member") : QStringLiteral("tube.cut_weld_member")},
            {QStringLiteral("outerDiameterMm"), tm.outerDiameterMm()},
            {QStringLiteral("wallThicknessMm"), tm.wallThicknessMm()},
            {QStringLiteral("hasNotch"), tm.hasNotch}
        };
        if (tm.kind == TubeCore::TubeMemberKind::BentTube) {
            to[QStringLiteral("valid")] = tm.bentValidation.valid && !tm.bentValidation.hasClampViolation;
            if (!tm.bentValidation.valid || tm.bentValidation.hasClampViolation) {
                snap.structuredDiagnostics.append(QJsonObject{
                    {QStringLiteral("severity"), QStringLiteral("ERROR")},
                    {QStringLiteral("code"), tm.bentValidation.errorCode.isEmpty()
                        ? QStringLiteral("ERR_MIN_CLAMP_VIOLATION") : tm.bentValidation.errorCode},
                    {QStringLiteral("sourceId"), QStringLiteral("T%1").arg(tm.id)},
                    {QStringLiteral("message"), tm.bentValidation.message}
                });
            }
        } else if (tm.isBoxSection()) {
            to[QStringLiteral("sectionProfile")] =
                (tm.cutWeldSpec.sectionProfile == TubeCore::TubeSectionProfile::SquareShs)
                    ? QStringLiteral("SHS") : QStringLiteral("RHS");
            to[QStringLiteral("sectionWidthMm")] = tm.cutWeldSpec.sectionWidthMm;
            to[QStringLiteral("sectionHeightMm")] = tm.cutWeldSpec.sectionHeightMm;
            to[QStringLiteral("rotationDeg")] = tm.cutWeldSpec.rotationDeg;
        }
        dagNodes.append(to);
    }

    for (const auto& sp : ws.sheetMetalAssembly().parts()) {
        QJsonObject smo{
            {QStringLiteral("id"), sp.id},
            {QStringLiteral("handle"), QStringLiteral("SM%1").arg(sp.id)},
            {QStringLiteral("name"), sp.name},
            {QStringLiteral("type"), QStringLiteral("sheet.part")},
            {QStringLiteral("ruleId"), sp.activeRule.id},
            {QStringLiteral("thicknessMm"), sp.activeRule.thicknessMm},
            {QStringLiteral("bendCount"), static_cast<int>(sp.bendTree.size())},
            {QStringLiteral("blankLengthMm"), sp.flatMetrics.developedLengthMm},
            {QStringLiteral("blankWidthMm"), sp.flatMetrics.developedWidthMm}
        };
        dagNodes.append(smo);
        const auto dfm = SheetMetalCore::PressBrakeDfmEngine::analyze(sp);
        for (const auto& v : dfm.violations) {
            snap.structuredDiagnostics.append(QJsonObject{
                {QStringLiteral("severity"), v.severity == SheetMetalCore::DfmSeverity::Error
                    ? QStringLiteral("ERROR") : QStringLiteral("WARN")},
                {QStringLiteral("code"), v.code},
                {QStringLiteral("sourceId"), QStringLiteral("SM%1").arg(sp.id)},
                {QStringLiteral("message"), v.message}
            });
        }
    }

    QJsonArray activeBodiesArr;
    for (const auto& ent : snap.topologyReport.entities) {
        bool isSurfaceShell = false;
        if (!ent.isTubeMember && !ent.isSheetMetal) {
            if (const auto* br = ws.partDocument().bodyRegistry().findBody(ent.objectId)) {
                isSurfaceShell = (br->kind == Model::BodyKind::SurfaceShell);
            }
        }
        QJsonObject bo{
            {QStringLiteral("bodyHandle"), ent.handle},
            {QStringLiteral("name"), ent.name},
            {QStringLiteral("isTubeMember"), ent.isTubeMember},
            {QStringLiteral("isSheetMetal"), ent.isSheetMetal},
            {QStringLiteral("volumeMm3"), std::round(ent.volumeMm3 * 100.0) / 100.0},
            {QStringLiteral("comMm"), vec3Arr(ent.centerOfMassMm.x(), ent.centerOfMassMm.y(), ent.centerOfMassMm.z())}
        };
        if (isSurfaceShell) bo[QStringLiteral("isSurfaceShell")] = true;
        activeBodiesArr.append(bo);
    }

    snap.parametricDag = QJsonObject{
        {QStringLiteral("rollbackIndex"), ws.partDocument().rollbackIndex()},
        {QStringLiteral("stateHash"), ws.computeWorkspaceStateHash()},
        {QStringLiteral("nodes"), dagNodes},
        {QStringLiteral("activeBodies"), activeBodiesArr}
    };
    if (!ws.tubeAssembly().notchJoints().empty()) {
        snap.parametricDag[QStringLiteral("notchJointCount")] = static_cast<int>(ws.tubeAssembly().notchJoints().size());
    }
    if (!ws.tubeAssembly().slotCuts().empty()) {
        snap.parametricDag[QStringLiteral("slotCutCount")] = static_cast<int>(ws.tubeAssembly().slotCuts().size());
    }

    // === Tier 3: BRepNet Winged Topology Graph & 1D Tube Centerline Graph ===
    snap.brepWingedGraph = snap.topologyReport.toJson(dl);
    snap.centerlineGraph = TubeCenterlineGraphExporter::exportGraph(ws);

    // === Tier 4: Visual Sensors ===
    QJsonObject visObj{
        {QStringLiteral("sensorBackend"), QStringLiteral("CpuOrthoIdShader")}
    };
    const QString orthoOutPath = opts.orthoQuadSheetPngPath.trimmed();
    if (!orthoOutPath.isEmpty() || opts.includeOrthoQuadPngBase64) {
        OrthoRenderOptions oopts;
        oopts.hasRoiBox = opts.hasRoiBox;
        oopts.roiMinMm = opts.roiMinMm;
        oopts.roiMaxMm = opts.roiMaxMm;
        oopts.focusHandles = opts.focusHandles;
        oopts.roiPaddingRatio = opts.roiPaddingRatio;
        oopts.maxLabelsPerTile = std::max(4, opts.maxLabelsPerTile);
        const auto orthoRep = CpuOrthoIdShader::renderQuadSheet(
            ws, orthoOutPath, oopts, &snap.topologyReport);
        if (orthoRep.success) {
            if (!orthoRep.outputPath.isEmpty()) {
                visObj[QStringLiteral("orthoQuadSheetPng")] = orthoRep.outputPath;
            }
            if (opts.includeOrthoQuadPngBase64 && !orthoRep.pngBytes.isEmpty()) {
                visObj[QStringLiteral("orthoQuadSheetPngBase64")] =
                    QString::fromLatin1(orthoRep.pngBytes.toBase64());
                visObj[QStringLiteral("orthoWidthPx")] = orthoRep.width;
                visObj[QStringLiteral("orthoHeightPx")] = orthoRep.height;
            }
            visObj[QStringLiteral("placedLabelCount")] = static_cast<int>(orthoRep.placedLabels.size());
            visObj[QStringLiteral("roiActive")] = orthoRep.roiActive;
            if (orthoRep.roiActive) {
                visObj[QStringLiteral("effectiveRoiBoxMm")] = QJsonObject{
                    {QStringLiteral("min"), vec3Arr(orthoRep.effectiveRoiMinMm.x(), orthoRep.effectiveRoiMinMm.y(), orthoRep.effectiveRoiMinMm.z())},
                    {QStringLiteral("max"), vec3Arr(orthoRep.effectiveRoiMaxMm.x(), orthoRep.effectiveRoiMaxMm.y(), orthoRep.effectiveRoiMaxMm.z())}
                };
            }
            QJsonArray somHandles;
            QStringList seen;
            for (const auto& lbl : orthoRep.placedLabels) {
                if (!seen.contains(lbl.handle)) {
                    seen.append(lbl.handle);
                    somHandles.append(lbl.handle);
                }
            }
            visObj[QStringLiteral("placedSomHandles")] = somHandles;
        }
    }
    const QString hlrOutPath = opts.hlrHiddenLineSvgPath.trimmed();
    if (!hlrOutPath.isEmpty() || opts.includeHlrSvg) {
        const auto hlrRep = HlrSvgExporter::exportQuadSheetSvg(ws, hlrOutPath);
        if (hlrRep.success) {
            if (!hlrRep.outputPath.isEmpty()) {
                visObj[QStringLiteral("hlrHiddenLineSvg")] = hlrRep.outputPath;
            }
            if (opts.includeHlrSvg && !hlrRep.svgContent.isEmpty()) {
                visObj[QStringLiteral("hlrHiddenLineSvgContent")] = hlrRep.svgContent;
            }
            visObj[QStringLiteral("visibleSegmentCount")] = hlrRep.visibleSegmentCount;
            visObj[QStringLiteral("hiddenSegmentCount")] = hlrRep.hiddenSegmentCount;
        }
    }
    if (!opts.stlClearanceOverlayPngPath.trimmed().isEmpty()) {
        visObj[QStringLiteral("stlClearanceOverlayPng")] = opts.stlClearanceOverlayPngPath;
    }
    snap.visualSensors = std::move(visObj);
    return snap;
}

} // namespace TubeCAD::Workspace
