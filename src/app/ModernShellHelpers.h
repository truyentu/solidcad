// src/app/ModernShellHelpers.h
// Extracted sidebar document mirror, display style & command finder helpers for ModernShellWiring.
#pragma once

#include <TubeCAD/UI/Shell/CommandManagerBarV2.h>
#include <TubeCAD/UI/Shell/HeadsUpViewPillV2.h>
#include <TubeCAD/UI/Widgets/CommandFinderPopup.h>

#include <vector>

class QMainWindow;
class QToolBar;
class QWidget;
class VTKViewerWidget;

namespace TubeCAD::Model { class PartDocument; }
namespace TubeCAD::UI {
class DualZoneSidebarPanel;
class SceneBrowserPanel;
struct SidebarHistoryEntry;
}

namespace TubeCAD::AppShell {

QToolBar* attachModernShellToolBar(QMainWindow* mw, Qt::ToolBarArea area,
                                   const QString& objName, QWidget* content);

std::vector<TubeCAD::UI::FinderCommandItem> buildFinderCommandItems(
    const std::vector<TubeCAD::UI::RibbonCommandItemSpec>& specs);

void syncDualZoneSidebarFromDocument(
    TubeCAD::UI::DualZoneSidebarPanel* sidebar,
    TubeCAD::Model::PartDocument* doc,
    TubeCAD::UI::SceneBrowserPanel* legacyBrowser,
    const std::vector<TubeCAD::UI::SidebarHistoryEntry>& extraHistory = {});

void applyViewportDisplayStyle(
    VTKViewerWidget* vtk,
    TubeCAD::UI::DisplayStyleMode mode);

} // namespace TubeCAD::AppShell
