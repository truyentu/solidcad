# Hướng Dẫn Đóng Gói, Triển Khai & Chạy Thực Địa — TubeCAD `v1.1.0-wave2-web-p4`

- **Phiên bản / Tag Git:** `v1.1.0-wave2-web-p4` (commit `3271af03af9bda184246f5d2f283b58c019567d1` trên nhánh `milestone/wave1-surface-subd`)
- **Ngày đóng gói & nghiệm thu thực địa:** `2026-12-08`
- **Thư mục gói phát hành:** `out/release/v1.1.0-wave2-web-p4/`
- **Script tự động hóa tái lặp:**
  - Đóng gói sạch: `powershell -NoProfile -ExecutionPolicy Bypass -File tools/release/Package-TubeCADRelease.ps1 -Version v1.1.0-wave2-web-p4`
  - Chạy kiểm chứng Field Pilot: `powershell -NoProfile -ExecutionPolicy Bypass -File tools/release/Run-FieldPilot.ps1`

---

## 1. Thành Phần Bộ Phát Hành (`out/release/v1.1.0-wave2-web-p4/`)

| Gói phân phối | Đường dẫn / Archive | Quy mô & Mã toàn vẹn |
|---|---|---|
| **Web Lite Static / Offline PWA** | `web-lite/` (`16` file sạch, `0` chunk cũ) · `TubeCAD-WebLite-v1.1.0-wave2-web-p4.zip` (`16.33 MiB`) | Active gzip: **`329.75 KiB`** · `tubecad_kernel.wasm.br`: **`6,882,972 B`** · `SHA-256 (.wasm)`: `5eda9b068ef0a22f0eafaab08173dfec350538767902ee71aee501c14c434f84` · `SHA256SUMS.txt` (`15/15` OK) |
| **Desktop Pro Portable (Win64)** | `desktop-pro/` (`127` file: `TubeCAD.exe`, `tubecad_worker.exe`, `106` DLL, Qt plugins `platforms/` + `styles/`, `ai-sidecar/`, `Start-CompanionWorker.{ps1,cmd}`) · `TubeCAD-DesktopPro-win64-v1.1.0-wave2-web-p4.zip` (`63.97 MiB`) | `TubeCAD.exe`: `14,413,824 B` (`c93684e8...`) · `tubecad_worker.exe`: `7,728,640 B` (`cb375678...`) · `SHA256SUMS.txt` (`126/126` OK) |
| **Release Manifest** | `release-manifest.json` | Khóa commit, tag, dung lượng và toàn bộ SHA-256 đối soát |

---

## 2. Cách Triển Khai & Chạy Thực Địa

### 2.1. Chạy `TubeCAD Web Lite` trên máy cá nhân / mạng LAN nhà xưởng (Zero-Install)
1. Giải nén `TubeCAD-WebLite-v1.1.0-wave2-web-p4.zip` vào thư mục bất kỳ trên Windows.
2. **Chạy cục bộ 1 máy:** Nháy đúp **`Start-WebLiteServer.cmd`** — máy chủ PowerShell thuần (không cần Node/Python) mở ngay `http://127.0.0.1:4173/` và tự động đàm phán `.wasm.br` (`6.88 MB` thay vì `32.86 MB`).
3. **Chia sẻ trong mạng LAN xưởng:** Chạy PowerShell (Run as Administrator cho cổng HTTP.sys):
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\Start-WebLiteServer.ps1 -BindHost 0.0.0.0 -Port 4173
   ```
   Các máy trong xưởng truy cập `http://<IP_MÁY_CHỦ>:4173/`. Sau lần tải đầu tiên, Service Worker (`tubecad-wasm-5eda9b068ef0a22f`) lưu đệm cục bộ và cho phép bấm biểu tượng **Install App (PWA)** để chạy hoàn toàn **Offline**.
4. **Đẩy lên Hosting tĩnh (Cloudflare Pages / Netlify / GitHub Pages):** Tải nguyên thư mục `web-lite/` (đã kèm sẵn file `_headers` chuẩn `application/wasm` & `Cache-Control: immutable`, **không cần cấu hình `COOP`/`COEP`**).

### 2.2. Chạy `TubeCAD Desktop Pro` (Portable Win64) & Companion Worker cho Scan lớn (`> 500 MB`)
1. Giải nén `TubeCAD-DesktopPro-win64-v1.1.0-wave2-web-p4.zip` (chạy độc lập 100%, không cần cài Visual Studio hay SDK).
2. **Mở bản Desktop đầy đủ:** Nháy đúp **`TubeCAD.exe`**.
3. **Tăng tốc Web Lite với file STL rất lớn (`366 MB – 4 GB`):**
   - Nháy đúp **`Start-CompanionWorker.cmd`** trong `desktop-pro/` (mặc định lắng nghe `127.0.0.1:9180`, tự sinh token ngẫu nhiên 32 ký tự hex và cho phép Origin `http://127.0.0.1:4173`).
   - Sao chép chuỗi `ws://127.0.0.1:9180/?token=...` in ra màn hình.
   - Trên thanh trên cùng của Web Lite, bấm nút **`🟢 Wasm Offline`** → dán chuỗi URL vào hộp thoại → bấm **`Connect & Live Handoff`**. Trạng thái chuyển sang **`⚡ Local WS (16-Thread)`**, sử dụng trực tiếp bộ dựng `ScanBvh` 16 luồng native x64 mà không bị giới hạn RAM trình duyệt.

### 2.3. Kết nối Live AI Co-Pilot với API Key thật (Zero-Backend BYOK)
1. Nhấn **`Ctrl+K`** trên Web Lite (hoặc nút **`✨ AI Co-Pilot (Ctrl+K)`** góc trên phải) → bấm **`⚙ Key & Options`**.
2. Chọn nhà cung cấp:
   - **`Google Gemini`** · **`OpenAI`** · **`Anthropic`** · **`OpenRouter`**: dán API Key cá nhân, giữ mặc định **`Session-Only [Default · Tab Ephemeral]`** (key tự hủy ngay khi đóng tab; tuyệt đối không gửi qua máy chủ TubeCAD). Nếu dùng máy xưởng cố định, có thể chọn chế độ mã hóa `AES-GCM` cục bộ.
   - **`Ollama (Local / LAN)`**: chạy `Ollama` trên máy cá nhân kèm biến môi trường `OLLAMA_ORIGINS=http://127.0.0.1:4173` (hoặc domain Web Lite của bạn) và đặt Endpoint `http://127.0.0.1:11434/v1`.
3. Bấm **`🔌 Test Connection`** để xác thực kết nối trực tiếp trước khi chạy prompt.

---

## 3. Kết Quả Nghiệm Thu Field Pilot Thực Địa (`debug_output/release-pilot/v1.1.0/`)

Mọi bài kiểm tra dưới đây được chạy trực tiếp trên **gói phát hành đã đóng gói** (không dùng `vite dev`, không dùng `out/vscode-build` trên `PATH`):

| Hạng mục Pilot | Kết quả đo thực tế | Bằng chứng |
|---|---|---|
| **Brotli `.wasm.br` Negotiation** | `200 OK` · `Content-Encoding: br` · **`6,882,972 B`** truyền qua mạng (giảm **79%** so với `32.86 MB` thô) | `field-pilot-report.json` |
| **Packaged Web Lite Cold Boot** | **`849 ms`** tổng (`WASM init 571 ms`), `0` 404, `0` lỗi console/page | `field-pilot.log` |
| **Offline PWA Reload** | Service Worker `tubecad-wasm-5eda9b068ef0a22f` active → cắt mạng hoàn toàn (`setOffline(true)`) reload chỉ **`507 ms`**, `0` lỗi | `field-pilot-report.json` |
| **Real `PG1_aligned.stl` (`366.4 MB` / `7,328,641` tris)** | Live Handoff `wasm-worker -> local-ws` (standalone `desktop-pro/tubecad_worker.exe`) → stream `16 MiB` chunks + dựng `ScanBvh` + render WebGL2 trong **`14.99 s`** | `01_pilot_pg1_366mb_packaged_localws.png` |
| **Offline WASM Interactive CAD Smoke** | Chuyển mạch ngược `local-ws -> wasm-worker` → tạo `SM1: SheetBracket` + `Fold Sim 50%` (`Z 21.0 mm`, `Clear`) → `B1: AutoQuadWrap` (`192q`) + `Zebra H` + mở `Ctrl+K BYOK Settings` (`0` lỗi console/HTTP) | `02_pilot_sheetmetal_foldsim_packaged_wasm.png`, `03_pilot_surface_zebra_byok_packaged_wasm.png` |
| **Standalone Desktop Pro (Clean `System32` PATH)** | `SHA256SUMS`: **`15/15`** Web Lite + **`126/126`** Desktop Pro OK; `tubecad_worker.exe --mode export-ai-schema` EXIT `0` (`featureCount=17`); `TubeCAD.exe` khởi chạy ổn định (`83.8 MiB`, `0` thiếu DLL) | `standalone-ai-schema.json` |

---

## 4. Bản Vá Thực Địa `v1.1.1-wave2-web-p4` (Tối Ưu `HLR` Trên NURBS/Sub-D + `Cancel` UX)

- **Phát hiện từ Live Computer-Use Test trên Chrome thật (`v1.1.0`):** Khi cảnh đã có lưới NURBS dày (`B1: AutoQuadWrap 192q`) và bật `Visual QA`, phép `HLRBRep_Algo` ($O(N^2)$) chạy `> 20 s` trên WASM đơn luồng, đồng thời `cancelActiveRun()` chưa ghi dòng `"Cancelled by user."` vào hộp trace.
- **Vá gọn (thuần TS, `0` C++, mọi file `<= 450` dòng):**
  - `BrowserCopilotOrchestrator.ts` (`398 L`) & `MockDeterministicProvider.ts` (`392 L`): Tự động bỏ qua `includeHlrSvg` khi cảnh/giao dịch có bề mặt NURBS/Sub-D hoặc `>= 60` mặt B-Rep (trừ khi `require_hidden_lines: true`), giữ nguyên `2×2 Ortho SoM PNG` thuần CPU siêu nhanh.
  - `CopilotController.ts` (`418 L`) & `CopilotCtrlKPalette.ts` (`384 L`): Ghi rõ `"Cancelled by user."` khi hủy, khóa preset chip lúc đang bận, đổi nhãn nút sang `⏳ Verifying… (Cancel)`.
- **Kết quả đo thực địa `v1.1.1` (`out/release/v1.1.1-wave2-web-p4/`, `debug_output/release-pilot/v1.1.1/`):**
  - FULL Vitest **`20/20`** (`81 passed | 1 skipped`), `W4T4b` bài test `192q AutoQuadWrap + Sub-D Fairing + Thicken`: **`2.44 s`** (trước đó nghẽn `> 30 s`).
  - Playwright WebGL2 E2E **`5/5`** (`w2_t6`, `w4_t4`, `w4_t4b`, `w4_t5`, `w4_t5b`, `2.6 m`, `0` lỗi).
  - Field Pilot `v1.1.1` **100% PASS**: active gzip **`330.19 KiB`**, Brotli `.wasm.br` `6,882,972 B`, Cold Boot `1,158 ms`, Offline PWA reload `835 ms`, `PG1_aligned.stl` (`366.4 MB` / `7.33M` tris) **`19.59 s`**, và **`Ctrl+K` `+ Sub-D Fairing + Thicken` ngay trên cảnh `192q AutoQuadWrap` chỉ `4.53 s`** (`✓ DFM Verified R=10.0`, `0` console/page/HTTP errors — `04_pilot_copilot_ghost_on_192q_nurbs_packaged.png`).
