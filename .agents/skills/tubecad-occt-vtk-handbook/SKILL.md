---
name: tubecad-occt-vtk-handbook
description: >-
  Domain-specific safety rules and pitfall checklists for OpenCASCADE 7.9.0,
  VTK 9.3.1, SolveSpace, Eigen 3.4.0, and Windows/MSVC x64 builds in TubeCAD.
  Use whenever writing or debugging OCCT B-Rep/Boolean/Fillet/STEP code, VTK
  picking/mesh visualization, STL scan processing, or SolveSpace constraints.
---

# TubeCAD OCCT / VTK / SolveSpace Engineering Handbook

Consult the focused reference sheets below before writing geometry, mesh, or picking code in TubeCAD:

- **OCCT B-Rep, Booleans, Tube Notching, STEP & Memory Safety:** Read [occt_boolean_safety.md](./references/occt_boolean_safety.md).
- **VTK Picking Priority, STL Raw-vs-LOD Isolation & Camera-Facing Filtering:** Read [vtk_picking_and_scan_layers.md](./references/vtk_picking_and_scan_layers.md).

## Quick-Check Stack Invariants (Always Enforce)

1. **Units Contract:** Internal TubeCAD coordinate system is **millimeters (`mm`)** and **radians** internally (`degrees` only at UI / YBC / STEP display boundaries). Never double-scale STEP imports/exports (see `DEC-SC-013`).
2. **Windows / MSVC Build Quirks:**
   - Always use native 64-bit CMake (`C:/Program Files/CMake/bin/cmake.exe`), never 32-bit BuildTools CMake (WOW64 breaks `VCRUNTIME140_1D.dll` lookup).
   - Keep `NOMINMAX` and `_USE_MATH_DEFINES` active; avoid naming helper functions `near`, `far`, `min`, or `max` (collides with `minwindef.h`).
3. **SolveSpace Solver Integrity:**
   - Verify actual `SolveSpace` backend execution (`slvs`), never accept a stubbed solver fallback as passing.
   - Always project 2D Sketch coordinates through the general 3D `SketchPlaneFrame (Origin, U, V, N)` — never hardcode `Z = 0` / XY plane assumptions.
4. **Release Assertions in Tests:**
   - All CTest targets run with assertions active via `cmake/TubeCADTestChecks.cmake` (`tests/Support/RequireAssertions.h`). Never silence failing geometry checks by relaxing tolerances.
5. **Living Knowledge Base:**
   - Whenever a real-world STL scan, OCCT edge case, or laser/bender machine test uncovers a new failure mode, add a concise entry to the corresponding file in `references/` so future sessions never repeat the mistake.
