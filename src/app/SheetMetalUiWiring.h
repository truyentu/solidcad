// src/app/SheetMetalUiWiring.h
// Connects SheetMetalController + all 21 Ribbon commands + 7 Phase 2 notices into ModernShellCoordinator
// without adding a single line to MainWindow.cpp (locked at 380 lines).
#pragma once

class FusionShellController;
class MainWindow;
class QMenu;
class QUndoStack;
class ScanPrepController;
class SolidToolController;
class TubeFrameController;
class VTKViewerWidget;

namespace TubeCAD::Model { class PartDocument; }
namespace TubeCAD::UI {
class CommandManagerBarV2;
class DualZoneSidebarPanel;
class EngineeringStatusBarV2;
}

namespace TubeCAD::AppShell {

class SheetMetalController;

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
    QMenu* panelsMenu);

} // namespace TubeCAD::AppShell
