# Roll Cage Tube Drawing Workflow

## Overview

Tài liệu này mô tả workflow vẽ ống (tube) cho Roll Cage Designer, cho phép user tạo centerline của ống bằng cách:
1. Neo điểm đầu vào STL mesh (fixture/jig)
2. Kéo thả điểm tự do trong không gian 3D
3. Cố định điểm và tự động sinh điểm mới
4. Thêm arc/bend giữa các đoạn thẳng

---

## 1. Khái niệm cơ bản

### 1.1 Point Types (Loại điểm)

| Type | Symbol | Mô tả | Có thể di chuyển? |
|------|--------|-------|-------------------|
| **ANCHOR** | 📍 | Điểm gốc, neo vào STL mesh | Không (luôn cố định) |
| **FIXED** | 🔒 | Điểm đã confirm vị trí | Có thể Unlock → FLEXIBLE |
| **FLEXIBLE** | ⭕ | Điểm cuối, đang kéo thả | Luôn kéo được |

### 1.2 Quy tắc

1. **Mỗi tube chỉ có 1 ANCHOR** - điểm đầu tiên được pick trên STL mesh
2. **Luôn có đúng 1 FLEXIBLE** - điểm cuối của chain, user đang kéo
3. **FIXED có thể Unlock** - trở thành FLEXIBLE tạm thời để chỉnh sửa
4. **Khi thay đổi điểm** - rebuild toàn bộ geometry từ điểm đó

---

## 2. Data Structures

### 2.1 CenterlinePoint

```cpp
enum class PointState {
    ANCHOR,     // Neo vào mesh, không thể di chuyển
    FIXED,      // Đã confirm, có thể unlock để edit
    FLEXIBLE    // Đang kéo, chưa confirm
};

struct CenterlinePoint {
    int id;                          // Unique ID
    gp_Pnt position;                 // Vị trí 3D
    PointState state;                // Trạng thái điểm

    // === Chỉ dùng cho ANCHOR ===
    vtkIdType meshCellId = -1;       // Triangle ID trên STL mesh
    double barycentricCoords[3];     // Vị trí trên triangle (u, v, w)

    // === Bend info (nếu có arc tại điểm này) ===
    bool hasBend = false;            // Có bend tại điểm này?
    double bendRadius = 0.0;         // Bend radius (CLR) in mm
};
```

### 2.2 Segment

```cpp
enum class SegmentType {
    LINE,       // Đoạn thẳng
    ARC         // Cung tròn (tangent arc)
};

struct Segment {
    SegmentType type;
    int startPointIdx;               // Index của điểm đầu
    int endPointIdx;                 // Index của điểm cuối
    bool confirmed = false;          // true khi cả 2 điểm đều FIXED/ANCHOR

    // === Chỉ dùng cho ARC ===
    double arcRadius;                // Bán kính cung
    gp_Pnt arcCenter;                // Tâm cung
    double arcAngle;                 // Góc cung (radians)
    gp_Dir arcNormal;                // Normal của mặt phẳng chứa cung
};
```

### 2.3 TubeCenterline

```cpp
struct TubeCenterline {
    int tubeId;                      // ID của tube
    std::vector<CenterlinePoint> points;
    std::vector<Segment> segments;

    // Tube parameters
    double outerDiameter = 50.8;     // OD in mm (default 2")
    double wallThickness = 3.0;      // Wall thickness in mm
    double defaultBendRadius = 75.0; // Default CLR for bends

    // State
    bool isComplete = false;         // true khi user nhấn "Finish"
    bool needsRebuild = true;        // true khi geometry cần rebuild
};
```

---

## 3. Workflow chi tiết

### 3.1 Khởi tạo Tube

```
┌─────────────────────────────────────────────────────────────────┐
│ BƯỚC 1: TẠO TUBE MỚI                                            │
├─────────────────────────────────────────────────────────────────┤
│ 1. User tạo Tube mới trong Roll Cage Designer                  │
│    → Click nút "+" hoặc "Add Tube"                              │
│    → Tube được tạo với state: EMPTY                             │
│                                                                 │
│ 2. User bật Pick mode trên toolbar                              │
│    → Cursor thay đổi thành crosshair                            │
│    → Status: "Click on mesh to set anchor point"                │
└─────────────────────────────────────────────────────────────────┘
```

### 3.2 Đặt điểm Anchor

```
┌─────────────────────────────────────────────────────────────────┐
│ BƯỚC 2: PICK ANCHOR POINT                                       │
├─────────────────────────────────────────────────────────────────┤
│ 3. User click vào STL mesh                                      │
│    → Tạo ANCHOR point (📍) tại vị trí pick                      │
│    → Lưu mesh cell ID và barycentric coords                     │
│    → Tự động sinh FLEXIBLE point (⭕) tại offset position       │
│       (offset = 100mm theo hướng camera hoặc mesh normal)       │
│    → Hiển thị LINE preview giữa 2 điểm                          │
│    → Status: "Drag point to position, then Fix"                 │
│                                                                 │
│ Visualization:                                                  │
│    📍────────────⭕                                              │
│    ANCHOR       FLEXIBLE (draggable)                            │
└─────────────────────────────────────────────────────────────────┘
```

### 3.3 Vẽ Line Segments

```
┌─────────────────────────────────────────────────────────────────┐
│ BƯỚC 3: KÉO VÀ CỐ ĐỊNH ĐIỂM                                     │
├─────────────────────────────────────────────────────────────────┤
│ 4. User kéo FLEXIBLE point (⭕) đến vị trí mong muốn            │
│    → LINE preview update realtime                               │
│    → Hiển thị length của segment                                │
│                                                                 │
│ 5. User nhấn "Fix Point" (hoặc Enter/Double-click)              │
│    → FLEXIBLE (⭕) chuyển thành FIXED (🔒)                      │
│    → LINE segment được confirm                                  │
│    → Tự động sinh FLEXIBLE mới (⭕) làm điểm cuối               │
│       (offset từ điểm vừa fix theo hướng của line trước)        │
│                                                                 │
│ Visualization:                                                  │
│    📍────────🔒────────⭕                                        │
│    ANCHOR   FIXED    FLEXIBLE (new)                             │
│                                                                 │
│ 6. Lặp lại bước 4-5 để tạo thêm segments                        │
│                                                                 │
│ Visualization sau 3 lần fix:                                    │
│    📍────────🔒────────🔒────────🔒────────⭕                    │
│    P1       P2       P3       P4       P5 (flexible)            │
└─────────────────────────────────────────────────────────────────┘
```

### 3.4 Thêm Bend/Arc

```
┌─────────────────────────────────────────────────────────────────┐
│ BƯỚC 4: TẠO ARC (KHI CẦN)                                       │
├─────────────────────────────────────────────────────────────────┤
│ Điều kiện: Phải có ít nhất 2 LINE segments liền kề              │
│                                                                 │
│ 7. User nhấn "Add Bend"                                         │
│    → Vào mode chọn điểm bend                                    │
│    → Highlight các FIXED points có thể thêm bend                │
│                                                                 │
│ 8. User click chọn FIXED point (điểm giao của 2 lines)          │
│    → Hiển thị dialog nhập Bend Radius (CLR)                     │
│    → Default value từ tube settings                             │
│                                                                 │
│ 9. User nhập radius và confirm                                  │
│    → Tính toán tangent arc giữa 2 lines                         │
│    → Sử dụng algorithm từ TangentArcAlgorithm.md                │
│    → Update visualization với arc                               │
│                                                                 │
│ Visualization:                                                  │
│    📍────────🔒╭───╮🔒────────⭕                                 │
│              ╰R=75╯                                              │
│    Line 1    Arc    Line 2                                      │
│                                                                 │
│ Lưu ý:                                                          │
│ - Arc được tính tự động dựa trên góc giữa 2 lines               │
│ - Nếu radius quá lớn (arc không fit), hiển thị warning          │
│ - User có thể adjust radius sau khi tạo                         │
└─────────────────────────────────────────────────────────────────┘
```

### 3.5 Chỉnh sửa (Edit Mode)

```
┌─────────────────────────────────────────────────────────────────┐
│ BƯỚC 5: CHỈNH SỬA ĐIỂM ĐÃ CỐ ĐỊNH                               │
├─────────────────────────────────────────────────────────────────┤
│ 10. User chọn FIXED point (🔒) trong list hoặc click vào 3D     │
│     → Point được highlight                                      │
│     → Nút "Unlock" được enable                                  │
│                                                                 │
│ 11. User nhấn "Unlock"                                          │
│     → FIXED (🔒) chuyển thành FLEXIBLE (⭕) tạm thời            │
│     → Các điểm phía sau tạm thời bị ẩn/mờ                       │
│     → User có thể kéo điểm đến vị trí mới                       │
│                                                                 │
│ 12. User kéo điểm và nhấn "Lock" (hoặc Enter)                   │
│     → FLEXIBLE (⭕) chuyển lại thành FIXED (🔒)                 │
│     → REBUILD toàn bộ geometry từ điểm đó trở đi                │
│     → Các arcs liên quan được recalculate                       │
│     → Các điểm phía sau được restore                            │
│                                                                 │
│ Hoặc: User nhấn "Cancel" (Escape)                               │
│     → Điểm trở về vị trí cũ                                     │
│     → Không có thay đổi                                         │
└─────────────────────────────────────────────────────────────────┘
```

### 3.6 Hoàn thành Tube

```
┌─────────────────────────────────────────────────────────────────┐
│ BƯỚC 6: HOÀN THÀNH                                              │
├─────────────────────────────────────────────────────────────────┤
│ 13. User nhấn "Finish Tube"                                     │
│     → FLEXIBLE cuối cùng (⭕) chuyển thành FIXED (🔒)           │
│     → Đây là điểm cuối của tube                                 │
│     → isComplete = true                                         │
│                                                                 │
│ 14. Tự động Build solid tube geometry với OCCT                  │
│     → Tạo pipe/sweep dọc theo centerline                        │
│     → Áp dụng bend radius tại các điểm có arc                   │
│     → Hiển thị solid tube trong 3D view                         │
│                                                                 │
│ Final visualization:                                            │
│    📍────────🔒╭───╮🔒────────🔒                                 │
│    Start           Bends          End                           │
│    (ANCHOR)       (FIXED)        (FIXED)                        │
└─────────────────────────────────────────────────────────────────┘
```

---

## 4. User Interface

### 4.1 Toolbar

```
┌──────────────────────────────────────────────────────────────┐
│ Tube Drawing Toolbar                                         │
├──────────────────────────────────────────────────────────────┤
│ [Pick Start] - Bắt đầu pick anchor point trên mesh          │
│ [Fix Point]  - Cố định điểm FLEXIBLE hiện tại               │
│ [Unlock]     - Mở khóa điểm FIXED để chỉnh sửa              │
│ [Add Bend]   - Thêm arc/bend tại điểm FIXED                 │
│ [Delete]     - Xóa điểm đang chọn                           │
│ [Finish]     - Hoàn thành tube                              │
│ [Cancel]     - Hủy operation hiện tại                       │
└──────────────────────────────────────────────────────────────┘
```

### 4.2 Properties Panel

```
┌─────────────────────────────────────────┐
│ 🔧 Tube Drawing                         │
├─────────────────────────────────────────┤
│ Tube: Main Hoop                         │
│ OD: [50.8    ] mm                       │
│ Wall: [3.0   ] mm                       │
│ Default CLR: [75.0  ] mm                │
├─────────────────────────────────────────┤
│ Points:                                 │
│ ┌─────────────────────────────────────┐ │
│ │ 📍 P1 (0.0, 0.0, 0.0) ANCHOR        │ │
│ │ 🔒 P2 (100.0, 50.0, 0.0)            │ │
│ │    └─ Bend R=75mm, θ=45°            │ │
│ │ 🔒 P3 (200.0, 100.0, 50.0)          │ │
│ │ ⭕ P4 (250.0, 120.0, 60.0) ← active │ │
│ └─────────────────────────────────────┘ │
├─────────────────────────────────────────┤
│ Current Segment:                        │
│ Type: LINE                              │
│ Length: 65.2 mm                         │
│ Direction: (0.71, 0.57, 0.42)           │
├─────────────────────────────────────────┤
│ Total Length: 285.4 mm                  │
│ Bends: 1                                │
│ Status: Drawing...                      │
└─────────────────────────────────────────┘
```

### 4.3 Context Menu (Right-click on point)

```
┌─────────────────────────┐
│ Edit Point              │
│ ─────────────────────── │
│ Unlock                  │
│ Delete                  │
│ ─────────────────────── │
│ Add Bend Here           │
│ Edit Bend Radius...     │
│ Remove Bend             │
│ ─────────────────────── │
│ Insert Point After      │
│ Split Segment           │
└─────────────────────────┘
```

---

## 5. Keyboard Shortcuts

| Key | Action | Context |
|-----|--------|---------|
| `Enter` / `Space` | Fix Point | Khi có FLEXIBLE point |
| `U` | Unlock | Khi FIXED point được chọn |
| `L` | Lock | Khi đang edit (unlocked) |
| `B` | Add Bend | Khi FIXED point được chọn |
| `Delete` | Delete Point | Khi có point được chọn |
| `Escape` | Cancel | Hủy operation hiện tại |
| `F` | Finish Tube | Khi đang drawing |
| `Ctrl+Z` | Undo | Bất kỳ lúc nào |
| `Ctrl+Y` | Redo | Bất kỳ lúc nào |

---

## 6. Visualization

### 6.1 Point Rendering

| State | Shape | Color | Size |
|-------|-------|-------|------|
| ANCHOR | Diamond (◆) | Red (#FF0000) | 12px |
| FIXED | Square (■) | Blue (#0066CC) | 10px |
| FLEXIBLE | Circle (●) | Green (#00CC00) | 14px |
| Selected | + Glow | Yellow outline | +4px |
| Hover | + Highlight | Lighter shade | +2px |

### 6.2 Segment Rendering

| State | Style | Color | Width |
|-------|-------|-------|-------|
| Confirmed LINE | Solid | Blue (#0066CC) | 2px |
| Preview LINE | Dashed | Green (#00CC00) | 1px |
| ARC | Solid | Orange (#FF9900) | 2px |
| Selected | + Glow | Yellow (#FFFF00) | +1px |

### 6.3 Interactive Elements

- **Drag handle**: Hiển thị khi hover FLEXIBLE point
- **Axis gizmo**: Hiển thị khi đang drag (X=Red, Y=Green, Z=Blue)
- **Distance label**: Hiển thị khoảng cách khi đang drag
- **Angle label**: Hiển thị góc khi gần point có thể tạo bend

---

## 7. Arc Calculation

### 7.1 Tangent Arc Algorithm

Sử dụng algorithm từ [TangentArcAlgorithm.md](./TangentArcAlgorithm.md):

```
Input:
- Line1: P1 → P2 (đoạn trước)
- Line2: P2 → P3 (đoạn sau)
- R: Bend radius (CLR)

Output:
- Arc center
- Arc start point (tangent với Line1)
- Arc end point (tangent với Line2)
- Arc angle

Steps:
1. Tính direction vectors của 2 lines
2. Tính góc giữa 2 lines
3. Tính khoảng cách từ P2 đến tangent points
4. Tính arc center
5. Validate: arc không vượt quá length của lines
```

### 7.2 Validation Rules

1. **Minimum angle**: Góc giữa 2 lines phải >= 10°
2. **Maximum angle**: Góc giữa 2 lines phải <= 170°
3. **Fit check**: Arc phải fit trong cả 2 segments
4. **Radius limit**: R phải <= min(Line1.length, Line2.length) / 2

---

## 8. Undo/Redo Support

### 8.1 Undoable Actions

| Action | Undo Effect |
|--------|-------------|
| Pick Anchor | Remove anchor and flexible point |
| Fix Point | Revert to FLEXIBLE, remove new FLEXIBLE |
| Unlock Point | Revert to FIXED |
| Move Point | Restore previous position |
| Add Bend | Remove bend |
| Edit Bend | Restore previous radius |
| Delete Point | Restore point and connected segments |
| Finish Tube | Revert isComplete, restore FLEXIBLE |

### 8.2 Command Pattern

```cpp
class FixPointCommand : public QUndoCommand {
    TubeCenterline* m_centerline;
    int m_pointIndex;
    gp_Pnt m_position;

public:
    void redo() override {
        // Change state to FIXED
        // Create new FLEXIBLE point
    }

    void undo() override {
        // Remove new FLEXIBLE point
        // Change state back to FLEXIBLE
    }
};
```

---

## 9. Edge Cases

### 9.1 Xóa điểm giữa chain

```
Trước: 📍──🔒──🔒──🔒──⭕
              ↑ delete P3

Sau:   📍──🔒──────🔒──⭕
       Segments được merge
       Arc tại P3 bị xóa
```

### 9.2 Unlock điểm có bend

```
Trước: 📍──🔒╭─╮🔒──⭕
              ↑ unlock P2

Khi unlock:
- Arc tạm thời bị ẩn
- User điều chỉnh vị trí P2
- Khi lock lại, arc được recalculate
```

### 9.3 Chain quá ngắn cho arc

```
Nếu user set R=100mm nhưng segment chỉ dài 50mm:
→ Hiển thị warning
→ Đề xuất maximum R có thể dùng
→ User confirm hoặc adjust
```

---

## 10. Implementation Notes

### 10.1 Files cần tạo/sửa

```
src/
├── core/
│   └── tube/
│       ├── CenterlinePoint.h      # Point structure
│       ├── TubeCenterline.h       # Centerline container
│       └── TubeCenterline.cpp
├── viewer/
│   ├── CenterlineVisualizer.h     # VTK visualization
│   ├── CenterlineVisualizer.cpp
│   ├── PointDragInteractor.h      # Drag interaction
│   └── PointDragInteractor.cpp
├── ui/
│   ├── TubeDrawingPanel.h         # UI panel
│   └── TubeDrawingPanel.cpp
└── commands/
    └── CenterlineCommands.h       # Undo/Redo commands
    └── CenterlineCommands.cpp
```

### 10.2 Dependencies

- **VTK**: Point/line visualization, picking, drag interaction
- **OCCT**: Arc calculation, solid tube generation
- **Qt**: UI, undo/redo framework

### 10.3 Performance Considerations

- Realtime preview: Chỉ update affected segments
- Large tubes: Use LOD for visualization
- Undo stack: Limit history size (e.g., 50 commands)

### 10.4 VTK Implementation Details

#### 10.4.1 Picker Selection

| Picker Type | Use Case | Notes |
|-------------|----------|-------|
| `vtkCellPicker` | Pick ANCHOR point on STL mesh | Returns cellId, position, parametric coords |
| `vtkPointPicker` | Select existing centerline points | Pick nearest vertex |
| `vtkWorldPointPicker` | Free-space picking for FLEXIBLE | Always returns a position |

**Recommended approach**: Use `vtkCellPicker` for mesh picking với tolerance setting:

```cpp
vtkNew<vtkCellPicker> cellPicker;
cellPicker->SetTolerance(0.005);  // Adjust based on mesh density
cellPicker->Pick(clickX, clickY, 0, renderer);

if (cellPicker->GetCellId() >= 0) {
    double* pos = cellPicker->GetPickPosition();
    vtkIdType cellId = cellPicker->GetCellId();
    // Store position and cellId for ANCHOR point
}
```

#### 10.4.2 Barycentric Coordinates for Mesh Anchoring

Để ANCHOR point luôn "dính" vào mesh khi mesh transform:

```cpp
#include <vtkTriangle.h>
#include <vtkCellLocator.h>

// Khi pick point trên mesh:
void computeBarycentricCoords(vtkPolyData* mesh, vtkIdType cellId,
                              const double pickPos[3], double baryCoords[3])
{
    vtkCell* cell = mesh->GetCell(cellId);
    if (cell->GetCellType() == VTK_TRIANGLE) {
        double p0[3], p1[3], p2[3];
        cell->GetPoints()->GetPoint(0, p0);
        cell->GetPoints()->GetPoint(1, p1);
        cell->GetPoints()->GetPoint(2, p2);

        vtkTriangle::BarycentricCoords(pickPos, p0, p1, p2, baryCoords);
    }
}

// Khi cần reconstruct position (e.g., after mesh transform):
void reconstructFromBarycentric(vtkPolyData* mesh, vtkIdType cellId,
                                const double baryCoords[3], double outPos[3])
{
    vtkCell* cell = mesh->GetCell(cellId);
    double p0[3], p1[3], p2[3];
    cell->GetPoints()->GetPoint(0, p0);
    cell->GetPoints()->GetPoint(1, p1);
    cell->GetPoints()->GetPoint(2, p2);

    for (int i = 0; i < 3; i++) {
        outPos[i] = baryCoords[0] * p0[i] +
                    baryCoords[1] * p1[i] +
                    baryCoords[2] * p2[i];
    }
}
```

#### 10.4.3 Custom InteractorStyle Pattern

Subclass `vtkInteractorStyleTrackballCamera` để handle picking và dragging:

```cpp
class PointDragInteractorStyle : public vtkInteractorStyleTrackballCamera
{
public:
    static PointDragInteractorStyle* New();
    vtkTypeMacro(PointDragInteractorStyle, vtkInteractorStyleTrackballCamera);

    void OnLeftButtonDown() override {
        int* clickPos = this->GetInteractor()->GetEventPosition();

        if (m_pickMode == PickMode::ANCHOR) {
            pickAnchorOnMesh(clickPos[0], clickPos[1]);
        } else if (m_pickMode == PickMode::SELECT) {
            selectNearestPoint(clickPos[0], clickPos[1]);
        }

        // Call parent for normal camera rotation
        vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
    }

    void OnMouseMove() override {
        if (m_isDragging && m_draggedPointIndex >= 0) {
            updateDraggedPointPosition();
            return;  // Don't rotate camera while dragging
        }
        vtkInteractorStyleTrackballCamera::OnMouseMove();
    }

    void OnLeftButtonUp() override {
        if (m_isDragging) {
            finalizeDrag();
            m_isDragging = false;
        }
        vtkInteractorStyleTrackballCamera::OnLeftButtonUp();
    }

private:
    enum class PickMode { ANCHOR, SELECT, DRAG };
    PickMode m_pickMode = PickMode::SELECT;
    bool m_isDragging = false;
    int m_draggedPointIndex = -1;
};

vtkStandardNewMacro(PointDragInteractorStyle);
```

#### 10.4.4 Display to World Coordinate Conversion

Chuyển đổi tọa độ khi drag point trong không gian 3D:

```cpp
void displayToWorld(vtkRenderer* renderer, int displayX, int displayY,
                    double worldPos[3], double referenceZ = 0.0)
{
    // Get focal point depth for Z reference
    double focalPoint[3];
    renderer->GetActiveCamera()->GetFocalPoint(focalPoint);
    renderer->SetWorldPoint(focalPoint[0], focalPoint[1], focalPoint[2], 1.0);
    renderer->WorldToDisplay();
    double* displayCoords = renderer->GetDisplayPoint();
    double depth = displayCoords[2];  // Use focal plane depth

    // Convert display to world
    renderer->SetDisplayPoint(displayX, displayY, depth);
    renderer->DisplayToWorld();
    double* worldCoords = renderer->GetWorldPoint();

    if (worldCoords[3] != 0.0) {
        worldPos[0] = worldCoords[0] / worldCoords[3];
        worldPos[1] = worldCoords[1] / worldCoords[3];
        worldPos[2] = worldCoords[2] / worldCoords[3];
    }
}
```

#### 10.4.5 Axis/Plane Constraints

Constraint point movement theo axis hoặc plane:

```cpp
enum class ConstraintMode {
    FREE,           // No constraint
    AXIS_X,         // Lock to X axis
    AXIS_Y,         // Lock to Y axis
    AXIS_Z,         // Lock to Z axis
    PLANE_XY,       // Lock to XY plane
    PLANE_XZ,       // Lock to XZ plane
    PLANE_YZ        // Lock to YZ plane
};

void applyConstraint(const double originalPos[3], double newPos[3],
                     ConstraintMode mode)
{
    switch (mode) {
        case ConstraintMode::AXIS_X:
            newPos[1] = originalPos[1];
            newPos[2] = originalPos[2];
            break;
        case ConstraintMode::AXIS_Y:
            newPos[0] = originalPos[0];
            newPos[2] = originalPos[2];
            break;
        case ConstraintMode::AXIS_Z:
            newPos[0] = originalPos[0];
            newPos[1] = originalPos[1];
            break;
        case ConstraintMode::PLANE_XY:
            newPos[2] = originalPos[2];
            break;
        case ConstraintMode::PLANE_XZ:
            newPos[1] = originalPos[1];
            break;
        case ConstraintMode::PLANE_YZ:
            newPos[0] = originalPos[0];
            break;
        default:
            break;  // FREE - no constraint
    }
}
```

**Keyboard modifiers** (đề xuất):
- `Shift` + drag: Constraint to nearest axis
- `Ctrl` + drag: Constraint to plane perpendicular to camera
- `Alt` + drag: Snap to grid

#### 10.4.6 Qt QUndoStack Integration

```cpp
#include <QUndoStack>
#include <QUndoCommand>

class MovePointCommand : public QUndoCommand
{
public:
    MovePointCommand(TubeCenterline* centerline, int pointIndex,
                     const gp_Pnt& oldPos, const gp_Pnt& newPos,
                     QUndoCommand* parent = nullptr)
        : QUndoCommand(parent)
        , m_centerline(centerline)
        , m_pointIndex(pointIndex)
        , m_oldPos(oldPos)
        , m_newPos(newPos)
    {
        setText(QString("Move Point %1").arg(pointIndex));
    }

    void undo() override {
        m_centerline->points[m_pointIndex].position = m_oldPos;
        m_centerline->needsRebuild = true;
        emit m_centerline->pointMoved(m_pointIndex);
    }

    void redo() override {
        m_centerline->points[m_pointIndex].position = m_newPos;
        m_centerline->needsRebuild = true;
        emit m_centerline->pointMoved(m_pointIndex);
    }

    int id() const override { return 1001; }  // For command merging

    bool mergeWith(const QUndoCommand* other) override {
        // Merge consecutive moves of same point
        auto* moveCmd = dynamic_cast<const MovePointCommand*>(other);
        if (!moveCmd || moveCmd->m_pointIndex != m_pointIndex)
            return false;
        m_newPos = moveCmd->m_newPos;
        return true;
    }

private:
    TubeCenterline* m_centerline;
    int m_pointIndex;
    gp_Pnt m_oldPos;
    gp_Pnt m_newPos;
};

// Usage in interactor:
void PointDragInteractor::finalizeDrag() {
    if (m_undoStack && m_draggedPointIndex >= 0) {
        m_undoStack->push(new MovePointCommand(
            m_centerline, m_draggedPointIndex,
            m_dragStartPos, m_currentPos));
    }
}
```

#### 10.4.7 Point Visualization with vtkGlyph3D

```cpp
#include <vtkGlyph3D.h>
#include <vtkSphereSource.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkUnsignedCharArray.h>

void CenterlineVisualizer::setupPointGlyphs()
{
    // Create glyph sources for different point states
    vtkNew<vtkSphereSource> anchorGlyph;
    anchorGlyph->SetRadius(8.0);
    anchorGlyph->SetPhiResolution(16);
    anchorGlyph->SetThetaResolution(16);

    vtkNew<vtkCubeSource> fixedGlyph;
    fixedGlyph->SetXLength(10.0);
    fixedGlyph->SetYLength(10.0);
    fixedGlyph->SetZLength(10.0);

    vtkNew<vtkSphereSource> flexibleGlyph;
    flexibleGlyph->SetRadius(12.0);

    // Create points data
    vtkNew<vtkPoints> points;
    vtkNew<vtkUnsignedCharArray> colors;
    colors->SetNumberOfComponents(3);
    colors->SetName("Colors");

    // Add points with colors based on state
    for (const auto& pt : centerline.points) {
        points->InsertNextPoint(pt.position.X(), pt.position.Y(), pt.position.Z());

        unsigned char color[3];
        switch (pt.state) {
            case PointState::ANCHOR:
                color[0] = 255; color[1] = 0; color[2] = 0;    // Red
                break;
            case PointState::FIXED:
                color[0] = 0; color[1] = 102; color[2] = 204;  // Blue
                break;
            case PointState::FLEXIBLE:
                color[0] = 0; color[1] = 204; color[2] = 0;    // Green
                break;
        }
        colors->InsertNextTypedTuple(color);
    }

    vtkNew<vtkPolyData> pointsData;
    pointsData->SetPoints(points);
    pointsData->GetPointData()->SetScalars(colors);

    // Setup glyph3D
    vtkNew<vtkGlyph3D> glypher;
    glypher->SetInputData(pointsData);
    glypher->SetSourceConnection(flexibleGlyph->GetOutputPort());
    glypher->SetColorModeToColorByScalar();
    glypher->Update();
}
```

---

## 11. Future Enhancements

1. **Snap to grid**: Điểm snap vào grid 3D
2. **Snap to axis**: Constraint theo X/Y/Z axis
3. **Copy/Mirror tube**: Duplicate tube với transform
4. **Import centerline**: Import từ file CSV/JSON
5. **Auto-route**: Tự động tìm đường tránh obstacles
6. **Tube intersection**: Detect và handle tube crossings

---

## Revision History

| Version | Date | Author | Changes |
|---------|------|--------|---------|
| 1.0 | 2024-01-13 | AI Assistant | Initial draft |
| 1.1 | 2024-01-13 | AI Assistant | Added VTK Implementation Details (Section 10.4) |
