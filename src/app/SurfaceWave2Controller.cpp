// src/app/SurfaceWave2Controller.cpp
// Core Wave 2 lifecycle, command dispatch, card opening, deform/align/dimension handlers,
// theme/resize sync, Esc cascade & SheetMetalFoldSimBar Mutual Exclusion.
#include "SurfaceWave2Controller.h"

#include "viewer/VTKViewerWidget.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/UI/Shell/ModernHeaderBar.h>
#include <surface/SurfaceToolSession.h>
#include <surface/SurfaceWave2Tools.h>

#include <QWidget>

#include <algorithm>

namespace TubeCAD::AppShell {
namespace {

void configureDeformTool(TubeCAD::App::SurfaceDeformQuadizeTool& tool, const SurfaceDeformCardParams& p)
{
    tool.onPropertyChanged(QStringLiteral("mode"), p.modeIdx);
    tool.onPropertyChanged(QStringLiteral("axis"), p.axisIdx);
    tool.onPropertyChanged(QStringLiteral("angleDeg"), p.angleDeg);
    tool.onPropertyChanged(QStringLiteral("startScale"), p.startScale);
    tool.onPropertyChanged(QStringLiteral("endScale"), p.endScale);
    tool.onPropertyChanged(QStringLiteral("hingeSteps"), p.hingeSteps);
    tool.onPropertyChanged(QStringLiteral("rotateOnly"), p.rotateOnly);
    tool.onPropertyChanged(QStringLiteral("curveAmplitudeMm"), p.curveAmplitudeMm);
    tool.onPropertyChanged(QStringLiteral("respectPinned"), p.respectPinned);
}

} // namespace

SurfaceWave2Controller::SurfaceWave2Controller(
    SurfaceWave2HostHooks hooks, VTKViewerWidget* vtkWidget, QObject* parent)
    : QObject(parent), m_hooks(std::move(hooks)), m_vtkWidget(vtkWidget)
    , m_curveOverlay(std::make_unique<Surface3DCurveOverlay>(vtkWidget))
    , m_wave2AsyncWorker(std::make_unique<SubDAsyncConvertWorker>(this))
{
    wireAsyncWorkerSignals();
}

SurfaceWave2Controller::~SurfaceWave2Controller()
{
    cancelActiveAsyncWorkers();
}

void SurfaceWave2Controller::setHeaderBar(TubeCAD::UI::ModernHeaderBar* header)
{
    m_header = header;
    if (m_header) {
        connect(m_header, &TubeCAD::UI::ModernHeaderBar::subDProgressCancelRequested,
                this, &SurfaceWave2Controller::cancelActiveAsyncWorkers);
    }
}

void SurfaceWave2Controller::setViewportHost(QWidget* host)
{
    m_viewportHost = host;
    if (!host) return;
    m_cards = std::make_unique<SurfaceWave2Cards>(host, this);
    m_cards->applyTheme(m_darkSky);
    wireWave2CardSignals();
    handleViewportResized();
}

void SurfaceWave2Controller::wireWave2CardSignals()
{
    if (!m_cards) return;
    const auto* c = m_cards.get();
    connect(c, &SurfaceWave2Cards::deformPreviewRequested, this, &SurfaceWave2Controller::onDeformPreview);
    connect(c, &SurfaceWave2Cards::deformApplyRequested, this, &SurfaceWave2Controller::onDeformApply);
    connect(c, &SurfaceWave2Cards::deformResetRequested, this, &SurfaceWave2Controller::onDeformReset);
    connect(c, &SurfaceWave2Cards::alignGeomApplyRequested, this, &SurfaceWave2Controller::onAlignGeomApply);
    connect(c, &SurfaceWave2Cards::dimensionAddRequested, this, &SurfaceWave2Controller::onDimensionAdd);
    connect(c, &SurfaceWave2Cards::dimensionRemoveRequested, this, &SurfaceWave2Controller::onDimensionRemove);
    connect(c, &SurfaceWave2Cards::dimensionSolveRequested, this, &SurfaceWave2Controller::onDimensionSolve);
    connect(c, &SurfaceWave2Cards::dimensionClearRequested, this, &SurfaceWave2Controller::onDimensionClear);
    connect(c, &SurfaceWave2Cards::cardClosed, this, [this]() { restoreDeformPreviewIfActive(); });
}

void SurfaceWave2Controller::connectSiblingCards()
{
    if (m_siblingCardsWired) return;
    m_siblingCardsWired = true;
    if (m_hooks.modelingCards) {
        auto* mc = m_hooks.modelingCards.data();
        connect(mc, &SurfaceSubDModelingCards::cadMatchG2ApplyRequested, this, &SurfaceWave2Controller::onApplyG2CurvatureMatch);
        connect(mc, &SurfaceSubDModelingCards::rmbActionTriggered, this, &SurfaceWave2Controller::onRmbWave2Action);
        connect(mc, &SurfaceSubDModelingCards::wave2ToolRequested, this, [this](const QString& cid) { handleCommand(cid, false); });
    }
    if (m_hooks.workflowCards) {
        auto* wc = m_hooks.workflowCards.data();
        connect(wc, &SurfaceWorkflowCards::shrinkWrapL2LodRequested, this, &SurfaceWave2Controller::onBakeMultiResLod);
        connect(wc, &SurfaceWorkflowCards::shrinkWrapClearToL0Requested, this, &SurfaceWave2Controller::onClearMultiResLod);
    }
    if (m_hooks.thickenCard) {
        auto* tc = m_hooks.thickenCard.data();
        connect(tc, &TubeCAD::UI::SurfaceDiagnosticThickenCard::applyPowerShellRequested,
                this, &SurfaceWave2Controller::onApplyPowerShell);
        connect(tc, &TubeCAD::UI::SurfaceDiagnosticThickenCard::openSubDDimensionsRequested,
                this, &SurfaceWave2Controller::openDimensionCard);
        connect(tc, &TubeCAD::UI::SurfaceDiagnosticThickenCard::removeThickenRequested, this, [this]() {
            if (m_hooks.thickenCard) {
                m_hooks.thickenCard->setPowerShellSummary(QStringLiteral("Power Shell 5.0 removed."), false);
            }
        });
        connect(tc, &TubeCAD::UI::SurfaceDiagnosticThickenCard::applyThickenRequested, this, [this]() {
            if (m_hooks.thickenCard) {
                m_hooks.thickenCard->setPowerShellSummary(QStringLiteral("Standard Thicken active (Power Shell cleared)."), false);
            }
        });
    }
}

void SurfaceWave2Controller::dismissGhost()
{
    if (m_hooks.dismissGhost) m_hooks.dismissGhost();
}

void SurfaceWave2Controller::hideViewportBreadcrumb()
{
    auto hideIn = [](QWidget* root) {
        if (!root) return;
        for (QWidget* w : root->findChildren<QWidget*>()) {
            if (w && w->isVisible() &&
                QLatin1String(w->metaObject()->className()).contains(QLatin1String("SelectionBreadcrumbBar"))) {
                w->hide();
            }
        }
    };
    hideIn(m_viewportHost);
    hideIn(m_vtkWidget);
}

void SurfaceWave2Controller::prepareOpenWave2Card()
{
    dismissGhost();
    if (m_hooks.hideFoldSim) m_hooks.hideFoldSim();
    if (m_hooks.isInSubDEditMode && !m_hooks.isInSubDEditMode() && m_hooks.enterSubDEditMode) {
        m_hooks.enterSubDEditMode();
    }
    if (m_hooks.hideSiblingCards) m_hooks.hideSiblingCards();
    restoreDeformPreviewIfActive();
    hideViewportBreadcrumb();
}

bool SurfaceWave2Controller::handleCommand(const QString& cmdId, bool /*checked*/)
{
    if (cmdId == QLatin1String("surf.create_torus") || cmdId == QLatin1String("surf.wave2.torus_cone")) {
        dismissGhost();
        runWave2Primitive(0);
        return true;
    }
    if (cmdId == QLatin1String("surf.create_cone")) { dismissGhost(); runWave2Primitive(1); return true; }
    if (cmdId == QLatin1String("surf.draw_on_plane")) { dismissGhost(); runWave2Primitive(2); return true; }
    if (cmdId == QLatin1String("surf.wave2.align_collinear")) { openAlignGeomCard(0); return true; }
    if (cmdId == QLatin1String("surf.wave2.curve_deform")) { openDeformCard(0); return true; }
    if (cmdId == QLatin1String("surf.wave2.bake_lod")) { openShrinkWrapL2Lod(); return true; }
    if (cmdId == QLatin1String("surf.wave2.g2_match")) { openCadMatchG2(); return true; }
    if (cmdId == QLatin1String("surf.wave2.dimension_subd")) { openDimensionCard(); return true; }
    if (cmdId == QLatin1String("surf.extract_3d_curve")) { dismissGhost(); onExtract3DCurve(); return true; }
    return false;
}

void SurfaceWave2Controller::runWave2Primitive(int modeIdx)
{
    if (!m_hooks.session) return;
    if (m_hooks.hideFoldSim) m_hooks.hideFoldSim();
    if (m_hooks.hideSiblingCards) m_hooks.hideSiblingCards();
    hideAllWave2Cards();
    const bool wasInEdit = m_hooks.isInSubDEditMode && m_hooks.isInSubDEditMode();
    TubeCAD::App::SurfaceTorusConeDrawTool tool(m_hooks.session, modeIdx);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    if (tool.commit()) {
        if (!wasInEdit && m_hooks.enterSubDEditMode) m_hooks.enterSubDEditMode();
        else {
            if (m_hooks.syncOverlayTopology) m_hooks.syncOverlayTopology();
            if (m_hooks.syncTriadToSelection) m_hooks.syncTriadToSelection();
            if (m_hooks.syncHeaderAndStatus) m_hooks.syncHeaderAndStatus();
        }
        if (m_hooks.onCageEdited) m_hooks.onCageEdited();
        updateStatus(QStringLiteral("Created Wave 2 %1 (Create \u25BE has Torus / Cone / Draw on Plane).")
                         .arg(tool.liveMetricText()));
    } else {
        updateStatus(tool.liveMetricText(), tool.lastDiagnosticCode());
    }
}

void SurfaceWave2Controller::openDeformCard(int initialModeIdx)
{
    prepareOpenWave2Card();
    if (m_cards) m_cards->showDeformCard(initialModeIdx);
    updateStatus(QStringLiteral("Deformers & Quadize (SF-22) opened \u2014 Live Preview active."));
}

void SurfaceWave2Controller::openAlignGeomCard(int initialModeIdx)
{
    prepareOpenWave2Card();
    if (m_cards) m_cards->showAlignGeomCard(initialModeIdx);
    updateStatus(QStringLiteral("Align Geom (SF-10) opened \u2014 Collinear / Parallel / Perpendicular / Equal Length."));
}

void SurfaceWave2Controller::openDimensionCard()
{
    prepareOpenWave2Card();
    if (!m_hooks.session) return;
    const auto& sess = *m_hooks.session;
    if (m_cards) m_cards->showDimensionCard(sess.wave2Ext.dimensionConstraints, sess.lastDimensionResult.conflictingConstraintIds);
    updateStatus(QStringLiteral("Dimension-Driven Sub-D (SF-31) opened (<= 0.01 mm / 0.05 deg)."));
}

void SurfaceWave2Controller::openShrinkWrapL2Lod()
{
    dismissGhost();
    hideAllWave2Cards();
    if (m_hooks.hideFoldSim) m_hooks.hideFoldSim();
    if (m_hooks.openShrinkWrapCard) m_hooks.openShrinkWrapCard();
    if (m_hooks.workflowCards) m_hooks.workflowCards->setShrinkWrapLevel(2);
    updateStatus(QStringLiteral("Multi-Res Local-Frame Darboux LOD (L2, SF-24) ready in Shrink Wrap card."));
}

void SurfaceWave2Controller::openCadMatchG2()
{
    dismissGhost();
    hideAllWave2Cards();
    if (m_hooks.hideFoldSim) m_hooks.hideFoldSim();
    if (m_hooks.isInSubDEditMode && !m_hooks.isInSubDEditMode() && m_hooks.enterSubDEditMode) {
        m_hooks.enterSubDEditMode();
    }
    if (m_hooks.hideSiblingCards) m_hooks.hideSiblingCards();
    if (m_hooks.modelingCards && m_hooks.session) {
        const auto& cage = m_hooks.session->activeCage;
        m_hooks.modelingCards->showCadMatchTab(true, static_cast<int>(cage.pinnedVertices().size()),
                                               static_cast<int>(cage.freePullVertices().size()));
    }
    updateStatus(QStringLiteral("CAD Match G2 Curvature (SF-28) ready on Tab 3."));
}

void SurfaceWave2Controller::onDeformPreview(const SurfaceDeformCardParams& params)
{
    if (!m_hooks.session || m_hooks.session->activeCage.empty()) return;
    TubeCAD::App::SurfaceDeformQuadizeTool tool(m_hooks.session, params.modeIdx);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    configureDeformTool(tool, params);
    SubDCore::SubDCage previewCage;
    QString code, msg;
    if (tool.buildPreviewCage(previewCage, &code, &msg)) {
        m_deformPreviewActive = true;
        if (m_hooks.cageOverlay) m_hooks.cageOverlay->setCage(previewCage);
        if (m_cards) m_cards->setDeformStatus(QStringLiteral("Preview: %1").arg(msg), false);
    } else {
        if (m_cards) m_cards->setDeformStatus(code.isEmpty() ? msg : QStringLiteral("%1: %2").arg(code, msg), true);
    }
}

void SurfaceWave2Controller::onDeformApply(const SurfaceDeformCardParams& params)
{
    if (!m_hooks.session) return;
    dismissGhost();
    TubeCAD::App::SurfaceDeformQuadizeTool tool(m_hooks.session, params.modeIdx);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    configureDeformTool(tool, params);
    if (tool.commit()) {
        m_deformPreviewActive = false;
        if (m_hooks.syncOverlayTopology) m_hooks.syncOverlayTopology();
        if (m_hooks.syncTriadToSelection) m_hooks.syncTriadToSelection();
        if (m_hooks.syncHeaderAndStatus) m_hooks.syncHeaderAndStatus();
        if (m_hooks.onCageEdited) m_hooks.onCageEdited();
        if (m_cards) m_cards->setDeformStatus(tool.liveMetricText(), false);
        updateStatus(tool.liveMetricText());
    } else {
        if (m_cards) m_cards->setDeformStatus(tool.liveMetricText(), true);
        updateStatus(tool.liveMetricText(), tool.lastDiagnosticCode());
    }
}

void SurfaceWave2Controller::onDeformReset()
{
    restoreDeformPreviewIfActive();
    if (m_cards) m_cards->setDeformStatus(QStringLiteral("Preview reset to current Sub-D cage."), false);
}

void SurfaceWave2Controller::onAlignGeomApply(int modeIdx, bool useEndpoints, bool uniformSpacing,
                                              int equalModeIdx, double targetLenMm, bool respectPinned)
{
    if (!m_hooks.session) return;
    dismissGhost();
    TubeCAD::App::SurfaceAlignGeomTool tool(m_hooks.session, modeIdx);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("useEndpointsLine"), useEndpoints);
    tool.onPropertyChanged(QStringLiteral("uniformSpacing"), uniformSpacing);
    tool.onPropertyChanged(QStringLiteral("equalLengthMode"), equalModeIdx);
    tool.onPropertyChanged(QStringLiteral("targetLengthMm"), targetLenMm);
    tool.onPropertyChanged(QStringLiteral("respectPinned"), respectPinned);
    if (tool.commit()) {
        if (m_hooks.syncOverlayTopology) m_hooks.syncOverlayTopology();
        if (m_hooks.syncTriadToSelection) m_hooks.syncTriadToSelection();
        if (m_hooks.onCageEdited) m_hooks.onCageEdited();
        if (m_cards) m_cards->setAlignStatus(tool.liveMetricText(), false);
        updateStatus(tool.liveMetricText());
    } else {
        if (m_cards) m_cards->setAlignStatus(tool.liveMetricText(), true);
        updateStatus(tool.liveMetricText(), tool.lastDiagnosticCode());
    }
}

void SurfaceWave2Controller::onDimensionAdd(int kindIdx, double targetValue)
{
    if (!m_hooks.session || m_hooks.session->activeCage.empty()) return;
    auto& sess = *m_hooks.session;
    const auto& cage = sess.activeCage;
    SubDCore::SubDDimensionConstraint c;
    int maxId = 0;
    for (const auto& ex : sess.wave2Ext.dimensionConstraints) maxId = std::max(maxId, ex.id);
    m_nextDimConstraintId = std::max(m_nextDimConstraintId, maxId + 1);
    c.id = m_nextDimConstraintId++;
    c.kind = static_cast<SubDCore::SubDDimConstraintKind>(std::clamp(kindIdx, 0, 3));
    c.targetValue = targetValue;
    const int nv = static_cast<int>(cage.vertexCount());
    auto validV = [nv](int v) { return v >= 0 && v < nv; };
    if (c.kind == SubDCore::SubDDimConstraintKind::PlaneOffsetMm) {
        for (int vi : sess.selectedVertices) { if (validV(vi)) c.vertexIndices.push_back(vi); }
        if (c.vertexIndices.empty() && cage.faceCount() > 0) c.vertexIndices = cage.faces().front();
        else if (c.vertexIndices.empty() && nv > 0) c.vertexIndices = {0};
        c.planeOrigin = Eigen::Vector3d::Zero();
        c.planeNormal = Eigen::Vector3d::UnitZ();
    } else if (c.kind == SubDCore::SubDDimConstraintKind::EdgeAngleDeg) {
        if (sess.selectedEdges.size() >= 2ULL &&
            validV(sess.selectedEdges[0].first) && validV(sess.selectedEdges[0].second) &&
            validV(sess.selectedEdges[1].first) && validV(sess.selectedEdges[1].second)) {
            c.vA = sess.selectedEdges[0].first; c.vB = sess.selectedEdges[0].second;
            c.vC = sess.selectedEdges[1].first; c.vD = sess.selectedEdges[1].second;
        } else if (cage.faceCount() > 0 && cage.faces().front().size() >= 4ULL) {
            const auto& f = cage.faces().front();
            c.vA = f[0]; c.vB = f[1]; c.vC = f[0]; c.vD = f[3];
        }
    } else {
        if (sess.selectedVertices.size() >= 2ULL && validV(sess.selectedVertices[0]) && validV(sess.selectedVertices[1]) &&
            sess.selectedVertices[0] != sess.selectedVertices[1]) {
            c.vA = sess.selectedVertices[0]; c.vB = sess.selectedVertices[1];
        } else if (!sess.selectedEdges.empty() && validV(sess.selectedEdges.front().first) && validV(sess.selectedEdges.front().second)) {
            c.vA = sess.selectedEdges.front().first; c.vB = sess.selectedEdges.front().second;
        } else if (cage.faceCount() > 0 && cage.faces().front().size() >= 2ULL) {
            c.vA = cage.faces().front()[0]; c.vB = cage.faces().front()[1];
        }
    }
    sess.wave2Ext.dimensionConstraints.push_back(c);
    if (m_cards) m_cards->setDimensionRows(sess.wave2Ext.dimensionConstraints);
}

void SurfaceWave2Controller::onDimensionRemove(int constraintId)
{
    if (!m_hooks.session) return;
    auto& cs = m_hooks.session->wave2Ext.dimensionConstraints;
    cs.erase(std::remove_if(cs.begin(), cs.end(), [&](const auto& c) { return c.id == constraintId; }), cs.end());
    if (cs.empty()) m_hooks.session->wave2Ext.dimensionsEnabled = false;
    if (m_cards) m_cards->setDimensionRows(cs);
    if (m_hooks.onCageEdited) m_hooks.onCageEdited();
}

void SurfaceWave2Controller::onDimensionSolve()
{
    if (!m_hooks.session) return;
    dismissGhost();
    auto sess = m_hooks.session;
    TubeCAD::App::SurfacePowerShellAndDimTool tool(sess, 1);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    if (tool.commit()) {
        if (m_hooks.syncOverlayTopology) m_hooks.syncOverlayTopology();
        if (m_hooks.syncTriadToSelection) m_hooks.syncTriadToSelection();
        if (m_hooks.onCageEdited) m_hooks.onCageEdited();
        if (m_cards) {
            m_cards->setDimensionRows(sess->wave2Ext.dimensionConstraints);
            m_cards->setDimensionStatus(tool.liveMetricText(), false);
        }
        updateStatus(tool.liveMetricText());
    } else {
        if (m_cards) {
            m_cards->setDimensionRows(sess->wave2Ext.dimensionConstraints, sess->lastDimensionResult.conflictingConstraintIds);
            m_cards->setDimensionStatus(tool.liveMetricText(), true);
        }
        updateStatus(tool.liveMetricText(), tool.lastDiagnosticCode());
    }
}

void SurfaceWave2Controller::onDimensionClear()
{
    if (!m_hooks.session) return;
    auto& sess = *m_hooks.session;
    sess.wave2Ext.dimensionConstraints.clear();
    sess.wave2Ext.dimensionsEnabled = false;
    sess.lastDimensionResult = SubDCore::SubDDimensionSolveResult{};
    if (m_cards) {
        m_cards->setDimensionRows({});
        m_cards->setDimensionStatus(QStringLiteral("Cleared all Sub-D dimension constraints."), false);
    }
    if (m_hooks.onCageEdited) m_hooks.onCageEdited();
}

void SurfaceWave2Controller::onRmbWave2Action(const QString& actionKey)
{
    if (actionKey == QLatin1String("wave2_align_geom")) openAlignGeomCard(0);
    else if (actionKey == QLatin1String("wave2_deform")) openDeformCard(0);
    else if (actionKey == QLatin1String("wave2_dimension")) openDimensionCard();
    else if (actionKey == QLatin1String("wave2_extract_3d_curve")) { dismissGhost(); onExtract3DCurve(); }
}

void SurfaceWave2Controller::onSubDModeChanged(bool active)
{
    if (active) {
        refreshActiveLodOverlayIfPresent();
        syncThickenCardPowerShellUi();
    } else {
        cancelActiveAsyncWorkers();
        hideAllWave2Cards();
        if (m_curveOverlay) m_curveOverlay->removeCurve(0);
        syncDocumentCurvesToOverlay();
    }
}

void SurfaceWave2Controller::onSheetMetalFoldSimVisibilityChanged(bool visible)
{
    if (visible) hideAllWave2Cards();
}

void SurfaceWave2Controller::applyTheme(bool darkSky)
{
    m_darkSky = darkSky;
    if (m_cards) m_cards->applyTheme(darkSky);
    if (m_curveOverlay) m_curveOverlay->setDarkTheme(darkSky);
}

void SurfaceWave2Controller::handleViewportResized()
{
    if (m_cards) m_cards->repositionInHost();
    if (hasVisibleWave2Card()) hideViewportBreadcrumb();
}

void SurfaceWave2Controller::hideAllWave2Cards()
{
    restoreDeformPreviewIfActive();
    if (m_cards) m_cards->hideAllCards();
}

bool SurfaceWave2Controller::hasVisibleWave2Card() const noexcept
{
    return m_cards && m_cards->hasVisibleCard();
}

void SurfaceWave2Controller::restoreDeformPreviewIfActive()
{
    if (!m_deformPreviewActive) return;
    m_deformPreviewActive = false;
    if (m_hooks.isInSubDEditMode && m_hooks.isInSubDEditMode() && m_hooks.syncOverlayTopology) {
        m_hooks.syncOverlayTopology();
    }
}

void SurfaceWave2Controller::refreshActiveLodOverlayIfPresent()
{
    if (!m_hooks.session) return;
    auto& sess = *m_hooks.session;
    if (!sess.wave2Ext.multiResLod.has_value() || sess.wave2Ext.multiResLod->activeEditLevel <= 0) return;
    auto& lod = *sess.wave2Ext.multiResLod;
    if (lod.baseCage.vertexCount() != sess.activeCage.vertexCount() || lod.baseCage.faceCount() != sess.activeCage.faceCount()) {
        sess.clearTopologyBoundWave2State(false);
        return;
    }
    lod.baseCage = sess.activeCage;
    const auto res = SubDCore::SubDMultiResLod::reconstructLevel(lod, lod.activeEditLevel);
    sess.lastLodResult = res;
    if (res.ok && m_hooks.cageOverlay && !res.cage.empty()) m_hooks.cageOverlay->setCage(res.cage);
}

void SurfaceWave2Controller::onHostCageEdited()
{
    if (m_wave2AsyncWorker && m_wave2AsyncWorker->isRunning()) m_wave2AsyncWorker->notifyCageEdited();
    if (m_reconstructingLod || m_deformPreviewActive) return;
    refreshActiveLodOverlayIfPresent();
    if (m_hooks.session && m_hooks.thickenCard && m_hooks.thickenCard->isVisible() &&
        m_hooks.session->wave2Ext.powerShellEnabled != m_lastSyncedPowerShellEnabled) {
        syncThickenCardPowerShellUi();
    }
    if (m_hooks.session && m_cards && m_cards->dimensionCard() && m_cards->dimensionCard()->isVisible()) {
        m_cards->setDimensionRows(m_hooks.session->wave2Ext.dimensionConstraints,
                                  m_hooks.session->lastDimensionResult.conflictingConstraintIds);
    }
}

void SurfaceWave2Controller::onBoxSmoothToggled()
{
    if (!m_hooks.session || !m_hooks.cageOverlay) return;
    const auto& sess = *m_hooks.session;
    if (sess.wave2Ext.multiResLod.has_value() && sess.wave2Ext.multiResLod->activeEditLevel > 0 &&
        !sess.lastLodResult.cage.empty()) {
        m_hooks.cageOverlay->setCage(sess.lastLodResult.cage);
    }
}

void SurfaceWave2Controller::syncThickenCardPowerShellUi()
{
    if (!m_hooks.session || !m_hooks.thickenCard) return;
    const auto& w2 = m_hooks.session->wave2Ext;
    m_lastSyncedPowerShellEnabled = w2.powerShellEnabled;
    if (w2.powerShellEnabled && w2.powerShellOptions.has_value()) {
        const auto& ps = *w2.powerShellOptions;
        const bool useVar = (ps.regionThicknessMm.size() > 1ULL) || !ps.faceThicknessMm.empty();
        double secT = 4.0;
        bool foundSec = false;
        for (const auto& [rid, t] : ps.regionThicknessMm) { if (rid != 0) { secT = t; foundSec = true; break; } }
        if (!foundSec && !ps.faceThicknessMm.empty()) secT = ps.faceThicknessMm.begin()->second;
        m_hooks.thickenCard->setPowerShellConfig(true, useVar, secT, !ps.openFaceIndices.empty(), ps.enableLocalPinchRelief, true);
    } else {
        m_hooks.thickenCard->setPowerShellConfig(false, false, 4.0, false, true, false);
        if (!m_hooks.session->thickenEnabled) {
            TubeCAD::UI::SurfaceThickenDiagView clean;
            clean.thicknessMm = m_hooks.session->thickenOptions.thicknessMm;
            clean.minThicknessMm = clean.thicknessMm;
            clean.meanThicknessMm = clean.thicknessMm;
            clean.inward = m_hooks.session->thickenOptions.inward;
            clean.rimProfile = static_cast<int>(m_hooks.session->thickenOptions.rimProfile);
            clean.moldClearanceOffsetMm = m_hooks.session->thickenOptions.moldClearanceOffsetMm;
            m_hooks.thickenCard->setThickenDiagnostics(clean);
            if (m_hooks.analysisOverlay) m_hooks.analysisOverlay->clearClampedVertices();
        }
    }
}

void SurfaceWave2Controller::updateStatus(const QString& msg, const QString& diagCode)
{
    m_lastStatus = msg;
    m_lastDiagCode = diagCode;
    if (m_hooks.setPromptText) m_hooks.setPromptText(msg);
    emit statusMessage(msg);
}

} // namespace TubeCAD::AppShell
