# Phase 5: Application Layer

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this phase.
>
> Read `00-MASTER-PLAN.md` for context. This file contains only Phase 5 tasks.

**Goal:** Implement MainWindow, DocumentManager, và CommandManager để hoàn thiện application.

**Dependencies:** Phase 4 complete (UI panels and toolbars)

**Milestone M4:** MainWindow integrates all panels, save/load works, undo/redo works, export STEP/STL

---

## Task 5.1: Implement MainWindow

**Files:**
- Create: `apps/TubeCAD/CMakeLists.txt`
- Create: `apps/TubeCAD/include/MainWindow.h`
- Create: `apps/TubeCAD/src/MainWindow.cpp`

**Key changes from current:**
- Mode-based UI (Normal, Sketch, TubeDrawing)
- Toolbar switching based on mode
- Feature tree integration

**Step 1: Viết CMakeLists.txt**

```cmake
# apps/TubeCAD/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD LANGUAGES CXX)

set(APP_SOURCES
    src/main.cpp
    src/MainWindow.cpp
    src/DocumentManager.cpp
    src/Commands/CommandManager.cpp
)

set(APP_HEADERS
    include/MainWindow.h
    include/DocumentManager.h
    include/Commands/ICommand.h
    include/Commands/CommandManager.h
)

set(APP_RESOURCES
    resources/resources.qrc
)

add_executable(TubeCAD ${APP_SOURCES} ${APP_HEADERS} ${APP_RESOURCES})

target_include_directories(TubeCAD
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(TubeCAD
    PRIVATE
        TubeCAD.UI
        TubeCAD.Viewer
        TubeCAD.Model
        TubeCAD.Parametric
        TubeCAD.Geometry
        Qt6::Core
        Qt6::Widgets
)

set_target_properties(TubeCAD PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    AUTORCC ON
    WIN32_EXECUTABLE ON
)
```

**Step 2: Viết MainWindow.h**

```cpp
// apps/TubeCAD/include/MainWindow.h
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
 * @brief Main application window
 */
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow();

    // === Document ===
    Model::PartDocument* currentDocument() const;
    void setCurrentDocument(Model::PartDocument* document);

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
    void checkUnsavedChanges();

    // Managers
    std::unique_ptr<DocumentManager> m_documentManager;
    std::unique_ptr<CommandManager> m_commandManager;

    // Widgets
    Viewer::ViewerWidget* m_viewer;
    UI::FeatureTreePanel* m_featureTree;
    UI::PropertyPanel* m_propertyPanel;

    // Toolbars
    UI::TubeToolbar* m_tubeToolbar;
    UI::SketchToolbar* m_sketchToolbar;
    QToolBar* m_viewToolbar;
    QToolBar* m_fileToolbar;

    // State
    AppMode m_currentMode = AppMode::Normal;

    // Menus
    QMenu* m_fileMenu;
    QMenu* m_editMenu;
    QMenu* m_viewMenu;
    QMenu* m_tubeMenu;
    QMenu* m_helpMenu;
    QMenu* m_recentFilesMenu;
};

} // namespace TubeCAD::App
```

**Step 3: Commit**

```bash
git add apps/TubeCAD/
git commit -m "feat(app): add MainWindow with mode-based UI

- Mode switching: Normal, Sketch, TubeDrawing
- Dynamic toolbar visibility
- Menu system with shortcuts
- Dock widget integration

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 5.2: Implement CommandManager

**Files:**
- Create: `apps/TubeCAD/include/Commands/ICommand.h`
- Create: `apps/TubeCAD/include/Commands/CommandManager.h`
- Create: `apps/TubeCAD/src/Commands/CommandManager.cpp`

**Step 1: Viết ICommand.h**

```cpp
// apps/TubeCAD/include/Commands/ICommand.h
#pragma once

#include <QString>
#include <memory>
#include <functional>

namespace TubeCAD::App {

/**
 * @brief Base interface for commands
 */
class ICommand {
public:
    virtual ~ICommand() = default;

    virtual QString name() const = 0;
    virtual bool execute() = 0;
    virtual bool canExecute() const = 0;
};

using CommandFactory = std::function<std::unique_ptr<ICommand>()>;

} // namespace TubeCAD::App
```

**Step 2: Viết CommandManager.h**

```cpp
// apps/TubeCAD/include/Commands/CommandManager.h
#pragma once

#include "ICommand.h"
#include <QObject>
#include <unordered_map>

namespace TubeCAD::App {

/**
 * @brief Manages command registration and execution
 */
class CommandManager : public QObject {
    Q_OBJECT

public:
    explicit CommandManager(QObject* parent = nullptr);

    void registerCommand(const QString& id, CommandFactory factory);
    bool executeCommand(const QString& id);
    bool canExecuteCommand(const QString& id) const;
    QStringList registeredCommands() const;

signals:
    void commandExecuted(const QString& id, bool success);
    void commandFailed(const QString& id, const QString& error);

private:
    std::unordered_map<QString, CommandFactory> m_factories;
};

} // namespace TubeCAD::App
```

**Step 3: Commit**

```bash
git add apps/TubeCAD/include/Commands/
git commit -m "feat(app): add CommandManager

- Command registration by ID
- Factory-based command creation
- Execution status signaling

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 5.3: Implement DocumentManager

**Files:**
- Create: `apps/TubeCAD/include/DocumentManager.h`
- Create: `apps/TubeCAD/src/DocumentManager.cpp`

**Key features:**
- Multiple document support
- Recent files
- Auto-save

**Step 1: Viết DocumentManager.h**

```cpp
// apps/TubeCAD/include/DocumentManager.h
#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <memory>
#include <vector>

namespace TubeCAD::Model {
class IDocument;
class PartDocument;
class AssemblyDocument;
}

namespace TubeCAD::App {

/**
 * @brief Manages document lifecycle
 */
class DocumentManager : public QObject {
    Q_OBJECT

public:
    explicit DocumentManager(QObject* parent = nullptr);
    ~DocumentManager();

    // === Document Operations ===
    Model::PartDocument* newPart();
    Model::AssemblyDocument* newAssembly();
    Model::IDocument* open(const QString& path);
    bool save(Model::IDocument* document);
    bool saveAs(Model::IDocument* document, const QString& path);
    bool close(Model::IDocument* document);
    bool closeAll();

    // === Document Access ===
    std::vector<Model::IDocument*> documents() const;
    Model::IDocument* currentDocument() const { return m_currentDocument; }
    void setCurrentDocument(Model::IDocument* document);

    // === Recent Files ===
    QStringList recentFiles() const;
    void addRecentFile(const QString& path);
    void clearRecentFiles();
    void setMaxRecentFiles(int count);

    // === Auto-Save ===
    void setAutoSaveEnabled(bool enabled);
    bool isAutoSaveEnabled() const;
    void setAutoSaveInterval(int ms);

signals:
    void documentCreated(Model::IDocument* document);
    void documentOpened(Model::IDocument* document);
    void documentSaved(Model::IDocument* document);
    void documentClosed(Model::IDocument* document);
    void currentDocumentChanged(Model::IDocument* document);
    void recentFilesChanged();

private slots:
    void onAutoSaveTimer();

private:
    void loadRecentFiles();
    void saveRecentFiles();

    std::vector<std::unique_ptr<Model::IDocument>> m_documents;
    Model::IDocument* m_currentDocument = nullptr;

    QStringList m_recentFiles;
    int m_maxRecentFiles = 10;

    bool m_autoSaveEnabled = true;
    int m_autoSaveInterval = 60000;  // 1 minute
    QTimer* m_autoSaveTimer;
};

} // namespace TubeCAD::App
```

**Step 2: Commit**

```bash
git add apps/TubeCAD/include/DocumentManager.h
git commit -m "feat(app): add DocumentManager

- Multi-document support
- Recent files persistence
- Auto-save with configurable interval

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Verification Checklist

### M4: Full Application

After completing Phase 5, verify:

- [ ] Application builds and runs
- [ ] New/Open/Save/SaveAs work correctly
- [ ] Export STEP and STL produce valid files
- [ ] Recent files menu populates correctly
- [ ] Undo/redo work for basic operations
- [ ] Mode switching (Normal ↔ TubeDrawing) works
- [ ] Feature tree syncs with document

### Test Commands

```bash
# Build application
cmake --build build --config Release --target TubeCAD

# Run application
./build/apps/TubeCAD/Release/TubeCAD.exe
```

---

## Next Phase

After completing Phase 5, proceed to `phase-6-assembly-drawing.md` for:
- Task 6.1: AssemblyDocument
- Task 6.2: Assembly Constraints
- Task 6.3: DrawingDocument
- Task 6.4: Drawing Views
- Task 6.5: BOM and Annotations
