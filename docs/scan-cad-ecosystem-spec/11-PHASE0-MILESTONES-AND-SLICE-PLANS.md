# 11 — Bản Đồ Milestones & Kế Hoạch Vertical Slices Chi Tiết cho Phase 0 (`M0-01` → `M0-06`)

- **Ngày lập:** 2026-11-24
- **Phiên bản:** `1.0 — Phase 0 Detailed Execution Slices & Phase 1..5 Milestone Ledger`
- **Tài liệu gốc:** [07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md](07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md) | [08-MASTER-ROADMAP.md](08-MASTER-ROADMAP.md) | [09-INTERACTION-AND-STATE-MACHINE-SPEC.md](09-INTERACTION-AND-STATE-MACHINE-SPEC.md) | [10-GEOMETRY-AND-MATH-ALGORITHMS-SPEC.md](10-GEOMETRY-AND-MATH-ALGORITHMS-SPEC.md)
- **Mục đích:** Bóc tách chi tiết từng lát cắt thực thi (**Vertical Slices**) của **Phase 0 (`M0-01` → `M0-06`)** ở mức file, interface, bài kiểm thử `Headless TDD (RED → GREEN)` và mục tiêu hạ trần nợ kỹ thuật (`guardrails_baseline.json`), kèm khung tổng hợp `23` Milestones cho `Phase 1 → Phase 5` (chi tiết mức file của Phase 1 chỉ bung ra sau khi đóng Gate Phase 0 để tránh tài liệu lỗi thời).

---

## 1. Quy Ước Thực Thi Bắt Buộc Cho Mọi Milestone

Mọi lát cắt bên dưới khi bước vào code C++ đều tự động kích hoạt bộ 3 Workspace Skills trong `.agents/skills/` (`tubecad-feature-slice`, `tubecad-architecture-guard`, `tubecad-occt-vtk-handbook`):

1. **Nguyên tắc `RED → GREEN → GUARDRAILS`:** Không viết logic mới trước khi viết bài CTest định lượng thất bại (`RED`); không báo hoàn thành trước khi build Release (`out/vscode-build`, native x64 CMake) + chạy full `ctest -C Release --output-on-failure` (bao gồm **`ArchitectureGuardrailsTest`**) xanh `100%`.
2. **Kích thước file & Chống phình nợ:** Mọi file `.cpp` mới `≤ 550` dòng, `.h` mới `≤ 220` dòng; mỗi lát cắt có hạ được số dòng của file cũ bắt buộc **hạ ngay con số trần trong `guardrails_baseline.json`**.
3. **Tách bạch hai tầng nghiệm thu:** Luôn ghi riêng **Headless Core PASS** (chứng minh bằng CTest tự động) và **GUI Runtime PASS** (chứng minh bằng chạy thực tế `out/vscode-build/bin/Release/TubeCAD.exe`).

---

## 2. Chi Tiết 6 Vertical Slices của Phase 0 (`Gate G0 Foundation`)

### Milestone `M0-01` — Hợp Nhất Thư Viện Lõi Tĩnh `TubeCAD.LegacyCore` (`Strangler Chặng B1`)

- **Phụ thuộc:** Không (điểm khởi đầu sạch, `36/36` CTest xanh).
- **Mục tiêu:** Chấm dứt việc `CMakeLists.txt` và `tests/CMakeLists.txt` biên dịch lặp lại ~35 file `src/core/{tube,occt,datum,export,import}` giữa `TubeCAD.exe`, `tubecad_worker.exe` và hơn 20 test executables; đồng thời gỡ phụ thuộc VTK thừa đầu tiên khỏi `src/core/`.
- **Phạm vi file cụ thể:**
  - *Sửa nhỏ:* `src/core/tube/CenterlinePoint.h` (định nghĩa `using MeshCellId = int64_t;`, bỏ `#include <vtkType.h>`) **và đồng bộ** `src/core/tube/TubeCenterline.{h,cpp}` (`addAnchorPoint(..., MeshCellId cellId, ...)` — tương thích nhị phân 100% với `vtkIdType` trên Windows x64) → xóa `CenterlinePoint.h` khỏi `legacyCoreVtkAllowlist`.
  - *Tạo mới:* Thư viện tĩnh `TubeCAD.LegacyCore` trong `CMakeLists.txt` đóng gói toàn bộ `src/core/{tube,occt,datum,export,import}` (đã xác nhận `0` cross-includes ra ngoài `core/`, `0` `QtWidgets`, `0` `VTK`; chỉ giữ `Qt6::Gui` cho nhánh legacy `StepOnlyTubeUnfolder` dùng `QPainterPath/QPolygonF`).
  - *Cập nhật:* `CMakeLists.txt` (`TubeCAD` & `tubecad_worker` link `TubeCAD.LegacyCore`) và `tests/CMakeLists.txt` (các unit test link `TubeCAD.LegacyCore` thay vì liệt kê lặp lại `.cpp`).
  - *Hạ baseline:* Cập nhật `.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json`: giảm `legacyCoreVtkAllowlist` từ **`7` → `6`**.
- **Nghiệm thu (Acceptance):**
  - Clean incremental configure & Release build exit `0`; số lượng binaries & `107` deployed DLLs giữ nguyên không xung đột (`test_runtime_conflicts.cmake` `4/4` PASS).
  - `tubecad_worker.exe --help` exit `0`; full CTest **`36/36` PASS** (bao gồm `ArchitectureGuardrailsTest` với `legacyCoreVtkAllowlist = 6`).
  - Không thay đổi bất kỳ hành vi hình học hay UI nào.

---

### Milestone `M0-02` — Khung `CommandRegistry`, `IInteractiveTool`, `PropertySchema`, `FloatingCommandCard` & `SelectionArbitrator`

- **Phụ thuộc:** `M0-01`.
- **Map Checklist IDs / Spec:** `F09`, `F10`; Spec `07 §3`, Spec `09 §2–§4`.
- **Mục tiêu:** Xây xong bộ xương Tầng 3 + Tầng 4 để toàn bộ 48 functions về sau cắm vào theo mẫu plug-and-play mà không chạm vào `MainWindow.cpp`, **đồng thời tránh tạo song song 2 bộ interface** với các file thử nghiệm cũ trong `libs/TubeCAD.{Viewer,UI,App}` (hiện chưa link vào `TubeCAD.exe`).
- **Quyết định chống trùng lặp CMake/Interface (rút từ audit mã nguồn thật):**
  - Hợp nhất/thay thế hẳn `ICommand`/`CommandManager` cũ trong `libs/TubeCAD.App` bằng cặp rõ nghĩa: `QUndoCommand` (giao dịch Undo/Redo) + `IInteractiveTool / CommandRegistry / InteractionCoordinator` (máy trạng thái tương tác).
  - Thay `SelectionManager` cũ trong `libs/TubeCAD.Viewer` bằng `SelectionArbitrator` 5 tầng (không giữ 2 bộ chọn song song).
  - Bỏ `libs/TubeCAD.App/src/MainWindow.cpp` cũ chưa dùng khỏi target khi bắt đầu link `TubeCAD.UI` + `TubeCAD.App` vào `TubeCAD.exe` ở `M0-03`, tránh kéo theo bản `MainWindow` thứ hai.
- **Phạm vi file cụ thể (tất cả file mới `< 400` dòng `.cpp` / `< 200` dòng `.h`):**
  - *Tầng 4 — Hợp đồng lệnh & Máy trạng thái (`libs/TubeCAD.App`):*
    - `include/TubeCAD/App/Commands/PropertySchema.h` + `src/Commands/PropertySchema.cpp` (`PickSlotField` có `autoAdvance`, `NumericExprField` parse phép tính `+ - * /` và đơn vị `mm/in`, `SegmentedToggleField`, `CheckboxField`, `SliderField`, `LiveMetricBanner`).
    - `include/TubeCAD/App/Commands/IInteractiveTool.h` & `CommandDescriptor.h` (chu trình 4 nhịp `onActivate → onEntityPicked / onPropertyChanged → validate → commit / onCancel`).
    - `include/TubeCAD/App/Commands/CommandRegistry.h` + `src/Commands/CommandRegistry.cpp`.
    - `include/TubeCAD/App/Commands/InteractionCoordinator.h` + `src/Commands/InteractionCoordinator.cpp` (máy trạng thái `Idle3D ↔ ToolActive ↔ SketchEdit2D ↔ FabricateCAM`, tích hợp `QUndoStack`).
  - *Tầng 4 — Tự sinh hộp thoại Fusion (`libs/TubeCAD.UI`):*
    - `include/TubeCAD/UI/Widgets/FloatingCommandCard.h` + `src/Widgets/FloatingCommandCard.cpp` (tự render Qt6 controls từ `PropertySchema`, nút `OK (Enter)` / `Cancel (Esc)`, banner cảnh báo đỏ/vàng).
    - `include/TubeCAD/UI/Widgets/OnCanvasMiniBar.h` + `src/Widgets/OnCanvasMiniBar.cpp` (thanh nổi ngữ cảnh kiểu Shapr3D).
  - *Tầng 3 — Bộ phân giải bắt điểm 5 tầng (`libs/TubeCAD.Viewer`):*
    - `include/TubeCAD/Viewer/SelectionArbitrator.h` + `src/SelectionArbitrator.cpp` (`SelectionMask`, xếp hạng 5 tầng `Gizmo > Vertex > Edge/Axis > Face/Plane/Tube > STL`, cờ `stlLocked`, danh sách `Select Other`).
- **Headless TDD (`RED → GREEN`):**
  - *Tạo mới:* `tests/Unit/test_command_registry_and_fsm.cpp` kiểm chứng:
    1. Đăng ký và truy vấn lệnh theo `WorkflowTab` + `id` duy nhất (chặn trùng ID).
    2. Chuyển trạng thái `Idle3D → ToolPicking → PreviewReady → Committing → Idle3D` và `Continuous Repeat Mode`; `Esc` gọi `onCancel()` giải phóng preview.
    3. `NumericExprParser`: `"48.3/2 + 1.5"` → `25.65 ± 1e-6`; `"2 in"` → `50.8 ± 1e-6`; biểu thức lỗi trả `std::nullopt` không crash.
    4. `SelectionArbitrator`: khi 5 đối tượng cùng nằm trên tia trong bán kính `10 px`, chọn đúng thứ tự ưu tiên; khi `stlLocked == true`, Tầng 5 bị lọc bỏ hoàn toàn.
- **Nghiệm thu:** `37/37` CTest PASS + `ArchitectureGuardrailsTest` PASS (`0` thay đổi vào `MainWindow.cpp`).

---

### Milestone `M0-03` — Khung Cửa Sổ 5 Vùng Fusion 360 (`Photo Booth` + `Dark Sky` + SVG HIG Icons) & Bóc Vỏ `MainWindow` Đợt 1

- **Phụ thuộc:** `M0-02`.
- **Map Spec / Decision:** `DEC-SC-019`, Spec `06`, Spec `09 §1`.
- **Mục tiêu:** Chuyển giao diện `TubeCAD.exe` sang bố cục 5 vùng chuẩn **Autodesk Fusion 360** đã duyệt, giữ toàn bộ tính năng đang hoạt động (`STL Load`, `Datum`, `Sketch`, `Roll Cage`, `Tube Builder`, `STEP Export`) và bắt đầu hạ mạnh kích thước God Class `src/app/MainWindow.cpp`.
- **Phạm vi file cụ thể:**
  - *Tài nguyên giao diện (`resources/`):*
    - `resources/themes/fusion_photo_booth.qss` (tông sáng mặc định) & `resources/themes/fusion_dark_sky.qss` (tông tối).
    - `resources/icons/fusion/*.svg` (icon vector HIG theo đúng 4 nhóm màu: Solid `#0696D7`, Construct `#F59E0B`, Mesh `#9B6EF3`, Sketch `#38AB49`).
    - `resources/tubecad_fusion.qrc` (đăng ký vào `TubeCAD.UI`).
  - *Các thành phần 5-Zone Shell (`libs/TubeCAD.UI/include|src/Shell/`):*
    - `ThemeManager.{h,cpp}` (chuyển nóng `Photo Booth` ↔ `Dark Sky`).
    - `WorkflowRibbonBar.{h,cpp}` (Vùng 1: `Workspace Switcher DESIGN / FABRICATE`, 5 Workflow Tabs đọc từ `CommandRegistry`, Tab ngữ cảnh `[SKETCH 2D]` + nút `Finish Sketch`).
    - `SceneBrowserPanel.{h,cpp}` (Vùng 2: 1 cây thống nhất quản lý `Scans / Datums / Sketches / Bodies / Tubes` kèm nút mắt `👁` & khóa `🔒`).
    - `ViewportHudOverlay.{h,cpp}` (Vùng 3 đỉnh: thanh nổi bán trong suốt cho `STL Opacity %`, `Lock STL`, `Crop Box`, `Live Slice`, `Auto-Clip`, `Measure`).
    - `ParametricTimelineBar.{h,cpp}` (Vùng 5: dải icon lịch sử ngang + thanh nhắc thao tác `Prompt Bar` + trạng thái DFM).
  - *Strangler Fig trên `src/app/MainWindow.cpp`:* Tách mã dựng menu/toolbar/dock cũ sang 5 thành phần Shell mới và nối các chức năng hiện hữu qua `CommandRegistry` → **hạ trần `MainWindow.cpp` trong `guardrails_baseline.json` từ `3,866` xuống `< 2,200` dòng**!
- **TDD + GUI Verification (Tách biệt rõ):**
  - *Core/UI Widget Test (`tests/Unit/test_fusion_shell_widgets.cpp`):* Dựng `WorkflowRibbonBar`, `ViewportHudOverlay`, `ParametricTimelineBar`, `ThemeManager` trong `QApplication` offscreen; xác minh chuyển 2 theme không lỗi QSS, Tab ngữ cảnh `[SKETCH 2D]` ẩn/hiện đúng trạng thái `InteractionCoordinator`, và không có nút stub rỗng.
  - *GUI Runtime Check (Manual trên `out/vscode-build/bin/Release/TubeCAD.exe`):* Mở app trực tiếp trên màn hình Windows, kiểm tra đủ 5 vùng Fusion 360, đổi sáng/tối, bấm các công cụ cũ không vỡ, đóng cửa sổ bình thường.

---

### Milestone `M0-04` — Sửa 2 Lỗi P0 Hình Học: Hệ Trục Sketch 3D (`SC-G0-02`) & Tách `Raw STL` vs `Display LOD` (`SC-G0-03`)

- **Phụ thuộc:** `M0-03`.
- **Map Checklist IDs / Functions:** `F02`, `F03`, `F04`; Function `(08)` HUD STL; Spec `10 §1.1 & §2.1`.
- **Mục tiêu:** Vá dứt điểm 2 lỗi lõi P0 nguy hiểm nhất của repo cũ: (1) Sketch 2D bị dính cứng mặt phẳng `Z = 0` và (2) `StlLoader` trộn/timeout khi decimate `PG1_aligned.stl` (`7.3M` tam giác).
- **Phạm vi file cụ thể:**
  - *Phần A — Hệ trục Sketch 3D (`SC-G0-02`):*
    - `libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Plane.h`: **sửa bug thật tại dòng `42–48`** (`Plane::project()` đang dùng `m_pln.Distance()` không dấu nên đẩy điểm phía âm ra xa gấp đôi `-2d` → đổi sang khoảng cách có dấu `gp_Vec(Location, p).Dot(Normal)`), đồng thời bổ sung chuẩn hóa trực chuẩn `toWorld3D(u, v)` / `toLocal2D(p3d)` / `toOcctAx2()`.
    - `libs/TubeCAD.Model/src/Sketch/Sketch.cpp` (`toWire()`, `toFace()`, tạo `gp_Circ`/`gp_Lin`/`gp_Pnt` luôn đi qua `m_plane.toWorld3D()`, không bao giờ hardcode `Z = 0`).
    - `src/viewer/SketchVisualizer.cpp` & `src/viewer/SketchInteractorStyle.cpp` (hiển thị và bắt điểm chuột theo giao tia với mặt phẳng `m_plane` tổng quát).
  - *Phần B — `ImmutableRawMesh` vs Fast `DisplayLodMesh` (`SC-G0-03`):*
    - Tạo thư viện Tầng 1 **`libs/TubeCAD.Scan/`** (`CMakeLists.txt`, `0%` VTK, `0%` QtWidgets):
      - `include/TubeCAD/Scan/ImmutableRawMesh.h` + `src/ImmutableRawMesh.cpp` (đọc binary/ASCII STL cực nhanh bằng C++ thuần vào mảng phẳng `vertices + indices + faceNormals`, tính `BBox`, bất biến sau khi nạp).
      - `include/TubeCAD/Scan/GridLodBuilder.h` + `src/GridLodBuilder.cpp` (**Spatial Grid Vertex Clustering** tạo bản rút gọn hiển thị ~300k–500k tam giác trong `< 2–3s` trên 7.3M tam giác, không bao giờ chạm dữ liệu gốc).
    - Cập nhật `src/core/stl/StlLoader.{h,cpp}` dùng `ImmutableRawMesh` + `GridLodBuilder` làm backend nạp nhanh, nối thanh trượt `STL Opacity %` và nút `Lock STL` trên `ViewportHudOverlay` (`(08)`).
- **Headless TDD (`RED → GREEN`):**
  - *`tests/Unit/test_sketch_3d_plane_frame.cpp`:*
    - RED tái hiện đồng thời bug `Plane::project()` cho điểm nằm phía âm của mặt phẳng (`-2d` error) và lỗi `Z=0` trên mặt phẳng `XZ`, mặt phẳng `Offset Z=+25 mm` và mặt phẳng nghiêng `37°` quanh trục `(1, 1, 0)`.
    - GREEN xác nhận mọi đỉnh `TopoDS_Wire` / `TopoDS_Face` nằm đúng trên mặt phẳng nguồn với khoảng cách trực giao `≤ 1e-6 mm`, chiều dài cạnh & diện tích tròn bảo toàn `≤ 1e-5 mm`, và `SolveSpace` giải đúng ràng buộc 2D trên mặt nghiêng.
  - *`tests/Unit/test_scan_raw_vs_lod_isolation.cpp`:*
    - Kiểm chứng đọc synthetic STL + tách `ImmutableRawMesh` vs `DisplayLodMesh`: số tam giác & tọa độ `Raw` bất biến `100%` khi tạo LOD giảm `90%`; đo thời gian đọc + tạo LOD trên synthetic mesh `500k` tam giác `< 0.5s`; tùy chọn benchmark không bắt buộc với `PG1_aligned.stl` (chứng minh không còn timeout 180s!).

---

### Milestone `M0-05` — Sửa Lỗi P0 `BodyRegistry`, `Symmetric Extrude` (`SC-G0-04`), `TopoRef` (`SC-G0-05`) & Xóa 4 Dead UI Stubs

- **Phụ thuộc:** `M0-04`.
- **Map Checklist IDs / Spec:** `F05`, `F06`, `F08`; Spec `10 §3.1`.
- **Mục tiêu:** Chấm dứt lỗi lẫn khối trung gian (`consumed shapes`) khi `Base → Cut`, sửa `Symmetric Extrude` chuẩn 1 prism không đường seam, xây nền `TopoRef` & trạng thái lỗi DAG, và thay thế hoàn toàn 4 nút stub (`CutExtrude`, `Revolve`, `Fillet`, `Chamfer`) bằng các lệnh thật qua `CommandRegistry` + `FloatingCommandCard`.
- **Phạm vi file cụ thể:**
  - *Tầng 2 (`libs/TubeCAD.Model`):*
    - `include|src/Documents/BodyRegistry.{h,cpp}` (`SolidBodyRecord { bodyId, name, status [Active/Consumed/Suppressed], TopoDS_Shape, lastFeatureId }`).
    - `include|src/Core/TopoRef.{h,cpp}` (định danh mặt/cạnh bền vững theo `(bodyId, creatorFeatureId, role, sketchEntityId, geometricSignature)` + truy vết OCCT `Modified/Generated`).
    - Sửa `src/Features/ExtrudeFeature.cpp` (khớp hợp đồng `m_depth`/`m_depth2` + bổ sung `ExtrudeDirection::TwoSides`: khi `Symmetric` với `m_depth2 <= 0` dùng 1 prism `-m_depth/2..+m_depth/2`; khi `TwoSides` hoặc `m_depth2 > 0` dùng 1 prism `-m_depth2..+m_depth` — không đường seam giữa), cập nhật `src/Documents/PartDocument.cpp` dùng `BodyRegistry` cho `recompute()` và `exportSTEP()` (chỉ xuất `Active` bodies).
  - *Tầng 4 (`libs/TubeCAD.App/tools/solid/`):*
    - `ExtrudeCutTool.{h,cpp}`, `RevolveTool.{h,cpp}`, `FilletChamferTool.{h,cpp}` (kế thừa `IInteractiveTool`, khai báo `PropertySchema` tự sinh `FloatingCommandCard`, nối trực tiếp `TubeCAD.Model`, đăng ký vào `CommandRegistry`).
  - *Strangler Fig:* Xóa các hàm stub rỗng cũ trong `src/app/MainWindow.cpp` → **hạ trần `MainWindow.cpp` trong `guardrails_baseline.json` xuống `< 1,800` dòng**!
- **Headless TDD (`RED → GREEN`):**
  - *`tests/Unit/test_body_ownership_and_symmetric.cpp`:*
    1. `Symmetric Extrude` chữ nhật `20 × 10 mm`, tổng dày `10 mm`: `BRepCheck` valid, thể tích `2000.0 ± 1e-3 mm³`, `zMin == -5.0 ± 1e-5`, `zMax == +5.0 ± 1e-5`, đúng `1` solid, `6` mặt phẳng (không đường seam giữa).
    2. `Base (100×100×20)` → `CutExtrude` lỗ tròn `R=10` xuyên suốt: `BodyRegistry` trả đúng **`1` Active body** (và `1` Consumed snapshot), thể tích `193,716.81 ± 0.1 mm³`; xuất STEP rồi đọc lại vẫn đúng `1` solid và đúng thể tích (không còn khối đặc `200,000 mm³` lẫn vào!).
    3. `Revolve`, `Fillet`, `Chamfer`: mỗi lệnh có 1 case dương tính (`BRepCheck` valid + thể tích giảm đúng toán học) và 1 case âm tính (bán kính fillet quá lớn → trả `FeatureDiagnostic::Error`, không throw uncaught `Standard_Failure`).
    4. `TopoRef`: sửa kích thước Sketch rồi `rebuild()` vẫn tìm đúng mặt `TopCap`; xóa cạnh tham chiếu gốc đánh dấu `STALE_MISSING_REF` mà không crash.

---

### Milestone `M0-06` — Native Project Save/Load v2 (`.tcproj`), Unified `QUndoStack` & Đóng Gate G0 (`SC-G0-06..11`)

- **Phụ thuộc:** `M0-05`.
- **Map Checklist IDs:** `F01`, `F07`, `F09`, `F11`, `F12`, `Q01`, `Q02`.
- **Mục tiêu:** Đóng trọn **Phase 0 / Gate G0** — toàn bộ dự án (Scan Ref + Datum + Sketch 3D + Solid Features + Roll Cage) lưu/mở round-trip nguyên vẹn, `Undo/Redo` đồng nhất, xuất single-body STEP chuẩn đơn vị `mm`, và nghiệm thu GUI thực tế trên `PG1_aligned.stl`.
- **Phạm vi file cụ thể:**
  - *Tầng 2 (`libs/TubeCAD.Model`):*
    - `include|src/Persistence/ProjectSerializerV2.{h,cpp}` (JSON `schemaVersion: 2`, lưu toàn bộ `ScanRef`, `ReferencePlanes`, `Sketches` + `Constraints/Dimensions`, `Features` + `TopoRef`, `BodyRegistry` metadata, `TubeMembers`).
    - `include|src/Persistence/StepPartExporter.{h,cpp}` (xuất chỉ `Active` bodies đã chọn, kiểm tra `BRepCheck` + đúng đơn vị `mm` + không lọt STL/consumed shapes).
  - *Tầng 4 (`libs/TubeCAD.App`):*
    - Hợp nhất `QUndoStack` duy nhất qua `InteractionCoordinator` cho cả CAD features và Tube edits; bổ sung lệnh `File → Save / Open (.tcproj)` và `Export Selected Body STEP`.
- **Headless TDD (`RED → GREEN`) + Gate G0 Exit Verification:**
  - *`tests/Unit/test_project_roundtrip_v2.cpp`:*
    1. Tạo `PartDocument` có mặt phẳng nghiêng `37°` → Sketch ràng buộc SolveSpace → `Symmetric Extrude` → `CutExtrude` → `Fillet` → `Undo` 2 bước (kiểm thể tích quay đúng về khối trước cắt) → `Redo` 2 bước → `Save .tcproj` → `Load` vào Document trống → `rebuild()` → so sánh thể tích `≤ 1e-3 mm³`, số active body = `1`, `DOF == 0`, đầy đủ `Timeline` features.
    2. Xuất `STEP` từ body sau khi mở lại, đọc lại bằng OCCT kiểm đơn vị `mm` và thể tích sai lệch `≤ 1e-3 mm³`.
  - **Gate G0 Exit Check:**
    - Full CTest Release (**`42+` tests, `0` fail**, `ArchitectureGuardrailsTest` PASS, `MainWindow.cpp < 1,800` dòng).
    - **Manual GUI Acceptance trên `out/vscode-build/bin/Release/TubeCAD.exe`:** mở `PG1_aligned.stl` (366 MB) hiển thị mượt trên LOD trong vài giây, dựng mặt phẳng nghiêng → vẽ Sketch → Extrude/Cut → Save `.tcproj` → Reopen → Export STEP → đóng app bình thường.

---

## 3. Lộ Trình Hạ Trần Nợ Kỹ Thuật (`Guardrails Ratchet`) Ngay Trong Phase 0

| Mốc Hoàn Thành | `MainWindow.cpp` (Trần) | `legacyCoreVtkAllowlist` | Số Bài CTest (Tối Thiểu) | Ý Nghĩa Kiến Trúc |
|---|---|---|---|---|
| **Hiện tại (Baseline)** | `3,866` dòng | `7` files | `36/36` | Khóa trần nợ, chưa cho phình thêm |
| **Sau `M0-01`** | `3,866` dòng | **`6` files** | `36/36` | Hết compile lặp 35 file `src/core/` |
| **Sau `M0-02`** | `3,866` dòng | `6` files | `37/37` | Có đường ray `CommandRegistry + SelectionArbitrator` |
| **Sau `M0-03`** | **`< 2,200` dòng** | `6` files | `38/38` | Chạy thật giao diện Fusion 360 5 Vùng |
| **Sau `M0-04`** | `< 2,200` dòng | `6` files | `40/40` | Diệt lỗi `Z=0` & lỗi decimate/raw STL |
| **Sau `M0-05`** | **`< 1,800` dòng** | `6` files | `41/41` | Sạch `BodyRegistry`, `TopoRef`, hết 4 nút stub |
| **Sau `M0-06` (Đóng G0)** | **`< 1,800` dòng** | `6` files | **`42+/42+`** | Đóng hoàn chỉnh Gate G0, sẵn sàng Phase 1! |

---

## 4. Khung Bảng Milestones Tổng Hợp cho `Phase 1 → Phase 5` (`23` Milestones)

*(Chi tiết file-level của từng Phase sẽ được bung ra theo chuẩn `slice_plan_template.md` ngay khi đóng Gate của Phase liền trước để giữ độ chính xác 100% theo thực tế mã nguồn.)*

| Phase | Milestone ID | Phạm Vi Chính & Function IDs (`06`) | Kiểm Chứng Định Lượng Trọng Tâm (Spec `10`) |
|---|---|---|---|
| **Phase 1 (G1)** | `M1-01` | Smart STL Import `(01)` + BVH (Binned SAH) + Fast LOD | `Ray-Tri < 0.1 ms`; `PG1_aligned.stl` tải mượt không treo UI |
| | `M1-02` | `2-Point Caliper (03)`, `Crop Box (04)`, `Clean Islands (07)`, `Measure (46a)` | Scale sai số `≤ 1e-5`; `Clean Islands` giữ `Raw` bất biến |
| | `M1-03` | Căn trục xe `3-2-1 (05)` & `Symmetry Plane (06)` | Trực chuẩn tuyệt đối; từ chối trục song song pháp tuyến |
| | `M1-04` | `Camera-Facing Anti-Bleed`, `Magic Wand/Brush`, `Point (09)`, `Hole Center (10)`, `Line (13)`, `Fit Plane SVD+IRLS (15)` | Fit mặt phẳng +10% nhiễu: góc `≤ 0.05°`, gốc `≤ 0.02 mm` |
| | `M1-05` | `1-Click Stud/Bolt (11)`, `Sphere Target (12)`, `Fit Cylinder RANSAC+LM (14)` | Sai số `R ≤ 0.05 mm`, trục `≤ 0.1°`, tâm bu-lông `≤ 0.08 mm` |
| | `M1-06` | `Construct/Offset/Angle/Mid Plane (16, 17)`, `Live Section Slice + Auto-Clip (18)` + **Gỡ nốt VTK khỏi `src/core/` (`allowlist → 0`)** | `Live Section` sai số `≤ 1e-4 mm`, `< 50 ms` trong `Crop Box` |
| **Phase 2 (G2A)** | `M2-01` | Core 2D `(19, 20, 21)`, `SolveSpace (29)`, `Smart Dim + Closed Profile Finder (30)` | Half-Edge tách đúng đa miền có lỗ (`outer + inner wires`) |
| | `M2-02` | `Slot/Polygon (22)`, `Trim/Extend (25)`, `Offset (26)`, `Fillet + Mouse Hole (27)`, `Mirror/Pattern 2D (28)` | `Mouse Hole` sinh wire kín hợp lệ OCCT; thu gọn `Sketch.cpp < 500` |
| | `M2-03` | `Smart Fit-Segment (23)` từ vết cắt STL & `Project 3D / Intersection Curve (24)` | Phân biệt đúng `Line` vs `Arc/Circle` (Taubin) trên vết cắt nhiễu |
| **Phase 3 (G2B — W1)** | `M3-01` | `Unified Extrude/Cut` + 3D Gizmo + **`Up-to-STL + Weld Offset Gap (31)`** | Khoảng hở thực tế tới STL = `gap ± 0.15 mm`; `BRepCheck` valid |
| | `M3-02` | `Revolve (32)`, `Sweep` & `Loft cơ bản (33)` | Thể tích khớp công thức giải tích; `BRepCheck` valid |
| | `M3-03` | `Hole Wizard + Virtual Wrench Clearance (34)`, `Fillet & Chamfer 3D (35)` | Phát hiện chính xác va chạm trụ khẩu tuýp với STL/Tube |
| | `M3-04` | `Offset Face / Shell (36)`, `Combine / Split Body (37)`, `Mirror / Pattern 3D (38)` | `Split Body` tạo 2 Active bodies độc lập đúng khe siết |
| | `M3-05` | `Import External STEP (02)`, `Move/Rotate/Align (39)` & **Xuất `Single-Part STEP + Flat Plate DXF 1:1`** | **Đóng Workflow W1:** Bracket thật trên `PG1_aligned.stl` xuất sạch `STEP/DXF` |
| **Phase 4 (G3 — W2)** | `M4-01` | `BentTube (41)` + `CutWeldMember (42)` + Thư viện `CLR` & `Min Clamp Validator (47a)` | Trả đúng `ERR_MIN_CLAMP_VIOLATION` khi `L_straight < L_clamp_min` |
| | `M4-02` | **`2-Click Quick Notch (43)`** + On-Canvas Mini-Bar (`Flip / Cope / Miter / Gap / Laser ID-OD`) | Chế độ `ID`: `penetration = 0.0 mm`, sai số ôm mép `≤ 0.05 mm`, `BRepCheck` valid |
| | `M4-03` | **`Auto-Notch All (44)`** toàn khung (đồ thị giao cắt + xếp hạng 3 tầng) | Tự phân đúng Master/Branch trên khung Roll Cage 10+ thanh |
| | `M4-04` | `Corner Gusset + Tab & Slot (40)`, `Mirror Tube` & `Welding Jig STL (45)` | Khe mộng `Tab & Slot` chuẩn `±0.05 mm`; Jig in 3D `+0.30 mm` hợp lệ |
| | `M4-05` | Bản đồ va chạm STL & **`TIG Torch Clearance (46b)`** + **Hạ `MainWindow.cpp < 400` dòng** | **Đóng Workflow W2:** Quét 24 điểm/mối hàn phát hiện đúng vùng kẹt mỏ hàn TIG |
| **Phase 5 (G4 — CAM)** | `M5-01` | Cắm **Module Trải Ống Ngoài** qua cổng **`ITubeUnfoldAdapter`** | Pass hồi quy trên ống cong thật, khóa cứng `Chuck (s=0, Theta=0)` |
| | `M5-02` | Workspace **`FABRICATE / CAM` Split-View** (`3D+YBC` song song `Phôi thẳng + 6m Bar Nesting`) | `1D Nesting` không tràn `L_usable`, tận dụng `> 92%` |
| | `M5-03` | Xuất **`Full STEP Assembly (TKXCAF)`** & **`Production Pack (48a)`** (`DXF` phân độ dày tôn, `1:1 PDF`, `BOM`) | Assembly mở chuẩn cây tên/màu; DXF tách đúng thư mục chiều dày |
| | `M5-04` | Xuất gói **`One-Pass .tcjob (48b)`** (`MODE_ETCH + CUT + BEND`) & nạp ngược **`.tccalib (47b)`** | Schema validator PASS; đồng bộ gốc `s=0, Theta=0` xuống Controller |
