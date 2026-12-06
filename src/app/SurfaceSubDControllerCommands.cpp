// src/app/SurfaceSubDControllerCommands.cpp
// Command dispatch, modeling card callbacks, LIFO event filter connections & ribbon state updates for SurfaceSubDController.
#include "SurfaceSubDController.h"

#include "FusionShellController.h"
#include "SpatialCopilotController.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/SubDCore/InstantMeshesAdapter.h>
#include <TubeCAD/SubDCore/ScanSmartRoiOps.h>
#include <TubeCAD/SubDCore/SubDSymmetryOps.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <surface/SurfaceModelAndShapeTools.h>
#include <surface/SurfaceStartAndRoiTools.h>
#include <surface/SurfaceToolSession.h>

#include <QAbstractButton>
#include <QToolButton>

namespace TubeCAD::AppShell {

void SurfaceSubDController::wireModelingCardSignals()
{
    if (!m_cards) return;
    connect(m_cards.get(), &SurfaceSubDModelingCards::smartRoiApplyRequested, this, &SurfaceSubDController::handleSmartRoiApply);
    connect(m_cards.get(), &SurfaceSubDModelingCards::flattenApplyRequested, this, &SurfaceSubDController::handleFlattenApply);
    connect(m_cards.get(), &SurfaceSubDModelingCards::zoneBrushModeRequested, this, &SurfaceSubDController::handleZoneBrushMode);
    connect(m_cards.get(), &SurfaceSubDModelingCards::cadMatchApplyRequested, this, &SurfaceSubDController::handleCadMatchApply);
    connect(m_cards.get(), &SurfaceSubDModelingCards::rmbActionTriggered, this, &SurfaceSubDController::handleRmbAction);
    connect(m_cards.get(), &SurfaceSubDModelingCards::cardClosed, this, [this]() {
        m_activeSubToolId.clear();
        refreshRibbonCommandStates();
    });
}

void SurfaceSubDController::wireInternalSignals()
{
    if (m_triadGizmo) {
        connect(m_triadGizmo.get(), &SubDTriadGizmo::dragCommitted, this,
                [this](const Eigen::Vector3d&, double signedMm, bool additive) {
                    if (std::abs(signedMm) > 1e-6) {
                        dragSelectedVerticesMm(m_triadGizmo->lastActiveAxis(), signedMm, additive);
                    }
                });
        connect(m_triadGizmo.get(), &SubDTriadGizmo::frameChanged, this, [this](SubDTriadFrame f) {
            if (m_session) m_session->triadFrameIndex = static_cast<int>(f);
            updateStatus(QStringLiteral("Triad Frame [W]: %1").arg(SubDTriadGizmo::frameName(f)));
        });
    }

    if (m_eventFilter) {
        m_eventFilter->setInSubDEditModeCallback([this]() { return isInSubDEditMode(); });
        m_eventFilter->setHasActiveGhostCallback([this]() {
            return m_copilotCtrl && m_copilotCtrl->hasActiveGhostPreview();
        });
        m_eventFilter->setHasActiveSubToolCallback([this]() {
            return !m_activeSubToolId.isEmpty() || (m_cards && m_cards->hasVisibleCard()) ||
                   (m_hasWorkflowCardCb && m_hasWorkflowCardCb());
        });
        m_eventFilter->setHasActiveDragCallback([this]() {
            return m_triadGizmo && (m_triadGizmo->isDragging() || m_triadGizmo->isNumericPopupVisible());
        });
        m_eventFilter->setHasSelectionCallback([this]() {
            return m_session && (!m_session->selectedVertices.empty() || !m_session->selectedEdges.empty() || !m_session->selectedFaces.empty());
        });
        m_eventFilter->setLocalUndoCallback([this](bool isRedo) {
            return isRedo ? performLocalRedo() : performLocalUndo();
        });

        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::filterKeyTriggered,
                this, &SurfaceSubDController::setSelectionFilterMode);
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::tabDisplayToggleRequested,
                this, &SurfaceSubDController::toggleBoxSmoothDisplay);
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::enterPressedInSubD, this, [this]() {
            if (m_cards && m_cards->hasVisibleCard()) {
                m_cards->hideAllCards();
                m_activeSubToolId.clear();
                refreshRibbonCommandStates();
            }
        });
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::escapeCancelDragRequested, this, [this]() {
            if (m_triadGizmo) {
                m_triadGizmo->closeNumericPopup();
                emit m_triadGizmo->dragCancelled();
            }
        });
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::escapeCloseSubToolRequested, this, [this]() {
            if (m_cards) m_cards->hideAllCards();
            if (m_hideWorkflowCardsCb) m_hideWorkflowCardsCb();
            m_activeSubToolId.clear();
            refreshRibbonCommandStates();
            updateStatus(QStringLiteral("Sub-tool closed (Sub-D Edit Mode stays active)."));
        });
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::escapeClearSelectionRequested, this, [this]() {
            if (m_session) m_session->clearSelection();
            if (m_overlay) m_overlay->setSelection({}, {}, {});
            updateStatus(QStringLiteral("Sub-D selection cleared."));
        });
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::escapeIdleHintRequested, this, [this]() {
            updateStatus(QStringLiteral("Sub-D Edit Mode active — click 'Finish ▾' to convert to NURBS B-Rep (Esc never exits Sub-D)."));
        });
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::additiveKeyChanged, this, [this](bool held) {
            if (m_session) m_session->additiveModifierHeld = held;
            if (m_triadGizmo) m_triadGizmo->setAdditiveMode(held);
        });
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::subDShortcutTriggered,
                this, &SurfaceSubDController::handleSubDShortcut);
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::deleteOrDissolveRequested,
                this, &SurfaceSubDController::handleDeleteOrDissolve);
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::softSelectionWheelSteps, this, [this](int steps) {
            if (!m_session) return;
            m_session->softSelectionRadiusMm = SubDCagePicker::adjustSoftRadiusMm(m_session->softSelectionRadiusMm, steps);
            updateStatus(QStringLiteral("Soft Selection [Alt+Wheel]: %1 mm").arg(m_session->softSelectionRadiusMm, 0, 'f', 1));
        });
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::viewportRmbMenuRequested, this, [this](const QPoint& gpos) {
            if (!m_cards || !m_session) return;
            const bool hasSel = !m_session->selectedVertices.empty() || !m_session->selectedEdges.empty() || !m_session->selectedFaces.empty();
            m_cards->showSubDContextMenu(gpos, hasSel, m_session->liveSymmetryActive);
        });
        connect(m_eventFilter.get(), &SurfaceSubDEventFilter::numericEntryDigitTyped, this, [this](const QString& txt) {
            if (m_triadGizmo && m_triadGizmo->isVisible()) {
                m_triadGizmo->openNumericPopupAt(QPoint(180, 140), txt);
            }
        });
    }

    wireModelingCardSignals();
}

void SurfaceSubDController::handleCommand(const QString& cmdId, bool checked)
{
    Q_UNUSED(checked);
    if (!m_session) return;

    if (cmdId == QLatin1String("surf.new_or_finish")) {
        if (isInSubDEditMode()) finishSubDSession();
        else enterSubDEditMode(-1);
        return;
    }
    if (cmdId == QLatin1String("surf.cancel_session")) {
        cancelSubDSession();
        return;
    }
    if (cmdId == QLatin1String("surf.keep_open_shell")) {
        m_session->keepOpenShell = !m_session->keepOpenShell;
        updateStatus(QStringLiteral("Keep Open Shell (BodyKind::SurfaceShell): %1")
                         .arg(m_session->keepOpenShell ? QStringLiteral("ON") : QStringLiteral("OFF")));
        return;
    }
    if (cmdId == QLatin1String("surf.convert_settings")) {
        const bool isOneToOne = (m_session->convertOptions.packingMode == SurfaceBRep::FacePackingMode::OneToOne);
        m_session->convertOptions.packingMode = isOneToOne
            ? SurfaceBRep::FacePackingMode::Normal
            : SurfaceBRep::FacePackingMode::OneToOne;
        updateStatus(QStringLiteral("Sub-D Convert Packing: %1 (Bfr G1 Refinement ON)")
                         .arg(isOneToOne ? QStringLiteral("Direct C2 Normal") : QStringLiteral("1-to-1")));
        return;
    }

    auto runPrimitive = [&](int typeIdx) {
        const bool wasInEdit = isInSubDEditMode();
        TubeCAD::App::SurfaceCreatePrimitiveTool tool(m_session, typeIdx);
        TubeCAD::App::ToolContext ctx;
        tool.onActivate(ctx);
        if (tool.commit()) {
            if (!wasInEdit) enterSubDEditMode(-1);
            else {
                syncOverlayTopology();
                syncTriadToSelection();
                syncHeaderAndStatus();
            }
            updateStatus(QStringLiteral("Created %1 (%2 quads).")
                             .arg(tool.liveMetricText()).arg(m_session->activeCage.faceCount()));
        }
    };
    if (cmdId == QLatin1String("surf.create_prim") || cmdId == QLatin1String("surf.create_plane")) { runPrimitive(0); return; }
    if (cmdId == QLatin1String("surf.create_box")) { runPrimitive(1); return; }
    if (cmdId == QLatin1String("surf.create_cylinder")) { runPrimitive(2); return; }
    if (cmdId == QLatin1String("surf.create_loft")) { runPrimitive(3); return; }
    if (cmdId == QLatin1String("surf.create_offset_wrap")) { runPrimitive(4); return; }

    if (cmdId == QLatin1String("surf.smart_roi")) {
        m_activeSubToolId = cmdId;
        if (m_hideWorkflowCardsCb) m_hideWorkflowCardsCb();
        const int triCount = (m_session->scanState && m_session->scanState->rawMesh)
            ? static_cast<int>(m_session->scanState->rawMesh->triangleCount()) : 0;
        if (m_cards) m_cards->showSmartRoiCard(triCount);
        refreshRibbonCommandStates();
        updateStatus(QStringLiteral("Smart Scan ROI ready (Box / Lasso / Plane Cut / Curved Wand)."));
        return;
    }
    if (cmdId == QLatin1String("surf.auto_quad_wrap")) {
        const bool wasInEdit = isInSubDEditMode();
        TubeCAD::App::SurfaceAutoQuadWrapTool tool(m_session);
        TubeCAD::App::ToolContext ctx;
        tool.onActivate(ctx);
        if (tool.commit()) {
            if (!wasInEdit) enterSubDEditMode(-1);
            else { syncOverlayTopology(); syncTriadToSelection(); syncHeaderAndStatus(); }
            updateStatus(QStringLiteral("Auto-Quad Wrap: %1").arg(tool.liveMetricText()));
        } else {
            updateStatus(QStringLiteral("Auto-Quad Wrap requires a clean Smart Scan ROI first."));
        }
        return;
    }
    if (cmdId == QLatin1String("surf.edit_cage")) {
        if (!isInSubDEditMode()) enterSubDEditMode(-1);
        m_activeSubToolId = cmdId;
        if (m_cards) m_cards->hideAllCards();
        if (m_hideWorkflowCardsCb) m_hideWorkflowCardsCb();
        syncTriadToSelection();
        refreshRibbonCommandStates();
        updateStatus(QStringLiteral("Edit Cage active — [4/5/6/7] Filter · [W] Frame · [A] Additive · [Tab] Box/Smooth"));
        return;
    }
    if (cmdId == QLatin1String("surf.quad_draw")) {
        if (!isInSubDEditMode()) enterSubDEditMode(-1);
        TubeCAD::App::SurfaceQuadDrawTool tool(m_session);
        TubeCAD::App::ToolContext ctx;
        tool.onActivate(ctx);
        tool.onPropertyChanged(QStringLiteral("mode"), 1);
        if (tool.commit()) { syncOverlayTopology(); syncTriadToSelection(); syncHeaderAndStatus(); updateStatus(QStringLiteral("Quad Draw Wrap Around applied (%1 quads).").arg(m_session->activeCage.faceCount())); }
        return;
    }
    if (cmdId == QLatin1String("surf.loop_knife")) {
        if (!isInSubDEditMode()) enterSubDEditMode(-1);
        TubeCAD::App::SurfaceLoopKnifeTool tool(m_session);
        TubeCAD::App::ToolContext ctx;
        tool.onActivate(ctx);
        if (tool.commit()) { syncOverlayTopology(); syncHeaderAndStatus(); updateStatus(QStringLiteral("Insert Edge Loop applied (%1 quads).").arg(m_session->activeCage.faceCount())); }
        return;
    }
    if (cmdId == QLatin1String("surf.bridge_fill")) {
        if (!isInSubDEditMode()) enterSubDEditMode(-1);
        TubeCAD::App::SurfaceBridgeFillTool tool(m_session);
        TubeCAD::App::ToolContext ctx;
        tool.onActivate(ctx);
        if (tool.commit()) { syncOverlayTopology(); syncHeaderAndStatus(); updateStatus(QStringLiteral("Bridge / Subdivide applied (%1 quads).").arg(m_session->activeCage.faceCount())); }
        return;
    }
    if (cmdId == QLatin1String("surf.return_flange")) {
        if (!isInSubDEditMode()) enterSubDEditMode(-1);
        TubeCAD::App::SurfaceReturnFlangeTool tool(m_session);
        TubeCAD::App::ToolContext ctx;
        tool.onActivate(ctx);
        if (tool.commit()) { syncOverlayTopology(); syncHeaderAndStatus(); updateStatus(QStringLiteral("Return Flange (15-25 mm, SubDFlange) applied (%1 quads).").arg(m_session->activeCage.faceCount())); }
        return;
    }
    if (cmdId == QLatin1String("surf.crease_brush")) {
        if (!isInSubDEditMode()) enterSubDEditMode(-1);
        TubeCAD::App::SurfaceCreaseBrushTool tool(m_session);
        TubeCAD::App::ToolContext ctx;
        tool.onActivate(ctx);
        if (tool.commit()) { syncOverlayTopology(); updateStatus(QStringLiteral("Crease Brush [C] applied with Auto-Fade Dart Tips.")); }
        return;
    }
    if (cmdId == QLatin1String("surf.live_symmetry")) {
        if (!isInSubDEditMode()) enterSubDEditMode(-1);
        TubeCAD::App::SurfaceLiveSymmetryTool tool(m_session);
        TubeCAD::App::ToolContext ctx;
        tool.onActivate(ctx);
        if (tool.commit()) { syncOverlayTopology(); syncHeaderAndStatus(); refreshRibbonCommandStates(); updateStatus(QStringLiteral("Live Symmetry [M]: %1").arg(tool.liveMetricText())); }
        return;
    }
    if (cmdId == QLatin1String("surf.flatten_pin")) {
        if (!isInSubDEditMode()) enterSubDEditMode(-1);
        m_activeSubToolId = cmdId;
        if (m_hideWorkflowCardsCb) m_hideWorkflowCardsCb();
        if (m_cards) {
            m_cards->showFlattenPinMatchCard(
                static_cast<int>(m_session->activeCage.pinnedVertices().size()),
                static_cast<int>(m_session->activeCage.freePullVertices().size()));
        }
        refreshRibbonCommandStates();
        updateStatus(QStringLiteral("Flatten / Pin / CAD Match card opened."));
        return;
    }
    if (m_workflowCmdHandler && m_workflowCmdHandler(cmdId, checked)) {
        return;
    }
}

void SurfaceSubDController::handleWave2RoadmapNotice(const QString& label, const QString& wave1Alternative)
{
    if (!wave1Alternative.isEmpty()) {
        updateStatus(QStringLiteral("[Wave 2 Roadmap] %1 — Wave 1 alternative: %2").arg(label, wave1Alternative));
    } else {
        updateStatus(QStringLiteral("[Wave 2 Roadmap] %1 — deferred to Surface Wave 2; use Wave 1 Surface / Sub-D tools.").arg(label));
    }
}

void SurfaceSubDController::handleSmartRoiApply(int modeIdx, double dihedralDeg, bool antiBleed,
                                                bool fillPinholes, bool keepHoles, bool chainAutoQuad)
{
    if (!m_session) return;
    TubeCAD::App::SurfaceSmartRoiTool tool(m_session);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("roiMode"), modeIdx);
    tool.onPropertyChanged(QStringLiteral("maxDihedralDeg"), dihedralDeg);
    tool.onPropertyChanged(QStringLiteral("antiBleed"), antiBleed);
    tool.onPropertyChanged(QStringLiteral("fillPinholes"), fillPinholes);
    tool.onPropertyChanged(QStringLiteral("preserveHoles"), keepHoles);
    if (tool.commit()) {
        updateStatus(QStringLiteral("Smart Scan ROI: %1").arg(tool.liveMetricText()));
        if (chainAutoQuad) handleCommand(QStringLiteral("surf.auto_quad_wrap"));
    } else {
        updateStatus(QStringLiteral("Smart Scan ROI: %1").arg(tool.liveMetricText()));
    }
}

void SurfaceSubDController::handleFlattenApply(int planeModeIdx, bool tagFlatPad)
{
    if (!isInSubDEditMode()) return;
    TubeCAD::App::SurfaceFlattenPinMatchTool tool(m_session);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("mode"), 0);
    tool.onPropertyChanged(QStringLiteral("planeMode"), planeModeIdx);
    Q_UNUSED(tagFlatPad);
    if (tool.commit()) {
        syncOverlayTopology();
        updateStatus(tool.liveMetricText());
    }
}

void SurfaceSubDController::handleZoneBrushMode(int zoneMode)
{
    if (!isInSubDEditMode()) return;
    TubeCAD::App::SurfaceFlattenPinMatchTool tool(m_session);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("mode"), std::clamp(zoneMode, 0, 2) + 1);
    if (tool.commit()) {
        syncOverlayTopology();
        updateStatus(tool.liveMetricText());
    }
}

void SurfaceSubDController::handleCadMatchApply(bool g1Continuous, bool deleteAndKnit)
{
    if (!isInSubDEditMode()) return;
    TubeCAD::App::SurfaceFlattenPinMatchTool tool(m_session);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("mode"), 4);
    tool.onPropertyChanged(QStringLiteral("g1Continuous"), g1Continuous);
    tool.onPropertyChanged(QStringLiteral("deleteAndKnit"), deleteAndKnit);
    if (tool.commit()) {
        syncOverlayTopology();
        syncTriadToSelection();
    }
    updateStatus(tool.liveMetricText());
}

void SurfaceSubDController::handleRmbAction(const QString& actionKey)
{
    if (actionKey == QLatin1String("select_loop") || actionKey == QLatin1String("select_ring")) {
        if (!isInSubDEditMode() || m_session->activeCage.faces().empty()) return;
        SubDCore::EdgePair seed = !m_session->selectedEdges.empty()
            ? m_session->selectedEdges.front()
            : SubDCore::EdgePair{m_session->activeCage.faces()[0][0], m_session->activeCage.faces()[0][1]};
        const auto edges = (actionKey == QLatin1String("select_loop"))
            ? SubDCagePicker::selectEdgeLoop(m_session->activeCage, seed)
            : SubDCagePicker::selectEdgeRing(m_session->activeCage, seed);
        setSelectedEdges(edges);
        updateStatus(QStringLiteral("Selected %1 edge(s).").arg(edges.size()));
    } else if (actionKey == QLatin1String("subdivide") || actionKey == QLatin1String("bridge")) {
        handleCommand(QStringLiteral("surf.bridge_fill"));
    } else if (actionKey == QLatin1String("autofade_darts")) {
        if (!isInSubDEditMode()) return;
        m_session->pushLocalUndoSnapshot();
        const auto res = SubDCore::SubDTopologyOps::autoFadeDartTips(m_session->activeCage);
        syncOverlayTopology();
        updateStatus(QStringLiteral("Auto-Fade Dart Tips: %1 dart(s) faded.").arg(res.fadedDartTipCount));
    } else if (actionKey == QLatin1String("flip_normals")) {
        if (!isInSubDEditMode()) return;
        m_session->pushLocalUndoSnapshot();
        SubDCore::SubDTopologyOps::flipNormals(m_session->activeCage, m_session->selectedFaces);
        syncOverlayTopology();
        updateStatus(QStringLiteral("Flipped Sub-D cage normals."));
    } else if (actionKey == QLatin1String("toggle_symmetry")) {
        if (m_session && m_session->liveSymmetryActive) {
            m_session->liveSymmetryActive = false;
            syncOverlayTopology();
            refreshRibbonCommandStates();
            updateStatus(QStringLiteral("Live Symmetry disabled (both halves kept)."));
        } else {
            handleCommand(QStringLiteral("surf.live_symmetry"));
        }
    } else if (actionKey == QLatin1String("insert_loop")) handleCommand(QStringLiteral("surf.loop_knife"));
    else if (actionKey == QLatin1String("return_flange")) handleCommand(QStringLiteral("surf.return_flange"));
    else if (actionKey == QLatin1String("crease_60")) handleCommand(QStringLiteral("surf.crease_brush"));
    else if (actionKey == QLatin1String("flatten")) handleFlattenApply(0, true);
    else if (actionKey == QLatin1String("pin_zone")) handleZoneBrushMode(0);
    else if (actionKey == QLatin1String("dissolve")) handleDeleteOrDissolve(true);
    else if (actionKey == QLatin1String("delete")) handleDeleteOrDissolve(false);
    else if (actionKey == QLatin1String("finish")) finishSubDSession();
}

void SurfaceSubDController::handleSubDShortcut(int qtKey)
{
    if (!isInSubDEditMode()) return;
    switch (qtKey) {
    case Qt::Key_W:
        if (m_triadGizmo) m_triadGizmo->cycleFrame();
        break;
    case Qt::Key_G:
        m_session->snapMagnetEnabled = !m_session->snapMagnetEnabled;
        updateStatus(QStringLiteral("Snap-to-Scan Magnet [G]: %1")
                         .arg(m_session->snapMagnetEnabled ? QStringLiteral("ON") : QStringLiteral("OFF")));
        break;
    case Qt::Key_C: handleCommand(QStringLiteral("surf.crease_brush")); break;
    case Qt::Key_B: handleCommand(QStringLiteral("surf.bridge_fill")); break;
    case Qt::Key_M: handleCommand(QStringLiteral("surf.live_symmetry")); break;
    case Qt::Key_K:
    case Qt::Key_H:
    case Qt::Key_Z:
    case Qt::Key_T:
        if (m_workflowShortcutHandler && m_workflowShortcutHandler(qtKey)) break;
        if (qtKey == Qt::Key_H && m_overlay) m_overlay->setVisible(!m_overlay->isVisible());
        break;
    default: break;
    }
}

void SurfaceSubDController::handleDeleteOrDissolve(bool dissolve)
{
    if (!isInSubDEditMode()) return;
    TubeCAD::App::SurfaceBridgeFillTool tool(m_session);
    TubeCAD::App::ToolContext ctx;
    tool.onActivate(ctx);
    tool.onPropertyChanged(QStringLiteral("action"), dissolve ? 1 : 2);
    if (tool.commit()) {
        syncOverlayTopology();
        syncHeaderAndStatus();
        updateStatus(dissolve ? QStringLiteral("Dissolved Sub-D selection.") : QStringLiteral("Deleted Sub-D selection."));
    }
}

void SurfaceSubDController::refreshRibbonCommandStates()
{
    if (!m_ribbon) return;
    const bool active = isInSubDEditMode();
    static const QStringList kEditOnlyIds = {
        QStringLiteral("surf.loop_knife"), QStringLiteral("surf.bridge_fill"),
        QStringLiteral("surf.return_flange"), QStringLiteral("surf.crease_brush"),
        QStringLiteral("surf.live_symmetry"), QStringLiteral("surf.flatten_pin")
    };
    for (const QString& id : kEditOnlyIds) {
        if (QToolButton* btn = m_ribbon->actionButton(id)) {
            btn->setEnabled(active);
        }
    }
    m_ribbon->setActionChecked(QStringLiteral("surf.edit_cage"), active && m_activeSubToolId == QLatin1String("surf.edit_cage"));
    m_ribbon->setActionChecked(QStringLiteral("surf.quad_draw"), active && m_activeSubToolId == QLatin1String("surf.quad_draw"));
    m_ribbon->setActionChecked(QStringLiteral("surf.crease_brush"), active && m_activeSubToolId == QLatin1String("surf.crease_brush"));
    m_ribbon->setActionChecked(QStringLiteral("surf.live_symmetry"), active && m_session && m_session->liveSymmetryActive);
}

void SurfaceSubDController::setViewportHost(QWidget* host)
{
    m_viewportHost = host;
    if (host) {
        m_cards = std::make_unique<SurfaceSubDModelingCards>(host, this);
        m_cards->applyTheme(m_darkSky);
        wireModelingCardSignals();
    }
}

void SurfaceSubDController::setSelectionFilterMode(int modeIdx)
{
    if (!m_session) return;
    m_session->filterModeIndex = std::clamp(modeIdx, 0, 3);
    static const char* kNames[4] = {"Any [4]", "Vertex [5]", "Edge [6]", "Face [7]"};
    updateStatus(QStringLiteral("Sub-D Filter: %1").arg(QString::fromLatin1(kNames[m_session->filterModeIndex])));
}

void SurfaceSubDController::setSelectedVertices(const std::vector<int>& verts)
{
    if (!m_session) return;
    m_session->selectedVertices = verts;
    if (m_overlay) m_overlay->setSelection(m_session->selectedVertices, m_session->selectedEdges, m_session->selectedFaces);
    syncTriadToSelection();
}

void SurfaceSubDController::setSelectedEdges(const std::vector<SubDCore::EdgePair>& edges)
{
    if (!m_session) return;
    m_session->selectedEdges = edges;
    if (m_overlay) m_overlay->setSelection(m_session->selectedVertices, m_session->selectedEdges, m_session->selectedFaces);
    syncTriadToSelection();
}

void SurfaceSubDController::setSelectedFaces(const std::vector<int>& faces)
{
    if (!m_session) return;
    m_session->selectedFaces = faces;
    if (m_overlay) m_overlay->setSelection(m_session->selectedVertices, m_session->selectedEdges, m_session->selectedFaces);
    syncTriadToSelection();
}

bool SurfaceSubDController::performLocalUndo()
{
    if (!isInSubDEditMode() || !m_session->localUndo()) return false;
    syncOverlayTopology();
    syncTriadToSelection();
    syncHeaderAndStatus();
    if (m_cageEditedHandler) m_cageEditedHandler();
    updateStatus(QStringLiteral("Sub-D Local Undo (%1 steps left)").arg(m_session->localUndoCount()));
    return true;
}

bool SurfaceSubDController::performLocalRedo()
{
    if (!isInSubDEditMode() || !m_session->localRedo()) return false;
    syncOverlayTopology();
    syncTriadToSelection();
    syncHeaderAndStatus();
    if (m_cageEditedHandler) m_cageEditedHandler();
    updateStatus(QStringLiteral("Sub-D Local Redo"));
    return true;
}

bool SurfaceSubDController::commitConvertedResultFromWorker(
    const TubeCAD::SurfaceBRep::BRepConversionResult& result,
    const QString& sourceCageSha256)
{
    if (!isInSubDEditMode()) return false;
    m_pendingWorkerBRep = result;
    m_pendingWorkerSha = sourceCageSha256;
    m_bypassAsyncFinish = true;
    const bool ok = finishSubDSession();
    m_bypassAsyncFinish = false;
    return ok;
}

} // namespace TubeCAD::AppShell
