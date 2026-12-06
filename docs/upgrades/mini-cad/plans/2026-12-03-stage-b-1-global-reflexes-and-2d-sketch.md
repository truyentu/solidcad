# Kế hoạch Kỹ thuật Chi tiết — Chặng 2 (`Stage B-1`): Global Reflexes & 2D Sketch Core (`B1-01..B1-06`, Cổng `G-B1`)

> **Trạng thái:** `DRAFT — CHỜ DUYỆT KẾ HOẠCH (CHƯA SỬA CODE C++/CMAKE)`
> **Mục tiêu:** Chuẩn hóa toàn bộ phản xạ nền & lõi vẽ `2D Sketch` của `TubeCAD Desktop Pro` đạt chuẩn cơ bắp **SOLIDWORKS 2025 × Onshape / Shapr3D** (xử lý dứt điểm `3/3` lỗi `CRITICAL GAP`, `4/4` mục `MISSING`, và `10/10` mục `PARTIAL` của Cụm 1) mà **tuyệt đối giữ sạch kiến trúc 4 tầng, `MainWindow.cpp == 380`, `0` vi phạm Guardrails, `0` crash SolveSpace, và `100%` xanh cho toàn bộ `92` CTest hiện hữu + bộ test TDD mới**.

- **Mã kế hoạch:** `PLAN-STAGE-B1-2026-12-03`
- **Tài liệu nguồn đối chiếu:**
  - [UPGRADE_STATUS.md](../UPGRADE_STATUS.md) (`Stage UI-1` VERIFIED: `92/92` Release CTest, `698` file C++, `0` guardrail violations, `32` ratchets, `MainWindow.cpp = 380`).
  - [SPEC_DESKTOP_UI_V2.md](../specs/SPEC_DESKTOP_UI_V2.md) (v2.0 — Mục 3.1 `B1-01..B1-06` & Mục 4 Cổng `G-B1`).
  - [SW_WAVE1_GLOBAL_AND_SKETCH_AUDIT.md](../SW_WAVE1_GLOBAL_AND_SKETCH_AUDIT.md) (Kiểm toán 7 điểm Cụm 1: `W1-G01..W1-G05`, `W1-S01..W1-S15`).
  - [guardrails_baseline.json](../../../../.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json) & [check_guardrails.ps1](../../../../.agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1).
- **Ngăn xếp công nghệ:** C++17 (MSVC 14.44 x64, CMake 3.31.6 x64, `out/vscode-build`, `--config Release`), SolveSpace (`libslvs` `Slvs_Solve`), OpenCASCADE 7.9.0, Eigen 3.4.0, VTK 9.3.1, Qt 6.8.3 (`Qt6::Core/Gui/Widgets`).
- **Quy ước thực thi:** Thực hiện tuần tự/solo (không spawn subagent trừ khi được yêu cầu), không xóa file người dùng, không sửa `guardrails_baseline.json`, không commit/push khi chưa có ủy quyền.

---

## 1. Sơ đồ Kiến trúc Module, Ngân sách Dòng & Kiểm soát Ngưỡng Ratchet

### 1.1. Phân tích Ngưỡng Ratchet & Rủi ro Phình File Hiện tại (Đo trực tiếp chuẩn `check_guardrails.ps1`)

Kết quả đo trực tiếp bằng công thức `(@(Get-Content -LiteralPath $file).Count)` của `check_guardrails.ps1` cho thấy **nhiều file lõi Sketch hiện tại đang có `0..11` dòng dự phòng** — nếu thêm code trực tiếp vào chúng sẽ vỡ guardrail ngay lập tức:

| File hiện hữu | Số dòng hiện tại | Trần cho phép | Dự phòng | Chiến lược kiểm soát kiến trúc trong `Stage B-1` |
|---|---:|---:|---:|---|
| `src/app/MainWindow.cpp` | `380` | `380` *(bất biến)* | **`0`** | **KHÔNG CHẠM (`0` dòng thay đổi).** |
| `src/viewer/SketchInteractorStyle.cpp` | `734` | `734` *(ratchet)* | **`0`** | **RÚT GỌN xuống `<= 640` dòng!** Bóc toàn bộ `handleSmartDimensionClick` + `handleDimensionDoubleClick` (`~160` dòng) sang `SketchSmartDimensionDriver`, và tách logic xử lý hình học vẽ mới (`Line A-Arc`, `Corner Rect H/V`, `Midpoint Line`, `3-Pt/Tangent Arc`, `Point`, `Split`) sang `SketchDrawToolOps`. |
| `src/viewer/SketchVisualizer.cpp` | `1352` | `1352` *(ratchet)* | **`0`** | **RÚT GỌN xuống `<= 1210` dòng!** Bóc `createDimensionActors` (`~195` dòng) sang helper tự do `src/viewer/SketchDimensionVisualBuilder.{h,cpp}` để vẽ chuẩn `ΔX`, `ΔY`, `Aligned`, `Angle` (cung góc), `Diametral Ø`, `Driven (...)` mà không tăng 1 dòng nào của `SketchVisualizer.cpp`. |
| `src/viewer/SketchVisualizer.h` | `391` | `391` *(ratchet)* | **`0`** | **KHÔNG TĂNG (`== 391`).** Toàn bộ overlay preview mới dùng Qt screen-space overlay độc lập. |
| `src/viewer/VTKViewerWidget.cpp` / `.h` | `1185` / `328` | `1185` / `331` *(ratchet)* | `0` / `3` | **KHÔNG CHẠM (`0` dòng).** 3D Part Box Select gắn qua `eventFilter` độc lập (`ViewportBoxSelectController`). |
| `src/app/SketchFastAssistant.cpp` | `550` | `550` | **`0`** | **KHÔNG TĂNG (`<= 545`).** Chỉ thay `toDouble()` bằng `NumericExprParser` (~4 dòng đổi chỗ) & ủy quyền `GapMagnifier`, `InContextRelationPopup`, `ClickableBadges` sang các controller cộng tác mới. |
| `src/app/SketchFastOverlay.cpp` | `540` | `550` | `10` | **RÚT GỌN xuống `<= 495`!** Chuyển danh sách huy hiệu ràng buộc `committedBadges` sang `SketchRelationBadgeOverlay` hỗ trợ hit-test hover/click-to-delete. |
| `src/app/SketchConstraintController.cpp` | `546` | `550` | `4` | **RÚT GỌN xuống `<= 460`!** Tách `executeUndoableSketchMutation` & `dispatchAddConstraintToSketch` sang `src/app/SketchConstraintHelpers.{h,cpp}` để hỗ trợ thêm `Symmetric`, `Collinear`, `Concentric`, `Midpoint`, `ΔX/ΔY`, `Diametral`, `Min/Max`. |
| `src/app/SketchSessionController.cpp` | `543` | `550` | `7` | **KHÔNG PHÌNH (`<= 545`).** Luồng `Tool-First` sống hoàn toàn trong `ToolFirstWorkflowCoordinator.{h,cpp}` lắng nghe tín hiệu có sẵn (`sketchModeExited`, `pendingPlaneSelectionChanged`, `onNewSketch`). |
| `src/app/SolidWorksInspireWiring.cpp` | `543` | `550` | `7` | Chỉ thêm **1 dòng gọi** `wireStageB1SketchEnhancements(r, ...)` (`544 <= 550`). |
| `src/app/MainWindowWorkbenchWiring.cpp` | `548` | `550` | `2` | **KHÔNG SỬA (`548 <= 550`).** Mọi command mới đăng ký qua `StageB1SketchWiring.cpp`. |
| `libs/TubeCAD.Model/src/Sketch/SketchFastOps.cpp` | `546` | `550` | `4` | **KHÔNG NHỒI THÊM (`== 546`).** Mọi toán học Layer 2 mới viết vào 5 module thuần mới dưới `libs/TubeCAD.Model/src/Sketch/`. |
| `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2Codec.cpp` | `549` | `550` | `1` | **TÁCH NGAY xuống `~230` dòng!** Chuyển `serializeSketch` / `deserializeSketch` sang `ProjectSerializerV2SketchCodec.cpp` (`~350` dòng) để round-trip `entity3Id`, `HorizontalDistance`, `VerticalDistance`, `Symmetric`, `Collinear`, `Concentric`, `Diametral`, `DimensionInfo` flags. |
| `libs/TubeCAD.App/tools/sketch/SketchFabTools.cpp` | `530` | `550` | `20` | **RÚT GỌN xuống `~425` dòng!** Tách `SketchOffsetTool` nâng cấp sang `libs/TubeCAD.App/tools/sketch/SketchOffset2DTool.{h,cpp}` (`~340` dòng). |
| `libs/TubeCAD.App/tools/sketch/SketchWave2Tools.cpp` | `539` | `550` | `11` | Giữ `<= 545`; thêm property hooks gọn cho `pickedCorners` / `pickedAxis` / `pickedCenter` và đặt toàn bộ canvas pick + live preview vào `src/app/SketchModifyCanvasDriver.{h,cpp}`. |
| `libs/TubeCAD.Solver/src/Sketch/SketchSolverSystemBuilder.cpp` | `407` | `550` | `143` | Mở rộng ~90 dòng -> `~497 <= 550` (thêm trục cố định `uAxisSeg`/`vAxisSeg`, `HorizontalDistance`, `VerticalDistance`, `Symmetric`, `Collinear`, `LineLineDistance`, `Min/Max` tangent aux point). |

### 1.2. Kiến trúc 4 Tầng Phi Chu Trình cho `Stage B-1`

```mermaid
flowchart TB
    subgraph L4["Layer 4 — App Shell, Overlays & Interactive Drivers (Qt6::Widgets + VTK)"]
        W["StageB1SketchWiring.{h,cpp}"]
        SD["SketchSmartDimensionDriver.{h,cpp}\n+ SketchInlineDimModifyPill.{h,cpp}"]
        RP["SketchRelationPopupController.{h,cpp}\n+ SketchInContextRelationPopup.{h,cpp}\n+ SketchRelationBadgeOverlay.{h,cpp}"]
        OC["SketchOffsetCanvasDriver.{h,cpp}"]
        MC["SketchModifyCanvasDriver.{h,cpp}\n(Fillet/Chamfer/Mirror/Pattern 2D)"]
        BS["ViewportBoxSelectController.{h,cpp}\n(2D Sketch & 3D Part)"]
        TF["ToolFirstWorkflowCoordinator.{h,cpp}\n+ SketchGapMagnifierOverlay.{h,cpp}"]
        RL["RepeatLastCommandTracker.{h,cpp}"]
        DR["SketchDrawToolOps.{h,cpp}"]
    end

    subgraph L3["Layer 3 — Viewport Math & Headless Tools (Qt6::Core/Gui, 0% QtWidgets in Tools)"]
        BM["libs/TubeCAD.Viewer: BoxSelectionMath.{h,cpp}"]
        DV["src/viewer: SketchDimensionVisualBuilder.{h,cpp}"]
        OT["libs/TubeCAD.App/tools/sketch: SketchOffset2DTool.{h,cpp}"]
        EP["NumericExprParser (PropertySchema.cpp)"]
    end

    subgraph L2["Layer 2 — Pure Sketch Kernel & Persistence (0% VTK / QtWidgets / QtGui)"]
        DM["SketchSmartDimensionOps.{h,cpp}"]
        RO["SketchRelationOps.{h,cpp}"]
        CO["SketchChainOffsetOps.{h,cpp}"]
        GD["SketchGapDiagnostics.{h,cpp}"]
        DS["SketchDrawAndSplitOps.{h,cpp}"]
        PS["ProjectSerializerV2SketchCodec.cpp\n+ CadTransactionCodec.cpp"]
    end

    subgraph L1["Layer 1/2 — SolveSpace Constraint Engine (0% VTK / QtWidgets / QtGui)"]
        SS["SketchSolver + SketchSolverSystemBuilder\n(SLVS_C_PROJ_PT_DISTANCE, SYMMETRIC_LINE,\nSigned PT_LINE_DISTANCE, ANGLE other=0/1)"]
    end

    SD --> DM & EP & DV
    RP --> RO
    OC --> OT --> CO
    MC --> CO
    BS --> BM
    TF --> GD
    DR --> DS
    DM & RO & CO & GD & DS --> SS
    DM & RO --> PS
```

### 1.3. Danh sách Toàn bộ File Mới & Ngân sách Số Dòng (Mục tiêu `.cpp <= 450`, `.h <= 180`)

| Tầng | File mới cần tạo | Trách nhiệm duy nhất | Dự kiến dòng |
|---|---|---|---:|
| **L2** | `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchSmartDimensionOps.h` + `src/.../SketchSmartDimensionOps.cpp` | Phân loại ngữ cảnh Smart Dim (1-Entity `ΔX/ΔY/Aligned/Ø/R`, 2-Entity Angle 4 góc phần tư, Parallel Dist, Centerline `Ø 2×`, `Shift` Min/Max), tạo/cập nhật `DimensionInfo` có dấu an toàn | `110` / `380` |
| **L2** | `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchRelationOps.h` + `src/.../SketchRelationOps.cpp` | Ma trận lọc ràng buộc hợp lệ cho 1–3 thực thể, phát hiện trùng/xung đột nhẹ, áp dụng `Symmetric`/`Collinear`/`Concentric`/`Midpoint`/`Tangent`/`Equal`/`Fix` | `95` / `340` |
| **L2** | `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchChainOffsetOps.h` + `src/.../SketchChainOffsetOps.cpp` | Thu chuỗi mở/kín (`Select Chain`), tính preview offset 1 chiều & 2 chiều (`Bi-directional`), `Cap Ends (Arcs/Lines)`, cắt tự giao & commit `Sketch` | `105` / `430` |
| **L2** | `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchGapDiagnostics.h` + `src/.../SketchGapDiagnostics.cpp` | Chẩn đoán đầu mút hở (`degree == 1`), cặp khe hở `0.001..2.0 mm`, đoạn vi mô `< 0.05 mm`, nét chồng trùng & lệnh `closeAllGaps()` 1-Click | `80` / `290` |
| **L2** | `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchDrawAndSplitOps.h` + `src/.../SketchDrawAndSplitOps.cpp` | Toán học `Tangent Arc` nối tiếp `Line`/`Arc` chuẩn CCW, `3-Point Arc` circumcircle, `Midpoint Line`, `Corner Rect H/V`, `Split Entities` (Line/Arc/Circle) | `95` / `360` |
| **L2** | `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SketchCodec.cpp` | Tách codec JSON Sketch khỏi `ProjectSerializerV2Codec.cpp` (`549 → 230` dòng) + hỗ trợ backward-compatible cho `entity3Id` & `DimensionInfo` mới | `360` |
| **L3** | `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/BoxSelectionMath.h` + `src/.../BoxSelectionMath.cpp` | Toán học khung chọn 2 chiều (`WindowContained` L→R vs `CrossingIntersect` R→L), Liang-Barsky cắt đoạn–chữ nhật, phân loại Line/Arc/Circle/Point 2D & chiếu AABB/Edge 3D | `85` / `270` |
| **L3** | `libs/TubeCAD.App/tools/sketch/SketchOffset2DTool.h` + `.cpp` | Nâng cấp `SketchOffsetTool` (bỏ `Profile #`, dùng `PickSlotField`, `Select Chain`, `Reverse`, `Bi-directional`, `Cap Ends`, `Base Construction`) | `85` / `340` |
| **L3/L4** | `src/viewer/SketchDimensionVisualBuilder.h` + `.cpp` | Dựng VTK actors cho mọi loại kích thước (`ΔX`, `ΔY`, `Aligned`, `Angle` cung góc + mũi tên, `Diametral Ø`, `Driven (...)`) — giảm `SketchVisualizer.cpp` xuống `~1200` | `55` / `310` |
| **L4** | `src/app/SketchConstraintHelpers.h` + `.cpp` | Tách transaction helper + dispatch 3-entity constraint khỏi `SketchConstraintController.cpp` (`546 → 455`) | `70` / `210` |
| **L4** | `src/app/SketchInlineDimModifyPill.h` + `.cpp` | Ô nhập nổi tại chỗ (kính mờ đồng bộ `Photo Booth` / `Dark Sky`), tích hợp `NumericExprParser` (`120/2`, `45+12.5`, `1 in`), banner chọn `Make Driven` khi over-defined | `95` / `310` |
| **L4** | `src/app/SketchSmartDimensionDriver.h` + `.cpp` | Máy trạng thái không chặn `Smart Dimension` + overlay preview nét mảnh/cung góc/khóa hướng RMB + double-click sửa kích thước cũ | `110` / `430` |
| **L4** | `src/app/SketchInContextRelationPopup.h` + `.cpp` | Widget thanh nổi sát chuột `[— \| ⊥ // = ◎ ≡ ⫼ ⚓ ⤭]` tự kẹp biên `1366×768`, tránh đè `FloatingCommandCard`, tự ẩn khi chuột đi xa `> 120 px` | `90` / `270` |
| **L4** | `src/app/SketchRelationBadgeOverlay.h` + `.cpp` | Lớp huy hiệu ràng buộc xanh/đỏ trên canvas có **hover highlight thực thể liên quan màu cam** & **click chọn + bấm `Delete` xóa lẻ 1 ràng buộc** | `95` / `320` |
| **L4** | `src/app/SketchRelationPopupController.h` + `.cpp` | Điều phối chọn đa thực thể (`Ctrl+Click` & `Add Relation` chọn nối tiếp kiểu Onshape), bật popup `<= 50 ms`, gắn/xóa ràng buộc qua `QUndoStack` | `90` / `310` |
| **L4** | `src/app/SketchOffsetCanvasDriver.h` + `.cpp` | Click trực tiếp chuỗi nét cho `Offset 2D`, vẽ preview vàng + tay kéo mũi tên đảo chiều/đổi khoảng cách trực tiếp trên canvas | `95` / `330` |
| **L4** | `src/app/SketchModifyCanvasDriver.h` + `.cpp` | Direct Canvas Pick + Live Preview cho `Fillet 2D` (click từng đỉnh), `Chamfer 2D`, `Mirror 2D` (2 Pick Slots + ghost), `Pattern 2D` (click tâm + click chấm `Skip`) | `110` / `420` |
| **L4** | `src/app/ViewportBoxSelectController.h` + `.cpp` | `eventFilter` quét khung 2 chiều (`>= 5 px` ngưỡng kéo) cho cả `Sketch 2D` (chặn orbit LMB + mini bar sau thả) lẫn `3D Part` (`Shift`/`Ctrl`/`Esc`) | `100` / `360` |
| **L4** | `src/app/SketchGapMagnifierOverlay.h` + `.cpp` | Chấm đầu mút hở nhẹ lúc vẽ + vòng tròn đỏ cam phóng đại `Gap Magnifier` + thanh pill `[✓ Close Gaps]` | `90` / `270` |
| **L4** | `src/app/ToolFirstWorkflowCoordinator.h` + `.cpp` | Điều phối `Tool-First` (`Extrude/Cut/Revolve` → chọn mặt → `Sketch 2D` → `Exit Sketch` nhảy thẳng lệnh 3D; kích hoạt `Gap Magnifier` khi biên dạng hở) | `85` / `260` |
| **L4** | `src/app/SketchDrawToolOps.h` + `.cpp` | Bộ điều khiển vẽ 2D chuẩn SOLIDWORKS: `Line` (`Click-Drag` / `A` Tangent Arc / Auto-Close / Double-Click / Undo từng đoạn), `Corner Rect` 4 cạnh + `H/V`, `Midpoint Line`, `3-Pt & Tangent Arc`, `Sketch Point`, `Split Entities`, Direct Drag `Line`/`Circle` | `120` / `440` |
| **L4** | `src/app/RepeatLastCommandTracker.h` + `.cpp` | Theo dõi lệnh khả lặp gần nhất (tách ngữ cảnh 2D vs 3D) + bắt phím `Enter` khi rảnh (an toàn IME & `QLineEdit`) | `75` / `195` |
| **L4** | `src/app/StageB1SketchWiring.h` + `.cpp` | Điểm nối tập trung duy nhất cho toàn bộ module `Stage B-1` (gọi 1 dòng từ `SolidWorksInspireWiring.cpp`) | `45` / `280` |
| **Res** | `resources/icons/fusion/{sk_midpoint_line,sk_arc_3pt,sk_arc_tangent,sk_point,sk_split,sk_relation,sk_check_gaps}.svg` | 7 icon vector mới (chỉ dùng `M/L/C/Q/Z`, `<line>`, `<circle>`, `<polyline>`, `<polygon>`, `<rect>` — **tuyệt đối không dùng SVG Arc `A`** để tương thích `FusionSvgRenderer`!) | ~12 dòng/file |

> **Lưu ý kiểm thử `test_desktop_ui_v2_shell.cpp` & `test_sw_parity_remediation.cpp`:**
> - Giữ `ThemeManager::availableFusionIconNames().size() == 19` không đổi; mọi SVG mới trong `resources/tubecad_fusion.qrc` tự nạp động qua `ThemeManager::fusionIcon(name, size)`.
> - Giữ nguyên `FusionRibbonSpecs.h` có `0` trùng lặp icon trong từng `WorkflowTab` (`test_sw_parity_remediation.cpp:103-116`).

---

## 2. Thiết kế Chi tiết Máy Trạng Thái (FSM) cho `B1-01 .. B1-06`

### 2.1. `B1-01` — `Smart Dimension` Đa ngữ cảnh Không Chặn & Biểu thức Toán học

#### Mở rộng Dữ liệu & Solver
- `TubeCAD::Solver::ConstraintType` thêm: `HorizontalDistance`, `VerticalDistance`, `Symmetric`, `Collinear`, `Concentric`.
- `TubeCAD::Model::SketchConstraintRecord` thêm trường có mặc định: `int entity3Id = -1;` (100% tương thích ngược).
- `TubeCAD::Model::DimensionType` thêm: `HorizontalDistance`, `VerticalDistance`, `Diametral`.
- `TubeCAD::Model::DimensionInfo` thêm trường có mặc định:
  - `double constraintSign = 1.0;` (giữ dấu `+1/-1` cho `PT_LINE_DISTANCE` & `PROJ_PT_DISTANCE` chống lật hình khi sửa số)
  - `bool angleSupplementary = false;` (góc bù `other = 1` trong `SLVS_C_ANGLE`)
  - `int anchorMode1 = 0, anchorMode2 = 0;` (`0 = Center/Default`, `1 = Min`, `2 = Max` khi giữ `Shift` vào Circle/Arc)
  - `QString expression;` (chuỗi công thức gần nhất, ví dụ `"120/2"`)
  - `displayText()`: thêm nhánh `isDriven` hiển thị `"(45.00)"`, `Diametral` hiển thị `"Ø40.00"`.

#### Máy Trạng Thái `SketchSmartDimensionDriver`

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Picked1_Previewing : LMB on Entity1 (Line/Circle/Arc/Point)\n[KHÔNG mở QInputDialog!]
    Idle --> InlineModifyOpen : Double-Click existing DimensionInfo
    Picked1_Previewing --> Picked1_Previewing : MouseMove -> live ΔX/ΔY/Aligned/Ø/R preview\nRMB -> toggle Lock Orientation 🔒
    Picked1_Previewing --> Picked2_Previewing : LMB on Entity2 (Entity2 != Entity1)\n[Shift held => Min/Max rim anchor]
    Picked1_Previewing --> InlineModifyOpen : LMB on empty canvas -> place 1-entity dim at cursor2D
    Picked2_Previewing --> Picked2_Previewing : MouseMove -> live Angle(4Q) / ParallelDist /\nPt-Line / Center-Center / Centerline R↔Ø2x
    Picked2_Previewing --> InlineModifyOpen : LMB on empty canvas -> place 2-entity dim at cursor2D
    InlineModifyOpen --> ConflictChoice : Enter & SketchSolver => Overconstrained
    InlineModifyOpen --> Idle : Enter (valid expr) -> Undo commit -> stay in SmartDim\nEsc -> cancel placement (or keep old value if editing)
    ConflictChoice --> Idle : [Make Driven] -> isDriven=true (no solver constraint)\n[Undo] -> revert | [Keep] -> show red badges
    Picked1_Previewing --> Idle : Esc (cấp 1: hủy phép đo đang kéo, giữ tool)
    Picked2_Previewing --> Idle : Esc (cấp 1: hủy phép đo đang kéo, giữ tool)
    Idle --> [*] : Esc (cấp 2: thoát SmartDimension -> Select)
```

#### Quy tắc Tự suy luận Ngữ cảnh (`SketchSmartDimensionOps::classifyDimensionPreview`)
1. **1 Thực thể (`Picked1_Previewing`):**
   - `SketchCircle`: mặc định **`Diameter (Ø)`** (giữ nguyên chuẩn `test_solidworks_ux_polish_4_items`).
   - `SketchArc`: mặc định **`Radius (R)`**.
   - `SketchLine` (nghiêng `|dx| > 1e-3 && |dy| > 1e-3`):
     - So sánh vị trí con trỏ `cursor2D` với hộp biên `[minX, maxX] × [minY, maxY]` của đoạn thẳng:
       - Nếu con trỏ nằm trong dải chiếu ngang (`x ∈ [minX, maxX]`, cách đoạn theo trục `Y`) và góc lệch tới phương `Y` nhỏ hơn phương pháp tuyến đoạn → **`HorizontalDistance (ΔX)`**.
       - Nếu con trỏ nằm trong dải chiếu dọc (`y ∈ [minY, maxY]`, cách đoạn theo trục `X`) → **`VerticalDistance (ΔY)`**.
       - Ngược lại → **`Length (Aligned)`**.
     - **RMB Lock (`🔒`):** Khóa chế độ đang hiển thị để kéo chữ ra bất kỳ vị trí nào không bị nhảy lại.
   - `SketchPoint`: chờ Click #2 (hiển thị dây nối mảnh theo chuột).
2. **2 Thực thể (`Picked2_Previewing`):**
   - **`Centerline (construction Line) + Point / Parallel Line`:**
     - Tính dấu phía của thực thể `sideEnt = sign(signedPtLineDist(entPt, cline))` và dấu phía con trỏ `sideCur = sign(signedPtLineDist(cursor2D, cline))`.
     - Nếu `sideCur == sideEnt` → preview **`Distance (R = d)`**; nếu con trỏ **vượt sang phía bên kia `Centerline`** (`sideCur == -sideEnt`) → tự động lật thành **`Diametral (Ø = 2×d)`** (đo đường kính tiện cho `Revolve`)!
   - **`Line1 + Line2` (không phải cặp Centerline đặc biệt):**
     - Nếu `|cross(u1, u2)| <= sin(0.5°)` → **`Parallel Distance`** (nếu hai đoạn song song trục X/Y tự hiện khoảng cách thẳng đứng/ngang).
     - Ngược lại → **`Angle (°)`**: tìm giao điểm `I` của 2 đường vô hạn, chia `360°` quanh `I` thành 4 góc phần tư theo 4 tia `{a1, a1+π, a2, a2+π}`, chọn đúng góc phần tư chứa `cursor2D` → tính chính xác góc nhọn `θ` hay góc tù `180° - θ` kèm `angleSupplementary` (`other = 0` hoặc `1`).
   - **`Point + Point`:** Hỗ trợ tự đổi `ΔX / ΔY / Aligned` theo con trỏ (giống 1 Line nghiêng).
   - **`Point + Line`:** Khoảng cách vuông góc `PT_LINE_DISTANCE` (giữ `constraintSign`).
   - **`Circle/Arc + Point/Line/Circle/Arc`:**
     - Mặc định (không giữ `Shift`): đo tới **Tâm (`Center`)** (`ΔX / ΔY / Aligned` hoặc `Pt-Line`).
     - **Giữ `Shift` lúc click `Circle/Arc`:** xác định `anchorMode = Min` (nếu điểm click gần phía đối tượng kia hơn tâm) hoặc `Max` (nếu click ở bán cung phía xa hơn tâm) → đo khoảng cách tiếp tuyến mép trong (`Min`) hoặc bao ngoài (`Max`)!
3. **Inline Modify Pill (`SketchInlineDimModifyPill`):**
   - Dùng `TubeCAD::App::NumericExprParser::evaluateMm(text, "mm")` (hoặc `evaluateDeg(text, "deg")` cho `Angle`): chấp nhận `120/2`, `45+12.5`, `(80-10)*0.5`, `1 in`, `2.5 cm`.
   - Hiển thị kết quả ước lượng tức thời (`= 60.00 mm`) ngay dưới ô nhập khi người dùng gõ công thức; báo đỏ nhẹ nếu chia cho 0 hoặc cú pháp sai (không bao giờ crash).

---

### 2.2. `B1-02` — Ràng buộc Hình học Thủ công, `In-Context Relation Popup` & Huy hiệu Click-to-Delete

```mermaid
stateDiagram-v2
    [*] --> Hidden
    Hidden --> Selecting : LMB entity (chế độ Add Relation / Persistent)\nhoặc Ctrl+LMB entity (chế độ Select)
    Selecting --> PopupVisible : >= 1 entity selected (<= 50 ms)\nSketchRelationOps::evaluateValidRelations()
    PopupVisible --> PopupVisible : Chọn thêm thực thể #2, #3 -> cập nhật động nút hợp lệ
    PopupVisible --> Applied : Click nút ràng buộc [— | ⊥ // = ◎ ≡ ⫼ ⚓ ⤭]\n-> SketchConstraintController::addConstraintUndoable()
    Applied --> Hidden : Tự đóng & refresh huy hiệu xanh/đỏ
    PopupVisible --> Hidden : Chuột rời > 120 px khỏi popup / Esc / Click vùng trống
```

- **Ma trận Lọc Nút Ngữ cảnh (`SketchRelationOps::evaluateValidRelations`):**

| Tổ hợp chọn (1–3 thực thể) | Các nút hiển thị trên `SketchInContextRelationPopup` | Ánh xạ xuống `SketchSolver` |
|---|---|---|
| `1 Point` | `[⚓ Fix]` *(+ `[● Origin]` nếu gần `(0,0)`)* | `SLVS_C_WHERE_DRAGGED` |
| `1 Line` | `[— Horiz]` `[| Vert]` `[⚓ Fix]` `[⤭ Construction]` | `SLVS_C_HORIZONTAL` / `VERTICAL` / Fix 2 endpoints / `setConstruction` |
| `1 Circle / Arc` | `[⚓ Fix Center]` `[⤭ Construction]` | `SLVS_C_WHERE_DRAGGED(center)` / `setConstruction` |
| `2 Points` | `[● Coincident]` `[— Horiz]` `[| Vert]` | `SLVS_C_POINTS_COINCIDENT` / `HORIZONTAL(p1,p2)` / `VERTICAL(p1,p2)` |
| `1 Point + 1 Line` | `[● Coincident]` `[⊙M Midpoint]` | `SLVS_C_PT_LINE_DISTANCE(0)` / `SLVS_C_AT_MIDPOINT` |
| `1 Point + 1 Circle/Arc` | `[● On Circle]` `[◎ Concentric]` | `SLVS_C_PT_ON_CIRCLE` / `SLVS_C_POINTS_COINCIDENT(pt, center)` |
| `2 Lines` | `[// Parallel]` `[⊥ Perp]` `[= Equal]` `[≡ Collinear]` `[⤭ Construction]` | `PARALLEL` / `PERPENDICULAR` / `EQUAL_LENGTH_LINES` / `PARALLEL + PT_LINE_DISTANCE(0)` |
| `1 Line + 1 Circle/Arc` | `[◠ Tangent]` | `Tangent` (đã có `ARC_LINE_TANGENT` / aux point an toàn trong `SketchSolverSystemBuilder`) |
| `2 Circles / Arcs` | `[= Equal]` `[◎ Concentric]` `[◠ Tangent]` | `EQUAL_RADIUS` / `COINCIDENT(c1,c2)` / `CURVE_CURVE_TANGENT` |
| `2 Points + 1 Line` *(ưu tiên Centerline)* | **`[⫼ Symmetric]`** | `SLVS_C_SYMMETRIC_LINE(ptA, ptB, axisLine)` |
| `2 Lines + 1 Centerline` | **`[⫼ Symmetric]`** | `2 × SLVS_C_SYMMETRIC_LINE` trên 2 cặp đầu mút khớp phản xạ + `Equal` |
| `2 Circles + 1 Centerline` | **`[⫼ Symmetric]`** | `SLVS_C_SYMMETRIC_LINE(c1, c2, axis)` + `EQUAL_RADIUS` |

- **Huy hiệu Click-to-Delete (`SketchRelationBadgeOverlay`):**
  - Mỗi `CommittedRelationBadge` lưu đầy đủ `{int constraintId; std::vector<int> entityIds; QRect hitRect; QString glyph; QString tooltip; bool conflicting;}`.
  - Không đặt `WA_TransparentForMouseEvents` mù quáng: cài `eventFilter` trên `VTKViewerWidget` **chỉ tiêu thụ `MouseMove` / `MouseButtonPress` khi con trỏ nằm trong `hitRect` của 1 huy hiệu**; mọi pixel ngoài huy hiệu đi thẳng xuống VTK như bình thường!
  - Hover huy hiệu → tô cam (`#FF8C00`) các `entityIds` liên quan trên `SketchVisualizer` + hiện tooltip tên ràng buộc & hướng dẫn xóa.
  - Click huy hiệu → đánh dấu `m_selectedConstraintId = badge.constraintId` (viền xanh dương nổi bật); bấm `Delete` / `BackSpace` → gọi `SketchConstraintController::removeConstraintUndoable(m_selectedConstraintId)` (kèm `QUndoStack` + `solve()`).

---

### 2.3. `B1-03` — `Offset Entities 2D` Chuẩn SOLIDWORKS × Onshape

```mermaid
stateDiagram-v2
    [*] --> WaitingPick
    WaitingPick --> PreviewActive : LMB click Line/Arc/Circle trên canvas\n-> collectConnectedChain(seed, selectChain)
    PreviewActive --> PreviewActive : Click thêm nét / đổi Reverse / Bi-directional /\nCap Ends (None|Arcs|Lines) / Base Construction\nhoặc Click phía đối diện -> flip Reverse\nhoặc Kéo mũi tên vàng -> đổi Distance động
    PreviewActive --> Committed : OK / Enter / RMB Confirm\n-> commitOffsetChain() + QUndoCommand
    Committed --> WaitingPick : Giữ card sẵn sàng hoặc đóng thẻ (theo chế độ)
    PreviewActive --> [*] : Esc / Cancel -> xóa preview vàng, không đổi Sketch
```

- **Thuật toán `SketchChainOffsetOps` (Layer 2 thuần C++17/Eigen):**
  1. **Thu chuỗi (`collectConnectedChain`):**
     - Từ `seedEntityId`: nếu là `FullCircle` → trả ngay chuỗi kín 1 vòng tròn; nếu `selectChain == false` → chuỗi 1 phần tử; nếu `selectChain == true` → duyệt BFS/walk theo cả 2 đầu mút với dung sai hàn `0.05 mm`, chỉ nối tiếp qua đỉnh có `degree == 2` không phân nhánh (hoặc nhánh tiếp tuyến góc `< 15°`), tự chuẩn hóa chiều đầu→cuối (`chain[k].end ≈ chain[k+1].start`). Phân loại rõ `bool isClosedLoop`.
  2. **Dựng offset thô & cắt/nối góc (`computeSingleSideOffset`):**
     - Line `(p0, p1)`: tịnh tiến theo pháp tuyến phải/trái `n = (±dy/L, ∓dx/L) * d`.
     - Arc `(C, R, a0, a1, ccw)`: bán kính mới `R' = R ± d` (kiểm tra `R' > 1e-3`, nếu `<= 1e-3` trả `ERR_OFFSET_COLLAPSED`).
     - Nối 2 phần tử kế tiếp `(prev, cur)`: cắt giao Line–Line, Line–Arc, Arc–Arc gần điểm nối cũ `refPt`; nếu góc lồi tạo khoảng hở thì chèn **cung tròn nối góc (`bridgeArc` bán kính `|d|` tâm tại đỉnh gốc)**; nếu góc lõm lấn vượt chiều dài đoạn thì kiểm tra `(ePt - sPt)·dir > tol`, tự loại đoạn suy biến nhỏ hoặc trả `ERR_OFFSET_COLLAPSED` nếu tự giao toàn cục.
  3. **`Bi-directional` & `Cap Ends (Arcs / Lines)` trên chuỗi hở:**
     - `Bi-directional = true`: tạo đồng thời chuỗi `+d` (xuôi) và chuỗi `-d` (ngược chiều).
       - `Cap Ends = Lines`: nối `pos.end → neg.start` và `neg.end → pos.start` bằng 2 đoạn thẳng.
       - `Cap Ends = Arcs`: tại 2 đầu mút chuỗi gốc `startPt`, `endPt`, tạo 2 cung bán nguyệt bán kính `d` nối khít `+d` với `-d` (chuẩn CCW) → tạo **1 biên dạng rãnh kín Extrude được ngay!**
     - `Bi-directional = false` + `Cap Ends = Lines / Arcs` trên chuỗi hở: nối đầu mút chuỗi gốc với đầu mút chuỗi `+d` (với `Arcs`: cung bán nguyệt tâm trung điểm giữa điểm gốc & điểm offset, bán kính `0.5 * d`), tự động tắt `Make Base Construction` nếu user chưa chủ động bật để vòng gốc + vòng offset khép kín thành 1 `SketchProfile`!
  4. **Kiểm định Progressive Disclosure trên `FloatingCommandCard`:**
     - Khi chuỗi đã chọn là **biên dạng kín** (`isClosedLoop == true`), ẩn mục `Cap Ends` cho gọn thẻ `238 px`.

---

### 2.4. `B1-04` — Quét chọn Khung chữ nhật 2 Chiều (`Window vs Crossing Box Selection`)

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Arming : LMB Press trên vùng trống\n(Sketch: Select mode, không trúng point/curve/badge;\n3D Part: Idle3D, không có tool/gizmo/face drag)
    Arming --> Idle : LMB Release với dragDist < 5 px\n(nhường lại cho click đơn / bỏ chọn)
    Arming --> Dragging : MouseMove >= 5 px\n(chặn VTK camera orbit!)
    Dragging --> Dragging : MouseMove -> cập nhật QRect:\nendX >= startX => Window (Xanh dương nét liền)\nendX <  startX => Crossing (Xanh lá nét đứt)
    Dragging --> Idle : Esc -> hủy khung chọn, giữ nguyên tập chọn cũ
    Dragging --> ApplySelection : LMB Release
    ApplySelection --> Idle : Tính tập kết quả qua BoxSelectionMath:\nNoMod=Replace | Shift=Union | Ctrl=Toggle\n(Sketch 2D: hiện mini bar [Construction|Mirror|Pattern|Delete])
```

- **Phân định Chế độ & An toàn Camera:**
  - **Trong `Sketch 2D`:** LMB kéo trên vùng trống luôn là Box Selection (MMB kéo = Orbit, Ctrl+MMB = Pan — không bao giờ làm xoay nghiêng mặt Sketch vô ý như lỗi `w1-05`!).
  - **Trong `3D Part` (`Idle3D`):** LMB kéo trên vùng trống = Box Selection các `Active` Solid Bodies (đồng bộ chọn về `DualZoneSidebarPanel`, `FeatureTree`, `Breadcrumbs`, `Instant3D`); **MMB kéo = Orbit**, **`Alt + LMB` kéo = Orbit dự phòng cho laptop/touchpad**! (Đưa vào mục Quyết định cần chốt ở Phần 5 để user xác nhận.)

---

### 2.5. `B1-05` — Luồng `Tool-First` Không Ngõ Cụt & `Open Contour / Gap Magnifier`

```mermaid
stateDiagram-v2
    [*] --> Idle3D
    Idle3D --> DirectSolidTool : Bấm Extrude/Cut/Revolve khi ĐÃ chọn Sketch kín\nhoặc có Sketch kín chưa tiêu thụ gần nhất
    Idle3D --> Armed_SelectPlane : Bấm Extrude/Cut/Revolve khi 0 Sketch kín\n-> lưu pendingCmd, gọi onNewSketch() (bật sáng Plane/Face)
    Armed_SelectPlane --> Idle3D : Esc / hủy chọn mặt -> xóa pendingCmd
    Armed_SelectPlane --> Armed_InSketch : User click Plane / Solid Face -> mở Sketch 2D Normal To
    Armed_InSketch --> Idle3D : User bấm Cancel/Discard Sketch -> xóa pendingCmd
    Armed_InSketch --> CheckClosure : User bấm Exit Sketch (✓)
    CheckClosure --> LaunchPending3D : closedProfiles().size() >= 1\n-> tự mở pendingCmd (Extrude/Cut/Revolve) với Live 3D Preview!
    CheckClosure --> GapMagnifierAlert : closedProfiles().empty() && nonConstrCurves >= 2\n-> giữ Sketch mở, khoanh vòng tròn đỏ các đầu mút hở & khe hở 0.001..2.0 mm
    GapMagnifierAlert --> CheckClosure : User bấm [✓ Close Gaps (1-Click)] -> closeAllGaps() + Undo
    GapMagnifierAlert --> Armed_InSketch : User bấm Esc / tự sửa tay
```

- **Chi tiết `SketchGapDiagnostics`:**
  - Luôn hiển thị chấm đầu mút hở nhỏ tinh tế (`r = 3.5 px`, viền xanh đậm/lõi trắng) ngay trong lúc vẽ Sketch (bỏ qua nét Construction) để thấy khe hở sớm kiểu Onshape/Fusion.
  - Khi bấm `Check Sketch / Repair Gaps` hoặc vướng `0` miền kín lúc gọi `Extrude/Cut/Revolve`:
    - `diagnoseOpenContours(sketch, maxGapMm = 2.0)` phát hiện: (1) cặp đầu mút hở cách nhau `1e-4..2.0 mm`, (2) đầu mút tự do đơn lẻ (`> 2.0 mm`), (3) đoạn vi mô `< 0.05 mm`, (4) đường trùng đè `<= 0.02 mm`.
    - `SketchGapMagnifierOverlay` vẽ vòng tròn kính lúp đỏ cam (`#EF4444`, bán kính `18 px`, có crosshair + nhãn `"Gap 0.28 mm"`) quanh từng điểm lỗi + pill hành động **`[✓ 1-Click Close Gaps]`**.
    - Nếu người dùng có biên dạng hở chủ ý (như gân hình chữ L) muốn Extrude vách mỏng: hiển thị thêm chú thích nhẹ *(gợi ý: vẽ khép kín hoặc chờ `Thin Feature` ở Chặng `B-2`)*.

---

### 2.6. `B1-06` — Hoàn thiện Bộ Vẽ 2D, Direct Canvas Pick & `Enter` Repeat Last Command

1. **FSM `Line` nâng cấp (`SketchDrawToolOps`):**
   - `Ready` → LMB Down tại `P0`:
     - Nếu LMB kéo `>= 12 px` rồi LMB Up tại `P1`: tạo **1 đoạn đơn `(P0, P1)`** + `QUndoCommand` → quay ngay về `Ready` (*Click-Drag single segment*).
     - Nếu LMB Up `< 12 px`: sang `Chaining_Line` với `chainStart = P0`, `lastPt = P0`.
   - Trong `Chaining_Line`:
     - Bấm phím **`A`** (khi đã có ít nhất 1 đoạn trước đó để có vector tiếp tuyến `tPrev`), **HOẶC** rê chuột đi xa `> 18 px` rồi quay về chạm vùng `<= 8 px` quanh `lastPt` rồi kéo ra → chuyển sang `Chaining_TangentArc`!
     - LMB Click tại `P_next`:
       - Kiểm tra Double-Click (`< 350 ms && < 6 px` từ điểm cuối vừa đặt): **End Chain** không sinh đoạn dài `0 mm`!
       - Commit đoạn thẳng `(lastPt, P_next)` + Auto-Relation (`H/V/⊥///Origin/Midpoint`) + **`SketchEntitiesUndoCommand` riêng cho đoạn này**!
       - Nếu `P_next` trùng `chainStart` (hoặc khép kín đỉnh sẵn có bậc `>= 1`): **Auto-Close** → quay về `Ready` (giữ `Line` tool bật)!
       - Ngược lại: `lastPt = P_next`, tiếp tục `Chaining_Line`.
   - Trong `Chaining_TangentArc`:
     - Bấm phím **`A`** quay lại `Chaining_Line`.
     - Tính tâm & bán kính cung tròn tiếp tuyến với `tPrev` đi qua `lastPt` và `cursor2D` (xử lý chuẩn CCW ở Mục 3).
     - LMB Click đặt cung → commit `SketchArc` + ràng buộc `Tangent` + `QUndoCommand` → tự quay lại `Chaining_Line` từ đầu mút mới của cung (hoặc **Auto-Close** nếu chạm `chainStart`)!
   - `Ctrl+Z` trong lúc đang chuỗi: lùi đúng 1 đoạn vừa vẽ, tự đồng bộ lại `lastPt` về đỉnh cuối trước đó!
2. **`Corner Rectangle` Fix & `Midpoint Line`:**
   - `SketchTool::Rectangle`: sửa preview thành **khung hình chữ nhật 4 cạnh rõ nét** (xóa lỗi gọi `showPreviewLine` 1 đường chéo ở `SketchInteractorStyle.cpp:556`); khi đặt xong tạo 4 cạnh + **gắn đủ `Horizontal` (trên/dưới) + `Vertical` (trái/phải)** + `QUndoCommand`.
   - `Midpoint Line` (`sketch.midpoint_line`, nằm trong flyout `Line ▾`): Click `M` → kéo ra `P2` → preview 2 phía đối xứng `P1 = 2M - P2` đến `P2` → commit `Line(P1, P2)` + `Point M` + `SLVS_C_AT_MIDPOINT(M, Line)` + Auto-Relation + `QUndoCommand`.
3. **Flyout `Arc ▾` (`3-Point Arc` / `Tangent Arc` / `Centerpoint Arc`):**
   - `3-Point Arc` (`sketch.arc_3pt`): Click `Start` (Point Snap) → Click `End` (Point Snap) → di chuột chỉnh độ võng `MidPt` (preview cung đi qua đúng 3 điểm) → Click commit CCW `SketchArc` + `QUndoCommand`.
   - `Tangent Arc` (`sketch.arc_tangent`): Click đầu mút tự do của `Line`/`Arc` có sẵn (tự đọc vector tiếp tuyến `T`) → di chuột kéo cung tiếp tuyến → Click commit CCW `SketchArc` + `Tangent` constraint + `QUndoCommand`.
   - `Centerpoint Arc` (`sketch.arc`): bổ sung `tryPointSnap` cho đủ 3 click + chiếu `End` lên đường tròn `(Center, |Start - Center|)` trước `addArc` + `QUndoCommand`.
4. **`Sketch Point`, `Split Entities` & Kéo trực tiếp `Line` / `Circle`:**
   - `Sketch Point` (`sketch.point`): click thêm điểm (có Snap Origin/Midpoint/Curve) + `QUndoCommand`.
   - `Split Entities` (`sketch.split`): hover hiện dấu cắt chữ thập `×` màu cam trên `Line`/`Arc`/`Circle`; click chia tại điểm chiếu (Line → 2 Line; Arc → 2 Arc; Circle → 2 bán cung `Arc`) + `QUndoCommand`.
   - Direct Drag (chế độ `Select`): nắm thân `SketchLine` (`t ∈ [0.15, 0.85]`) kéo tịnh tiến mượt cả 2 đầu mút 60 FPS qua `SketchSolver`; nắm viền `SketchCircle` kéo đổi bán kính 60 FPS; thả chuột đóng gói 1 `QUndoCommand`!
5. **Direct Canvas Pick + Live Preview (`SketchModifyCanvasDriver`):**
   - `Fillet 2D` & `Chamfer 2D`: click trực tiếp nhiều đỉnh góc hoặc cặp 2 cạnh trên canvas → `Selection Chips` + preview cung/vát màu vàng & `Virtual Sharp` cam nét đứt trước `OK`.
   - `Mirror 2D`: 2 `PickSlotField` thật (`Entities to Mirror` + `Mirror About` click trực tiếp `Centerline`) + ghost preview nét phản chiếu + gắn ràng buộc **`Symmetric`** thật.
   - `Pattern 2D`: `PickSlotField` chọn `Seeds`, click trực tiếp điểm/Origin làm `Pattern Center` (Circular), hiển thị ghost preview toàn mảng + **chấm tròn cam/đỏ `Skip`** trên từng bản sao để click ẩn/hiện tức thì!
6. **`Enter` = `Repeat Last Command` (`RepeatLastCommandTracker`):**
   - Lưu `m_lastRepeatableCmd3D` và `m_lastRepeatableCmd2D` (loại trừ `undo`, `redo`, `rebuild`, `save`, `open`, `exit_or_new`).
   - Khi nhấn `Return`/`KP_Enter` ở trạng thái rảnh (focus không nằm trong `QLineEdit`/`QSpinBox`/`QComboBox`/IME, không có dialog/popup/tool/card nào đang mở): kích hoạt lại lệnh gần nhất tương ứng ngữ cảnh 2D hay 3D!

---

## 3. Ma trận Bài toán Hình học Biên & An toàn SolveSpace (`Edge-Case Matrix`)

| # | Bài toán biên / Rủi ro | Phân tích toán học & mã nguồn `solvespace` thực tế | Giải pháp phòng vệ bắt buộc & Kiểm thử TDD |
|---|---|---|---|
| **E1** | **Dấu của `SLVS_C_PT_LINE_DISTANCE` làm lật điểm qua đường thẳng** | Đã xác minh tại `constrainteq.cpp:107-123`: trong 2D workplane, `PointLineDistance` trả về **giá trị có dấu** `(dv*(ua-u) - du*(va-v)) / m`. Nếu điểm ở phía âm mà truyền `+val`, SolveSpace sẽ lật bật điểm sang phía đối diện! | Tính sẵn `sign = (signedDist < 0.0) ? -1.0 : +1.0` khi tạo kích thước, lưu `DimensionInfo::constraintSign`, truyền `sign * std::abs(newVal)` cho `SketchSolver`. Test: sửa `40 → 60 mm` ở cả 2 phía của đường thẳng, xác nhận không bao giờ đổi phía! |
| **E2** | **Góc nhọn / tù 4 góc phần tư & kỳ dị `0° / 180°` của `SLVS_C_ANGLE`** | `constrainteq.cpp:891-911`: `other = 1` đảo dấu vector `ae` (góc bù `180° - θ`). Khi `θ → 0°` hoặc `180°`, đạo hàm `d(cos θ)/dθ = -sin θ → 0` gây suy biến Jacobian. | Tự động phân 4 cung phần tư quanh giao điểm `I`, lưu `angleSupplementary = (other == 1)`. Kẹp `angle ∈ [0.5°, 179.5°]`; nếu 2 đoạn song song (`|cross| <= sin(0.5°)`) chuyển ngay sang `Parallel Distance` thay vì `Angle`. |
| **E3** | **Khoảng cách `ΔX` / `ΔY` trên mặt Sketch nghiêng 3D (`37°`)** | `constrainteq.cpp:283-293`: `SLVS_C_PROJ_PT_DISTANCE` chiếu `(pB - pA)` lên vector đơn vị của `entityA` trong hệ tọa độ workplane. | Dựng 2 đoạn đơn vị cố định `uAxisSeg (0,0)→(1,0)` và `vAxisSeg (0,0)→(0,1)` trong nhóm **`WORKPLANE_GROUP_ID = 1`** (không tăng biến tự do của `GROUP_ID = 2`). Giữ `constraintSign` để `ΔX/ΔY` luôn đúng hướng trên mọi mặt phẳng 3D nghiêng. |
| **E4** | **`Centerline + Line/Point` nhân đôi `Ø 2×` (`Revolve`)** | Đường kính tiện = `2 × |PT_LINE_DISTANCE|`. Nếu line thứ 2 không song song `Centerline`, chỉ ràng buộc 1 đầu mút sẽ làm đường thẳng xoay lệch. | Nếu entity2 là `Point`: `PT_LINE_DISTANCE(pt, cline, sign * 0.5 * diam)`. Nếu entity2 là `Line` song song `Centerline`: thêm `SLVS_C_PARALLEL(line, cline)` + `PT_LINE_DISTANCE(line.start, cline, sign * 0.5 * diam)`. Nếu không song song → tự rơi về đo `Angle`! |
| **E5** | **`Shift` đo mép `Min / Max` của `Circle` / `Arc`** | Nếu chỉ trừ hằng số `R` tĩnh (`dist_center = d + R`), khi đổi `Ø` đường tròn sau này sẽ sai khoảng hở tiếp tuyến! | Dùng điểm phụ trợ `ptTan` (`SLVS_E_POINT_IN_2D`) đặt trên `Circle/Arc` (`PT_ON_CIRCLE`), ràng buộc bán kính `center→ptTan` vuông góc đường thẳng (hoặc cộng tuyến trục tâm–tâm / song song trục `U/V`), khởi tạo đúng phía `Min` hoặc `Max`, rồi ràng buộc khoảng cách từ `ptTan`. Chặn `val <= 1e-4` (gợi ý dùng `Tangent`). |
| **E6** | **`SLVS_C_SYMMETRIC_LINE` xoắn `180°` hoặc trục suy biến** | `constrainteq.cpp:806-835`: sinh 2 phương trình (`⊥` & tổng khoảng cách có dấu `= 0`). Nếu `ptA == ptB` hoặc trục dài `0` sẽ không hội tụ; nếu ghép sai cặp đầu mút của 2 Line sẽ lật ngược đoạn thẳng! | Guard `ptA != ptB`, `axisLen > 1e-4`. Với 2 Line + 1 Axis: phản xạ `L1.start` qua trục thành `R0`, chọn đầu mút gần `R0` nhất của `L2` làm cặp đối xứng thứ 1, đầu còn lại làm cặp thứ 2! |
| **E7** | **Tự giao / sụp đổ / hở vòng trong `Offset 2D` chuỗi hở & kín** | Offset vào trong vượt quá chiều dài cạnh hoặc bán kính cung (`R - d <= 0`) gây đảo chiều cạnh hoặc tự giao cắt vòng. | Kiểm tra từng bước: `newR > 1e-3`, `(ePt - sPt)·dir > kGeomTol`, kiểm tra tự giao toàn cục `hasLoopSelfIntersection()`, và kiểm tra diện tích kín cho vòng đóng. Khi sụp đổ trả mã lỗi tường minh `ERR_OFFSET_COLLAPSED` (không để sinh nét hỏng). |
| **E8** | **Chiều `CCW` của `SketchArc` trong `Line A-Arc`, `3-Pt Arc`, `Tangent Arc`** | `SketchVisualizer::createArcActor` & `ClosedProfileMath` quy ước mọi `SketchArc(center, start, end)` quét **ngược chiều kim đồng hồ (`CCW`)** từ `start` đến `end`. Nếu truyền điểm theo chiều `CW`, cung sẽ vẽ vòng bù `360° - θ` sai hoàn toàn! | Hàm chung `SketchDrawAndSplitOps::createOrientedArc(sketch, center, startPt, endPt, wantCCW)`: kiểm tra tích có hướng tiếp tuyến / điểm giữa; nếu cung mong muốn là `CW` thì gọi `sketch.addArc(center, endPt, startPt)` (và trả về đúng `actualEndPoint` để chuỗi `Line` tiếp tục đúng đầu mút!), đồng thời chiếu chính xác `|start-center| == |end-center| <= 1e-6 mm` để SolveSpace hội tụ tức thì! |
| **E9** | **Over-defined Conflict Recovery & Chống `abort()` SolveSpace** | Thêm kích thước hoặc ràng buộc trùng thừa làm `Slvs_Solve` trả `SLVS_RESULT_INCONSISTENT` (2-stage diagnostic bật `conflictingConstraintIds`). | Luôn giải qua `Slvs_Solve(&sys, GROUP_ID)` (đã có `Platform::FreeAllTemporary()` và mutex tiến trình). Smart Dim có đường thoát **`Make Driven (Reference)`** (không thêm constraint vào solver); mọi ràng buộc lỗi hiện huy hiệu đỏ bấm `Delete` xóa lẻ được ngay hoặc `Ctrl+Z` khôi phục toàn vẹn snapshot. |
| **E10** | **Tương thích ngược `.tcproj` v2 & `CadTransaction` Undo/Redo** | File `.tcproj` cũ không có khóa `entity3Id`, `constraintSign`, `angleSupplementary`, `anchorMode1/2`, `expression`. | Mọi khóa JSON mới đều đọc với `required = false` và giá trị mặc định an toàn (`entity3Id = -1`, `constraintSign = 1.0`, `angleSupplementary = false`, `anchorMode = 0`). `SketchStateSnapshot` & `SketchSnapshot` bảo toàn đủ 100% trường mới qua mọi lần Undo/Redo. |

---

## 4. Lộ trình Thực thi Theo 6 Lát Cắt Dọc TDD (`B1-S1 .. B1-S6`) & Cổng Nghiệm thu `G-B1`

Mỗi lát cắt thực hiện nghiêm ngặt theo chu trình **RED (viết test fail đúng lý do) → GREEN (hiện thực tối thiểu sạch 4 tầng) → REFACTOR (kiểm soát số dòng & `check_guardrails.ps1` = Exit 0) → Full CTest Release**.

### Lát `B1-S1`: Lõi Solver & `Smart Dimension` Đa ngữ cảnh Không Chặn (`B1-01`)
- **Phạm vi:**
  - Layer 1/2: Mở rộng `ConstraintTypes.h`, `SketchSolver.{h,cpp}`, `SketchSolverImpl.h`, `SketchSolverSystemBuilder.cpp` (`uAxisSeg/vAxisSeg`, `HorizontalDistance`, `VerticalDistance`, `Symmetric`, `Collinear`, `LineLineDistance`, `Min/Max` tangent aux point, signed `PT_LINE_DISTANCE`); mở rộng `DimensionInfo.h`, `Sketch.{h,cpp}`, `SketchDimensions.cpp`; tách `ProjectSerializerV2SketchCodec.cpp` & cập nhật `CadTransactionCodec.cpp`; tạo `SketchSmartDimensionOps.{h,cpp}`.
  - Layer 3/4: Tạo `SketchDimensionVisualBuilder.{h,cpp}` (rút `SketchVisualizer.cpp` xuống `<= 1210`), `SketchInlineDimModifyPill.{h,cpp}`, `SketchSmartDimensionDriver.{h,cpp}`; gỡ bỏ **100% `QInputDialog::getDouble`** trong `SketchInteractorStyle.cpp` (rút xuống `<= 640`).
- **TDD RED → GREEN (`tests/Unit/test_b1_smart_dimension.cpp`):**
  1. Đo `ΔX`, `ΔY`, `Aligned` của 1 đoạn nghiêng trên mặt phẳng nghiêng `37°` → sửa giá trị kiểm tra tọa độ nghiệm đúng `<= 1e-4 mm`.
  2. Đo `Angle` giữa 2 đoạn cắt nhau ở cả góc nhọn (`35°`) & góc tù (`145°`) → sửa `35° → 50°` & `145° → 120°` đúng góc phần tư không lật.
  3. Đo `Parallel Distance` giữa 2 đoạn song song ở cả 2 phía dấu dương/âm → sửa `20 → 35 mm` không lật phía!
  4. Đo `Centerline + Line/Point` tự nhận `Diametral (Ø 2×)` khi con trỏ vượt sang phía đối diện → sửa `Ø80 → Ø100` dịch cạnh đúng `40 → 50 mm`.
  5. Đo `Shift Min/Max` từ `Line` tới `Circle` và giữa 2 `Circle` → đổi đường kính đường tròn sau đó xác nhận khoảng hở tiếp tuyến `Min/Max` vẫn giữ nguyên `<= 1e-3 mm`!
  6. Biểu thức `NumericExprParser` (`"120/2"`, `"45+12.5"`, `"1 in"`, chuỗi lỗi `"10/0"` bị từ chối sạch).
  7. Kích thước Over-defined → chuyển `Make Driven (Reference)` không gây lỗi solver + hiển thị `"(...)"` + `.tcproj` v2 round-trip & Undo/Redo sạch.
  8. Test FSM `SketchSmartDimensionDriver`: Click Entity #1 KHÔNG chặn dialog, cho phép Click Entity #2 đặt góc/khoảng cách!

### Lát `B1-S2`: Ràng buộc Thủ công, `In-Context Relation Popup` & Huy hiệu Click-to-Delete (`B1-02`)
- **Phạm vi:**
  - Layer 2: Tạo `SketchRelationOps.{h,cpp}` (ma trận lọc ngữ cảnh + chống xoắn `Symmetric` 2 Line + `Collinear` + `Concentric` + `Midpoint` + `Tangent` + `Equal` + `Fix`).
  - Layer 4: Tách `SketchConstraintHelpers.{h,cpp}` (rút `SketchConstraintController.cpp` xuống `<= 460`); tạo `SketchInContextRelationPopup.{h,cpp}`, `SketchRelationBadgeOverlay.{h,cpp}`, `SketchRelationPopupController.{h,cpp}`; chuyển vẽ huy hiệu sang `SketchRelationBadgeOverlay` (giảm `SketchFastOverlay.cpp` xuống `<= 495`); bổ sung nút `Add Relation` (chế độ chọn nối tiếp kiểu Onshape) lên Tab `Sketch`.
- **TDD RED → GREEN (`tests/Unit/test_b1_relations_and_badges.cpp`):**
  1. Kiểm tra ma trận `evaluateValidRelations` cho đủ 10 tổ hợp (1 Line, 2 Lines, 2 Points, Pt+Line, Line+Circle, 2 Circles, 2 Points+Centerline, 2 Lines+Centerline, 2 Circles+Centerline, tổ hợp không hợp lệ).
  2. Test `Symmetric` 2 điểm qua Centerline nghiêng `30°` và 2 cạnh đối xứng (xác nhận không xoắn `180°`, khoảng cách đối xứng sai số `<= 1e-4 mm`).
  3. Test `Collinear`, `Concentric`, `Midpoint`, `Tangent`, `Equal` giải hội tụ sạch `SLVS_RESULT_OKAY` + Zero `abort()` trên trường hợp suy biến (trục dài `0`, 2 điểm trùng).
  4. Test Widget `SketchInContextRelationPopup` (tự kẹp biên trong `1366×768`, tránh `FloatingCommandCard`, ẩn khi chuột rời `> 120 px`) & `SketchRelationBadgeOverlay` (hit-test chọn huy hiệu + `Delete` xóa đúng 1 ràng buộc kèm `QUndoStack` Undo/Redo khôi phục nguyên vẹn).

### Lát `B1-S3`: `Offset Entities 2D` Chuẩn SOLIDWORKS × Onshape (`B1-03`)
- **Phạm vi:**
  - Layer 2: Tạo `SketchChainOffsetOps.{h,cpp}` (`collectConnectedChain`, `computeOffsetPreview`, `commitOffsetChain` hỗ trợ Single / Open Chain L-U / Closed Loop, `Reverse`, `Bi-directional`, `Cap Ends Arcs/Lines`, `Make Base Construction`, guard `ERR_OFFSET_COLLAPSED`).
  - Layer 3/4: Tách `SketchOffset2DTool.{h,cpp}` khỏi `SketchFabTools.cpp` (`530 → 425` dòng), tạo `SketchOffsetCanvasDriver.{h,cpp}` (click chọn chuỗi trực tiếp trên canvas, preview vàng + mũi tên kéo khoảng cách/đảo chiều).
- **TDD RED → GREEN (`tests/Unit/test_b1_offset_chain_and_caps.cpp`):**
  1. Chuỗi hở chữ **L** (2 đoạn vuông góc) + `Select Chain` + `Offset 5 mm` → tạo đúng chuỗi chữ L nối góc vuông khít, không bị lỗi `NO_CLOSED_PROFILE`!
  2. Chuỗi hở chữ **U** (Line + Arc + Line) + `Bi-directional 4 mm` + `Cap Ends = Arcs` → `ClosedProfileFinder` phát hiện đúng **`1` miền kín hợp lệ**, `Sketch::toFace()` qua `BRepCheck_Analyzer::IsValid() == true`, diện tích khớp công thức giải tích `<= 0.1 mm²`!
  3. Chuỗi hở 1 đoạn thẳng + `Bi-directional 6 mm` + `Cap Ends = Lines` → ra đúng hình chữ nhật kín `L × 12 mm`, Extrude thành khối solid hợp lệ!
  4. Biên dạng kín (hình chữ nhật / tròn) + `Reverse` + `Make Base Construction` → vòng gốc chuyển thành Construction, vòng offset thành biên dạng kín chính.
  5. Trường hợp biên suy biến: offset vào trong vượt quá nửa chiều rộng hoặc bán kính cung → trả `ERR_OFFSET_COLLAPSED`, giữ nguyên Sketch không thay đổi.
  6. Đảm bảo `SketchFabOps::offsetClosedProfile2D` cũ vẫn pass 100% (`test_sketch_fab_and_smart_fit`).

### Lát `B1-S4`: Quét chọn Khung chữ nhật 2 Chiều (`B1-04`)
- **Phạm vi:**
  - Layer 3: Tạo `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/BoxSelectionMath.h` + `src/.../BoxSelectionMath.cpp`.
  - Layer 4: Tạo `src/app/ViewportBoxSelectController.{h,cpp}` gắn `eventFilter` trên `VTKViewerWidget` (không tăng dòng `VTKViewerWidget.{h,cpp}` và `SketchInteractorStyle.cpp`), hỗ trợ `Sketch 2D` (kèm mini bar `[Construction | Mirror | Pattern | Delete]` sau thả) và `3D Part` (`Shift` thêm / `Ctrl` đảo / `Esc` hủy / `< 5 px` pass-through click đơn).
- **TDD RED → GREEN (`tests/Unit/test_b1_box_selection.cpp`):**
  1. `BoxSelectionMath`: đoạn thẳng nằm trọn trong khung → trúng cả `Window` & `Crossing`; đoạn thẳng cắt chéo biên khung → **KHÔNG** trúng `Window` (`L→R`), **TRÚNG** `Crossing` (`R→L`); đường tròn/cung tròn chạm biên khung → chỉ trúng `Crossing`.
  2. Kiểm tra ngưỡng kéo `< 5 px` không kích hoạt Box Selection; `Esc` lúc đang kéo giữ nguyên tập chọn cũ.
  3. Kiểm tra `Shift` (cộng thêm) & `Ctrl` (đảo chọn) trên tập nhiều thực thể Sketch 2D và trên nhiều `Active` Solid Bodies 3D.

### Lát `B1-S5`: Luồng `Tool-First` & `Open Contour / Gap Magnifier` (`B1-05`)
- **Phạm vi:**
  - Layer 2: Tạo `SketchGapDiagnostics.{h,cpp}` (`diagnoseOpenContours`, `closeAllGaps` có bảo vệ điểm `Fixed` & xóa đoạn vi mô / nét trùng).
  - Layer 4: Tạo `SketchGapMagnifierOverlay.{h,cpp}` & `ToolFirstWorkflowCoordinator.{h,cpp}`; thêm nút `Check / Repair Gaps` lên Ribbon `Sketch` (nhóm `Modify`).
- **TDD RED → GREEN (`tests/Unit/test_b1_toolfirst_and_gaps.cpp`):**
  1. Hình chữ nhật có 1 khe hở siêu nhỏ **`0.15 mm`** (mắt thường không thấy): `ClosedProfileFinder` trả `0` miền; `diagnoseOpenContours` phát hiện đúng `1` micro-gap (`0.15 mm ± 1e-4`) & `2` open endpoints; `closeAllGaps(sk, 2.0)` gộp khít bằng `Coincident` → `ClosedProfileFinder` trả **`1` miền kín**, `Sketch::toFace()` hợp lệ!
  2. Trường hợp 1 đầu mút của khe hở đang bị `Fixed` → `closeAllGaps` kéo đầu tự do về đầu `Fixed`, `sketch.solve()` trả `true` không over-defined!
  3. Phát hiện & dọn đoạn vi mô `< 0.05 mm` và nét chồng trùng; bỏ qua hoàn toàn nét `Construction`.
  4. Test FSM `ToolFirstWorkflowCoordinator`: gọi `part.extrude` khi `0` sketch → kích hoạt `pendingPlaneSelection` (không mở lỗi đỏ) → chọn `Front Plane` → mở Sketch → vẽ kín → `onCloseSketch()` tự nhảy sang `part.extrude`; kiểm tra `Esc` hủy chuỗi sạch không rò trạng thái.

### Lát `B1-S6`: Hoàn thiện Bộ Vẽ 2D, Direct Canvas Pick & `Enter` Repeat Last Command (`B1-06`)
- **Phạm vi:**
  - Layer 2: Tạo `SketchDrawAndSplitOps.{h,cpp}` (`computeTangentArcGeometry`, `createOrientedArc`, `computeThreePointArc`, `addCornerRectConstrained`, `addMidpointLine`, `splitEntityAtPoint`).
  - Layer 4: Tạo `SketchDrawToolOps.{h,cpp}`, `SketchModifyCanvasDriver.{h,cpp}`, `RepeatLastCommandTracker.{h,cpp}`, `StageB1SketchWiring.{h,cpp}`; cập nhật `SketchInteractorStyle.{h,cpp}` (rút gọn `<= 640`), `SketchActiveToolIndicator.{cpp}`, `SketchActiveToolBridge.cpp`, `ModernRibbonSpecs.cpp` (flyout `Line ▾` gồm `Line / Centerline / Midpoint Line`, flyout `Arc ▾` gồm `3-Point Arc / Tangent Arc / Centerpoint Arc`, thêm `Point`, `Split`, `Add Relation`, `Check Gaps`), thêm 7 icon SVG chuẩn `FusionSvgRenderer` (zero Arc `A`).
- **TDD RED → GREEN (`tests/Unit/test_b1_draw_tools_and_repeat.cpp`):**
  1. `Line A-Arc` (cả rẽ trái CCW lẫn rẽ phải CW): kiểm tra cung tạo ra quét đúng góc nhỏ tiếp tuyến (không bao giờ lộn ngược `360° - θ`), bán kính khớp `|S-C| == |E-C| <= 1e-6`, giải SolveSpace `OK`, nối kín về `P0` ra `1` `ClosedProfile` hợp lệ!
  2. `Corner Rectangle` tạo đủ 4 cạnh + 4 ràng buộc `H/V`, kéo 1 đỉnh góc vẫn giữ nguyên 4 góc vuông `90°`!
  3. `Midpoint Line`: tạo đối xứng qua tâm `M`, kéo 1 đầu mút thì đầu kia di chuyển đối xứng quanh `M` (`SLVS_C_AT_MIDPOINT`).
  4. `3-Point Arc` (CCW, CW, từ chối 3 điểm thẳng hàng sạch) & `Tangent Arc` (tiếp tuyến từ đầu mút `Line` & `Arc`).
  5. `Split Entities`: chặt `Line` tại `t=0.4` thành 2 đoạn tổng chiều dài bất biến; chặt `Arc` thành 2 cung tổng góc quét bất biến; chặt `Circle` thành 2 bán cung khép kín diện tích bất biến!
  6. `SketchModifyCanvasDriver`: test headless chọn 2 đỉnh `Fillet 2D` có preview vàng; `Mirror 2D` chọn 2 slots + sinh ràng buộc `Symmetric`; `Pattern 2D` click skip instance #2 + đồng bộ danh sách skip.
  7. `RepeatLastCommandTracker`: lưu/lặp lại lệnh đúng ngữ cảnh 2D/3D, bỏ qua `Undo/Redo/Save`, không cướp phím `Enter` khi `QLineEdit` đang focus.

---

### 4.1. Lệnh Xác minh Tự động Bắt buộc Sau Mỗi Lát & Trước Cổng `G-B1`

```powershell
# 1. Build Release bằng CMake x64 chuẩn
& "C:\Program Files\CMake\bin\cmake.exe" --build out/vscode-build --config Release

# 2. Chạy Guardrails kiến trúc (bắt buộc Exit 0, 0 violations, MainWindow.cpp == 380)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1 -RepoRoot c:\Users\PC\Documents\stl_CAD

# 3. Chạy toàn bộ bộ test mới B1 + 5 bộ test hồi quy lõi + Full CTest Release (92 + 6 = 98/98 PASS)
& "C:\Program Files\CMake\bin\ctest.exe" --test-dir out/vscode-build -C Release -R "B1|CadUxWave|SolidWorksUxPolish|SwParity|SketchFab|DesktopUiV2|SketchSolver|ArchitectureGuardrails" --output-on-failure
& "C:\Program Files\CMake\bin\ctest.exe" --test-dir out/vscode-build -C Release --output-on-failure
```

### 4.2. Kịch bản Nghiệm thu Sống Computer Use cho Cổng `G-B1` (`1366×768`, cả `Photo Booth` & `Dark Sky`)

Lưu toàn bộ bằng chứng ảnh tại `debug_output/stage-b-1-verify/` và kiểm tra trực tiếp từng tấm ảnh bằng `read_file` (sau đó gọi `ControlStatus(release=true)`):

1. **`b1-01-toolfirst-extrude.png` (Photo Booth):** Mở mới `TubeCAD.exe` (0 Sketch) → bấm ngay **`Extruded Boss`** → xác nhận **KHÔNG có hộp lỗi đỏ `[NO_SKETCH]`**, hiện nhắc chọn mặt + bật sáng Front/Top/Right Plane → click `Front Plane` → vào thẳng `Sketch 2D` (`Normal To`).
2. **`b1-02-line-a-arc-and-corner-rect.png`:** Vẽ chuỗi `Line` → bấm **`A`** tạo cung tròn `Tangent Arc` → nối kín về điểm đầu (tự ngắt chuỗi, tô bóng xanh miền kín) → bấm `Ctrl+Z` xác nhận lùi đúng 1 đoạn cuối rồi `Ctrl+Y` khôi phục; vẽ `Corner Rectangle` xác nhận preview **4 cạnh** (không còn 1 nét chéo) và gắn đủ huy hiệu `—` / `|`.
3. **`b1-03-smart-dim-nonblocking-angle-expr.png`:** Bấm **`Smart Dimension`** → click cạnh nghiêng #1 (xác nhận **KHÔNG có cửa sổ `QInputDialog` Win32**) → di chuột thấy `ΔX / ΔY / Aligned` đổi động → click cạnh nghiêng #2 → di chuột thấy cung đo **Góc (`°`)** đổi theo 4 góc phần tư → click đặt vị trí → gõ công thức **`90/2`** vào `SketchInlineDimModifyPill` → `Enter` xác nhận góc giải về đúng `45.0°`! Tiếp tục đo `Centerline + Line` vượt sang bên kia hiện **`Ø 2×`**!
4. **`b1-04-incontext-relation-popup-and-badge-delete.png`:** `Ctrl+Click` chọn 2 đường thẳng (hoặc bật `Add Relation` click nối tiếp) → chụp `SketchInContextRelationPopup` nổi sát chuột `[// | ⊥ | = | ≡]` không cắt mép ở `1366×768` → bấm **`=` (Equal)** → hover huy hiệu xanh `=` thấy 2 cạnh sáng cam → click huy hiệu `=` và bấm **`Delete`** xác nhận gỡ lẻ đúng 1 ràng buộc!
5. **`b1-05-offset-open-chain-cap-ends.png`:** Vẽ chuỗi nét hở chữ **L** → mở **`Offset Entities`** → click trực tiếp chuỗi chữ L trên canvas (không còn ô `Profile #`) → thấy **Live Preview vàng + mũi tên kéo** → bật **`Bi-directional`** + **`Cap Ends: Arcs`** → bấm `✓` → xác nhận rãnh chữ L tự tô bóng xanh kín Extrude được ngay!
6. **`b1-06-box-select-window-vs-crossing.png`:** Ở chế độ `Select`, kéo LMB `Trái → Phải` thấy **khung xanh dương nét liền** (chỉ chọn hình nằm trọn bên trong, không xoay camera) → kéo LMB `Phải → Trái` thấy **khung xanh lá nét đứt** (chọn mọi nét chạm biên) + hiện mini action bar ngay góc khung chọn.
7. **`b1-07-gap-magnifier-1click-close.png`:** Vẽ hình chữ nhật cố tình hở khe `0.3 mm` → bấm `Check / Repair Gaps` (hoặc bấm `Exit Sketch` trong chuỗi Tool-First) → chụp vòng tròn kính lúp đỏ cam phóng đại đúng đầu mút hở + bấm **`[✓ Close Gaps]`** xác nhận khép kín tức thì và nhảy thẳng sang **3D Extrude Live Preview**!
8. **`b1-08-modify-canvas-pick-and-darksky.png` (`Dark Sky`):** Đổi sang theme **`Dark Sky`** → kiểm tra tương phản `SketchInlineDimModifyPill`, `SketchInContextRelationPopup`, `SketchRelationBadgeOverlay`, `SketchGapMagnifierOverlay`, Direct Pick `Fillet 2D` (click 2 đỉnh góc + preview vàng), `Mirror 2D` (2 Selection Chips + ghost preview), `Pattern 2D` (click chấm `Skip`), và bấm **`Enter`** lúc rảnh lặp lại lệnh vừa dùng!

---

## 5. Các Quyết định Thiết kế Then chốt Cần Chốt Trước Khi Mở Khóa Code

Trước khi bắt đầu triển khai Lát `B1-S1`, cần bạn xác nhận **4 điểm thiết kế sau** (phương án đề xuất đã tích hợp sẵn trong kế hoạch):

1. **Tương tác chuột trái (LMB Drag) trên vùng trống ở chế độ `3D Part` (`B1-04`):**
   - *Đề xuất (Chuẩn SOLIDWORKS):* Trong **cả `Sketch 2D` lẫn `3D Part` (`Idle3D`)**, kéo LMB trên vùng trống = **Quét chọn khung 2 chiều (`Window L→R` / `Crossing R→L`)**; xoay camera dùng **MMB Drag** (và giữ **`Alt + LMB Drag`** làm phím xoay dự phòng cho laptop/touchpad).
   - *Phương án khác:* Chỉ bật LMB Box Select trong `Sketch 2D`, còn trong `3D Part` dùng `Shift/Ctrl + LMB` để tránh đổi thói quen xoay chuột trái của người không có chuột giữa.
2. **Xử lý khi kích thước `Smart Dimension` gây Over-Defined (`B1-01`):**
   - *Đề xuất (Chuẩn SOLIDWORKS):* Tự động bật thanh chọn gọn ngay trên `Inline Modify Pill`: **`[Make Driven (Reference)]`** *(mặc định gợi ý — hiển thị ngoặc xám `(45.00)`)* | **`[Undo]`** | **`[Keep & Highlight Conflicts]`**.
3. **Hành vi `Tool-First` khi bấm `Extrude / Cut / Revolve` mà trong tài liệu đã có sẵn 1 Sketch kín chưa tiêu thụ (`B1-05`):**
   - *Đề xuất:* Nếu đã chọn sẵn Sketch HOẶC có sẵn Sketch kín chưa bị Feature nào dùng → **vào thẳng `Extrude / Cut / Revolve` cho Sketch đó** (giữ nguyên tốc độ thao tác & `100%` tương thích test hiện hữu); chỉ kích hoạt chuỗi `Tool-First` (*nhắc chọn Plane/Face → mở Sketch → Exit nhảy vào 3D*) khi **chưa có Sketch nào hoặc tất cả Sketch hiện có đều đã bị Feature tiêu thụ**.
4. **Hành vi `Enter` (`Repeat Last Command`) khi đang vẽ dở trong `Sketch 2D` (`B1-06`):**
   - *Đề xuất:* Nếu đang mở ô nhập số `Inline Modify Pill` hoặc `SketchOnScreenNumericPopup` → `Enter` xác nhận giá trị; nếu đang kéo dở chuỗi `Line` → `Enter` ngắt chuỗi (`End Chain`); **chỉ khi rảnh hoàn toàn (`SketchTool::None` / `Idle3D` và focus không ở ô nhập chữ)** → `Enter` lặp lại lệnh vừa dùng gần nhất!
