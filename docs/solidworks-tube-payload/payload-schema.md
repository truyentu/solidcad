# SolidWorks Tube Payload Schema

## Folder Layout

```text
sample_tube_001/
  tube_trimmed.step
  tube_metadata.json
```

## SolidWorks Authoring Convention

- SolidWorks version: 2025.
- Active document type: Part.
- One tube body per payload for MVP.
- 3D sketch name: `TubeCenterline`.
- Notch/coping cut feature rename is optional in Phase 1 AutoDetect exporter.
  - If a feature is named `TubeNotch_*`, the macro preserves that id.
  - If a cut/notch feature is not renamed, the macro may export it as `AutoNotch_1`, `AutoNotch_2`, etc.
  - `sourceSolidWorksFeature` stores the original SolidWorks feature name for debugging.
  - The macro exports generated face boundary loops as authoritative TubeCAD notch mapping data.
- Custom properties:
  - `OuterDiameterMm` - required, millimeters.
  - `WallThicknessMm` - required, millimeters.
  - `BendRadiusMm` - optional default bend radius, millimeters.

## JSON

```json
{
  "schemaVersion": 1,
  "source": {
    "system": "SolidWorks",
    "version": "2025",
    "documentPath": "C:/path/to/source.SLDPRT",
    "bodyName": "TubeBody"
  },
  "units": "mm",
  "stepFile": "tube_trimmed.step",
  "tube": {
    "id": 1,
    "name": "sample_tube_001",
    "outerDiameterMm": 38.1,
    "wallThicknessMm": 2.0
  },
  "centerline": [
    {
      "type": "line",
      "p1": [0.0, 0.0, 0.0],
      "p2": [100.0, 0.0, 0.0]
    },
    {
      "type": "arc",
      "p1": [100.0, 0.0, 0.0],
      "p2": [135.355339, 14.644661, 0.0],
      "p3": [150.0, 50.0, 0.0],
      "center": [100.0, 50.0, 0.0],
      "normal": [0.0, 0.0, 1.0],
      "radiusMm": 50.0
    }
  ],
  "notches": [
    {
      "id": "TubeNotch_1",
      "sourceFeature": "TubeNotch_1",
      "sourceSketch": "Sketch3",
      "extraction": "featureCutBoundary",
      "boundaryLoops": [
        {
          "id": "TubeNotch_1_loop_1",
          "extraction": "featureFaceLoop",
          "points": [
            [101.0, -19.0, 0.0],
            [102.0, -18.5, 0.0],
            [103.0, -18.0, 0.0]
          ]
        }
      ],
      "odBoundaryLoops": [
        {
          "id": "TubeNotch_1_od_loop_1",
          "extraction": "odAdjacentFaceLoop",
          "points": [
            [101.0, -19.05, 0.0],
            [102.0, -18.5, 2.0],
            [103.0, -17.8, 4.0]
          ]
        }
      ],
      "profileSegments": [
        {
          "type": "circle",
          "center": [100.0, 0.0, 0.0],
          "normal": [0.0, 0.0, 1.0],
          "radiusMm": 19.05
        }
      ],
      "cutExtrude": {
        "available": true,
        "sourceFeatureType": "ICE",
        "sourceSolidWorksFeature": "Cut-Extrude3",
        "depthMm": 50.0,
        "direction": [0.0, 0.0, 1.0],
        "endCondition": "0",
        "contours": [
          {
            "id": "TubeNotch_1_contour_1",
            "closed": true,
            "sourceSketch": "Sketch3",
            "segments": [
              {"type": "line", "p1": [90.0, 8.0, 0.0], "p2": [110.0, 8.0, 0.0]},
              {"type": "arc", "p1": [110.0, 8.0, 0.0], "p2": [118.0, 0.0, 0.0], "p3": [110.0, -8.0, 0.0], "center": [110.0, 0.0, 0.0], "normal": [0.0, 0.0, 1.0], "radiusMm": 8.0}
            ]
          }
        ],
        "diagnostics": {
          "accessSelectionsOk": true,
          "contourCount": 0,
          "exportedContourCount": 1,
          "warning": "ExtrudeFeatureData2 contours unavailable; used source sketch fallback."
        }
      }
    }
  ]
}
```

## Validation Rules

- `schemaVersion` must be `1`.
- `units` must be `mm`.
- `stepFile` must exist in the payload folder.
- `tube.outerDiameterMm` must be positive.
- `tube.wallThicknessMm` must be positive and smaller than half the outer diameter.
- `centerline` must contain at least one segment.
- Each line segment must have `p1` and `p2`.
- Each arc segment must have `p1`, `p2`, `p3`, `center`, `normal`, and `radiusMm`.
- `notches` is optional and may be empty.
- Each notch id may be an explicit `TubeNotch_*` id or a generated `AutoNotch_*` id.
- `notches[].odBoundaryLoops[].points` are sampled 3D points in millimeters from the actual tube OD contact loop. The SolidWorks add-in first tries generated-feature loops adjacent to the OD cylinder; if `Feature.GetFaces()` only exposes cutter faces, it scans the final solid body OD cylindrical faces and matches inner loops back to the cut feature by 3D bounds/proximity. TubeCAD prefers these loops for laser/CAM path mapping.
- `notches[].boundaryLoops[].points` are legacy/generated-face loops retained for diagnostics and backward compatibility. They may contain OD, ID, cut-face, bevel, and end-face connector points.
- If `cutExtrude.available` is true and contains valid contours, TubeCAD uses the cutter-contour OD projection path before imported OD/body loops. This is the preferred path for slot, polygon, spline, and other sketch-defined cuts.
- If `cutExtrude` is absent or cannot be projected, TubeCAD prefers `odBoundaryLoops`.
- If `odBoundaryLoops` is absent or empty, TubeCAD falls back to `boundaryLoops`.
- `notches[].profileSegments` is debug/source metadata from the cut feature sketch. It supports `line`, `arc`, and `circle`, but it is not the authoritative tube-surface cut boundary.
- `notches[].cutExtrude.contours[].segments` supports `line`, `arc`, `splinePolyline`, and `circle`. The reader converts `circle` to a closed sampled polyline for OD projection.

Optional macro diagnostics fields:

- `notches[].autoDetected`: true when the macro generated the `AutoNotch_*` id.
- `notches[].sourceSolidWorksFeature`: original SolidWorks feature name.
- `notches[].sourceFeatureType`: SolidWorks `Feature.GetTypeName2()` string when available.
- `notches[].odExtractionDiagnostics`: add-in-only debug object with feature-local OD counts, `GetAffectedFaces()` OD counts (`affectedFaceCount`, `affectedOdFaceCount`, `affectedOdInnerLoopCount`), plus optional `bodyScan` counts (`odFaceCount`, `innerLoopCount`, `matchedLoopCount`, `bestScoreMm`) when body-level fallback was required.
- `autoDetectDiagnostics`: counts visited/candidate/exported/skipped features from the macro pass.

## Notch/Coping Boundary Interpretation

SolidWorks cut features on a tube with wall thickness normally produce more than one useful boundary loop. TubeCAD classifies imported `boundaryLoops` by projecting their points to the developed centerline and comparing average radius:

- radius near `outerDiameterMm / 2` -> outer OD loop
- radius near `outerDiameterMm / 2 - wallThicknessMm` -> inner ID loop
- ambiguous or incomplete loops -> unknown/debug loop

For straight export, end-coping/fishmouth features are interpreted as material trim curves:

```text
bent 3D boundary point -> material point {sMm, thetaRad, radiusMm}
straight point         -> [sMm, radiusMm*cos(thetaRad), radiusMm*sin(thetaRad)]
```

When both outer and inner loops are available, TubeCAD rebuilds full-wrap end copes as a parametric straight-tube solid:

- outer cylindrical surface starts or ends at `sOuter(theta)`
- inner cylindrical surface starts or ends at `sInner(theta)`
- the cut face is a ruled triangulated surface between the outer and inner trim loops
- the far tube end remains a normal annular end face

The straight export report includes non-image diagnostics for each notch:

- `classifiedLoops`
- `outerMaterialLoop`
- `innerMaterialLoop`
- `reconstructionMode`
- `parametricRebuild`
- mapping failure counts and warnings

Current macro limitations:

- It does not export exact cut-face surface normals.
- The add-in exports extrude direction and depth. In the current SolidWorks add-in workflow, `SketchSegment.Get*Point2()` fallback points are treated as model-space; diagnostics report `sketchToModelTransform=notApplied_pointsAlreadyModelSpace`.
- It does not export exact cut-face mesh.
- Therefore TubeCAD preserves outer/inner trim boundaries and approximates the cut face as a ruled surface between those loops. Exact bevel preservation requires future macro fields for a cut-face mesh or the SolidWorks cut definition.
