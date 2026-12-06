/**
 * @file MainWindow.h
 * @brief Main application window hosting the Autodesk Fusion 360 5-Zone UI Shell
 */

#pragma once

#include <QMainWindow>
#include <QUndoStack>
#include <vtkSmartPointer.h>

#include "AppMode.h"

class BentStepWorkflowController;
class CenterlineExtractor;
class FeaturePropertyPanel;
class FeatureTreeWidget;
class FusionShellController;
class ProjectPersistenceController;
class QAction;
class QDockWidget;
class QLabel;
class QMenu;
class QProgressBar;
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
namespace TubeCAD::AppShell { struct MainWindowWorkbenchRefs; }

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    QUndoStack* undoStack() const { return m_undoStack; }
    HybridAppMode currentMode() const { return m_currentMode; }
    bool hasActiveWorkbenchTool() const;
    void loadSTLFile(const QString& filePath);
    void loadStlFile(const QString& filePath) { loadSTLFile(filePath); }
    void openProjectFile(const QString& filePath);

public slots:
    void onImportSTL();
    void onImportHardwareSTEP();
    void onSaveProject();
    void onOpenProject();
    void onExportPartSTEP();
    void onExportFlatPlateDXF();
    void onExportSTEP();
    void onExportLRA();

    // View operations
    void onToggleXRay(bool enabled);
    void onResetCamera();
    void onViewFront();
    void onViewTop();
    void onViewRight();
    void onViewIsometric();

    // Tools
    void onTogglePicking(bool enabled);
    void onToggleSnap(bool enabled);
    void onAutoExtractCenterline();

    // Segment mode
    void onSegmentModeChanged(int index);
    void onCreateLineSegment();
    void onCreateArcSegment();
    void onCreateTangentArc();
    void onDeleteSelectedPoint();
    void onClearAllSegments();
    void onExportSegmentsSTEP();

    // App Mode switching
    void setAppMode(HybridAppMode mode);
    void enterNormalMode();
    void enterSketchMode();
    void enterTubeMode();
    void onEscapePressed();

    // Tube operations
    void onAddPIPoint(double x, double y, double z);
    void onAddCenterlinePoint(double x, double y, double z, double axisX, double axisY, double axisZ, double radius);
    void onRemovePIPoint();
    void onClearPIPoints();
    void onBuildTube();

signals:
    void appModeChanged(HybridAppMode mode);

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void setupUI();
    void setupMenuBar();
    void setupStatusBar();
    TubeCAD::AppShell::MainWindowWorkbenchRefs makeWorkbenchRefs();
    void updateStatusBar(const QString& message);
    void updatePolygonCount(qint64 display, qint64 original = 0, bool decimated = false);

    // Core viewer & services
    VTKViewerWidget* m_vtkWidget = nullptr;
    StlLoader* m_stlLoader = nullptr;
    TubeBuilder* m_tubeBuilder = nullptr;
    CenterlineExtractor* m_centerlineExtractor = nullptr;
    SegmentManager* m_segmentManager = nullptr;
    RollCageProject* m_rollCageProject = nullptr;

    // Extracted workflow controllers
    FusionShellController* m_fusionShell = nullptr;
    ProjectPersistenceController* m_persistenceController = nullptr;
    StlImportController* m_stlImportController = nullptr;
    SolidWorksPayloadController* m_solidWorksController = nullptr;
    BentStepWorkflowController* m_bentStepController = nullptr;
    SketchConstraintController* m_sketchConstraintController = nullptr;
    SketchFabController* m_sketchFabController = nullptr;
    SketchSessionController* m_sketchSessionController = nullptr;
    SolidToolController* m_solidToolController = nullptr;
    ScanPrepController* m_scanPrepController = nullptr;
    ScanDatumController* m_scanDatumController = nullptr;
    TubeFrameController* m_tubeFrameController = nullptr;
    TubePanelController* m_tubePanelController = nullptr;
    SegmentWorkflowController* m_segmentController = nullptr;

    // Status bar widgets (hidden when idle; mirrored into Zone 5 ParametricTimelineBar)
    QLabel* m_statusLabel = nullptr;
    QLabel* m_polygonLabel = nullptr;
    QProgressBar* m_progressBar = nullptr;

    // Dock widgets
    QDockWidget* m_sceneBrowserDock = nullptr;
    QDockWidget* m_propertiesDock = nullptr;
    QDockWidget* m_tubeFeatureListDock = nullptr;
    TubeFeatureListPanel* m_tubeFeatureListPanel = nullptr;
    RollCageDock* m_rollCageDock = nullptr;
    SketchToolbar* m_sketchToolbar = nullptr;

    // Menu actions kept synchronized with Ribbon / Controllers
    QMenu* m_panelsMenu = nullptr;
    QAction* m_themeToggleAction = nullptr;
    QAction* m_xrayAction = nullptr;
    QAction* m_pickAction = nullptr;
    QAction* m_snapAction = nullptr;
    QAction* m_exportBentStraightAction = nullptr;
    QAction* m_exportBentYbcAction = nullptr;
    QAction* m_exportBentReportAction = nullptr;

    // State & Undo/Redo
    bool m_xrayEnabled = false;
    bool m_pickingEnabled = false;
    bool m_snapEnabled = false;
    HybridAppMode m_currentMode = HybridAppMode::Normal;
    QUndoStack* m_undoStack = nullptr;
    QAction* m_undoAction = nullptr;
    QAction* m_redoAction = nullptr;

#ifdef TUBECAD_NEW_MODEL
    TubeCAD::Model::PartDocument* m_partDocument = nullptr;
    QDockWidget* m_featureTreeDock = nullptr;
    FeatureTreeWidget* m_featureTreeWidget = nullptr;
    QDockWidget* m_featurePropertyDock = nullptr;
    FeaturePropertyPanel* m_featurePropertyPanel = nullptr;
    vtkSmartPointer<SketchInteractorStyle> m_sketchInteractorStyle;
    SketchVisualizer* m_sketchVisualizer = nullptr;
    ReferencePlaneVisualizer* m_referencePlaneVisualizer = nullptr;
#endif
};
