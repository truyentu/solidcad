// src/app/ModernShellWiring.h
// Desktop UI Shell v2.1 (UI2-S5): Assembles ModernHeaderBar, CommandManagerBarV2,
// DualZoneSidebarPanel, HeadsUpViewPillV2, EngineeringStatusBarV2 & CommandFinderPopup
// without growing MainWindow.cpp (== 380 lines).
#pragma once

class CadEvaluateAndSketchPlaneController;
class DatumSelectionCoordinator;
class ParametricHistoryController;
class ViewAndShortcutController;

namespace TubeCAD::AppShell {

struct MainWindowWorkbenchRefs;

void installModernShellV2(
    const MainWindowWorkbenchRefs& r,
    ViewAndShortcutController* viewCtrl,
    ParametricHistoryController* historyCtrl,
    CadEvaluateAndSketchPlaneController* evalCtrl,
    DatumSelectionCoordinator* datumCoord);

} // namespace TubeCAD::AppShell
