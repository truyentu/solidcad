# TubeCAD SolidWorks Add-in

Phase 2A SolidWorks 2025 add-in for exporting TubeCAD payloads and running the TubeCAD headless worker without opening the TubeCAD GUI.

## Scope

- Shows a `TubeCAD` CommandManager tab in SolidWorks.
- Exports the active part into a payload folder:
  - `tube_metadata.json`
  - `tube_trimmed.step`
- Runs `tubecad_worker.exe` in the background.
- Displays result diagnostics in a small WinForms dialog:
  - payload export status
  - notch count
  - `camSafeStep`
  - CAM-safe face counts
  - `straight.step` path
  - worker warnings

The add-in is intentionally thin. SolidWorks API code stays here; TubeCAD/OCCT geometry stays in the external worker.

## Prerequisites

- SolidWorks 2025.
- Visual Studio 2022 with .NET Framework MSBuild.
- TubeCAD Release worker built at:
  `E:\DEV_CONTEXT_PROJECTs\stl_CAD\build\bin\Release\tubecad_worker.exe`
- SolidWorks interop DLLs from:
  `C:\Program Files\SOLIDWORKS Corp\SOLIDWORKS\api\redist\`
- SolidWorksTools DLL from:
  `C:\Program Files\SOLIDWORKS Corp\SOLIDWORKS\solidworkstools.dll`

## Worker Build

Use Release builds. If the C++ build needs the current GLEW workaround:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target tubecad_worker -- /m:1 /v:minimal
```

Verify the worker exists:

```powershell
Get-Item E:\DEV_CONTEXT_PROJECTs\stl_CAD\build\bin\Release\tubecad_worker.exe
```

## Add-in Build

Build to a new output folder when SolidWorks has loaded an older DLL, because SolidWorks locks the loaded assembly.

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" `
  tools\solidworks-addin\TubeCAD.SolidWorksAddin\TubeCAD.SolidWorksAddin.csproj `
  /p:Configuration=Release `
  /p:Platform=AnyCPU `
  /p:RegisterForComInterop=false `
  /p:OutputPath=bin\ReleaseTask7e\ `
  /v:minimal
```

Expected output:

```text
tools\solidworks-addin\TubeCAD.SolidWorksAddin\bin\ReleaseTask7e\TubeCAD.SolidWorksAddin.dll
```

The output folder must also contain:

```text
SolidWorks.Interop.sldworks.dll
SolidWorks.Interop.swconst.dll
SolidWorks.Interop.swpublished.dll
solidworkstools.dll
TubeCAD.SolidWorksAddin.config
```

## Configuration

The add-in reads `TubeCAD.SolidWorksAddin.config` copied next to the DLL:

```text
workerExePath=E:\DEV_CONTEXT_PROJECTs\stl_CAD\build\bin\Release\tubecad_worker.exe
defaultOutputRoot=E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output\solidworks_addin
```

Update `workerExePath` if the worker is moved.

## Post-export SolidWorks Preview Options

After `tubecad_worker.exe` succeeds, the add-in can show the straight output in SolidWorks.

Recommended default:

- `Open as new part`: opens `worker\straight.step` in a new SolidWorks part document. This does not modify the source bent tube part.

Advanced options:

- `Import preview into current part`: imports `worker\straight.step` into the active source part and then offsets the imported sheet/surface preview body with `InsertMoveCopyBody2` so it does not overlap the bent source tube. This modifies the current document and must remain opt-in.
- `No SolidWorks preview`: keeps the export file-only.

The same-document preview names generated import/body/move objects with `TubeCAD_StraightPreview_*` and logs body counts, bounding boxes, selected preview bodies, and offset vectors. If a preview action fails, the export result is still valid as long as `worker_result.json` reports `success=true`.

## Manual Registration

Close SolidWorks before registering a new DLL.

Run PowerShell as administrator:

```powershell
$dll = "E:\DEV_CONTEXT_PROJECTs\stl_CAD\tools\solidworks-addin\TubeCAD.SolidWorksAddin\bin\ReleaseTask7e\TubeCAD.SolidWorksAddin.dll"
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\RegAsm.exe" $dll /codebase /verbose
```

SolidWorks add-in registration keys should exist for GUID:

```text
{7C42A60E-7E29-48F2-A7B4-3E2CBB3B4A31}
```

## Run In SolidWorks

1. Open SolidWorks 2025.
2. Open a tube `.SLDPRT` with `TubeCenterline` sketch and cut features.
3. Go to `Tools > Add-Ins`.
4. Enable `TubeCAD`.
5. Use the `TubeCAD` CommandManager tab.
6. Click `Export Straight Tube`.
7. Confirm output folder or keep the timestamped default.
8. Click `Export Straight Tube` in the dialog.
9. Review the result summary and warnings.
10. Click `Open Folder` to inspect output.

Expected output structure:

```text
<output-root>\payload\tube_metadata.json
<output-root>\payload\tube_trimmed.step
<output-root>\worker\straight.step
<output-root>\worker\straight.json
<output-root>\worker\worker_result.json
<output-root>\worker\worker.log
```

## Smoke Verification

Known manual smoke output:

```text
E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output\solidworks_addin\20260503_134850
```

Expected `worker_result.json` fields:

```json
{
  "success": true,
  "camSafeStep": true,
  "camSafeFaceCount": 1,
  "camSafeCylindricalSurfaceCount": 1,
  "notchCount": 3
}
```

Known non-blocking warnings:

- `Notch AutoNotch_3_loop_1 overlaps bend zone bend_1 with geometric-only compensation.`
- `STEP annotation colors are not available in MVP writer; marker geometry was exported without guaranteed color.`

## Diagnostic Log

The add-in writes load/UI diagnostics to:

```text
E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output\solidworks_addin_smoke.log
```

Useful expected lines:

```text
ConnectToSW done
ConfigureCommandIcons smallExists=True largeExists=True
AddCommandItem2 commandIndex=0
CommandGroup Activate=True
AddClassicMenuFallback menuId=1
AddCommandTab ... addCommandsOk=True
```

## Important Implementation Notes

- Use a valid toolbar icon. SolidWorks does not reliably show toolbar commands when `swToolbarItem` uses image index `-1`.
- Current command group ID is `270509`; changing command layout during development may require a new ID to avoid stale SolidWorks CommandManager cache.
- Keep the worker external in Phase 2A. Do not load Qt/VTK/OCCT-heavy TubeCAD UI into the SolidWorks process.
- If SolidWorks locks the DLL, build to a new output folder and register that new DLL.

## Fallback Smoke Calls

These COM smoke methods are kept for diagnostics:

```vb
Set addin = swApp.GetAddInObject("{7C42A60E-7E29-48F2-A7B4-3E2CBB3B4A31}")
```

If `GetAddInObject` returns an object:

```vb
result = addin.ExportActivePartForSmokeTest("E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output\addin_task5")
result = addin.ExportActivePartAndRunWorkerForSmokeTest("E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output\addin_task6")
```

The production workflow is the toolbar/dialog, not VBA.
