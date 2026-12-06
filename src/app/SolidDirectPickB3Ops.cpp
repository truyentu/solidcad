// src/app/SolidDirectPickB3Ops.cpp
#include "SolidDirectPickB3Ops.h"

#include "FusionShellController.h"
#include "SolidRaycastHelper.h"
#include "SolidToolController.h"
#include "StageB3SolidToolsRegistration.h"
#include "TubeFrameController.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/SolidFeaturePreviewOverlay.h"
#include "viewer/VTKViewerWidget.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/FeaturePatternOps.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <solid/CombineBodiesTool.h>
#include <solid/Mirror3DTool.h>
#include <solid/MoveCopyBodyTool.h>
#include <solid/SolidModifyTools.h>
#include <solid/SolidPatternTransformTools.h>
#include <tube/TubeToolSession.h>

#include <algorithm>
#include <cmath>
#include <limits>
#endif

namespace TubeCAD::AppShell {

namespace {

double pointToRayDistMm(const Eigen::Vector3d& pt, const Eigen::Vector3d& rayO, const Eigen::Vector3d& unitD)
{
    const Eigen::Vector3d v = pt - rayO;
    const double t = v.dot(unitD);
    if (t <= 0.0) return std::numeric_limits<double>::infinity();
    return (v - t * unitD).norm();
}

} // namespace

bool tryHandleStageB3RayPick(const DirectPickB3Context& ctx,
                             const Eigen::Vector3d& rayO,
                             const Eigen::Vector3d& unitD,
                             QString& outStatusMessage)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* active = ctx.solidController ? ctx.solidController->activeInteractiveTool() : nullptr;
    if (!active || !ctx.partDocument) return false;
    auto* card = ctx.fusionShell ? ctx.fusionShell->floatingCommandCard() : nullptr;

    // 1. CombineBodiesTool: depth-sorted B-Rep + Roll Cage Tube picking
    if (auto* comb = dynamic_cast<TubeCAD::App::CombineBodiesTool*>(active)) {
        const int activeSlot = card ? card->activePickSlot() : comb->activeSlot();
        comb->setActiveSlot(activeSlot);

        double bestT = std::numeric_limits<double>::infinity();
        int bestSolidFeatId = -1;
        int bestTubeId = -1;
        TopoDS_Shape bestTubeShape;
        QString bestTubeName;

        for (const auto& body : ctx.partDocument->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull()) continue;
            double hitT = 0.0; Eigen::Vector3d hp, hn;
            if (raycastSolidBody(body.shape, rayO, unitD, hitT, hp, hn) && hitT < bestT) {
                bestT = hitT; bestSolidFeatId = body.sourceFeatureId; bestTubeId = -1; bestTubeShape.Nullify();
            }
        }
        if (ctx.tubeController && ctx.tubeController->session()) {
            const auto hidden = ctx.tubeController->hiddenMemberIds();
            for (const auto& m : ctx.tubeController->session()->assembly.members()) {
                if (std::find(hidden.begin(), hidden.end(), m.id) != hidden.end()) continue;
                if (m.activeShape().IsNull()) continue;
                double hitT = 0.0; Eigen::Vector3d hp, hn;
                if (raycastSolidBody(m.activeShape(), rayO, unitD, hitT, hp, hn) && hitT < bestT) {
                    bestT = hitT; bestSolidFeatId = -1; bestTubeId = m.id;
                    bestTubeShape = m.activeShape(); bestTubeName = m.name();
                }
            }
        }

        if (bestTubeId > 0 && !bestTubeShape.IsNull()) {
            if (activeSlot == 0 && comb->mainFeatureId() <= 0) {
                outStatusMessage = QStringLiteral("Pick a B-Rep solid as Main Body first; Roll Cage Tubes can be picked as Tool Bodies.");
                return true;
            }
            comb->toggleExternalTubeTool(bestTubeId, bestTubeShape, bestTubeName);
            outStatusMessage = QStringLiteral("Combine Bodies: toggled Tube '%1' (%2 tool(s) active)")
                .arg(bestTubeName).arg(comb->totalToolCount());
        } else if (bestSolidFeatId > 0) {
            if (activeSlot == 0 || comb->mainFeatureId() <= 0) {
                comb->setMainFeatureId(bestSolidFeatId);
                const auto* f = ctx.partDocument->feature(bestSolidFeatId);
                outStatusMessage = QStringLiteral("Combine Main Body set to '%1' — now click Tool Body or Tube")
                    .arg(f ? f->name() : QStringLiteral("Body"));
            } else {
                comb->toggleToolFeatureId(bestSolidFeatId);
                const auto* f = ctx.partDocument->feature(bestSolidFeatId);
                outStatusMessage = QStringLiteral("Combine Tool toggled: '%1' (%2 tool(s) active)")
                    .arg(f ? f->name() : QStringLiteral("Body")).arg(comb->totalToolCount());
            }
        } else {
            return true;
        }
        if (card) {
            syncStageB3CardChips(active, card);
            card->setValidationSummary(comb->validate());
            card->setLiveMetric(QStringLiteral("status"), comb->liveMetricText(), comb->liveMetricSeverity());
        }
        return true;
    }

    // 2. Pattern3DTool: Skip dot click, Cylinder/Circle/Edge true axis pick, or Target/Seed pick
    if (auto* pat = dynamic_cast<TubeCAD::App::Pattern3DTool*>(active)) {
        const int activeSlot = card ? card->activePickSlot() : pat->activeSlot();

        // Check clickable 3D skip dots first when on Skip slot or close to any marker
        const auto markers = pat->previewInstanceMarkers();
        int bestSkipIdx = -1;
        double bestSkipDist = (activeSlot == 2) ? 14.0 : 6.0;
        for (const auto& mk : markers) {
            const double d = pointToRayDistMm(mk.centerWorld, rayO, unitD);
            if (d < bestSkipDist) { bestSkipDist = d; bestSkipIdx = mk.flatIndex; }
        }
        if (bestSkipIdx > 0) {
            pat->toggleSkippedInstance(bestSkipIdx);
            if (card) {
                syncStageB3CardChips(active, card);
                card->setValidationSummary(pat->validate());
                card->setLiveMetric(QStringLiteral("status"), pat->liveMetricText(), pat->liveMetricSeverity());
            }
            outStatusMessage = QStringLiteral("Pattern 3D: toggled Skip on instance #%1").arg(bestSkipIdx);
            return true;
        }

        // Raycast Cylinder / Circle / Linear Edge for exact axisOrigin & axisDir
        BRepFaceRayHit bestFace;
        BRepEdgeOrVertexRayHit bestEdge;
        for (const auto& body : ctx.partDocument->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull()) continue;
            const auto* srcF = ctx.partDocument->feature(body.sourceFeatureId);
            BRepFaceRayHit fh;
            if (raycastSolidBodyDetailed(body.shape, rayO, unitD, body.bodyId, body.sourceFeatureId, 0,
                                         srcF ? srcF->shapeHistory() : nullptr, fh) && fh.rayT < bestFace.rayT) {
                bestFace = fh;
            }
            BRepEdgeOrVertexRayHit eh;
            if (raycastSolidEdgeOrVertex(body.shape, rayO, unitD, 6.0, 1e9, body.bodyId, body.sourceFeatureId, 0,
                                         srcF ? srcF->shapeHistory() : nullptr, false, true, true, eh) &&
                eh.hit && eh.perpDistMm < bestEdge.perpDistMm) {
                bestEdge = eh;
            }
        }

        if (activeSlot == 1 && bestFace.hit && bestFace.featureOrMemberId > 0) {
            if (pat->scope() == TubeCAD::Model::PatternScope::Features) {
                pat->toggleSeedFeatureId(bestFace.featureOrMemberId);
                outStatusMessage = QStringLiteral("Pattern 3D: toggled seed feature #%1").arg(bestFace.featureOrMemberId);
            } else {
                pat->onPropertyChanged(QStringLiteral("targetFeatureId"), bestFace.featureOrMemberId);
                outStatusMessage = QStringLiteral("Pattern 3D: target body set to feature #%1").arg(bestFace.featureOrMemberId);
            }
        } else if (bestFace.hit && (bestFace.surfaceType == GeomAbs_Cylinder || bestFace.surfaceType == GeomAbs_Cone)) {
            const QString lbl = QStringLiteral("Cyl Ø%1 @ (%2,%3,%4)")
                .arg(2.0 * bestFace.radiusMm, 0, 'f', 1)
                .arg(bestFace.axisOriginWorld.x(), 0, 'f', 1)
                .arg(bestFace.axisOriginWorld.y(), 0, 'f', 1)
                .arg(bestFace.axisOriginWorld.z(), 0, 'f', 1);
            pat->setPickedAxis3D(
                {bestFace.axisOriginWorld.x(), bestFace.axisOriginWorld.y(), bestFace.axisOriginWorld.z()},
                {bestFace.axisDirWorld.x(), bestFace.axisDirWorld.y(), bestFace.axisDirWorld.z()},
                lbl, bestFace.faceRef);
            outStatusMessage = QStringLiteral("Pattern 3D axis set from %1").arg(lbl);
        } else if (bestEdge.hit && bestEdge.rayT <= bestFace.rayT + 1.0) {
            const QString lbl = (bestEdge.kind == BRepEdgeOrVertexRayHit::Kind::CircularEdgeCenter)
                ? QStringLiteral("Circle Axis Ø%1").arg(2.0 * bestEdge.radiusMm, 0, 'f', 1)
                : QStringLiteral("Linear Edge Axis");
            pat->setPickedAxis3D(
                {bestEdge.pointWorld.x(), bestEdge.pointWorld.y(), bestEdge.pointWorld.z()},
                {bestEdge.dirWorld.x(), bestEdge.dirWorld.y(), bestEdge.dirWorld.z()},
                lbl, bestEdge.topoRef);
            outStatusMessage = QStringLiteral("Pattern 3D axis set from %1").arg(lbl);
        } else if (bestFace.hit && bestFace.surfaceType == GeomAbs_Plane) {
            pat->setPickedAxis3D(
                {bestFace.hitPointWorld.x(), bestFace.hitPointWorld.y(), bestFace.hitPointWorld.z()},
                {bestFace.normalOutwardWorld.x(), bestFace.normalOutwardWorld.y(), bestFace.normalOutwardWorld.z()},
                QStringLiteral("Face Normal"));
            outStatusMessage = QStringLiteral("Pattern 3D direction set from planar face normal");
        } else {
            return true;
        }
        if (card) {
            syncStageB3CardChips(active, card);
            card->setValidationSummary(pat->validate());
            card->setLiveMetric(QStringLiteral("status"), pat->liveMetricText(), pat->liveMetricSeverity());
        }
        return true;
    }

    // 3. Mirror3DTool: pick ReferencePlane or Planar Face (slot 0), or Body/Feature (slot 1)
    if (auto* mir = dynamic_cast<TubeCAD::App::Mirror3DTool*>(active)) {
        const int activeSlot = card ? card->activePickSlot() : mir->activeSlot();
        if (activeSlot == 0 && ctx.refPlaneVis && ctx.vtkWidget && ctx.lastHoverQtPos.x() >= 0) {
            const double dpr = std::max(0.5, ctx.vtkWidget->devicePixelRatioF());
            const int vx = static_cast<int>(std::lround(ctx.lastHoverQtPos.x() * dpr));
            const int vy = static_cast<int>(std::lround((ctx.vtkWidget->height() - 1.0 - ctx.lastHoverQtPos.y()) * dpr));
            const auto plHit = ctx.refPlaneVis->pickPlaneAtScreenPos(vx, vy, dpr);
            if (plHit.planeId != 0) {
                if (const auto* rp = ctx.partDocument->referencePlane(plHit.planeId)) {
                    mir->setMirrorPlane(rp->plane, rp->name);
                    outStatusMessage = QStringLiteral("Mirror 3D plane set to '%1'").arg(rp->name);
                    if (card) {
                        syncStageB3CardChips(active, card);
                        card->setValidationSummary(mir->validate());
                        card->setLiveMetric(QStringLiteral("status"), mir->liveMetricText(), mir->liveMetricSeverity());
                    }
                    return true;
                }
            }
        }
        BRepFaceRayHit bestFace;
        for (const auto& body : ctx.partDocument->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull()) continue;
            const auto* srcF = ctx.partDocument->feature(body.sourceFeatureId);
            BRepFaceRayHit fh;
            if (raycastSolidBodyDetailed(body.shape, rayO, unitD, body.bodyId, body.sourceFeatureId, 0,
                                         srcF ? srcF->shapeHistory() : nullptr, fh) && fh.rayT < bestFace.rayT) {
                bestFace = fh;
            }
        }
        if (bestFace.hit) {
            if (activeSlot == 1) {
                if (mir->scope() == TubeCAD::Model::PatternScope::Features) {
                    mir->toggleSeedFeatureId(bestFace.featureOrMemberId);
                    outStatusMessage = QStringLiteral("Mirror 3D: toggled seed feature #%1").arg(bestFace.featureOrMemberId);
                } else {
                    mir->onPropertyChanged(QStringLiteral("targetFeatureId"), bestFace.featureOrMemberId);
                    outStatusMessage = QStringLiteral("Mirror 3D: target body set");
                }
            } else if (bestFace.surfaceType == GeomAbs_Plane) {
                mir->setMirrorPlane(
                    TubeCAD::Geometry::Plane(
                        {bestFace.hitPointWorld.x(), bestFace.hitPointWorld.y(), bestFace.hitPointWorld.z()},
                        {bestFace.normalOutwardWorld.x(), bestFace.normalOutwardWorld.y(), bestFace.normalOutwardWorld.z()}),
                    QStringLiteral("Planar Face #%1").arg(bestFace.faceIndex + 1),
                    bestFace.faceRef);
                outStatusMessage = QStringLiteral("Mirror 3D plane set from Planar Face #%1").arg(bestFace.faceIndex + 1);
            }
            if (card) {
                syncStageB3CardChips(active, card);
                card->setValidationSummary(mir->validate());
                card->setLiveMetric(QStringLiteral("status"), mir->liveMetricText(), mir->liveMetricSeverity());
            }
        }
        return true;
    }

    // 4. TransformBodyTool: Pick Target Body (slot 0), From/To Point (mode 1), or Source/Target Face Mate (mode 2)
    if (auto* xf = dynamic_cast<TubeCAD::App::TransformBodyTool*>(active)) {
        const int activeSlot = card ? card->activePickSlot() : xf->activeSlot();
        BRepFaceRayHit bestFace;
        BRepEdgeOrVertexRayHit bestPt;
        for (const auto& body : ctx.partDocument->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull()) continue;
            const auto* srcF = ctx.partDocument->feature(body.sourceFeatureId);
            BRepFaceRayHit fh;
            if (raycastSolidBodyDetailed(body.shape, rayO, unitD, body.bodyId, body.sourceFeatureId, 0,
                                         srcF ? srcF->shapeHistory() : nullptr, fh) && fh.rayT < bestFace.rayT) {
                bestFace = fh;
            }
            if (xf->mode() == 1 && activeSlot >= 1) {
                BRepEdgeOrVertexRayHit vh;
                if (raycastSolidEdgeOrVertex(body.shape, rayO, unitD, 6.0, 8.0, body.bodyId, body.sourceFeatureId, 0,
                                             srcF ? srcF->shapeHistory() : nullptr, true, true, false, vh) &&
                    vh.hit && vh.perpDistMm < bestPt.perpDistMm) {
                    bestPt = vh;
                }
            }
        }

        if (activeSlot == 0 && bestFace.hit && bestFace.featureOrMemberId > 0) {
            xf->onPropertyChanged(QStringLiteral("targetFeatureId"), bestFace.featureOrMemberId);
            outStatusMessage = QStringLiteral("Move / Copy Body: target body selected");
        } else if (xf->mode() == 1 && activeSlot >= 1) {
            Eigen::Vector3d pt; QString lbl; bool got = false;
            if (bestPt.hit) {
                pt = bestPt.pointWorld;
                lbl = (bestPt.kind == BRepEdgeOrVertexRayHit::Kind::CircularEdgeCenter)
                    ? QStringLiteral("Arc Center") : QStringLiteral("Vertex");
                got = true;
            } else if (bestFace.hit) {
                pt = bestFace.hitPointWorld; lbl = QStringLiteral("Face Point"); got = true;
            }
            if (got) {
                const TubeCAD::Geometry::Point3 gPt(pt.x(), pt.y(), pt.z());
                if (activeSlot == 1) { xf->setFromPoint(gPt, lbl); if (card) card->setActivePickSlot(2); }
                else { xf->setToPoint(gPt, lbl); }
                outStatusMessage = QStringLiteral("Move / Copy Point-to-Point: set %1 (%2)").arg(activeSlot == 1 ? QStringLiteral("From") : QStringLiteral("To"), lbl);
            }
        } else if (xf->mode() == 2 && activeSlot >= 1 && bestFace.hit && bestFace.surfaceType == GeomAbs_Plane) {
            const TubeCAD::Geometry::Plane pl(
                {bestFace.hitPointWorld.x(), bestFace.hitPointWorld.y(), bestFace.hitPointWorld.z()},
                {bestFace.normalOutwardWorld.x(), bestFace.normalOutwardWorld.y(), bestFace.normalOutwardWorld.z()});
            const QString lbl = QStringLiteral("Face #%1").arg(bestFace.faceIndex + 1);
            if (activeSlot == 1) { xf->setFromFacePlane(pl, lbl); if (card) card->setActivePickSlot(2); }
            else { xf->setToFacePlane(pl, lbl); }
            outStatusMessage = QStringLiteral("Move / Copy Face Mate: set %1 (%2)").arg(activeSlot == 1 ? QStringLiteral("Source") : QStringLiteral("Target"), lbl);
        } else if (bestFace.hit && bestFace.featureOrMemberId > 0) {
            xf->onPropertyChanged(QStringLiteral("targetFeatureId"), bestFace.featureOrMemberId);
            outStatusMessage = QStringLiteral("Move / Copy Body: target body selected");
        }
        if (card) {
            syncStageB3CardChips(active, card);
            card->setValidationSummary(xf->validate());
            card->setLiveMetric(QStringLiteral("status"), xf->liveMetricText(), xf->liveMetricSeverity());
        }
        return true;
    }
#else
    Q_UNUSED(ctx); Q_UNUSED(rayO); Q_UNUSED(unitD); Q_UNUSED(outStatusMessage);
#endif
    return false;
}

bool tryHandleStageB3BodySelected(const DirectPickB3Context& ctx,
                                  int featureId,
                                  QString& outStatusMessage)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* active = ctx.solidController ? ctx.solidController->activeInteractiveTool() : nullptr;
    auto* card = ctx.fusionShell ? ctx.fusionShell->floatingCommandCard() : nullptr;
    if (!active || !ctx.partDocument || featureId <= 0) return false;

    if (auto* comb = dynamic_cast<TubeCAD::App::CombineBodiesTool*>(active)) {
        const int activeSlot = card ? card->activePickSlot() : comb->activeSlot();
        if (activeSlot == 0 || comb->mainFeatureId() <= 0) {
            comb->setMainFeatureId(featureId);
            outStatusMessage = QStringLiteral("Combine Main Body selected");
        } else {
            comb->toggleToolFeatureId(featureId);
            outStatusMessage = QStringLiteral("Combine Tool Body toggled (%1 active)").arg(comb->totalToolCount());
        }
        if (card) {
            syncStageB3CardChips(active, card);
            card->setValidationSummary(comb->validate());
            card->setLiveMetric(QStringLiteral("status"), comb->liveMetricText(), comb->liveMetricSeverity());
        }
        return true;
    }
    if (auto* pat = dynamic_cast<TubeCAD::App::Pattern3DTool*>(active);
        pat && pat->scope() == TubeCAD::Model::PatternScope::Features) {
        pat->toggleSeedFeatureId(featureId);
        if (card) {
            syncStageB3CardChips(active, card);
            card->setValidationSummary(pat->validate());
            card->setLiveMetric(QStringLiteral("status"), pat->liveMetricText(), pat->liveMetricSeverity());
        }
        outStatusMessage = QStringLiteral("Pattern 3D: toggled seed feature");
        return true;
    }
    if (auto* mir = dynamic_cast<TubeCAD::App::Mirror3DTool*>(active);
        mir && mir->scope() == TubeCAD::Model::PatternScope::Features) {
        mir->toggleSeedFeatureId(featureId);
        if (card) {
            syncStageB3CardChips(active, card);
            card->setValidationSummary(mir->validate());
            card->setLiveMetric(QStringLiteral("status"), mir->liveMetricText(), mir->liveMetricSeverity());
        }
        outStatusMessage = QStringLiteral("Mirror 3D: toggled seed feature");
        return true;
    }
#else
    Q_UNUSED(ctx); Q_UNUSED(featureId); Q_UNUSED(outStatusMessage);
#endif
    return false;
}

bool tryHandleStageB3TubeSelected(const DirectPickB3Context& ctx,
                                  int memberId,
                                  QString& outStatusMessage)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* active = ctx.solidController ? ctx.solidController->activeInteractiveTool() : nullptr;
    auto* comb = dynamic_cast<TubeCAD::App::CombineBodiesTool*>(active);
    if (!comb || !ctx.tubeController || !ctx.tubeController->session() || memberId <= 0) return false;
    const auto* m = ctx.tubeController->session()->assembly.member(memberId);
    if (!m || m->activeShape().IsNull()) return false;
    comb->toggleExternalTubeTool(m->id, m->activeShape(), m->name());
    if (auto* card = ctx.fusionShell ? ctx.fusionShell->floatingCommandCard() : nullptr) {
        syncStageB3CardChips(active, card);
        card->setValidationSummary(comb->validate());
        card->setLiveMetric(QStringLiteral("status"), comb->liveMetricText(), comb->liveMetricSeverity());
    }
    outStatusMessage = QStringLiteral("Combine Tool toggled: Tube '%1'").arg(m->name());
    return true;
#else
    Q_UNUSED(ctx); Q_UNUSED(memberId); Q_UNUSED(outStatusMessage);
    return false;
#endif
}

void syncStageB3ExtendedVisuals(const DirectPickB3Context& ctx)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* active = ctx.solidController ? ctx.solidController->activeInteractiveTool() : nullptr;
    auto* overlay = ctx.solidController ? ctx.solidController->featurePreviewOverlay() : nullptr;
    if (const auto* mir = dynamic_cast<const TubeCAD::App::Mirror3DTool*>(active); mir && ctx.refPlaneVis) {
        ctx.refPlaneVis->setDraftPlanePreview(mir->resolvedMirrorPlane(), QStringLiteral("Mirror Plane"));
    }
    if (overlay) {
        if (const auto* pat = dynamic_cast<const TubeCAD::App::Pattern3DTool*>(active)) {
            std::vector<std::pair<Eigen::Vector3d, bool>> dots;
            for (const auto& mk : pat->previewInstanceMarkers()) {
                dots.emplace_back(mk.centerWorld, mk.skipped);
            }
            overlay->setInstanceMarkers(dots);
        } else {
            overlay->clearInstanceMarkers();
        }
        if (const auto* sh = dynamic_cast<const TubeCAD::App::ShellTool*>(active)) {
            overlay->setRemovedFacesHighlight(sh->buildRemovedFacesCompound());
        } else {
            overlay->setRemovedFacesHighlight(TopoDS_Shape());
        }
    }
#else
    Q_UNUSED(ctx);
#endif
}

void clearStageB3ExtendedVisuals(const DirectPickB3Context& ctx)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (auto* overlay = ctx.solidController ? ctx.solidController->featurePreviewOverlay() : nullptr) {
        overlay->clearInstanceMarkers();
        overlay->setRemovedFacesHighlight(TopoDS_Shape());
    }
#else
    Q_UNUSED(ctx);
#endif
}

} // namespace TubeCAD::AppShell
