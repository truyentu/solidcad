/**
 * @file MainWindow.h
 * @brief Main application window
 */

#pragma once

#include <QMainWindow>
#include <QPointer>
#include <QUndoStack>
#include <vtkSmartPointer.h>
#include <vtkPolyData.h>
#include "AppMode.h"

// Forward declarations
class VTKViewerWidget;
class StlLoader;
class TubeBuilder;
class CenterlineExtractor;
class SegmentManager;
class ProjectManager;
class RollCageProject;
class RollCageDock;
struct ExtractionResult;
class QLabel;
class QProgressBar;
class QDockWidget;
class QListWidget;
class QDoubleSpinBox;
class QPushButton;
class QComboBox;
class QCheckBox;
class QAction;
class QUndoView;
class QToolButton;
class ViewTogglePopup;
class OriginVisualizer;
class SketchToolbar;
class SketchInteractorStyle;
class SketchVisualizer;
class FeatureTreeWidget;
class FeaturePropertyPanel;

// NEW: TubeCAD Model
namespace TubeCAD::Model {
    class PartDocument;
    class Sketch;
}

/**
 * @class MainWindow
 * @brief Cửa sổ chính của ứng dụng TubeCAD
 *
 * Chứa VTK viewer, menu bar, toolbar và status bar
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

public slots:
    // File operations
    void onImportSTL();
    void onSaveProject();
    void onOpenProject();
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
    void onAddCenterlinePoint(double x, double y, double z,
                              double axisX, double axisY, double axisZ,
                              double radius);
    void onRemovePIPoint();
    void onClearPIPoints();
    void onBuildTube();

private slots:
    // STL Loader callbacks
    void onStlLoadStarted(const QString& filePath);
    void onStlLoadComplete(vtkPolyData* data);
    void onStlLoadProgress(int percent, const QString& stage);
    void onStlLoadError(const QString& error);

    // Centerline extraction callbacks
    void onExtractionProgress(int percent, const QString& stage);
    void onExtractionComplete(const ExtractionResult& result);

#ifdef TUBECAD_NEW_MODEL
    // Feature menu slots
    void onNewSketch();
    void onExtrude();
    void onCutExtrude();
    void onRevolve();
    void onFillet();
    void onChamfer();
    void onCloseSketch();
    void onEditSketch(TubeCAD::Model::Sketch* sketch);
    void onDeleteSketchRequested(TubeCAD::Model::Sketch* sketch);
    void onSketchLineTool();
    void onSketchCircleTool();
    void onSketchRectangleTool();
    void onSketchArcTool();
    void onSketchTrimTool();
    void onSketchOffsetTool();

    // Constraint slots
    void onCoincidentConstraint();
    void onHorizontalConstraint();
    void onVerticalConstraint();
    void onParallelConstraint();
    void onPerpendicularConstraint();
    void onEqualConstraint();
    void onDistanceConstraint();
    void onAngleConstraint();
    void onRadiusConstraint();
    void onFixConstraint();

    // Feature visualization
    void updateFeatureVisualization();
#endif

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void setupUI();
    void setupMenuBar();
    void setupToolBar();
    void setupStatusBar();
    void setupDockWidgets();
    void setupTubePanel();
    void setupUndoRedo();
    void setupViewToggle();
    void createConnections();

    void loadSTLFile(const QString& filePath);
    void updateStatusBar(const QString& message);
    void updatePolygonCount(qint64 display, qint64 original = 0, bool decimated = false);
    void updatePIPointList();
    void updateSegmentButtons();

    // UI Components
    VTKViewerWidget* m_vtkWidget;
    StlLoader* m_stlLoader;
    TubeBuilder* m_tubeBuilder;
    CenterlineExtractor* m_centerlineExtractor;
    SegmentManager* m_segmentManager;
    ProjectManager* m_projectManager;

    // Status bar widgets
    QLabel* m_statusLabel;
    QLabel* m_polygonLabel;
    QProgressBar* m_progressBar;

    // Dock widgets
    QDockWidget* m_propertiesDock;
    QDockWidget* m_sceneTreeDock;
    QDockWidget* m_tubePanelDock;
    RollCageDock* m_rollCageDock;

    // Roll Cage Project
    RollCageProject* m_rollCageProject;

    // Tube panel widgets
    QListWidget* m_piPointList;
    QDoubleSpinBox* m_diameterSpin;
    QDoubleSpinBox* m_bendRadiusSpin;
    QPushButton* m_autoExtractBtn;
    QPushButton* m_buildButton;
    QPushButton* m_exportStepBtn;
    QPushButton* m_exportLraBtn;

    // Segment mode widgets
    QComboBox* m_segmentModeCombo;
    QPushButton* m_createLineBtn;
    QPushButton* m_createArcBtn;
    QPushButton* m_createTangentArcBtn;
    QPushButton* m_deletePointBtn;
    QPushButton* m_clearSegmentsBtn;
    QPushButton* m_exportSegmentsBtn;
    QCheckBox* m_transparentMeshCheck;
    QCheckBox* m_dragModeCheck;

    // State
    QString m_currentFilePath;
    QString m_currentProjectPath;
    bool m_xrayEnabled;
    bool m_pickingEnabled;
    bool m_snapEnabled;
    HybridAppMode m_currentMode = HybridAppMode::Normal;

    // Undo/Redo
    QUndoStack* m_undoStack;
    QAction* m_undoAction;
    QAction* m_redoAction;

    // View Toggle
    QToolButton* m_viewToggleBtn;
    ViewTogglePopup* m_viewTogglePopup;
    OriginVisualizer* m_originVisualizer;

    // Sketch Toolbar
    SketchToolbar* m_sketchToolbar;

    // NEW: Parametric Model (feature flags)
#ifdef TUBECAD_NEW_MODEL
    TubeCAD::Model::PartDocument* m_partDocument;
    TubeCAD::Model::Sketch* m_currentSketch;
    QDockWidget* m_featureTreeDock;
    FeatureTreeWidget* m_featureTreeWidget;
    QDockWidget* m_featurePropertyDock;
    FeaturePropertyPanel* m_featurePropertyPanel;

    // Feature actions
    QAction* m_newSketchAction;
    QAction* m_extrudeAction;
    QAction* m_cutExtrudeAction;
    QAction* m_revolveAction;
    QAction* m_filletAction;
    QAction* m_chamferAction;

    // Sketch drawing
    vtkSmartPointer<SketchInteractorStyle> m_sketchInteractorStyle;
    SketchVisualizer* m_sketchVisualizer;
#endif

    // Accessor for undo stack (for commands)
public:
    QUndoStack* undoStack() const { return m_undoStack; }
    HybridAppMode currentMode() const { return m_currentMode; }

signals:
    void appModeChanged(HybridAppMode mode);
};
