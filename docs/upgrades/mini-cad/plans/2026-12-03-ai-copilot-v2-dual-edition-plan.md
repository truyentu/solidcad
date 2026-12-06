# Kế hoạch Kỹ thuật Chi tiết — `AI Co-Pilot v2` (Dual-Edition Desktop + Web `TubeScript` Sync)

- **Trạng thái:** `DRAFT — CHỜ DUYỆT CHỐT D1–D5 (CHƯA SỬA CODE C++/PYTHON/TYPESCRIPT/CMAKE)`
- **Ngày lập:** `2026-12-03`
- **Tài liệu nguồn đối chiếu:**
  - [UPGRADE_STATUS.md](../UPGRADE_STATUS.md) (Nền đã đóng & xác minh: 5/5 chặng Desktop UI v2.0 `Stage UI-1`, `Stage B-1..B-4` + Gates `G-B1..G-B4`, **`115/115` Release CTest PASS** + `14/14` post-polish PASS, **`853` file C++ first-party**, **`0` guardrail violations**, `MainWindow.cpp == 380` không đổi, `32` ratchets không đổi, `FeatureRegistry::allDefinitions().size() == 17`).
  - [2026-11-28-stage4-sidecar-eval-and-copilot.md](2026-11-28-stage4-sidecar-eval-and-copilot.md) & [2026-11-29-branch2-prompt-pack-eval-and-live-bridge.md](2026-11-29-branch2-prompt-pack-eval-and-live-bridge.md) (`Stage 4` + `Nhánh 2` AI Co-Pilot v1 & `Antigravity Live Bridge`).
  - [2026-12-03-stage-b-4-tube-weldments-cutlist-and-scan-1click.md](2026-12-03-stage-b-4-tube-weldments-cutlist-and-scan-1click.md) (`Stage B-4` Tube/Weldments, Cut-List BOM, Unified Shop Pack & Notch History).
- **Phạm vi kỹ thuật bắt buộc:** 5 Trụ cột nâng cấp `AI Co-Pilot v2` + đồng bộ 1:1 `TubeScript v2` giữa **Desktop Python Sidecar** và **Web Lite TypeScript Sidecar** + rebuild `tubecad_kernel.wasm` + Cổng nghiệm thu sống **`G-C2`** (tách riêng đồng bộ UI Three.js sang đợt `Web-P4`).

---

## Mục tiêu & Nguyên tắc An toàn Cứng (`tubecad-architecture-guard` & `tubecad-occt-vtk-handbook`)

1. **Giữ sạch kiến trúc 4 tầng phi chu trình & khóa cứng các file trần:**
   - **KHÓA CỨNG (+0 dòng):** `src/app/MainWindow.cpp` (`380/380`), `.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json` (`32` ratchets, `0` legacy VTK allowlist), `src/wasm/TubeCadKernelWasmAbi.cpp` (`544`), `src/app/TubeFrameController.cpp` (`544`), `libs/TubeCAD.TubeCore/src/TubeNotchEngine.cpp` (`543`), `libs/TubeCAD.Workspace/src/WebSocketRpcServer.cpp` (`538`).
   - **Layer 1–2 (`TubeCAD.Scan`, `TubeCAD.Model`, `TubeCAD.TubeCore`, `TubeCAD.Workspace`):** tuyệt đối **0% VTK, 0% `QtWidgets`, 0% `QtGui`** — dùng chung 1:1 giữa `TubeCAD.exe` (x64), `tubecad_worker.exe` (x64) và `tubecad_kernel.wasm` (Emscripten).
   - **Trần kích thước file:** mọi file C++ mới giữ **`<= 420` dòng `.cpp` / `<= 160` dòng `.h`** (trần guardrail `550 / 220`); mọi file TypeScript Web Lite giữ **`<= 450` dòng**. Chủ động **tách file trước** trên toàn bộ nhóm vùng ĐỎ/CAM.
2. **Bảo toàn tuyệt đối tương thích ngược & các bất biến hệ thống:**
   - **Giữ cứng `FeatureRegistry::allDefinitions().size() == 17`** (`test_web_p2_kernel_bridge.cpp:111-113`): lệnh `Tab & Slot` độc lập tiếp tục dùng `BooleanFeature(externalToolShapes)` + `TubeSlotCutSpec`, không thêm feature definition thứ 18.
   - **Giữ cứng `DEC-SC-004`:** `CutWeldMember` (kể cả `SHS/RHS`) tuyệt đối không có `CLR / YBC / piPoints`; `cad.cut_list_bom` và `YBC_Tables.csv` chỉ xuất `BentTube`.
   - **Bảo toàn 100% 40 bài `Eval v1` (`test_stage4_sidecar_and_eval.cpp`), `115/115` Release CTest hiện hữu & `W3T1` (`9` `FORBIDDEN_LEAK_KEYS`, byte-for-byte parity v1):** không đổi tên hay giá trị mặc định tham số của 23 hàm `TubeScript v1`; chỉ phát JSON key v2 khi tham số mới được truyền rõ hoặc khác mặc định.
   - **An toàn môi trường & bảo mật:** không hardcode API key, không trích token IDE; Host-FS Guard trên `--mode=web-ws` và WASM trả cứng JSON-RPC **`-32000` (`ERR_WS_HOST_FS_DISABLED`)** cho mọi đường dẫn host bị cấm.

---

## Phần 1 — 16 Phát hiện Kiểm toán Thực tế từ Mã nguồn (`F1..F16`) & Ngân sách Số dòng

### 1.1. Ma trận Phát hiện Kiểm toán (`F1..F16`)

| Mã | Mức độ | Khu vực & Bằng chứng `file:line` | Biện pháp thiết kế trong `AI Co-Pilot v2` |
|---|:---:|---|---|
| **`F1`** | HIGH | `libs/TubeCAD.Workspace/src/WorkspaceDomainOps.cpp:226-239`: `tube.cut_weld_member` bỏ qua toàn bộ trường ống hộp `SHS/RHS` (`sectionProfile`, `sectionWidthMm`, `sectionHeightMm`, `cornerRadiusMm`, `alignment`, `rotationDeg`, `refUpHint`) và không đồng bộ `outerDiameterMm = min(W, H)`. Thiếu 3 domain op: `tube.sketch_chain`, `tube.tab_and_slot`, `tube.welding_jig`. | Mở rộng `tube.cut_weld_member` hỗ trợ đầy đủ `SHS/RHS` + sync `outerDiameterMm = min(W, H)`. Tách `WorkspaceTubeV2DomainOps.cpp` hiện thực `tube.sketch_chain` (`TubeSectionProfileBuilder::buildStructuralGroup`), `tube.tab_and_slot` (`TabAndSlotAutoFrame` + `BooleanFeature` + `TubeSlotCutSpec`), và `tube.welding_jig` (`WeldingJigStlBuilder::buildJunctionJig` với `avoidAdjacentSolids` + `obstacleShapes`). |
| **`F2`** | HIGH | `WorkspaceDomainOps.cpp:326-413`: `tube.corner_gusset` chưa truyền `chamferNoseMm` & `tabTargetMode` (`TubeA/TubeB/Both`), dùng sai `ta->outerRadiusMm()`/`tb->outerRadiusMm()` (dòng 357–358 → hở `8.28 mm` trên `SHS 40×40`!) và không lưu `TubeSlotCutSpec`. `tube.end_cap` chưa có `endSelect="Auto"`. | Đồng bộ công thức tiếp xúc `(ptOnA - pJ).dot(mA) + tA->directionalHalfExtentMm(mA) + weldGap` (khớp `TubeFabTools.cpp:285-287`), hỗ trợ `Both` + `chamferNoseMm` + lưu `TubeSlotCutSpec` trên ống A/B. Thêm `endSelect="Auto"` gọi `TubeEndCapBuilder::detectBestOpenEnd` (giữ default `FinishEnd` cho v1). |
| **`F3`** | CRITICAL | `WorkspaceDomainOps.cpp:241-282` (`tube.notch`): chỉ gọi `setNotchedShape`, **không ghi `NotchJointSpec`** → kỹ sư sửa tay ống sẽ mất ngàm và không hiện Huy hiệu 3D `[ ⇄ \| ID-Cope \| Gap \| ✕ ]`. Đồng thời `AutoNotchSolver.cpp:126,219,323` dùng `outerRadiusMm()`/`outerDiameterMm()` và **không replay `m_slotCuts`** sau vòng notch. | Ghi đầy đủ `NotchJointSpec` qua `tubes.addOrUpdateNotchJoint(...)` trong `tube.notch` & `tube.sketch_chain`. Vá `AutoNotchSolver.cpp` dùng `boundingRadiusMm()` / `max(W, H)` cho hộp và tự replay lại `assembly.slotCuts()` sau vòng notch. |
| **`F4`** | CRITICAL | `VerifierLoopDfmOracles.cpp:141-286` & `TubeDfmClearance.cpp:352-463`: dùng cứng `outerDiameterMm()`/`outerRadiusMm()`/`innerRadiusMm()` và công thức trụ tròn → báo giả `DFM_LASER_INNER_WALL_PENETRATION` & lỗi TIG trên ống hộp `SHS/RHS`. `TubeCenterlineGraphExporter.cpp` & `CadContextSnapshot.cpp` chưa xuất `SHS/RHS`, `notchJoints`, `slotCuts`, `lastMeasureSummary`. | Tách `VerifierLoopTubeV2Oracles.cpp`: nhận biết `isBoxSection()` / `requiresBoxOdFallback`, dùng `boundingRadiusMm()` + `BRepAlgoAPI_Common` thực trên `activeShape()` cho `Box OD Cope`, thêm kiểm tra `EndCap` & `Cut-List`. Vá `TigTorchClearanceChecker::checkJunction` dùng `boundingRadiusMm()`/`directionalHalfExtentMm()`. Mở rộng `CadContextSnapshot` & `TubeCenterlineGraphExporter`. |
| **`F5`** | CRITICAL | 5 lỗ hổng Layer 2 cho Solid 3D Stage B-2/B-3: (1) `ParamTypes.cpp:385-392` `ObjectIdList::fromJson()` chỉ nhận `int`, từ chối chuỗi handle `"B2"`/`"T1"`; (2) `FeatureDefsSweepLoftRib.cpp:85-155` `LoftFeatureDef` chưa đọc/ghi `guideSketchIds`, `mergeResult`, `mergeTargetFeatureId`; (3) `FeatureDefsEdgeAndHole.cpp:42-49` `FilletFeatureDef::validate()` vẫn bắt `radiusMm >= 0.01` với `FullRound`; (4) `BooleanFeatureDef::applyParamsImpl` (`FeatureDefsEdgeAndHole.cpp:383-405`) chưa nạp `externalTubeMemberIds` / `externalToolBrepsZ` cho Tube Saddle Cut (`ws.combine(base='B1', tools=['T1'], operation='Cut')`); (5) `BRepTopologyHandleResolver.cpp` chưa giải mã `ObjectIdList` giữ thứ tự, `fullRoundFaceRefs`, `faceLoopRefs→edgeRefs`, `fromFaceRef/toFaceRef→Plane`, `mirrorPlaneRef`, `upToBodyHandle` (`B*/T*`), và **bỏ qua hoàn toàn `WorkspaceDomainOp`**. | Giữ cứng **`FeatureRegistry == 17`**. Mở rộng `ParamTypes::ObjectIdList` bảo toàn đúng thứ tự khi trộn số âm symbolic `-101` và chuỗi handle `"B2"`; hoàn thiện `LoftFeatureDef`, `FilletFeatureDef::validate()` (`FullRound`), `BooleanFeatureDef` (`externalTubeMemberIds`/`externalToolBrepsZ`); tách **`BRepHandleResolverV2Ops.cpp`** giải mã toàn bộ handle v2 cho cả `CreateFeatureOp` lẫn `WorkspaceDomainOp`. Lưu ý khóa cứng tên key/enum thực tế: `firstShapeId`, `secondShapeId`, `"Intersection"`, `"DistanceAngle"`, `startConstraint`/`endConstraint`, `fuseWithParent`. |
| **`F6`** | CRITICAL | `SandboxRpcHostFsGuard.cpp:38-43,156-164` chưa chặn `outputDir`, `outputDirectory`, `zipOutputPath`, `exportPath`, `shopPackDir`, `stlOutputPath`, `outputPath` (trả `-32000` / `ERR_WS_HOST_FS_DISABLED`). `LocalIpcBridge.cpp` đạt **546/550 dòng**, thiếu `tools/list`, thiếu 3 tool `cad.*`, và **thiếu `try/catch (Standard_Failure& / std::exception&)`** trong `handleRpcEnvelope`. Tin tốt: `ShopPackZipWriter::buildZipBytes()`, `StepPartExporter::exportShapesToBytes()`, `FlatPlateDxfExporter::exportShapeToDxfBytes()` đã có sẵn 100% in-memory! | Bổ sung 7 key path vào `SandboxRpcHostFsGuard.cpp`. Tạo `ShopPackExporter::exportFabricationPackToBytes` (`0%` ghi đĩa). Tạo **`SandboxRpcCadTools.{h,cpp}`** cài 1 lần 3 tool `cad.measure`, `cad.cut_list_bom`, `cad.export_shop_pack`, chia sẻ cho cả `SandboxRpcServer` và **`LocalIpcCadTools.cpp`** (kèm `try/catch` OCCT). Cập nhật `SandboxRpcSketchAndCatalog.cpp` (`tools/list` + `domainOpSchemas`). |
| **`F7`** | HIGH | `orchestrator.py` & `BrowserCopilotOrchestrator.ts` chưa có vòng tự đo read-only trước khi viết code. `providers.py::_extract_code_block` & `ByokProviders.ts` luôn ép đầu ra thành `tubescript` → sẽ làm gãy block JSON tool calls. `prompt_builder.py:234-285` đang bỏ qua `snapshot["centerline_graph"]`. | Bổ sung pha **Self-Measure** (tối đa `2` vòng read-only, whitelist nghiêm ngặt `cad.measure`, `cad.cut_list_bom`, `scan.query_analytic`) qua `CandidateProposal(kind="tool_calls", ...)` nhận diện ` ```json {"tool_calls": [...]} ``` ` trước `_extract_code_block`. Đưa `centerline_graph` (tóm tắt SHS/RHS & joints) vào `format_spatial_context`. |
| **`F8`** | HIGH | `tubescript_compiler.py` (`1,226` dòng) & `TubeScriptWorkspaceDsl.ts` (`350`) + `TubeScriptTubeDsl.ts` (`146`) hiện có đúng 23 hàm v1; thiếu `combine`, `mirror_3d`, `move_copy`, `sketch_chain_tubes`, `tab_and_slot`, `welding_jig` & tham số v2. `pv_obj_list` (Py) và `pvObjList` (TS) ép `int()` làm gãy danh sách handle chuỗi `["B2","T1"]`. | Tách `tubescript_{solid_v2,tube_v2}.py` (Python) và `TubeScriptSolidV2Dsl.ts` (TS) song song 1:1. Nâng cấp `pv_obj_list`/`pvObjList` hỗ trợ handle chuỗi + int symbolic. Giữ 100% signature/default v1 & 9 `FORBIDDEN_LEAK_KEYS`. |
| **`F9`** | HIGH | Binary `apps/web-lite/dist/wasm/tubecad_kernel.wasm` (`2026-12-02`) cũ hơn Stage B-2/B-3/B-4, trong khi **`W3T1_TubeScriptParityAndSecurity.test.ts:115-270` CÓ chạy `tubecad_kernel.wasm` thật**! Giao thức nhị phân `TCEX` thiếu `TCEX_ZIP` (`formatEnum = 3`) ở đủ 4 file TS (`IKernelTransport.ts`, `WasmKernelWorker.ts`, `LocalWorkerWsTransport.ts`, `TcmsSectionTypes.ts`). Emscripten SDK & Node đã có sẵn tại `out/wasm-sdk/toolchain/`. | Rebuild `tubecad_kernel.{mjs,wasm}` ở `C2-S5` (theo `D1`), đồng bộ đủ 4 file TS `TCEX_ZIP`, kiểm chứng thực tế `W3T1` + `W3T2` + `W3T3` trên WASM thật mới build. |
| **`F10`** | HIGH | `WorkspaceStage2BWiring.cpp:464-488` (**537/550 dòng — RED!**) có 2 bug thật trong `CopilotViewportProbeFilter`: (a) dùng `b.sourceFeatureId` thay vì `lastFeatureId`; (b) `BRepIntCurveSurface_Inter` lấy giao điểm đầu tiên không sắp xếp (có thể chọn mặt SAU!). Chưa raycast ống (`raycastTubeAssemblyMember`) và chưa có `Ctrl+Click` đa chọn. `UniversalMeasureController` chưa phát signal `measurementUpdated(MeasureResult)`. | Tách **`SpatialCopilotLiveContextWiring.{h,cpp}`**: sửa `lastFeatureId`, lấy `min W > 0` gần camera nhất, hỗ trợ `Ctrl+Click` đa chọn (<= 8 handles), gắn `raycastTubeAssemblyMember` (nhãn `SHS/RHS`), và nối signal `UniversalMeasureController::measurementUpdated` → `SpatialCopilotController` & `LocalIpcBridge` & `CadContextSnapshot`. |
| **`F11`** | HIGH | `SpatialCopilotController.cpp:236-248,328-348`: (a) ẩn nút `✎ Tune in Card` cho mọi `WorkspaceDomainOp`; (b) `onCommitFromBridge` không nhận được `assignedMemberId` của ống mới tạo (`BentTube`/`CutWeld`); (c) nếu commit `tube.corner_gusset`/`tube.tab_and_slot` trước khi mở tool tạo mới thì sẽ **nhân đôi tấm & cắt khe 2 lần**! `L2 Ghost` mới chỉ có 2 luật. | Trả `createdTubeMemberIds()` từ `ExecutedCadTransaction` & `CadTransactionUndoCommand`; mở `✎ Tune in Card` cho `BentTube`/`CutWeld` (`openEditTubeMemberCard`), `Combine` (`openEditFeatureCard`), và `CornerGusset`/`Tab & Slot` (undo giao dịch AI rồi pre-fill live card — xem `D4`). Bổ sung 3 luật `L2 Ghost` ngữ cảnh (`CornerGusset`, `EndCap Auto`, `UpToStl` boss). |
| **`F12`** | MEDIUM | `SpatialCopilotAssistAndSidecar.cpp:289-305` (`findPython3Executable`) đã dò được `inspire-venv`, nhưng chưa có fallback trỏ `out/wasm-sdk/toolchain/bootstrap-python/python.exe`. `antigravity_bridge_cli.py` chưa có subcommand `measure`, `cut-list`, `shop-pack`. Máy hiện chưa đặt env `GEMINI_API_KEY`. | Bổ sung fallback `bootstrap-python`; thêm 3 subcommand CLI vào `antigravity_bridge_cli.py`; xác minh `GeminiProvider` bằng Loopback HTTP Mock Server (CTest + Vitest) + script smoke test `tools/ai-eval/smoke_gemini_v2.py` (theo `D5`). |
| **`F13`** | MEDIUM | `WorkspaceDomainOps.cpp:108-172` (`appendDomainGeometricDigest`): cần giữ 100% hash không đổi cho 40 bài `Eval v1` khi `notchJoints`/`slotCuts` xuất hiện trên các bài cũ. | Dựa trên hình học thực `activeShape()` đã băm sẵn (thể tích + diện tích + COM + tensor quán tính); chỉ băm metadata bổ sung cho trường hộp `SHS/RHS` không mặc định như quy tắc `F10` đã chốt ở Stage B-4. |
| **`F14`** | MEDIUM | `CadTransactionExecutor.cpp:288-296`: `WorkspaceDomainOp` chỉ ánh xạ `symbolicMemberId` (ống), chưa ánh xạ `symbolicFeatureId` cho tấm rắn tạo bởi `corner_gusset`/`end_cap`/`welding_jig` → chưa nối biến `g = ws.corner_gusset(...); ws.tab_and_slot(plate=g, ...)` trong cùng 1 script. | Thêm tùy chọn `symbolicFeatureId` (mặc định `0` cho mọi lệnh v1 để không dịch chuỗi `_next_sym_id` của 40 bài v1!), map `symbolicFeatureId → domainCreatedPartFeatIds[0]` trong `CadTransactionExecutor`. |
| **`F15`** | LOW–MED | `m_specs` của `FilletFeatureDef`, `ChamferFeatureDef`, `OffsetFaceFeatureDef`, `Pattern3DFeatureDef`, `TransformBodyFeatureDef`, `LoftFeatureDef` chưa khai báo đủ các param Stage B-2/B-3 trong `exportAiJsonSchema()`. | Bổ sung đầy đủ `ParamSpec` (giữ `FeatureRegistry == 17` và 0 phá `test_web_p2_kernel_bridge`). |
| **`F16`** | LOW–MED | `StageB4JunctionBadgeController.cpp:98-110` chỉ cập nhật ống đang chọn từ `SceneBrowserPanel::itemSelected("tubeframe_*")`. | Khi click chọn ống trực tiếp trên viewport 3D (qua `SpatialCopilotLiveContextWiring`), đồng bộ chọn sang `SceneBrowserPanel` để Huy hiệu 3D `[ ⇄ \| ID-Cope \| Gap \| ✕ ]` bật ngay. |

---

### 1.2. Bảng Ngân sách Số dòng File Thực đo & Kế hoạch Tách File Trước

| File hiện hữu | Thực đo | Trần | Dư | Vùng | Chiến lược tách file trước khi thêm tính năng | Dự kiến sau v2 |
|---|---:|---:|---:|:---:|---|---:|
| `src/app/MainWindow.cpp` | `380` | `380` | `0` | 🔒 KHÓA | **KHÔNG SỬA (+0 dòng)** | `380` |
| `src/wasm/TubeCadKernelWasmAbi.cpp` | `544` | `550` | `6` | 🔒 KHÓA | **KHÔNG SỬA** (RPC mới & `TCEX_ZIP` tự đi qua `SandboxRpcServer`) | `544` |
| `src/app/TubeFrameController.cpp` | `544` | `550` | `6` | 🔒 KHÓA | **KHÔNG SỬA** (mọi wiring mới đặt tại `SpatialCopilotLiveContextWiring.cpp`) | `544` |
| `libs/TubeCAD.TubeCore/src/TubeNotchEngine.cpp` | `543` | `550` | `7` | 🔒 KHÓA | **KHÔNG SỬA** (`Box OD Cope` đã hoàn thiện ở Stage B-4) | `543` |
| `libs/TubeCAD.Workspace/src/WebSocketRpcServer.cpp` | `538` | `550` | `12` | 🔒 KHÓA | **KHÔNG SỬA** (chuyển tiếp thẳng `takePendingBinaryAttachment()`) | `538` |
| `libs/TubeCAD.Workspace/src/LocalIpcBridge.cpp` | `546` | `550` | `4` | 🔴 ĐỎ | **TÁCH:** chuyển `tools/list`, `cad.*` & `try/catch` sang **`LocalIpcCadTools.cpp`** (`<= 180`) | `<= 535` |
| `src/app/WorkspaceStage2BWiring.cpp` | `537` | `550` | `13` | 🔴 ĐỎ | **TÁCH:** bóc `CopilotViewportProbeFilter`, `UniversalMeasure` hook & `Tune in Card` sang **`SpatialCopilotLiveContextWiring.cpp`** (`<= 380`) | `<= 420` |
| `libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp` | `526` | `550` | `24` | 🔴 ĐỎ | **TÁCH:** đặt trọn 3 tool `cad.*` tại **`SandboxRpcCadTools.{h,cpp}`** (`<= 360`), chỉ thêm 4 dòng delegate | `<= 532` |
| `libs/TubeCAD.Model/src/Parametric/FeatureDefsModifyAndBody.cpp` | `522` | `550` | `28` | 🔴 ĐỎ | Giữ `<= 540` (nếu mở rộng `m_specs` vượt 535 thì tách `TransformBodyFeatureDef` sang `FeatureDefsTransformBody.cpp`) | `<= 535` |
| `libs/TubeCAD.Workspace/src/VerifierLoop.cpp` | `517` | `550` | `33` | 🔴 ĐỎ | Chỉ giữ hook gọn; đặt toàn bộ oracle v2 tại **`VerifierLoopTubeV2Oracles.cpp`** (`<= 300`) | `<= 525` |
| `libs/TubeCAD.Model/src/Parametric/ParamTypes.cpp` | `509` | `550` | `41` | 🟠 CAM | Thêm ~25 dòng hỗ trợ ordered string handles trong `ObjectIdList` | `~534` |
| `libs/TubeCAD.TubeCore/src/TubeDfmClearance.cpp` | `508` | `550` | `42` | 🟠 CAM | Sửa `TigTorchClearanceChecker::checkJunction` cho `SHS/RHS` (~20 dòng) | `~528` |
| `libs/TubeCAD.Workspace/src/BRepTopologyHandleResolver.cpp` | `489` | `550` | `61` | 🟠 CAM | **TÁCH:** dời toàn bộ resolver v2 sang **`BRepHandleResolverV2Ops.cpp`** (`<= 350`) | `<= 510` |
| `src/app/SpatialCopilotController.cpp` | `467` | `550` | `83` | 🟠 CAM | Thêm `setLastMeasureContext`, mở `Tune in Card` cho `WorkspaceDomainOp` | `<= 520` |
| `libs/TubeCAD.Workspace/src/WorkspaceDomainOps.cpp` | `419` | `550` | `131` | 🟡 VÀNG | **TÁCH:** dời `sketch_chain`, `tab_and_slot`, `welding_jig`, `corner_gusset` v2, `end_cap` v2 sang **`WorkspaceTubeV2DomainOps.cpp`** (`<= 420`) | `<= 465` |
| `libs/TubeCAD.Workspace/src/VerifierLoopDfmOracles.cpp` | `417` | `550` | `133` | 🟡 VÀNG | **TÁCH:** đặt oracle `SHS/RHS Box Cope`, `EndCap` & `Cut-List` tại **`VerifierLoopTubeV2Oracles.cpp`** (`<= 300`) | `<= 450` |
| Các file C++ vùng Xanh & Headers (`CadTransactionExecutor.cpp` 464, `SandboxRpcWebMethods.cpp` 466, `TubeTabAndSlotTool.cpp` 451, `FeatureDefsEdgeAndHole.cpp` 442, `SandboxRpcSketchAndCatalog.cpp` 441, `SpatialCopilotAssistAndSidecar.cpp` 424, `CadContextSnapshot.cpp` 408, `AutoNotchSolver.cpp` 357, `TubeFabTools.cpp` 353, `ShopPackExporter.cpp` 266, `SandboxRpcHostFsGuard.cpp` 265, `FeatureDefsSweepLoftRib.cpp` 253, `TubeCenterlineGraphExporter.cpp` 210, tất cả `.h` 43..140) | `43..466` | `550 / 220` | `84..177` | 🟢 XANH | Mở rộng có kiểm soát, giữ chắc **`<= 510` (`.cpp`) / `<= 195` (`.h`)** | `<= 510` |
| Python Sidecar (`tubescript_compiler.py` `1,226`, `providers.py` `692`, `orchestrator.py` `555`, `prompt_builder.py` `460`, `antigravity_bridge_cli.py` `420`) | `420..1226` | sạch | — | — | Tách **`tubescript_solid_v2.py`** & **`tubescript_tube_v2.py`** (giữ nguyên 100% public import `compile_tubescript`) | modular |
| Web Lite TypeScript (`TubeScriptWorkspaceDsl.ts` `350`, `TubeScriptTubeDsl.ts` `146`, `PromptConstants.ts` `128`, `PromptBuilder.ts` `311`, `BrowserCopilotOrchestrator.ts` `269`, `ByokProviders.ts` `298`, 4 file `protocol/`) | `128..350` | `450` | `100..322` | 🟢 XANH | Tách **`TubeScriptSolidV2Dsl.ts`** (`<= 320`); giữ mọi file TS `<= 420` dòng | `<= 420` |

---

## Phần 2 — Kiến trúc 4 Tầng Phi Chu Trình & Thiết kế Chi tiết 5 Trụ cột

### 2.1. Sơ đồ Kiến trúc 4 Tầng & Dual-Edition Lockstep

```mermaid
flowchart TB
    subgraph L4["Layer 4: Desktop Qt6/VTK Live UX (MainWindow.cpp == 380 LOCKED)"]
        LCW["SpatialCopilotLiveContextWiring (Multi-Pick + Tube Raycast + Measure + Tune Router)"]
        SCC["SpatialCopilotController & AssistAndSidecar (L2 Ghost v2 + Ctrl+K Chips)"]
        FAB["TubeFabTools & TubeTabAndSlotTool (prefillFromParams)"]
    end

    subgraph SIDECARS["Dual-Edition Sidecars (1:1 Lockstep TubeScript v2 + Self-Measure Loop)"]
        PY["Desktop Python: tubescript_{compiler,solid_v2,tube_v2}.py + orchestrator.py + providers.py + antigravity_bridge_cli.py"]
        TS["Web Lite TS: TubeScript{Workspace,SolidV2,Tube}Dsl.ts + BrowserCopilotOrchestrator.ts + ByokProviders.ts + TCEX_ZIP (4 files)"]
    end

    subgraph L2["Layer 2: Shared Pure C++17 Kernel (0% VTK / QtWidgets / QtGui — Desktop x64 & WASM)"]
        RPC["SandboxRpcEngine + SandboxRpcCadTools (cad.measure, cad.cut_list_bom, cad.export_shop_pack) + HostFsGuard"]
        IPC["LocalIpcBridge + LocalIpcCadTools (NamedPipe + try/catch OCCT)"]
        DOM["WorkspaceDomainOps + WorkspaceTubeV2DomainOps + BRepHandleResolverV2Ops"]
        VER["VerifierLoop + VerifierLoopTubeV2Oracles (SHS/RHS Box Cope, EndCap, Cut-List)"]
        CORE["TubeCAD.Model (ParamTypes, 17 FeatureDefs, UniversalMeasure) + TubeCAD.TubeCore (SHS/RHS, AutoNotch, ShopPackToBytes)"]
    end

    subgraph L1["Layer 1: Geometry, Scan BVH & SolveSpace"]
        SCAN["ImmutableRawMesh + ScanBvh + ScanSharedMemory + SolveSpace"]
    end

    L4 --> IPC
    PY --> RPC
    PY --> IPC
    TS --> RPC
    RPC --> DOM
    RPC --> VER
    IPC --> RPC
    DOM --> CORE
    VER --> CORE
    CORE --> SCAN
```

### 2.2. Đặc tả Chuẩn hóa 5 Trụ cột

#### Trụ cột 1 — `WorkspaceDomainOps` + `TubeScript v2` (Phủ trọn Stage B-2/B-3/B-4, giữ `FeatureRegistry == 17`)
- **Tube & Weldments (`WorkspaceTubeV2DomainOps.cpp` + `tubescript_tube_v2.py` + `TubeScriptTubeDsl.ts`):**
  - `ws.cut_weld_tube(start, end, od=38.0, wall=2.5, role='CrossBar', name='CutWeldTube', profile=None, width=None, height=None, corner_radius=None, alignment=None, rotation_deg=None, ref_up=None)` → `tube.cut_weld_member`: hỗ trợ `'Round'|'RoundChs'|'SHS'|'SquareShs'|'RHS'|'RectangularRhs'`, `alignment` `'Center'|'TopFlush'|'BottomFlush'|'LeftFlush'|'RightFlush'` (kèm alias ngắn `'Top'|'Bottom'|'Left'|'Right'`), tự đồng bộ `spec.outerDiameterMm = min(W, H)` khi là hộp; chỉ phát key mới khi khác mặc định v1.
  - `ws.sketch_chain_tubes(sketch, od=38.0, wall=2.5, profile='RoundChs', width=None, height=None, corner_radius=0.0, alignment='Center', rotation_deg=0.0, ref_up=None, corner_mode='Miter', role='CrossBar', name_prefix='ChainTube')` → `tube.sketch_chain`: gọi `TubeSectionProfileBuilder::extractSegmentsFromSketch` + `buildStructuralGroup` (`Miter | ButtFirst | ButtSecond`, alias `'Butt' → ButtFirst`), thêm thành viên vào `TubeFrameAssembly` + sinh `NotchJointSpec` cho từng đỉnh nối chuỗi.
  - `ws.tab_and_slot(plate, receiver, tab_count=2, tab_width=18.0, tab_depth=3.0, clearance=0.10, end_inset=8.0, hint_point=None, name='TabAndSlot')` → `tube.tab_and_slot`: gọi `TabAndSlotAutoFrame::buildAutoTabAndSlots`; tạo `BooleanFeature(Union, externalToolShapes)` trên `plate` (giữ cứng `FeatureRegistry == 17`); nếu `receiver` là ống `T*` → cắt khe + gọi `tubes.addSlotCut(TubeSlotCutSpec)`, nếu là khối rắn `B*` → tạo `BooleanFeature(Cut, externalToolShapes)`.
  - `ws.corner_gusset(tube_a, tube_b, leg=80.0, thickness=4.0, weld_gap=1.0, hole_dia=0.0, flip_a=False, flip_b=False, tab_slot=False, tab_width=20.0, tab_depth=2.5, fit_clearance=0.10, name='CornerGusset', chamfer_nose=None, tab_target=None)` → `tube.corner_gusset`: hỗ trợ `tab_target` `'TubeA'|'TubeB'|'Both'`, vá công thức tiếp xúc sang `(ptOnA-pJ).dot(mA) + directionalHalfExtentMm(mA) + weldGap` cho `SHS/RHS`, ghi `TubeSlotCutSpec` trên ống A và/hoặc B.
  - `ws.welding_jig(tube_a, tube_b, arm_length=40.0, wall=8.0, clearance=0.30, open_slot_deg=110.0, avoid_adjacent_gussets=True, name='WeldingJig')` → `tube.welding_jig`: gọi `WeldingJigStlBuilder::buildJunctionJig(*tA, *tB, req)` với `avoidAdjacentSolids = avoid_adjacent_gussets`, nạp toàn bộ active bodies vào `obstacleShapes`, gắn vào `PartDocument` (`ImportedBodyFeature`).
  - `ws.end_cap(tube, at_end='FinishEnd', direction='Outward', thickness=3.0, setback=1.5, name='TubeEndCap', inset_distance=None, click_point=None)` → `tube.end_cap`: giữ default `FinishEnd` (tương thích Eval v1, xem `D3`), hỗ trợ `at_end='Auto'` gọi `TubeEndCapBuilder::detectBestOpenEnd` + nắp hộp `SHS/RHS`.
- **Solid 3D (`BRepHandleResolverV2Ops.cpp` + `tubescript_solid_v2.py` + `TubeScriptSolidV2Dsl.ts` — chuẩn hóa 100% key/enum của 17 `FeatureRegistry`):**
  - `ws.combine(base, tools, operation='Union', keep_tools=False, name='Combine')` → `solid.boolean` (`firstShapeId`, `secondShapeId`, `extraToolFeatureIds`, `externalTubeMemberIds` khi `tools` chứa `'T*'`, `keepToolBodies`, `booleanType` chuẩn hóa `'Intersect'|'Common' → "Intersection"`).
  - `ws.mirror_3d(target_body='B1', plane='YZ', fuse=False, scope='Bodies', features=None, name='Mirror3D')` → `solid.pattern_3d` (`mode='Mirror'`, hỗ trợ `'XY'|'XZ'|'YZ'`, dict plane, `DatumPlane_*`, hoặc face handle `'B1.F*'` qua `mirrorPlaneRef`).
  - `ws.pattern_3d(...)` mở rộng: `axis_origin`, `axis_dir`, `total_angle`, `equal_spacing`, `dir2_enabled`, `dir2_direction`, `dir2_spacing`, `count2`, `skip_indices`, `scope='Bodies'|'Features'`, `features=[...]`.
  - `ws.chamfer(...)` mở rộng: `angle_deg`, `mode` (chuẩn hóa `'DistAngle' → "DistanceAngle"`).
  - `ws.fillet(...)` mở rộng: `mode='ConstantRadius'|'FaceLoop'|'FullRound'`, `faces` (`faceLoopRefs → edgeRefs`), `full_round_faces` (`fullRoundFaceRefs`).
  - `ws.offset_face(face, offset, target_body=None, name='OffsetFace')`: chấp nhận cả `str` (v1) lẫn `List[str]` (`faceRef` + `extraFaceRefs`, tự hỗ trợ mặt trụ hướng tâm).
  - `ws.move_copy(target_body='B1', translate=(0,0,0), rotate=(0,0,0), pivot=None, copy=False, copy_count=1, from_point=None, to_point=None, from_face=None, to_face=None, align_flip=False, name='MoveCopy')` → `solid.transform_body` (`fromFaceRef`/`toFaceRef → fromPlane`/`toPlane`).
  - `ws.sweep(profile_sketch=None, path_sketch=None, name='Sweep', circular_diameter=None, thin_wall=0.0)` → `solid.sweep` (`profileMode='CircularProfile'`).
  - `ws.loft(sketches, ruled=False, name='Loft', guides=None, start_normal=False, end_normal=False, merge=False, merge_target=None)` → `solid.loft` (`sectionSketchIds` 3+, `guideSketchIds`, `startConstraint`/`endConstraint = "NormalToProfile"`, `mergeResult`, `mergeTargetFeatureId`).
  - `ws.extrude(..., mode='UpToBody', target_body=None)`: hỗ trợ `upToBodyHandle` (`'B*'` hoặc `'T*'`) giải mã sang `upToBodyBrepZ`.

#### Trụ cột 2 — Lịch sử Tham số (`NotchJointSpec` / `TubeSlotCutSpec`) & `VerifierLoop` v2
- `WorkspaceDomainOps.cpp` (`tube.notch`) & `WorkspaceTubeV2DomainOps.cpp` (`tube.sketch_chain`): ghi đầy đủ `NotchJointSpec` (`jointId`, `branchMemberId`, `headerMemberId`, `mode`, `weldGapMm`, `flipSide`, `valid=true`, `diagnostic`, `junctionPointWorld`) qua `tubes.addOrUpdateNotchJoint(...)` để kỹ sư chỉnh tay ống sau khi AI tạo vẫn tự replay và bật ngay Huy hiệu 3D `[ ⇄ | ID-Cope | Gap | ✕ ]`.
- `AutoNotchSolver.cpp`: dùng `boundingRadiusMm()` & `max(W, H)` cho hộp + replay lại toàn bộ `assembly.slotCuts()` sau vòng notch.
- `TubeDfmClearance.cpp`: sửa `TigTorchClearanceChecker::checkJunction` dùng `boundingRadiusMm()` & `directionalHalfExtentMm(rHat)`.
- `VerifierLoopTubeV2Oracles.cpp`:
  - Trên cặp ống có `isBoxSection()`: dò giao bằng `boundingRadiusMm()`, kiểm va chạm chưa notch bằng `BRepAlgoAPI_Common` thực trên `activeShape()` (`volume > 1.0 mm³`), **không báo giả `DFM_LASER_INNER_WALL_PENETRATION`** khi dùng `Box OD Cope`.
  - Thêm oracle **`EndCap`** (xác minh `TubeEndCap` hợp lệ với `FlatPlateDxfExporter` & áp đúng miệng hở `<= 5 mm`) và **`Cut-List`** (`CutListGenerator::generate`: bắt `DFM_CUTLIST_ZERO_LENGTH` nếu `cutLength <= 1 mm` và khóa `DEC-SC-004`).

#### Trụ cột 3 — 3 MCP/RPC Tools (`cad.measure`, `cad.cut_list_bom`, `cad.export_shop_pack`), Host-FS Guard & Self-Measure Loop
- Đặt tập trung tại **`SandboxRpcCadTools.{h,cpp}`**, dùng chung cho `SandboxRpcServer` (WASM / WebSocket / Headless stdio) và `LocalIpcBridge` (`LocalIpcCadTools.cpp` + `try/catch` OCCT), đăng ký đầy đủ vào `tools/list` (`SandboxRpcSketchAndCatalog.cpp`):
  1. **`cad.measure`**: đo 1 hoặc 2 thực thể (`"B1"`, `"B1.F3"`, `"B1.E2"`, `"T1"`, `"STL"`, hoặc `{"point":[x,y,z]}`) qua `UniversalMeasureEngine::measureSingle`/`measurePair` + `ScanBvh::closestPoint` (`↔ STL`), trả chuẩn `minDistanceMm`, `centerToCenterMm`, `maxExtentMm`, `parallelPlaneDistMm`, `angleDeg`, `supplementaryAngleDeg`, `diameterMm`, `radiusMm`, `lengthMm`, `areaMm2`, `point1World`, `point2World`, `deltaMm`, `summary`.
  2. **`cad.cut_list_bom`**: gọi `CutListGenerator::generate(&part, &tubes, densityGCm3)`, trả `tubeRows[]`, `plateRows[]`, `nonFlatRows[]`, `grandTotalMassKg`, tùy chọn `cutListCsv` & `ybcCsv` (chỉ `BentTube`).
  3. **`cad.export_shop_pack`**:
     - **In-Memory (`inMemoryZip=true`, bắt buộc trên WASM & web-ws không có `--workspace-root`):** gọi `ShopPackExporter::exportFabricationPackToBytes(...)` (100% RAM qua `StepPartExporter::exportShapesToBytes`, `FlatPlateDxfExporter::exportShapeToDxfBytes`, `ShopPackZipWriter::buildZipBytes()`, tùy chọn `includeIndividualTubeSteps`) → trả manifest + `zipBase64` hoặc đính khung nhị phân **`TCEX_ZIP` (`formatEnum = 3`)**.
     - **Disk (`outputDir` / `zipOutputPath`):** bị khóa chặt bởi `SandboxRpcHostFsGuard` trả **`-32000` / `ERR_WS_HOST_FS_DISABLED`** nếu vi phạm sandbox.
- **Self-Measure Loop (`orchestrator.py` & `BrowserCopilotOrchestrator.ts` — theo `D2`):**
  - Tối đa `2` vòng read-only tool call (`cad.measure`, `cad.cut_list_bom`, `scan.query_analytic`) trước pha Compile → Verify; cấm tuyệt đối mọi lệnh ghi/export trong vòng tự đo.
  - Nhận diện khối ` ```json {"tool_calls": [...]} ``` ` trước `_extract_code_block`, thực thi RPC đọc, gắn vào `snapshot.measureObservations`, gọi tiếp LLM sinh ` ```python ... ``` `. **0 ms chi phí phát sinh** với prompt trả thẳng TubeScript.

#### Trụ cột 4 — Đồng bộ 1:1 `TubeScript v2` Python ↔ TypeScript + Rebuild `tubecad_kernel.wasm`
- Cập nhật đồng bộ cặp file: `tubescript_{compiler,solid_v2,tube_v2}.py` ↔ `TubeScript{Workspace,SolidV2,Tube}Dsl.ts` + `TubeScriptCodecs.ts`; `prompt_builder.py` ↔ `PromptConstants.ts` + `PromptBuilder.ts`; `orchestrator.py` ↔ `BrowserCopilotOrchestrator.ts`; `providers.py` ↔ `ByokProviders.ts`.
- Mở rộng `W3T1_TubeScriptParityAndSecurity.test.ts`: giữ nguyên `40/40` Eval v1 + `9` `FORBIDDEN_LEAK_KEYS` + bổ sung **20 kịch bản `TubeScript v2`** kiểm tra byte-for-byte JSON parity Python ↔ TS và thực thi thật trên `tubecad_kernel.wasm` mới build (`W3T1` + `W3T3`). Giữ nguyên ranh giới: UI Three.js đồng bộ riêng ở đợt `Web-P4`.

#### Trụ cột 5 — Live UX `TubeCAD.exe`, `Eval Suite v2` & Nghiệm thu Sống (`Antigravity` + `GeminiProvider`)
- **`SpatialCopilotLiveContextWiring.{h,cpp}`:** vá 2 bug `CopilotViewportProbeFilter` (`lastFeatureId`, `min W > 0`), thêm `Ctrl+Click` đa chọn (`<= 8` handles), gọi `raycastTubeAssemblyMember` (nhãn `SHS/RHS` + đồng bộ `SceneBrowserPanel` bật Huy hiệu 3D), nối `UniversalMeasureController::measurementUpdated` → `SpatialCopilotController` → chip `Ctrl+K` & `CadContextSnapshot`.
- **`✎ Tune in Card` mở rộng (theo `D4`):** truyền `createdTubeMemberIds()` từ `ExecutedCadTransaction`; định tuyến `BentTube`/`CutWeld` → `openEditTubeMemberCard`, `Combine` & Solid 3D → `openEditFeatureCard`, `CornerGusset`/`Tab & Slot` → hoàn tác bước AI rồi mở live tool đã `prefillFromParams(...)` không nhân đôi hình học.
- **`L2 Ghost` ngữ cảnh v2:** bổ sung 3 luật (`CornerGusset` trên góc ống đã notch, `EndCap Auto` trên đầu ống hở, `Extrude UpToStl` trên `DatumPlane`/`LiveSection`).
- **`Eval Suite v2` (`20` bài mới tại `tools/ai-eval/tasks_v2_stage_b.py`):** tách độc lập với 40 bài `Eval v1` (`--suite v1|v2|all`), chấm đủ `SHS/RHS`, `Sketch Chain`, `Combine` (Solid + Tube), `Tab & Slot`, `Welding Jig`, `Pattern Feature-Scope`, `FullRound Fillet`, `Dist×Angle Chamfer`, `Self-Measure`, và sửa Header OD sau AI notch xác minh replay.

---

## Phần 3 — Ma trận Edge-Cases (`E1..E15`)

| Mã | Tình huống biên / Bẫy kỹ thuật | Hậu quả nếu bỏ sót | Cơ chế phòng thủ & Kiểm thử |
|---|---|---|---|
| **E1** | `ObjectIdList` trộn ID symbolic âm (`-101`) và handle chuỗi (`"B2"`) | Parse lỗi `ParamTypes.cpp:388`, hoặc tách mảng làm **đảo thứ tự tiết diện `Loft`** | Lưu danh sách giữ nguyên thứ tự gốc; resolve handle chuỗi in-place đúng chỉ số trước `remapBagSymbolicIds`. |
| **E2** | `Extrude(mode='UpToBody', target_body='T1')` hoặc `Combine(base='B1', tools=['T1'])` tới ống | Thiếu `upToBodyBrepZ` / `externalTubeMemberIds` → fail recompute | `BRepHandleResolverV2Ops` trích `tm->activeShape()` từ `TubeFrameAssembly` + mã hóa `upToBodyBrepZ` / `externalToolBrepsZ` + gắn `externalTubeMemberIds`. |
| **E3** | `SHS/RHS` `Box OD Cope` bị `VerifierLoop` báo giả `DFM_LASER_INNER_WALL_PENETRATION` / lỗi TIG | AI kẹt vòng sửa vô hạn trên mọi khung thép hộp | Kiểm `isBoxSection()`/`requiresBoxOdFallback` trước; dùng `boundingRadiusMm()`, `directionalHalfExtentMm()`, `BRepAlgoAPI_Common` thực trên `activeShape()`. |
| **E4** | `CornerGusset` trên `SHS/RHS` có `rotation_deg != 0` hoặc `alignment != Center` | `outerRadiusMm()` gây hở > 5 mm hoặc đâm xuyên thành hộp | Dùng `(ptOnA - pJ).dot(mA) + directionalHalfExtentMm(mA) + weldGap` khớp 100% `TubeFabTools.cpp:285-287`. |
| **E5** | `cut_weld_tube` kiểu `SHS/RHS` giữ mặc định `cutWeldSpec.outerDiameterMm = 38.0` | Các bộ lọc đọc `outerDiameterMm()` nhận nhầm `RHS 80×40` thành `Ø38` | Tự đồng bộ `spec.outerDiameterMm = std::min(effW, effH)` khi tạo `SquareShs`/`RectangularRhs`. |
| **E6** | Gọi `auto_notch_all` sau `tab_and_slot` / `corner_gusset(tab_slot=True)` | `AutoNotchSolver::solve` bắt đầu từ `rawShape`, **xóa mất các khe `TubeSlotCutSpec`** | Replay lại toàn bộ `assembly.slotCuts()` sau vòng notch trong `AutoNotchSolver::solve`. |
| **E7** | Gửi `"Intersect"` vào `BooleanFeatureDef` hoặc `"DistAngle"` vào `ChamferFeatureDef` | Rơi âm thầm về `Union` / `Symmetric` (sai hình học không báo lỗi) | Compiler Python & TS chuẩn hóa alias → `"Intersection"` / `"DistanceAngle"` + unit test đo thể tích & góc vát. |
| **E8** | `Fillet(mode='FullRound', full_round_faces=[...])` không truyền `radius` hoặc `radius=0` | `FilletFeatureDef::validate()` báo `ERR_INVALID_RADIUS` | Bỏ check `radiusMm < 0.01` khi `filletMode == "FullRound"` + tự suy `baseFeatureId` từ `fullRoundFaceRefs[0]`. |
| **E9** | `WorkspaceDomainOp` (`tube.tab_and_slot`) truyền handle chuỗi `plate='B1'` | `resolveTransactionHandles` bỏ qua `WorkspaceDomainOp` → không tìm thấy body | Mở rộng `resolveTransactionHandles` xử lý `WorkspaceDomainOp` (cả single-op & multi-op fork). |
| **E10** | `cad.export_shop_pack` nhận `outputDir`/`zipOutputPath` qua `--mode=web-ws` hoặc WASM | Rò ghi file ra ổ đĩa host (sandbox escape / path traversal) | Chặn ở `SandboxRpcHostFsGuard` trả `-32000` / `ERR_WS_HOST_FS_DISABLED` + 6 negative security tests (`../`, `C:foo`, backslash, absolute). |
| **E11** | `ShopPackExporter::exportFabricationPackToBytes` trong WASM 32-bit với khung lớn | Ghi file tạm đĩa hoặc tràn RAM `wasm32` | 100% RAM (0 disk I/O), chuyển nhị phân qua `TCEX_ZIP` (`fmt=3`) + cờ `includeIndividualTubeSteps`. |
| **E12** | LLM trả ` ```json {"tool_calls":[...]} ``` ` trong pha Self-Measure hoặc gọi vòng lặp dài | `_extract_code_block` băm hỏng JSON hoặc lặp vô hạn | Nhận diện tool_calls trước `_extract_code_block`; khóa cứng `<= 2` vòng, whitelist 3 method read-only. |
| **E13** | `✎ Tune in Card` cho `BentTube`/`CutWeld` không có `memberId`, hoặc `Gusset`/`TabSlot` nhân đôi | Không mở được card sửa ống, hoặc tạo 2 tấm / cắt khe 2 lần | Trả `createdTubeMemberIds()` từ `ExecutedCadTransaction`; với `Gusset`/`TabSlot` undo giao dịch AI rồi mở card đã `prefillFromParams` (`D4`). |
| **E14** | `CopilotViewportProbeFilter` pick mặt khối đã có Fillet/Hole hoặc pick nhầm mặt sau | Dùng `sourceFeatureId` sai feature cuối & `inter.More()` lấy mặt đầu chưa sort | Dùng `lastFeatureId >= 0 ? lastFeatureId : sourceFeatureId` + lấy `min W > 0` trên mọi active bodies + `raycastTubeAssemblyMember`. |
| **E15** | Thay đổi default `end_cap` hoặc cấp `symbolicFeatureId` trên op v1 | Dịch `_next_sym_id` (`-101, -102...`) → vỡ byte-for-byte parity `W3T1` & Eval v1 | Giữ nguyên default `at_end='FinishEnd'`, giữ nguyên `_alloc_sym()` cho mọi hàm v1, chỉ xuất key mới khi khác mặc định (`D3`). |

---

## Phần 4 — Lộ trình 8 Lát cắt Dọc TDD (`C2-S1 .. C2-S8`) & Tiêu chí Nghiệm thu

Mỗi lát cắt tuân thủ nghiêm **RED → GREEN → REFACTOR** và chạy `check_guardrails.ps1` (`0` vi phạm) trước khi chuyển lát kế tiếp.

| Lát cắt | Phạm vi kỹ thuật | File mới / trọng tâm | Cổng kiểm thử bắt buộc |
|---|---|---|---|
| **`C2-S1`** | **Layer 2 Solid 3D v2 & Ordered `ObjectIdList` Handle Resolution** (`FeatureRegistry == 17`) | `ParamTypes.cpp`, `FeatureDefsSweepLoftRib.cpp`, `FeatureDefsEdgeAndHole.cpp`, `BRepTopologyHandleResolver.cpp`, **`BRepHandleResolverV2Ops.cpp`** (NEW), `CadTransactionExecutor.cpp` | CTest mới **`CopilotV2SolidDomainTest`**: kiểm chứng 10/10 lệnh Solid 3D v2 (`combine` Solid+Tube Union/Cut/Intersection, `mirror_3d`, `pattern_3d` Circular/Dir2/Skip/Features, `chamfer` DistanceAngle, `fillet` FullRound/FaceLoop, `offset_face` trụ & đa mặt, `move_copy` Copy N/P2P/FaceMate, `sweep` CircularProfile, `loft` 3+/Guides/Normal, `extrude` UpToBody). |
| **`C2-S2`** | **Layer 2 Tube/Weldments v2 + Lịch sử Ngàm Tham số + `VerifierLoop` `SHS/RHS` DFM** | `WorkspaceDomainOps.cpp`, **`WorkspaceTubeV2DomainOps.cpp`** (NEW), `AutoNotchSolver.cpp`, `TubeDfmClearance.cpp`, `VerifierLoopDfmOracles.cpp`, **`VerifierLoopTubeV2Oracles.cpp`** (NEW), `TubeCenterlineGraphExporter.cpp`, `CadContextSnapshot.cpp` | CTest mới **`CopilotV2TubeHistoryAndDfmTest`**: `SHS/RHS` alignment/rotation, `sketch_chain` Miter/Butt, `tab_and_slot` (`FeatureRegistry == 17` + `TubeSlotCutSpec`), `corner_gusset` Both A&B + `directionalHalfExtentMm`, `welding_jig` né Gusset, `end_cap` Auto + hộp, kiểm sửa tay ống sau AI notch tự replay & `notchJoints` non-empty, `VerifierLoop` `R == 10.0` trên `Box OD Cope` + oracle `EndCap`/`Cut-List`. |
| **`C2-S3`** | **3 MCP/RPC Tools (`cad.measure`, `cad.cut_list_bom`, `cad.export_shop_pack`) + Host-FS Guard + `TCEX_ZIP`** | `ShopPackExporter.{h,cpp}`, **`SandboxRpcCadTools.{h,cpp}`** (NEW), `SandboxRpcEngine.cpp`, `SandboxRpcWebMethods.cpp`, `SandboxRpcSketchAndCatalog.cpp`, `SandboxRpcHostFsGuard.cpp`, `LocalIpcBridge.cpp`, **`LocalIpcCadTools.cpp`** (NEW) | CTest mới **`CopilotV2RpcToolsAndSecurityTest`**: `cad.measure` chính xác `<= 0.01 mm` (B-Rep↔B-Rep/Tube/STL), `cad.cut_list_bom` (`DEC-SC-004`), `cad.export_shop_pack` in-memory ZIP + `TCEX_ZIP` (`fmt=3`) + disk mode + 6 vector tấn công Host-FS trả `-32000` / `ERR_WS_HOST_FS_DISABLED` + `tools/list` đồng nhất giữa `SandboxRpcServer` & `LocalIpcBridge`. |
| **`C2-S4`** | **Đồng bộ 1:1 `TubeScript v2` Python ↔ TypeScript + Prompt Pack v2 (0% Leakage)** | `tubescript_compiler.py`, **`tubescript_{solid_v2,tube_v2}.py`** (NEW), `prompt_builder.py`; `TubeScriptWorkspaceDsl.ts`, **`TubeScriptSolidV2Dsl.ts`** (NEW), `TubeScriptTubeDsl.ts`, `TubeScriptCodecs.ts`, `PromptConstants.ts`, `PromptBuilder.ts` | Mở rộng Vitest **`W3T1_TubeScriptParityAndSecurity.test.ts`**: giữ `40/40` Eval v1 + thêm `20/20` kịch bản `TubeScript v2` byte-for-byte Python ↔ TS parity + 0 rò 9 key cấm. |
| **`C2-S5`** | **Self-Measure Orchestrator Loop (Py + TS) + Rebuild `tubecad_kernel.wasm` + `TCEX_ZIP` Web Protocol** | `orchestrator.py`, `providers.py`, `antigravity_bridge_cli.py`; `BrowserCopilotOrchestrator.ts`, `ByokProviders.ts`, `IKernelTransport.ts`, `LocalWorkerWsTransport.ts`, `TcmsSectionTypes.ts`, `WasmKernelWorker.ts`; rebuild `tubecad_kernel.{mjs,wasm}` | Vitest **`W3T1` + `W3T2` + `W3T3`** chạy `TubeScript v2`, `cad.*` & Self-Measure 2-pha trên **`tubecad_kernel.wasm` mới**; loopback HTTP mock test cho **`GeminiProvider`** (kiểm header `x-goog-api-key`, `systemInstruction`, multi-turn `cad.measure`, 0 key leak). |
| **`C2-S6`** | **Live UX `TubeCAD.exe`: `Active Selection` (multi-pick + Tube + Measure), `✎ Tune in Card` v2 & `L2 Ghost` v2** | **`SpatialCopilotLiveContextWiring.{h,cpp}`** (NEW), `WorkspaceStage2BWiring.cpp`, `StageB3ModifyMeasureWiring.cpp`, `SpatialCopilotController.{h,cpp}`, `SpatialCopilotAssistAndSidecar.cpp`, `SpatialCopilotOverlays.cpp`, `UniversalMeasureController.{h,cpp}`, `TubeFabTools.{h,cpp}`, `TubeTabAndSlotTool.{h,cpp}` | CTest `Stage4CopilotBridgeAndUxTest` mở rộng + **`CopilotV2LiveUxTest`**: multi-pick không chọn mặt sau, raycast `SHS/RHS` đồng bộ bật Huy hiệu 3D, `MeasureResult` lên chip `Ctrl+K` & snapshot, `Tune in Card` cho `BentTube`/`CutWeld`/`CornerGusset`/`Tab & Slot`/`Combine`, và 3 luật `L2 Ghost` mới. |
| **`C2-S7`** | **`Eval Suite v2` (20 bài chuẩn Stage B-2/B-3/B-4) & Regression Guard** | **`tools/ai-eval/tasks_v2_stage_b.py`** (NEW), `tools/ai-eval/run_benchmark.py` (`--suite v1\|v2\|all`), `tools/ai-eval/golden_references_v2.json` (NEW), `tools/ai-eval/smoke_gemini_v2.py` (NEW) | CTest **`CopilotV2EvalSuiteTest`**: `20/20` Eval v2 PASS (`MockDeterministicProvider` + `Track B1` replay hash khớp 20/20) đồng thời giữ xanh `40/40` Eval v1 (`Stage4SidecarAndEvalTest`). |
| **`C2-S8`** | **Cổng Nghiệm thu Sống Cuối cùng `G-C2` (`TubeCAD.exe` Live + `Antigravity Live Bridge` + `GeminiProvider` Verification)** | `debug_output/copilot-v2/g-c2-live/` (ảnh chứng cứ `G-C2-01..08.png` + `.zip` thật + báo cáo) | 1. Full Release CTest (**`120/120`** PASS, 0 regression).<br>2. Full Web Lite Vitest PASS trên `tubecad_kernel.wasm` mới.<br>3. `check_guardrails.ps1`: `0` violations, `MainWindow.cpp == 380`, `32` ratchets không đổi, `FeatureRegistry == 17`.<br>4. Live Computer Use trên `TubeCAD.exe` (`1366×768`, `Photo Booth` & `Dark Sky`) qua **`Antigravity Live Bridge` (0-key)**:<br>   - AI tự đo `cad.measure` → dựng khung hộp `RHS 60×40` + `notch` → bấm `Tab` → sửa ống xác nhận replay + hiện Huy hiệu 3D `[⇄ \| Box OD \| Gap \| ✕]`.<br>   - AI dựng `CornerGusset (Both A&B)` + `Tab & Slot` → bấm **`✎ Tune in Card`** chỉnh tham số thật không nhân đôi.<br>   - Chọn đa thực thể trên viewport + đo `UniversalMeasure` → bấm `Ctrl+K` sinh `Combine` / `Fillet FullRound` / `MoveCopy FaceMate`.<br>   - Chạy `cad.cut_list_bom` + `cad.export_shop_pack` xác nhận `.zip` hợp lệ trên đĩa.<br>   - Trả `TubeCAD.exe` về `L0 Off` sạch, đóng sạch (`0` process/worker mồ côi), gọi `ControlStatus(release=true)`.<br>5. `GeminiProvider` xác nhận xanh 100% qua loopback mock (và chạy live ngay bằng `smoke_gemini_v2.py` nếu user cung cấp `GEMINI_API_KEY`). |

---

## Phần 5 — 5 Quyết định Thiết kế Cần Chốt (`D1–D5`) Trước Khi Code

| ID | Vấn đề thiết kế | Khuyến nghị (`Recommended`) | Phương án thay thế |
|---|---|---|---|
| **`D1`** | **Rebuild `tubecad_kernel.wasm` ngay trong đợt AI Co-Pilot v2?** | **Rebuild `tubecad_kernel.{mjs,wasm}` ngay ở `C2-S5`** bằng Emscripten SDK sẵn có (`out/wasm-sdk/toolchain/emsdk`), đồng bộ `apps/web-lite/dist/wasm/` và chạy `W3T1/W3T3` trên WASM thật (vẫn giữ phần đồng bộ UI Three.js cho đợt `Web-P4`). | Chỉ đồng bộ compiler TS (`W3T1` AST), giữ binary WASM cũ `2026-12-02` (Web Lite chưa chạy được TubeScript v2 & `cad.*` thật). |
| **`D2`** | **Giao thức Self-Measure (`cad.measure` / `cad.cut_list_bom`) cho LLM** | **Giao thức 2-pha thống nhất mọi provider:** LLM trả ` ```json {"tool_calls": [...]} ``` ` (tối đa `2` vòng, whitelist 3 tool read-only) trước khi trả ` ```python ... ``` ` TubeScript — hoạt động giống hệt trên Desktop Python, Web TS, Antigravity Bridge, Gemini và Ollama. | Viết native Function Calling riêng cho từng API (`Gemini` vs `OpenAI` vs `Ollama`), tăng độ phức tạp và dễ vỡ trên model local. |
| **`D3`** | **Mặc định `at_end` của `ws.end_cap` & tương thích ngược Eval v1** | **Giữ default `at_end='FinishEnd'`** trong compiler (0% phá AST parity & golden hash Eval v1), thêm giá trị `at_end='Auto'` gọi `detectBestOpenEnd` và hướng dẫn dùng `at_end='Auto'` trong System Prompt v2. | Đổi default sang `'Auto'` (rủi ro lệch vị trí nắp & vỡ golden hash Eval v1). |
| **`D4`** | **Cơ chế `✎ Tune in Card` cho `CornerGusset` & `Tab & Slot`** | **Undo bước AI vừa commit rồi mở `CornerGussetTool` / `TubeTabAndSlotTool` đã `prefillFromParams(...)`** đầy đủ tham số & chọn sẵn ống/tấm, hiện ngay Live Ghost để chỉnh và nhấn `OK` (tránh nhân đôi tấm/khe, giữ `FeatureRegistry == 17`). `BentTube`/`CutWeld` mở thẳng `openEditTubeMemberCard`; `Combine` mở thẳng `openEditFeatureCard`. | Mở tool tạo mới ở trạng thái rỗng (kỹ sư phải chọn lại ống & nhập lại toàn bộ thông số). |
| **`D5`** | **Kiểm chứng `GeminiProvider` khi máy chưa có `GEMINI_API_KEY`** | **Khóa kiểm chứng tự động (CTest + Vitest) bằng Loopback HTTP Mock Server** đúng chuẩn Gemini `v1beta:generateContent` + tạo script `tools/ai-eval/smoke_gemini_v2.py` để test live 1 lệnh khi có key; nghiệm thu sống `G-C2` trên `TubeCAD.exe` chạy trực tiếp bằng **`Antigravity Live Bridge` (0-key)**. | Chặn đóng cổng `G-C2` chờ cấu hình `GEMINI_API_KEY` thật. |

---

## Phần 6 — Lưu ý Kỹ thuật Cần Kiểm tra Sớm Khi Triển khai

1. **Tương thích Emscripten (`C2-S5`):** kiểm tra sớm ở đầu `C2-S5` các file Stage B-4 mới được đưa vào `TubeCADWasm.cmake` (đặc biệt `BRepMesh_IncrementalMesh` có tham số đa luồng `Standard_True` hoặc `QDir`/`QSaveFile` trong `ShopPackExporter.cpp`) để bọc `#if defined(__EMSCRIPTEN__)` chuẩn nếu cần.
2. **Đỉnh RAM `wasm32` cho `exportFabricationPackToBytes`:** cung cấp tham số `includeIndividualTubeSteps` (mặc định `true` trên Desktop, có thể tắt cho assembly lớn trên `wasm32`) và đo bộ nhớ trong `W3T3`.
3. **Khớp `SketchChain` 3 ống chụm đỉnh:** khi ghi `NotchJointSpec` cho `tube.sketch_chain`, lưu chính xác `junctionPointWorld` từng cặp thanh kề để `recomputeNotchJoints()` tái tạo đúng góc Miter khi chỉnh sửa về sau.
4. **Đồng nhất `CommitCornerGussetCommand` thủ công (`TubeFabTools.cpp:71-76`):** khi bổ sung `prefillFromParams` ở `C2-S6`, bổ sung luôn `addSlotCut` để ke góc tạo tay và ke góc do AI tạo đồng nhất 100% hành vi replay khe `Tab & Slot`.
