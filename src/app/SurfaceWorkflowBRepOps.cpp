// src/app/SurfaceWorkflowBRepOps.cpp
// Companion implementation for INS-SF-04/F03..F05 (Overbuild & Trim, Split Panels + Gap, Hero #17 Fairing Boss)
#include "SurfaceWorkflowController.h"

#include "FusionShellController.h"
#include "ParametricHistoryController.h"
#include "SolidToolController.h"
#include "SurfaceSubDController.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Shell/ModernHeaderBar.h>
#include <surface/SurfaceFitAndBRepTools.h>
#include <surface/SurfaceToolSession.h>

#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <QUndoCommand>
#include <QUndoStack>
#include <QWidget>

namespace TubeCAD::AppShell {
namespace {

class CommitPrecomputedSurfaceFeatureCommand final : public QUndoCommand {
public:
    CommitPrecomputedSurfaceFeatureCommand(
        TubeCAD::Model::PartDocument* doc,
        std::unique_ptr<TubeCAD::Model::IFeature> feat,
        const QString& label)
        : QUndoCommand(label)
        , m_doc(doc)
        , m_featureId(feat ? feat->id() : -1)
        , m_pending(std::move(feat))
    {}

    void redo() override
    {
        if (!m_doc) return;
        if (m_pending) m_doc->addFeature(std::move(m_pending));
        else if (m_detached.feature) m_doc->restoreDetachedFeature(std::move(m_detached));
        m_doc->recompute();
    }

    void undo() override
    {
        if (!m_doc || m_featureId < 0) return;
        m_detached = m_doc->detachFeatureForUndo(m_featureId);
        m_doc->recompute();
    }

private:
    QPointer<TubeCAD::Model::PartDocument> m_doc;
    int m_featureId = -1;
    std::unique_ptr<TubeCAD::Model::IFeature> m_pending;
    TubeCAD::Model::DetachedFeatureRecord m_detached;
};

} // namespace

TubeCAD::Model::IFeature* SurfaceWorkflowController::findLatestSurfaceTargetFeature() const
{
    if (!m_partDoc) return nullptr;
    const auto feats = m_partDoc->features();
    for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
        if (*it && (*it)->hasShape() && !(*it)->isSuppressed()) {
            if (dynamic_cast<TubeCAD::Model::SubDSurfaceFeature*>(*it) ||
                dynamic_cast<TubeCAD::Model::SurfaceTrimFeature*>(*it) ||
                dynamic_cast<TubeCAD::Model::SplitPanelsFeature*>(*it)) {
                return *it;
            }
        }
    }
    for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
        if (*it && (*it)->hasShape() && !(*it)->isSuppressed()) return *it;
    }
    return nullptr;
}

TubeCAD::Model::Sketch* SurfaceWorkflowController::findLatest2DSketch() const
{
    if (!m_partDoc) return nullptr;
    const auto sketches = m_partDoc->sketches();
    return sketches.empty() ? nullptr : sketches.back();
}

int SurfaceWorkflowController::countShapeFaces(const TopoDS_Shape& shape, bool* outIsSolid) const
{
    if (shape.IsNull()) {
        if (outIsSolid) *outIsSolid = false;
        return 0;
    }
    if (outIsSolid) {
        TopExp_Explorer sExp(shape, TopAbs_SOLID);
        *outIsSolid = sExp.More();
    }
    int count = 0;
    for (TopExp_Explorer fExp(shape, TopAbs_FACE); fExp.More(); fExp.Next()) {
        ++count;
    }
    return count;
}

void SurfaceWorkflowController::openOverbuildTrimCard()
{
    hideAllWorkflowCards();
    hideViewportBreadcrumb();
    TubeCAD::Model::IFeature* target = findLatestSurfaceTargetFeature();
    bool isSolid = false;
    const int faceCount = target ? countShapeFaces(target->shape(), &isSolid) : 0;
    if (m_workflowCards) m_workflowCards->showOverbuildTrimCard(faceCount, isSolid);
    updateStatus(QStringLiteral("Overbuild & Trim opened (%1 target faces · P5 Tier-4 Worker %2).")
                     .arg(faceCount)
                     .arg(SurfaceTrimSplitWorker::shouldRunAsync(faceCount, isSolid) ? QStringLiteral("AUTO") : QStringLiteral("sync")));
}

void SurfaceWorkflowController::onApplyOverbuildTrim(int projModeIdx, int trimActionIdx)
{
    if (!m_subDCtrl || !m_subDCtrl->session() || !m_partDoc) return;
    TubeCAD::Model::IFeature* target = findLatestSurfaceTargetFeature();
    TubeCAD::Model::Sketch* sketch = findLatest2DSketch();
    if (!target || !sketch) {
        updateStatus(QStringLiteral("Overbuild & Trim requires an active Surface/Solid body and a 2D Trim Sketch."));
        return;
    }

    bool isSolid = false;
    const int faces = countShapeFaces(target->shape(), &isSolid);
    SurfaceBRep::ProjectionPlaneFrame frame;
    std::vector<SurfaceBRep::SketchCurve2D> curves;
    if (SurfaceTrimSplitWorker::shouldRunAsync(faces, isSolid) &&
        TubeCAD::Model::SurfaceTrimFeature::extractProjectionCurvesFromSketch(*sketch, frame, curves)) {
        // Fast < 50 ms strip preview before launching Tier-4 worker
        if (m_analysisOverlay) {
            m_analysisOverlay->setSplitStripPreview(
                SurfaceTrimSplitWorker::buildFastSplitStripPreview(frame, curves, 0.5));
        }
        SurfaceBRep::TrimBySketchOptions opts;
        opts.plane = frame;
        opts.curves = curves;
        opts.projectionMode = static_cast<SurfaceBRep::ProjectionDirectionMode>(projModeIdx);
        opts.trimAction = (trimActionIdx == 1)
            ? SurfaceBRep::TrimActionMode::RemoveSelected
            : SurfaceBRep::TrimActionMode::KeepSelected;
        m_pendingTrimTargetId = target->id();
        m_pendingTrimSketchId = sketch->id();
        m_pendingTrimProjMode = projModeIdx;
        m_pendingTrimAction = trimActionIdx;
        m_trimSplitWorker->startTrim(target->shape(), opts);
        return;
    }

    auto sess = m_subDCtrl->session();
    TubeCAD::App::SurfaceOverbuildTrimTool tool(sess);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("targetFeatureId"), target->id());
    tool.onPropertyChanged(QStringLiteral("sketchId"), sketch->id());
    tool.onPropertyChanged(QStringLiteral("projectionMode"), projModeIdx);
    tool.onPropertyChanged(QStringLiteral("trimAction"), trimActionIdx);
    auto cmd = tool.commit();
    if (cmd) {
        if (m_undoStack) m_undoStack->push(cmd.release());
        else cmd->redo();
        refreshPartViews();
        if (m_analysisOverlay) {
            m_analysisOverlay->clearOpenEndpointMarkers();
            if (auto* trimFeat = dynamic_cast<TubeCAD::Model::SurfaceTrimFeature*>(findLatestSurfaceTargetFeature())) {
                if (!trimFeat->openEndpointLocations3D().empty()) {
                    m_analysisOverlay->setOpenEndpointMarkers(trimFeat->openEndpointLocations3D());
                }
            }
        }
        updateStatus(tool.liveMetricText());
    } else {
        if (m_analysisOverlay && !tool.lastOpenEndpointLocations3D().empty()) {
            m_analysisOverlay->setOpenEndpointMarkers(tool.lastOpenEndpointLocations3D());
        }
        updateStatus(tool.liveMetricText());
    }
}

void SurfaceWorkflowController::onAsyncTrimFinished(uint64_t genId, const SurfaceBRep::TrimBySketchResult& res)
{
    if (genId > 0 && m_trimSplitWorker && genId != m_trimSplitWorker->currentGenerationId()) return;
    if (m_header) m_header->setSubDProgress(false);
    if (m_workflowCards) m_workflowCards->setTrimWorkerProgress(false);
    if (m_analysisOverlay) m_analysisOverlay->clearSplitStripPreview();

    if (!res.ok) {
        if (m_analysisOverlay && !res.openEndpointLocations3D.empty()) {
            m_analysisOverlay->setOpenEndpointMarkers(res.openEndpointLocations3D);
        }
        updateStatus(QStringLiteral("Overbuild & Trim failed [%1]: %2")
                         .arg(QString::fromStdString(res.errorCode), QString::fromStdString(res.errorMessage)));
        return;
    }

    // Zero-recompute commit: attach worker's already-built TrimBySketchResult directly to SurfaceTrimFeature
    if (m_partDoc && m_pendingTrimTargetId > 0 && m_pendingTrimSketchId > 0) {
        auto* target = m_partDoc->feature(m_pendingTrimTargetId);
        auto* sketch = m_partDoc->sketch(m_pendingTrimSketchId);
        if (target && sketch) {
            const int newId = m_partDoc->nextObjectId();
            auto feat = std::make_unique<TubeCAD::Model::SurfaceTrimFeature>(newId);
            feat->setName(QStringLiteral("SurfaceTrim%1").arg(newId));
            feat->setTargetBody(target);
            feat->setTrimSketch(sketch);
            feat->setProjectionMode(static_cast<SurfaceBRep::ProjectionDirectionMode>(m_pendingTrimProjMode));
            feat->setTrimAction(m_pendingTrimAction == 1
                                    ? SurfaceBRep::TrimActionMode::RemoveSelected
                                    : SurfaceBRep::TrimActionMode::KeepSelected);
            feat->applyPrecomputedResult(res);
            auto cmd = std::make_unique<CommitPrecomputedSurfaceFeatureCommand>(
                m_partDoc, std::move(feat), QStringLiteral("Overbuild & Trim"));
            if (m_undoStack) m_undoStack->push(cmd.release());
            else cmd->redo();
            refreshPartViews();
        }
    }
    updateStatus(QStringLiteral("Tier-4 Async Overbuild & Trim committed (%1 kept piece(s), 0 ms UI recompute).").arg(res.keptPieceCount));
}

void SurfaceWorkflowController::openSplitPanelsCard()
{
    hideAllWorkflowCards();
    hideViewportBreadcrumb();
    if (!m_splitCard) return;
    if (m_viewportHost) m_splitCard->repositionInParent(m_viewportHost->rect());
    m_splitCard->clearDiagnosticError();

    // Preload existing SplitPanelsFeature panels if present
    if (m_partDoc) {
        const auto feats = m_partDoc->features();
        for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
            if (auto* sp = dynamic_cast<TubeCAD::Model::SplitPanelsFeature*>(*it)) {
                m_lastSplitFeatureId = sp->id();
                m_lastSplitPanels = sp->panels();
                SurfaceBRep::SplitPanelsResult view;
                view.ok = sp->isValid();
                view.panels = sp->panels();
                view.measuredGapMinMm = sp->measuredGapMinMm();
                view.measuredGapMaxMm = sp->measuredGapMaxMm();
                populateSplitPanelCardFromResult(view);
                break;
            }
        }
    }
    m_splitCard->show();
    m_splitCard->raise();
    updateStatus(QStringLiteral("Split Panels + Gap (3-5 mm) opened with dynamic panelUid table."));
}

void SurfaceWorkflowController::onApplySplitPanels(double gapMm, int cornerJoinStyleIdx)
{
    if (!m_subDCtrl || !m_subDCtrl->session() || !m_partDoc) return;
    TubeCAD::Model::IFeature* target = findLatestSurfaceTargetFeature();
    TubeCAD::Model::Sketch* sketch = findLatest2DSketch();
    if (!target || !sketch) {
        if (m_splitCard) {
            m_splitCard->setDiagnosticError(
                QStringLiteral("ERR_SPLIT_INPUT_MISSING"),
                QStringLiteral("Select/build a Surface or Solid body and a 2D Split Sketch first."));
        }
        return;
    }

    bool isSolid = false;
    const int faces = countShapeFaces(target->shape(), &isSolid);
    SurfaceBRep::ProjectionPlaneFrame frame;
    std::vector<SurfaceBRep::SketchCurve2D> curves;
    if (SurfaceTrimSplitWorker::shouldRunAsync(faces, isSolid) &&
        TubeCAD::Model::SurfaceTrimFeature::extractProjectionCurvesFromSketch(*sketch, frame, curves)) {
        if (m_analysisOverlay) {
            m_analysisOverlay->setSplitStripPreview(
                SurfaceTrimSplitWorker::buildFastSplitStripPreview(frame, curves, gapMm));
        }
        SurfaceBRep::SplitPanelsOptions opts;
        opts.plane = frame;
        opts.splitCurves = curves;
        opts.panelGapMm = gapMm;
        opts.cornerJoinStyle = (cornerJoinStyleIdx == 1)
            ? SurfaceBRep::CornerJoinStyle::Miter
            : SurfaceBRep::CornerJoinStyle::Round;
        m_pendingTrimTargetId = target->id();
        m_pendingTrimSketchId = sketch->id();
        m_pendingSplitGapMm = gapMm;
        m_pendingSplitCornerJoin = cornerJoinStyleIdx;
        m_trimSplitWorker->startSplit(target->shape(), opts);
        return;
    }

    auto sess = m_subDCtrl->session();
    TubeCAD::App::SurfaceSplitPanelsTool tool(sess);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("targetFeatureId"), target->id());
    tool.onPropertyChanged(QStringLiteral("sketchId"), sketch->id());
    tool.onPropertyChanged(QStringLiteral("panelGapMm"), gapMm);
    tool.onPropertyChanged(QStringLiteral("cornerJoinStyle"), cornerJoinStyleIdx);
    auto cmd = tool.commit();
    if (cmd) {
        if (m_undoStack) m_undoStack->push(cmd.release());
        else cmd->redo();
        refreshPartViews();
        const auto feats = m_partDoc->features();
        for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
            if (auto* sp = dynamic_cast<TubeCAD::Model::SplitPanelsFeature*>(*it)) {
                m_lastSplitFeatureId = sp->id();
                SurfaceBRep::SplitPanelsResult res;
                res.ok = sp->isValid();
                res.panels = sp->panels();
                res.measuredGapMinMm = sp->measuredGapMinMm();
                res.measuredGapMaxMm = sp->measuredGapMaxMm();
                res.openEndpointLocations3D = sp->openEndpointLocations3D();
                res.errorCode = sp->diagnosticCode().toStdString();
                res.errorMessage = sp->errorMessage().toStdString();
                onAsyncSplitFinished(0, res);
                break;
            }
        }
    } else {
        if (m_analysisOverlay && !tool.lastOpenEndpointLocations3D().empty()) {
            m_analysisOverlay->setOpenEndpointMarkers(tool.lastOpenEndpointLocations3D());
        }
        if (m_splitCard) {
            const QString code = tool.lastDiagnosticCode().isEmpty()
                ? QStringLiteral("ERR_SPLIT_FAILED")
                : tool.lastDiagnosticCode();
            m_splitCard->setDiagnosticError(code, tool.liveMetricText());
        }
        updateStatus(tool.liveMetricText());
    }
}

void SurfaceWorkflowController::onAsyncSplitFinished(uint64_t genId, const SurfaceBRep::SplitPanelsResult& res)
{
    if (genId > 0 && m_trimSplitWorker && genId != m_trimSplitWorker->currentGenerationId()) return;
    if (m_header) m_header->setSubDProgress(false);
    if (m_splitCard) m_splitCard->setWorkerProgress(false);
    if (m_analysisOverlay) m_analysisOverlay->clearSplitStripPreview();

    if (!res.ok) {
        if (m_analysisOverlay && !res.openEndpointLocations3D.empty()) {
            m_analysisOverlay->setOpenEndpointMarkers(res.openEndpointLocations3D);
        }
        if (m_splitCard) {
            m_splitCard->setDiagnosticError(
                QString::fromStdString(res.errorCode.empty() ? "ERR_SPLIT_CURVE_INCOMPLETE" : res.errorCode),
                QString::fromStdString(res.errorMessage));
        }
        updateStatus(QStringLiteral("Split Panels failed [%1]: %2")
                         .arg(QString::fromStdString(res.errorCode), QString::fromStdString(res.errorMessage)));
        return;
    }

    // Zero-recompute commit: attach worker's already-built SplitPanelsResult directly to SplitPanelsFeature
    if (genId > 0 && m_partDoc && m_pendingTrimTargetId > 0 && m_pendingTrimSketchId > 0) {
        auto* target = m_partDoc->feature(m_pendingTrimTargetId);
        auto* sketch = m_partDoc->sketch(m_pendingTrimSketchId);
        if (target && sketch) {
            const int newId = m_partDoc->nextObjectId();
            auto feat = std::make_unique<TubeCAD::Model::SplitPanelsFeature>(newId);
            feat->setName(QStringLiteral("SplitPanels%1").arg(newId));
            feat->setTargetBody(target);
            feat->setSplitSketch(sketch);
            feat->setPanelGapMm(m_pendingSplitGapMm);
            feat->setCornerJoinStyle(m_pendingSplitCornerJoin == 1
                                         ? SurfaceBRep::CornerJoinStyle::Miter
                                         : SurfaceBRep::CornerJoinStyle::Round);
            feat->applyPrecomputedResult(res);
            m_lastSplitFeatureId = newId;
            auto cmd = std::make_unique<CommitPrecomputedSurfaceFeatureCommand>(
                m_partDoc, std::move(feat), QStringLiteral("Split Panels"));
            if (m_undoStack) m_undoStack->push(cmd.release());
            else cmd->redo();
            refreshPartViews();
        }
    }

    if (m_analysisOverlay) {
        m_analysisOverlay->clearOpenEndpointMarkers();
        m_analysisOverlay->setSplitPanelsShapes(res.panels, 0);
    }
    m_lastSplitPanels = res.panels;
    populateSplitPanelCardFromResult(res);
    updateStatus(QStringLiteral("Split Panels succeeded: %1 dynamic panels (Gap %2..%3 mm).")
                     .arg(res.panels.size())
                     .arg(res.measuredGapMinMm, 0, 'f', 2)
                     .arg(res.measuredGapMaxMm, 0, 'f', 2));
}

void SurfaceWorkflowController::populateSplitPanelCardFromResult(const SurfaceBRep::SplitPanelsResult& res)
{
    if (!m_splitCard) return;
    auto* splitFeat = (m_partDoc && m_lastSplitFeatureId > 0)
        ? dynamic_cast<TubeCAD::Model::SplitPanelsFeature*>(m_partDoc->feature(m_lastSplitFeatureId))
        : nullptr;
    std::vector<TubeCAD::UI::SurfacePanelRowInfo> rows;
    rows.reserve(res.panels.size());
    for (const auto& p : res.panels) {
        TubeCAD::UI::SurfacePanelRowInfo r;
        r.panelUid = p.panelUid;
        QString nm = m_panelNames.value(p.panelUid);
        if (nm.isEmpty() && splitFeat) nm = splitFeat->panelCustomName(p.panelUid);
        r.name = nm.isEmpty() ? QStringLiteral("Panel_%1").arg(p.panelUid) : nm;
        r.faceCount = (p.faceCount > 0) ? p.faceCount : countShapeFaces(p.shape);
        r.surfaceAreaMm2 = p.surfaceAreaMm2;
        r.measuredGapMm = (res.measuredGapMinMm > 0.0) ? res.measuredGapMinMm : m_splitCard->gapMm();
        rows.push_back(std::move(r));
    }
    m_splitCard->setPanels(rows, res.measuredGapMinMm, res.measuredGapMaxMm);
}

void SurfaceWorkflowController::onPanelSelected(uint64_t panelUid)
{
    if (m_analysisOverlay && !m_lastSplitPanels.empty()) {
        m_analysisOverlay->setSplitPanelsShapes(m_lastSplitPanels, panelUid);
    }
    updateStatus(QStringLiteral("Selected Split Panel #%1 in 3D viewport.").arg(panelUid));
}

void SurfaceWorkflowController::onPanelRenamed(uint64_t panelUid, const QString& newName)
{
    const QString trimmed = newName.trimmed();
    if (trimmed.isEmpty()) return;
    m_panelNames.insert(panelUid, trimmed);
    if (m_partDoc && m_lastSplitFeatureId > 0) {
        if (auto* sp = dynamic_cast<TubeCAD::Model::SplitPanelsFeature*>(m_partDoc->feature(m_lastSplitFeatureId))) {
            sp->setPanelCustomName(panelUid, trimmed);
            m_partDoc->setModified(true);
            m_partDoc->recompute(); // sp->isDirty() == false -> 0 ms OCCT; rebuilds BodyRegistry with new panel name
        }
        refreshPartViews();
    }
    updateStatus(QStringLiteral("Renamed Panel #%1 -> '%2'.").arg(panelUid).arg(trimmed));
}

void SurfaceWorkflowController::openFairingBossCard()
{
    hideAllWorkflowCards();
    hideViewportBreadcrumb();
    auto sess = m_subDCtrl ? m_subDCtrl->session() : nullptr;
    double tLocal = 2.50;
    if (sess) {
        TubeCAD::App::SurfaceFairingBossTool tool(sess);
        tLocal = tool.detectedLocalThicknessMm();
    }
    if (m_workflowCards) {
        m_workflowCards->showFairingBossCard(tLocal, 0.40, 1.5, true);
    }
    updateStatus(QStringLiteral("Hero #17 Up-to-Fairing Boss opened (t_local = %1 mm · OuterSkinUntouched LOCKED).").arg(tLocal, 0, 'f', 2));
}

void SurfaceWorkflowController::onApplyFairingBoss(double embedMm, double draftDeg)
{
    if (!m_subDCtrl || !m_subDCtrl->session() || !m_partDoc) return;
    auto sess = m_subDCtrl->session();
    TubeCAD::App::SurfaceFairingBossTool tool(sess);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    if (auto* target = findLatestSurfaceTargetFeature()) {
        tool.onPropertyChanged(QStringLiteral("targetFeatureId"), target->id());
    }
    if (auto* sketch = findLatest2DSketch()) {
        tool.onPropertyChanged(QStringLiteral("sketchId"), sketch->id());
    }
    tool.onPropertyChanged(QStringLiteral("embedMm"), embedMm);
    tool.onPropertyChanged(QStringLiteral("draftAngleDeg"), draftDeg);

    const auto val = tool.validate();
    if (!val.valid) {
        const QString msg = val.diagnostics.empty()
            ? QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN")
            : QStringLiteral("%1: %2").arg(val.diagnostics.front().code, val.diagnostics.front().message);
        if (m_workflowCards) m_workflowCards->updateFairingBossStatus(false, msg);
        updateStatus(msg);
        return;
    }

    auto cmd = tool.commit();
    if (cmd) {
        if (m_undoStack) m_undoStack->push(cmd.release());
        else cmd->redo();
        refreshPartViews();
        const auto feats = m_partDoc->features();
        bool safe = true;
        QString msg = tool.liveMetricText();
        for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
            if (auto* ex = dynamic_cast<TubeCAD::Model::ExtrudeFeature*>(*it)) {
                if (ex->diagnosticCode() == QLatin1String("ERR_BOSS_BREACHED_OUTER_SKIN")) {
                    safe = false;
                    msg = QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN: %1").arg(ex->errorMessage());
                }
                break;
            }
        }
        if (m_workflowCards) m_workflowCards->updateFairingBossStatus(safe, msg);
        updateStatus(msg);
    } else {
        if (m_workflowCards) m_workflowCards->updateFairingBossStatus(false, tool.liveMetricText());
        updateStatus(tool.liveMetricText());
    }
}

} // namespace TubeCAD::AppShell
