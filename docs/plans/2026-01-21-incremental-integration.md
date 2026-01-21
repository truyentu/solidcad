# Incremental Integration - Module Mới vào Legacy MainWindow

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Tích hợp TubeCAD.Model (PartDocument, Sketches, Features) vào legacy MainWindow thông qua feature flags, cho phép workflow Sketch → Extrude hoạt động song song với workflow tube drawing hiện tại.

**Architecture:** Giữ nguyên legacy MainWindow, thêm PartDocument instance. Khi `TUBECAD_USE_NEW_MODEL=ON`, MainWindow sẽ tạo PartDocument và kết nối với FeatureTreeWidget/FeaturePropertyPanel hiện có. VTKViewerWidget sẽ render shape từ PartDocument thông qua FeatureRenderer mới.

**Tech Stack:** Qt 6, VTK 9, OpenCASCADE 7.9, TubeCAD.Model, TubeCAD.Geometry, TubeCAD.Solver, TubeCAD.Parametric

---

## Phase 1: Enable PartDocument trong MainWindow

### Task 1: Thêm PartDocument member vào MainWindow

**Files:**
- Modify: `src/app/MainWindow.h:16-25` (forward declarations)
- Modify: `src/app/MainWindow.h:150-155` (member variables)
- Modify: `src/app/MainWindow.cpp:49-100` (constructor)

**Step 1: Thêm forward declaration trong MainWindow.h**

Mở file `src/app/MainWindow.h`, tìm phần forward declarations (dòng 16-25) và thêm:

```cpp
// Forward declarations
// ... existing declarations ...

// NEW: TubeCAD Model
namespace TubeCAD::Model {
    class PartDocument;
}
```

**Step 2: Thêm member variable**

Tìm phần member variables (sau dòng 150), thêm:

```cpp
    // NEW: Parametric Model (feature flags)
#ifdef TUBECAD_NEW_MODEL
    TubeCAD::Model::PartDocument* m_partDocument;
#endif
```

**Step 3: Thêm include và initialization trong MainWindow.cpp**

Mở `src/app/MainWindow.cpp`, thêm include sau các includes hiện tại:

```cpp
#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#endif
```

**Step 4: Initialize PartDocument trong constructor**

Trong constructor `MainWindow::MainWindow()`, sau dòng `m_sketchToolbar(nullptr)`, thêm:

```cpp
#ifdef TUBECAD_NEW_MODEL
    , m_partDocument(nullptr)
#endif
```

Trong `setupUI()`, sau dòng `m_rollCageProject = new RollCageProject(...);` thêm:

```cpp
#ifdef TUBECAD_NEW_MODEL
    // Create new parametric document
    m_partDocument = new TubeCAD::Model::PartDocument(this);
    m_partDocument->setName("Untitled");
#endif
```

**Step 5: Build và verify**

Run:
```bash
cd build && cmake .. -DTUBECAD_BUILD_NEW_LIBS=ON -DTUBECAD_USE_NEW_MODEL=ON && cmake --build . --config Release --target TubeCAD
```

Expected: Build thành công, app chạy bình thường

**Step 6: Commit**

```bash
git add src/app/MainWindow.h src/app/MainWindow.cpp
git commit -m "feat: add PartDocument to MainWindow (feature flag)"
```

---

### Task 2: Thêm FeatureTreeWidget dock

**Files:**
- Modify: `src/app/MainWindow.h:147-150` (dock widgets)
- Modify: `src/app/MainWindow.cpp` (setupDockWidgets)

**Step 1: Thêm member cho feature tree dock**

Trong `MainWindow.h`, phần dock widgets, thêm:

```cpp
    // Dock widgets
    QDockWidget* m_propertiesDock;
    QDockWidget* m_sceneTreeDock;
    QDockWidget* m_tubePanelDock;
    RollCageDock* m_rollCageDock;
#ifdef TUBECAD_NEW_MODEL
    QDockWidget* m_featureTreeDock;
    FeatureTreeWidget* m_featureTreeWidget;
#endif
```

Thêm forward declaration:
```cpp
class FeatureTreeWidget;
```

**Step 2: Thêm include trong MainWindow.cpp**

```cpp
#ifdef TUBECAD_NEW_MODEL
#include "ui/FeatureTreeWidget.h"
#endif
```

**Step 3: Tạo feature tree dock trong setupDockWidgets()**

Tìm function `setupDockWidgets()` trong MainWindow.cpp, thêm sau các dock hiện tại:

```cpp
#ifdef TUBECAD_NEW_MODEL
    // Feature Tree dock
    m_featureTreeDock = new QDockWidget(tr("Feature Tree"), this);
    m_featureTreeWidget = new FeatureTreeWidget(m_featureTreeDock);
    m_featureTreeDock->setWidget(m_featureTreeWidget);
    addDockWidget(Qt::LeftDockWidgetArea, m_featureTreeDock);
#endif
```

**Step 4: Initialize members trong constructor**

Trong constructor initialization list, thêm:

```cpp
#ifdef TUBECAD_NEW_MODEL
    , m_featureTreeDock(nullptr)
    , m_featureTreeWidget(nullptr)
#endif
```

**Step 5: Build và verify**

Run:
```bash
cd build && cmake --build . --config Release --target TubeCAD
```

Expected: Build thành công, app có thêm "Feature Tree" dock bên trái

**Step 6: Commit**

```bash
git add src/app/MainWindow.h src/app/MainWindow.cpp
git commit -m "feat: add FeatureTreeWidget dock to MainWindow"
```

---

### Task 3: Thêm FeaturePropertyPanel dock

**Files:**
- Modify: `src/app/MainWindow.h` (member variables)
- Modify: `src/app/MainWindow.cpp` (setupDockWidgets)

**Step 1: Thêm member**

Trong `MainWindow.h`:

```cpp
#ifdef TUBECAD_NEW_MODEL
    QDockWidget* m_featureTreeDock;
    FeatureTreeWidget* m_featureTreeWidget;
    QDockWidget* m_featurePropertyDock;
    FeaturePropertyPanel* m_featurePropertyPanel;
#endif
```

Thêm forward declaration:
```cpp
class FeaturePropertyPanel;
```

**Step 2: Thêm include**

Trong `MainWindow.cpp`:

```cpp
#ifdef TUBECAD_NEW_MODEL
#include "ui/FeatureTreeWidget.h"
#include "ui/FeaturePropertyPanel.h"
#endif
```

**Step 3: Tạo property panel dock**

Trong `setupDockWidgets()`:

```cpp
#ifdef TUBECAD_NEW_MODEL
    // Feature Tree dock
    m_featureTreeDock = new QDockWidget(tr("Feature Tree"), this);
    m_featureTreeWidget = new FeatureTreeWidget(m_featureTreeDock);
    m_featureTreeDock->setWidget(m_featureTreeWidget);
    addDockWidget(Qt::LeftDockWidgetArea, m_featureTreeDock);

    // Feature Property dock
    m_featurePropertyDock = new QDockWidget(tr("Properties"), this);
    m_featurePropertyPanel = new FeaturePropertyPanel(m_featurePropertyDock);
    m_featurePropertyDock->setWidget(m_featurePropertyPanel);
    addDockWidget(Qt::RightDockWidgetArea, m_featurePropertyDock);
#endif
```

**Step 4: Initialize members**

```cpp
#ifdef TUBECAD_NEW_MODEL
    , m_featureTreeDock(nullptr)
    , m_featureTreeWidget(nullptr)
    , m_featurePropertyDock(nullptr)
    , m_featurePropertyPanel(nullptr)
#endif
```

**Step 5: Build và verify**

Run:
```bash
cd build && cmake --build . --config Release --target TubeCAD
```

Expected: App có thêm "Properties" dock bên phải

**Step 6: Commit**

```bash
git add src/app/MainWindow.h src/app/MainWindow.cpp
git commit -m "feat: add FeaturePropertyPanel dock to MainWindow"
```

---

### Task 4: Kết nối FeatureTreeWidget với PartDocument

**Files:**
- Modify: `src/app/MainWindow.cpp` (createConnections)

**Step 1: Thêm connections trong createConnections()**

Tìm function `createConnections()`, thêm:

```cpp
#ifdef TUBECAD_NEW_MODEL
    // Connect PartDocument signals to FeatureTree
    connect(m_partDocument, &TubeCAD::Model::PartDocument::featureAdded,
            this, [this](int featureId) {
        if (auto* feature = m_partDocument->feature(featureId)) {
            m_featureTreeWidget->addFeature(feature);
        }
    });

    connect(m_partDocument, &TubeCAD::Model::PartDocument::featureRemoved,
            this, [this](int featureId) {
        m_featureTreeWidget->removeFeature(featureId);
    });

    connect(m_partDocument, &TubeCAD::Model::PartDocument::featureModified,
            this, [this](int featureId) {
        m_featureTreeWidget->updateFeature(featureId);
    });

    // Connect FeatureTree selection to PropertyPanel
    connect(m_featureTreeWidget, &FeatureTreeWidget::featureSelected,
            m_featurePropertyPanel, &FeaturePropertyPanel::setFeature);

    // Connect PropertyPanel changes to document
    connect(m_featurePropertyPanel, &FeaturePropertyPanel::featureModified,
            this, [this](int featureId) {
        m_partDocument->recompute();
        m_featureTreeWidget->updateFeature(featureId);
    });
#endif
```

**Step 2: Build và verify**

Run:
```bash
cd build && cmake --build . --config Release --target TubeCAD
```

Expected: Build thành công

**Step 3: Commit**

```bash
git add src/app/MainWindow.cpp
git commit -m "feat: connect FeatureTree and PropertyPanel to PartDocument"
```

---

## Phase 2: Thêm Feature Menu và Actions

### Task 5: Thêm Feature menu vào menu bar

**Files:**
- Modify: `src/app/MainWindow.h` (actions)
- Modify: `src/app/MainWindow.cpp` (setupMenuBar)

**Step 1: Thêm action members**

Trong `MainWindow.h`, sau undo/redo actions:

```cpp
#ifdef TUBECAD_NEW_MODEL
    // Feature actions
    QAction* m_newSketchAction;
    QAction* m_extrudeAction;
    QAction* m_cutExtrudeAction;
    QAction* m_revolveAction;
    QAction* m_filletAction;
    QAction* m_chamferAction;
#endif
```

**Step 2: Tạo Feature menu trong setupMenuBar()**

Trong `setupMenuBar()`, sau các menu hiện tại:

```cpp
#ifdef TUBECAD_NEW_MODEL
    // === Feature Menu ===
    QMenu* featureMenu = menuBar()->addMenu(tr("&Features"));

    m_newSketchAction = featureMenu->addAction(tr("New Sketch..."));
    m_newSketchAction->setShortcut(QKeySequence("Ctrl+Shift+S"));
    connect(m_newSketchAction, &QAction::triggered, this, &MainWindow::onNewSketch);

    featureMenu->addSeparator();

    m_extrudeAction = featureMenu->addAction(tr("Extrude..."));
    m_extrudeAction->setEnabled(false);
    connect(m_extrudeAction, &QAction::triggered, this, &MainWindow::onExtrude);

    m_cutExtrudeAction = featureMenu->addAction(tr("Cut Extrude..."));
    m_cutExtrudeAction->setEnabled(false);
    connect(m_cutExtrudeAction, &QAction::triggered, this, &MainWindow::onCutExtrude);

    m_revolveAction = featureMenu->addAction(tr("Revolve..."));
    m_revolveAction->setEnabled(false);
    connect(m_revolveAction, &QAction::triggered, this, &MainWindow::onRevolve);

    featureMenu->addSeparator();

    m_filletAction = featureMenu->addAction(tr("Fillet..."));
    m_filletAction->setEnabled(false);
    connect(m_filletAction, &QAction::triggered, this, &MainWindow::onFillet);

    m_chamferAction = featureMenu->addAction(tr("Chamfer..."));
    m_chamferAction->setEnabled(false);
    connect(m_chamferAction, &QAction::triggered, this, &MainWindow::onChamfer);
#endif
```

**Step 3: Initialize action members**

Trong constructor:

```cpp
#ifdef TUBECAD_NEW_MODEL
    , m_newSketchAction(nullptr)
    , m_extrudeAction(nullptr)
    , m_cutExtrudeAction(nullptr)
    , m_revolveAction(nullptr)
    , m_filletAction(nullptr)
    , m_chamferAction(nullptr)
#endif
```

**Step 4: Thêm slot declarations trong header**

```cpp
#ifdef TUBECAD_NEW_MODEL
    void onNewSketch();
    void onExtrude();
    void onCutExtrude();
    void onRevolve();
    void onFillet();
    void onChamfer();
#endif
```

**Step 5: Implement stub slots**

```cpp
#ifdef TUBECAD_NEW_MODEL
void MainWindow::onNewSketch()
{
    // TODO: Implement in Task 6
    updateStatusBar("New Sketch clicked");
}

void MainWindow::onExtrude()
{
    updateStatusBar("Extrude clicked");
}

void MainWindow::onCutExtrude()
{
    updateStatusBar("Cut Extrude clicked");
}

void MainWindow::onRevolve()
{
    updateStatusBar("Revolve clicked");
}

void MainWindow::onFillet()
{
    updateStatusBar("Fillet clicked");
}

void MainWindow::onChamfer()
{
    updateStatusBar("Chamfer clicked");
}
#endif
```

**Step 6: Build và verify**

Run:
```bash
cd build && cmake --build . --config Release --target TubeCAD
```

Expected: App có menu "Features" với các actions

**Step 7: Commit**

```bash
git add src/app/MainWindow.h src/app/MainWindow.cpp
git commit -m "feat: add Features menu with actions"
```

---

## Phase 3: Implement Sketch Mode

### Task 6: Implement New Sketch action

**Files:**
- Modify: `src/app/MainWindow.cpp` (onNewSketch)

**Step 1: Implement onNewSketch() để tạo sketch mới**

Thay thế stub `onNewSketch()`:

```cpp
#ifdef TUBECAD_NEW_MODEL
void MainWindow::onNewSketch()
{
    // Create sketch on XY plane (default)
    TubeCAD::Geometry::Plane xyPlane(
        TubeCAD::Geometry::Point3(0, 0, 0),
        TubeCAD::Geometry::Vector3(0, 0, 1)
    );

    TubeCAD::Model::Sketch* sketch = m_partDocument->addSketch(xyPlane);
    if (!sketch) {
        QMessageBox::warning(this, tr("Error"), tr("Failed to create sketch"));
        return;
    }

    // Add to feature tree
    m_featureTreeWidget->addSketch(sketch);

    // Enter sketch mode
    enterSketchMode();

    // Show sketch toolbar
    if (m_sketchToolbar) {
        m_sketchToolbar->setVisible(true);
    }

    updateStatusBar(QString("Editing %1").arg(sketch->name()));
}
#endif
```

**Step 2: Thêm include cho Geometry**

```cpp
#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point.h>
#include <TubeCAD/Geometry/Math/Vector.h>
#endif
```

**Step 3: Build và verify**

Run:
```bash
cd build && cmake --build . --config Release --target TubeCAD
```

Expected: Click "New Sketch" tạo sketch và hiện sketch toolbar

**Step 4: Commit**

```bash
git add src/app/MainWindow.cpp
git commit -m "feat: implement New Sketch action"
```

---

### Task 7: Kết nối SketchToolbar với Sketch

**Files:**
- Modify: `src/app/MainWindow.cpp` (createConnections)

**Step 1: Store current sketch reference**

Thêm member trong `MainWindow.h`:

```cpp
#ifdef TUBECAD_NEW_MODEL
    TubeCAD::Model::PartDocument* m_partDocument;
    TubeCAD::Model::Sketch* m_currentSketch;
#endif
```

**Step 2: Connect sketch toolbar signals**

Trong `createConnections()`:

```cpp
#ifdef TUBECAD_NEW_MODEL
    // Connect sketch toolbar to sketch operations
    if (m_sketchToolbar) {
        connect(m_sketchToolbar, &SketchToolbar::closeSketch,
                this, &MainWindow::onCloseSketch);
        connect(m_sketchToolbar, &SketchToolbar::cancelSketch,
                this, &MainWindow::onCancelSketch);

        connect(m_sketchToolbar, &SketchToolbar::lineToolActivated,
                this, &MainWindow::onSketchLineTool);
        connect(m_sketchToolbar, &SketchToolbar::circleToolActivated,
                this, &MainWindow::onSketchCircleTool);
        connect(m_sketchToolbar, &SketchToolbar::rectangleToolActivated,
                this, &MainWindow::onSketchRectangleTool);
    }
#endif
```

**Step 3: Implement slots**

```cpp
#ifdef TUBECAD_NEW_MODEL
void MainWindow::onCloseSketch()
{
    if (m_currentSketch) {
        m_currentSketch->solve();
        m_currentSketch = nullptr;
    }

    enterNormalMode();
    m_sketchToolbar->setVisible(false);

    // Enable feature actions if sketch is closed
    bool hasClosedSketch = false;
    for (auto* sketch : m_partDocument->sketches()) {
        if (sketch->isClosed()) {
            hasClosedSketch = true;
            break;
        }
    }
    m_extrudeAction->setEnabled(hasClosedSketch);
    m_revolveAction->setEnabled(hasClosedSketch);

    updateStatusBar("Sketch closed");
}

void MainWindow::onCancelSketch()
{
    m_currentSketch = nullptr;
    enterNormalMode();
    m_sketchToolbar->setVisible(false);
    updateStatusBar("Sketch cancelled");
}

void MainWindow::onSketchLineTool()
{
    updateStatusBar("Line tool active - click to place points");
    // TODO: Integrate with VTKViewerWidget sketch mode
}

void MainWindow::onSketchCircleTool()
{
    updateStatusBar("Circle tool active - click center then edge");
}

void MainWindow::onSketchRectangleTool()
{
    updateStatusBar("Rectangle tool active - click two corners");
}
#endif
```

**Step 4: Add slot declarations**

```cpp
#ifdef TUBECAD_NEW_MODEL
    void onCloseSketch();
    void onCancelSketch();
    void onSketchLineTool();
    void onSketchCircleTool();
    void onSketchRectangleTool();
#endif
```

**Step 5: Initialize m_currentSketch**

```cpp
#ifdef TUBECAD_NEW_MODEL
    , m_partDocument(nullptr)
    , m_currentSketch(nullptr)
#endif
```

**Step 6: Build và verify**

Run:
```bash
cd build && cmake --build . --config Release --target TubeCAD
```

Expected: Click tools trên sketch toolbar cập nhật status bar

**Step 7: Commit**

```bash
git add src/app/MainWindow.h src/app/MainWindow.cpp
git commit -m "feat: connect SketchToolbar to sketch operations"
```

---

## Phase 4: Implement Feature Creation

### Task 8: Implement Extrude action

**Files:**
- Modify: `src/app/MainWindow.cpp` (onExtrude)

**Step 1: Thêm includes cho feature classes**

```cpp
#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point.h>
#include <TubeCAD/Geometry/Math/Vector.h>
#endif
```

**Step 2: Implement onExtrude()**

```cpp
#ifdef TUBECAD_NEW_MODEL
void MainWindow::onExtrude()
{
    // Get first closed sketch
    TubeCAD::Model::Sketch* sketch = nullptr;
    for (auto* s : m_partDocument->sketches()) {
        if (s->isClosed()) {
            sketch = s;
            break;
        }
    }

    if (!sketch) {
        QMessageBox::warning(this, tr("Error"),
            tr("No closed sketch available for extrusion"));
        return;
    }

    // Ask for depth
    bool ok;
    double depth = QInputDialog::getDouble(this, tr("Extrude"),
        tr("Extrusion depth (mm):"), 50.0, 0.1, 10000.0, 2, &ok);

    if (!ok) return;

    // Create extrude feature
    auto extrude = std::make_unique<TubeCAD::Model::ExtrudeFeature>(
        m_partDocument->featureCount() + 1);
    extrude->setSketch(sketch);
    extrude->setDepth(depth);

    // Add to document (this triggers recompute)
    m_partDocument->addFeature(std::move(extrude));
    m_partDocument->recompute();

    // Update visualization
    updateFeatureVisualization();

    updateStatusBar(QString("Created Extrude with depth %1mm").arg(depth));
}
#endif
```

**Step 3: Add updateFeatureVisualization() method**

Trong header:
```cpp
#ifdef TUBECAD_NEW_MODEL
    void updateFeatureVisualization();
#endif
```

Trong cpp:
```cpp
#ifdef TUBECAD_NEW_MODEL
void MainWindow::updateFeatureVisualization()
{
    // Get combined shape from document
    const TopoDS_Shape& shape = m_partDocument->shape();

    if (shape.IsNull()) {
        return;
    }

    // Convert to VTK and display
    // TODO: Implement shape-to-VTK conversion in VTKViewerWidget
    m_vtkWidget->setPartDocumentShape(shape);
}
#endif
```

**Step 4: Thêm include cho QInputDialog**

```cpp
#include <QInputDialog>
```

**Step 5: Build và verify**

Run:
```bash
cd build && cmake --build . --config Release --target TubeCAD
```

Expected: Build thành công (visualization chưa hoạt động)

**Step 6: Commit**

```bash
git add src/app/MainWindow.h src/app/MainWindow.cpp
git commit -m "feat: implement Extrude feature action"
```

---

### Task 9: Thêm Shape visualization vào VTKViewerWidget

**Files:**
- Modify: `src/viewer/VTKViewerWidget.h`
- Modify: `src/viewer/VTKViewerWidget.cpp`

**Step 1: Thêm method declaration trong header**

Trong `VTKViewerWidget.h`:

```cpp
#ifdef TUBECAD_NEW_MODEL
#include <TopoDS_Shape.hxx>
#endif

// ... trong class ...

#ifdef TUBECAD_NEW_MODEL
    void setPartDocumentShape(const TopoDS_Shape& shape);
private:
    vtkSmartPointer<vtkActor> m_featureShapeActor;
#endif
```

**Step 2: Implement setPartDocumentShape**

Trong `VTKViewerWidget.cpp`:

```cpp
#ifdef TUBECAD_NEW_MODEL
#include <IVtkOCC_Shape.hxx>
#include <IVtkTools_ShapeDataSource.hxx>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#endif

// ...

#ifdef TUBECAD_NEW_MODEL
void VTKViewerWidget::setPartDocumentShape(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) {
        if (m_featureShapeActor) {
            m_renderer->RemoveActor(m_featureShapeActor);
            m_featureShapeActor = nullptr;
        }
        return;
    }

    // Create IVtk shape wrapper
    IVtkOCC_Shape::Handle occShape = new IVtkOCC_Shape(shape);

    // Create data source
    vtkSmartPointer<IVtkTools_ShapeDataSource> dataSource =
        vtkSmartPointer<IVtkTools_ShapeDataSource>::New();
    dataSource->SetShape(occShape);

    // Create mapper
    vtkSmartPointer<vtkPolyDataMapper> mapper =
        vtkSmartPointer<vtkPolyDataMapper>::New();
    mapper->SetInputConnection(dataSource->GetOutputPort());

    // Create or update actor
    if (!m_featureShapeActor) {
        m_featureShapeActor = vtkSmartPointer<vtkActor>::New();
        m_renderer->AddActor(m_featureShapeActor);
    }

    m_featureShapeActor->SetMapper(mapper);
    m_featureShapeActor->GetProperty()->SetColor(0.7, 0.7, 0.8); // Light blue-gray

    m_renderWindow->Render();
}
#endif
```

**Step 3: Initialize trong constructor**

```cpp
#ifdef TUBECAD_NEW_MODEL
    , m_featureShapeActor(nullptr)
#endif
```

**Step 4: Build và verify**

Run:
```bash
cd build && cmake --build . --config Release --target TubeCAD
```

Expected: Build thành công (cần kiểm tra VTK-OCCT integration)

**Step 5: Commit**

```bash
git add src/viewer/VTKViewerWidget.h src/viewer/VTKViewerWidget.cpp
git commit -m "feat: add OCCT shape visualization to VTKViewerWidget"
```

---

## Phase 5: Integration Test

### Task 10: Tạo integration test cho workflow mới

**Files:**
- Create: `tests/Integration/test_mainwindow_integration.cpp`
- Modify: `tests/CMakeLists.txt`

**Step 1: Tạo test file**

Tạo file `tests/Integration/test_mainwindow_integration.cpp`:

```cpp
/**
 * @file test_mainwindow_integration.cpp
 * @brief Integration tests for MainWindow + PartDocument
 */

#include <QApplication>
#include <iostream>
#include <cassert>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point.h>
#include <TubeCAD/Geometry/Math/Vector.h>
#endif

int testCount = 0;
int passCount = 0;

#define TEST(name) \
    std::cout << "TEST: " << name << "... "; \
    testCount++;

#define PASS() \
    std::cout << "PASS" << std::endl; \
    passCount++;

#define FAIL(msg) \
    std::cout << "FAIL: " << msg << std::endl;

#ifdef TUBECAD_NEW_MODEL
void testCreatePartDocument()
{
    TEST("Create PartDocument");

    TubeCAD::Model::PartDocument doc;
    assert(doc.featureCount() == 0);
    assert(doc.name() == "Untitled");

    PASS();
}

void testAddSketchToDocument()
{
    TEST("Add Sketch to Document");

    TubeCAD::Model::PartDocument doc;

    TubeCAD::Geometry::Plane xyPlane(
        TubeCAD::Geometry::Point3(0, 0, 0),
        TubeCAD::Geometry::Vector3(0, 0, 1)
    );

    TubeCAD::Model::Sketch* sketch = doc.addSketch(xyPlane);
    assert(sketch != nullptr);
    assert(doc.sketches().size() == 1);

    PASS();
}

void testFullWorkflow()
{
    TEST("Full Workflow: Sketch -> Extrude");

    // Create document
    TubeCAD::Model::PartDocument doc;

    // Create sketch
    TubeCAD::Geometry::Plane xyPlane(
        TubeCAD::Geometry::Point3(0, 0, 0),
        TubeCAD::Geometry::Vector3(0, 0, 1)
    );
    TubeCAD::Model::Sketch* sketch = doc.addSketch(xyPlane);

    // Draw rectangle
    auto* p1 = sketch->addPoint(0, 0);
    auto* p2 = sketch->addPoint(100, 0);
    auto* p3 = sketch->addPoint(100, 50);
    auto* p4 = sketch->addPoint(0, 50);
    sketch->addLine(p1, p2);
    sketch->addLine(p2, p3);
    sketch->addLine(p3, p4);
    sketch->addLine(p4, p1);

    assert(sketch->isClosed());

    // Create extrude
    auto extrude = std::make_unique<TubeCAD::Model::ExtrudeFeature>(1);
    extrude->setSketch(sketch);
    extrude->setDepth(30.0);

    doc.addFeature(std::move(extrude));
    doc.recompute();

    // Verify result
    assert(doc.featureCount() == 1);
    assert(!doc.shape().IsNull());

    PASS();
}
#endif

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);

#ifdef TUBECAD_NEW_MODEL
    std::cout << "=== MainWindow Integration Tests ===" << std::endl;

    testCreatePartDocument();
    testAddSketchToDocument();
    testFullWorkflow();

    std::cout << "=== Results: " << passCount << "/" << testCount << " passed ===" << std::endl;

    return (passCount == testCount) ? 0 : 1;
#else
    std::cout << "TUBECAD_NEW_MODEL not enabled - skipping tests" << std::endl;
    return 0;
#endif
}
```

**Step 2: Update tests/CMakeLists.txt**

```cmake
# MainWindow integration test
add_executable(test_mainwindow_integration
    Integration/test_mainwindow_integration.cpp
)

target_link_libraries(test_mainwindow_integration
    PRIVATE
        TubeCAD.Model
        TubeCAD.Solver
        TubeCAD.Geometry
        TubeCAD.Parametric
        Qt6::Core
        Qt6::Widgets
        TKernel
        TKMath
        TKBRep
        TKTopAlgo
        TKPrim
        TKGeomBase
        TKGeomAlgo
        TKFillet
        TKBO
)

target_compile_definitions(test_mainwindow_integration
    PRIVATE
        TUBECAD_NEW_MODEL=1
)

set_target_properties(test_mainwindow_integration PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

add_test(NAME MainWindowIntegrationTest COMMAND test_mainwindow_integration)
```

**Step 3: Build và run test**

Run:
```bash
cd build && cmake --build . --config Release --target test_mainwindow_integration
./bin/test_mainwindow_integration
```

Expected:
```
=== MainWindow Integration Tests ===
TEST: Create PartDocument... PASS
TEST: Add Sketch to Document... PASS
TEST: Full Workflow: Sketch -> Extrude... PASS
=== Results: 3/3 passed ===
```

**Step 4: Commit**

```bash
git add tests/Integration/test_mainwindow_integration.cpp tests/CMakeLists.txt
git commit -m "test: add MainWindow integration tests"
```

---

## Summary

### Các Phase đã hoàn thành:
1. **Phase 1**: Enable PartDocument trong MainWindow (Tasks 1-4)
2. **Phase 2**: Thêm Feature Menu và Actions (Task 5)
3. **Phase 3**: Implement Sketch Mode (Tasks 6-7)
4. **Phase 4**: Implement Feature Creation (Tasks 8-9)
5. **Phase 5**: Integration Test (Task 10)

### Sau khi hoàn thành:
- MainWindow có PartDocument để quản lý features
- FeatureTreeWidget hiển thị sketches và features
- FeaturePropertyPanel cho phép edit properties
- Workflow: New Sketch → Draw → Close → Extrude hoạt động
- Feature shapes hiển thị trong VTK viewer
- Tests verify toàn bộ workflow

### Các bước tiếp theo (Future Tasks):
- Implement CutExtrude, Revolve, Fillet, Chamfer actions
- Add sketch drawing interaction với VTK viewer
- Implement constraint application từ SketchToolbar
- Save/Load PartDocument cùng project
