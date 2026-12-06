# Plan: Commercial CAD UX Remediation — Wave 1 & Wave 2 (8 Locked Items)

- **Date:** 2026-11-27
- **Task ID:** `SW-UX-WAVE1-WAVE2-01..08`
- **Authorization:** User explicitly approved sequential execution (`"triển khai Chặng 1 → Chặng"`).
- **Guardrail Constraints:**
  - `MainWindow.cpp` unchanged (`380 < 400`).
  - Every new/non-ratcheted `.cpp <= 550` lines, `.h <= 220` lines; zero growth on any ratcheted file; zero file deletions.

## Wave 1 Scope (Items 1, 2, 3, 4, 6)
1. **Item 1 — Active Sketch Plane Boundary & Label Retention:**
   - `ReferencePlaneVisualizer`: add `setSketchContextPlane(int planeId)` / `setSketchContextCustomPlane(std::optional<Plane>, QString)` so entering Sketch mode hides distracting non-active planes while keeping a crisp, pick-disabled (`PickableOff`) translucent frame + corner label of the active Sketch plane (`Front`, `Top`, `Right`, Constructed Plane, or Solid Face frame).
2. **Item 2 — Direct Interactive Canvas Click-Drawing for `Slot` & `Polygon` (`SketchSlotPolyCanvasDriver`):**
   - `Slot`: LMB `P1` -> LMB `P2` -> mouse-move live obround preview + LMB `P3` width commit (with `QUndoStack` + 2-way sync into `FloatingCommandCard` fields `cx, cy, length, width, angle`).
   - `Polygon`: LMB `Center` -> mouse-move live N-gon + construction circle preview + LMB `Rim` radius/rotation commit (respecting live `Sides` and `Inscribed / Circumscribed` on the card).
3. **Item 3 — SOLIDWORKS Reference Plane Transparency & Crisp Decoupled Border:**
   - `ReferencePlaneVisualizer`: decouple interior fill opacity (`normal = 0.07`, `hover = 0.13`, `selected = 0.18`) from crisp dedicated border wire actors (`opacity = 0.88..0.98`), preventing visual muddiness over 3D solids while keeping borders razor-sharp.
4. **Item 4 — Viewport HUD Anti-Overlap (`SelectionBreadcrumbBar` vs `PlaneContextToolbar`):**
   - `PlaneContextToolbar::repositionInViewport()`: inspect visible `SelectionBreadcrumbBar` / `#swSketchActiveToolPill` siblings on `m_viewport` and shift `y` below them (`bottom + 8 px`) when overlapping horizontally.
5. **Item 6 — `Revolve` Picked Axis Direct `SketchLine` Picking & Self-Intersection Diagnostics:**
   - `SolidDirectPickCoordinator` + `RevolveTool`: prioritize picking `SketchLine` segments (`<= 12 px` screen distance) of the target Sketch before background 3D solid edges; update `setPickSlotCount(0, 1)`, draw the active revolution axis arrow/line on `SolidFeaturePreviewOverlay`, and surface explicit `AXIS_CROSSES_PROFILE` error diagnostics when a chosen line crosses the profile interior.

## Wave 2 Scope (Items 5, 7, 8)
6. **Item 7 — Commercial UX & True In-Place Preview for `Fillet`, `Chamfer` (& `Shell`):**
   - `FilletChamferTool`: default `m_allEdges = false` (`0 selected` on open); dynamic schema hides `Dist 2` in `Fillet` mode and adds `Chamfer Mode: Symmetric (D×45°) | Two Distances (D1×D2)` + `Flip D1/D2` (`m_flipChamferSides`, passing second adjacent face in `ChamferFeature`).
   - Selective 3D edge pre-selection orange hover (`<= 10 px` screen-space, front-occluded filtered) + cyan selected-edge wires (`SolidEdgeHighlightOverlay`).
   - **In-Place Modified Body Preview (`SolidToolController` + `SolidFeaturePreviewOverlay`):** when previewing body-modifying features (`Fillet`, `Chamfer`, `Shell`, `SplitBody`, `OffsetFace`), temporarily render un-targeted bodies + modified target body in realistic solid material while highlighting ONLY newly generated/modified faces (`BRepFilletAPI_MakeFillet::Generated`, `MakeChamfer::Generated`) in gold/cyan — eliminating full-body blue wash and sharp-corner occlusion!
7. **Item 8 — `Sweep`, `Loft`, and `Split Body` Viewport Picking & Unlimited Sketch Lists:**
   - Remove `takeLastUpTo4` cap in `SweepLoftTools.cpp` (`FloatingCommandCard` auto-switches to `QComboBox` for `> 4` items); support multi-section (`2+`) `LoftTool` picking; wire direct 3D viewport Sketch ray/screen picking for `SweepTool` (`Profile` -> `Path` with distinct highlights) and `LoftTool` (`Sections`), plus direct `Target Body` + `ReferencePlane` / planar solid face picking and live translucent `Split Plane` preview quad for `SplitBodyTool`.
8. **Item 5 — Instant3D 3D Sharp-Edge `Fillet` / `Chamfer (D & D1×D2)` + Direct Keyboard Numeric Input:**
   - Idle 3D edge hover/click (`Sketch <= 10px > Sharp Edge <= 8px > Solid Face`): clicking a sharp 3D edge highlights it cyan, shows `[Fillet R] [Chamfer D×45°] [Chamfer D1×D2]` in `PlaneContextToolbar`, and binds Instant3D handles (Shapr3D pull-direction `Fillet R` vs `Chamfer D`, or SpaceClaim dual setback handles `D1` & `D2` along adjacent Face A / Face B normals!).
   - Universal Instant3D Keyboard Quick-Edit: clicking the `Instant3D` readout pill (or typing `0..9` / `-` while an Instant3D handle is active) opens an inline `QLineEdit` right inside `Instant3DRulerOverlay` (`Tab` switches primary `D1` <-> secondary `D2`, `Enter` commits with `QUndoCommand`, `Esc` cancels).

## Verification
- Automated CTest target `CadUxWave1Wave2Test` (`tests/Unit/test_cad_ux_wave1_wave2.cpp`): RED -> GREEN covering all 8 items.
- Full Release build + full CTest (`73/73` PASS) + `ArchitectureGuardrailsTest` (`0` violations) + live `TubeCAD.exe` relaunch & screenshot verification.
