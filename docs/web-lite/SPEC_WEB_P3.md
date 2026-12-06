# Đặc Tả Kỹ Thuật Đóng Băng: Chặng `Web-P3` (`BYOK AI Co-Pilot Ctrl+K` — Tự Sửa Lỗi Đóng Kín Trên `tubecad_kernel.wasm`, Trình Biên Dịch `TubeScript` TypeScript & 3D Ghost Preview)

- **Mã đặc tả:** `SPEC-WEB-P3-v1.0`
- **Ngày lập:** `2026-12-02`
- **Trạng thái:** **`APPROVED & COMPLETED — W3-T0..W3-T6 100% PASS (2026-12-02)`**
- **Tài liệu cha:** [MASTER_ROADMAP_WEB_LITE.md](./MASTER_ROADMAP_WEB_LITE.md)
- **Tiền đề đã hoàn tất & nghiệm thu `100%`:**
  - [SPEC_WEB_P0.md](./SPEC_WEB_P0.md) (`TCMS v1`, `StlStreamIngestor`, `tubecad_worker --mode=web-ws`, `89/89` `CTest` Release PASS)
  - [SPEC_WEB_P1.md](./SPEC_WEB_P1.md) (`out/wasm-sdk/dist/tubecad_kernel.{mjs,wasm,wasm.br,d.ts}`, `W1-T1..W1-T6` đối xứng `Wasm <-> x64` `100%` PASS)
  - [SPEC_WEB_P2.md](./SPEC_WEB_P2.md) (`apps/web-lite/` 5-Zone UI `42` file `.ts <= 445` dòng, `90/90` `CTest` Release PASS, `18/18` Vitest PASS, `6/6` Playwright E2E trên `Chrome 158` + D3D11 PASS, gzip JS+CSS+SW `201.29 kB <= 380 KB`, `check_guardrails.ps1` `Exit 0`)
- **Mã nguồn & tài liệu tham chiếu chuẩn đối chiếu trực tiếp:**
  - Sidecar Python & Eval chuẩn: [tubescript_compiler.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/tubescript_compiler.py) · [prompt_builder.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/prompt_builder.py) · [orchestrator.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/orchestrator.py) · [providers.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/providers.py) · [tasks_l1_l2.py](../../tools/ai-eval/tasks_l1_l2.py) · [tasks_l3_l4.py](../../tools/ai-eval/tasks_l3_l4.py)
  - Hạt nhân C++ Layer 2: [CadContextSnapshot.h](../../libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CadContextSnapshot.h) · [VerifierLoop.h](../../libs/TubeCAD.Workspace/include/TubeCAD/Workspace/VerifierLoop.h) · [CpuOrthoIdShader.h](../../libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CpuOrthoIdShader.h) · [HlrSvgExporter.h](../../libs/TubeCAD.Workspace/include/TubeCAD/Workspace/HlrSvgExporter.h) · [SandboxRpcEngine.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp) · [SandboxRpcHostFsGuard.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcHostFsGuard.cpp)
  - UX Desktop Pro đối chứng: [SpatialCopilotController.cpp](../../src/app/SpatialCopilotController.cpp) · [SpatialCopilotOverlays.cpp](../../src/app/SpatialCopilotOverlays.cpp)
- **Ràng buộc kiến trúc, bảo mật, kích thước tệp & an toàn bắt buộc ([tubecad-architecture-guard](../../.agents/skills/tubecad-architecture-guard/SKILL.md), `industrial-domain-safety` & `brand-global.md`):**
  - **C++ Layer 2 (bước đệm phẫu thuật `W3-0`):** Mọi file `.h/.hpp` `<= 220` dòng, mọi file `.cpp` `<= 550` dòng; **`0%` `VTK`, `0%` `QtGui`, `0%` `QtWidgets`**; tuyệt đối không sửa [guardrails_baseline.json](../../.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json) (`32` ratchets bất biến, `MainWindow.cpp = 380` dòng) và không chạm `out/mini-cad-sdk/`.
  - **TypeScript (`apps/web-lite/src/`):** Giữ nguyên `strict: true`, `noUncheckedIndexedAccess: true`; **mọi file `.ts` `<= 450` dòng**; **`0` thêm gói npm runtime hay dev mới** (giữ nguyên đúng `2` runtime deps `three`, `three-mesh-bvh` + `5` devDeps); **`0` `eval` / `new Function`**, **`0` viết lại toán học B-Rep / SolveSpace / DFM ở phía JS**, giữ tổng gói gzip JS+CSS+SW `<= 380 KB`.
  - **Quyền riêng tư & Zero-Backend BYOK:** Trình duyệt gọi **trực tiếp** nhà cung cấp LLM do người dùng cấu hình (hoặc `Ollama` local `127.0.0.1:11434`), **`0` máy chủ trung gian của TubeCAD**, **`0` telemetry ẩn**, **`0` ghi API Key vào `.tcproj`/OPFS/`console.log`/URL query string**; mặc định khởi động ở mức **`L0 Off`** (`0` cuộc gọi mạng) và API Key chỉ giữ trong **`sessionStorage`** theo phiên tab (tự hủy khi đóng tab).
  - **Quy tắc cấm tự động xóa file (`brand-global.md`):** Tuyệt đối không có script build, kiểm thử hay tính năng nào tự động xóa tệp của người dùng hoặc thư mục đĩa. Việc quên khóa BYOK trong bộ nhớ trình duyệt chỉ thực thi khi người dùng nhấn tường minh nút `🗑 Forget Key`.

---

## 1. Khảo Sát Thực Nghiệm & Kiểm Toán Hiện Trạng (`Empirical Audit: Sidecar + Layer 2 + apps/web-lite`)

Toàn bộ kiến trúc của `SPEC-WEB-P3-v1.0` được chốt dựa trên kiểm toán tĩnh `100% READ-ONLY` trực tiếp từng dòng mã nguồn hiện hữu trong repository:

### 1.1. Kiểm Kê Bộ `tools/tubecad-ai-sidecar/` & 40 Bài Chuẩn `tools/ai-eval/`

| Tệp nguồn hiện có | Số dòng thực tế | Năng lực cốt lõi đã được chứng minh (`100% Pass@3` `40/40`) | Hệ quả thiết kế bắt buộc cho `Web-P3` |
|---|---:|---|---|
| [tubescript_compiler.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/tubescript_compiler.py) | **`1,226`** *(Roadmap ước lượng sơ bộ `~400`)* | Trình biên dịch AST danh sách trắng (`MAX_AST_NODES = 4096`, `MAX_LOOP_ITERS = 256`, `cumulative = 1024`, `MAX_POW_EXP = 64`), `14` `ConstraintType` (`0..13`), **`11` phương thức `SketchBuilder`** (`point`, `line`, `circle`, `arc`, `constrain`, `center_rect` kèm `fillet_r`/`mouse_hole_r`, `corner_rect`, `slot`, `polygon`, `closed_polyline`, `open_polyline`) và **`24` phương thức `WorkspaceDslContext`** (`datum_plane`, `crop_scan`, `align_scan`, `sketch`, `13` lệnh Solid, `7` lệnh Tube/Notch/Gusset/EndCap). | TypeScript không có thư viện chuẩn `ast.parse()` của Python $\rightarrow$ bắt buộc tách gọn thành **5 mô-đun TS thuần (`0` npm deps, mỗi file `<= 450` dòng)**: `Lexer`, `Parser`, `Interpreter`, `SketchDsl`, `WorkspaceDsl`, đồng thời xử lý chính xác `7` nhóm khác biệt ngữ nghĩa Python $\leftrightarrow$ JS (Mục 3.2). |
| [prompt_builder.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/prompt_builder.py) | `460` | `TUBESCRIPT_SYSTEM_PROMPT` (5 luật DFM xưởng: Laser `InnerDiameter`, `min_clamp >= clr`, DIN 3124 & STL clearance, TIG `>= 45°`, 1:1 Flat DXF), `EXEMPLARS_BY_DOMAIN` (`L1..L4`), `FORBIDDEN_LEAK_KEYS` (`9` khóa chống rò đáp án), `_compact_winged_graph`, `format_repair_feedback`, **`probe_scan_height_grid` (`3×3` raycast `-Z/+Z`)**, `build_vqa_prompt`. | Chuyển nguyên bản `100%` sang `PromptBuilder.ts` (`<= 420` dòng); bổ sung bộ nén ngữ cảnh theo ngân sách token (ưu tiên `focusHandles` & thân đang chọn) cho mô hình local `Ollama` cửa sổ ngữ cảnh nhỏ (`8k–16k`). |
| [orchestrator.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/orchestrator.py) | `555` | Vòng lặp đóng 2 pha: **Pha 1** (`sandbox.verify_candidate`, tối đa `3` vòng sửa lỗi, xếp hạng `Best-of-N` theo `(pha1Passed, rewardTotal)`) + **Pha 2** (`CADCodeVerify` VQA trên ảnh trực giao `2×2` PNG + `TKHLR` SVG) $\rightarrow$ `workspace.stage_or_commit(GhostPreview)`. | Port thành `BrowserCopilotOrchestrator.ts` chạy bất đồng bộ trên `IKernelTransport` (dùng chung cho cả `WasmWorkerTransport` và `LocalWorkerWsTransport`), phát sự kiện tiến độ trực tiếp từng vòng cho UI và hỗ trợ hủy tức thì qua `AbortController`. |
| [providers.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/providers.py) | `692` | `MockDeterministicProvider` (offline, hỗ trợ sửa lỗi DFM tự động), `OpenAiCompatibleProvider` (`/v1/chat/completions`), `GeminiProvider` (header `x-goog-api-key`, `0` khóa trên URL query, bỏ qua phần tử `thought: true`), `_http_post_json_with_retry` (`429`/`503` + `Retry-After`), `evaluate_sensor_vqa_checklist` (`VQA_01..VQA_05`). | Chuyển sang `fetch()` thuần trình duyệt, mở rộng thêm **`AnthropicProvider`** (kèm header chuẩn trình duyệt `anthropic-dangerous-direct-browser-access: true`) và **`OpenRouter`** preset; giữ nguyên quy tắc `0` URL query key của Gemini và bộ kiểm định 5 cổng cảm biến `VQA_01..VQA_05` trực tiếp trong RAM! |
| [tasks_l1_l2.py](../../tools/ai-eval/tasks_l1_l2.py) · [tasks_l3_l4.py](../../tools/ai-eval/tasks_l3_l4.py) | `341` + `396` | `40` bài chuẩn công nghiệp `L1..L4` (`10` bài/tầng: `32` `canonical_tubescript`, `9` `setup_tubescript` và `10` bước chỉnh sửa handle động ở `L3`) kèm thể tích & hộp bao tham chiếu vàng tại [golden_references.json](../../tools/ai-eval/golden_references.json). | Tái sử dụng trọn `41` kịch bản tĩnh + `10` kịch bản chỉnh sửa theo handle `L3` phủ đủ **`40/40`** bài (chỉ trong bộ kiểm thử `Vitest` `W3-T1`, không nhúng vào bundle sản xuất) để chứng minh đối xứng biên dịch `TS <-> Python` đạt **`100%`**! |

---

### 1.2. Kiểm Toán Thực Tế Hạt Nhân C++ Layer 2 & `apps/web-lite/` Sau `Web-P2`

1. **Hạ tầng cảm biến thị giác thuần CPU đã biên dịch sẵn trong `tubecad_kernel.wasm`:**
   - Kiểm tra trực tiếp [libs/TubeCAD.Workspace/CMakeLists.txt](../../libs/TubeCAD.Workspace/CMakeLists.txt#L16-L25) và dòng `95` xác nhận cả **`CpuOrthoIdShader.cpp`**, **`PngAndFontCodec.cpp`**, **`HlrSvgExporter.cpp`** lẫn toolkit **`TKHLR`** đều **đã được liên kết tĩnh sẵn trong `tubecad_kernel.wasm`** (`5.797 MiB` `.wasm.br`)!
   - Cổng `W1-T5` trong [run_wasm_symmetry_suite.mjs](../../tests/Wasm/run_wasm_symmetry_suite.mjs#L1219-L1232) đã chứng minh `workspace.capture_snapshot({ detailLevel: 'Standard', includeOrthoQuadPngBase64: true })` xuất ảnh `1024×1024` PNG + `placedSomHandles` chạy thẳng trên `wasm32 + SIMD128` với `0` ghi đĩa.
   - Kiểm tra [CadWorkspaceDocument.cpp](../../libs/TubeCAD.Workspace/src/CadWorkspaceDocument.cpp#L114-L117) xác nhận `executeTransaction()` đã tự động gọi `BRepTopologyExtractor::resolveTransactionHandles(...)`, nên `VerifierLoop::verifyCandidateTransaction()` tự động phân giải đầy đủ `"B1.F*"` / `"B1.E*"` $\rightarrow$ **`TopoRef v2`** ngay trên bản sao `forkForSinglePreview()`.
   - Kiểm tra [WebSocketRpcServer.cpp](../../libs/TubeCAD.Workspace/src/WebSocketRpcServer.cpp#L29) xác nhận giới hạn thông điệp WebSocket là `64 MiB`, thừa sức mang cả `orthoPngBase64` (`~40–160 KB`) lẫn `hlrSvgContent` (`~20–100 KB`).
2. **Hạ tầng `apps/web-lite/` đã sẵn sàng mở rộng không xâm lấn:**
   - [apps/web-lite/src/sw.ts](../../apps/web-lite/src/sw.ts#L88-L91): Service Worker PWA **chỉ chặn `GET` cùng `origin`**, tự động bỏ qua `100%` mọi yêu cầu `POST` và mọi domain ngoài (`Gemini`/`OpenAI`/`Anthropic`/`OpenRouter`/`Ollama`) $\rightarrow$ `0` xung đột giữa Offline PWA và BYOK `fetch()`!
   - [apps/web-lite/src/ui/TopWorkflowRibbon.ts](../../apps/web-lite/src/ui/TopWorkflowRibbon.ts#L143-L145): Đã có sẵn nút chờ `data-testid="btn-ai-copilot-slot"` trên Header Bar.
   - [apps/web-lite/src/viewport/TcmsMeshBuilder.ts](../../apps/web-lite/src/viewport/TcmsMeshBuilder.ts#L59-L79): Đã hiện thực sẵn lớp `GPRE` bán trong suốt xanh `#38BDF8` (đùn thêm) / đỏ cam `#F87171` (cắt gọt) cùng cơ chế làm mờ `0.18` thân gốc bị đè (`geometry.groups` 2 vật liệu).
   - [apps/web-lite/src/tools/SolidFeatureTools.ts](../../apps/web-lite/src/tools/SolidFeatureTools.ts#L311-L333): Đã có sẵn hàm `openEditFeatureCard(store, featureId)` để nối trực tiếp nút **`[✎ Tune in Card]`** trên `CopilotGhostBanner`.
   - [apps/web-lite/src/protocol/ParamExpressionEvaluator.ts](../../apps/web-lite/src/protocol/ParamExpressionEvaluator.ts): Đã đối xứng `100%` với `ParamExpression::evaluateInUnit` C++ ([ParamTypes.cpp](../../libs/TubeCAD.Model/src/Parametric/ParamTypes.cpp#L41-L122)), tái sử dụng cho `parseQuantity()` của `TubeScript` để bảo đảm mở `[✎ Tune in Card]` không bị lệch giá trị (kèm quy ước đóng ngoặc rõ tại Mục 3.3).
   - [apps/web-lite/src/ui/ParametricTimelineBar.ts](../../apps/web-lite/src/ui/ParametricTimelineBar.ts#L207-L217): Hiện gọi `this.promptRow.innerHTML = ''` mỗi khi `stateHash` hoặc `guidedPrompt` thay đổi $\rightarrow$ khi nhúng `CopilotModeStrip` vào Vùng 5 bắt buộc chuyển sang cập nhật `.textContent` trên các `<span>` cố định kèm khe gắn `copilotModeStripSlot` bền vững để không phá hủy DOM/listener của dải `L0..L3`!

---

### 1.3. Phát Hiện Kiểm Toán Quan Trọng: 4 Khoảng Trống Phẫu Thuật Nhỏ Ở Bước `W3-0` (`AI Visual Sensor & Ghost Cleanup Micro-Bridge`)

Kiểm tra từng dòng mã nguồn C++ và TS phát hiện **4 điểm hở thực tế** bắt buộc khép kín ở bước `W3-0` để vòng lặp tự sửa lỗi `Phase 1 + Phase 2 CADCodeVerify` và `3D Ghost Preview` chạy `100%` thuần RAM, nhanh và an toàn trên cả `Wasm` lẫn `web-ws`:

| # | Phát hiện trực tiếp từ mã nguồn hiện tại | Hệ quả nếu bỏ qua | Giải pháp phẫu thuật gọn sạch ở `W3-0` (`100%` dưới trần Guardrails) |
|---|---|---|---|
| **G1** | Tại [CadContextSnapshot.cpp](../../libs/TubeCAD.Workspace/src/CadContextSnapshot.cpp#L387-L394), `HlrSvgExporter` chỉ chạy khi có đường dẫn đĩa `hlrHiddenLineSvgPath`; tại [SandboxRpcEngine.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp#L163-L197) (`workspace.capture_snapshot`), máy chủ **chưa đọc `activeUserSelection` và `includeHlrSvg`** từ `params` JSON. Ngoài ra, rà soát toàn bộ `libs/` phát hiện `5` điểm chia lưới chạy trong đường dẫn `HLR`/`VerifierLoop` đang truyền `isInParallel = Standard_True` vào `BRepMesh_IncrementalMesh` ([HlrSvgExporter.cpp](../../libs/TubeCAD.Workspace/src/HlrSvgExporter.cpp#L173), [VerifierLoopDfmOracles.cpp](../../libs/TubeCAD.Workspace/src/VerifierLoopDfmOracles.cpp#L337), [VerifierLoopDfmHardening.cpp](../../libs/TubeCAD.Workspace/src/VerifierLoopDfmHardening.cpp#L331), [VirtualWrenchClearance.cpp](../../libs/TubeCAD.Model/src/Features/VirtualWrenchClearance.cpp#L325), [TubeDfmMeshHelpers.cpp](../../libs/TubeCAD.TubeCore/src/TubeDfmMeshHelpers.cpp#L209)): tuy `emsdk 3.1.56` đơn luồng hiện stub `emscripten_num_logical_cores() == 1` ([library_pthread_stub.c](../../out/wasm-sdk/toolchain/emsdk/upstream/emscripten/system/lib/pthread/library_pthread_stub.c#L22)) nên chưa gọi `pthread_create`, việc vẫn truyền `Standard_True` gây chi phí dư của `OSD_ThreadPool::Launcher` và tiềm ẩn rủi ro nếu bản Emscripten/shim tương lai trả `> 1` lõi. | Trình duyệt không truyền được mặt/cạnh kỹ sư vừa click (`"B1.F2"`, `"B1.E5"`) vào `globalAndScan.activeUserSelection` của snapshot C++, không lấy được `TKHLR` SVG thuần RAM khi Host-FS bị khóa, và các bước chia lưới `VerifierLoop`/`HLR` trên `wasm32` không thống nhất cơ chế đơn luồng với `CpuOrthoIdShader.cpp:80` & `WebSceneTessellator.cpp:162`. | Thêm `bool includeHlrSvg = false;` vào `SnapshotCaptureOptions` ([CadContextSnapshot.h](../../libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CadContextSnapshot.h)), xuất `hlrHiddenLineSvgContent`, `visibleSegmentCount`, `hiddenSegmentCount` vào `visualSensors` khi `opts.includeHlrSvg == true` (`0` ghi đĩa); đọc `includeHlrSvg` và mảng `activeUserSelection` trong `SandboxRpcEngine.cpp` (nếu cần giữ biên dòng thoải mái, đặt hàm đọc `parseActiveUserSelection` ở [SandboxRpcSketchAndCatalog.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcSketchAndCatalog.cpp) đang ở `410/550` dòng); và chuẩn hóa phòng vệ chiều sâu `isInParallel = Standard_False` dưới `#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)` cho `HlrSvgExporter.cpp:173` cùng các điểm chia lưới `VerifierLoop` trên `wasm32`! |
| **G2** | *(Điểm hở sống còn + bẫy hiệu năng của Pha 2 `CADCodeVerify`!)* Tại [VerifierLoop.cpp](../../libs/TubeCAD.Workspace/src/VerifierLoop.cpp#L412-L432), `sandbox.verify_candidate` **chỉ gọi `CpuOrthoIdShader` & `HlrSvgExporter` khi `opts.visualOutputDir` (đường dẫn thư mục đĩa!) khác rỗng**, trong khi [SandboxRpcHostFsGuard.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcHostFsGuard.cpp#L173-L189) **chặn cứng `verifyOptions.visualOutputDir`** bằng `ERR_WS_HOST_FS_DISABLED` trên cả `wasm32` lẫn `web-ws`. Hơn nữa, nếu chỉ kiểm tra `rep.geometryValid` mà không kiểm tra `rep.pha1Passed`, một ứng viên hợp lệ B-Rep nhưng **trượt DFM** ở Vòng 1 (ví dụ `OuterDiameter` notch) vẫn bị tốn `500–2000 ms` render ảnh `1024×1024` PNG + `TKHLR` SVG vô ích dù không bao giờ vào Pha 2 VQA! | Không thể kết xuất ảnh chiếu trực giao `2×2` PNG Set-of-Mark (`"B1.F*"`, `"B1.E*"`) hay `TKHLR` SVG trên **ứng viên chưa commit** để chạy Pha 2 `CADCodeVerify`; hoặc làm chậm gấp nhiều lần vòng tự sửa lỗi trên CPU `i5-6300U` `wasm32` đơn luồng nếu render ảnh cho cả ứng viên trượt DFM! | Mở rộng `VerifyOptions` & `SandboxVerifyReport` ([VerifierLoop.h](../../libs/TubeCAD.Workspace/include/TubeCAD/Workspace/VerifierLoop.h)) và [ContractBRepExtractors.cpp](../../libs/TubeCAD.Workspace/src/ContractBRepExtractors.cpp#L320-L369): thêm `includeOrthoPngBase64`, `includeHlrSvg`, `orthoImageSizePx` (`256..2048`, mặc định `1024`), và **`visualSensorsOnlyOnPha1Pass`** (mặc định `true` cho nhánh thuần RAM — chỉ bỏ qua render ảnh khi ứng viên trượt DFM/SolveSpace/TopoRef ở Pha 1, vẫn giữ nguyên hành vi cũ của `visualOutputDir` trên Desktop để `0` phá vỡ `90/90` `CTest`!). Khi đủ điều kiện, gọi `CpuOrthoIdShader::renderQuadSheet(ws, QString(), oopts)` & `HlrSvgExporter::exportQuadSheetSvg(ws, QString())` **`0` ghi đĩa**, trả `orthoPngBase64`, `orthoWidthPx`, `orthoHeightPx`, `placedSomHandles`, `hlrSvgContent`, `hlrVisibleSegmentCount`, `hlrHiddenSegmentCount` trực tiếp trong JSON (chỉ xuất khi yêu cầu $\rightarrow$ `0` ảnh hưởng payload `Web-P0..P2`). Giữ nguyên chốt chặn `ERR_WS_HOST_FS_DISABLED` cho `visualOutputDir`. |
| **G3** | Tại [WorkspaceStore.ts](../../apps/web-lite/src/state/WorkspaceStore.ts#L283-L293), `clearGhostPreview()` chỉ gọi `workspace.tessellate_scene({ includeGhostPreview: false })` mà **không hủy `m_stagedPreview`** trong `SandboxRpcServer` ([SandboxRpcWebMethods.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcWebMethods.cpp#L175-L182)); đồng thời các thao tác `undo()`, `redo()`, `loadProjectJson()`, `commitTransaction()` thủ công hay `router.handoffTo()` chưa có cơ chế dọn đồng bộ trạng thái Ghost AI phía giao diện. | Khi kỹ sư nhấn `[✕ Reject (Esc)]`, bản sao `CadWorkspaceDocument` trong `m_stagedPreview` vẫn ghim RAM tuyến tính Wasm và **tái hiện bất ngờ** ở lệnh `workspace.tessellate_scene({})` tiếp theo; hoặc sau `Ctrl+Z`, dải `[✓ Accept (Tab)]` vẫn treo giao dịch AI cũ đã lệch `TopoRef`! | Bổ sung tùy chọn `clearStagedGhost: true` ngay trong nhánh `workspace.tessellate_scene` của `SandboxRpcWebMethods.cpp` gọi `m_stagedPreview.reset()` trước khi chia lưới lại; cập nhật `WorkspaceStore.clearGhostPreview()` luôn truyền `clearStagedGhost: true`; đồng thời khóa bất biến xóa `activeCopilotGhost = null` trên mọi biến đổi workspace (`undo`, `redo`, `loadProjectJson`, `commitTransaction`, `handoffTo`). |
| **G4** | Tại [KernelTypes.ts](../../apps/web-lite/src/protocol/KernelTypes.ts#L225-L331), `CadContextSnapshotJson.schemaVersion` đang khai báo nhầm là `number` (thực tế C++ trả chuỗi `"cad_context_snapshot.v1"`), `StageOrCommitResult` thiếu trường **`resolvedTransaction`**, và còn thiếu `worldBBoxMm`, `liveSectionPolylines2D`, `activeUserSelection`, `visualSensors`, `centerline_graph`, `dfmSummary`, `cadBBoxMm`, `totalVolumeMm3`, `placedSomHandles`, `orthoPngBase64`, `hlrSvgContent`, `hlrVisibleSegmentCount`, `hlrHiddenSegmentCount`. | Gây lỗi kiểu `strict: true` hoặc buộc ép `as any` khi dựng `PromptBuilder`, `BrowserCopilotOrchestrator` và `Tune in Card`. | Đồng bộ chính xác toàn bộ interface trong `KernelTypes.ts` khớp `100%` JSON thực tế của `CadContextSnapshot.cpp`, `VerifierLoop.cpp` và `SandboxRpcEngine.cpp` (`0` `any`). |

#### Ngân sách kích thước file C++ của bước đệm `W3-0` (Đo đạc thực tế — `100%` dưới trần Guardrails):

| File C++ sửa đổi / tạo mới trong `W3-0` | Thư viện & Tầng | Hiện tại $\rightarrow$ Sau `W3-0` | Trần Guardrails | Nội dung thay đổi phẫu thuật |
|---|---|---:|---:|---|
| [CadContextSnapshot.h](../../libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CadContextSnapshot.h) & [.cpp](../../libs/TubeCAD.Workspace/src/CadContextSnapshot.cpp) | `TubeCAD.Workspace` (L2) | `70 -> ~72` / `402 -> ~422` | `<= 220` / `550` | Thêm `includeHlrSvg` thuần RAM (`hlrHiddenLineSvgContent`, `visible/hiddenSegmentCount`) |
| [HlrSvgExporter.cpp](../../libs/TubeCAD.Workspace/src/HlrSvgExporter.cpp) | `TubeCAD.Workspace` (L2) | `311 -> ~316` | `<= 550` | Khóa phòng vệ `isInParallel = Standard_False` cho `BRepMesh_IncrementalMesh` trên `!__EMSCRIPTEN_PTHREADS__` |
| [VerifierLoopDfmOracles.cpp](../../libs/TubeCAD.Workspace/src/VerifierLoopDfmOracles.cpp) & [VerifierLoopDfmHardening.cpp](../../libs/TubeCAD.Workspace/src/VerifierLoopDfmHardening.cpp) | `TubeCAD.Workspace` (L2) | `412 -> ~417` / `523 -> ~528` | `<= 550` | Đồng nhất khóa `isInParallel = Standard_False` trên `!__EMSCRIPTEN_PTHREADS__` tại dòng `337` & `331` (tùy chọn mở rộng thêm `VirtualWrenchClearance.cpp:325` `505 -> ~510` & `TubeDfmMeshHelpers.cpp:209` `523 -> ~528`) |
| [VerifierLoop.h](../../libs/TubeCAD.Workspace/include/TubeCAD/Workspace/VerifierLoop.h) & [.cpp](../../libs/TubeCAD.Workspace/src/VerifierLoop.cpp) | `TubeCAD.Workspace` (L2) | `109 -> ~125` / `469 -> ~518` | `<= 220` / `550` | Thêm `includeOrthoPngBase64`, `includeHlrSvg`, `orthoImageSizePx`, `visualSensorsOnlyOnPha1Pass` (`0` disk I/O) vào `evaluateWorkspace` & `toJson()` |
| [ContractBRepExtractors.cpp](../../libs/TubeCAD.Workspace/src/ContractBRepExtractors.cpp) | `TubeCAD.Workspace` (L2) | `371 -> ~382` | `<= 550` | Đọc `includeOrthoPngBase64`, `includeHlrSvg`, `orthoImageSizePx`, `visualSensorsOnlyOnPha1Pass` trong `parseVerifyOptionsJson` |
| [SandboxRpcEngine.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp) | `TubeCAD.Workspace` (L2) | `512 -> ~530` | `<= 550` | Đọc `includeHlrSvg` & `activeUserSelection` trong `workspace.capture_snapshot` *(nếu vượt `535` dòng, rút helper sang `SandboxRpcSketchAndCatalog.cpp` đang ở `410/550` dòng)* |
| [SandboxRpcWebMethods.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcWebMethods.cpp) | `TubeCAD.Workspace` (L2) | `463 -> ~471` | `<= 550` | Xử lý `clearStagedGhost: true` (`m_stagedPreview.reset()`) trong `workspace.tessellate_scene` |
| `tests/Unit/test_web_p3_ai_sensor_bridge.cpp` | `CTest` (`#91`) | `0 -> ~280` | Ngoài `src/,libs/` | TDD Positive + Negative cho `G1..G3` (kể cả `visualSensorsOnlyOnPha1Pass` & Host-FS guard `ERR_WS_HOST_FS_DISABLED`) |

*(Lưu ý tốc độ build lại Wasm: tương tự `W2-0`, `Build-WasmSdk.ps1 -Step W1-4 -ForceRebuild` chỉ biên dịch lại `TubeCAD.Workspace` và liên kết `.wasm` + nén `.wasm.br` trong **`~60–95 giây`**; giữ `tubecad_kernel.wasm.br <= 8.0 MiB`.)*

---

## 2. Kiến Trúc Tổng Thể & Quy Hoạch Cây Thư Mục `apps/web-lite/src/copilot/`

### 2.1. Luồng Điều Phối Đóng Kín Zero-Backend Ngay Trong Trình Duyệt

```mermaid
sequenceDiagram
    autonumber
    participant Eng as Kỹ sư (Ctrl+K / Tab / Esc)
    participant UI as CopilotCtrlKPalette &<br/>CopilotGhostBanner (TS)
    participant Orch as BrowserCopilotOrchestrator<br/>+ TubeScript TS Compiler
    participant Vault as ByokKeyVault<br/>(sessionStorage / WebCrypto)
    participant Kernel as IKernelTransport<br/>(tubecad_kernel.wasm / local-ws)
    participant LLM as BYOK LLM / VLM Endpoint<br/>(Gemini / OpenAI / Claude / OpenRouter / Ollama)

    Eng->>UI: Nhấn Ctrl+K, nhập mục tiêu thiết kế & Enter
    UI->>Vault: Đọc API Key (chỉ trong RAM/sessionStorage, 0 gửi server hãng)
    UI->>Orch: runClosedLoop(prompt, selection, providerCfg, abortSignal)
    Orch->>Kernel: workspace.capture_snapshot (Standard + activeUserSelection + focusHandles + optional Ortho PNG)
    Kernel-->>Orch: CadContextSnapshot v1 (brepWingedGraph + DAG + Datums + SoM PNG)
    opt Nếu scanLoaded == true
        Orch->>Kernel: scan.query_analytic (3x3 bidirectional -Z/+Z raycast elevation grid)
        Kernel-->>Orch: autoScanElevationGrid (< 2 ms trong Wasm)
    end
    loop Tự sửa lỗi đóng vòng (round = 1 .. 3, hủy tức thì qua AbortSignal)
        Orch->>LLM: HTTPS trực tiếp (BYOK header chuẩn) / http://127.0.0.1:11434/v1
        LLM-->>Orch: Khối mã TubeScript (Pythonic DSL)
        Orch->>Orch: TubeScriptLexer -> Parser -> Whitelist AST -> SafeInterpreter (0 eval) -> CadTransactionJson
        Orch->>Kernel: sandbox.verify_candidate(tx, includeOrthoPngBase64=true, includeHlrSvg=true, visualSensorsOnlyOnPha1Pass=true)
        Kernel-->>Orch: SandboxVerifyReport (BRepCheck + TopoRef v2 + 5 DFM Oracles + R_total + Ortho 2x2 PNG + HLR SVG)
        alt pha1Passed == true
            Orch->>Orch: Sensor VQA 5 cổng (VQA_01..VQA_05 trên PNG/SVG trong RAM)
            opt Nếu bật VLM Visual QA
                Orch->>LLM: Gửi ảnh Ortho 2x2 PNG (Set-of-Mark) + buildVqaPrompt
                LLM-->>Orch: JSON verdict { passed, questions, feedback }
            end
        end
        Note over Orch,UI: Nếu lỗi Biên dịch / DFM / VQA -> gắn failedTubeScript + diagnostics vào repairFeedback và lặp vòng kế
    end
    Orch->>Kernel: workspace.stage_or_commit(stageMode="GhostPreview", returnSceneTcms=true)
    Kernel-->>Orch: Khung nhị phân GPRE (TCMS v1) + resolvedTransaction (TopoRef v2)
    Orch->>UI: Hiển thị 3D Ghost bán trong suốt + CopilotGhostBanner (R_total, Code/Ortho inspector)
    alt Kỹ sư nhấn [Tab] / Accept
        UI->>Kernel: workspace.stage_or_commit(stageMode="CommitUndoable", returnSceneTcms=true)
    else Kỹ sư nhấn [✎ Tune in Card]
        UI->>Kernel: CommitUndoable -> lấy createdFeatureIds.at(-1) -> openEditFeatureCard()
    else Kỹ sư nhấn [Esc] / Reject
        UI->>Kernel: workspace.tessellate_scene(includeGhostPreview=false, clearStagedGhost=true)
    end
```

### 2.2. Quy Hoạch Cây Tệp Mô-đun Hóa (`0` Gói NPM Mới, Trần `<= 450` Dòng/Tệp `.ts`)

Toàn bộ tính năng `Web-P3` được cô lập sạch vào `apps/web-lite/src/copilot/` cùng `3` thành phần giao diện mới và `1` tệp kiểu dáng riêng trong `apps/web-lite/src/ui/` (không chạm `src/` Desktop hay `CMakeLists.txt` ngoài `W3-0`, và giữ biên dòng an toàn cho `WorkspaceStore.ts` / `AppShell5Zone.ts` nhờ tách `CopilotController.ts` tương đương `SpatialCopilotController` trên Desktop):

| Tệp (`apps/web-lite/src/`) | Trạng thái | Dự kiến dòng | Trần | Vai trò duy nhất (`Single Responsibility`) |
|---|---|---:|---:|---|
| `copilot/CopilotTypes.ts` | Tạo mới | `~170` | `<= 450` | Kiểu dữ liệu `ProviderKind`, `ByokConfig`, `CopilotLevel` (`L0..L3`), `CandidateProposal`, `VisualQaResult`, `CopilotRoundEvent`, `ActiveCopilotGhostState` |
| `copilot/TubeScriptLexer.ts` | Tạo mới | `~270` | `<= 450` | Bộ tách từ Pythonic có theo dõi thụt lề (`INDENT`/`DEDENT`/`NEWLINE` bỏ qua trong ngoặc `()[]{}`), chuỗi ba nháy/raw/khoa học/nối dòng `\`, chặn sớm mọi tổ hợp f-string (`f""`/`rf""`/`fr""`) & từ khóa cấm |
| `copilot/TubeScriptParser.ts` | Tạo mới | `~380` | `<= 450` | Bộ phân tích cú pháp đệ quy xuống (`MAX_AST_NODES = 4096`, `MAX_PARSE_DEPTH = 64`), chỉ dựng các nút AST trong danh sách trắng |
| `copilot/TubeScriptInterpreter.ts` | Tạo mới | `~380` | `<= 450` | Bộ thực thi giới hạn (`0` `eval`), chuẩn hóa đủ `7` nhóm ngữ nghĩa Python (`P1..P7`), phạm vi cô lập `ListComp`, chống Prototype Pollution |
| `copilot/TubeScriptSketchDsl.ts` | Tạo mới | `~310` | `<= 450` | `SketchBuilder` đủ `11` hàm vẽ + `14` ràng buộc `ConstraintType`, `parseQuantity` (từ chối `bool`, ủy thác `ParamExpressionEvaluator`), xuất `CreateSketchOp` |
| `copilot/TubeScriptWorkspaceDsl.ts` | Tạo mới | `~380` | `<= 450` | `WorkspaceDslContext` đủ `24` hàm CAD/Scan/Tube (`_next_sym_id = -101`), `compileTubeScript()`, xuất `CadTransactionJson` (`actor: "MacroTubeScript"`) |
| `copilot/PromptBuilder.ts` | Tạo mới | `~360` | `<= 450` | `TUBESCRIPT_SYSTEM_PROMPT`, `EXEMPLARS_BY_DOMAIN` (`L1..L4`), `FORBIDDEN_LEAK_KEYS`, `probeScanHeightGrid`, nén ngữ cảnh theo ngân sách token, `buildVqaPrompt` |
| `copilot/ByokKeyVault.ts` | Tạo mới | `~280` | `<= 450` | Lưu khóa mặc định `sessionStorage`; tùy chọn `WebCrypto PBKDF2-SHA256 (210k) + AES-GCM-256` hoặc `Non-Extractable CryptoKey` trong `IndexedDB` (kèm chốt `isWebCryptoAvailable()` khi chạy HTTP LAN); `redactApiKey()` |
| `copilot/ByokProviders.ts` | Tạo mới | `~410` | `<= 450` | Adapter `fetch()` trực tiếp cho `Gemini`, `OpenAI`, `Anthropic`, `OpenRouter`, `Ollama/Local`; `AbortSignal`; Retry `429`/`503` (số giây + HTTP-date `Retry-After`); lọc khối `thought`/`thinking`; chuẩn đoán CORS/PNA |
| `copilot/MockDeterministicProvider.ts` | Tạo mới | `~240` | `<= 450` | Nhà cung cấp Offline `100%` (tạo Flange/Slot/Fillet/RollCage + chế độ kiểm thử tự sửa lỗi DFM) & bộ kiểm định cảm biến 5 cổng `evaluateSensorVqaInMemory` (`VQA_01..VQA_05`) |
| `copilot/BrowserCopilotOrchestrator.ts` | Tạo mới | `~340` | `<= 450` | Vòng lặp đóng `<= 3` lượt (`Phase 1 VerifierLoop` + `Phase 2 VQA` + `Best-of-N`), stage trực tiếp `GhostPreview` (không qua `callConflatedDrag`) |
| `copilot/CopilotController.ts` | Tạo mới | `~240` | `<= 450` | Điều phối vòng đời `L0..L3` (`setLevel`, `L1 Silent Assist`, `L2 Auto-Complete`, `submitCtrlKPrompt`, `acceptGhost`, `tuneGhostInCard` nguyên tử, `rejectGhost`, `dismissGhostOnUserAction`, `AbortController` + `queryGeneration`) |
| `ui/CopilotCtrlKPalette.ts` | Tạo mới | `~380` | `<= 450` | Hộp lệnh nổi `Ctrl+K` (Context chip, chọn Provider/Model, cài đặt BYOK/Vault, 3 preset, nút `Generate / Cancel`, tiến độ từng vòng, ngăn kiểm toán `TubeScript + Ortho 2×2 PNG`) |
| `ui/CopilotGhostBanner.ts` | Tạo mới | `~220` | `<= 450` | Dải xác nhận nổi đáy giữa `[✦ Ghost · ✓ DFM Verified (R=10.0)] [🔍 Code / Ortho] [✓ Accept (Tab)] [✎ Tune in Card] [✕ Reject (Esc)]` |
| `ui/CopilotModeStrip.ts` | Tạo mới | `~180` | `<= 450` | Dải chọn chế độ `L0 Off · L1 Assist · L2 Ghost · L3 Agent` + viên thuốc gợi ý `L1 Silent Assist` (`1-Click Fix Sketch Conflict` / `DFM Warning`) nhúng vào Vùng 5 |
| `ui/styles/copilot.css` | Tạo mới | `~220` | CSS riêng | Toàn bộ kiểu dáng cho `Ctrl+K Palette`, `GhostBanner`, `ModeStrip`, ngăn xem `TubeScript/Ortho` cho cả 2 bảng màu `Photo Booth` & `Dark Sky` (không làm phình `theme-and-layout.css` đang ở `679` dòng) |
| `protocol/KernelTypes.ts` | Sửa đổi (`G4`) | `331 -> ~395` | `<= 450` | Sửa `schemaVersion: string`, bổ sung `resolvedTransaction`, `visualSensors`, `dfmSummary`, `orthoPngBase64`, `hlrSvgContent`, `activeUserSelection` |
| `state/WorkspaceStore.ts` | Sửa đổi | `381 -> ~402` | `<= 450` | Thêm signals `copilotLevel`, `activeCopilotGhost`, `copilotBusy`; truyền `clearStagedGhost: true` trong `clearGhostPreview()`; tự xóa `activeCopilotGhost` khi `undo/redo/load/commit/handoff` |
| `ui/AppShell5Zone.ts` | Sửa đổi | `341 -> ~375` | `<= 450` | Gắn `CopilotController` + 3 UI overlays; phím tắt `Ctrl+K`, `Tab`, `Esc` 5 tầng (Modal trước Palette) & chặn `Enter` rò xuống `FloatingCommandCard` |
| `ui/TopWorkflowRibbon.ts` | Sửa đổi | `320 -> ~332` | `<= 450` | Đấu dây nút `btn-ai-copilot-slot` mở `Ctrl+K` + hiển thị huy hiệu `✨ AI Co-Pilot (Ctrl+K)` |
| `ui/ParametricTimelineBar.ts` | Sửa đổi | `218 -> ~240` | `<= 450` | Giữ `promptRow` cố định (cập nhật `.textContent` thay cho `innerHTML = ''`) và gắn khe bền vững cho `CopilotModeStrip` |

- **Ngân sách gói & phụ thuộc:** Giữ nguyên `apps/web-lite/package.json` (**`2` runtime deps + `5` devDeps**, `0` gói mới). Kích thước sau `vite build` dự kiến `~240 kB` gzip JS+CSS+SW (`<= 380 KB` trần ngân sách).

---

## 3. Đặc Tả Trình Biên Dịch `TubeScript` TypeScript (`Zero-Eval`, Đối Xứng `100%` Với `tubescript_compiler.py`)

### 3.1. Hàng Rào An Toàn AST Danh Sách Trắng (Tương Đương 1-1 Với `_validate_ast_tree`)

Trình biên dịch `compileTubeScript(sourceCode, intentSummary)` **tuyệt đối không dùng `eval`, `new Function`, `Proxy`, hay truy cập thuộc tính động trên nguyên mẫu JavaScript**:

1. **Giới hạn tài nguyên chống DoS (`Resource Ceilings`):**
   - `MAX_AST_NODES = 4096` $\rightarrow$ ném `TubeScriptSecurityError("ERR_TUBESCRIPT_AST_LIMIT")`.
   - `MAX_PARSE_DEPTH = 64` $\rightarrow$ chống tràn ngăn xếp đệ quy từ chuỗi ngoặc lồng sâu.
   - `MAX_LOOP_ITERS = 256` trên mỗi vòng `for`, `range()`, `enumerate()`, `zip()`, `ListComp`, `list.append`/`extend` và lặp chuỗi/mảng (`"A" * 5000`); ngân sách tích lũy toàn script `MAX_CUMULATIVE_LOOP_STEPS = 1024` $\rightarrow$ ném `TubeScriptSecurityError("ERR_TUBESCRIPT_LOOP_LIMIT" | "ERR_TUBESCRIPT_SEQ_LIMIT")`.
   - `MAX_POW_EXP = 64` cho toán tử lũy thừa `a ** b` $\rightarrow$ ném `TubeScriptSecurityError("ERR_TUBESCRIPT_POW_LIMIT")`.
2. **Danh sách trắng cấu trúc cú pháp được phép:**
   - *Câu lệnh:* `Assign` (gồm cả giải nén tuple `a, b = pair` và gán dây chuyền `a = b = 10`), `AnnAssign`, `AugAssign` (`+=`, `-=`, `*=`, `/=`, `//=`, `%=`, `**=`), `Expr` (bỏ qua chuỗi thường/ba nháy docstring đứng riêng), `Pass`, `With` (**chỉ cho phép duy nhất dạng `with ws.sketch(...) as sk:`**), `For` (kèm giải nén tuple), `If` / `elif` / `else`.
   - *Biểu thức:* `Constant` (số nguyên/thực/khoa học `1e-4`/dấu gạch dưới `1_000`, chuỗi thường/ba nháy/thô `r"..."`, `True`, `False`, `None`), `Name`, `Tuple` (gồm tuple 1 phần tử `(x,)`), `List`, `Dict`, `Subscript`, `Slice`, `ListComp` (đa `for` + lọc `if`, cô lập phạm vi biến vòng lặp), `UnaryOp` (`+`, `-`, `not`), `BinOp` (`+`, `-`, `*`, `/`, `//`, `%`, `**`), `BoolOp` (`and`, `or`), `IfExp` (`a if c else b`), `Compare` (so sánh chuỗi `0 <= x <= 10`, `==`, `!=`, `<`, `<=`, `>`, `>=`, `in`, `not in`), `Call` (đối số vị trí + đối số từ khóa `kw=val`), `Attribute`.
3. **Danh sách cấm tuyệt đối (`TubeScriptSecurityError("ERR_TUBESCRIPT_SECURITY")`):**
   - Mọi từ khóa `import`, `from`, `def`, `class`, `lambda`, `while`, `try`, `except`, `finally`, `raise`, `global`, `nonlocal`, `del`, `yield`, `async`, `await`, `assert`, `match`; mọi tổ hợp chuỗi nội suy **`f"..."` / `F"..."` / `rf"..."` / `fr"..."`**; dict/set comprehension.
   - Mọi định danh bắt đầu bằng `__` hoặc thuộc `FORBIDDEN_BUILTINS` (`eval`, `exec`, `compile`, `__import__`, `open`, `input`, `getattr`, `setattr`, `delattr`, `globals`, `locals`, `vars`, `dir`, `type`, `breakpoint`).
   - Mọi thuộc tính bắt đầu bằng `_`, **toàn bộ thuộc tính nguyên mẫu JS nguy hiểm (`__proto__`, `constructor`, `prototype`, `toString`, `valueOf`, `hasOwnProperty`)**, và **mọi phương thức nội bộ trên `ws`/`sk` ngoài danh sách trắng đúng `11` phương thức `SketchBuilder` + `23` phương thức trực tiếp của `WorkspaceDslContext`** (chặn cả gọi trực tiếp `ws.sketch(...)` ngoài khối `with` hay `ws.to_transaction()`). Bảng biến môi trường `env` lưu trong `Map<string, TsValue>` thay vì JS plain object `{}` để triệt tiêu Prototype Pollution!
4. **Hàm toán học & tiện ích an toàn trong tầm vực (`SAFE_MATH_FUNCS` + Builtins):**
   - Toán học: `sin`, `cos`, `tan`, `asin`, `acos`, `atan2`, `sqrt`, `hypot`, `abs`, `min` (hỗ trợ cả `min(a, b)` lẫn `min(iterable)`), `max` (cả 2 dạng), `round(x, ndigits?)`, `radians`, `degrees`, hằng số `pi`.
   - Ép kiểu & chuỗi/dãy: `int`, `float`, `bool`, `len`, `range(stop | start, stop, step != 0)`, `enumerate(seq, start=0)`, `zip`, `sum(seq, start=0)`, `list`, `tuple`, `reversed`, `sorted(seq, reverse=False)`, và đúng `2` phương thức trên `list`: `append(x)`, `extend(iter)`.

### 3.2. Bảy Cạm Bẫy Ngữ Nghĩa Python $\leftrightarrow$ JavaScript Bắt Buộc Đồng Bộ `100%` (`P1..P7`)

| # | Khác biệt ngữ nghĩa giữa Python và JavaScript | Hậu quả nếu dùng thẳng ngữ nghĩa JS | Quy tắc cài đặt bắt buộc trong `TubeScriptLexer/Interpreter.ts` |
|---|---|---|---|
| **P1** | **Giá trị chân lý (`Truthiness`):** Trong Python `bool([]) == False`, `bool({}) == False`, còn trong JS `Boolean([]) === true`! | Câu lệnh `if edges:` trong TubeScript chạy sai nhánh khi danh sách rỗng. | Hàm riêng `pyTruthy(v)`: `false` cho `null`, `false`, `0`, `""`, mảng `length === 0`, `TsTuple` `items.length === 0`, `Map` `size === 0`. |
| **P2** | **Chia lấy nguyên `//` & Chia dư `%` với số âm:** Python làm tròn về $-\infty$ (`-7 // 2 == -4`, `-7 % 2 == 1`), còn JS hướng về `0` (`-7 % 2 == -1`). | Tính góc/chỉ số tuần hoàn góc âm bị lệch `1` bước. | Cài đặt `pyFloorDiv(a, b) = Math.floor(a / b)` và `pyMod(a, b) = a - Math.floor(a / b) * b` (ném `ERR_TUBESCRIPT_ARITH` khi `b === 0`). |
| **P3** | **So sánh giá trị cấu trúc (`==`, `!=`):** Trong Python `(1, 0) == (1, 0)` là `True`, còn trong JS `[1, 0] === [1, 0]` là `false`! | Lọc tọa độ `if pt == (0, 0):` hoặc kiểm tra tuple trong `ListComp` luôn sai. | Cài đặt `pyDeepEquals(a, b)` đệ quy cho `number`, `string`, `boolean`, `null`, `Array`, `TsTuple`, `Map` (coi `1 == 1.0`, phân biệt `list` và `tuple` như Python). |
| **P4** | **Chỉ số âm, cắt lát `Slice` & xuống dòng trong ngoặc:** Python cho phép `arr[-1]`, `arr[:2]`, `arr[::-1]` và bỏ qua xuống dòng/thụt lề bên trong `(...)`, `[...]`, `{...}`. | Các lời gọi nhiều dòng phổ biến như `ws.bent_tube(\n pi_points=[...],\n od=48.3)` sẽ bị lỗi cú pháp giả! | `TubeScriptLexer` duy trì bộ đếm `bracketDepth` (chỉ phát `NEWLINE`/`INDENT`/`DEDENT` khi `bracketDepth === 0`); `evalSlice()` cài đúng chuẩn Python `slice.indices(len)` cho cả bước dương lẫn bước âm. |
| **P5** | **Đổi kiểu biến `sk` sau khối `with ws.sketch(...) as sk:`:** Trong thân `with`, `sk` là `SketchBuilder`; ngay khi kết thúc khối `with`, [tubescript_compiler.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/tubescript_compiler.py#L1197-L1202) đẩy `CreateSketchOp` vào `ws.ops` và **gán lại `env['sk'] = skHandle` (`ObjectRefHandle('sketch', sid)`)** để dòng kế gọi `ws.extrude(sk, ...)`! | Nếu quên gán lại `sk`, lệnh `ws.extrude(sk)` nhận `SketchBuilder` thay vì `ObjectRefHandle` và sinh sai `sketchId`. | Giữ chính xác hai pha: gán `SketchBuilder` vào `env.set(varName, builder)` trước khi thực thi thân `with`; sau thân `with`, nối `builder.toOpJson()` vào `ws.ops` rồi cập nhật `env.set(varName, skHandle)`. |
| **P6** | **Bẫy `bool`, nối/lặp dãy `+`/`*` & toán tử `in` đa kiểu:** JS ép `Number(true) === 1` và `[1] + [2] === "12"`, trong khi Python cấm `bool` trong `parse_quantity` ([tubescript_compiler.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/tubescript_compiler.py#L101)), nối `list + list` / `tuple + tuple` / `str + str` cùng kiểu, lặp `[0] * 4`, và dùng `in` cho cả chuỗi con (`'B1' in h`), khóa `dict` lẫn phần tử dãy! | Truyền nhầm `depth=True` lọt thành `1 mm`, ghép danh sách điểm `pts1 + pts2` biến thành chuỗi rác, hoặc `'B1' in handle` lỗi runtime! | `parseQuantity` **từ chối tường minh `typeof val === 'boolean'`**; `_applyBinOp` tách chặt `+` theo kiểu (`number`, `string`, `list`, `tuple` — ném `ERR_TUBESCRIPT_ARITH` nếu trộn kiểu) và `*` lặp dãy chặn trần `<= 256`; `pyIn(needle, haystack)` xử lý đủ `string.includes`, `Map.has`, và duyệt `list`/`tuple` qua `pyDeepEquals`. |
| **P7** | **Phạm vi cô lập `ListComp` & chuỗi/số chuẩn Python:** Trong Python 3, biến chạy của `[x for x in seq]` không ghi đè biến `x` ngoài phạm vi ([tubescript_compiler.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/tubescript_compiler.py#L1094-L1119)); mã LLM còn hay chứa docstring ba nháy `"""..."""`, số `1e-4` / `1_000`, nối dòng `\` và tuple 1 phần tử `(x,)`. | Biến trùng tên như `i` bị ghi đè ngoài `ListComp`, hoặc lỗi tách từ ngay khi LLM chèn docstring đầu script hay số khoa học `1e-3`. | `evalListComp` sao lưu & khôi phục `env` trong khối `try/finally`; `TubeScriptLexer` hỗ trợ đầy đủ `"""`/`'''`, `r"..."`, `1e-4`, `1_000`, `\` line continuation, dấu phẩy cuối `(x,)` và vẫn chặn tuyệt đối `f`/`F`/`rf`/`fr`. |

### 3.3. Bảng Đối Chiếu Toàn Diện 35 Phương Thức DSL (`11 Sketch + 24 Workspace`) & Quy Ước Đơn Vị

- **`parseQuantity(val, defaultUnit)` & Chống Lệch Giá Trị Khi `Tune in Card`:**
  - Chấp nhận số thực hữu hạn (`typeof val === 'number' && Number.isFinite(val)`, **từ chối `boolean`**) hoặc chuỗi biểu thức có đơn vị; ủy thác cho [evaluateParamExpression()](../../apps/web-lite/src/protocol/ParamExpressionEvaluator.ts#L264) để đối xứng `100%` với C++ `ParamExpression::evaluateInUnit` ([ParamTypes.cpp](../../libs/TubeCAD.Model/src/Parametric/ParamTypes.cpp#L41-L122)) — đảm bảo khi kỹ sư bấm `[✎ Tune in Card]`, giá trị biểu thức `expr` trong `FloatingCommandCard` **không bao giờ nhảy số**!
  - *Lưu ý minh bạch về thứ tự ưu tiên đơn vị so với regex Python:* `ParamTypes.cpp` / `ParamExpressionEvaluator.ts` áp đơn vị theo từng hạng tử (`"1 in + 0.5 in" == 38.1`, `"(1 + 0.5) in" == 38.1`, `"48.3 / 2 + 1.5 mm" == 25.65`), còn regex `_UNIT_SUFFIX_RE` của Python áp đơn vị cuối cho cả biểu thức (`"1 + 0.5 in"` ra `38.1` ở Python nhưng `13.7` ở C++!). Do đó `PromptBuilder` ghi chú rõ dùng ngoặc `"(1 + 0.5) in"` hoặc đơn vị theo hạng tử khi trộn phép cộng/trừ khác `mm`, và `W3-T1` kiểm thử rõ ranh giới này.
- **11 phương thức `SketchBuilder` (`TubeScriptSketchDsl.ts`):** `point`, `line`, `circle` (nhận `dia` / `diameter` / `radius`, tự gắn ràng buộc `Radius` khi `fixed_center && !construction`), `arc`, `constrain` (`14` loại `Coincident:0 .. Diameter:13`, mặc định `e2 = -1`, dùng đơn vị `deg` cho `Angle`), `center_rect` (đủ 3 nhánh: hình chữ nhật thuần SolveSpace `DOF == 0`, góc bo `fillet_r > 0`, và rãnh thoát hàn `mouse_hole_r > 0`), `corner_rect`, `slot`, `polygon` (`across_flats` / `radius`), `closed_polyline`, `open_polyline`.
- **24 phương thức `WorkspaceDslContext` (`TubeScriptWorkspaceDsl.ts` — cấp phát `_next_sym_id = -101` giảm dần không đụng mặt phẳng chuẩn `-1..-3`):**
  - *Datum & Scan (`3`):* `datum_plane`, `crop_scan`, `align_scan`.
  - *Phác thảo (`1`):* `with ws.sketch(support='XY'|'XZ'|'YZ'|'FRONT'|'TOP'|'RIGHT'|pl|'B1.F*'|dict, name='', flip_normal=False) as sk:` (giữ đúng thứ tự phân nhánh `support` của [tubescript_compiler.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/tubescript_compiler.py#L557-L580)).
  - *Khối đặc 3D (`13`):* `extrude` (`merge=True` tự chọn `merge_target = lastSolidHandle ?? "B1"`), `cut_extrude` (chỉ tự động `flip=True` khi `flip === undefined || flip === null` và `sk` bám trên `SolidFace` có `flip_normal=False`!), `revolve` (khi truyền cả `axis_origin` và `axis_dir`, tự đặt `axisMode: { kind: "EnumChoice", val: "Custom", idx: 4 }`), `fillet`, `chamfer` (đặt `hasExplicitDistance2 = (distance2 !== undefined && distance2 !== null)` và mặc định `distance2Mm = distanceMm`), `hole_wizard`, `shell`, `offset_face`, `rib`, `sweep`, `loft`, `split_body`, `pattern_3d`.
  - *Khung ống & Hàn (`7`):* `bent_tube`, `cut_weld_tube`, `notch`, `auto_notch_all`, `mirror_tube`, `corner_gusset`, `end_cap`.
- **Khớp danh sách đối số vị trí & từ khóa (`Positional + Keyword Binding`):** Mọi phương thức trong 35 hàm trên khai báo bảng chữ ký tên tham số chuẩn xác (`snake_case` khớp Python: `pi_points`, `min_clamp`, `weld_gap`, `target_body`, `open_faces`, `hole_dia`, `tab_slot`, v.v.) để cả lệnh gọi theo vị trí lẫn gọi theo từ khóa đều ánh xạ `100%` giống Python và ném `TubeScriptCompileError("ERR_TUBESCRIPT_CALL")` khi thiếu đối số bắt buộc hoặc gặp từ khóa lạ.

---

## 4. Kiến Trúc `BYOK` Zero-Backend, `ByokKeyVault` WebCrypto & 6 Adapter Nhà Cung Cấp

### 4.1. Ma Trận 6 Adapter Nhà Cung Cấp (Gọi Trực Tiếp Từ Trình Duyệt — `0` Proxy Của TubeCAD)

| Provider ID | Tên hiển thị trên UI | Endpoint mặc định | Xác thực & Headers trình duyệt bắt buộc | Hỗ trợ Multimodal VQA (`Ortho 2×2 PNG`) |
|---|---|---|---|---|
| `mock-deterministic` | `Offline Deterministic (No Key)` | *(Nội bộ trình duyệt, `0` mạng)* | Không cần API Key; chạy cả khi mất mạng (`Offline PWA`) | Sensor VQA 5 cổng (`VQA_01..VQA_05`) trong RAM |
| `gemini` | `Google Gemini (BYOK)` | `https://generativelanguage.googleapis.com/v1beta/models/{model}:generateContent` *(mặc định `gemini-2.5-pro` / `gemini-2.5-flash`)* | **`x-goog-api-key: <key>`** (**CẤM gắn `?key=` lên URL query!**); làm sạch `model` (`encodeURIComponent`, chặn `/`, `?`, `#`); hỗ trợ `systemInstruction` & `generationConfig.temperature`; bỏ qua phần tử `thought: true` | `parts: [{ text }, { inline_data: { mime_type: "image/png", data: b64 } }]` |
| `openai` | `OpenAI (BYOK)` | `https://api.openai.com/v1/chat/completions` *(mặc định `gpt-4.1` / `gpt-4o`)* | `Authorization: Bearer <key>`; hỗ trợ cả `message.content` dạng chuỗi lẫn mảng content-parts `[{ type: "text", text }]` | `content: [{ type: "text" }, { type: "image_url", image_url: { url: "data:image/png;base64,..." } }]` |
| `anthropic` | `Anthropic Claude (BYOK)` | `https://api.anthropic.com/v1/messages` *(mặc định `claude-sonnet-4-5`)* | `x-api-key: <key>`, `anthropic-version: 2023-06-01`, **`anthropic-dangerous-direct-browser-access: true`** *(bắt buộc cho CORS trực tiếp từ trình duyệt!)*; thân JSON bắt buộc có `max_tokens: 4096` và trường `system` ở mức gốc (không dùng `role: "system"`); chỉ ghép các khối `block.type === "text"` (bỏ qua khối `thinking`) | `content: [{ type: "image", source: { type: "base64", media_type: "image/png", data: b64 } }, { type: "text" }]` |
| `openrouter` | `OpenRouter (BYOK)` | `https://openrouter.ai/api/v1/chat/completions` *(tự nhập model ID)* | `Authorization: Bearer <key>`, `X-Title: TubeCAD Web Lite` (hỗ trợ cả `message.content` dạng chuỗi lẫn mảng) | Chuẩn OpenAI `image_url` data URI |
| `ollama` | `Local Ollama / LM Studio / vLLM` | `http://127.0.0.1:11434/v1/chat/completions` *(mặc định `qwen2.5-coder:14b`)* | Không bắt buộc API Key (tùy chọn `Bearer` nếu người dùng tự đặt) | Tùy chọn bật/tắt `Vision` (tắt mặc định cho model chỉ-text như `qwen2.5-coder`, chỉ chạy Sensor VQA 5 cổng) |

#### Kỷ luật Mạng, Hủy Tức Thì, Retry & Chẩn Đoán CORS `Ollama`:
1. **Hủy tức thì (`AbortController`):** Mọi yêu cầu `fetch()` nhận `signal: AbortSignal` gắn trực tiếp vào nút **`[✕ Cancel]`** và phím **`Esc`** trong hộp `Ctrl+K`. Khi hủy, `fetch()` ngắt ngay lập tức, không phát sinh bước `stage_or_commit` mồ côi nhờ bộ đếm thế hệ phiên `queryGeneration`.
2. **Thử lại có chặn trên (`Bounded Exponential Backoff`):** Chỉ thử lại tối đa `3` lần cho HTTP `429` (Rate Limit) và `503` (Service Unavailable), ưu tiên đọc header `Retry-After` (hỗ trợ cả số giây lẫn chuẩn HTTP-date, giới hạn `<= 15s`) hoặc `0.4s * 2^attempt + jitter`, hỗ trợ ngắt chờ tức thì qua `AbortSignal`. Không thử lại cho `400`/`401`/`403`/`404`.
3. **Hướng dẫn khắc phục CORS & Private Network Access cho `Ollama` / `LM Studio`:**
   - Khi `fetch()` tới `127.0.0.1` / `localhost` ném `TypeError` (do trình duyệt chặn CORS hoặc chặn Mixed Content từ trang `https://` gọi `http://127.0.0.1`), UI không hiển thị lỗi chung chung mà bật thẻ hướng dẫn có nút sao chép nhanh:
     - Lệnh Windows PowerShell: `$env:OLLAMA_ORIGINS="http://127.0.0.1:*,http://localhost:*,<currentOrigin>"; ollama serve`
     - Cảnh báo rõ nếu đang mở qua `https://` trên Chrome: cần chạy Web Lite ở `http://127.0.0.1` hoặc cấp quyền Private Network Access / TLS ngược nội bộ cho Ollama.
4. **Kiểm tra an toàn URL tùy chỉnh (`Custom Base URL Guard`):**
   - Với 4 nhà cung cấp đám mây (`gemini`, `openai`, `anthropic`, `openrouter`): **chỉ cho phép `https:`** (cho phép riêng `http:` tới loopback `127.0.0.1` / `localhost` / `[::1]` để phục vụ proxy cục bộ và kiểm thử E2E loopback; **cấm tuyệt đối truyền khóa đám mây qua `http:` ngoài loopback**!).
   - Với `ollama` (máy chủ cục bộ / nhà xưởng): cho phép `https:`, loopback `http:` và dải LAN nội bộ RFC-1918 (`10.*`, `172.16–31.*`, `192.168.*`, hiện cảnh báo rõ nếu đính kèm API Key qua `http:` không mã hóa).
   - Chặn tuyệt đối `javascript:`, `file:`, `data:`, `blob:` và URL chứa thông tin đăng nhập nhúng (`user:pass@host`).

---

### 4.2. Kho Lưu Khóa `ByokKeyVault.ts` (`WebCrypto` Thuần Trình Duyệt — Quyền Riêng Tư Tối Đa)

| Chế độ lưu khóa | Cơ chế kỹ thuật | Khi nào dùng & Bảo đảm an toàn |
|---|---|---|
| **Mặc định: `Session-Only (Tab Ephemeral)`** | Lưu trong `window.sessionStorage` (`tubecad.byok.session.v1`); **`0` ghi xuống `localStorage` hay đĩa cứng**. | Tự động xóa sạch hoàn toàn khi đóng tab/trình duyệt; hoạt động cả ở môi trường không phải Secure Context (`http://<LAN-IP>`). |
| **Tùy chọn 1 (Khuyến nghị nếu muốn nhớ): `Encrypted Vault (Passphrase)`** | Người dùng đặt mật khẩu kho cục bộ $\rightarrow$ `crypto.subtle.deriveKey` (**`PBKDF2` + `SHA-256` + `210,000` vòng + `16-byte` random salt**) sinh khóa `AES-GCM 256-bit` (`extractable: false`) $\rightarrow$ mã hóa JSON khóa kèm `12-byte` random IV lưu vào `localStorage` (`tubecad.byok.vault.v1`). Mật khẩu không bao giờ được lưu; sau khi mở khóa, bản rõ chỉ tồn tại trong RAM/`sessionStorage` của tab. | Chống đọc trộm ngay cả khi bị trích xuất thư mục hồ sơ trình duyệt ngoại tuyến; **`0` chuỗi khóa thô xuất hiện trong `localStorage`**. *(Yêu cầu Secure Context `crypto.subtle`.)* |
| **Tùy chọn 2 (Tiện lợi 1-click máy cá nhân): `Device-Bound Key (IndexedDB)`** | Sinh khóa `AES-GCM 256-bit` với **`extractable: false`** lưu dạng `CryptoKey` trong `IndexedDB` (`tubecad-byok-keystore`, JavaScript không thể xuất raw key bytes!) để mã hóa ciphertext lưu ở `localStorage` kèm IV ngẫu nhiên `12-byte`. | Hiển thị rõ chú thích minh bạch: bảo vệ khỏi đọc lướt `localStorage`/DevTools trên máy cá nhân; khuyến nghị dùng Chế độ Passphrase cho máy dùng chung. *(Yêu cầu Secure Context `crypto.subtle`.)* |

#### Năm bất biến chống rò rỉ khóa & tương thích ngữ cảnh (`Zero-Leakage & SecureContext Contract`):
1. `redactApiKey(text, activeKeys)` bắt buộc chạy trước khi hiển thị bất kỳ chuỗi lỗi HTTP/chẩn đoán nào lên UI (thay thế mọi xuất hiện của khóa bằng `***REDACTED***`).
2. `window.__TUBECAD__` chỉ phơi trạng thái cấu hình công khai (`providerKind`, `modelId`, `hasApiKey: boolean`, `storageMode`) — **tuyệt đối không phơi trường `apiKey` thô**!
3. `.tcproj v3`, `OPFS` autosave và mọi tệp xuất `STEP`/`DXF`/`YBC` **không bao giờ chứa bất kỳ dữ liệu nào của `ByokKeyVault`**.
4. Nút **`🗑 Forget Key`** xóa sạch khóa theo thao tác tường minh của người dùng (ghi đè trạng thái rỗng / xóa mục lưu trình duyệt), không bao giờ xóa tệp dự án CAD.
5. **Rào chắn Secure Context (`isWebCryptoAvailable()`):** Khi mở Web Lite qua `http://<LAN-IP>` (`window.isSecureContext === false`, `crypto.subtle === undefined`), `ByokKeyVault` không bao giờ ném `TypeError` mà tự động khóa gọn về `Session-Only` và tắt 2 chế độ WebCrypto kèm chú thích rõ *"Yêu cầu HTTPS hoặc `127.0.0.1`/`localhost` để mã hóa AES-GCM"*.

---

## 5. Vòng Lặp Tự Sửa Lỗi Đóng Kín, `PromptBuilder` & Giao Diện 5 Vùng (`Ctrl+K` + `L0..L3`)

### 5.1. Hợp Đồng `PromptBuilder.ts` & Nén Ngữ Cảnh Theo Ngân Sách Token

- **Đối xứng `100%` với [prompt_builder.py](../../tools/tubecad-ai-sidecar/tubecad_sidecar/prompt_builder.py):**
  - Giữ nguyên trọn vẹn nội dung `TUBESCRIPT_SYSTEM_PROMPT` (quy ước khung tọa độ 2D cục bộ `(u,v)` vs 3D thế giới `(X,Y,Z)`, bảng API 35 phương thức, quy tắc handle `"B*.F*"` / `"B*.E*"`, và **5 luật DFM xưởng bắt buộc**).
  - Giữ nguyên `EXEMPLARS_BY_DOMAIN` (`L1..L4`) với thuật toán chọn `selectFewShotExemplars()` tự động bám theo ngữ cảnh cảnh hiện tại (có `brepWingedGraph` $\rightarrow$ kèm `L3`; có `scanLoaded` $\rightarrow$ kèm `L2`; nhắc tới `tube/ống/roll/cage/notch/ngàm/gusset` $\rightarrow$ kèm `L4`; rỗng $\rightarrow$ kèm `L1`).
  - Giữ nguyên `FORBIDDEN_LEAK_KEYS` (`9` khóa) + `sanitizeTaskSpecForLlm()` + `assertZeroGroundTruthLeakage()` cho phép chạy kiểm toán chống rò đáp án trong `W3-T1`.
  - Chuyển nguyên vẹn **`probeScanHeightGrid()`**: khi `snapshot.globalAndScan.scanLoaded === true`, bắn `3×3` cặp tia hai chiều `(-Z/+Z)` qua `router.call('scan.query_analytic', { query: 'raycast', ... })` (`< 2 ms` tổng trong Wasm) để phơi bày chính xác cao độ bề mặt & mặt gầm vòm (`zSurfaceMm`, `zUndersideMm`) vào `snapshot.analyticObservations.autoScanElevationGrid`.
- **Chiến lược nén ngữ cảnh thông minh (`Context Budget Guard`):**
  - Dùng `detailLevel: 'Standard'` cho `workspace.capture_snapshot` (bù `centerOfMassMm` từ `parametricDag.activeBodies[*].comMm`, giữ đủ `100%` thuộc tính mặt/cạnh cần thiết mà tiết kiệm `~25%` token so với `Full`).
  - Khi cảnh có nhiều chi tiết (`> 120` mặt/cạnh tổng hợp), sắp xếp ưu tiên giữ trọn `100%` các thực thể chứa `focusHandles` / `activeUserSelection` trước, sau đó cắt gọn cạnh nhỏ lặp trên các thân phụ để tổng ngữ cảnh JSON nằm trong trần cấu hình (`maxContextChars = 24,000` mặc định, có thể tăng lên `64,000` cho `Gemini 2.5 Pro` / `Claude` / `GPT-4.1`).

### 5.2. Động Cơ Tự Sửa Lỗi 2 Pha (`BrowserCopilotOrchestrator.ts`)

1. **Vòng lặp `round = 1 .. maxRepairRounds` (mặc định `3`, cấu hình `1..3`):**
   - **Giai đoạn A (Sinh & Biên dịch AST):** Gọi `provider.generateCandidates(cleanSpec, enrichedSnapshot, nCandidates, repairFeedback, abortSignal)` $\rightarrow$ tách khối code `extractCodeBlock()` $\rightarrow$ biên dịch từng ứng viên bằng `compileTubeScript()` (`0` `eval`). Nếu toàn bộ ứng viên lỗi cú pháp/bảo mật $\rightarrow$ ghi `ERR_TUBESCRIPT_COMPILE` / `ERR_TUBESCRIPT_SECURITY` + `failedTubeScript` vào `repairFeedback` và qua vòng kế.
   - **Giai đoạn B (Pha 1 — `VerifierLoop` C++ thực trong Wasm / Local-WS):** Gọi `router.call('sandbox.verify_candidate', { transaction, verifyOptions: { ...opts, includeOrthoPngBase64: singlePassVisual, includeHlrSvg: singlePassVisual, visualSensorsOnlyOnPha1Pass: true, orthoImageSizePx } })`. Khi `nCandidates === 1` (`singlePassVisual = wantVisual`), nhờ `visualSensorsOnlyOnPha1Pass: true`, ứng viên trượt DFM/SolveSpace ở Pha 1 sẽ **bỏ qua hoàn toàn bước render ảnh** (`< 50 ms`), còn ứng viên đạt Pha 1 hoàn tất cả Pha 1 lẫn render ảnh Pha 2 chỉ trong **đúng `1` bản sao `forkForSinglePreview()`**! Khi `nCandidates > 1`, xếp hạng chặt theo khóa **`(rep.pha1Passed ? 1 : 0, rep.rewardTotal)`** giảm dần rồi mới gọi render ảnh thuần RAM cho duy nhất ứng viên đứng đầu!
   - Nếu ứng viên tốt nhất có `!rep.pha1Passed`: gói toàn bộ `diagnostics`, `dfmSummary`, `rewardTotal` và `failedTubeScript` thành `repairFeedback` rồi sang vòng `round + 1`.
   - **Giai đoạn C (Pha 2 — `CADCodeVerify` Visual QA 2 tầng):**
     - *Tầng cảm biến tất định (luôn chạy khi `wantVisual == true`, `0` token, `< 1 ms`):* `evaluateSensorVqaInMemory()` kiểm tra 5 cổng (`VQA_01` giải mã header `\x89PNG` + `IHDR` `width >= 256, height >= 256` từ `orthoPngBase64`; `VQA_02` `hlrVisibleSegmentCount > 0`; `VQA_03` `geometryValid && totalVolumeMm3 > 1`; `VQA_04` `hlrHiddenSegmentCount > 0` nếu yêu cầu đường khuất; `VQA_05` kiểm tra `placedSomHandles` khi có `focusHandles`).
     - *Tầng thị giác VLM (khi người dùng bật `Multimodal VLM QA` trên nhà cung cấp hỗ trợ ảnh):* gửi `orthoPngBase64` `1024×1024` + `buildVqaPrompt()` sang nhà cung cấp BYOK và phân tích phản hồi JSON `{ passed, questions, feedback }` (đồng bộ hoàn toàn với `_parse_vqa_llm_verdict` trong `providers.py:44-73`).
     - Nếu VQA trượt: ghi `ERR_VISUAL_QA_MISMATCH` + `feedback` + `failedTubeScript` vào `repairFeedback` và lặp vòng kế!
2. **Dựng `3D Ghost Preview` an toàn & quy trình `Accept / Tune in Card / Reject` nguyên tử (`CopilotController.ts`):**
   - Khi có ứng viên hợp lệ (`pha1Passed === true` & `vqa.passed === true`), gọi **trực tiếp** `router.call('workspace.stage_or_commit', { stageMode: 'GhostPreview', returnSceneTcms: true, includeStlLod: false, transaction: bestTx, verifyOptions })` (**tuyệt đối không đi qua `callConflatedDrag('card-ghost-preview')`** để không bao giờ bị nuốt khung do thao tác chuột!).
   - Nạp gói `TCMS v1` mang mục `"GPRE"` vào `WorkspaceStore` (tự động hiển thị khối Ghost bán trong suốt trên `Three.js` mà **không thay đổi `stateHash` đã commit và không đẩy vào ngăn xếp Undo**!).
   - Lưu `ActiveCopilotGhostState` gồm `{ intentSummary, tubeScript, resolvedTransaction, verifyReport, vqaResult, orthoPngBase64, iterationsUsed, providerId, modelId }`.
   - **Thứ tự nguyên tử cho `[✎ Tune in Card]` (chống tranh chấp với `dismissGhostOnUserAction`):** (1) đọc `prop = store.activeCopilotGhost.value` và xóa ngay `store.activeCopilotGhost.value = null` **trước** khi mở thẻ lệnh; (2) gọi `store.commitTransaction(prop.resolvedTransaction, false)` (`CommitUndoable` $\rightarrow$ `1` bước `Ctrl+Z`, tự đồng bộ `refreshSnapshotOnly()`); (3) lấy `targetId = res.result?.createdFeatureIds?.at(-1)` và gọi `openEditFeatureCard(store, targetId)` để mở `FloatingCommandCard` ở chế độ `Edit` mà không kích hoạt nhầm `clearGhostPreview()`!
   - Nếu hết `3` vòng vẫn thất bại: **tuyệt đối không thay đổi workspace**, hiển thị tóm tắt chẩn đoán vòng cuối kèm nút `View Failed TubeScript` để kỹ sư chỉnh lại lời nhắc.

### 5.3. Giao Diện Phi Xâm Lấn 5 Vùng (Đồng Nhất Ngữ Nghĩa Với `Desktop Pro`, `0` Draw Call Lúc Nghỉ & 2 Bảng Màu `Photo Booth` / `Dark Sky`)

1. **Khởi động mặc định `L0 Off` (`Zero-Overhead Startup & W2-T6 0 Idle Draw Calls`):**
   - Khi mở ứng dụng, `copilotLevel = 'L0_Offline'`: `0` lời gọi mạng, `0` tải ảnh `Ortho`; mọi overlay Co-Pilot là HTML/CSS thuần (`copilot.css`), `0` vòng lặp `requestAnimationFrame` chạm vào `ThreeSceneManager.requestRender()`, giữ nguyên bất biến **`0` draw call lúc nghỉ** của cổng `W2-T6`.
2. **Dải chế độ `CopilotModeStrip` nhúng bền vững tại thanh trạng thái đáy Vùng 5 (`ParametricTimelineBar`):**
   - Refactor `promptRow` trong [ParametricTimelineBar.ts](../../apps/web-lite/src/ui/ParametricTimelineBar.ts#L207-L217) sang cấu trúc cố định `[promptTextSpan | copilotModeStripSlot | stateHashSpan]` (chỉ cập nhật `.textContent`, **bỏ `promptRow.innerHTML = ''`** để không bao giờ phá hủy DOM/listener của `CopilotModeStrip` khi `stateHash` đổi!).
   - Gồm 4 nút gọn `L0 Off` | `L1 Assist` | `L2 Ghost` | `L3 Agent` + nút `✦ Ctrl+K` + viên thuốc gợi ý `L1 Silent Assist` ẩn mặc định.
   - **`L1 Silent Assist` (`0` mạng, `0` API Key):** Sau mỗi `CommitUndoable` (khi ở mức `>= L1`), kiểm tra `snapshot.structuredDiagnostics` & `lastVerifyReport`: nếu phát hiện Sketch xung đột ràng buộc (`ERR_SOLVESPACE_CONFLICT`), hiện nút cam **`⚡ Fix Sketch Conflict [1-Click]`** (gửi `PatchSketchOp(RemoveConstraint)` có thể `Ctrl+Z`); nếu phát hiện cảnh báo DFM (`DFM_*`), hiện nhãn cảnh báo gọn click để mở hộp DFM Audit.
   - **`L2 Contextual Ghost` (`0` mạng, `0` API Key):** Tương đương `SpatialCopilotController::proposeContextualAutoComplete()` — nếu có `Sketch` kín chưa dùng (`consumed === false`), đề xuất Ghost `Extrude 10 mm`; hoặc nếu có `>= 2` ống chưa cắt ngàm, đề xuất Ghost `Auto-Notch All (Laser ID)`!
3. **Bảng `CopilotCtrlKPalette` (Góc trên giữa Viewport, `z-index: 75`, hỗ trợ cả `Photo Booth` & `Dark Sky`):**
   - **Hàng đầu:** Tiêu đề `✦ Spatial AI Co-Pilot (Ctrl+K)` · Chip ngữ cảnh trực tiếp (ví dụ `Selected: B1.F2 · STL Active · 1 Bodies · 0 Tubes`) · Chọn nhanh Provider (`Offline Demo | Gemini | OpenAI | Claude | OpenRouter | Ollama`) · Nút `⚙ Key & Options` (mở/đóng ngăn cấu hình BYOK ngay trong palette) · Nút `✕`.
   - **Ngăn cấu hình BYOK gọn (ẩn mặc định khi đã có khóa hoặc đang ở `Offline Demo`):** Model ID, Base URL (hiện cho `Ollama`/`OpenRouter`/`Custom`), ô nhập API Key kiểu `password` kèm nút ẩn/hiện, chọn chế độ lưu (`Session-Only [Mặc định]` | `Encrypted Vault (Passphrase)` | `Device-Bound IndexedDB` — tự khóa về `Session-Only` kèm chú thích nếu `!isWebCryptoAvailable()`) + nút `🗑 Forget Key`, công tắc `Visual QA (2×2 Ortho SoM + HLR)` và `Best-of-2`.
   - **Hàng nhập lệnh:** Ô nhập câu lệnh tự nhiên (`Enter` để chạy, gọi `ev.stopPropagation()` để không bao giờ rò xuống `FloatingCommandCard.commit()`) + nút **`Generate Ghost`** (đổi thành **`✕ Cancel`** màu đỏ khi đang chạy).
   - **3 chip mẫu nhanh:** `+ Bolted Flange 10mm` · `+ Slotted Bracket` · `+ Roll Cage ID Notch`.
   - **Dải tiến độ vòng lặp trực tiếp (`Live Loop Trace`):** Hiển thị rõ trạng thái từng vòng (`Round 1/3: Generating -> C++ VerifierLoop R=-10.0 [DFM_LASER_INNER_GOUGE] -> Round 2/3: Self-Repairing -> R=10.0 ✓ -> VQA 5/5 ✓`), kèm nút thu gọn xem mã **`TubeScript`** và ảnh **`CpuOrthoIdShader 2×2 PNG`** trực tiếp trong thẻ!
4. **Dải xác nhận nổi `CopilotGhostBanner` (Góc dưới giữa Viewport, `z-index: 72`):**
   - Hiển thị: `✦ Ghost: <Intent>` · Huy hiệu `✓ DFM Verified (R=10.0)` (xanh lá) hoặc `⚠ DFM Check (R=...)` (hổ phách, di chuột xem đủ chẩn đoán) · `[🔍 Code / Ortho]` · **`[✓ Accept (Tab)]`** · **`[✎ Tune in Card]`** *(hiện khi `resolvedTransaction` có `CreateFeatureOp`)* · **`[✕ Reject (Esc)]`**.
5. **Thứ Tự Ưu Tiên Phím Tắt Không Xung Đột (`AppShell5Zone.ts`):**
   - **`Ctrl+K` / `Cmd+K`:** Luôn chặn mặc định trình duyệt (`ev.preventDefault()`) trước nhánh `if (inInput)`, chuyển mức lên `L3` và mở/tập trung con trỏ vào `CopilotCtrlKPalette`.
   - **`Tab`:** Chỉ bắt phím (`ev.preventDefault()`) khi `activeCopilotGhost !== null && !inInput && !copilotPalette.isOpen && !modal.isOpen` (bảo toàn phím `Tab` điều hướng biểu mẫu trong palette/modal!) để chấp nhận Ghost (`Accept -> CommitUndoable` thành đúng `1` bước Undo).
   - **`Escape` (đúng thứ tự ưu tiên `z-index` 5 tầng):**
     1. Nếu `ShortcutSearchModal` đang mở (`z-index: 100`) $\rightarrow$ đóng modal trước.
     2. Nếu `CopilotCtrlKPalette` đang mở (`z-index: 75`): đang chạy $\rightarrow$ hủy `AbortController` trước; đang nghỉ $\rightarrow$ đóng palette.
     3. Nếu `activeCopilotGhost !== null` (`z-index: 72`) $\rightarrow$ từ chối Ghost (`clearStagedGhost: true`).
     4. Nếu `FloatingCommandCard` đang mở $\rightarrow$ hủy thẻ lệnh.
     5. Các nhánh hiện hữu (`QuickNotch` / `SketchEdit2D` / bỏ chọn).
   - **Chống đè `GPRE` & Đồng bộ hóa trạng thái (`dismissGhostOnUserAction`):** Khi kỹ sư chủ động mở `FloatingCommandCard` thủ công, vào `SketchEdit2D`, hoặc thực thi `undo()` / `redo()` / `loadProjectJson()` / `handoffTo()`, tự động hủy `activeCopilotGhost` đang treo để không bao giờ chồng chéo lớp Ghost hay còn nút `Accept` cũ sau khi workspace thay đổi.

---

## 6. Bộ Tiêu Chí Nghiệm Thu Tự Động Đa Tầng (`W3-T0` $\rightarrow$ `W3-T6` — Positive & Negative Controls)

Chặng `Web-P3` chỉ được coi là hoàn tất khi toàn bộ **7 cổng tự động** dưới đây đạt **`100% PASS`** và lưu đủ nhật ký bằng chứng tại `debug_output/web-p3/`:

### `W3-T0`: Cổng Hạt Nhân Đệm `WebP3AiSensorBridgeTest` (`CTest #91` + Đối Xứng `Wasm <-> x64`)
- **Positive Controls:**
  1. `sandbox.verify_candidate` với `verifyOptions: { includeOrthoPngBase64: true, includeHlrSvg: true, orthoImageSizePx: 1024 }` trên **cả** tấm bích có 4 lỗ M10 (nhánh exact `HLRBRep_Algo`) **lẫn** cặp ống khung Roll Cage có ngàm Laser ID (nhánh `useFastPolyHlr` + `BRepMesh_IncrementalMesh` đơn luồng trên `wasm32`) trả về **`0` ghi đĩa**, `pha1Passed == true`, `rewardTotal == 10.0`, `orthoPngBase64` giải mã đúng header `\x89PNG` `1024×1024` có `> 10,000` pixel phi-nền + `placedSomHandles` không rỗng, và `hlrSvgContent` chứa `<svg` với `hlrVisibleSegmentCount > 0` (cùng `hlrHiddenSegmentCount > 0` trên tấm có lỗ); khớp đối xứng giữa `tubecad_kernel.wasm` và `tubecad_worker.exe` x64 (`volRelErr <= 1e-6`, `stateHash` không đổi sau khi kiểm tra ứng viên!).
  2. **Kiểm chứng tối ưu hiệu năng `visualSensorsOnlyOnPha1Pass`:** Truyền ứng viên có B-Rep hợp lệ (`geometryValid == true`) nhưng vi phạm DFM (`OuterDiameter` notch $\rightarrow$ `pha1Passed == false`) với `includeOrthoPngBase64: true, includeHlrSvg: true` (mặc định `visualSensorsOnlyOnPha1Pass: true`) $\rightarrow$ xác nhận bỏ qua sạch bước dựng ảnh (`orthoPngBase64` & `hlrSvgContent` vắng mặt); đặt `visualSensorsOnlyOnPha1Pass: false` $\rightarrow$ trả đầy đủ ảnh phục vụ chẩn đoán!
  3. `workspace.capture_snapshot` truyền `activeUserSelection: [{ handle: "B1.F2", category: "SolidFace", pickedPointWorld: [0,0,8] }]` và `includeHlrSvg: true`: `globalAndScan.activeUserSelection` lưu đúng phần tử đã gửi, `visualSensors.hlrHiddenLineSvgContent` có `visibleSegmentCount > 0`.
  4. Gọi `workspace.stage_or_commit(stageMode: "GhostPreview")` rồi gọi `workspace.tessellate_scene({ includeGhostPreview: false, clearStagedGhost: true })`: một lệnh gọi kế tiếp `workspace.tessellate_scene({})` (mặc định `includeGhostPreview: true`) bắt buộc trả về `(flags & TcmsFlags.HasGhost) === 0` (chứng minh `m_stagedPreview` đã bị hủy hoàn toàn!).
- **Negative Controls:**
  1. Truyền `verifyOptions.visualOutputDir = "C:/Temp/escape"` hoặc `hlrHiddenLineSvgPath = "/etc/passwd"` trên cả `wasm32` lẫn `web-ws` tiếp tục bị chặn cứng với mã lỗi **`ERR_WS_HOST_FS_DISABLED`**.
  2. Gọi `sandbox.verify_candidate` có `includeOrthoPngBase64: true, includeHlrSvg: true` trên ứng viên hỏng hình học (`Fillet R500` hoặc `B99.E99`): không sập Worker, trả `geometryValid == false, rewardTotal == -10.0`, bỏ qua sạch bước dựng ảnh.

### `W3-T1`: `Vitest` — Trình Biên Dịch `TubeScript` TypeScript (`40/40 Track B2 Parity` + `P1..P7` + Bảo Mật AST + Chống Rò Đáp Án)
- **Positive Controls:**
  1. **Đối xứng `40/40` bài `Track B2`:** So sánh đối chiếu cấu trúc `CadTransactionJson` sinh ra từ `compileTubeScript()` TypeScript với chuẩn Python `tubescript_compiler.py` trên **toàn bộ `41` kịch bản tĩnh (`32` `canonical_tubescript` + `9` `setup_tubescript` của `L1_01..L4_10`) cùng `10` kịch bản chỉnh sửa theo handle `L3` (`fillet`, `shell`, `cut_extrude` trên `SolidFace`, `chamfer` bất đối xứng, `offset_face`, `revolve`, `loft`, `sweep`, `rib`, `hole_wizard`) phủ đủ `40/40` bài**, đồng thời thực thi trực tiếp đại diện cả 4 tầng (`L1`, `L2 UpToStl`, `L3 TopoRef Fillet+Shell`, `L4 RollCage Laser ID Notch + Gusset`) trên **`tubecad_kernel.wasm` thật**, xác nhận `pha1Passed === true`, `rewardTotal === 10.0`, và sai số thể tích so với `golden_references.json` **`<= 1e-4`**.
  2. **Kiểm chứng 7 nhóm ngữ nghĩa Python $\leftrightarrow$ JS (`P1..P7`) & `parseQuantity`:** Kiểm thử `if []:` (`false`), `-7 // 2 === -4`, `-7 % 2 === 1`, `(1, 2) == (1, 2)`, `'B1' in 'B1.F2'`, `'origin' in {'origin': (0,0,0)}`, `[1, 2] + [3] === [1, 2, 3]`, `[0] * 3 === [0, 0, 0]`, `pts[-1]`, `pts[::-1]`, docstring ba nháy `"""..."""`, số khoa học `1e-3`, `1_000`, nối dòng `\`, tuple 1 phần tử `(10,)`, cô lập biến `ListComp` không ghi đè biến ngoài, đổi kiểu `sk` sau `with ws.sketch(...) as sk:`, và đơn vị `"(1 + 0.5) in" === 38.1`, `"48.3 / 2 + 1.5 mm" === 25.65`, `"pi / 4 rad" === 45.0`.
  3. **Kiểm toán `PromptBuilder` Zero-Leakage:** `sanitizeTaskSpecForLlm` bóc sạch `9/9` khóa cấm; `buildSystemPrompt` đủ `5` luật DFM & từ khóa API; `0` mã bài `L1_01..L4_10` xuất hiện trong `PromptBuilder.ts`.
- **Negative Controls (Tất cả bắt buộc ném `TubeScriptSecurityError` / `TubeScriptCompileError` mà không thực thi):**
  - `import os`, `from sys import exit`, `__import__('os')`, `().__class__.__bases__`, `eval('1+1')`, `x.__proto__`, `x.constructor`, `ws._alloc_sym()`, `ws.to_transaction()`, `ws.sketch('XY')` ngoài `with`, `for i in range(100000):`, `range(0, 10, 0)`, `10 ** 5000`, `'A' * 5000`, `while True:`, `def f():`, `lambda x: x`, `f"{x}"`, `rf"{x}"`, nút AST `> 4096`, `ws.extrude(sk, depth=True)` (từ chối `bool`), `[1] + "a"` (cấm nối khác kiểu), `ws.extrude()` thiếu đối số, và script rỗng (`ERR_TUBESCRIPT_EMPTY`).

### `W3-T2`: `Vitest` — Kho Khóa `ByokKeyVault` WebCrypto & 6 Adapter Nhà Cung Cấp (`Retry` / `Abort` / `Redaction` / `URL Guard`)
- **Positive Controls:**
  1. Chế độ mặc định `Session-Only` chỉ ghi `sessionStorage`, `localStorage` hoàn toàn trống (`length === 0`); khi mô phỏng `crypto.subtle === undefined` (`!isWebCryptoAvailable()`), không ném lỗi và khóa sạch về `Session-Only`.
  2. Chế độ `Encrypted Vault (Passphrase)` dùng `WebCrypto PBKDF2 (210,000) + AES-GCM-256` thật: chuỗi khóa gốc `sk-test-secret-999` **không xuất hiện dưới bất kỳ dạng nào trong `localStorage`**, giải mã đúng với mật khẩu đúng, từ chối sạch với mật khẩu sai.
  3. Kiểm chứng dây chuyền giao thức HTTP thật (máy chủ loopback cục bộ `node:http`):
     - **Gemini:** Có header `x-goog-api-key`, **`0` chuỗi khóa trên URL query**, lọc sạch `modelId`, bỏ qua phần tử `thought: true`, gửi đúng `inline_data` `image/png` khi VQA.
     - **OpenAI / OpenRouter / Ollama:** Gửi đúng `Authorization: Bearer` (bỏ header khi Ollama để trống khóa), đọc được cả `message.content` chuỗi lẫn mảng content-parts, đúng `image_url` data URI khi VQA, thử lại thành công sau `429` có `Retry-After` (số giây & HTTP-date) và `503`.
     - **Anthropic:** Gửi đủ `x-api-key`, `anthropic-version: 2023-06-01`, **`anthropic-dangerous-direct-browser-access: true`**, bỏ qua khối `thinking`, đúng khối ảnh `source.base64` khi VQA.
- **Negative Controls:**
  1. `AbortSignal` hủy tức thì yêu cầu đang chờ trả lỗi `AbortError` sạch.
  2. Máy chủ trả lỗi HTTP `401`/`500` có nhại lại chuỗi API Key $\rightarrow$ bộ lọc `redactApiKey()` thay sạch bằng `***REDACTED***`.
  3. Từ chối URL độc hại (`javascript:alert(1)`, `file:///etc/passwd`, `https://user:pass@evil.example`), từ chối truyền khóa đám mây (`openai`/`gemini`/`anthropic`) qua `http://` ngoài loopback, và chặn ký tự `/?#` tiêm vào `Gemini modelId`.

### `W3-T3`: `Vitest` — Vòng Lặp Tự Sửa Lỗi Đóng Kín & `Best-of-N` Trên Hạt Nhân `tubecad_kernel.wasm` Thật
- **Positive Controls:**
  1. **Tự sửa lỗi DFM Roll Cage (`<= 3` vòng):** Vòng 1 nhà cung cấp giả lập sinh ống uốn sai `MinClamp` (`-90 mm`) + ngàm `mode='OuterDiameter'` $\rightarrow$ `VerifierLoop` Wasm trả `pha1Passed == false` (`bentTubeViolationCount >= 1`, `maxLaserInnerPenetrationMm > 0`, bỏ qua render ảnh ở Vòng 1 nhờ `visualSensorsOnlyOnPha1Pass`) $\rightarrow$ Vòng 2 nhận `repairFeedback` (kèm `failedTubeScript` + chẩn đoán C++), tự sửa sang chân ống đủ kẹp + `mode='InnerDiameter'` $\rightarrow$ Wasm đạt **`R_total === 10.0`**, `maxLaserInnerPenetrationMm === 0.000 mm`, kết xuất `1024×1024` Ortho PNG + TKHLR SVG trong RAM $\rightarrow$ Pha 2 `VQA_01..VQA_05` PASS (`iterationsUsed === 2 <= 3`)!
  2. **`Best-of-2`:** Ứng viên #1 sai DFM (`R < 6.0`), Ứng viên #2 đạt `R_total === 10.0` $\rightarrow$ Orchestrator chọn chuẩn xác Ứng viên #2.
  3. **Scan-Referenced `UpToStl` + `probeScanHeightGrid`:** Nạp STL lượn sóng vào Wasm $\rightarrow$ `probeScanHeightGrid` lấy đủ điểm cao độ `3×3` $\rightarrow$ AI dựng `DatumPlane` + `Extrude UpToStl(weld_gap=1.5)` + `HoleWizard M8` đạt `stlCollisionCount === 0`, `wrenchCollisionCount === 0`, `R_total === 10.0`.
- **Negative Controls:**
  1. **Cạn `3` vòng sửa lỗi (`3-Round Exhaustion`):** Nhà cung cấp trả mã lỗi cú pháp / hình học hỏng cả 3 vòng $\rightarrow$ Orchestrator dừng sạch sau `iterationsUsed === 3` với `passed === false`, **`stateHash` workspace gốc bất biến `100%`**, không sập Worker.

### `W3-T4`: `Playwright E2E` Trên `Chrome 158` (D3D11) — Toàn Chuỗi `Ctrl+K` BYOK Loopback, `Tab / Tune / Esc` & `0` Gọi Máy Chủ Trung Gian
- **Chốt chặn Mạng Toàn Phiên (`Zero-Proxy Network Guard`):** Gắn `page.on('request')` xác nhận **`100%` mọi yêu cầu mạng chỉ đi tới `127.0.0.1:4173` (Web Lite) và máy chủ giả lập BYOK loopback `127.0.0.1:<mockPort>` — tuyệt đối `0` cuộc gọi tới bất kỳ tên miền ngoài hay backend trung gian nào!**
- **Kịch bản 1 (OpenAI/Ollama Loopback Tự Sửa Lỗi `2` Vòng $\rightarrow$ Ghost 3D $\rightarrow$ `[Tab]` Accept $\rightarrow$ `Ctrl+Z` Undo):**
  - Nhấn `Ctrl+K` $\rightarrow$ chọn `OpenAI` trỏ về loopback mock $\rightarrow$ nhập yêu cầu tạo bản mã $\rightarrow$ Vòng 1 mock cố tình trả tay cầm sai `B99.E99` $\rightarrow$ Vòng 2 mock nhận chẩn đoán `ERR_UNKNOWN_TOPO_HANDLE` từ Wasm và trả `TubeScript` hợp lệ $\rightarrow$ mock VQA xác nhận nhận đúng ảnh `1024×1024` `data:image/png;base64,` từ `CpuOrthoIdShader` Wasm $\rightarrow$ vùng 3D hiển thị `GPRE` Ghost (`HasGhost != 0`) và `CopilotGhostBanner` báo `✓ DFM Verified (R=10.0)` $\rightarrow$ nhấn **`Tab`** commit nguyên tử (`undoDepth === 1`, Ghost biến mất) $\rightarrow$ nhấn **`Ctrl+Z`** khôi phục `100%` `stateHash` ban đầu!
- **Kịch bản 2 (Gemini Loopback `x-goog-api-key` $\rightarrow$ `[✎ Tune in Card]` trên `Fillet TopoRef v2` $\rightarrow$ Sửa Tham Số Sống Sót):**
  - Dựng sẵn khối nền `B1`, chạy qua adapter `Gemini` (máy chủ loopback khẳng định có header `x-goog-api-key` và URL **không** chứa `?key=`) tạo `ws.fillet(edges=['B1.E*'], radius=3.0)` bám trên cạnh thật của `B1` $\rightarrow$ dựng Ghost $\rightarrow$ nhấn **`[✎ Tune in Card]`** $\rightarrow$ `FloatingCommandCard` tự mở ở chế độ `Edit` trên tính năng `Fillet` vừa tạo (không bị `dismissGhostOnUserAction` xóa nhầm preview!) $\rightarrow$ đổi `radiusMm` từ `3.0 -> 5.0 mm` + `Enter` $\rightarrow$ xác nhận `TopoRef v2` sống sót, thể tích cập nhật đúng và giữ nguyên `R_total === 10.0`!
- **Kịch bản 3 (Anthropic Loopback `anthropic-dangerous-direct-browser-access` $\rightarrow$ `[✕ Reject (Esc)]`):**
  - Chạy qua adapter `Anthropic` (máy chủ loopback khẳng định đủ 3 header chuẩn) $\rightarrow$ dựng Ghost $\rightarrow$ nhấn **`Esc`** $\rightarrow$ Ghost biến mất sạch, `stateHash` & `undoDepth` giữ nguyên, gọi thêm `workspace.tessellate_scene({})` xác nhận `HasGhost === 0`!

### `W3-T5`: `Playwright E2E` — `Offline PWA` (`MockDeterministic`), `Cancel` Giữa Chừng, Hướng Dẫn CORS `Ollama` & Kiểm Toán Kho Khóa `WebCrypto`
1. **Offline `100%`:** Bật `context.setOffline(true)` (cùng `window.crossOriginIsolated === false`) $\rightarrow$ nhấn `Ctrl+K` chọn `Offline Deterministic` $\rightarrow$ bấm chip `+ Roll Cage ID Notch` $\rightarrow$ dựng Ghost khung ống có ngàm Laser ID `pen === 0.000 mm` + `Corner Gusset` $\rightarrow$ `Tab` Accept đạt `R_total === 10.0`!
2. **Hủy giữa chừng (`AbortController`):** Cho máy chủ loopback trì hoãn `5s` $\rightarrow$ bấm **`[✕ Cancel]`** sau `300 ms` $\rightarrow$ giao diện về trạng thái sẵn sàng tức thì, không có Ghost muộn xuất hiện sau đó.
3. **Chẩn đoán CORS / `Ollama` không kết nối được:** Trỏ `Ollama` tới cổng đóng $\rightarrow$ xác nhận hiển thị banner hướng dẫn cài `OLLAMA_ORIGINS` rõ ràng mà không sập ứng dụng.
4. **Kiểm toán Kho Khóa `WebCrypto` & Chống Rò Rỉ Toàn Hệ Thống trên trình duyệt thật:**
   - Mặc định `Session-Only`: kiểm tra `localStorage.length === 0` sau khi lưu khóa.
   - Chuyển sang `Encrypted Vault (Passphrase)` với khóa `sk-live-secret-audit-2026`: khẳng định chuỗi thô không có trong `localStorage`, **`0` xuất hiện trong `workspace.serialize({ schemaVersion: 3 })` (`.tcproj`) lẫn `window.__TUBECAD__`**, tải lại trang (`page.reload()`), nhập đúng mật khẩu mở khóa thành công và gọi được loopback BYOK; bấm `🗑 Forget Key` xác nhận khóa đã bị xóa sạch!

### `W3-T6`: Cổng Không Hồi Quy Toàn Cục (`Desktop Pro 91/91 CTest` + `Guardrails` + `Wasm Symmetry` + `Web-P2` & `Web-P3`)
Toàn bộ 4 nhánh kiểm chứng dưới đây phải thoát **`Exit 0`**:
```powershell
# 1. C++ Build & Full CTest Release (90 cũ + 1 bài W3-0 = 91/91 PASS)
& "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release
& "C:/Program Files/CMake/bin/ctest.exe" --test-dir out/vscode-build -C Release --output-on-failure

# 2. C++ Architecture Guardrails (32 ratchets bất biến, MainWindow.cpp = 380, 0 vi phạm)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1

# 3. Fast Wasm Rebuild (W1-4) & Web-P1 Wasm <-> x64 Symmetry Suite (W1-T1..W1-T6 PASS 100%, .wasm.br <= 8.0 MiB)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/wasm-build/Build-WasmSdk.ps1 -Step W1-4 -ForceRebuild
& "out/wasm-sdk/toolchain/node/node.exe" "tests/Wasm/run_wasm_symmetry_suite.mjs"

# 4. Web Lite Strict TypeCheck + TS Cap (<= 450 dòng/file, 0 eval, 2 runtime deps) + Vitest (W2+W3) + Vite Build (<= 380 KB gzip) + Playwright E2E (W2-T2..W2-T6 + W3-T4..W3-T5 trên Chrome 158 D3D11)
$env:PATH = "$(Resolve-Path out/wasm-sdk/toolchain/node);$env:PATH"
Push-Location apps/web-lite
& npm.cmd run typecheck
& npm.cmd run test:unit
& npm.cmd run build
& npm.cmd run test:e2e
Pop-Location
```

---

## 7. Trình Tự Thực Thi Chuẩn Hóa Sau Khi Được Người Dùng Phê Duyệt (`W3-0` $\rightarrow$ `W3-6`)

Ngay sau khi đặc tả đóng băng `SPEC_WEB_P3.md` này được người dùng phê duyệt, quá trình triển khai sẽ thực thi tuần tự qua **7 bước kiểm soát chặt chẽ**:

1. **Bước `W3-0` (`C++ Layer-2 AI Sensor & Ghost Cleanup Micro-Bridge + Fast Wasm Rebuild`):** Hiện thực trọn bộ `G1..G3` (`includeHlrSvg` & `activeUserSelection` trong `CadContextSnapshot` + `SandboxRpcEngine`; khóa phòng vệ `isInParallel = Standard_False` trên `!__EMSCRIPTEN_PTHREADS__` tại `HlrSvgExporter.cpp:173` và các điểm chia lưới `VerifierLoop`; `includeOrthoPngBase64`, `includeHlrSvg`, `orthoImageSizePx`, `visualSensorsOnlyOnPha1Pass` thuần RAM trong `VerifierLoop` + `ContractBRepExtractors`; `clearStagedGhost: true` trong `SandboxRpcWebMethods`); viết và vượt qua `CTest #91` (`WebP3AiSensorBridgeTest`), chạy `Build-WasmSdk.ps1 -Step W1-4 -ForceRebuild` (~60–95s) và xác minh lại `run_wasm_symmetry_suite.mjs` `100%` PASS.
2. **Bước `W3-1` (`Đồng bộ KernelTypes & Trình Biên Dịch TubeScript TypeScript 5 Mô-đun`):** Cập nhật `KernelTypes.ts` (`G4` kèm `resolvedTransaction`), hiện thực 5 mô-đun `TubeScriptLexer`, `TubeScriptParser`, `TubeScriptInterpreter`, `TubeScriptSketchDsl`, `TubeScriptWorkspaceDsl` (`0` `eval`, `0` npm deps, xử lý đủ `7` nhóm cạm bẫy Python $\leftrightarrow$ JS `P1..P7` và `35` phương thức DSL); vượt qua cổng đối xứng `40/40 Track B2` + kiểm thử bảo mật AST (`W3-T1`).
3. **Bước `W3-2` (`PromptBuilder Zero-Leak, ByokKeyVault WebCrypto & 6 Adapter Nhà Cung Cấp`):** Hiện thực `PromptBuilder.ts` (gồm `probeScanHeightGrid` & nén ngữ cảnh), `ByokKeyVault.ts` (`sessionStorage` mặc định + `PBKDF2/AES-GCM` & `Non-Extractable IndexedDB` + `isWebCryptoAvailable()` + `redactApiKey`), `ByokProviders.ts` (`Gemini`, `OpenAI`, `Anthropic`, `OpenRouter`, `Ollama` với `AbortSignal`, retry `429/503`, URL guard siết chặt, lọc khối `thought`/`thinking`, chẩn đoán CORS) và `MockDeterministicProvider.ts` (kèm Sensor VQA 5 cổng); vượt qua `W3-T2`.
4. **Bước `W3-3` (`Động Cơ Tự Sửa Lỗi Đóng Kín BrowserCopilotOrchestrator & CopilotController`):** Hiện thực vòng lặp 2 pha `<= 3` lượt + `Best-of-N` + `visualSensorsOnlyOnPha1Pass` + stage trực tiếp `GhostPreview` chạy đồng nhất trên cả `WasmWorkerTransport` lẫn `LocalWorkerWsTransport`, cùng `CopilotController.ts` quản lý vòng đời `L0..L3` (`L1 Silent Assist`, `L2 Ghost Auto-Complete`, `tuneGhostInCard` nguyên tử); vượt qua cổng kiểm thử khép kín trên Wasm thật (`W3-T3`).
5. **Bước `W3-4` (`Giao Diện 5 Vùng Phi Xâm Lấn: CopilotCtrlKPalette, CopilotGhostBanner, CopilotModeStrip & copilot.css`):** Hiện thực đầy đủ 3 thành phần UI + `ui/styles/copilot.css` hỗ trợ 2 bảng màu `Photo Booth` / `Dark Sky` (`0` draw call lúc nghỉ), refactor `ParametricTimelineBar` sang khe gắn bền vững, đấu dây `TopWorkflowRibbon`, `WorkspaceStore` (tự xóa Ghost khi workspace thay đổi) và bảng phím tắt `Ctrl+K` / `Tab` / `Esc` 5 tầng trong `AppShell5Zone.ts` (giữ mọi file `.ts <= 450` dòng).
6. **Bước `W3-5` (`Playwright E2E Thực Chiến W3-T4 & W3-T5 Trên Chrome 158 D3D11`):** Viết và chạy trọn bộ kịch bản E2E loopback BYOK (`OpenAI`/`Gemini`/`Anthropic`/`Ollama`), Network Guard (`0` máy chủ trung gian), `Tab` Accept / `Tune in Card` trên `Fillet TopoRef v2` / `Esc` Reject, `Offline PWA` `MockDeterministic`, `AbortController` Cancel, và kiểm toán `WebCrypto Vault` reload + `0` rò khóa vào `.tcproj`/`window.__TUBECAD__`.
7. **Bước `W3-6` (`Cổng Không Hồi Quy Toàn Cục W3-T6 & Đóng Hồ Sơ Nghiệm Thu`):** Chạy trọn bộ `CTest 91/91`, `check_guardrails.ps1`, `run_wasm_symmetry_suite.mjs`, `tsc --noEmit`, kiểm đếm trần `<= 450` dòng `.ts`, `Vitest`, `Vite build <= 380 KB`, toàn bộ Playwright E2E `Web-P2 + Web-P3`, lưu nhật ký vào `debug_output/web-p3/` và cập nhật trạng thái hoàn tất vào `SPEC_WEB_P3.md` + `MASTER_ROADMAP_WEB_LITE.md`.

---

## 8. Hồ Sơ Nghiệm Thu Thực Nghiệm (`W3-T0` $\rightarrow$ `W3-T6` — `2026-12-02`)

Toàn bộ `7/7` cổng kiểm thử tự động của chặng `Web-P3` đã vượt qua `100% PASS` với nhật ký lưu tại [debug_output/web-p3/verification_summary.json](../../debug_output/web-p3/verification_summary.json):

| Cổng | Phạm vi kiểm chứng thực tế | Kết quả & Bằng chứng |
|---|---|---|
| **`W3-T0`** | `WebP3AiSensorBridgeTest` (`CTest #90`) + đối xứng `Wasm <-> x64` (`W3T0_WasmSensorSymmetry.test.ts`): `includeOrthoPngBase64` (`1024×1024`, `> 10,000` non-bg px), `includeHlrSvg`, `visualSensorsOnlyOnPha1Pass`, `activeUserSelection`, `clearStagedGhost` (`HasGhost === 0`), `ERR_WS_HOST_FS_DISABLED` trên cả `wasm32` lẫn `web-ws`, khóa đơn luồng `BRepMesh_IncrementalMesh` trên `wasm32` | **PASS** (`5.68s` CTest + `20.80s` Vitest `Wasm <-> x64`, `volRelErr <= 1e-6`, `0` ghi đĩa) |
| **`W3-T1`** | `W3T1_TubeScriptParityAndSecurity.test.ts`: đối xứng `40/40` bài `Track B2` (`41` script tĩnh + `10` script handle `L3` vs `tubescript_compiler.py`), chạy thật `L1_01` / `L2_01 UpToStl` / `L3_02 Fillet+Shell` / `L4_05 BentTube+Mirror+AutoNotchAll` (`<= 1e-4` vs `golden_references.json`) + `L4_03` (`R=10.0, pen=0.000mm`, `Wasm<->x64=2.30e-9`, `1.75e-4` vs mốc `golden` cũ trước khi siết Laser ID), `P1..P7` + giải nén tuple lồng `enumerate`/`zip` + `sum(start=...)`, toàn bộ kiểm soát âm AST/bảo mật/DoS lặp dãy rỗng/trùng kwarg & `PromptBuilder` Zero-Leakage (`9/9` khóa cấm) | **PASS** (`5/5` tests, `26.49s`, `0` `eval`/`new Function`) |
| **`W3-T2`** | `W3T2_ByokVaultAndProviders.test.ts`: `Session-Only` (`localStorage.length === 0`), fallback `!isWebCryptoAvailable()`, `PBKDF2 (210k) + AES-GCM-256` thật (`0` rò khóa thô kể cả `forgetKeys(provider)` từng phần), loopback HTTP thật cho `Gemini` (`x-goog-api-key`, `0` query key, lọc `thought`), `OpenAI`/`OpenRouter`/`Ollama` (array parts + retry `429`/`503` `Retry-After`), `Anthropic` (đủ `3` header + lọc `thinking`), `AbortSignal`, `redactApiKey` (kể cả ranh giới cắt `320` ký tự), URL & `modelId` Guard | **PASS** (`4/4` tests, `7.82s`) |
| **`W3-T3`** | `W3T3_ClosedLoopRealWasm.test.ts`: tự sửa Roll Cage `MinClamp` + `OuterDiameter -> InnerDiameter` trong `2` vòng trên `tubecad_kernel.wasm` thật (`R=10.0`, `pen=0.000mm`, `VQA 5/5`, `HasGhost TCMS`), `Best-of-2`, `probeScanHeightGrid` `3×3` + `UpToStl` + `HoleWizard M8` (`0` va chạm), cạn `3` vòng giữ `stateHash` bất biến `100%`, dọn `m_stagedPreview` khi hủy muộn giữa `stage_or_commit` (`HasGhost === 0`) | **PASS** (`5/5` tests, `26.14s`) |
| **`W3-T4`** | `w3_t4_copilot_byok_loopback.spec.ts` (`Chrome 158 D3D11`): chốt mạng `Zero-Proxy` (`0` tên miền ngoài), `OpenAI` tự sửa `2` vòng + `VQA 1024×1024` + `Tab` Accept (`undoDepth=1`) + `Ctrl+Z`, `Gemini` (`x-goog-api-key`, `0` `?key=`) + `[✎ Tune in Card]` sửa `Fillet TopoRef v2` (`3.0 -> 5.0 mm`, `R=10.0`), `Anthropic` đủ `3` header + `Esc` Reject (`HasGhost === 0`) | **PASS** (`5.8s`, `0` external requests) |
| **`W3-T5`** | `w3_t5_offline_abort_cors_vault.spec.ts` (`Chrome 158 D3D11`): `100% Offline PWA` (`crossOriginIsolated === false`) `+ Roll Cage ID Notch` + `Tab` Accept (`R=10.0`), hủy `AbortController` giữa chừng (trễ `5s`), hướng dẫn `OLLAMA_ORIGINS` khi cổng đóng, kiểm toán `WebCrypto Vault` (`0` rò khóa vào `localStorage`/`sessionStorage`/`.tcproj v3`/`window.__TUBECAD__`), reload mở khóa + gọi BYOK + `🗑 Forget Key` | **PASS** (`18.0s`) |
| **`W3-T6`** | Không hồi quy toàn cục & nghiệm thu mở rộng (`w3_t6_idb_assist_escape_themes.spec.ts`): `CTest Release 91/91` (`444.52s`, chạy lại tươi `#90 WebP3AiSensorBridgeTest` `5.67s` & `#91 ArchitectureGuardrailsTest` `7.24s`), `check_guardrails.ps1` (`678` file C++, `32` ratchets bất biến, `MainWindow.cpp = 380`), `tubecad_kernel.wasm.br = 5.798 MiB <= 8.0 MiB` & `W1-T1..W1-T6 100% PASS` (`110.32s`), `tsc --noEmit` `Exit 0`, `64` file `.ts <= 444` dòng (`0` file `> 450`, `0` `eval`, `2` runtime deps), `Vite build = 242.40 KB gzip <= 380 KB`, `Vitest 33/33`, `Playwright E2E 11/11` (`2.8m`, gồm `W2-T6` `0` draw call lúc nghỉ + `L1 Silent Assist 1-Click Fix` + `L2 Auto-Complete` + `Device-Bound IndexedDB` reload + `Esc` 5 tầng chồng lấp + `!isSecureContext` + `Ollama` LAN HTTP warning + ảnh chụp `Photo Booth`/`Dark Sky`) | **PASS 100%** (xem logs `debug_output/web-p3/`) |
