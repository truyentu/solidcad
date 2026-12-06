# Kiểm toán Hành vi 7 Điểm — Cụm 3 (`Wave 3`): 3D Modify, Multi-Body & Evaluate

- **Ngày kiểm toán:** 2026-12-03
- **Phạm vi Cụm 3 (`11` hạng mục Pareto 90% hằng ngày):**
  - **3D Modify & Multi-Body (`W3-M01..W3-M08`):** Fillet 3D, Chamfer 3D, Shell, Move/Offset Face (`Direct Push-Pull`), Linear & Circular Pattern 3D, Mirror 3D, Split Body & Move/Copy Body, Combine Bodies (`Boolean Add / Subtract / Common`).
  - **Evaluate & Parametric History (`W3-E01..W3-E03`):** Measure 3D, Mass Properties & 3D COM, Parametric Edit / Rollback / Suppress / Parent-Child / `What's Wrong`.
- **Nguồn đối chiếu chuẩn mực:**
  1. **Official SOLIDWORKS 2025 Help (`help.solidworks.com`)** & bộ tài liệu cục bộ `docs/upgrades/mini-cad/inspire-solidworks/sources/` (`R09`, `R10`, `R30`, `R32`, `R33`, `R34`).
  2. **Modern CAD Benchmarks:** **Onshape** (Boolean Part Studio + Bottom-Right Instant Selection Measure + Selection Chips), **Shapr3D** (Direct Cylindrical Hole Offset + Sharp-Edge Push-Pull + 3D Triad), **Plasticity** (Fast Loop Fillet/Chamfer + Live Boolean), **Autodesk Fusion 360** (Move/Copy Triad + Point-to-Point Align).
  3. **Kiểm toán mã nguồn C++ thực tế:** `FilletChamferTool.{h,cpp}`, `ChamferFeature.h`, `FilletFeature.h`, `SolidModifyTools.{h,cpp}`, `OffsetFaceFeature.cpp`, `ShellFeature.h`, `SolidSplitBodyTool.cpp`, `SolidPatternTransformTools.{h,cpp}`, `Pattern3DFeature.h`, `TransformBodyFeature.h`, `BooleanFeature.{h,cpp}`, `ScanMeasureTool.cpp`, `ScanPrepController.cpp`, `MassPropertiesCalculator.h`, `CadEvaluateAndSketchPlaneController.cpp`, `ParametricHistoryController.cpp`, `ParametricFeatureEditOps.cpp`, `Instant3DManipulatorOps.cpp`, `SolidDirectPickCoordinator.cpp`, `SolidDirectPickExtended.cpp`.
  4. **Kiểm thử thực chiến Computer Use sống trên `TubeCAD.exe` (`1366×768`, `Photo Booth`, cùng khối 3D thật `Extrude5`):** `12` ảnh bằng chứng tại `debug_output/wave3-sw-audit-20261203/w3-01..12.png`.

---

## 1. Bảng Tổng kết Kết quả Kiểm toán Cụm 3 (`11` Hạng mục)

| Mức độ đạt chuẩn | Số lượng | Danh sách ID |
|---|---:|---|
| ❌ **MISSING** *(có lõi OCCT nhưng chưa có công cụ / nút UI Desktop)* | **1** | `W3-M08` (`Combine Bodies: Add / Subtract / Common`) |
| 🚨 **CRITICAL GAP** *(mù hoàn toàn trên khối CAD 3D hoặc khóa cứng gốc `(0,0,0)`)* | **2** | `W3-M05` (`Linear & Circular Pattern 3D`), `W3-E01` (`Measure 3D`) |
| ⚠️ **PARTIAL** *(có nền tảng chạy tốt nhưng thiếu mode cốt lõi 90% hằng ngày)* | **5** | `W3-M02` (`Chamfer 3D`), `W3-M03` (`Shell`), `W3-M04` (`Move/Offset Face`), `W3-M06` (`Mirror 3D`), `W3-M07` (`Split & Move/Copy Body`) |
| ✅ **GOOD** *(rất mạnh & sát chuẩn SOLIDWORKS; chỉ cần tinh chỉnh UX hiện đại)* | **3** | `W3-M01` (`Fillet 3D`), `W3-E02` (`Mass Properties & 3D COM`), `W3-E03` (`Parametric History, Rollback & What's Wrong`) |

### Bằng chứng Computer Use sống (`debug_output/wave3-sw-audit-20261203/`)

| Ảnh chụp thực tế | Điều đã chứng minh trực tiếp trên `TubeCAD.exe` |
|---|---|
| [w3-01-fillet-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-01-fillet-live.png) · [w3-10-live-solid-fillet-preview.png](../../../debug_output/wave3-sw-audit-20261203/w3-10-live-solid-fillet-preview.png) | `Fillet` gọn đẹp, có `Tangent Propagation` + `All Solid Edges` + chọn lẻ cạnh 3D màu cyan, nhưng ô `Click 3D Solid Edges: [N selected]` chưa hiển thị danh sách Chip từng cạnh để gỡ lẻ, thiếu chọn mặt (`Face Loop`) và `Full Round Fillet`. |
| [w3-02-chamfer-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-02-chamfer-live.png) | `Chamfer` chỉ có `Symmetric (D×45°)` và `Two Distances (D1×D2)` — **thiếu chế độ số 1 của SOLIDWORKS là `Angle × Distance` (vát mép hàn `2mm × 30°`)**. |
| [w3-03-shell-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-03-shell-live.png) | `Shell` lộ chỉ số kỹ thuật nội bộ `Open Face (-1 Auto): -1` (mặc định tự đục mặt trên cùng ngay cả khi chưa click mặt nào!), chưa tô màu highlight mặt đã chọn bóc trên 3D. |
| [w3-04-offset-face-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-04-offset-face-live.png) | `Offset Face` lộ `Face Index: 0` thô, chỉ nhận duy nhất 1 mặt phẳng (`GeomAbs_Plane`), **không nong/thu được đường kính lỗ tròn (`GeomAbs_Cylinder`)** và thiếu `Translate / Rotate Face`. |
| [w3-05-pattern3d-mirror-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-05-pattern3d-mirror-live.png) | Ba lệnh `Mirror | Linear | Circular` nhồi chung 1 card `Pattern 3D` với nhãn gộp `Offset / Spacing (mm) / Angle (deg)`, **checkbox `Fuse with Parent Body` bị cắt đứt đôi ở `1366×768`**, và trên thanh `MODIFY` **hoàn toàn vắng bóng lệnh `Combine` (`W3-M08`)**. |
| [w3-06-split-body-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-06-split-body-live.png) | `Split Body` có preview mặt cắt màu cyan + mũi tên rất trực quan và đặc sản `Clamp Gap (mm)`, nhưng chưa cắt được bằng Sketch/Surface và thiếu bảng chọn giữ/bỏ từng nửa (`Consume Cut Bodies`). |
| [w3-07-move-body-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-07-move-body-live.png) | `Move / Rotate` chỉ có 6 ô nhập số thô `Move X/Y/Z` & `Rotate X/Y/Z` — **không có 3D Triad kéo/xoay trực tiếp trên vật thể, không có checkbox `Copy`, không có `Mate/Align`**. |
| [w3-08-measure-blind-on-cad-solid.png](../../../debug_output/wave3-sw-audit-20261203/w3-08-measure-blind-on-cad-solid.png) · [w3-11-live-solid-measure-blind.png](../../../debug_output/wave3-sw-audit-20261203/w3-11-live-solid-measure-blind.png) | **Bằng chứng điểm mù nghiêm trọng của `Measure`:** Khối 3D `Extrude5` hiện sừng sững giữa màn hình (`w3-11`), bật `Measure` click thẳng lên khối vẫn báo `Picked Points: 0 selected` — `"Pick points on scan mesh"` (hoàn toàn mù với mọi khối B-Rep CAD & ống!). |
| [w3-09-mass-props-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-09-mass-props-live.png) · [w3-12-live-solid-mass-com-and-tree.png](../../../debug_output/wave3-sw-audit-20261203/w3-12-live-solid-mass-com-and-tree.png) | `Mass Properties` tính chuẩn xác `4.2645 kg`, `Vol 543.25 cm³`, `I_princ` + vẽ tâm `COM` vàng ngay trên khối `Extrude5` (`w3-12`), đồng thời cho thấy sự phân mảnh hiện tại giữa tab `Scene Browser`, tab `Feature Tree` phẳng (không lồng Sketch con dưới Feature) và thanh `Rollback Bar` cam nằm rời ở đáy màn hình. |

---

## 2. Phân tích Chi tiết Theo Mẫu Chuẩn 7 Điểm (`W3-M01` → `W3-E03`)

### Nhóm A — 3D Modify & Multi-Body (`W3-M01..W3-M08`)

---

#### `W3-M01` — Fillet 3D (Bo tròn cạnh khối)
- **Đánh giá hiện tại:** ✅ **GOOD** *(trải nghiệm chọn cạnh & preview tại chỗ rất mượt; cần bổ sung `Selection Chips`, chọn `Face Loop`, và `Full Round Fillet`)*
- **Vị trí code:** [FilletChamferTool.cpp](../../../libs/TubeCAD.App/tools/solid/FilletChamferTool.cpp#L17-L373), [SolidDirectPickExtended.cpp](../../../src/app/SolidDirectPickExtended.cpp#L278-L335), [Instant3DManipulatorOps.cpp](../../../src/app/Instant3DManipulatorOps.cpp#L323-L339).
- **1. Luồng vào lệnh (Pre-Select ↔ Tool-First):**
  - *Chuẩn SOLIDWORKS:* Click cạnh 3D trước → hiện thanh nổi / kéo trực tiếp hoặc bấm `Fillet` (nạp sẵn cạnh); hoặc bấm `Fillet` trước rồi click liên tiếp nhiều cạnh / mặt.
  - *Thực tế `TubeCAD`:* **Rất tốt!** Khi chưa mở lệnh, click cạnh sắc 3D hiện ngay tay nắm **`Instant3D Fillet R`** kéo trực tiếp như Shapr3D (`Instant3DManipulatorOps.cpp:328`); hoặc bấm `Fillet` rồi click chọn/bỏ chọn từng cạnh (`pickEdgeByRay` có chống chọn xuyên mặt khuất `SolidDirectPickExtended.cpp:136`).
- **2. Nhịp chuột & Preview:**
  - Hover cạnh sáng cam, cạnh đã chọn sáng cyan, khối gốc được thay thế trực tiếp bằng khối đã bo tròn (`replacesTargetBodyInPreview = true`) kèm highlight riêng các mặt dải bo (`generatedFacesCompound()`, `FilletChamferTool.cpp:258-275`) — **chuẩn mực như SOLIDWORKS Full Preview!**
  - *Thiếu:* (a) Không click được **1 mặt phẳng (`Planar Face`)** để tự chọn toàn bộ vòng cạnh bao quanh mặt đó (`Face Loop` — thao tác cực nhanh trong SOLIDWORKS & Shapr3D); (b) Ô `Click 3D Solid Edges` chỉ hiện `N selected` ([w3-10](../../../debug_output/wave3-sw-audit-20261203/w3-10-live-solid-fillet-preview.png)), không liệt kê danh sách `[Edge #1 ×] [Edge #2 ×]` để xóa lẻ 1 cạnh khuất phía sau; (c) Chọn cạnh sang Body thứ 2 sẽ tự xóa danh sách cạnh của Body thứ 1 (`FilletChamferTool.cpp:124-127` — hợp lý vì 1 Fillet thuộc 1 Body, nhưng nên thông báo rõ trên status bar).
- **3. FSM Phím / Esc / Enter:** `Enter` / `D` commit, `Esc` khôi phục nguyên trạng khối gốc tức thì.
- **4. Suy luận thông minh:** Mặc định bật sẵn **`Tangent Propagation` (`G1`)** đúng như SOLIDWORKS. Thiếu **FilletXpert / Selection Toolbar** gợi ý nhanh các cạnh song song / cùng độ dài / cùng góc lõm như SOLIDWORKS.
- **5. Xử lý Edge-Case UX:**
  - *Điểm sáng:* Khi nhập bán kính `R` vượt quá giới hạn hình học cục bộ, preview không crash mà giữ khối gốc và hiện cảnh báo vàng rất rõ: `"Preview blocked: R... mm exceeds local edge limits"` (`FilletChamferTool.cpp:337-340`).
  - *Thiếu:* Chưa có **`Full Round Fillet`** (chọn 3 mặt liền kề để bo tròn trọn đầu tai pát / vấu gá — dùng cực nhiều khi thiết kế tai bắt bu-lông!), chưa có `Asymmetric` / `Variable Radius Fillet`, và chưa hỗ trợ nhiều bán kính khác nhau (`Multi-Radius Fillet`) trong cùng 1 feature.
- **6. Vòng đời Edit & Undo:** Đầy đủ `AddSolidFeatureCommand` Undo/Redo, `Edit Feature` live preview, kéo lại bằng `Instant3D`, và cảnh báo `WARN_MISSING_TOPOREF` trong `What's Wrong` khi cạnh cha bị mất (`ParametricHistoryController.cpp:472`).
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Học **Shapr3D + Plasticity + Onshape**: (a) Click 1 **Face** = chọn toàn bộ vòng cạnh của mặt đó; (b) Hiển thị danh sách `Selection Chips` có thể bấm `×` xóa lẻ từng cạnh; (c) Bổ sung chế độ **`Full Round Fillet` (3-Face)** cho tai pát cơ khí và thanh `Selection Intent: [Single | Tangent G1 | Face Loop]` như đã thiết kế trong `SPEC_DESKTOP_UI_V2.md`.

---

#### `W3-M02` — Chamfer 3D (Vát mép khối)
- **Đánh giá hiện tại:** ⚠️ **PARTIAL** *(cùng khung preview tốt với Fillet, nhưng thiếu chế độ số 1 của SOLIDWORKS là `Angle × Distance`)*
- **Vị trí code:** [FilletChamferTool.cpp](../../../libs/TubeCAD.App/tools/solid/FilletChamferTool.cpp#L56-L71), [ChamferFeature.h](../../../libs/TubeCAD.Model/include/TubeCAD/Model/Features/ChamferFeature.h#L41-L94), [SolidPreviewAndFlipArrow.cpp](../../../src/app/SolidPreviewAndFlipArrow.cpp#L233-L240).
- **1–3. Luồng vào lệnh, Preview & Phím:** Thừa hưởng trọn vẹn chọn cạnh cam/cyan, In-Place Preview, `Tangent Propagation`, `Instant3D` (`Chamfer D` và **2 tay nắm độc lập `Chamfer D1` / `Chamfer D2`** trên 2 mặt kề nhau tại `Instant3DManipulatorOps.cpp:335-336` — cực kỳ xịn!).
- **4–5. Lỗ hổng cốt lõi so với SOLIDWORKS:**
  1. **Thiếu hoàn toàn chế độ mặc định số 1 của SOLIDWORKS: `Angle - Distance` (`D × α°`)** ([w3-02-chamfer-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-02-chamfer-live.png), `ChamferFeature.h`). Trong gia công cơ khí & kết cấu hàn, vát mép chuẩn bị đường hàn (`Weld Prep Bevel`: `3 mm × 30°`, `4 mm × 37.5°`) và vát dẫn hướng chốt (`1.5 mm × 30°`) luôn ghi theo **Khoảng cách × Góc độ**, không ai ngồi tính tay `D2 = D1 * tan(30°)`!
  2. **Lỗi hướng mũi tên `⇄ Flip` của Asymmetric Chamfer (`SolidPreviewAndFlipArrow.cpp:236`):** Mũi tên vàng đổi chiều `D1/D2` hiện bị gán cứng vector `(1, 1, 1).normalized()` thay vì chỉ dọc theo vector pháp tuyến / setback thực tế của mặt `D1`!
  3. Thiếu chọn **Face** (vát toàn bộ vòng cạnh của mặt trong 1 click), thiếu `Selection Chips` xóa lẻ từng cạnh, và thiếu `Vertex Chamfer`.
- **6. Vòng đời Edit & Undo:** Đầy đủ Undo/Redo, `Edit Feature`, `Instant3D` 2 chiều `D1×D2`, và báo lỗi `WARN_MISSING_TOPOREF`.
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Bổ sung ngay **`Angle × Distance` (`D × α°`)** làm lựa chọn hàng đầu bên cạnh `Equal Distance (45°)` và `Two Distances (D1 × D2)`, sửa mũi tên `⇄ Flip` bám đúng vector setback `u1` (`Instant3DManipulatorOps.cpp:296`), và cho phép click chọn cả `Planar Face` để vát mép lỗ/pát 1 chạm.

---

#### `W3-M03` — Shell (Làm rỗng thành mỏng)
- **Đánh giá hiện tại:** ⚠️ **PARTIAL** *(lõi OCCT chạy tốt cả bóc đa mặt lẫn khoang kín, nhưng UX lộ chỉ số nội bộ `-1` dễ gây bất ngờ)*
- **Vị trí code:** [SolidModifyTools.cpp](../../../libs/TubeCAD.App/tools/solid/SolidModifyTools.cpp#L303-L532), [SolidDirectPickCoordinator.cpp](../../../src/app/SolidDirectPickCoordinator.cpp#L430-L442).
- **1. Luồng vào lệnh:** Mở `Shell` rồi click các mặt cần bóc (`toggleFaceAtPoint`), hỗ trợ `Shell Outward` và `Hollow Cavity (0 Open Faces)`. Thiếu pre-select mặt phẳng trước khi bấm `Shell` (`SolidFaceSketchCoordinator` đang chọn mặt cho `Instant3D`, nhưng chưa truyền mặt pre-select sang `ShellTool`!).
- **2. Nhịp chuột & Preview:**
  - *Điểm mạnh:* In-Place Preview thay thế trực tiếp khối rỗng ngay trên màn hình!
  - *Lỗ hổng UX thực tế ([w3-03-shell-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-03-shell-live.png)):*
    1. Lộ ô nhập số nguyên nội bộ **`Open Face (-1 Auto): -1`**! Người dùng CAD không thể biết mặt nào trên khối mang số `#0`, `#3`, hay `#5`.
    2. **Hành vi ngược chuẩn SOLIDWORKS khi `0` mặt được chọn:** Ở SOLIDWORKS, không chọn mặt nào + bấm OK = tạo khoang rỗng kín (`Hollow Cavity`). Ở `TubeCAD`, vì mặc định `m_openFaceIndex = -1` (`Auto (top)`), vừa mở lệnh chưa kịp chọn mặt nào mà bấm OK là nó **tự ý đục thủng mặt trên cùng/lớn nhất**! Lại còn thêm checkbox riêng `Hollow Cavity (0 Open Faces)` chồng chéo với `-1`.
    3. Không tô màu highlight hồng/cyan lên các mặt đã chọn bóc (khi tạo `Hollow` hoặc `Shell Outward` khó phân biệt mặt nào đã nằm trong danh sách xóa), và không có `Selection Chips` `[Face #1 ×]`.
- **3–6. Phím, Edge-Case & Edit/Undo:** Có Undo/Redo & `Edit Feature`; thiếu **`Multi-Thickness Settings`** (chọn riêng đáy pát dày `8mm` trong khi thành bên dày `4mm` — rất phổ biến của SOLIDWORKS Shell).
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Xóa bỏ hoàn toàn ô số nguyên `Open Face (-1 Auto)` và checkbox thừa `Hollow Cavity`: chuẩn hóa 100% theo SOLIDWORKS/Onshape — **ô `Faces to Remove` (`Selection Chips`)** (nếu để trống `0 faces` thì banner ghi rõ `"Hollow closed cavity (click faces to open)"`, nếu click mặt thì tô màu hồng trong suốt mặt bị bóc + hiện Chip `[Top Face ×]`), truyền mặt đang pre-select vào `ShellTool` ngay khi bấm lệnh, và thêm tùy chọn `Multi-Thickness Faces` ở giai đoạn nâng cao.

---

#### `W3-M04` — Move / Offset Face (`Direct Push-Pull`)
- **Đánh giá hiện tại:** ⚠️ **PARTIAL** *(kéo mặt phẳng `Instant3D` cực sướng, nhưng bị khóa cứng ở 1 mặt phẳng duy nhất — không nong được lỗ tròn và thiếu `Translate / Rotate Face`)*
- **Vị trí code:** [SolidModifyTools.cpp](../../../libs/TubeCAD.App/tools/solid/SolidModifyTools.cpp#L131-L299), [OffsetFaceFeature.cpp](../../../libs/TubeCAD.Model/src/Features/OffsetFaceFeature.cpp#L55-L160), [Instant3DManipulatorOps.cpp](../../../src/app/Instant3DManipulatorOps.cpp#L479-L488).
- **1. Luồng vào lệnh:**
  - *Điểm sáng Shapr3D đã có:* Không cần mở lệnh! Click trực tiếp bất kỳ mặt phẳng nào của khối 3D ngoài viewport → hiện ngay mũi tên **`Push/Pull`** của `Instant3D` để kéo dãn/thu mặt tức thì!
  - Khi bấm nút `Offset` trên Ribbon ([w3-04-offset-face-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-04-offset-face-live.png)), mặt mặc định tự gán `Face Index: 0` (mặt `+Z`).
- **2–5. Lỗ hổng lớn so với SOLIDWORKS `Move Face` & Shapr3D/Plasticity:**
  1. **Không hỗ trợ Mặt Trụ (`Cylindrical Face` / Lỗ tròn)!** `OffsetFaceFeature.cpp:58` kiểm tra cứng `if (surf.GetType() != GeomAbs_Plane) return false;`. Trong thực tế xưởng cơ khí (nhất là khi nhập file `Hardware STEP` chi tiết máy qua `Import STEP`), **nhu cầu số 1 của `Offset Face` là click mặt trong của lỗ bu-lông hoặc mặt ngoài chốt trụ để bù dung sai lắp ghép** (ví dụ nong lỗ từ `Ø10.0` lên `Ø10.5 mm`)!
  2. **Chỉ chọn được đúng 1 mặt lẻ (`max = 1`)** và phơi bày con số `Face Index: 0` vô nghĩa với người dùng (`w3-04`). Không thể chọn 4 mặt trong của một hốc chữ nhật để mở rộng đồng thời.
  3. **Thiếu 2 chế độ còn lại của SOLIDWORKS `Move Face`:** Chỉ có `Offset`, **thiếu `Translate`** (dịch cả cụm mặt lỗ/vấu sang ngang `ΔX = +10 mm` trên file STEP không lịch sử!) và **thiếu `Rotate`** (xoay nghiêng mặt quanh 1 cạnh bản lề để tạo góc thoát khuôn / góc vát nghiêng!), cũng như thiếu điều kiện dừng **`Up to Surface`**.
  4. Mũi tên `⇄ Flip` của `OffsetFaceTool` trong `SolidPreviewAndFlipArrow.cpp:250-258` đang gán cứng ở đỉnh hộp bao `z1` hướng `UnitZ()` thay vì đặt tại tâm mặt đang chọn `m_faceIndex` theo đúng pháp tuyến mặt đó!
- **6. Vòng đời Edit & Undo:** Đầy đủ `TopoRef` bền vững, Undo/Redo, `Edit Feature`, và kéo lại trực tiếp bằng `Instant3D`.
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Học **Shapr3D + Plasticity + SOLIDWORKS Move Face**: (a) Mở khóa **Offset cho `GeomAbs_Cylinder` (nong/thu bán kính lỗ & trụ trực tiếp!)** và **Multi-Face Offset** (`BRepOffsetAPI_MakeOffsetShape` / `BRepAlgo` cục bộ); (b) Bổ sung 3 tab gọn `Offset | Translate | Rotate` ngay trong 1 lệnh `Move / Offset Face` để chỉnh sửa linh hoạt cả chi tiết `Import STEP`; (c) Ẩn `Face Index` thô, thay bằng `Selection Chips` + sửa mũi tên `⇄ Flip` bám đúng pháp tuyến mặt thực tế.

---

#### `W3-M05` — Linear & Circular Pattern 3D (Nhân bản dãy thẳng & dãy tròn)
- **Đánh giá hiện tại:** 🚨 **CRITICAL GAP** *(khóa cứng tâm xoay Circular tại gốc thế giới `(0,0,0)`, không chọn được cạnh 3D làm phương, chỉ nhân bản cả Body chứ không nhân bản được Feature lẻ như lỗ/hốc, thiếu Direction 2 & Skip Instances)*
- **Vị trí code:** [SolidPatternTransformTools.cpp](../../../libs/TubeCAD.App/tools/solid/SolidPatternTransformTools.cpp#L74-L393), [Pattern3DFeature.h](../../../libs/TubeCAD.Model/include/TubeCAD/Model/Features/Pattern3DFeature.h#L18-L116), [SolidDirectPickCoordinator.cpp](../../../src/app/SolidDirectPickCoordinator.cpp#L421-L428).
- **1–2. Luồng vào lệnh & Giao diện Card ([w3-05-pattern3d-mirror-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-05-pattern3d-mirror-live.png)):**
  - Nhồi chung cả `Mirror`, `Linear`, và `Circular` vào 1 hộp thoại `Pattern 3D` với nhãn hỗn hợp khó hiểu `"Offset / Spacing (mm) / Angle (deg)"` và nút chọn `"YZ (X) | XZ (Y) | XY (Z)"` (vừa ghi tên mặt phẳng vừa ghi tên trục trong ngoặc).
  - Ở `1366×768` (`w3-05`), checkbox **`Fuse with Parent Body` bị cắt đứt một nửa ở đáy card**!
- **3–5. Năm lỗ hổng nghiêm trọng so với SOLIDWORKS 2025:**
  1. **🚨 Lỗi chí mạng ở `Circular Pattern` (`SolidPatternTransformTools.cpp:308, 337`):**
     `preview.setAxisOrigin(Geometry::Point3::origin());` — **Tâm xoay luôn bị khóa chết tại gốc tọa độ `(0, 0, 0)`!** Nếu mặt bích / may-ơ của bạn nằm tại `(350, 120, 80)` trên khung xe STL, bạn **hoàn toàn không thể xoay mảng tròn quanh tâm lỗ mặt bích hay trục ống đó**!
  2. **🚨 Chỉ nhân bản `Bodies`, KHÔNG nhân bản được `Features` (`Pattern3DFeature.h:100`):** Trong SOLIDWORKS, 85% trường hợp dùng `Linear/Circular Pattern` là nhân bản **1 lỗ `Hole Wizard`, 1 rãnh `Cut-Extrude`, hoặc 1 gân `Rib`** trên cùng 1 tấm pát! Hiện tại nếu bạn chạy `Pattern 3D` lên tấm pát có 1 lỗ, nó sẽ **nhân bản cả tấm pát nguyên khối** chồng đè lên nhau thay vì đục thêm dãy lỗ!
  3. **Không click chọn được `3D Linear Edge` hay `Cylindrical Face` để lấy hướng / trục xoay:** `SolidDirectPickCoordinator.cpp:421-428` chỉ bắt mặt phẳng rồi lấy pháp tuyến mặt, không bắt cạnh thẳng của pát (để dóng dãy lỗ song song mép pát nghiêng) và không bắt mặt trụ (để lấy tâm xoay dãy tròn).
  4. **Thiếu `Direction 2`** (không tạo được mảng lưới 2 chiều `M × N`), giới hạn `Count` trên UI chỉ từ `2..24` (`line 107`, dù lõi cho phép `256`), thiếu chế độ **`Up to Reference`** (tự tính bước chia đều cách mép `15mm`) và toggle `Spacing & Instances` vs `Total Distance`.
  5. **Thiếu `Instances to Skip`:** Không có các chấm tròn trên từng bản sao preview để click bỏ qua 1 vị trí vướng đường ống hàn!
- **6. Vòng đời Edit & Undo:** Có Undo/Redo & `Edit Feature` (lọc ẩn/hiện field tốt hơn cả lúc tạo mới tại `ParametricFeatureEditOps.cpp:139-146`!).
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Tách bạch rõ `Linear Pattern` & `Circular Pattern` khỏi `Mirror` trên menu thả xuống của UI v2.1; bổ sung toggle **`Pattern Scope: [Features | Bodies]`**; cho phép click bất kỳ **Cạnh thẳng / Mặt phẳng / Datum Axis** làm `Direction 1 & Direction 2`, và bất kỳ **Mặt trụ / Cạnh tròn / Datum Axis** làm **Tâm xoay thực tế (`axisOrigin + axisDir`)** cho `Circular Pattern`; hiển thị **chấm trắng/xanh trên từng bản sao 3D để click `Skip Instance`** trực tiếp ngay trên viewport!

---

#### `W3-M06` — Mirror 3D (Đối xứng khối & tính năng)
- **Đánh giá hiện tại:** ⚠️ **PARTIAL** *(lõi Mirror Body + chọn mặt phẳng nghiêng trực tiếp chạy rất tốt, nhưng thiếu `Mirror Features`, bị nhốt chung trong `Pattern 3D`, và hiện thừa ô `Count`)*
- **Vị trí code:** [SolidPatternTransformTools.cpp](../../../libs/TubeCAD.App/tools/solid/SolidPatternTransformTools.cpp#L86-L393), [SolidDirectPickCoordinator.cpp](../../../src/app/SolidDirectPickCoordinator.cpp#L421-L428).
- **1–2. Điểm mạnh & Trải nghiệm hiện tại:**
  - *Điểm sáng rất hay:* Mở `Pattern` (mặc định đang ở tab `Mirror`?), thực ra `m_mode` mặc định trong `Pattern3DFeature.h:101` là `Linear` (`w3-05`), người dùng phải bấm chuyển sang `Mirror`. Khi ở `Mirror`, người dùng **có thể click trực tiếp lên bất kỳ mặt phẳng nào của khối 3D** (`Picked Solid Face`) hoặc chọn `Reference Plane` nghiêng để lấy mặt đối xứng, và tích chọn **`Fuse with Parent Body`** (= `Merge Solids` của SOLIDWORKS để gộp nửa trái + nửa phải thành 1 pát đối xứng liền khối!).
- **3–5. Các điểm lệch chuẩn SOLIDWORKS:**
  1. **Không có nút `Mirror` độc lập trên Ribbon hiện tại** (phải tìm bên trong nút `Pattern` — trong Prototype UI v2.1 chúng ta đã tách riêng dòng `Mirror Body / Plane` rất chuẩn!).
  2. **Khi chọn `Mirror`, ô `Count (2..24)` vẫn hiện trơ trơ trên Card** dù không có tác dụng gì, còn ô `Offset` thì mang nhãn dài dòng `"Offset / Spacing (mm) / Angle (deg)"`! *(Đặc biệt: trong SOLIDWORKS, mặt phẳng đối xứng không tự ý cộng thêm `Offset` ẩn — hiện nếu trước đó ở tab `Linear` có số `40`, chuyển qua lại dễ nhầm với `planeOffsetMm`).*
  3. **Chỉ hỗ trợ `Bodies to Mirror`, thiếu `Features to Mirror`:** Không thể chọn riêng 1 cụm `Cut-Extrude + Fillet + Hole` bên tai trái để lật đối xứng sang tai phải của một pát bất đối xứng tổng thể.
- **6. Vòng đời Edit & Undo:** Đầy đủ Undo/Redo & `Edit Feature` (ở `Edit Feature` đã ẩn `Count` đúng chuẩn!).
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Đưa **`Mirror 3D`** thành lệnh độc lập có icon riêng trên `Features › Modify` (như Prototype v2.1), chỉ hiển thị đúng 3 mục sạch sẽ: `Scope: [Bodies | Features]`, `Entities to Mirror` (`Selection Chips`), `Mirror Plane / Planar Face` (`Selection Chip`) + checkbox `Merge Solids` (tự động tích sẵn khi mặt đối xứng chính là mặt bên của khối gốc!).

---

#### `W3-M07` — Split Body & Move / Copy Body
- **Đánh giá hiện tại:** ⚠️ **PARTIAL** *(Split Body có tính năng `Clamp Gap` cực chất cho cơ khí ống, nhưng Move/Copy Body hoàn toàn thiếu `3D Triad`, thiếu `Copy`, và thiếu `Align`)*
- **Vị trí code:** [SolidSplitBodyTool.cpp](../../../libs/TubeCAD.App/tools/solid/SolidSplitBodyTool.cpp#L41-L253), [SolidPatternTransformTools.cpp](../../../libs/TubeCAD.App/tools/solid/SolidPatternTransformTools.cpp#L397-L545), [SolidDirectPickExtended.cpp](../../../src/app/SolidDirectPickExtended.cpp#L445-L488).
- **A. `Split Body` ([w3-06-split-body-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-06-split-body-live.png)):**
  - *Điểm sáng vượt SOLIDWORKS cho ngành gá kẹp:* Tham số **`Clamp Gap (mm)`** tự động xẻ đôi cùm ôm ống (Split Collar Clamp) thành 2 nửa Active Bodies độc lập kèm khe hở siết bu-lông `2.0 mm` chỉ trong 1 bước (trong SOLIDWORKS phải dựng 2 mặt phẳng hoặc `Cut-Extrude` mỏng rất lâu!), có mặt cắt cyan mờ + mũi tên preview sống động và hỗ trợ `Shift + Click` mặt khối để dóng mặt cắt.
  - *Lỗ hổng so với SOLIDWORKS `Split`:* (1) Chỉ cắt bằng mặt phẳng vô hạn (`Plane`), **chưa cắt được bằng đường `2D Sketch` (ví dụ đường cắt zíc-zắc / bậc) hay `Surface`**; (2) **Thiếu danh sách `Resulting Bodies` / `Consume Cut Bodies`** (không tích bỏ bớt 1 mẩu thừa ngay lúc cắt được); (3) Chỉ cắt 1 Body mỗi lần (chưa cắt đồng thời nhiều Body); (4) Tổ hợp `Shift + Click` để chọn mặt cắt bị ẩn (nên thay bằng 2 ô `Pick Target Body` và `Pick Split Plane / Sketch` rõ ràng).
- **B. `Move / Copy Body` ([w3-07-move-body-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-07-move-body-live.png)):**
  - *Lỗ hổng công thái học lớn:*
    1. **Hoàn toàn KHÔNG có `3D Triad` (3 mũi tên tịnh tiến + 3 vòng cung xoay trực tiếp tại tâm khối COM)** — bắt người dùng nhẩm và gõ mò 6 ô số `Move X/Y/Z`, `Rotate X/Y/Z`!
    2. **Thiếu tính năng `Copy` (Nhân bản khi di chuyển):** Trong SOLIDWORKS lệnh tên là **`Move/Copy Bodies`** (tích `[✓] Copy` + số bản sao `N` để vừa dịch chuyển vừa giữ nguyên khối gốc), hiện `TransformBodyFeature` chỉ di chuyển mất khối gốc!
    3. **Thiếu chế độ `Point-to-Point` & `Mate / Plane-Align` trên UI:** Khi nhập 1 con bu-lông / bản lề / tai kéo `STEP` từ thư viện ngoài (`Import STEP`), người thợ cần click **"Tâm lỗ bản lề → Tâm lỗ pát"** hoặc **"Mặt đáy bản lề → Mặt pát"** để lắp khít ngay lập tức, thay vì tự tính góc Euler `rx, ry, rz` quanh gốc `(0,0,0)`!
- **6. Vòng đời Edit & Undo:** Cả hai đều là Feature tham số có đầy đủ Undo/Redo, `.tcproj` v2 round-trip, và `Edit Feature`.
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Học **Shapr3D + Fusion 360 Move/Copy**: Gắn **3D Gizmo Triad (XYZ Arrows + 3 Arc Rings + Pivot Ball có thể dời tâm xoay tới bất kỳ đỉnh/tâm lỗ nào!)**, thêm `[✓] Create Copy`, và thêm tab **`Point-to-Point / Mate Align`** (2 click lắp khít chi tiết `Import STEP` lên mặt pát hoặc lên lỗ!).

---

#### `W3-M08` — Combine Bodies (`Boolean Add / Subtract / Common`)
- **Đánh giá hiện tại:** ❌ **MISSING TRÊN DESKTOP UI** *(Dù lõi OCCT `BooleanFeature` đã có sẵn 100% trong `TubeCAD.Model`!)*
- **Vị trí code:** [BooleanFeature.h](../../../libs/TubeCAD.Model/include/TubeCAD/Model/Features/BooleanFeature.h#L14-L83), [BooleanFeature.cpp](../../../libs/TubeCAD.Model/src/Features/BooleanFeature.cpp#L33-L145), [FusionRibbonSpecs.h](../../../src/app/FusionRibbonSpecs.h#L60-L80).
- **1–5. Thực trạng kiểm toán:**
  - Kiểm tra toàn bộ `FusionRibbonSpecs.h`, `SolidToolController.cpp`, và `[S] Shortcut Bar` ([w3-05-pattern3d-mirror-live.png](../../../debug_output/wave3-sw-audit-20261203/w3-05-pattern3d-mirror-live.png)): **hoàn toàn KHÔNG có lệnh `Combine` trên giao diện Desktop `TubeCAD.exe`!**
  - Trong khi đó, ở tầng Model (`BooleanFeature.cpp`), cả 3 phép toán **`Union` (`Add`), `Cut` (`Subtract`), `Intersection` (`Common`)** cùng lan truyền `FeatureShapeHistory` **ĐÃ ĐƯỢC VIẾT SẴN** (hiện chỉ mới được gọi ngầm bên trong `Sweep/Loft Cut` và di sản `FeaturePropertyPanel`)!
  - **Tại sao `Combine` là lệnh sống còn 90% hằng ngày cho Multi-Body & TubeCAD?**
    1. Gộp 2–3 tấm pát rời (`Extrude` + `Mirror` + `Imported Hardware Boss`) thành 1 khối đúc/hàn duy nhất (`Add`).
    2. Dùng chính **1 cây ống `Roll Cage Tube` hoặc 1 chi tiết `Import STEP` làm dao cắt (`Subtract` + `Keep Tool Body`)** để khoét rãnh yên ngựa ôm khít tuyệt đối lên tấm pát gá!
    3. Lấy phần giao (`Common`) giữa 2 hình chiếu vuông góc để dựng nhanh tai gá 3D phức tạp (kỹ thuật kinh điển của cao thủ SOLIDWORKS).
- **6–7. Thiết kế mục tiêu (Onshape Boolean + SOLIDWORKS Combine):**
  - Tạo mới `CombineBodiesTool` (`part.combine`) gắn lên nhóm `Modify` của Ribbon UI v2.1 & `[S] Shortcut Bar`:
    - Toggle 3 chế độ: **`Add (Union)` | `Subtract (Cut)` | `Common (Intersect)`**.
    - `Main Body` (`1` chip) + **`Tool Bodies` (`1..N` chips — chấp nhận cả `Solid Bodies` LẪN `Roll Cage Tubes`!)**.
    - Checkbox cực tiện lấy từ **Onshape / Fusion 360** (mà SOLIDWORKS gốc thiếu!): **`[✓] Keep Tool Bodies`** (cắt khoét xong vẫn giữ nguyên cây ống khung xe không bị biến mất!).
    - Preview phân màu rõ: khối chính xanh nhạt, dao cắt đỏ mờ (`Subtract`) hoặc tím/xanh ngọc (`Common`), kèm đầy đủ Undo/Redo + `Edit Feature` + `.tcproj` v2!

---

### Nhóm B — Evaluate & Parametric History (`W3-E01..W3-E03`)

---

#### `W3-E01` — Measure 3D (Thước đo kiểm tra kỹ thuật)
- **Đánh giá hiện tại:** 🚨 **CRITICAL GAP** *(Mù 100% đối với các khối 3D B-Rep CAD & ống Roll Cage — chỉ đo được điểm thô trên lưới STL!)*
- **Vị trí code:** [ScanMeasureTool.cpp](../../../libs/TubeCAD.App/tools/scan/ScanMeasureTool.cpp#L13-L132), [ScanPrepController.cpp](../../../src/app/ScanPrepController.cpp#L384-L390), [MainWindowWorkbenchWiring.cpp](../../../src/app/MainWindowWorkbenchWiring.cpp#L507-L509).
- **1–4. Bằng chứng Code & Computer Use sống ([w3-11-live-solid-measure-blind.png](../../../debug_output/wave3-sw-audit-20261203/w3-11-live-solid-measure-blind.png)):**
  - Nút `Measure` trên thanh HUD trên cùng gọi `scan.measure` (`MainWindowWorkbenchWiring.cpp:508`).
  - Trong `ScanPrepController.cpp:386`:
    `if (!hasActiveTool() || !m_state || !m_state->hasRawMesh()) return;`
  - **Hậu quả thực tế đã chứng minh sống ở `w3-11`:** Khi thiết kế pát 3D `Extrude5` (chưa nạp STL, hoặc kể cả đã nạp STL), click vào mặt, cạnh, đỉnh hay lỗ của khối 3D CAD **bị bỏ qua hoàn toàn (`0 selected`)**!
  - Kể cả khi đo trên STL, `Measure3DTool` chỉ chấm điểm tam giác thô — **thiếu toàn bộ năng lực `Measure` 90% hằng ngày của SOLIDWORKS:**
    1. Click **1 Cạnh thẳng** → báo ngay `Length`!
    2. Click **1 Cạnh tròn / Mặt trụ / Lỗ** → báo ngay **`Diameter Ø` & `Radius R`** + tọa độ tâm!
    3. Click **2 Lỗ / 2 Mặt trụ / 2 Ống** → báo ngay khoảng cách **`Center-to-Center`**, **`Min Distance` (khe hở thực)**, và **`Max Distance`**!
    4. Click **2 Mặt phẳng** → báo khoảng cách vuông góc (nếu song song) hoặc **Góc nghiêng `Angle (°)`** (nếu không song song)!
    5. Click **1 Mặt B-Rep CAD + 1 vùng Lưới STL Scan** → báo khe hở ngắn nhất giữa pát vừa vẽ và khung xe scan thực tế!
    6. **Hiển thị trực quan trên 3D Viewport:** Chưa vẽ đường gióng kích thước 3D kèm **3 thành phần màu chuẩn SOLIDWORKS (`ΔX` Đỏ, `ΔY` Xanh lá, `ΔZ` Xanh dương, tổng `Dist` Đen/Trắng)** ngay giữa 2 điểm đo!
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD — Học Onshape Instant HUD Measure):**
  - (a) Xây dựng **`UniversalCadAndScanMeasureTool`** dùng chung `BRepExtrema_DistShapeShape` (cho Face/Edge/Vertex/Tube B-Rep) + `ScanBvh` (cho STL Mesh) + vẽ thước 3D `d + ΔX/ΔY/ΔZ` trực tiếp trên viewport + nút `Copy` từng con số;
  - (b) **Tuyệt chiêu vượt SOLIDWORKS từ Onshape:** Ngay cả khi **KHÔNG bật lệnh `Measure`**, hễ người dùng click chọn 1 cạnh (hoặc `Ctrl+Click` 2 mặt / 2 lỗ / 2 cạnh) ngoài viewport, góc phải thanh **Status Bar dưới đáy hiện ngay tức khắc**: `Length: 85.0 mm` hoặc `Ø10.5 mm` hoặc `Center Dist: 120.0 mm | Min Gap: 4.2 mm` — tiết kiệm hàng trăm lần mở hộp thoại mỗi ngày!

---

#### `W3-E02` — Mass Properties & 3D Center of Mass (Khối lượng, Thể tích & Trọng tâm)
- **Đánh giá hiện tại:** ✅ **GOOD** *(chính xác, thực dụng, loại trừ sạch lưới STL; chỉ cần thêm chọn lẻ từng Body)*
- **Vị trí code:** [MassPropertiesCalculator.h](../../../libs/TubeCAD.Model/include/TubeCAD/Model/Core/MassPropertiesCalculator.h#L15-L62), [CadEvaluateAndSketchPlaneController.cpp](../../../src/app/CadEvaluateAndSketchPlaneController.cpp#L169-L183), [CadEvaluateAndSketchPlaneController.cpp](../../../src/app/CadEvaluateAndSketchPlaneController.cpp#L224-L257).
- **1–6. Đánh giá 7 Điểm ([w3-12-live-solid-mass-com-and-tree.png](../../../debug_output/wave3-sw-audit-20261203/w3-12-live-solid-mass-com-and-tree.png)):**
  - *Điểm mạnh xuất sắc:* Nút `Mass` ngay trên HUD 1 chạm; có sẵn 5 vật liệu xưởng thực chiến (`1020 Steel`, `4130 CrMo` chuẩn xe đua/roll-cage!, `304 SS`, `6061-T6 Al`, `PETG/PLA` in 3D gá thử + `Custom`); tùy chọn cộng/trừ `Include Roll Cage Tubes`; tự động loại trừ lưới `STL Scan` tham chiếu để không làm sai lệch cân nặng; vẽ **quả cầu + tâm chữ thập 3D `COM`** ngay trong không gian 3D (`w3-12`); tính đủ `Mass (kg/g)`, `Volume (cm³)`, `Surface Area (mm²)`, `COM (X,Y,Z)`, `Principal Moments of Inertia`, và copy báo cáo sạch vào Clipboard khi nhấn `OK`!
  - *Điểm thiếu nhỏ so với SOLIDWORKS:* Hiện luôn cộng gộp **tất cả** Active Solid Bodies trong tài liệu (`computeForDocument`) — **chưa cho click chọn riêng 1 hoặc vài Body lẻ** (ví dụ muốn cân riêng 1 chiếc pát tai treo trong file có 6 pát mà không phải ẩn/suppress 5 pát kia; trong khi hàm lõi `MassPropertiesCalculator::computeForShapes()` ĐÃ hỗ trợ truyền danh sách shape tùy ý!).
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Thêm ô `Selected Bodies (Empty = All Active)` (`Selection Chips` — nếu người dùng đang pre-select 1 Body rồi bấm `Mass` thì tự cân riêng Body đó!), thêm 3 mũi tên trục quán tính chính `(Ix, Iy, Iz)` mảnh tại `COM`, và tùy chọn ghim `Keep COM Marker Visible` để canh cân bằng trọng tâm khung xe.

---

#### `W3-E03` — Parametric Edit, Rollback, Suppress, Parent/Child & `What's Wrong`
- **Đánh giá hiện tại:** ✅ **GOOD** *(hệ thống lịch sử tham số bên dưới rất đầy đủ & chắc chắn; điểm nghẽn duy nhất là bố cục UI chia đôi Tree vs Timeline đáy — đã được giải quyết trong `SPEC_DESKTOP_UI_V2.md`)*
- **Vị trí code:** [ParametricHistoryController.cpp](../../../src/app/ParametricHistoryController.cpp#L61-L534), [ParametricFeatureEditOps.cpp](../../../src/app/ParametricFeatureEditOps.cpp#L83-L480).
- **1–6. Đánh giá 7 Điểm ([w3-12-live-solid-mass-com-and-tree.png](../../../debug_output/wave3-sw-audit-20261203/w3-12-live-solid-mass-com-and-tree.png)):**
  - *Năng lực lõi rất ấn tượng:*
    1. **In-Place `Edit Feature…` cho đủ 15 loại feature** bằng Double-Click hoặc RMB trên Tree/Timeline/Browser/Breadcrumb, làm mờ khối hiện tại (`opacity 0.24`), dựng live preview + đồng bộ kéo `Instant3D` + đếm rõ số feature con sẽ tự tính lại (`Editing #id · N downstream child feature(s) will auto-recompute`).
    2. **`Edit Sketch Plane…` (`Reattach & Rebuild`):** Đổi mặt phẳng hoặc gắn lại lên mặt phẳng khối 3D phía trước bằng `TopoRef` v2 (tự lọc bỏ các khối con phía sau để chống vòng lặp phụ thuộc!), có Undo/Redo hoàn chỉnh (`lines 134-238`).
    3. **`Rollback Bar` kéo thả chuột** + `Rollback to Here` / `Roll to End` (tạo feature mới khi đang Rollback sẽ chèn đúng vào vị trí lịch sử đó như SOLIDWORKS!).
    4. **`Suppress / Unsuppress`** và **`Delete…`** (cảnh báo trước số feature con phụ thuộc bị xóa theo, bọc trong `CadTransaction` Undo/Redo nguyên tử).
    5. **`Parent / Child` Dependency Highlighting** khi click chọn feature trên Tree (`lines 80-85`) + hộp thoại chẩn đoán **`What's Wrong…`** có nút sửa nhanh 1-click **`Remove Conflicting Constraint #id`** / **`Edit / Re-pick…`** / **`Suppress`** (`lines 353-419`)!
  - *Các điểm lệch công thái học cần hoàn thiện khi lên UI v2.1:*
    1. **Phân mảnh 2 nơi (`Feature Tree` trái vs `Timeline` ngang dưới đáy, `w3-12`):** Người dùng quen SOLIDWORKS luôn tìm thanh **Vertical Rollback Bar màu vàng/cam nằm ngay dưới chân cây thiết kế bên trái**, và muốn thấy **Sketch con nằm lồng bên dưới dấu mũi tên `▸` của Feature tiêu thụ nó** (`▸ Boss-Extrude1 → Sketch4`) thay vì tách rời thành 2 thư mục `Sketches` và `Features` phẳng như hiện tại!
    2. **Chưa hỗ trợ `F2` / Double-Click chậm để đổi tên (`Rename`)** trực tiếp từng Feature/Sketch/Body (`Boss-Extrude1` → `Rear_Shock_Mount`) ngay trên cây trái.
    3. **Chưa hỗ trợ kéo-thả sắp xếp lại thứ tự Feature (`Reorder Features`)** trên cây và thao tác kéo `Rollback Bar` hiện chưa ghi vào `QUndoStack`.
- **7. Nâng cấp vượt SOLIDWORKS (Modern CAD):**
  - Thực thi đúng kiến trúc **`DualZoneSidebarPanel`** đã chốt trong [SPEC_DESKTOP_UI_V2.md](specs/SPEC_DESKTOP_UI_V2.md): hợp nhất về **1 Cây Lịch sử Tham số chuẩn SOLIDWORKS ở nửa trên bên trái** (lồng `▸ Feature → Sketch`, có huy hiệu trạng thái `(-)`, `⚠`, kèm **Thanh Rollback Bar kéo dọc ngay chân cây** và ô lọc nhanh `:error`, `:sketch`, tên lệnh kiểu Onshape) + danh sách `Scans / Solid Bodies / Tube Cut-List` ở nửa dưới!

---

## 3. Backlog Nâng cấp Ưu tiên Cụm 3 (Sẽ hợp nhất vào `SPEC_DESKTOP_UI_V2.md`)

### 🔴 P0 — Bắt buộc thực hiện (Lấp khoảng trống Multi-Body, Measure CAD & lỗi Pattern tâm `(0,0,0)`)
1. **Mở khóa lệnh `Combine Bodies` (`Add / Subtract / Common` + `Keep Tool Bodies`) lên Ribbon UI v2.1 (`W3-M08`):** Dựng `CombineBodiesTool` trên nền `BooleanFeature` có sẵn, cho phép chọn nhiều `Tool Bodies` (bao gồm cả **ống `Roll Cage Tube` làm dao khoét yên ngựa lên pát gá**!) kèm checkbox `[✓] Keep Tool Bodies`.
2. **Nâng cấp `Measure 3D` toàn năng cho cả B-Rep CAD ↔ STL Scan + Onshape Instant Status Measure (`W3-E01`):** Xóa bỏ rào cản `if (!hasRawMesh()) return;` trong `ScanPrepController`; đo trực tiếp `Edge Length`, `Hole/Cylinder Ø`, `Center-to-Center`, `Min/Max Clearance` (giữa pát B-Rep, ống, và lưới STL), `Face-to-Face Angle/Distance`, vẽ đường gióng màu `ΔX/ΔY/ΔZ` trên 3D viewport + hiển thị số đo tức thì dưới góc phải Status Bar ngay khi chọn hình học!
3. **Sửa lỗi gốc xoay `(0,0,0)` của `Circular Pattern`, tách `Mirror 3D` riêng & bổ sung `Pattern Features` (`W3-M05`, `W3-M06`):**
   - Cho phép click bất kỳ **Mặt trụ / Cạnh tròn / Cạnh thẳng / Datum Axis** làm trục xoay thực tế (`axisOrigin + axisDir`) cho `Circular Pattern` và hướng cho `Linear Pattern`.
   - Tách `Mirror 3D` thành lệnh độc lập sạch gọn (ẩn `Count`), bổ sung `Scope: [Features | Bodies]` (để nhân bản/đối xứng riêng lỗ `Hole Wizard`, rãnh `Cut`, gân `Rib` trên cùng 1 tấm pát!) và chấm click `Instances to Skip` trên 3D.
4. **Bổ sung `Angle × Distance` cho `Chamfer 3D` (`W3-M02`) & Mở khóa `Cylindrical Face Offset` cho `Offset Face` (`W3-M04`):**
   - Thêm chế độ vát mép chuẩn cơ khí hàn `Distance × Angle (D × α°)` + sửa hướng mũi tên `⇄ Flip` theo vector setback thực.
   - Cho phép `Offset Face` nong/thu trực tiếp mặt trụ lỗ tròn (`GeomAbs_Cylinder`) và chọn nhiều mặt cùng lúc, ẩn con số nội bộ `Face Index` / `Open Face (-1 Auto)`.

### 🟡 P1 — Nâng cấp công thái học Modern CAD & Cây Thiết kế Hợp nhất
5. **Hợp nhất Cây Thiết kế `DualZoneSidebarPanel` chuẩn SOLIDWORKS × Onshape (`W3-E03`):** Lồng Sketch con dưới Feature cha (`▸ Extrude5 → Sketch4`), đưa thanh `Rollback Bar` kéo dọc về ngay chân cây lịch sử bên trái, hỗ trợ `F2` Rename trực tiếp & tìm kiếm lọc nhanh trên cây.
6. **Gắn `3D Triad Gizmo` + `[✓] Copy` + `Point-to-Point / Mate Align` cho `Move / Copy Body` (`W3-M07`):** Kéo/xoay trực tiếp khối 3D hoặc chi tiết `Import STEP` bằng 3 mũi tên + 3 vòng xoay trên màn hình thay vì gõ mò 6 ô tọa độ.
7. **Nâng cấp `Fillet`, `Chamfer` & `Shell` với `Selection Chips` + Chọn `Face Loop` (`W3-M01..M03`):** Click 1 mặt phẳng để bo/vát toàn bộ vòng cạnh của mặt; hiện danh sách Chip xóa lẻ từng cạnh/mặt; chuẩn hóa `Shell` `0 faces picked = Hollow Cavity` (tô hồng mặt chọn bóc) + bổ sung `Full Round Fillet` (3 mặt).
8. **Chọn lẻ từng Body trong `Mass Properties` (`W3-E02`):** Cho phép click 1 hoặc vài Body cụ thể để cân riêng khối lượng và xem `COM` từng chi tiết trong môi trường Multi-Body.

### 🟢 P2 — Tinh chỉnh nâng cao
9. **`Split Body` bằng `2D Sketch` + bảng chọn `Consume Cut Bodies` (`W3-M07`), `Linear Pattern Direction 2` (`W3-M05`), `Move Face: Translate & Rotate` (`W3-M04`), `Shell Multi-Thickness` (`W3-M03`), và kéo-thả `Reorder Features` trên cây lịch sử (`W3-E03`).**
