# Interactive Sketch Drawing Connection - Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Connect existing SketchInteractorStyle and SketchVisualizer with MainWindow to enable interactive sketch drawing

**Architecture:** SketchToolbar signals → MainWindow slots → SketchInteractorStyle.SetTool() + SketchVisualizer updates

**Tech Stack:** VTK 9, Qt 6, C++17

---

## Analysis Summary

**Already Implemented (DO NOT REWRITE):**
- `SketchInteractorStyle.cpp` - Full drawing logic for Line, Circle, Rectangle, Arc
- `SketchVisualizer.cpp` - Entity visualization, preview, selection
- `SketchToolbar` - UI with signals for tool selection

**Gap to Fix:**
- MainWindow tool slots only update status bar
- No SketchInteractorStyle/SketchVisualizer instances in MainWindow
- Sketch mode doesn't activate the interactor style

---

### Task 1: Add SketchInteractorStyle and SketchVisualizer Includes to MainWindow

**Files:**
- Modify: `src/app/MainWindow.cpp:1-65`

**Step 1: Add includes after existing viewer includes**

After line 11 (OriginVisualizer include), add:
```cpp
#include "viewer/SketchInteractorStyle.h"
#include "viewer/SketchVisualizer.h"
```

**Step 2: Verify build compiles**

Run: `cmake --build build --target TubeCAD -- /nologo /v:m 2>&1 | head -50`
Expected: Build succeeds (or existing errors unrelated to new includes)

---

### Task 2: Add SketchInteractorStyle and SketchVisualizer Members to MainWindow

**Files:**
- Modify: `src/app/MainWindow.h`

**Step 1: Add forward declarations after existing viewer forwards**

After line with `class SketchToolbar;` forward declaration, add:
```cpp
class SketchInteractorStyle;
class SketchVisualizer;
```

**Step 2: Add member variables in the TUBECAD_NEW_MODEL section**

After `m_chamferAction` member, add:
```cpp
    // Sketch drawing
    vtkSmartPointer<SketchInteractorStyle> m_sketchInteractorStyle;
    SketchVisualizer* m_sketchVisualizer;
```

**Step 3: Add vtkSmartPointer include if not present**

Check if `<vtkSmartPointer.h>` is already included. If not, add it.

---

### Task 3: Create SketchInteractorStyle and SketchVisualizer in setupDockWidgets

**Files:**
- Modify: `src/app/MainWindow.cpp` - setupDockWidgets function

**Step 1: Find setupDockWidgets function and locate the TUBECAD_NEW_MODEL section**

Search for `#ifdef TUBECAD_NEW_MODEL` inside setupDockWidgets.

**Step 2: After creating m_partDocument, create sketch visualizer and interactor style**

Add after PartDocument creation:
```cpp
    // Create sketch visualization and interaction support
    m_sketchVisualizer = new SketchVisualizer(m_vtkWidget->getRenderer(), this);

    m_sketchInteractorStyle = vtkSmartPointer<SketchInteractorStyle>::New();
    m_sketchInteractorStyle->SetDefaultRenderer(m_vtkWidget->getRenderer());
    m_sketchInteractorStyle->SetVisualizer(m_sketchVisualizer);
```

**Step 3: Connect SketchInteractorStyle signals to MainWindow**

Add after creation:
```cpp
    // Connect sketch interactor signals
    connect(m_sketchInteractorStyle, &SketchInteractorStyle::sketchModified,
            this, [this]() {
                if (m_sketchVisualizer) {
                    m_sketchVisualizer->updateAll();
                }
                updateFeatureVisualization();
            });

    connect(m_sketchInteractorStyle, &SketchInteractorStyle::drawingStarted,
            this, [this]() {
                updateStatusBar("Drawing...");
            });

    connect(m_sketchInteractorStyle, &SketchInteractorStyle::drawingEnded,
            this, [this]() {
                updateStatusBar("Drawing completed");
            });
```

---

### Task 4: Update onNewSketch to Activate Sketch Mode

**Files:**
- Modify: `src/app/MainWindow.cpp` - onNewSketch function

**Step 1: Find onNewSketch function**

Search for `void MainWindow::onNewSketch()`

**Step 2: After creating the sketch, activate sketch mode**

Add at end of function (before closing brace):
```cpp
    // Setup sketch visualization
    m_sketchVisualizer->setSketch(m_currentSketch);
    m_sketchVisualizer->setVisible(true);

    // Switch to sketch interactor style
    m_sketchInteractorStyle->SetSketch(m_currentSketch);
    m_sketchInteractorStyle->SetTool(SketchTool::None);
    m_vtkWidget->setCustomInteractorStyle(m_sketchInteractorStyle);

    // Orient camera to sketch plane (XY for now)
    m_vtkWidget->orientCameraToPlane(0, 0, 1, 0, 0, 0);
```

---

### Task 5: Implement onSketchLineTool to Set Line Tool

**Files:**
- Modify: `src/app/MainWindow.cpp` - onSketchLineTool function

**Step 1: Find onSketchLineTool function (around line 1997)**

**Step 2: Replace function body**

Replace:
```cpp
void MainWindow::onSketchLineTool()
{
    updateStatusBar("Line tool active - click to place points");
}
```

With:
```cpp
void MainWindow::onSketchLineTool()
{
    if (!m_sketchInteractorStyle || !m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    m_sketchInteractorStyle->SetTool(SketchTool::Line);
    updateStatusBar("Line tool: Click to start, click again to place endpoints. Right-click to finish.");
}
```

---

### Task 6: Implement onSketchCircleTool to Set Circle Tool

**Files:**
- Modify: `src/app/MainWindow.cpp` - onSketchCircleTool function

**Step 1: Find onSketchCircleTool function**

**Step 2: Replace function body**

Replace:
```cpp
void MainWindow::onSketchCircleTool()
{
    updateStatusBar("Circle tool active - click center then edge");
}
```

With:
```cpp
void MainWindow::onSketchCircleTool()
{
    if (!m_sketchInteractorStyle || !m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    m_sketchInteractorStyle->SetTool(SketchTool::Circle);
    updateStatusBar("Circle tool: Click center, then click to set radius.");
}
```

---

### Task 7: Implement onSketchRectangleTool to Set Rectangle Tool

**Files:**
- Modify: `src/app/MainWindow.cpp` - onSketchRectangleTool function

**Step 1: Find onSketchRectangleTool function**

**Step 2: Replace function body**

Replace:
```cpp
void MainWindow::onSketchRectangleTool()
{
    updateStatusBar("Rectangle tool active - click two corners");
}
```

With:
```cpp
void MainWindow::onSketchRectangleTool()
{
    if (!m_sketchInteractorStyle || !m_currentSketch) {
        updateStatusBar("Error: No active sketch");
        return;
    }

    m_sketchInteractorStyle->SetTool(SketchTool::Rectangle);
    updateStatusBar("Rectangle tool: Click first corner, then opposite corner.");
}
```

---

### Task 8: Update onCloseSketch to Restore Default Interactor

**Files:**
- Modify: `src/app/MainWindow.cpp` - onCloseSketch function

**Step 1: Find onCloseSketch function**

**Step 2: Add before setting m_currentSketch = nullptr**

Add:
```cpp
    // Cancel any active drawing operation
    if (m_sketchInteractorStyle) {
        m_sketchInteractorStyle->CancelOperation();
        m_sketchInteractorStyle->SetSketch(nullptr);
    }

    // Hide sketch visualization
    if (m_sketchVisualizer) {
        m_sketchVisualizer->setVisible(false);
        m_sketchVisualizer->setSketch(nullptr);
    }

    // Restore default interactor style
    m_vtkWidget->restoreDefaultInteractorStyle();
```

---

### Task 9: Initialize Members in Constructor

**Files:**
- Modify: `src/app/MainWindow.cpp` - Constructor initializer list

**Step 1: Find constructor initializer list (around line 106-118)**

**Step 2: Add initializers after m_chamferAction**

Add:
```cpp
    , m_sketchInteractorStyle(nullptr)
    , m_sketchVisualizer(nullptr)
```

---

### Task 10: Build and Test Interactive Sketch Drawing

**Step 1: Build with TUBECAD_NEW_MODEL flag**

Run: `cmake --build build --target TubeCAD -- /nologo /v:m`
Expected: Build succeeds

**Step 2: Run manual test**

Launch app:
1. Click Features → New Sketch
2. Toolbar should appear with Line, Circle, Rectangle tools
3. Click Line tool
4. Click in viewer to place line points
5. Right-click to finish line
6. Click Rectangle tool
7. Click two corners - rectangle should appear
8. Click Circle tool
9. Click center, then radius - circle should appear
10. Click Features → Close Sketch

**Step 3: Commit changes**

```bash
git add src/app/MainWindow.h src/app/MainWindow.cpp
git commit -m "feat: connect SketchInteractorStyle to enable interactive sketch drawing

- Add SketchInteractorStyle and SketchVisualizer members to MainWindow
- Create instances in setupDockWidgets
- Implement tool slots to call SetTool()
- Activate sketch interactor when entering sketch mode
- Restore default interactor when closing sketch

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

## Summary

This plan connects existing implementations:
- **SketchInteractorStyle** has full drawing logic for Line, Circle, Rectangle, Arc
- **SketchVisualizer** has entity visualization and preview
- **MainWindow** just needs to create instances and wire signals/slots

No new drawing logic needed - just connection code.
