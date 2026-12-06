/**
 * @file MainWindowWorkbenchWiring.h
 * @brief Extracts dock setup, controller/undo construction, ribbon command binding, and signal wiring out of MainWindow.cpp
 */

#pragma once

#include <QString>
#include <vtkSmartPointer.h>

#include <functional>

class BentStepWorkflowController;
class CenterlineExtractor;
class FeaturePropertyPanel;
class FeatureTreeWidget;
class FusionShellController;
class MainWindow;
class ProjectPersistenceController;
class QAction;
class QDockWidget;
class QProgressBar;
class QUndoStack;
class ReferencePlaneVisualizer;
class RollCageDock;
class RollCageProject;
class ScanDatumController;
class ScanPrepController;
class SegmentManager;
class SegmentWorkflowController;
class SketchConstraintController;
class SketchFabController;
class SketchInteractorStyle;
class SketchSessionController;
class SketchToolbar;
class SketchVisualizer;
class SolidToolController;
class SolidWorksPayloadController;
class StlImportController;
class StlLoader;
class TubeBuilder;
class TubeFeatureListPanel;
class TubeFrameController;
class TubePanelController;
class VTKViewerWidget;

namespace TubeCAD::Model { class PartDocument; }

namespace TubeCAD::AppShell {

struct MainWindowWorkbenchRefs {
    MainWindow* mainWindow = nullptr;
    VTKViewerWidget* vtkWidget = nullptr;
    StlLoader* stlLoader = nullptr;
    TubeBuilder* tubeBuilder = nullptr;
    CenterlineExtractor* centerlineExtractor = nullptr;
    SegmentManager* segmentManager = nullptr;
    RollCageProject* rollCageProject = nullptr;
    FusionShellController* fusionShell = nullptr;
    SolidWorksPayloadController* solidWorksController = nullptr;
    BentStepWorkflowController* bentStepController = nullptr;
    TubePanelController* tubePanelController = nullptr;
    SegmentWorkflowController* segmentController = nullptr;
    SketchToolbar* sketchToolbar = nullptr;
    QProgressBar* progressBar = nullptr;

    QDockWidget** sceneBrowserDock = nullptr;
    QDockWidget** propertiesDock = nullptr;
    QDockWidget** tubeFeatureListDock = nullptr;
    TubeFeatureListPanel** tubeFeatureListPanel = nullptr;
    RollCageDock** rollCageDock = nullptr;

    QUndoStack** undoStack = nullptr;
    QAction** undoAction = nullptr;
    QAction** redoAction = nullptr;
    QAction** themeToggleAction = nullptr;

    ProjectPersistenceController** persistenceController = nullptr;
    StlImportController** stlImportController = nullptr;
    SolidToolController** solidToolController = nullptr;
    ScanPrepController** scanPrepController = nullptr;
    ScanDatumController** scanDatumController = nullptr;
    SketchConstraintController** sketchConstraintController = nullptr;
    SketchFabController** sketchFabController = nullptr;
    SketchSessionController** sketchSessionController = nullptr;
    TubeFrameController** tubeFrameController = nullptr;

#ifdef TUBECAD_NEW_MODEL
    TubeCAD::Model::PartDocument** partDocument = nullptr;
    QDockWidget** featureTreeDock = nullptr;
    FeatureTreeWidget** featureTreeWidget = nullptr;
    QDockWidget** featurePropertyDock = nullptr;
    FeaturePropertyPanel** featurePropertyPanel = nullptr;
    vtkSmartPointer<SketchInteractorStyle>* sketchInteractorStyle = nullptr;
    SketchVisualizer** sketchVisualizer = nullptr;
    ReferencePlaneVisualizer** referencePlaneVisualizer = nullptr;
#endif

    std::function<void(const QString&)> statusCallback;
    std::function<void(qint64, qint64, bool)> polygonCountCallback;
};

void setupMainWindowDocks(MainWindowWorkbenchRefs& r);
void setupMainWindowControllersAndUndo(MainWindowWorkbenchRefs& r);
void wireMainWindowRibbonCommands(const MainWindowWorkbenchRefs& r);
void wireMainWindowConnections(const MainWindowWorkbenchRefs& r);

} // namespace TubeCAD::AppShell
