# Kế Hoạch Triển Khai Chi Tiết Wave 1 (`SF-S1..SF-S7`): Workspace `SURFACE / SUB-D & SCAN RETOPO` (`INS-SF-01..04` `B01` FROZEN × `UP-SF-01..12`) — Desktop C++ + WASM + AI Co-Pilot

> **Trạng thái Kế hoạch:** `CLOSED / SIGNED-OFF (DEC-SC-039..044) · SURFACE / SUB-D WAVE 1 (SF-S1..SF-S7) 100% VERIFIED` *(Hoàn tất kiểm toán lạnh 6 trục `SF-S7` + Pass-3 Independent Review & Hardening trên `TubeCAD.exe` Release `1366×768` (`Photo Booth` & `Dark Sky`) + lưới thực `PG1_aligned.stl` (`366,432,134 B` / `7,328,641` tris), vá triệt để `F1..F10` + `BUG-1..8` + `2` hồi quy Layer 2 + tối ưu `skipVerify` + race `OpfsProjectStore` Web Lite, đóng kín **`25/25`** `DISCREPANCY_LEDGER_SURFACE_SUBD.md` (`21 LEVEL-0 + 3 ADAPT_INTENTIONAL + 1 DEFER_APPROVED_WAVE2`, `0` lỗi `LEVEL-1..3`, `implementation_verified: true`) và vượt qua trọn bộ 4 cổng Sign-Off sau lần sửa cuối: **Gate 1** `check_guardrails.ps1` `0` vi phạm / `1,105` file C++ & `32` ratchets bất biến & 5 file khóa nguyên; **Gate 2** FULL Release CTest **`159/159 (100%)` PASS TRONG 1 LẦN CHẠY `-j 4` (`1,611.69 s`, `0` rerun)**; **Gate 3** WASM `W1-4` `.wasm.br = 6,769,335 B` (`+217.62 KiB <= +350 KiB`) + Web Lite `typecheck`/`build` (`3.85 s`) + **`12/12` Vitest (`44/44`)** + **`11/11` Playwright (`13/13`)** PASS; **Gate 4** `approval_tool.py verify` **`4/4` `inspire-surface`** & **`12/12` `inspire-solidworks`** PASS; toàn bộ log & ảnh lưu tại `debug_output/surface-s7/`)*
> **Dành cho agent thực thi:** Tuân thủ bắt buộc `tubecad-architecture-guard`, `tubecad-occt-vtk-handbook`, `tubecad-feature-slice`, `inspire-implement`, `industrial-domain-safety` và `test-driven-development` (`RED -> GREEN -> REFACTOR`).

- **Ngày lập:** `2026-12-05`
- **Chương trình:** `SC-CAD-UPGRADE` — Surface / Sub-D & Scan Retopo Wave 1 (`SF-S1` → `SF-S7` kèm `4` điểm dừng duyệt **`PAUSE #1..#4`**)
- **Khuôn mẫu đối chiếu đã kiểm chứng (`100%` thành công ở Sheet Metal):**
  - [`2026-12-04-sheet-metal-wave3-implementation-plan.md`](2026-12-04-sheet-metal-wave3-implementation-plan.md)
- **Thẩm quyền thiết kế đóng băng (`B01` — `DEC-SC-038`, `Q1..Q6 LOCKED`):**
  - Sổ duyệt bất biến (`4/4` `B01` VERIFIED): [`APPROVALS.md`](../inspire-surface/APPROVALS.md) · [`INS-SF-01/B01`](../inspire-surface/approved/INS-SF-01/B01/BASELINE.json) (`SHA-256 22a2997e...`) · [`INS-SF-02/B01`](../inspire-surface/approved/INS-SF-02/B01/BASELINE.json) (`3e70bd98...`) · [`INS-SF-03/B01`](../inspire-surface/approved/INS-SF-03/B01/BASELINE.json) (`2fdf41ff...`) · [`INS-SF-04/B01`](../inspire-surface/approved/INS-SF-04/B01/BASELINE.json) (`a309fc3b...`)
  - Đặc tả Master (`v1.2 DESIGN APPROVED`, `25/25` Function Cards): [`SPEC_SURFACE_SUBD_INSPIRE.md`](../specs/SPEC_SURFACE_SUBD_INSPIRE.md)
  - Kiến trúc Workflow, State Machine & Guardrails (`ARCH-SPEC-SF-01 v1.2-p5-verified`): [`2026-12-05-surface-subd-workflow-and-behavior-architecture.md`](../specs/2026-12-05-surface-subd-workflow-and-behavior-architecture.md)
  - Sổ cái Hậu kiểm 6 Trục (`25/25` dòng): [`DISCREPANCY_LEDGER_SURFACE_SUBD.md`](../DISCREPANCY_LEDGER_SURFACE_SUBD.md)
  - Bộ Chuẩn Định lượng Vàng (`20/20` cases: `GB-SF-01..12`, `GB-SF-UI-01..02`, `GB-SF-NEG-01..06`): [`GOLDEN_SURFACE_SUBD_BENCHMARKS.md`](../GOLDEN_SURFACE_SUBD_BENCHMARKS.md)
  - Báo cáo Thực nghiệm Spike Headless `P5` (`[P5-SPIKE-GATE: PASSED]`): [`2026-12-05-surface-spike-p5-trim-split-report.md`](../reports/2026-12-05-surface-spike-p5-trim-split-report.md)
  - Sổ Quyết định Kiến trúc (`DEC-SC-038`, `Q1..Q6`): [`DECISIONS.md`](../DECISIONS.md)

**Goal:** Hiện thực trọn vẹn **100%** phạm vi Wave 1 của Workspace **`Surface / Sub-D & Scan Retopo`** (`25/25` Function IDs thuộc `INS-SF-01..04` `B01`, phủ kín `3` Use-Case `UC1/UC2/UC3` và `12/12` nâng cấp `UP-SF-01..12`, tách sạch `6` mục `DEFER` Wave 2 vào Command Finder `[S]`), kế thừa trực tiếp toàn bộ hạt nhân đã kiểm chứng ở POC `P1..P4` và Spike `P5` (`OcctSurfaceTrimSplitOps`), liên kết chung vào `tubecad_kernel.wasm` (Emscripten `3.1.56`) + Lockstep `TubeScript Surface DSL` (`Python ↔ TypeScript`) + AI Co-Pilot `Ctrl+K`, đạt **20/20** Golden Benchmarks (`GB-SF-*`) và đóng kín **25/25** dòng Ledger 6 Trục (`21 LEVEL-0 + 3 ADAPT_INTENTIONAL + 1 DEFER_APPROVED_WAVE2`).

**Architecture (`Path A` — Native `PartDocument`, Phi Chu Trình):**
- **Layer 1 (`libs/TubeCAD.SubDCore/`):** Thuần C++17 + `Eigen 3.4.0` (`EIGEN_MPL2_ONLY`) + `OpenSubdiv 3.8.0` + `instant-meshes-core` + `TubeCAD.Scan` — **`0%` OCCT, `0%` Qt, `0%` VTK**.
- **Layer 2 (`libs/TubeCAD.SurfaceBRep/` → `libs/TubeCAD.Model/` → `libs/TubeCAD.Workspace/`):** Thuần headless OCCT `7.9.0` (+ `Qt6::Core` ở `Model/Workspace`), **`0%` QtGui, `0%` QtWidgets, `0%` VTK**. Đồ thị phụ thuộc nghiêm ngặt: `TubeCAD.Model → TubeCAD.SurfaceBRep → TubeCAD.SubDCore → TubeCAD.Scan` (phi chu trình `100%`). `SubDSurfaceFeature`, `SurfaceTrimFeature`, `SplitPanelsFeature` sống nguyên sinh trong `PartDocument` và `DependencyGraph` cùng `Cut / HoleWizard / Extrude / Rollback Bar`, đồng thời dùng `FeatureRegistry::registerSurfaceDefinition(...)` để giữ cứng `FeatureRegistry::allDefinitions().size() == 17`.
- **Layer 3–4 (`libs/TubeCAD.Viewer/`, `libs/TubeCAD.UI/`, `libs/TubeCAD.App/tools/surface/`, `src/viewer/`, `src/app/`):** Desktop UI Shell v2.1 (`CommandManagerBarV2` Tab #7 `Surface / Sub-D` `17` nút `1,026 px <= 1,366 px`, `DualZoneSidebarPanel` `5` folder + cột Keep-Out Shield, `ModernHeaderBar` Sub-D Pill, `SurfaceInspectionStrip` Đáy-Giữa Mutual Exclusion với `SheetMetalFoldSimBar`, `SurfaceSubDEventFilter` LIFO dòng cuối `SolidWorksInspireWiring.cpp:540+`, khóa cứng `src/app/MainWindow.cpp == 380` dòng).

**Tech Stack (Đã xác minh trực tiếp trên máy hiện hành):**
- Desktop x64: MSVC 2022 (`out/vscode-build`, `C:/Program Files/CMake/bin/cmake.exe`), C++17, OpenSubdiv `3.8.0`, `instant-meshes-core`, Eigen `3.4.0` (`EIGEN_MPL2_ONLY`), OCCT `7.9.0`, Qt `6.8.3`, VTK `9.3.1`.
- WebAssembly: `out/wasm-sdk/toolchain/emsdk/` (`emsdk 3.1.56`, `em++.bat` **có sẵn**), `Ninja 1.12.1` (**có sẵn**), `Node v22.14.0` (**có sẵn**), `Qt 6.8.3 Core Wasm` & `OCCT 7.9.0 Wasm` (**có sẵn** tại `out/wasm-sdk/install/`). Nền hiện hành `out/wasm-sdk/dist/tubecad_kernel.wasm` = **`31,424,304` bytes** (`29.97 MiB`), `tubecad_kernel.wasm.br` = **`6,546,489` bytes** (`6,393.06 KiB`).
- Web Lite & AI: TypeScript `5.7.2`, Vite `6.0.5`, Vitest `2.1.8`, Playwright `1.49.1` (`apps/web-lite/`), Python 3 sidecar & eval (`tools/tubecad-ai-sidecar/`, `tools/ai-eval/`).

---

## 1. Hàng Rào Kiến Trúc, Bảng Bất Biến Cứng & Kiểm Toán Mã Nguồn Sống

### 1.1. Bảng Ràng Buộc Bất Biến (`Non-Negotiable Invariants`)

| # | Bất biến Kiến trúc / An toàn | Ngưỡng Khóa Cứng | Cơ chế Kiểm Chứng Tự Động |
|---|---|---|---|
| **INV-01** | `src/app/MainWindow.cpp` | **`== 380` dòng** (`0` dòng thêm/sửa) | `check_guardrails.ps1` + `ArchitectureGuardrailsTest` |
| **INV-02** | `FeatureRegistry::allDefinitions().size()` | **`== 17`** (dùng `registerSurfaceDefinition` riêng) | `SheetMetalKernelTest`, `SurfaceSessionLifecycleTest`, `Stage2A/B` |
| **INV-03** | `guardrails_baseline.json` ratchet | **`0` tăng** trên `32` file ratchet hiện có; nền đo tươi: **`997` files / `0` vi phạm** | `check_guardrails.ps1` |
| **INV-04** | Trần kích thước mọi file mới / sửa | **`.h / .hpp <= 220` dòng**, **`.cpp <= 550` dòng** (mục tiêu `<= 480` dòng) | `check_guardrails.ps1` |
| **INV-05** | Độ tinh khiết Layer 1 (`TubeCAD.SubDCore`) | **`0%` OCCT, `0%` Qt, `0%` VTK**, `EIGEN_MPL2_ONLY`, `AUTOMOC OFF` | `strictNoGuiOrVtkPrefixes` + `CMakeLists.txt` |
| **INV-06** | Độ tinh khiết Layer 2 (`SurfaceBRep`, `Model`, `Workspace`) | **`0%` QtGui, `0%` QtWidgets, `0%` VTK** (`SurfaceBRep`: `0%` QtCore) | `strictNoGuiOrVtkPrefixes` + `CMakeLists.txt` |
| **INV-07** | Lệnh cấm bug OCCT `7.9.0` L215 | **`0` lời gọi** `CompBezierSurfacesToBSplineSurface` 3 tham số | Grep/CI audit + `SurfacePocP1Test` |
| **INV-08** | Độ ổn định Tab Ribbon & `SheetMetal` | `ModernDomainTab::SheetMetal == 2`, `SurfaceSubD == 3`, **`17` nút** (`1,026 px <= 1,366 px`), **`0` chuỗi `"▾ ▾"`**, `ThemeManager::availableFusionIconNames().size() == 19` | `SheetMetalUiToolsTest` + `DesktopUiV2ShellTest` + `SurfaceUiShellTest` |
| **INV-09** | Bảo vệ hồ sơ đóng băng song song | Giữ nguyên **`12/12` `INS-SW-01..12` `B01`** (`inspire-solidworks/`) & **`4/4` `INS-SF-01..04` `B01`** (`inspire-surface/`) | `approval_tool.py verify` cho cả 2 thư mục |
| **INV-10** | Không có Dead Stub UI | `0` dead stubs trong `libs/TubeCAD.App/tools/surface/` và `libs/TubeCAD.Model/src/Features/` | `stubCheckPrefixes` trong `check_guardrails.ps1` |
| **INV-11** | An toàn Cơ khí & Bảo toàn Dữ liệu | `OuterSkinUntouched` (`<= 1e-6 mm`), zip-bomb `<= 64 MiB` / `<= 100×` + `cageSha256`, `Esc` 4 nấc không thoát ngầm `SubDEditMode` | `FairingBossOuterSkinTest`, `SurfacePersistenceAndStepTest`, `SurfaceEventIsolationTest` |
| **INV-12** | Ngân sách Dual-Edition WASM (`DEC-SC-034`) | Delta `.wasm.br <= +350 KiB` (tổng **`<= 6,904,889` bytes**), `\|ΔV\|/V < 0.01%`, `< 5 s`, `-sENVIRONMENT=web,worker,node` | `W3T6_SurfaceSubDWasmParity.test.ts` + `compress_wasm_brotli.mjs` |

### 1.2. Phần Đã Hoàn Tất Ở POC `P1..P4` & Spike `P5` (Tái Sử Dụng Trực Tiếp — KHÔNG Viết Lại)

1. **`libs/TubeCAD.SubDCore/` (10 `.cpp` + 12 `.h` đã PASS):** `SubDCage`, `OpenSubdivEvaluator` (`Bfr` + `PatchTable` + `subdivideUniformOnce`), `SubDCageThickener` (bản lõi P2), `ShrinkWrapSolver` (bản lõi P2), `ScanRoiMeshCleaner` (bản lõi P3), `InstantMeshesAdapter` (`±1.8 mm` multi-scale crease + 1-step scale calibration). Đã được khóa sẵn trong `strictNoGuiOrVtkPrefixes` của `guardrails_baseline.json`.
2. **`libs/TubeCAD.SurfaceBRep/` (13 `.cpp` + 10 `.h` đã PASS):** `OcctPatchPacking`, `OcctEvG1Refiner`, `OcctPatchBridge` (4-pole Bézier STEP), `SurfaceBRepOps`, **và trọn bộ 9 file Spike `P5` `OcctSurfaceTrimSplitOps`** (`OcctSurfaceTrimSplitOps.{h,cpp}`, `OcctSurfaceSplitPanelsOps.cpp`, `OcctFootprintValidator.{h,cpp}`, `OcctSketchCurveValidator.cpp`, `OcctCutStripBuilder.{h,cpp}`, `OcctSeamGapMeasurer.cpp`, `PanelUidMatcher.{h,cpp}`, `OcctTrimSplitCommon.{h,cpp}` — **`SurfaceTrimSplitP5Test` CTest `#137` PASS 100%**, `23/23` ca đối kháng `[P5-5]`, `7/7` file `.step` mở sạch trên SolidWorks). Đã được khóa sẵn trong `strictNoGuiOrVtkPrefixes`.
3. **Lưu ý cấu trúc thực tế repo (đã đo sống):**
   - Toàn bộ unit test C++ được đăng ký trong **`tests/CMakeLists.txt`** (`3,614` dòng; **KHÔNG tồn tại** `tests/Unit/CMakeLists.txt` — Wave 1 sẽ tách file include gọn `tests/SurfaceTests.cmake` và chèn 1 dòng `include(SurfaceTests.cmake)` **TRƯỚC dòng `3606`** `include(${CMAKE_SOURCE_DIR}/cmake/TubeCADTestChecks.cmake)` để mọi target `test_sf_s*` đều được `tubecad_enable_directory_test_assertions()` bật `/UNDEBUG` trong bản Release!).
   - Toàn bộ icon SVG Fusion Shell nằm tại **`resources/icons/fusion/*.svg`** đăng ký trong `resources/tubecad_fusion.qrc` (giống `sm_*.svg` của Sheet Metal → Wave 1 dùng `resources/icons/fusion/sf_*.svg`).
   - Toàn bộ VTK overlays gắn `VTKViewerWidget` nằm tại **`src/viewer/`** (giống `MoveBodyTriadGizmo.{h,cpp}` và `SheetMetalOverlay.{h,cpp}`), trong khi `SelectionArbitrator.{h,cpp}` nằm trong `libs/TubeCAD.Viewer/` (`TubeCAD.SelectionCore`).

### 1.3. Kiểm Toán Số Dòng Thực Tế Các File Hiện Hữu & Kế Hoạch Tách Companion Helper (Bắt Buộc Trước Khi Sửa)

Bảng dưới đây ghi lại **100% số dòng đo trực tiếp trên cây mã nguồn sống** ngày `2026-12-05` cho mọi file dự kiến chạm tới trong Wave 1, phân loại rõ mức rủi ro và phương án tách file companion để **KHÔNG BAO GIỜ chạm ngưỡng `550` (`.cpp`) hoặc `220` (`.h`)**:

| File Hiện Hữu (Đường Dẫn Đầy Đủ) | Đo Thực | Trần | Dư | Mức Rủi Ro | Phương Án Sửa An Toàn / Tách Companion Helper |
|---|---:|---:|---:|---|---|
| `src/app/MainWindow.cpp` | **380** | **380** | **0** | **KHÓA CỨNG** | **0 dòng thay đổi** xuyên suốt `SF-S1..SF-S7`. |
| `src/app/SolidWorksInspireWiring.cpp` | **547** | 550 | **3** | **CỰC CAO** | Tách `ConvertEdgeClickFilter` (`L479–523`, ~45 dòng) sang `src/app/SketchConvertEdgeClickFilter.{h,cpp}` trước khi chèn `installSurfaceSubDUi(...)` ở dòng cuối tuyệt đối (`~506 <= 550`). |
| `src/app/MainWindowWorkbenchWiring.cpp` | **545** | 550 | **5** | **CỰC CAO** | **KHÔNG sửa trực tiếp** — mọi nối dây đi qua `SolidWorksInspireWiring.cpp` → `SurfaceSubDUiWiring.cpp`. |
| `src/app/SpatialCopilotController.cpp` | **545** | 550 | **5** | **CỰC CAO** | **KHÔNG sửa trực tiếp** — dùng `appendSyncAllViewsCallback(...)` trong `SurfaceSubDUiWiring.cpp` + `SpatialCopilotLiveContextWiring.cpp` (`239/550`). |
| `libs/TubeCAD.UI/src/Widgets/FloatingCommandCard.cpp` | **543** | 550 | **7** | **CỰC CAO** | **KHÔNG sửa trực tiếp** — đặt card/widget Surface chuyên biệt trong `libs/TubeCAD.UI/src/Widgets/Surface*.{h,cpp}` & `src/app/Surface*Card.{h,cpp}`. |
| `src/app/SheetMetalTriViewController.cpp` | **541** | 550 | **9** | **CỰC CAO** | Chỉ thêm `2` dòng `emit foldSimVisibilityChanged(enabled)` (`541 → 543 <= 550`) + khai báo signal trong `.h` (`106 → 109 <= 220`). |
| `src/app/ModernShellWiring.cpp` | **539** | 550 | **11** | **CỰC CAO** | **KHÔNG sửa trực tiếp** — `SurfaceSubDUiWiring.cpp` tìm `CommandManagerBarV2 / ModernHeaderBar / DualZoneSidebarPanel / EngineeringStatusBarV2 / SheetMetalTriViewController` qua `findChild<...>()` trên `MainWindow` và nối trực tiếp `r.fusionShell->themeDisplayUpdated`. |
| `libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp` | **538** | 550 | **12** | **CAO** | Tách toàn bộ RPC Surface sang companion **`SandboxRpcSurfaceTools.{h,cpp}`**; chỉ thêm `~5` dòng dispatch (`<= 543`). |
| `src/app/ParametricHistoryController.cpp` | **534** | 550 | **16** | **CAO** | Tách xử lý Double-Click `SubDSurfaceFeature` & RMB `Re-attach` sang **`src/app/SurfaceFeatureEditBridge.{h,cpp}`**; chỉ thêm `~5` dòng callback hook (`<= 539`). |
| `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2FeatureCodec.cpp` | **529** | 550 | **21** | **CAO** | Tách toàn bộ codec Surface + `cachedBrepZ` (`Q2`) sang companion **`ProjectSerializerV2SurfaceCodec.{h,cpp}`** (đúng mẫu `B3ExtCodec`); chỉ thêm `~7` dòng dispatch (`<= 536`). |
| `libs/TubeCAD.Workspace/src/VerifierLoop.cpp` | **523** | 550 | **27** | **CAO** | Tách toàn bộ Oracle Surface sang companion **`VerifierLoopSurfaceOracles.{h,cpp}`** (đúng mẫu `SheetMetalOracles`); chỉ thêm `~6` dòng gọi (`<= 529`). |
| `libs/TubeCAD.Model/src/Documents/PartDocument.cpp` | **522** | 550 | **28** | **CAO** | Tách đăng ký `SurfaceShell` / multi-panel & detach/reattach sang companion **`PartDocumentSurfaceOps.{h,cpp}`**; chỉ thêm `~6` dòng gọi (`<= 528`). |
| `libs/TubeCAD.Model/src/Documents/PartDocumentBodies.cpp` | **514** | 550 | **36** | **CAO** | Ủy quyền đủ 5 hook (`detach/reattach`, `hasInactiveParent`, `isSketchUsed/removeSketch`, `updateCombinedShape`) sang **`PartDocumentSurfaceOps.{h,cpp}`** (`+14` dòng → `<= 528`). |
| `libs/TubeCAD.SubDCore/src/InstantMeshesAdapter.cpp` | **513** | 550 | **37** | **CAO** | Chỉ thêm `~12` dòng truyền `symmetryPlane` guide tùy chọn sang `SubDSymmetryOps` (`<= 525`). |
| `libs/TubeCAD.Workspace/src/WebSceneTessellator.cpp` | **512** | 550 | **38** | **CAO** | Tách tessellation `SubDSurface` / `SurfaceShell` / crease overlay sang companion **`WebSceneSurfaceTessellator.{h,cpp}`**; chỉ thêm `~8` dòng dispatch (`<= 520`). |
| `libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp` | **507** | 550 | **43** | **CAO** | Tách `upToBodyEmbedMm` + `applyDraftAngle` trong nhánh `UpToBody` + bất biến `OuterSkinUntouched` sang companion **`ExtrudeFairingBossOps.{h,cpp}`** (đúng mẫu `ExtrudeDraftAndThinOps.cpp`); chỉ thêm `~10` dòng gọi (`<= 517`). |
| `src/app/ProjectPersistenceController.cpp` | **506** | 550 | **44** | **CAO** | `saveV2Project()` & `exportPartStep()` đều đã nằm sẵn ở **`ProjectPersistenceExchange.cpp`** (`329/550`); chỉ thêm `~4` dòng hiển thị `stagedWs.lastLoadWarnings()` trong `openV2Project()` (`<= 510`). |
| `src/app/Instant3DAndGestureEvents.cpp` | **501** | 550 | **49** | **AN TOÀN** | **KHÔNG cần sửa (`0` dòng)** — `SelectOtherAndGestureController` đã có sẵn `isInstant3DEnabled()/setInstant3DEnabled(bool)` (`SelectOtherAndGestureController.h:65-66`) và `SurfaceSubDEventFilter` LIFO chặn trực tiếp `RMB Drag` trước lớp này. |
| `libs/TubeCAD.SubDCore/src/SubDCageThickener.cpp` | **472** | 550 | **78** | **TRUNG BÌNH** | Tách rim `SoftBevel/Rounded` + `MoldOffset` + đo `clampedVertexIndices` sang companion **`SubDCageThickenerHelpers.{h,cpp}`** (`<= 485`). |
| `libs/TubeCAD.UI/src/Shell/CommandManagerBarV2.cpp` | **471** | 550 | **79** | **TRUNG BÌNH** | Thêm Tab #7 `SurfaceSubD = 3` + `setSubDModeActive` (`mainBtn+arrowBtn`) (~43 dòng → `~514 <= 550`; nếu vượt `520` tách metadata tab sang `CommandManagerBarV2Tabs.cpp`). |
| `libs/TubeCAD.SubDCore/src/SubDCage.cpp` | **451** | 550 | **99** | **AN TOÀN** | Thêm `pinned/freePull` + composite helper (`~31` dòng → `<= 482`); tách `.obj` quad I/O sang **`SubDObjCodec.{h,cpp}`**. |
| `libs/TubeCAD.Workspace/src/SandboxRpcSketchAndCatalog.cpp` | **448** | 550 | **102** | **AN TOÀN** | Đăng ký schema `tools/list` và `surface.*` domain op từ `SandboxRpcSurfaceTools` (`~10` dòng → `<= 458`). |
| `libs/TubeCAD.UI/src/Shell/DualZoneSidebarPanel.cpp` | **447** | 550 | **103** | **AN TOÀN** | Thêm Folder #5 `SurfaceBodies` + cột `kColEntityKeepOut = 3` + giữ tập `m_keepOutEntityIds` xuyên qua `clearEntityFolder/upsertEntity`; đẩy lọc `:surf/:keepout` & xử lý Keep-Out sang **`DualZoneSidebarActions.cpp`** (`177/550`!), giữ `<= 488`. |
| `libs/TubeCAD.SubDCore/src/ShrinkWrapHelpers.cpp` | **439** | 550 | **111** | **AN TOÀN** | Tách `SignedDeviationMap` & trọng số `Pin/Free-Pull` + đối xứng sang **`ShrinkWrapDeviationAndZones.{h,cpp}`**, giữ cả `ShrinkWrapSolver.cpp` (`406`) & `ShrinkWrapHelpers.cpp` (`439`) `<= 470`. |
| `libs/TubeCAD.SurfaceBRep/src/OcctPatchBridge.cpp` | **432** | 550 | **118** | **AN TOÀN** | Tách `FaceProvenanceMap` xuyên `Sew/Fix` sang **`OcctFaceProvenanceTracker.{h,cpp}`**, giữ `OcctPatchBridge.cpp <= 465`. |
| `libs/TubeCAD.Model/src/Parametric/FeatureDefsSketchBased.cpp` | **430** | 550 | **120** | **AN TOÀN** | Thêm `upToBodyEmbedMm` & `enforceOuterSkinUntouched` vào `ExtrudeFeatureDef` (`~22` dòng → `<= 452`). |
| `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2.cpp` | **417** | 550 | **133** | **AN TOÀN** | Truyền `meta.embedCachedBrepZ` vào `serializeFeature` và gom `loadWarnings` từ `deserializeFeatures` (`~15` dòng → `<= 432`). |
| `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2DatumAndSolidExtCodec.cpp` | **415** | 550 | **135** | **AN TOÀN** | Lưu/nạp `upToBodyEmbedMm` & `enforceOuterSkinUntouched` trong `serialize/deserializeExtrudeExtFields` (`~20` dòng → `<= 435`). |
| `libs/TubeCAD.SurfaceBRep/src/OcctPatchPacking.cpp` | **412** | 550 | **138** | **AN TOÀN** | Lưu `groupTag + baseFaceIds` & chặn gom khác nhóm `patch.boundaryGroupTag == block.groupTag` (`~36` dòng → `<= 448`). |
| `libs/TubeCAD.Workspace/src/WorkspaceDomainOps.cpp` | **393** | 550 | **157** | **AN TOÀN** | Thêm `~5` dòng dispatch tiền tố `surface.*` sang companion **`WorkspaceSurfaceDomainOps.{h,cpp}`** (`<= 398`). |
| `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2Codec.cpp` | **191** | 550 | **359** | **AN TOÀN** | Bổ sung `6` `TopoRole` vào `kTopoRoleNames[]` (`topoRoleToString/parseTopoRole`) & `3` feature Surface vào `isKnownFeatureType` (`~12` dòng → `<= 203`). |
| `src/app/ModernShellHelpers.cpp` | **197** | 550 | **353** | **AN TOÀN** | Thêm icon Surface + đồng bộ Folder #5 `SurfaceBodies` (`BodyKind::SurfaceShell`) ở `SF-S4`, và `appendSurfaceWave2FinderItems` ở `SF-S5` (`~37` dòng → `<= 234`). |
| `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.h` | **178** | 220 | **42** | **TRUNG BÌNH** | Chỉ thêm `~10` dòng API Surface (`<= 188`). |
| `libs/TubeCAD.Model/include/TubeCAD/Model/Core/TopoRef.h` | **173** | 220 | **47** | **TRUNG BÌNH** | Thêm `6` enum `TopoRole` (`+6` dòng → `179 <= 220`; giữ nguyên 5 trường sống `SemanticFaceKey`). |
| `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/DualZoneSidebarPanel.h` | **138** | 220 | **82** | **AN TOÀN** | Thêm `SurfaceBodies = 4`, `kKeepOutRole`, `setEntityKeepOut`, `m_keepOutEntityIds`, `entityKeepOutToggled` (`~20` dòng → `<= 158`). |
| `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/CommandManagerBarV2.h` | **130** | 220 | **90** | **AN TOÀN** | Thêm `SurfaceSubD = 3`, `setSubDModeActive`, `m_subDMainBtn/ArrowBtn` (`~16` dòng → `<= 146`). |
| `libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CadWorkspaceDocument.h` | **114** | 220 | **106** | **AN TOÀN** | Thêm `setEmbedCachedBrepZ(bool)` (`Q2` mặc định `true`) & `lastLoadWarnings()` (`~10` dòng → `<= 124`). |

---

## 2. Lộ Trình Thực Thi 7 Chặng (`SF-S1` → `SF-S7`), Đồ Thị CMake DAG & 4 Điểm Dừng (`PAUSE #1..#4`)

### 2.1. Sơ Đồ Lộ Trình & 4 Điểm Dừng Kiểm Soát (`PAUSE #1..#4`)

```mermaid
flowchart LR
    S1["SF-S1 (L1 SubDCore)\nSubDCage Ext, TopoOps,\nSymmetry, FastTessellator,\nPrimitivesExt + OBJ"] --> S2["SF-S2 (L1 SubDCore/Scan)\nSmartROI, Keep-Out & Q4\nWheelArch, ShrinkWrap Hybrid,\nDiagnostic Thicken"]
    S2 --> P1{{"PAUSE #1\nLayer 1 Headless Gate\n0% OCCT/Qt/VTK\nGuardrails == 0"}}
    P1 --> S3["SF-S3 (L2 SurfaceBRep & Model)\nPath A DAG, FaceProvenance,\nCAD Match, 3 Features, Boss,\nSTEP Q3, .tcproj v3 Q2, Oracles"]
    S3 --> P2{{"PAUSE #2\nLayer 2 Model + OCCT Gate\nFeatureRegistry == 17\n.tcproj v3 + STEP PASS"}}
    P2 --> S4["SF-S4 (L3-L4 Desktop Shell)\nTab #7 17 SVG, Sidebar #5,\nLIFO Filter, Triad, Overlay,\nCards INS-SF-01/02"]
    S4 --> P3{{"PAUSE #3\nDesktop Shell & Edit Gate\nLive INS-SF-01/02 PASS\nMainWindow == 380"}}
    P3 --> S5["SF-S5 (L3-L4 Full Desktop)\nInspectionStrip & Mutual Excl,\nKeepOut/SW/Thicken UI, Async\nWorkers, Boss, Export, [S]"]
    S5 --> P4{{"PAUSE #4\nFull Desktop Surface Gate\nLive INS-SF-01..04\nDual-Theme 1366x768 PASS"}}
    P4 --> S6["SF-S6 (WASM & Co-Pilot)\ntubecad_kernel.wasm <=+350KiB,\nLockstep TubeScript Py<->TS,\nWeb Lite Vitest & Ctrl+K"]
    S6 --> S7["SF-S7 (Cold 6-Axis Audit)\ninspire-debug TubeCAD.exe\n+ PG1_aligned.stl, Close\n25/25 Ledger & Full Gates"]
```

### 2.2. Đồ Thị CMake DAG (`Path A` — Phi Chu Trình)

```mermaid
flowchart BT
    Scan["L1: TubeCAD.Scan"] --> SubD["L1: TubeCAD.SubDCore\n(0% OCCT / 0% Qt / 0% VTK)"]
    SubD --> SBRep["L2: TubeCAD.SurfaceBRep\n(OCCT 7.9.0, 0% Qt / 0% VTK)"]
    Geom["L1: TubeCAD.Geometry"] --> Model["L2: TubeCAD.Model\n(PartDocument, FeatureRegistry==17)"]
    Scan --> Model
    SBRep --> Model
    Model --> WS["L2: TubeCAD.Workspace\n(VerifierLoop, SandboxRpc, TCMS)"]
    SBRep --> WS
    Model --> UI["L4: TubeCAD.UI / SurfaceTools"]
    WS --> Wasm["WASM: tubecad_kernel.wasm\n(emsdk 3.1.56, L1-L2 only)"]
    UI --> Exe["L4: TubeCAD.exe\n(MainWindow.cpp == 380)"]
```

> **Phát hiện CMake bắt buộc sửa ở `SF-S3`:** Trong `CMakeLists.txt` hiện hành (`L644–657`), `add_subdirectory(libs/TubeCAD.SubDCore)` và `add_subdirectory(libs/TubeCAD.SurfaceBRep)` đang nằm **SAU** `add_subdirectory(libs/TubeCAD.Model)`. Tại `SF-S3`, phải dời 2 dòng này lên **TRƯỚC** `add_subdirectory(libs/TubeCAD.Model)` (ngay sau `TubeCAD.Parametric`; `TubeCAD.Scan` đã được add tại `L525`), và làm tương tự trong `cmake/TubeCADWasm.cmake` (`L120–136`, gỡ bỏ duplicate trong nhánh `TUBECAD_WASM_SURFACE_POC`) để bảo đảm cả Desktop x64 lẫn Emscripten WASM đều hợp lệ 100%.

### 2.3. Bảng Tóm Tắt 7 Chặng `SF-S1..SF-S7` × 4 Điểm Dừng `PAUSE #1..#4`

| Chặng | Trạng thái | Tầng / Thư Viện Trọng Tâm | Function IDs Phủ Chính (`INS-SF-*`) | Golden Benchmarks Phủ | Điểm Dừng |
|---|---|---|---|---|---|
| **`SF-S1`** | **`[x]` DONE** | L1 `TubeCAD.SubDCore` (Topo, Symmetry, FastTess, Primitives, OBJ) | `01/F04`, `02/F01..F08` *(L1)*, `03/F03` *(Draft)*, `04/F06` *(.obj)* | `GB-SF-02, 03, 04, 05 (Flat), 06 (Loft), 09 (Flange), 10 (Draft), NEG-03 (1-ring)` | — |
| **`SF-S2`** | **`[x]` DONE** | L1 `TubeCAD.SubDCore` / `Scan` (SmartROI, KeepOut, Q4 WheelArch, ShrinkWrap, Thicken) | `01/F05, F06`, `02/F02, F08` *(Pin)*, `03/F01, F02`, `04/F01` | `GB-SF-01, 06, 08, 10 (MoldOffset), NEG-01` | **`[x] PAUSE #1`** |
| **`SF-S3`** | **`[x]` DONE** | L2 `SurfaceBRep`, `Model` (`Path A`), `Workspace` (`VerifierLoop`) | `01/F02, F03`, `02/F05, F08` *(Match)*, `03/F01` *(Oracle)*, `04/F02..F06` | `GB-SF-03, 04, 05, 07, 09, 11, NEG-02, NEG-03, NEG-05, NEG-06 (Cache)` | **`[x] PAUSE #2`** |
| **`SF-S4`** | **`[x]` DONE** | L3–L4 Shell v2.1, LIFO Event Isolation & Interactive Edit (`INS-SF-01/02`) | `01/F01..F06`, `02/F01..F08`, `03/F04`, `04/F07` *(0 stub)* | `GB-SF-UI-01`, `GB-SF-NEG-03 (UI)`, `GB-SF-NEG-04` + Live `INS-SF-01/02` | **`[x] PAUSE #3`** |
| **`SF-S5`** | **`[x]` DONE** | L3–L4 Inspection Strip, KeepOut/SW/Thicken UI, Async Workers, Boss, Export, `[S]` (`INS-SF-03/04`) | `01/F02, F03`, `03/F01..F03`, `04/F01..F07` | `GB-SF-UI-01 ([S])`, `GB-SF-UI-02`, `GB-SF-NEG-06 (Async)` + Live `INS-SF-03/04` | **`[x] PAUSE #4`** |
| **`SF-S6`** | **`[x]` DONE** | Dual-Edition WASM (`tubecad_kernel.wasm`), Lockstep DSL (`Py↔TS`), Web Lite & Ctrl+K | `01/F03, F04, F06`, `03/F01, F02`, `04/F01..F05` *(WASM/AI)* | `GB-SF-12` (Desktop↔WASM `<0.01%`, `<5s`, `.wasm.br <= +350 KiB`) | — |
| **`SF-S7`** | **`[x]` DONE** | Cold 6-Axis `inspire-debug` Live Audit (`TubeCAD.exe` + `PG1`) & Đóng Kín 25/25 Ledger | **Toàn bộ `25/25` Function IDs** (`INS-SF-01..04`) | **Full `20/20` `GB-SF-*`** + `159/159` CTest + `12/12` Vitest + `11/11` Playwright + Guardrails + `approval_tool.py` | **`[x] SIGN-OFF`** |

---

## 3. Phân Rã Chi Tiết 7 Chặng Thực Thi (`SF-S1` → `SF-S7`)

---

### `[x]` Chặng `SF-S1` — Layer 1 `TubeCAD.SubDCore`: Topology Ops, Live Symmetry, FastTessellator (`< 4 ms` + Draft), Primitives Ext & `.obj` Quad Codec *(VERIFIED `2026-12-05` — `6/6` CTests PASS)*

#### (a) Function IDs & Upgrades Phủ
- **`INS-SF-01 / F04`** (`UP-SF-09`: `Sub-D Loft` + `Offset Wrap +12 mm` quanh Keep-Out/AABB/Mesh)
- **`INS-SF-02 / F01`** (`UP-SF-03`: `SubDFastTessellator < 4 ms`, `Extrude`, `Paint Relax`, kiểm đảo pháp tuyến 1-ring `< 2 ms` + BVH self-intersect)
- **`INS-SF-02 / F02`** (`UP-SF-03, UP-SF-11`: `Quad Draw` tạo đỉnh/mặt + `Wrap Around` quanh ống khung)
- **`INS-SF-02 / F03`** (`Insert Edge Loop` bắt `50%`, `Offset Loop`, `Knife Split`, `Chamfer Edge`)
- **`INS-SF-02 / F04`** (`UP-SF-03`: `Bridge`, `Quad Fill`, `Smart Fill`, `Merge/Sew`, `Delete` vs `Dissolve`, `Subdivide Selection`, `Flip Normals`)
- **`INS-SF-02 / F05`** (`UP-SF-10`: `Return Flange 15–25 mm` gắn tag `kRegionFlange` + bảo vệ góc lõm chống gập)
- **`INS-SF-02 / F06`** (`UP-SF-04`: `Crease Brush` + `Auto-Fade Dart Tips` `10 → 3 → 1 → 0`, giữ nguyên đầu chạm biên hở)
- **`INS-SF-02 / F07`** (`UP-SF-07`: `Live Symmetry` bám `Symmetry Plane` ICP, auto-weld `|d| <= 0.5 mm`, kẹp mềm vượt trục, khóa tiếp tuyến `G¹ <= 0.1°`)
- **`INS-SF-02 / F08`** (`UP-SF-08, UP-SF-11`: `pinnedVertices`, `freePullVertices`, `FlattenToPlane <= 0.01 mm` gắn composite tag `kRegionFlatPad`)
- **`INS-SF-03 / F03`** (`UP-SF-12`: tính góc `Draft Angle` từng đỉnh `<= 0.05°` + phân loại 3 dải màu Đỏ/Vàng/Xanh trong `SubDFastTessellator`)
- **`INS-SF-04 / F06`** (Import/Export `.obj` thuần quad nhẹ theo `R100` tr.80, 82)

#### (b) Bảng File Map Chi Tiết (`0%` OCCT / `0%` Qt / `0%` VTK)

| Hành động | Đường dẫn Đầy đủ | Dòng Hiện Tại | Dự Toán Mới / Sau Sửa | Trần | Nội dung Kỹ thuật & Tách Companion |
|---|---|---:|---:|---:|---|
| **Modify** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDCage.h` | 113 | ~142 | 220 | Thêm `pinnedVertices()`, `freePullVertices()`, hằng `kSkinOuter=1/Inner=2/Rim=3`, `kRegionFlatPad/Flange`, helper `packFaceGroup/unpackSkinLayer/unpackUserRegion`. |
| **Modify** | `libs/TubeCAD.SubDCore/src/SubDCage.cpp` | 451 | ~482 | 550 | Cài đặt truy cập `pinned/freePull` & clear/validate bảo toàn chỉ số. |
| **Create** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDTopologyOps.h` | — | ~175 | 220 | API thuần Layer 1 cho toàn bộ phép toán topo + kiểm 1-ring fold & BVH self-intersect (`ERR_SUBD_SELF_INTERSECT`). |
| **Create** | `libs/TubeCAD.SubDCore/src/SubDTopoExtrudeAndLoop.cpp` | — | ~460 | 550 | `extrudeFaces/Edges`, `returnFlange` (`15–25 mm`, tag `SubDFlange`, anti-fold góc lõm), `insertEdgeLoop` (`50%` snap, preserve curvature), `offsetLoop`, `knifeSplit`, `chamferEdges`. |
| **Create** | `libs/TubeCAD.SubDCore/src/SubDTopoBridgeFillDissolve.cpp` | — | ~450 | 550 | `bridgeEdgeLoops` (untwist + transition loop khi lệch số cạnh), `quadFill`, `smartFill`, `mergeVertices`, `sewBoundaryEdges`, `deleteSelection`, `dissolveSelection`, `subdivideSelection`, `flipNormals`, `quadDrawAddQuad`, `wrapAroundCylinder`. |
| **Create** | `libs/TubeCAD.SubDCore/src/SubDTopoCreaseFlattenCheck.cpp` | — | ~420 | 550 | `paintCrease`, `autoFadeDartTips` (`10→3→1→0`, `fadePreserveBoundaryEnds=true`), `flattenToPlane` (`<= 0.01 mm` + `kRegionFlatPad`), `paintRelax`, kiểm đảo pháp tuyến 1-ring (`< 2 ms`) + tự cắt BVH phi cục bộ. |
| **Create** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDSymmetryOps.h` | — | ~110 | 220 | `SymmetryPlaneSpec`, `SymmetryResult` (`WARN_SYMMETRY_WELDED`), `applyLiveSymmetry`, `clampDragAcrossPlane`, `enforceCenterlineG1`. |
| **Create** | `libs/TubeCAD.SubDCore/src/SubDSymmetryOps.cpp` | — | ~380 | 550 | Phản chiếu theo mặt đối xứng ICP/Datum, auto-weld đỉnh `\|d\| <= 0.5 mm` (chặn hút đỉnh `\|d\| > weldTol`), kẹp mềm về `d = 0`, khóa tiếp tuyến ngang trục `G¹ <= 0.1°`, hỗ trợ `KeepBothHalves`. |
| **Create** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDFastTessellator.h` | — | ~130 | 220 | Pre-baked `OpenSubdiv::Far::LimitStencilTable` (`4×4` mẫu/quad), `FastTessMesh` (`positions, normals, draftAnglesDeg, draftBands, quadIndices`), `updatePositions`, `computeDraftAngles`. |
| **Create** | `libs/TubeCAD.SubDCore/src/SubDFastTessellator.cpp` | — | ~440 | 550 | Tiền tính bảng stencil 1 lần khi đổi topology; khi kéo đỉnh chỉ chạy `UpdateValues` (`O(\|stencils\|)`, `< 4 ms` cho `1,200` quads, sai số `<= 1e-6 mm` so với `Bfr::Surface<double>`), `0` heap allocation trong hot-loop; tính `Draft Angle` `<= 0.05°` + phát `WARN_DRAFT_UNDERCUT`. |
| **Create** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDPrimitivesExt.h` | — | ~105 | 220 | `LoftProfileLoop`, `SubDLoftOptions`, `OffsetWrapOptions` (`+12 mm` quanh Keep-Out mesh/AABB). |
| **Create** | `libs/TubeCAD.SubDCore/src/SubDPrimitivesExt.cpp` | — | ~410 | 550 | `makeSubDLoft` (từ `>= 2` profile kín, trả `ERR_LOFT_OPEN_OR_MISMATCH` nếu hở/tự cắt/`< 2` sketch) và `makeOffsetWrap` (vỏ bao quad sạch cách bề mặt Keep-Out `+12 mm`, `quadRatio == 100%`, `validate() == true`). |
| **Create** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDObjCodec.h` | — | ~55 | 220 | `importQuadObj` / `exportQuadObj` (chuẩn `.obj` quad `R100` tr.80, 82). |
| **Create** | `libs/TubeCAD.SubDCore/src/SubDObjCodec.cpp` | — | ~230 | 550 | Đọc/ghi `.obj` thuần quad + kiểm tra hợp lệ `SubDCage::validate()`. |

#### (c) CMake & `guardrails_baseline.json` Delta
- **Modify `libs/TubeCAD.SubDCore/CMakeLists.txt`:** Thêm `7` file `.cpp` & `5` file `.h` mới vào `SUBDCORE_SOURCES` / `SUBDCORE_HEADERS`. Giữ nguyên `AUTOMOC OFF`, `EIGEN_MPL2_ONLY`, `0` phụ thuộc OCCT/Qt/VTK.
- **Create `tests/SurfaceTests.cmake` + Modify `tests/CMakeLists.txt` (+1 dòng `include(SurfaceTests.cmake)` đặt TRƯỚC dòng `3606` `TubeCADTestChecks.cmake`):** Đăng ký các target test Layer 1 không kéo OCCT/Qt/VTK (dùng cờ CLI `--subtest` cho các executable chạy nhiều CTest giống `test_sm_s4_dfm_and_foldsim`, đảm bảo `tubecad_enable_directory_test_assertions()` bật `/UNDEBUG` cho toàn bộ test Release mới).
- **`guardrails_baseline.json`:** **0 thay đổi** (`libs/TubeCAD.SubDCore/` đã nằm sẵn trong `strictNoGuiOrVtkPrefixes`).

#### (d) Bộ Test TDD (RED → GREEN → REFACTOR) Phủ `GB-SF-*`
- `tests/Unit/test_sf_s1_fast_tessellator.cpp` → **`SubDFastTessellatorTest`** — phủ **`GB-SF-02`** (`1,200` quads `4×4`, trung vị 50 khung `< 8 ms` / mục tiêu `< 4 ms`, `||P_fast - P_Bfr||_inf <= 1e-6 mm`, góc pháp tuyến `<= 1e-4 deg`) & **`GB-SF-10` (Draft Angle)** (`+5°/+1°/-3°` phân loại `100%` Xanh/Vàng/Đỏ, sai số `<= 0.05°`, `WARN_DRAFT_UNDERCUT`, đảo hướng `-Z`).
- `tests/Unit/test_sf_s1_topology_and_flange.cpp` → **`SubDTopologyOpsTest`**, **`SubDReturnFlangeTest`**, **`SubDCreaseDartTest`** — phủ **`GB-SF-03`** (`Auto-Fade Dart Tips` `10→3→1→0` vs đối chứng tắt auto-fade, giữ nguyên đầu chạm biên), **`GB-SF-05` (phần `Flatten <= 0.01 mm` + tag `kRegionFlatPad`)**, **`GB-SF-09` (phần `Return Flange 20.0 ± 0.2 mm` + tag `SubDFlange`)**, **`GB-SF-NEG-03` (1-ring fold `< 2 ms` + BVH self-intersect -> `ERR_SUBD_SELF_INTERSECT`)**, và round-trip `SubDObjCodec`.
- `tests/Unit/test_sf_s1_symmetry_and_primitives.cpp` → **`SubDSymmetryOpsTest`**, **`SubDPrimitivesExtTest`** — phủ **`GB-SF-04`** (nhiễu `±0.35 mm -> |x| <= 1e-6 mm`, `WARN_SYMMETRY_WELDED (9)`, `|x| = 1.2 mm` không bị hút nhầm, kẹp mềm vượt trục `-5 mm -> 0`, `G¹ <= 0.1°`, `KeepBothHalves`) & **`GB-SF-06` (phần `Sub-D Loft` + `ERR_LOFT_OPEN_OR_MISMATCH` + `Offset Wrap +12 mm`)**.

#### (e) Lệnh Kiểm Chứng Thoát Chặng `SF-S1`
```powershell
& "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release --target test_sf_s1_fast_tessellator test_sf_s1_topology_and_flange test_sf_s1_symmetry_and_primitives test_surface_poc_p1_opensubdiv_brep test_surface_poc_p2_thicken_shrinkwrap test_surface_poc_p3_remesh_cleaner
ctest --test-dir out/vscode-build -C Release --output-on-failure -R "SubDFastTessellatorTest|SubDTopologyOpsTest|SubDReturnFlangeTest|SubDCreaseDartTest|SubDSymmetryOpsTest|SubDPrimitivesExtTest|SurfacePocP[123]Test|ArchitectureGuardrailsTest"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1
```

---

### `[x]` Chặng `SF-S2` — Layer 1 `TubeCAD.SubDCore` / `Scan`: Smart Scan ROI, Keep-Out & `4 Wheel Arch Envelopes` (`Q4`), ShrinkWrap Hybrid (`Pin/Free-Pull`), Diagnostic Thicken *(VERIFIED `2026-12-05` — `5/5` CTests PASS)*

#### (a) Function IDs & Upgrades Phủ
- **`INS-SF-01 / F05`** (`UP-SF-01`: `ScanSmartRoiOps` — `Box`, `Lasso` frustum, `Plane Cut`, `CurvedSurfaceFlood` với `planarityTol = ∞`, tách `Fill Pinholes <= 30` vs `Keep Selected Holes` `keepHoleLoopIds`, phát `INFO_HOLES_PRESERVED` / `ERR_ROI_EMPTY_OR_DEGENERATE`, zero-copy trên `ImmutableRawMesh`)
- **`INS-SF-01 / F06`** (`UP-SF-02`: móc tùy chọn `symmetryPlane` guide trên `InstantMeshesAdapter`, bảo toàn `100%` quad `< 2.5 s` & `hardCreaseEdgeCount <= 12` trên `PG1`)
- **`INS-SF-02 / F02` & `F08`** (truy vấn `ScanBvh` Magnet & vùng `Pin` tím / `Free-Pull` trong ShrinkWrap)
- **`INS-SF-03 / F01`** (`UP-SF-09`, **`Q4`**: `KeepOutClearanceEngine` gom STL + Tube + Solid + **4 khối `WheelArchEnvelopeBuilder`** `< 200` dòng `.cpp` vào `Unified Keep-Out ScanBvh` `< 5 ms`, glow `c_eff = d_BVH - t_inward < minClearance`, **`Auto Push-Out`** giải ngược stencil đạt `min(dist - t) >= 9.95 mm`, phát `WARN_KEEPOUT_CLEARANCE` / `WARN_PUSHOUT_PINCHED` / `ERR_INVALID_WHEEL_ARCH_PARAMS`)
- **`INS-SF-03 / F02`** (`UP-SF-05, UP-SF-11`: nâng cấp `ShrinkWrapSolver` — `pinnedVertices` $\omega=2.0$, `freePullVertices` $\omega=0$, thanh trượt `smoothFitRatio ∈ [0,1]`, đối xứng trục `G¹`, và `SignedDeviationMap` `RMS / P95 / P99 / Max`)
- **`INS-SF-04 / F01`** (`UP-SF-06, UP-SF-12`: nâng cấp `SubDCageThickener` — composite `packedGroup = (skinLayer << 16) | (userRegionId & 0xFFFF)`, luôn gán `edgeBoundaryTag` kể cả khi `rimCrease == 0`, xuất `clampedVertexIndices` & `perVertexThicknessMm` khi `t_local < 0.7 * t` → `WARN_THICKEN_CLAMPED`, `rimProfile`: `SoftBevel(2.5) / Rounded / Flat`, và **`Mold Clearance Offset`** dịch $\mathbf{V}_v^{\text{base}} = \mathbf{V}_v + m\,\hat{\mathbf{n}}_v$ trước rồi mới offset $\mathbf{V}_v^{\text{opp}}$ bảo toàn chiều dày thành $t$)

#### (b) Bảng File Map Chi Tiết (`0%` OCCT / `0%` Qt / `0%` VTK)

| Hành động | Đường dẫn Đầy đủ | Dòng Hiện Tại | Dự Toán Mới / Sau Sửa | Trần | Nội dung Kỹ thuật & Tách Companion |
|---|---|---:|---:|---:|---|
| **Create** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/ScanSmartRoiOps.h` | — | ~130 | 220 | `SmartRoiMode` (`Box/Lasso/PlaneCut/CurvedFlood`), `LassoFrustum`, `CurvedFloodOptions` (`maxDihedralDeg=18.0`, `planarityTol = ∞`), `keepHoleLoopIds`, `SmartRoiResult` (`INFO_HOLES_PRESERVED`, `ERR_ROI_EMPTY_OR_DEGENERATE`). |
| **Create** | `libs/TubeCAD.SubDCore/src/ScanSmartRoiOps.cpp` | — | ~460 | 550 | Cắt chọn zero-copy trực tiếp trên `ImmutableRawMesh + ScanBvh` (0 mutation checksum gốc), `CurvedSurfaceFlood` theo góc pháp tuyến giữa 2 tam giác kề (khắc phục giới hạn `planarityTolMm=1.5` của `ScanRegionGrowing`), tách danh sách vòng lỗ để `Fill Pinholes <= 30` không lấp lỗ `keepHoleLoopIds`. |
| **Create** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/KeepOutClearanceEngine.h` | — | ~135 | 220 | `KeepOutSourceMesh`, `KeepOutQueryResult` (`perVertexEffectiveClearanceMm`, `minClearanceMm`, `violatingVertices`, `WARN_KEEPOUT_CLEARANCE`), `AutoPushOutOptions`, `AutoPushOutResult` (`WARN_PUSHOUT_PINCHED`). |
| **Create** | `libs/TubeCAD.SubDCore/src/KeepOutClearanceEngine.cpp` | — | ~450 | 550 | Hợp nhất lưới Keep-Out (STL + Tube + Solid + 4 Wheel Arch) thành 1 `Unified ScanBvh` (`< 5 ms` truy vấn), tính $c_{\text{eff}}(v) = d_{\text{BVH}}(\mathbf{P}_v) - t_{\text{inward}}$, giải ngược stencil cục bộ `Auto Push-Out` có chống tự cắt 1-ring & phát hiện kẹp 2 phía (`WARN_PUSHOUT_PINCHED`). |
| **Create** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h` | — | ~75 | 220 | `WheelArchParams` (`OD, widthMm, bumpMm, reboundMm, frontSteerDeg, rearSteerDeg, wheelbaseMm, trackFront/RearMm`) + `ERR_INVALID_WHEEL_ARCH_PARAMS`. |
| **Create** | `libs/TubeCAD.SubDCore/src/WheelArchEnvelopeBuilder.cpp` | — | ~185 | **200 (`Q4`)** | Sinh **4 khối bao kín hành trình bánh xe** quét đầy đủ `±steerDeg` × `[+bump, -rebound]` trong `< 15 ms`, sai số 8 đỉnh cực trị `<= 0.50 mm`, từ chối cứng `OD<=0`, `W<=0`, `\|Steer\|>55°`, `NaN/Inf`. |
| **Modify** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/ShrinkWrapSolver.h` | 80 | ~118 | 220 | Thêm `respectPinFreePull = true`, `smoothFitRatio = 0.5`, `useSymmetryPlane`, `SymmetryPlaneSpec`, và `SignedDeviationMap` (`perSampleSignedMm, rmsMm, p95Mm, p99Mm, maxMm`). |
| **Create** | `libs/TubeCAD.SubDCore/src/ShrinkWrapDeviationAndZones.h` | — | ~65 | 220 | Companion helper tính trọng số vùng `Pin/Free-Pull`, điều biến `wThinPlate/wBoundaryFairing` theo `smoothFitRatio`, và `SignedDeviationMap`. |
| **Create** | `libs/TubeCAD.SubDCore/src/ShrinkWrapDeviationAndZones.cpp` | — | ~290 | 550 | Cài đặt phân vị `P95/P99`, lọc vùng `freePullVertices` ($\omega=0$) & `pinnedVertices` ($\omega=2.0$), ràng buộc đối xứng `G¹`. |
| **Modify** | `libs/TubeCAD.SubDCore/src/ShrinkWrapSolver.cpp` | 406 | ~455 | 550 | Gọi `ShrinkWrapDeviationAndZones` để giải bài toán lai `Pin/Free-Pull` & xuất `SignedDeviationMap`. |
| **Modify** | `libs/TubeCAD.SubDCore/src/ShrinkWrapHelpers.cpp` | 439 | ~468 | 550 | Truyền trọng số vùng $\omega_i$ vào ma trận normal equations `ConjugateGradient/SparseLU`. |
| **Modify** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDCageThickener.h` | 38 | ~78 | 220 | Thêm `enum class RimProfile { SoftBevel = 0, Rounded = 1, Flat = 2 }`, `double moldClearanceOffsetMm = 0.0`, `std::vector<int> clampedVertexIndices`, `std::vector<double> perVertexThicknessMm`, `bool warnClamped = false`. |
| **Create** | `libs/TubeCAD.SubDCore/src/SubDCageThickenerHelpers.h` | — | ~65 | 220 | Companion helper cho `Mold Clearance Offset` (`V_base = V + m*n`), `Soft Bevel (2.5) / Rounded / Flat` rim & chẩn đoán `clampedVertexIndices` (`t_local < 0.7 * t`). |
| **Create** | `libs/TubeCAD.SubDCore/src/SubDCageThickenerHelpers.cpp` | — | ~260 | 550 | Cài đặt composite `packedGroup = (skinLayer << 16) \| (userRegionId & 0xFFFF)`, luôn gán `edgeBoundaryTag`, đo `perVertexThicknessMm` & `WARN_THICKEN_CLAMPED`. |
| **Modify** | `libs/TubeCAD.SubDCore/src/SubDCageThickener.cpp` | 472 | ~465 | 550 | Thay ghi đè cứng `1/2` bằng gọi `SubDCageThickenerHelpers` (giảm nhẹ số dòng thay vì phình quá 500). |
| **Modify** | `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/IQuadRemeshAdapter.h` | 46 | ~56 | 220 | Thêm tùy chọn `bool useSymmetryGuide = false; Eigen::Vector3d symOrigin, symNormal;`. |
| **Modify** | `libs/TubeCAD.SubDCore/src/InstantMeshesAdapter.cpp` | 513 | ~525 | 550 | Móc tùy chọn `symmetryPlane` guide gọi qua `SubDSymmetryOps` (`+12` dòng, dưới trần `550`). |

#### (c) CMake & `guardrails_baseline.json` Delta
- **Modify `libs/TubeCAD.SubDCore/CMakeLists.txt`:** Thêm `5` `.cpp` và `5` `.h` mới.
- **Modify `tests/SurfaceTests.cmake`:** Đăng ký `ScanSmartRoiTest`, `SurfacePg1AutoQuadTest`, `KeepOutAndWheelArchTest`, `ShrinkWrapHybridZoneTest`, `SubDDiagnosticThickenTest`.
- **`guardrails_baseline.json`:** **0 thay đổi**.

#### (d) Bộ Test TDD (RED → GREEN → REFACTOR) Phủ `GB-SF-*`
- `tests/Unit/test_sf_s2_smart_roi_and_autoquad.cpp` → **`ScanSmartRoiTest`** & **`SurfacePg1AutoQuadTest`** — phủ **`GB-SF-01`** (`PG1_aligned.stl` `7.3M` tris zero-copy checksum, ROI A `Lasso` + `CurvedSurfaceFlood` + `keepHoleLoopIds` → `INFO_HOLES_PRESERVED`, `Auto-Quad 500q` `100%` quad `< 2.5 s`, `hardCreaseEdgeCount <= 12`, đối chứng bo trơn `R=16` `0` crease giả, ROI rỗng `ERR_ROI_EMPTY_OR_DEGENERATE`).
- `tests/Unit/test_sf_s2_keepout_and_wheelarch.cpp` → **`KeepOutAndWheelArchTest`** — phủ **`GB-SF-06`** (ống `Ø32` xuyên `-4 mm` → `WARN_KEEPOUT_CLEARANCE`, BVH `< 10 ms`, `Auto Push-Out` → `min(dist - t) >= 9.95 mm`, `0` 1-ring fold; đối chứng `14 mm` `0` vi phạm; kẹp 2 phía → `WARN_PUSHOUT_PINCHED`; `WheelArchEnvelopeBuilder` `4` khối `< 15 ms`, sai số 8 đỉnh `<= 0.50 mm`; biên âm `OD<=0`, `|Steer|=60°` → `ERR_INVALID_WHEEL_ARCH_PARAMS`).
- `tests/Unit/test_sf_s2_shrinkwrap_hybrid.cpp` → **`ShrinkWrapHybridZoneTest`** — phủ **`GB-SF-08`** (`Pin` viền `RMS <= 0.150 mm`, `Free-Pull` phồng `+60 mm` giữ `|Δ_apex| <= 1.00 mm`, đối chứng tắt `respectPinFreePull` tụt `> 10 mm`) & phần `Shrink Wrap L1` của **`GB-SF-01`** (`PG1 RMS <= 0.150 mm`, `P95 <= 0.150 mm`).
- `tests/Unit/test_sf_s2_diagnostic_thicken.cpp` → **`SubDDiagnosticThickenTest`** — phủ **`GB-SF-NEG-01`** (`R=1.2 mm, t=3.0 mm` → `WARN_THICKEN_CLAMPED`, `clampedVertexIndices` không rỗng, đối chứng `R=8.0 mm` `0` clamped) & **`GB-SF-10` (phần `Mold Clearance Offset -0.30 mm`)** (mặt ngoài dịch `-0.300 ± 0.010 mm`, chiều dày giữ `3.00 ± 0.05 mm`, composite `packedGroup` giữ nguyên `kRegionFlatPad` & `kRegionFlange`).

#### (e) Lệnh Kiểm Chứng Thoát Chặng `SF-S2`
```powershell
& "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release --target test_sf_s2_smart_roi_and_autoquad test_sf_s2_keepout_and_wheelarch test_sf_s2_shrinkwrap_hybrid test_sf_s2_diagnostic_thicken test_surface_poc_p2_thicken_shrinkwrap test_surface_poc_p3_remesh_cleaner
ctest --test-dir out/vscode-build -C Release --output-on-failure -R "ScanSmartRoiTest|SurfacePg1AutoQuadTest|KeepOutAndWheelArchTest|ShrinkWrapHybridZoneTest|SubDDiagnosticThickenTest|SubDFastTessellatorTest|SubDTopologyOpsTest|SubDReturnFlangeTest|SubDCreaseDartTest|SubDSymmetryOpsTest|SubDPrimitivesExtTest|SurfacePocP[123]Test|ArchitectureGuardrailsTest"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1
```

---

> ### >>> `[x]` `[PAUSE #1]` — Cổng Duyệt Layer 1 Headless (`SubDCore` + `Scan`) *(REACHED & VERIFIED `2026-12-05` — DỪNG CHỜ USER NGHIỆM THU)*
> **Điều kiện dừng bắt buộc trước khi sang `SF-S3`:**
> - `[x]` **100% CTest Layer 1 PASS** (`11` test suite mới `SF-S1..S2` + `SurfacePocP1..P3` + `ArchitectureGuardrailsTest` = **`15/15` PASS** tại `debug_output/surface-wave1-s1-s2/ctest-sf-s1-s2-and-poc.log`).
> - `[x]` **Xác nhận `0%` `#include` OCCT / Qt / VTK** trong toàn bộ `libs/TubeCAD.SubDCore/` (`AUTOMOC OFF`, `EIGEN_MPL2_ONLY`); **`WheelArchEnvelopeBuilder.cpp == 180` dòng `< 200` (`Q4`)**.
> - `[x]` **`check_guardrails.ps1` == `0` vi phạm** (`1,023` file C++), `0` tăng ratchet (`32`), `MainWindow.cpp == 380`.
> - `[x]` Báo cáo bằng chứng định lượng `GB-SF-01, 02, 03, 04, 06, 08, 10, NEG-01, NEG-03` gửi User nghiệm thu trước khi mở khóa `SF-S3`.

---

### Chặng `SF-S3` — Layer 2 `TubeCAD.SurfaceBRep`, `TubeCAD.Model` (`Path A`) & `TubeCAD.Workspace`: Provenance, CAD Match, Native Features, `Fairing Boss`, STEP `Q3`, `.tcproj v3` `Q2` & Oracles

#### (a) Function IDs & Upgrades Phủ
- **`INS-SF-01 / F02` & `F03`** (`BodyKind::SurfaceShell`, `FeatureRegistry::registerSurfaceDefinition` giữ cứng `allDefinitions().size() == 17`, `SubDSurfaceFeature` sống nguyên sinh trong `PartDocument` + `DependencyGraph` + Rollback)
- **`INS-SF-02 / F05` & `F08`** (`TopoRole::SubDFlange` & `SubDFlatPad` sống xuyên `Thicken → OcctPatchPacking → Sewing/ShapeFix → SemanticFaceKey`; `OcctCadBoundaryMatcher` đạt `G0 <= 0.05 mm`, `G1 <= 1.0°`, `Delete & Knit` + `WARN_CAD_MATCH_GAP`)
- **`INS-SF-03 / F01`** (`VerifierLoopSurfaceOracles`: Keep-Out, Self-Intersect, Draft, OuterSkinUntouched)
- **`INS-SF-04 / F02`** (`FaceProvenanceMap` trong `OcctPatchBridge` với mặc định `enableBfrG1Refinement = true` + `ERR_BREP_CONVERT_INVALID` & `WARN_MISSING_TOPOREF` isolation)
- **`INS-SF-04 / F03`** (`SurfaceTrimFeature` bọc trực tiếp `OcctSurfaceTrimSplitOps::trimByProjectedSketch` đã PASS từ Spike `P5`!)
- **`INS-SF-04 / F04`** (`SplitPanelsFeature` bọc trực tiếp `OcctSurfaceTrimSplitOps::splitPanelsWithGap` & `matchPanelUids` đã PASS từ Spike `P5`, đăng ký multi-body kèm `panelUid` vào `BodyRegistry` + `SemanticFaceKey::instanceIndex`)
- **`INS-SF-04 / F05`** (`ExtrudeFeature` + `ExtrudeFairingBossOps`: `upToBodyEmbedMm` dịch cutter theo `+unitDir * (+embed)` với `0 < embed <= min(0.4, 0.4*t)` + khóa bất biến cứng `OuterSkinUntouched` → `ERR_BOSS_BREACHED_OUTER_SKIN`)
- **`INS-SF-04 / F06`** (`Q2` `.tcproj v3` `cachedBrepZ` zlib+Base64 mặc định `ON` + `cageSha256` + zip-bomb guard `<= 64 MiB` / `<= 100×` → `ERR_CACHE_CORRUPT_OR_ZIPBOMB` + fallback rebuild sạch + `WARN_MISSING_TOPOREF` Re-attach; `Q3` `StepPartExporter::allowSurfaceShells` + `WARN_STEP_CONTAINS_SURFACE_SHELL` / `ERR_STEP_SHELL_BLOCKED_SOLID_ONLY`)

#### (b) Bảng File Map Chi Tiết (`0%` QtGui / `0%` QtWidgets / `0%` VTK)

| Hành động | Đường dẫn Đầy đủ | Dòng Hiện Tại | Dự Toán Mới / Sau Sửa | Trần | Nội dung Kỹ thuật & Tách Companion |
|---|---|---:|---:|---:|---|
| **Modify** | `libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/ISubDToBRepBridge.h` | 55 | ~88 | 220 | Bật mặc định `enableBfrG1Refinement = true`; thêm `struct FaceProvenanceEntry { int packedGroup; int skinLayer; int userRegionId; std::vector<int> baseFaceIds; }` & `FaceProvenanceMap` trong **`BRepConversionResult`** (`L30`). |
| **Modify** | `libs/TubeCAD.SurfaceBRep/src/OcctPatchPacking.h` | 41 | ~54 | 220 | Thêm `int groupTag = 0;` & `std::vector<int> baseFaceIds;` vào `PackedRegularBlock`. |
| **Modify** | `libs/TubeCAD.SurfaceBRep/src/OcctPatchPacking.cpp` | 412 | ~448 | 550 | Ràng buộc **`patch.boundaryGroupTag == block.groupTag`** (`ISubDEvaluator.h:66`) trong greedy expansion để `SubDFlatPad`/`SubDFlange` không bao giờ bị gộp chung với mặt cong. |
| **Create** | `libs/TubeCAD.SurfaceBRep/src/OcctFaceProvenanceTracker.h` | — | ~55 | 220 | Companion truy vết ánh xạ `TopoDS_Face` đầu vào → đầu ra xuyên `BRepBuilderAPI_Sewing::Modified` và `ShapeFix_Shape::Context()->Apply`. |
| **Create** | `libs/TubeCAD.SurfaceBRep/src/OcctFaceProvenanceTracker.cpp` | — | ~210 | 550 | Cài đặt `FaceProvenanceMap` ổn định theo `TopTools_IndexedMapOfShape` + kiểm `faceCount` khớp 100%. |
| **Modify** | `libs/TubeCAD.SurfaceBRep/src/OcctPatchBridge.cpp` | 432 | ~462 | 550 | Gọi `OcctFaceProvenanceTracker` sau `sewer.Perform()` & `fixer.Perform()` (tách helper giữ `<= 465`). |
| **Create** | `libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/OcctCadBoundaryMatcher.h` | — | ~95 | 220 | API `matchBoundaryG0G1` (`G0 <= 0.05 mm`, `G1 <= 1.0°`) và `deleteAndKnit` (`WARN_CAD_MATCH_GAP` + tọa độ khe hở). |
| **Create** | `libs/TubeCAD.SurfaceBRep/src/OcctCadBoundaryMatcher.cpp` | — | ~460 | 550 | Giải Eigen least-squares khớp biên Sub-D vào `TopoDS_Edge/Face` (trụ/mặt cong/phẳng) + kiểm `BRepBuilderAPI_Sewing` cho `Delete & Knit` không ép sinh Solid hỏng. |
| **Modify** | `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/BodyRegistry.h` | 61 | ~74 | 220 | Thêm `enum class BodyKind { Solid = 0, SurfaceShell = 1 };`, `BodyKind kind = BodyKind::Solid;`, `int panelUid = -1;` vào `SolidBodyRecord`. |
| **Modify** | `libs/TubeCAD.Model/src/Documents/BodyRegistry.cpp` | 163 | ~188 | 550 | Hỗ trợ `registerBody(..., BodyKind kind, int panelUid = -1)` giữ tương thích overload cũ 100%. |
| **Modify** | `libs/TubeCAD.Model/include/TubeCAD/Model/Core/TopoRef.h` | 173 | **179** | 220 | Thêm đúng `6` enum `TopoRole`: `SubDOuterSkin`, `SubDInnerSkin`, `SubDRim`, `SubDFlatPad`, `SubDFlange`, `SubDPanelSeamWall`. **KHÔNG đổi 5 trường sống `SemanticFaceKey`** (`L68–74`: `profileIndex ← regionId`, `sketchEntityId ← baseFaceId`, `instanceIndex ← panelUid`). |
| **Modify** | `libs/TubeCAD.Model/src/Core/TopoRef.cpp` | 405 | ~412 | 550 | Bổ sung `SubDOuterSkin / SubDInnerSkin / SubDRim / SubDFlange / SubDPanelSeamWall` vào `isCurvedRole` (`minDot = 0.70` tại `L258–262`), giữ `SubDFlatPad` phân loại phẳng. |
| **Modify** | `libs/TubeCAD.Model/include/TubeCAD/Model/Parametric/IFeatureDefinition.h` | 94 | ~102 | 220 | Thêm `registerSurfaceDefinition(...)`, `surfaceDefinitions()` và `m_surfaceDefinitions` (giống hệt `registerSheetMetalDefinition` → giữ cứng **`allDefinitions().size() == 17`**!). |
| **Modify** | `libs/TubeCAD.Model/src/Parametric/FeatureDefsInternal.h` | 50 | ~52 | 220 | Khai báo `registerBuiltinSurfaceFeatureDefs(FeatureRegistry& reg);`. |
| **Modify** | `libs/TubeCAD.Model/src/Parametric/FeatureRegistry.cpp` | 206 | ~236 | 550 | Đăng ký `registerBuiltinSurfaceFeatureDefs(*this)` qua `registerSurfaceDefinition`, cho `findByTypeId/findByModelTypeName` tra cứu thống nhất. |
| **Modify** | `libs/TubeCAD.Model/src/Parametric/FeatureDefsSketchBased.cpp` | 430 | ~452 | 550 | Bổ sung `upToBodyEmbedMm` & `enforceOuterSkinUntouched` vào `ExtrudeFeatureDef` (`paramSpecs/applyParamsImpl/extractParamsImpl`) cho `solid.extrude` & `.tcproj v3`. |
| **Create** | `libs/TubeCAD.Model/src/Parametric/FeatureDefsSurface.cpp` | — | ~310 | 550 | Khai báo canonical `IFeatureDefinition` cho `surface.subd`, `surface.overbuild_trim`, `surface.split_panels`. |
| **Create** | `libs/TubeCAD.Model/include/TubeCAD/Model/Features/SubDSurfaceFeature.h` | — | ~180 | 220 | `SubDSurfaceFeature` lưu `SubDCage`, `RoiSpec`, `QuadRecipe`, `SymmetrySpec`, `KeepOutRefs`, `WheelArchSpecs`, `ShrinkWrapSpec`, `ThickenSpec`, `cachedBrepZ`, `cachedFaceProvenance`, `cageSha256`, `isOpenShell()`. |
| **Create** | `libs/TubeCAD.Model/src/Features/SubDSurfaceFeature.cpp` | — | ~470 | 550 | `recompute()` kiểm tra ngắn mạch: nếu `hasValidCachedBrep()` & `currentCageSha256() == m_cachedCageSha256` thì phục hồi tức thì `m_shape` + **`m_shapeHistory` từ `cachedFaceProvenance`** (bảo toàn `TopoRef v2` xuyên `staged.rebuild()` `L346`!), ngược lại chạy `OcctPatchBridge` & điền `FeatureShapeHistory::setFaceKey`; hỗ trợ `commitAsyncResult(generationId, ...)`. |
| **Create** | `libs/TubeCAD.Model/include/TubeCAD/Model/Features/SurfaceTrimFeature.h` | — | ~110 | 220 | `SurfaceTrimFeature` bọc `OcctSurfaceTrimSplitOps::trimByProjectedSketch` (trích đường cong giải tích `Line/Arc/Circle/Ellipse` trực tiếp từ `Sketch`!). |
| **Create** | `libs/TubeCAD.Model/src/Features/SurfaceTrimFeature.cpp` | — | ~360 | 550 | Nối `Sketch` 2D + `targetBody` (`SurfaceShell` / `Solid`) vào `OcctSurfaceTrimSplitOps`, lan truyền `ERR_SPLIT_CURVE_INCOMPLETE` + tọa độ đầu mút 3D. |
| **Create** | `libs/TubeCAD.Model/include/TubeCAD/Model/Features/SplitPanelsFeature.h` | — | ~125 | 220 | `SplitPanelsFeature` bọc `OcctSurfaceTrimSplitOps::splitPanelsWithGap` + `matchPanelUids`, lưu danh sách động `PanelRecord{panelUid, name, shape, areaMm2}`. |
| **Create** | `libs/TubeCAD.Model/src/Features/SplitPanelsFeature.cpp` | — | ~390 | 550 | Giữ ổn định `panelUid` qua rebuild (`matchPanelUids`), gán `TopoRole::SubDPanelSeamWall` + `instanceIndex = panelUid` vào `FeatureShapeHistory`. |
| **Create** | `libs/TubeCAD.Model/src/Documents/PartDocumentSurfaceOps.h` | — | ~65 | 220 | Companion cho `PartDocument.cpp` (`522`) & `PartDocumentBodies.cpp` (`514`): đủ 5 hook (`detachRemovedSurfaceReferences` slots `17..18`, `reattachRestoredSurfaceReferences`, `hasInactiveSurfaceParent`, `isSketchUsedBySurfaceFeature/detachSurfaceSketch`, `registerSurfaceFeatureBodies` cho `BodyKind::SurfaceShell` & multi-panel `panelUid`) + cô lập `WARN_MISSING_TOPOREF` / `reattachFeatureReference`. |
| **Create** | `libs/TubeCAD.Model/src/Documents/PartDocumentSurfaceOps.cpp` | — | ~340 | 550 | Cài đặt hoàn chỉnh toàn bộ 5 hook vòng đời không làm phình `PartDocument.cpp` / `PartDocumentBodies.cpp`. |
| **Modify** | `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.h` | 178 | ~188 | 220 | Thêm API `reattachFeatureReference(...)` & truy vấn danh sách `WARN_MISSING_TOPOREF`. |
| **Modify** | `libs/TubeCAD.Model/src/Documents/PartDocument.cpp` | 522 | ~528 | 550 | Thêm `~6` dòng gọi `PartDocumentSurfaceOps`. |
| **Modify** | `libs/TubeCAD.Model/src/Documents/PartDocumentBodies.cpp` | 514 | ~528 | 550 | Thêm `~14` dòng ủy quyền đủ 5 hook Surface sang `PartDocumentSurfaceOps`. |
| **Modify** | `libs/TubeCAD.Model/include/TubeCAD/Model/Features/ExtrudeFeature.h` | 124 | ~134 | 220 | Thêm `upToBodyEmbedMm`, `enforceOuterSkinUntouched` và getter `lastDiagnosticCode()`. |
| **Create** | `libs/TubeCAD.Model/src/Features/ExtrudeFairingBossOps.h` | — | ~60 | 220 | Companion cho `ExtrudeFeature.cpp` (`507`): ưu tiên `m_mergeTargetFeature->shape()` sống (để Fairing phồng `+6 mm` tự kéo dài boss!), áp dụng `ExtrudeDraftAndThinOps::applyDraftAngle` trong nhánh `UpToBody` (`GB-SF-07` `draftAngleDeg = 1.5°`!), kiểm giới hạn `embed <= min(0.4, 0.4*t)`, dịch cutter `+unitDir * (+embed)`, và kiểm bất biến `OuterSkinUntouched`. |
| **Create** | `libs/TubeCAD.Model/src/Features/ExtrudeFairingBossOps.cpp` | — | ~320 | 550 | Snapshot tập mặt `TopoRole::SubDOuterSkin` (count + area + lưới điểm mẫu) trước `BRepAlgoAPI_Fuse`, kiểm sai lệch `<= 1e-6 mm` sau `Fuse`; vi phạm hoặc Fuse hỏng → **trả cứng `false` + `ERR_BOSS_BREACHED_OUTER_SKIN`** (`0` fallback sang khối rời, `0` mutation). |
| **Modify** | `libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp` | 507 | ~517 | 550 | Gọi `ExtrudeFairingBossOps` trong nhánh `UpToBody` (`+10` dòng, không chạm trần `550`). |
| **Modify** | `libs/TubeCAD.Model/include/TubeCAD/Model/Persistence/StepPartExporter.h` | 59 | ~74 | 220 | Thêm `bool allowSurfaceShells = false;` vào `StepExportOptions`, `int exportedShellCount`, `QString warningCode` (`WARN_STEP_CONTAINS_SURFACE_SHELL` / `ERR_STEP_SHELL_BLOCKED_SOLID_ONLY`). |
| **Modify** | `libs/TubeCAD.Model/src/Persistence/StepPartExporter.cpp` | 356 | ~405 | 550 | Triển khai `Q3`: cho phép `BodyKind::SurfaceShell` khi `allowSurfaceShells == true` (kiểm `TopAbs_SHELL` + `BRepCheck_Analyzer::IsValid()`), chặn cứng `ERR_STEP_SHELL_BLOCKED_SOLID_ONLY` khi `Solid-only` và chỉ có Shell. |
| **Modify** | `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2Codec.h` | 96 | ~104 | 220 | Thêm tham số tùy chọn `bool embedCachedBrepZ = true` vào `serializeFeature` & `QStringList* outWarnings = nullptr` vào `deserializeFeatures` (giữ tương thích gọi cũ). |
| **Modify** | `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2Codec.cpp` | 191 | ~203 | 550 | **BẮT BUỘC:** Thêm `6` `TopoRole` Sub-D vào `kTopoRoleNames[]` (`topoRoleToString/parseTopoRole`) và `3` feature Surface (`SubDSurfaceFeature`, `SurfaceTrimFeature`, `SplitPanelsFeature`) vào `isKnownFeatureType(...)` (`L176–189`)! |
| **Modify** | `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2DatumAndSolidExtCodec.cpp` | 415 | ~435 | 550 | Lưu/nạp `upToBodyEmbedMm` & `enforceOuterSkinUntouched` trong `serializeExtrudeExtFields` / `deserializeExtrudeExtFields`. |
| **Create** | `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SurfaceCodec.h` | — | ~65 | 220 | Companion cho `ProjectSerializerV2FeatureCodec.cpp` (`529`): serialize/deserialize `SubDSurfaceFeature`, `SurfaceTrimFeature`, `SplitPanelsFeature`, nén/giải nén zlib+Base64 `cachedBrepZ` + **`cachedFaceProvenance`** (`Q2`). |
| **Create** | `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SurfaceCodec.cpp` | — | ~475 | 550 | Cài đặt `cageSha256` (`QCryptographicHash::Sha256`), lưu kèm bảng chỉ số mặt `cachedFaceProvenance` (`TopTools_IndexedMapOfShape` → `SemanticFaceKey`) để bảo toàn 100% `TopoRef v2` sau reload `< 0.5 s`, và **zip-bomb guard cứng (`<= 64 MiB` & tỷ lệ `<= 100×` streaming inflate)** trả `ERR_CACHE_CORRUPT_OR_ZIPBOMB` vào `loadWarnings` + tự động fallback rebuild sạch từ `SubDCage` JSON. |
| **Modify** | `libs/TubeCAD.Model/include/TubeCAD/Model/Persistence/ProjectSerializerV2.h` | 106 | ~116 | 220 | Thêm `bool embedCachedBrepZ = true;` (`Q2` mặc định `ON`) & `QStringList loadWarnings` vào `ProjectMetadataV2`. |
| **Modify** | `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2.cpp` | 417 | ~432 | 550 | Truyền `meta.embedCachedBrepZ` khi serialize & gom `stagedMeta.loadWarnings` khi deserialize (`+15` dòng). |
| **Modify** | `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2FeatureCodec.cpp` | 529 | ~536 | 550 | Thêm `~7` dòng dispatch sang `ProjectSerializerV2SurfaceCodec` (đúng mẫu `B3ExtCodec`). |
| **Modify** | `libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CadWorkspaceDocument.h` | 114 | ~124 | 220 | Thêm `setEmbedCachedBrepZ(bool)` (`Q2` mặc định `true`), `embedCachedBrepZ()` và `lastLoadWarnings()`. |
| **Modify** | `libs/TubeCAD.Workspace/src/CadWorkspaceDocument.cpp` | 403 | ~430 | 550 | Truyền `m_embedCachedBrepZ` trong `serializeToJson`; lưu `m_lastLoadWarnings = stagedMeta.loadWarnings`; khi nạp `.tcproj v3` (`L279–309`), **bỏ qua** `stagedPart.markDirty(fid)` nếu `SubDSurfaceFeature` giữ nguyên `cageSha256` khớp `cachedBrepZ` để giữ tốc độ reload `< 0.5 s`. |
| **Create** | `libs/TubeCAD.Workspace/src/VerifierLoopSurfaceOracles.h` | — | ~45 | 220 | Companion cho `VerifierLoop.cpp` (`523`): khai báo 5 Oracle Surface (`KeepOut`, `OuterSkinUntouched`, `SubDSelfIntersect`, `DraftUndercut`, `SurfaceBRepValid`). |
| **Create** | `libs/TubeCAD.Workspace/src/VerifierLoopSurfaceOracles.cpp` | — | ~260 | 550 | Cài đặt chấm điểm `PASS/FAIL` cho AI Co-Pilot `VerifierLoop` trên `PartDocument` chứa `SubDSurfaceFeature` / `FairingBoss`. |
| **Modify** | `libs/TubeCAD.Workspace/src/VerifierLoop.cpp` | 523 | ~529 | 550 | Thêm `~6` dòng gọi `evaluateSurfaceOracles(...)`. |

#### (c) CMake & `guardrails_baseline.json` Delta
- **Modify `CMakeLists.txt` (`L638–658`):** Dời `add_subdirectory(libs/TubeCAD.SubDCore)` và `add_subdirectory(libs/TubeCAD.SurfaceBRep)` lên **TRƯỚC** `add_subdirectory(libs/TubeCAD.Model)`.
- **Modify `cmake/TubeCADWasm.cmake` (`L120–136`):** Dời `add_subdirectory(libs/TubeCAD.SubDCore)` và `add_subdirectory(libs/TubeCAD.SurfaceBRep)` lên **TRƯỚC** `add_subdirectory(libs/TubeCAD.Model)` (gỡ 2 dòng trùng bên trong nhánh `TUBECAD_WASM_SURFACE_POC`).
- **Modify `libs/TubeCAD.Model/CMakeLists.txt`:** Thêm `TubeCAD.SurfaceBRep` vào `target_link_libraries(TubeCAD.Model PUBLIC ...)` và thêm các file Surface mới vào `MODEL_SOURCES/HEADERS`.
- **Modify `libs/TubeCAD.SurfaceBRep/CMakeLists.txt` & `libs/TubeCAD.Workspace/CMakeLists.txt`:** Thêm các file companion mới.
- **Modify `tests/SurfaceTests.cmake`:** Đăng ký `SubDFlattenPinMatchTest`, `FairingBossOuterSkinTest`, `SurfacePersistenceAndStepTest`, `SurfaceSessionLifecycleTest`.
- **`guardrails_baseline.json`:** **0 thay đổi** (cả `Model`, `SurfaceBRep`, `Workspace` đều đã nằm sẵn trong `strictNoGuiOrVtkPrefixes`).

#### (d) Bộ Test TDD (RED → GREEN → REFACTOR) Phủ `GB-SF-*`
- `tests/Unit/test_sf_s3_flatten_pin_match.cpp` → **`SubDFlattenPinMatchTest`** — phủ **`GB-SF-05`** (`Flatten SubDFlatPad <= 0.01 mm` → `Thicken 2.5` → `OcctPatchBridge` giữ `FaceProvenanceMap` → `Hole Wizard M8` → sửa đỉnh vòng cong `±8 mm` → rebuild `0 WARN_MISSING_TOPOREF`, lỗ M8 sai số `<= 0.05 mm`; `OcctCadBoundaryMatcher` `G0 <= 0.05 mm`, `G1 <= 1.0°`, `WARN_CAD_MATCH_GAP` khi khe hở vượt tolerance).
- `tests/Unit/test_sf_s3_fairing_boss.cpp` → **`FairingBossOuterSkinTest`** — phủ **`GB-SF-07`** (`t=2.5`, `R=120`, `embed=+0.40 mm`, **`draftAngleDeg=1.5°`**, `activeBodies==1`, `0%` `SubDOuterSkin` chạm `<= 1e-6 mm`, phồng Fairing `+6 mm` rebuild boss bám kín + round-trip `.tcproj v3`) & **`GB-SF-NEG-02`** (`t=0.5, embed=0.4 > 0.2` & hốc lõm mỏng `0.3` → chặn cứng `ERR_BOSS_BREACHED_OUTER_SKIN`, `0` mutation; đối chứng `t=0.5, embed=0.15` PASS).
- `tests/Unit/test_sf_s3_persistence_step_lifecycle.cpp` → **`SurfacePersistenceAndStepTest`** & **`SurfaceSessionLifecycleTest`** — phủ **`GB-SF-11`** (`.tcproj v3` `cachedBrepZ=ON` + `cachedFaceProvenance` reload `< 0.5 s` khớp `cageSha256` và bảo toàn 100% `TopoRef v2` cho `Hole/Boss` sau reload, `OFF` JSON `< 200 KB`, tương thích ngược `.tcproj v2`, STEP `Solid` `relVolErr < 1e-6` `0` 6-pole, STEP `SurfaceShell` `Q3` `WARN_STEP_CONTAINS_SURFACE_SHELL` vs `Solid-only` `ERR_STEP_SHELL_BLOCKED_SOLID_ONLY`, `FeatureRegistry::allDefinitions().size() == 17`), **`GB-SF-NEG-06` (phần Zip-Bomb & Corrupted `cageSha256`)** (`> 64 MiB` / `> 100×` / sai 1 byte SHA → `ERR_CACHE_CORRUPT_OR_ZIPBOMB` vào `lastLoadWarnings()` + fallback rebuild sạch), **`GB-SF-09` & `GB-SF-NEG-05` (Model Feature wiring)** (`SurfaceTrimFeature` + `SplitPanelsFeature` + `panelUid` + `WARN_MISSING_TOPOREF` Re-attach), **`GB-SF-03/04` (Model Convert + `VerifierLoopSurfaceOracles`)**.

#### (e) Lệnh Kiểm Chứng Thoát Chặng `SF-S3`
```powershell
& "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release --target test_sf_s3_flatten_pin_match test_sf_s3_fairing_boss test_sf_s3_persistence_step_lifecycle test_surface_spike_p5_trim_split poc_pg1_surface_pipeline test_surface_poc_p1_opensubdiv_brep test_surface_poc_p2_thicken_shrinkwrap test_surface_poc_p3_remesh_cleaner test_project_roundtrip_v2 test_sm_s1_rules_math_base
ctest --test-dir out/vscode-build -C Release --output-on-failure -R "SubDFlattenPinMatchTest|FairingBossOuterSkinTest|SurfacePersistenceAndStepTest|SurfaceSessionLifecycleTest|SurfaceTrimSplitP5Test|SurfacePocPg1PipelineTest|SurfacePocP[123]Test|ProjectRoundTripV2Test|SheetMetalKernelTest|ArchitectureGuardrailsTest"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1
```

---

> ### >>> `[x]` `[PAUSE #2]` — Cổng Duyệt Layer 2 (`SurfaceBRep` + `Model Path A` + `.tcproj v3` + STEP `Q3`) *(REACHED & POST-AUDIT VERIFIED `2026-12-06` — DỪNG CHỜ USER NGHIỆM THU)*
> **Điều kiện dừng bắt buộc trước khi sang `SF-S4` (UI):**
> - `[x]` **100% CTest Layer 1–2 & Stage2/3 PASS** (**`26/26` PASS** tại `debug_output/surface-wave1-s3/ctest_all_26_postfix.log` + `ctest_stage3_postfix.log` + `ctest_sf_s3_postfix_verbose.log`, gồm 4 suite mở rộng `SF-S3`, `SurfaceTrimSplitP5Test`, `SurfacePocPg1PipelineTest`, `SurfacePocP1..P3`, `ProjectRoundTripV2Test`, `SheetMetalKernelTest`, `Stage2A/Stage2B/Stage3SandboxAndSensorsTest`, 11 suite `SF-S1..S2`, `ArchitectureGuardrailsTest`).
> - `[x]` **Bất biến cứng giữ nguyên:** `FeatureRegistry::allDefinitions().size() == 17` (`surfaceDefinitions=3`), `0%` QtGui/QtWidgets/VTK trong `SurfaceBRep`/`Model`/`Workspace` (`0%` QtCore trong `SurfaceBRep`), `0` lời gọi `CompBezierSurfacesToBSplineSurface` 3 tham số, `MainWindow.cpp == 380` (`0` sửa Layer 3–4).
> - `[x]` **`.tcproj v3` reload `< 0.5 s`** (`473.48 ms` song song 4 luồng / `228.22 ms` nền rảnh) với `cachedBrepZ` (`Q2`, `volRelErr=0`, 100% TopoRef v2), `Cache OFF JSON = 16,213 B < 200 KB` (đủ toàn bộ recipes qua `ProjectSerializerV2SurfaceRecipesCodec`), zip-bomb `70 MiB` + `<64 KiB 400×` + SHA-256 tamper + corrupt provenance PASS (`ERR_CACHE_CORRUPT_OR_ZIPBOMB`), `Export STEP` `Q3` PASS (`WARN_STEP_CONTAINS_SURFACE_SHELL` vs `ERR_STEP_SHELL_BLOCKED_SOLID_ONLY`), `check_guardrails.ps1 == 0` (`1,047` file C++, `32` ratchets bất biến).
> - `[x]` Báo cáo bằng chứng định lượng `GB-SF-05, 07, 09, 11, NEG-02, NEG-03, NEG-05, NEG-06 (Cache)` gửi User xác nhận trước khi mở khóa `SF-S4`.

---

### Chặng `SF-S4` — Layer 3–4 Desktop Shell v2.1, LIFO Event Isolation & Interactive Sub-D Modeling (`INS-SF-01` & `INS-SF-02`)

#### (a) Function IDs & Upgrades Phủ
- **`INS-SF-01 / F01`** (`Q1`: `CommandManagerBarV2` Tab #7 `Surface / Sub-D` `SurfaceSubD = 3`, giữ cứng `SheetMetal == 2`, đúng **17 nút** `1,026 px <= 1,366 px`, **17 SVG duy nhất** + `sf_subd_finish.svg`, `0` `"▾ ▾"`, `setSubDModeActive` cập nhật cả `m_subDMainBtn + m_subDArrowBtn`)
- **`INS-SF-01 / F02`** (`DualZoneSidebarPanel`: `kFolderCount 4 → 5` thêm `SurfaceBodies = 4` + cột #3 `kColEntityKeepOut = 3`, `kKeepOutRole = Qt::UserRole + 6`, `entityKeepOutToggled`; `ModernHeaderBar::setSubDContext` hiện pill `Editing SubD1 · N Quads`)
- **`INS-SF-01 / F03` (Session Core)** (Vào/thoát `SubDEditMode`, Local Cage Undo stack riêng, Double-Click `SubDSurfaceFeature` → Rollback `k-1` → Edit)
- **`INS-SF-01 / F04`, `F05`, `F06`** (Floating Cards `Create ▾` (`Plane/Box/Cyl/Loft/Offset Wrap +12 mm`), `Smart Scan ROI` 4 chế độ + `Keep Holes`, `Auto-Quad Wrap` worker tiến trình + Cancel)
- **`INS-SF-02 / F01..F08`** (`Edit Cage` + `SubDTriadGizmo` `N/W/S [W]` + ô `mm` tại con trỏ + `[A]` Additive ghost + `[Shift]` Relax + `[G]` Magnet; `Quad Draw`; `Loop / Knife`; `Bridge / Fill [B]` + `Del/Ctrl+Del` + RMB; `Return Flange`; `Crease Brush [C]` phổ màu + Auto-Fade; `Live Symmetry [M]`; Card 3 tab `Flatten / Pin / CAD Match`)
- **`INS-SF-03 / F04`** (`SelectionArbitrator` thêm 3 bit `SubDVertex/Edge/Face` → `kAllCategories = 0x1FFFFu`, `SubDCagePicker` 4 mask ngữ cảnh, `SurfaceSubDEventFilter` LIFO dòng cuối `SolidWorksInspireWiring.cpp:540+` chặn `4..7 / Enter / MouseMove / RMB Drag / QShortcut(Esc)` + `Esc` 4 nấc không thoát ngầm `SubDEditMode` + nhả pass-through `QLineEdit/QDoubleSpinBox/Popup/IME` + pass-through `MMB / 1..3 / 0 / R / Space / Ctrl+K / Ctrl+S / Ctrl+O / Ctrl+Shift+O`)
- **`INS-SF-04 / F07`** (Xác minh `0` dead stub Wave 2 trên Ribbon)

#### (b) Bảng File Map Chi Tiết (`MainWindow.cpp == 380` Bất Biến!)

| Hành động | Đường dẫn Đầy đủ | Dòng Hiện Tại | Dự Toán Mới / Sau Sửa | Trần | Nội dung Kỹ thuật & Tách Companion |
|---|---|---:|---:|---:|---|
| **Create** | `resources/icons/fusion/sf_*.svg` (`19` files) | — | ~15/file | — | `17` icon Ribbon duy nhất (`sf_subd_start`, `sf_create_prim`, `sf_smart_roi`, `sf_auto_quad`, `sf_edit_cage`, `sf_quad_draw`, `sf_loop_knife`, `sf_bridge_fill`, `sf_return_flange`, `sf_crease_brush`, `sf_live_symmetry`, `sf_flatten_pin`, `sf_keep_out`, `sf_shrink_wrap`, `sf_thicken`, `sf_trim_split`, `sf_fairing_boss`) + `sf_subd_finish.svg` + `sf_keepout_shield.svg`. **Ràng buộc `FusionSvgRenderer.cpp`:** chỉ dùng `rect/circle/ellipse/line/polyline/polygon/path` với lệnh `M/L/H/V/C/Q/Z` (**CẤM** `A/a`, `S/s`, `T/t`, `<g transform>`, `style=""`), và giữ nguyên `ThemeManager::availableFusionIconNames().size() == 19`! |
| **Modify** | `resources/tubecad_fusion.qrc` | 136 | ~155 | — | Đăng ký `19` file `icons/fusion/sf_*.svg`. |
| **Modify** | `resources/themes/fusion_photo_booth.qss` & `fusion_dark_sky.qss` | 1241 | ~1270 | — | Thêm style `exitSubDHero` teal (`#0D9488` / `#2DD4BF`) cho cả `splitMain` & `splitArrow`, Sub-D Header Pill, và `SurfaceInspectionStrip`. |
| **Modify** | `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/CommandManagerBarV2.h` | 130 | ~146 | 220 | `kDomainTabCount 6 → 7`, `SurfaceSubD = 3` (giữ `SheetMetal == 2`), `setSubDModeActive(bool)`, `m_subDMainBtn`, `m_subDArrowBtn`, `m_prevNonSurfaceTab`. |
| **Modify** | `libs/TubeCAD.UI/src/Shell/CommandManagerBarV2.cpp` | 471 | ~514 | 550 | Cài đặt Tab #7 + `updateExitSubDHeroVisual()` cập nhật đồng thời cả `m_subDMainBtn` & `m_subDArrowBtn`; kiểm `0` `"▾ ▾"`. |
| **Modify** | `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/DualZoneSidebarPanel.h` | 138 | ~158 | 220 | `kFolderCount 4 → 5` (`SurfaceBodies = 4`), `kKeepOutRole = Qt::UserRole + 6`, `setEntityKeepOut(id, bool)`, `QSet<QString> m_keepOutEntityIds` (bảo toàn khiên Keep-Out xuyên qua `clearEntityFolder/upsertEntity`), signal `entityKeepOutToggled(id, bool)`. |
| **Modify** | `libs/TubeCAD.UI/src/Shell/DualZoneSidebarPanel.cpp` | 447 | ~486 | 550 | Thêm Folder #5 `Surface Bodies` + cột thứ 4 (`kColEntityKeepOut = 3`) trên `m_entitiesTree` + tự động khôi phục cờ Keep-Out từ `m_keepOutEntityIds` khi `upsertEntity`. |
| **Modify** | `libs/TubeCAD.UI/src/Shell/DualZoneSidebarActions.cpp` | 177 | ~235 | 550 | Bổ sung bộ lọc **`:surf`** & **`:keepout`** vào `matchesQuery(...)` (`INS-SF-01/F02`) + xử lý hover/click/icon Keep-Out Shield cột #3 vào companion sẵn có (`177/550`!). |
| **Modify** | `src/app/ModernShellHelpers.cpp` | 197 | ~222 | 550 | Thêm icon `SubDSurface/SurfaceTrim/SplitPanels` vào `featureIconForType(...)` và đồng bộ Folder #5 `EntityFolder::SurfaceBodies` từ `BodyKind::SurfaceShell` (lọc tách khỏi `SolidBodies`). |
| **Modify** | `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/ModernHeaderBar.h` | 66 | ~78 | 220 | Thêm `setSubDContext(bool active, const QString& name, int quadCount)` & `setSubDProgress(bool active, const QString& stageText, int pct)`. |
| **Modify** | `libs/TubeCAD.UI/src/Shell/ModernHeaderBar.cpp` | 187 | ~245 | 550 | Hiển thị Teal Pill `Editing SubD1 · N Quads` + progress pill + nút Cancel cho `SF-S5`. |
| **Modify** | `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionArbitrator.h` | 104 | ~112 | 220 | Thêm `SubDVertex = 1u << 14` (T2), `SubDEdge = 1u << 15` (T3), `SubDFace = 1u << 16` (T4), nâng `kAllCategories = 0x1FFFFu`. |
| **Modify** | `libs/TubeCAD.Viewer/src/Selection/SelectionArbitrator.cpp` | 175 | ~192 | 550 | Ánh xạ `priorityTier` cho 3 category Sub-D mới. |
| **Create** | `src/viewer/SubDCagePicker.{h,cpp}` | — | ~95 / ~360 | 220 / 550 | Raycast 4 ngữ cảnh (`SubDEditIdle`, `QuadDraw/ROI`, `Flatten/Pin/Match`, `KeepOut`), auto-weld `10 px`, Loop/Ring double-click, Soft Selection radius `Alt+Wheel`. |
| **Create** | `src/viewer/SubDTriadGizmo.{h,cpp}` | — | ~115 / ~430 | 220 / 550 | Gizmo 3 trục `Normal / World / Slide [W]` (theo mẫu `MoveBodyTriadGizmo`), ô nhập số `mm` nổi cạnh con trỏ, bóng mờ `[A]` Additive. |
| **Create** | `src/viewer/SubDCageOverlay.{h,cpp}` | — | ~130 / ~450 | 220 / 550 | Render Box Cage + Smooth Limit (`SubDFastTessellator` cập nhật `vtkPoints/vtkFloatArray` tại chỗ `< 4 ms`), phổ màu `Crease Brush`, mặt `SubDFlatPad` lam, đỉnh tím `Pin` / `Free-Pull`, mặt lỗi 1-ring đỏ, PushBack scan, đường trục đối xứng. |
| **Create** | `src/app/SurfaceRibbonSpecs.{h,cpp}` | — | ~24 / ~170 | 220 / 550 | Định nghĩa chính xác **17 nút** Tab #7 (`Q1`, `0` `"▾ ▾"` trên `SplitHero`) + `6` mục Wave 2 Roadmap cho `[S]` (theo mẫu `SheetMetalRibbonSpecs.{h,cpp}`). |
| **Modify** | `src/app/ModernRibbonSpecs.cpp` | 274 | ~277 | 550 | Thêm `#include "SurfaceRibbonSpecs.h"` + `appendSurfaceRibbonSpecs(specs);` (`+3` dòng). |
| **Create** | `libs/TubeCAD.App/tools/surface/SurfaceToolSession.{h,cpp}` | — | ~120 / ~290 | 220 / 550 | Phiên chỉnh Sub-D (Local Cage Undo stack, active cage, symmetry/ROI/pin state, `0` QtWidgets/VTK). |
| **Create** | `libs/TubeCAD.App/tools/surface/SurfaceStartAndRoiTools.{h,cpp}` | — | ~115 / ~420 | 220 / 550 | `PropertySchema` thuần (`0` dead stubs) cho `Create ▾`, `Smart Scan ROI`, `Auto-Quad Wrap`. |
| **Create** | `libs/TubeCAD.App/tools/surface/SurfaceModelAndShapeTools.{h,cpp}` | — | ~130 / ~460 | 220 / 550 | `PropertySchema` thuần (`0` dead stubs) cho `Edit Cage`, `Quad Draw`, `Loop/Knife`, `Bridge/Fill`, `Return Flange`, `Crease Brush`, `Live Symmetry`, `Flatten/Pin/Match`. |
| **Create** | `src/app/SurfaceSubDEventFilter.{h,cpp}` | — | ~105 / ~390 | 220 / 550 | Bộ lọc sự kiện LIFO ngoài cùng trên `qApp` + `VTKViewerWidget`: chặn `ShortcutOverride` & `KeyPress` (`4..7`, `Enter`, `Esc` 4 nấc, `Tab` tôn trọng Ghost, `A/W/G/C/B/M/K/H/Z/T`), chặn `MouseMove` hover Datum nền & `RMB Drag` (chặn 8-Way Gesture mà không cần sửa `Instant3DAndGestureEvents.cpp`!), nhả pass-through tuyệt đối cho `QLineEdit/QDoubleSpinBox/Popup/Modal/IME` và kiểm tra trực tiếp `findChild<CommandFinderPopup/SpacebarOrientationOverlay/ConfirmationCornerWidget>()` đang hiện + pass-through `MMB/1..3/0/R/Space/Ctrl+K/S/O/Shift+O`. |
| **Create** | `src/app/SurfaceSubDController.{h,cpp}` | — | ~165 / ~470 | 220 / 550 | State Machine `SurfaceSubDStateMachine` (điều phối `INS-SF-01/02`, Local Undo vs 1 Atomic Doc Undo, gọi trực tiếp `SelectOtherAndGestureController::isInstant3DEnabled()/setInstant3DEnabled(bool)` sẵn có để tắt/khôi phục `Instant3D` sạch). |
| **Create** | `src/app/SurfaceSubDModelingCards.{h,cpp}` | — | ~110 / ~390 | 220 / 550 | Card 3 tab `Flatten / Pin / CAD Match` + Smart ROI 4-mode card + RMB context menu (không chạm `FloatingCommandCard.cpp` `543/550`!). |
| **Create** | `src/app/SurfaceFeatureEditBridge.{h,cpp}` | — | ~65 / ~240 | 220 / 550 | Companion cho `ParametricHistoryController.cpp` (`534`): Double-Click `SubDSurfaceFeature` → Rollback `k-1` → `SubDEditMode` + RMB `Re-attach Reference`. |
| **Modify** | `src/app/ParametricHistoryController.cpp` | 534 | ~539 | 550 | Thêm `~5` dòng callback hook sang `SurfaceFeatureEditBridge`. |
| **Create** | `src/app/SketchConvertEdgeClickFilter.{h,cpp}` | — | ~45 / ~68 | 220 / 550 | Tách `ConvertEdgeClickFilter` (`L479–523`) khỏi `SolidWorksInspireWiring.cpp` để giải phóng `45` dòng an toàn! |
| **Create** | `src/app/SurfaceSubDUiWiring.{h,cpp}` | — | ~45 / ~330 | 220 / 550 | Hàm `installSurfaceSubDUi(r, historyCtrl, selGestureCtrl, evalCtrl)` tìm `CommandManagerBarV2 / ModernHeaderBar / DualZoneSidebarPanel / EngineeringStatusBarV2` qua `r.mainWindow->findChild<...>()`, nối `r.fusionShell->themeDisplayUpdated` (`0` dòng vào `ModernShellWiring.cpp` `539/550`), đăng ký 17 lệnh Ribbon, và cài `SurfaceSubDEventFilter` LIFO cuối cùng. |
| **Modify** | `src/app/SolidWorksInspireWiring.cpp` | 547 | ~506 | 550 | Dời `ConvertEdgeClickFilter` ra companion (`-45` dòng) và gọi `installSurfaceSubDUi(r, historyCtrl, selGestureCtrl, evalCtrl)` tại **dòng cuối tuyệt đối** (`L540+`, sau `wireStageB2SolidAndDatum`). |

#### (c) CMake & `guardrails_baseline.json` Delta
- **Modify `libs/TubeCAD.App/CMakeLists.txt`:** Thêm target `TubeCAD.SurfaceTools` (`libs/TubeCAD.App/tools/surface/`, đúng mẫu `TubeCAD.SheetMetalTools`, link `TubeCAD.AppCore`, `TubeCAD.SurfaceBRep`, `TubeCAD.SubDCore`, `TubeCAD.Scan`, `TubeCAD.Model`).
- **Modify `CMakeLists.txt`:** Thêm `src/viewer/SubD*.{h,cpp}` & `src/app/Surface*.{h,cpp}` + `SketchConvertEdgeClickFilter.{h,cpp}` vào `TubeCAD`, link `TubeCAD.SurfaceTools` (khi `TUBECAD_USE_NEW_MODEL`).
- **Modify `tests/SurfaceTests.cmake`:** Đăng ký `SurfaceUiShellTest`, `SubDEditInteractionTest`, `SurfaceEventIsolationTest`.
- **`guardrails_baseline.json`:** **0 thay đổi** (`libs/TubeCAD.App/tools/` đã nằm sẵn trong `stubCheckPrefixes`).

#### (d) Bộ Test TDD (RED → GREEN → REFACTOR) Phủ `GB-SF-*`
- `tests/Unit/test_sf_s4_ui_shell_and_ribbon.cpp` → **`SurfaceUiShellTest`** — phủ **`GB-SF-UI-01`** (`17` nút, `17/17` SVG duy nhất nạp qua `FusionSvgRenderer`, `0` `"▾ ▾"` trên `SplitHero`, tổng rộng `<= 1,050 px`, `SheetMetal == 2`, `SurfaceSubD == 3`, `setSubDModeActive` cập nhật cả `mainBtn + arrowBtn`, Sidebar `5` folder + cột #3 Keep-Out Shield, Header `Editing SubD1`, `0` dead stub Wave 2 trên Ribbon).
- `tests/Unit/test_sf_s4_edit_interaction.cpp` → **`SubDEditInteractionTest`** — phủ **`GB-SF-02`** (kéo `SubDTriadGizmo` + `[Tab]` Box/Smooth `< 16 ms`) & **`GB-SF-NEG-03` (UI)** (kéo đỉnh tạo 1-ring fold tô đỏ tức thì, chặn Finish, giữ nguyên phiên `SubDEditMode` + Local Undo).
- `tests/Unit/test_sf_s4_event_isolation.cpp` → **`SurfaceEventIsolationTest`** — phủ **`GB-SF-NEG-04`** (bơm chuỗi `4, 5, 6, 7`, `Enter`, `[S]` + `Esc`, `Esc × 5` giữ `isInSubDEditMode() == true`, `MouseMove` `0` hover nền, `RMB Drag 24 px` `0` 8-Way Gesture, Ghost + `Tab`, `QLineEdit/QDoubleSpinBox` nhận `"45.5"` & IME `"Ốp hông"`, pass-through `1/2/3/0/R/Space/Ctrl+K/Ctrl+S/Ctrl+O/Ctrl+Shift+O`, và khôi phục `Instant3D` sau `Cancel`).

#### (e) Lệnh Kiểm Chứng Thoát Chặng `SF-S4` + Golden UI Gate (`INS-SF-01` & `INS-SF-02`)
```powershell
& "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release --target TubeCAD test_sf_s4_ui_shell_and_ribbon test_sf_s4_edit_interaction test_sf_s4_event_isolation test_sm_s5_ui_tools_and_ribbon test_desktop_ui_v2_shell test_command_registry_and_fsm
ctest --test-dir out/vscode-build -C Release --output-on-failure -R "SurfaceUiShellTest|SubDEditInteractionTest|SurfaceEventIsolationTest|SheetMetalUiToolsTest|DesktopUiV2ShellTest|CommandRegistryAndFsmTest|ArchitectureGuardrailsTest"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1
```
- **Live Golden Screen Gate (`INS-SF-01` & `INS-SF-02`):** Chạy `out/vscode-build/bin/Release/TubeCAD.exe` ở `1366×768` trên cả **`Photo Booth`** & **`Dark Sky`**, chụp `desktop_screenshot` vào `debug_output/surface-s4/live/` đối chiếu 1:1 với `inspire-surface/approved/INS-SF-01/B01/ui/*.png` & `INS-SF-02/B01/ui/*.png`, thoát sạch `0` process + `ControlStatus(release=true)`.

---

> ### >>> `[x]` `[PAUSE #3]` — Cổng Duyệt Desktop Shell & Interactive Edit (`INS-SF-01` & `INS-SF-02`) *(REACHED & VERIFIED `2026-12-06`, `DEC-SC-041` — DỪNG CHỜ USER NGHIỆM THU)*
> **Điều kiện dừng bắt buộc trước khi sang `SF-S5`:**
> - `[x]` **`SurfaceUiShellTest`, `SubDEditInteractionTest`, `SurfaceEventIsolationTest` & `SheetMetalUiToolsTest` PASS 100%** (`7/7` SF-S4 + hồi quy PASS tại `debug_output/surface-s4/ctest_sf_s4_final.log`; `GB-SF-UI-01`, `GB-SF-02` `2.06 ms` / `0.07 ms`, `GB-SF-NEG-03 UI`, `GB-SF-NEG-04`).
> - `[x]` **Ảnh chụp sống `INS-SF-01` & `INS-SF-02`** (`Photo Booth` & `Dark Sky` `1366×768`) tại `debug_output/surface-s4/live/` khớp `B01`, rộng thực tế **`997 px <= 1,050 px`**, `0` lỗi cắt chữ/chồng lấn/`"▾ ▾"`, `0` tiến trình sót (`ControlStatus(release=true)`).
> - `[x]` **`MainWindow.cpp == 380`**, `FloatingCommandCard.cpp == 543`, `ModernShellWiring.cpp == 539`, `check_guardrails.ps1 == 0` vi phạm (`1,075` files, `32` ratchets bất biến).
> - `[x]` User duyệt ảnh sống `INS-SF-01/02` trước khi triển khai `SF-S5` *(nghiệm thu tại `DEC-SC-042`)*.

---

### `[x]` Chặng `SF-S5` — Layer 3–4 Inspection Strip, Keep-Out/ShrinkWrap/Thicken UI, Async B-Rep & Trim/Split Workers, Fairing Boss UI, Export STEP `Q3`, `.tcproj v3` & Command Finder `[S]` (`INS-SF-03` & `INS-SF-04`) *(VERIFIED `2026-12-06` — `9/9` Gate + `4/4` SF-S3 + Live Dual-Theme PASS)*

#### (a) Function IDs & Upgrades Phủ
- **`INS-SF-01 / F02` & `F03`** (Đồng bộ 2 chiều Sidebar Keep-Out Shield ↔ Viewport `[K]`; popover `Convert Settings` / `Keep Open Shell` / `Cancel`)
- **`INS-SF-03 / F01`** (Card `Keep-Out Guard` + **`4 Wheel Arch Envelopes` (`Q4`)** wireframe xanh lơ + Glow `[K]` + `Auto Push-Out` + `MinClr` HUD)
- **`INS-SF-03 / F02`** (Card `Shrink Wrap` `L0/L1`, thanh trượt `Smooth ↔ Fit`, hiển thị viền `Pin/Free-Pull`, worker tiến trình + Cancel, `Clear to L0`)
- **`INS-SF-03 / F03`** (`SurfaceInspectionStrip` 5 nút Đáy-Giữa `~325×30 px`: `Box/Smooth [Tab]`, `Heatmap [H]` + LUT 5 dải & HUD `RMS/P95/Max`, `Zebra [Z]`, `Topo/Thicken [T]`, `Draft Angle` Đỏ/Vàng/Xanh + **Mutual Exclusion cứng** 2 chiều với `SheetMetalFoldSimBar`)
- **`INS-SF-04 / F01`** (Card `Diagnostic Thicken`: đánh dấu đỏ đỉnh `clampedVertexIndices` + nút `[Locate Worst]` zoom-to, chọn `Soft Bevel 2.5` mặc định cho vỏ scan dày / `Rounded` / `Flat`, `Mold Clearance Offset`)
- **`INS-SF-04 / F02`** (`SubDAsyncConvertWorker`: Copy-on-Write Cage + `generationId` đơn điệu + Header 4-stage progress & Cancel + `DiagnosticFallback` highlight face lỗi + đồng bộ đợi gọn trước `Ctrl+S` / Export)
- **`INS-SF-04 / F03` & `F04`** (Cards `Overbuild & Trim` & `Split Panels + Gap 3–5 mm` + **Tier-4 Background Worker** cho mọi `Solid > 50` faces hoặc `Shell > 200` faces, preview Sketch 2D/mesh `< 50 ms`, bảng **`panelUid` động** đọc từ `SplitPanelsResult::panels` hỗ trợ `3` hoặc `4+` tấm như `PG1 ROI B` + đổi tên inline IME + chấm cam tọa độ đầu mút cụt)
- **`INS-SF-04 / F05`** (Card 1-click Hero #17 **`Up-to-Fairing Boss`**: tự đọc `t_local`, `embed +0.4 mm`, badge **`✓ OuterSkin Safe`**, báo đỏ `ERR_BOSS_BREACHED_OUTER_SKIN`)
- **`INS-SF-04 / F06`** (Hộp thoại thống nhất `export.part_step` tích hợp **`Q3`** banner `WARN_STEP_CONTAINS_SURFACE_SHELL` + checkbox `Solid-only`; `ProjectPersistenceController` móc `.tcproj v3` Save Options checkbox `embedCachedBrepZ` `Q2` + sync wait `AsyncBRepConvert` + cảnh báo `ERR_CACHE_CORRUPT_OR_ZIPBOMB`)
- **`INS-SF-04 / F07`** (Command Finder `[S]` đăng ký đủ `17` lệnh Wave 1 + `6` lệnh Wave 2 `(Wave 2 Roadmap)` kèm gợi ý công cụ thay thế Wave 1)

#### (b) Bảng File Map Chi Tiết (`MainWindow.cpp == 380` Bất Biến!)

| Hành động | Đường dẫn Đầy đủ | Dòng Hiện Tại | Dự Toán Mới / Sau Sửa | Trần | Nội dung Kỹ thuật & Tách Companion |
|---|---|---:|---:|---:|---|
| **Create** | `libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SurfaceInspectionStrip.h` | — | ~110 | 220 | Thanh pill Đáy-Giữa `~325×30 px` (`Box/Smooth`, `Heatmap`, `Zebra`, `Topo`, `Draft`) + pill số liệu thích ứng + `repositionInViewport(QSize)` (`0 px²` chồng lấn). |
| **Create** | `libs/TubeCAD.UI/src/Widgets/SurfaceInspectionStrip.cpp` | — | ~360 | 550 | Radio group cho 3 chế độ màu (`Heatmap/Zebra/Draft`), toggle độc lập `Tab` & `T`, LUT 5 dải + HUD `RMS/P95/Max` (Light & Dark frosted pill). |
| **Create** | `libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SurfacePanelSplitCard.h` | — | ~95 | 220 | Card `Split Panels + Gap` chứa **bảng `panelUid` đọc động** theo `SplitPanelsResult::panels` (inline rename IME, màu từng tấm, click chọn 3D) & Card `Diagnostic Thicken` (`[Locate Worst]`). |
| **Create** | `libs/TubeCAD.UI/src/Widgets/SurfacePanelSplitCard.cpp` | — | ~380 | 550 | Tách hoàn toàn khỏi `FloatingCommandCard.cpp` (`543/550`). |
| **Modify** | `src/app/SheetMetalTriViewController.h` | 106 | ~109 | 220 | Thêm signal `void foldSimVisibilityChanged(bool visible);`. |
| **Modify** | `src/app/SheetMetalTriViewController.cpp` | 541 | **543** | 550 | Thêm `2` dòng `emit foldSimVisibilityChanged(enabled)` trong `toggleFoldSim` cho Mutual Exclusion cứng với `SurfaceInspectionStrip`. |
| **Create** | `src/viewer/SurfaceAnalysisOverlay.{h,cpp}` | — | ~120 / ~450 | 220 / 550 | VTK overlay cho `Heatmap [H]` (LUT 5 dải), `Zebra [Z]` (reflection stripes hiệu năng `< 4 ms`), `Draft Angle` (Đỏ/Vàng/Xanh), `Keep-Out Glow [K]` + wireframe `4 Wheel Arch Envelopes`, điểm đỏ `clampedVertexIndices`, chấm cam `ERR_SPLIT_CURVE_INCOMPLETE`, màu từng tấm `Split Panels`. |
| **Create** | `libs/TubeCAD.App/tools/surface/SurfaceFitAndBRepTools.{h,cpp}` | — | ~135 / ~470 | 220 / 550 | `PropertySchema` thuần (`0` dead stubs) cho `Keep-Out/WheelArch`, `Shrink Wrap`, `Diagnostic Thicken`, `Overbuild & Trim`, `Split Panels + Gap`, `Fairing Boss`. |
| **Create** | `src/app/SubDAsyncConvertWorker.{h,cpp}` | — | ~110 / ~340 | 220 / 550 | Worker nền `AsyncBRepConvert` (Copy-on-Write `SubDCage` + `std::atomic<uint64_t> generationId`, 4-stage progress, Cancel tức thì `INFO_CONVERT_CANCELLED`, `waitForIdleBeforeSave()`), và **`SurfaceTrimSplitWorker`** Tầng 4 cho mọi `Solid > 50` faces / `Shell > 200` faces (`P5`). |
| **Create** | `src/app/SurfaceWorkflowController.{h,cpp}` | — | ~155 / ~470 | 220 / 550 | Điều phối `INS-SF-03/04`: `Keep-Out/WheelArch`, `Shrink Wrap`, `Diagnostic Thicken`, `AsyncBRepConvert` (`DiagnosticFallback`), `Overbuild & Trim`, `Split Panels`, `Up-to-Fairing Boss` (`✓ OuterSkin Safe`), Mutual Exclusion `SurfaceInspectionStrip ↔ SheetMetalFoldSimBar`. |
| **Create** | `src/app/SurfaceExportAndSaveDialogs.{h,cpp}` | — | ~65 / ~240 | 220 / 550 | Companion hộp thoại `Export Part STEP` (`Q3`: banner `WARN_STEP_CONTAINS_SURFACE_SHELL` + checkbox `Solid-only`) & Save Options checkbox `Embed cachedBrepZ (fast reload < 0.5 s)` (`Q2`). |
| **Modify** | `src/app/ProjectPersistenceController.h` | 119 | ~133 | 220 | Thêm `setSurfaceBeforeSaveHook(std::function<bool()>)` (đợi gọn `AsyncBRepConvert`) & `setEmbedCachedBrepZDefault(bool)` (`Q2`). |
| **Modify** | `src/app/ProjectPersistenceController.cpp` | 506 | ~510 | 550 | Chỉ thêm `~4` dòng trong `openV2Project()` hiển thị `stagedWs.lastLoadWarnings()` (ví dụ cảnh báo fallback `ERR_CACHE_CORRUPT_OR_ZIPBOMB`). |
| **Modify** | `src/app/ProjectPersistenceExchange.cpp` | 329 | ~392 | 550 | Nâng cấp **`saveV2Project()`** (`L279–329`: gọi `m_surfaceBeforeSaveHook()` + `ws.setEmbedCachedBrepZ(...)` `Q2`) và **`exportPartStep()`** (`L170–211`: gọi `SurfaceExportAndSaveDialogs` hỗ trợ `Q3` `Solid + SurfaceShell` / `Solid-only`). |
| **Modify** | `src/app/ModernShellHelpers.cpp` | ~222 *(sau `SF-S4`)* | ~234 | 550 | Gọi `appendSurfaceWave2FinderItems(items)` đăng ký đủ `17` lệnh Wave 1 + `6` lệnh Wave 2 `(Wave 2 Roadmap)` vào Command Finder `[S]`. |
| **Modify** | `src/app/SurfaceSubDUiWiring.cpp` | ~330 | ~425 | 550 | Nối `SurfaceWorkflowController`, `SurfaceInspectionStrip`, `SurfaceAnalysisOverlay`, Mutual Exclusion `SheetMetalTriViewController` (tìm qua `r.mainWindow->findChild<SheetMetalTriViewController*>()`), `ProjectPersistenceController` hooks, và `6` notice Wave 2 `[S]`. |

#### (c) CMake & `guardrails_baseline.json` Delta
- **Modify `libs/TubeCAD.UI/CMakeLists.txt`:** Thêm `SurfaceInspectionStrip.{h,cpp}` và `SurfacePanelSplitCard.{h,cpp}`.
- **Modify `libs/TubeCAD.App/CMakeLists.txt`:** Thêm `SurfaceFitAndBRepTools.{h,cpp}` vào `TubeCAD.SurfaceTools`.
- **Modify `CMakeLists.txt`:** Thêm `SurfaceAnalysisOverlay.{h,cpp}`, `SubDAsyncConvertWorker.{h,cpp}`, `SurfaceWorkflowController.{h,cpp}`, `SurfaceExportAndSaveDialogs.{h,cpp}`.
- **Modify `tests/SurfaceTests.cmake`:** Đăng ký `SurfaceInspectionStripTest` & `SurfaceAsyncConvertTest`.
- **`guardrails_baseline.json`:** **0 thay đổi**.

#### (d) Bộ Test TDD (RED → GREEN → REFACTOR) Phủ `GB-SF-*`
- `tests/Unit/test_sf_s5_inspection_strip_and_ui.cpp` → **`SurfaceInspectionStripTest`** — phủ **`GB-SF-UI-02`** (`0 px²` overlap `SurfaceInspectionStrip` vs `HeadsUpPill`/`ViewCube`/`FloatingCommandCard`/`StatusBar`, Mutual Exclusion 10 vòng liên tiếp với `SheetMetalFoldSimBar`, resize `1366×768 → 1920×1080 → 1366×768`), **`GB-SF-UI-01` (`[S]` Finder)** (`17` Wave 1 + `6` Wave 2), **`GB-SF-10` (Draft UI)**, **`GB-SF-NEG-01` (Red Clamped UI + `[Locate Worst]`)**, và đọc bảng động `panelUid` (`3` & `4` tấm).
- `tests/Unit/test_sf_s5_async_convert_race.cpp` → **`SurfaceAsyncConvertTest`** — phủ **`GB-SF-NEG-06` (Async Race)** (`1,200` quads, 20 vòng stress `Cancel`/sửa đỉnh/`Undo` sau `50 ms` → `INFO_CONVERT_CANCELLED`, `0` data race/deadlock/crash, kết quả cuối khớp `generationId` mới nhất, `waitForIdleBeforeSave()` gọn) & **`GB-SF-NEG-03` (`DiagnosticFallback`)** (`ERR_BREP_CONVERT_INVALID` highlight đúng face lỗi và quay lại `SubDEditIdle`).

#### (e) Lệnh Kiểm Chứng Thoát Chặng `SF-S5` + Live Dual-Theme Gate (`INS-SF-03` & `INS-SF-04`)
```powershell
& "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release --target TubeCAD test_sf_s5_inspection_strip_and_ui test_sf_s5_async_convert_race test_sm_s6_triview_and_dfm_ui
ctest --test-dir out/vscode-build -C Release --output-on-failure -R "SurfaceInspectionStripTest|SurfaceAsyncConvertTest|SurfaceUiShellTest|SubDEditInteractionTest|SurfaceEventIsolationTest|SheetMetalTriViewUiTest|ArchitectureGuardrailsTest"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1
```
- **Live Dual-Theme Gate (`INS-SF-03` & `INS-SF-04`):** Chạy `TubeCAD.exe` ở `1366×768` (`Photo Booth` & `Dark Sky`), chụp đối chứng `INS-SF-03` (`Keep-Out + Wheel Arch + Push-Out`, `Shrink Wrap + Heatmap/Zebra/Draft Strip`) và `INS-SF-04` (`Diagnostic Thicken + Fairing Boss`, `Overbuild Trim + Split Panels bảng panelUid động + Export STEP Q3`) vào `debug_output/surface-s5/live/`, đo FPS kéo Gizmo kèm `Zebra/Draft/Keep-Out`, thoát sạch `0` process + `ControlStatus(release=true)`.

---

> ### >>> `[x]` `[PAUSE #4]` — Cổng Duyệt Full Desktop Surface Feature (`INS-SF-01..04`) *(REACHED & VERIFIED `2026-12-06`, `DEC-SC-042` — DỪNG CHỜ USER NGHIỆM THU TRƯỚC KHI MỞ KHÓA `SF-S6`)*
> **Điều kiện dừng bắt buộc trước khi sang `SF-S6` (WASM & Co-Pilot):**
> - `[x]` **Toàn bộ `INS-SF-01..04` live dual-theme (`Photo Booth` & `Dark Sky` `1366×768`) PASS** (6 PNG `debug_output/surface-s4/live/` + 9 PNG `debug_output/surface-s5/live/`), `0 px²` overlap `SurfaceInspectionStrip`, Mutual Exclusion với `SheetMetalFoldSimBar` xác minh sống + `10/10` vòng CTest (`0` process sót, `ControlStatus(release=true)`).
> - `[x]` **100% CTest Desktop (`9/9` cổng SF-S5 + hồi quy PASS sau chỉnh sửa cuối & `20/20` Wave 1 `SF-S1..S5` PASS)**, `SurfaceAsyncConvertTest` `0` race condition (`20/20` cancel, `staleCommits=0`), `MainWindow.cpp == 380`, `FloatingCommandCard.cpp == 543`, `ModernShellWiring.cpp == 539`, `FeatureRegistry == 17`, `availableFusionIconNames == 19`, `check_guardrails.ps1 == 0` (`1,095` files, `32` ratchets bất biến).
> - `[x]` User xác nhận toàn bộ luồng Desktop `UC1 / UC2 / UC3` trước khi mở khóa `SF-S6` *(APPROVED `2026-12-06`, `DEC-SC-043`)*.

---

### `[x]` Chặng `SF-S6` — Dual-Edition WASM (`tubecad_kernel.wasm`), Lockstep `TubeScript Surface DSL` (`Python ↔ TS`), Web Lite Vitest & Live Co-Pilot `Ctrl+K` *(DONE & VERIFIED `2026-12-06`, `DEC-SC-043` — `.wasm.br = 6,772,085 B` / `+220.31 KiB`, `|ΔV|/V = 0.000125%` (`55==55`, `3,974.2 ms`) & `auto_quad_wrap(300q)` `0.00014%` (`170==170`, `2,183.0 ms`), `8/8` AI Eval v4, `6/6` SF-S6 + `12/12` Core CTest, `12/12` Vitest, `1/1` Playwright)*

#### (a) Function IDs & Upgrades Phủ
- **`INS-SF-01 / F03, F04, F06`**, **`INS-SF-03 / F01, F02`**, **`INS-SF-04 / F01..F05`** (hợp nhất vào nhân `tubecad_kernel.wasm` & giao thức RPC/Co-Pilot 2 chiều; Web Lite cảnh báo cap `<= 500` quads / `L0` mà không crash)
- Đồng bộ 1:1 **`TubeScript Surface DSL`** (`Python ↔ TypeScript`) + **`WebSceneSurfaceTessellator`** (`TCMS v1`) + **`AI Eval Suite v4 Surface`** + nối sống 2 chiều Desktop **`Ctrl+K` ↔ `SurfaceSubDController`** (theo mẫu `SheetMetalUiWiring.cpp:140–172`).

#### (b) Bảng File Map Chi Tiết

| Hành động | Đường dẫn Đầy đủ | Dòng Hiện Tại | Dự Toán Mới / Sau Sửa | Trần | Nội dung Kỹ thuật & Tách Companion |
|---|---|---:|---:|---:|---|
| **Modify** | `src/wasm/CMakeLists.txt` | 85 | ~92 | — | Khai báo tường minh `TubeCAD.SurfaceBRep` & `TubeCAD.SubDCore` trong `tubecad_kernel_wasm` (song song kế thừa transitive từ `TubeCAD.Model` sau `SF-S3`; giữ nguyên toàn bộ flags `DEC-SC-034`: `-O3 -flto -Wl,--lto-O3 -fwasm-exceptions -msimd128 -Wl,--gc-sections -sENVIRONMENT=web,worker,node -sSUPPORT_LONGJMP=0`). |
| **Modify** | `tools/wasm-build/Build-WasmSdk.ps1` | 856 | ~858 | — | **BẮT BUỘC:** Thêm `libs\TubeCAD.SubDCore` & `libs\TubeCAD.SurfaceBRep` vào `$watchDirs` (`L677–687`) để `Step W1-4` nhận diện đúng thay đổi mã nguồn Surface (tránh `[SKIP W1-4]` với `.wasm` cũ). |
| **Create** | `libs/TubeCAD.Workspace/src/WorkspaceSurfaceDomainOps.{h,cpp}` | — | ~50 / ~440 | 220 / 550 | **BẮT BUỘC cho `TubeScript Surface DSL`:** Thực thi giao dịch khả nghịch `WorkspaceDomainOp` tiền tố `surface.*` (`subd_primitive`, `subd_loft`, `subd_offset_wrap`, `scan_smart_roi`, `auto_quad_wrap`, `crease_edges`, `live_symmetry`, `flatten_pad`, `keepout_guard`, `wheel_arch_envelopes`, `auto_push_out`, `shrink_wrap`, `subd_thicken`, `overbuild_trim`, `split_panels`, `fairing_boss`) trên `PartDocument` (`Path A`, đúng mẫu `WorkspaceSheetMetalDomainOps.{h,cpp}`). |
| **Modify** | `libs/TubeCAD.Workspace/src/WorkspaceDomainOps.cpp` | 393 | ~398 | 550 | Thêm `~5` dòng dispatch `domainTypeId.startsWith("surface.")` sang `WorkspaceSurfaceDomainOps`. |
| **Create** | `libs/TubeCAD.Workspace/src/SandboxRpcSurfaceTools.{h,cpp}` | — | ~60 / ~420 | 220 / 550 | Mở RPC kiểm định/xuất `cad.surface_keepout_check`, `cad.surface_deviation_map`, `cad.surface_thicken_check`, `cad.surface_export_step` + xuất danh mục schema `buildSurfaceToolsListJson / buildSurfaceDomainOpSchemasJson` (đúng mẫu `SandboxRpcSheetMetalTools.{h,cpp}`, tôn trọng Host-FS Guard). |
| **Modify** | `libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp` | 538 | ~543 | 550 | Thêm `~5` dòng dispatch tiền tố `cad.surface_*` sang `SandboxRpcSurfaceTools`. |
| **Modify** | `libs/TubeCAD.Workspace/src/SandboxRpcSketchAndCatalog.cpp` | 448 | ~458 | 550 | Gắn danh mục `buildSurfaceToolsListJson` & `buildSurfaceDomainOpSchemasJson` vào `tools/list` (`+10` dòng). |
| **Create** | `libs/TubeCAD.Workspace/src/WebSceneSurfaceTessellator.{h,cpp}` | — | ~55 / ~320 | 220 / 550 | Xuất lưới `SubDSurfaceFeature` / `SurfaceShell` + overlay crease/heatmap/keep-out vào gói nhị phân `TCMS v1` cho Web Lite Three.js. |
| **Modify** | `libs/TubeCAD.Workspace/src/WebSceneTessellator.cpp` | 512 | ~520 | 550 | Thêm `~8` dòng gọi `WebSceneSurfaceTessellator`. |
| **Create** | `tools/tubecad-ai-sidecar/tubecad_sidecar/tubescript_surface_v4.py` | — | ~360 | — | Lockstep Python DSL (`16` hàm `surface.*` biên dịch ra `CadTransaction` / `WorkspaceDomainOp`): `subd_primitive`, `subd_loft`, `subd_offset_wrap`, `scan_smart_roi`, `auto_quad_wrap`, `crease_edges`, `live_symmetry`, `flatten_pad`, `keepout_guard`, `wheel_arch_envelopes`, `auto_push_out`, `shrink_wrap`, `subd_thicken`, `overbuild_trim`, `split_panels`, `fairing_boss`. |
| **Create** | `apps/web-lite/src/copilot/TubeScriptSurfaceDsl.ts` | — | ~340 | — | Lockstep TypeScript 1:1 với `tubescript_surface_v4.py` (khớp AST JSON `<= 1e-7`, kèm guard cảnh báo nhẹ Web Lite `> 500q` / `L1`). |
| **Modify** | `tools/tubecad-ai-sidecar/tubecad_sidecar/{tubescript_compiler.py,prompt_builder.py,providers.py}` | 1479 / 505 / 765 | +35 / +25 / +30 | — | Gắn `tubescript_surface_v4.py` vào compiler, system prompt & mock deterministic provider. |
| **Modify** | `apps/web-lite/src/copilot/{TubeScriptWorkspaceDsl.ts,PromptConstants.ts,MockDeterministicProvider.ts}` | 425 / 144 / 313 | +28 / +25 / +30 | — | Lockstep tương ứng phía Web Lite. |
| **Modify** | `src/app/SpatialCopilotLiveContextWiring.cpp` | 239 | ~285 | 550 | Gắn context `SubDSurfaceFeature` / `SurfaceShell` / `KeepOutRefs` vào Ctrl+K Live Context (không đụng `SpatialCopilotController.cpp` `545/550`!). |
| **Modify** | `src/app/SurfaceSubDUiWiring.cpp` | ~425 | ~468 | 550 | Nối 2 chiều `SurfaceSubDController ↔ SpatialCopilotController` qua `appendSyncAllViewsCallback(...)` & `dismissGhostOnUserAction()`. |
| **Create** | `tools/ai-eval/tasks_v4_surface_subd.py`, `run_benchmark_v4.py` & `golden_references_v4_surface.json` | — | ~320 / ~220 / ~180 | — | `8` bài chuẩn Surface (`UC1/UC2/UC3` + tự sửa vi phạm Keep-Out & `ERR_BOSS_BREACHED_OUTER_SKIN`) cùng runner chuẩn mẫu `run_benchmark_v3.py`. |
| **Rebuild** | `out/wasm-sdk/dist/tubecad_kernel.{mjs,wasm,wasm.br,d.ts}` → tự động sync `apps/web-lite/dist/wasm/` | — | `<= +350 KiB` `.wasm.br` | — | `Build-WasmSdk.ps1 -Step W1-4 -ForceRebuild` tự chạy `compress_wasm_brotli.mjs` (`L784`); tiếp đó `apps/web-lite/vite.config.ts` (`writeBundle` `L128–178`) tự sao chép sang `apps/web-lite/dist/wasm/` & cập nhật `kernel-asset-manifest.json` SHA-256 khi chạy `npm run build` (`0` xóa file trung gian). |

#### (c) CMake & `guardrails_baseline.json` Delta
- **Modify `libs/TubeCAD.Workspace/CMakeLists.txt`:** Thêm `WorkspaceSurfaceDomainOps.{h,cpp}`, `SandboxRpcSurfaceTools.{h,cpp}` & `WebSceneSurfaceTessellator.{h,cpp}`.
- **Modify `src/wasm/CMakeLists.txt`:** Liên kết `TubeCAD.SurfaceBRep` & `TubeCAD.SubDCore`.
- **Modify `tests/SurfaceTests.cmake`:** Đăng ký `SurfaceWasmParityTest` (nhãn `AI_REPLAY`, `RESOURCE_LOCK "AI_SANDBOX_BENCHMARK"`).
- **`guardrails_baseline.json`:** **0 thay đổi**.

#### (d) Bộ Test TDD (RED → GREEN → REFACTOR) Phủ `GB-SF-12`
- `tests/Unit/test_sf_s6_copilot_wasm_parity.cpp` → **`SurfaceWasmParityTest`** — phủ **`GB-SF-12`** (chạy `tubecad_worker.exe` trên pipeline `300q → ShrinkWrap L0 → Thicken 2.5 → Solid` + `Keep-Out` + `OuterSkinUntouched` + `VerifierLoop` PASS/FAIL + AI Eval v4 Surface `8/8` PASS).
- `apps/web-lite/tests/unit/W3T6_SurfaceSubDWasmParity.test.ts` (Vitest — đặt dưới `tests/unit/` khớp glob `include: ['tests/unit/**/*.test.ts']` của `apps/web-lite/vitest.config.ts:5`, thay cho tên rút gọn `surface_subd_wasm.test.ts` trong `GOLDEN_SURFACE_SUBD_BENCHMARKS.md`) — phủ **`GB-SF-12`**:
  1. Lockstep `100%` AST JSON giữa `tubescript_surface_v4.py` ↔ `TubeScriptSurfaceDsl.ts` trên đủ `16` hàm Surface DSL.
  2. Đối xứng hình học thực **`tubecad_worker.exe` (x64) ↔ `tubecad_kernel.wasm` (Emscripten 3.1.56)**: **`|ΔV|/V < 0.01%`**, số face B-Rep khớp `100%`, thời gian toàn pipeline WASM **`< 5.0 s`**, dung lượng `tubecad_kernel.wasm.br` tăng **`<= +350 KiB`** (tổng `<= 6,904,889` bytes).
  3. Kiểm tra Web Lite cảnh báo mềm `> 500q` / `L1` không crash, `TCMS` render lưới Surface, và `VerifierLoop` trả `FAIL` cho ca vi phạm Keep-Out / tự cắt.
- `apps/web-lite/tests/e2e/w3_t8_surface_subd_wasm.spec.ts` (Playwright) — kiểm thử trình duyệt thật Web Lite dựng vỏ Sub-D + `Thicken` + `TCMS` + `0` console error.

#### (e) Lệnh Kiểm Chứng Thoát Chặng `SF-S6`
```powershell
# Build tubecad_kernel.{mjs,wasm,wasm.br,d.ts} (W1-4 đã tích hợp sẵn compress_wasm_brotli.mjs)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/wasm-build/Build-WasmSdk.ps1 -Step W1-4 -ForceRebuild
& "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release --target tubecad_worker TubeCAD test_sf_s6_copilot_wasm_parity
ctest --test-dir out/vscode-build -C Release --output-on-failure -R "SurfaceWasmParityTest|SheetMetalCopilotParityTest|ArchitectureGuardrailsTest"
Push-Location apps/web-lite; npm run typecheck; npm run build; npm run test:unit; npm run test:e2e -- tests/e2e/w3_t8_surface_subd_wasm.spec.ts; Pop-Location
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1
```

---

### `[x]` Chặng `SF-S7` — Cold 6-Axis `inspire-debug` Live Audit (`TubeCAD.exe` + `PG1_aligned.stl`) & Đóng Kín `25/25` Ledger *(DONE & SIGNED-OFF `2026-12-06`, `DEC-SC-044` + Pass-3 Hardening — `25/25` Ledger CLOSED, `159/159` CTest `-j 4` single-run, `12/12` Vitest `44/44`, `11/11` Playwright `13/13`, `.wasm.br = 6,769,335 B`, `0` Guardrails, `4/4` + `12/12` Approvals)*

#### (a) Function IDs & Phạm Vi Kiểm Toán
- **Toàn bộ `25/25` Function IDs** (`INS-SF-01/F01..F06`, `INS-SF-02/F01..F08`, `INS-SF-03/F01..F04`, `INS-SF-04/F01..F07`) — kiểm toán lạnh độc lập trên **đủ 6 Trục** (`Axes 1..6`) đối chiếu cặp ảnh `docs/upgrades/mini-cad/inspire-surface/approved/INS-SF-01..04/B01/ui/*.png` ↔ ảnh chụp sống `debug_output/surface-s7/live/*.png` trên `TubeCAD.exe` Release thật (`1366×768`, cả **`Photo Booth`** & **`Dark Sky`**, nạp trực tiếp **`PG1_aligned.stl`**).

#### (b) Bảng File Map Chi Tiết (`SF-S7`)

| Hành động | Đường dẫn Đầy đủ | Nội dung Kỹ thuật |
|---|---|---|
| **Audit & Fix** | Các file UI/Viewer/Model nếu kiểm toán lạnh phát hiện lỗi `LEVEL-1..3` | Vá dứt điểm mọi lỗi phát hiện (giữ cứng `MainWindow.cpp == 380`, `FeatureRegistry == 17`, `0` tăng ratchet). |
| **Modify** | `docs/upgrades/mini-cad/DISCREPANCY_LEDGER_SURFACE_SUBD.md` | Đóng kín **25/25** dòng: **`21` `LEVEL-0`** (`1 ADOPT + 20 UPGRADE`), **`3` `ADAPT_INTENTIONAL`** (`INS-SF-01/F01`, `01/F02`, `03/F04`), **`1` `DEFER_APPROVED_WAVE2`** (`INS-SF-04/F07`), **`0` lỗi `LEVEL-1..3` mở**. |
| **Modify** | `docs/upgrades/mini-cad/UPGRADE_STATUS.md`, `WORK_LOG.md`, `DECISIONS.md` | Cập nhật bằng chứng tươi đầy đủ (log, số test, SHA-256 WASM, FPS đo sống) — **không tự động commit/push**. |
| **Create** | `debug_output/surface-s7/live/*.png` & `debug_output/surface-s7/summary.txt` | Lưu trọn bộ `8/8` ảnh chụp sống Dual-Theme `1366×768` + log kiểm chứng toàn diện. |

#### (c) CMake & `guardrails_baseline.json` Delta
- **0 thay đổi** `guardrails_baseline.json` (`32` ratchets bất biến).

#### (d) & (e) Bộ Cổng Đóng Chương Trình (`Wave 1 Sign-Off Gate`)
```powershell
# 1. Architecture Guardrails (0 violations, MainWindow.cpp == 380, 0 ratchet growth)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1

# 2. Full Release CTest Suite (toàn bộ hồi quy 138 cũ + toàn bộ Surface Wave 1 mới == 100% PASS)
ctest --test-dir out/vscode-build -C Release -j 4 --output-on-failure

# 3. Web Lite Typecheck, Build, Full Vitest & Full Playwright E2E
Push-Location apps/web-lite; npm run typecheck; npm run build; npm run test:unit; npm run test:e2e; Pop-Location

# 4. Inspire Baseline Integrity Verification (4/4 INS-SF-01..04 & 12/12 INS-SW-01..12 B01)
& "out/wasm-sdk/toolchain/bootstrap-python/python.exe" C:/Users/PC/.gemini/config/plugins/brand-dev-kit/skills/inspire/scripts/approval_tool.py verify --docs docs/upgrades/mini-cad/inspire-surface
& "out/wasm-sdk/toolchain/bootstrap-python/python.exe" C:/Users/PC/.gemini/config/plugins/brand-dev-kit/skills/inspire/scripts/approval_tool.py verify --docs docs/upgrades/mini-cad/inspire-solidworks
```
- **Live Computer Use Gate:** Chạy `TubeCAD.exe` + `PG1_aligned.stl` (`Photo Booth` & `Dark Sky` `1366×768`), kiểm tra `0 px²` overlap, FPS `< 16 ms` (`>= 60 FPS` desktop / `>= 30 FPS` iGPU), thoát sạch `0` process `TubeCAD.exe` tồn đọng, và gọi `ControlStatus(release=true)`.

---

## 4. Bảng Truy Xuất 1:1 Toàn Diện (`25/25` Function IDs & `20/20` Golden Benchmarks)

### 4.1. Ma Trận Truy Xuất `25/25` Function IDs → Chặng Thực Thi → Benchmarks → Cổng `PAUSE`

| # | Function ID (`B01`) | Disposition | Chặng Kernel (L1–L2) | Chặng UI / WASM / Audit | Golden Benchmarks Bắt Buộc | Cổng Duyệt |
|---:|---|---|---|---|---|---|
| 1 | `INS-SF-01 / F01` | `ADAPT_INTENTIONAL` | — | `SF-S4`, `SF-S7` | `GB-SF-UI-01`, `GB-SF-UI-02` | `PAUSE #3` → `SF-S7` |
| 2 | `INS-SF-01 / F02` | `ADAPT_INTENTIONAL` | `SF-S3` (`SurfaceShell`) | `SF-S4`, `SF-S5`, `SF-S7` | `GB-SF-UI-01`, `GB-SF-11` | `PAUSE #2, #3, #4` |
| 3 | `INS-SF-01 / F03` | `UPGRADE` | `SF-S3` | `SF-S4`, `SF-S5`, `SF-S6`, `SF-S7` | `GB-SF-03`, `GB-SF-11`, `GB-SF-12`, `GB-SF-NEG-06` | `PAUSE #2, #3, #4` |
| 4 | `INS-SF-01 / F04` | `UPGRADE` | `SF-S1` | `SF-S4`, `SF-S6`, `SF-S7` | `GB-SF-06`, `GB-SF-09`, `GB-SF-12` | `PAUSE #1, #3` |
| 5 | `INS-SF-01 / F05` | `UPGRADE` | `SF-S2` | `SF-S4`, `SF-S7` | `GB-SF-01` | `PAUSE #1, #3` |
| 6 | `INS-SF-01 / F06` | `UPGRADE` | `SF-S2` | `SF-S4`, `SF-S6`, `SF-S7` | `GB-SF-01`, `GB-SF-12` | `PAUSE #1, #3` |
| 7 | `INS-SF-02 / F01` | `UPGRADE` | `SF-S1` | `SF-S4`, `SF-S7` | `GB-SF-02`, `GB-SF-NEG-03`, `GB-SF-NEG-04` | `PAUSE #1, #3` |
| 8 | `INS-SF-02 / F02` | `UPGRADE` | `SF-S1`, `SF-S2` | `SF-S4`, `SF-S7` | `GB-SF-01`, `GB-SF-02`, `GB-SF-08` | `PAUSE #1, #3` |
| 9 | `INS-SF-02 / F03` | `ADOPT` | `SF-S1` | `SF-S4`, `SF-S7` | `GB-SF-02`, `GB-SF-03` | `PAUSE #1, #3` |
| 10 | `INS-SF-02 / F04` | `UPGRADE` | `SF-S1` | `SF-S4`, `SF-S7` | `GB-SF-01`, `GB-SF-NEG-03` | `PAUSE #1, #3` |
| 11 | `INS-SF-02 / F05` | `UPGRADE` | `SF-S1`, `SF-S3` | `SF-S4`, `SF-S7` | `GB-SF-09`, `GB-SF-10` | `PAUSE #1, #2, #3` |
| 12 | `INS-SF-02 / F06` | `UPGRADE` | `SF-S1` | `SF-S4`, `SF-S7` | `GB-SF-03` | `PAUSE #1, #3` |
| 13 | `INS-SF-02 / F07` | `UPGRADE` | `SF-S1` | `SF-S4`, `SF-S7` | `GB-SF-04` | `PAUSE #1, #3` |
| 14 | `INS-SF-02 / F08` | `UPGRADE` | `SF-S1`, `SF-S2`, `SF-S3` | `SF-S4`, `SF-S7` | `GB-SF-05`, `GB-SF-08` | `PAUSE #1, #2, #3` |
| 15 | `INS-SF-03 / F01` | `UPGRADE` | `SF-S2`, `SF-S3` | `SF-S5`, `SF-S6`, `SF-S7` | `GB-SF-06`, `GB-SF-08` | `PAUSE #1, #2, #4` |
| 16 | `INS-SF-03 / F02` | `UPGRADE` | `SF-S2` | `SF-S5`, `SF-S6`, `SF-S7` | `GB-SF-01`, `GB-SF-08`, `GB-SF-12` | `PAUSE #1, #4` |
| 17 | `INS-SF-03 / F03` | `UPGRADE` | `SF-S1` (`Draft`) | `SF-S5`, `SF-S7` | `GB-SF-02`, `GB-SF-10`, `GB-SF-UI-01`, `GB-SF-UI-02`, `GB-SF-NEG-01`, `GB-SF-NEG-03` | `PAUSE #1, #4` |
| 18 | `INS-SF-03 / F04` | `ADAPT_INTENTIONAL` | — | `SF-S4`, `SF-S7` | `GB-SF-NEG-04`, `GB-SF-UI-01`, `GB-SF-UI-02` | `PAUSE #3` → `SF-S7` |
| 19 | `INS-SF-04 / F01` | `UPGRADE` | `SF-S2` | `SF-S5`, `SF-S6`, `SF-S7` | `GB-SF-05`, `GB-SF-10`, `GB-SF-12`, `GB-SF-NEG-01` | `PAUSE #1, #4` |
| 20 | `INS-SF-04 / F02` | `UPGRADE` | `SF-S3` | `SF-S5`, `SF-S6`, `SF-S7` | `GB-SF-03`, `GB-SF-04`, `GB-SF-05`, `GB-SF-11`, `GB-SF-12`, `GB-SF-NEG-03`, `GB-SF-NEG-06` | `PAUSE #2, #4` |
| 21 | `INS-SF-04 / F03` | `UPGRADE` *(P5 PASS)* | `SF-S3` *(nối P5)* | `SF-S5`, `SF-S6`, `SF-S7` | `GB-SF-09`, `GB-SF-NEG-05` | `PAUSE #2, #4` |
| 22 | `INS-SF-04 / F04` | `UPGRADE` *(P5 PASS)* | `SF-S3` *(nối P5)* | `SF-S5`, `SF-S6`, `SF-S7` | `GB-SF-09`, `GB-SF-NEG-05` | `PAUSE #2, #4` |
| 23 | `INS-SF-04 / F05` | `UPGRADE` (`Q1`) | `SF-S3` | `SF-S5`, `SF-S6`, `SF-S7` | `GB-SF-07`, `GB-SF-NEG-02` | `PAUSE #2, #4` |
| 24 | `INS-SF-04 / F06` | `UPGRADE` (`Q2, Q3`) | `SF-S1` (`.obj`), `SF-S3` | `SF-S5`, `SF-S7` | `GB-SF-05`, `GB-SF-09`, `GB-SF-11`, `GB-SF-NEG-06` | `PAUSE #2, #4` |
| 25 | `INS-SF-04 / F07` | `DEFER` *(Wave 2)* | — | `SF-S4` (`0` stub), `SF-S5` (`[S]`), `SF-S7` | `GB-SF-UI-01` | `PAUSE #3, #4` → `SF-S7` |

### 4.2. Kiểm Toán Bao Phủ `20/20` Golden Benchmarks (`GB-SF-*`)

| Nhóm | Benchmark IDs | Chặng Nghiệm Thu & Target Tự Động | Trạng Thái Hiện Tại |
|---|---|---|---|
| **Dương tính (`12/12`)** | `GB-SF-01..12` | `01`: `SF-S2/S3` (`ScanSmartRoiTest`, `SurfacePg1AutoQuadTest`, `SurfacePocPg1PipelineTest`); `02`: `SF-S1/S4` (`SubDFastTessellatorTest`); `03`: `SF-S1/S3` (`SubDCreaseDartTest`, `SurfacePocP1Test`); `04`: `SF-S1/S3` (`SubDSymmetryOpsTest`); `05`: `SF-S1/S3` (`SubDFlattenPinMatchTest`); `06`: `SF-S1/S2` (`KeepOutAndWheelArchTest`, `SubDPrimitivesExtTest`); `07`: `SF-S3` (`FairingBossOuterSkinTest`); `08`: `SF-S2` (`ShrinkWrapHybridZoneTest`); `09`: `SF-S1/S3` (`SurfaceTrimSplitP5Test` + `SubDReturnFlangeTest`); `10`: `SF-S1/S2/S5` (`SubDDiagnosticThickenTest`, `SurfaceInspectionStripTest`); `11`: `SF-S3/S5` (`SurfacePersistenceAndStepTest`); `12`: `SF-S6/S7` (`SurfaceWasmParityTest` + `W3T6_SurfaceSubDWasmParity.test.ts`). | **`12/12` PASS (`SF-S7` / `DEC-SC-044`)** |
| **UI & Guardrails (`2/2`)** | `GB-SF-UI-01..02` | `UI-01`: `SF-S4/S5/S7` (`SurfaceUiShellTest`, `ArchitectureGuardrailsTest`, Live Gate); `UI-02`: `SF-S4/S5/S7` (`SurfaceInspectionStripTest`, Live Gate `1366×768`). | **`2/2` PASS (`SF-S7` / `DEC-SC-044`)** |
| **Âm tính / Red-Team (`6/6`)** | `GB-SF-NEG-01..06` | `NEG-01`: `SF-S2/S5` (`SubDDiagnosticThickenTest`); `NEG-02`: `SF-S3` (`FairingBossOuterSkinTest`); `NEG-03`: `SF-S1/S3/S4` (`SubDTopologyOpsTest`, `SubDEditInteractionTest`, `SurfaceAsyncConvertTest`); `NEG-04`: `SF-S4` (`SurfaceEventIsolationTest`); `NEG-05`: `SF-S3` (`SurfaceTrimSplitP5Test`); `NEG-06`: `SF-S3/S5` (`SurfacePersistenceAndStepTest`, `SurfaceAsyncConvertTest`). | **`6/6` PASS (`SF-S7` / `DEC-SC-044`)** |

---

## 5. Bảng Rủi Ro Kỹ Thuật & Phương Án Phòng Ngừa

| # | Rủi Ro Kỹ Thuật Cụ Thể | Mức Độ | Phương Án Phòng Ngừa Chủ Động Gắn Cứng Vào Từng Chặng |
|---|---|---|---|
| **R-01** | **Tràn trần `550` dòng trên `16` file hiện hữu gần ngưỡng** (`SolidWorksInspireWiring.cpp` `547`, `MainWindowWorkbenchWiring.cpp` `545`, `SpatialCopilotController.cpp` `545`, `FloatingCommandCard.cpp` `543`, `SheetMetalTriViewController.cpp` `541`, `ModernShellWiring.cpp` `539`, `SandboxRpcEngine.cpp` `538`, `ParametricHistoryController.cpp` `534`, `ProjectSerializerV2FeatureCodec.cpp` `529`, `VerifierLoop.cpp` `523`, `PartDocument.cpp` `522`, `PartDocumentBodies.cpp` `514`, `InstantMeshesAdapter.cpp` `513`, `WebSceneTessellator.cpp` `512`, `ExtrudeFeature.cpp` `507`, `ProjectPersistenceController.cpp` `506`) | **CAO** | Áp dụng chiến lược **Companion-First** ngay từ đầu (Mục 1.3): **tuyệt đối không** sửa `MainWindow.cpp`, `MainWindowWorkbenchWiring.cpp`, `SpatialCopilotController.cpp`, `FloatingCommandCard.cpp`, `ModernShellWiring.cpp`, `Instant3DAndGestureEvents.cpp`; đặt `saveV2Project()`/`exportPartStep()` vào `ProjectPersistenceExchange.cpp` (`329/550`) để `ProjectPersistenceController.cpp` chỉ `+4` dòng; tách ngay `SketchConvertEdgeClickFilter`, `ExtrudeFairingBossOps`, `PartDocumentSurfaceOps`, `ProjectSerializerV2SurfaceCodec`, `VerifierLoopSurfaceOracles`, `WorkspaceSurfaceDomainOps`, `SandboxRpcSurfaceTools`, `WebSceneSurfaceTessellator`, `SubDCageThickenerHelpers`, `ShrinkWrapDeviationAndZones`, `OcctFaceProvenanceTracker`, `SurfaceFeatureEditBridge`, `SurfaceExportAndSaveDialogs`; chạy `check_guardrails.ps1` cuối MỖI chặng. |
| **R-02** | **Tăng thời gian incremental compile/link khi `TubeCAD.Model` link `TubeCAD.SurfaceBRep` (`Path A`)** | **TRUNG BÌNH** | Khai báo forward / giữ header công khai của `SubDSurfaceFeature.h`, `SurfaceTrimFeature.h`, `SplitPanelsFeature.h` gọn nhẹ (`<= 180` dòng, tránh `#include` header OCCT/Eigen nặng không cần thiết ở `.h`), tách `tests/SurfaceTests.cmake`, chỉ build đúng `--target` liên quan trong vòng lặp TDD rồi mới build full tại cổng `PAUSE`. |
| **R-03** | **Emscripten `3.1.56` WASM build & trần dung lượng nén `.wasm.br <= +350 KiB`** (nền hiện hành `6,546,489` bytes → trần cứng `6,904,889` bytes; POC `P1..P3` đã dùng `+246.46 KiB`, chỉ còn ~`+103 KiB` đệm cho code Wave 1 mới) | **CAO** | Đã xác minh thực tế `out/wasm-sdk/toolchain/{emsdk,ninja,node}` có sẵn 100%; thêm `libs\TubeCAD.SubDCore` & `libs\TubeCAD.SurfaceBRep` vào `$watchDirs` của `Build-WasmSdk.ps1` để không bao giờ bỏ qua rebuild; tuân thủ `-O3 -flto -Wl,--lto-O3 -Wl,--gc-sections -sENVIRONMENT=web,worker,node -sSUPPORT_LONGJMP=0` (`DEC-SC-034`), tuyệt đối không dùng `std::thread`, `<iostream>` nặng hoặc template Eigen dư thừa trong `SubDCore`/`SurfaceBRep`; đo kích thước `.wasm.br` ngay sau `SF-S6` và tách `ObjCodec`/bảng chẩn đoán thừa khỏi link graph WASM nếu tiến sát `+320 KiB`. |
| **R-04** | **Tụt FPS VTK khi bật đồng thời `Zebra + Draft + Keep-Out Glow` ở `1366×768` (ngân sách `< 16 ms` desktop / `>= 30 FPS` iGPU)** | **CAO** | Tiền tính `OpenSubdiv::Far::LimitStencilTable` (`SubDFastTessellator < 4 ms`), cập nhật trực tiếp tại chỗ mảng `vtkPoints` & `vtkFloatArray` (`Modified()`, không tạo lại actor/polydata mỗi khung hình), debounce `60 ms` cho toán tử Tầng 2 (`Thicken`, `SignedDeviationMap`, `Auto Push-Out`), tự hạ LOD scan hiển thị khi `> 2M` tris (`INFO_SCAN_LOD_ACTIVE`), và tính màu `Zebra`/`Draft` bằng bảng LUT / reflection vector trên đỉnh thay vì tái chia lưới B-Rep. |
| **R-05** | **`.tcproj v3` `staged.rebuild()` (`ProjectSerializerV2.cpp:346`) & `markDirty` (`CadWorkspaceDocument.cpp:305`) vô tình hủy `cachedBrepZ` hoặc làm trống `FeatureShapeHistory` (`TopoRef v2`) sau reload** | **CAO** | Lưu kèm **`cachedFaceProvenance`** (`TopTools_IndexedMapOfShape` face index → `SemanticFaceKey`) chung dưới `cageSha256`; trong `SubDSurfaceFeature::recompute()` ngắn mạch trả tức thì `m_cachedShape + m_cachedShapeHistory` khi `currentCageSha256() == m_cachedCageSha256`, đồng thời bỏ qua `stagedPart.markDirty(fid)` tại `CadWorkspaceDocument.cpp:305` khi `canonicalParams` không đổi cage (kiểm thử trực tiếp trong `SurfacePersistenceAndStepTest` đo `< 0.5 s` & kiểm `Hole M8 / Fairing Boss` còn nguyên `TopoRef v2` sau reload). |
| **R-06** | **Lỗi `Up-to-Fairing Boss` bỏ sót `draftAngleDeg = 1.5°` trong nhánh `UpToBody`, bám snapshot `m_upToBodyShape` cũ khi Fairing phồng `+6 mm`, hoặc xâm phạm mặt sơn `SubDOuterSkin`** | **CAO** | Đóng gói trọn trong `ExtrudeFairingBossOps`: luôn ưu tiên `m_mergeTargetFeature->shape()` sống (không dùng snapshot cũ), áp dụng `ExtrudeDraftAndThinOps::applyDraftAngle` cho `longPrism` trước khi cắt với cutter dịch `+unitDir * (+embed)` (`0 < embed <= min(0.4, 0.4 * t)`), snapshot tập mặt `TopoRole::SubDOuterSkin` trước `Fuse` và bắt buộc sai lệch `<= 1e-6 mm` sau `Fuse`; vi phạm hoặc Fuse lỗi → **trả cứng `false` + `ERR_BOSS_BREACHED_OUTER_SKIN`** (`0` fallback sang khối rời, `0` mutation). |
| **R-07** | **Hồi quy trên `12/12` `INS-SW-01..12` (đặc biệt `Sheet Metal` Wave 3) & `138` CTest hiện hữu** | **TRUNG BÌNH** | Giữ cứng `ModernDomainTab::SheetMetal == 2`, `FeatureRegistry::allDefinitions().size() == 17`, `ThemeManager::availableFusionIconNames().size() == 19`, `MainWindow.cpp == 380`; chạy kèm `SheetMetalUiToolsTest`, `SheetMetalTriViewUiTest`, `DesktopUiV2ShellTest`, `ProjectRoundTripV2Test`, `SurfacePocPg1PipelineTest` ở mỗi cổng `PAUSE` và chạy `approval_tool.py verify --docs` cho cả `inspire-solidworks/` lẫn `inspire-surface/` tại `SF-S7`. |
