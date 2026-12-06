# Nghiên cứu Kiến trúc Surface / Sub-D & Scan Retopo Kernel — Khảo sát Mã nguồn GitHub, Ma trận ROI & Thiết kế POC trên `PG1_aligned.stl` (Nhịp 2)

- **Ngày thực hiện:** 2026-12-04
- **Trạng thái:** `RESEARCH_PHASE2_DONE` (chỉ nghiên cứu, khảo sát mã nguồn và đề xuất kiến trúc; **chưa sửa code sản phẩm**)
- **Đầu vào bắt buộc:** [research-power-surfacing-workflow-and-kernel-reqs-2026-12-04.md](research-power-surfacing-workflow-and-kernel-reqs-2026-12-04.md) (8 yêu cầu kernel `K-REQ-01..K-REQ-08` từ manual 118 trang [PowerSurfacingHelp4.pdf](references/PowerSurfacingHelp4.pdf))
- **Phạm vi đánh giá giấy phép:** Giai đoạn Demo/Testing **không loại trừ sớm** `GPL-3.0` hay `AGPL-3.0` — chấm điểm khách quan dựa trên mã nguồn thật, chất lượng đầu ra trên open shell scan, effort tích hợp MSVC x64 + Emscripten WASM và rủi ro kỹ thuật.

---

## 1. Tóm tắt điều hành (Executive Decision)

### 1.1. Kiến trúc đề xuất (High ROI nhất, Effort thấp nhất)
Không dùng 1 kernel đơn lẻ mà kết hợp **4 mảnh mạnh nhất theo kiến trúc Modular Adapter** đặt lên nền `OCCT 7.9.0` + `Eigen 3.4.0` + `TubeCAD.Scan (ScanBvh)` sẵn có:

1. **Lõi đánh giá Sub-D & Patch:** **`PixarAnimationStudios/OpenSubdiv v3.8.0`** (`osd_static_cpu`, `TOST 1.0 ≈ Apache-2.0`, `C++17`, `0` dependency ngoài) — cung cấp `Bfr::Surface<double>` + `Far::LimitStencilTableFactoryReal<double>` (`D0/D1/D2`) cho `Shrink Wrap` & `Live Retopo`, và `Far::PatchTable (ENDCAP_BSPLINE_BASIS)` cho xuất patch B-Rep.
2. **Lõi sửa topo & làm dày vỏ:** **`SubDCage` + `SubDCageThickener` tự viết (~800–1,100 dòng C++17)** trong `libs/TubeCAD.SubDCore/` (tham khảo trực tiếp chiến lược `shell()` từ `sedatkrn/FcSubDModelerWB` — MIT), chạy offset ở tầng Control Cage trước khi chuyển B-Rep để né lỗi `BRepOffsetAPI_MakeThickSolid`.
3. **Auto `Quad Wrap` (Open Shell + Crease):**
   - **Primary (In-Process Desktop + WASM):** **`wjakob/instant-meshes` headless core** (`BSD-3`), **loại bỏ hoàn toàn** `src/bvh.cpp` (gỡ sạch `tbb::task`/`empty_task` bị xóa ở `oneTBB 2021`), **loại bỏ** `Optimizer` (gỡ `std::thread` gây crash Emscripten WASM single-thread), bọc thẳng `TubeCAD::Scan::ScanBvh`, shim ~150–200 dòng TBB/WASM, và nối thẳng đầu ra `crease_out` sang `Hard Edge (100%)` của `SubDCage`.
   - **Optional Desktop Sidecar (A/B Benchmark trần chất lượng):** **`cgg-bern/quadwild-bimdf v0.0.2`** (`GPL-3.0`) chạy **out-of-process CLI** sau interface `IQuadRemeshAdapter` (vì bản gốc đòi `C++20` + cứng CRT `/MT` xung đột thẳng với `/MD` của TubeCAD, kèm 12 submodule và không chạy WASM).
4. **Cầu nối `Sub-D → OCCT B-Rep` & Face Packing:** **`OCCT 7.9.0` Native** (đã có sẵn trên MSVC x64 & WASM) — dựng **trực tiếp `Geom_BSplineSurface` $C^2$** cho khối chữ nhật $M \times N$ ô regular kèm kẹp đầu mút Boehm (tránh bug thật của OCCT 7.9.0!), kết hợp `ENDCAP_BSPLINE_BASIS` (`iso = 2..3`) + tách cạnh `Transition` ở `t = 0.5` + `BRepBuilderAPI_Sewing`.

### 1.2. 5 phát hiện kỹ thuật nghiêm trọng (chỉ lộ ra khi đọc mã nguồn thật & đo trên `PG1_aligned.stl`)

1. **Bug typo thật trong mã nguồn `OCCT 7.9.0` (`GeomConvert_CompBezierSurfacesToBSplineSurface.cxx` dòng 215):**
   - Trong [GeomConvert_CompBezierSurfacesToBSplineSurface.cxx](../../../out/wasm-sdk/src/occt-7.9.0/src/GeomConvert/GeomConvert_CompBezierSurfacesToBSplineSurface.cxx#L210-L219), constructor 3 tham số `(Beziers, Tolerance, RemoveKnots)` viết nhầm **`for (; Ok && multU > minus; multV--, Tol /= 2)`** (kiểm điều kiện `multU` thay vì `multV`!). Hậu quả: vòng gỡ nút theo phương V bị bỏ qua hoàn toàn (0 knot V được gỡ) hoặc giảm `multV` xuống số âm; đồng thời L76–180 dựng knot không đều theo heuristic dây cung phá hỏng tham số hóa đều $C^2$ của Catmull-Clark.
   - **Chốt kỹ thuật:** **Cấm dùng constructor 3 tham số này.** Khối $M \times N$ ô Catmull-Clark regular cùng cấp vốn *đã là 1 mặt B-Spline bậc 3×3 $C^2$ duy nhất* — chỉ cần dựng thẳng `Geom_BSplineSurface` từ lưới pole $(M+3)\times(N+3)$ với *Boehm endpoint clamping* (`[4,1,...,1,4]`, sai số `~1e-15`). Nếu cần gộp Bézier không đồng nhất, chỉ dùng **constructor 6 tham số** (`L237–351`) truyền knot đều tường minh.
2. **Bản chất toán học thật của `OpenSubdiv::ENDCAP_BSPLINE_BASIS` (`catmarkPatchBuilder.cpp` L1450–1736):**
   - Kiểm chứng đại số trực tiếp cho thấy cả `convertIrregularCorner` và `convertFromGregory` đều **bảo toàn nguyên vẹn 12 điểm Bézier biên** → **kín nước $C^0$ tuyệt đối (0 khe vị trí giữa 2 patch cùng cấp)**.
   - Nhược điểm thật sự là **mất liên tục tiếp tuyến $G^1$ nhỏ dọc cạnh nối đỉnh kỳ dị (EV)** vì `convertFromGregory` vứt bỏ 4 điểm xoắn nội `fm` (`G[4], G[9], G[14], G[19]`), chỉ giữ `fp` (`G[3], G[8], G[13], G[18]`). Do đó Slice P1 phải ưu tiên đo **góc lệch pháp tuyến $G^1$ (độ) tại cạnh EV ở `maxIsolationLevel = 2` vs `3`** và kiểm tra `BRepFilletAPI_MakeFillet` + `Zebra` thay vì lo khe hở $C^0$.
3. **2 bẫy compile/crash thật của `wjakob/instant-meshes` trên hạ tầng TubeCAD:**
   - **oneTBB 2021.13.0 (trong SDK TubeCAD):** 23 file lõi chứa **191 lệnh trên 11 API TBB**, bao gồm `tbb::task` (`4×`), `tbb::empty_task` (`1×`), `tbb::task_scheduler_init` (`1×`) (trong `src/bvh.cpp`, `src/field.cpp`, `ext/pss/parallel_stable_sort.h`) — tất cả đã bị **xóa khỏi `oneTBB 2021`**, cộng `std::vector<tbb::spin_mutex>` (`16×`, đòi movable lock chứ không thay bằng `std::mutex` được).
   - **Emscripten 3.1.56 WASM (single-threaded, không `-pthread`):** `Optimizer` (`src/field.h` L209) luôn khởi chạy `std::thread mThread` ở nền (kể cả trong `batch.cpp`) → **abort/crash ngay lúc chạy trên WASM** nếu giữ lại!
   - **Giải pháp sạch:** Xóa hẳn `src/bvh.cpp` (898 dòng + toàn bộ `tbb::task`, thay bằng wrapper ~40 dòng gọi `ScanBvh::closestPoint()`), bỏ `Optimizer` (gọi đồng bộ `optimize_orientations` + `optimize_positions`), bỏ `ext/pss` (thay bằng `std::stable_sort`), viết shim ~150–200 dòng TBB/WASM, và tận dụng **`crease_out`** xuất sẵn của `extract_graph()`.
4. **Ràng buộc thực nghiệm đo trực tiếp trên `PG1_aligned.stl` (`366.43 MB`, `7,328,641` tris):**
   - Trong mọi hộp AABB cắt vùng dàn áo, luôn có **nhiều mảng liên thông rời nhau** (ốp ngoài, khung sườn bên trong, gầm yên chiếm `33%–57%` số tam giác!), kèm các lỗ kim scan và đỉnh pinch non-manifold:
     - **ROI A — Ốp hông trái `-Z`** (`X ∈ [-320,-40], Y ∈ [200,500], Z <= -60 mm`): `95,884` tris, `16` mảnh rời → mảnh lớn nhất **`64,051` tris (`66.8%`, `~284×306×84 mm`)**, `0` non-manifold edges, `7,467` boundary edges (`25` vòng biên: `1` viền ngoài + `8` lỗ kim `<=30` cạnh + `16` lỗ/rãnh vừa), `3` đỉnh pinch, `1,557` cạnh gân sắc (`> 35°`).
     - **ROI B — Ốp hông phải `+Z`** (`X ∈ [-280,-70], Y ∈ [-100,200], Z ∈ [75,160] mm`): `116,618` tris, `26` mảnh rời → mảnh lớn nhất **`49,641` tris (`42.6%`)**, `0` non-manifold edges, `18,312` boundary edges, cạnh TB `1.445 mm`.
   - **Hệ quả bắt buộc:** `ScanRoiMeshCleaner` phải thực hiện **hàn đỉnh `1e-4 mm` (tái dùng `QuantizedVertexWeldTable` trong `ScanPrepOps.cpp`) → lọc thành phần liên thông lớn nhất SAU KHI CROP (hoặc chọn theo điểm seed) → tách đỉnh pinch → làm mượt/cắt phẳng biên răng cưa** trước khi đưa vào `InstantMeshesAdapter`.
5. **Bẫy toán học của `Shrink Wrap` trên Open Shell có lỗ scan:**
   - Laplacian bậc 1 ở đỉnh biên sẽ **kéo co chu vi tấm dàn áo vào trong**, còn `closestPoint()` ở lỗ rách scan sẽ hút ngang đỉnh vào mép lỗ gây nhăn.
   - Phải dùng residual **point-to-plane** kết hợp **outlier gate** (lọc theo góc pháp tuyến `<= 60°`, `d <= d_max`, loại hit rơi vào mép lỗ scan), biên dùng **năng lượng uốn đường cong bậc 2** ($c_{i-1}-2c_i+c_{i+1}$), phần trong dùng **đạo hàm bậc 2 (`Dss/Dst/Dtt`)**, giải lặp 3–5 vòng Gauss-Newton bằng `Eigen::ConjugateGradient` (khởi tạo ấm, thuần MPL-2.0) hoặc `Eigen::SparseLU` (thuần MPL-2.0).

---

## 2. Ràng buộc Hạ tầng & Tài sản Cục bộ của `TubeCAD` (Đã kiểm chứng trên đĩa)

- **Desktop Windows MSVC x64 ([CMakeLists.txt](../../../CMakeLists.txt#L13-L50)):** MSVC 14.44, `C++17`, CRT bắt buộc **`/MD`** (`MultiThreaded$<$<CONFIG:Debug>:Debug>DLL`), `Qt 6.8.3`, `VTK 9.3.1`, `OpenCASCADE 7.9.0`, `Eigen 3.4.0`. SDK cục bộ có `tbb-2021.13.0-x64` (**oneTBB 2021**), `rapidjson`, `zlib`, `freeimage`, `freetype`, `glfw`, `tcltk`; **KHÔNG có Boost, CGAL, SuiteSparse, spdlog, Gurobi**.
- **WebAssembly ([cmake/TubeCADWasm.cmake](../../../cmake/TubeCADWasm.cmake#L1-L139), [src/wasm/CMakeLists.txt](../../../src/wasm/CMakeLists.txt#L1-L85)):** Emscripten `3.1.56`, `-O3 -flto -fwasm-exceptions -msimd128`, **single-threaded (không `-pthread`, cấm `std::thread`)**, `-sSUPPORT_LONGJMP=0`, `-sSTACK_SIZE=5242880`, cấm `-DNo_Exception`. Bundle hiện tại `tubecad_kernel.wasm` = `31,424,304 B` (`29.97 MiB` / Brotli `6.24 MiB`), đã có sẵn OCCT 7.9.0 + Eigen 3.4.0 + Qt6 Core headless.
- **Guardrails 4 tầng ([check_guardrails.ps1](../../../.agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1#L1-L150), [guardrails_baseline.json](../../../.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json#L1-L65)):**
  - First-party mới: `.cpp <= 550` dòng, `.h/.hpp <= 220` dòng; thư viện bên thứ 3 đặt dưới `/thirdparty/` được loại trừ tự động (`excludedSubpaths`).
  - Lưu ý thực tế: `TubeCAD.Scan` là `0` OCCT/Qt/VTK, còn `TubeCAD.Geometry` hiện **có link OCCT** (`TKernel, TKMath, TKG3d, TKBRep`). Khi tạo 2 module mới `libs/TubeCAD.SubDCore/` (Layer 1, `0` OCCT/Qt/VTK) và `libs/TubeCAD.SurfaceBRep/` (Layer 2, OCCT headless, `0` QtWidgets/QtGui/VTK), **bắt buộc bổ sung cả 2 prefix vào `strictNoGuiOrVtkPrefixes` trong `guardrails_baseline.json`**.
- **Tài sản sẵn có tái sử dụng ngay:**
  - [StlStreamIngestor.h](../../../libs/TubeCAD.Scan/include/TubeCAD/Scan/StlStreamIngestor.h), [ScanBvh.h](../../../libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanBvh.h) (`raycast`, `closestPoint`, `queryBox`, `queryRadius`, `queryPlane`, dựng `7.33M` tris trong `~3.7 s`).
  - [ScanPrepOps.cpp](../../../libs/TubeCAD.Scan/src/ScanPrepOps.cpp#L83-L225): đã có sẵn `QuantizedVertexWeldTable` + `DisjointSetUnion` (tái dùng cho `ScanRoiMeshCleaner`).
  - [StepPartExporter.cpp](../../../libs/TubeCAD.Model/src/Persistence/StepPartExporter.cpp#L118-L299): pipeline xuất STEP đơn vị `MM` + `BRepCheck_Analyzer`.
  - [ExtrudeUpToStl.cpp](../../../libs/TubeCAD.Model/src/Features/ExtrudeUpToStl.cpp#L159-L276): mẫu `validateOrFixSolid()` (`BRepCheck_Analyzer` + `ShapeFix_Shape`) và `BRepBuilderAPI_Sewing` *(lưu ý: `ExtrudeUpToStl.cpp` chỉ mới khâu tam giác phẳng fallback và dựng 1 mặt B-Spline đơn lẻ, nên multi-patch B-Spline sewing + tách cạnh T-junction là năng lực mới phải kiểm chứng chặt ở POC)*.

---

## 3. Khảo sát chi tiết mã nguồn thật của 11 ứng viên (3 cụm)

### Cụm 1 — Sub-D & `Sub-D → OCCT B-Rep`

#### 1.1. `PixarAnimationStudios/OpenSubdiv` (`v3_8_0`, `TOST 1.0 ≈ Apache-2.0`) — **CHỌN LÀM CORE CHÍNH**
- **Build & Dependencies:** Mặc định **`C++17`**, `MSVC_STATIC_CRT=OFF` (`/MD`). Target `osd_static_cpu` gồm đúng **47 file `.cpp`** (`sdc` + `vtr` + `far` + `bfr` + `osd_cpu`), **`0` dependency ngoài** khi bật cờ tắt GPU/OMP/TBB (`-DNO_OMP=1 -DNO_TBB=1 -DNO_CUDA=1 -DNO_OPENCL=1 -DNO_OPENGL=1 -DNO_DX=1 -DNO_METAL=1 -DNO_PTEX=1 -DNO_GLFW=1 -DNO_EXAMPLES=1 -DNO_TUTORIALS=1 -DNO_REGRESSION=1 -DNO_DOC=1 -DBUILD_SHARED_LIBS=OFF`). Biên dịch sạch cả MSVC x64 `/MD` lẫn Emscripten 3.1.56 single-thread.
- **Kiến trúc toán học phù hợp CAD (`double` precision):**
  - **`Bfr::Surface<double>` + `Bfr::SurfaceFactoryCache` (`opensubdiv/bfr/surface.h`):** Đánh giá mặt giới hạn và xuất stencil tuyến tính `(sP, sDu, sDv)` **cục bộ theo từng mặt có cache** mà không phải dựng lại toàn bộ `TopologyRefiner` → cực nhanh cho `Live Retopo` (`K-REQ-05`), kéo đỉnh realtime và `Shrink Wrap`.
  - **`Far::LimitStencilTableFactoryReal<double>` (`stencilTableFactory.h` L192–257):** Hỗ trợ tính đồng loạt stencil `D0, D1, D2` (`generate2ndDerivatives = true`) tại tập tọa độ `(ptexIdx, s, t)` bất kỳ (lưu ý: phải chạy trên `RefineAdaptive`, không dùng `RefineUniform` vì sẽ rơi về bilinear).
  - **`Far::PatchTable` (`ENDCAP_BSPLINE_BASIS`, `catmarkPatchBuilder.cpp` L1450–1790):** Xuất patch bicubic B-Spline kín nước $C^0$ tuyệt đối quanh EV, hỗ trợ semi-sharp & infinite crease (`0..10`, `useInfSharpPatch = true`). Cần xử lý 3 điểm bắt buộc phía bridge: (a) áp phản xạ biên ảo (`adjustBSplineBoundaryWeights`) đủ 4 bit `PatchParam::GetBoundary()`; (b) chia đôi cạnh `PatchParam::GetTransition()` tại `t = 0.5` trước `BRepBuilderAPI_Sewing`; (c) tăng `maxIsolationLevel = 2..3` (hoặc fallback nội suy cục bộ bằng `Bfr::Surface<double>`) để nén góc lệch $G^1$ do `convertFromGregory` bỏ 4 điểm twist `fm` xuống `<= 0.5°`.
- **Giới hạn:** Bất biến (*immutable*), không có bộ sửa topo → phải đi kèm lớp `SubDCage` nhẹ tự viết.

#### 1.2. `SubDCage` Half-Edge tự viết (C++17 + Eigen, ~800–1,100 dòng) — **CHỌN LÀM LỚP CAGE BỔ TRỢ**
- **Không tự viết lại evaluator Catmull-Clark/Stam/Chaikin** (tốn 4–6 tuần, rủi ro bug cao ở EV + crease + open boundary).
- **Chỉ tự viết lớp `SubDCage` nhẹ** quản lý chỉnh sửa topo (`Extrude`, `Insert Edge Loop`, `Bridge`, `Knife`, `Erase/Delete`, `Merge/Sew`, `Quad Fill`, `Mirror`, `crease 0..10`, `boundaryGroupTag`) + `SubDCageThickener`, rồi chuyển dữ liệu sang `OpenSubdiv`.

#### 1.3. `sedatkrn/FcSubDModelerWB` (MIT, Python `subd_modeler.py` 16,767 dòng) — **THAM KHẢO THUẬT TOÁN**
- Không nhúng trực tiếp vào C++/WASM nhưng cho 2 tham khảo rất thực chiến:
  - **`shell()` (L1473–1575 — chuẩn mẫu cho `K-REQ-06`):** Offset trực tiếp ở **tầng Control Cage** (vì offset limit surface làm đẩy CV xuyên mặt ngoài ở góc nhọn) bằng angle-weighted normal + hệ số bù đều độ dày góc sắc `k_even = 1 / clip(cw/ws, 0.5, 1.0)` + lọc quadric IRLS (Tukey) chống hằn chi tiết nhỏ trên vỏ trong + rút ngắn bước chống tự cắt + dải viền phẳng (`flat=True`, `crease=100%`).
  - **`solid_patches()` / `subd_solid()` (L2617–2696):** Tham khảo kỹ thuật `_cubic_interp` cho lõi EV (đồng thời tránh 2 nhược điểm của nó: không có Face Packing và không tách tường minh cạnh T-junction trước `sewShape`).

#### 1.4. `jovobe/tsl` (MIT / Apache-2.0, dừng 2019) — **LOẠI**
- Bắt buộc `find_package(BLAS REQUIRED)` (OpenBLAS nặng khi build MSVC/WASM), đọc bảng trị riêng lúc runtime; `surface_evaluator.cpp` **chưa hỗ trợ biên hở** (`EXPECT_NO_BORDER` / `TODO`), gọi `panic()` nếu 1 mặt có `>= 2` EV, không có semi-sharp crease, không có cầu nối OCCT.

---

### Cụm 2 — Auto `Quad Wrap` trên STL Scan (Bắt buộc hỗ trợ Open Shell)

#### 2.1. `wjakob/instant-meshes` (Modified BSD-3, dừng 2022) — **CHỌN LÀM CORE CHÍNH (IN-PROCESS + WASM)**
- **Ưu thế quyết định:** 23 file lõi có `0` dòng NanoGUI/GLFW/OpenGL; chạy siêu nhanh (`0.5–3 s` trên `50k–200k` tris); hỗ trợ gốc **Open Shell** (`-b` `align_to_boundaries` khóa hướng `CQ` & vị trí `CO` dọc toàn bộ cạnh `E2E[i] == INVALID` và lan truyền đa phân giải), hỗ trợ **gân sắc** (`-c` `generate_crease_normals` + **xuất thẳng `std::set<uint32_t> crease_out`** trong `extract_graph()` để gắn tự động `Hard Edge 100%` sang `SubDCage`!), và hỗ trợ gốc nét vẽ dẫn hướng dòng lưới (*flow strokes*).
- **Kiểm toán nợ kỹ thuật khi port sang `TubeCAD` (`oneTBB 2021` + Emscripten 3.1.56 single-thread):**
  1. `src/bvh.cpp` (898 dòng) dùng **`tbb::task` (4×) + `tbb::empty_task` (1×)** đã bị xóa trong `oneTBB 2021.13.0` → **XÓA HẲN `bvh.cpp`** và bọc ~40 dòng gọi thẳng `TubeCAD::Scan::ScanBvh::closestPoint()` (hoặc đặt `smooth_iter = 0` nhường reprojection cho `ShrinkWrapSolver`).
  2. `Optimizer` (`src/field.h` L209) tạo **`std::thread mThread`** chạy nền → **BỎ HẲN `Optimizer`** và gọi đồng bộ `optimize_orientations()` + `optimize_positions()` để không crash WASM.
  3. `ext/pss/parallel_stable_sort.h` cũng dùng `tbb::task` → thay 2 chỗ gọi (`hierarchy.cpp:63`, `extract.cpp:184`) bằng `std::stable_sort`.
  4. Viết shim ~150–200 dòng cho các API còn lại: `blocked_range`, `parallel_for`, `parallel_reduce` (`6×`), `parallel_deterministic_reduce` (`3×`), `parallel_sort` (`2×`), `spin_mutex` (`16×`, bắt buộc movable `atomic_flag` vì có `std::vector<tbb::spin_mutex>`!), `concurrent_vector` (`1×`), `concurrent_priority_queue` (`1×`) — Desktop nối `oneapi::tbb`, WASM chạy tuần tự.
  5. Chú ý 2 chi tiết thuật toán: Step 9 (`pure_quad = true`) là chia trung điểm barycentric nhân `4×` số mặt (phải truyền `targetFaces / 4` khi tính scale); Step 11 (`remove_nonmanifold()`) có thể đục lỗ nhỏ nếu biên đầu vào bẩn → che chắn bằng `ScanRoiMeshCleaner` ở đầu vào và kiểm tra vá lỗ quad sau extract.

#### 2.2. `cgg-bern/quadwild-bimdf` (`v0.0.2`, GPL-3.0, cập nhật 2026) — **OPTIONAL DESKTOP SIDECAR (A/B BENCHMARK)**
- **Trần chất lượng dòng lưới cao nhất:** Thay Gurobi bằng Bi-MDF flow (`qr_flow.cpp` + LEMON + Satsuma, `-DSATSUMA_ENABLE_BLOSSOM5=0`). Đã xác minh mã nguồn hỗ trợ **Open Shell** (`mesh_field_smoother.h` `align_borders = true`, `qr_flow.cpp` `Node boundary = bimdf.add_node()`).
- **Lý do KHÔNG nhúng thư viện in-process:** Yêu cầu **`C++20`**, cứng CRT **`/MT`** (`CMakeLists.txt` L29 xung đột trực tiếp với `/MD` của TubeCAD!), kéo **12 submodule** (`vcglib, OpenMesh, CoMISo, libigl, eigen, satsuma, lemon, xfield_tracer, json, timekeeper, blossom5, cmake-library`) + `lpsolve` + `FetchContent` `gmm-5.4.2`; không chạy được WASM; có rủi ro chạy chậm đơn luồng (Issue `#18`) và bùng RAM/crash trên một số mesh (Issue `#26`).
- **Cách dùng tối ưu:** Cắm sau `IQuadRemeshAdapter` bằng **`QuadWildCliAdapter` chạy out-of-process trên Desktop** (dùng binary release `v0.0.2`) để đối chiếu A/B chất lượng dòng lưới trên `PG1_aligned.stl` mà **0 xung đột `/MT`, 0 lây nhiễm GPL-3.0 vào nhân chính**.

#### 2.3. `hjwdzh/quadriflow` (MIT, dừng 2019) — **LOẠI**
- Bắt buộc `find_package(Boost REQUIRED)` cho `BoykovMaxFlowHelper` (`src/flow.hpp`); truyền `-O3` bị MSVC bỏ qua (rơi về `/O1`); `src/subdivide.cpp` L503–511 gọi **`exit(0)`** khi gặp non-manifold; bước SAT flip chỉ chạy Unix (`minisat` + `timeout`); và **yếu trên Open Shell** (Issues `#16`, `#19`: bước flow dễ phá biên hở). Thua `instant-meshes` về tốc độ/độ bền/WASM và thua `quadwild-bimdf` về chất lượng.

#### 2.4. `komietty/metriko` (MPL-2.0, 2026) — **WATCHLIST (LOẠI HIỆN TẠI)**
- `README.md` xác nhận dealbreaker: **`"Meshes with boundaries are currently not supported (planned)."`** — không xử lý được mảng dàn áo hở cắt từ `PG1_aligned.stl`. Đồng thời đòi `C++23` + `CMake >= 3.28` + `libigl v2.6.4`.

---

### Cụm 3 — Surface Fitting & OCCT Bridge

#### 3.1. `OCCT 7.9.0` Native (LGPL-2.1 + Exception — Đã có sẵn MSVC x64 & WASM) — **CHỌN LÀM CORE CHÍNH**
- Có đủ toàn bộ bộ dựng B-Rep, Boolean, Fillet, STEP và fallback N-sided (`BRepFill_Filling` / `GeomPlate_BuildPlateSurface`).
- **Quy tắc bắt buộc tránh bug OCCT 7.9.0 L215:** Dựng trực tiếp `Geom_BSplineSurface` $C^2$ bằng Boehm endpoint clamping cho cụm $M \times N$ ô regular (nhanh hơn, chính xác hơn và không chạm vào constructor 3 tham số lỗi của `GeomConvert_CompBezierSurfacesToBSplineSurface`).
- **Hạn chế:** `BRepOffsetAPI_MakeThickSolid` hay chết trên vỏ cong tự do → giải quyết bằng `SubDCageThickener` (`K-REQ-06`).

#### 3.2. `Analysis Situs` & `Mobius` (BSD-3) — **OPTIONAL TIER-2 (KHÔNG ĐƯA VÀO POC/MVP)**
- `Analysis Situs` có cờ `BUILD_ALGO_ONLY=ON` (tắt VTK/Qt/Tcl/Freetype/FreeImage), nhưng `asiAlgo` vẫn kéo `asiActiveData` (`asiAlgo_PatchJointAdaptor` & `asiAlgo_JoinSurf` kế thừa `ActAPI_IAlgorithm`), `Mobius`, `OCCT`, `Eigen`; `Mobius/CMakeLists.txt` cứng `3RDPARTY_DIR` và thiếu cấu hình Emscripten.
- **Giá trị giữ làm Tier-2 sau MVP:** Có thể port lẻ các thuật toán sạch (đặc biệt **`asiAlgo_AppSurf2`** chỉ kế thừa `mobius::geom_IAlgorithm`, không dính `ActiveData`, cùng `Mobius::geom_ApproxBSurf`/`geom_FairBSurf` và `CTiglCurvesToSurface` Apache-2.0 cho Gordon Surface) sau `ISurfaceFillAdapter`.

#### 3.3. `SINTEF-Geometry/GoTools` (`v5.0.0`, AGPL-3.0) — **LOẠI**
- `C++14` + `newmat`/`sisl` cũ; `gotools-core/CMakeLists.txt` bắt buộc `find_package(spdlog REQUIRED)` (không có trong SDK TubeCAD); không có Sub-D, không có Auto Quad Remesh, không có cầu nối OCCT (chỉ `.g2`/IGES); giấy phép `AGPL-3.0` tạo rủi ro copyleft cao (cả trên Web Lite WASM) mà không hơn `OpenSubdiv + OCCT 7.9.0 + Eigen`.

---

## 4. Ma trận Chấm điểm Quyết định (`K-REQ-01..08` × Effort × Rủi ro tích hợp)

*Thang điểm `K-REQ`: `0` = không hỗ trợ / loại cứng, `1` = yếu / vá nhiều, `2` = đạt một phần, `3` = mạnh / đạt chuẩn mục tiêu.*

| Ứng viên (Cụm) | License | `K-01` SubD | `K-02` BRep/Pack | `K-03` ShrinkWrap | `K-04` QuadWrap (Open) | `K-05` Retopo | `K-06` Thicken | `K-07` CAD G0/G1 | `K-08` MSVC+WASM | Effort tích hợp | Rủi ro tích hợp | Quyết định |
| :--- | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| **`OpenSubdiv v3.8.0`** (C1) | TOST 1.0 (≈Apache-2) | **3** *(Far+Bfr)* | **2.5** *(C0 exact; G1 iso≥2)* | **3** *(D0/D1/D2)* | 0 | **3** *(Bfr cache)* | 1 | **3** *(+Eigen)* | **3** *(C++17, 0 dep)* | **Thấp** (2–3d) | **Thấp** | **CORE CHÍNH** |
| **`SubDCage` tự viết** (C1) | First-party | **3** *(edit)* | 1 | 1 | 0 | **3** *(+ScanBvh)* | **3** *(cage offset)* | 2 | **3** *(C++17)* | **TB** (5–8d) | **Thấp** | **CORE CHÍNH** |
| **`FcSubDModelerWB`** (C1) | MIT (Python) | 2 | 2 *(no pack)* | 1 *(Drape)* | 0 | 2 | **3** *(ref mẫu)* | 2 | 0 *(Python)* | N/A | N/A | **Tham khảo thuật toán** |
| **`jovobe/tsl`** (C1) | MIT/Apache | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 *(BLAS)* | Cao | Rất cao | **LOẠI** |
| **`instant-meshes` core** (C2) | BSD-3 | 0 | 0 | 0 | **2.5** *(Open+`crease_out`)* | **2** *(strokes)* | 0 | 0 | **2.5** *(bỏ bvh/Opt + shim ~180L)* | **Thấp–TB** (4–6d) | **Thấp–TB** | **CORE CHÍNH** (In-Process + WASM) |
| **`quadwild-bimdf`** (C2) | GPL-3.0 | 0 | 0 | 0 | **3*** *(trần CL; RAM #26)* | 0 *(chậm)* | 0 | 0 | **1** *(Desktop CLI; C++20 `/MT`)* | **Thấp** (CLI: 2d) / **Rất cao** (lib) | **TB** | **OPTIONAL SIDECAR** (Desktop A/B) |
| **`quadriflow`** (C2) | MIT | 0 | 0 | 0 | **1** *(biên vỡ #16/#19)* | 0 | 0 | 0 | **1** *(Boost + `-O3`)* | TB (5–7d) | **Cao** | **LOẠI** |
| **`komietty/metriko`** (C2) | MPL-2.0 | 0 | 0 | 0 | **0** *(NO open shell!)* | 0 | 0 | 0 | **1** *(C++23)* | TB | **Cao** | **WATCHLIST 2027** |
| **`OCCT 7.9.0` Native** (C3) | LGPL-2.1+Ex | 0 | **3** *(direct $C^2$ pack)* | 0 | 0 | 0 | 1 | **2.5** *(BRep+Sewing)* | **3** *(đã có sẵn)* | **Thấp** (3–5d) | **Thấp** *(né L215)* | **CORE CHÍNH** |
| **`Analysis Situs` / `Mobius`** (C3) | BSD-3 | 0 | 2 *(JoinSurf)* | 2.5 *(AppSurf2)* | 0 | 0 | 0 | 2 *(PatchJoint)* | 1 *(AS)* / **2.5** *(Mobius)* | Cao / TB | TB | **OPTIONAL TIER-2** (`AppSurf2`/Gordon) |
| **`SINTEF GoTools`** (C3) | AGPL-3.0 | 0 | 1 *(no OCCT)* | 2 *(1-patch)* | 0 | 0 | 0 | 1 | **1** *(spdlog + AGPL)* | Cao | **Cao** | **LOẠI** |

---

## 5. Kiến trúc Modular Adapter Đề xuất (Chuẩn 4 tầng + Guardrails TubeCAD)

```text
Layer 4 (UI/Tools):   SurfaceRibbon + SurfaceRetopoTools (DrawEdges, PaintFaces, WrapAround, QuadWrap, ShrinkWrap, Thicken, Convert)
                             │  (PropertySchema -> FloatingCommandCard + QUndoCommand)
Layer 3 (Viewer):     SubDCageOverlay (Cage/Limit/Crease/Boundary colors, Zebra shader, Signed-Distance LUT, PolygonOffset Push-Back)
                             │
Layer 2 (Pure OCCT):  libs/TubeCAD.SurfaceBRep   [MSVC /MD + Emscripten 3.1.56 WASM | đăng ký strictNoGuiOrVtkPrefixes]
                       ├── ISubDToBRepBridge  ──► OcctPatchBridge:
                       │                           (1) Face Packing: gom cụm chữ nhật M×N regular không cắt Crease100%/Boundary/Transition
                       │                               -> dựng TRỰC TIẾP 1 Geom_BSplineSurface C2 (Boehm clamping [4,1,...,1,4])
                       │                                  (KHÔNG dùng CompBezierSurfacesToBSplineSurface 3-arg bị bug L215!)
                       │                           (2) EV / Crease: Far::PatchTable (ENDCAP_BSPLINE_BASIS, iso=2..3) + 4-bit phantom boundary
                       │                               (fallback Bfr::Surface<double> clamped cubic nếu góc G1 tại EV > 0.5°)
                       │                           (3) Tách tường minh cạnh Transition (t=0.5) -> BRepBuilderAPI_Sewing(1e-3)
                       │                               -> BRepBuilderAPI_MakeSolid -> BRepCheck_Analyzer + ShapeFix_Shape
                       ├── CadBoundaryBridge  ──► Lấy mẫu TopoDS_Face/Edge (P, N qua BRepLProp_SLProps) -> đẩy vào Eigen solver
                       │                           + Delete & Knit (BRepTools_ReShape + BRepBuilderAPI_Sewing)
                       └── ISurfaceFillAdapter──► OcctPlateFillAdapter (BRepFill_Filling; Tier-2 tương lai cắm Mobius/asiAlgo_AppSurf2)
                             │
Layer 1 (Pure Math):  libs/TubeCAD.SubDCore      [MSVC /MD + Emscripten 3.1.56 WASM | 0 Qt/VTK/OCCT | C++17 + Eigen3 + TubeCAD.Scan]
                       ├── SubDCage           ──► Mutable Half-Edge (quad/ngon, open shell, crease 0..10, boundaryGroupTag, Mirror)
                       ├── SubDCageThickener  ──► Chiến lược FcSubDModelerWB::shell(): angle-weighted normal + k_even∈[1,2]
                       │                           + optional Tukey quadric filter + local BVH self-intersection guard
                       │                           + flat rim (giữ valence=4 dọc viền, crease=10.0)
                       ├── ISubDEvaluator     ──► OpenSubdivEvaluator (thirdparty/opensubdiv: sdc+vtr+far+bfr+osd_cpu, double precision)
                       │                           • Bfr::Surface<double> + SurfaceFactoryCache -> Live Retopo & tương tác cục bộ
                       │                           • Far::LimitStencilTableFactoryReal<double>(D0,D1,D2) -> ShrinkWrap batch
                       │                           • Far::PatchTable (ENDCAP_BSPLINE_BASIS) -> xuất patch sang Layer 2
                       ├── ShrinkWrapSolver   ──► 3–5 vòng Gauss-Newton (Eigen::ConjugateGradient / SparseLU, EIGEN_MPL2_ONLY):
                       │                           point-to-plane residual + outlier gate (góc <=60°, loại hit mép lỗ scan)
                       │                           + boundary 2nd-order curve fairing + interior thin-plate energy (Dss/Dst/Dtt)
                       │                           -> Level 0 + optional Level 1 Bake into Offset / LOD
                       ├── ScanRoiMeshCleaner ──► Tái dùng QuantizedVertexWeldTable + DSU của TubeCAD.Scan:
                       │                           weld 1e-4 mm -> post-crop largest component / seed pick -> tách pinch vertices
                       │                           -> vá tùy chọn lỗ kim (<=30 cạnh) + cắt phẳng/làm mượt biên răng cưa
                       ├── SignedDistanceMap  ──► ScanBvh::closestPoint() + dot(N) cho Distance Heatmap < 50 ms
                       └── IQuadRemeshAdapter ──► [Primary]  InstantMeshesAdapter (thirdparty/instant-meshes-core: bỏ bvh.cpp,
                                              │              Optimizer, ext/pss, meshio; dùng ScanBvh + shim ~180L + nối crease_out)
                                              └── [Desktop Sidecar] QuadWildCliAdapter (out-of-process quadwild + quad_from_patches)
```

### Công thức tối ưu chung cho `Shrink Wrap` (`K-REQ-03`) & `CAD G0/G1` (`K-REQ-07`)

$$\min_{C} \sum_{i \in \mathcal{V}_{\text{valid}}} w_i \left\| n_i^\top (L_i C - p_i) \right\|_2^2 + \lambda_{\text{tan}} \|L_i C - p_i\|_2^2 + \lambda_{\text{bdy}} \|D_2^{\text{bdy}} C\|_2^2 + \lambda_{\text{plate}} \left(\|L_{uu} C\|_2^2 + 2\|L_{uv} C\|_2^2 + \|L_{vv} C\|_2^2\right) + \lambda_{G0}\|L_{\text{cad}} C - P_{\text{cad}}\|_2^2 + \lambda_{G1}\left(\|N_{\text{cad}}^\top (L_u C)\|_2^2 + \|N_{\text{cad}}^\top (L_v C)\|_2^2\right)$$

- `L_i, L_u, L_v, L_uu, L_uv, L_vv` sinh trực tiếp ở độ chính xác `double` từ `OpenSubdiv`.
- Tập mẫu hợp lệ $\mathcal{V}_{\text{valid}}$ loại bỏ điểm có $N_S \cdot N_{\text{scan}} < \cos 60^\circ$, khoảng cách $> d_{\max}$, hoặc điểm chiếu rơi trúng cạnh biên lỗ rách của scan.
- Ma trận hệ phương trình thưa kích thước `300..2,000` CVs giải cực nhanh (`5–25 ms`/vòng) bằng **`Eigen::ConjugateGradient`** (khởi tạo ấm từ $C^{(k)}$) hoặc **`Eigen::SparseLU`** (cả 2 đều thuần `EIGEN_MPL2_ONLY`, không dính LGPL).

---

## 6. Thiết kế POC kiểm chứng nhanh trên `PG1_aligned.stl` (Headless C++, chưa sửa code sản phẩm)

**Mục tiêu:** Dựng 1 binary test headless độc lập `poc_pg1_surface_pipeline` kiểm chứng end-to-end 6 bước trên **đúng mảng ốp dàn áo thực tế của `PG1_aligned.stl`** (ước lượng **9–11 ngày công**, chia 4 micro-slices ưu tiên kiểm chứng rủi ro cao nhất trước).

- **Mẫu kiểm chứng chính (ROI A — ốp hông `-Z`):** `X ∈ [-320, -40], Y ∈ [200, 500], Z <= -60 mm` → `95,884` tris → mảnh lớn nhất **`64,051` tris** (`~284×306×84 mm`, `1,557` cạnh gân sắc `> 35°`, `25` vòng biên, `3` đỉnh pinch).
- **Mẫu kiểm chứng phụ (ROI B — ốp hông `+Z`):** `X ∈ [-280, -70], Y ∈ [-100, 200], Z ∈ [75, 160] mm` → `116,618` tris → mảnh lớn nhất **`49,641` tris**.

| Bước POC | Thành phần thực thi | Đầu vào → Đầu ra | Tiêu chí PASS định lượng |
| :--- | :--- | :--- | :--- |
| **1. Crop, Isolate & Clean ROI** | `StlStreamIngestor` + `ScanBvh::queryBox` + `ScanRoiMeshCleaner` (weld `1e-4 mm`, **lọc mảnh lớn nhất sau crop**, tách `3` đỉnh pinch, vá tùy chọn `8` lỗ kim `<=30` cạnh, làm mượt biên răng cưa) | `PG1_aligned.stl` (`7.33M` tris) → Open manifold mesh `~64k` tris | `0` degenerate tris, `0` non-manifold edges, `0` pinch vertices, `1` component duy nhất, `< 4.5 s` (gồm dựng BVH). |
| **2. Auto `Quad Wrap` (Open Shell)** | `InstantMeshesAdapter` đồng bộ (`align_to_boundaries=true`, `creaseAngle=35°`, `pure_quad=true` với `targetFaces/4` nhắm `300–600` quads, nối `crease_out` → `Hard Edge 100%`) + *A/B tùy chọn với binary `quadwild-bimdf v0.0.2`* | Open shell `~64k` tris → Coarse `SubDCage` hở kèm nhãn crease | `< 5 s` (Instant Meshes), tỷ lệ quad `>= 95%` (`100%` với `pure_quad`), `0` lỗ rách nội bộ do Step 11 đục, bám sát biên hở & gân sắc. |
| **3. `Shrink Wrap` (Open-Shell Safe)** | `OpenSubdivEvaluator` (`D0/D1/D2`) + `ScanBvh` + `ShrinkWrapSolver` (3–5 vòng Gauss-Newton point-to-plane + hole-rim gate + boundary 2nd-order fairing; Level 0 → optional Level 1 Bake) | Coarse `SubDCage` → Fitted `SubDCage` ôm sát STL | **RMS `<= 0.15 mm`**, **Max `<= 0.50 mm`** (trên vùng có dữ liệu scan), diện tích biên không co rút quá `2%`, không nhăn quanh lỗ scan, `0` tự cắt, `< 2 s`. |
| **4. `Sub-D Cage Thicken`** | `SubDCageThickener` (`t = 2.5 mm` vào trong, `k_even ∈ [1,2]`, local BVH guard, `flat rim` giữ `valence=4` dọc viền, `crease = 10.0` hai mép viền) | Open `SubDCage` → Closed manifold `SubDCage` dày `2.5 mm` | `0` open edges, `0` non-manifold edges, `0` tự cắt vỏ trong–ngoài, bề dày đo thực `2.5 ± 0.15 mm`. |
| **5. `Sub-D → OCCT Solid` + Direct $C^2$ Packing** | `OcctPatchBridge` (Direct `Geom_BSplineSurface` $C^2$ cho khối regular $M\times N$; `ENDCAP_BSPLINE_BASIS` `iso=2` vs `3` cho EV; tách cạnh `Transition` tại `t=0.5`; `BRepBuilderAPI_Sewing(1e-3)`) | Closed `SubDCage` → `TopoDS_Solid` + bảng so sánh `Normal` vs `1-to-1` + góc $G^1$ tại EV | `BRepCheck_Analyzer == true`, `NbFreeEdges == 0`, `Volume > 0`, số face `Normal` giảm `>= 40%` so với `1-to-1`, độ lệch B-Rep vs limit surface `< 0.02 mm`, **góc lệch $G^1$ tại cạnh EV `<= 0.5°`**. |
| **6. Cắt lỗ ốc + Fillet + STEP Round-Trip** | `BRepAlgoAPI_Cut` (2 lỗ trụ `Ø8.5 mm` xuyên vỏ, `SetFuzzyValue(1e-3)`) + `BRepFilletAPI_MakeFillet` (`R = 0.8 mm` dọc mép viền crease 100%) + `StepPartExporter` (`MM`) → đọc lại bằng `STEPControl_Reader` | `TopoDS_Solid` → `poc_pg1_fairing.step` → re-import | **Gate 6A (bắt buộc):** Cut `IsDone == true`, STEP re-import `BRepCheck == true`, thể tích giảm khớp 2 lỗ (`< 1%`). **Gate 6B (Fillet):** `R = 0.8 mm` `IsDone == true` (nếu lỗi ở cạnh cụ thể, ghi log nguyên nhân $G^1$/bán kính cong để tinh chỉnh `iso` hoặc viền). |

### Lộ trình thực thi POC theo 4 micro-slices (~9–11 ngày công)
- **Slice P1 (2–3 ngày — Khóa rủi ro lớn nhất trước):** Vendor `OpenSubdiv v3.8.0` (`osd_static_cpu`) dưới `libs/TubeCAD.SubDCore/thirdparty/opensubdiv/` → **kiểm build thật đồng thời MSVC x64 `/MD` & Emscripten 3.1.56 WASM** (đo delta `.wasm` / `.wasm.br`) + `SubDCage` tối thiểu + `OcctPatchBridge` (Direct $C^2$ Face Packing + `ENDCAP_BSPLINE_BASIS` + transition split). Đo thực nghiệm **góc lệch $G^1$ cạnh EV ở `iso = 2` vs `3`**, `BRepCheck`, `Cut`, `Fillet`, `STEP`.
- **Slice P2 (2 ngày):** Triển khai `SubDCageThickener` + `ShrinkWrapSolver` (point-to-plane + hole-rim gate + boundary 2nd-order fairing, so sánh tốc độ `Eigen::ConjugateGradient` vs `SparseLU`), kiểm chứng trên mặt cong hở tổng hợp có lỗ thủng đạt RMS `< 0.05 mm` không co biên.
- **Slice P3 (3–4 ngày):** Vendor `instant-meshes` headless core (xóa `bvh.cpp` & `Optimizer` & `ext/pss`, bọc `ScanBvh`, shim ~180 dòng cho `oneTBB 2021` & WASM, nối `crease_out`) + `ScanRoiMeshCleaner` (re-use `QuantizedVertexWeldTable`, lọc component sau crop, tách pinch, làm mượt biên) → **kiểm build & chạy trên cả MSVC x64 lẫn WASM**.
- **Slice P4 (2 ngày):** Chạy full POC 6 bước trên ROI A (`64k` tris) & ROI B (`49.6k` tris) của `PG1_aligned.stl` + A/B benchmark tùy chọn với binary `quadwild-bimdf v0.0.2` CLI; xuất toàn bộ bảng chỉ số + `poc_pg1_fairing.step` vào `debug_output/`.

---

## 7. 4 điểm còn mở cần kiểm chứng thực nghiệm trong POC (không đoán trước)

1. **Góc lệch $G^1$ thực tế tại EV của `ENDCAP_BSPLINE_BASIS` & độ bền `BRepFilletAPI_MakeFillet`:** Cần đo trực tiếp ở Slice P1 xem `maxIsolationLevel = 2` đã đủ đạt `<= 0.5°` và chạy mượt `Fillet R = 0.8 mm` hay phải dùng `maxIsolationLevel = 3` / fallback nội suy cục bộ `Bfr::Surface<double>`.
2. **Hành vi `instant-meshes` vs `quadwild-bimdf v0.0.2` trên 16 lỗ rách scan vừa của ROI A (`64k` tris):** Cần chạy A/B thực nghiệm ở Slice P4 để đo xem `instant-meshes` có tạo quad méo bắc qua lỗ hay bị `remove_nonmanifold()` đục thêm lỗ không, và `quadwild-bimdf` có gặp bug tăng RAM (Issue `#26`) trên tấm có `25` vòng biên hay không.
3. **Dung lượng & hiệu năng thực trên `Emscripten 3.1.56 WASM`:** Cần biên dịch `em++` thật ở Slice P1 & P3 để đo chính xác delta kích thước trên nền `29.97 MiB` (`6.24 MiB` Brotli) và thời gian chạy `InstantMeshesAdapter` đơn luồng trong Web Worker.
4. **Đặt tên topo bền vững (`Persistent TopoRef`) cho cạnh `Boundary` sau POC:** Khi tích hợp vào `TubeCAD.Model` (sau khi POC PASS), cần thiết kế ánh xạ ID ổn định từ `boundaryGroupTag` của `SubDCage` sang `TopoDS_Face/Edge` để các lệnh cơ khí phía sau (`Fillet`, `Hole`, `Mate`) không mất tham chiếu khi người dùng quay lại sửa dáng Sub-D.
