# Plan: Shift+Drag Edit cho FIXED và TANGENT Points

## Status: ✅ Phase 2A COMPLETED (2026-01-14)

## Tổng quan

Cho phép user chỉnh sửa vị trí điểm bất kỳ lúc nào bằng cách:
- **Shift + Left Click** trên điểm FIXED hoặc TANGENT → Unlock tạm thời và bắt đầu kéo
- Kéo di chuyển điểm, arc cập nhật realtime
- Thả chuột → Điểm lock lại tại vị trí mới

## Loại điểm và quyền kéo

| Point State | Không Shift | Có Shift | Ghi chú |
|-------------|-------------|----------|---------|
| FLEXIBLE | Kéo được | Kéo được | Điểm đang vẽ, luôn kéo được |
| FIXED | Không | Kéo được | Junction point đã xác nhận |
| TANGENT | Không | Kéo được | Điểm tiếp tuyến của arc |
| ANCHOR | Không | Không | Điểm neo trên mesh, cố định tuyệt đối |

## Workflow Chi tiết

### Workflow 1: Kéo FIXED Point (Junction)

```
Trạng thái ban đầu:
P0 (ANCHOR) ─── P1 (FIXED) ─── P2 (FIXED) ─── P3 (FIXED) ─── P4 (FLEXIBLE/FIXED)
                    ↑              ↑              ↑
                  arc1           arc2           arc3

User muốn chỉnh P2:
1. Nhấn giữ Shift
2. Click trái vào P2 (điểm FIXED)
3. P2 tạm thời "unlocked" - có thể kéo
4. Kéo P2 đến vị trí mới
5. Arc1 và Arc2 cập nhật realtime (vì P2 ảnh hưởng cả 2 arc)
6. Thả chuột
7. P2 FIXED lại tại vị trí mới
```

### Workflow 2: Kéo TANGENT Point (Arc Endpoint)

**Cấu trúc Arc:**
```
           P0 (FIXED)
            \
             \  direction1
              \
               T1 (TANGENT) ←── arc start
                \
                 \___arc___
                          \
                           T2 (TANGENT) ←── arc end
                            \
                             \  direction2
                              \
                               P3 (FIXED)
```

**Khi kéo T2 (TANGENT đang kéo), T1 vẫn FIXED:**

```
Constraints:
1. T1 vị trí cố định
2. Hướng tiếp tuyến tại T1 cố định (direction1 = P0 → T1)
3. Hướng tiếp tuyến tại T2 cố định (direction2 = T2 → P3)
4. T2 vị trí mới do user kéo

Cần tính lại:
- Center mới = giao điểm của:
  - Đường L1: đi qua T1, vuông góc với direction1
  - Đường L2: đi qua T2', vuông góc với direction2
- Radius mới = khoảng cách từ Center mới đến T1 (hoặc T2')
```

**Minh họa:**

```
TRƯỚC khi kéo T2:
                    T1 (FIXED)
                   /
         center ●─── radius R1
                   \
                    T2 (TANGENT)

SAU khi kéo T2 ra xa:
                    T1 (FIXED)
                   /
    new center ●─────── radius R2 (lớn hơn)
                   \
                    T2' (vị trí mới)

SAU khi kéo T2 vào gần:
                    T1 (FIXED)
                   /
       new center ●── radius R3 (nhỏ hơn)
                   \
                    T2'' (vị trí mới)
```

### Công thức tính Arc mới khi kéo TANGENT

```cpp
/**
 * Tính arc mới khi kéo 1 TANGENT point
 *
 * Input:
 *   T1 - TANGENT point cố định (không kéo)
 *   T2_new - TANGENT point mới (đang kéo)
 *   dir1 - hướng tiếp tuyến tại T1 (từ điểm trước đến T1)
 *   dir2 - hướng tiếp tuyến tại T2 (từ T2 đến điểm sau)
 *
 * Output:
 *   center - tâm arc mới
 *   radius - bán kính arc mới
 */
bool recalculateArcFromTangentDrag(
    const gp_Pnt& T1,           // Fixed tangent point
    const gp_Pnt& T2_new,       // New tangent point position
    const gp_Vec& dir1,         // Tangent direction at T1
    const gp_Vec& dir2,         // Tangent direction at T2
    gp_Pnt& center,             // Output: new center
    double& radius              // Output: new radius
) {
    // Đường L1: đi qua T1, vuông góc với dir1
    // Đường L2: đi qua T2_new, vuông góc với dir2

    // Normal vectors (perpendicular to tangent directions)
    gp_Vec n1 = dir1.IsParallel(gp_Vec(0,0,1), 0.01)
                ? dir1.Crossed(gp_Vec(1,0,0))
                : dir1.Crossed(gp_Vec(0,0,1));
    n1.Normalize();

    gp_Vec n2 = dir2.IsParallel(gp_Vec(0,0,1), 0.01)
                ? dir2.Crossed(gp_Vec(1,0,0))
                : dir2.Crossed(gp_Vec(0,0,1));
    n2.Normalize();

    // Nhưng thực tế, normal phải nằm trong mặt phẳng arc
    // Cần dùng arc plane normal
    gp_Vec arcPlaneNormal = dir1.Crossed(dir2);
    arcPlaneNormal.Normalize();

    // Perpendicular trong mặt phẳng arc
    gp_Vec perp1 = arcPlaneNormal.Crossed(dir1);
    perp1.Normalize();

    gp_Vec perp2 = arcPlaneNormal.Crossed(dir2);
    perp2.Normalize();

    // Tìm giao điểm của 2 đường:
    // Line1: T1 + t1 * perp1
    // Line2: T2_new + t2 * perp2

    // Giải hệ phương trình để tìm t1, t2
    // center = T1 + t1 * perp1

    // ... (dùng algebra hoặc OCCT GeomAPI)

    radius = T1.Distance(center);
    return true;
}
```

## Phân tích Code Hiện tại

### 1. PointDragInteractorStyle.cpp - OnLeftButtonDown()

**Hiện tại (line ~100-130):**
```cpp
void PointDragInteractorStyle::OnLeftButtonDown()
{
    if (!m_editingEnabled || !m_centerline || !m_visualizer) {
        vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
        return;
    }

    int* clickPos = GetInteractor()->GetEventPosition();
    int pickedPoint = pickCenterlinePoint(clickPos[0], clickPos[1]);

    if (pickedPoint >= 0) {
        auto pt = m_centerline->getPoint(pickedPoint);
        // CHỈ CHO PHÉP FLEXIBLE
        if (pt && pt->state == PointState::FLEXIBLE) {
            m_dragging = true;
            m_dragPointIndex = pickedPoint;
            // Setup drag plane...
        }
    }
    // ...
}
```

### 2. TubeCenterline.cpp - movePoint()

**Hiện tại (line ~280-310):**
```cpp
bool TubeCenterline::movePoint(int index, const gp_Pnt& newPosition)
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) {
        return false;
    }

    auto& pt = m_points[index];

    // CHỈ CHO PHÉP FLEXIBLE
    if (pt.state != PointState::FLEXIBLE) {
        return false;
    }

    pt.position = newPosition;
    rebuildSegments();

    emit pointMoved(index);
    emit centerlineChanged();
    return true;
}
```

## Thay đổi Cần Thực hiện

### Step 1: Thêm flag và method trong TubeCenterline

**File:** `src/core/tube/TubeCenterline.h`

```cpp
class TubeCenterline : public QObject
{
    // ... existing code ...

private:
    // Thêm flag cho phép di chuyển FIXED point tạm thời
    bool m_allowFixedPointMove = false;

public:
    /**
     * @brief Cho phép di chuyển FIXED point (dùng cho Shift+Drag)
     * @param allow true để cho phép, false để khóa lại
     */
    void setAllowFixedPointMove(bool allow) { m_allowFixedPointMove = allow; }
    bool isAllowFixedPointMove() const { return m_allowFixedPointMove; }
};
```

### Step 2: Sửa movePoint() trong TubeCenterline

**File:** `src/core/tube/TubeCenterline.cpp`

**Trước:**
```cpp
bool TubeCenterline::movePoint(int index, const gp_Pnt& newPosition)
{
    // ...validation...

    // Can only move FLEXIBLE points
    if (pt.state != PointState::FLEXIBLE) {
        return false;
    }
    // ...
}
```

**Sau:**
```cpp
bool TubeCenterline::movePoint(int index, const gp_Pnt& newPosition)
{
    // ...validation...

    // Điều kiện di chuyển:
    // 1. FLEXIBLE: luôn được phép
    // 2. FIXED + unlock: chỉ khi m_allowFixedPointMove = true
    // 3. TANGENT + unlock: chỉ khi m_allowFixedPointMove = true
    // 4. ANCHOR: KHÔNG BAO GIỜ được phép (điểm neo cố định)
    if (pt.state == PointState::ANCHOR) {
        return false;  // ANCHOR luôn cố định
    }

    if ((pt.state == PointState::FIXED || pt.state == PointState::TANGENT)
        && !m_allowFixedPointMove) {
        return false;  // FIXED/TANGENT chỉ di chuyển khi được unlock
    }

    // FLEXIBLE hoặc (FIXED/TANGENT + unlocked) -> cho phép di chuyển
    pt.position = newPosition;

    // Nếu đang kéo TANGENT point, cần tính lại arc
    // rebuildSegments() sẽ xử lý việc này
    rebuildSegments();

    emit pointMoved(index);
    emit centerlineChanged();
    return true;
}
```

### Step 3: Sửa OnLeftButtonDown() trong PointDragInteractorStyle

**File:** `src/viewer/PointDragInteractorStyle.cpp`

**Trước:**
```cpp
void PointDragInteractorStyle::OnLeftButtonDown()
{
    if (!m_editingEnabled || !m_centerline || !m_visualizer) {
        vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
        return;
    }

    int* clickPos = GetInteractor()->GetEventPosition();
    int pickedPoint = pickCenterlinePoint(clickPos[0], clickPos[1]);

    if (pickedPoint >= 0) {
        auto pt = m_centerline->getPoint(pickedPoint);
        if (pt && pt->state == PointState::FLEXIBLE) {
            m_dragging = true;
            m_dragPointIndex = pickedPoint;
            // Setup drag plane...
        }
    }
    // ...
}
```

**Sau:**
```cpp
void PointDragInteractorStyle::OnLeftButtonDown()
{
    if (!m_editingEnabled || !m_centerline || !m_visualizer) {
        vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
        return;
    }

    int* clickPos = GetInteractor()->GetEventPosition();
    int pickedPoint = pickCenterlinePoint(clickPos[0], clickPos[1]);

    if (pickedPoint >= 0) {
        auto pt = m_centerline->getPoint(pickedPoint);
        if (!pt) {
            vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
            return;
        }

        // Check if Shift key is pressed
        bool shiftPressed = GetInteractor()->GetShiftKey();

        // Điều kiện cho phép drag:
        // 1. FLEXIBLE: luôn được (không cần Shift)
        // 2. FIXED + Shift: được phép (Shift+Drag mode)
        // 3. TANGENT + Shift: được phép (Shift+Drag mode)
        // 4. ANCHOR: KHÔNG BAO GIỜ
        bool canDrag = false;

        if (pt->state == PointState::FLEXIBLE) {
            canDrag = true;
        } else if ((pt->state == PointState::FIXED || pt->state == PointState::TANGENT)
                   && shiftPressed) {
            canDrag = true;
            // Bật flag cho phép movePoint() chấp nhận FIXED/TANGENT
            m_centerline->setAllowFixedPointMove(true);
        }
        // ANCHOR: không cho phép drag

        if (canDrag) {
            m_dragging = true;
            m_dragPointIndex = pickedPoint;

            // Setup drag plane perpendicular to camera
            vtkRenderer* renderer = GetInteractor()->FindPokedRenderer(
                clickPos[0], clickPos[1]);
            if (renderer) {
                double* camPos = renderer->GetActiveCamera()->GetPosition();
                double* focalPt = renderer->GetActiveCamera()->GetFocalPoint();

                // Drag plane normal = camera direction
                m_dragPlaneNormal[0] = focalPt[0] - camPos[0];
                m_dragPlaneNormal[1] = focalPt[1] - camPos[1];
                m_dragPlaneNormal[2] = focalPt[2] - camPos[2];

                // Normalize
                double len = std::sqrt(
                    m_dragPlaneNormal[0] * m_dragPlaneNormal[0] +
                    m_dragPlaneNormal[1] * m_dragPlaneNormal[1] +
                    m_dragPlaneNormal[2] * m_dragPlaneNormal[2]);
                if (len > 0) {
                    m_dragPlaneNormal[0] /= len;
                    m_dragPlaneNormal[1] /= len;
                    m_dragPlaneNormal[2] /= len;
                }

                // Drag plane origin = current point position
                m_dragPlaneOrigin[0] = pt->position.X();
                m_dragPlaneOrigin[1] = pt->position.Y();
                m_dragPlaneOrigin[2] = pt->position.Z();
            }
            return;  // Don't pass to parent (don't rotate camera)
        }
    }

    // No point picked or can't drag -> normal camera rotation
    vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
}
```

### Step 4: Sửa OnLeftButtonUp() trong PointDragInteractorStyle

**File:** `src/viewer/PointDragInteractorStyle.cpp`

**Trước:**
```cpp
void PointDragInteractorStyle::OnLeftButtonUp()
{
    m_dragging = false;
    m_dragPointIndex = -1;
    vtkInteractorStyleTrackballCamera::OnLeftButtonUp();
}
```

**Sau:**
```cpp
void PointDragInteractorStyle::OnLeftButtonUp()
{
    if (m_dragging && m_centerline) {
        // Tắt flag cho phép di chuyển FIXED
        m_centerline->setAllowFixedPointMove(false);
    }

    m_dragging = false;
    m_dragPointIndex = -1;
    vtkInteractorStyleTrackballCamera::OnLeftButtonUp();
}
```

### Step 5: Xử lý edge case - ESC key để hủy drag

**File:** `src/viewer/PointDragInteractorStyle.cpp`

Thêm vào `OnKeyPress()`:
```cpp
void PointDragInteractorStyle::OnKeyPress()
{
    std::string key = GetInteractor()->GetKeySym();

    // ESC: Hủy drag operation
    if (key == "Escape" && m_dragging) {
        // TODO: Có thể restore vị trí cũ nếu muốn
        if (m_centerline) {
            m_centerline->setAllowFixedPointMove(false);
        }
        m_dragging = false;
        m_dragPointIndex = -1;
        return;
    }

    // ... existing key handling ...
}
```

## Tóm tắt Files Cần Sửa

| File | Thay đổi |
|------|----------|
| `src/core/tube/TubeCenterline.h` | Thêm `m_allowFixedPointMove` flag và getter/setter |
| `src/core/tube/TubeCenterline.cpp` | Sửa `movePoint()` - cho phép FIXED/TANGENT khi flag = true |
| `src/core/tube/TubeArcInserter.cpp` | Thêm `recalculateArcFromTangentDrag()` (nếu cần) |
| `src/viewer/PointDragInteractorStyle.cpp` | Sửa `OnLeftButtonDown()` - check Shift key cho FIXED/TANGENT |
| `src/viewer/PointDragInteractorStyle.cpp` | Sửa `OnLeftButtonUp()` - reset flag |
| `src/viewer/PointDragInteractorStyle.cpp` | Sửa `OnKeyPress()` - ESC để hủy |

## Implementation Order

### Phase 2A: FIXED Point Dragging (Đơn giản hơn) ✅ COMPLETED

1. [x] Step 1: Thêm flag `m_allowFixedPointMove` trong TubeCenterline.h
2. [x] Step 2: Sửa `movePoint()` trong TubeCenterline.cpp - cho phép FIXED
3. [x] Step 3: Sửa `OnLeftButtonDown()` - detect Shift + pick FIXED
4. [x] Step 4: Sửa `OnLeftButtonUp()` - reset flag
5. [x] Step 5: Sửa `OnKeyPress()` - ESC to cancel
6. [x] Build và test FIXED point dragging

### Phase 2B: TANGENT Point Dragging (Phức tạp hơn)

7. [ ] Step 6: Mở rộng `movePoint()` cho TANGENT
8. [ ] Step 7: Implement `recalculateArcFromTangentDrag()` trong TubeArcInserter
9. [ ] Step 8: Sửa `rebuildSegments()` để gọi recalculate khi TANGENT thay đổi
10. [ ] Step 9: Test TANGENT point dragging

---

## Implementation Reference (Phase 2A)

### Các file đã sửa

| File | Thay đổi |
|------|----------|
| `src/core/tube/TubeCenterline.h` | Thêm `m_allowFixedPointMove` flag và getter/setter |
| `src/core/tube/TubeCenterline.cpp` | Sửa `movePoint()` - cho phép FIXED/TANGENT khi flag = true |
| `src/viewer/PointDragInteractorStyle.cpp` | Sửa `OnLeftButtonDown()`, `OnLeftButtonUp()`, `OnKeyPress()` |

### 1. TubeCenterline.h - Thêm flag

```cpp
// Trong private section:
bool m_allowFixedPointMove = false;  // Shift+Drag mode flag

// Trong public section:
/**
 * @brief Allow FIXED/TANGENT points to be moved (Shift+Drag mode)
 */
bool allowFixedPointMove() const { return m_allowFixedPointMove; }
void setAllowFixedPointMove(bool allow) { m_allowFixedPointMove = allow; }
```

### 2. TubeCenterline.cpp - movePoint()

```cpp
bool TubeCenterline::movePoint(int index, const gp_Pnt& newPosition)
{
    if (index < 0 || index >= static_cast<int>(m_points.size())) {
        return false;
    }

    TubeCenterlinePoint& pt = m_points[index];

    // Điều kiện di chuyển:
    // 1. FLEXIBLE: luôn được phép
    // 2. FIXED + unlock: chỉ khi m_allowFixedPointMove = true
    // 3. TANGENT + unlock: chỉ khi m_allowFixedPointMove = true
    // 4. ANCHOR: KHÔNG BAO GIỜ được phép (điểm neo cố định)
    if (pt.state == PointState::ANCHOR) {
        return false;  // ANCHOR luôn cố định
    }

    if ((pt.state == PointState::FIXED || pt.state == PointState::TANGENT)
        && !m_allowFixedPointMove) {
        return false;  // FIXED/TANGENT chỉ di chuyển khi được unlock
    }

    // FLEXIBLE hoặc (FIXED/TANGENT + unlocked) -> cho phép di chuyển
    pt.position = newPosition;
    rebuildSegments();  // Rebuild để tính arc realtime khi kéo điểm

    emit pointMoved(index);
    emit centerlineChanged();
    return true;
}
```

### 3. PointDragInteractorStyle.cpp - OnLeftButtonDown()

```cpp
// === PHASE 1 MODE: Normal drawing workflow ===

// Check if Shift key is pressed for Shift+Drag mode
bool shiftPressed = this->Interactor->GetShiftKey();

// FIRST: Try to pick existing centerline point (priority over mesh picking)
int pickedPoint = pickCenterlinePoint(x, y);

if (pickedPoint >= 0 && m_centerline) {
    const TubeCenterlinePoint* pt = m_centerline->getPoint(pickedPoint);

    if (pt && pt->state == PointState::FLEXIBLE) {
        // Start dragging flexible point (no Shift needed)
        m_dragging = true;
        m_dragPointIndex = pickedPoint;
        m_constrainedSegmentIndex = -1;
        // Set up drag plane...
        return;
    } else if (pt && (pt->state == PointState::FIXED || pt->state == PointState::TANGENT)) {
        // FIXED/TANGENT point: can only drag with Shift key
        if (shiftPressed) {
            // Enable flag to allow movePoint() to accept FIXED/TANGENT
            m_centerline->setAllowFixedPointMove(true);

            m_dragging = true;
            m_dragPointIndex = pickedPoint;
            m_constrainedSegmentIndex = -1;
            // Set up drag plane...
            return;
        } else {
            // No Shift: just select, no drag
            if (m_visualizer) {
                m_visualizer->setSelectedPoint(pickedPoint);
            }
            return;
        }
    } else if (pt && pt->state == PointState::ANCHOR) {
        // ANCHOR: never draggable, even with Shift
        if (m_visualizer) {
            m_visualizer->setSelectedPoint(pickedPoint);
        }
        return;
    }
}
```

### 4. PointDragInteractorStyle.cpp - OnLeftButtonUp()

```cpp
void PointDragInteractorStyle::OnLeftButtonUp()
{
    if (m_dragging) {
        // Reset Shift+Drag mode flag when mouse is released
        if (m_centerline) {
            m_centerline->setAllowFixedPointMove(false);
        }

        m_dragging = false;
        m_dragPointIndex = -1;
        m_constrainedSegmentIndex = -1;
        return;
    }

    vtkInteractorStyleTrackballCamera::OnLeftButtonUp();
}
```

### 5. PointDragInteractorStyle.cpp - OnKeyPress() (ESC handler)

```cpp
// Escape - cancel drag or deselect
if (key == "Escape") {
    // If dragging, cancel the drag and reset flag
    if (m_dragging) {
        qDebug() << "Phase1: ESC pressed - canceling drag";
        if (m_centerline) {
            m_centerline->setAllowFixedPointMove(false);
        }
        m_dragging = false;
        m_dragPointIndex = -1;
        m_constrainedSegmentIndex = -1;
    }
    if (m_visualizer) {
        m_visualizer->setSelectedPoint(-1);
    }
    return;
}
```

### Cách hoạt động

```
User Workflow:
1. Vẽ centerline như bình thường (click để tạo điểm)
2. Sau khi có điểm FIXED:
   - Shift + Left Click vào điểm FIXED/TANGENT → Bắt đầu kéo
   - Arc cập nhật realtime khi kéo (nhờ rebuildSegments())
   - Thả chuột → điểm lock lại tại vị trí mới
3. ANCHOR (điểm neo trên mesh) KHÔNG BAO GIỜ được kéo

Technical Flow:
1. OnLeftButtonDown() detect Shift + pick FIXED/TANGENT
2. setAllowFixedPointMove(true) → cho phép movePoint() chấp nhận FIXED/TANGENT
3. OnMouseMove() gọi movePoint() → thay đổi vị trí → rebuildSegments() → arc update
4. OnLeftButtonUp() gọi setAllowFixedPointMove(false) → lock lại
5. ESC cũng reset flag và cancel drag
```

---

## Testing Checklist

### Basic Functionality - FIXED Points ✅
- [x] Click trái KHÔNG Shift vào FIXED point → không drag, camera rotate
- [x] Click trái CÓ Shift vào FIXED point → drag point, arc update realtime
- [x] Thả chuột → point FIXED lại tại vị trí mới
- [x] Click trái vào FLEXIBLE → drag như bình thường (không cần Shift)
- [x] Click trái vào ANCHOR → không drag (cả có và không Shift)

### Basic Functionality - TANGENT Points (Phase 2B - TODO)
- [ ] Click trái CÓ Shift vào TANGENT point → drag point
- [ ] Kéo TANGENT → center và radius của arc thay đổi realtime
- [ ] TANGENT còn lại vẫn cố định
- [ ] Arc vẫn tiếp tuyến với 2 đường thẳng gốc
- [ ] Thả chuột → TANGENT lock lại tại vị trí mới

### Arc Realtime Update ✅
- [x] Kéo P2 (FIXED giữa P1 và P3) → arc1 (tại P1) và arc2 (tại P2) update realtime
- [ ] Kéo T2 (TANGENT) → center và radius thay đổi, T1 cố định (Phase 2B)
- [x] Tube preview (cyan) follow arc mới
- [x] Góc < threshold → arc biến mất
- [x] Góc >= threshold → arc xuất hiện

### Edge Cases ✅
- [x] ESC khi đang drag → dừng drag
- [x] Drag ra ngoài viewport → vẫn hoạt động
- [x] Drag điểm đầu tiên (không phải ANCHOR) → hoạt động
- [x] Drag điểm cuối cùng khi là FIXED → hoạt động

### Performance ✅
- [x] Arc và tube update mượt khi kéo nhanh
- [x] Không lag hoặc giật

## Lưu ý Quan trọng

1. **ANCHOR không bao giờ được kéo**: ANCHOR là điểm neo trên mesh, cố định tuyệt đối

2. **TANGENT point dragging phức tạp hơn FIXED**: Khi kéo TANGENT, cần tính lại center và radius của arc dựa trên constraints (hướng tiếp tuyến cố định)

3. **Visual feedback**: Có thể thêm highlight điểm khi hover với Shift (future enhancement)

4. **Undo/Redo**: Chưa implement. Nếu cần, thêm vào Phase 3.

5. **Đề xuất implementation**: Làm Phase 2A (FIXED) trước, test xong rồi mới làm Phase 2B (TANGENT)

## Diagram

### Diagram 1: FIXED Point Dragging

```
                    BEFORE                                    AFTER

User action:        Click on FIXED point                     Shift+Click on FIXED point
                           ↓                                          ↓
Check state:        pt.state == FIXED?                       pt.state == FIXED?
                           ↓ YES                                      ↓ YES
Check Shift:        (không check)                            Shift pressed?
                           ↓                                          ↓ YES
Result:             → Camera rotate                          → Start drag
                                                             → setAllowFixedPointMove(true)
                                                                      ↓
                                                             Mouse move:
                                                             → movePoint() succeeds
                                                             → rebuildSegments()
                                                             → arc updates realtime
                                                                      ↓
                                                             Mouse up:
                                                             → setAllowFixedPointMove(false)
                                                             → Point stays FIXED at new pos
```

### Diagram 2: TANGENT Point Dragging

```
TRƯỚC khi kéo:
    P0 ────────── T1 ═══════ T2 ────────── P3
    (FIXED)    (TANGENT)  (TANGENT)    (FIXED)
                    ╲        ╱
                     ╲ arc  ╱
                      ╲    ╱
                    center ● ─── radius R1

User Shift+Click T2 và kéo:
    P0 ────────── T1 ══════════ T2' ────────── P3
    (FIXED)    (TANGENT)     (kéo ra)      (FIXED)
                    ╲            ╱
                     ╲   arc    ╱
                      ╲        ╱
                new center ● ─────── radius R2 (lớn hơn)

Constraints khi tính arc mới:
1. T1 vị trí cố định
2. Hướng tiếp tuyến tại T1 = P0 → T1 (cố định)
3. Hướng tiếp tuyến tại T2' = T2' → P3 (cố định)
4. Center = giao điểm 2 đường vuông góc với tiếp tuyến
5. Radius = |Center - T1| = |Center - T2'|
```
