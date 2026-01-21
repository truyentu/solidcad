# Phase 4: UI Layer

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this phase.
>
> Read `00-MASTER-PLAN.md` for context. This file contains only Phase 4 tasks.

**Goal:** Implement UI panels, toolbars, và dialogs cho TubeCAD.

**Dependencies:** Phase 3 complete (ViewerWidget functional)

---

## Task 4.1: Implement FeatureTreePanel

**Files:**
- Create: `libs/TubeCAD.UI/CMakeLists.txt`
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Panels/FeatureTreePanel.h`
- Create: `libs/TubeCAD.UI/src/Panels/FeatureTreePanel.cpp`

**Key features:**
- Tree view of all features
- Drag & drop reordering
- Context menu (edit, delete, suppress)
- Icons for feature types

**Step 1: Viết CMakeLists.txt**

```cmake
# libs/TubeCAD.UI/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.UI LANGUAGES CXX)

set(UI_SOURCES
    src/Panels/FeatureTreePanel.cpp
    src/Panels/PropertyPanel.cpp
    src/Toolbars/SketchToolbar.cpp
    src/Toolbars/TubeToolbar.cpp
)

set(UI_HEADERS
    include/TubeCAD/UI/Panels/FeatureTreePanel.h
    include/TubeCAD/UI/Panels/PropertyPanel.h
    include/TubeCAD/UI/Toolbars/SketchToolbar.h
    include/TubeCAD/UI/Toolbars/TubeToolbar.h
)

add_library(TubeCAD.UI STATIC ${UI_SOURCES} ${UI_HEADERS})

target_include_directories(TubeCAD.UI
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(TubeCAD.UI
    PUBLIC
        TubeCAD.Model
        TubeCAD.Viewer
        Qt6::Core
        Qt6::Widgets
)

set_target_properties(TubeCAD.UI PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    AUTOMOC ON
    AUTORCC ON
)
```

**Step 2: Viết FeatureTreePanel.h**

```cpp
// libs/TubeCAD.UI/include/TubeCAD/UI/Panels/FeatureTreePanel.h
#pragma once

#include <QDockWidget>
#include <QTreeView>
#include <QStandardItemModel>
#include <memory>

namespace TubeCAD::Model {
class PartDocument;
class IFeature;
}

namespace TubeCAD::UI {

/**
 * @brief Feature tree panel showing document structure
 */
class FeatureTreePanel : public QDockWidget {
    Q_OBJECT

public:
    explicit FeatureTreePanel(QWidget* parent = nullptr);
    ~FeatureTreePanel();

    void setDocument(Model::PartDocument* document);
    int selectedFeatureId() const;
    void selectFeature(int featureId);

signals:
    void featureSelected(int featureId);
    void featureDoubleClicked(int featureId);
    void featureContextMenu(int featureId, const QPoint& globalPos);
    void editFeatureRequested(int featureId);
    void deleteFeatureRequested(int featureId);
    void suppressFeatureRequested(int featureId, bool suppress);
    void renameFeatureRequested(int featureId, const QString& newName);

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;

private slots:
    void onSelectionChanged();
    void onItemDoubleClicked(const QModelIndex& index);
    void onDocumentChanged();

private:
    void setupUI();
    void rebuildTree();
    void addFeatureItem(Model::IFeature* feature, QStandardItem* parent);
    QIcon iconForFeature(Model::IFeature* feature) const;
    QString displayNameForFeature(Model::IFeature* feature) const;

    QTreeView* m_treeView;
    QStandardItemModel* m_model;
    Model::PartDocument* m_document = nullptr;

    static constexpr int FeatureIdRole = Qt::UserRole + 1;
    static constexpr int FeatureTypeRole = Qt::UserRole + 2;
};

} // namespace TubeCAD::UI
```

**Step 3: Commit**

```bash
git add libs/TubeCAD.UI/
git commit -m "feat(ui): add FeatureTreePanel

- Tree view of document features
- Context menu for edit/delete/suppress
- Icons for different feature types
- Drag & drop reordering support

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 4.2: Implement PropertyPanel

**Files:**
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Panels/PropertyPanel.h`
- Create: `libs/TubeCAD.UI/src/Panels/PropertyPanel.cpp`

**Key features:**
- Dynamic property editing based on feature type
- Tube parameters (OD, wall, bend radius)
- Constraint editing for sketches

**Step 1: Viết PropertyPanel.h**

```cpp
// libs/TubeCAD.UI/include/TubeCAD/UI/Panels/PropertyPanel.h
#pragma once

#include <QDockWidget>
#include <QFormLayout>
#include <QScrollArea>
#include <memory>
#include <functional>

namespace TubeCAD::Model {
class IFeature;
class TubeFeature;
class Sketch;
}

namespace TubeCAD::UI {

/**
 * @brief Property panel for editing selected feature
 */
class PropertyPanel : public QDockWidget {
    Q_OBJECT

public:
    explicit PropertyPanel(QWidget* parent = nullptr);
    ~PropertyPanel();

    void setFeature(Model::IFeature* feature);
    void clear();

signals:
    void propertyChanged(int featureId, const QString& property, const QVariant& value);

private:
    void setupUI();
    void buildPropertiesForTube(Model::TubeFeature* tube);
    void buildPropertiesForSketch(Model::Sketch* sketch);
    void buildGenericProperties(Model::IFeature* feature);

    void addDoubleProperty(const QString& label, double value,
                           double min, double max, double step,
                           std::function<void(double)> onChange);

    void addStringProperty(const QString& label, const QString& value,
                           std::function<void(const QString&)> onChange);

    void addBoolProperty(const QString& label, bool value,
                         std::function<void(bool)> onChange);

    QScrollArea* m_scrollArea;
    QWidget* m_contentWidget;
    QFormLayout* m_formLayout;
    Model::IFeature* m_feature = nullptr;
};

} // namespace TubeCAD::UI
```

**Step 2: Commit**

```bash
git add libs/TubeCAD.UI/include/TubeCAD/UI/Panels/PropertyPanel.h
git commit -m "feat(ui): add PropertyPanel

- Dynamic property editing
- Tube-specific parameters
- Read-only centerline info display

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 4.3: Implement SketchToolbar

**Files:**
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/SketchToolbar.h`
- Create: `libs/TubeCAD.UI/src/Toolbars/SketchToolbar.cpp`

**Tools:**
- Drawing: Line, Circle, Arc, Rectangle, Point
- Constraints: Horizontal, Vertical, Coincident, Perpendicular, Parallel, Equal, Fixed
- Dimensions: Linear, Radial, Angular

**Step 1: Viết SketchToolbar.h**

```cpp
// libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/SketchToolbar.h
#pragma once

#include <QToolBar>
#include <QActionGroup>

namespace TubeCAD::UI {

/**
 * @brief Toolbar for sketch editing tools
 */
class SketchToolbar : public QToolBar {
    Q_OBJECT

public:
    explicit SketchToolbar(QWidget* parent = nullptr);

    enum class Tool {
        Select,
        Line,
        Circle,
        Arc,
        Rectangle,
        Point,
        Spline
    };

    Tool currentTool() const { return m_currentTool; }

signals:
    void toolSelected(Tool tool);
    void exitSketchRequested();

    // Constraint actions
    void addHorizontalConstraint();
    void addVerticalConstraint();
    void addCoincidentConstraint();
    void addPerpendicularConstraint();
    void addParallelConstraint();
    void addEqualConstraint();
    void addFixedConstraint();

    // Dimension actions
    void addLinearDimension();
    void addRadialDimension();
    void addAngularDimension();

private:
    void setupActions();
    void setupDrawingTools();
    void setupConstraintTools();
    void setupDimensionTools();

    Tool m_currentTool = Tool::Select;
    QActionGroup* m_toolGroup;
};

} // namespace TubeCAD::UI
```

**Step 2: Commit**

```bash
git add libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/SketchToolbar.h
git commit -m "feat(ui): add SketchToolbar

- Drawing tools: Line, Circle, Arc, Rectangle
- Constraint tools: H/V, Coincident, Perpendicular
- Dimension tools: Linear, Radial, Angular

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 4.4: Implement TubeToolbar

**Files:**
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/TubeToolbar.h`
- Create: `libs/TubeCAD.UI/src/Toolbars/TubeToolbar.cpp`

**Tools:**
- New Tube, Edit Tube, Finish, Cancel
- Build All, Trim Intersections
- Parameter widgets (OD, Wall, Bend Radius)
- Export Bend Data

**Step 1: Viết TubeToolbar.h**

```cpp
// libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/TubeToolbar.h
#pragma once

#include <QToolBar>
#include <QSpinBox>
#include <QDoubleSpinBox>

namespace TubeCAD::UI {

/**
 * @brief Toolbar for tube drawing and editing
 */
class TubeToolbar : public QToolBar {
    Q_OBJECT

public:
    explicit TubeToolbar(QWidget* parent = nullptr);

    // === State ===
    void setDrawingMode(bool drawing);
    void setEditingMode(bool editing);

    // === Current Parameters ===
    double outerDiameter() const;
    double wallThickness() const;
    double bendRadius() const;
    bool autoArcEnabled() const;

signals:
    // Tube creation
    void newTubeRequested();
    void editTubeRequested();
    void finishTubeRequested();
    void cancelTubeRequested();

    // Build operations
    void buildAllRequested();
    void buildSelectedRequested();
    void trimIntersectionsRequested();
    void detectNodesRequested();

    // Parameter changes
    void outerDiameterChanged(double od);
    void wallThicknessChanged(double wt);
    void bendRadiusChanged(double br);
    void autoArcChanged(bool enabled);

    // Export
    void exportBendDataRequested();

private:
    void setupActions();
    void setupParameterWidgets();

    QAction* m_newTubeAction;
    QAction* m_editTubeAction;
    QAction* m_finishAction;
    QAction* m_cancelAction;
    QAction* m_buildAllAction;
    QAction* m_trimAction;

    QDoubleSpinBox* m_odSpinBox;
    QDoubleSpinBox* m_wtSpinBox;
    QDoubleSpinBox* m_brSpinBox;
    QAction* m_autoArcAction;
};

} // namespace TubeCAD::UI
```

**Step 2: Commit**

```bash
git add libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/TubeToolbar.h
git commit -m "feat(ui): add TubeToolbar

- New/Edit/Finish/Cancel actions
- Build operations
- Parameter widgets with live update
- Export bend data action

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Task 4.5: Keyboard Shortcuts Specification

```cpp
/**
 * Keyboard Shortcuts for TubeCAD
 *
 * === Global ===
 * Ctrl+N          New Part
 * Ctrl+O          Open
 * Ctrl+S          Save
 * Ctrl+Shift+S    Save As
 * Ctrl+Z          Undo
 * Ctrl+Y          Redo
 * Delete          Delete selected
 * Escape          Cancel current operation / Exit mode
 * F               Fit all
 * Home            Reset view to isometric
 *
 * === Viewer ===
 * Middle Mouse    Rotate
 * Shift+Middle    Pan
 * Scroll          Zoom
 * 1-7             Standard views (Front, Back, Left, Right, Top, Bottom, Iso)
 *
 * === Tube Drawing Mode ===
 * Enter           Finish centerline
 * Escape          Cancel current tube
 * Backspace       Remove last point
 * R               Set bend radius for selected point
 *
 * === Sketch Mode ===
 * L               Line tool
 * C               Circle tool
 * A               Arc tool
 * H               Add horizontal constraint
 * V               Add vertical constraint
 * Enter           Exit sketch mode
 *
 * === Selection ===
 * Ctrl+Click      Add to selection
 * Ctrl+A          Select all features
 */
```

---

## Verification Checklist

After completing Phase 4, verify:

- [ ] `cmake --build build --target TubeCAD.UI` succeeds
- [ ] FeatureTreePanel shows document structure
- [ ] PropertyPanel shows tube parameters
- [ ] SketchToolbar signals work correctly
- [ ] TubeToolbar parameter widgets update

### Test Commands

```bash
# Build UI library
cmake --build build --config Release --target TubeCAD.UI

# Run UI tests
ctest --test-dir build -C Release -R "UI" --output-on-failure
```

---

## Next Phase

After completing Phase 4, proceed to `phase-5-application.md` for:
- Task 5.1: MainWindow integration
- Task 5.2: DocumentManager
- Task 5.3: CommandManager with Undo/Redo
