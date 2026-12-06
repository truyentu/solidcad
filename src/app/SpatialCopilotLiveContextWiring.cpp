// src/app/SpatialCopilotLiveContextWiring.cpp
// Layer 4 live viewport probe & Tune-in-Card v2 routing (BentTube, CutWeld SHS/RHS, CornerGusset, Tab&Slot, Combine).
#include "SpatialCopilotLiveContextWiring.h"

#include "FusionShellController.h"
#include "ParametricHistoryController.h"
#include "SketchSessionController.h"
#include "SpatialCopilotController.h"
#include "TubeFrameController.h"
#include "TubeFrameControllerB4Ops.h"
#include "viewer/VTKViewerWidget.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>
#include <tube/TubeFabTools.h>
#include <tube/TubeTabAndSlotTool.h>
#include <vtkRenderer.h>
#endif

#include <QEvent>
#include <QMouseEvent>
#include <QObject>
#include <QUndoStack>

#include <cmath>

namespace TubeCAD::AppShell {

namespace {
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
int parseTubeIdFromBag(const Model::ParamBag& bag, const QString& key, int fallback = -1)
{
    const auto* pv = bag.find(key);
    if (!pv) return fallback;
    if ((pv->kind == Model::ParamKind::ObjectIdRef || pv->kind == Model::ParamKind::Integer) && pv->intVal > 0) {
        return pv->intVal;
    }
    QString s = pv->stringVal.trimmed();
    if (s.startsWith(QLatin1Char('T'), Qt::CaseInsensitive)) s = s.mid(1);
    bool ok = false;
    const int parsed = s.toInt(&ok);
    return ok ? parsed : fallback;
}

int parseTabTargetModeIndex(const QString& s)
{
    if (s.compare(QLatin1String("TubeB"), Qt::CaseInsensitive) == 0) return 1;
    if (s.compare(QLatin1String("Both"), Qt::CaseInsensitive) == 0) return 2;
    return 0;
}
const Model::SubDSurfaceFeature* resolveUpstreamSubDFeature(const Model::IFeature* f)
{
    const Model::IFeature* cur = f;
    for (int depth = 0; cur && depth < 6; ++depth) {
        if (const auto* sf = dynamic_cast<const Model::SubDSurfaceFeature*>(cur)) return sf;
        if (const auto* tr = dynamic_cast<const Model::SurfaceTrimFeature*>(cur)) { cur = tr->targetBody(); continue; }
        if (const auto* sp = dynamic_cast<const Model::SplitPanelsFeature*>(cur)) { cur = sp->targetBody(); continue; }
        break;
    }
    return nullptr;
}
#endif
} // namespace

bool routeCopilotTuneInCardV2(
    const TuneInCardV2Context& ctx,
    int createdFeatureId,
    const std::vector<int>& createdTubeMemberIds,
    const Model::CadTransaction& executedTx)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    const Model::WorkspaceDomainOp* lastDomainOp = nullptr;
    for (auto it = executedTx.ops.rbegin(); it != executedTx.ops.rend(); ++it) {
        if (const auto* dop = std::get_if<Model::WorkspaceDomainOp>(&(*it))) {
            lastDomainOp = dop;
            break;
        }
    }

    if (lastDomainOp && ctx.tubeFrameCtrl) {
        const QString& dt = lastDomainOp->domainTypeId;
        if (dt == QLatin1String("tube.bent_member") ||
            dt == QLatin1String("tube.cut_weld_member") ||
            dt == QLatin1String("tube.sketch_chain")) {
            int memberId = -1;
            for (auto it = createdTubeMemberIds.rbegin(); it != createdTubeMemberIds.rend(); ++it) {
                if (*it > 0) { memberId = *it; break; }
            }
            if (memberId <= 0) {
                memberId = lastDomainOp->params.intOr(QStringLiteral("assignedMemberId"), -1);
            }
            if (memberId <= 0) {
                const auto ids = lastDomainOp->params.objectListOr(QStringLiteral("assignedMemberIds"));
                if (!ids.empty()) memberId = ids.back();
            }
            if (memberId <= 0 && ctx.tubeFrameCtrl->session() && !ctx.tubeFrameCtrl->session()->assembly.members().empty()) {
                memberId = ctx.tubeFrameCtrl->session()->assembly.members().back().id;
            }
            if (memberId > 0) {
                if (ctx.fusionShell && ctx.fusionShell->ribbonBar()) {
                    ctx.fusionShell->ribbonBar()->setActiveTab(App::WorkflowTab::TubeFrame);
                }
                return openEditTubeMemberCard(ctx.tubeFrameCtrl, memberId);
            }
        }

        if (dt == QLatin1String("tube.corner_gusset")) {
            // D4: Cleanly undo AI commit so re-committing from the prefilled card creates zero duplicates
            const auto& bag = lastDomainOp->params;
            const int tubeA = parseTubeIdFromBag(bag, QStringLiteral("tubeAId"), -1);
            const int tubeB = parseTubeIdFromBag(bag, QStringLiteral("tubeBId"), -1);
            const double legMm = bag.lengthOr(QStringLiteral("legLengthMm"), 80.0);
            const double thickMm = bag.lengthOr(QStringLiteral("thicknessMm"), 4.0);
            const double gapMm = bag.lengthOr(QStringLiteral("weldGapMm"), 1.0);
            const double holeMm = bag.lengthOr(QStringLiteral("lighteningHoleDiaMm"), 0.0);
            const double chamferMm = bag.lengthOr(QStringLiteral("chamferNoseMm"), 0.0);
            const bool addTab = bag.boolOr(QStringLiteral("applyTabSlot"), false);
            const int tabTarget = parseTabTargetModeIndex(bag.stringOr(QStringLiteral("tabTargetMode"), QStringLiteral("TubeA")));
            const double tabW = bag.lengthOr(QStringLiteral("tabWidthMm"), 20.0);
            const double tabClr = bag.lengthOr(QStringLiteral("fitClearanceMm"), 0.10);
            const bool flipA = bag.boolOr(QStringLiteral("flipLegA"), false);
            const bool flipB = bag.boolOr(QStringLiteral("flipLegB"), false);

            if (ctx.undoStack && ctx.undoStack->canUndo()) ctx.undoStack->undo();
            if (ctx.fusionShell && ctx.fusionShell->ribbonBar()) {
                ctx.fusionShell->ribbonBar()->setActiveTab(App::WorkflowTab::TubeFrame);
            }
            if (!ctx.tubeFrameCtrl->activateTool(QStringLiteral("tube.corner_gusset"))) return false;
            if (auto* tool = dynamic_cast<App::CornerGussetTool*>(ctx.tubeFrameCtrl->coordinator()->activeTool())) {
                tool->prefillForTune(tubeA, tubeB, legMm, thickMm, gapMm, holeMm, chamferMm,
                                     addTab, tabTarget, tabW, tabClr, flipA, flipB);
                ctx.tubeFrameCtrl->rebindActiveToolCard();
                return true;
            }
            return false;
        }

        if (dt == QLatin1String("tube.tab_and_slot")) {
            // D4: Cleanly undo AI commit, then open prefilled Tab & Slot card
            const auto& bag = lastDomainOp->params;
            const int plateId = bag.objectRefOr(QStringLiteral("plateBodyId"), bag.intOr(QStringLiteral("plateBodyId"), -1));
            const int recvTubeId = parseTubeIdFromBag(bag, QStringLiteral("receiverTubeId"), -1);
            const int recvBodyId = bag.objectRefOr(QStringLiteral("receiverBodyId"), bag.intOr(QStringLiteral("receiverBodyId"), -1));
            const bool isTube = (recvTubeId > 0);
            const int recvId = isTube ? recvTubeId : recvBodyId;
            const int tabCount = bag.intOr(QStringLiteral("tabCount"), 2);
            const double tabW = bag.lengthOr(QStringLiteral("tabWidthMm"), 18.0);
            const double tabD = bag.lengthOr(QStringLiteral("tabDepthMm"), 3.0);
            const double clr = bag.lengthOr(QStringLiteral("fitClearanceMm"), 0.10);
            const double inset = bag.lengthOr(QStringLiteral("endInsetMm"), 8.0);

            if (ctx.undoStack && ctx.undoStack->canUndo()) ctx.undoStack->undo();
            if (ctx.fusionShell && ctx.fusionShell->ribbonBar()) {
                ctx.fusionShell->ribbonBar()->setActiveTab(App::WorkflowTab::TubeFrame);
            }
            if (!ctx.tubeFrameCtrl->activateTool(QStringLiteral("tube.tab_and_slot"))) return false;
            if (auto* tool = dynamic_cast<App::TubeTabAndSlotTool*>(ctx.tubeFrameCtrl->coordinator()->activeTool())) {
                tool->prefillForTune(plateId, isTube, recvId, tabCount, tabW, tabD, clr, inset);
                ctx.tubeFrameCtrl->rebindActiveToolCard();
                return true;
            }
            return false;
        }
    }

    if (lastDomainOp && lastDomainOp->domainTypeId.startsWith(QLatin1String("surface.")) && ctx.historyCtrl) {
        int editFid = createdFeatureId;
        if (editFid <= 0) {
            editFid = lastDomainOp->params.objectRefOr(
                QStringLiteral("featureId"),
                lastDomainOp->params.objectRefOr(
                    QStringLiteral("targetFeatureId"),
                    lastDomainOp->params.intOr(QStringLiteral("assignedFeatureId"), -1)));
        }
        if (editFid > 0) {
            ctx.historyCtrl->openEditFeatureCard(editFid);
            return true;
        }
    }

    if (createdFeatureId > 0 && ctx.historyCtrl) {
        if (ctx.fusionShell && ctx.fusionShell->ribbonBar()) {
            ctx.fusionShell->ribbonBar()->setActiveTab(App::WorkflowTab::Solid3D);
        }
        ctx.historyCtrl->openEditFeatureCard(createdFeatureId);
        return true;
    }
    return false;
#else
    Q_UNUSED(ctx); Q_UNUSED(createdFeatureId); Q_UNUSED(createdTubeMemberIds); Q_UNUSED(executedTx);
    return false;
#endif
}

std::vector<Workspace::ActiveSelectionHint> buildSurfaceLiveContextHints(
    const Workspace::CadWorkspaceDocument& ws,
    int preferredFeatureId)
{
    std::vector<Workspace::ActiveSelectionHint> hints;
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    const auto& doc = ws.partDocument();
    const auto& reg = doc.bodyRegistry();
    const Model::SubDSurfaceFeature* primary = nullptr;
    if (preferredFeatureId > 0) {
        primary = resolveUpstreamSubDFeature(doc.feature(preferredFeatureId));
        if (!primary) {
            if (const auto* br = reg.findBody(preferredFeatureId)) {
                primary = resolveUpstreamSubDFeature(doc.feature(br->sourceFeatureId));
            }
        }
    }
    if (!primary) {
        const auto feats = doc.features();
        for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
            if (const auto* sf = dynamic_cast<const Model::SubDSurfaceFeature*>(*it)) {
                if (!sf->isSuppressed() && !doc.isFeatureRolledBack(sf->id())) { primary = sf; break; }
            }
        }
    }
    if (!primary) return hints;

    Eigen::Vector3d centroid = Eigen::Vector3d::Zero();
    if (!primary->cage().vertices().empty()) {
        for (const auto& v : primary->cage().vertices()) centroid += v;
        centroid /= static_cast<double>(primary->cage().vertices().size());
    }
    const auto* activeBody = reg.findActiveBodyByFeature(primary->id());
    const QString handle = activeBody
        ? QStringLiteral("B%1").arg(activeBody->bodyId)
        : QStringLiteral("Feature_%1").arg(primary->id());
    const bool isShell = primary->isOpenShell() ||
                         (activeBody && activeBody->kind == Model::BodyKind::SurfaceShell);
    hints.push_back(Workspace::ActiveSelectionHint{
        handle,
        isShell ? QStringLiteral("SurfaceShell") : QStringLiteral("SubDSurfaceFeature"),
        centroid
    });

    for (const auto& kr : primary->keepOutRefs()) {
        if (!kr.enabled || hints.size() >= 7) continue;
        const QString kh = (kr.sourceObjectId < 0)
            ? QStringLiteral("KeepOut:Scan(%1mm)").arg(kr.minClearanceMm, 0, 'f', 1)
            : QStringLiteral("KeepOut:%1(%2mm)")
                  .arg(kr.label.isEmpty() ? QStringLiteral("Obj_%1").arg(kr.sourceObjectId) : kr.label)
                  .arg(kr.minClearanceMm, 0, 'f', 1);
        hints.push_back(Workspace::ActiveSelectionHint{kh, QStringLiteral("KeepOutRef"), centroid});
    }
    if (primary->wheelArchParams().has_value() && hints.size() < 8) {
        const auto& wp = *primary->wheelArchParams();
        hints.push_back(Workspace::ActiveSelectionHint{
            QStringLiteral("KeepOut:WheelArches(OD%1_Steer%2)")
                .arg(wp.tireOdMm, 0, 'f', 0).arg(wp.frontSteerDeg, 0, 'f', 0),
            QStringLiteral("WheelArchKeepOut"),
            wp.chassisOrigin
        });
    }
#else
    Q_UNUSED(ws); Q_UNUSED(preferredFeatureId);
#endif
    return hints;
}

void syncSurfaceLiveContextToCopilot(
    const Workspace::CadWorkspaceDocument& ws,
    SpatialCopilotController* copilot,
    int preferredFeatureId)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!copilot) return;
    const auto surfHints = buildSurfaceLiveContextHints(ws, preferredFeatureId);
    if (!surfHints.empty()) {
        copilot->setActiveSelectionHints(surfHints);
    }
    copilot->refreshContextIndicators();
#else
    Q_UNUSED(ws); Q_UNUSED(copilot); Q_UNUSED(preferredFeatureId);
#endif
}

void installCopilotViewportProbeFilter(
    VTKViewerWidget* vtk,
    SketchSessionController* sketchSession,
    Workspace::CadWorkspaceDocument* ws,
    SpatialCopilotController* copilot)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!vtk || !ws || !copilot) return;
    class CopilotViewportProbeFilter final : public QObject {
    public:
        VTKViewerWidget* vtk = nullptr;
        SketchSessionController* ss = nullptr;
        Workspace::CadWorkspaceDocument* ws = nullptr;
        SpatialCopilotController* cop = nullptr;
        QPoint pressPos;
        explicit CopilotViewportProbeFilter(QObject* p) : QObject(p) {}

        bool eventFilter(QObject*, QEvent* e) override
        {
            if (!e || !vtk || !ws || !cop) return false;
            if (e->type() == QEvent::MouseButtonPress) {
                const auto* me = static_cast<const QMouseEvent*>(e);
                if (me->button() == Qt::LeftButton) pressPos = me->position().toPoint();
                return false;
            }
            if (e->type() != QEvent::MouseButtonRelease) return false;
            const auto* me = static_cast<const QMouseEvent*>(e);
            if (me->button() != Qt::LeftButton || (me->position().toPoint() - pressPos).manhattanLength() > 4) return false;
            if (ss && ss->currentSketch() != nullptr) return false;

            vtkRenderer* ren = vtk->getRenderer();
            if (!ren || vtk->height() <= 0) return false;
            const double dpr = vtk->devicePixelRatioF();
            const double vx = me->position().x() * dpr;
            const double vy = (vtk->height() - 1.0 - me->position().y()) * dpr;
            ren->SetDisplayPoint(vx, vy, 0.0); ren->DisplayToWorld(); double nw[4]{}; ren->GetWorldPoint(nw);
            ren->SetDisplayPoint(vx, vy, 1.0); ren->DisplayToWorld(); double fw[4]{}; ren->GetWorldPoint(fw);
            if (std::abs(nw[3]) < 1e-9 || std::abs(fw[3]) < 1e-9) return false;
            const Eigen::Vector3d rayO(nw[0] / nw[3], nw[1] / nw[3], nw[2] / nw[3]);
            const Eigen::Vector3d diff = Eigen::Vector3d(fw[0] / fw[3], fw[1] / fw[3], fw[2] / fw[3]) - rayO;
            if (!diff.allFinite() || diff.norm() <= 1e-9) return false;
            const Eigen::Vector3d rayD = diff.normalized();

            if (const auto picked = pickCopilotViewportEntity(*ws, rayO, rayD, 3.0); picked.has_value()) {
                const bool ctrlHeld = (me->modifiers() & Qt::ControlModifier) != 0;
                const auto cur = cop->ipcBridge() ? cop->ipcBridge()->activeUserSelection()
                                                  : std::vector<Workspace::ActiveSelectionHint>{};
                auto merged = mergeCopilotSelectionHints(cur, *picked, ctrlHeld, 8);
                if (picked->handle.startsWith(QLatin1Char('B'))) {
                    const int dotPos = picked->handle.indexOf(QLatin1Char('.'));
                    const int bid = picked->handle.mid(1, dotPos > 1 ? dotPos - 1 : -1).toInt();
                    if (const auto* body = ws->partDocument().bodyRegistry().findBody(bid)) {
                        const auto* upSubD = resolveUpstreamSubDFeature(ws->partDocument().feature(body->sourceFeatureId));
                        if (body->kind == Model::BodyKind::SurfaceShell || upSubD != nullptr) {
                            const int ctxFid = upSubD ? upSubD->id() : body->sourceFeatureId;
                            for (const auto& sh : buildSurfaceLiveContextHints(*ws, ctxFid)) {
                                merged = mergeCopilotSelectionHints(merged, sh, true, 8);
                            }
                        }
                    }
                }
                cop->setActiveSelectionHints(std::move(merged));
            }

            if (cop->level() >= Workspace::CopilotLevel::L1_SilentAssist && ws->scanBvh() && !ws->scanBvh()->empty()) {
                Eigen::Vector3d rawO, rawD;
                if (ws->scanState().transform.worldRayToRaw(rayO, rayD, rawO, rawD)) {
                    Scan::RayHit hit;
                    if (ws->scanBvh()->raycast(rawO, rawD, hit)) {
                        cop->probeScanBoltSuggestion(ws->scanState().transform.rawToWorld(hit.position), 15.0);
                    }
                }
            }
            return false;
        }
    };
    auto* pf = new CopilotViewportProbeFilter(copilot);
    pf->vtk = vtk; pf->ss = sketchSession; pf->ws = ws; pf->cop = copilot;
    vtk->installEventFilter(pf);
#else
    Q_UNUSED(vtk); Q_UNUSED(sketchSession); Q_UNUSED(ws); Q_UNUSED(copilot);
#endif
}

} // namespace TubeCAD::AppShell
