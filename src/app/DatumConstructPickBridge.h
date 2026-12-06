/**
 * @file DatumConstructPickBridge.h
 * @brief Helper routines bridging 3D pre-selection & ray-snapping (Point / Line / Plane) into ConstructPlaneTool
 */

#pragma once

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)

#include "core/datum/DatumManager.h"
#include "viewer/DatumPointOverlay.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <scan/ScanConstructPlaneTool.h>
#include <sketch/SketchToolState.h>

#include <vtkRenderer.h>

#include <cmath>

namespace DatumConstructPickBridge {

inline void seedPreselection(
    TubeCAD::App::InteractionCoordinator* coord,
    int preSelPlane, int preSelPt, int preSelAx,
    TubeCAD::Model::PartDocument* partDoc,
    DatumPointOverlay* ptOverlay,
    DatumManager* datumMgr)
{
    auto* cp = coord ? dynamic_cast<TubeCAD::App::ConstructPlaneTool*>(coord->activeTool()) : nullptr;
    if (!cp) return;
    if (preSelPlane != 0 && partDoc) {
        if (const auto* rp = partDoc->referencePlane(preSelPlane)) cp->addPlaneReference(rp->plane, rp->name);
    } else if (preSelPt >= 0 && ptOverlay) {
        if (const auto* pt = ptOverlay->point(preSelPt)) cp->addPointReference(pt->position, pt->name);
    } else if (preSelAx >= 0 && datumMgr) {
        if (const auto* ax = datumMgr->getAxis(preSelAx)) {
            cp->addLineReference({ax->point1.X(), ax->point1.Y(), ax->point1.Z()},
                                 {ax->point2.X(), ax->point2.Y(), ax->point2.Z()}, ax->name);
        }
    }
    coord->refreshActiveToolState();
}

inline int pickPlaneOnRayScreenPos(
    VTKViewerWidget* vtkWidget, ReferencePlaneVisualizer* planeVis,
    double ox, double oy, double oz, double dx, double dy, double dz)
{
    if (!vtkWidget || !planeVis || !vtkWidget->getRenderer()) return 0;
    vtkRenderer* r = vtkWidget->getRenderer();
    r->SetWorldPoint(ox + dx * 200.0, oy + dy * 200.0, oz + dz * 200.0, 1.0);
    r->WorldToDisplay();
    double dp[3] = {0.0, 0.0, 0.0};
    r->GetDisplayPoint(dp);
    return planeVis->findPlaneAtScreenPos(int(std::lround(dp[0])), int(std::lround(dp[1])));
}

inline bool trySnapConstructAxisOrPlane(
    TubeCAD::App::InteractionCoordinator* coord,
    DatumPointOverlay* ptOverlay,
    DatumManager* datumMgr,
    VTKViewerWidget* vtkWidget,
    ReferencePlaneVisualizer* planeVis,
    bool hasRawMesh,
    double ox, double oy, double oz, double dx, double dy, double dz,
    QString& outStatus)
{
    auto* cp = coord ? dynamic_cast<TubeCAD::App::ConstructPlaneTool*>(coord->activeTool()) : nullptr;
    if (!cp) return false;

    if (ptOverlay && datumMgr) {
        const int snapAxId = ptOverlay->findAxisNearWorldRay({ox, oy, oz}, {dx, dy, dz}, 15.0);
        if (snapAxId >= 0) {
            if (const auto* ax = datumMgr->getAxis(snapAxId)) {
                ptOverlay->setSelectedAxis(snapAxId);
                cp->addLineReference({ax->point1.X(), ax->point1.Y(), ax->point1.Z()},
                                     {ax->point2.X(), ax->point2.Y(), ax->point2.Z()}, ax->name);
                coord->refreshActiveToolState();
                outStatus = QStringLiteral("Picked reference line/axis: %1").arg(ax->name);
                return true;
            }
        }
    }

    if (cp->modeIndex() != TubeCAD::App::ConstructPlaneTool::Through3Points) {
        const int plId = pickPlaneOnRayScreenPos(vtkWidget, planeVis, ox, oy, oz, dx, dy, dz);
        if (plId != 0 && (!hasRawMesh ||
            cp->modeIndex() == TubeCAD::App::ConstructPlaneTool::Midplane ||
            cp->modeIndex() == TubeCAD::App::ConstructPlaneTool::AtAngle)) {
            if (planeVis) planeVis->setSelectedPlane(plId);
            coord->handleEntityPicked({TubeCAD::App::kConstructRefPlaneMask, plId, -1, 0.0, 0.0, 0.0, QString()});
            outStatus = QStringLiteral("Picked reference plane in 3D");
            return true;
        }
    }
    return false;
}

inline void applyDraftPreviewToVisualizers(
    const TubeCAD::App::DatumDraftPreview& src,
    ReferencePlaneVisualizer* planeVis,
    DatumPointOverlay* ptOverlay)
{
    if (planeVis) {
        if (src.plane.has_value()) planeVis->setDraftPlanePreview(*src.plane, src.planeLabel);
        else planeVis->clearDraftPlanePreview();
    }
    if (!ptOverlay) return;
    if (src.points.empty() && src.segments.empty()) { ptOverlay->clearDraftPreview(); return; }
    std::vector<DatumDraftPreviewPoint> pts;
    for (const auto& p : src.points) pts.push_back({p.label, p.position, p.isResult});
    std::vector<DatumDraftPreviewSegment> segs;
    for (const auto& s : src.segments) segs.push_back({s.start, s.end, s.label, s.isConstruction});
    ptOverlay->setDraftPreview(pts, segs);
}

inline bool tryConsumeTreePlanePick(
    TubeCAD::App::InteractionCoordinator* coord, const QString& activeCmd,
    int planeId, const QString& name)
{
    if (!coord || activeCmd != QLatin1String("datum.construct_plane")) return false;
    coord->handleEntityPicked({TubeCAD::App::kConstructRefPlaneMask, planeId, -1, 0.0, 0.0, 0.0, name});
    return true;
}

inline bool tryConsumeTreeAxisPick(
    TubeCAD::App::InteractionCoordinator* coord, const QString& activeCmd,
    const QString& name, const Eigen::Vector3d& p1, const Eigen::Vector3d& p2)
{
    if (!coord || activeCmd != QLatin1String("datum.construct_plane")) return false;
    auto* cp = dynamic_cast<TubeCAD::App::ConstructPlaneTool*>(coord->activeTool());
    if (!cp) return false;
    cp->addLineReference(p1, p2, name);
    coord->refreshActiveToolState();
    return true;
}

inline std::vector<TubeCAD::App::ExternalDatumPoint3D> collectExternalPoints(const DatumPointOverlay* ptOverlay)
{
    std::vector<TubeCAD::App::ExternalDatumPoint3D> out;
    if (!ptOverlay) return out;
    for (const auto& pt : ptOverlay->points()) {
        if (pt.isVisible) out.push_back({pt.name, pt.position});
    }
    return out;
}

inline std::vector<TubeCAD::App::ExternalDatumAxis3D> collectExternalAxes(const DatumManager* datumMgr)
{
    std::vector<TubeCAD::App::ExternalDatumAxis3D> out;
    if (!datumMgr) return out;
    for (const auto& ax : datumMgr->axes()) {
        if (!ax.isVisible) continue;
        out.push_back({ax.name, {ax.point1.X(), ax.point1.Y(), ax.point1.Z()}, {ax.point2.X(), ax.point2.Y(), ax.point2.Z()}});
    }
    return out;
}

inline bool sliceStlByPlaneId(
    TubeCAD::App::ScanSessionState* state, TubeCAD::Model::PartDocument* doc,
    int planeId, bool autoClip, QString& outPlaneName)
{
    if (!state || !state->hasRawMesh() || !state->bvh || state->bvh->empty() || !doc) return false;
    const auto* rp = doc->referencePlane(planeId);
    if (!rp) return false;
    outPlaneName = rp->name;
    const auto o = rp->plane.origin();
    const auto n = rp->plane.normal();
    return TubeCAD::App::sliceScanSessionWithPlane(*state, {o.x(), o.y(), o.z()}, {n.x(), n.y(), n.z()}, autoClip);
}

} // namespace DatumConstructPickBridge

#endif
