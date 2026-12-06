# Đặc Tả Kỹ Thuật Đóng Băng: Chặng `Web-P1` (`out/wasm-sdk/` & Hạt Nhân `tubecad_kernel.wasm`)

- **Mã đặc tả:** `SPEC-WEB-P1-v1.0`
- **Ngày lập:** `2026-12-01`
- **Trạng thái:** **`IMPLEMENTED, HARDENED & VERIFIED (2026-12-02) — ĐÃ HOÀN TẤT W1-1..W1-4 (tubecad_kernel.wasm.br = 5.767 MiB / 6,047,240 B) & VƯỢT 100% NGHIỆM THU W1-T1..W1-T7 + BROWSER WORKER ESM & IDBFS (89/89 CTest Release PASS, 676 C++ files 0 Guardrail Violations)`**
- **Tài liệu cha:** [MASTER_ROADMAP_WEB_LITE.md](./MASTER_ROADMAP_WEB_LITE.md)
- **Tiền đề đã hoàn tất & nghiệm thu:** [SPEC_WEB_P0.md](./SPEC_WEB_P0.md) (`89/89` bài `CTest` Release PASS trên `out/vscode-build`, `673` file C++ first-party đạt `0` vi phạm Guardrails)
- **Ràng buộc kiến trúc & an toàn bắt buộc ([tubecad-architecture-guard](../../.agents/skills/tubecad-architecture-guard/SKILL.md) & `brand-global.md`):**
  - Mọi file `.h` / `.hpp` tạo mới hoặc sửa đổi (ngoài ratchet): **`<= 220` dòng**.
  - Mọi file `.cpp` tạo mới hoặc sửa đổi (ngoài ratchet): **`<= 550` dòng**.
  - **Tuyệt đối `0%` `VTK`, `0%` `QtGui`, `0%` `QtWidgets`** trong `libs/TubeCAD.*` (Layer 1–2) và `src/wasm/`.
  - **Tuyệt đối không chạm vào `out/mini-cad-sdk/20261108_p1_01/`, `out/vscode-build/` và [guardrails_baseline.json](../../.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json)** (`32` ratchets bất biến, `MainWindow.cpp = 380` dòng).
  - **Quy tắc cấm tự động xóa file (`brand-global.md`):** Không một script build hay bước thực thi nào trong `Web-P1` được tự ý xóa file hoặc xóa đệ quy thư mục (kể cả thư mục build tạm `out/wasm-sdk/b/*`). Nếu muốn dọn thư mục build tạm sau khi nghiệm thu, bắt buộc trình bày rõ đường dẫn đích + dung lượng + câu lệnh cụ thể và **chờ người dùng phê duyệt tường minh trước khi xóa**.

---

## 1. Kiểm Tra Tiền Điều Kiện Thực Tế, Ngân Sách Đĩa/RAM & Cô Lập (`Preflight & Isolation`)

### 1.1. Kết Quả Khảo Sát Thực Nghiệm Môi Trường Máy Chủ Hiện Tại (`2026-12-01`)

Toàn bộ định mức tài nguyên và cấu hình song song của `SPEC_WEB_P1.md` được chốt dựa trên số liệu đo đạc trực tiếp (chế độ `READ-ONLY`) trên máy trạm hiện tại:

| Hạng mục đo thực tế | Giá trị ghi nhận trực tiếp | Hệ quả kỹ thuật bắt buộc trong thiết kế `Web-P1` |
|---|---|---|
| **Ổ đĩa `C:` (`NTFS`)** | Tổng `118.63 GB` · Đã dùng `81.68 GB` · **Trống `36.95 GB`** (`37,837 MB`) | Cấm clone toàn bộ lịch sử Git hoặc super-repo `qt5` (~4 GB). Bắt buộc dùng `git clone --depth 1 --single-branch` cho riêng `qtbase` (`v6.8.3`) và `OCCT` (`V7_9_0`), giữ tổng đỉnh đĩa `out/wasm-sdk/` **`<= 7.20 GB`** (còn trống `> 29.7 GB`). |
| **Bộ nhớ vật lý (`RAM`)** | Tổng khả kiến **`7.89 GB`** · **Trống `4.30 GB`** lúc nghỉ | Máy có `8 GB` RAM vật lý: nếu chạy mặc định `ninja` với `-flto` trên các tệp lớn của OCCT (`StepData`, `RWStep*`, `BOPAlgo`), đa tiến trình liên kết sẽ gây tràn RAM/nghẽn swap. Bắt buộc khóa **`CMAKE_BUILD_PARALLEL_LEVEL=3` (`ninja -j3`)** và hồ liên kết đơn luồng **`CMAKE_JOB_POOLS="link=1"`** (đỉnh RAM biên dịch `<= 2.1 GB`). |
| **Vi xử lý (`CPU`)** | `Intel(R) Core(TM) i5-6300U @ 2.40GHz` (`2` nhân thực / `4` luồng logic) | Cấu hình `ninja -j3` tận dụng tối ưu 2 nhân thực + SMT mà không khóa cứng giao diện máy trạm. |
| **Hiện trạng `out/`** | Tổng `3,761.91 MB`: `mini-cad-sdk` (`2,321.28 MB`), `vscode-build` (`518.06 MB`), `mini-cad-g0-00` (`731.22 MB`), `web-p0-slvs-arena-check` (`99.55 MB`), `mini-cad-p2` (`90.73 MB`), `mini-cad-g0-01` (`1.07 MB`). Chưa có `out/wasm-sdk/`. | `out/wasm-sdk/` được quy hoạch tách rời tuyệt đối; `out/mini-cad-sdk/` chỉ được đọc (`READ-ONLY`) để gọi công cụ host `qt/bin/*.exe` và sao chép một lần cây header thuần `eigen/ -> out/wasm-sdk/install/eigen3/`. |
| **Công cụ Host sẵn có** | `Git 2.56.1` (`C:\Program Files\Git\cmd\git.exe`), `CMake 3.31.6` native x64 (`C:\Program Files\CMake\bin\cmake.exe`), `Ninja 1.12.1` sẵn trong VS 2022 BuildTools (`...\CMake\Ninja\ninja.exe`). `node` chưa có trên `PATH`. | Sẵn sàng tái sử dụng `CMake 3.31.6` và sao chép/kiểm băm `Ninja 1.12.1` nội bộ; cài portable `emsdk 3.1.56` + `Node.js v22 LTS` gọn trong `out/wasm-sdk/toolchain/`. |
| **Phát hiện cạm bẫy `python.exe`** | `C:\Users\PC\AppData\Local\Microsoft\WindowsApps\python.exe` đang nằm trên `PATH` mặc định nhưng là **stub rỗng của Microsoft Store** (`"Python was not found..."`). | Nếu không chặn stub này, `emcc.bat` hoặc kịch bản cấu hình của `qtbase` có thể gọi nhầm `WindowsApps\python.exe` và gãy ngay lập tức. Script môi trường `Enter-WasmEnv.ps1` **bắt buộc lọc bỏ thư mục `WindowsApps` khỏi `$env:PATH` phiên làm việc** và gán cứng `$env:EMSDK_PYTHON` trỏ thẳng tới bản Python 64-bit portable đi kèm `emsdk`. |
| **Giới hạn `MAX_PATH` Windows** | Đường dẫn gốc repo dài `31` ký tự (`C:\Users\PC\Documents\stl_CAD`). | Đặt thư mục build tạm cực ngắn `out/wasm-sdk/b/{qt,occt,kernel}` (`<= 52` ký tự) kết hợp `-DCMAKE_OBJECT_PATH_MAX=250` để không một tệp `.cpp.o` nào chạm ngưỡng `260` ký tự của Win32. |
| **Fixture kiểm thử lớn** | [PG1_aligned.stl](../../PG1_aligned.stl) có sẵn tại gốc repo (`366,432,134` bytes, `7,328,641` tam giác, digest `0xc9a5efa46480b016`). | Dùng trực tiếp làm bài kiểm thử áp lực bộ nhớ `wasm32` trong Mục 3 mà không cần tạo hay tải thêm dữ liệu ngoài. |

---

### 1.2. Quy Hoạch Cây Thư Mục Cô Lập `out/wasm-sdk/` & Ngân Sách Dung Lượng Đĩa

```text
out/wasm-sdk/                                  # Rễ cô lập 100% của Web-P1 (KHÔNG đụng mini-cad-sdk / vscode-build)
├── sdk-wasm-manifest.json                     # Manifest đóng băng toàn cục + SHA-256 khi hoàn tất W1-4
├── state/                                     # Hồ sơ Checkpoint Idempotent (cho phép Resume tức thì)
│   ├── W1-1-toolchain.ready.json
│   ├── W1-2-qtcore-wasm.ready.json
│   ├── W1-3-occt-wasm.ready.json
│   └── W1-4-kernel-wasm.ready.json
├── logs/                                      # Nhật ký configure / build / verify tách riêng từng bước
├── toolchain/                                 # [W1-1] Chuỗi công cụ biên dịch chéo & runtime kiểm thử
│   ├── emsdk/                                 # Portable emsdk khóa cứng 3.1.56 (gồm clang/wasm-ld/wasm-opt/python)
│   ├── emcache/                               # EM_CACHE cô lập chứa sysroot bitcode LTO + Wasm Native EH
│   ├── node/                                  # Portable Node.js v22.14.0 LTS win-x64 (V8 12.4 + node:zlib Brotli)
│   └── ninja/                                 # ninja.exe 1.12.1 nội bộ
├── src/                                       # Cây mã nguồn tải nông (--depth 1 --single-branch)
│   ├── qtbase-6.8.3/                          # CHỈ riêng module qtbase tag v6.8.3 (KHÔNG tải qt5 super-repo)
│   └── occt-7.9.0/                            # OCCT chính thức tag V7_9_0
├── b/                                         # Thư mục build tạm đường dẫn ngắn (giữ .ninja_log để resume)
│   ├── probe/                                 # Build thử nghiệm cổng ABI/EH/SIMD ở cuối W1-1
│   ├── qt/                                    # Build tạm qtbase Core static Wasm
│   ├── occt/                                  # Build tạm OCCT 7.9.0 static Wasm
│   └── kernel/                                # Build CMake của tubecad_kernel_wasm (Layer 1–2 + src/wasm)
├── install/                                   # SDK tĩnh Wasm đã cài đặt sạch (chỉ chứa .a, headers, cmake)
│   ├── eigen3/                                # Bản sao sạch header-only Eigen 3.4.0 (tách hẳn khỏi SDK x64)
│   ├── qt-wasm/                               # Qt 6.8.3 Core static headless Wasm
│   └── occt-wasm/                             # OCCT 7.9.0 static headless Wasm (lib/libTK*.a + lib/cmake/opencascade)
└── dist/                                      # [W1-4] Sản phẩm bàn giao cho Web Worker (Web-P2) & TDD Node.js
    ├── tubecad_kernel.mjs                     # ES6 Module loader (createTubeCadKernel)
    ├── tubecad_kernel.wasm                    # Hạt nhân nhị phân đã tối ưu wasm-opt -O3
    ├── tubecad_kernel.wasm.br                 # Gói nén tĩnh Brotli mức cực đại (quality = 11)
    └── tubecad_kernel.d.ts                    # Định nghĩa kiểu TypeScript cho cổng C ABI
```

#### Bảng dự toán dung lượng ổ đĩa chi tiết trên ổ `C:` (`36.95 GB` trống):

| Phân vùng con trong `out/wasm-sdk/` | Bước sinh ra | Dung lượng dự kiến | Ghi chú quản lý vòng đời |
|---|---|---:|---|
| `toolchain/emsdk/` + `toolchain/emcache/` | `W1-1` | `~1.55 GB` | Tải 1 lần, lưu bitcode `libc++`/`libunwind`/`zlib` với `-flto -fwasm-exceptions` |
| `toolchain/node/` + `toolchain/ninja/` | `W1-1` | `~0.19 GB` | Portable zip giải nén tại chỗ, không ghi Registry |
| `src/qtbase-6.8.3/` + `src/occt-7.9.0/` | `W1-2`, `W1-3` | `~0.36 GB` | Shallow clone `--depth 1` đúng 1 commit tại tag khóa |
| `b/qt/` (object bitcode tạm của `qtbase`) | `W1-2` | `~0.95 GB` | Giữ nguyên mặc định để hỗ trợ incremental rebuild |
| `b/occt/` (object bitcode tạm của `OCCT`) | `W1-3` | `~2.65 GB` | Giữ nguyên mặc định để hỗ trợ incremental rebuild |
| `b/kernel/` (object bitcode Layer 1–2) | `W1-4` | `~0.32 GB` | Build nhanh (~45–90 giây khi đổi code C++ nội bộ) |
| `install/{eigen3,qt-wasm,occt-wasm}/` | `W1-2`, `W1-3` | `~0.70 GB` | Kho thư viện tĩnh `.a` chuẩn dùng lâu dài cho `Web-P1..P3` |
| `dist/` + `logs/` + `state/` | `W1-1..W1-4` | `~0.08 GB` | Gói `.wasm` (`~16–24 MB`) + `.wasm.br` (`~5.5–8.5 MB`) + logs |
| **TỔNG ĐỈNH ĐĨA (`Peak Footprint`)** | **Toàn chặng** | **`~6.80 GB` (`<= 7.20 GB`)** | **Ổ `C:` vẫn còn trống `~30.15 GB` (`> 81%` quỹ trống hiện tại)** |

---

### 1.3. Cơ Chế Checkpoint Idempotent Hai Tầng (`W1-1` $\rightarrow$ `W1-4`) & Quy Tắc Dọn Thư Mục Tạm Có Phê Duyệt

Để đảm bảo nếu quá trình tải hoặc biên dịch dài (đặc biệt ở `W1-2` và `W1-3`) bị ngắt kết nối mạng, hết thời gian chờ phiên lệnh, hay tắt máy đột xuất đều có thể chạy tiếp ngay lập tức mà không làm lại từ đầu, kịch bản điều phối `tools/wasm-build/Build-WasmSdk.ps1` áp dụng **2 tầng Checkpoint bất biến**:

1. **Tầng 1 — Checkpoint Mức Bước Qua Manifest SHA-256 (`state/W1-<k>-*.ready.json`):**
   - Mỗi bước chỉ ghi tệp `W1-<k>-*.ready.json` (theo kiểu ghi nguyên tử ra `.tmp` rồi `Move-Item -Force`) **sau khi** cổng kiểm định của bước đó đạt `Exit 0`.
   - Cấu trúc chuẩn của mỗi tệp checkpoint:
     ```json
     {
       "schemaVersion": 1,
       "stepId": "W1-3",
       "state": "READY",
       "completedUtc": "2026-12-01T16:30:00Z",
       "emsdkVersion": "3.1.56",
       "abiContractString": "wasm32|emscripten-3.1.56|-O3 -flto -fwasm-exceptions -msimd128|NO_DISABLE_EXCEPTIONS",
       "abiContractSha256": "<64-hex-sha256>",
       "sourceCommit": "<git-rev-parse-HEAD-of-V7_9_0>",
       "artifacts": [
         { "relPath": "install/occt-wasm/lib/libTKernel.a", "byteLength": 4128904, "sha256": "<64-hex>" },
         { "relPath": "install/occt-wasm/lib/libTKDESTEP.a", "byteLength": 28910412, "sha256": "<64-hex>" }
       ]
     }
     ```
   - Khi gọi lại `Build-WasmSdk.ps1`: nếu `W1-<k>-*.ready.json` tồn tại, có `abiContractSha256` khớp tuyệt đối với cấu hình hiện hành, **và** toàn bộ tệp trong `artifacts[]` tồn tại trên đĩa với mã băm `SHA-256` khớp 100%, bước `W1-<k>` được bỏ qua an toàn trong `< 0.5s` (`[SKIP W1-k: VERIFIED READY]`).
2. **Tầng 2 — Khôi Phục Từng File `.o` Giữa Chừng Nhờ Bảo Toàn `build.ninja` (`Intra-Step Ninja Resume`):**
   - Nếu `W1-3` (`OCCT`) dừng ở file `[1920/3400]`, tệp `W1-3-occt-wasm.ready.json` chưa được tạo nhưng `out/wasm-sdk/b/occt/build.ninja` và `.ninja_log` vẫn còn nguyên vẹn.
   - Lần chạy tiếp theo kiểm tra dấu vân tay cờ biên dịch trong `b/occt/CMakeCache.txt`; nếu khớp, script **bỏ qua bước `emcmake cmake`** (không chạm mốc thời gian header cấu hình) và gọi thẳng `ninja -j3` để biên dịch tiếp đúng từ file `[1921/3400]`, rồi chạy `cmake --install` và đóng dấu `W1-3-occt-wasm.ready.json`.
3. **Quy Tắc Quản Lý & Dọn Thư Mục Build Tạm Tuân Thủ Tuyệt Đối `brand-global.md`:**
   - Với `~30.15 GB` dung lượng trống còn lại trên ổ `C:`, **chế độ mặc định của `Web-P1` là GIỮ NGUYÊN `out/wasm-sdk/b/{qt,occt,kernel}`** kèm `sdk-wasm-manifest.json` chứa đủ SHA-256 của toàn bộ thư viện trong `install/` và `dist/`.
   - **CẤM TUYỆT ĐỐI** nhúng lệnh `Remove-Item`, `rm -rf`, `cmake --build --target clean` hay xóa file tạm tự động vào bất kỳ script nào của `Web-P1`.
   - Nếu sau khi nghiệm thu xong người dùng muốn thu hồi `~3.60 GB` của `out/wasm-sdk/b/qt` và `out/wasm-sdk/b/occt` (trong khi `install/` vẫn giữ đủ SHA-256 trong `W1-2`/`W1-3` checkpoints để không phải build lại), tác nhân **bắt buộc** chạy báo cáo khô chỉ-đọc (`-ReportReclaimableSpaceOnly`), nêu rõ từng đường dẫn thư mục đích, số lượng file, dung lượng tính bằng MB và câu lệnh xóa chính xác để **xin phép và nhận phê duyệt tường minh từ người dùng trước khi xóa dù chỉ 1 file**.

---

## 2. Thiết Kế Kỹ Thuật Chi Tiết 4 Phần (`W1-1` $\rightarrow$ `W1-4`)

### 2.1. Phần `W1-1`: Toolchain Cô Lập (`out/wasm-sdk/toolchain/`) & Khóa Cứng Hợp Đồng ABI

#### 1. Thành phần cài đặt cô lập trong `out/wasm-sdk/toolchain/`
1. **`emsdk` phiên bản khóa cứng `3.1.56` (`out/wasm-sdk/toolchain/emsdk/`):**
   - Lý do khóa đúng `3.1.56`: Kiểm tra trực tiếp [QtPublicWasmToolchainHelpers.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6/QtPublicWasmToolchainHelpers.cmake#L54-L58) trong SDK nội bộ xác nhận hằng số chính thức của `Qt 6.8.3` là:
     ```cmake
     set(QT_EMCC_RECOMMENDED_VERSION "3.1.56")
     ```
   - Lệnh cài đặt cô lập (tuyệt đối **không** truyền `--global`, không sửa biến môi trường hệ thống của Windows, và **bắt buộc lọc bỏ `\Microsoft\WindowsApps` khỏi `$env:PATH` TRƯỚC khi gọi `emsdk.ps1`** để `emsdk.ps1` không gọi nhầm stub `0`-byte `WindowsApps\python.exe` dẫn tới lỗi thoát `9009`, mà tự động tải bản Python 64-bit portable nội bộ vào `emsdk/python/`):
     ```powershell
     $env:PATH = ($env:PATH -split ';' | Where-Object { $_ -and ($_ -notmatch '\\Microsoft\\WindowsApps') }) -join ';'
     $env:EM_CONFIG = "C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/toolchain/emsdk/.emscripten"
     $env:EM_CACHE  = "C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/toolchain/emcache"

     git clone --depth 1 --branch 3.1.56 https://github.com/emscripten-core/emsdk.git out/wasm-sdk/toolchain/emsdk
     & "out/wasm-sdk/toolchain/emsdk/emsdk.ps1" install 3.1.56
     & "out/wasm-sdk/toolchain/emsdk/emsdk.ps1" activate --embedded 3.1.56
     ```
   - Cô lập vùng đệm thư viện hệ thống: cờ `--embedded` cùng `$env:EM_CONFIG` và `$env:EM_CACHE` khóa cứng cấu hình bên trong `out/wasm-sdk/toolchain/` (tuyệt đối không ghi ra `$HOME/.emscripten`), đồng thời biên dịch làm nóng trước (`pre-warm`) các thư viện hệ thống C++/zlib ở chế độ LTO + Wasm Exceptions ngay cuối `W1-1` để tránh tranh chấp khóa cache ở `W1-2..W1-4`.
2. **`Node.js LTS` portable (`v22.14.0` `win-x64.zip` -> `out/wasm-sdk/toolchain/node/`):**
   - Tải gói nén portable chính thức `node-v22.14.0-win-x64.zip`, đối chiếu mã băm `SHA-256` với `SHASUMS256.txt` chính thức của `nodejs.org`, giải nén vào `out/wasm-sdk/toolchain/node/` (`node.exe`).
   - Vai trò kép: (a) chạy trực tiếp động cơ V8 `12.4` hỗ trợ phần cứng chuẩn **WebAssembly Native Exceptions (`-fwasm-exceptions`)**, **Wasm SIMD128 (`-msimd128`)**, **bộ nhớ tuyến tính tới `4 GiB` (`65,536` trang)** và `node:test` cho bộ TDD đối xứng ở Mục 3; (b) cung cấp hàm nén gốc `node:zlib.brotliCompressSync` (mức 11) cho bước đóng gói `.wasm.br` ở `W1-4` mà không cần tải thêm công cụ `brotli.exe` rời.
3. **`Ninja` nội bộ (`1.12.1` -> `out/wasm-sdk/toolchain/ninja/ninja.exe`):**
   - Đường ưu tiên nội bộ (`0` tải mạng): Sao chép bản `ninja.exe` `1.12.1` đã xác minh sẵn có tại `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe` vào `out/wasm-sdk/toolchain/ninja/ninja.exe` và ghi nhận SHA-256; nếu chạy trên máy khác chưa có sẵn, dự phòng tải `ninja-win.zip` `v1.12.1` kiểm SHA-256.
4. **Kịch bản nạp môi trường sạch `tools/wasm-build/Enter-WasmEnv.ps1`:**
   - Lọc bỏ mọi mục chứa `\Microsoft\WindowsApps` khỏi `$env:PATH` của phiên PowerShell hiện tại ngay từ dòng đầu tiên (dùng chung cho cả bước bootstrap `W1-1` lẫn `W1-2..W1-4`).
   - Đặt `$env:EMSDK`, `$env:EM_CONFIG`, `$env:EM_CACHE`, `$env:EMSDK_PYTHON` (trỏ thẳng tới `emsdk/python/*_64bit/python.exe` sau khi `emsdk install` hoàn tất), `$env:CMAKE_BUILD_PARALLEL_LEVEL = "3"`, và đưa `toolchain/ninja`, `toolchain/node`, `toolchain/emsdk/upstream/emscripten` lên đầu `$env:PATH`.

#### 2. Bảng Khóa Cứng Cờ ABI Thống Nhất Tuyệt Đối (`Unified Wasm ABI Contract`)

Trên `wasm-ld` khi bật tối ưu hóa liên kết toàn cục (`-flto`), mọi tệp `.o` nằm trong mọi thư viện tĩnh (`libQt6Core.a`, `libTK*.a`, `libslvs.a`, `libTubeCAD.*.a`) đều là mã bitcode LLVM mang danh sách `target-features`. Bất kỳ sự lệch pha nào về mô hình ngoại lệ hoặc SIMD giữa các thư viện tĩnh đều dẫn tới lỗi liên kết hoặc lỗi đọc bộ nhớ lúc chạy. Do đó, **mọi mục tiêu C/C++ trong `W1-2`, `W1-3`, `W1-4` bắt buộc khóa chung một hợp đồng cờ duy nhất**:

| Nhóm cờ | Chuỗi cờ bắt buộc chính xác | Lý do kỹ thuật & Bằng chứng đối chiếu mã nguồn |
|---|---|---|
| **C / C++ Compile Flags** | `-O3 -flto -fwasm-exceptions -msimd128 -DNDEBUG` | Đồng nhất bitcode LLVM `+exception-handling,+simd128` tối ưu mức `-O3` xuyên suốt `Qt6Core`, `OCCT 7.9.0`, `slvs` và 7 thư viện `TubeCAD.*`. |
| **Executable Link Flags (`W1-4`)** | `-O3 -flto -Wl,--lto-O3 -fwasm-exceptions -msimd128 -Wl,--gc-sections --no-entry` | Cho phép `wasm-ld` nội tuyến xuyên thư viện ở chế độ thư viện không hàm `main()` (`--no-entry`) và quét sạch ~80% hàm OCCT/Qt6Core không được tham chiếu từ 15 điểm vào C ABI. |
| **Cờ BỊ CẤM #1** | **`-DNo_Exception`** *(CẤM TUYỆT ĐỐI)* | Đối chiếu [OpenCASCADECompileDefinitionsAndFlags-release.cmake](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/cmake/OpenCASCADECompileDefinitionsAndFlags-release.cmake#L10-L11) và [gp_VectorWithNullMagnitude.hxx](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/inc/gp_VectorWithNullMagnitude.hxx#L28-L34): mặc định Release của OCCT cài `-DNo_Exception`, xóa trắng toàn bộ chốt `*_Raise_if(...)`. Khi đó, dữ liệu hình học suy biến sẽ đâm thẳng vào chia `0` / con trỏ `nullptr` gây sập cứng `RuntimeError: unreachable` không thể bắt bằng `try/catch`! |
| **Cờ BỊ CẤM #2** | **`-fexceptions`** *(không có chữ `wasm`, CẤM TUYỆT ĐỐI)* | Trên `em++ 3.1.56`, `-fexceptions` kích hoạt ngoại lệ giả lập qua JS (`DISABLE_EXCEPTION_CATCHING=0`) xung đột trực tiếp với `-fwasm-exceptions` (`emcc: error: DISABLE_EXCEPTION_CATCHING is not compatible with -fwasm-exceptions`). Chỉ dùng duy nhất `-fwasm-exceptions`! |
| **Cờ BỊ CẤM #3** | **`-pthread` / `-sUSE_PTHREADS=1`** *(CẤM ở bản Zero-Server)* | Giữ nguyên cam kết **Zero-COOP/COEP** (không đòi hỏi `SharedArrayBuffer`), chạy trên mọi CDN tĩnh và iframe; `ScanBvh`, `SlvsLinearArena`, `FlightRecorder` đã có nhánh đơn luồng kiểm định ở `Web-P0`. |

#### 3. Cổng kiểm định hoàn tất `W1-1` (`3-Second ABI + EH + SIMD + Probed 4GB/2GB Ceiling`)
- Trước khi tốn thời gian biên dịch `Qt` và `OCCT`, `W1-1` biên dịch 2 tệp thử nghiệm `b/probe/{lib_throw.cpp, main_catch.cpp}` với đúng bộ cờ `-O3 -flto -fwasm-exceptions -msimd128 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=67108864 -sMAXIMUM_MEMORY=4294967296 -sENVIRONMENT=worker,node` và chạy bằng `toolchain/node/node.exe`:
  1. Thực thi phép cộng vector phần cứng `wasm_f32x4_add` (`<wasm_simd128.h>`).
  2. Ném và bắt ngoại lệ C++ có RTTI xuyên qua ranh giới 2 đơn vị dịch LTO.
  3. Kiểm chứng khởi tạo `WebAssembly.Memory` trần ưu tiên `4 GiB` (`4294967296` bytes = `65,536` trang) trên `node.exe` của máy `7.89 GB` RAM; nếu V8 trên Windows từ chối giữ chỗ ảo `65,536` trang khi commit charge hệ thống thấp, script tự động thử lại và khóa trần dự phòng xác định `2 GiB` (`2147483648` bytes = `32,768` trang — vẫn dư gấp `> 1.65x` so với đỉnh `<= 1.20 GiB` của `PG1_aligned.stl` và nằm gọn trong miền chỉ số dương `qsizetype` 32-bit) vào trường `wasmMaxMemoryBytes` trong `W1-1-toolchain.ready.json` để `W1-4` đọc lại đồng nhất.

---

### 2.2. Phần `W1-2`: `Qt 6.8.3 Core` Headless Static Wasm (`out/wasm-sdk/install/qt-wasm/`)

#### 1. Đối chiếu thực tế `QT_HOST_PATH` trong `out/mini-cad-sdk/20261108_p1_01/qt`
Kết quả kiểm tra trực tiếp cấu trúc tệp và chạy thử (`dry-run`) các tệp thực thi trong [out/mini-cad-sdk/20261108_p1_01/qt](../../out/mini-cad-sdk/20261108_p1_01/sdk-manifest.json) xác nhận **SDK nội bộ hiện tại ĐÃ CÓ ĐỦ 100% công cụ host và gói CMake mà `qtbase` `v6.8.3` yêu cầu**:

| Công cụ / Gói CMake Host | Đường dẫn thực tế đã xác minh trên đĩa | Kích thước / Trạng thái chạy thử | Vai trò trong `W1-2` (`qtbase`) & `W1-4` (`AUTOMOC`) |
|---|---|---|---|
| `Qt6::moc` | `qt/bin/moc.exe` | `1,070,728 B` · `moc 6.8.3` (`Exit 0`) | Sinh mã meta-object cho `Qt6::Core` và 5 lớp `Q_OBJECT` ở Layer 2 (`DependencyGraph`, `IDocument`, `PartDocument`, `AssemblyDocument`, `DrawingDocument`) |
| `Qt6::cmake_automoc_parser` | `qt/bin/cmake_automoc_parser.exe` | `665,736 B` · Chạy sạch (`Exit 0`) | Tăng tốc phân tích phụ thuộc `CMAKE_AUTOMOC` trong Ninja |
| `Qt6::syncqt` | `qt/bin/syncqt.exe` | `318,088 B` · Có mặt & thực thi sạch | Bắt buộc tại [QtSyncQtHelpers.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6/QtSyncQtHelpers.cmake#L10-L12) để tạo cây header `include/QtCore/*` khi build `qtbase` |
| `Qt6::qtpaths` | `qt/bin/qtpaths.exe` & `qtpaths6.exe` | `92,296 B` · `qtpaths6 2.0` (`Exit 0`) | Truy vấn cấu hình đường dẫn host của Qt6 |
| `Qt6::rcc` / `qlalr` / `tracegen` / `tracepointgen` | `qt/bin/{rcc,qlalr,tracegen,tracepointgen}.exe` | Đủ cả 4 file `.exe` (`138 KB – 928 KB`) | Đáp ứng trọn bộ 12 mục tiêu kiểm tra sự tồn tại file trong [Qt6CoreToolsTargets-relwithdebinfo.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6CoreTools/Qt6CoreToolsTargets-relwithdebinfo.cmake) |
| `Qt6HostInfo` & `Qt6CoreTools` | `qt/lib/cmake/{Qt6HostInfo,Qt6CoreTools}/` | Dùng `${_IMPORT_PREFIX}` tương đối (`0` path máy cũ) | Cho phép truyền thẳng `-DQT_HOST_PATH` và `-DQT_HOST_PATH_CMAKE_DIR` (tránh lỗi CMake `#21937` ghi tại [QtToolHelpers.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6/QtToolHelpers.cmake#L704-L724)) |

#### 2. Kiểm toán tập con tính năng `Qt6::Core` thực dùng trên 257 file Layer 1–2 & Tương thích cờ ngoại lệ
- Quét toàn bộ 257 file nguồn của 7 thư viện Layer 1–2 xác nhận: sau khi loại `LocalIpcBridge` và `WebSocketRpcServer` dưới `if(NOT EMSCRIPTEN)`, mã nguồn chỉ dùng đúng các nhóm trong `Qt6::Core`: `QString`/`QStringList`, `QByteArray`, `QJson*` (phụ thuộc nội bộ vào `cborstreamreader`/`cborstreamwriter`), `QCryptographicHash`, `QDateTime`, `QDir`/`QFile`/`QFileInfo`/`QSaveFile`, **`QTemporaryFile`** (tại [WeldingJigStlBuilder.cpp](../../libs/TubeCAD.TubeCore/src/WeldingJigStlBuilder.cpp#L32)), `QRandomGenerator`, `QTextStream`, `QUuid`, `QObject`, và `qCompress`/`qUncompress` (`Qt6::ZlibPrivate`).
- **Lưu ý quan trọng về thứ tự cờ `-fno-exceptions` vs `-fwasm-exceptions` trong `qtbase`:**
  - Theo [QtModuleHelpers.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6/QtModuleHelpers.cmake#L657-L661) và [QtFlagHandlingHelpers.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6/QtFlagHandlingHelpers.cmake#L311-L321), các module Qt mặc định thêm `PRIVATE -fno-exceptions`.
  - Khi bật **`-DFEATURE_wasm_exceptions=ON`** và **`-DFEATURE_wasm_simd128=ON`**, [QtWasmHelpers.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6/QtWasmHelpers.cmake#L21-L32) gắn `-fwasm-exceptions` và `-msimd128` vào `INTERFACE` của mục tiêu `Qt6::Platform` (xuất hiện **sau** cờ `PRIVATE` trên dòng lệnh Ninja nên ghi đè `-fno-exceptions`), đồng thời ghi `#define QT_FEATURE_wasm_exceptions 1` vào `qconfig.h`. Truyền kèm `-DCMAKE_C_FLAGS` và `-DCMAKE_CXX_FLAGS` đảm bảo cả các thư viện C nội bộ (`BundledZLIB`, `BundledPcre2`) cũng mang đúng bitcode LTO `+exception-handling,+simd128`.
- **Tắt `QT_GENERATE_SBOM=OFF`:** Theo [QtBuildOptionsHelpers.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6/QtBuildOptionsHelpers.cmake#L316-L350), Qt 6.8.3 mặc định bật tạo SBOM lúc `cmake --install` (đòi thêm gói Python `spdx`); đặt `-DQT_GENERATE_SBOM=OFF` triệt tiêu hoàn toàn rủi ro thiếu thư viện Python phụ lúc cài đặt.

#### 3. Lệnh Configure & Build Chính Xác Cho `qtbase` `v6.8.3` (`Chỉ Build Qt6::Core Tĩnh`)

```powershell
# Nguồn: chỉ tải nông đúng nhánh/tag v6.8.3 của riêng qtbase (~180 MB)
git clone --depth 1 --branch v6.8.3 https://code.qt.io/qt/qtbase.git out/wasm-sdk/src/qtbase-6.8.3
# (Mirror dự phòng tự động nếu code.qt.io nghẽn mạng: https://github.com/qt/qtbase.git)

& "C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/toolchain/emsdk/upstream/emscripten/emcmake.bat" `
  "C:/Program Files/CMake/bin/cmake.exe" `
  -G Ninja `
  -S "C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/src/qtbase-6.8.3" `
  -B "C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/b/qt" `
  -DCMAKE_TOOLCHAIN_FILE="C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/toolchain/emsdk/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake" `
  -DCMAKE_CROSSCOMPILING_EMULATOR="C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/toolchain/node/node.exe" `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_INSTALL_PREFIX="C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/install/qt-wasm" `
  -DCMAKE_OBJECT_PATH_MAX=250 `
  -DCMAKE_JOB_POOLS="link=1" `
  -DCMAKE_JOB_POOL_LINK="link" `
  -DQT_HOST_PATH="C:/Users/PC/Documents/stl_CAD/out/mini-cad-sdk/20261108_p1_01/qt" `
  -DQT_HOST_PATH_CMAKE_DIR="C:/Users/PC/Documents/stl_CAD/out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake" `
  -DQT_QMAKE_TARGET_MKSPEC=wasm-emscripten `
  -DBUILD_SHARED_LIBS=OFF `
  -DBUILD_WITH_PCH=OFF `
  -DQT_BUILD_TESTS=OFF `
  -DQT_BUILD_EXAMPLES=OFF `
  -DQT_BUILD_BENCHMARKS=OFF `
  -DQT_BUILD_DOCS=OFF `
  -DQT_BUILD_TOOLS_BY_DEFAULT=OFF `
  -DQT_GENERATE_SBOM=OFF `
  -DFEATURE_wasm_exceptions=ON `
  -DFEATURE_wasm_simd128=ON `
  -DFEATURE_thread=OFF `
  -DFEATURE_future=OFF `
  -DFEATURE_concurrent=OFF `
  -DFEATURE_gui=OFF `
  -DFEATURE_widgets=OFF `
  -DFEATURE_opengl=OFF `
  -DFEATURE_network=OFF `
  -DFEATURE_sql=OFF `
  -DFEATURE_dbus=OFF `
  -DFEATURE_xml=OFF `
  -DFEATURE_printsupport=OFF `
  -DFEATURE_testlib=OFF `
  -DFEATURE_icu=OFF `
  -DFEATURE_zstd=OFF `
  -DFEATURE_glib=OFF `
  -DFEATURE_openssl=OFF `
  -DFEATURE_process=OFF `
  -DFEATURE_system_zlib=OFF `
  -DFEATURE_regularexpression=ON `
  -DFEATURE_temporaryfile=ON `
  -DFEATURE_cborstreamreader=ON `
  -DFEATURE_cborstreamwriter=ON `
  -DCMAKE_C_FLAGS="-O3 -flto -fwasm-exceptions -msimd128" `
  -DCMAKE_CXX_FLAGS="-O3 -flto -fwasm-exceptions -msimd128"

& "C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/toolchain/ninja/ninja.exe" -C "out/wasm-sdk/b/qt" -j3
& "C:/Program Files/CMake/bin/cmake.exe" --install "out/wasm-sdk/b/qt"
```

- **Kiểm định đầu ra `W1-2`:**
  1. Xác nhận tồn tại và khác rỗng `install/qt-wasm/lib/libQt6Core.a`, `install/qt-wasm/lib/cmake/Qt6/Qt6Config.cmake`, `install/qt-wasm/lib/cmake/Qt6Core/Qt6CoreConfig.cmake`, và **100% các tệp lưu trữ được liệt kê trong `_cmake_import_check_files_for_*` của `install/qt-wasm/lib/cmake/Qt6*/*Targets-*.cmake`** (bao gồm `libQt6BundledPcre2.a`; lưu ý thực tế từ [Qt6ZlibPrivateTargets.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6ZlibPrivate/Qt6ZlibPrivateTargets.cmake#L59-L72): trong Qt 6.8.3 `Qt6::ZlibPrivate` là `INTERFACE` header module `_qt_is_header_module = "TRUE"` có mã nguồn zlib biên dịch gộp thẳng bên trong `libQt6Core.a`, **không** sinh tệp rời `libQt6BundledZLIB.a`).
  2. Xác nhận `install/qt-wasm/include/QtCore/qconfig.h` chứa đồng thời `#define QT_FEATURE_wasm_exceptions 1`, `#define QT_FEATURE_wasm_simd128 1`, `#define QT_FEATURE_thread -1`, và `install/qt-wasm/include/QtCore/qtcore-config.h` chứa `#define QT_FEATURE_temporaryfile 1` (bảo toàn cả `QSaveFile` lẫn `QTemporaryFile`).
  3. Kiểm tra trực tiếp `out/wasm-sdk/b/qt/build.ninja` xác nhận trên dòng lệnh biên dịch mục tiêu `Core`, cờ `-fwasm-exceptions` xuất hiện **sau** `-fno-exceptions`.

#### 4. Phương Án Dự Phòng Rõ Ràng (`Contingency Plan`) Cho `W1-2`
Nếu trong lúc cấu hình `qtbase` `v6.8.3` phát sinh bất kỳ xung đột nào từ SDK rút gọn `out/mini-cad-sdk/20261108_p1_01/qt` (ví dụ `Qt6BuildInternalsExtra.cmake` của bản shared `/MD` trên host xung đột biến cache nội bộ hoặc thiếu một tool nội bộ không xuất trong gói rút gọn), áp dụng theo đúng thứ tự ưu tiên 2 tầng sau:

1. **Dự phòng Tầng 1 (`Fallback W1-2A` — Tự Bootstrap `qt-host-minimal` bằng MSVC 14.44 sẵn có, `0` tải thêm file):**
   - Dùng chính cây mã nguồn `out/wasm-sdk/src/qtbase-6.8.3` vừa tải và trình biên dịch `MSVC 14.44` + `Ninja 1.12.1` sẵn có trên máy để build riêng bộ công cụ host tối giản (`CoreTools` + `Qt6HostInfo`, tắt sạch GUI/Network/SQL/XML/DBus/Tests/SBOM) vào `out/wasm-sdk/install/qt-host-minimal/` (chỉ mất `~3–4 phút`, tốn `< 180 MB` đĩa), sau đó trỏ `-DQT_HOST_PATH=".../out/wasm-sdk/install/qt-host-minimal"` và `-DQT_HOST_PATH_CMAKE_DIR=".../out/wasm-sdk/install/qt-host-minimal/lib/cmake"` cho lệnh build Wasm phía trên.
   - **Ưu điểm quyết định:** Giữ nguyên 100% thư viện `Qt 6.8.3 Core` thật trên Wasm, bảo toàn tuyệt đối thứ tự khóa JSON của `QJsonDocument::Compact` và mã băm `computeWorkspaceStateHash()` mà không sửa 1 dòng code Layer 2.
2. **Dự phòng Tầng 2 (`Fallback W1-2B` — `TubeCAD.QtCoreWasmShim` theo `MASTER_ROADMAP_WEB_LITE.md`):**
   - Chỉ kích hoạt nếu gặp lỗi trình biên dịch thượng nguồn giữa `qtbase` và LLVM LTO không thể giải quyết bằng `W1-2A`, và bắt buộc vượt qua cổng kiểm tra đối xứng 100% chuỗi JSON/SHA-256 `computeWorkspaceStateHash()` với `tubecad_worker.exe` x64.

---

### 2.3. Phần `W1-3`: `OCCT 7.9.0` Headless Static Wasm (`out/wasm-sdk/install/occt-wasm/`)

#### 1. Lệnh `emcmake cmake` Chính Xác Cho Tag `V7_9_0`

```powershell
# Nguồn: tải nông tag chính thức V7_9_0 (~170 MB) từ org GitHub chính thức Open-Cascade-SAS
git -c credential.helper= clone --depth 1 --branch V7_9_0 https://github.com/Open-Cascade-SAS/OCCT.git out/wasm-sdk/src/occt-7.9.0

& "C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/toolchain/emsdk/upstream/emscripten/emcmake.bat" `
  "C:/Program Files/CMake/bin/cmake.exe" `
  -G Ninja `
  -S "C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/src/occt-7.9.0" `
  -B "C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/b/occt" `
  -DCMAKE_TOOLCHAIN_FILE="C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/toolchain/emsdk/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake" `
  -DCMAKE_CROSSCOMPILING_EMULATOR="C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/toolchain/node/node.exe" `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_INSTALL_PREFIX="C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/install/occt-wasm" `
  -DINSTALL_DIR="C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/install/occt-wasm" `
  -DINSTALL_DIR_LAYOUT=Unix `
  -DINSTALL_DIR_CMAKE="lib/cmake/opencascade" `
  -DCMAKE_OBJECT_PATH_MAX=250 `
  -DCMAKE_JOB_POOLS="link=1" `
  -DCMAKE_JOB_POOL_LINK="link" `
  -DBUILD_LIBRARY_TYPE=Static `
  -DBUILD_RELEASE_DISABLE_EXCEPTIONS=OFF `
  -DBUILD_MODULE_FoundationClasses=ON `
  -DBUILD_MODULE_ModelingData=ON `
  -DBUILD_MODULE_ModelingAlgorithms=ON `
  -DBUILD_MODULE_ApplicationFramework=ON `
  -DBUILD_MODULE_DataExchange=ON `
  -DBUILD_MODULE_Visualization=OFF `
  -DBUILD_ADDITIONAL_TOOLKITS="TKService;TKV3d;TKVCAF" `
  -DBUILD_MODULE_DETools=OFF `
  -DBUILD_MODULE_Draw=OFF `
  -DBUILD_DOC_Overview=OFF `
  -DBUILD_SAMPLES_QT=OFF `
  -DBUILD_Inspector=OFF `
  -DUSE_OPENGL=OFF `
  -DUSE_GLES2=OFF `
  -DUSE_XLIB=OFF `
  -DUSE_FREETYPE=OFF `
  -DUSE_VTK=OFF `
  -DUSE_FREEIMAGE=OFF `
  -DUSE_FFMPEG=OFF `
  -DUSE_OPENVR=OFF `
  -DUSE_TBB=OFF `
  -DUSE_TCL=OFF `
  -DUSE_TK=OFF `
  -DUSE_DRACO=OFF `
  -DUSE_RAPIDJSON=OFF `
  -DUSE_D3D=OFF `
  -DCMAKE_C_FLAGS="-O3 -flto -fwasm-exceptions -msimd128" `
  -DCMAKE_CXX_FLAGS="-O3 -flto -fwasm-exceptions -msimd128"

& "C:/Users/PC/Documents/stl_CAD/out/wasm-sdk/toolchain/ninja/ninja.exe" -C "out/wasm-sdk/b/occt" -j3
& "C:/Program Files/CMake/bin/cmake.exe" --install "out/wasm-sdk/b/occt"
```

- **Hai phát hiện thực tế từ CMake/Header của `OCCT 7.9.0` được xử lý dứt điểm trong cấu hình trên:**
  1. **Loại bỏ `-DNo_Exception`:** Trong bản Windows [OpenCASCADECompileDefinitionsAndFlags-release.cmake](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/cmake/OpenCASCADECompileDefinitionsAndFlags-release.cmake#L10-L11), OCCT mặc định chèn `-DNo_Exception` vào `OpenCASCADE_CXX_FLAGS_RELEASE`. Đặt `-DBUILD_RELEASE_DISABLE_EXCEPTIONS=OFF` xóa hoàn toàn `-DNo_Exception` khỏi cả các tệp `.a` lẫn tệp cấu hình CMake xuất ra. Cổng kiểm định cuối `W1-3` quét trực tiếp `install/occt-wasm/lib/cmake/opencascade/OpenCASCADECompileDefinitionsAndFlags-release.cmake` và báo lỗi đỏ ngay nếu xuất hiện chuỗi `No_Exception`!
  2. **Khóa cứng `INSTALL_DIR_LAYOUT=Unix` & Thứ tự topo nạp mục tiêu CMake (`Foundation -> Modeling -> Visualization -> OCAF -> DataExchange`):** Truyền tường minh `-DINSTALL_DIR_LAYOUT=Unix -DINSTALL_DIR_CMAKE="lib/cmake/opencascade"` cố định tuyệt đối nơi xuất CMake (`install/occt-wasm/lib/cmake/opencascade/`), header (`install/occt-wasm/include/opencascade/`) và thư viện (`install/occt-wasm/lib/libTK*.a`) trên máy chủ Windows. Quan trọng hơn: kiểm tra trực tiếp [OpenCASCADEVisualizationTargets.cmake](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/cmake/OpenCASCADEVisualizationTargets.cmake#L155-L167), [OpenCASCADEApplicationFrameworkTargets.cmake](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/cmake/OpenCASCADEApplicationFrameworkTargets.cmake#L199), [OpenCASCADEDataExchangeTargets.cmake](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/cmake/OpenCASCADEDataExchangeTargets.cmake#L209) và chốt `OpenCASCADE_ALREADY_INCLUDED` tại [OpenCASCADEConfig.cmake](../../out/mini-cad-sdk/20261108_p1_01/occt-vc144-64/cmake/OpenCASCADEConfig.cmake#L8-L11) chứng minh **tuyệt đối không được nạp `OpenCASCADEVisualizationTargets.cmake` trước `FoundationClasses`/`ModelingAlgorithms`** (vì `TKV3d` kiểm tra sự tồn tại trước của `TKernel..TKHLR` và sẽ nổ `FATAL_ERROR` ngay!). Thứ tự topo duy nhất hợp lệ trong `cmake/TubeCADWasm.cmake` là: nạp `FoundationClasses;ModelingData;ModelingAlgorithms` $\rightarrow$ nạp `OpenCASCADEVisualizationTargets.cmake` (`TKService`, `TKV3d`) $\rightarrow$ nạp `ApplicationFramework` $\rightarrow$ nạp `DataExchange`.

#### 2. Danh Sách Chính Xác Bao Đóng 27 Thư Viện Tĩnh `libTK*.a` Bắt Buộc Phải Sinh Ra

Đối chiếu trực tiếp `target_link_libraries` của 4 thư viện dùng OCCT ở Layer 1–2 (`Geometry`, `Model`, `TubeCore`, `Workspace`) với đồ thị `INTERFACE_LINK_LIBRARIES` trong `occt-vc144-64/cmake/OpenCASCADE*Targets.cmake` xác định **chính xác 27 tệp `libTK*.a` bắt buộc phải tồn tại và khác rỗng** trong `out/wasm-sdk/install/occt-wasm/lib/`:

| # | Tệp thư viện tĩnh bắt buộc (`lib/*.a`) | Module OCCT `7.9.0` | Thư viện TubeCAD / Chuỗi phụ thuộc trực tiếp yêu cầu |
|---:|---|---|---|
| 1 | `libTKernel.a` | `FoundationClasses` | `Geometry`, `Model`, `TubeCore`, gốc của mọi toolkit (`Standard_Failure`, `NCollection`, `Quantity`) |
| 2 | `libTKMath.a` | `FoundationClasses` | `Geometry`, `Model`, `TubeCore` (`gp_*`, `Bnd_*`, `math_*`, `BVH_*`) |
| 3 | `libTKG2d.a` | `ModelingData` | `Model`, `TubeCore` (`Geom2d_*`, pcurves) |
| 4 | `libTKG3d.a` | `ModelingData` | `Geometry`, `Model`, `TubeCore` (`Geom_*`, `Adaptor3d_*`, `Poly_Triangulation`) |
| 5 | `libTKGeomBase.a` | `ModelingData` | `Model`, `TubeCore` (`GCPnts_*`, `Extrema_*`, `ProjLib_*`, `gce_*`) |
| 6 | `libTKBRep.a` | `ModelingData` | `Geometry`, `Model`, `TubeCore`, `Workspace` (`TopoDS_*`, `BRep_Tool`, `TopExp`) |
| 7 | `libTKGeomAlgo.a` | `ModelingAlgorithms` | `Model`, `TubeCore` (`GeomAPI_*`, `IntCurvesFace_*`, `GeomFill_*`) |
| 8 | `libTKTopAlgo.a` | `ModelingAlgorithms` | `Model`, `TubeCore`, `Workspace` (`BRepBuilderAPI_*`, `BRepCheck_Analyzer`, `BRepGProp`) |
| 9 | `libTKPrim.a` | `ModelingAlgorithms` | `Model`, `TubeCore` (`BRepPrimAPI_MakePrism`, `MakeRevol`, `MakeCylinder`, `MakeBox`) |
| 10 | `libTKShHealing.a` | `ModelingAlgorithms` | `Model`, `TubeCore`, `TKDESTEP`, `TKMesh` (`ShapeFix_*`, `ShapeUpgrade_*`) |
| 11 | `libTKBO.a` | `ModelingAlgorithms` | `Model`, `TubeCore`, `TKCAF` (`BOPAlgo_Splitter`, `BRepAlgoAPI_Fuse/Cut/Common/Section`) |
| 12 | `libTKBool.a` | `ModelingAlgorithms` | `TubeCore`, `TKFillet`, `TKOffset` (`TopOpeBRepBuild_*`, `BRepProj_Projection`) |
| 13 | `libTKFillet.a` | `ModelingAlgorithms` | `Model`, `TubeCore` (`BRepFilletAPI_MakeFillet`, `BRepFilletAPI_MakeChamfer`) |
| 14 | `libTKOffset.a` | `ModelingAlgorithms` | `Model`, `TubeCore` (`BRepOffsetAPI_MakeThickSolid`, `MakePipeShell`, `ThruSections`) |
| 15 | `libTKMesh.a` | `ModelingAlgorithms` | `Workspace` (`WebSceneTessellator` `BRepMesh_IncrementalMesh`), `TubeCore`, `TKV3d` |
| 16 | `libTKHLR.a` | `ModelingAlgorithms` | `Workspace` (`HlrSvgExporter` `HLRBRep_Algo`), phụ thuộc bắc cầu của `TKV3d` |
| 17 | `libTKService.a` | `Visualization` *(Additional)* | Bắc cầu bắt buộc từ `TKV3d`, `TKVCAF`, `TKXCAF` (đã tắt sạch OpenGL/FreeType/X11) |
| 18 | `libTKV3d.a` | `Visualization` *(Additional)* | Bắc cầu bắt buộc từ `TKVCAF` & `TKXCAF` |
| 19 | `libTKCDF.a` | `ApplicationFramework` | Bắc cầu bắt buộc từ `TKLCAF`, `TKCAF`, `TKXCAF`, `TKDESTEP` |
| 20 | `libTKLCAF.a` | `ApplicationFramework` | Bắc cầu bắt buộc từ `TKCAF`, `TKXCAF`, `TKDESTEP`, `TKDESTL` (`TDocStd`, `TDF`) |
| 21 | `libTKCAF.a` | `ApplicationFramework` | Bắc cầu bắt buộc từ `TKVCAF`, `TKXCAF`, `TKDESTEP` (`TNaming`) |
| 22 | `libTKVCAF.a` | `ApplicationFramework` *(Additional)* | Bắc cầu bắt buộc từ `TKXCAF` (`OpenCASCADEDataExchangeTargets.cmake:85`) |
| 23 | `libTKDE.a` | `DataExchange` | `Model`, gốc điều phối mới của `TKDESTEP` và `TKDESTL` trong OCCT `7.9.0` |
| 24 | `libTKXSBase.a` | `DataExchange` | `Model`, hạ tầng `XSControl` / `Interface_Static` (`write.step.unit`) của `TKDESTEP` |
| 25 | `libTKXCAF.a` | `DataExchange` | Bắc cầu bắt buộc của cả `TKDESTEP` (`:77`) lẫn `TKDESTL` (`:101`) |
| 26 | `libTKDESTEP.a` | `DataExchange` | `Model` (`StepPartExporter::WriteStream`, `StepHardwareImporter` — gộp toàn bộ họ `TKSTEP*` cũ trong `7.9.0`) |
| 27 | `libTKDESTL.a` | `DataExchange` | `Model`, `TubeCore` (`WeldingJigStlBuilder`, đọc/ghi lưới STL OCCT) |

- **Các tệp phụ cùng module được tạo để thỏa kiểm tra `Targets.cmake` nhưng bị `wasm-ld --gc-sections` cắt bỏ `100%` (`0` byte vào `.wasm`):** `libTKFeat.a`, `libTKXMesh.a`, `libTKBinL.a`, `libTKXmlL.a`, `libTKBin.a`, `libTKXml.a`, `libTKStdL.a`, `libTKStd.a`, `libTKTObj.a`, `libTKBinTObj.a`, `libTKXmlTObj.a`, `libTKDEIGES.a`, `libTKDEVRML.a`, `libTKRWMesh.a`, `libTKDECascade.a`, `libTKBinXCAF.a`, `libTKXmlXCAF.a`, `libTKDEOBJ.a`, `libTKDEGLTF.a`, `libTKDEPLY.a`.
- **Danh sách 6 thư viện đồ họa/nặng CẤM tồn tại trong `install/occt-wasm/lib/` (kiểm tra tự động bằng script):** `libTKOpenGl.a`, `libTKOpenGles.a`, `libTKIVtk.a`, `libTKD3DHost.a`, `libTKMeshVS.a`, `libTKDraw.a`.
- **Phương án dự phòng `Fallback W1-3A` (`Exact 27-Toolkit Closure` — cắt bỏ `~1,100` tệp `.cxx` không dùng tới):** Nếu bất kỳ tệp `.cxx` ngoại vi nào trong `TKDEIGES`/`TKDEVRML`/`TKRWMesh`/`TKDEGLTF` của tag `V7_9_0` phát sinh lỗi header với Clang 19 của `emsdk 3.1.56` khi tắt `USE_DRACO=OFF`/`USE_RAPIDJSON=OFF` (hoặc cần rút ngắn thời gian biên dịch trên CPU 2 nhân `i5-6300U`), đặt `BUILD_MODULE_FoundationClasses=OFF -DBUILD_MODULE_ModelingData=OFF -DBUILD_MODULE_ModelingAlgorithms=OFF -DBUILD_MODULE_Visualization=OFF -DBUILD_MODULE_ApplicationFramework=OFF -DBUILD_MODULE_DataExchange=OFF` và truyền trực tiếp đúng bao đóng 27 toolkit vào `-DBUILD_ADDITIONAL_TOOLKITS="TKernel;TKMath;TKG2d;TKG3d;TKGeomBase;TKBRep;TKGeomAlgo;TKTopAlgo;TKPrim;TKShHealing;TKBO;TKBool;TKFillet;TKOffset;TKMesh;TKHLR;TKService;TKV3d;TKCDF;TKLCAF;TKCAF;TKVCAF;TKDE;TKXSBase;TKXCAF;TKDESTEP;TKDESTL"` — vẫn xuất đủ 100% 27 tệp `libTK*.a` bắt buộc và các tệp `OpenCASCADE*Targets.cmake` tương ứng.

---

### 2.4. Phần `W1-4`: CMake Target `tubecad_kernel_wasm`, Cầu Nối C ABI `src/wasm/` & Nén `.wasm.br`

#### 1. Kiến trúc tích hợp CMake không chạm đường build Desktop (`0` rủi ro hồi quy)
Để đảm bảo cấu hình Desktop MSVC x64 (`out/vscode-build`, `TubeCAD.exe`, `tubecad_worker.exe`, `tubecad_runtime`, `89/89` bài `CTest`) **giữ nguyên hành vi 100% từng dòng**, nhánh WebAssembly được tách ngay tại dòng 30 của [CMakeLists.txt](../../CMakeLists.txt) (sau `project(TubeCAD VERSION 1.0.0 LANGUAGES CXX)` khi `Emscripten.cmake` đã bật `EMSCRIPTEN=1`, trước khi gọi `TubeCADSdk.cmake` hay `VTK`):

```cmake
# Trong CMakeLists.txt gốc (ngay sau khối Output Directories, trước include(cmake/TubeCADSdk.cmake)):
if(EMSCRIPTEN)
    include(cmake/TubeCADWasm.cmake)
    return()
endif()
```

- **Nội dung `cmake/TubeCADWasm.cmake`:**
  1. Kiểm tra sự tồn tại của `TUBECAD_WASM_SDK_ROOT` (mặc định `${CMAKE_SOURCE_DIR}/out/wasm-sdk/install`), **`QT_HOST_PATH`** (`${CMAKE_SOURCE_DIR}/out/mini-cad-sdk/20261108_p1_01/qt`) **và `QT_HOST_PATH_CMAKE_DIR`** (`${QT_HOST_PATH}/lib/cmake`, bắt buộc để không vướng lỗi CMake Reroot `#21937` tại [QtToolHelpers.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6/QtToolHelpers.cmake#L704-L724)).
  2. Gắn cờ biên dịch bắt buộc `-O3 -flto -fwasm-exceptions -msimd128 -DNDEBUG -D_USE_MATH_DEFINES` cho mọi mục tiêu con.
  3. Gọi `find_package(Qt6 6.8.3 EXACT CONFIG REQUIRED COMPONENTS Core)` từ `${TUBECAD_WASM_SDK_ROOT}/qt-wasm/lib/cmake/Qt6` (tự động kích hoạt host `moc.exe` + `cmake_automoc_parser.exe`); **ngay sau đó lọc bỏ `FETCH=1` và `MAX_WEBGL_VERSION=2` trực tiếp khỏi thuộc tính `INTERFACE_LINK_OPTIONS` của mục tiêu nhập `Qt6::Platform`** (vì CMake luôn nối `INTERFACE_LINK_OPTIONS` của thư viện phụ thuộc vào **sau** `PRIVATE` `LINK_OPTIONS` của executable — nếu không lọc tại nguồn `Qt6::Platform`, cờ `FETCH=1` từ [QtWasmHelpers.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6/QtWasmHelpers.cmake#L9-L10) sẽ ghi đè ngược lên `-s FETCH=0`!).
  4. **Nạp `OCCT 7.9.0` theo đúng thứ tự topo không chu trình:** Đặt `OpenCASCADE_DIR="${TUBECAD_WASM_SDK_ROOT}/occt-wasm/lib/cmake/opencascade"`. Nếu `"Visualization"` có trong `OpenCASCADE_MODULES` của `OpenCASCADEConfig.cmake`, gọi 1 lần `find_package(OpenCASCADE 7.9.0 EXACT CONFIG REQUIRED COMPONENTS FoundationClasses ModelingData ModelingAlgorithms Visualization ApplicationFramework DataExchange)`; ngược lại (do `OpenCASCADEConfig.cmake` đặt chốt `OpenCASCADE_ALREADY_INCLUDED = 1` ở đầu tệp), gọi `find_package(OpenCASCADE 7.9.0 EXACT CONFIG REQUIRED COMPONENTS FoundationClasses ModelingData ModelingAlgorithms)` $\rightarrow$ `include("${OpenCASCADE_DIR}/OpenCASCADEVisualizationTargets.cmake")` (lúc này `TKernel..TKHLR` đã tồn tại nên vượt qua kiểm tra dòng `155`, định nghĩa sạch `TKService` & `TKV3d`) $\rightarrow$ `include("${OpenCASCADE_DIR}/OpenCASCADEApplicationFrameworkTargets.cmake")` $\rightarrow$ `include("${OpenCASCADE_DIR}/OpenCASCADEDataExchangeTargets.cmake")`. Kiểm tra tự động `OpenCASCADE_CXX_FLAGS_RELEASE` **không chứa `No_Exception`** (nếu có sẽ `message(FATAL_ERROR ...)` dừng ngay!).
  5. Gọi `find_package(Eigen3 3.4.0 EXACT CONFIG REQUIRED)` từ `${TUBECAD_WASM_SDK_ROOT}/eigen3/share/eigen3/cmake` (bản sao header-only sạch trong `out/wasm-sdk/install/eigen3`, không chạm `out/mini-cad-sdk`).
  6. Ép cứng `set(TUBECAD_USE_SOLVESPACE ON CACHE BOOL "" FORCE)` và `set(TUBECAD_SLVS_LINEAR_ARENA ON CACHE BOOL "" FORCE)`.
  7. Chỉ `add_subdirectory` đúng **7 thư viện Layer 1–2 thuần khiết** theo thứ tự topo:
     `libs/TubeCAD.Scan` $\rightarrow$ `libs/TubeCAD.Geometry` $\rightarrow$ `libs/TubeCAD.Solver` $\rightarrow$ `libs/TubeCAD.Parametric` $\rightarrow$ `libs/TubeCAD.Model` $\rightarrow$ `libs/TubeCAD.TubeCore` $\rightarrow$ `libs/TubeCAD.Workspace`, rồi tới `src/wasm`.

#### 2. Ngân sách kích thước file & Tuân thủ `check_guardrails.ps1`
Theo [check_guardrails.ps1](../../.agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1#L43), trình kiểm tra quét toàn bộ `.h/.hpp/.cpp` dưới `src/` và `libs/`:

| File tạo mới / sửa đổi trong `Web-P1` | Tầng / Phạm vi | Số dòng dự kiến | Trần Guardrails | Kiểm tra phụ thuộc |
|---|---|---:|---:|---|
| `CMakeLists.txt` *(chỉ thêm 4 dòng `if(EMSCRIPTEN)`)* | Root CMake | `+4` dòng | N/A | `0` đổi luồng `MSVC` |
| `cmake/TubeCADWasm.cmake` | CMake Wasm | `~115` dòng | N/A | Chỉ gọi Layer 1–2 + `src/wasm` |
| `src/wasm/CMakeLists.txt` | CMake Target | `~85` dòng | N/A | Sinh `tubecad_kernel.{mjs,wasm}` |
| `src/wasm/TubeCadKernelWasmAbi.h` | Wasm Bridge | **`~115` dòng** | **`<= 220` dòng** | Thuần `<cstdint>`, `<cstddef>` (`0` QtGui/VTK) |
| `src/wasm/TubeCadKernelWasmAbi.cpp` | Wasm Bridge | **`~310` dòng** | **`<= 550` dòng** | Chỉ link `TubeCAD.Workspace` (`0` QtGui/VTK, `0` dead stub) |
| `tools/wasm-build/*.{ps1,mjs}` & `tests/Wasm/*.mjs` | Build & TDD | Module hóa gọn | Ngoài `src/,libs/` | Chạy bằng `PowerShell` & `toolchain/node/node.exe` |

---

#### 3. Đặc Tả Chính Xác 15 Chữ Ký Hàm `extern "C"` (`EMSCRIPTEN_KEEPALIVE`) Trong `src/wasm/TubeCadKernelWasmAbi.{h,cpp}`

Mọi đối số con trỏ, độ dài byte và ID qua ranh giới C ABI đều dùng kiểu số nguyên không dấu 32-bit tường minh (`std::uint32_t` / con trỏ `wasm32`) để ánh xạ `1:1` sang `number` (`>>> 0`) trong JavaScript/TypeScript mà **không bao giờ gây lỗi ép kiểu `BigInt`**, kiểm tra chặn trần độ dài trước mọi phép cộng / ép kiểu sang `qsizetype` có dấu 32-bit (`PTRDIFF_MAX = 0x7FFFFFFF`), đồng thời **bọc `try / catch (const Standard_Failure&) / catch (const std::exception&) / catch (...)` ở tất cả các điểm vào** để không một ngoại lệ C++ nào rò rỉ trần ra máy ảo WebAssembly:

```cpp
// src/wasm/TubeCadKernelWasmAbi.h
#pragma once

#include <cstddef>
#include <cstdint>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#define TC_WASM_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define TC_WASM_EXPORT
#endif

extern "C" {

// Đối tượng mờ (Opaque Handle) gói gọn SandboxRpcServer + bộ đệm kết quả UTF-8/Binary hiện hành
struct TcKernelInstance;

// Hằng số giới hạn an toàn chống tràn số nguyên 32-bit / qsizetype có dấu trên wasm32:
// - kMaxWasmSingleAllocBytes = 512 MiB (536,870,912 B < PTRDIFF_MAX)
// - kMaxWasmRpcFrameBytes    =  64 MiB ( 67,108,864 B, đồng nhất với WebSocketRpcServer SPEC_WEB_P0)

// 1. Trả về phiên bản giao thức C ABI (hằng số 0x00010000U cho Web-P1 v1.0)
TC_WASM_EXPORT std::uint32_t tc_abi_version() noexcept;

// 2. Khởi tạo phiên hạt nhân cô lập.
//    Mặc định bật setHostFilesystemRestricted(true, "/workspace") (tự tạo thư mục "/workspace" trên MEMFS/IDBFS)
//    để đồng nhất bảo mật Host-FS với tubecad_worker --mode=web-ws. Trả nullptr (0) nếu hết bộ nhớ.
TC_WASM_EXPORT TcKernelInstance* tc_kernel_create() noexcept;

// 3. Hủy phiên hạt nhân, giải phóng toàn bộ B-Rep, ScanBvh, StlStreamIngestor và các bộ đệm tạm.
TC_WASM_EXPORT void tc_kernel_destroy(TcKernelInstance* instance) noexcept;

// 4. Cấp phát vùng nhớ tuyến tính căn lề 16-byte để phía JS chép chuỗi UTF-8 JSON hoặc mảnh STL 16 MiB vào Wasm.
//    LƯU Ý JS: Gọi tc_alloc CÓ THỂ kích hoạt memory.grow làm tách (detach) ArrayBuffer cũ -> JS luôn đọc lại
//    Module.HEAPU8 ngay sau khi gọi! Trả nullptr (0) nếu byteLen == 0 hoặc byteLen > kMaxWasmSingleAllocBytes (512 MiB).
TC_WASM_EXPORT std::uint8_t* tc_alloc(std::uint32_t byteLen) noexcept;

// 5. Giải phóng vùng nhớ cấp phát bởi tc_alloc (an toàn với nullptr).
TC_WASM_EXPORT void tc_free(std::uint8_t* ptr) noexcept;

// 6. Thực thi một yêu cầu JSON-RPC 2.0 (UTF-8 tại [reqUtf8Ptr, reqUtf8Ptr + reqByteLen)) qua SandboxRpcServer.
//    - Chặn sớm nếu instance == nullptr, reqUtf8Ptr == nullptr, hoặc reqByteLen > 64 MiB (trả lỗi JSON-RPC -32600/-32700).
//    - Tự động thu hồi m_pendingBinaryAttachment (TCMS v1 hoặc TCEX v1 STEP/DXF) bằng std::move O(1) sang
//      instance->lastBinaryFrame.
//    - Lưu chuỗi JSON-RPC phản hồi (Compact UTF-8, không kèm '\n') vào instance->lastJsonUtf8 và trả về độ dài byte
//      (> 0 với mọi Request có "id" hoặc lỗi parse; bằng 0 với JSON-RPC 2.0 Notification hợp lệ không có trường "id").
TC_WASM_EXPORT std::uint32_t tc_rpc_invoke(
    TcKernelInstance* instance,
    const std::uint8_t* reqUtf8Ptr,
    std::uint32_t reqByteLen) noexcept;

// 7. Đẩy trực tiếp một khung nhị phân TCSB v1 đầy đủ (24-byte TcsbHeaderV1 + payload, tối đa 24B + 64 MiB)
//    vào SandboxRpcServer::handleBinaryFrame.
//    Bên trong kiểm tra frameByteLen <= 24U + 64 MiB trước khi tạo QByteArray::fromRawData(...) (0 sao chép mảng,
//    0 tràn âm qsizetype)! Phản hồi JSON-RPC đọc qua tc_last_json_*.
TC_WASM_EXPORT std::uint32_t tc_rpc_push_binary(
    TcKernelInstance* instance,
    const std::uint8_t* framePtr,
    std::uint32_t frameByteLen) noexcept;

// 8. Đường cao tốc nạp trượt mảnh STL 16 MiB O(1) ZERO-COPY cho WasmWorkerTransport:
//    - Phía JS cấp phát DUY NHẤT 1 vùng đệm tái sử dụng scratchPtr = tc_alloc(24 + 16*1024*1024) cho cả phiên nạp,
//      chép thẳng mảnh file.slice() vào Module.HEAPU8 tại (scratchPtr + 24), rồi gọi tc_stl_stream_push.
//    - Hàm kiểm tra chunkByteLen <= 64 MiB TRƯỚC KHI tính 24U + chunkByteLen (chống tràn vòng uint32_t / qsizetype),
//      ghi tại chỗ 24-byte TcsbHeaderV1 ("TCSB", streamId, uint64_t(rpcRequestId), uint64_t(chunkIndex)) vào
//      scratchPtr[0..23] và chuyển QByteArray::fromRawData(scratchPtr, 24 + chunkByteLen) thẳng vào handleBinaryFrame!
//    - Kết quả: 0 sao chép mảng 16 MiB trong C++, 0 cấp phát lại m_vertices, dùng chung 100% logic với web-ws!
TC_WASM_EXPORT std::uint32_t tc_stl_stream_push(
    TcKernelInstance* instance,
    std::uint32_t streamId,
    std::uint32_t rpcRequestId,
    std::uint32_t chunkIndex,
    std::uint8_t* scratchWith24BytePrefixPtr,
    std::uint32_t chunkByteLen) noexcept;

// 9 & 10. Con trỏ và độ dài byte của chuỗi UTF-8 JSON-RPC phản hồi gần nhất (hợp lệ tới lệnh gọi tiếp theo trên instance).
TC_WASM_EXPORT const std::uint8_t* tc_last_json_ptr(const TcKernelInstance* instance) noexcept;
TC_WASM_EXPORT std::uint32_t tc_last_json_len(const TcKernelInstance* instance) noexcept;

// 11, 12 & 13. Truy xuất và giải phóng gói nhị phân đính kèm (TCMS v1 căn lề 8-byte hoặc TCEX v1 STEP/DXF):
//    - Bộ đệm QByteArray trên Qt6/wasm32 căn lề 16-byte (AlignedQArrayData -> (ptr & 7U) == 0).
//    - Sau khi JS cắt bản sao độc lập `const ab = Module.HEAPU8.slice(ptr, ptr + len).buffer` để gửi Transferable
//      qua postMessage(msg, [ab]), JS gọi ngay `tc_clear_binary_frame(instance)` để trả RAM tức thì cho Wasm heap!
TC_WASM_EXPORT const std::uint8_t* tc_take_binary_frame_ptr(const TcKernelInstance* instance) noexcept;
TC_WASM_EXPORT std::uint32_t tc_take_binary_frame_len(const TcKernelInstance* instance) noexcept;
TC_WASM_EXPORT void tc_clear_binary_frame(TcKernelInstance* instance) noexcept;

// 14. Chốt tự kiểm định phần cứng ngoại lệ OCCT (-fwasm-exceptions & KHÔNG có -DNo_Exception):
//    - Thực thi thật `gp_Dir zeroDir(0.0, 0.0, 0.0)` (kích hoạt `gp_VectorWithNullMagnitude_Raise_if`) xuyên vào `libTKernel.a`.
//    - Chỉ trả về `1` khi VÀ CHỈ KHI ngoại lệ `Standard_Failure` thật được ném ra, tháo ngăn xếp Wasm an toàn và
//      khớp RTTI `"gp_VectorWithNullMagnitude"`. Nếu ai đó vô tình bật `-DNo_Exception`, hàm trả `0` (báo lỗi nghiệm thu!).
TC_WASM_EXPORT std::int32_t tc_verify_wasm_eh_guard(TcKernelInstance* instance) noexcept;

// 15. Chốt tự kiểm định phục hồi ngoại lệ SolveSpace (`SlvsFatalErrorException`) & `SlvsLinearArena` dưới `-fwasm-exceptions`:
//    - Vì cổng JSON-RPC lọc enum `ConstraintType` hợp lệ tại `SketchSolverSystemBuilder.cpp` nên không cho phép chèn mã
//      ràng buộc thô hỏng từ JSON, hàm C ABI này gọi trực tiếp `SketchSolver::addRawSlvsConstraintForTest(999999, ...)`
//      để ép `libslvs` gọi `SolveSpace::Platform::FatalError` -> ném `SlvsFatalErrorException` thật qua `-fwasm-exceptions`
//      -> bắt lại trong `Slvs_Solve` (`SLVS_RESULT_FATAL_ERROR`), xác nhận `SlvsLinearArenaStats::currentUsedBytes() == 0`,
//      rồi gỡ ràng buộc hỏng và giải tiếp bài toán `DOF == 0` (`x == 42.0 mm`, sai số `<= 1e-9 mm`). Trả `1` khi đạt 100%.
TC_WASM_EXPORT std::int32_t tc_verify_slvs_fatal_recovery(TcKernelInstance* instance) noexcept;

} // extern "C"
```

#### 4. Thuộc Tính Đuôi `.mjs`, Cờ Liên Kết `--no-entry` Trên `tubecad_kernel_wasm` & Quy Trình Nén Tĩnh `.wasm.br`

Trong `src/wasm/CMakeLists.txt`, mục tiêu thực thi `tubecad_kernel_wasm` **bắt buộc gán tường minh `SUFFIX ".mjs"` và `qt_no_entrypoint TRUE`** (vì `Emscripten.cmake` mặc định đặt `CMAKE_EXECUTABLE_SUFFIX = ".js"` kể cả khi có `-s EXPORT_ES6=1`), kết hợp cờ `"--no-entry"` và cú pháp `EXPORTED_FUNCTIONS` phân tách bằng dấu phẩy không dấu ngoặc kép (tránh lỗi `cmd.exe` $\rightarrow$ `em++.bat` làm vỡ dấu nháy JSON trên Windows, đúng chuẩn [QtWasmHelpers.cmake](../../out/mini-cad-sdk/20261108_p1_01/qt/lib/cmake/Qt6/QtWasmHelpers.cmake#L78)):

```cmake
set_target_properties(tubecad_kernel_wasm PROPERTIES
    OUTPUT_NAME "tubecad_kernel"
    SUFFIX ".mjs"
    RUNTIME_OUTPUT_DIRECTORY "${TUBECAD_WASM_DIST_DIR}"
    qt_no_entrypoint TRUE
)

target_link_options(tubecad_kernel_wasm PRIVATE
    "-O3"
    "-flto"
    "-Wl,--lto-O3"
    "-fwasm-exceptions"
    "-msimd128"
    "-Wl,--gc-sections"
    "--no-entry"
    "SHELL:-sMODULARIZE=1"
    "SHELL:-sEXPORT_ES6=1"
    "SHELL:-sEXPORT_NAME=createTubeCadKernel"
    "SHELL:-sENVIRONMENT=web,worker,node"
    "SHELL:-sFETCH=0"
    "SHELL:-sALLOW_MEMORY_GROWTH=1"
    "SHELL:-sINITIAL_MEMORY=67108864"
    "SHELL:-sMAXIMUM_MEMORY=${TUBECAD_WASM_MAX_MEMORY}"
    "SHELL:-sSTACK_SIZE=5242880"
    "SHELL:-sFILESYSTEM=1"
    "-lidbfs.js"
    "SHELL:-sEXPORTED_FUNCTIONS=_malloc,_free,_tc_abi_version,_tc_kernel_create,_tc_kernel_destroy,_tc_alloc,_tc_free,_tc_rpc_invoke,_tc_rpc_push_binary,_tc_stl_stream_push,_tc_last_json_ptr,_tc_last_json_len,_tc_take_binary_frame_ptr,_tc_take_binary_frame_len,_tc_clear_binary_frame,_tc_verify_wasm_eh_guard,_tc_verify_slvs_fatal_recovery"
    "SHELL:-sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPU32,HEAPF32,UTF8ToString,stringToUTF8,lengthBytesUTF8,FS,IDBFS"
)
```
*(Trong đó `TUBECAD_WASM_MAX_MEMORY` mặc định là `4294967296` `4 GiB` hoặc nhận giá trị `wasmMaxMemoryBytes` đã đóng dấu từ bài probe `W1-1`).*

- **Ba tinh chỉnh liên kết quan trọng rút ra từ khảo sát trực tiếp `QtWasmHelpers.cmake` & `Emscripten.cmake`:**
  1. **`SUFFIX ".mjs"` + `--no-entry`:** Khắc phục triệt để hai lỗi kinh điển trên Emscripten/Windows: (a) đảm bảo Ninja sinh đúng tệp `out/wasm-sdk/dist/tubecad_kernel.mjs` để `Node.js v22` nạp trực tiếp chuẩn ES Module không lỗi `Unexpected token 'export'`; (b) ngăn `wasm-ld` báo lỗi `entry symbol not defined: main` khi `TubeCadKernelWasmAbi.cpp` chỉ xuất các hàm thư viện `tc_*` (đồng thời vẫn tự động chạy `__wasm_call_ctors` khởi tạo `FeatureRegistry` và bảng tĩnh OCCT ngay trong `await createTubeCadKernel()`).
  2. **`-sENVIRONMENT=web,worker,node` (khắc phục bẫy `link.py:2310` của `emsdk 3.1.56`):** Trong `emsdk 3.1.56`, hàm `node_es6_imports()` tại `tools/link.py:2310` kiểm tra `if shared.target_environment_may_be('web'): return ''` mà bỏ sót `'worker'`; nếu chỉ truyền `worker,node`, `em++` chèn cứng `import { createRequire } from 'module'` ở đầu tệp `.mjs` làm sập ES Module trên mọi trình duyệt. Đưa đủ `web,worker,node` giữ `0` byte tăng thêm trong `.wasm`, loại bỏ hoàn toàn static import cấp đỉnh của Node và cho phép **cùng một nhị phân sản phẩm `tubecad_kernel.{mjs,wasm}`** chạy thẳng trong cả `Dedicated Web Worker` trên trình duyệt (`Web-P2`) lẫn bộ kiểm thử tự động `Node.js` (`Web-P1` Mục 3).
  3. **Khử tận gốc `FETCH=1` và `MAX_WEBGL_VERSION=2` từ `Qt6::Platform`:** Kết hợp lọc thuộc tính `INTERFACE_LINK_OPTIONS` của `Qt6::Platform` trong `TubeCADWasm.cmake` với `-sFETCH=0`, loại bỏ hoàn toàn thư viện `emscripten_fetch` và mã keo WebGL2 thừa khỏi Web Worker không đầu.
- **Nén tĩnh Brotli mức 11 (`tubecad_kernel.wasm.br`):**
  - Ngay sau bước liên kết (mặc định `em++ -O3 -flto` của `emsdk 3.1.56` đã chạy tự động `wasm-opt -O3 --enable-exception-handling --enable-simd`), kịch bản hậu xử lý `tools/wasm-build/compress_wasm_brotli.mjs` chạy trên `toolchain/node/node.exe` gọi `zlib.brotliCompressSync` với `BROTLI_PARAM_QUALITY = 11` và `BROTLI_PARAM_SIZE_HINT = wasmBytes.byteLength` để xuất `out/wasm-sdk/dist/tubecad_kernel.wasm.br`.
  - Kịch bản lập tức giải nén ngược `zlib.brotliDecompressSync` trong RAM và đối chiếu mã băm `SHA-256` khớp từng bit với `tubecad_kernel.wasm` gốc (ngân sách kỳ vọng: `.wasm` thô `~15–24 MB`, `.wasm.br` **`~5.5–8.5 MB`**, trần cảnh báo cứng `<= 12.0 MB`).

---

## 3. Bộ Tiêu Chí Nghiệm Thu TDD Đối Xứng `Node.js Wasm <-> Windows x64`

Bộ kiểm thử tự động `tests/Wasm/run_wasm_symmetry_suite.mjs` (chạy bằng `out/wasm-sdk/toolchain/node/node.exe`) khởi tạo đồng thời:
- **Kênh A (`Wasm Kernel`):** Nạp trực tiếp `out/wasm-sdk/dist/tubecad_kernel.mjs` + `tubecad_kernel.wasm` qua cổng C ABI `tc_*`.
- **Kênh B (`Windows x64 Reference`):** Khởi chạy tiến trình tham chiếu `out/vscode-build/bin/Release/tubecad_worker.exe --mode=web-ws --port=0` kết nối WebSocket RFC 6455 nội bộ (`127.0.0.1`), đảm bảo kết thúc bằng `sandbox.shutdown` (`0` tiến trình mồ côi).

Cả hai kênh nhận **cùng một chuỗi gói tin JSON-RPC 2.0 và khung nhị phân `TCSB v1`**, đối chiếu trực tiếp từng trường kết quả qua **7 Nhóm Nghiệm Thu (`Positive + Negative Controls`)**:

### `W1-T1`: Bộ Giải Ràng Buộc `SolveSpace` Trên Mặt Nghiêng `37°` & Phục Hồi Sau `SlvsFatalErrorException`
- **Positive Controls:**
  1. Tạo mặt phẳng tham chiếu nghiêng `37°` (`normal = (0, -sin 37°, cos 37°)`), dựng `Sketch` gồm biên dạng kín có rãnh/cung tròn + lỗ bu-lông trong và giải hệ ràng buộc hình học/kích thước bằng `SolveSpace` (`SlvsLinearArena` căn lề 16-byte xóa `0` bằng `std::memset`): xác nhận `DOF == 0`, tọa độ giải giữa `Wasm` và `x64` lệch **`<= 1e-6 mm`**.
  2. Gọi `workspace.tessellate_scene`: giải mã mục `"SK2D"` của gói `TCMS v1`, xác nhận toàn bộ đỉnh nét vẽ và tam giác miền kín nằm đúng trên mặt phẳng nghiêng `37°` theo `Plane::toWorld3D` (`|n · (p - origin) - 0.05| <= 1e-4 mm`, **không** phẳng hóa về `Z = 0`).
- **Negative Controls:**
  1. Đẩy ràng buộc mâu thuẫn quá định (`Overconstrained`): xác nhận chẩn đoán pha 2 (`conflictingConstraintIds`) của `Wasm` trả về danh sách ID xung đột khớp 100% với `x64`.
  2. Gọi trực tiếp chốt kiểm định C ABI `tc_verify_slvs_fatal_recovery(instance)` từ `Node.js` (bắt buộc trả về **`1`**: ép `SketchSolver::addRawSlvsConstraintForTest(999999, ...)` kích hoạt `SolveSpace::Platform::FatalError` bên trong `libslvs` $\rightarrow$ ném `SlvsFatalErrorException` thật dưới `-fwasm-exceptions` $\rightarrow$ thu hồi sạch `SlvsLinearArena` về `currentUsedBytes() == 0` $\rightarrow$ giải tiếp bài toán hợp lệ `DOF == 0`), sau đó lập tức giải thêm một giao dịch `Sketch` nghiêng `37°` qua `tc_rpc_invoke` trên **cùng `TcKernelInstance`**: xác nhận `DOF == 0`, `0` hỏng vùng nhớ tạm, `0` rò rỉ slab.

### `W1-T2`: Đùn Khối `Extrude UpToStl` + Bo Cạnh `Fillet` Giữ Bền Vững `TopoRef v2`
- **Positive Controls:**
  1. Nạp lưới STL lượn sóng tham chiếu qua luồng `scan.stream_begin -> tc_stl_stream_push -> scan.stream_finish`, thực thi `Extrude` chế độ `UpToStl` (có khe bù mối hàn `weldGapMm`) từ `Sketch` nghiêng `37°`, trích xuất `brepWingedGraph` (`"B1.F*"`, `"B1.E*"`).
  2. Chọn cạnh 3D qua nhãn `"B1.E*"` để tạo `Fillet R3.0` (tự động nâng cấp lên `TopoRef v2` trước khi commit); sau đó sửa tham số chiều cao/offset của `Extrude` cha và tính lại cây lịch sử: xác nhận `TopoRef v2` tái phân giải thành công, `Fillet` không bị gãy tham chiếu, `BRepCheck` hợp lệ, `R_total == 10.0`, và thể tích khối `B1` giữa `Wasm` và `x64` khớp trong sai số tương đối **`<= 1e-6`**.
- **Negative Controls:**
  1. Gửi giao dịch `Fillet` với nhãn cạnh không tồn tại `"B1.E999"` hoặc bán kính phi vật lý `R = 500.0 mm` trên khối `20 mm`: hạt nhân trả lỗi JSON-RPC `-32000` rõ ràng, không thay đổi `stateHash` đã commit trước đó.

### `W1-T3`: Ống Uốn `BentTube` + Cắt Ngàm `2-Click Laser ID Notch` (`pen == 0.000 mm`)
- **Positive Controls:**
  1. Dựng thanh chính `BentTube` `T1` (`Ø48.3 × 3.0 mm`, khuôn uốn chuẩn `TubeDieCatalog`) và thanh nhánh `CutWeldMember` `T2` (`Ø42.4 × 2.6 mm` đâm góc `45°`); thực thi cắt ngàm `2-Click Notch` ở chế độ bù thành cắt Laser 4 trục **`InnerDiameter` (`ID`)**.
  2. Chấm điểm bằng `VerifierLoop` (`sandbox.verify_candidate` / `verifyReport`): xác nhận độ xuyên lấn **`penetrationMm == 0.000 mm`**, khe hở lắp ghép `<= 0.05 mm`, `R_total == 10.0`, thể tích sau cắt ngàm khớp `x64` (`<= 1e-6`).
  3. Gọi `workspace.export_ybc_json`: bảng thông số uốn CNC `ybcTable` và `totalDevelopedLengthMm` của `T1` khớp `x64` (`<= 1e-6`), đồng thời thanh `CutWeldMember` `T2` trả `ybcTable == []` (tuân thủ nghiêm `DEC-SC-004`).
- **Negative Controls:**
  1. Dựng `BentTube` có đoạn kẹp thẳng ngắn hơn `minClampMm`: xác nhận gói `TCMS v1` bật bit `TcmsFlags::HasClampViolation` (tô mặt cảnh báo đỏ `#EF4444FF`) và `VerifierLoop` bắt đúng lỗi DFM xưởng; thử cắt ngàm hai ống song song không giao nhau trả đúng mã lỗi `ERR_PARALLEL_TUBES`, không sập Worker.

### `W1-T4`: Bắt Ngoại Lệ OCCT `Standard_Failure` Thật Qua `-fwasm-exceptions` & Chặn Tràn Biên C ABI Không Làm Sập Worker
- **Positive & Adversarial Controls:**
  1. Gọi `tc_verify_wasm_eh_guard(instance)` từ `Node.js`: bắt buộc trả về **`1`** — chứng minh cả hai điều kiện: (a) OCCT được biên dịch **không có `-DNo_Exception`** nên `gp_Dir(0,0,0)` thực sự ném `gp_VectorWithNullMagnitude`, và (b) ngoại lệ kế thừa `Standard_Failure` tháo ngăn xếp phần cứng `-fwasm-exceptions` xuyên qua `libTKernel.a` có đầy đủ RTTI mà không rơi vào `unreachable`.
  2. Gửi liên tiếp các yêu cầu RPC và đối số biên bất lợi kích hoạt ngoại lệ/chốt chặn trong OCCT & C ABI (`Shell` bề dày vượt kích thước vật, biên dạng tự cắt suy biến, JSON hỏng cú pháp `-32700`, Notification không có `"id"` trả đúng `0` byte, `tc_alloc(0)` & `tc_alloc(0x80000000)` trả `0`, `tc_stl_stream_push` với `chunkByteLen = 0xFFFFFFF0` bị chặn trước phép cộng `24 + chunkByteLen`, khung `TCSB` cắt cụt `< 24` byte `ERR_TCSB_TRUNCATED` / sai FourCC `ERR_TCSB_BAD_MAGIC`), sau đó gọi ngay `workspace.stage_or_commit(..., stageMode="GhostPreview", returnSceneTcms=true)` trên cùng `instance`: xác nhận Worker vẫn sống khỏe 100% và sinh ra mục `"GPRE"` hợp lệ.

### `W1-T5`: Xuất Toàn Bộ Trong RAM (`.tcproj`, `TCMS v1`, `STEP`, `DXF`, `Ortho PNG`) & Đối Xứng `stateHash` `100%`
- **Positive Controls:**
  1. **Đối xứng tuyệt đối `.tcproj` & `stateHash`:** Gọi `workspace.serialize` (`schemaVersion: 3`) trên cả `Wasm` và `tubecad_worker.exe` x64 sau cùng kịch bản thiết kế hỗn hợp (Sketch nghiêng `37°` + Bracket `B1` có lỗ/bo cạnh + Bản mã phẳng `B2` + Khung ống `T1, T2` đã cắt ngàm):
     - Khẳng định **`wasmSerialize.stateHash === x64Serialize.stateHash`** (khớp 100% từng ký tự SHA-256!).
     - Nạp chéo `projectJson` xuất từ `Wasm` vào `tubecad_worker.exe` x64 (và chiều ngược lại từ `x64` vào `Wasm`) qua `workspace.load`: `stateHash` sau khi nạp lại vẫn khớp tuyệt đối 100%!
  2. **Kiểm định cấu trúc gói `TCMS v1` Không Sao Chép:** Kiểm tra `(tc_take_binary_frame_ptr(instance) & 7) === 0`, `magic === "TCMS"`, mọi `TcmsSectionEntry.byteOffset % 8 === 0`, mọi mảng con `float32/uint32` căn lề `4-byte` (tạo trực tiếp `new Float32Array(ab, off, len)` và `new Uint32Array(ab, off, len)` không ném `RangeError`), khối hộp phẳng có `0` nét chéo tam giác giả trong `"BEDG"`, khối trụ kín có `0` cạnh seam dọc thân, và `workspaceStateHash64` khớp với `x64`.
  3. **Xuất `STEP AP214` trong RAM (`workspace.export_step_bytes` $\rightarrow$ `TCEX v1`, `formatEnum == 1`):** Giải mã đầu mục `16-byte` `"TCEX"`, xác nhận `rpcRequestId` khớp yêu cầu, nội dung ISO-10303-21 hợp lệ đơn vị `MM` chứa đủ cả thân đặc (`B1, B2`) lẫn thanh ống (`T1, T2`), `exportedBodyCount` bằng `x64` và `totalVolumeMm3` lệch `<= 1e-6`.
  4. **Xuất `Flat DXF R12 1:1` trong RAM (`workspace.export_dxf_bytes` $\rightarrow$ `TCEX v1`, `formatEnum == 2`):** Trên tấm phẳng `B2`, xác nhận chuẩn `AC1009` + `$INSUNITS` = `4` (`mm`), khớp `thicknessMm`, `outerEntityCount`, `holeLoopCount` với `x64`.
  5. **Kết xuất `CpuOrthoIdShader` thuần CPU + SIMD128 trong Wasm (`workspace.capture_snapshot` với `includeOrthoQuadPngBase64: true`):** Xác nhận giải mã Base64 ra ảnh PNG hợp lệ (`\x89PNG\r\n\x1a\n`, kích thước `1024 × 1024` đọc từ chunk `IHDR`) kèm mảng nhãn Set-of-Mark `placedSomHandles` không rỗng (`0` chạm đĩa!).
- **Negative Controls:**
  1. Gọi `workspace.export_dxf_bytes` trên khối gá 3D không phẳng: trả đúng lỗi `ERR_NOT_A_FLAT_PLATE`.
  2. Cố gọi `workspace.load` truyền đường dẫn tệp ngoài vùng cát (`projectPath: "C:/Windows/win.ini"` hoặc `"/etc/passwd"`): bị chặn ngay bằng mã lỗi **`ERR_WS_HOST_FS_DISABLED`**.

### `W1-T6`: Nạp Trượt Thực Chiến `PG1_aligned.stl` (`366.4 MB` / `7.33M` Tam Giác) Trong Trần Bộ Nhớ `wasm32`
- **Positive Controls:**
  1. Đọc từng lát `16 MiB` (`16,777,216` bytes, tổng cộng `23` mảnh) từ tệp thật [PG1_aligned.stl](../../PG1_aligned.stl) (`366,432,134` bytes) bằng luồng đọc tệp trên `Node.js` (mô phỏng chính xác `File.slice(off, off + 16 MiB)` của trình duyệt), chép qua **duy nhất 1 vùng đệm tái sử dụng** `scratchPtr = tc_alloc(24 + 16*1024*1024)` và đẩy bằng `tc_stl_stream_push` $\rightarrow$ chốt bằng `scan.stream_finish(buildBvh: true, returnStlLodTcms: true)`:
     - Khẳng định `triangleCount === 7328641`.
     - Khẳng định mã băm luồng FNV-1a **`contentDigest64 === "c9a5efa46480b016"`** (khớp từng bit với `0xc9a5efa46480b016` trên Windows x64!).
     - Khẳng định **`vertexReallocCount === 0`** (`0` lần cấp phát lại `std::vector<float>`).
     - Khẳng định `bvhBuilt === true` (`ScanBvh` đơn luồng dựng thành công không ném lỗi `std::thread`), gói `TCMS v1` trả về có mục `"SLOD"` hợp lệ (`stlLodTriangleCount <= 250000`), và thực hiện truy vấn giải tích `scan.query_analytic` (`raycast` / `live_section`) trên `PG1_aligned.stl` trả kết quả khớp `x64`.
     - Khẳng định đỉnh dung lượng bộ nhớ tuyến tính Wasm **`Module.HEAPU8.byteLength <= 1,288,490,188` bytes (`<= 1.20 GiB`)** — nằm gọn gàng dưới trần `wasm32` (`2 GiB / 4 GiB`) và an toàn tuyệt đối trong quỹ `> 4.0 GB` RAM trống của máy!
- **Negative Controls:**
  1. **Chốt chặn trần ngân sách `wasm32` (`ERR_STL_BUDGET_EXCEEDED`):** Gửi đầu mục Binary STL `84` byte giả lập khai báo `declaredTris = 60,000,000` (vượt ngưỡng mặc định `25,000,000` tam giác trên `sizeof(size_t) == 4` của `StlStreamOptions`): bị chặn ngay tại mảnh đầu tiên với mã **`ERR_STL_BUDGET_EXCEEDED`**, dung lượng `Module.HEAPU8.byteLength` không tăng (`0` cấp phát mảng đỉnh).
  2. **Chốt chặn luồng cắt cụt & dư byte cuối:** Kiểm tra đủ `ERR_STL_UNEXPECTED_EOF` (thiếu byte khi gọi `scan.stream_finish`) và `ERR_STL_TRAILING_BYTES` (đẩy vượt `totalFileBytes`).

### `W1-T7`: Cổng Zero-Regression Trên `Desktop Pro` (`89/89` CTest Release & Guardrails)
- Biên dịch lại và chạy trọn bộ kiểm thử tuần tự trên cây build Desktop hiện hữu `out/vscode-build` để chứng minh việc thêm nhánh `if(EMSCRIPTEN)` và `src/wasm/` hoàn toàn không gây ảnh hưởng phụ lên `TubeCAD.exe` hay `tubecad_worker.exe`:
  ```powershell
  & "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release
  & "C:/Program Files/CMake/bin/ctest.exe" --test-dir out/vscode-build -C Release --output-on-failure
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1
  ```
  - Kết quả bắt buộc: **`89/89` bài `CTest` Release PASS (`100%`)** và **`check_guardrails.ps1` Exit `0`** (`0` vi phạm, `32` ratchets không đổi, `MainWindow.cpp = 380` dòng).

---

## 4. Trình Tự Thực Thi Chuẩn Hóa Khi Được Phê Duyệt & Danh Sách Điểm Chốt

Ngay sau khi người dùng phê duyệt đặc tả đóng băng `SPEC_WEB_P1.md` này, quá trình triển khai `Web-P1` sẽ thực thi tuần tự qua 5 bước có checkpoint độc lập:

1. **Bước 1 (`W1-1`):** Tạo bộ script `tools/wasm-build/{Enter-WasmEnv.ps1, Build-WasmSdk.ps1, compress_wasm_brotli.mjs}`, lọc sạch `WindowsApps` trước khi cài cô lập `emsdk 3.1.56` (`activate --embedded`) + `Node.js v22.14.0 LTS` + `Ninja 1.12.1` vào `out/wasm-sdk/toolchain/`, chạy bài test khói `probe_abi_eh_simd` (`3s`, chốt `wasmMaxMemoryBytes`) và đóng dấu `state/W1-1-toolchain.ready.json`.
2. **Bước 2 (`W1-2`):** Sao chép sạch header `Eigen 3.4.0` sang `out/wasm-sdk/install/eigen3/`; tải nông `qtbase` `v6.8.3`, cấu hình qua `emcmake` và biên dịch tĩnh `Qt6::Core` (`-DFEATURE_wasm_exceptions=ON -DFEATURE_wasm_simd128=ON -DFEATURE_thread=OFF -DFEATURE_temporaryfile=ON`) bằng `QT_HOST_PATH` + `QT_HOST_PATH_CMAKE_DIR` nội bộ (`ninja -j3`, `link=1`), kiểm định `libQt6Core.a` + `_cmake_import_check_files_for_*` + `qconfig.h`/`qtcore-config.h` + `build.ninja` và đóng dấu `state/W1-2-qtcore-wasm.ready.json`.
3. **Bước 3 (`W1-3`):** Tải nông `OCCT` `V7_9_0`, cấu hình qua `emcmake` và biên dịch tĩnh headless (`INSTALL_DIR_LAYOUT=Unix`, `BUILD_RELEASE_DISABLE_EXCEPTIONS=OFF`, `BUILD_MODULE_Visualization=OFF`, `BUILD_ADDITIONAL_TOOLKITS="TKService;TKV3d;TKVCAF"`, tắt sạch 14 ngoại vi đồ họa, `ninja -j3`, `link=1`; sẵn sàng `Fallback W1-3A` 27-toolkit closure), kiểm định đủ **27 tệp `libTK*.a` bắt buộc**, xác nhận vắng mặt `No_Exception` cùng 6 thư viện OpenGL/VTK/Draw, và đóng dấu `state/W1-3-occt-wasm.ready.json`.
4. **Bước 4 (`W1-4`):** Hiện thực `cmake/TubeCADWasm.cmake` (khử `FETCH=1`/`MAX_WEBGL_VERSION=2` trên `Qt6::Platform`, nạp OCCT đúng thứ tự topo `Foundation..Modeling -> Visualization -> OCAF -> DataExchange`), `src/wasm/{CMakeLists.txt, TubeCadKernelWasmAbi.h, TubeCadKernelWasmAbi.cpp}` (`SUFFIX ".mjs"`, `--no-entry`, 15 hàm C ABI có chốt chống tràn 32-bit) và 4 dòng rẽ nhánh `if(EMSCRIPTEN)` trong `CMakeLists.txt` gốc; biên dịch `tubecad_kernel.{mjs,wasm}`, nén tĩnh `.wasm.br` kiểm đối chứng SHA-256, đóng dấu `state/W1-4-kernel-wasm.ready.json` và `sdk-wasm-manifest.json`.
5. **Bước 5 (`Nghiệm thu TDD Đối xứng & Desktop Regression`):** Viết và chạy mới trọn bộ `tests/Wasm/run_wasm_symmetry_suite.mjs` (`W1-T1..W1-T6` PASS 100% đối xứng giữa `Node.js Wasm` và `tubecad_worker.exe` x64, gồm cả `tc_verify_slvs_fatal_recovery`, `tc_verify_wasm_eh_guard` và luồng thật `PG1_aligned.stl` `366.4 MB` khớp `0xc9a5efa46480b016`), chạy lại `89/89` `CTest` Release + `check_guardrails.ps1` (`W1-T7` Exit `0`), lưu đầy đủ nhật ký vào `debug_output/web-p1/` và cập nhật trạng thái dự án.

---

## 5. Hồ Sơ Bằng Chứng Nghiệm Thu Thực Tế (`Verification Record — 2026-12-01`)

### 5.1. Sản Phẩm Đóng Gói & Checkpoints Idempotent (`W1-1` $\rightarrow$ `W1-4`)
- **Manifest đóng băng toàn cục:** [sdk-wasm-manifest.json](../../out/wasm-sdk/sdk-wasm-manifest.json) (`Build-WasmSdk.ps1 -Step All` kiểm chứng idempotent `[SKIP W1-1..W1-4: VERIFIED READY]` tại [idempotent_skip_check.log](../../debug_output/web-p1/idempotent_skip_check.log), tổng dung lượng `out/wasm-sdk/` đạt **`3.00 GB <= 7.20 GB`**; `0` tệp bị xóa, `~626.14 MB` thư mục build trung gian `out/wasm-sdk/b/*` & `toolchain/downloads/` giữ nguyên theo `brand-global.md`).
- **4 Checkpoints trạng thái:** [W1-1-toolchain.ready.json](../../out/wasm-sdk/state/W1-1-toolchain.ready.json) (`emsdk 3.1.56`, `Node v22.14.0`, `Ninja 1.12.1`, `wasmMaxMemoryBytes = 4294967296`), [W1-2-qtcore-wasm.ready.json](../../out/wasm-sdk/state/W1-2-qtcore-wasm.ready.json) (`Eigen 3.4.0` + `libQt6Core.a` `15,424,726 B`), [W1-3-occt-wasm.ready.json](../../out/wasm-sdk/state/W1-3-occt-wasm.ready.json) (`OCCT 7.9.0` `27/27` `libTK*.a`, `0` `No_Exception`, `0` OpenGL/VTK/Draw), [W1-4-kernel-wasm.ready.json](../../out/wasm-sdk/state/W1-4-kernel-wasm.ready.json).
- **Sản phẩm bàn giao tại `out/wasm-sdk/dist/`:**
  - [tubecad_kernel.mjs](../../out/wasm-sdk/dist/tubecad_kernel.mjs): `148,198` bytes (`SHA-256: 0f3477fff138c05cda403d85684fa6c564b4a8acf0b497ceae788ebb6f1d095e`, `-sENVIRONMENT=web,worker,node`, `0` top-level `'module'` import, `0` `emscripten_fetch`/WebGL glue).
  - [tubecad_kernel.wasm](../../out/wasm-sdk/dist/tubecad_kernel.wasm): `28,975,939` bytes (`27.634 MiB`, `SHA-256: 8c39bc3f78b2d7c5d82619fc5a811602f42885919a8fa5f3666193ce6e7579de`).
  - [tubecad_kernel.wasm.br](../../out/wasm-sdk/dist/tubecad_kernel.wasm.br): **`6,043,471` bytes (`5.764 MiB <= 12.0 MiB`**, tỷ lệ nén Brotli `q=11` `20.86%`, round-trip SHA-256 verified, `SHA-256: 4af6cb2f4e8408dbfd9b71be8e3014406655920ec837691fb8a46e1667da8b37`).
  - [tubecad_kernel.d.ts](../../out/wasm-sdk/dist/tubecad_kernel.d.ts): `3,907` bytes (`SHA-256: 2d343ffb4cb3460cdd8ed94db3c9b0968750700de4c350a89edb90dc918ceca9`).

### 5.2. Kết Quả Bộ Kiểm Thử Nghiệm Thu `W1-T1..W1-T7` (`100% PASS`)
- **Báo cáo JSON & Nhật ký `W1-T1..W1-T6` (`105.94s`, `0` orphan workers):** [wasm_symmetry_suite_report.json](../../debug_output/web-p1/wasm_symmetry_suite_report.json) · [wasm_symmetry_suite.log](../../debug_output/web-p1/wasm_symmetry_suite.log) · [w1_t1_t6_symmetry_suite.log](../../debug_output/web-p1/w1_t1_t6_symmetry_suite.log)
  - **`W1-T1` (`SolveSpace` nghiêng `37°` & `SlvsFatalErrorException`):** `maxSolvedDiffMm = 0.000e+0`, `conflictIds = [6, 13]` khớp `100%`, `tc_verify_slvs_fatal_recovery == 1` (`SlvsLinearArena == 0 B` rò rỉ).
  - **`W1-T2` (`Extrude UpToStl` + `Fillet R3.0` `TopoRef v2`):** `volWasm = 131,476.580 mm³`, `volRelErr = 4.427e-16 <= 1e-6`, `R_total = 10.0`, `0` tham chiếu gãy sau khi sửa feature cha.
  - **`W1-T3` (`BentTube Ø48.3×3.0` + `45°` `2-Click Laser ID Notch`, Góc cạn `10.1°` & Nhánh rộng hơn Header / Lệch tâm):** `penetrationMm = 0.000 mm`, **`tubeVolRelErr = 3.903e-9 <= 1e-6`**, **`shallow10.1RelErr = 8.172e-9 <= 1e-6`**, **`partialOverlapRelErr = 1.446e-11 <= 1e-6`** kèm khớp `100%` `stateHashAfter` trên cả nhánh rộng hơn header (`Ø50.8 -> Ø38.1` ở `60°` & `45°`) và nhánh lệch tâm `+8 mm` (nhờ tách mặt cắt Laser 4 trục trong [TubeNotchRadialMath.cpp](../../libs/TubeCAD.TubeCore/src/TubeNotchRadialMath.cpp) thành `8` cung `45°` cho giao toàn phần và các cung đối xứng tâm `<= 2` bước tách đúng ranh giới `hit/miss` cho giao một phần), `developedLengthMm = 737.765 mm`, `HasClampViolation` & `ERR_PARALLEL_TUBES` / `ERR_TUBES_DO_NOT_INTERSECT` PASS.
  - **`W1-T4` (`-fwasm-exceptions` `Standard_Failure` & C ABI Boundary Guards):** `tc_verify_wasm_eh_guard == 1` (kiểm định ngoại lệ phần cứng xuyên cả `TCollection_AsciiString::Split` trong `libTKernel.a` lẫn `gp_Vec::Angle` / `gp_Trsf::SetScale` trong `libTKMath.a`), chặn sạch tràn biên bộ nhớ tuyến tính `__builtin_wasm_memory_size(0)` (`0xFFFFFFF0` & `heapEnd - 8`, `0` trap), khung `TCSB` hỏng, `100x` chu kỳ `create/commit/destroy` `0 B` rò rỉ, ngoại lệ `Shell`/`Extrude` suy biến và giữ sống `GhostPreview` `"GPRE"` (`504` tam giác).
  - **`W1-T5` (Đối xứng `100%` `.tcproj` `stateHash`, Xuất trong RAM & VM Browser Worker + `IDBFS` `/workspace`):** `stateHash = 5d8cd9eb4f53b431db9b48f1` khớp từng ký tự giữa `Wasm` và `x64` (kể cả nạp chéo hai chiều và ghi/đọc qua `IDBFS` `FS.syncfs(false/true)` trong VM ES Module Worker cô lập không có `Node` globals), `STEP = 363,660 B`, `Flat DXF R12 = 785 B`, `CpuOrthoIdShader PNG = 1024×1024` (`35` nhãn SoM), chặn đúng `ERR_NOT_A_FLAT_PLATE` & `ERR_WS_HOST_FS_DISABLED`.
  - **`W1-T6` (`PG1_aligned.stl` `366.4 MB` / `7,328,641` tam giác, Luồng hủy dở & Nạp đè trực tiếp trong `wasm32`):** Nạp `22` mảnh `16 MiB` qua `1` vùng đệm tái sử dụng trong **`10.95s`**, khớp `contentDigest64 = "c9a5efa46480b016"`, `vertexReallocCount = 0`, **`peakHeap = 957.50 MiB <= 1,228.8 MiB` (`1.20 GiB`)** xuyên suốt cả `4` chu kỳ hủy dở luồng `PG1` + `workspace.load({})` lẫn nạp đè trực tiếp `PG1_aligned.stl` lần 2 không qua `workspace.load`, `SLOD = 203,861` tam giác, `raycast` & `live_section` (`415` vòng) khớp `x64`, chặn đúng `ERR_STL_BUDGET_EXCEEDED` (`0 B` tăng heap), `ERR_STL_UNEXPECTED_EOF` & `ERR_STL_TRAILING_BYTES`.
- **Cổng Không Hồi Quy Desktop `W1-T7` (`out/vscode-build` Release):**
  - Build Release Exit `0`: [desktop_build_release.log](../../debug_output/web-p1/desktop_build_release.log)
  - Full `CTest` Release **`89/89` PASS (`100%`, `422.72s`)**: [ctest_full_89_of_89_release.log](../../debug_output/web-p1/ctest_full_89_of_89_release.log) · [w1_t7_ctest_89_of_89.log](../../debug_output/web-p1/w1_t7_ctest_89_of_89.log)
  - Architecture Guardrails **Exit `0`** (`676` file C++, `32` ratchets bất biến, `MainWindow.cpp = 380` dòng, `0` vi phạm): [guardrails_web_p1.log](../../debug_output/web-p1/guardrails_web_p1.log) · [w1_t7_guardrails.log](../../debug_output/web-p1/w1_t7_guardrails.log)
