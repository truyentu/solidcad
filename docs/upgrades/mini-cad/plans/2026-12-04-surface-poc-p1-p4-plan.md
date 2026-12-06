# Kế hoạch Thực thi Headless POC Surface / Sub-D & Scan Retopo (`Slice P1 → P4`)

- **Ngày tạo:** 2026-12-04
- **Trạng thái:** `APPROVED_FOR_EXECUTION` (User phê duyệt chạy liên hoàn `P1 → P4`, 100% Headless & cô lập hoàn toàn khỏi UI / Ribbon / Viewer / Web Lite)
- **Đầu vào tham chiếu:**
  - [research-power-surfacing-workflow-and-kernel-reqs-2026-12-04.md](../research-power-surfacing-workflow-and-kernel-reqs-2026-12-04.md) (`K-REQ-01..K-REQ-08`)
  - [research-surface-kernel-survey-and-roi-2026-12-04.md](../research-surface-kernel-survey-and-roi-2026-12-04.md) (5 phát hiện kỹ thuật & thiết kế POC 6 bước trên `PG1_aligned.stl`)

## 1. Phạm vi & Bất biến Bắt buộc

1. **Hai thư viện lõi mới (cô lập, không đụng UI/Viewer/Web Lite):**
   - `libs/TubeCAD.SubDCore/` (Layer 1 — thuần C++17 + `Eigen3` [`EIGEN_MPL2_ONLY`] + `TubeCAD.Scan`, `0%` OCCT/Qt/VTK).
   - `libs/TubeCAD.SurfaceBRep/` (Layer 2 — OCCT 7.9.0 headless + `TubeCAD.SubDCore` + `Eigen3`, `0%` QtWidgets/QtGui/VTK).
2. **Thư viện bên thứ 3 (dưới `/thirdparty/`):**
   - `libs/TubeCAD.SubDCore/thirdparty/opensubdiv/`: `PixarAnimationStudios/OpenSubdiv v3_8_0` (`osd_static_cpu`, 47 `.cpp`, `0` dep ngoài).
   - `libs/TubeCAD.SubDCore/thirdparty/instant-meshes-core/`: bản cắt lõi headless `wjakob/instant-meshes` (**cấm giữ** `bvh.cpp`, `ext/pss`, `Optimizer`, `batch.cpp`, `meshio.cpp`; dùng `ScanBvh::closestPoint()` + shim ~150–200 dòng `oneTBB 2021` / Emscripten WASM single-thread).
3. **Bất biến tuyệt đối:**
   - `src/app/MainWindow.cpp == 380` dòng, `FeatureRegistry::allDefinitions().size() == 17`, `133/133` CTest cũ PASS 100%, `0` tăng `oversizedFileRatchet`.
   - File first-party mới: `.h/.hpp <= 220` dòng, `.cpp <= 550` dòng.
   - Bổ sung `libs/TubeCAD.SubDCore/` và `libs/TubeCAD.SurfaceBRep/` vào `strictNoGuiOrVtkPrefixes` trong `.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json`.
   - **Cấm dùng** constructor 3 tham số `GeomConvert_CompBezierSurfacesToBSplineSurface` (bug OCCT 7.9.0 L215): dựng trực tiếp `Geom_BSplineSurface` $C^2$ kèm *Boehm endpoint clamping* (`[4,1,...,1,4]`).
   - Xuất mọi `.step` & log đo vào `debug_output/surface-poc/`. Không xóa file, không `git reset/clean/commit/push`, không sửa Desktop SDK hay `apps/web-lite`.

## 2. Lộ trình 4 Chặng & Tiêu chí Nghiệm thu Định lượng

### Slice P1 — `OpenSubdiv v3.8.0` + `SubDCage` + `OcctPatchBridge` (MSVC + WASM)
- **Sản phẩm:** Vendor `OpenSubdiv v3_8_0` (`osd_static_cpu`), `SubDCage`, `ISubDEvaluator`, `OpenSubdivEvaluator` (`Bfr::Surface<double>`, `Far::LimitStencilTableFactoryReal<double>`, `Far::PatchTable ENDCAP_BSPLINE_BASIS`), `ISubDToBRepBridge`, `OcctPatchBridge` (Direct $C^2$ Face Packing, 4-bit phantom boundary reflection, tách tường minh cạnh `Transition` tại `t = 0.5`, `BRepBuilderAPI_Sewing(1e-3)`), `SurfaceBRepOps`.
- **Tests (TDD RED→GREEN):** `SurfacePocP1Test` (`tests/Unit/test_surface_poc_p1_opensubdiv_brep.cpp`) + biên dịch Emscripten 3.1.56 WASM đo delta `.wasm` / `.wasm.br`.
- **Gate P1:** Hộp cong có EV (valence 3 & 5) + `crease 100%` + vỏ dày `2.5 mm`: `BRepCheck_Analyzer == true`, `NbFreeEdges == 0`, lệch B-Rep vs limit surface `< 0.02 mm`, đo & báo cáo góc lệch $G^1$ cạnh EV ở `iso = 2` vs `3` (mục tiêu `<= 0.5°`, kích hoạt fallback `Bfr::Surface<double>` cục bộ nếu cần), `Cut`, `Fillet`, `STEP` round-trip PASS; lỗi đầu vào suy biến trả diagnostic sạch.

### Slice P2 — `SubDCageThickener` + `ShrinkWrapSolver`
- **Sản phẩm:** `SubDCageThickener` (angle-weighted normal + bù góc sắc `k_even ∈ [1,2]` + tùy chọn lọc Tukey + anti-self-intersection guard + `flat rim` giữ `valence = 4` & `crease = 10.0`), `ShrinkWrapSolver` (3–5 vòng Gauss-Newton `point-to-plane` + outlier gate góc `<= 60°` & lọc hit mép lỗ scan + boundary 2nd-order fairing + interior thin-plate `Dss/Dst/Dtt`, so sánh `Eigen::ConjugateGradient` vs `SparseLU`).
- **Tests (TDD RED→GREEN):** `SurfacePocP2Test` (`tests/Unit/test_surface_poc_p2_thicken_shrinkwrap.cpp`).
- **Gate P2:** Mặt cong hở có lỗ thủng tổng hợp: **RMS `< 0.05 mm`**, co rút biên `<= 2%`, dày `2.5 mm` xuất `TopoDS_Solid` kín nước hợp lệ (`BRepCheck_Analyzer == true`, bề dày thực `2.5 ± 0.15 mm`).

### Slice P3 — `instant-meshes` Headless Core (MSVC + WASM) + `ScanRoiMeshCleaner`
- **Sản phẩm:** Vendor & port `instant-meshes-core` (xóa `bvh.cpp`/`ext/pss`/`Optimizer`/`batch.cpp`/`meshio.cpp`, bọc `ScanBvh`, shim TBB/WASM ~150–200 dòng có movable `spin_mutex`), `IQuadRemeshAdapter`, `InstantMeshesAdapter` (`targetFaces / 4` khi `pure_quad = true`, nối `crease_out` → `Hard Edge 100%`), `ScanRoiMeshCleaner` (hàn `1e-4 mm`, lọc component lớn nhất sau crop, tách pinch-vertex, vá lỗ kim `<= 30` cạnh, làm mượt biên răng cưa).
- **Tests (TDD RED→GREEN):** `SurfacePocP3Test` (`tests/Unit/test_surface_poc_p3_remesh_cleaner.cpp`) + kiểm biên dịch & chạy thật Emscripten 3.1.56 WASM (đo delta `.wasm` / `.wasm.br`).
- **Gate P3:** Open shell tổng hợp có gân sắc: `< 5 s`, tỷ lệ quad `>= 95%` (`100%` với `pure_quad`), bảo toàn biên hở & `crease_out`, `0` lỗ rách nội bộ.

### Slice P4 — Full POC 6 bước trên `PG1_aligned.stl` (+ A/B `quadwild-bimdf` tùy chọn)
- **Sản phẩm:** `QuadWildCliAdapter` (out-of-process CLI tùy chọn nếu tải được binary `v0.0.2`), binary/CTest `SurfacePocPg1PipelineTest` (`poc_pg1_surface_pipeline`) chạy trọn 6 bước trên **ROI A** (`-Z`, `~64k` tris) và kiểm chéo **ROI B** (`+Z`, `~49.6k` tris), xuất `debug_output/surface-poc/poc_pg1_fairing.step` (`MM`), log số đo và báo cáo tổng kết tại `docs/upgrades/mini-cad/reports/2026-12-04-surface-poc-p1-p4-report.md`.
- **Gate P4:**
  - Shrink Wrap: RMS `<= 0.15 mm`, Max `<= 0.50 mm` trên vùng có dữ liệu scan.
  - OCCT Solid: `Normal` Face Packing giảm `>= 40%` số face so với `1-to-1`, `BRepCheck == true`, `NbFreeEdges == 0`.
  - **Gate 6A (Bắt buộc):** `BRepAlgoAPI_Cut` 2 lỗ trụ `Ø8.5 mm` xuyên vỏ + STEP round-trip `BRepCheck == true` & thể tích giảm khớp 2 lỗ (`< 1%`).
  - **Gate 6B (Fillet):** `BRepFilletAPI_MakeFillet` (`R = 0.8 mm` dọc mép viền crease 100%; ghi log trung thực nếu cạnh cụ thể lỗi).

## 3. Nghiệm thu Cuối cùng
- Build MSVC Release x64 (`/MD`) sạch trong `out/vscode-build`.
- Chạy tươi full CTest (`133` test cũ + các `SurfacePoc*Test` mới PASS 100%).
- Chạy tươi `check_guardrails.ps1` (`0` vi phạm, `MainWindow.cpp == 380`, `FeatureRegistry == 17`).
- Chạy tươi Emscripten 3.1.56 WASM build + Node smoke + Brotli delta measurement.
- Xuất báo cáo thực nghiệm tại `docs/upgrades/mini-cad/reports/2026-12-04-surface-poc-p1-p4-report.md`.
