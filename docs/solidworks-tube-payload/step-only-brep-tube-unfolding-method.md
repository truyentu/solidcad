# STEP-Only B-Rep Tube Unfolding Method

Updated: 2026-05-04

## Goal

TubeCAD's production goal is to import a standard STEP file containing a bent tube with notches/copes, convert the geometry to a straight 3D tube, and later feed that straight output to laser tube CAM.

This means the long-term core must not depend on SolidWorks feature history, feature names, sketches, or `tube_metadata.json`. SolidWorks remains useful as a test generator and visual oracle, but the production path should use the final STEP B-Rep geometry only.

## Core Decision

Move from:

```text
SolidWorks feature/sketch payload -> infer notch intent -> rebuild straight tube
```

to:

```text
STEP B-Rep -> recognize tube OD/ID topology -> extract OD trim loops -> unwrap to material coordinates -> rebuild straight analytic STEP
```

In the STEP-only method, a triangle, slot, hexagon, closed spline, and n-sided polygon are all treated the same way: they are trim boundaries on the outer tube surface.

## Why The Current SolidWorks Payload Path Is Not Production-Safe

- STEP production input will not contain reliable CAD feature history.
- `Cut-Extrude`, sketch contours, `AutoNotch_*`, and generated-loop identity are SolidWorks-specific.
- SolidWorks generated topology can contain duplicate or unrelated loops, so scoring can select a wrong loop even when the intended sketch profile exists.
- Each new sketch profile type changes feature/topology behavior, causing repeated special-case fixes.

The current path is still valuable for regression fixtures, debugging, and comparing expected output while building the STEP-only extractor.

## STEP-Only Architecture

### 1. STEP B-Rep Import

Use OCCT `STEPControl_Reader` to read STEP and transfer roots into `TopoDS_Shape`.

Required diagnostics:

- STEP read/transfer status.
- Units and scale.
- Shape validity via `BRepCheck_Analyzer`.
- Counts: solids, shells, faces, wires, edges.
- Surface type histogram: cylinder, torus, plane, BSpline, surface of revolution, faceted/tessellated.

### 2. Tube Surface Recognition

Detect tube surfaces from final geometry:

- **Straight OD:** cylindrical faces.
- **Bent OD:** toroidal or sweep-like faces.
- **ID:** coaxial inner cylindrical/toroidal faces, if present.
- **End faces:** planar/ring-like boundaries at tube ends.
- **Fallback:** fit cylinder/torus from BSpline surfaces when CAD exports analytic geometry as NURBS.

Output:

```text
TubeSurfaceGraph
  segments: straight cylinder faces + bend faces
  OD radius
  ID radius / wall thickness if available
  local frames
  adjacency/tangency relationships
```

### 3. Centerline Reconstruction

Build the developed tube spine from recognized OD surfaces:

- Cylinder face -> straight centerline segment.
- Torus/bend face -> arc centerline segment.
- Connect tangent segments into a centerline graph.
- Assign accumulated `s` coordinate along the tube.

This replaces SolidWorks `TubeCenterline` metadata.

### 4. OD Trim Loop Extraction

For each OD face:

- Inspect face wires and edges.
- Separate normal tube boundaries from cut/notch boundaries.
- Use face pcurves when available.
- If pcurves are missing or damaged, project/repair with OCCT shape-healing tools.

Classify trim topology:

- End cope.
- Closed side hole.
- Open slot to start/end.
- Through slot across multiple faces.
- Seam edge / natural face boundary.

### 5. Material Coordinate Mapping

Map OD trim curves to tube material coordinates:

```text
s     = developed length along reconstructed centerline
theta = angular coordinate around tube OD
r     = OD radius
```

For straight cylinder faces:

```text
theta = cylinder U
s     = segment start + cylinder V
```

For bend/toroidal faces:

```text
s     = bend start + bend arc length parameter
theta = angular coordinate around tube cross-section
```

Periodic seam handling is mandatory:

- Choose seam by largest angular gap when possible.
- Unwrap chains continuously.
- Split paths or faces when a trim crosses the seam.
- Deduplicate equivalent material paths.

### 6. Straight Analytic STEP Rebuild

Create a straight OD cylindrical surface with the same OD radius and developed length.

Rebuild trim boundaries as pcurve wires on the straight cylinder:

- End copes become modified start/end outer boundaries.
- Closed notches become inner wires.
- Open slots become outer boundary edits.
- Through slots may require split cylindrical faces.

Export a STEP B-Rep using OCCT, not a faceted mesh. The output should remain analytic so downstream LaserCAM/OpenCascade recognition sees cylindrical faces and trim wires.

## What Can Be Reused From Current Work

Reusable:

- CAM-safe analytic cylindrical STEP builder.
- UV/pcurve wire construction.
- Seam handling and largest-gap seam selection.
- `ShapeFix_*`, `SameParameter`, and validity checks.
- Diagnostics JSON/report structure.
- Regression tests and SolidWorks-generated sample parts.

To replace:

- SolidWorks `tube_metadata.json` dependency.
- `AutoNotch_*` feature identity.
- `cutExtrude`/sketch contour resolver.
- SolidWorks-generated `odBoundaryLoop` candidate scoring as the primary path.

## Main Risks

### 1. Faceted Or Mesh-Only STEP

If the STEP contains only tessellated/faceted geometry, exact OD trim extraction is not reliable.

Mitigation:

- Detect and report unsupported input clearly.
- Optional future mesh-fitting path, but not the first production target.

### 2. Analytic Surfaces Exported As BSpline/NURBS

Some CAD systems may convert cylinders/torus surfaces to BSpline surfaces.

Mitigation:

- Add cylinder/torus fitting with tolerance.
- Report confidence and fitted residuals.
- Keep analytic STEP output only when fit passes.

### 3. Missing Or Bad Pcurves

Non-planar face wires require pcurves to rebuild valid faces.

Mitigation:

- Prefer existing STEP pcurves.
- Use OCCT wire/face repair.
- Project edge curves to the face only when safe.
- Validate with `BRepCheck_Analyzer`.

### 4. Periodic Seam Crossing

Cylinders and tori are periodic; trim loops can cross the seam.

Mitigation:

- Use seam-safe UV unwrapping.
- Split faces/bands where needed.
- Store diagnostics for every seam decision.

### 5. Ambiguous Tube Topology

Complex parts may contain multiple tubes, branches, non-round tubes, or unrelated geometry.

Mitigation:

- Start with one round tube body.
- Require OD/ID recognition confidence.
- Later add UI/manual selection for tube body and OD face group.

## Validation Strategy

Build STEP-only fixtures from multiple CAD sources when possible:

- Straight tube, no notches.
- Bent tube, no notches.
- End cope.
- Triangle notch from three lines.
- Rectangle/quadrilateral notch.
- Hex/n-sided polygon notch.
- Slot notch with arcs.
- Closed spline notch.
- Open spline/slot running to tube end.
- Through slot crossing multiple OD faces.
- Same cases exported as AP214 and AP242.
- Negative cases: mesh-only, broken pcurves, duplicate wires, BSpline-converted cylinder.

For every fixture, verify:

- Tube OD/ID recognition.
- Centerline reconstruction.
- Extracted material paths count and classification.
- Straight STEP remains analytic.
- No faceted fallback unless explicitly reported.
- Visual compare against source CAD or SolidWorks-generated oracle.

## Recommended Next Phase

Create a prototype named `StepOnlyTubeUnfolder`:

1. Import only `tube_trimmed.step`.
2. Ignore `tube_metadata.json`.
3. Detect OD cylindrical/toroidal faces.
4. Dump all OD face wires and pcurves to diagnostic JSON.
5. Identify candidate cut loops on OD faces.
6. Map them to `(s, theta)`.
7. Rebuild a straight analytic cylinder with those trims.

Success criterion for the prototype:

```text
Given the current SolidWorks-generated tube_trimmed.step,
TubeCAD extracts the same notch/cope material paths without using SolidWorks metadata.
```

## References

- OCCT STEP reader: https://dev.opencascade.org/doc/occt-7.5.0/refman/html/class_s_t_e_p_control___reader.html
- OCCT BRep geometry access: https://dev.opencascade.org/doc/occt-7.5.0/refman/html/class_b_rep___tool.html
- OCCT surface adaptor/classification: https://dev.opencascade.org/doc/occt-7.6.0/refman/html/class_b_rep_adaptor___surface.html
- OCCT BRep tools, outer wire, UV bounds: https://dev.opencascade.org/doc/occt-7.6.0/refman/html/class_b_rep_tools.html
- OCCT face construction with pcurves: https://dev.opencascade.org/doc/refman/html/class_b_rep_builder_a_p_i___make_face.html
- OCCT STEP processor pcurves/tolerance: https://dev.opencascade.org/doc/occt-6.7.0/overview/html/user_guides__step.html
- STEP AP242 ISO overview: https://www.iso.org/standard/87074.html
- STEP AP242 prostep overview: https://www.prostep.org/en/medialibrary/fact-sheets/iso-10303-242-step-ap242
- STEP AP203/AP214 scope: https://www.datakit.com/en/step_protocols.php
