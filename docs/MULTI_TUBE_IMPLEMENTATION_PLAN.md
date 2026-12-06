# Multi-Tube Implementation Plan (Updated with Research)

## Implementation Status (Updated 2026-01-15)

| Phase | Description | Status |
|-------|-------------|--------|
| Phase 0.1 | Safe OCCT memory management (nullifyShapes, safe destructors) | ✅ DONE |
| Phase 1.1-1.2 | TubeState enum & TubeMember struct updates | ✅ DONE |
| Phase 1.3 | AppMode for application modes (Select/DrawTube/EditTube) | ✅ DONE |
| Phase 2 | Undo/Redo with QUndoStack | ✅ DONE |
| Phase 3 | CenterlineVisualizerPool | ✅ DONE |
| Phase 4 | Boolean optimization with SetRunParallel | ✅ DONE |
| Phase 5 | VTK batch updates (SetAbortRender) | ✅ DONE |
| Phase 6 | Re-edit support | ✅ DONE |
| Phase 7 | Tube Notch/Coping system | ✅ DONE |

### All Phases Complete!

#### Phase 2 Implementation Details:
- Created multi-tube commands in TubeCommands.h/cpp:
  - AddTubeMemberCommand, RemoveTubeMemberCommand
  - MoveCenterlinePointCommand (with command merging for drag)
  - AddCenterlinePointCommand, RemoveCenterlinePointCommand
- Integrated QUndoStack in RollCageDock
- onAddTube/onRemoveTube now use undo commands

#### Phase 3 Implementation Details:
- Created CenterlineVisualizerPool.h/cpp
- Manages multiple CenterlineVisualizers per-tube
- CenterlineStyle enum: ACTIVE, FINISHED, SELECTED, DIMMED, HIDDEN
- Auto-styling based on TubeState
- Active tube highlighting with dimmed background tubes

#### Phase 6 Implementation Details:
- TubeCenterline::restoreFromBuilderSegments() method
- Reconstructs centerline points from saved CenterlineSegment vector
- enterEditMode() uses restoreFromBuilderSegments to reload tube for editing

#### Phase 7 Implementation Details:
- Weld gap setting (m_weldGap) with UI control
- Header/Branch determination: larger OD = header, equal OD uses creationOrder
- BRepOffsetAPI_MakeOffsetShape for weld gap offset
- Signals: tubeTrimmed, allTubesTrimmed

---

## Executive Summary

Kế hoạch triển khai multi-tube workflow cho Roll Cage Designer, được tối ưu dựa trên research về FreeCAD, Qt patterns, VTK best practices, và OpenCASCADE optimization.

**Key Research Findings Applied:**
1. **QStateMachine** cho mode management thay vì manual state tracking
2. **QUndoStack** với Command Pattern cho undo/redo
3. **NCollection_Vector** thay vì std::vector cho OCCT objects (tránh CRT crash)
4. **BRepAlgoAPI_BuilderAlgo** với SetRunParallel cho Boolean operations
5. **Individual vtkActors** với visibility toggle thay vì add/remove

---

## Architecture Overview

```
┌─────────────────────────────────────────────────────────────┐
│                    RollCageDock (Qt)                        │
│  ┌───────────────────────────────────────────────────────┐  │
│  │  QStateMachine (Mode Management)                      │  │
│  │  ├─ SelectState                                       │  │
│  │  ├─ DrawTubeState                                     │  │
│  │  ├─ EditTubeState                                     │  │
│  │  └─ MoveTubeState                                     │  │
│  └───────────────────────────────────────────────────────┘  │
│  ┌───────────────────────────────────────────────────────┐  │
│  │  QUndoStack (Command History)                         │  │
│  │  ├─ AddTubeCommand                                    │  │
│  │  ├─ DeleteTubeCommand                                 │  │
│  │  ├─ ModifyTubePointCommand (with merging)             │  │
│  │  └─ ChangeTubeStateCommand                            │  │
│  └───────────────────────────────────────────────────────┘  │
└─────────────────────────────────────────────────────────────┘
              │                           │
              ▼                           ▼
┌──────────────────────────┐  ┌──────────────────────────────┐
│   RollCageProject        │  │   VTK Visualization          │
│   (OCCT Model)           │  │                              │
│                          │  │   CenterlineVisualizerPool   │
│   NCollection_Vector<    │  │   ├─ Per-tube visualizers    │
│     TubeMember*>         │  │   ├─ Style by state          │
│                          │  │   └─ Visibility toggle       │
│   Boolean Cache:         │  │                              │
│   BRepAlgoAPI_BuilderAlgo│  │   MultiTubeManager           │
│   + SetRunParallel       │  │   ├─ Solid actors            │
│                          │  │   └─ Selection highlight     │
└──────────────────────────┘  └──────────────────────────────┘
```

---

## Phase 0: Critical Fixes (From Research)

### Step 0.1: Replace std::vector with NCollection for OCCT objects

**CRITICAL - Prevents CRT mismatch crashes on Windows**

**File:** `src/core/occt/RollCageProject.h`

```cpp
// BEFORE (DANGEROUS)
std::vector<TubeMember> m_tubes;

// AFTER (SAFE)
#include <NCollection_Vector.hxx>
NCollection_Vector<TubeMember> m_tubes;
```

**Why:**
- std::vector với OCCT objects gây crash khi clear()/destructor
- OCCT allocate memory với CRT khác, app deallocate với CRT khác
- NCollection sử dụng OCCT allocator nhất quán

**Alternative nếu cần std::vector:**
```cpp
// Nullify shapes trước khi destroy
for (auto& tube : m_tubes) {
    tube.solidShape.Nullify();
    tube.trimmedShape.Nullify();
}
m_tubes.clear();
```

---

## Phase 1: State Management (Enhanced)

### Step 1.1: Add TubeState enum

**File:** `src/core/occt/RollCageProject.h`

```cpp
/**
 * @enum TubeState
 * @brief State of a tube in the workflow
 */
enum class TubeState {
    DRAWING,    // Actively being drawn - centerline editable
    FINISHED,   // Centerline complete, ready to build
    BUILT,      // Solid geometry generated
    TRIMMED     // Intersections cut (notched)
};

// Helper for state names (for UI/debug)
inline QString tubeStateToString(TubeState state) {
    switch (state) {
        case TubeState::DRAWING:  return "Drawing";
        case TubeState::FINISHED: return "Finished";
        case TubeState::BUILT:    return "Built";
        case TubeState::TRIMMED:  return "Trimmed";
    }
    return "Unknown";
}
```

### Step 1.2: Update TubeMember struct

```cpp
struct TubeMember {
    // ... existing fields ...

    // State management
    TubeState state = TubeState::DRAWING;

    // Convenience methods (replace isBuilt/isTrimmed)
    bool isDrawing() const { return state == TubeState::DRAWING; }
    bool isFinished() const { return state == TubeState::FINISHED; }
    bool hasGeometry() const { return state >= TubeState::BUILT; }
    bool isTrimmed() const { return state == TubeState::TRIMMED; }

    // Can this tube be edited?
    bool canEdit() const { return state <= TubeState::FINISHED; }

    // Does editing require rebuild?
    bool editRequiresRebuild() const { return state >= TubeState::BUILT; }
};
```

### Step 1.3: Add QStateMachine for Application Mode

**File:** `src/ui/RollCageDock.h`

```cpp
#include <QStateMachine>
#include <QState>

class RollCageDock : public QDockWidget {
    Q_OBJECT

public:
    enum class AppMode {
        Select,     // Default - select tubes
        DrawTube,   // Drawing new tube
        EditTube,   // Editing existing tube
        MoveTube    // Moving tube points
    };
    Q_ENUM(AppMode)

signals:
    // Mode transition signals (for QStateMachine)
    void requestDrawMode();
    void requestSelectMode();
    void requestEditMode();
    void tubeDrawingCompleted();
    void tubeEditingCompleted();

    // State notifications
    void appModeChanged(AppMode newMode);

private:
    QStateMachine* m_stateMachine = nullptr;
    QState* m_selectState = nullptr;
    QState* m_drawState = nullptr;
    QState* m_editState = nullptr;

    AppMode m_currentMode = AppMode::Select;

    void setupStateMachine();
};
```

**Implementation:**

```cpp
void RollCageDock::setupStateMachine() {
    m_stateMachine = new QStateMachine(this);

    // Create states
    m_selectState = new QState(m_stateMachine);
    m_drawState = new QState(m_stateMachine);
    m_editState = new QState(m_stateMachine);

    // Set initial state
    m_stateMachine->setInitialState(m_selectState);

    // Define transitions
    m_selectState->addTransition(this, &RollCageDock::requestDrawMode, m_drawState);
    m_selectState->addTransition(this, &RollCageDock::requestEditMode, m_editState);

    m_drawState->addTransition(this, &RollCageDock::tubeDrawingCompleted, m_selectState);
    m_drawState->addTransition(this, &RollCageDock::requestSelectMode, m_selectState);

    m_editState->addTransition(this, &RollCageDock::tubeEditingCompleted, m_selectState);
    m_editState->addTransition(this, &RollCageDock::requestSelectMode, m_selectState);

    // State entry actions
    connect(m_selectState, &QState::entered, this, [this]() {
        m_currentMode = AppMode::Select;
        onEnterSelectMode();
        emit appModeChanged(AppMode::Select);
    });

    connect(m_drawState, &QState::entered, this, [this]() {
        m_currentMode = AppMode::DrawTube;
        onEnterDrawMode();
        emit appModeChanged(AppMode::DrawTube);
    });

    connect(m_editState, &QState::entered, this, [this]() {
        m_currentMode = AppMode::EditTube;
        onEnterEditMode();
        emit appModeChanged(AppMode::EditTube);
    });

    // Start machine
    m_stateMachine->start();
}

void RollCageDock::onEnterSelectMode() {
    // Restore default interactor
    if (m_viewerWidget) {
        m_viewerWidget->restoreDefaultInteractorStyle();
    }

    // Update UI
    m_tubeListPanel->setDrawButtonEnabled(true);
    m_statusLabel->setText(tr("Select a tube or click Draw to create new"));
}

void RollCageDock::onEnterDrawMode() {
    // Setup drawing interactor
    startCenterlineDrawing();

    // Update UI
    m_tubeListPanel->setDrawButtonEnabled(false);
    m_statusLabel->setText(tr("Click on mesh to place anchor point"));
}

void RollCageDock::onEnterEditMode() {
    // Setup editing interactor
    if (m_drawingInteractor) {
        m_drawingInteractor->SetEditingEnabled(true);
        m_drawingInteractor->SetPlacingAnchor(false);
    }

    m_statusLabel->setText(tr("Editing tube - drag points to modify"));
}
```

---

## Phase 2: Undo/Redo System (NEW)

### Step 2.1: Create Command Classes

**New File:** `src/commands/TubeCommands.h`

```cpp
#pragma once

#include <QUndoCommand>
#include <gp_Pnt.hxx>
#include <vector>

class RollCageProject;
class TubeCenterline;
struct TubeMember;
struct CenterlineSegment;

/**
 * @class AddTubeCommand
 * @brief Undo command for adding a new tube
 */
class AddTubeCommand : public QUndoCommand {
public:
    AddTubeCommand(RollCageProject* project,
                   const QString& tubeName,
                   QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

    int tubeId() const { return m_tubeId; }

private:
    RollCageProject* m_project;
    QString m_tubeName;
    int m_tubeId = -1;

    // Store tube data for undo
    std::vector<CenterlineSegment> m_savedSegments;
    double m_savedDiameter = 50.8;
};

/**
 * @class DeleteTubeCommand
 * @brief Undo command for deleting a tube
 */
class DeleteTubeCommand : public QUndoCommand {
public:
    DeleteTubeCommand(RollCageProject* project,
                      int tubeId,
                      QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

private:
    RollCageProject* m_project;
    int m_tubeId;

    // Store complete tube data for restoration
    TubeMember m_savedTube;
};

/**
 * @class ModifyTubePointCommand
 * @brief Undo command for moving a point (with merge support)
 */
class ModifyTubePointCommand : public QUndoCommand {
public:
    ModifyTubePointCommand(TubeCenterline* centerline,
                           int pointIndex,
                           const gp_Pnt& oldPos,
                           const gp_Pnt& newPos,
                           QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

    // Enable command merging for continuous drag
    int id() const override { return 1001; }
    bool mergeWith(const QUndoCommand* other) override;

private:
    TubeCenterline* m_centerline;
    int m_pointIndex;
    gp_Pnt m_oldPos;
    gp_Pnt m_newPos;
};

/**
 * @class ChangeTubeStateCommand
 * @brief Undo command for state transitions
 */
class ChangeTubeStateCommand : public QUndoCommand {
public:
    ChangeTubeStateCommand(RollCageProject* project,
                           int tubeId,
                           TubeState newState,
                           QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

private:
    RollCageProject* m_project;
    int m_tubeId;
    TubeState m_oldState;
    TubeState m_newState;

    // For BUILT->DRAWING transition, save geometry
    TopoDS_Shape m_savedSolid;
    TopoDS_Shape m_savedTrimmed;
};
```

### Step 2.2: Integrate QUndoStack

**File:** `src/ui/RollCageDock.h`

```cpp
#include <QUndoStack>

class RollCageDock : public QDockWidget {
    // ...

public:
    QUndoStack* undoStack() const { return m_undoStack; }

private:
    QUndoStack* m_undoStack = nullptr;

    void setupUndoStack();
};
```

**Implementation:**

```cpp
void RollCageDock::setupUndoStack() {
    m_undoStack = new QUndoStack(this);
    m_undoStack->setUndoLimit(50);  // Reasonable limit

    // Connect to clean state for document modified tracking
    connect(m_undoStack, &QUndoStack::cleanChanged,
            this, [this](bool clean) {
        emit documentModified(!clean);
    });
}

// Usage example - when adding tube
void RollCageDock::onAddTube() {
    QString name = generateNewTubeName();

    AddTubeCommand* cmd = new AddTubeCommand(m_project, name);
    m_undoStack->push(cmd);

    int tubeId = cmd->tubeId();
    m_tubeListPanel->selectTube(tubeId);

    // Transition to draw mode
    emit requestDrawMode();
}

// Usage example - when finishing tube drawing
void RollCageDock::onFinishDrawingTube() {
    // Use macro for compound operation
    m_undoStack->beginMacro(tr("Finish Drawing Tube"));

    // Transfer centerline data
    // ... existing logic ...

    // Change state
    m_undoStack->push(new ChangeTubeStateCommand(
        m_project, m_drawingTubeId, TubeState::FINISHED));

    m_undoStack->endMacro();

    emit tubeDrawingCompleted();
}
```

---

## Phase 3: Multi-Centerline Visualization (Optimized)

### Step 3.1: CenterlineVisualizerPool with Style Support

**New File:** `src/viewer/CenterlineVisualizerPool.h`

```cpp
#pragma once

#include <QObject>
#include <QMap>
#include "CenterlineVisualizer.h"

class TubeCenterline;
class vtkRenderer;
enum class TubeState;

/**
 * @class CenterlineVisualizerPool
 * @brief Manages multiple CenterlineVisualizers with state-based styling
 */
class CenterlineVisualizerPool : public QObject {
    Q_OBJECT

public:
    explicit CenterlineVisualizerPool(vtkRenderer* renderer, QObject* parent = nullptr);
    ~CenterlineVisualizerPool() override;

    /**
     * @brief Get or create visualizer for a tube
     */
    CenterlineVisualizer* getVisualizer(int tubeId);

    /**
     * @brief Set centerline for a tube (creates visualizer if needed)
     */
    void setCenterline(int tubeId, TubeCenterline* centerline);

    /**
     * @brief Remove visualizer for a tube
     */
    void removeVisualizer(int tubeId);

    /**
     * @brief Apply style based on tube state
     */
    void applyStateStyle(int tubeId, TubeState state);

    /**
     * @brief Set which tube is actively being edited
     * Active tube gets ACTIVE style, others get dimmed
     */
    void setActiveTube(int tubeId);

    /**
     * @brief Update visibility based on tube states
     * DRAWING/FINISHED: visible, BUILT/TRIMMED: hidden
     */
    void updateVisibilityFromStates(const QMap<int, TubeState>& tubeStates);

    /**
     * @brief Update all visualizers
     */
    void updateAll();

    /**
     * @brief Clear all visualizers
     */
    void clear();

private:
    vtkRenderer* m_renderer;
    QMap<int, CenterlineVisualizer*> m_visualizers;
    int m_activeTubeId = -1;

    // Color schemes
    struct ColorScheme {
        unsigned char pointColor[3];
        unsigned char lineColor[3];
        double opacity;
    };

    static ColorScheme getStyleColors(CenterlineStyle style);
};
```

**Implementation highlights:**

```cpp
CenterlineVisualizerPool::ColorScheme
CenterlineVisualizerPool::getStyleColors(CenterlineStyle style) {
    ColorScheme scheme;

    switch (style) {
        case CenterlineStyle::ACTIVE:
            // Blue/Green - editable
            scheme.pointColor[0] = 0; scheme.pointColor[1] = 102; scheme.pointColor[2] = 204;
            scheme.lineColor[0] = 0; scheme.lineColor[1] = 204; scheme.lineColor[2] = 0;
            scheme.opacity = 1.0;
            break;

        case CenterlineStyle::FINISHED:
            // Gray - not editable but visible
            scheme.pointColor[0] = 128; scheme.pointColor[1] = 128; scheme.pointColor[2] = 128;
            scheme.lineColor[0] = 128; scheme.lineColor[1] = 128; scheme.lineColor[2] = 128;
            scheme.opacity = 0.7;
            break;

        case CenterlineStyle::SELECTED:
            // Yellow/Orange - highlighted
            scheme.pointColor[0] = 255; scheme.pointColor[1] = 200; scheme.pointColor[2] = 0;
            scheme.lineColor[0] = 255; scheme.lineColor[1] = 165; scheme.lineColor[2] = 0;
            scheme.opacity = 1.0;
            break;

        case CenterlineStyle::DIMMED:
            // Very light gray - background tubes
            scheme.pointColor[0] = 180; scheme.pointColor[1] = 180; scheme.pointColor[2] = 180;
            scheme.lineColor[0] = 180; scheme.lineColor[1] = 180; scheme.lineColor[2] = 180;
            scheme.opacity = 0.4;
            break;

        case CenterlineStyle::HIDDEN:
            scheme.opacity = 0.0;
            break;
    }

    return scheme;
}

void CenterlineVisualizerPool::setActiveTube(int tubeId) {
    m_activeTubeId = tubeId;

    // Update all visualizers
    for (auto it = m_visualizers.begin(); it != m_visualizers.end(); ++it) {
        if (it.key() == tubeId) {
            applyStyle(it.value(), CenterlineStyle::ACTIVE);
        } else {
            applyStyle(it.value(), CenterlineStyle::DIMMED);
        }
    }
}
```

---

## Phase 4: Boolean Operations Optimization (NEW)

### Step 4.1: Use BRepAlgoAPI_BuilderAlgo with Parallel Processing

**File:** `src/core/occt/RollCageProject.cpp`

```cpp
#include <BRepAlgoAPI_BuilderAlgo.hxx>
#include <TopTools_ListOfShape.hxx>

bool RollCageProject::trimAllIntersections() {
    // Collect all BUILT tubes
    TopTools_ListOfShape builtShapes;
    std::vector<int> builtTubeIds;

    for (auto& tube : m_tubes) {
        if (tube.state == TubeState::BUILT && !tube.solidShape.IsNull()) {
            builtShapes.Append(tube.solidShape);
            builtTubeIds.push_back(tube.id);
        }
    }

    if (builtShapes.Extent() < 2) {
        // Nothing to trim
        return true;
    }

    // Use General Fuse for intersection detection
    BRepAlgoAPI_BuilderAlgo aBuilder;
    aBuilder.SetArguments(builtShapes);
    aBuilder.SetRunParallel(Standard_True);  // CRITICAL: Enable multi-threading
    aBuilder.SetFuzzyValue(0.01);  // Tolerance for near-coincident geometry
    aBuilder.Build();

    if (!aBuilder.IsDone()) {
        m_lastError = "Boolean operation failed";
        emit errorOccurred(m_lastError);
        return false;
    }

    // Process results - get modified shapes for each tube
    int trimCount = 0;
    for (size_t i = 0; i < builtTubeIds.size(); ++i) {
        int tubeId = builtTubeIds[i];
        TubeMember* tube = getTube(tubeId);
        if (!tube) continue;

        // Get the modified shape for this tube
        const TopTools_ListOfShape& modified = aBuilder.Modified(tube->solidShape);

        if (!modified.IsEmpty()) {
            tube->trimmedShape = modified.First();
            tube->state = TubeState::TRIMMED;
            emit tubeStateChanged(tubeId, TubeState::TRIMMED);
            trimCount++;
        } else {
            // No intersection - keep original
            tube->trimmedShape = tube->solidShape;
        }
    }

    emit intersectionsTrimmed(trimCount);
    return true;
}
```

### Step 4.2: Add Boolean Cache

```cpp
class RollCageProject : public QObject {
    // ...

private:
    // Boolean operation cache
    bool m_booleanCacheValid = false;
    TopoDS_Shape m_cachedUnionShape;

    void invalidateBooleanCache() {
        m_booleanCacheValid = false;
        m_cachedUnionShape.Nullify();
    }

public:
    /**
     * @brief Get unified shape of all tubes (cached)
     */
    TopoDS_Shape getUnifiedShape() {
        if (m_booleanCacheValid) {
            return m_cachedUnionShape;
        }

        TopTools_ListOfShape allShapes;
        for (const auto& tube : m_tubes) {
            if (tube.state >= TubeState::BUILT) {
                const TopoDS_Shape& shape =
                    (tube.state == TubeState::TRIMMED) ?
                    tube.trimmedShape : tube.solidShape;
                if (!shape.IsNull()) {
                    allShapes.Append(shape);
                }
            }
        }

        if (allShapes.Extent() == 0) {
            return TopoDS_Shape();
        }

        if (allShapes.Extent() == 1) {
            m_cachedUnionShape = allShapes.First();
        } else {
            BRepAlgoAPI_BuilderAlgo aFuse;
            aFuse.SetArguments(allShapes);
            aFuse.SetOperation(BOPAlgo_FUSE);
            aFuse.SetRunParallel(Standard_True);
            aFuse.Build();

            if (aFuse.IsDone()) {
                m_cachedUnionShape = aFuse.Shape();
            }
        }

        m_booleanCacheValid = true;
        return m_cachedUnionShape;
    }
};
```

---

## Phase 5: VTK Actor Optimization (From Research)

### Step 5.1: Use Visibility Toggle Instead of Add/Remove

**File:** `src/viewer/MultiTubeManager.cpp`

```cpp
// BEFORE (Inefficient)
void MultiTubeManager::hideTube(int tubeId) {
    if (m_tubeActors.contains(tubeId)) {
        m_renderer->RemoveActor(m_tubeActors[tubeId].actor);
    }
}

void MultiTubeManager::showTube(int tubeId) {
    if (m_tubeActors.contains(tubeId)) {
        m_renderer->AddActor(m_tubeActors[tubeId].actor);
    }
}

// AFTER (Optimized)
void MultiTubeManager::setTubeVisible(int tubeId, bool visible) {
    if (m_tubeActors.contains(tubeId)) {
        m_tubeActors[tubeId].actor->SetVisibility(visible ? 1 : 0);
        // Don't call Render() here - batch updates
    }
}

void MultiTubeManager::commitVisibilityChanges() {
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->Render();
    }
}
```

### Step 5.2: Batch Actor Updates

```cpp
void MultiTubeManager::updateAllActors() {
    // Disable rendering during batch update
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->SetAbortRender(1);
    }

    for (auto it = m_tubeActors.begin(); it != m_tubeActors.end(); ++it) {
        updateTubeActorInternal(it.key());  // No render per actor
    }

    // Single render at end
    if (m_renderer && m_renderer->GetRenderWindow()) {
        m_renderer->GetRenderWindow()->SetAbortRender(0);
        m_renderer->GetRenderWindow()->Render();
    }
}
```

---

## Phase 6: Re-Edit Support (Enhanced)

### Step 6.1: TubeCenterline Recreation from Segments

**File:** `src/core/tube/TubeCenterline.cpp`

```cpp
bool TubeCenterline::loadFromBuilderSegments(
    const std::vector<CenterlineSegment>& segments,
    double outerDiameter,
    double defaultBendRadius)
{
    clear();

    if (segments.empty()) return false;

    m_outerDiameter = outerDiameter;
    m_defaultBendRadius = defaultBendRadius;

    // First segment start is anchor
    const auto& firstSeg = segments.front();

    TubeCenterlinePoint anchor;
    anchor.id = generatePointId();
    anchor.position = firstSeg.p1;
    anchor.state = PointState::ANCHOR;
    m_points.push_back(anchor);

    // Process each segment
    for (size_t i = 0; i < segments.size(); ++i) {
        const auto& seg = segments[i];

        if (seg.type == CenterlineSegmentType::Line) {
            // Add end point as FIXED
            TubeCenterlinePoint pt;
            pt.id = generatePointId();
            pt.position = seg.p2;
            pt.state = PointState::FIXED;
            m_points.push_back(pt);

            // Create line segment
            DrawingSegment drawSeg;
            drawSeg.type = DrawingSegmentType::LINE;
            drawSeg.startPointIdx = static_cast<int>(m_points.size()) - 2;
            drawSeg.endPointIdx = static_cast<int>(m_points.size()) - 1;
            drawSeg.confirmed = true;
            m_segments.push_back(drawSeg);

        } else if (seg.type == CenterlineSegmentType::Arc) {
            // Arc segment - p1=start, p2=mid, p3=end
            // Calculate arc parameters
            DrawingSegment drawSeg;
            drawSeg.type = DrawingSegmentType::ARC;
            drawSeg.startPointIdx = static_cast<int>(m_points.size()) - 1;

            // Reconstruct arc from 3 points
            gp_Pnt p1 = seg.p1;
            gp_Pnt p2 = seg.p2;  // mid point
            gp_Pnt p3 = seg.p3;

            // Calculate center and radius from 3 points
            // ... arc math ...

            // Store arc samples for visualization
            drawSeg.arcSamples.push_back(p1);
            // ... intermediate samples ...
            drawSeg.arcSamples.push_back(p3);

            // Add end point
            TubeCenterlinePoint endPt;
            endPt.id = generatePointId();
            endPt.position = p3;
            endPt.state = PointState::FIXED;
            m_points.push_back(endPt);

            drawSeg.endPointIdx = static_cast<int>(m_points.size()) - 1;
            drawSeg.confirmed = true;
            m_segments.push_back(drawSeg);
        }
    }

    m_isComplete = true;
    m_needsRebuild = false;

    emit centerlineChanged();
    return true;
}
```

---

## Implementation Order (Revised)

| Priority | Phase | Description | Files | Est. LOC |
|----------|-------|-------------|-------|----------|
| **0** | Phase 0.1 | Fix OCCT vector crash | RollCageProject.h | 20 |
| **1** | Phase 1.1-1.2 | TubeState enum & struct | RollCageProject.h | 50 |
| **2** | Phase 1.3 | QStateMachine setup | RollCageDock.h/cpp | 150 |
| **3** | Phase 2.1-2.2 | Undo/Redo commands | TubeCommands.h/cpp (new) | 300 |
| **4** | Phase 3.1 | CenterlineVisualizerPool | CenterlineVisualizerPool.h/cpp (new) | 200 |
| **5** | Phase 4.1-4.2 | Boolean optimization | RollCageProject.cpp | 100 |
| **6** | Phase 5.1-5.2 | VTK batch updates | MultiTubeManager.cpp | 50 |
| **7** | Phase 6.1 | Re-edit support | TubeCenterline.cpp | 150 |
| **8** | UI Updates | TubeListPanel, etc. | Various | 100 |

**Total: ~1100 LOC, 4 new files**

---

## Risk Mitigation

### High Risk: OCCT Memory Management

**Mitigation:**
1. Replace `std::vector<TubeMember>` with `NCollection_Vector`
2. Or: Nullify shapes before vector operations
3. Test thoroughly on Windows Debug build

### Medium Risk: State Synchronization

**Mitigation:**
1. All state changes go through QUndoStack
2. Single source of truth in RollCageProject
3. Signals emit on every state change

### Medium Risk: Performance with Many Tubes

**Mitigation:**
1. VTK visibility toggle instead of add/remove
2. Boolean cache with lazy invalidation
3. SetRunParallel for OCCT operations
4. Batch rendering updates

---

## Testing Checklist

### State Management
- [ ] New tube starts in DRAWING state
- [ ] Finish → FINISHED state
- [ ] Build → BUILT state
- [ ] Trim → TRIMMED state
- [ ] State persists in save/load

### Undo/Redo
- [ ] Add tube → Undo removes it
- [ ] Delete tube → Undo restores it
- [ ] Move point → Undo restores position
- [ ] Drag merging works (continuous drag = 1 undo)
- [ ] State change → Undo reverts state

### Multi-Tube Visualization
- [ ] DRAWING tube: Blue/Green, editable
- [ ] FINISHED tube: Gray, not editable
- [ ] BUILT tube: Centerline hidden, solid shown
- [ ] Multiple FINISHED tubes visible together
- [ ] Active tube highlighted, others dimmed

### Re-Edit
- [ ] Edit FINISHED tube → DRAWING
- [ ] Edit BUILT tube → Warning → DRAWING, solid removed
- [ ] Centerline recreated correctly from segments
- [ ] Re-finish and rebuild works

### Boolean Operations
- [ ] Trim works with 2+ tubes
- [ ] Parallel processing enabled
- [ ] Cache invalidates on tube change
- [ ] Performance acceptable with 10+ tubes

---

## Phase 7: Tube Notch/Coping System (DEEP RESEARCH)

### 7.1 Khái niệm cơ bản

**Thuật ngữ:**
- **Main/Header/Chord Tube**: Ống lớn hơn - KHÔNG bị cắt
- **Branch Tube**: Ống nhỏ hơn - BỊ CẮT (coped/notched)
- **Fish Mouth/Saddle Cut**: Hình dạng cắt cong khi ống giao với ống khác
- **Weld Gap**: Khoảng hở (0-3mm) cho mối hàn

**Các loại joint:**
- **T-joint**: Giao nhau 90°
- **Y-joint**: Giao nhau góc nghiêng
- **K-joint**: 2 branch tubes đối xứng
- **X-joint**: Giao nhau 4 hướng

### 7.2 Quy tắc xác định tube nào bị cắt

```
RULE: Ống có ĐƯỜNG KÍNH NHỎ HƠN sẽ bị cắt (branch tube)
      Ống có ĐƯỜNG KÍNH LỚN HƠN giữ nguyên (main tube)

Nếu ĐƯỜNG KÍNH BẰNG NHAU:
  - Ống được tạo SAU sẽ bị cắt (branch)
  - Hoặc: User chọn thủ công
```

**Visual minh họa:**
```
TRƯỚC TRIM:                    SAU TRIM:

    │  (branch Ø30)               │  (branch Ø30 - CẮT)
    │                              \
────┼────  (main Ø50)          ────( )────  (main Ø50 - GIỮ NGUYÊN)
    │                              /
    │                             │

Ống Ø30 < Ø50 → Ống Ø30 bị cắt theo hình "fish mouth"
```

### 7.3 OpenCASCADE Implementation

#### Step 1: Detect Intersection

```cpp
#include <BRepAlgoAPI_Common.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>

bool detectTubeIntersection(const TopoDS_Shape& tube1,
                            const TopoDS_Shape& tube2) {
    BRepAlgoAPI_Common commonOp(tube1, tube2);
    commonOp.Build();

    if (!commonOp.IsDone()) return false;

    TopoDS_Shape intersection = commonOp.Shape();

    // Check if intersection has volume
    GProp_GProps props;
    BRepGProp::VolumeProperties(intersection, props);

    return props.Mass() > Precision::Confusion();
}
```

#### Step 2: Determine Main vs Branch

```cpp
struct TubeInfo {
    int id;
    double outerRadius;
    int creationOrder;  // For equal diameter case
    TopoDS_Shape shape;
};

TubeInfo determineBranchTube(const TubeInfo& tube1,
                             const TubeInfo& tube2) {
    // Rule 1: Smaller diameter is branch
    if (tube1.outerRadius < tube2.outerRadius) {
        return tube1;  // tube1 is branch - gets cut
    }
    else if (tube2.outerRadius < tube1.outerRadius) {
        return tube2;  // tube2 is branch - gets cut
    }

    // Rule 2: Equal diameter - later created is branch
    if (tube1.creationOrder > tube2.creationOrder) {
        return tube1;
    } else {
        return tube2;
    }
}
```

#### Step 3: Perform Coping (Boolean Cut)

```cpp
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepOffsetAPI_MakeOffsetShape.hxx>

TopoDS_Shape performTubeCoping(const TopoDS_Shape& branchTube,
                               const TopoDS_Shape& mainTube,
                               double weldGap = 0.0) {
    TopoDS_Shape cuttingTool = mainTube;

    // Apply weld gap - expand main tube slightly
    if (weldGap > 0.0) {
        try {
            BRepOffsetAPI_MakeOffsetShape offsetOp;
            offsetOp.PerformBySimple(mainTube, weldGap);

            if (offsetOp.IsDone()) {
                cuttingTool = offsetOp.Shape();
            }
        } catch (...) {
            // Fallback: use original if offset fails
            cuttingTool = mainTube;
        }
    }

    // CUT: branch - main = coped branch
    BRepAlgoAPI_Cut cutOp(branchTube, cuttingTool);
    cutOp.SetRunParallel(Standard_True);  // Enable multi-threading
    cutOp.Build();

    if (!cutOp.IsDone()) {
        throw std::runtime_error("Coping operation failed");
    }

    return cutOp.Shape();  // Branch tube with fish mouth cut
}
```

#### Step 4: Handle Multiple Intersections

```cpp
TopoDS_Shape trimTubeAgainstAll(int tubeId,
                                const std::vector<TubeMember>& allTubes) {
    TubeMember* targetTube = findTube(tubeId);
    if (!targetTube) return TopoDS_Shape();

    TopoDS_Shape result = targetTube->solidShape;

    for (const auto& other : allTubes) {
        if (other.id == tubeId) continue;
        if (!detectTubeIntersection(result, other.solidShape)) continue;

        // Determine if target is branch relative to this tube
        TubeInfo targetInfo{tubeId, targetTube->outerRadius,
                           targetTube->creationOrder, result};
        TubeInfo otherInfo{other.id, other.outerRadius,
                          other.creationOrder, other.solidShape};

        TubeInfo branch = determineBranchTube(targetInfo, otherInfo);

        if (branch.id == tubeId) {
            // Target is branch - cut it
            result = performTubeCoping(result, other.solidShape, m_weldGap);
        }
        // Else: target is main - don't cut, other tube will be cut
    }

    return result;
}
```

### 7.4 Tích hợp vào RollCageProject

```cpp
// File: src/core/occt/RollCageProject.h

class RollCageProject : public QObject {
    Q_OBJECT

public:
    // === Trim/Coping Settings ===
    void setWeldGap(double gap) { m_weldGap = gap; invalidateTrimCache(); }
    double weldGap() const { return m_weldGap; }

    // === Trim Operations ===

    /**
     * @brief Trim single tube against all others
     * @param tubeId Tube to trim
     * @return true if successful
     */
    bool trimTube(int tubeId);

    /**
     * @brief Trim all tubes that intersect
     * @return Number of tubes trimmed
     */
    int trimAllIntersections();

    /**
     * @brief Get intersection info for a tube
     * @return List of (tubeId, isMainTube) pairs
     */
    std::vector<std::pair<int, bool>> getIntersectionInfo(int tubeId) const;

signals:
    void tubeTrimmed(int tubeId);
    void allTubesTrimmed(int count);
    void trimError(int tubeId, const QString& error);

private:
    double m_weldGap = 0.0;  // mm

    // Cache for intersection detection
    struct IntersectionCache {
        int tube1Id;
        int tube2Id;
        bool intersects;
        int branchTubeId;  // Which one gets cut
    };
    std::vector<IntersectionCache> m_intersectionCache;
    bool m_intersectionCacheValid = false;

    void buildIntersectionCache();
    void invalidateTrimCache();
};
```

### 7.5 Implementation trong RollCageProject.cpp

```cpp
int RollCageProject::trimAllIntersections() {
    if (!m_intersectionCacheValid) {
        buildIntersectionCache();
    }

    int trimmedCount = 0;

    // Group by branch tube - each branch may intersect multiple mains
    QMap<int, QList<int>> branchToMains;

    for (const auto& cache : m_intersectionCache) {
        if (!cache.intersects) continue;
        branchToMains[cache.branchTubeId].append(
            cache.branchTubeId == cache.tube1Id ? cache.tube2Id : cache.tube1Id);
    }

    // Process each branch tube
    for (auto it = branchToMains.begin(); it != branchToMains.end(); ++it) {
        int branchId = it.key();
        const QList<int>& mainIds = it.value();

        TubeMember* branch = getTube(branchId);
        if (!branch || branch->solidShape.IsNull()) continue;

        TopoDS_Shape result = branch->solidShape;

        // Cut against each intersecting main tube
        for (int mainId : mainIds) {
            TubeMember* main = getTube(mainId);
            if (!main || main->solidShape.IsNull()) continue;

            try {
                result = performTubeCoping(result, main->solidShape, m_weldGap);
            } catch (const std::exception& e) {
                emit trimError(branchId, QString::fromStdString(e.what()));
                continue;
            }
        }

        // Update branch tube
        branch->trimmedShape = result;
        branch->state = TubeState::TRIMMED;
        emit tubeTrimmed(branchId);
        trimmedCount++;
    }

    // Main tubes that don't intersect anything - copy solid to trimmed
    for (auto& tube : m_tubes) {
        if (tube.state == TubeState::BUILT &&
            !branchToMains.contains(tube.id)) {
            tube.trimmedShape = tube.solidShape;
            tube.state = TubeState::TRIMMED;
        }
    }

    emit allTubesTrimmed(trimmedCount);
    return trimmedCount;
}

void RollCageProject::buildIntersectionCache() {
    m_intersectionCache.clear();

    // Check all pairs
    for (size_t i = 0; i < m_tubes.size(); ++i) {
        for (size_t j = i + 1; j < m_tubes.size(); ++j) {
            const auto& tube1 = m_tubes[i];
            const auto& tube2 = m_tubes[j];

            if (tube1.solidShape.IsNull() || tube2.solidShape.IsNull()) {
                continue;
            }

            IntersectionCache cache;
            cache.tube1Id = tube1.id;
            cache.tube2Id = tube2.id;
            cache.intersects = detectTubeIntersection(
                tube1.solidShape, tube2.solidShape);

            if (cache.intersects) {
                // Determine branch (smaller diameter)
                if (tube1.outerDiameter < tube2.outerDiameter) {
                    cache.branchTubeId = tube1.id;
                } else if (tube2.outerDiameter < tube1.outerDiameter) {
                    cache.branchTubeId = tube2.id;
                } else {
                    // Equal - later created is branch
                    cache.branchTubeId = (tube1.id > tube2.id) ?
                                          tube1.id : tube2.id;
                }
            }

            m_intersectionCache.push_back(cache);
        }
    }

    m_intersectionCacheValid = true;
}
```

### 7.6 Edge Cases và Validation

```cpp
struct CopingValidation {
    static constexpr double MIN_ANGLE_DEGREES = 15.0;
    static constexpr double OPTIMAL_MIN_ANGLE = 30.0;

    enum class Warning {
        None,
        AcuteAngle,      // < 30° - difficult welding
        VeryAcuteAngle,  // < 15° - not recommended
        EqualDiameters,  // User should verify branch selection
        NoIntersection   // Tubes don't actually intersect
    };

    Warning validateCoping(const TubeMember& tube1,
                          const TubeMember& tube2,
                          double intersectionAngle) {
        // Check angle
        if (intersectionAngle < MIN_ANGLE_DEGREES) {
            return Warning::VeryAcuteAngle;
        }
        if (intersectionAngle < OPTIMAL_MIN_ANGLE) {
            return Warning::AcuteAngle;
        }

        // Check equal diameter
        if (std::abs(tube1.outerDiameter - tube2.outerDiameter) < 0.1) {
            return Warning::EqualDiameters;
        }

        return Warning::None;
    }

    QString getWarningMessage(Warning warning) {
        switch (warning) {
            case Warning::AcuteAngle:
                return tr("Góc giao nhỏ (< 30°) - khó hàn");
            case Warning::VeryAcuteAngle:
                return tr("Góc giao rất nhỏ (< 15°) - không khuyến khích");
            case Warning::EqualDiameters:
                return tr("Đường kính bằng nhau - xác nhận ống nào sẽ bị cắt");
            case Warning::NoIntersection:
                return tr("Hai ống không giao nhau");
            default:
                return QString();
        }
    }
};
```

### 7.7 Visualization của Trimmed Tubes

```cpp
// MultiTubeManager handles display
void MultiTubeManager::setDisplayMode(DisplayMode mode) {
    m_displayMode = mode;

    for (auto& data : m_tubeActors) {
        TubeMember* tube = m_project->getTube(data.tubeId);
        if (!tube) continue;

        switch (mode) {
            case DisplayMode::Solid:
                // Show original solid shape
                updateActorGeometry(data, tube->solidShape);
                break;

            case DisplayMode::Trimmed:
                // Show trimmed shape if available
                if (tube->state == TubeState::TRIMMED &&
                    !tube->trimmedShape.IsNull()) {
                    updateActorGeometry(data, tube->trimmedShape);
                } else {
                    updateActorGeometry(data, tube->solidShape);
                }
                break;

            case DisplayMode::Both:
                // Show trimmed solid, original as wireframe
                updateActorGeometry(data, tube->trimmedShape);
                // TODO: Add wireframe actor for original
                break;
        }
    }

    commitChanges();
}
```

### 7.8 UI cho Trim Operations

```cpp
// Add to RollCageDock
void RollCageDock::setupTrimUI() {
    // Weld gap spinner
    m_weldGapSpinner = new QDoubleSpinBox();
    m_weldGapSpinner->setRange(0.0, 5.0);
    m_weldGapSpinner->setValue(0.0);
    m_weldGapSpinner->setSuffix(" mm");
    m_weldGapSpinner->setToolTip(tr("Khoảng hở cho mối hàn"));

    connect(m_weldGapSpinner, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double value) {
        if (m_project) {
            m_project->setWeldGap(value);
        }
    });

    // Trim All button
    m_trimAllButton = new QPushButton(tr("Trim All Intersections"));
    connect(m_trimAllButton, &QPushButton::clicked, this, [this]() {
        if (!m_project) return;

        int count = m_project->trimAllIntersections();
        if (count > 0) {
            m_statusLabel->setText(tr("Trimmed %1 tubes").arg(count));
            m_multiTubeManager->setDisplayMode(MultiTubeManager::DisplayMode::Trimmed);
        } else {
            m_statusLabel->setText(tr("No intersections found"));
        }
    });

    // Display mode combo
    m_displayModeCombo = new QComboBox();
    m_displayModeCombo->addItem(tr("Show Trimmed"),
                                static_cast<int>(MultiTubeManager::DisplayMode::Trimmed));
    m_displayModeCombo->addItem(tr("Show Original"),
                                static_cast<int>(MultiTubeManager::DisplayMode::Solid));
    m_displayModeCombo->addItem(tr("Show Both"),
                                static_cast<int>(MultiTubeManager::DisplayMode::Both));

    connect(m_displayModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        auto mode = static_cast<MultiTubeManager::DisplayMode>(
            m_displayModeCombo->itemData(index).toInt());
        m_multiTubeManager->setDisplayMode(mode);
    });
}
```

### 7.9 Commercial CAD Comparison

| Feature | SolidWorks Weldments | Our Implementation |
|---------|---------------------|-------------------|
| Auto detect intersections | ✅ | ✅ buildIntersectionCache() |
| Determine main/branch | By size + order | By diameter + creationOrder |
| Fish mouth cut | ✅ BRepAlgoAPI_Cut | ✅ BRepAlgoAPI_Cut |
| Weld gap | ✅ Offset option | ✅ BRepOffsetAPI |
| Angle validation | ✅ Warning < 15° | ✅ CopingValidation |
| Manual override | ✅ User can swap | TODO: Add UI |
| Display modes | Original/Trimmed | ✅ Both + wireframe |

### 7.10 Performance Considerations

```cpp
// Parallel intersection detection for many tubes
void RollCageProject::buildIntersectionCacheParallel() {
    // Prepare pairs to check
    std::vector<std::pair<size_t, size_t>> pairs;
    for (size_t i = 0; i < m_tubes.size(); ++i) {
        for (size_t j = i + 1; j < m_tubes.size(); ++j) {
            pairs.emplace_back(i, j);
        }
    }

    // Parallel check using OSD_Parallel (OCCT)
    m_intersectionCache.resize(pairs.size());

    OSD_Parallel::For(0, static_cast<int>(pairs.size()),
        [this, &pairs](int index) {
            auto [i, j] = pairs[index];
            const auto& tube1 = m_tubes[i];
            const auto& tube2 = m_tubes[j];

            IntersectionCache cache;
            cache.tube1Id = tube1.id;
            cache.tube2Id = tube2.id;
            cache.intersects = detectTubeIntersection(
                tube1.solidShape, tube2.solidShape);

            // ... determine branch ...

            m_intersectionCache[index] = cache;
        });

    m_intersectionCacheValid = true;
}
```

---

## Implementation Order (REVISED với Phase 7)

| Priority | Phase | Description | Files | Est. LOC |
|----------|-------|-------------|-------|----------|
| **0** | Phase 0.1 | Fix OCCT vector crash | RollCageProject.h | 20 |
| **1** | Phase 1.1-1.2 | TubeState enum & struct | RollCageProject.h | 50 |
| **2** | Phase 1.3 | QStateMachine setup | RollCageDock.h/cpp | 150 |
| **3** | Phase 2.1-2.2 | Undo/Redo commands | TubeCommands.h/cpp (new) | 300 |
| **4** | Phase 3.1 | CenterlineVisualizerPool | CenterlineVisualizerPool.h/cpp (new) | 200 |
| **5** | Phase 4.1-4.2 | Boolean optimization | RollCageProject.cpp | 100 |
| **6** | Phase 5.1-5.2 | VTK batch updates | MultiTubeManager.cpp | 50 |
| **7** | Phase 6.1 | Re-edit support | TubeCenterline.cpp | 150 |
| **8** | **Phase 7** | **Tube Notch/Coping** | **RollCageProject.cpp, UI** | **350** |
| **9** | UI Updates | TubeListPanel, etc. | Various | 100 |

**Total: ~1470 LOC, 4 new files**

---

## References

- Qt QStateMachine: https://doc.qt.io/qt-6/qstatemachine.html
- Qt QUndoStack: https://doc.qt.io/qt-6/qundostack.html
- FreeCAD Architecture: https://github.com/FreeCAD/FreeCAD
- OCCT Boolean Operations: https://dev.opencascade.org/doc/overview/html/occt_user_guides__boolean_operations.html
- VTK Best Practices: https://vtk.org/Wiki/VTK/Tutorials
- OCCT BRepAlgoAPI Reference: https://dev.opencascade.org/doc/refman/html/package_brepalgoapi.html
- Tube Coping Mathematics: Cylinder-cylinder intersection curves
- Welding Standards: AWS D1.1, ASME B31.1/B31.3
