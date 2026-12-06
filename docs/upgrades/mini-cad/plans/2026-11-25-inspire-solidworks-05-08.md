# Execution Plan — Selective SOLIDWORKS `inspire` Wave 2 (`INS-SW-05..08`)

- **Date:** 2026-11-25
- **Program:** `SC-CAD-UPGRADE` — Selective SOLIDWORKS `inspire` Wave 2 (`INS-SW-05..08`)
- **Approval:** User approved Wave-2 design dossiers (`"đồng ý"`), frozen at `B01` (`DEC-INS-SW-05-B01` .. `DEC-INS-SW-08-B01`) in [APPROVALS.md](../inspire-solidworks/APPROVALS.md).
- **Deferred Boundaries:** Sheet Metal (`Base Flange / Edge Flange / Flat Pattern`) explicitly deferred; Phase 5 (`Batch 12`: `ITubeUnfoldAdapter`, `FABRICATE` Split-View, `6m Bar Nesting`, `TKXCAF Assembly`, `.tcjob/.tccalib`) remains paused awaiting explicit approval.

## 1. Scope & Approved Baselines (`B01`)

1. **`INS-SW-05` — Precision Selection & Direct Manipulation (`Select Other`, `8-Way Mouse Gestures`, `Instant3D`):**
   - `SelectOtherPopup`: Ray-sorted candidate list across STL scan, CAD faces/edges, Roll Cage tubes, and Datum planes (`SelectionArbitrator::selectOtherCandidates`), hover/wheel highlight, LMB select, RMB temporary hide (`[RMB Hid]`).
   - `MouseGestureWheelOverlay`: RMB drag `>= 14 px` opens contextual 8-sector radial gesture wheel (`SKETCH 2D RING` vs `3D PART RING`), `< 44 px` center cancel, `< 14 px` normal RMB context menu.
   - `Instant3DRulerOverlay`: Projected 3D drag arrow + graduated millimeter ruler (`5.0 mm` snap, `Shift` = `0.5 mm`) synced live with `ExtrudeCutTool` / `OffsetFaceTool` / selected `ExtrudeFeature`.

2. **`INS-SW-06` — Complete 2D Sketcher Powerhouse:**
   - `SketchWave2Ops`: `filletCornerKeepSharp2D` (virtual sharp preservation + optional `Equal` constraint), `chamferCorner2D` (`Distance-Distance` & `Angle-Distance` + virtual sharp), `mirrorEntitiesSymmetric2D` (`Copy` + `Symmetric` constraint), `linearPatternWithSkip2D`, `circularPatternWithSkip2D`, `addInscribedOrCircumscribedPolygon` (`Inscribed Across-Flats` vs `Circumscribed` + construction circle), `addThreePointRectangle`.
   - `SketchWave2Tools` & `SketchFastAssistant`: Interactive `Fillet2D` / `Chamf2D`, `Mirror`, `Pattern` (`Linear 2D` / `Circular 2D`), `Rect ▾` flyout (`Center | Corner | 3-Point Skew`), and `Polygon` (`Inscribed Wrench Flats` toggle); non-truncating `SKETCH 2D` Ribbon at `1366×768`.

3. **`INS-SW-07` — Extended Solid & Weldment Fabrication:**
   - `RevolveFeature` / `CutRevolveFeature` + `RevolveTool`: Boss vs Cut toggle, arbitrary 2D centerline / picked sketch line / 3D axis (`setAxis`), `Blind` vs `Mid-Plane` symmetric angle, `Selected Contours`, and live shaded 3D preview.
   - `ShellTool` & `OffsetFaceTool`: Direct 3D solid face ray-picking (`multi-face open` or `0-face` hollow cavity on `Shell`; push-pull face pick on `Offset Face`) + live shaded preview via `SolidDirectPickCoordinator`.
   - `RibFeature` + `RibTool`: Single open/closed 2D web sketch extruded `Parallel` or `Normal` to sketch (`Both | First | Second Side`, `Flip Material Side`), extended & fused cleanly into target solid (`BRepCheck_Analyzer` valid).
   - `TubeEndCapBuilder` (`libs/TubeCAD.TubeCore`) + `TubeEndCapTool`: `Outward | Inward | Internal` circular/profile tube end caps with TIG weld setback (`Thickness Ratio` or `Offset`) and `FlatPlateDxfExporter` 1:1 DXF compatibility.

4. **`INS-SW-08` — Parametric Re-Attachment & Engineering Evaluate:**
   - `PartHistoryOps::reattachSketchPlane` + `CadEvaluateAndSketchPlaneController`: RMB `Edit Sketch Plane…` on Sketch items in `FeatureTreeWidget` / `ParametricTimelineBar` rebinds `Sketch::setPlane` onto any `ReferencePlane` or planar 3D face and recomputes downstream features cleanly.
   - `eval.section_3d`: Hardware `vtkPlane` 3D Section View across CAD solids, Roll Cage tubes, and optional STL scan (`Front/Top/Right/Active Plane`, `Offset`, `Flip`, translucent section guide plane).
   - `MassPropertiesCalculator` + `eval.mass_props`: Exact `BRepGProp` Volume, Surface Area, Mass (`kg` / `g` across 5 shop materials + custom density), Center of Mass `(X, Y, Z) mm` with 3D `COM` viewport marker, Principal Moments of Inertia, and `Copy to Clipboard` (strictly excluding STL reference meshes).

## 2. Architecture & File-Size Guardrails

- **Layer 1 (`TubeCAD.Geometry`, `TubeCAD.Scan`):** C++17 + Eigen3 only.
- **Layer 2 (`TubeCAD.Model`, `TubeCAD.TubeCore`):** ZERO `VTK`, ZERO `QtWidgets`, ZERO `QtGui`.
- **Layer 3/4 (`TubeCAD.App` tools):** ZERO `VTK`, ZERO `QtWidgets` (`PropertySchema` declarative fields only).
- **File Caps:** Every new `.h <= 220` lines, every new `.cpp <= 550` lines; `src/app/MainWindow.cpp` stays untouched at `380 < 400` lines.

## 3. Verification Gates

1. **Headless Unit & Integration CTest (`67/67` Release):** `SolidWorksInspireWave2Test` (`tests/Unit/test_solidworks_inspire_05_08.cpp`) + `ArchitectureGuardrailsTest` (`0` violations) -> `debug_output/inspire-sw-05-08/ctest-release.xml`.
2. **Live Windows Computer Use (`1366×768` on `PG1_aligned.stl`):** Visual & interactive verification of all 4 Wave-2 packages against frozen `approved/INS-SW-05..08/B01/ui/*.png`, clean app exit (`0` orphan `TubeCAD.exe`), and `ControlStatus(release=true)`.
