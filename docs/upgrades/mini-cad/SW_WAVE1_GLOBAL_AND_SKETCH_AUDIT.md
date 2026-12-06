# Kiểm toán Hành vi 7 Điểm — Cụm 1 (`Wave 1`): Global Reflexes & 2D Sketcher Core

- **Ngày kiểm toán:** 2026-12-03
- **Tài liệu chuẩn đối chiếu:**
  1. **SOLIDWORKS 2025 Official Help (`help.solidworks.com`)** + bộ Compendium cục bộ `docs/upgrades/mini-cad/inspire-solidworks/sources/` (`R01`, `R08`, `R30`, `R31`).
  2. **Modern CAD UX Benchmarks:** Onshape Part Studio Sketcher, Shapr3D Direct Sketching, Autodesk Fusion 2D Sketcher.
  3. **Kiểm toán Mã nguồn C++ thực tế:** `src/viewer/SketchInteractorStyle.cpp`, `src/app/SketchFastAssistant.cpp`, `src/app/SketchSessionController.cpp`, `src/app/SketchConstraintController.cpp`, `src/app/SketchSlotPolyCanvasDriver.cpp`, `libs/TubeCAD.App/tools/sketch/SketchFabTools.cpp`, `SketchWave2Tools.cpp`.
  4. **Bằng chứng Computer Use sống trên `TubeCAD.exe` (`1366×768`):** `debug_output/wave1-sw-audit-20261203/w1-01..w1-06.png`.

---

## Tóm tắt Điều hành Cụm 1 (`20` hạng mục = `5` Global + `15` Sketch 2D)

| Mức độ | Số lượng | Các hạng mục cụ thể |
|---|---:|---|
| 🚨 **`CRITICAL GAP`** *(Cản trở nặng thói quen SOLIDWORKS hàng ngày)* | **3** | `W1-S07` Smart Dimension (chặn chọn cạnh thứ 2 + modal OS), `W1-S08` Thiếu hoàn toàn UI gắn/xóa ràng buộc thủ công, `W1-S10` Offset 2D (chặn chuỗi hở chữ L, bắt nhập `Profile #`) |
| ❌ **`MISSING`** *(Chưa có trong `TubeCAD.exe`)* | **4** | `W1-G01` Box Selection 2 chiều, `W1-G02` `Ctrl`-Select Context Relation Popup, `W1-G03` Luồng `Tool-First` tự mở Sketch khi bấm `Extrude`, `W1-G05` Khoanh đỏ điểm hở Sketch (`Open Contour`) |
| ⚠️ **`PARTIAL`** *(Đã có lõi/cơ bản nhưng thiếu micro-behavior cốt lõi)* | **10** | `W1-G04` (`Enter` lặp lệnh), `W1-S01` (`Line`: thiếu `A` Tangent Arc, Click-Drag, Auto-Close, Undo từng nét), `W1-S02` (thiếu `Midpoint Line`), `W1-S03` (`Corner Rect` lỗi preview 1 nét chéo & thiếu ràng buộc `H/V`), `W1-S04` (kéo chu vi Circle), `W1-S05` (`Arc`: thiếu `3-Point` & `Tangent Arc`), `W1-S11` (`Fillet 2D` thiếu click trực tiếp từng đỉnh), `W1-S12` (`Mirror 2D` nhập ID số), `W1-S13` (`Pattern 2D` nhập `Center X/Y` & `Skip #`), `W1-S15` (thiếu `Sketch Point`, `Split Entities` & kéo đoạn thẳng) |
| ✅ **`GOOD / NEAR-PARITY`** *(Đã chạy tốt, chỉ tinh chỉnh nhẹ)* | **3** | `W1-S06` (`Slot` & `Polygon` click trực tiếp trên canvas), `W1-S09` (`Power Trim` & `Shift` Extend), `W1-S14` (`Convert Entities`, `Intersection Curve`, `Smart Fit STL`) |

---

## PHẦN A — Kiểm toán 5 Phản xạ Nền Xuyên suốt (`W1-G01..W1-G05`)

### `W1-G01` — Quét chọn khung chữ nhật 2 chiều (`Window vs Crossing Box Selection`) — ❌ `MISSING`
1. **Entry Flows:** Khi đang ở trạng thái rảnh (`Select`), giữ chuột trái (LMB) trên vùng trống và kéo thành khung chữ nhật.
2. **Click Choreography & Preview:**
   - Kéo **Trái → Phải**: vẽ khung **xanh dương viền liền** → chỉ chọn các đối tượng **nằm trọn 100%** bên trong khung.
   - Kéo **Phải → Trái**: vẽ khung **xanh lá viền nét đứt** → chọn mọi đối tượng nằm trong **hoặc bị chạm cắt** qua biên khung.
3. **Key/Esc FSM:** Giữ `Shift` thêm vào tập chọn; giữ `Ctrl` đảo trạng thái chọn; bấm `Esc` khi đang kéo thì hủy khung chọn.
4. **Smart Inference:** Trong `Sketch 2D`, khung chọn ưu tiên chọn `Line / Circle / Arc / Point` mà tuyệt đối không xoay camera 3D.
5. **Edge Cases:** Nhả chuột tại khoảng kéo `< 5 px` hiểu là click chọn điểm đơn, không tạo khung chọn.
6. **Edit Lifecycle:** Dùng liên tục để chọn nhanh nhiều nét rồi bấm `Delete`, `Construction [X]`, `Mirror`, hoặc `Pattern`.
7. **Modern CAD Upgrade (Onshape/Shapr3D):** Sau khi thả khung chọn, lập tức bung thanh mini hành động phù hợp (`[Construction | Mirror | Pattern | Delete]`) ngay góc khung chọn.
- **Đối chiếu Code & Computer Use (`TubeCAD.exe`):** `SketchInteractorStyle::handleSelectionClick` (`src/viewer/SketchInteractorStyle.cpp:468-493`) chỉ chọn 1 điểm/1 nét đơn. Kiểm thử thực tế ([w1-05-box-drag-orbits-camera.png](../../../debug_output/wave1-sw-audit-20261203/w1-05-box-drag-orbits-camera.png)): kéo LMB từ `(720,320)` đến `(960,490)` qua 2 đường thẳng **không hiện khung chọn và chọn được `0` đối tượng**.

### `W1-G02` — Thanh Ràng buộc & Hành động Ngữ cảnh sát chuột (`In-Context Relation Toolbar`) — ❌ `MISSING`
1. **Entry Flows:** Click chọn 1 thực thể hoặc giữ `Ctrl + Click` chọn 2–3 thực thể Sketch (hoặc mặt/cạnh 3D).
2. **Click Choreography & Preview:** Trong vòng `50 ms` sau khi nhả chuột, hiện một thanh mini gọn cách con trỏ `~18 px` chỉ chứa **đúng các ràng buộc/lệnh hợp lệ toán học** cho tổ hợp đang chọn:
   - *1 Line:* `[— Horiz] [| Vert] [⚓ Fix] [⤭ Construction]`
   - *2 Lines:* `[// Parallel] [⊥ Perp] [= Equal] [≡ Collinear] [⚓ Fix]`
   - *2 Circles / Arcs:* `[= Equal] [◎ Concentric] [⟜ Tangent]`
   - *1 Line + 1 Circle/Arc:* `[⟜ Tangent]`
   - *1 Point + 1 Line:* `[● Coincident] [⊙ Midpoint]`
   - *2 Points/Lines + 1 Centerline:* `[⫼ Symmetric]`
3. **Key/Esc FSM:** Di chuột ra xa `> 120 px` hoặc nhấn `Esc` / click vùng trống thì tự ẩn êm.
4. **Smart Inference:** Nút nào đã tồn tại sẵn thì hiện viền xanh nhạt; nút nào gây xung đột SolveSpace thì mờ đi có tooltip giải thích.
5. **Edge Cases:** Tự kẹp biên không tràn mép cửa sổ `1366×768` và không đè lên `FloatingCommandCard`.
6. **Edit Lifecycle:** Mỗi cú click tạo 1 `QUndoCommand` sạch qua `SketchConstraintController`.
7. **Modern CAD Upgrade (Onshape):** Cho phép bấm liên tiếp chọn nhiều đối tượng trong chế độ `Add Relation` mà không bắt buộc phải giữ liệt phím `Ctrl` (Persistent Selection), đồng thời vẫn hỗ trợ `Ctrl + Click` chuẩn SOLIDWORKS.
- **Đối chiếu Code & Computer Use (`TubeCAD.exe`):** `SketchInteractorStyle::selectEntityAtScreenPos` (`line 413`) đã lưu tập `selectedEntityIds()` khi giữ `Ctrl`, **nhưng hoàn toàn không có popup thanh ràng buộc ngữ cảnh**, và trên Ribbon `SKETCH 2D` (`src/app/FusionRibbonSpecs.h:116-137`) cũng không hề có nút gắn `Horizontal/Vertical/Parallel/Perp/Tangent/Equal/Concentric` nào!

### `W1-G03` — Luồng vào lệnh ngược `Tool-First` (`Extrude / Cut / Revolve → Auto Sketch`) — ❌ `MISSING`
1. **Entry Flows:** Người dùng đang ở 3D (chưa tạo Sketch hoặc chưa chọn Sketch) và bấm ngay `Extruded Boss`, `Extruded Cut` hoặc `Revolved Boss`.
2. **Click Choreography & Preview:** Phần mềm **không báo lỗi đỏ cụt**; thay vào đó hiện lời nhắc sáng rõ *"Select a Plane or Planar Face to sketch the cross-section"* + bật sáng các `Reference Plane` & mặt phẳng 3D khi hover → user click chọn mặt → tự động mở `Sketch 2D` (`Normal To`) → user vẽ xong bấm `Exit Sketch` → **tự động chuyển thẳng vào lệnh `Extrude / Cut / Revolve` đang chờ với khối Preview 3D dựng sẵn**!
3. **Key/Esc FSM:** Nhấn `Esc` lúc đang chọn mặt hoặc hủy Sketch sẽ hủy luôn chuỗi `Tool-First` gọn gàng.
4. **Smart Inference:** Nếu đã chọn sẵn 1 Sketch kín (Pre-Select), bỏ qua bước chọn mặt và vào thẳng Preview 3D.
5. **Edge Cases:** Nếu thoát Sketch mà Sketch vẫn trống hoặc hở, báo rõ bằng `W1-G05` thay vì rơi vào trạng thái treo.
6. **Edit Lifecycle:** Lưu vào lịch sử đúng cặp `SketchN` → `FeatureN` tiêu thụ nó.
7. **Modern CAD Upgrade (Shapr3D):** Khi vừa đóng kín 1 hình trong `Sketch 2D`, hiển thị ngay mũi tên kéo 3D nhẹ nếu người dùng xoay nghiêng góc nhìn 3D.
- **Đối chiếu Code & Computer Use (`TubeCAD.exe`):** Kiểm thử sống ([w1-01-toolfirst-extrude.png](../../../debug_output/wave1-sw-audit-20261203/w1-01-toolfirst-extrude.png)): bấm `Extrude` khi chưa có Sketch lập tức hiện thẻ lỗi đỏ **`[NO_SKETCH] No closed 2D sketch found. Create and finish a closed sketch first.`** (kèm lỗi cắt mất nửa dòng chữ `Weld Gap` ở cuối thẻ).

### `W1-G04` — Phân tầng `Esc` (2 cấp), `Enter` (`Repeat Last Command`) & Phím tắt `S / D / Space` — ⚠️ `PARTIAL`
1. **Entry Flows:** Áp dụng xuyên suốt mọi chế độ (3D & Sketch 2D).
2. **Click Choreography & Preview:** Đã có `[S]` Shortcut Bar, `[D]` Confirm Pill, `Spacebar` 26-View và `8-Way Mouse Gesture`.
3. **Key/Esc FSM (Chuẩn SOLIDWORKS):**
   - `Esc` lần 1 khi đang kéo dở đoạn thẳng/kích thước = **Ngắt đoạn (`End Chain` / `Cancel Pending`)** nhưng **giữ nguyên công cụ hiện tại**; `Esc` lần 2 = thoát về mũi tên `Select`.
   - **`Enter` khi đang ở trạng thái rảnh (`Select`) = Gọi lại đúng lệnh vừa dùng gần nhất (`Repeat Last Command`)**.
4. **Smart Inference:** Khóa tuyệt đối phím tắt đơn ký tự khi con trỏ đang nằm trong `QLineEdit` / bộ gõ IME Tiếng Việt.
5. **Edge Cases:** Không bao giờ dùng `Esc` để hủy mất cả phiên `Sketch 2D` đang vẽ dở.
6. **Edit Lifecycle:** Lưu `m_lastCommittedCommandId` tại `InteractionCoordinator`.
7. **Modern CAD Upgrade (Plasticity / NX):** Kết hợp `Command Finder [S]` hiển thị luôn phím tắt bên cạnh tên lệnh để người dùng học dần.
- **Đối chiếu Code (`TubeCAD.exe`):** `SketchInteractorStyle.cpp:234-246` đã có `Esc` 2 cấp (`HasPendingOperation() -> CancelOperation()` rồi mới `SetTool(None)`), **nhưng** phím `Return / Enter` ở dòng `245` chỉ gọi `CompleteOperation()` và hoàn toàn **chưa có `Enter = Repeat Last Command`** khi đang rảnh (cả 2D lẫn 3D), và chưa hỗ trợ **Double-Click để `End Chain`** ở `Line`.

### `W1-G05` — Kiểm lỗi Biên dạng Hở (`Check Sketch / Open Contour Gap Magnifier`) — ❌ `MISSING`
1. **Entry Flows:** Tự động chạy khi người dùng bấm `Extrude / Cut / Revolve` mà `ClosedProfileFinder` trả về `0` miền kín dù Sketch có `>= 2` đoạn cong, hoặc gọi thủ công từ `Repair Sketch`.
2. **Click Choreography & Preview:** Vẽ vòng tròn phóng đại màu đỏ cam nổi bật quanh **mọi đầu mút hở (`degree == 1`)** và các cặp đầu mút cách nhau `0.001..2.0 mm` (khe hở siêu nhỏ mắt thường không thấy), kèm nút 1-click **`Merge Gap`**.
3. **Key/Esc FSM:** Bấm `Esc` tắt các vòng cảnh báo; sửa khít đầu mút thì vòng đỏ tự tắt và miền kín tô bóng xanh tức thì.
4. **Smart Inference:** Phân biệt nét Construction (bỏ qua không báo hở) với nét thực.
5. **Edge Cases:** Báo riêng đường chồng trùng (overlapping duplicate lines) hay đoạn vi mô `< 0.05 mm`.
6. **Edit Lifecycle:** Gộp điểm hở tạo 1 `SketchEntitiesUndoCommand` có thể `Ctrl+Z`.
7. **Modern CAD Upgrade (Fusion / Onshape):** Hiển thị chấm trắng rõ ở mọi đầu mút tự do chưa khép kín ngay trong lúc vẽ để kỹ sư thấy lỗi hở ngay lập tức mà không cần đợi tới lúc Extrude!
- **Đối chiếu Code (`TubeCAD.exe`):** Đã có `ClosedProfileFinder` tô bóng xanh miền kín, **nhưng chưa có chỉ thị đầu mút hở hay phóng đại khe hở** khi biên dạng không khép kín.

---

## PHẦN B — Kiểm toán 15 Lệnh Sketch 2D Cốt lõi (`W1-S01..W1-S15`)

### `W1-S01` — `Line` (`Click-Click Chain` + `Click-Drag` + `A` Tangent Arc + `Auto-Close`) — ⚠️ `PARTIAL`
1. **Entry Flows:** Phím `L`, icon `Line` hoặc Mouse Gesture.
2. **Click Choreography & Preview:**
   - *Click-Click:* Nối chuỗi liên hoàn `P1 → P2 → P3...`; **tự động ngắt chuỗi (`Auto-Close`)** ngay khi click khép kín về `P1` hoặc một điểm đã có cạnh đóng kín (giữ `Line` sẵn sàng cho nét mới); **Double-Click** kết thúc chuỗi hở mà giữ `Line`.
   - *Click-Drag:* Giữ LMB kéo rồi thả = vẽ đúng **1 đoạn độc lập** rồi tự kết thúc chuỗi.
   - *Tangent Arc Autotransition:* Đang kéo đoạn tiếp theo, bấm phím **`A`** (hoặc rê ngược lại đầu mút vừa đặt rồi kéo ra) lập tức biến preview đường thẳng thành **Cung tròn tiếp tuyến (`Tangent Arc`)**; đặt xong cung lại tự quay về vẽ `Line` tiếp!
3. **Key/Esc FSM:** Gõ số trực tiếp nhập `Length [Tab] Angle [Enter]`; `Esc` lần 1 = End Chain, `Esc` lần 2 = thoát `Line`; giữ `Shift` khóa/nhả bắt hướng.
4. **Smart Inference:** Tự bắt `H`, `V`, `⊥`, `//`, `Midpoint`, `Origin`, `Concentric` kèm đường gióng nét đứt.
5. **Edge Cases:** Không tạo đoạn dài `0 mm` khi double-click tại cùng điểm.
6. **Edit Lifecycle:** **Mỗi đoạn vẽ xong phải push `SketchEntitiesUndoCommand`** để `Ctrl+Z` lùi từng nét lẻ (không bị mất cả Sketch!).
7. **Modern CAD Upgrade (Shapr3D/Onshape):** Giữ hộp nhập `L / ∠` gọn, đồng bộ theme sáng/tối và hỗ trợ biểu thức toán học (`120/2`).
- **Đối chiếu Code & Computer Use (`TubeCAD.exe`):**
  - Đã rất tốt ở: Auto-Relations (`| V`, `— H`) & Numeric Popup ([w1-02a-line-chain-live.png](../../../debug_output/wave1-sw-audit-20261203/w1-02a-line-chain-live.png)).
  - **Còn thiếu (xác minh trực tiếp):** (a) Bấm phím **`A`** trong lúc vẽ `Line` **không làm gì cả** ([w1-02b-after-key-a.png](../../../debug_output/wave1-sw-audit-20261203/w1-02b-after-key-a.png)); (b) Không có chế độ `Click-Drag` đoạn đơn (`SketchInteractorStyle.cpp:322-339`); (c) Khép kín vòng lặp vẫn kéo đuôi dây chuyền tiếp (`m_isDrawing` không tắt); (d) Không có `Double-Click` End Chain; (e) `handleLineClick` gọi thẳng `m_sketch->addLine()` **không tạo `QUndoCommand` riêng từng nét**!

### `W1-S02` — `Centerline` & `Midpoint Line` — ⚠️ `PARTIAL`
- **Chuẩn SOLIDWORKS:** Nằm chung flyout `Line ▾`: `Line` · `Centerline` (nét đứt tâm cho Mirror/Revolve/Diametral Dim) · **`Midpoint Line`** (click tâm trước → kéo ra 2 phía đối xứng bằng nhau kèm ràng buộc `Midpoint` tự động).
- **Đối chiếu Code (`TubeCAD.exe`):** Đã có `Centerline` (`SketchFastAssistant::activateCenterlineTool`); **chưa có `Midpoint Line`** (cực kỳ tiện khi vẽ trục đối xứng pát gá bắt qua tâm `Origin`).

### `W1-S03` — `Rectangle` (`Corner` / `Center` / `3-Point Skewed`) — ⚠️ `PARTIAL` *(Có Bug thực tế ở Corner Rect!)*
- **Chuẩn SOLIDWORKS:** Flyout `Rect ▾` nhớ chế độ vừa dùng. Mọi `Corner Rectangle` phải preview đủ **khung hình chữ nhật 4 cạnh**, và khi tạo xong bắt buộc gắn sẵn ràng buộc **`Horizontal` (cạnh trên/dưới) + `Vertical` (cạnh trái/phải)** để kéo 1 góc vẫn giữ nguyên hình chữ nhật!
- **Đối chiếu Code (`TubeCAD.exe`):**
  - `Center Rect` (có 2 đường chéo nét đứt) và `3-Point Rect` đã chạy tốt qua `SketchFastAssistant`.
  - **BUG THẬT tại `SketchInteractorStyle.cpp:377-393` & `line 555-557`:** `SketchTool::Rectangle` (`Corner Rect`) gọi **`m_visualizer->showPreviewLine(startX, startY, x, y)`** (chỉ vẽ **1 đường chéo đơn** thay vì hình chữ nhật khi kéo chuột!), và khi click đặt xong chỉ gọi `addLine` 4 cạnh **mà quên gắn ràng buộc `Horizontal`/`Vertical`**, khiến kéo góc bị méo thành hình thang!

### `W1-S04` — `Circle` (Center-Radius & Perimeter Circle) — ⚠️ `PARTIAL`
- **Chuẩn SOLIDWORKS:** Click tâm → kéo hiện đường tròn + gõ trực tiếp đường kính `Ø`; ở chế độ chọn rảnh, kéo trực tiếp viền tròn xanh để đổi kích thước tự do; hỗ trợ thêm `Perimeter Circle` (3 điểm tiếp tuyến).
- **Đối chiếu Code (`TubeCAD.exe`):** Đã có Center Circle + `Ø` nhập trực tiếp; thiếu `QUndoCommand` cho `handleCircleClick` (`SketchInteractorStyle.cpp:350`), thiếu kéo trực tiếp chu vi để resize (`handleSelectionClick` chỉ cho kéo `Point`), và chưa có `Perimeter Circle`.

### `W1-S05` — `Arc` (`3-Point Arc` + `Tangent Arc` + `Centerpoint Arc`) — ⚠️ `PARTIAL`
- **Chuẩn SOLIDWORKS:** `Arc ▾` gồm 3 kiểu theo thứ tự dùng nhiều nhất: **`Tangent Arc`** (click 1 đầu mút có sẵn → tự tiếp tuyến kéo cung), **`3-Point Arc`** (Start → End → kéo độ võng Bulge), và `Centerpoint Arc`. Mọi điểm đều phải bắt dính `Point Snap` vào đầu mút đang có để khép kín biên dạng.
- **Đối chiếu Code (`TubeCAD.exe`):** `SketchInteractorStyle.cpp:358-375` **chỉ có `Centerpoint Arc`** và gọi thẳng `m_sketch->addPoint(...)` không dùng `tryPointSnap` cho điểm đầu/cuối (rất dễ tạo khe hở khiến không Extrude được!), **thiếu hoàn toàn `3-Point Arc` và `Tangent Arc`**.

### `W1-S06` — `Straight Slot` & `Polygon` — ✅ `GOOD` *(Nâng cấp thêm Numeric Inline)*
- **Chuẩn SOLIDWORKS:** Click trực tiếp trên canvas (`Slot`: 3 click `P1 → P2 → Width`; `Polygon`: 2 click `Center → Radius`, chọn `Inscribed / Circumscribed`), kèm hộp nhập số nhanh nếu cần.
- **Đối chiếu Code (`TubeCAD.exe`):** `SketchSlotPolyCanvasDriver.cpp` đã cài đặt 3-click `Slot` & 2-click `Polygon` kèm preview cao su xanh khá mượt. **Điểm nâng cấp:** Gắn thêm nhập số trực tiếp (`Length / Width` cho Slot, `Ø / Sides` cho Polygon) để không phải mở Card nhập `Center X/Y` thô (`SketchFabTools.cpp:94-98`).

### `W1-S07` — `Smart Dimension` (Công cụ quan trọng #1 của Sketch!) — 🚨 `CRITICAL GAP`
1. **Entry Flows:** Phím `D` / Hero #2 sát bìa trái trên Tab `Sketch`.
2. **Click Choreography & Preview (Chuẩn SOLIDWORKS Manual):**
   - **Bước 1:** Click thực thể 1 (Line / Circle / Arc / Point) → lập tức **neo preview kích thước động đi theo con trỏ** (chưa bật hộp nhập số!).
   - **Bước 2A (Click vào vùng trống để đặt vị trí số):** Với 1 đoạn xiên, kéo chuột lên trên hiện **Horizontal (`ΔX`)**, kéo sang ngang hiện **Vertical (`ΔY`)**, kéo song song đoạn hiện **Aligned Length** → Click đặt vị trí → **mới bật hộp `Modify` nhỏ gọn tại con trỏ** (hỗ trợ công thức `120/2 + 5`, đổi đơn vị `1 in`)!
   - **Bước 2B (Click thực thể 2 thay vì vùng trống):**
     - `Line 1 + Line 2` song song → **Khoảng cách vuông góc giữa 2 đường**!
     - `Line 1 + Line 2` cắt/xiên nhau → **Góc (`°`)** tự đổi theo 4 góc phần tư con trỏ!
     - `Centerline + Line/Point` → kéo sang bên kia đường tâm tự bật **Kích thước Đường kính `2×` (`Diametral`)** cho chi tiết tiện `Revolve`!
     - `Shift + Click Circle/Arc` → đo tới mép **Min / Max tiếp tuyến** thay vì tâm!
3. **Modern CAD Upgrade (Onshape / Shapr3D):** Khi đặt xong kích thước, ô nhập số không dùng `QInputDialog` cửa sổ Win32 thô mà là **Inline Modify Pill** mượt ngay trên nhãn số (gõ biểu thức `NumericExprParser` như `80/2`, nhấn `Enter` cập nhật ngay). Double-click kích thước cũ cũng mở chính Inline Pill đó!
- **Đối chiếu Code & Computer Use (`TubeCAD.exe`):**
  - **LỖI NGHIÊM TRỌNG ĐÃ CHỨNG MINH LIVE ([w1-03-smart-dim-modal.png](../../../debug_output/wave1-sw-audit-20261203/w1-03-smart-dim-modal.png), `SketchInteractorStyle.cpp:674-696`):** Click vào `Line 1` lập tức bật cửa sổ modal **`QInputDialog::getDouble("Enter length (mm):")`**, khiến **nhánh code đo khoảng cách/góc giữa 2 đường thẳng (`lines 626-637`) bị CHẾT HOÀN TOÀN không bao giờ bấm tới được**, không chọn được vị trí đặt chữ, không có `ΔX / ΔY / Aligned`, không có `Centerline 2×`, không có `Shift Min/Max`, và không nhập được công thức toán!

### `W1-S08` — Quản lý & Gắn Ràng buộc Thủ công (`Add / Display / Delete Relations`) — 🚨 `CRITICAL GAP`
- **Chuẩn SOLIDWORKS:** Ngoài Auto-Relations lúc vẽ, 30% thời gian kỹ sư cần **gắn thủ công** (`Equal` 2 lỗ ốc, `Concentric` lỗ đồng tâm cung tròn, `Tangent` đường tiếp tuyến cung, `Symmetric` 2 cạnh qua đường tâm, `Midpoint` chốt giữa thanh) qua thanh nổi `Ctrl+Click` (`W1-G02`), **VÀ** click trực tiếp vào **huy hiệu xanh lá (`—`, `|`, `⊥`, `=`) trên canvas rồi nhấn `Delete`** để gỡ bỏ đúng 1 ràng buộc bị dư/xung đột (hover huy hiệu xanh thì 2 thực thể liên quan sáng cam để biết ràng buộc nào nối vật nào!).
- **Đối chiếu Code (`TubeCAD.exe`):** Lõi SolveSpace (`SketchConstraintController.cpp:62-82`) đã hỗ trợ gần đủ loại constraint, **nhưng hoàn toàn thiếu đường dẫn UI trên `SKETCH 2D`**: không có thanh `Ctrl+Click`, huy hiệu xanh trên `SketchCanvasHudOverlay` chỉ vẽ tĩnh không click/hover/xóa được, và thiếu `Symmetric` (`Slvs_Symmetric`) ở lớp UI!

### `W1-S09` — `Power Trim` & `Extend Entities` — ✅ `GOOD` *(Tinh chỉnh bỏ Card thừa)*
- **Chuẩn SOLIDWORKS + Modern CAD (Onshape/Shapr3D):** Giữ LMB quét kéo như lưỡi kéo cắt mọi đoạn chạm qua (có vệt kéo cam), hoặc click đơn `Trim to Closest`; giữ `Shift` + click để `Extend` phóng tới biên gần nhất.
- **Đối chiếu Code (`TubeCAD.exe`):** `SketchFastAssistant.cpp:339-468` đã cài đặt rất tốt cả quét kéo `Power Trim`, `Shift` Extend, `Keep as Construction`, và Undo! **Cải tiến Modern CAD:** Mặc định chạy trực tiếp không cần hiện hộp `FloatingCommandCard` che góc nhìn trừ khi user muốn bật tùy chọn `Keep as Construction`; bổ sung cắt giao giữa `Arc × Arc` và `Circle × Line` mượt hơn.

### `W1-S10` — `Offset Entities` — 🚨 `CRITICAL GAP`
- **Chuẩn SOLIDWORKS Manual + Modern CAD (Onshape / Fusion):**
  1. Click trực tiếp bất kỳ **đoạn thẳng đơn, chuỗi hở (như góc chữ L), hay miền kín** trên canvas (`Select Chain` mặc định ON).
  2. Hiện ngay **preview màu vàng trực tiếp trên canvas** + mũi tên kéo khoảng cách động kiểu Onshape/Fusion (click đổi chiều `Reverse` ngay trên canvas).
  3. Hỗ trợ **`Bi-directional`** (offset đều 2 phía), **`Cap Ends (Arcs / Lines)`** (tự đóng kín 2 đầu chuỗi hở thành thanh dày `5 mm` chỉ với 2 click!), và **`Make Base Construction`**.
- **Đối chiếu Code & Computer Use (`TubeCAD.exe`):** Kiểm thử sống ([w1-04-offset-card.png](../../../debug_output/wave1-sw-audit-20261203/w1-04-offset-card.png), `SketchFabTools.cpp:291-341`): bắt nhập chỉ số nguyên **`Profile #: 0`**, **từ chối hoàn toàn chuỗi hở chữ L** (`[NO_CLOSED_PROFILE]`), không click chọn trên canvas, không có `Bi-directional / Cap Ends`, và không có live preview!

### `W1-S11` — `Sketch Fillet` & `Sketch Chamfer` (giữ `Virtual Sharps`) — ⚠️ `PARTIAL`
- **Chuẩn SOLIDWORKS:** Mở `Sketch Fillet` → đặt bán kính `R` → **click trực tiếp vào từng đỉnh góc hoặc từng cặp 2 cạnh** trên canvas → hiện ngay cung bo vàng preview (cho click liên tiếp nhiều đỉnh trong 1 phiên!) → giữ `Virtual Sharp` giao điểm cũ để không mất kích thước bao ngoài.
- **Đối chiếu Code (`TubeCAD.exe`):** Lõi `SketchWave2Ops` giữ `Virtual Sharp` & `Equal Radius` đã rất chuẩn, **nhưng** `SketchFilletChamfer2DTool` (`SketchWave2Tools.cpp:76-154`) chưa cho click chọn trực tiếp nhiều đỉnh góc trên canvas kèm preview vàng trước khi `OK`.

### `W1-S12` — `Mirror Entities` — ⚠️ `PARTIAL`
- **Chuẩn SOLIDWORKS:** Mở `Mirror Entities` → ô 1 `Entities to Mirror` (quét khung hoặc click từng nét thành `Selection Chips`), ô 2 `Mirror About` (click trực tiếp 1 `Centerline` / đoạn thẳng trên canvas) → hiện **preview nét phản chiếu tức thì** kèm `Copy` & tự động gắn ràng buộc **`Symmetric`** giữa bản gốc và bản phản chiếu!
- **Đối chiếu Code (`TubeCAD.exe`):** `SketchWave2Tools.cpp:250-256` yêu cầu ô số nguyên **`Mirror Line ID (-1 Auto CLine)`**, không có pick slot click trên canvas, không có live preview trước `OK`, và chỉ gắn `Equal` chưa gắn đủ `Symmetric` toàn phần.

### `W1-S13` — `Linear` & `Circular Sketch Pattern` — ⚠️ `PARTIAL`
- **Chuẩn SOLIDWORKS:** Hiện **preview mờ toàn bộ mảng bản sao** ngay trên canvas + cho **click chọn điểm/Origin làm tâm xoay** thay vì gõ tay `Center X / Y` + hiển thị **chấm chọn `Instances to Skip`** ngay trên từng bản sao (click vào chấm để ẩn/hiện bản sao đó thay vì đếm số thứ tự gõ vào textbox `"2, 4"`).
- **Đối chiếu Code (`TubeCAD.exe`):** `SketchWave2Tools.cpp:385-407` đã có đủ tham số Linear/Circular và Skip list, nhưng còn hoàn toàn dạng form nhập số (`Center X/Y`, `Skip Instance #`), thiếu live preview & tương tác click trực tiếp trên canvas.

### `W1-S14` — `Convert Entities`, `Intersection Curve` & `Smart Fit STL` — ✅ `GOOD`
- **Chuẩn SOLIDWORKS + Đặc sản TubeCAD:** Click chọn từng cạnh/mặt B-Rep 3D (chiếu vuông góc xuống mặt Sketch, có lọc cạnh suy biến), cắt giao tuyến với ống khung/khối 3D, và `Smart Fit STL` tự biến đường cắt lát Scan thành đoạn thẳng + cung tròn sạch.
- **Đối chiếu Code (`TubeCAD.exe`):** Đã đạt chuẩn tốt ở `Milestone A2`; bổ sung thêm `Selection Chips` cho danh sách cạnh đã chọn và cho phép chọn 1 mặt phẳng 3D lấy toàn bộ vòng biên ngoài (`Face Loop`).

### `W1-S15` — `Sketch Point`, `Split Entities`, `Construction [X]` & Kéo trực tiếp Đường cong — ⚠️ `PARTIAL`
- **Chuẩn SOLIDWORKS + Shapr3D:**
  - **`Sketch Point`:** Chấm điểm tự do hoặc bắt điểm trên mặt Sketch (cực kỳ thiết yếu để định vị tâm lỗ cho `Hole Wizard` và neo trục đối xứng!).
  - **`Split Entities`:** Click lên 1 đường thẳng/cung tròn để chặt làm 2 đoạn độc lập ngay tại điểm click (dùng rất nhiều khi cần 1 nửa đoạn làm `Construction` hoặc `Offset` 1 phần).
  - **Kéo trực tiếp Đoạn thẳng / Đường tròn chưa đủ ràng buộc (`Direct Drag`):** Nắm giữa 1 cạnh xanh kéo tịnh tiến mượt (giữ nguyên `H/V`), nắm viền 1 hình tròn xanh kéo to/nhỏ trực tiếp như Shapr3D & SOLIDWORKS!
- **Đối chiếu Code (`TubeCAD.exe`):** Đã có `Construction [X]` và kéo `Point` 60 FPS; **thiếu `Sketch Point` tool, thiếu `Split Entities`, và `handleSelectionClick` (`SketchInteractorStyle.cpp:484-491`) chưa cho kéo trực tiếp `Line` hay `Circle`!**

---

## PHẦN C — Thứ tự Ưu tiên Cải thiện Hành vi Cụm 1 (`Wave 1 Remediation Backlog`)

Khi gộp Cụm 1 vào kế hoạch triển khai chung với `SPEC_DESKTOP_UI_V2.md`, các nâng cấp được xếp thành 3 tầng ưu tiên rất rõ:

1. **Tầng `P0` (Bắt buộc làm ngay — Tạo cảm giác "Đúng chất SOLIDWORKS + Mượt như Onshape/Shapr3D"):**
   - **`W1-S07` Smart Dimension 2-Step Non-Blocking:** Click Entity 1 → preview động theo chuột (`Aligned / ΔX / ΔY`) → Click Entity 2 (`Line×Line` góc/khoảng cách, `Centerline 2×`, `Shift Min/Max`) hoặc Click đặt vị trí → mở **Inline Modify Pill** hỗ trợ biểu thức `NumericExprParser` (xóa bỏ hoàn toàn `QInputDialog::getDouble` chặn luồng!).
   - **`W1-G02 + W1-S08` Context Relation Popup (`Ctrl+Click`) & Click-to-Delete Green Badges:** Gắn nhanh `H / V / ⊥ / // / = / ◎ / Tangent / Midpoint / Symmetric / Construction` ngay sát con trỏ + click badge xanh để gỡ 1 ràng buộc lẻ.
   - **`W1-G01` Window/Crossing Box Selection (`L→R` xanh liền / `R→L` xanh lá đứt)** trong Sketch 2D.
   - **`W1-S01 + W1-S03` Sửa lõi `Line` & `Corner Rect`:** Thêm phím **`A` (`Line ↔ Tangent Arc`)**, `Click-Drag` đoạn đơn, `Auto-Close` vòng kín, `Double-Click End Chain`, `QUndoCommand` từng nét, và sửa bug **`Corner Rect` preview 4 cạnh + tự gắn `H/V`**.
   - **`W1-G03` Luồng `Tool-First` Auto-Sketch** khi bấm `Extrude / Cut / Revolve` lúc chưa có Sketch.
2. **Tầng `P1` (Tăng tốc vẽ hàng ngày rất mạnh):**
   - **`W1-S10` Offset Entities thực chiến:** Click chuỗi hở/kín trực tiếp + Live Preview + mũi tên kéo + `Bi-directional` + **`Cap Ends (Lines/Arcs)`**.
   - **`W1-S05` Arc 3 kiểu (`3-Point Arc`, `Tangent Arc`, `Centerpoint Arc` có Point Snap)** + **`W1-S02` `Midpoint Line`** + **`W1-S15` `Sketch Point` & Kéo trực tiếp Line/Circle**.
   - **`W1-G04` Phím `Enter` = Repeat Last Command** khi rảnh.
3. **Tầng `P2` (Hoàn thiện trải nghiệm Pro):**
   - **`W1-S11/S12/S13` Direct Canvas Pick + Live Preview** cho `Sketch Fillet` (click từng đỉnh), `Mirror 2D` (2 Pick Slots + `Symmetric`), và `Pattern 2D` (click tâm + click chấm `Skip` trên preview).
   - **`W1-G05` Open Contour Gap Magnifier** (chấm đầu mút hở & phóng đại khe hở khi Sketch chưa kín) + **`W1-S15` `Split Entities`**.
