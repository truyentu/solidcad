# Kế hoạch Kỹ thuật Chi tiết — `AI Co-Pilot v2` (`Dual-Edition Desktop + Web TubeScript Sync`)

- **Trạng thái:** `CLOSED & VERIFIED (D1–D5 APPROVED & EXECUTED — C2-S1..C2-S7 + LIVE GATE G-C2 PASS, 120/120 CTest, 36/36 Vitest, 0 Guardrail Violations)`
- **Ngày lập / đóng:** `2026-12-03` / `2026-12-04`
- **Tài liệu nền đối chiếu:**
  - [UPGRADE_STATUS.md](../UPGRADE_STATUS.md): Toàn bộ **5/5 chặng Desktop UI v2.0** (`Stage UI-1`, `Stage B-1..B-4` + Gates `G-B1..G-B4`) đã `CLOSED & VERIFIED`, **`115/115` Release CTest PASS** (+ `14/14` post-polish PASS), `853` file C++ first-party, **`0` guardrail violations**, `MainWindow.cpp == 380` (khóa cứng), `32` ratchets giữ nguyên, `FeatureRegistry == 17`, `Eval v1 == 40`, `FORBIDDEN_LEAK_KEYS == 9`.
  - [SPEC_DESKTOP_UI_V2.md](../specs/SPEC_DESKTOP_UI_V2.md), [2026-11-28-stage4-sidecar-eval-and-copilot.md](2026-11-28-stage4-sidecar-eval-and-copilot.md), [2026-11-29-branch2-prompt-pack-eval-and-live-bridge.md](2026-11-29-branch2-prompt-pack-eval-and-live-bridge.md), [2026-12-03-stage-b-4-tube-weldments-cutlist-and-scan-1click.md](2026-12-03-stage-b-4-tube-weldments-cutlist-and-scan-1click.md).
- **Môi trường kiểm chứng đo trực tiếp trên workspace (`C:/Users/PC/Documents/stl_CAD`):**
  - Toolchain Desktop & Web: `out/vscode-build/bin/Release/{TubeCAD.exe,tubecad_worker.exe}` sẵn sàng; `inspire-venv/Scripts/python.exe = True`, `out/wasm-sdk/toolchain/bootstrap-python/python.exe = True`, `out/wasm-sdk/toolchain/node/node.exe = True`, `out/wasm-sdk/toolchain/emsdk/upstream/emscripten/em++.bat = True`.
  - `out/wasm-sdk/dist/tubecad_kernel.wasm` & `apps/web-lite/dist/wasm/tubecad_kernel.wasm`: `29,144,049` bytes, timestamp `2026-12-02 19:40:17` (tụt hậu trước Stage B-2/B-3/B-4).
  - `GEMINI_API_KEY`: `False` (chưa đặt env trên máy).

---

## Nguyên tắc An toàn Cứng (`tubecad-architecture-guard` & Dual-Edition Invariants)

1. **Khóa cứng 0 dòng chỉnh sửa:**
   - `src/app/MainWindow.cpp` (`380/380` dòng), `.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json` (`32` ratchets, `0` legacy `src/core` VTK allowlist), `src/wasm/TubeCadKernelWasmAbi.cpp` (`544`), `src/app/TubeFrameController.cpp` (`544`), `libs/TubeCAD.TubeCore/src/TubeNotchEngine.cpp` (`543`).
2. **Kiến trúc 4 tầng phi chu trình & WASM-Safe:**
   - **Layer 1–2 (`TubeCAD.Geometry`, `TubeCAD.Scan`, `TubeCAD.Solver`, `TubeCAD.Model`, `TubeCAD.TubeCore`, `TubeCAD.Workspace`)** tuyệt đối **0% VTK, 0% `QtWidgets`, 0% `QtGui`**. Toàn bộ file mới ở `TubeCAD.Workspace` phải biên dịch sạch trên cả **MSVC x64** và **Emscripten WASM** (chỉ `LocalIpcBridge.cpp` & `LocalIpcCadTools.cpp` đặt trong `if(NOT EMSCRIPTEN)`).
   - Trần kích thước file: `<= 550` dòng `.cpp` / `<= 220` dòng `.h` cho C++ (mục tiêu file mới `<= 380 / 160`), `<= 450` dòng cho TypeScript Web Lite.
3. **Bảo toàn 100% bất biến hiện hữu:**
   - **`FeatureRegistry::allDefinitions().size() == 17`** (`test_web_p2_kernel_bridge.cpp:111-113`): `tab_and_slot` dùng `BooleanFeature(externalToolShapes)` + `TubeSlotCutSpec`, `welding_jig` dùng `ImportedBodyFeature`, tuyệt đối không tạo định nghĩa thứ 18.
   - **`DEC-SC-004`:** `CutWeldMember` (kể cả `SHS/RHS`) không bao giờ có `CLR/YBC/piPoints`; `YBC_Tables.csv` có `0` dòng `CutWeld`.
   - **Strict Additive Backward Compatibility:** Giữ nguyên 100% tên/thứ tự/default tham số v1 trong `TubeScript`; chỉ phát khóa JSON mới khi tham số v2 được truyền khác mặc định để toàn bộ **`40/40` Eval v1**, **`115/115` CTest**, **`FORBIDDEN_LEAK_KEYS (9)`**, và `W3T1` giữ nguyên parity byte-for-byte.

---

## Phần 1 — 15 Phát hiện Kiểm toán Mã nguồn Thực tế (`F1..F15`) & Ngân sách Số dòng

### 1.1. 15 Phát hiện Kiểm toán Độc lập từ Mã nguồn Hiện tại

| ID | Khu vực | Phát hiện thực tế (`file:line`) | Mức độ |
|---|---|---|:---:|
| **`F1`** | Layer 2 Tube DomainOps | `WorkspaceDomainOps.cpp:226-239` (`tube.cut_weld_member`) bỏ qua toàn bộ trường `SHS/RHS` (`sectionProfile`, `sectionWidthMm`, `sectionHeightMm`, `cornerRadiusMm`, `alignment`, `rotationDeg`, `refUpHint`) dù `TubeFrameModel.h:57-63` đã hỗ trợ đầy đủ. Chưa có `tube.sketch_chain` (dù `TubeSectionProfileBuilder.h:61-71` đã có sẵn `extractSegmentsFromSketch` + `buildStructuralGroup`), `tube.tab_and_slot` (dù `TabAndSlotAutoFrame.h:36` đã có), và `tube.welding_jig` (`WeldingJigStlBuilder.h:16-48` nhận 2 ống `tubeA/tubeB`, `armLengthMm=40`, `wallThicknessMm=8`, `fdmClearanceMm=0.30`, `openSlotAngleDeg=110`, `avoidAdjacentSolids=true`, `obstacleShapes`). | **Cao** |
| **`F2`** | Layer 2 `corner_gusset` & `end_cap` | • `WorkspaceDomainOps.cpp:326-381` (`tube.corner_gusset`): chưa đọc `chamferNoseMm` & `tabTargetMode` (`TubeA/TubeB/Both`), đang dùng sai `outerRadiusMm()` (dòng 357–358) thay vì `(ptOnA - pJ).dot(mA) + directionalHalfExtentMm(mA)` như `TubeFabTools.cpp:285-287` (lệch `8.28 mm` trên `SHS 40×40`!), và chưa ghi `TubeSlotCutSpec`.<br>• `WorkspaceDomainOps.cpp:383-413` (`tube.end_cap`): chưa hỗ trợ `endSelect='Auto'` gọi `TubeEndCapBuilder::detectBestOpenEnd` (dù `buildEndCap` đã hỗ trợ sẵn nắp hộp `SHS/RHS`). | **Cao** |
| **`F3`** | Lịch sử Tham số `NotchJointSpec` & `TubeSlotCutSpec` | • `WorkspaceDomainOps.cpp:241-282` (`tube.notch`) chỉ gọi `setNotchedShape`, không ghi `NotchJointSpec` (`branchMemberId`, `headerMemberId`, `mode`, `weldGapMm`, `flipSide`, `valid`, `diagnostic`, `junctionPointWorld` ở `TubeNotchHistory.h:42-52`) → sửa ống về sau mất ngàm và không hiện Huy hiệu 3D `[⇄ \| ID-Cope \| Gap \| ✕]`.<br>• `AutoNotchSolver.cpp:126,219` vẫn dùng `outerRadiusMm()` / `outerDiameterMm()` và không replay lại `assembly.slotCuts()` sau khi cắt ngàm.<br>• Ghi `NotchJointSpec` **không đổi** `computeExtraDomainHash()` (`WorkspaceDomainOps.cpp:96-173`) → bảo toàn 100% golden hash Eval v1! | **Nghiêm trọng** |
| **`F4`** | `VerifierLoop`, `TigTorch` & Snapshot mù `SHS/RHS` | • `VerifierLoopDfmOracles.cpp:141-283` dùng `outerDiameterMm()/outerRadiusMm()/innerRadiusMm()` → sót giao cắt hộp và báo giả `DFM_LASER_INNER_WALL_PENETRATION` trên `Box OD Cope`.<br>• `TubeDfmClearance.cpp:352,378,450-456` (`TigTorchClearanceChecker::checkJunction`) cũng dùng `outerRadiusMm()` → đặt điểm hàn chui vào trong thành hộp gây báo giả `DFM_TIG_TORCH_BLOCKED`!<br>• `TubeCenterlineGraphExporter.cpp:84-87,145-197` (thuộc `TubeCAD.Workspace`) và `CadContextSnapshot.cpp:296-319` chưa xuất metadata `SHS/RHS`, `notchJoints`, `slotCuts`, `lastMeasureResult`. | **Nghiêm trọng** |
| **`F5`** | Lỗ hổng `ParamTypes`, `FeatureDefs*` & `BRepTopologyHandleResolver` cho Solid 3D B-2/B-3 | 1. `ParamTypes.cpp:306-311,385-392`: `ObjectIdList` không đọc/ghi chuỗi (`["B2","B3"]`, `["S3"]`); đồng thời `pv_obj_list` (`tubescript_compiler.py:177-184`) và `pvObjList` (`TubeScriptCodecs.ts:186-189`) ép `int()` → crash khi compile!<br>2. Hợp đồng tên khóa/enum thật ở `FeatureDefsEdgeAndHole.cpp`: `BooleanFeatureDef` (`348-404`) dùng `firstShapeId`, `secondShapeId`, `extraToolFeatureIds`, `keepToolBodies`, `hasExternalTools`, `booleanType = "Union"\|"Cut"\|"Intersection"` (gửi `"Intersect"` rơi âm thầm về `Union`!); `ChamferFeatureDef` (`138-142`) dùng `chamferMode = "DistanceAngle"` (gửi `"DistAngle"` rơi về `Symmetric`!); `FilletFeatureDef::validate` (`42-49`) chặn `radiusMm < 0.01` ngay cả với `FullRound`.<br>3. `LoftFeatureDef` (`FeatureDefsSweepLoftRib.cpp:85-155`) dùng `startConstraint`/`endConstraint`, chưa nối `guideSketchIds`/`mergeResult`/`mergeTargetFeatureId`; `Pattern3DFeatureDef` (`FeatureDefsModifyAndBody.cpp:252-340`) chưa nối `axisTopoRef`/`mirrorFaceRef` (không có `keepOriginal`, chỉ có `fuseWithParent`).<br>4. `BRepTopologyHandleResolver.cpp:61-95,313-486` bỏ qua `WorkspaceDomainOp`, chưa resolve `ObjectIdList`, `FaceLoop`→`edgeRefs`, `FullRound` base, `fromFaceRef`/`toFaceRef`→planes, `upToBodyHandle` (`B*`/`T*`), và `BooleanFeature` `externalToolTubeIds` (`T*` cắt vào `B*`) — đặc biệt phải phân loại tiền tố `B*`/`S*`/`T*` để không báo `ERR_UNKNOWN_TOPO_HANDLE` cho ống `T*`! | **Nghiêm trọng** |
| **`F6`** | MCP/RPC Tools, `tools/list` & Host-FS Guard | • `UniversalMeasureEngine` (`measureSingle`/`measurePair`), `CutListGenerator`, `ShopPackExporter`, `ShopPackZipWriter::buildZipBytes()`, `StepPartExporter::exportShapesToBytes`, `FlatPlateDxfExporter::exportShapeToDxfBytes` đều 100% Layer 2 & đã build vô điều kiện cho WASM.<br>• `SandboxRpcHostFsGuard.cpp:156-171` thiếu khóa `outputDir`, `outputDirectory`, `zipOutputPath`, `exportPath`, `shopPackDir`, `stlOutputPath`, `outputPath` trong cả `kTopPathKeys` & `kBagPathKeys` (trả chuẩn JSON-RPC **`-32000`** + **`ERR_WS_HOST_FS_DISABLED`**).<br>• `SandboxRpcSketchAndCatalog.cpp` (`441/550`) đang giữ `tools/list` & `domainOpSchemas`; `LocalIpcBridge.cpp` (`546/550`) chưa có `tools/list`, 3 RPC mới và thiếu `try/catch` OCCT ở `handleRpcEnvelope`. | **Nghiêm trọng** |
| **`F7`** | Self-Measure Loop vướng Provider + `sidecar_cli.py` | • `providers.py:39-42,580,657` & `ByokProviders.ts:110,188,272` luôn chạy `_extract_code_block` và gán cứng `kind='tubescript'` → phải tách loại `kind='tool_call'` trước khi `orchestrator.py` & `BrowserCopilotOrchestrator.ts` chạy tối đa 2 vòng đo read-only.<br>• `sidecar_cli.py:98-120` chỉ chuyển `activeUserSelection` & `activeCropBoxMm` từ `TubeCAD.exe` sang worker snapshot — chưa chuyển `lastMeasureResult` nên số đo sống bị rơi dọc đường nếu không nối thêm! | **Cao** |
| **`F8`** | Đồng bộ `TubeScript v2` Python ↔ TypeScript | `tubescript_compiler.py` (`1,226` dòng) & `TubeScriptWorkspaceDsl.ts` (`350`) + `TubeScriptTubeDsl.ts` (`146`) hiện chỉ có 13 Solid + 7 Tube + 3 Datum/Scan ops (chưa có `combine`, `mirror_3d`, `move_copy`, `sketch_chain_tubes`, `tab_and_slot`, `welding_jig` và các tham số mở rộng B-2/B-3/B-4). Cú pháp topo handle chuẩn là **dấu chấm `.`** (`"B1.F3"`, `"B1.E2"`). | **Cao** |
| **`F9`** | WASM Binary cũ & `TCEX_ZIP` ở 3 file TS | `tubecad_kernel.wasm` cũ hơn Stage B-2..B-4; `W3T1_TubeScriptParityAndSecurity.test.ts:115-270` **chạy thật trên `tubecad_kernel.mjs`**. Đồng thời cần bổ sung `TCEX_ZIP` (`formatEnum = 3`) ở đủ 3 file: `IKernelTransport.ts`, `WasmKernelWorker.ts`, và **`LocalWorkerWsTransport.ts:109-117`**. | **Cao** |
| **`F10`** | Live UX `Active Selection` & `UniversalMeasure` → `Ctrl+K` | `WorkspaceStage2BWiring.cpp:432-504` (`537/550`) có 2 bug thật trong `CopilotViewportProbeFilter`: dùng `b.sourceFeatureId` thay vì `lastFeatureId` và lấy giao điểm mặt đầu tiên (có thể trúng mặt SAU!), chưa có `Ctrl+Click` đa chọn (`<= 8`), chưa tái dùng `raycastTubeAssemblyMember` (`TubeFrameControllerB4Ops.cpp:428-457`) cho ống `SHS/RHS`. `UniversalMeasureController` chưa có signal `measurementUpdated(MeasureResult)`. | **Cao** |
| **`F11`** | Live UX `✎ Tune in Card` (lỗi luồng ID ống) & `L2 Ghost` | `SpatialCopilotController.cpp:236-248,328-348` đang ẩn `Tune in Card` với mọi `WorkspaceDomainOp`, và truyền `prop.resolvedTx` **trước execute** (chưa có `assignedMemberId`) + `createdIds` rỗng với ống vào `m_tuneInCardCb`. Phải lấy `executedTx` + `createdTubeMemberIds` từ `ExecutedCadTransaction` / `CadTransactionUndoCommand` và tránh nhân đôi tấm khi mở `CornerGusset` / `Tab & Slot`. `L2 Ghost` mới có 2 luật; cần bổ sung 3 luật ngữ cảnh khung ống/scan. | **Cao** |
| **`F12`** | Runtime Python & Bridge CLI | `SpatialCopilotOverlays.cpp:240-245` đã có sẵn `Antigravity (Live Bridge)` & `Gemini (env)` (`gemini:gemini-2.5-pro`). Nên thêm fallback `out/wasm-sdk/toolchain/bootstrap-python/python.exe` vào `findPython3Executable()` (`SpatialCopilotAssistAndSidecar.cpp:289-305`), và thêm subcommand `measure`, `cut-list`, `shop-pack` vào `tools/tubecad-ai-sidecar/antigravity_bridge_cli.py` (`420` dòng). | **Trung bình** |
| **`F13`** | `FeatureDefs*` `m_specs` | `Fillet/Chamfer/OffsetFace/Pattern3D/TransformBody` chưa khai báo đủ `m_specs` mới cho `workspace.get_catalogs`; bổ sung nhẹ giữ nguyên `FeatureRegistry == 17` và kiểm tra lại `ParamExpressionAndCardSchema.test.ts`. | **Thấp–TB** |
| **`F14`** | `CadTransactionExecutor` `symbolicFeatureId` | `CadTransactionExecutor.cpp:288-296` mới map `symbolicMemberId → assignedMemberId`, chưa map `symbolicFeatureId → domainCreatedPartFeatIds.front()`. Bổ sung 4 dòng cho phép `tab_and_slot` / `welding_jig` trả về handle dùng tiếp trong cùng transaction (giữ nguyên `corner_gusset` / `end_cap` không gọi `allocSym()` để không dịch ID âm Eval v1!). | **Trung bình** |
| **`F15`** | `CornerGussetTool` UI `TubeSlotCutSpec` | `TubeFabTools.cpp:71-76` chưa ghi `TubeSlotCutSpec` như `TubeTabAndSlotTool.cpp:76-82`. Đồng bộ ghi `addSlotCut` cho cả đường AI (`WorkspaceTubeV2DomainOps.cpp`) và UI (`TubeFabTools.cpp`) để thống nhất replay sau `Edit Tube`. | **Thấp–TB** |

---

### 1.2. Bảng Ngân sách Số dòng Thực tế & Chiến lược Tách Module Chủ động

| File hiện hữu | Thực tế | Trần | Dư | Rủi ro | Chiến lược Ngân sách & Tách file | Sau v2 |
|---|---:|---:|---:|:---:|---|---:|
| `src/app/MainWindow.cpp` | `380` | `380` | `0` | 🔒 KHÓA | **KHÔNG SỬA (0 dòng)** | `380` |
| `src/wasm/TubeCadKernelWasmAbi.cpp` | `544` | `550` | `6` | 🔒 KHÓA | **KHÔNG SỬA** (RPC tự chạy qua `SandboxRpcServer`) | `544` |
| `src/app/TubeFrameController.cpp` | `544` | `550` | `6` | 🔒 KHÓA | **KHÔNG SỬA** | `544` |
| `libs/TubeCAD.TubeCore/src/TubeNotchEngine.cpp` | `543` | `550` | `7` | 🔒 KHÓA | **KHÔNG SỬA** | `543` |
| `libs/TubeCAD.Workspace/src/LocalIpcBridge.cpp` | `546` | `550` | `4` | 🔴 ĐỎ | **TÁCH:** dời `tools/list`, `cad.measure`, `cad.cut_list_bom`, `cad.export_shop_pack`, `lastMeasure` + `try/catch` sang **`LocalIpcCadTools.cpp`** (`<= 220`) | `<= 540` |
| `src/app/WorkspaceStage2BWiring.cpp` | `537` | `550` | `13` | 🔴 ĐỎ | **TÁCH:** bóc `CopilotViewportProbeFilter`, multi-pick, tube raycast, `UniversalMeasure` & `Tune in Card` v2 sang **`SpatialCopilotLiveContextWiring.{h,cpp}`** (`<= 380`) | `<= 420` |
| `libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp` | `526` | `550` | `24` | 🔴 ĐỎ | **TÁCH:** delegate 3 RPC mới sang **`SandboxRpcCadTools.{h,cpp}`** (`<= 380`, WASM-safe) | `<= 535` |
| `libs/TubeCAD.Model/src/Parametric/FeatureDefsModifyAndBody.cpp` | `522` | `550` | `28` | 🔴 ĐỎ | Thêm `axisTopoRef`/`mirrorFaceRef` (`~14` dòng; tách `ImportedBodyFeatureDef` nếu vượt `540`) | `<= 538` |
| `libs/TubeCAD.Workspace/src/VerifierLoop.cpp` | `517` | `550` | `33` | 🔴 ĐỎ | Chỉ móc gọi helper (`<= +5` dòng) sang `VerifierLoopTubeV2Oracles.cpp` | `<= 522` |
| `libs/TubeCAD.Model/src/Parametric/ParamTypes.cpp` | `509` | `550` | `41` | 🟠 CAM | Thêm `ObjectIdList` `stringList` ordered JSON (`~18` dòng) | `<= 528` |
| `libs/TubeCAD.TubeCore/src/TubeDfmClearance.cpp` | `508` | `550` | `42` | 🟠 CAM | Sửa `TigTorchClearanceChecker` sang `boundingRadiusMm`/`directionalHalfExtentMm` (`~15` dòng) | `<= 525` |
| `libs/TubeCAD.Workspace/src/BRepTopologyHandleResolver.cpp` | `489` | `550` | `61` | 🟠 CAM | **TÁCH:** toàn bộ resolver v2 sang **`BRepHandleResolverV2Ops.{h,cpp}`** (`<= 340`) | `<= 515` |
| `src/app/SpatialCopilotController.cpp` | `467` | `550` | `83` | 🟠 CAM | Mở `Tune in Card` + `executedTx`/`createdTubeIds` + `lastMeasure` chip | `<= 520` |
| `libs/TubeCAD.Workspace/src/SandboxRpcWebMethods.cpp` | `466` | `550` | `84` | 🟠 CAM | Dùng chung `wrapTcexFrame` cho `TCEX_ZIP` (`fmt = 3`) | `<= 485` |
| `libs/TubeCAD.Model/src/Transactions/CadTransactionExecutor.cpp` | `464` | `550` | `86` | 🟠 CAM | Ghi `createdTubeMemberIds` & map `symbolicFeatureId` (`~12` dòng) | `<= 480` |
| `libs/TubeCAD.Workspace/src/SandboxRpcSketchAndCatalog.cpp` | `441` | `550` | `109` | 🟡 VÀNG | Delegate phần mở rộng `tools/list` & `domainOpSchemas` sang `SandboxRpcCadTools.cpp` | `<= 475` |
| `libs/TubeCAD.Model/src/Parametric/FeatureDefsEdgeAndHole.cpp` | `442` | `550` | `108` | 🟡 VÀNG | Nới `FilletFeatureDef::validate` cho `FullRound` + `BooleanFeatureDef` `externalToolTubeIds` | `<= 465` |
| `src/app/SpatialCopilotAssistAndSidecar.cpp` | `424` | `550` | `126` | 🟡 VÀNG | Thêm 3 luật `L2 Ghost` v2 + fallback `bootstrap-python` | `<= 495` |
| `libs/TubeCAD.Workspace/src/WorkspaceDomainOps.cpp` | `419` | `550` | `131` | 🟡 VÀNG | **TÁCH:** chuyển `sketch_chain`, `tab_and_slot`, `welding_jig`, `corner_gusset` v2, `end_cap` v2 sang **`WorkspaceTubeV2DomainOps.{h,cpp}`** (`<= 380`) | `<= 420` |
| `libs/TubeCAD.Workspace/src/VerifierLoopDfmOracles.cpp` | `417` | `550` | `133` | 🟡 VÀNG | **TÁCH:** oracle `SHS/RHS` Box-Cope + `EndCap` + `Cut-List` sang **`VerifierLoopTubeV2Oracles.{h,cpp}`** (`<= 320`) | `<= 450` |
| `libs/TubeCAD.Workspace/src/CadContextSnapshot.cpp` | `408` | `550` | `142` | 🟡 VÀNG | Thêm metadata `SHS/RHS`, `notchJoints`, `slotCuts`, `lastMeasureResult` | `<= 475` |
| `tools/tubecad-ai-sidecar/tubecad_sidecar/tubescript_compiler.py` | `1,226` | Modular | — | Tách | Tách **`tubescript_solid_v2.py`** & **`tubescript_tube_v2.py`** (giữ nguyên public API `compile_tubescript`) | Modular |
| `apps/web-lite/src/copilot/TubeScriptWorkspaceDsl.ts` | `350` | `450` | `100` | 🟠 CAM | Tách **`TubeScriptSolidV2Dsl.ts`** (`<= 300`); mở rộng `TubeScriptTubeDsl.ts` (`146 → ~320`) | `<= 390` |

---

## Phần 2 — Kiến trúc 4 Tầng Phi Chu Trình & Đặc tả Kỹ thuật 5 Trụ cột

```mermaid
flowchart TB
    subgraph L4["Layer 4: Desktop Qt6/VTK Live UX (TubeCAD.exe — MainWindow.cpp == 380 LOCKED)"]
        UX["SpatialCopilotLiveContextWiring (Multi-Pick + Tube Raycast + Measure Hook + Tune-in-Card v2)"]
        SC["SpatialCopilotController + SpatialCopilotAssistAndSidecar (L2 Ghost v2 + bootstrap-python)"]
    end

    subgraph SIDE["Dual-Edition Sidecars (1:1 Lockstep Python <-> TypeScript)"]
        PY["Python Sidecar: tubescript_{compiler,solid_v2,tube_v2}.py + prompt_builder + providers(tool_call) + orchestrator(Self-Measure) + sidecar_cli + antigravity_bridge_cli"]
        TS["Web Lite TS: TubeScript{Workspace,SolidV2,Tube}Dsl.ts + PromptConstants + ByokProviders(tool_call) + BrowserCopilotOrchestrator + TCEX_ZIP (3 transports)"]
    end

    subgraph L2["Layer 2: Pure C++17 Headless (0% VTK/QtWidgets/QtGui — MSVC x64 + Emscripten WASM)"]
        WS["TubeCAD.Workspace: WorkspaceTubeV2DomainOps + BRepHandleResolverV2Ops + VerifierLoopTubeV2Oracles + SandboxRpcCadTools + SandboxRpcHostFsGuard + LocalIpcCadTools(Desktop)"]
        TC["TubeCAD.TubeCore: TubeFrameModel(SHS/RHS) + TubeSectionProfileBuilder + TabAndSlotAutoFrame + CornerGusset + EndCap + WeldingJig + AutoNotchSolver + TigTorch + CutList + ShopPackExporter(In-Memory ZIP)"]
        MD["TubeCAD.Model: ParamTypes(ObjectIdList str) + FeatureDefs(17 LOCKED) + CadTransactionExecutor(createdTubeIds) + UniversalMeasureEngine + Step/DxfToBytes"]
    end

    subgraph L1["Layer 1: Pure Math / Scan / Solver (0% VTK/QtWidgets/QtGui)"]
        SCAN["TubeCAD.Geometry + TubeCAD.Scan(ScanBvh, ScanSharedMemory) + TubeCAD.Solver(SolveSpace)"]
    end

    L4 --> SIDE
    L4 --> WS
    SIDE --> WS
    WS --> TC
    WS --> MD
    TC --> MD
    WS --> SCAN
    MD --> SCAN
```

### 2.1. Trụ cột 1 — Mở rộng `WorkspaceDomainOps` & `TubeScript v2` (Phủ trọn Stage B-2/B-3/B-4, 100% Tương thích ngược v1)

**Quy tắc vàng:** Giữ nguyên tên/thứ tự/default tham số v1; **chỉ phát khóa JSON mới vào `params` khi giá trị khác default v1**. Cú pháp topo handle thống nhất dùng dấu chấm `"B1.F3"`, `"B1.E2"`, `"T1"`.

1. **Tube & Weldments (`WorkspaceTubeV2DomainOps.cpp` + `tubescript_tube_v2.py` ↔ `TubeScriptTubeDsl.ts`):**
   - `ws.cut_weld_tube(start, end, od=38.0, wall=2.5, role='CrossBar', name='CutWeldTube', profile='Round', width=0.0, height=0.0, corner_radius=0.0, alignment='Center', rotation_deg=0.0, ref_up=None)` → `tube.cut_weld_member`. Hỗ trợ `Round|RoundChs|SHS|SquareShs|RHS|RectangularRhs`, `Center|TopFlush|BottomFlush|LeftFlush|RightFlush`, tự đồng bộ `spec.outerDiameterMm = std::min(W, H)` cho ống hộp (`E5`).
   - `ws.sketch_chain_tubes(sketch, od=38.0, wall=2.5, role='CrossBar', profile='Round', width=0.0, height=0.0, corner_radius=0.0, alignment='Center', rotation_deg=0.0, joint_mode='Miter', name_prefix='ChainTube')` → `tube.sketch_chain`. Gọi `TubeSectionProfileBuilder::extractSegmentsFromSketch` + `buildStructuralGroup` (`Miter | ButtFirst | ButtSecond`, alias `'Butt'`), thêm từng thanh vào `TubeFrameAssembly` và ghi `NotchJointSpec` cho mọi nút góc trong chuỗi; trả `None`.
   - `ws.tab_and_slot(plate, receiver, tab_count=2, tab_width=18.0, tab_depth=3.0, clearance=0.10, end_inset=8.0, hint_point=None, name='TabAndSlot')` → `tube.tab_and_slot`. Gọi `TabAndSlotAutoFrame::buildAutoTabAndSlots`: tạo `BooleanFeature(Union, externalToolShapes)` trên `plate` (**giữ `FeatureRegistry == 17`**); nếu `receiver` là ống `T*` → cắt khe + gọi `tubes.addSlotCut(TubeSlotCutSpec)`, nếu `receiver` là solid `B*` → tạo `BooleanFeature(Cut, externalToolShapes)`. Trả `ObjectRefHandle("solid", ...)` qua `symbolicFeatureId`.
   - `ws.corner_gusset(tube_a, tube_b, leg=80.0, thickness=4.0, weld_gap=1.0, hole_dia=0.0, flip_a=False, flip_b=False, tab_slot=False, tab_width=20.0, tab_depth=2.5, fit_clearance=0.10, name='CornerGusset', chamfer_nose=0.0, tab_target='TubeA')` → `tube.corner_gusset`. Hỗ trợ `chamfer_nose`, `tab_target` (`TubeA | TubeB | Both`), sửa khoảng đặt về `(ptOnA - pJ).dot(mA) + directionalHalfExtentMm(mA) + weldGap` (`F2`), ghi `TubeSlotCutSpec` trên ống bị cắt; **không gọi `allocSym()`** để không dịch ID âm Eval v1 (`E15`).
   - `ws.welding_jig(tube_a, tube_b, arm_length=40.0, wall_thickness=8.0, clearance=0.30, open_slot_angle=110.0, avoid_adjacent_gussets=True, name='WeldingJig')` → `tube.welding_jig`. Gọi `WeldingJigStlBuilder::buildJunctionJig(tubeA, tubeB, req)` với `req.obstacleShapes` gom từ `PartDocument::bodyRegistry().activeBodies()` khi `avoidAdjacentSolids == true`; tạo `ImportedBodyFeature` trả `ObjectRefHandle("solid", ...)`.
   - `ws.end_cap(tube, at_end='FinishEnd', direction='Outward', thickness=3.0, setback=1.5, name='TubeEndCap', inset=None)` → `tube.end_cap`. Bổ sung `at_end='Auto'` gọi `TubeEndCapBuilder::detectBestOpenEnd` và nắp hộp `SHS/RHS`; giữ default `FinishEnd` để 0 đổi Eval v1 `L4_06`/`L4_09` (`D3`).

2. **Solid 3D (`BRepHandleResolverV2Ops.cpp` + `tubescript_solid_v2.py` ↔ `TubeScriptSolidV2Dsl.ts` — 100% ánh xạ vào 17 `FeatureRegistry`):**
   - `ws.combine(base, tools, operation='Union', keep_tools=False, name='Combine')` → `solid.boolean` (`firstShapeId`, `secondShapeId`, `extraToolFeatureIds`, `keepToolBodies`, `booleanType` chuẩn hóa `'Intersect'|'Common' → "Intersection"`). Nếu `tools` chứa handle ống `T*` (cắt ngàm pát ôm ống theo Stage B-3!), `BRepHandleResolverV2Ops` trích `tm->activeShape()` vào `externalToolBrepsZ` + `externalTubeMemberIds` + `hasExternalTools=true` của `BooleanFeature`!
   - `ws.mirror_3d(target_body='B1', plane='YZ', merge=False, scope='Bodies', features=None, name='Mirror3D')` → `solid.pattern_3d` (`mode='Mirror'`, hỗ trợ `'XY'|'XZ'|'YZ'`, dict plane, `DatumPlane_*`, hoặc planar face `'B1.F*'` qua `mirrorFaceRef`; `fuseWithParent=merge`).
   - `ws.pattern_3d(target_body='B1', mode='Linear', direction=(1,0,0), spacing=25.0, count=2, mirror_plane='YZ', fuse=True, name='Pattern3D', axis_origin=None, axis_dir=None, axis_ref=None, total_angle=360.0, equal_spacing=True, dir2_enabled=False, dir2_direction=None, dir2_spacing=25.0, dir2_count=1, skip_indices=None, scope='Bodies', features=None)` → `solid.pattern_3d`.
   - `ws.chamfer(edges=None, distance=2.0, distance2=None, base_body=None, all_edges=False, flip=False, name='Chamfer', angle_deg=None, mode=None)` → `solid.chamfer` (khi truyền `angle_deg` hoặc `mode in ('DistanceAngle','DistAngle')` phát `chamferMode="DistanceAngle"`, `angleDeg`).
   - `ws.fillet(edges=None, radius=2.0, base_body=None, all_edges=False, tangent_propagation=True, name='Fillet', mode='ConstantRadius', full_round_faces=None, face_loops=None)` → `solid.fillet` (`filletMode="FullRound"` + `fullRoundFaceRefs`, hoặc `faceLoopRefs` mở rộng thành `edgeRefs` đã khử trùng lặp & cạnh suy biến).
   - `ws.offset_face(face, offset, target_body=None, name='OffsetFace', extra_faces=None)` → `solid.offset_face` (`face` nhận cả `str` lẫn `list[str]` → `faceRef` + `extraFaceRefs`, tự hỗ trợ offset hướng tâm mặt trụ).
   - `ws.move_copy(target_body='B1', translate=(0,0,0), rotate=(0,0,0), pivot=None, copy=False, copy_count=1, from_point=None, to_point=None, from_face=None, to_face=None, align_flip=False, name='MoveCopy')` → `solid.transform_body` (`fromFaceRef`/`toFaceRef` kiểm `GeomAbs_Plane` và giải mã sang `fromPlane`/`toPlane`).
   - `ws.sweep(profile_sketch=None, path_sketch=None, name='Sweep', circular_diameter=None, thin_wall=0.0)` → `solid.sweep` (`profileMode='CircularProfile'`).
   - `ws.loft(sketches, ruled=False, name='Loft', guides=None, start_constraint='None', end_constraint='None', merge=False, merge_target=None)` → `solid.loft` (`sectionSketchIds` 3+, `guideSketchIds`, `startConstraint`/`endConstraint`, `mergeResult`, `mergeTargetFeatureId`).
   - `ws.extrude(..., target_body=None)`: với `mode='UpToBody'`, hỗ trợ `upToBodyHandle` (`'B2'` hoặc `'T1'`, kể cả ống vừa tạo ở bước trước trong cùng transaction) trích hình vào `upToBodyBrepZ`.

### 2.2. Trụ cột 2 — Lịch sử Tham số & Nâng cấp `VerifierLoop` (`SHS/RHS` + `EndCap` + `Cut-List`)

1. **Parametric Replay (`WorkspaceDomainOps.cpp` + `AutoNotchSolver.cpp`):**
   - `tube.notch` gọi `tubes.addOrUpdateNotchJoint(NotchJointSpec{...})` cho nhánh (và cả cặp khi `Miter`) để `recomputeNotchJoints()` tự cắt lại khi người dùng sửa ống và bật ngay Huy hiệu 3D `[⇄ | ID-Cope | Gap | ✕]`.
   - `AutoNotchSolver.cpp` đổi broadphase sang `boundingRadiusMm()`, ưu tiên OD hộp theo `std::max(W, H)`, và replay `assembly.slotCuts()` sau khi hoàn tất vòng notch (`E6`).
2. **DFM Oracles v2 (`VerifierLoopTubeV2Oracles.cpp` + `TubeDfmClearance.cpp`):**
   - Sửa `TigTorchClearanceChecker::checkJunction` (`TubeDfmClearance.cpp:352,378,450-456`) dùng `boundingRadiusMm()` và `directionalHalfExtentMm(rHat)` cho ống hộp `SHS/RHS`.
   - Khi cặp ống có `isBoxSection()` / `requiresBoxOdFallback`: tìm giao điểm bằng `boundingRadiusMm()`, kiểm va chạm dư chưa notch bằng `BRepAlgoAPI_Common` thực trên `activeShape()` (`vol > 1.0 mm³`), bỏ qua kiểm trụ tròn `DFM_LASER_INNER_WALL_PENETRATION` (tránh false positive trên `Box OD Cope`).
   - Oracle `EndCap` (không phạt ống hở đầu khi không có nắp để bảo toàn 100% Eval v1 `rewardTotal == 10.0`, chỉ kiểm tính phẳng DXF 1:1 & cự ly bám đầu ống `<= 5 mm` cho mọi nắp đang tồn tại) và Oracle `Cut-List` (`CutListGenerator::generate`, báo `DFM_CUTLIST_ZERO_LENGTH` hoặc rò `DEC-SC-004`).
   - `TubeCenterlineGraphExporter.cpp` & `CadContextSnapshot.cpp` xuất thêm thông tin `SHS/RHS`, `notchJoints`, `slotCuts`, và `lastMeasureResult`.

### 2.3. Trụ cột 3 — 3 MCP/RPC Tools Mới + Host-FS Guard + Self-Measure Loop

1. **3 RPC dùng chung 100% Desktop + Web (`SandboxRpcCadTools.cpp` + `LocalIpcCadTools.cpp`, đăng ký vào `tools/list`):**
   - **`cad.measure`**: Nhận `entityA` (+ tùy chọn `entityB`, `distanceMode = MinClearance | CenterToCenter | MaxExtent`) với handle `"B1"`, `"B1.F3"`, `"B1.E2"`, `"T1"`, `"T1.F1"`, `"STL"`, `DatumPlane_*`, hoặc điểm `[x,y,z]`. Dùng `UniversalMeasureEngine::measureSingle`/`measurePair` cho B-Rep/Tube và `ScanBvh::closestPoint` (áp `transform` + `cropBox` + `hiddenTriangleFlags`) cho `↔ STL`.
   - **`cad.cut_list_bom`**: Gọi `CutListGenerator::generate(&doc, &tubes, densityGCm3)` → trả `tubeRows`, `plateRows`, `nonFlatRows`, `grandTotalMassKg` + tùy chọn `includeCsv: true` (`cutListCsv`, `ybcCsv`).
   - **`cad.export_shop_pack`**:
     - *In-Memory (`inMemoryZip=true`, mặc định trên Web/WASM và khi không truyền `outputDir`):* Thêm **`ShopPackExporter::exportFabricationPackToBytes(...)`** dùng `StepPartExporter::exportShapesToBytes`, `FlatPlateDxfExporter::exportShapeToDxfBytes`, `CutListGenerator`, `ShopPackZipWriter::buildZipBytes()` → trả manifest + `zipBase64` hoặc khung nhị phân **`TCEX_ZIP` (`formatEnum = 3`)** (**0% chạm đĩa!**).
     - *Disk (`outputDir` / `zipOutputPath`):* kiểm qua `SandboxRpcHostFsGuard` (chặn tuyệt đối trên `--mode=web-ws` không có `--workspace-root` và WASM bằng JSON-RPC **`-32000`** / **`ERR_WS_HOST_FS_DISABLED`**).
2. **Self-Measure Loop (`orchestrator.py` + `providers.py` ↔ `BrowserCopilotOrchestrator.ts` + `ByokProviders.ts`):**
   - Thêm `CandidateProposal(kind="tool_call", ...)` phát hiện fence ` ```json {"tool_calls": [...]} ``` ` trước `_extract_code_block`.
   - Cho phép tối đa **`2` vòng read-only** với whitelist cứng chỉ 3 method đọc (`cad.measure`, `cad.cut_list_bom`, `scan.query_analytic`), bơm kết quả vào `snapshot.measureObservations` rồi chuyển sang vòng tổng hợp `TubeScript` → `VerifierLoop` (`0 ms` overhead cho 40 bài Eval v1!).

### 2.4. Trụ cột 4 — Đồng bộ 1:1 `TubeScript v2` Python ↔ TypeScript & Rebuild WASM

- Khóa đồng bộ từng hàm & codec JSON giữa `tubescript_{compiler,solid_v2,tube_v2}.py` ↔ `TubeScript{Workspace,SolidV2,Tube}Dsl.ts` + `TubeScriptCodecs.ts`, và `prompt_builder.py` ↔ `PromptConstants.ts` / `PromptBuilder.ts`.
- Nâng cấp `TCEX_ZIP` (`fmt = 3`) ở đủ 3 transport Web: `IKernelTransport.ts`, `WasmKernelWorker.ts`, `LocalWorkerWsTransport.ts`.
- Mở rộng `W3T1_TubeScriptParityAndSecurity.test.ts` (+20 kịch bản parity v2 song song 40 bài v1) và thêm `W3T4_CopilotV2MeasureAndShopPack.test.ts` test trực tiếp trên `tubecad_kernel.wasm` mới rebuild (theo `D1`). Tách đồng bộ giao diện Three.js sang đợt `Web-P4` riêng.

### 2.5. Trụ cột 5 — Live UX `TubeCAD.exe` & Kịch bản Test Sống (`Antigravity` + `Gemini API`)

- **`SpatialCopilotLiveContextWiring.{h,cpp}` (tách khỏi `WorkspaceStage2BWiring.cpp`):**
  - Sửa bug `lastFeatureId` & chọn mặt gần camera nhất (`min W > 0`), bổ sung `Ctrl+Click` đa chọn (`<= 8` handles), tích hợp `raycastTubeAssemblyMember` gắn nhãn `SHS/RHS` (vd `T4 [RHS 60×40×3]`).
  - Nối `UniversalMeasureController::measurementUpdated(MeasureResult)` → `SpatialCopilotController` → chip ngữ cảnh trong `Ctrl+K` → `LocalIpcBridge` → `CadContextSnapshot` → `sidecar_cli.py` → `orchestrator.py`!
- **`✎ Tune in Card` v2:** Đọc `executedTransaction()` & `createdTubeMemberIds()` từ `CadTransactionUndoCommand`: mở `openEditTubeMemberCard` cho `BentTube`/`CutWeld (SHS/RHS)`, `openEditFeatureCard` cho `Combine` (`solid.boolean`) & Solid 3D, và `prefillForTune` (theo `D4`) cho `CornerGusset` / `Tab & Slot`.
- **`L2 Ghost` ngữ cảnh v2:** Thêm 3 luật không xâm lấn: (3) góc giao ≥ 2 ống đã notch chưa có ke → gợi ý `CornerGusset`; (4) ống hở đầu chưa bịt → gợi ý `EndCap (Auto)`; (5) có Scan + `DatumPlane`/`LiveSection` chưa có boss → gợi ý `Extrude UpToStl`.
- **Test sống 2 đường:**
  - *Đường 1 (0-Key):* `Antigravity Live Bridge` (`antigravity_bridge_cli.py` thêm `measure`, `cut-list`, `shop-pack`) chạy sống trực tiếp trên `TubeCAD.exe`.
  - *Đường 2 (`GeminiProvider`):* Loopback HTTP mock test (Python + TS) xác minh `systemInstruction`, multi-turn `cad.measure → TubeScript`, redaction `x-goog-api-key`, retry `429/503` + lệnh smoke test live sẵn sàng khi đặt `$env:GEMINI_API_KEY`.

---

## Phần 3 — Ma trận Edge-Cases (`E1..E15`)

| ID | Edge-Case / Bẫy kỹ thuật | Hậu quả nếu bỏ sót | Cơ chế phòng thủ & Kiểm thử |
|---|---|---|---|
| **`E1`** | `ObjectIdList` trộn ID âm symbolic (`-101`) và handle chuỗi (`"B2"`) | Crash ở `pv_obj_list`/`pvObjList`/`ParamTypes.cpp:388`, hoặc đảo thứ tự tiết diện `Loft` | Lưu danh sách giữ đúng thứ tự chỉ số; resolve chuỗi in-place trước `remapBagSymbolicIds`. |
| **`E2`** | `WorkspaceDomainOp` chứa lẫn `"B1"` và `"T1"` (vd `tab_and_slot("B1", "T1")`) | Gọi `resolveBodyHandleToFeatureId` lên `"T1"` gây lỗi `ERR_UNKNOWN_TOPO_HANDLE` | `BRepHandleResolverV2Ops` tách theo tiền tố: `B*` → solid `ownerFeatureId`, `S*` → `sketchId`, `T*` → `memberId`. |
| **`E3`** | `Extrude(mode='UpToBody', target_body='T1')` hoặc `Combine(base='B1', tools=['T1'], 'Cut')` | `PartDocument` không có `T1` → fail recompute | `BRepHandleResolverV2Ops` nhận `T*` (kể cả ống vừa tạo trong prefix-fork) trích `tm->activeShape()` sang `upToBodyBrepZ` / `externalToolBrepsZ`. |
| **`E4`** | `SHS/RHS` `Box OD Cope` bị báo giả ở `VerifierLoop` & `TigTorchClearanceChecker` | AI kẹt vòng repair vô hạn trên khung thép hộp | Kiểm `isBoxSection()`/`requiresBoxOdFallback` trước; dùng `boundingRadiusMm()` + `directionalHalfExtentMm()` + `BRepAlgoAPI_Common` thực trên `activeShape()`. |
| **`E5`** | `cut_weld_tube` hộp giữ `outerDiameterMm = 38.0` hoặc `CornerGusset` trên hộp xoay `rotation_deg != 0` | Hở ke > 5 mm hoặc hiểu nhầm đường kính hộp | Đồng bộ `outerDiameterMm = std::min(W, H)`; đặt ke bằng `(ptOnA-pJ).dot(mA) + directionalHalfExtentMm(mA) + weldGap`. |
| **`E6`** | Chạy `auto_notch_all` sau `tab_and_slot` / `corner_gusset(tab_slot=True)` | `AutoNotchSolver` bắt đầu từ `rawShape` làm mất khe `TubeSlotCutSpec` | `AutoNotchSolver::solve` replay lại `assembly.slotCuts()` sau vòng notch. |
| **`E7`** | Truyền alias `"Intersect"` (`Boolean`) hoặc `"DistAngle"` (`Chamfer`) | Rơi âm thầm về `Union` / `Symmetric` không báo lỗi | Compiler Python & TS chuẩn hóa sang `"Intersection"` / `"DistanceAngle"` + unit test đo thể tích/góc thực. |
| **`E8`** | `Fillet(mode='FullRound', full_round_faces=[...])` hoặc `face_loops=[...]` không truyền `base_body` / `radius` | Lỗi `ERR_INVALID_RADIUS` hoặc `ERR_MISSING_BASE_BODY`; cạnh trùng gây fail OCCT | Suy `baseFeatureId` từ mặt đầu; nới `validate()` cho `FullRound`; lọc degenerated & dedupe `IsSame` cho `face_loops`. |
| **`E9`** | `MoveCopy` Face Mate (`from_face`/`to_face`) gặp mặt trụ/nón không phẳng | Crash `surf.Plane()` | Kiểm `GeomAbs_Plane`, trả lỗi chuẩn `ERR_FACE_MATE_REQUIRES_PLANAR_FACE`. |
| **`E10`** | `cad.export_shop_pack` nhận đường dẫn traversal (`../`, `C:\...`, `zipOutputPath`) qua Web/WASM | Rò/ghi đè ổ đĩa host | Chặn tại `SandboxRpcHostFsGuard` (`-32000` / `ERR_WS_HOST_FS_DISABLED`), 6 negative vectors; mặc định `inMemoryZip=true` trên Web/WASM. |
| **`E11`** | `cad.measure` với `'STL'` khi chưa nạp scan hoặc ngoài `cropBox` | Null deref `ws.scanBvh()` | Guard `rawScanMesh && scanBvh && !empty()`, áp `QueryFilter`, trả `ERR_NO_STL_SCAN` / `ERR_NO_STL_IN_CROP`. |
| **`E12`** | LLM lặp vô hạn gọi `cad.measure` hoặc gọi tool mutate trong pha đo | Treo `Ctrl+K` / đốt token | Khóa cứng `MAX_MEASURE_ROUNDS = 2`, whitelist 3 method read-only, sau vòng 2 ép xuất `TubeScript`. |
| **`E13`** | Oracle `EndCap` / `Cut-List` làm giảm điểm `rewardTotal < 10.0` ở 40 bài Eval v1 | Gãy `Stage4SidecarAndEvalTest` & `W3T1` | `EndCap` chỉ chấm trên nắp thực tồn tại; `Cut-List` chỉ phạt lỗi bất biến (`length <= 0`, rò `DEC-SC-004`). |
| **`E14`** | `✎ Tune in Card` mất ID ống / `CopilotViewportProbeFilter` pick mặt sau | Mở sai/rỗng card hoặc pick sai mặt đối diện | Lấy `executedTx` + `createdTubeMemberIds` từ `CadTransactionUndoCommand`; dùng `lastFeatureId` + `min W > 0`. |
| **`E15`** | Đổi default `end_cap` hoặc gọi `allocSym()` ở `corner_gusset`/`end_cap` | Dịch ID âm `-101..` làm gãy parity `W3T1` & golden hash Eval v1 | Giữ default `at_end='FinishEnd'`, giữ `corner_gusset`/`end_cap` trả `None`, chỉ cấp `symbolicFeatureId` cho op v2 mới (`tab_and_slot`, `welding_jig`). |

---

## Phần 4 — Lộ trình 7 Lát cắt Dọc TDD (`C2-S1 .. C2-S7`) & Cổng Nghiệm thu Sống `G-C2`

Mỗi lát tuân thủ nghiêm **RED → GREEN → REFACTOR** và chạy `check_guardrails.ps1` (`0` vi phạm) trước khi chuyển lát tiếp theo.

| Lát cắt | Phạm vi triển khai | Kiểm thử bắt buộc (CTest / Vitest / Live) |
|---|---|---|
| **`C2-S1`** | **Layer 2 Solid 3D v2 + Tube DomainOps v2 + Parametric Notch/Slot Replay:** `ParamTypes.cpp`, `FeatureDefs*` (`Loft`, `Pattern3D`, `Fillet`, `Boolean`), `CadTransactionExecutor`, `BRepHandleResolverV2Ops.{h,cpp}`, `WorkspaceDomainOps.cpp`, `WorkspaceTubeV2DomainOps.{h,cpp}`, `AutoNotchSolver.cpp`. | CTest mới **`CopilotV2DomainAndResolverTest`** (đủ 16 op Solid+Tube, `Combine` với ống `T*`, `Extrude UpToBody` tới ống `T*`, replay `NotchJointSpec` & `TubeSlotCutSpec` sau `updateCutWeldMember`, `FeatureRegistry == 17`) + `115/115` CTest cũ PASS. |
| **`C2-S2`** | **Layer 2 `VerifierLoop` SHS/RHS + `TigTorch` SHS/RHS + `EndCap`/`CutList` + Snapshot:** `VerifierLoopTubeV2Oracles.{h,cpp}`, `VerifierLoopDfmOracles.cpp`, `TubeDfmClearance.cpp`, `TubeCenterlineGraphExporter.cpp`, `CadContextSnapshot.cpp`. | CTest mới **`CopilotV2VerifierShsAndSnapshotTest`** (khung `RHS 60×40` `Box OD Cope` đạt `rewardTotal == 10.0`, 0 false-positive Laser/TIG, kiểm `EndCap`/`CutList` âm+dương) + `Stage4SidecarAndEvalTest` 40/40 PASS. |
| **`C2-S3`** | **Layer 2 MCP/RPC Tools (`cad.measure`, `cad.cut_list_bom`, `cad.export_shop_pack`) + Host-FS Guard + In-Memory ZIP:** `ShopPackExporter::exportFabricationPackToBytes`, `SandboxRpcCadTools.{h,cpp}`, `SandboxRpcEngine.cpp`, `SandboxRpcWebMethods.cpp`, `SandboxRpcSketchAndCatalog.cpp`, `SandboxRpcHostFsGuard.cpp`, `LocalIpcBridge.cpp`, `LocalIpcCadTools.cpp`. | CTest mới **`CopilotV2RpcToolsAndSecurityTest`** (`cad.measure` B-Rep↔Tube↔STL `<= 0.01 mm`, `cad.cut_list_bom` khóa `DEC-SC-004`, `cad.export_shop_pack` in-memory ZIP CRC-32 + `TCEX_ZIP` `fmt=3` + disk Desktop + 6 negative Host-FS vectors trả `-32000` / `ERR_WS_HOST_FS_DISABLED`). |
| **`C2-S4`** | **Dual-Edition `TubeScript v2` Lockstep (Python ↔ TypeScript) + Self-Measure Loop + `TCEX_ZIP` + Rebuild WASM:** Python (`tubescript_{compiler,solid_v2,tube_v2}.py`, `prompt_builder.py`, `providers.py`, `orchestrator.py`, `sidecar_cli.py`, `antigravity_bridge_cli.py`); TS (`TubeScript{Workspace,SolidV2,Tube}Dsl.ts`, `TubeScriptCodecs.ts`, `PromptConstants.ts`, `PromptBuilder.ts`, `CopilotTypes.ts`, `ByokProviders.ts`, `BrowserCopilotOrchestrator.ts`, 3 transport `TCEX_ZIP`); rebuild `tubecad_kernel.{mjs,wasm}` (theo `D1`). | Vitest **`npm run typecheck`** + **`W3T1_TubeScriptParityAndSecurity.test.ts`** (40/40 v1 + 20/20 v2 byte-exact Python↔TS parity, 0 leak) + **`W3T4_CopilotV2MeasureAndShopPack.test.ts`** (chạy thật trên `tubecad_kernel.wasm` mới). |
| **`C2-S5`** | **Desktop Live UX (`TubeCAD.exe` — `MainWindow.cpp == 380` LOCKED):** `SpatialCopilotLiveContextWiring.{h,cpp}` (multi-pick `<= 8`, sửa `lastFeatureId` & `min W > 0`, `raycastTubeAssemblyMember`, hook `UniversalMeasureController::measurementUpdated`), `SpatialCopilotController.{h,cpp}` (`✎ Tune in Card` v2 dùng `executedTx`/`createdTubeIds`), `SpatialCopilotAssistAndSidecar.cpp` (3 luật `L2 Ghost` v2 + fallback `bootstrap-python`), `CadTransactionUndoCommand.{h,cpp}`, (`TubeFabTools`/`TubeTabAndSlotTool` prefill theo `D4`). | CTest mới **`CopilotV2LiveUxWiringTest`** (multi-pick không trúng mặt sau, raycast `SHS/RHS`, measure→snapshot→chip `Ctrl+K`, `Tune in Card` cho 5 loại op, 3 luật `L2 Ghost` mới, `MainWindow.cpp == 380`). |
| **`C2-S6`** | **`Eval Suite v2` (20 bài Stage B-2/B-3/B-4) & Kiểm định `GeminiProvider`:** `tools/ai-eval/tasks_v2_stage_b.py` + `run_benchmark_v2.py` + `golden_references_v2.json` (tách riêng giữ nguyên `40` bài Eval v1); loopback HTTP test cho `GeminiProvider` (Python) & `GeminiBrowserProvider` (TS). | CTest mới **`CopilotV2EvalAndGeminiTest`**: `20/20` Eval v2 (`Pass@1 = 100%` MockDeterministic + `Track B1` replay hash 20/20), giữ nguyên `40/40` Eval v1, Gemini loopback HTTP PASS (`systemInstruction`, multi-turn `cad.measure`, redaction key, retry `429/503`). |
| **`C2-S7`** | **Cổng Nghiệm thu Sống Cuối cùng `G-C2` (`TubeCAD.exe`, `1366×768`, `Photo Booth` & `Dark Sky`):** Full Release CTest (`120+/120+` PASS), Full Web Lite Vitest PASS, `check_guardrails.ps1` `0` vi phạm (`MainWindow.cpp == 380`, `32` ratchets, `FeatureRegistry == 17`). Chạy sống qua **`Antigravity Live Bridge`** (0-key) 4 kịch bản end-to-end (`G-C2-01..08.png`): (1) `sketch_chain_tubes` `RHS 60×40` + `cad.measure` + `notch` hiện Huy hiệu 3D `[⇄ \| Box OD \| Gap \| ✕]` + sửa tay ống tự replay; (2) `corner_gusset (Both A&B)` + `tab_and_slot` + `welding_jig` + `end_cap(Auto)` + `✎ Tune in Card`; (3) `UniversalMeasure` → `Ctrl+K` chip + `Combine`/`Fillet FullRound`/`MoveCopy FaceMate`; (4) `cad.cut_list_bom` + `cad.export_shop_pack` xuất `.zip` thật kiểm CRC-32; trả `L0 Off` sạch (`0` pipe/worker) + đóng sạch & `ControlStatus(release=true)`. Chạy thêm 1 lượt live `Gemini (env)` nếu user đặt `GEMINI_API_KEY`. | Lưu trọn ảnh & log tại `debug_output/copilot-v2/g-c2-live/`, cập nhật `UPGRADE_STATUS.md` & `WORK_LOG.md`. |

---

## Phần 5 — 5 Quyết định Thiết kế Cần Chốt Trước Khi Code (`D1–D5`)

| ID | Vấn đề thiết kế | Khuyến nghị (`Recommended`) | Phương án thay thế |
|---|---|---|---|
| **`D1`** | **Rebuild `tubecad_kernel.wasm` ngay trong gói `AI Co-Pilot v2`** | **Rebuild ngay `out/wasm-sdk/dist/tubecad_kernel.{mjs,wasm}` & copy sang `apps/web-lite/dist/wasm/` ở `C2-S4`** bằng Emscripten SDK có sẵn trong repo → test chạy thật 100% op v2 + `cad.measure`/`cut_list_bom`/`export_shop_pack` trực tiếp trên WASM. | Chỉ đồng bộ TS compiler + giữ `tubecad_kernel.wasm` cũ đến đợt `Web-P4` (chưa verify chạy thật op v2 trên WASM trong đợt này). |
| **`D2`** | **Giao thức Self-Measure (`cad.measure` / `cad.cut_list_bom`) cho đa Provider** | **Dùng fenced JSON read-only nhẹ** (` ```json {"tool_calls": [...]} ``` `) tối đa `2` vòng trước khi sinh `TubeScript` → chạy đồng nhất 100% trên Gemini, OpenAI, Ollama, Antigravity Bridge, Browser BYOK và MockDeterministic (`0` tăng độ trễ cho 40 bài Eval v1). | Dùng native Function Calling riêng cho từng hãng API (gấp 3× mã duy trì ở cả Python & TS). |
| **`D3`** | **Default `at_end` của `ws.end_cap`** | **Giữ default `at_end="FinishEnd"`** trong compiler (0% thay đổi JSON/hash Eval v1 `L4_06`/`L4_09`), hỗ trợ đầy đủ `at_end="Auto"` (`detectBestOpenEnd`) và hướng dẫn trong Prompt Pack ưu tiên dùng `at_end="Auto"` khi người dùng không chỉ định đầu cụ thể. | Đổi default sang `at_end="Auto"` (rủi ro thay đổi hình học trên bài Eval v1 cũ). |
| **`D4`** | **Cơ chế `✎ Tune in Card` cho `CornerGusset` & `Tab & Slot`** | **Thêm `prefillForTune(...)` nhẹ trên `CornerGussetTool` & `TubeTabAndSlotTool`**: khi bấm `✎ Tune in Card`, tự `undo` transaction AI vừa commit và mở card đã điền sẵn tham số để kỹ sư chỉnh tay & nhấn `OK` ghi đè 1 lệnh sạch trong `QUndoStack` (không nhân đôi tấm/khe!). | Chỉ bật `Tune in Card` cho `BentTube` / `CutWeld` / `Combine`, bỏ qua `CornerGusset` & `Tab & Slot`. |
| **`D5`** | **Nghiệm thu `GeminiProvider` khi máy chưa đặt `GEMINI_API_KEY`** | **Bắt buộc PASS kiểm thử loopback HTTP mock** (Python `GeminiProvider` + TS `GeminiBrowserProvider`) + **nghiệm thu sống trên `TubeCAD.exe` bằng `Antigravity Live Bridge`** (0-key); để sẵn lệnh smoke test live Gemini chạy ngay nếu bạn cung cấp `GEMINI_API_KEY`. | Chặn đóng Gate `G-C2` cho tới khi cấu hình sẵn `GEMINI_API_KEY` thật. |

---

## Phần 6 — Kết quả Nghiệm thu Đóng Gói (`CLOSED & VERIFIED`, `2026-12-04`)

- **Quyết định `D1–D5`:** Đã chốt & thực thi trọn vẹn cả 5 phương án khuyến nghị (`D1` rebuild `tubecad_kernel.{mjs,wasm,wasm.br}` `29.301 MiB / 6.084 MiB` đồng bộ vào `apps/web-lite/dist/wasm/`; `D2` Self-Measure read-only fenced JSON tối đa `2` vòng ở cả Python & TS; `D3` giữ default `at_end="FinishEnd"` bảo toàn `40/40` Eval v1 + hỗ trợ `at_end="Auto"`; `D4` `prefillForTune` sạch trên `CornerGussetTool` & `TubeTabAndSlotTool` không nhân đôi tấm/khe; `D5` PASS loopback HTTP mock cho cả Python `GeminiProvider` & TS `GeminiBrowserProvider` + nghiệm thu sống `TubeCAD.exe` qua `Antigravity Live Bridge`).
- **Bất biến cứng (`100%` nguyên vẹn):** `MainWindow.cpp == 380/380` (`0` dòng đổi), `guardrails_baseline.json == 32` ratchets (`0` legacy `src/core` VTK allowlist), `FeatureRegistry == 17`, `Eval v1 == 40/40`, `FORBIDDEN_LEAK_KEYS == 9`, `DEC-SC-004` (`0` dòng `CutWeld` trong `YBC_Tables.csv`), `868` file C++ first-party **`0` guardrail violations** (`debug_output/copilot-v2/guardrails_summary.txt`).
- **Tự động hóa Desktop & Web Lite (Fresh Post-Edit PASS):**
  - **Release CTest:** **`120/120` PASS** (`debug_output/copilot-v2/verification_summary.txt` + `debug_output/copilot-v2/post_polish_ctest_summary.txt`, gồm 5 CTest mới `#115 CopilotV2DomainAndResolverTest`, `#116 CopilotV2VerifierShsAndSnapshotTest`, `#117 CopilotV2RpcToolsAndSecurityTest`, `#118 CopilotV2LiveUxWiringTest`, `#119 CopilotV2EvalAndGeminiTest` (`20/20` Eval v2 `Pass@1=100%`, `Replay=20/20`, `MCP=True`) + `#120 ArchitectureGuardrailsTest`).
  - **Web Lite TypeScript + Vitest (trên `tubecad_kernel.wasm` mới rebuild):** `npm run typecheck` (`tsc --noEmit`) EXIT 0 + **`10/10` test files, `36/36` tests PASS** (`debug_output/copilot-v2/vitest_summary.txt`, gồm `W3T1` `40/40` v1 + `20/20` v2 byte-exact Python↔TS parity & `W3T4` live WASM RHS Box-Cope, Combine-by-Tube, `cad.measure`, `cad.cut_list_bom`, `TCEX_ZIP` `fmt=3`, Host-FS Guard, Self-Measure & Gemini Browser loopback).
- **Cổng nghiệm thu sống `G-C2` trên `TubeCAD.exe` (`1366×768`, `Photo Booth` & `Dark Sky`):**
  - Đủ **`8/8` ảnh (`debug_output/copilot-v2/g-c2-live/G-C2-01..08.png`)** đã kiểm trực quan: RHS `60×40×3` `TopFlush` + `SHS 40×40×3` 45° + Dual Box OD Cope (`R=10.0`), `CornerGusset (Both A&B, Chamfer 12mm)` + `AutoEndCapRhs`, Multi-Domain `Combine Cut` (`SaddleClamp \ T1`) + bấm **`✎ Tune in Card`** mở card sống **`Edit RhsSaddleCombine`**, `UniversalMeasure 3D` (`Dist: 185.69 mm`) đổ thẳng vào chip ngữ cảnh **`Ctrl+K`** (`1 Selected · 📏 Dist: 185.69 mm...`) cùng Huy hiệu 3D **`[⇄ | OD-Cope (1/2) | Gap 1.0 | ✕]`**, đối chiếu tương phản **`Dark Sky`**, và xuất gói xưởng thật **`shop_pack_out.zip`** (`167,664` bytes, CRC-32 `ea67bf35`, `9` file thật, `zipfile.testzip() == OK`).
  - Trả về **`L0 Off`** xác nhận `antigravity_bridge_cli.py discover` -> `found: false` (`0` pipe/worker), đóng sạch `TubeCAD.exe` (`0` process) và giải phóng `ControlStatus(release=true)`.
