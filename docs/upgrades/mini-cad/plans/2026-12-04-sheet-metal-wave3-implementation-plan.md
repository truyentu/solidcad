# Kế Hoạch Triển Khai Chi Tiết: Module `Sheet Metal` Wave 3 (`INS-SW-09..12` × `UP-01..UP-06`) — Desktop C++ + WASM + AI Co-Pilot

> **Trạng thái Kế hoạch:** `CLOSED & VERIFIED (SM-S1..SM-S7 — 25/25 Phase 1 Ledger LEVEL-0)` *(User phê duyệt `SM-S1..SM-S7` theo `DEC-SC-037`; toàn bộ 7 lát cắt đã hoàn tất kèm kiểm toán phản biện độc lập, giữ cứng `MainWindow.cpp == 380`, `FeatureRegistry == 17`, `0` Guardrails violations và đối xứng Desktop x64 ↔ WASM `<= 0.01 mm`)*
> **Dành cho agent thực thi:** Tuân thủ bắt buộc `tubecad-architecture-guard`, `tubecad-occt-vtk-handbook`, `tubecad-feature-slice`, `inspire-implement` và `test-driven-development` (`RED -> GREEN -> REFACTOR`).

- **Ngày lập:** `2026-12-04`
- **Chương trình:** `SC-CAD-UPGRADE` — Sheet Metal Wave 3 (`SM-S1` → `SM-S7`)
- **Thẩm quyền thiết kế đóng băng (`B01` — `DEC-SC-036`):**
  - Sổ duyệt bất biến (`12/12` baselines `INS-SW-01..12` `B01` VERIFIED): [APPROVALS.md](../inspire-solidworks/APPROVALS.md)
  - Đặc tả Master & Phiếu Hành Vi 6 Mục (`25/25` Phase 1 + `F06-DEFER-PHASE2`): [SPEC_SHEET_METAL_INSPIRE.md](../specs/SPEC_SHEET_METAL_INSPIRE.md)
  - Sổ cái hậu kiểm 6 Trục (`25/25` `PENDING` → `LEVEL-0`): [DISCREPANCY_LEDGER_SHEET_METAL.md](../DISCREPANCY_LEDGER_SHEET_METAL.md)
  - Bộ bài test định lượng vàng (`17` dương + `7` âm): [GOLDEN_SHEET_METAL_BENCHMARKS.md](../GOLDEN_SHEET_METAL_BENCHMARKS.md)

**Goal:** Hiện thực trọn vẹn 100% phạm vi Phase 1 của module `Sheet Metal` (`25/25` Function IDs thuộc `INS-SW-09..12` `B01`, gồm `25/32` lệnh SOLIDWORKS 2026 + trọn bộ `6/6` nâng cấp `UP-01..UP-06`, tách sạch `7` lệnh `F06-DEFER-PHASE2`), biên dịch chung 1 hạt nhân C++17/OCCT/Eigen thuần cho cả `TubeCAD.exe` (x64) lẫn `tubecad_kernel.wasm` (Emscripten 3.1.56), đồng bộ `TubeScript v3` & AI Co-Pilot `VerifierLoop`, và đạt `LEVEL-0` 100% trên cả 6 Trục kiểm định.

**Architecture:** Tách mới thư viện Tầng 2 thuần headless **`libs/TubeCAD.SheetMetalCore/`** (`0%` VTK, `0%` QtWidgets/QtGui — mô hình song sinh với `libs/TubeCAD.TubeCore/`) chứa toàn bộ toán học uốn `K-Factor/BA/BD`, `BendTree`, tạo hình cánh/góc/mộng/STEP Unfolder, Live Press-Brake DFM (4 luật), `Fold Sim 0..100%` Advisory và xuất DXF 5-layer + `Bend_Tables.csv`. Theo **`DEC-SC-036 (Q3 Phương án A)`**, toàn bộ cụm Sheet Metal nối vào `CadWorkspaceDocument::sheetMetalAssembly()` với giao dịch khả nghịch `WorkspaceDomainOp` (`sheet.*`) và schema `FeatureRegistry::sheetMetalDefinitions()`, **bảo toàn bất biến `FeatureRegistry::allDefinitions().size() == 17` và `MainWindow.cpp == 380` dòng**.

**Tech Stack:** C++17, OpenCASCADE 7.9.0 (`TKBRep/TKTopAlgo/TKBO/TKOffset/TKFillet/TKShHealing/TKDESTEP`), Eigen 3.4.0, Qt 6.8.3 (`Qt6::Core` ở Layer 2; `Qt6::Widgets` ở Layer 4), VTK 9.3.1 (Layer 3), Emscripten `emsdk 3.1.56` (`tubecad_kernel.wasm`), TypeScript + Vitest (`apps/web-lite`), Python 3 (`tools/tubecad-ai-sidecar`, `tools/ai-eval`).

---

## 1. Hàng Rào Kiến Trúc & Ràng Buộc Bất Biến (`Non-Negotiable Invariants`)

1. **Kiến trúc 4 Tầng Phi Chu Trình (`tubecad-architecture-guard`):**
   - `libs/TubeCAD.SheetMetalCore/` thuộc **Tầng 2**: bổ sung `"libs/TubeCAD.SheetMetalCore/"` vào `strictNoGuiOrVtkPrefixes` trong `.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json` — **cấm tuyệt đối** `#include` `VTK`, `QtWidgets`, `QtGui`.
   - `libs/TubeCAD.App/tools/sheetmetal/` tuân thủ `strictNoQtWidgetsPrefixes` & `stubCheckPrefixes` (chỉ dùng `PropertySchema` khai báo, `0` dead stubs).
   - **`src/app/MainWindow.cpp` khóa cứng `== 380` dòng (`0` dòng tăng thêm)**; mọi nối dây UI mới đặt trong `src/app/SheetMetalController.{h,cpp}`, `src/app/SheetMetalUiWiring.{h,cpp}` và `src/app/ModernRibbonSpecs.cpp`.
   - Trần kích thước file mới: **`.h <= 220` dòng**, **`.cpp <= 550` dòng** (mục tiêu `<= 480` dòng), **`0` tăng trần trong `guardrails_baseline.json`**.
2. **Bảo toàn Hồi quy Hiện hành:**
   - Giữ **`FeatureRegistry::allDefinitions().size() == 17`** nguyên vẹn (`Q3` Phương án A); không phá `120/120` Release CTest và `36/36` Vitest hiện hành.
   - `.tcproj` giữ tương thích ngược 100% khi đọc file `v2` & `v3` cũ (khối `"sheetMetal"` tùy chọn trong `v3`).
3. **Biên giới An toàn Công nghiệp (`industrial-domain-safety` & `Q5`):**
   - Mọi công thức uốn và kiểm định DFM dùng đơn vị **mm / độ (`MMGS`)**, dung sai hình học `<= 0.01 mm` (góc `<= 0.01°`, `Tab & Slot <= ±0.05 mm`).
   - `Fold Sim 0%..100%` gắn nhãn tường minh **Advisory Pre-Check** — tuyệt đối không phát sinh G-code/NC máy chấn CNC.
   - `7` lệnh `F06-DEFER-PHASE2` (`Q4`) không đưa nút rỗng lên Ribbon Phase 1; Command Finder `[S]` báo rõ `(Phase 2 Roadmap)`.

---

## 2. Lộ Trình Thực Thi 7 Chặng (`SM-S1` → `SM-S7`)

```mermaid
flowchart LR
    S1["SM-S1\nSheetMetalCore Foundation\nRules, BendMath, BaseFlange\n+ .tcproj v3 Codec"] --> S2["SM-S2\nFlanges & Bends Engine\nEdge/Up-to-STL, Miter,\nHem, Jog, SketchedBend"]
    S2 --> S3["SM-S3\nCorners, Relief, Cuts, Etch,\nTab & Slot (Tube+Sheet)\n& STEP BendGraphUnfolder"]
    S3 --> S4["SM-S4\nFlat Pattern, 4-Rule DFM,\nFold Sim 0..100%, DXF 5-Layer\n& Workspace/VerifierLoop"]
    S4 --> S5["SM-S5\nDesktop Shell UI & Tools\nTab #3 (21 SVG), Pull Mini-Bar,\nInstant3D + Golden Gate INS-SW-09"]
    S5 --> S6["SM-S6\nSimultaneous Tri-View Drawer,\nLive DFM HUD & Fold Sim UI\n(INS-SW-12 Desktop)"]
    S6 --> S7["SM-S7\nWASM Rebuild, TubeScript v3\n(Py <-> TS), Co-Pilot Eval v3\n& inspire-debug 6-Axis Gate"]
```

---

## 3. Phân Rã Nhiệm Vụ Chi Tiết Từng Chặng (`File Map` + `TDD Benchmarks` + `Verification Gate`)

### Chặng `SM-S1` — Nền Tảng Tầng 2: `libs/TubeCAD.SheetMetalCore` (`ShopRuleCatalog`, `BendMath`, `SheetMetalModel`, `BaseFlange / Open Contour / STL FitPlane`, `.tcproj` Codec)

- **Phủ Baseline:** `INS-SW-09 / F02`, `INS-SW-09 / F03`, `UP-02`, `UP-06` (`FitPlane` STL).
- **Files tạo mới (`<= 220` `.h` / `<= 550` `.cpp`):**
  - Create: `libs/TubeCAD.SheetMetalCore/CMakeLists.txt` (mô phỏng `libs/TubeCAD.TubeCore/CMakeLists.txt`, link `Qt6::Core`, `Eigen3::Eigen`, `TubeCAD.Geometry`, `TubeCAD.Scan`, `TubeCAD.Model`, `TKernel..TKFillet`)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/ShopRuleCatalog.h` & `src/ShopRuleCatalog.cpp` (`6` VN presets `SS400-1.5-V12`, `SS400-2.0-V16`, `SS400-3.0-V24`, `SUS304-2.0-V16`, `AL5052-2.0-V16`, `SS400-5.0-V40` + CSV Gauge Table import + `ERR_INVALID_SM_RULE` strict finite validator)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/BendMath.h` & `src/BendMath.cpp` (`computeNeutralOffset`, `computeBendAllowance`, `computeOssb`, `computeBendDeduction`, `solveFlangePositionOffset` đủ 5 vị trí `R71`, `solveLengthDatum` đủ 3 chuẩn `OVS/IVS/Tangent`, `solveJogFlatLength` S-bend `R75`, `solveOpenHemFlatLength` `R74`)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetMetalModel.h` & `src/SheetMetalModel.cpp` (`SheetMetalAssembly`, `SheetMetalPart`, `BendNode`, `SheetOpRecord`, `FlatPatternProjection2D`, `EtchPath2D`, `BendTree` DAG + rollback/suppress)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/BaseFlangeBuilder.h` & `src/BaseFlangeBuilder.cpp` (Closed Sketch planar Base Flange/Tab, Open Sketch Contour Flange sinh tự động `BendNode` tại đỉnh nối góc, hỗ trợ `SketchHostSupport` trên `FitPlane / Live Section` STL, `Mid-Plane / Blind / Two-Dir`, `Reverse Thickness Side`)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetMetalCodec.h` & `src/SheetMetalCodec.cpp` (JSON serialization cho `.tcproj v3`)
  - Modify: `CMakeLists.txt` (thêm `add_subdirectory(libs/TubeCAD.SheetMetalCore)`), `.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json` (thêm `"libs/TubeCAD.SheetMetalCore/"` vào `strictNoGuiOrVtkPrefixes`), `tests/CMakeLists.txt`
  - Test: `tests/Unit/test_sm_s1_rules_math_base.cpp` (`SheetMetalKernelTest`)
- **Checklist TDD & Nghiệm thu (`SM-S1`):**
  - [x] Viết test RED phủ **`GB-SM-01`** (`L_flat = 96.461 ± 0.010 mm`), **`GB-SM-02`** (`60°: 118.355`, `135°: 107.378`, đổi Rule `3.0mm: 114.739` + giữ local override), **`GB-SM-03`** (Open U-profile `35+100+35 -> 162.922 ± 0.010 mm`), **`GB-SM-13` (phần Base trên `FitPlane` nghiêng `18°`)**, **`GB-SM-NEG-05`** (`K=0/1.05/T<0/NaN -> ERR_INVALID_SM_RULE` zero mutation) và round-trip `SheetMetalCodec`.
  - [x] Hiện thực `ShopRuleCatalog`, `BendMath`, `SheetMetalModel`, `BaseFlangeBuilder`, `BaseFlangeSketchExtractor`, `SheetMetalCodec` cho tới khi `SheetMetalKernelTest` GREEN 100%.
  - [x] Chạy `check_guardrails.ps1` (`0` vi phạm) + `ctest -C Release -R "SheetMetalKernelTest|ArchitectureGuardrailsTest"` + full `121/121` Release CTest.

---

### Chặng `SM-S2` — Hạt Nhân Tầng 2 Cánh Chấn & Biến Dạng (`Edge Flange` + `Up-to-STL`, `Miter Flange`, `Hem` 4 Kiểu, `Jog`, `Sketched Bend`)

- **Phủ Baseline:** `INS-SW-10 / F01`, `F03`, `F04`, `F05`, `F06`, `UP-06` (`Up-to-STL`).
- **Files tạo mới / chỉnh sửa:**
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h` & `src/EdgeFlangeBuilder.cpp` (Multi-edge selection + Auto-Miter cắt vát góc `Gap = 0.50 mm`, đủ 3 `Length Datum` + 5 `Flange Position`, `Edit Flange Profile` thu hẹp/vát cánh + Auto-Relief Obround/Rect/Tear, `Trim Side Bends`, và chế độ **`Up to STL + Weld Gap`** tái dùng `Scan::ScanBvh` ray grid + detrended trim plane)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/MiterFlangeBuilder.h` & `src/MiterFlangeBuilder.cpp` (Profile vuông góc cạnh quét chuỗi cạnh `Propagate`, `Gap`, `Start/End Offset`, `Trim Side Bends`)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/HemBuilder.h` & `src/HemBuilder.cpp` (4 kiểu `Closed`, `Open`, `Tear Drop`, `Rolled`, `Material Inside / Bend Outside`, `Edit Hem Width`, `Miter Gap`)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/JogAndSketchedBendBuilder.h` & `src/JogAndSketchedBendBuilder.cpp` (`Jog` 2 góc ngược chiều + `Outside/Inside/Overall` + `Fix Projected Length` + kiểm biên hình học `H_overall >= T + (2R+T)(1-cos A)`, và `Sketched Bend` 4 `Bend Positions` + đa đoạn đường chấn)
  - Modify: `libs/TubeCAD.SheetMetalCore/CMakeLists.txt`, `tests/CMakeLists.txt`
  - Test: `tests/Unit/test_sm_s2_flanges_bends.cpp` (`SheetMetalFlangeTest`) + `tests/Unit/test_sm_s2_scan_integration.cpp` (`SheetMetalScanIntegrationTest`)
- **Checklist TDD & Nghiệm thu (`SM-S2`):**
  - [x] Viết test RED phủ **`GB-SM-04`** (MatIn `136.461`, MatOut `138.461`, BendOut `140.461`, IVS `138.461`), **`GB-SM-05`** (Auto-Miter `0.500 ± 0.010 mm` + Edit Profile + Auto-Relief), **`GB-SM-06`** (`Miter Flange` 3 cạnh = `6` bends, offset `5.0 mm`), **`GB-SM-07`** (4 kiểu `Hem`, `Open MatIn = 109.495 mm` / `BendOut = 112.245 mm`), **`GB-SM-08`** (`Jog Outside 12.0 -> 158.922 mm` & `Overall 12.0 -> 156.922 mm` + `Sketched Bend 45°`), **`GB-SM-13`** (`Edge Flange Up to STL` trên `PG1_aligned.stl` cách `1.000 ± 0.050 mm`, `0` xuyên thấu âm).
  - [x] Hiện thực đầy đủ 4 builder OCCT 7.9.0 (`BRepCheck_Analyzer` sạch 100%, không sliver).
  - [x] Chạy `check_guardrails.ps1` + `ctest -C Release -R "SheetMetalFlangeTest|SheetMetalScanIntegrationTest|ArchitectureGuardrailsTest"`.

---

### Chặng `SM-S3` — Góc, Rãnh Thoát, `Normal Cut`, `Bend Notch`, Native `Laser Etch`, `Tab & Slot` Đa Miền & `Recognize & Unfold STEP` (`UP-03 / UP-04 / UP-06`)

- **Phủ Baseline:** `INS-SW-11 / F01..F10`, `UP-03`, `UP-04`, `UP-06`.
- **Files tạo mới / chỉnh sửa:**
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetCornerReliefOps.h` & `src/SheetCornerReliefOps.cpp` (`Closed Corner` `Butt/Overlap/Underlap` hỗ trợ cả góc nghiêng `30°..150°` `UP-03`, `Welded Corner` gắn cờ `ExcludeFromFlatPattern=true`, `Break-Corner` 3D `Chamfer/Fillet` vuông góc 90° + `Corner-Trim` 2D, `Corner Relief` 2/3-Bend 5 dạng SW + Solid Edge **`Bend Bulge Relief`**)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetCutEtchNotchOps.h` & `src/SheetCutEtchNotchOps.cpp` (`Normal Cut` bảo toàn vách 90° xuyên vùng uốn + `Optimize Geometry`, `Bend Notch` SW 2025/2026 `Triangular/Circular/Rectangular` + `Collect All Bends`, Native `Laser Etch` `UP-03` ghi đường khắc không đổi thể tích 3D `|dV|==0` và xuất layer `ETCH`, cặp `Unfold / Fold` & `No Bends`)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetTabAndSlotBridge.h` & `src/SheetTabAndSlotBridge.cpp` (Hợp nhất 1 lõi `Tab & Slot` cho cả `Sheet↔Sheet` lẫn `Sheet↔Tube Round/SHS/RHS`, tái dùng `TubeCore::TabAndSlotBuilder` & đồng bộ `TubeSlotCutSpec` sai số `<= ±0.05 mm`)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/BendGraphUnfolder.h` & `src/BendGraphUnfolder.cpp` (Geometry-First `Recognize & Unfold STEP` `UP-04`: ghép cặp mặt phẳng song song cách đều `T ± 0.02 mm`, dò cầu trụ uốn đồng tâm, cắt chu trình hộp kín thành `Rip` tối thiểu bằng Spanning Tree, hỗ trợ `Faces to Exclude`, kèm lệnh `Convert to Sheet Metal`, `Rip`, `Insert Bends`, trả `ERR_NON_UNIFORM_THICKNESS` / `ERR_NO_SHEET_PAIRS` cho khối đúc đặc)
  - Modify: `libs/TubeCAD.SheetMetalCore/CMakeLists.txt`, `tests/CMakeLists.txt`
  - Test: `tests/Unit/test_sm_s3_corners_cuts.cpp` (`SheetMetalCornerCutTest`), `tests/Unit/test_sm_s3_tab_slot.cpp` (`SheetMetalTabSlotTest`), `tests/Unit/test_sm_s3_step_unfold.cpp` (`SheetMetalStepUnfoldTest`)
- **Checklist TDD & Nghiệm thu (`SM-S3`):**
  - [x] Viết test RED phủ **`GB-SM-09`** (`Closed Corner` `90°` & `115°` `0.500 mm`, `Welded Corner` `0` đường thừa trong Flat DXF, `Break-Corner`, `Bulge Relief`), **`GB-SM-10`** (`Normal Cut` vs `Unfold->Cut->Fold` lệch `<= 0.010 mm`, `Bend Notch` 4 khía V, `Laser Etch` `|dV|==0`), **`GB-SM-11`** (`Tab & Slot` lên `RHS 60×40×3` lỗ `15.200 × 2.200 ± 0.050 mm`), **`GB-SM-12`** (`STEP` trung tính hộp 4 cánh nhận `T=2.000 ± 0.005 mm` -> Blank `212.922 × 152.922 ± 0.020 mm`), **`GB-SM-NEG-06`** (khối bề dày biến thiên / khối đặc -> `ERR_NON_UNIFORM_THICKNESS`).
  - [x] Hiện thực và pass toàn bộ 3 test suite + `check_guardrails.ps1`.

---

### Chặng `SM-S4` — Flat Pattern Trải Phẳng Live, 4 Luật Press-Brake DFM, `Fold Sim 0..100%`, DXF 5-Layer + `Bend_Tables.csv` & Nối `CadWorkspaceDocument` / `VerifierLoop` (`Q3` Option A)

- **Phủ Baseline:** `INS-SW-12 / F01..F04` (kernel), `UP-01`, `UP-05`, `UP-06`.
- **Files tạo mới / chỉnh sửa:**
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/FlatPatternEngine.h` & `src/FlatPatternEngine.cpp` (DFS từ `Fixed Face` trải phẳng 2D theo `BA`, tính Bounding Box + Grain Direction + hỗ trợ sửa inline `R/K/Seq/Bend⇄Rip` recompute `< 40 ms`)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/PressBrakeDfmEngine.h` & `src/PressBrakeDfmEngine.cpp` (4 luật xưởng: `ERR_FLAT_SELF_INTERSECTION` `> 0.01 mm²`, `WARN_MIN_FLANGE_VDIE` `< max(4T+R, 0.7V)`, `WARN_HOLE_TO_BEND` `< 2.5T+R` / `WARN_SLOT_TO_BEND` `< 4.0T+R`, `WARN_MISSING_RELIEF` `< T+R`)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/FoldSimulationEngine.h` & `src/FoldSimulationEngine.cpp` (Nội suy `t ∈ [0..1]` theo `Seq #1..#N`, dựng bao hình dao `Straight / Gooseneck Punch` & `V-Die`, kiểm va chạm `WARN_PUNCH_COLLISION`, cờ bắt buộc `advisoryOnly = true`, `0` biến đổi lên cây lịch sử)
  - Create: `libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetMetalDxfExporter.h` & `src/SheetMetalDxfExporter.cpp` (DXF R12 `AC1009`, `$INSUNITS=4`, 5 layer `CUT_OUTER` CCW / `CUT_INNER` CW / `BEND_UP` / `BEND_DOWN` / `ETCH`, khử đoạn trùng `<= 0.005 mm`, xuất `Bend_Tables.csv`, và chế độ xuất `QByteArray` in-memory cho `ShopPackExporter` / `TCEX_ZIP`)
  - Create: `libs/TubeCAD.Workspace/src/WorkspaceSheetMetalDomainOps.{h,cpp}` & `libs/TubeCAD.Workspace/src/VerifierLoopSheetMetalOracles.{h,cpp}`
  - Modify: `libs/TubeCAD.Workspace/CMakeLists.txt`, `libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CadWorkspaceDocument.h`, `libs/TubeCAD.Workspace/src/CadWorkspaceDocument.cpp` (gắn `SheetMetalAssembly`, lưu/nạp `"sheetMetal"` trong `.tcproj v3`, giữ tương thích `v2`), `libs/TubeCAD.Workspace/src/VerifierLoop.cpp`, `libs/TubeCAD.Model/include/TubeCAD/Model/Parametric/IFeatureDefinition.h` (thêm `sheetMetalDefinitions()` tách biệt — giữ **`allDefinitions().size() == 17` KHÔNG ĐỔI**!), `libs/TubeCAD.TubeCore/src/ShopPackExporter.cpp` (gộp `SheetMetal_FlatPatterns_1to1/*.dxf` + `Bend_Tables.csv` vào `Unified Shop Pack`), `tests/CMakeLists.txt`
  - Test: `tests/Unit/test_sm_s4_dfm_and_foldsim.cpp` (`SheetMetalDfmTest` + `SheetMetalTriViewAndSimTest`), `tests/Unit/test_sm_s4_dxf_and_workspace.cpp` (`SheetMetalDxfExportTest`)
- **Checklist TDD & Nghiệm thu (`SM-S4`):**
  - [x] Viết test RED phủ **`GB-SM-14`** (recompute `< 40 ms`, `BA(R3, K0.45) = 6.126 mm`, `t=0% -> z=T`, `t=65% -> 58.50°`, `t=100%` khớp 3D `<= 0.010 mm`), **`GB-SM-15`** (DXF 5-layer + `Bend_Tables.csv` trong `TCEX_ZIP` CRC-32 hợp lệ), **`GB-SM-NEG-01`** (`ERR_FLAT_SELF_INTERSECTION`), **`GB-SM-NEG-02`** (`8.0 mm` fail / `11.3 mm` pass), **`GB-SM-NEG-03`** (`5.2 mm` hole / `8.5 mm` slot fail / `7.2 mm` pass), **`GB-SM-NEG-04`** (`1.5 mm < 4.0 mm` relief fail), **`GB-SM-NEG-07`** (`Straight Punch` `WARN_PUNCH_COLLISION` vs `Gooseneck Punch` safe), cộng assert **`FeatureRegistry::allDefinitions().size() == 17`** vẫn xanh.
  - [x] Hiện thực và chạy toàn bộ CTest `130/130` PASS (`129/130` `-j 4` + `#81` standalone) + `11/11` Sheet Metal & Guardrails PASS (`0` vi phạm).

---

### Chặng `SM-S5` — Giao Diện Desktop v2.0 (`Tab #3 Sheet Metal` `21` SVG, `Shop Rules`, `Pull Edge Mini-Bar`, `Instant3D` & Toàn Bộ Công Cụ `INS-SW-09..11`) + Golden Screen Gate `INS-SW-09`

- **Phủ Baseline:** `INS-SW-09 / F01..F04`, `INS-SW-10 / F01..F06`, `INS-SW-11 / F01..F10`, `Q1`, `Q2`.
- **Files tạo mới / chỉnh sửa (`MainWindow.cpp == 380` KHÔNG ĐỔI):**
  - Create: `21` icon vector SVG riêng biệt (trích xuất trực tiếp từ `approved/INS-SW-09/B01` & `prototype.html`) trong `resources/icons/sheetmetal/*.svg` (`0` trùng lặp, tương thích `FusionSvgRenderer`, cả `Photo Booth` & `Dark Sky`)
  - Modify: `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/CommandManagerBarV2.h` & `src/Shell/CommandManagerBarV2.cpp` (`kDomainTabCount 5 -> 6`, chèn `ModernDomainTab::SheetMetal = 2` tại vị trí #3), `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/DualZoneSidebarPanel.h` & `src/Shell/DualZoneSidebarPanel.cpp` (thư mục `Sheet-Metal Bodies (N)` + `DFM: Brake` Pill)
  - Modify: `src/app/ModernRibbonSpecs.cpp` (thêm `21` nút 3 cấp thuộc 4 nhóm trên Tab `Sheet Metal` + gợi ý `(Phase 2 Roadmap)` cho 7 lệnh `Q4` trong Command Finder `[S]`)
  - Create: `libs/TubeCAD.App/tools/sheetmetal/` (`SheetBaseAndRulesTools.{h,cpp}`, `SheetFlangeAndBendTools.{h,cpp}`, `SheetCornerAndCutTools.{h,cpp}`, `SheetTabSlotAndUnfoldTools.{h,cpp}` — thuần `PropertySchema`, `0` QtWidgets/VTK)
  - Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/SheetMetalOverlay.h` & `src/SheetMetalOverlay.cpp` (preview 3D bán trong suốt, đường cam Auto-Miter, vòng tròn DFM đỏ, nét khắc tím `ETCH`, callout `Rip / Bend` STEP)
  - Create: `src/app/SheetMetalController.{h,cpp}`, `src/app/SheetMetalPullMiniBar.{h,cpp}` (On-Canvas Mini-Bar `Q2` + `Instant3D` Length/Angle drag), `src/app/SheetMetalUiWiring.{h,cpp}` (đăng ký vào `MainWindowWorkbenchWiring.cpp` — `0` dòng vào `MainWindow.cpp`)
  - Test: `tests/Unit/test_sm_s5_ui_tools_and_ribbon.cpp`
- **Cổng Kiểm Định Trực Quan (`inspire-implement` Golden Screen Gate #1 — `[PAUSE #3]`):**
  - [x] Build Release `TubeCAD.exe`, khởi chạy qua Hybrid v2 Windows Desktop (`1366×768`, cả `Photo Booth` & `Dark Sky`), chụp `desktop_screenshot` (`debug_output/sheet-metal-s5/live/ins-sw-09-v1-photobooth-live.png`, `ins-sw-09-v2-darksky-live.png`, `ins-sw-10-edge-flange-live.png`, `ins-sw-11-tab-slot-live.png`) và so sánh 1:1 với `approved/INS-SW-09/B01/ui/*.png` sau khi vá sạch 5 lỗi thị giác thật (`Tab & Slot` mnemonic, duplicate banner, progressive disclosure, tiêu đề `Shop Sheet Rules`, mojibake `â€”`), thoát sạch `0` process + `ControlStatus(release=true)`.
  - [x] Cập nhật trạng thái `INS-SW-09 / F01..F04` (`LEVEL-0` / `ADAPT_INTENTIONAL`) vào `DISCREPANCY_LEDGER_SHEET_METAL.md` (`Axes 1..6`), giữ `131/131` Release CTest PASS & `check_guardrails.ps1` `0` vi phạm (`942` files, `MainWindow.cpp == 380`, `FeatureRegistry == 17`).

---

### Chặng `SM-S6` — Simultaneous Tri-View (`3D ↔ 2D Flat ↔ Interactive Bend Table`), Live Press-Brake DFM HUD & `Fold Sim 0%..100%` Advisory (`INS-SW-12`)

- **Phủ Baseline:** `INS-SW-12 / F01`, `F02`, `F03`, `F04`, `UP-01`, `UP-05`, `Q5`.
- **Files tạo mới / chỉnh sửa (`MainWindow.cpp == 380` KHÔNG ĐỔI):**
  - Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SheetFlatPatternCanvas2D.h` & `src/Widgets/SheetFlatPatternCanvas2D.cpp` (QPainter vector 2D 1:1 vẽ đủ 5 màu layer DXF, zoom/pan độc lập, Bounding Box `L×W`, mũi tên Grain Direction, vòng đỏ DFM, click chọn đồng bộ 2 chiều)
  - Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SheetMetalTriViewDrawer.h` & `src/Widgets/SheetMetalTriViewDrawer.cpp` (ngăn kéo phải `472 px` co giãn được chứa `SheetFlatPatternCanvas2D` phía trên + `InteractiveBendTable` phía dưới cho sửa trực tiếp `Seq # / R / K-Factor / Bend ⇄ Rip` trong `< 40 ms` với `QUndoCommand`)
  - Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SheetMetalFoldSimBar.h` & `src/Widgets/SheetMetalFoldSimBar.cpp` (thanh trượt `0%..100%`, chọn `Gooseneck / Straight Punch`, chỉ số clearance `+mm / -mm`, nhãn bắt buộc **`Advisory Pre-Check`**)
  - Create: `src/app/SheetMetalTriViewController.{h,cpp}` (đồng bộ 4 chiều `Tree <-> 3D <-> 2D <-> Bend Table`, thẻ `Press-Brake Live DFM (4 Rules)` + nút `[Locate]` zoom-to, và nút 1-click `DXF 5-Layer Pack`)
  - Modify: `libs/TubeCAD.UI/CMakeLists.txt`, `src/app/SheetMetalUiWiring.cpp`, `tests/CMakeLists.txt`
  - Test: `tests/Unit/test_sm_s6_triview_and_dfm_ui.cpp` (`GB-SM-UI-01`, `GB-SM-14` UI sync)
- **Cổng Kiểm Định (`SM-S6`):**
  - [x] Chụp sống `INS-SW-12 v1` (`Photo Booth` Tri-View + DFM HUD + 4-way `* B2` sync) và `INS-SW-12 v2` (`Dark Sky` Fold Sim `65%` + `Advisory Pre-Check` + `DXF 5-Layer Pack`) ở `1366×768` (`debug_output/sheet-metal-s6/live/ins-sw-12-v1-triview-photobooth-live.png`, `ins-sw-12-v2-foldsim-dxf-darksky-live.png`), đối chiếu 1:1 với `approved/INS-SW-12/B01/ui/*.png`, thoát sạch `0` process + `ControlStatus(release=true)`.
  - [x] Chạy `check_guardrails.ps1` (`950` files, `0` vi phạm, `MainWindow.cpp == 380`, `FeatureRegistry == 17`) + full Release CTest `132/132` VERIFIED PASS (`130/132` `-j 4` + `#78/#129` PASS độc lập `-j 1`, gồm `#131 SheetMetalTriViewUiTest`).

---

### Chặng `SM-S7` — Dual-Edition WASM Rebuild (`tubecad_kernel.wasm`), `TubeScript v3` (`Python ↔ TS`), AI Co-Pilot `Ctrl+K` / `Eval Suite v3` & Cold 6-Axis Audit (`inspire-debug`)

- **Phủ Baseline:** `INS-SW-12 / F05`, `UP-06`, `GB-SM-16`.
- **Files tạo mới / chỉnh sửa:**
  - Modify: `src/wasm/CMakeLists.txt` (link `TubeCAD.SheetMetalCore` vào `tubecad_kernel.wasm`), `libs/TubeCAD.Workspace/src/SandboxRpcCadTools.cpp` (mở `cad.sheet_dfm`, `cad.sheet_bend_table` và bổ sung DXF 5-layer + `Bend_Tables.csv` vào `cad.export_shop_pack`), `libs/TubeCAD.Workspace/src/WebSceneTessellator.cpp` (xuất lưới + overlay nét chấn & `ETCH` qua `TCMS`)
  - Create (Lockstep 1:1 Python ↔ TypeScript):
    - `tools/tubecad-ai-sidecar/tubecad_sidecar/tubescript_sheet_v3.py` ↔ `apps/web-lite/src/copilot/TubeScriptSheetDsl.ts` (`sheet_rule`, `base_flange`, `edge_flange`, `miter_flange`, `hem`, `jog`, `sketched_bend`, `closed_corner`, `break_corner`, `corner_relief`, `normal_cut`, `bend_notch`, `laser_etch`, `tab_and_slot`, `unfold_step`, `export_sheet_dxf`)
    - Modify: `tools/tubecad-ai-sidecar/tubecad_sidecar/{tubescript_compiler.py,prompt_builder.py}` ↔ `apps/web-lite/src/copilot/{TubeScriptWorkspaceDsl.ts,PromptConstants.ts}`
  - Create: `tools/ai-eval/tasks_v3_sheet_metal.py` (`10` bài chuẩn Sheet Metal + Press-Brake DFM tự sửa) & `apps/web-lite/src/copilot/__tests__/sheet_metal_wasm.test.ts` (đối xứng Desktop C++ ↔ WASM `<= 0.01 mm` + `GB-SM-16` + `GB-SM-NEG-01..03`)
  - Rebuild: `out/wasm-sdk/dist/tubecad_kernel.{mjs,wasm,wasm.br}` & sync sang `apps/web-lite/dist/wasm/` (giữ nguyên toàn bộ ràng buộc `DEC-SC-034`, `0` xóa file trung gian)
  - Test: `tests/Unit/test_sm_s7_copilot_parity.cpp` (`SheetMetalCopilotParityTest`)
- **Cổng Đóng Chương Trình (`Final Cold Audit — inspire-debug`):**
  - [x] Chạy `ArchitectureGuardrailsTest`: **`0` vi phạm** (`952` C++ files, `32` ratchets bất biến), `MainWindow.cpp == 380` dòng, `FeatureRegistry::allDefinitions().size() == 17`, `0` VTK/QtGui/QtWidgets trong `libs/TubeCAD.SheetMetalCore/`.
  - [x] Full Release CTest (`133/133` VERIFIED PASS 100%, bao phủ đủ `24/24` `GOLDEN_SHEET_METAL_BENCHMARKS`, gồm `#132 SheetMetalCopilotParityTest` `23/23` & AI Eval v3 `10/10` PASS).
  - [x] Web Lite: `npm run typecheck` (`exit 0`) + `npm run build` (`3.14s`, manifest SHA-256 `d5cf7db773ad54365c490bce9d4078dd54ee605cf377d28c1226c49e40718287`) + Vitest (`39/39` PASS 100%, sai số Desktop vs WASM **`0.000000 mm <= 0.010 mm`**).
  - [x] Cold `inspire-debug` audit toàn bộ `INS-SW-09..12` trên `TubeCAD.exe` thật (`Photo Booth` & `Dark Sky` `1366×768` + `PG1_aligned.stl`): vá sạch 3 lỗi `LEVEL-1`, đóng **100% `25/25` dòng trong `DISCREPANCY_LEDGER_SHEET_METAL.md` lên `LEVEL-0` (23) / `ADAPT_INTENTIONAL` (2)**, **`0` lỗi `LEVEL-1..3` còn mở**, `0` tiến trình `TubeCAD.exe` tồn đọng, `ControlStatus(release=true)`.

---

## 4. Ma Trận Truy Xuất 100% Baseline `B01` → Chặng Thực Thi → Bài Test Vàng

| Chặng | Baseline `B01` & Function IDs | Upgrades (`UP-*`) | Golden Benchmarks Bắt Buộc | Cổng Kiểm Chứng |
|---|---|---|---|---|
| **`SM-S1`** | `INS-SW-09 / F02, F03` | `UP-02`, `UP-06` | `GB-SM-01, 02, 03, 13 (Base), NEG-05` | `SheetMetalKernelTest` + Guardrails |
| **`SM-S2`** | `INS-SW-10 / F01, F03..F06` | `UP-06` | `GB-SM-04, 05, 06, 07, 08, 13 (Up-to-STL)` | `SheetMetalFlangeTest` + `ScanIntegrationTest` |
| **`SM-S3`** | `INS-SW-11 / F01..F10` | `UP-03`, `UP-04`, `UP-06` | `GB-SM-09, 10, 11, 12, NEG-06` | `CornerCut` + `TabSlot` + `StepUnfold` Tests |
| **`SM-S4`** | `INS-SW-12 / F01..F04` *(core)* | `UP-01`, `UP-05`, `UP-06` | `GB-SM-14, 15, NEG-01..04, NEG-07` | `DfmTest` + `DxfExportTest` + `TriViewSimTest` |
| **`SM-S5`** | `INS-SW-09..11` *(UI + Tools)* | `UP-02..04`, `UP-06` | `GB-SM-UI-01` + Live `INS-SW-09..11` | Golden Screen Gate #1 (`INS-SW-09`) + Hybrid v2 QA |
| **`SM-S6`** | `INS-SW-12 / F01..F04` *(UI)* | `UP-01`, `UP-05` | `GB-SM-UI-01`, `GB-SM-14` | Live `INS-SW-12` (`Photo Booth` & `Dark Sky`) |
| **`SM-S7`** | `INS-SW-12 / F05` *(WASM + AI)* | `UP-06` | `GB-SM-16`, `NEG-02`, `NEG-03` | WASM Vitest + Eval v3 + Cold `inspire-debug` 6-Axis |
