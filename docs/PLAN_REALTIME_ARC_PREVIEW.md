# Plan: Realtime Arc Preview & Future Edit Mode

## Mục tiêu

1. **Ngắn hạn:** Preview arc realtime khi kéo FLEXIBLE point
2. **Dài hạn:** Cho phép user chỉnh sửa biên dạng sau khi tạo xong (Edit Mode)

---

## Phase 1: Realtime Arc Preview (Hiện tại)

### Vấn đề hiện tại

1. `movePoint()` không gọi `rebuildSegments()` → arc không được tính lại khi kéo
2. Điều kiện `p1.state == PointState::FIXED` chặn việc tính arc cho FLEXIBLE point

### Thay đổi cần thực hiện

#### Step 1.1: Sửa `movePoint()` gọi `rebuildSegments()`

**File:** `src/core/tube/TubeCenterline.cpp`

**Trước:**
```cpp
bool TubeCenterline::movePoint(int index, const gp_Pnt& newPosition)
{
    // ...validation...

    pt.position = newPosition;
    m_needsRebuild = true;

    emit pointMoved(index);
    emit centerlineChanged();
    return true;
}
```

**Sau:**
```cpp
bool TubeCenterline::movePoint(int index, const gp_Pnt& newPosition)
{
    // ...validation...

    pt.position = newPosition;
    rebuildSegments();  // Rebuild để tính arc realtime

    emit pointMoved(index);
    emit centerlineChanged();
    return true;
}
```

#### Step 1.2: Bỏ điều kiện FIXED trong `rebuildSegments()`

**File:** `src/core/tube/TubeCenterline.cpp`

**Trước (line ~404):**
```cpp
else if (m_autoArcEnabled && p1.state == PointState::FIXED) {
    // Auto-arc: calculate angle realtime
    // ...
}
```

**Sau:**
```cpp
else if (m_autoArcEnabled && p1.state != PointState::ANCHOR) {
    // Auto-arc: calculate angle realtime for FIXED and FLEXIBLE points
    // Skip ANCHOR points (usually start/end fixed points)
    // ...
}
```

#### Step 1.3: Xác nhận các điều kiện được giữ lại

Các điều kiện sau VẪN giữ nguyên:

1. `if (i > 0)` - Cần ít nhất 3 điểm để tạo arc (junction cần điểm trước và sau)
2. `if (bendAngle >= m_angleThreshold)` - Chỉ tạo arc khi góc đủ lớn
3. `if (arc.valid)` - Chỉ lưu arc data khi tính toán thành công

### Kết quả mong đợi Phase 1

```
Trước:
P0 (FIXED) → P1 (FIXED) → P2 (FIXED) → P3 (FLEXIBLE kéo)
      ↑           ↑
   arc ✓       arc ✓       arc ✗ (P3 không FIXED)

Sau:
P0 (FIXED) → P1 (FIXED) → P2 (FIXED) → P3 (FLEXIBLE kéo)
      ↑           ↑           ↑
   arc ✓       arc ✓       arc ✓ (realtime preview)
```

---

## Phase 2: Edit Mode Foundation (Chuẩn bị)

### Mục tiêu

Sau khi user tạo xong biên dạng (nhấn Enter/Complete), cho phép quay lại chỉnh sửa bằng cách:
- Kéo điểm để thay đổi vị trí
- Arc tự động cập nhật theo

### Kiến trúc đề xuất

```
┌─────────────────────────────────────────────────────────┐
│                    TubeCenterline                       │
│                                                         │
│  ┌─────────────┐    ┌─────────────┐    ┌─────────────┐ │
│  │ Draw Mode   │    │ Edit Mode   │    │ View Mode   │ │
│  │             │    │             │    │             │ │
│  │ - Add points│    │ - Select pt │    │ - Read only │ │
│  │ - FLEXIBLE  │    │ - Drag pt   │    │ - No modify │ │
│  │   follows   │    │ - Update arc│    │             │ │
│  │   mouse     │    │ - Any point │    │             │ │
│  │             │    │   moveable  │    │             │ │
│  └─────────────┘    └─────────────┘    └─────────────┘ │
│                                                         │
│  Current: Draw Mode only                                │
│  Phase 2: Add Edit Mode                                 │
└─────────────────────────────────────────────────────────┘
```

### Thay đổi cần thiết cho Edit Mode

#### 2.1 Thêm CenterlineEditMode enum

**File:** `src/core/tube/TubeCenterline.h`

```cpp
enum class CenterlineEditMode {
    DRAW,       // Đang vẽ, FLEXIBLE point theo chuột
    EDIT,       // Chỉnh sửa, có thể kéo bất kỳ điểm nào
    VIEW        // Chỉ xem, không cho phép sửa
};
```

#### 2.2 Sửa `movePoint()` cho phép di chuyển mọi point trong Edit Mode

**Hiện tại:**
```cpp
// Can only move FLEXIBLE points
if (pt.state != PointState::FLEXIBLE) {
    return false;
}
```

**Đề xuất cho Edit Mode:**
```cpp
// In DRAW mode: only move FLEXIBLE points
// In EDIT mode: can move FIXED points too (not ANCHOR)
if (m_editMode == CenterlineEditMode::DRAW) {
    if (pt.state != PointState::FLEXIBLE) {
        return false;
    }
} else if (m_editMode == CenterlineEditMode::EDIT) {
    if (pt.state == PointState::ANCHOR) {
        return false;  // ANCHOR luôn cố định
    }
}
```

#### 2.3 Thêm Point Selection cho Edit Mode

**File:** `src/core/tube/TubeCenterline.h`

```cpp
class TubeCenterline : public QObject
{
    // ...existing...

    // Edit mode
    CenterlineEditMode m_editMode = CenterlineEditMode::DRAW;
    int m_selectedPointIndex = -1;  // Điểm đang được chọn để kéo

public:
    void setEditMode(CenterlineEditMode mode);
    CenterlineEditMode editMode() const;

    void selectPoint(int index);
    void deselectPoint();
    int selectedPointIndex() const;

signals:
    void editModeChanged(CenterlineEditMode mode);
    void pointSelected(int index);
    void pointDeselected();
};
```

#### 2.4 UI cho Edit Mode

**File:** `src/ui/RollCageDock.cpp`

```cpp
// Thêm button "Edit Centerline" sau khi hoàn thành vẽ
// Khi click:
//   1. m_activeCenterline->setEditMode(CenterlineEditMode::EDIT)
//   2. Hiển thị các điểm có thể kéo (highlight)
//   3. Click vào điểm để chọn
//   4. Kéo để di chuyển
//   5. Arc tự động cập nhật (đã có từ Phase 1)
```

#### 2.5 Interactor Style cho Edit Mode

**File:** `src/viewer/PointDragInteractorStyle.cpp`

Cần mở rộng để:
- Detect click vào điểm centerline
- Bắt đầu drag operation
- Gọi `movePoint()` khi drag
- Cập nhật visualization realtime

---

## Phase 3: Advanced Edit Features (Tương lai)

### 3.1 Thêm/Xóa điểm trong Edit Mode

```cpp
// Insert point giữa 2 điểm
bool insertPointAfter(int index, const gp_Pnt& position);

// Delete point (không phải ANCHOR)
bool deletePoint(int index);  // Đã có
```

### 3.2 Adjust Bend Radius per Point

```cpp
// Cho phép user set bend radius riêng cho từng điểm
void setBendRadius(int pointIndex, double radius);
double bendRadius(int pointIndex) const;
```

### 3.3 Undo/Redo

```cpp
class CenterlineCommand {
    virtual void execute() = 0;
    virtual void undo() = 0;
};

class MovePointCommand : public CenterlineCommand { /* ... */ };
class InsertPointCommand : public CenterlineCommand { /* ... */ };
class DeletePointCommand : public CenterlineCommand { /* ... */ };

class CenterlineHistory {
    std::stack<CenterlineCommand*> m_undoStack;
    std::stack<CenterlineCommand*> m_redoStack;

    void push(CenterlineCommand* cmd);
    void undo();
    void redo();
};
```

### 3.4 Constraints & Snapping

```cpp
// Snap to grid
void setSnapToGrid(bool enabled, double gridSize);

// Snap to other geometry (mesh surface, other centerlines)
void setSnapToGeometry(bool enabled);

// Constraint: keep segment length
void setSegmentLengthConstraint(int segmentIndex, double length);

// Constraint: keep bend angle
void setBendAngleConstraint(int pointIndex, double angle);
```

---

## Implementation Order

### Immediate (Phase 1)
1. [x] Step 1.1: Sửa `movePoint()` gọi `rebuildSegments()`
2. [x] Step 1.2: Bỏ điều kiện FIXED trong auto-arc
3. [ ] Test: Verify arc preview realtime khi kéo FLEXIBLE point

### Short-term (Phase 2)
4. [ ] Step 2.1: Thêm `CenterlineEditMode` enum
5. [ ] Step 2.2: Sửa `movePoint()` cho Edit Mode
6. [ ] Step 2.3: Thêm point selection
7. [ ] Step 2.4: UI button "Edit Centerline"
8. [ ] Step 2.5: Interactor style cho drag points

### Long-term (Phase 3)
9. [ ] Insert/Delete points
10. [ ] Per-point bend radius
11. [ ] Undo/Redo system
12. [ ] Constraints & Snapping

---

## Testing Checklist

### Phase 1 Tests
- [ ] Vẽ 3 điểm, kéo điểm thứ 3 (FLEXIBLE) → arc tại điểm 2 hiển thị realtime
- [ ] Góc < threshold → không có arc
- [ ] Góc >= threshold → arc xuất hiện
- [ ] Arc direction đúng (không đi ngược)
- [ ] Tube preview (cyan) follow arc đúng

### Phase 2 Tests
- [ ] Hoàn thành vẽ → click Edit → có thể chọn điểm
- [ ] Kéo điểm FIXED → vị trí thay đổi
- [ ] Arc tự động cập nhật khi kéo
- [ ] Không thể kéo điểm ANCHOR
- [ ] Click Done → quay về View mode

---

## Files to Modify

### Phase 1
| File | Changes |
|------|---------|
| `src/core/tube/TubeCenterline.cpp` | `movePoint()`: thêm `rebuildSegments()` |
| `src/core/tube/TubeCenterline.cpp` | `rebuildSegments()`: bỏ điều kiện FIXED |

### Phase 2
| File | Changes |
|------|---------|
| `src/core/tube/TubeCenterline.h` | Thêm `CenterlineEditMode`, selection fields |
| `src/core/tube/TubeCenterline.cpp` | Implement edit mode logic |
| `src/ui/RollCageDock.cpp` | UI cho Edit button |
| `src/viewer/PointDragInteractorStyle.cpp` | Point selection & drag |
| `src/viewer/CenterlineVisualizer.cpp` | Highlight selected point |
