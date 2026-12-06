# Deep Research Bước 1: Quy luật Pareto 80/20 của SolidWorks sau Datum, Gap Analysis thực tế trên `TubeCAD` & Danh mục Manual cho `inspire`

- **Ngày thực hiện:** 2026-11-25
- **Mục tiêu:** Xác định chính xác nhóm ~20% chức năng & micro-workflow của **SOLIDWORKS** chiếm ~90% thời lượng thiết kế thực tế (chế tạo pát gá/bracket, chi tiết cơ khí & khung ống trên nền scan STL) sau khi đã tạo xong hệ `Reference Geometry (Plane / Line / Point)`; đối chiếu trực tiếp với mã nguồn C++ hiện tại của `TubeCAD`; và chuẩn bị bộ nguồn **Official SOLIDWORKS Manuals / Help** cùng chiến lược `ADOPT / ADAPT / EXCLUDE` cho quy trình `inspire` ở Bước 2–3.
- **Công cụ kiểm chứng `inspire` trên máy hiện tại:** Đã xác minh `%USERPROFILE%\.gemini\antigravity\plugin_data\brand-dev-kit\inspire-venv\Scripts\python.exe` có sẵn `PyMuPDF (MuPDF 1.28.6)` và cả 3 script `render_manual.py`, `build_review.py`, `approval_tool.py` đều hoạt động (`exit 0`).

---

## 1. Tại sao người dùng SolidWorks thao tác cực nhanh sau khi có `Datum Plane`? (Phân tích Pareto 80/20)

Khảo sát chương trình chuẩn **CSWA / CSWP / CSWPA-Weldments** của Dassault Systèmes và quy trình thực chiến của kỹ sư thiết kế đồ gá/khung sườn cho thấy: trong hơn 300+ lệnh của SolidWorks, tốc độ và sự mượt mà khi dựng hình thực chất nằm ở **4 vòng lặp cốt lõi (16 Micro-Workflows)**:

1. **Vòng lặp Điều hướng & Gọi lệnh tại chỗ (*Zero Mouse-Travel UX*):** Không rời mắt khỏi chi tiết 3D — dùng `Spacebar` (Cubebox 26 hướng nhìn), `Normal To` (bấm lần 2 lật `180°` nhìn xuyên mặt sau khi vướng scan STL), phím **`S`** (*Shortcut Bar* bật ngay mũi chuột), phím **`D`** (kéo nút `OK/Cancel` về cạnh con trỏ), và `Select Other` (chọn xuyên lớp bị che).
2. **Vòng lặp 2D Sketch "Vẽ đâu khóa đó" (*Auto-Relation + Dynamic Numeric Input*):** Tự bắt ràng buộc hình học (`Horiz`, `Vert`, `Midpoint`, `Perpendicular`, `Tangent`, `Concentric`) ngay lúc rê chuột kèm gõ số kích thước trực tiếp trên màn hình khi đang vẽ (`On-Screen Numeric Input`), cộng với `Center Rectangle`, `Centerline` và `Power Trim`.
3. **Vòng lặp Dựng khối 3D Tương tác Trực tiếp (*Direct Viewport Picking + Live Shaded Preview*):** Mọi lệnh `Fillet`, `Chamfer`, `Hole Wizard`, `Shell`, `Offset Face`, `Mirror`, `Extrude Up-to-Surface/Body` đều **click chọn trực tiếp cạnh (`Edge`), mặt (`Face`), miền kín (`Selected Contours`) hoặc `Plane` trên không gian 3D** kèm khối Preview mờ trước khi bấm `OK` (thay vì chọn qua combobox chỉ số hay áp dụng mù cho toàn bộ khối).
4. **Vòng lặp Sửa đổi Lịch sử Tham số (*Edit Feature / Edit Sketch / Rollback Loop*):** 80% thời gian thiết kế cơ khí là tinh chỉnh kích thước sau khi dựng nháp — nháy đúp hoặc chuột phải vào bất kỳ `Feature` hay `Sketch` nào trên cây / thanh Timeline để mở lại hộp thoại sửa thông số, tự động cập nhật toàn bộ các bước phía sau (`recompute()`).

---

## 2. Bảng Đối Chiếu Thực Tế (Code-Grounded Gap Analysis: SolidWorks Thực Chiến ↔ `TubeCAD` Hiện Tại)

> [!IMPORTANT]
> Bảng dưới đây được kiểm tra trực tiếp trên mã nguồn C++ hiện hành của `TubeCAD` (`496` files, `65/65` CTest), phân tách trung thực phần đã chạy tốt với những chỗ mới có kernel Tầng 2 nhưng UI Tầng 3–4 còn hạn chế.

### Nhóm A — Điều hướng 3D, Chọn đối tượng & Tốc độ Chuột (`View & In-Context UX`)

| ID | Chức năng / Workflow chuẩn SolidWorks | Hiện trạng thực tế trong `TubeCAD` (Code Audit) | Mức ưu tiên & Hướng xử lý `inspire` |
|---|---|---|---|
| **SW-VIEW-01** | **View Selector Cubebox (`Spacebar`) & 3D ViewCube:** Khối hộp 3D ghi nhãn `FRONT / TOP / RIGHT / BACK / LEFT / BOTTOM`, vát cạnh `45°` và 8 góc `ISO`, kèm bảng chọn nhanh khi nhấn `Spacebar`. | Mới có gizmo 3 trục tròn `X-Y-Z` mặc định của VTK ở góc dưới-phải (`VTKViewerWidget.cpp:118-131`); chưa có khối Cubebox trực quan và chưa có phím `Spacebar`. | **TIER 1 (`ADOPT`)** — Dựng Cubebox trực quan + popup `Spacebar` chuẩn SolidWorks. |
| **SW-VIEW-02** | **`Normal To` (`Ctrl+8`) Flip `180°` & Khóa trục ngang địa phương:** Nút `Normal To` cố định cạnh Cubebox/HUD; bấm lần 1 nhìn trực diện `+N`, **bấm lần 2 liên tiếp lật `180°` nhìn từ `-N`**; giữ trục ngang theo `XAxis` của Plane. | Đã có `Ctrl+8` và nút trên thanh nổi Plane (`SketchSessionController.cpp:184`), nhưng bấm lần 2 chưa lật `180°`, chưa có nút cố định trên HUD/Cubebox, và `ViewUp` mới lấy theo trục `Y/Z` thế giới (`VTKViewerWidget.cpp:641`). | **TIER 1 (`ADOPT`)** — Rất cần khi hướng `+N` bị lưới xe máy STL che khuất. |
| **SW-SEL-03** | **Phím `S` (*Shortcut Bar* tại chuột) & Phím `D` (*Confirmation Corner tại chuột*):** Nhấn `S` bật bảng công cụ ngữ cảnh (Sketch / 3D Part / Datum / Tube) ngay tại con trỏ; nhấn `D` đưa cụm `[OK] [Cancel]` lại ngay cạnh chuột. | Chưa có phím `S` và `D`; người dùng phải di chuột xa lên Ribbon phía trên hoặc sang góc phải màn hình để bấm `OK`. | **TIER 1 (`ADOPT`)** — Đặc sản tăng tốc nổi tiếng nhất của SolidWorks. |
| **SW-SEL-04** | **`Select Other` (Chọn xuyên lớp bị che):** Chuột phải tại vị trí chồng lấp (STL đè lên Plane hoặc khối 3D che mặt sau) → hiện danh sách các thực thể nằm dọc tia nhìn kèm highlight thử khi rê qua. | Đã có sẵn hàm lõi `SelectionArbitrator::selectOtherCandidates()` trong `TubeCAD.SelectionCore`, nhưng chưa nối ra menu chuột phải / popup trên Viewport. | **TIER 2 (`ADAPT`)** — Tận dụng ngay lõi `SelectionCore` đã viết. |

### Nhóm B — 2D Sketcher Thực Chiến (`Fast Design-Intent Sketching`)

| ID | Chức năng / Workflow chuẩn SolidWorks | Hiện trạng thực tế trong `TubeCAD` (Code Audit) | Mức ưu tiên & Hướng xử lý `inspire` |
|---|---|---|---|
| **SW-SK-01** | **Auto-Inference Sketch Relations & Quick Snaps:** Khi đang rê vẽ `Line/Circle/Arc/Rect`, tự bắt và hiện icon vàng/xanh (`H`, `V`, `Midpoint`, `⊥`, `//`, `Tangent`, `Concentric`), click chuột là tự động thêm Constraint vào bộ giải. | `SketchInteractorStyle.cpp:102-116` mới chỉ bắt điểm đầu-cuối (`tryPointSnap`) và giữ `Shift` ép ngang/dọc tạm thời; chưa hiện đường gióng suy luận và chưa tự gắn Constraint SolveSpace lúc click. | **TIER 1 (`ADOPT`)** — Thay đổi hoàn toàn cảm giác vẽ Sketch 2D. |
| **SW-SK-02** | **On-Screen Numeric Input khi đang vẽ:** Hiện ô nhập số đi theo con trỏ chuột ngay lúc kéo `Line` (`L`), `Circle` (`Ø`), `Rect` (`W × H`, `Tab` đổi ô); gõ số + `Enter` tạo ngay hình kèm Driving Dimension. | Chưa có; hiện phải vẽ đại bằng mắt rồi chuyển sang công cụ `Dim` click lại mới gõ số được. | **TIER 1 (`ADOPT` + tinh thần Shapr3D/SW)** — Giảm 50% số cú click khi vẽ pát. |
| **SW-SK-03** | **`Center Rectangle`, `Centerline` trực tiếp & `Power Trim`:** Vẽ chữ nhật từ tâm đối xứng; công cụ `Centerline` vẽ nét đứt trực tiếp; giữ chuột trái quét cắt nhanh (`Power Trim`) kèm đường vệt kéo. | Lõi Tầng 2 đã có `addCenterRectangle`, nhưng UI chuột mới mở `Corner Rectangle`; `Trim` mới click từng đoạn lẻ; tạo nét đứt phải vẽ `Line` rồi bấm `Constr [X]`. | **TIER 1 (`ADOPT`)** — Bổ sung ngay vào nhóm `Draw` & `Modify`. |
| **SW-SK-04** | **`Convert Entities` (chọn đích danh cạnh/mặt 3D) & `Intersection Curve`:** Click chọn cạnh/vòng lỗ hoặc mặt 3D cụ thể để chép sang Sketch; cắt lấy giao tuyến thực giữa mặt Sketch và thân ống / khối 3D. | Đã có `Project 3D` (chiếu toàn cục) và `Slice STL`, chưa cho pick từng cạnh/mặt B-Rep lẻ hoặc cắt giao tuyến với ống 3D (`Tube` / `Solid`). | **TIER 2 (`ADAPT`)** — Cực mạnh khi làm tai gá ôm sát cây ống khung sườn. |

### Nhóm C — 3D Solid Features & Tương tác Trực tiếp trên Khối (`PropertyManager & Direct 3D Picking`)

| ID | Chức năng / Workflow chuẩn SolidWorks | Hiện trạng thực tế trong `TubeCAD` (Code Audit) | Mức ưu tiên & Hướng xử lý `inspire` |
|---|---|---|---|
| **SW-3D-01** | **`Extrude / Cut` hoàn chỉnh:** Chọn từng miền kín `Selected Contours` từ Master Sketch; checkbox **`Merge Result`** (gộp khối hay tách `New Body`); điều kiện `From Offset` & **`Up to Surface / Body`** (đùn chạm mặt ống/pát khác); mũi tên kéo 3D *Instant3D*. | Đã có `Blind`, `Symmetric`, `TwoSides`, `Through All`, `Up to STL + Weld Gap` & Live Preview, nhưng chưa cho click chọn `Selected Contours` riêng lẻ, chưa có `Merge Result` toggle, chưa có `Up to Surface/Body` và chưa có mũi tên kéo 3D. | **TIER 1 (`ADAPT`)** — Kết hợp chuẩn SolidWorks với đặc sản `Up to STL` của `TubeCAD`. |
| **SW-3D-02** | **Interactive 3D Edge Picking cho `Fillet` & `Chamfer` + `Tangent Propagation` + Full Preview:** Click chọn trực tiếp từng cạnh `Edge` trên khối 3D (hoặc lan tiếp tuyến), hiện khối preview bo/vát trước khi nhấn `OK`. | `FilletChamferTool.cpp:70` hiện mới có `All Solid Edges = true` (bo đồng loạt mọi cạnh, **chưa click chọn từng cạnh 3D trên viewport** và chưa có Live 3D Preview). | **TIER 1 (`ADOPT`)** — Bắt buộc có trong chế tạo pát (chỉ bo góc ngoài, giữ cạnh chân hàn sắc). |
| **SW-3D-03** | **Interactive 3D Face Picking cho `Hole Wizard` (nhiều tâm lỗ), `Shell` & `Offset Face`:** Click thẳng lên mặt phẳng 3D bất kỳ để đặt 1 hoặc nhiều lỗ (tự nhận pháp tuyến mặt, bắt đồng tâm cung tròn), hoặc click mặt cần bóc mở của `Shell` / mặt kéo `Offset Face` kèm Live Preview. | `HoleWizardTool` mới đặt 1 lỗ/lần; `ShellTool` & `OffsetFaceTool` (`SolidModifyTools.h:51,88`) còn phụ thuộc `faceIndex` số nguyên, chưa có highlight mặt chọn + Live B-Rep Preview đồng bộ. | **TIER 1 (`ADOPT` + giữ đặc sản `Virtual Wrench Clearance`)**. |
| **SW-3D-04** | **`Mirror` & `Pattern 3D` theo `Plane / Face / Axis` bất kỳ:** Click chọn trực tiếp `Symmetry Plane`, `3-Point Plane`, mặt phẳng khối 3D làm mặt gương đối xứng, hoặc `Datum Axis` / cạnh thẳng làm trục mảng, có Live Preview. | `Pattern3DTool.h:48` hiện mới khóa cứng 3 mặt gốc `0=YZ, 1=XZ, 2=XY`; chưa nhận các `Reference Plane` nghiêng / `Symmetry Plane` hay `Datum Axis` do user tạo. | **TIER 1 (`ADOPT`)** — Cực kỳ cần để Mirror pát trái ↔ phải qua mặt đối xứng xe máy! |
| **SW-3D-05** | **`Revolve` quanh `Centerline` bất kỳ hoặc `Datum Axis` 3D + Live Preview:** Chọn đường `Centerline` trong Sketch hoặc trục `Fit Cylinder` ngoài 3D để tiện bạc lót / ống ren (`weld bung`). | `RevolveTool.h:43` mới xoay quanh trục gốc `Sketch X` hoặc `Sketch Y` cố định. | **TIER 2 (`ADOPT`)** — Cần khi tiện chi tiết tròn đồng trục với cổ phốt / trục bánh xe STL. |

### Nhóm D — Vòng lặp Chỉnh sửa Lịch sử Tham số & Hàn Kết Cấu (`Parametric Edit Loop & Weldments`)

| ID | Chức năng / Workflow chuẩn SolidWorks | Hiện trạng thực tế trong `TubeCAD` (Code Audit) | Mức ưu tiên & Hướng xử lý `inspire` |
|---|---|---|---|
| **SW-HIST-01** | **`Edit Feature` / `Edit Sketch` / `Edit Sketch Plane` / `Suppress` / `Delete`:** Nháy đúp hoặc chuột phải vào bất kỳ bước nào trong `Scene Browser`, `Feature Tree` hoặc thanh `Timeline` dưới đáy → mở lại `FloatingCommandCard` với thông số cũ + Live Preview để sửa và tự động `recompute()` toàn bộ mô hình. | Mới nối nháy đúp sửa `Sketch`; các tín hiệu `editFeatureRequested`, `featureDoubleClicked`, `suppressFeature`, `deleteFeatureRequested` và `ParametricTimelineBar::nodeActivated` **chưa được nối** (`MainWindowWorkbenchWiring.cpp:109, 450-455`). | **TIER 1 (`ADOPT`)** — Mảnh ghép quan trọng nhất biến các lệnh rời thành Parametric CAD thực thụ. |
| **SW-HIST-02** | **Thanh `Rollback Bar` & Chẩn đoán lỗi Parent-Child (`What's Wrong`):** Kéo lùi lịch sử về bước trước để chèn thêm feature sớm hơn mà không phải xóa làm lại, báo rõ tham chiếu đứt khi xóa mặt cha. | `ParametricTimelineBar` hiện là danh sách nút tĩnh, chưa có thanh kéo Rollback. | **TIER 2 (`ADOPT`)**. |
| **SW-WELD-01** | **Weldments `End Cap` (Nắp bịt đầu ống) & Bảng `Cut List` trực quan:** Đóng nắp đầu ống hở (dày tấm + khoảng thụt hàn) và xem bảng thống kê phôi cắt ngay trên màn hình. | Tab `4. Tube Frame` đã rất mạnh (`BentTube`, `CutWeld`, `2-Click ID/OD Notch`, `Auto-Notch`, `Corner Gusset`, `Tab & Slot`, `Jig`, `DFM`); chỉ còn thiếu `End Cap` và bảng `Cut List` UI. | **TIER 3 (`DEFER` sang sau Tier 1–2 / tích hợp cùng Phase 5)**. |

---

## 3. Các Tính năng SolidWorks Chủ động LOẠI BỎ (`EXCLUDE`) để giữ `TubeCAD` Tinh gọn

Khi áp dụng `inspire`, các mục dưới đây xuất hiện trên trang Manual/PropertyManager của SolidWorks sẽ được gắn nhãn tường minh **`EXCLUDE` (`Intentional Difference`)**:
- **Ép nhựa & Đúc khuôn:** `Draft / Draft Outward`, `Rib` khuôn nhựa, `Dome`, `Freeform`, `Indent`, `Flex`, `Wrap`, `Mold Tools`.
- **Quản lý cấu hình doanh nghiệp nặng nề:** `Design Tables (Excel)`, `Equations / Configurations` đa biến thể phức tạp, `2D Drawing Sheets (.slddrw)` truyền thống (vì `TubeCAD` xuất thẳng `1:1 Flat DXF`, `STEP`, `LRA/YBC` và `3D Welding Jig STL` cho xưởng CNC/Laser!).
- **Assembly Mates đa bậc tự do phức tạp:** `Gear/Cam/Rack-Pinion/Path Mates` (giữ mô hình **Multi-Body In-Context Design** nhẹ và ổn định như *SolidWorks Weldments*).

---

## 4. Bộ Tài liệu Tham chiếu Chính thức SolidWorks (`Sources`) cho Bước 2 (`inspire`)

Để đảm bảo truy vết chuẩn xác theo hợp đồng của `inspire` (`sources` có URL, phiên bản, hình ảnh gốc và SHA-256), chúng ta sử dụng kết hợp **2 nguồn chính hãng của Dassault Systèmes**:

1. **`R01` — SOLIDWORKS Official Online Help (`help.solidworks.com`, bản 2025/2026 English):**
   - Chứa đặc tả chi tiết nhất cho từng *PropertyManager* và quy tắc chuột/phím:
     - Điều hướng & Chọn: `View Selector` (`c_view_selector.htm`), `Normal To` (`t_orienting_views.htm`), `Shortcut Bars` (`c_shortcut_bars.htm`), `Selection Breadcrumbs` (`c_selection_breadcrumbs.htm`), `Select Other` (`t_select_other.htm`).
     - 2D Sketch: `Sketch Relations` (`c_sketch_relations_overview.htm`), `Numeric Input on Entity Creation`, `Power Trim` (`t_trimming_sketch_entities.htm`), `Convert Entities` & `Intersection Curve`.
     - 3D Features & History: `Extrude PropertyManager` (`r_extrude_propertymanager.htm`), `Fillet PropertyManager` (`r_fillet_pm.htm`), `Hole Wizard` (`c_Hole_Wizard_Overview.htm`), `Mirror PropertyManager` (`r_mirror_pm.htm`), `Editing Feature Definitions` (`t_editing_feature_definitions.htm`), `Changing Sketch Plane` (`t_changing_sketch_plane.htm`), `Rollback State` (`c_rollback_state.htm`).
2. **`R02` — Giáo trình PDF Chính hãng (`Introducing SOLIDWORKS` — Dassault Systèmes Official PDF / Local Training PDFs):**
   - Lưu ý kỹ thuật: máy chủ `files.solidworks.com/pdf/introsw.pdf` chặn request CLI không trình duyệt (timeout khi gọi `HEAD` bằng PowerShell), nên ở Bước 2 ta sẽ tải qua trình duyệt thật (`browser` subagent) hoặc nhận thêm bất kỳ file PDF *SOLIDWORKS Essentials / Training* nào bạn có sẵn trên máy để trích xuất trang bằng `render_manual.py` (`PyMuPDF 1.28.6`).

---

## 5. Đề xuất Chia Gói `inspire` (4 Cụm Màn hình / Dossier nhỏ gọn cho Bước 2 & 3)

Thay vì nhồi toàn bộ vào 1 hồ sơ khổng lồ, đề xuất chia **10 hạng mục TIER 1** thành **4 Cụm `inspire` Dossier tuần tự** (mỗi cụm bạn duyệt trên `REVIEW.html` xong có thể đóng băng baseline rất rõ ràng):

1. **Gói `INS-SW-01` — ViewCube, `Spacebar` Orientation, `Normal To` Flip 180° & Phím `S` / `D` In-Context Bar** (`SW-VIEW-01`, `SW-VIEW-02`, `SW-SEL-03`).
2. **Gói `INS-SW-02` — SolidWorks Fast Sketcher (`Auto-Relations`, `On-Screen Numeric Input`, `Center Rect / Centerline / Power Trim`)** (`SW-SK-01`, `SW-SK-02`, `SW-SK-03`).
3. **Gói `INS-SW-03` — Direct 3D Picking & Live Preview cho `Fillet/Chamfer` (chọn cạnh), `Extrude` (`Contours / Merge / Up-to-Body`), `Hole Wizard` & `Mirror` (theo mặt bất kỳ)** (`SW-3D-01`..`SW-3D-04`).
4. **Gói `INS-SW-04` — Vòng lặp Chỉnh sửa Lịch sử Tham số (`Edit Feature` / `Edit Sketch` / `Edit Sketch Plane` / `Suppress` trên Tree & Timeline)** (`SW-HIST-01`).
