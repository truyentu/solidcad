# Kế Hoạch Triển Khai Chi Tiết: `Web-P4` — Giao Diện Tương Tác Web Lite Three.js/WebGL2 cho `Sheet Metal`, `Surface / Sub-D (Wave 1 + Wave 2)` & `Live AI Co-Pilot` (`W4-S0..W4-S5`)

> **Trạng thái Kế hoạch:** **`APPROVED & COMPLETED (SIGNED-OFF — 2026-12-08; W4-S0..W4-S5 100% PASS, DEC-SC-050..055; D4 no-commit preserved)`**
> **Đặc tả kỹ thuật nguồn:** [SPEC_WEB_P4.md](../../../web-lite/SPEC_WEB_P4.md)
> **Tài liệu nền:** [UPGRADE_STATUS.md](../UPGRADE_STATUS.md) (`DEC-SC-049`) · [MASTER_ROADMAP_WEB_LITE.md](../../../web-lite/MASTER_ROADMAP_WEB_LITE.md) · [SPEC_WEB_P2.md](../../../web-lite/SPEC_WEB_P2.md) · [SPEC_WEB_P3.md](../../../web-lite/SPEC_WEB_P3.md)

**Goal:** Đưa toàn bộ năng lực **Sheet Metal (`SM-S1..SM-S7`)**, **Surface / Sub-D Wave 1 + Wave 2 (`INS-SF-01..04` + `W2-S1..W2-S6`)** và **Live AI Co-Pilot BYOK** đã hoàn tất ở lõi `tubecad_kernel.wasm` lên giao diện tương tác trực tiếp Three.js/WebGL2 trong `apps/web-lite/`, đạt độ mượt 60 FPS, `0` idle draw calls, `0` GPU leak, `0 px²` overlap ở cả `Photo Booth` & `Dark Sky`.

**Architecture:** Tái sử dụng 100% hạt nhân C++17 Layer 1–2 sẵn có trong `tubecad_kernel.wasm` sau một cầu nối RPC mỏng duy nhất tại `W4-S0` (`libs/TubeCAD.Workspace/`, `0` thay đổi Layer 1 / Layer 2 hình học / Desktop Layer 3–4), kết hợp tầng UI TypeScript thuần (`0` gói npm mới, mọi file `.ts <= 450` dòng) chia rõ theo chiều dọc: `tools/` (gọi RPC) $\rightarrow$ `viewport/` (WebGL2 Triad, Cage Overlay, GLSL Zebra/Draft/Heatmap Shaders) $\rightarrow$ `ui/` (Ribbon 7 tab, Command Cards, Bend Table Drawer, FoldSimBar, InspectionStrip, BottomOverlayCoordinator, Co-Pilot Self-Measure & BYOK Probe).

**Tech Stack:** C++17 (`TubeCAD.Workspace` + Emscripten `3.1.56` WASM `-O3 -flto -fwasm-exceptions -msimd128`), TypeScript `5.7` (`strict`, `noUncheckedIndexedAccess`), Three.js `0.170` + `three-mesh-bvh 0.8`, Vite `6.0`, Vitest `2.1`, Playwright `1.49` (Chromium Hardware WebGL2 D3D11).

---

## 1. Các Quyết Định Cần User Xác Nhận Trước Khi Triển Khai (`User Review Required`)

> [!IMPORTANT]
> **Quyết định D1 (Cầu nối mỏng `W4-S0` trong `libs/TubeCAD.Workspace/` vs `0` dòng C++):**
> - **Đề xuất (Recommended):** Thực thi `W4-S0` bổ sung đúng **4 API mỏng** (`cad.sheet_fold_sim`, `sheet.convert_solid` + `sheet.unfold_step` qua `bodyId`/`stepBase64`, `cad.surface_get_cage`, `surface.subd_cage_edit`) bọc thẳng `FoldSimulationEngine`, `BendGraphUnfolder`, `SubDTopologyOps` và `SubDMultiResLod` vốn **đã link sẵn** trong `tubecad_kernel.wasm`. `0` dòng đụng Layer 1, `0` dòng đụng Layer 2 hình học, `0` dòng đụng 7 file khóa/trần Desktop, `.wasm.br` ước tăng `+6..14 KiB` (vẫn nằm gọn dưới trần `6,904,889 B` — còn dư ~`29..36 KiB`).
> - *Phương án dự phòng (`0-C++`):* Không chạy `W4-S0`, giữ nguyên `.wasm.br = 6,861,055 B`; khi đó Web Lite sẽ không có mô phỏng chấn 3D B-Rep thực (`Fold Sim`), không có `Convert Solid`/`Unfold STEP` từ RAM, và không có kéo đỉnh Triad tương tác thật trên Sub-D Cage (chỉ gọi được các card tham số Wave 1–2).

> [!NOTE]
> **Quyết định D2 (Bố cục Ribbon 7 Tab & Compact Flyouts):**
> - **Đề xuất:** Mở rộng `WorkflowTabId` thành 7 tab (`1. Scan Prep`, `2. Datum & Slice`, `3. 3D Part`, `4. Tube Frame`, `5. Sheet Metal`, `6. Surface / Sub-D`, `7. Inspect & Export`), dùng 4 nút flyout gọn (`Cut/Bend/Corner ▾`, `Create ▾`, `Align & Deform ▾`, `Curve & Trim ▾`) để vừa khít `1366×768` và cuộn ngang mượt ở `1024×640`.

> [!NOTE]
> **Quyết định D3 (Ngân sách kích thước Bundle Gzip JS+CSS+SW):**
> - **Đề xuất:** Giữ mục tiêu chính `<= 380 KB` gzip (trần cứng `<= 420 KB` gzip nếu cần, tận dụng Vite dynamic import cho các drawer/cards ít dùng), **`0` thêm dependency npm**.

> [!TIP]
> **Quyết định D4 (Tách mốc Git sạch cho Wave 2 trước khi bắt đầu `W4-S0` — Tùy chọn):**
> - Hiện toàn bộ thay đổi đã nghiệm thu của Surface Wave 2 (`W2-S1..W2-S6`, `DEC-SC-049`) đang nằm trong working tree của nhánh `milestone/wave1-surface-subd` (chưa commit theo quy tắc an toàn).
> - **Đề xuất:** Trước khi chạy `/boost` cho `W4-S0`, User có thể cho phép commit cục bộ + gắn tag `v1.1.0-wave2-surface-subd` (không push) để diff của `Web-P4` sạch 100% tách biệt khỏi Wave 2; hoặc để nguyên working tree và triển khai thẳng `W4-S0`.

---

## 2. Lộ Trình 6 Chặng Độc Lập & Cổng Nghiệm Thu (`W4-S0` $\rightarrow$ `W4-S5`)

```mermaid
flowchart LR
    S0["W4-S0 (C++ L2 Micro-Bridge)\nFoldSim + Convert/Unfold RAM\nGetCage + SubDCageEdit\nWASM <= 6,904,889 B"] --> P0{{"PAUSE #0\nGuardrails=0\nCTest 165/165\nWASM <= Ceiling"}}
    P0 --> S1["W4-S1 (Sheet Metal Web UI)\n7-Tab Ribbon + 17 SM Cards\nBendTable & DFM Drawer\nFoldSimBar 0-100% + 5L DXF"]
    S1 --> P1{{"PAUSE #1\nVitest W4T1\nPlaywright w4_t1\nDual-Theme"}}
    P1 --> S2["W4-S2 (Surface WebGL2 Viewport)\nSubDCageOverlay + Triad Gizmo\nGLSL Zebra/Draft/Heatmap\nInspectionStrip + Mutual Excl"]
    S2 --> P2{{"PAUSE #2\nVitest W4T2\nPlaywright w4_t2 + w2_t6\n0 Idle Calls & 0 Leak"}}
    P2 --> S3["W4-S3 (Surface W1+W2 Cards)\n27 Surface Ops + Flyouts\nLOD Soft Warn + STEP Q3\nBrowser Surface & Keep-Out"]
    S3 --> P3{{"PAUSE #3\nVitest W4T3\nPlaywright w4_t3\n3D Curve -> Sweep"}}
    P3 --> S4["W4-S4 (Live Co-Pilot & BYOK)\nSM/SF Context Sync + Chips\n4 W2 Self-Measure Panel\nTest Conn + 4-Provider Loopback"]
    S4 --> P4{{"PAUSE #4\nVitest W4T4\nPlaywright w4_t4\n0 Secret Leak"}}
    P4 --> S5["W4-S5 (Visual Audit & Sign-Off)\n>=12 PNGs 1366/1024 2 Themes\n0 px² Overlap + PWA/OPFS\nFull 4 Sign-Off Gates"]
```

---

## 3. Bản Đồ Tệp & Ngân Sách Dòng Mã (Mọi `.h <= 220`, `.cpp <= 550`, `.ts <= 450`)

### 3.1. Chặng `W4-S0` — C++ Layer 2 Micro-Bridge (`libs/TubeCAD.Workspace/` ONLY)

| Thao tác | Tệp | Ngân sách dòng | Trách nhiệm duy nhất |
|---|---|---:|---|
| **NEW** | `libs/TubeCAD.Workspace/src/WorkspaceSheetMetalWebExtOps.{h,cpp}` | `<= 40` / `<= 140` | Thực thi `sheet.convert_solid` (`BendGraphUnfolder::convertSolidToSheetMetal`) và nhánh RAM của `sheet.unfold_step` (`bodyId` / `stepBase64` qua `StepHardwareImporter::importStepBytes` + `BendGraphUnfolder::recognizeAndUnfoldShape`) |
| **NEW** | `libs/TubeCAD.Workspace/src/WorkspaceSurfaceInteractiveOps.{h,cpp}` | `<= 45` / `<= 220` | Thực thi `surface.subd_cage_edit` (`MoveVertices` hỗ trợ `L0/L1/L2` Darboux, `PinVertices`, `UnpinVertices`, `ExtrudeFaces`, `Subdivide`, `DeleteFaces`, `SetFaceRegion`) |
| **NEW** | `libs/TubeCAD.Workspace/src/SandboxRpcWebP4Bridge.{h,cpp}` | `<= 55` / `<= 260` | Thực thi 2 RPC đọc không biến đổi Undo: `cad.sheet_fold_sim` (`FoldSimulationEngine` + TCMS tạm) và `cad.surface_get_cage` (evaluated cage + creases/pins/regions + optional per-vertex signed deviation mm) |
| **MODIFY** | `libs/TubeCAD.Workspace/CMakeLists.txt` | `+6` dòng | Đăng ký 3 file `.cpp` mới vào `TubeCAD.Workspace` |
| **MODIFY** | `libs/TubeCAD.Workspace/src/WorkspaceSheetMetalDomainOps.cpp` | `495 -> ~502` (`<= 550`) | Chuyển tiếp `sheet.convert_solid` và nhánh `bodyId`/`stepBase64` của `sheet.unfold_step` sang `WorkspaceSheetMetalWebExtOps` |
| **MODIFY** | `libs/TubeCAD.Workspace/src/WorkspaceSurfaceWave2Ops.cpp` | `410 -> ~416` (`<= 550`) | Chuyển tiếp `surface.subd_cage_edit` sang `WorkspaceSurfaceInteractiveOps` |
| **MODIFY** | `libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp` | `504 -> ~514` (`<= 550`) | Định tuyến `cad.sheet_fold_sim` & `cad.surface_get_cage` sang `SandboxRpcWebP4Bridge` |
| **MODIFY** | `libs/TubeCAD.Workspace/src/SandboxRpcSheetMetalTools.cpp` | `464 -> ~472` (`<= 550`) | Khai báo `cad.sheet_fold_sim` vào tools list & `sheet.convert_solid` vào schema |
| **MODIFY** | `libs/TubeCAD.Workspace/src/SandboxRpcSurfaceWave2Tools.cpp` | `268 -> ~276` (`<= 550`) | Khai báo `cad.surface_get_cage` vào tools list & `surface.subd_cage_edit` vào schema |
| **NEW** | `tests/Unit/test_web_p4_interactive_bridge.cpp` + `tests/SurfaceTests.cmake` | `<= 320` | TDD C++ (`WebP4InteractiveBridgeTest`, CTest `#165`) |
| **NEW** | `apps/web-lite/tests/unit/W4T0_InteractiveWasmBridge.test.ts` | `<= 220` | Kiểm thử đối xứng WASM thực trên Node cho cả 4 API `W4-S0` |

> **Khóa tuyệt đối `0` dòng sửa:** `MainWindow.cpp (380)`, `FloatingCommandCard.cpp (543)`, `ModernShellWiring.cpp (539)`, `ModernShellHelpers.cpp (220)`, `SpatialCopilotController.cpp (545)`, `SurfaceWorkflowController.cpp (550)`, `VerifierLoop.cpp (550)`, `guardrails_baseline.json (32 ratchets)`.

### 3.2. Chặng `W4-S1..W4-S5` — Web Lite TypeScript & Three.js (`apps/web-lite/`)

| Chặng | Tệp NEW / MODIFY | Ngân sách dòng | Trách nhiệm chính |
|---|---|---:|---|
| **W4-S1** | **NEW** `src/protocol/DomainExtensionTypes.ts` · **MOD** `KernelTypes.ts` (`409->416`) | `<= 220` | DTO cho `SheetMetalRuleCatalogItem`, `SheetBendTableResult`, `SheetDfmResult`, `SheetFoldSimResult`, `SurfaceCagePayload`, `SurfaceLodInfoResult`, `SurfaceDimensionCheckResult`, `SurfaceCurve3DInfoResult`, `SurfacePowerShellCheckResult` |
| **W4-S1** | **NEW** `src/state/DomainUiState.ts` · **MOD** `WorkspaceStore.ts` (`424->432`), `InteractionStateMachine.ts` (`125->160`) | `<= 160` | Trạng thái phản ứng cho `SheetMetalFoldSim`, `SurfaceShadeMode`, `SubDCageSelection`, `SurfaceKeepOutVisible`, `ActiveSubDFeatureId`, `WorkflowTabId` 7 tab, `SubDEditMode` |
| **W4-S1** | **NEW** `src/tools/SheetMetalTools.ts` | `<= 280` | Bọc RPC đầy đủ cho `17` ops `sheet.*` + `querySheetBendTable` + `querySheetDfm` + `runSheetFoldSim` + `exportSheetDxfDownload` |
| **W4-S1** | **NEW** `src/ui/RibbonSheetAndSurfaceSpecs.ts` · **MOD** `TopWorkflowRibbon.ts` (`323->350`) | `<= 310` | Nút & flyout dropdown cho Tab `5. Sheet Metal` và Tab `6. Surface / Sub-D` |
| **W4-S1** | **NEW** `src/ui/DomainSheetMetalCardBody.ts` & `DomainSheetMetalAdvCards.ts` · **MOD** `DomainCommandCardBody.ts` (`384->396`) | `<= 390` / `<= 260` | Floating Command Cards cho `Shop Rule`, `Base Flange`, `Edge Flange`, `Hem`, `Tab & Slot`, `Convert Solid`, `Unfold STEP` (Body / RAM file), `Miter`, `Jog`, `Sketched Bend`, `Normal Cut`, `Bend Notch`, `Laser Etch`, `Closed/Break Corner`, `Corner Relief` |
| **W4-S1** | **NEW** `src/ui/BrowserDomainSections.ts` · **MOD** `LeftSceneBrowser.ts` (`328->312`) | `<= 230` | Thư mục `Sheet Metal Parts` (`tree-body-SM*`) và `Surface Bodies & 3D Curves` (`tree-body-B*`, `CURVE3D_*`, `tree-surface-keepout-toggle`) |
| **W4-S1** | **NEW** `src/ui/SheetMetalBendTableDrawer.ts` & `SheetMetalFoldSimBar.ts` & `src/ui/styles/sheet-and-surface.css` | `<= 320` / `<= 240` / `<= 360` | Bảng uốn chỉnh sửa nội tuyến + DFM 4 luật + CSV/DXF; thanh mô phỏng chấn 0–100% + cảnh báo chày chấn; CSS Dual-Theme |
| **W4-S2** | **NEW** `src/viewport/SurfaceInspectionShaders.ts` | `<= 290` | GLSL WebGL2 singleton `ZebraShaderMaterial` (`H/V`), `DraftShaderMaterial` (`pullDir`, `minDraftDeg`), `HeatmapLutMapper` (5-stop LUT) |
| **W4-S2** | **NEW** `src/viewport/SubDCageOverlay.ts` | `<= 330` | Hiển thị quad cage, creases (`#A855F7`), pins (amber), EV stars (`valence != 4`), Box-Mode shaded cage, pick V/E/F |
| **W4-S2** | **NEW** `src/viewport/SubDTriadGizmo.ts` | `<= 340` | WebGL2 Triad 3 trục + 3 mặt phẳng kéo + ô nhập số `ΔX/ΔY/ΔZ mm` + commit 1 `CadTransaction` |
| **W4-S2** | **NEW** `src/ui/SurfaceInspectionStrip.ts` & `BottomOverlayCoordinator.ts` · **MOD** `TcmsMeshBuilder.ts` (`439->446`), `ThreeSceneManager.ts` (`261->296`), `SelectionArbitrator.ts` (`440->448`), `AppShell5Zone.ts` (`395->428`) | `<= 280` / `<= 180` | Dải kiểm định đáy-giữa (`Smooth/Heatmap+LUT/Zebra/Topo/Draft/KeepOut/LOD L0-L2`) + loại trừ lẫn nhau `GhostBanner > FoldSimBar > InspectionStrip` |
| **W4-S3** | **NEW** `src/tools/SurfaceSubDTools.ts` | `<= 340` | Gọi RPC cho đủ 27 ops `surface.*` + `8` RPC đọc `cad.surface_*` + `exportSurfaceStepDownload` (Q3) |
| **W4-S3** | **NEW** `src/ui/DomainSurfaceWave1Cards.ts` & `DomainSurfaceWave2Cards.ts` · **MOD** `ShortcutSearchModal.ts` (`255->310`) | `<= 420` / `<= 420` | Toàn bộ thẻ lệnh Wave 1 + Wave 2 (gồm `Edit Cage`, `Shrink Wrap + L0/L1/L2 LOD` + soft warn `>500q/>2000q`, `Thicken/Power Shell 5.0`, `Dimensions`, `G2 Match`, `Extract 3D Curve -> Sweep`, `Export STEP Q3`) + đăng ký đầy đủ vào `[S]` Search |
| **W4-S4** | **NEW** `src/ui/CopilotSelfMeasurePanel.ts` & `src/copilot/ByokConnectionProbe.ts` · **MOD** `CopilotController.ts` (`396->428`), `BrowserCopilotOrchestrator.ts` (`332->342`), `CopilotTypes.ts` (`177->192`), `CopilotCtrlKPalette.ts` (`299->355`), `CopilotVaultSettingsDrawer.ts` (`301->335`), `MockDeterministicProvider.ts` (`349->395`) | `<= 270` / `<= 160` | Ngữ cảnh sống SM/SF/3DCurve, quick chips mới, bảng kết quả 4 công cụ Wave 2 Self-Measure + 1-click run, `dismissGhostOnUserAction()`, `🔌 Test Connection` an toàn redact key, bộ test loopback 4 provider + opt-in live smoke |
| **W4-S5** | **NEW** `tests/e2e/w4_t5_visual_audit_overlap_and_pwa.spec.ts` + cập nhật 4 checkpoint docs | `<= 280` | Kiểm toán thị giác `>= 12` PNGs (`1366×768` & `1024×640`, 2 Theme), chứng minh `0 px²` overlap, PWA/OPFS + `w2_t6` perf + Full Sign-Off |

---

## 4. Chi Tiết Thực Thi Từng Chặng (`Bite-Sized TDD Steps`)

### Chặng `W4-S0` — Layer 2 WASM Interactive Micro-Bridge (`PAUSE #0` — COMPLETE 2026-12-07, `DEC-SC-050`)

- [x] **Step 0.1 (RED — C++ TDD):** Viết `tests/Unit/test_web_p4_interactive_bridge.cpp` kiểm thử 6 ca (4 positive + 2 negative):
  1. `cad.sheet_fold_sim` trên `SM1` (U-channel 2 bends) tại `progress01 = 0.0`, `0.5`, `1.0` $\rightarrow$ xác minh `bboxHeightZMm(0.0) <= 2.1 mm`, tăng đơn điệu tới `1.0`, có `TCMS` binary attachment hợp lệ (`BREP` + `BEDG`), `undoDepth` giữ nguyên không đổi, và `checkPunchCollision: true` trả báo cáo `advisoryOnly == true`.
  2. `sheet.convert_solid` trên 1 khối hộp đặc `B1` (`100×60×30 mm`) $\rightarrow$ sinh `SM1` có `bendCount >= 1` & xuất được 5-Layer DXF; và `sheet.unfold_step` bằng `stepBase64` (tạo từ `workspace.export_step_bytes` của `SM1` ở bước trên!) nhận diện lại đúng phôi phẳng trong RAM `0` file đĩa.
  3. `cad.surface_get_cage` trả đủ `vertices`, `faces`, `edgeCreases`, `pinnedVertices`, `faceRegions`, và khi `includeDeviationMap: true` với `syntheticPreset: "Cylindrical"` trả `vertexDeviationsMm.length == vertexCount` với giá trị hữu hạn.
  4. `surface.subd_cage_edit` thử cả `MoveVertices` trên `L0` & `L1` (giữ được undo 1 bước `workspace.undo` khôi phục đúng `stateHash`), `PinVertices`, `ExtrudeFaces`, `Subdivide`, `SetFaceRegion`.
  5. Negative: `cad.sheet_fold_sim` với `partId: 999` trả `ERR_SM_PART_NOT_FOUND`; `surface.subd_cage_edit` với `vertexIdx` ngoài biên trả lỗi sạch không làm hỏng cage.
- [x] **Step 0.2 (GREEN — Implement C++):** Tạo `WorkspaceSheetMetalWebExtOps.{h,cpp}`, `WorkspaceSurfaceInteractiveOps.{h,cpp}`, `SandboxRpcWebP4Bridge.{h,cpp}`; nối hook vào `WorkspaceSheetMetalDomainOps.cpp`, `WorkspaceSurfaceWave2Ops.cpp`, `SandboxRpcEngine.cpp`, `SandboxRpcSheetMetalTools.cpp`, `SandboxRpcSurfaceWave2Tools.cpp`, `CMakeLists.txt`.
- [x] **Step 0.3 (Build & Verify Native x64):**
  ```powershell
  & "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release --target TubeCAD.Workspace test_web_p4_interactive_bridge -j 4
  & "C:/Program Files/CMake/bin/ctest.exe" --test-dir out/vscode-build -C Release --output-on-failure -R "WebP4InteractiveBridge|SheetMetal|Surface|ArchitectureGuardrailsTest"
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1
  ```
- [x] **Step 0.4 (Rebuild WASM & Verify Ceiling + Node Symmetry):**
  ```powershell
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/wasm-build/Build-WasmSdk.ps1 -Step W1-4 -ForceRebuild
  ```
  Kiểm tra bắt buộc: `(Get-Item out/wasm-sdk/dist/tubecad_kernel.wasm.br).Length -le 6904889`. Viết & chạy `apps/web-lite/tests/unit/W4T0_InteractiveWasmBridge.test.ts` qua Vitest (`PATH` gồm `out/wasm-sdk/toolchain/node`). Lưu log tại `debug_output/web-p4/s0/` và **DỪNG tại `PAUSE #0`**.

---

### Chặng `W4-S1` — Interactive Sheet Metal Web UI (`PAUSE #1` — COMPLETE 2026-12-07, `DEC-SC-051`)

- [x] **Step 1.1 (Protocol & Store):** Tạo `DomainExtensionTypes.ts` (re-export từ `KernelTypes.ts`), `DomainUiState.ts` gắn trên `WorkspaceStore.domainUi`, mở rộng `WorkflowTabId` 7 tab & `InteractionMode` trong `InteractionStateMachine.ts`.
- [x] **Step 1.2 (Sheet Metal Tools & 7-Tab Ribbon):** Tạo `SheetMetalTools.ts`, `RibbonSheetAndSurfaceSpecs.ts` (hỗ trợ flyout dropdown tự đóng khi click ngoài/Esc), cập nhật `TopWorkflowRibbon.ts` & `src/ui/styles/sheet-and-surface.css`.
- [x] **Step 1.3 (Cards, Browser, Bend Table Drawer & Fold Sim Bar):** Tạo `DomainSheetMetalCardBody.ts`, `DomainSheetMetalAdvCards.ts`, `BrowserDomainSections.ts`, `SheetMetalBendTableDrawer.ts` (inline `edit_bend`, 4-rule DFM + click-to-focus, `Bend_Tables.csv`, `5-Layer DXF`), `SheetMetalFoldSimBar.ts` (slider `0–100%`, `Flat/Play/Folded`, `Gooseneck/Straight` punch advisory, khôi phục TCMS sạch khi đóng). Nối vào `DomainCommandCardBody.ts`, `LeftSceneBrowser.ts`, `AppShell5Zone.ts`.
- [x] **Step 1.4 (TDD Unit + Real Chromium WebGL2 E2E):**
  - Viết `apps/web-lite/tests/unit/W4T1_SheetMetalWebUi.test.ts` kiểm tra payload dựng từ `SheetMetalTools` + biểu thức đơn vị + `FoldSim` state transitions.
  - Viết `apps/web-lite/tests/e2e/w4_t1_sheet_metal_ui.spec.ts`: bấm Tab `5. Sheet Metal` $\rightarrow$ tạo `Base Flange` + `Edge Flange` + `Hem` + `Laser Etch` hoàn toàn bằng thao tác click UI $\rightarrow$ mở `Bend Table & DFM` chỉnh `K-Factor` inline $\rightarrow$ mở `Fold Sim` kéo `0% -> 50% -> 100%` xác minh `bboxHeightZ` thay đổi thật & `undoDepth` bất biến $\rightarrow$ thử `Convert Solid` trên 1 khối hộp `B1` $\rightarrow$ bấm `Export 5-Layer DXF` kiểm tra đủ 5 layer `CUT_OUTER/CUT_INNER/BEND_UP/BEND_DOWN/ETCH` $\rightarrow$ kiểm tra cả `Photo Booth` & `Dark Sky`, `0` console errors.
  - Lưu log tại `debug_output/web-p4/s1/` và **DỪNG tại `PAUSE #1`**.

---

### Chặng `W4-S2` — Surface WebGL2 Viewport, Sub-D Triad Gizmo, Shaders & Inspection Strip (`PAUSE #2` — COMPLETE 2026-12-08, `DEC-SC-052`)

- [x] **Step 2.1 (WebGL2 GLSL Shaders):** Tạo `SurfaceInspectionShaders.ts` với `ZebraShaderMaterial` (`H/V`, mật độ sọc), `DraftShaderMaterial` (hướng rút khuôn + ngưỡng góc), và `buildHeatmapVertexColors` (5-stop LUT ánh xạ `vertexDeviationsMm`). Đảm bảo khởi tạo singleton 1 lần và `dispose()` sạch (`0` GPU leak).
- [x] **Step 2.2 (Sub-D Cage Overlay & Triad Gizmo):** Tạo `SubDCageOverlay.ts` (vẽ quad cage, crease `#A855F7`, pins, EV stars, Box-Mode shaded cage, cung cấp `pickCageElement()` chuẩn Tier 2/3/4 cho `SelectionArbitrator`) và `SubDTriadGizmo.ts` (3 mũi tên `X/Y/Z` + 3 mặt phẳng `XY/YZ/XZ` + ô nhập số `ΔX/ΔY/ΔZ mm`, kéo mượt `60 FPS` trên buffer cục bộ và commit 1 `CadTransaction` `surface.subd_cage_edit` khi nhả chuột/`Enter`).
- [x] **Step 2.3 (Inspection Strip & Mutual Exclusion):** Tạo `SurfaceInspectionStrip.ts` (`Smooth [Tab]`, `Heatmap [H]` + `heatmap-lut-legend`, `Zebra [Z]`, `Topo [T]`, `Draft`, `Keep-Out`, `LOD L0/L1/L2` + soft warn badge) và `BottomOverlayCoordinator.ts` khóa ưu tiên `CopilotGhostBanner > SheetMetalFoldSimBar > SurfaceInspectionStrip` (`0 px²` overlap). Nối phím tắt `[Tab]` (khi đang ở `SurfaceSubD`/`SubDEditMode` và không có AI Ghost), `[H]`, `[Z]`, `[T]` và `Esc` 7 nấc trong `AppShell5Zone.ts`.
- [x] **Step 2.4 (TDD Unit + Real WebGL2 E2E + `w2_t6` Regression):**
  - Viết `apps/web-lite/tests/unit/W4T2_SubDTriadAndShaders.test.ts` (kiểm tra LUT Heatmap, ray-plane drag math của Triad, `BottomOverlayCoordinator` mutual exclusion, EV star detection).
  - Viết `apps/web-lite/tests/e2e/w4_t2_surface_triad_and_shaders.spec.ts`: tạo `SubDFairing`, vào `Edit Cage`, chọn đỉnh cage bằng chuột, kéo Triad hoặc nhập `ΔZ = +15 mm` $\rightarrow$ xác minh đỉnh dịch chuyển thực + `Ctrl+Z` khôi phục `stateHash` $\rightarrow$ chuyển qua đủ 5 chế độ `Smooth / Heatmap (+LUT legend) / Zebra / Topo / Draft` $\rightarrow$ chứng minh Mutual Exclusion giữa `SurfaceInspectionStrip`, `SheetMetalFoldSimBar` và `CopilotGhostBanner` (`0 px²` overlap) $\rightarrow$ chạy hồi quy `w2_t6_igpu_perf_and_zero_leak.spec.ts` chứng minh `0` idle draw calls & `|Δgeo| <= 2`.
  - Lưu log tại `debug_output/web-p4/s2/` và **DỪNG tại `PAUSE #2`**.

---

### Chặng `W4-S3` — Surface / Sub-D Wave 1 + Wave 2 Interactive Cards & Workflows (`PAUSE #3` — COMPLETE 2026-12-08, `DEC-SC-053`)

- [x] **Step 3.1 (Tools & Cards Wave 1–2):** Tạo `SurfaceSubDTools.ts`, `SurfaceWave2Tools.ts`, `SurfaceCardHelpers.ts`, `DomainSurfaceWave1Cards.ts`, `DomainSurfaceWave1AdvCards.ts`, `DomainSurfaceWave2Cards.ts`, `DomainSurfaceWave2AdvCards.ts`, `DomainSurfacePowerShellCard.ts`, `SubDCageQuickOpsBar.ts` (Primitive/Loft/OffsetWrap, Smart Scan ROI, Auto-Quad Wrap, Crease, Symmetry, Flatten Pad, Keep-Out + Wheel Arch + Auto Push-Out, Shrink Wrap + Multi-Res LOD L0/L1/L2 + soft warning `>500q` / `>2,000q`, Overbuild & Trim, Split Panels, Fairing Boss, Torus, Cone `pureQuadCap`, Draw on Plane, Align Geom, Deform/Quadize, Diagnostic Thicken + Power Shell 5.0 Variable-t/OpenFaces/Auto-Relief, Dimensions, G2 Match, Extract 3D Curve + nút 1-click **`〰 Sweep Along Curve`**, Export STEP Q3 + `0` 6-pole badge, Edit Cage Quick Ops + L0 guard).
- [x] **Step 3.2 (Browser Keep-Out Toggle, Tab 7 STEP Q3 & `[S]` Command Search):** Hoàn thiện `BrowserDomainSections.ts` (`Surface Bodies & 3D Curves` + `quadCount`/`Shell` + double-click `Edit Cage` + nút `〰` trên `CURVE3D_*` + công tắc `Keep-Out Overlay`), định tuyến Tab 7 `tool-export-step` sang STEP Q3 khi chọn Surface/Shell, và bổ sung toàn bộ lệnh Sheet Metal + Surface Wave 1–2 vào `ShortcutCommandCatalog.ts` / `ShortcutSearchModal.ts` (`[S]` Search).
- [x] **Step 3.3 (TDD Unit + Real WebGL2 E2E):**
  - Viết `apps/web-lite/tests/unit/W4T3_SurfaceWave12Cards.test.ts` (kiểm tra build `CadTransaction` cho đủ `28` ops + `9` RPCs + ngưỡng cảnh báo mềm LOD `500q / 2,000q` + guard `L0` + `openSweepAlong3DCurve` + pipeline WASM thật).
  - Viết `apps/web-lite/tests/e2e/w4_t3_surface_wave12_workflows.spec.ts`: thao tác UI tạo `SubD Torus` & `CurvedPatch` $\rightarrow$ bật `Live Symmetry` + `Crease` $\rightarrow$ `Edit Cage` quick op (`Pin` + `Region #1`) $\rightarrow$ mở `Shrink Wrap & LOD` chuyển `L0 -> L1 -> L2` (xác minh cảnh báo mềm khi vượt ngưỡng & guard `L0`) $\rightarrow$ mở `Power Shell 5.0` gán Variable-t + pierced face $\rightarrow$ chạy `Dimensions` (`<= 0.015 mm`) $\rightarrow$ chạy `Extract 3D Curve` $\rightarrow$ bấm **`〰 Sweep Along Curve`** sinh ống dọc đường cong $\rightarrow$ bấm `Export STEP Q3` xác minh file STEP tải về hợp lệ & `0` 6-pole knot $\rightarrow$ kiểm tra nút Keep-Out toggle trong `LeftSceneBrowser`, Tab 7 STEP Q3 & `[S]` search.
  - Lưu log & 6 PNG tại `debug_output/web-p4/s3/` (`17/17` Vitest `67/67`, `21/21` Playwright `17/17` specs gồm `w4_t3` & `w4_t3b`, active gzip `318.49 KiB`, sau Independent Skeptical Review Hardening) và **DỪNG tại `PAUSE #3`**.

---

### Chặng `W4-S4` — Live AI Co-Pilot UX & BYOK Provider Hardening (`PAUSE #4` — COMPLETE 2026-12-08, `DEC-SC-054`)

- [x] **Step 4.1 (Live Context Sync, Quick Chips & Wave 2 Self-Measure Panel):**
  - Cập nhật `CopilotTypes.ts`, `BrowserCopilotOrchestrator.ts` (trả kèm `measureObservations` + `WEBLITE_EXTRA_SELF_MEASURE_TOOLS` cho `cad.surface_get_cage` giữ nguyên 12-tool `W3T7` lockstep), `CopilotController.ts`, tách `CopilotContextBuilder.ts` (nhúng `SheetMetal`/`SurfaceSubD`/`SubD3DCurve`/`SubDEditMode` + active LOD vào context & `copilot-context-chip` + gọi `dismissGhostOnUserAction()` từ mọi hành động SheetMetal/Surface/FoldSim/SubDEdit/Triad).
  - Tạo `CopilotSelfMeasurePanel.ts` hiển thị đẹp kết quả từ vòng Self-Measure + 6 nút 1-click đo sống (`LOD Info`, `Dim Check`, `3D Curve Info`, `Power Shell Check`, `Sheet DFM`, `Bend Table`), mở được Inspector cả trước khi gửi AI prompt.
  - Cập nhật `CopilotCtrlKPalette.ts` (chip ngữ cảnh mở rộng, 4 quick chips SM/SF Wave 1–2, kích thước thích ứng `0 px²` overlap cạnh `FloatingCommandCard` ở `1366×768` & `1024×640`) & `MockDeterministicProvider.ts` (hỗ trợ offline cả 4 quick chips mới vượt C++ `VerifierLoop` trên WASM thật).
- [x] **Step 4.2 (BYOK Connection Probe & Zero-Secret-Leak Hardening):**
  - Tạo `ByokConnectionProbe.ts` và thêm nút **`🔌 Test Connection`** vào `CopilotVaultSettingsDrawer.ts` (kiểm tra kết nối + CORS + xác thực cho đủ 4 provider `Gemini/OpenAI/Anthropic/Ollama`, `0` key trên URL, hủy probe cũ khi đổi provider/đóng drawer, luôn bọc qua `redactApiKey()`).
- [x] **Step 4.3 (TDD Loopback 4-Provider + Opt-in Live Smoke + E2E):**
  - Viết `apps/web-lite/tests/unit/W4T4_ByokLoopbackAndCopilotUx.test.ts`:
    - *Bắt buộc luôn chạy (offline loopback HTTP server):* kiểm chứng đủ 4 adapter (`Gemini`, `OpenAI`, `Anthropic`, `Ollama`) về header chuẩn, `0` key trên URL query, `429` retry, giải mã `tool_calls` Wave 2 (`cad.surface_lod_info`, `cad.surface_power_shell_check`, `cad.surface_curve3d_info`, `cad.surface_dimension_check`, `cad.surface_get_cage`), `ByokConnectionProbe`, `redactApiKey` trên mọi lỗi, và 4 preset `MockDeterministicProvider` qua C++ `VerifierLoop` trên WASM thật (`w3_t9`-parity).
    - *Opt-in Live Smoke:* chỉ chạy khi `process.env.TUBECAD_LIVE_BYOK_SMOKE === '1'`, không in bất kỳ ký tự key nào.
  - Viết `apps/web-lite/tests/e2e/w4_t4_copilot_sm_sf_ux.spec.ts`: bấm chip `+ Sheet U-Channel + Etch` & `+ Wave 2 PowerShell + 3D Curve Sweep` trong `Ctrl+K` $\rightarrow$ kiểm tra 3D Ghost Staging + tự ẩn `SurfaceInspectionStrip` + `copilot-context-chip` động $\rightarrow$ bấm lệnh Surface/Sheet thủ công xác minh `dismissGhostOnUserAction()` xóa sạch Ghost $\rightarrow$ mở Inspector kiểm tra đủ 6 nút Self-Measure trả số liệu sống từ WASM + `[AI]` loopback observation $\rightarrow$ kiểm tra `🔌 Test Connection` với mock loopback server (`200 OK` & `401` có key giả trong body, `0` rò rỉ key vào DOM/console/storage/URL) $\rightarrow$ kiểm tra `0 px²` overlap `Ctrl+K` + `FloatingCommandCard` ở `1366×768` & `1024×640` cả 2 theme.
  - Lưu log & 8 PNG tại `debug_output/web-p4/s4/` (`19/19` Vitest `75 passed | 1 opt-in skipped`, `23/23` Playwright `19/19` specs gồm `w4_t4` & `w4_t4b`, active gzip `327.58 KiB <= 350 KiB`, `22/22` `.ts <= 449 L`, sau Independent Skeptical Review Hardening) và **DỪNG tại `PAUSE #4`**.

---

### Chặng `W4-S5` — Cold Visual Audit (`1366×768` & `1024×640`, 2 Theme), Zero-Overlap, Perf/PWA & Final Sign-Off Gate (`COMPLETE & SIGNED-OFF 2026-12-08, DEC-SC-055`)

- [x] **Step 5.1 (Zero-Overlap Polish, Automated Visual Audit, Independent Hardening & Live PNG Inspection):**
  - Ẩn `adaptive-mini-bar` (`ViewportHudAndMiniBar.ts` `419 L`, `ViewportOverlayPositioner.ts` `237 L`, `DomainUiState.ts` `134 L`, `CopilotCtrlKPalette.ts` `380 L`, `sheet-and-surface.css`) khi `Ctrl+K Palette`, `Bend Table Drawer`, `Fold Sim Bar`, `CopilotGhostBanner`, `popup-26-views`, `select-other-popover` hoặc `d-confirm-pill` mở; định vị obstacle-aware cho đủ 4 popover nổi (`adaptive-mini-bar`, `popup-26-views`, `select-other-popover`, `d-confirm-pill`) kèm reset `left/top` trước đo `offsetWidth/offsetHeight` chống đè `ViewCube`/`CommandCard`/`SubDTriad`/`HeatmapLUT`/`InspectionStrip`; nối `activateTool` cho `scan.crop_box` & auto-exit `SubDEditMode` khi mở `FloatingCommandCard` (`DomainCommandCardBody.ts` `392 L`, `FloatingCommandCard.ts` `437 L`).
  - Viết & chạy `apps/web-lite/tests/e2e/w4_t5_visual_audit_overlap_and_pwa.spec.ts` (`434 L`) + `w4_t5b_overlap_popovers_and_contrast.spec.ts` (`243 L`) + `tests/unit/W4T5_ViewportOverlayPositioner.test.ts` (`130 L`) chụp đủ **`12/12` ảnh PNG đối chứng** tại `debug_output/web-p4/live/`:
    1. `01_sheet_ribbon_and_flange_photobooth_1366.png`
    2. `02_sheet_bend_table_and_dfm_darksky_1366.png`
    3. `03_sheet_fold_sim_50pct_photobooth_1366.png`
    4. `04_surface_ribbon_and_triad_edit_cage_photobooth_1366.png`
    5. `05_surface_zebra_shader_darksky_1366.png`
    6. `06_surface_heatmap_lut_legend_photobooth_1366.png`
    7. `07_surface_draft_and_topo_ev_darksky_1366.png`
    8. `08_surface_wave2_powershell_and_curve3d_1366.png`
    9. `09_copilot_ctrlk_wave2_self_measure_darksky_1366.png`
    10. `10_copilot_ghost_mutual_exclusion_1366.png`
    11. `11_responsive_card_plus_ctrlk_1024x640_light.png`
    12. `12_responsive_inspection_strip_1024x640_dark.png`
  - Gọi `assertZeroOverlayOverlap(page)` (gồm `adaptive-mini-bar` + đủ 14 overlay khác) khẳng định **`overlapAreaPx2 === 0`** và **`0` viewport clipping** trên mọi trạng thái chụp, xác minh Mutual Exclusion `CopilotGhostBanner > FoldSimBar > SurfaceInspectionStrip`, `0` idle draw calls & `0` console/page errors.
  - **Đã soi trực quan `12/12` ảnh PNG bằng `read_file` (2 vòng: trước & sau Independent Skeptical Review Hardening)**, vá tận gốc tổng cộng 6 điểm thẩm mỹ & chống đè: (1) `.tc-header-bar` 1 dòng ở `1024×640`; (2) nền nút/row active `#0284c7` trên `Dark Sky`; (3) căn lề trái checkbox trong `FloatingCommandCard`; (4) tăng tương phản thẻ `.tc-tag-dof`/`.tc-tag-ok`/`.tc-tag-warn`/`.tc-tag-err` trên `Dark Sky` từ `~2.05:1` lên `> 8:1`; (5) thay emoji vỡ chữ `🪞`/`🫧` bằng `⇆`/`◎` (`RibbonSheetAndSurfaceSpecs.ts`, `ShortcutCommandCatalog.ts`, `TopWorkflowRibbon.ts`); (6) thu gọn `.tc-top-hud` & `.tc-viewcube-box` dưới `@media (max-width: 1120px)` xóa bỏ `103 px` cắt chữ `Persp | Nav: SW` ở `1024×640`. Sau lần sửa cuối đã rebuild, chụp lại và soi tươi `12/12` PNG đạt chuẩn.
- [x] **Step 5.2 (Full 4 Sign-Off Gates Sau Lần Sửa Cuối — `debug_output/web-p4/signoff/`):**
  1. **Gate 1 (C++ Guardrails & WASM Ceiling — `gate1-guardrails-and-wasm.log`):** `check_guardrails.ps1` **PASS (`0` violations / `1,159` C++ files, `32` ratchets, `0` legacy VTK, 7 file khóa/trần `380/543/539/220/545/550/550`, `FeatureRegistry == 17`, `availableFusionIconNames == 19`)**; `tubecad_kernel.wasm.br = 6,883,063 B <= 6,904,889 B` (dư `21,826 B`) & đồng bộ `SHA-256 = 76FF1989DF68DF31A3701D1D4FD711218A67B5C6C6040680A3C7CEA2CD764AAD` với `apps/web-lite/dist/wasm/tubecad_kernel.wasm`.
  2. **Gate 2 (FULL Release CTest — `gate2-ctest-release.log`):** **`165/165` PASS (`1,671.44 s`, EXIT `0`, `0` dòng C++/CMake đổi sau chạy)** gồm `WebP4InteractiveBridgeTest` (`#164`) & `ArchitectureGuardrailsTest` (`#165`); tái kiểm độc lập ghi nhận trung thực lỗi C++ nền `SubDTopoExtrudeAndLoop.cpp:194` (uninitialized `Eigen::Vector3d` gây flaky `W4-S0.4f` `4/6` lần lặp trên native x64, tách làm C++ follow-up ưu tiên #1 trong `DEC-SC-055` do ràng buộc `0` C++ trong `W4-S5`).
  3. **Gate 3 (Web Lite Full Verification — `gate3a..3d-*.log`):** `npm.cmd run typecheck` EXIT `0`; `npm.cmd run build` EXIT `0` (`4.41 s`); kiểm kê `141` file `.ts`: `100%` file `.ts` Web-P4 `<= 450 L` (`0` sửa `SolidFeatureTools.ts`/`W3T5`/`W3T6`/`package.json`); active referenced bundle gzip = **`329.47 KiB`** (`337,374 B <= 380 KiB` target `<= 420 KiB` hard cap); **FULL Vitest `20/20` files PASS (`79 passed | 1 opt-in live smoke skipped / 80`, `241.02 s`)**; **FULL Playwright Chromium WebGL2 `25/25` tests (`21/21` specs) PASS (`9.7 m`, `0` console/page errors)** gồm `w2_t5` Offline PWA/OPFS + `w2_t6` `0` idle draw calls & `|Δgeo| <= 2` + `w3_t4..t9` + `w4_t1..t5b`.
  4. **Gate 4 (Checkpoint Sync):** Đồng bộ **`APPROVED & COMPLETED (SIGNED-OFF)`** vào [SPEC_WEB_P4.md](../../../web-lite/SPEC_WEB_P4.md), [MASTER_ROADMAP_WEB_LITE.md](../../../web-lite/MASTER_ROADMAP_WEB_LITE.md), kế hoạch này, [UPGRADE_STATUS.md](../UPGRADE_STATUS.md) (`149 <= 150` dòng), [DECISIONS.md](../DECISIONS.md) (`DEC-SC-055` kèm 2 follow-up C++ nền tách biệt từ `W4-S3`), và [WORK_LOG.md](../WORK_LOG.md).

---

## 5. Bộ Prompt `/boost` Sẵn Sàng Thực Thi Theo Từng Chặng

> Sau khi bạn phê duyệt kế hoạch này, chỉ cần copy-paste từng prompt dưới đây theo thứ tự `W4-S0` $\rightarrow$ `W4-S5` (nên chạy `/compact` giữa các chặng nặng hoặc mở thread mới cho chặng lớn).

### Prompt 1 — Chặng `W4-S0` (C++ Layer 2 Interactive Micro-Bridge + WASM Rebuild & `PAUSE #0`)
```text
/boost Triển khai Chặng W4-S0 (C++ Layer 2 Interactive Micro-Bridge & Cổng PAUSE #0) theo kế hoạch đã duyệt tại `docs/upgrades/mini-cad/plans/2026-12-08-web-p4-surface-sheetmetal-copilot-plan.md` và `docs/web-lite/SPEC_WEB_P4.md`.

Ràng buộc bắt buộc:
- Tuân thủ nghiêm ngặt `tubecad-architecture-guard`, `tubecad-feature-slice`, `test-driven-development`, `industrial-domain-safety`, `verification-before-completion`.
- 0% thay đổi Layer 1, 0% thay đổi Layer 2 hình học (`Model`, `SheetMetalCore`, `SurfaceBRep`, `TubeCore`), 0% thay đổi Desktop Layer 3–4; KHÔNG đụng 7 file khóa/trần (`380/543/539/220/545/550/550`), KHÔNG tăng `32` ratchets, giữ `FeatureRegistry == 17`.
- KHÔNG xóa file, KHÔNG `git reset/clean/commit/push`, bảo toàn `approved/` & `sources/`.

Phạm vi W4-S0 (`libs/TubeCAD.Workspace/` ONLY):
1. Tạo `WorkspaceSheetMetalWebExtOps.{h,cpp}`: thêm `sheet.convert_solid` (`BendGraphUnfolder::convertSolidToSheetMetal`) và mở rộng `sheet.unfold_step` hỗ trợ RAM (`bodyId` / `stepBase64` qua `StepHardwareImporter::importStepBytes` + `BendGraphUnfolder::recognizeAndUnfoldShape`, 0 file đĩa).
2. Tạo `WorkspaceSurfaceInteractiveOps.{h,cpp}`: thêm `surface.subd_cage_edit` (`MoveVertices` hỗ trợ `L0/L1/L2` Darboux, `PinVertices`, `UnpinVertices`, `ExtrudeFaces`, `Subdivide`, `DeleteFaces`, `SetFaceRegion`).
3. Tạo `SandboxRpcWebP4Bridge.{h,cpp}`: thêm 2 RPC đọc không biến đổi Undo: `cad.sheet_fold_sim` (`FoldSimulationEngine::simulateGlobalProgress` + `checkSequentialPunchCollisions` + optional `returnSceneTcms`) và `cad.surface_get_cage` (evaluated cage `vertices/faces/edgeCreases/pinnedVertices/faceRegions` + optional `includeDeviationMap` per-vertex signed deviation mm).
4. Nối hook gọn vào `WorkspaceSheetMetalDomainOps.cpp`, `WorkspaceSurfaceWave2Ops.cpp`, `SandboxRpcEngine.cpp`, `SandboxRpcSheetMetalTools.cpp`, `SandboxRpcSurfaceWave2Tools.cpp`, `CMakeLists.txt` (mọi `.h <= 220`, `.cpp <= 550`).
5. Viết TDD `tests/Unit/test_web_p4_interactive_bridge.cpp` (`WebP4InteractiveBridgeTest`) + `apps/web-lite/tests/unit/W4T0_InteractiveWasmBridge.test.ts`.
6. Build Release x64 + chạy CTest (`WebP4InteractiveBridge|SheetMetal|Surface|ArchitectureGuardrailsTest`) + `check_guardrails.ps1` (`0` violations) + rebuild WASM `Build-WasmSdk.ps1 -Step W1-4 -ForceRebuild` xác minh `.wasm.br <= 6,904,889 B` + chạy Vitest `W4T0`. Lưu log tại `debug_output/web-p4/s0/`, cập nhật checkpoint và DỪNG tại `PAUSE #0`.
```

### Prompt 2 — Chặng `W4-S1` (Interactive Sheet Metal Web UI & `PAUSE #1`)
```text
/boost Nghiệm thu PAUSE #0 và triển khai Chặng W4-S1 (Interactive Sheet Metal Web UI — 7-Tab Ribbon, 17 Sheet Metal Cards, Bend Table & DFM Drawer, Fold Simulation 0–100% Bar, 5-Layer DXF — Cổng PAUSE #1) theo `docs/upgrades/mini-cad/plans/2026-12-08-web-p4-surface-sheetmetal-copilot-plan.md` và `docs/web-lite/SPEC_WEB_P4.md`.

Ràng buộc:
- Thuần TypeScript/CSS trong `apps/web-lite/` (`0` dòng sửa C++, `0` gói npm mới, mọi file `.ts <= 450` dòng, `strict: true`, Dual-Theme `Photo Booth` & `Dark Sky`, giữ nguyên `data-testid` cũ như `tree-body-SM1`).
- KHÔNG xóa file, KHÔNG `git reset/clean/commit/push`.

Phạm vi W4-S1:
1. Tạo `DomainExtensionTypes.ts`, `DomainUiState.ts`; mở rộng `WorkflowTabId` 7 tab (`SheetMetal`, `SurfaceSubD`) & `InteractionMode` (`SubDEditMode`) trong `InteractionStateMachine.ts`; gắn `domainUi` lên `WorkspaceStore.ts`.
2. Tạo `SheetMetalTools.ts`, `RibbonSheetAndSurfaceSpecs.ts` (kèm flyout dropdown tự đóng), `DomainSheetMetalCardBody.ts`, `DomainSheetMetalAdvCards.ts`, `BrowserDomainSections.ts`, `SheetMetalBendTableDrawer.ts` (inline `sheet.edit_bend`, 4-rule DFM + click-to-focus, `Bend_Tables.csv`, `5-Layer DXF`), `SheetMetalFoldSimBar.ts` (`0–100%` slider, `Flat/Play/Folded`, `Gooseneck/Straight` punch advisory, khôi phục TCMS sạch không chạm Undo), và `src/ui/styles/sheet-and-surface.css`.
3. Nối vào `TopWorkflowRibbon.ts`, `DomainCommandCardBody.ts`, `LeftSceneBrowser.ts`, `AppShell5Zone.ts`, `main.ts`.
4. Viết & chạy `tests/unit/W4T1_SheetMetalWebUi.test.ts` + Playwright E2E `tests/e2e/w4_t1_sheet_metal_ui.spec.ts` (cả `Photo Booth` & `Dark Sky`, `0` console errors) cùng hồi quy `w3_t7_sheet_metal_wasm.spec.ts`, `npm run typecheck`, `npm run build`. Lưu log tại `debug_output/web-p4/s1/` và DỪNG tại `PAUSE #1`.
```

### Prompt 3 — Chặng `W4-S2` (Surface WebGL2 Viewport, Sub-D Triad Gizmo, Shaders & Inspection Strip — `PAUSE #2`)
```text
/boost Nghiệm thu PAUSE #1 và triển khai Chặng W4-S2 (Surface WebGL2 Viewport, Sub-D Triad Gizmo, GLSL Shaders & SurfaceInspectionStrip — Cổng PAUSE #2) theo `docs/upgrades/mini-cad/plans/2026-12-08-web-p4-surface-sheetmetal-copilot-plan.md` và `docs/web-lite/SPEC_WEB_P4.md`.

Ràng buộc:
- Thuần TypeScript/Three.js/GLSL trong `apps/web-lite/` (`0` dòng sửa C++, `0` gói npm mới, mọi `.ts <= 450` dòng).
- Giữ cứng bất biến `w2_t6`: `0` idle draw calls (0 rAF loop chạy nền), `|Δgeometries| <= 2` (singleton ShaderMaterial + `disposeObject3DTree`), `0 px²` overlap & Mutual Exclusion `CopilotGhostBanner > SheetMetalFoldSimBar > SurfaceInspectionStrip`.
- KHÔNG xóa file, KHÔNG `git reset/clean/commit/push`.

Phạm vi W4-S2:
1. Tạo `src/viewport/SurfaceInspectionShaders.ts`: GLSL `ZebraShaderMaterial` (`H/V`), `DraftShaderMaterial` (`pullDir`, `minDraftDeg`), và `Heatmap` 5-stop LUT mapper + `dispose()`.
2. Tạo `src/viewport/SubDCageOverlay.ts` (hiển thị quad cage, creases `#A855F7`, pins, EV stars `valence != 4`, Box-Mode cage, pick V/E/F chuẩn Tier 2–4 cho `SelectionArbitrator`) và `src/viewport/SubDTriadGizmo.ts` (3 trục X/Y/Z + 3 mặt phẳng + ô nhập `ΔX/ΔY/ΔZ mm`, kéo mượt `60 FPS` cục bộ và commit 1 `CadTransaction` `surface.subd_cage_edit`).
3. Tạo `src/ui/SurfaceInspectionStrip.ts` (`Smooth [Tab]`, `Heatmap [H]` + LUT legend, `Zebra [Z]`, `Topo [T]`, `Draft`, `Keep-Out`, `LOD L0/L1/L2` + soft warn) và `src/ui/BottomOverlayCoordinator.ts`; nối `TcmsMeshBuilder.ts`, `ThreeSceneManager.ts`, `SelectionArbitrator.ts`, `AppShell5Zone.ts` (phím `[Tab]/[H]/[Z]/[T]` + `Esc` 7 nấc).
4. Viết & chạy `tests/unit/W4T2_SubDTriadAndShaders.test.ts`, Playwright `tests/e2e/w4_t2_surface_triad_and_shaders.spec.ts` và hồi quy `w2_t6_igpu_perf_and_zero_leak.spec.ts` (`0` console errors, `0` idle draw calls, `|Δgeo| <= 2`). Lưu log tại `debug_output/web-p4/s2/` và DỪNG tại `PAUSE #2`.
```

### Prompt 4 — Chặng `W4-S3` (Surface / Sub-D Wave 1 + Wave 2 Interactive Cards & Workflows — `PAUSE #3`)
```text
/boost Nghiệm thu PAUSE #2 và triển khai Chặng W4-S3 (Surface / Sub-D Wave 1 + Wave 2 Interactive Cards, 3D Curve -> Sweep, Browser Keep-Out Toggle & `[S]` Search — Cổng PAUSE #3) theo `docs/upgrades/mini-cad/plans/2026-12-08-web-p4-surface-sheetmetal-copilot-plan.md` và `docs/web-lite/SPEC_WEB_P4.md`.

Ràng buộc:
- Thuần TypeScript trong `apps/web-lite/` (`0` dòng sửa C++, `0` gói npm mới, mọi `.ts <= 450` dòng, giữ `tree-body-B1`/`B2` `data-testid` nguyên vẹn).
- KHÔNG xóa file, KHÔNG `git reset/clean/commit/push`.

Phạm vi W4-S3:
1. Tạo `src/tools/SurfaceSubDTools.ts` (bọc đủ 27 ops `surface.*` + 8 RPC đọc `cad.surface_*` + `exportSurfaceStepDownload` Q3).
2. Tạo `src/ui/DomainSurfaceWave1Cards.ts` & `src/ui/DomainSurfaceWave2Cards.ts` phủ kín 100% lệnh Wave 1 + Wave 2: `Primitive/Loft/OffsetWrap`, `Torus/Cone/DrawOnPlane`, `Smart Scan ROI`, `Auto-Quad Wrap`, `Edit Cage` quick ops (`Pin/Extrude/Subdivide/Delete/Region`), `Crease`, `Live Symmetry`, `Align Geom`, `Deform/Quadize`, `Shrink Wrap + Multi-Res LOD L0/L1/L2` (kèm soft warning `>500q` / `>2,000q` L2), `Keep-Out + Wheel Arch + Auto Push-Out`, `Diagnostic Thicken / Power Shell 5.0` (Variable-t, Open Faces, Auto-Relief), `Sub-D Dimensions`, `G2 Match`, `Extract 3D Curve` + 1-click **`〰 Sweep Along Curve`**, `Flatten Pad`, `Overbuild & Trim`, `Split Panels + Gap`, `Fairing Boss`, `Export STEP Q3` (`0` 6-pole badge).
3. Hoàn thiện thư mục `Surface Bodies & 3D Curves` + công tắc `Keep-Out Overlay` trong `BrowserDomainSections.ts` và đăng ký đầy đủ lệnh Sheet Metal + Surface Wave 1–2 trong `ShortcutSearchModal.ts` (`[S]`).
4. Viết & chạy `tests/unit/W4T3_SurfaceWave12Cards.test.ts` + Playwright `tests/e2e/w4_t3_surface_wave12_workflows.spec.ts` + hồi quy `w3_t8`, `w3_t9` (`0` console errors), `npm run typecheck`, `npm run build`. Lưu log tại `debug_output/web-p4/s3/` và DỪNG tại `PAUSE #3`.
```

### Prompt 5 — Chặng `W4-S4` (Live AI Co-Pilot UX & BYOK Provider Hardening — `PAUSE #4`)
```text
/boost Nghiệm thu PAUSE #3 và triển khai Chặng W4-S4 (Live AI Co-Pilot UX cho Sheet Metal & Surface Wave 1–2 + BYOK Provider Hardening — Cổng PAUSE #4) theo `docs/upgrades/mini-cad/plans/2026-12-08-web-p4-surface-sheetmetal-copilot-plan.md` và `docs/web-lite/SPEC_WEB_P4.md`.

Ràng buộc:
- Thuần TypeScript trong `apps/web-lite/` (`0` dòng sửa C++, `0` gói npm mới, mọi `.ts <= 450` dòng).
- Bảo mật tuyệt đối Zero-Backend BYOK: KHÔNG in/ghi API key vào log/DOM/URL/storage chưa mã hóa; luôn đi qua `redactApiKey()`.
- KHÔNG xóa file, KHÔNG `git reset/clean/commit/push`.

Phạm vi W4-S4:
1. Đồng bộ ngữ cảnh sống (`SheetMetal`, `SurfaceSubD`, `SubD3DCurve`, active LOD `L0/L1/L2`, selected cage element) vào `CopilotController.ts`, `CopilotCtrlKPalette.ts`, `BrowserCopilotOrchestrator.ts` (trả `measureObservations` trong `ClosedLoopRunResult`), `CopilotTypes.ts`.
2. Thêm 4 Quick Prompt Chips cho Sheet Metal & Surface Wave 1–2 vào `CopilotCtrlKPalette.ts` + hỗ trợ tổng hợp offline trong `MockDeterministicProvider.ts`; bảo đảm `dismissGhostOnUserAction()` kích hoạt trên mọi lệnh Sheet Metal / Surface / FoldSim / SubDEditMode.
3. Tạo `src/ui/CopilotSelfMeasurePanel.ts` hiển thị kết quả đo + 6 nút 1-click chạy trực tiếp 4 công cụ Wave 2 Self-Measure (`LOD`, `Dimensions`, `3D Curve`, `Power Shell`) + `Sheet DFM` + `Bend Table`.
4. Tạo `src/copilot/ByokConnectionProbe.ts` + nút **`🔌 Test Connection`** trong `CopilotVaultSettingsDrawer.ts`.
5. Viết & chạy `tests/unit/W4T4_ByokLoopbackAndCopilotUx.test.ts` (test loopback cục bộ đủ 4 provider `Gemini/OpenAI/Anthropic/Ollama` + opt-in live smoke sau cờ `TUBECAD_LIVE_BYOK_SMOKE=1`) và Playwright `tests/e2e/w4_t4_copilot_sm_sf_ux.spec.ts` + hồi quy `w3_t4..t6`. Lưu log tại `debug_output/web-p4/s4/` và DỪNG tại `PAUSE #4`.
```

### Prompt 6 — Chặng `W4-S5` (Cold Visual Audit, Zero-Overlap, Perf/PWA & Final Web-P4 Sign-Off Gate)
```text
/boost Nghiệm thu PAUSE #4 và thực hiện chặng cuối W4-S5 (Cold Visual Audit 1366×768 & 1024×640 Dual-Theme, Zero-Overlap Proof, Perf/PWA & Final Web-P4 Sign-Off Gate) theo `docs/upgrades/mini-cad/plans/2026-12-08-web-p4-surface-sheetmetal-copilot-plan.md` và `docs/web-lite/SPEC_WEB_P4.md`.

Phạm vi W4-S5:
1. Viết & chạy `apps/web-lite/tests/e2e/w4_t5_visual_audit_overlap_and_pwa.spec.ts` chụp tối thiểu `12` ảnh PNG đối chứng tại `debug_output/web-p4/live/` ở cả `1366×768` & `1024×640`, cả `Photo Booth` & `Dark Sky`, khẳng định `overlapAreaPx2 === 0` giữa mọi overlay và `0` console/page errors.
2. Soi trực quan từng PNG bằng `read_file`, ghi nhận và vá tận gốc mọi khiếm khuyết tương phản/layout/shader nếu phát hiện.
3. Chạy trọn bộ 4 Cổng Sign-Off sau lần sửa cuối (lưu log tại `debug_output/web-p4/signoff/`):
   - Gate 1: `check_guardrails.ps1` (`0` violations, `32` ratchets, 7 file khóa/trần bất biến) + `.wasm.br <= 6,904,889 B`.
   - Gate 2: FULL Release CTest 100% PASS (`-j 4`).
   - Gate 3: `npm run typecheck`, `npm run build`, kiểm kê 100% file `.ts <= 450` dòng, đo gói gzip JS+CSS+SW `<= 380 KB` (trần cứng `<= 420 KB`), FULL Vitest 100% PASS, FULL Playwright E2E 100% PASS (gồm `w2_t5` Offline PWA/OPFS + `w2_t6` `0` idle draw calls & `|Δgeo| <= 2` + `w3_t4..t9` + `w4_t1..t5`).
   - Gate 4: Đồng bộ trạng thái vào `SPEC_WEB_P4.md`, `MASTER_ROADMAP_WEB_LITE.md`, `UPGRADE_STATUS.md` (`<= 150` dòng), `WORK_LOG.md`, `DECISIONS.md` (`DEC-SC-050+`).
4. KHÔNG xóa file, KHÔNG `git reset/clean/commit/push`.
```
