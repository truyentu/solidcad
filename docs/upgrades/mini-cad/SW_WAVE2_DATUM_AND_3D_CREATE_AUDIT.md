# Kiểm toán Hành vi 7 Điểm — Cụm 2 (`Wave 2`): Reference Geometry & Core 3D Create / Cut / Hole

- **Ngày kiểm toán:** 2026-12-03
- **Phạm vi Cụm 2 (`10` hạng mục Pareto 90% hằng ngày):**
  - **Reference Geometry (`W2-R01..W2-R04`):** Reference Plane (Auto-solver 1-2-3 tham chiếu), Reference Axis, Reference Point, Section View 3D & Live STL Cross-Section.
  - **Core 3D Create / Cut / Hole (`W2-C01..W2-C06`):** Extruded Boss/Base, Extruded Cut, Revolved Boss & Cut, Hole Wizard (định vị trên mặt phẳng + DIN 3124 Wrench Check), Rib / Web Stiffener, Swept Boss/Cut & Lofted Boss/Cut.
- **Nguồn đối chiếu chuẩn mực:**
  1. **Official SOLIDWORKS 2025 Help (`help.solidworks.com`)** & tài liệu cục bộ `docs/upgrades/mini-cad/inspire-solidworks/sources/` (`R09`, `R32`, `R33`).
  2. **Modern CAD Benchmarks:** **Onshape** (Unified Extrude Add/New/Remove + Mate Connector/Point Hole + On-canvas Adjacent Dialog), **Autodesk Fusion 360** (Direct Face Hole + Edge-Reference Dimensions + Unified Press-Pull/Cut), **Shapr3D** (Live Push-Pull Arrows & Inline Pill).
  3. **Kiểm toán mã nguồn C++ thực tế:** `ScanConstructPlaneTool.cpp`, `ScanDatumPointLineTools.cpp`, `DatumConstructPickBridge.h`, `ScanDatumController.cpp`, `CadEvaluateAndSketchPlaneController.cpp`, `ScanDatumConstructTools.cpp`, `ExtrudeCutTool.cpp`, `ExtrudeFeature.cpp`, `CutExtrudeFeature.cpp`, `RevolveTool.cpp`, `HoleWizardTool.cpp`, `HoleWizardFeature.h`, `RibTool.cpp`, `RibFeature.cpp`, `SweepLoftTools.cpp`, `SweepFeature.cpp`, `LoftFeature.cpp`, `SolidDirectPickCoordinator.cpp`, `SolidDirectPickExtended.cpp`, `SolidPreviewAndFlipArrow.cpp`, `SolidToolController.cpp`, `Instant3DManipulatorOps.cpp`, `ParametricFeatureEditOps.cpp`.
  4. **Kiểm thử thực chiến Computer Use sống trên `TubeCAD.exe` (`1366×768`, `Photo Booth`, trên khối 3D thật `Extrude5` + Sketch hở `Sketch3` + Sketch kín `Sketch4`):** 13 ảnh chụp bằng chứng tại `debug_output/wave2-sw-audit-20261203/`.

---

## 1. Bảng Tổng kết Kết quả Kiểm toán Cụm 2 (`10` Hạng mục)

| Mức độ đạt chuẩn | Số lượng | Danh sách ID |
|---|---:|---|
| 🚨 **CRITICAL GAP** *(sai triết lý cốt lõi hoặc lỗi ngầm `Preview ≠ Commit`)* | **3** | `W2-R02` (`Reference Axis`), `W2-C02` (`Extruded Cut`), `W2-C04` (`Hole Wizard`) |
| ⚠️ **PARTIAL** *(có lõi tốt nhưng thiếu cơ chế bắt B-Rep / Thin / Draft / Circular Sweep / Connectors)* | **5** | `W2-R01` (`Reference Plane`), `W2-R03` (`Reference Point`), `W2-C01` (`Extruded Boss`), `W2-C05` (`Rib`), `W2-C06` (`Sweep & Loft`) |
| ✅ **GOOD** *(gần chuẩn SOLIDWORKS; chỉ cần tinh chỉnh UX hiện đại)* | **2** | `W2-R04` (`Section View 3D & Live Slice`), `W2-C03` (`Revolved Boss & Cut`) |
| ❌ **MISSING** | **0** | *(Không có lệnh bị thiếu hẳn ở Cụm 2)* |

### Bằng chứng Computer Use sống (`debug_output/wave2-sw-audit-20261203/`)

| Ảnh chụp thực tế | Điều đã chứng minh trực tiếp trên `TubeCAD.exe` |
|---|---|
| [w2-01-extrude-live-solid.png](../../../debug_output/wave2-sw-audit-20261203/w2-01-extrude-live-solid.png) | Bấm `Extrude` từ Sketch hở `Sketch3` báo lỗi đỏ `[NO_SKETCH]` (**thiếu `Thin Feature`**), camera đứng im ở view 2D `Front`, tay kéo ma `Instant3D Extrude: 20.0 mm` vẫn hiện lơ lửng, `Weld Gap` bị cắt cụt dưới card. |
| [w2-02-extrude-live-closed-3d.png](../../../debug_output/wave2-sw-audit-20261203/w2-02-extrude-live-closed-3d.png) | `Extrude` trên biên dạng kín `Sketch4` có preview xanh đẹp + tay kéo `Instant3D` + nút `⇄ Flip`, **nhưng 3 checkbox dưới (`Merge Result`, `Through All`, `Flip Direction`) bị cắt cụt hoàn toàn khỏi card ở `1366×768`** do hiển thị thừa `Depth 2` & `Weld Gap`. |
| [w2-03-construct-plane-card.png](../../../debug_output/wave2-sw-audit-20261203/w2-03-construct-plane-card.png) | **Bằng chứng điểm mù B-Rep:** Click thẳng giữa mặt phẳng trước của khối 3D `Extrude5` khi mở `Reference Plane` → tia ray **xuyên thẳng qua khối 3D**, bắt nhầm `Top Plane (XZ)` phía sau (`N=(0,1,0)`). Card nhồi 1 nút `References (click to clear)` và hiện thừa `Fallback Base / Auto Line+Pt / Angle`. |
| [w2-04-datum-axis-card.png](../../../debug_output/wave2-sw-audit-20261203/w2-04-datum-axis-card.png) | `Datum Line / Axis` chỉ có 6 ô nhập tọa độ thô `P1/P2 X,Y,Z`, không hỗ trợ chọn 2 mặt phẳng / mặt trụ B-Rep / cạnh B-Rep, hiển thị 2 banner lỗi đỏ trùng lặp. |
| [w2-05-section3d-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-05-section3d-live.png) | `Section View 3D` kích hoạt nhanh 1 chạm từ `Sec 3D`, card gọn gàng, cắt mượt khối `Extrude5` bằng `vtkPlane`, nhưng **rỗng ruột (không tô màu nắp cắt `Section Cap`)**, không có mũi tên kéo / vòng xoay X-Y trên canvas. |
| [w2-06-hole-wizard-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-06-hole-wizard-live.png) | **Điểm sáng + Lỗ hổng lớn của `Hole Wizard`:** Ống khẩu ảo `DIN 3124 (Ø26mm)` xanh lá hiển thị cực kỳ trực quan khi click mặt khối `Extrude5`, **nhưng vị trí lỗ lưu tọa độ thô `Center X = -6.19, Y = -24.48, Z = 20`** — hoàn toàn không có 2D Position Sketch hay kích thước căn mép; `Multi-Point` & `Socket Length` bị cắt cụt ở đáy card. |
| [w2-07-cut-extrude-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-07-cut-extrude-live.png) | `Cut Extrude` dùng chung form dài của `Extrude` nên hiện thừa `Weld Gap (mm)` và cắt cụt `Through All` ở đáy card; hiện ô `Selected Contours` & `From Offset` dù `CutExtrudeFeature::recompute()` **bỏ qua cả 2 khi nhấn OK**. |
| [w2-08-revolve-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-08-revolve-live.png) | `Revolve` gọn gàng, tự nhận `Auto CLine`, có tay kéo góc `Instant3D Revolve: 360.0°` + `⇄ Flip`, thiếu `Thin Feature`, `Direction 2`, và `Merge Result`. |
| [w2-09-rib-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-09-rib-live.png) · [w2-09b](../../../debug_output/wave2-sw-audit-20261203/w2-09b-rib-live.png) · [w2-09c](../../../debug_output/wave2-sw-audit-20261203/w2-09c-rib-empty-test.png) | `Rib` mở card khi chưa có khối (`w2-09c`, thiếu `Draft Angle` & ô chọn Sketch/Body), **nhưng khi đã có khối `Extrude5` + `Sketch3` và vừa đóng lệnh trước bằng `✕` (`w2-09`, `w2-09b`), bấm nút `Rib` giữ trạng thái `Solid command cancelled` không hiện card** (cần kiểm tra race/hook kích hoạt khi tích hợp). |
| [w2-10-sweep-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-10-sweep-live.png) · [w2-11-loft-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-11-loft-live.png) | `Sweep` & `Loft` không có `Circular Profile Sweep` 1-click, không có `Guide Curves` / `Loft Connectors`; khi mới có 1 sketch kín (`Sketch4`), cả 2 nút chọn cùng tự gán `Sketch4` và hiện 2 khung cảnh báo trùng nội dung. |

---

## 2. Phân tích Chi tiết Theo Mẫu Chuẩn 7 Điểm (`W2-R01` → `W2-C06`)

### Nhóm A — Reference Geometry (`W2-R01..W2-R04`)

---

#### `W2-R01` — Reference Plane (Tự suy luận 1 / 2 / 3 Tham chiếu)
- **Đánh giá hiện tại:** ⚠️ **PARTIAL** *(lõi Auto-Solver tốt cho Datum/STL, nhưng mù hoàn toàn với B-Rep Solid Face/Edge/Cylinder và chưa tham số hóa)*
- **Vị trí code:** [ScanConstructPlaneTool.cpp](../../../libs/TubeCAD.App/tools/scan/ScanConstructPlaneTool.cpp#L126-L477), [DatumConstructPickBridge.h](../../../src/app/DatumConstructPickBridge.h#L26-L140), [ScanDatumController.cpp](../../../src/app/ScanDatumController.cpp#L350-L482).
- **1. Luồng vào lệnh (Pre-Select ↔ Tool-First):**
  - *Chuẩn SOLIDWORKS:* Pre-select 1 mặt phẳng (Face/Plane) hoặc 2 mặt phẳng song song/nghiêng hoặc 1 trục + 1 điểm rồi bấm `Reference Geometry › Plane` → tự nạp đủ vào `First / Second / Third Reference` và dựng preview ngay. Tool-First bấm `Plane` trước rồi click lần lượt tối đa 3 đối tượng trên 3D/Tree.
  - *Thực tế `TubeCAD`:* `DatumConstructPickBridge::seedPreselection` (`DatumConstructPickBridge.h:26-46`) mới nạp được **tối đa 1** đối tượng pre-select (`Plane` HOẶC `Point` HOẶC `Axis`), không nạp được Solid Face hay 2 đối tượng cùng lúc.
- **2. Nhịp chuột & Preview:**
  - *Chuẩn SOLIDWORKS:* 3 hộp `First / Second / Third Reference` riêng biệt; mỗi lần chọn hiện trạng thái `Under Defined` (vàng) → `Fully Defined` (xanh lá) kèm mặt phẳng preview mờ + mũi tên pháp tuyến có thể kéo trực tiếp khoảng Offset trên viewport.
  - *Thực tế `TubeCAD`:* Có mặt preview màu cyan + mũi tên (`syncDraftPreview`, `w2-03`). Tuy nhiên chỉ có **1 nút `References (click to clear)`** không hiện tên từng tham chiếu đã chọn, bấm vào là **xóa trắng toàn bộ** (`ScanDatumController.cpp:315-318`), và chưa kéo trực tiếp được khoảng Offset trên 3D.
- **3. FSM Phím / Esc / Enter:**
  - *Chuẩn SOLIDWORKS:* `Enter` / `D` xác nhận khi `Fully Defined`; `Esc` hủy; `Delete` xóa riêng 1 tham chiếu đang bôi đen.
  - *Thực tế `TubeCAD`:* `Esc` / `OK` hoạt động chuẩn; nhưng vì `AutoOrOffset` âm thầm fallback về mặt `XY` (`ScanConstructPlaneTool.cpp:242`) nên vừa mở lệnh dù chưa chọn gì (`0 selected`) nút `OK` đã sáng xanh!
- **4. Suy luận thông minh (`Smart Auto-Inference`):**
  - *Chuẩn SOLIDWORKS:* Tự suy luận toàn diện trên cả **B-Rep Solid** lẫn Datum: 1 Planar Face → `Offset`; 2 Planar Faces → `Midplane`; Planar Face + Vertex → `Parallel @ Point`; Planar Face + Edge/Axis → `Angle`; Cylinder Face + Plane → `Tangent`; Curve + Endpoint → `Normal to Curve`.
  - *Thực tế `TubeCAD`:* **Rất đáng khen** là `ScanConstructPlaneTool.cpp:263-286` ĐÃ viết Auto-Solver cho 7 tổ hợp Datum/STL (`3-Pt`, `2 Planes→Midplane`, `Plane+Pt→Parallel`, `Plane+Line→Angle`, `Line+Pt→Normal/Through`, `2 Lines`, `1 Line→Normal@Mid`). **NHƯNG lỗ hổng lớn:** `ScanDatumController.cpp:414-482` **không raycast B-Rep Solid Bodies!** Khi làm việc với pát 3D (như `Extrude5` trong [w2-03-construct-plane-card.png](../../../debug_output/wave2-sw-audit-20261203/w2-03-construct-plane-card.png)), click mặt pát bị xuyên qua mặt khối ăn nhầm Plane gốc; đồng thời **thiếu hẳn `Tangent` (mặt trụ ống), `Perpendicular`, và `Number of Planes` (mảng mặt song song)**.
- **5. Xử lý Edge-Case UX:**
  - *Thực tế `TubeCAD`:* Đã chặn tốt 3 điểm trùng nhau (`COINCIDENT_POINTS < 0.5mm`), 3 điểm thẳng hàng (`COLLINEAR_POINTS`), và điểm nằm trên đường (`POINT_ON_LINE`). Tuy nhiên card luôn phơi bày cùng lúc `Fallback Base`, `Auto Line+Pt`, `Offset`, `Angle` gây rối mắt ở mọi chế độ (`w2-03`).
- **6. Vòng đời Edit & Undo:**
  - *Chuẩn SOLIDWORKS:* `Plane1` là **Parametric Feature** nằm trong cây lịch sử, sửa độ dày khối cha thì `Plane1` offset theo, click phải có `Edit Feature`.
  - *Thực tế `TubeCAD`:* `commit()` (`ScanConstructPlaneTool.cpp:451`) chỉ lưu `Geometry::Plane` tĩnh (snapshot) vào `PartDocument` (`Undo/Redo` thêm/xóa hoạt động, **nhưng KHÔNG cập nhật khi khối cha đổi kích thước và KHÔNG có `Edit Feature`**).
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Học **Onshape + Fusion 360**: (a) Thay 1 nút `References` bằng **3 Reference Chips độc lập `[Ref 1 ×] [Ref 2 ×] [Ref 3 ×]`** + **Progressive Disclosure** (chỉ hiện ô `Offset` khi Offset, chỉ hiện `Angle` khi Angle, ẩn `Fallback Base` khi đã pick); (b) Bổ sung raycast **OCCT B-Rep Face / Cylindrical Face / Edge / Vertex** vào `ScanDatumController` (ưu tiên theo độ sâu `hitT` chung giữa B-Rep & STL) + `Tangent` trên ống tròn (cực hữu ích khi vẽ pát tiếp tuyến vỏ ống!); (c) Cho kéo trực tiếp mũi tên Offset trên canvas (`Shapr3D Inline Pill`) + `Ctrl + Drag` trên mặt phẳng gốc ngoài viewport để nhân bản nhanh `Offset Plane` (phản xạ vàng số 1 của cao thủ SOLIDWORKS!).

---

#### `W2-R02` — Reference Axis (Trục tham chiếu)
- **Đánh giá hiện tại:** 🚨 **CRITICAL GAP**
- **Vị trí code:** [ScanDatumPointLineTools.cpp](../../../libs/TubeCAD.App/tools/scan/ScanDatumPointLineTools.cpp#L244-L416), [ScanDatumController.cpp](../../../src/app/ScanDatumController.cpp#L414-L482).
- **1. Luồng vào lệnh:**
  - *Chuẩn SOLIDWORKS:* Hỗ trợ 5 phương pháp tự động theo đối tượng chọn: `One Line/Edge/Axis`, `Two Planes` (giao tuyến 2 mặt), `Two Points/Vertices`, `Cylindrical/Conical Face` (trục lỗ/ống), `Point and Face/Plane` (vuông góc qua điểm).
  - *Thực tế `TubeCAD`:* `DatumLineTool` **chỉ hỗ trợ duy nhất `2 Points` (hoặc gõ tay 6 số `P1 X/Y/Z`, `P2 X/Y/Z`)** ([w2-04-datum-axis-card.png](../../../debug_output/wave2-sw-audit-20261203/w2-04-datum-axis-card.png)). Không hỗ trợ pre-select mặt trụ, cạnh B-Rep, hay 2 mặt phẳng.
- **2. Nhịp chuột & Preview:**
  - *Thực tế `TubeCAD`:* Có đoạn thẳng preview `P1 → P2` khi đã bắt được 2 điểm Datum/STL, nhưng không thể click cạnh khối 3D, đỉnh khối 3D, mặt trụ, hay 2 mặt phẳng trên Tree/3D. Card chiếm chiều cao lớn vì 6 ô tọa độ XYZ và hiện **2 khung báo lỗi đỏ trùng lặp nhau** (`w2-04`).
- **3. FSM Phím / Esc / Enter:** `Esc` hủy và dọn preview tốt; thiếu nút `Clear` từng điểm.
- **4. Suy luận thông minh:** **0% auto-inference** trên B-Rep — bắt buộc nhập 2 điểm. (Trục ống STL có lệnh riêng `Fit Cylinder`, nhưng trục lỗ/ống CAD B-Rep hoàn toàn không có đường tạo nhanh!).
- **5. Xử lý Edge-Case UX:** Chặn đoạn quá ngắn (`< 0.5 mm`, `DEGENERATE_LINE`). Cần thêm cảnh báo `Two Parallel Planes` khi mở rộng giao tuyến 2 mặt phẳng.
- **6. Vòng đời Edit & Undo:** `AddDatumAxisCommand` có Undo/Redo nhưng trục tạo ra là tọa độ tĩnh, không tham số hóa theo mặt trụ hay 2 mặt phẳng cha.
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Học **SOLIDWORKS Auto-Axis + Onshape Mate Connector**: Thu gọn 6 ô XYZ vào mục gập `Coordinates (Advanced)`, thay thế mặt tiền card bằng **1 khe Auto-Pick thông minh** chấp nhận: `1 Cylindrical/Conical Face` → Trục tâm; `2 Planes/Planar Faces` → Giao tuyến; `1 Linear Edge` → Trục cạnh; `2 Points/Vertices` → Đường nối; `1 Point + 1 Plane/Face` → Trục pháp tuyến qua điểm. (Gộp chung mượt mà với `Temporary Axes` hiển thị mờ trên mọi lỗ/ống khi bật `Revolve` hay `Circular Pattern`!).

---

#### `W2-R03` — Reference Point (Điểm tham chiếu)
- **Đánh giá hiện tại:** ⚠️ **PARTIAL**
- **Vị trí code:** [ScanDatumPointLineTools.cpp](../../../libs/TubeCAD.App/tools/scan/ScanDatumPointLineTools.cpp#L55-L240).
- **1. Luồng vào lệnh:**
  - *Chuẩn SOLIDWORKS:* 6 chế độ tự suy luận: `Arc Center` (tâm cung/lỗ/mặt trụ), `Center of Face` (trọng tâm mặt), `Intersection` (giao 2 cạnh / cạnh-mặt / trục-mặt), `Projection` (chiếu điểm lên mặt), `On Vertex/Point`, `Along Curve Distance / %` (chia đều N điểm trên cạnh).
  - *Thực tế `TubeCAD`:* `DatumPointTool` chỉ có 2 chế độ: `Surface / XYZ` (click STL hoặc gõ X/Y/Z) và `Midpoint (2-Pt)`. Không bắt được đỉnh/cạnh/tâm lỗ/mặt của khối B-Rep CAD!
- **2. Nhịp chuột & Preview:** Có chấm preview 3D `P1 / P2 / Midpoint` và tự đồng bộ giá trị ngược về 3 ô `X / Y / Z`.
- **3. FSM Phím / Esc / Enter:** `Esc`/`OK` chuẩn.
- **4. Suy luận thông minh:** Chưa tự nhận tâm cung tròn (`Arc Center`), trọng tâm mặt (`Center of Face`), hay giao điểm (`Intersection`) khi click hình học B-Rep.
- **5. Xử lý Edge-Case UX:** Kiểm tra hữu hạn tốt (`INVALID_COORD`), báo rõ `NEED_TWO_POINTS` khi ở chế độ Midpoint.
- **6. Vòng đời Edit & Undo:** `AddDatumPointCommand` hỗ trợ Undo/Redo nhưng là điểm tĩnh thế giới, không liên kết tham số.
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Bổ sung raycast B-Rep để 1 click vào **mép lỗ tròn / mặt trụ → `Arc Center`**, **mặt phẳng → `Center of Face`**, **2 đường/cạnh/mặt → `Intersection`**, và **1 cạnh + tỉ lệ `%` → `Along Edge`** (cực kỳ hữu ích khi dựng điểm nối giằng ống roll-cage ở đúng 50% hoặc 1/3 chiều dài ống!).

---

#### `W2-R04` — Section View 3D & Live STL Cross-Section
- **Đánh giá hiện tại:** ✅ **GOOD** *(nhanh, hữu ích thực chiến; cần thêm nắp tô đặc `Section Cap` & tay kéo trực tiếp)*
- **Vị trí code:** [CadEvaluateAndSketchPlaneController.cpp](../../../src/app/CadEvaluateAndSketchPlaneController.cpp#L141-L469), [ScanDatumConstructTools.cpp](../../../libs/TubeCAD.App/tools/scan/ScanDatumConstructTools.cpp#L259-L407).
- **1. Luồng vào lệnh:**
  - *Chuẩn SOLIDWORKS:* Bấm 1 nút `Section View` trên `Heads-Up View Toolbar` → bật tức thì mặt cắt ở `Front/Top/Right` hoặc mặt đang pre-select; bấm `OK` giữ mặt cắt bật để tiếp tục thiết kế/đo đạc bên trong; bấm lại nút `Section View` để tắt.
  - *Thực tế `TubeCAD`:* **Rất sát chuẩn SOLIDWORKS!** Nút `Sec 3D` nằm ngay trên thanh HUD trên viewport ([w2-05-section3d-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-05-section3d-live.png)), bấm `OK` giữ mặt cắt bật (`onCardCommit`, dòng `308-313`), bấm lại `Sec 3D` để tắt sạch. Đồng thời có `Live Slice` riêng cho STL (`datum.live_slice`) và tùy chọn `Also Clip Reference STL Mesh` tích hợp chung cực tiện!
- **2. Nhịp chuột & Preview:**
  - *Thực tế `TubeCAD`:* Kéo `Live Slide` trong card trượt mặt phẳng cắt `vtkPlane` tức thì ở 60fps. **Thiếu:** Không kéo được trực tiếp mũi tên/mặt cắt trên 3D canvas (phải kéo slider trong card), và **không có `Show Section Cap` (tô màu mặt cắt đặc)** nên khối 3D khi bị cắt trông như vỏ rỗng (`w2-05`).
- **3. FSM Phím / Esc / Enter:** `Esc`/`Cancel` tắt sạch mặt cắt và hoàn trả trạng thái nút `Sec 3D`; `OK`/`Enter` ẩn card nhưng giữ nguyên mặt cắt bật — đúng chuẩn SOLIDWORKS!
- **4. Suy luận thông minh:**
  - *Lỗ hổng nhỏ:* Tùy chọn `Custom Datum` hiện hardcode lấy *mặt phẳng tùy biến đầu tiên trong danh sách* (`CadEvaluateAndSketchPlaneController.cpp:358-360`), thay vì cho click chọn trực tiếp bất kỳ mặt phẳng B-Rep hay Datum Plane nào trên viewport/Tree.
- **5. Xử lý Edge-Case UX:** Tách biệt rất khôn ngoan: không cắt mất Datum Plane mờ hay nét Sketch (`lines 435-442`) nên vẫn nhìn thấy bản vẽ 2D khi đang cắt lát! Thiếu góc xoay `Rotate X / Rotate Y` và thiếu `Section 2 / Section 3` (cắt góc 1/4 để xem bên trong ngã ba ống).
- **6. Vòng đời Edit & Undo:** `Section 3D` là chế độ hiển thị (không làm bẩn Undo Stack, đúng chuẩn); `LiveSectionTool` có `UpdateLiveSectionCommand` Undo/Redo cho trạng thái lát cắt STL.
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Học **Shapr3D + SOLIDWORKS Cap Fill**: (a) Thêm **Section Cap Color** (stencil buffer / `vtkCutter` + `vtkContourTriangulator` tô mặt đặc màu xanh nhạt/cam) để phân biệt tức thì thành ống dày hay rỗng; (b) Thêm **mũi tên kéo + vòng xoay trực tiếp trên mặt cắt 3D**; (c) Hợp nhất UX nút `Section 3D` + `STL Live Slice` gọn trên 1 pill `Heads-Up` v2.1 (đúng thiết kế `SPEC_DESKTOP_UI_V2.md`).

---

### Nhóm B — Core 3D Create / Cut / Hole (`W2-C01..W2-C06`)

---

#### `W2-C01` — Extruded Boss / Base
- **Đánh giá hiện tại:** ⚠️ **PARTIAL** *(có nhiều điểm mạnh đặc thù fabrication, nhưng thiếu `Thin Feature`, `Draft` chết, bug `Flip` ở `Up to Body`, và Card bị cắt cụt ở `1366×768`)*
- **Vị trí code:** [ExtrudeCutTool.cpp](../../../libs/TubeCAD.App/tools/solid/ExtrudeCutTool.cpp#L38-L449), [ExtrudeFeature.h](../../../libs/TubeCAD.Model/include/TubeCAD/Model/Features/ExtrudeFeature.h#L13-L113), [ExtrudeFeature.cpp](../../../libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp#L55-L422), [SolidDirectPickCoordinator.cpp](../../../src/app/SolidDirectPickCoordinator.cpp#L346-L407), [Instant3DManipulatorOps.cpp](../../../src/app/Instant3DManipulatorOps.cpp#L364-L394).
- **1. Luồng vào lệnh (Pre-Select ↔ Tool-First):**
  - *Chuẩn SOLIDWORKS:* (a) Đang ở trong Sketch → bấm `Extrude` → tự thoát Sketch, **tự xoay camera sang Trimetric/Isometric**, dựng preview 3D ngay; (b) Pre-select Sketch → bấm `Extrude`; (c) **Tool-First** (chưa có Sketch) → bấm `Extrude` → nhắc `"Select a plane or planar face to sketch"` → click mặt phẳng → tự vào Sketch → thoát Sketch → tự mở `Extrude`.
  - *Thực tế `TubeCAD`:* Luồng (a) & (b) có hoạt động (`MainWindowWorkbenchWiring.cpp:382-389`), **nhưng khi bấm `Extrude` từ Sketch thì camera KHÔNG tự xoay nghiêng 3D** (đứng im phẳng lì ở `Front`, [w2-01-extrude-live-solid.png](../../../debug_output/wave2-sw-audit-20261203/w2-01-extrude-live-solid.png)). Luồng (c) **Tool-First bị cụt**: báo lỗi đỏ `[NO_SKETCH]` thay vì mời chọn Plane.
- **2. Nhịp chuột & Preview:**
  - *Điểm mạnh:* Live preview khối xanh mờ rất đẹp + tay nắm `Instant3D Extrude` có thước snap 5mm / 0.5mm (Shift) + nút `⇄ Flip` nổi ngay đầu mũi tên + click trực tiếp miền `Selected Contours` trong Sketch ([w2-02-extrude-live-closed-3d.png](../../../debug_output/wave2-sw-audit-20261203/w2-02-extrude-live-closed-3d.png)). Đặc sản `Up to STL` và `Up to Body` (tự ôm sát vỏ ống roll-cage + chừa `Weld Gap`!) vượt trội cho ngành cơ khí khung ống.
  - *Lỗ hổng:* Ở độ phân giải laptop `1366×768` (`w2-02`), `FloatingCommandCard` nhồi cùng lúc 11 field (kể cả `Depth 2` và `Weld Gap` vốn vô nghĩa ở chế độ `Normal`), làm **3 checkbox quan trọng (`Merge Result`, `Through All`, `Flip Direction`) bị cắt mất hoàn toàn dưới vùng cuộn**!
- **3. FSM Phím / Esc / Enter:** `Enter` / `D` commit, `Esc` hủy sạch preview.
- **4. Suy luận thông minh:**
  - *Chuẩn SOLIDWORKS:* (a) Gặp **Sketch hở** (ví dụ 1 chữ L hay 1 đoạn thẳng) → **tự động kích hoạt `Thin Feature`** (đùn vách dày `T` mm, `One-Direction / Mid-Plane / Two-Direction` + `Cap Ends`); (b) Tự tick `Merge Result` khi đã có khối.
  - *Thực tế `TubeCAD`:* Đã tự tick `Merge Result` (`ExtrudeCutTool.cpp:120`), **nhưng hoàn toàn KHÔNG có `Thin Feature`**: Sketch hở bị chặn cứng bởi `"Sketch profile is not closed"` (`ExtrudeFeature.cpp:106-110`, [w2-01](../../../debug_output/wave2-sw-audit-20261203/w2-01-extrude-live-solid.png)) — và tệ hơn, tay kéo ma `Instant3D Extrude: 20.0 mm` vẫn hiện trên nét hở dù báo lỗi đỏ!
- **5. Xử lý Edge-Case UX & Bug C++ phát hiện được:**
  - **Bug #1 (Dead Code `Draft Angle`):** `ExtrudeFeature.h:65` có `setDraftAngle(double)`, nhưng `ExtrudeFeature.cpp::recompute()` **không hề dùng `m_draftAngle`** ở bất kỳ dòng nào, và UI cũng không có ô `Draft`!
  - **Bug #2 (`Flip Direction` vô tác dụng ở chế độ `Up to Body`):** `ExtrudeCutTool.cpp:311` truyền `extrude.setFlipDirection(m_flip)` cho `UpToBody`, **nhưng `ExtrudeFeature.cpp:207` chỉ đảo `unitDir.Reverse()` khi `m_directionMode == ExtrudeDirection::Normal`**! Hậu quả: nếu ống/khối mục tiêu nằm phía sau pháp tuyến Sketch, bấm `Flip` vẫn báo lỗi `"Target body lies behind extrusion direction"` (`line 239`)!
  - **Thiếu điều kiện kết thúc SOLIDWORKS:** Thiếu `Up to Next`, `Up to Surface`, `Offset from Surface`, `Up to Vertex`, và thiếu `From: Surface/Face/Vertex` (hiện mới có `From Offset` số mm).
- **6. Vòng đời Edit & Undo:** `AddSolidFeatureCommand` có Undo/Redo sạch; `ParametricFeatureEditOps.cpp:131-138` hỗ trợ `Edit Feature` với live preview & tự tính lại con (`downstream`). *(Lưu ý: `Edit Feature` không cho đổi từ `Normal` sang `UpToBody`/`UpToStl` và ngược lại).*
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Học **Onshape + Shapr3D**: (a) **Progressive Disclosure** trên Adjacent Dialog v2.1: ẩn `Depth 2` trừ khi `TwoSides`, ẩn `Weld Gap` trừ khi `Up to STL / Up to Body`, ẩn `Through All` khi đang ở `Boss` → toàn bộ Card vừa khít không bao giờ bị cắt cụt ở `1366×768`; (b) Bổ sung **Tab/Toggle `Solid | Thin`** (tự bật `Thin` khi chọn Sketch hở — cực mạnh để vẽ pát uốn chữ U/L chỉ từ 1 đường polyline!); (c) Cho phép **gõ số trực tiếp vào `Shapr3D Inline Pill`** ngay đầu mũi tên kéo 3D; (d) Sửa ngay bug `Flip` ở `UpToBody`, triển khai `Draft Angle` (OCCT `BRepOffsetAPI_DraftAngle`), và tự xoay camera `Isometric` khi vào `Extrude` từ Sketch phẳng.

---

#### `W2-C02` — Extruded Cut
- **Đánh giá hiện tại:** 🚨 **CRITICAL GAP** *(Phát hiện lỗi nghiêm trọng `Preview ≠ Commit` trong `CutExtrudeFeature` + thiếu `Flip Side to Cut` + `Through All` không tách 1 chiều / 2 chiều)*
- **Vị trí code:** [ExtrudeCutTool.cpp](../../../libs/TubeCAD.App/tools/solid/ExtrudeCutTool.cpp#L121-L135), [ExtrudeCutTool.cpp](../../../libs/TubeCAD.App/tools/solid/ExtrudeCutTool.cpp#L338-L377), [CutExtrudeFeature.h](../../../libs/TubeCAD.Model/include/TubeCAD/Model/Features/CutExtrudeFeature.h#L15-L58), [CutExtrudeFeature.cpp](../../../libs/TubeCAD.Model/src/Features/CutExtrudeFeature.cpp#L62-L241).
- **1. Luồng vào lệnh:** Giống `Extrude`: hỗ trợ đang trong Sketch hoặc pre-select Sketch, nhưng thiếu `Tool-First` và không tự xoay camera 3D. Điểm cộng lớn: `ExtrudeCutTool.cpp:121-135` **tự tính tích vô hướng từ gốc Sketch tới tâm khối mục tiêu để tự động quay mũi tên cắt vào trong vật liệu (`auto-flip`)** — đúng phản xạ thông minh của SOLIDWORKS!
- **2. Nhịp chuột & Preview:** Dùng chung card với `Extrude` ([w2-07-cut-extrude-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-07-cut-extrude-live.png)), nên bị thừa `Weld Gap (mm)`, thừa `Merge Result`, thừa `Up to STL / Up to Body` (chọn vào thì báo lỗi đỏ `BOSS_ONLY`), và **bị cắt cụt checkbox `Through All (Cut)` ở đáy card**.
- **3. FSM Phím / Esc / Enter:** `Enter`/`D` commit, `Esc` hủy.
- **4. Suy luận thông minh & LỖI NGHIÊM TRỌNG (`Preview ≠ Commit`):**
  - **🚨 BUG NGHIÊM TRỌNG ĐÃ CHỨNG MINH TRONG C++:**
    - Ở `buildPreviewShape()` (`ExtrudeCutTool.cpp:338-350`), chế độ Cut truyền **đầy đủ** `m_selectedContours` và `m_fromOffsetMm` vào `ExtrudeFeature` tạm để dựng preview.
    - **NHƯNG ở `commit()` (`ExtrudeCutTool.cpp:366-371`)**, `CutExtrudeFeature` chỉ nhận `sketch`, `target`, `depth`, `throughAll`, `flip` — **VỨT BỎ HOÀN TOÀN `m_selectedContours`, `m_fromOffsetMm`, và `Symmetric/TwoSides`**!
    - Trong `CutExtrudeFeature.cpp:111-118`, lõi chỉ cắt duy nhất **`builtProfs.front()` (Contour đầu tiên)**! Nghĩa là nếu Sketch có **2 lỗ/rãnh khoét** (ví dụ 2 lỗ nhẹ cân trên pát), preview cắt cả 2 (hoặc cắt Contour #2 đã chọn), **nhưng bấm OK thì lỗ thứ 2 biến mất sạch (hoặc cắt nhầm lỗ #1)!**
  - **🚨 THIẾU 3 CHỨC NĂNG 90% CỦA SOLIDWORKS CUT:**
    1. **Thiếu `Flip Side to Cut`** (cắt bỏ phần vật liệu *bên ngoài* biên dạng — dùng liên tục để tỉa viền pát / trim góc!).
    2. **`Through All` luôn cắt cả 2 chiều (`CutExtrudeFeature.cpp:165-186`):** dịch mặt đầu `-span` và đùn `3*span`, nên **KHÔNG THỂ cắt `Through All` 1 chiều** (ví dụ đục 1 vách trên của ống hộp mà không đục thủng vách đáy đối diện!). SOLIDWORKS tách rõ **`Through All`** (1 chiều) và **`Through All - Both`** (2 chiều).
    3. **Thiếu `Up to Next` / `Up to Surface` / `Thin Feature Cut` / `Feature Scope`** (chọn cắt những khối nào trong Multi-Body — hiện chỉ cắt đúng 1 `targetBody`).
- **5. Xử lý Edge-Case UX:** `CutExtrudeFeature.cpp:215-226` kiểm tra thể tích rất chặt (`Cut tool does not intersect target body`, chặn cắt mất toàn bộ khối) — rất tốt!
- **6. Vòng đời Edit & Undo:** Có `AddSolidFeatureCommand` Undo/Redo + `Edit Feature` + `Instant3D` kéo chiều sâu (`Instant3DManipulatorOps.cpp:396-405`).
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Học **Onshape & Fusion 360**: (a) Cho phép chuyển tức thì `New | Add (Merge) | Remove (Cut) | Intersect` trong cùng 1 lệnh Extrude (hoặc kéo tay nắm đâm xuyên vào khối tự gợi ý chuyển `Cut`); (b) **Bắt buộc đồng bộ `CutExtrudeFeature`** hỗ trợ đa biên dạng (`all profiles` / `selectedProfileIndices`), `From Offset`, `Through All (1-Dir)` vs `Through All - Both`, `Up to Next`, `Flip Side to Cut`, `Draft`, và `Feature Scope` (chọn nhiều Body bị cắt).

---

#### `W2-C03` — Revolved Boss & Cut
- **Đánh giá hiện tại:** ✅ **GOOD** *(thiết kế gần chuẩn SOLIDWORKS nhất Cụm 2; chỉ cần bổ sung `Thin Feature`, `Direction 2`, và `Merge Result`)*
- **Vị trí code:** [RevolveTool.cpp](../../../libs/TubeCAD.App/tools/solid/RevolveTool.cpp#L22-L402), [SolidDirectPickExtended.cpp](../../../src/app/SolidDirectPickExtended.cpp#L338-L402), [Instant3DManipulatorOps.cpp](../../../src/app/Instant3DManipulatorOps.cpp#L445-L456).
- **1. Luồng vào lệnh:** Hỗ trợ từ trong Sketch (`sketch.to_revolve`) hoặc ngoài Sketch (`part.revolve`); thiếu `Tool-First` chọn mặt phẳng khi chưa có Sketch.
- **2. Nhịp chuột & Preview:** Rất ấn tượng ([w2-08-revolve-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-08-revolve-live.png)): tự động ưu tiên `Auto CLine` (Centerline trong Sketch), cho phép click thẳng bất kỳ **đoạn thẳng trong Sketch** hoặc **cạnh thẳng trên khối 3D** làm trục xoay (`SolidDirectPickExtended.cpp:338-377`), hỗ trợ chọn `Selected Contours` trên canvas, có tay kéo góc `Instant3D Revolve: 360.0°` (snap 15° / 1° khi giữ Shift) + nút `⇄ Flip`. Card vừa gọn không bị cắt cụt ở `1366×768`!
- **3. FSM Phím / Esc / Enter:** `Enter`/`D` commit, `Esc` hủy sạch.
- **4. Suy luận thông minh:**
  - *Điểm sáng:* Có `Auto CLine` và hàm kiểm lỗi hình học **`axisCrossesClosedProfilesInterior()` (`RevolveTool.cpp:22-66, 258-263`)** chặn ngay trục xoay cắt ngang qua lòng biên dạng (tránh tự cắt thân OCCT crash) với thông báo rất rõ!
  - *Còn thiếu:* Chưa tự kích hoạt `Thin Feature` khi biên dạng Revolve bị hở (ví dụ vẽ 1 nét cắt nửa phễu / côn giảm ống rồi Revolve thành vỏ ống dày 2mm!).
- **5. Xử lý Edge-Case UX:**
  - Thiếu `Direction 2` (xoay 2 góc bất đối xứng, ví dụ `+30°` và `-60°`), thiếu `Up to Surface/Vertex`, và **thiếu `Merge Result` trên `Boss Revolve`** (khi xoay tạo vai trục nối liền vào pát có sẵn, hiện luôn tách thành Body riêng nếu không Combine!).
  - Nhãn `Click Sketch Line / 3D Edge Axis: [0 selected]` gây hiểu nhầm nhẹ khi `Auto CLine` đã tự chọn trục hợp lệ (`w2-08`).
- **6. Vòng đời Edit & Undo:** Hỗ trợ đầy đủ Undo/Redo, `Edit Feature`, và kéo góc trực tiếp bằng `Instant3D`.
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Thêm chế độ **`Thin Feature`** cho Sketch hở (cực giá trị để làm côn chuyển ống, chụp đầu trục, vành mặt bích dập), thêm `Merge Result` + `Direction 2`, và hiển thị **cung tròn kéo góc + pill số độ `360.0°` ngay trên vành xoay 3D** (thay vì mũi tên thẳng).

---

#### `W2-C04` — Hole Wizard (Lỗ tiêu chuẩn ISO/DIN + Định vị trên mặt phẳng + Wrench Check)
- **Đánh giá hiện tại:** 🚨 **CRITICAL GAP** *(Vũ khí độc quyền `DIN 3124 Virtual Wrench Clearance` cực đỉnh, nhưng cơ chế đặt vị trí bằng tọa độ thế giới `Center X/Y/Z` đi ngược chuẩn CAD tham số!)*
- **Vị trí code:** [HoleWizardTool.cpp](../../../libs/TubeCAD.App/tools/solid/HoleWizardTool.cpp#L74-L525), [HoleWizardFeature.h](../../../libs/TubeCAD.Model/include/TubeCAD/Model/Features/HoleWizardFeature.h#L16-L151), [SolidToolController.cpp](../../../src/app/SolidToolController.cpp#L375-L420).
- **1. Luồng vào lệnh (Pre-Select ↔ Tool-First):**
  - *Chuẩn SOLIDWORKS:* Bấm `Hole Wizard` → Tab 1 **`Type`** (chọn chuẩn `ISO/DIN`, kiểu lỗ `Counterbore / Countersink / Hole / Straight Tap / Slot`, cỡ ren `M3..M24`, độ hở `Close/Normal/Loose`, điều kiện sâu `Through All / Blind / Up to Next / Up to Surface`, tùy chọn `Near/Far Countersink`, `Head Clearance`) → chuyển sang Tab 2 **`Positions`** → click vào 1 mặt phẳng → **tự mở 2D Sketch chứa các `Sketch Point`** (hoặc bấm `3D Sketch` để đặt trên nhiều mặt nghiêng) → chấm tâm + dùng **`Smart Dimension` & Relations (`Concentric`, `Horizontal`, `Midpoint`)** neo chính xác từ các cạnh pát!
  - *Thực tế `TubeCAD`:* Bấm `Hole` → mở 1 card dài hiện ngay `Center X / Y / Z (mm)` và `Outward Axis: +Z` ([w2-06-hole-wizard-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-06-hole-wizard-live.png)). Click mặt phẳng khối `Extrude5` sẽ gán tọa độ thế giới lẻ (`X = -6.19, Y = -24.48, Z = 20`) — **KHÔNG có 2D Position Sketch, KHÔNG neo được kích thước từ mép pát**!
- **2. Nhịp chuột & Preview:**
  - *Điểm sáng đặc sản TubeCAD (PHẢI GIỮ & PHÁT HUY):* Ngay khi click mặt phẳng, ống trụ xanh lá **`DIN 3124 Virtual Wrench Clearance (Ø26mm)`** dựng tức thời vuông góc mặt (`w2-06`), báo đỏ `COLLISION!` kèm khoảng hở chính xác nếu đầu khẩu/cờ-lê đụng vào ống khung STL hay vách pát khác (`HoleWizardTool.cpp:312-399`)! Ngoài ra có sẵn `Concentric Snap` bán kính 6mm (`line 196`) khi click gần cung tròn/lỗ có sẵn.
  - *Lỗ hổng:* Card bị **cắt cụt `Multi-Point Positions` và ẩn hẳn `Socket Length (mm)`** ở `1366×768` (`w2-06`). Không có preview bản thân lỗ Counterbore/Countersink cắt lõm trực quan rõ ràng trên mặt (chỉ nổi ống wrench nếu `buildPreviewShape` đè trùng khối gốc).
- **3. FSM Phím / Esc / Enter:** `Esc` dọn sạch wrench overlay; `Enter`/`D` commit. Ở chế độ `Multi-Point`, click lại điểm cũ trong bán kính `1.5mm` sẽ xóa điểm đó (`HoleWizardTool.cpp:211-215`) — khá khéo, nhưng không hiện dấu chấm/chốt vị trí hay đánh số từng lỗ.
- **4. Suy luận thông minh:**
  - Chỉ bắt đồng tâm (`Concentric`) với cung tròn có sẵn; **không tự bắt trọng tâm mặt phẳng (`Face Center`), không bắt trung điểm cạnh (`Edge Midpoint`), và không cho đặt kích thước tương đối từ 2 cạnh gần nhất**.
  - **Lỗi hướng mặt nghiêng:** `HoleWizardTool.cpp:521` ép hiển thị `normalAxis` về 1 trong 6 trục chính `+Z/-Z/+X/-X/+Y/-Y` (`cardinalNormalIndex()`), nên khi đặt lỗ trên mặt vát nghiêng 45°, giao diện hiển thị sai trục và nếu người dùng chạm vào combo đó sẽ làm lệch vuông góc lỗ khỏi mặt!
- **5. Xử lý Edge-Case UX:**
  - Thiếu `Clearance Fit` (`Close / Normal / Loose` theo ISO 273 — rất quan trọng cho lỗ bu-lông khung xe!), thiếu `Near-Side / Far-Side Countersink` (vát mép chống bavia), thiếu `Head Clearance` (chìm sâu đầu bu-lông lục giác chìm), thiếu `Counterbored / Countersunk Slot` (lỗ ô-van chỉnh góc), và `customDiameterMm` đã có trong `HoleWizardFeature.h:119` nhưng **chưa lộ lên UI**!
- **6. Vòng đời Edit & Undo:**
  - **🚨 Lỗ hổng tham số nặng (`HoleWizardFeature.h:137-146`):** `HoleWizardFeature` lưu **tọa độ thế giới tĩnh (`m_entryPointWorld`, `m_holeAxisIntoBody`)**, KHÔNG lưu `TopoRef` mặt chủ và KHÔNG có `Sketch*` vị trí! Do đó khi bạn `Edit Feature` tăng chiều dày `Extrude5` từ `20mm` lên `30mm`, **lỗ `HoleWizard` bị chôn kẹt ở `Z = 20mm` bên trong khối hoặc hụt mặt**, hoàn toàn mất liên kết tham số!
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD — Kết hợp Fusion 360 + SOLIDWORKS + TubeCAD DIN 3124):**
  - Đây là cơ hội **vượt hẳn SOLIDWORKS** ở Cụm 2:
    1. **Kiến trúc dữ liệu chuẩn SOLIDWORKS:** Lưu `hostFaceRef (TopoRef)` + **2D Position Sketch con** chứa các `SketchPoint` (để sửa pát là lỗ chạy theo mặt, và có thể bấm `Edit Sketch` bất kỳ lúc nào để ràng buộc `Pattern / Symmetric / Equal / Smart Dim`).
    2. **Trải nghiệm 1-click thần tốc kiểu Autodesk Fusion 360:** Ngay khi click lên 1 mặt phẳng trong `Hole Wizard`, **không ép người dùng tự vẽ Sketch thủ công cho 1 lỗ đơn giản**: tự động hiện **chấm kéo xanh** (snap `Face Center`, `Concentric Arc`, `Midpoint`) + **2 đường gióng kích thước trực tiếp tới 2 cạnh tham chiếu gần nhất** (`Click cạnh 1 → gõ 15 mm`, `Click cạnh 2 → gõ 20 mm`) ngay trong cùng hộp thoại — đồng thời có nút **`Open 2D Position Sketch`** cho mẫu lỗ phức tạp (4–8 lỗ đối xứng)!
    3. **Tổ chức Card 2 Tab gọn (`Type` | `Positions & Wrench`)** để vừa khít `1366×768` không bao giờ cắt cụt, giữ nguyên vũ khí độc quyền **`DIN 3124 Virtual Wrench Clearance`**, và bổ sung `ISO 273 Fit (Close/Normal/Loose)` + `Custom Override Ø`.

---

#### `W2-C05` — Rib / Web Stiffener (Gân tăng cứng)
- **Đánh giá hiện tại:** ⚠️ **PARTIAL** *(có lõi phóng tia tự ôm vách rất hay, nhưng chỉ nhận đoạn thẳng, thiếu Draft, thiếu Pick UI, và có lỗi kích hoạt live cần rà soát)*
- **Vị trí code:** [RibTool.cpp](../../../libs/TubeCAD.App/tools/solid/RibTool.cpp#L14-L205), [RibFeature.h](../../../libs/TubeCAD.Model/include/TubeCAD/Model/Features/RibFeature.h#L12-L61), [RibFeature.cpp](../../../libs/TubeCAD.Model/src/Features/RibFeature.cpp#L110-L354), [SolidPreviewAndFlipArrow.cpp](../../../src/app/SolidPreviewAndFlipArrow.cpp#L240-L247).
- **1. Luồng vào lệnh:**
  - *Chuẩn SOLIDWORKS:* Pre-select 1 Sketch hở (hoặc 1 đoạn thẳng/cung tròn hở giữa 2 vách) → bấm `Rib` → hiện mũi tên chỉ hướng đổ vật liệu + preview gân dày.
  - *Thực tế `TubeCAD`:* `RibTool::findRibSketch()` (`RibTool.cpp:103-118`) tự động dò ngược lấy Sketch mới nhất có đoạn thẳng không phải construction. Thiếu `Tool-First` chọn Plane khi chưa có Sketch.
- **2. Nhịp chuột & Preview:**
  - Card gọn ([w2-09c-rib-empty-test.png](../../../debug_output/wave2-sw-audit-20261203/w2-09c-rib-empty-test.png)) với `Extrusion Direction (Parallel / Normal)`, `Thickness Side (Both / First / Second)`, `Rib Thickness (mm)`, `Flip Material Side`. Có mũi tên chỉ hướng đổ vật liệu + nút `⇄ Flip` (`SolidPreviewAndFlipArrow.cpp:240-247`).
  - **Thiếu:** Không có ô `Pick Sketch` và `Pick Target Body` trên Card (khi có nhiều Sketch hoặc nhiều Body không biết lệnh đang bám vào Sketch/Body nào trừ khi đọc dòng banner nhỏ!).
  - **Lỗi thực chiến quan sát được (`w2-09`, `w2-09b` vs `w2-09c`):** Khi có sẵn khối `Extrude5` + `Sketch3` và vừa bấm `✕` hủy lệnh trước đó, bấm nút `Rib` hai lần liên tiếp đều không mở card (status bar giữ nguyên `Solid command cancelled`), trong khi xóa khối thì bấm `Rib` mở ngay (`w2-09c`). Cần kiểm tra kỹ chuỗi `onActiveToolChanged → syncWrenchPreview → RibFeature::recompute()` khi xây dựng lại.
- **3. FSM Phím / Esc / Enter:** `Esc` hủy, `Enter`/`D` commit khi hợp lệ.
- **4. Suy luận thông minh:**
  - *Điểm sáng:* `RibFeature.cpp:196-248` tự định hướng `inPlaneMat` hướng về tâm khối (`bodyCom`), tự phóng dài 2 đầu mút `A3/B3` bằng `BRepIntCurveSurface_Inter` cho tới khi chạm vách khối 3D (kể cả vách cong của ống!).
  - *Hạn chế lớn:* `RibFeature.cpp:143-148` **CHỈ duyệt `m_sketch->lines()`** — hoàn toàn **bỏ qua `SketchArc`**, nên không tạo được gân cong/mạng lưới gân có cung bo!
- **5. Xử lý Edge-Case UX:** Thiếu **`Draft Angle`** (`Draft Outward` — bắt buộc với gân đúc/in 3D khuôn), thiếu **`Next Reference`** để chuyển nhánh trong Sketch có nhiều nét giao nhau, và `buildPreviewShape()` gọi nguyên `BRepAlgoAPI_Fuse` + `ShapeUpgrade_UnifySameDomain` trên toàn khối mỗi lần đổi số (gây chậm khi khối phức tạp thay vì preview riêng phần gân `webPrism`!).
- **6. Vòng đời Edit & Undo:** Hỗ trợ Undo/Redo (`AddSolidFeatureCommand`) và `Edit Feature`.
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Học **Onshape Rib (`Merge with all` + `Extend profiles to part`)**: (a) Cho phép **chọn nhiều nét gân cùng lúc (cả Line lẫn Arc)** qua `Selection Chips` + hỗ trợ gân nối vào **ống tròn cong**; (b) Preview **tách màu cam/xanh riêng phần gân `webPrism`** nhẹ và tức thì (chỉ `Fuse + UnifySameDomain` khi `commit()`); (c) Bổ sung `Draft Angle` + `Target Body` multi-select.

---

#### `W2-C06` — Swept Boss/Cut & Lofted Boss/Cut
- **Đánh giá hiện tại:** ⚠️ **PARTIAL** *(Sweep & Loft cơ bản dùng ổn, có chọn trực tiếp 3D Sketch, nhưng thiếu `Circular Profile Sweep`, `Guide Curves`, và `Loft Connectors`)*
- **Vị trí code:** [SweepLoftTools.cpp](../../../libs/TubeCAD.App/tools/solid/SweepLoftTools.cpp#L151-L539), [SweepFeature.h](../../../libs/TubeCAD.Model/include/TubeCAD/Model/Features/SweepFeature.h#L15-L62), [SweepFeature.cpp](../../../libs/TubeCAD.Model/src/Features/SweepFeature.cpp#L79-L160), [LoftFeature.h](../../../libs/TubeCAD.Model/include/TubeCAD/Model/Features/LoftFeature.h#L15-L64), [LoftFeature.cpp](../../../libs/TubeCAD.Model/src/Features/LoftFeature.cpp#L127-L160), [SolidDirectPickExtended.cpp](../../../src/app/SolidDirectPickExtended.cpp#L405-L443), [ParametricFeatureEditOps.cpp](../../../src/app/ParametricFeatureEditOps.cpp#L188-L210).
- **1. Luồng vào lệnh:**
  - *Thực tế `TubeCAD`:* Tự động gán thông minh `Profile` (Sketch kín chưa dùng gần nhất) và `Path` (Sketch hở gần nhất) cho Sweep; tự tìm 2 Sketch kín không đồng phẳng gần nhất cho Loft (`SweepLoftTools.cpp:155-190, 335-380`). Hỗ trợ click trực tiếp các Sketch ngay trên viewport 3D có hover highlight (`SolidDirectPickExtended.cpp:272-276, 405-443`)!
- **2. Nhịp chuột & Preview:**
  - *Lỗ hổng UI thực tế ([w2-10-sweep-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-10-sweep-live.png), [w2-11-loft-live.png](../../../debug_output/wave2-sw-audit-20261203/w2-11-loft-live.png)):* Dùng 1 nút `PickSlot` gộp (`0 selected`) đi kèm 2 thanh `SegmentedToggleField` rất rộng (`Profile Sketch`, `Path Sketch` / `Start Section`, `End Section`) — khi chỉ có 1 Sketch (`Sketch4`), **cả 2 nút đều xanh đậm `Sketch4`** gây nhầm tưởng đã chọn đủ, bên dưới lại hiện **2 khung cảnh báo vàng + đỏ trùng ý nhau**. Khi có >4 Sketch, `SegmentedToggleField` sẽ tràn/nén chữ.
- **3. FSM Phím / Esc / Enter:** `Esc` hủy; `Enter`/`D` commit; Loft cho phép click lại Sketch trong 3D để bỏ chọn từng tiết diện (`SweepLoftTools.cpp:438-440`), nhưng trên Card lại không hiện danh sách tiết diện thứ 3, 4... (chỉ hiện `Start Section` và `End Section`!).
- **4. Suy luận thông minh & Tính năng 90% bị thiếu:**
  - **Sweep thiếu `Circular Profile` (1-Click Sweep ống/dây tròn!):** Ở SOLIDWORKS, 70% ca dùng Sweep hàng ngày là chọn `Circular Profile` → click 1 đường `Path` (hoặc 1 chuỗi cạnh 3D) → nhập đường kính `Ø` (và tùy chọn `Thin Feature` chiều dày thành ống) — **KHÔNG cần tạo thêm Plane vuông góc hay vẽ thêm Sketch hình tròn**! Hiện `TubeCAD` bắt buộc phải vẽ đủ 2 Sketch (`NEED_TWO_SKETCHES`, `SweepLoftTools.cpp:262`).
  - **Sweep thiếu `3D Edge Path`**, **`Guide Curves`**, **`Profile Orientation` (`Follow Path` / `Keep Normal Constant`)**, **`Twist Value`**, và **`Merge Result`**.
  - **Loft thiếu `Connectors` (chấm xanh căn đỉnh chống xoắn vặn)** — khi Loft từ hình vuông sang hình tròn hoặc 2 hình lệch góc, không kéo được chấm xanh để gỡ xoắn!
  - **Loft thiếu `Start / End Constraints` (`Normal to Profile`, `Tangent to Face`, `Direction Vector`)**, thiếu **`Guide Curves` / `Centerline`**, thiếu chọn trực tiếp **Planar Face của khối 3D** làm tiết diện đầu/cuối, và thiếu **`Merge Result`**!
- **5. Xử lý Edge-Case UX:** `SweepLoftTools.cpp:101-147` (`finalizeBossOrCut`) có kiểm tra `BRepCheck_Analyzer` & thể tích rất an toàn cho `Sweep Cut` / `Loft Cut`. Tuy nhiên `Sweep Cut` và `Loft Cut` tạo ra **2 feature rời nhau trong cây (`Sweep` + `BooleanCut`, `AddCutCompoundFeatureCommand`, dòng 79)** thay vì 1 feature `SweepCut` / `LoftCut` thống nhất như SOLIDWORKS!
- **6. Vòng đời Edit & Undo:**
  - **Lỗ hổng `Edit Feature` của Loft (`ParametricFeatureEditOps.cpp:198-210`):** Dù `LoftTool` hỗ trợ tạo Loft qua `3+` tiết diện, màn hình **`Edit Feature` chỉ hiển thị `__loftStartIdx` và `__loftEndIdx`** — hễ sửa lại Loft 3 tiết diện là **mất luôn tiết diện giữa**!
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Học **SOLIDWORKS Circular Profile + Onshape Sweep/Loft**:
    1. Thêm toggle **`Sketch Profile | Circular Profile (Ø)`** cho Sweep (kèm tùy chọn `Thin Wall` để quét nhanh ống/dây dẫn/gioăng 1-click theo Sketch hoặc cạnh 3D!).
    2. Thay `SegmentedToggleField` bằng **2 ô `Selection Chips` chuẩn Adjacent Dialog** (`Profile` / `Path` cho Sweep; danh sách có thứ tự kéo-thả `[Sketch1 ↑↓ ×] [Sketch2 ↑↓ ×] [Sketch3 ↑↓ ×]` cho Loft — hỗ trợ cả `Planar Face` làm tiết diện!).
    3. Thêm **Loft `Start/End Tangency` (`None / Normal to Profile`)** + **`Twist Alignment Offset` / Green Connector Dots** + **`Merge Result`** cho cả Sweep & Loft, và sửa `Edit Feature` giữ đủ N tiết diện Loft.

---

## 3. Backlog Nâng cấp Ưu tiên Cụm 2 (Sẽ hợp nhất vào `SPEC_DESKTOP_UI_V2.md`)

### 🔴 P0 — Bắt buộc sửa ngay trước hoặc song song UI v2.1 (Sửa lỗi sai lệch hình học & rào cản 90% hằng ngày)
1. **Đồng bộ & sửa bug `CutExtrudeFeature` (`W2-C02`):** Đưa `selectedProfileIndices`, `fromOffsetMm`, `Symmetric/TwoSides`, tách **`Through All` (1 chiều)** vs **`Through All - Both` (2 chiều)**, và bổ sung **`Flip Side to Cut`** vào `CutExtrudeFeature` để loại bỏ hoàn toàn lỗi `Preview ≠ Commit`.
2. **Nâng cấp `Hole Wizard` sang Kiến trúc Face-Hosted + Fusion/SOLIDWORKS Positioning (`W2-C04`):** Lưu `hostFaceRef (TopoRef)` + **2D Position Sketch** bên trong `HoleWizardFeature` (không còn trôi theo tọa độ thế giới tĩnh `X/Y/Z` khi sửa khối cha); hỗ trợ **chấm đặt trực tiếp trên mặt + 2 kích thước neo từ cạnh gần nhất (kiểu Fusion 360)** + nút `Edit 2D Position Sketch` (kiểu SOLIDWORKS) + `ISO 273 Fit (Close/Normal/Loose)` + chia card 2 Tab `Type | Positions & Wrench` (giữ trọn đặc sản `DIN 3124 Virtual Wrench Clearance`).
3. **Mở khóa B-Rep Solid Face / Edge / Vertex / Cylinder Raycast cho toàn bộ Reference Geometry (`W2-R01`, `W2-R02`, `W2-R03`):**
   - `Reference Plane`: Click mặt phẳng / mặt trụ / cạnh / đỉnh khối 3D hoạt động bình đẳng với STL + thêm chế độ **`Tangent`** + 3 `Reference Chips` độc lập + Progressive Disclosure (không để `0 selected` tự `OK` trên `XY`).
   - `Reference Axis`: Bổ sung đủ 5 mode tự suy luận (`Cylindrical Face`, `2 Planes`, `Linear Edge`, `2 Points`, `Point + Plane`) thay cho form 6 ô XYZ thô.
4. **Sửa 3 lỗi cốt lõi của `Extrude` (`W2-C01`):**
   - Bổ sung **`Thin Feature`** (tự kích hoạt khi chọn Sketch hở + toggle `Solid | Thin`), xóa tay kéo ma `Instant3D` khi `validate()` lỗi.
   - Sửa bug `Flip Direction` bị bỏ qua ở chế độ **`Up to Body`** (`ExtrudeFeature.cpp:207`).
   - Áp dụng **Progressive Disclosure** trên Adjacent Dialog (`SPEC_DESKTOP_UI_V2.md`) để `Extrude` / `Cut` / `Hole` không còn bị cắt cụt checkbox ở `1366×768`, và tự xoay camera sang `Isometric` khi vào `Extrude/Cut` từ Sketch 2D phẳng.

### 🟡 P1 — Nâng cấp chất lượng công nghiệp & công thái học Modern CAD
5. **Sweep `Circular Profile` 1-Click + `Selection Chips` cho Sweep & Loft (`W2-C06`):** Cho phép quét nhanh ống/dây tròn chỉ từ 1 Path (Sketch hoặc B-Rep Edge) + `Ø`, bổ sung `Merge Result`, sửa lỗi `Edit Feature` làm mất tiết diện giữa của Loft 3+ tiết diện, và gộp `Sweep/Loft Cut` thành 1 feature sạch.
6. **Chuyển `Reference Plane / Axis / Point` thành Feature tham số (`W2-R01..R03`):** Lưu tham chiếu cha `TopoRef` để tự cập nhật khi khối gốc đổi kích thước + hỗ trợ `Edit Feature` + `Ctrl + Drag` mặt phẳng trên viewport tạo nhanh `Offset Plane`.
7. **Nâng cấp `Extrude` & `Revolve` (`W2-C01`, `W2-C03`):** Triển khai thật `Draft Angle` (`BRepOffsetAPI_DraftAngle`), `Up to Next / Up to Surface`, `Thin Revolve`, `Direction 2`, và `Merge Result` cho Revolve.
8. **Nâng cấp `Rib` (`W2-C05`):** Hỗ trợ `SketchArc` (gân cong), thêm `Pick Sketch / Target Body` Chips, preview riêng phần gân nhẹ không phải Fuse toàn khối mỗi lần đổi số, thêm `Draft Angle`, và sửa race kích hoạt nút `Rib` sau khi hủy lệnh trước (`w2-09/w2-09b`).

### 🟢 P2 — Tinh chỉnh cao cấp & trực quan hóa
9. **Nâng cấp `Section View 3D` (`W2-R04`):** Tô màu mặt cắt đặc (`Show Section Cap`), thêm mũi tên kéo & vòng xoay X/Y ngay trên mặt cắt 3D, chọn trực tiếp bất kỳ Plane/Face nào trên canvas thay cho `Custom Datum` hardcode, và tùy chọn `Section 2` cắt góc 1/4.
10. **Loft & Sweep Nâng cao (`W2-C06`):** `Loft Connectors` (chấm xanh gỡ xoắn), `Start/End Constraints` (`Normal to Profile`), `Guide Curves`, chọn `Planar Face` làm tiết diện Loft, và `Reference Point` hỗ trợ `Arc Center / Center of Face / Intersection / Along Curve %` (`W2-R03`).
