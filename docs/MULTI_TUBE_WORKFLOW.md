# Multi-Tube Workflow for Roll Cage Design

## Overview

This document describes the workflow for creating multiple tubes in a roll cage design, including tube states, visualization, re-editing, and the notch/coping feature.

---

## 1. Tube States

Each tube goes through the following states:

| State | Description | Can Edit? | Has Solid? |
|-------|-------------|-----------|------------|
| **DRAWING** | User is actively placing points and defining centerline | Yes | No |
| **FINISHED** | Centerline complete, ready to build | Yes (re-edit) | No |
| **BUILT** | Solid tube geometry generated | Limited* | Yes |
| **TRIMMED** | Intersections with other tubes have been cut | No | Yes |

*Limited editing for BUILT tubes may require rebuild after changes.

### State Transitions

```
                    ┌──────────────────┐
                    │     DRAWING      │
                    │  (active editing)│
                    └────────┬─────────┘
                             │ Finish Drawing
                             ▼
                    ┌──────────────────┐
          ┌────────►│     FINISHED     │◄────────┐
          │         │ (centerline only)│         │
          │         └────────┬─────────┘         │
          │                  │ Build             │ Re-edit
          │                  ▼                   │
          │         ┌──────────────────┐         │
          │         │      BUILT       │─────────┘
          │         │  (solid geometry)│
          │         └────────┬─────────┘
          │                  │ Trim Intersections
          │                  ▼
          │         ┌──────────────────┐
          │         │     TRIMMED      │
          │         │ (notched solid)  │
          └─────────┴──────────────────┘
                    (requires rebuild after re-edit)
```

---

## 2. Visualization Specification

### 2.1 Color Scheme

| State | Centerline Points | Centerline Segments | Mesh/Solid |
|-------|------------------|---------------------|------------|
| DRAWING | Blue spheres (editable) | Blue polyline | Transparent preview (Tab toggle) |
| FINISHED | Gray spheres | Gray polyline | No mesh shown |
| BUILT | Hidden or small gray | Hidden | Solid mesh (opaque) |
| TRIMMED | Hidden | Hidden | Solid mesh with cuts |
| SELECTED | Yellow highlight | Yellow highlight | Yellow outline |

### 2.2 Visual Hierarchy

```
Layer 3 (top):    Active DRAWING tube - full editing UI
Layer 2:          FINISHED tubes - visible centerlines, selectable
Layer 1:          BUILT/TRIMMED tubes - solid geometry only
Layer 0 (base):   Reference mesh (STL)
```

### 2.3 Transparency Control

- **DRAWING tube preview**: Default 0.3 opacity, Tab key toggles to 1.0
- **BUILT/TRIMMED solids**: Always opaque (1.0)
- **Reference STL mesh**: User-configurable opacity

---

## 3. User Interaction Flow

### 3.1 Creating Multiple Tubes

```
1. User clicks "Add Tube" → Creates new tube in DRAWING state
2. User places anchor point on mesh
3. User adds FLEXIBLE points by clicking in 3D space
4. User clicks "Finish" → Tube transitions to FINISHED state
5. Repeat steps 1-4 for additional tubes
6. User clicks "Build All" → All FINISHED tubes → BUILT state
7. User clicks "Detect Nodes" → Find intersections
8. User clicks "Trim" → BUILT tubes → TRIMMED state
```

### 3.2 Switching Between Tubes

| Action | Result |
|--------|--------|
| Click on DRAWING tube centerline | Select point for editing |
| Click on FINISHED tube centerline | Select tube, show properties |
| Click on BUILT solid | Select tube, show properties |
| Double-click on FINISHED tube | Enter re-edit mode |
| Right-click on any tube | Context menu (delete, duplicate, properties) |

### 3.3 Keyboard Shortcuts

| Key | Action | State Required |
|-----|--------|----------------|
| Tab | Toggle preview transparency | DRAWING |
| Delete | Delete selected point | DRAWING (point selected) |
| Escape | Cancel current operation | DRAWING |
| Enter | Finish drawing | DRAWING |
| Ctrl+Z | Undo | DRAWING |
| Ctrl+Y | Redo | DRAWING |

---

## 4. Re-Editing Workflow

### 4.1 Re-edit FINISHED Tube

1. User selects FINISHED tube in list or by clicking
2. User clicks "Edit" button (or double-clicks)
3. Tube enters DRAWING state again
4. TubeCenterline is recreated from stored data
5. User makes changes
6. User clicks "Finish" → Back to FINISHED state

### 4.2 Re-edit BUILT Tube

1. User selects BUILT tube
2. User clicks "Edit" button
3. **Warning dialog**: "Editing will remove the solid geometry. Rebuild required after editing."
4. If confirmed:
   - Tube state → DRAWING
   - Solid geometry removed from scene
   - TubeCenterline recreated from stored builderSegments
5. User makes changes
6. User clicks "Finish" → FINISHED state
7. User must "Build" again to regenerate solid

---

## 5. Data Architecture

### 5.1 TubeMember Structure

```cpp
class TubeMember {
    // Identity
    int m_id;
    QString m_name;
    TubeState m_state;  // DRAWING, FINISHED, BUILT, TRIMMED

    // Geometry parameters
    double m_outerDiameter;
    double m_wallThickness;

    // Drawing data (preserved for re-edit)
    std::vector<CenterlineSegment> m_builderSegments;  // Arc samples included

    // Built geometry
    TopoDS_Shape m_solidShape;      // nullptr until BUILT
    TopoDS_Shape m_trimmedShape;    // nullptr until TRIMMED

    // Visualization
    vtkSmartPointer<vtkActor> m_solidActor;
    vtkSmartPointer<vtkActor> m_centerlineActor;
};
```

### 5.2 Recreating TubeCenterline for Re-edit

```cpp
TubeCenterline* TubeMember::createCenterlineForEdit() {
    TubeCenterline* centerline = new TubeCenterline();

    // Rebuild from builderSegments
    for (const auto& segment : m_builderSegments) {
        if (segment.isArc) {
            // Add arc segment with preserved samples
            centerline->addArcFromBuilder(segment);
        } else {
            // Add straight segment
            centerline->addStraightFromBuilder(segment);
        }
    }

    return centerline;
}
```

### 5.3 MultiTubeManager Responsibilities

```cpp
class MultiTubeManager {
    // Tube collection
    std::vector<TubeMember*> m_tubes;
    int m_activeTubeId = -1;  // Currently editing tube

    // Operations
    TubeMember* createTube();
    void deleteTube(int id);
    void duplicateTube(int id);

    // State management
    void setTubeState(int id, TubeState state);
    void startEditing(int id);   // → DRAWING
    void finishEditing(int id);  // → FINISHED
    void buildTube(int id);      // → BUILT
    void buildAllTubes();

    // Visualization
    void updateVisualization();
    void highlightTube(int id);
    void setTubeVisible(int id, bool visible);
};
```

---

## 6. Notch/Coping Feature

### 6.1 Concept

Notch (or coping) is the process of cutting intersecting tubes so they fit together properly. This is essential for welded tube structures.

```
Before Notch:           After Notch:
    │                       │
────┼────              ────╮ ╭────
    │                      └─┘
    │                       │
```

### 6.2 Requirements

- **Must have solid geometry**: Only BUILT or TRIMMED tubes can be notched
- **Boolean operations**: Uses OpenCASCADE BRepAlgoAPI_Cut
- **Preserves main tube**: The "through" tube is preserved, "branch" tube is cut

### 6.3 Notch Workflow

```
1. Build all tubes → BUILT state (solid geometry exists)
2. Detect Nodes → Find all intersection points
3. For each intersection:
   a. Identify main tube (through) and branch tube
   b. Calculate cut shape from main tube surface
   c. Apply Boolean cut to branch tube
4. All intersected tubes → TRIMMED state
```

### 6.4 Implementation Phases

#### Phase 1: Intersection Detection
- Use bounding box pre-filter
- BRepExtrema_DistShapeShape for precise detection
- Store intersection data: tube pairs, intersection regions

#### Phase 2: Notch Calculation
- For each intersection pair:
  - Create cutting tool from main tube surface
  - Extend cutting tool slightly for clean cut
  - Calculate notch curve on branch tube

#### Phase 3: Boolean Operations
```cpp
TopoDS_Shape notchTube(const TopoDS_Shape& branchTube,
                       const TopoDS_Shape& mainTube) {
    // Create offset surface for cutting
    BRepOffsetAPI_MakeOffset offset(mainTube);
    TopoDS_Shape cutter = offset.Shape();

    // Boolean cut
    BRepAlgoAPI_Cut cut(branchTube, cutter);
    return cut.Shape();
}
```

### 6.5 Edge Cases

| Case | Handling |
|------|----------|
| Multiple tubes at one node | Cut each branch tube separately |
| Tube intersects multiple tubes | Apply cuts sequentially |
| T-joint vs Cross-joint | Different cut strategies |
| Tubes at acute angles | Special chamfer handling |

---

## 7. Visualization Components

### 7.1 CenterlineVisualizer Updates

```cpp
// Existing: Single tube visualization
// New: Support for multiple centerlines with different styles

void CenterlineVisualizer::setStyle(CenterlineStyle style) {
    // ACTIVE: Blue, editable points
    // FINISHED: Gray, non-editable
    // SELECTED: Yellow highlight
}

void CenterlineVisualizer::setInteractive(bool interactive) {
    // Enable/disable point dragging
}
```

### 7.2 SolidTubeVisualizer (New)

```cpp
class SolidTubeVisualizer {
    // Manages visualization of BUILT/TRIMMED tubes
    void addTube(int tubeId, const TopoDS_Shape& shape);
    void removeTube(int tubeId);
    void updateTube(int tubeId, const TopoDS_Shape& shape);
    void setHighlight(int tubeId, bool highlight);
    void setVisible(int tubeId, bool visible);
};
```

---

## 8. UI Updates Required

### 8.1 TubeListPanel

- Show tube state with icon/color
- Context menu: Edit, Delete, Duplicate, Build, Properties
- Drag to reorder (optional)
- Multi-select for batch operations

### 8.2 Toolbar

| Button | Action | When Enabled |
|--------|--------|--------------|
| Add Tube | Create new DRAWING tube | Always |
| Finish | Complete current tube | DRAWING tube exists |
| Build All | Build all FINISHED tubes | At least one FINISHED |
| Detect Nodes | Find intersections | At least one BUILT |
| Trim | Apply notches | Intersections detected |
| Export STEP | Export all geometry | At least one BUILT |

### 8.3 Properties Panel

- Show/edit tube name
- Show tube state (read-only)
- Edit diameter/thickness (DRAWING/FINISHED only)
- Show intersection info (BUILT/TRIMMED)

---

## 9. File Format Updates

### 9.1 Project Save Format

```json
{
  "version": "2.0",
  "tubes": [
    {
      "id": 1,
      "name": "Main Hoop",
      "state": "BUILT",
      "outerDiameter": 50.8,
      "wallThickness": 1.65,
      "builderSegments": [
        {
          "type": "STRAIGHT",
          "start": [0, 0, 0],
          "end": [100, 0, 0]
        },
        {
          "type": "ARC",
          "center": [100, 50, 0],
          "radius": 50,
          "startAngle": -90,
          "sweepAngle": 90,
          "arcSamples": [[100,0,0], [107,7,0], ...]
        }
      ]
    }
  ],
  "intersections": [
    {
      "tube1": 1,
      "tube2": 2,
      "point": [150, 200, 0],
      "type": "T_JOINT"
    }
  ]
}
```

---

## 10. Implementation Order

1. **Phase 1: State Management**
   - Add TubeState enum to TubeMember
   - Update MultiTubeManager for state transitions
   - Update TubeListPanel to show states

2. **Phase 2: Multi-Tube Visualization**
   - Different colors for different states
   - Hide/show centerlines based on state
   - Solid visualization for BUILT tubes

3. **Phase 3: Re-edit Support**
   - Store builderSegments in TubeMember
   - Recreate TubeCenterline from builderSegments
   - Handle state transitions on edit

4. **Phase 4: Intersection Detection**
   - Implement node detection algorithm
   - Store intersection data
   - Visualize detected nodes

5. **Phase 5: Notch/Trim**
   - Boolean cut operations
   - Update to TRIMMED state
   - Visualize trimmed geometry

---

## 11. Testing Checklist

- [ ] Create tube, finish, state = FINISHED
- [ ] Create second tube while first is FINISHED
- [ ] Both tubes visible with correct colors
- [ ] Select FINISHED tube, verify highlight
- [ ] Re-edit FINISHED tube, state = DRAWING
- [ ] Finish editing, state = FINISHED
- [ ] Build all, states = BUILT
- [ ] Solid geometry visible
- [ ] Re-edit BUILT tube shows warning
- [ ] After re-edit BUILT, solid removed
- [ ] Rebuild after edit
- [ ] Detect nodes finds intersections
- [ ] Trim applies notches
- [ ] Export STEP includes all tubes
- [ ] Save/Load preserves all states
