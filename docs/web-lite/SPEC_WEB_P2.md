# Đặc Tả Kỹ Thuật Đóng Băng: Chặng `Web-P2` (Ứng Dụng `apps/web-lite/` — `Vite + TypeScript + Three.js` 5-Zone CAD Shell, Sub-1ms B-Rep Pick, Sketch `60 FPS`, Solid/Tube & Offline PWA)

- **Mã đặc tả:** `SPEC-WEB-P2-v1.0`
- **Ngày lập:** `2026-12-02`
- **Trạng thái:** **`COMPLETED & VERIFIED (2026-12-02) — ĐÃ HOÀN TẤT TRỌN VẸN W2-0..W2-6 & VƯỢT QUA 100% CÁC CỔNG NGHIỆM THU W2-T0..W2-T7`**
- **Tài liệu cha:** [MASTER_ROADMAP_WEB_LITE.md](./MASTER_ROADMAP_WEB_LITE.md)
- **Tiền đề đã hoàn tất & nghiệm thu 100%:**
  - [SPEC_WEB_P0.md](./SPEC_WEB_P0.md) (`TCMS v1`, `StlStreamIngestor`, `tubecad_worker --mode=web-ws`, `89/89` bài `CTest` Release PASS)
  - [SPEC_WEB_P1.md](./SPEC_WEB_P1.md) (`out/wasm-sdk/dist/tubecad_kernel.{mjs,wasm,wasm.br,d.ts}`, `W1-T1..W1-T7` + Browser Worker ESM/IDBFS `100%` PASS)
- **Tài liệu UX & Máy trạng thái tham chiếu chuẩn:** [06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md](../scan-cad-ecosystem-spec/06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md) · [09-INTERACTION-AND-STATE-MACHINE-SPEC.md](../scan-cad-ecosystem-spec/09-INTERACTION-AND-STATE-MACHINE-SPEC.md)
- **Ràng buộc kiến trúc, kích thước tệp & an toàn bắt buộc ([tubecad-architecture-guard](../../.agents/skills/tubecad-architecture-guard/SKILL.md), `industrial-domain-safety` & `brand-global.md`):**
  - **C++ Layer 1–2 (nếu chạm ở bước đệm `W2-0`):** Mọi file `.h/.hpp` `<= 220` dòng, mọi file `.cpp` `<= 550` dòng; **`0%` `VTK`, `0%` `QtGui`, `0%` `QtWidgets`**; tuyệt đối không sửa [guardrails_baseline.json](../../.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json) (`32` ratchets bất biến, `MainWindow.cpp = 380` dòng) và không chạm `out/mini-cad-sdk/`.
  - **TypeScript (`apps/web-lite/src/`):** Bật `strict: true`, `noUncheckedIndexedAccess: true`; áp trần kỷ luật mô-đun **`<= 450` dòng / file `.ts`** (kiểm tra tự động trong cổng `W2-T7`), **`0` `eval` / `new Function`**, **`0` viết lại toán học B-Rep / SolveSpace / DFM ở phía JS**.
  - **Quy tắc cấm tự động xóa file (`brand-global.md`):** Tuyệt đối không một script build, plugin Vite hay bài test nào được gọi `Remove-Item`, `rm -rf`, `fs.rmSync` trên tài nguyên ngoài hay dọn thư mục tạm khi chưa có phê duyệt tường minh của người dùng.

---

## 1. Khảo Sát Thực Nghiệm & Kiểm Toán Giao Thức Hiện Hành (`Empirical Audit: out/wasm-sdk/dist/ + SandboxRpcServer + TCMS v1`)

Toàn bộ thiết kế trong đặc tả này được khóa dựa trên kết quả kiểm toán tĩnh `100% READ-ONLY` trực tiếp trên mã nguồn C++17 hiện hữu và gói nhị phân `out/wasm-sdk/dist/` vừa nghiệm thu:

### 1.1. Hiện Trạng Môi Trường Máy Trạm & Hợp Đồng Nhị Phân `out/wasm-sdk/dist/` (`2026-12-02`)

| Hạng mục kiểm tra trực tiếp | Giá trị thực tế trên đĩa | Hệ quả thiết kế bắt buộc trong `Web-P2` |
|---|---|---|
| [tubecad_kernel.mjs](../../out/wasm-sdk/dist/tubecad_kernel.mjs) | `148,198 B` · `SHA-256: 0f3477ff...f1d095e` | ES6 Module chuẩn (`export default createTubeCadKernel`), `0` static Node import ở đỉnh file, tự gọi `fetch(binaryFile)` + `WebAssembly.instantiateStreaming` trong `instantiateAsync` (có fallback `ArrayBuffer`). |
| [tubecad_kernel.wasm](../../out/wasm-sdk/dist/tubecad_kernel.wasm) | `28,975,939 B` (`27.634 MiB`) · `SHA-256: 8c39bc3f...ce6e7579de` | Đã tối ưu `-O3 -flto -fwasm-exceptions -msimd128`, xuất đúng 15 hàm C ABI `_tc_*` + `FS`/`IDBFS`, trần bộ nhớ `MAXIMUM_MEMORY = 4,294,967,296` (`4 GiB`). |
| [tubecad_kernel.wasm.br](../../out/wasm-sdk/dist/tubecad_kernel.wasm.br) | **`6,043,471 B` (`5.764 MiB`)** · `SHA-256: 4af6cb2f...667da8b37` | Phục vụ qua middleware Vite/CDN (`Content-Encoding: br`, `Content-Type: application/wasm`) hoặc tự động fallback sang `/wasm/tubecad_kernel.wasm` trên các host tĩnh không hỗ trợ header `.br` tùy chỉnh (`GitHub Pages`); lưu vào `CacheStorage` PWA dạng luồng đã giải nén không mang `Content-Encoding` (`< 300 ms` cho mọi lần mở sau). |
| [tubecad_kernel.d.ts](../../out/wasm-sdk/dist/tubecad_kernel.d.ts) | `3,907 B` · `SHA-256: 2d343ffb...18ceca9` | Tái sử dụng trực tiếp kiểu `TubeCadKernelModule` và `CreateTubeCadKernelOptions` vào `WasmWorkerTransport` (`0` khai báo lặp `any`). |
| **Toolchain Node/NPM nội bộ** | `out/wasm-sdk/toolchain/node/{node.exe, npm.cmd, npx.cmd}` (`v22.14.0`) | Dùng trực tiếp bản Node/NPM portable sẵn có (luôn đưa `out/wasm-sdk/toolchain/node` lên đầu `PATH` và lọc bỏ `\Microsoft\WindowsApps`), không cần cài Node toàn cục. |
| **Trình duyệt, CPU/GPU & Đĩa `C:`** | `Chrome 158.0.8127.107` & `Edge 158.0.4370.45` · `i5-6300U` (`2C/4T`) + **`Intel HD Graphics 520`** (`1 GB`) · **`C:` trống `33.46 GB`** | **CẤM chạy `npx playwright install`** (tiết kiệm `~450 MB`); cấu hình `@playwright/test` chạy thẳng trên `channel: 'chrome'` (dự phòng `'msedge'`) kèm cờ phần cứng D3D11 (`--headless=new --use-angle=d3d11 --enable-webgl --ignore-gpu-blocklist`) chống rơi về SwiftShader CPU, giữ `apps/web-lite/node_modules/` **`<= 120 MB`**. |
| **Hệ trục & Đơn vị chuẩn C++** | [PartDocument.cpp](../../libs/TubeCAD.Model/src/Documents/PartDocument.cpp#L29-L31) & [ViewOrientationMath.h](../../libs/TubeCAD.Model/include/TubeCAD/Model/Core/ViewOrientationMath.h#L33) | Đơn vị **`mm` / `deg`**; hệ trục chuẩn SOLIDWORKS **`Y-Up`**: `Plane -1 ("Front") = XY` (`N = +Z`), `Plane -2 ("Top") = XZ`, `Plane -3 ("Right") = YZ`, `camera.up = (0, 1, 0)` mặc định. |

#### Sáu bất biến sống còn khi gọi C ABI [TubeCadKernelWasmAbi.h](../../src/wasm/TubeCadKernelWasmAbi.h) từ Web Worker:
1. **Ép kiểu không dấu `>>> 0` bắt buộc trên mọi con trỏ và độ dài (`4 GiB` Address Space Guard):** Với `MAXIMUM_MEMORY = 4 GiB`, mọi giá trị trả về `i32` của WebAssembly trong JS là số nguyên **có dấu**; khi heap vượt ngưỡng `2 GiB` (`0x80000000`), con trỏ trả về sẽ mang dấu âm nếu không ép `const ptr = mod._tc_alloc(len) >>> 0;`!
2. **Cấm giữ tham chiếu `mod.HEAPU8` qua ranh giới lời gọi `_tc_*` (`Detached ArrayBuffer Guard`):** Lời gọi `_tc_alloc`, `_tc_rpc_invoke`, `_tc_rpc_push_binary` hoặc `_tc_stl_stream_push` có thể kích hoạt `wasmMemory.grow()`, làm vô hiệu hóa (`detached`) mọi `Uint8Array` cũ. Worker bắt buộc đọc lại `mod.HEAPU8` mới ngay sau từng lời gọi C ABI.
3. **Đọc xong JSON + cắt `ArrayBuffer` TRƯỚC lệnh gọi tiếp theo & giải phóng tức thì trong Wasm:** Ngay đầu `_tc_rpc_invoke` / `_tc_rpc_push_binary` / `_tc_stl_stream_push`, C++ gọi `instance->clearOutputs()` ([TubeCadKernelWasmAbi.cpp](../../src/wasm/TubeCadKernelWasmAbi.cpp#L207)). Vì `WebAssembly.Memory.buffer` không thể đưa vào danh sách `Transferable`, ngay trong cùng lượt xử lý thông điệp Worker bắt buộc giải mã `lastJson`, cắt đúng khung kết quả `const ab = mod.HEAPU8.slice(binPtr, binPtr + binLen).buffer;`, gọi ngay **`mod._tc_clear_binary_frame(inst)`** để trả vùng nhớ `QByteArray` cho heap Wasm, rồi gửi `self.postMessage(envelope, [ab])` (`0 ms` tuần tự hóa JSON, `0` nhân đôi bộ nhớ trên luồng chính).
4. **Bộ đếm `rpcRequestId` nguyên dương 31-bit (`1 .. 0x7FFFFFFF` — Chống Cắt Cụt `uint32`):** Tại [TubeCadKernelWasmAbi.cpp](../../src/wasm/TubeCadKernelWasmAbi.cpp#L347), `_tc_stl_stream_push` nhận `std::uint32_t rpcRequestId` rồi ép sang `qint64`, trong khi `TcmsHeaderV1` / `TcexHeaderV1` lưu `uint64_t`. Nếu JS dùng `Date.now()` (`> 2^{32}`), ID bị cắt cụt modulo $2^{32}$ làm treo vĩnh viễn `Promise` nạp STL! Mọi kênh `IKernelTransport` bắt buộc cấp phát `rpcRequestId = (nextId % 0x7FFFFFFF) + 1` (`1 .. 2,147,483,647`).
5. **Một vùng đệm trượt `16 MiB + 24 B` duy nhất cho nạp STL:** `WasmWorkerTransport.streamStlFile(file)` cấp phát đúng 1 lần `scratchPtr = mod._tc_alloc(24 + 16 * 1024 * 1024) >>> 0`, đọc từng lát `await file.slice(off, off + 16 MiB).arrayBuffer()` chép vào `mod.HEAPU8.set(chunkU8, scratchPtr + 24)` và gọi `_tc_stl_stream_push(...)`, giải phóng `scratchPtr` trong khối `finally`.
6. **Tương thích sandbox không chạm đĩa chủ (`Zero-Host-FS`):** `tc_kernel_create()` khóa cứng `setHostFilesystemRestricted(true, "/workspace")` trên Wasm ([TubeCadKernelWasmAbi.cpp](../../src/wasm/TubeCadKernelWasmAbi.cpp#L164)), còn `tubecad_worker.exe --mode=web-ws` mặc định đặt `m_allowedWorkspaceRoot = ""` ([WebSocketRpcServer.cpp](../../libs/TubeCAD.Workspace/src/WebSocketRpcServer.cpp#L120)). Do đó, mọi trao đổi `.tcproj`, nhập/xuất `STEP`, xuất `DXF`/`YBC` và chụp ảnh Ortho PNG giữa UI và hạt nhân **bắt buộc đi 100% qua RAM** (tuyệt đối không ghi tạm ra đường dẫn `/workspace` trên kênh `web-ws`!).

---

### 1.2. Bản Đồ Kiểm Toán Giao Thức `SandboxRpcServer`, `FeatureRegistry` & `CadTransaction` Hiện Hữu

Đối chiếu trực tiếp [SandboxRpcEngine.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp), [SandboxRpcWebMethods.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcWebMethods.cpp), [CadTransaction.h](../../libs/TubeCAD.Model/include/TubeCAD/Model/Transactions/CadTransaction.h), [FeatureRegistry.cpp](../../libs/TubeCAD.Model/src/Parametric/FeatureRegistry.cpp) và [WorkspaceDomainOps.cpp](../../libs/TubeCAD.Workspace/src/WorkspaceDomainOps.cpp):

- **22 phương thức JSON-RPC 2.0 hiện hữu trong `SandboxRpcServer` (`21` phương thức đồng nhất `100%` giữa `Wasm` và `web-ws` + `1` phương thức riêng Desktop Win32):**
  - *Quản lý phiên & MCP (`6`):* `initialize`, `notifications/initialized`, `ping`, `tools/list`, `tools/call`, `sandbox.shutdown`.
  - *Không gian làm việc & Lịch sử (`6`):* `workspace.load` (`projectJson` / `projectPath`, hỗ trợ `returnSceneTcms`), `workspace.serialize` (`schemaVersion: 2 | 3` -> `{ schemaVersion, stateHash, projectJson }`), `workspace.capture_snapshot` (`Compact | Standard | Full` + `includeOrthoQuadPngBase64`), `workspace.stage_or_commit` (`stageMode: "GhostPreview" | "CommitUndoable"`, tự nâng cấp `"B1.F*"` / `"B1.E*"` sang **`TopoRef v2`** qua [BRepTopologyHandleResolver.cpp](../../libs/TubeCAD.Workspace/src/BRepTopologyHandleResolver.cpp) và hỗ trợ `returnSceneTcms`), `workspace.undo`, `workspace.redo`.
  - *Kiểm định, Chia lưới & Xuất gia công (`5`):* `sandbox.verify_candidate`, `workspace.tessellate_scene` (đính kèm `TCMS v1`), `workspace.export_step_bytes` (đính kèm `TCEX v1` `formatEnum = 1`), `workspace.export_dxf_bytes` (đính kèm `TCEX v1` `formatEnum = 2`), `workspace.export_ybc_json` (`DEC-SC-004`).
  - *Luồng Scan & Truy vấn giải tích `< 5 ms` (`5` = `4` đa nền tảng + `1` Win32):* `scan.stream_begin`, `scan.stream_chunk` (+ khung nhị phân `TCSB v1` `24B`), `scan.stream_finish` (`buildBvh: true, returnStlLodTcms: true`), `scan.query_analytic` (`scan.fit_plane`, `scan.fit_cylinder`, `scan.extract_stud`, `scan.raycast`, `scan.live_section` trong [ScanAnalyticQueryEngine.cpp](../../libs/TubeCAD.Workspace/src/ScanAnalyticQueryEngine.cpp)), cùng `scan.attach_shared_memory` (chỉ dùng trên Desktop Win32).
- **9 biến thể `CadOp` trong `CadTransaction`:** `CreateFeatureOp`, `UpdateFeatureParamsOp`, `DeleteFeatureOp`, `SetSuppressedOp`, `SetRollbackIndexOp`, `PatchSketchOp` (`9` `SketchSubOpKind` `0..8`), `CreateDatumPlaneOp`, `CreateSketchOp` (`Plane | ReferencePlane | SolidFace` kèm `hostFaceHandle`), `WorkspaceDomainOp`.
- **17 `IFeatureDefinition` chuẩn hóa trong `FeatureRegistry`:**
  - *Sketch-Based (`7`):* `solid.extrude` (`Normal | Symmetric | TwoSides | Custom | UpToStl | UpToBody` + `weldOffsetGapMm`), `solid.cut_extrude`, `solid.revolve`, `solid.cut_revolve`, `solid.sweep`, `solid.loft`, `solid.rib`.
  - *Edge, Hole & Boolean (`4`):* `solid.fillet` (`edgeRefs` + `tangentPropagation`), `solid.chamfer`, `solid.hole_wizard` (`M5..M20`, `Simple | Counterbore | Countersink | Tapped` + `socketLengthMm`), `solid.boolean` (`Union | Cut | Intersection`).
  - *Modify & Body (`6`):* `solid.offset_face` (`Push-Pull` qua `faceRef`), `solid.shell` (`openFaceRefs`), `solid.split_body` (`splitPlane` + `clampGapMm`), `solid.pattern_3d` (`Mirror | Linear | Circular`), `solid.transform_body`, `solid.imported_body` (`inlineBrepZ` / `sourceStepPath`).
- **9 `WorkspaceDomainOp` hiện có trong `WorkspaceDomainOps.cpp`:** `tube.bent_member`, `tube.cut_weld_member`, `tube.notch` (`Cope | Miter`, `InnerDiameter | OuterDiameter`, `flipKeepSide`, `weldGapMm`), `tube.auto_notch_all`, `tube.mirror`, `tube.corner_gusset` (+ `applyTabSlot`), `tube.end_cap`, `scan.crop_box`, `scan.set_transform`.

---

### 1.3. Đối Chiếu Cấp Byte Định Dạng `TCMS v1` ([TcmsFormatV1.h](../../libs/TubeCAD.Workspace/include/TubeCAD/Workspace/TcmsFormatV1.h)) & 5 Cạm Bẫy Giải Mã Phía Trình Duyệt

Bộ giải mã TypeScript `TcmsDecoder.ts` trong `apps/web-lite/` ánh xạ **không sao chép (`0` `slice()`)** các vùng đệm `Float32Array` / `Uint32Array` theo đúng cấu trúc C++ và **bắt buộc xử lý 5 chi tiết thực tế phát hiện từ mã nguồn**:

1. **Cạm bẫy #1 — Thứ tự kênh màu `rgba8Color` kiểu `uint32` Little-Endian & Ánh xạ theo chỉ số đỉnh `vi = indices[k]`:**
   - Tại [WebSceneTessellator.cpp](../../libs/TubeCAD.Workspace/src/WebSceneTessellator.cpp#L170-L172) và [WebSceneOverlayAndCodec.cpp](../../libs/TubeCAD.Workspace/src/WebSceneOverlayAndCodec.cpp#L114-L116), màu được gán dưới dạng hằng số nguyên `0xRRGGBBAA` (`0x60A5FAFFU` thép chuẩn, `0xEF4444FFU` vi phạm `Min Clamp`, `0x38BDF8CCU` Ghost đùn thêm, `0xF87171CCU` Ghost cắt gọt).
   - Vì ghi theo Little-Endian, đọc trực tiếp `Uint8Array` tại `offset + 20` sẽ bị đảo ngược thành `[AA, BB, GG, RR]`! Bộ giải mã **bắt buộc đọc bằng `const c = dv.getUint32(off + 20, true)`** rồi tách `r = ((c >>> 24) & 0xff) / 255`, `g = ((c >>> 16) & 0xff) / 255`, `b = ((c >>> 8) & 0xff) / 255`, `a = (c & 0xff) / 255`.
   - Đặc biệt: trong `BREP`, mảng `positions` dài `vertexCount * 3` còn `indices` dài `triangleCount * 3` (`triangleCount * 3 >> vertexCount`). Vì [WebSceneTessellator.cpp](../../libs/TubeCAD.Workspace/src/WebSceneTessellator.cpp#L194-L261) phát ra dải đỉnh tách rời cho từng `TopoDS_Face`, mảng thuộc tính màu đỉnh `colors = new Float32Array(brep.vertexCount * 3)` **bắt buộc ghi theo chỉ số đỉnh thực `const vi = brep.indices[k]`** với `k` chạy trên `[firstTriangle * 3 .. (firstTriangle + triangleCount) * 3)` — tuyệt đối không ghi trực tiếp tại `k * 3` (tràn biên mảng đỉnh)!
2. **Cạm bẫy #2 — Độ lệch tương đối bên trong mục `"GPRE"` (`Section-Relative Sub-Offsets`):**
   - Khác với `TcmsSectionEntry.byteOffset` (tính từ byte `0` đầu gói `TCMS`), cấu trúc `TcmsGpreHeader` (`16 B` tại [WebSceneTessellator.cpp](../../libs/TubeCAD.Workspace/src/WebSceneTessellator.cpp#L392-L398)) ghi `brepByteOffset = 16` và `bedgByteOffset = alignUp8(16 + brepByteLength)` **tính tương đối từ đầu payload mục `"GPRE"`**! `TcmsDecoder.ts` bắt buộc cộng gốc mục: `absBrepOff = gpreEntry.byteOffset + gh.brepByteOffset` và `absBedgOff = gpreEntry.byteOffset + gh.bedgByteOffset` (cả hai đều chia hết cho `8` nên bảo toàn căn lề Zero-Copy).
3. **Cạm bẫy #3 — Giữ nguyên lưới `"SLOD"` qua các gói cập nhật CAD thông thường (`SLOD Retention Invariant`):**
   - `TessellateSceneOptions::includeStlLod` mặc định bằng `false` để không truyền lại `250.000` tam giác STL mỗi khi người dùng vẽ Sketch hay bo cạnh. Do đó, khi nhận gói `TCMS v1` có `(flags & TcmsFlags.HasSlod) === 0`, `ThreeSceneManager` **tuyệt đối không được xóa `stlLodMesh` đang hiển thị**; chỉ thay thế `stlLodMesh` khi `(flags & TcmsFlags.HasSlod) !== 0` (bao gồm lúc xem trước/hủy `scan.crop_box`, `scan.clean_islands`, `scan.set_transform`, `scan.align_321`), hoặc xóa sạch khi `workspace.load` tạo phiên mới có `scanLoaded === false`.
4. **Cạm bẫy #4 — Hiển thị rõ bản xem trước cắt gọt `"GPRE"` & Ẩn/Hiện từng thân bằng `geometry.groups` (`Multi-Material Draw Groups`):**
   - Khi `TcmsFlags.HasGhost` bật (`stageMode: "GhostPreview"`), mục `"GPRE"` chứa các thực thể `(isTubeMember, objectId)` mới sinh hoặc thay đổi ([WebSceneTessellator.cpp](../../libs/TubeCAD.Workspace/src/WebSceneTessellator.cpp#L359-L387)). Nếu một thân cũ `B1` / `T2` bị khoét lỗ hoặc cắt ngàm (`isCutGhost = 1`), vẽ khối nhỏ hơn bên trong khối gốc `B1` mờ đục sẽ bị che khuất; đồng thời WebGL2 không cho phép đổi `opacity`/`depthWrite` cho một tập con tam giác nếu chỉ gắn 1 `Material` đơn!
   - **Quy tắc kết xuất chuẩn:** `brepMesh` gắn mảng 2 vật liệu `[opaqueCadMat, ghostSupersededMat]` (trong đó `ghostSupersededMat` đặt `transparent: true, opacity: 0.18, depthWrite: false`) và phân vùng chỉ số qua `geometry.clearGroups()` + `geometry.addGroup(startIdx, count, matIdx)` cho từng `EntityRecord`: thân đang ẩn qua nút mắt `👁` trên cây bị bỏ qua không thêm group (`O(entityCount)`, `0` dựng lại `BufferGeometry`/`MeshBVH`), thân có mặt trong `GPRE.brep.entities` dùng `matIdx = 1` (`ghostSupersededMat`), còn các thân khác giữ nguyên `matIdx = 0` (`opaqueCadMat`)!
5. **Cạm bẫy #5 — Ma trận `SLOD` Column-Major, Độ nâng `+0.05 mm` của `SK2D` & Hộp bao Cảnh Rỗng:**
   - `TcmsSlodHeader::scanTransformColMajor4x4[16]` tại `bo + 32..95` đã được xuất theo thứ tự cột (`wMat(row, col)` tại `col * 4 + row`), nạp trực tiếp bằng `stlLodMesh.matrix.fromArray(slod.scanTransformColMajor4x4)` với `stlLodMesh.matrixAutoUpdate = false`.
   - `SK2D.profileVertices` đã được nâng sẵn `+0.05 mm * plane.normal()` trong C++ nên phía `Three.js` không cộng lặp lần hai.
   - Khi cảnh rỗng, `sceneBBoxMinMm` mang giá trị khởi tạo `> sceneBBoxMaxMm` (`+1e30 > -1e30`); camera fit-all luôn kiểm tra `bmin[0] <= bmax[0] && Number.isFinite(bmin[0])` trước khi khung hóa.

---

### 1.4. Phát Hiện Kiểm Toán Quan Trọng: 6 Khoảng Trống Hạt Nhân Nhỏ Cần Bổ Sung Phẫu Thuật Ở Bước `W2-0` (`Kernel Micro-Bridge`)

Kiểm tra chéo yêu cầu của `Web-P2` trong [MASTER_ROADMAP_WEB_LITE.md](./MASTER_ROADMAP_WEB_LITE.md#L165-L180) với từng dòng mã nguồn C++ hiện tại phát hiện **6 điểm chưa khép kín ở Layer 2** nếu giữ nguyên `tubecad_kernel.wasm` của `Web-P1`:

| # | Phát hiện trực tiếp trong mã nguồn C++ hiện tại | Hệ quả nếu không xử lý ở `W2-0` | Giải pháp phẫu thuật gọn sạch ở Bước `W2-0` (100% dưới trần Guardrails) |
|---|---|---|---|
| **G1** | [MASTER_ROADMAP_WEB_LITE.md](./MASTER_ROADMAP_WEB_LITE.md#L178) yêu cầu gọi `sketch.solve_drag` (`< 1.5 ms`) khi `pointermove`, nhưng `SandboxRpcServer` chưa có `sketch.solve_drag` **và cũng chưa có `sketch.get_state`** (gói `"SK2D"` chỉ chứa đoạn thẳng rời rạc, còn [CadContextSnapshot.cpp](../../libs/TubeCAD.Workspace/src/CadContextSnapshot.cpp#L226-L239) chỉ xuất số lượng phần tử mà không xuất `name`, `consumed` hay `SketchStateSnapshot` gồm ràng buộc & kích thước!). | Không thể mở sửa Sketch cũ, không có `dragStartSnapshot` để kéo `60 FPS`, và nếu dùng `stage_or_commit(GhostPreview)` thì `forkForSinglePreview()` phải tính lại toàn bộ B-Rep 3D gây tụt `< 15 FPS`. | Thêm cặp phương thức `sketch.get_state({ sketchId })` (trả `{ sketchId, name, plane, support, dof, conflictingConstraintIds, snapshot: SketchStateSnapshot }` trong `< 0.2 ms`) và `sketch.solve_drag` trong file mới `SandboxRpcSketchAndCatalog.cpp` (dựng bản sao nhẹ của **riêng 1 `Model::Sketch`**, cập nhật `movedPoints`, gọi `Sketch::solve()` trên `SlvsLinearArena` `< 0.5 ms`, **`0` tính lại B-Rep 3D**, **`0` đổi trạng thái gốc**, trả gói `TCMS v1` siêu gọn `"STRN" + "SK2D"` + `solvedSnapshot` để `pointerup` gộp thành **đúng `1` `PatchSketchOp(dragCoalesced: true)`**); đồng thời bổ sung `name` & `consumed` cho node sketch trong `CadContextSnapshot.cpp`. |
| **G2** | Tại [WebSceneTessellator.cpp](../../libs/TubeCAD.Workspace/src/WebSceneTessellator.cpp#L452-L469) (`497/550` dòng), khi có `stagedGhostPreview != nullptr`, mục `"GPRE"` đọc từ `*stagedGhostPreview`, nhưng `"SK2D"` (dòng `454`), `"DATM"` (dòng `461`) và `"SLOD"` (dòng `467`) vẫn đọc từ `ws` đã commit! | Xem trước `GhostPreview` khi tạo `DatumPlane`, `CreateSketchOp`, `PatchSketchOp`, `LiveSection` hoặc `CropBox` / `CleanIslands` / `Align321` không hiện lên màn hình 3D. | Sửa 4 dòng tại `WebSceneTessellator.cpp:452-469`: chọn `const CadWorkspaceDocument& ovWs = stagedGhostPreview ? *stagedGhostPreview : ws;` truyền đồng nhất vào `buildSk2dSectionPayload`, `buildDatmSectionPayload` và `buildSlodSectionPayload`. |
| **G3** | `FeatureRegistry::exportAiJsonSchema()`, `TubeDieCatalog` và `metricBoltCatalog()` chưa có RPC lấy trực tiếp trong RAM; đồng thời [ParamTypes.cpp](../../libs/TubeCAD.Model/src/Parametric/ParamTypes.cpp#L92-L134) (`ParamExpression::evaluateInUnit`) hiện chưa nhận hằng số `pi`/`PI` (`hasDigit == false`) và chưa chặn chéo đơn vị góc trong ô chiều dài. | Dễ lệch schema và biểu thức hợp lệ trên Web như `"pi / 4 rad"` hoặc `"50 um"` sẽ lệch hành vi khi mở lại trên `Desktop Pro`. | Thêm `workspace.get_catalogs` trả trực tiếp `{ featureSchema, domainOpSchemas, tubeDies, metricBolts }` ngay từ C++; đồng thời bổ sung ~12 dòng nhận diện `pi`/`PI` và khóa tách biệt miền đơn vị `mm` vs `deg` trong `ParamTypes.cpp` (`476 -> ~488 <= 550` dòng) để khớp `100%` với `ParamExpressionEvaluator.ts`. |
| **G4** | [WorkspaceDomainOps.cpp](../../libs/TubeCAD.Workspace/src/WorkspaceDomainOps.cpp) đang ở **`501/550` dòng**; `scan.set_transform` (dòng `491`) ghi đè mất ma trận xoay `4x4`; `captureDomainState()` chưa lưu `datumPoints`, `datumAxes`, `liveSection`, `hiddenTriangleFlags` (nếu lưu mảng JSON thô cho `7.33M` tam giác sẽ tốn `> 200 MB` gây tràn RAM `wasm32`!); và [CadWorkspaceDocument.cpp](../../libs/TubeCAD.Workspace/src/CadWorkspaceDocument.cpp#L91) bỏ qua băm `datumPoints`/`datumAxes` khi `scanState.hasState == false`! | Công cụ Tab 1 & Tab 2 (`Clean Islands`, `2-Pt Caliper`, `3-2-1 Align`, `Symmetry Plane`, `Stud -> DatumPoint+Axis`, `Live Section`) không Undo/Redo sạch, tràn RAM hoặc không đổi `stateHash`. | Tách nhánh Scan sang `WorkspaceScanDomainOps.cpp` (`~295 <= 550` dòng, kéo `WorkspaceDomainOps.cpp` xuống `~435 <= 550` dòng): nén mặt nạ đảo ẩn bằng `qCompress(raw, 6).toBase64()` (`hiddenMaskZ` `~20 KB` khớp chuẩn [ProjectSerializerV2ScanCodec.cpp](../../libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2ScanCodec.cpp#L310-L315)), bảo toàn trọn vẹn ma trận cứng `4x4`, nối đủ `scan.clean_islands`, `scan.caliper_scale`, `scan.align_321`, `scan.symmetry_plane`, `scan.set_live_section`, `scan.add_datum`, và cập nhật điều kiện `!m_scanState.empty()` + băm đầy đủ trong `appendDomainGeometricDigest`. |
| **G5** | Nhập phụ tùng `.step` ngoài trên trình duyệt bị chặn đường dẫn đĩa bởi `ERR_WS_HOST_FS_DISABLED` (**lưu ý kiến trúc:** `StepBRepImporter` nằm ở `TubeCAD.LegacyCore` ngoài Wasm và `/workspace` không tồn tại trên `web-ws` Windows!). | Gọi nhầm `StepBRepImporter` hoặc ghi `/workspace` sẽ làm gãy biên dịch `tubecad_kernel.wasm` hoặc rò ghi đĩa chủ trên `web-ws`. | Bổ sung hàm thuần Layer 2 `StepHardwareImporter::importStepBytes(const QByteArray&, TopoDS_Shape&, QString&)` tại [ImportedBodyFeature.h](../../libs/TubeCAD.Model/include/TubeCAD/Model/Features/ImportedBodyFeature.h) / [.cpp](../../libs/TubeCAD.Model/src/Features/ImportedBodyFeature.cpp) dùng trực tiếp `std::istringstream` + **`STEPControl_Reader::ReadStream`** ([XSControl_Reader.hxx](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/inc/XSControl_Reader.hxx#L110)) + `ScopedXStepUnitGuard("MM")` (`0` file tạm!), rồi mở RPC `workspace.import_step_bytes` tạo `CreateFeatureOp("solid.imported_body")` mang `inlineBrepZ` trên ngăn xếp Undo. |
| **G6** | [SandboxRpcEngine.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp) đang ở **`547/550` dòng** (chỉ còn `3` dòng là chạm trần Guardrails!), đồng thời phản hồi `load / stage_or_commit / undo / redo` chưa trả độ sâu ngăn xếp `undoDepth / redoDepth`. | Nếu chèn trực tiếp `undoDepth/redoDepth` và nhánh dispatch mới vào `SandboxRpcEngine.cpp` sẽ vượt `550` dòng và làm trượt `check_guardrails.ps1`. | Dời khối danh mục MCP (`buildMcpToolsCatalog`, `initialize`, `tools/list`, `tools/call` tại dòng `38–56` & `103–135`, ~52 dòng) từ `SandboxRpcEngine.cpp` sang `SandboxRpcSketchAndCatalog.cpp`, kéo `SandboxRpcEngine.cpp` từ `547` xuống **`~508 <= 550` dòng**, đồng thời đính kèm `{ undoDepth, redoDepth }` vào phản hồi `load / stage_or_commit / undo / redo`. |

#### Ngân sách kích thước file C++ của bước đệm `W2-0` (Kiểm đếm dòng thực tế — 100% dưới trần Guardrails):

| File C++ tạo mới / sửa đổi trong `W2-0` | Thư viện & Tầng | Hiện tại $\rightarrow$ Sau `W2-0` | Trần Guardrails | Ghi chú |
|---|---|---:|---:|---|
| `libs/TubeCAD.Model/include/TubeCAD/Model/Features/ImportedBodyFeature.h` & `.cpp` | `TubeCAD.Model` (L2) | `75 -> ~82` / `249 -> ~295` | `<= 220` / `550` | Thêm `StepHardwareImporter::importStepBytes` qua `STEPControl_Reader::ReadStream` |
| `libs/TubeCAD.Model/src/Parametric/ParamTypes.cpp` | `TubeCAD.Model` (L2) | `476 -> ~488` | `<= 550` | Hỗ trợ hằng số `pi`/`PI` & tách nghiêm miền đơn vị `mm` vs `deg` |
| `libs/TubeCAD.Workspace/src/WorkspaceDomainOps.h` & `.cpp` | `TubeCAD.Workspace` (L2) | `32 -> ~48` / `501 -> ~435` | `<= 220` / `550` | Tách nhánh `scan.*` sang file riêng + mở băm đầy đủ datums/islands |
| `libs/TubeCAD.Workspace/src/WorkspaceScanDomainOps.cpp` | `TubeCAD.Workspace` (L2) | `0 -> ~295` | `<= 550` | `hiddenMaskZ` `qCompress`, `crop_box`, `set_transform` 4x4, `caliper_scale`, `align_321`, `symmetry_plane`, `clean_islands`, `set_live_section`, `add_datum` |
| `libs/TubeCAD.Workspace/src/CadWorkspaceDocument.cpp` & `CadContextSnapshot.cpp` | `TubeCAD.Workspace` (L2) | `388 -> ~390` / `399 -> ~404` | `<= 550` | Đổi sang `!m_scanState.empty()` & xuất `name`/`consumed` cho node `sketch` |
| `libs/TubeCAD.Workspace/src/SandboxRpcSketchAndCatalog.cpp` | `TubeCAD.Workspace` (L2) | `0 -> ~410` | `<= 550` | Dời MCP catalog + thêm `sketch.get_state`, `sketch.solve_drag`, `workspace.get_catalogs`, `workspace.import_step_bytes` |
| `libs/TubeCAD.Workspace/include/TubeCAD/Workspace/SandboxRpcEngine.h` & `src/SandboxRpcEngine.cpp` | `TubeCAD.Workspace` (L2) | `131 -> ~144` / **`547 -> ~508`** | `<= 220` / `550` | Rút MCP catalog (~52 dòng), thêm `undoDepth`/`redoDepth` & nối `dispatchSketchAndCatalogMethod` |
| `libs/TubeCAD.Workspace/src/WebSceneTessellator.cpp` | `TubeCAD.Workspace` (L2) | `497 -> ~501` | `<= 550` | Truyền `ovWs` cho cả `SK2D`, `DATM` và `SLOD` khi `GhostPreview` |
| `tests/Unit/test_web_p2_kernel_bridge.cpp` | `CTest` (`#90`) | `0 -> ~350` | Ngoài `src/,libs/` | Kiểm thử TDD Positive + Negative cho trọn bộ `G1..G6` |

*(Lưu ý tốc độ build lại `tubecad_kernel.wasm`: vì `W1-1`, `W1-2`, `W1-3` đã khóa checkpoint SHA-256 trong `out/wasm-sdk/state/`, lệnh `Build-WasmSdk.ps1 -Step W1-4 -ForceRebuild` chỉ biên dịch lại `TubeCAD.Model` + `TubeCAD.Workspace` + liên kết `.wasm` + nén `.wasm.br` trong **`~60–95 giây`**!)*

---

## 2. Kiến Trúc Cây Thư Mục `apps/web-lite/`, Quản Lý Gói Tối Giản & Giao Vận Kép (`IKernelTransport`)

### 2.1. Tổ Chức Cây Thư Mục Mô-đun Hóa (`apps/web-lite/` — Tách Biệt 100% Khỏi CMake Desktop)

```text
apps/web-lite/                                   # Độc lập hoàn toàn khỏi src/, libs/, check_guardrails.ps1
├── package.json                                 # Chỉ 2 runtime deps (three, three-mesh-bvh) + 5 devDeps
├── tsconfig.json                                # strict: true, noUncheckedIndexedAccess: true, target: ES2022
├── vite.config.ts                               # Plugin phục vụ/đóng gói out/wasm-sdk/dist/*.{mjs,wasm,wasm.br}
├── vitest.config.ts                             # Unit & Protocol integration tests
├── playwright.config.ts                         # Chạy trực tiếp trên Chrome/Edge 158 có sẵn (0 tải Chromium)
├── index.html                                   # Entry HTML + manifest.webmanifest + Theme CSS Variables
├── public/
│   ├── manifest.webmanifest                     # Cấu hình cài đặt Offline PWA (Desktop/Tablet)
│   └── icons/                                   # Bộ SVG/PNG icon chuẩn Autodesk HIG / TubeCAD
├── src/                                         # Ràng buộc cứng: MỌI FILE .ts <= 450 DÒNG!
│   ├── main.ts                                  # Khởi tạo App, PWA Service Worker & tự nạp OPFS autosave
│   ├── sw.ts                                    # Service Worker Offline-First (CacheStorage Wasm + App Shell)
│   ├── protocol/
│   │   ├── KernelTypes.ts                       # Kiểu JSON-RPC, ParamValue, CadTransaction, Catalogs, Snapshot
│   │   ├── IKernelTransport.ts                  # Giao diện chung + Single-Slot Drag Conflation Queue
│   │   ├── WasmKernelWorker.ts                  # Dedicated Web Worker nạp tubecad_kernel.{mjs,wasm} + IDBFS
│   │   ├── WasmWorkerTransport.ts               # Client luồng chính nói chuyện với WasmKernelWorker (Transferable)
│   │   ├── LocalWorkerWsTransport.ts            # Client WebSocket nối tubecad_worker.exe --mode=web-ws
│   │   ├── TcmsDecoder.ts                       # Giải mã Zero-Copy TCMS v1 (7 mục) & TCEX v1 (STEP/DXF)
│   │   └── ParamExpressionEvaluator.ts          # Parser biểu thức số học có đơn vị ("48.3/2 + 1.5 mm", "1.5 in")
│   ├── state/
│   │   ├── Signals.ts                           # Reactive Signal Store gọn nhẹ (~90 dòng, 0 Virtual-DOM GC)
│   │   ├── WorkspaceStore.ts                    # Trạng thái toàn cục (Snapshot, TCMS, Undo/Redo, Selection, Theme)
│   │   └── InteractionStateMachine.ts           # Máy trạng thái 4 nhịp (Idle3D / ToolActive / SketchEdit2D / CamInspect)
│   ├── viewport/
│   │   ├── ThreeSceneManager.ts                 # Quản lý WebGL2Renderer, Lighting, ClippingPlanes & 6 lớp TCMS
│   │   ├── TcmsMeshBuilder.ts                   # Gắn BufferGeometry Zero-Copy, LineSegments2, Ghost & SLOD cache
│   │   ├── CadCameraController.ts               # Ortho/Persp Y-Up, MMB Orbit/Pan, 26-View Slerp & Normal-To 180°
│   │   ├── SelectionArbitrator.ts               # Bắt điểm 5 tầng < 1ms (MeshBVH + Screen-Space Edge + Select Other)
│   │   ├── ViewportGizmos.ts                    # Mũi tên kéo 3D (Extrude/Offset), hộp CropBox 6 mặt & thước Caliper
│   │   └── SketchCanvasOverlay.ts               # Lưới mặt phẳng Sketch 3D, vẽ nét 2D, kéo SolveSpace 60 FPS & DOF HUD
│   ├── tools/
│   │   ├── IWebInteractiveTool.ts               # Hợp đồng công cụ tương tác 4 nhịp phía trình duyệt
│   │   ├── ScanAndDatumTools.ts                 # Import STL, CropBox, Caliper, CleanIslands, FitPlane/Cyl/Stud, Slice
│   │   ├── SketchTools2D.ts                     # Line, Rect, Circle, Arc, SmartFit, Trim, Constraints & Dimensions
│   │   ├── SolidFeatureTools.ts                 # Bộ điều khiển chung cho 17 FeatureRegistry defs + Push-Pull
│   │   └── TubeAndNotchTools.ts                 # Route BentTube (cảnh báo MinClamp), CutWeld, 2-Click Notch, Gusset
│   ├── storage/
│   │   ├── OpfsProjectStore.ts                  # Lưu/khôi phục tự động .tcproj v3 trong OPFS (dự phòng IndexedDB)
│   │   └── FileImportExport.ts                  # Mở/tải xuống .tcproj, .stl (streaming), .step, .dxf, .ybc.json
│   └── ui/
│       ├── styles/                              # Biến màu Photo Booth Light Gray & Dark Sky + Layout 5 vùng
│       ├── AppShell5Zone.ts                     # Bố cục 5 vùng chuẩn 06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md
│       ├── TopWorkflowRibbon.ts                 # Vùng 1: 5 Tab tuyến tính + [SKETCH 2D] + Undo/Redo + Transport Switch
│       ├── LeftSceneBrowser.ts                  # Vùng 2: Cây Scans/Datums/Sketches/Bodies(B*)/Tubes(T*) + DFM Footer
│       ├── ViewportHudAndMiniBar.ts             # Vùng 3: Top HUD + ViewCube + Breadcrumb + Shapr3D Adaptive Mini-Bar
│       ├── FloatingCommandCard.ts               # Vùng 4: Tự sinh form từ FeatureRegistry Schema + PickSlot autoAdvance
│       ├── ParametricTimelineBar.ts             # Vùng 5: Timeline chips, Double-Click Edit, Suppress, Rollback Slider
│       └── ShortcutSearchModal.ts               # Hộp tìm lệnh nhanh phím [S], Confirm Pill [D] & Hộp kết nối Local WS
└── tests/
    ├── unit/                                    # Bộ kiểm thử Vitest (TcmsDecoder, Expressions, Arbitrator, Transports)
    └── e2e/                                     # Bộ kiểm thử Playwright trên trình duyệt thật (W2-T2 .. W2-T6)
```

---

### 2.2. Quản Lý Phụ Thuộc NPM Siêu Gọn & Plugin Vite Không Nhân Đôi File `.wasm`

1. **Khóa tối giản danh sách gói trong `apps/web-lite/package.json`:**
   - **`dependencies` (đúng `2` gói đồ họa 3D chuẩn công nghiệp, `0` UI framework cồng kềnh):**
     - `three` (`~0.170.0`): WebGL2 renderer, `BufferGeometry`, `LineSegments2` / `LineMaterial` / `LineSegmentsGeometry`.
     - `three-mesh-bvh` (`~0.8.0`): Cây BVH tăng tốc raycast tam giác `< 0.2 ms` cho `BREP` và `SLOD`.
   - **`devDependencies` (đúng `5` gói biên dịch & kiểm thử):**
     - `typescript` (`~5.7.2`), `vite` (`~6.0.5`), `vitest` (`~2.1.8`), `@playwright/test` (`~1.49.1`), `@types/three` (`~0.170.0`).
   - **Tổng dung lượng đĩa `apps/web-lite/node_modules/`:** `~95–115 MB` (`< 0.35%` dung lượng trống ổ `C:`), kích thước gói JS+CSS ứng dụng sau `vite build` (chưa tính `.wasm.br`) **`<= 380 KB` nén Brotli/Gzip**.
2. **Plugin Vite `tubecadWasmBridgePlugin()` trong `vite.config.ts` (`0` chép lặp `35 MB` lúc dev & tương thích mọi CDN tĩnh):**
   - Trong `vite dev` và `vite preview`: ánh xạ trực tiếp đường dẫn `/wasm/tubecad_kernel.mjs` và `/wasm/tubecad_kernel.wasm` sang thư mục gốc `../../out/wasm-sdk/dist/`. Nếu trình duyệt gửi header `Accept-Encoding: ..., br`, middleware đọc trực tiếp tệp nén sẵn `tubecad_kernel.wasm.br` (`5.764 MiB`) trả kèm `Content-Encoding: br`, `Content-Type: application/wasm` và `Cache-Control: public, max-age=31536000, immutable` (**tuyệt đối không gắn `Cross-Origin-Opener-Policy` hay `Cross-Origin-Embedder-Policy`**).
   - Trong `vite build`: sao chép nguyên vẹn `{tubecad_kernel.mjs, tubecad_kernel.wasm, tubecad_kernel.wasm.br}` vào `apps/web-lite/dist/wasm/` kèm tệp băm phiên bản `kernel-asset-manifest.json`. Trên các CDN hỗ trợ `.br` (`Cloudflare Pages` / `Nginx`), máy chủ trả `tubecad_kernel.wasm.br` với `Content-Encoding: br`; trên các host tĩnh không cho gắn header `.br` tùy chỉnh (`GitHub Pages`), `locateFile` giữ nguyên URL chuẩn `/wasm/tubecad_kernel.wasm` để trình duyệt tự tải bản nén Gzip mặc định của CDN mà không cần sửa 1 dòng cấu hình!

---

### 2.3. Hợp Đồng Giao Vận Kép `IKernelTransport` & Cơ Chế Gộp Kéo Chuột `60 FPS` (`Single-Slot Drag Conflation`)

Giao diện người dùng và toàn bộ công cụ CAD chỉ gọi duy nhất qua lớp điều phối `KernelTransportRouter` cài đặt `IKernelTransport` (bộ cấp phát ID khóa cứng miền nguyên dương 31-bit `nextReqId = (nextReqId % 0x7FFFFFFF) + 1` để khớp đồng thời `uint32_t` của `_tc_stl_stream_push`, `qint64` của JSON-RPC và `uint64_t` của `TCMS/TCEX/TCSB`):

```typescript
export type TransportKind = 'wasm-worker' | 'local-ws';

export interface KernelBinaryAttachment {
  readonly kind: 'TCMS' | 'TCEX_STEP' | 'TCEX_DXF';
  readonly rpcRequestId: number;
  readonly buffer: ArrayBuffer; // Đã chuyển quyền sở hữu O(1) qua Transferable hoặc WebSocket binaryType='arraybuffer'
}

export interface KernelRpcResponse<T = unknown> {
  readonly id: number;
  readonly result?: T;
  readonly error?: { code: number; message: string; data?: { errorCode?: string } };
  readonly binaryAttachment?: KernelBinaryAttachment;
}

export interface IKernelTransport {
  readonly kind: TransportKind;
  readonly isConnected: boolean;

  call<T = unknown>(method: string, params?: Record<string, unknown>): Promise<KernelRpcResponse<T>>;

  // Hàng đợi gộp 1 khe cho sự kiện kéo 60–120 Hz (Sketch drag, Extrude depth gizmo, LiveSection drag):
  // Nếu Worker đang bận giải khung kéo #k, các khung #k+1..#k+m được gộp giữ lại DUY NHẤT khung mới nhất #k+m!
  callConflatedDrag<T = unknown>(
    channelKey: string,
    method: string,
    params: Record<string, unknown>
  ): Promise<KernelRpcResponse<T> | null>;

  streamStlFile(
    file: File,
    onProgress?: (loadedBytes: number, totalBytes: number, parsedTriangles: number) => void
  ): Promise<KernelRpcResponse<{
    finished: boolean;
    triangleCount: number;
    contentDigest64: string;
    vertexReallocCount: number;
    bvhBuilt: boolean;
    stateHash: string;
  }>>;

  dispose(): Promise<void>;
}
```

1. **Ghép cặp Nhị phân – Văn bản Không Mơ Hồ trên `LocalWorkerWsTransport` (`Binary-Before-Text`):**
   - Đặt `ws.binaryType = 'arraybuffer'`. Theo chuẩn [SPEC_WEB_P0.md](./SPEC_WEB_P0.md#L383), `WebSocketRpcServer` luôn đẩy khung `Opcode 0x2` (`TCMS` hoặc `TCEX`) **trước** khung `Opcode 0x1` (`JSON-RPC`).
   - Khi nhận `ArrayBuffer`: đọc `magic` 4 byte đầu; nếu `"TCMS"` đọc `rpcRequestId = Number(dv.getBigUint64(24, true))`, nếu `"TCEX"` đọc `formatEnum = dv.getUint16(6, true)` và `rpcRequestId = Number(dv.getBigUint64(8, true))`, lưu vào `pendingBinaryByReqId.set(rpcRequestId, attachment)`. Ngay khi khung JSON có cùng `id` tới, ghép cặp và trả về `Promise` tương ứng.
   - Khi truyền luồng STL qua `LocalWorkerWsTransport`: cắt từng mảnh `16 MiB` từ `File.slice()`, đóng khung nhị phân `TCSB v1` (`24B` header `"TCSB" + streamId + rpcRequestId + chunkIndex` + payload) gửi qua `ws.send(tcsbBuffer)`.
2. **Chuyển mạch Sống Không Mất Dữ Liệu (`Seamless Live Handoff: Wasm Worker <-> Local Companion WS`):**
   - Người dùng có thể mở hộp thoại **`⚡ Local Companion (Heavy Scan)`** trên Header, dán chuỗi `ws://127.0.0.1:<port>/?token=<secret>` in ra từ `tubecad_worker.exe --mode=web-ws --port=0`:
     1. Router gọi `currentTransport.call('workspace.serialize', { schemaVersion: 3 })` lấy `{ projectJson, stateHash }`.
     2. Khởi tạo `LocalWorkerWsTransport`, xác thực kết nối bằng `ping`, gọi `newTransport.call('workspace.load', { projectJson, returnSceneTcms: true })`, đối chiếu `stateHash` khớp `100%`, rồi chuyển con trỏ `activeTransport` sang `local-ws` mà không mất bất kỳ Sketch, Solid hay Tube nào!
     3. Nếu socket `local-ws` rớt mạng đột xuất, Router tự động dựng lại phiên trên `WasmWorkerTransport` từ bản lưu `OPFS` gần nhất và hiển thị thông báo khôi phục rõ ràng.

---

## 3. Động Cơ Kết Xuất `Three.js WebGL2` Không Sao Chép, Camera `Y-Up` & Bắt Điểm `< 1 ms` (`SelectionArbitrator`)

### 3.1. Kiến Trúc Kết Xuất Theo Nhu Cầu (`On-Demand Render`), 6 Lớp `TCMS v1` Không Sao Chép & Kỷ Luật GPU

`ThreeSceneManager` khởi tạo `THREE.WebGLRenderer({ antialias: true, powerPreference: 'high-performance', logarithmicDepthBuffer: false, stencil: false })` với `renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 1.5))` (chống quá tải băng thông fill-rate trên iGPU `Intel HD Graphics 520`), bật `localClippingEnabled = true`, ánh sáng Studio 3 điểm chuẩn CAD (Key + Fill + Rim bám theo hướng camera), vận hành bằng **vòng lặp vẽ theo cờ bẩn (`requestRender()` On-Demand Dirty-Flag Loop — chỉ gọi `renderer.render()` khi camera xoay/zoom, nhận gói `TCMS` mới, đổi hover/selection hoặc đang chạy hoạt ảnh Slerp `220 ms`, tự động hạ về `0` draw call lúc đứng yên để nhường `100%` CPU/RAM cho Web Worker!)**, và phân tách rạch ròi 6 nhóm `THREE.Group`:

1. **Lớp 1 — Khối Đặc & Khung Ống B-Rep (`brepGroup` từ mục `"BREP"`):**
   - Khởi tạo **Zero-Copy** `new THREE.BufferAttribute(brep.positions, 3)`, `new THREE.BufferAttribute(brep.normals, 3)` và `geometry.setIndex(new THREE.BufferAttribute(brep.indices, 1))`.
   - **Tô màu theo chỉ số đỉnh thực của từng mặt (`Vertex-Indexed Face Color`):** Cấp phát `colors = new Float32Array(brep.vertexCount * 3)`; với mỗi `FaceSlotRecord`, duyệt `k` từ `firstTriangle * 3` đến `(firstTriangle + triangleCount) * 3 - 1`, lấy **`const vi = brep.indices[k]!`** và ghi `(r, g, b)` giải mã từ `rgba8Color` vào `colors[vi * 3 .. vi * 3 + 2]` (an toàn tuyệt đối vì `WebSceneTessellator` tách riêng tập đỉnh cho từng `TopoDS_Face`, phân biệt tức thì thân thép chuẩn `#60A5FA` và ống cảnh báo đỏ vi phạm `Min Clamp` `#EF4444`).
   - **Phân vùng hiển thị & làm mờ thân gốc qua mảng 2 vật liệu (`geometry.groups`):** Gắn `[opaqueCadMat, ghostSupersededMat]` (cả hai bật `vertexColors: true, polygonOffset: true, polygonOffsetFactor: 1.0, polygonOffsetUnits: 1.0` trên `MeshStandardMaterial` để nhường chiều sâu cho đường cạnh B-Rep thật **`0` z-fighting**; riêng `ghostSupersededMat` đặt `transparent: true, opacity: 0.18, depthWrite: false`). Dùng `geometry.addGroup(...)` theo từng `EntityRecord` để ẩn tức thì thân bị tắt mắt `👁` hoặc làm mờ thân gốc đang có bản nháp trong `"GPRE"` mà không dựng lại `BufferGeometry` hay `MeshBVH`!
2. **Lớp 2 — Đường Cạnh Tô-pô B-Rep Thật (`bedgGroup` từ mục `"BEDG"`):**
   - Nạp thẳng `bedg.segmentPositions` (`float32[segmentCount * 6]`) vào `LineSegmentsGeometry.setPositions(bedg.segmentPositions)` kết xuất bằng `LineSegments2` + `LineMaterial({ linewidth: 1.35, worldUnits: false, resolution })`.
   - Đảm bảo **`0` đường chéo lưới tam giác giả** trên mặt phẳng/mặt cong và **`0` đường sinh seam dọc thân trụ** (đã lọc chính xác bằng `BRep_Tool::IsClosed(edge, face)` ở C++).
3. **Lớp 3 — Bản Xem Trước Bán Trong Suốt `Ghost Preview` (`ghostGroup` từ mục `"GPRE"`):**
   - Giải mã từ độ lệch tương đối `gpreEntry.byteOffset + gh.brepByteOffset` / `bedgByteOffset`; kết xuất `GPRE.brep` (`opacity: 0.58, transparent: true, depthWrite: false`) màu xanh Fusion (`#38BDF8`) khi đùn/thêm vật liệu hoặc màu đỏ cam (`#F87171`) khi cắt lỗ / khoét ngàm ống (`isCutGhost == 1`), kèm viền `GPRE.bedg` sáng rõ, đồng thời chuyển các thân gốc trùng `(isTubeMember, objectId)` trong `BREP` sang `ghostSupersededMat` theo Quy tắc Cạm bẫy #4.
4. **Lớp 4 — Phác Thảo `Sketch 2D` Trên Mặt Phẳng 3D Bất Kỳ (`sketchGroup` từ mục `"SK2D"`):**
   - Đường nét (`Line`, `Circle`, `Arc`) vẽ qua `LineSegments2` theo màu trạng thái ràng buộc của SolveSpace: xanh dương `#2563EB` (còn bậc tự do `DOF > 0`), đen than `#1E293B` (`DOF == 0` Fully Defined), cam nét đứt `#F59E0B` (`Construction`), đỏ `#EF4444` (`Overconstrained` xung đột).
   - Điểm nút `TcmsSketchPointRecord` vẽ bằng điểm tròn sắc nét trên màn hình (gốc `Sketch Origin (0,0)` màu đỏ hồng tâm, điểm thường màu xanh/đen, đầu mút hở sáng cam).
   - Miền kín `profileVertices` + `profileIndices` kết xuất bằng `THREE.MeshBasicMaterial({ color: 0x38bdf8, opacity: 0.22, transparent: true, side: THREE.DoubleSide, depthWrite: false })` giúp kỹ sư nhìn thấy ngay miền kín đã khép và click chọn `Selected Contours`.
5. **Lớp 5 — Hệ Chuẩn `Datums` & Vết Cắt Sống `LiveSection` (`datumGroup` từ mục `"DATM"`):**
   - Các `ReferencePlane` (`Front`, `Top`, `Right` và các mặt chuẩn nghiêng trích từ STL — đọc trực tiếp từ mục nhị phân `"DATM"` vì `capture_snapshot` mức `Standard` lược bỏ 3 mặt mặc định) vẽ khung chữ nhật bán trong suốt vàng hổ phách (`#F59E0B`, `opacity: 0.14`) kèm nhãn góc; `DatumPoint` vẽ tâm chữ thập 3D; `DatumAxis` vẽ đường tâm chấm gạch; `liveSectionSegments` vẽ đường giao tuyến STL màu đỏ gạch nổi bật (`#F97316`, `linewidth: 2.2` px).
6. **Lớp 6 — Lưới Tham Chiếu `STL Scan LOD` (`scanGroup` từ mục `"SLOD"`):**
   - Gắn `lodPositions`, `lodNormals`, `lodIndices` không sao chép + ma trận `scanTransformColMajor4x4`, dùng vật liệu Lavender/Slate (`#9B6EF3` ở `Dark Sky` / `#8B5CF6` dịu ở `Photo Booth`) có thanh trượt **`STL Opacity (5% .. 100%)`** trực tiếp trên HUD (`0 ms` cập nhật uniform + `requestRender()`).
   - **Tự động cắt bỏ phần vỏ STL chắn trước mặt khi vẽ Sketch (`Auto-Clip Foreground`):** Khi vào `SketchEdit2D` trên mặt phẳng $(O, \mathbf{n})$ và bật nút `Auto-Clip Foreground` trên HUD, `stlLodMesh.material.clippingPlanes = [new THREE.Plane(normalTowardSketchBack, constant)]` cắt sạch phần lưới STL nằm giữa mặt phẳng Sketch và camera hoàn toàn bằng GPU Fragment Shader (`0 ms` CPU)!
7. **Kỷ luật Giải phóng Tài nguyên WebGL2 (`Zero GPU Memory Leak`):**
   - Trước mỗi lần thay thế bất kỳ lớp nào trong 6 lớp trên, `TcmsMeshBuilder` gọi tường minh `geometry.disposeBoundsTree?.()` và `geometry.dispose()` trên buffer cũ; kiểm chứng tự động qua `renderer.info.memory.geometries` không tăng tịnh tiến sau 50 chu kỳ sửa tham số liên tiếp.

---

### 3.2. Bộ Điều Khiển Camera Chuẩn Cơ Khí (`Orthographic` / `Perspective`, `ViewCube` 26 Hướng & `Normal-To`)

`CadCameraController.ts` hiện thực chính xác toán học định hướng của [ViewOrientationMath.h](../../libs/TubeCAD.Model/include/TubeCAD/Model/Core/ViewOrientationMath.h):
- **Chuyển đổi mượt `Orthographic <-> Perspective`:** Giữ nguyên bề rộng trường nhìn tại điểm hội tụ `focalPoint` (`orthoHalfHeight = perspDistance * Math.tan(fovRad / 2)`) để vật thể không bị nhảy kích thước khi chuyển chế độ chiếu.
- **Chuột & Bàn di chuột (Hỗ trợ chuyển đổi Preset `SOLIDWORKS` / `Fusion 360`):**
  - *Preset SOLIDWORKS:* `MMB Drag` = Orbit tự do không khóa cực (Trackball/Turntable lai), `Ctrl + MMB Drag` = Pan, `Wheel` = Zoom bám đúng tia dưới vị trí con trỏ chuột.
  - *Preset Fusion 360:* `Shift + MMB Drag` = Orbit, `MMB Drag` = Pan, `Wheel` = Zoom tại con trỏ.
- **`ViewCube` Góc Trên Phải & Bảng 26 Hướng (`Spacebar`):** Hỗ trợ đủ 6 mặt chính (`Front`, `Back`, `Top`, `Bottom`, `Left`, `Right`), 12 cạnh vát `45°`, 8 góc trục đo (`Isometric` / `Dimetric` / `Trimetric`), và 2 nút xoay mặt phẳng màn hình `±90°`, nội suy quaternion mượt trong `220 ms`.
- **Phím `N` / Nút `Normal To` (Chuẩn `INS-SW-01 F03`):** Bấm lần 1 trên mặt phẳng Sketch / `DatumPlane` / mặt phẳng `"B1.F*"` xoay camera nhìn vuông góc vào `+Normal` (trục ngang màn hình trùng `+uAxis`); bấm liên tiếp lần 2 trên cùng đích tự động lật `180°` sang `-Normal` đồng thời đảo ngang `-uAxis` để trục đứng `ViewUp` không bị lộn ngược!

---

### 3.3. Thuật Toán Bắt Điểm 5 Tầng `< 1 ms` (`SelectionArbitrator`) & Tô Sáng $O(1)$ Không Dựng Lại Lưới

Trên mỗi sự kiện `pointermove` (giới hạn theo `requestAnimationFrame`) và `pointerdown`, `SelectionArbitrator.ts` chạy chuỗi lọc mặt nạ `SelectionMask` + xếp hạng 5 tầng ưu tiên đồng nhất với [SelectionArbitrator.h](../../libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionArbitrator.h) trong ngân sách **`< 1.0 ms`**:

1. **Tầng 1 (Ưu tiên cao nhất — Gizmo Handles):** Kiểm tra giao cắt tia với các tay cầm điều khiển 3D đang mở (mũi tên kéo chiều sâu `Extrude` / `OffsetFace`, 6 tay cầm mặt `CropBox`, tay cầm trượt `LiveSection`).
2. **Tầng 2 (`<= 10 px` màn hình — Điểm chuẩn & Đỉnh):** Chiếu tọa độ `TcmsSketchPointRecord` (gồm cả `Sketch Origin id=0`), `TcmsDatumPointRecord` và các nút giao/đầu mút ống lên không gian pixel màn hình; chọn điểm gần con trỏ nhất trong bán kính `10 px`.
3. **Tầng 3 (`<= 8 px` màn hình — Đường cạnh B-Rep `"BEDG"`, Nét Sketch & Trục Datum):**
   - Khi nhận gói `"BEDG"`, tính sẵn hộp bao 3D `Float32Array(edgeSlotCount * 6)` cho từng `EdgeSlot` (`edgeSlotCount` chỉ vài chục đến vài trăm cạnh).
   - Lúc di chuột: loại nhanh `> 95%` `EdgeSlot` nằm ngoài hình trụ tia `rayDistToBox > worldPerPixel * 8.0` trong `< 0.05 ms` (bỏ qua các thân đang bị ẩn mắt `👁`); chỉ chiếu các đoạn thẳng `[firstSegment .. firstSegment + segmentCount)` của các cạnh ứng viên sang tọa độ pixel 2D để tính khoảng cách vuông góc `d_px <= 8.0`, đồng thời kiểm tra chiều sâu `z_ndc` không bị khuất sau mặt `BREP` quá dung sai `depthOcclusionBias` (trừ khi bật chế độ `X-Ray` hoặc `Select Other`).
   - Kết quả tra ngược $O(1)$: `edgeSlotIdx = bedg.segToEdgeSlot[bestSegIdx]` $\rightarrow$ `handle = strings[edgeSlots[edgeSlotIdx].handleStrId]` (ví dụ **`"B1.E5"`**, **`"T2.E3"`**).
4. **Tầng 4 — Miền Kín Sketch, Mặt B-Rep `"BREP"` & Mặt Chuẩn `"DATM"`:**
   - Bắn tia qua cây `MeshBVH` (`three-mesh-bvh`) gắn sẵn trên `brepMesh.geometry` (bỏ qua tam giác thuộc thân đang ẩn mắt `👁`, `< 0.2 ms`):
     $$\text{slotIdx} = \text{brep.triToFaceSlot}[\text{hit.faceIndex}], \qquad \text{handle} = \text{strings}[\text{faceSlots}[\text{slotIdx}].\text{handleStrId}] \quad (\text{ví dụ } \texttt{"B1.F3"}, \texttt{"T1.F1"})$$
   - Nếu `entityFlags & 1` (`isTubeMember`), công cụ `2-Click Notch` hoặc `Corner Gusset` nhận ngay cả định danh ống `T1` (`objectId`) lẫn tọa độ điểm chạm 3D `pickPoint` (để biết giữ đầu nào của ống nhánh!).
5. **Tầng 5 (Thấp nhất — Lưới STL Tham Chiếu, khóa bởi công tắc `🔒 Lock STL` trên HUD):**
   - Nếu `Lock STL == ON`, bỏ qua hoàn toàn `stlLodMesh` để kỹ sư click xuyên qua vỏ xe quét 3D chọn thẳng Bracket/Ống bên trong!
   - Nếu `Lock STL == OFF` (hoặc đang chạy công cụ Tab 1/Tab 2 `Fit Plane / Cylinder / Extract Stud / Caliper`): bắn tia nhanh lên `MeshBVH` của `stlLodMesh` để hiển thị vòng tròn tâm ngắm trực tiếp lúc rê chuột (`0` gọi RPC), và khi `pointerdown` gọi `scan.query_analytic({ queryType: "scan.raycast", seedPointWorld, directionWorld })` lấy tọa độ & pháp tuyến chính xác tuyệt đối trên `ImmutableRawMesh` `7.33M` tam giác!
6. **Tô sáng tức thì $O(1)$ (`Zero-Rebuild Highlight`) & Menu Chọn Xuyên Lớp (`Select Other`):**
   - Một `faceHighlightMesh` dùng chung **chính các `BufferAttribute` (`position`, `normal`, `index`) của `brepMesh`** chỉ cần gọi `faceHighlightGeo.setDrawRange(faceSlot.firstTriangle * 3, faceSlot.triangleCount * 3)` (`0` cấp phát bộ nhớ, `< 0.01 ms`!).
   - Nhấn giữ chuột trái `450 ms`, `Shift + O` hoặc `Alt + Click` bật danh sách **`Select Other`** (`selectOtherByRayDepth` chuẩn `INS-SW-05`) liệt kê toàn bộ các mặt/cạnh/ống/mặt phẳng nằm dọc theo tia nhìn sắp xếp theo khoảng cách từ gần đến xa (di chuột qua từng dòng làm sáng ngay đối tượng đó trên 3D).

---

## 4. Giao Diện 5 Vùng (`Photo Booth` & `Dark Sky`), `SchemaDriven FloatingCommandCard`, Sketch `60 FPS` & Toàn Chuỗi Thiết Kế W1 + W2

### 4.1. Khung Cửa Sổ 5 Vùng Đồng Nhất Ngữ Nghĩa Với `Desktop Pro` ([06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md](../scan-cad-ecosystem-spec/06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md))

Ứng dụng hỗ trợ chuyển đổi tức thì (không tải lại trang) giữa hai bảng màu chuẩn Autodesk HIG qua CSS Custom Properties: **`Photo Booth Light Gray`** (mặc định — Titlebar `#2D2D2D`, Ribbon `#F5F5F5`, nền 3D Studio chuyển sắc `#F8FAFC -> #E2E8F0`) và **`Dark Sky`** (`#2F3338` / nền 3D `#191E26`), bố trí cố định trên 5 vùng:

1. **Vùng 1 — `Top Header & 5 Linear Workflow Tabs`:**
   - **Thanh tiêu đề (`Header Bar`):** Mở/Lưu `.tcproj`, `Undo (Ctrl+Z)` / `Redo (Ctrl+Y)` (khóa sáng/mờ theo `undoDepth` / `redoDepth`), trạng thái lưu tự động `OPFS Saved ✓`, huy hiệu kênh hạt nhân **`🟢 Wasm Offline`** / **`⚡ Local WS (16-Thread)`**, nút chuyển giao diện `☀️/🌙`, và nút chờ `✨ AI Co-Pilot (Ctrl+K)` (sẵn khe cắm cho `Web-P3`).
   - **Dải 5 Tab quy trình tuyến tính:**
     `1. Scan Prep` $\rightarrow$ `2. Datum & Slice` $\rightarrow$ `3. 3D Part` $\rightarrow$ `4. Tube Frame` $\rightarrow$ `5. Inspect & Export`
     kèm tab ngữ cảnh màu xanh lá **`[✏️ SKETCH 2D]`** + nút nổi **`✓ Finish Sketch`** tự kích hoạt ngay khi vào chế độ phác thảo 2D.
2. **Vùng 2 — `Left Unified Scene Browser` + `DFM Live Status Footer`:**
   - Cây đối tượng hợp nhất đồng bộ hai chiều với vùng 3D (`Hover` / `Click` trên cây làm sáng ngay đối tượng trên 3D và ngược lại; nút mắt `👁` bật/tắt hiển thị từng mục):
     - `Scans` (hiển thị tên tệp STL, số tam giác gốc & trạng thái `CropBox` / `Islands Hidden`)
     - `Reference Datums` (`Front (XY)`, `Top (XZ)`, `Right (YZ)` + các `DatumPlane_*`, `DatumPoint_*`, `DatumAxis_*` trích từ STL)
     - `Sketches` (hiển thị đúng `name`, trạng thái `consumed`, kèm huy hiệu `DOF = 0` xanh lá, `DOF = k` xanh dương, hoặc `⚠️ Conflict` đỏ; nháy đúp gọi `sketch.get_state` mở ngay chế độ sửa Sketch)
     - `Solid Bodies` (`B1 .. Bn` kèm thể tích $\text{mm}^3$)
     - `Tube Members` (`T1 .. Tm` phân biệt biểu tượng `BentTube` / `CutWeldMember`, huy hiệu `Notched` hoặc cảnh báo đỏ `Min Clamp!`)
   - **Chân cột (`DFM Live Status`):** Hiển thị trực tiếp điểm `VerifierLoop` (`R_total / 10.0`) và danh sách cảnh báo gia công từ `structuredDiagnostics` (click vào cảnh báo tự động phóng camera tới thân/ống bị lỗi!).
3. **Vùng 3 — `Center WebGL2 Viewport` + `Top HUD` + `On-Canvas Adaptive Mini-Bar`:**
   - **HUD nổi sát mép trên:** Thanh trượt `STL Opacity %`, nút `🔒 Lock STL`, `📦 Crop Box`, `✂️ Live Slice`, `👁️‍🗨️ Auto-Clip Foreground`, `📏 Measure`, và `Ortho / Persp`.
   - **`SelectionBreadcrumbBar` (góc dưới trái):** Hiển thị rõ chuỗi phân cấp đang chọn (ví dụ: `Solid B1 › Face B1.F3 (Plane, 2400 mm²)` hoặc `Tube T1 (Ø48.3×3.0) › Edge T1.E2`).
   - **Menu ngữ cảnh nổi kiểu Shapr3D (`Adaptive Mini-Bar` cách con trỏ `24 px` khi chọn ở `Idle3D`):**
     - Chọn `DatumPlane` hoặc mặt phẳng `"B*.F*"`: `[✏️ Sketch Here]  [✂️ Live Slice]  [⇅ Offset Plane]`
     - Chọn miền kín `Closed Sketch Profile`: `[⬆ Extrude]  [⬇ Cut-Extrude]  [🔄 Revolve]`
     - Chọn cạnh `"B*.E*"`: `[╭ Fillet]  [⟋ Chamfer]`
     - Chọn mặt đặc `"B*.F*"`: `[↔ Offset Face]  [◎ Hole Wizard]  [殼 Shell]`
     - Sau Click 2 của `2-Click Notch`: **`[⇄ Flip Keep]  [Cope | Miter]  [Gap: 0.0 mm]  [Laser: ID | OD]`**
   - **Phím tắt thao tác nhanh:** `[S]` mở hộp tìm kiếm lệnh nhanh tại con trỏ (`ShortcutSearchModal`); `[D]` hoặc góc phải trên con trỏ hiện viên thuốc xác nhận nhanh **`[✓ OK | ✕ Cancel]`** (`Confirm Pill`); `Enter` = Commit; `Esc` = Hủy công cụ / Bỏ chọn.
4. **Vùng 4 — `SchemaDriven FloatingCommandCard` (Góc trên phải Viewport — Tự ẩn khi ở `Idle3D`):**
   - Không viết tay form rời rạc cho từng lệnh Solid: đọc trực tiếp `featureSchema` từ `workspace.get_catalogs` để tự dựng giao diện chuẩn cho toàn bộ `17` `IFeatureDefinition` và các công cụ Scan/Tube!
5. **Vùng 5 — `Bottom ParametricTimelineBar` + `Guided Prompt Bar`:**
   - Xếp tuần tự các bước lịch sử (`DatumPlane`, `Sketch`, `Solid Features`, `Tube Domain Ops`) kèm **thanh kéo `Rollback Bar`** (gửi `SetRollbackIndexOp` + `returnSceneTcms: true`).
   - **Nháy đúp (`Double-Click`) vào bất kỳ Feature nào trên Timeline:** Tự động nạp `canonicalParams` hiện tại của feature đó vào `FloatingCommandCard` ở chế độ **`Edit Feature`**, hiển thị `GhostPreview` trực tiếp khi đổi số và phát `UpdateFeatureParamsOp` khi nhấn `Enter` (`TopoRef v2` tự động tái phân giải toàn bộ các bước con phía sau!). Click chuột phải trên chip hỗ trợ `Suppress / Unsuppress` (`SetSuppressedOp`) và `Delete` (`DeleteFeatureOp`).

---

### 4.2. Đặc Tả `SchemaDriven FloatingCommandCard` & Bộ Tính Biểu Thức Có Đơn Vị (`ParamExpressionEvaluator`)

1. **Ánh xạ đầy đủ 13 kiểu `ParamKind` ([ParamTypes.h](../../libs/TubeCAD.Model/include/TubeCAD/Model/Parametric/ParamTypes.h)) & Quy tắc `Create` vs `Edit` (`editableInCard`):**
   - **Quy tắc sống còn về cờ `editableInCard` trong [FeatureDefsModifyAndBody.cpp](../../libs/TubeCAD.Model/src/Parametric/FeatureDefsModifyAndBody.cpp) & [FeatureDefsEdgeAndHole.cpp](../../libs/TubeCAD.Model/src/Parametric/FeatureDefsEdgeAndHole.cpp):** Trong C++, `editableInCard == false` đánh dấu các tham số neo cấu trúc (như `sketchId`, `baseFeatureId`, `targetBodyId`, `edgeRefs`, `faceRef`, `openFaceRefs`, `splitPlane`, `Pattern3D.mode`, `HoleWizard.entryPointsWorld`) **chỉ khóa lại ở chế độ `Edit Feature`**, còn ở chế độ **`Create Feature`** toàn bộ các trường chọn đích/tô-pô/chế độ này **BẮT BUỘC hiển thị và cho phép chọn**! Riêng các trường chỉ số nội bộ kế thừa (`faceIndex` khi đã có `faceRef`, `openFaceIndices` khi đã có `openFaceRefs`, `upToBodyBrepZ`) luôn ẩn trên thẻ lệnh; đồng thời với `Fillet`/`Chamfer`, khi `filletAllEdges`/`chamferAllEdges == false` thì `edgeRefs` bắt buộc có `>= 1` cạnh dù `minPickCount` mặc định bằng `0`.
   - `TopoRefSlot` / `TopoRefList` / `ObjectIdRef` (có `topoMask != 0`): Render thành **`PickSlotField`** có viền xanh active, đếm số lượng đã chọn, nút xóa `×` từng mục và **`autoAdvance = true`**. *Lưu ý định danh thân đặc:* Khi chọn thân `"B1"` cho trường `ObjectIdRef` có `topoMask = SolidBody` (`targetBodyId` / `baseFeatureId`), thẻ lệnh **bắt buộc gửi chuỗi định danh `{ kind: "ObjectIdRef", val: "B1" }`** (thay vì `bodyId` nguyên thô) để [BRepTopologyHandleResolver.cpp](../../libs/TubeCAD.Workspace/src/BRepTopologyHandleResolver.cpp#L52-L106) tự phân giải chính xác sang `ownerFeatureId` (hoặc tự suy diễn thân cha từ `edgeRefs`/`faceRef`)!
   - `Plane3D` (`splitPlane`, `mirrorPlane`, `fromPlane`, `toPlane`): Render thành `PlanePickField` nhận trực tiếp một `DatumPlane` từ mục `"DATM"` hoặc bất kỳ mặt phẳng B-Rep `"B*.F*"` nào (tự trích `(origin, normal, uAxis)` từ `DATM` / `brepWingedGraph`).
   - `Vec3ListMm` + `Vec3Mm` (`HoleWizard.entryPointsWorld` + `holeAxis`): Render thành `SurfacePointMultiPickField` — click lên mặt phẳng khối `"B1.F*"` (hoặc bắt dính đồng tâm `DatumPoint` / tâm cung tròn) để thêm điểm đặt lỗ và tự gán `holeAxis = -faceNormal`, kèm công tắc hiển thị hình trụ bóng mờ kiểm tra đầu khẩu `socketLengthMm`!
   - `ObjectIdList` (`selectedProfileIndices`): Cho phép click chọn nhiều miền kín `SK2D` trên mặt Sketch.
   - `LengthMm` / `AngleDeg` / `Integer`: Render thành **`NumericExprField`** kèm nhãn đơn vị (`mm` / `deg`), nút bước `± step`, kéo trượt tinh chỉnh và bộ giải biểu thức tại chỗ.
   - `EnumChoice` & `Boolean`: Render thành `SegmentedToggle` ($\le 4$ lựa chọn) / `Select` dropdown (`> 4` lựa chọn) và `Toggle Switch`.
2. **Bộ giải biểu thức số học có đơn vị `ParamExpressionEvaluator.ts` (`0` `eval()`, đối xứng `100%` từng ký tự với `ParamExpression::evaluateInUnit` C++ sau `W2-0`):**
   - Bộ phân tích cú pháp đệ quy xuống (`Recursive-Descent Parser`) hỗ trợ `+`, `-` (cả một ngôi lẫn hai ngôi), `*`, `/`, ký hiệu khoa học `1e-3`, ngoặc đơn `(...)`, hằng số `pi` / `PI`, và hậu tố đơn vị tách biệt nghiêm ngặt theo miền tham số:
     - **Miền chiều dài (`defaultUnit = "mm"`, từ chối `deg`/`rad`):** `mm` (`× 1`), `cm` (`× 10`), `m` (`× 1000`), **`um` (`× 0.001`)**, `in` / `inch` / `"` (`× 25.4`), `ft` (`× 304.8`). Ví dụ: gõ `"48.3 / 2 + 1.5 mm"` $\rightarrow$ `val = 25.65`, `"500 um"` $\rightarrow$ `val = 0.5`, đồng thời **giữ nguyên chuỗi công thức gốc trong trường `expr`** của `ParamValue` (`{ kind: "LengthMm", val: 25.65, expr: "48.3 / 2 + 1.5 mm" }`) để khi mở lại `Edit Feature` trên cả Web lẫn Desktop vẫn thấy đúng công thức đã nhập!
     - **Miền góc (`defaultUnit = "deg"`, từ chối đơn vị chiều dài):** `deg` / `°` (`× 1`), `rad` (`× 180 / Math.PI`, ví dụ `"pi / 4 rad" === 45`).
   - Nếu biểu thức sai cú pháp, trộn lẫn đơn vị chiều dài vào ô góc (hoặc ngược lại), chia cho `0`, hoặc ra `NaN/Inf`: ô nhập viền đỏ tức thì, hiển thị lý do lỗi và khóa nút `OK` trước khi gửi xuống Worker.
3. **Chu trình `Live Shaded GhostPreview` có khử rung (`Debounced / Conflated Preview`):**
   - Ngay khi đủ các `PickSlot` bắt buộc, mọi thay đổi tham số hợp lệ trên thẻ lệnh hoặc kéo mũi tên Gizmo 3D tự động gửi `workspace.stage_or_commit({ stageMode: "GhostPreview", returnSceneTcms: true, includeStlLod: isScanDomainOp, transaction })` qua `callConflatedDrag`.
   - Phản hồi `verifyReport` cập nhật trực tiếp dải **`LiveMetricBanner`** ngay trong thẻ lệnh (thể tích thay đổi $\Delta V$, trạng thái `BRepCheck`, cảnh báo va chạm đầu khẩu `Wrench Clearance` hoặc cảnh báo đỏ `Min Clamp Violation`). Nhấn `Enter` gửi `stageMode: "CommitUndoable"`; nhấn `Esc` xóa sạch `GhostPreview` (`workspace.tessellate_scene` với `includeGhostPreview: false` và `includeStlLod: wasScanPreview` để khôi phục cả `SLOD` nếu vừa xem trước phép cắt/xoay lưới STL!).

---

### 4.3. Phác Thảo `Sketch 2D` `60 FPS` Trên Mặt Phẳng Nghiêng Bất Kỳ & Gộp Giao Dịch Kéo (`dragCoalesced`)

1. **Vào hoặc Mở sửa Sketch (`Enter / Edit Sketch`):**
   - *Tạo mới:* Chọn `Front / Top / Right`, một `DatumPlane_*` trích từ STL, hoặc mặt phẳng B-Rep `"B1.F*"` $\rightarrow$ bấm `[✏️ Sketch Here]` phát `CreateSketchOp` (`supportKind: "ReferencePlane"` hoặc `"SolidFace"` kèm `hostFaceHandle: "B1.F*"` tự nâng cấp lên **`TopoRef v2`**).
   - *Mở sửa Sketch cũ:* Nháy đúp `Sketch` trên `LeftSceneBrowser` hoặc `Timeline` $\rightarrow$ gọi `sketch.get_state({ sketchId })` (`< 0.2 ms`) lấy đầy đủ `{ plane, support, dof, conflictingConstraintIds, snapshot }` (chứa toàn bộ `points`, `lines`, `circles`, `arcs`, `constraints` và nhãn kích thước `dimensions`).
   - Camera xoay mượt `Normal-To` nhìn thẳng vào mặt phẳng Sketch $(O, \mathbf{u}, \mathbf{v}, \mathbf{n})$; nếu đang có lưới STL và bật công tắc trên HUD, tự động kích hoạt đường cắt lát cam `LiveSection` nằm ngay trên mặt phẳng Sketch cùng mặt cắt `Auto-Clip Foreground` ẩn phần vỏ STL chắn trước camera.
2. **Chiếu tia chuột xuống mặt phẳng 2D tổng quát (`0` giả định `Z = 0`):**
   - Mọi sự kiện chuột trên vùng 3D khi đang ở `SketchEdit2D` bắn tia $\mathbf{r}(t) = \mathbf{p}_0 + t\,\mathbf{d}$ cắt mặt phẳng $(O, \mathbf{n})$ của Sketch hiện hành:
     $$t = \frac{(\mathbf{O} - \mathbf{p}_0)\cdot \mathbf{n}}{\mathbf{d}\cdot \mathbf{n}}, \qquad \mathbf{P}_{\text{world}} = \mathbf{p}_0 + t\,\mathbf{d}, \qquad u = (\mathbf{P}_{\text{world}} - \mathbf{O})\cdot \mathbf{u}, \qquad v = (\mathbf{P}_{\text{world}} - \mathbf{O})\cdot \mathbf{v}$$
   - Hỗ trợ bắt dính tự động (`Auto-Snap` & `Auto-Constraint` có thể tạm tắt khi giữ `Ctrl`): bắt trùng gốc `(0,0)` / điểm mút (`Coincident`), gióng ngang/dọc theo $(\mathbf{u}, \mathbf{v})$ (`Horizontal` / `Vertical`), vuông góc (`Perpendicular`), tiếp tuyến (`Tangent`), và bắt điểm trực tiếp lên polylines của `Live Section` (`Smart Fit Line / Circle`).
3. **Bộ công cụ vẽ & ràng buộc `SolveSpace` đầy đủ:**
   - *Hình học:* `Line` (chuỗi liên tiếp, phím `[X]` chuyển sang nét gióng `Construction`), `Corner Rectangle` (tự sinh 4 nét + 2 `Horizontal` + 2 `Vertical`), `Center Rectangle`, `Center Circle`, `3-Point Arc`, `Trim / Delete Entity`, và `Smart Fit` từ vết cắt STL (`scan.live_section`).
   - *Ràng buộc & Kích thước (`ConstraintType` `0..13`):* `Coincident`, `Fixed`, `Horizontal`, `Vertical`, `Parallel`, `Perpendicular`, `Equal`, `PointOnLine`, `PointOnCircle`, `Tangent`, cùng `Smart Dimension` (`Distance`, `Angle`, `Radius`, `Diameter` — nháy đúp nhãn kích thước trên màn hình để gõ biểu thức `"80 / 2 + 5 mm"`!).
4. **Kéo thả trực tiếp `SolveSpace` ở `60 FPS` (`< 1.5 ms`) và Gộp `1` Mục Undo Duy Nhất:**
   - **`pointerdown` trên điểm/nét Sketch (`DOF > 0`):** Lấy `dragStartSnapshot` hiện hành của phiên `SketchEdit2D` (từ `sketch.get_state`).
   - **`pointermove` (`60–120 Hz`):** Gọi `transport.callConflatedDrag('sketch-drag', 'sketch.solve_drag', { sketchId, baseSnapshot: dragStartSnapshot, movedPoints: [{ id, x: u, y: v }], returnSk2dTcms: true })`.
     - Trong Worker Wasm, `sketch.solve_drag` giải hệ phương trình `SolveSpace` trên `SlvsLinearArena` trong **`< 0.5–1.5 ms`** (`0` tính lại khối 3D!), trả về gói `TCMS v1` siêu gọn chỉ chứa `"STRN" + "SK2D"` cập nhật ngay cả các đường nét lẫn miền kín tô bóng xanh trên `Three.js`!
   - **`pointerup`:** Nếu tọa độ giải cuối `lastSolvedSnapshot` khác `dragStartSnapshot`, gửi **đúng 1 lệnh `workspace.stage_or_commit`** (`stageMode: "CommitUndoable"`, `dragCoalesced: true`, `PatchSketchOp` mang `afterSnapshot: lastSolvedSnapshot`, `returnSceneTcms: true`) và cập nhật `currentSketchSnapshot = lastSolvedSnapshot`. Nhấn `Ctrl+Z` một lần duy nhất khôi phục trọn vẹn vị trí trước cú kéo (và tự động cập nhật lại mọi khối `Extrude` / `Fillet` phụ thuộc vào Sketch đó)!

---

### 4.4. Chuỗi Lệnh Đầy Đủ Trên 5 Tab Quy Trình, Offline PWA (`0` COOP/COEP) & Lưu Trữ `OPFS`

| Tab Quy Trình | Các Lệnh Tương Tác Hiện Thực Đầy Đủ (`0` Nút Giả / Dead Stub!) | Cổng RPC / `CadTransaction` Phía Dưới |
|---|---|---|
| **Tab 1: `Scan Prep`** | `Import STL Scan` (kéo-thả hoặc chọn file `.stl` tới `366+ MB`, thanh tiến độ theo mảnh `16 MiB`), `Import STEP Body` (thuần RAM qua `STEPControl_Reader::ReadStream`), `Workzone Crop Box` (kéo 6 mặt hộp 3D), `2-Point Caliper Scale`, **`3-2-1 Vehicle Alignment`**, **`Symmetry Plane ICP`**, `Clean Disconnected Islands`, `Reset Scan Transform`. | `streamStlFile`, `workspace.import_step_bytes`, `WorkspaceDomainOp` (`scan.crop_box`, `scan.caliper_scale`, `scan.align_321`, `scan.symmetry_plane`, `scan.clean_islands`, `scan.set_transform`). |
| **Tab 2: `Datum & Slice`** | `Fit Plane on STL` (báo trực tiếp `RMS mm` & số điểm `inlierCount`), `Fit Cylinder Axis`, **`1-Click Stud / Bolt Extractor`** (tự gợi ý cỡ ren `M6..M20` + sinh bộ đôi `DatumPoint + DatumAxis`), `Offset / Angle Plane`, `Live Section Slice` (trượt dọc pháp tuyến). | `scan.query_analytic` (`fit_plane`, `fit_cylinder`, `extract_stud`, `live_section`) $\rightarrow$ Commit thành `CreateDatumPlaneOp` / `scan.add_datum` / `scan.set_live_section`. |
| **Tab 3: `3D Part`** | `Create Sketch`, **`Extrude` (`Normal / Symmetric / TwoSides / UpToStl + Weld Gap / UpToBody`)**, `Cut-Extrude`, `Revolve`, `Cut-Revolve`, `Sweep`, `Loft`, `Rib`, **`Hole Wizard` (`M5..M20` + bóng mờ kiểm tra đầu khẩu `socketLengthMm`)**, **`Fillet`**, **`Chamfer`**, `Offset Face (Push-Pull)`, `Shell`, `Boolean`, **`Split Body` (`clampGapMm`)**, `Pattern / Mirror 3D`, `Move / Rotate Body`. | Điều khiển bởi `FloatingCommandCard` sinh tự động từ `17` `IFeatureDefinition` $\rightarrow$ `CreateFeatureOp` / `UpdateFeatureParamsOp` với nâng cấp tự động `"B*"` / `"B*.F*"` / `"B*.E*"` $\rightarrow$ `ownerFeatureId` & `TopoRef v2`. |
| **Tab 4: `Tube Frame`** | **`Route BentTube`** (chọn khuôn `TubeDieCatalog`, click chuỗi điểm `PI` 3D, tô đỏ `#EF4444` tức thì nếu đoạn kẹp `< minClampLengthMm`), **`CutWeldMember`** (ống thẳng 2 đầu), **`2-Click Quick Notch`** (chế độ lặp liên tục + `Adaptive Mini-Bar` `[Flip | Cope/Miter | Gap | Laser ID/OD]`, `pen == 0.000 mm`), **`Auto-Notch All`**, `Mirror Tube`, **`Corner Gusset` (+ `Tab & Slot`)**, `Tube End Cap`. | `WorkspaceDomainOp` (`tube.bent_member`, `tube.cut_weld_member`, `tube.notch`, `tube.auto_notch_all`, `tube.mirror`, `tube.corner_gusset`, `tube.end_cap`). |
| **Tab 5: `Inspect & Export`** | `3D Measure` (Khoảng cách $\Delta X,\Delta Y,\Delta Z, L$ / Góc / Đường kính 3 điểm), `Run DFM & Verifier Audit` (bảng chi tiết 5 Oracles xưởng + `R_total`), `YBC CNC Bend Table Viewer` (xem song song 3D + bảng `Feed Y / Rotate B / Bend C / CLR` và chiều dài phôi khai triển), `Save / Open .tcproj (v2/v3)`, **`Export STEP AP214`**, **`Export Flat Plate DXF R12 1:1`**, **`Export YBC JSON`**. | `sandbox.verify_candidate`, `workspace.serialize`, `workspace.load`, `workspace.export_step_bytes` (`TCEX`), `workspace.export_dxf_bytes` (`TCEX`), `workspace.export_ybc_json`. |

#### Thiết kế `Offline PWA` Không Cần `COOP/COEP` & Vòng Đệm Đôi `OPFS` Không Xóa File (`Zero-Delete Ping-Pong Autosave`):
1. **Zero-COOP/COEP Service Worker & Chuẩn Header `application/wasm` (`src/sw.ts`):**
   - Không dùng `SharedArrayBuffer`, chạy sạch trên mọi máy chủ tĩnh (`GitHub Pages`, `Cloudflare Pages`, `Nginx` nội bộ nhà xưởng, nhúng `<iframe>`) với `window.crossOriginIsolated === false`.
   - **Quy tắc chống lỗi giải nén kép trong `CacheStorage`:** `tubecad_kernel.mjs` gọi nội bộ `fetch(binaryFile)` + `WebAssembly.instantiateStreaming(response, imports)`. Khi mạng trực tuyến trả về luồng `.wasm` (đã được trình duyệt giải nén tự động từ `Content-Encoding: br`), `sw.ts` đọc `const rawWasm = await netResp.arrayBuffer()` (`28,975,939 B`, kiểm tra 4 byte đầu `\0asm`) và đóng gói lại thành **`new Response(rawWasm, { status: 200, headers: { 'Content-Type': 'application/wasm', 'Content-Length': String(rawWasm.byteLength) } })` (loại bỏ hoàn toàn header `Content-Encoding` cũ!)** trước khi lưu vào `CacheStorage` (`tubecad-wasm-v1` gắn khóa `abiContractSha256`). Từ lần mở thứ hai (kể cả khi rút dây mạng hoàn toàn), `instantiateStreaming` nhận đúng luồng `application/wasm` chuẩn và khởi tạo hạt nhân C++17 trong **`< 300 ms`**!
2. **Lưu Tự Động Nguyên Tử Bằng Vòng Đệm Đôi 2 Khe (`Zero-Delete Ping-Pong OPFS Ring` trong `OpfsProjectStore.ts`):**
   - Sau mỗi giao dịch `CommitUndoable`, `Undo` hoặc `Redo` (khử rung `600 ms`), ứng dụng gọi `workspace.serialize({ schemaVersion: 3 })` và ghi luân phiên vào **2 khe cố định** `autosave_slot_0.tcproj` / `autosave_slot_1.tcproj` trong **Origin Private File System (`navigator.storage.getDirectory()`)** (dùng `createWritable()` hoặc `createSyncAccessHandle()` trong Worker cho Safari 15.2+, tự hạ cấp mượt sang `IndexedDB` nếu trình duyệt chặn OPFS), rồi mới cập nhật con trỏ `autosave_meta.json` (`{ activeSlot: 0 | 1, stateHash, updatedAtIso }`).
   - **Hai lợi ích quyết định:** (a) Nếu trình duyệt sập điện đúng lúc đang ghi `slot_1`, `autosave_meta.json` vẫn trỏ về `slot_0` nguyên vẹn (`0%` nguy cơ hỏng file lưu!); (b) **Tuyệt đối không gọi `removeEntry()` hay xóa bất kỳ tệp tạm nào**, tuân thủ `100%` `brand-global.md`! Khi mở lại tab, ứng dụng tự động khôi phục khe hợp lệ mới nhất khớp `100%` `stateHash`.

---

## 5. Bộ Tiêu Chí Nghiệm Thu Tự Động Đa Tầng (`W2-T0` $\rightarrow$ `W2-T7` — Positive & Negative Controls)

Chặng `Web-P2` không chấp nhận kiểm tra thủ công bằng mắt đơn thuần; toàn bộ 8 cổng tự động dưới đây phải đạt **`100% PASS`**:

### `W2-T0`: Cổng Hạt Nhân Đệm `WebP2KernelBridgeTest` (`CTest #90` + Đối Xứng Wasm)
- **Positive Controls:**
  1. `sketch.get_state` & `sketch.solve_drag` trên `Sketch` nghiêng `37°` có 14 ràng buộc + kích thước trong một dự án đang chứa khối `B1` + 2 ống `T1, T2`: `sketch.get_state` trả đủ `SketchStateSnapshot` (`constraints`, `dimensions`, `plane`); `sketch.solve_drag` thực thi trong C++ **`< 1.5 ms`**, trả về gói `TCMS v1` chỉ chứa `"STRN" + "SK2D"` hợp lệ, **không làm thay đổi `computeWorkspaceStateHash()` của workspace gốc**, và khi commit `PatchSketchOp(dragCoalesced: true)` sau 20 bước kéo liên tiếp chỉ tạo **đúng `1` phần tử trên ngăn xếp Undo (`undoDepth == prev + 1`, `redoDepth == 0`)**.
  2. `GhostPreview` với `CreateDatumPlaneOp`, `CreateSketchOp`, `scan.set_live_section` và `scan.crop_box` (`includeStlLod: true`): gói `TCMS v1` trả về có `"SK2D"`, `"DATM"` và `"SLOD"` phản ánh đúng bản xem trước.
  3. `workspace.get_catalogs` trả đủ `17` `IFeatureDefinition`, `domainOpSchemas`, `tubeDies` (`TubeDieCatalog`) và `metricBolts` (`M5..M20`); `ParamExpression::evaluateInUnit` giải khớp `"pi / 4 rad" == 45.0` và `"500 um" == 0.5`.
  4. Các `WorkspaceDomainOp` mới (`scan.clean_islands` nén `hiddenMaskZ`, `scan.caliper_scale`, `scan.align_321`, `scan.symmetry_plane`, `scan.set_live_section`, `scan.add_datum` kể cả khi `hasState` ban đầu bằng `false`) và `workspace.import_step_bytes` (thuần RAM qua `STEPControl_Reader::ReadStream` `0` file tạm) thực thi, đổi `stateHash`, `Undo` & `Redo` khôi phục khớp `100%` `stateHash` giữa `Wasm` và `x64`.
- **Negative Controls:**
  1. Gọi `sketch.get_state` / `sketch.solve_drag` với `sketchId` không tồn tại trả lỗi `-32602`; đẩy điểm kéo gây xung đột quá định trả `conflictingConstraintIds` chính xác mà không ném ngoại lệ; biểu thức trộn đơn vị sai miền (`"10 deg"` cho `mm` hoặc `"5 mm"` cho `deg`) trả `std::nullopt`; truyền byte rác vào `workspace.import_step_bytes` trả lỗi `-32000` `ERR_STEP_IMPORT_FAILED`, giữ nguyên `stateHash`.

### `W2-T1`: Bộ Kiểm Thử Đơn Vị & Giao Thức `Vitest` (`apps/web-lite/tests/unit/`)
- **Positive & Negative Controls:**
  1. **`TcmsDecoder.test.ts`:** Kiểm chứng giải mã Zero-Copy (`positions.buffer === packetBuffer`), giải mã đúng kênh màu Little-Endian `0x60A5FAFF -> R=0x60, G=0xA5, B=0xFA, A=0xFF` ghi đúng theo chỉ số đỉnh `vi = indices[k]` (`0` tràn biên mảng `vertexCount * 3`), giải mã đúng độ lệch tương đối `gpreEntry.byteOffset + gh.brepByteOffset` của `"GPRE"` + phân nhóm `geometry.groups` 2 vật liệu, giữ nguyên `SLOD` khi gói mới không bật `HasSlod`, và từ chối sạch mọi gói hỏng (`magic` sai, `byteOffset % 8 !== 0`, tràn biên mảng).
  2. **`ParamExpressionEvaluator.test.ts` & `FloatingCommandCardSchema.test.ts`:** Kiểm chứng `"48.3 / 2 + 1.5 mm" === 25.65`, `"2 in - 0.8 mm" === 50.0`, `"500 um" === 0.5`, `"(90 - 37) deg" === 53`, `"pi / 4 rad" === 45`; chặn sạch chia cho `0`, ngoặc lệch, trộn chéo `"10 deg"` vào ô `mm`, đơn vị lạ (`"10 kg"`) và chuỗi mã độc (`"alert(1)"`); kiểm chứng thẻ lệnh hiển thị đầy đủ các trường `editableInCard == false` ở chế độ `Create` nhưng khóa đúng ở chế độ `Edit`, và đóng gói đích `SolidBody` dạng chuỗi `"B1"`.
  3. **`SelectionArbitrator.test.ts`:** Trên lưới tổng hợp `50.000` tam giác + `400` cạnh `BEDG`, thời gian phân giải trung vị **`< 0.5 ms` (`p99 < 1.0 ms`)**, ưu tiên đúng thứ tự `Gizmo > Point > Edge (<= 8px) > Face > STL`, ẩn cạnh khuất sau mặt đặc, bỏ qua thân ẩn `👁` và bỏ qua hoàn toàn STL khi `lockStl == true`.
  4. **`DragConflationQueue.test.ts`:** Bơm đồng thời `30` yêu cầu `callConflatedDrag` khi yêu cầu `#1` đang chạy và kiểm tra bộ đếm `rpcRequestId` 31-bit không tràn qua `0x7FFFFFFF`: xác nhận `#2..#29` được gộp bỏ an toàn và chỉ thực thi đúng `#1` rồi đến `#30` (`0` nghẽn hàng đợi!).

### `W2-T2`: `Playwright E2E` Trên Trình Duyệt Thật — Chuỗi `W1` (`Bracket Trên Nền STL Scan -> Edit Timeline`)
- Chạy thực tế trên `Google Chrome 158` (`channel: 'chrome'`, bật phần cứng WebGL2 D3D11 `--headless=new --use-angle=d3d11 --enable-webgl --ignore-gpu-blocklist` + Dedicated Web Worker nạp `tubecad_kernel.wasm.br`):
  1. Nạp trượt tệp STL lượn sóng qua luồng `Tab 1: Import STL` $\rightarrow$ xác nhận `SLOD` hiện lên màn hình 3D và cây `LeftSceneBrowser`.
  2. Chuyển sang `Tab 2`: thực hiện `Fit Plane` trên lưới STL (kiểm tra hiển thị `RMS mm` trên thẻ lệnh) $\rightarrow$ nhấn `Enter` tạo `DatumPlane_1` nghiêng + bật `Live Section Slice`.
  3. Bấm `[✏️ Sketch Here]` trên `DatumPlane_1`: xác nhận tab ngữ cảnh `[SKETCH 2D]` bật sáng, vẽ biên dạng bản mã chữ nhật có lỗ bu-lông, đặt ràng buộc kích thước biểu thức `"80 / 2 + 20 mm"` (`60 mm`), thực hiện thao tác **kéo chuột liên tục `25` bước `pointermove`** rồi nhả chuột $\rightarrow$ xác nhận `DOF == 0`, và bấm `Undo` (`Ctrl+Z`) xác nhận toàn bộ 25 bước kéo được gộp thành **đúng `1` bước Undo** (bấm `Redo` khôi phục lại).
  4. Chuyển sang `Tab 3`: chọn `Extrude` chế độ **`UpToStl`** với `Weld Gap = 1.5 mm` $\rightarrow$ xác nhận `GhostPreview` hiện lên rồi nhấn `Enter` sinh thân `B1` (`R_total == 10.0`).
  5. Click chọn trực tiếp cạnh 3D của `B1` trên `Three.js` canvas (`SelectionArbitrator` điền `"B1.E*"` vào `PickSlot`) $\rightarrow$ tạo `Fillet R3.0` + `Hole Wizard M10` (chọn điểm đặt lỗ trực tiếp trên mặt `"B1.F*"`).
  6. **Kiểm thử Lịch sử Tham số (`Timeline`):** Nháy đúp chip `Extrude` trên `ParametricTimelineBar`, đổi `Weld Gap` từ `1.5 mm -> 3.0 mm` và nhấn `Enter`: xác nhận `TopoRef v2` tái phân giải thành công, `Fillet R3.0` & `Hole Wizard M10` không bị gãy, `0` lỗi DFM, kéo thanh `Rollback Bar` lùi và tiến lại khôi phục đúng số mặt/thể tích.
  7. **Negative Control trên UI:** Nhập bán kính `Fillet R500` phi vật lý $\rightarrow$ banner lỗi đỏ hiện ngay trên `FloatingCommandCard`, ứng dụng không sập, hủy `Esc` giữ nguyên `stateHash` của `B1`.

### `W2-T3`: `Playwright E2E` — Chuỗi `W2` (`Roll Cage + Cảnh Báo Min Clamp + 2-Click Laser ID Notch + STEP/DXF/YBC`)
- Chạy trên trình duyệt thật:
  1. **Negative -> Positive DFM Control (`Min Clamp`):** Tại `Tab 4`, dựng `BentTube` `T1` (`Ø48.3 × 3.0, CLR 145, MinClamp 75`) cố tình có đoạn thẳng ngắn `35 mm < 75 mm` $\rightarrow$ xác nhận ống hiện **màu đỏ cảnh báo `#EF4444`** trên 3D và cảnh báo đỏ trong `DFM Live Status`; sửa lại tọa độ điểm `PI` đủ chiều dài kẹp $\rightarrow$ ống chuyển sang màu xanh thép chuẩn.
  2. Dựng ống nhánh `CutWeldMember` `T2` (`Ø42.4 × 2.6` góc `45°`), kích hoạt **`2-Click Quick Notch`**: click trực tiếp lên `T2` rồi click lên `T1` trên vùng 3D $\rightarrow$ xác nhận `On-Canvas Mini-Bar` `[⇄ Flip | Cope/Miter | Gap | ID/OD]` bật lên, chế độ `Laser: ID` (`InnerDiameter`) cho **`maxLaserInnerPenetrationMm === 0.000 mm`**, `R_total === 10.0`. Thêm bản mã góc `Corner Gusset` (`B2`).
  3. Tại `Tab 5: Inspect & Export`: xuất tải xuống cả 3 định dạng **`STEP AP214`** (`> 50 KB`, mở đầu bằng `ISO-10303-21;` chứa đủ `T1, T2, B2`), **`Flat DXF R12`** của tấm `B2` (`AC1009`, `$INSUNITS = 4`), và **`YBC.json`** (`T1` có bảng `ybcTable` hợp lệ, `T2` là `CutWeldMember` có `ybcTable: []` đúng chuẩn `DEC-SC-004`).

### `W2-T4`: `Playwright E2E` — Tương Thích Hai Chiều `100%` `.tcproj v3` & Chuyển Mạch Sống `Wasm <-> Local WS`
1. Lưu dự án hỗn hợp (`Bracket B1 + Roll Cage T1, T2 + Gusset B2`) từ trình duyệt ra tệp `.tcproj v3`, nạp tệp đó vào `tubecad_worker.exe` Windows x64: khẳng định **`webStateHash === desktopStateHash`** từng ký tự!
2. Khởi chạy nền `tubecad_worker.exe --mode=web-ws --port=0 --allowed-origin=http://127.0.0.1:4173`, dán URL kết nối vào hộp thoại **`⚡ Local Companion`** trên trình duyệt: xác nhận phiên làm việc chuyển mạch sống từ `wasm-worker` sang `local-ws` giữ nguyên `stateHash`; thử dán sai `token` xác nhận giao diện bắt lỗi `401` gọn gàng và giữ an toàn phiên `wasm-worker` hiện tại.

### `W2-T5`: `Playwright E2E` — `Offline PWA` (`0` COOP/COEP) & Tự Khôi Phục Vòng Đệm Đôi `OPFS` Sau Khi Đóng Tab
1. Kiểm tra `await page.evaluate(() => window.crossOriginIsolated)` trả về **`false`** (chứng minh chạy `100%` không cần header `COOP/COEP`).
2. Bật chế độ rớt mạng hoàn toàn `await context.setOffline(true)` và tải lại trang `page.reload()`: xác nhận ứng dụng + `tubecad_kernel.wasm` khởi động thành công từ Service Worker `CacheStorage` (không lỗi `CompileError` giải nén kép) trong **`< 500 ms`** (thời gian nạp Wasm từ CacheStorage **`< 300 ms`**), đồng thời vòng đệm đôi `OpfsProjectStore` tự động khôi phục lại đúng dự án trước khi reload khớp `100%` `stateHash` (`0` gọi lệnh xóa file)!

### `W2-T6`: Cổng Hiệu Năng Phần Cứng iGPU (`Intel HD Graphics 520`), `0` Vẽ Thừa Lúc Nghỉ & Chống Rò Rỉ WebGL2
1. Xác nhận ngữ cảnh WebGL2 trong Playwright kích hoạt đúng phần cứng GPU D3D11 qua `WEBGL_debug_renderer_info` (`UNMASKED_RENDERER_WEBGL` không rơi vào `SwiftShader` trên máy trạm có GPU); kiểm chứng khi đứng yên `500 ms` không tương tác, bộ đếm `renderer.info.render.calls` không tăng (**`0` draw call lúc nghỉ** nhờ `On-Demand Render`).
2. Đo trực tiếp qua `performance.now()` trong Playwright trên máy `i5-6300U` (`2C/4T`) + `Intel HD Graphics 520`: khi xoay `Orbit` liên tục 60 khung hình trên cảnh hỗn hợp (`200k` tris STL LOD + Bracket + Khung ống), trung vị thời gian khung hình **`p50 <= 16.7 ms` (`60 FPS`) và `p95 <= 22.0 ms`**; khi kéo điểm `Sketch` 30 bước qua `sketch.solve_drag`, thời gian giải C++ `< 1.5 ms` và chu kỳ khép kín Worker `p95 <= 8.0 ms`; thời gian bắt điểm `SelectionArbitrator` trung bình **`< 1.0 ms`**.
3. Thực hiện vòng lặp 50 lần sửa tham số `Extrude`/`Fillet` liên tiếp: xác nhận `renderer.info.memory.geometries` đứng yên ở biên hằng số (`0` rò rỉ bộ nhớ GPU WebGL2).

### `W2-T7`: Cổng Không Hồi Quy Toàn Cục (`Desktop Pro CTest` + `Wasm Symmetry` + `Guardrails` + `TS Line Cap`)
- Toàn bộ 4 lệnh kiểm chứng độc lập dưới đây phải thoát với mã **`Exit 0`**:
  ```powershell
  # 1. C++ Build & Full CTest Release (89 cũ + 1 bài W2-0 = 90/90 PASS)
  & "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release
  & "C:/Program Files/CMake/bin/ctest.exe" --test-dir out/vscode-build -C Release --output-on-failure

  # 2. C++ Architecture Guardrails (32 ratchets không đổi, MainWindow.cpp = 380, 0 vi phạm)
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1

  # 3. Web-P1 Wasm <-> x64 Symmetry Suite (W1-T1..W1-T6 PASS 100% sau khi cập nhật W2-0)
  & "out/wasm-sdk/toolchain/node/node.exe" "tests/Wasm/run_wasm_symmetry_suite.mjs"

  # 4. Web-P2 TypeScript Strict Check + File-Size Cap (<= 450 lines/file) + Vitest + Vite Build + Playwright E2E
  # (chạy bằng portable Node/NPM trong out/wasm-sdk/toolchain/node/)
  ```

---

## 6. Trình Tự Thực Thi Chuẩn Hóa Sau Khi Được Người Dùng Phê Duyệt (`W2-0` $\rightarrow$ `W2-6`)

Ngay khi người dùng phê duyệt đặc tả đóng băng `SPEC_WEB_P2.md` này, quá trình triển khai `Web-P2` sẽ thực thi tuần tự qua 7 bước kiểm soát chặt chẽ:

1. **Bước `W2-0` (`C++ Kernel Micro-Bridge & Fast Wasm Rebuild`):** Hiện thực trọn bộ 6 điểm khép kín `G1..G6` (`sketch.get_state` + `sketch.solve_drag`, truyền `ovWs` cho cả `SK2D`/`DATM`/`SLOD` khi `GhostPreview`, `workspace.get_catalogs` + đồng bộ hằng số `pi`/`PI` & miền đơn vị trong `ParamTypes.cpp`, tách `WorkspaceScanDomainOps.cpp` nén `hiddenMaskZ` + `align_321` + băm `!m_scanState.empty()`, thêm `StepHardwareImporter::importStepBytes` qua `STEPControl_Reader::ReadStream` cho `workspace.import_step_bytes`, và rút MCP catalog khỏi `SandboxRpcEngine.cpp` kéo từ `547 -> ~508 <= 550` dòng kèm `undoDepth/redoDepth`); viết và vượt qua `CTest #90` (`WebP2KernelBridgeTest`), chạy `Build-WasmSdk.ps1 -Step W1-4 -ForceRebuild` (~60–95s) cập nhật `out/wasm-sdk/dist/` và chạy lại `run_wasm_symmetry_suite.mjs` PASS `100%`.
2. **Bước `W2-1` (`Khởi tạo apps/web-lite/ & Giao Vận Kép IKernelTransport`):** Tạo `apps/web-lite/` với 2 gói runtime (`three`, `three-mesh-bvh`) + 5 gói dev bằng `out/wasm-sdk/toolchain/node/npm.cmd`, viết plugin Vite ánh xạ trực tiếp `out/wasm-sdk/dist/`, hiện thực `TcmsDecoder` (màu theo đỉnh `vi = indices[k]` + độ lệch tương đối `GPRE`), `ParamExpressionEvaluator` (khớp `100%` C++ kể cả `um` & `pi`), `WasmKernelWorker` + `WasmWorkerTransport` và `LocalWorkerWsTransport` kèm bộ đếm 31-bit & `Single-Slot Drag Conflation Queue`; vượt qua bộ test `Vitest` (`W2-T1`).
3. **Bước `W2-2` (`Động Cơ Three.js WebGL2 On-Demand Zero-Copy, Camera Y-Up & Bắt Điểm < 1ms`):** Hiện thực `ThreeSceneManager` (`requestRender()` `0` draw call lúc nghỉ + `devicePixelRatio <= 1.5`), `TcmsMeshBuilder` (6 lớp `BREP` `geometry.groups` 2 vật liệu, `BEDG`, `GPRE`, `SK2D`, `DATM`, `SLOD` + `Auto-Clip Foreground` + `dispose()` sạch), `CadCameraController` (`ViewCube` 26 hướng + `Normal-To` `180°`) và `SelectionArbitrator` 5 tầng `< 1 ms` + `Select Other`.
4. **Bước `W2-3` (`Khung Giao Diện 5 Vùng, SchemaDriven FloatingCommandCard & Timeline`):** Hiện thực 2 bảng màu `Photo Booth` / `Dark Sky`, `TopWorkflowRibbon`, `LeftSceneBrowser` + `DFM Live Status`, `ViewportHudAndMiniBar`, `FloatingCommandCard` đọc trực tiếp `workspace.get_catalogs` (ánh xạ đủ 13 `ParamKind`, tách quy tắc `Create` vs `Edit` cho `editableInCard`, định danh chuỗi `"B*"` + `PickSlot autoAdvance` + `GhostPreview`) và `ParametricTimelineBar` (`Double-Click Edit`, `Suppress`, `Rollback Slider`).
5. **Bước `W2-4` (`Sketch 2D 60 FPS & Toàn Chuỗi Công Cụ Tab 1..4`):** Hiện thực `SketchCanvasOverlay` + `SketchTools2D` (`sketch.get_state`, `Line/Rect/Circle/Arc/SmartFit`, ràng buộc `SolveSpace`, kéo `sketch.solve_drag` `60 FPS` gộp 1 Undo), nối đầy đủ các công cụ `Scan Prep` (gồm cả `3-2-1 Align` & `Symmetry Plane`), `Datum & Slice`, `17` tính năng `3D Part`, và `Tube Frame` (`BentTube` cảnh báo đỏ `Min Clamp`, `CutWeldMember`, **`2-Click Laser ID Notch`** + `Mini-Bar`, `Auto-Notch All`, `Corner Gusset`).
6. **Bước `W2-5` (`Tab 5 Inspect/Export, Offline PWA & Zero-Delete OPFS Ring`):** Hiện thực công cụ đo `3D Measure`, bảng `YBC Viewer`, xuất tải xuống `.tcproj v3` / `STEP` / `DXF` / `YBC.json`, vòng đệm đôi 2 khe `OpfsProjectStore` (`0` xóa file) và `Service Worker` PWA lưu luồng `application/wasm` sạch không cần `COOP/COEP`.
7. **Bước `W2-6` (`Nghiệm Thu Toàn Diện W2-T0..W2-T7 & Ghi Hồ Sơ Bằng Chứng`):** Chạy trọn bộ `Playwright E2E` (`W2-T2..W2-T6`) trên `Chrome 158` (bật phần cứng D3D11), `Vitest` (`W2-T1`), `CTest 90/90` Release + `check_guardrails.ps1` + kiểm tra trần `<= 450` dòng `.ts` (`W2-T7`), lưu toàn bộ nhật ký kiểm chứng vào `debug_output/web-p2/` và cập nhật trạng thái vào `SPEC_WEB_P2.md` + `MASTER_ROADMAP_WEB_LITE.md`.

---

## 7. Hồ Sơ Bằng Chứng Nghiệm Thu Thực Tế (`2026-12-02` — `100% PASS`)

| Cổng Nghiệm Thu | Nhật Ký Bằng Chứng (`debug_output/web-p2/`) | Kết Quả Đo Thực Tế |
|---|---|---|
| **`W2-T0` & `W2-T7` (`CTest #90` + Full Desktop Release)** | [w2_t0_and_t7_ctest_r2.log](../../debug_output/web-p2/w2_t0_and_t7_ctest_r2.log) | **`90/90` bài `CTest` Release PASS (`100%`, `443.72s`)**, `WebP2KernelBridgeTest` `0.84s` (`sketch.solve_drag` `p50 < 1.5 ms` chỉ giải SolveSpace đúng `1` lần mỗi nhịp kéo nhờ `SketchStateSnapshot::restore(..., movedPts.empty())`, `sys.dragged` lan truyền đại số Horizontal/Vertical, `GhostPreview` `SK2D`/`DATM`/`SLOD`, `import_step_bytes` thuần RAM). |
| **`W2-T7` (`Guardrails` & `Wasm <-> x64 Symmetry`)** | [w2_t7_guardrails_and_wasm_symmetry_r2.log](../../debug_output/web-p2/w2_t7_guardrails_and_wasm_symmetry_r2.log) · [w2_0_wasm_rebuild_r2.log](../../debug_output/web-p2/w2_0_wasm_rebuild_r2.log) | `678` file C++ (`32` ratchets không đổi, `MainWindow.cpp = 380`), **`0` vi phạm Guardrails**; `tubecad_kernel.wasm.br` **`5.797 MiB <= 8.0 MiB`** (`SHA-256: 67c37431...`), **`W1-T1..W1-T6` PASS `100%` (`108.77s`, `PG1` `926.06 MiB <= 1,228.8 MiB`)**. |
| **`W2-T1` & `W2-T7` (`Vitest`, `<= 450` dòng `.ts` & `Vite Build`)** | [w2_t1_and_ts_audit_r2.log](../../debug_output/web-p2/w2_t1_and_ts_audit_r2.log) | `42/42` file `.ts` trong `apps/web-lite/src/` (`max = 445 <= 450` dòng, `0` `eval`/`new Function`, `2` runtime deps + `5` devDeps); **`Vitest` `5/5` file (`18/18` tests) PASS (`6.12s`, gồm cả đối xứng `DimensionType` `0..4`, chặn chèn nhầm `"B1"` vào `TopoRef`, `Loft / Shell / Split Body / Boolean` trên Wasm thật & fallback `IndexedDB`)**; `Vite` gzip JS+CSS+SW **`201.29 kB <= 380 KB`**. |
| **`W2-T2..W2-T6` (`Playwright E2E` trên `Chrome 158` + `D3D11 WebGL2`)** | [w2_t2_to_t6_playwright_e2e_r2.log](../../debug_output/web-p2/w2_t2_to_t6_playwright_e2e_r2.log) | **`6/6` kịch bản E2E PASS `100%` (`2.1m`, `0` `npx playwright install`)**: `W2-T2` (`21.5s`, Bracket trên STL -> Sketch 25-step drag gộp 1 Undo -> `DOF == 0` -> `Extrude UpToStl` `R = 10.0` -> `Fillet R3.0` + `Hole Wizard M10` -> `Timeline` edit `1.5->3.0 mm` + `Rollback` + `Fillet R500` negative); `W2-T2B` (`36.9s`, Sketch nghiêng `Center Rect` + `Trim` cắt đường qua hình tròn + nháy đúp nhãn kích thước `"80 / 2 + 5 mm"`, `Ø` `"24 mm"` & góc `"pi / 4 rad"` khi xoay Orbit + `ViewCube Bottom` + `Adaptive Mini-Bar` đủ nút + mũi tên Gizmo `Extrude` nghiêng + xóa `sketchId ×` tắt Gizmo + kéo-thả `FloatingCommandCard` + `Loft / Shell / Split Body / Boolean` + đa vòng `Undo/Redo`); `W2-T3` (`23.6s`, `MinClamp` `#EF4444` -> `2-Click Laser ID Notch` `pen = 0.000 mm` + chỉnh `Gap` trên Mini-Bar -> `Gusset` -> `STEP/DXF/YBC`); `W2-T4` (`9.7s`, `.tcproj v3` `stateHash` khớp `100%` x64 + `401` guard + `Wasm -> Local WS` live handoff + tạo thêm `T2` sống trên `local-ws` rồi sập `tubecad_worker` -> **khôi phục `0` mất dữ liệu `3` thân về `WasmWorkerTransport`**); `W2-T5` (`4.0s`, `crossOriginIsolated === false` + `Offline` reload `< 600 ms` + vòng đệm đôi 2 khe `OPFS` + fallback `IndexedDB` thật + tái khởi động Worker giải phóng heap `> 256 MiB` khi mở `.tcproj` không scan mà không hủy nhầm dự án có `scanRef`); `W2-T6` (`26.3s`, `Intel HD Graphics 520` D3D11, `0` draw call lúc nghỉ, `200k`-tri Orbit `p50 <= 16.7 ms`, `sketch.solve_drag` `p95 < 1.5 ms` / Worker `p95 <= 8.0 ms`, `SelectionArbitrator` `< 1.0 ms`, 50 lần sửa tham số `0` rò rỉ GPU). |
