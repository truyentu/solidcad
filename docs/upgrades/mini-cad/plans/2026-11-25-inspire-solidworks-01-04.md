# Execution Plan — Selective SOLIDWORKS Inspire Suite (`INS-SW-01..04`, Frozen Baselines `B01`)

- **Date:** 2026-11-25
- **Authority:** `docs/upgrades/mini-cad/inspire-solidworks/APPROVALS.md` (`INS-SW-01`, `INS-SW-02`, `INS-SW-03`, `INS-SW-04` all frozen at `B01`, `approval_tool.py verify` = `PASS`)
- **User Authorization:** Verbatim *"đồng ý thiết kế"* following *"Phương án B: Chuẩn bị tiếp hồ sơ REVIEW.html cho cả 3 gói còn lại (INS-SW-02..04) để duyệt thiết kế một lượt rồi mới code"* and *"sau đó tiến hành impliment rồi dùng computer use test workflow thực tế"*.

## 1. Guardrail & Modularity Constraints
- `src/app/MainWindow.cpp` (`380 < 400`) MUST NOT grow.
- Legacy ratchet files (`VTKViewerWidget.cpp = 1188`, `SketchInteractorStyle.cpp = 912`, etc.) MUST NOT grow by even 1 line.
- Every new `.h` `<= 220` lines; every new `.cpp` `<= 550` lines (target `<= 320` lines to pass both `check_guardrails.ps1` and `audit_modularity.py`).
- Layer 1 & Layer 2 (`libs/TubeCAD.Model`) remain 100% free of `QtWidgets` and `VTK`.

## 2. Vertical Slice Breakdown

### Slice 1 — `INS-SW-01` (`B01`): ViewCube, `Spacebar` 26-View Selector, `Normal To` Flip `180°`, `[S]` Shortcut Bar & `[D]` Pointer Confirm / Breadcrumbs
- **Layer 2 (`libs/TubeCAD.Model`):**
  - `include/TubeCAD/Model/Core/ViewOrientationMath.h` + `src/Core/ViewOrientationMath.cpp`: 26-view unit vectors (6 faces, 12 edges, 8 Iso/Dimetric/Trimetric corners), local plane `Normal To` camera pose with `NormalFlipState` (`+1` -> `-1` `180°` flip on 2nd consecutive press preserving upright `YAxis = Normal × XAxis`, auto-reset `> 5°` orbit), and nearest global `XYZ` plane fallback.
- **Layer 4 (`libs/TubeCAD.UI` & `src/app/`):**
  - `ViewportHudOverlay`: add `Orient [Space]`, `⌖ Normal`, and Sketch-mode `Numeric Input: ON · Auto-Rel: ON` toggle chip.
  - `SolidWorksViewCubeWidget.{h,cpp}`: top-left persistent 3D beveled ViewCube + `↺ 90° / ISO / ↻ 90°` + `⌖ Normal To` pill with `-N 180°` badge + `SelectionBreadcrumbBar` (`Body ▸ Feature ▸ Sketch ▸ Plane`).
  - `SolidWorksInContextPopups.{h,cpp}`: `SpacebarOrientationOverlay` (grid + 26-facet 3D View Selector Cube with exploded `LEFT/BACK/BOTTOM` paddles + `Pin` + `+ Save View`), `ShortcutBarPopup` (`[S]` at cursor + live `Search All Commands` + `+ Pin`), and `PointerConfirmPill` (`[D]` `[✓ OK | ✕ Cancel]` at cursor).
  - `src/app/ViewAndShortcutController.{h,cpp}`: coordinates shortcuts (`Space`, `Ctrl+Space`, `Ctrl+1..8`, `S`, `D`), camera application, and breadcrumb jumps.

### Slice 2 — `INS-SW-02` (`B01`): 2D Fast Sketcher (`Auto-Relations`, `Numeric Input`, `Center Rect`, `Centerline`, `Power Trim`, `Convert` & `Intersection Curve`)
- **Layer 2 (`libs/TubeCAD.Model`):**
  - `include/TubeCAD/Model/Sketch/SketchFastOps.h` + `src/Sketch/SketchFastOps.cpp`:
    - `SketchInferenceEngine`: real-time `H`, `V`, `Coincident`, `Midpoint`, `Perpendicular`, `Parallel`, `Tangent`, `Concentric` inference + SolveSpace constraint commit with over-constraint rollback.
    - `createEntityWithDrivingDimension`: `Line`, `Circle`, `CornerRect`, `CenterRect` (with construction diagonals) + conditional SolveSpace `SmartDimension` lock.
    - `powerTrimStroke`: multi-segment drag-trail trim (`keepAsConstruction` option).
    - `convert3DEdgesToSketch` & `intersect3DShapeWithSketchPlane` (`BRepAlgoAPI_Section` slicing 3D Solid Bodies & Roll Cage Tubes `<= 0.01 mm`).
- **Layer 4 (`libs/TubeCAD.App` & `src/app/`):**
  - `libs/TubeCAD.App/tools/sketch/SketchConvertIntersectTool.{h,cpp}`: `sketch.convert_entities`, `sketch.intersection_curve`, `sketch.power_trim`.
  - `src/app/SketchFastAssistant.{h,cpp}`: non-intrusive `eventFilter` on `VTKViewerWidget` during Sketch 2D providing yellow relation badges, cyan wake lines, floating `On-Screen Numeric Input` (`Tab` / `Enter`), direct `Centerline`, `Center Rect`, and `Power Trim` drag trail (`Shift` = Extend).

### Slice 3 — `INS-SW-03` (`B01`): Direct 3D Picking & Live Preview (`Extrude Contours/Merge/Up-to-Body`, `Fillet` 3D Edge Pick, `Hole Wizard` Multi-Point, `Mirror` Arbitrary Plane)
- **Layer 2 (`libs/TubeCAD.Model`):**
  - `include/TubeCAD/Model/Core/SolidEdgeSelector.h` + `src/Core/SolidEdgeSelector.cpp`: 3D ray-to-edge picker, `G1` tangent chain collector (`collectTangentChain`), concentric circular-edge center finder, and `TopoRef` edge binding on `FilletFeature` & `ChamferFeature`.
  - `ExtrudeFeature` / `CutExtrudeFeature`: `selectedProfileIndices`, `fromOffsetMm`, `mergeResult` (Boolean Fuse vs independent `New Body`), and `ExtrudeDirection::UpToBody` (`targetUpToShape` + `weldOffsetGapMm`).
  - `HoleWizardFeature`: multi-point `entryPoints` vector (`>= 1` holes in one feature).
- **Layer 4 (`libs/TubeCAD.App` & `src/app/`):**
  - Upgrade `ExtrudeCutTool`, `FilletChamferTool` (`allEdges = false` selective edges + `Tangent Propagation` + `Full Preview`), `HoleWizardTool` (multi-point `Positions` + concentric snap + DIN 3124 check), and `Pattern3DTool` (arbitrary `ReferencePlane` / `Symmetry Plane` / `Solid Face` / `Datum Axis` + live preview), coordinated via `src/app/SolidDirectPickCoordinator.{h,cpp}`.

### Slice 4 — `INS-SW-04` (`B01`): Parametric History Loop (`Edit Feature`, `Edit Sketch Plane`, `Suppress/Delete`, `Rollback Bar` & `What's Wrong`)
- **Layer 2 (`libs/TubeCAD.Model`):**
  - `include/TubeCAD/Model/Documents/PartHistoryOps.h` + `src/Documents/PartHistoryOps.cpp` + `PartDocument` `rollbackIndex`:
    - `setRollbackIndex` & mid-history feature insertion at `rollbackIndex`.
    - `reattachSketchPlane` with DAG cycle guard & `flipNormal`.
    - `parentsOf` / `childrenOf` dependency queries & `collectWhatIsWrongDiagnostics` (`WARN_MISSING_TOPOREF`, `ERR_*`).
- **Layer 4 (`libs/TubeCAD.UI` & `src/app/`):**
  - `ParametricTimelineBar`: interactive `Rollback Bar` handle, `nodeDoubleClicked`, suppressed & warning visual states.
  - `FeatureTreeWidget`: `Edit Sketch Plane…`, `Rollback to Here`, `Roll to End`, `What's Wrong…`, parent/child tinting.
  - `src/app/ParametricHistoryController.{h,cpp}`: reopens `FloatingCommandCard` with existing feature parameters + live preview + atomic `QUndoCommand` rebuild on `OK` (or clean restore on `Cancel`), `Edit Sketch Plane` workflow, and `What's Wrong` dialog with 1-click `Re-pick Missing Edge…` / `Suppress`.

## 3. Verification Gates
1. **Headless TDD (`RED` -> `GREEN`):** `tests/Unit/test_solidworks_inspire_01_04.cpp` (`SolidWorksInspireSuiteTest`).
2. **Full Regression & Guardrails:** `66/66` CTest Release PASS + `check_guardrails.ps1` (`0` violations) + `audit_modularity.py` on all newly added files (`0 FAIL`).
3. **Live Windows Computer Use End-to-End Walkthrough:** Launch `out/vscode-build/bin/Release/TubeCAD.exe`, load `PG1_aligned.stl`, visually verify & click-test `INS-SW-01` (ViewCube, `Spacebar` 26-view cube, `Normal To` `180°` flip, `S` bar, `D` pill), `INS-SW-02` (Sketch auto-relations, numeric input, Center Rect, Power Trim, Tube Intersection Curve), `INS-SW-03` (Extrude Contours/Merge, selective 3D Edge Fillet preview, Multi-Point Hole Wizard, Mirror across plane), and `INS-SW-04` (double-click Edit Feature rebuild, Edit Sketch Plane, Rollback Bar), comparing live screenshots against `approved/INS-SW-01..04/B01/` via `read_file` and releasing desktop control cleanly.
