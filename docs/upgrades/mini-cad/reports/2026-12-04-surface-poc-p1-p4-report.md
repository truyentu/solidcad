# Báo cáo Tổng kết Thực nghiệm — Trình tự A: Headless POC Surface/Sub-D & Scan Retopo (Slice P1 → P4 trên `PG1_aligned.stl`)

- **Ngày thực hiện & kiểm toán phản biện:** 2026-12-04 (đã qua vòng kiểm toán phản biện & tái kiểm chứng tươi toàn bộ 137/137 CTest + full-LTO Emscripten 3.1.56 WASM)
- **Phạm vi:** 100% Headless (Layer 1 `TubeCAD.SubDCore` + Layer 2 `TubeCAD.SurfaceBRep`), cô lập hoàn toàn khỏi UI / Ribbon / Viewer / Web Lite / Desktop SDK.
- **Kế hoạch tham chiếu:** [2026-12-04-surface-poc-p1-p4-plan.md](../plans/2026-12-04-surface-poc-p1-p4-plan.md)
- **Tài liệu nguồn:** `K-REQ-01..K-REQ-08` ([Nhịp 1](../research-power-surfacing-workflow-and-kernel-reqs-2026-12-04.md)), khảo sát kernel & ROI `PG1_aligned.stl` ([Nhịp 2](../research-surface-kernel-survey-and-roi-2026-12-04.md)).

---

## 1. Tóm tắt Điều hành & Xác minh Bất biến Kiến trúc

Toàn bộ 4 chặng **Slice P1 → P4** đã hoàn tất, được kiểm toán phản biện sâu (vá toàn bộ lỗi đo ảo `measureDeviationVsLimit` bỏ sót vùng EV endcap, lỗi phân loại crease theo ngưỡng cứng `20°`, lỗi tự kẹp BVH 1-ring trong `SubDCageThickener`, lỗi gập quad trong `ShrinkWrapSolver`, lỗi SEH crash `ChFi3d_Builder` khi fillet fail, lỗi dead-code elimination trong WASM probe, và nâng cấp `OcctEvG1Refiner` sang công thức Point-to-Plane + Scale-Invariant $G^1$ + 1-Step UV Alignment), chạy thực nghiệm tươi trên lưới scan thực `PG1_aligned.stl` (`366.4 MB`, `7,328,641` tam giác) cho cả **ROI A (`-Z`, ốp hông chính)** và **ROI B (`+Z`, kiểm chéo)**, biên dịch & chạy thật trọn bộ P1–P3 trên **Emscripten 3.1.56 WebAssembly**, và chạy benchmark A/B out-of-process với **`quadwild-bimdf v0.0.2`**.

### Kiểm chứng Bất biến Bắt buộc (Fresh Evidence)

| Bất biến | Yêu cầu | Kết quả đo tươi | Trạng thái |
|---|---|---|---|
| `src/app/MainWindow.cpp` | `== 380` dòng, `0` sửa UI | **`380` dòng** (`0` dòng chạm UI/Ribbon/Viewer/Web Lite) | **PASS** |
| `FeatureRegistry::allDefinitions().size()` | `== 17` | **`17`** (xác minh trong lượt chạy tươi 137/137 CTest) | **PASS** |
| `check_guardrails.ps1` | `0` vi phạm, `0` tăng `oversizedFileRatchet` | **PASS: `0` vi phạm / `984` file C++**, `32` ratchet giữ nguyên, `0` legacy VTK ([guardrails_final.log](../../../debug_output/surface-poc/guardrails_final.log)) | **PASS** |
| Prefix mới trong `guardrails_baseline.json` | Thêm `libs/TubeCAD.SubDCore/` & `libs/TubeCAD.SurfaceBRep/` | Đã đăng ký vào `strictNoGuiOrVtkPrefixes` (`0%` Qt/VTK) | **PASS** |
| Giới hạn kích thước file mới | `.h/.hpp <= 220`, `.cpp <= 550` | **37/37 file first-party đạt** (max `.h` = `113`, max `.cpp` = `545`) | **PASS** |
| Cấm `CompBezierSurfacesToBSplineSurface` 3 tham số | `0` lần gọi (bug OCCT 7.9.0 L215) | **`0` lệnh gọi/include** trên toàn bộ `TubeCAD.SurfaceBRep` | **PASS** |
| Cấm file/module `instant-meshes` dính `tbb::task` / `std::thread` | Cấm `bvh.cpp`, `ext/pss`, `Optimizer`, `batch.cpp`, `meshio.cpp` | **`BannedIMFiles = 0`**, bọc `ScanBvh` + shim TBB/WASM 175 dòng | **PASS** |
| Solver thưa `Eigen` | Thuần `EIGEN_MPL2_ONLY` | Bật `PUBLIC EIGEN_MPL2_ONLY`, chỉ dùng `ConjugateGradient` & `SparseLU` | **PASS** |
| Production WASM baseline (`out/wasm-sdk/dist/tubecad_kernel.wasm`) | Không đụng chạm | SHA-256 `C3DB20DD3759E101...` giữ nguyên 100% | **PASS** |
| Lưu ý thư mục build | Prompt nêu `build/Release`, repo thật dùng `out/vscode-build` | `build/` là cache cũ từ host khác; toàn bộ build & CTest **`137/137`** chạy tươi trên **`out/vscode-build`** | **GHI NHẬN** |

---

## 2. Kết quả Slice P1 — `OpenSubdiv v3.8.0` + `SubDCage` + `OcctPatchBridge`

- **Vendor:** `PixarAnimationStudios/OpenSubdiv v3_8_0` (`tubecad_opensubdiv_cpu`, `47` `.cpp`, `0` dependency ngoài) tại `libs/TubeCAD.SubDCore/thirdparty/opensubdiv/`.
- **Kiến trúc cầu nối B-Rep:** Dựng trực tiếp `Geom_BSplineSurface` $C^2$ từ lưới pole đều `(M+3)×(N+3)` bằng **Boehm endpoint clamping** (`[4, 1, ..., 1, 4]`), ghép hình chữ nhật $M \times N$ tối đa bằng khớp chính xác **12 pole trùng** qua 4 phép xoay CCW (`OcctPatchPacking`) có bảo toàn tường minh cả `hardCreaseEdgeMask` lẫn `edgeBoundaryTag` (và truyền `edgeBoundaryTags` qua `subdivideUniformOnce`), phản xạ đủ **4 bit phantom boundary**, tách tường minh cạnh `Transition` tại `t = 0.5`, và **`OcctEvG1Refiner`** (1-step tangential Gauss-Newton UV alignment giữa `ENDCAP_BSPLINE_BASIS` và `Bfr::Surface<double>`, Point-to-Plane nội bộ + Scale-Invariant $G^1$ tangent-plane trên 48 DOF với neo tiếp tuyến cho 16 pole nội bộ — **0 tăng thêm face**).

### Kiểm thử Cấp Đơn vị (`SurfacePocP1Test`, `15.11 s` — PASS)

1. **Boehm Direct $C^2$ Clamping:** Sai số tối đa so với đánh giá B-spline chuẩn = **`1.47 × 10⁻¹⁴ .. 1.60 × 10⁻¹⁴ mm`** (machine epsilon).
2. **Mặt cong hở 20 quad (đủ 4 bit biên) + Regression `edgeBoundaryTag` & crease nông `15°`:**
   - `1-to-1 = 20` face → `Normal = 1` face (**giảm `-95.0%`**), `maxDev = 1.60 × 10⁻¹⁴ mm`, `BRepCheck = true`.
   - `edgeBoundaryTag` chặn gộp Face Packing chuẩn (`faces = 2`, `subdivideUniformOnce` truyền đủ `8` tag con); crease chủ ý góc nông `15°` được phân loại chính xác là crease (`creaseEdges = 2`, `maxSmoothG1 = 0.0°`).
3. **Hộp cong có Extraordinary Vertices (`12` EV valence 3 + `4` EV valence 5) + `12` cạnh Hard Crease `100%` (`V = 189,980 mm³`):**
   *(Đo bằng `measureDeviationVsLimit` lấy mẫu tường minh `(0.25,0.25), (0.5,0.5), (0.75,0.75)` sâu trong mọi ô EV endcap và `measureEdgeContinuityG1` lọc đúng `cage.edgeCreases()`)*

| Chế độ chuyển đổi | `1-to-1` Faces | `Normal` Faces | Giảm Face | **BRep-vs-Limit Max Dev (gồm EV)** | **EV G¹ Max** | **EV G¹ Mean** | `NbFreeEdges` | `BRepCheck` |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| `iso=2`, raw `ENDCAP_BSPLINE_BASIS` | 313 | 117 | -62.6% | `0.001156 mm` | `1.0476°` | `0.6040°` | 0 | `true` |
| `iso=3`, raw `ENDCAP_BSPLINE_BASIS` | 481 | 181 | -62.4% | `0.000857 mm` | `0.5064°` | `0.3009°` | 0 | `true` |
| **`iso=2` + `OcctEvG1Refiner` (Mặc định gọn nhẹ)** | 313 | **117** | **-62.6%** | **`0.001344 mm`** | **`0.2924°`** | **`0.1394°`** | **0** | **`true`** |
| **`iso=3` + `OcctEvG1Refiner` (Chính xác cực cao)** | 481 | **181** | **-62.4%** | **`0.000040 mm`** | **`0.0079°`** | **`0.0048°`** | **0** | **`true`** |

- **Khám phá kỹ thuật P1:** `ENDCAP_BSPLINE_BASIS` thuần vượt ngưỡng `<= 0.5°` ở cả `iso=2` (`1.048°`) lẫn `iso=3` (`0.506°`). Khi chuyển `OcctEvG1Refiner` sang công thức **1-Step UV Alignment + Point-to-Plane + Scale-Invariant $G^1$** (không cưỡng ép tốc độ tham số $C^1$ vốn xung đột với cơ sở riêng Bfr gần EV), góc $G^1$ giảm xuống **`0.292°` ngay tại `iso=2`** (đạt mục tiêu `<= 0.5°` mà không tăng face, tiết kiệm `35%` số face so với `iso=3`) và **`0.0079°` tại `iso=3`** (`0.04 µm` độ lệch tối đa).
- **Boolean Cut / Fillet / STEP Round-Trip trên hộp cong EV P1:**
  - `iso=2 + BfrG1Refined`: `Cut Ø8.5 mm` & `Fillet R=0.8 mm` (`39/39` cạnh sắc) **PASS**, `BRepCheck = true`.
  - `iso=3 + BfrG1Refined`: `Cut Ø8.5 mm` (`removed = 3,077.83 mm³`) & `Fillet R=0.8 mm` (`47/47` cạnh sắc) **PASS**, `BRepCheck = true`.
  - `STEP` round-trip ([p1_curved_ev_box.step](file:///c:/Users/PC/Documents/stl_CAD/debug_output/surface-poc/p1_curved_ev_box.step), `2,256,121 B`): **PASS**, `reimportValid = true`, `relVolErr = 1.77 × 10⁻⁸`.

---

## 3. Kết quả Slice P2 — `SubDCageThickener` + `ShrinkWrapSolver`

Kiểm thử trên `SurfacePocP2Test` (`2.08 s` — PASS):

1. **`SubDCageThickener` (`2.5 mm` vào trong trên vỏ cong hở + regression góc gập 90° & viền tròn 2 tầng):**
   - Dùng pháp tuyến Newell toàn mặt, hệ số bù góc sắc `k_even ∈ [1.0, 2.0]`, lọc IRLS Tukey trên nội bộ và chuỗi biên, chốt chống đảo cạnh / đảo mặt trong / kiểm tra khoảng cách **BVH phi cục bộ (loại trừ 1-ring chính đỉnh đó)**, hỗ trợ cả `flatRim = true` (`valence = 4`, `crease = 10.0`, truyền crease đứng tại đỉnh biên có gân sắc cắt ra mép) và `flatRim = false` (viền tròn 2 tầng).
   - Vỏ cong hở: `V=60, F=58`, `openEdges=0`, `nonManif=0`, `meanT = 2.511 mm (min=2.500, max=2.532 mm)`, xuất OCCT Solid **`62` face vs `178` raw (`-65.2%`)**, `vol = 20,035.1 mm³`, `BRepCheck = true`.
   - Regression góc gập sắc `90°` L-bend: `minT = 2.500 mm`, **`clamped = 0`** (chứng minh không còn tự kẹp nhầm lên chính mặt kề 1-ring).
   - Regression `inward = false, flatRim = false` (viền tròn 2 tầng hướng ngoài): `106` face, `vol = 19,159.4 mm³`, `BRepCheck = true`.
2. **`ShrinkWrapSolver` trên mặt scan cong hở có lỗ tròn tổng hợp `Ø26 mm` (`5,844` tam giác, `104` điểm mép lỗ tự phát hiện):**
   - Tối ưu hóa batch stencil (`evaluateBfrFaceStencils`) + ma trận điều chuẩn hằng số tiền tính (`AtA_const`) + làm mượt tiếp tuyến `kWTanUmbrella = 0.04` (0 sai lệch pháp tuyến) + trust-region theo chiều dài cạnh cục bộ + backtracking chống lật mặt (`isFaceStepSafe`).

| Bộ giải thưa (`EIGEN_MPL2_ONLY`) | Init RMS | Final RMS (Mục tiêu `< 0.05`) | Max Error | Co biên (`<= 2%`) | Solve Time | Total Time |
|---|---:|---:|---:|---:|---:|---:|
| **`Eigen::ConjugateGradient` (warm-start)** | `0.8008 mm` | **`0.0168 mm`** | `0.0642 mm` | **`0.362%`** | **`14.25 ms`** | `26.70 ms` |
| **`Eigen::SparseLU`** | `0.8008 mm` | **`0.0168 mm`** | `0.0642 mm` | **`0.362%`** | **`12.93 ms`** | `24.98 ms` |

- **Kiểm tra bắc cầu qua lỗ scan `Ø26 mm`:** Sai số tối đa tại tâm lỗ so với mặt giải tích gốc = **`0.129 mm`** (không gợn sóng, không bị kéo tụt vào mép lỗ).
- **Fitted + Thickened `2.5 mm` → OCCT Solid:** **`62` face vs `214` raw (`-71.0%`)**, `freeEdges = 0`, `vol = 27,094.1 mm³`, `BRepCheck = true`.

---

## 4. Kết quả Slice P3 — `instant-meshes-core` + `ScanRoiMeshCleaner` + Delta WASM

- **Port `instant-meshes-core` (`11` `.cpp`):** Loại bỏ 100% `bvh.cpp`, `ext/pss`, `Optimizer` (`std::thread`), `batch.cpp`, `meshio.cpp`, `Serializer`. Dùng `tbb_wasm_shim.h` (hỗ trợ `oneTBB 2021.13.0` trên Desktop và single-thread 0-thread trên Emscripten WASM, kèm movable `spin_mutex`), bọc `ScanBvh`, chia `targetFaces / 4` khi `pure_quad = true`, nối `crease_out` sang `Hard Edge (100%)`, bổ sung `InstantMeshesPostProcess` tách đỉnh pinch, gộp **interior valence-2 quad doublets** (có chốt `faceTouched` chống hỏng dữ liệu khi 2 doublet kề nhau) và vá lỗ nhỏ nội bộ có chọn đường chéo rảnh chống non-manifold.
- **Kiểm thử đơn vị (`SurfacePocP3Test`, `0.21 s` — PASS):**
  - `ScanRoiMeshCleaner` (fixture có đỉnh pinch bowtie nằm trong cùng thành phần liên thông): `2,559` tris → `11` mảnh → `2,548` chính → `2,556` sạch (`degDropped=1`, **`pinchSplit=1, pinchAfter=0`**, `pinholesFilled=1`, `nonManifAfter=0`, `bdyLoops=1`, `sharpEdges=32`), **`8.9 ms`**.
  - `InstantMeshesAdapter` (`pure_quad = true`): `V=403, F=364`, **`quadRatio = 100%`**, `openEdges = 76`, `nonManif = 0`, `hardCreases = 16`, `bdyLoops = 1` (`0` lỗ nội bộ), **`51.1 ms`**.
  - `InstantMeshesAdapter` (`pure_quad = false`): `F=252`, **`quadRatio = 95.6%`**, **`94.9 ms`**.
  - `InstantMeshesAdapter` (`smoothIterations = 2`, kiểm thử trực tiếp đường `bvh.h -> ScanBvh::raycast`): `F=364`, **`quadRatio = 100%`**, **`51.3 ms`**.

### Đo đạc Biên dịch & Thực thi Thật Emscripten 3.1.56 WASM (Cô lập hoàn toàn khỏi `apps/web-lite`)

Log đầy đủ: [wasm_final_check.log](../../../debug_output/surface-poc/wasm_final_check.log). Bản probe cuối cùng (`wasm-dist-final`) đã biên dịch full-LTO `-O3 -Wl,--lto-O3 -Wl,--gc-sections` và **chạy thực sự đủ cả 5 chặng P1 + P3 Cleaner + P3 InstantMeshes (`smoothIterations=1`) + P2 ShrinkWrap (`ConjugateGradient` + `SparseLU`) + P2 Thicken → OCCT Solid** trong Node.js (không để linker loại bỏ dead-code `ShrinkWrapSolver`/`ScanRoiMeshCleaner`):

| Cấu hình WASM (`Emscripten 3.1.56`, `-Wl,--lto-O3`, Brotli Q11) | `.wasm` (Bytes / MiB) | Delta `.wasm` | `.wasm.br` (Bytes / MiB) | Delta `.wasm.br` | Node.js Live Smoke |
|---|---:|---:|---:|---:|---|
| **Baseline Production** (`out/wasm-sdk/dist/tubecad_kernel.wasm`) | `31,424,304 B` (`29.969 MiB`) | — | `6,546,489 B` (`6.243 MiB`) | — | (Không chạm, SHA-256 giữ nguyên) |
| **+ Slice P1** (`OpenSubdiv v3.8.0` + `OcctPatchBridge`) | `32,037,268 B` (`30.553 MiB`) | `+612,964 B` (`+598.60 KiB`) | `6,688,780 B` (`6.379 MiB`) | `+142,291 B` (`+138.96 KiB`) | `WASM P1 PASS: faces=117 vol=189979.71 mm3` (`RC=0`) |
| **+ Full P1 + P2 + P3 (`wasm-dist-final`, gọi thực tất cả module)** | **`32,437,947 B` (`30.935 MiB`)** | **`+1,013,643 B` (`+989.89 KiB`)** | **`6,798,864 B` (`6.484 MiB`)** | **`+252,375 B` (`+246.46 KiB`)** | `P1 PASS (117f)` + `P3 Cleaner PASS (4.6 ms)` + `P3 InstantMeshes PASS (69q, 100%, 27.9 ms)` + `P2 ShrinkWrap PASS (CG 0.0181 mm / SparseLU 0.0181 mm)` + `P2 Thicken->Solid PASS (62f, 11678.9 mm³)` (`RC=0`, `roundTripVerified=true`) |

---

## 5. Kết quả Slice P4 — Full POC 6 Bước trên Scan Thực `PG1_aligned.stl`

- **Ingest `PG1_aligned.stl` (`7,328,641` tris):** `StlStreamIngestor = 1.11 s`, `ScanBvh::build = 3.94 s`.
- **Log đầy đủ:** [p4_pg1_run.log](../../../debug_output/surface-poc/p4_pg1_run.log)

| Bước / Chỉ số | ROI A (`-Z`, Ốp hông chính) | ROI B (`+Z`, Kiểm chéo) | Đánh giá Gate |
|---|---|---|---|
| **Step 1: Crop & Clean ROI** | `95,884` raw → `24` comps → `64,043` chính → `64,162` sạch (`5` pinholes `+119`, `1` pinch tách, `0` non-manif, `17` bdyLoops, `689 ms`) | `116,618` raw → `40` comps → `49,641` chính → `49,737` sạch (`5` pinholes `+96`, `2` pinch tách, `0` non-manif, `11` bdyLoops, `346 ms`) | **PASS** |
| **Step 2: Quad Wrap (`InstantMeshesAdapter`)** | `V=612, F=511`, **`100%` quad**, `88` creases, `0` non-manif, `0` pinch, `0` doublets, **`0.88 s`** | `V=343, F=285`, **`100%` quad**, `53` creases, `0` non-manif, `0` pinch, `0` doublets, **`0.77 s`** | **PASS (`< 5 s`, `100%` quad)** |
| **Step 3: Shrink Wrap (L0+L1 1-pass, anti-fold)** | `F=2,044`, solve `2.86 s` (total `3.89 s`): **Interior (`N=16,714`) RMS = `0.1307 mm`, P95 = `0.1387 mm`, P99 = `0.6349 mm`, Max = `3.774 mm`** (All-sample: RMS `0.185 mm`, `bdyShrink = -3.92%`) | `F=1,140`, solve `1.31 s` (total **`1.91 s`**): **Interior (`N=9,823`) RMS = `0.1473 mm`, P95 = `0.0925 mm`, P99 = `0.7858 mm`, Max = `2.306 mm`** (All-sample: RMS `0.191 mm`, `bdyShrink = -7.44%`) | **Interior RMS PASS (`<= 0.15 mm` cả 2 ROI); Max > 0.50 mm ở `<1%` góc cắt crop / bậc hẹp (xem mục 5.1)** |
| **Step 4: Thicken `2.5 mm`** | `V=4,492, F=4,492`, `open=0`, `nonManif=0`, `clamped=35`, `meanT=2.545 mm (0.875..4.293)`, **`26.7 ms`** | `V=2,510, F=2,508`, `open=0`, `nonManif=0`, `clamped=67`, `meanT=2.556 mm (0.928..5.000)`, **`23.8 ms`** | **PASS** |
| **Step 5: OCCT Solid (`1-to-1` vs `Normal`)** | `11,812` → **`3,998` faces (`-66.15%`)**, `BRepCheck=true`, `Solid=true`, `FreeEdges=0`, `Vol=179,245 mm³`, `29.2 s` | `6,078` → **`1,965` faces (`-67.67%`)**, `BRepCheck=true`, `Solid=true`, `FreeEdges=0`, `Vol=62,427 mm³`, `14.4 s` | **PASS (`>= 40%`, `BRepCheck=true`)** |
| **Step 5: BRep-vs-Limit Deviation (gồm mọi EV endcap!)** | **`maxDev = 0.01711 mm`** (`rms = 0.00030 mm`, `bf=1403`) | **`maxDev = 0.01936 mm`** (`rms = 0.00042 mm`, `bf=616`) | **PASS (`< 0.02 mm` trên cả 2 ROI, đã assert trong test)** |
| **Step 5: EV G¹ (lọc chính xác `cage.edgeCreases()`)** | **`meanEvG1 = 0.321°`** (`566` cạnh EV), `maxSmoothG1 = 27.49°` (tại `1` đỉnh `dart=1` nơi gân crease kết thúc vào vùng trơn) | **`meanEvG1 = 0.213°`** (`282` cạnh EV), `maxSmoothG1 = 9.56°` (tại `1` đỉnh `dart=1`; đã loại bỏ hoàn toàn quad bị gập `116°`) | **Mean EV G¹ PASS (`<= 0.5°`); max đơn lẻ tại dart crease (xem mục 5.1)** |
| **Gate 6A: Cut 2 lỗ `Ø8.5 mm`** | `t0=2.4999 mm`, `t1=2.5005 mm`; `removed=284.701` vs `expected=283.752 mm³`, **`relErr = 0.335%`**, `BRepCheck=true` | `t0=2.4992 mm`, `t1=2.4985 mm`; `removed=283.893` vs `expected=283.595 mm³`, **`relErr = 0.105%`**, `BRepCheck=true` | **PASS (`< 1%`)** |
| **Gate 6A: STEP Round-Trip (`MM`)** | [poc_pg1_fairing.step](file:///c:/Users/PC/Documents/stl_CAD/debug_output/surface-poc/poc_pg1_fairing.step) (`37.46 MB`, `506,617` ents), `reimportValid=true`, **`relVolErr = 4.42 × 10⁻⁸`** | [poc_pg1_fairing_roiB.step](file:///c:/Users/PC/Documents/stl_CAD/debug_output/surface-poc/poc_pg1_fairing_roiB.step) (`18.52 MB`, `252,327` ents), `reimportValid=true`, **`relVolErr = 6.49 × 10⁻⁷`** | **PASS** |
| **Gate 6B: Fillet `R = 0.8 mm` dọc viền crease 100%** | **FAIL (ghi log trung thực):** `rimLoopEdges=157`, batch fail (`preBuildContours=3, faultyContours=0, faultyVertices=2` tại đỉnh góc viền cắt crop) | **FAIL (ghi log trung thực):** `rimLoopEdges=116`, batch fail (`preBuildContours=4, faultyContours=1: ChFiDS_TwistedSurface, nEdges=70` trên các vi-cạnh `0.74–0.80 mm` góc `74°`) | **FAIL CÓ NGUYÊN NHÂN RÕ (KHÔNG GIẢ MẠO)** |

### 5.1 Phân tích Trung thực 3 Hiện tượng Thực tế trên Scan `PG1_aligned.stl`

1. **Nguyên nhân Gate 6B Fillet `R = 0.8 mm` fail trên viền scan thô (trong khi P1 pass `47/47`):**
   - Dọc viền cắt crop hộp thô từ lưới scan, các vùng EV bị adaptive split (`iso=2` + transition split) sinh ra các vi-cạnh dài chỉ **`0.74 mm .. 1.49 mm`** (nhỏ hơn đường kính bóng fillet `2R = 1.6 mm`) đi kèm góc nhị diện hẹp **`74°`** và các đỉnh góc 3-crease (`faultyVertices = 2` trên ROI A, `ChFiDS_TwistedSurface` trên ROI B).
   - Tại các gập góc chặt bị `SubDCageThickener` kẹp cục bộ chống tự cắt (`clamped = 35` đỉnh ROI A, `67` đỉnh ROI B), chiều dày cục bộ xuống còn **`minT = 0.875–0.928 mm < 2R (1.6 mm)`** khiến hai biên fillet giao cắt vào nhau.
   - Đã vá lỗi SEH crash trong OCCT 7.9.0 (`ChFi3d_Builder::Value(I)` / `StripeStatus(I)` giải tham chiếu `Spine()` NULL sau khi `Build()` fail) bằng snapshot danh sách cạnh contour trước khi gọi `Build()`.
2. **Nguyên nhân `Max` lỗi Shrink Wrap `2.31–3.77 mm` (dù `Interior RMS = 0.131 / 0.147 mm` và `P95 = 0.139 / 0.092 mm` rất tốt):**
   - `bdyShrink` mang dấu **âm** (`-3.92%` / `-7.44%`) nghĩa là diện tích **nở ra tự nhiên** khi vỏ quad thô (`scale ~20–25 mm`) được đẩy ôm sát gân lồi của ốp (`initRMS = 1.81–1.84 mm`), không bị co biên.
   - Nhóm `< 1%` mẫu (`P99 = 0.63–0.79 mm`, `Max = 2.31–3.77 mm`) nằm tại các góc cắt crop răng cưa (ngoài `interiorHoleRimPoints`) và khe gân hẹp hơn nửa bước lưới L1.
3. **Góc `EV G¹` tại các đỉnh `dart = 1`:**
   - Khi lọc đúng bằng `CreaseCurveIndex` từ `cage.edgeCreases()`, **trung bình `EV G¹` trên toàn bộ `566` / `282` cạnh EV đạt `0.321°` (ROI A) và `0.213°` (ROI B)** — đều `<= 0.5°`.
   - Cạnh đơn lẻ xấu nhất trên cả 2 ROI (`27.49°` ROI A, `9.56°` ROI B) đều có **`dart = 1`**: đỉnh `RULE_DART` nơi một chuỗi cạnh `crease = 10.0` từ `InstantMeshes` chấm dứt đột ngột vào vùng quad trơn (bản chất toán học của Catmull-Clark tại dart tạo điểm kỳ dị $G^1$ cục bộ). Giải pháp cho bước Productionize là thêm tùy chọn vuốt mềm độ sắc crease (`10 → 3 → 1 → 0`) ở 1–2 cạnh cuối chuỗi crease mở.

---

## 6. Benchmark A/B Out-of-Process: `InstantMeshesAdapter` vs `QuadWild-BiMDF v0.0.2` (ROI A)

Thực nghiệm chạy trên cùng file sạch `pg1_roiA_clean.obj` (`64,162` tam giác, `17` vòng biên) — `QuadWild-BiMDF v0.0.2` chạy độc lập hoàn toàn out-of-process tại `debug_output/surface-poc/quadwild-v0.0.2/` (0 liên kết GPL vào TubeCAD).

| Tiêu chí so sánh | `InstantMeshesAdapter` (Tích hợp sẵn, BSD) | `QuadWild-BiMDF v0.0.2` (Mặc định `alpha=0.005`, GPL-3.0) | `QuadWild-BiMDF v0.0.2` (Ép mật độ Sub-D `alpha=0.04, scaleFact=8`) |
|---|---|---|---|
| **Thời gian chạy ROI A** | **`0.88 – 1.02 s`** | **`227.0 s`** (`48.2 s` prep + `178.8 s` flow) — chậm hơn **~230×** | **TIMEOUT `> 120 s`** (kẹt ở vòng 2 Bi-MDF với `89` ràng buộc regularity không thỏa) |
| **Số Quad đầu ra** | **`511` quads** (chuẩn Sub-D control cage chỉnh tay được) | **`28,045` quads** (`edge = 2.11 mm`, quá dày ~55× cho Sub-D/B-Rep!) | Không xuất được file |
| **Tỷ lệ Quad (`pure_quad`)** | **`100%`** | **`100%`** | N/A |
| **Chất lượng Topology** | `0` non-manif, **`0` pinch**, **`0` doublets**, `88` creases | `0` non-manif, `1` pinch vertex, **`1,183` interior EVs**, `5,000` bdyEdges | N/A |
| **Ổn định trên Windows** | Ổn định 100%, `0` crash | Lần chạy lặp trả mã thoát **`0x80000003` (`-2147483645`)** lúc dọn bộ nhớ | Treo quá 120 s |
| **Chạy được trên WASM** | **CÓ (`27.9 ms` trên probe, tổng P1–P3 `+246.5 KiB` Brotli)** | **KHÔNG** (GPL-3.0 + CLI nặng + solver Lemon/Satsuma) | **KHÔNG** |

**Kết luận A/B:** `InstantMeshesAdapter` (BSD, in-process, Desktop + WASM) là lựa chọn **duy nhất thực tế** làm bộ Retopo mặc định cho quy trình Sub-D tương tác trên scan thực nhiều nhiễu.

---

## 7. Xác minh Hồi quy Toàn Cục (Full Release Build & 137/137 CTest)

- **Build toàn cục (`cmake --build out/vscode-build --config Release -j 4`):** **PASS (`RC = 0`)**, triển khai đầy đủ runtime DLL (`tbb12.dll`, Qt6, OCCT 7.9, VTK 9.3).
- **CTest toàn cục (`ctest --test-dir out/vscode-build -C Release --output-on-failure`):**
  - Log đầy đủ: [ctest_full_release.log](../../../debug_output/surface-poc/ctest_full_release.log)
  - **Kết quả tươi trong 1 lượt chạy sạch duy nhất:** **`137/137` PASS (`100%`, `0` failed, `1098.19 s`)** — gồm toàn bộ `133/133` bài test sản phẩm cũ (kể cả `#78 Stage3SandboxAndSensorsTest` `PASS 15.47 s` và `#137 ArchitectureGuardrailsTest` `PASS 10.86 s`) + toàn bộ `4/4` bài test Surface POC mới (`#133 SurfacePocP1Test` `15.44 s`, `#134 SurfacePocP2Test` `1.91 s`, `#135 SurfacePocP3Test` `0.23 s`, `#136 SurfacePocPg1PipelineTest` `451.83 s`).

---

## 8. Khuyến nghị Trực tiếp cho Bước Thiết kế UI Step-by-Step (`Inspire`) Tiếp Theo

Dựa trên số liệu thực nghiệm P1–P4 sau kiểm toán, nhóm thiết kế UI `Inspire` (Workspace **Surface / Sub-D Reverse Engineering**) nên chốt 5 quyết định sau ngay từ giai đoạn wireframe:

1. **Wizard 6 bước tuyến tính có Preview trực tiếp (tối ưu tốc độ thực tế):**
   - `Step 1 Crop & Clean` (`~0.5 s`) → `Step 2 Auto Quad Wrap` (`~0.9 s`, thanh trượt `Target Quads: 200..1200` + `Crease Angle: 25°..45°`) → `Step 3 Sub-D Edit & Shrink Wrap` (`L0 ~0.5 s` làm mặc định tương tác; nút bật `High-Detail L1 Bake ~2–4 s` + **Deviation Heatmap** tách rõ vùng Interior RMS vs viền crop) → `Step 4 Thicken Shell` (`~25 ms`, cảnh báo trực quan các đỉnh bị `clamped` mỏng hơn `2.5 mm`) → `Step 5 Convert to B-Rep Solid` (`Normal` Direct $C^2$ Packing mặc định giảm `66–68%` số face, chạy nền trên worker vì mất `14–29 s` với vỏ 2,000–4,000 face) → `Step 6 CAD Modify & Export STEP`.
2. **Giải bài toán Gate 6B Fillet viền ngay trong UX (tránh `ChFiDS_WalkingFailure` / `ChFiDS_TwistedSurface`):**
   - **Lựa chọn A (Khuyên dùng mặc định cho vỏ nhựa/ốp xe):** Cung cấp tùy chọn **`Rim Profile = Rounded (flatRim = false)`** hoặc **`Soft Bevel (Crease 2.0–3.0)`** ngay trong bước `Thicken` tầng Sub-D — tạo mép bo trơn $G^1/G^2$ tự nhiên trong OpenSubdiv với tỷ lệ thành công 100%.
   - **Lựa chọn B (Cắt viền kỹ thuật trước khi Fillet OCCT):** Cho phép dùng mặt phẳng / sketch trim cắt phẳng viền cắt thô của solid bằng Boolean Cut (sinh cạnh trơn dài sạch thay vì vi-cạnh `0.74 mm`) trước khi áp `BRepFilletAPI_MakeFillet`.
3. **Quản lý ngân sách Face & STEP trên Web Lite WASM:**
   - Tổng chi phí nhị phân WASM thực tế cho trọn bộ `OpenSubdiv v3.8.0 + instant-meshes-core + ScanRoiMeshCleaner + ShrinkWrap (CG+SparseLU) + Thicken + OcctPatchBridge` là **`+246.46 KiB` Brotli (`+989.89 KiB` raw `.wasm`)** — hoàn toàn khả thi để đưa vào `TubeCAD Web Lite` trong các nhịp sau.
   - Trên Web Lite (single-thread), khóa mặc định `Target Quads <= 500` và `L0 ShrinkWrap` (giữ Solid ở mức `~1,000` face để chuyển đổi B-Rep dưới `5 s` trên trình duyệt).
4. **Cải tiến đề xuất cho Nhịp Productionize (sau Inspire):**
   - Vuốt mềm độ sắc crease (`10 → 3 → 1 → 0`) ở 1–2 cạnh cuối chuỗi crease mở tại các đỉnh `dart` để loại bỏ hoàn toàn điểm gãy $G^1$ cục bộ (`9.6°–27.5°` tại 1 đỉnh dart đơn lẻ).
   - Dùng mask `outerCropBorderExclusion` tách riêng sai số mép cắt crop với sai số bề mặt thân ốp.
   - Thêm cảnh báo UI nếu `minMeasuredThicknessMm < 0.7 * targetThicknessMm` sau bước `Thicken` để kỹ sư phát hiện gập góc hẹp trước khi gia công/in 3D.

---

## 9. Phụ lục Kiểm chứng Trực quan & Bản vá Interop STEP → Parasolid (2026-12-05)

Khi mở trực tiếp 3 file `.step` trong CAD viewer nhân Parasolid, kiểm toán từng pixel phát hiện 100% các cụm nét đen chữ `全`, 4 tam giác góc trên `p1_curved_ev_box.step`, hàng loạt cụm `田 / ◇ / H` trên `poc_pg1_fairing_roiB.step` & `poc_pg1_fairing.step`, và cảnh báo `"1 part needs repair — Small flaws"` đều khớp **1-1** với các cạnh 3D `B_SPLINE_CURVE_WITH_KNOTS` có **2 nút thừa phân số** `(6 poles, (4,1,1,4), (0., 0.333333333333, 0.666666666667, 1.), .QUASI_UNIFORM_KNOTS.)` sinh từ mặt EV `6×6`.

- **Bản vá đã áp dụng (0 tăng ratchet, giữ mọi file `<= 550` dòng):**
  1. [OcctEvG1Refiner.cpp](../../../libs/TubeCAD.SurfaceBRep/src/OcctEvG1Refiner.cpp) (`507` dòng): Đổi vector nút mặt EV `6×6` từ phân số vô hạn `{0, 1/3, 2/3, 1}` sang nút nhị phân chính xác tuyệt đối **`{0.0, 0.25, 0.75, 1.0}`** (kèm Greville `kGrev = {0, 1/12, 1/3, 2/3, 11/12, 1}`), loại bỏ hoàn toàn sai số làm tròn thập phân `0.333333333333` và tránh nhãn `.QUASI_UNIFORM_KNOTS.` không đồng nhất.
  2. [OcctPatchBridge.cpp](../../../libs/TubeCAD.SurfaceBRep/src/OcctPatchBridge.cpp) (`432` dòng): Gọi `Geom_BSplineCurve::RemoveKnot(ki, 0, 1e-7)` ngay sau `BRepLib::BuildCurves3d` để khử toàn bộ nút thừa trên mọi cạnh 3D biên `6×6` về đúng đường Bézier **`4` pole `.PIECEWISE_BEZIER_KNOTS.`** mà vẫn giữ nguyên tham số `C(t)` (`SameParameter` sai lệch `~1e-14 mm`).
- **Kết quả xác minh tươi sau bản vá:**
  - `SurfacePocP1Test` (`17.09 s`), `SurfacePocP2Test` (`2.25 s`), `SurfacePocP3Test` (`0.25 s`), `SurfacePocPg1PipelineTest` (`414.25 s`), `ArchitectureGuardrailsTest` (`9.57 s`): **5/5 PASS (`100%`)**, `check_guardrails.ps1` `0` vi phạm / `984` file.
  - Thống kê cạnh STEP trên cả 3 file xuất mới:
    - [p1_curved_ev_box.step](../../../debug_output/surface-poc/p1_curved_ev_box.step) (`2.23 MB`): `(6, '.QUASI_UNIFORM_KNOTS.')`: **`86 → 0`**, `0.333333333333`: **`0`**, `666/666` cạnh cubic = `4-pole .PIECEWISE_BEZIER_KNOTS.`. (`iso=2 maxDev = 0.00112 mm`, `maxEvG1 = 0.365°`; `iso=3 maxDev = 0.000039 mm`, `maxEvG1 = 0.0148°`).
    - [poc_pg1_fairing_roiB.step](../../../debug_output/surface-poc/poc_pg1_fairing_roiB.step) (`18.32 MB`): `(6, '.QUASI_UNIFORM_KNOTS.')`: **`817 → 0`**, `0.333333333333`: **`0`**, `7,989` cạnh `4-pole .PIECEWISE_BEZIER_KNOTS.`. (`meanEvG1` cải thiện `0.213° → 0.202°`, worst dart `9.56° → 6.73°`).
    - [poc_pg1_fairing.step](../../../debug_output/surface-poc/poc_pg1_fairing.step) (`37.02 MB`): `(6, '.QUASI_UNIFORM_KNOTS.')`: **`0`**, `0.333333333333`: **`0`**, `16,081` cạnh `4-pole .PIECEWISE_BEZIER_KNOTS.`. (`maxDev` cải thiện `0.01711 → 0.01659 mm`).

---

## 10. Phụ lục Tối ưu hóa Kernel Surface — Bộ lọc Crease Đa tỷ lệ & Hiệu chuẩn Scale (2026-12-05)

Sau khi mở 3 file STEP trên **SolidWorks (Parasolid)**, toàn bộ cụm rác EV (`全 / 田 / ◇ / H`) đã biến mất hoàn toàn (`p1_curved_ev_box.step` mượt chuẩn Class-A), chỉ còn lại các vệt gân đen lơ lửng trên mặt bo trơn của ROI A và ROI B do `InstantMeshesAdapter` cũ tạo crease giả (`bothInCreaseOut && ang >= 15.75°` hoặc `ang >= 35°` thuần trên lưới quad thô dù bề mặt scan `R15 mm` hoàn toàn trơn).

- **Cải tiến tầng Kernel (`TubeCAD.SubDCore` Layer 1 + `TubeCAD.SurfaceBRep` Layer 2, giữ nguyên 0 đụng UI/Viewer):**
  1. [IQuadRemeshAdapter.h](../../../libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/IQuadRemeshAdapter.h) (`46` dòng) & [InstantMeshesAdapter.cpp](../../../libs/TubeCAD.SubDCore/src/InstantMeshesAdapter.cpp) (`513` dòng):
     - **Kiểm chứng góc nhị diện đa tỷ lệ trực tiếp trên lưới scan gốc (`measureMultiScaleScanDihedralDeg`):** dò pháp tuyến trung bình theo diện tích tại `±delta` (`1.4..1.8 mm`) ngang cạnh quad ở 3 trạm `t = 0.25, 0.50, 0.75` (lấy trung vị). Phân tách triệt để đường bo trơn `R >= 12 mm` (`14°–23°`) khỏi bậc gân sắc thực (`41°–118°`) bất kể mật độ tam giác STL hay gai nhiễu đơn lẻ.
     - **Lọc chuỗi liên tục & cắt nhánh cụt (`filterCreaseEdgeChains`):** bỏ các nhánh cụt 1 cạnh ở nút bậc `>= 3` (`pruneShortCreaseSpurs`) và các mẩu nhiễu rời `< 3` cạnh (`minCreaseChainEdges = 3`), đồng thời loại bỏ nhánh bypass `isExtreme` gây mũi dart kẹp tóc.
     - **Hiệu chuẩn `scale` 1 nhịp tái sử dụng `MultiResolutionHierarchy`:** nếu vỏ hở nhiều lỗ khiến `InstantMeshes` rơi quá 30% số quad yêu cầu (`F < 0.70 * targetFaces`, như ROI B trước đây chỉ đạt `285/520`), tự động giải lại 1 vòng với `scale * sqrt(F / targetFaces)` (~`0.8 s`, tổng `1.65 s << 5 s`) mà không ảnh hưởng trường hợp đã đủ mặt (`ROI A`, `P3`).
  2. [OcctEvG1Refiner.cpp](../../../libs/TubeCAD.SurfaceBRep/src/OcctEvG1Refiner.cpp) (`509` dòng): Bổ sung fallback thuần khớp bề mặt `{0.0, 12.0}` và nới rào dart khi `rawDev > 0.015 mm` để mọi mảnh EV sát dart đều giữ độ lệch `< 0.02 mm`.
  3. [test_surface_poc_p3_remesh_cleaner.cpp](../../../tests/Unit/test_surface_poc_p3_remesh_cleaner.cpp): Bổ sung bài test TDD `[P3-3]` trên vỏ bo trơn `R = 16 mm` có gai nhiễu scan (xác nhận giảm từ `31 → 0` crease giả trong khi `[P3-2]` gân sắc `55°` giữ nguyên chuỗi gân thật).

- **Bảng đối chiếu Thực nghiệm Trước vs Sau Tối ưu hóa Kernel (`PG1_aligned.stl`):**

| Chỉ số | ROI A (Trước) | ROI A (Sau tối ưu) | ROI B (Trước) | ROI B (Sau tối ưu) |
|---|---:|---:|---:|---:|
| **Số Quad L0 (`pure_quad`)** | `511` (`0.88 s`) | **`511`** (`0.93 s`) | `285` (`0.77 s`) | **`506`** (`1.66 s`, chuẩn `target=520`) |
| **Hard Creases (`crease_out`)** | `88` | **`7` (`-92.0%`, chỉ còn 1 gân thật)** | `53` | **`0` (`-100%`, mặt bo trơn hoàn toàn)** |
| **Scan-Fit Interior RMS / P95 / P99** | `0.1307 / 0.1387 / 0.6349 mm` | **`0.1263 / 0.1445 / 0.6243 mm`** | `0.1473 / 0.0925 / 0.7858 mm` | **`0.1302 / 0.0519 / 0.4090 mm`** |
| **OCCT Solid Faces (`Normal` / Giảm)** | `3,998` (`-66.15%`) | **`3,080` (`-70.15%`)** | `1,965` (`-67.67%`) | **`2,580` (`-71.71%`, mật độ quad ~2×)** |
| **BRep-vs-Limit MaxDev (gồm mọi EV)** | `0.01711 mm` | **`0.01059 mm` (`-38%`)** | `0.01936 mm` | **`0.01016 mm` (`-48%`)** |
| **Mean EV G¹ / Worst Smooth G¹** | `0.321° / 27.49°` | **`0.139° / 7.79°`** | `0.213° / 9.56°` | **`0.088° / 2.68°` (`0` dart)** |
| **Gate 6A Cut 2 lỗ `Ø8.5 mm` (`relErr`)** | `0.335%` | **`0.377%`** (`< 1%` PASS) | `0.105%` | **`0.062%`** (`< 1%` PASS) |
| **STEP Round-Trip (`reimportValid=1`)** | `37.46 MB` (`relVol 4.4e-8`) | **`28.51 MiB` (`relVol 4.0e-9`, `0` lỗi 6-pole)** | `18.52 MB` (`relVol 6.5e-7`) | **`25.08 MiB` (`relVol 9.3e-9`, `0` lỗi 6-pole)** |
