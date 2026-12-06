# Auto-Arc Tube Bending - Implementation Plan

## Overview

Kế hoạch thực thi chi tiết cho Auto-Arc Tube Bending Workflow. Document này chia nhỏ công việc thành các tasks cụ thể, có thể track được.

**Reference:** [AutoArcTubeWorkflow.md](AutoArcTubeWorkflow.md)

---

## Important: Module Separation

### Roll Cage Tube Drawing (Auto-Arc) - THIS PLAN
- **Purpose:** Vẽ tube trên mesh surface với auto-arc insertion
- **Workflow:** Pick points → auto-detect angle → auto-insert arc
- **Location:** `src/core/tube/`, `src/viewer/CenterlineVisualizer.cpp`
- **Use case:** Roll cage design, tube fitting on 3D mesh

### Segment Drawing (Multi-Bend) - SEPARATE MODULE (DO NOT MODIFY)
- **Purpose:** Vẽ tube từ điểm tọa độ tự do trong không gian 3D
- **Workflow:** Manual point placement → manual bend insertion
- **Location:** `src/viewer/SegmentManager.cpp`, `src/viewer/SegmentDrawingWidget.cpp`
- **Use case:** Free-form tube design, general tube routing
- **Status:** ✅ COMPLETE - Giữ nguyên, không thay đổi

**Note:** Hai module này độc lập, có thể reuse algorithm từ SegmentManager nhưng KHÔNG sửa đổi SegmentManager.

---

## Architecture Diagram

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                              APPLICATION LAYER                               │
├─────────────────────────────────────────────────────────────────────────────┤
│                                                                               │
│  ┌─────────────────────────┐         ┌─────────────────────────────────────┐ │
│  │    Roll Cage Module     │         │    Segment Drawing Module           │ │
│  │    (THIS PLAN)          │         │    (DO NOT MODIFY)                  │ │
│  ├─────────────────────────┤         ├─────────────────────────────────────┤ │
│  │ • RollCageDock          │         │ • SegmentDrawingWidget              │ │
│  │ • TubeListPanel         │         │ • SegmentManager                    │ │
│  │ • RollCageProject       │         │ • SegmentVisualizer                 │ │
│  └──────────┬──────────────┘         └──────────────────────────────────────┘ │
│             │                                                                 │
│             ▼                                                                 │
│  ┌─────────────────────────────────────────────────────────────────────────┐ │
│  │                         CORE TUBE LAYER                                  │ │
│  ├─────────────────────────────────────────────────────────────────────────┤ │
│  │                                                                          │ │
│  │  ┌─────────────────┐  ┌─────────────────┐  ┌─────────────────────────┐  │ │
│  │  │ TubeCenterline  │  │ TubeArcInserter │  │ TubeValidator           │  │ │
│  │  │ (existing)      │  │ (NEW)           │  │ (NEW)                   │  │ │
│  │  │                 │  │                 │  │                         │  │ │
│  │  │ • points[]      │  │ • calculateArc  │  │ • validateBendRadius    │  │ │
│  │  │ • segments[]    │  │ • calculateAngle│  │ • validateTangentLength │  │ │
│  │  │ • autoArcMode   │◄─┤ • validateFit   │  │ • validateTube          │  │ │
│  │  │ • bendRadius    │  │                 │  │                         │  │ │
│  │  └─────────────────┘  └─────────────────┘  └─────────────────────────┘  │ │
│  │                                                                          │ │
│  │  ┌─────────────────────────────────────────────────────────────────────┐│ │
│  │  │                    CenterlineSegment (updated)                      ││ │
│  │  │  • type: STRAIGHT | ARC                                             ││ │
│  │  │  • arcRadius, arcAngle, arcCenter, arcSamples[]                     ││ │
│  │  └─────────────────────────────────────────────────────────────────────┘│ │
│  └─────────────────────────────────────────────────────────────────────────┘ │
│                                                                               │
│             ▼                                                                 │
│  ┌─────────────────────────────────────────────────────────────────────────┐ │
│  │                         VISUALIZATION LAYER                              │ │
│  ├─────────────────────────────────────────────────────────────────────────┤ │
│  │                                                                          │ │
│  │  ┌─────────────────────┐  ┌─────────────────────┐  ┌──────────────────┐ │ │
│  │  │ CenterlineVisualizer│  │TubePreviewVisualizer│  │PointDragInteract │ │ │
│  │  │ (existing - modify) │  │ (NEW)               │  │ (existing-modify)│ │ │
│  │  │                     │  │                     │  │                  │ │ │
│  │  │ • renderPoints()    │  │ • vtkTubeFilter     │  │ • TANGENT drag   │ │ │
│  │  │ • renderSegments()  │  │ • transparent tube  │  │ • constrained    │ │ │
│  │  │ • renderArcs() ◄────┤  │ • real-time update  │  │   movement       │ │ │
│  │  └─────────────────────┘  └─────────────────────┘  └──────────────────┘ │ │
│  │                                                                          │ │
│  └─────────────────────────────────────────────────────────────────────────┘ │
│                                                                               │
│             ▼                                                                 │
│  ┌─────────────────────────────────────────────────────────────────────────┐ │
│  │                         EXPORT LAYER                                     │ │
│  ├─────────────────────────────────────────────────────────────────────────┤ │
│  │  ┌─────────────────┐  ┌─────────────────┐  ┌─────────────────────────┐  │ │
│  │  │ LRAExporter     │  │ TubeBuilder     │  │ STEPExporter            │  │ │
│  │  │ (NEW)           │  │ (existing-mod)  │  │ (existing)              │  │ │
│  │  │                 │  │                 │  │                         │  │ │
│  │  │ • L-R-A format  │  │ • arc geometry  │  │ • STEP with arcs        │  │ │
│  │  │ • springback    │  │ • G¹ continuity │  │                         │  │ │
│  │  └─────────────────┘  └─────────────────┘  └─────────────────────────┘  │ │
│  └─────────────────────────────────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────────────────────────────┘
```

---

## Algorithm Reuse Strategy

### From SegmentManager (Reference Only - DO NOT MODIFY)

SegmentManager đã có sẵn các algorithm có thể **tham khảo** (không copy trực tiếp):

| SegmentManager Method | Reuse in TubeArcInserter |
|-----------------------|--------------------------|
| `createTangentArcFromPoints()` | **Reference** cho `calculateFilletArc()` |
| Bend plane calculation | **Reference** cho 3D non-coplanar handling |
| Coplanarity projection | **Reference** nếu cần xử lý 3D paths |

### Why Create New TubeArcInserter Instead of Reusing?

1. **Different data structures:** SegmentManager dùng `SegmentPoint`, TubeCenterline dùng `TubeCenterlinePoint`
2. **Different workflow:** SegmentManager là manual, TubeCenterline cần auto-detection
3. **Tighter integration:** TubeArcInserter sẽ integrate trực tiếp với TubeCenterline
4. **Cleaner code:** Avoid coupling between two independent modules

### Code Reference Pattern

```cpp
// TubeArcInserter.cpp
// Reference: SegmentManager::createTangentArcFromPoints() for algorithm

ArcResult TubeArcInserter::calculateFilletArc(...) {
    // Algorithm inspired by SegmentManager but adapted for TubeCenterline
    // Key differences:
    // - Input: gp_Pnt instead of SegmentPoint
    // - Output: ArcResult with sample points instead of SegmentArc
    // - Auto-triggered instead of manual
}
```

---

## Phase 1: Core Algorithm & Data Structures

### 1.1 TubeArcInserter Class
**Location:** `src/core/tube/TubeArcInserter.h/.cpp`

**Tasks:**
- [ ] **1.1.1** Tạo file `TubeArcInserter.h` với struct `ArcResult`
- [ ] **1.1.2** Implement `calculateAngleDegrees(p0, p1, p2)` - tính góc giữa 3 điểm
- [ ] **1.1.3** Implement `calculateFilletArc(p0, p1, p2, radius)` - Angle Bisector Method
- [ ] **1.1.4** Implement `validateArcFit(arc, len1, len2)` - check arc có fit không
- [ ] **1.1.5** Add to CMakeLists.txt

**Code skeleton:**
```cpp
// src/core/tube/TubeArcInserter.h
#pragma once
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>
#include <vector>

class TubeArcInserter {
public:
    struct ArcResult {
        gp_Pnt tangent1;           // T1 - start of arc
        gp_Pnt tangent2;           // T2 - end of arc
        gp_Pnt center;             // Arc center
        gp_Pnt midpoint;           // Arc midpoint (for visualization)
        double radius;             // CLR
        double bendAngle;          // Góc uốn (degrees)
        std::vector<gp_Pnt> samplePoints;  // Sampled points for VTK
        bool valid = false;
    };

    static double calculateAngleDegrees(
        const gp_Pnt& p0, const gp_Pnt& p1, const gp_Pnt& p2);

    static ArcResult calculateFilletArc(
        const gp_Pnt& p0, const gp_Pnt& p1, const gp_Pnt& p2,
        double radius, int numSamples = 16);

    static bool validateArcFit(
        const ArcResult& arc, double segLen1, double segLen2);
};
```

**Dependencies:** OpenCascade (gp_Pnt, gp_Vec, GC_MakeArcOfCircle)

---

### 1.2 Update TubeCenterline Class
**Location:** `src/core/tube/TubeCenterline.h/.cpp`

**Tasks:**
- [ ] **1.2.1** Add `m_autoArcEnabled` flag (default: true)
- [ ] **1.2.2** Add `m_angleThreshold` (default: 10.0 degrees)
- [ ] **1.2.3** Add `setAutoArcEnabled(bool)` / `isAutoArcEnabled()`
- [ ] **1.2.4** Add `setAngleThreshold(double)` / `angleThreshold()`
- [ ] **1.2.5** Modify `fixCurrentFlexiblePoint()` để call auto-arc logic
- [ ] **1.2.6** Add `shouldAutoInsertArc(int junctionIdx)` - check điều kiện
- [ ] **1.2.7** Add `insertAutomaticArc(int junctionIdx)` - thực hiện insert

**Key modification in fixCurrentFlexiblePoint():**
```cpp
bool TubeCenterline::fixCurrentFlexiblePoint(bool autoCreateNext) {
    // ... existing fix logic ...

    if (autoCreateNext && !m_isComplete) {
        // Create new flexible point
        // ...

        // === NEW: Auto-Arc Detection ===
        if (m_autoArcEnabled && shouldAutoInsertArc(fixedIdx)) {
            insertAutomaticArc(fixedIdx);
        }
    }

    emit centerlineChanged();
    return true;
}
```

---

### 1.3 Update CenterlineSegment Structure
**Location:** `src/core/tube/CenterlineSegment.h` (hoặc trong TubeCenterline.h)

**Tasks:**
- [ ] **1.3.1** Add `SegmentType` enum: `{ STRAIGHT, ARC }`
- [ ] **1.3.2** Add arc-specific fields to CenterlineSegment:
  ```cpp
  SegmentType type = STRAIGHT;
  double arcRadius = 0.0;
  double arcAngle = 0.0;           // degrees
  gp_Pnt arcCenter;
  std::vector<gp_Pnt> arcSamples;  // For visualization
  ```
- [ ] **1.3.3** Update serialization (nếu có save/load)

---

## Phase 2: Visualization Updates

### 2.1 CenterlineVisualizer - Arc Rendering
**Location:** `src/viewer/CenterlineVisualizer.cpp`

**Tasks:**
- [ ] **2.1.1** Modify `updateSegmentsData()` để render arc segments
- [ ] **2.1.2** Add arc color (distinct from straight lines)
- [ ] **2.1.3** Sample arc points thay vì chỉ dùng start/end

**Key modification:**
```cpp
void CenterlineVisualizer::updateSegmentsData() {
    // ...
    for (const CenterlineSegment& seg : segments) {
        if (seg.type == SegmentType::STRAIGHT) {
            // Existing straight line logic
            newLines->InsertNextCell(2);
            newLines->InsertCellPoint(seg.startPointIdx);
            newLines->InsertCellPoint(seg.endPointIdx);
        } else if (seg.type == SegmentType::ARC) {
            // NEW: Arc rendering with sample points
            for (size_t i = 0; i < seg.arcSamples.size() - 1; i++) {
                vtkIdType p1 = newPoints->InsertNextPoint(...);
                vtkIdType p2 = newPoints->InsertNextPoint(...);
                newLines->InsertNextCell(2);
                newLines->InsertCellPoint(p1);
                newLines->InsertCellPoint(p2);
            }
        }
    }
}
```

---

### 2.2 Tube Preview (vtkTubeFilter)
**Location:** `src/viewer/TubePreviewVisualizer.h/.cpp` (NEW FILE)

**Tasks:**
- [ ] **2.2.1** Create `TubePreviewVisualizer` class
- [ ] **2.2.2** Setup vtkTubeFilter pipeline
- [ ] **2.2.3** Implement `updateFromCenterline(TubeCenterline*)`
- [ ] **2.2.4** Add transparency support (opacity = 0.3)
- [ ] **2.2.5** Integrate with VTKViewerWidget

**Class skeleton:**
```cpp
// src/viewer/TubePreviewVisualizer.h
class TubePreviewVisualizer : public QObject {
    Q_OBJECT
public:
    explicit TubePreviewVisualizer(QObject* parent = nullptr);

    void setRenderer(vtkRenderer* renderer);
    void setCenterline(TubeCenterline* centerline);
    void setTubeDiameter(double diameter);
    void setVisible(bool visible);
    void update();

private:
    vtkSmartPointer<vtkPoints> m_points;
    vtkSmartPointer<vtkPolyData> m_polydata;
    vtkSmartPointer<vtkTubeFilter> m_tubeFilter;
    vtkSmartPointer<vtkActor> m_tubeActor;
    // ...
};
```

---

### 2.3 TANGENT Point Visualization
**Location:** `src/viewer/CenterlineVisualizer.cpp`

**Tasks:**
- [ ] **2.3.1** Verify TANGENT points render with orange color
- [ ] **2.3.2** Add visual indicator for constrained axis (optional: small line showing constraint direction)

---

## Phase 3: Interaction Updates

### 3.1 PointDragInteractorStyle - TANGENT Constrained Drag
**Location:** `src/viewer/PointDragInteractorStyle.cpp`

**Tasks:**
- [ ] **3.1.1** Modify `OnMouseMove()` để detect TANGENT point drag
- [ ] **3.1.2** Implement constrained projection onto line
- [ ] **3.1.3** Call `recalculateArc()` sau khi drag
- [ ] **3.1.4** Update tube preview real-time

**Key modification:**
```cpp
void PointDragInteractorStyle::OnMouseMove() {
    if (m_dragging && m_dragPointIndex >= 0 && m_centerline) {
        const TubeCenterlinePoint* pt = m_centerline->getPoint(m_dragPointIndex);

        if (pt->state == PointState::TANGENT) {
            // Constrained drag along line
            gp_Pnt projected = projectOntoConstraintLine(newPos, pt);
            m_centerline->moveTangentPoint(m_dragPointIndex, projected);

            // Recalculate connected arc
            m_centerline->recalculateArcFromTangent(m_dragPointIndex);
        } else {
            // Existing free drag logic
            m_centerline->movePoint(m_dragPointIndex, newPos);
        }
    }
}
```

---

### 3.2 TubeCenterline - TANGENT Point Movement
**Location:** `src/core/tube/TubeCenterline.cpp`

**Tasks:**
- [ ] **3.2.1** Add `moveTangentPoint(int idx, gp_Pnt newPos)` - constrained move
- [ ] **3.2.2** Add `recalculateArcFromTangent(int tangentIdx)` - recalc arc khi drag
- [ ] **3.2.3** Update connected segments after arc recalculation

---

## Phase 4: UI Integration

### 4.1 RollCageDock - Properties Panel
**Location:** `src/ui/RollCageDock.cpp`

**Tasks:**
- [ ] **4.1.1** Add "Bend Radius" QDoubleSpinBox (default: 75mm)
- [ ] **4.1.2** Add "Auto-Arc" QCheckBox (default: checked)
- [ ] **4.1.3** Add "Min Angle" QSpinBox (default: 10 degrees)
- [ ] **4.1.4** Connect signals to TubeCenterline

**UI Layout:**
```
┌─────────────────────────────────┐
│ Tube Properties                 │
├─────────────────────────────────┤
│ Diameter:    [50.0 ▼] mm        │
│ Bend Radius: [75.0 ▼] mm        │
│ Wall Thick:  [2.0  ▼] mm        │
├─────────────────────────────────┤
│ [✓] Auto-Arc Mode               │
│ Min Angle:   [10   ▼] degrees   │
└─────────────────────────────────┘
```

---

### 4.2 TubeListPanel - Status Display
**Location:** `src/ui/TubeListPanel.cpp`

**Tasks:**
- [ ] **4.2.1** Update status icons để show arc count
- [ ] **4.2.2** Format: `[B] Tube_001 (3 bends)`

---

## Phase 5: Manufacturing Validation

### 5.1 TubeValidator Class
**Location:** `src/core/tube/TubeValidator.h/.cpp` (NEW FILE)

**Tasks:**
- [ ] **5.1.1** Create `TubeValidator` class
- [ ] **5.1.2** Implement `validateBendRadius(radius, tubeOD)` - min CLR check
- [ ] **5.1.3** Implement `validateTangentLength(len, tubeOD)` - min straight check
- [ ] **5.1.4** Implement `validateTube(TubeCenterline*)` - full validation
- [ ] **5.1.5** Return `ValidationResult` with warnings/errors

**Class skeleton:**
```cpp
class TubeValidator {
public:
    struct ValidationResult {
        bool valid = true;
        std::vector<QString> warnings;
        std::vector<QString> errors;
    };

    static ValidationResult validateTube(
        const TubeCenterline* tube,
        double tubeOD,
        double minCLRMultiplier = 2.0,
        double minTangentMultiplier = 2.0
    );
};
```

---

### 5.2 Validation UI Feedback
**Location:** `src/ui/RollCageDock.cpp`

**Tasks:**
- [ ] **5.2.1** Show warning icons next to invalid bends
- [ ] **5.2.2** Add validation status panel
- [ ] **5.2.3** Highlight invalid segments in red

---

## Phase 6: Export & Finalization

### 6.1 LRA Export
**Location:** `src/core/export/LRAExporter.h/.cpp` (NEW or existing)

**Tasks:**
- [ ] **6.1.1** Implement `exportToLRA(TubeCenterline*, QString path)`
- [ ] **6.1.2** Calculate straight lengths
- [ ] **6.1.3** Calculate bend angles
- [ ] **6.1.4** Calculate rotation angles between bends
- [ ] **6.1.5** Add springback compensation option

**Output format:**
```
Tube: Main_Tube_001
Diameter: 50.0 mm

L: 150.0
R: 0.0
A: 45.0

L: 200.0
R: 90.0
A: 90.0

L: 100.0
```

---

### 6.2 STEP Export with Arcs
**Location:** `src/core/occt/TubeBuilder.cpp`

**Tasks:**
- [ ] **6.2.1** Modify `buildTubeShape()` để handle arc segments
- [ ] **6.2.2** Use `GC_MakeArcOfCircle` cho arc geometry
- [ ] **6.2.3** Ensure G¹ continuity at junctions
- [ ] **6.2.4** Test with `BRepOffsetAPI_MakePipe`

---

## Phase 7: Testing & Polish

### 7.1 Unit Tests
**Location:** `tests/` (if exists)

**Tasks:**
- [ ] **7.1.1** Test `TubeArcInserter::calculateAngleDegrees()`
- [ ] **7.1.2** Test `TubeArcInserter::calculateFilletArc()` với various angles
- [ ] **7.1.3** Test `TubeValidator` với edge cases
- [ ] **7.1.4** Test arc fit validation

---

### 7.2 Integration Tests
**Tasks:**
- [ ] **7.2.1** Test complete workflow: pick → fix → auto-arc → finish
- [ ] **7.2.2** Test TANGENT drag và arc recalculation
- [ ] **7.2.3** Test undo/redo với auto-arc
- [ ] **7.2.4** Test export to LRA và STEP

---

### 7.3 Edge Case Handling
**Tasks:**
- [ ] **7.3.1** Handle angle < 5° (skip arc)
- [ ] **7.3.2** Handle angle > 150° (warning)
- [ ] **7.3.3** Handle arc không fit (suggest smaller radius)
- [ ] **7.3.4** Handle consecutive bends too close
- [ ] **7.3.5** Handle 3D non-coplanar paths

---

## Implementation Order (Recommended)

### Sprint 1: Core Algorithm
1. **1.1** TubeArcInserter class
2. **1.2.1-1.2.4** TubeCenterline flags/settings
3. **1.3** CenterlineSegment updates

### Sprint 2: Auto-Arc Integration
4. **1.2.5-1.2.7** Auto-arc logic in fixCurrentFlexiblePoint()
5. **2.1** CenterlineVisualizer arc rendering
6. **4.1** UI controls (Bend Radius, Auto-Arc checkbox)

### Sprint 3: TANGENT Drag
7. **3.1** PointDragInteractorStyle constrained drag
8. **3.2** TubeCenterline TANGENT movement
9. **2.2** Tube preview visualization

### Sprint 4: Validation & Export
10. **5.1** TubeValidator class
11. **5.2** Validation UI
12. **6.1** LRA export

### Sprint 5: Polish
13. **6.2** STEP export with arcs
14. **7.x** Testing và edge cases

---

## File Changes Summary

### New Files
| File | Description |
|------|-------------|
| `src/core/tube/TubeArcInserter.h/.cpp` | Arc calculation algorithm |
| `src/core/tube/TubeValidator.h/.cpp` | Manufacturing validation |
| `src/viewer/TubePreviewVisualizer.h/.cpp` | Tube preview rendering |

### Modified Files
| File | Changes |
|------|---------|
| `src/core/tube/TubeCenterline.h/.cpp` | Auto-arc flags, methods |
| `src/core/tube/CenterlinePoint.h` | (minimal - TANGENT already exists) |
| `src/viewer/CenterlineVisualizer.cpp` | Arc segment rendering |
| `src/viewer/PointDragInteractorStyle.cpp` | TANGENT constrained drag |
| `src/ui/RollCageDock.cpp` | Bend radius UI controls |
| `CMakeLists.txt` | Add new files |

---

## Success Criteria

### Minimum Viable Product (MVP)
- [ ] Pick points → auto-create arcs when angle > threshold
- [ ] Arc rendered correctly in viewer
- [ ] Bend radius configurable via UI
- [ ] Basic validation (min radius)

### Full Feature Set
- [ ] TANGENT points draggable along constraint lines
- [ ] Tube preview visualization
- [ ] Manufacturing validation with warnings
- [ ] LRA export
- [ ] STEP export with proper arc geometry
- [ ] Undo/redo support

---

## Risks & Mitigations

| Risk | Impact | Mitigation |
|------|--------|------------|
| OpenCascade GC_MakeArcOfCircle fails | High | Fallback to manual arc calculation |
| VTK performance with many arc samples | Medium | Limit samples, use LOD |
| Non-coplanar paths cause issues | Medium | Project to local bend plane |
| Undo/redo complexity | Medium | Use compound commands |

---

## References

- [AutoArcTubeWorkflow.md](AutoArcTubeWorkflow.md) - Workflow specification
- [TangentArcAlgorithm.md](TangentArcAlgorithm.md) - Math documentation
- `src/viewer/SegmentManager.cpp` - Existing arc algorithm reference
