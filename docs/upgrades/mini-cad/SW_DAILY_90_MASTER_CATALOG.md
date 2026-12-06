# Danh mục Master: 90% Lệnh & Phản xạ Hàng ngày của SOLIDWORKS cho `TubeCAD Desktop Pro`

- **Ngày lập:** 2026-12-03
- **Phạm vi đã chốt cùng người dùng:**
  - **BAO GỒM (`IN-SCOPE`):** `Global Reflexes` (phản xạ thao tác chung) · `2D Sketch` · `Reference Geometry (Datum)` · `3D Solid Part & Multi-Body` · `Weldments / Tube Frame & Scan-to-CAD` · `Evaluate`.
  - **LOẠI TRỪ CHỦ ĐỘNG (`EXCLUDED`):** `Sheet Metal` (chấn tôn, K-Factor, Edge/Miter Flange) · `3D Sketch` tự do phức tạp & `Surface Modeling` (Boundary/Lofted/Trim Surface) · `Assembly Mates (.sldasm)` · `Mold Tools` · `2D Drawings (.slddrw)`.
- **Mục tiêu:** Xây dựng "Bộ chuẩn Hành vi 7 Điểm (`7-Point Behavioral Template`)" cho từng mục từ **Manual chính hãng SOLIDWORKS 2025**, đối chiếu **Mã nguồn C++ + Computer Use sống trên `TubeCAD.exe`**, và tổng hợp **Điểm cải tiến vượt SOLIDWORKS từ Onshape / Shapr3D / Fusion / NX** trước khi đồng bộ vào đặc tả [SPEC_DESKTOP_UI_V2.md](specs/SPEC_DESKTOP_UI_V2.md) và triển khai code.

---

## Tổng quan 4 Cụm Kiểm toán (`47` Hạng mục Pareto 90% Hằng ngày)

| Cụm (`Wave`) | Trọng tâm nghiệp vụ | Số hạng mục | Trạng thái kiểm toán | Tài liệu chi tiết |
|---|---|---:|---|---|
| **Cụm 1 (`Wave 1`)** | **Global Reflexes & 2D Sketcher Core** | **20** (`5` Global + `15` Sketch) | **COMPLETED (Code + Computer Use)** | [SW_WAVE1_GLOBAL_AND_SKETCH_AUDIT.md](SW_WAVE1_GLOBAL_AND_SKETCH_AUDIT.md) |
| **Cụm 2 (`Wave 2`)** | **Reference Geometry & Core 3D Create/Cut/Hole** | **10** (`4` Datum + `6` Solid Create) | **COMPLETED (Code + Computer Use)** | [SW_WAVE2_DATUM_AND_3D_CREATE_AUDIT.md](SW_WAVE2_DATUM_AND_3D_CREATE_AUDIT.md) |
| **Cụm 3 (`Wave 3`)** | **3D Modify, Multi-Body & Evaluate** | **11** (`8` Modify + `3` Evaluate) | **COMPLETED (Code + Computer Use)** | [SW_WAVE3_3D_MODIFY_AND_EVAL_AUDIT.md](SW_WAVE3_3D_MODIFY_AND_EVAL_AUDIT.md) |
| **Cụm 4 (`Wave 4`)** | **Weldments / Tube Frame & Scan-to-CAD** | **6** (`5` Tube + `1` Scan Fit) | **COMPLETED (Code + Computer Use)** | [SW_WAVE4_TUBE_AND_SCAN_AUDIT.md](SW_WAVE4_TUBE_AND_SCAN_AUDIT.md) |

> **Tổng kết Toàn bộ `47/47` Hạng mục (`4/4` Cụm Kiểm toán hoàn tất 100%):**
> - ❌ **`MISSING` (`5` mục):** `W1-G01` (Window/Crossing Box), `W1-G02` (`Ctrl+Click` Context Toolbar), `W1-G03` (`Tool-First` Auto-Sketch), `W1-G05` (`Gap Magnifier`), `W3-M08` (`Combine Bodies` UI).
> - 🚨 **`CRITICAL GAP` (`10` mục):** `W1-S07` (`Smart Dimension`), `W1-S08` (`Manual Relations`), `W1-S10` (`Offset 2D`), `W2-R02` (`Reference Axis`), `W2-C02` (`Extruded Cut`), `W2-C04` (`Hole Wizard`), `W3-M05` (`Pattern 3D`), `W3-E01` (`Measure 3D`), `W4-T02` (`Cut-Weld Member`), `W4-T05` (`Cut-List BOM & Shop Export`).
> - ⚠️ **`PARTIAL` (`23` mục):** Có lõi toán/hình học tốt nhưng thiếu UX chuẩn SOLIDWORKS × Onshape/Shapr3D (Preview, Selection Chips, B-Rep Raycast, Progressive Disclosure ở `1366×768`, Edit Lifecycle).
> - ✅ **`GOOD` (`9` mục):** Đạt hoặc vượt chuẩn SOLIDWORKS (`Slot/Poly`, `Power Trim`, `Convert/FitSTL`, `Section 3D`, `Revolve`, `Fillet 3D`, `Mass Props`, `Parametric History`, `2-Click / Auto-Notch 4-Axis ID`), chỉ cần đánh bóng nhẹ khi lên khung UI v2.1.

---

## Bảng Danh mục Master (`47` Hạng mục — Trạng thái Sơ bộ & Ánh xạ UI v2.1)

### Cụm 1 — Global Reflexes (`W1-G01..G05`) & 2D Sketch Core (`W1-S01..S15`)
*(Đã kiểm toán chi tiết cả C++ lẫn Computer Use tại [SW_WAVE1_GLOBAL_AND_SKETCH_AUDIT.md](SW_WAVE1_GLOBAL_AND_SKETCH_AUDIT.md))*

| ID | Hạng mục / Lệnh SOLIDWORKS 90% | Vị trí trên UI v2.1 | Mức độ đạt chuẩn hiện tại | Điểm nâng cấp Modern CAD mục tiêu |
|---|---|---|---|---|
| `W1-G01` | **Window vs Crossing Box Selection** (`Trái→Phải` xanh liền / `Phải→Trái` xanh lá đứt) | Canvas 2D & 3D | ❌ **MISSING** | Kết hợp `Shift`/`Ctrl` đảo chọn + lọc `All/Face/Edge/Body` trên Status Bar |
| `W1-G02` | **`Ctrl + Click` In-Context Relation & Action Toolbar** sát mũi chuột | On-Canvas Popup | ❌ **MISSING** | Học **Onshape + Shapr3D**: chọn không cần giữ `Ctrl` hoặc `Ctrl+Click` hiện ngay `[— \| ⊥ // = ◎ ⇄]` sát chuột |
| `W1-G03` | **Luồng `Tool-First` ↔ `Pre-Select` song song** (bấm `Extrude` khi chưa có Sketch → chọn Plane → tự vào Sketch → tự Extrude) | `Features` → `Sketch` | ❌ **MISSING** | Dẫn dắt mượt không báo lỗi đỏ cụt `[NO_SKETCH]` |
| `W1-G04` | **Phân tầng phím `Esc` (2 cấp), `Enter` = Repeat Last Command & `S/D/Space`** | Global Shortcuts | ⚠️ **PARTIAL** | Đã có `S/D/Space/8-Way`; thiếu `Enter` lặp lệnh cuối & `Double-Click` End Chain |
| `W1-G05` | **Kiểm lỗi Sketch hở (`Open Contour / Gap Magnifier`)** | `Sketch` → `3D` | ❌ **MISSING** | Khoanh đỏ trực tiếp đầu mút hở khe nhỏ ngay trên canvas kèm 1-click nối kín |
| `W1-S01` | **`Line` (`Click-Click Chain` + `Click-Drag` + `A` / Hover `Tangent Arc` + `Auto-Close`)** | `Sketch` › Grid `Line ▾` | ⚠️ **PARTIAL** | Đã có chuỗi + Auto-Rel + Numeric; thiếu `A` Tangent Arc, Click-Drag, Auto-Close & Undo từng nét |
| `W1-S02` | **`Centerline` & `Midpoint Line`** | `Sketch` › Grid `Line ▾` | ⚠️ **PARTIAL** | Đã có `CLine`; thiếu `Midpoint Line` (kéo đối xứng 2 phía từ tâm) |
| `W1-S03` | **`Rectangle` (`Corner` / `Center` / `3-Point Skewed`)** | `Sketch` › Grid `Rect ▾` | ⚠️ **PARTIAL** | `Center` & `3-Pt` tốt; **`Corner Rect` bị lỗi chỉ preview 1 nét chéo & thiếu ràng buộc `H/V`** |
| `W1-S04` | **`Circle` (Center-Radius + Direct `Ø` Input & Perimeter Circle)** | `Sketch` › Grid `Circle` | ⚠️ **PARTIAL** | Đã có `Ø` động; thiếu kéo trực tiếp chu vi resize + Undo riêng từng hình |
| `W1-S05` | **`Arc` (`3-Point Arc` + `Tangent Arc` + `Centerpoint Arc`)** | `Sketch` › Grid `Arc ▾` | ⚠️ **PARTIAL** | Mới có `Centerpoint Arc` (không snap điểm); **thiếu `3-Point Arc` & `Tangent Arc`** |
| `W1-S06` | **`Straight Slot` & `Polygon` (`Inscribed Flats` / `Circumscribed`)** | `Sketch` › Grid `Slot`/`Poly` | ✅ **GOOD** (cần numeric inline) | Đã có 3-click `Slot` & 2-click `Polygon` (`SketchSlotPolyCanvasDriver`); thêm gõ số trực tiếp |
| `W1-S07` | **`Smart Dimension` (Đa ngữ cảnh: Aligned/H/V, 2-Line Dist/Angle, Centerline `2×`, `Shift` Min/Max, Math Expr)** | `Sketch` › Hero #2 bìa trái | 🚨 **CRITICAL GAP** | **Lỗi nặng:** click Line 1 bật ngay `QInputDialog` chặn chết chọn Line 2 (góc/khoảng cách); thay bằng on-canvas Modify + hỗ trợ `120/2` |
| `W1-S08` | **Manual Sketch Relations & Display/Delete Relations (`Horizontal`, `Vertical`, `Coincident`, `Midpoint`, `Parallel`, `Perp`, `Tangent`, `Equal`, `Concentric`, `Symmetric`, `Fix`)** | Context Popup + Hover Badge | 🚨 **CRITICAL GAP** | Lõi SolveSpace đã có, nhưng UI `SKETCH 2D` **không có nơi nào thêm ràng buộc thủ công** & chưa click badge xanh để xóa 1 ràng buộc lẻ |
| `W1-S09` | **`Power Trim` & `Extend Entities` (`Trim to Closest` + `Shift Extend`)** | `Sketch` › `Trim Entities` | ✅ **GOOD** | Đã có quét kéo cắt + giữ construction + `Shift` Extend; học **Shapr3D** cho click nhanh không cần mở Card rườm rà |
| `W1-S10` | **`Offset Entities` (Click chuỗi hở/kín + `Bi-directional` + `Cap Ends Arc/Line` + Drag Handle)** | `Sketch` › `Offset Entities` | 🚨 **CRITICAL GAP** | Hiện bắt nhập số nguyên `Profile #`, **chặn chuỗi hở (chữ L)**, không preview; nâng cấp kéo mũi tên kiểu **Onshape/Fusion** |
| `W1-S11` | **`Sketch Fillet` & `Sketch Chamfer` (Click trực tiếp đỉnh/2 cạnh + Live Preview + `Virtual Sharps`)** | `Sketch` › Grid `Fillet ▾` | ⚠️ **PARTIAL** | Lõi Virtual Sharp đã tốt; thiếu click chọn trực tiếp nhiều đỉnh trên canvas kèm preview vàng tức thời |
| `W1-S12` | **`Mirror Entities` (Pick `Entities` + Pick `Mirror About` trực tiếp + Live Preview)** | `Sketch` › Stack `Mirror` | ⚠️ **PARTIAL** | Hiện bắt nhập `Mirror Line ID` số nguyên, không preview; nâng cấp 2 ô `Selection Chips` click trực tiếp |
| `W1-S13` | **`Linear` & `Circular Sketch Pattern` (Click tâm + Click chấm `Instances to Skip` trên canvas)** | `Sketch` › Stack `Pattern` | ⚠️ **PARTIAL** | Hiện bắt nhập `Center X/Y` và số `Skip #`; nâng cấp preview mờ + click ẩn trực tiếp từng bản sao |
| `W1-S14` | **`Convert Entities`, `Intersection Curve` & `Smart Fit STL Slice`** | `Sketch` › `Convert ▾` / `Fit STL` | ✅ **GOOD** | Đã chọn lẻ cạnh 3D + cắt ống/khối + Fit STL; bổ sung `Selection Intent` cho chọn vòng mặt |
| `W1-S15` | **`Sketch Point`, `Split Entities`, `Toggle Construction [X]` & Drag Line/Circle** | `Sketch` › Grid / Stack | ⚠️ **PARTIAL** | Đã có `Constr [X]` & kéo Point; **thiếu `Sketch Point` (cho Hole Wizard), `Split Entities` & kéo trực tiếp đoạn thẳng/đường tròn** |

---

### Cụm 2 — Reference Geometry (`W2-R01..R04`) & Core 3D Create/Cut/Hole (`W2-C01..C06`)
*(Đã kiểm toán chi tiết cả C++ lẫn Computer Use tại [SW_WAVE2_DATUM_AND_3D_CREATE_AUDIT.md](SW_WAVE2_DATUM_AND_3D_CREATE_AUDIT.md))*

| ID | Hạng mục / Lệnh SOLIDWORKS 90% | Vị trí trên UI v2.1 | Mức độ đạt chuẩn hiện tại | Phát hiện thực tế & Điểm nâng cấp Modern CAD mục tiêu |
|---|---|---|---|---|
| `W2-R01` | **Reference Plane** (Auto-solver 1/2/3 tham chiếu: Offset, 3-Pt, Midplane, Angle, Tangent, Normal to Curve) | `Features` › `Reference Geometry ▾` | ⚠️ **PARTIAL** | Đã có Auto-Solver 7 kiểu Datum/STL, **nhưng mù B-Rep Solid Face/Edge/Cylinder** (click mặt khối xuyên qua ăn Plane nền, `w2-03`), thiếu `Tangent`, không tham số hóa; nâng cấp 3 `Ref Chips` + raycast B-Rep + `Ctrl+Drag` |
| `W2-R02` | **Reference Axis** (2 Planes, Cylinder/Tube axis, 2 Points, Edge, Point+Plane) | `Features` › `Reference Geometry ▾` | 🚨 **CRITICAL GAP** | `DatumLineTool` chỉ có `2 Points` + 6 ô nhập XYZ (`w2-04`); thiếu hoàn toàn `2 Planes`, `Cylindrical Face`, `Linear Edge`, `Point+Plane` & 2 lỗi đỏ trùng lặp |
| `W2-R03` | **Reference Point** (Arc Center, Center of Face, Intersection, Projection, Along Curve %) | `Features` › `Reference Geometry ▾` | ⚠️ **PARTIAL** | `DatumPointTool` chỉ có `Surface/XYZ` (STL) & `Midpoint (2-Pt)`; thiếu 4/6 mode B-Rep (`Arc Center`, `Center of Face`, `Intersection`, `Along Curve %`) |
| `W2-R04` | **Section View 3D & Live STL Cross-Section** | `Heads-Up Pill` › `Section` | ✅ **GOOD** | Hardware `vtkPlane` cắt mượt cả B-Rep + tùy chọn `Clip STL` (`w2-05`); bổ sung `Show Section Cap` tô đặc mặt cắt, tay kéo/xoay X-Y trực tiếp & pick bất kỳ Face/Plane nào |
| `W2-C01` | **Extruded Boss/Base** (`Blind`, `Up to STL/Body`, `Mid Plane`, `From Offset`, `Selected Contours`, `Merge`, `Thin`, `Draft`) | `Features` › Hero #1 `Extruded Boss` | ⚠️ **PARTIAL** | Lõi `Up to STL/Body` + `Instant3D` mạnh (`w2-02`), **nhưng thiếu `Thin Feature`** (`w2-01`), `Draft Angle` là dead code, **bug `Flip` bị bỏ qua ở `Up to Body`**, không tự xoay `ISO` từ Sketch & card cắt cụt 3 checkbox dưới ở `1366×768` |
| `W2-C02` | **Extruded Cut** (`Through All` 1 chiều vs `Both`, `Up to Next`, `Flip Side to Cut`, `Selected Contours`, `From Offset`) | `Features` › Hero `Extruded Cut` | 🚨 **CRITICAL GAP** | Auto-flip tốt, **NHƯNG bug nặng `Preview ≠ Commit`**: `CutExtrudeFeature` vứt bỏ `Selected Contours` & `From Offset` và chỉ cắt Contour #1; `Through All` luôn cắt 2 chiều; **thiếu `Flip Side to Cut`** (`w2-07`) |
| `W2-C03` | **Revolved Boss & Cut** (Auto Centerline, 360°/Angle, Mid-Plane, Selected Contours, Thin) | `Features` › Hero #2 `Revolved Boss` | ✅ **GOOD** | Rất sát chuẩn SOLIDWORKS (`Auto CLine`, pick Line/3D Edge, chặn `AXIS_CROSSES_PROFILE`, `Instant3D` góc, `w2-08`); bổ sung `Thin Revolve`, `Direction 2` & `Merge Result` |
| `W2-C04` | **Hole Wizard** (`ISO/DIN` C-Bore / C-Sink / Tap / Drill + **2D Position Sketch có kích thước trên mặt phẳng** + Wrench Check) | `Features` › `Hole Wizard` | 🚨 **CRITICAL GAP** | Đặc sản **`DIN 3124 Virtual Wrench Clearance`** rất đỉnh (`w2-06`), **nhưng lưu tọa độ thế giới thô `Center X/Y/Z`** (mất liên kết khi sửa khối); nâng cấp sang Face-Hosted + Fusion-style Edge Offsets + 2D Position Sketch + `ISO 273 Fit` + Card 2 Tab gọn |
| `W2-C05` | **Rib / Web Stiffener** (Open line/arc → phóng vào vách, Parallel/Normal, Flip Side, Draft) | `Features` › Stack `Rib` | ⚠️ **PARTIAL** | Lõi ray-march tự phóng vào vách tốt, nhưng **chỉ nhận `SketchLine`** (bỏ qua `SketchArc`), thiếu `Draft`, thiếu ô chọn Sketch/Body trên Card (`w2-09c`), cần rà race kích hoạt sau `✕` (`w2-09/09b`) |
| `W2-C06` | **Swept Boss/Cut & Lofted Boss/Cut** (Profile + Path, **1-Click Circular Profile**, Guide Curves, **Loft Connectors**) | `Features` › Stack `Sweep` / `Loft` | ⚠️ **PARTIAL** | Chọn 3D Sketch tốt (`w2-10/11`); **thiếu `Circular Profile Sweep` 1-click**, thiếu `Guide Curves`, `Loft Connectors` (chấm xanh gỡ xoắn), `Start/End Tangency`, `Merge Result`, và `Edit Feature` Loft làm mất tiết diện giữa |

---

### Cụm 3 — 3D Modify, Multi-Body & Evaluate (`W3-M01..M08`, `W3-E01..E03`)
*(Đã kiểm toán chi tiết cả C++ lẫn Computer Use tại [SW_WAVE3_3D_MODIFY_AND_EVAL_AUDIT.md](SW_WAVE3_3D_MODIFY_AND_EVAL_AUDIT.md))*

| ID | Hạng mục / Lệnh SOLIDWORKS 90% | Vị trí trên UI v2.1 | Mức độ đạt chuẩn hiện tại | Phát hiện thực tế & Điểm nâng cấp Modern CAD mục tiêu |
|---|---|---|---|---|
| `W3-M01` | **Fillet 3D** (Constant/Full Round, G1 Tangent Propagation, Edge Chips, Full Preview, Instant3D drag) | `Features` › Hero `Fillet ▾` | ✅ **GOOD** | Chọn cạnh cyan + In-Place Preview + `Instant3D` rất mượt (`w3-10`); bổ sung `Selection Chips` xóa lẻ cạnh, click `Face Loop` & `Full Round Fillet` |
| `W3-M02` | **Chamfer 3D** (`Angle-Dist`, `Dist-Dist`, `45°`, Flip Direction, Face Loop, Tangent Propagation) | `Features` › Hero `Fillet ▾` | ⚠️ **PARTIAL** | Đã có `45°` & `D1×D2` (`Instant3D` 2 tay kéo); **thiếu chế độ số 1 `Angle × Distance` (`2mm × 30°`)** (`w3-02`) & mũi tên `⇄ Flip` gán cứng `(1,1,1)` |
| `W3-M03` | **Shell** (Multi-Face Remove Chips, Outward/Inward, Hollow Cavity, Multi-Thickness) | `Features` › Stack `Shell` | ⚠️ **PARTIAL** | Lõi tốt nhưng lộ `Open Face (-1 Auto)` tự đục mặt trên khi chưa chọn mặt (`w3-03`), chưa tô màu mặt chọn bóc & chưa có Chip xóa lẻ mặt |
| `W3-M04` | **Move/Offset Face (`Direct Push-Pull`, Cylindrical Hole Offset, Translate/Rotate)** | `Features` › Stack `Offset Face` | ⚠️ **PARTIAL** | Kéo mặt phẳng `Instant3D` tốt, nhưng **chỉ nhận `GeomAbs_Plane` (không nong/thu được lỗ tròn `Cylinder`!)**, lộ `Face Index` (`w3-04`), thiếu `Translate/Rotate` |
| `W3-M05` | **Linear & Circular Pattern 3D** (Edge/Cylinder Axis, `Features` vs `Bodies`, Dir 2, `Instances to Skip`) | `Features` › Stack `Pattern ▾` | 🚨 **CRITICAL GAP** | **`Circular Pattern` khóa chết tâm tại `(0,0,0)`!** Không bắt được cạnh/mặt trụ, chỉ nhân bản cả `Body` (không nhân bản riêng lỗ/hốc `Feature`), cắt cụt checkbox ở `1366×768` (`w3-05`) |
| `W3-M06` | **Mirror 3D** (`Mirror Features` vs `Mirror Bodies`, `Merge Solids`, chọn Plane/Face nghiêng) | `Features` › Stack `Mirror` | ⚠️ **PARTIAL** | Chọn mặt nghiêng + `Fuse` tốt, nhưng bị nhốt chung trong `Pattern 3D` (hiện thừa `Count`) và **thiếu `Mirror Features`** |
| `W3-M07` | **Split Body & Move/Copy Body** (Cắt cùm `Clamp Gap`, Sketch Split, **3D Triad + Copy + Mate Align**) | `Features` › `Split` / `Move` | ⚠️ **PARTIAL** | `Split` có `Clamp Gap` rất hay (`w3-06`, thiếu Sketch Split & Consume); **`Move` chỉ có 6 ô XYZ/Euler thô (`w3-07`) — thiếu hẳn 3D Triad, `Copy` & `Mate-Align`** |
| `W3-M08` | **Combine Bodies (`Boolean Add / Subtract / Common` + `Keep Tool Bodies`)** | `Features` › Stack `Combine` | ❌ **MISSING** | Lõi OCCT `BooleanFeature` đã viết sẵn trong `TubeCAD.Model`, **nhưng chưa mở công cụ / nút bấm trên Desktop UI**; bổ sung kèm dùng ống `Roll Cage` làm dao cắt! |
| `W3-E01` | **Measure 3D** (Edge/Hole `Ø`/Center-to-Center/Min-Max Distance, Angle, `ΔX/ΔY/ΔZ`, B-Rep ↔ STL) | `Heads-Up` & `Evaluate` + Status Bar | 🚨 **CRITICAL GAP** | **Mù 100% trên khối 3D B-Rep CAD!** (`ScanPrepController.cpp:386` thoát ngay nếu không có STL, chứng minh sống `w3-11`); nâng cấp đo đa năng B-Rep↔STL + Onshape Instant Status Measure |
| `W3-E02` | **Mass Properties & 3D COM** (Shop Materials, Inertia, Per-Body Selection) | `Evaluate` & `Heads-Up` | ✅ **GOOD** | Chính xác `4.2645 kg` + tâm `COM` 3D + 5 vật liệu xưởng + loại trừ STL (`w3-12`); bổ sung chọn cân riêng từng Body lẻ |
| `W3-E03` | **Parametric Edit, Rollback, Suppress, Parent/Child & `What's Wrong`** | `DualZoneSidebarPanel` (Trái) | ✅ **GOOD** | Lõi 15 feature Edit + Reattach Plane + What's Wrong 1-click Fix rất mạnh; hợp nhất `Feature Tree` (lồng Sketch con) + thanh `Rollback Bar` dọc về cột trái UI v2.1 (`w3-12`) |

---

### Cụm 4 — Weldments / Tube Frame & Scan-to-CAD (`W4-T01..T06`)
*(Đã kiểm toán chi tiết cả C++ lẫn Computer Use tại [SW_WAVE4_TUBE_AND_SCAN_AUDIT.md](SW_WAVE4_TUBE_AND_SCAN_AUDIT.md))*

| ID | Hạng mục / Lệnh đặc thù TubeCAD × SOLIDWORKS Weldments | Vị trí trên UI v2.1 | Mức độ đạt chuẩn hiện tại | Phát hiện thực tế & Điểm nâng cấp Modern CAD mục tiêu |
|---|---|---|---|---|
| `W4-T01` | **CNC Bent Tube (`CLR Die Catalog` + Live `Min Clamp` Red Guard + `YBC`)** | `Tube & Weldments` › Hero `Bent Tube` | ⚠️ **PARTIAL** | Lõi `CLR + YBC + Min Clamp` đỏ tốt, **nhưng không có Ghost Tube 3D Preview trước khi OK (`w4-01`)**, tắt Snap, không Double-Click sửa lại được & nút `Export LRA/STEP` trên Ribbon trỏ nhầm về Legacy cũ |
| `W4-T02` | **Structural Cut-Weld Member** (Ống tròn/hộp thẳng theo cạnh Sketch/trục + `Groups` + `Corner Miter`) | `Tube & Weldments` › Hero `Structural Member` | 🚨 **CRITICAL GAP** | Hiện **bắt nhập 6 ô `Start/End X/Y/Z` thô (`w4-02`)**, không có 3D Preview, không bắt cạnh Sketch/Datum/Axis, **thiếu hẳn ống hộp vuông/chữ nhật (`SHS/RHS`)** & tự cắt vát góc `Groups` |
| `W4-T03` | **2-Click Quick Notch & Auto-Notch All** (`4-Axis ID Comp`, `OD`, `Miter`, `Weld Gap`, `Flip`) | `Tube & Weldments` › Hero `2-Click Notch` | ✅ **GOOD** | **Vượt SOLIDWORKS** nhờ bù vách trong `Laser ID (ID Pen: 0.00 mm)` + xếp hạng `MainHoop > CrossBar` (`w4-03`); bổ sung **Live 3D Saddle-Cut Preview**, nút `[⇄ Swap Branch/Header]` & lưu lịch sử ngàm |
| `W4-T04` | **Corner Gusset & Tab-and-Slot** (Ke góc laser + vấu mộng tự định vị hàn) | `Tube & Weldments` › `Gusset` & `Tab-Slot` | ⚠️ **PARTIAL** | Lõi tốt nhưng lỗi `&` thành **`Tab _Slot`**, cắt cụt `Flip Leg A/B` ở `1366×768`, không có 3D Preview (`w4-04`), và cần tách thêm lệnh **`Tab & Slot` độc lập** cho mọi pát gá 3D |
| `W4-T05` | **Tube End Cap, Cut-List BOM, Welding Jig & TIG/Scan DFM** | `Tube & Weldments` + `DualZoneSidebarPanel` | 🚨 **CRITICAL GAP** | `Welding Jig` (`w4-06`) & `TIG Torch 24-pt` (`w4-07`, bắt sống Gusset chắn 3 điểm hàn!) cực đỉnh; **NHƯNG thiếu hẳn bảng `Weldment Cut-List / BOM`** và các nút Xuất STEP/LRA/DXF/Straight bị đứt mạch (`w4-08`) |
| `W4-T06` | **Scan-to-CAD Reverse Engineering** (`3-2-1 Align`, `Fit Plane`, `Fit Cylinder`, `Stud/Bolt`, `Live Slice`) | `3D Scan` + `Heads-Up Scan Lens` | ⚠️ **PARTIAL** | IRLS/RANSAC/Stud rất tốt; bổ sung cầu nối 1-click **`Fit Plane → Sketch Slice`**, **`Fit Cylinder → Build Tube`** kiểu **Geomagic Design X**, tô vùng tam giác Inlier & bỏ lặp 2 banner lỗi (`w4-09/10`) |
