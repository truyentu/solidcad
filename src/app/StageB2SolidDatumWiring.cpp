// src/app/StageB2SolidDatumWiring.cpp
#include "StageB2SolidDatumWiring.h"

#include "CadEvaluateAndSketchPlaneController.h"
#include "CtrlDragOffsetPlaneController.h"
#include "FusionShellController.h"
#include "MainWindow.h"
#include "MainWindowWorkbenchWiring.h"
#include "ScanDatumController.h"
#include "SelectOtherAndGestureController.h"
#include "SketchSessionController.h"
#include "SketchTo3DCameraTransition.h"
#include "SolidToolController.h"
#include "StageB3ModifyMeasureWiring.h"
#include "TubeFrameController.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/HoleWizardHostOps.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <solid/HoleWizardTool.h>
#include <tube/TubeToolSession.h>

#include <QPointer>
#include <memory>

namespace TubeCAD::AppShell {

void wireStageB2SolidAndDatum(
    const MainWindowWorkbenchRefs& r,
    SelectOtherAndGestureController* selGestureCtrl,
    CadEvaluateAndSketchPlaneController* evalCtrl)
{
    Q_UNUSED(evalCtrl);
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* mw = r.mainWindow;
    if (!mw) return;

    auto* doc = r.partDocument ? *r.partDocument : nullptr;
    auto* st = r.solidToolController ? *r.solidToolController : nullptr;
    auto* sd = r.scanDatumController ? *r.scanDatumController : nullptr;
    auto* tf = r.tubeFrameController ? *r.tubeFrameController : nullptr;
    auto* ss = r.sketchSessionController ? *r.sketchSessionController : nullptr;
    auto* rpv = r.referencePlaneVisualizer ? *r.referencePlaneVisualizer : nullptr;
    auto* undo = r.undoStack ? *r.undoStack : nullptr;
    if (evalCtrl && rpv) evalCtrl->setReferencePlaneVisualizer(rpv);

    // 1. B2-03: Give ScanDatumController access to active TubeFrameAssembly shapes for B-Rep/Tube raycast
    if (sd && tf) {
        sd->setTubeShapesProvider([tf]() {
            std::vector<std::pair<int, TopoDS_Shape>> out;
            if (!tf || !tf->session()) return out;
            const auto hidden = tf->hiddenMemberIds();
            for (const auto& m : tf->session()->assembly.members()) {
                if (std::find(hidden.begin(), hidden.end(), m.id) != hidden.end()) continue;
                if (!m.activeShape().IsNull()) out.emplace_back(m.id, m.activeShape());
            }
            return out;
        });
    }

    // 2. B2-03: Ctrl + Drag on any Reference Plane -> instant parametric Offset Plane
    if (sd && r.vtkWidget && rpv && doc && undo) {
        auto canStart = [st, sd, tf, ss]() -> bool {
            if (ss && (ss->currentSketch() != nullptr || ss->isPendingPlaneSelection())) return false;
            if (st && st->hasActiveTool()) return false;
            if (sd && sd->hasActiveTool()) return false;
            if (tf && tf->hasActiveTool()) return false;
            return true;
        };
        auto* ctrlDrag = new CtrlDragOffsetPlaneController(
            r.vtkWidget, rpv, doc, sd->scanSessionState(), undo, std::move(canStart), mw);
        auto statusCb = r.statusCallback;
        QObject::connect(ctrlDrag, &CtrlDragOffsetPlaneController::statusMessage,
                         mw, [statusCb](const QString& m) { if (statusCb) statusCb(m); });
    }

    // 3. B2-04c & B2-04d: Clean Instant3D handle + Smooth 2D-to-3D Trimetric Camera Transition
    if (st) {
        auto* camTransition = r.vtkWidget ? new SketchTo3DCameraTransition(r.vtkWidget, mw) : nullptr;
        QObject::connect(st, &SolidToolController::activeToolLifecycleChanged,
                         mw, [selGestureCtrl, camTransition, doc](const QString& cmdId) {
            if (selGestureCtrl) selGestureCtrl->refreshInstant3DHandle();
            if (camTransition && doc && !doc->sketches().empty() &&
                (cmdId == QLatin1String("part.extrude") ||
                 cmdId == QLatin1String("part.cut_extrude") ||
                 cmdId == QLatin1String("part.revolve"))) {
                camTransition->triggerIfOrthogonalToSketch(doc->sketches().back()->plane());
            }
        });
    }

    // 4. B2-02: [Edit Positions in 2D Sketch] round-trip for Hole Wizard
    if (st && ss && doc) {
        auto pendingHoleReturn = std::make_shared<bool>(false);
        auto pendingTargetId = std::make_shared<int>(-1);
        auto pendingPosSketchId = std::make_shared<int>(-1);

        auto statusCb = r.statusCallback;
        QObject::connect(st, &SolidToolController::holePositionSketchRequested,
                         mw, [st, ss, doc, statusCb, pendingHoleReturn, pendingTargetId, pendingPosSketchId](int targetId, const QString&) {
            auto* hw = dynamic_cast<TubeCAD::App::HoleWizardTool*>(st->activeInteractiveTool());
            if (!hw || !hw->hostSupport().valid) {
                if (statusCb) statusCb(QObject::tr("Pick a planar host face first before editing hole positions in 2D Sketch."));
                return;
            }
            const auto hs = hw->hostSupport();
            auto* targetFeat = doc->feature(targetId);
            if (!targetFeat) return;
            TubeCAD::Geometry::Plane pl;
            bool dangling = false;
            QString err;
            if (!TubeCAD::Model::HoleWizardHostOps::resolveHostPlane(hs, *targetFeat, pl, dangling, err)) return;

            st->cancelActiveTool();
            auto* posSk = doc->addSketch(pl);
            posSk->setName(QStringLiteral("HolePositions_%1").arg(posSk->id()));
            doc->attachSketchToSolidFace(posSk->id(), targetId, hs.hostFaceRef, false);
            *pendingHoleReturn = true;
            *pendingTargetId = targetId;
            *pendingPosSketchId = posSk->id();
            ss->onEditSketch(posSk);
            if (statusCb) statusCb(QObject::tr("Place Sketch Points for hole centers, then Exit Sketch to return to Hole Wizard."));
        });

        QObject::connect(ss, &SketchSessionController::sketchModeExited,
                         mw, [st, pendingHoleReturn, pendingTargetId, pendingPosSketchId]() {
            if (!*pendingHoleReturn) return;
            *pendingHoleReturn = false;
            const int targetId = *pendingTargetId;
            const int skId = *pendingPosSketchId;
            if (st && st->activateTool(QStringLiteral("part.hole_wizard"))) {
                if (auto* hw = dynamic_cast<TubeCAD::App::HoleWizardTool*>(st->activeInteractiveTool())) {
                    hw->onPropertyChanged(QStringLiteral("targetFeatureId"), targetId);
                    hw->setPositionSketchId(skId);
                    st->refreshLivePreview();
                }
            }
        });
    }

    wireStageB3ModifyAndMeasure(r, selGestureCtrl, evalCtrl);
#else
    Q_UNUSED(r); Q_UNUSED(selGestureCtrl);
#endif
}

} // namespace TubeCAD::AppShell
