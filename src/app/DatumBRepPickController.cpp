// src/app/DatumBRepPickController.cpp
#include "DatumBRepPickController.h"
#include "SolidRaycastHelper.h"
#include "core/datum/DatumManager.h"
#include "viewer/DatumPointOverlay.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/SketchHostSupport.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <scan/ScanConstructPlaneTool.h>
#include <scan/ScanDatumPointLineTools.h>
#include <scan/ScanToolState.h>

#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <vtkCamera.h>
#include <vtkRenderer.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::AppShell {

namespace {

int pickRefPlaneOnRay(VTKViewerWidget* vtkWidget, ReferencePlaneVisualizer* planeVis,
                      const Eigen::Vector3d& o, const Eigen::Vector3d& d, double& outT,
                      const TubeCAD::Model::PartDocument* partDoc)
{
    outT = 1e30;
    if (!vtkWidget || !planeVis || !vtkWidget->getRenderer() || !partDoc) return 0;
    vtkRenderer* r = vtkWidget->getRenderer();
    r->SetWorldPoint(o.x() + d.x() * 200.0, o.y() + d.y() * 200.0, o.z() + d.z() * 200.0, 1.0);
    r->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    r->GetDisplayPoint(dp);
    const int plId = planeVis->findPlaneAtScreenPos(int(std::lround(dp[0])), int(std::lround(dp[1])));
    if (plId == 0) return 0;
    if (const auto* rp = partDoc->referencePlane(plId)) {
        TubeCAD::Geometry::Point3 hitPt;
        if (rp->plane.intersectRay(TubeCAD::Geometry::Point3(o.x(), o.y(), o.z()),
                                   TubeCAD::Geometry::Vector3(d.x(), d.y(), d.z()), hitPt)) {
            const double t = (Eigen::Vector3d(hitPt.x(), hitPt.y(), hitPt.z()) - o).dot(d);
            if (t > 1e-4) outT = t;
        }
    }
    return plId;
}

} // namespace

UnifiedDatumPickResult DatumBRepPickController::raycastForDatumTool(
    const QString& activeCommandId,
    int toolModeIndex,
    const Eigen::Vector3d& rayOrigin,
    const Eigen::Vector3d& rayDir,
    const TubeCAD::Model::PartDocument* partDoc,
    const TubeShapesProvider& tubeShapesProvider,
    const DatumPointOverlay* ptOverlay,
    const DatumManager* datumMgr,
    VTKViewerWidget* vtkWidget,
    ReferencePlaneVisualizer* planeVis,
    double stlClosestT)
{
    UnifiedDatumPickResult best;
    best.rayT = stlClosestT;
    if (!rayOrigin.allFinite() || !rayDir.allFinite() || rayDir.norm() <= 1e-9) return best;
    const Eigen::Vector3d unitD = rayDir.normalized();

    const bool isPlane = (activeCommandId == QLatin1String("datum.construct_plane"));
    const bool isAxis  = (activeCommandId == QLatin1String("datum.line_2pt"));
    const bool isPoint = (activeCommandId == QLatin1String("datum.point"));
    if (!isPlane && !isAxis && !isPoint) return best;

    // 1. Closest B-Rep Face across BOTH PartDocument solids AND TubeFrameAssembly tubes
    BRepFaceRayHit bestFace;
    bestFace.rayT = best.rayT;
    if (partDoc && (!vtkWidget || vtkWidget->isFeatureShapeVisible())) {
        for (const auto& body : partDoc->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull()) continue;
            const auto* fObj = partDoc->feature(body.sourceFeatureId);
            BRepFaceRayHit fHit;
            if (raycastSolidBodyDetailed(body.shape, rayOrigin, unitD, body.bodyId, body.sourceFeatureId, 0,
                                         fObj ? fObj->shapeHistory() : nullptr, fHit) && fHit.rayT < bestFace.rayT) {
                bestFace = fHit;
            }
        }
    }
    if (tubeShapesProvider) {
        for (const auto& [memberId, shape] : tubeShapesProvider()) {
            if (shape.IsNull()) continue;
            BRepFaceRayHit fHit;
            if (raycastSolidBodyDetailed(shape, rayOrigin, unitD, -1, memberId, 1, nullptr, fHit) && fHit.rayT < bestFace.rayT) {
                bestFace = fHit;
            }
        }
    }

    // 2. Crisp B-Rep Vertex / Arc Center / Linear Edge (occluded by closest solid face + 2.0 mm tolerance)
    const double occT = bestFace.hit ? (bestFace.rayT + 2.0) : best.rayT;
    const bool wantVertex = (isPlane && (toolModeIndex == 3 || toolModeIndex == 4 || toolModeIndex == 5 || toolModeIndex == 6 || toolModeIndex == 7)) ||
                            (isAxis && (toolModeIndex == 0 || toolModeIndex == 4)) ||
                            (isPoint && (toolModeIndex == 0 || toolModeIndex == 1));
    const bool wantEdge = (isPlane && (toolModeIndex == 0 || toolModeIndex == 1 || toolModeIndex == 4 || toolModeIndex == 5)) ||
                          (isAxis && (toolModeIndex == 0 || toolModeIndex == 3)) ||
                          (isPoint && (toolModeIndex == 2 || toolModeIndex == 4 || toolModeIndex == 5));
    const bool preferArc = (isPoint && toolModeIndex == 2);

    BRepEdgeOrVertexRayHit bestEV;
    if ((wantVertex || wantEdge) && partDoc && (!vtkWidget || vtkWidget->isFeatureShapeVisible())) {
        for (const auto& body : partDoc->bodyRegistry().activeBodies()) {
            if (body.shape.IsNull()) continue;
            const auto* fObj = partDoc->feature(body.sourceFeatureId);
            BRepEdgeOrVertexRayHit ev;
            if (raycastSolidEdgeOrVertex(body.shape, rayOrigin, unitD, 6.0, occT, body.bodyId, body.sourceFeatureId, 0,
                                         fObj ? fObj->shapeHistory() : nullptr, wantVertex, wantEdge, preferArc, ev) &&
                ev.perpDistMm < bestEV.perpDistMm) {
                bestEV = ev;
            }
        }
    }

    if (bestEV.hit) {
        best.hit = true;
        best.rayT = bestEV.rayT;
        best.ref.sourceFeatureId = bestEV.featureOrMemberId;
        best.ref.topoRef = bestEV.topoRef;
        best.ref.point1 = bestEV.pointWorld;
        best.ref.axisDir = bestEV.dirWorld;
        best.ref.radiusMm = bestEV.radiusMm;
        if (bestEV.kind == BRepEdgeOrVertexRayHit::Kind::Vertex) {
            best.ref.kind = TubeCAD::Model::DatumRefKind::Point;
            best.ref.label = QStringLiteral("B-Rep Vertex");
        } else if (bestEV.kind == BRepEdgeOrVertexRayHit::Kind::CircularEdgeCenter) {
            best.ref.kind = TubeCAD::Model::DatumRefKind::CurveEdge;
            best.ref.label = QStringLiteral("Arc Center (R=%1)").arg(bestEV.radiusMm, 0, 'f', 1);
        } else if (bestEV.kind == BRepEdgeOrVertexRayHit::Kind::LinearEdge) {
            best.ref.kind = TubeCAD::Model::DatumRefKind::LinearEdge;
            best.ref.point2 = bestEV.pointWorld + bestEV.dirWorld * 50.0;
            best.ref.label = QStringLiteral("Linear Edge");
        } else {
            best.ref.kind = TubeCAD::Model::DatumRefKind::CurveEdge;
            best.ref.label = QStringLiteral("3D Curve Edge");
        }
        best.statusMessage = QStringLiteral("Picked %1").arg(best.ref.label);
        return best;
    }

    // 3. Depth-sorted comparison: B-Rep Face (Solid/Tube) vs Datum Point/Axis vs Backdrop Reference Plane
    if (bestFace.hit && bestFace.rayT < best.rayT) {
        best.hit = true;
        best.rayT = bestFace.rayT;
        best.ref.sourceFeatureId = (bestFace.domainKind == 0) ? bestFace.featureOrMemberId : -1;
        best.ref.topoRef = bestFace.faceRef;
        const QString ownerTag = (bestFace.domainKind == 1)
            ? QStringLiteral("Tube #%1").arg(bestFace.featureOrMemberId)
            : ((partDoc && partDoc->feature(bestFace.featureOrMemberId))
                   ? partDoc->feature(bestFace.featureOrMemberId)->name()
                   : QStringLiteral("Solid"));

        if (bestFace.surfaceType == GeomAbs_Plane) {
            TubeCAD::Geometry::Point3 fc; TubeCAD::Geometry::Vector3 fn;
            if (TubeCAD::Model::SketchHostSupportOps::extractPlanarFaceCenterAndNormal(bestFace.face, fc, fn)) {
                best.ref.kind = TubeCAD::Model::DatumRefKind::PlanarFace;
                best.ref.plane = TubeCAD::Geometry::Plane(fc, fn);
                best.ref.point1 = {fc.x(), fc.y(), fc.z()};
                best.ref.axisDir = {fn.x(), fn.y(), fn.z()};
            } else {
                best.ref.kind = TubeCAD::Model::DatumRefKind::Point;
                best.ref.point1 = bestFace.hitPointWorld;
            }
            best.ref.label = QStringLiteral("Face #%1 · %2").arg(bestFace.faceIndex).arg(ownerTag);
        } else if (bestFace.surfaceType == GeomAbs_Cylinder) {
            best.ref.kind = TubeCAD::Model::DatumRefKind::CylindricalFace;
            best.ref.point1 = bestFace.axisOriginWorld;
            best.ref.point2 = bestFace.hitPointWorld;
            best.ref.axisDir = bestFace.axisDirWorld;
            best.ref.radiusMm = bestFace.radiusMm;
            best.ref.label = QStringLiteral("Cylinder R=%1 · %2").arg(bestFace.radiusMm, 0, 'f', 1).arg(ownerTag);
        } else if (bestFace.surfaceType == GeomAbs_Cone) {
            best.ref.kind = TubeCAD::Model::DatumRefKind::ConicalFace;
            best.ref.point1 = bestFace.axisOriginWorld;
            best.ref.point2 = bestFace.hitPointWorld;
            best.ref.axisDir = bestFace.axisDirWorld;
            best.ref.radiusMm = bestFace.radiusMm;
            best.ref.label = QStringLiteral("Cone · %1").arg(ownerTag);
        } else {
            best.ref.kind = TubeCAD::Model::DatumRefKind::Point;
            best.ref.point1 = bestFace.hitPointWorld;
            best.ref.label = QStringLiteral("Surface · %1").arg(ownerTag);
        }
        best.statusMessage = QStringLiteral("Picked %1").arg(best.ref.label);
    }

    // Check existing Datum Point (higher snap precision if closer than face + 2mm)
    if (ptOverlay) {
        const int snapPtId = ptOverlay->findPointNearWorldRay(rayOrigin, unitD, 14.0);
        if (snapPtId >= 0) {
            if (const auto* pt = ptOverlay->point(snapPtId)) {
                const double tPt = (pt->position - rayOrigin).dot(unitD);
                if (tPt > 1e-4 && tPt <= best.rayT + 2.0) {
                    best.hit = true;
                    best.rayT = tPt;
                    best.ref = TubeCAD::Model::DatumRefInput{};
                    best.ref.kind = TubeCAD::Model::DatumRefKind::Point;
                    best.ref.point1 = pt->position;
                    best.ref.label = pt->name;
                    best.statusMessage = QStringLiteral("Picked Datum Point %1").arg(pt->name);
                    return best;
                }
            }
        }
    }

    // Check existing Datum Axis
    if (ptOverlay && datumMgr) {
        const int snapAxId = ptOverlay->findAxisNearWorldRay(rayOrigin, unitD, 14.0);
        if (snapAxId >= 0) {
            if (const auto* ax = datumMgr->getAxis(snapAxId)) {
                const Eigen::Vector3d p1(ax->point1.X(), ax->point1.Y(), ax->point1.Z());
                const Eigen::Vector3d p2(ax->point2.X(), ax->point2.Y(), ax->point2.Z());
                const double tAx = (0.5 * (p1 + p2) - rayOrigin).dot(unitD);
                if (tAx > 1e-4 && tAx <= best.rayT + 2.0) {
                    best.hit = true;
                    best.rayT = tAx;
                    best.ref = TubeCAD::Model::DatumRefInput{};
                    best.ref.kind = TubeCAD::Model::DatumRefKind::DatumAxis;
                    best.ref.point1 = p1;
                    best.ref.point2 = p2;
                    best.ref.axisDir = (p2 - p1).normalized();
                    best.ref.label = ax->name;
                    best.statusMessage = QStringLiteral("Picked Datum Axis %1").arg(ax->name);
                    return best;
                }
            }
        }
    }

    // Check Reference Planes ONLY if strictly closer than any B-Rep face hit!
    double planeT = 1e30;
    const int plId = pickRefPlaneOnRay(vtkWidget, planeVis, rayOrigin, unitD, planeT, partDoc);
    if (plId != 0 && planeT < best.rayT && partDoc) {
        if (const auto* rp = partDoc->referencePlane(plId)) {
            best.hit = true;
            best.rayT = planeT;
            best.ref = TubeCAD::Model::DatumRefInput{};
            best.ref.kind = TubeCAD::Model::DatumRefKind::ReferencePlane;
            best.ref.referencePlaneId = rp->id;
            best.ref.plane = rp->plane;
            best.ref.label = rp->name;
            best.statusMessage = QStringLiteral("Picked Reference Plane %1").arg(rp->name);
        }
    }

    return best;
}

bool DatumBRepPickController::dispatchPickToActiveTool(
    TubeCAD::App::InteractionCoordinator* coord,
    TubeCAD::UI::FloatingCommandCard* card,
    const UnifiedDatumPickResult& pick)
{
    if (!coord || !coord->activeTool() || !pick.hit) return false;
    auto* tool = coord->activeTool();
    if (auto* cp = dynamic_cast<TubeCAD::App::ConstructPlaneTool*>(tool)) {
        const int activeSlot = card ? card->activePickSlot() : -1;
        cp->addTypedReference(pick.ref, (activeSlot >= 0 && activeSlot <= 2) ? activeSlot : -1);
        coord->refreshActiveToolState();
        syncConstructPlaneChips(coord, card);
        if (card && activeSlot >= 0 && activeSlot < 2) card->setActivePickSlot(activeSlot + 1);
        return true;
    }
    if (auto* dl = dynamic_cast<TubeCAD::App::DatumLineTool*>(tool)) {
        dl->addTypedReference(pick.ref);
        coord->refreshActiveToolState();
        return true;
    }
    if (auto* dp = dynamic_cast<TubeCAD::App::DatumPointTool*>(tool)) {
        dp->addTypedReference(pick.ref);
        coord->refreshActiveToolState();
        return true;
    }
    return false;
}

void DatumBRepPickController::syncConstructPlaneChips(
    TubeCAD::App::InteractionCoordinator* coord,
    TubeCAD::UI::FloatingCommandCard* card)
{
    if (!coord || !card) return;
    const auto* cp = dynamic_cast<const TubeCAD::App::ConstructPlaneTool*>(coord->activeTool());
    if (!cp) return;
    for (int slot = 0; slot < 3; ++slot) {
        card->setSelectionChips(slot, cp->chipLabelsForSlot(slot));
    }
}

bool DatumBRepPickController::raycastStlWorldRay(
    const TubeCAD::App::ScanSessionState& state,
    VTKViewerWidget* vtkWidget,
    const Eigen::Vector3d& rayOrigin,
    const Eigen::Vector3d& rayDir,
    TubeCAD::Scan::RayHit& outHit,
    Eigen::Vector3d& outCamRaw,
    Eigen::Vector3d& outRawDir,
    double& outWorldT)
{
    outWorldT = 1e30;
    if (!state.hasRawMesh() || !state.bvh || state.bvh->empty()) return false;
    Eigen::Vector3d rawOrig;
    if (!state.transform.worldRayToRaw(rayOrigin, rayDir, rawOrig, outRawDir)) return false;
    Eigen::Vector3d camWorld = rayOrigin;
    if (vtkRenderer* ren = vtkWidget ? vtkWidget->getRenderer() : nullptr) {
        if (vtkCamera* cam = ren->GetActiveCamera()) {
            double p[3] = {rayOrigin.x(), rayOrigin.y(), rayOrigin.z()};
            cam->GetPosition(p);
            camWorld = {p[0], p[1], p[2]};
        }
    }
    outCamRaw = state.transform.worldToRaw(camWorld);
    TubeCAD::Scan::QueryFilter filter;
    if (state.cropActive && state.cropBox.valid) filter.cropBox = &state.cropBox;
    if (!state.hiddenTriangleFlags.empty()) filter.hiddenFlags = &state.hiddenTriangleFlags;
    filter.frontFacingOnly = true;
    filter.viewToCameraDir = -outRawDir;
    bool hitOk = state.bvh->raycast(rawOrig, outRawDir, outHit, &filter);
    if (!hitOk) {
        filter.frontFacingOnly = false;
        hitOk = state.bvh->raycast(rawOrig, outRawDir, outHit, &filter);
    }
    if (!hitOk) return false;
    const Eigen::Vector3d wPt = state.transform.rawToWorld(outHit.position);
    const double dLen = rayDir.norm();
    if (dLen > 1e-12) outWorldT = (wPt - rayOrigin).dot(rayDir / dLen);
    return true;
}

} // namespace TubeCAD::AppShell
