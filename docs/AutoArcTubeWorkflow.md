# Auto-Arc Tube Bending Workflow

## Overview

Workflow tự động hóa việc tạo tube với arc (bend) transitions. Thay vì user phải tạo thủ công các điểm TANGENT và arc, hệ thống sẽ tự động detect góc giữa 2 đoạn thẳng và tạo arc với radius cho trước.

---

## Input Parameters

| Parameter | Description | Default |
|-----------|-------------|---------|
| **Tube Diameter** | Đường kính ống | 50mm |
| **Bend Radius (CLR)** | Bán kính uốn tâm (Center Line Radius) | 75mm |
| **Min Bend Angle** | Góc tối thiểu để trigger auto-arc | 10° |
| **Max Bend Angle** | Góc tối đa cho phép | 170° |

---

## Workflow Steps

### Step 1: Setup
```
User nhập Tube Diameter và Bend Radius trước khi bắt đầu
```

### Step 2: Pick First Point (ANCHOR)
```
User click trên mesh
    ↓
Tạo P1 (ANCHOR) - điểm cố định đầu tiên
    ↓
Auto-tạo P2 (FLEXIBLE) - offset 100mm theo hướng camera/normal
    ↓
Hiển thị:
  - Centerline: P1 ──────── P2
  - Transparent tube preview (straight)
```

**Visual:**
```
    🔴 ─────────────────── 🟢
    P1 (ANCHOR)           P2 (FLEXIBLE)

    [=========TUBE PREVIEW=========]
```

### Step 3: User Drags P2 (FLEXIBLE)
```
User kéo P2 đến vị trí mong muốn
    ↓
Tube preview cập nhật real-time
    ↓
Khi hài lòng, nhấn Space/Enter để fix
```

### Step 4: Fix Point → Auto-Arc Detection
```
User nhấn Space/Enter
    ↓
P2 chuyển thành FIXED
    ↓
Auto-tạo P3 (FLEXIBLE) - offset theo hướng P1→P2
    ↓
Tính góc giữa vector (P0→P1) và (P1→P2)
    ↓
IF góc > MIN_BEND_ANGLE (10°):
    → Trigger Auto-Arc Creation
ELSE:
    → Giữ nguyên straight line
```

### Step 5: Auto-Arc Creation (khi góc > threshold)
```
Khi detect góc đủ lớn:
    ↓
Tính toán tangent arc:
  - T1 = tangent point trên line 1
  - T2 = tangent point trên line 2
  - Arc center và midpoint
    ↓
Tạo 2 điểm TANGENT (T1, T2)
    ↓
Tạo arc segment nối T1-T2
    ↓
Hiển thị:
  - Line 1: P0 ──── T1
  - Arc: T1 ╭──╮ T2
  - Line 2: T2 ──── P2 ──── P3
```

**Visual:**
```
    🔴 ─────── 🟠        🟠 ─────── 🔵 ─────── 🟢
    P0        T1   ARC   T2        P1(FIXED)  P2(FLEX)
              ╲    ╭─╮    ╱
               ╲  │ M │  ╱
                ╲ ╰─╯ ╱
                 ╲   ╱
                  ╲ ╱
                   C (arc center)
```

### Step 6: Adjust Arc (Optional)
```
User có thể:
  - Drag T1 dọc theo line P0→PI (constrained)
  - Drag T2 dọc theo line PI→P2 (constrained)
    ↓
Mỗi lần drag:
  - Arc tự recalculate
  - Radius giữ nguyên (CLR cố định)
  - Tube preview cập nhật
```

### Step 7: Continue Drawing
```
Repeat từ Step 3:
  - User drag P3 (FLEXIBLE)
  - Nhấn Space/Enter để fix
  - Auto-detect góc và tạo arc nếu cần
  - Tạo P4 (FLEXIBLE) mới
  - ...
```

### Step 8: Finish
```
User nhấn 'F' hoặc click Finish button
    ↓
Remove điểm FLEXIBLE cuối (nếu chưa dùng)
    ↓
Finalize tube geometry
    ↓
Export ready (LRA format)
```

---

## Point States

| State | Color | Description | Draggable |
|-------|-------|-------------|-----------|
| ANCHOR | 🔴 Red | Điểm gốc, cố định | No |
| FIXED | 🔵 Blue | Đã confirm, cố định | No |
| FLEXIBLE | 🟢 Green | Đang edit, tự do di chuyển | Yes (free) |
| TANGENT | 🟠 Orange | Arc endpoint, constrained | Yes (along line) |

---

## Segment Types

| Type | Description | Visual |
|------|-------------|--------|
| LINE | Đoạn thẳng giữa 2 points | ────── |
| ARC | Cung tròn với radius cố định | ╭──╮ |

---

## Auto-Arc Algorithm

### Trigger Conditions
```cpp
bool shouldAutoInsertArc() {
    // Cần ít nhất 3 points: P(n-1), P(n), P(n+1)
    if (pointCount < 3) return false;

    // Tính góc giữa 2 vectors
    gp_Vec v1(P[n-1], P[n]);
    gp_Vec v2(P[n], P[n+1]);
    double angle = v1.Angle(v2);  // radians
    double bendAngle = M_PI - angle;  // góc uốn thực tế

    // Trigger nếu góc trong khoảng cho phép
    return (bendAngle > MIN_BEND_ANGLE &&
            bendAngle < MAX_BEND_ANGLE);
}
```

### Arc Calculation (Line-Arc-Line Algorithm)
```cpp
// Input: P0, PI (junction), P1, Radius R

// Step 1: Direction vectors
gp_Vec d1 = Normalize(PI - P0);  // Line 1 direction
gp_Vec d2 = Normalize(P1 - PI);  // Line 2 direction

// Step 2: Bend angle
double alpha = acos(d1.Dot(d2));
double bendAngle = M_PI - alpha;

// Step 3: Tangent distance
double T = R * tan(bendAngle / 2);

// Step 4: Tangent points
gp_Pnt T1 = PI - d1 * T;  // Arc start
gp_Pnt T2 = PI + d2 * T;  // Arc end

// Step 5: Arc center
gp_Vec bendAxis = d1.Crossed(d2).Normalized();
gp_Vec toCenter = d1.Crossed(bendAxis).Normalized();
gp_Pnt C = T1 + toCenter * R;

// Step 6: Arc midpoint
gp_Vec PI_dir = (PI - C).Normalized();
gp_Pnt M = C + PI_dir * R;
```

### Validation
```cpp
bool validateArcFit(double radius) {
    // Arc phải fit trong 2 line segments
    double len1 = P0.Distance(PI);
    double len2 = PI.Distance(P1);
    double T = R * tan(bendAngle / 2);

    // Tangent distance không được vượt quá chiều dài line
    return (T < len1 && T < len2);
}
```

---

## Constrained TANGENT Drag

Khi user drag điểm TANGENT:

```cpp
void dragTangentPoint(int tangentIdx, gp_Pnt newPos) {
    // Get constraint line
    int segmentIdx = point[tangentIdx].constrainedToSegment;
    gp_Pnt lineStart = segments[segmentIdx].startPoint;
    gp_Pnt lineEnd = segments[segmentIdx].endPoint;

    // Project newPos onto line
    gp_Vec lineDir = (lineEnd - lineStart).Normalized();
    gp_Vec toPoint = newPos - lineStart;
    double projDist = toPoint.Dot(lineDir);

    // Clamp to valid range
    double lineLen = lineStart.Distance(lineEnd);
    projDist = clamp(projDist, minT, lineLen - margin);

    // Update position
    point[tangentIdx].position = lineStart + lineDir * projDist;
    point[tangentIdx].parameterOnLine = projDist / lineLen;

    // Recalculate arc with FIXED radius
    recalculateArc(arcIdx, m_bendRadius);
}
```

---

## UI Components

### Properties Panel
```
┌─────────────────────────────────┐
│ Tube Properties                 │
├─────────────────────────────────┤
│ Diameter:    [50.0] mm          │
│ Bend Radius: [75.0] mm (CLR)    │
│ Wall Thick:  [2.0 ] mm          │
├─────────────────────────────────┤
│ [✓] Auto-Arc Mode               │
│ Min Angle:   [10  ] degrees     │
├─────────────────────────────────┤
│ [Pick] [Finish] [Cancel]        │
└─────────────────────────────────┘
```

### Keyboard Shortcuts
| Key | Action |
|-----|--------|
| Space/Enter | Fix current FLEXIBLE point |
| F | Finish tube drawing |
| Escape | Cancel / Deselect |
| Delete | Remove selected point |
| B | Manual trigger arc at selected junction |

---

## Tube Preview Visualization

### Straight Section
```cpp
// Transparent cylinder along centerline
vtkTubeFilter with:
  - Radius = tubeDiameter / 2
  - NumberOfSides = 24
  - Opacity = 0.3
  - Color = Blue
```

### Arc Section
```cpp
// Torus section (partial donut)
vtkParametricTorus or custom arc sweep:
  - Ring radius = bendRadius
  - Cross-section radius = tubeDiameter / 2
  - Start/End angles from T1 to T2
  - Opacity = 0.3
  - Color = Orange
```

---

## Edge Cases

### 1. Arc Không Fit
```
Khi T > line length:
  → Show warning dialog
  → Suggest max radius: R_max = len * tan(angle/2)
  → Options: [Reduce Radius] [Move Points] [Skip Arc]
```

### 2. Góc Quá Nhỏ (< 10°)
```
Không tạo arc → treat as straight line
```

### 3. Góc Quá Lớn (> 170°)
```
Warning: Extreme bend angle
  → May cause tube kinking
  → Suggest: Break into 2 smaller bends
```

### 4. Consecutive Bends
```
Mỗi arc có bend plane riêng
  → Tự động tính rotation giữa các planes
  → Cần đủ straight length giữa 2 bends (min CLR distance)
```

---

## Data Export (LRA Format)

Sau khi finish, export tube data:

```
Tube: Main_Tube_001
Diameter: 50.0 mm
Wall: 2.0 mm

Segment 1: STRAIGHT
  Length: 150.0 mm

Segment 2: BEND
  Radius: 75.0 mm
  Angle: 45.0 degrees
  Rotation: 0.0 degrees

Segment 3: STRAIGHT
  Length: 200.0 mm

Segment 4: BEND
  Radius: 75.0 mm
  Angle: 90.0 degrees
  Rotation: 90.0 degrees

Segment 5: STRAIGHT
  Length: 100.0 mm
```

---

## Implementation Phases

### Phase 1: Core Logic
- [ ] Implement `shouldAutoInsertArc()`
- [ ] Implement `insertAutomaticArc()` using existing SegmentManager algorithm
- [ ] Hook into `fixCurrentFlexiblePoint()`

### Phase 2: TANGENT Drag
- [ ] Convert junction points to TANGENT after arc creation
- [ ] Implement constrained drag along line
- [ ] Real-time arc recalculation

### Phase 3: Tube Preview
- [ ] Add transparent tube visualization for straight sections
- [ ] Add arc/torus visualization for bends
- [ ] Real-time preview updates

### Phase 4: UI
- [ ] Add Bend Radius input to properties panel
- [ ] Add Auto-Arc toggle checkbox
- [ ] Validation warnings and dialogs

### Phase 5: Export
- [ ] LRA format export
- [ ] STEP file with proper arc geometry
- [ ] G¹ continuity validation

---

## Comparison: Old vs New Workflow

### Old (Manual) Workflow
```
1. Pick point → drag FLEXIBLE → fix
2. Repeat until done
3. Switch to Phase 2
4. Double-click to add TANGENT points
5. Select 2 TANGENT points
6. Click "Arc" button
7. Manually adjust
8. Repeat for each bend
```
**Problems:** Many clicks, error-prone, slow

### New (Auto-Arc) Workflow
```
1. Set bend radius once
2. Pick point → drag FLEXIBLE → fix
3. System auto-detects bends and creates arcs
4. Optionally adjust TANGENT positions
5. Repeat until done
6. Finish
```
**Benefits:** Fewer clicks, automatic, faster, consistent radius

---

## Research Findings (Internet)

### Professional Software Approaches

| Software | Auto-Arc Method | Notes |
|----------|-----------------|-------|
| **BendTech PRO** | Radius-based auto-insertion | Pick points → auto-detect bends |
| **SolidWorks Routing** | Auto Route with fillets | Sketch centerline → auto-fillet corners |
| **Inventor Tube & Pipe** | Manual fillet command | 3D sketch → Apply fillet → Route |
| **BendCAD** | Threshold-based (5-15°) | Industry standard approach |

**Key Insight:** Professional software không dùng realtime filleting mà pre-calculate bends sau khi user hoàn thành point picking.

---

## Optimal Algorithm: Angle Bisector Method

### Why This Method?
- Phổ biến nhất trong CAD software
- Đảm bảo tangent continuity (G¹)
- Tính toán đơn giản, ổn định số học
- Dễ implement với OpenCascade

### Complete Formula

```
Given:
- Two lines L1, L2 intersecting at point PI
- Angle α between lines (from dot product)
- Desired fillet radius R

Calculate:
1. Tangent distance from intersection:
   d = R / tan(α/2)

2. Center of arc (on angle bisector):
   Distance from PI: R / sin(α/2)

3. Tangent points:
   T1 = PI - d × direction(L1)
   T2 = PI + d × direction(L2)

4. Arc center:
   C = PI + (R/sin(α/2)) × bisector_direction
```

### Alternative: Offset Line Method
```
1. Create offset lines parallel to L1, L2 at distance R
2. Find intersection of offset lines = arc center
3. Project center perpendicular to original lines = tangent points
```

---

## OpenCascade Implementation Options

### Option A: GC_MakeArcOfCircle (Recommended)
```cpp
#include <GC_MakeArcOfCircle.hxx>

// Create arc tangent to vector V at point P1, passing through P2
gp_Pnt P1(x1, y1, z1);        // Start tangent point
gp_Vec V(vx, vy, vz);         // Tangent direction at P1
gp_Pnt P2(x2, y2, z2);        // End tangent point

GC_MakeArcOfCircle arcMaker(P1, V, P2);
if (arcMaker.IsDone()) {
    Handle(Geom_TrimmedCurve) arc = arcMaker.Value();

    // Sample arc for VTK visualization
    double uMin = arc->FirstParameter();
    double uMax = arc->LastParameter();
    for (int i = 0; i <= 16; i++) {
        double u = uMin + (uMax - uMin) * i / 16;
        gp_Pnt p = arc->Value(u);
        // Add to VTK points...
    }
}
```

### Option B: ChFi2d_FilletAPI (Wire level)
```cpp
#include <ChFi2d.hxx>

TopoDS_Edge edge1, edge2;  // Two connected edges
Standard_Real radius = 10.0;

// Create fillet between edges
TopoDS_Edge filletEdge = ChFi2d::FilletEdge(edge1, edge2, radius);
```

### Option C: BRepFilletAPI_MakeFillet (Solid level)
- Quá heavy cho simple arc insertion
- Chỉ dùng khi cần fillet toàn bộ solid

**Recommendation:** Dùng **GC_MakeArcOfCircle** với custom algorithm để có full control.

---

## VTK Real-time Visualization

### vtkTubeFilter Pattern
```cpp
#include <vtkTubeFilter.h>

// Create polyline for centerline
vtkSmartPointer<vtkPoints> points = vtkSmartPointer<vtkPoints>::New();
// Add straight + arc sample points...

vtkSmartPointer<vtkCellArray> lines = vtkSmartPointer<vtkCellArray>::New();
// Connect points into polyline...

vtkSmartPointer<vtkPolyData> polydata = vtkSmartPointer<vtkPolyData>::New();
polydata->SetPoints(points);
polydata->SetLines(lines);

// Create tube
vtkSmartPointer<vtkTubeFilter> tubeFilter = vtkSmartPointer<vtkTubeFilter>::New();
tubeFilter->SetInputData(polydata);
tubeFilter->SetRadius(tubeDiameter / 2.0);
tubeFilter->SetNumberOfSides(16);  // 8-16 for preview, 24-32 for final
tubeFilter->Update();
```

### Real-time Update Pattern
```cpp
void updateTubePreview() {
    // Modify points
    points->SetPoint(modifiedIndex, newX, newY, newZ);

    // Trigger pipeline update
    points->Modified();
    polydata->Modified();

    // Render
    renderWindow->Render();
}
```

### Performance Tips
- Reuse VTK objects (không recreate pipeline)
- Dùng `NumberOfSides(8-16)` cho preview, tăng cho final render
- Chỉ call `Modified()` trên changed objects
- Consider LOD cho complex assemblies

---

## Manufacturing Constraints

### Minimum Bend Radius Rules

| Application | CLR (Centerline Radius) |
|-------------|-------------------------|
| Aerospace/Hydraulic | 3× to 4× OD |
| Automotive Exhaust | 1.5× to 2.5× OD |
| Structural Tubing | 3× to 5× OD |
| **General Rule** | **2× to 3× OD** |

```cpp
bool validateBendRadius(double bendRadius, double tubeOD) {
    double minCLR = 2.0 * tubeOD;  // Configurable
    if (bendRadius < minCLR) {
        showWarning("Bend radius too small: " + to_string(bendRadius) +
                    " < minimum " + to_string(minCLR));
        return false;
    }
    return true;
}
```

### Minimum Tangent Length Between Bends
- **Between bends:** 2× to 3× tube OD
- **At tube ends:** 2× to 6× OD (depends on tooling)
- **Purpose:** Clamping clearance, prevent slippage

```cpp
bool validateTangentLength(double tangentLength, double tubeOD) {
    double minTangent = 2.0 * tubeOD;
    if (tangentLength < minTangent) {
        showWarning("Insufficient straight length between bends");
        return false;
    }
    return true;
}
```

### Springback Compensation
- Material elastic recovery after bending
- Requires overbending by 1-5 degrees
- Depends on: material, wall thickness, bend radius

```cpp
double calculateMachineAngle(double designAngle, double springbackFactor) {
    // Store both "design angle" and "machine angle"
    return designAngle * (1.0 + springbackFactor);
}
```

---

## Complete Implementation Example

### TubeArcInserter Class

```cpp
// TubeArcInserter.h
#pragma once
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <vector>
#include <cmath>

class TubeArcInserter {
public:
    struct ArcResult {
        gp_Pnt tangent1;
        gp_Pnt tangent2;
        gp_Pnt center;
        double radius;
        std::vector<gp_Pnt> arcPoints;
        bool valid = false;
    };

    // Calculate angle between three points (degrees)
    static double calculateAngleDegrees(
        const gp_Pnt& p0, const gp_Pnt& p1, const gp_Pnt& p2
    ) {
        gp_Vec v1(p0, p1);
        gp_Vec v2(p1, p2);
        v1.Normalize();
        v2.Normalize();

        double cosAngle = v1.Dot(v2);
        cosAngle = std::max(-1.0, std::min(1.0, cosAngle));

        return std::acos(cosAngle) * 180.0 / M_PI;
    }

    // Main function: calculate fillet arc
    static ArcResult calculateFilletArc(
        const gp_Pnt& p0,      // Start of first segment
        const gp_Pnt& p1,      // Intersection point
        const gp_Pnt& p2,      // End of second segment
        double radius,         // Desired arc radius
        int numArcPoints = 16  // Points to sample
    ) {
        ArcResult result;
        result.radius = radius;

        // 1. Direction vectors
        gp_Vec v1(p0, p1);
        gp_Vec v2(p1, p2);
        v1.Normalize();
        v2.Normalize();

        // 2. Calculate angle
        double cosAngle = v1.Dot(v2);
        cosAngle = std::max(-1.0, std::min(1.0, cosAngle));
        double angle = std::acos(cosAngle);

        // Check if angle too small
        if (angle < 0.01) {  // ~0.57 degrees
            return result;  // No arc needed
        }

        // 3. Tangent distance
        double d = radius / std::tan(angle / 2.0);

        // 4. Tangent points
        result.tangent1 = gp_Pnt(
            p1.X() - d * v1.X(),
            p1.Y() - d * v1.Y(),
            p1.Z() - d * v1.Z()
        );
        result.tangent2 = gp_Pnt(
            p1.X() + d * v2.X(),
            p1.Y() + d * v2.Y(),
            p1.Z() + d * v2.Z()
        );

        // 5. Arc center (on angle bisector)
        gp_Vec bisector = v1;
        bisector.Add(v2);
        bisector.Normalize();

        double offset = radius / std::sin(angle / 2.0);
        result.center = gp_Pnt(
            p1.X() + offset * bisector.X(),
            p1.Y() + offset * bisector.Y(),
            p1.Z() + offset * bisector.Z()
        );

        // 6. Create arc using OpenCascade
        GC_MakeArcOfCircle arcMaker(result.tangent1, v1, result.tangent2);

        if (!arcMaker.IsDone()) {
            return result;
        }

        Handle(Geom_TrimmedCurve) arc = arcMaker.Value();

        // 7. Sample arc points
        double uMin = arc->FirstParameter();
        double uMax = arc->LastParameter();

        for (int i = 0; i <= numArcPoints; i++) {
            double u = uMin + (uMax - uMin) * i / numArcPoints;
            result.arcPoints.push_back(arc->Value(u));
        }

        result.valid = true;
        return result;
    }
};
```

### Usage in Point Picking Handler

```cpp
void onPointFixed(const gp_Pnt& newFixedPoint) {
    points.push_back(newFixedPoint);

    if (points.size() >= 3) {
        int n = points.size();

        // Check angle between last three points
        double angle = TubeArcInserter::calculateAngleDegrees(
            points[n-3], points[n-2], points[n-1]
        );

        if (angle > angleThreshold) {  // e.g., 10 degrees
            auto arc = TubeArcInserter::calculateFilletArc(
                points[n-3],
                points[n-2],
                points[n-1],
                bendRadius
            );

            if (arc.valid) {
                // Validate manufacturing constraints
                if (validateBendRadius(arc.radius, tubeOD)) {
                    insertArc(n-2, arc);
                    updateVisualization();
                }
            }
        }
    }
}
```

---

## Edge Cases & Warnings

### 1. Very Small Angles (< 5°)
- Arc may become numerically unstable
- Treat as straight line
- Manufacturing tolerance may make arc meaningless

### 2. Very Large Angles (> 150°)
- Nearly U-turn bends
- May require special tooling
- Check tube bending machine capabilities

### 3. Arc Calculation Failures
- Always check `arcMaker.IsDone()` before using result
- Fallback: keep sharp corner, show warning to user

### 4. 3D Non-Coplanar Cases
- Typically paths are planar or near-planar
- For truly 3D scattered points, project to local bend plane
- Calculate rotation between consecutive bend planes

### 5. Consecutive Bends Too Close
```cpp
double tangentLength = arc1.tangent2.Distance(arc2.tangent1);
if (tangentLength < 2.0 * tubeOD) {
    showWarning("Insufficient straight length between bends");
}
```

### 6. Performance with Many Points
- 16 sample points × 50 bends = 800 points
- VTK handles this well
- Update only modified section during drag, not entire tube

---

## Undo/Redo Pattern

### Command Pattern (Recommended)
```cpp
class InsertBendCommand : public Command {
    int segmentIndex;
    std::vector<Point> originalPoints;
    ArcResult insertedArc;

public:
    void execute() override {
        // Store original geometry
        // Insert arc at segment
    }

    void undo() override {
        // Remove arc, restore straight segment
    }
};

// Usage
commandStack.push(new InsertBendCommand(segmentIndex, arc));
commandStack.execute();

// Undo
commandStack.undo();
```

### Memento Pattern (Alternative)
```cpp
class TubeMemento {
    std::vector<Segment> segments;  // Complete state snapshot

public:
    void save(TubeModel* model);
    void restore(TubeModel* model);
};
```

**Recommendation:** Command pattern cho granular operations, Memento cho full state snapshots.

---

## References

- `src/viewer/SegmentManager.cpp` - Existing tangent arc algorithm
- `docs/TangentArcAlgorithm.md` - Mathematical documentation
- `documentation/05_TubeBuilder_OCCT.md` - OpenCascade integration
- Industry: BendTech PRO, SolidWorks Routing, Inventor Tube & Pipe

### External Resources
- [VTK vtkTubeFilter Documentation](https://vtk.org/doc/nightly/html/classvtkTubeFilter.html)
- [OpenCascade ChFi2d Documentation](https://dev.opencascade.org/doc/overview/html/occt_user_guides__modeling_algos.html)
- [pythonocc-demos GitHub](https://github.com/tpaviot/pythonocc-demos)
- [Command Pattern - Wikipedia](https://en.wikipedia.org/wiki/Command_pattern)
