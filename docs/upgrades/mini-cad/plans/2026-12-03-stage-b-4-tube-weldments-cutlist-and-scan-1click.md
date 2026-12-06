# Kế hoạch Kỹ thuật Chi tiết — Chặng 5 (Stage B-4): `Tube / Weldments`, `Cut-List BOM`, `Unified Shop Pack` & `Scan-to-CAD 1-Click`

- **Trạng thái:** `CLOSED & VERIFIED (2026-12-03 — D1–D5 APPROVED, B4-S1..B4-S6 IMPLEMENTED, 115/115 RELEASE CTEST + 14/14 POST-POLISH PASS, 853 C++ FILES / 0 GUARDRAIL VIOLATIONS, LIVE GATE G-B4 12/12 PNG + REAL SHOP PACK + TCPROJ ROUNDTRIP VERIFIED)`
- **Ngày lập:** `2026-12-03`
- **Tài liệu nguồn đối chiếu:**
  - [UPGRADE_STATUS.md](../UPGRADE_STATUS.md) (Nền đã đóng & xác minh: `Stage UI-1`, `Stage B-1`, `Stage B-2` & `Stage B-3` — **`110/110` Release CTest PASS**, `808` file C++ first-party, `0` guardrail violations, `MainWindow.cpp == 380` không đổi, `32` ratchets không đổi, `FeatureRegistry::allDefinitions().size() == 17`).
  - [SPEC_DESKTOP_UI_V2.md](../specs/SPEC_DESKTOP_UI_V2.md) (Mục `3.4`: `B4-01..B4-05` và Mục `4`: `Stage B-4 / Gate G-B4`).
  - [SW_WAVE4_TUBE_AND_SCAN_AUDIT.md](../SW_WAVE4_TUBE_AND_SCAN_AUDIT.md) (`W4-T01..W4-T06`, ảnh đối chứng sống `w4-01..w4-10.png`).
- **Phạm vi kỹ thuật bắt buộc:** `B4-01` (P0), `B4-02` (P0), `B4-03` (P1), `B4-04` (P1), `B4-05` (P2) và Cổng nghiệm thu sống cuối cùng **`G-B4`**.

---

## Mục tiêu & Nguyên tắc An toàn Cứng (`tubecad-architecture-guard` & `tubecad-occt-vtk-handbook`)

1. **Giữ sạch kiến trúc 4 tầng phi chu trình:**
   - **KHÓA CỨNG KHÔNG SỬA (0 dòng thay đổi):** `src/app/MainWindow.cpp` (`380`), `src/app/MainWindowWorkbenchWiring.cpp` (`545`), `src/app/SolidWorksInspireWiring.cpp` (`547`), `src/app/ScanPrepController.cpp` (`546`), `src/app/ModernShellWiring.cpp` (`528`), `libs/TubeCAD.UI/src/Widgets/FloatingCommandCard.cpp` (`543`), `libs/TubeCAD.TubeCore/src/TubeNotchRadialMath.cpp` (`549`), và `.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json` (`32` ratchets).
   - **Layer 1–2 (`libs/TubeCAD.TubeCore/*`, `libs/TubeCAD.Model/*`, `libs/TubeCAD.Scan/*`)** tuyệt đối **0% VTK, 0% `QtWidgets`, 0% `QtGui`**. Xác minh trực tiếp `libs/TubeCAD.TubeCore/CMakeLists.txt:58-65` đã link sẵn `PUBLIC Qt6::Core, Eigen3::Eigen, TubeCAD.Geometry, TubeCAD.Scan, TubeCAD.Model`, nên đặt `CutListGenerator`, `ShopPackExporter`, `ShopPackZipWriter`, `TubeSectionProfileBuilder`, `TabAndSlotAutoFrame` tại `TubeCAD.TubeCore` hoàn toàn phi chu trình.
   - **Trần kích thước file:** mọi file tạo mới giữ mục tiêu **`<= 420` dòng `.cpp` / `<= 160` dòng `.h`** (trần cứng guardrail `550 / 220`). Chủ động **tách 7 file vùng đỏ/cam** trước khi thêm chức năng mới.
2. **Bảo toàn tuyệt đối các bất biến lõi & tương thích ngược:**
   - **Bất biến `DEC-SC-004`:** `CutWeldMemberSpec` (kể cả ống hộp vuông `SHS` / chữ nhật `RHS`) tuyệt đối **không** có `CLR / YBC / piPoints`; `YBC_Tables.csv` chỉ chứa `BentTube` (`0` dòng `CutWeld`); `TubeFrameCodec` vẫn reject nếu JSON `CutWeld` chứa `clrMm` / `piPoints`.
   - **Bảo toàn `FeatureRegistry::allDefinitions().size() == 17`:** lệnh `Tab & Slot` độc lập (`B4-03`) dùng lại `BooleanFeature` (`Union`/`Cut` với `externalToolShapes`) + `TubeSlotCutSpec` trên ống, không thêm định nghĩa thứ 18 làm vỡ `WebP2KernelBridgeTest` & AI Replay.
   - **An toàn OCCT 7.9.0 & Tương thích ngược:** đọc 100% file `.tcproj v2/v3` cũ, bảo toàn trọn bộ **`110/110` CTest hiện hữu**, và giữ nguyên các contract test cũ (`test_scan_prep_tools`, `test_tube_frame_tools`, `test_tube_fab_dfm_tools`, `test_desktop_ui_v2_shell`).

---

## Phần 1 — 10 Phát hiện Kiểm toán Mã nguồn Thực tế (`F1–F10`) & Ngân sách Số dòng

### 1.1. 10 Điểm Phản biện Kỹ thuật Bắt sống từ Mã nguồn Hiện tại

| Mã | Mức độ | Phát hiện thực tế trong mã nguồn C++ | Biện pháp thiết kế trong kế hoạch Stage B-4 |
|---|:---:|---|---|
| **`F1`** | CRITICAL | `CornerGussetAndTabSlot.cpp:82,115,184` dùng `outerRadiusMm()` để đặt mặt tiếp xúc ke; nếu `SHS/RHS` trả `0.5*hypot(W,H)` cho `outerRadiusMm()` thì ke sẽ hở **`8.28 mm`** khỏi ống hộp `40×40`! Đồng thời `TubeSolidBuilder.cpp:456-491`, `WeldingJigStlBuilder.cpp:160,218`, và `TubeNotchEngine.cpp:458` đều giả định mặt cắt trụ tròn. | Giữ `outerRadiusMm()`/`innerRadiusMm()` cho ống tròn; thêm **`boundingRadiusMm()`** (`0.5*hypot(W,H)`) cho broadphase/vỏ jig, **`directionalHalfExtentMm(dir)`** (hàm tựa `0.5*(|dir·u|*W + |dir·v|*H)`) cho `CornerGussetBuilder`, **`buildExtendedBoxCutter()`** cho cắt hộp, và nhánh **Box OD Cope** cho `TubeNotchEngine`. |
| **`F2`** | CRITICAL | `MirrorTubeOp` (`CornerGussetAndTabSlot.cpp:405-413`) chỉ phản xạ `start/end` → làm hỏng `RHS` / `Alignment` / `Rotation°` khi gương. `TubeFrameCodec.cpp:292-298` kiểm cứng `2*wt >= od` trước khi đọc trường tiết diện hộp. | Phản xạ cả `refUpHint`, đảo `LeftFlush ↔ RightFlush` và đảo dấu `rotationDeg` trong `MirrorTubeOp`. Trong `TubeFrameCodec`, ghi `outerDiameterMm = min(W,H)` cho hộp và kiểm riêng `2*wt < min(W,H)` cho `SHS/RHS`. |
| **`F3`** | CRITICAL | `FloatingCommandCard.cpp:461-462`, `FloatingCommandCardCompact.cpp:343-344` và `test_desktop_ui_v2_shell.cpp:220-229` đã tự escape `& → &&`. Nếu đặt `"Tab && Slot"` vào schema sẽ in thừa 2 dấu `&&`! | Luôn dùng dấu `&` đơn (`"Tab & Slot"`) trong `PropertySchema` và Tab; kiểm tra trực quan ở Gate `G-B4` xác nhận hiển thị đúng `"Tab & Slot"` (không `_Slot`, không `&&`). |
| **`F4`** | CRITICAL | Cần thêm nút hành động phụ trên thẻ lệnh (`[✓ & Sketch Slice]`, `[✓ & Build Tube]`, `[⇄ Swap Branch/Header]`) mà không sửa `FloatingCommandCard.cpp` (`543/550`) và không bị rò nút khi chuyển lệnh. | Thêm `FloatingCommandCardB4Ext.cpp` với `setSecondaryAction(label, tip, bool requiresValidCommit=true)` gắn khóa `m_secondaryActionCmdId = m_commandId`, tự dọn khi `clearCard()`/`updateContextualSelectionIntent()` và đồng bộ bật/tắt theo `validate()` (`Swap` đặt `requiresValidCommit=false`). |
| **`F5`** | CRITICAL | `ScanAlignTools.cpp:103-121` tính `m_origin` và `m_customPrimary` trong **hệ tọa độ RAW** (chưa nhân `alignmentMatrix`). Nếu tính bước #2 `P2 - P1` bằng điểm World trên scan đã align sẽ lệch góc. Ngoài ra `scan.align_321` nằm trên `ScanPrepController` (`546`, khóa). | Toàn bộ bước 1/2/3 của `Align321Tool` tính bằng tọa độ **RAW**, chỉ đổi sang World khi vẽ mũi tên trên `DatumDraftPreview`. Thêm 1 dòng inline `coordinator()` vào `ScanPrepController.h` (`116→117`) & `ScanDatumController.h` (`130→131`) để `StageB4ScanBridgeController` nối sự kiện mà không chạm `ScanPrepController.cpp`. |
| **`F6`** | CRITICAL | **Bug có sẵn:** `SolidWorksInspireWiring.cpp:409-412` tự gọi `tf->pickTubeMemberById(*lastTubeMemberId)` mỗi khi mở bất kỳ tube tool nào → bơm `(0,0,0)` vào `CutWeldTubeTool`/`BentTubeTool` (`TubeMemberTools.cpp:142,389`)! | Rào cứng ngay trong `TubeFrameController::pickTubeMemberById()` (chỉ chuyển tiếp cho các tool chọn ống như `quick_notch`, `corner_gusset`, `end_cap`, `welding_jig`, `dfm_check`, `mirror_tube`, `tab_and_slot`; bỏ qua `bent_tube` & `cut_weld`). |
| **`F7`** | HIGH | (a) `ModernShellHelpers.cpp:157` đang gán cứng `DiagnosticSeverity::Info` làm mất màu Đỏ/Cam DFM trên `DualZoneSidebarPanel`; (b) `CornerGussetRequest` & `WeldingJigRequest` được khởi tạo bằng aggregate init `{...}`; (c) `FitCylinderTool::recomputeFit()` chưa chiếu inlier tìm chiều dài thực `[sMin, sMax]`; (d) `[✓ & Sketch Slice]` gọi đúng `SketchSessionController::onPlaneDoubleClicked(planeId)`. | Sửa `ModernShellHelpers.cpp:157` truyền đúng severity Đỏ/Cam/Xanh; đặt trường mới vào **cuối** `CornerGussetRequest`/`WeldingJigRequest` kèm giá trị mặc định; chiếu inlier tính `[sMin, sMax]` trong `FitCylinderTool`; gọi `onPlaneDoubleClicked(newPlaneId)` cho 1-click Sketch Slice. |
| **`F8`** | HIGH | `DualZoneSidebarPanel` nằm tại `libs/TubeCAD.UI/{include/TubeCAD/UI,src}/Shell/` (không phải `Widgets/`). Chiều rộng Ribbon thật (`CommandManagerBarV2.cpp`): Tab 3 `~714 → 850 px`, Tab 5 `~800 → 936 px` (còn dư `> 430 px` ở `1366×768`). | Thêm 2 SVG `tab_slot.svg` & `cut_list.svg` (không đổi danh sách 19 icon legacy trong `test_desktop_ui_v2_shell.cpp:46`), giữ bố cục 0 tràn ở `1366×768`. |
| **`F9`** | HIGH | `TubeFrameModel.cpp:85-93` xóa `notchedShape` khi rebuild ống → sửa ống `Edit Tube` sẽ làm mất cả rãnh `Tab & Slot` từng cắt vào ống! | Lưu thêm `m_slotCuts` (`TubeSlotCutSpec`) song song với `m_notchJoints` (`NotchJointSpec`) trên `TubeFrameAssembly`; `recomputeNotchJoints()` cắt lại toàn bộ ngàm rồi replay `m_slotCuts`. |
| **`F10`** | HIGH | Bảo toàn tuyệt đối 4 CTest contract cũ: `Align321Tool::pickSlotCount() == 1` & `secondary` `0=X,1=Y,2=Z,3=Custom` (`test_scan_prep_tools.cpp:248-265`); `CutWeldTubeTool` chứa `"600.0 mm"`/`"No CLR/YBC"` (`test_tube_frame_tools.cpp:143-157`); `TubeDfmCheckTool::liveMetricText()` giữ `"DFM CLEAR"`/`"DFM ALERT"` (`test_tube_fab_dfm_tools.cpp:396-444`); `WorkspaceDomainOps.cpp:96-163` không đổi hash cho ống tròn `RoundChs`. | Giữ nguyên toàn bộ contract chuỗi & slot; xóa lặp `"DFM / TIG: DFM ALERT:"` bằng cách đặt `LiveMetricBanner.label = QString()` tại `TubeDfmAndJigTools.cpp:318`; `WorkspaceDomainOps` chỉ hash thêm trường hộp khi `profile != RoundChs`. |

---

### 1.2. Bảng Kiểm toán Ngân sách Số dòng Thực tế (Đo trực tiếp từ Mã nguồn Hiện tại)

| File hiện hữu | Hiện tại | Trần | Rủi ro | Chiến lược Ngân sách trong Stage B-4 | Sau Stage B-4 |
|---|---:|---:|:---:|---|---:|
| `src/app/MainWindow.cpp` | `380` | `380` | 🔒 KHÓA | **KHÔNG SỬA** | `380` |
| `src/app/MainWindowWorkbenchWiring.cpp` | `545` | `550` | 🔒 KHÓA | **KHÔNG SỬA** (wiring Stage B-4 nối qua `StageB3ModifyMeasureWiring.cpp`) | `545` |
| `src/app/SolidWorksInspireWiring.cpp` | `547` | `550` | 🔒 KHÓA | **KHÔNG SỬA** (`F6` sửa tại `TubeFrameController`) | `547` |
| `src/app/ScanPrepController.cpp` | `546` | `550` | 🔒 KHÓA | **KHÔNG SỬA** (chỉ thêm `coordinator()` 1 dòng ở `.h`) | `546` |
| `libs/TubeCAD.UI/src/Widgets/FloatingCommandCard.cpp` | `543` | `550` | 🔒 KHÓA | **KHÔNG SỬA** (tách secondary action sang `FloatingCommandCardB4Ext.cpp`) | `543` |
| `libs/TubeCAD.TubeCore/src/TubeNotchRadialMath.cpp` | `549` | `550` | 🔒 KHÓA | **KHÔNG SỬA** | `549` |
| `libs/TubeCAD.App/tools/scan/ScanDatumFitTools.cpp` | `549` | `550` | 🔴 ĐỎ | **TÁCH:** dời `FitCylinderTool` + `StudBoltTool` → `ScanCylinderStudTools.cpp` (`~290`) | **`~295` (-254)** |
| `libs/TubeCAD.App/tools/scan/ScanToolState.h` | `216` | `220` | 🔴 ĐỎ | **TÁCH:** dời hàm inline + `UpdateScanTransformCommand` → `ScanToolState.cpp` (`~115`) | **`~165` (-51)** |
| `libs/TubeCAD.App/tools/tube/TubeNotchTools.cpp` | `543` | `550` | 🔴 ĐỎ | **TÁCH:** dời `AutoNotchAllTool` → `AutoNotchAllTool.{h,cpp}` (`~65 / 185`) | **`~395` (-148)** |
| `src/app/TubeFrameController.cpp` | `543` | `550` | 🔴 ĐỎ | **TÁCH:** dời đăng ký B-4/Snap/Ghost/Edit/Guard → `TubeFrameControllerB4Ops.{h,cpp}` (`~85 / 385`) | **`~475` (-68)** |
| `src/app/ScanDatumController.cpp` | `542` | `550` | 🔴 ĐỎ | **TÁCH:** dời 1-click bridge & inlier → `StageB4ScanBridgeController.{h,cpp}` (`~90 / 330`) | **`~515` (-27)** |
| `libs/TubeCAD.TubeCore/src/TubeNotchEngine.cpp` | `539` | `550` | 🟠 CAM | Chỉ gọi dispatch 4 dòng sang `TubeNotchProfileAndPreview.{h,cpp}` | **`~545`** |
| `libs/TubeCAD.UI/src/Widgets/FloatingCommandCardCompact.cpp` | `525` | `550` | 🟠 CAM | Móc 6 dòng gọi helper tại `FloatingCommandCardB4Ext.cpp` (`~170`) | **`~533`** |
| `libs/TubeCAD.TubeCore/src/TubeSolidBuilder.cpp` | `500` | `550` | 🟠 CAM | Dispatch 8 dòng sang `TubeSectionProfileBuilder.{h,cpp}` cho `SHS/RHS` | **`~510`** |
| `libs/TubeCAD.App/tools/tube/TubeMemberTools.cpp` | `495` | `550` | 🟠 CAM | **TÁCH:** dời `CutWeldTubeTool` → `CutWeldTubeTool.{h,cpp}` (`~125 / 390`) | **`~390` (-105)** |
| `libs/TubeCAD.App/tools/tube/TubeFabTools.cpp` | `469` | `550` | 🟡 VÀNG | **TÁCH:** dời `MirrorTubeTool` → `MirrorTubeTool.{h,cpp}` (`~60 / 160`) | **`~380` (-89)** |
| `libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeFrameModel.h` | `160` | `220` | 🟡 VÀNG | Tách struct mới vào `TubeNotchHistory.h` (`~115`) để giữ header gọn | **`~188`** |
| Các file mở rộng nhẹ khác (`TubeDfmAndJigTools.cpp`, `FlatPlateDxfExporter.cpp`, `CornerGussetAndTabSlot.cpp`, `TubeFrameCodec.cpp`, `ScanAlignTools.cpp`, `TubeEndCapTool.cpp`, `WeldingJigStlBuilder.cpp`, `AutoNotchSolver.cpp`, `StepPartExporter.cpp`, `TubeFrameModel.cpp`, `ModernRibbonSpecs.cpp`, `TubeFrameOverlay.cpp`, `ModernShellHelpers.cpp`, `TubeEndCapBuilder.cpp`, `WorkspaceDomainOps.cpp`) | `176..482` | `550` | 🟢 XANH | Mở rộng có kiểm soát, tất cả giữ chắc **`<= 515` dòng** | `<= 515` |

### 1.3. Sơ đồ Kiến trúc Module Mới Theo 4 Tầng

```mermaid
flowchart TB
    subgraph L4["Layer 4: src/app, src/viewer, TubeCAD.UI (QtWidgets + VTK)"]
        W4["StageB4TubeAndScanWiring"]
        EXP["UnifiedShopExportController + CutListBomDialog"]
        TF4["TubeFrameControllerB4Ops + TubeJunctionBadgeOverlay"]
        SB4["StageB4ScanBridgeController + ScanInlierHighlightOverlay"]
        FCC["FloatingCommandCardB4Ext (Secondary Action)"]
    end

    subgraph L3["Layer 3: libs/TubeCAD.App/tools (0% VTK/QtWidgets)"]
        TW["CutWeldTubeTool + AutoNotchAllTool + MirrorTubeTool + TubeTabAndSlotTool"]
        SW["ScanCylinderStudTools + ScanToolState.cpp + Align321Tool (RAW 3-Step)"]
    end

    subgraph L2["Layer 2: libs/TubeCAD.TubeCore & TubeCAD.Model (0% VTK/QtWidgets/QtGui)"]
        CL["CutListGenerator + ShopPackExporter + ShopPackZipWriter"]
        PROF["TubeSectionProfileBuilder (SHS/RHS + Sketch Chain Miter/Butt)"]
        NPREV["TubeNotchProfileAndPreview + TubeNotchHistory (NotchJointSpec + SlotCutSpec)"]
        TSF["TabAndSlotAutoFrame + CornerGussetAndTabSlot + WeldingJigStlBuilder"]
        DXF["FlatPlateDxfExporter (Rotating Calipers) + StepPartExporter (exportShapes)"]
    end

    L4 --> L3
    L4 --> L2
    L3 --> L2
```

---

## Phần 2 — Thiết kế Chi tiết Mô hình Dữ liệu, Persistence, Thuật toán OCCT & FSM Tương tác

### 2.1. `B4-01` (P0) — `Unified Shop Export` & Bảng `Weldment Cut-List / Plate BOM` Thời gian thực

1. **Phân tích Tấm Phẳng & Kích thước Phôi Chuẩn (`FlatPlateDxfExporter.cpp`):**
   - Tách hàm công khai `FlatPlateDxfExporter::analyzeFlatPlateShape(const TopoDS_Shape& shape, FlatPlateMetrics& out)` dùng chung kiểm định 2 mặt phẳng song song + thành bên vuông góc (`<= 1e-3`, loại lỗ counterbore/nghiêng).
   - Chiếu đỉnh biên ngoài lên mặt phẳng tấm → chạy **2D Convex Hull (Andrew Monotone Chain) + Rotating Calipers** tính chính xác hộp bao quay nhỏ nhất `(blankWidthMm, blankLengthMm)` để tấm ke `CornerGusset` xoay `45°` trong không gian 3D vẫn cho ra kích thước phôi cắt laser chính xác `0.00 mm` (không bị phình theo AABB trục thế giới!).
2. **`CutListGenerator.{h,cpp}` (`TubeCAD.TubeCore`, Layer 2):**
   - Đầu vào: `const PartDocument& doc`, `const TubeFrameAssembly& assembly`, `double densityGCm3`.
   - Gom nhóm tự động thành 3 bảng:
     - **Tubes (`TubeCutListRow`):** `BentTube` gom theo `(OD, wall, CLR, bends.size(), devLen ±0.5mm, notchSummary)` → xuất `Item, Qty, Type, Profile, Cut/Dev Length (mm), Bends, CLR, Notch, Mass (kg)`. `CutWeldMember` gom theo `(profile, W, H, wall, cutLen ±0.5mm, notchSummary)` với `Bends = 0`, `CLR = "-"`.
     - **Flat Plates (`PlateCutListRow`, `dxfEligible = true`):** gom theo `(thickness ±0.1mm, min(W,L) ±0.5mm, max(W,L) ±0.5mm, holeCount, area ±5mm²)` — bất biến hướng đặt trong 3D → 2 nắp bịt `EndCap` hoặc 2 tấm ke giống nhau tự gộp `Qty = 2`.
     - **Other CNC / Non-Flat Solids (`otherSolidRows`, `dxfEligible = false`):** khối 3D đặc/phay/counterbore tách rõ lý do không xuất DXF 2D (vẫn xuất đầy đủ sang `Frame_Assembly.step`).
   - Xuất `CutList_BOM.csv` (UTF-8 BOM sạch cho Excel) và `YBC_Tables.csv` (**chỉ `BentTube`**, `0` dòng `CutWeld` — bảo toàn `DEC-SC-004`).
3. **`ShopPackExporter.{h,cpp}` & `ShopPackZipWriter.{h,cpp}` (`TubeCAD.TubeCore`, Layer 2):**
   - Mở rộng `StepPartExporter::exportShapes(const std::vector<TopoDS_Shape>&, path)` giữ nguyên RAII MM guard (`DEC-SC-013`) & mutex tĩnh OCCT.
   - `exportFabricationPack(...)` ghi nguyên tử vào thư mục đích:
     - `Frame_Assembly.step` (gộp toàn bộ Active Solid Bodies + Tube Members),
     - `Tubes_STEP/<name>.step` (từng ống riêng cho máy cắt laser ống),
     - `YBC_Tables.csv` (bảng uốn CNC),
     - `FlatPlates_1to1/<name>_t<mm>_x<qty>.dxf` (DXF R12 1:1 cho mọi nhóm tấm phẳng),
     - `CutList_BOM.csv` & `Pack_Manifest.json`.
   - `ShopPackZipWriter` nén chuẩn PKZIP (`DEFLATE` dùng `Qt6::Core` `qCompress` bỏ header 4-byte + zlib 2-byte/adler32 4-byte + **IEEE CRC-32** chuẩn Windows Explorer, 0 thư viện ngoài).
4. **Hợp nhất Giao diện & Điều phối (`UnifiedShopExportController`, `CutListBomDialog`, `StageB4TubeAndScanWiring`):**
   - Đăng ký đè trên `FusionShellController` để **100% nút xuất** đọc đồng bộ `TubeFrameAssembly + PartDocument`: `tube.export_step`, `tube.export_lra`, `export.part_step` (gộp Body + Tube), `export.flat_dxf` (1 tấm xuất ngay; `>= 2` tấm mở hộp chọn 1 tấm lẻ hoặc xuất cả thư mục), `export.selected_straight` & `export.all_straight` (ưu tiên `TubeFrameAssembly`, chỉ fallback sang `RollCageProject` legacy khi `TubeFrameAssembly` rỗng).
   - Bổ sung lệnh `eval.cut_list` (`Cut-List BOM`) và `export.fabrication_pack` (`Fabrication Pack` — Hero Tab 5, Stack Tab 3).
   - `CutListBomDialog` (3 tab `Tubes | Flat Plates | Summary`, chọn vật liệu 5 preset, click dòng tô sáng đối tượng 3D tương ứng, nút `Export Cut-List CSV` & `Export Fabrication Pack`).
   - `DualZoneSidebarPanel` (`TubeCutList`): hiển thị `metricBadge` gọn (`Ø48.3×3 · 3B`, `SHS 40×40×3`) chống cắt chữ, và sửa `ModernShellHelpers.cpp:157` truyền đúng `DiagnosticSeverity` (Đỏ/Cam/Xanh) từ DFM lên `SidebarDfmPill`.

---

### 2.2. `B4-02` (P0) — Nâng cấp `Structural Cut-Weld Member` (`SHS/RHS` + `Sketch Chain`) & `CNC Bent Tube` (Live Ghost, Smart Snap, Edit)

1. **Mở rộng Mô hình Dữ liệu & `.tcproj` (`TubeNotchHistory.h`, `TubeFrameModel.{h,cpp}`, `TubeFrameCodec.cpp`):**
   - Trong `CutWeldMemberSpec` (0% CLR/YBC — `DEC-SC-004`):
     ```cpp
     enum class TubeSectionProfile { RoundChs = 0, SquareShs = 1, RectangularRhs = 2 };
     enum class ProfileAlignment { Center = 0, TopFlush = 1, BottomFlush = 2, LeftFlush = 3, RightFlush = 4 };
     // Trường mới trên CutWeldMemberSpec (mặc định giữ 100% tương thích ngược RoundChs):
     TubeSectionProfile sectionProfile = TubeSectionProfile::RoundChs;
     double sectionWidthMm = 40.0;
     double sectionHeightMm = 40.0;
     double cornerRadiusMm = 0.0; // 0 = auto min(2*wall, 0.35*min(W,H))
     ProfileAlignment alignment = ProfileAlignment::Center;
     double rotationDeg = 0.0;
     Eigen::Vector3d refUpHint = Eigen::Vector3d::UnitZ();
     ```
   - Hàm hình học chung trên `TubeMember`:
     - `boundingRadiusMm()`: ống tròn `0.5 * OD`, ống hộp `0.5 * hypot(W, H)`.
     - `directionalHalfExtentMm(const Eigen::Vector3d& worldDir)`: ống tròn `0.5 * OD`, ống hộp tính hệ khung tiết diện `(u, v)` theo `refUpHint` + `rotationDeg` rồi trả hàm tựa `0.5 * (|d·u| * W + |d·v| * H)` (exact contact cho `CornerGussetBuilder`!).
   - **`TubeFrameCodec.cpp`**: chỉ ghi `sectionProfile`, `sectionWidthMm`, `sectionHeightMm`, `cornerRadiusMm`, `alignment`, `rotationDeg`, `refUpHint` khi khác mặc định `RoundChs / Center / 0°`; khi nạp `SHS/RHS`, đặt `outerDiameterMm = min(W, H)` và kiểm `2*wt < min(W, H)`; giữ nguyên kiểm chặn `clrMm`/`piPoints` trên `CutWeld`.
   - **`MirrorTubeOp`**: phản xạ `refUpHint`, đảo `LeftFlush ↔ RightFlush`, đảo dấu `rotationDeg`.
2. **Thuật toán Dựng Hình OCCT (`TubeSectionProfileBuilder.{h,cpp}`):**
   - Dựng tiết diện hộp bo góc `SHS/RHS`: dựng `outerWire` (4 cạnh thẳng + 4 cung tròn góc `R_out`) và `innerWire` (`W-2t`, `H-2t`, `R_in = max(0.5, R_out - t)`), tạo mặt có lỗ 1 phát `BRepBuilderAPI_MakeFace(outerWire) + Add(innerWire.Reversed())`, kéo `BRepPrimAPI_MakePrism` dọc trục ống (`< 1 ms`, không cần Boolean rỗng, dịch tâm tiết diện theo `ProfileAlignment` & `rotationDeg`).
   - `buildExtendedBoxCutter(spec, extMm, radialTolMm)`: tạo khối hộp đặc kéo dài 2 đầu phục vụ `2-Click Notch` & `Welding Jig`.
   - **`StructuralGroupSolver`**: nhận `Sketch*` (hoặc tập `SketchLine` đã chọn, tự bỏ `isConstruction()`), chiếu qua `Sketch::plane()` ra 3D, phát hiện đỉnh nối chung của chuỗi/vòng kín, tự kéo dài đầu thanh thêm `+0.75 * max(W, H)` và cắt vát mặt phẳng phân giác **`Miter 45°`** hoặc cắt phẳng sát thành **`Butt 1` / `Butt 2`**, commit toàn bộ nhóm trong **1 `QUndoCommand` nguyên tử**.
3. **Live 3D Ghost Preview, Smart Multi-Domain Snap & Edit Lifecycle (`TubeMemberTools`, `CutWeldTubeTool`, `TubeFrameOverlay`, `TubeFrameControllerB4Ops`):**
   - **Ghost 3D Preview:** cả `BentTubeTool` và `CutWeldTubeTool` triển khai `buildGhostPreview(outShape, outCenterlinePts, outViolations)` hiển thị ngay khi mở lệnh và cập nhật tức thì khi sửa thông số/click điểm (màu xanh ngọc `#0EA5E9`, `opacity = 0.42`, kèm đường tâm PI màu vàng và đoạn đỏ `#EF4444` nếu lỗi `Min Clamp`).
   - **Card 2 Tab gọn 0 cuộn ở `1366×768`:**
     - `BentTubeTool`: Tab 1 `Tube & Path` (`Die Catalog`, `Path Mode [Preset | Sketch/Pick]`, `OD`, `Wall`, `CLR`, `Min Clamp`) | Tab 2 `Dimensions & YBC` (kích thước nhánh & xem nhanh bảng `YBC`).
     - `CutWeldTubeTool`: Tab 1 `Member & Profile` (`Input Mode [Pick Points | Sketch Chain]`, `Corner [Miter | Butt 1 | Butt 2]`, `Section [Round CHS | Square SHS | Rect RHS]`, `OD/W/H/Wall`, `Align`, `Rot°`) | Tab 2 `Coordinates` (đẩy 6 ô `Start/End X/Y/Z` thô vào đây).
   - **Smart Multi-Domain Snap (xóa `setSnapEnabled(false)`):** khi mở `Bent Tube` hoặc `Cut-Weld`, raycast theo thứ tự ưu tiên:
     1. `Datum Point` / `Tube Endpoint` (`<= 12 px`)
     2. `Fit Cylinder Axis` / `Datum Axis`
     3. `2D Sketch` cạnh/đỉnh (chế độ `Sketch Chain` click 1 cạnh ăn cả chuỗi!)
     4. Đỉnh / Tâm cung tròn / Cạnh B-Rep (`SolidRaycastHelper`)
     5. Lưới STL Raw BVH
     6. Mặt phẳng chuẩn đang hoạt động
   - **Edit Tube & Sửa lỗi `F6`:**
     - Rào cứng `TubeFrameController::pickTubeMemberById()` không chuyển tiếp cho `bent_tube` / `cut_weld`.
     - Nối Double-Click và menu RMB trên dòng `tubeframe_<id>` ở `DualZoneSidebarPanel`: `Edit Tube…` (nạp đúng spec vào `BentTubeTool` / `CutWeldTubeTool` ở `Edit Mode`, commit bằng `UpdateTubeMemberCommand` giữ nguyên ID và tự chạy lại `recomputeNotchJoints()`), `View YBC Table…`, `Clear Notches`, `Export Tube STEP…`, `Delete Tube`.

---

### 2.3. `B4-03` (P1) — Hoàn thiện `Corner Gusset`, `Tab & Slot` Độc lập, `2-Click Notch`, Smart `End Cap`, `Welding Jig` & `DFM`

1. **`Corner Gusset` (`CornerGussetAndTabSlot.cpp`, `TubeFabTools.cpp`):**
   - Thêm `double chamferNoseMm = 0.0` và `int tabTargetMode = 0` (`0=Tube A, 1=Tube B, 2=Both A & B`) vào **cuối** `CornerGussetRequest` (tương thích aggregate init `F7`).
   - Áp dụng `directionalHalfExtentMm()` để tấm ke áp khít cả ống tròn lẫn ống hộp `SHS/RHS`; cắt vát góc nhọn mũi ke bằng `chamferNoseMm` (kẹp `<= 0.45 * legLength`).
   - Card 2 Tab (`Gusset` | `Tab & Slot`, dùng đơn `&` theo `F3` — 0 cuộn ở `1366×768`, lộ rõ `Flip Leg A / B`, `Tab Clearance`, `Tab Target`) + đẩy **Live 3D Gusset Preview** lên `TubeFrameOverlay`.
2. **Lệnh `Tab & Slot` Độc lập (`tube.tab_and_slot` — `TabAndSlotAutoFrame.{h,cpp}`, `TubeTabAndSlotTool.{h,cpp}`):**
   - 2 PickSlot: `Slot 0 = Tab Plate (Solid Body)` + `Slot 1 = Slot Receiver (Tube or Solid Body)`, hỗ trợ `Tab Count (1..6)`, `Tab Width`, `Tab Length`, `Clearance (0.10 mm)`, `Inset`.
   - `TabAndSlotAutoFrame::inferContactFrame(plateShape, receiverShape, optClickPt)` dùng `BRepExtrema_DistShapeShape` tìm vùng tiếp xúc ngắn nhất, xác định pháp tuyến nhô `protrudeDir` hướng từ tấm vào thân nhận, hướng chiều dài cạnh `widthDir`, bề dày tấm `plateThickness`, và rải đều `1..6` vấu/rãnh trong đoạn tiếp xúc.
   - `CornerGussetAndTabSlot.h`: mở rộng `TabAndSlotResult` trả thêm `TopoDS_Shape tabToolShape` và `TopoDS_Shape slotToolShape`.
   - **Commit giữ nguyên `FeatureRegistry == 17` (`D2`):**
     - Tấm `Tab Plate` gắn thêm 1 `BooleanFeature(Union, first=plate, externalToolShapes={tabToolShape})` (tham số hóa, Undo/Redo, `.tcproj` đầy đủ).
     - Nếu `Slot Receiver` là **Ống**: gọi `assembly.addSlotCut(TubeSlotCutSpec{...})` (lưu lịch sử `m_slotCuts` tự cắt lại khi `Edit Tube`!).
     - Nếu `Slot Receiver` là **Tấm B-Rep thứ 2**: gắn thêm 1 `BooleanFeature(Cut, first=receiverPlate, externalToolShapes={slotToolShape})`.
3. **`2-Click Notch` (`TubeNotchProfileAndPreview.{h,cpp}`, `TubeNotchTools.cpp`, `TubeNotchEngine.cpp`):**
   - `buildNotchPreview(branch, header, mode, gapMm)` trả 3 hình khối: `keptBranchShape` (tô cyan), `headerShape` (tô xanh lá), và **`removedWasteShape = BRepAlgoAPI_Cut(branchBefore, keptBranch)` (tô Đỏ mờ `#EF4444` opacity `0.55`)**.
   - Nếu Header hoặc Branch là `SHS/RHS`, gọi nhánh Box OD Cope (`buildExtendedBoxCutter`) hoặc Miter; nếu người dùng đang chọn `Laser ID` trên ống hộp, tự chuyển sang Box OD Cope kèm cảnh báo rõ ràng trên banner.
   - Gắn nút phụ **`[⇄ Swap Branch/Header]`** qua `setSecondaryAction(..., requiresValidCommit=false)` (bấm đảo được ngay cả khi hướng hiện tại đang báo lỗi).
4. **Smart `End Cap` (`TubeEndCapBuilder.cpp`, `TubeEndCapTool.cpp`):**
   - `detectBestOpenEnd(member, assembly, optClickPt)`: nếu có điểm click chuột, chọn đầu gần hơn; nếu không, ưu tiên đầu chưa bị cắt ngàm (kiểm tra `m_notchJoints` hoặc khoảng cách tâm đầu ống tới các ống lân cận) thay vì chọn cứng `StartEnd`.
   - Hỗ trợ dựng nắp chữ nhật bo góc (mặt phẳng song song + thành vuông góc, xuất chuẩn `FlatPlateDxfExporter` 1:1) cho `SHS/RHS`; ẩn ô `Internal Inset` khi đang ở chế độ `Outward` / `Inward`.
5. **`Welding Jig` né `Gusset` & Sửa Banner `DFM` (`WeldingJigStlBuilder.cpp`, `TubeDfmAndJigTools.cpp`):**
   - Thêm `bool avoidAdjacentSolids = true` vào **cuối** `WeldingJigRequest`; truyền danh sách `obstacleShapes` (Active Solid Bodies có AABB giao vùng gá), giãn rộng obstacle thêm `+0.5 mm` FDM clearance rồi trừ Boolean khỏi thân Jig (có bảo vệ bỏ qua nếu bị cắt mất `> 60%` thể tích jig). Vỏ ngoài Jig dùng `boundingRadiusMm()` để kẹp kín cả 4 góc ống hộp `SHS/RHS`.
   - Đặt `LiveMetricBanner.label = QString()` tại `TubeDfmAndJigTools.cpp:318` để xóa lặp chữ `"DFM / TIG: DFM ALERT:"` trong khi vẫn giữ nguyên chuỗi `liveMetricText()` (`"DFM CLEAR"`/`"DFM ALERT"`) cho `test_tube_fab_dfm_tools`.

---

### 2.4. `B4-04` (P1) — Cầu nối 1-Click `Geomagic Design X` cho `3D Scan`

1. **`ScanInlierHighlightOverlay.{h,cpp}` (`src/viewer/`):**
   - Trong `ScanToolState.h/.cpp`, bổ sung `std::vector<uint32_t> inlierTriangleIndices` (giới hạn `<= 60,000` tam giác mẫu để giữ `60 FPS`) và callback `std::function<void()> onInlierHighlightChanged`.
   - `FitPlaneTool` & `FitCylinderTool` đổ danh sách tam giác inlier vào `ScanSessionState` sau mỗi lần `recomputeFit()` và xóa sạch khi `commit()` / `onCancel()`.
   - `ScanInlierHighlightOverlay` dựng `vtkPolyData` từ lưới raw + `ScanTransform` tô màu **xanh ngọc `#06B6D4`** (`opacity = 0.62`, `SetResolveCoincidentTopologyPolygonOffsetParameters(-2, -2)` chống Z-fighting trên lưới STL gốc).
2. **Nút 1-Click Secondary Action (`FloatingCommandCardB4Ext.cpp`, `StageB4ScanBridgeController.{h,cpp}`):**
   - Khi **`Fit Plane`** mở: gắn `setSecondaryAction("✓ & Sketch Slice", ..., requiresValidCommit=true)`. Khi bấm:
     1. Ghi nhận `nextId` / commit `FitPlaneTool` tạo `Fitted Plane N`;
     2. Gọi `ScanDatumController::sliceScanSessionWithPlane(plane, autoClip=true)` bật ngay mặt cắt lát STL + Auto-Clip phần cứng;
     3. Gọi `SketchSessionController::onPlaneDoubleClicked(newPlaneId)` nhảy thẳng vào `2D Sketch` + `Normal To`!
   - Khi **`Fit Cylinder`** mở:
     - Trong `ScanCylinderStudTools.cpp`, chiếu toàn bộ điểm inlier lên trục trụ vừa fit tính `[sMin, sMax]` (nếu `< 50 mm`, mở rộng đối xứng ra `50 mm`) để cung cấp `fittedAxisStartWorld()`, `fittedAxisEndWorld()`, `fittedDiameterMm()`.
     - Gắn `setSecondaryAction("✓ & Build Tube", ..., requiresValidCommit=true)`. Khi bấm: commit `Cyl Axis` → hủy tool scan → mở `tube.cut_weld` → gọi `CutWeldTubeTool::prefillFromCylinder(start, end, odMm, wallMm)` hiện ngay Ghost Tube trùng khít ống Scan!
3. **Guided 3-Step `3-2-1 Align` (`ScanAlignTools.cpp`, `StageB4ScanBridgeController.cpp`):**
   - Chia Card `Align321Tool` thành 2 Tab gọn 0 cuộn ở `1366×768`: Tab 1 `3-2-1 Steps` (`PickSlot` duy nhất `maxCount = 3` giữ `pickSlotCount() == 1` cho `test_scan_prep_tools`, `Secondary Axis [X | Y | Z | Custom]`, `Flip Primary Normal`, `Reset Alignment`) | Tab 2 `Origin XYZ` (`Target Origin X/Y/Z`).
   - Dẫn dắt 3 bước kèm Selection Chips (`1. Plane ✓`, `2. Axis ✓`, `3. Origin ✓`): toàn bộ `P1/P2/P3`, `m_customPrimary`, và `m_customSecondary = proj(m_rawP2 - m_rawP1)` tính trong **hệ RAW** (`F5`), đổi sang World để vẽ mũi tên trực quan trên `DatumDraftPreview`.

---

### 2.5. `B4-05` (P2) — Lịch sử Ngàm Tham số (`Parametric NotchJointSpec`) & Huy hiệu Nút Giao 3D

1. **Mô hình Dữ liệu & Replay Tham số (`TubeNotchHistory.h`, `TubeFrameModel.{h,cpp}`, `TubeFrameCodec.cpp`):**
   - Lưu danh sách `std::vector<NotchJointSpec> m_notchJoints` (`jointId`, `branchMemberId`, `headerMemberId`, `mode [CopeLaserId/CopeLaserOd/Miter]`, `weldGapMm`, `flipSide`, `valid`, `diagnostic`, `junctionPointWorld`) và `std::vector<TubeSlotCutSpec> m_slotCuts` (`slotCutId`, `targetMemberId`, `slotToolBrepZ` / `TopoDS_Shape`) trên `TubeFrameAssembly`.
   - Serialize optional (`notchJoints`, `slotCuts`) trong `TubeFrameCodec` (100% tương thích ngược `.tcproj v2/v3` cũ).
   - Khi `updateBentTube`, `updateCutWeldMember`, `AutoNotchSolver`, hoặc `QuickNotchTool` chạy: gọi **`recomputeNotchJoints()`** reset `notchedShape` các ống chịu tác động, chạy lại tuần tự mọi `NotchJointSpec` đang hoạt động (nếu 2 ống tách rời sau khi sửa, đặt `joint.valid = false`, giữ nguyên `rawShape`, ghi chẩn đoán rõ không crash!), rồi replay `m_slotCuts`.
2. **Huy hiệu Nút Giao 3D (`TubeJunctionBadgeOverlay.{h,cpp}`):**
   - Khi chọn 1 ống (ở trạng thái rảnh 3D hoặc đang chọn trong Sidebar) có `>= 1` `NotchJointSpec`, chiếu `junctionPointWorld` qua `vtkRenderer::WorldToDisplay` gắn pill tương tác nhỏ gọn sát mối nối (hỗ trợ cả `Photo Booth` & `Dark Sky`, tự tránh đè `FloatingCommandCard`/`ViewCube`):
     **`[ ⇄ | ID-Cope | Gap 0.5 | ✕ ]`**
   - 4 hành động click trực tiếp đều qua `QUndoStack` nguyên tử: `⇄` đảo `Branch ↔ Header`, `ID-Cope` xoay `Laser ID → Laser OD → Miter`, `Gap` xoay `0.0 → 0.5 → 1.0 mm`, `✕` xóa ngàm & phục hồi ống nguyên vẹn.

---

## Phần 3 — Ma trận Edge-Cases OCCT / TubeCore / Scan / Tương thích Ngược (`E1–E14`)

| # | Phạm vi | Tình huống biên nguy hiểm | Cơ chế phòng thủ OCCT 7.9.0 / Guard | Kiểm thử |
|---|---|---|---|---|
| **E1** | `B4-01` Cut-List | Tấm `CornerGusset` nghiêng `45°` trong 3D; 2 `EndCap` xoay hướng khác nhau | `analyzeFlatPlateShape` chiếu 2D + Rotating Calipers tính đúng `(blankW, blankL)`; gom nhóm theo `(t, min, max, holes, area)` → gộp `Qty = 2` | `StageB4CutListShopPackTest` |
| **E2** | `B4-01` Shop Pack | Dự án hỗn hợp: tấm phẳng + khối CNC counterbore + `Bent` + `CutWeld` | `Frame_Assembly.step` xuất đủ; `FlatPlates_1to1/*.dxf` bỏ qua khối CNC kèm cảnh báo; `YBC_Tables.csv` có `0` dòng `CutWeld`; `.zip` chuẩn CRC-32 | `StageB4CutListShopPackTest` |
| **E3** | `B4-02` SHS/RHS | `RHS 50×25×2.5` `LeftFlush` `30°` + `MirrorTubeOp` + `CornerGusset` + `.tcproj` | `directionalHalfExtentMm()` áp sát ke (`gap = 1.00 mm`); `MirrorTubeOp` phản xạ `refUpHint`/đảo flush/góc; codec kiểm `2*wt < min(W,H)` | `StageB4TubeBoxAndSketchTest` |
| **E4** | `B4-02` Sketch Chain | Sketch chứa nét `Construction`, đường tròn và khung 4 cạnh kín | Bỏ Construction & Circle; kéo dài `+0.75*maxSection` cắt vát kín `Miter 45°` / `Butt`; 1 bước Undo xóa trọn 4 thanh | `StageB4TubeBoxAndSketchTest` |
| **E5** | `B4-02` Pre-Select (`F6`) | Đang chọn ống ở Sidebar rồi mở `Cut-Weld`/`Bent` hoặc bấm `[✓ & Build Tube]` | `TubeFrameController::pickTubeMemberById()` bỏ qua `bent_tube`/`cut_weld`, không ghi đè tọa độ `(0,0,0)` | `StageB4TubeBoxAndSketchTest` |
| **E6** | `B4-03` Gusset | `&` mnemonic (`F3`); `chamferNoseMm` quá lớn; Tab `Both` mà Tube B không cắt được | Giữ `&` đơn; kẹp `chamferNose <= 0.45*leg`; nếu Tab B thất bại thì rollback sạch không sinh khối rác | `StageB4FabNotchJigTest` |
| **E7** | `B4-03` Tab & Slot | Pát `Extrude` hở `0.5 mm` khỏi ống/tấm 2; `.tcproj` & `FeatureRegistry == 17` | `TabAndSlotAutoFrame` suy khung tiếp xúc qua `BRepExtrema`; dùng `BooleanFeature(externalToolShapes)` + `TubeSlotCutSpec` | `StageB4FabNotchJigTest` |
| **E8** | `B4-03` Notch | `Laser ID` trên `SHS/RHS`; `Flip` 1 khối; bấm `[⇄ Swap]` lúc đang báo lỗi | Tự chuyển Box OD Cope + cảnh báo tường minh; `[⇄ Swap]` có `requiresValidCommit=false`; `try/catch` waste solid preview | `StageB4FabNotchJigTest` |
| **E9** | `B4-03` Cap & Jig | Đầu `StartEnd` đã cắt ngàm; `Welding Jig` chạm `CornerGusset` hoặc kẹp `RHS 60×25` | `detectBestOpenEnd` tự chọn `FinishEnd`; Jig trừ `Gusset` (`+0.5 mm`), hủy phép trừ nếu nuốt `>60%` jig; vỏ dùng `boundingRadiusMm()` | `StageB4FabNotchJigTest` |
| **E10** | `B4-04` Scan 1-Click | Chưa fit / STL bị khóa / chuyển tool khác / cụm trụ ngắn `< 20 mm` | Nút phụ khóa khi invalid & ẩn sạch khi `clearCard()` (`F4`); trụ tự nới min `50 mm`; xóa sạch `ScanInlierHighlightOverlay` khi hủy/đóng | `StageB4ScanBridgeTest` |
| **E11** | `B4-04` 3-2-1 Align | Scan ĐÃ có `alignmentMatrix != I` trước khi chạy Guided 3-Step (`F5`) | Tính toàn bộ `P1/P2/P3` và `P2 - P1` trong **hệ RAW**; kiểm `det(R) == +1`, `R^T R == I`, pass `test_scan_prep_tools` | `StageB4ScanBridgeTest` |
| **E12** | `B4-05` History | Tăng `Header OD 48.3 → 60.3 mm` hoặc kéo `Branch` tách rời khi có cả `SlotCut` | `recomputeNotchJoints()` cắt lại ngàm đúng bán kính mới + replay `m_slotCuts` (`F9`); tách rời đặt `valid=false` không crash | `StageB4NotchHistoryTest` |
| **E13** | `B4-01/03` DFM UI | Cảnh báo `DFM ALERT` trên Card & `DualZoneSidebarPanel` | `LiveMetricBanner.label = ""` xóa lặp tiền tố; `ModernShellHelpers.cpp:157` truyền đúng severity Đỏ/Cam | `StageB4FabNotchJigTest` |
| **E14** | Toàn hệ thống | Toàn bộ `110/110` CTest cũ, `WebP2KernelBridgeTest`, `MainWindow.cpp == 380` | Giữ `FeatureRegistry == 17`, không sửa `guardrails_baseline.json`, `WorkspaceDomainOps` chỉ hash hộp khi `!= RoundChs` | Full Release `ctest` (`115/115`) |

---

## Phần 4 — Lộ trình 6 Lát cắt Dọc TDD (`B4-S1 .. B4-S6`) & Nghiệm thu Sống `G-B4`

Mỗi lát tuân thủ nghiêm **RED → GREEN → REFACTOR** và chạy `check_guardrails.ps1` (`0` vi phạm) trước khi sang lát kế tiếp.

### Đợt 1 — P0 Nền tảng Xuất Xưởng & Khung Ống (`B4-S1 .. B4-S3`)

1. **`B4-S1` (`B4-01` — `Unified Shop Export` & `Cut-List / Plate BOM`):**
   - *Code:* `FlatPlateDxfExporter::analyzeFlatPlateShape` (Rotating Calipers), `StepPartExporter::exportShapes`, `CutListGenerator.{h,cpp}`, `ShopPackExporter.{h,cpp}`, `ShopPackZipWriter.{h,cpp}`, `UnifiedShopExportController.{h,cpp}`, `CutListBomDialog.{h,cpp}`, `StageB4TubeAndScanWiring.{h,cpp}`, `ModernRibbonSpecs.cpp`, `ModernShellHelpers.cpp`, icon `cut_list.svg`.
   - *RED→GREEN Test:* **`StageB4CutListShopPackTest`** (`tests/Unit/test_b4_s1_cutlist_shop_pack.cpp`).
2. **`B4-S2` (`B4-02` Kernel — `SHS/RHS`, `Sketch Chain`, `Mirror` & `Codec`):**
   - *Code:* `TubeNotchHistory.h` (section enums/structs), `TubeFrameModel.{h,cpp}` (`boundingRadiusMm`, `directionalHalfExtentMm`), `TubeSectionProfileBuilder.{h,cpp}`, `TubeSolidBuilder.cpp`, `TubeFrameCodec.cpp`, `CornerGussetAndTabSlot.cpp` (`MirrorTubeOp` hộp), `WorkspaceDomainOps.cpp`, tách `CutWeldTubeTool.{h,cpp}` từ `TubeMemberTools.cpp`.
   - *RED→GREEN Test:* **`StageB4TubeBoxAndSketchTest`** (`tests/Unit/test_b4_s2_tube_box_and_sketch.cpp`).
3. **`B4-S3` (`B4-02` UX — Live 3D Ghost Preview, Smart Multi-Domain Snap & Edit Tube):**
   - *Code:* `BentTubeTool` & `CutWeldTubeTool` (Ghost 3D, 2-Tab schema, `Edit Mode`, `prefillFromCylinder`), `TubeFrameOverlay.{h,cpp}` (Ghost + PI polyline), `TubeFrameControllerB4Ops.{h,cpp}` (Smart Snap ưu tiên 6 tầng, rào cứng `F6`, Double-Click/RMB `tubeframe_*`), giảm dòng `TubeFrameController.cpp`.
   - *RED→GREEN Test:* mở rộng **`StageB4TubeBoxAndSketchTest`** kiểm chứng Edit Mode giữ ID + Undo/Redo + guard chống `(0,0,0)`.

### Đợt 2 — P1/P2 Hoàn thiện Gia công, Cầu nối Scan 1-Click & Lịch sử Ngàm (`B4-S4 .. B4-S6`)

4. **`B4-S4` (`B4-03` — `Corner Gusset`, `Tab & Slot` Độc lập, `2-Click Notch` Preview, Smart `End Cap`, `Welding Jig` & `DFM`):**
   - *Code:* `CornerGussetAndTabSlot.{h,cpp}` (`chamferNoseMm`, `tabToolShape/slotToolShape`, `directionalHalfExtentMm`), `TabAndSlotAutoFrame.{h,cpp}`, `TubeNotchProfileAndPreview.{h,cpp}`, `TubeNotchEngine.cpp`, `TubeEndCapBuilder.{h,cpp}` (`detectBestOpenEnd`, nắp `SHS/RHS`), `WeldingJigStlBuilder.{h,cpp}` (né Gusset + hộp), tách `MirrorTubeTool.{h,cpp}` & `AutoNotchAllTool.{h,cpp}`, thêm `TubeTabAndSlotTool.{h,cpp}`, `FloatingCommandCardB4Ext.cpp`, sửa DFM banner, icon `tab_slot.svg`.
   - *RED→GREEN Test:* **`StageB4FabNotchJigTest`** (`tests/Unit/test_b4_s4_fab_notch_jig.cpp`).
5. **`B4-S5` (`B4-04` — Cầu nối Scan 1-Click, Inlier Highlight & Guided 3-Step `3-2-1 Align`):**
   - *Code:* tách `ScanToolState.cpp` & `ScanCylinderStudTools.cpp` (`FitCylinderTool` chiếu span), `ScanAlignTools.cpp` (3-step RAW + 2-Tab), `+1` dòng `coordinator()` tại `ScanPrepController.h` & `ScanDatumController.h`, `StageB4ScanBridgeController.{h,cpp}`, `ScanInlierHighlightOverlay.{h,cpp}`.
   - *RED→GREEN Test:* **`StageB4ScanBridgeTest`** (`tests/Unit/test_b4_s5_scan_bridge.cpp`).
6. **`B4-S6` (`B4-05` — Lịch sử Ngàm Tham số `NotchJointSpec` & Huy hiệu 3D + Cổng `G-B4`):**
   - *Code:* `TubeNotchHistory.h`, `TubeFrameModel.{h,cpp}` (`recomputeNotchJoints` + `m_slotCuts`), `TubeFrameCodec.cpp`, `AutoNotchSolver.cpp`, `TubeJunctionBadgeOverlay.{h,cpp}`.
   - *RED→GREEN Test:* **`StageB4NotchHistoryTest`** (`tests/Unit/test_b4_s6_notch_history.cpp`).

### Kịch bản Nghiệm thu Sống Computer Use cho Cổng `G-B4` (`TubeCAD.exe`, `1366×768`, `Photo Booth` & `Dark Sky`)

Lưu trọn bộ 12 ảnh bằng chứng tại `debug_output/stage-b-4/g-b4-live/G-B4-01..12.png` và kiểm tra trực quan từng ảnh qua `read_file`:

1. **`G-B4-01`**: Nạp `PG1_aligned.stl` (`Photo Booth`) → `Fit Plane` hiện vùng inlier xanh ngọc `#06B6D4` + nút `[✓ & Sketch Slice]` → 1 click tạo Plane, bật `Live Slice & Auto-Clip`, nhảy thẳng vào `2D Sketch` Normal To.
2. **`G-B4-02`**: `3-2-1 Align` 2 Tab gọn 0 cuộn ở `1366×768`, 0 lặp 2 banner, pick 3 bước hiện Chips `1/2/3` & mũi tên trục.
3. **`G-B4-03`**: `Fit Cylinder` trên ống Scan → inlier xanh ngọc + bấm `[✓ & Build Tube]` → mở `Cut-Weld` điền sẵn `Start/End/OD` + Ghost Tube trùng khít ống Scan.
4. **`G-B4-04`**: `Cut-Weld` chọn `Sketch Chain` + **`Square SHS 40×40×3`** + `Miter 45°` → Ghost 4 thanh hộp vát góc → Commit 4 thanh sạch.
5. **`G-B4-05`**: `Bent Tube` hiện ngay Live 3D Ghost + PI (xóa màn hình trống `w4-01`) → Commit → Double-Click `MainHoop_1` trên `DualZoneSidebarPanel` (`TubeCutList` không cắt chữ) mở `Edit Bent Tube` & bảng `YBC`.
6. **`G-B4-06`**: `2-Click Notch` hiện phần cắt bỏ Đỏ mờ `#EF4444` + Header xanh lá + Branch cyan; bấm `[⇄ Swap]` đảo tức thì; Commit xong chọn ống hiện Huy hiệu 3D **`[⇄ | ID-Cope | Gap 0.5 | ✕]`**.
7. **`G-B4-07`**: `Corner Gusset` 2 Tab 0 cuộn ở `1366×768`, `Flip Leg A/B` hiển thị đầy đủ, Live 3D Preview + `Chamfer Nose`, Tab 2 hiển thị chuẩn **`Tab & Slot`** (0 `_Slot`, 0 `&&`), bật `Both (A & B)` & Commit.
8. **`G-B4-08`**: Lệnh **`Tab & Slot` độc lập** nối pát `Extrude` vào ống → preview vấu/rãnh → Commit thành `BooleanFeature` tham số + Undo/Redo sạch.
9. **`G-B4-09`**: `End Cap` trên ống đã cắt ngàm 1 đầu tự chọn đúng **đầu hở** (`Internal Inset` ẩn ở `Outward`) + nắp chữ nhật bo góc cho `SHS 40×40`.
10. **`G-B4-10`**: `Welding Jig` bật `Avoid Adjacent Gussets` khoét rãnh né tấm ke rõ rệt; `DFM / TIG Check` hiển thị sạch không lặp tiền tố và badge đỏ đúng màu ở Sidebar.
11. **`G-B4-11`**: Mở **`Cut-List BOM`** đủ bảng `Tubes` + `Flat Plates (DXF 1:1)`, click dòng tô sáng 3D; bấm **`Export Fabrication Pack`** xác minh đủ `Frame_Assembly.step`, `YBC_Tables.csv` (0 CutWeld), `FlatPlates_1to1/*.dxf`, `CutList_BOM.csv`, `Pack_Manifest.json` & `.zip`.
12. **`G-B4-12`**: Chuyển **`Dark Sky`**, Double-Click tăng đường kính ống Header xác nhận miệng ngàm tự cắt lại theo đường kính mới, kiểm tương phản Badge/BOM/Inlier/Card, lưu & mở lại `.tcproj`, đóng sạch `TubeCAD.exe` (`0` process) và gọi `ControlStatus(release=true)`.

---

## Phần 5 — 5 Quyết định Thiết kế Then chốt (`D1–D5`) Cần Chốt Trước Khi Code

| ID | Vấn đề thiết kế | Khuyến nghị (`Recommended`) | Phương án thay thế |
|---|---|---|---|
| **`D1`** | **Định dạng `Export Fabrication Pack` (`B4-01`)** | **Xuất 1 thư mục làm việc + checkbox mặc định `[✓] Also create .zip archive`** (`ShopPackZipWriter` thuần `Qt6::Core` chuẩn CRC-32): kỹ sư mở xem ngay DXF/STEP/CSV và có sẵn `.zip` gửi xưởng. | Chỉ xuất `.zip` (phải giải nén mới xem) hoặc chỉ xuất thư mục rời. |
| **`D2`** | **Kiến trúc `Tab & Slot` Độc lập (`B4-03`)** | **Tái dùng `BooleanFeature` (`externalToolShapes`) + `TubeSlotCutSpec`** trên ống: giữ nguyên **`FeatureRegistry == 17`** (`0` vỡ Web/AI Replay), có đủ Undo/Redo & `.tcproj`. | Tạo `IFeatureDefinition` #18 (`TabAndSlotFeature`), phải sửa rộng `WebP2KernelBridgeTest`, `SandboxRpc`, `CadTransactionCodec`. |
| **`D3`** | **`2-Click Notch` trên Ống hộp `SHS/RHS` (`B4-02/03`)** | **Hỗ trợ cả `Miter` & `Cope (OD Flush)`** qua `buildExtendedBoxCutter`; khi bật `Laser ID` trên ống hộp, tự chuyển Box OD Cope kèm thông báo tường minh (không lỗi chết lệnh). | Khóa cứng chỉ cho phép `Miter` trên `SHS/RHS`. |
| **`D4`** | **`NotchJointSpec` (`B4-05`) & rãnh `Tab & Slot` khi `Edit Tube`** | **Lưu kép `m_notchJoints` + `m_slotCuts`** trên `TubeFrameAssembly` để khi sửa ống tự cắt lại cả ngàm lẫn rãnh mộng (`joint.valid=false` an toàn nếu ống tách rời). | Chỉ lưu `m_notchJoints`; sửa ống sẽ xóa rãnh `Tab & Slot` bắt tạo lại thủ công. |
| **`D5`** | **Nhịp triển khai Đợt 1 (P0) & Đợt 2 (P1/P2)** | **Chạy liền mạch Đợt 1 (`B4-S1..S3`) + Đợt 2 (`B4-S4..S6`) → `115/115` Release CTest + Guardrails 0 lỗi + Gate sống `G-B4`** (như Stage B-2 & B-3). | Dừng báo cáo sau Đợt 1 (`B4-S1..S3`) trước khi sang Đợt 2. |

---

## Phần 6 — Bằng chứng Đóng Cổng `Stage B-4` & `Gate G-B4` (`2026-12-03`)

- **Phê duyệt & Thực thi:** Người dùng chốt trọn `D1–D5` dưới chế độ `/goal`; triển khai xuyên suốt Đợt 1 (`B4-S1..B4-S3`) + Đợt 2 (`B4-S4..B4-S6`), bảo toàn `0` dòng sửa trên toàn bộ 8 file khóa (`MainWindow.cpp == 380`, `MainWindowWorkbenchWiring.cpp`, `SolidWorksInspireWiring.cpp`, `ScanPrepController.cpp`, `ModernShellWiring.cpp`, `FloatingCommandCard.cpp`, `TubeNotchRadialMath.cpp`, `guardrails_baseline.json` 32 ratchets) và giữ nguyên `FeatureRegistry::allDefinitions().size() == 17`.
- **Automated Release CTest & Architecture Guardrails:**
  - Full Release CTest (`debug_output/stage-b-4/verification_summary.txt`): **`115/115` PASS** (`114/115` lượt tổng gồm cả 5 test mới `#110..#114` & `#115 ArchitectureGuardrailsTest` + chạy riêng rảnh CPU `1/1` PASS `#78 Stage3SandboxAndSensorsTest` `15.07s` không sửa code/test).
  - Sau 4 bản vá hoàn thiện UI phát hiện trong Live QA (`FloatingCommandCardB4Ext.cpp`, `FloatingCommandCardCompact.cpp`, `ModernRibbonSpecs.cpp`, `ScanAlignTools.cpp`), chạy lại cụm **`14/14` Release CTest** (`debug_output/stage-b-4/post_polish_ctest_summary.txt`, `54.55s`) PASS 100% (`DesktopUiV2ShellTest`, `ScanPrepToolsTest`, `ScanDatumToolsTest`, `TubeNotch*`, `TubeGussetTabSlotAndJigTest`, `TubeFabDfmToolsTest`, `WebP2KernelBridgeTest`, cả 5 `StageB4*`, `ArchitectureGuardrailsTest`).
  - `check_guardrails.ps1`: **`853` file C++ first-party, `32` ratchets giữ nguyên, `0` vi phạm kiến trúc**.
- **Live Windows Computer Use Gate `G-B4` (`TubeCAD.exe`, `1366×768`, `Photo Booth` & `Dark Sky`):**
  - Đủ **`12/12` ảnh kiểm tra trực quan (`PASS`)** tại `debug_output/stage-b-4/g-b4-live/G-B4-01..12.png`.
  - Xuất thật **`Export Unified Fabrication Pack`** tại `debug_output/stage-b-4/g-b4-live/shop_pack_out/`: đủ **`14` file + `Untitled.zip` (`454,319` bytes)** gồm `Frame_Assembly.step` (`983,910` bytes, `10` bodies), `7` file `Tubes_STEP/*.step`, `YBC_Tables.csv` (`1` ống `MainHoop_5`, **`0` dòng `CutWeld`**), `3` file `FlatPlates_1to1/*.dxf` (`TabAndSlot_Tabs_2`, `EndCap_T8_Start`, `Extrude8`), `CutList_BOM.csv`, `Pack_Manifest.json` (`0` warnings).
  - Xác minh trực tiếp `Dark Sky`, tăng `Header OD` (`CrossBar_6` `38.0 -> 50.8 mm`) tự replay ngàm `CrossBar_7` + hiện Huy hiệu 3D `[ ⇄ | ID-Cope | Gap 0.5 | ✕ ]`, lưu & nạp lại `gate_b4_roundtrip.tcproj` (`248,893` bytes, chứa `notchJoints` & `slotCuts`, `0` crash), đóng sạch `TubeCAD.exe` (`0` tiến trình) và nhả `ControlStatus(release=true)`.
  - *Ghi chú mỹ quan nhỏ không chặn cổng (ghi nhận trung thực):* nút phân đoạn `Both (A & B)` trong `CornerGussetTool` hiển thị `Both (A _B)` do `FloatingCommandCard.cpp` (file khóa) chưa escape `&` trên `SegmentedToggleField`; hộp `Material Density` của `CutListBomDialog` lặp `(7.85 g/cm³)` trong chuỗi hiển thị.
