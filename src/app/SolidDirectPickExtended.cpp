/**
 * @file SolidDirectPickExtended.cpp
 * @brief Selective 3D edge hover/picking (Fillet/Chamfer), Revolve SketchLine picking, and Sweep/Loft/SplitBody viewport picking
 */

#include "SolidDirectPickCoordinator.h"
#include "SolidDirectPickB3Ops.h"
#include "StageB3SolidToolsRegistration.h"
#include "TubeFrameController.h"

#include "FusionShellController.h"
#include "SolidRaycastHelper.h"
#include "SolidToolController.h"
#include "viewer/DocumentSketchesOverlay.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/SolidFeaturePreviewOverlay.h"
#include "viewer/Surface3DCurveOverlay.h"
#include "viewer/VTKViewerWidget.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <BRepAdaptor_Curve.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>
#include <vtkRenderer.h>

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>

#include <solid/FilletChamferTool.h>
#include <solid/RevolveTool.h>
#include <solid/SolidModifyTools.h>
#include <solid/SweepLoftTools.h>

#include <QApplication>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {

bool worldToQtScreen(VTKViewerWidget* vtk, const Eigen::Vector3d& w, QPointF& outPt)
{
    vtkRenderer* ren = vtk ? vtk->getRenderer() : nullptr;
    if (!ren || vtk->height() <= 0 || !w.allFinite()) return false;
    const double dpr = std::max(0.5, vtk->devicePixelRatioF());
    ren->SetWorldPoint(w.x(), w.y(), w.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0, 0, 0};
    ren->GetDisplayPoint(dp);
    if (!std::isfinite(dp[0]) || !std::isfinite(dp[1])) return false;
    outPt = QPointF(dp[0] / dpr, static_cast<double>(vtk->height()) - dp[1] / dpr);
    return true;
}

double pointToSegmentDistPx(const QPointF& p, const QPointF& a, const QPointF& b)
{
    const QPointF ab = b - a;
    const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
    if (len2 <= 1e-6) return std::hypot(p.x() - a.x(), p.y() - a.y());
    const double t = std::clamp(((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / len2, 0.0, 1.0);
    const QPointF proj = a + ab * t;
    return std::hypot(p.x() - proj.x(), p.y() - proj.y());
}

double screenPixelsToWorldRadiusMm(VTKViewerWidget* vtk, const Eigen::Vector3d& refWorld, double radiusPx)
{
    QPointF centerPx, offsetPx;
    if (!worldToQtScreen(vtk, refWorld, centerPx)) return 6.0;
    vtkRenderer* ren = vtk->getRenderer();
    const double dpr = std::max(0.5, vtk->devicePixelRatioF());
    const double vx = centerPx.x() * dpr;
    const double vy = (vtk->height() - centerPx.y()) * dpr;
    ren->SetWorldPoint(refWorld.x(), refWorld.y(), refWorld.z(), 1.0);
    ren->WorldToDisplay();
    double dp[3] = {0, 0, 0};
    ren->GetDisplayPoint(dp);
    ren->SetDisplayPoint(vx + radiusPx * dpr, vy, dp[2]);
    ren->DisplayToWorld();
    double wp[4] = {0, 0, 0, 1};
    ren->GetWorldPoint(wp);
    if (std::abs(wp[3]) <= 1e-9) return 6.0;
    const Eigen::Vector3d shifted(wp[0] / wp[3], wp[1] / wp[3], wp[2] / wp[3]);
    return std::clamp((shifted - refWorld).norm(), 0.8, 16.0);
}

bool pointInPoly2DLocal(const std::vector<Eigen::Vector2d>& poly, double sx, double sy)
{
    if (poly.size() < 3) return false;
    bool inside = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const double x1 = poly[i].x(), y1 = poly[i].y();
        const double x2 = poly[j].x(), y2 = poly[j].y();
        if (((y1 > sy) != (y2 > sy)) && (sx < (x2 - x1) * (sy - y1) / ((y2 - y1) + 1e-12) + x1)) {
            inside = !inside;
        }
    }
    return inside;
}

bool pickVisibleSolidEdge(VTKViewerWidget* vtk,
                          TubeCAD::Model::PartDocument* doc,
                          const Eigen::Vector3d& rayO,
                          const Eigen::Vector3d& unitD,
                          double maxScreenPx,
                          TubeCAD::Model::PickedEdgeHit& outHit,
                          int& outFeatureId)
{
    outHit = {};
    outFeatureId = -1;
    if (!doc) return false;

    double bestScore = std::numeric_limits<double>::infinity();
    for (const auto& body : doc->bodyRegistry().activeBodies()) {
        if (body.shape.IsNull()) continue;
        Bnd_Box box;
        BRepBndLib::Add(body.shape, box);
        if (box.IsVoid()) continue;
        double x0, y0, z0, x1, y1, z1;
        box.Get(x0, y0, z0, x1, y1, z1);
        const Eigen::Vector3d center(0.5 * (x0 + x1), 0.5 * (y0 + y1), 0.5 * (z0 + z1));
        const double tolMm = vtk ? screenPixelsToWorldRadiusMm(vtk, center, maxScreenPx) : 6.0;

        double faceHitT = std::numeric_limits<double>::infinity();
        Eigen::Vector3d hp, hn;
        TubeCAD::AppShell::raycastSolidBody(body.shape, rayO, unitD, faceHitT, hp, hn);

        const auto cand = TubeCAD::Model::SolidEdgeSelector::pickClosestEdgeAlongRay(body.shape, rayO, unitD, tolMm);
        if (!cand.valid || cand.edge.IsNull()) continue;
        // Occlusion guard: reject back-facing hidden edges far behind front solid surface
        if (std::isfinite(faceHitT) && cand.rayParamT > faceHitT + std::max(2.5, tolMm * 1.4)) continue;

        const double score = cand.rayDistanceMm + 0.002 * std::max(0.0, cand.rayParamT);
        if (score < bestScore) {
            bestScore = score;
            outHit = cand;
            outFeatureId = body.sourceFeatureId;
        }
    }
    return outHit.valid && !outHit.edge.IsNull();
}

int pickSketchLineInViewport(VTKViewerWidget* vtk,
                             const TubeCAD::Model::Sketch& sk,
                             const Eigen::Vector3d& rayO,
                             const Eigen::Vector3d& unitD,
                             const QPoint& mouseQtPos)
{
    int bestLineId = -1;
    double bestPx = 14.0;
    const auto& pl = sk.plane();

    if (vtk && mouseQtPos.x() >= 0 && mouseQtPos.y() >= 0) {
        const QPointF mp(mouseQtPos);
        for (const auto* ln : sk.lines()) {
            if (!ln || !ln->startPoint() || !ln->endPoint()) continue;
            const auto w0 = pl.toWorld3D(ln->startPoint()->x(), ln->startPoint()->y());
            const auto w1 = pl.toWorld3D(ln->endPoint()->x(), ln->endPoint()->y());
            QPointF s0, s1;
            if (!worldToQtScreen(vtk, {w0.x(), w0.y(), w0.z()}, s0) ||
                !worldToQtScreen(vtk, {w1.x(), w1.y(), w1.z()}, s1)) continue;
            const double dPx = pointToSegmentDistPx(mp, s0, s1);
            if (dPx <= bestPx) {
                bestPx = dPx;
                bestLineId = ln->id();
            }
        }
        if (bestLineId >= 0) return bestLineId;
    }

    // Ray-to-sketch-plane 2D fallback
    const Eigen::Vector3d pn(pl.normal().x(), pl.normal().y(), pl.normal().z());
    const Eigen::Vector3d po(pl.origin().x(), pl.origin().y(), pl.origin().z());
    const double denom = unitD.dot(pn);
    if (std::abs(denom) <= 1e-6) return -1;
    const double t = (po - rayO).dot(pn) / denom;
    if (t <= 0.0) return -1;
    const Eigen::Vector3d wp = rayO + unitD * t;
    const double tolMm = vtk ? screenPixelsToWorldRadiusMm(vtk, wp, 12.0) : 4.0;
    const auto [u, v] = pl.toLocal2D(TubeCAD::Geometry::Point3(wp.x(), wp.y(), wp.z()));
    const Eigen::Vector2d q(u, v);

    double bestMm = tolMm;
    for (const auto* ln : sk.lines()) {
        if (!ln || !ln->startPoint() || !ln->endPoint()) continue;
        const Eigen::Vector2d a(ln->startPoint()->x(), ln->startPoint()->y());
        const Eigen::Vector2d b(ln->endPoint()->x(), ln->endPoint()->y());
        const Eigen::Vector2d ab = b - a;
        const double len2 = ab.squaredNorm();
        const double s = (len2 > 1e-9) ? std::clamp((q - a).dot(ab) / len2, 0.0, 1.0) : 0.0;
        const double d = (q - (a + ab * s)).norm();
        if (d <= bestMm) {
            bestMm = d;
            bestLineId = ln->id();
        }
    }
    return bestLineId;
}

} // namespace
#endif

void SolidDirectPickCoordinator::clearExtendedToolVisuals()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_refPlaneVis) m_refPlaneVis->clearDraftPlanePreview();
    if (m_docSketchesOverlay) m_docSketchesOverlay->setHoveredSketch(-1);
    if (m_surfaceCurveOverlay) m_surfaceCurveOverlay->setHighlightedCurve(-1);
    if (m_solidController && m_solidController->featurePreviewOverlay()) {
        m_solidController->featurePreviewOverlay()->clearEdgeHighlights();
    }
    TubeCAD::AppShell::clearStageB3ExtendedVisuals(
        {m_partDocument.data(), m_solidController.data(), m_fusionShell.data(), m_tubeController.data(), m_refPlaneVis.data(), m_vtkWidget.data(), m_lastHoverQtPos});
#endif
}

void SolidDirectPickCoordinator::syncExtendedToolVisuals()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_solidController) return;
    auto* active = m_solidController->activeInteractiveTool();
    auto* overlay = m_solidController->featurePreviewOverlay();

    // 1. Live Split Plane translucent quad + normal arrow for SplitBodyTool
    if (auto* split = dynamic_cast<const TubeCAD::App::SplitBodyTool*>(active); split && m_refPlaneVis) {
        TubeCAD::Geometry::Plane splitPl;
        if (split->currentSplitPlane(splitPl)) {
            m_refPlaneVis->setDraftPlanePreview(splitPl, QStringLiteral("Split Plane"));
        } else {
            m_refPlaneVis->clearDraftPlanePreview();
        }
    } else if (m_refPlaneVis) {
        m_refPlaneVis->clearDraftPlanePreview();
    }

    // 2. Selective Cyan 3D edge wires for FilletChamferTool
    if (auto* fc = dynamic_cast<const TubeCAD::App::FilletChamferTool*>(active); fc && overlay && m_partDocument) {
        std::vector<TopoDS_Edge> selEdges;
        if (!fc->isAllEdges() && !fc->selectedEdgeRefs().empty()) {
            if (auto* target = TubeCAD::App::findTargetActiveFeature(m_partDocument.data(), fc->targetFeatureId());
                target && target->hasShape()) {
                for (const auto& ref : fc->selectedEdgeRefs()) {
                    const auto res = TubeCAD::Model::SolidEdgeSelector::resolveEdge(
                        ref, target->shape(), target->shapeHistory());
                    if (res.isValid()) selEdges.push_back(TopoDS::Edge(res.shape));
                }
            }
        }
        overlay->setSelectedEdges(selEdges);
    } else if (overlay) {
        overlay->clearEdgeHighlights();
    }
    TubeCAD::AppShell::syncStageB3ExtendedVisuals(
        {m_partDocument.data(), m_solidController.data(), m_fusionShell.data(), m_tubeController.data(), m_refPlaneVis.data(), m_vtkWidget.data(), m_lastHoverQtPos});
#endif
}

void SolidDirectPickCoordinator::handleExtendedViewportHover(const QPoint& qtPos)
{
    m_lastHoverQtPos = qtPos;
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_solidController || !m_solidController->hasActiveTool() || !m_vtkWidget || !m_partDocument) return;
    auto* active = m_solidController->activeInteractiveTool();
    auto* overlay = m_solidController->featurePreviewOverlay();
    vtkRenderer* ren = m_vtkWidget->getRenderer();
    if (!ren || m_vtkWidget->height() <= 0) return;

    const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
    const int vx = static_cast<int>(std::lround(qtPos.x() * dpr));
    const int vy = static_cast<int>(std::lround((m_vtkWidget->height() - 1.0 - qtPos.y()) * dpr));

    if ((dynamic_cast<TubeCAD::App::SweepTool*>(active) || dynamic_cast<TubeCAD::App::LoftTool*>(active)) &&
        m_docSketchesOverlay) {
        m_docSketchesOverlay->setHoveredSketch(m_docSketchesOverlay->findSketchAtScreenPos(vx, vy, 13.0));
        return;
    }

    if (auto* fc = dynamic_cast<TubeCAD::App::FilletChamferTool*>(active); fc && overlay) {
        if (fc->isAllEdges()) {
            overlay->setHoveredEdge(TopoDS_Edge());
            return;
        }
        ren->SetDisplayPoint(vx, vy, 0.0); ren->DisplayToWorld(); double nw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(nw);
        ren->SetDisplayPoint(vx, vy, 1.0); ren->DisplayToWorld(); double fw[4] = {0, 0, 0, 0}; ren->GetWorldPoint(fw);
        if (std::abs(nw[3]) > 1e-9 && std::abs(fw[3]) > 1e-9) {
            const Eigen::Vector3d rayO(nw[0] / nw[3], nw[1] / nw[3], nw[2] / nw[3]);
            const Eigen::Vector3d rayD = Eigen::Vector3d(fw[0] / fw[3], fw[1] / fw[3], fw[2] / fw[3]) - rayO;
            if (rayD.allFinite() && rayD.norm() > 1e-9) {
                TubeCAD::Model::PickedEdgeHit hit;
                int featId = -1;
                if (pickVisibleSolidEdge(m_vtkWidget, m_partDocument, rayO, rayD.normalized(), 11.0, hit, featId)) {
                    overlay->setHoveredEdge(hit.edge);
                    return;
                }
            }
        }
        overlay->setHoveredEdge(TopoDS_Edge());
    }
#endif
}

bool SolidDirectPickCoordinator::tryHandleExtendedRayPick(
    const Eigen::Vector3d& rayO, const Eigen::Vector3d& unitD)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* active = m_solidController ? m_solidController->activeInteractiveTool() : nullptr;
    if (!active || !m_partDocument) return false;

    QString b3Status;
    if (TubeCAD::AppShell::tryHandleStageB3RayPick(
            {m_partDocument.data(), m_solidController.data(), m_fusionShell.data(), m_tubeController.data(), m_refPlaneVis.data(), m_vtkWidget.data(), m_lastHoverQtPos},
            rayO, unitD, b3Status)) {
        refreshExtendedPreview();
        if (!b3Status.isEmpty()) emit statusMessage(b3Status);
        return true;
    }

    // 1. Selective 3D Edge, Face Loop, or Full Round 3-Face Picking for Fillet & Chamfer
    if (auto* fc = dynamic_cast<TubeCAD::App::FilletChamferTool*>(active)) {
        if (fc->isFullRoundMode() || fc->selectionIntentMode() == 2) {
            TubeCAD::AppShell::BRepFaceRayHit bestFace;
            for (const auto& body : m_partDocument->bodyRegistry().activeBodies()) {
                if (body.shape.IsNull()) continue;
                const auto* sf = m_partDocument->feature(body.sourceFeatureId);
                TubeCAD::AppShell::BRepFaceRayHit fh;
                if (TubeCAD::AppShell::raycastSolidBodyDetailed(
                        body.shape, rayO, unitD, body.bodyId, body.sourceFeatureId, 0,
                        sf ? sf->shapeHistory() : nullptr, fh) && fh.rayT < bestFace.rayT) {
                    bestFace = fh;
                }
            }
            if (bestFace.hit && !bestFace.face.IsNull()) {
                if (fc->isFullRoundMode()) {
                    fc->pickFullRoundFace(bestFace.featureOrMemberId, bestFace.bodyId, bestFace.face,
                                          QStringLiteral("Face #%1").arg(bestFace.faceIndex + 1));
                    emit statusMessage(tr("Full Round Fillet: %1/3 adjacent faces selected").arg(fc->fullRoundFaceRefs().size()));
                } else {
                    const int added = fc->pickFaceLoop(bestFace.featureOrMemberId, bestFace.bodyId, bestFace.face);
                    emit statusMessage(tr("Face Loop: added %1 boundary edges (%2 total)").arg(added).arg(fc->selectedEdgeRefs().size()));
                }
            }
        } else {
            const size_t before = fc->selectedEdgeRefs().size();
            TubeCAD::Model::PickedEdgeHit edgeHit;
            int featId = -1;
            if (pickVisibleSolidEdge(m_vtkWidget, m_partDocument, rayO, unitD, 12.0, edgeHit, featId)) {
                const double tolMm = m_vtkWidget
                    ? screenPixelsToWorldRadiusMm(m_vtkWidget, edgeHit.closestPointOnEdge, 12.0) : 6.0;
                fc->pickEdgeByRay(rayO, unitD, tolMm);
            }
            const size_t after = fc->selectedEdgeRefs().size();
            if (after != before) {
                emit statusMessage(after > before
                    ? tr("Selected 3D edge (%1 active) — click edge or chip ✕ to remove").arg(after)
                    : tr("Deselected 3D edge (%1 active)").arg(after));
            }
        }
        if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
            auto* card = m_fusionShell->floatingCommandCard();
            TubeCAD::AppShell::syncStageB3CardChips(active, card);
            card->setValidationSummary(fc->validate());
            card->setLiveMetric(QStringLiteral("status"), fc->liveMetricText(), fc->liveMetricSeverity());
            card->syncPropertyValue(QStringLiteral("allEdges"), fc->isAllEdges());
        }
        refreshExtendedPreview();
        return true;
    }

    // 2. Revolve: SketchLine (triangle legs / hypotenuse / centerlines) FIRST, then 3D linear edge, then contour
    if (auto* rev = dynamic_cast<TubeCAD::App::RevolveTool*>(active)) {
        TubeCAD::Model::Sketch* sk = TubeCAD::App::findTargetSketch(m_partDocument.data(), rev->targetSketchId());
        if (sk) {
            const int hitLineId = pickSketchLineInViewport(m_vtkWidget, *sk, rayO, unitD, m_lastHoverQtPos);
            if (hitLineId >= 0 && rev->pickSketchLineAxis(*sk, hitLineId)) {
                if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
                    auto* card = m_fusionShell->floatingCommandCard();
                    card->syncPropertyValue(QStringLiteral("axis"), 3);
                    card->setPickSlotCount(0, 1);
                    card->setValidationSummary(rev->validate());
                    card->setLiveMetric(QStringLiteral("status"), rev->liveMetricText(), rev->liveMetricSeverity());
                }
                refreshExtendedPreview();
                emit statusMessage(tr("Revolve Picked Axis set to Sketch Line #%1").arg(hitLineId));
                return true;
            }
        }

        TubeCAD::Model::PickedEdgeHit eh;
        int featId = -1;
        if (pickVisibleSolidEdge(m_vtkWidget, m_partDocument, rayO, unitD, 10.0, eh, featId)) {
            BRepAdaptor_Curve curve(eh.edge);
            gp_Pnt pMid; gp_Vec vTan;
            curve.D1(0.5 * (curve.FirstParameter() + curve.LastParameter()), pMid, vTan);
            if (vTan.Magnitude() > 1e-6) {
                rev->setCustomAxis3D(Eigen::Vector3d(pMid.X(), pMid.Y(), pMid.Z()),
                                     Eigen::Vector3d(vTan.X(), vTan.Y(), vTan.Z()),
                                     QStringLiteral("Edge #%1").arg(eh.edgeIndex1Based));
                if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
                    auto* card = m_fusionShell->floatingCommandCard();
                    card->syncPropertyValue(QStringLiteral("axis"), 3);
                    card->setPickSlotCount(0, 1);
                    card->setValidationSummary(rev->validate());
                    card->setLiveMetric(QStringLiteral("status"), rev->liveMetricText(), rev->liveMetricSeverity());
                }
                refreshExtendedPreview();
                emit statusMessage(tr("Revolve Picked Axis set to 3D Edge #%1").arg(eh.edgeIndex1Based));
                return true;
            }
        }

        if (sk) {
            const auto& pl = sk->plane();
            const Eigen::Vector3d pn(pl.normal().x(), pl.normal().y(), pl.normal().z());
            const Eigen::Vector3d po(pl.origin().x(), pl.origin().y(), pl.origin().z());
            const double denom = unitD.dot(pn);
            if (std::abs(denom) > 1e-6) {
                const double t = (po - rayO).dot(pn) / denom;
                if (t > 0.0) {
                    const Eigen::Vector3d wp = rayO + unitD * t;
                    const auto [u, v] = pl.toLocal2D({wp.x(), wp.y(), wp.z()});
                    const auto profiles = sk->closedProfiles();
                    for (size_t i = 0; i < profiles.size(); ++i) {
                        if (pointInPoly2DLocal(profiles[i].outerPolygon2D, u, v)) {
                            rev->toggleSelectedContourIndex(static_cast<int>(i));
                            refreshExtendedPreview();
                            emit statusMessage(tr("Revolve: toggled Contour #%1").arg(i + 1));
                            return true;
                        }
                    }
                }
            }
        }
        return true;
    }

    // 3. Sweep & Loft: Direct SubD3DCurveFeature 3D Picking + 3D Sketch Wire / Closed-Profile Picking
    if (dynamic_cast<TubeCAD::App::SweepTool*>(active) || dynamic_cast<TubeCAD::App::LoftTool*>(active)) {
        if (tryPickSweep3DCurve(rayO, unitD)) return true;
        int hitSketchId = -1;
        if (m_docSketchesOverlay && m_vtkWidget && m_lastHoverQtPos.x() >= 0) {
            const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
            const int vx = static_cast<int>(std::lround(m_lastHoverQtPos.x() * dpr));
            const int vy = static_cast<int>(std::lround((m_vtkWidget->height() - 1.0 - m_lastHoverQtPos.y()) * dpr));
            hitSketchId = m_docSketchesOverlay->findSketchAtScreenPos(vx, vy, 14.0);
        }
        if (hitSketchId < 0) {
            double bestT = std::numeric_limits<double>::infinity();
            for (auto* sk : m_partDocument->sketches()) {
                if (!sk) continue;
                const auto& pl = sk->plane();
                const Eigen::Vector3d pn(pl.normal().x(), pl.normal().y(), pl.normal().z());
                const Eigen::Vector3d po(pl.origin().x(), pl.origin().y(), pl.origin().z());
                const double denom = unitD.dot(pn);
                if (std::abs(denom) <= 1e-6) continue;
                const double t = (po - rayO).dot(pn) / denom;
                if (t <= 0.0 || t >= bestT) continue;
                const Eigen::Vector3d wp = rayO + unitD * t;
                const auto [u, v] = pl.toLocal2D({wp.x(), wp.y(), wp.z()});
                for (const auto& prof : sk->closedProfiles()) {
                    if (pointInPoly2DLocal(prof.outerPolygon2D, u, v)) {
                        bestT = t;
                        hitSketchId = sk->id();
                        break;
                    }
                }
            }
        }
        if (hitSketchId >= 0) {
            if (m_docSketchesOverlay) m_docSketchesOverlay->setSelectedSketch(hitSketchId);
            applySketchSelection(hitSketchId);
            if (auto* sk = m_partDocument->sketch(hitSketchId)) {
                emit statusMessage(tr("Picked '%1' in 3D viewport").arg(sk->name()));
            }
        }
        return true;
    }

    // 4. SplitBodyTool: Pick ReferencePlane OR Target Solid Body / Planar Face
    if (auto* split = dynamic_cast<TubeCAD::App::SplitBodyTool*>(active)) {
        if (m_refPlaneVis && m_vtkWidget && m_lastHoverQtPos.x() >= 0) {
            const double dpr = std::max(0.5, m_vtkWidget->devicePixelRatioF());
            const int vx = static_cast<int>(std::lround(m_lastHoverQtPos.x() * dpr));
            const int vy = static_cast<int>(std::lround((m_vtkWidget->height() - 1.0 - m_lastHoverQtPos.y()) * dpr));
            const auto plHit = m_refPlaneVis->pickPlaneAtScreenPos(vx, vy, dpr);
            if (plHit.planeId != 0) {
                applyPlaneSelection(plHit.planeId);
                emit statusMessage(tr("Split Body plane updated from picked Reference Plane"));
                return true;
            }
        }
        double bestT = std::numeric_limits<double>::infinity();
        int bestFeatId = -1;
        Eigen::Vector3d bestP, bestN;
        for (const auto& body : m_partDocument->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull()) continue;
            double hitT = 0.0; Eigen::Vector3d hitP, hitN;
            if (TubeCAD::AppShell::raycastSolidBody(body.shape, rayO, unitD, hitT, hitP, hitN) && hitT < bestT) {
                bestT = hitT; bestFeatId = body.sourceFeatureId; bestP = hitP; bestN = hitN;
            }
        }
        if (bestFeatId > 0) {
            if (QApplication::keyboardModifiers() & Qt::ShiftModifier) {
                split->setCustomSplitPlane(
                    TubeCAD::Geometry::Plane({bestP.x(), bestP.y(), bestP.z()}, {bestN.x(), bestN.y(), bestN.z()}),
                    QStringLiteral("Picked Solid Face"));
                if (m_fusionShell && m_fusionShell->floatingCommandCard()) {
                    auto* card = m_fusionShell->floatingCommandCard();
                    if (const auto desc = m_solidController->coordinator()->activeDescriptor(); desc.has_value()) {
                        card->bindSchema(*desc, split->propertySchema());
                    }
                    card->setValidationSummary(split->validate());
                }
                refreshExtendedPreview();
                emit statusMessage(tr("Split Body plane set to Shift-clicked Solid Face"));
            } else {
                applyFeatureBodySelection(bestFeatId);
                emit statusMessage(tr("Split Body target solid updated (Shift+click a face to align Split Plane)"));
            }
        }
        return true;
    }

    return false;
#else
    Q_UNUSED(rayO); Q_UNUSED(unitD);
    return false;
#endif
}
