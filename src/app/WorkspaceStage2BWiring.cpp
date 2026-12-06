// src/app/WorkspaceStage2BWiring.cpp
// Stage 2B live workbench integration: CadWorkspaceDocument, local FlightRecorder (.tctrace.jsonl),
// UndoFlightRecorderBridge, Sketch conflict UI sync, and coalesced Instant3D/Sketch drag trace hooks.
#include "WorkspaceStage2BWiring.h"

#include "MainWindow.h"
#include "MainWindowWorkbenchWiring.h"
#include "FusionShellController.h"
#include "ParametricHistoryController.h"
#include "ProjectPersistenceController.h"
#include "ScanPrepController.h"
#include "SketchConstraintController.h"
#include "SketchFabController.h"
#include "SketchFastAssistant.h"
#include "SketchSessionController.h"
#include "SolidToolController.h"
#include "SpatialCopilotController.h"
#include "SpatialCopilotLiveContextWiring.h"
#include "TubeFrameController.h"
#include "ui/SketchToolbar.h"
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#ifdef TUBECAD_NEW_MODEL
#include "ui/FeatureTreeWidget.h"
#include <TubeCAD/App/Commands/UndoFlightRecorderBridge.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Shell/WorkflowRibbonBar.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/FlightRecorder.h>
#include <vtkRenderer.h>
#endif

#include <QAction>
#include <QMenu>
#include <QMenuBar>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUndoStack>

#include <memory>

namespace TubeCAD::AppShell {

namespace {
#ifdef TUBECAD_NEW_MODEL

void syncSketchToolbarStatus(SketchToolbar* toolbar, const TubeCAD::Model::Sketch* sk)
{
    if (!toolbar || !sk) return;
    if (!sk->conflictingConstraintIds().empty()) {
        toolbar->updateConflictDiagnostics(sk->conflictingConstraintIds());
    } else {
        toolbar->updateDOF(sk->degreesOfFreedom());
    }
}

class WorkspaceStage2BCoordinator final : public QObject {
public:
    WorkspaceStage2BCoordinator(TubeCAD::Model::PartDocument* doc,
                                QUndoStack* undoStack,
                                SketchSessionController* sketchSession,
                                SketchFabController* sketchFab,
                                SketchFastAssistant* sketchFast,
                                SketchInteractorStyle* sketchStyle,
                                SketchVisualizer* sketchVis,
                                SketchToolbar* sketchToolbar,
                                SolidToolController* solidCtrl,
                                ParametricHistoryController* historyCtrl,
                                QObject* parent)
        : QObject(parent)
        , m_doc(doc)
        , m_sketchSession(sketchSession)
        , m_sketchFab(sketchFab)
        , m_sketchFast(sketchFast)
        , m_sketchStyle(sketchStyle)
        , m_sketchVis(sketchVis)
        , m_sketchToolbar(sketchToolbar)
        , m_solidCtrl(solidCtrl)
        , m_historyCtrl(historyCtrl)
        , m_recorder(std::make_unique<TubeCAD::Workspace::FlightRecorder>(
              TubeCAD::Workspace::FlightRecorder::defaultSessionTracePath(), true))
        , m_workspaceDoc(std::make_unique<TubeCAD::Workspace::CadWorkspaceDocument>(doc))
        , m_bridge(new TubeCAD::App::UndoFlightRecorderBridge(doc, undoStack, m_recorder.get(), this))
    {
        m_workspaceDoc->setFlightRecorder(m_recorder.get());
    }

    ~WorkspaceStage2BCoordinator() override
    {
        if (m_recorder) m_recorder->flush();
    }

    TubeCAD::Workspace::FlightRecorder* recorder() const noexcept { return m_recorder.get(); }
    TubeCAD::Workspace::CadWorkspaceDocument* workspaceDoc() const noexcept { return m_workspaceDoc.get(); }
    TubeCAD::App::UndoFlightRecorderBridge* bridge() const noexcept { return m_bridge; }

    void onPointDragStarted(int sketchId, int pointId)
    {
        if (m_bridge) {
            m_bridge->beginLiveSketchDrag(sketchId, QStringLiteral("Drag Sketch Point #%1").arg(pointId));
        }
    }

    void onPointDragUpdated(int sketchId, int)
    {
        if (m_bridge && m_bridge->isLiveSketchDragActive()) {
            m_bridge->updateLiveSketchDrag(sketchId);
        }
        if (m_sketchSession && m_sketchSession->currentSketch()) {
            syncSketchToolbarStatus(m_sketchToolbar, m_sketchSession->currentSketch());
        }
    }

    void onPointDragFinished(int sketchId, int)
    {
        if (!m_bridge || !m_bridge->isLiveSketchDragActive()) return;
        QPointer<WorkspaceStage2BCoordinator> self(this);
        m_bridge->commitLiveSketchDragOnRelease(sketchId, [self, sketchId]() {
            if (!self || !self->m_doc) return;
            auto* liveSk = self->m_doc->sketch(sketchId);
            if (self->m_sketchVis && self->m_sketchSession && self->m_sketchSession->currentSketch() == liveSk) {
                self->m_sketchVis->updateAll();
                self->m_sketchVis->updateDimensions();
            }
            syncSketchToolbarStatus(self->m_sketchToolbar, liveSk);
            if (self->m_sketchFast) self->m_sketchFast->refreshCommittedBadges();
            if (self->m_solidCtrl) self->m_solidCtrl->forceRefreshViews();
            if (self->m_historyCtrl) self->m_historyCtrl->syncTreeAndTimelineState();
        });
    }

    void onPointDragCancelled(int)
    {
        if (m_bridge && m_bridge->isLiveSketchDragActive()) {
            m_bridge->cancelLiveSketchDrag();
        }
    }

    void onSketchModifiedFromCanvas()
    {
        auto* sk = m_sketchSession ? m_sketchSession->currentSketch() : nullptr;
        if (!sk) return;
        syncSketchToolbarStatus(m_sketchToolbar, sk);
        if (m_bridge && !m_bridge->isLiveSketchDragActive()) {
            m_bridge->syncExternalBaseline();
        }
    }

private:
    QPointer<TubeCAD::Model::PartDocument> m_doc;
    QPointer<SketchSessionController> m_sketchSession;
    QPointer<SketchFabController> m_sketchFab;
    QPointer<SketchFastAssistant> m_sketchFast;
    QPointer<SketchInteractorStyle> m_sketchStyle;
    QPointer<SketchVisualizer> m_sketchVis;
    QPointer<SketchToolbar> m_sketchToolbar;
    QPointer<SolidToolController> m_solidCtrl;
    QPointer<ParametricHistoryController> m_historyCtrl;
    std::unique_ptr<TubeCAD::Workspace::FlightRecorder> m_recorder;
    std::unique_ptr<TubeCAD::Workspace::CadWorkspaceDocument> m_workspaceDoc;
    TubeCAD::App::UndoFlightRecorderBridge* m_bridge = nullptr;
};

#endif
} // namespace

void wireWorkspaceStage2B(const MainWindowWorkbenchRefs& r,
                          ParametricHistoryController* historyCtrl,
                          SketchFastAssistant* sketchFast)
{
#ifdef TUBECAD_NEW_MODEL
    MainWindow* mw = r.mainWindow;
    TubeCAD::Model::PartDocument* doc = r.partDocument ? *r.partDocument : nullptr;
    QUndoStack* undo = r.undoStack ? *r.undoStack : nullptr;
    if (!mw || !doc) return;

    SketchSessionController* ss = r.sketchSessionController ? *r.sketchSessionController : nullptr;
    SketchFabController* sf = r.sketchFabController ? *r.sketchFabController : nullptr;
    SketchInteractorStyle* style = r.sketchInteractorStyle ? r.sketchInteractorStyle->GetPointer() : nullptr;
    SketchVisualizer* vis = r.sketchVisualizer ? *r.sketchVisualizer : nullptr;
    SolidToolController* stc = r.solidToolController ? *r.solidToolController : nullptr;

    auto* coord = new WorkspaceStage2BCoordinator(
        doc, undo, ss, sf, sketchFast, style, vis, r.sketchToolbar, stc, historyCtrl, mw);
    auto* recorder = coord->recorder();

    if (style) {
        QObject::connect(style, &SketchInteractorStyle::pointDragStarted,
                         coord, &WorkspaceStage2BCoordinator::onPointDragStarted);
        QObject::connect(style, &SketchInteractorStyle::pointDragUpdated,
                         coord, &WorkspaceStage2BCoordinator::onPointDragUpdated);
        QObject::connect(style, &SketchInteractorStyle::pointDragFinished,
                         coord, &WorkspaceStage2BCoordinator::onPointDragFinished);
        QObject::connect(style, &SketchInteractorStyle::pointDragCancelled,
                         coord, &WorkspaceStage2BCoordinator::onPointDragCancelled);
        QObject::connect(style, &SketchInteractorStyle::sketchModified,
                         coord, &WorkspaceStage2BCoordinator::onSketchModifiedFromCanvas);
    }
    if (ss) {
        QObject::connect(ss, &SketchSessionController::sketchModeEntered, coord, [coord, ss, tb = r.sketchToolbar]() {
            if (coord->bridge()) coord->bridge()->syncExternalBaseline();
            if (ss && ss->currentSketch()) syncSketchToolbarStatus(tb, ss->currentSketch());
        });
    }
    if (historyCtrl) {
        historyCtrl->setFlightRecorder(recorder);
    }

    if (r.persistenceController && *r.persistenceController) {
        ProjectPersistenceController* pc = *r.persistenceController;
        QObject::connect(pc, &ProjectPersistenceController::projectPathChanged, coord, [coord](const QString&) {
            if (coord->bridge()) coord->bridge()->syncExternalBaseline();
        });
        QObject::connect(pc, &ProjectPersistenceController::shopExportSucceeded, coord,
                         [doc, recorder](const QString& exportKind) {
            if (doc && recorder && recorder->isEnabled()) {
                recorder->recordShopVerifiedMilestone(
                    TubeCAD::Model::CadTransactionExecutor::computeDocumentStateHash(*doc), exportKind);
            }
        });
    }

    if (r.sketchConstraintController && *r.sketchConstraintController) {
        SketchConstraintController* sc = *r.sketchConstraintController;
        QPointer<SolidToolController> stcGuard(stc);
        QPointer<ParametricHistoryController> histGuard(historyCtrl);
        QPointer<SketchFastAssistant> fastGuard(sketchFast);
        sc->setUndoContext(undo, doc, recorder, [stcGuard, histGuard, fastGuard]() {
            if (fastGuard) fastGuard->refreshCommittedBadges();
            if (stcGuard) stcGuard->forceRefreshViews();
            if (histGuard) histGuard->syncTreeAndTimelineState();
        });
        if (sketchFast) {
            QObject::connect(sc, &SketchConstraintController::sketchConstraintsChanged,
                             sketchFast, [sketchFast](int) { sketchFast->refreshCommittedBadges(); });
        }
        if (r.sketchToolbar) {
            QObject::connect(r.sketchToolbar, &SketchToolbar::tangentConstraint,
                             sc, &SketchConstraintController::onTangentConstraint);
        }
        if (style) {
            QPointer<SketchConstraintController> scGuard(sc);
            style->setDimensionUndoHooks(
                [scGuard](int entityId, bool asDiameter, double val) -> int {
                    if (!scGuard) return -1;
                    return asDiameter ? scGuard->addDiameterDimensionUndoable(entityId, val)
                                      : scGuard->addSmartDimensionUndoable(entityId, -1, val);
                },
                [scGuard](int e1, int e2, double val) -> int {
                    return scGuard ? scGuard->addSmartDimensionUndoable(e1, e2, val) : -1;
                },
                [scGuard](int dimId, double newVal) -> bool {
                    return scGuard ? scGuard->editDimensionValueUndoable(dimId, newVal) : false;
                });
        }
    }

    if (QMenuBar* mb = mw->menuBar()) {
        QMenu* targetMenu = nullptr;
        for (QAction* act : mb->actions()) {
            if (act && act->menu() && act->text().contains(QLatin1String("Help"), Qt::CaseInsensitive)) {
                targetMenu = act->menu();
                break;
            }
        }
        if (!targetMenu) targetMenu = mb->addMenu(QObject::tr("&Tools"));
        targetMenu->addSeparator();
        QAction* toggleTraceAct = targetMenu->addAction(QObject::tr("Local FlightRecorder (.tctrace.jsonl)"));
        toggleTraceAct->setCheckable(true);
        toggleTraceAct->setChecked(recorder->isEnabled());
        auto statusCb = r.statusCallback;
        QObject::connect(toggleTraceAct, &QAction::toggled, mw, [recorder, statusCb](bool on) {
            recorder->setEnabled(on);
            if (statusCb) {
                statusCb(on ? QStringLiteral("Local FlightRecorder enabled: %1").arg(recorder->traceFilePath())
                            : QStringLiteral("Local FlightRecorder paused (0 disk writes)."));
            }
        });
    }

    // Stage 4B (M-AI-09): Spatial Co-Pilot UX (L0..L3) + Local IPC Bridge (0 MainWindow.cpp bloat)
    ScanPrepController* spc = r.scanPrepController ? *r.scanPrepController : nullptr;
    TubeFrameController* tfc = r.tubeFrameController ? *r.tubeFrameController : nullptr;
    vtkRenderer* vtkRen = r.vtkWidget ? r.vtkWidget->getRenderer() : nullptr;

    auto* copilot = new TubeCAD::SpatialCopilotController(
        coord->workspaceDoc(), undo, recorder, r.vtkWidget, vtkRen, mw);
    copilot->setStatusMessageCallback(r.statusCallback);

#ifdef TUBECAD_HAS_FUSION_SHELL
    if (r.fusionShell) {
        if (auto* tl = r.fusionShell->timelineBar()) {
            tl->insertPromptRightWidget(copilot->modeStripWidget());
        }
        copilot->applyTheme(r.fusionShell->currentThemeDisplayName().contains(QLatin1String("Dark"), Qt::CaseInsensitive));
        QObject::connect(r.fusionShell, &FusionShellController::themeDisplayUpdated,
                         copilot, [copilot](const QString& themeName) {
            copilot->applyTheme(themeName.contains(QLatin1String("Dark"), Qt::CaseInsensitive));
        });
    }
#endif

    QPointer<SolidToolController> stcPtr(stc);
    QPointer<ParametricHistoryController> histPtr(historyCtrl);
    QPointer<SketchFastAssistant> fastPtr(sketchFast);
    QPointer<TubeFrameController> tfcPtr(tfc);
    auto* wsDocRaw = coord->workspaceDoc();

    copilot->setSyncAllViewsCallback([stcPtr, histPtr, fastPtr, tfcPtr, wsDocRaw, ss]() {
        if (fastPtr) fastPtr->refreshCommittedBadges();
        if (ss) ss->updateFeatureVisualization();
        if (stcPtr) stcPtr->forceRefreshViews();
        if (histPtr) histPtr->syncTreeAndTimelineState();
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
        if (tfcPtr && wsDocRaw) {
            tfcPtr->restoreAssemblyState(wsDocRaw->tubeAssembly(), wsDocRaw->hiddenTubeMemberIds());
        }
#endif
    });

    copilot->setTuneInCardV2Callback(
        [histPtr, tfcPtr, fs = r.fusionShell, undoPtr = QPointer<QUndoStack>(undo)](
            int createdFeatureId, const std::vector<int>& createdTubeMemberIds, const TubeCAD::Model::CadTransaction& tx) {
            TuneInCardV2Context tCtx{fs, histPtr.data(), tfcPtr.data(), undoPtr.data()};
            routeCopilotTuneInCardV2(tCtx, createdFeatureId, createdTubeMemberIds, tx);
        });

    auto syncScanAndCropToCopilot = [spc, tfc, wsDocRaw, copilot]() {
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
        if (!wsDocRaw || !copilot) return;
        if (spc) {
            if (auto st = spc->sessionState()) {
                wsDocRaw->scanState().hasState = true;
                wsDocRaw->scanState().transform = st->transform;
                wsDocRaw->scanState().cropActive = st->cropActive;
                wsDocRaw->scanState().cropBox = st->cropBox;
                wsDocRaw->setRawScanResources(st->rawMesh, st->bvh);
                if (st->cropActive && st->cropBox.valid && copilot->ipcBridge()) {
                    const Eigen::Vector3d cMin = st->transform.rawToWorld(
                        Eigen::Vector3d(st->cropBox.min[0], st->cropBox.min[1], st->cropBox.min[2]));
                    const Eigen::Vector3d cMax = st->transform.rawToWorld(
                        Eigen::Vector3d(st->cropBox.max[0], st->cropBox.max[1], st->cropBox.max[2]));
                    copilot->ipcBridge()->setRoiBoxMm(true, cMin.cwiseMin(cMax), cMin.cwiseMax(cMax));
                } else if (copilot->ipcBridge()) {
                    copilot->ipcBridge()->clearRoiBoxMm();
                }
            }
        }
        if (tfc && tfc->session()) {
            wsDocRaw->tubeAssembly() = tfc->session()->assembly;
            wsDocRaw->hiddenTubeMemberIds() = tfc->hiddenMemberIds();
        }
        copilot->notifyScanUpdated();
#endif
    };

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (spc) {
        QObject::connect(spc, &ScanPrepController::scanBvhReady, copilot, syncScanAndCropToCopilot);
    }
    if (tfc) {
        QObject::connect(tfc, &TubeFrameController::assemblyUpdated, copilot, [tfc, wsDocRaw, copilot]() {
            if (auto sess = tfc->session(); sess && wsDocRaw) {
                wsDocRaw->tubeAssembly() = sess->assembly;
                wsDocRaw->hiddenTubeMemberIds() = tfc->hiddenMemberIds();
                copilot->evaluateSilentAssist();
                if (copilot->level() == TubeCAD::Workspace::CopilotLevel::L2_GhostAutoComplete &&
                    !copilot->hasActiveGhostPreview()) {
                    copilot->proposeContextualAutoComplete();
                }
            }
        });
        if (tfc->coordinator()) {
            QObject::connect(tfc->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                             copilot, [copilot](const QString& cmd) {
                if (!cmd.isEmpty()) copilot->dismissGhostOnUserAction();
            });
        }
    }
    if (stc && stc->coordinator()) {
        QObject::connect(stc->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                         copilot, [copilot](const QString& cmd) {
            if (!cmd.isEmpty()) copilot->dismissGhostOnUserAction();
        });
    }
    if (r.fusionShell && r.fusionShell->sceneBrowser()) {
        QObject::connect(r.fusionShell->sceneBrowser(), &TubeCAD::UI::SceneBrowserPanel::itemSelected,
                         copilot, [copilot](const QString& itemId) {
            if (itemId.startsWith(QLatin1String("tubeframe_"))) {
                copilot->selectBodyOrTubeForContext(-1, -1, itemId.mid(10).toInt());
            } else if (itemId.startsWith(QLatin1String("body_"))) {
                copilot->selectBodyOrTubeForContext(-1, itemId.mid(5).toInt(), -1);
            } else if (itemId.startsWith(QLatin1String("feature_"))) {
                copilot->selectBodyOrTubeForContext(itemId.mid(8).toInt(), -1, -1);
            }
        });
    }
    if (r.featureTreeWidget && *r.featureTreeWidget) {
        QObject::connect(*r.featureTreeWidget, &FeatureTreeWidget::featureSelected,
                         copilot, [copilot](TubeCAD::Model::IFeature* f) {
            if (f) copilot->selectBodyOrTubeForContext(f->id(), -1, -1);
        });
    }
    if (r.persistenceController && *r.persistenceController) {
        QObject::connect(*r.persistenceController, &ProjectPersistenceController::projectPathChanged,
                         copilot, [copilot, syncScanAndCropToCopilot](const QString&) {
            copilot->cancelActiveQueryAndClearGhost();
            syncScanAndCropToCopilot();
        });
    }
    if (r.vtkWidget) {
        installCopilotViewportProbeFilter(r.vtkWidget, ss, wsDocRaw, copilot);
    }
#endif

    if (ss) {
        QObject::connect(ss, &SketchSessionController::sketchModeEntered, copilot, [copilot]() {
            copilot->dismissGhostOnUserAction();
        });
        QObject::connect(ss, &SketchSessionController::sketchModeExited, copilot, [copilot]() {
            copilot->evaluateSilentAssist();
            if (copilot->level() == TubeCAD::Workspace::CopilotLevel::L2_GhostAutoComplete &&
                !copilot->hasActiveGhostPreview()) {
                copilot->proposeContextualAutoComplete();
            }
        });
    }
    if (style) {
        QObject::connect(style, &SketchInteractorStyle::sketchModified, copilot, [copilot]() {
            copilot->dismissGhostOnUserAction();
            copilot->evaluateSilentAssist();
        });
    }
    if (undo) {
        QObject::connect(undo, &QUndoStack::indexChanged, copilot, [copilot, syncScanAndCropToCopilot](int) {
            syncScanAndCropToCopilot();
        });
    }
#else
    Q_UNUSED(r);
    Q_UNUSED(historyCtrl);
    Q_UNUSED(sketchFast);
#endif
}

} // namespace TubeCAD::AppShell
