# Phase 2A SolidWorks Add-in + TubeCAD Worker Method

Date: 2026-05-03

## Goal

Give SolidWorks users a production-like workflow for bent tube notch/coping conversion without manually running a VBA macro and without opening the TubeCAD GUI.

The user should be able to:

1. Open a bent tube part in SolidWorks 2025.
2. Click `TubeCAD > Export Straight Tube`.
3. Let the add-in export a SolidWorks payload.
4. Let `tubecad_worker.exe` convert that payload to a straight CAM-safe STEP.
5. Inspect diagnostics directly in SolidWorks.

## Why Worker, Not TubeCAD GUI

The add-in launches a headless worker, not the TubeCAD GUI.

Reasons:

- SolidWorks remains the native UX surface for this phase.
- Qt/VTK/OCCT-heavy TubeCAD UI libraries are not loaded into the SolidWorks process.
- Geometry crashes are isolated to `tubecad_worker.exe`; SolidWorks can remain open.
- File-based IPC keeps every intermediate artifact inspectable.
- The same worker can be tested outside SolidWorks.

This is safer than embedding TubeCAD UI/geometry directly into SolidWorks during early production validation.

## Three-Phase Context

### Phase 1: Macro Payload Exporter

Completed validation path:

```text
SolidWorks VBA macro -> tube_metadata.json + tube_trimmed.step -> TubeCAD/worker import
```

This remains the debug/reference exporter.

### Phase 2A: SolidWorks Add-in + Headless Worker

Current implemented path:

```text
SolidWorks Add-in -> payload folder -> tubecad_worker.exe -> straight STEP/report -> add-in dialog
```

The add-in owns UX and SolidWorks API extraction. TubeCAD owns geometry conversion/export.

### Phase 2B: Optional TubeCADCore DLL

Future option only after Phase 2A is stable:

```text
SolidWorks Add-in -> TubeCADCore.dll -> straight STEP/report
```

This reduces process hops but increases DLL/dependency risk inside SolidWorks.

### Phase 3: STEP-Only Auto Detect

Future research path:

```text
TubeCAD imports generic STEP -> infers centerline/notches -> straight STEP
```

This has the highest geometry/classification risk because generic STEP loses feature/sketch intent.

## Data Flow

```text
SolidWorks active part
  -> PayloadExportService
  -> <output>\payload\tube_metadata.json
  -> <output>\payload\tube_trimmed.step
  -> TubeCadWorkerService starts tubecad_worker.exe
  -> <output>\worker\straight.step
  -> <output>\worker\straight.json
  -> <output>\worker\worker_result.json
  -> ExportDialog displays diagnostics
```

## Post-export Preview Flow

The worker writes files first. SolidWorks preview actions happen only after worker success:

```text
worker\straight.step
  -> default: open/import as a new SolidWorks part
  -> optional: import as a same-document preview body in the current part
  -> optional future: isolate preview in TubeCAD_StraightPreview configuration
```

The default new-part preview is non-destructive. Same-document preview is opt-in because it modifies the active SolidWorks file.

Current same-document preview method:

1. Snapshot source part bodies before import with `IPartDoc.GetBodies2(swAllBodies, false)`.
2. Import `worker\straight.step` into the current part with `IPartDoc.InsertImportedFeature`.
3. Snapshot bodies again and identify newly added bodies.
4. Prefer newly added sheet/surface bodies because TubeCAD writes the straight CAM-safe preview as surface geometry.
5. Compute source and preview bounding boxes in SolidWorks API units, meters.
6. Select preview bodies with `Body2.Select2` and `SelectData.Mark = 1`.
7. Offset the preview out of the source tube using `FeatureManager.InsertMoveCopyBody2`.
8. Name generated import/body/move objects with `TubeCAD_StraightPreview_*`.
9. Log body counts, bounding boxes, selected body details, and offset vector.

This keeps the imported preview visible in the same part without overlapping the bent source body while leaving the source body/features intact unless the user saves the modified part.

## Payload Contract

Input payload folder:

```text
tube_metadata.json
tube_trimmed.step
```

`tube_metadata.json` stores SolidWorks-derived intent:

- tube centerline segments from `TubeCenterline`
- tube material dimensions
- detected cut/notch feature loops
- generated-face boundary loop samples
- profile/debug diagnostics

`tube_trimmed.step` stores the bent source body for traceability and preview/debug.

For cut/notch features, the add-in exports both:

- `boundaryLoops`: legacy generated-face loops for diagnostics and fallback.
- `odBoundaryLoops`: preferred loops sampled only from edges adjacent to the tube OD cylindrical face.

The worker uses `odBoundaryLoops` first. This prevents closed slot, polygon, and spline cuts from being reconstructed from mixed OD/ID/cut-face loops. Existing payloads without `odBoundaryLoops` remain supported through the legacy fallback.

## Worker CLI Contract

Command shape:

```powershell
tubecad_worker.exe `
  --input "<payload_folder>" `
  --output "<worker_output_folder>" `
  --mode solidworks-payload-straight `
  --write-step `
  --write-report
```

Worker output:

```text
straight.step
straight.json
worker_result.json
worker.log
```

Important `worker_result.json` fields:

```json
{
  "success": true,
  "camSafeStep": true,
  "camSafeFaceCount": 1,
  "camSafeCylindricalSurfaceCount": 1,
  "notchCount": 3,
  "warnings": []
}
```

## Add-in Components

### `SwAddin.cs`

Responsibilities:

- Implements `ISwAddin`.
- Calls `SetAddinCallbackInfo2` during `ConnectToSW`.
- Loads config.
- Creates payload/worker services.
- Registers the `TubeCAD` CommandManager tab/button.
- Opens `ExportDialog` when the command is clicked.

Important command UI method:

- Use `SolidWorksTools.File.BitmapHandler` to create icon temp files from embedded resources.
- Use valid toolbar image index `0` in `AddCommandItem2`.
- Do not use `ImageListIndex = -1` with `swToolbarItem`.
- Use a new `CommandGroupId` when SolidWorks command cache gets stale during development.

Current command group ID:

```text
270509
```

### `PayloadExportService.cs`

Responsibilities:

- Validates active SolidWorks part.
- Exports `tube_trimmed.step`.
- Ports the macro payload extraction behavior to C#.
- Writes `tube_metadata.json`.
- Reports detected centerline/notch counts and diagnostics.

### `TubeCadWorkerService.cs`

Responsibilities:

- Starts `tubecad_worker.exe`.
- Passes payload/output paths.
- Waits for worker exit.
- Reads `worker_result.json`.
- Returns a typed result to the dialog.

### `ExportDialog.cs`

Responsibilities:

- Lets the user choose output folder.
- Runs payload export and worker conversion.
- Shows status, warning list, CAM-safe flags, face counts, notch count, and output paths.
- Offers `Open Folder` for inspection.

## Build/Registration Method

Use Release builds.

Build worker:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target tubecad_worker -- /m:1 /v:minimal
```

Build add-in:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" `
  tools\solidworks-addin\TubeCAD.SolidWorksAddin\TubeCAD.SolidWorksAddin.csproj `
  /p:Configuration=Release `
  /p:Platform=AnyCPU `
  /p:RegisterForComInterop=false `
  /p:OutputPath=bin\ReleaseTask7e\ `
  /v:minimal
```

Register add-in:

```powershell
$dll = "E:\DEV_CONTEXT_PROJECTs\stl_CAD\tools\solidworks-addin\TubeCAD.SolidWorksAddin\bin\ReleaseTask7e\TubeCAD.SolidWorksAddin.dll"
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\RegAsm.exe" $dll /codebase /verbose
```

## Manual Verification

SolidWorks steps:

1. Open SolidWorks 2025.
2. Open a known bent tube `.SLDPRT`.
3. Enable `TubeCAD` in `Tools > Add-Ins`.
4. Confirm `TubeCAD` CommandManager tab appears.
5. Click `Export Straight Tube`.
6. Run the dialog export.
7. Inspect `worker_result.json`.

Known passing output:

```text
E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output\solidworks_addin\20260503_134850
```

Passing result:

```text
success=true
camSafeStep=true
camSafeFaceCount=1
camSafeCylindricalSurfaceCount=1
notchCount=3
```

## Diagnostics

Add-in log:

```text
E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output\solidworks_addin_smoke.log
```

Expected command UI lines:

```text
ConnectToSW done
ConfigureCommandIcons smallExists=True largeExists=True
AddCommandItem2 commandIndex=0
CommandGroup Activate=True
AddClassicMenuFallback menuId=1
AddCommandTab ... addCommandsOk=True
```

Worker diagnostics:

```text
<output>\worker\worker.log
<output>\worker\worker_result.json
<output>\worker\straight.json
```

## Known Warnings / Future Work

### Bend-zone material compensation

Current known warning:

```text
Notch AutoNotch_3_loop_1 overlaps bend zone bend_1 with geometric-only compensation.
```

This means topology is valid, but higher-accuracy bend compensation remains future work.

### STEP marker color

Current known warning:

```text
STEP annotation colors are not available in MVP writer; marker geometry was exported without guaranteed color.
```

This does not block CAM-safe geometry.

## Acceptance Criteria Satisfied By Phase 2A

- SolidWorks user does not manually run VBA macro.
- Add-in exports `tube_metadata.json` and `tube_trimmed.step`.
- Add-in launches `tubecad_worker.exe` without opening TubeCAD GUI.
- Worker writes `straight.step`, `straight.json`, and `worker_result.json`.
- Add-in displays `camSafeStep`, face counts, notch count, warnings, and output path.
- Known real payload reports `camSafeStep=true` with one cylindrical face.

## Production Packaging Notes

Phase 2A currently uses manual `RegAsm` registration. A production installer should eventually:

- Build/copy `tubecad_worker.exe` and its runtime DLL dependencies.
- Install the add-in DLL and copied interop/SolidWorksTools dependencies.
- Write `TubeCAD.SolidWorksAddin.config` with the installed worker path.
- Register COM and SolidWorks add-in registry keys.
- Provide uninstall cleanup for COM and SolidWorks add-in keys.

Do not switch to Phase 2B in-process DLL until real-part testing confirms the worker workflow is reliable.
