# Phase 3: Viewer Layer

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this phase.
>
> Read `00-MASTER-PLAN.md` for context. This file contains only Phase 3 tasks.

**Goal:** Implement ViewerWidget với VTK integration, SelectionManager, và các interaction modes.

**Dependencies:** Phase 2 complete (Model layer with PartDocument)

**Milestone M3:** ViewerWidget displays Part, selection highlights, drawing modes work like legacy

---

## Task 3.1: Implement ViewerWidget

**Files:**
- Create: `libs/TubeCAD.Viewer/CMakeLists.txt`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Core/ViewerWidget.h`
- Create: `libs/TubeCAD.Viewer/src/Core/ViewerWidget.cpp`

**Key responsibilities:**
- VTK render window integration
- Camera controls
- Mode switching (Normal, Sketch, TubeDrawing)
- Picking support

**Step 1: Viết CMakeLists.txt**

```cmake
# libs/TubeCAD.Viewer/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Viewer LANGUAGES CXX)

set(VIEWER_SOURCES
    src/Core/ViewerWidget.cpp
    src/Selection/SelectionManager.cpp
    src/Modes/NormalMode.cpp
    src/Modes/SketchMode.cpp
    src/Modes/TubeDrawingMode.cpp
    src/Tools/SketchTools/LineTool.cpp
    src/Tools/SketchTools/CircleTool.cpp
    src/Tools/TubeTools/TubeDrawingTool.cpp
    src/Renderers/FeatureRenderer.cpp
)

set(VIEWER_HEADERS
    include/TubeCAD/Viewer/Core/ViewerWidget.h
    include/TubeCAD/Viewer/Selection/SelectionManager.h
    include/TubeCAD/Viewer/Modes/IViewerMode.h
    include/TubeCAD/Viewer/Modes/NormalMode.h
    include/TubeCAD/Viewer/Modes/SketchMode.h
    include/TubeCAD/Viewer/Modes/TubeDrawingMode.h
    include/TubeCAD/Viewer/Tools/ITool.h
    include/TubeCAD/Viewer/Tools/SketchTools/LineTool.h
    include/TubeCAD/Viewer/Tools/TubeTools/TubeDrawingTool.h
    include/TubeCAD/Viewer/Renderers/FeatureRenderer.h
)

add_library(TubeCAD.Viewer STATIC ${VIEWER_SOURCES} ${VIEWER_HEADERS})

target_include_directories(TubeCAD.Viewer
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.Viewer
    PUBLIC
        TubeCAD.Model
        Qt6::Core
        Qt6::Widgets
        VTK::GUISupportQt
        VTK::RenderingCore
        VTK::InteractionStyle
        VTK::RenderingOpenGL2
)

set_target_properties(TubeCAD.Viewer PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
)
```

**Step 2: Viết ViewerWidget.h**

```cpp
// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Core/ViewerWidget.h
#pragma once

#include <QWidget>
#include <QVTKOpenGLNativeWidget.h>
#include <vtkSmartPointer.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <memory>
#include <optional>
#include <gp_Pnt.hxx>

class vtkActor;
class vtkInteractorStyle;

namespace TubeCAD::Model {
class IDocument;
class PartDocument;
}

namespace TubeCAD::Viewer {

class IViewerMode;
class SelectionManager;
class FeatureRenderer;

/**
 * @brief Main 3D viewer widget
 *
 * Wraps VTK rendering with Qt integration.
 * Supports multiple interaction modes.
 */
class ViewerWidget : public QVTKOpenGLNativeWidget {
    Q_OBJECT

public:
    explicit ViewerWidget(QWidget* parent = nullptr);
    ~ViewerWidget() override;

    // === Document ===
    void setDocument(Model::PartDocument* document);
    Model::PartDocument* document() const { return m_document; }

    // === Renderer Access ===
    vtkRenderer* renderer() const { return m_renderer; }
    vtkRenderWindow* renderWindow() const;

    // === Mode Management ===
    enum class ViewerModeType {
        Normal,         // Pan, zoom, rotate
        Sketch,         // 2D sketch editing
        TubeDrawing,    // 3D tube centerline drawing
        PointEdit       // Edit existing centerline points
    };

    void setMode(ViewerModeType mode);
    ViewerModeType currentMode() const { return m_currentModeType; }
    IViewerMode* currentModeObject() const { return m_currentMode; }

    // === Camera ===
    void resetCamera();
    void setViewFront();
    void setViewBack();
    void setViewLeft();
    void setViewRight();
    void setViewTop();
    void setViewBottom();
    void setViewIsometric();
    void fitAll();
    void fitSelected();

    // === Picking ===
    std::optional<gp_Pnt> pickPointOnMesh(int screenX, int screenY);
    int pickFeature(int screenX, int screenY);

    // === Display ===
    void setMeshVisible(bool visible);
    bool isMeshVisible() const;
    void setDatumVisible(bool visible);
    bool isDatumVisible() const;
    void setOriginVisible(bool visible);
    bool isOriginVisible() const;
    void refresh();

    // === Selection ===
    SelectionManager* selectionManager() const { return m_selectionManager.get(); }

signals:
    void modeChanged(ViewerModeType mode);
    void pickCompleted(const gp_Pnt& point);
    void featurePicked(int featureId);
    void viewChanged();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void setupRenderer();
    void setupInteractor();
    void createModes();
    void updateDocumentDisplay();

    Model::PartDocument* m_document = nullptr;

    vtkSmartPointer<vtkRenderer> m_renderer;
    vtkSmartPointer<vtkInteractorStyle> m_interactorStyle;

    std::unique_ptr<SelectionManager> m_selectionManager;
    std::unique_ptr<FeatureRenderer> m_featureRenderer;

    // Modes
    ViewerModeType m_currentModeType = ViewerModeType::Normal;
    IViewerMode* m_currentMode = nullptr;
    std::unique_ptr<IViewerMode> m_normalMode;
    std::unique_ptr<IViewerMode> m_sketchMode;
    std::unique_ptr<IViewerMode> m_tubeDrawingMode;
    std::unique_ptr<IViewerMode> m_pointEditMode;

    // Visibility flags
    bool m_meshVisible = true;
    bool m_datumVisible = true;
    bool m_originVisible = true;
};

} // namespace TubeCAD::Viewer
```

**Step 3: Viết ViewerWidget.cpp**

```cpp
// libs/TubeCAD.Viewer/src/Core/ViewerWidget.cpp

#include <TubeCAD/Viewer/Core/ViewerWidget.h>
#include <TubeCAD/Viewer/Selection/SelectionManager.h>
#include <TubeCAD/Viewer/Modes/NormalMode.h>
#include <TubeCAD/Viewer/Modes/SketchMode.h>
#include <TubeCAD/Viewer/Modes/TubeDrawingMode.h>

#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkCellPicker.h>
#include <vtkCamera.h>

namespace TubeCAD::Viewer {

ViewerWidget::ViewerWidget(QWidget* parent)
    : QVTKOpenGLNativeWidget(parent)
{
    setupRenderer();
    setupInteractor();
    createModes();

    m_selectionManager = std::make_unique<SelectionManager>(m_renderer);

    // Start in normal mode
    setMode(ViewerModeType::Normal);
}

ViewerWidget::~ViewerWidget() = default;

void ViewerWidget::setupRenderer() {
    auto renWin = vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New();
    setRenderWindow(renWin);

    m_renderer = vtkSmartPointer<vtkRenderer>::New();
    m_renderer->SetBackground(0.2, 0.2, 0.2);  // Dark gray background
    m_renderer->SetBackground2(0.4, 0.4, 0.4);
    m_renderer->GradientBackgroundOn();

    renWin->AddRenderer(m_renderer);
}

void ViewerWidget::setupInteractor() {
    m_interactorStyle = vtkSmartPointer<vtkInteractorStyleTrackballCamera>::New();
    renderWindow()->GetInteractor()->SetInteractorStyle(m_interactorStyle);
}

void ViewerWidget::createModes() {
    m_normalMode = std::make_unique<NormalMode>(this);
    m_sketchMode = std::make_unique<SketchMode>(this);
    m_tubeDrawingMode = std::make_unique<TubeDrawingMode>(this);
    m_pointEditMode = std::make_unique<PointEditMode>(this);
}

void ViewerWidget::setMode(ViewerModeType mode) {
    if (m_currentMode) {
        m_currentMode->deactivate();
    }

    m_currentModeType = mode;

    switch (mode) {
        case ViewerModeType::Normal:
            m_currentMode = m_normalMode.get();
            break;
        case ViewerModeType::Sketch:
            m_currentMode = m_sketchMode.get();
            break;
        case ViewerModeType::TubeDrawing:
            m_currentMode = m_tubeDrawingMode.get();
            break;
        case ViewerModeType::PointEdit:
            m_currentMode = m_pointEditMode.get();
            break;
    }

    if (m_currentMode) {
        m_currentMode->activate();
    }

    emit modeChanged(mode);
}

void ViewerWidget::setDocument(Model::PartDocument* document) {
    m_document = document;
    updateDocumentDisplay();

    if (m_document) {
        connect(m_document, &Model::PartDocument::featureModified,
                this, &ViewerWidget::updateDocumentDisplay);
        connect(m_document, &Model::PartDocument::recomputeFinished,
                this, &ViewerWidget::updateDocumentDisplay);
    }
}

std::optional<gp_Pnt> ViewerWidget::pickPointOnMesh(int screenX, int screenY) {
    auto picker = vtkSmartPointer<vtkCellPicker>::New();
    picker->SetTolerance(0.005);

    if (picker->Pick(screenX, screenY, 0, m_renderer)) {
        double* pos = picker->GetPickPosition();
        return gp_Pnt(pos[0], pos[1], pos[2]);
    }

    return std::nullopt;
}

// Camera methods
void ViewerWidget::resetCamera() {
    m_renderer->ResetCamera();
    refresh();
}

void ViewerWidget::setViewFront() {
    auto camera = m_renderer->GetActiveCamera();
    camera->SetPosition(0, -1000, 0);
    camera->SetFocalPoint(0, 0, 0);
    camera->SetViewUp(0, 0, 1);
    resetCamera();
}

void ViewerWidget::setViewIsometric() {
    auto camera = m_renderer->GetActiveCamera();
    camera->SetPosition(1000, -1000, 1000);
    camera->SetFocalPoint(0, 0, 0);
    camera->SetViewUp(0, 0, 1);
    resetCamera();
}

void ViewerWidget::refresh() {
    renderWindow()->Render();
}

// Event forwarding to current mode
void ViewerWidget::mousePressEvent(QMouseEvent* event) {
    if (m_currentMode) {
        m_currentMode->onMousePress(event->x(), event->y(), event->button());
    }
    QVTKOpenGLNativeWidget::mousePressEvent(event);
}

void ViewerWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_currentMode) {
        m_currentMode->onMouseMove(event->x(), event->y());
    }
    QVTKOpenGLNativeWidget::mouseMoveEvent(event);
}

void ViewerWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (m_currentMode) {
        m_currentMode->onMouseRelease(event->x(), event->y(), event->button());
    }
    QVTKOpenGLNativeWidget::mouseReleaseEvent(event);
}

void ViewerWidget::keyPressEvent(QKeyEvent* event) {
    if (m_currentMode) {
        m_currentMode->onKeyPress(event->key());
    }
    QVTKOpenGLNativeWidget::keyPressEvent(event);
}

} // namespace TubeCAD::Viewer
```

**Step 4: Commit**

```bash
git add libs/TubeCAD.Viewer/
git commit -m "feat(viewer): add ViewerWidget with VTK integration

- Qt/VTK widget with render window
- Mode system for different interactions
- Camera controls (isometric, front, etc.)
- Mesh picking support

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 3.2: Implement SelectionManager

**Files:**
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionManager.h`
- Create: `libs/TubeCAD.Viewer/src/Selection/SelectionManager.cpp`

**Key responsibilities:**
- Entity selection (vertex, edge, face, solid)
- Multi-selection support
- Selection highlighting

**Step 1: Viết SelectionManager.h**

```cpp
// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionManager.h
#pragma once

#include <QObject>
#include <vtkSmartPointer.h>
#include <gp_Pnt.hxx>
#include <set>
#include <optional>
#include <map>
#include <array>

class vtkRenderer;
class vtkActor;

namespace TubeCAD::Viewer {

/**
 * @brief Types of selectable entities
 */
enum class SelectionType {
    None,
    Vertex,
    Edge,
    Face,
    Feature,    // Entire tube/feature
    Point       // Centerline point
};

/**
 * @brief Represents a single selection
 */
struct SelectionInfo {
    SelectionType type = SelectionType::None;
    int featureId = -1;
    int entityIndex = -1;   // Vertex/edge/face index within feature
    int pointIndex = -1;    // For centerline point selection
    gp_Pnt worldPosition;   // Pick position in world coords
};

/**
 * @brief Manages entity selection and highlighting
 */
class SelectionManager : public QObject {
    Q_OBJECT

public:
    explicit SelectionManager(vtkRenderer* renderer, QObject* parent = nullptr);
    ~SelectionManager();

    // === Selection Mode ===
    void setSelectionFilter(SelectionType filter);
    SelectionType selectionFilter() const { return m_filter; }

    void setMultiSelectEnabled(bool enabled);
    bool isMultiSelectEnabled() const { return m_multiSelect; }

    // === Selection Operations ===
    void selectAt(int screenX, int screenY, bool add = false);
    void select(int featureId);
    void select(const SelectionInfo& info);
    void deselect(int featureId);
    void clearSelection();
    void toggleSelection(int featureId);

    // === Query ===
    bool hasSelection() const { return !m_selectedFeatures.empty(); }
    std::set<int> selectedFeatures() const { return m_selectedFeatures; }
    std::optional<int> firstSelectedFeature() const;
    bool isSelected(int featureId) const;
    std::vector<SelectionInfo> selectionInfos() const { return m_selectionInfos; }

    // === Highlighting ===
    void setSelectionColor(double r, double g, double b);
    void setPreselectionColor(double r, double g, double b);
    void updatePreselection(int screenX, int screenY);
    void clearPreselection();

signals:
    void selectionChanged();
    void preselectionChanged(int featureId);

private:
    void updateHighlighting();
    void highlightActor(vtkActor* actor, bool selected);
    vtkActor* findActorForFeature(int featureId);

    vtkRenderer* m_renderer;

    SelectionType m_filter = SelectionType::Feature;
    bool m_multiSelect = false;

    std::set<int> m_selectedFeatures;
    std::vector<SelectionInfo> m_selectionInfos;
    int m_preselectedFeature = -1;

    // Colors
    double m_selectionColor[3] = {0.0, 0.8, 0.0};   // Green
    double m_preselectionColor[3] = {0.8, 0.8, 0.0}; // Yellow

    // Original colors for restoration
    std::map<vtkActor*, std::array<double, 3>> m_originalColors;
};

} // namespace TubeCAD::Viewer
```

**Step 2: Commit**

```bash
git add libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/
git commit -m "feat(viewer): add SelectionManager

- Selection filtering by entity type
- Multi-selection support
- Pre-selection highlighting on hover
- Color customization

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 3.3: Implement ViewerModes

**Files:**
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/IViewerMode.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/NormalMode.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/SketchMode.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/TubeDrawingMode.h`

**Step 1: Viết IViewerMode.h**

```cpp
// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/IViewerMode.h
#pragma once

#include <QObject>
#include <Qt>

namespace TubeCAD::Viewer {

/**
 * @brief Base interface for viewer interaction modes
 */
class IViewerMode : public QObject {
    Q_OBJECT

public:
    explicit IViewerMode(QObject* parent = nullptr) : QObject(parent) {}
    virtual ~IViewerMode() = default;

    virtual QString name() const = 0;

    virtual void activate() = 0;
    virtual void deactivate() = 0;

    virtual void onMousePress(int x, int y, Qt::MouseButton button) = 0;
    virtual void onMouseMove(int x, int y) = 0;
    virtual void onMouseRelease(int x, int y, Qt::MouseButton button) = 0;
    virtual void onKeyPress(int key) = 0;

signals:
    void modeCompleted();
    void modeCancelled();
};

} // namespace TubeCAD::Viewer
```

**Step 2: Viết NormalMode.h**

```cpp
// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/NormalMode.h
#pragma once

#include "IViewerMode.h"

namespace TubeCAD::Viewer {

class ViewerWidget;

/**
 * @brief Normal viewing mode
 *
 * Standard camera controls (pan, zoom, rotate).
 * Click to select features.
 */
class NormalMode : public IViewerMode {
    Q_OBJECT

public:
    explicit NormalMode(ViewerWidget* viewer);

    QString name() const override { return "Normal"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

private:
    ViewerWidget* m_viewer;
};

} // namespace TubeCAD::Viewer
```

**Step 3: Commit**

```bash
git add libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/
git commit -m "feat(viewer): add IViewerMode and NormalMode

- IViewerMode: Base interface for interaction modes
- NormalMode: Standard viewing with selection

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 3.4: Implement TubeDrawingMode (EXISTING WORKFLOW)

**Files:**
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/TubeDrawingMode.h`
- Create: `libs/TubeCAD.Viewer/src/Modes/TubeDrawingMode.cpp`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/TubeTools/TubeDrawingTool.h`

**Step 1: Viết TubeDrawingTool.h**

```cpp
// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/TubeTools/TubeDrawingTool.h
#pragma once

#include "../ITool.h"
#include <gp_Pnt.hxx>
#include <memory>

namespace TubeCAD::Viewer {

/**
 * @brief Tool for interactive tube centerline drawing
 *
 * This implements Workflow B - the existing 3D tube drawing workflow.
 *
 * Usage:
 * 1. First click: Place anchor point on mesh
 * 2. Subsequent clicks: Add FIXED points
 * 3. Mouse move: Preview flexible point position
 * 4. Enter/Double-click: Finish centerline
 * 5. Escape: Cancel
 */
class TubeDrawingTool : public ITool {
    Q_OBJECT

public:
    explicit TubeDrawingTool(QObject* parent = nullptr);
    ~TubeDrawingTool();

    QString name() const override { return "Tube Drawing"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

    // === Tube Parameters ===
    void setOuterDiameter(double od);
    void setDefaultBendRadius(double radius);
    void setAutoArcEnabled(bool enabled);

signals:
    void anchorPlaced(const gp_Pnt& position);
    void pointAdded(int index, const gp_Pnt& position);
    void pointMoved(int index, const gp_Pnt& position);
    void centerlineCompleted();
    void bendRadiusRequired(int pointIndex, double angle);

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace TubeCAD::Viewer
```

**Step 2: Viết TubeDrawingMode.h**

```cpp
// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/TubeDrawingMode.h
#pragma once

#include "IViewerMode.h"
#include <memory>

namespace TubeCAD::Model {
class TubeFeature;
}

namespace TubeCAD::Viewer {

class ViewerWidget;
class TubeDrawingTool;

/**
 * @brief Mode for interactive 3D tube drawing (Workflow B)
 *
 * This mode preserves the existing tube drawing workflow:
 * - Click on mesh to place points
 * - Auto-arc insertion at bends
 * - Preview solid as you draw
 * - Enter to finish, Escape to cancel
 */
class TubeDrawingMode : public IViewerMode {
    Q_OBJECT

public:
    explicit TubeDrawingMode(ViewerWidget* viewer);
    ~TubeDrawingMode();

    QString name() const override { return "Tube Drawing"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

    // === Tube being drawn ===
    void setActiveTube(Model::TubeFeature* tube);
    Model::TubeFeature* activeTube() const;

    // === Parameters ===
    void setOuterDiameter(double od);
    void setDefaultBendRadius(double radius);

signals:
    void tubeCompleted(Model::TubeFeature* tube);
    void tubeCancelled();
    void pointAdded(int index);
    void requestBendRadius(int pointIndex);

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace TubeCAD::Viewer
```

**Step 3: Commit**

```bash
git add libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/TubeTools/
git add libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/TubeDrawingMode.h
git commit -m "feat(viewer): add TubeDrawingMode for Workflow B

- TubeDrawingTool: Interactive centerline drawing
- TubeDrawingMode: Mode wrapper with tube management
- Preserves existing 3D drawing workflow

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 3.5: Implement SketchMode

**Files:**
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/SketchMode.h`
- Create: `libs/TubeCAD.Viewer/src/Modes/SketchMode.cpp`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools/ISketchTool.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools/LineTool.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools/CircleTool.h`

**Step 1: Viết SketchMode.h**

```cpp
// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/SketchMode.h
#pragma once

#include "IViewerMode.h"
#include <memory>

namespace TubeCAD::Model {
class Sketch;
}

namespace TubeCAD::Viewer {

class ViewerWidget;
class ISketchTool;

/**
 * @brief Mode for 2D sketch editing (Workflow A)
 *
 * Features:
 * - Constrained 2D drawing on a plane
 * - Snap to grid and entities
 * - Tool switching (line, circle, arc)
 * - Constraint visualization
 */
class SketchMode : public IViewerMode {
    Q_OBJECT

public:
    explicit SketchMode(ViewerWidget* viewer);
    ~SketchMode();

    QString name() const override { return "Sketch"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

    // === Active Sketch ===
    void setActiveSketch(Model::Sketch* sketch);
    Model::Sketch* activeSketch() const;

    // === Tool Management ===
    enum class ToolType {
        Select,
        Line,
        Circle,
        Arc,
        Rectangle,
        Point
    };

    void setTool(ToolType tool);
    ToolType currentTool() const;

signals:
    void sketchCompleted();
    void sketchCancelled();
    void toolChanged(ToolType tool);

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace TubeCAD::Viewer
```

**Step 2: Commit**

```bash
git add libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/SketchMode.h
git add libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools/
git commit -m "feat(viewer): add SketchMode for Workflow A

- SketchMode: 2D sketch editing on plane
- Tool system: Line, Circle, Arc, etc.
- Constraint support via SolveSpace

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Verification Checklist

### M3: Interactive Editing Works

After completing Phase 3, verify:

- [ ] `cmake --build build --target TubeCAD.Viewer` succeeds
- [ ] ViewerWidget displays PartDocument
- [ ] Selection highlights entities
- [ ] TubeDrawingMode works like legacy CustomInteractorStyle
- [ ] SketchMode allows basic drawing (line, circle)

### Test Commands

```bash
# Build Viewer library
cmake --build build --config Release --target TubeCAD.Viewer

# Run Viewer tests
ctest --test-dir build -C Release -R "Viewer" --output-on-failure
```

---

## Next Phase

After completing Phase 3, proceed to `phase-4-ui-layer.md` for:
- Task 4.1: FeatureTreePanel
- Task 4.2: PropertyPanel
- Task 4.3: SketchToolbar
- Task 4.4: TubeToolbar
- Task 4.5: StatusBar
