# SolidWorks Tube Payload Workflow

This folder tracks the SolidWorks-to-TubeCAD test workflow for validating straight notched tube export with real bent/notched tubes modeled in SolidWorks 2025.

## Decision

Use a lightweight SolidWorks macro first, not a full SolidWorks add-in.

The macro exports a test payload:

- `tube_trimmed.step` - the bent/notched tube solid from SolidWorks.
- `tube_metadata.json` - centerline, tube dimensions, units, and source file metadata.

TubeCAD then imports the payload, displays the bent source and straight result side-by-side in the existing VTK viewer, and runs the straight notched tube exporter.

## Why This Workflow

- It gives visual feedback in TubeCAD without building a SolidWorks add-in yet.
- It avoids reverse-engineering all centerline and tube dimensions from STEP-only geometry.
- It keeps SolidWorks integration low-risk while the converter is still being validated.
- It creates reusable test fixtures for automated and manual verification.

## Files

- `payload-schema.md` - payload folder and JSON schema.
- `../superpowers/specs/2026-05-01-solidworks-tube-payload-preview-design.md` - design spec.
- `../superpowers/plans/2026-05-01-solidworks-tube-payload-preview-implementation.md` - implementation plan.

## Phase 1 AutoDetect Workflow

1. Keep the 3D sketch named `TubeCenterline`.
2. Create cut/extrude notch and cope features normally.
3. Renaming cut features to `TubeNotch_*` is optional, not required.
4. Run `tools/solidworks/TubeCADExportPayload.bas`.
5. Check `tube_metadata.json.autoDetectDiagnostics.exportedFeatures`.

If auto-detection misses a cut, rename that cut feature to `TubeNotch_*` as an explicit override while the detection filters are improved.
