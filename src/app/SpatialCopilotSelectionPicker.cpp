// src/app/SpatialCopilotSelectionPicker.cpp
// Pure headless closest-hit viewport raycast (min-W front face, E14 lastFeatureId, SHS/RHS tube tag)
// and Ctrl+Click multi-pick merger for AI Co-Pilot v2 Live Context.
#include "SpatialCopilotSelectionPicker.h"

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/TubeCore/TubeSectionProfileBuilder.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>

#include <BRepIntCurveSurface_Inter.hxx>
#include <gp_Dir.hxx>
#include <gp_Lin.hxx>
#include <gp_Pnt.hxx>
#endif

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::AppShell {

namespace {
#ifdef TUBECAD_NEW_MODEL
QString formatTubeCategoryLabel(const TubeCore::TubeFrameMember& m)
{
    if (m.kind == TubeCore::TubeMemberKind::BentTube) {
        return QStringLiteral("TubeMember [Bent OD%1x%2]")
            .arg(m.bentSpec.outerDiameterMm, 0, 'f', 1)
            .arg(m.bentSpec.wallThicknessMm, 0, 'f', 1);
    }
    if (m.isBoxSection()) {
        const double w = TubeCore::TubeSectionProfileBuilder::effectiveWidthMm(m.cutWeldSpec);
        const double h = TubeCore::TubeSectionProfileBuilder::effectiveHeightMm(m.cutWeldSpec);
        const QString tag = (m.cutWeldSpec.sectionProfile == TubeCore::TubeSectionProfile::SquareShs)
            ? QStringLiteral("SHS") : QStringLiteral("RHS");
        return QStringLiteral("TubeMember [%1 %2x%3x%4]")
            .arg(tag).arg(w, 0, 'f', 0).arg(h, 0, 'f', 0).arg(m.cutWeldSpec.wallThicknessMm, 0, 'f', 1);
    }
    return QStringLiteral("TubeMember [Round OD%1x%2]")
        .arg(m.cutWeldSpec.outerDiameterMm, 0, 'f', 1)
        .arg(m.cutWeldSpec.wallThicknessMm, 0, 'f', 1);
}
#endif
} // namespace

std::optional<Workspace::ActiveSelectionHint> pickCopilotViewportEntity(
    const Workspace::CadWorkspaceDocument& ws,
    const Eigen::Vector3d& rayO,
    const Eigen::Vector3d& rayDRaw,
    double edgeTolMm)
{
#ifdef TUBECAD_NEW_MODEL
    if (!rayO.allFinite() || !rayDRaw.allFinite() || rayDRaw.norm() <= 1e-9) return std::nullopt;
    const Eigen::Vector3d rayD = rayDRaw.normalized();
    const gp_Lin rayLin(gp_Pnt(rayO.x(), rayO.y(), rayO.z()), gp_Dir(rayD.x(), rayD.y(), rayD.z()));

    const auto topo = Workspace::BRepTopologyExtractor::extract(ws);

    double bestEdgeT = std::numeric_limits<double>::infinity();
    double bestEdgePerp = std::numeric_limits<double>::infinity();
    std::optional<Workspace::ActiveSelectionHint> bestEdgeHint;

    double bestFaceT = std::numeric_limits<double>::infinity();
    std::optional<Workspace::ActiveSelectionHint> bestFaceHint;

    // 1. PartDocument active B-Rep bodies (E14: prefer lastFeatureId over sourceFeatureId; closest W > 0!)
    for (const auto& b : ws.partDocument().bodyRegistry().activeBodies()) {
        if (b.shape.IsNull()) continue;
        const int ownerFid = (b.lastFeatureId > 0) ? b.lastFeatureId : b.sourceFeatureId;
        const auto* feat = ws.partDocument().feature(ownerFid);
        const TopoDS_Shape& owner = (feat && feat->hasShape()) ? feat->shape() : b.shape;
        const auto* hist = feat ? feat->shapeHistory() : nullptr;

        const auto eh = Model::SolidEdgeSelector::pickClosestEdgeAlongRay(b.shape, rayO, rayD, edgeTolMm);
        if (eh.valid && !eh.edge.IsNull() && eh.rayParamT > 1e-4 && eh.rayDistanceMm < bestEdgePerp) {
            const auto eref = Model::SolidEdgeSelector::captureEdgeRef(b.bodyId, ownerFid, eh.edge, owner, hist);
            const QString h = topo.lookupHandle(eref, ws);
            if (!h.isEmpty()) {
                bestEdgePerp = eh.rayDistanceMm;
                bestEdgeT = eh.rayParamT;
                bestEdgeHint = Workspace::ActiveSelectionHint{h, QStringLiteral("BRepEdge"), rayO + rayD * eh.rayParamT};
            }
        }

        BRepIntCurveSurface_Inter inter;
        inter.Init(b.shape, rayLin, 1e-3);
        double bodyMinW = std::numeric_limits<double>::infinity();
        TopoDS_Face closestFace;
        gp_Pnt closestPt;
        for (; inter.More(); inter.Next()) {
            const double w = inter.W();
            if (w > 1e-4 && w < bodyMinW) {
                bodyMinW = w;
                closestFace = inter.Face();
                closestPt = inter.Pnt();
            }
        }
        if (bodyMinW < bestFaceT && !closestFace.IsNull()) {
            const auto fref = Model::TopoRefResolver::captureFaceRef(
                b.bodyId, ownerFid, Model::TopoRole::GenericFace, -1, closestFace, owner, hist);
            const QString h = topo.lookupHandle(fref, ws);
            if (!h.isEmpty()) {
                bestFaceT = bodyMinW;
                bestFaceHint = Workspace::ActiveSelectionHint{
                    h, QStringLiteral("BRepFace"), {closestPt.X(), closestPt.Y(), closestPt.Z()}};
            }
        }
    }

    // 2. TubeFrameAssembly members (Round, Bent, SHS, RHS) — closest positive W > 0
    const auto& hidden = ws.hiddenTubeMemberIds();
    for (const auto& m : ws.tubeAssembly().members()) {
        if (std::find(hidden.begin(), hidden.end(), m.id) != hidden.end()) continue;
        const TopoDS_Shape shape = m.activeShape();
        if (shape.IsNull()) continue;
        BRepIntCurveSurface_Inter inter;
        inter.Init(shape, rayLin, 1e-3);
        double tubeMinW = std::numeric_limits<double>::infinity();
        gp_Pnt closestPt;
        for (; inter.More(); inter.Next()) {
            const double w = inter.W();
            if (w > 1e-4 && w < tubeMinW) {
                tubeMinW = w;
                closestPt = inter.Pnt();
            }
        }
        if (tubeMinW < bestFaceT) {
            QString h = QStringLiteral("T%1").arg(m.id);
            for (const auto& ent : topo.entities) {
                if (ent.isTubeMember && ent.objectId == m.id) { h = ent.handle; break; }
            }
            bestFaceT = tubeMinW;
            bestFaceHint = Workspace::ActiveSelectionHint{
                h, formatTubeCategoryLabel(m), {closestPt.X(), closestPt.Y(), closestPt.Z()}};
        }
    }

    if (bestEdgeHint.has_value() && bestEdgeT <= bestFaceT + 0.5) return bestEdgeHint;
    return bestFaceHint;
#else
    Q_UNUSED(ws); Q_UNUSED(rayO); Q_UNUSED(rayDRaw); Q_UNUSED(edgeTolMm);
    return std::nullopt;
#endif
}

std::vector<Workspace::ActiveSelectionHint> mergeCopilotSelectionHints(
    const std::vector<Workspace::ActiveSelectionHint>& current,
    const Workspace::ActiveSelectionHint& picked,
    bool ctrlHeld,
    std::size_t maxItems)
{
    if (!ctrlHeld) return {picked};
    std::vector<Workspace::ActiveSelectionHint> out = current;
    for (auto& existing : out) {
        if (existing.handle == picked.handle) {
            existing = picked;
            return out;
        }
    }
    if (out.size() < maxItems) out.push_back(picked);
    return out;
}

} // namespace TubeCAD::AppShell
