# Research: OCCT Analytic Trimmed Cylinder STEP Preview

Date: 2026-05-02

## Question

Can TubeCAD replace the current dense faceted OD preview with a lighter SolidWorks-like STEP preview using an analytic cylindrical surface and trim wires/curves?

## Short Answer

Yes, the method is technically correct and feasible in OCCT, but it is more difficult than the current tessellated patch builder.

The key requirement is that trim edges on a non-planar surface must have proper 2D parametric curves (`pcurves`) on that surface. Building only 3D wires is not enough for robust trimmed cylinder faces.

## Source Findings

### OCCT supports cylindrical analytic surfaces

`Geom_CylindricalSurface` is an analytic infinite cylindrical surface. OCCT documents its parametric equation as:

```text
S(U,V) = Location + R*cos(U)*XAxis + R*sin(U)*YAxis + V*ZAxis
```

This maps directly to TubeCAD developed coordinates:

- `U = thetaRad`
- `V = sMm`
- `R = outerRadiusMm`

Source: Open CASCADE `Geom_CylindricalSurface` reference  
https://dev.opencascade.org/doc/refman/html/class_geom___cylindrical_surface.html

### OCCT supports faces from surfaces and wires

`BRepBuilderAPI_MakeFace` can build a face from a `Geom_Surface`, bounded by UV ranges or by a wire.

Important constraint from official docs: if the surface is not planar, each wire edge must contain pcurves; otherwise the resulting shape can be wrong.

Source: Open CASCADE `BRepBuilderAPI_MakeFace` reference  
https://dev.opencascade.org/doc/refman/html/class_b_rep_builder_a_p_i___make_face.html

### OCCT supports assigning pcurves to edges

`BRep_Builder::UpdateEdge` supports setting a 2D curve for an edge on a face or surface. It also supports pcurves for closed/periodic faces or surfaces.

Source: Open CASCADE `BRep_Builder` reference  
https://dev.opencascade.org/doc/refman/html/class_b_rep___builder.html

### SameParameter is part of the required healing/validation path

`BRepLib::SameParameter` computes or synchronizes 2D curves and 3D curves for edges so they have consistent parameters. This is important after creating edges with both 3D curves and pcurves.

Source: Open CASCADE `BRepLib` reference  
https://dev.opencascade.org/doc/refman/html/class_b_rep_lib.html

### STEP export can write shell-based surface models

`STEPControl_Writer` can transfer OCCT shapes to STEP. Official docs list `STEPControlStd_ShellBasedSurfaceModel` for exporting shell-based surface models, which fits an OD-only open shell preview.

Source: Open CASCADE `STEPControl_Writer` reference  
https://dev.opencascade.org/doc/refman/html/class_s_t_e_p_control___writer.html

## Feasibility Assessment

### Feasible

This is feasible because TubeCAD already has the correct parametric data:

- OD laser path as `(sMm, thetaRad)`
- straight preview points as `(s, R*cos(theta), R*sin(theta))`
- start/end cope curves as `s(theta)`
- side notch closed loops in developed UV space

OCCT's cylindrical surface parameterization matches this data naturally.

### Main difficulty

The hard part is not the cylinder. The hard part is robust trim topology:

- create trim edges with both 3D curve and 2D pcurve
- manage cylinder seam at `theta = 0 / 2*pi`
- orient outer boundary and hole wires correctly
- avoid self-intersecting pcurves
- call `SameParameter`/shape healing and validate with `BRepCheck_Analyzer`
- export as surface model, not solid

### Expected benefit

Compared to the current patch/triangle preview:

- much smaller STEP
- fewer visible surface edges
- smoother CAD viewer display
- closer to SolidWorks-style analytic surface representation
- same JSON `laserPath` remains manufacturing truth

## Recommended Architecture

Keep two separate outputs internally:

1. **Manufacturing truth**
   - unchanged: `laserPath.developedPoints`
   - this remains the source for future LaserCAM/postprocessor logic

2. **CAD preview**
   - replace patched OD shell with analytic trimmed cylinder face
   - use pcurves on `Geom_CylindricalSurface`

## Proposed Implementation Strategy

### Phase 1: Prototype analytic cylinder without side holes

Build one cylindrical face:

- `Geom_CylindricalSurface(axisAlongX, outerRadius)`
- UV bounds:
  - `U = 0..2*pi`
  - `V = startS(theta)..endS(theta)` is not rectangular, so for first prototype use rectangular `V = 0..developedLength`
- export as shell-based surface model
- verify STEP is small and appears as one smooth cylinder

### Phase 2: Add end-cope trim wires

Build face bounded by:

- seam/isoparametric side edges
- start cope pcurve
- end cope pcurve

This may need splitting around the cylinder seam if the cope crosses `theta=0`.

### Phase 3: Add side notch holes

For each side notch:

- build a closed pcurve loop in UV from `laserPath.developedPoints`
- create corresponding 3D curve/edge points on cylinder
- attach pcurve to each edge with `BRep_Builder::UpdateEdge`
- add the wire as a hole using `BRepBuilderAPI_MakeFace::Add`

### Phase 4: Validation and fallback

For every analytic preview:

- run `BRepLib::SameParameter`
- run `BRepCheck_Analyzer`
- if invalid, fall back to current `OuterSurfaceTrimmedTubeBuilder`
- log the fallback reason into JSON/report

## Risk Areas

### Cylinder seam

The cylinder is U-periodic. Any notch or cope crossing `theta=0` may need loop splitting or duplicate pcurves on a closed surface.

### Non-rectangular outer boundary

End copes are not simple rectangular UV bounds. A single cylindrical face with custom outer boundary wire is possible, but boundary orientation must be correct.

### Multiple holes

`BRepBuilderAPI_MakeFace::Add` accepts hole wires, but the docs warn that wires must not cross and all bounds must define one valid area; this is not fully checked by the API.

### Viewer differences

Even with analytic STEP, each CAD viewer may tessellate/display edges differently. However, the exported topology should be much lighter than the current explicit planar patch model.

## Decision

The proposed method is correct and worth implementing as the next preview backend:

```text
OuterSurfaceAnalyticCylinderPreviewBuilder
```

The current `OuterSurfaceTrimmedTubeBuilder` should stay as fallback because it is already working and robust enough for visual verification.

Recommended next task:

1. Add prototype builder that exports an analytic full cylinder/open shell.
2. Verify STEP file size and viewer display.
3. Add end-cope trim.
4. Add side-notch holes.
5. Add fallback and diagnostics.

