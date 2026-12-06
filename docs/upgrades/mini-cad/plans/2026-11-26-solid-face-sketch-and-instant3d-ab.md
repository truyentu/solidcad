# Execution Plan — Solid Face Sketch Workflow & Multi-Directional Instant3D (Packages A & B)

- **Date:** 2026-11-26
- **Task ID:** `SW-FACE-SKETCH-INSTANT3D-AB`
- **Authorization:** User explicitly authorized sequential execution (`"triển khai A và B lần lượt"`).
- **Architecture Constraints:**
  - Strict 4-layer acyclic boundaries (`TubeCAD.Geometry` -> `TubeCAD.Model` -> `TubeCAD.Viewer` -> `TubeCAD.UI` / `TubeCAD.App` / `src/app`).
  - Every new/non-ratcheted `.cpp <= 550` lines, `.h <= 220` lines.
  - Zero edits to `src/app/MainWindow.cpp` (`380 < 400` lines) and zero edits to `docs/upgrades/mini-cad/inspire-solidworks/approved/` or `sources/`.

---

## Package A — Solid Face -> Sketch Selection Parity & Multi-Directional Instant3D

### Scope & Acceptance Criteria
1. **Solid Face Hover & Selection Highlight (`src/viewer/SolidFaceSelectionOverlay.{h,cpp}`):**
   - Hovering an unoccluded 3D solid face highlights the face in translucent orange (`#FF8C00`) + true B-Rep outer/inner wire edges (`0` internal mesh triangulation diagonals).
   - Left-clicking a 3D solid face highlights that exact `TopoDS_Face` in SOLIDWORKS cyan-blue (`#0095FF`) + crisp boundary edges.
2. **Floating Quick-Action Bar & Pre-Selection / Double-Click Sketch Entry:**
   - `PlaneContextToolbar` supports `showForSolidFace(faceLabel)` (`[Sketch]`, `[Normal To (Ctrl+8)]`, `[Slice STL]`, hiding datum-only `[Hide]`) and avoids overlapping `Instant3DRulerOverlay`.
   - Clicking a planar solid face pre-populates `SketchSessionController::setPreselectedSolidFacePlane(...)` so clicking Ribbon `Sketch` (`part.new_sketch` / `datum.new_sketch`) or `[S] -> Sketch` immediately creates a new 2D `Sketch` on that face (centered on the projected face centroid) and aligns camera `Normal To`.
   - Double-clicking LMB directly on a planar solid face immediately creates and enters a new 2D `Sketch` on that face.
3. **Datum Plane vs Solid Face Occlusion Priority (`SolidWorksGestureClassifier::isPlaneOccludedBySolid`):**
   - Any opaque solid face in front of or coplanar with a Datum Plane (`solidRayDepth <= planeRayDepth + 0.75`) occludes the plane (including plane border/edge-on segments lying on or behind the solid).
   - Default backdrop planes (`Front / Top / Right`, `planeId < 0`) never steal interior or edge-on midline clicks where `solidRayDepth > 0`; their protruding outer borders/labels in empty space (`solidRayDepth <= 0`), Scene Browser, Feature Tree, and `Shift+O Select Other` remain 100% selectable.
4. **Multi-Directional Instant3D (`src/app/Instant3DManipulatorOps.{h,cpp}`, `Instant3DRulerOverlay`):**
   - **Flip-Through-Zero:** Dragging an `ExtrudeFeature` or `CutExtrudeFeature` arrow across `0 mm` reverses `flipDirection` seamlessly and snaps magnitude (`5.0 mm` / `0.5 mm` with `Shift`), with atomic `(depth, flip)` `QUndoCommand` rollback.
   - **Dual Handles (`TwoSides` / `Symmetric`):** `Instant3DRulerOverlay` supports an optional secondary arrow+pill handle (`Dir 2` for `TwoSides`, mirrored handle for `Symmetric`).
   - **True Face Normal & Direct Side-Face Push-Pull:** `OffsetFace` Instant3D uses the exact outward normal and centroid of `faceIndex` (fixing hardcoded `+Z`), and clicking any planar side/back face of a 3D solid binds Instant3D along that exact face's outward normal to push (`+mm`) or pull (`-mm`) that face live via unified `OffsetFaceFeature` + `QUndoCommand` (with `Esc` clean rollback).

---

## Package B — Instant3D Direct Sketch-to-Extrude & Fillet / Chamfer / Revolve Handles

### Scope & Acceptance Criteria
1. **Unconsumed Closed 2D Sketch -> Live Boss / Cut Extrude Drag:**
   - Selecting a finished, unconsumed 2D `Sketch` with `>= 1` closed profile in 3D displays an Instant3D handle at the profile centroid along `sketch.plane().normal()`.
   - Dragging into free space previews (via `SolidFeaturePreviewOverlay`) and commits a Boss `ExtrudeFeature` (`mergeResult = true` when touching/overlapping an active solid body); dragging into an existing solid body automatically switches to Cut preview and commits a `CutExtrudeFeature` on that body; `Esc` cancels cleanly with zero residual feature.
2. **Fillet, Chamfer & Revolve Instant3D Handles:**
   - `FilletFeature` (and active `FilletChamferTool` in Fillet mode): handle drives `radius` (`0.5 mm` snap, `0.1 mm` with `Shift`), guarding against invalid OCCT fillet radii by retaining last valid radius + `QUndoCommand`.
   - `ChamferFeature` (and active `FilletChamferTool` in Chamfer mode): handle drives `distance` (`0.5 mm` snap, `0.1 mm` with `Shift`) with last-valid-shape guard + `QUndoCommand`.
   - `RevolveFeature` / `CutRevolveFeature` (and active `RevolveTool`): tangent handle drives `angle` (`15°` snap, `1°` with `Shift`, clamped `[5°, 360°]`) + `QUndoCommand`.

---

## Files Planned
- **New:**
  - `src/viewer/SolidFaceSelectionOverlay.{h,cpp}`
  - `src/app/SolidFaceSketchCoordinator.{h,cpp}`
  - `src/app/Instant3DManipulatorOps.{h,cpp}`
  - `tests/Unit/test_solid_face_sketch_and_instant3d.cpp`
- **Modified:**
  - `src/viewer/SolidWorksViewportInteraction.h` (coplanar/interior occlusion rule)
  - `src/app/PlaneContextToolbar.{h,cpp}` (`showForSolidFace` + signals)
  - `src/app/SketchSessionController.{h,cpp}` (preselected solid face plane + projected face centroid origin)
  - `libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h` & `libs/TubeCAD.UI/src/Widgets/Instant3DRulerOverlay.cpp` (secondary handle + `swPlaneContextToolbar` obstacle avoidance)
  - `src/app/SelectOtherAndGestureController.{h,cpp}` & `src/app/Instant3DAndGestureEvents.cpp` (delegate to `Instant3DManipulatorOps`, dual-handle drag, live sketch-extrude & side-face push-pull)
  - `src/app/FinishedSketchViewportController.{h,cpp}` & `src/app/SolidWorksInspireWiring.cpp` (wire `SolidFaceSketchCoordinator` and selected-sketch Instant3D notification)
  - `CMakeLists.txt`, `tests/CMakeLists.txt`
