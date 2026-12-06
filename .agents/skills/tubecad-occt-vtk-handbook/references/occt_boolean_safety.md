# OCCT 7.9.0 Safety & B-Rep Pitfalls in TubeCAD

## 1. Never Let `Standard_Failure` Escape to Qt UI
- Wrap every OCCT modeling, Boolean, fillet, offset, sweep, and STEP I/O call in:
  ```cpp
  try {
      // OCCT operation
  } catch (const Standard_Failure& ex) {
      // Return structured FeatureDiagnostic::Error with ex.GetMessageString()
  }
  ```
- Always check `algo.IsDone()` AND `!result.IsNull()` before passing any `TopoDS_Shape` downstream.

## 2. Validate Produced Shapes Immediately
- Run `BRepCheck_Analyzer analyzer(shape);` in unit tests and before committing destructive CAD features.
- For tube notching (`BRepAlgoAPI_Cut`) and solid Booleans:
  - **Cutter Extension Rule:** Extend the cutter tube/solid slightly past exact tangent/coplanar contact boundaries (e.g., `+1..2 mm` axially when cutting end-copes) to avoid OCCT coplanar tangent Boolean failures.
  - **Fuzzy Tolerance:** Apply bounded `SetFuzzyValue(...)` (e.g., `1e-4 .. 1e-3 mm`) only when needed and document why — never mask millimeter-scale errors with oversized fuzzy values.
  - **Empty/Disjoint Guard:** Explicitly detect when the bounding boxes or shapes do not intersect and return a clear diagnostic (`"NO_INTERSECTION"`) instead of silently returning the unmodified target shape.

## 3. Tube ID/OD Laser Wall Compensation
- Never conflate centerline intersection with laser cutting contour:
  - **`InnerDiameter (ID)` envelope:** Cutter cylinder uses inner diameter (`OD - 2*t`) or inner-wall projection per Spec `04` so the notched branch seats cleanly for weld penetration / laser kerf.
  - **`OuterDiameter (OD)` envelope:** Cutter uses outer diameter (`OD`) with optional radial `weldClearanceMm`.
- Keep `BentTube` (continuous bent pipe with CLR & YBC) strictly distinct from `CutWeldMember` (straight notched strut).

## 4. Handle & Memory Ownership
- Use `opencascade::handle<T>` (`Handle(T)`) consistently for `Standard_Transient` descendants (`Geom_Curve`, `Geom_Surface`, `TDocStd_Document`). Never store raw owning pointers to OCCT transients.
- Remember `TopTools_IndexedMapOfShape` is **1-based** (`1 .. map.Extent()`), NOT 0-based!

## 5. STEP Unit Normalization Contract
- OCCT `STEPControl_Writer` converts from internal `mm` shapes to `write.step.unit` automatically; NEVER pre-scale a `mm` shape before writing an `INCH` STEP file (causes double-scaling `0.984252 mm` bug documented in `DEC-SC-013`).

## 6. Never Run Unbounded `BRepExtrema_DistShapeShape` Loops Against Periodic-BSpline Notched Tubes
- Calling `BRepExtrema_DistShapeShape(coneOrSocket, notchedTubeSolid)` repeatedly (e.g. `24 × 4 = 96` TIG torch seam samples per junction) against tubes split by periodic `GeomAPI_Interpolate` BSpline laser cut faces or swept `MakePipeShell` bends stalls `Extrema_GenExtSS` for `50–100+ s` per junction and risks RPC timeout/stream termination.
- Always filter by `Bnd_Box` AABB first and pre-tessellate solid obstacles once per junction (`extractDfmShapeMesh` + exact frustum-vs-triangle & ray-parity interior check); also catch `Standard_Failure` explicitly alongside `std::exception` at RPC boundaries (`Standard_Failure` does NOT inherit from `std::exception` in OCCT 7.9.0).
