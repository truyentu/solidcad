# Tube Drawing Algorithm - Research Brief

## Core Problem Statement

**Bài toán cốt lõi**: Vẽ ống (tube) theo centerline với fillet arc tại các góc.

```
User draws centerline:
    P0 -------- P1 -------- P2

System generates tube with smooth arc at corner:
    P0 ════ T1 ⌒ T2 ════ P2
           (arc)

    ════ = tube surface (swept circle)
```

---

## 1. WORKFLOW NGƯỜI DÙNG

### 1.1 Tube được tạo ngay từ 2 điểm đầu tiên

```
Step 1: User clicks on mesh → Create P0 (ANCHOR point)
        P0•

Step 2: System auto-creates FLEXIBLE point → TUBE PREVIEW APPEARS
        P0•═══════════○
        ↑             ↑
        ANCHOR        FLEXIBLE (draggable)

        🔹 Tube đã được render từ lúc này (vtkTubeFilter)

Step 3: User drags FLEXIBLE point → Tube preview updates real-time
        P0•═══════════════════○
                              ↑ (user dragging)

Step 4: User presses SPACE → Fix point, create new FLEXIBLE
        P0•═══════════•P1═══════════○
        ↑             ↑              ↑
        ANCHOR        FIXED          FLEXIBLE

        🔹 Tube vẫn là đường thẳng (chưa có arc)

Step 5: User drags and presses SPACE again
        P0•═══════•P1═══════•P2═══════○

        🔹 System detects angle at P1
        🔹 If angle > threshold → Insert ARC at P1

        Result with arc:
        P0•═══T1⌒T2═══•P2═══════○
              (arc)
```

### 1.2 Tube Rendering Pipeline (Current)

```
Centerline Points
       ↓
vtkPoints + vtkPolyLine
       ↓
vtkTubeFilter (radius = tubeRadius)
       ↓
vtkPolyDataMapper
       ↓
vtkActor (semi-transparent)
       ↓
Render
```

**Vấn đề**: vtkTubeFilter chỉ tạo tube dọc theo polyline thẳng.
Khi có arc, cần thay đoạn P0-P1-P2 bằng P0-T1-[arc samples]-T2-P2.

---

## 2. BÀI TOÁN HÌNH HỌC

### Input
- **P0**: Điểm trước (previous point)
- **P1**: Điểm góc/junction (corner point)
- **P2**: Điểm sau (next point)
- **R**: Bán kính arc mong muốn (fillet radius)

### Output cần tìm
- **T1**: Tangent point trên đoạn P0-P1 (arc bắt đầu)
- **T2**: Tangent point trên đoạn P1-P2 (arc kết thúc)
- **C**: Tâm của arc
- **Arc points**: Các điểm sample trên arc để vẽ

### Điều kiện ràng buộc
- Arc phải **tiếp xúc** (tangent) với cả 2 đường thẳng
- Arc phải có bán kính = R
- Arc nằm trong mặt phẳng chứa P0, P1, P2

---

## 3. THUẬT TOÁN HIỆN TẠI (Angle Bisector Method)

### Ý tưởng
Tâm arc nằm trên đường phân giác của góc tại P1, cách P1 một khoảng sao cho arc có bán kính R và tiếp xúc với 2 đường.

### Pseudocode

```
function calculateFilletArc(P0, P1, P2, R):

    // 1. Tính vector hướng từ P1 đến P0 và P2
    v1 = normalize(P0 - P1)  // hướng về P0
    v2 = normalize(P2 - P1)  // hướng về P2

    // 2. Tính góc giữa 2 đường (interior angle)
    cosAngle = dot(v1, v2)
    angle = acos(cosAngle)  // góc tại P1 (radians)

    // 3. Tính khoảng cách từ P1 đến tangent points
    //    Công thức: d = R / tan(angle/2)
    halfAngle = angle / 2
    tangentDistance = R / tan(halfAngle)

    // 4. Tìm tangent points
    T1 = P1 + tangentDistance * v1  // trên đoạn P1→P0
    T2 = P1 + tangentDistance * v2  // trên đoạn P1→P2

    // 5. Tính khoảng cách từ P1 đến tâm arc
    //    Công thức: c = R / sin(angle/2)
    centerDistance = R / sin(halfAngle)

    // 6. Tìm hướng phân giác (bisector)
    bisector = normalize(v1 + v2)

    // 7. Tâm arc
    C = P1 + centerDistance * bisector

    // 8. Tính arc normal (vuông góc mặt phẳng arc)
    arcNormal = normalize(cross(v1, v2))

    // 9. Sample các điểm trên arc từ T1 đến T2
    arcPoints = sampleArc(C, T1, T2, arcNormal, numSamples)

    return {T1, T2, C, arcNormal, arcPoints}
```

### Minh họa hình học

```
                    P0
                    |
                    | (segment 1)
                    |
                    T1 ← tangent point 1
                   /
                  /  ← arc (radius R)
                 /
                C ← arc center (trên đường phân giác)
                 \
                  \
                   \
                    T2 ← tangent point 2
                    |
                    | (segment 2)
                    |
                    P2

Khoảng cách P1→T1 = P1→T2 = R / tan(angle/2)
Khoảng cách P1→C = R / sin(angle/2)
```

---

## 4. VẤN ĐỀ VỚI THUẬT TOÁN HIỆN TẠI

### 4.1 Các edge cases chưa xử lý tốt

| Case | Mô tả | Vấn đề |
|------|-------|--------|
| **Góc gần 180°** | P0, P1, P2 gần thẳng hàng | `tan(angle/2)` rất lớn → tangentDistance vô cùng |
| **Góc gần 0°** | P0, P1, P2 gập lại | Arc không đủ chỗ |
| **Segment quá ngắn** | P0-P1 hoặc P1-P2 ngắn | tangentDistance > segment length |
| **3 điểm thẳng hàng** | angle = 180° | Division by zero, không có arc |
| **Bán kính quá lớn** | R lớn hơn không gian cho phép | Arc tràn qua điểm kế tiếp |

### 4.2 Validation hiện tại

```cpp
// Check 1: Góc quá nhỏ (gần thẳng hàng)
if (interiorAngle > 175.0) {
    return error("Segments nearly collinear");
}

// Check 2: Góc quá lớn (gập lại)
if (interiorAngle < 10.0) {
    return error("Bend exceeds 170 degrees");
}

// Check 3: Arc có vừa segment không
if (tangentDistance > segmentLength * 0.95) {
    return error("Arc too large for segment");
}
```

### 4.3 Vấn đề với nhiều bends liên tiếp

```
P0 ---- P1 ---- P2 ---- P3
        arc1    arc2

Nếu arc1 và arc2 chồng lấn (tangent points giao nhau)?
→ Hiện tại chưa xử lý case này
```

---

## 5. CÂU HỎI NGHIÊN CỨU

### 5.1 Thuật toán thay thế?

1. **Bézier curve** thay vì circular arc?
   - Ưu: Linh hoạt hơn, dễ điều khiển
   - Nhược: Không phải arc thực sự (manufacturing khác)

2. **Biarc (2 arcs liên tiếp)** cho G2 continuity?
   - Ưu: Mượt hơn single arc
   - Nhược: Phức tạp hơn

3. **Clothoid/Euler spiral** cho transition mượt hơn?
   - Ưu: Curvature liên tục
   - Nhược: Không phải circular arc

### 5.2 Xử lý edge cases

1. **Automatic radius adjustment**: Nếu R quá lớn, tự động giảm R?
2. **Minimum tangent length**: Đảm bảo còn đủ đoạn thẳng sau arc?
3. **Consecutive bends**: Thuật toán merge/adjust nhiều arcs gần nhau?

### 5.3 Real-time preview

1. **Incremental update**: Chỉ tính lại arc bị ảnh hưởng?
2. **LOD (Level of Detail)**: Ít sample points khi dragging, nhiều hơn khi confirm?

---

## 6. CODE HIỆN TẠI

### File: `src/core/tube/TubeArcInserter.cpp`

```cpp
TubeArcInserter::ArcResult TubeArcInserter::calculateFilletArc(
    const gp_Pnt& p0,
    const gp_Pnt& p1,
    const gp_Pnt& p2,
    double radius,
    int numSamples)
{
    ArcResult result;
    result.radius = radius;
    result.valid = false;

    // Validate radius
    if (radius <= 0) {
        result.errorMessage = "Invalid radius";
        return result;
    }

    // Calculate vectors from junction
    gp_Vec v1(p1, p0);  // Direction towards p0
    gp_Vec v2(p1, p2);  // Direction towards p2

    double len1 = v1.Magnitude();
    double len2 = v2.Magnitude();

    if (len1 < EPSILON || len2 < EPSILON) {
        result.errorMessage = "Degenerate segments";
        return result;
    }

    // Calculate interior angle
    double interiorAngle = calculateAngleDegrees(p0, p1, p2);
    result.bendAngle = 180.0 - interiorAngle;

    // Edge case checks
    if (interiorAngle > 175.0) {
        result.errorMessage = "Segments nearly collinear";
        return result;
    }
    if (interiorAngle < 10.0) {
        result.errorMessage = "Bend too sharp";
        return result;
    }

    // === Core Algorithm ===
    double halfAngleRad = (interiorAngle / 2.0) * DEG_TO_RAD;

    // Tangent distance: d = R / tan(α/2)
    double tangentDist = radius / tan(halfAngleRad);
    result.tangentDistance = tangentDist;

    // Check fit
    if (tangentDist > len1 * 0.95 || tangentDist > len2 * 0.95) {
        result.errorMessage = "Arc too large";
        return result;
    }

    // Calculate tangent points
    gp_Vec dir1 = v1.Normalized();
    gp_Vec dir2 = v2.Normalized();

    result.tangent1 = gp_Pnt(
        p1.X() + tangentDist * dir1.X(),
        p1.Y() + tangentDist * dir1.Y(),
        p1.Z() + tangentDist * dir1.Z()
    );

    result.tangent2 = gp_Pnt(
        p1.X() + tangentDist * dir2.X(),
        p1.Y() + tangentDist * dir2.Y(),
        p1.Z() + tangentDist * dir2.Z()
    );

    // Calculate arc center
    double centerDist = radius / sin(halfAngleRad);
    gp_Dir bisector = calculateBisector(dir1, dir2);

    result.center = gp_Pnt(
        p1.X() + centerDist * bisector.X(),
        p1.Y() + centerDist * bisector.Y(),
        p1.Z() + centerDist * bisector.Z()
    );

    // Arc normal
    gp_Vec cross = v1.Crossed(v2);
    result.normal = (cross.Magnitude() < EPSILON)
        ? gp_Dir(0, 0, 1)
        : gp_Dir(cross);

    // Sample arc points
    result.samplePoints = sampleArcPoints(
        result.center, result.tangent1, result.tangent2,
        result.normal, numSamples
    );

    result.valid = true;
    return result;
}
```

---

## 7. KẾT QUẢ MONG ĐỢI TỪ RESEARCH

### 7.1 Thuật toán tối ưu
- Pseudocode hoặc công thức toán học rõ ràng
- Xử lý tất cả edge cases
- Complexity analysis

### 7.2 Xử lý consecutive bends
- Thuật toán detect và resolve overlapping arcs
- Auto-adjust radius khi cần

### 7.3 Smooth centerline
- G1 continuity (tangent) - hiện có
- G2 continuity (curvature) - có cần không? Làm sao?

### 7.4 Performance
- Có thể tính arc incrementally không?
- Caching strategy?

---

## 8. VISUAL SUMMARY

### 8.1 Arc Calculation

```
INPUT:                          OUTPUT:

   P0                             P0
   |                              |
   |  segment 1                   |  line segment
   |                              |
   P1 ← junction point            T1 ← arc starts here
    \                            /
     \  segment 2               /  arc (radius R)
      \                        /
       P2                     T2 ← arc ends here
                               \
                                \  line segment
                                 \
                                  P2

Algorithm finds: T1, T2, Center, and samples arc between T1-T2
```

### 8.2 Tube Rendering với Arc

```
BEFORE (no arc):                 AFTER (with arc):

Centerline:                      Centerline:
P0 -------- P1 -------- P2       P0 --- T1 ⌒ T2 --- P2

vtkTubeFilter input:             vtkTubeFilter input:
[P0, P1, P2]                     [P0, T1, arc_sample_1, arc_sample_2, ..., T2, P2]

Tube result:                     Tube result:
Sharp corner at P1               Smooth bend following arc
```

### 8.3 Toàn bộ flow khi user vẽ

```
User Action          Data Change                    Visual Update
───────────────────────────────────────────────────────────────────
Click mesh      →    addAnchorPoint(P0)        →    Point P0 appears
                     + auto FLEXIBLE point          + Tube P0→FLEX appears

Drag mouse      →    movePoint(FLEX, pos)      →    Tube stretches real-time

Press SPACE     →    fixCurrentFlexiblePoint() →    P1 fixed
                     + new FLEXIBLE                 + Tube extends
                     + check angle at P0            (no arc yet, only 2 fixed)

Drag + SPACE    →    fix P2                    →    Check angle at P1
                     + shouldAutoInsertArc(P1)      If angle > 15°:
                                                    - Calculate arc at P1
                                                    - Replace P1 with T1-arc-T2
                                                    - Tube now has smooth bend

Press F         →    finish()                  →    Final tube geometry
```

---

## 9. IMPLEMENTATION NOTES

### 9.1 Current Tube Preview (TubePreviewManager)

```cpp
// Uses VTK's built-in tube filter
vtkTubeFilter* tubeFilter;
tubeFilter->SetInputData(centerlinePolyData);  // polyline of points
tubeFilter->SetRadius(tubeRadius);
tubeFilter->SetNumberOfSides(20);              // smoothness
tubeFilter->CappingOn();                       // close ends
```

**Limitation**: vtkTubeFilter creates sharp corners at junction points.
**Need**: Replace junction point with arc samples before feeding to TubeFilter.

### 9.2 Integration Point for Arc

```cpp
// In rebuildSegments() or when preparing data for TubeFilter:

std::vector<gp_Pnt> buildTubePath() {
    std::vector<gp_Pnt> path;

    for (int i = 0; i < points.size(); i++) {
        if (points[i].hasBend && i > 0 && i < points.size()-1) {
            // This point has arc - insert arc samples instead
            ArcResult arc = calculateFilletArc(
                points[i-1].position,
                points[i].position,
                points[i+1].position,
                points[i].bendRadius
            );

            // Add T1
            path.push_back(arc.tangent1);

            // Add arc samples (skip first and last - they are T1, T2)
            for (int j = 1; j < arc.samplePoints.size() - 1; j++) {
                path.push_back(arc.samplePoints[j]);
            }

            // Add T2
            path.push_back(arc.tangent2);

        } else if (!points[i].hasBend) {
            // Regular point - add directly
            path.push_back(points[i].position);
        }
        // Skip if hasBend but at boundary (i==0 or i==last)
    }

    return path;
}
```

---

*Focus: Thuật toán tạo fillet arc + Tube rendering với arc*
*Workflow: Click → Drag → Space → Arc auto-inserted → Tube preview updated*
*Last updated: 2026-01-14*
