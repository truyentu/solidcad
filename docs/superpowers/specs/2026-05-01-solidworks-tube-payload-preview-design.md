# SolidWorks Tube Payload Preview Design

## Goal

Validate TubeCAD straight notched tube export using bent/notched tube geometry authored in SolidWorks 2025.

## Scope

Build a two-part workflow:

1. A SolidWorks 2025 macro exports a simple test payload from an active part.
2. TubeCAD imports that payload, previews the bent source STEP and generated straight tube, and exports the straight result.

This is not a full SolidWorks add-in. The add-in remains a future upgrade after the payload and converter workflow are proven.

## SolidWorks MVP Constraints

- One payload is created from one active part.
- One tube body is expected in the part for MVP.
- A 3D sketch named `TubeCenterline` defines the true tube centerline.
- Required custom properties are `OuterDiameterMm` and `WallThicknessMm`.
- The macro writes `tube_trimmed.step` and `tube_metadata.json` into a user-selected folder.

## TubeCAD Import Workflow

TubeCAD adds a new action:

`File > Import SolidWorks Tube Payload...`

The action asks for a payload folder, then:

1. Reads `tube_metadata.json`.
2. Loads `tube_trimmed.step` into an OCCT `TopoDS_Shape`.
3. Creates a temporary `TubeMember` with `builderSegments`, dimensions, and `trimmedShape`.
4. Calls `StraightNotchedTubeExporter::exportTube()`.
5. Displays the source bent STEP and straight export result in the VTK viewer.
6. Shows warnings and output paths in a small preview dock or message panel.

## Visual Verification

MVP display uses the existing single VTK viewer:

- Bent source tube: translucent gray.
- Straight converted tube: solid green/blue, offset away from source.
- Bend markers: exported ring geometry or highlighted overlay when available.
- Warnings: visible in UI and written to JSON report.

Split view is intentionally deferred.

## Data Model

New TubeCAD import types live under `src/core/import/solidworks/`.

- `SolidWorksTubePayload` stores parsed metadata and file paths.
- `SolidWorksTubePayloadReader` validates JSON and imports STEP.
- `SolidWorksTubePayloadConverter` creates a `TubeMember` for the exporter.

The existing straight export module remains independent.

## Error Handling

TubeCAD import must fail early with clear messages when:

- `tube_metadata.json` is missing.
- `tube_trimmed.step` is missing.
- Required dimensions are invalid.
- Centerline segments are missing or malformed.
- STEP import fails or returns a null shape.
- Exporter returns `success=false`.

## Verification Strategy

- Unit tests validate JSON parsing and error messages without SolidWorks.
- Unit tests validate conversion from payload metadata into `TubeMember`.
- Existing straight export tests continue to validate exporter behavior.
- Manual verification uses one or more SolidWorks-authored payload folders.

## Future Add-in Path

After this workflow works on multiple sample tubes, a SolidWorks add-in can reuse the same payload schema and call the same TubeCAD importer/exporter. The add-in should not be built until the macro payload workflow is stable.

