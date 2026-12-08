// src/app/SurfaceWave2ControllerOps.cpp
// Companion operations for SurfaceWave2Controller:
//  - SF-28 G2 Curvature Match & SubD3DCurveFeature extraction (+ QUndoCommand & overlay sync)
//  - SF-24 Multi-Res L2 Local-Frame Darboux LOD Bake & Clear
//  - SF-31 Power Shell 5.0 Variable-t / Open Faces / Auto-Relief
#include "SurfaceWave2Controller.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SurfaceBRep/OcctCadG2CurvatureMatcher.h>
#include <TubeCAD/SurfaceBRep/OcctSubD3DCurveExtractor.h>
#include <TubeCAD/UI/Shell/ModernHeaderBar.h>
#include <surface/SurfaceToolSession.h>
#include <surface/SurfaceWave2Tools.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRep_Tool.hxx>
#include <Precision.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>

#include <QUndoCommand>
#include <QUndoStack>

#include <algorithm>
#include <limits>
#include <map>
#include <unordered_map>
#include <unordered_set>

namespace TubeCAD::AppShell {
namespace {

class CommitSubD3DCurveCommand final : public QUndoCommand {
public:
    CommitSubD3DCurveCommand(TubeCAD::Model::PartDocument* doc,
                             std::unique_ptr<TubeCAD::Model::SubD3DCurveFeature> feat,
                             std::function<void()> refreshCb)
        : QUndoCommand(QStringLiteral("Extract 3D Curve (%1)").arg(feat ? feat->name() : QStringLiteral("SubD3DCurve")))
        , m_doc(doc), m_featureId(feat ? feat->id() : -1)
        , m_pending(std::move(feat)), m_refreshCb(std::move(refreshCb)) {}

    void redo() override
    {
        if (!m_doc) return;
        if (m_pending) m_doc->addFeature(std::move(m_pending));
        else if (m_detached.feature) m_doc->restoreDetachedFeature(std::move(m_detached));
        m_doc->recompute();
        if (m_refreshCb) m_refreshCb();
    }

    void undo() override
    {
        if (!m_doc || m_featureId < 0) return;
        m_detached = m_doc->detachFeatureForUndo(m_featureId);
        m_doc->recompute();
        if (m_refreshCb) m_refreshCb();
    }

private:
    QPointer<TubeCAD::Model::PartDocument> m_doc;
    int m_featureId = -1;
    std::unique_ptr<TubeCAD::Model::SubD3DCurveFeature> m_pending;
    TubeCAD::Model::DetachedFeatureRecord m_detached;
    std::function<void()> m_refreshCb;
};

std::vector<int> extractBorderVertexChain(const SubDCore::SubDCage& cage, const std::vector<int>& preferred)
{
    std::map<std::pair<int, int>, int> edgeUse;
    for (const auto& f : cage.faces()) {
        for (size_t i = 0; i < f.size(); ++i) {
            const int a = f[i], b = f[(i + 1) % f.size()];
            edgeUse[{std::min(a, b), std::max(a, b)}]++;
        }
    }
    std::unordered_map<int, std::vector<int>> adj;
    for (const auto& [e, cnt] : edgeUse) {
        if (cnt == 1) { adj[e.first].push_back(e.second); adj[e.second].push_back(e.first); }
    }
    if (adj.empty()) return {};

    // If user explicitly selected >= 2 border vertices, walk ONLY within the selected border subset
    std::unordered_set<int> prefBorder;
    for (int vi : preferred) {
        if (adj.count(vi)) prefBorder.insert(vi);
    }
    const bool restrictToPref = (prefBorder.size() >= 2ULL);
    auto allowed = [&](int v) { return !restrictToPref || prefBorder.count(v) > 0; };

    int startV = -1;
    for (int vi : preferred) {
        if (!allowed(vi)) continue;
        int deg = 0;
        for (int nb : adj[vi]) { if (allowed(nb)) ++deg; }
        if (deg == 1) { startV = vi; break; }
        if (startV < 0) startV = vi;
    }
    if (startV < 0) {
        startV = adj.begin()->first;
        for (const auto& [v, nb] : adj) { if (nb.size() == 1ULL) { startV = v; break; } }
    }
    std::vector<int> chain;
    std::unordered_set<int> vis;
    int cur = startV;
    while (cur >= 0 && !vis.count(cur)) {
        vis.insert(cur);
        chain.push_back(cur);
        int nextV = -1;
        for (int nb : adj[cur]) { if (allowed(nb) && !vis.count(nb)) { nextV = nb; break; } }
        cur = nextV;
    }
    return chain;
}

std::vector<SubDCore::EdgePair> collectCurveEdges(const SubDCore::SubDCage& cage,
                                                  const std::vector<SubDCore::EdgePair>& selected)
{
    if (!selected.empty()) {
        std::unordered_set<uint64_t> validEdgeKeys;
        for (const auto& f : cage.faces()) {
            for (size_t i = 0; i < f.size(); ++i) {
                validEdgeKeys.insert(SubDCore::SubDCage::makeEdgeKey(f[i], f[(i + 1) % f.size()]));
            }
        }
        const int nv = static_cast<int>(cage.vertexCount());
        std::vector<SubDCore::EdgePair> filtered;
        for (const auto& e : selected) {
            if (e.first >= 0 && e.second >= 0 && e.first < nv && e.second < nv && e.first != e.second &&
                validEdgeKeys.count(SubDCore::SubDCage::makeEdgeKey(e.first, e.second))) {
                filtered.push_back(e);
            }
        }
        if (!filtered.empty()) return filtered;
    }
    const auto border = extractBorderVertexChain(cage, {});
    if (border.size() >= 2ULL) {
        std::vector<SubDCore::EdgePair> out;
        for (size_t i = 0; i + 1 < border.size(); ++i) out.emplace_back(border[i], border[i + 1]);
        return out;
    }
    std::vector<SubDCore::EdgePair> out;
    if (!cage.faces().empty()) {
        const auto& f = cage.faces().front();
        for (size_t i = 0; i < f.size(); ++i) out.emplace_back(f[i], f[(i + 1) % f.size()]);
    }
    return out;
}

bool findNearestCadEdgeAndFace(const Model::PartDocument* doc, int skipFeatureId,
                               const Eigen::Vector3d& queryPt, TopoDS_Edge& outEdge, TopoDS_Face& outFace)
{
    if (!doc) return false;
    double bestD2 = std::numeric_limits<double>::max();
    bool found = false;
    for (const auto& body : doc->bodyRegistry().activeBodies()) {
        if (body.shape.IsNull() || (skipFeatureId > 0 && body.sourceFeatureId == skipFeatureId)) continue;
        TopTools_IndexedDataMapOfShapeListOfShape edgeToFaces;
        TopExp::MapShapesAndAncestors(body.shape, TopAbs_EDGE, TopAbs_FACE, edgeToFaces);
        for (int ei = 1; ei <= edgeToFaces.Extent(); ++ei) {
            const TopoDS_Edge e = TopoDS::Edge(edgeToFaces.FindKey(ei));
            if (e.IsNull() || BRep_Tool::Degenerated(e)) continue;
            try {
                BRepAdaptor_Curve crv(e);
                const double u0 = crv.FirstParameter(), u1 = crv.LastParameter();
                if (Precision::IsInfinite(u0) || Precision::IsInfinite(u1) || !std::isfinite(u0) || !std::isfinite(u1)) continue;
                double edgeBestD2 = std::numeric_limits<double>::max();
                for (int si = 0; si <= 4; ++si) {
                    const double u = u0 + (u1 - u0) * (static_cast<double>(si) * 0.25);
                    const gp_Pnt p = crv.Value(u);
                    const double d2 = (Eigen::Vector3d(p.X(), p.Y(), p.Z()) - queryPt).squaredNorm();
                    if (d2 < edgeBestD2) edgeBestD2 = d2;
                }
                if (edgeBestD2 < bestD2) {
                    bestD2 = edgeBestD2;
                    outEdge = e;
                    const auto& fl = edgeToFaces.FindFromIndex(ei);
                    outFace = fl.IsEmpty() ? TopoDS_Face() : TopoDS::Face(fl.First());
                    found = true;
                }
            } catch (const Standard_Failure&) {
            }
        }
    }
    return found;
}

QString computeWave2SessionSha256(const TubeCAD::App::SurfaceToolSession& sess)
{
    TubeCAD::Model::SubDSurfaceFeature tmp(0);
    tmp.setCage(sess.activeCage);
    tmp.setSymmetryPlane(sess.liveSymmetryActive ? sess.symmetrySpec : std::nullopt);
    tmp.setThickenEnabled(sess.thickenEnabled);
    tmp.setThickenOptions(sess.thickenOptions);
    tmp.setConvertOptions(sess.convertOptions);
    tmp.setKeepOpenShell(sess.keepOpenShell);
    tmp.setWave2Ext(sess.wave2Ext);
    return tmp.computeCageSha256();
}

} // namespace

void SurfaceWave2Controller::onApplyG2CurvatureMatch(bool deleteAndKnit)
{
    Q_UNUSED(deleteAndKnit);
    const bool inEdit = !m_hooks.isInSubDEditMode || m_hooks.isInSubDEditMode();
    if (!inEdit || !m_hooks.session) return;
    dismissGhost();
    auto& sess = *m_hooks.session;
    std::vector<int> preferredVerts = sess.selectedVertices;
    if (preferredVerts.empty() && !sess.selectedEdges.empty()) {
        std::unordered_set<int> seen;
        for (const auto& e : sess.selectedEdges) {
            if (seen.insert(e.first).second) preferredVerts.push_back(e.first);
            if (seen.insert(e.second).second) preferredVerts.push_back(e.second);
        }
    }
    const auto chain = extractBorderVertexChain(sess.activeCage, preferredVerts);
    if (chain.size() < 2ULL) {
        const QString msg = QStringLiteral("ERR_G2_INVALID_INPUT: G2 Match requires an open Sub-D border.");
        if (m_hooks.modelingCards) m_hooks.modelingCards->setCadMatchStatus(msg, true);
        updateStatus(msg, QStringLiteral("ERR_G2_INVALID_INPUT"));
        return;
    }
    Eigen::Vector3d mid = Eigen::Vector3d::Zero();
    for (int vi : chain) mid += sess.activeCage.vertices()[static_cast<size_t>(vi)];
    mid /= static_cast<double>(chain.size());

    TopoDS_Edge targetEdge;
    TopoDS_Face targetFace;
    if (!findNearestCadEdgeAndFace(m_hooks.partDoc, sess.editingFeatureId, mid, targetEdge, targetFace)) {
        const QString msg = QStringLiteral("G2 Match: No active Solid/CAD body face in document to match.");
        if (m_hooks.modelingCards) m_hooks.modelingCards->setCadMatchStatus(msg, true);
        updateStatus(msg, QStringLiteral("ERR_G2_INVALID_INPUT"));
        return;
    }

    const auto res = SurfaceBRep::OcctCadG2CurvatureMatcher::matchBoundaryG2(
        sess.activeCage, chain, targetEdge, targetFace);
    sess.lastG2MatchResult = res;
    if (!res.ok) {
        const QString code = QString::fromStdString(res.diagnosticCode);
        const QString msg = QStringLiteral("%1: %2").arg(code, QString::fromStdString(res.errorMessage));
        if (m_hooks.modelingCards) m_hooks.modelingCards->setCadMatchStatus(msg, true);
        updateStatus(msg, code);
        return;
    }

    sess.pushLocalUndoSnapshot();
    sess.activeCage = res.matchedCage;
    sess.checkCageSelfIntersection();
    if (m_hooks.syncOverlayTopology) m_hooks.syncOverlayTopology();
    if (m_hooks.syncTriadToSelection) m_hooks.syncTriadToSelection();
    if (m_hooks.onCageEdited) m_hooks.onCageEdited();

    const QString diagCode = QString::fromStdString(res.diagnosticCode);
    const QString msg = res.underconstrainedRing
        ? QStringLiteral("%1: G0 %2 mm \u00B7 G1 %3 deg (add >= 2 rings for full G2)")
              .arg(diagCode).arg(res.maxG0ErrorMm, 0, 'f', 3).arg(res.maxG1AngleDeg, 0, 'f', 2)
        : QStringLiteral("G2 Match OK: G0 %1 mm \u00B7 G1 %2 deg \u00B7 G2 %3%")
              .arg(res.maxG0ErrorMm, 0, 'f', 3).arg(res.maxG1AngleDeg, 0, 'f', 2).arg(res.maxG2RelError * 100.0, 0, 'f', 2);
    if (m_hooks.modelingCards) {
        m_hooks.modelingCards->setCadMatchStatus(msg, res.underconstrainedRing || !res.meetsG2Tol);
    }
    updateStatus(msg, diagCode);
}

void SurfaceWave2Controller::onExtract3DCurve()
{
    if (!m_hooks.session) return;
    auto& sess = *m_hooks.session;

    Model::SubDSurfaceFeature* srcFeat = nullptr;
    if (m_hooks.partDoc) {
        if (sess.editingFeatureId > 0) {
            srcFeat = dynamic_cast<Model::SubDSurfaceFeature*>(m_hooks.partDoc->feature(sess.editingFeatureId));
        }
        if (!srcFeat) {
            const auto feats = m_hooks.partDoc->features();
            for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
                if (auto* sf = dynamic_cast<Model::SubDSurfaceFeature*>(*it); sf && !sf->isSuppressed()) {
                    srcFeat = sf; break;
                }
            }
        }
    }

    const bool inEdit = m_hooks.isInSubDEditMode && m_hooks.isInSubDEditMode();
    const SubDCore::SubDCage& refCage = (!sess.activeCage.empty() && inEdit)
        ? sess.activeCage : (srcFeat ? srcFeat->evaluatedBaseCage() : SubDCore::SubDCage{});
    if (refCage.empty()) {
        updateStatus(QStringLiteral("Extract 3D Curve requires an active Sub-D cage or SubDSurfaceFeature."),
                     QStringLiteral("ERR_SUBD_CURVE_SOURCE_EMPTY"));
        return;
    }
    const auto edges = collectCurveEdges(refCage, sess.selectedEdges);
    if (edges.empty()) {
        updateStatus(QStringLiteral("Extract 3D Curve: No valid Sub-D edge chain found."),
                     QStringLiteral("ERR_SUBD_CURVE_INVALID_INPUT"));
        return;
    }

    const auto ext = SurfaceBRep::OcctSubD3DCurveExtractor::extract(refCage, edges);
    sess.lastCurve3DResult = ext;
    if (!ext.ok || !ext.isBRepValid) {
        const QString code = QString::fromStdString(ext.diagnosticCode);
        updateStatus(QStringLiteral("%1: %2").arg(code, QString::fromStdString(ext.errorMessage)), code);
        return;
    }

    if (m_hooks.partDoc && srcFeat && !inEdit) {
        const int newId = m_hooks.partDoc->nextObjectId();
        auto feat = std::make_unique<Model::SubD3DCurveFeature>(newId);
        feat->setName(QStringLiteral("SubD3DCurve%1").arg(newId));
        feat->setSourceFeature(srcFeat);
        feat->setSelectedEdges(edges);
        auto refresh = [this]() {
            syncDocumentCurvesToOverlay();
            if (m_hooks.refreshPartViews) m_hooks.refreshPartViews();
        };
        if (m_hooks.undoStack) m_hooks.undoStack->push(new CommitSubD3DCurveCommand(m_hooks.partDoc, std::move(feat), refresh));
        else { m_hooks.partDoc->addFeature(std::move(feat)); m_hooks.partDoc->recompute(); refresh(); }

        if (auto* added = dynamic_cast<Model::SubD3DCurveFeature*>(m_hooks.partDoc->feature(newId)); added && added->isValid()) {
            m_lastCurveFeatureId = newId;
            emit curve3DFeatureCommitted(newId);
            updateStatus(QStringLiteral("Extracted %1: L=%2 mm \u00B7 maxDev=%3 mm (Sweep path ready)")
                             .arg(added->name()).arg(added->totalLengthMm(), 0, 'f', 1).arg(added->maxDeviationMm(), 0, 'f', 4));
            return;
        }
    }

    if (m_curveOverlay) m_curveOverlay->upsertCurveWire(0, ext.wire, ext.sharpCornerPoints3D);
    updateStatus(QStringLiteral("Extracted 3D Curve preview: L=%1 mm \u00B7 maxDev=%2 mm (Finish Sub-D to persist)")
                     .arg(ext.totalLengthMm, 0, 'f', 1).arg(ext.maxDeviationMm, 0, 'f', 4));
}

void SurfaceWave2Controller::onBakeMultiResLod(double smoothFitRatio, double maxSearchMm,
                                               bool respectPinFreePull, bool respectSymmetry)
{
    if (!m_hooks.session) return;
    dismissGhost();
    auto sess = m_hooks.session;
    TubeCAD::App::SurfaceMultiResLodTool tool(sess);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("action"), 0);
    tool.onPropertyChanged(QStringLiteral("targetLevel"), 2);
    tool.onPropertyChanged(QStringLiteral("smoothFitRatio"), smoothFitRatio);
    tool.onPropertyChanged(QStringLiteral("maxSearchDistMm"), maxSearchMm);
    tool.onPropertyChanged(QStringLiteral("respectPinFreePull"), respectPinFreePull);
    tool.onPropertyChanged(QStringLiteral("respectSymmetry"), respectSymmetry);
    if (tool.commit()) {
        if (m_hooks.cageOverlay && !sess->lastLodResult.cage.empty()) {
            m_hooks.cageOverlay->setCage(sess->lastLodResult.cage);
        }
        if (m_hooks.workflowCards) {
            m_hooks.workflowCards->updateShrinkWrapMetrics(sess->lastLodResult.rmsAfterMm, 0.0, 0.0, tool.liveMetricText());
            m_hooks.workflowCards->setShrinkWrapClearEnabled(true);
        }
        m_reconstructingLod = true;
        if (m_hooks.onCageEdited) m_hooks.onCageEdited();
        m_reconstructingLod = false;
        updateStatus(tool.liveMetricText());
    } else {
        if (m_hooks.workflowCards) {
            m_hooks.workflowCards->updateShrinkWrapMetrics(0.0, 0.0, 0.0, tool.liveMetricText());
        }
        updateStatus(tool.liveMetricText(), tool.lastDiagnosticCode());
    }
}

void SurfaceWave2Controller::onClearMultiResLod()
{
    if (!m_hooks.session || !m_hooks.session->wave2Ext.multiResLod.has_value()) return;
    TubeCAD::App::SurfaceMultiResLodTool tool(m_hooks.session);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("action"), 2);
    if (tool.commit()) {
        if (m_hooks.workflowCards) {
            m_hooks.workflowCards->setShrinkWrapClearEnabled(m_hooks.session->preShrinkWrapL0Cage.has_value());
        }
        if (m_hooks.syncOverlayTopology) m_hooks.syncOverlayTopology();
        if (m_hooks.onCageEdited) m_hooks.onCageEdited();
        updateStatus(tool.liveMetricText());
    }
}

void SurfaceWave2Controller::onApplyPowerShell(double baseThickMm, bool inward, int rimProfile, double moldOffsetMm,
                                               bool useVarThick, double secondaryThickMm,
                                               bool pierceSelectedFaces, bool enableAutoRelief)
{
    if (!m_hooks.session) return;
    dismissGhost();
    auto sess = m_hooks.session;
    TubeCAD::App::SurfacePowerShellAndDimTool tool(sess, 0);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("thicknessMm"), baseThickMm);
    tool.onPropertyChanged(QStringLiteral("inward"), inward);
    tool.onPropertyChanged(QStringLiteral("rimProfile"), rimProfile);
    tool.onPropertyChanged(QStringLiteral("moldClearanceOffsetMm"), moldOffsetMm);
    tool.onPropertyChanged(QStringLiteral("useVariableThickness"), useVarThick);
    tool.onPropertyChanged(QStringLiteral("secondaryThicknessMm"), secondaryThickMm);
    tool.onPropertyChanged(QStringLiteral("pierceSelectedFaces"), pierceSelectedFaces);
    tool.onPropertyChanged(QStringLiteral("enableLocalPinchRelief"), enableAutoRelief);
    if (tool.commit()) {
        m_lastSyncedPowerShellEnabled = sess->wave2Ext.powerShellEnabled;
        const auto& tr = sess->lastPowerShellResult.thicken;
        if (m_hooks.thickenCard) {
            TubeCAD::UI::SurfaceThickenDiagView dv;
            dv.thicknessMm = baseThickMm;
            dv.minThicknessMm = tr.minMeasuredThicknessMm;
            dv.meanThicknessMm = tr.meanMeasuredThicknessMm;
            dv.inward = inward;
            dv.rimProfile = rimProfile;
            dv.moldClearanceOffsetMm = moldOffsetMm;
            dv.warnClamped = tr.warnClamped;
            dv.clampedVertexIndices = tr.clampedVertexIndices;
            dv.perVertexThicknessMm = tr.perVertexThicknessMm;
            m_hooks.thickenCard->setThickenDiagnostics(dv);
            m_hooks.thickenCard->setPowerShellSummary(tool.liveMetricText(), tr.warnClamped);
        }
        if (m_hooks.analysisOverlay) {
            m_hooks.analysisOverlay->setClampedVertices(sess->activeCage, tr.clampedVertexIndices);
        }
        if (m_hooks.onCageEdited) m_hooks.onCageEdited();
        updateStatus(tool.liveMetricText(), tool.lastDiagnosticCode());
    } else {
        if (m_hooks.thickenCard) {
            m_hooks.thickenCard->setPowerShellSummary(tool.liveMetricText(), true);
        }
        updateStatus(tool.liveMetricText(), tool.lastDiagnosticCode());
    }
}

void SurfaceWave2Controller::syncDocumentCurvesToOverlay()
{
    if (!m_curveOverlay || !m_hooks.partDoc) return;
    m_curveOverlay->clearAll();
    for (auto* f : m_hooks.partDoc->features()) {
        if (auto* cf = dynamic_cast<Model::SubD3DCurveFeature*>(f);
            cf && cf->isValid() && !cf->isSuppressed() && !m_hooks.partDoc->isFeatureRolledBack(cf->id())) {
            m_curveOverlay->upsertCurveFeature(*cf);
        }
    }
}

void SurfaceWave2Controller::wireAsyncWorkerSignals()
{
    if (!m_wave2AsyncWorker) return;
    connect(m_wave2AsyncWorker.get(), &SubDAsyncConvertWorker::progressChanged, this,
            [this](uint64_t, const QString& stage, int pct) {
                if (m_header) m_header->setSubDProgress(true, stage, pct);
            });
    connect(m_wave2AsyncWorker.get(), &SubDAsyncConvertWorker::convertFinished,
            this, &SurfaceWave2Controller::onWave2AsyncConvertFinished);
    connect(m_wave2AsyncWorker.get(), &SubDAsyncConvertWorker::convertFailedDiagnostic,
            this, &SurfaceWave2Controller::onWave2AsyncConvertFailed);
    connect(m_wave2AsyncWorker.get(), &SubDAsyncConvertWorker::convertCancelled, this,
            [this](uint64_t, const QString& code) {
                if (m_header) m_header->setSubDProgress(false);
                updateStatus(QStringLiteral("%1: Wave 2 async B-Rep conversion cancelled.").arg(code), code);
            });
}

bool SurfaceWave2Controller::shouldHandleAsyncFinish() const noexcept
{
    return m_hooks.session && m_hooks.session->wave2Ext.hasAnyWave2Data();
}

bool SurfaceWave2Controller::startAsyncFinishConvert()
{
    if (!m_wave2AsyncWorker || !m_hooks.session || !m_hooks.isInSubDEditMode || !m_hooks.isInSubDEditMode()) return false;
    const auto& sess = *m_hooks.session;
    SubDAsyncConvertRequest req;
    req.cage = sess.activeCage;
    req.symmetrySpec = sess.liveSymmetryActive ? sess.symmetrySpec : std::nullopt;
    req.thickenEnabled = sess.thickenEnabled;
    req.thickenOptions = sess.thickenOptions;
    req.convertOptions = sess.convertOptions;
    req.keepOpenShell = sess.keepOpenShell;
    req.wave2Ext = sess.wave2Ext;
    req.sourceCageSha256 = computeWave2SessionSha256(sess);
    if (m_header) m_header->setSubDProgress(true, QStringLiteral("Converting Sub-D Wave 2 -> B-Rep..."), 10);
    m_wave2AsyncWorker->startConvert(req);
    return true;
}

void SurfaceWave2Controller::cancelActiveAsyncWorkers()
{
    if (m_wave2AsyncWorker) m_wave2AsyncWorker->cancelCurrent();
    if (m_header) m_header->setSubDProgress(false);
}

bool SurfaceWave2Controller::waitForIdleBeforeSave(int timeoutMs)
{
    return !m_wave2AsyncWorker || m_wave2AsyncWorker->waitForIdleBeforeSave(timeoutMs);
}

void SurfaceWave2Controller::onWave2AsyncConvertFinished(
    uint64_t genId, const TubeCAD::SurfaceBRep::BRepConversionResult& result, const QString& sha256)
{
    if (!m_wave2AsyncWorker || genId != m_wave2AsyncWorker->currentGenerationId()) return;
    if (m_header) m_header->setSubDProgress(false);
    if (m_hooks.analysisOverlay) m_hooks.analysisOverlay->clearDiagnosticErrorFaces();
    if (!m_hooks.session || (m_hooks.isInSubDEditMode && !m_hooks.isInSubDEditMode())) return;
    if (computeWave2SessionSha256(*m_hooks.session) != sha256) return;
    if (m_hooks.commitConvertedResult) m_hooks.commitConvertedResult(result, sha256);
}

void SurfaceWave2Controller::onWave2AsyncConvertFailed(
    uint64_t genId, const QString& code, const std::vector<int>& invalidFaces, const QString& msg)
{
    if (!m_wave2AsyncWorker || genId != m_wave2AsyncWorker->currentGenerationId()) return;
    if (m_header) m_header->setSubDProgress(false);
    if (m_hooks.session) {
        if (m_hooks.cageOverlay) {
            m_hooks.cageOverlay->setInvalidFaceIndices(invalidFaces);
            m_hooks.cageOverlay->updateControlPositions(m_hooks.session->activeCage);
        }
        if (m_hooks.analysisOverlay) {
            m_hooks.analysisOverlay->setDiagnosticErrorFaces(m_hooks.session->activeCage, invalidFaces);
        }
    }
    updateStatus(QStringLiteral("%1 — Wave 2 DiagnosticFallback kept Sub-D Edit active: %2").arg(code, msg), code);
}

} // namespace TubeCAD::AppShell
