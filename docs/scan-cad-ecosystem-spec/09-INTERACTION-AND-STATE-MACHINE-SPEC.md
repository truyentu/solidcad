# 09 — Đặc Tả Cơ Chế Tương Tác, UI–Workflow & Máy Trạng Thái Lệnh (Interaction & State Machine Spec)

- **Ngày lập:** 2026-11-24
- **Phiên bản:** `1.0 — Interaction Mechanics & Tool Lifecycle Spec`
- **Tài liệu liên kết:** [06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md](06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md) | [07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md](07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md) | [08-MASTER-ROADMAP.md](08-MASTER-ROADMAP.md) | [10-GEOMETRY-AND-MATH-ALGORITHMS-SPEC.md](10-GEOMETRY-AND-MATH-ALGORITHMS-SPEC.md)
- **Mục đích:** Giải quyết dứt điểm câu hỏi *"Khung giao diện Fusion 360 5 vùng có khớp 100% với quy trình thiết kế từ STL đến máy cắt/uốn không, và từng cụm function vận hành theo chuỗi thao tác chuột/phím/preview nào?"*.

---

## 1. Kiểm Chứng Khớp 1-1: Giao Diện 5 Vùng ↔ Luồng Công Việc Thực Tế

Một phần mềm CAD mạnh nhưng phải chuyển Tab liên tục hoặc lẫn lộn trạng thái chuột sẽ làm người dùng cực kỳ mệt mỏi. Dưới đây là cơ chế khóa khớp giữa **5 Vùng UI Fusion 360** (`DEC-SC-019`) với **6 bước làm việc ngoài xưởng**:

| Chặng Workflow | Vùng UI Kích Hoạt Chính | Cơ Chế Giảm Thao Tác Thừa (Zero Friction) |
|---|---|---|
| **1. Nạp & Chuẩn bị STL** | `Tab 1` + **HUD Đỉnh 3D** | Vừa chọn file `.stl`, thẻ `Floating Command Card` hiện ngay kích thước bao (`BBox mm/inch`) trước khi chốt nạp. Các nút dùng liên tục (`STL Opacity %`, `Lock STL`, `Crop Box`, `Live Slice`, `Measure`) nằm cố định trên **HUD Đỉnh 3D** nên không bao giờ phải quay ngược về Tab 1 để bật/tắt. |
| **2. Trích xuất Chuẩn STL** | `Tab 2` + **Floating Card** | Mọi công cụ Fit (`Plane / Cylinder / Stud / Sphere`) dùng chung 1 cơ chế `PickSlot` thông minh: bấm nút lệnh → chuột tự đổi sang chế độ chọn mặt trước STL (`Camera-Facing`) → quét/click là hiện ngay bản đồ màu inlier + sai số `RMS (mm)` → `Enter` chốt thành Datum. |
| **3. Vẽ Sketch 2D trên Plane** | **Tab Ngữ Cảnh `[SKETCH 2D]`** | Không cần lục menu: click bất kỳ `Plane` hay `Solid Face` nào → bấm ngay nút nổi **`[Sketch Here]`** ngay trên 3D → giao diện tự bật Tab ngữ cảnh `[SKETCH 2D]` kèm nút xanh `Finish Sketch`, camera tự xoay vuông góc mặt phẳng, tự bật `Live Section Slice` và tự bật `Auto-Clip Foreground` (ẩn STL chắn trước mắt). |
| **4. Dựng 3D Bracket / Part** | `Tab 3` + **3D Gizmo** | Rời Sketch, chỉ cần click vào miền kín (tự tô xanh) → hiện ngay mũi tên 3D kéo thả `Extrude/Cut` cùng `Floating Command Card` tự sinh thông số (có ngay chế độ `Up-to-STL + Weld Gap`). |
| **5. Khung Ống & Cắt Ngàm** | `Tab 4` + **On-Canvas Mini-Bar** | Khi chạy `2-Click Quick Notch`, không cần rời mắt khỏi mối nối ống: click Ống 1 → click Ống 2 → thanh mini-bar nổi ngay tại giao điểm `[⇄ Flip | Cope/Miter | Gap | ID/OD]` cho phép chỉnh tức thì và bấm tiếp cặp ống tiếp theo. |
| **6. Kiểm Tra & Xuất CAM** | `Tab 5` + **Workspace `FABRICATE`** | Gạt `Workspace Switcher` góc trái sang `FABRICATE / CAM` → Viewport tự chia đôi: Trái xem `Ống 3D + Bảng YBC`, Phải xem `Phôi thẳng trải Laser + Xếp cây 6m` (nhận từ `ITubeUnfoldAdapter`) trước khi bấm 1 nút xuất `Production Pack` hoặc `.tcjob`. |

---

## 2. Máy Trạng Thái Toàn Cục (`Application Interaction State Machine`)

Để chấm dứt tình trạng tranh chấp sự kiện chuột giữa xoay camera VTK, vẽ Sketch 2D, kéo Gizmo và chọn lưới STL (lỗi phổ biến của `MainWindow.cpp` cũ), toàn bộ Tầng 4 vận hành qua đúng **1 máy trạng thái tập trung (`InteractionCoordinator`)**:

```mermaid
stateDiagram-v2
    [*] --> Idle3D

    Idle3D --> ToolPicking : "Click Command trên Ribbon / Shortcut"
    Idle3D --> SketchEdit2D : "Chọn Plane/Face -> [Sketch Here]"
    Idle3D --> FabricateCAM : "Đổi Workspace sang FABRICATE"

    state ToolActive {
        ToolPicking --> PreviewReady : "Đủ PickSlot bắt buộc"
        PreviewReady --> PreviewReady : "Sửa tham số / Kéo Gizmo / Đổi Pick"
        PreviewReady --> Validating : "Bấm OK / Enter"
        Validating --> PreviewReady : "Lỗi hình học (hiện Diagnostic Banner)"
        Validating --> Committing : "Hợp lệ (BRepCheck & DFM OK)"
    }

    Committing --> Idle3D : "Push QUndoCommand + Xóa Preview"
    Committing --> ToolPicking : "Chế độ Continuous Repeat (VD: 2-Click Notch)"
    ToolActive --> Idle3D : "Bấm Cancel / Esc (dọn sạch Preview)"

    state SketchEdit2D {
        SketchIdle --> SketchToolActive : "Chọn Line/Circle/SmartFit/Dim"
        SketchToolActive --> SketchIdle : "Hoàn tất nét hoặc Esc"
    }

    SketchEdit2D --> Idle3D : "Bấm [Finish Sketch] (khôi phục STL & camera)"
    FabricateCAM --> Idle3D : "Đổi Workspace về DESIGN"
```

### Quy ước Điều Khiển Chuột & Phím Bất Biến (Hỗ trợ Preset Fusion 360 / SolidWorks)
- **Điều hướng Camera (luôn ưu tiên mượt ở mọi trạng thái):** Giữa chuột (`MMB`) = Pan, `Shift + MMB` (hoặc `RMB` ở preset SolidWorks) = Orbit, Con lăn = Zoom tại vị trí con trỏ.
- **Chọn đối tượng (`LMB`):** Chuyển qua `SelectionArbitrator` theo bộ lọc của công cụ đang chạy; `Shift + LMB` = thêm/bớt chọn; giữ `LMB` `0.5s` (hoặc `Alt + Wheel`) = bật danh sách **`Select Other`** để chọn mặt/cạnh/ống nằm khuất phía sau lưới STL.
- **Phím tắt phổ quát:**
  - `Enter`: Commit lệnh hiện hành (nếu đang ở `PreviewReady`).
  - `Esc`: Nhấn lần 1 = Hủy `IInteractiveTool` đang chạy (dọn sạch preview actors); nhấn lần 2 ở `Idle3D` = Bỏ chọn toàn bộ (`Clear Selection`).
  - `Ctrl+Z / Ctrl+Y`: Undo / Redo nguyên tử qua `QUndoStack` (tự hủy lệnh tạm trước khi Undo để tránh hỏng trạng thái).
  - `[X]` trong Sketch = bật/tắt đường gióng `Construction`; `[S]` = bật hộp tìm kiếm nhanh lệnh.

---

## 3. Bộ Phân Giải Bắt Điểm 5 Tầng (`SelectionArbitrator` — Tầng 3)

Trên một màn hình có đồng thời **lưới STL 7.3 triệu tam giác**, **Datum Planes**, **B-Rep Bodies**, **Tubes** và **3D Gizmos**, việc dùng 1 `vtkCellPicker` đơn lẻ sẽ luôn bắt nhầm vào vỏ STL chắn phía trước. `SelectionArbitrator` giải quyết bằng cơ chế **Lọc theo Mặt Nạ + Xếp Hạng 5 Tầng**:

```text
Sự kiện Di chuột / Click (x_screen, y_screen)
        │
        ▼
[1. Active Tool SelectionMask]  (VD: Fillet chỉ mở Edge; 2-Click Notch chỉ mở TubeBody;
        │                        FitPlane chỉ mở RawMeshFrontFacing)
        ▼
[2. Multi-Layer Hit Collector]  (Bắn tia qua Gizmo -> Datum/Sketch -> B-Rep -> STL BVH
        │                        trong bán kính dung sai màn hình snapRadius = 10 px)
        ▼
[3. Priority Arbitration]
        ├─ Tầng 1 (Cao nhất): 3D Manipulation Gizmo Handles (mũi tên kéo, mặt Crop Box)
        ├─ Tầng 2: Vertices / Datum Points / Hole Centers / Tube Endpoints & Intersections
        ├─ Tầng 3: Datum Axes / Sketch Curves / B-Rep Edges / Tube Centerlines
        ├─ Tầng 4: Datum Planes / Closed Sketch Profiles / B-Rep Faces / Tube Bodies
        └─ Tầng 5 (Thấp nhất): Reference STL Mesh Triangles (chỉ bật khi HUD Lock STL = OFF)
        │
        ▼
[4. Hover Feedback] -> Tô sáng đối tượng thắng (Xanh lam #0696D7) + Tooltip tên & tọa độ
```

- **Quy tắc an toàn khi khóa STL (`STL Lock` trên HUD):** Khi người dùng đã trích xong chuẩn và bật nút khóa STL trên HUD, Tầng 5 bị loại hoàn toàn khỏi vòng pick → chuột bấm xuyên qua vỏ xe STL mà chọn thẳng Bracket hoặc ống phía trong cực nhanh!

---

## 4. Hợp Đồng Giao Diện Động: `PropertySchema → FloatingCommandCard` & `Adaptive Mini-Bar`

Để 48 functions có giao diện đồng nhất chuẩn Fusion 360 mà không phải viết tay 48 form Qt:

### 4.1. Các loại trường chuẩn trong `PropertySchema`
Mỗi `IInteractiveTool` trả về một danh sách `PropertyField` để `FloatingCommandCard` tự dựng UI:
1. **`PickSlotField`** (`key`, `label`, `selectionMask`, `minCount`, `maxCount`, `autoAdvance`):
   - Hiển thị thanh chọn màu xanh nhạt khi đang active (như Fusion 360).
   - **`autoAdvance = true`:** Ngay khi người dùng click đủ số đối tượng cho `PickSlot #1` (ví dụ *Chọn Ống bị cắt*), focus tự động nhảy sang `PickSlot #2` (*Chọn Ống cắt*) mà không cần đưa chuột sang hộp thoại click lại!
2. **`NumericExprField`** (`key`, `label`, `unit` (`mm`/`deg`), `min`, `max`, `step`, `defaultVal`):
   - Hỗ trợ gõ trực tiếp phép tính đơn giản (ví dụ `48.3/2 + 1.5`, `3 * 25.4` cho hệ inch) và tự quy đổi về `mm`.
3. **`SegmentedToggleField`** (`key`, `options[]` kèm icon nhỏ): Ví dụ `New Body / Join / Cut`, `Blind / Symmetric / Up-to-STL`, `Laser ID / OD`.
4. **`CheckboxField` / `SliderField`**: Ví dụ `Front-Facing Only`, `Auto-Clip Foreground`, `Brush Radius (mm)`.
5. **`LiveMetricBanner` (Read-Only):** Hiển thị phản hồi tính toán trực tiếp ngay trong thẻ lệnh (ví dụ: `RMS = 0.06 mm | Inliers: 1,420 pts | OK` hoặc cảnh báo đỏ `Min Clamp = 42 mm < 65 mm`).

### 4.2. Thanh Nổi Ngữ Cảnh Ngay Tại Đối Tượng (`On-Canvas Adaptive Mini-Bar` — kiểu Shapr3D)
Khi ở trạng thái `Idle3D` và người dùng chọn 1 đối tượng, một thanh công cụ nổi siêu gọn (3–4 nút, độ mờ tinh tế) xuất hiện cách con trỏ `24 px`:
- **Chọn `DatumPlane` / `Planar B-Rep Face`:** `[✏️ Sketch Here]  [✂️ Live Slice]  [⇅ Offset Plane]`
- **Chọn `Closed Sketch Profile`:** `[⬆ Extrude / Cut]  [🔄 Revolve]`
- **Chọn `Solid Edge`:** `[╭ Fillet]  [⟋ Chamfer]`
- **Chọn `Solid Face` (không đang mở Sketch):** `[↔ Push-Pull]  [◎ Hole]  [✏️ Sketch Here]`
- **Chọn `Tube Joint` (hoặc ngay sau Click 2 của `2-Click Notch`):** `[⇄ Flip Keep]  [Cope | Miter]  [Gap: 0.0 mm]  [Laser: ID | OD]`

---

## 5. Kịch Bản Vận Hành Chi Tiết (`Step-by-Step`) cho 8 Cụm Lệnh Chủ Lực

### Cụm A — Nạp STL, Hiệu Chuẩn Thước Kẹp & `Workzone Crop Box` (`01, 03, 04, 07, 46a`)
1. `Activate (01)`: Mở hộp thoại chọn file `.stl` → đọc header + bounding box nhanh (`< 0.5s`) → hiện `BBox (X × Y × Z)` và gợi ý đơn vị (`mm / inch / m`).
2. `Background Load`: Tạo `ImmutableRawMesh + BVH` (Tầng 1) và `DisplayLodMesh` (Tầng 3) trên luồng nền có thanh tiến độ ở Status Bar (UI không đóng băng).
3. `2-Point Caliper (03)`: `PickSlot #1` (Điểm A trên STL) → `PickSlot #2` (Điểm B trên STL) → hiện đường thước vàng đo khoảng cách hiện tại `L_raw` → người dùng gõ khoảng cách thực tế đo bằng thước kẹp `L_real` → preview tỷ lệ `scale = L_real / L_raw` → `Commit` cập nhật hệ số scale vào `ScanTransform` (bảo toàn file STL gốc).
4. `Crop Box (04)`: Bật hộp 6 mặt bán trong suốt bao quanh vùng làm việc → kéo trực tiếp 6 tay cầm Gizmo trên 3D → toàn bộ hiển thị LOD và truy vấn Fit/Live Slice tự giới hạn trong hộp này để đạt 60 FPS.

### Cụm B — Chọn Vùng Chống Xuyên Vách & Trích Xuất Chuẩn STL (`09–17`)
1. `Activate (15 Fit Plane)`: Mở `FloatingCommandCard` với `Mode = [Magic Wand | Paint Brush | 3-Point]`, `Front-Facing Only = ON`, `Angle Tolerance = 15°`.
2. `Pick & Live Preview`: Click hoặc quét cọ lên mặt tôn/bích trên STL → vùng tam giác inlier sáng màu tím/xanh, hiển thị mặt phẳng preview màu vàng hổ phách (`#F59E0B`) kèm mũi tên pháp tuyến và `LiveMetricBanner` (`RMS`, `Max Error`, `Inlier %`).
3. `Validate & Commit`: Nếu số điểm `< 3` hoặc đồng phẳng suy biến → báo đỏ không cho Commit; nếu đạt → `Enter` lưu `DatumPlane` kèm lịch sử tham số & metadata sai số `RMS` vào `PartDocument` và `Timeline`.
4. Tương tự cho **`1-Click Stud/Bolt (11)`**: chỉ cần **1 cú click** vào thân bu-lông nhô ra → hệ thống tự khoanh trụ + mặt bích chân → hiện đồng thời `DatumAxis (trục ốc)`, `DatumPoint (tâm gốc)` và gợi ý kích thước ren (`M8 / M10...`) → `Enter` tạo ngay bộ đôi chuẩn.

### Cụm C — `Live Section Slice` & Chu Trình Vẽ `Sketch 2D` (`18–30`)
1. `Enter Sketch`: Click `Plane` → bấm `[Sketch Here]`:
   - Camera nội suy mượt (`250 ms`) xoay vuông góc nhìn thẳng vào mặt phẳng.
   - `Live Section Slicer` tự cắt `ImmutableRawMesh` theo mặt phẳng Sketch (trong phạm vi `Crop Box`) tạo các đường biên màu đỏ gạch (`#E0533C`) bám đúng trên mặt phẳng vẽ.
   - Nếu toggle `Auto-Clip Foreground = ON` trên HUD: đặt `vtkPlane` cắt ẩn toàn bộ phần STL nằm phía trước mặt phẳng Sketch về phía camera (không bao giờ bị vỏ xe che khuất nét vẽ!).
2. `Draw & Smart Fit (23)`: Chọn `Smart Fit` → quét chuột qua 1 đoạn vết cắt đỏ gạch của STL → hệ thống tự phân tích và đề xuất biến đoạn đó thành `Line` hoặc `Arc/Circle` màu lam + tự bắt trùng tâm/đầu mút với nét kề.
3. `Constrain & Profile Shade (29, 30)`: Mỗi thao tác kéo/ràng buộc gọi `SolveSpace` giải tức thì (`< 5 ms`); hiển thị trạng thái `DOF = 0 (Fully Constrained)` ở Status Bar; mọi miền kín tự động tô nền lam nhạt để người dùng biết ngay biên dạng đã kín hay còn hở góc (nếu hở, chấm cam nhấp nháy tại 2 đầu mút hở).
4. `Finish Sketch`: Lưu trạng thái Sketch vào 1 transaction `Undo`, tắt `Auto-Clip Foreground`, trả về `Idle3D` với các miền kín sẵn sàng cho `Extrude`.

### Cụm D — `Unified Extrude / Cut` với `Up-to-STL + Offset Gap` (`31`)
1. `Activate`: Nếu đã chọn sẵn miền kín trước khi bấm lệnh → tự điền vào `PickSlot: Profiles` và hiện ngay mũi tên 3D Gizmo kéo ra `10 mm` mặc định.
2. `Pick & Preview`:
   - Kéo mũi tên 3D hoặc gõ số trực tiếp tại ô nổi cạnh mũi tên.
   - Chế độ `Operation` tự thông minh đoán: kéo vào trong một body có sẵn → tự chuyển sang `Cut` (preview đỏ trong suốt); kéo ra ngoài hoặc chưa có body → `New Body / Join` (preview xanh lam `#0696D7`).
   - Khi chọn `Extent = Up-to-STL`: hiện thêm ô `Weld Offset Gap (mm)` (mặc định `1.0 mm` hoặc `0.0 mm`) → preview khối đùn tự ôm sát theo bề mặt thực của STL và chừa đúng khe hở hàn.
3. `Commit`: Gọi `PartDocument::applySolidFeature()` cập nhật `BodyRegistry` (tiêu thụ body cũ nếu Join/Cut, giữ nguyên `bodyId`) + ghi 1 node trên Timeline.

### Cụm E — `Hole Wizard + Virtual Wrench Clearance` & `Split Body` (`34, 37`)
1. `Hole Wizard (34)`: Click mặt phẳng đặt lỗ → thả 1 hoặc nhiều tâm lỗ (tự snap vào `DatumPoint` tâm bu-lông trích từ STL!) → chọn chuẩn ốc (`M6 / M8 / M10 / M12`, `Clearance / Tap / Counterbore`) → bật công tắc **`Show Wrench Clearance`** → hiện hình trụ bóng mờ màu vàng biểu diễn đầu khẩu tuýp + cần xiết; nếu bóng mờ chạm vào khung ống hoặc vỏ STL, vùng va chạm sáng đỏ ngay lúc preview!
2. `Split Body (37)`: `PickSlot #1` (Body cần tách) → `PickSlot #2` (Mặt phẳng cắt / DatumPlane) → nhập `Split Kerf / Clamp Gap (mm)` (tùy chọn cho cùm kẹp 2 nửa cần khe siết ốc) → `Enter` tách thành 2 `SolidBody` độc lập trên Scene Browser.

### Cụm F — Đi Tuyến Khung Ống `BentTube` & `CutWeldMember` (`41, 42, 47a`)
1. `Activate (41 Route BentTube)`: Chọn sẵn quy cách ống (`OD × Wall`) & khuôn uốn (`Die CLR`, `Min Clamp Length`) từ `FloatingCommandCard`.
2. `Pick & Live DFM Preview`: Click lần lượt các điểm không gian (`DatumPoint`, điểm tâm trên ống khác, hoặc tọa độ tương đối `dX, dY, dZ`).
   - Từ điểm thứ 3 trở đi, hệ thống tự chèn cung `CLR` và vẽ ống 3D bán trong suốt live.
   - Bất kỳ đoạn thẳng nào ngắn hơn `Min Clamp Length` hoặc góc uốn vượt khả năng khuôn lập tức **đổi sang màu đỏ cảnh báo** kèm nhãn số ngay trên đoạn đó để người dùng chỉnh vị trí điểm trước khi Commit.
3. `CutWeldMember (42)`: Luồng tương tự nhưng chỉ 2 điểm (đầu–cuối), không gắn dữ liệu khuôn uốn `CLR` / `YBC`, đi thẳng vào Cut-List cắt thẳng + ngàm 2 đầu.

### Cụm G — `2-Click Quick Notch` & `Auto-Notch All` (`43, 44`)
1. `Activate (43)`: Đặt `SelectionMask = TubeBody`, bật `Continuous Repeat = ON`.
2. `Click 1 (Target / Branch Tube)`: Chọn ống cần khoét ngàm (gần phía đầu cần giữ lại). `PickSlot` tự nhảy sang khe 2.
3. `Click 2 (Cutter / Header Tube)`: Chọn ống đóng vai trò dao cắt. Ngay lập tức:
   - Tính toán & hiển thị preview đầu ngàm cắt (màu xanh lam cho phần giữ lại, đỏ mờ cho phần thừa bị cắt bỏ).
   - Hiện `On-Canvas Mini-Bar` ngay tại giao điểm: **`[⇄ Flip Keep] | [Cope / Miter] | [Gap: 0.0 mm] | [Laser: ID / OD]`**.
   - Thay đổi bất kỳ nút nào trên Mini-Bar đều cập nhật preview trực tiếp (`< 150 ms`).
4. `Commit`: Bấm `Enter` (hoặc click thẳng sang cặp ống mới để tự Commit cặp trước nếu không có lỗi) → ghi 1 `TubeNotchFeature` vào Timeline để sau này sửa đường kính ống hay dịch chuyển thanh ống, ngàm tự tính lại!
5. `Auto-Notch All (44)`: 1 click quét toàn bộ khung → hiện danh sách preview tất cả nút giao tìm thấy (tích chọn bật/tắt từng nút hoặc đảo Master/Branch cho từng nút ngoại lệ) → bấm `Apply All` trong 1 `QUndoCommand` nhóm.

### Cụm H — Sửa Lịch Sử Timeline, Khôi Phục Tham Chiếu & Workspace `FABRICATE / CAM` (`48`)
1. **Timeline Rollback & Edit:** Nháy đúp node $k$ trên Timeline → `PartDocument` tạm hiển thị trạng thái đến node $k-1$, mở lại `FloatingCommandCard` của node $k$ với đúng tham số đã lưu → người dùng sửa & `Enter` → `DependencyGraph` tái tính tuần tự $k \dots N$.
   - **Nếu 1 node phía sau mất tham chiếu mặt/cạnh (`Broken TopoRef`):** Hệ thống **không bao giờ crash hoặc xóa cả cây**; node đó hiện biểu tượng cảnh báo vàng trên Timeline + giữ hình học hợp lệ gần nhất trước lỗi, cho phép click phải **`Re-attach Reference`** để chỉ lại mặt mới.
2. **Workspace `FABRICATE / CAM` (`48`):** Gạt `Workspace Switcher` → Viewport chia 2 khung đồng bộ: chọn 1 ống trong bảng bên trái làm nổi bật cùng lúc đường uốn 3D (kèm bảng `YBC`) và vị trí của nó trên cây phôi `6m Bar Nesting` bên phải (kèm biên dạng cắt Laser + đường khắc `Etching`), bấm `Export Production Pack` hoặc `Export .tcjob`.
