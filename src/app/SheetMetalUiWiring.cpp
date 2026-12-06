// src/app/SheetMetalUiWiring.cpp
#include "SheetMetalUiWiring.h"

#include "FusionShellController.h"
#include "MainWindow.h"
#include "ProjectPersistenceController.h"
#include "SheetMetalController.h"
#include "SheetMetalTriViewController.h"
#include "SolidToolController.h"
#include "SpatialCopilotController.h"
#include "TubeFrameController.h"
#include "viewer/VTKViewerWidget.h"

#include <QAction>
#include <QMenu>
#include <QUndoStack>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>

namespace TubeCAD::AppShell {

SheetMetalController* installSheetMetalUi(
    MainWindow* mainWindow,
    VTKViewerWidget* vtkWidget,
    FusionShellController* shell,
    TubeCAD::Model::PartDocument* partDoc,
    SolidToolController* solidCtrl,
    TubeFrameController* tubeCtrl,
    QUndoStack* undoStack,
    TubeCAD::UI::CommandManagerBarV2* ribbon,
    TubeCAD::UI::DualZoneSidebarPanel* sidebar,
    TubeCAD::UI::EngineeringStatusBarV2* statusBar,
    QMenu* panelsMenu)
{
    if (!mainWindow || !shell) return nullptr;

    auto* ctrl = new SheetMetalController(shell, vtkWidget, undoStack, mainWindow);
    ctrl->setPartDocument(partDoc);
    if (tubeCtrl && tubeCtrl->session()) {
        ctrl->setTubeAssembly(&tubeCtrl->session()->assembly);
        if (tubeCtrl->session()->scanState) ctrl->setScanSessionState(tubeCtrl->session()->scanState);
    }
    ctrl->setSidebar(sidebar);
    ctrl->setStatusBar(statusBar);

    auto* triViewCtrl = new SheetMetalTriViewController(mainWindow, vtkWidget, shell, ctrl, undoStack, statusBar, mainWindow);
    ctrl->setTriViewController(triViewCtrl);

    ctrl->setBeforeActivateHook([solidCtrl, tubeCtrl]() {
        if (solidCtrl && solidCtrl->hasActiveTool()) solidCtrl->cancelActiveTool();
        if (tubeCtrl && tubeCtrl->hasActiveTool()) tubeCtrl->cancelActiveTool();
    });

    // Register all 21 Sheet Metal Ribbon commands + 3 split sub-actions
    const QStringList modalCmds = {
        QStringLiteral("sheet.base_flange"),
        QStringLiteral("sheet.shop_rules"),
        QStringLiteral("sheet.convert_solid"),
        QStringLiteral("sheet.recognize_step"),
        QStringLiteral("sheet.rip_insert_bends"),
        QStringLiteral("sheet.edge_flange"),
        QStringLiteral("sheet.miter_flange"),
        QStringLiteral("sheet.hem"),
        QStringLiteral("sheet.hem_teardrop"),
        QStringLiteral("sheet.hem_rolled"),
        QStringLiteral("sheet.sketched_bend"),
        QStringLiteral("sheet.jog"),
        QStringLiteral("sheet.unfold_fold"),
        QStringLiteral("sheet.closed_corner"),
        QStringLiteral("sheet.welded_corner"),
        QStringLiteral("sheet.break_corner"),
        QStringLiteral("sheet.corner_relief"),
        QStringLiteral("sheet.normal_cut"),
        QStringLiteral("sheet.laser_etch"),
        QStringLiteral("sheet.bend_notch"),
        QStringLiteral("sheet.tab_and_slot"),
        QStringLiteral("sheet.press_brake_dfm"),
        QStringLiteral("sheet.dxf_pack")
    };
    for (const QString& cmdId : modalCmds) {
        shell->registerCommand(cmdId, [ctrl, triViewCtrl, cmdId](bool) {
            if (cmdId == QLatin1String("sheet.press_brake_dfm") && triViewCtrl &&
                ctrl->session() && ctrl->session()->activePart() != nullptr) {
                if (ctrl->hasActiveTool()) ctrl->cancelActiveTool();
                triViewCtrl->refreshAll();
                triViewCtrl->showDfmHud(!triViewCtrl->isDfmHudVisible());
                return;
            }
            ctrl->activateTool(cmdId);
        });
    }

    shell->registerCommand(QStringLiteral("sheet.flatten_toggle"), [ctrl](bool checked) {
        ctrl->toggleFlattenPreview(checked);
    });
    shell->registerCommand(QStringLiteral("sheet.triview_toggle"), [ctrl](bool checked) {
        ctrl->toggleTriViewPreview(checked);
    });
    shell->registerCommand(QStringLiteral("sheet.fold_sim"), [triViewCtrl](bool checked) {
        if (triViewCtrl) triViewCtrl->toggleFoldSim(checked);
    });

    // Register 7 Phase 2 Roadmap notices (Command Finder [S])
    const std::vector<std::pair<QString, QString>> phase2 = {
        {QStringLiteral("sheet.phase2.lofted_bend"), QStringLiteral("Lofted-Bend")},
        {QStringLiteral("sheet.phase2.swept_flange"), QStringLiteral("Swept Flange")},
        {QStringLiteral("sheet.phase2.forming_tool"), QStringLiteral("Forming Tool / Louver / Lance")},
        {QStringLiteral("sheet.phase2.stamp"), QStringLiteral("Stamp")},
        {QStringLiteral("sheet.phase2.sm_gusset"), QStringLiteral("Sheet Metal Gusset")},
        {QStringLiteral("sheet.phase2.cross_break"), QStringLiteral("Cross-Break")},
        {QStringLiteral("sheet.phase2.vent"), QStringLiteral("Vent")}
    };
    for (const auto& [cid, label] : phase2) {
        shell->registerCommand(cid, [ctrl, label](bool) {
            ctrl->handlePhase2RoadmapNotice(label);
        });
    }

    if (ribbon) {
        QObject::connect(ribbon, &TubeCAD::UI::CommandManagerBarV2::domainTabChanged, ctrl,
                         [ctrl](TubeCAD::UI::ModernDomainTab tab) {
            ctrl->onDomainTabActivated(tab == TubeCAD::UI::ModernDomainTab::SheetMetal);
        });
    }

    if (panelsMenu) {
        auto* miniBarAct = panelsMenu->addAction(QStringLiteral("Show Sheet-Metal Pull Mini-Bar (UP-04)"));
        miniBarAct->setCheckable(true);
        miniBarAct->setChecked(true); // Q2 default-on
        QObject::connect(miniBarAct, &QAction::toggled, ctrl, &SheetMetalController::setPullMiniBarEnabled);
    }

    QObject::connect(ctrl, &SheetMetalController::statusMessage, shell, &FusionShellController::statusMessage);

    // Bidirectional live sync: SheetMetalController <-> SpatialCopilotController / CadWorkspaceDocument
    // and .tcproj v3 Save/Open persistence (0 lines added to MainWindow.cpp).
    auto syncingSheet = std::make_shared<bool>(false);
    QPointer<SheetMetalController> ctrlPtr(ctrl);
    QPointer<TubeCAD::SpatialCopilotController> copPtr(mainWindow->findChild<TubeCAD::SpatialCopilotController*>());
    auto* wsDoc = copPtr ? copPtr->workspaceDocument() : nullptr;

    if (copPtr && wsDoc) {
        QObject::connect(ctrl, &SheetMetalController::assemblyUpdated, copPtr.data(),
                         [ctrlPtr, wsDoc, copPtr, syncingSheet]() {
            if (*syncingSheet || !ctrlPtr || !ctrlPtr->session() || !copPtr) return;
            wsDoc->sheetMetalAssembly() = ctrlPtr->session()->assembly;
            copPtr->refreshContextIndicators();
        });
        copPtr->appendSyncAllViewsCallback([ctrlPtr, wsDoc, syncingSheet]() {
            if (!ctrlPtr || !wsDoc) return;
            *syncingSheet = true;
            ctrlPtr->restoreAssemblyState(wsDoc->sheetMetalAssembly());
            *syncingSheet = false;
        });
        if (ctrl->coordinator()) {
            QObject::connect(ctrl->coordinator(), &TubeCAD::App::InteractionCoordinator::activeToolChanged,
                             copPtr.data(), [copPtr](const QString& cmd) {
                if (!cmd.isEmpty() && copPtr) copPtr->dismissGhostOnUserAction();
            });
        }
        if (sidebar) {
            QObject::connect(sidebar, &TubeCAD::UI::DualZoneSidebarPanel::entitySelected,
                             copPtr.data(), [copPtr](const QString& id) {
                if (copPtr && id.startsWith(QLatin1String("sheet_part_"))) {
                    copPtr->selectBodyOrTubeForContext(-1, -1, -1, id.mid(11).toInt());
                }
            });
        }
    }

    if (auto* persist = mainWindow->findChild<ProjectPersistenceController*>()) {
        persist->setSheetMetalPersistenceHooks(
            [ctrlPtr]() -> TubeCAD::SheetMetalCore::SheetMetalAssembly {
                return (ctrlPtr && ctrlPtr->session()) ? ctrlPtr->session()->assembly
                                                       : TubeCAD::SheetMetalCore::SheetMetalAssembly{};
            },
            [ctrlPtr, wsDoc, copPtr, syncingSheet](const TubeCAD::SheetMetalCore::SheetMetalAssembly& loaded) {
                if (wsDoc) wsDoc->sheetMetalAssembly() = loaded;
                if (ctrlPtr) {
                    *syncingSheet = true;
                    ctrlPtr->restoreAssemblyState(loaded);
                    *syncingSheet = false;
                }
                if (copPtr) copPtr->refreshContextIndicators();
            });
    }

    return ctrl;
}

} // namespace TubeCAD::AppShell
#else
namespace TubeCAD::AppShell {
SheetMetalController* installSheetMetalUi(
    MainWindow*, VTKViewerWidget*, FusionShellController*, TubeCAD::Model::PartDocument*,
    SolidToolController*, TubeFrameController*, QUndoStack*,
    TubeCAD::UI::CommandManagerBarV2*, TubeCAD::UI::DualZoneSidebarPanel*,
    TubeCAD::UI::EngineeringStatusBarV2*, QMenu*) { return nullptr; }
} // namespace TubeCAD::AppShell
#endif
