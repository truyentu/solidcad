/**
 * @file RollCageDock.h
 * @brief Main dock widget for Roll Cage design workflow
 *
 * Combines all roll cage related panels and controls in one dock.
 */

#pragma once

#include <QDockWidget>

// Forward declarations
class RollCageProject;
class MultiTubeManager;
class IntersectionVisualizer;
class DatumVisualizer;
class DatumPanel;
class TubeListPanel;
class TubePropertiesPanel;
class TubeCenterline;
class CenterlineVisualizer;
class PointDragInteractorStyle;
class VTKViewerWidget;
class vtkRenderer;
class vtkActor;
class QTabWidget;
class QPushButton;
class QToolBar;
class QLabel;
class QCheckBox;
class QProgressBar;
class QDoubleSpinBox;
class QUndoStack;
class QMenu;

/**
 * @enum AppMode
 * @brief Application mode for multi-tube workflow
 */
enum class AppMode {
    Select,     // Default - select and view tubes
    DrawTube,   // Drawing new tube centerline
    EditTube    // Editing existing tube centerline
};

// Helper for mode names
inline QString appModeToString(AppMode mode) {
    switch (mode) {
        case AppMode::Select:   return QStringLiteral("Select");
        case AppMode::DrawTube: return QStringLiteral("Draw Tube");
        case AppMode::EditTube: return QStringLiteral("Edit Tube");
    }
    return QStringLiteral("Unknown");
}

/**
 * @class RollCageDock
 * @brief Dock widget for Roll Cage design
 */
class RollCageDock : public QDockWidget
{
    Q_OBJECT

public:
    explicit RollCageDock(QWidget* parent = nullptr);
    ~RollCageDock() override;

    // === Setup ===

    /**
     * @brief Set the VTK renderer for visualization
     */
    void setRenderer(vtkRenderer* renderer);

    /**
     * @brief Set the VTK viewer widget (for interactor swapping)
     */
    void setViewerWidget(VTKViewerWidget* viewer);

    /**
     * @brief Set the roll cage project
     */
    void setProject(RollCageProject* project);

    /**
     * @brief Get the project
     */
    RollCageProject* project() const { return m_project; }

    /**
     * @brief Get the multi-tube manager
     */
    MultiTubeManager* tubeManager() const { return m_tubeManager; }

    /**
     * @brief Get the intersection visualizer
     */
    IntersectionVisualizer* intersectionVisualizer() const { return m_intersectionVis; }

    /**
     * @brief Get the datum visualizer
     */
    DatumVisualizer* datumVisualizer() const { return m_datumVis; }

    /**
     * @brief Get the undo stack for undo/redo operations
     */
    QUndoStack* undoStack() const { return m_undoStack; }

    // === Centerline Drawing Mode ===

    /**
     * @brief Start centerline drawing mode
     * Sets up the interactor for placing anchor on mesh
     */
    void startCenterlineDrawing();

    /**
     * @brief Stop centerline drawing mode
     */
    void stopCenterlineDrawing();

    /**
     * @brief Check if in centerline drawing mode
     */
    bool isCenterlineDrawing() const { return m_centerlineDrawing; }

    /**
     * @brief Get the active centerline being drawn
     */
    TubeCenterline* activeCenterline() const { return m_activeCenterline; }

    /**
     * @brief Get the centerline visualizer
     */
    CenterlineVisualizer* centerlineVisualizer() const { return m_centerlineVis; }

    // === App Mode Management ===

    /**
     * @brief Get current application mode
     */
    AppMode currentMode() const { return m_appMode; }

    /**
     * @brief Switch to select mode
     */
    void enterSelectMode();

    /**
     * @brief Switch to draw tube mode
     */
    void enterDrawMode();

    /**
     * @brief Switch to edit tube mode
     * @param tubeId ID of tube to edit
     */
    void enterEditMode(int tubeId);

signals:
    // Mode changes
    void appModeChanged(AppMode newMode);

    // File operations
    void newProjectRequested();
    void openProjectRequested();
    void saveProjectRequested();
    void exportSTEPRequested();
    void exportBOMRequested();

    // Status
    void statusMessage(const QString& message);
    void errorMessage(const QString& error);

public slots:
    // === Project Operations ===
    void onNewProject();
    void onBuildAllTubes();
    void onDetectNodes();
    void onTrimIntersections();
    void onRebuildAll();

    // === Export Operations ===
    void onExportSTEP();
    void onExportAllSTEP();
    void onExportAllSTL();
    void onExportAllIGES();
    void onExportFolderSTEP();
    void onExportFolderSTL();
    void onExportFolderIGES();
    void onExportBOM();
    void onExportTubeSTEP(int tubeId);
    void onExportTubeSTL(int tubeId);
    void onExportTubeIGES(int tubeId);

    // === Tube Operations ===
    void onAddTube();
    void onRemoveTube(int tubeId);
    void onDuplicateTube(int tubeId);
    void onBuildTube(int tubeId);

    // === Point Operations ===
    void onAddPointToTube(int tubeId);
    void onRemovePointFromTube(int tubeId, int pointIndex);

    /**
     * @brief Handle picked point from VTK viewer
     * Adds the picked point to the currently selected tube's centerline
     */
    void onPointPickedFromMesh(double x, double y, double z);

    /**
     * @brief Handle picked actor from VTK viewer (for plane/axis picking)
     */
    void onActorPicked(vtkActor* actor, double x, double y, double z);

    /**
     * @brief Handle picked point drag (for datum creation mode)
     */
    void onPickedPointDragged(int index, double x, double y, double z);

    // === Centerline Drawing ===
    void onStartDrawingTube();
    void onFinishDrawingTube();
    void onCancelDrawingTube();
    void onCenterlinePointAdded(int index);
    void onCenterlineChanged();

    // === Phase 2: Tube Sections ===
    void onAddStraightSection();
    void onAddArcSection();

    // === Visibility ===
    void onToggleNodeVisibility(bool visible);
    void onToggleCurveVisibility(bool visible);

    // === Datum Visibility Control (for View Toggle) ===
    void showAllDatumPlanes();
    void hideAllDatumPlanes();
    void showAllDatumAxes();
    void hideAllDatumAxes();

private slots:
    // Tube selection changed
    void onTubeSelected(int tubeId);

    // Project signals
    void onProjectModified();
    void onTubeBuilt(int tubeId, bool success);
    void onNodesDetected(int count);
    void onIntersectionsTrimmed(int count);
    void onProjectError(const QString& error);

    // View orientation (double-click on plane)
    void onPlaneOrientRequested(double normalX, double normalY, double normalZ,
                                 double centerX, double centerY, double centerZ);

private:
    void setupUI();
    void setupConnections();
    void updateStatusDisplay();
    QString generateNewTubeName() const;
    void setupCenterlineSystem();

    // === Components ===

    // Project and managers
    RollCageProject* m_project = nullptr;
    MultiTubeManager* m_tubeManager = nullptr;
    IntersectionVisualizer* m_intersectionVis = nullptr;
    DatumVisualizer* m_datumVis = nullptr;
    vtkRenderer* m_renderer = nullptr;
    QUndoStack* m_undoStack = nullptr;

    // Centerline drawing
    TubeCenterline* m_activeCenterline = nullptr;
    CenterlineVisualizer* m_centerlineVis = nullptr;
    PointDragInteractorStyle* m_drawingInteractor = nullptr;
    VTKViewerWidget* m_viewerWidget = nullptr;
    bool m_centerlineDrawing = false;

    // Bend radius dialog handling
    void showBendRadiusDialog(int flexiblePointIndex, double bendAngle, double defaultRadius);

    // Main layout
    QTabWidget* m_tabWidget;

    // Panels
    TubeListPanel* m_tubeListPanel;
    TubePropertiesPanel* m_tubePropertiesPanel;
    DatumPanel* m_datumPanel = nullptr;

    // Toolbar
    QToolBar* m_toolbar;
    QPushButton* m_newProjectBtn;
    QPushButton* m_buildAllBtn;
    QPushButton* m_detectNodesBtn;
    QPushButton* m_trimBtn;
    QPushButton* m_rebuildBtn;
    QPushButton* m_exportBtn;
    QMenu* m_exportMenu;

    // Status panel
    QWidget* m_statusPanel;
    QLabel* m_tubeCountLabel;
    QLabel* m_nodeCountLabel;
    QLabel* m_statusLabel;
    QProgressBar* m_progressBar;

    // View options
    QCheckBox* m_showNodesCheck;
    QCheckBox* m_showCurvesCheck;

    // Bend Settings (Auto-Arc)
    QDoubleSpinBox* m_bendRadiusSpin;
    QDoubleSpinBox* m_tubeDiameterSpin;
    QDoubleSpinBox* m_weldGapSpin;
    QCheckBox* m_autoArcCheck;
    QDoubleSpinBox* m_angleThresholdSpin;
    QCheckBox* m_applyRadiusToAllCheck;

    // State
    int m_selectedTubeId = -1;  // Currently selected tube for point picking
    AppMode m_appMode = AppMode::Select;  // Current application mode
    int m_editingTubeId = -1;  // Tube being edited (in EditTube mode)
    int m_drawingTubeId = -1;  // Tube being drawn (in DrawTube mode)
    bool m_planePickingMode = false;  // True when picking plane for offset plane creation
    bool m_axisPickingMode = false;   // True when picking axis for plane from 2 axes

    // Plane resize state
    bool m_resizingPlane = false;     // True when dragging resize handle
    int m_resizePlaneId = -1;         // Plane being resized
    int m_resizeHandleIndex = -1;     // Handle being dragged (0=+X, 1=-X, 2=+Y, 3=-Y)
    double m_resizeStartSize = 0.0;   // Original size before resize
};
