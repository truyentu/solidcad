# VTK 9.3.1 Picking, Visualization & STL Scan Layer Rules

## 1. Immutable Raw Scan vs Display LOD (Never Corrupt Measurement Data)
- **Strict Separation:**
  - `ImmutableRawMesh` (Layer 1): Full-resolution original scan vertices/triangles loaded read-only. ALL geometric fittings (`FitPlane`, `FitCylinder`, `StudExtractor`, `LiveSectionSlice`, `2-Point Caliper`) MUST sample `ImmutableRawMesh`.
  - `DisplayLodMesh` (Layer 3): Decimated or cropped `vtkPolyData` purely for smooth 60 FPS viewport rendering.
- Never overwrite raw mesh buffers with `vtkDecimatePro` / `vtkQuadricDecimation` output (historical finding `SC-G0-03`).

## 2. Layered Selection & Snap Arbitration (`SelectionArbitrator`)
When the user clicks or hovers in the 3D viewport, resolve picks in strict priority order filtered by the active `IInteractiveTool`'s `SelectionMask`:
1. **Priority 1:** Active 3D Gizmo handles (drag arrows, rotation rings, Crop Box faces).
2. **Priority 2:** Sketch vertices / Datum points / Tube centerline endpoints & intersections.
3. **Priority 3:** Datum axes / B-Rep edges / Sketch curves.
4. **Priority 4:** Datum planes / B-Rep faces.
5. **Priority 5:** Reference STL mesh triangles (only when scan picking is unlocked and enabled by the active tool).

## 3. Camera-Facing Anti-Bleed Filter for Thin Sheet-Metal STL
- Thin automotive body panels scanned on both sides frequently cause brush/wand selection to bleed through onto the back surface.
- Filter candidate STL triangles using `dot(triangleNormal, viewDirectionToCamera) > cos(maxAngle)` (default `maxAngle <= 75 deg`) and depth-buffer / ray-first-hit checks when `Front-Facing Only` is active.

## 4. VTK Lifetime & Preview Actor Hygiene
- Always use `vtkSmartPointer<T>` (`vtkNew<T>` for local scope). Never mix raw `Delete()` with `vtkSmartPointer`.
- Every `IInteractiveTool` owns its preview actors through a scoped `PreviewGroup` handle that **guarantees removal** on both `commit()` and `onCancel()` — zero orphaned ghost actors left in the renderer.
- Never call `vtkRenderer::Render()` inside tight per-triangle loops; batch polydata updates and trigger a single `renderWindow->Render()` at the end of the interaction step.
