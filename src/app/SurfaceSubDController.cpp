// src/app/SurfaceSubDController.cpp
#include "SurfaceSubDController.h"

#include "FusionShellController.h"
#include "ParametricHistoryController.h"
#include "SelectOtherAndGestureController.h"
#include "SolidToolController.h"
#include "SpatialCopilotController.h"
#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>
#include <TubeCAD/UI/Shell/ModernHeaderBar.h>
#include <surface/SurfaceToolSession.h>

#include <QElapsedTimer>
#include <QUndoCommand>
#include <QUndoStack>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace TubeCAD::AppShell {

namespace {

class CommitNewSubDFeatureCommand final : public QUndoCommand {
public:
    CommitNewSubDFeatureCommand(
        TubeCAD::Model::PartDocument* doc, std::unique_ptr<TubeCAD::Model::SubDSurfaceFeature> feat,
        std::function<void()> refreshCb)
        : QUndoCommand(QStringLiteral("Finish Sub-D (%1)").arg(feat ? feat->name() : QStringLiteral("SubD")))
        , m_doc(doc), m_featureId(feat ? feat->id() : -1), m_pending(std::move(feat)), m_refreshCb(std::move(refreshCb))
    {}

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
    std::unique_ptr<TubeCAD::Model::SubDSurfaceFeature> m_pending;
    TubeCAD::Model::DetachedFeatureRecord m_detached;
    std::function<void()> m_refreshCb;
};

struct SubDFeatureState {
    TubeCAD::SubDCore::SubDCage cage;
    std::optional<TubeCAD::SubDCore::SmartRoiOptions> roi;
    std::optional<TubeCAD::SubDCore::QuadRemeshOptions> remesh;
    std::optional<TubeCAD::SubDCore::SymmetryPlaneSpec> sym;
    std::vector<TubeCAD::Model::SurfaceKeepOutRef> keepOutRefs;
    std::optional<TubeCAD::SubDCore::WheelArchParams> wheelArch;
    std::optional<TubeCAD::SubDCore::ShrinkWrapOptions> shrinkWrap;
    bool thickenEnabled = false;
    TubeCAD::SubDCore::ThickenOptions thickenOpts;
    TubeCAD::SurfaceBRep::BRepConversionOptions convertOpts;
    bool keepOpen = false;
    TubeCAD::Model::SubDWave2ExtState wave2Ext;
    std::optional<TubeCAD::SurfaceBRep::BRepConversionResult> cachedBrep;
    QString cachedSha;
};

void applyStateToFeature(TubeCAD::Model::SubDSurfaceFeature& feat, const SubDFeatureState& s)
{
    feat.setCage(s.cage);
    feat.setRoiOptions(s.roi);
    feat.setQuadRemeshOptions(s.remesh);
    feat.setSymmetryPlane(s.sym);
    feat.setKeepOutRefs(s.keepOutRefs);
    feat.setWheelArchParams(s.wheelArch);
    feat.setShrinkWrapOptions(s.shrinkWrap);
    feat.setThickenEnabled(s.thickenEnabled);
    feat.setThickenOptions(s.thickenOpts);
    feat.setConvertOptions(s.convertOpts);
    feat.setKeepOpenShell(s.keepOpen);
    feat.setWave2Ext(s.wave2Ext);
    if (s.cachedBrep.has_value() && !s.cachedBrep->shape.IsNull() && !s.cachedSha.isEmpty() && s.cachedSha == feat.computeCageSha256()) {
        feat.setCachedBrep(s.cachedBrep->shape, s.cachedBrep->faceProvenance, s.cachedSha, s.cachedBrep->isSolid);
    }
}

SubDFeatureState captureFeatureState(const TubeCAD::Model::SubDSurfaceFeature& f)
{
    SubDFeatureState s{
        f.cage(), f.roiOptions(), f.quadRemeshOptions(), f.symmetryPlane(),
        f.keepOutRefs(), f.wheelArchParams(), f.shrinkWrapOptions(),
        f.thickenEnabled(), f.thickenOptions(), f.convertOptions(), f.keepOpenShell(), f.wave2Ext(), std::nullopt, {}
    };
    if (f.hasValidCachedBrep()) {
        TubeCAD::SurfaceBRep::BRepConversionResult r;
        r.ok = true;
        r.shape = f.cachedBrepShape();
        r.faceProvenance = f.cachedFaceProvenance();
        r.isSolid = f.cachedIsSolid();
        s.cachedBrep = std::move(r);
        s.cachedSha = f.cachedCageSha256();
    }
    return s;
}

class EditExistingSubDFeatureCommand final : public QUndoCommand {
public:
    EditExistingSubDFeatureCommand(
        TubeCAD::Model::PartDocument* doc, int featureId, const QString& name,
        SubDFeatureState before, SubDFeatureState after, std::function<void()> refreshCb)
        : QUndoCommand(QStringLiteral("Edit Sub-D (%1)").arg(name))
        , m_doc(doc), m_featureId(featureId), m_before(std::move(before)), m_after(std::move(after)), m_refreshCb(std::move(refreshCb))
    {}

    void redo() override { apply(m_after); }
    void undo() override { apply(m_before); }

private:
    void apply(const SubDFeatureState& s)
    {
        if (!m_doc) return;
        auto* feat = dynamic_cast<TubeCAD::Model::SubDSurfaceFeature*>(m_doc->feature(m_featureId));
        if (!feat) return;
        applyStateToFeature(*feat, s);
        m_doc->markDirty(m_featureId);
        m_doc->recompute();
        if (m_refreshCb) m_refreshCb();
    }

    QPointer<TubeCAD::Model::PartDocument> m_doc;
    int m_featureId = -1;
    SubDFeatureState m_before;
    SubDFeatureState m_after;
    std::function<void()> m_refreshCb;
};

Eigen::Vector3d computeSelectionCentroid(const TubeCAD::SubDCore::SubDCage& cage,
                                         const std::vector<int>& verts,
                                         const std::vector<int>& faces)
{
    if (cage.empty()) return Eigen::Vector3d::Zero();
    Eigen::Vector3d sum = Eigen::Vector3d::Zero();
    int count = 0;
    for (int vi : verts) {
        if (vi >= 0 && vi < static_cast<int>(cage.vertexCount())) { sum += cage.vertices()[static_cast<size_t>(vi)]; ++count; }
    }
    if (count == 0) {
        for (int fi : faces) {
            if (fi >= 0 && fi < static_cast<int>(cage.faceCount())) {
                for (int vi : cage.faces()[static_cast<size_t>(fi)]) { sum += cage.vertices()[static_cast<size_t>(vi)]; ++count; }
            }
        }
    }
    if (count == 0) {
        for (const auto& p : cage.vertices()) { sum += p; ++count; }
    }
    return count > 0 ? Eigen::Vector3d(sum / static_cast<double>(count)) : Eigen::Vector3d::Zero();
}

} // namespace

SurfaceSubDController::SurfaceSubDController(
    FusionShellController* shell, VTKViewerWidget* vtkWidget,
    TubeCAD::Model::PartDocument* partDoc, QUndoStack* undoStack, QObject* parent)
    : QObject(parent), m_shell(shell), m_vtkWidget(vtkWidget), m_viewportHost(vtkWidget),
      m_partDoc(partDoc), m_undoStack(undoStack)
{
    m_session = std::make_shared<TubeCAD::App::SurfaceToolSession>();
    m_session->partDocument = partDoc;
    m_overlay = std::make_unique<SubDCageOverlay>(vtkWidget);
    m_triadGizmo = std::make_unique<SubDTriadGizmo>(vtkWidget, this);
    QWidget* mainWin = qobject_cast<QWidget*>(parent);
    m_eventFilter = std::make_unique<SurfaceSubDEventFilter>(mainWin, vtkWidget, this);
    m_cards = std::make_unique<SurfaceSubDModelingCards>(vtkWidget, this);
    wireInternalSignals();
}

SurfaceSubDController::~SurfaceSubDController()
{
    if (m_eventFilter) m_eventFilter->uninstall();
}

void SurfaceSubDController::setCommandManagerBar(TubeCAD::UI::CommandManagerBarV2* ribbon) { m_ribbon = ribbon; }
void SurfaceSubDController::setHeaderBar(TubeCAD::UI::ModernHeaderBar* header) { m_header = header; }
void SurfaceSubDController::setSidebar(TubeCAD::UI::DualZoneSidebarPanel* sidebar) { m_sidebar = sidebar; }
void SurfaceSubDController::setStatusBar(TubeCAD::UI::EngineeringStatusBarV2* statusBar) { m_statusBar = statusBar; }
void SurfaceSubDController::setSelectionGestureController(SelectOtherAndGestureController* ctrl) { m_selGestureCtrl = ctrl; }
void SurfaceSubDController::setSpatialCopilotController(TubeCAD::SpatialCopilotController* ctrl) { m_copilotCtrl = ctrl; }
void SurfaceSubDController::setSolidToolController(SolidToolController* ctrl) { m_solidCtrl = ctrl; }
void SurfaceSubDController::setHistoryController(ParametricHistoryController* ctrl) { m_historyCtrl = ctrl; }

void SurfaceSubDController::setScanSessionState(std::shared_ptr<TubeCAD::App::ScanSessionState> scanState)
{
    if (m_session) m_session->scanState = std::move(scanState);
}

void SurfaceSubDController::installEventFilterLifo()
{
    if (m_eventFilter) m_eventFilter->installLifo();
}

void SurfaceSubDController::applyTheme(bool darkSky)
{
    m_darkSky = darkSky;
    if (m_overlay) m_overlay->setDarkTheme(darkSky);
    if (m_cards) m_cards->applyTheme(darkSky);
}

bool SurfaceSubDController::isInSubDEditMode() const noexcept
{
    return m_session && m_session->inSubDEditMode;
}

bool SurfaceSubDController::enterSubDEditMode(int existingFeatureId, const QString& preferredName)
{
    if (!m_session) return false;
    if (m_beforeEnterHook) m_beforeEnterHook();
    if (m_copilotCtrl) m_copilotCtrl->dismissGhostOnUserAction();

    if (m_selGestureCtrl && !m_instant3DSuspended) {
        m_instant3DWasEnabled = m_selGestureCtrl->isInstant3DEnabled();
        m_selGestureCtrl->setInstant3DEnabled(false);
        m_instant3DSuspended = true;
    }

    m_lastErrorCode.clear();
    m_lastDiagnosticMessage.clear();
    if (m_cards) m_cards->hideAllCards();
    if (m_hideWorkflowCardsCb) m_hideWorkflowCardsCb();

    bool ok = false;
    if (existingFeatureId > 0) {
        ok = m_session->beginEditExistingFeature(existingFeatureId);
    } else {
        QString nm = preferredName;
        if (nm.trimmed().isEmpty()) {
            nm = QStringLiteral("SubD%1").arg(m_nextSubDOrdinal++);
        }
        ok = m_session->beginNewSession(nm);
    }
    if (!ok) {
        restoreInstant3D();
        return false;
    }

    if (m_header) m_header->setSubDProgress(false);
    if (m_ribbon) {
        m_ribbon->setSubDModeActive(true);
        m_ribbon->setActiveDomainTab(TubeCAD::UI::ModernDomainTab::SurfaceSubD);
    }
    if (m_overlay) {
        m_overlay->setScanPushBack(true);
        m_overlay->setVisible(true);
    }
    syncOverlayTopology();
    syncTriadToSelection();
    syncHeaderAndStatus();
    refreshRibbonCommandStates();
    updateStatus(QStringLiteral("Sub-D Edit Mode active: %1 (%2 quads) · [Tab] Box/Smooth · [4/5/6/7] Filter")
                     .arg(m_session->activeSubDName)
                     .arg(m_session->activeCage.faceCount()));
    emit subDModeChanged(true);
    return true;
}

bool SurfaceSubDController::finishSubDSession()
{
    if (!isInSubDEditMode()) return false;

    // Hard self-intersection gate (GB-SF-NEG-03 UI): NEVER exit SubDEditMode if inverted/folded faces exist
    if (!m_session->checkCageSelfIntersection()) {
        m_lastErrorCode = QStringLiteral("ERR_SUBD_SELF_INTERSECT");
        m_lastDiagnosticMessage = QStringLiteral("ERR_SUBD_SELF_INTERSECT: %1 inverted/folded face(s) block B-Rep conversion.")
            .arg(m_session->lastSelfIntersect.invalidFaceIndices.size());
        if (m_overlay) {
            m_overlay->setInvalidFaceIndices(m_session->lastSelfIntersect.invalidFaceIndices);
            m_overlay->updateControlPositions(m_session->activeCage);
        }
        updateStatus(m_lastDiagnosticMessage);
        return false;
    }

    m_lastErrorCode.clear();
    m_lastDiagnosticMessage.clear();
    if (!m_bypassAsyncFinish && m_asyncFinishHandler) return m_asyncFinishHandler();
    if (m_cards) m_cards->hideAllCards();
    int committedFeatureId = m_session->editingFeatureId;

    auto refreshViews = [solid = m_solidCtrl, hist = m_historyCtrl, shell = m_shell]() {
        if (solid) solid->forceRefreshViews();
        if (hist) hist->syncTreeAndTimelineState();
        if (shell) emit shell->sceneBrowserDataChanged();
    };

    if (m_partDoc) {
        SubDFeatureState after{
            m_session->activeCage, m_session->roiOptions, m_session->quadRemeshOptions,
            m_session->liveSymmetryActive ? m_session->symmetrySpec : std::nullopt,
            m_session->keepOutRefs,
            m_session->wheelArchEnabled ? std::optional<TubeCAD::SubDCore::WheelArchParams>(m_session->wheelArchParams) : std::nullopt,
            m_session->shrinkWrapOptions, m_session->thickenEnabled, m_session->thickenOptions,
            m_session->convertOptions, m_session->keepOpenShell, m_session->wave2Ext, m_pendingWorkerBRep, m_pendingWorkerSha
        };
        if (m_session->editingFeatureId > 0) {
            auto* existing = dynamic_cast<TubeCAD::Model::SubDSurfaceFeature*>(m_partDoc->feature(m_session->editingFeatureId));
            if (existing) {
                SubDFeatureState before = captureFeatureState(*existing);
                if (m_undoStack) {
                    m_undoStack->push(new EditExistingSubDFeatureCommand(
                        m_partDoc, existing->id(), existing->name(), std::move(before), std::move(after), refreshViews));
                } else {
                    applyStateToFeature(*existing, after);
                    m_partDoc->markDirty(existing->id());
                    m_partDoc->recompute();
                    refreshViews();
                }
            }
        } else {
            const int newId = m_partDoc->nextObjectId();
            auto feat = std::make_unique<TubeCAD::Model::SubDSurfaceFeature>(newId);
            feat->setName(m_session->activeSubDName);
            applyStateToFeature(*feat, after);
            committedFeatureId = newId;
            if (m_undoStack) {
                m_undoStack->push(new CommitNewSubDFeatureCommand(m_partDoc, std::move(feat), refreshViews));
            } else {
                m_partDoc->addFeature(std::move(feat));
                m_partDoc->recompute();
                refreshViews();
            }
        }
    }

    m_pendingWorkerBRep.reset();
    m_pendingWorkerSha.clear();
    m_session->inSubDEditMode = false;
    m_session->editingFeatureId = -1;
    m_session->activeCage = SubDCore::SubDCage{};
    m_session->wave2Ext = TubeCAD::Model::SubDWave2ExtState{};
    m_session->localUndoStack.clear();
    m_session->localRedoStack.clear();
    m_activeSubToolId.clear();

    if (m_cards) m_cards->hideAllCards();
    if (m_hideWorkflowCardsCb) m_hideWorkflowCardsCb();
    if (m_triadGizmo) m_triadGizmo->hide();
    if (m_overlay) {
        m_overlay->setScanPushBack(false);
        m_overlay->setVisible(false);
    }
    if (m_header) m_header->setSubDContext(false);
    if (m_statusBar) m_statusBar->setInstantMeasureText(QString());
    if (m_ribbon) m_ribbon->setSubDModeActive(false);
    restoreInstant3D();
    refreshRibbonCommandStates();
    updateStatus(QStringLiteral("Finished Sub-D -> NURBS B-Rep committed (%1)").arg(m_session->activeSubDName));
    emit subDModeChanged(false);
    emit subDFeatureCommitted(committedFeatureId);
    return true;
}

void SurfaceSubDController::cancelSubDSession()
{
    if (!m_session) return;
    const bool wasActive = m_session->inSubDEditMode;
    const bool wasEditingExisting = m_session->editingFeatureId > 0;
    m_session->cancelSessionDiscardLocal();
    if (!wasEditingExisting) m_session->activeCage = SubDCore::SubDCage{};
    m_activeSubToolId.clear();
    m_lastErrorCode.clear();
    m_lastDiagnosticMessage.clear();
    if (m_cards) m_cards->hideAllCards();
    if (m_hideWorkflowCardsCb) m_hideWorkflowCardsCb();
    if (m_triadGizmo) m_triadGizmo->hide();
    if (m_overlay) {
        m_overlay->setScanPushBack(false);
        m_overlay->setVisible(false);
    }
    if (m_header) m_header->setSubDContext(false);
    if (m_statusBar) m_statusBar->setInstantMeasureText(QString());
    if (m_ribbon) m_ribbon->setSubDModeActive(false);
    restoreInstant3D();
    refreshRibbonCommandStates();
    if (wasActive) {
        updateStatus(QStringLiteral("Cancelled Sub-D session (local edits discarded; Instant3D restored)."));
        emit subDModeChanged(false);
        emit subDSessionCancelled();
    }
}

void SurfaceSubDController::toggleBoxSmoothDisplay()
{
    if (!isInSubDEditMode() || !m_overlay) return;
    QElapsedTimer timer;
    timer.start();
    const auto nextMode = (m_overlay->displayMode() == SubDCore::FastTessDisplayMode::SmoothLimit)
        ? SubDCore::FastTessDisplayMode::BoxCage
        : SubDCore::FastTessDisplayMode::SmoothLimit;
    m_overlay->setDisplayMode(nextMode, m_session->activeCage);
    m_lastInteractionMs = static_cast<double>(timer.nsecsElapsed()) * 1e-6;
    const bool smoothLimit = (nextMode == SubDCore::FastTessDisplayMode::SmoothLimit);
    emit boxSmoothToggled(smoothLimit);
    updateStatus(QStringLiteral("Sub-D Display [Tab]: %1 (%2 ms)")
                     .arg(smoothLimit ? QStringLiteral("Smooth Limit") : QStringLiteral("Box Cage"))
                     .arg(m_lastInteractionMs, 0, 'f', 2));
}

bool SurfaceSubDController::dragSelectedVerticesMm(SubDTriadGizmo::AxisHandle axis, double deltaMm, bool additive)
{
    if (!isInSubDEditMode() || !m_session || m_session->activeCage.empty()) return false;
    QElapsedTimer timer;
    timer.start();

    const Eigen::Vector3d dir = m_triadGizmo ? m_triadGizmo->axisDirection(axis) : Eigen::Vector3d::UnitZ();
    const Eigen::Vector3d deltaVec = dir * deltaMm;

    m_session->pushLocalUndoSnapshot();
    const auto prevVerts = m_session->activeCage.vertices();

    if (additive && (!m_session->selectedFaces.empty() || !m_session->selectedEdges.empty())) {
        SubDCore::ExtrudeOptions eo;
        eo.distanceMm = deltaMm;
        eo.useExplicitDirection = true;
        eo.direction = dir;
        if (!m_session->selectedFaces.empty()) {
            SubDCore::SubDTopologyOps::extrudeFaces(m_session->activeCage, m_session->selectedFaces, eo);
        } else {
            SubDCore::SubDTopologyOps::extrudeEdges(m_session->activeCage, m_session->selectedEdges, eo);
        }
        m_session->checkCageSelfIntersection(&prevVerts);
        syncOverlayTopology();
    } else {
        std::vector<int> seeds = m_session->selectedVertices;
        if (seeds.empty() && !m_session->selectedFaces.empty()) {
            std::unordered_set<int> uniq;
            for (int fi : m_session->selectedFaces) {
                if (fi >= 0 && fi < static_cast<int>(m_session->activeCage.faceCount())) {
                    for (int vi : m_session->activeCage.faces()[static_cast<size_t>(fi)]) uniq.insert(vi);
                }
            }
            seeds.assign(uniq.begin(), uniq.end());
        }
        if (seeds.empty()) seeds.push_back(0);

        const auto weights = SubDCagePicker::computeSoftSelectionWeights(
            m_session->activeCage, seeds, m_session->softSelectionRadiusMm);
        std::vector<int> moved;
        moved.reserve(weights.size());
        auto& verts = m_session->activeCage.vertices();
        for (const auto& [vi, w] : weights) {
            if (vi >= 0 && vi < static_cast<int>(verts.size())) {
                verts[static_cast<size_t>(vi)] += deltaVec * w;
                moved.push_back(vi);
            }
        }
        if (m_session->liveSymmetryActive && m_session->symmetrySpec.has_value()) {
            for (int vi : moved) {
                if (vi >= 0 && vi < static_cast<int>(verts.size()) && vi < static_cast<int>(prevVerts.size())) {
                    verts[static_cast<size_t>(vi)] = SubDCore::SubDSymmetryOps::clampDragAcrossPlane(
                        prevVerts[static_cast<size_t>(vi)], verts[static_cast<size_t>(vi)], *m_session->symmetrySpec);
                }
            }
        }
        m_session->checkCageSelfIntersection(&prevVerts);
        if (m_overlay) {
            m_overlay->setInvalidFaceIndices(m_session->lastSelfIntersect.invalidFaceIndices);
            m_overlay->updateControlPositions(m_session->activeCage, &prevVerts, moved);
        }
    }

    syncTriadToSelection();
    syncHeaderAndStatus();
    if (m_cageEditedHandler) m_cageEditedHandler();
    m_lastInteractionMs = static_cast<double>(timer.nsecsElapsed()) * 1e-6;
    return true;
}

void SurfaceSubDController::syncOverlayTopology()
{
    if (!m_overlay || !m_session) return;
    m_overlay->setCage(m_session->activeCage);
    m_overlay->setSelection(m_session->selectedVertices, m_session->selectedEdges, m_session->selectedFaces);
    m_overlay->setInvalidFaceIndices(m_session->lastSelfIntersect.invalidFaceIndices);
    const Eigen::Vector3d c = computeSelectionCentroid(m_session->activeCage, {}, {});
    m_overlay->setSymmetryPlane(
        m_session->liveSymmetryActive ? m_session->symmetrySpec : std::nullopt, c, 150.0);
}

void SurfaceSubDController::syncTriadToSelection()
{
    if (!m_triadGizmo || !m_session || !m_session->inSubDEditMode || m_session->activeCage.empty()) {
        if (m_triadGizmo) m_triadGizmo->hide();
        return;
    }
    const Eigen::Vector3d origin = computeSelectionCentroid(
        m_session->activeCage, m_session->selectedVertices, m_session->selectedFaces);
    m_triadGizmo->showAt(origin, Eigen::Vector3d::UnitX(), Eigen::Vector3d::UnitY(), Eigen::Vector3d::UnitZ());
}

void SurfaceSubDController::syncHeaderAndStatus()
{
    if (!m_session) return;
    if (m_header && m_session->inSubDEditMode) {
        m_header->setSubDContext(true, m_session->activeSubDName, static_cast<int>(m_session->activeCage.faceCount()));
    }
    if (m_statusBar && m_session->inSubDEditMode) {
        const QString txt = QStringLiteral("Sub-D: %1 quads | Self-Int: %2")
            .arg(m_session->activeCage.faceCount())
            .arg(m_session->lastSelfIntersect.invalidFaceIndices.size());
        m_statusBar->setInstantMeasureText(txt);
    }
}

void SurfaceSubDController::restoreInstant3D()
{
    if (m_instant3DSuspended) {
        if (m_selGestureCtrl) m_selGestureCtrl->setInstant3DEnabled(m_instant3DWasEnabled);
        m_instant3DSuspended = false;
    }
}

void SurfaceSubDController::updateStatus(const QString& msg)
{
    m_lastDiagnosticMessage = msg;
    if (m_shell) m_shell->setPromptText(msg);
    emit statusMessage(msg);
}

} // namespace TubeCAD::AppShell
