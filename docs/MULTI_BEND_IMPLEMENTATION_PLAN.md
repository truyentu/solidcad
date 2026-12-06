# Multi-Bend Implementation Plan

## Mục tiêu

Implement chức năng xử lý nhiều bend liên tiếp trong TubeCAD, đảm bảo:
- Mỗi bend có plane riêng (có thể đồng phẳng hoặc lệch góc C)
- Khi kéo điểm, giữ **bend radius cố định**
- Giữ **plane đầu tiên cố định**, các plane sau dịch chuyển theo (forward propagation)
- Duy trì tính tiếp tuyến (tangency) giữa arc và line segments

---

## Cấu trúc ống với nhiều bend

```
Bend 1                      Bend 2                      Bend 3
[P0]----[T1]~~~[M1]~~~[T2]----[T3]~~~[M2]~~~[T4]----[T5]~~~[M3]~~~[T6]----[P7]
   Line0         Arc0         Line1         Arc1         Line2         Arc2    Line3

Plane A: P0, T1, M1, T2, T3   Plane B: T2, T3, M2, T4, T5   Plane C: T4, T5, M3, T6, P7
```

### Quy ước đặt tên điểm

| Loại điểm | Ký hiệu | Mô tả |
|-----------|---------|-------|
| Outer endpoint | P0, Pn | Điểm đầu/cuối của toàn bộ ống |
| Tangent point | T1, T2, T3... | Điểm tiếp tuyến (arc start/end) |
| Arc midpoint | M1, M2, M3... | Điểm giữa của arc |

### Đoạn thẳng chia sẻ

- **Line1** (T2 → T3) là đoạn thẳng chung giữa Bend 1 và Bend 2
- **Line2** (T4 → T5) là đoạn thẳng chung giữa Bend 2 và Bend 3
- Khi kéo điểm trên đoạn thẳng chia sẻ → ảnh hưởng cả 2 bend

---

## Phase 1: Cấu trúc dữ liệu mới

### Step 1.1: Thêm struct BendInfo

**File:** `src/viewer/SegmentManager.h`

```cpp
/**
 * @brief Thông tin về một bend hoàn chỉnh
 * Mỗi bend bao gồm: Line_in → Arc → Line_out
 */
struct BendInfo {
    // Segment indices
    int lineInIdx;      // Line segment trước arc
    int arcIdx;         // Arc segment
    int lineOutIdx;     // Line segment sau arc

    // Point indices trong bend
    int p0Idx;          // Outer endpoint của line_in
    int t1Idx;          // Tangent point 1 (arc start)
    int midIdx;         // Arc midpoint
    int t2Idx;          // Tangent point 2 (arc end)
    int p3Idx;          // Outer endpoint của line_out

    // Bend parameters
    double bendRadius;  // Bán kính uốn (CỐ ĐỊNH khi drag)
    double bendAngle;   // Góc uốn (degrees)
    double rotationAngle; // Góc xoay C so với bend trước (degrees)

    // Plane information
    std::array<double, 3> planeNormal;  // Normal vector của bend plane
    std::array<double, 3> planeOrigin;  // Điểm gốc của plane (thường là T1)

    // Flags
    bool isFirstBend;   // True nếu là bend đầu tiên (plane cố định)
};
```

### Step 1.2: Thêm member variables

**File:** `src/viewer/SegmentManager.h`

```cpp
private:
    // Multi-bend management
    std::vector<BendInfo> m_bends;  // Danh sách các bend

    // Helper methods
    void buildBendList();           // Xây dựng danh sách bend từ segments
    int findBendContainingPoint(int pointIdx) const;
    int findBendContainingSegment(int segmentIdx) const;
    std::vector<int> findAffectedBends(int pointIdx) const;
```

---

## Phase 2: Xây dựng danh sách Bend

### Step 2.1: Implement buildBendList()

**File:** `src/viewer/SegmentManager.cpp`

**Logic:**
1. Duyệt qua tất cả segments
2. Tìm các Arc segments
3. Với mỗi Arc, tìm Line trước và Line sau
4. Tạo BendInfo với đầy đủ thông tin
5. Xác định `isFirstBend` cho bend đầu tiên

```cpp
void SegmentManager::buildBendList()
{
    m_bends.clear();

    for (int i = 0; i < m_segments.size(); ++i) {
        if (m_segments[i].type != SegmentType::Arc) continue;

        const Segment& arc = m_segments[i];
        // arc.pointIndices = [t1Idx, midIdx, t2Idx]

        BendInfo bend;
        bend.arcIdx = i;
        bend.t1Idx = arc.pointIndices[0];
        bend.midIdx = arc.pointIndices[1];
        bend.t2Idx = arc.pointIndices[2];
        bend.bendRadius = arc.radius;

        // Tìm Line_in: line có endpoint = t1Idx
        // Tìm Line_out: line có endpoint = t2Idx
        // Tìm p0Idx, p3Idx từ các line

        // Tính planeNormal từ các điểm
        // Tính bendAngle
        // Tính rotationAngle so với bend trước

        m_bends.push_back(bend);
    }

    // Đánh dấu bend đầu tiên
    if (!m_bends.empty()) {
        m_bends[0].isFirstBend = true;
    }
}
```

### Step 2.2: Tự động gọi buildBendList()

Gọi `buildBendList()` sau khi:
- `createTangentArcFromPoints()` - tạo arc mới
- `removeSegment()` - xóa segment
- Load project từ file

---

## Phase 3: Recalculate khi kéo điểm

### Step 3.1: Phân loại điểm được kéo

| Loại điểm | Ảnh hưởng | Xử lý |
|-----------|-----------|-------|
| P0 (outer endpoint) | Bend 1 | Recalc T1, M1, T2 (giữ radius) |
| Pn (outer endpoint cuối) | Bend cuối | Recalc T(n-1), M(n), T(n) |
| T1/T2 (tangent point) | 1 bend | Recalc M, điều chỉnh line |
| T2/T3 (shared tangent) | 2 bends | Recalc cả 2 bends |
| M (midpoint) | 1 bend | Không cho phép kéo trực tiếp |

### Step 3.2: Implement recalculateBendWithFixedRadius()

**File:** `src/viewer/SegmentManager.cpp`

**Khi kéo P0 hoặc P3 (outer endpoint):**

```cpp
void SegmentManager::recalculateBendWithFixedRadius(int bendIndex, int movedPointIdx)
{
    BendInfo& bend = m_bends[bendIndex];
    double R = bend.bendRadius;  // GIỮ CỐ ĐỊNH

    // Lấy vị trí các điểm
    double p0[3], t1[3], t2[3], p3[3];
    m_points[bend.p0Idx]->getPosition(p0[0], p0[1], p0[2]);
    m_points[bend.t1Idx]->getPosition(t1[0], t1[1], t1[2]);
    m_points[bend.t2Idx]->getPosition(t2[0], t2[1], t2[2]);
    m_points[bend.p3Idx]->getPosition(p3[0], p3[1], p3[2]);

    // Tính direction vectors
    // d1: P0 → T1 (hướng vào bend)
    // d2: P3 → T2 (hướng vào bend)

    // Tính PI (Point of Intersection)

    // Tính bendAngle từ d1, d2
    double cosAngle = dot(d1, d2);
    double bendAngle = M_PI - acos(cosAngle);

    // Tính tangent distance với radius cố định
    double tangentDist = R * tan(bendAngle / 2.0);

    // Tính vị trí mới của T1, T2
    // T1 = PI - tangentDist * d1
    // T2 = PI - tangentDist * d2

    // Tính arc center và midpoint M
    // BendAxis = d1 × d2
    // toCenter = d1 × BendAxis
    // Center = T1 + toCenter * R
    // M = Center + normalize(PI - Center) * R

    // Cập nhật positions
    m_points[bend.t1Idx]->setPosition(newT1);
    m_points[bend.t2Idx]->setPosition(newT2);
    m_points[bend.midIdx]->setPosition(newM);

    // Cập nhật bendAngle trong BendInfo
    bend.bendAngle = bendAngle * 180.0 / M_PI;
}
```

### Step 3.3: Implement handleSharedPointDrag()

**Khi kéo điểm chia sẻ giữa 2 bends (T2 của Bend i = T1 của Bend i+1):**

```cpp
void SegmentManager::handleSharedPointDrag(int pointIdx)
{
    // Tìm 2 bends liên quan
    std::vector<int> affectedBends = findAffectedBends(pointIdx);

    if (affectedBends.size() == 2) {
        int bend1Idx = affectedBends[0];  // Bend trước
        int bend2Idx = affectedBends[1];  // Bend sau

        // Recalculate bend trước (giữ P0 cố định)
        recalculateBendWithFixedRadius(bend1Idx, pointIdx);

        // Recalculate bend sau (giữ P3 cố định)
        recalculateBendWithFixedRadius(bend2Idx, pointIdx);

        // Forward propagate nếu còn bends phía sau
        propagateForward(bend2Idx + 1);
    }
}
```

---

## Phase 4: Forward Propagation

### Step 4.1: Giữ Plane đầu tiên cố định

**Nguyên tắc:**
- Bend 1 (plane A) luôn cố định
- Khi thay đổi xảy ra, các bend sau sẽ được điều chỉnh

### Step 4.2: Implement propagateForward()

```cpp
void SegmentManager::propagateForward(int startBendIdx)
{
    for (int i = startBendIdx; i < m_bends.size(); ++i) {
        BendInfo& bend = m_bends[i];
        BendInfo& prevBend = m_bends[i - 1];

        // Điểm T1 của bend hiện tại = T2 của bend trước
        // (đã được cập nhật khi recalc bend trước)

        // Tính rotationAngle giữa 2 planes
        double cosTheta = dot(prevBend.planeNormal, bend.planeNormal);
        bend.rotationAngle = acos(clamp(cosTheta, -1, 1)) * 180.0 / M_PI;

        // Recalculate bend hiện tại với radius cố định
        recalculateBendWithFixedRadius(i, -1);

        // Cập nhật planeNormal
        updateBendPlaneNormal(i);
    }
}
```

### Step 4.3: Tính Rotation Angle (góc C)

```cpp
void SegmentManager::updateRotationAngle(int bendIdx)
{
    if (bendIdx == 0) {
        m_bends[0].rotationAngle = 0;  // Bend đầu tiên không có rotation
        return;
    }

    BendInfo& prevBend = m_bends[bendIdx - 1];
    BendInfo& currBend = m_bends[bendIdx];

    // Lấy normal vectors của 2 planes
    auto n1 = prevBend.planeNormal;
    auto n2 = currBend.planeNormal;

    // Tính góc giữa 2 planes
    double cosTheta = n1[0]*n2[0] + n1[1]*n2[1] + n1[2]*n2[2];
    double theta = acos(clamp(cosTheta, -1.0, 1.0));

    // Xác định dấu của góc (chiều xoay)
    // Dùng cross product và so sánh với tube axis
    auto cross = crossProduct(n1, n2);
    auto tubeAxis = getTubeAxisAtBend(bendIdx);
    double sign = dot(cross, tubeAxis) > 0 ? 1.0 : -1.0;

    currBend.rotationAngle = sign * theta * 180.0 / M_PI;
}
```

---

## Phase 5: Cập nhật CustomInteractorStyle

### Step 5.1: Sửa OnLeftButtonUp()

**File:** `src/viewer/CustomInteractorStyle.cpp`

```cpp
void CustomInteractorStyle::OnLeftButtonUp()
{
    if (m_dragPointIndex >= 0) {
        // Xác định loại điểm được kéo
        PointType pointType = m_segmentManager->classifyPoint(m_dragPointIndex);

        switch (pointType) {
            case PointType::OuterEndpoint:
                // Kéo P0 hoặc Pn
                m_segmentManager->recalculateBendWithFixedRadius(bendIdx, m_dragPointIndex);
                break;

            case PointType::TangentPoint:
                // Kéo T1 hoặc T2
                m_segmentManager->recalculateArcFromTangentPoint(m_dragPointIndex);
                break;

            case PointType::SharedTangentPoint:
                // Kéo điểm chia sẻ giữa 2 bends
                m_segmentManager->handleSharedPointDrag(m_dragPointIndex);
                break;

            case PointType::Midpoint:
                // Không xử lý (hoặc giới hạn di chuyển)
                break;
        }

        // Forward propagation
        m_segmentManager->propagateForward(affectedBendIdx + 1);

        // Đảm bảo coplanarity
        m_segmentManager->recalculateBendCoplanarity(m_dragPointIndex);
    }

    Superclass::OnLeftButtonUp();
}
```

---

## Phase 6: Testing

### Step 6.1: Test cases

| Test | Input | Expected Output |
|------|-------|-----------------|
| 1. Tạo 2 bends | 5 điểm, 2 arcs | 2 BendInfo trong m_bends |
| 2. Kéo P0 | Di chuyển P0 | T1, M1, T2 thay đổi, radius giữ nguyên |
| 3. Kéo shared point | Di chuyển T2=T3 | Cả 2 bends recalculate |
| 4. Forward propagation | Kéo điểm bend 1 | Bends 2, 3... được cập nhật |
| 5. Rotation angle | Tạo 3D bends | rotationAngle tính đúng |

### Step 6.2: Debug visualization

- In ra console: bendAngle, rotationAngle, planeNormal của mỗi bend
- Vẽ plane normal vectors (optional)

---

## Thứ tự Implementation

### Milestone 1: Cấu trúc dữ liệu (Phase 1)
- [ ] Thêm struct BendInfo vào SegmentManager.h
- [ ] Thêm member variables m_bends
- [ ] Thêm declarations cho helper methods

### Milestone 2: Build Bend List (Phase 2)
- [ ] Implement buildBendList()
- [ ] Gọi buildBendList() sau createTangentArcFromPoints()
- [ ] Test với 1 bend

### Milestone 3: Single Bend Recalculation (Phase 3.1-3.2)
- [ ] Implement classifyPoint()
- [ ] Implement recalculateBendWithFixedRadius()
- [ ] Test kéo P0, P3

### Milestone 4: Shared Point Handling (Phase 3.3)
- [ ] Implement findAffectedBends()
- [ ] Implement handleSharedPointDrag()
- [ ] Test kéo shared point

### Milestone 5: Forward Propagation (Phase 4)
- [ ] Implement propagateForward()
- [ ] Implement updateRotationAngle()
- [ ] Test với 3+ bends

### Milestone 6: Integration (Phase 5)
- [ ] Cập nhật CustomInteractorStyle::OnLeftButtonUp()
- [ ] Full integration test

---

## Công thức tham khảo

### Tangent Distance (với radius cố định)
```
T = R × tan(bendAngle / 2)
```

### Bend Angle từ 2 direction vectors
```
bendAngle = π - acos(d1 · d2)
```

### Arc Center
```
BendAxis = d1 × d2 (normalized)
toCenter = d1 × BendAxis
Center = T1 + toCenter × R
```

### Arc Midpoint
```
M = Center + normalize(PI - Center) × R
```

### Rotation Angle giữa 2 planes
```
θ = acos(n1 · n2)
sign = sign(cross(n1, n2) · tubeAxis)
rotationAngle = sign × θ
```

---

## Files cần sửa đổi

| File | Thay đổi |
|------|----------|
| `src/viewer/SegmentManager.h` | Thêm BendInfo, member vars, method declarations |
| `src/viewer/SegmentManager.cpp` | Implement các methods mới |
| `src/viewer/CustomInteractorStyle.cpp` | Cập nhật OnLeftButtonUp() |

---

## Version History

- **2026-01-13**: Initial plan created
