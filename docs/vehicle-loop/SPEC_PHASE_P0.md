# SPEC_PHASE_P0 — Nâng cấp Nền tảng `TubeCAD` (`TopoRef` Ống, `ContractComplianceVerifier`, Vá 3 Điểm mù DFM & Bug Phím `Esc`)

- **Trạng thái:** `COMPLETED_VERIFIED` (`2026-11-29` — hoàn tất triển khai & nghiệm thu `P0-1` → `P0-5`, `85/85` Release `CTest` PASS, `check_guardrails.ps1` Exit `0`, headless `tubecad_worker.exe --mode=sandbox-rpc` `1 PASS + 5 Negative FAIL`)
- **Ngày tạo:** 2026-11-29
- **Bài toán thí điểm:** Xe máy điện đô thị sàn phẳng step-through ống đôi dưới sàn, 1 pack pin tháo rời, mid-drive motor + xích/dây curoa, bánh `14"`, 2 người (`150 kg`), `60–80 km/h`, `QCVN 14:2015/BGTVT` + `QCVN 91:2019/BGTVT` ([VehicleContract_EMoto_v1.json](file:///c:/Users/PC/Documents/stl_CAD/docs/vehicle-loop/VehicleContract_EMoto_v1.json)).
- **Tiền đề kiểm chứng từ nghiên cứu:** [research-agentic-vehicle-cad-cae-synthesis.md](file:///c:/Users/PC/Documents/stl_CAD/docs/research-agentic-vehicle-cad-cae-synthesis.md) + kiểm toán pháp y `track_b2_live_flash_01` (`L3 IoU = 1.0000` khi có neo không gian cứng vs `L4 IoU = 0.2031` khi thiếu hợp đồng tọa độ).
- **Yêu cầu phần mềm ngoài:** **KHÔNG cần cài thêm `Gmsh`/`CalculiX`/`PyVista`** ở Phase `P0` — toàn bộ chạy thuần C++17 / OCCT 7.9.0 / CTest / `tubecad_worker.exe` trên môi trường sẵn có.

---

## 1. Mục tiêu & Ranh giới Kiến trúc (`tubecad-architecture-guard`)

Phase `P0` vá trọn vẹn **4 điểm yếu nội tại đã kiểm chứng thực tế trên `TubeCAD`** trước khi xây dựng Job 0–5 của `TubeCAD-VehicleLoop`:

1. **Giữ nguyên tuyệt đối kiến trúc 4 tầng phi chu trình (`L4 → L3 → L2 → L1`):**
   - Toàn bộ `P0-1`, `P0-2`, `P0-3` nằm hoàn toàn ở **Layer 2** (`TubeCAD.Model`, `TubeCAD.TubeCore`, `TubeCAD.Workspace`) — **0% `QtWidgets`, 0% `VTK`, 0% OpenGL**, chạy headless 100% qua `tubecad_worker.exe` và `CTest`.
   - `P0-4` (vá phím `Esc` & status bar) chỉ chạm Layer 4 tối thiểu, giữ `src/app/MainWindow.cpp <= 380` dòng (không tăng baseline).
2. **Tuân thủ giới hạn kích thước file (`check_guardrails.ps1` exit `0`):**
   - Mọi file `.h` mới `<= 220` dòng; mọi file `.cpp` mới `<= 550` dòng.
   - Không mở rộng `SandboxRpcEngine.cpp` (hiện `538/550` dòng) quá ngưỡng — tách logic xác minh hợp đồng sang file độc lập `ContractComplianceVerifier.h/.cpp`.
3. **Kỷ luật Fail-Closed + Positive/Negative Control TDD (học từ `stmbl`):**
   - Mọi gate Tier A mới khởi tạo trạng thái **chưa đo = `FAIL`** (`FAIL_UNMEASURED_GATE`), tuyệt đối không có baseline mặc định PASS lạc quan.
   - Mỗi gate bắt buộc có ít nhất **1 Positive Control (PASS)** và **1 Negative Control (tiêm lỗi nhân tạo → bắt buộc FAIL đúng mã lỗi)**.

---

## 2. Chi tiết 5 Gói Công việc (`P0-1` → `P0-5`)

### Gói `P0-1`: `TubeFeatureHistory` & Tier 1/2 `TopoRef v2` cho `TubeFrameMember` (`T*.F*`, `T*.E*`) + Xuất `centerline_graph`

- **Vấn đề thực chứng:** Tại [BRepTopologyExtractor.cpp:424-430](file:///c:/Users/PC/Documents/stl_CAD/libs/TubeCAD.Workspace/src/BRepTopologyExtractor.cpp#L424-L430), mọi ống `TubeFrameMember` đang gọi `extractSingleShapeGraph(..., /*creatorFeatureId=*/0, ..., /*history=*/nullptr)` → mọi mặt/cạnh `T*.F*` mất hoàn toàn Tier 1 (`BRepTools_History`) & Tier 2 (`SemanticFaceKey`) provenance khi đổi OD/CLR hoặc re-notch.
- **Thay đổi thiết kế:**
  1. Mở rộng `enum class TopoRole` trong [TopoRef.h](file:///c:/Users/PC/Documents/stl_CAD/libs/TubeCAD.Model/include/TubeCAD/Model/Core/TopoRef.h) thêm các vai trò ngữ nghĩa ống:
     - `TubeOuterWall`, `TubeInnerWall`, `TubeStartCap`, `TubeEndCap`, `TubeNotchCut`, `TubeBendOuter`, `TubeBendInner`.
  2. Lưu `Model::FeatureShapeHistory shapeHistory` (hoặc cấu trúc tương thích Layer 2 không tạo phụ thuộc vòng `TubeCore ↔ Model` — kiểm tra CMake dependency giữa `TubeCAD.TubeCore` và `TubeCAD.Model`: nếu `TubeCore` chưa link `Model`, tạo value struct `TubeFaceProvenance` nhẹ trong `TubeCore` rồi chuyển đổi sang `FeatureShapeHistory` trong `TubeCAD.Workspace`!) cho mỗi `TubeFrameMember` trong `TubeSolidBuilder` và `TubeNotchEngine` (lan truyền `BRepTools_History` từ `rawShape → notchedShape`).
  3. Cập nhật `BRepTopologyExtractor::extract()` truyền `creatorFeatureId = -tm->id` (hoặc namespace ID ống nhất quán) cùng `FeatureShapeHistory` thật thay vì `0` & `nullptr`.
  4. Bổ sung hàm xuất **`centerline_graph` JSON** (trong `CadContextSnapshot` / file helper mới `TubeCenterlineGraphExporter.h/.cpp` `<= 250` dòng) chứa: danh sách `members` (`id`, `name`, `role`, `kind`, `odMm`, `wallMm`, `piPoints` hoặc `start/end`, `junctionNodes`) để sẵn sàng cắm thẳng vào bộ sàng lọc FEA 1D Beam `<10 s` ở Phase `P2`.
- **Tiêu chí nghiệm thu (`test_p0_tube_toporef_and_graph.cpp`):**
  - **Positive:** Dựng cặp ống `Header + Branch` cắt ngàm `InnerDiameter` → trích `T1.F*` (`TubeOuterWall`, `TubeInnerWall`) & `T2.F*` (`TubeNotchCut`) → đổi OD `Header` từ `38.0 → 42.0 mm` và re-notch → `100%` handle mục tiêu resolve lại đúng mặt qua Tier 1/2 provenance (`danglingTopoRefCount == 0`).
  - **Negative:** Xóa `T2` → tra cứu handle cũ của `T2.F*` phải báo `Removed/NotFound`, tuyệt đối không khớp nhầm sang `T1`.

---

### Gói `P0-2`: `ContractComplianceVerifier` (Fail-Closed Hardpoints, Anti-Monolithic & `SE(3)` Coaxiality Gate)

- **Vấn đề thực chứng:** Pháp y `track_b2_live_flash_01` xác nhận `VerifierLoop` hiện chỉ chấm tính hợp lệ B-Rep/DFM nội tại (`100%` pass) mà không đối chiếu tọa độ hardpoints, trục lắp ghép, hay số lượng thành phần lắp ghép (cũng là lỗ hổng bị LLM "chơi gian gộp khối monolithic" ở `Hephaestus-CCX`).
- **File mới (Layer 2, 0% VTK/QtGui):**
  - `libs/TubeCAD.Workspace/include/TubeCAD/Workspace/ContractComplianceVerifier.h` (`<= 180` dòng)
  - `libs/TubeCAD.Workspace/src/ContractComplianceVerifier.cpp` (`<= 480` dòng)
- **Các cổng kiểm tra Fail-Closed (cắm vào `VerifierLoop` qua `VerifyOptions::contractJson`):**
  1. **Schema & Provenance Guard (`ERR_CONTRACT_UNMEASURED`):** Kiểm tra `hardwareRelease == false` bắt buộc, đủ khóa `coordinateFrame`, `hardpoints`, `assemblyIntegrity`. Thiếu trường bắt buộc = `FAIL` ngay lập tức.
  2. **Hardpoint Position & Axis Gate (`ERR_HARDPOINT_POS_EXCEEDED`, `ERR_HARDPOINT_AXIS_EXCEEDED`, `ERR_HARDPOINT_MISSING`):** Đối chiếu tâm và vector trục thực của từng neo bắt buộc (`HEADTUBE`, `SWINGARM_PIVOT`, `MIDDRIVE_MOTOR_MOUNT`, `BATTERY_TRAY_BASE`, `REAR_SHOCK_UPPER_MOUNT`) trên B-Rep (qua tên body/tube hoặc mặt trụ `GeomAbs_Cylinder`) với `expectedOriginMm` (`<= 0.50 mm`) và `expectedAxis` (`<= 0.25 deg`), xuất kèm `marginMm` / `marginDeg` theo từng neo (kiểu margin attribution của `Hephaestus-CCX`).
  3. **Anti-Monolithic Assembly Gate (`ERR_MONOLITHIC_COLLAPSE`, `ERR_MISSING_REQUIRED_ROLE`):** Xác nhận số lượng `TubeFrameMember` và `SolidBody` độc lập đạt tối thiểu theo hợp đồng và đủ các vai trò tên yêu cầu.
  4. **`SE(3)` Coaxiality & `TopAbs_REVERSED` Bore Gate (`ERR_COAXIALITY_EXCEEDED`):** Tìm các mặt trụ lỗ hướng vào trong (`TopAbs_REVERSED` + trục rỗng, kế thừa kỹ thuật `stmbl`) thuộc cùng 1 cặp lắp ghép (ví dụ 2 vai ổ bi cổ lái hoặc 2 tai trục gắp trái/phải) → đo độ lệch đồng trục (`<= 0.15 mm` cổ lái, `<= 0.20 mm` gắp) và đường kính lỗ.
  5. **Overall Envelope Bounds Gate (`ERR_ENVELOPE_EXCEEDED`):** Kiểm tra kích thước bao toàn khung không vượt giới hạn `QCVN 14` (`L <= 3000`, `W <= 1300`, `H <= 2000`, `wheelbase >= 1016 mm`).
- **Tiêu chí nghiệm thu (`test_p0_contract_compliance.cpp`):**
  - **Positive:** Khung mẫu step-through ống đôi mini khớp `VehicleContract_EMoto_v1.json` → `contractPassed == true`, `0` lỗi, báo đủ biên dương (`margin > 0`).
  - **5 Negative Controls (mỗi ca tiêm 1 lỗi → bắt buộc `FAIL` đúng mã lỗi):**
    1. Dịch `HEADTUBE` đi `+1.5 mm` → `ERR_HARDPOINT_POS_EXCEEDED`.
    2. Nghiêng trục `SWINGARM_PIVOT` `0.8 deg` → `ERR_HARDPOINT_AXIS_EXCEEDED`.
    3. Gộp khung thành 1 khối đặc duy nhất → `ERR_MONOLITHIC_COLLAPSE`.
    4. Lệch đồng tâm 2 tai trục gắp `0.6 mm` → `ERR_COAXIALITY_EXCEEDED`.
    5. Thiếu trường bắt buộc / truyền `hardwareRelease: true` → `ERR_CONTRACT_UNMEASURED` / `ERR_HARDWARE_RELEASE_FORBIDDEN`.

---

### Gói `P0-3`: Vá 3 Điểm mù DFM Xưởng trong `VerifierLoopDfmOracles.cpp`

- **Vấn đề thực chứng:** Kiểm toán [VerifierLoopDfmOracles.cpp](file:///c:/Users/PC/Documents/stl_CAD/libs/TubeCAD.Workspace/src/VerifierLoopDfmOracles.cpp) và [VerifierLoop.h](file:///c:/Users/PC/Documents/stl_CAD/libs/TubeCAD.Workspace/include/TubeCAD/Workspace/VerifierLoop.h#L28-L40) cho thấy 3 điểm mù khi áp sang khung xe máy điện:
  1. **Universal Cylindrical Bolt-Hole `DIN 3124` Check:** Mở rộng quét cờ lê `DIN 3124` từ chỉ `HoleWizardFeature` ([L356](file:///c:/Users/PC/Documents/stl_CAD/libs/TubeCAD.Workspace/src/VerifierLoopDfmOracles.cpp#L356)) sang **mọi mặt trụ lỗ bu-lông (`GeomAbs_Cylinder` hướng vào trong, đường kính khớp dải lỗ thoát `M5–M16` ±0.4 mm)** trên mọi `SolidBody` (kể cả lỗ tạo bằng `ExtrudeCut` ở khay pin / bát motor!). Tách helper sang file riêng nếu `VerifierLoopDfmOracles.cpp` vượt 500 dòng.
  2. **Adaptive 2-Pass STL / Keepout Clearance (`6.0 mm → ≤2.0 mm` vùng sát):** Giữ vòng quét thô `6.0 mm` để nhanh, nhưng tự động tinh bước xuống `<= 2.0 mm` trên mọi mặt có khoảng cách `< 12.0 mm` tới STL scan hoặc `KeepoutEnvelopes`, và tôn trọng đúng ngưỡng dương `minRequiredStlClearanceMm` (ví dụ `+5.0` / `+8.0 mm` cho hành lang rút pin & hành trình phuộc).
  3. **Class-A Structural TIG 360° Gate (`0/24` điểm khuất):** Cho phép đánh dấu nút chịu lực hạng A (theo tên/role `Headtube`, `SwingarmPivot`, `ShockMount` trong `VerifyOptions`) bắt buộc `0/24` điểm mỏ hàn TIG bị chặn, giữ mặc định `4/24` cho nút phụ không chịu tải chính để **không làm vỡ 81 test hiện có**.
- **Tiêu chí nghiệm thu (`test_p0_dfm_hardening.cpp`):**
  - **Positive:** Tấm khay pin `ExtrudeCut` lỗ M8 thoáng cờ lê + nút cổ lái TIG 360° thoáng + khung cách hộp keepout `10 mm` → `dfmAllClear == true`.
  - **3 Negative Controls:**
    1. Lỗ M8 tạo bằng `ExtrudeCut` bị gân thành cao che sát `6 mm` → bắt được `DFM_WRENCH_COLLISION` (trước P0 bị lọt!).
    2. Vấu mảnh rộng `4 mm` đâm vào hộp keepout STL (lọt bước `6 mm` cũ) → bị bắt ở pass tinh `2.0 mm` (`DFM_STL_COLLISION`).
    3. Nút `Headtube` (Class-A) có đúng `1/24` điểm đường hàn bị vướng ống phụ → bắt được `DFM_TIG_TORCH_BLOCKED`.

---

### Gói `P0-4`: Vá Lỗi Thật Phát hiện bằng Computer Use (`Esc` Từ chối Ghost Preview + Status Bar Push Mode)

- **Vấn đề thực chứng (từ phiên test CAD User):**
  1. [MainWindowWorkbenchWiring.cpp:415](file:///c:/Users/PC/Documents/stl_CAD/src/app/MainWindowWorkbenchWiring.cpp#L415) đăng ký `QShortcut(Qt::Key_Escape)` gọi [MainWindow::onEscapePressed()](file:///c:/Users/PC/Documents/stl_CAD/src/app/MainWindow.cpp#L368-L380), chặn phím `Esc` trước khi tới `SpatialCopilotController::eventFilter()` khi focus ở viewport 3D → nhấn `Esc` không tắt được Ghost Preview dù banner ghi `✕ Reject (Esc)`.
  2. Khi nhận Ghost mới từ Push Mode (`onStageGhostFromBridge`), status bar đáy cửa sổ giữ nguyên dòng cũ `"Dismissed Ghost Preview..."`.
- **Thay đổi tối thiểu (`MainWindow.cpp` vẫn `<= 380` dòng):**
  1. Thêm hàm `bool SpatialCopilotController::handleEscapeShortcut()` (đóng `Ctrl+K` nếu đang mở, else `rejectGhostPreview()` nếu có Ghost Preview, trả `true` nếu đã xử lý).
  2. Gọi 1 dòng ưu tiên ở đầu `MainWindow::onEscapePressed()`: `if (m_copilotController && m_copilotController->handleEscapeShortcut()) return;` (gộp gọn 1 dòng trống để giữ `MainWindow.cpp <= 380`).
  3. Cập nhật `m_statusMsgCb(...)` ngay trong `SpatialCopilotController::onStageGhostFromBridge()` khi stage Ghost thành công.
- **Tiêu chí nghiệm thu:** Bổ sung test hồi quy trong `tests/Unit/test_stage4_copilot_bridge_and_ux.cpp` (hoặc test mới `test_p0_copilot_escape_ux.cpp`) xác nhận `MainWindow::onEscapePressed()` tắt đúng Ghost Preview và ghi nhận `ghost_rejected`.

---

### Gói `P0-5`: Kiểm chứng Toàn trình & Zero-Regression Gate

Phase `P0` chỉ được coi là hoàn tất khi **100%** các lệnh sau chạy tươi và đạt `0` lỗi:
1. Build Release sạch (`cmake --build build --config Release`) cho cả `TubeCAD.exe`, `tubecad_worker.exe` và toàn bộ test targets mới.
2. `ctest --test-dir build -C Release --output-on-failure` → **`81/81` test cũ + toàn bộ test P0 mới (`Positive + Negative`) = `100% PASS`**.
3. `powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1` → **Exit `0` (`0` violations, `MainWindow.cpp <= 380`)**.
4. Chạy smoke test headless `tubecad_worker.exe --mode=sandbox-rpc` với 1 khung scooter step-through ống đôi mini đối chiếu `VehicleContract_EMoto_v1.json` (1 ca PASS + 5 ca tiêm lỗi FAIL).

---

## 3. Ranh giới Không Làm trong Phase `P0` (Tránh Phình Phạm vi)

- **Chưa** cài đặt hay chạy `Gmsh`, `CalculiX`, `PyVista`, `NSGA-II` (thuộc Phase `P1`–`P2`).
- **Chưa** tự động nạp PDF `QCVN 14`/`QCVN 91` thành RAG/Vault (thuộc Phase `P1` Job 0 — hiện dùng giá trị tạm đánh dấu rõ `WEB_VERIFIED` / `PROVISIONAL` trong `VehicleContract_EMoto_v1.json`).
- **Chưa** thay đổi các quy trình ống/STEP/roll-cage cũ đang ổn định (`81/81` CTest).

---

## 4. Kết quả Nghiệm thu Thực tế (`2026-11-29`)

> **Lưu ý môi trường build:** Thư mục `build/` hiện hữu là cache cũ từ máy khác (`E:/DEV_CONTEXT_PROJECTs/stl_CAD/build`, 33 test) nên giữ nguyên không xóa; toàn bộ build & test thực tế chạy trên thư mục cấu hình cục bộ x64 Release `out/vscode-build` bằng native `C:\Program Files\CMake\bin\{cmake,ctest}.exe`.

- **Gói `P0-1` (`TubeFeatureHistory` + `TopoRef v2` ống `T*.F*` + `centerline_graph` JSON):**
  - Mở rộng `TopoRole` (`TubeOuterWall`, `TubeInnerWall`, `TubeStartCap`, `TubeEndCap`, `TubeNotchCut`, `TubeBendOuter`, `TubeBendInner`), thêm cross-tube guard trong `TopoRefResolver::resolveFace()`, bổ sung `TubeFeatureHistory.{h,cpp}` ghi nhận & lan truyền `BRepTools_History` từ `TubeSolidBuilder` → `TubeNotchEngine` → `AutoNotchSolver` → `TubeFrameMember`, cập nhật `BRepTopologyExtractor` & `BRepTopologyHandleResolver` bỏ `creatorFeatureId = 0` / `history = nullptr` (dùng namespace `kTubeCreatorFeatureIdBase + memberId`), và xuất `tube_centerline_graph.v1` JSON qua `TubeCenterlineGraphExporter.{h,cpp}` trong `CadContextSnapshot` (`Standard`/`Full`).
- **Gói `P0-2` (`ContractComplianceVerifier` Fail-Closed thuần Layer 2):**
  - Tạo `ContractComplianceVerifier.{h,cpp}` (`74` / `479` dòng) & `ContractBRepExtractors.{h,cpp}` (`47` / `371` dòng, 0% VTK/QtGui), tích hợp vào `VerifierLoop` (`VerifyOptions::contractJson`) và `SandboxRpcEngine` (`517/550` dòng, hỗ trợ `contractJson`/`contractPath`), giữ nguyên `hardwareRelease == false` trong `VehicleContract_EMoto_v1.json`.
- **Gói `P0-3` (Vá 3 điểm mù DFM trong `VerifierLoopDfmOracles.cpp` & `VerifierLoopDfmHardening.{h,cpp}`):**
  - Quét cờ lê `DIN 3124` toàn cục trên mọi lỗ trụ hướng vào trong `M5..M16 ± 0.4 mm` trên mọi `SolidBody` (gộp coaxial clevis bores & chống trùng lặp đồng trục với `HoleWizardFeature` kể cả Counterbore/Countersink); quét STL/keepout 2-pass thích nghi (`6.0 mm → ≤2.0 mm` ở vùng `< 12.0 mm` + giữ ngưỡng dương `minRequiredStlClearanceMm`); và gate `TIG 360°` (`0/24`) cho nút Class-A (giữ `4/24` mặc định tương thích ngược).
- **Gói `P0-4` (Vá phím `Esc` & Status Bar Push Mode):**
  - Thêm `SpatialCopilotController::handleEscapeShortcut()` và cập nhật status bar trong `onStageGhostFromBridge()`; ưu tiên gọi ở đầu `MainWindow::onEscapePressed()` trong khi giữ `src/app/MainWindow.cpp = 380 <= 380` dòng.
- **Gói `P0-5` (Bằng chứng Fresh Verification sau kiểm toán độc lập & vá 9 lỗi biên):**
  - **Release Build:** `out/vscode-build/bin/Release/TubeCAD.exe` (`7,498,240` bytes) & `tubecad_worker.exe` (`3,292,160` bytes), `107` runtime DLLs.
  - **Full Release `CTest`:** **`85/85` PASS (`100%`, `0` failed, `277.59s`)** — toàn bộ `81/81` test cũ (kể cả `Stage4SidecarAndEvalTest` `40/40` sau khi vá `headRecessDepthMm` cho lỗ `Countersink`/`Counterbore`) + 4 bộ test P0 mở rộng thêm 10+ ca adversarial (`P0TubeTopoRefAndGraphTest`, `P0ContractComplianceTest`, `P0DfmHardeningTest`, `P0CopilotEscapeUxTest`) ([ctest_full_85_of_85_release.log](../../debug_output/phase-p0/ctest_full_85_of_85_release.log)).
  - **Architecture Guardrails:** `check_guardrails.ps1` -> **Exit `0`**, quét `655` file C++, `32` ratchet (không đổi `guardrails_baseline.json`), `MainWindow.cpp = 380 <= 380`, `ContractComplianceVerifier.cpp = 479 <= 480`, `0` vi phạm ([guardrails_p0.log](../../debug_output/phase-p0/guardrails_p0.log)).
  - **Real STL Benchmark (`PG1_aligned.stl`, `366 MB / 7,328,641` tam giác):** `P0-3b` adaptive 2-pass (`6.0 mm -> <= 2.0 mm`, O(log N) BVH sphere-culling + 4-way subdivision + scale-aware search) hoàn tất trong **`403 ms`**, bắt chính xác va chạm (`minClr = -40.22 mm`, `1738` hits, `dfmAllClear = false`) ([pg1_adaptive_benchmark.log](../../debug_output/phase-p0/pg1_adaptive_benchmark.log)).
  - **Headless `tubecad_worker.exe --mode=sandbox-rpc` Smoke:** `allAssertionsPassed: true` (`6/6` ca: `1` Positive `contractPassed=true, pha1Passed=true, dfmAllClear=true, reward=10, 6 tubes, 4 solids, wheelbase=1404.42 mm` + `5` Negative bắt đúng `ERR_HARDPOINT_POS_EXCEEDED`, `ERR_HARDPOINT_AXIS_EXCEEDED`, `ERR_MONOLITHIC_COLLAPSE`, `ERR_COAXIALITY_EXCEEDED`, `ERR_HARDWARE_RELEASE_FORBIDDEN`) ([worker_sandbox_rpc_smoke.json](../../debug_output/phase-p0/worker_sandbox_rpc_smoke.json)).
  - **Các lỗi biên đã bắt được (RED) và vá sạch (GREEN) trong vòng kiểm toán độc lập:**
    1. `P0-1`: Đồng bộ `instanceIndex = 0`, 2-pass deserialization trong `TubeFrameCodec` + phục hồi `headerId` trong `TubeFeatureHistory::classifyDeserializedNotchedTube` + wildcard fallback trong `FeatureShapeHistory::findFacesMatching` (sửa lỗi `TubeNotchCut` `TopoRef` rơi `StaleMissingRef` sau save/load `.tcproj` và `forkForSinglePreview()`); bổ sung cross-tube guard cho cạnh `T*.E*` trong `SolidEdgeSelector::resolveEdge()`; truyền `&dst.rawShapeHistory` trong `MirrorTubeOp::mirrorMember()`; sắp xen kẽ theo thứ tự đường tâm `[straight, arc, ...]` và sửa chia trung bình `hitCount` trong `TubeCenterlineGraphExporter`.
    2. `P0-2`: Chặn false-match chuỗi ngắn/chung (`"Tube"`, `"Bracket"`) trong `roleMatchesEntity`/`scoreEntityAnchorMatch`; chọn lọc cụm lỗ theo đường kính `±1.5 mm` ưu tiên (không bị lẫn lỗ bu-lông M8/M10 vào cặp ổ trục Ø14), kiểm tra đường kính từng lỗ độc lập (chặn lệch đối xứng `13.2/14.8 mm`), kiểm tra `SE(3)` đồng trục theo cả 2 đầu mút & góc tương đối giữa 2 lỗ (chặn nghiêng ngược pha `±1°`); khóa Fail-Closed với trường `null` trong `envelopeAndRegulatory` và `"contractJson": {}` qua RPC.
    3. `P0-3`: Giới hạn vùng khử trùng `HoleWizardFeature` theo chiều sâu thực + `headRecessDepthMm` (Simple/Counterbore/Countersink/Tapped) để không bỏ sót lỗ `ExtrudeCut` đồng trục trên tai đối diện; thay kẹp 60 bước bằng chia nhỏ 4 nhánh thích nghi + culling O(log N) trên BVH chuẩn hóa theo `ScanTransform.scale` và tự động áp dụng `spatialAndKinematicClearance.{minStaticClearanceToOemMm, adaptiveStlSampleStepMm}` từ hợp đồng.
    4. `P0-4`: Bảo vệ `SpatialCopilotController::eventFilter()` bằng `activePopupWidget() == nullptr && activeModalWidget() == nullptr` và kiểm tra đúng cửa sổ sở hữu để phím `Esc` không đóng nhầm cả `Ctrl+K` khi đang mở dropdown `QComboBox` hay hộp thoại modal.
  - **Giới hạn chưa kiểm chứng runtime GUI trực quan:** Phím `Esc` & Push Mode status bar vẫn chỉ mới kiểm chứng bằng Qt offscreen test (`P0CopilotEscapeUxTest` — đã bổ sung real `QKeyEvent` + popup `QComboBox`), chưa khởi chạy `TubeCAD.exe` hiển thị cửa sổ VTK thật (Computer Use).
