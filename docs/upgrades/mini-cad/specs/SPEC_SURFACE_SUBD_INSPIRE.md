# Master Function Specification & Step-by-Step Operator Workflows: Workspace `SURFACE / SUB-D & SCAN RETOPO` (`INS-SF-01..04` × `UP-SF-01..12`)

- **Document ID:** `SPEC-SF-INSPIRE-MASTER`
- **Version:** `v1.2 DESIGN APPROVED (B01 FROZEN)`
- **Status:** `B01 FROZEN & VERIFIED (DEC-SC-038, Q1..Q6 LOCKED)` — User phê duyệt thiết kế **`"duyệt"`** ngày `2026-12-05`; đã đóng băng **`4/4` baseline `INS-SF-01..04` `B01`** trong [`APPROVALS.md`](../inspire-surface/APPROVALS.md) (`approval_tool.py verify`: `PASS`, `active_baselines: 4`); `implementation_verified: false` (chờ lập & phê duyệt Kế hoạch Thực thi chi tiết Wave 1 trước khi viết code UI/Model).
- **Date:** `2026-12-05`
- **Thẩm quyền Thiết kế Đóng băng (`B01` Read-Only):**
  - Sổ duyệt bất biến (`4/4` `B01` VERIFIED): [`APPROVALS.md`](../inspire-surface/APPROVALS.md)
  - Trang duyệt đóng băng (Read-Only): [`INS-SF-01-approved.html`](../inspire-surface/views/INS-SF-01-approved.html) · [`INS-SF-02-approved.html`](../inspire-surface/views/INS-SF-02-approved.html) · [`INS-SF-03-approved.html`](../inspire-surface/views/INS-SF-03-approved.html) · [`INS-SF-04-approved.html`](../inspire-surface/views/INS-SF-04-approved.html)
  - Trang xem duyệt tổng hợp & Chỉ mục (`0` pending): [`REVIEW_SURFACE_SUBD.html`](../inspire-surface/drafts/REVIEW_SURFACE_SUBD.html) · [`INDEX.html`](../inspire-surface/drafts/INDEX.html)
- **Scope Boundary:** Đặc tả chức năng, trình tự thao tác người dùng và hợp đồng hành vi 6 mục (**Design-Only** — giữ nguyên kiến trúc sau Spike `P5`, chưa chỉnh sửa UI/Viewer/`MainWindow.cpp`).
- **Tài liệu Đồng hành Khóa 1:1:**
  - Kế hoạch Triển khai Chi tiết Wave 1 (`SF-S1..SF-S7`, `4` điểm dừng `PAUSE #1..#4`): [`2026-12-05-surface-subd-wave1-implementation-plan.md`](../plans/2026-12-05-surface-subd-wave1-implementation-plan.md).
  - Kiến trúc Workflow, State Machine & Guardrails: [`2026-12-05-surface-subd-workflow-and-behavior-architecture.md`](2026-12-05-surface-subd-workflow-and-behavior-architecture.md) (`ARCH-SPEC-SF-01 v1.2-p5-verified`).
  - Sổ cái Đối chiếu Hậu kiểm 6 Trục (`25/25` dòng): [`DISCREPANCY_LEDGER_SURFACE_SUBD.md`](../DISCREPANCY_LEDGER_SURFACE_SUBD.md).
  - Bộ Chuẩn Định lượng Vàng (`20` cases: `GB-SF-01..12`, `GB-SF-UI-01..02`, `GB-SF-NEG-01..06`): [`GOLDEN_SURFACE_SUBD_BENCHMARKS.md`](../GOLDEN_SURFACE_SUBD_BENCHMARKS.md).
  - Báo cáo Thực nghiệm Spike Headless `P5` (`[P5-SPIKE-GATE: PASSED]`): [`2026-12-05-surface-spike-p5-trim-split-report.md`](../reports/2026-12-05-surface-spike-p5-trim-split-report.md).
  - Nguồn nghiên cứu & thực nghiệm đối chiếu:
    - [`research-surface-user-pain-points-and-cross-benchmark-2026-12-05.md`](../research-surface-user-pain-points-and-cross-benchmark-2026-12-05.md) (`PP-01..PP-10`, `UP-SF-01..08`).
    - [`research-power-surfacing-workflow-and-kernel-reqs-2026-12-04.md`](../research-power-surfacing-workflow-and-kernel-reqs-2026-12-04.md) (`K-REQ-01..08`) & manual gốc [`PowerSurfacingHelp4.pdf`](../references/PowerSurfacingHelp4.pdf) (`118` trang, SHA-256 `0e6a9536eed0130c886560f08961e2c3ba59c12098cdece5f5e41178fb53ba7c`).
    - [`2026-12-04-surface-poc-p1-p4-report.md`](../reports/2026-12-04-surface-poc-p1-p4-report.md) (chỉ số đo thực `PG1_aligned.stl`, SolidWorks/Parasolid & WASM `+246.46 KiB` Brotli).

---

## 1. Khóa Quy ước Nguồn Tham chiếu (`R100+`, `Q6`) & Đối chiếu Mã nguồn Sống

### 1.1. Không gian Thư mục & Đánh số Nguồn Độc lập (`Q6`)

Để bảo vệ tuyệt đối hồ sơ `INS-SW-01..12` (`R01..R99` tại `docs/upgrades/mini-cad/inspire-solidworks/`) khỏi mọi xung đột `Duplicate IDs in sources`, toàn bộ hồ sơ trực quan Inspire của Workspace `Surface / Sub-D` đặt tại **`docs/upgrades/mini-cad/inspire-surface/`** với dải mã nguồn độc lập **`R100+`**:

| Source ID (Reserved `R100+`) | Tài liệu gốc / Mảnh trích xuất verbatim tại `inspire-surface/sources/` *(đã khóa SHA-256)* | Phạm vi trang / Nội dung đối chiếu *(đã xác minh theo Mục lục tr.2–5 của `PowerSurfacingHelp4.pdf`)* | Gói Inspire sử dụng |
|---|---|---|---|
| **`R100`** | `R100_PowerSurfacingHelp4.pdf` (`118` trang, `8,367,541` bytes, SHA-256 `0e6a9536eed0130c886560f08961e2c3ba59c12098cdece5f5e41178fb53ba7c`) | Toàn văn Manual Power Surfacing v4 & RE (nPower / IntegrityWare) | `INS-SF-01..04` |
| **`R101`** | `R101_PS4_Primitives_Convert_View_RE_Prep.pdf` (`29` trang, trích từ `R100` tr.6–16, 23, 28, 32, 87, 90–102, 108, SHA-256 `2429dc631e0bf6433e334c7064ca4ed276f96df8b72a8a9603db0a29efa8957f`) | Primitives (`6–10`), Viewing (`11,23`), Conversion Modes (`15–16,90`), Section (`28`), Selection Sets (`32,94–96`), RE Prep (`91–102`), `Quad Wrap` (`108`) | `INS-SF-01` |
| **`R102`** | `R102_PS4_Select_Triad_Topo_Crease_Mirror_Ref.pdf` (`59` trang, trích từ `R100` tr.12–13, 17–22, 24–27, 29–31, 37–52, 57–72, 76–78, 88, 98–99, 109–114, SHA-256 `3b73a782300364a2c1550cbbc65802668898b7c18e3646a2e05486868339091d`) | Selection (`12,17–22,24–27,77`), Triad & `A` Additive (`13,24,29–30`), Alignment/Flatten (`31,70`), Topo Ops (`37,39–40,43–52,71–72,76,78`), Crease (`22,41–42`), Mirror (`57–58`), Boundary (`59`), Ref Tools (`15,60–67`), Quad Draw & Constraints (`88,98–99,109–114`) | `INS-SF-02` |
| **`R103`** | `R103_PS4_ShrinkWrap_Checker_Zebra_Distance.pdf` (`15` trang, trích từ `R100` tr.11, 23, 34, 79, 82, 87–90, 98–99, 115–118, SHA-256 `658f5128c4b97a65ad727aaa3bccfb7c31aa8d5d3ae4c5973d9036b20e99f90e`) | Viewing (`11,23`), SubD Checker (`34`), Zebra & Curvature (`79,82`), PushBack (`87,98`), Shrink Wrap `L0/L1` (`88–89,115–116`), Distance Heatmap (`116–118`) | `INS-SF-03` |
| **`R104`** | `R104_PS4_Thicken_Boundary_Slice_Knit_IO.pdf` (`9` trang, trích từ `R100` tr.15–16, 59, 62, 75, 77, 80–82, SHA-256 `3878afdd689ab86be39981f78f4079b502e4920b722cba171e156da8f5c021b1`) | `Delete & Knit` (`15,62`), Conversion (`15–16`), Boundary (`59`), Sub-D Thicken (`75`), Slice (`77`), Import/Export `.obj` (`80,82`) | `INS-SF-04` |
| **`R105+`** | Ghi chú đối sánh chính thức Cross-CAD (`UP-SF-01..12`: Fusion Form, Plasticity, Geomagic Design X, QuickSurface, Rhino 8 QuadRemesh/Zebra, SolidWorks Hybrid, Maya Quad Draw) | Trích lục từ `research-surface-user-pain-points-and-cross-benchmark-2026-12-05.md` & `ARCH-SPEC-SF-01` | `INS-SF-01..04` |

### 1.2. Đối chiếu Mã nguồn Sống (Đã Có Trong Repo vs Cần Bổ Sung Ở Wave 1)

Xác minh trực tiếp trên các file header/source hiện hành (không suy đoán):

| Thư viện / File sống | Đã có sẵn & đã kiểm chứng (`P1..P4`) | Cần mở rộng ở Spike `P5` / Wave 1 |
|---|---|---|
| [`SubDCage.h`](../../../../libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDCage.h) | `kHardCreaseSharpness = 10.0`, `makeEdgeKey`, `edgeCreases`, `faceBoundaryGroups`, `edgeBoundaryTags`, `validate`, `makeBox`, `makeCurvedBoxWithEVs`, `makePlaneGrid`, `makeCurvedOpenPatch`, `makeCylinder`. | Thêm `pinnedVertices` (`std::unordered_set<int>`), `freePullVertices`, mã hóa composite 32-bit `faceBoundaryGroup = (skinLayer << 16) \| (userRegionId & 0xFFFF)`, và `SubDTopologyOps` / `SubDSymmetryOps` / `SubDPrimitivesExt`. |
| [`ISubDEvaluator.h`](../../../../libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/ISubDEvaluator.h) & [`OpenSubdivEvaluator.h`](../../../../libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/OpenSubdivEvaluator.h) | `BoundaryInterpolation::EdgeAndCorner`, `PatchExportOptions` (`maxIsolationLevel = 2`, `useInfSharpPatch = true`), `evaluateBfrFaceBatch`, `evaluateBfrFaceStencils`, `buildLimitStencils`, `extractBSplinePatches`, `subdivideUniformOnce`, `updateControlVertices`. | Thêm `SubDFastTessellator` dùng pre-baked `OpenSubdiv::Far::LimitStencilTable` (`4×4` / quad) cập nhật `< 4 ms` + xuất pháp tuyến và góc `Draft Angle` từng đỉnh. |
| [`ScanRoiMeshCleaner.h`](../../../../libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/ScanRoiMeshCleaner.h) & [`ScanRegionGrowing.h`](../../../../libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanRegionGrowing.h) | `RoiCleanOptions` (`weldTolMm = 1e-4`, `isolateLargestComponent`, `useSeedPoint`, `splitPinchVertices`, `fillPinholes`, `maxPinholeBoundaryEdges = 30`, `sharpCreaseAngleDeg = 35.0`), `cropAndClean`, `cleanTriangleSoup`. | Thêm `ScanSmartRoiOps`: `Lasso` frustum, `Plane Cut`, `CurvedSurfaceFlood` (`planarityTol = ∞`, khắc phục giới hạn `planarityTolMm = 1.5` của `MagicWandOptions`), và `keepHoleLoopIds`. |
| [`IQuadRemeshAdapter.h`](../../../../libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/IQuadRemeshAdapter.h) & [`InstantMeshesAdapter.h`](../../../../libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/InstantMeshesAdapter.h) | `QuadRemeshOptions` (`targetFaces = 400`, `creaseAngleDeg = 35.0`, `alignToBoundaries = true`, `pureQuad = true`, `deterministic = true`, `minCreaseChainEdges = 3`, `pruneShortCreaseSpurs = true`) + bộ lọc crease đa tỷ lệ `±1.8 mm` + 1-step scale calibration. | Mở thanh UI `targetFaces ∈ [100, 1200]` (default `500`), `creaseAngleDeg ∈ [20°, 60°]` (default `35°`), `symmetryPlane` guide tùy chọn. |
| [`ShrinkWrapSolver.h`](../../../../libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/ShrinkWrapSolver.h) | `ShrinkWrapOptions` (`maxIterations = 5`, `samplesPerFaceAxis = 3`, `maxNormalAngleDeg = 60.0`, `maxSearchDistMm = 15.0`, `holeRimExcludeRadiusMm = 1.5`, `wPointToPlane = 1.0`, `wTangentAnchor = 0.08`, `wBoundaryFairing = 0.25`, `wThinPlate = 0.04`, `bakeLevel1Offset`, `level1Iterations = 3`, `ConjugateGradient` / `SparseLU`, `interiorHoleRimPoints`). | Thêm `pinnedVerts` (trọng số hút cao/khóa), `freePullVerts` (miễn lực hút), ràng buộc đối xứng trục `G¹`, thanh trộn `smoothFitRatio ∈ [0, 1]`, và xuất `SignedDeviationMap` (`RMS / P95 / P99 / Max`). |
| [`SubDCageThickener.h`](../../../../libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDCageThickener.h) | `ThickenOptions` (`thicknessMm = 2.5`, `inward = true`, `maxEvenFactor = 2.0`, `enableTukeyFilter = true`, `enableSelfIntersectionGuard = true`, `flatRim = true`, `rimCreaseSharpness = 10.0`), `ThickenResult` (`clampedVertexCount`, `min/mean/maxMeasuredThicknessMm`). | Bổ sung `clampedVertexIndices`, `perVertexThicknessMm`, `rimProfile` (`SoftBevel` mặc định crease `2.5` / `Rounded` / `Flat`), `moldClearanceOffsetMm ∈ [-2.0, +2.0]`, và bảo toàn composite `faceBoundaryGroup` + `edgeBoundaryTag`. |
| [`ISubDToBRepBridge.h`](../../../../libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/ISubDToBRepBridge.h), [`OcctPatchBridge.h`](../../../../libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/OcctPatchBridge.h), [`SurfaceBRepOps.h`](../../../../libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/SurfaceBRepOps.h), [`OcctSurfaceTrimSplitOps.h`](../../../../libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h) | `FacePackingMode::Normal` / `OneToOne`, `maxIsolationLevel = 2`, `sewingToleranceMm = 1e-3`, `makeSolidIfClosed = true`, `enableBfrG1Refinement`, `targetEvG1Deg = 0.5`, Boehm clamping, dyadic EV knots `{0, 0.25, 0.75, 1}`, `RemoveKnot` 4-pole Bézier; **Spike `P5` PASSED (`OcctSurfaceTrimSplitOps` + `OcctFootprintValidator` + `OcctSketchCurveValidator` + `OcctCutStripBuilder` + `OcctSeamGapMeasurer` + `PanelUidMatcher`, `SurfaceTrimSplitP5Test` 100% PASS kể cả `23/23` ca đối kháng)**. | Bật mặc định `enableBfrG1Refinement = true` cho sản phẩm; thêm `FaceProvenanceMap` xuyên `Sewing + ShapeFix`, `OcctCadBoundaryMatcher`, và bọc Worker nền Tầng 4 (progress + Cancel) cho `INS-SF-04/F03..F04`. |
| [`CommandManagerBarV2.h`](../../../../libs/TubeCAD.UI/include/TubeCAD/UI/Shell/CommandManagerBarV2.h), [`DualZoneSidebarPanel.h`](../../../../libs/TubeCAD.UI/include/TubeCAD/UI/Shell/DualZoneSidebarPanel.h), [`ModernHeaderBar.h`](../../../../libs/TubeCAD.UI/include/TubeCAD/UI/Shell/ModernHeaderBar.h), [`SelectionArbitrator.h`](../../../../libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionArbitrator.h) | `kDomainTabCount = 6` (`Features..EvaluateExport`), `kFolderCount = 4` (`Scans..TubeCutList`, 3 cột `Name/Eye/Lock`), `setSketchContext`, `SelectionCategory` 14 bit (`kAllCategories = 0x3FFFu`). | `kDomainTabCount: 6 → 7` (`SurfaceSubD = 3`, giữ cứng `SheetMetal == 2`, **17 nút** `1,026 px`), `setSubDModeActive` cập nhật cả `m_subDMainBtn` + `m_subDArrowBtn`, `kFolderCount: 4 → 5` (`SurfaceBodies = 4`) + cột `kColEntityKeepOut = 3` (`kKeepOutRole = Qt::UserRole + 6`, signal `entityKeepOutToggled`), `setSubDContext`, thêm 3 bit `SubDVertex/Edge/Face` (`kAllCategories = 0x1FFFFu`), cài LIFO cuối `SolidWorksInspireWiring.cpp:540+`. |
| [`BodyRegistry.h`](../../../../libs/TubeCAD.Model/include/TubeCAD/Model/Documents/BodyRegistry.h), [`TopoRef.h`](../../../../libs/TubeCAD.Model/include/TubeCAD/Model/Core/TopoRef.h), [`FeatureRegistry.cpp`](../../../../libs/TubeCAD.Model/src/Parametric/FeatureRegistry.cpp), [`ExtrudeFeature.cpp`](../../../../libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp), [`StepPartExporter.cpp`](../../../../libs/TubeCAD.Model/src/Persistence/StepPartExporter.cpp) | `SolidBodyRecord`, `SemanticFaceKey{creatorFeatureId, role, profileIndex, sketchEntityId, instanceIndex}`, `registerSheetMetalDefinition`, `ExtrudeFeature` (`Up to Body` + `m_weldOffsetGapMm`), `StepPartExporter`. | `BodyKind::SurfaceShell`, 6 `TopoRole` Sub-D mới ánh xạ vào `SemanticFaceKey` (`profileIndex ← regionId`, `sketchEntityId ← baseFaceId`, `instanceIndex ← panelUid`), `registerSurfaceDefinition` (giữ cứng `allDefinitions().size() == 17`), `upToBodyEmbedMm` (dịch cutter theo `+unitDir * (+embed)`) + bất biến `OuterSkinUntouched`, `allowSurfaceShells` (`Q3`), `.tcproj v3` `cachedBrepZ` (`Q2`). |

---

## 2. Ma trận Zero-Omission 1:1 (`SF-01..38` → `INS-SF-01..04`) & Bản đồ 17 Nút Ribbon (`Q1`)

### 2.1. Ma trận Ánh xạ Zero-Omission 1:1 (`SF-01..SF-38` + `SF-24b, SF-34b` — `0` Silent Omissions)

| SF ID | Nguồn / Trang `R100` | Chức năng gốc | Disposition | Nâng cấp `UP-SF` | Ánh xạ `INS-SF` | Golden Benchmarks |
|---|---|---|---|---|---|---|
| `SF-01` | `R100` tr.6–9 | Create Primitives (`Plane`, `Box`, `Cylinder`) | **`UPGRADE`** | `UP-SF-09` (`Offset Wrap +12 mm`) | `INS-SF-01 / F04` | `GB-SF-06`, `GB-SF-12` |
| `SF-02` | `R100` tr.7–9 | Create `Torus`, `Cone`, `Draw on Plane` | **`DEFER`** | Wave 2 Roadmap (`[S]`) | `INS-SF-04 / F07` | `GB-SF-UI-01` |
| `SF-03` | `R100` tr.10 | Create From Sketch / Loft | **`ADOPT`** | `UC2/UC3` Sub-D Loft | `INS-SF-01 / F04` | `GB-SF-09` |
| `SF-04` | `R100` tr.11, 23, 87, 98 | Viewing Modes (`Box/Smooth`, `PushBack`, `Transparency`) | **`ADAPT_INTENTIONAL`** | `UP-SF-05` (`[Tab]` Strip + Auto PushBack) | `INS-SF-03 / F03`, `INS-SF-01 / F01` | `GB-SF-02`, `GB-SF-UI-02` |
| `SF-05` | `R100` tr.12, 17–22, 24–27, 77 | Selection (`V/E/F`, `Loop/Ring`, `SoftSel`, `Paint`, `By Angle`) | **`UPGRADE`** | `UP-SF-03` (`4/5/6/7`, `Alt+Wheel`, RMB) | `INS-SF-02 / F01` | `GB-SF-NEG-04` |
| `SF-06` | `R100` tr.13, 24, 27, 29–30 | Triad Manipulator (`Move/Rotate/Scale`, `A` Additive, numeric) | **`UPGRADE`** | `UP-SF-03` (`Normal/World/Slide [W]` + `mm` + `[A]`) | `INS-SF-02 / F01` | `GB-SF-02`, `GB-SF-NEG-03` |
| `SF-07` | `R100` tr.15–16, 90 | Conversion Modes (`Normal`, `1-to-1 NURBS`, `Quality`) | **`UPGRADE`** | `UP-SF-08` (Direct `C²` `-70%` + `Bfr G¹` + 4-pole) | `INS-SF-01 / F03`, `INS-SF-04 / F02` | `GB-SF-03`, `GB-SF-11`, `GB-SF-12` |
| `SF-08` | `R100` tr.16 | `1-to-1 Planar` fast preview mode | **`ADAPT_INTENTIONAL`** | `SubDFastTessellator < 4 ms` luôn `>= 60 FPS` | `INS-SF-01 / F03`, `INS-SF-03 / F03` | `GB-SF-02` |
| `SF-09` | `R100` tr.31, 70 | `Flatten` / `Align to XYZ` | **`UPGRADE`** | `UP-SF-08` (Tag `SubDFlatPad <= 0.01 mm`) | `INS-SF-02 / F08` | `GB-SF-05` |
| `SF-10` | `R100` tr.31, 70 | `Align Collinear / Parallel / Perpendicular / Equal Length` | **`DEFER`** | Wave 2 Roadmap (`[S]`) | `INS-SF-04 / F07` | `GB-SF-UI-01` |
| `SF-11` | `R100` tr.32, 94–96 | Selection Sets (named static sets) | **`ADAPT_INTENTIONAL`** | `Smart ROI`, `Pin/Free-Pull`, `FlatPad`, `Boundary Tags` | `INS-SF-01 / F02`, `INS-SF-02 / F08` | `GB-SF-08`, `GB-SF-UI-01` |
| `SF-12` | `R100` tr.28 | Sectioning View in Sub-D | **`ADAPT_INTENTIONAL`** | Tái dùng `eval.section_3d` + `X-Ray` sẵn có | `INS-SF-01 / F01`, `INS-SF-01 / F02` | `GB-SF-UI-01` |
| `SF-13` | `R100` tr.34 | Sub-D Geometry Checker | **`UPGRADE`** | `UP-SF-05, UP-SF-06` (`Topo/Thicken [T]` + `clamped` đỏ) | `INS-SF-03 / F03`, `INS-SF-04 / F02` | `GB-SF-NEG-01`, `GB-SF-NEG-03` |
| `SF-14` | `R100` tr.33 | Command History Player | **`EXCLUDE`** | Thay bằng Local Undo + Parametric Timeline + Rollback | `INS-SF-04 / F07` *(kiểm kê)* | `GB-SF-11` |
| `SF-15` | `R100` tr.37, 76, 78 | `Extrude`, `Extend Border`, `Normal Push` | **`UPGRADE`** | `UP-SF-03, UP-SF-10` (`A+Drag` & `Return Flange 15–25 mm`) | `INS-SF-02 / F01`, `INS-SF-02 / F05` | `GB-SF-09`, `GB-SF-10` |
| `SF-16` | `R100` tr.39–40, 43, 51 | `Insert Loop`, `Offset Loop`, `Knife / Insert Edges`, `Chamfer Edge` | **`ADOPT`** | Bắt `50%` trung điểm khi Slide | `INS-SF-02 / F03` | `GB-SF-02`, `GB-SF-03` |
| `SF-17` | `R100` tr.22, 41–42 | `Hard Edge / Smooth Edge / Weight` | **`UPGRADE`** | `UP-SF-04` (`Crease Brush [C]` + `Auto-Fade Dart Tips`) | `INS-SF-02 / F06` | `GB-SF-03` |
| `SF-18` | `R100` tr.44 | `Erase / Dissolve` vs `Delete` | **`ADOPT`** | `Del` vs `Ctrl+Del` (`Dissolve` giữ kín lưới) | `INS-SF-02 / F04` | `GB-SF-NEG-03` |
| `SF-19` | `R100` tr.45–50, 113 | `Bridge`, `Quad/Face/Smart Fill`, `Merge`, `Sew`, `Glue` | **`UPGRADE`** | `UP-SF-03` (1 nút ngữ cảnh `Bridge / Fill [B]`) | `INS-SF-02 / F04` | `GB-SF-01` |
| `SF-20` | `R100` tr.52, 71–72, 76, 114 | `Smooth / Relax / Paint Relax`, `Subdivide`, `Flip Faces` | **`ADAPT_INTENTIONAL`** | `Shift+Drag` Relax trong `Edit Cage`; RMB `Subdivide/Flip` | `INS-SF-02 / F01`, `INS-SF-02 / F04` | `GB-SF-02` |
| `SF-21` | `R100` tr.77 | `Slice` Sub-D mesh | **`UPGRADE`** | `UP-SF-10` (`Overbuild & Trim` + `Split Panels + Gap 3–5 mm`) | `INS-SF-04 / F03`, `INS-SF-04 / F04` | `GB-SF-09`, `GB-SF-NEG-05` |
| `SF-22` | `R100` tr.38, 53–54, 73–74 | `Curve Deform`, `Quadize`, `Hinge`, `Bend/Twist/Taper` | **`DEFER`** | Wave 2 Roadmap (`[S]`) | `INS-SF-04 / F07` | `GB-SF-UI-01` |
| `SF-23` | `R100` tr.88–89, 115 | `Bake into Offset (L1)` | **`ADOPT`** | Chế độ `L1 Detail Bake` trong `Shrink Wrap` | `INS-SF-03 / F02` | `GB-SF-01`, `GB-SF-08` |
| `SF-24` | `R100` tr.55–56, 61, 88, 115 | `Bake into LOD (L1–L2 local-frame)` | **`DEFER`** | Wave 2 Roadmap (`[S]`) | `INS-SF-04 / F07` | `GB-SF-UI-01` |
| `SF-24b` | `R100` tr.55–56 | High-res Sculpt LOD 3–4 (ZBrush-style) | **`EXCLUDE`** | Ngược triết lý CAD cơ khí B-Rep sạch nhẹ | `INS-SF-04 / F07` *(kiểm kê)* | — |
| `SF-25` | `R100` tr.57–58 | Mirror / Symmetry Plane | **`UPGRADE`** | `UP-SF-07` (`Live Symmetry [M]` ICP + weld `0.5 mm` + `G¹`) | `INS-SF-02 / F07` | `GB-SF-04` |
| `SF-26` | `R100` tr.59 | Boundary Edge Tagging | **`ADOPT`** | Composite `faceBoundaryGroup` + `edgeBoundaryTag` → `TopoRef v2` | `INS-SF-01 / F02`, `INS-SF-02 / F05`, `INS-SF-02 / F08`, `INS-SF-04 / F02` | `GB-SF-05`, `GB-SF-09` |
| `SF-27` | `R100` tr.15, 60–67 | Reference Tools (`Match G0/G1` + `Delete & Knit`) | **`ADOPT`** | Tab 3 (`CAD Match`) trong Card `Flatten / Pin` | `INS-SF-02 / F08` | `GB-SF-05` |
| `SF-28` | `R100` tr.15, 60, 63–65 | `G2 Curvature Match` & `Create 3D Sketch` | **`DEFER`** | Wave 2 Roadmap (`[S]`) | `INS-SF-04 / F07` | `GB-SF-UI-01` |
| `SF-29` | `R100` tr.68–69 | `Retain Offset / Ratio / Spatial Constraints` (footwear) | **`EXCLUDE`** | Chuyên biệt ngành giày dép, phình UI | `INS-SF-04 / F07` *(kiểm kê)* | — |
| `SF-30` | `R100` tr.75 | Sub-D Thicken / Shell to Solid | **`UPGRADE`** | `UP-SF-06, UP-SF-12` (Red Clamped + `Soft Bevel` + `Mold Offset`) | `INS-SF-04 / F01` | `GB-SF-05`, `GB-SF-10`, `GB-SF-NEG-01` |
| `SF-31` | PS v5–v11 | `Power Shell 5.0` / `Dimension-Driven Sub-D` | **`DEFER`** | Wave 2 Roadmap (`[S]`) | `INS-SF-04 / F07` | `GB-SF-UI-01` |
| `SF-32` | `R100` tr.79, 82 | Curvature / Zebra Stripes Analysis | **`UPGRADE`** | `UP-SF-05, UP-SF-12` (`Zebra [Z]` + `Live Draft Angle Map`) | `INS-SF-03 / F03` | `GB-SF-10`, `GB-SF-UI-02` |
| `SF-33` | `R100` tr.80–82 & Modo/ZBrush | `.lxo / .ztl`, UV Mapping, Texture, Displacement Paint (chỉ giữ `.obj` quad) | **`EXCLUDE`** | Ngoài phạm vi CAD cơ khí (chỉ giữ Import/Export `.obj` quad theo tr.80, 82) | `INS-SF-04 / F06`, `INS-SF-04 / F07` | `GB-SF-11` |
| `SF-34` | `R100` tr.91–102 | RE Prepare Mesh (Import, Clean, Crop, Selection Sets, Orientation) | **`UPGRADE`** | `UP-SF-01` (`Smart Scan ROI` + `Curved Wand` + `Keep Holes`) | `INS-SF-01 / F05` | `GB-SF-01` |
| `SF-34b` | `R100` tr.103–105 | `Edit Selected` (nặn trực tiếp lưới scan 10M tris) | **`EXCLUDE`** | Phá dữ liệu đo gốc; giữ `ImmutableRawMesh` | `INS-SF-04 / F07` *(kiểm kê)* | `GB-SF-01` |
| `SF-35` | `R100` tr.108 (+ PS RE v6+) | Auto-Retopo / `Quad Wrap` over Reference Mesh | **`UPGRADE`** | `UP-SF-02` (`Auto-Quad Wrap` lọc `±1.8 mm`, `< 1.7 s`) | `INS-SF-01 / F06` | `GB-SF-01`, `GB-SF-12` |
| `SF-36` | `R100` tr.88, 98–99, 109–113 | RE `Draw Edges`, `Paint Faces`, `Face Grid`, `Wrap Around`, `Add/Remove Constraint` | **`UPGRADE`** | `UP-SF-03, UP-SF-11` (`Quad Draw` + `Wrap Around` + `Pin` tím/`Free-Pull`) | `INS-SF-02 / F02` | `GB-SF-01`, `GB-SF-08` |
| `SF-37` | `R100` tr.88–90, 99, 115–118 | RE `Shrink Wrap`, `Clear Shrink Wrap`, `Distance` Display, `Show Ref. Mesh` | **`UPGRADE`** | `UP-SF-05, UP-SF-11` (`L0/L1` + `Pin/Free-Pull` + `Heatmap [H]`) | `INS-SF-03 / F02`, `INS-SF-03 / F03` | `GB-SF-01`, `GB-SF-08`, `GB-SF-12` |
| `SF-38` | Đặc thù `UC2 / UC3` | Keep-Out Packaging, Wheel Arch, Fairing Boss | **`UPGRADE`** | `UP-SF-09, UP-SF-12` (Keep-Out + `4 Wheel Arch` + Hero #17 Boss) | `INS-SF-01 / F02`, `INS-SF-03 / F01`, `INS-SF-04 / F05` | `GB-SF-06`, `GB-SF-07`, `GB-SF-NEG-02` |

> **Kiểm kê tổng hợp:** Toàn bộ `38` mục `SF-01..38` (+ `SF-24b`, `SF-34b`) được phủ kín **100%** trong **`25` Function IDs** (`24` Function Wave 1: `1 ADOPT` + `20 UPGRADE` + `3 ADAPT_INTENTIONAL`, cộng `1` nhóm `INS-SF-04 / F07` gồm `6` mục `DEFER` Wave 2 & bảng kiểm kê `5` mục `EXCLUDE`) — **0 bỏ sót im lặng**.

### 2.2. Tóm tắt Bản đồ 17 Nút Ribbon (`Q1` — `1,026 px <= 1,366 px`, Dư `340 px`)

| Nhóm (Rộng px) | # | Tier | Command ID | `spec.label` | Icon SVG | Rộng (px) | Ánh xạ Function ID |
|---|---:|---|---|---|---|---:|---|
| **1. Start & Scan** (`256`) | 1 | `SplitHero` | `surf.new_or_finish` | `Sub-D` / `Finish` | `sf_subd_start` / `sf_subd_finish` | 66 | `INS-SF-01/F03`, `INS-SF-04/F02` |
| | 2 | `SplitHero` | `surf.create_prim` | `Create` | `sf_create_prim` | 62 | `INS-SF-01/F04` |
| | 3 | `CompactStack` | `surf.smart_roi` | `Smart Scan ROI` | `sf_smart_roi` | 118 | `INS-SF-01/F05` |
| | 4 | `CompactStack` | `surf.auto_quad_wrap` | `Auto-Quad Wrap` | `sf_auto_quad` | 118 | `INS-SF-01/F06` |
| **2. Sub-D Model** (`240`) | 5 | `Hero` | `surf.edit_cage` | `Edit\nCage` | `sf_edit_cage` | 58 | `INS-SF-02/F01` |
| | 6 | `Hero` | `surf.quad_draw` | `Quad\nDraw` | `sf_quad_draw` | 58 | `INS-SF-02/F02` |
| | 7 | `CompactStack` | `surf.loop_knife` | `Loop / Knife` | `sf_loop_knife` | 114 | `INS-SF-02/F03` |
| | 8 | `CompactStack` | `surf.bridge_fill` | `Bridge / Fill` | `sf_bridge_fill` | 114 | `INS-SF-02/F04` |
| | 9 | `CompactStack` | `surf.return_flange` | `Return Flange` | `sf_return_flange` | 114 | `INS-SF-02/F05` |
| **3. Shape & Guide** (`195`) | 10 | `Hero` | `surf.crease_brush` | `Crease\nBrush` | `sf_crease_brush` | 60 | `INS-SF-02/F06` |
| | 11 | `CompactStack` | `surf.live_symmetry` | `Live Symmetry` | `sf_live_symmetry` | 128 | `INS-SF-02/F07` |
| | 12 | `CompactStack` | `surf.flatten_pin` | `Flatten / Pin` | `sf_flatten_pin` | 128 | `INS-SF-02/F08` |
| | 13 | `CompactStack` | `surf.keep_out` | `Keep-Out Guard` | `sf_keep_out` | 128 | `INS-SF-03/F01` |
| **4. Fit & Thicken** (`127`) | 14 | `Hero` | `surf.shrink_wrap` | `Shrink\nWrap` | `sf_shrink_wrap` | 60 | `INS-SF-03/F02` |
| | 15 | `Hero` | `surf.thicken` | `Thicken\nShell` | `sf_thicken` | 60 | `INS-SF-04/F01` |
| **5. Solid & Panels** (`140`) | 16 | `SplitHero` | `surf.trim_split` | `Trim / Split` | `sf_trim_split` | 70 | `INS-SF-04/F03`, `F04`, `F06` |
| | 17 | `Hero` | `surf.fairing_boss` | `Fairing\nBoss` | `sf_fairing_boss` | 63 | `INS-SF-04/F05` |

- **Công thức kiểm toán bề rộng:** `16` (lề `toolStrip`) `+ 4 × 13` (`4` divider) `+ 256 + 240 + 195 + 127 + 140` = **`1,026 px <= 1,366 px`** (dư **`340 px`**, `17/17` SVG duy nhất, `0` chuỗi `"▾ ▾"`).

---

## 3. Hợp đồng Toán học, Kernel, Mã Chẩn đoán & Guardrails Kiến trúc 4 Tầng

### 3.1. Công thức Toán học & Hình học Cốt lõi (`OpenSubdiv 3.8.0` + `Eigen 3.4.0` + `OCCT 7.9.0`)

1. **Đánh giá Mặt Giới hạn Thời gian thực (`SubDFastTessellator`):**
   Với mỗi mẫu $(u,v)$ trên ô quad (mạng $4 \times 4$ mẫu/quad), sử dụng bảng stencil tiền tính `OpenSubdiv::Far::LimitStencilTable`:
   $$\mathbf{P}(u,v) = \sum_{j \in \mathcal{N}} w_j^P(u,v)\,\mathbf{V}_j, \qquad \mathbf{n}(u,v) = \frac{\mathbf{P}_u \times \mathbf{P}_v}{\|\mathbf{P}_u \times \mathbf{P}_v\|}$$
   Khi kéo đỉnh, chỉ chạy `UpdateValues` phức tạp $O(|\text{stencils}|)$ (`< 4 ms` cho `1,200` quads), sai số so với `Bfr::Surface<double>` $\le 10^{-6}\ \text{mm}$.
2. **Hàm Năng lượng `Shrink Wrap` có Hỗ trợ `Pin / Free-Pull` & Đối xứng (`ShrinkWrapSolver`):**
   $$\min_{\Delta \mathbf{V}} \sum_{i \in \mathcal{S}_{\text{valid}}} \omega_i \Big( w_{\text{p2p}} \big[(\mathbf{P}_i(\mathbf{V}+\Delta\mathbf{V}) - \mathbf{q}_i)\cdot \mathbf{n}_i\big]^2 + w_{\text{tan}}\|\mathbf{P}_i(\mathbf{V}+\Delta\mathbf{V}) - \mathbf{q}_i\|^2 \Big) + w_{\text{tp}}\|L_{\text{bi}}(\mathbf{V}+\Delta\mathbf{V})\|^2 + w_{\text{bdy}}\|L_{\text{bdy}}(\mathbf{V}+\Delta\mathbf{V})\|^2 + \lambda\|\Delta\mathbf{V}\|^2$$
   trong đó trọng số vùng mẫu $\omega_i = 0$ cho mọi mẫu nằm trên vùng đỉnh `freePullVerts` hoặc trong bán kính `holeRimExcludeRadiusMm = 1.5 mm` quanh `interiorHoleRimPoints`, $\omega_i = 2.0$ cho vùng `pinnedVerts` (ôm sát thân zin `UC3`), và $\omega_i = 1.0$ cho vùng thường; thanh trượt `smoothFitRatio` $s \in [0,1]$ điều biến $w_{\text{tp}}(s) = 0.01 + 0.19\,(1-s)^2$ và $w_{\text{bdy}}(s) = 0.08 + 0.42\,(1-s)^2$. Giải bằng `Eigen::ConjugateGradient` (warm-start) hoặc `Eigen::SparseLU` (`EIGEN_MPL2_ONLY`).
3. **Bù Góc Sắc, `Mold Clearance Offset` Bảo Toàn Chiều Dày & Kẹp Chống Tự Cắt (`SubDCageThickener`):**
   Với độ dày mục tiêu $t > 0$ và bù khe hở khuôn $m = \text{moldClearanceOffsetMm}$, mỗi đỉnh nội bộ dịch trước mặt chuẩn (A-skin) theo pháp tuyến Newell đã lọc IRLS Tukey $\hat{\mathbf{n}}_v$ (kèm chốt chống tự cắt tại góc lõm sâu), **rồi mới** offset mặt đối diện **từ mặt chuẩn đã dịch** với hệ số bù góc $k_{\text{even}} \in [1.0, 2.0]$ để bảo toàn chính xác chiều dày thành $t$:
   $$\mathbf{V}_v^{\text{base}} = \mathbf{V}_v + m\,\hat{\mathbf{n}}_v, \qquad \mathbf{V}_v^{\text{opp}} = \mathbf{V}_v^{\text{base}} + \sigma \cdot \min\!\big(k_{\text{even}}\,t,\; t_{\text{safe},v}\big)\,\hat{\mathbf{n}}_v$$
   (với `inward = true`: $\sigma = -1$, $\mathbf{V}_v^{\text{out}} = \mathbf{V}_v^{\text{base}}$, $\mathbf{V}_v^{\text{in}} = \mathbf{V}_v^{\text{opp}}$; với `inward = false`: $\sigma = +1$, $\mathbf{V}_v^{\text{in}} = \mathbf{V}_v^{\text{base}}$, $\mathbf{V}_v^{\text{out}} = \mathbf{V}_v^{\text{opp}}$). Nhờ cộng dồn từ $\mathbf{V}_v^{\text{base}}$, khi $m = -0.30\ \text{mm}$ và $t = 3.00\ \text{mm}$ mặt ngoài lùi chuẩn $-0.30 \pm 0.01\ \text{mm}$ đồng thời chiều dày thành vẫn giữ đúng $3.00 \pm 0.05\ \text{mm}$ (`GB-SF-10`). Đỉnh $v$ bị gắn cờ đỏ trong `clampedVertexIndices` khi độ dày thực đo giữa hai mặt $t_{\text{local},v} < 0.7 \cdot t$.
4. **Hợp đồng Bảo toàn Truy vết `TopoRef v2` qua Composite `faceBoundaryGroup`:**
   $$\text{packedGroup} = (\text{skinLayer} \ll 16) \;\big|\; (\text{userRegionId} \mathbin{\&} \text{0xFFFF})$$
   với $\text{skinLayer} \in \{1=\text{SubDOuterSkin},\; 2=\text{SubDInnerSkin},\; 3=\text{SubDRim}\}$ và $\text{userRegionId}$ lưu nhóm `SubDFlatPad`, `SubDFlange` hoặc `BoundaryTag` người dùng. `OcctPatchPacking` chỉ gộp các patch có cùng `packedGroup`, sau đó truy vết xuyên `sewer.Modified(face)` và `fixer.Context()->Apply(face)` vào cấu trúc sống `SemanticFaceKey` tại [`TopoRef.h:68-74`](../../../../libs/TubeCAD.Model/include/TubeCAD/Model/Core/TopoRef.h#L68-L74) (`{creatorFeatureId, role, profileIndex ← regionId, sketchEntityId ← baseFaceId, instanceIndex ← panelUid}` — bảo toàn 100% tương thích nhị phân & toán tử so sánh).
5. **Độ Chính xác `Direct C²` & Khử 6-Pole STEP (`OcctPatchBridge` + `OcctEvG1Refiner`):**
   - Mặt đều $(M+3)\times(N+3)$ dùng Boehm endpoint clamping trực tiếp (cấm tuyệt đối gọi `CompBezierSurfacesToBSplineSurface` 3 tham số do bug OCCT 7.9.0 L215).
   - Mặt quanh đỉnh kỳ dị EV dùng nút nhị phân chính xác `{0.0, 0.25, 0.75, 1.0}` + `OcctEvG1Refiner` (Point-to-Plane + Scale-Invariant $G^1$) + `RemoveKnot(ki, 0, 1e-7)` đưa 100% cạnh STEP về đường Bézier 4-pole `.PIECEWISE_BEZIER_KNOTS.`.
   - Ngưỡng chất lượng: `maxDev <= 0.02 mm`, `meanEvG1 <= 0.5°`, `Auto-Fade Dart` vuốt độ sắc `10 → 3 → 1 → 0` đạt `dart maxSmoothG1 <= 1.5°`.
6. **Góc Thoát Khuôn `Draft Angle` & Vỏ Khoảng Hở Keep-Out (`UP-SF-09`, `UP-SF-12`):**
   - Với vector hướng rút khuôn đơn vị $\hat{\mathbf{d}}_{\text{pull}}$ và pháp tuyến ngoài $\hat{\mathbf{n}}$:
     $$\alpha_{\text{draft}} = \arcsin\!\big(\text{clamp}(\hat{\mathbf{n}}\cdot \hat{\mathbf{d}}_{\text{pull}},\,-1,\,1)\big) \cdot \frac{180^\circ}{\pi}$$
     Phân loại màu: Đỏ (`Undercut`) nếu $\alpha_{\text{draft}} < 0^\circ$; Vàng (`Cận ngưỡng`) nếu $0^\circ \le \alpha_{\text{draft}} < \alpha_{\min}$ (mặc định $2.0^\circ$); Xanh (`An toàn`) nếu $\alpha_{\text{draft}} \ge \alpha_{\min}$.
   - Khoảng hở khả dụng tới Keep-Out BVH cho vỏ dày $t$ hướng vào trong:
     $$c_{\text{eff}}(v) = d_{\text{BVH}}(\mathbf{P}_v) - t_{\text{inward}}$$
     Phát sáng đỏ `[K]` khi $c_{\text{eff}}(v) < c_{\min}$ (mặc định $10.0\ \text{mm}$).
7. **Khóa Bất biến `Up-to-Fairing Boss` (`UC2` — `RT-09`):**
   $$0 < e_{\text{embed}} \le \min(0.4\ \text{mm},\; 0.4 \cdot t)$$
   Sau phép `BRepAlgoAPI_Fuse`, toàn bộ tập mặt mang `TopoRole::SubDOuterSkin` phải bất biến 100% về số lượng mặt, diện tích và độ lệch điểm mẫu ($\le 10^{-6}\ \text{mm}$); nếu không, hủy Boolean và trả cứng `ERR_BOSS_BREACHED_OUTER_SKIN`.

### 3.2. Danh mục Mã Chẩn đoán Chuẩn Hóa (`ERR_*` / `WARN_*` / `INFO_*` — Khớp 1:1 Với Ledger & Benchmarks)

| Mã Chẩn đoán | Loại | Điều kiện Kích hoạt | Hành vi Bắt buộc & Phục hồi |
|---|---|---|---|
| `ERR_SUBD_SELF_INTERSECT` | Error | Đảo pháp tuyến 1-ring hoặc tự cắt BVH phi cục bộ (`RT-01`) | Tô đỏ mặt lỗi, chặn Convert B-Rep, giữ nguyên phiên `SubDEditMode` (`GB-SF-NEG-03`). |
| `ERR_BOSS_BREACHED_OUTER_SKIN` | Error | `embed > min(0.4, 0.4*t)` hoặc `Fuse` chạm `SubDOuterSkin` (`RT-09`) | Hủy phép Boolean, `0` mutation lên vỏ ngoài (`GB-SF-NEG-02`). |
| `ERR_SPLIT_CURVE_INCOMPLETE` | Error | Sketch cắt `Trim/Split` cụt không vắt qua 2 biên hoặc đầu mút kẹt lỗ kín (`P5-4/5`) | Chặn cắt, đánh dấu chấm cam tại đúng tọa độ 3D đầu mút hở (`<= 0.5 mm`, `GB-SF-NEG-05`). |
| `ERR_INVALID_GAP` / `ERR_GAP_TOO_LARGE` / `ERR_NO_INTERSECTION` | Error | `panelGapMm <= 0 / NaN / Inf`, gap làm biến mất tấm (convex hull calipers), hoặc vòng cắt không giao biên (`P5-4/5`) | Chặn sạch với `0` mutation lên Master Shell (`GB-SF-NEG-05`). |
| `ERR_ROI_EMPTY_OR_DEGENERATE` | Error | ROI chọn `0` tam giác hợp lệ hoặc toàn tam giác suy biến | Chặn Apply/Auto-Quad, giữ vùng chọn để vẽ lại. |
| `ERR_LOFT_OPEN_OR_MISMATCH` | Error | `Sub-D Loft` có `< 2` Sketch hoặc profile hở/tự cắt | Báo chính xác tên Sketch lỗi, `0` tạo feature mồ côi. |
| `ERR_BREP_CONVERT_INVALID` | Error | `Sewing` / `BRepCheck_Analyzer` fail trong `AsyncBRepConvert` | Nhảy `DiagnosticFallback`, highlight chính xác face/edge lỗi, quay lại `SubDEditIdle`. |
| `ERR_CACHE_CORRUPT_OR_ZIPBOMB` | Error | `cachedBrepZ` giải nén `> 64 MiB`, tỷ lệ `> 100×` hoặc sai `cageSha256` (`Q2`) | Chặn giải nén, tự động fallback rebuild sạch từ `SubDCage` JSON (`GB-SF-NEG-06`). |
| `ERR_STEP_SHELL_BLOCKED_SOLID_ONLY` | Error | Xuất STEP ở chế độ `Solid-only` khi chỉ có `BodyKind::SurfaceShell` (`Q3`) | Chặn ghi file rỗng, hướng dẫn tắt `Solid-only` hoặc chạy `Thicken`. |
| `ERR_INVALID_WHEEL_ARCH_PARAMS` | Error | Thông số Wheel Arch phi vật lý (`OD <= 0`, `W <= 0`, `\|Steer\| > 55°`, `NaN`) (`Q4`) | Từ chối sạch, `0` mutation lên `KeepOutRefs`. |
| `WARN_THICKEN_CLAMPED` | Warn | Có đỉnh bị kẹp `t_local < 0.7 * t` trong `SubDCageThickener` (`RT-04`) | Tô đỏ chính xác `clampedVertexIndices` trước khi Convert (`GB-SF-NEG-01`). |
| `WARN_SYMMETRY_WELDED` | Warn | `Live Symmetry [M]` tự hàn đỉnh `\|d\| <= 0.5 mm` về `d = 0` (`RT-02`) | Thông báo số đỉnh đã hàn và khóa `G¹ <= 0.1°` (`GB-SF-04`). |
| `WARN_MISSING_TOPOREF` | Warn | Sửa/xóa vùng topology làm feature con mất `SemanticFaceKey` (`RT-05`) | Cô lập feature con, giữ bóng mờ hình cũ, cung cấp RMB `Re-attach Reference` (`GB-SF-05`). |
| `WARN_KEEPOUT_CLEARANCE` | Warn | Vùng vỏ có `dist - t < minClearanceMm` (`UP-SF-09`) | Phát sáng đỏ (`[K]`), hiển thị `MinClr`, đề xuất chạy `Auto Push-Out` (`GB-SF-06`). |
| `WARN_PUSHOUT_PINCHED` | Warn | Vỏ bị kẹp 2 phía bởi vật cản Keep-Out đối diện | Đẩy tới giới hạn an toàn không tự cắt, liệt kê đỉnh còn thiếu `mm`. |
| `WARN_DRAFT_UNDERCUT` | Warn | Phát hiện mặt có `draftAngle < 0°` (Đỏ) hoặc `< minDraftDeg` (Vàng) | Tô bản đồ màu `Draft Angle`, hiển thị `%` diện tích undercut (`GB-SF-10`). |
| `WARN_STEP_CONTAINS_SURFACE_SHELL` | Warn | Xuất STEP khi `allowSurfaceShells = true` và có `BodyKind::SurfaceShell` (`Q3`) | Hiện banner xác nhận rõ ràng trước khi ghi file (`GB-SF-11`). |
| `WARN_CAD_MATCH_GAP` | Warn | `CAD Match` + `Delete & Knit` còn khe hở vượt `sewingToleranceMm` | Đánh dấu tọa độ khe hở bằng chấm vàng, không ép sinh Solid hỏng. |
| `INFO_HOLES_PRESERVED` | Info | `Keep Selected Holes` bảo vệ vòng lỗ bắt ốc khỏi `Fill Pinholes` / `ShrinkWrap` (`RT-03`) | Hiển thị số vòng lỗ được giữ trên Card (`GB-SF-01`). |
| `INFO_SCAN_LOD_ACTIVE` | Info | Mesh scan `> 2M` tam giác tự hạ LOD hiển thị viewport (`RT-07`) | BVH vẫn truy vấn trên `ImmutableRawMesh` gốc 100%. |
| `INFO_CONVERT_CANCELLED` | Info | User hủy/sửa tiếp khi `AsyncBRepConvert` đang chạy (`RT-10`) | Hủy bỏ an toàn job mang `generationId` cũ (`GB-SF-NEG-06`). |

### 3.3. Truy Xuất 1:1 Yêu Cầu Kernel (`K-REQ-01..K-REQ-08`) → Function IDs & Golden Benchmarks

| Mã `K-REQ` | Năng lực Kernel Lõi (`research-power-surfacing-workflow-and-kernel-reqs-2026-12-04.md`) | Ánh xạ Function IDs (`INS-SF-*`) | Golden Benchmarks |
|---|---|---|---|
| **`K-REQ-01`** | Cấu trúc `SubDCage`, Catmull-Clark + semi-sharp crease (`0..100%`) + chỉnh topo (`< 16 ms`) | `INS-SF-01/F04`, `INS-SF-02/F01,F03,F04,F05,F06,F07` | `GB-SF-02`, `GB-SF-03`, `GB-SF-04` |
| **`K-REQ-02`** | Xuất Patch & `Sub-D → OCCT B-Rep` (`Direct C²` Packing `-70%`, `EV G¹`, `Boundary`, `4-pole STEP`) | `INS-SF-01/F03`, `INS-SF-04/F02,F03,F04,F06` | `GB-SF-03`, `GB-SF-05`, `GB-SF-09`, `GB-SF-11` |
| **`K-REQ-03`** | `Shrink Wrap` (`L0/L1` inverse limit-surface fit, `Interior RMS <= 0.15 mm`, `Pin/Free-Pull`, hole excl.) | `INS-SF-03/F02`, `INS-SF-02/F08` | `GB-SF-01`, `GB-SF-08`, `GB-SF-12` |
| **`K-REQ-04`** | Auto `Quad Wrap` trên Scan STL (cả open shell, `100%` quad, lọc crease `±1.8 mm`, `< 2.5 s`) | `INS-SF-01/F05`, `INS-SF-01/F06` | `GB-SF-01`, `GB-SF-12` |
| **`K-REQ-05`** | Retopo tương tác (`Quad Draw / Paint Faces / Wrap Around / Relax`) & `Distance` Heatmap trên `ScanBvh` | `INS-SF-02/F02`, `INS-SF-03/F03` | `GB-SF-01`, `GB-SF-02`, `GB-SF-UI-02` |
| **`K-REQ-06`** | `Sub-D Cage Thicken` (offset chống tự cắt, `clampedVertexIndices`, `Soft Bevel/Rounded/Flat`, `Mold Offset`) | `INS-SF-04/F01`, `INS-SF-03/F03` | `GB-SF-05`, `GB-SF-10`, `GB-SF-NEG-01` |
| **`K-REQ-07`** | Hybrid `CAD Boundary Constraints` (`G0 <= 0.05 mm`, `G1 <= 1.0°`, `Delete & Knit`, `SubDFlatPad`, `Fairing Boss`) | `INS-SF-02/F08`, `INS-SF-04/F05` | `GB-SF-05`, `GB-SF-07`, `GB-SF-NEG-02` |
| **`K-REQ-08`** | Tích hợp Build đa nền tảng (`MSVC x64` & `Emscripten 3.1.56 WASM`, `EIGEN_MPL2_ONLY`, `0%` Qt/VTK L1–L2) | `INS-SF-01/F01,F03`, `INS-SF-03/F01`, `INS-SF-04/F02,F06` | `GB-SF-11`, `GB-SF-12`, `GB-SF-UI-01` |

### 3.4. Guardrails Kiến trúc 4 Tầng (`tubecad-architecture-guard`)

- **Đồ thị phụ thuộc phi chu trình (`Path A`):** `TubeCAD.SubDCore` (Layer 1: `0%` OCCT, `0%` Qt, `0%` VTK, thuần C++17 + `Eigen MPL2` + `OpenSubdiv` + `instant-meshes-core` + `TubeCAD.Scan`) → `TubeCAD.SurfaceBRep` (Layer 2: `0%` QtGui/VTK, dùng OCCT 7.9.0) → `TubeCAD.Model` (Layer 2: `PartDocument`, `SubDSurfaceFeature`, `SurfaceTrimFeature`, `SplitPanelsFeature`).
- **Bất biến cứng:** `src/app/MainWindow.cpp == 380` dòng (`0` dòng tăng thêm); `FeatureRegistry::allDefinitions().size() == 17` (dùng `registerSurfaceDefinition`); mọi file `.h/.hpp <= 220` dòng, `.cpp <= 550` dòng; `0` tăng `oversizedFileRatchet` trong `guardrails_baseline.json`; `0` lời gọi `CompBezierSurfacesToBSplineSurface` 3 tham số; WASM delta `.wasm.br <= +350 KiB`.

---

## 4. Master Function Specification Cards — Đầy đủ `25/25` Function IDs (`INS-SF-01/F01 .. INS-SF-04/F07`)

---

### 4.1. Gói `INS-SF-01` — Workspace Shell, Entry Flow, Smart Scan ROI & Auto-Quad Wrap (`6` Function IDs: `F01..F06`)

---

#### `INS-SF-01 / F01` — Ribbon Tab #7 `Surface / Sub-D` (17 Nút 3 Tầng `CommandManagerBarV2`)
- **Disposition:** `ADAPT_INTENTIONAL` | **Command ID & Shortcut:** `ModernDomainTab::SurfaceSubD` (toàn bộ `surf.*`, tìm nhanh qua Command Finder `[S]`) | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.6–16, tr.35–36, tr.83–90, tr.98 (gom nhóm lệnh theo trình tự tuyến tính Tạo/Scan → Chỉnh Sub-D → Đối xứng/Tham chiếu → Fit/Thicken → Convert).
  - **[Học từ CAD khác]:** SOLIDWORKS CommandManager 3-tier bottom-pinned tabs (`INS-SW-09/F01`), Plasticity nguyên tắc tối giản nút (giảm từ >60 lệnh xuống 17 nút Pareto 80/20 giải quyết `PP-10`).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Đặt trên `CommandManagerBarV2` Desktop UI Shell v2.1 (không dùng `FusionRibbonSpecs.h` legacy), đặt `ModernDomainTab::SurfaceSubD = 3` ngay sau `SheetMetal = 2` (giữ nguyên `SheetMetal == 2` cho `SheetMetalUiToolsTest`), bố cục 5 nhóm **17 nút** (`6 Hero + 3 SplitHero + 8 CompactStack`, rộng đúng **`1,026 px <= 1,366 px`**, dư `340 px`, khóa `Q1`), tách riêng Hero #17 **`Fairing Boss`** cho `UC2`, tái dùng `eval.section_3d` (`SF-12`) thay vì nhân đôi nút, cập nhật cả 2 nút con (`m_subDMainBtn` + `m_subDArrowBtn`) khi đổi `Sub-D ▾ ↔ Finish ▾`, và cấm tuyệt đối ký tự `"▾"` trong `spec.label` của `SplitHero` (vì `CommandManagerBarV2.cpp:277` tự nối `"\u25BE"`).
- **Golden Benchmarks:** `GB-SF-UI-01`, `GB-SF-UI-02`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Chuyển Tab):** Người dùng đang ở bất kỳ Domain Tab nào (`Features`, `Sketch`, `Sheet Metal`...), click tab **`Surface / Sub-D`** trên dải đáy `CommandManagerBarV2` (hoặc nhấn `[S]` / `Ctrl+Shift+P` gõ tên bất kỳ lệnh `surf.*` rồi `Enter`).
2. **Bước 2 (Phản hồi Ribbon tức thì):** `CommandManagerBarV2` phát tín hiệu `QAbstractButton::toggled` chuẩn UIA, chuyển `m_toolStack` sang trang `Surface / Sub-D` hiển thị đủ 5 nhóm từ trái sang phải (`Start & Scan` | `Sub-D Model` | `Shape & Guide` | `Fit & Thicken` | `Solid & Panels`) với 17 icon vector SVG riêng biệt; không làm mất đối tượng đang chọn trên Viewport hoặc Sidebar.
3. **Bước 3 (Cập nhật ngữ cảnh Enable/Disable):**
   - Ngoài `SubDEditMode` (`Idle3D`): các nút khởi tạo & B-Rep hậu kỳ sáng (`Sub-D`, `Create ▾`, `Smart Scan ROI`, `Auto-Quad Wrap`, `Trim / Split ▾`, `Fairing Boss`); các nút chỉnh cage nội bộ (`Edit Cage`, `Quad Draw`, `Loop / Knife`, `Bridge / Fill`, `Return Flange`, `Crease Brush`, `Shrink Wrap`, `Thicken Shell`) ở trạng thái dimmed kèm tooltip hướng dẫn *"Vào Sub-D hoặc Double-Click SubD Feature để kích hoạt"*.
   - Khi đang ở trong `SubDEditMode`: nút #1 đổi thành **`Finish ▾`** (icon tick `sf_subd_finish` + nền nhấn teal trên cả `m_subDMainBtn` & `m_subDArrowBtn`), toàn bộ nút nhóm 2–4 sáng và sẵn sàng kích hoạt 1-click; nút `Trim / Split ▾` và `Fairing Boss` (toán tử B-Rep sau Convert) tự dim kèm tooltip *"Nhấn ✓ Finish Sub-D để chuyển sang B-Rep trước khi Trim/Split/Boss"*.
4. **Bước 4 (Mở Flyout `SplitHero`):** Click nửa trên nút `SplitHero` (`Sub-D`, `Create`, `Trim / Split`) chạy ngay lệnh chính; click nửa dưới có ký hiệu `▾` mở `QMenu` lệnh con (`Convert Settings / Keep Open Shell / Cancel`; `Box / Cylinder / Sub-D Loft / Offset Wrap`; `Split Panels / Export STEP`).
5. **Bước 5 (Chuyển đi hoặc Hủy):** Nhấn `Esc` đóng menu flyout nếu đang mở mà không rời tab hay mất selection; bấm `[S]` gõ lệnh khác tự `locateAndFlashCommand(...)` nháy viền định vị trong `1.4 s`.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Chuyển Tab không xóa selection trong `DualZoneSidebarPanel`, `3D Viewport` hay `UniversalMeasure`; click lệnh checkable (`Edit Cage`, `Crease Brush`, `Live Symmetry`...) đồng bộ trạng thái `setActionChecked` 2 chiều với State Machine.
2. **Parameters & Defaults (`parameters_defaults`):** `kDomainTabCount: 6 → 7` (`Features=0 | Sketch=1 | Sheet Metal=2 | Surface / Sub-D=3 | Tube & Weldments=4 | 3D Scan=5 | Evaluate & Export=6`); 17 nút gồm `6 Hero` (`minSize 56×64 px`), `3 SplitHero` (`main 56×40 px + arrow height 22 px`), `8 CompactStack` (`height 19 px`, tối đa 3 nút/cột); tổng bề rộng `1,026 px` ở `1366×768`.
3. **On-Canvas Affordances (`affordances`):** `17` file SVG sắc nét (`FusionSvgRenderer`, `22 px` Hero / `15 px` CompactStack, `0` emoji), phân nhóm rõ bởi `RibbonGroupDivider` (`1 px`, cao `60 px`), màu viền active `#0696D7` (`Photo Booth`) / `#38BDF8` (`Dark Sky`), nút `SplitHero` #1 chuyển màu nhấn teal `#0D9488` (`Photo Booth`) / `#2DD4BF` (`Dark Sky`) trên cả `mainBtn` và `arrowBtn` khi `setSubDModeActive(true)`.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 4 UI Shell thuần; kiểm toán pixel theo hằng số thực tế `CommandManagerBarV2.cpp:50,61,169-184` (`16 + 52 + 256 + 240 + 195 + 127 + 140 = 1,026 px <= 1,366 px`, dư `340 px`); tuân thủ `MainWindow.cpp == 380` dòng qua `SurfaceRibbonSpecs.cpp`.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Desktop-only UI Shell (Web Lite tái dùng 100% kernel L1/L2 WASM qua thanh công cụ nhẹ tối giản); không tạo `QUndoCommand` khi đổi tab; ghi nhớ `m_prevNonSurfaceTab` tương tự `m_prevNonSketchTab`; hỗ trợ UIA `toggled` và Command Finder `[S]` (gồm cả 6 mục Wave 2).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Cấm chứa `"▾"` trong `spec.label` của `SplitHero` (tránh double `"▾ ▾"`); khóa thứ tự tuyến tính 5 cụm trái → phải giảm tải nhận thức cho kỹ sư cơ khí mới (`RT-06`); ngăn rò rỉ tương tác tab/overlay trong `SubDEditMode` (`RT-08`); ở độ rộng tối thiểu `1,024 px` chỉ co nhẹ padding không cắt chữ; giữ pass-through hoàn toàn bộ gõ tiếng Việt IME trong `[S]`.

---

#### `INS-SF-01 / F02` — DualZone Sidebar `SurfaceBodies`, Keep-Out Shield & Header Sub-D Context Pill
- **Disposition:** `ADAPT_INTENTIONAL` | **Command ID & Shortcut:** `DualZoneSidebarPanel::EntityFolder::SurfaceBodies` (`4`) + `ModernHeaderBar::setSubDContext` + Filter `:surf`, `:keepout`, `:clamped` | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.32, tr.59, tr.94–96 (quản lý nhóm vùng chọn `Selection Set Manager` / ranh giới `Boundary` và đối tượng tham chiếu Scan trong cây tài liệu).
  - **[Học từ CAD khác]:** SOLIDWORKS `Surface Bodies (N)` folder tách bạch khỏi `Solid Bodies`, Fusion 360 Browser visibility/isolation toggles.
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Mở rộng `DualZoneSidebarPanel` (`kFolderCount: 4 → 5`, `columnCount: 3 → 4` thêm cột `kColEntityKeepOut = 3`, `kKeepOutRole = Qt::UserRole + 6`, signal `entityKeepOutToggled`) thêm ngăn **`SurfaceBodies = 4`** hiển thị các `BodyKind::SurfaceShell` trước `Thicken`, thêm biểu tượng **Keep-Out Shield** 1-click cạnh icon Mắt/Khóa trên các dòng thuộc `Scans`, `SolidBodies`, `TubeCutList` (cho `UC2/UC3`), và thêm **`Sub-D Context Pill`** (`Editing SubD1 · 512 Quads`) trên `ModernHeaderBar` theo đúng mẫu `setSketchContext(...)`.
- **Golden Benchmarks:** `GB-SF-UI-01`, `GB-SF-11`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Quan sát cây lịch sử Zone A):** Sau khi tạo `SubDSurfaceFeature`, `SurfaceTrimFeature`, `SplitPanelsFeature` hoặc `Up-to-Fairing Boss`, Zone A (`Feature History`) liệt kê các feature theo thứ tự tham số kèm huy hiệu số học (vd `512q · t=2.5 mm`, `3 Panels · 4 mm`, `OuterSkin Safe`) và lồng các Sketch 2D phụ thuộc làm node con.
2. **Bước 2 (Quản lý Thân mặt hở & Thân đặc ở Zone B):** Zone B (`ENTITIES & CUT-LIST`) hiển thị đủ 5 accordion folder: `Scans`, `SolidBodies`, `SheetMetalBodies`, `TubeCutList`, và **`SurfaceBodies`**. Nếu `SubDSurfaceFeature` đang ở chế độ `Keep Open Shell` (chưa `Thicken`), thân mặt xuất hiện trong `SurfaceBodies` kèm badge `Open Shell · 420f`; sau khi `Thicken` thành Solid kín sẽ chuyển sang `SolidBodies` kèm thể tích `cm³`.
3. **Bước 3 (Bật/Tắt Keep-Out Shield 1-click):** Rê chuột lên bất kỳ mục nào trong `Scans` (scan khung xe/thân xe zin), `SolidBodies` (cục máy/phuộc), hoặc `TubeCutList` (khung ống), click biểu tượng **Khiên (Keep-Out Shield)** ở cột phải dòng đó → icon chuyển màu hổ phách-đỏ sáng, thực thể lập tức được nạp vào `Unified Keep-Out BVH` (`< 5 ms`) và viền nhẹ báo trạng thái vật cản.
4. **Bước 4 (Theo dõi Context Pill trên Header khi đang chỉnh Sub-D):** Khi vào `SubDEditMode`, `ModernHeaderBar` bật pill màu teal **`Editing SubD1 · 512 Quads`** (cập nhật live khi `Insert Loop` / `Subdivide` / `Delete` thay đổi số quad); nếu có đỉnh `clamped` hoặc vi phạm Keep-Out, `DFM Pill` đáy Zone B cập nhật tức thì (vd `DFM: 2 Clamped` / `Keep-Out: -3.2 mm`).
5. **Bước 5 (Lọc nhanh & Menu ngữ cảnh RMB):** Gõ `:surf`, `:keepout`, `:clamped` hoặc tên tấm (`Panel_02`) vào ô filter trên đầu Sidebar để lọc tức thì; Double-Click `SubDSurfaceFeature` trên Zone A để Rollback trực quan về `k-1` và mở `SubDEditMode`; RMB chọn `Edit Sub-D`, `Suppress`, `Rollback to Here`, `Re-attach Reference` (khi có `WARN_MISSING_TOPOREF`), hoặc `Export STEP`.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Chọn node trên Zone A/Zone B đồng bộ highlight 3D Viewport, Selection Breadcrumb và bảng `panelUid`; chọn `SurfaceShell` trên Viewport sáng đúng dòng trong `SurfaceBodies`; bật/tắt Keep-Out Shield trên Sidebar đồng bộ tức thì vào Card `Keep-Out Guard` (`INS-SF-03/F01`).
2. **Parameters & Defaults (`parameters_defaults`):** `kFolderCount = 5` (`Scans = 0`, `SolidBodies = 1`, `SheetMetalBodies = 2`, `TubeCutList = 3`, `SurfaceBodies = 4`); `SurfaceBodies` tự mở khi `entityCount(SurfaceBodies) > 0` và thu gọn khi `== 0`; hỗ trợ filter prefix `:surf`, `:keepout`, `:clamped`, `:panel`.
3. **On-Canvas Affordances (`affordances`):** Icon Khiên Keep-Out màu xám nhạt (OFF) → cam/đỏ `#F59E0B/#EF4444` (ON); `ModernHeaderBar` Sub-D Pill nền teal nhạt `#CCFBF1` chữ `#0F766E` (`Photo Booth`) / nền `#134E4A` chữ `#5EEAD4` (`Dark Sky`); badge `WARN_MISSING_TOPOREF` màu hổ phách không làm vỡ hàng.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 4 đọc trạng thái từ `BodyRegistry` (`BodyKind::SurfaceShell` vs `Solid`), `KeepOutClearanceEngine` và `SubDSurfaceFeature::cageStats()`; cập nhật số liệu O(1) theo sự kiện, không trigger recompute B-Rep khi chỉ đổi hiển thị/filter.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Trạng thái `keepOutEnabled` của từng thực thể lưu bền vững trong `.tcproj v3` (`KeepOutRefs`, đọc thống nhất cả Desktop và Web Lite WASM); bật/tắt Keep-Out Shield ghi 1 bước `QUndoCommand` nhẹ; tương thích hoàn toàn với `Rollback Bar` hổ phách (giao diện Sidebar thuộc Desktop Shell, Web Lite hiển thị danh sách tương đương).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Cấm tự đánh dấu Keep-Out Shield lên chính `SubDSurfaceFeature` đang chỉnh sửa (khóa ẩn icon Khiên trên body con của feature đang mở); đa thân `Split Panels` hiển thị từng tấm độc lập với `panelUid` bền vững (`RT-05`, `WARN_MISSING_TOPOREF`); tên dài tự elide mượt ở `1366×768` không che icon Mắt/Khóa/Khiên.

---

#### `INS-SF-01 / F03` — `Sub-D / Finish / Cancel` Session Lifecycle & `Convert Settings`
- **Disposition:** `UPGRADE` (`UP-SF-08`) | **Command ID & Shortcut:** `surf.new_or_finish` (Sub: `surf.convert_settings`, `surf.keep_open_shell`, `surf.cancel_subd`) | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.14–16, tr.90 (`Accept/Cancel/Undo/Redo`, `Convert` với 3 chế độ `Normal` Face Packing vs `1-to-1 NURBS`, `Subdivision Levels`, `Show Ref. Mesh On Conversion` tr.99).
  - **[Học từ CAD khác]:** Fusion 360 `Finish Form` modal boundary (tách rõ lịch sử nặn tự do với lịch sử tham số), SOLIDWORKS `Exit Sketch` Hero #1 toggle button.
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Nút `SplitHero` #1 tự động chuyển cả icon `m_subDMainBtn` lẫn text `m_subDArrowBtn` giữa **`Sub-D ▾`** ↔ **`Finish ▾`** (`setSubDModeActive`), bỏ chế độ `1-to-1 Planar` thừa (`SF-08`, thay bằng `SubDFastTessellator < 4 ms`), bỏ `Command History Player` (`SF-14`, thay bằng Local Cage Undo + Parametric Timeline), mặc định **`Normal` Direct $C^2$ Packing (`iso = 2`, `Bfr G¹` + 4-pole Bézier)** giảm `-65%..-72%` face, và hỗ trợ **`Keep Open Shell`** xuất `BodyKind::SurfaceShell` trực tiếp cho `UC3` (`Overbuild & Trim` / `Split Panels`).
- **Golden Benchmarks:** `GB-SF-03`, `GB-SF-11`, `GB-SF-12`, `GB-SF-NEG-06`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Vào phiên `SubDEditMode`):** Ở trạng thái `Idle3D`, click nửa trên nút **`Sub-D`** (hoặc Double-Click một `SubDSurfaceFeature` đã có trên Timeline Zone A). Nếu sửa feature thứ `k`, hệ thống Rollback trực quan về `k - 1` (làm mờ feature `k+1..N`).
2. **Bước 2 (Khởi tạo ngữ cảnh an toàn):** Hệ thống tự động tắt `Instant3D` và `SheetMetalFoldSimBar`, kích hoạt `SurfaceSubDEventFilter` (LIFO), hiển thị `SurfaceInspectionStrip` đáy viewport, bật `ModernHeaderBar` Sub-D Pill, đổi nút #1 thành **`✓ Finish`** và mở phiên Local Cage Undo riêng (nhấn `Ctrl+Z` chỉ hoàn tác từng nét nặn trong phiên).
3. **Bước 3 (Tùy chỉnh `Convert Settings` nếu cần):** Click mũi tên `▾` dưới nút #1 → chọn **`Convert Settings`** mở popover gọn chỉnh: `Packing Mode` (`Normal Direct C²` mặc định | `1-to-1 NURBS`), `Isolation Level` (`iso = 2` mặc định | `iso = 3` High Precision), `Bfr G¹ Refine` (`ON`), `Keep Open Shell` (`OFF` nếu đã Thicken / `ON` nếu giữ Master Shell cho `UC3`), `Show Ref. Scan After Convert` (`ON`).
4. **Bước 4 (Kết thúc & Chuyển đổi B-Rep):**
   - Click **`✓ Finish`** → chạy nhanh kiểm tra topology (`SubDCage::validate` + self-intersection BVH); nếu sạch, đẩy bản sao Copy-on-Write vào **`AsyncBRepConvert`** (`INS-SF-04/F02`), sau đó commit đúng **1 Atomic `QUndoCommand`** vào tài liệu và tự động recompute các feature `k+1..N`.
   - Hoặc mở `▾` → chọn **`✕ Cancel Sub-D`**: nếu đã có thay đổi chưa lưu, hiện hộp xác nhận *"Hủy bỏ toàn bộ thay đổi trong phiên Sub-D hiện tại?"* (`Discard` / `Continue Editing`) để chống mất dữ liệu nhầm; xác nhận `Discard` trả sạch về trạng thái trước khi mở phiên.
5. **Bước 5 (An toàn phím `Esc`):** Trong `SubDEditMode`, nhấn `Esc` nhiều lần **tuyệt đối không** đóng phiên `SubDEditMode` (chỉ thoát qua `✓ Finish` hoặc `✕ Cancel Sub-D`).

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Double-Click `SubDSurfaceFeature` tự điền ngữ cảnh edit feature đó; khi tạo mới mà chưa có cage nào, tự động sáng gợi ý nhóm `Create ▾` / `Smart Scan ROI` / `Auto-Quad Wrap` trên Ribbon; khi `✓ Finish` xong tự chọn lại feature mới trong Tree.
2. **Parameters & Defaults (`parameters_defaults`):** `packingMode = Normal` (`Normal` | `OneToOne`), `maxIsolationLevel = 2` (`2` | `3`), `enableBfrG1Refinement = true`, `targetEvG1Deg = 0.5°`, `sewingToleranceMm = 1e-3 mm`, `keepOpenShell = false` (tự bật `true` nếu cage hở và chưa bật `Thicken`), `showRefScanAfterConvert = true`.
3. **On-Canvas Affordances (`affordances`):** Nút `SplitHero` #1 chuyển màu nhấn teal `#0D9488` chữ trắng (`Photo Booth`) / `#2DD4BF` chữ `#042F2E` (`Dark Sky`) trên cả `mainBtn` (icon tick `sf_subd_finish`) lẫn `arrowBtn` (`Finish ▾`); khi `AsyncBRepConvert` đang chạy, hiển thị thanh tiến trình không chặn camera kèm nút `Cancel` ngay tại Header Pill.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Gọi `SubDCage::validate()` + kiểm self-intersection trước khi đẩy sang `OcctPatchBridge::convert(...)`; Direct $C^2$ Packing giảm `62–72%` số face (đã đo trên `PG1`: `3,080` faces `-70.15%`, `maxDev = 0.0106 mm`, `meanEvG1 = 0.139°`); WASM Web Lite tự khóa `maxIsolationLevel = 2` và cảnh báo nếu `quadCount > 500`.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Tách rạch ròi 2 tầng Undo: **Local Cage Undo Stack** (hoàn tác tức thì `< 5 ms` trong `SubDEditMode`, giới hạn 100 bước) và **Document `QUndoCommand`** (1 giao dịch nguyên tử duy nhất khi `✓ Finish` xong); cấu hình `ConvertSettings` lưu bền vững trong `SubDSurfaceFeature` của `.tcproj v3` và ánh xạ 1:1 sang `TubeScript` `subd_convert(...)` chạy đồng nhất trên Desktop & Web Lite WASM (`GB-SF-12`).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Cố bấm `✓ Finish` khi cage rỗng → thông báo nhẹ không tạo feature mồ côi; `Esc` nhiều lần không thoát ngầm `SubDEditMode` bảo vệ kỹ sư mới (`RT-06`); cage bị tự cắt → chặn cứng `ERR_SUBD_SELF_INTERSECT` (`RT-01`); bấm `Cancel` giữa lúc convert nền → hủy sạch qua `generationId++` với mã `INFO_CONVERT_CANCELLED` (`RT-10`, `GB-SF-NEG-06`).

---

#### `INS-SF-01 / F04` — `Create Primitives` (`Plane Sheet / Box / Cylinder / Sub-D Loft / Offset Wrap +12 mm`)
- **Disposition:** `UPGRADE` (`UP-SF-09`) | **Command ID & Shortcut:** `surf.create_prim` (Main: `surf.create_plane`; Sub: `surf.create_box`, `surf.create_cyl`, `surf.create_loft`, `surf.create_offset_wrap`) | **Use-Case:** `UC2`, `UC3` (và `UC1` khi dựng tay)
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.6–10 (`Plane`, `Box`, `Cylinder`, `Create from Sketch / Loft` với tùy chọn chia số phân đoạn `nx, ny, nz`).
  - **[Học từ CAD khác]:** Fusion Form `Plane / Box / Cylinder / Loft`, Rhino SubD `Loft`.
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Bổ sung **`Offset Wrap +12 mm`** (nâng cấp `UP-SF-09` độc quyền cho `UC2/UC3`): lấy toàn bộ nhóm vật cản Keep-Out đang bật (khung ống + cục máy + phuộc hoặc thân xe zin), dựng tức thì một vỏ Sub-D bọc ngoài cách đều `+12.0 mm` (chỉnh được `5..50 mm`) theo hướng nhìn hoặc bao lồi làm mịn, giúp kỹ sư có ngay phom dàn áo/body shell ôm sát khung chỉ sau 3 click thay vì nặn từng tấm từ hộp vuông.
- **Golden Benchmarks:** `GB-SF-06`, `GB-SF-09`, `GB-SF-12`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Kích hoạt lệnh):** Click nửa trên nút **`Create`** (mở ngay **`Plane Sheet`**) hoặc click mũi tên `▾` chọn `Box`, `Cylinder`, `Sub-D Loft`, hay **`Offset Wrap +12 mm`**. (Nếu đang ở `Idle3D`, hệ thống tự đưa vào `SubDCreatePreview` rồi chuyển thẳng vào `SubDEditMode` khi Apply.)
2. **Bước 2 (Chọn tham chiếu đầu vào theo chế độ):**
   - `Plane / Box / Cylinder`: Click chọn mặt phẳng đặt (`XY / YZ / ZX / DatumPlane / FitPlane STL`) hoặc giữ mặc định tại gốc tọa độ/tâm vùng scan; kéo mũi tên kích thước trên 3D hoặc nhập số `mm` & số ô chia `nx × ny` trong Floating Card.
   - `Sub-D Loft`: Click lần lượt `>= 2` Sketch 2D/3D (kín hoặc hở đồng loại) trên Viewport/Tree theo thứ tự nối; hệ thống hiển thị mũi tên hướng khớp điểm đầu (click mũi tên để đảo chiều chống xoắn) và chỉnh `Cross-Section Spans` + `Length Spans`.
   - `Offset Wrap +12 mm`: Tự động nạp toàn bộ thực thể đang bật **Keep-Out Shield** (hoặc cho phép click chọn thêm `ScanMesh / TubeBody / SolidBody`), chọn vùng phủ (`Full Wrap` / `Half-Symmetry Side` / `Top Shell`), nhập `Offset Clearance` (mặc định `+12.0 mm`) và `Target Quads` (mặc định `120` quads).
3. **Bước 3 (Xem trước sống `< 16 ms`):** Viewport hiển thị đồng thời lưới Control Cage (nét mảnh xanh cyan) và mặt giới hạn Smooth bán trong suốt; riêng `Offset Wrap` vẽ thêm nhãn khoảng hở tối thiểu `MinClr = +12.0 mm` so với Keep-Out BVH.
4. **Bước 4 (Xác nhận hoặc Hủy):** Nhấn `Enter` hoặc click **`✓ Apply`** → chốt cage khởi tạo, tự chuyển sang trạng thái `SubDEditIdle` (kích hoạt sẵn `Edit Cage`) để nặn tiếp ngay; nhấn `Esc` hoặc `Cancel` hủy sạch preview không để lại feature mồ côi.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Pre-select `>= 2` Sketch rồi bấm `Sub-D Loft` tự điền đầy đủ Selection Chips; Pre-select các thực thể Keep-Out rồi bấm `Offset Wrap` nạp ngay danh sách vật cản; cho phép đổi thứ tự Sketch bằng nút `↑/↓` trong Card `Loft`.
2. **Parameters & Defaults (`parameters_defaults`):**
   - `Plane Sheet`: `sx = 200.0 mm`, `sy = 120.0 mm` (`[5, 5000]`), `nx = 6`, `ny = 4` (`[1, 40]`).
   - `Box`: `sx = sy = sz = 100.0 mm` (`[5, 5000]`), `nx = ny = nz = 2` (`[1, 20]`).
   - `Cylinder`: `radius = 50.0 mm`, `height = 120.0 mm`, `radialSegs = 8` (`[4, 48]`), `heightSegs = 4` (`[1, 32]`), `capped = false`.
   - `Sub-D Loft`: `profiles >= 2`, `uSpans = 12` (`[4, 64]`), `vSpansPerSeg = 2` (`[1, 16]`), `closedLoop = false`, `alignSeams = true`.
   - `Offset Wrap`: `offsetMm = 12.0 mm` (`[2.0, 80.0]`), `targetQuads = 120` (`[24, 600]`), `coverage = HalfSymmetry | FullWrap | TopHood`, `useIcpSymmetry = true`.
3. **On-Canvas Affordances (`affordances`):** Lồng Control Cage bán trong suốt (`#0EA5E9` Light / `#38BDF8` Dark), mũi tên kéo kích thước trực tiếp màu vàng hổ phách có ô số `mm`, riêng `Loft` hiển thị đường nối seam màu xanh lá để phát hiện xoắn tức thì.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `SubDCage::makePlaneGrid / makeBox / makeCylinder` + `SubDPrimitivesExt` (`buildLoft`, `buildOffsetWrap` dùng vỏ bao làm mịn + đẩy pháp tuyến qua `KeepOutClearanceEngine` BVH); đảm bảo sau tạo `SubDCage::validate() == true`, `quadRatio == 100%`, `nonManifold == 0`, pháp tuyến hướng nhất quán ra ngoài; thời gian dựng `< 300 ms` (`Offset Wrap`) và `< 4 ms` (Primitives chuẩn).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Tạo mới `SubDSurfaceFeature` (hoặc chèn thêm thành phần vào cage đang mở trong `SubDEditMode`), lưu recipe khởi tạo vào `.tcproj v3`, hỗ trợ `QUndoCommand` nguyên tử và đồng bộ `TubeScript` (`subd_plane`, `subd_box`, `subd_cyl`, `subd_loft`, `subd_offset_wrap`) trên cả Desktop & WASM.
6. **Edge-Cases & Failure Modes (`edge_cases`):** `Sub-D Loft` chọn `< 2` Sketch hoặc trộn 1 Sketch kín + 1 Sketch hở → chặn với mã `ERR_LOFT_OPEN_OR_MISMATCH` chỉ rõ tên Sketch lỗi; `Offset Wrap` khi chưa có vật cản Keep-Out nào được chọn → hiển thị banner nhắc chọn vật cản hoặc click Khiên trên Sidebar, không sinh cage rỗng; từ chối mọi kích thước `<= 0` hoặc `NaN/Inf`.

---

#### `INS-SF-01 / F05` — `Smart Scan ROI` (`Box / Lasso / Plane Cut / Curved Wand` + `Fill Pinholes` vs `Keep Holes`)
- **Disposition:** `UPGRADE` (`UP-SF-01`) | **Command ID & Shortcut:** `surf.smart_roi` | **Use-Case:** `UC1`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.87, tr.91–102 (`Import Reference Mesh`, `Remove Isolated/Unwanted Geometry`, `Selection Sets`, `Edit Reference Mesh`, `Select by Element`, `Mesh Orientation`, `Push Back`).
  - **[Học từ CAD khác]:** Geomagic Design X `Poly-Lasso` & `Smart Region` trên lưới scan lớn (giải quyết triệt để nỗi đau `PP-02` treo viewport với scan 5–10M tam giác & `PP-05`).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Vận hành **zero-copy** trực tiếp trên `ImmutableRawMesh + ScanBvh` (`7.33M` tris, raycast `0.005 ms`, không phá lưới gốc — `SF-34b EXCLUDE` tr.103–105), bổ sung **`Curved Surface Flood` (`Curved Wand`, `planarityTol = ∞`)** khắc phục giới hạn mặt phẳng `planarityTolMm = 1.5 mm` của `MagicWandOptions` cũ (`ScanRegionGrowing.h:72`), và tách rành mạch **`Fill Pinholes (<= 30 edges)`** (tự vá lỗ kim nhiễu scan) với **`Keep Selected Holes`** (khóa vành lỗ bắt ốc thật `interiorHoleRimPoints` chống tụt khi `Shrink Wrap`, `RT-03`).
- **Golden Benchmarks:** `GB-SF-01`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Kích hoạt):** Trong `Idle3D` (hoặc trước khi `Auto-Quad Wrap`), click **`Smart Scan ROI`** trên nhóm `Start & Scan`. Nếu dự án có nhiều scan, chọn lưới scan mục tiêu ở đầu Floating Card.
2. **Bước 2 (Chọn công cụ khoanh vùng):** Chọn 1 trong 4 chế độ trên segmented bar của Card:
   - **`Box`**: Kéo 6 mặt hộp cắt 3D bao quanh ốp xe / mảng thân xe cần trích xuất.
   - **`Lasso` (Mặc định khuyến nghị cho `UC1`)**: Nhấn giữ `LMB` vẽ vòng tự do trên màn hình (`Shift` = cộng thêm vùng, `Alt` = trừ bớt vùng); hệ thống lọc chống xuyên thấu mặt sau (`AntiBleedCamera` mặc định ON).
   - **`Plane Cut`**: Chọn `DatumPlane` hoặc `Live Slice` để cắt sạch một phía.
   - **`Curved Wand`**: Click 1 điểm mầm (`Seed`) trên mặt ốp cong → vùng chọn tự loang theo góc bước cạnh `stepAngleDeg` (mặc định `18°`, `planarityTol = ∞`) và dừng đúng tại đường gân sắc hoặc mép biên!
3. **Bước 3 (Phân loại Lỗ Scan & Dọn Nhiễu — Chống `RT-03`):**
   - Nhấn **`Analyze Holes & Clean`** (hoặc tự động chạy sau khi nhả chuột, `< 0.7 s`): `ScanRoiMeshCleaner` tự tách mảnh nhiễu rời, tách đỉnh kẹp `pinch`, vá tự động các lỗ kim `<= 30` cạnh (`Fill Pinholes`), và khoanh viền **màu cam** quanh tất cả các vòng lỗ lớn hơn (vd lỗ bắt ốc `Ø8–Ø30 mm`).
   - Click trực tiếp lên bất kỳ vòng lỗ màu cam nào trên Viewport để chuyển đổi trạng thái **`Keep Hole` (khóa cam — giữ nguyên lỗ thật, loại trừ lực hút Shrink Wrap)** ↔ **`Bridge / Fill` (xanh lá — cho phép mặt phủ kín qua)**.
4. **Bước 4 (Xác nhận hoặc Đi thẳng sang `Auto-Quad Wrap`):**
   - Nhấn `Enter` hoặc click **`✓ Apply ROI`** để lưu `CleanTriMesh` + `interiorHoleRimPoints` làm `Active Scan ROI`; hoặc click nút **`Apply & Auto-Quad →`** ở chân Card để nhảy thẳng sang `INS-SF-01/F06` trong 1 bước.
   - Nhấn `Esc` xóa nét Lasso đang vẽ (nấc 1) hoặc hủy thoát Card về `Idle3D` (nấc 2) mà không chạm vào `ImmutableRawMesh`.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Chọn trực tiếp tam giác trên `ScanMeshTriangle (T5)` (khóa B-Rep/Datum để không bấm nhầm); cập nhật mục con `ROI_1 (64,162 tris · 3 Kept Holes)` dưới node `Scans` trên Sidebar.
2. **Parameters & Defaults (`parameters_defaults`):** `mode = Lasso` (`Box | Lasso | PlaneCut | CurvedWand`), `curvedWandStepAngleDeg = 18.0°` (`[5°, 45°]`), `antiBleedFrontOnly = true`, `isolateLargestComponent = true` (hoặc `useSeedPoint = true` khi dùng `CurvedWand`), `weldTolMm = 1e-4 mm`, `fillPinholes = true`, `maxPinholeBoundaryEdges = 30` (`[3, 120]`), `smoothBoundaryIterations = 2`, `smoothBoundaryLambda = 0.35`, `sharpCreaseAngleDeg = 35.0°`.
3. **On-Canvas Affordances (`affordances`):** Vùng scan chọn tô màu xanh ngọc bán trong suốt `#0D9488` (`Photo Booth`) / `#2DD4BF` (`Dark Sky`, `alpha 0.35`), vùng ngoài ROI mờ xám (`alpha 0.18`), vòng lỗ `Keep Selected Holes` kẻ viền cam đậm `#EA580C` (`Photo Booth`) / `#FB923C` (`Dark Sky`, `2.5 px`) có nhãn đường kính tương đương (`Ø14.2 mm`), lỗ kim đã vá nháy xanh lá nhẹ; tự hiển thị badge `INFO_SCAN_LOD_ACTIVE` nếu scan gốc `> 2M` tam giác.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `ScanSmartRoiOps` + `ScanRoiMeshCleaner::cropAndClean(...)` trên `ImmutableRawMesh + ScanBvh` (đã đo trên `PG1_aligned.stl` `7.33M` tris: `64,162` tris sạch trong `689 ms`, `nonManifoldEdgesAfter == 0`, `pinchVerticesAfter == 0`); `CurvedSurfaceFlood` dùng BFS kề tam giác với điều kiện $\arccos(\hat{\mathbf{n}}_a \cdot \hat{\mathbf{n}}_b) \le \theta_{\text{step}}$ và `planarityTol = ∞`.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Lưu gọn `RoiSpec` (hình học vùng chọn + `keepHoleLoopIds` + tham số clean) trong `.tcproj v3` (không nhúng lại lưới 7M tam giác); hỗ trợ chỉnh lại ROI không phá hủy, 1 `QUndoCommand` và ánh xạ sang `TubeScript` `scan_smart_roi(...)` biên dịch sạch cả Desktop & Web Lite WASM (`ScanRoiMeshCleaner` đã kiểm chứng `4.6 ms` trên WASM).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Vùng chọn rỗng `0` tam giác hoặc toàn tam giác suy biến → chặn với `ERR_ROI_EMPTY_OR_DEGENERATE`; lưới scan `10M` tam giác không copy toàn mesh (`RT-07`, `INFO_SCAN_LOD_ACTIVE`); nhiều mảnh rời trong 1 hộp cắt → tự chọn mảnh chứa điểm Seed hoặc mảnh lớn nhất, hiển thị số mảnh nhiễu đã loại bỏ; phát mã `INFO_HOLES_PRESERVED` kèm số lỗ được giữ (`RT-03`).

---

#### `INS-SF-01 / F06` — Guided `Auto-Quad Wrap` (`100%` Quad, Multi-Scale Crease Filter `±1.8 mm`, Scale Calibration)
- **Disposition:** `UPGRADE` (`UP-SF-02`) | **Command ID & Shortcut:** `surf.auto_quad_wrap` | **Use-Case:** `UC1`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.108 (`Quad Wrap`: tự động bọc lưới quad trên scan tham chiếu, giữ cạnh sắc, hoạt động trên cả mặt hở và khối kín) + cải tiến PS RE v6+.
  - **[Học từ CAD khác]:** Rhino 8 `QuadRemesh` (thanh trượt `Target Quad Count`, đối xứng theo mặt phẳng hướng dẫn, giải quyết triệt để nỗi đau `PP-03` Auto-First, Edit-Second).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Tích hợp **`InstantMeshesAdapter`** nội tại (BSD, in-process, chạy cả Desktop `oneTBB` lẫn Web Lite WASM) kết hợp 2 cải tiến đã đo thực nghiệm trên `PG1_aligned.stl`: **(1)** lọc góc nhị diện đa tỷ lệ trực tiếp trên lưới scan gốc tại `±1.4..1.8 mm` + cắt nhánh cụt/mẩu `< 3` cạnh (giảm crease giả `88 → 7` trên ROI A và `53 → 0` trên ROI B), và **(2)** hiệu chuẩn `scale` 1 nhịp tái sử dụng `MultiResolutionHierarchy` khi mật độ rơi `< 70% targetFaces` (giữ `506/520` quads trong `1.66 s`).
- **Golden Benchmarks:** `GB-SF-01`, `GB-SF-12`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Kích hoạt):** Click **`Auto-Quad Wrap`** trên nhóm `Start & Scan` (hoặc bấm `Apply & Auto-Quad →` từ Card `Smart Scan ROI`). Nếu chưa có ROI, hệ thống gợi ý dùng toàn bộ scan nhỏ (`< 300k` tris) hoặc mở ngay `Smart Scan ROI`.
2. **Bước 2 (Chỉnh thông số & Chạy Preview `< 1.7 s`):** Trên Floating Card `Auto-Quad Wrap`:
   - Kéo thanh trượt **`Target Quads`** (`100..1,200`, mặc định `500` cho Desktop, tự ghim cảnh báo `<= 500` cho WASM Web Lite).
   - Chỉnh **`Crease Sensitivity`** (`20°..60°`, mặc định `35°`) và checkbox **`Multi-Scale Scan Crease Filter (±1.8 mm)`** (mặc định `ON`).
   - Bật/tắt **`Link Symmetry Plane (ICP)`** nếu ốp/thân xe đối xứng để ép trường hướng vuông góc mặt đối xứng.
   - Bật/tắt **`Auto-Run L0 Shrink Wrap After Apply`** (mặc định `ON` cho `UC1`).
3. **Bước 3 (Kiểm tra Preview & Thống kê Live):** Trong `0.8–1.7 s` (spinner gọn trên Card, có nút `Cancel`), Viewport phủ lưới Quad mới lên trên scan với **`Reference Mesh Push Back`** tự động (không Z-fighting); đường gân crease phát hiện được tô màu đỏ đậm; Card báo live: `511 Quads · 100% Pure Quad · 7 Creases · 0 Non-Manifold · 0.93 s`.
4. **Bước 4 (Xác nhận hoặc Quay lại ROI):** Nhấn `Enter` hoặc click **`✓ Apply`** → nạp `SubDCage` vào `SubDSurfaceFeature`, tự động chuyển thẳng sang trạng thái **`SubDEditIdle`** (kích hoạt `Edit Cage`) để tinh chỉnh tiếp; nhấn `Esc` quay về `ScanRoiPick` (hoặc `Idle3D`) không lưu rác.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Tự liên kết với `Active Scan ROI` hiện hành; hiển thị chip tên ROI nguồn (`PG1_ROI_A · 64,162 tris`) và tùy chọn đổi ROI; khi Apply tạo/cập nhật `SubDSurfaceFeature` trên Timeline.
2. **Parameters & Defaults (`parameters_defaults`):** `targetFaces = 500` (`[100, 1200]`, Web Lite cap `<= 500`), `creaseAngleDeg = 35.0°` (`[20.0°, 60.0°]`, `< 0` tắt crease), `pureQuad = true`, `alignToBoundaries = true`, `deterministic = true`, `minCreaseChainEdges = 3`, `pruneShortCreaseSpurs = true`, `fillSmallExtractedHoles = true`, `maxInternalHoleEdges = 8`, `smoothIterations = 0` (nhường reprojection cho `ShrinkWrapSolver`), `linkSymmetryIcp = false` (tự gợi ý `true` nếu có ICP plane).
3. **On-Canvas Affordances (`affordances`):** Lưới quad phủ màu xanh cyan đậm `#0284C7` (`Photo Booth`) / `#38BDF8` (`Dark Sky`) bán trong suốt trên nền scan đẩy lùi độ sâu (`PushBack`); cạnh crease thật tô đỏ `#DC2626` (`Photo Booth`) / `#F87171` (`Dark Sky`, `2.5 px`); vòng lỗ `Keep Selected Holes` giữ nổi cam để xác nhận không bị lấp nhầm; thanh trạng thái trên Card báo tỷ lệ Quad & thời gian chạy.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `InstantMeshesAdapter::remesh(...)` (`pure_quad = true`, nội bộ chia `targetFaces / 4` → `100%` quad), lọc góc nhị diện đa tỷ lệ tại `±1.4..1.8 mm` ở 3 trạm `t = 0.25, 0.50, 0.75`, hậu xử lý tách pinch + gộp doublet + vá lỗ nhỏ nội bộ, và 1-step scale calibration (`scale * sqrt(F / targetFaces)` khi `F < 0.70 * targetFaces`). Ngưỡng: `quadRatio == 100%`, `nonManifold == 0`, `pinch == 0`, `doublets == 0`, thời gian `< 2.5 s` (thực đo `PG1`: `0.93–1.66 s`).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Lưu `QuadRecipe` (mọi tham số + `deterministic = true` đảm bảo tái lập 100%) trong `.tcproj v3`; tạo 1 `QUndoCommand` khi Apply; chạy đồng nhất qua `TubeScript` `auto_quad_wrap(...)` trên Desktop (`oneTBB`) và Web Lite WASM (`tbb_wasm_shim.h`, `0` thread).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Đầu vào ROI rỗng → chặn với `ERR_ROI_EMPTY_OR_DEGENERATE`; đóng vai trò lối vào mặc định **Auto-First** chống ngợp cho kỹ sư cơ khí lần đầu dùng Sub-D (`RT-06`); bề mặt có nhiều lỗ lớn làm thiếu mật độ → tự kích hoạt 1-step scale calibration thay vì xuất vỏ quá thô; trên lưới bo trơn `R >= 12 mm` nhiều gai nhiễu scan → bộ lọc `±1.8 mm` khử crease giả (`GB-SF-01`); nút `Cancel` hủy sạch worker không rò bộ nhớ.

---

### 4.2. Gói `INS-SF-02` — Sub-D Modeling, Topology Ops, Crease, Symmetry & Hybrid Pin/CAD Match (`8` Function IDs: `F01..F08`)

---

#### `INS-SF-02 / F01` — `Edit Cage` & `SubDTriadGizmo` (`4/5/6/7`, `Normal/World/Slide [W]`, `mm` Input, `[A]` Additive, `[Shift]` Relax, `[G]` Magnet)
- **Disposition:** `UPGRADE` (`UP-SF-03`) | **Command ID & Shortcut:** `surf.edit_cage` | Shortcuts: `4` (Any), `5` (Vertex), `6` (Edge), `7` (Face), `W` (Normal/World/Slide), `A` (hold Additive), `Shift` (hold Paint Relax), `G` (Snap Magnet), `Alt+Wheel` (SoftSel radius), `0..9/-/.` (nhập `mm` trực tiếp) | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.12–13, tr.17–22, tr.24–27, tr.29–30, tr.37, tr.77 (`Select Any/V/E/F`, Double-Click Loop/Ring, `By Element / By Angle / Partial Loop`, `Soft Selection`, `Transform Triad` Move/Rotate/Scale, giữ phím **`A` Additive Mode** tr.24 kéo = Extrude / click cạnh = Insert Loop, `Constrained Move` trượt cạnh).
  - **[Học từ CAD khác]:** Fusion Form `Edit Form` (1 công cụ đa năng không cần đổi tool), Plasticity Direct UX (phím tắt thống nhất, phản hồi nhanh), Maya Quad Draw (`Shift` Paint Relax).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Hợp nhất toàn bộ chọn & biến đổi vào 1 chế độ mặc định của `SubDEditMode` nhưng **cấm** dùng `Alt+Drag` (tránh đụng `Alt+LMB`) và **cấm** dùng `1/2/3` đổi Box/Smooth (giữ bất khả xâm phạm cho View chuẩn TubeCAD); dùng `4/5/6/7` (chỉ chạy khi đã tự tắt `Instant3D`), `SubDTriadGizmo` theo mẫu `MoveBodyTriadGizmo` khóa rõ 3 hệ trục (`Normal / World / Slide [W]`) kèm **ô gõ số `mm` ngay tại con trỏ** (khắc phục điểm yếu `PP-07` & hỗ trợ kỹ sư cơ khí mới `RT-06`), và kiểm **đảo pháp tuyến 1-ring `< 2 ms`** chống tự cắt tức thời (`RT-01`).
- **Golden Benchmarks:** `GB-SF-02`, `GB-SF-NEG-03`, `GB-SF-NEG-04`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Vào chế độ nặn trực tiếp):** Khi vào `SubDEditMode`, `Edit Cage` tự động kích hoạt là công cụ mặc định (hoặc bấm nút Hero #5 **`Edit Cage`**). `SubDCagePicker` khóa 100% đối tượng nền (`Scan`, `Datum`, `B-Rep`, `Tube`), chỉ cho chọn `GizmoHandle (T1)`, `SubDVertex (T2)`, `SubDEdge (T3)`, `SubDFace (T4)`.
2. **Bước 2 (Chọn phần tử thông minh):**
   - Nhấn `4` (`Any`), `5` (`Vertex`), `6` (`Edge`) hoặc `7` (`Face`) để lọc nhanh; `LMB` chọn đơn, `Ctrl+LMB` cộng/bỏ chọn, `Double-Click` cạnh chọn `Edge Loop` (cạnh đối diện = `Edge Ring`), `Double-Click` mặt chọn `Face Loop`, `RMB` mở menu mở rộng (`Partial Loop`, `Select by Element`, `Select by Angle`, `Expand/Shrink Selection`).
   - Bật `Soft Selection` bằng `Alt + Scroll Wheel` để phóng/thu bán kính ảnh hưởng (tô phổ màu Đỏ → Cam → Vàng → Xanh lam theo hàm Gaussian quanh tâm chọn).
3. **Bước 3 (Kéo biến đổi hoặc Nhập số `mm` trên `SubDTriadGizmo`):**
   - Nhấn **`W`** để xoay vòng hệ trục Triad: **`N` (Surface Normal)** → **`W` (World XYZ)** → **`S` (Edge Slide — trượt dọc cạnh bảo toàn phom)**.
   - Kéo 1 trong 3 mũi tên dịch chuyển, 3 mặt phẳng trượt 2 trục, 3 cung xoay góc, hoặc 3 tay nắm scale → `SubDFastTessellator` cập nhật mặt cong Smooth `< 4 ms` (`>= 60 FPS`).
   - Khi đang kéo (hoặc đang có selection), gõ thẳng số từ bàn phím (vd `12.5` hoặc `-8`) → ô nhập `mm` nổi ngay cạnh con trỏ nhận giá trị chính xác, nhấn `Enter` để chốt!
4. **Bước 4 (Biến thể nhanh không đổi công cụ — Additive, Relax, Magnet):**
   - **Giữ `A` + Kéo mũi tên Triad** trên cạnh biên hoặc mặt: hiện bóng ghost vàng và tạo ngay vòng **`Extrude / Extend Border`** mới ngay khi nhả chuột.
   - **Giữ `A` + Click cạnh**: chèn nhanh 1 **`Insert Edge Loop`** tại đúng tỷ lệ vị trí con trỏ.
   - **Giữ `Shift` + Quét `LMB`**: chạy **`Paint Relax`** (làm mượt tiếp tuyến Laplacians đồng đều lưới quad mà không xẹp biên).
   - **Nhấn `G`**: bật/tắt **`Snap-to-Scan Magnet`** (`Closest Point` cho mặt lồi / `Normal Ray` cho hốc lõm) khiến các đỉnh vừa kéo tự hút lên `ScanBvh` (`0.005 ms`).
5. **Bước 5 (Chốt hoặc Hủy an toàn):** Nhả chuột / nhấn `Enter` ghi đúng 1 bước vào **Local Cage Undo**; nhấn `Esc` trong lúc kéo trả ngay đỉnh về tọa độ cũ (nấc 1), `Esc` lần nữa bỏ chọn toàn bộ (nấc 3) — tuyệt đối không thoát `SubDEditMode`.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Mọi phần tử đang chọn cập nhật đếm tức thì trên Status Bar (`Selected: 4 Edges · SoftSel R=40 mm · Triad: Normal`); đồng bộ trực tiếp với `Live Symmetry [M]` (tự phản chiếu lựa chọn & kéo sang nửa đối diện).
2. **Parameters & Defaults (`parameters_defaults`):** `selectFilter = Any (4)` (`4=Any | 5=V | 6=E | 7=F`), `triadFrame = Normal` (`Normal | World | Slide`), `moveSnapMm = 1.0 mm` (free khi không bật snap), `rotateSnapDeg = 5.0°`, `softSelectionEnabled = false`, `softSelectionRadiusMm = 40.0 mm` (`[2.0, 500.0]`), `magnetEnabled = false` (`ClosestPoint | NormalRay`), `relaxStrength = 0.35` (`[0.05, 0.80]`).
3. **On-Canvas Affordances (`affordances`):** `SubDTriadGizmo` 3 trục đỏ/xanh lá/xanh dương kèm huy hiệu chữ `N / W / S` ở tâm; ô số `mm` monospace nổi sát con trỏ (nền `#FFFFFF` viền `#0696D7` trên `Photo Booth` / nền `#0F172A` viền `#38BDF8` trên `Dark Sky`); bóng ghost vàng bán trong suốt khi giữ `A` (Additive); vòng tròn cọ xanh cyan khi giữ `Shift` (Relax); mặt bị đảo pháp tuyến 1-ring tô đỏ chói `#EF4444` ngay trong khung hình kéo.
4. **Domain Math / Kernel / DFM (`math_protocol`):** `SubDFastTessellator` dùng pre-baked `OpenSubdiv::Far::LimitStencilTable` (`4×4` / quad) cập nhật `< 4 ms` trên `1,200` quads (cứng `< 8 ms`, sai số `<= 1e-6 mm` vs `Bfr::Evaluate`); kiểm đảo pháp tuyến 1-ring `< 2 ms` theo tích vô hướng pháp tuyến trước/sau của mọi quad kề; khi bật `[K]` cập nhật `Keep-Out Glow < 5 ms`; khi nhả chuột debounce `60 ms` cập nhật `Heatmap [H]` và `Thicken` preview.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Mỗi lần nhả chuột / `Enter` đẩy 1 delta nhỏ vào Local Cage Undo Stack (`Ctrl+Z / Ctrl+Y` tức thì `< 5 ms`); toàn bộ phiên edit chỉ gộp thành 1 Atomic `QUndoCommand` khi bấm `✓ Finish Sub-D`; thao tác biến đổi & Extrude biên biên dịch sạch trong Layer 1 (`SubDCore`) và phơi ra `TubeScript` (`subd_move_verts`, `subd_extrude_edges`) đồng bộ Desktop ↔ WASM (Triad interactive là Desktop UI, Web Lite dùng chế độ xem/chỉnh nhẹ).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Kéo đỉnh làm gập mặt 1-ring hoặc xoắn tứ giác hình nơ bướm → tô đỏ mặt lỗi tức thì và phát cảnh báo `ERR_SUBD_SELF_INTERSECT` nếu cố Finish (`RT-01`); luôn hiển thị tên trục `Normal / World / Slide` + ô số `mm` giúp kỹ sư cơ khí truyền thống không bị ngợp (`RT-06`); gõ số trong spinbox của Card tự động nhả phím tắt `4/5/6/7/W/A/G` (pass-through cho IME & nhập liệu); khi `Live Symmetry [M]` bật, kéo đỉnh trục vượt qua mặt đối xứng tự kẹp mềm về `d = 0` (`RT-02`).

---

#### `INS-SF-02 / F02` — `Quad Draw` (`Draw Quads`, `Paint Faces`, `Wrap Around` Trên Scan & Ống Khung)
- **Disposition:** `UPGRADE` (`UP-SF-03`, `UP-SF-11`) | **Command ID & Shortcut:** `surf.quad_draw` | Shortcuts: `Shift` (Paint Relax), `G` (Snap Magnet ON mặc định), `A` (Extend Strip) | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.88, tr.98–99, tr.109–114 (`Add/Remove Constraint`, `Snap Vertices`, `Draw Edges`, `Paint Faces`, `Face Grid`, `Wrap Around` bọc vùng ống/trụ bằng đường dẫn và số hàng/cột, `Paint Relax`).
  - **[Học từ CAD khác]:** Maya `Quad Draw` (chấm đỉnh lên mặt scan → tự nối thành mặt quad khi rê giữa 4 điểm, kéo cạnh đùn dải mới, `Shift` relax ngay không đổi tool — giải quyết `PP-03` retopo cục bộ ở 10% vị trí khó).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Tích hợp trực tiếp vào `ScanBvh` (`0.005 ms/ray`) và ống `TubeFrame` (`UC2/UC3` — cho phép `Wrap Around` ôm quanh ống khung hoặc đầu phuộc có khe hở tùy chọn `+offsetMm`), tự bật **`Reference Mesh Push Back`** chống Z-fighting, và cho phép gán ngay thuộc tính **`Pin (tím)`** hay **`Free-Pull`** cho dải quad vừa vẽ (`UP-SF-11`).
- **Golden Benchmarks:** `GB-SF-01`, `GB-SF-02`, `GB-SF-08`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Kích hoạt):** Trong `SubDEditMode`, bấm Hero #6 **`Quad Draw`**. `SubDCagePicker` mở khóa `SubDVertex (T2)`, `SubDEdge (T3)` (ưu tiên trên) và `ScanMeshTriangle (T5)` (nền bám), tự bật `Snap Magnet = ON` và `Reference Mesh Push Back = ON`.
2. **Bước 2 (Chọn 1 trong 3 chế độ vẽ trên Card gọn):**
   - **`Draw Quads` (Mặc định):** Click `LMB` đặt các điểm xanh lá trực tiếp lên bề mặt scan (tự bắt dính đỉnh/cạnh Sub-D gần trong bán kính `10 px` để nối kín topo); rê chuột vào giữa 4 điểm sẽ hiện bóng preview mặt quad màu cyan → click `LMB` (hoặc giữ `A` kéo cạnh biên hở) để đóng thành 1 mặt quad sạch!
   - **`Paint Faces` (Vẽ dải quad nhanh dọc gân khí động):** Nhấn giữ `LMB` quét 1 vệt cọ dọc theo sống gân trên scan → tự sinh chuỗi mặt quad đều theo bề rộng cọ (`Strip Width`, chỉnh bằng `Alt+Wheel`).
   - **`Wrap Around` (Bọc ống khung / tay lái / viền hốc bánh):** Vẽ 1 đường dẫn (`Spine`) hoặc chọn tâm `TubeMember` → chỉnh `Radial Segments` (mặc định `8`), `Length Segments` (`6`) và `Radial Offset` (`0.0 mm` bám scan hoặc `+12.0 mm` ôm ngoài ống khung) → xem trước ống lưới quad và bấm `Apply`.
3. **Bước 3 (Làm mượt & Gán vùng tại chỗ):** Giữ **`Shift` + Quét** bất cứ lúc nào để làm mượt khoảng cách đỉnh trên mặt scan mà không rời `Quad Draw`; bật tùy chọn `Tag New Faces As: Normal | Pin (Fit) | Free-Pull` khi vẽ viền widebody (`UC3`).
4. **Bước 4 (Kết thúc hoặc Quay về `Edit Cage`):** Nhấn `Esc` (nấc 1: bỏ các chấm điểm lẻ chưa nối mặt; nấc 2: thoát `Quad Draw` về `SubDEditIdle` — không thoát `SubDEditMode`).

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Tự nối chung vào `SubDCage` đang chỉnh sửa (cập nhật ngay số lượng Quad trên `ModernHeaderBar` Pill); tự động snap & weld với cạnh biên hở kề trong bán kính `weldPx = 10 px` (`<= 1.5 mm` world).
2. **Parameters & Defaults (`parameters_defaults`):** `mode = DrawQuads` (`DrawQuads | PaintFaces | WrapAround`), `snapMode = ClosestPoint` (`ClosestPoint | NormalRay`), `surfaceOffsetMm = 0.0 mm` (`[-5.0, +50.0]`), `paintStripWidthMm = 20.0 mm` (`[4.0, 150.0]`), `wrapRadialSegs = 8` (`[4, 32]`), `wrapLengthSegs = 6` (`[1, 40]`), `autoWeldRadiusPx = 10`, `newFaceZoneTag = Normal` (`Normal | Pin | FreePull`).
3. **On-Canvas Affordances (`affordances`):** Chấm điểm xanh lá `#16A34A` (`Photo Booth`) / `#4ADE80` (`Dark Sky`, `6 px`) trên mặt scan, bóng preview quad màu cyan `#0284C7`/`#38BDF8` bán trong suốt trước khi click đóng mặt, vòng tròn kích thước cọ `Paint Faces`, và khung lưới preview ống cho `Wrap Around` (tự bật `PushBack` không chìm vào scan).
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `SubDTopologyOps` + `ScanBvh::raycast` (`0.005 ms/ray`) đảm bảo mỗi mặt tạo mới có thứ tự đỉnh CCW trùng chiều pháp tuyến scan (`dot(n_quad, n_scan) > 0`), bảo toàn bất biến `incidentFaces <= 2` cho mọi cạnh (cấm tạo cạnh non-manifold); cập nhật hiển thị `< 16 ms`.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Mỗi mặt quad / dải `Paint Faces` / ống `Wrap Around` tạo 1 bước trong Local Cage Undo Stack và lưu trực tiếp trong `SubDCage` của `.tcproj v3`; tương thích hoàn toàn với `Live Symmetry [M]` (tự sinh đồng bộ nửa đối xứng); các toán tử sinh quad/ống ở Layer 1 (`SubDTopologyOps`) biên dịch được sang WASM & `TubeScript` (vẽ tay tương tác ưu tiên Desktop).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Cố vẽ quad nối vào một cạnh nội bộ đã có `2` mặt (gây non-manifold) → từ chối highlight đỏ cạnh đó (`ERR_SUBD_SELF_INTERSECT` / chống non-manifold, `RT-01`) và hiển thị tooltip *"Cạnh đã đủ 2 mặt — chỉ nối từ cạnh biên hở"*; vẽ trên scan 10M tris dùng zero-copy `ScanBvh` không lag (`RT-07`, `INFO_SCAN_LOD_ACTIVE`); vẽ khi chưa có scan → tự chuyển sang vẽ trên mặt phẳng làm việc hiện hành; `Ctrl+Z` hoàn tác từng quad mượt mà.

---

#### `INS-SF-02 / F03` — `Loop / Knife` (`Insert Edge Loop`, `Offset Loop`, `Knife Split`, `Chamfer Edge`)
- **Disposition:** `ADOPT` | **Command ID & Shortcut:** `surf.loop_knife` (4 sub-modes: `InsertLoop`, `OffsetLoop`, `Knife`, `Chamfer`) · Quick Insert Loop: `A + Click Edge` trong `Edit Cage` | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.39–40, tr.43, tr.51 (`Insert Loops` tr.39 với `Segments / Slide / Pinch`, `Offset Loops` tr.40, `Chamfer` tr.43, `Insert Edges / Knife` tr.51).
  - **[Học từ CAD khác]:** Blender/Fusion `Insert Edge` (bắt điểm trung điểm `50%` và chế độ `Preserve Curvature` giữ dáng cong mượt thay vì làm dẹt vòm).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Gom gọn 4 phép chia lưới topo mật thiết vào 1 nút `CompactStack` #7 với Card chuyển chế độ 1-click, thêm chốt **bắt trung điểm `50%`** khi rê chuột (snap trong khoảng `47%..53%`) và tùy chọn **`Preserve Curvature = ON`** mặc định (đặt đỉnh vòng mới theo mặt giới hạn OpenSubdiv thay vì nội suy tuyến tính phẳng).
- **Golden Benchmarks:** `GB-SF-02`, `GB-SF-03`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Kích hoạt):** Click **`Loop / Knife`** trên nhóm `Sub-D Model` (hoặc giữ `A` và rà vào cạnh ngay trong `Edit Cage` để chạy nhanh `Insert Edge Loop`).
2. **Bước 2 (Thao tác theo 1 trong 4 chế độ trên Card):**
   - **`Insert Loop` (Mặc định):** Rà chuột qua bất kỳ cạnh quad nào → hiện vòng dây cắt màu vàng chạy xuyên suốt `Edge Ring` (cắt qua các mặt quad liên tiếp, dừng sạch tại mặt khác quad hoặc biên hở). Rê dọc cạnh để chọn vị trí tỷ lệ `t ∈ (0, 1)` (tự bắt mốc **`50%`** kèm nhãn `50%` màu xanh ngọc) → click `LMB` để chèn (hỗ trợ `Segments = 1..5`, `Pinch`).
   - **`Offset Loop`:** Chọn 1 hoặc nhiều `Edge Loop` → kéo chuột hoặc nhập khoảng cách `offsetMm` / tỷ lệ `%` → sinh đồng thời 2 vòng cạnh hỗ trợ song song hai bên (`support loops` giữ độ sắc gân mà không cần crease cứng).
   - **`Knife Split`:** Click điểm 1 trên đỉnh/cạnh/mặt → click liên tiếp các điểm 2, 3... (bắt trung điểm cạnh `50%`) → nhấn `Enter` cắt chính xác các mặt đi qua thành các mặt con sạch.
   - **`Chamfer Edge`:** Chọn chuỗi cạnh sắc → nhập `Bevel Width (mm)` và `Segments (1..3)` → tách cạnh thành dải mặt vát giữ kín quad tối đa.
3. **Bước 3 (Xem trước & Chốt):** Xem trước tức thì đường cắt màu vàng + dáng mặt giới hạn mới `< 16 ms`; click `LMB` / `Enter` để ghi 1 bước Local Cage Undo; nhấn `Esc` hủy đường Knife đang vẽ (nấc 1) hoặc thoát về `SubDEditIdle` (nấc 2).

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Hỗ trợ cả Pre-select cạnh (cho `Offset Loop` / `Chamfer`) lẫn tương tác trực tiếp rà-và-click trên Viewport (`Insert Loop` / `Knife`); tự chọn sẵn vòng cạnh mới sau khi chèn để kỹ sư có thể kéo `SubDTriadGizmo` hoặc tô `Crease Brush` ngay.
2. **Parameters & Defaults (`parameters_defaults`):** `mode = InsertLoop` (`InsertLoop | OffsetLoop | Knife | Chamfer`), `segments = 1` (`[1, 8]`), `slideRatio = 0.50` (`[0.05, 0.95]`, snap `50%` trong `±3%`), `pinch = 0.0` (`[-0.8, +0.8]`), `preserveCurvature = true`, `offsetDistMm = 5.0 mm` (`[0.5, 100.0]`), `chamferWidthMm = 3.0 mm` (`[0.2, 50.0]`), `chamferSegments = 1` (`[1, 3]`).
3. **On-Canvas Affordances (`affordances`):** Vòng preview màu vàng cam `#D97706` (`Photo Booth`) / `#FBBF24` (`Dark Sky`, `2.5 px`) ôm sát mặt giới hạn, nhãn tỷ lệ `%` hoặc `mm` cạnh con trỏ (chuyển xanh lá `#16A34A`/`#4ADE80` khi bắt `50%`), chấm cam ở các đỉnh mới khi dùng `Knife`.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `SubDTopologyOps` (`insertEdgeLoop`, `offsetEdgeLoop`, `knifeSplit`, `chamferEdges`): kế thừa tự động `faceBoundaryGroup`, `edgeBoundaryTag` và nội suy `edgeCreases` sang cạnh con; khi `preserveCurvature = true`, dùng vị trí mặt giới hạn cục bộ bù độ võng Catmull-Clark; bảo toàn 100% `nonManifoldEdgeCount == 0` và thời gian cập nhật `< 16 ms`.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** 1 bước Local Cage Undo/Redo; hoạt động đồng bộ hai bên khi `Live Symmetry [M]` đang bật; toàn bộ phép chia topo nằm ở Layer 1 (`SubDTopologyOps`) biên dịch 100% vào Desktop + WASM (`TubeScript` `subd_insert_loop` / `subd_chamfer`); nếu `Knife` tạo tạm N-gon > 4 cạnh sẽ gắn cảnh báo nhẹ trong `[T]` Topo Check kèm gợi ý cắt nối thành quad.
6. **Edge-Cases & Failure Modes (`edge_cases`):** `Offset Loop` / `Chamfer` có `width` vượt quá nửa chiều dài cạnh lân cận → tự kẹp mềm `0.45 * minAdjEdgeLen` chống đảo mặt 1-ring (`RT-01`); đường `Knife` tự cắt chính nó → từ chối đoạn cắt vi phạm kèm chấm đỏ, giữ nguyên các đoạn hợp lệ trước đó.

---

#### `INS-SF-02 / F04` — `Bridge / Fill` (`Bridge`, `Quad Fill`, `Smart Fill`, `Merge / Sew`, `Delete` vs `Dissolve`, RMB `Subdivide / Flip`)
- **Disposition:** `UPGRADE` (`UP-SF-03`) | **Command ID & Shortcut:** `surf.bridge_fill` · Shortcuts: `B` (Smart Bridge/Fill), `Del` (Delete), `Ctrl+Del` (Dissolve), RMB `Subdivide Selection` / `Flip Normals` | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.44–50, tr.71–72, tr.76, tr.113 (`Erase/Dissolve` vs `Delete` tr.44, `Bridge` tr.45 với `Tension/Segments`, `Merge Vertices` tr.46, `Sew/Unsew` tr.47–48, `Quad Fill` tr.49, `Face Fill` tr.50, `Subdivide All/Selected` tr.71–72, `Flip Faces` tr.76, `Smart Fill & Glue` tr.113).
  - **[Học từ CAD khác]:** Blender `Grid Fill` & `Ctrl+X` Dissolve, Plasticity 1-key contextual fill.
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Hợp nhất 5 lệnh rời rạc (`Bridge`, `Quad Fill`, `Smart Fill`, `Merge`, `Sew`) vào **1 nút ngữ cảnh duy nhất `Bridge / Fill [B]`** tự suy luận hành động tối ưu từ chính đối tượng người dùng đang chọn (giảm 80% mệt mỏi đổi công cụ `PP-10`), đồng thời gắn phím cứng `Del` = Xóa tạo lỗ và `Ctrl+Del` = `Dissolve` (xóa cạnh/đỉnh nhưng giữ kín lưới không tạo lỗ).
- **Golden Benchmarks:** `GB-SF-01`, `GB-SF-NEG-03`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Chọn phần tử & Nhấn `[B]` hoặc nút #8 `Bridge / Fill`):** Người dùng chọn đối tượng trên cage rồi nhấn **`B`** (hoặc click **`Bridge / Fill`**):
   - **Chọn 2 chuỗi cạnh biên hở tách biệt (hoặc 2 mặt đối diện):** Tự kích hoạt **`Bridge`** — sinh cầu nối quad mượt giữa 2 bên; kéo số `Segments (1..12)` và `Tension / Bulge (-1..+1)` trên Card nhỏ để chỉnh độ võng/phồng của cầu nối (hỗ trợ đảo hướng nếu bị xoắn).
   - **Chọn 1 vòng biên lỗ hở khép kín (`N` cạnh chẵn):** Tự kích hoạt **`Quad Fill`** — điền lưới quad lưới ô vuông đều bên trong lỗ (giữ 100% quad, hỗ trợ `Offset Rotation` xoay lưới điền).
   - **Chọn 1 vòng lỗ hở bất kỳ (kể cả lẻ cạnh) hoặc 2 cạnh góc kề nhau:** Tự kích hoạt **`Smart Fill`** — đóng mặt đơn hoặc điền chuyển tiếp gọn.
   - **Chọn `>= 2` đỉnh gần nhau (hoặc 2 chuỗi cạnh biên hở chồng sát nhau):** Tự kích hoạt **`Merge Vertices`** (gộp về tâm/đỉnh cuối) hoặc **`Sew / Glue`** (khâu kín cặp cạnh theo `Sew Tol`).
2. **Bước 2 (Xóa vs Dissolve & Lệnh RMB phụ trợ):**
   - Nhấn **`Del`**: Xóa sạch các mặt/cạnh/đỉnh đang chọn (tạo lỗ hở có chủ đích).
   - Nhấn **`Ctrl+Del`** (hoặc RMB → `Dissolve`): Hòa tan cạnh/vòng cạnh thừa mà **giữ kín bề mặt** không mở lỗ.
   - `RMB` trên vùng mặt chọn → **`Subdivide Selection`** (tăng mật độ cục bộ vùng cần chi tiết) hoặc **`Flip Normals`** (đảo chiều pháp tuyến nếu vỏ dựng ngược).
3. **Bước 3 (Xem trước & Chốt):** Xem trước cầu nối / mảng vá bán trong suốt `< 16 ms`; nhấn `Enter` hoặc `✓ Apply` ghi 1 bước Local Cage Undo; nhấn `Esc` hủy sạch không sửa cage.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Tự phân loại đúng 1 trong 4 chế độ (`Bridge`, `QuadFill`, `SmartFill`, `Merge/Sew`) dựa trên tập chọn hiện tại (vẫn có segmented switcher trên Card để ép đổi chế độ thủ công); cập nhật ngay số Quad trên Header Pill.
2. **Parameters & Defaults (`parameters_defaults`):** `bridgeSegments = 2` (`[1, 16]`), `bridgeTension = 0.0` (`[-1.0, +1.0]`), `bridgeTwistOffset = 0`, `quadFillGridSpan = Auto`, `mergeMode = Center` (`Center | First | Last`), `sewTolMm = 2.0 mm` (`[0.05, 50.0]`).
3. **On-Canvas Affordances (`affordances`):** Preview mảng nối màu xanh cyan `#0284C7` (`Photo Booth`) / `#38BDF8` (`Dark Sky`, `alpha 0.45`), đường dẫn hướng nối giữa 2 biên Bridge màu xanh lá `#16A34A`/`#4ADE80` (đổi cam `#F97316` nếu bị xoắn để người dùng bấm `Flip Bridge`), nhãn số cạnh hai bên (`6 edges ↔ 6 edges`).
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `SubDTopologyOps` (`bridgeLoops`, `quadFillLoop`, `smartFill`, `mergeVertices`, `sewEdges`, `deleteElements`, `dissolveEdges`, `subdivideSelectedFaces`, `flipNormals`): luôn căn đồng nhất hướng vòng đỉnh CCW giữa hai bờ nối để không lật pháp tuyến cục bộ; kiểm `nonManifoldEdgeCount == 0` trước khi commit.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** 1 bước Local Cage Undo; tự phản chiếu đồng bộ qua mặt phẳng đối xứng khi `Live Symmetry [M]` bật; toàn bộ 9 toán tử thuộc Layer 1 `SubDTopologyOps` biên dịch sạch sang cả Desktop & Web Lite WASM (`TubeScript` `subd_bridge`, `subd_quad_fill`, `subd_dissolve`).
6. **Edge-Cases & Failure Modes (`edge_cases`):** `Bridge` hai chuỗi biên lệch số cạnh (vd `6` vs `4`) → tự động chèn 1 vòng chuyển tiếp quad giảm bậc hoặc hiển thị thông báo rõ số cạnh từng phía; `Bridge` bị xoắn tự cắt → cảnh báo cam `ERR_SUBD_SELF_INTERSECT` kèm nút 1-click `Untwist / Flip`; `Dissolve` trên cạnh biên hở hoặc cạnh duy nhất nối 2 vùng → chặn an toàn không làm thủng topo.

---

#### `INS-SF-02 / F05` — `Return Flange` (Gấp Mép Viền Hở `15–25 mm` Gắn Tag `SubDFlange`)
- **Disposition:** `UPGRADE` (`UP-SF-10`) | **Command ID & Shortcut:** `surf.return_flange` | **Use-Case:** `UC3`, `UC2`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.37, tr.59, tr.76, tr.78 (`Extrude` tr.37, `Boundary` tr.59 gắn nhãn nhóm ranh giới, `Normal Push` tr.76, `Extend` tr.78 kéo dài mép viền hở).
  - **[Học từ CAD khác]:** Alias / CATIA Automotive Body-in-White `Flange Surface` (tạo gờ gấp mép lắp ghép keo/ốc/tán rộng `15–25 mm` hướng vào trong hốc bánh/nắp capo).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Đóng gói thành lệnh cơ khí chuyên biệt **1-click `Return Flange`** (nút #9) thay vì bắt kỹ sư tự `Extrude Edge` rồi xoay góc thủ công từng đoạn quanh hốc bánh cong 3D; tự động tính hướng gập theo pháp tuyến mặt vỏ (mặc định gập **vào trong `-Normal` góc `90°`**, dài **`20.0 mm`**), tự gán độ sắc cạnh gập (`Bend Crease = 60%` mặc định để bo mịn không nứt sợi carbon), và gắn cứng thẻ ngữ nghĩa **`TopoRole::SubDFlange`** (bảo toàn qua `Thicken` + `OcctPatchPacking` → `TopoRef v2`) để sau này đục lỗ kẹp/bulông trực tiếp lên gờ lắp ghép.
- **Golden Benchmarks:** `GB-SF-09`, `GB-SF-10`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Chọn chuỗi cạnh biên hở):** Trong `SubDEditMode`, chọn 1 hoặc nhiều chuỗi cạnh biên hở dọc mép hốc bánh, mép capo hoặc mép yếm fairing (Double-Click 1 cạnh biên để chọn trọn vòng biên), rồi click **`Return Flange`** (hoặc bấm `Return Flange` trước rồi click chọn chuỗi cạnh biên).
2. **Bước 2 (Chỉnh kích thước & Góc gấp sống `< 16 ms`):** Trên Floating Card `Return Flange`:
   - Kéo tay nắm mũi tên trên 3D hoặc nhập **`Flange Width`** (mặc định **`20.0 mm`**, miền `3.0..80.0 mm`, khuyến nghị `15–25 mm` cho `UC3`).
   - Nhập **`Fold Angle`** (mặc định **`90.0°`** gập vuông góc vào mặt trong vỏ; chỉnh được `15°..165°` + nút `⇄ Flip Side` đảo hướng gập).
   - Chọn **`Bend Sharpness`** (`0%` bo rộng | `30%` | **`60%` mặc định cho composite/nhựa** | `100%` sắc gập) và **`Spans`** (`1` hoặc `2` dải quad theo chiều sâu gờ).
   - Bật **`Draft-Safe Alignment`** (tùy chọn `UC3`): tự xoay nhẹ góc gập theo hướng rút khuôn `+Z` để tránh tạo vùng undercut đỏ trong `Draft Angle Map`!
3. **Bước 3 (Kiểm tra va chạm & Chốt):** Xem trước dải gờ màu vàng hổ phách bán trong suốt ôm liền theo đường cong biên 3D (nếu đang bật `[K]` Keep-Out Glow hoặc `Draft Angle`, dải gờ lập tức phản hồi màu va chạm/góc thoát khuôn!); nhấn `Enter` / `✓ Apply` ghi 1 bước Local Cage Undo; nhấn `Esc` hủy sạch preview.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Chỉ cho chọn `SubDEdge` thuộc biên hở (`incidentFaces.size() == 1`); hiển thị Selection Chip số cạnh biên & tổng chiều dài cung (vd `14 Border Edges · L = 412.6 mm`).
2. **Parameters & Defaults (`parameters_defaults`):** `flangeWidthMm = 20.0 mm` (`[2.0, 100.0]`), `foldAngleDeg = 90.0°` (`[15.0°, 165.0°]`), `foldInward = true`, `bendCreasePercent = 60%` (`sharpness = 6.0`, `[0..100%]`), `depthSpans = 1` (`[1, 4]`), `draftSafeAlign = false`, `tagAsSubDFlange = true`.
3. **On-Canvas Affordances (`affordances`):** Dải mặt preview màu vàng hổ phách `#D97706` (`Photo Booth`) / `#FBBF24` (`Dark Sky`, `alpha 0.45`), đường cạnh gập tô cam đậm `#EA580C`/`#FB923C`, mũi tên kéo chiều sâu `mm` trực tiếp trên 3D + nút `⇄ Flip`, và badge xanh `SubDFlange Tagged` trên Card.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `SubDTopologyOps::buildReturnFlange(...)`: tại mỗi đỉnh biên $v_i$, tính khung trực chuẩn $(\hat{\mathbf{t}}_i, \hat{\mathbf{n}}_i, \hat{\mathbf{b}}_i = \hat{\mathbf{t}}_i \times \hat{\mathbf{n}}_i)$ với tiếp tuyến biên $\hat{\mathbf{t}}_i$ và pháp tuyến vỏ lọc đều $\hat{\mathbf{n}}_i$, xoay hướng mở rộng góc $\theta_{\text{fold}}$ quanh $\hat{\mathbf{t}}_i$, và áp chốt kẹp chống tự giao tại góc cong lõm bán kính nhỏ; gán `userRegionId = kRegionFlange` trong `faceBoundaryGroup` và `edgeBoundaryTag` dọc cạnh gập; sai số bề rộng thực tế sau Limit `<= ±0.20 mm` (`GB-SF-09`).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** 1 bước Local Cage Undo; bảo toàn tag `SubDFlange` qua `SubDCageThickener` (composite `packedGroup`), `OcctPatchPacking` và `TopoRef v2` trong `.tcproj v3`; tự phản chiếu đồng bộ khi `Live Symmetry [M]` bật; toán tử Layer 1 hỗ trợ đầy đủ `TubeScript` `subd_return_flange(...)` trên cả Desktop & WASM.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Người dùng chọn cạnh nội bộ (không phải biên hở) → lọc bỏ và nhắc *"Chỉ chọn cạnh biên hở"*; gờ gấp `25 mm` chạy qua góc cong lõm hẹp gây tự cắt 2 cạnh kề → tự thu hẹp cục bộ hoặc tô đỏ báo `ERR_SUBD_SELF_INTERSECT` (`RT-01`) kèm gợi ý giảm `Flange Width`; gờ gấp tạo góc âm rút khuôn → nháy cảnh báo `WARN_DRAFT_UNDERCUT` khi bật `Draft` (`GB-SF-10`).

---

#### `INS-SF-02 / F06` — `Crease Brush` (`0 / 30 / 60 / 100%` Phổ Màu + `Auto-Fade Dart Tips` `10 → 3 → 1 → 0`)
- **Disposition:** `UPGRADE` (`UP-SF-04`) | **Command ID & Shortcut:** `surf.crease_brush` | Shortcut: `C` | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.22, tr.41–42 (`Edge/Vertex Weight` tr.22, `Hard Edge 100%` tr.41, `Smooth Edge 0%` tr.42).
  - **[Học từ CAD khác]:** OpenSubdiv Semi-Sharp Crease, Blender `Shift+E` interactive crease weight.
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Tiêu diệt triệt để nỗi đau `PP-04` (Fusion chỉ có crease nhị phân 0%/100% & lỗi thực nghiệm P4 tại đỉnh cụt `dart = 1` gây gãy `G¹ = 27.49°` trên `PG1` ROI A): cung cấp **cọ quét trực tiếp `Crease Brush [C]`** với 4 nấc nhanh `0% / 30% / 60% / 100%` (kèm thanh trượt tinh `0..100%`), tô phổ màu trực quan **Xanh lá (`0%`) → Vàng (`30%`) → Cam (`60%`) → Đỏ (`100%`)**, và bật mặc định thuật toán **`Auto-Fade Dart Tips`** tự phát hiện các chuỗi crease mở kết thúc vào mặt trơn và vuốt mềm độ sắc `10 → 3 → 1 → 0` trên 1–2 cạnh đầu cụt để đưa `dart maxSmoothG1 <= 1.5°` và tránh hoàn toàn nếp nhăn trên SolidWorks/Parasolid!
- **Golden Benchmarks:** `GB-SF-03`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Kích hoạt):** Trong `SubDEditMode`, nhấn **`C`** hoặc bấm Hero #10 **`Crease Brush`**. Toàn bộ lưới hiển thị lớp phủ phổ màu độ sắc trên tất cả cạnh (cạnh `0%` mảnh trung tính, cạnh `> 0%` đậm theo màu).
2. **Bước 2 (Chọn độ sắc & Quét trực tiếp trên Viewport):**
   - Chọn mức độ sắc mục tiêu trên Floating Card: **`0% (Smooth)` | `30% (Soft)` | `60% (Crisp)` | `100% (Hard)`** (hoặc nhập số chính xác `0..100%`, ánh xạ tuyến tính sang OpenSubdiv sharpness `0.0..10.0`).
   - Click đơn vào từng cạnh, `Double-Click` để tô cả `Edge Loop`, hoặc **nhấn giữ `LMB` quét cọ** dọc chuỗi gân khí động (giữ `Ctrl + Quét` để tẩy nhanh về `0%` mà không cần đổi nút!).
   - Mặt cong Smooth cập nhật sống `< 16 ms` (gọi `OpenSubdivEvaluator` cập nhật độ sắc cục bộ; khuyên bật thêm `Zebra [Z]` để soi độ mượt chuyển tiếp ngay lúc quét).
3. **Bước 3 (Bật & Kiểm chứng `Auto-Fade Dart Tips`):**
   - Checkbox **`Auto-Fade Dart Tips`** bật sẵn `ON`: mọi chuỗi crease mở (đầu mút chỉ có đúng `1` cạnh crease nối vào đỉnh nội bộ trơn) hiện dấu chấm chuyển sắc vàng-xanh tại đầu mút, báo rõ chuỗi vuốt `10 → 3 → 1 → 0` (có thể click nút `Apply Auto-Fade All` để làm mượt hàng loạt các đỉnh dart thừa từ `Auto-Quad Wrap`).
4. **Bước 4 (Kết thúc):** Mỗi nét quét (từ nhấn đến nhả `LMB`) ghi 1 bước Local Cage Undo; nhấn `C` lần nữa hoặc `Esc` thoát `Crease Brush` về `SubDEditIdle`.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Nếu đã Pre-select tập cạnh trước khi bấm `C`, đổi preset `0/30/60/100%` lập tức áp cho toàn bộ tập cạnh đang chọn; khi không có selection, rà chuột highlight cạnh dưới con trỏ (`SubDEdge (T3)`) để click/quét trực tiếp.
2. **Parameters & Defaults (`parameters_defaults`):** `targetCreasePercent = 60%` (`presets: 0% | 30% | 60% | 100%`, miền `[0%, 100%]` ↔ `sharpness ∈ [0.0, 10.0]`, `kHardCreaseSharpness = 10.0`), `brushRadiusPx = 18 px` (`[6, 60]`), `autoFadeDartTips = true`, `fadeProfile = {3.0, 1.0, 0.0}` (trên 2 cạnh cuối trước đỉnh dart), `fadePreserveBoundaryEnds = true` (không tự làm mềm đầu gân chạm mép biên hở!).
3. **On-Canvas Affordances (`affordances`):** Phổ màu cạnh (tối ưu tương phản `Photo Booth` / `Dark Sky`): `0%` = xám nhạt mảnh (`1 px`), `1–35%` = xanh lá `#16A34A`/`#4ADE80` (`2 px`), `36–75%` = vàng cam `#D97706`/`#FBBF24` (`2.5 px`), `76–100%` = đỏ tươi `#DC2626`/`#F87171` (`3 px`); chấm tròn chuyển màu tại đầu dart đang được Auto-Fade; vòng tròn bán kính cọ quanh con trỏ.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `SubDCage::setEdgeCrease(v0, v1, sharpness)` + `SubDTopologyOps::autoFadeDartTips(cage)`: nhận diện mọi đỉnh nội bộ `v` (không thuộc biên hở) có đúng 1 cạnh incident mang `sharpness >= 5.0` (đỉnh `RULE_DART`), truy ngược chuỗi cạnh crease 1–2 bước và đặt độ sắc giảm dần `10.0 → 3.0 → 1.0 → 0.0` (chỉ áp khi chuỗi `>= 3` cạnh); kết quả kiểm chứng trên `OcctPatchBridge` đạt `dart maxSmoothG1 <= 1.5°`, `maxDev <= 0.02 mm`, `0` cạnh 6-pole STEP (`GB-SF-03`).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Lưu toàn bộ map `edgeCreases` và cờ `autoFadeDartTips` trong `.tcproj v3`; mỗi nét quét là 1 Local Cage Undo; đồng bộ hai bên khi `Live Symmetry [M]` đang bật; `setEdgeCrease` & `autoFadeDartTips` nằm ở Layer 1 biên dịch đồng nhất Desktop ↔ WASM (`TubeScript` `subd_set_crease`).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Cạnh nằm trên mép biên hở không được tính là đỉnh dart để tránh làm mềm ngoài ý muốn góc mép cắt; chuỗi crease ngắn chỉ `1` cạnh nội bộ với `Auto-Fade = ON` sẽ được vuốt về `3.0` (semi-sharp nhẹ) thay vì xóa trắng bất ngờ và hiển thị tooltip giải thích; chống gãy `G¹` tại đỉnh dart (`RT-04` / `ERR_BREP_CONVERT_INVALID` khi chuyển STEP Parasolid); `Ctrl+Z` khôi phục chính xác độ sắc trước khi Auto-Fade.

---

#### `INS-SF-02 / F07` — `Live Symmetry` (Bám ICP `Symmetry Plane`, Auto-Weld `<= 0.5 mm`, Khóa `G¹ <= 0.1°`)
- **Disposition:** `UPGRADE` (`UP-SF-07`) | **Command ID & Shortcut:** `surf.live_symmetry` | Shortcut: `M` | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.57–58 (`Mirror`: `Toggle`, `Unify`, `On Mirror`, `Edit Plane`).
  - **[Học từ CAD khác]:** Fusion Form `Symmetry — Mirror Internal / Mirror Duplicate` (đường trục xanh hiển thị trực tiếp trên mặt cong).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Tiêu diệt triệt để nỗi đau `PP-06` & rủi ro `RT-02` (sống gờ sắc dọc trục giữa khi ốp xe bị vênh/scan lệch trục): liên kết 1-click trực tiếp với **`Symmetry Plane` ICP** từ `TubeCAD.Scan` (`ScanAlignment`), tự động hàn mọi đỉnh nằm trong dải **`|d| <= 0.5 mm`** về chính xác mặt phẳng đối xứng (`d = 0`), kẹp mềm không cho kéo đỉnh trục vượt sang nửa đối diện, và áp ràng buộc tiếp tuyến ngang trục **`G¹ <= 0.1°`** trong cả lúc kéo tay, lúc `Shrink Wrap` lẫn trước khi Convert B-Rep!
- **Golden Benchmarks:** `GB-SF-04`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Kích hoạt):** Trong `SubDEditMode`, nhấn **`M`** hoặc bấm **`Live Symmetry`** (nút #11 nhóm `Shape & Guide`).
2. **Bước 2 (Chọn Mặt phẳng Đối xứng & Chế độ):** Trên Floating Card `Live Symmetry`:
   - **`Symmetry Plane`:** Mặc định tự nhận **`ICP Scan Symmetry Plane`** (nếu có trong tài liệu) hoặc `Plane YZ (X=0)`; cho phép click đổi sang bất kỳ `DatumPlane` / mặt phẳng chuẩn nào trên 3D/Tree.
   - **`Mode`:**
     - **`Mirror Duplicate` (cho `UC2/UC3` thiết kế nửa xe):** Chỉ cần nặn nửa trái (`+X` hoặc `-X`), nửa phải phản chiếu live `< 4 ms` và hàn kín dọc mặt giữa.
     - **`Internal Symmetry` (cho `UC1` vỏ đã kín hai bên):** Khớp cặp đỉnh trái–phải hiện có quanh mặt phẳng đối xứng; mọi thao tác nặn bên này tự đồng bộ đối xứng sang bên kia.
   - **`Centerline Weld Tol`:** Mặc định **`0.50 mm`**; checkbox **`Lock G¹ Across Plane`** mặc định **`ON`**.
3. **Bước 3 (Phản hồi trực quan & Hàn trục):** Viewport hiển thị tấm mặt phẳng đối xứng bán trong suốt màu xanh lá nhạt và đường trục giữa xanh lá đậm chạy dọc theo mặt cong Sub-D; nếu phát hiện đỉnh lệch nhẹ trong `±0.50 mm`, tự hàn ngay về `d = 0` và báo nhẹ `WARN_SYMMETRY_WELDED (N verts)`.
4. **Bước 4 (Nặn đồng bộ & Tắt đối xứng bất kỳ lúc nào):** Trong suốt phiên `SubDEditMode`, mọi thao tác `Edit Cage`, `Quad Draw`, `Loop/Knife`, `Bridge/Fill`, `Return Flange`, `Crease Brush`, `Shrink Wrap` đều tự động giữ đối xứng; nhấn `M` lần nữa mở Card cho phép tắt `Live Symmetry` (`Keep Both Halves` — giữ cả 2 nửa độc lập để chỉnh chi tiết bất đối xứng như lỗ ống xả bên phải!).

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Highlight đồng bộ đỉnh/cạnh/mặt đối xứng (bên chính màu xanh dương, bên phản chiếu màu xanh lá nhạt); hiển thị chip tên Plane (`ICP_SymPlane` / `Right Plane YZ`) đồng bộ với Zone A.
2. **Parameters & Defaults (`parameters_defaults`):** `symmetryEnabled = false` (toggle `[M]`), `planeRef = AutoIcpOrYZ`, `mode = AutoDetect` (`MirrorDuplicate` nếu cage nằm 1 phía | `InternalSymmetry` nếu đối xứng 2 phía), `weldToleranceMm = 0.50 mm` (`[0.05, 5.0]`), `lockG1Tangent = true`, `softClampCenterline = true`, `onDisableAction = KeepBothHalves`.
3. **On-Canvas Affordances (`affordances`):** Đường seam đối xứng màu xanh lá `#059669` (`Photo Booth`) / `#34D399` (`Dark Sky`, `2.5 px`) ôm theo mặt giới hạn, mặt phẳng đối xứng mờ (`alpha 0.08`) chỉ hiện rõ khi đang mở Card `Live Symmetry`, huy hiệu `SYM` xanh tương phản cao trên Header Pill cạnh số lượng Quad.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `SubDSymmetryOps`: với mặt phẳng $(\mathbf{p}_0, \hat{\mathbf{n}}_s)$, mọi đỉnh có khoảng cách có dấu $|(\mathbf{V}_i - \mathbf{p}_0)\cdot \hat{\mathbf{n}}_s| \le \text{weldTol}$ bị chiếu chính xác về $\mathbf{V}_i' = \mathbf{V}_i - [(\mathbf{V}_i - \mathbf{p}_0)\cdot \hat{\mathbf{n}}_s]\hat{\mathbf{n}}_s$ (đạt $|d| \le 10^{-6}\ \text{mm}$); ràng buộc `Lock G¹` chiếu mọi cặp đỉnh 1-ring hai bên trục đối xứng $\mathbf{V}_L, \mathbf{V}_R$ đảm bảo $\mathbf{V}_R = \text{Reflect}(\mathbf{V}_L)$ sao cho đạo hàm tiếp tuyến vuông góc mặt đối xứng liên tục (`G¹ <= 0.1°`) và `freeEdges == 0` dọc trục sau `OcctPatchBridge` (`GB-SF-04`).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Lưu `SymmetrySpec` (plane ref, mode, weldTol, lockG1) vào `.tcproj v3`; bật/tắt đối xứng và hàn trục là 1 bước Local Cage Undo; hỗ trợ đầy đủ `TubeScript` trên Desktop & WASM.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Kéo đỉnh nằm trên trục đối xứng băng qua mặt phẳng → kẹp mềm về `d = 0` chống tạo mặt tự cắt hình đồng hồ cát (`RT-02`); trong `InternalSymmetry`, nếu 2 nửa lệch topo hoặc lệch vị trí `> 5 mm` → báo rõ vùng bất đối xứng và đề xuất 1-click **`Symmetrize Left → Right`** (hoặc `Right → Left`) thay vì làm hỏng lưới; phát `WARN_SYMMETRY_WELDED` ghi rõ số đỉnh vừa hàn.

---

#### `INS-SF-02 / F08` — `Flatten / Pin / CAD Match` (Card 3 Tab: `SubDFlatPad`, `Pin vs Free-Pull`, `G0/G1 Match + Delete & Knit`)
- **Disposition:** `UPGRADE` (`UP-SF-08`, `UP-SF-11`) | **Command ID & Shortcut:** `surf.flatten_pin` (3 tabs trên 1 Floating Card: `Flatten`, `Pin / Free-Pull`, `CAD Match`) | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.15 (`Delete and Knit`), tr.31 & tr.70 (`Alignment Tools`: `Flatten`, `Align to XYZ`, `Coplanar`), tr.59 (`Boundary`), tr.60–67 (`Reference Tools`: `To Edge / To Face` `G0/G1` + `Override Constraint`), và tr.88, tr.99, tr.109 (phân biệt đỉnh khóa màu tím `constrained magenta` vs `un-constrained` trong Retopo).
  - **[Học từ CAD khác]:** Widebody Hybrid Retopo (`UP-SF-11`: giữ viền ôm sát thân zin trong khi kéo phồng tự do vòm hốc bánh).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Gom gọn 3 nhóm công cụ ràng buộc hình học mật thiết vào **1 Floating Card 3 tab sạch sẽ** (không tốn 3 nút Ribbon):
    - **Tab 1 — `Flatten`:** Ép phẳng cụm mặt/đỉnh Sub-D với độ phẳng `<= 0.01 mm` (tạo ngay đế bắt ốc / mặt bích kỹ thuật trên vỏ cong `PP-08`) và gắn cứng thẻ ngữ nghĩa **`TopoRole::SubDFlatPad`** sống xuyên qua `Thicken + OcctPatchPacking → TopoRef v2` (`GB-SF-05`).
    - **Tab 2 — `Pin / Free-Pull` (`UP-SF-11`):** Cho phép sơn hoặc gán đỉnh/mặt vào 2 vùng trực quan đối lập cho `Shrink Wrap` (`UC3` widebody): **`Pin / Fit` (đỉnh tím `#A855F7` — khóa chặt / bám sát scan thân zin `RMS <= 0.15 mm`)** vs **`Free-Pull` (đỉnh xanh ngọc viền nét đứt — miễn 100% lực hút Shrink Wrap để giữ nguyên phom độ hốc bánh đã kéo phồng `+60 mm`)** (`GB-SF-08`).
    - **Tab 3 — `CAD Match (G0/G1)`:** Khóa mép biên hở của Sub-D ăn khớp vào `BRepEdge / BRepFace` của khối CAD/ống sẵn có (`G0 <= 0.05 mm`, `G1 <= 1.0°`) + tùy chọn **`Delete & Knit`** tự xóa mặt bị thay và khâu kín thành 1 Solid duy nhất.
- **Golden Benchmarks:** `GB-SF-05`, `GB-SF-08`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Mở Card & Chọn Tab):** Trong `SubDEditMode`, bấm nút #12 **`Flatten / Pin`** mở Floating Card 3 tab: `[Flatten | Pin / Free-Pull | CAD Match]`.
2. **Bước 2A (Tab 1 — `Flatten → SubDFlatPad`):**
   - Chọn cụm mặt hoặc đỉnh trên vỏ Sub-D (khuyên chọn cụm `>= 2×2` mặt cho đế bắt ốc).
   - Chọn mặt phẳng chiếu đích: **`Best-Fit Plane` (mặc định)**, `Align X / Y / Z`, hoặc click 1 `DatumPlane / FitPlane STL` trên 3D/Tree.
   - Bật checkbox **`Tag as SubDFlatPad (Keep Flat Through Convert)`** (mặc định `ON`) và bấm **`✓ Apply Flatten`** → cụm mặt ép phẳng đạt `<= 0.01 mm`, tô phủ màu xanh lam kỹ thuật, viền ranh giới được tự gắn `edgeBoundaryTag` để không bị trộn vào mặt cong khi Pack B-Rep.
3. **Bước 2B (Tab 2 — `Pin / Free-Pull` cho `UC3` Widebody):**
   - Chọn chế độ cọ/gán: **`Pin (Fit to Scan — Tím)`** | **`Free-Pull (Ignore ShrinkWrap — Xanh lơ)`** | **`Clear (Normal)`**.
   - Click/quét hoặc dùng vùng đang chọn rồi bấm **`Apply Zone`** → các đỉnh `Pin` hiển thị chấm tròn **tím đậm**, các đỉnh `Free-Pull` hiển thị chấm **xanh lơ vòng rỗng**; thanh thống kê Card báo `Pin: 84 verts · Free-Pull: 142 verts`.
4. **Bước 2C (Tab 3 — `CAD Match G0/G1`):**
   - Slot 1: Chọn chuỗi cạnh biên hở của Sub-D (`SubDEdge`).
   - Slot 2: Click cạnh hoặc mặt CAD đích (`BRepEdge / BRepFace` — `SubDCagePicker` tự khóa `ScanMeshTriangle` chống bấm nhầm scan nền!).
   - Chọn cấp liên tục **`G0 (Position <= 0.05 mm)`** hoặc **`G1 (Tangent <= 1.0°)`**, nhập `Tangent Strength (0.5..2.0, mặc định 1.0)`, bật tùy chọn **`Delete & Knit on Finish`** nếu muốn khâu liền thành 1 Solid khi bấm Finish → bấm **`✓ Match`** xem mũi tên tiếp tuyến xanh lá xác nhận khớp.
5. **Bước 3 (Kết thúc):** Mỗi lệnh Apply ghi 1 bước Local Cage Undo; nhấn `Esc` đóng Card quay về `SubDEditIdle`.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Pre-select cụm mặt/đỉnh/cạnh tự mở đúng tab phù hợp (`Face` → `Flatten`, `Border Edge` → `CAD Match` nếu có CAD ref); ở Tab 3 `CAD Match`, `SubDCagePicker` khóa 100% `ScanMeshTriangle`, chỉ mở `SubDEdge` + `BRepEdge/BRepFace`.
2. **Parameters & Defaults (`parameters_defaults`):**
   - `Flatten`: `targetPlane = BestFit | WorldX | WorldY | WorldZ | PickedPlane`, `tagAsSubDFlatPad = true`, `addSupportBorderCrease = false`, `flatnessTolMm = 0.01 mm`.
   - `Pin / Free-Pull`: `zoneKind = Pin | FreePull | Normal`, `pinWeight = 2.0` (hoặc `HardLock` cố định tuyệt đối), `freePullWeight = 0.0`, `transitionRingBlend = 1` (vòng đệm chuyển tiếp mượt `G²` giữa vùng Pin và Free-Pull).
   - `CAD Match`: `continuity = G1` (`G0 | G1`), `tangentStrength = 1.0` (`[0.2, 3.0]`), `flipTangent = false`, `deleteAndKnit = false`, `g0TolMm = 0.05 mm`, `g1TolDeg = 1.0°`.
3. **On-Canvas Affordances (`affordances`):** Mặt `SubDFlatPad` tô ánh lam phẳng `#0284C7` (`Photo Booth`) / `#38BDF8` (`Dark Sky`, `alpha 0.25`) + viền ranh giới nét liền; đỉnh `Pin` tô chấm tím `#9333EA`/`#C084FC` (`7 px`); đỉnh `Free-Pull` tô vòng tròn xanh lơ `#0891B2`/`#22D3EE`; `CAD Match` hiện chuỗi mũi tên tiếp tuyến xanh lá tại biên khớp và nhãn số `Max G0: 0.018 mm · Max G1: 0.34°`.
4. **Domain Math / Kernel / DFM (`math_protocol`):**
   - `Flatten`: Layer 1 `SubDTopologyOps::flattenToPlane(...)` chiếu PCA best-fit (hoặc plane chọn) cả cụm đỉnh chọn + ép phẳng vòng 1-ring tiếp tuyến để mặt giới hạn Catmull-Clark đạt độ phẳng thực `<= 0.01 mm`, gán `userRegionId = kRegionFlatPad` trong composite `faceBoundaryGroup` (`GB-SF-05`).
   - `Pin / Free-Pull`: lưu `pinnedVertices` và `freePullVertices` trên `SubDCage`, truyền trực tiếp vào ma trận trọng số $\omega_i$ của `ShrinkWrapSolver` (`GB-SF-08`).
   - `CAD Match`: Layer 2 `OcctCadBoundaryMatcher` lấy mẫu điểm & pháp tuyến trên `TopoDS_Edge/Face`, giải bài toán bình phương tối thiểu thưa (`Eigen::SparseLU`) trên chuỗi đỉnh biên và hàng 1-ring kề để đạt `G0 <= 0.05 mm`, `G1 <= 1.0°`; khi `Delete & Knit = true` thực thi `BRepBuilderAPI_Sewing` ở bước Convert.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Lưu `pinnedVertices`, `freePullVertices`, `flatPadRegionIds` và `cadMatchConstraints` (dùng `TopoRef v2` cho cạnh/mặt CAD đích) trong `.tcproj v3`; `SubDFlatPad` sống nguyên vẹn qua `Thicken`, `OcctPatchPacking`, và giữ ổn định lỗ `Hole Wizard M8` khi kéo vùng cong xung quanh `±8 mm` (`GB-SF-05`); toàn bộ toán tử Layer 1–2 hỗ trợ đồng nhất Desktop ↔ WASM (`TubeScript` `subd_flatten`, `subd_pin_zone`, `subd_cad_match`).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Chọn 2 mặt đối diện song song để `Flatten` → cảnh báo biến dạng mạnh và yêu cầu xác nhận trước khi ép (`RT-01`); `Flatten → SubDFlatPad` tạo mặt phẳng bắt Sketch quen thuộc giúp kỹ sư cơ khí truyền thống giảm rào cản (`RT-06`); đặt `Pin` và `Free-Pull` lên cùng 1 đỉnh → trạng thái mới tự thay thế trạng thái cũ (loại trừ lẫn nhau); `Delete & Knit` còn khe hở vượt `sewingToleranceMm` → phát cảnh báo `WARN_CAD_MATCH_GAP`, đánh dấu chấm vàng tọa độ khe, giữ riêng 2 body thay vì sinh Solid hỏng.

---

### 4.3. Gói `INS-SF-03` — Keep-Out Guard & Wheel Arch, Shrink Wrap, Inspection Strip & LIFO Event Isolation (`4` Function IDs: `F01..F04`)

---

#### `INS-SF-03 / F01` — `Keep-Out Guard`, `4 Wheel Arch Envelopes` (`Q4`) & `Auto Push-Out`
- **Disposition:** `UPGRADE` (`UP-SF-09`) | **Command ID & Shortcut:** `surf.keep_out` | Shortcut: `K` (bật/tắt Live Chassis Clearance Glow) | **Use-Case:** `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** *(Không có trong Power Surfacing gốc — Power Surfacing chỉ có `Reference Mesh` để hút vào, không có khái niệm vùng cấm đẩy ra cho khung/máy/bánh xe).*
  - **[Học từ CAD khác]:** Automotive Packaging Clearance Envelope (CATIA / Siemens NX Wheel House Envelope), Rhino/Grasshopper collision push.
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Nâng cấp cơ khí độc quyền **`UP-SF-09`** giải trọn vẹn nỗi lo cấn khung, cấn cục máy/pô/phuộc (`UC2`) và cấn lốp khi đánh lái hết cỡ + nhún giảm xóc (`UC3`): gom toàn bộ `ScanMesh` + `TubeFrame` + `SolidBody` đang bật **Keep-Out Shield** vào **`Unified Keep-Out ScanBvh`** (`< 5 ms`), tích hợp ngay trong Wave 1 bộ sinh tham số **`4 Wheel Arch Envelopes`** (`Q4`, `WheelArchEnvelopeBuilder < 200` dòng `.cpp` Layer 1: `OD`, `W`, `Bump`, `Rebound`, `Steer ±35°`), bật hiệu ứng **`Live Chassis Clearance Glow [K]`** phát sáng đỏ ngay nơi `dist - t < minClearance`, và cung cấp nút 1-click **`Auto Push-Out`** giải ngược stencil đẩy vỏ ra ngoài đạt `min(dist - t) >= minClearance` mà vẫn giữ mượt bề mặt!
- **Golden Benchmarks:** `GB-SF-06`, `GB-SF-08`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Đánh dấu vật cản Keep-Out):** Kỹ sư bật biểu tượng **Keep-Out Shield** trên Sidebar cho Khung ống (`TubeCutList`), cục máy/pô/phuộc (`SolidBodies` hoặc `Scans`), HOẶC bấm nút #13 **`Keep-Out Guard`** trên Ribbon rồi click chọn trực tiếp vật cản trong Viewport (`SubDCagePicker` tự khóa đỉnh Sub-D đang mở để không tự chọn chính mình).
2. **Bước 2 (Sinh `4 Wheel Arch Envelopes` cho `UC3` — `Q4`):** Trong mục **`Wheel Arch Envelopes`** trên Card `Keep-Out Guard`, bật `Enable 4 Wheel Envelopes`, chọn vị trí 2 trục bánh trước/sau (hoặc nhập `Wheelbase`, `Front/Rear Track`, `Hub Z`), nhập bộ thông số lốp/treo: `Tire OD` (mặc định `680.0 mm`), `Tire Width W` (`245.0 mm`), `Bump Travel` (`90.0 mm`), `Rebound Travel` (`70.0 mm`), `Front Steer Angle` (`±35.0°`, bánh sau `0.0°`), bấm **`Generate Envelopes`** → trong `< 15 ms`, 4 khối bao hành trình bánh xe hiển thị dạng wireframe bán trong suốt xanh lơ và tự nạp vào `Unified Keep-Out BVH`.
3. **Bước 3 (Theo dõi Live Chassis Clearance Glow `[K]` lúc đang nặn):** Nhấn **`K`** bất cứ lúc nào trong `SubDEditMode` → mọi vùng trên vỏ Sub-D có khoảng hở khả dụng $c_{\text{eff}} = d_{\text{BVH}} - t_{\text{inward}} < c_{\min}$ (mặc định $10.0\ \text{mm}$) lập tức phát sáng **Đỏ** (`< 0 mm` xuyên thấu) → **Cam** (`0..minClearance`) trong `< 5 ms`; pill trạng thái hiện `MinClr: -4.0 mm (18 verts)`.
4. **Bước 4 (Chạy `Auto Push-Out` 1-click):** Chỉnh `Min Clearance` (mặc định `10.0 mm`), giữ `Include Wall Thickness (t = 2.5 mm) = ON`, nhấn **`Auto Push-Out`** → bộ giải ngược stencil (`< 50 ms`) tự động đẩy mượt các đỉnh vi phạm + vùng đệm 1-ring ra hướng ngoài đạt $c_{\text{eff}} \ge 9.95\ \text{mm}$ trong khi bảo toàn các đỉnh đang gắn `Pin` (nếu có); màu phát sáng đỏ lập tức chuyển sạch về màu vỏ bình thường!
5. **Bước 5 (Xác nhận hoặc Hủy):** Kết quả `Auto Push-Out` ghi 1 bước Local Cage Undo (`Ctrl+Z` hoàn tác tức thì); nhấn `Esc` đóng Card (vẫn có thể giữ `[K]` Glow sáng khi quay về `Edit Cage`).

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Đồng bộ 2 chiều giữa danh sách Selection Chips trong Card `Keep-Out Guard` với biểu tượng **Keep-Out Shield** trên `DualZoneSidebarPanel`; khi đang pick vật cản, chỉ mở `ScanMesh`, `SolidBody`, `TubeBody` và khóa 100% Sub-D đang chỉnh.
2. **Parameters & Defaults (`parameters_defaults`):** `minClearanceMm = 10.0 mm` (`[0.5, 100.0]`), `includeThickness = true` (tự lấy `t` từ `ThickenSpec`, mặc định `2.5 mm`), `pushOutSmoothWeight = 0.15` (`[0.02, 0.80]`), `respectPinnedVerts = true`, `glowEnabled = false` (`[K]`); `WheelArchEnvelopeSpec` (`Q4`): `tireOdMm = 680.0` (`[200, 1400]`), `tireWidthMm = 245.0` (`[60, 500]`), `bumpMm = 90.0` (`[0, 350]`), `reboundMm = 70.0` (`[0, 350]`), `frontSteerDeg = 35.0°` (`[0°, 55°]`), `rearSteerDeg = 0.0°` (`[0°, 25°]`), `wheelbaseMm = 2600.0`, `trackFrontMm = 1580.0`, `trackRearMm = 1600.0`.
3. **On-Canvas Affordances (`affordances`):** Vùng vi phạm phát sáng chuyển sắc Đỏ tươi `#DC2626` (`Photo Booth`) / `#EF4444` (`Dark Sky`, đâm xuyên `c_eff <= 0`) → Cam `#EA580C`/`#FB923C` (`0 < c_eff < minClearance`); 4 khối `Wheel Arch Envelopes` hiển thị wireframe xanh lơ `#0891B2`/`#22D3EE` (`alpha 0.14`) kèm trục bánh; pill trạng thái hiển thị `MinClr: +11.4 mm` (xanh) hoặc `MinClr: -4.0 mm` (đỏ).
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `KeepOutClearanceEngine` + `WheelArchEnvelopeBuilder` (`< 200` dòng `.cpp` thuần C++/Eigen, quét bao hình trụ lốp theo tích Descartes lưới góc lái $\theta \in [-\theta_{\text{steer}}, +\theta_{\text{steer}}]$ × hành trình nhún $z \in [-z_{\text{rebound}}, +z_{\text{bump}}]$ → dựng lưới bao kín `< 15 ms` sai số `<= 0.5 mm`); truy vấn `Unified Keep-Out ScanBvh` đạt `< 5 ms` (cứng `< 10 ms`); `Auto Push-Out` giải hệ phương trình thưa cục bộ theo stencil mặt giới hạn để đẩy $c_{\text{eff}} = d_{\text{BVH}}(\mathbf{P}_v) - t \ge c_{\min} - 0.05\ \text{mm}$ mà không sinh lật mặt (`GB-SF-06`); nối trực tiếp thành Oracle cho AI Co-Pilot `VerifierLoop`.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Lưu `KeepOutRefs` + `WheelArchSpecs` + `minClearanceMm` vào `.tcproj v3`; `Auto Push-Out` ghi 1 bước Local Cage Undo; hỗ trợ đầy đủ `TubeScript` Desktop & WASM.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Thông số bánh xe phi vật lý (`OD <= 0`, `W <= 0`, `|Steer| > 55°`, `Bump < 0`, `NaN/Inf`) → chặn sạch với `ERR_INVALID_WHEEL_ARCH_PARAMS`, `0` mutation; vỏ bị kẹp giữa 2 vật cản Keep-Out ở 2 phía đối diện (không có lối thoát thỏa cả 2) → đẩy tới giới hạn tối đa an toàn không tự cắt, phát `WARN_PUSHOUT_PINCHED` kèm danh sách đỉnh còn thiếu bao nhiêu `mm`; phát `WARN_KEEPOUT_CLEARANCE` khi còn vùng vi phạm.

---

#### `INS-SF-03 / F02` — `Shrink Wrap` (`L0 / L1`, `Smooth ↔ Fit`, Tôn Trọng `Pin / Free-Pull` & Loại Trừ Vành Lỗ Scan)
- **Disposition:** `UPGRADE` (`UP-SF-05`, `UP-SF-11`) | **Command ID & Shortcut:** `surf.shrink_wrap` | **Use-Case:** `UC1`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.88–90, tr.99, tr.115–116 (`Shrink Wrap` giải ngược mặt giới hạn Catmull-Clark chống co rút vào trong, `Bake into Offset L1`, `Clear Shrink Wrap`, `Show Ref. Mesh On Conversion`).
  - **[Học từ CAD khác]:** QuickSurface `Freeform Fit` thanh trượt `Smoothness ↔ Accuracy`.
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Nâng cấp `ShrinkWrapSolver` (đã đạt `Interior RMS = 0.126–0.130 mm`, `P95 = 0.052 mm` trên `PG1_aligned.stl`) với 3 cơ chế sản xuất thực chiến: **(1)** phân tầng tốc độ rõ ràng **`L0 Interactive (~0.4 s)`** vs **`L1 Detail Bake (~2–4 s)`** (chạy worker có thanh tiến trình & `Cancel`, Web Lite tự ghim `L0`); **(2)** tôn trọng tuyệt đối mặt nạ vùng **`Pin (tím, ω=2.0)` vs `Free-Pull (ω=0.0)`** cho bài toán độ widebody (`UC3`, `GB-SF-08`); và **(3)** tự động loại trừ lực hút quanh vành lỗ scan `interiorHoleRimPoints` (`1.5 mm`) để mặt tự bắc cầu trơn không tụt xuống hốc lỗ (`RT-03`).
- **Golden Benchmarks:** `GB-SF-01`, `GB-SF-08`, `GB-SF-12`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Kích hoạt):** Trong `SubDEditMode` (khi tài liệu có Scan ROI hoặc Reference Mesh), bấm Hero #14 **`Shrink Wrap`**. Hệ thống tự động gợi ý bật kèm `Heatmap [H]` trên `SurfaceInspectionStrip` để thấy ngay bản đồ sai số mm trước và sau khi hút.
2. **Bước 2 (Thiết lập thông số trên Floating Card `Shrink Wrap`):**
   - Chọn cấp độ: **`L0 Interactive (~0.4 s)`** (giữ nguyên số mặt control cage — phù hợp chỉnh lặp nhanh & Web Lite) hoặc **`L1 Detail Bake (~2–4 s)`** (chia 1 cấp offset ôm chi tiết cao cho `UC1 / UC3` sản xuất).
   - Kéo thanh trượt **`Smooth ↔ Fit`** (`0.00` rất mượt kháng sóng nhựa ↔ `0.50` cân bằng mặc định ↔ `1.00` bám sát tối đa).
   - Kiểm tra các công tắc bảo vệ mặc định ON: **`Respect Pin / Free-Pull Zones`**, **`Exclude Kept Scan Holes (1.5 mm)`**, **`Respect Live Symmetry G¹`**, **`Show Ref. Mesh On Conversion`**.
   - Chọn `Max Search Distance` (mặc định `15.0 mm`) & `Max Normal Angle` (`60°`).
3. **Bước 3 (Chạy & Theo dõi Tiến trình):** Click **`Run Shrink Wrap`** → worker chạy (`0.4 s` ở `L0` / `2–4 s` ở `L1`, có nút `Cancel` tức thì). Ngay khi hoàn tất, `Heatmap [H]` và HUD cập nhật tức thì: ví dụ `Interior RMS: 1.81 → 0.126 mm · P95: 0.052 mm · Max: 0.41 mm`.
4. **Bước 4 (Chốt hoặc Gỡ sạch về `L0`):**
   - Nếu vừa ý: bấm **`✓ Apply`** (`Enter`) ghi 1 bước Local Cage Undo.
   - Nếu phát hiện vùng đỏ cục bộ cần thêm 1 edge loop: bấm **`Clear Shrink Wrap`** để khôi phục tức thì cage trước khi Bake `L1`, chèn thêm loop rồi chạy lại!
   - Nhấn `Esc` hủy preview chưa Apply và trở về `SubDEditIdle`.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Hoạt động trên toàn bộ `SubDCage` đang mở (tự đọc `pinnedVertices`, `freePullVertices` từ cage và `interiorHoleRimPoints` từ `Active Scan ROI`); đồng bộ trực tiếp thống kê sai số lên `SurfaceInspectionStrip` HUD.
2. **Parameters & Defaults (`parameters_defaults`):** `level = L0` (`L0 Interactive | L1 Detail Bake`, WASM mặc định `L0`), `smoothFitRatio = 0.50` (`[0.0, 1.0]`), `maxIterations = 5` (`L0`) / `level1Iterations = 3` (`L1`), `samplesPerFaceAxis = 3`, `maxNormalAngleDeg = 60.0°` (`[20°, 85°]`), `maxSearchDistMm = 15.0 mm` (`[2.0, 100.0]`), `holeRimExcludeRadiusMm = 1.5 mm` (`[0.0, 10.0]`), `respectPinFreePull = true`, `respectSymmetryG1 = true`, `solverKind = ConjugateGradient` (`ConjugateGradient | SparseLU`), `showRefMeshOnConversion = true`.
3. **On-Canvas Affordances (`affordances`):** Thanh tiến trình vòng lặp (`Iter 3/5 · RMS 0.14 mm`) trên Card (tối ưu độ tương phản nền sáng `Photo Booth` & nền tối `Dark Sky`) + nút `Cancel`; tự bật xem trước `Heatmap [H]` (LUT 5 dải) kèm đường viền vùng `Pin` (tím `#9333EA`/`#C084FC`) và `Free-Pull` (xanh lơ `#0891B2`/`#22D3EE` nét đứt) để kỹ sư thấy rõ vùng nào bị hút, vùng nào giữ tự do.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `ShrinkWrapSolver::solve(...)` (`EIGEN_MPL2_ONLY`: `ConjugateGradient` warm-start hoặc `SparseLU`), tiền tính `AtA_const`, làm mượt tiếp tuyến `kWTanUmbrella = 0.04`, trust-region theo chiều dài cạnh cục bộ + backtracking chống lật mặt `isFaceStepSafe`; đảm bảo trên `PG1_aligned.stl` `Interior RMS <= 0.15 mm` (`GB-SF-01`), trên widebody `UC3` vùng `Pin` đạt `RMS <= 0.15 mm` trong khi đỉnh vòm `Free-Pull` lệch không quá `|Δ_apex| <= 1.0 mm` (`GB-SF-08`).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Lưu `ShrinkWrapSpec` và snapshot pre-bake `L0` trong phiên edit (hỗ trợ `Clear Shrink Wrap`); khi Apply đẩy 1 bước Local Cage Undo; chạy đồng nhất trên Desktop và WASM (`GB-SF-12`).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Toàn bộ cage nằm xa scan quá `maxSearchDistMm` (`validSamples == 0`) → không làm nổ ma trận, giữ nguyên cage và cảnh báo rõ *"Không có điểm scan trong bán kính tìm kiếm 15 mm"*; vùng đỉnh `Free-Pull` miễn 100% lực hút; các vòng lỗ `Keep Selected Holes` kích hoạt `INFO_HOLES_PRESERVED` (`RT-03`); bấm `Cancel` giữa lúc giải hủy gọn worker không sửa cage gốc.

---

#### `INS-SF-03 / F03` — `SurfaceInspectionStrip` 5 Nút Đáy-Giữa (`Tab / H / Z / T / Draft`) + Mutual Exclusion Với `SheetMetalFoldSimBar`
- **Disposition:** `UPGRADE` (`UP-SF-05`, `UP-SF-12`) | **Command ID & Shortcut:** `surf.inspect.box_smooth` (`Tab`), `surf.inspect.heatmap` (`H`), `surf.inspect.zebra` (`Z`), `surf.inspect.topo_thicken` (`T`), `surf.inspect.draft_angle` | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.11 & tr.23 (`Viewing Panel`: `Control / SubD / Box / Smooth`), tr.34 (`SubD Checker`: non-manifold, valence, self-intersection), tr.79 & tr.82 (`Zebra Stripes`, `Curvature`), tr.116–118 (`Distance` signed color map).
  - **[Học từ CAD khác]:** QuickSurface Accuracy Analyzer (HUD số `RMS / P95 / Max` live), Rhino Analysis (`Zebra` + `Draft Angle Analysis` cho làm khuôn composite/ép nhựa — giải quyết triệt để nỗi đau `PP-09` "mù chất lượng bề mặt").
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Gom gọn 5 công cụ kiểm định chất lượng bề mặt thành 1 thanh nổi **5 nút duy nhất (`~325 × 30 px`)** neo cố định ở **Đáy-Giữa Viewport** (`y = h - 42`, `x >= 110`, không làm phình Ribbon 17 nút), bổ sung **`Live Draft Angle Map`** (Đỏ `< 0°` / Vàng `0..2°` / Xanh `>= 2°`, `UP-SF-12`), tích hợp chẩn đoán đỉnh `clamped` đỏ vào nút `Topo/Thicken [T]`, tự động khóa **Mutual Exclusion cứng** với `SheetMetalFoldSimBar` (`SheetMetalTriViewController::toggleFoldSim(false)` khi vào `SubDEditMode`), và bảo vệ phím `[Tab]` chỉ đổi `Box ↔ Smooth` khi `!hasActiveGhostPreview()` (không đụng Ghost Accept của AI Co-Pilot).
- **Golden Benchmarks:** `GB-SF-02`, `GB-SF-10`, `GB-SF-UI-01`, `GB-SF-UI-02`, `GB-SF-NEG-01`, `GB-SF-NEG-03`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Tự động xuất hiện khi vào `SubDEditMode`):** Ngay khi mở phiên `SubDEditMode`, `SurfaceInspectionStrip` xuất hiện mượt ở đáy-giữa Viewport (đồng thời ẩn `SheetMetalFoldSimBar` nếu đang mở), gồm 5 nút toggle nhỏ kèm 1 pill chỉ số thích ứng bên cạnh.
2. **Bước 2 (Chuyển đổi `Box ↔ Smooth [Tab]`):** Nhấn **`Tab`** (hoặc click nút 1 `Box/Smooth`) để chuyển tức thì (`< 4 ms`) giữa chế độ lồng đa giác thô **Box Cage** (dễ bắt đỉnh gập/xoắn) và bề mặt giới hạn **Smooth Limit** (mặc định, kết hợp khung dây mờ control cage).
3. **Bước 3 (Bật `Deviation Heatmap [H]` + HUD `RMS / P95 / Max`):** Nhấn **`H`** (hoặc click nút 2) → phủ thang màu 5 dải có dấu theo `SignedDeviationMap` lên bề mặt giới hạn (`Xanh dương < -0.5 mm` → `Xanh lơ` → `Xanh lá ±0.15 mm đạt chuẩn` → `Vàng` → `Đỏ > +0.5 mm`), bật thanh chú giải màu dọc mép phải và pill HUD đọc live: **`RMS 0.126 mm · P95 0.052 mm · Max 0.41 mm`** (tách riêng vùng Interior khỏi mép crop!).
4. **Bước 4 (Bật `Zebra Stripes [Z]`):** Nhấn **`Z`** (hoặc click nút 3) → phủ shader phản xạ sọc đen–trắng Class-A trên VTK (`>= 60 FPS` desktop); click mũi tên nhỏ hoặc `RMB` trên nút `Z` cho phép đổi mật độ sọc (`Fine / Medium / Coarse`) và hướng sọc (`Horizontal / Vertical`).
5. **Bước 5 (Bật `Topo / Thicken Pre-Check [T]`):** Nhấn **`T`** (hoặc click nút 4) → chạy kiểm tổng hợp và tô sáng ngay trên Viewport: **cạnh hở** (cyan), **đỉnh EV kỳ dị** (vàng, `valence != 4`), **mặt gập / tự cắt** (đỏ chớp — `ERR_SUBD_SELF_INTERSECT`), và **đỉnh bị kẹp `Thicken < 70% t`** (đỏ đậm — `WARN_THICKEN_CLAMPED`), pill HUD hiện `EV: 4 · SelfInt: 0 · Clamped: 0`.
6. **Bước 6 (Bật `Draft Angle Map` cho khuôn carbon/ép nhựa `UC3`):** Click nút 5 **`Draft`** → chọn hướng rút khuôn (`+Z` mặc định / `-Z` / `+X` / `+Y` / `Picked Plane Normal`) và góc tối thiểu (`minDraft = 2.0°`) → tô phủ 3 màu dứt khoát **Đỏ (`< 0°` Undercut — `WARN_DRAFT_UNDERCUT`)**, **Vàng (`0°..2°` Cận ngưỡng)**, **Xanh lá (`>= 2°` An toàn)** kèm `%` diện tích an toàn trên pill HUD.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Các chế độ tô bề mặt (`Heatmap [H]`, `Zebra [Z]`, `Draft`) hoạt động theo quy tắc **radio-toggle lẫn nhau** (bật chế độ màu mới tự tắt chế độ màu cũ để không loạn LUT), trong khi `Box/Smooth [Tab]` và `Topo/Thicken [T]` (lớp wireframe/marker) có thể kết hợp tự do với bất kỳ chế độ màu nào!
2. **Parameters & Defaults (`parameters_defaults`):** `viewMode = SmoothWithCage` (`Box | SmoothWithCage | SmoothClean`), `heatmapRangeMm = ±0.50 mm` (`±0.2 | ±0.5 | ±1.0 | ±2.0 mm`), `heatmapGreenTolMm = ±0.15 mm`, `zebraDensity = Medium` (`8 | 16 | 32` sọc), `zebraOrientation = Horizontal | Vertical`, `draftPullDir = +Z` (`±X | ±Y | ±Z | CustomPlane`), `draftMinAngleDeg = 2.0°` (`[0.5°, 10.0°]`).
3. **On-Canvas Affordances (`affordances`):** Thanh nổi gọn `~325 × 30 px` bo tròn, neo Đáy-Giữa (`y = h - 42`, `x >= 110`), nền bán trong suốt chuẩn `Photo Booth` (`#FFFFFF/92%`) & `Dark Sky` (`#1E293B/92%`), **0 px²** chồng lấn `HeadsUpPill`, `ViewCube`, `FloatingCommandCard`, `EngineeringStatusBarV2` và Co-Pilot Ghost Bar (`GB-SF-UI-02`).
4. **Domain Math / Kernel / DFM (`math_protocol`):** `Zebra` & `Draft Angle` tính trực tiếp từ pháp tuyến của `SubDFastTessellator` (`< 4 ms`, công thức $\alpha_{\text{draft}} = \arcsin(\text{clamp}(\hat{\mathbf{n}}\cdot\hat{\mathbf{d}}_{\text{pull}}, -1, 1))\cdot 180^\circ/\pi$, sai số `<= 0.05°`, `GB-SF-10`); `SignedDeviationMap` chạy song song `oneTBB` debounced `60 ms` trên `ScanBvh`; `Topo/Thicken` kết hợp kiểm 1-ring + BVH self-intersection + `SubDCageThickener::clampedVertexIndices`.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Chế độ hiển thị kiểm tra là trạng thái nhìn chỉ đọc (`0` ghi vào Undo Stack, `0` làm bẩn tài liệu); ghi nhớ preset `Draft Pull Direction` và `Heatmap Range` trong phiên làm việc; Mutual Exclusion cứng với `SheetMetalFoldSimBar`; các hàm tính `SignedDeviationMap`, `DraftAngle` và `TopoCheck` nằm ở Layer 1 (`SubDCore`) tái dùng trực tiếp trên Web Lite WASM (`TubeScript` inspect query) với giao diện Strip thuộc Desktop UI.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Nhấn `Tab` khi đang có AI Co-Pilot Ghost Preview → nhả pass-through cho Co-Pilot Accept Ghost, không đổi Box/Smooth; bật `Heatmap [H]` khi dự án chưa có Scan nào → hiện thông báo nhẹ *"Chưa có Reference Scan để đo sai số"* thay vì tô rác; bật `Draft` phát hiện mặt `< 0°` → gắn `WARN_DRAFT_UNDERCUT` rõ ràng trên pill.

---

#### `INS-SF-03 / F04` — Quy tắc Phím tắt 0% Xung đột, Cách ly Sự kiện LIFO & `SubDCagePicker` (`SelectionArbitrator` 17-bit)
- **Disposition:** `ADAPT_INTENTIONAL` | **Command ID & Shortcut:** `SurfaceSubDEventFilter` (LIFO outermost tại `SolidWorksInspireWiring.cpp:540+`), `SubDCagePicker`, `SelectionArbitrator` (`kAllCategories = 0x1FFFFu`), `Esc` 4 nấc an toàn | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.12, tr.17–22, tr.24–27 (`Hot Keys and Shortcuts` tr.24 với phím `A` Additive, tách riêng bộ chọn V/E/F trong phiên edit Sub-D).
  - **[Học từ CAD khác]:** Plasticity / Blender modal hotkey scoping (phím chỉnh lưới chỉ sống bên trong Edit Mode).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Giải quyết triệt để **4 bộ chặn sự kiện sống** đã phát hiện khi kiểm toán mã nguồn (`RepeatLastCommandTracker`, `Instant3DAndGestureEvents`, `MainWindow::hasActiveWorkbenchTool()` bị khóa `380` dòng, `StageB2SolidDatumWiring`) cùng `QShortcut(Qt::Key_Escape)` tại `MainWindowWorkbenchWiring.cpp:415` mà **không sửa 1 dòng nào của `src/app/MainWindow.cpp` (`== 380`)**: cài `installSurfaceSubDUi(...)` ở dòng cuối tuyệt đối `SolidWorksInspireWiring.cpp:540+` để `SurfaceSubDEventFilter` nằm ngoài cùng LIFO trên `qApp` và `VTKViewerWidget`, ép **Pass-Through 100%** cho toàn bộ phím điều hướng/lõi TubeCAD (`MMB`, `1/2/3/0/R/Space`, `Ctrl+1..8`, `X/P/S/Ctrl+Shift+P/D/F9/Ctrl+K/Ctrl+Z/Y/Ctrl+S/Ctrl+O/Ctrl+Shift+O`), tự tắt `Instant3D` & `SheetMetalFoldSimBar`, chặn `MouseMove` hover cam nền & `RMB Drag` 8-Way Gesture, nhả pass-through tuyệt đối cho `QLineEdit / QDoubleSpinBox / IME` và các overlay Shell đang mở (`CommandFinderPopup`, `SpacebarOrientationOverlay`, `ConfirmPill`), và áp **quy tắc `Esc` 4 nấc không bao giờ thoát ngầm `SubDEditMode`**!
- **Golden Benchmarks:** `GB-SF-NEG-04`, `GB-SF-UI-01`, `GB-SF-UI-02`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Tự động kích hoạt khi vào `SubDEditMode`):** Hệ thống bật cờ `m_subDEditActive = true` trên `SurfaceSubDEventFilter`, tự động vô hiệu `Instant3D`, ẩn `SheetMetalFoldSimBar`, và nạp mask ưu tiên vào `SubDCagePicker`.
2. **Bước 2 (Điều hướng Camera & Phím lõi Pass-Through 100%):** Kỹ sư xoay/pan/zoom bằng `MMB / Ctrl+MMB / Shift+MMB / Wheel`, chuyển hướng nhìn `1 / 2 / 3 / 0 / R / Ctrl+1..8 / Space`, tìm lệnh `[S]` / `Ctrl+Shift+P`, gọi AI Co-Pilot `[Ctrl+K]`, lưu `[Ctrl+S]`, mở dự án `[Ctrl+Shift+O]`, nhập STL `[Ctrl+O]` — toàn bộ hoạt động nguyên bản 100% không có bất kỳ khác biệt hay xung đột nào.
3. **Bước 3 (Dùng Phím Sub-D không bị cướp sự kiện):**
   - Nhấn `4 / 5 / 6 / 7` chuyển lọc `Any / V / E / F` → `Instant3D` đã tắt nên không nuốt phím số.
   - Nhấn `Enter` xác nhận thao tác kéo/nhập số hoặc bấm `Enter` lúc rảnh (`SubDEditIdle`) → bị `SurfaceSubDEventFilter` xử lý/nuốt gọn, **không** kích hoạt `RepeatLastCommandTracker` lặp nhầm lệnh Solid cũ!
   - Di chuột khắp Viewport → chặn `MouseMove` xuống `SolidWorksViewportInteraction` (trừ lúc giữ `MMB`) nên **0%** xảy ra lỗi hover sáng cam nhấp nháy các Datum/Face nền.
   - Nhấn `RMB` (kể cả lỡ rê chuột `>= 14 px`) → chặn `8-Way Mouse Gesture`, luôn mở gọn menu ngữ cảnh Sub-D (`Subdivide / Dissolve / Partial Loop / Flip Normals`).
4. **Bước 4 (Gõ số & Tiếng Việt IME trong Card):** Khi con trỏ focus vào `QLineEdit`, `QDoubleSpinBox`, `QMenu` hay `QDialog` (vd gõ tên tấm `"Ốp hông phải"` hoặc số `12.5`), bộ lọc tự động nhả pass-through 100% — không cướp phím `A/W/C/B/M/4..7`.
5. **Bước 5 (Thoát an toàn bằng `Esc` 4 nấc):**
   - Nhấn `Esc` lần 1: Hủy thao tác kéo Gizmo / nét cọ / ô nhập `mm` đang dở dang.
   - Nhấn `Esc` lần 2: Thoát sub-tool hiện hành (`Quad Draw`, `Crease`, `Loop/Knife`, `Keep-Out`...) về `SubDEditIdle`.
   - Nhấn `Esc` lần 3: Bỏ chọn toàn bộ đỉnh/cạnh/mặt đang chọn.
   - Nhấn `Esc` lần 4, 5...: **Giữ nguyên phiên `SubDEditMode`** (hiển thị gợi ý nhẹ ở Status Bar: *"Dùng ✓ Finish hoặc ✕ Cancel trên Ribbon để thoát phiên Sub-D"*), bảo vệ 100% công sức nặn khỏi bấm `Esc` quá tay!

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Mở rộng `SelectionCategory` (`SelectionArbitrator.h:12-38`) thêm `SubDVertex = 1u << 14` (Tier 2), `SubDEdge = 1u << 15` (Tier 3), `SubDFace = 1u << 16` (Tier 4), `kAllCategories = 0x1FFFFu`; `SubDCagePicker` ép đúng bảng mask 4 ngữ cảnh (`Edit/Crease/Loop/Bridge/Flange`: chỉ T1–T4; `QuadDraw/ROI`: T2–T3 + Scan T5; `Flatten/CAD Match`: SubD + Datum/BRep, khóa Scan; `KeepOut`: Scan/Solid/Tube, khóa SubD).
2. **Parameters & Defaults (`parameters_defaults`):** Toàn bộ phím Sub-D (`Tab`, `4/5/6/7`, `W`, `A`, `G`, `C`, `B`, `M`, `K`, `H`, `Z`, `T`, `Shift`, `Alt+Wheel`, `Enter`, `Del`, `Ctrl+Del`, `Esc`) chỉ hoạt động khi `isInSubDEditMode() == true`; phím `1/2/3/0/R/Space/F/Alt+LMB` tuyệt đối cấm ghi đè.
3. **On-Canvas Affordances (`affordances`):** Status Bar hiển thị nhanh thanh phím tắt theo sub-tool đang bật (vd `[4-7] Filter · [W] Normal · [A] Additive · [Shift] Relax · [G] Magnet · [Tab] Box/Smooth`) tối ưu độ tương phản chữ trên cả `Photo Booth` (`#334155` trên `#F8FAFC`) lẫn `Dark Sky` (`#CBD5E1` trên `#0F172A`), và gợi ý khi nhấn `Esc` ở nấc 4.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 3–4 (`SurfaceSubDEventFilter` + `SubDCagePicker`); kiểm chứng đăng ký cuối `wireSolidWorksInspirePackages` (`SolidWorksInspireWiring.cpp:540+`) bảo đảm thứ tự LIFO ngoài cùng trên `QApplication` & `VTKViewerWidget`; `MainWindow.cpp == 380` dòng bất biến (`0` thay đổi).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Desktop-only Qt Event Filter (Web Lite xử lý phím trên DOM canvas độc lập theo cùng bảng phím không xung đột); khi thoát `SubDEditMode` (`✓ Finish` hoặc `✕ Cancel`), lập tức gỡ trạng thái chặn sự kiện và khôi phục trạng thái `Instant3D` trước đó của người dùng; `0` ghi Undo, `0` rò rỉ bộ lọc sau khi đóng tài liệu.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Chặn cả `QEvent::ShortcutOverride` lẫn `QEvent::KeyPress` cho phím Sub-D & `Esc` (ngăn `QShortcut(Qt::Key_Escape)` tại `MainWindowWorkbenchWiring.cpp:415` gọi nhầm `MainWindow::onEscapePressed()` làm thoát mất công chỉnh sửa — bảo vệ `RT-06` & `RT-08`); tự động nhả pass-through khi `activePopupWidget() != nullptr || activeModalWidget() != nullptr`, khi các overlay Shell (`CommandFinderPopup [S]`, `SpacebarOrientationOverlay [Space]`, `ConfirmPill [D]`) đang mở, hoặc khi `QApplication::focusWidget()` là `QLineEdit / QDoubleSpinBox / IME`; khi AI Co-Pilot Ghost đang mở thì `Tab` nhả cho Co-Pilot Accept (`GB-SF-NEG-04`).

---

### 4.4. Gói `INS-SF-04` — Diagnostic Thicken, Async Convert, Trim/Split, Fairing Boss, Persistence/STEP & DEFER Wave 2 (`7` Function IDs: `F01..F07`)

> **Mốc Kiểm chứng `[P5-SPIKE-GATE]` (`Q5`) — ĐÃ ĐÓNG CỔNG (`PASSED` — `2026-12-05`):** Spike Headless **`P5`** (`OcctSurfaceTrimSplitOps` trong `libs/TubeCAD.SurfaceBRep/`) đã **100% PASS** (`SurfaceTrimSplitP5Test` CTest `#137`, gồm `23/23` ca đối kháng `[P5-5]`, `7/7` file `.step` mở kiểm chứng trực quan sạch trên SolidWorks, `0` cạnh 6-pole, `MainWindow.cpp == 380`, `check_guardrails.ps1` `0` vi phạm / `997` file; chi tiết tại [`2026-12-05-surface-spike-p5-trim-split-report.md`](../reports/2026-12-05-surface-spike-p5-trim-split-report.md)). **4 sự thật đo thực nghiệm từ Spike `P5`** đã được tích hợp cứng vào `INS-SF-04/F03` & `F04` bên dưới trước khi mở review hồ sơ Inspire `INS-SF-01..04`:
> 1. **Hạ ngưỡng đẩy Worker nền Tầng 4 (progress + `Cancel`):** Áp dụng cho **MỌI `Solid` (`> 50` faces) hoặc `Shell > 200` faces** (đo thực tế trên OCCT 7.9.0 Release: Master `62f` = `1.00–2.33 s`; `PG1 ROI B 2,582f` = `29.4 s` Trim / `77.2 s` Split; `PG1 ROI A 3,082f` = `51.7 s` Trim / `84.0 s` Split); lúc kéo/sửa Sketch 2D chỉ hiển thị **preview 2D/mesh nhanh (`< 50 ms`)**.
> 2. **Ưu tiên truyền đường cong giải tích (`Line / Arc / Circle / Ellipse`)** từ Sketch 2D sang `OcctCutStripBuilder` (đo thực nghiệm tăng tốc **`2.1×`** từ `2.09 s → 1.00 s` trên Master, `77.4 s → 51.7 s` trên `PG1 ROI A`, và giảm **`2.8×`** dung lượng STEP từ `1.14 MB → 400 KB`).
> 3. **Bảng `panelUid` trên Card `Split Panels` đọc ĐỘNG theo `SplitPanelsResult::panels`:** Tuyệt đối không giả định cứng `N_panels == N_curves + 1` vì trên vỏ lõm thật `PG1 ROI B`, `2` đường chữ T tách ra **`4` tấm Solid hợp lệ** (`BRepCheck == Valid`, `0` sliver, khe chuẩn `4.0000 mm` ở cả 4 cặp vách).
> 4. **Chiến lược Bo mép (`Soft Bevel` vs OCCT Fillet cạnh cắt):** Giữ **`Soft Bevel (Crease 2.5) / Rounded`** của `SubDCageThickener` làm bo mép mặc định tin cậy **100%** cho vỏ scan mật độ dày (`~3,000` faces, do đường cắt sượt góc patch NURBS có thể sinh 1 mặt biên hợp lệ rất nhỏ `0.0007 mm²` khiến OCCT Fillet hậu kỳ trả `isDone = 1` nhưng `BRepCheck = 0`); dành **OCCT Fillet cạnh cắt** cho vỏ **Master sạch** (`800 × 400 mm` **PASS `10/10` cạnh `R = 0.8 mm`**, `BRepCheck == Valid`, `V = 454,918 mm³`).

---

#### `INS-SF-04 / F01` — `Diagnostic Thicken` (Red-Flag Clamped `< 70% t` + `Soft Bevel/Rounded/Flat` + `Mold Clearance Offset`)
- **Disposition:** `UPGRADE` (`UP-SF-06`, `UP-SF-12`) | **Command ID & Shortcut:** `surf.thicken` | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.75 (`Sub-D Thicken` tạo vỏ kín ngay ở tầng Sub-D control cage trước khi convert sang NURBS để né phần lớn lỗi B-Rep `ThickSolid`).
  - **[Học từ CAD khác]:** SolidWorks / Rhino community wishlist (*Thickenability / Min-Radius Red-Flag* trước khi bấm nút — giải nỗi đau số 1 toàn ngành `PP-01`), Automotive Composite Tooling *Mold Clearance Offset*.
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Nâng cấp `SubDCageThickener` (`~25 ms` đã kiểm chứng trên `PG1`) với 4 nâng cấp cốt lõi: **(1) Red-Flag Clamped Pre-Check:** xuất trực tiếp `clampedVertexIndices` & `perVertexThicknessMm` và tô đỏ chói ngay đỉnh bị kẹp `t_local < 0.7 * t` (`WARN_THICKEN_CLAMPED`) **trước** khi Convert (`RT-04`, `GB-SF-NEG-01`); **(2) 3 Kiểu Viền chống lỗi Fillet Gate 6B:** **`Soft Bevel (Crease 2.5)`** *(mặc định khuyên dùng)*, **`Rounded (G¹/G²)`**, và **`Flat (Hard 100%)`**; **(3) `Mold Clearance Offset` (`-0.3 .. -1.0 mm`):** dịch chuẩn mặt sơn ngoài cho lớp phủ sợi carbon/gelcoat mà không cần sửa cage (`UP-SF-12`, `GB-SF-10`); **(4) Bảo toàn Composite `faceBoundaryGroup` & `edgeBoundaryTag`** để `SubDFlatPad` và `SubDFlange` không bị mất sau Thicken!
- **Golden Benchmarks:** `GB-SF-05`, `GB-SF-10`, `GB-SF-12`, `GB-SF-NEG-01`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Kích hoạt):** Trong `SubDEditMode` trên một cage mặt hở (`isOpenManifold == true`), bấm Hero #15 **`Thicken Shell`**. Hệ thống lập tức chạy preview không phá hủy trong `~25 ms`.
2. **Bước 2 (Chỉnh chiều dày, hướng & kiểu viền trên Floating Card):**
   - Nhập **`Wall Thickness (t)`** (mặc định **`2.50 mm`** cho `UC1/UC2`, `3.00 mm` cho `UC3`; miền `0.40..25.0 mm`), chọn hướng **`Inward (Mặt ngoài giữ chuẩn Class-A)`** (mặc định) hoặc **`Outward`**, có nút `⇄ Flip Direction`.
   - Chọn **`Rim Profile`**: **`Soft Bevel (Crease 2.5 — Khuyên dùng)`** | **`Rounded (G¹/G²)`** | **`Flat (Hard 100%)`**.
   - Nếu làm khuôn composite/carbon (`UC3`), nhập **`Mold Clearance Offset`** (mặc định `0.00 mm`; vd `-0.30 mm` lùi mặt vỏ vào `0.3 mm` để nhường lớp sợi carbon + keo).
3. **Bước 3 (Kiểm tra Cảnh báo Red-Flag Clamped TRƯỚC khi Convert — Chống `RT-04`):**
   - Card báo trực tiếp: `Min T: 2.48 mm · Mean T: 2.51 mm · Clamped Verts: 0` (badge xanh `Thicken Safe`).
   - Nếu có góc cong quá gắt `R < t` khiến `t_local < 0.7 * t`, Card bật banner vàng-đỏ **`WARN_THICKEN_CLAMPED (N verts)`**, Viewport tô **đỏ chói** đúng các đỉnh bị kẹp cùng nút **`[Locate Worst]`** phóng thẳng vào góc hẹp để kỹ sư giảm `t`, nới bo góc, hoặc chọn `Soft Bevel / Rounded` trước khi bấm Convert!
4. **Bước 4 (Xác nhận hoặc Tắt Thicken):** Nhấn `Enter` / **`✓ Apply Thicken`** để gắn `ThickenSpec` (có thể giữ dạng tham số không phá hủy trên `SubDSurfaceFeature` để sửa cage gốc thoải mái mà không phải chỉnh đồng thời vỏ trong/ngoài!); nhấn `Esc` hoặc `Remove Thicken` để trả về mặt hở nguyên bản.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Áp dụng lên toàn bộ open cage đang mở; cập nhật ngay badge chiều dày trên Feature Tree (`512q · t=2.5 mm`) và mục `Clamped: N` trên `SurfaceInspectionStrip [T]`.
2. **Parameters & Defaults (`parameters_defaults`):** `thicknessMm = 2.50 mm` (`[0.40, 25.0]`), `inward = true`, `rimProfile = SoftBevel` (`SoftBevel [rimCrease=2.5, flatRim=true]` | `Rounded [rimCrease=0.0, flatRim=false]` | `Flat [rimCrease=10.0, flatRim=true]`), `moldClearanceOffsetMm = 0.00 mm` (`[-5.0, +5.0]`), `maxEvenFactor = 2.0`, `enableTukeyFilter = true`, `enableSelfIntersectionGuard = true`, `clampWarnRatio = 0.70`.
3. **On-Canvas Affordances (`affordances`):** Vỏ ngoài màu xanh cyan `#0284C7` (`Photo Booth`) / `#38BDF8` (`Dark Sky`) bán trong suốt, vỏ trong màu lam sẫm `#1E40AF`/`#60A5FA`, viền rim tô vàng nhạt `#D97706`/`#FBBF24`; mọi đỉnh trong `clampedVertexIndices` phát điểm tròn đỏ `#DC2626`/`#F87171` (`9 px`) kèm callout `t = 1.15 mm < 70%`; nút `[Locate Worst]` quay camera thẳng tới điểm mỏng nhất.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 1 `SubDCageThickener::thicken(...)`: dịch trước mặt chuẩn (A-skin) theo `moldClearanceOffsetMm` ($\mathbf{V}_v^{\text{base}} = \mathbf{V}_v + m\,\hat{\mathbf{n}}_v$, sai số `±0.01 mm`), sau đó offset mặt đối diện **từ mặt chuẩn đã dịch** bằng pháp tuyến Newell lọc IRLS Tukey + hệ số góc sắc $k_{\text{even}} \in [1.0, 2.0]$ + kiểm BVH phi cục bộ (loại trừ 1-ring chính đỉnh đó) để bảo toàn chính xác chiều dày thành $t$ (`GB-SF-10`); mã hóa `packedGroup = (skinLayer << 16) | (userRegionId & 0xFFFF)` (`1=Outer`, `2=Inner`, `3=Rim`) và luôn gán `edgeBoundaryTag` dọc mép biên ngay cả khi `rimCrease == 0.0`; thời gian thực thi `~25 ms` (Tầng 2).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Lưu `ThickenSpec` độc lập với lưới `SubDCage` mặt hở trong `.tcproj v3` (phi phá hủy: người dùng luôn sửa 1 lớp mặt hở và bật/tắt/đổi `t` tự do); ghi 1 bước Local Cage Undo; hỗ trợ đồng nhất Desktop & WASM (`GB-SF-12`).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Áp `Thicken` trên cage đã kín nước (`isClosedManifold == true`) → thông báo rõ *"Cage đã là khối kín — không cần Thicken"*; `t = 3.0 mm` vào góc cong `R = 1.2 mm` → kích hoạt `WARN_THICKEN_CLAMPED`, `clampedVertexIndices` không rỗng, kẹp an toàn không tạo Solid tự cắt (`GB-SF-NEG-01`); `t <= 0` hoặc `NaN` bị từ chối tại UI & Kernel; theo thực nghiệm **Spike `P5`**, giữ **`Soft Bevel (Crease 2.5) / Rounded`** làm bo mép mặc định tin cậy **100%** cho vỏ scan mật độ dày (`~3,000` faces), và dành OCCT Fillet cạnh cắt sau `Overbuild & Trim` cho vỏ **Master sạch** (`800×400` PASS `10/10` cạnh `R = 0.8 mm`, `RT-04`).

---

#### `INS-SF-04 / F02` — `AsyncBRepConvert` (Copy-on-Write Cage + `generationId` + Direct `C²` Packing + Diagnostic Fallback)
- **Disposition:** `UPGRADE` (`UP-SF-08`) | **Command ID & Shortcut:** `surf.new_or_finish` (Finish flow → `SubDAsyncConvertWorker`) | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.15–16, tr.34, tr.90 (`Normal` Face Packing, `1-to-1 NURBS`, `SubD Checker`).
  - **[Học từ CAD khác]:** Fusion 360 `Finish Form` diagnostic face highlight khi lỗi chuyển đổi T-Spline → B-Rep.
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Vì đo thực nghiệm trên `PG1_aligned.stl` (`3,080` faces) chuyển đổi OCCT mất `14–29 s`, thiết kế bắt buộc chạy nền bất đồng bộ (**Tầng 4 — không treo UI, xoay camera mượt**) trên **`SubDAsyncConvertWorker`** bằng bản sao **Copy-on-Write `SubDCage`** kèm số hiệu đơn điệu **`generationId`** chống race condition (`RT-10`, `GB-SF-NEG-06`), chạy Direct $C^2$ Boehm Packing (`-65%..-72%` faces) + `OcctEvG1Refiner` nút nhị phân `{0, 0.25, 0.75, 1}` + `RemoveKnot` 4-pole Bézier (`0` lỗi Parasolid/SolidWorks) + truy vết **`FaceProvenanceMap`** xuyên `Sewing & ShapeFix` → `TopoRef v2`, và nếu `BRepCheck` lỗi thì tự nhảy **`DiagnosticFallback`** tô đỏ đúng face/edge hỏng thay vì báo hộp đen chung chung (`PP-01`).
- **Golden Benchmarks:** `GB-SF-03`, `GB-SF-04`, `GB-SF-05`, `GB-SF-11`, `GB-SF-12`, `GB-SF-NEG-03`, `GB-SF-NEG-06`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Kích hoạt Convert từ `✓ Finish Sub-D`):** Khi đang ở `SubDEditMode`, kỹ sư click **`✓ Finish`** (nút Hero #1). Hệ thống chạy trước chốt kiểm nhanh `< 20 ms`: `SubDCage::validate()` + kiểm self-intersection BVH + cảnh báo nếu còn `WARN_THICKEN_CLAMPED` chưa xác nhận.
2. **Bước 2 (Khởi chạy Worker nền không treo UI):** Hệ thống nhân bản Copy-on-Write `SubDCage` (+ `ThickenSpec` nếu bật), tăng đơn điệu `generationId++`, và chạy `SubDAsyncConvertWorker` trên luồng nền. Header Pill hiển thị tiến trình 4 giai đoạn: `1/4 Subdiv & Patches → 2/4 Direct C² Packing & EV G¹ → 3/4 Sewing & Provenance → 4/4 BRepCheck` kèm nút **`Cancel`**; kỹ sư vẫn có thể xoay/pan/zoom camera mượt trong lúc chờ!
3. **Bước 3A (Nhánh Thành công — `CommitToPartDoc`):** `BRepCheck_Analyzer == true` → lưu `TopoDS_Shape` vào `BodyRegistry` (`BodyKind::Solid` hoặc `BodyKind::SurfaceShell`), ghi bảng `FaceProvenanceMap` vào `FeatureShapeHistory`, nén sẵn `cachedBrepZ` (`Q2`), commit **1 Atomic `QUndoCommand`** duy nhất, thoát `SubDEditMode` về `Idle3D`, và tự động tái tính tuần tự các feature `k+1..N` (`Trim`, `Split`, `Hole`, `Boss`).
4. **Bước 3B (Nhánh Cứu hộ — `DiagnosticFallback`):** Nếu phát hiện tự cắt (`ERR_SUBD_SELF_INTERSECT`) hoặc `Sewing / BRepCheck` fail (`ERR_BREP_CONVERT_INVALID`): không tạo Solid lỗi, tự giữ nguyên phiên `SubDEditMode`, tô **đỏ chói** chính xác các face/edge hỏng cùng nút **`[Locate Error]`** để kỹ sư chỉnh tại chỗ và bấm `✓ Finish` lại.
5. **Bước 3C (Nhánh Hủy giữa chừng — `WorkerCancelled`):** Bấm `Cancel` (hoặc quay lại chỉnh đỉnh/Undo) giữa lúc luồng nền đang chạy → tăng `generationId++`, luồng nền tự hủy an toàn (`INFO_CONVERT_CANCELLED`), không ghi đè dữ liệu cũ, trả ngay quyền sửa vào `SubDEditIdle`.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Sau commit thành công, `DualZoneSidebarPanel` cập nhật tức thì node feature Zone A (`3,080f · Valid`) và chuyển thân vào `SolidBodies` hoặc `SurfaceBodies` ở Zone B; nếu có feature con mất tham chiếu sau sửa dáng lớn, đánh dấu đúng feature đó bằng `WARN_MISSING_TOPOREF` mà không làm sập cây.
2. **Parameters & Defaults (`parameters_defaults`):** Kế thừa `ConvertSettings`: `packingMode = Normal` (`Normal | OneToOne`), `maxIsolationLevel = 2` (`2 | 3`), `enableBfrG1Refinement = true`, `targetEvG1Deg = 0.5°`, `sewingToleranceMm = 1e-3 mm`, `removeRedundantKnotsTol = 1e-7`, `wasmMaxQuadsWarning = 500`.
3. **On-Canvas Affordances (`affordances`):** Thanh tiến trình gọn tích hợp ngay trong `ModernHeaderBar` Sub-D Pill (nền `#CCFBF1` trên `Photo Booth` / `#134E4A` trên `Dark Sky`) + nút `✕ Cancel` đỏ nhẹ; ở `DiagnosticFallback`, mặt lỗi tô đỏ chớp `#DC2626`/`#F87171` kèm Floating Toast chẩn đoán chi tiết (mã lỗi + số lượng face lỗi + `[Locate Error]`).
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 2 `OcctPatchBridge::convert(...)` + `OcctPatchPacking` (chỉ gộp các patch cùng composite `packedGroup` giữ nguyên `SubDFlatPad` / `SubDFlange` / `SubDOuterSkin`) + `OcctEvG1Refiner` (nút nhị phân `{0, 0.25, 0.75, 1}`) + `RemoveKnot(ki, 0, 1e-7)` (0 cạnh 6-pole `.QUASI_UNIFORM_KNOTS.`) + truy vết `sewer.Modified(face)` & `fixer.Context()->Apply(face)` → `SemanticFaceKey{creatorFeatureId, role, profileIndex ← regionId, sketchEntityId ← baseFaceId, instanceIndex ← panelUid}`. Chỉ tiêu cứng: `maxDev <= 0.02 mm`, `meanEvG1 <= 0.5°`, giảm `>= 60%` faces ở `Normal`, `BRepCheck == Valid` (`GB-SF-03, 04, 05, 11, 12`).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Commit đúng **1 Atomic `QUndoCommand`** chứa cả `SubDCage` mới lẫn cache B-Rep; `Ctrl+S / Export` nếu nhấn trong lúc worker đang chạy sẽ tự đợi đồng bộ gọn (hoặc báo chờ xong) trước khi ghi đĩa để tránh lưu file nửa vời (`RT-10`); nhân `OcctPatchBridge` biên dịch đồng nhất Desktop C++ ↔ Web Lite WASM (`|ΔV|/V < 0.01%`, Web Worker tương đương trên trình duyệt, `GB-SF-12`).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Cạnh tự cắt không lọt qua bước kiểm trước → chặn cứng `ERR_SUBD_SELF_INTERSECT` (`GB-SF-NEG-03`); `BRepCheck` fail ở mảnh cực nhỏ → `ERR_BREP_CONVERT_INVALID` kèm tọa độ mảnh lỗi; nhấn `Cancel` hoặc sửa tiếp giữa chừng 20 lần liên tiếp → `0` data race, `0` ghi đè stale `generationId`, phát `INFO_CONVERT_CANCELLED` (`RT-10`, `GB-SF-NEG-06`).

---

#### `INS-SF-04 / F03` — `Overbuild & Trim` (Cắt `SurfaceShell` & `Solid` Bằng Sketch 2D Chiếu) **`[P5-SPIKE-GATE: PASSED]`**
- **Disposition:** `UPGRADE` (`UP-SF-08`, `UP-SF-10`) | **Command ID & Shortcut:** `surf.trim_split` (Main action: `surf.overbuild_trim`) | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.77 (`Slice` cắt trực tiếp lưới Sub-D nhưng dễ tạo cạnh răng cưa và tam giác bẩn).
  - **[Học từ CAD khác]:** SolidWorks `Trim Surface` & Class-A surfacing golden rule **"Overbuild and Trim"** (`PP-05`: luôn nặn mặt vượt biên mượt rồi mới cắt viền sạch bằng Sketch 2D chiếu xuống mặt).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Đưa phép cắt biên lên tầng **B-Rep tham số (`SurfaceTrimFeature` trong `PartDocument`)** xử lý thống nhất cả **`BodyKind::SurfaceShell`** lẫn **`BodyKind::Solid`** (giải triệt để lỗi Gate 6B Fillet vỡ trên viền scan răng cưa `0.74 mm` vì cạnh cắt mới là đường cong trơn dài sạch từ Sketch 2D!). Đã **xác minh thực nghiệm qua Spike Headless `P5` (`Q5`, `PASSED` `2026-12-05`)** trên cả Master `800×400` và vỏ thật `PG1` (`3,082f` ROI A & `2,582f` ROI B) với 3 quy tắc thực chiến bắt buộc: (1) đẩy worker nền Tầng 4 (progress + `Cancel`) cho **MỌI `Solid` (`> 50` faces) hoặc `Shell > 200` faces** và chỉ hiện preview 2D/mesh `< 50 ms` khi kéo Sketch; (2) ưu tiên truyền đường cong giải tích (`Line / Arc / Circle / Ellipse`) sang `OcctCutStripBuilder` (tăng tốc **`2.1×`**, giảm **`2.8×`** dung lượng STEP); (3) dành OCCT Fillet cạnh cắt cho vỏ Master sạch (`10/10` cạnh `R = 0.8 mm` PASS), còn vỏ scan dày `~3,000` face giữ **`Soft Bevel / Rounded`** của `SubDCageThickener` làm bo mép mặc định tin cậy 100%.
- **Golden Benchmarks:** `GB-SF-09`, `GB-SF-NEG-05`
- **Kết quả Thực nghiệm Đóng cổng Spike `P5` (`[P5-SPIKE-GATE: PASSED]`):**
  - Master `800×400`: `Shell` Closed-Oval `337.4 ms` / Open-Curve `83.7 ms`; `Solid` (`62f`) Closed-Oval **`1,002.3 ms`** (`7f`, `10` cut edges, **Fillet `R = 0.8 mm` PASS `10/10` cạnh**, `BRepCheck == Valid`, `V = 454,918 mm³`); `Forward` & `CustomDir` `1,763 / 1,445 ms` (`0` dao động Runge).
  - Vỏ thật `PG1`: `ROI A` (`3,082 → 1,426f`, `121` cut edges) **`51.7 s`**, `BRepCheck == Valid`; `ROI B` (`2,582 → 269f`, `24` cut edges) **`29.4 s`**, `BRepCheck == Valid`; `0` cạnh 6-pole trong STEP (đã mở kiểm trên SolidWorks). Trên vỏ scan mật độ dày `~3,000f`, đường cắt sượt góc patch NURBS có thể sinh 1 mặt biên hợp lệ rất nhỏ (`0.0007 mm²` ROI A) khiến OCCT Fillet hậu kỳ trả `isDone = 1` nhưng `BRepCheck = 0` → hướng dẫn UI dùng `Soft Bevel / Rounded` cho vỏ scan dày và OCCT Fillet cho vỏ Master sạch.

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Chuẩn bị Sketch 2D cắt viền & Kích hoạt):** Ở `Idle3D` (sau khi đã `✓ Finish Sub-D` ra `SurfaceShell` hoặc `Solid`), vẽ 1 Sketch 2D trên mặt phẳng chiếu (vd cạnh hông `YZ` hoặc đỉnh `XY`) ưu tiên dùng thực thể giải tích (`Line / Arc / Circle / Ellipse`) mô tả đường cắt viền fairing/dè mượt (1 vòng kín hoặc đường hở vắt xuyên qua 2 biên của vỏ Overbuild). Click nửa trên nút `SplitHero` #16 **`Trim / Split`** (chạy ngay `Overbuild & Trim`).
2. **Bước 2 (Chọn Thân vỏ & Sketch cắt trên Floating Card):**
   - Slot 1 **`Target Body`**: Click chọn `SurfaceShell` hoặc `Solid` cần cắt (tự điền nếu đã Pre-select).
   - Slot 2 **`Trim Sketch 2D`**: Click chọn Sketch 2D cắt viền; hệ thống tự chiếu theo pháp tuyến mặt phẳng Sketch (hỗ trợ `Forward` / `Bidirectional` / `CustomDir`).
   - Chọn chế độ **`Keep Selection` (giữ phần click)** hoặc **`Remove Selection` (bỏ phần click)** — click trực tiếp trên Viewport vào mảng thừa màu đỏ để bỏ đi (mảng giữ sáng xanh ngọc). Trong lúc kéo/chỉnh Sketch chỉ chạy **preview 2D/mesh nhanh (`< 50 ms`)**, không gọi OCCT Boolean trên UI thread.
3. **Bước 3 (Thực thi B-Rep Tầng 4 & Chốt Tham số):** Nhấn `Enter` hoặc **`✓ Apply`** → với mọi `Solid` (`> 50` faces) hoặc `Shell > 200` faces, hệ thống đẩy `OcctSurfaceTrimSplitOps::trimByProjectedSketch(...)` sang **Worker nền Tầng 4 có thanh tiến trình & nút `Cancel`** (Master `~1.0 s`, `PG1 3k` faces `~29–52 s`, vẫn xoay camera mượt) → thêm `SurfaceTrimFeature` vào Timeline (`PartDocument`), tiêu thụ body cha và tạo body sạch mới; nhấn `Esc` hoặc `Cancel` hủy sạch không sửa body gốc.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Pre-select Sketch + Body tự điền cả 2 slot; hỗ trợ chọn riêng lẻ `1` trong nhiều vòng kín rời nhau qua `selectionPoints3D`; `SurfaceTrimFeature` lồng Sketch cắt làm node con trong Zone A Feature History; cập nhật thân kết quả trong `SurfaceBodies` (nếu cắt Shell) hoặc `SolidBodies` (nếu cắt Solid).
2. **Parameters & Defaults (`parameters_defaults`):** `projectionMode = SketchNormalBidirectional` (`SketchNormalForward | SketchNormalBidirectional | CustomDir`), `trimAction = KeepSelected` (`KeepSelected | RemoveSelected`), `fuzzyTolMm = 1e-3 mm`, `preferAnalyticSketchCurves = true` (`Line/Arc/Circle/Ellipse` → tăng tốc `2.1×`, giảm `2.8×` STEP), `asyncWorkerThreshold = AnySolidOrShellGt200Faces` (`Solid > 50f` hoặc `Shell > 200f`), `keepOriginalMaster = false`.
3. **On-Canvas Affordances (`affordances`):** Lúc kéo Sketch chỉ hiện **preview 2D/mesh chiếu nhanh (`< 50 ms`)** đường cam `#EA580C` (`Photo Booth`) / `#FB923C` (`Dark Sky`, `2.5 px`) + vùng giữ xanh ngọc `#059669`/`#34D399` & vùng bỏ đỏ `#DC2626`/`#F87171`; khi `✓ Apply` trên `Solid` (`> 50f`) hoặc `Shell > 200f`, hiện **Worker progress bar + nút `Cancel`**; nếu đường cắt cụt không vắt qua biên → chấm cam lớn nháy tại chính xác tọa độ 3D đầu mút hở (`<= 0.5 mm`); với vỏ scan dày `> 1,000f`, hiện gợi ý nhẹ giữ `Soft Bevel / Rounded` thay cho OCCT Fillet hậu kỳ.
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 2 `OcctSurfaceTrimSplitOps::trimByProjectedSketch(...)` (**Spike `P5` PASSED**): ưu tiên truyền trực tiếp `Geom_Line / Geom_Circle / Geom_Ellipse` từ Sketch 2D sang `OcctCutStripBuilder` (nhận diện giải tích có khóa `>= 24` đỉnh, bước góc `<= 15.5°` và chống dao động Runge `< 1e-14 mm`), kiểm footprint 2D phân biệt lỗ kín nội bộ vs vịnh lõm hở (`OcctFootprintValidator`), đùn lăng trụ cắt vượt biên (`BRepPrimAPI_MakePrism`), thực thi `BRepAlgoAPI_Splitter` / `BRepAlgoAPI_Cut` (`SetRunParallel(true)`, `SetNonDestructive(true)`, `SetFuzzyValue(1e-3)`), kiểm `BRepCheck_Analyzer::IsValid()`, và truyền tiếp `TopoRole::SubDOuterSkin / SubDInnerSkin` + `SubDRim`. Fillet cạnh cắt sau Trim chỉ khuyên dùng trên vỏ Master sạch (`10/10` cạnh `R = 0.8 mm` PASS), còn vỏ scan mật độ dày (`~3,000f`) giữ `Soft Bevel / Rounded` của `SubDCageThickener`.
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Sống nguyên sinh trong `PartDocument` (`Path A`) — sửa lại `SubDSurfaceFeature` phía trước hoặc sửa đường cong Sketch 2D cắt tự động tái tính `SurfaceTrimFeature` (qua Worker nền có `generationId` + `Cancel`) và mọi `Hole / Fillet / Boss` phía sau; 1 `QUndoCommand`, lưu `.tcproj v3`, hỗ trợ WASM.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Đường Sketch hở bị cụt nằm lơ lửng bên trong vỏ hoặc đầu mút kẹt trong lỗ bắt ốc kín → chặn cứng `ERR_SPLIT_CURVE_INCOMPLETE`, đánh dấu chính xác tọa độ 3D đầu mút hở bằng chấm cam (`<= 0.5 mm`, `GB-SF-NEG-05`); vòng kín bao trùm toàn thân không cắt biên hoặc Sketch không giao body → chặn sạch `ERR_NO_INTERSECTION` giữ nguyên body gốc; bấm `Cancel` giữa lúc Worker nền chạy hủy gọn không mutation.

---

#### `INS-SF-04 / F04` — `Split Panels + Gap (3–5 mm)` + `panelUid` Động Bền Vững **`[P5-SPIKE-GATE: PASSED]`**
- **Disposition:** `UPGRADE` (`UP-SF-10`) | **Command ID & Shortcut:** `surf.split_panels` (Sub-action của `surf.trim_split` #16) | **Use-Case:** `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.77 (`Slice` chỉ cắt lưới thô, không tạo được khe hở lắp ghép đồng đều 3–5 mm giữa các tấm thân xe).
  - **[Học từ CAD khác]:** Automotive Body-in-White / Class-A Panel Splitting (chia từ 1 **Master A-Surface** liền lạc thành Capo + Vè trước + Cửa + Cản với **Panel Shut-Line Gap 3–5 mm** đồng đều để bảo đảm phản xạ Zebra liên tục xuyên qua khe!).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Tạo feature tham số **`SplitPanelsFeature`** (`UP-SF-10`) không phá vỡ Master Shell: nhận 1 hoặc nhiều đường cắt trên Sketch 2D (ưu tiên đường cong giải tích `Line/Arc/Circle/Ellipse` sang `OcctCutStripBuilder`), tự **offset 2 phía `±gap/2`** thành dải khe rộng chuẩn `3–5 mm` (mặc định **`4.0 mm`**, kể cả mặt phẳng dải trực giao `stripPlane ⊥ projDir` khi chiếu nghiêng `CustomDir` và nối dây L/T-junction), đẩy Worker nền Tầng 4 (progress + `Cancel`) cho **MỌI `Solid` (`> 50` faces) hoặc `Shell > 200` faces**, và **đọc ĐỘNG bảng `panelUid` trực tiếp từ `SplitPanelsResult::panels`** (không giả định cứng `N_panels == N_curves + 1` vì vỏ lõm thật `PG1 ROI B` tách hợp lệ thành **`4` tấm**) kết hợp bộ khớp Hungary an toàn `NaN/Inf` + thứ tự không gian xác định giữ 100% `panelUid` khi sửa phồng Master Shell `+10 mm` (`RT-05`, `GB-SF-09`)!
- **Golden Benchmarks:** `GB-SF-09`, `GB-SF-NEG-05`
- **Kết quả Thực nghiệm Đóng cổng Spike `P5` (`[P5-SPIKE-GATE: PASSED]`):**
  - Master `800×400`: `Shell` T-Split **`326.8 ms`** (`3` Shells Valid, khe `4.0000 mm`); `Solid` (`62f`) T-Split **`2,334.9 ms`** (`3` Solids Valid `21/36/21f`, `0` sliver, khe `4.0000 / 4.0000 / 4.0000 mm`); phồng giữa `+10.0 mm` rebuild **`1,936.8 ms`** giữ **`3/3` `panelUid` khớp 100%** (`1→1, 2→2, 3→3`); đường chữ Z (`Round`), nhánh T xiên hở `0.25 mm`, `CustomDir 30°`, nút X góc nhọn `15°` → `4` tấm đều PASS khe `4.0000 mm`.
  - Vỏ thật `PG1`: `ROI A` (`3,082f`) T-Split **`84.0 s`** → **`3` Solids Valid** (`1,020 + 1,431 + 689f`, `0` sliver, khe `4.0000 mm`); `ROI B` (`2,582f`, vỏ lõm chữ C quanh khoang máy) T-Split **`77.2 s`** → **`4` Solids Valid** (`102 + 1,994 + 492 + 40f`, diện tích `1,235..32,991 mm²`, `0` sliver, khe `4.0000 mm` ở cả 4 cặp vách) — chứng minh UI bắt buộc đọc động bảng `panelUid` từ `SplitPanelsResult::panels` và chạy Worker nền Tầng 4 cho mọi `Solid > 50f` / `Shell > 200f`.

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Chuẩn bị Sketch đường chia tấm & Kích hoạt):** Trên `Master Solid` (hoặc `Master SurfaceShell`) đã `✓ Finish Sub-D`, vẽ 1 Sketch 2D chứa các đường chia mảnh (vd đường tách Capo – Vè – Cản, ưu tiên đường cong giải tích `Line / Arc / Circle / Ellipse`, vắt xuyên qua biên hoặc nối thành nhánh chữ L/T/X). Mở mũi tên `▾` nút #16 **`Trim / Split`** → chọn **`Split Panels + Gap`**.
2. **Bước 2 (Cấu hình Khe hở & Preview Nhanh `< 50 ms` trên Floating Card):**
   - Slot 1 **`Master Body`**: Chọn Master Solid/Shell.
   - Slot 2 **`Split Curves (Sketch 2D)`**: Chọn Sketch đường chia tấm.
   - Nhập **`Panel Gap`** (mặc định **`4.00 mm`**, miền `0.50..20.0 mm`, khuyến nghị xưởng `3.0–5.0 mm`), chọn góc nối **`Round` (mặc định)** / **`Miter`** và hướng chiếu (`Sketch Normal` / `CustomDir`).
   - Lúc kéo chỉnh Sketch hoặc đổi `Panel Gap`, Viewport chỉ chạy **preview 2D/mesh dải khe nhanh (`< 50 ms`)** — không gọi OCCT Boolean trên UI thread.
3. **Bước 3 (Chạy Worker Nền Tầng 4 & Đọc ĐỘNG Bảng `panelUid`):** Nhấn `Enter` / **`✓ Apply Split`** → với mọi `Solid` (`> 50` faces) hoặc `Shell > 200` faces, hệ thống đẩy `OcctSurfaceTrimSplitOps::splitPanelsWithGap(...)` sang **Worker nền Tầng 4 có thanh tiến trình & nút `Cancel`** (Master `~2.3 s`, `PG1 3k` faces `~77–84 s`, xoay camera mượt) → tiêu thụ Master Body, đăng ký `N` thân con độc lập vào `BodyRegistry`, và **nạp ĐỘNG toàn bộ bảng `panelUid` đúng theo `SplitPanelsResult::panels`** (vd `3` tấm trên Master / `PG1 ROI A`, hoặc **`4` tấm** trên vỏ lõm `PG1 ROI B` — mỗi tấm tô màu pastel riêng + tên sửa được `Hood / Fender_L / Bumper / Lower_Cowl`).
4. **Bước 4 (Sửa lại Master Shell Phi Phá Hủy):** Bất cứ lúc nào, Double-Click `SubDSurfaceFeature` phía trước sửa phồng thân xe `+10 mm` rồi bấm `✓ Finish` → `SplitPanelsFeature` tự động cắt lại (qua Worker nền) với khe chuẩn `4.00 ± 0.05 mm` và bộ khớp Hungary giữ nguyên **100% `panelUid`**, tên tấm và lỗ bắt vít trên từng tấm cũ (tấm phát sinh mới được cấp `panelUid` theo thứ tự không gian xác định)! Nhấn `Esc` / `Cancel` hủy sạch không mutation.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Bảng danh sách tấm trên Card **đọc ĐỘNG 100% từ `SplitPanelsResult::panels`** (không giả định cứng `N_panels == N_curves + 1`); chọn từng dòng `panelUid` trên Card hoặc trên Sidebar Zone B tự highlight tấm tương ứng trên 3D; mỗi tấm con xuất hiện thành 1 mục riêng trong `SolidBodies` (hoặc `SurfaceBodies`) kèm số mặt, diện tích `mm² / dm²` và `panelUid`.
2. **Parameters & Defaults (`parameters_defaults`):** `panelGapMm = 4.00 mm` (`[0.50, 20.0]`), `projectionDir = SketchNormal` (`SketchNormal | CustomDir`), `cornerJoinStyle = Round` (`Round | Miter`), `preferAnalyticSketchCurves = true`, `asyncWorkerThreshold = AnySolidOrShellGt200Faces` (`Solid > 50f` hoặc `Shell > 200f`), `fuzzyTolMm = 1e-3 mm`, `minSliverAreaMm2 = 0.01 mm²`, `keepMasterReferenceHidden = true`, `panelCustomNames` (map động `panelUid → QString`).
3. **On-Canvas Affordances (`affordances`):** Khi kéo Sketch chỉ hiện **preview 2D/mesh nhanh (`< 50 ms`)** dải khe kép màu cam `#EA580C` (`Photo Booth`) / `#FB923C` (`Dark Sky`); khi `✓ Apply` trên `Solid > 50f` hoặc `Shell > 200f`, hiển thị **thanh tiến trình Worker nền + nút `Cancel`**; sau khi cắt mỗi tấm trong `SplitPanelsResult::panels` tô 1 sắc độ pastel tương phản rõ + bảng `panelUid` động (`3` hoặc `4+` dòng có thanh cuộn gọn nếu nhiều tấm); đầu mút đường cắt cụt hiện chấm cam lớn tại đúng tọa độ 3D lỗi (`<= 0.5 mm`).
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 2 `OcctSurfaceTrimSplitOps::splitPanelsWithGap(...)` (**Spike `P5` PASSED**): ưu tiên truyền đường cong giải tích (`Line/Arc/Circle/Ellipse`) từ Sketch 2D, nối dây L-junction (`chainEndToEndSplitCurves`), rút đầu nhánh T theo chiều dài cung tích lũy, chiếu sang mặt phẳng dải trực giao `stripPlane ⊥ projDir` cho `CustomDir`, offset 2D `±gap/2` (`BRepOffsetAPI_MakeOffset(GeomAbs_Arc)` + 2D Boolean Fuse + `ShapeUpgrade_UnifySameDomain`) → đùn dao lăng trụ → `BRepAlgoAPI_Cut` (`SetRunParallel(true)`, `SetNonDestructive(true)`, `SetFuzzyValue(1e-3)`), lọc sliver `< 0.01 mm²`; đo khe thực 3D giữa mọi cặp vách `SubDPanelSeamWall` bằng triangulation tâm tam giác + `BRepExtrema_DistShapeShape` đạt **`4.0000 ± 0.0000 mm`** (`<= ±0.05 mm`); gán `panelUid` bằng bộ giải Hungary $M \times N$ an toàn `NaN/Inf` trên chữ ký `(normalizedCentroid, normalizedArea)` + thứ tự không gian xác định cho tấm mới (`GB-SF-09`).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Lưu `SplitPanelsFeature` + bảng ánh xạ động `(panelUid, signature, customName)` trong `.tcproj v3`; 1 Atomic `QUndoCommand`; nhân Layer 2 `OcctSurfaceTrimSplitOps` biên dịch đồng nhất Desktop ↔ Web Lite WASM (`TubeScript` `split_panels(...)`) và hỗ trợ xuất STEP hàng loạt từng tấm riêng theo tên tấm (`Hood.step`, `Fender_L.step`...).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Đường Sketch chia tấm cụt không vắt qua biên hoặc kẹt trong lỗ kín → chặn cứng `ERR_SPLIT_CURVE_INCOMPLETE` kèm tọa độ 3D đầu mút hở (`<= 0.5 mm`, `GB-SF-NEG-05`); `panelGapMm ∈ {<= 0, NaN, Inf}` → chặn `ERR_INVALID_GAP`; `panelGapMm >= 0.5 * minExtent` (đo bằng bao lồi xoay 2D convex hull calipers) hoặc 2 đường cắt sát nhau làm biến mất tấm → chặn cứng `ERR_GAP_TOO_LARGE`; vỏ lõm tách số tấm khác `N_curves + 1` (vd `PG1 ROI B` tách `4` tấm) → hiển thị đủ `4/4` tấm hợp lệ trong bảng `panelUid` động (`RT-05`).

---

#### `INS-SF-04 / F05` — `Up-to-Fairing Boss` (Nút Hero #17 Riêng `Q1`, `embed +0.4 mm`, Khóa Cứng `OuterSkinUntouched`)
- **Disposition:** `UPGRADE` (`UP-SF-12`) | **Command ID & Shortcut:** `surf.fairing_boss` (Hero #17 riêng trên Nhóm 5 `Solid & Panels` theo `Q1`) | **Use-Case:** `UC2` (và bắt pát gá khung trong `UC3`)
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** *(Không có trong Power Surfacing gốc — kỹ sư phải tự làm tay chuỗi Extrude Up-to-Surface + Offset + Boolean Combine và rất hay xuyên thủng hoặc làm gợn mặt sơn ngoài).*
  - **[Học từ CAD khác]:** Injection Molding / Automotive Fairing Mounting Boss (`SolidWorks Mounting Boss` kết hợp `Up to Body` có giới hạn ăn sâu chống vết lõm mặt sơn `sink mark`).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Theo quyết định **`Q1`**, tách riêng thành nút **Hero #17 `Fairing Boss`** 1-click trên Ribbon (rút ngắn thao tác hằng ngày cho `UC2` xuống còn 2 click): mở rộng `ExtrudeFeature` (`ExtrudeFeature.cpp:284-288`) thêm tham số **`upToBodyEmbedMm`** (mặc định **`+0.40 mm`**, tự kẹp an toàn cứng **`0 < embed <= min(0.40 mm, 0.40 * t)`**) để chân bắt ốc mọc từ tai pát khung ăn chắc vào **`TopoRole::SubDInnerSkin`** tạo mối nối `BRepAlgoAPI_Fuse` kín nước không khe vi mô, đồng thời chạy **chốt kiểm bất biến cứng `OuterSkinUntouched`** sau Boolean — xác nhận **0% mặt `SubDOuterSkin`** bị sửa đổi, chia cắt hay biến dạng (`<= 1e-6 mm`), chặn cứng **`ERR_BOSS_BREACHED_OUTER_SKIN`** nếu vỏ quá mỏng hoặc chân ốc chọc xuyên (`RT-09`, `GB-SF-07`, `GB-SF-NEG-02`)!
- **Golden Benchmarks:** `GB-SF-07`, `GB-SF-NEG-02`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (1-Click kích hoạt Hero #17):** Ở `Idle3D` (đã có Fairing Solid sau `Thicken` + `✓ Finish` và Sketch vòng tròn/biên dạng chân ốc đặt tại tai pát khung sườn hoặc `Stud/Bolt Datum`), bấm trực tiếp Hero #17 **`Fairing Boss`**.
2. **Bước 2 (Chọn Sketch Chân ốc & Vỏ Fairing Đích):**
   - Slot 1 **`Boss Profile (Sketch 2D)`**: Chọn Sketch biên dạng chân bắt ốc (vd vòng tròn ngoài `Ø16 mm` + tùy chọn lỗ lõi ren/insert `Ø6.5 mm` hoặc rãnh gân chữ thập).
   - Slot 2 **`Target Fairing Solid`**: Click vào mặt trong hoặc thân Fairing Solid (tự động nhận diện `SubDInnerSkin` làm mặt dừng và khóa bảo vệ `SubDOuterSkin`).
3. **Bước 3 (Kiểm soát Độ ăn sâu & Badge `OuterSkin Safe`):** Trên Floating Card `Up-to-Fairing Boss`:
   - Nhập **`Inner Skin Embed`** (mặc định **`+0.40 mm`**, Card hiển thị ngay giới hạn an toàn tính từ độ dày vỏ tại chỗ: `Max Safe = min(0.40, 0.40 * t)` — vd với `t = 2.5 mm` → `Max Safe = 0.40 mm`; với vỏ mỏng `t = 0.8 mm` → `Max Safe = 0.32 mm`).
   - Tùy chọn thêm **`Draft Angle`** cho thân trụ boss (`1.0°..3.0°`, mặc định `1.5°` giúp rút khuôn nhựa/in 3D sạch) và **`Fillet Base R`** (`1.0 mm` tại chân giao `SubDInnerSkin`).
   - Xem preview 3D bán trong suốt cùng badge xanh lá **`✓ OuterSkin Safe (0% outer face touched)`** (hoặc banner đỏ **`ERR_BOSS_BREACHED_OUTER_SKIN`** nếu vi phạm ngưỡng!).
4. **Bước 4 (Xác nhận):** Nhấn `Enter` / **`✓ Apply`** → thực thi cắt chân theo `SubDInnerSkin + embed` → `BRepAlgoAPI_Fuse` hợp nhất thành **1 Solid Body duy nhất** → xác minh bất biến `OuterSkinUntouched` → ghi 1 `QUndoCommand` vào `PartDocument`; nhấn `Esc` hủy sạch không chạm fairing.

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Pre-select Sketch + Fairing Body tự điền cả 2 slot; tự đọc `thicknessMm` cục bộ tại chân giao từ `SubDSurfaceFeature` cha; sau Apply, hợp nhất vào cùng `SolidBodyRecord` (`activeBodies == 1`, không đẻ thêm mảnh rời) và gắn badge `OuterSkin Safe` trên Zone A.
2. **Parameters & Defaults (`parameters_defaults`):** `upToBodyEmbedMm = 0.40 mm` (ràng buộc cứng `0 < embed <= min(0.40 mm, 0.40 * t_local)`), `mergeWithFairing = true`, `draftAngleDeg = 1.5°` (`[0.0°, 10.0°]`), `filletBaseRadiusMm = 0.0 mm` (tùy chọn `[0.0, 5.0]`, gợi ý `1.0 mm` tại chân giao `SubDInnerSkin` sau Fuse), `innerHoleDiameterMm = 0.0 mm` (tùy chọn `0` = trụ đặc hoặc `> 0` = trụ có lỗ tâm đồng trục), `enforceOuterSkinUntouched = true` *(khóa cứng, không cho tắt)*.
3. **On-Canvas Affordances (`affordances`):** Preview trụ boss màu xanh dương `#0284C7` (`Photo Booth`) / `#38BDF8` (`Dark Sky`) bán trong suốt đâm đúng vào mặt trong vỏ, vòng giao với `SubDInnerSkin` tô xanh lá `#16A34A`/`#4ADE80`, mặt ngoài `SubDOuterSkin` giữ nguyên không có vệt cắt; badge **`✓ OuterSkin Safe`** xanh trên Card (chuyển đỏ chói `#DC2626`/`#F87171` kèm vòng cảnh báo tại điểm thủng nếu vi phạm).
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 2 mở rộng `ExtrudeFeature` (`ExtrudeFeature.cpp:284-288`): dịch cutter `stopper` theo hướng **`+unitDir * (+upToBodyEmbedMm)`** (ngược dấu với `m_weldOffsetGapMm` vốn dịch theo `-unitDir`) để lăng trụ đùn ăn sâu chính xác `+embed` vào `SubDInnerSkin` → chạy `BRepAlgoAPI_Fuse` với Fairing Solid (`SetNonDestructive(true)`, `fuzzy = 1e-4`) → chạy kiểm bất biến **`OuterSkinUntouched`**: so khớp 100% tập mặt mang `TopoRole::SubDOuterSkin` trước và sau `Fuse` (số mặt không đổi, diện tích chênh `<= 1e-6 mm²`, độ lệch lưới mẫu `<= 1e-6 mm`, không bị `Fuse` chia cắt `Modified()/Generated()`); kiểm `BRepCheck_Analyzer == true` (`GB-SF-07`).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Tham số `upToBodyEmbedMm` lưu chuẩn trong `ExtrudeFeature` của `.tcproj v3`; sửa phồng fairing phía trước tự kéo dài/thu ngắn chân boss bám sát `SubDInnerSkin` mà không bao giờ chọc thủng mặt ngoài; hỗ trợ đầy đủ `Undo/Redo`, `Rollback`, `TubeScript`, WASM và AI Co-Pilot `VerifierLoop`.
6. **Edge-Cases & Failure Modes (`edge_cases`):** Vỏ quá mỏng (vd `t = 0.5 mm`, `0.4 * t = 0.20 mm`) nhưng nhập `embed = 0.40 mm` HOẶC vỏ có hốc lõm khiến chân boss chạm vào `SubDOuterSkin` → chặn cứng với **`ERR_BOSS_BREACHED_OUTER_SKIN`**, hủy Boolean, bảo toàn 100% `SubDOuterSkin` (`0` mutation, `RT-09`, `GB-SF-NEG-02`); Sketch chân boss nằm hoàn toàn ngoài hình chiếu của Fairing → báo rõ *"Hướng đùn không chạm SubDInnerSkin"* không tạo trụ vô tận.

---

#### `INS-SF-04 / F06` — `.tcproj v3` (`cachedBrepZ` `Q2` + Rollback + Re-attach) & `Export STEP` (`Solid / SurfaceShell` `Q3`)
- **Disposition:** `UPGRADE` (`UP-SF-08`) | **Command ID & Shortcut:** `surf.export_step` *(gọi thống nhất hộp thoại `export.part_step` từ Sub-action `surf.trim_split` #16 & Tab `Evaluate & Export`)* + `Ctrl+S` (Save `.tcproj v3`) / `Ctrl+Shift+O` (Open `.tcproj v3` theo `MainWindowMenuHelper.cpp:85-87`, phân biệt với `Ctrl+O` Import STL) + RMB `Re-attach Reference` + Import/Export `.obj` quad | **Use-Case:** `UC1`, `UC2`, `UC3`
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.80, tr.82 (Import/Export `.obj` quad chuẩn; loại bỏ `.lxo/.ztl` & UV/Texture `SF-33`), tr.15–16, tr.90 (chuyển đổi & lưu trữ dữ liệu Sub-D trong file CAD mà không bị lỗi crash khi mở lại sửa — giải nỗi đau `PP-07`).
  - **[Học từ CAD khác]:** SolidWorks `.sldprt` lưu sẵn cached B-Rep để mở file tức thì + `Edit Feature` Rollback phi phá hủy + Re-attach dangling references.
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Khóa trọn vẹn 2 quyết định **`Q2`** & **`Q3`**:
    - **`Q2` (`.tcproj v3` `cachedBrepZ` Mặc định ON):** Lưu gọn `SubDCage` + toàn bộ recipe (`RoiSpec`, `QuadRecipe`, `SymmetrySpec`, `KeepOutRefs`, `WheelArchSpecs`, `ShrinkWrapSpec`, `ThickenSpec`) chỉ `~40–150 KB` JSON, kèm trường mặc định ON **`cachedBrepZ`** (OCCT `BRepTools` nén zlib + Base64 kèm kiểm tổng **`cageSha256`** và **zip-bomb guard** tối đa `64 MiB` giải nén / tỷ lệ `<= 100×`) giúp mở lại file nặng `3,000` face trong **`< 0.5 s`** thay vì chờ `15–25 s` convert lại (có checkbox tắt trong Save Options cho dự án ưu tiên file nhẹ!).
    - **`Q3` (`Export STEP` Kèm `SurfaceShell` Có Banner & Bộ Lọc `Solid-only`):** Mở rộng `StepPartExporter` (`StepPartExporter.cpp:132-151`) và hộp thoại thống nhất `export.part_step` (`ModernRibbonSpecs.cpp:244`, không tách 2 hộp thoại rời) với `StepExportOptions::allowSurfaceShells`: khi xuất tài liệu có `BodyKind::SurfaceShell`, hiển thị rõ **banner cảnh báo `WARN_STEP_CONTAINS_SURFACE_SHELL`** cùng checkbox **`Solid-only`** (nếu bật `Solid-only` mà chỉ có Shell → chặn sạch bằng `ERR_STEP_SHELL_BLOCKED_SOLID_ONLY`; nếu cho phép Shell vẫn kiểm `TopAbs_SHELL` + `BRepCheck == Valid`).
    - **Cứu hộ `WARN_MISSING_TOPOREF` (`RT-05`):** Khi sửa lại Master Shell làm mất hẳn vùng topology của feature con, cô lập feature con + giữ bóng mờ kết quả gần nhất + cung cấp lệnh RMB **`Re-attach Reference`** (`0` crash, `0` xóa cây!).
- **Golden Benchmarks:** `GB-SF-05`, `GB-SF-09`, `GB-SF-11`, `GB-SF-NEG-06`

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Lưu `.tcproj v3` với `cachedBrepZ` Mặc định ON — `Q2`):** Nhấn `Ctrl+S` (nếu `AsyncBRepConvert` đang chạy nền, hệ thống tự đợi đồng bộ hoàn tất gọn trước khi ghi qua `QSaveFile` nguyên tử). Trong hộp thoại `Save Options` (thu gọn mặc định), checkbox **`Embed Fast-Open B-Rep Cache (cachedBrepZ)`** bật sẵn **`ON`** (người dùng có thể bỏ tick nếu muốn xuất file chia sẻ nhẹ `~100 KB`).
2. **Bước 2 (Mở lại `< 0.5 s` & Kiểm tổng An toàn):** Nhấn **`Ctrl+Shift+O`** *(Open Project — `Ctrl+O` giữ nguyên cho Import STL)* mở `.tcproj v3` → đọc `SubDCage` JSON, tính `cageSha256`, kiểm **zip-bomb guard** (`<= 64 MiB` & tỷ lệ `<= 100×`); nếu khớp 100%, giải nén nạp B-Rep vào `BodyRegistry` trong **`< 0.5 s`**! Nếu cache tắt, sai `cageSha256`, hoặc vi phạm zip-bomb guard (`ERR_CACHE_CORRUPT_OR_ZIPBOMB`), tự động bỏ qua cache và rebuild sạch nền từ `SubDCage`.
3. **Bước 3 (Sửa lại Phi Phá Hủy & Cứu Hộ `Re-attach`):** Double-Click `SubDSurfaceFeature` trên Timeline → Rollback về `k-1` → hủy cache cũ → sửa dáng → `✓ Finish` → tái tính `k+1..N`. Nếu 1 feature con (vd `Hole M8` trên vùng bị xóa) chuyển sang biểu tượng vàng **`WARN_MISSING_TOPOREF`**, click phải (`RMB`) lên feature đó → chọn **`Re-attach Reference`** → click mặt mới trên 3D → feature hồi xanh lập tức!
4. **Bước 4 (Xuất `STEP` — Solid & `SurfaceShell` `Q3`):** Mở `Trim / Split ▾ → Export STEP` (`surf.export_step`, gọi thẳng hộp thoại thống nhất `export.part_step` của Tab `Evaluate & Export`).
   - Checkbox **`Solid-only (Recommended for CNC/3D Print)`** hiển thị rõ ràng; nếu danh sách xuất chứa `BodyKind::SurfaceShell` và người dùng tắt `Solid-only`, hiển thị **banner cảnh báo cam `WARN_STEP_CONTAINS_SURFACE_SHELL`** (*"Gói STEP chứa N mặt hở SurfaceShell — phù hợp thiết kế khuôn/A-Surface, không phải Solid kín"*) kèm tùy chọn xuất gộp hoặc tách từng file theo `panelUid` (`UC3`).
   - Bấm **`Export STEP`** → kiểm `BRepCheck_Analyzer == true`, xuất chuẩn `AP214 / MM` với `0` cạnh 6-pole `.QUASI_UNIFORM_KNOTS.` (`QSaveFile` nguyên tử).
5. **Bước 5 (Import / Export `.obj` Quad Nhẹ):** Menu File cho phép nhập/xuất lưới control cage `.obj` thuần quad để trao đổi nhanh với công cụ bên ngoài (không nhập UV/Texture/`.lxo`/`.ztl`).

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Hộp thoại thống nhất `export.part_step` / `surf.export_step` tự nạp danh sách tất cả body đang Active trong `SolidBodies` và `SurfaceBodies` (có checkbox chọn lẻ từng tấm `panelUid` cho `UC3`); RMB trực tiếp trên 1 body ở Sidebar hỗ trợ `Export Selected Body STEP`.
2. **Parameters & Defaults (`parameters_defaults`):**
   - `.tcproj v3`: `schemaVersion = 3` (tương thích ngược đọc 100% `.tcproj v2` & `.tubeproj`), `embedCachedBrepZ = true` (`Q2`), `maxDecompressedCacheBytes = 64 MiB`, `maxCompressionRatio = 100.0`, `hashAlgorithm = SHA-256`.
   - `Export STEP`: `stepSchema = AP214`, `units = MM`, `validateBRep = true`, `solidOnlyFilter = false` khi người dùng chọn trực tiếp một `SurfaceShell` / `true` mặc định khi gọi `Export Fabrication Pack`, `allowSurfaceShells = !solidOnlyFilter` (`Q3`), `splitByPanelUid = false` (bật `true` xuất từng file `Panel_*.step`).
3. **On-Canvas Affordances (`affordances`):** Feature mang `WARN_MISSING_TOPOREF` hiển thị icon tam giác vàng `#D97706` (`Photo Booth`) / `#FBBF24` (`Dark Sky`) trên Zone A + bóng mờ wireframe kết quả gần nhất trên 3D; banner cảnh báo `WARN_STEP_CONTAINS_SURFACE_SHELL` nổi bật nền hổ phách `#FEF3C7` chữ `#92400E` (`Photo Booth`) / nền `#451A03` chữ `#FCD34D` (`Dark Sky`) ngay đầu dialog Export STEP (không thể bỏ qua nhầm).
4. **Domain Math / Kernel / DFM (`math_protocol`):** Layer 2 `StepPartExporter` (`StepPartExporter.cpp:132-151`): với `BodyKind::Solid` bắt buộc `TopAbs_SOLID` + `BRepCheck == Valid` + `Volume > 1e-9`; với `BodyKind::SurfaceShell` khi `allowSurfaceShells == true` bắt buộc `TopAbs_SHELL` + `BRepCheck == Valid` (bỏ qua `Volume > 1e-9`); xác minh STEP round-trip `relVolErr < 1e-6`, `0` cạnh 6-pole; `.tcproj v3` reload cache `< 0.5 s` (ngưỡng cứng `< 1.0 s`, `GB-SF-11`).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Ghi đĩa 100% nguyên tử bằng `QSaveFile` (không bao giờ làm hỏng file gốc nếu mất điện/đầy đĩa); `Re-attach Reference` ghi 1 `QUndoCommand`; định dạng `.tcproj v3` & bộ xuất `StepPartExporter` + `.obj` quad dùng chung mã nguồn Layer 2 tương thích 100% Desktop ↔ Web Lite WASM (`TubeScript` `export_step(...)`, `GB-SF-12`); bảo toàn `FeatureRegistry::allDefinitions().size() == 17` và `MainWindow.cpp == 380`.
6. **Edge-Cases & Failure Modes (`edge_cases`):** File `.tcproj v3` có `cachedBrepZ` bị giả mạo zip-bomb (`> 64 MiB` hoặc tỷ lệ `> 100×`) hoặc sai `cageSha256` → từ chối giải nén bằng `ERR_CACHE_CORRUPT_OR_ZIPBOMB`, tự fallback rebuild sạch từ `SubDCage` (`GB-SF-NEG-06`); bật `Solid-only` khi chỉ có `SurfaceShell` → chặn với `ERR_STEP_SHELL_BLOCKED_SOLID_ONLY`; bấm `Ctrl+S` lúc `AsyncBRepConvert` đang chạy → chờ đồng bộ an toàn không ghi dữ liệu nửa chừng (`RT-10`).

---

#### `INS-SF-04 / F07` — Nhóm `DEFER` Wave 2 (`SF-02, 10, 22, 24, 28, 31`) Trong Command Finder `[S]` & Kiểm Kê `EXCLUDE`
- **Disposition:** `DEFER` *(Wave 2 Roadmap — 0 Silent Omissions)* | **Command ID & Shortcut:** `surf.wave2.*` hiển thị tường minh trong Command Finder `[S]` (`Surface / Sub-D (Wave 2 Roadmap)`): `surf.wave2.torus_cone`, `surf.wave2.align_geom`, `surf.wave2.deform_quadize`, `surf.wave2.bake_lod`, `surf.wave2.g2_3dsketch`, `surf.wave2.power_shell_dim` | **Use-Case:** Quản trị lộ trình Wave 2 & Zero-Stub Rule
- **Nguồn tham chiếu hành vi:**
  - **[Học từ Power Surfacing]:** `R100` tr.7–9 (`SF-02`), tr.31 & tr.70 (`SF-10`), tr.38, tr.53–54, tr.73–74 (`SF-22`), tr.55–56, tr.61, tr.88, tr.115 (`SF-24`), tr.15, tr.60, tr.63–65 (`SF-28`), và Power Surfacing v5–v11 (`SF-31`).
  - **[Học từ CAD khác]:** Mẫu kiểm kê tường minh `INS-SW-12 / F06-DEFER-PHASE2` (`appendSheetMetalPhase2FinderItems` trong `src/app/SheetMetalRibbonSpecs.cpp:103-130`).
  - **[Hành vi TubeCAD tự thiết kế riêng]:** Giữ nguyên tắc **Zero-Stub trên Ribbon Wave 1** (không đặt nút chết lên Tab 17 nút), nhưng đăng ký đầy đủ `6` mục `DEFER` Wave 2 vào Command Finder `[S]` kèm mô tả lộ trình và gợi ý công cụ thay thế sẵn có ở Wave 1; đồng thời ghi nhận minh bạch `5` mục `EXCLUDE` (`SF-14`, `SF-24b`, `SF-29`, `SF-33`, `SF-34b`) có lý do kỹ thuật rõ ràng để đạt **0% bỏ sót im lặng**.
- **Golden Benchmarks:** `GB-SF-UI-01` *(Command Finder `[S]` & Zero-Stub verification)*

##### [A] Step-by-Step Operator Workflow
1. **Bước 1 (Người dùng tìm lệnh nâng cao qua Command Finder `[S]`):** Kỹ sư quen dùng Power Surfacing nhấn **`S`** (hoặc `Ctrl+Shift+P`) và gõ từ khóa như `"Torus"`, `"G2 Match"`, `"Curve Deform"`, `"Bake LOD"`, `"Align Collinear"` hoặc `"Power Shell"`.
2. **Bước 2 (Phản hồi tường minh, không im lặng):** Command Finder hiển thị kết quả thuộc nhóm **`Surface / Sub-D (Wave 2 Roadmap)`** với nhãn rõ ràng (vd `G2 Curvature Match & 3D Sketch (Wave 2 Roadmap)`).
3. **Bước 3 (Hướng dẫn công cụ thay thế khả dụng ở Wave 1):** Khi người dùng click chọn mục Wave 2, hệ thống không báo lỗi crash hay im lặng mà hiện thông báo gọn nêu rõ trạng thái Wave 2 và gợi ý ngay lệnh thay thế sẵn có ở Wave 1 (vd `G2 Match` → dùng `CAD Match G0/G1` tại `Flatten / Pin`; `Power Shell 5.0` → dùng `Diagnostic Thicken`; `Bake LOD` → dùng `Shrink Wrap L1`).
4. **Bước 4 (Đóng nhanh):** Nhấn `Esc` đóng Command Finder trở về thao tác bình thường (`0` tác động lên tài liệu).

##### [B] 6-Facet Behavior Contract
1. **Pre/Post-Selection & Tree Sync (`selection_sync`):** Không đặt bất kỳ nút chết/stub nào lên 17 nút của Ribbon Tab #7; toàn bộ `6` mục chỉ xuất hiện trong danh mục tìm kiếm của Command Finder `[S]`.
2. **Parameters & Defaults (`parameters_defaults`):** Danh mục cứng 6 mục `DEFER` Wave 2 (`appendSurfaceWave2FinderItems`):
   - `surf.wave2.torus_cone` (`SF-02` — `Torus`, `Cone`, `Draw on Plane`);
   - `surf.wave2.align_geom` (`SF-10` — `Align Collinear / Parallel / Perpendicular / Equal Length`);
   - `surf.wave2.deform_quadize` (`SF-22` — `Curve Deform`, `Quadize`, `Hinge`, `Bend / Twist / Taper`);
   - `surf.wave2.bake_lod` (`SF-24` — `Bake into Local-Frame LOD L1–L2`);
   - `surf.wave2.g2_3dsketch` (`SF-28` — `G2 Curvature Match` & `Create 3D Sketch` from Sub-D Edges);
   - `surf.wave2.power_shell_dim` (`SF-31` — `Power Shell 5.0` / `Dimension-Driven Sub-D`).
   Và 5 mục `EXCLUDE` vĩnh viễn đã đối soát: `SF-14` (Command History Player, tr.33), `SF-24b` (Sculpt LOD 3–4 ZBrush, tr.55–56), `SF-29` (Footwear Spatial Constraints, tr.68–69), `SF-33` (`.lxo/.ztl`, UV/Texture/Displacement; chỉ giữ `.obj` quad tr.80, 82), `SF-34b` (Edit Selected trực tiếp lên lưới scan 10M tris, tr.103–105).
3. **On-Canvas Affordances (`affordances`):** Hiển thị tag màu trung tính `(Wave 2 Roadmap)` sắc nét trong danh sách `[S]` trên cả `Photo Booth` (`#475569` trên `#F1F5F9`) & `Dark Sky` (`#94A3B8` trên `#1E293B`) (`0` cắt chữ, `0` emoji).
4. **Domain Math / Kernel / DFM (`math_protocol`):** Bảo toàn thiết kế mở trên `SubDCage` và `.tcproj v3` (có khe mở rộng JSON `wave2Ext{}` cho `LocalFrameLod`, `G2Constraints`, `DeformStack` mà không phá vỡ tương thích ngược).
5. **Lifecycle, Undo & Persistence (`lifecycle`):** Kích hoạt mục Wave 2 trong `[S]` chỉ hiển thị thông báo hướng dẫn, `0` ghi `QUndoCommand`, `0` đánh dấu tài liệu dirty; khóa JSON `wave2Ext{}` tương thích xuôi trên cả Desktop & Web Lite WASM (`TubeScript` bỏ qua an toàn khóa Wave 2 chưa hỗ trợ).
6. **Edge-Cases & Failure Modes (`edge_cases`):** Nếu mở file `.tcproj` tương lai chứa khóa `wave2Ext` chưa hỗ trợ ở phiên bản hiện tại → bỏ qua an toàn có ghi log cảnh báo mà không crash hay mất dữ liệu `SubDCage` gốc (phòng vệ trải nghiệm kỹ sư mới `RT-06`, đảm bảo không phát sinh `ERR_CACHE_CORRUPT_OR_ZIPBOMB` nhầm cho khóa mở rộng hợp lệ).

---

## 5. Cổng Quyết Định Đã Khóa (`Q1..Q6 LOCKED`) & Lộ Trình Chuyển Tiếp

Toàn bộ 6 quyết định đã được User phê duyệt & khóa cứng ngày `2026-12-05` (đồng bộ 100% với [`ARCH-SPEC-SF-01`](2026-12-05-surface-subd-workflow-and-behavior-architecture.md#L448)):
1. **`Q1` (`LOCKED`):** **17 nút Ribbon** (`1,026 px <= 1,366 px`, dư `340 px`, `17/17` SVG, `0` double `"▾ ▾"`), tách riêng Hero #17 **`Fairing Boss`** (`surf.fairing_boss`).
2. **`Q2` (`LOCKED`):** Bật mặc định **`cachedBrepZ`** (`cageSha256` + zip-bomb guard `<= 64 MiB`, `<= 100×`) trong `.tcproj v3` mở file `< 0.5 s` (có checkbox tắt trong Save Options).
3. **`Q3` (`LOCKED`):** Cho phép `Export STEP` xuất kèm **`BodyKind::SurfaceShell`** có banner cảnh báo `WARN_STEP_CONTAINS_SURFACE_SHELL` và bộ lọc `Solid-only`.
4. **`Q4` (`LOCKED`):** Triển khai ngay **`4 Wheel Arch Envelopes`** (`WheelArchEnvelopeBuilder`, `< 200` dòng `.cpp` Layer 1) ngay trong Wave 1.
5. **`Q5` (`LOCKED · PASSED 2026-12-05`):** **Spike Headless `P5`** (`OcctSurfaceTrimSplitOps`: `Overbuild & Trim` + `Split Panels + Gap 4 mm` trên Master `800×400` và vỏ thật `PG1` `3,082f / 2,582f`) đã **100% PASS** (`SurfaceTrimSplitP5Test` CTest `#137`, `23/23` ca đối kháng `[P5-5]`, `7/7` file `.step` đã kiểm chứng trực quan trên SolidWorks) và 4 phát hiện thực nghiệm đã được cập nhật đầy đủ vào `INS-SF-04/F03..F04`.
6. **`Q6` (`LOCKED`):** Hồ sơ trực quan Inspire (`INS-SF-01..04`) đặt độc lập tại **`docs/upgrades/mini-cad/inspire-surface/`** với mã nguồn đánh số từ **`R100+`**.
