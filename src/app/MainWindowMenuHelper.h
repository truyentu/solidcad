/**
 * @file MainWindowMenuHelper.h
 * @brief Helper populating MainWindow menu bar actions cleanly outside MainWindow.cpp
 */

#pragma once

#include <QString>

#include <functional>

class BentStepWorkflowController;
class FusionShellController;
class MainWindow;
class QAction;
class QDockWidget;
class QMenu;
class RollCageDock;
class SegmentManager;
class SolidWorksPayloadController;
class TubePanelController;
class VTKViewerWidget;

namespace TubeCAD::AppShell {

struct MainWindowMenuDeps {
    MainWindow* mainWindow = nullptr;
    SolidWorksPayloadController* solidWorksController = nullptr;
    BentStepWorkflowController* bentStepController = nullptr;
    FusionShellController* fusionShell = nullptr;
    VTKViewerWidget* vtkWidget = nullptr;
    SegmentManager* segmentManager = nullptr;
    RollCageDock* rollCageDock = nullptr;
    TubePanelController* tubePanelController = nullptr;
    QDockWidget* sceneBrowserDock = nullptr;
    QDockWidget* propertiesDock = nullptr;
    QDockWidget* tubeFeatureListDock = nullptr;
    QDockWidget* featureTreeDock = nullptr;
    QDockWidget* featurePropertyDock = nullptr;
    std::function<void(const QString&)> statusCallback;
    std::function<void()> newSketchCallback;
    std::function<void(const QString&)> activateSolidToolCallback;
};

struct MainWindowMenuActions {
    QMenu* panelsMenu = nullptr;
    QAction* themeToggleAction = nullptr;
    QAction* xrayAction = nullptr;
    QAction* pickAction = nullptr;
    QAction* snapAction = nullptr;
    QAction* exportBentStraightAction = nullptr;
    QAction* exportBentYbcAction = nullptr;
    QAction* exportBentReportAction = nullptr;
};

void populateMainWindowMenus(const MainWindowMenuDeps& deps, MainWindowMenuActions& out);

} // namespace TubeCAD::AppShell
