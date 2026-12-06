# Smart Dimension & Parametric Update Implementation Plan

## Overview

Implement SolidWorks-style Smart Dimension tool that allows users to:
1. Add dimensional constraints to sketch entities
2. Edit existing dimensions by double-clicking
3. Automatically update 3D features when sketch dimensions change

## Current State Analysis

### Already Implemented
- `SketchToolbar` with constraint buttons (Distance, Radius, Angle)
- `SketchSolver` with SolveSpace backend for constraint solving
- `Sketch::addDistanceConstraint()` - creates constraint in solver
- Double-click to edit sketch (`onEditSketch()`)
- Parametric recompute via `PartDocument::recompute()` + DependencyGraph
- `SketchVisualizer` - displays entities but NOT dimensions

### Missing Components
1. **Dimension Visualization** - Display dimension text/arrows on canvas
2. **Dimension Picking** - Click on dimension text to edit
3. **Smart Dimension Tool** - Unified tool that auto-detects entity type
4. **Dimension Storage** - Track constraints with display metadata
5. **Auto-update on Close** - Trigger feature recompute when sketch closes

---

## Architecture

### New Data Structure: DimensionInfo

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/DimensionInfo.h

enum class DimensionType {
    Length,      // Line length
    Distance,    // Point-to-point distance
    Radius,      // Circle/Arc radius
    Diameter,    // Circle diameter
    Angle        // Angle between lines
};

struct DimensionInfo {
    int id;                    // Unique dimension ID
    int constraintId;          // Solver constraint ID
    DimensionType type;
    int entity1Id;             // Primary entity
    int entity2Id;             // Secondary entity (-1 if not used)
    double value;              // Current dimension value
    double displayX, displayY; // Text position on canvas
    bool isSelected;
};
```

### Modified Classes

#### 1. Sketch (Model)
```cpp
// Add to Sketch class:
private:
    std::vector<DimensionInfo> m_dimensions;
    int m_nextDimensionId = 1;

public:
    // Smart dimension - auto-detect type
    int addSmartDimension(int entityId, double value);
    int addSmartDimension(int entity1Id, int entity2Id, double value);

    // Get/update dimensions
    const std::vector<DimensionInfo>& dimensions() const;
    DimensionInfo* dimension(int dimId);
    bool updateDimensionValue(int dimId, double newValue);
    void setDimensionDisplayPos(int dimId, double x, double y);
```

#### 2. SketchVisualizer
```cpp
// Add to SketchVisualizer class:
private:
    std::map<int, vtkSmartPointer<vtkActor>> m_dimensionActors;
    std::map<int, vtkSmartPointer<vtkTextActor>> m_dimensionTextActors;

public:
    void updateDimensions();
    int findDimensionAtScreenPos(int screenX, int screenY, double tolerance);
    void setDimensionSelected(int dimId, bool selected);

private:
    void createDimensionActor(const DimensionInfo& dim);
    void updateDimensionActor(int dimId);
    QPointF calculateDimensionTextPosition(const DimensionInfo& dim);
```

#### 3. SketchInteractorStyle
```cpp
// Add new tool type:
enum class SketchTool {
    None,
    Line,
    Rectangle,
    Circle,
    Arc,
    Trim,
    SmartDimension,  // NEW
    // ...
};

// Add handlers:
void handleSmartDimensionClick(double x, double y);
void handleDimensionDoubleClick(int screenX, int screenY);
```

#### 4. SketchToolbar
```cpp
// Replace individual dimension buttons with Smart Dimension:
// Remove: m_distanceAction, m_angleAction (keep m_radiusAction as option)
// Add: m_smartDimensionAction

signals:
    void smartDimensionToolActivated();  // NEW
```

---

## Implementation Steps

### Phase 1: Data Model (DimensionInfo)

**Step 1.1: Create DimensionInfo header**
- File: `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/DimensionInfo.h`
- Define `DimensionType` enum and `DimensionInfo` struct

**Step 1.2: Add dimension storage to Sketch**
- File: `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/Sketch.h`
- Add `m_dimensions` vector and `m_nextDimensionId`
- Add method declarations

**Step 1.3: Implement Sketch dimension methods**
- File: `libs/TubeCAD.Model/src/Sketch/Sketch.cpp`
- Implement `addSmartDimension()` - detect entity type, create appropriate constraint
- Implement `updateDimensionValue()` - update solver constraint, re-solve
- Implement `dimensions()`, `dimension(id)`, `setDimensionDisplayPos()`

### Phase 2: Dimension Visualization

**Step 2.1: Add dimension actors to SketchVisualizer**
- File: `src/viewer/SketchVisualizer.h`
- Add member variables for dimension actors
- Add method declarations

**Step 2.2: Implement dimension rendering**
- File: `src/viewer/SketchVisualizer.cpp`
- Implement `updateDimensions()` - iterate m_dimensions, create/update actors
- Implement `createDimensionActor()` - create line + arrow + text for each dimension
- Implement `calculateDimensionTextPosition()` - smart positioning

**Step 2.3: Implement dimension picking**
- File: `src/viewer/SketchVisualizer.cpp`
- Implement `findDimensionAtScreenPos()` - hit test against text bounds

### Phase 3: Smart Dimension Tool

**Step 3.1: Add SmartDimension to SketchTool enum**
- File: `src/viewer/SketchInteractorStyle.h`
- Add `SmartDimension` to enum

**Step 3.2: Implement Smart Dimension click handling**
- File: `src/viewer/SketchInteractorStyle.cpp`
- In `OnLeftButtonDown()`: handle SmartDimension tool
- Implement `handleSmartDimensionClick()`:
  - First click: select entity, show preview
  - If Line: immediately show input dialog for length
  - If Circle/Arc: immediately show input dialog for radius
  - If Point: wait for second point, then show distance dialog

**Step 3.3: Implement dimension double-click editing**
- File: `src/viewer/SketchInteractorStyle.cpp`
- In `OnLeftButtonDown()`: detect double-click
- Call `findDimensionAtScreenPos()` to find clicked dimension
- Show input dialog with current value
- Call `Sketch::updateDimensionValue()` on confirm

### Phase 4: UI Integration

**Step 4.1: Update SketchToolbar**
- File: `src/ui/SketchToolbar.h`
- Add `m_smartDimensionAction`
- Add signal `smartDimensionToolActivated()`

**Step 4.2: Implement Smart Dimension button**
- File: `src/ui/SketchToolbar.cpp`
- Create action with icon and shortcut (D key)
- Connect to signal

**Step 4.3: Connect in MainWindow**
- File: `src/app/MainWindow.cpp`
- Connect `smartDimensionToolActivated` to handler
- Implement `onSmartDimensionTool()` - set interactor style tool

### Phase 5: Parametric Update

**Step 5.1: Mark sketch dirty on dimension change**
- File: `libs/TubeCAD.Model/src/Sketch/Sketch.cpp`
- In `updateDimensionValue()`: set `m_isDirty = true`

**Step 5.2: Trigger recompute on Close Sketch**
- File: `src/app/MainWindow.cpp`
- In `onCloseSketch()`:
  ```cpp
  if (m_currentSketch && m_currentSketch->isDirty()) {
      m_partDocument->recompute();
      updateFeatureVisualization();
  }
  ```

**Step 5.3: Add sketch to DependencyGraph**
- File: `libs/TubeCAD.Model/src/Documents/PartDocument.cpp`
- In `addSketch()`: also add to dependency graph
- This allows features to properly track sketch dependency

---

## Dimension Visualization Details

### Length Dimension (Line)
```
      ←─────── 100mm ───────→
      │                      │
   ───●──────────────────────●───
   Start                    End
```

### Radius Dimension (Circle/Arc)
```
         ╭───────╮
        ╱    R50  ╲
       │     ←──   │
       │      ●    │
        ╲         ╱
         ╰───────╯
```

### Distance Dimension (2 Points)
```
   ●  ←─── 75mm ───→  ●
  P1                  P2
```

### Angle Dimension (2 Lines)
```
          ╱
         ╱ 45°
        ╱  ╭─
       ╱  ╱
      ───●───────
```

---

## Testing Checklist

### Unit Tests
- [ ] DimensionInfo serialization
- [ ] Sketch::addSmartDimension() for all entity types
- [ ] Sketch::updateDimensionValue() triggers solve
- [ ] Dimension value propagates to solver

### Integration Tests
- [ ] Create sketch with rectangle
- [ ] Add length dimension to one side
- [ ] Verify dimension displays on canvas
- [ ] Double-click dimension, change value
- [ ] Verify sketch geometry updates
- [ ] Close sketch, verify extrude updates

### Manual Tests
- [ ] Smart Dimension on Line → Length
- [ ] Smart Dimension on Circle → Radius
- [ ] Smart Dimension on Arc → Radius
- [ ] Smart Dimension on 2 Points → Distance
- [ ] Smart Dimension on 2 Lines → Angle
- [ ] Dimension text positioning (not overlapping)
- [ ] Dimension selection highlighting
- [ ] Undo/Redo dimension changes

---

## File Changes Summary

### New Files
1. `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/DimensionInfo.h`

### Modified Files
1. `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/Sketch.h` - Add dimension storage
2. `libs/TubeCAD.Model/src/Sketch/Sketch.cpp` - Implement dimension methods
3. `src/viewer/SketchVisualizer.h` - Add dimension rendering
4. `src/viewer/SketchVisualizer.cpp` - Implement dimension visualization
5. `src/viewer/SketchInteractorStyle.h` - Add SmartDimension tool
6. `src/viewer/SketchInteractorStyle.cpp` - Implement Smart Dimension handling
7. `src/ui/SketchToolbar.h` - Add Smart Dimension action
8. `src/ui/SketchToolbar.cpp` - Implement button
9. `src/app/MainWindow.h` - Add handler declaration
10. `src/app/MainWindow.cpp` - Connect signals, implement handlers

---

## Estimated Complexity

| Phase | Description | Files | Complexity |
|-------|-------------|-------|------------|
| 1 | Data Model | 3 | Low |
| 2 | Visualization | 2 | Medium-High |
| 3 | Smart Dimension Tool | 2 | Medium |
| 4 | UI Integration | 4 | Low |
| 5 | Parametric Update | 2 | Low |

**Critical Path:** Phase 2 (Visualization) is the most complex due to VTK text/line actors and positioning logic.

---

## Dependencies

- VTK text rendering (vtkTextActor, vtkVectorText)
- Existing SketchSolver constraint system
- Existing SketchVisualizer infrastructure

## Risks

1. **Text positioning overlap** - May need smart layout algorithm
2. **VTK text picking** - May need custom bounds calculation
3. **Dimension arrow rendering** - VTK doesn't have built-in dimension arrows

## Mitigation

1. Start with simple offset positioning, iterate on UX
2. Use screen-space bounds checking for text actors
3. Use vtkLineSource + vtkConeSource for arrows, or simple line-only display initially
