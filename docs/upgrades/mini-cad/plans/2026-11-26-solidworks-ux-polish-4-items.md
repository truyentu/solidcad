# Plan: SOLIDWORKS UX Polish Bundle (4 Slices)

- **Date:** 2026-11-26
- **Task ID:** `SW-UX-POLISH-01..04`
- **Authorization:** User explicitly approved all 4 items (`"triển khai luôn cả 4 hạng mục này (kèm test tự động + build + khởi động lại app"`).
- **Guardrail Constraints:**
  - `MainWindow.cpp` unchanged (`380 < 400`).
  - Ratcheted files (`SketchInteractorStyle.cpp <= 902`, `SketchInteractorStyle.h <= 270`, `SketchVisualizer.cpp <= 1355`, `SketchVisualizer.h <= 391`) MUST NOT grow; shrink and lower ratchet if reduced.
  - All new `.cpp <= 550` lines, `.h <= 220` lines; zero dead stubs; zero file deletions.

## Scope & Quantitative Acceptance Criteria

1. **Slice 1 — Sketch 2D Active Tool Feedback (`SketchActiveToolIndicator`):**
   - Modal `Tab::Sketch2D` tools in `FusionRibbonSpecs.h` set `checkable = true` (one-shot `Constr`, `Extrude`, `Cut`, `Revolve` remain `false`).
   - Re-clicking an active Sketch tool button toggles it OFF to `Select` (`SketchTool::None`); clicking another tool hot-switches directly; `Rect▾` flyout syncs checked state on menu close and offers exit action when active.
   - `SketchActiveToolIndicator.{h,cpp}` drives Ribbon `:checked` exclusivity, custom HiDPI SOLIDWORKS Pencil+Glyph `QCursor` on `VTKViewerWidget`, and floating `#swSketchActiveToolPill` HUD pill.
2. **Slice 2 — Smart Dimension, `Ø` Circle Default, Persistent Dimensions, `Esc` & `Delete`:**
   - `Sketch::addDiameterDimension(circleId, diameter)` constrains `radius = diameter / 2` (`<= 1e-4 mm` error) with `DimensionType::Diameter` (`Ø` prefix) and rejects `<= 0` safely.
   - `SketchInteractorStyle`: enables orange entity hover in `None / SmartDimension / Trim / Offset`; fixes `handleSelectionClick` to pick Curves (`Circle / Line / Arc`) in addition to Points; highlights picked `SmartDimension` target cyan immediately before prompting (`Enter diameter (Ø):` for Circle); `HasPendingOperation()` & `CancelOperation()` include `m_dimensionFirstEntity`; `Escape` cancels pending step then deselects active tool; `Delete`/`BackSpace` deletes selected dimension or sketch entities (with Undo support via `SketchSessionController` / `SketchActiveToolIndicator`).
   - `SketchVisualizer`: dimensions remain visible (`opacity >= 0.85`) after creation instead of disappearing (`0.0`) on unhover; hover/selection shifts color (`#FF8C00` / `#0095FF`) and updates radial/diameter leader cleanly.
3. **Slice 3 — Coplanar Sketch-on-Face Arbitration, Depth Priority & Sketch Context Toolbar:**
   - `DocumentSketchesOverlay`: `SetForceOpaque(true)`, `Opacity(1.0)`, normal lift `0.08 mm`, polygon offset `(-4.5, -9.0)` so translucent `SolidFaceSelectionOverlay` (`-1.2, -1.8`) fails `GL_DEPTH_TEST` on sketch wire pixels and never dims/covers coplanar sketches.
   - `SolidFaceSketchCoordinator` + `FinishedSketchViewportController`: `Sketch (<= 10 px) > Solid Face (> 10 px)` arbitration on hover, click, and double-click.
   - `PlaneContextToolbar::showForSketch(sketchId, sketchName)` exposes `[Edit Sketch] [Extrude] [Cut] [Normal To (Ctrl+8)] [Hide]`.
4. **Slice 4 — Instant3D Exact Sub-Pixel 3D Arrow Projection & Moving `OffsetFace` Anchor:**
   - `Instant3DManipulatorOps::projectHandleAxisToScreen` projects a camera-scaled floating-point reference ray along `dirWorld` (`refLen = max(50 mm, 0.15 * camDist)`) to preserve exact 2D projected normal angle (`<= 1.0 deg` error even at `0.5 mm` offset and `1500 mm` zoom distance), removing the `< 26 px -> QPoint(0, -48)` vertical snap while maintaining `>= 44 px` visual arrow length and graceful head-on fallback.
   - `OffsetFaceNormal` anchors `baseWorld` at `fc + fn * offsetMm` so the arrow sits on the moving face center.

## Verification Plan
- New CTest target `SolidWorksUxPolish4ItemsTest` (`tests/Unit/test_solidworks_ux_polish_4_items.cpp`): RED -> GREEN.
- Full Release build (`TubeCAD.exe` + all test targets) + full `ctest -C Release` (`72/72` PASS) + `check_guardrails.ps1` (`0` violations).
- Relaunch `TubeCAD.exe` via Windows Desktop MCP `App(mode="launch_executable")`, visually inspect via `Screenshot`, and `ControlStatus(release=true)`.
