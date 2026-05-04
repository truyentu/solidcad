# Outer-Surface Laser Path Method

Date: 2026-05-02

## Goal

Convert SolidWorks bent tube payloads with explicit `TubeNotch_*` cuts into a straight tube preview/export that preserves the outside cut boundary needed by tube laser CAM.

The manufacturing source of truth is the tube OD cut path, not the wall-thickness solid.

## Input From SolidWorks Payload

The SolidWorks macro exports:

- `tube_metadata.json`
  - tube OD, wall thickness, centerline segments, feature names
  - explicit boundary loops for features named `TubeNotch_*`
- `tube_trimmed.step`
  - original SolidWorks body for source preview and visual reference

For each `TubeNotch_*`, TubeCAD classifies boundary loops:

- outer loop: OD/material outside boundary, used for laser path
- inner loop: ID/wall-thickness diagnostic/fallback only

## Current Reconstruction Pipeline

1. Read SolidWorks payload folder.
2. Convert centerline into TubeCAD `TubeMember`.
3. Map each explicit notch boundary point from bent tube space to developed material coordinates:
   - `sMm`: distance along tube centerline
   - `thetaRad`: angular position around tube OD
   - `radiusMm`: OD radius
4. Use only the outer material loop as the laser path source.
5. Smooth and resample the OD loop with `OuterSurfaceLaserPathBuilder`.
6. Store diagnostics in straight JSON:
   - `reconstructionMode`
   - `laserPath.sourcePointCount`
   - `laserPath.sampledPointCount`
   - `laserPath.maxSegmentLengthMm`
   - `laserPath.developedPoints`
   - `laserPath.straightPoints`
7. Build a straight OD-only STEP preview with `OuterSurfaceTrimmedTubeBuilder`.
8. Overlay wire markers from `laserPath.straightPoints` for visual/debug verification.

## OD-Only Rule

For the current LaserCAM target, TubeCAD ignores wall thickness for notch/coping path generation.

Reason:

- Tube laser cutting follows the OD surface trajectory.
- SolidWorks extrude-cut on a tube creates inner/outer wall boundaries and a cut face, but the needed CAM path is the outside boundary.
- Rebuilding the full wall-thickness boolean solid is heavier, less stable, and can create faceted/invalid topology.

Therefore:

- OD loop is primary.
- ID loop is retained for debug/fallback.
- STEP preview is not the manufacturing truth.
- JSON `laserPath` is the manufacturing/debug truth for now.

## Current STEP Preview Method

The current straight STEP is built as many small planar surface patches on the OD cylinder:

- Tube OD is parameterized as `(s, theta)`.
- End copes define `startS(theta)` or `endS(theta)`.
- Side notches define removed `s` intervals at each `theta`.
- The builder creates surface spans outside the removed intervals.
- The latest smoothing improvement adds theta stops from the sampled laser path itself.
- Each span is converted to triangular faces and sewn into an open shell.

This is why the preview can become visually dense:

- It is not a native trimmed cylinder surface.
- It is a faceted patch approximation of a cylindrical surface.
- Higher smoothness requires more theta/path samples, which increases STEP entities.

## Latest Verified Behavior

Observed after the OD-path trim update:

- notch/coping contour is geometrically correct
- side notch no longer disappears
- end cope remains visible
- stair-step artifact is greatly reduced after:
  - increasing OD laser path sample count to 384
  - increasing trim theta sample count to 384
  - using laser path theta positions as trim stops
  - computing notch intervals at both strip boundaries instead of strip midpoint only

## Known Limitation

The current preview is still a tessellated/patch surface. It can look heavy in CAD viewers because the exported STEP contains many edges/faces.

SolidWorks appears lighter because it typically represents the tube as analytic geometry:

- cylindrical surface
- trimming loops/curves
- fewer analytic faces
- viewer tessellation happens internally and adaptively

TubeCAD currently exports many explicit planar faces, so the CAD viewer shows dense edge/face lines.

## Better Future Preview Strategy

Preferred next architecture:

1. Keep JSON `laserPath` as source of truth.
2. Build STEP preview as an analytic cylinder surface.
3. Add true trim wires/curves on that cylindrical face instead of tessellating the whole tube.
4. Export as a trimmed `Geom_CylindricalSurface` face/open shell.
5. Optionally hide or omit dense construction edges from display/export.

Expected benefit:

- much smaller STEP
- viewer looks closer to SolidWorks
- smooth tube body with smooth notch boundaries
- CAM path remains unchanged

## Current Code Paths

- `src/core/export/OuterSurfaceLaserPathBuilder.*`
  - builds smooth OD laser paths from outer loops
- `src/core/export/OuterSurfaceTrimmedTubeBuilder.*`
  - builds current OD-only patched STEP preview
- `src/core/export/StraightNotchedTubeExporter.cpp`
  - routes SolidWorks explicit loops into OD-only mode
- `src/core/export/StraightTubeStepWriter.cpp`
  - serializes JSON diagnostics and writes STEP

## Verification Checklist

After importing/exporting a SolidWorks payload:

- `TubeNotch_1.reconstructionMode == outerSurfaceLaserPathEndCope`
- `TubeNotch_2.reconstructionMode == outerSurfaceLaserPath`
- `laserPath.usesOuterSurfaceOnly == true`
- `laserPath.sampledPointCount >= 384`
- `laserPath.maxSegmentLengthMm < 2.0`
- `finalShape.faceCount > 4`
- visual STEP shows both end cope and side notch

## CAM-Safe STEP Versus Visual Preview STEP

TubeCAD now distinguishes CAM-safe topology from visual preview topology.

Detailed reference: `docs/solidworks-tube-payload/cam-safe-single-trimmed-cylinder-method.md`.

- `laserPath` remains the manufacturing source of truth.
- CAM-safe STEP attempts one trimmed `Geom_CylindricalSurface` face for the OD tube.
- End copes are outer boundary pcurves on that cylinder.
- Side notches are inner `FACE_BOUND` pcurve loops on that cylinder.
- CAM-safe success requires low face/entity count and no artificial longitudinal strip seams.
- If single-face topology fails OCCT validation, TubeCAD may still export visual strip preview, but JSON reports `camSafeStep=false`.

Check these report fields:

- `camSafeStep`
- `camSafeFaceCount`
- `camSafeCylindricalSurfaceCount`
- `camSafeWarnings`
- `previewGeometryFallbackUsed`

## Mixed SolidWorks Loops

Open slots and bevelled cuts can produce one SolidWorks boundary loop containing OD, ID, end-face, and cut-face points. TubeCAD must not use that mixed loop directly as a closed laser path. The supported method is to extract only OD-radius chains, classify their contact with the developed tube domain, then build open or closed pcurve trims from those chains.

This is especially important for spline-based `Cut-Extrude` features that open into a tube end. Those cuts are not full-wrap end copes and should not be reconstructed as `outerSurfaceLaserPathEndCope`. They should be classified as `startOpenSlot`, `endOpenSlot`, or `throughSlot` and emitted with `laserPath.isClosed=false`.

Useful JSON checks:

- `outerSurfaceCut.kind`
- `outerSurfaceCut.outerCandidatePointCount`
- `outerSurfaceCut.droppedPointCount`
- `laserPath.isClosed`
- `laserPath.sMinMm`
- `laserPath.sMaxMm`
- `laserPath.maxSegmentLengthMm`

## Open Path Bounds And Seam Handling

Open slots are first-class OD laser paths:

- `laserPath.isClosed=false`
- endpoint samples are not connected together
- `sMinMm/sMaxMm` must stay inside `[0, developedLengthMm]`
- `maxSegmentLengthMm` should stay small enough to prove there is no seam jump

TubeCAD clamps open-path samples to the local Catmull-Rom segment bounds and then to the tube developed length. The clamp is intentionally applied only to open paths; closed side holes keep their closed interpolation behavior.

For CAM-safe STEP, the path is converted to cylindrical UV:

```text
U = theta relative to chosen seam, in [0, 2pi]
V = developed tube distance s, in [0, developedLengthMm]
```

For a single open slot, TubeCAD unwraps the ordered theta chain and places the seam in the complement of that chain. For other cut groups it uses the largest angular gap across OD samples. After seam selection, the UV chain is unwrapped continuously and shifted into `[0, 2pi]`. If a chain still spans almost the full cylinder, the builder rejects it with a warning instead of silently emitting invalid pcurves.

This is why an end-open slot can be exported as one analytic cylindrical face: the notch boundary is part of the outer face wire, while the underlying surface remains `Geom_CylindricalSurface`.
