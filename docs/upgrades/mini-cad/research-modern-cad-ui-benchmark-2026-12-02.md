# Deep Research & UI/UX Benchmark: Kiến trúc Giao diện `TubeCAD Desktop Pro` Thế hệ Mới
**("SOLIDWORKS Muscle-Memory Base × Modern CAD Ergonomics 2025–2026")**

- **Ngày thực hiện:** 2026-12-02
- **Phạm vi:** Nghiên cứu đối chiếu kiến trúc thông tin (Information Architecture), công thái học chuột/mắt (Mouse & Eye Ergonomics) và ngôn ngữ thị giác (Industrial Vector Design System) giữa **SOLIDWORKS 2025** và 5 hệ thống CAD/CAM hàng đầu thế giới (**Onshape Part Studio**, **Shapr3D HBPM**, **Geomagic Design X**, **Siemens NX / Plasticity**, **BLM ArTube / Bend-Tech**), đối chiếu trực tiếp trên bản chạy sống `TubeCAD.exe` (`1366×768`, [ảnh kiểm toán UI](../../../debug_output/ui-ux-audit-20261202/01-tab1-scanprep.png)).
- **Trạng thái:** Tài liệu nghiên cứu & định hướng thiết kế (`DESIGN RESEARCH` — chưa sửa mã nguồn C++/QSS sản phẩm).

---

## 1. Đặt vấn đề: Tại sao không Clone 100% SOLIDWORKS và cũng không Minimalist cực đoan?

Qua kiểm thử trực tiếp bằng Computer Use trên `TubeCAD.exe` và đánh giá bản Mockup v1, bài toán UI/UX của `TubeCAD` nằm ở giao điểm của hai nhu cầu tưởng như đối lập:

1. **Nếu giữ UI dàn phẳng hiện tại của `TubeCAD.exe`:**
   - Tab `3D Part` ([07-real-tab3-darksky.png](../../../debug_output/ui-ux-audit-20261202/07-real-tab3-darksky.png)) dàn ngang **19 nút bằng nhau**, Tab `SKETCH 2D` ([12-real-sketch2d-photobooth.png](../../../debug_output/ui-ux-audit-20261202/12-real-sketch2d-photobooth.png)) dàn ngang **22 nút viết tắt** (`CLine`, `PTrim`, `Fil2D`, `Chm2D`, `Conv3D`) và đẩy `Smart Dimension` về vị trí 19/22.
   - Cột trái bị xé lẻ thành **3 Dock Tab** (`Scene Browser`, `Feature Tree`, `Roll Cage` bị cắt chữ [04-tab4-tubeframe-rollcagedock.png](../../../debug_output/ui-ux-audit-20261202/04-tab4-tubeframe-rollcagedock.png)) với **4 tầng tiêu đề chồng nhau**.
   - Khung nhìn 3D bị bao vây 4 phía ([08-real-tab3-photobooth-holewizard.png](../../../debug_output/ui-ux-audit-20261202/08-real-tab3-photobooth-holewizard.png)): thanh HUD chữ dài `840 px` ở trên, thẻ `ViewCube` trắng `148×192 px` bên trái, `FloatingCommandCard` bên phải (lặp 3 nút Hủy/Đóng và 2 nút OK cùng lúc).

2. **Nếu Clone 100% giao diện SOLIDWORKS truyền thống (1998–2025):**
   - Kế thừa ưu điểm lớn về **phân tầng `CommandManager`** và **phản xạ tay**, nhưng đồng thời **kế thừa luôn 3 điểm yếu lịch sử bị giới kỹ sư phàn nàn nhiều nhất**:
     1. **Hội chứng "PropertyManager Ping-Pong":** Khi mở lệnh, `PropertyManager` đè mất cây `FeatureManager` bên trái. Mắt và chuột phải chạy zíc-zắc: *Chọn mặt ở giữa màn hình → Rê xa sang cột trái gõ số → Mở Flyout Tree phụ để chọn Plane → Rê ngược sang góc phải trên bấm `✓`*.
     2. **Cuộn mất danh sách Bodies/Cut-List:** Trong dự án hàn khung ống có 15–30 ống và 50 bước lịch sử, thư mục `Solid Bodies(N)` / `Cut-List` nằm ở đầu cây luôn bị cuộn khuất.
     3. **Thiếu công cụ bản địa cho 3D Scan nặng & Chế tạo ống CNC/Laser:** `ScanTo3D` và `Weldments` của SOLIDWORKS không có thanh kiểm soát lưới STL tức thời hay cảnh báo chiều dài kẹp uốn `Min Clamp` / bù thành cắt Laser 4 trục `ID`.

3. **Nếu đi theo Minimalist cực đoan (ẩn hết Ribbon như Shapr3D iPad hay Plasticity):**
   - Kỹ sư cơ khí quen SOLIDWORKS sẽ bị "hẫng" vì mất bản đồ công cụ trực quan trên `CommandManager`.

> [!IMPORTANT]
> **Kết luận chiến lược:** Lấy **Ngữ pháp `CommandManager` 3 cấp + Phản xạ Sketch/Viewport của SOLIDWORKS làm khung xương gốc (`Base`)**, nhưng nâng cấp toàn bộ cơ chế **Cây thiết kế, Hộp thông số, Nhập số tại chỗ, Tìm kiếm lệnh và Kiểm tra gia công** bằng tinh hoa đã được chứng minh của **Onshape, Shapr3D, Geomagic Design X, Siemens NX và BLM ArTube**.

---

## 2. Phân tích 5 Hệ thống CAD Hiện đại Vượt trội SOLIDWORKS ở Từng Khía cạnh

| Hệ thống tham chiếu | Đột phá UX vượt trên SOLIDWORKS | Ứng dụng cụ thể vào `TubeCAD Desktop Pro` |
|---|---|---|
| **1. Onshape (`Part Studio`)**<br>*(Sáng lập bởi chính đội ngũ cha đẻ SOLIDWORKS)* | **• Dual-Zone Left Sidebar:** Tách cột trái thành 2 ngăn độc lập bằng thanh kéo: ngăn trên là *Feature List + Rollback Bar*, ngăn dưới cố định là *Parts / Surfaces / Meshes List*.<br>**• Adjacent Feature Dialog + Selection Chips:** Không lật đè mất cây thiết kế! Hộp thoại lệnh mở gọn ngay sát cạnh phải của cột Tree (`x ≈ 268 px`), mỗi thực thể chọn hiện thành **Chip** (hover sáng trên 3D, bấm `×` gỡ lẻ từng cạnh mà không mất tập chọn). | **Xóa bỏ hoàn toàn đụng độ "2 thanh Tab chồng nhau" ở cột trái!** Cây lịch sử + `Rollback Bar` luôn ở ngăn trên; `Scans`, `Solid Bodies`, `Tube Cut-List` luôn ghim ở ngăn dưới; khi mở lệnh, thẻ thông số neo gọn ngay sát mép phải của cột Tree (cây vẫn nhìn thấy 100% để click chọn Plane/Sketch!). |
| **2. Shapr3D (`HBPM Desktop`)** | **• Inline On-Canvas Parameter Pill:** Ngay cạnh mũi tên kéo 3D (`Gizmo`) hiện ô nhập số trực tiếp + chốt nhanh (`[ 25.0 mm ] [Up to STL ▾] [✓]`).<br>**• Adaptive Selection Menu:** Click chọn mặt phẳng hoặc miền kín là thanh mini ngữ cảnh gợi ý ngay 3–4 lệnh phù hợp nhất. | **Triệt tiêu 80% quãng đường rê chuột ("Zero Mouse-Ping-Pong"):** Người dùng click mặt → kéo hoặc gõ số trực tiếp tại tâm nhìn → nhấn `Enter`. Chỉ 20% ca cần tùy chỉnh sâu (như góc côn, chọn nhiều mặt cắt, bù khe hàn) mới dùng tới thẻ thông số bên cạnh (*Progressive Disclosure*). |
| **3. Geomagic Design X** | **• Dedicated Mesh Lens & Live Section Snap:** Quản lý lưới Scan hàng triệu tam giác như thực thể tham chiếu hạng nhất (độ mờ, khóa chọn, cắt lát động tự bắt dính Line/Arc, bản đồ sai lệch màu). | Gom toàn bộ công cụ hiển thị Scan trên HUD thành nút **`Scan Lens ▾`** gọn sắc nét (chứa thanh trượt `Opacity`, `Lock STL`, `Auto-Clip`, `Deviation Heatmap`) thay vì bày dàn trải 7 nút chữ trên đỉnh khung nhìn. |
| **4. Siemens NX & Plasticity** | **• Command Finder + Shortcut Coaching:** Gõ từ khóa không chỉ chạy lệnh mà còn **hiển thị phím tắt** và **nháy sáng vị trí nút trên Ribbon** để người dùng học dần.<br>**• Selection Intent Bar:** Chọn nhanh quy tắc bắt hình học (`Single Edge` / `Tangent Chain G1` / `Face Loop`). | Hợp nhất ô **`Search Commands / [S]`** và **`✦ AI Co-Pilot (Ctrl+K)`** ở góc phải Header: gõ tên lệnh thì chạy/chỉ vị trí kèm phím tắt; gõ yêu cầu thiết kế tự nhiên thì gọi AI sinh khối Ghost Preview. Tích hợp dải `Selection Intent` ngay đầu thẻ lệnh `Fillet / Convert`. |
| **5. BLM ArTube & Bend-Tech** | **• Live Tube DFM & 3D-to-Straight Split View:** Báo lỗi vật lý uốn/cắt ngay khi vẽ (`CLR`, `Min Clamp`, va chạm đầu cắt Laser) và cho xem song song **Ống cong 3D + Bảng YBC ↔ Phôi ống thẳng trải Laser**. | Tích hợp huy hiệu trạng thái `DFM` trực tiếp trên từng dòng trong ngăn `Tube Cut-List` (ví dụ `OK` xanh hoặc `Clamp < 65mm` đỏ) và bổ sung nút bật nhanh **Ngăn xem đôi `Unfold / YBC Split Preview`** khi kiểm tra ống mà không cần rời cửa sổ chính. |

---

## 3. Ma trận Quyết định Thiết kế Từng Vùng (`ADOPT / UPGRADE / EXCLUDE`)

### Vùng 1 — Top Header (`34 px`) & 3-Tier CommandManager (`76 px` + `28 px` Domain Tabs)
- **`ADOPT` từ SOLIDWORKS 2025:**
  - **Dải Domain Tabs đặt sát cạnh dưới của Ribbon** (nối liền thị giác từ tab đang chọn xuống không gian làm việc): `Features` · `Sketch` · `Tube & Weldments` · `3D Scan` · `Evaluate & Export` (khi vào chế độ phác thảo, tab `Sketch` tự bật sáng kèm huy hiệu trạng thái rõ ràng).
  - **Phân tầng 3 cấp kích thước nút theo tần suất Pareto:**
    1. *Hero Buttons (`58×62 px`, icon SVG `24×24` + nhãn 2 dòng):* Dành cho nhóm lệnh cốt lõi (`Extruded Boss`, `Revolved Boss`, `Extruded Cut`, `Hole Wizard`, `Fillet▾`, `Exit Sketch`, `Smart Dimension`, `Bent Tube`, `Cut-Weld`, `2-Click Notch`, `Fit Plane`, `Live Slice`).
    2. *3-Row Compact Stacks (`20 px`/hàng, icon SVG `16×16` + nhãn ngang đầy đủ):* Dành cho nhóm lệnh tần suất vừa (`Swept Boss / Lofted Boss / Rib`, `Revolved Cut / Shell / Split Body`, `Linear Pattern▾ / Mirror / Move Body`). **Tuyệt đối dùng icon SVG `16×16`, không dùng dấu chấm đầu dòng `•`**.
    3. *Sketch `2×4` Compact Entity Grid có mũi tên Flyout `▾`:* Đặt ngay bên phải `Exit Sketch` và `Smart Dimension`, gom gọn `Line▾`, `Rect▾`, `Slot▾`, `Circle▾`, `Arc▾`, `Polygon`, `Fillet/Chamfer 2D▾`, `Corner Relief` — **0% từ viết tắt tối nghĩa**.
- **`UPGRADE` từ Siemens NX / Plasticity:**
  - Gộp `Menu Bar` + `Quick Access (Open, Save, Undo, Redo, Rebuild)` + `Document Name` + `Command Finder [S]` + `✦ Co-Pilot [Ctrl+K]` vào **1 thanh Header `34 px` duy nhất** (tiết kiệm `24 px` chiều cao so với tách rời OS Menu Bar + Header).
- **`EXCLUDE`:**
  - Xóa bỏ công tắc `DESIGN | FABRICATE` ít giá trị ở góc trái, xóa bỏ số thứ tự cứng `1..5` trên tên Tab, xóa bỏ nhóm chữ `LEGACY` trên Tab `Tube`, và xóa bỏ các nút `Undo/Redo/Views` bị lặp lại trong lòng Ribbon.

### Vùng 2 — Cột Trái: Onshape-Style Dual-Zone Tree (`256 px`, ẩn/hiện `F9`)
- **Cấu trúc 2 ngăn dọc cố định (Không dùng thanh Tab con `Design | Property | Cut-List` để triệt tiêu lỗi "2 thanh Tab chồng nhau"):**
  - **Ngăn trên (`~60%` chiều cao) — `FeatureManager History`:**
    - Đỉnh ngăn: Ô tìm kiếm & lọc nhanh `Filter (:sketch, :error, tên...)`.
    - Thân ngăn: `Front / Top / Right Plane`, `Origin`, và chuỗi lịch sử tham số (`(-) Sketch1`, `Boss-Extrude1`, `Hole-M10`, `Notch1`...) kèm icon SVG đặc trưng từng loại.
    - Chân ngăn: **Thanh `Rollback Bar` màu hổ phách** kéo dọc lên/xuống đúng chuẩn SOLIDWORKS & Onshape.
  - **Ngăn dưới (`~40%` chiều cao, có thanh kéo chia tỷ lệ) — `Bodies, Tubes & Scans Inventory`:**
    - Gom cố định 3 nhóm thực thể vật lý kèm số lượng: **`Scans (1)`**, **`Solid Bodies (4)`**, **`Tube Cut-List (12)`**.
    - Biểu tượng `Con mắt (Show/Hide)` và `Khóa (Lock)` bằng nét SVG mảnh chỉ hiện rõ khi rê chuột qua dòng đó hoặc khi đang ở trạng thái ẩn/khóa (thay thế hoàn toàn 2 cột checkbox `Vis | Lock` thô kiểu bảng tính cũ).
    - Từng cây ống trong `Tube Cut-List` hiển thị luôn quy cách (`Ø42.2×2.6 · 1660mm`) và chấm trạng thái `DFM` xanh/đỏ.

### Vùng 3 — Nhập Thông Số Lệnh: Adjacent Command Dialog + Shapr3D Inline Micro-HUD
- **Khi kích hoạt lệnh (`Extrude`, `Hole Wizard`, `2-Click Notch`, `Fillet`...):**
  1. **Thẻ `Command Dialog` (`268 px`) neo ngay sát bên phải cột Tree (`x = 268 px`, cách mép trên vùng 3D `12 px`, kéo thả tự do):**
     - Nằm ngay sát cây thiết kế nên mắt không phải đảo ngang `1,050 px` sang biên phải màn hình, đồng thời **cây thiết kế bên trái vẫn mở 100%** để người dùng click chọn `Front Plane`, `Sketch1` hoặc `Body` trực tiếp!
     - Sử dụng **Selection Chips kiểu Onshape** (mỗi mặt/cạnh đã chọn là một thẻ chip nhỏ có nút `×` xóa riêng và sáng cam trên 3D khi hover) + dải **Selection Intent kiểu NX** (`Single | Tangent G1 | Face Loop`).
     - Mọi `ComboBox` đều có mũi tên `▾` rõ ràng; tiêu đề thẻ chứa nút `✓` (Xanh lá) và `✕` (Đỏ mảnh) chuẩn `PropertyManager`, không lặp lại 2 tầng nút `OK/Cancel` trên cùng một thẻ.
  2. **Shapr3D Inline Micro-HUD ngay tại mũi tên 3D trên chi tiết:**
     - Gắn trực tiếp cạnh tay nắm kéo `Instant3D` trên mô hình là cụm pill nhỏ `[ 25.0 mm ] [⇄] [✓]`. Người dùng gõ số ngay lúc vừa click mặt và nhấn `Enter` là hoàn tất lệnh tức thì.

### Vùng 4 — Khung Nhìn 3D (`Zero-Occlusion Viewport`)
- **Translucent Heads-Up View Toolbar (`~290×32 px`) chính giữa mép trên:**
  - Nền kính mờ đồng bộ theo cả `Photo Booth` (kính sáng) và `Dark Sky` (kính tối) — chấm dứt hoàn toàn hiện tượng hộp đen đè trên giao diện sáng.
  - Gồm 6 nút icon SVG sắc nét: `Zoom to Fit [F]` · `Section View 3D [◫▾]` · **`Scan Lens [65% ▾]`** *(mở popover trượt Opacity, Lock STL, Auto-Clip, Deviation)* · `View Orientation [Space]` · `Display Style [▾]` · `Visibility Filter [▾]`.
- **Góc trái dưới:** **Interactive 3D Reference Triad (`X-Y-Z`)** thanh mảnh (click đầu trục để xoay trực diện, nhấn `Spacebar` bung hộp 26 hướng nhìn) — giải phóng hoàn toàn vùng góc trái trên từng bị khối `ViewCube` trắng `148×192 px` chiếm chỗ.
- **Góc phải trên:** **Confirmation Corner (`✓` / `✕`)** nền kính mờ đồng bộ, chỉ xuất hiện khi đang sửa `Sketch` hoặc khi người dùng thu gọn thẻ lệnh.
- **Chế độ kiểm tra ống (`ArTube Split Preview` tùy chọn ở đáy/phải):** Bật nhanh khung đối chiếu `Phôi thẳng trải Laser 1:1 + Bảng tọa độ uốn YBC` ngay khi chọn một cây ống trong `Tube Cut-List`.

### Vùng 5 — Thanh Trạng Thái Kỹ Thuật 1 Hàng (`26 px` Slim Engineering Status Bar)
- Mặc định cất dòng `Timeline` ngang dưới đáy (vì lịch sử + `Rollback Bar` đã nằm chuẩn trong ngăn trên cột trái; vẫn giữ tùy chọn bật lại trong menu `View` cho người quen Fusion).
- Hiển thị chuẩn kỹ thuật cơ khí:
  - **Trái:** Câu nhắc bước thao tác tiếp theo ngắn gọn, ngôn ngữ kỹ sư thân thiện (không in mã lỗi nội bộ kiểu `[NO_BODY]`).
  - **Phải:** Bộ lọc chọn nhanh `[Face / Edge / Body]` · Tọa độ thực `X / Y / Z (mm)` · Trạng thái ràng buộc `Fully Defined` / `(-) Under Defined (2 DOF)` · Ngữ cảnh `Editing Part / Sketch1` · Hệ đơn vị `MMGS ▾`.

---

## 4. Hệ Quy Chuẩn Đồ Họa Vector Công Nghiệp (`0% Emoji Policy`)

1. **100% Technical Vector SVG (`24×24` cho Hero, `16×16` cho Stack/Tree/HUD):**
   - Tương thích trực tiếp với bộ dựng `FusionSvgRenderer` (`2×` HiDPI supersampling) sẵn có tại `libs/TubeCAD.UI/src/Shell/FusionSvgRenderer.cpp`.
   - Độ dày nét chuẩn `1.5 px` (`stroke-linecap="round"`, `stroke-linejoin="round"`).
2. **Bảng màu ngữ nghĩa kỹ thuật (Semantic CAD Palette):**
   - *Hình học nền / Thân chi tiết:* Slate trung tính (`#64748B` trên nền sáng / `#94A3B8` trên nền tối).
   - *Tạo khối / Mặt chọn / Active Sketch (`Create & Select`):* CAD Cyan (`#0284C7` / `#0EA5E9`).
   - *Cắt gọt / Ngàm Laser / Xóa (`Cut & Notch`):* Industrial Coral (`#DC2626` / `#EF4444`).
   - *Mặt chuẩn / Rollback / Ràng buộc thiếu (`Datum & Rollback`):* Precision Amber (`#D97706` / `#F59E0B`).
   - *Lưới 3D Scan STL (`Mesh Reference`):* Scan Indigo/Violet (`#7C3AED` / `#8B5CF6`).
   - *Hợp lệ / Chốt lệnh / AI Co-Pilot (`Valid & AI`):* Emerald / Teal (`#059669` / `#0D9488`).

---

## 5. Tính Tương Thích Kiến Trúc C++ 4 Tầng & Guardrails

Thiết kế lai này khớp hoàn toàn với kiến trúc hiện hành của `TubeCAD`:
- **`MainWindow.cpp` (`380 <= 380` dòng):** Giữ nguyên **0 dòng phát sinh**; toàn bộ bố cục nằm trong `libs/TubeCAD.UI/` (`WorkflowRibbonBar`, `UnifiedDesignTreePanel`, `FloatingCommandCard` neo cạnh Tree, `ViewportHudOverlay`, `InlineGizmoHud`) và `src/app/MainWindowWorkbenchWiring.cpp` / `FusionShellController.cpp`.
- **Tái sử dụng 100% `PropertySchema` & `CommandRegistry` ở Tầng 3 (`libs/TubeCAD.App`):** Không phải viết lại logic toán học OCCT/Eigen/SolveSpace ở Tầng 1–2 của bất kỳ lệnh nào trong 48 functions.
