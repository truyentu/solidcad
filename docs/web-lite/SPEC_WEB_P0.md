# Đặc Tả Thiết Kế Kỹ Thuật Chi Tiết: Chặng `Web-P0` (Kernel Web-Readiness, `TCMS v1`, `StlStreamIngestor` & `web-ws` Bridge)

- **Mã đặc tả:** `SPEC-WEB-P0-v1.0`
- **Ngày lập:** `2026-12-01`
- **Trạng thái:** **`IMPLEMENTED & VERIFIED — HOÀN TẤT TRIỂN KHAI & ĐẠT 89/89 CTEST RELEASE + 0 GUARDRAIL VIOLATIONS (2026-12-01)`**
- **Tài liệu cha:** [MASTER_ROADMAP_WEB_LITE.md](./MASTER_ROADMAP_WEB_LITE.md)
- **Ràng buộc kiến trúc bắt buộc ([tubecad-architecture-guard](../../.agents/skills/tubecad-architecture-guard/SKILL.md)):**
  - Mọi file `.h` / `.hpp` mới hoặc sửa đổi (ngoài ratchet): **`<= 220` dòng**.
  - Mọi file `.cpp` mới hoặc sửa đổi (ngoài ratchet): **`<= 550` dòng**.
  - **Tuyệt đối `0%` `VTK`, `0%` `QtGui`, `0%` `QtWidgets`** trong `libs/TubeCAD.Scan`, `Solver`, `Model`, `TubeCore`, `Workspace`.
  - **Tuyệt đối không sửa [guardrails_baseline.json](../../.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json)** (`32` ratchets giữ nguyên hoặc giảm, `MainWindow.cpp = 380` không đụng tới).
  - Giữ nguyên **Zero-Regression `85/85` bài `CTest` Release** hiện có, bổ sung `4` bài `CTest` mới lên **`89/89` PASS**.

---

## 1. Kiểm Kê Toàn Diện Phụ Thuộc OS / Win32 / Đa Luồng / Mạng Trong Layer 1–2 & Cách Cô Lập

Bảng dưới đây là kết quả rà quét trực tiếp toàn bộ 7 thư viện Tầng 1–2 (`Geometry`, `Scan`, `Solver`, `Parametric`, `Model`, `TubeCore`, `Workspace`) và [src/cli/tubecad_worker_main.cpp](../../src/cli/tubecad_worker_main.cpp):

| # | File nguồn thực tế & Số dòng hiện tại | Vị trí dòng & API phụ thuộc OS/Nền tảng | Vấn đề khi biên dịch sang `wasm32` (`__EMSCRIPTEN__`) | Thiết kế cô lập trong `Web-P0` |
|---|---|---|---|---|
| 1 | [libs/TubeCAD.Scan/src/ScanSharedMemory.cpp](../../libs/TubeCAD.Scan/src/ScanSharedMemory.cpp) (`358` dòng) | Dòng `5–13`, `62–89`, `108–117`, `136–213`, `225–355`: `#include <windows.h>`, `CreateFileMappingW`, `MapViewOfFile`, `OpenFileMappingW`, `VirtualQuery`, `UnmapViewOfFile`, `CloseHandle` | Không có Win32 Named Shared Memory trong trình duyệt | **Đã có sẵn `#ifdef _WIN32`!** Chỉ chuẩn hóa chuỗi lỗi nhánh `#else` (`"OS shared memory unavailable on non-Win32/Wasm; use StlStreamIngestor."`) và đảm bảo không phát cảnh báo unused parameter trên Clang/Emscripten. |
| 2 | [libs/TubeCAD.Scan/src/ScanBvh.cpp](../../libs/TubeCAD.Scan/src/ScanBvh.cpp) (`478` dòng) | Dòng `345–387` & `436–448`: `std::thread::hardware_concurrency()`, `std::vector<std::thread> workers` khi `triCount >= kParallelBuildThreshold` | Trên Dedicated Web Worker không bật `SharedArrayBuffer` (`!defined(__EMSCRIPTEN_PTHREADS__)`), gọi `std::thread` ném `std::system_error` (`EAGAIN`) làm sập Worker | Bọc chọn số luồng tại dòng `345`: dưới `#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)` (hoặc tùy chọn test `ScanBvhBuildOptions::forceSingleThread`), gán `numThreads = 1U`. Tận dụng trực tiếp nhánh tuần tự `fillChunk(0U, 0U, triCount)` + `buildSubtreeIterative` đã có sẵn ở dòng `388` & `401`! |
| 3 | [libs/TubeCAD.Solver/thirdparty/build-slvs/CMakeLists.txt](../../libs/TubeCAD.Solver/thirdparty/build-slvs/CMakeLists.txt) (`69` dòng) & [platformbase.cpp](../../libs/TubeCAD.Solver/thirdparty/solvespace/src/platform/platformbase.cpp) | Dòng `23–27`, `28–68` & `74–98`: `add_subdirectory(.../mimalloc)` (`mi_heap_new`, `mi_heap_zalloc`, `mi_heap_destroy`) + `SolveSpace::Platform::DebugPrint` | `mimalloc` xung đột với bộ cấp phát trang tuyến tính của `wasm32`; ngoài ra [expr.cpp](../../libs/TubeCAD.Solver/thirdparty/solvespace/src/expr.cpp) cấp phát `Expr` qua `AllocTemporary` không gọi constructor (bắt buộc bộ nhớ xóa `0` như `mi_heap_zalloc`) và `util.h` gọi `Platform::DebugPrint` | Không đụng cây `thirdparty/solvespace/`! Trong `build-slvs/CMakeLists.txt`, khi `EMSCRIPTEN` (hoặc cờ kiểm thử `TUBECAD_SLVS_LINEAR_ARENA=ON`), bỏ `mimalloc` + `platformbase.cpp` và **đưa trực tiếp `../../src/Sketch/SlvsLinearArena.cpp` vào `SLVS_SOURCES` của mục tiêu tĩnh `slvs`** (bảo toàn thứ tự liên kết một chiều `libTubeCAD.Solver.a -> libslvs.a` trên `wasm-ld`), cài đặt đủ `DebugPrint`, `AllocTemporary` (**bắt buộc `std::memset(ptr, 0, size)`** căn lề 16-byte) và `FreeAllTemporary()` (`O(1)` reset offset). |
| 4 | [libs/TubeCAD.Model/src/Persistence/StepPartExporter.cpp](../../libs/TubeCAD.Model/src/Persistence/StepPartExporter.cpp) (`222` dòng), [FlatPlateDxfExporter.cpp](../../libs/TubeCAD.Model/src/Persistence/FlatPlateDxfExporter.cpp) (`437` dòng) & [VerifierLoopDfmOracles.cpp](../../libs/TubeCAD.Workspace/src/VerifierLoopDfmOracles.cpp) (`417` dòng) | `StepPartExporter` chỉ xuất `PartDocument` ra file đĩa; `FlatPlateDxfExporter` ghi `QSaveFile`; `VerifierLoopDfmOracles.cpp:398` tạo `QTemporaryDir dxfTmp` mỗi lần kiểm tra tấm phẳng | Trên Web Lite cần xuất trực tiếp ra bộ nhớ (`0` file tạm trên đĩa/`MEMFS`), xuất cả ống `TubeFrameAssembly` ra STEP, và loại bỏ I/O thư mục tạm trong `VerifierLoop` trên `wasm32` | Dùng trực tiếp API chuẩn `STEPControl_Writer::WriteStream(std::ostream&)` có sẵn trong [STEPControl_Writer.hxx](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/inc/STEPControl_Writer.hxx) (dòng `109`) để thêm `StepPartExporter::exportShapesToBytes(...)` / `exportDocumentToBytes(...)` (`0` file tạm!); thêm `FlatPlateDxfExporter::exportShapeToDxfBytes` / `exportPartToDxfBytes` trả `QByteArray` ngay từ `buildAsciiDxfR12`, và đổi `VerifierLoopDfmOracles.cpp:398` sang gọi bản in-memory (`0` `QTemporaryDir`). |
| 5 | [libs/TubeCAD.TubeCore/CMakeLists.txt](../../libs/TubeCAD.TubeCore/CMakeLists.txt) (`98` dòng) & [libs/TubeCAD.Workspace/CMakeLists.txt](../../libs/TubeCAD.Workspace/CMakeLists.txt) (`94` dòng) | `TubeCAD.Workspace/CMakeLists.txt` bật `AUTOMOC ON` (dòng `79`), biên dịch cứng `LocalIpcBridge.{h,cpp}` (`Q_OBJECT` + `QLocalSocket*`) và link cứng `Qt6::Network` | Nếu chỉ loại `.cpp` mà để lại `LocalIpcBridge.h` / `WebSocketRpcServer.h` trong `WORKSPACE_HEADERS`, CMake `AUTOMOC` vẫn sinh `moc_*.cpp` gây lỗi `undefined symbol` khi link `wasm-ld` | Trong `TubeCAD.Workspace/CMakeLists.txt`: bọc `if(NOT EMSCRIPTEN)` quanh **cả cặp `.h` lẫn `.cpp`** (`include/TubeCAD/Workspace/LocalIpcBridge.h`, `src/LocalIpcBridge.cpp`, `include/TubeCAD/Workspace/WebSocketRpcServer.h`, `src/WebSocketRpcServer.cpp`) và `Qt6::Network` (kèm chốt `#ifndef __EMSCRIPTEN__` trong header). |
| 6 | [libs/TubeCAD.Workspace/src/FlightRecorder.cpp](../../libs/TubeCAD.Workspace/src/FlightRecorder.cpp) (**`533/550` dòng — sát trần!**) | Dòng `228–231` & `327`: hàm tạo `FlightRecorder` luôn gọi `m_impl->writerThread = std::thread(...)` | Sập ngay lập tức trên Wasm đơn luồng (`!__EMSCRIPTEN_PTHREADS__`); đồng thời file đang ở `533/550` dòng | Tách phần quản lý trạng thái DPO nội bộ (`PendingUndoDpo` / `ScopedDpoSpin`) sang `FlightRecorderInternal.h` để kéo `FlightRecorder.cpp` xuống `~430 <= 550` dòng; bổ sung chế độ không luồng (`useBackgroundThread = false` mặc định khi `defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)`) xả thẳng vòng đệm khi gọi `enqueue` / `flush()`. |
| 7 | [libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp](../../libs/TubeCAD.Workspace/src/SandboxRpcEngine.cpp) (**`517/550` dòng — sát trần!**) | Dòng `23–26` & `466–469`: `#ifdef _WIN32` `<fcntl.h>`, `<io.h>`, `_setmode(_fileno(stdin), _O_BINARY)` trong `runStdioLoop()` | Web Worker gọi thẳng `handleJsonRpcRequest` / `handleRawJsonLine` trong bộ nhớ, không dùng `std::cin`/`stdout` | Bọc `#ifndef __EMSCRIPTEN__` quanh thân `runStdioLoop()`; tách các phương thức RPC mới của Web sang `src/SandboxRpcWebMethods.cpp` để giữ `SandboxRpcEngine.cpp <= 530 <= 550` dòng. |
| 8 | [libs/TubeCAD.Workspace/src/CadContextSnapshot.cpp](../../libs/TubeCAD.Workspace/src/CadContextSnapshot.cpp) (`390/550` dòng) | Dòng `344`: `CpuOrthoIdShader::renderQuadSheet` hiện chỉ chạy khi chuỗi đường dẫn đĩa `opts.orthoQuadSheetPngPath` khác rỗng | Chế độ `web-ws` khóa đường dẫn đĩa máy chủ (`ERR_WS_HOST_FS_DISABLED`), còn `Web-P3` Wasm cần nhận ảnh PNG Set-of-Mark `2x2` trực tiếp trong RAM | Thêm cờ `bool includeOrthoQuadPngBase64 = false;` vào `SnapshotCaptureOptions` ([CadContextSnapshot.h](../../libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CadContextSnapshot.h)): gọi `CpuOrthoIdShader::renderQuadSheet(ws, QString(), ...)` (`0` ghi đĩa, đã hỗ trợ sẵn tại `CpuOrthoIdShader.cpp:417`) và đính kèm `orthoQuadSheetPngBase64` + `placedSomHandles` vào `visualSensors`. |
| 9 | [src/cli/tubecad_worker_main.cpp](../../src/cli/tubecad_worker_main.cpp) (`366/550` dòng) | Dòng `32–43` & `133–136`: `#ifdef _WIN32` `<windows.h>`, `SetErrorMode`, `_set_abort_behavior` | `tubecad_worker` là thực thi CLI/Companion trên máy trạm (không biên dịch vào `tubecad_kernel.wasm`) | Giữ nguyên `#ifdef _WIN32`; thêm nhánh `--mode=web-ws` + các cờ `--port`, `--host`, `--token`, `--allowed-origin`, `--workspace-root` (`tubecad_worker_main.cpp` đạt `~435 <= 550` dòng). |

### Bảng Ngân Sách Kích Thước File Của `Web-P0` (Đảm bảo `100%` dưới trần Guardrails)

| File mới / sửa đổi | Thư viện & Tầng | Loại | Hiện tại $\rightarrow$ Dự kiến | Trần Guardrails |
|---|---|---|---:|---:|
| `libs/TubeCAD.Scan/include/TubeCAD/Scan/StlStreamIngestor.h` | `TubeCAD.Scan` (L1) | Tạo mới | `0 -> ~130` | `<= 220` |
| `libs/TubeCAD.Scan/src/StlStreamIngestor.cpp` | `TubeCAD.Scan` (L1) | Tạo mới | `0 -> ~420` | `<= 550` |
| `libs/TubeCAD.Scan/src/ScanStlParseHelpers.h` | `TubeCAD.Scan` (L1) | Tạo mới (dùng chung với `ImmutableRawMesh.cpp`) | `0 -> ~110` | `<= 220` |
| `libs/TubeCAD.Scan/include/TubeCAD/Scan/ImmutableRawMesh.h` & `.cpp` | `TubeCAD.Scan` (L1) | Sửa đổi (thêm `fromPrevalidatedBuffers` move `0`-copy) | `136 -> ~150` / `495 -> ~455` | `<= 220` / `550` |
| `libs/TubeCAD.Solver/src/Sketch/SlvsLinearArena.h` / `.cpp` | `slvs` / `TubeCAD.Solver` (L2) | Tạo mới (nạp trực tiếp vào `SLVS_SOURCES`) | `0 -> ~40` / `0 -> ~105` | `<= 220` / `550` |
| `libs/TubeCAD.Model/include/TubeCAD/Model/Persistence/StepPartExporter.h` & `.cpp` | `TubeCAD.Model` (L2) | Sửa đổi (`WriteStream` `exportShapesToBytes` / `exportDocumentToBytes`) | `40 -> ~62` / `222 -> ~295` | `<= 220` / `550` |
| `libs/TubeCAD.Model/include/TubeCAD/Model/Persistence/FlatPlateDxfExporter.h` & `.cpp` | `TubeCAD.Model` (L2) | Sửa đổi (`exportShapeToDxfBytes` / `exportPartToDxfBytes`) | `42 -> ~58` / `437 -> ~465` | `<= 220` / `550` |
| `libs/TubeCAD.Workspace/include/TubeCAD/Workspace/BRepTopologyExtractor.h` & `.cpp` | `TubeCAD.Workspace` (L2) | Sửa đổi (`extractWithShapeLookup` tách theo từng thực thể) | `95 -> ~118` / `444 -> ~475` | `<= 220` / `550` |
| `libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CadContextSnapshot.h` & `.cpp` | `TubeCAD.Workspace` (L2) | Sửa đổi (`includeOrthoQuadPngBase64`) | `69 -> ~75` / `390 -> ~412` | `<= 220` / `550` |
| `libs/TubeCAD.Workspace/src/VerifierLoopDfmOracles.cpp` | `TubeCAD.Workspace` (L2) | Sửa đổi (bỏ `QTemporaryDir`, gọi `exportShapeToDxfBytes`) | `417 -> ~412` | `<= 550` |
| `libs/TubeCAD.Workspace/include/TubeCAD/Workspace/WebSceneTessellator.h` | `TubeCAD.Workspace` (L2) | Tạo mới | `0 -> ~190` | `<= 220` |
| `libs/TubeCAD.Workspace/src/WebSceneTessellator.cpp` | `TubeCAD.Workspace` (L2) | Tạo mới (B-Rep Face & Edge + Handle map) | `0 -> ~480` | `<= 550` |
| `libs/TubeCAD.Workspace/src/WebSceneOverlayAndCodec.cpp` | `TubeCAD.Workspace` (L2) | Tạo mới (Sketch 2D + Datum + STL LOD + gói/mở `TCMS v1`) | `0 -> ~465` | `<= 550` |
| `libs/TubeCAD.Workspace/include/TubeCAD/Workspace/WebSocketRpcServer.h` | `TubeCAD.Workspace` (L2, `#ifndef __EMSCRIPTEN__`) | Tạo mới | `0 -> ~135` | `<= 220` |
| `libs/TubeCAD.Workspace/src/WebSocketRpcServer.cpp` | `TubeCAD.Workspace` (L2, `#ifndef __EMSCRIPTEN__`) | Tạo mới | `0 -> ~485` | `<= 550` |
| `libs/TubeCAD.Workspace/src/SandboxRpcWebMethods.cpp` | `TubeCAD.Workspace` (L2) | Tạo mới | `0 -> ~365` | `<= 550` |
| `libs/TubeCAD.Workspace/src/FlightRecorderInternal.h` & `FlightRecorder.cpp` | `TubeCAD.Workspace` (L2) | Tạo mới + Rút gọn `.cpp` | `0 -> ~115` / `533 -> ~435` | `<= 220` / `550` |

---

## 2. Đặc Tả Gói Tin Nhị Phân `TCMS v1` (`WebSceneTessellator` Trong `TubeCAD.Workspace`)

### 2.1. Quy ước Bất biến Cấp Byte & Căn Lề Hai Tầng Zero-Copy (`Two-Tier Alignment Contract`)
1. **Thứ tự byte (`Endianness`):** Mọi trường số nguyên (`uint16`, `uint32`, `int32`, `uint64`) và số thực dấu phẩy động IEEE-754 (`float32`) đều lưu theo chuẩn **Little-Endian** (khớp phần cứng tự nhiên của cả `x86_64`, `ARM64` lẫn bộ nhớ tuyến tính `wasm32`).
2. **Đơn vị đo:** Mọi tọa độ đỉnh, hộp bao, bán kính và chiều dài trong `TCMS v1` đều tính bằng **milimét (`mm`)** trong hệ tọa độ Thế giới (`World Frame`); mọi vector pháp tuyến được chuẩn hóa độ dài đơn vị.
3. **Bất biến căn lề Hai Tầng (`8-Byte Section / 4-Byte Sub-Array Alignment`):**
   - **Tầng 1 (`8-Byte` cho đầu mục & trường 64-bit):** `TcmsHeaderV1` (`64` bytes), `TcmsSectionEntry` (`16` bytes), **điểm bắt đầu của mọi mục dữ liệu (`Section` `byteOffset % 8 == 0`, đệm cuối mục bằng `0x00` qua `alignUp8(off) = (off + 7ULL) & ~7ULL`)** và mọi trường `uint64` (trong `TcmsHeaderV1` và Sub-header `96-byte` của `"SLOD"`) đều chia hết cho `8`.
   - **Tầng 2 (`4-Byte` cho mảng con bên trong mục):** Mọi cấu trúc bản ghi con (`24B`, `40B`, `64B`, `20B`, `16B`, `32B` — kiểm tra bằng `static_assert(sizeof(...) == ...)`) và mọi mảng con `float32[]` / `uint32[]` bên trong từng mục **luôn bắt đầu tại địa chỉ chia hết cho `4` (`subOffset % 4 == 0`)** ngay cả khi `vertexCount` hay `triangleCount` là số lẻ. Vì `Float32Array.BYTES_PER_ELEMENT === 4` và `Uint32Array.BYTES_PER_ELEMENT === 4`, phía TypeScript tạo trực tiếp `new Float32Array(arrayBuffer, subOffset, floatCount)` và `new Uint32Array(arrayBuffer, subOffset, uintCount)` **không cần sao chép mảng (`0` `slice()`)** và không bao giờ ném `RangeError`.
4. **Giới hạn an toàn chống tràn:** Tổng kích thước gói `TCMS v1` bị chặn trần cứng tại `kMaxTcmsPacketBytes = 268,435,456` (`256 MiB`).

---

### 2.2. Cấu trúc Header Cố Định `64 Bytes` & Bảng Mục Lục (`Section Directory`)

#### `TcmsHeaderV1` (Đúng `64` bytes tại offset `0..63`, `static_assert(sizeof(TcmsHeaderV1) == 64)`)

| Offset | Kích thước | Kiểu LE | Tên trường | Ý nghĩa & Ràng buộc |
|---:|---:|---|---|---|
| `0` | `4` | `char[4]` | `magic` | Hằng số ASCII `"TCMS"` (`0x534D4354` LE) |
| `4` | `2` | `uint16` | `versionMajor` | `1` (Bất tương thích ngược nếu tăng) |
| `6` | `2` | `uint16` | `versionMinor` | `0` (Tương thích tiến — bỏ qua `fourCC` lạ nếu không nhận diện) |
| `8` | `4` | `uint32` | `flags` | Bitmask: `bit0`=`HAS_BREP`, `bit1`=`HAS_BEDG`, `bit2`=`HAS_GHOST`, `bit3`=`HAS_SK2D`, `bit4`=`HAS_DATM`, `bit5`=`HAS_SLOD`, `bit6`=`HAS_CLAMP_VIOLATION` |
| `12` | `4` | `uint32` | `sectionCount` | Số lượng mục trong bảng mục lục ngay sau header (`0 .. 32`) |
| `16` | `8` | `uint64` | `totalByteLength` | Tổng số byte chính xác của toàn gói tin (phải bằng kích thước buffer) |
| `24` | `8` | `uint64` | `rpcRequestId` | ID đối chiếu yêu cầu JSON-RPC sinh ra gói này (`0` nếu gọi độc lập) |
| `32` | `8` | `uint64` | `workspaceStateHash64` | 8 byte đầu của `computeWorkspaceStateHash()` (SHA-256) để kiểm tra đồng bộ trạng thái |
| `40` | `12` | `float32[3]` | `sceneBBoxMinMm` | Góc cực tiểu hộp bao toàn cảnh `(minX, minY, minZ)` (`+Inf` nếu rỗng) |
| `52` | `12` | `float32[3]` | `sceneBBoxMaxMm` | Góc cực đại hộp bao toàn cảnh `(maxX, maxY, maxZ)` (`-Inf` nếu rỗng) |

#### `TcmsSectionEntry` (`16` bytes mỗi mục, nằm liên tiếp từ byte `64` tới `64 + 16 * sectionCount`)

| Offset | Kích thước | Kiểu LE | Tên trường | Ý nghĩa |
|---:|---:|---|---|---|
| `0` | `4` | `char[4]` | `fourCC` | Nhãn 4 ký tự: `"STRN"`, `"BREP"`, `"BEDG"`, `"GPRE"`, `"SK2D"`, `"DATM"`, `"SLOD"` |
| `4` | `4` | `uint32` | `itemCount` | Số phần tử chính của mục (số chuỗi, số tam giác, số đoạn thẳng, số sketch...) |
| `8` | `4` | `uint32` | `byteOffset` | Vị trí bắt đầu payload tính từ đầu gói tin (**bắt buộc `byteOffset % 8 == 0`**) |
| `12` | `4` | `uint32` | `byteLength` | Độ dài thực của payload chưa tính byte đệm cuối mục |

---

### 2.3. Layout Chi Tiết Của 7 Mục Dữ Liệu (`Sections`)

#### Mục 1: `"STRN"` — Bảng Chuỗi UTF-8 Dùng Chung (`String Pool`)
- Lưu toàn bộ chuỗi định danh tô-pô (`"B1"`, `"B1.F1"`, `"B1.E5"`, `"T1"`, `"T1.F1"`, `"T1.E2"`) và tên hiển thị (`"Solid Body #1"`, `"Sketch1"`, `"Front"`). Chuỗi chỉ số `0` luôn là chuỗi rỗng `""`.
- **Layout:**
  1. `uint32 stringCount`, `uint32 utf8ByteLength` (`8` bytes).
  2. `uint32 offsets[stringCount + 1]`: Chuỗi thứ `i` nằm tại `utf8Bytes[offsets[i] .. offsets[i + 1])`.
  3. `uint8 utf8Bytes[utf8ByteLength]` (đệm `0x00` lên bội 4 byte).

#### Mục 2: `"BREP"` — Lưới Mặt Khối B-Rep & Ống Hàn + Ánh Xạ Hai Chiều `triangleIndex <-> Handle`
- **Nguồn trích xuất chính xác tuyệt đối (`0` đoán mò theo trọng tâm, `0` va chạm khóa giữa hai thân):**
  - Bổ sung hàm `BRepTopologyExtractor::extractWithShapeLookup(ws)` trả kèm mảng bảng băm **tách riêng cho từng thực thể (`std::vector<EntityShapeLookup>` cùng kích thước `entities.size()`)**, trong đó mỗi phần tử giữ cặp `NCollection_DataMap<TopoDS_Shape, QString, TopTools_ShapeMapHasher>` ánh xạ `TopoDS_Face -> "B1.F1"` / `"T1.F2"` và `TopoDS_Edge -> "B1.E5"` / `"T1.E2"`. Việc tách bảng băm theo từng thân (`entityIndex`) ngăn chặn triệt để xung đột `S1.IsSame(S2)` nếu hai thân chia sẻ chung `TopoDS_TShape` cùng vị trí.
  - Gọi `BRepMesh_IncrementalMesh(shape, linearDeflectionMm, Standard_False, angularDeflectionRad, Standard_False)` (mặc định `linearDeflectionMm = 0.12 mm`, `angularDeflectionRad = 0.20 rad`).
  - **Pháp tuyến đỉnh mượt trên mặt cong, sắc nét tại cạnh gãy & chuẩn `TopLoc_Location`:** Với mỗi `TopoDS_Face`, lấy `BRep_Tool::Triangulation(face, faceLoc)` và biến đổi mọi tọa độ nút qua `tri->Node(idx).Transformed(faceLoc.Transformation())`; nếu `tri->HasUVNodes()` đúng, tính pháp tuyến giải tích tại từng nút `(u, v)` bằng `BRepGProp_Face(face).Normal(u, v, P, VNor)` (`BRepGProp_Face` tự xét cả `faceLoc` lẫn chiều `TopAbs_REVERSED`, nhưng **bắt buộc chuẩn hóa `VNor.Normalize()` khi `VNor.SquareMagnitude() > 1e-24`** vì `Normal()` trả tích có hướng chưa chuẩn hóa!); nếu suy biến tại cực, dự phòng bằng pháp tuyến tam giác có trọng số diện tích trong nội bộ mặt đó. Đảo thứ tự đỉnh `(i2, i3)` khi `face.Orientation() == TopAbs_REVERSED` để giữ chuẩn ngược chiều kim đồng hồ (`CCW` mặt ngoài).
- **Layout nhị phân của `"BREP"` (tất cả các mảng con căn lề 4-byte):**
  1. **Sub-header (`32` bytes):**
     - `uint32 entityCount` (tổng số thân đặc `B*` + thanh ống `T*`)
     - `uint32 faceSlotCount` (tổng số mặt B-Rep)
     - `uint32 vertexCount` (tổng số đỉnh 3D)
     - `uint32 triangleCount` (tổng số tam giác)
     - `float32 linearDeflectionMm`, `float32 angularDeflectionRad`
     - `uint32 reserved[2]` (`0, 0`)
  2. **`TcmsEntityRecord[entityCount]` (`24` bytes / bản ghi):**
     - `uint32 handleStrId` (`"B1"`, `"T1"`)
     - `uint32 nameStrId` (`"Solid Body #1"`, `"MainHoop"`)
     - `uint32 entityFlags` (`bit0`: `isTubeMember`, `bit1`: `hasClampViolation`, `bit2`: `isGhost`, `bit3`: `isCutGhost`)
     - `int32 objectId` (`bodyId` hoặc `tubeMemberId`)
     - `uint32 firstFaceSlot`, `uint32 faceSlotCount`
  3. **`TcmsFaceSlotRecord[faceSlotCount]` (`24` bytes / bản ghi — Bảng tra chiều ngược `Handle -> Dải tam giác`):**
     - `uint32 handleStrId` (`"B1.F1"`, `"T1.F2"`)
     - `uint32 entityIndex` (`0 .. entityCount - 1`)
     - `uint16 surfTypeEnum` (`0=Plane, 1=Cylinder, 2=Cone, 3=Sphere, 4=Torus, 5=BSpline, 6=Other`)
     - `uint16 topoRoleEnum` (`Model::TopoRole` ép kiểu `uint16` — nhận diện trực tiếp `FilletFace`, `ChamferFace`, `TubeNotchCut`, `TopCap`...)
     - `uint32 firstTriangle` (chỉ số tam giác bắt đầu trong mảng `indices`)
     - `uint32 triangleCount` (số lượng tam giác liên tiếp thuộc mặt này)
     - `uint32 rgba8Color` (màu gợi ý `0xRRGGBBAA`, ví dụ `#EF4444FF` cho đoạn ống vi phạm `Min Clamp`, `#60A5FAFF` cho thân thép chuẩn)
  4. **`positions`:** `float32[vertexCount * 3]` (`x, y, z` nối tiếp).
  5. **`normals`:** `float32[vertexCount * 3]` (`nx, ny, nz` nối tiếp).
  6. **`indices`:** `uint32[triangleCount * 3]` (`v0, v1, v2` nối tiếp).
  7. **`triToFaceSlot`:** `uint32[triangleCount]` (**Bảng tra chiều thuận $O(1)$**: từ `triangleIndex` do tia raycast `Three.js` bắn trúng $\rightarrow$ `slot = triToFaceSlot[triangleIndex]` $\rightarrow$ `STRN[faceSlots[slot].handleStrId]` ra ngay `"B1.F1"` trong `< 0.001 ms`!).

#### Mục 3: `"BEDG"` — Đường Cạnh Tô-pô B-Rep Thật (`0` Nét Chéo Tam Giác Giả, `0` Đường Seam Mặt Trụ) + Ánh Xạ `segmentIndex <-> Handle`
- **Quy tắc lọc cạnh tô-pô chuẩn xác:**
  1. Tuyệt đối **không** trích cạnh từ lưới tam giác `Poly_Triangulation::Triangles()` $\rightarrow$ loại bỏ `100%` các đường chéo nội bộ chia mặt phẳng/mặt cong.
  2. Duyệt `TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeToFaces)`:
     - Bỏ qua cạnh suy biến tại cực (`BRep_Tool::Degenerated(edge) == Standard_True`).
     - **Loại bỏ cạnh đường sinh đóng gói tham số UV (`Seam Edge`):** Nếu `adjacentFaces.Extent() >= 2`, toàn bộ các mặt trong `adjacentFaces` đều là cùng một mặt `firstFace` (`it.Value().IsSame(firstFace)`) **VÀ** `BRep_Tool::IsClosed(edge, firstFace) == Standard_True` (tức cạnh có đúng 2 pcurve khép kín miền tham số $u \in [0, 2\pi]$ trên mặt trụ/cầu/nón/xuyến), thì bỏ qua không xuất ra `BEDG` (giữ nguyên vành tròn hai đầu ống và mọi biên cắt ngàm thật vì các biên cắt kề với 2 mặt khác nhau `!notchFace.IsSame(cylFace)`!). *Lưu ý hợp đồng tô-pô:* `BRepTopologyExtractor::extract` vẫn giữ cạnh seam trong `BodyWingedGraph::edges` để không đổi đánh số `"B1.E*"` của AI/Desktop; với cạnh seam đã ẩn khỏi `BEDG`, `TcmsPacketInspector::lookupSegmentSpanForEdge` trả `{0, 0}` một cách tất định.
  3. **Rời rạc hóa khớp khít đỉnh lưới & chuẩn `TopLoc_Location` (`Crack-Free World-Space Edge Discretization`):**
     - Ưu tiên lấy `BRep_Tool::PolygonOnTriangulation(edge, faceTri, faceLoc)` trên mặt kề đã chia lưới và **bắt buộc biến đổi từng điểm nút chỉ số 1-based (`k = 1 .. poly->NbNodes()`) sang tọa độ Thế giới qua `faceTri->Node(poly->Node(k)).Transformed(faceLoc.Transformation())`** — đảm bảo đường viền đi qua **đúng tọa độ các đỉnh của `BREP`** (`0.000 mm` khe hở cả trên các thân đã dịch chuyển/xoay qua `TransformBodyFeature` hay `Pattern3DFeature`!).
     - Với cạnh tự do không gắn mặt lưới, rời rạc hóa bằng `BRepAdaptor_Curve` (tự bao gồm `edge.Location()`) + `GCPnts_TangentialDeflection(curve, 0.12, 0.06, 2)` (đoạn thẳng `GeomAbs_Line` xuất đúng `1` đoạn `2` đầu mút).
- **Layout nhị phân của `"BEDG"`:**
  1. **Sub-header (`16` bytes):**
     - `uint32 edgeSlotCount`
     - `uint32 segmentCount` (tổng số đoạn thẳng 2 điểm `(A, B)`)
     - `uint32 reserved[2]` (`0, 0`)
  2. **`TcmsEdgeSlotRecord[edgeSlotCount]` (`40` bytes / bản ghi — Bảng tra chiều ngược `Handle -> Dải đoạn thẳng`):**
     - `uint32 handleStrId` (`"B1.E5"`, `"T1.E2"`)
     - `uint32 entityIndex`
     - `uint16 curveTypeEnum` (`0=Line, 1=Circle, 2=Ellipse, 3=BSpline, 4=Other`)
     - `uint16 convexityEnum` (`0=Convex, 1=Concave, 2=Smooth, 3=Unknown`)
     - `uint32 firstSegment` (chỉ số đoạn bắt đầu `0 .. segmentCount - 1`)
     - `uint32 segmentCount` (số đoạn thẳng liên tiếp thuộc cạnh B-Rep này)
     - `float32 lengthMm`
     - `float32 radiusMm` (`0.0f` nếu không phải đường tròn/elip)
     - `uint32 adjFaceSlot0` (`0xFFFFFFFFU` nếu không có)
     - `uint32 adjFaceSlot1` (`0xFFFFFFFFU` nếu không có)
     - `uint32 edgeFlags` (`bit0 = isClosed`, mặc định `0`)
  3. **`segmentPositions`:** `float32[segmentCount * 6]` (`[ax, ay, az, bx, by, bz]` nối tiếp — nạp thẳng vào `THREE.LineSegmentsGeometry.setPositions(segmentPositions)` với `0` vòng lặp biến đổi phía JS!).
  4. **`segToEdgeSlot`:** `uint32[segmentCount]` (**Bảng tra chiều thuận $O(1)$**: từ đoạn thẳng gần con trỏ chuột nhất `segIdx` $\rightarrow$ `slot = segToEdgeSlot[segIdx]` $\rightarrow$ `"B1.E5"`!).

#### Mục 4: `"GPRE"` — Lưới & Cạnh Của Bản Xem Trước `Ghost Preview` (Tùy chọn khi có `stagedPreview`)
- Chứa cặp khối con `[BREP_subblock | align8 | BEDG_subblock]` của riêng phần hình học thay đổi/mới sinh trên bản nháp `GhostPreview` (gắn cờ `isGhost = 1` và `isCutGhost = 0|1`), giúp `Three.js` phủ lớp vật liệu bán trong suốt xanh lơ `#38BDF8` (đùn thêm) hoặc đỏ cam `#F87171` (cắt gọt / cắt ngàm ống) mà không phải tải lại các thân cũ.

#### Mục 5: `"SK2D"` — Đường Nét `Sketch 2D`, Điểm Nút & Miền Kín Tô Bóng (`Closed Profiles`)
- **Bất biến hệ trục 3D & Chia tam giác miền kín `0%` VTK:**
  - Mọi điểm `(u, v)` của `SketchPoint`, `SketchLine`, `SketchArc`, `SketchCircle` **BẮT BUỘC chiếu sang tọa độ 3D Thế giới qua hàm thực tế [Geometry::Plane::toWorld3D(u, v)](../../libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Plane.h#L92) (`origin() + u * xAxis() + v * yAxis()`)**, tuyệt đối không giả định `Z = 0`.
  - Vì Layer 2 nghiêm cấm dùng `vtkContourTriangulator`, mỗi miền kín đa lỗ trong `Sketch::closedProfiles()` được chia lưới tam giác thuần Layer 2 bằng cách gọi [Sketch::toFaceForProfile(profileIdx)](../../libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/Sketch.h#L148) + `BRepMesh_IncrementalMesh` (biến đổi qua `faceLoc.Transformation()` và nhích nhẹ `+0.05 mm * plane.normal()` chống nhấp nháy z-fighting trên mặt phẳng khối 3D; dự phòng bằng thuật toán cắt tai đa giác 2D nối cầu lỗ trên `outerPolygon2D` / `innerPolygons2D` nếu OCCT trả mặt rỗng).
- **Layout nhị phân của `"SK2D"` (đầy đủ kích thước giải mã tất định):**
  1. **Sub-header (`32` bytes = `8 × uint32`):** `sketchCount`, `entityRecordCount`, `segmentCount`, `pointRecordCount`, `profileCount`, **`profileVertexCount`**, `profileTriCount`, `reserved` (`0`).
  2. **`TcmsSketchHeader[sketchCount]` (`64` bytes / sketch):** `int32 sketchId`, `uint32 nameStrId`, `int32 dof`, `uint32 statusFlags` (`bit0=visible`, `bit1=consumed`, `bit2=hasConflict`, `bit3=hostStale`), `float32 origin[3]`, `float32 normal[3]`, `float32 uAxis[3]`, `float32 vAxis[3]`.
  3. **`TcmsSketchEntityRecord[entityRecordCount]` (`24` bytes / nét):** `int32 sketchId`, `int32 entityId`, `uint16 kind` (`0=Point, 1=Line, 2=Circle, 3=Arc`), `uint16 flags` (`bit0=construction`, `bit1=conflicting`, `bit2=fullyDefined`), `uint32 firstSegment`, `uint32 segmentCount`, `uint32 rgba8Color`.
  4. **`sketchSegmentPositions`:** `float32[segmentCount * 6]` (tọa độ 3D World `mm`).
  5. **`TcmsSketchPointRecord[pointRecordCount]` (`20` bytes / điểm):** `int32 sketchId`, `int32 pointEntityId`, `float32 worldPos[3]` (gồm cả gốc đỏ `Sketch Origin (0,0)` có `pointEntityId = 0`).
  6. **`TcmsSketchProfileRecord[profileCount]` (`16` bytes / miền kín):** `int32 sketchId`, `int32 profileIndex`, `uint32 firstTri`, `uint32 triCount`, theo sau bởi **`profileVertices: float32[profileVertexCount * 3]`** và **`profileIndices: uint32[profileTriCount * 3]`** tô bóng xanh Fusion Blue trong suốt và phục vụ chọn `Selected Contours`.

#### Mục 6: `"DATM"` — Mặt Phẳng Tham Chiếu (`ReferencePlane`), Điểm/Trục Datum & Lát Cắt Sống `LiveSection`
- **Layout nhị phân của `"DATM"`:**
  1. **Sub-header (`20` bytes):** `planeCount`, `datumPointCount`, `datumAxisCount`, `liveSectionLoopCount`, `liveSectionSegCount`.
  2. **`TcmsPlaneRecord[planeCount]` (`64` bytes / mặt):** `int32 planeId`, `uint32 nameStrId`, `uint32 flags` (`bit0=visible`, `bit1=isDefault`), `float32 halfExtentMm`, `float32 origin[3]`, `float32 normal[3]`, `float32 uAxis[3]`, `float32 vAxis[3]`.
  3. **`TcmsDatumPointRecord[datumPointCount]` (`20` bytes):** `uint32 nameStrId`, `uint32 visible`, `float32 pos[3]`.
  4. **`TcmsDatumAxisRecord[datumAxisCount]` (`32` bytes):** `uint32 nameStrId`, `uint32 visible`, `float32 p1[3]`, `float32 p2[3]`.
  5. **`liveSectionSegments`:** `float32[liveSectionSegCount * 6]` (đường cắt giao tuyến STL màu cam `#F97316` khi `scanState.liveSectionActive == true`).

#### Mục 7: `"SLOD"` — Lưới Hiển Thị Tham Chiếu STL (`GridLodBuilder` / `ScanFilteredLod`)
- Chỉ đóng gói vào `TCMS v1` khi `TessellateOptions::includeStlLod == true` (mặc định `false` cho các thao tác sửa Sketch/Solid/Tube thông thường để tiết kiệm băng thông; chỉ bật `true` khi mới nạp STL hoặc đổi `CropBox` / `CleanIslands` / `ScanTransform`).
- **Layout nhị phân của `"SLOD"`:**
  1. **Sub-header (`96` bytes):**
     - `uint64 sourceTriangleCount`, `uint64 contentDigest64`
     - `uint32 lodVertexCount`, `uint32 lodTriangleCount`
     - `float32 cellSizeMm`, `uint32 wasDecimated`
     - `float32 scanTransformColMajor4x4[16]` (`64` bytes — nạp thẳng vào `mesh.matrix.fromArray(...)` trong `Three.js`!)
  2. **`lodPositions`:** `float32[lodVertexCount * 3]`
  3. **`lodNormals`:** `float32[lodVertexCount * 3]` (pháp tuyến đỉnh trung bình theo diện tích tam giác kề để soi độ cong bề mặt STL mượt rõ)
  4. **`lodIndices`:** `uint32[lodTriangleCount * 3]`.

### 2.4. Giao diện C++ Public API (`libs/TubeCAD.Workspace/include/TubeCAD/Workspace/WebSceneTessellator.h`)

```cpp
namespace TubeCAD::Workspace {

struct TessellateSceneOptions {
    double linearDeflectionMm = 0.12;
    double angularDeflectionRad = 0.20;
    bool includeCadBRep = true;
    bool includeGhostPreview = true;
    bool includeSketches = true;
    bool includeDatums = true;
    bool includeStlLod = false;
    std::uint32_t stlTargetMaxTriangles = 250000U;
    std::uint64_t rpcRequestId = 0ULL;
};

struct TessellateSceneResult {
    bool ok = false;
    QString errorCode;
    QString errorMessage;
    QByteArray tcmsBytes;
    std::uint32_t entityCount = 0;
    std::uint32_t faceSlotCount = 0;
    std::uint32_t brepTriangleCount = 0;
    std::uint32_t edgeSlotCount = 0;
    std::uint32_t brepSegmentCount = 0;
    std::uint32_t sketchCount = 0;
    std::uint32_t stlLodTriangleCount = 0;
    double tessellateTimeMs = 0.0;
};

class WebSceneTessellator {
public:
    static TessellateSceneResult tessellate(
        const CadWorkspaceDocument& ws,
        const TessellateSceneOptions& opts = {},
        const CadWorkspaceDocument* stagedGhostPreview = nullptr);
};

// Bộ giải mã & kiểm định cấu trúc gói TCMS v1 (dùng cho CTest & kiểm tra tính toàn vẹn)
class TcmsPacketInspector {
public:
    static bool validatePacket(const QByteArray& bytes, QString* outErrorCode = nullptr, QString* outErrorMsg = nullptr);
    static QString lookupFaceHandleByTriangle(const QByteArray& bytes, std::uint32_t triangleIndex);
    static QString lookupEdgeHandleBySegment(const QByteArray& bytes, std::uint32_t segmentIndex);
    static std::pair<std::uint32_t, std::uint32_t> lookupTriangleSpanForFace(const QByteArray& bytes, const QString& faceHandle);
    static std::pair<std::uint32_t, std::uint32_t> lookupSegmentSpanForEdge(const QByteArray& bytes, const QString& edgeHandle);
};

} // namespace TubeCAD::Workspace
```

---

## 3. Đặc Tả `StlStreamIngestor` Ở Layer 1 (`libs/TubeCAD.Scan`)

### 3.1. Bài toán Bộ nhớ `wasm32` Trên Lưới `PG1_aligned.stl` (`366.4 MB` / `7,328,641` Tam Giác)
- Không gian địa chỉ của `wasm32` có trần cứng kiến trúc là `4 GiB` (`SIZE_MAX = 4,294,967,295`), và trình duyệt thực tế trên laptop `8 GB` RAM thường chỉ cấp `1.2 – 2.0 GiB` cho một Web Worker.
- Với `PG1_aligned.stl` (`366,432,134` bytes = `84 + 50 × 7,328,641`):
  - Nếu nạp cả file vào `MEMFS` (`366 MB`) rồi `push_back` làm nhân đôi `std::vector<float>` (`528 MB` đỉnh + `176 MB` pháp tuyến), đỉnh RAM vọt quá **`1.1 GB – 1.45 GB`** trước khi kịp dựng `ScanBvh`!
  - Với `StlStreamIngestor`: luồng JS cắt file gốc trên đĩa bằng `file.slice(off, off + 16 * 1024 * 1024).arrayBuffer()` truyền trượt từng mảnh **`16 MiB`** vào vùng đệm tái sử dụng duy nhất:
    - Bộ đệm đỉnh `m_vertices`: `7,328,641 × 9 × 4 = 263,831,076` bytes (`251.61 MiB`) — **cấp phát đúng 1 lần duy nhất (`reserve`) ngay sau byte thứ `83`**.
    - Bộ đệm pháp tuyến `m_faceNormals`: `7,328,641 × 3 × 4 = 87,943,692` bytes (`83.87 MiB`) — **cấp phát đúng 1 lần duy nhất**.
    - Tổng bộ nhớ trong suốt quá trình nạp chỉ là **`335.48 MiB + 16 MiB = 351.5 MiB`** (**nhỏ hơn cả dung lượng file STL trên đĩa**, `0` lần `realloc`, `0` bản sao file trong `MEMFS`!).

### 3.2. Máy Trạng Thái Ghép Mảnh & Chặn Tràn Số Nguyên (`State Machine & Overflow Guards`)

```cpp
namespace TubeCAD::Scan {

struct StlStreamOptions {
    // Trần mặc định: 25M tam giác (~1.2 GB RAM) trên 32-bit/wasm32; 100M tam giác trên 64-bit
    uint64_t maxAllowedTriangles = (sizeof(size_t) == 4) ? 25000000ULL : 100000000ULL;
    size_t maxAsciiLineBytes = 65536U;
};

class StlStreamIngestor {
public:
    static constexpr size_t kRecommendedChunkBytes = 16U * 1024U * 1024U; // 16 MiB

    explicit StlStreamIngestor(const StlStreamOptions& opts = {});

    bool begin(uint64_t expectedTotalFileBytes, std::string* errorOut = nullptr);
    bool pushChunk(const uint8_t* data, size_t byteLen, std::string* errorOut = nullptr);
    std::shared_ptr<const ImmutableRawMesh> finish(std::string* errorOut = nullptr);
    void reset() noexcept;

    uint64_t bytesIngested() const noexcept;
    uint64_t parsedTriangleCount() const noexcept;
    size_t vertexReallocCount() const noexcept; // Phải bằng 0 với mọi Binary STL hợp lệ!
    const std::string& lastErrorCode() const noexcept;
};

} // namespace TubeCAD::Scan
```

#### Quy tắc xử lý chính xác từng pha:
0. **Chốt chặn tràn biên cuối tệp ngay đầu `pushChunk` (`Upfront Trailing-Byte Guard`):**
   - Ngay đầu `pushChunk(data, byteLen)`: nếu `m_expectedTotalBytes > 0ULL && m_bytesIngested + uint64_t(byteLen) > m_expectedTotalBytes`, từ chối ngay lập tức với mã lỗi **`ERR_STL_TRAILING_BYTES`** *trước khi* phân tích bất kỳ bản ghi nào. Chốt này đảm bảo `m_vertices` không bao giờ vượt quá dung lượng `reserve(declaredTris * 9U)` và ngăn tuyệt đối việc nhân đôi RAM do dữ liệu thừa cuối luồng.
1. **Pha Gom Đầu Mục & Chuyển Giao Byte Dư (`Header & Format Probe`):**
   - Tích lũy các byte đầu tiên vào `uint8_t m_probeBuf[512]` cho tới khi nhận đủ `probeTarget = min(expectedTotalFileBytes, 512ULL)` bytes (hỗ trợ cả trường hợp caller đẩy các mảnh cực nhỏ `1..13` bytes).
   - Nếu `expectedTotalFileBytes >= 84`: đọc `declaredTris = readU32LE(m_probeBuf + 80)`. Nếu **`84ULL + 50ULL * uint64_t(declaredTris) == expectedTotalFileBytes`**, phân loại chắc chắn là **Binary STL** (kể cả khi 80 byte đầu bắt đầu bằng chữ `"solid "`!).
   - Nếu không khớp công thức kích thước nhị phân: kiểm tra `memchr(m_probeBuf, '\0', probeFilled)`. Nếu có byte `NUL` (hoặc `expectedTotalFileBytes < 84` mà chứa byte nhị phân), từ chối ngay lập tức với mã **`ERR_STL_CORRUPT_BINARY`** trước khi cấp phát RAM. Ngược lại chuyển sang **ASCII STL** và đẩy nguyên `m_probeBuf[0 .. probeFilled)` vào bộ quét dòng ASCII.
2. **Kiểm tra Trần `wasm32`, Cấp phát Đúng 1 Lần & Phát lại `m_probeBuf[84..]` (`Single-Shot Reserve`):**
   - Trong nhánh Binary:
     - Nếu `declaredTris == 0` $\rightarrow$ trả lỗi **`ERR_STL_ZERO_TRIANGLES`**.
     - Nếu `uint64_t(declaredTris) > m_opts.maxAllowedTriangles` hoặc `uint64_t(declaredTris) * 9ULL * sizeof(float) > uint64_t(std::numeric_limits<size_t>::max() / 2U)` $\rightarrow$ trả lỗi **`ERR_STL_BUDGET_EXCEEDED`** (`0` byte cấp phát, chống hoàn toàn lỗi tràn vòng `size_t` / `ptrdiff_t` 32-bit trên `wasm32`!).
     - Gọi `m_vertices.reserve(size_t(declaredTris) * 9U)` và `m_faceNormals.reserve(size_t(declaredTris) * 3U)` đúng **1 lần**, ghi nhận `initialCap = m_vertices.capacity()`; mỗi lần đẩy tam giác nếu `capacity() != initialCap` sẽ tăng biến đếm kiểm toán `m_vertexReallocCount`.
     - **Phát lại phần thân nằm trong bộ đệm dò (`Probe Tail Replay`):** Nếu `probeFilled > 84`, đẩy ngay lát cắt `m_probeBuf + 84` (`probeFilled - 84` bytes, ví dụ `428` bytes = `8` bản ghi + `28` byte dư) qua `consumeBinaryPayload(...)` *trước khi* đẩy phần còn lại của mảnh hiện tại!
3. **Xử lý Phần Dư Cắt Ngang Bản Ghi `50-Byte` (`Cross-Chunk Remainder Stitching`):**
   - Lưu ý toán học: tổng phần thân sau byte `84` của mảnh `16 MiB` đầu tiên là `16,777,216 - 84 = 16,777,132` và `16,777,132 mod 50 = 32` byte! Tức là ngay mảnh `16 MiB` đầu tiên chắc chắn cắt đôi bản ghi tam giác thứ `335,543` (`32` byte nằm cuối mảnh 0, `18` byte nằm đầu mảnh 1).
   - Bộ ghép dùng mảng tĩnh `uint8_t m_recordRem[50]` và `size_t m_remBytes = 0`:
     - Đầu `consumeBinaryPayload(ptr, avail)`: nếu `m_remBytes > 0`, chép `take = min(50 - m_remBytes, avail)` vào `m_recordRem + m_remBytes`, dịch `ptr += take`, `avail -= take`. Khi `m_remBytes == 50`, giải mã ngay bản ghi đó và đặt `m_remBytes = 0`.
     - Vòng lặp khối chính: tính `fullRecords = avail / 50`; giải mã trực tiếp `fullRecords` bản ghi tại chỗ từ `ptr` (`0` sao chép trung gian!), cập nhật hộp bao `BoundingBox3f`, pháp tuyến `resolveFaceNormal` và mã băm luồng `fnv1aUpdate` y hệt [ImmutableRawMesh.cpp](../../libs/TubeCAD.Scan/src/ImmutableRawMesh.cpp#L156-L176).
     - Cuối mảnh: phần lẻ `tail = avail % 50` (`0..49` bytes) được lưu vào `m_recordRem` (`m_remBytes = tail`).
4. **Xử lý Dòng Cắt Ngang Của ASCII STL:**
   - Giữ `std::string m_asciiLineRem` (chặn trần `maxAsciiLineBytes = 64 KiB` $\rightarrow$ trả `ERR_STL_LINE_OVERFLOW` nếu gặp file rác không có ký tự xuống dòng `\n`). Chỉ ghép đúng dòng duy nhất bị cắt ngang ranh giới mảnh; toàn bộ các dòng nằm trọn trong mảnh được quét con trỏ `const char*` tại chỗ không cấp phát `std::string` từng dòng.
5. **Chốt phiên `finish()` Không Nhân Đôi RAM (`Zero-Copy Move Factory`):**
   - Với ASCII STL: nếu `!m_asciiLineRem.empty()` (trường hợp dòng cuối tệp không có ký tự `\n`), xả nốt dòng cuối đó trước khi kiểm tra kết quả.
   - Kiểm tra `m_bytesIngested == m_expectedTotalBytes`, `m_remBytes == 0` (với Binary: `m_recordsProcessed == m_declaredTris`), và số tam giác hữu hạn `> 0`. Nếu thiếu byte trả **`ERR_STL_UNEXPECTED_EOF`**.
   - **Bổ sung factory tĩnh `ImmutableRawMesh::fromPrevalidatedBuffers(std::vector<float>&& vertices, std::vector<float>&& faceNormals, const BoundingBox3f& bounds, uint64_t digest64, bool wasBinary, uint64_t fileSizeBytes, uint64_t skippedNonFinite)`** trong [ImmutableRawMesh.h](../../libs/TubeCAD.Scan/include/TubeCAD/Scan/ImmutableRawMesh.h) (tuyệt đối **không** gọi `fromTriangleSoup` vì `fromTriangleSoup` cấp phát mảng sạch thứ hai làm nhân đôi `335.5 MiB -> 671 MiB` RAM!), di chuyển trực tiếp `std::move(m_vertices)` và `std::move(m_faceNormals)` (**`0` sao chép mảng khi hoàn tất**), cam kết khớp 100% `contentDigest64()` với `ImmutableRawMesh::loadFromFile()`.

---

## 4. Đặc Tả Mở Rộng `SandboxRpcServer` & `tubecad_worker.exe --mode=web-ws --port=<port>`

### 4.1. Các Phương Thức JSON-RPC 2.0 Mới Cho Web Lite (`SandboxRpcWebMethods.cpp`)

Toàn bộ các phương thức dưới đây hoạt động **đồng nhất** trên cả `tubecad_kernel.wasm` (Web Worker) lẫn `tubecad_worker.exe --mode=web-ws`, đảm bảo trao đổi trọn vẹn `.tcproj` / `STEP` / `DXF` / `YBC` và ảnh `CpuOrthoIdShader` hoàn toàn trong RAM (`0` ghi đĩa):

| Phương thức JSON-RPC | Tham số chính (`params`) | Kết quả JSON (`result`) + Khung nhị phân đính kèm |
|---|---|---|
| `workspace.tessellate_scene` | `{ linearDeflectionMm?, includeStlLod?, stlTargetMaxTriangles?, includeGhostPreview? }` | Trả thống kê số mặt/cạnh/tam giác + đính kèm khung nhị phân `TCMS v1` (`magic = "TCMS"`, `rpcRequestId == request.id`). |
| `workspace.stage_or_commit` *(mở rộng tương thích ngược)* | Thêm cờ tùy chọn `returnSceneTcms: bool` (mặc định `false` để không đổi hành vi AI Sidecar cũ) | Giữ nguyên toàn bộ phản hồi cũ; nếu `returnSceneTcms == true`, tự động gọi `WebSceneTessellator::tessellate` (bật `GPRE` nếu `GhostPreview`) trả kèm gói `TCMS v1` trong cùng 1 vòng RPC! (Áp dụng tương tự cho `workspace.undo`, `workspace.redo`, `workspace.load`). |
| `workspace.serialize` | `{ schemaVersion?: 3 }` | Xuất trạng thái dự án `.tcproj` (`v2` hoặc `v3`) ra đối tượng JSON `{ schemaVersion, stateHash, projectJson }` để `Web Lite` lưu tự động vào OPFS hoặc tải xuống tệp `.tcproj` khớp băm `100%` với `Desktop Pro`. |
| `workspace.export_step_bytes` | `{ unit?: "MM", selectedBodyIds?: int[], includeTubeMembers?: true, selectedTubeIds?: int[], encoding?: "binary" \| "base64" }` | Xuất cả thân đặc `PartDocument` (`B1..Bn`) **lẫn ống khung `TubeFrameAssembly` (`T1..Tm`)** trực tiếp ra bộ nhớ qua `STEPControl_Writer::WriteStream(std::ostringstream&)` (`0` file tạm, có kiểm tra `BRepCheck` & thể tích dương); mặc định đính kèm khung nhị phân **`TCEX v1`** (`format = 1` STEP, có `rpcRequestId`). |
| `workspace.export_dxf_bytes` | `{ bodyId?: int, featureIdFilter?: int, encoding?: "binary" \| "base64" }` | Chạy `FlatPlateDxfExporter::exportShapeToDxfBytes` xuất nội dung chuẩn R12 `AC1009` `$INSUNITS=4` trực tiếp ra RAM, đính kèm khung nhị phân **`TCEX v1`** (`format = 2` DXF, có `rpcRequestId`). |
| `workspace.export_ybc_json` | `{ tubeIds?: int[] }` | Trích xuất bảng uốn CNC `BentTubeValidationReport::ybcTable` + `totalDevelopedLengthMm` cho các thanh `BentTube` (tuân thủ `DEC-SC-004`: `CutWeldMember` trả mảng rỗng). |
| `workspace.capture_snapshot` *(mở rộng tương thích ngược)* | Thêm cờ `includeOrthoQuadPngBase64?: bool` | Gọi `CpuOrthoIdShader::renderQuadSheet(ws, QString(), ...)` hoàn toàn trong RAM (`0` đường dẫn đĩa máy chủ, không vướng `ERR_WS_HOST_FS_DISABLED`), trả kèm `orthoQuadSheetPngBase64` + `placedSomHandles` trong `visualSensors`. |
| `scan.stream_begin` | `{ totalFileBytes: uint64, fileName?: string }` | Khởi tạo phiên `StlStreamIngestor`, trả `{ streamId: uint32, recommendedChunkBytes: 16777216 }`. |
| `scan.stream_chunk` *(hoặc khung nhị phân `TCSB v1`)* | Khung nhị phân `Opcode 0x2` căn lề 8-byte (`24B` header): `[4B "TCSB"][4B streamId LE][8B rpcRequestId LE][8B chunkIndex LE][raw bytes...]` (cũng hỗ trợ JSON Base64 cho test nhỏ) | Đẩy mảnh dữ liệu vào `StlStreamIngestor::pushChunk`, phản hồi khung JSON-RPC có **`id == rpcRequestId`** chứa `{ streamId, chunkIndex, bytesIngested, parsedTriangles }` (loại bỏ hoàn toàn va chạm ID với các lệnh JSON-RPC thông thường!). |
| `scan.stream_finish` | `{ streamId: uint32, buildBvh?: true, returnStlLodTcms?: true, stlTargetMaxTriangles?: 250000 }` | Chốt `ImmutableRawMesh`, dựng `ScanBvh`, gắn vào `CadWorkspaceDocument::setRawScanResources`, tự động gọi `rebindUpToStlTargets()` và trả kèm gói `TCMS v1` chứa mục `"SLOD"`! |

---

### 4.2. Máy Chủ WebSocket RFC 6455 Nhẹ & An Toàn (`WebSocketRpcServer` Trên `Qt6::Network`)

Vì Private SDK hiện tại có sẵn `Qt6::Network` + `Qt6::Core` nhưng không có `Qt6::WebSockets`, `WebSocketRpcServer` hiện thực trực tiếp chuẩn **RFC 6455** trên `QTcpServer` + `QTcpSocket`:

#### 1. Tham số dòng lệnh trên `tubecad_worker.exe`
```powershell
tubecad_worker.exe --mode=web-ws [--port=0] [--host=127.0.0.1] [--token=<secret>] `
                   [--allowed-origin=http://localhost:5173] [--workspace-root=<dir>] [--allow-lan]
```
- Khi khởi động thành công, in đúng 1 dòng JSON chuẩn hóa ra `stdout` rồi chạy vòng lặp sự kiện `app.exec()`:
  ```json
  {"status":"listening","mode":"web-ws","host":"127.0.0.1","port":54192,"token":"<32-hex-secret>","wsUrl":"ws://127.0.0.1:54192/?token=<32-hex-secret>"}
  ```
  *(Hỗ trợ `--port=0` để hệ điều hành cấp cổng trống ngẫu nhiên, tránh hoàn toàn xung đột cổng khi chạy song song trong `CTest`!).*

#### 2. Bốn chốt bảo mật mặc định bắt buộc (`Security-by-Default`)
1. **Khóa cứng Loopback `127.0.0.1`:** Nếu `--host` khác `127.0.0.1` / `::1` mà không truyền đồng thời cả `--allow-lan` lẫn `--token` tường minh ($\ge 16$ ký tự), tiến trình từ chối chạy và thoát ngay với mã `kExitBadArguments` (`1`).
2. **Chống tấn công Cross-Site WebSocket Hijacking (`CSWSH`):**
   - Kiểm tra header `Origin` trong gói HTTP `GET` nâng cấp: mặc định chỉ chấp nhận không có `Origin` (client C++/CLI nội bộ) hoặc `http://127.0.0.1(:port)`, `http://localhost(:port)`, `https://localhost(:port)` và các giá trị truyền qua `--allowed-origin`. Mọi trang web lạ (`https://evil.example`) bị trả thẳng **`HTTP/1.1 403 Forbidden\r\nConnection: close\r\n\r\n`** và ngắt socket ngay trước khi nâng cấp!
3. **Xác thực `Session Token`:** Nếu không truyền `--allow-unauthenticated-local`, client bắt buộc gửi đúng `token` qua query `GET /?token=<secret>` hoặc header `Authorization: Bearer <secret>` (so sánh hằng thời gian `constantTimeEquals`); sai hoặc thiếu token trả **`HTTP/1.1 401 Unauthorized`**.
4. **Cô lập Hệ thống Tệp Chủ (`Host Filesystem Sandbox`):** Khi `SandboxRpcServer` chạy dưới cờ `setHostFilesystemRestricted(true)` của chế độ `web-ws`, mọi yêu cầu JSON-RPC cố truyền đường dẫn đĩa cục bộ (`projectPath`, `stlFilePath`, `orthoQuadSheetPngPath`, `hlrHiddenLineSvgPath`) đều bị chặn với mã lỗi **`ERR_WS_HOST_FS_DISABLED`** (trừ khi người dùng cấp tường minh `--workspace-root=<dir>` và đường dẫn sau `weakly_canonical` nằm chặt bên trong thư mục đó).

#### 3. Bắt tay HTTP `101`, Đầu Mục Khung Nhị Phân Chuẩn Hóa & Giải mã Khung RFC 6455
- **Bắt tay nâng cấp (`Handshake`):**
  - Kiểm tra phương thức `GET`, header `Upgrade: websocket` (không phân biệt hoa thường), `Sec-WebSocket-Version: 13`, và `Sec-WebSocket-Key` không rỗng (giới hạn tổng HTTP header `<= 16 KiB` chống tràn bộ đệm).
  - Tính khóa chấp nhận chuẩn RFC 6455 §4.2.2:
    `acceptKey = QCryptographicHash::hash(clientKey.trimmed() + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", QCryptographicHash::Sha1).toBase64()`.
  - Phản hồi `HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: <acceptKey>\r\n\r\n`.
- **Xử lý Khung (`Framing`) & Đối Chiếu `rpcRequestId` Không Mơ Hồ:**
  - **Bắt buộc `MASK == 1` chiều Client $\rightarrow$ Server (RFC 6455 §5.1):** Nếu client gửi bất kỳ khung nào có bit `MASK == 0`, máy chủ gửi khung `Close (0x8)` mã `1002` (`Protocol Error`) và đóng kết nối. Chiều Server $\rightarrow$ Client luôn gửi `MASK == 0`.
  - Hỗ trợ đủ 3 định dạng độ dài payload (`7-bit <= 125`, `126` + `uint16 BE`, `127` + `uint64 BE`) và ghép mảnh đa khung (`FIN = 0` + `Opcode 0x0 Continuation` $\rightarrow$ `FIN = 1`), chặn trần tổng kích thước thông điệp tại **`64 MiB`** (vượt trần trả `Close 1009 Message Too Big`).
  - Xử lý khung điều khiển xen giữa: `0x9 Ping` (`<= 125` bytes) $\rightarrow$ phản hồi tức thì `0xA Pong` giữ nguyên payload; `0x8 Close` $\rightarrow$ phản hồi `0x8 Close` và giải phóng phiên.
  - **Chuẩn hóa 100% Khung Nhị Phân `Opcode 0x2` bằng FourCC + `uint64 rpcRequestId`:**
    - Chiều Client $\rightarrow$ Server (`TCSB v1`, `24B` header): `[4B "TCSB"][4B streamId LE][8B rpcRequestId LE][8B chunkIndex LE][payload...]`.
    - Chiều Server $\rightarrow$ Client cho lưới cảnh (`TCMS v1`, `64B` header): `[4B "TCMS"]...[offset 24..31: uint64 rpcRequestId LE]...`.
    - Chiều Server $\rightarrow$ Client cho tệp xuất (`TCEX v1`, `16B` header): `[4B "TCEX"][2B version=1 LE][2B formatEnum LE (1=STEP, 2=DXF)][8B rpcRequestId LE][raw file bytes...]`.
  - **Trật tự gửi phản hồi Kép (`Binary-Before-Text`):** Khi một lệnh JSON-RPC sinh ra gói nhị phân (`TCMS v1` hoặc `TCEX v1`), máy chủ gửi **khung nhị phân `Opcode 0x2` trước**, rồi gửi ngay **khung văn bản `Opcode 0x1` chứa kết quả JSON-RPC** (`hasBinaryAttachment: true`) ngay sau đó; phía client lưu bảng băm tạm `pendingBinaryByReqId.set(rpcRequestId, frame)` nên an toàn tuyệt đối kể cả khi gửi nhiều yêu cầu gối đầu (`pipelined requests`).

---

## 5. Bộ Tiêu Chí Nghiệm Thu TDD (`Positive + Negative Controls`) Cho `Web-P0`

Tuân thủ nghiêm quy trình `RED -> GREEN -> REFACTOR` của [tubecad-feature-slice](../../.agents/skills/tubecad-feature-slice/SKILL.md) và bật kiểm tra `assert` trong bản Release qua `cmake/TubeCADTestChecks.cmake`:

### Test 1: `WebP0PortabilityAndArenaTest` (`tests/Unit/test_web_p0_portability.cpp`)
- **Positive Controls:**
  1. Dựng `ScanBvh` ở chế độ đơn luồng (`forceSingleThread = true`, mô phỏng Web Worker không `-pthread`) trên lưới lượn sóng 50.000 tam giác: bắn 1.000 tia ngẫu nhiên xác nhận kết quả trúng/trượt và khoảng cách `t` khớp tuyệt đối với `ScanBvh` đa luồng (`|dt| <= 1e-6 mm`).
  2. Chạy `SlvsLinearArena` (biên dịch trực tiếp trong `slvs` kèm `DebugPrint`) giải lặp 1.000 lần một `Sketch` nghiêng `37°` gồm 18 ràng buộc hình học/kích thước có biểu thức `Expr` phức tạp: xác nhận bộ nhớ `AllocTemporary` luôn được xóa `0` (`std::memset`), nghiệm vòng `#2..#1000` khớp tuyệt đối vòng `#1` (`1e-9 mm`, `DOF == 0`), và dung lượng bộ nhớ sau `FreeAllTemporary()` không tăng (`0` rò rỉ).
  3. Chạy `FlightRecorder` ở chế độ xả đồng bộ không luồng (`useBackgroundThread = false`): ghi đủ bản ghi giao dịch + cặp DPO `(Rejected, Chosen)` với `std::thread` nền không được khởi tạo.
- **Negative Controls:**
  1. Gọi `ScanSharedMemoryClient::attachReadOnly("")` và tên giả trả `valid == false` kèm thông báo lỗi rõ ràng, không sập.
  2. Ép `SlvsFatalErrorException` (qua `addRawSlvsConstraintForTest(999999, ...)`) trên `SlvsLinearArena` xác nhận vùng nhớ tạm vẫn được thu hồi và xóa `0` sạch ở lần giải hợp lệ kế tiếp.

### Test 2: `WebP0TcmsSceneTessellatorTest` (`tests/Unit/test_web_p0_tcms_tessellator.cpp`)
- **Positive Controls:**
  1. **Kiểm chứng `0` nét chéo tam giác, `0` nét seam mặt trụ & phân biệt biên ngàm thật:**
     - Khối hộp chữ nhật `100 × 60 × 20 mm`: mục `"BREP"` có `6` `FaceSlot` (`12` tam giác), mục `"BEDG"` có **đúng `12` `EdgeSlot` và `12` đoạn thẳng** (`0` đường chéo mặt phẳng!).
     - Khối trụ đặc kín `Ø40 × 80 mm`: mục `"BREP"` có `3` `FaceSlot`, mục `"BEDG"` có **đúng `2` `EdgeSlot` đường tròn hai đầu (`0` cạnh seam dọc thân trụ; `lookupSegmentSpanForEdge` trên nhãn cạnh seam trả `{0, 0}`!)**.
     - Thử lưới có số đỉnh và số tam giác lẻ + thân đã dịch chuyển/xoay qua `TransformBodyFeature` (`TopLoc_Location != Identity`): xác nhận đỉnh của `"BEDG"` trùng khít tọa độ Thế giới với đỉnh biên của `"BREP"` (`<= 1e-5 mm`).
  2. **Kiểm chứng ánh xạ hai chiều `triangleIndex/segmentIndex <-> Handle` & giải mã `"SK2D"` đa lỗ:**
     - Tạo tổ hợp thực tế gồm: Thân `B1` (Extrude có lỗ khoan + `Fillet R4` trên 1 cạnh), Ống uốn `T1` + Ống nhánh `T2` đã cắt ngàm **`2-Click Notch` (`InnerDiameter`)**, `Sketch` đa lỗ trên mặt nghiêng `37°` và lưới `SLOD`.
     - Quét toàn bộ `triIdx` $\in [0, \text{triangleCount})$: `TcmsPacketInspector::lookupFaceHandleByTriangle` trả về đúng nhãn `"B1.F*"` / `"T1.F*"` khớp với `BRepTopologyExtractor::extract(ws)`; tổng diện tích tam giác của từng `FaceSlot` khớp `BRepFaceNode::areaMm2` trong sai số `<= 0.5%` (`<= 1e-4 mm²` trên mặt phẳng).
     - Quét toàn bộ `segIdx` $\in [0, \text{segmentCount})$: `lookupEdgeHandleBySegment` trả đúng `"B1.E*"` / `"T1.E*"` (bao gồm biên ngàm cắt ống `T2`), chiều dài chuỗi đoạn thẳng khớp `BRepEdgeNode::lengthMm` trong sai số `<= 0.5%`.
     - Giải mã mục `"SK2D"` qua `profileVertexCount` và `profileTriCount`: kiểm tra mọi đỉnh nét vẽ và tam giác miền kín nằm đúng trên mặt phẳng nghiêng `37°` theo `Plane::toWorld3D` (`|n · (p - origin) - 0.05| <= 1e-4 mm`, không phẳng hóa về `Z = 0`).
     - Kiểm tra mọi `byteOffset` trong `TcmsSectionEntry` chia hết cho `8` (`byteOffset % 8 == 0`) và mọi mảng con `float32[]`/`uint32[]` chia hết cho `4` (`subOffset % 4 == 0`).
- **Negative Controls:**
  1. Workspace rỗng xuất gói `TCMS v1` hợp lệ `64+` bytes (`triangleCount == 0`, `segmentCount == 0`).
  2. Cố tình sửa sai `magic`, cắt cụt `5` byte cuối, gán `byteOffset = 67` (lệch căn lề 8-byte), hoặc chèn chỉ số `triToFaceSlot >= faceSlotCount` / `profileIndices >= profileVertexCount`: `TcmsPacketInspector::validatePacket` chặn 100% với mã lỗi `ERR_TCMS_*`, `0` đọc tràn bộ nhớ.

### Test 3: `WebP0StlStreamIngestorTest` (`tests/Unit/test_web_p0_stl_stream_ingestor.cpp`)
- **Positive Controls:**
  1. **Đa kích thước mảnh cắt ngang bản ghi 50-byte, Header `"solid "` đánh lừa & ASCII không xuống dòng cuối tệp:** Tạo file Binary STL có 80-byte header mở đầu bằng `"solid deceptive_binary_scan"` và file ASCII STL (cả có và không có ký tự `\n` cuối tệp); đẩy qua `StlStreamIngestor` lần lượt với kích thước mảnh `16 MiB`, `4096 B`, `53 B`, **`13 B` (số nguyên tố cắt vụn cả header 84-byte, vùng probe 512-byte lẫn mọi bản ghi 50-byte!)** và `1 B`: xác nhận `triangleCount()`, `bounds()`, `faceNormals()` và `contentDigest64()` khớp từng bit với `ImmutableRawMesh::loadFromFile()`, đồng thời **`vertexReallocCount() == 0`** và `finish()` dùng `ImmutableRawMesh::fromPrevalidatedBuffers` (`0` nhân đôi bộ nhớ)!
  2. **Kiểm thử thực chiến `PG1_aligned.stl` (`366,432,134` bytes / `7,328,641` tam giác — chạy tự động khi có file fixture):** Đẩy trượt từng mảnh `16 MiB` (`23` mảnh): hoàn tất `< 2.0s` Release, `vertexReallocCount() == 0`, `triangleCount() == 7,328,641`, `contentDigest64() == 0xc9a5efa46480b016`!
- **Negative Controls:**
  1. File Binary STL bị cắt cụt giữa chừng ở byte `84 + 50*9 + 32` (`m_remBytes = 32` khi `finish()`) $\rightarrow$ bị từ chối với `ERR_STL_UNEXPECTED_EOF`; đẩy thêm byte thừa vượt `expectedTotalFileBytes` trong `pushChunk()` $\rightarrow$ bị chặn ngay bằng **`ERR_STL_TRAILING_BYTES`** (`vertexReallocCount() == 0`).
  2. Truyền tường minh cấu hình ngân sách `wasm32` `StlStreamOptions{.maxAllowedTriangles = 25000000ULL}` trên máy test x64 với header khai báo `declaredTris = 60,000,000` $\rightarrow$ bị chặn ngay tại pha đọc header với **`ERR_STL_BUDGET_EXCEEDED`** (`0` byte cấp phát cho `m_vertices`).
  3. File Binary hỏng chứa byte `NUL` nhưng sai độ dài, file `0` tam giác, file toàn đỉnh `NaN/Inf`, và dòng ASCII dài `> 64 KiB` không xuống dòng $\rightarrow$ đều bị từ chối sạch kèm mã lỗi tường minh.

### Test 4: `WebP0WebSocketWorkerTest` (`tests/Unit/test_web_p0_websocket_worker.cpp`)
- **Positive Controls:**
  1. Khởi chạy tiến trình thật `tubecad_worker.exe --mode=web-ws --port=0`, đọc JSON cổng & token trên `stdout`, thực hiện bắt tay RFC 6455 `101 Switching Protocols` thật qua `QTcpSocket`.
  2. Gửi gối đầu (`pipelined`) 2 khung JSON-RPC có mặt nạ (`MASK = 1`) gọi `workspace.stage_or_commit` (dựng khối gá `B1` có lỗ + ống uốn `T1` + ống nhánh `T2` cắt ngàm với `returnSceneTcms: true`) và `workspace.export_step_bytes` (`includeTubeMembers: true`) $\rightarrow$ ghép cặp chính xác theo `rpcRequestId` trên cả khung `TCMS v1` lẫn khung `TCEX v1` (`STEP` chứa đủ khối đặc `B1` + ống `T1, T2` qua `WriteStream`), `R_total == 10.0`.
  3. Kiểm chứng trọn vòng trao đổi không chạm đĩa: `workspace.serialize` (khớp `stateHash` khi nạp lại qua `workspace.load`), `workspace.export_dxf_bytes` (`TCEX v1`), `workspace.export_ybc_json` (`T1` có bảng YBC, `T2` rỗng theo `DEC-SC-004`), `workspace.capture_snapshot(includeOrthoQuadPngBase64: true)` (giải mã PNG `1024×1024` hợp lệ), truyền luồng STL qua khung `TCSB v1` `24-byte` header (`id == rpcRequestId`), khung phân mảnh `FIN=0 -> FIN=1`, `Ping (0x9) -> Pong (0xA)`, rồi gửi `sandbox.shutdown` đóng sạch tiến trình (`0` tiến trình mồ côi).
- **Negative Controls (Bảo mật & Giao thức):**
  1. Bắt tay với `Origin: https://malicious.site` $\rightarrow$ bị chặn bằng **`HTTP/1.1 403 Forbidden`**.
  2. Bắt tay sai hoặc thiếu `token` $\rightarrow$ bị chặn bằng **`HTTP/1.1 401 Unauthorized`**.
  3. Gửi khung client không che mặt nạ (`MASK == 0`) $\rightarrow$ máy chủ gửi khung `Close 1002` và ngắt kết nối.
  4. Gọi `workspace.load` truyền `projectPath` hoặc `workspace.capture_snapshot` truyền `orthoQuadSheetPngPath` trong chế độ `web-ws` mặc định $\rightarrow$ bị từ chối bằng **`ERR_WS_HOST_FS_DISABLED`**.
  5. Chạy `tubecad_worker.exe --mode=web-ws --host=0.0.0.0` thiếu `--allow-lan` $\rightarrow$ thoát ngay với mã lỗi `1`.

---

## 6. Cổng Kiểm Chứng Toàn Cục Khi Thực Thi `Web-P0`

Sau khi người dùng phê duyệt đặc tả này, chặng `Web-P0` chỉ được phép báo cáo hoàn tất khi chạy mới toàn bộ 3 lệnh sau đạt **`100% PASS`**:

```powershell
& "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release
& "C:/Program Files/CMake/bin/ctest.exe" --test-dir out/vscode-build -C Release --output-on-failure
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1
```

- Tổng số bài kiểm thử: **`89/89` PASS** (`85/85` hiện hữu + `4/4` bài `Web-P0`).
- Vi phạm kiến trúc / kích thước file: **`0` vi phạm** (`guardrails_baseline.json` giữ nguyên tuyệt đối).

### Bằng chứng nghiệm thu thực tế (`Fresh Release Verification & Adversarial Hardening — 2026-12-01`)
- **Build Release (`out/vscode-build`, MSVC 14.44 x64):** Exit `0` — `TubeCAD.exe` (`7,504,384` bytes), `tubecad_worker.exe` (`3,525,120` bytes), `107` private SDK runtime DLLs, và toàn bộ `89` mục tiêu thực thi kiểm thử; đồng thời dựng độc lập với `-DTUBECAD_SLVS_LINEAR_ARENA=ON` (`0` `mimalloc`, `0` `platformbase.cpp`) cho cả `test_sketch_solver.exe` (**`5/5` PASS**) lẫn `test_web_p0_portability.exe` (**`100%` PASS**, gồm chặn tràn số nguyên `AllocTemporary(SIZE_MAX - 3U)`).
- **Full Sequential `CTest` Release (`89/89` PASS — `100%`, `0` failed, `292.72s`):**
  - Log đầy đủ: [ctest_full_89_of_89_release.log](../../debug_output/web-p0/ctest_full_89_of_89_release.log) | JUnit XML: [ctest-web-p0-release.xml](../../debug_output/web-p0/ctest-web-p0-release.xml).
  - `#85 WebP0PortabilityAndArenaTest`: **PASS (`2.42s`)** — `ScanBvh` đơn luồng khớp 1.000 tia `|dt| <= 1e-6 mm`, `SlvsLinearArena` giải 1.000 vòng Sketch nghiêng `37°` 18 ràng buộc (`DOF == 0`, `1e-9 mm`, `0` rò rỉ, phục hồi sạch sau `SlvsFatalErrorException`, chặn tràn `SIZE_MAX - 3U`), `FlightRecorder` xả không luồng + cặp DPO.
  - `#86 WebP0TcmsSceneTessellatorTest`: **PASS (`2.06s`)** — `TCMS v1` `0` đường chéo mặt phẳng, `0` cạnh seam mặt trụ, giữ đúng `TopLoc_Location != Identity`, ánh xạ $O(1)$ `triangleIndex/segmentIndex <-> Handle (B1.F*, T1.F*, T2.E*)` tách theo thân, giải mã `"SK2D"` đa lỗ nghiêng `37°` + fallback nối cầu đa lỗ 2D (`triangulatePolygonWithHoles2D`, loại sạch đa giác nơ tự cắt) + `"DATM"` + `"SLOD"` + `"GPRE"` (gồm cả phép xoay `45°` quanh `COM`), căn lề 2 tầng `8B/4B` `uint64_t` và chặn đủ vector hỏng `ERR_TCMS_*` (tràn `uint32_t`, thiếu `"STRN"`, trùng mục `ERR_TCMS_DUPLICATE_SECTION`, lệch chỉ số `nameStrId`/`adjFaceSlot`).
  - `#87 WebP0StlStreamIngestorTest`: **PASS (`1.15s`)** — Binary `"solid ..."` & ASCII (có/không `\n` cuối) qua các mảnh `16 MiB / 4096 B / 53 B / 13 B / 1 B` khớp bit-exact `ImmutableRawMesh::loadFromFile` với `0` sao chép khi `finish()` (`fromPrevalidatedBuffers`); stream thực tế **`PG1_aligned.stl` (`366,432,134` bytes / `7,328,641` tam giác, `22` mảnh `16 MiB`) nạp thuần CPU trong `0.83s` (`1.11s` cả đọc đĩa, `< 2.0s`), `vertexReallocCount == 0`, `contentDigest64 == 0xc9a5efa46480b016`**; chặn đủ `ERR_STL_UNEXPECTED_EOF`, `ERR_STL_TRAILING_BYTES`, `ERR_STL_BUDGET_EXCEEDED` trên cả Binary (`0` byte cấp phát) lẫn ASCII (`shrink_to_fit`), `ERR_STL_CORRUPT_BINARY`, `ERR_STL_NO_FINITE_TRIANGLES`, `ERR_STL_LINE_OVERFLOW`.
  - `#88 WebP0WebSocketWorkerTest`: **PASS (`4.51s`, `0` tiến trình mồ côi)** — `tubecad_worker.exe --mode=web-ws --port=0` bắt tay RFC 6455 `101` (kể cả header `Connection` tách dòng RFC 7230), gửi gối đầu khung `MASK=1` khớp `rpcRequestId` trên `TCMS v1` & `TCEX v1` (`R_total == 10.0`, STEP chứa đủ `B1 + T1 + T2` qua `WriteStream`), `workspace.serialize/load` khớp `stateHash`, `export_dxf_bytes` (`AC1009`), `export_ybc_json` (`DEC-SC-004` + ẩn ống `hiddenTubeMemberIds`), `includeOrthoQuadPngBase64` (`1024×1024` PNG), `TCSB v1` `24B` binary stream, `FIN=0 -> Ping/Pong -> FIN=1`, `workspace.undo` xóa sạch `GPRE` cũ, `--workspace-root` tiếng Việt có dấu gạch chéo cuối + chặn `..` thoát gốc, `sandbox.shutdown`, và chặn đủ `403` CSWSH `Origin` (gồm cả gửi đúp 2 header `Origin`), `401` `Token`, `Close 1002` (unmasked / 1-byte Close / non-minimal length), `ERR_WS_HOST_FS_DISABLED` (kể cả qua `ImportedBodyFeature::sourceStepPath` và `.tcproj v3 canonicalParams`), `--host=0.0.0.0` exit `1`.
- **Architecture Guardrails (`check_guardrails.ps1`):** Exit `0` trên **`673` file C++ first-party** (`32` ratchets không đổi, `legacyCoreVtkAllowlist: 0`, `MainWindow.cpp = 380` dòng, **`0` vi phạm**) — [guardrails_web_p0.log](../../debug_output/web-p0/guardrails_web_p0.log).
- **Giới hạn chưa kiểm chứng ở chặng `Web-P0`:** Chưa biên dịch thực tế bằng trình biên dịch chéo Emscripten (`emcmake` / `em++` sang `wasm32`) và chưa chạy trình duyệt thực tế nối WebSocket (vì việc dựng `out/wasm-sdk/` thuộc phạm vi **`Web-P1`** và ứng dụng `apps/web-lite/` thuộc **`Web-P2`**).
