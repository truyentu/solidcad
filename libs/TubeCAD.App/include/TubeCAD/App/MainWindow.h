// libs/TubeCAD.App/include/TubeCAD/App/MainWindow.h
#pragma once

#include <QMainWindow>
#include <memory>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::Viewer {
class ViewerWidget;
}

namespace TubeCAD::UI {
class FeatureTreePanel;
class PropertyPanel;
class TubeToolbar;
class SketchToolbar;
}

namespace TubeCAD::App {

class DocumentManager;
class CommandManager;

/**
 * @brief Main application window (new architecture)
 *
 * This is the new MainWindow for the 7-layer architecture.
 * The existing src/app/MainWindow.cpp remains unchanged for now.
 */
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // === Document ===
    Model::PartDocument* currentDocument() const;
    void setCurrentDocument(Model::PartDocument* document);

    // === Managers ===
    DocumentManager* documentManager() const { return m_documentManager.get(); }
    CommandManager* commandManager() const { return m_commandManager.get(); }

    // === Mode ===
    enum class AppMode {
        Normal,
        Sketch,
        TubeDrawing
    };

    AppMode currentMode() const { return m_currentMode; }
    void setMode(AppMode mode);

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    // File menu
    void onNewPart();
    void onOpen();
    void onSave();
    void onSaveAs();
    void onExportSTEP();
    void onExportSTL();
    void onRecentFile();

    // Edit menu
    void onUndo();
    void onRedo();
    void onDelete();

    // Tube menu
    void onNewTube();
    void onEditTube();
    void onFinishTube();
    void onCancelTube();
    void onBuildAll();
    void onTrimIntersections();
    void onDetectNodes();
    void onExportBendData();

    // View menu
    void onFitAll();
    void onSetView(int viewIndex);
    void onToggleMesh();
    void onToggleDatum();

    // Mode changes
    void onModeChanged(AppMode mode);
    void onDocumentModified();
    void onSelectionChanged();

private:
    void setupUI();
    void setupMenus();
    void setupToolbars();
    void setupDockWidgets();
    void setupStatusBar();
    void setupConnections();

    void updateWindowTitle();
    void updateToolbarsForMode(AppMode mode);
    bool checkUnsavedChanges();

    // Managers
    std::unique_ptr<DocumentManager> m_documentManager;
    std::unique_ptr<CommandManager> m_commandManager;

    // Widgets
    Viewer::ViewerWidget* m_viewer = nullptr;
    UI::FeatureTreePanel* m_featureTree = nullptr;
    UI::PropertyPanel* m_propertyPanel = nullptr;

    // Toolbars
    UI::TubeToolbar* m_tubeToolbar = nullptr;
    UI::SketchToolbar* m_sketchToolbar = nullptr;
    QToolBar* m_viewToolbar = nullptr;
    QToolBar* m_fileToolbar = nullptr;

    // State
    AppMode m_currentMode = AppMode::Normal;

    // Menus
    QMenu* m_fileMenu = nullptr;
    QMenu* m_editMenu = nullptr;
    QMenu* m_viewMenu = nullptr;
    QMenu* m_tubeMenu = nullptr;
    QMenu* m_helpMenu = nullptr;
    QMenu* m_recentFilesMenu = nullptr;
};

} // namespace TubeCAD::App
