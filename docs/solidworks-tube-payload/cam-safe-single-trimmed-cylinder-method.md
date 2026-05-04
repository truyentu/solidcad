# CAM-Safe Single Trimmed Cylinder Method

## Goal

Export a straightened notched tube as CAM-safe STEP topology for LaserCAM/OpenCascade recognition.

The important requirement is not only visual smoothness. The exported STEP must avoid artificial tube-body seams that a CAM system could misread as cut/toolpath boundaries.

Target topology:

- one analytic cylindrical OD surface
- one trimmed face on that cylinder
- end cope represented by the face outer trimming boundary
- side notch represented by inner trimming loop/hole boundary
- no longitudinal strip-face seams on the tube body

This method is separate from the older visual preview method.

## Problem With The Previous Strip Method

The previous analytic preview used many `Geom_CylindricalSurface` strip faces.

Example verified output before CAM-safe method:

- `CYLINDRICAL_SURFACE = 112`
- `ADVANCED_FACE = 112`
- many visible longitudinal blue lines
- `finalShape.faceCount = 112`

Those faces were analytic, not triangular mesh, but the topology still had many artificial strip boundaries. A CAM recognizer may interpret those strip edges as real geometry features.

So the strip method is acceptable as visual fallback, but not as the preferred CAM-safe output.

## Source Of Truth

The manufacturing source of truth is still JSON `laserPath`.

Each notch/cope uses OD-only developed coordinates:

```text
sMm      = distance along straight tube axis
thetaRad = angular position around OD
radiusMm = outer radius
```

The STEP surface is a preview/CAM-recognition representation of the same OD paths.

## Coordinate Mapping

The straight tube is represented as a cylinder whose axis is X.

OCCT cylinder parameters are mapped as:

```text
U = thetaRad
V = sMm
```

Straight 3D point equivalent:

```text
X = sMm
Y = radius * cos(thetaRad)
Z = radius * sin(thetaRad)
```

The OCCT cylinder is created with:

```cpp
gp_Ax3 axis(
    gp_Pnt(0.0, 0.0, 0.0),
    gp_Dir(1.0, 0.0, 0.0),
    gp_Dir(0.0, cos(seamOffset), sin(seamOffset)));

Handle(Geom_CylindricalSurface) surface =
    new Geom_CylindricalSurface(axis, outerRadiusMm);
```

`seamOffset` rotates the parametric seam away from side notch loops.

## Seam Selection

Side notches can cross `theta = 0`. A loop crossing the cylinder seam can make invalid pcurves.

The method chooses the seam opposite the average side-notch direction:

1. Compute circular mean angle for each side notch.
2. Add pi to place the seam away from the notch center.
3. Average those opposite directions.
4. Normalize to `[0, 2*pi)`.

For each side notch loop:

1. Convert points to shifted UV with `theta - seamOffset`.
2. Compute circular center in shifted U.
3. Unwrap each U near that center.
4. Reject as not CAM-safe if unwrapped span is greater than `pi`.

Failure warning:

```text
CAM-safe side notch crosses cylinder seam.
```

## End Cope Boundary

End copes are full-wrap OD laser paths.

They define either:

- start boundary: `startS(theta)`
- end boundary: `endS(theta)`

The builder converts each full-wrap loop to sorted UV points:

```text
U = theta shifted by seamOffset
V = sMm
```

Then it creates one outer trimming boundary:

```text
start curve: U 0 -> 2*pi at startS(U)
right seam connector: U = 2*pi, start to end
end curve reversed: U 2*pi -> 0 at endS(U)
left seam connector: U = 0, end to start
```

This becomes the face outer pcurve wire.

## Side Notch Hole Boundary

Side notches are closed OD laser paths.

The builder converts each side notch path to a closed UV wire:

```text
for each MaterialPoint:
    U = unwrapNear(theta - seamOffset, loopCenter)
    V = sMm
append first point again to close
```

That wire is added to the same face as an inner trimming loop:

```cpp
BRepBuilderAPI_MakeFace faceMaker(surface, outerWire, Standard_True);
faceMaker.Add(holeWire);
```

This is the key difference from the strip method. The side notch is no longer created by cutting many surface spans. It is represented as a true face bound on the cylindrical surface.

## OCCT Construction Pipeline

The CAM-safe builder is:

```text
OuterSurfaceCamSafeCylinderBuilder
```

Main pipeline:

1. Validate dimensions.
2. Choose seam offset.
3. Create `Geom_CylindricalSurface`.
4. Create outer pcurve wire from start/end cope boundaries.
5. Create side notch pcurve hole wires.
6. Build one `BRepBuilderAPI_MakeFace(surface, outerWire, Standard_True)`.
7. Add side-hole wires to the face maker.
8. Build 3D curves with `BRepLib::BuildCurves3d`.
9. Heal parameter consistency with `BRepLib::SameParameter`.
10. Validate with `BRepCheck_Analyzer`.
11. Count faces and cylindrical faces.
12. Set `camSafe=true` only when topology is low-face analytic cylinder.

## Validation Rules

CAM-safe success requires:

```text
camSafeStep = true
faceCount <= 3
cylindricalSurfaceCount <= 3
no CAM-safe warnings
```

The real target for current payload is stricter:

```text
faceCount = 1
cylindricalSurfaceCount = 1
```

The builder must not silently return strip geometry. If single-face construction fails, it returns:

```text
camSafe = false
shape = null
warnings = reason
```

The exporter may still produce visual fallback, but JSON keeps:

```text
camSafeStep = false
previewGeometryFallbackUsed = true
```

## Export Routing

Exporter path:

```text
StraightNotchedTubeExporter
  -> collect OD laser paths
  -> OuterSurfaceCamSafeCylinderBuilder
  -> if success: export camSafeTrimmedCylinder
  -> if fail: export analytic strip preview fallback
  -> if strip fail: export faceted fallback
```

Mode meanings:

```text
previewGeometryMode = camSafeTrimmedCylinder
    CAM-safe single/low-face trimmed cylinder was used.

previewGeometryMode = analyticTrimmedCylinder
    Visual analytic strip fallback was used.

previewGeometryMode = facetedOuterSurface
    Older faceted fallback was used.
```

## JSON Diagnostics

Report fields:

```json
{
  "previewGeometryMode": "camSafeTrimmedCylinder",
  "previewGeometryFallbackUsed": false,
  "camSafeStep": true,
  "camSafeFaceCount": 1,
  "camSafeCylindricalSurfaceCount": 1,
  "camSafeWarnings": []
}
```

These fields are the first check before trusting STEP topology for CAM recognition.

## Verified Real Payload Result

Payload:

```text
debug_output/38.1.SLDPRT_straight.json
debug_output/38.1.SLDPRT_straight.step
```

Verified timestamp:

```text
2026-05-03 00:22:54 Asia/Saigon
```

JSON result:

```text
previewGeometryMode = camSafeTrimmedCylinder
previewGeometryFallbackUsed = false
camSafeStep = true
camSafeFaceCount = 1
camSafeCylindricalSurfaceCount = 1
camSafeWarnings = empty
finalShape.faceCount = 1
finalShape.solidCount = 0
```

STEP entity counts:

```text
CYLINDRICAL_SURFACE = 1
ADVANCED_FACE = 1
FACE_BOUND = 2
SHELL_BASED_SURFACE_MODEL = 1
EDGE_CURVE = 772
B_SPLINE_CURVE = 776
```

The high edge/BSpline count comes from trim/annotation/path curves, not from strip seams. The important CAM-safe indicators are one cylindrical surface and one advanced face.

Notch path diagnostics:

```text
TubeNotch_1:
  reconstructionMode = outerSurfaceLaserPathEndCope
  sampledPointCount = 384
  maxSegmentLengthMm = 0.343
  usesOuterSurfaceOnly = true
  ignoredInnerLoop = true
  isClosed = true

TubeNotch_2:
  reconstructionMode = outerSurfaceLaserPath
  sampledPointCount = 384
  maxSegmentLengthMm = 0.493
  usesOuterSurfaceOnly = true
  ignoredInnerLoop = true
  isClosed = true
```

## Why `solidCount = 0` Is Expected

The CAM-safe output intentionally exports only the OD surface/shell.

Laser cutting needs the outer-surface cut path. Wall thickness and bevel surfaces from SolidWorks extrude cuts are ignored for this CAM-safe path.

So:

```text
solidCount = 0
```

is expected, not an error.

## Known Limitations

- The method assumes OD-only laser paths are already correctly extracted.
- If a side notch crosses the chosen seam with span greater than `pi`, CAM-safe build fails explicitly.
- The STEP may still contain many curve entities because trim loops have many sampled points.
- STEP file size is not the primary CAM-safe metric; topology entity counts are.
- If a downstream CAM package requires explicit 2D unwrapped paths, use JSON `laserPath` or add a dedicated CAM postprocessor later.

## OD-Only UV Cut Topology

The CAM-safe backend treats the tube OD as a cylindrical UV domain. Boundary loops from SolidWorks are raw evidence, not final toolpaths. Each loop is projected to material coordinates, OD-radius points are extracted, and ID/cut-face/end-face connector points are dropped for laser-path reconstruction.

Closed side cuts become inner face bounds. Cuts that touch `s=0` or `s=L` are merged into the outer face boundary. Cuts that touch both ends may split the material into multiple analytic cylindrical faces. Multi-face output is still CAM-safe when every face is backed by `Geom_CylindricalSurface`; the old one-face ideal remains a simple-case optimization, not a hard requirement.

The JSON report records this decision per notch in `outerSurfaceCut`:

```text
kind = closedSideHole | startOpenSlot | endOpenSlot | throughSlot | fullWrapStartCope | fullWrapEndCope
outerCandidatePointCount = OD points kept for laser path
droppedPointCount = ID/cut-face/end-face points ignored
sMinMm/sMaxMm = developed axial span
thetaMinRad/thetaMaxRad/thetaSpanRad = circumferential span
```

## CAM-Safe Open-Slot Seam Split

SolidWorks spline `Cut-Extrude` features can create an end-open slot whose OD chain crosses the default cylindrical seam. The supported TubeCAD method is:

1. Extract only OD-radius points from the mixed SolidWorks boundary loop. ID, cut-face, bevel, and end-face connector points are evidence only and are dropped from the laser path.
2. Build an open OD laser path with `isClosed=false`; do not wrap the last sample back to the first sample.
3. Clamp open-path Catmull-Rom samples to the local segment envelope and to `[0, developedLengthMm]`. This prevents reports like `sMax > developedLengthMm` and avoids pcurves outside the tube domain.
4. Choose the cylinder seam from the open chain instead of using a fixed seam. For a single open slot, TubeCAD unwraps the ordered theta chain and places the seam in the complementary angular interval. For side notches or multiple cut paths, it uses the largest angular gap among OD theta samples.
5. Convert the OD chain to UV with continuous unwrapping relative to the chosen seam, shift it into `[0, 2pi]`, and validate that it does not span the full cylinder.
6. Merge a start/end open slot into the outer face boundary, not as a `FACE_BOUND` hole. Closed side notches remain inner face bounds.
7. Build the final STEP from `Geom_CylindricalSurface` pcurves. The CAM-safe condition is `camSafeStep=true` and `camSafeCylindricalSurfaceCount == camSafeFaceCount`.

### Combining Opposite-End Copes And Open Slots

The outer boundary wire is composed from both tube ends. A full-wrap cope on one end and an open slot on the opposite end must not be treated as mutually exclusive. The builder uses the cope pcurve as the start/end boundary and only replaces the relevant section of the opposite boundary with the open-slot chain.

Implementation details:

- `startBoundaryUv(...)` returns either the start full-wrap cope pcurve or a flat `s=0` boundary.
- `endBoundaryUv(...)` returns either the end full-wrap cope pcurve or a flat `s=L` boundary.
- `appendBoundaryForward(...)` and `appendBoundaryReverse(...)` interpolate partial boundary segments with `yAtU(...)`, preserving cope waves when an open slot replaces only part of the opposite end.
- Same-end combinations remain unsupported by design: `startCope + startOpenSlot` and `endCope + endOpenSlot` still fail explicitly because they require merging two cut providers on the same end boundary.

Regression evidence: synthetic focused tests cover `startCope + endOpenSlot` with `shapeXMin > 3.0` and `endCope + startOpenSlot` with `shapeXMax < 289.0`. For the real payload, `AutoNotch_1` start cope plus `AutoNotch_3` end-open slot must keep `finalShape.xMinMm > 3.0`; `xMin=0` means the cope was flattened.

Real payload verification for `AutoNotch_3_loop_1`:

```text
previewGeometryMode = camSafeTrimmedCylinder
previewGeometryFallbackUsed = false
camSafeStep = true
camSafeFaceCount = 1
camSafeCylindricalSurfaceCount = 1
outerSurfaceCut.kind = endOpenSlot
laserPath.isClosed = false
laserPath.sMinMm = 178.698
laserPath.sMaxMm = 291.11
developedLengthMm = 291.11
STEP CYLINDRICAL_SURFACE = 1
STEP ADVANCED_FACE = 1
```

Important remaining warning:

```text
Notch AutoNotch_3_loop_1 overlaps bend zone bend_1 with geometric-only compensation.
```

This is not a CAM-safe topology failure. It means the current straightening uses geometric-only bend compensation for that notch. If precision across bends becomes critical, bend-zone material compensation must be handled as a separate algorithm.

## Reference Files

- `src/core/export/OuterSurfaceCamSafeCylinderBuilder.h`
- `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
- `src/core/export/OuterSurfaceCutTopology.h`
- `src/core/export/OuterSurfaceCutTopology.cpp`
- `src/core/export/StraightNotchedTubeExporter.cpp`
- `src/core/export/StraightExportTypes.h`
- `src/core/export/StraightTubeStepWriter.cpp`
- `tests/Unit/test_straight_notched_export.cpp`
- `docs/superpowers/plans/2026-05-03-cam-safe-open-slot-seam-split-implementation.md`
- `docs/superpowers/plans/2026-05-02-cam-safe-single-trimmed-cylinder-step-implementation.md`
