# Đặc Tả Kỹ Thuật & Kế Hoạch Triển Khai Surface / Sub-D Wave 2 (`W2-S1..W2-S6`)

> **Trạng thái Kế hoạch:** `CLOSED / SIGNED-OFF (DEC-SC-045..049) · SURFACE / SUB-D WAVE 2 (W2-S1..W2-S6) 100% VERIFIED` *(`[x] W2-S1`, `[x] W2-S2`, `[x] PAUSE #1`, `[x] W2-S3`, `[x] PAUSE #2`, `[x] W2-S4`, `[x] PAUSE #3`, `[x] W2-S5`, `[x] W2-S6`, `[x] WAVE 2 SIGN-OFF` — Hoàn tất Cold 6-Axis `inspire-debug` Live Audit trên `TubeCAD.exe` Release `1366×768` & `1024×640` (`Photo Booth` & `Dark Sky`) + `PG1_aligned.stl`, vá triệt để `BUG-W2-1..12`, đóng kín **`6/6` Wave 2 `LEVEL-0`** trong [`DISCREPANCY_LEDGER_SURFACE_SUBD.md`](../DISCREPANCY_LEDGER_SURFACE_SUBD.md) (`0` lỗi mở) và vượt trọn bộ 4 Cổng Sign-Off sau lần sửa cuối: **Gate 1** `check_guardrails.ps1` **`0` violations / `1,153` file C++** (`32` ratchets & 7 file khóa/trần bất biến); **Gate 2** FULL Release CTest **`164/164 (100%)` PASS (`1,637.28 s`, `-j 4` 1 lần chạy)**; **Gate 3** WASM `W1-4` `.wasm.br = 6,861,055 B` (`+89.57 KiB <= +120 KiB`, dưới trần `6,904,889 B`) + Web Lite `typecheck`/`build` + **`13/13` Vitest (`47/47`)** + **`14/14` Playwright E2E (`3.4 m`, `0` console errors)** PASS; **Gate 4** `approval_tool.py verify` **`4/4` `inspire-surface`** & **`12/12` `inspire-solidworks`** PASS + AI Eval v5 **`6/6` (`Replay=6/6`)** PASS; toàn bộ log & `39` ảnh live tại `debug_output/surface-w2-s6/`)*

## Goal Description

Hoàn thiện **100% 6 nhóm tính năng nâng cao `DEFER_APPROVED_WAVE2`** của Workspace `Surface / Sub-D & Scan Retopo` đã được tách sạch khỏi Wave 1 (`DEC-SC-044`, [DISCREPANCY_LEDGER_SURFACE_SUBD.md](file:///c:/Users/PC/Documents/stl_CAD/docs/upgrades/mini-cad/DISCREPANCY_LEDGER_SURFACE_SUBD.md#L85-L94)):

| # | SF ID | Command ID hiện hữu trong `[S]` | Phạm vi kỹ thuật Wave 2 |
|---:|---|---|---|
| 1 | **`SF-02`** | `surf.wave2.torus_cone` | **Extended Primitives:** `Torus`, `Cone / Frustum` (`100%` quad manifold) và `Draw on Plane` (vẽ lưới quad trực tiếp trên bất kỳ mặt chuẩn `ReferencePlane` 3D nào) |
| 2 | **`SF-10`** | `surf.wave2.align_collinear` | **Geometric Alignment:** `Align Collinear`, `Parallel`, `Perpendicular`, `Equal Length` (giải bài toán bình phương tối thiểu thưa trên chuỗi cạnh liên kết, tôn trọng `Pin` & `Live Symmetry`) |
| 3 | **`SF-22`** | `surf.wave2.curve_deform` | **Deformers & Quadize:** `Bend`, `Twist`, `Taper`, `Hinge` (xoay/đùn quanh bản lề giữ `100%` quad), `Curve Deform` (Bishop Rotation-Minimizing Frame không lật Frenet) và `Quadize` (khử tam giác/ngon về `100%` quad manifold) |
| 4 | **`SF-24`** | `surf.wave2.bake_lod` | **Multi-Res Local-Frame LOD (`L0 ↔ L1 ↔ L2`):** Phân cấp Catmull-Clark lưu vector chi tiết trong hệ trục cục bộ Darboux $(\hat{t}_u, \hat{t}_v, \hat{n})$ để kéo lưới thô `L0` mang theo nguyên vẹn chi tiết `L1/L2` mà không trượt/méo; hỗ trợ `Bake from Shrink Wrap` và `Clear LOD` |
| 5 | **`SF-28`** | `surf.wave2.g2_match` | **`G2 Curvature Match` & `Create 3D Sketch (3D Curve) from Sub-D Edges`:** Khớp độ cong $G^2$ bằng stencil đạo hàm bậc 2 OpenSubdiv Bfr (`wDuu/wDuv/wDvv`) + `BRepLProp_SLProps(2)` trên 0/1/2-ring; trích xuất chuỗi cạnh biên/crease Sub-D thành `SubD3DCurveFeature` (`TopoDS_Wire` $C^2$ cubic B-Spline) nối thẳng vào `SweepFeature::setPathEdgeRefs` |
| 6 | **`SF-31`** | `surf.wave2.dimension_subd` | **`Power Shell 5.0` (Variable-t / Multi-Face Piercing / Auto-Relief Thicken) & `Dimension-Driven Sub-D`:** Vỏ dày biến thiên theo vùng + khoét nhiều mặt hở giữ `SoftBevel/Rounded` + giải ràng buộc kích thước tham số (`VertexDistance`, `EdgeLength`, `PlaneOffset`, `EdgeAngle`) có bộ điều chuẩn Laplacian mượt |

Toàn bộ Wave 2 chạy **Dual-Edition** (Desktop C++ MSVC x64 + Emscripten WASM `tubecad_kernel.wasm` + Lockstep `TubeScript v5` Python ↔ TypeScript + AI Co-Pilot `Ctrl+K`) và giữ nguyên 100% bất biến kiến trúc từ Wave 1.

---

## User Review Required

> [!IMPORTANT]
> **Quyết định thiết kế D1 — Giữ nguyên `17` nút top-level trên Ribbon Tab #7 (`INS-SF-01 B01`):**
> Để bảo toàn 100% baseline `INS-SF-01..04 B01` (`<= 1,050 px` ở `1366×768`, `0` thay đổi `approved/` & `sources/`), kế hoạch đề xuất **KHÔNG thêm nút top-level thứ 18 lên Ribbon**. Thay vào đó, 6 nhóm Wave 2 được tích hợp tự nhiên vào:
> 1. Các flyout `SplitHero` sẵn có (`Create ▾` thêm `Torus / Cone / Draw on Plane`; `Trim / Split ▾` thêm `Extract 3D Curve (Sub-D)`),
> 2. Tab/chế độ mới trong các thẻ sẵn có (`Flatten/Pin/Match` thêm `G2 Curvature` & `Align Geom`; `Shrink Wrap` thêm `L2 Local-Frame LOD`; `Diagnostic Thicken` thêm mục thu gọn `Power Shell Variable-t / Open Faces`),
> 3. Thẻ companion mới (`SurfaceDeformCard`, `SurfaceDimensionCard`) mở từ Sub-D RMB menu + nút gọn trong `Edit Cage`,
> 4. **Kích hoạt sống `6/6` lệnh `surf.wave2.*`** trong Command Finder `[S]` (chuyển từ thông báo Roadmap sang chạy công cụ thật).

> [!WARNING]
> **Quyết định thiết kế D2 — Ngân sách dung lượng WASM `.wasm.br`:**
> Hiện tại sau Wave 1, `tubecad_kernel.wasm.br = 6,769,335 B` (còn dư **`132.4 KiB`** so với trần cũ `6,904,889 B`). Kế hoạch đặt mục tiêu giữ tổng delta Wave 2 **`<= +120 KiB`** (dùng `-Oz -fno-exceptions` trên toàn bộ `.cpp` Layer 1 mới và tái sử dụng `Eigen::SparseLU` / `OpenSubdivEvaluator` / OCCT đã link sẵn), qua đó **giữ nguyên tổng `.wasm.br <= 6,904,889 B`**.

> [!CAUTION]
> **Ràng buộc khóa cứng tuyệt đối xuyên suốt `W2-S1..W2-S6`:**
> - **5 file khóa cứng `0` dòng thay đổi:** `src/app/MainWindow.cpp == 380`, `libs/TubeCAD.UI/src/Widgets/FloatingCommandCard.cpp == 543`, `src/app/ModernShellWiring.cpp == 539`, `src/app/ModernShellHelpers.cpp == 220`, `src/app/SpatialCopilotController.cpp == 545`.
> - **2 file đang đúng trần `550/550` không thêm logic trực tiếp:** `src/app/SurfaceWorkflowController.cpp` (`550 L`) và `libs/TubeCAD.Workspace/src/VerifierLoop.cpp` (`550 L`) → mọi mở rộng đi qua companion files mới (`SurfaceWave2Controller.{h,cpp}`, `VerifierLoopSurfaceOracles.cpp` `353/550`).
> - **`guardrails_baseline.json`:** `32` ratchets bất biến (`0` tăng); mọi file mới `.h <= 220`, `.cpp <= 550`; `FeatureRegistry::allDefinitions().size() == 17`; `ThemeManager::availableFusionIconNames().size() == 19`; `0` xóa file.

---

## Open Questions

> [!NOTE]
> Trước khi bắt đầu triển khai ở thread mới, vui lòng xác nhận nhanh 3 điểm sau (mặc định sẽ dùng phương án **(Đề xuất)** nếu bạn bấm Approve trực tiếp):
> 1. **D1 (UI Entry):** Đồng ý giữ nguyên `17` nút Ribbon top-level (`B01`) và mở 6 tính năng Wave 2 qua flyout + tab/section trong card + RMB + `[S]`? *(Đề xuất: Có — không phá `B01` và `SurfaceUiShellTest`.)*
> 2. **D2 (WASM Ceiling):** Khóa cứng `.wasm.br <= 6,904,889 B` (delta Wave 2 `<= +120 KiB`)? *(Đề xuất: Có.)*
> 3. **D3 (Lưu docs vào repo):** Sau khi bạn duyệt plan này, bạn muốn tôi ghi ngay bản đặc tả & plan vào `docs/upgrades/mini-cad/specs/SPEC_SURFACE_SUBD_WAVE2.md` & `docs/upgrades/mini-cad/plans/2026-12-07-surface-subd-wave2-implementation-plan.md` trước khi mở thread mới, hay để bước đầu của `W2-S1` tự tạo? *(Đề xuất: Ghi luôn ngay sau khi duyệt để thread mới đọc trực tiếp từ `docs/`.)*

---

## Kiến Trúc Tổng Thể & Lộ Trình 6 Chặng (`W2-S1` → `W2-S6`)

```mermaid
flowchart LR
    S1["W2-S1 (L1 SubDCore)\nSF-02 Torus/Cone/DrawOnPlane\nSF-10 Align Geom\nSF-22 Deformers & Quadize"] --> S2["W2-S2 (L1 SubDCore)\nSF-24 Multi-Res Local-Frame LOD\nSF-31 Power Shell & Dim Solver"]
    S2 --> P1{{"PAUSE #1\nLayer 1 Headless Gate\n0% OCCT/Qt/VTK\nGuardrails == 0"}}
    P1 --> S3["W2-S3 (L2 SurfaceBRep & Model)\nSF-28 G2 Match + SubD3DCurveFeature\n.tcproj v3 wave2Ext + Oracles"]
    S3 --> P2{{"PAUSE #2\nLayer 2 OCCT + Persistence\nFeatureRegistry == 17\n3D Curve -> Sweep PASS"}}
    P2 --> S4["W2-S4 (L3-L4 Desktop UI)\nSurfaceWave2Controller & Cards\n6/6 Live [S] + Flyouts + Overlay\n0 px2 Overlap Dual-Theme"]
    S4 --> P3{{"PAUSE #3\nDesktop UI & Regression\nMainWindow == 380\n17 Ribbon Buttons Preserved"}}
    P3 --> S5["W2-S5 (WASM & Co-Pilot)\nTubeScript v5 Py<->TS\nWASM W1-4 <= 6,904,889 B\nWeb Lite Vitest + Playwright"]
    S5 --> S6["W2-S6 (Cold 6-Axis Audit)\nLive TubeCAD.exe + PG1\nClose Wave 2 Ledger 6/6\nFull 4 Sign-Off Gates"]
```

### Đồ Thị Phụ Thuộc Phi Chu Trình (Không Tạo Chu Trình Mới)

```mermaid
flowchart BT
    Scan["L1: TubeCAD.Scan"] --> SubD["L1: TubeCAD.SubDCore\n(+Wave2Primitives, AlignGeom,\nDeformers, Quadize, MultiResLod,\nPowerShell, DimensionSolver)"]
    SubD --> SBRep["L2: TubeCAD.SurfaceBRep\n(+OcctCadG2CurvatureMatcher,\nOcctSubD3DCurveExtractor)"]
    SBRep --> Model["L2: TubeCAD.Model\n(+SubD3DCurveFeature,\nProjectSerializerV2SurfaceWave2Codec)"]
    Model --> WS["L2: TubeCAD.Workspace\n(+WorkspaceSurfaceWave2Ops,\nSandboxRpcSurfaceWave2Tools)"]
    WS --> Wasm["WASM: tubecad_kernel.wasm\n(emsdk 3.1.56, <= 6,904,889 B)"]
    Model --> Tools["L4: TubeCAD.SurfaceTools\n(+SurfaceWave2Tools)"]
    Tools --> App["L4: TubeCAD.exe\n(+SurfaceWave2Controller/Cards,\nSurface3DCurveOverlay)"]
```

---

## Proposed Changes

### Chặng `W2-S1` — Layer 1: Extended Primitives (`SF-02`), Align Geom (`SF-10`) & Deformers/Quadize (`SF-22`)

> **Thuần Layer 1 (`libs/TubeCAD.SubDCore/`):** `0%` OCCT, `0%` Qt, `0%` VTK, `EIGEN_MPL2_ONLY`, `-Oz -fno-exceptions` trên Emscripten.

#### [NEW] `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDWave2Primitives.h` (`<= 120 L`) & `src/SubDWave2Primitives.cpp` (`<= 420 L`)
- **`makeTorus(const TorusPrimitiveOptions& opts)`:**
  - Tham số: `majorRadiusMm > minorRadiusMm > 0`, `majorSegs >= 6`, `minorSegs >= 4`, `center`, `axis`.
  - Đầu ra: Closed manifold `100%` quad `SubDCage`, `nonManifold == 0`, outward CCW normals. Lỗi tham số → `ERR_INVALID_TORUS_PARAMS`.
- **`makeCone(const ConePrimitiveOptions& opts)`:**
  - Tham số: `bottomRadiusMm >= 0`, `topRadiusMm >= 0` (ít nhất một bán kính `> 0`), `heightMm > 0`, `radialSegs >= 6` (chẵn khi `pureQuadCap`), `heightSegs >= 2`, `capped`, `pureQuadCap = true`.
  - Đầu ra: Nếu `topRadiusMm == 0` và `pureQuadCap == true`, dùng vòng đỉnh thu nhỏ `1e-2 mm` + lưới nắp quad (tránh đỉnh cực tam giác làm giảm `quadRatio`), đạt `100%` quad manifold. Lỗi → `ERR_INVALID_CONE_PARAMS`.
- **`makeDrawOnPlane(const DrawOnPlaneOptions& opts)`:**
  - Đầu ra: Nhận `planeOrigin`, `planeU`, `planeV` (hệ trục 3D bất kỳ, không bao giờ hardcode XY `Z=0`!), danh sách điểm `polygon2D` đóng (`>= 3` điểm), `nx`, `ny`. Hỗ trợ 2 chế độ: `QuadPatch4Corner` (nội suy Coons song tuyến tính cho tứ giác cong/nghiêng) và `PolygonGridFill` (cắt lưới quad + chiếu biên mượt cho đa giác lồi/lõm bất kỳ, `quadRatio == 100%`). Từ chối đa giác tự cắt hoặc `< 3` điểm với `ERR_INVALID_DRAW_ON_PLANE`.

#### [NEW] `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDAlignGeomOps.h` (`<= 100 L`) & `src/SubDAlignGeomOps.cpp` (`<= 380 L`)
- **`alignCollinear(SubDCage& cage, const std::vector<int>& vertices, const AlignCollinearOptions& opts)`:**
  - Fit trục đường thẳng 3D bằng PCA (hoặc nối 2 đầu mút), chiếu vuông góc đỉnh lên trục (tùy chọn `uniformSpacing`), bảo vệ `pinnedVertices`, sai số lệch trục `<= 1e-6 mm`.
- **`alignParallel(SubDCage& cage, EdgePair refEdge, const std::vector<EdgePair>& targetEdges, ...)`** & **`alignPerpendicular(...)`:**
  - Căn hướng cạnh đích song song (`<= 0.01°`) hoặc vuông góc (`90.0° ± 0.01°`) với cạnh chuẩn; khi cạnh đích liên thông tạo chuỗi, dùng hệ tuyến tính bình phương tối thiểu thưa (`Eigen::SparseLU`) giữ liền mạch topology và tôn trọng `pinnedVertices`.
- **`alignEqualLength(SubDCage& cage, const std::vector<EdgePair>& edges, EqualLengthMode mode, double explicitLengthMm)`:**
  - Giải Gauss-Newton damped (`<= 20` vòng lặp) đưa tất cả cạnh được chọn về cùng chiều dài mục tiêu (`Mean | ReferenceFirst | TargetMm`, sai số `<= 0.01 mm`), `0` dịch chuyển trên `pinnedVertices`, báo `ERR_ALIGN_DEGENERATE_EDGE` nếu cạnh chuẩn độ dài `< 1e-6 mm`.

#### [NEW] `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDCageDeformers.h` (`<= 140 L`) & `src/SubDCageDeformers.cpp` (`<= 460 L`)
- **`deformBend(...)`:** Uốn trục trung hòa hình trụ chính xác (bảo toàn chiều dài cung trung hòa `<= 0.01 mm`, hỗ trợ giới hạn vùng `[minBound, maxBound]`).
- **`deformTwist(...)`:** Xoắn tuyến tính/mượt quanh `twistAxis` với tổng góc `totalAngleDeg`.
- **`deformTaper(...)`:** Thu/phình bán kính tuyến tính theo `taperAxis` (`startScale`, `endScale > 0.05`, ngược lại trả `ERR_DEFORM_DEGENERATE_SCALE`).
- **`deformHinge(...)`:** Xoay hoặc đùn `steps >= 1` nhịp quad từ tập mặt chọn quanh trục bản lề `(hingeP0, hingeP1)` góc `angleDeg` — luôn giữ `100%` quad manifold và `nonManifold == 0`.
- **`deformAlongCurve(...)`:** Biến dạng dọc đường cong 3D theo tham số hóa độ dài cung + **Bishop Rotation-Minimizing Frame (RMF)** (loại bỏ hoàn toàn hiện tượng lật 180° của Frenet frame tại điểm uốn phẳng).

#### [NEW] `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDQuadizeOps.h` (`<= 80 L`) & `src/SubDQuadizeOps.cpp` (`<= 340 L`)
- **`quadizeCage(const SubDCage& input, const QuadizeOptions& opts)`:**
  - Pha 1: Ghép cặp tam giác kề nhau thành quad theo điểm chất lượng góc/độ phẳng (ưu tiên cặp tạo quad gần hình chữ nhật nhất, không phá vỡ cạnh `edgeCreases >= 10.0` trừ khi cho phép).
  - Pha 2: Với tam giác lẻ / ngon còn sót (`face.size() != 4`), tách tâm mặt theo quy tắc Catmull-Clark cục bộ + bổ sung cạnh chuyển tiếp để đạt **đúng `100%` quad manifold**, bảo toàn `edgeCreases`, `faceBoundaryGroups`, `pinnedVertices` và `freePullVertices`.

#### [MODIFY] `libs/TubeCAD.SubDCore/CMakeLists.txt` & `tests/SurfaceTests.cmake`
- Đăng ký 4 cặp file nguồn mới (đều bật `-Oz;-fno-exceptions` cho WASM).
- Thêm target `test_sf_w2_s1_prim_align_deform` (`SubDWave2PrimAlignDeformTest`).

---

### Chặng `W2-S2` — Layer 1: Multi-Res Local-Frame LOD (`SF-24`), Power Shell & Dimension-Driven Sub-D (`SF-31`)

#### [NEW] `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDMultiResLod.h` (`<= 125 L`) & `src/SubDMultiResLod.cpp` (`<= 440 L`)
- Cấu trúc `MultiResLodHierarchy`:
  ```cpp
  struct LocalFrameDelta {
      int vertexIndex = -1;
      Eigen::Vector3d localUvnMm = Eigen::Vector3d::Zero(); // (du, dv, dn) in local Darboux frame
  };
  struct MultiResLodLevel {
      int level = 1; // strictly 1 or 2 (SF-24b EXCLUDE prohibits LOD 3-4)
      std::vector<LocalFrameDelta> sparseDeltas; // only |localUvnMm| > 1e-6 mm stored
  };
  struct MultiResLodHierarchy {
      SubDCage baseCage;               // L0 authoritative cage
      int activeEditLevel = 0;         // 0, 1, or 2
      std::vector<MultiResLodLevel> levels;
  };
  ```
- **Thuật toán khung cục bộ tất định (`computeVertexLocalFrames`):**
  - Với mỗi đỉnh $i$ của lưới chia mịn chuẩn $C_k = \text{Subdivide}(C_{k-1})$ (dùng `OpenSubdivEvaluator::subdivideUniformOnce`): pháp tuyến $\hat{n}_i$ là trung bình trọng số diện tích các mặt kề; tiếp tuyến $\hat{t}_{u,i}$ là hình chiếu vuông góc với $\hat{n}_i$ của vector cạnh kề có chỉ số đỉnh đích nhỏ nhất; $\hat{t}_{v,i} = \hat{n}_i \times \hat{t}_{u,i}$.
  - Phép mã hóa `encodeDetailsFromWorld` và giải mã `reconstructLevel` đạt sai số tròn vòng **`<= 1e-9 mm`**.
  - Khi người dùng kéo lưới thô `L0` (tịnh tiến + xoay cục bộ), hệ trục $(\hat{t}_u, \hat{t}_v, \hat{n})$ tự xoay theo bề mặt → chi tiết `L1/L2` bám mượt không xé.
  - **`bakeShrinkWrapToLod(hierarchy, targetLevel, targetBvh, shrinkWrapOpts)`:** Chạy `ShrinkWrapSolver` trên lưới mức `L1` hoặc `L2` (giới hạn cứng `<= 8,000` quads Desktop; vượt trần trả `ERR_LOD_FACE_BUDGET_EXCEEDED`), rồi lưu phần dư thành `sparseDeltas` so với `L0`.

#### [NEW] `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDPowerShellOps.h` (`<= 95 L`) & `src/SubDPowerShellOps.cpp` (`<= 430 L`)
- Mở rộng năng lực `SubDCageThickener` mà không làm phình file cũ (`SubDCageThickener.cpp` giữ `382 L`):
  - **Variable Wall Thickness:** `std::unordered_map<int, double> regionThicknessMm` (theo `unpackUserRegion(faceBoundaryGroup)` hoặc tập `faceIndices`) + làm mượt chuyển tiếp Laplacian dọc ranh giới 2 vùng (giới hạn độ dốc `<= 0.5 mm/edge`).
  - **Multi-Face Piercing (`openFaceIndices`):** Khoét bỏ các mặt chỉ định trên cage kín/hở (giống SolidWorks Shell `Faces to Remove`) và tự động sinh thành viền `SoftBevel / Rounded / Flat` sạch quanh cả biên ngoài lẫn lỗ khoét (`nonManifold == 0`, closed watertight solid cage).
  - **Auto-Relief Pass (`enableLocalPinchRelief`):** Trên các đỉnh lõm bị clamp `< 70% t`, thực hiện tối đa 6 vòng giãn pháp tuyến nội bộ (giữ `OuterSkin` cố định `<= 0.02 mm`) để tăng `minMeasuredThicknessMm`, vẫn bật `WARN_THICKEN_CLAMPED` nếu bất khả thi về hình học.

#### [NEW] `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDDimensionSolver.h` (`<= 125 L`) & `src/SubDDimensionSolver.cpp` (`<= 450 L`)
- Các loại ràng buộc tham số `SubDDimensionConstraint`:
  - `VertexDistanceMm` (`vA`, `vB`, `targetMm`)
  - `EdgeLengthMm` (`v0`, `v1`, `targetMm`)
  - `PlaneOffsetMm` (`vertexIndices`, `planeOrigin`, `planeNormal`, `targetMm`)
  - `EdgeAngleDeg` (`edgeA`, `edgeB`, `targetDeg`)
- Bộ giải **Gauss-Newton + Harmonic Laplacian Regularization** (`Eigen::SparseLU`, tối đa `30` vòng lặp):
  - Hội tụ sai số dư `maxResidualMm <= 0.01 mm` & `maxAngleResidualDeg <= 0.05°` cho mọi hệ nhất quán.
  - Các đỉnh không bị ràng buộc trôi mượt theo trọng số cotangent/uniform Laplacian để bảo toàn độ mượt fairing.
  - Tôn trọng tuyệt đối `pinnedVertices` và `SymmetryPlaneSpec`.
  - Hệ mâu thuẫn (ví dụ ép cùng 1 cạnh dài đồng thời `50 mm` và `80 mm`) → trả `ok = false`, `diagnosticCode = "ERR_SUBD_DIM_OVERCONSTRAINED"` kèm danh sách ID ràng buộc xung đột, **không làm biến dạng cage gốc**.

#### [MODIFY] `libs/TubeCAD.SubDCore/CMakeLists.txt` & `tests/SurfaceTests.cmake`
- Thêm 3 cặp file nguồn + target `test_sf_w2_s2_lod_powershell_dim` (`SubDWave2LodPowerShellDimTest`).
- **Cổng `PAUSE #1`:** Layer 1 thuần `0%` OCCT/Qt/VTK, `check_guardrails.ps1 == 0`, toàn bộ CTest L1 Wave 1 + Wave 2 PASS.

---

### Chặng `W2-S3` — Layer 2: `G2 Curvature Match`, `SubD3DCurveFeature` (`SF-28`), `.tcproj v3 wave2Ext` & `VerifierLoop`

> **Thuần Layer 2 (`libs/TubeCAD.SurfaceBRep/`, `libs/TubeCAD.Model/`, `libs/TubeCAD.Workspace/`):** `0%` QtGui, `0%` QtWidgets, `0%` VTK.

#### [NEW] `libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/OcctCadG2CurvatureMatcher.h` (`<= 95 L`) & `src/OcctCadG2CurvatureMatcher.cpp` (`<= 480 L`)
- Tận dụng `OpenSubdivEvaluator::evaluateBfrFace(..., need2ndDerivs=true)` & `evaluateBfrStencil(..., need2ndDerivs=true)` (đã có sẵn trong `ISubDEvaluator.h:27-52`!) và OCCT `BRepLProp_SLProps(surf, u, v, 2, 1e-6)` trên `targetFace`:
  - Trích xuất biến tối ưu gồm **0-ring (biên) + 1-ring + 2-ring** control vertices (nếu cage có `< 2` vòng trong, phát cảnh báo `WARN_G2_UNDERCONSTRAINED_RING` và giải tốt nhất có thể ở G1+).
  - Hàm mục tiêu Gauss-Newton phân cấp ($w_{G0}=100$, $w_{G1}=20$, $w_{G2}=4$, $w_{\text{fair}}=10^{-3}$):
    - $r_{G0} = P(u,v) - P_T$
    - $r_{G1} = \hat{n}_T \cdot P_u,\; \hat{n}_T \cdot P_v$
    - $r_{G2} = (\kappa_n(\vec{t}_b) - \kappa_{T}(\vec{t}_b)),\; (\kappa_n(\vec{t}_\perp) - \kappa_{T}(\vec{t}_\perp))$ dùng dạng cơ bản thứ hai $L = \hat{n}\cdot P_{uu}, M = \hat{n}\cdot P_{uv}, N = \hat{n}\cdot P_{vv}$ và đạo hàm giải tích trực tiếp từ `wDuu/wDuv/wDvv`.
  - Ngưỡng nghiệm thu: `maxG0ErrorMm <= 0.05 mm`, `maxG1AngleDeg <= 0.5°`, `maxG2RelError <= 5%` (hoặc `|Δκ| <= 0.002 mm⁻¹`).

#### [NEW] `libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/OcctSubD3DCurveExtractor.h` (`<= 85 L`) & `src/OcctSubD3DCurveExtractor.cpp` (`<= 390 L`)
- Nhận `SubDCage` + danh sách `EdgePair` (chuỗi mở hoặc vòng kín; tự động sắp xếp liên thông theo đồ thị đỉnh).
- Đánh giá chính xác điểm giới hạn & tiếp tuyến dọc từng cạnh bằng `OpenSubdivEvaluator::evaluateBfrFace` (`9` điểm/cạnh).
- Tách chuỗi tại đỉnh góc cứng (`edgeCrease >= 10.0` hoặc góc ngoặt `> sharpBreakDeg`) → dựng từng `Geom_BSplineCurve` bậc 3 $C^2$ bằng `GeomAPI_PointsToBSpline(..., GeomAbs_C2, tol=0.005)` → nối thành `TopoDS_Wire` bằng `BRepBuilderAPI_MakeWire`.
- Đo lại sai số lớn nhất `maxDeviationMm <= 0.01 mm` so với bề mặt giới hạn và kiểm `BRepCheck_Analyzer(wire).IsValid() == Standard_True`.

#### [NEW] `libs/TubeCAD.Model/include/TubeCAD/Model/Features/SubD3DCurveFeature.h` (`<= 115 L`) & `src/Features/SubD3DCurveFeature.cpp` (`<= 280 L`)
- Kế thừa `IFeature`, đăng ký bằng `FeatureRegistry::registerSurfaceDefinition(...)` (bảo toàn cứng **`FeatureRegistry::allDefinitions().size() == 17`**!).
- Phụ thuộc trực tiếp vào `sourceSubDFeatureId` (`dependencies() == { m_sourceFeatureId }`) → tự động recompute khi `SubDSurfaceFeature` cha bị sửa/phồng.
- Đầu ra `shape()` là `TopoDS_Wire` hợp lệ kèm `FeatureShapeHistory` (`TopoRole::GenericEdge`) → cắm thẳng vào **`SweepFeature::setPathEdgeRefs(...)`** để tạo gờ/ron cao su/ống dẫn ôm sát bề mặt Sub-D!
- Không đăng ký nhầm vào `BodyRegistry` như `Solid` (hoặc gắn loại wire riêng để không làm hỏng `activeBodies` Solid/Shell cũ).

#### [NEW] `libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SurfaceWave2Codec.h` (`<= 55 L`) & `.cpp` (`<= 380 L`)
#### [MODIFY] `SubDSurfaceFeature.{h,cpp}`, `ProjectSerializerV2SurfaceCodec.cpp`, `ProjectSerializerV2Codec.cpp`, `PartDocumentSurfaceOps.cpp`, `VerifierLoopSurfaceOracles.cpp`
- Thêm trường `SubDWave2ExtState` (gồm `std::optional<MultiResLodHierarchy>`, `std::optional<PowerShellOptions>`, `std::vector<SubDDimensionConstraint>`) vào `SubDSurfaceFeature` (giữ `SubDSurfaceFeature.h <= 205 L`).
- Trong `SubDSurfaceFeature::recompute()`: áp dụng pipeline `BaseCage -> DimensionConstraints (nếu bật) -> MultiResLod reconstruct (nếu LOD > 0) -> PowerShell / Thicken -> B-Rep Convert`, và gộp hash `wave2Ext` vào `computeCageSha256()` để cache `.tcproj v3` luôn nhất quán 100%.
- Trong `ProjectSerializerV2SurfaceCodec.cpp`: serialize/deserialize trường tùy chọn `"wave2Ext"` (tương thích ngược 100% với mọi file `.tcproj v3` Wave 1) + thêm `"SubD3DCurveFeature"` vào `isKnownFeatureType`.
- Trong `VerifierLoopSurfaceOracles.cpp` (`353 → <= 440 L`, **0 dòng đụng `VerifierLoop.cpp` `550/550`**): thêm Oracle kiểm chứng `SubD3DCurveFeature` (`BRepCheck` valid, deviation `<= 0.01 mm`) & `DimensionSolver` (`maxResidual <= 0.01 mm`).
- Thêm target `test_sf_w2_s3_g2_curve3d_persist` (`SurfaceWave2G2CurvePersistTest`).
- **Cổng `PAUSE #2`:** Layer 2 + OCCT + `.tcproj v3` backward/forward round-trip + `SubD3DCurve -> SweepFeature` + `FeatureRegistry == 17` PASS.

---

### Chặng `W2-S4` — Layer 3–4: Desktop UI, Interactive Tools, Overlay & 6/6 Live `[S]` (`0` Nút Ribbon Mới)

> **Giữ nguyên 5 file khóa cứng & `SurfaceWorkflowController.cpp (550/550)`!** Toàn bộ điều phối Wave 2 đặt trong companion mới `SurfaceWave2Controller.{h,cpp}` & `SurfaceWave2Cards.{h,cpp}`.

#### [NEW] `libs/TubeCAD.App/tools/surface/SurfaceWave2Tools.h` (`<= 140 L`) & `SurfaceWave2Tools.cpp` (`<= 480 L`)
- Các tool headless Layer 4 (`0%` QtWidgets/VTK) gắn vào `SurfaceToolSession` và Local Cage Undo:
  - `SurfaceTorusConeDrawTool` (`SF-02`)
  - `SurfaceAlignGeomTool` (`SF-10`)
  - `SurfaceDeformQuadizeTool` (`SF-22`)
  - `SurfaceMultiResLodTool` (`SF-24`)
  - `SurfacePowerShellAndDimTool` (`SF-31`)

#### [NEW] `src/viewer/Surface3DCurveOverlay.h` (`<= 75 L`) & `src/viewer/Surface3DCurveOverlay.cpp` (`<= 240 L`)
- Hiển thị nét đường cong 3D `SubD3DCurveFeature` màu xanh ngọc nổi bật (`#06B6D4` Light / `#22D3EE` Dark, dày `2.5 px`) + đánh dấu đỉnh góc cứng và hỗ trợ pick trực tiếp khi chọn đường dẫn cho `Sweep`.

#### [NEW] `src/app/SurfaceWave2Cards.h` (`<= 135 L`) & `src/app/SurfaceWave2Cards.cpp` (`<= 510 L`)
- **`SurfaceDeformCard`** (`Bend / Twist / Taper / Hinge / Curve Deform / Quadize`, live preview, kẹp chiều cao `height - 156` cách `*Iso` `0 px²` overlap, Dark Sky & Photo Booth đồng bộ).
- **`SurfaceAlignGeomCard`** (`Collinear / Parallel / Perpendicular / Equal Length` + chọn độ dài mục tiêu).
- **`SurfaceDimensionCard`** (danh sách ràng buộc kích thước Sub-D + thêm/sửa/xóa + trạng thái hội tụ `<= 0.01 mm` hoặc báo đỏ xung đột, QSS Dark Sky `item:selected:!active` chuẩn).

#### [NEW] `src/app/SurfaceWave2Controller.h` (`<= 115 L`) & `src/app/SurfaceWave2Controller.cpp` (`<= 490 L`)
- Kết nối đầy đủ 6 nhóm Wave 2 vào `SurfaceSubDController` & `SurfaceWorkflowController` mà **không tăng 1 dòng nào vào `SurfaceWorkflowController.cpp` (`550/550`)** và **0 dòng vào 5 file khóa cứng**.
- Đảm bảo mọi thẻ Wave 2 tham gia đầy đủ vào:
  - `SelectionBreadcrumbBar` / `CopilotCtrlKPaletteWidget` auto-shift (`0 px²` overlap),
  - Mutual Exclusion với `SheetMetalFoldSimBar`,
  - `dismissGhostOnUserAction()` khi người dùng kích hoạt lệnh Wave 2,
  - `Esc` 4 nấc đóng thẻ Wave 2 mà không thoát `SubDEditMode`.

#### [MODIFY] `src/app/SurfaceRibbonSpecs.cpp` (`130 → ~165 L`), `src/app/SurfaceSubDUiWiring.cpp` (`303 → ~350 L`), `src/app/SurfaceSubDModelingCards.{h,cpp}`, `src/app/SurfaceWorkflowCards.{h,cpp}`
- `SurfaceRibbonSpecs.cpp`:
  - Thêm sub-actions vào `Create ▾` (`Torus`, `Cone`, `Draw on Plane`) và `Trim / Split ▾` (`Extract 3D Curve (Sub-D)`), **giữ nguyên chính xác `17` top-level buttons (`<= 1,050 px`)**.
  - Cập nhật nhãn 6 mục `surf.wave2.*` trong `appendSurfaceWave2FinderItems` từ `"Surface / Sub-D (Wave 2 Roadmap)"` sang `"Surface / Sub-D (Wave 2)"` với tooltip mô tả chức năng sống.
- `SurfaceSubDUiWiring.cpp`: Thay `handleWave2RoadmapNotice` bằng dispatch thật sang `SurfaceWave2Controller` + gắn `dismissGhostOnUserAction()`.
- `SurfaceSubDModelingCards.cpp`: Thêm lựa chọn `G2 Curvature` cạnh `G0/G1` trong tab `CAD Match` + 3 mục Wave 2 trong Sub-D RMB menu (`Align Geom…`, `Deform / Quadize…`, `Extract 3D Curve`).
- `SurfaceWorkflowCards.cpp`: Thêm chọn mức `L2 Local-Frame LOD` trong `Shrink Wrap` và mục thu gọn `Power Shell (Variable-t / Open Faces)` trong `Diagnostic Thicken` (kẹp scroll giữ khoảng hở sạch trên `*Iso`).
- Thêm target `test_sf_w2_s4_ui_and_tools` (`SurfaceWave2UiAndToolsTest`) + cập nhật assertion nhãn Wave 2 trong `test_sf_s5_inspection_strip_and_ui.cpp`.
- **Cổng `PAUSE #3`:** `MainWindow.cpp == 380`, `17` nút top-level Ribbon, `0 px²` overlap, `6/6` lệnh `surf.wave2.*` chạy thật.

---

### Chặng `W2-S5` — Dual-Edition WASM, Workspace RPC, Lockstep `TubeScript v5` & Web Lite Parity

#### [NEW] `libs/TubeCAD.Workspace/src/WorkspaceSurfaceWave2Ops.h` (`<= 65 L`) & `.cpp` (`<= 480 L`)
#### [NEW] `libs/TubeCAD.Workspace/src/SandboxRpcSurfaceWave2Tools.h` (`<= 45 L`) & `.cpp` (`<= 280 L`)
- Bổ sung 11 domain ops `surface.*` vào `WorkspaceDomainOp`:
  `surface.subd_torus`, `surface.subd_cone`, `surface.subd_draw_on_plane`, `surface.subd_align_geom`, `surface.subd_deform`, `surface.subd_quadize`, `surface.subd_multires_lod`, `surface.subd_g2_match`, `surface.subd_3d_curve`, `surface.subd_power_shell`, `surface.subd_dimension_solve`.
- Ủy quyền 2 dòng từ `WorkspaceSurfaceDomainOps.cpp` (`417 L`) và `SandboxRpcSurfaceTools.cpp` (`478 L`).
- Cập nhật `WebSceneSurfaceTessellator.cpp` (`273 L`) phát thêm đường cong 3D `SubD3DCurveFeature` vào TCMS overlay stream.

#### [NEW] `tools/tubecad-ai-sidecar/tubecad_sidecar/tubescript_surface_w2_v5.py` (`<= 380 L`) & `apps/web-lite/src/copilot/TubeScriptSurfaceWave2Dsl.ts` (`<= 380 L`)
#### [NEW] `tools/ai-eval/tasks_v5_surface_wave2.py` & `tools/ai-eval/golden_references_v5_surface_wave2.json`
- Lockstep 1:1 Python ↔ TypeScript (cùng JSON payload, cùng `stateHash`, soft warning trên Web Lite khi `LOD L2 > 2,000` quads).
- Thêm **6 bài AI Eval v5 (`W2_01..W2_06`)** phủ trọn 6 nhóm `SF-02/10/22/24/28/31`.
- Rebuild WASM `Build-WasmSdk.ps1 -Step W1-4 -ForceRebuild` → xác minh **`.wasm.br <= 6,904,889 B`**.
- Thêm test:
  - C++: `test_sf_w2_s5_wasm_copilot_parity.cpp` (`SurfaceWave2WasmParityTest`)
  - Web Lite Vitest: `apps/web-lite/tests/unit/W3T7_SurfaceWave2WasmParity.test.ts` (Desktop ↔ WASM `|ΔV|/V < 0.01%` cho Torus/Bend/PowerShell/LOD/3D Curve)
  - Web Lite Playwright E2E: `apps/web-lite/tests/e2e/w3_t9_surface_wave2_wasm.spec.ts` (`0` console errors, TCMS 3D curve & Power Shell live trên WebGL2).

---

### Chặng `W2-S6` — Cold 6-Axis `inspire-debug` Live Audit (`TubeCAD.exe` + `PG1_aligned.stl`) & Wave 2 Sign-Off

- Chạy sống `out/vscode-build/bin/Release/TubeCAD.exe` (`1366×768`, cả `Photo Booth` & `Dark Sky`) + `PG1_aligned.stl`:
  - Kiểm chứng live toàn bộ `6/6` tính năng Wave 2 (`Create ▾ -> Torus/Cone/Draw on Plane`, `Align Geom`, `Bend/Twist/Taper/Hinge/Curve Deform/Quadize`, `Shrink Wrap L2 Local-Frame LOD` trên `PG1` rồi kéo `L0` bảo toàn chi tiết, `G2 Curvature Match` + `Extract 3D Curve -> Sweep`, `Power Shell Variable-t + Open Faces` & `Sub-D Dimensions`), Command Finder `[S]` (`6/6` mở tool thật), và `Ctrl+K` Wave 2 DSL.
  - Chụp tối thiểu 10 ảnh đối chứng Dual-Theme tại `debug_output/surface-w2-s6/live/*.png`, soi pixel-level bằng `read_file` xác minh `0 px²` overlap & tương phản Dark Sky/Photo Booth.
  - Vá triệt để mọi lỗi `LEVEL-1..3` phát hiện và chạy lại toàn bộ 4 Cổng Sign-Off sau lần sửa cuối.
  - Đóng kín sổ cái Wave 2 (`6/6` `LEVEL-0`, `0` lỗi mở) & cập nhật checkpoints (`DEC-SC-045+`, `UPGRADE_STATUS.md <= 150` dòng, `WORK_LOG.md`), đảm bảo `0` tiến trình sót và `ControlStatus(release=true)`.

---

## Bộ Chuẩn Định Lượng Vàng Wave 2 (`16/16` Golden Benchmarks)

| Benchmark ID | Nhóm | Tiêu chí định lượng bắt buộc | Target tự động |
|---|---|---|---|
| `GB-SF-W2-01` | `SF-02` | `Torus` + `Cone` (`pureQuadCap`) + `Draw on Plane` trên mặt nghiêng `37°`: `quadRatio == 100%`, `nonManifold == 0`, thể tích limit khớp giải tích `<= 1.5%` | `SubDWave2PrimAlignDeformTest` |
| `GB-SF-W2-02` | `SF-10` | `Align Collinear` (`<= 1e-6 mm`), `Parallel` (`<= 0.01°`), `Perpendicular` (`90° ± 0.01°`), `Equal Length` chuỗi 4 cạnh (`<= 0.01 mm`), `0` dịch chuyển đỉnh `Pin` | `SubDWave2PrimAlignDeformTest` |
| `GB-SF-W2-03` | `SF-22` | `Bend 90°` bảo toàn độ dài cung trung hòa `<= 0.01 mm`; `Twist 45°`, `Taper 0.6`, `Hinge 3 steps` (`100%` quad, `nonManifold == 0`); `Curve Deform` RMF `0` lật góc xoắn trên đường cong chữ S 3D | `SubDWave2PrimAlignDeformTest` |
| `GB-SF-W2-04` | `SF-22` | `Quadize` trên lưới hỗn hợp `40%` tam giác + `20%` ngũ giác có `edgeCreases=10`: đầu ra **`100%` quad**, `nonManifold == 0`, bảo toàn `100%` crease & `Pin` | `SubDWave2PrimAlignDeformTest` |
| `GB-SF-W2-05` | `SF-24` | `Multi-Res LOD L0→L1→L2`: sai số mã hóa/giải mã `<= 1e-9 mm`; kéo `L0` `+20 mm` & xoay `25°` giữ nguyên biên độ chi tiết cục bộ `<= 0.05 mm`; `Bake` trên `PG1` cải thiện `RMS` rõ rệt so với `L0` | `SubDWave2LodPowerShellDimTest` |
| `GB-SF-W2-06` | `SF-31` | `Power Shell`: 2 vùng dày khác nhau (`2.0 mm` vs `4.0 mm`) + khoét 2 mặt hở (`openFaceIndices`): watertight closed solid cage, `nonManifold == 0`, chênh dày đo thực đúng `±0.15 mm` từng vùng | `SubDWave2LodPowerShellDimTest` |
| `GB-SF-W2-07` | `SF-31` | `Dimension-Driven Sub-D`: giải đồng thời `VertexDistance=120 mm` + `EdgeLength=30 mm` + `PlaneOffset=15 mm` + `EdgeAngle=90°` với `Pin` & `Symmetry`: `maxResidual <= 0.01 mm` & `<= 0.05°` | `SubDWave2LodPowerShellDimTest` |
| `GB-SF-W2-08` | `SF-28` | `G2 Curvature Match` lên trụ/torus OCCT: `maxG0 <= 0.05 mm`, `maxG1 <= 0.5°`, `maxG2RelError <= 5%` (hoặc `|Δκ| <= 0.002 mm⁻¹`) | `SurfaceWave2G2CurvePersistTest` |
| `GB-SF-W2-09` | `SF-28` | `SubD3DCurveFeature`: trích xuất biên/crease Sub-D thành `TopoDS_Wire` $C^2$ (`maxDev <= 0.01 mm`, `BRepCheck` valid) → cấp trực tiếp vào `SweepFeature` tạo ống tròn `Ø8 mm` valid và tự cập nhật khi sửa `SubD` cha | `SurfaceWave2G2CurvePersistTest` |
| `GB-SF-W2-10` | `.tcproj v3` | Round-trip `.tcproj v3` với `wave2Ext` (`LOD L2 + PowerShell + Dimensions`) + `SubD3DCurveFeature` (`volRelErr < 1e-6`, `cageSha256` khớp, file Wave 1 cũ mở `0` lỗi) | `SurfaceWave2G2CurvePersistTest` |
| `GB-SF-W2-11` | `UI/Shell` | `17` nút top-level Ribbon (`<= 1,050 px`), `6/6` lệnh `surf.wave2.*` chạy thật trong `[S]`, `0 px²` overlap cho `SurfaceDeformCard / AlignGeomCard / DimensionCard / PowerShell` với `*Iso` & `Breadcrumb`, Dark Sky contrast đạt chuẩn | `SurfaceWave2UiAndToolsTest` |
| `GB-SF-W2-12` | `WASM/AI` | `.wasm.br <= 6,904,889 B`, Desktop↔WASM `|ΔV|/V < 0.01%` cho `Torus + Bend + PowerShell + LOD`, Lockstep `TubeScript v5` `100%`, AI Eval v5 `6/6` PASS, Playwright `w3_t9` `0` console error | `SurfaceWave2WasmParityTest` + `W3T7` + `w3_t9` |
| `GB-SF-W2-NEG-01` | `Negative` | Tham số lỗi (`Torus r>=R`, `Cone h<=0`, `DrawOnPlane` tự cắt, `Taper<=0`, `Align` cạnh 0) → trả đúng mã `ERR_*`, `0` crash, `0` biến dạng cage | `SubDWave2PrimAlignDeformTest` |
| `GB-SF-W2-NEG-02` | `Negative` | `LOD` vượt trần (`level > 2` hoặc mặt `> 8,000`) → trả cứng `ERR_LOD_FACE_BUDGET_EXCEEDED` | `SubDWave2LodPowerShellDimTest` |
| `GB-SF-W2-NEG-03` | `Negative` | `Dimension-Driven Sub-D` mâu thuẫn (`L=50` và `L=80` cùng cạnh) → trả `ERR_SUBD_DIM_OVERCONSTRAINED`, cage gốc bất biến `0.000 mm` | `SubDWave2LodPowerShellDimTest` |
| `GB-SF-W2-NEG-04` | `Negative` | `G2 Match` trên cage chỉ có 1 vòng lưới (thiếu 2-ring) → phát `WARN_G2_UNDERCONSTRAINED_RING`, không crash; `wave2Ext` JSON hỏng/NaN trong `.tcproj` bị từ chối sạch | `SurfaceWave2G2CurvePersistTest` |

---

## Verification Plan

### Automated Tests (Chạy cuối mỗi chặng & full gate tại `W2-S6`)

```powershell
# 1. Architecture Guardrails (0 violations, 32 ratchets unchanged, MainWindow.cpp == 380)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .agents/skills/tubecad-architecture-guard/scripts/check_guardrails.ps1

# 2. Release MSVC x64 Build & FULL CTest (159 cũ + toàn bộ Wave 2 mới == 100% PASS trong 1 lần -j 4)
& "C:/Program Files/CMake/bin/cmake.exe" --build out/vscode-build --config Release -j 4
& "C:/Program Files/CMake/bin/ctest.exe" --test-dir out/vscode-build -C Release -j 4 --output-on-failure

# 3. WASM SDK Rebuild (chỉ khi chạm L1-L2, tại W2-S5 / W2-S6) & kiểm trần <= 6,904,889 B
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/wasm-build/Build-WasmSdk.ps1 -Step W1-4 -ForceRebuild

# 4. FULL Web Lite (typecheck + build + Vitest 13/13 + Playwright E2E 12/12)
Push-Location apps/web-lite; npm.cmd run typecheck; npm.cmd run build; npm.cmd run test:unit; npm.cmd run test:e2e; Pop-Location

# 5. Inspire Frozen Baseline Integrity (4/4 inspire-surface & 12/12 inspire-solidworks B01)
& "out/wasm-sdk/toolchain/bootstrap-python/python.exe" C:/Users/PC/.gemini/config/plugins/brand-dev-kit/skills/inspire/scripts/approval_tool.py verify --docs docs/upgrades/mini-cad/inspire-surface
& "out/wasm-sdk/toolchain/bootstrap-python/python.exe" C:/Users/PC/.gemini/config/plugins/brand-dev-kit/skills/inspire/scripts/approval_tool.py verify --docs docs/upgrades/mini-cad/inspire-solidworks
```

### Manual Verification (`W2-S6` Live Gate)
- Chạy `out/vscode-build/bin/Release/TubeCAD.exe` ở `1366×768` trên cả `Photo Booth` và `Dark Sky`, nạp `PG1_aligned.stl`, kiểm chứng tương tác trực tiếp `6/6` nhóm Wave 2 + `Ctrl+K` Wave 2 DSL, chụp ảnh vào `debug_output/surface-w2-s6/live/`, soi từng PNG xác minh `0 px²` overlap, đóng sạch `0` process và gọi `ControlStatus(release=true)`.
