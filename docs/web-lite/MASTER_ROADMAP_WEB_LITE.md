# Lộ Trình Chiến Lược & Kiến Trúc Tổng Thể: `TubeCAD Desktop Pro` + `TubeCAD Web Lite` (Dual-Edition, Shared C++17 Kernel)

- **Mã tài liệu:** `MASTER-ROADMAP-WEB-LITE-v1.0`
- **Ngày lập:** `2026-12-01`
- **Trạng thái:** **`APPROVED & COMPLETED (SIGNED-OFF) — TOÀN BỘ 5 CHẶNG WEB-P0, WEB-P1, WEB-P2, WEB-P3 & WEB-P4 ĐÃ HOÀN TẤT & NGHIỆM THU 100% (2026-12-08, DEC-SC-055)`**
- **Chế độ khảo sát nền:** **100% READ-ONLY đối với mã nguồn C++/CMake sản xuất** — đối chiếu trực tiếp `85/85` bài `CTest` Release hiện hành, [CMakeLists.txt](../../CMakeLists.txt), 7 thư viện Tầng 1–2 trong `libs/TubeCAD.*`, Private SDK [sdk-manifest.json](../../out/mini-cad-sdk/20261108_p1_01/sdk-manifest.json) (`OCCT 7.9.0`, `Qt 6.8.3`, `Eigen 3.4.0`, `VTK 9.3.1`), và bộ rào chắn [check_guardrails.ps1](../../.agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1) (`32` ratchets, `legacyCoreVtkAllowlist = []`, `MainWindow.cpp = 380` dòng).
- **Đặc tả chi tiết các chặng đã duyệt & hoàn tất:** [SPEC_WEB_P0.md](./SPEC_WEB_P0.md) · [SPEC_WEB_P1.md](./SPEC_WEB_P1.md) · [SPEC_WEB_P2.md](./SPEC_WEB_P2.md) · [SPEC_WEB_P3.md](./SPEC_WEB_P3.md) · [SPEC_WEB_P4.md](./SPEC_WEB_P4.md)

---

## 1. Tầm Nhìn Sản Phẩm & Ma Trận Hai Phiên Bản (`Dual-Edition Strategy`)

Thay vì ép một kiến trúc duy nhất phải gánh cả bài toán quét laser 3D hàng chục triệu tam giác lẫn bài toán mở nhanh không cần cài đặt trên trình duyệt, `TubeCAD` áp dụng mô hình **Một Hạt Nhân C++17 Duy Nhất — Hai Phiên Bản Phân Phối (`Single Kernel, Dual-Edition`)**:

| Trục so sánh | `TubeCAD Desktop Pro` (`TubeCAD.exe`) | `TubeCAD Web Lite` (`Browser / PWA`) |
|---|---|---|
| **Triển khai & Cài đặt** | Bản cài đặt/portable offline trên Windows x64 (`MSVC 14.44` `/MD`) | Mở trực tiếp qua URL trên Chrome / Edge / Firefox / Safari (`0` cài `.exe`, hỗ trợ cài Offline PWA) |
| **Lõi Hình học & DFM (Layer 1–2)** | `TubeCAD.Geometry`, `Scan`, `Solver`, `Parametric`, `Model`, `TubeCore`, `Workspace` (Native x64) | **Cùng 100% mã nguồn C++17 Layer 1–2** biên dịch ra `tubecad_kernel.wasm` (`wasm32` SIMD + Native Exceptions) |
| **Tầng Hiển thị 3D & UI (Layer 3–4)** | `Qt 6.8.3 Widgets` + `VTK 9.3.1 OpenGL2` (5-Zone Fusion/SOLIDWORKS UX) | `Vite + TypeScript + Three.js (WebGL2)` (5-Zone UI đồng nhất ngữ nghĩa, nhận gói nhị phân `TCMS v1`) |
| **Giới hạn STL Scan tham chiếu** | Đa luồng `16` threads `ScanBvh`, không trần `4 GB`, `ScanSharedMemory` `0` copy RAM (`50M+` tam giác) | Tới **`~366 MB` (`PG1_aligned.stl`, `7.33M` tris)** trực tiếp trong `wasm32` nhờ `StlStreamIngestor` (`16 MiB` chunk, `0` nhân đôi RAM); mở rộng không giới hạn khi bật cầu nối `tubecad_worker --mode=web-ws` |
| **Chuẩn File & Trao đổi dữ liệu** | `.tcproj` (`v2/v3`), `STEP AP214` (`mm`), `Flat DXF R12 1:1`, `YBC.json`, `.tctrace.jsonl` | **Tương thích hai chiều 100% không suy hao** (khớp `computeWorkspaceStateHash()` SHA-256) |
| **Trợ lý AI (`Spatial Co-Pilot`)** | `LocalIpcBridge` (`NamedPipe`) nối `tubecad-ai-sidecar` / `Antigravity` + đa worker song song | **`BYOK AI Co-Pilot`** gọi trực tiếp từ trình duyệt tới API Key của người dùng (`Gemini`/`OpenAI`/`Anthropic`/`OpenRouter`) hoặc `Ollama` local (`0` máy chủ trung gian, `0` lưu key phía hãng) |

### Ba nguyên tắc kiến trúc bất biến
1. **Không viết lại toán CAD bằng JavaScript/TypeScript:** Toàn bộ `SolveSpace`, `OCCT 7.9.0` B-Rep/Boolean/Fillet/STEP, `TopoRef v2`, `BentTubeValidator`, `TubeNotchEngine` (bù thành cắt Laser 4 trục `InnerDiameter`), `VerifierLoop`, `CpuOrthoIdShader` và các mô-đun tương lai (`Sheet Metal`, `Assembly`) chỉ tồn tại **một bản C++17 duy nhất ở Tầng 1–2**.
2. **Không dùng `opencascade.js` (Embind toàn bộ 20.000 class OCCT):** Việc phơi toàn bộ đối tượng `TopoDS_Shape` sang JavaScript làm phình `.wasm` lên `40–65 MB`, gây rò rỉ bộ nhớ thủ công (`.delete()`) trên trình duyệt và phá vỡ tính nguyên tử của `CadTransaction`. Ngược lại, `tubecad_kernel.wasm` đóng gói khép kín Layer 1–2 + static `OCCT 7.9.0` (`.a`) sau cổng hẹp **JSON-RPC 2.0 + gói lưới nhị phân `TCMS v1`** (~10 hàm C ABI), cho phép `wasm-ld --gc-sections -O3` cắt bỏ ~80% mã OCCT không dùng tới.
3. **Zero-Server / Offline-First mặc định:** `Web Lite` chạy trọn vẹn trên CDN tĩnh (GitHub Pages / Cloudflare Pages / mạng LAN nội bộ nhà xưởng không có Internet) mà **không yêu cầu cấu hình header `COOP`/`COEP` (`SharedArrayBuffer`)** vốn hay chặn nhúng iframe hoặc tài nguyên ngoài.

---

## 2. Kiến Trúc Hai Tầng Vận Chuyển (`Dual-Transport` — `IKernelTransport`)

Giao diện người dùng `Web Lite` (`TypeScript + Three.js`) tuyệt đối không gọi trực tiếp hàm Wasm hay socket thô, mà giao tiếp hoàn toàn qua hợp đồng bất đồng bộ thống nhất **`IKernelTransport`**:

```mermaid
flowchart TB
    subgraph Browser["Trình duyệt (TubeCAD Web Lite — Vite + TypeScript + Three.js WebGL2)"]
        UI["5-Zone CAD Shell & Interactive Tools<br/>(SchemaDriven FloatingCommandCard + Timeline + BYOK Copilot)"]
        Scene["Three.js Scene Manager & Sub-1ms Picker<br/>(Zero-Copy Float32/Uint32 Views over TCMS v1)"]
        Transport["IKernelTransport Router<br/>(JSON-RPC 2.0 Envelope + Binary TCMS / TCSB Frames)"]
        UI --> Transport
        Transport -->|"ArrayBuffer (TCMS v1)"| Scene

        subgraph Worker["Dedicated Web Worker (Ưu tiên #1: Zero-Server / Offline PWA)"]
            Wasm["tubecad_kernel.wasm (C++17 Layer 1–2)<br/>OCCT 7.9.0 + SolveSpace + TubeCore + VerifierLoop + StlStreamIngestor"]
            OPFS["OPFS / IndexedDB Auto-Save (.tcproj)"]
            Wasm <--> OPFS
        end

        Transport <-->|"postMessage + Transferable ArrayBuffer"| Wasm
    end

    subgraph LocalCompanion["Máy trạm Local tùy chọn (Ưu tiên #2: Scan STL siêu lớn > 500 MB)"]
        ExeWorker["tubecad_worker.exe --mode=web-ws --port=9180<br/>(127.0.0.1 RFC 6455 + Origin/Token Guard + 16-Thread ScanBvh)"]
    end

    Transport -.->|"ws://127.0.0.1:<port>/?token=...<br/>(Cùng JSON-RPC + Binary TCMS v1)"| ExeWorker
```

### Hợp đồng TypeScript `IKernelTransport`

```typescript
export interface KernelBinaryAttachment {
  kind: 'TCMS' | 'TCEX_STEP' | 'TCEX_DXF';
  rpcRequestId: number;
  buffer: ArrayBuffer; // Zero-copy Transferable ArrayBuffer (bắt đầu bằng FourCC "TCMS" hoặc "TCEX")
}

export interface KernelRpcResponse<T = unknown> {
  id: number;
  result?: T;
  error?: { code: number; message: string };
  binaryAttachment?: KernelBinaryAttachment; // Ghép cặp chính xác theo rpcRequestId (an toàn cả khi pipelining)
}

export interface IKernelTransport {
  readonly kind: 'wasm-worker' | 'local-ws';
  call<T = unknown>(method: string, params?: Record<string, unknown>): Promise<KernelRpcResponse<T>>;
  streamStlFile(
    file: File,
    onProgress?: (loadedBytes: number, totalBytes: number) => void
  ): Promise<KernelRpcResponse<{ triangleCount: number; contentDigest64: string }>>;
  dispose(): void;
}
```

1. **`WasmWorkerTransport` (Mặc định — `Zero-Server` & `Offline PWA`):**
   - Nạp `tubecad_kernel.wasm` vào một `Dedicated Web Worker` độc lập để mọi phép Boolean OCCT, cắt ngàm ống hay `ScanBvh` không bao giờ khóa luồng vẽ `60 FPS` của trình duyệt.
   - Gói nhị phân `TCMS v1` sinh ra trong bộ nhớ tuyến tính Wasm được sao sang một `ArrayBuffer` đúng kích thước và chuyển về luồng chính qua danh sách `Transferable` (`postMessage(msg, [tcmsBuffer])` — **`O(1)` chuyển quyền sở hữu con trỏ, `0 ms` tuần tự hóa JSON**).
2. **`LocalWorkerWsTransport` (Tùy chọn tăng tốc — `Heavy Scan Companion`):**
   - Khi kỹ sư cần xử lý file quét khung gầm nguyên xe `> 500 MB – 4 GB` vượt ngưỡng bộ nhớ `wasm32`, chỉ cần chạy `tubecad_worker.exe --mode=web-ws --port=0` trên máy cá nhân và dán mã kết nối cục bộ.
   - Vì cả hai kênh nói **cùng một tập lệnh `SandboxRpcServer`** và trả về **cùng định dạng nhị phân `TCMS v1`**, toàn bộ giao diện `Three.js`, cây lịch sử, công cụ `2-Click Notch` và `BYOK AI Co-Pilot` chuyển mạch trong suốt mà không sửa 1 dòng logic UI.

---

## 3. Hiện Trạng Mã Nguồn Layer 1–2 Đối Chiếu Thực Tế Trong Repo

Kết quả kiểm toán tĩnh toàn bộ `libs/` và `CMakeLists.txt` xác nhận nền tảng hiện tại thuận lợi đặc biệt cho WebAssembly, kèm **6 điểm kỹ thuật thực tế cần xử lý chính xác**:

1. **Tầng 1 (`TubeCAD.Geometry`, `TubeCAD.Scan`, `TubeCAD.Solver`) đã sạch `0%` Qt, `0%` VTK:**
   - [libs/TubeCAD.Scan/CMakeLists.txt](../../libs/TubeCAD.Scan/CMakeLists.txt) chỉ liên kết `Eigen3::Eigen`.
   - [ScanSharedMemory.cpp](../../libs/TubeCAD.Scan/src/ScanSharedMemory.cpp) đã bọc sẵn `#ifdef _WIN32` quanh `CreateFileMappingW` / `MapViewOfFile`.
   - **Phát hiện thực tế #1 (`ScanBvh.cpp`):** Dòng `345–387` và `436–448` của [ScanBvh.cpp](../../libs/TubeCAD.Scan/src/ScanBvh.cpp) gọi `std::thread` khi `triCount >= kParallelBuildThreshold`. Trên Web Worker đơn luồng (không bật `SharedArrayBuffer`/`-pthread`), `std::thread` ném ngoại lệ `EAGAIN`. May mắn là `ScanBvh.cpp` đã có sẵn nhánh tuần tự `numThreads == 1U` (`buildSubtreeIterative`), chỉ cần khóa `numThreads = 1U` dưới `#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)`.
   - **Phát hiện thực tế #2 (`mimalloc` & `DebugPrint` trong `TubeCAD.Solver`):** [libs/TubeCAD.Solver/thirdparty/build-slvs/CMakeLists.txt](../../libs/TubeCAD.Solver/thirdparty/build-slvs/CMakeLists.txt) (dòng `27, 61`) đang biên dịch tĩnh `mimalloc-static` để cấp phát vùng nhớ tạm trong [platformbase.cpp](../../libs/TubeCAD.Solver/thirdparty/solvespace/src/platform/platformbase.cpp) (`AllocTemporary` / `FreeAllTemporary` + `DebugPrint`). Trên `wasm32`, `mimalloc` xung đột với bộ cấp phát bộ nhớ tuyến tính của Emscripten. Thay thế `platformbase.cpp` ngay bên trong `SLVS_SOURCES` của `build-slvs/CMakeLists.txt` bằng `SlvsLinearArena.cpp` (cấp phát khối căn lề 16-byte **bắt buộc xóa `0` bằng `std::memset` khớp hợp đồng `mi_heap_zalloc`** cho `Expr` trong `expr.cpp`, đặt lại con trỏ `O(1)` trong `FreeAllTemporary()`, và định nghĩa `SolveSpace::Platform::DebugPrint` để giữ thứ tự liên kết thư viện tĩnh `wasm-ld`) giúp `libslvs` thuần C++17 100% mà không đụng vào cây mã nguồn `thirdparty/solvespace/`.
2. **Tầng 2 (`TubeCAD.Parametric`, `TubeCAD.Model`, `TubeCAD.TubeCore`, `TubeCAD.Workspace`) đã sạch `0%` VTK/QtGui/QtWidgets:**
   - **Phát hiện thực tế #3 (Tập con `Qt6::Core` rất hẹp & công cụ Host `moc.exe` có sẵn):** Toàn bộ 4 thư viện Tầng 2 chỉ dùng chuỗi/JSON/nén/băm của `Qt6::Core` (`QString`, `QByteArray`, `QJson*`, `qCompress`/`qUncompress`, `QCryptographicHash`, `QFile`/`QSaveFile`, `QUuid`) và đúng **5 lớp dữ liệu có `Q_OBJECT`** (`DependencyGraph`, `IDocument`, `PartDocument`, `AssemblyDocument`, `DrawingDocument`) + `LocalIpcBridge` (chỉ dùng trên Desktop). Đặc biệt, kiểm tra [out/mini-cad-sdk/20261108_p1_01/qt/bin/](../../out/mini-cad-sdk/20261108_p1_01/sdk-manifest.json) xác nhận đã có sẵn `moc.exe`, `cmake_automoc_parser.exe` và `qtpaths6.exe` của đúng phiên bản `Qt 6.8.3` để làm `QT_HOST_PATH` khi biên dịch chéo sang Wasm!
   - **Phát hiện thực tế #4 (`Qt6::Network` vs `Qt6::WebSockets`):** Trong SDK nội bộ đã có `Qt6NetworkConfig.cmake` (đang link vào [libs/TubeCAD.Workspace/CMakeLists.txt](../../libs/TubeCAD.Workspace/CMakeLists.txt)) nhưng **không có `Qt6WebSockets`**. Vì vậy, viết trực tiếp máy chủ RFC 6455 nhẹ trên `QTcpServer` + `QTcpSocket` + `QCryptographicHash::Sha1` ở `Web-P0` giúp tận dụng 100% SDK hiện có mà không phải biên dịch thêm module Qt mới cho Windows.
   - **Phát hiện thực tế #5 (`FlightRecorder.cpp` & `CadContextSnapshot.cpp`):** Dòng `327` của [FlightRecorder.cpp](../../libs/TubeCAD.Workspace/src/FlightRecorder.cpp) khởi tạo vô điều kiện luồng nền `std::thread writerThread` ngay trong hàm tạo (cần bổ sung nhánh xả đồng bộ không luồng dưới `!defined(__EMSCRIPTEN_PTHREADS__)`), và dòng `344` của [CadContextSnapshot.cpp](../../libs/TubeCAD.Workspace/src/CadContextSnapshot.cpp) hiện chỉ chạy `CpuOrthoIdShader` khi truyền đường dẫn đĩa `orthoQuadSheetPngPath` (cần mở thêm cờ `includeOrthoQuadPngBase64` trong bộ nhớ cho cả `web-ws` và `wasm32`).
   - **Phát hiện thực tế #6 (Chuỗi phụ thuộc `TKDESTEP` & `TKDESTL` $\rightarrow$ `TKXCAF` $\rightarrow$ `TKService`/`TKV3d` trong `OCCT 7.9.0`):** Kiểm tra trực tiếp [OpenCASCADEDataExchangeTargets.cmake](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/cmake/OpenCASCADEDataExchangeTargets.cmake) (dòng `77, 85, 101`) và [Font_FTFont.hxx](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/inc/Font_FTFont.hxx) xác nhận trong `OCCT 7.9.0`, cả `TKDESTEP` lẫn `TKDESTL` đều liên kết qua `TKXCAF`, và `TKXCAF` tham chiếu cố định tới `TKService`, `TKV3d`, `TKVCAF`. Nếu chỉ đặt `BUILD_MODULE_Visualization=OFF` đơn thuần, CMake của OCCT sẽ tự động tắt luôn `TKXCAF`/`TKDESTEP`/`TKDESTL`! Cấu hình chuẩn xác cho `out/wasm-sdk/` là tắt toàn bộ backend đồ họa/ngoại vi (`USE_OPENGL=OFF`, `USE_GLES2=OFF`, `USE_XLIB=OFF`, `USE_FREETYPE=OFF`, `USE_VTK=OFF`, `USE_FREEIMAGE=OFF`, `USE_FFMPEG=OFF`, `USE_OPENVR=OFF`, `USE_TBB=OFF`, `USE_DRACO=OFF`) đồng thời giữ `TKService;TKV3d;TKVCAF` ở dạng thư viện tĩnh không phụ thuộc hệ thống (không biên dịch `TKOpenGl`/`TKOpenGles`/`TKIVtk`), để `wasm-ld --gc-sections` cắt bỏ 100% các `.o` hiển thị không được gọi.

---

## 4. Lộ Trình Phân Rã 4 Chặng Độc Lập (`Web-P0` $\rightarrow$ `Web-P3`)

Mỗi chặng có sản phẩm bàn giao độc lập, cổng kiểm thử tự động rõ ràng và không phá vỡ nhánh `Desktop Pro` (`85/85` `CTest` nền):

### Chặng `Web-P0` — C++ Kernel Web-Readiness, Gói Lưới `TCMS v1`, `StlStreamIngestor` & Cầu nối `web-ws`
> **Đặc tả sẵn sàng code ngay:** Xem [SPEC_WEB_P0.md](./SPEC_WEB_P0.md). Chặng này thực thi và kiểm chứng trực tiếp trên toolchain MSVC x64 hiện có (`85 -> 89` bài `CTest`), chưa cần cài `emsdk`.

- **Mục tiêu kỹ thuật:**
  1. Cô lập sạch toàn bộ điểm phụ thuộc OS/luồng/mạng ở Tầng 1–2 (`ScanSharedMemory`, `ScanBvh`, `FlightRecorder`, `LocalIpcBridge`, `SandboxRpcEngine`, `slvs` arena).
  2. Hiện thực `WebSceneTessellator` (`libs/TubeCAD.Workspace`) xuất gói nhị phân **`TCMS v1`** căn lề 8-byte: lưới mặt B-Rep có pháp tuyến mượt theo UV mặt cong + sắc cạnh tại ranh giới `TopoDS_Face`, đường cạnh B-Rep thật (`0` nét chéo tam giác giả, `0` đường seam mặt trụ nhờ `BRep_Tool::IsClosed(edge, face)`), bảng ánh xạ hai chiều $O(1)$ `triangleIndex <-> "B1.F1"` và `segmentIndex <-> "T1.E2"`, đường nét Sketch 2D chiếu qua hệ trục 3D tổng quát `(Origin, U, V, N)` kèm miền kín tô màu, Datum và lưới `GridLodBuilder` STL.
  3. Hiện thực `StlStreamIngestor` (`libs/TubeCAD.Scan`) nạp trượt từng mảnh `16 MiB` (`reserve()` đúng 1 lần từ byte `80..83`, ghép phần dư cắt ngang bản ghi `50-byte`, chặn tràn `uint32` trên `wasm32`, khớp tuyệt đối mã băm FNV-1a `0xc9a5efa46480b016` trên `PG1_aligned.stl` `366.4 MB`).
  4. Mở rộng `SandboxRpcServer` và thêm chế độ `tubecad_worker.exe --mode=web-ws --port=<port>` (RFC 6455 trên `Qt6::Network`, mặc định khóa cứng `127.0.0.1` + kiểm tra `Origin` + `Token` chống CSWSH) truyền JSON-RPC + khung nhị phân `TCMS v1` / `TCSB`.
- **Giá trị mở khóa sớm:** Ngay khi xong `Web-P0`, có thể phát triển và test song song giao diện `Three.js` thực tế nối vào `tubecad_worker --mode=web-ws` trong lúc `Web-P1` biên dịch SDK Wasm!

---

### Chặng `Web-P1` — Xây Dựng `out/wasm-sdk/`, Xử Lý Gọn `Qt6::Core` Layer 2 & Đóng Gói `tubecad_kernel.wasm`

- **1. Cô lập Toolchain & Cờ Biên Dịch Chuẩn (`out/wasm-sdk/`):**
  - Toàn bộ mã nguồn và thư viện tĩnh Wasm đặt tách biệt hoàn toàn tại `out/wasm-sdk/` (tuyệt đối không chạm vào `out/mini-cad-sdk/20261108_p1_01/` hay `out/vscode-build/`).
  - Khóa phiên bản `emsdk` (ưu tiên **`3.1.56`** — bản chuẩn khớp chính thức với `Qt 6.8.3` không bị cảnh báo kiểm tra phiên bản, hoặc `3.1.64+` kèm `-DQT_NO_EMSDK_VERSION_CHECK=ON` khi tự biên dịch toàn bộ từ nguồn) và áp dụng **đồng nhất một bộ cờ ABI** trên mọi thư viện tĩnh (`OCCT`, `Qt6Core-wasm`, `slvs`, `TubeCAD.*`):
    ```text
    Compile flags: -O3 -flto -fwasm-exceptions -msimd128 -DNDEBUG
    Link flags:    -O3 -flto -fwasm-exceptions -msimd128 -Wl,--gc-sections
                   -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=worker
                   -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=67108864 -sMAXIMUM_MEMORY=4294967296
                   -sFILESYSTEM=1 -lidbfs.js
    ```
  - **Lý do kỹ thuật bắt buộc của từng cờ (và cấm tuyệt đối `-DNo_Exception`):**
    - `-fwasm-exceptions` + **`-DBUILD_RELEASE_DISABLE_EXCEPTIONS=OFF`** (trên OCCT): Kích hoạt đặc tả **WebAssembly Native Exception Handling** (hỗ trợ phần cứng trên Chrome 95+, Edge 95+, Firefox 100+, Safari 15.2+, Node 18+). Nhân `TubeCAD` bắt ngoại lệ `catch (const Standard_Failure&)` khi Fillet/Boolean/LProp suy biến và `SolveSpace` bắt `SlvsFatalErrorException` bên trong `Slvs_Solve`. **CẤM TUYỆT ĐỐI định nghĩa `-DNo_Exception`** (cờ mặc định Release của OCCT trên Windows): kiểm tra [gp_VectorWithNullMagnitude.hxx](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/inc/gp_VectorWithNullMagnitude.hxx) và [Standard_NullObject.hxx](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/inc/Standard_NullObject.hxx) cho thấy `-DNo_Exception` biến mọi chốt chặn `*_Raise_if(...)` thành rỗng; trên `wasm32`, việc giải tham chiếu `Handle` rỗng hoặc chia vector `0` khi đó sẽ gây lỗi phần cứng `RuntimeError: unreachable` / đọc tràn bộ nhớ **không thể bắt bằng `try/catch`** và làm chết ngay lập tức Web Worker!
    - `-msimd128`: Kích hoạt tập lệnh vector 128-bit (`v128`) cho `Eigen 3.4.0` (`EIGEN_VECTORIZE_WASM_SIMD128` / tự động qua Clang), tăng tốc `2x–3.5x` cho `ScanBvh` raycast, `ScanPrimitiveFitter` (SVD/LM) và bộ đổ bóng `CpuOrthoIdShader`.
    - `-sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=4GB`: Khởi điểm chỉ chiếm `64 MB` RAM cho các bản vẽ Bracket/Khung ống thông thường, tự động giãn nở tuyến tính tới tối đa `4 GB` khi người dùng nạp lưới STL `366 MB`.

- **2. Cấu hình biên dịch tĩnh `OCCT 7.9.0` (`out/wasm-sdk/occt-7.9.0-wasm/`):**
  - Biên dịch từ tag chính thức `V7_9_0` với `BUILD_LIBRARY_TYPE=Static` và **`BUILD_RELEASE_DISABLE_EXCEPTIONS=OFF`** (để giữ nguyên ngoại lệ `Standard_Failure` cho `-fwasm-exceptions`):
    - Bật các module lõi: `BUILD_MODULE_FoundationClasses=ON`, `BUILD_MODULE_ModelingData=ON`, `BUILD_MODULE_ModelingAlgorithms=ON`, `BUILD_MODULE_ApplicationFramework=ON`, `BUILD_MODULE_DataExchange=ON`, kèm `BUILD_MODULE_Visualization=OFF` + **`BUILD_ADDITIONAL_TOOLKITS="TKService;TKV3d;TKVCAF"`** (cung cấp đúng các mục tiêu tĩnh không-OpenGL mà `TKXCAF` $\leftarrow$ `TKDESTEP`/`TKDESTL` yêu cầu, đồng thời loại bỏ hẳn `TKOpenGl`, `TKOpenGles`, `TKIVtk`, `TKD3DHost`, `TKDEVRML`, `TKRWMesh`).
    - Tắt sạch ngoại vi đồ họa/hệ thống: `BUILD_MODULE_Draw=OFF`, `USE_OPENGL=OFF`, `USE_GLES2=OFF`, `USE_XLIB=OFF`, `USE_FREETYPE=OFF` (`Font_FTFont` trong `TKService` tự tắt qua `#ifdef HAVE_FREETYPE`), `USE_VTK=OFF`, `USE_FREEIMAGE=OFF`, `USE_FFMPEG=OFF`, `USE_OPENVR=OFF`, `USE_TBB=OFF`, `USE_TCL=OFF`, `USE_TK=OFF`, `USE_DRACO=OFF`, `USE_RAPIDJSON=OFF`.

- **3. Phương án xử lý gọn `Qt6::Core` ở Layer 2 (So sánh & Chốt kiến trúc):**

  | Phương án | Cách thức thực hiện | Ưu điểm & Rủi ro | Quyết định |
  |---|---|---|---|
  | **Phương án A (Chủ lực — Khuyến nghị chốt cho `Web-P1`)**: Biên dịch tĩnh tối giản `Qt 6.8.3 Core` (`qtbase` headless single-thread) vào `out/wasm-sdk/qt-wasm/` | Dùng `-DQT_HOST_PATH=C:/Users/PC/Documents/stl_CAD/out/mini-cad-sdk/20261108_p1_01/qt` sẵn có trong repo để chạy `moc.exe` trên host; cấu hình `qtbase` `6.8.3` với `-platform wasm-emscripten -static -release -no-pch -no-gui -no-widgets -no-opengl -no-dbus -no-sql -no-icu -no-feature-thread -DFEATURE_network=OFF` kèm `-fwasm-exceptions -msimd128 -flto`. Trên CMake dự án, bọc `if(NOT EMSCRIPTEN)` quanh `Qt6::Network` và **cả cặp `.h` + `.cpp`** của `LocalIpcBridge` & `WebSocketRpcServer` (ngăn `AUTOMOC` sinh `moc_*.cpp` mồ côi). | **`0` dòng refactor trên hơn 60 file Layer 2**; đảm bảo khớp tuyệt đối thứ tự khóa `QJsonDocument::Compact` (giữ bất biến `computeWorkspaceStateHash()` SHA-256 giữa `.exe` và `.wasm`), giữ nguyên `qCompress`/`qUncompress` (`inlineBrepZ`, `PngAndFontCodec`) và xuất STEP/DXF trực tiếp trong RAM (`WriteStream` / `QByteArray`). Sau LTO + `--gc-sections`, phần `libQt6Core.a` + `zlib` thực tế giữ lại chỉ khoảng `~1.2–1.5 MB` raw (`~450 KB` nén Brotli). | **CHỌN LÀM ĐƯỜNG CHÍNH (`PRIMARY`)** |
  | **Phương án B (Dự phòng siêu gọn — `TubeCAD.QtCoreWasmShim`)**: Lớp đệm tương thích 18 kiểu `Qt6::Core` (`cmake/wasm-qtcore-shim/`) | Ánh xạ đúng 18 kiểu đang dùng ở Tầng 2 (`QString`, `QByteArray`, `QJson*` trên `yyjson`/`nlohmann`, `qCompress` trên `-sUSE_ZLIB=1`, `QCryptographicHash` SHA-256 RFC 6234, macro `Q_OBJECT` rỗng khi tắt `AUTOMOC`). | Không cần build `qtbase` (~15 phút một lần duy nhất), giảm thêm ~`450 KB` Brotli; nhưng có nguy cơ lệch định dạng số thực JSON (`10` vs `10.0`) làm lệch `stateHash` nếu không viết bộ định dạng tương đương 100% với Qt. | **GIỮ LÀM DỰ PHÒNG (`FALLBACK`)** nếu cần tối ưu kích thước cực đoan |

- **4. Cổng C ABI Hẹp & Kích thước gói thực tế đạt được (`tubecad_kernel.wasm`):**
  - Xuất đúng 15 hàm `extern "C"` (`EMSCRIPTEN_KEEPALIVE`) làm cầu nối hẹp giữa Web Worker JS và `SandboxRpcServer` + `StlStreamIngestor` (`tc_abi_version`, `tc_kernel_create`, `tc_kernel_destroy`, `tc_alloc`, `tc_free`, `tc_rpc_invoke`, `tc_rpc_push_binary`, `tc_stl_stream_push`, `tc_last_json_ptr`, `tc_last_json_len`, `tc_take_binary_frame_ptr`, `tc_take_binary_frame_len`, `tc_clear_binary_frame`, `tc_verify_wasm_eh_guard`, `tc_verify_slvs_fatal_recovery`).
  - Ngân sách dung lượng mục tiêu sau `wasm-opt -O3` + nén tĩnh `.wasm.br` (Brotli level 11): **`~5.5 MB – 8.5 MB` tải lần đầu** — kết quả thực tế đạt **`5.766 MiB` (`6,046,567` bytes)** (lưu vĩnh viễn trong Cache Storage của Service Worker PWA $\rightarrow$ các lần mở sau nạp trong **`< 300 ms`**).
  - **Cổng nghiệm thu `Web-P1`:** Bộ test tự động chạy bằng `Node.js` (hoặc `emrun`/Vitest) gọi trực tiếp `tubecad_kernel.wasm` kiểm chứng: giải `SolveSpace` 2D nghiêng `37°`, `Extrude UpToStl`, `Fillet`/`Shell` giữ `TopoRef v2`, `2-Click Notch` `InnerDiameter` (`pen == 0.000 mm`), xuất `STEP`/`DXF`, nạp phân mảnh `PG1_aligned.stl` và chấm điểm `VerifierLoop` khớp sai số `<= 1e-6` so với binary Windows x64.

---

### Chặng `Web-P2` — Giao Diện `Vite + TypeScript + Three.js` 5 Vùng (`apps/web-lite/`), Sketch 60 FPS, Solid & Tube Frame

- **Tổ chức thư mục sạch (`apps/web-lite/`):** Tách biệt hoàn toàn khỏi `src/` và `libs/`, không ảnh hưởng tới `check_guardrails.ps1` hay build CMake mặc định của Desktop.
- **1. Giao diện 5 Vùng Chuẩn Fusion 360 / SOLIDWORKS (`Photo Booth` & `Dark Sky`):**
  - **Vùng 1 (Top Workflow Ribbon):** `1. Scan Prep` | `2. Datum & Slice` | `3. 3D Part` | `4. Tube Frame` | `5. Inspect & Export` + tab ngữ cảnh `SKETCH 2D` tự bật khi vào Sketch.
  - **Vùng 2 (Left Browser):** Cây đối tượng Scan / Datums / Sketches / Solid Bodies (`B1..Bn`) / Tube Members (`T1..Tm`) đồng bộ hai chiều với chọn mặt/cạnh trên 3D.
  - **Vùng 3 (Center Three.js WebGL2 Viewport):** Camera `Orthographic` / `Perspective` kiểu SOLIDWORKS (MMB Orbit, Ctrl+MMB Pan, Spacebar 26-View + `ViewCube`, `SelectionBreadcrumbBar`, phím tắt `[S]` Shortcut Bar & `[D]` Confirm Pill).
  - **Vùng 4 (`SchemaDriven FloatingCommandCard`):** Đọc trực tiếp `ai_feature_schema.json` xuất từ `FeatureRegistry` C++ để tự động dựng form nhập số (hỗ trợ biểu thức có đơn vị `"48.3 / 2 + 1.5 mm"`), ô chọn `TopoRefSlot` (`"B1.F1"`, `"B1.E5"`) và Live Shaded Preview.
  - **Vùng 5 (Bottom `ParametricTimelineBar`):** Lịch sử tham số hỗ trợ Double-Click `Edit Feature`, `Suppress`, thanh kéo `Rollback Bar` và `Ctrl+Z / Ctrl+Y` nối thẳng `workspace.undo / redo`.
- **2. Kết xuất `TCMS v1` Không Sao Chép & Chọn Mặt/Cạnh `< 1 ms` trên `Three.js`:**
  - Tạo trực tiếp `new Float32Array(tcmsBuf, posOff, vCount * 3)` và `new Uint32Array(tcmsBuf, idxOff, tCount * 3)` gắn vào `THREE.BufferGeometry`; đường cạnh B-Rep thật gắn vào `LineSegments2` (`LineMaterial` độ dày pixel ổn định + độ lệch chiều sâu chống nhấp nháy z-fighting, **`0` nét chéo lưới tam giác**).
  - **Thuật toán bắt điểm `< 1 ms`:** Dùng `three-mesh-bvh` trên lưới `BREP` để lấy `hit.faceIndex` trong `< 0.2 ms` $\rightarrow$ tra mảng `triToFaceSlot[hit.faceIndex]` ($O(1)$) ra ngay `"B1.F3"`; đồng thời chiếu khoảng cách đoạn thẳng trên màn hình (`<= 8 px`) trên mảng `BEDG` $\rightarrow$ tra `segToEdgeSlot[segIdx]` ($O(1)$) ra ngay `"B1.E5"`, tô sáng tức thì bằng `geometry.setDrawRange` / nhóm chỉ số `[firstTriangle, triangleCount)` mà không dựng lại geometry!
- **3. Sketch 2D `SolveSpace` `60 FPS` & Quy trình Thiết kế Cốt lõi:**
  - Trong lúc kéo chuột (`pointermove`), gửi gói nhẹ `sketch.solve_drag` tới Worker (`calculateFaileds = 0`, thời gian giải trong Wasm `< 1.5 ms`), cập nhật tọa độ nét vẽ + miền kín tô màu xanh trong suốt ở `60 FPS`; khi nhả chuột (`pointerup`), gộp thành đúng **1 `CadTransaction`** trên ngăn xếp Undo.
  - Hoàn thiện trọn chuỗi: Nạp trượt STL $\rightarrow$ `Fit Plane / Cylinder / Stud` & `Live Section` $\rightarrow$ `Sketch 2D` $\rightarrow$ `Extrude (Normal / Symmetric / UpToStl) / Cut / Revolve / Fillet / Chamfer / HoleWizard / Shell / SplitBody` $\rightarrow$ `BentTube` (cảnh báo đỏ `#EF4444` khi vi phạm `Min Clamp`) + `CutWeldMember` + **`2-Click Laser ID Notch`** + `Corner Gusset` $\rightarrow$ Lưu/mở `.tcproj` (OPFS + tải file) & xuất `STEP` / `Flat DXF 1:1` / `YBC`.

---

### Chặng `Web-P3` — `BYOK AI Co-Pilot` & Vòng Lặp Tự Sửa Lỗi Đóng Kín Ngay Trong Trình Duyệt

```mermaid
sequenceDiagram
    participant User as Kỹ sư (Ctrl+K trên Web Lite)
    participant App as Browser BYOK Orchestrator (TS)
    participant Wasm as tubecad_kernel.wasm (Web Worker)
    participant LLM as User API Key (Gemini/OpenAI/Claude) hoặc Ollama Local

    User->>App: Nhập yêu cầu ("Tạo tai bắt M10 dày 8mm cách mặt STL 1.5mm + gân tăng cứng")
    App->>Wasm: workspace.capture_snapshot (Standard + includeOrthoQuadPngBase64=true, 0 disk I/O)
    Wasm-->>App: brepWingedGraph ("B1.F*", "T1.E*") + orthoQuadSheetPngBase64 Set-of-Mark
    loop Tự sửa lỗi đóng vòng tối đa <= 3 lượt (0 Backend hãng)
        App->>LLM: HTTPS trực tiếp (BYOK Key trong sessionStorage) / http://127.0.0.1:11434
        LLM-->>App: Mã TubeScript Pythonic DSL
        App->>App: Trình biên dịch AST danh sách trắng (TS, 0 eval) -> CadTransaction JSON
        App->>Wasm: sandbox.verify_candidate(CadTransaction)
        Wasm-->>App: SandboxVerifyReport (BRepCheck + TopoRef v2 + 5 Shop-Floor DFM Oracles + R_total)
    end
    App->>Wasm: workspace.stage_or_commit(stageMode="GhostPreview", returnSceneTcms=true)
    Wasm-->>App: Khung nhị phân GPRE (TCMS v1) -> Hiển thị 3D Ghost bán trong suốt
    User->>App: Nhấn [Tab] Chấp nhận | [✎ Tune in Card] Tinh chỉnh | [Esc] Hủy bỏ
```

- **Quyền riêng tư & Chi phí hạ tầng bằng `0` (`Zero-Backend BYOK`):**
  - Người dùng tự dán API Key cá nhân (`Gemini`, `OpenAI`, `Anthropic`, `OpenRouter`) hoặc trỏ về máy chủ nội bộ `http://127.0.0.1:11434/v1` (`Ollama` / `vLLM` / `LM Studio` — cần bật `OLLAMA_ORIGINS` cho phép domain Web Lite).
  - Mặc định API Key **chỉ giữ trong `sessionStorage` theo phiên tab** (tự xóa khi đóng tab; nếu người dùng chủ động tích *"Nhớ trên thiết bị này"*, mã hóa bằng `WebCrypto SubtleCrypto AES-GCM`). Tuyệt đối không gửi key hay bản vẽ CAD qua bất kỳ máy chủ nào của TubeCAD.
- **Tái sử dụng trọn vẹn bộ não kiểm định C++ ngay trong Wasm:**
  - Chuyển đổi bộ biên dịch cây cú pháp giới hạn `TubeScript` (~400 dòng Python ở [tools/tubecad-ai-sidecar/](../../tools/tubecad-ai-sidecar/tubecad_sidecar/prompt_builder.py)) sang TypeScript thuần (`0` `eval`/`new Function`), giữ nguyên 100% cú pháp `ws.sketch`, `ws.extrude`, `ws.bent_tube`, `ws.notch(..., mode='InnerDiameter')` đã đạt **`100% Pass@3` (`40/40`)** trên `Track B2`.
  - Đặc biệt: nhờ [CpuOrthoIdShader.cpp](../../libs/TubeCAD.Workspace/src/CpuOrthoIdShader.cpp) và [PngAndFontCodec.cpp](../../libs/TubeCAD.Workspace/src/PngAndFontCodec.cpp) đã được viết **thuần CPU 100% không cần OpenGL/VTK**, `tubecad_kernel.wasm` kết xuất thẳng ảnh chiếu trực giao `2x2` `1024×1024` có gắn nhãn Set-of-Mark (`"B1.F1"`, `"B1.E5"`) ngay trong Web Worker để gửi kèm cho VLM kiểm tra thị giác (`CADCodeVerify`)!

---

## 5. Định Hướng Mở Rộng Dài Hạn: `Sheet Metal` & `Assembly` ("Viết 1 Lần Ở Layer 2 — Chạy Trên Cả 3 Mặt Trận")

Nhờ khóa chặt ranh giới **Eo Thắt Chuẩn (`IFeatureDefinition` + `CadTransaction` + `TopoRef v2` + `TCMS`)** ở Tầng 2, hai mảng mở rộng lớn tiếp theo sẽ tự động chạy đồng thời trên **Desktop Pro (`VTK`)**, **Web Lite (`Three.js + Wasm`)** và **AI Co-Pilot (`TubeScript` + `VerifierLoop`)**:

### 5.1. Kim Loại Tấm (`Sheet Metal` — K-Factor, Edge Flange & Trải Phẳng Bend DXF)
- **Đặt tại Tầng 2 (`libs/TubeCAD.SheetMetal` hoặc mở rộng `TubeCAD.Model`, `0%` VTK/QtGui):**
  1. **Bảng thông số vật liệu & cối chấn (`SheetMetalRule`):** Bề dày tôn $t$ (`mm`), bán kính chấn trong $R_i$ (`mm`), hệ số lớp trung hòa **`K-Factor`** ($K \in [0.25, 0.50]$, mặc định $K = 0.40$ cho thép tấm chấn không khí), kiểu rãnh thoát góc `ReliefType` (`Rectangular | Obround | Tear`, rộng $\ge t$, sâu $\ge R_i + t$).
  2. **Công thức trải phẳng chuẩn xưởng chấn CNC:** Với góc chấn bù $\theta \in (0^\circ, 180^\circ)$:
     $$\text{BA}(\theta) = \theta_{\text{rad}} \cdot (R_i + K \cdot t), \qquad \text{OSSB}(\theta) = \tan\!\left(\frac{\theta}{2}\right) \cdot (R_i + t), \qquad \text{BD}(\theta) = 2\,\text{OSSB}(\theta) - \text{BA}(\theta)$$
  3. **Các Feature tham số đăng ký vào `FeatureRegistry`:**
     - `sheet.base_flange`: Đùn tấm gốc từ `Sketch` kín với bề dày đồng nhất $t$, gắn nhãn ngữ nghĩa `TopoRole` (`SheetStationaryWeb`, `SheetOppositeWeb`, `SheetThicknessEdge`) vào `FeatureShapeHistory`.
     - `sheet.edge_flange`: Chọn một hoặc nhiều cạnh chiều dày `"B1.E*"` qua **`TopoRef v2`**, dựng cung uốn đồng trục $(R_i, R_i + t)$ + cánh phẳng theo góc $\theta$, chiều dài cánh (`OuterVirtualSharp | InnerTangent`), vị trí vật liệu (`MaterialInside | MaterialOutside | BendOutside`) và tự động cắt rãnh thoát chấn ở hai đầu mép!
     - `sheet.miter_flange` / `sheet.hem` / `sheet.unfold_cut_refold` (trải tạm thời để đục lỗ vắt ngang đường chấn rồi gấp lại).
  4. **Bộ Trải Phẳng Kép & Xuất `Bend DXF 1:1` (`SheetMetalUnfolder` + `BendDxfExporter`):**
     - Dựng **Cây Kề Mặt Phẳng – Mặt Trụ Uốn (`Web-Bend Adjacency Tree`)** gốc tại `StationaryFace`, biến đổi cứng các mặt phẳng con ra mặt phẳng 2D cách nhau đúng khoảng $\text{BA}(\theta)$.
     - Mở rộng [FlatPlateDxfExporter](../../libs/TubeCAD.Model/include/TubeCAD/Model/Persistence/FlatPlateDxfExporter.h) thành `BendDxfExporter` xuất DXF R12 tách lớp chuẩn máy cắt Laser + chấn CNC: `OUTER_CUT`, `INNER_CUT`, `BEND_UP` (nét đứt kèm chữ `"UP 90° R2.0 K0.40"`), `BEND_DOWN` và `BEND_EXTENTS`.
     - **Tự động thêm Oracle DFM thứ 6 vào `VerifierLoop`:** Kiểm tra va chạm tự cắt khi trải phẳng (`DFM_SHEET_FLAT_OVERLAP`), chiều dài cánh tối thiểu trên miệng cối chữ V (`DFM_MIN_FLANGE_FOR_V_DIE`), và lỗ bu-lông quá sát đường chấn gây méo lỗ (`d < 2t + R_i` $\rightarrow$ `DFM_HOLE_NEAR_BEND_DEFORM`).

### 5.2. Lắp Ráp Đa Chi Tiết (`Assembly` — `libslvs` 3D Mates + Cross-Instance `TopoRef v2` + GPU Instancing)
- **Tận dụng hạ tầng sẵn có và nâng cấp chuẩn xác tại Tầng 2 (`TubeCAD.Solver` + `TubeCAD.Model` + `TubeCAD.Workspace`):**
  1. **Bộ giải Ràng buộc Lắp ráp 3D `6-DOF` (`AssemblyMateSolver` trên `libslvs`):**
     - Mã nguồn `SolveSpace` nhúng sẵn trong [libs/TubeCAD.Solver/thirdparty/solvespace/src/sketch.h](../../libs/TubeCAD.Solver/thirdparty/solvespace/src/sketch.h) đã có sẵn động cơ đại số giải hệ phương trình phi tuyến 3D bằng quaternion đơn vị `(qw, qx, qy, qz)` + dịch chuyển `(tx, ty, tz)` (`EntityBase::Type::POINT_N_ROT_TRANS`, `NORMAL_N_ROT`, `FACE_N_ROT_TRANS` trong `src/sketch.h`, `src/entity.cpp`, `src/system.cpp`), cùng bộ tính bậc tự do `DOF` và truy vết ràng buộc xung đột 2 pha `failed[]`.
     - Chỉ cần mở một cầu nối C++ mỏng ~60 dòng cạnh `lib.cpp` trong `TubeCAD.Solver` để phơi nhóm biến đổi vật rắn 7 tham số của SolveSpace cho các Mate cơ khí chuẩn: **`Coincident` (Mặt–Mặt / Điểm–Điểm)**, **`Concentric` (Đồng tâm lỗ bu-lông – ống lót)**, **`Parallel`**, **`Perpendicular`**, **`Distance`**, **`Angle`** và **`Tangent`**.
  2. **Nâng cấp `EntityReference` lên `OccurrenceTopoRef` (`TopoRef v2` xuyên chi tiết):**
     - Thay thế trường `int entityIndex` mong manh hiện tại trong [AssemblyConstraint.h](../../libs/TubeCAD.Model/include/TubeCAD/Model/Assembly/AssemblyConstraint.h#L23-L27) bằng cặp định danh bền vững **`(occurrenceId, TopoRef v2)`** (ký hiệu Handle `"Occ1:B1.F2"`, `"Occ3:T1.F1"`). Khi người dùng thay đổi bề dày tai bắt hoặc cắt lại ngàm ống trong `PartDocument` gốc, mọi ràng buộc lắp ráp tự động phân giải lại qua 3 tầng `TopoRef v2` mà không bung mối ghép!
  3. **Kiến trúc `Prototype + Transform Instancing` (`0` nhân đôi B-Rep & `1` Draw Call cho 100 bu-lông):**
     - `AssemblyWorkspace` lưu danh sách `PartPrototype` (mỗi chi tiết gốc chỉ tính B-Rep và chia lưới `BREP`/`BEDG` **đúng 1 lần**) kèm mảng `AssemblyOccurrence` (`occurrenceId`, `prototypeId`, ma trận `Eigen::Isometry3d` $4\times 4$, cờ `grounded`/`suppressed`).
     - Mở rộng tương thích tiến gói nhị phân `TCMS` với mục **`INST` (Instance Table)**: truyền `1` lưới gốc + $N$ bản ghi `64-byte` (`prototypeId` + `float32[16]` ma trận thế giới).
       - Trên **`Web Lite`**: kết xuất thẳng bằng **`THREE.InstancedMesh`** (`1` lệnh gọi WebGL2 vẽ hàng trăm bu-lông DIN/ISO, bản mã, kẹp ống ở `60 FPS`).
       - Trên **`Desktop Pro`**: dùng chung `vtkPolyData` qua ma trận `vtkActor::SetUserMatrix`.
       - Khi xuất **`STEP AP214`** (`TKXCAF`): sinh cây lắp ráp chuẩn công nghiệp (`NEXT_ASSEMBLY_USAGE_OCCURRENCE`) giữ nguyên tên chi tiết, số lượng BOM và hệ tọa độ lắp ghép.

---

## 6. Tóm Tắt Thứ Tự Triển Khai & Điểm Chốt Duyệt

| Chặng | Phạm vi Cốt lõi | Ảnh hưởng tới `Desktop Pro` | Tiêu chí Hoàn thành (Exit Gate) |
|---|---|---|---|
| **`Web-P0`** *(COMPLETED & HARDENED 2026-12-01)* | Cô lập Win32/Thread/Network ở Layer 1–2 + `TCMS v1` (`WebSceneTessellator`) + `StlStreamIngestor` (`16 MiB` chunk, `0` realloc) + `tubecad_worker --mode=web-ws` | `0` regression (**`89/89` PASS** = `85/85` test cũ + `4/4` test `Web-P0`, `673` file C++ `0` vi phạm Guardrails) | **ĐÃ ĐẠT 100%** — Xem bằng chứng trong [SPEC_WEB_P0.md](./SPEC_WEB_P0.md) |
| **`Web-P1`** *(COMPLETED & VERIFIED 2026-12-01)* | Dựng `out/wasm-sdk/` (`emsdk 3.1.56` + `OCCT 7.9.0` 27 toolkits `0` `No_Exception` + `Qt 6.8.3 Core` static Wasm `-O3 -flto -fwasm-exceptions -msimd128` + `SlvsLinearArena`) -> `tubecad_kernel.wasm.br` (**`5.769 MiB`**) + chia 8 phân đoạn `TubeNotchRadialMath` (`tubeVolRelErr = 3.903e-9`) | `0` regression (**`89/89` CTest Release PASS**, `676` file C++ `0` vi phạm Guardrails, `MainWindow.cpp = 380`) | **ĐÃ ĐẠT 100%** (`W1-T1..W1-T6` đối xứng `Node.js <-> x64` `100%` PASS, `PG1_aligned.stl` `772 MiB <= 1.20 GiB`, `stateHash` khớp `100%`) — Xem [SPEC_WEB_P1.md](./SPEC_WEB_P1.md) |
| **`Web-P2`** *(COMPLETED & VERIFIED 2026-12-02)* | Ứng dụng `apps/web-lite/` (`Vite + TS + Three.js` 5-Zone UI, `42` file `.ts <= 445` dòng, `< 1 ms` B-Rep Face/Edge pick với `indirect: true` `MeshBVH`, Sketch `60 FPS` `sys.dragged` + `CenterRect/Trim/InlineDim`, `17` Solid features + Draggable `FloatingCommandCard` + `PickSlot ×`, Tube + `2-Click Laser ID Notch`, Offline PWA `0` COOP/COEP + 2-slot OPFS/IndexedDB Ring `0` xóa file + Auto-Recovery `local-ws -> wasm-worker` & `> 256 MiB` Worker Recycle) | `0` regression (**`90/90` CTest Release PASS**, `678` file C++ `0` vi phạm Guardrails, `32` ratchets bất biến) | **ĐÃ ĐẠT 100%** (`W2-T0..W2-T7` PASS: `18/18` Vitest, `6/6` Playwright E2E trên `Chrome 158` + D3D11 iGPU, gzip JS+CSS+SW `201.29 kB <= 380 KB`, `.tcproj v3` `stateHash` khớp `100%` x64) — Xem [SPEC_WEB_P2.md](./SPEC_WEB_P2.md) |
| **`Web-P3`** *(COMPLETED & VERIFIED 2026-12-02)* | C++ Layer-2 AI Sensor & Ghost Cleanup Micro-Bridge (`W3-0`: thuần RAM `orthoPngBase64` + `hlrSvgContent` + `visualSensorsOnlyOnPha1Pass` + `activeUserSelection` + `clearStagedGhost`) + trình biên dịch `TubeScript` TypeScript (`0` `eval`, `0` npm deps, đối xứng `40/40 Track B2`) + `ByokKeyVault` (`Session-Only` / `WebCrypto PBKDF2+AES-GCM` / `Non-Extractable IDB`) + `6` BYOK adapters (`Mock`/`Gemini`/`OpenAI`/`Anthropic`/`OpenRouter`/`Ollama`) + vòng lặp tự sửa 2 pha `<= 3` lượt + UI 5 vùng `Ctrl+K` / `L0..L3` (`64` file `.ts <= 444` dòng) | `0` regression (**`91/91` CTest Release PASS**, `678` file C++ `0` vi phạm Guardrails, `32` ratchets bất biến, `MainWindow.cpp = 380`) | **ĐÃ ĐẠT 100%** (`W3-T0..W3-T6` PASS: `tubecad_kernel.wasm.br = 5.798 MiB`, `W1-T1..W1-T6` PASS, `33/33` Vitest, `11/11` Playwright E2E trên `Chrome 158 D3D11` gồm `L1/L2 Assist` + `Device-Bound IDB` + `Esc` 5 tầng + `!isSecureContext` + `Photo Booth`/`Dark Sky`, `0` máy chủ trung gian, gzip JS+CSS+SW `242.40 KB <= 380 KB`) — Xem [SPEC_WEB_P3.md](./SPEC_WEB_P3.md) |
| **`Web-P4`** *(APPROVED & COMPLETED — SIGNED-OFF 2026-12-08, `DEC-SC-050..055`)* | Cầu nối mỏng Layer 2 (`W4-S0`: `cad.sheet_fold_sim`, `sheet.convert_solid`, `sheet.unfold_step` RAM, `cad.surface_get_cage`, `surface.subd_cage_edit` — `libs/TubeCAD.Workspace/` ONLY) + Ribbon 7 Tab & Interactive Sheet Metal UI (`W4-S1`: 17+ thẻ, Bend Table inline + 4-Rule DFM Drawer, Fold Sim `0–100%`, 5-Layer DXF) + Surface WebGL2 Viewport (`W4-S2`: `SubDCageOverlay`, 3D `SubDTriadGizmo`, GLSL `Zebra`/`Draft`/`Heatmap` 5-stop LUT, `SurfaceInspectionStrip`, `BottomOverlayCoordinator`) + Surface Wave 1–2 Interactive Cards (`W4-S3`: 28 ops / 9 RPCs, LOD `L0..L2`, Power Shell 5.0, 3D Curve -> Sweep, STEP Q3, `[S]` Search) + Live AI Co-Pilot SM/SF UX & BYOK 4-Provider Probe (`W4-S4`: `CopilotSelfMeasurePanel` 6 nút đo sống, 4 quick chips offline WASM, `🔌 Test Connection` `0` secret leak) + Cold Visual Audit 12 PNGs Dual-Theme `1366/1024` & `0 px²` Overlap incl. `adaptive-mini-bar` & all transient popovers (`W4-S5`) | `0` regression (**FULL Release CTest `165/165` PASS** `1,671.44 s`, `1,159` file C++ `0` vi phạm Guardrails, `32` ratchets bất biến, `0` đụng 7 file khóa/trần, `FeatureRegistry == 17`, `availableFusionIconNames == 19`) | **ĐÃ ĐẠT 100% (4/4 SIGN-OFF GATES)** (`tubecad_kernel.wasm.br = 6,883,063 B <= 6,904,889 B` `SHA-256` sync `76FF1989...`, `typecheck`/`build` EXIT `0`, `141` `.ts` / `100%` `.ts` Web-P4 `<= 450 L`, `0` npm mới, active gzip **`329.47 KiB <= 380 KiB`**, **FULL Vitest `20/20` (`79 passed | 1 opt-in skipped`)**, **FULL Playwright WebGL2 `25/25` (`21/21` specs, `9.7 m`, `0` console/page errors)** gồm `w2_t5` PWA/OPFS + `w2_t6` `0` idle/`|Δgeo| <= 2` + `w4_t1..t5b`, `12/12` PNG tươi soi thực `overlapAreaPx2 === 0`) — Xem [SPEC_WEB_P4.md](./SPEC_WEB_P4.md) |
