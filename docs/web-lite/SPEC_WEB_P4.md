# Đặc Tả Kỹ Thuật Đề Xuất: Chặng `Web-P4` — Giao Diện Tương Tác Three.js/WebGL2 cho `Sheet Metal`, `Surface / Sub-D (Wave 1 + Wave 2)` & `Live AI Co-Pilot UX`

- **Mã đặc tả:** `SPEC-WEB-P4-v1.0`
- **Ngày lập:** `2026-12-08`
- **Trạng thái:** **`APPROVED & COMPLETED (SIGNED-OFF — 2026-12-08; W4-S0..W4-S5 + C++ Hotfix 100% VERIFIED, DEC-SC-050..056)`**
- **Tài liệu cha & tiền đề đã nghiệm thu 100%:**
  - [MASTER_ROADMAP_WEB_LITE.md](./MASTER_ROADMAP_WEB_LITE.md) (`Web-P0..P3` VERIFIED)
  - [SPEC_WEB_P2.md](./SPEC_WEB_P2.md) · [SPEC_WEB_P3.md](./SPEC_WEB_P3.md)
  - [UPGRADE_STATUS.md](../upgrades/mini-cad/UPGRADE_STATUS.md) (`DEC-SC-049`: Surface / Sub-D Wave 1 + Wave 2 CLOSED / SIGNED-OFF; `164/164` CTest, `.wasm.br = 6,861,055 B <= 6,904,889 B`, `13/13` Vitest `47/47`, `14/14` Playwright E2E, `0` Guardrails / `1,153` file C++, `4/4` `inspire-surface` & `12/12` `inspire-solidworks` PASS)
  - [SPEC_SURFACE_SUBD_WAVE2.md](../upgrades/mini-cad/specs/SPEC_SURFACE_SUBD_WAVE2.md)
- **Ràng buộc kiến trúc, chất lượng & an toàn bất biến:**
  1. **Không viết lại toán CAD bằng JS/TS:** Toàn bộ toán học trải phẳng Kim loại tấm, mô phỏng chấn (`FoldSimulationEngine`), nhận diện STEP (`BendGraphUnfolder`), Sub-D Catmull-Clark/Darboux LOD/PowerShell/Dimensions/G2 Match (`SubDCore`/`SurfaceBRep`) chạy trong `tubecad_kernel.wasm` (C++17 Layer 1–2).
  2. **Giới hạn chạm C++ tối thiểu (`W4-S0`):** **`0` dòng thay đổi** ở Layer 1 (`Geometry`, `Scan`, `Solver`, `SubDCore`), **`0` dòng thay đổi** ở Layer 2 hình học (`Model`, `SheetMetalCore`, `SurfaceBRep`, `TubeCore`), **`0` dòng thay đổi** ở Desktop Layer 3–4 (`src/`, `TubeCAD.UI`, `*Tools`). Chỉ bổ sung 1 cầu nối RPC mỏng trong `libs/TubeCAD.Workspace/` (phơi 4 API bị thiếu cho tương tác WebGL2 thật), giữ cứng **`.wasm.br <= 6,904,889 B`** (hiện `6,861,055 B`, dư địa `42.81 KiB`; dự kiến `W4-S0` tăng `~+6..14 KiB`), **`0` vi phạm `check_guardrails.ps1`**, **`32` ratchets bất biến**, **`FeatureRegistry == 17`**, **`availableFusionIconNames == 19`**, và **`0` đụng 7 file khóa/trần** (`MainWindow.cpp == 380`, `FloatingCommandCard.cpp == 543`, `ModernShellWiring.cpp == 539`, `ModernShellHelpers.cpp == 220`, `SpatialCopilotController.cpp == 545`, `SurfaceWorkflowController.cpp == 550`, `VerifierLoop.cpp == 550`).
  3. **Quy chuẩn TypeScript (`apps/web-lite/`):** `strict: true`, `noUncheckedIndexedAccess: true`; **mọi file `.ts` `<= 450` dòng**; **`0` thêm gói npm mới** (giữ đúng `three` + `three-mesh-bvh`); Dual-Theme (`Photo Booth` & `Dark Sky`); **`0` idle draw calls** (`w2_t6`), **`|Δgeometries| <= 2`** qua vòng stress 50 lần chỉnh sửa (`0` GPU leak); **`0 px²` overlap** giữa mọi overlay ở `1366×768` & `1024×640`; **`0` console/page errors** trên toàn bộ Playwright E2E + Vitest; mục tiêu gói gzip JS+CSS+SW `<= 380 KB` (trần cứng `<= 420 KB`); bảo toàn `100%` Offline PWA (`sw.ts`, `0` COOP/COEP) & OPFS 2-slot ring (`OpfsProjectStore.ts`).
  4. **An toàn vận hành (`brand-global.md`):** KHÔNG xóa bất kỳ tệp nào, KHÔNG `git reset/clean/commit/push`, bảo toàn tuyệt đối `approved/` & `sources/`, KHÔNG in hay ghi API key/secret vào log, DOM, `.tcproj` hoặc URL.

---

## 1. Kiểm Toán Thực Nghiệm Hiện Trạng (`Empirical Audit` Trước `Web-P4`)

Khảo sát trực tiếp mã nguồn `libs/TubeCAD.Workspace/` và `apps/web-lite/src/` (`69` file TS/CSS, tất cả `.ts <= 433` dòng) cho thấy:

### 1.1. Phần Đã Có Sẵn Trong `tubecad_kernel.wasm` & `apps/web-lite/` (Tái Sử Dụng 100%)

| Thành phần | Bằng chứng mã nguồn thực tế | Trạng thái cho `Web-P4` |
|---|---|---|
| **16 Domain Ops Sheet Metal** | `WorkspaceSheetMetalDomainOps.cpp` (`sheet.set_rule`, `base_flange`, `edge_flange`, `miter_flange`, `hem`, `jog`, `sketched_bend`, `normal_cut`, `bend_notch`, `laser_etch`, `break_corner`, `closed_corner`, `welded_corner`, `corner_relief`, `tab_and_slot`, `edit_bend`, `unfold_step`, `export_dxf`) | Sẵn sàng gọi qua `workspace.stage_or_commit` |
| **Catalog & RPC đọc Sheet Metal** | `workspace.get_catalogs().sheetMetalRules`, `cad.sheet_bend_table` (`includeCsv: true`), `cad.sheet_dfm`, `cad.export_sheet_dxf` (`TCEX_DXF` / `dxfBase64`, đã có `exportSheetDxfDownload` ở `FileImportExport.ts:129`) | Sẵn sàng 100% |
| **27 Domain Ops Surface Wave 1 + Wave 2** | `WorkspaceSurfaceDomainOps.cpp` (8 ops), `WorkspaceSurfaceBRepOps.cpp` (8 ops), `WorkspaceSurfaceWave2Ops.cpp` (7 ops), `WorkspaceSurfaceWave2AdvOps.cpp` (4 ops) | Sẵn sàng gọi qua `workspace.stage_or_commit` |
| **8 RPC đọc Surface Wave 1 + Wave 2** | `cad.surface_keepout_check`, `cad.surface_deviation_map`, `cad.surface_thicken_check`, `cad.surface_export_step` (Q3 `allowSurfaceShells` + `0` 6-pole check), `cad.surface_lod_info`, `cad.surface_dimension_check`, `cad.surface_curve3d_info`, `cad.surface_power_shell_check` | Sẵn sàng 100% |
| **Giải mã & Dựng lớp Overlay `TCMS v1`** | `TcmsDecoder.ts` & `TcmsOverlayMeshBuilder.ts` đã dựng đủ 8 bucket `LineSegments2`: `solid`, `bend_up` (`#16a34a`), `bend_down` (`#f59e0b`), `etch` (`#c026d3`), `surf_crease` (`#a855f7`), `surf_keepout` (`#ef4444`), `surf_heatmap` (`#14b8a6`), `surf_3d_curve` (`#06b6d4`) | Sẵn sàng, chỉ bổ sung công tắc bật/tắt `surf_keepout` & shader mặt |
| **Trình biên dịch `TubeScript v3/v4/v5` & BYOK** | `TubeScriptSheetDsl.ts`, `TubeScriptSurfaceDsl.ts`, `TubeScriptSurfaceWave2Dsl.ts`, `BrowserCopilotOrchestrator.ts` (đủ `12` tool `READONLY_SELF_MEASURE_TOOLS`), `ByokKeyVault.ts`, `ByokProviders.ts`, `PromptConstants.ts` | Sẵn sàng, cần nâng cấp UI/UX `Ctrl+K`, Self-Measure panel & bộ test kết nối BYOK |

### 1.2. Đúng 4 Khoảng Trống RPC Thực Tế Cần Khép Kín Tại Bước `W4-S0` (Cầu Nối Mỏng Layer 2)

| # | Khoảng trống phát hiện từ mã nguồn | Lý do không thể làm thuần JS mà không phá bất biến | Hợp đồng cầu nối mỏng `W4-S0` (`libs/TubeCAD.Workspace/`) |
|---|---|---|---|
| **G1** | `FoldSimulationEngine` (`simulateGlobalProgress` + `checkSequentialPunchCollisions`) đã link sẵn trong `tubecad_kernel.wasm` nhưng chưa có RPC. | Không được viết lại động học uốn 3D Sheet Metal bằng JS; cần đọc đúng kết quả B-Rep & cảnh báo chày chấn (`Gooseneck`/`Straight`) từ C++. | Thêm RPC đọc không biến đổi Undo **`cad.sheet_fold_sim`**: nhận `{ partId?, progress01: 0..1, checkPunchCollision?: bool, punchType?: "Gooseneck"|"Straight", returnSceneTcms?: bool }`; trả `{ ok, partId, progress01, bboxHeightZMm, bendAnglesDeg, collisionReport?, hasBinaryAttachment }` kèm gói `TCMS` tạm của khung mô phỏng. |
| **G2** | `sheet.unfold_step` chỉ đọc đường dẫn ổ cứng `stepFilePath` (`ERR_WS_HOST_FS_DISABLED` trên WASM), và `BendGraphUnfolder::convertSolidToSheetMetal()` chưa phơi thành domain op. | Trình duyệt không có host FS để ghi file STEP tạm; kỹ sư cần chuyển trực tiếp `Solid Body B*` hoặc file `.step` kéo thả vào RAM sang `SheetMetalPart`. | Thêm **`sheet.convert_solid`** (`bodyId`, `thicknessMm`, `insideRadiusMm`, `fixedFaceIndex?`, `ripGapMm?`, `keepOriginalBody?`) và mở rộng **`sheet.unfold_step`** nhận `bodyId` hoặc `stepBase64` (gọi `StepHardwareImporter::importStepBytes` + `BendGraphUnfolder::recognizeAndUnfoldShape` hoàn toàn trong RAM). |
| **G3** | `WebSceneSurfaceTessellator.cpp` chỉ xuất lưới tam giác B-Rep và 64 đoạn tia `HEATMAP`; chưa trả cấu trúc Sub-D Control Cage (`vertices/faces/creases/pins/regions`) hay mảng sai lệch từng đỉnh. | WebGL2 cần tọa độ đỉnh/cạnh/mặt thực của Sub-D Cage để chọn (`SelectionArbitrator`), hiện sao cực trị (`valence != 4`), neo **Sub-D Triad Gizmo**, và tô màu **Heatmap Shader** mịn theo đỉnh. | Thêm RPC đọc **`cad.surface_get_cage`**: nhận `{ featureId?, useActiveLod?: bool, includeDeviationMap?: bool, syntheticPreset? }`; trả `{ ok, featureId, name, activeEditLevel, quadCount, vertexCount, vertices: [x,y,z][], faces: int[][], edgeCreases: [v0,v1,sharp][], pinnedVertices: int[], faceRegions: int[], symmetryPlane?, vertexDeviationsMm?: float[], deviationStats?: { rmsMm, p95Mm, p99Mm, maxMm } }`. |
| **G4** | Chưa có domain op hoàn tác được cho thao tác kéo/chỉnh lưới điều khiển Sub-D từ WebGL2 Triad Gizmo & chế độ `Edit Cage`. | Mọi kéo đỉnh/cạnh/mặt, gắn `Pin`, `Extrude Faces`, `Subdivide`, `Delete Faces`, `Set Face Region` trên trình duyệt phải đi qua `CadTransaction` 1 bước `Undo/Redo` và đồng bộ `Live Symmetry` + `L0/L1/L2` Darboux! | Thêm domain op **`surface.subd_cage_edit`**: nhận `{ featureId?, action: "MoveVertices"|"PinVertices"|"UnpinVertices"|"ExtrudeFaces"|"Subdivide"|"DeleteFaces"|"SetFaceRegion", vertexDeltasJson?, vertexIndices?, faceIndices?, extrudeDistanceMm?, regionId?, useActiveLod?: bool }`; gọi thẳng `SubDTopologyOps` / `SubDMultiResLod::encodeDetailsFromWorld` / `SubDSymmetryOps`. |

> **Ngân sách WASM & Guardrails của `W4-S0`:** Tất cả thư viện hình học (`FoldSimulationEngine`, `BendGraphUnfolder`, `SubDTopologyOps`, `SubDMultiResLod`) **đã liên kết sẵn trong `tubecad_kernel.wasm`** nên `W4-S0` chỉ thêm lớp JSON glue mỏng (~`+6..14 KiB` Brotli trên dư địa `+42.81 KiB` hiện có $\rightarrow$ dự kiến `.wasm.br ≈ 6,870–6,875 KiB <= 6,904,889 B`).

---

## 2. Đặc Tả Kiến Trúc Shell 7 Tab, Scene Browser & Bất Biến Chống Chồng Lấn (`0 px² Overlap`)

### 2.1. Thanh Ribbon 7 Tab Tuyến Tính (`TopWorkflowRibbon.ts` + `RibbonSheetAndSurfaceSpecs.ts`)

Mở rộng `WorkflowTabId` trong `InteractionStateMachine.ts` từ 5 tab lên **7 tab** khớp Desktop Pro:

```typescript
export type WorkflowTabId =
  | 'ScanPrep'
  | 'DatumSlice'
  | 'Solid3D'
  | 'TubeFrame'
  | 'SheetMetal'
  | 'SurfaceSubD'
  | 'InspectExport';

export type InteractionMode = 'Idle3D' | 'ToolActive' | 'SketchEdit2D' | 'SubDEditMode' | 'CamInspect';
```

| Tab | Nhãn hiển thị | `data-testid` | Quy hoạch nút lệnh (tương thích `1366×768` & cuộn ngang sạch ở `1024×640`) |
|---|---|---|---|
| **5** | `5. Sheet Metal` | `tab-SheetMetal` | `⚙️ Shop Rule`, `📐 Base Flange`, `⤴ Edge Flange`, `↪ Hem`, `🧩 Tab & Slot`, `🔄 Convert Solid`, `📄 Unfold STEP`, `✂️ Cut / Bend / Corner ▾` *(flyout: `Miter Flange`, `Jog`, `Sketched Bend`, `Normal Cut`, `Bend Notch`, `Laser Etch`, `Closed Corner`, `Break Corner`, `Corner Relief`)*, `📋 Bend Table & DFM`, `🎞 Fold Sim (0–100%)`, `📐 Export 5-Layer DXF` (`11` nút top-level, `<= 960 px`) |
| **6** | `6. Surface / Sub-D` | `tab-SurfaceSubD` | `➕ Create ▾` *(flyout: `Curved Patch / Plane / Box / Cyl`, `Sub-D Loft`, `Offset Wrap`, `Torus`, `Cone / Frustum`, `Draw on Plane`)*, `🎯 Smart Scan ROI`, `🕸 Auto-Quad Wrap`, `✏️ Edit Cage`, `⚡ Crease`, `🪞 Symmetry`, `📏 Align & Deform ▾` *(flyout: `Align Geom`, `Deform (Bend/Twist/Taper/Hinge/Curve)`, `Quadize`)*, `🧲 Shrink Wrap & LOD`, `🛡 Keep-Out / Push-Out`, `🧱 Thicken / Power Shell`, `📐 Dimensions`, `🔗 G2 Match`, `〰 Curve & Trim ▾` *(flyout: `Extract 3D Curve -> Sweep`, `Flatten Pad`, `Overbuild & Trim`, `Split Panels + Gap`, `Fairing Boss`)*, `📦 Export STEP Q3` (`14` nút top-level, `<= 1,140 px`) |
| **7** | `7. Inspect & Export` | `tab-InspectExport` | Giữ nguyên 7 nút hiện hữu + tự nhận diện `SM*` (5-Layer DXF) và `SurfaceShell` (STEP Q3) |

### 2.2. Cây Đối Tượng `LeftSceneBrowser.ts` + `BrowserDomainSections.ts`

Tách mạch lạc thành 7 thư mục **nhưng giữ nguyên 100% `data-testid` hiện hữu (`tree-body-SM1`, `tree-body-B1`, `tree-body-B2`)** để `0` phá vỡ E2E cũ (`w3_t7`, `w3_t8`, `w3_t9`):
1. `Scans` (`SCAN_ROOT`)
2. `Reference Datums` (`DatumPlane_*`, Points, Axes)
3. `Sketches` (`Sketch_*`)
4. `Solid Bodies` (`B*` thường)
5. **`Sheet Metal Parts`** (`SM*`, huy hiệu Rule & số đường chấn `2B`, cảnh báo đỏ nếu DFM lỗi, double-click mở `Bend Table & DFM`)
6. **`Surface Bodies & 3D Curves`** (`B*` có `isSurfaceSubD`/`isSurfaceShell` + hàng `CURVE3D_*` + thanh công tắc **`🛡 Keep-Out Overlay`** `data-testid="tree-surface-keepout-toggle"` bật/tắt lớp dây `surf_keepout` & 4 hốc bánh xe)
7. `Tube Members` (`T*`)

### 2.3. Máy Trạng Thái Loại Trừ Lẫn Nhau Ở Vùng Đáy-Giữa Viewport (`BottomOverlayCoordinator.ts`)

Ba thanh nổi đáy-giữa cùng neo tại `bottom: 14px; left: 50%; transform: translateX(-50%)` chịu quy tắc **Mutual Exclusion tuyệt đối** (`tối đa 1 thanh hiển thị tại mọi thời điểm`):

```mermaid
flowchart TD
    G["CopilotGhostBanner\n(z-index 72 · Ưu tiên #1)"]
    F["SheetMetalFoldSimBar\n(z-index 68 · Ưu tiên #2)"]
    S["SurfaceInspectionStrip\n(z-index 66 · Ưu tiên #3)"]

    G -->|"Active: Ẩn ngay F & S"| Done1["0 px² overlap"]
    F -->|"Mở Fold Sim: dismissGhostOnUserAction() + Ẩn S"| Done2["0 px² overlap"]
    S -->|"Hiện khi Tab SurfaceSubD hoặc SubDEditMode\n(chỉ khi G & F đều đóng)"| Done3["0 px² overlap"]
```

- **Quy tắc chống đè thẻ lệnh & Palette (`1366×768` và `1024×640`):**
  - `FloatingCommandCard` (`left: 12px; top: 52px; width: 310px`): khóa `max-height: calc(100% - 120px)` + `overflow-y: auto` trên `.tc-card-body` để không bao giờ chạm `SurfaceInspectionStrip`/`SheetMetalFoldSimBar`/`CopilotGhostBanner` (`h <= 44 px`).
  - `CopilotCtrlKPalette` (`top: 14px`): tự co chiều rộng thích ứng `width: min(620px, calc(100% - 340px))` khi `FloatingCommandCard` đang mở hoặc tự dịch ra vùng trống bên phải thẻ, tránh hoàn toàn `ViewCube` (`right: 12px; top: 12px; width: 174px`).
- **Thứ tự ưu tiên phím `Esc` (7 nấc nhất quán Desktop Pro):**
  `Modal` $\rightarrow$ `Ctrl+K Palette` (hoặc hủy AI đang chạy) $\rightarrow$ `CopilotGhostBanner (Reject)` $\rightarrow$ `Active FloatingCommandCard / BendTableDrawer` $\rightarrow$ `SheetMetalFoldSimBar (Exit Sim)` $\rightarrow$ `QuickNotch / SubDEditMode / SketchEdit2D` $\rightarrow$ `Clear Selection & Hide Popovers`.

---

## 3. Đặc Tả Chi Tiết 3 Phân Hệ Chức Năng

### 3.1. Phân Hệ 1 — Interactive Sheet Metal UI (`SM-S1..SM-S7` Parity)

1. **`SheetMetalTools.ts` (`<= 280` dòng):** Lớp dịch vụ gọi RPC chuẩn `CadTransaction` (`stageGhostTransaction` & `commitTransaction`) cho toàn bộ `17` ops `sheet.*` (`sheet.set_rule`, `base_flange`, `edge_flange`, `hem`, `tab_and_slot`, `convert_solid`, `unfold_step`, `miter_flange`, `jog`, `sketched_bend`, `normal_cut`, `bend_notch`, `laser_etch`, `closed_corner`, `break_corner`, `corner_relief`, `edit_bend`), cộng thêm `querySheetBendTable`, `querySheetDfm`, `runSheetFoldSim`, `exportSheetDxfDownload`.
2. **Floating Command Cards (`DomainSheetMetalCardBody.ts` + `DomainSheetMetalAdvCards.ts`):**
   - Hỗ trợ biểu thức đơn vị (`ParamExpressionEvaluator`: `"120 mm"`, `"90 deg"`), chọn cạnh/thân trực tiếp trên 3D Viewport (`SelectionArbitrator` điền tự động `partId`, `edgeIndices`, `targetTubeMemberId`, `bodyId`), và **Live Shaded Ghost Preview** (`GPRE`) kèm dải `BEND_UP` xanh lá / `BEND_DOWN` vàng cam / `ETCH` tím magenta.
   - `Shop Rule Card`: đọc trực tiếp danh sách preset xưởng Việt Nam từ `store.catalogs.value.sheetMetalRules` (`SS400-2.0-V16`, `INOX304-1.5-V12`, `AL5052-3.0-V24`, ...).
   - `Unfold STEP Card`: hỗ trợ 2 chế độ — chọn `Solid Body B*` đang có trong scene HOẶC nạp trực tiếp tệp `.step/.stp` vào RAM (chuyển `stepBase64`, `0` ghi đĩa).
3. **`SheetMetalBendTableDrawer.ts` (`<= 320` dòng, `data-testid="sheet-bend-table-drawer"`):**
   - Bảng tương tác hiển thị đủ cột: `Seq | Dir (UP/DOWN) | Angle° | R (mm) | K | BA (mm) | BD (mm) | V-Die | State`.
   - Cho phép chỉnh sửa trực tiếp nội tuyến `R`, `K`, `Seq` gọi `sheet.edit_bend` (`1` bước Undo) và cập nhật tức thì kích thước phôi trải (`Blank L × W mm`).
   - Tab/mục **`Press-Brake DFM (4 Rules)`**: hiển thị chi tiết từng lỗi (`ERR_FLAT_SELF_INTERSECTION`, `WARN_MIN_FLANGE_VDIE`, `WARN_HOLE_TO_BEND`, `WARN_SLOT_TO_BEND`, `WARN_MISSING_RELIEF`), bấm vào từng dòng tự phóng camera tới `location3D`, kèm nút **`📥 Download Bend_Tables.csv`** và **`📐 Export 5-Layer DXF`**.
4. **`SheetMetalFoldSimBar.ts` (`<= 240` dòng, `data-testid="sheet-fold-sim-bar"`):**
   - Thanh trượt `0%` (`Flat Pattern`) $\leftrightarrow$ `100%` (`Folded 3D`), nút `0% Flat`, `▶ Play / ⏸ Pause` (bước rời rạc `5%` mỗi `80 ms`, tự dừng ở `100%`, **`0` rAF idle** khi đứng yên), `100% Folded`, chọn loại chày `Gooseneck / Straight` hiện huy hiệu **`Advisory Pre-Check`** (`✓ Clear` hoặc `⚠ Punch Collision @ Seq #k`), và nút `✕ Close` khôi phục lại lưới TCMS gốc (hoàn toàn không làm bẩn ngăn xếp Undo!).

### 3.2. Phân Hệ 2 — Interactive Surface / Sub-D Wave 1 + Wave 2 UI, WebGL2 Triad & Shaders (`INS-SF-01..04` + `W2-S1..W2-S6`)

1. **`SubDCageOverlay.ts` (`<= 330` dòng) & `SubDTriadGizmo.ts` (`<= 340` dòng):**
   - Khi vào `Edit Cage` (`SubDEditMode`) hoặc mở thẻ cần chọn phần tử Sub-D (`Crease`, `Align Geom`, `Dimensions`, `3D Curve`, `Power Shell`), Web Lite gọi `cad.surface_get_cage` lấy cấu trúc cage mới nhất.
   - **Hiển thị cage:** Dây quad mảnh (cyan/slate), cạnh crease nổi bật (`#A855F7`), điểm đỉnh chọn được (`Points` / chấm tròn nổi màu xanh dương `#0095FF` khi chọn, cam `#FF8C00` khi hover, vàng hổ phách cho đỉnh đã `Pin`, tím đỏ cho cực trị `EV valence != 4`).
   - **Picking tích hợp `SelectionArbitrator`:** Mở rộng `PickQueryContext` thêm `cagePicker` (ưu tiên `Tier 1 Triad Gizmo > Tier 2 SubDCageVertex <= 10px > Tier 3 SubDCageEdge <= 8px > Tier 4 SubDCageFace`), hỗ trợ `Shift+Click` chọn nhiều đỉnh/cạnh/mặt và chọn nhanh vòng cạnh (`Edge Loop`).
   - **WebGL2 Sub-D Triad Gizmo:** Neo tại trọng tâm tập đỉnh/cạnh/mặt đang chọn; gồm 3 mũi tên trục `X (Đỏ) / Y (Xanh lá) / Z (Xanh dương)` + 3 ô kéo phẳng `XY / YZ / XZ` + ô nhập số nổi `ΔX / ΔY / ΔZ mm` (`data-testid="subd-triad-numeric-pill"`).
     - Kéo chuột cập nhật trực tiếp buffer lưới cage Three.js ở `60 FPS` (`< 0.5 ms`, `0` gọi WASM giữa chừng).
     - Khi nhả chuột (`pointerup`) hoặc bấm `Enter` trên ô số mm: gửi đúng **1 `CadTransaction` (`surface.subd_cage_edit`, `action: "MoveVertices"`, `useActiveLod`)** $\rightarrow$ hạt nhân OCCT/SubDCore tính lại bề mặt mượt & đồng bộ `Undo/Redo`!
   - **Thanh công cụ nhanh `Edit Cage`:** Các nút gọn ngay trong thẻ `Edit Cage`: `Pin / Unpin`, `Extrude Face`, `Subdivide`, `Delete Face`, `Region #1 / #2` (phục vụ `Power Shell 5.0`), và chuyển chế độ chọn `Vertex | Edge | Face`.
2. **`SurfaceInspectionShaders.ts` (`<= 290` dòng) & `SurfaceInspectionStrip.ts` (`<= 280` dòng):**
   - **5 chế độ kiểm định hình học trực tiếp trên WebGL2 (`0` leak GPU — khởi tạo vật liệu 1 lần duy nhất):**
     - **`Smooth [Tab]`** (`btn-surf-mode-smooth`): chuyển mượt giữa bề mặt B-Rep giới hạn mượt (`Limit Surface`) và khung lưới thô (`Cage Box Mode`).
     - **`Heatmap [H]`** (`btn-surf-mode-heatmap`): gọi `cad.surface_get_cage({ includeDeviationMap: true })`, tô màu nội suy đỉnh theo thang LUT 5 mức (`-2.0 mm` xanh lam $\rightarrow$ `0.0 mm` xanh lá $\rightarrow$ `+2.0 mm` đỏ), mở thẻ chú giải LUT gọn phía trên dải (`data-testid="heatmap-lut-legend"`) hiển thị `RMS / P95 / Max mm`, đồng thời bật lớp tia `surf_heatmap`.
     - **`Zebra [Z]`** (`btn-surf-mode-zebra`): `THREE.ShaderMaterial` GLSL tính véc-tơ phản xạ trong không gian nhìn `R = reflect(-V, N)` vẽ dải sọc đen/trắng phản chiếu độ nét cao (cho phép đổi hướng sọc `H / V` & mật độ sọc) để soi tức thì độ liên tục `G0 / G1 / G2`.
     - **`Topo [T]`** (`btn-surf-mode-topo`): hiển thị đè lưới điều khiển quad, cạnh crease, đỉnh `Pin` và đánh dấu trực quan mọi đỉnh cực trị `EV (valence != 4)` + bảng đếm `Quads / EVs / Creases`.
     - **`Draft`** (`btn-surf-mode-draft`): `THREE.ShaderMaterial` GLSL chiếu pháp tuyến thế giới lên hướng rút khuôn (`+Z / +X / +Y` hoặc tùy chọn, ngưỡng `2.0°`) tô 3 vùng `Safe Green / Marginal Amber / Undercut Red`.
   - **Điều khiển LOD nhanh trên `SurfaceInspectionStrip`:** Cụm nút `L0 | L1 | L2` gọi `surface.subd_multires_lod(SetLevel)` kèm cảnh báo mềm Web Lite (`⚠ >500q` vàng / `⚠ L2 >2,000q` cam đọc từ `cad.surface_lod_info`) và nút bật/tắt **`Keep-Out`** đồng bộ với `LeftSceneBrowser`.
3. **Thẻ lệnh Wave 1 + Wave 2 đầy đủ (`DomainSurfaceWave1Cards.ts` & `DomainSurfaceWave2Cards.ts`):**
   - Phủ kín 100% 27 lệnh Surface Wave 1 & Wave 2:
     - **Create:** `Primitive` (`CurvedPatch/Plane/Box/Cylinder/CurvedBoxWithEVs/CylindricalFairing`), `Loft`, `OffsetWrap`, `Torus`, `Cone/Frustum` (`pureQuadCap`), `Draw on Plane` (chọn `DatumPlane` 3D).
     - **Scan Retopo:** `Smart Scan ROI` (`Box/PlaneCut/CurvedSurfaceFlood`), `Auto-Quad Wrap`, `Shrink Wrap` (kèm mục `Multi-Res LOD L0/L1/L2`, `Bake from Shrink Wrap`, `Clear LOD`).
     - **Topology & Wave 2 Sculpt:** `Crease Edges`, `Live Symmetry`, `Flatten Pad`, `Align Geom` (`Collinear / Parallel / Perpendicular / EqualLength`), `Deform` (`Bend / Twist / Taper / Hinge / CurveDeform`), `Quadize`.
     - **Clearance & Shelling:** `Keep-Out Guard` + `4-Wheel Arch Envelopes` + `Auto Push-Out`; **`Diagnostic Thicken / Power Shell 5.0`** (cơ bản + mục mở rộng Variable-t `Region #1/#2`, Multi-Face Piercing `openFaceIndices`, `Auto-Relief`, hiển thị `min/mean/max T`, `OuterSkin drift <= 0.02 mm` & cảnh báo `WARN_THICKEN_CLAMPED`).
     - **Parametric & CAD Integration:** `Sub-D Dimensions` (`VertexDistanceMm / EdgeLengthMm / PlaneOffsetMm / EdgeAngleDeg`, `Pin`, hiện dư số `<= 0.01 mm / 0.05°`), `G2 CAD Match` (chọn `B*.E*`/`B*.F*`), **`Extract 3D Curve`** (kèm nút 1-click **`〰 Sweep Along This Curve`** mở thẳng thẻ `solid.sweep` điền sẵn `pathFeatureId`!), `Overbuild & Trim`, `Split Panels + Gap`, `Fairing Boss`, **`Export STEP Q3`** (`allowSurfaceShells` + hiển thị `0` cạnh 6-pole knot).

### 3.3. Phân Hệ 3 — Live AI Co-Pilot UX & BYOK Provider Hardening

1. **Đồng bộ ngữ cảnh sống vào `Ctrl+K` (`CopilotController.ts` + `CopilotCtrlKPalette.ts`):**
   - Chip ngữ cảnh (`copilot-context-chip`) hiển thị động theo thời gian thực: thực thể đang chọn (`B1.F2` / `SM1` / `SURF1` / `CURVE3D_4` / `SubD V#5`), chế độ đang hoạt động (`SheetMetal` / `SurfaceSubD` / `SubDEditMode L1`), và tổng số `Solids · SheetMetal · Surfaces · 3D Curves · Tubes`.
   - Khi mở `Ctrl+K` và gửi prompt, tự động đính kèm ngữ cảnh domain đang chọn vào `CopilotTaskSpec` (`active_user_selection`, `focus_handles`, `domainHint`) để LLM sinh đúng `TubeScript v3/v4/v5`.
   - **Quick Prompt Chips thích ứng domain:** Bổ sung 4 chip mẫu mới cạnh 3 chip sẵn có:
     - Sheet Metal: `+ Sheet U-Channel + Etch` (`preset-sheet-uchannel`), `+ Sheet Hem & DFM Safe` (`preset-sheet-hem`)
     - Surface Wave 1–2: `+ Sub-D Fairing + Thicken` (`preset-surface-fairing`), `+ Wave 2 PowerShell + 3D Curve Sweep` (`preset-surface-wave2`)
   - **Bất biến `dismissGhostOnUserAction()`:** Mọi lệnh thủ công mở thẻ `SheetMetal` / `SurfaceSubD`, mở `Fold Sim`, vào `SubDEditMode` hoặc kéo Triad đều tự động gọi `copilotCtrl.dismissGhostOnUserAction()` (`0` bóng ma cũ tồn đọng).
2. **`CopilotSelfMeasurePanel.ts` (`<= 270` dòng, gắn trong `Ctrl+K` Inspector):**
   - Tự động hiển thị kết quả đo của tất cả lệnh `READONLY_SELF_MEASURE_TOOLS` mà AI vừa gọi trong vòng lặp (`BrowserCopilotOrchestrator` trả `measureObservations` vào `ClosedLoopRunResult`).
   - Cung cấp thanh **1-Click Live Diagnostics** cho **4 công cụ Wave 2** (`LOD Info`, `Dim Check`, `3D Curve Info`, `Power Shell Check`) + `Sheet DFM` + `Bend Table` giúp kỹ sư kiểm tra nhanh số liệu chuẩn C++ ngay trong bảng Co-Pilot.
3. **BYOK Connection Probe & Quy Trình Kiểm Chứng An Toàn (`ByokConnectionProbe.ts` + `CopilotVaultSettingsDrawer.ts`):**
   - Nút **`🔌 Test Connection`** (`data-testid="btn-copilot-test-conn"`) kiểm tra cấu hình hiện tại (URL hợp lệ, HTTPS/loopback guard, header chuẩn từng hãng, CORS cho `Ollama`) và **luôn đi qua `redactApiKey()`** trước khi hiển thị bất kỳ chuỗi thông báo nào.
   - **Bộ kiểm thử 2 tầng (`W4T4_ByokLoopbackAndCopilotUx.test.ts`):**
     - *Tầng 1 (Luôn chạy trong CI/Vitest — 100% offline):* Server HTTP loopback cục bộ kiểm tra đủ `4` adapter (`Gemini`, `OpenAI`, `Anthropic`, `Ollama`) về header xác thực, `0` key trên URL, retry `429/503`, giải mã `tool_calls` Self-Measure Wave 2, và kiểm tra `0` rò rỉ key trên chuỗi lỗi/log/storage.
     - *Tầng 2 (Opt-in Live Smoke — chỉ chạy khi User đặt biến môi trường `TUBECAD_LIVE_BYOK_SMOKE=1` + key):* Kiểm chứng sống với provider thật không in key ra stdout/stderr/log.

---

## 4. Ma Trận Cổng Nghiệm Thu (`Web-P4 Exit Criteria`)

| Mã cổng | Hạng mục kiểm chứng | Ngưỡng đạt bắt buộc |
|---|---|---|
| **`W4-G1`** | **C++ Guardrails & WASM Budget** | `check_guardrails.ps1` `0` violations, `32` ratchets bất biến, `0` dòng sửa trên 7 file khóa/trần, `FeatureRegistry == 17`, `tubecad_kernel.wasm.br <= 6,904,889 B`, FULL Release CTest `100%` PASS (`165/165` gồm `WebP4InteractiveBridgeTest`) — **PASS (`1,159` C++ files `0` violations, `.wasm.br = 6,883,063 B`, `SHA-256` sync `76FF1989...`, FULL CTest `165/165` PASS `1,671.44 s`, `debug_output/web-p4/signoff/gate1-*.log` & `gate2-*.log`; ghi nhận tách biệt lỗi C++ nền `SubDTopoExtrudeAndLoop.cpp:194` chưa zero-init `Eigen::Vector3d` gây flaky `W4-S0.4f` trong `DEC-SC-055`)** |
| **`W4-G2`** | **TypeScript Hygiene & Bundle Size** | `npm run typecheck` & `npm run build` EXIT `0`; **100% file `.ts` `<= 450` dòng**; `0` gói npm mới; tổng gzip JS+CSS+SW `<= 380 KB` (trần cứng `<= 420 KB`) — **PASS (`typecheck`/`build` EXIT `0`, `141` file `.ts`, `100%` file `.ts` Web-P4 `<= 450 L`, `0` sửa 3 file legacy & `package.json`, active bundle gzip = `329.47 KiB <= 380 KiB`, `gate3a/3b-*.log`)** |
| **`W4-G3`** | **Unit & Parity Tests (Vitest)** | `100%` Vitest PASS (tất cả `13` suite cũ + `7` suite mới `W4T0..W4T5` gồm `W4T4b` & `W4T5`) — **PASS (`20/20` files, `79 passed | 1 opt-in live smoke skipped / 80`, `241.02 s`, `gate3c-vitest-full.log`)** |
| **`W4-G4`** | **Real Chromium WebGL2 E2E (Playwright)** | `100%` Playwright E2E PASS (tất cả `14` spec cũ gồm `w2_t5` Offline PWA/OPFS + `w2_t6` iGPU Perf `0` idle draw calls & `|Δgeo| <= 2` + `7` spec mới `w4_t1..w4_t5b`), **`0` console errors**, **`0` page errors** — **PASS (`25/25` tests / `21/21` specs PASS `9.7 m`, `0` console/page errors, `gate3d-playwright-full.log`)** |
| **`W4-G5`** | **Visual Dual-Theme & Zero-Overlap Audit** | Chụp & soi trực quan tối thiểu **`12` ảnh PNG** (`debug_output/web-p4/live/01..12_*.png`) ở cả `1366×768` & `1024×640`, cả `Photo Booth` & `Dark Sky`: **`0 px²` overlap** trên mọi cặp overlay (kể cả `adaptive-mini-bar`, `popup-26-views`, `select-other-popover`, `d-confirm-pill`), tương phản sắc nét (`Dark Sky` `.tc-tag-* >= 6:1`, `0` tofu glyph, `0 px` cắt Top HUD ở `1024×640`), Mutual Exclusion `CopilotGhostBanner > FoldSimBar > SurfaceInspectionStrip` đạt `100%` — **PASS (`12/12` PNGs tươi soi thực qua `read_file` sau hardening, `overlapAreaPx2 === 0`, `DEC-SC-055`)** |
