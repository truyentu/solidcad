# Arc/Bend Implementation in TubeCAD

## Overview

This document describes how arcs (bends) are calculated, stored, and visualized in TubeCAD. It serves as the source of truth for the arc implementation.

## Data Flow

```
User clicks points → TubeCenterline stores points → rebuildSegments() calculates arcs
                                                           ↓
                                    ┌──────────────────────┴──────────────────────┐
                                    ↓                                             ↓
                          CenterlineVisualizer                           TubePreviewManager
                          (orange centerline)                            (cyan tube mesh)
                                    ↓                                             ↓
                          Uses seg.arcSamples directly              Uses toPointVector()
                          to draw line segments                     which returns polyline
                                                                    including arc samples
```

## Core Data Structures

### TubeCenterlinePoint
```cpp
// File: src/core/tube/TubeCenterline.h

struct TubeCenterlinePoint {
    gp_Pnt position;           // 3D position
    PointState state;          // FLEXIBLE, ANCHOR, FIXED
    bool hasBend = false;      // Has explicit bend?
    double bendRadius = 0.0;   // Bend radius (mm)
    int id = -1;               // Unique point ID
};
```

### CenterlineSegment
```cpp
// File: src/core/tube/TubeCenterline.h

struct CenterlineSegment {
    CenterlineSegmentType type = CenterlineSegmentType::LINE;
    int startPointIdx = -1;    // Index of start point
    int endPointIdx = -1;      // Index of end point
    bool confirmed = false;    // Both endpoints fixed?

    // Arc data (stored when arc exists at START junction)
    double arcRadius = 0.0;
    double arcAngle = 0.0;     // Bend angle in degrees
    double arcLength = 0.0;
    double tangentDistance = 0.0;
    gp_Pnt arcCenter;          // Arc circle center
    gp_Pnt arcNormal;          // Arc plane normal (stored as gp_Pnt)

    // Arc sample points: T1 -> arc curve -> T2
    std::vector<gp_Pnt> arcSamples;
};
```

### Data Structure Relationship

```
Points:    P0 -------- P1 -------- P2 -------- P3 -------- P4
           |           |           |           |           |
Segments:  └─ seg[0] ──┘─ seg[1] ──┘─ seg[2] ──┘─ seg[3] ──┘

Segment[i] connects points[i] to points[i+1]

Arc at junction P1 is stored in segment[1] (the segment STARTING at P1)
Arc at junction P2 is stored in segment[2]
Arc at junction P3 is stored in segment[3]
```

## Arc Calculation

### TubeArcInserter::calculateFilletArc()

```cpp
// File: src/core/tube/TubeArcInserter.cpp

ArcResult TubeArcInserter::calculateFilletArc(
    const gp_Pnt& p0,      // Previous point
    const gp_Pnt& p1,      // Junction point (bend location)
    const gp_Pnt& p2,      // Next point
    double radius,          // Bend radius
    int numSamples)         // Number of arc sample points
{
    ArcResult result;

    // 1. Calculate direction vectors
    gp_Vec v1(p1, p0);  // From junction to previous (backward)
    gp_Vec v2(p1, p2);  // From junction to next (forward)

    // 2. Normalize vectors
    v1.Normalize();
    v2.Normalize();

    // 3. Calculate angle between lines
    double cosAngle = v1.Dot(v2);
    double angle = std::acos(std::clamp(cosAngle, -1.0, 1.0));
    double bendAngle = M_PI - angle;  // Complementary angle

    // 4. Calculate tangent distance
    // Distance from junction to tangent point
    double tangentDist = radius / std::tan(angle / 2.0);

    // 5. Calculate tangent points
    gp_Pnt tangent1 = p1.Translated(v1 * tangentDist);  // T1 on line P0-P1
    gp_Pnt tangent2 = p1.Translated(v2 * tangentDist);  // T2 on line P1-P2

    // 6. Calculate arc center
    gp_Vec bisector = (v1 + v2).Normalized();
    double centerDist = radius / std::sin(angle / 2.0);
    gp_Pnt center = p1.Translated(bisector * centerDist);

    // 7. Calculate arc plane normal
    gp_Vec normal = v1.Crossed(v2).Normalized();

    // 8. Sample arc points from T1 to T2
    result.samplePoints = sampleArcPoints(center, tangent1, tangent2,
                                          normal, numSamples);

    // 9. Fill result
    result.valid = true;
    result.center = center;
    result.normal = gp_Dir(normal);
    result.tangent1 = tangent1;
    result.tangent2 = tangent2;
    result.radius = radius;
    result.bendAngle = bendAngle * 180.0 / M_PI;  // Convert to degrees
    result.arcLength = radius * bendAngle;
    result.tangentDistance = tangentDist;

    return result;
}
```

### Arc Geometry Diagram

```
                     P0 (previous point)
                      \
                       \
                        \  v1 (direction to P0)
                         \
                     T1 ──●─────────────────────── Line from P0
                         ╱ ╲
                        ╱   ╲  Arc curve
                       ╱  C  ╲  (center)
                      ╱   ●   ╲
                     ╱    │    ╲
                    ╱     │r    ╲
                   ╱      │      ╲
              Arc ╱       │       ╲ Arc
                 ╱        │        ╲
                ●─────────┼─────────● P1 (junction - NOT on final path)
               T2         │
                ╲         │
                 ╲        │
                  ╲  v2 (direction to P2)
                   ╲
                    ╲
                     P2 (next point)

T1 = Tangent point on line P0-P1 (distance = tangentDist from P1)
T2 = Tangent point on line P1-P2 (distance = tangentDist from P1)
C  = Arc center (on angle bisector, distance = r/sin(θ/2) from P1)
r  = Bend radius

Final path: P0 → T1 → (arc samples) → T2 → P2
Note: P1 is NOT included in the final path!
```

### sampleArcPoints()

```cpp
// File: src/core/tube/TubeArcInserter.cpp

std::vector<gp_Pnt> TubeArcInserter::sampleArcPoints(
    const gp_Pnt& center,
    const gp_Pnt& startPoint,   // T1
    const gp_Pnt& endPoint,     // T2
    const gp_Vec& normal,
    int numSamples)
{
    std::vector<gp_Pnt> points;

    // Vectors from center to start/end
    gp_Vec toStart(center, startPoint);
    gp_Vec toEnd(center, endPoint);
    double radius = toStart.Magnitude();

    // Calculate total arc angle
    toStart.Normalize();
    toEnd.Normalize();
    double cosAngle = toStart.Dot(toEnd);
    double totalAngle = std::acos(std::clamp(cosAngle, -1.0, 1.0));

    // Determine rotation direction using cross product
    gp_Vec cross = toStart.Crossed(toEnd);
    if (cross.Dot(normal) < 0) {
        totalAngle = -totalAngle;  // Rotate in opposite direction
    }

    // Sample points along arc from startPoint to endPoint
    for (int i = 0; i < numSamples; ++i) {
        double t = static_cast<double>(i) / (numSamples - 1);
        double angle = t * totalAngle;

        // Rotate toStart vector around normal by angle
        gp_Vec rotated = toStart.Rotated(gp_Ax1(gp_Pnt(0,0,0), gp_Dir(normal)), angle);
        rotated.Normalize();
        rotated *= radius;

        gp_Pnt pt = center.Translated(rotated);
        points.push_back(pt);
    }

    return points;  // Returns: T1 → arc samples → T2
}
```

## Segment Rebuilding

### rebuildSegments()

Called whenever centerline points change. Calculates arcs at junction points.

```cpp
// File: src/core/tube/TubeCenterline.cpp

void TubeCenterline::rebuildSegments()
{
    // Reset existing arcSamples
    for (auto& seg : m_segments) {
        seg.arcSamples.clear();
    }

    // Resize segments array
    size_t newSegmentCount = (m_points.size() >= 2) ? m_points.size() - 1 : 0;
    m_segments.resize(newSegmentCount);

    if (m_points.size() < 2) {
        emit segmentsChanged();
        return;
    }

    for (size_t i = 0; i < m_points.size() - 1; ++i) {
        CenterlineSegment& seg = m_segments[i];
        seg.type = CenterlineSegmentType::LINE;
        seg.startPointIdx = static_cast<int>(i);
        seg.endPointIdx = static_cast<int>(i + 1);

        const TubeCenterlinePoint& p1 = m_points[i];
        const TubeCenterlinePoint& p2 = m_points[i + 1];

        seg.confirmed = (p1.state != PointState::FLEXIBLE &&
                         p2.state != PointState::FLEXIBLE);

        // Calculate arc at junction point p1 if needed
        bool shouldCalculateArc = false;
        double bendRadius = m_defaultBendRadius;

        if (i > 0) {  // Need previous point to form junction
            if (p1.hasBend && p1.bendRadius > 0) {
                // Explicit bend set by user
                shouldCalculateArc = true;
                bendRadius = p1.bendRadius;
            }
            else if (m_autoArcEnabled && p1.state != PointState::ANCHOR) {
                // Auto-arc: calculate angle realtime for FIXED and FLEXIBLE points
                // Skip ANCHOR points (usually start/end fixed points that don't need arc)
                const gp_Pnt& p0Pos = m_points[i - 1].position;
                const gp_Pnt& p1Pos = p1.position;
                const gp_Pnt& p2Pos = p2.position;

                double angle = TubeArcInserter::calculateAngleDegrees(p0Pos, p1Pos, p2Pos);
                double bendAngle = 180.0 - angle;

                if (bendAngle >= m_angleThreshold) {
                    shouldCalculateArc = true;
                }
            }
        }

        if (shouldCalculateArc && i > 0) {
            const gp_Pnt& p0Pos = m_points[i - 1].position;
            const gp_Pnt& p1Pos = p1.position;
            const gp_Pnt& p2Pos = p2.position;

            TubeArcInserter::ArcResult arc = TubeArcInserter::calculateFilletArc(
                p0Pos, p1Pos, p2Pos, bendRadius, 16);

            if (arc.valid) {
                seg.arcRadius = arc.radius;
                seg.arcAngle = arc.bendAngle;
                seg.arcLength = arc.arcLength;
                seg.tangentDistance = arc.tangentDistance;
                seg.arcCenter = arc.center;
                seg.arcNormal = gp_Pnt(arc.normal.X(), arc.normal.Y(), arc.normal.Z());
                seg.arcSamples = arc.samplePoints;
            }
        }
    }

    emit segmentsChanged();
}
```

## Polyline Generation for Tube Preview

### toPointVector()

Generates a continuous polyline from centerline points and arc samples. This is used by TubePreviewManager to create the tube mesh.

```cpp
// File: src/core/tube/TubeCenterline.cpp

std::vector<gp_Pnt> TubeCenterline::toPointVector() const
{
    std::vector<gp_Pnt> result;

    if (m_points.empty()) {
        return result;
    }

    // Add first point
    result.push_back(m_points[0].position);

    // Process each segment
    for (size_t i = 0; i < m_segments.size(); ++i) {
        const auto& seg = m_segments[i];
        const auto& endPoint = m_points[seg.endPointIdx];

        // If this segment has arc samples at its START junction, add them
        if (!seg.arcSamples.empty() && seg.arcSamples.size() >= 2) {
            for (const auto& arcPt : seg.arcSamples) {
                result.push_back(arcPt);
            }
        }

        // Check if NEXT segment has an arc at its start (our end point)
        // If so, skip adding end point - next segment's arc will handle it
        bool nextSegmentHasArc = false;
        if (i + 1 < m_segments.size()) {
            const auto& nextSeg = m_segments[i + 1];
            if (!nextSeg.arcSamples.empty() && nextSeg.arcSamples.size() >= 2) {
                nextSegmentHasArc = true;
            }
        }

        if (nextSegmentHasArc) {
            // Skip - junction point replaced by next segment's arc
            continue;
        }

        // Add end point of segment
        if (endPoint.state == PointState::FLEXIBLE) {
            if (seg.endPointIdx == static_cast<int>(m_points.size()) - 1) {
                result.push_back(endPoint.position);
            }
        } else {
            result.push_back(endPoint.position);
        }
    }

    return result;
}
```

### Key Logic: Junction Point Skipping

**Problem solved:** When a junction has an arc, the junction point itself should NOT be in the final polyline. Instead, the arc samples (T1 → arc → T2) replace the sharp corner.

```
Without arc:  P0 ──────── P1 ──────── P2
                         (sharp corner)

With arc:     P0 ──── T1 ═══════ T2 ──── P2
                      (smooth arc)

Note: P1 is NOT in the final path!
```

**toPointVector() algorithm:**

```
For 5 points P0, P1, P2, P3, P4 with arcs at P1, P2, P3:

Step 1: Add P0

Step 2: Process segment[0] (P0→P1)
  - No arc at start (segment[0] has no arc)
  - Check next segment[1]: HAS arc
  - Skip adding P1 (will be replaced by segment[1]'s arc)

Step 3: Process segment[1] (P1→P2)
  - Arc at start: add T1→arc→T2 samples
  - Check next segment[2]: HAS arc
  - Skip adding P2

Step 4: Process segment[2] (P2→P3)
  - Arc at start: add T1→arc→T2 samples
  - Check next segment[3]: HAS arc
  - Skip adding P3

Step 5: Process segment[3] (P3→P4)
  - Arc at start: add T1→arc→T2 samples
  - No next segment
  - Add P4

Result: P0 → [arc1] → [arc2] → [arc3] → P4
```

## Visualization

### CenterlineVisualizer (Orange Centerline)

```cpp
// File: src/viewer/CenterlineVisualizer.cpp

void CenterlineVisualizer::updateSegmentsData()
{
    // For each segment with arc samples:
    if (!seg.arcSamples.empty() && seg.arcSamples.size() >= 2) {
        // Draw line from previous point to T1
        const gp_Pnt& t1 = seg.arcSamples.front();
        // ... draw line prevPt → T1

        // Draw arc curve (T1 → arc samples → T2)
        for (size_t i = 0; i < seg.arcSamples.size() - 1; ++i) {
            const gp_Pnt& p1 = seg.arcSamples[i];
            const gp_Pnt& p2 = seg.arcSamples[i + 1];
            // ... draw line p1 → p2
        }

        // Draw line from T2 to end point
        const gp_Pnt& t2 = seg.arcSamples.back();
        // ... draw line T2 → endPt
    }
}
```

### TubePreviewManager (Cyan Tube)

```cpp
// File: src/ui/RollCageDock.cpp

void RollCageDock::onCenterlineChanged()
{
    TubePreviewManager* tubePreview = m_viewerWidget->tubePreview();

    // Clear existing preview points
    tubePreview->clearPoints();

    // Get polyline with arc samples included
    const auto polylinePoints = m_activeCenterline->toPointVector();

    // Add all points to tube preview
    for (const auto& pt : polylinePoints) {
        tubePreview->addPoint(pt.X(), pt.Y(), pt.Z());
    }

    tubePreview->setTubePreviewVisible(true);
    tubePreview->updateVisualization();
}
```

### TubePreviewManager Internals

```cpp
// File: src/viewer/TubePreviewManager.cpp

void TubePreviewManager::updateTubeActor()
{
    // Build polyline from m_points
    vtkNew<vtkPoints> points;
    vtkNew<vtkPolyLine> polyLine;

    for (vtkIdType i = 0; i < m_points->GetNumberOfPoints(); ++i) {
        double pt[3];
        m_points->GetPoint(i, pt);
        points->InsertNextPoint(pt);
        polyLine->GetPointIds()->InsertNextId(i);
    }

    // Create polydata
    vtkNew<vtkPolyData> polyData;
    polyData->SetPoints(points);
    polyData->SetLines(cells);

    // Apply tube filter
    vtkNew<vtkTubeFilter> tubeFilter;
    tubeFilter->SetInputData(polyData);
    tubeFilter->SetRadius(m_tubeRadius);
    tubeFilter->SetNumberOfSides(16);
    tubeFilter->Update();

    // Set to actor
    m_tubeMapper->SetInputData(tubeFilter->GetOutput());
}
```

## Signal Flow

```
TubeCenterline::addPoint() / movePoint() / etc.
    ↓
rebuildSegments()
    ↓
emit segmentsChanged()
    ↓
┌───────────────────────────────────────────────────────┐
│ Connected in RollCageDock::startDrawingTube():        │
│                                                       │
│ connect(m_activeCenterline, &TubeCenterline::         │
│         segmentsChanged, this,                        │
│         &RollCageDock::onCenterlineChanged);          │
└───────────────────────────────────────────────────────┘
    ↓
RollCageDock::onCenterlineChanged()
    ↓
┌───────────────────────────────┐
│ tubePreview->clearPoints()    │
│ points = toPointVector()      │
│ for each point: addPoint()    │
│ tubePreview->updateVisualization() │
└───────────────────────────────┘
    ↓
TubePreviewManager updates VTK actors
    ↓
Tube mesh rendered in 3D view
```

## Common Issues and Solutions

### Issue: Tube goes in wrong direction at bends

**Symptom:** Orange centerline correct, but cyan tube cuts through corners.

**Root Cause:** `toPointVector()` was adding junction points even when they were replaced by arcs, causing the polyline to "backtrack."

**Solution:** Check if next segment has arc; if so, skip adding current segment's end point.

```cpp
// In toPointVector():
if (nextSegmentHasArc) {
    continue;  // Skip junction point - arc samples replace it
}
```

### Issue: Arc direction reversed

**Symptom:** Arc curves in wrong direction (opposite side of bend).

**Root Cause:** `sampleArcPoints()` rotation direction not matching actual bend direction.

**Solution:** Use cross product to determine correct rotation direction:

```cpp
gp_Vec cross = toStart.Crossed(toEnd);
if (cross.Dot(normal) < 0) {
    totalAngle = -totalAngle;  // Reverse rotation
}
```

### Issue: Arc not previewing realtime when dragging FLEXIBLE point

**Symptom:** Arc only appears after point is FIXED, not while dragging.

**Root Cause:** Two issues:
1. `movePoint()` không gọi `rebuildSegments()` - chỉ set flag `m_needsRebuild = true`
2. Điều kiện trong `rebuildSegments()` chỉ tính arc cho `p1.state == PointState::FIXED`

**Solution:**

1. Sửa `movePoint()` để gọi `rebuildSegments()`:

```cpp
// File: src/core/tube/TubeCenterline.cpp

bool TubeCenterline::movePoint(int index, const gp_Pnt& newPosition)
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) {
        return false;
    }

    TubeCenterlinePoint& pt = m_points[index];

    // Can only move FLEXIBLE points (in DRAW mode)
    if (pt.state != PointState::FLEXIBLE) {
        return false;
    }

    pt.position = newPosition;
    rebuildSegments();  // Rebuild để tính arc realtime khi kéo điểm

    emit pointMoved(index);
    emit centerlineChanged();
    return true;
}
```

2. Sửa điều kiện tính arc để cho phép FLEXIBLE points:

```cpp
// File: src/core/tube/TubeCenterline.cpp, trong rebuildSegments()

// TRƯỚC:
else if (m_autoArcEnabled && p1.state == PointState::FIXED) {
    // Auto-arc: calculate angle realtime
}

// SAU:
else if (m_autoArcEnabled && p1.state != PointState::ANCHOR) {
    // Auto-arc: calculate angle realtime for FIXED and FLEXIBLE points
    // Skip ANCHOR points (usually start/end fixed points that don't need arc)
}
```

**Kết quả:**
- Arc preview realtime khi kéo FLEXIBLE point
- Arc vẫn tính cho FIXED points (backward compatible)
- ANCHOR points không có arc (thường là điểm đầu/cuối cố định)

---

## Realtime Arc Preview

### Mô tả

Khi user kéo điểm FLEXIBLE, arc được tính và hiển thị realtime. Điều này cho phép user thấy ngay kết quả khi tạo biên dạng.

### Data Flow khi kéo FLEXIBLE point

```
User kéo chuột (FLEXIBLE point di chuyển)
    ↓
mouseMoveEvent() trong VTKViewerWidget
    ↓
TubeCenterline::movePoint(index, newPosition)
    ↓
rebuildSegments()  ← Tính arc realtime
    ↓
emit segmentsChanged() + emit centerlineChanged()
    ↓
┌────────────────────────────┬────────────────────────────┐
↓                            ↓                            ↓
CenterlineVisualizer     RollCageDock::              TubePreviewManager
updateSegmentsData()     onCenterlineChanged()       updateVisualization()
(orange centerline)      → toPointVector()           (cyan tube)
                         → addPoints()
    ↓                            ↓                            ↓
└────────────────────────────┴────────────────────────────┘
                            ↓
              Cả centerline và tube đều update realtime
```

### Điều kiện tính Arc

Arc được tính tại junction point khi:

1. **Explicit bend:** `p1.hasBend && p1.bendRadius > 0`
   - User đã set bend radius cụ thể

2. **Auto-arc:** `m_autoArcEnabled && p1.state != PointState::ANCHOR`
   - Auto-arc enabled (mặc định: true)
   - Point không phải ANCHOR (có thể là FIXED hoặc FLEXIBLE)
   - Góc bend >= threshold (mặc định: 5°)

```cpp
if (i > 0) {  // Need previous point to form junction (minimum 3 points)
    if (p1.hasBend && p1.bendRadius > 0) {
        // Explicit bend
        shouldCalculateArc = true;
        bendRadius = p1.bendRadius;
    }
    else if (m_autoArcEnabled && p1.state != PointState::ANCHOR) {
        // Auto-arc for FIXED and FLEXIBLE points
        double angle = TubeArcInserter::calculateAngleDegrees(p0Pos, p1Pos, p2Pos);
        double bendAngle = 180.0 - angle;

        if (bendAngle >= m_angleThreshold) {
            shouldCalculateArc = true;
        }
    }
}
```

### Ví dụ

```
Trạng thái: P0 (ANCHOR) → P1 (FIXED) → P2 (FIXED) → P3 (FLEXIBLE đang kéo)

Khi kéo P3:
- rebuildSegments() được gọi
- Segment 2 (P2→P3): check arc tại P2
  - p1 = P2, state = FIXED (không phải ANCHOR) ✓
  - Tính góc P1-P2-P3
  - Nếu góc >= threshold → tạo arc
- Arc hiển thị realtime khi P3 di chuyển
```

### Lưu ý Performance

- `rebuildSegments()` được gọi mỗi lần mouse move
- Với centerline ngắn (<20 points), không có vấn đề performance
- Nếu cần optimize cho centerline dài, có thể:
  - Debounce mouse events
  - Chỉ tính lại arc cho segments bị ảnh hưởng

## File Reference

| File | Purpose |
|------|---------|
| `src/core/tube/TubeCenterline.h` | Data structures (TubeCenterlinePoint, CenterlineSegment) |
| `src/core/tube/TubeCenterline.cpp` | Centerline logic, rebuildSegments(), toPointVector() |
| `src/core/tube/TubeArcInserter.h` | Arc calculation interface |
| `src/core/tube/TubeArcInserter.cpp` | calculateFilletArc(), sampleArcPoints() |
| `src/viewer/CenterlineVisualizer.cpp` | Orange centerline visualization |
| `src/viewer/TubePreviewManager.cpp` | Cyan tube mesh visualization |
| `src/ui/RollCageDock.cpp` | UI logic, signal connections, onCenterlineChanged() |
