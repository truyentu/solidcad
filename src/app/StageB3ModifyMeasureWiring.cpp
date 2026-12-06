// src/app/StageB3ModifyMeasureWiring.cpp
#include "StageB3ModifyMeasureWiring.h"

#include "CadEvaluateAndSketchPlaneController.h"
#include "FusionShellController.h"
#include "MainWindow.h"
#include "MainWindowWorkbenchWiring.h"
#include "ScanDatumController.h"
#include "ScanPrepController.h"
#include "SelectOtherAndGestureController.h"
#include "SolidFaceSketchCoordinator.h"
#include "SolidToolController.h"
#include "SpatialCopilotController.h"
#include "StageB3SolidToolsRegistration.h"
#include "StageB4TubeAndScanWiring.h"
#include "TubeFrameController.h"
#include "UniversalMeasureController.h"
#include "viewer/MoveBodyTriadGizmo.h"
#include "viewer/ReferencePlaneVisualizer.h"
#include "viewer/VTKViewerWidget.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Model/Analysis/UniversalMeasureEngine.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TopoDS.hxx>
#include <solid/MoveCopyBodyTool.h>
#include <tube/TubeToolSession.h>

#include <QObject>
#include <QShortcut>
#endif

namespace TubeCAD::AppShell {

void wireStageB3ModifyAndMeasure(
    const MainWindowWorkbenchRefs& r,
    SelectOtherAndGestureController* selGestureCtrl,
    CadEvaluateAndSketchPlaneController* evalCtrl)
{
    Q_UNUSED(selGestureCtrl);
    Q_UNUSED(evalCtrl);
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* mw = r.mainWindow;
    auto* fs = r.fusionShell;
    auto* st = r.solidToolController ? *r.solidToolController : nullptr;
    auto* tf = r.tubeFrameController ? *r.tubeFrameController : nullptr;
    auto* doc = r.partDocument ? *r.partDocument : nullptr;
    if (!mw || !fs) return;

    // 1. Register Stage B-3 Ribbon / Command actions on FusionShellController
    auto registerSolidAction = [fs, st](const QString& cmdId) {
        if (!st) return;
        fs->registerCommand(cmdId, [st, cmdId](bool) {
            st->activateTool(cmdId);
        });
    };
    registerSolidAction(QStringLiteral("part.combine"));
    registerSolidAction(QStringLiteral("part.mirror_3d"));

    // 2. Wire FloatingCommandCard chips, pick slot switches, and selection intent for Stage B-3 solid tools
    if (st) {
        auto statusCb = r.statusCallback;
        QObject::connect(st, &SolidToolController::activeToolLifecycleChanged,
                         mw, [st, fs](const QString& cmdId) {
            if (!cmdId.isEmpty() && fs && fs->floatingCommandCard()) {
                syncStageB3CardChips(st->activeInteractiveTool(), fs->floatingCommandCard());
            }
        });
        if (auto* card = fs->floatingCommandCard()) {
            QObject::connect(card, &TubeCAD::UI::FloatingCommandCard::selectionChipRemoved,
                             mw, [st, card, statusCb](int slotIndex, int chipIndex) {
                if (!st || !st->hasActiveTool()) return;
                QString msg;
                if (handleStageB3ChipRemoved(st->activeInteractiveTool(), card, slotIndex, chipIndex, msg)) {
                    st->refreshLivePreview();
                    if (statusCb && !msg.isEmpty()) statusCb(msg);
                }
            });
            QObject::connect(card, &TubeCAD::UI::FloatingCommandCard::selectionIntentChanged,
                             mw, [st, statusCb](int mode) {
                if (!st || !st->hasActiveTool()) return;
                QString msg;
                if (handleStageB3SelectionIntent(st->activeInteractiveTool(), mode, msg)) {
                    if (statusCb && !msg.isEmpty()) statusCb(msg);
                }
            });
            QObject::connect(card, &TubeCAD::UI::FloatingCommandCard::pickSlotSelected,
                             mw, [st](int slotIndex) {
                if (st && st->hasActiveTool()) {
                    handleStageB3PickSlotSelected(st->activeInteractiveTool(), slotIndex);
                }
            });
        }

        // 2b. B3-04e: Wire 3D RGB Triad Gizmo 2-way with TransformBodyTool (Move / Copy Body)
        auto* triad = new MoveBodyTriadGizmo(r.vtkWidget, mw);
        auto syncTriad = [st, triad]() {
            if (!st || !st->hasActiveTool()) { triad->hide(); return; }
            auto* xf = dynamic_cast<TubeCAD::App::TransformBodyTool*>(st->activeInteractiveTool());
            Eigen::Vector3d center;
            if (xf && xf->bodyCenterWorld(center)) {
                triad->showAt(center, xf->dxMm(), xf->dyMm(), xf->dzMm(),
                              xf->rxDeg(), xf->ryDeg(), xf->rzDeg());
            } else {
                triad->hide();
            }
        };
        QObject::connect(st, &SolidToolController::activeToolLifecycleChanged, mw, [syncTriad](const QString&) { syncTriad(); });
        if (st->coordinator()) {
            QObject::connect(st->coordinator(), &TubeCAD::App::InteractionCoordinator::viewportRefreshRequested, mw, [syncTriad]() { syncTriad(); });
            QObject::connect(st->coordinator(), &TubeCAD::App::InteractionCoordinator::validationChanged, mw, [syncTriad](const TubeCAD::App::ValidationSummary&) { syncTriad(); });
        }
        QObject::connect(triad, &MoveBodyTriadGizmo::transformDragged, mw,
                         [st, fs, syncTriad](double dx, double dy, double dz, double rx, double ry, double rz) {
            if (!st || !st->hasActiveTool()) return;
            auto* xf = dynamic_cast<TubeCAD::App::TransformBodyTool*>(st->activeInteractiveTool());
            if (!xf) return;
            xf->setTriadDelta(dx, dy, dz, rx, ry, rz);
            if (auto* card = fs ? fs->floatingCommandCard() : nullptr) {
                card->syncPropertyValue(QStringLiteral("dxMm"), dx);
                card->syncPropertyValue(QStringLiteral("dyMm"), dy);
                card->syncPropertyValue(QStringLiteral("dzMm"), dz);
                card->syncPropertyValue(QStringLiteral("rxDeg"), rx);
                card->syncPropertyValue(QStringLiteral("ryDeg"), ry);
                card->syncPropertyValue(QStringLiteral("rzDeg"), rz);
                card->setValidationSummary(xf->validate());
                card->setLiveMetric(QStringLiteral("status"), xf->liveMetricText(), xf->liveMetricSeverity());
            }
            st->refreshLivePreview();
            syncTriad();
        });
    }

    // 3. Auto-rebind Combine Tube Saddle Cuts when Roll Cage tube geometry updates
    if (tf && doc) {
        QObject::connect(tf, &TubeFrameController::assemblyUpdated, mw, [tf, doc]() {
            if (!tf->session()) return;
            bool anyRebound = false;
            for (auto* f : doc->features()) {
                auto* bf = dynamic_cast<TubeCAD::Model::BooleanFeature*>(f);
                if (!bf || bf->externalTubeMemberIds().empty()) continue;
                for (int mid : bf->externalTubeMemberIds()) {
                    if (const auto* m = tf->session()->assembly.member(mid); m && !m->activeShape().IsNull()) {
                        if (bf->rebindExternalToolShape(mid, m->activeShape())) {
                            doc->markDirty(bf->id());
                            anyRebound = true;
                        }
                    }
                }
            }
            if (anyRebound) doc->recompute();
        });
    }

    // 4. B3-02: Universal Measure 3D (B-Rep <-> Tube <-> STL) + Onshape Idle Instant Measure
    auto* statusBarV2 = mw->findChild<TubeCAD::UI::EngineeringStatusBarV2*>();
    UniversalMeasureController::Deps mDeps;
    mDeps.partDocument = doc;
    mDeps.fusionShell = fs;
    mDeps.vtkWidget = r.vtkWidget;
    mDeps.solidController = st;
    mDeps.tubeController = tf;
    mDeps.scanPrepController = r.scanPrepController ? *r.scanPrepController : nullptr;
    mDeps.scanDatumController = r.scanDatumController ? *r.scanDatumController : nullptr;
    mDeps.refPlaneVis = r.referencePlaneVisualizer ? *r.referencePlaneVisualizer : nullptr;
    mDeps.statusBarV2 = statusBarV2;
    mDeps.beforeActivateHook = [evalCtrl]() {
        if (evalCtrl) evalCtrl->closeEvalCardIfActive();
    };
    auto* measureCtrl = new UniversalMeasureController(std::move(mDeps), mw);
    if (evalCtrl) {
        evalCtrl->setBeforeOpenCardHook([measureCtrl]() {
            if (measureCtrl && measureCtrl->isActive()) measureCtrl->deactivate();
        });
    }
    auto statusCb = r.statusCallback;
    QObject::connect(measureCtrl, &UniversalMeasureController::statusMessage,
                     mw, [statusCb](const QString& m) { if (statusCb) statusCb(m); });
    if (auto* copilot = mw->findChild<TubeCAD::SpatialCopilotController*>()) {
        QObject::connect(measureCtrl, &UniversalMeasureController::measurementUpdated,
                         copilot, &TubeCAD::SpatialCopilotController::setLastMeasureResult);
    }
    auto toggleMeasure = [measureCtrl, fs]() {
        const bool cardIsMeasure = fs && fs->floatingCommandCard() &&
            fs->floatingCommandCard()->isVisible() &&
            fs->floatingCommandCard()->commandId() == QLatin1String("scan.measure");
        if (measureCtrl->isActive() && cardIsMeasure) measureCtrl->deactivate();
        else measureCtrl->activate();
    };
    fs->registerCommand(QStringLiteral("scan.measure"), [toggleMeasure](bool) { toggleMeasure(); });
    QObject::connect(fs, &FusionShellController::measurePickRequested, mw, toggleMeasure);
    if (st) {
        QObject::connect(st, &SolidToolController::activeToolLifecycleChanged, mw, [measureCtrl](const QString& cmdId) {
            if (!cmdId.isEmpty() && measureCtrl->isActive()) measureCtrl->deactivate();
        });
    }
    if (auto* faceCoord = mw->findChild<SolidFaceSketchCoordinator*>()) {
        faceCoord->setIdleMeasureCallback(
            [measureCtrl](const TopoDS_Shape& shape, int kindTag, const QString& label,
                          const Eigen::Vector3d& pickPt, bool ctrlHeld) {
                if (!measureCtrl) return;
                if (kindTag == 0 || shape.IsNull()) { measureCtrl->clearIdleMeasure(); return; }
                TubeCAD::Model::MeasureEntity ent;
                if (kindTag == 1) {
                    ent = TubeCAD::Model::UniversalMeasureEngine::fromEdge(
                        TopoDS::Edge(shape), QStringLiteral("B-Rep"), label);
                } else if (kindTag == 2) {
                    ent = TubeCAD::Model::UniversalMeasureEngine::fromFace(
                        TopoDS::Face(shape), QStringLiteral("B-Rep"), label, pickPt);
                }
                measureCtrl->handleIdleEntityPicked(ent, ctrlHeld);
            });
    }

    // 5. Stage B-4: Tube / Weldments, Unified Shop Export, Cut-List BOM & Scan 1-Click Bridges
    wireStageB4TubeAndScan(r, evalCtrl);
#else
    Q_UNUSED(r);
#endif
}

} // namespace TubeCAD::AppShell
