# Đặc Tả Kỹ Thuật — Surface / Sub-D Wave 2 (`SPEC_SURFACE_SUBD_WAVE2`)

- **Version:** `1.0` (**APPROVED**)
- **Date:** `2026-12-07`
- **Program:** `SC-CAD-UPGRADE` (Surface / Sub-D Wave 2 — hoàn thiện `6/6` hạng mục `DEFER_APPROVED_WAVE2` từ `DEC-SC-044`)
- **Approved Design Decisions:**
  - **D1 (UI Entry):** Giữ nguyên `17` nút top-level trên Ribbon Tab #7 (`INS-SF-01 B01`, `<= 1,050 px` ở `1366×768`); mở 6 nhóm Wave 2 qua flyouts, tab/section trong thẻ sẵn có, companion cards (`SurfaceDeformCard`, `SurfaceAlignGeomCard`, `SurfaceDimensionCard`), Sub-D RMB menu và `6/6` lệnh sống `surf.wave2.*` trong `[S]`.
  - **D2 (WASM Ceiling):** Khóa cứng `tubecad_kernel.wasm.br <= 6,904,889 B` (delta Wave 2 `<= +120 KiB`, `-Oz -fno-exceptions` trên toàn bộ `.cpp` Layer 1 mới).
  - **D3 (Repo Docs):** Lưu đặc tả & kế hoạch tại `docs/upgrades/mini-cad/specs/SPEC_SURFACE_SUBD_WAVE2.md` và `docs/upgrades/mini-cad/plans/2026-12-07-surface-subd-wave2-implementation-plan.md`.

---

## 1. Phạm Vi 6 Nhóm Tính Năng Wave 2 (`SF-02`, `SF-10`, `SF-22`, `SF-24`, `SF-28`, `SF-31`)

| # | SF ID | Command ID (`[S]`) | Layer | Mô tả & Yêu cầu định lượng |
|---:|---|---|---|---|
| 1 | `SF-02` | `surf.wave2.torus_cone` | L1 (`SubDCore`) | `makeTorus`, `makeCone` (`pureQuadCap` dùng vòng đỉnh `1e-2 mm` khi `R_top==0`), `makeDrawOnPlane` trên mặt 3D bất kỳ (`QuadPatch4Corner` & `PolygonGridFill`). `quadRatio == 100%`, `nonManifold == 0`, thể tích limit khớp giải tích `<= 1.5%`. Mã lỗi: `ERR_INVALID_TORUS_PARAMS`, `ERR_INVALID_CONE_PARAMS`, `ERR_INVALID_DRAW_ON_PLANE`. |
| 2 | `SF-10` | `surf.wave2.align_collinear` | L1 (`SubDCore`) | `alignCollinear` (`<= 1e-6 mm`), `alignParallel` (`<= 0.01°`), `alignPerpendicular` (`90° ± 0.01°`), `alignEqualLength` (`<= 0.01 mm`) dùng `Eigen::SparseLU` (Desktop) / `Eigen::ConjugateGradient` (WASM), bảo vệ tuyệt đối `pinnedVertices` (`0` dịch chuyển). Mã lỗi: `ERR_ALIGN_DEGENERATE_EDGE`. |
| 3 | `SF-22` | `surf.wave2.curve_deform` | L1 (`SubDCore`) | `deformBend` (bảo toàn cung trung hòa `<= 0.01 mm`), `deformTwist`, `deformTaper` (`scale > 0.05`, ngược lại `ERR_DEFORM_DEGENERATE_SCALE`), `deformHinge` (`steps >= 1`, `100%` quad manifold), `deformAlongCurve` (Bishop RMF `0°` lật Frenet trên đường cong chữ S 3D), `quadizeCage` (`100%` quad manifold, giữ `100%` crease & `Pin`). |
| 4 | `SF-24` | `surf.wave2.bake_lod` | L1 (`SubDCore`) | `SubDMultiResLod`: khung cục bộ Darboux $(\hat{t}_u, \hat{t}_v, \hat{n})$ cho `L0 <-> L1 <-> L2`, round-trip `<= 1e-9 mm`, kéo/xoay `L0` bảo toàn chi tiết `<= 0.05 mm`, `bakeShrinkWrapToLod` & `clearLod`, trần cứng `level <= 2` & `<= 8,000` quads (vượt trần trả `ERR_LOD_FACE_BUDGET_EXCEEDED`). |
| 5 | `SF-28` | `surf.wave2.g2_match` | L2 (`SurfaceBRep`/`Model`) | `OcctCadG2CurvatureMatcher` (`maxG0 <= 0.05 mm`, `maxG1 <= 0.5°`, `maxG2RelError <= 5%` hoặc `|Δκ| <= 0.002 mm⁻¹`; thiếu 2-ring → `WARN_G2_UNDERCONSTRAINED_RING`) & `OcctSubD3DCurveExtractor` + `SubD3DCurveFeature` (`TopoDS_Wire` $C^2$, `maxDev <= 0.01 mm`, nối trực tiếp `SweepFeature`). |
| 6 | `SF-31` | `surf.wave2.dimension_subd` | L1 (`SubDCore`) | `SubDPowerShellOps` (Variable-t theo vùng + Laplacian transition `<= 0.5 mm/edge` + Multi-Face Piercing `openFaceIndices` watertight `nonManifold == 0` + Auto-Relief giữ `OuterSkin <= 0.02 mm`) & `SubDDimensionSolver` (`VertexDistanceMm`, `EdgeLengthMm`, `PlaneOffsetMm`, `EdgeAngleDeg`, Gauss-Newton + Harmonic Laplacian `<= 0.01 mm / 0.05°`, tôn trọng `Pin` & `Symmetry`, xung đột trả `ERR_SUBD_DIM_OVERCONSTRAINED` không làm hỏng cage gốc). |

---

## 2. Ràng Buộc Kiến Trúc Bất Biến

1. **Độ tinh khiết Layer 1 (`libs/TubeCAD.SubDCore/`):** `0%` OCCT, `0%` Qt, `0%` VTK, `EIGEN_MPL2_ONLY`, `AUTOMOC OFF`, không dùng C++ exceptions để biên dịch sạch `-Oz;-fno-exceptions` trên Emscripten.
2. **Kích thước file & Ratchet:** Mọi file mới `.h <= 220` dòng, `.cpp <= 550` dòng; `guardrails_baseline.json` giữ nguyên `32` ratchets (`0` tăng); `0` vi phạm `check_guardrails.ps1`.
3. **5 file khóa cứng (`0` dòng thay đổi):** `src/app/MainWindow.cpp == 380`, `libs/TubeCAD.UI/src/Widgets/FloatingCommandCard.cpp == 543`, `src/app/ModernShellWiring.cpp == 539`, `src/app/ModernShellHelpers.cpp == 220`, `src/app/SpatialCopilotController.cpp == 545`.
4. **Baseline & Safety:** `approved/` và `sources/` bất biến (`4/4` `inspire-surface` & `12/12` `inspire-solidworks`); `FeatureRegistry::allDefinitions().size() == 17`; `ThemeManager::availableFusionIconNames().size() == 19`; `0` xóa file, `0` `git reset/clean/commit/push`.

---

## 3. Bộ 16 Chuẩn Định Lượng Vàng Wave 2 (`GB-SF-W2-*`)

- **W2-S1 (`test_sf_w2_s1_prim_align_deform`):** `GB-SF-W2-01` (`SF-02`), `GB-SF-W2-02` (`SF-10`), `GB-SF-W2-03` (`SF-22` Deformers), `GB-SF-W2-04` (`SF-22` Quadize), `GB-SF-W2-NEG-01`.
- **W2-S2 (`test_sf_w2_s2_lod_powershell_dim`):** `GB-SF-W2-05` (`SF-24` Multi-Res LOD + PG1 Bake), `GB-SF-W2-06` (`SF-31` Power Shell), `GB-SF-W2-07` (`SF-31` Dimension-Driven Sub-D), `GB-SF-W2-NEG-02`, `GB-SF-W2-NEG-03`.
- **W2-S3 (`test_sf_w2_s3_g2_curve3d_persist`):** `GB-SF-W2-08`, `GB-SF-W2-09`, `GB-SF-W2-10`, `GB-SF-W2-NEG-04`.
- **W2-S4 (`test_sf_w2_s4_ui_and_tools`):** `GB-SF-W2-11`.
- **W2-S5 (`test_sf_w2_s5_wasm_copilot_parity` + `W3T7` + `w3_t9`):** `GB-SF-W2-12`.
