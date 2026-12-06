# Plan: Option B - Build STEP từ Segments trực tiếp

## Mục tiêu

Đảm bảo **WYSIWYG** (What You See Is What You Get): Solid geometry export ra STEP file phải khớp chính xác với preview trên màn hình.

## Vấn đề hiện tại

### Workflow hiện tại

```
┌─────────────────┐    toPointVector()    ┌─────────────────────┐
│ TubeCenterline  │ ──────────────────► │ TubeMember          │
│                 │    (polyline only)    │ .centerlinePoints   │
│ - points[]      │                       │ .bendRadii (EMPTY!) │
│ - segments[]    │                       └─────────┬───────────┘
│   - arcSamples  │                                 │
│   - arcRadius   │                                 ▼
│   - arcCenter   │                       ┌─────────────────────┐
└─────────────────┘                       │ TubeBuilder         │
                                          │ .addNode()          │
                                          │ .buildCenterline()  │◄── Tính lại arc
                                          │ .buildSolidPipe()   │
                                          └─────────────────────┘
```

### Vấn đề chi tiết

| # | Vấn đề | Hậu quả |
|---|--------|---------|
| 1 | `toPointVector()` chỉ trả về polyline (gồm arc samples) | Mất thông tin arc geometry (radius, center, angle) |
| 2 | `bendRadii` KHÔNG được transfer từ TubeCenterline | `buildCenterline()` dùng default radius |
| 3 | Arc được tính 2 lần: `rebuildSegments()` và `buildCenterline()` | Kết quả có thể khác nhau |
| 4 | Preview dùng arc samples, Solid dùng arc tính lại | **KHÔNG WYSIWYG** |

### Code references

**Transfer points (mất bendRadii):**
```cpp
// RollCageDock.cpp:861
tube->centerlinePoints = m_activeCenterline->toPointVector();
// bendRadii KHÔNG được set!
```

**Build dùng empty bendRadii:**
```cpp
// RollCageProject.cpp:377
double radius = (i < tube->bendRadii.size()) ? tube->bendRadii[i] : 0;
// bendRadii.size() == 0 → radius = 0 cho tất cả points!
```

---

## Giải pháp: Option B

### Workflow mới

```
┌─────────────────┐   toBuilderSegments()   ┌─────────────────────┐
│ TubeCenterline  │ ─────────────────────► │ TubeMember          │
│                 │   (Line + Arc data)     │ .builderSegments    │
│ - points[]      │                         └─────────┬───────────┘
│ - segments[]    │                                   │
│   - arcSamples  │                                   ▼
│   - arcRadius   │                         ┌─────────────────────┐
│   - arcCenter   │                         │ TubeBuilder         │
└─────────────────┘                         │ .buildSolidPipe     │
                                            │  FromSegments()     │◄── Dùng arc có sẵn
                                            └─────────────────────┘
```

### Lợi ích

| # | Lợi ích | Mô tả |
|---|---------|-------|
| 1 | **WYSIWYG** | Solid khớp 100% với preview |
| 2 | **Single calculation** | Arc chỉ tính 1 lần trong `rebuildSegments()` |
| 3 | **Future-proof** | Sẵn sàng cho Phase 2 với TANGENT points |
| 4 | **Backward compatible** | Fallback về PI points nếu segments empty |

---

## Chi tiết Implementation

### Struct Naming Conflict

Hiện có 2 struct cùng tên `CenterlineSegment`:

| File | Namespace | Mục đích |
|------|-----------|----------|
| `TubeBuilder.h:56-69` | Global | OCCT build (p1, p2, p3, center, radius) |
| `CenterlinePoint.h:92-143` | Global | Interactive drawing (startPointIdx, endPointIdx, arcSamples) |

**Giải pháp:** Rename struct trong `CenterlinePoint.h`:
- `CenterlineSegment` → `DrawingSegment`
- `CenterlineSegmentType` → `DrawingSegmentType`

---

## Task 1: Rename struct trong CenterlinePoint.h

### File: `src/core/tube/CenterlinePoint.h`

**Thay đổi:**

```cpp
// Line 80-86: Rename enum
enum class DrawingSegmentType {  // WAS: CenterlineSegmentType
    LINE,
    ARC
};

// Line 92-143: Rename struct
struct DrawingSegment {  // WAS: CenterlineSegment
    DrawingSegmentType type = DrawingSegmentType::LINE;
    int startPointIdx = -1;
    int endPointIdx = -1;
    bool confirmed = false;

    // Arc Data
    double arcRadius = 0.0;
    gp_Pnt arcCenter;
    double arcAngle = 0.0;
    gp_Pnt arcNormal;
    double arcLength = 0.0;
    double tangentDistance = 0.0;
    std::vector<gp_Pnt> arcSamples;

    // Constructors - update type references
    DrawingSegment()
        : type(DrawingSegmentType::LINE)
        // ... rest same
    {}

    DrawingSegment(int start, int end, DrawingSegmentType t = DrawingSegmentType::LINE)
        : type(t)
        // ... rest same
    {}

    // Rule of Five - same
};
```

### Files cần update references:

| File | Thay đổi |
|------|----------|
| `TubeCenterline.h` | `std::vector<DrawingSegment> m_segments` |
| `TubeCenterline.cpp` | Tất cả references đến `CenterlineSegment` và `CenterlineSegmentType` |

---

## Task 2: Thêm method toBuilderSegments()

### File: `src/core/tube/TubeCenterline.h`

**Thêm include:**
```cpp
// Forward declaration for TubeBuilder's CenterlineSegment
struct CenterlineSegment;  // From TubeBuilder.h
```

**Thêm method declaration (sau toPointVector()):**
```cpp
// === Export to TubeBuilder format ===

/**
 * @brief Export to gp_Pnt vector (for legacy compatibility)
 */
std::vector<gp_Pnt> toPointVector() const;

/**
 * @brief Export to TubeBuilder segment format (for WYSIWYG solid generation)
 *
 * Converts internal DrawingSegment format to TubeBuilder's CenterlineSegment format.
 * This ensures the solid geometry matches exactly what is shown in preview.
 *
 * Output format:
 * - LINE segments: p1 = start, p2 = end
 * - ARC segments: p1 = T1 (tangent start), p2 = mid point, p3 = T2 (tangent end)
 *
 * @return Vector of CenterlineSegment for buildSolidPipeFromSegments()
 */
std::vector<CenterlineSegment> toBuilderSegments() const;
```

### File: `src/core/tube/TubeCenterline.cpp`

**Thêm include:**
```cpp
#include "TubeBuilder.h"  // For CenterlineSegment (builder format)
```

**Thêm implementation:**
```cpp
std::vector<CenterlineSegment> TubeCenterline::toBuilderSegments() const
{
    std::vector<CenterlineSegment> result;

    if (m_points.size() < 2) {
        return result;
    }

    // Algorithm:
    // 1. For each DrawingSegment in m_segments:
    //    - If segment has arcSamples (bend at start junction):
    //      - Add LINE from previous end to T1
    //      - Add ARC from T1 through mid to T2
    //    - Add LINE from current position to next junction or end
    //
    // Key insight: arcSamples are stored in the segment AFTER the junction point
    // Example: 3 points P0, P1, P2 with bend at P1
    //   - m_segments[0]: P0 → P1, no arc (first segment)
    //   - m_segments[1]: P1 → P2, has arcSamples (bend at P1)
    //   - arcSamples[0] = T1 (on segment 0), arcSamples[last] = T2 (on segment 1)

    gp_Pnt currentPos = m_points[0].position;  // Start from first point

    for (size_t i = 0; i < m_segments.size(); ++i) {
        const DrawingSegment& seg = m_segments[i];

        // Safety check
        if (seg.endPointIdx < 0 || seg.endPointIdx >= static_cast<int>(m_points.size())) {
            continue;
        }

        const gp_Pnt& endPos = m_points[seg.endPointIdx].position;

        // Check if this segment has arc at its start (junction point)
        if (!seg.arcSamples.empty() && seg.arcSamples.size() >= 3) {
            // === Arc exists at junction ===

            gp_Pnt t1 = seg.arcSamples.front();  // Tangent point 1
            gp_Pnt t2 = seg.arcSamples.back();   // Tangent point 2

            // 1. LINE: from currentPos to T1
            if (currentPos.Distance(t1) > 1e-6) {
                CenterlineSegment lineSeg;
                lineSeg.type = CenterlineSegmentType::Line;
                lineSeg.p1 = currentPos;
                lineSeg.p2 = t1;
                result.push_back(lineSeg);
            }

            // 2. ARC: from T1 through mid to T2
            CenterlineSegment arcSeg;
            arcSeg.type = CenterlineSegmentType::Arc;
            arcSeg.p1 = t1;
            arcSeg.p3 = t2;

            // Mid point for GC_MakeArcOfCircle (use middle sample)
            size_t midIdx = seg.arcSamples.size() / 2;
            arcSeg.p2 = seg.arcSamples[midIdx];

            // Arc parameters
            arcSeg.center = seg.arcCenter;
            arcSeg.radius = seg.arcRadius;
            arcSeg.normal = gp_Dir(
                seg.arcNormal.X(),
                seg.arcNormal.Y(),
                seg.arcNormal.Z()
            );

            result.push_back(arcSeg);

            // Update current position to T2
            currentPos = t2;
        }

        // === LINE to end point ===
        // Check if next segment has arc (then line ends at T1 of next arc)
        gp_Pnt lineEnd = endPos;

        if (i + 1 < m_segments.size()) {
            const DrawingSegment& nextSeg = m_segments[i + 1];
            if (!nextSeg.arcSamples.empty() && nextSeg.arcSamples.size() >= 3) {
                // Next segment has arc, line ends at T1
                lineEnd = nextSeg.arcSamples.front();
            }
        }

        // Add line segment if not degenerate
        if (currentPos.Distance(lineEnd) > 1e-6) {
            CenterlineSegment lineSeg;
            lineSeg.type = CenterlineSegmentType::Line;
            lineSeg.p1 = currentPos;
            lineSeg.p2 = lineEnd;
            result.push_back(lineSeg);
        }

        // Update current position
        currentPos = lineEnd;
    }

    return result;
}
```

---

## Task 3: Thêm builderSegments vào TubeMember

### File: `src/core/occt/RollCageProject.h`

**Thêm include (nếu chưa có):**
```cpp
#include "TubeBuilder.h"  // For CenterlineSegment
```

**Thêm field vào struct TubeMember (sau centerlinePoints):**
```cpp
struct TubeMember {
    // ... existing fields ...

    // Geometry - centerline definition
    std::vector<gp_Pnt> centerlinePoints;     // PI points (legacy)
    std::vector<double> bendRadii;            // Bend radius at each PI (legacy)
    std::vector<CenterlineSegment> builderSegments;  // NEW: segments for WYSIWYG build

    // ... rest of struct ...
};
```

---

## Task 4: Update onFinishDrawingTube()

### File: `src/ui/RollCageDock.cpp`

**Thêm include (nếu chưa có):**
```cpp
#include "TubeBuilder.h"  // For CenterlineSegment
```

**Sửa function onFinishDrawingTube() (line ~858-865):**
```cpp
void RollCageDock::onFinishDrawingTube()
{
    if (!m_activeCenterline || !m_project || m_selectedTubeId < 0) {
        return;
    }

    // Finish the centerline (fixes last flexible point) - only if not already complete
    if (!m_activeCenterline->isComplete()) {
        m_activeCenterline->finish();
    }

    // Transfer points AND segments to the tube
    TubeMember* tube = m_project->getTube(m_selectedTubeId);
    if (tube) {
        // Legacy: polyline for compatibility
        tube->centerlinePoints = m_activeCenterline->toPointVector();

        // NEW: segments for WYSIWYG solid generation
        tube->builderSegments = m_activeCenterline->toBuilderSegments();

        tube->isBuilt = false;
        tube->isTrimmed = false;

        qDebug() << "onFinishDrawingTube: transferred"
                 << tube->centerlinePoints.size() << "points,"
                 << tube->builderSegments.size() << "segments";

        emit m_project->tubeModified(m_selectedTubeId);
    }

    // ... rest of function unchanged ...
}
```

---

## Task 5: Update buildTube() để prefer segments

### File: `src/core/occt/RollCageProject.cpp`

**Sửa function buildTube() (line 354-428):**
```cpp
bool RollCageProject::buildTube(int tubeId)
{
    TubeMember* tube = getTube(tubeId);
    if (!tube) {
        m_lastError = QString("Tube ID %1 not found").arg(tubeId);
        emit errorOccurred(m_lastError);
        return false;
    }

    // Configure builder
    m_tubeBuilder->setOuterDiameter(tube->outerDiameter);
    m_tubeBuilder->setWallThickness(tube->wallThickness);

    bool buildSuccess = false;

    // === OPTION B: Prefer segments if available (WYSIWYG) ===
    if (!tube->builderSegments.empty()) {
        qDebug() << "buildTube: using" << tube->builderSegments.size()
                 << "segments (WYSIWYG mode)";

        buildSuccess = m_tubeBuilder->buildSolidPipeFromSegments(tube->builderSegments);

        if (!buildSuccess) {
            m_lastError = QString("Failed to build solid from segments for '%1': %2")
                .arg(tube->name)
                .arg(QString::fromStdString(m_tubeBuilder->lastError()));
            emit errorOccurred(m_lastError);
            return false;
        }
    }
    // === FALLBACK: Use PI points (legacy/compatibility) ===
    else if (tube->centerlinePoints.size() >= 2) {
        qDebug() << "buildTube: using" << tube->centerlinePoints.size()
                 << "PI points (legacy mode)";

        m_tubeBuilder->clearNodes();

        for (size_t i = 0; i < tube->centerlinePoints.size(); ++i) {
            const gp_Pnt& pt = tube->centerlinePoints[i];
            double radius = (i < tube->bendRadii.size()) ? tube->bendRadii[i] : 0;

            // Endpoints have no bend
            if (i == 0 || i == tube->centerlinePoints.size() - 1) {
                radius = 0;
            }

            m_tubeBuilder->addNode(pt.X(), pt.Y(), pt.Z(), radius);
        }

        if (!m_tubeBuilder->buildCenterline()) {
            m_lastError = QString("Failed to build centerline for '%1': %2")
                .arg(tube->name)
                .arg(QString::fromStdString(m_tubeBuilder->lastError()));
            emit errorOccurred(m_lastError);
            return false;
        }

        if (!m_tubeBuilder->buildSolidPipe()) {
            m_lastError = QString("Failed to build solid for '%1': %2")
                .arg(tube->name)
                .arg(QString::fromStdString(m_tubeBuilder->lastError()));
            emit errorOccurred(m_lastError);
            return false;
        }

        buildSuccess = true;
    }
    else {
        m_lastError = QString("Tube '%1' needs at least 2 centerline points").arg(tube->name);
        emit errorOccurred(m_lastError);
        return false;
    }

    // Store result
    tube->solidShape = m_tubeBuilder->solidPipe();
    tube->trimmedShape = tube->solidShape;
    tube->isBuilt = true;
    tube->isTrimmed = false;

    // Calculate properties
    GProp_GProps props;
    BRepGProp::VolumeProperties(tube->solidShape, props);
    double volume = props.Mass();  // mm³

    tube->weight = volume * 1e-9 * 7850.0;  // kg (steel density)

    // Count bends from segments
    tube->bendCount = 0;
    for (const auto& seg : tube->builderSegments) {
        if (seg.type == CenterlineSegmentType::Arc) {
            tube->bendCount++;
        }
    }

    emit tubeBuilt(tubeId, true);
    emit tubeModified(tubeId);

    return true;
}
```

---

## Task 6: Update save/load project (Optional)

### File: `src/core/occt/RollCageProject.cpp`

**Trong saveProject() - serialize builderSegments:**
```cpp
// Inside tube JSON object creation
QJsonArray segmentsArray;
for (const auto& seg : tube.builderSegments) {
    QJsonObject segObj;
    segObj["type"] = (seg.type == CenterlineSegmentType::Arc) ? "arc" : "line";

    // Points
    QJsonArray p1Array = {seg.p1.X(), seg.p1.Y(), seg.p1.Z()};
    QJsonArray p2Array = {seg.p2.X(), seg.p2.Y(), seg.p2.Z()};
    segObj["p1"] = p1Array;
    segObj["p2"] = p2Array;

    if (seg.type == CenterlineSegmentType::Arc) {
        QJsonArray p3Array = {seg.p3.X(), seg.p3.Y(), seg.p3.Z()};
        QJsonArray centerArray = {seg.center.X(), seg.center.Y(), seg.center.Z()};
        segObj["p3"] = p3Array;
        segObj["center"] = centerArray;
        segObj["radius"] = seg.radius;
    }

    segmentsArray.append(segObj);
}
tubeObj["builderSegments"] = segmentsArray;
```

**Trong loadProject() - deserialize builderSegments:**
```cpp
// Inside tube loading loop
tube.builderSegments.clear();
QJsonArray segmentsArray = tubeObj["builderSegments"].toArray();
for (const auto& segVal : segmentsArray) {
    QJsonObject segObj = segVal.toObject();
    CenterlineSegment seg;

    QString typeStr = segObj["type"].toString();
    seg.type = (typeStr == "arc") ? CenterlineSegmentType::Arc : CenterlineSegmentType::Line;

    QJsonArray p1 = segObj["p1"].toArray();
    QJsonArray p2 = segObj["p2"].toArray();
    seg.p1 = gp_Pnt(p1[0].toDouble(), p1[1].toDouble(), p1[2].toDouble());
    seg.p2 = gp_Pnt(p2[0].toDouble(), p2[1].toDouble(), p2[2].toDouble());

    if (seg.type == CenterlineSegmentType::Arc) {
        QJsonArray p3 = segObj["p3"].toArray();
        QJsonArray center = segObj["center"].toArray();
        seg.p3 = gp_Pnt(p3[0].toDouble(), p3[1].toDouble(), p3[2].toDouble());
        seg.center = gp_Pnt(center[0].toDouble(), center[1].toDouble(), center[2].toDouble());
        seg.radius = segObj["radius"].toDouble();
    }

    tube.builderSegments.push_back(seg);
}
```

---

## Thứ tự thực hiện

```
┌─────────────────────────────────────────────────────────────────┐
│ Task 1: Rename CenterlineSegment → DrawingSegment               │
│ Files: CenterlinePoint.h, TubeCenterline.h, TubeCenterline.cpp  │
│ Risk: Low (internal rename)                                      │
└─────────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────┐
│ Task 2: Add toBuilderSegments()                                  │
│ Files: TubeCenterline.h, TubeCenterline.cpp                      │
│ Risk: Medium (new logic)                                         │
└─────────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────┐
│ Task 3: Add builderSegments to TubeMember                        │
│ Files: RollCageProject.h                                         │
│ Risk: Low (add field)                                            │
└─────────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────┐
│ Task 4: Update onFinishDrawingTube()                             │
│ Files: RollCageDock.cpp                                          │
│ Risk: Low (add one line)                                         │
└─────────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────┐
│ Task 5: Update buildTube()                                       │
│ Files: RollCageProject.cpp                                       │
│ Risk: Medium (change build logic)                                │
└─────────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────┐
│ Task 6: Update save/load (Optional)                              │
│ Files: RollCageProject.cpp                                       │
│ Risk: Low (JSON serialization)                                   │
└─────────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────┐
│ BUILD & TEST                                                     │
└─────────────────────────────────────────────────────────────────┘
```

---

## Test Plan

### Test Case 1: Straight tube (no bends)
1. Draw 2 points → Finish
2. Build tube
3. Export STEP
4. **Expected:** Single CYLINDRICAL_SURFACE

### Test Case 2: Single bend
1. Draw 3 points with angle > threshold → Finish
2. Verify arc preview shows
3. Build tube
4. Export STEP
5. **Expected:** 2 CYLINDRICAL_SURFACE + 1 SURFACE_OF_REVOLUTION

### Test Case 3: Multiple bends
1. Draw 4+ points with multiple angles > threshold
2. Build tube
3. Export STEP
4. **Expected:** Correct number of surfaces

### Test Case 4: Fallback (legacy project)
1. Load old project without builderSegments
2. Build tube
3. **Expected:** Should use centerlinePoints fallback

### Test Case 5: Save/Load with segments
1. Create tube with bends
2. Save project
3. Load project
4. Build tube
5. **Expected:** Same geometry as before save

---

## Phân tích Rủi ro Chi tiết

### Risk 1: Struct Naming Conflict (CenterlineSegment)

**Mô tả:**
Có 2 struct cùng tên `CenterlineSegment` trong 2 file khác nhau:

| File | Struct | Mục đích |
|------|--------|----------|
| `TubeBuilder.h:56-69` | `CenterlineSegment` | OCCT build format (p1, p2, p3, center, radius, normal) |
| `CenterlinePoint.h:92-143` | `CenterlineSegment` | Drawing format (startPointIdx, endPointIdx, arcSamples) |

**Rủi ro:**
- Compiler sẽ chọn struct nào tùy thuộc vào include order
- Gây nhầm lẫn khi debug
- Có thể gây crash nếu sử dụng sai struct

**Xác suất:** Cao (đã tồn tại)
**Tác động:** Cao (runtime crash hoặc wrong behavior)

**Mitigation:**
- **Task 1** sẽ rename `CenterlineSegment` → `DrawingSegment` trong `CenterlinePoint.h`
- Tất cả references trong `TubeCenterline.h/cpp` và `CenterlineVisualizer.cpp` phải được update

**Files cần update sau rename:**
```
src/core/tube/CenterlinePoint.h          # Rename struct
src/core/tube/TubeCenterline.h           # m_segments type
src/core/tube/TubeCenterline.cpp         # All references
src/viewer/CenterlineVisualizer.h        # Method signatures
src/viewer/CenterlineVisualizer.cpp      # All references
```

---

### Risk 2: CRT Mismatch khi copy vector<gp_Pnt>

**Mô tả:**
OpenCASCADE được build với một CRT version khác với application. Khi allocate trong OCCT heap và deallocate trong app heap → crash.

**Pattern đã biết từ `rebuildSegments()`:**
```cpp
// WORKAROUND: Use resize() instead of clear() to avoid CRT mismatch crash
// when vector contains gp_Pnt objects from OpenCASCADE
m_segments.resize(0);  // KHÔNG dùng m_segments.clear()
```

**Hiện tượng:**
- Crash trong `ucrtbase.dll` với message "Invalid parameter passed to function"
- Xảy ra khi `clear()` vector chứa OCCT objects

**Xác suất:** Trung bình (chỉ xảy ra trên Windows + MSVC + mixing libraries)
**Tác động:** Cao (crash)

**Mitigation:**
- Trong `toBuilderSegments()`: Sử dụng `result.reserve()` + `push_back()` thay vì resize
- KHÔNG copy vector có sẵn, luôn tạo mới
- Test kỹ trên Windows build

**Code pattern an toàn:**
```cpp
std::vector<CenterlineSegment> TubeCenterline::toBuilderSegments() const
{
    std::vector<CenterlineSegment> result;
    result.reserve(m_segments.size() * 2);  // Reserve để tránh reallocate

    // Push back từng element
    for (...) {
        CenterlineSegment seg;
        seg.p1 = ...;  // Copy từng field, KHÔNG copy whole object
        result.push_back(std::move(seg));
    }

    return result;  // Return by value là OK với RVO
}
```

---

### Risk 3: Arc Validation Edge Cases

**Mô tả:**
`TubeArcInserter::calculateFilletArc()` có nhiều edge cases cần xử lý:

| Case | Điều kiện | Hậu quả |
|------|-----------|---------|
| Angle quá nhỏ | < 10° | Arc không được tạo |
| Angle quá lớn | > 175° | Arc không được tạo |
| Segment quá ngắn | tangentDist > 95% length | Arc không fit |
| Collinear points | angle ≈ 180° | Division by zero |
| Radius = 0 | Invalid input | Arc không được tạo |

**Từ code `TubeArcInserter.cpp`:**
```cpp
// Validate angle range
double angleDeg = bendAngle * 180.0 / M_PI;
if (angleDeg < 10.0 || angleDeg > 175.0) {
    result.errorMessage = "Bend angle must be between 10 and 175 degrees";
    return result;  // invalid result
}

// Check tangent distance fits
if (tangentDist > len1 * 0.95 || tangentDist > len2 * 0.95) {
    result.errorMessage = "Arc too large for segment lengths";
    return result;
}
```

**Xác suất:** Trung bình
**Tác động:** Trung bình (arc không hiển thị nhưng không crash)

**Mitigation trong `toBuilderSegments()`:**
```cpp
// Validate arcSamples có đủ points
if (seg.arcSamples.size() >= 3) {
    // OK - có đủ T1, mid, T2
    arcSeg.p1 = seg.arcSamples.front();
    arcSeg.p3 = seg.arcSamples.back();
    arcSeg.p2 = seg.arcSamples[seg.arcSamples.size() / 2];
} else if (seg.arcSamples.size() == 2) {
    // Edge case: Chỉ có 2 points (T1, T2)
    // Fallback: Tạo LINE thay vì ARC
    CenterlineSegment lineSeg;
    lineSeg.type = CenterlineSegmentType::Line;
    lineSeg.p1 = seg.arcSamples.front();
    lineSeg.p2 = seg.arcSamples.back();
    result.push_back(lineSeg);
    continue;  // Skip normal arc processing
}
```

---

### Risk 4: Thread Safety - Visualization Update Race Condition

**Mô tả:**
`CenterlineVisualizer` đã có thread safety mechanism:

```cpp
// From CenterlineVisualizer.cpp:370-376
// SAFETY: Copy segments to local vector to avoid iterator invalidation
std::vector<CenterlineSegment> segments;
try {
    segments = m_centerline->segments();  // Copy, not reference
} catch (...) {
    // Handle exception
}
```

**Rủi ro với `toBuilderSegments()`:**
- Nếu gọi `toBuilderSegments()` cùng lúc với `rebuildSegments()` → data corruption
- `rebuildSegments()` có thể được trigger bởi Qt signals

**Xác suất:** Thấp (single-threaded UI)
**Tác động:** Cao (crash hoặc wrong data)

**Mitigation:**
1. `toBuilderSegments()` đã thread-safe vì:
   - Copy m_segments và m_points vào local variables
   - Không modify source data

2. Thêm guard nếu cần:
```cpp
std::vector<CenterlineSegment> TubeCenterline::toBuilderSegments() const
{
    // Copy to local to avoid race condition with rebuildSegments()
    std::vector<DrawingSegment> segmentsCopy;
    std::vector<TubeCenterlinePoint> pointsCopy;

    try {
        segmentsCopy = m_segments;
        pointsCopy = m_points;
    } catch (...) {
        return {};  // Return empty on exception
    }

    // Process copies, not originals
    // ...
}
```

---

### Risk 5: Arc Geometry Mismatch - Preview vs Solid

**Mô tả:**
Hiện tại có 2 nơi tính arc:
1. `TubeArcInserter::calculateFilletArc()` - dùng cho preview (arcSamples)
2. `GC_MakeArcOfCircle` trong `TubeBuilder::buildSolidPipeFromSegments()` - dùng cho solid

Cả hai đều dùng **3-point arc** nhưng với input khác:
- Preview: T1, mid (from samples), T2
- Solid: T1, p2 (from segment), T2

**Rủi ro:**
Nếu `p2` (mid point) không nằm chính xác trên arc → OCCT có thể tạo arc khác

**Xác suất:** Thấp (đã dùng cùng sample points)
**Tác động:** Trung bình (visual mismatch, không WYSIWYG)

**Mitigation:**
- `toBuilderSegments()` lấy mid point từ `arcSamples[size/2]` - đảm bảo khớp với preview
- Unit test so sánh arc length giữa preview và solid

---

### Risk 6: Index Out of Bounds trong toBuilderSegments()

**Mô tả:**
`DrawingSegment` chứa `startPointIdx` và `endPointIdx` là indices vào `m_points[]`.

Nếu:
- `m_segments` và `m_points` không đồng bộ
- Index bị invalidate sau delete point
- Race condition với point modification

**Xác suất:** Thấp
**Tác động:** Cao (crash)

**Mitigation:**
```cpp
// Validate indices TRƯỚC khi access
if (seg.startPointIdx < 0 || seg.startPointIdx >= static_cast<int>(pointsCopy.size()) ||
    seg.endPointIdx < 0 || seg.endPointIdx >= static_cast<int>(pointsCopy.size())) {
    qWarning() << "toBuilderSegments: invalid segment indices, skipping";
    continue;
}
```

---

### Risk 7: GC_MakeArcOfCircle Failure

**Mô tả:**
`GC_MakeArcOfCircle(p1, p2, p3)` có thể fail nếu:
- 3 points collinear (thẳng hàng)
- Points quá gần nhau
- Numerical precision issues

**Từ code `TubeBuilder.cpp:416-435`:**
```cpp
try {
    GC_MakeArcOfCircle arcMaker(seg.p1, seg.p2, seg.p3);
    if (arcMaker.IsDone()) {
        // OK
    } else {
        // Fallback to two line segments
        Handle(Geom_TrimmedCurve) line1 = GC_MakeSegment(seg.p1, seg.p2);
        Handle(Geom_TrimmedCurve) line2 = GC_MakeSegment(seg.p2, seg.p3);
        wireBuilder.Add(BRepBuilderAPI_MakeEdge(line1));
        wireBuilder.Add(BRepBuilderAPI_MakeEdge(line2));
    }
} catch (...) {
    // Arc through 3 collinear points - use lines instead
    // ...
}
```

**Đã có fallback** nhưng cần ensure points không collinear trong input.

**Xác suất:** Thấp (arc đã được validate)
**Tác động:** Trung bình (fallback works but not optimal)

**Mitigation:**
- `TubeArcInserter` đã validate angle > 10° → không collinear
- Fallback trong `buildSolidPipeFromSegments()` đã handle case này

---

### Risk 8: Backward Compatibility - Old Projects

**Mô tả:**
Projects cũ (saved trước khi có `builderSegments`) sẽ không có field này.

**Xác suất:** Cao (mọi project cũ)
**Tác động:** Thấp (đã có fallback)

**Mitigation trong `buildTube()`:**
```cpp
// OPTION B: Prefer segments if available (WYSIWYG)
if (!tube->builderSegments.empty()) {
    // Use segments
}
// FALLBACK: Use PI points (legacy/compatibility)
else if (tube->centerlinePoints.size() >= 2) {
    // Use legacy path
}
```

**Mitigation trong `loadProject()`:**
- Check if `"builderSegments"` key exists in JSON
- If not, `builderSegments` remains empty → fallback path used

---

## Bảng Tổng hợp Rủi ro

| # | Rủi ro | Xác suất | Tác động | Mitigation | Priority |
|---|--------|----------|----------|------------|----------|
| 1 | Struct naming conflict | Cao | Cao | Task 1: Rename to DrawingSegment | **P0** |
| 2 | CRT mismatch crash | Trung bình | Cao | Use reserve() + push_back(), no clear() | **P0** |
| 3 | Arc validation edge cases | Trung bình | Trung bình | Validate arcSamples.size() >= 3 | P1 |
| 4 | Thread safety race | Thấp | Cao | Copy to local before processing | P1 |
| 5 | Arc geometry mismatch | Thấp | Trung bình | Use arcSamples[mid] for p2 | P1 |
| 6 | Index out of bounds | Thấp | Cao | Validate indices before access | **P0** |
| 7 | GC_MakeArcOfCircle fail | Thấp | Trung bình | Already has fallback | P2 |
| 8 | Backward compatibility | Cao | Thấp | Already has fallback | P2 |

**Priority Legend:**
- **P0**: Phải fix trong implementation, test kỹ
- P1: Nên fix, có thể gây issues
- P2: Nice to have, đã có workaround

---

## Definition of Done

- [ ] Task 1: Rename hoàn thành, build thành công
- [ ] Task 2: toBuilderSegments() implemented và tested
- [ ] Task 3: TubeMember có builderSegments field
- [ ] Task 4: onFinishDrawingTube() transfer segments
- [ ] Task 5: buildTube() prefer segments
- [ ] Task 6: Save/Load serialize segments (optional)
- [ ] All test cases pass
- [ ] STEP export verified với external viewer (FreeCAD, etc.)
