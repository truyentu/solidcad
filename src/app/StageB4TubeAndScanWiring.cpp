// src/app/StageB4TubeAndScanWiring.cpp
#include "StageB4TubeAndScanWiring.h"

#include "CadEvaluateAndSketchPlaneController.h"
#include "FusionShellController.h"
#include "MainWindow.h"
#include "MainWindowWorkbenchWiring.h"
#include "ProjectPersistenceController.h"
#include "ScanDatumController.h"
#include "ScanPrepController.h"
#include "SketchSessionController.h"
#include "SolidWorksPayloadController.h"
#include "StageB4JunctionBadgeController.h"
#include "StageB4ScanBridgeController.h"
#include "TubeFrameController.h"
#include "TubeFrameControllerB4Ops.h"
#include "TubePanelController.h"
#include "UnifiedShopExportController.h"
#include "viewer/VTKViewerWidget.h"

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <tube/TubeNotchTools.h>
#include <QObject>
#include <QUndoStack>
#endif

namespace TubeCAD::AppShell {

void wireStageB4TubeAndScan(
    const MainWindowWorkbenchRefs& r,
    CadEvaluateAndSketchPlaneController* evalCtrl)
{
    Q_UNUSED(evalCtrl);
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* mw = r.mainWindow;
    auto* fs = r.fusionShell;
    if (!mw || !fs) return;

    // 1. B4-01: Unified Shop Export & Weldment Cut-List / Flat Plate BOM Controller
    UnifiedShopExportController::Deps eDeps;
    eDeps.mainWindow = mw;
    eDeps.vtkWidget = r.vtkWidget;
    eDeps.fusionShell = fs;
    eDeps.partDocument = r.partDocument ? *r.partDocument : nullptr;
    eDeps.tubeFrameController = r.tubeFrameController ? *r.tubeFrameController : nullptr;
    eDeps.persistenceController = r.persistenceController ? *r.persistenceController : nullptr;
    eDeps.tubePanelController = r.tubePanelController;
    eDeps.solidWorksController = r.solidWorksController;
    eDeps.rollCageProject = r.rollCageProject;
    eDeps.statusCallback = r.statusCallback;

    auto* exportCtrl = new UnifiedShopExportController(std::move(eDeps), mw);

    // 2. B4-04: Scan 1-Click Bridges (Fit Plane -> Sketch Slice, Fit Cylinder -> Build Tube) & Cyan Inlier Highlight
    StageB4ScanBridgeController::Deps sDeps;
    sDeps.vtkWidget = r.vtkWidget;
    sDeps.fusionShell = fs;
    sDeps.partDocument = r.partDocument ? *r.partDocument : nullptr;
    sDeps.scanPrepController = r.scanPrepController ? *r.scanPrepController : nullptr;
    sDeps.scanDatumController = r.scanDatumController ? *r.scanDatumController : nullptr;
    sDeps.sketchSessionController = r.sketchSessionController ? *r.sketchSessionController : nullptr;
    sDeps.tubeFrameController = r.tubeFrameController ? *r.tubeFrameController : nullptr;
    sDeps.statusCallback = r.statusCallback;
    new StageB4ScanBridgeController(std::move(sDeps), mw);

    // 3. B4-05: Floating 3D Junction Badge [Swap | Mode | Gap | Remove] over selected jointed tubes
    StageB4JunctionBadgeController::Deps jDeps;
    jDeps.vtkWidget = r.vtkWidget;
    jDeps.fusionShell = fs;
    jDeps.tubeFrameController = r.tubeFrameController ? *r.tubeFrameController : nullptr;
    jDeps.undoStack = r.undoStack ? *r.undoStack : nullptr;
    jDeps.statusCallback = r.statusCallback;
    new StageB4JunctionBadgeController(std::move(jDeps), mw);

    // Override ribbon actions to read unified TubeFrameAssembly + PartDocument
    fs->registerCommand(QStringLiteral("eval.cut_list"), [exportCtrl](bool) {
        exportCtrl->openCutListBomDialog();
    });
    fs->registerCommand(QStringLiteral("export.fabrication_pack"), [exportCtrl](bool) {
        exportCtrl->exportFabricationPack();
    });
    fs->registerCommand(QStringLiteral("export.part_step"), [exportCtrl](bool) {
        exportCtrl->exportUnifiedPartStep();
    });
    fs->registerCommand(QStringLiteral("export.flat_dxf"), [exportCtrl](bool) {
        exportCtrl->exportUnifiedFlatPlateDxf();
    });
    fs->registerCommand(QStringLiteral("tube.export_step"), [exportCtrl](bool) {
        exportCtrl->exportTubeStepUnified();
    });
    fs->registerCommand(QStringLiteral("tube.export_lra"), [exportCtrl](bool) {
        exportCtrl->exportTubeLraUnified();
    });
    fs->registerCommand(QStringLiteral("export.selected_straight"), [exportCtrl](bool) {
        exportCtrl->exportSelectedStraightTubeUnified();
    });
    fs->registerCommand(QStringLiteral("export.all_straight"), [exportCtrl](bool) {
        exportCtrl->exportAllStraightTubesUnified();
    });
    if (auto* tf = r.tubeFrameController ? *r.tubeFrameController : nullptr) {
        fs->registerCommand(QStringLiteral("tube.tab_and_slot"), [tf](bool) {
            tf->activateTool(QStringLiteral("tube.tab_and_slot"));
        });
        if (auto* coord = tf->coordinator(); coord && fs->floatingCommandCard()) {
            auto* card = fs->floatingCommandCard();
            QObject::connect(coord, &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                             exportCtrl, [card](const QString& cmdId) {
                if (cmdId == QLatin1String("tube.quick_notch")) {
                    // D3 / F4: Swap button remains enabled even when current branch/header direction reports error
                    card->setSecondaryAction(
                        QStringLiteral("\u21C4 Swap Branch / Header"),
                        QStringLiteral("Swap Branch and Header tube selection immediately"),
                        false);
                }
            });
            QObject::connect(card, &TubeCAD::UI::FloatingCommandCard::secondaryActionClicked,
                             exportCtrl, [tf, card](const QString& cmdId) {
                if (cmdId != QLatin1String("tube.quick_notch") || !tf || !tf->coordinator()) return;
                if (auto* qn = dynamic_cast<TubeCAD::App::QuickNotchTool*>(tf->coordinator()->activeTool())) {
                    qn->swapBranchAndHeader();
                    tf->rebindActiveToolCard();
                    card->setSecondaryAction(
                        QStringLiteral("\u21C4 Swap Branch / Header"),
                        QStringLiteral("Swap Branch and Header tube selection immediately"),
                        false);
                }
            });
        }
    }

    if (auto* browser = fs->sceneBrowser()) {
        auto* tf = r.tubeFrameController ? *r.tubeFrameController : nullptr;
        QObject::connect(browser, &TubeCAD::UI::SceneBrowserPanel::itemSelected,
                         exportCtrl, [exportCtrl](const QString& itemId) {
            if (itemId.startsWith(QLatin1String("tubeframe_"))) {
                bool ok = false;
                const int mid = itemId.mid(10).toInt(&ok);
                if (ok) exportCtrl->setSelectedTubeMemberId(mid);
            }
        });
        QObject::connect(browser, &TubeCAD::UI::SceneBrowserPanel::itemDoubleClicked,
                         exportCtrl, [tf](const QString& itemId) {
            if (tf && itemId.startsWith(QLatin1String("tubeframe_"))) {
                bool ok = false;
                const int mid = itemId.mid(10).toInt(&ok);
                if (ok) openEditTubeMemberCard(tf, mid);
            }
        });
        QObject::connect(browser, &TubeCAD::UI::SceneBrowserPanel::itemContextMenuRequested,
                         exportCtrl, [tf, exportCtrl, mw](const QString& itemId, const QPoint& gp) {
            if (tf && itemId.startsWith(QLatin1String("tubeframe_"))) {
                bool ok = false;
                const int mid = itemId.mid(10).toInt(&ok);
                if (ok) showTubeMemberContextMenu(tf, exportCtrl, mid, gp, mw);
            }
        });
    }
    if (auto* sidebar = mw->findChild<TubeCAD::UI::DualZoneSidebarPanel*>()) {
        auto* tf = r.tubeFrameController ? *r.tubeFrameController : nullptr;
        QObject::connect(sidebar, &TubeCAD::UI::DualZoneSidebarPanel::entityContextMenuRequested,
                         exportCtrl, [tf, exportCtrl, mw](const QString& itemId, const QPoint& gp) {
            if (tf && itemId.startsWith(QLatin1String("tubeframe_"))) {
                bool ok = false;
                const int mid = itemId.mid(10).toInt(&ok);
                if (ok) showTubeMemberContextMenu(tf, exportCtrl, mid, gp, mw);
            }
        });
    }
#else
    Q_UNUSED(r);
#endif
}

} // namespace TubeCAD::AppShell
