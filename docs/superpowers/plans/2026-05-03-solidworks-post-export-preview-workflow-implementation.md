# SolidWorks Straight Output Preview Workflow Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. Do not spawn parallel subagents unless the user explicitly re-approves it; this project has had Codex stability issues with many subagents.

**Goal:** Improve Phase 2A SolidWorks add-in UX so a successful TubeCAD export can immediately show the converted straight tube in SolidWorks, first as a new STEP part, then as an optional preview body in the current part, then as an isolated derived/configuration workflow.

**Architecture:** Keep the existing Phase 2A worker/file architecture. Add SolidWorks-side post-export preview actions as small, isolated services so geometry conversion remains in `tubecad_worker.exe`. Phase 1 auto-opens `straight.step` as a new document. Phase 2 imports `straight.step` as a preview body into the current part with explicit user opt-in. Phase 3 creates/updates a dedicated configuration for that imported preview to reduce risk of polluting the user's default design state.

**Tech Stack:** SolidWorks 2025 COM API, C#/.NET Framework 4.8 WinForms add-in, existing `tubecad_worker.exe`, STEP file output, `SolidWorks.Interop.sldworks`, `SolidWorks.Interop.swconst`, Release-only MSBuild registration workflow.

---

## Roadmap

### Phase 1: Auto-open `straight.step` as a new SolidWorks part

Safest workflow. The source bent tube part is not modified. After worker success, the add-in opens the generated `worker\straight.step` in SolidWorks as a new part document.

### Phase 2: Import straight preview body into current part

Optional workflow. After worker success, the add-in imports the generated `straight.step` into the active source part as preview geometry. This is more convenient but modifies the current document, so it must be explicit and clearly labeled.

### Phase 3: Derived/configuration preview in the same file

Most integrated workflow. The add-in creates or updates a dedicated configuration such as `TubeCAD_StraightPreview`, imports the straight body there, and hides/suppresses source bodies in that configuration where safe. This keeps the default design state cleaner but is more complex.

---

## Design Decisions

- Do not change TubeCAD worker geometry/export logic in this plan.
- Do not replace file-based IPC.
- Do not modify the current SolidWorks part by default.
- Default UX in Phase 1: `Open straight STEP after export` checked.
- Phase 2 and Phase 3 must be explicit opt-in because they modify the SolidWorks document.
- All SolidWorks preview actions must log to `debug_output\solidworks_addin_smoke.log`.
- If preview/open fails, export is still considered successful and the dialog shows a warning.

---

## Files And Responsibilities

### New Files

- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/SolidWorksPreviewService.cs`
  - Owns SolidWorks post-export actions:
    - open STEP as new document
    - later import STEP into current part
    - later create/update preview configuration
  - Keeps SolidWorks document manipulation out of `ExportDialog`.

- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Models/PostExportPreviewResult.cs`
  - Result DTO for preview/open actions.

### Modified Files

- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/SwAddin.cs`
  - Create `SolidWorksPreviewService` from `_solidWorksApp`.
  - Pass it into `ExportDialog`.
  - Dispose/null it on disconnect.

- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Forms/ExportDialog.cs`
  - Add preview options.
  - Call preview service after worker success.
  - Display preview action status/warnings.

- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/TubeCAD.SolidWorksAddin.csproj`
  - Compile new service/model files.

- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/README.md`
  - Document new preview options and warnings.

- `docs/solidworks-tube-payload/phase2a-addin-worker-method.md`
  - Add post-export preview data flow.

- `docs/PROJECT_STATUS.md`
  - Track phase progress and manual smoke outputs.

---

## Task 1: Add Preview Result DTO And Service Shell

**Files:**
- Create: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Models/PostExportPreviewResult.cs`
- Create: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/SolidWorksPreviewService.cs`
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/TubeCAD.SolidWorksAddin.csproj`

- [x] **Step 1: Add preview result DTO**

Create `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Models/PostExportPreviewResult.cs`:

```csharp
namespace TubeCAD.SolidWorksAddin.Models
{
    public class PostExportPreviewResult
    {
        public bool Success { get; set; }
        public string Action { get; set; } = "";
        public string ErrorMessage { get; set; } = "";
        public string DocumentTitle { get; set; } = "";
        public string DocumentPath { get; set; } = "";
        public int SolidWorksErrors { get; set; }
        public int SolidWorksWarnings { get; set; }
    }
}
```

- [x] **Step 2: Add service shell**

Create `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/SolidWorksPreviewService.cs`:

```csharp
using System;
using System.IO;
using SolidWorks.Interop.sldworks;
using SolidWorks.Interop.swconst;
using TubeCAD.SolidWorksAddin.Models;

namespace TubeCAD.SolidWorksAddin.Services
{
    public class SolidWorksPreviewService
    {
        private readonly SldWorks _solidWorksApp;
        private readonly Action<string> _log;

        public SolidWorksPreviewService(SldWorks solidWorksApp, Action<string> log)
        {
            _solidWorksApp = solidWorksApp;
            _log = log ?? (_ => { });
        }

        public PostExportPreviewResult OpenStepAsNewPart(string stepPath)
        {
            return new PostExportPreviewResult
            {
                Success = false,
                Action = "openStepAsNewPart",
                ErrorMessage = "OpenStepAsNewPart is not implemented yet.",
                DocumentPath = stepPath ?? ""
            };
        }

        public PostExportPreviewResult ImportStepIntoCurrentPart(string stepPath)
        {
            return new PostExportPreviewResult
            {
                Success = false,
                Action = "importStepIntoCurrentPart",
                ErrorMessage = "ImportStepIntoCurrentPart is not implemented yet.",
                DocumentPath = stepPath ?? ""
            };
        }

        public PostExportPreviewResult ImportStepIntoPreviewConfiguration(string stepPath, string configurationName)
        {
            return new PostExportPreviewResult
            {
                Success = false,
                Action = "importStepIntoPreviewConfiguration",
                ErrorMessage = "ImportStepIntoPreviewConfiguration is not implemented yet.",
                DocumentPath = stepPath ?? ""
            };
        }
    }
}
```

- [x] **Step 3: Add files to project**

In `tools/solidworks-addin/TubeCAD.SolidWorksAddin/TubeCAD.SolidWorksAddin.csproj`, add these compile entries inside the existing `<ItemGroup>` with other source files:

```xml
<Compile Include="Models\PostExportPreviewResult.cs" />
<Compile Include="Services\SolidWorksPreviewService.cs" />
```

- [x] **Step 4: Build shell**

Run:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" `
  tools\solidworks-addin\TubeCAD.SolidWorksAddin\TubeCAD.SolidWorksAddin.csproj `
  /p:Configuration=Release `
  /p:Platform=AnyCPU `
  /p:RegisterForComInterop=false `
  /p:OutputPath=bin\ReleasePreview1\ `
  /v:minimal
```

Expected:

```text
TubeCAD.SolidWorksAddin -> ...\bin\ReleasePreview1\TubeCAD.SolidWorksAddin.dll
```

---

## Task 2: Phase 1 - Auto-open `straight.step` As New Part

**Files:**
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/SolidWorksPreviewService.cs`
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/SwAddin.cs`
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Forms/ExportDialog.cs`

- [x] **Step 1: Implement `OpenStepAsNewPart`**

Replace `OpenStepAsNewPart` in `SolidWorksPreviewService.cs` with:

```csharp
public PostExportPreviewResult OpenStepAsNewPart(string stepPath)
{
    var result = new PostExportPreviewResult
    {
        Action = "openStepAsNewPart",
        DocumentPath = stepPath ?? ""
    };

    try
    {
        if (_solidWorksApp == null)
        {
            result.ErrorMessage = "SolidWorks application is not connected.";
            return result;
        }

        if (string.IsNullOrWhiteSpace(stepPath) || !File.Exists(stepPath))
        {
            result.ErrorMessage = "STEP file not found: " + (stepPath ?? "");
            return result;
        }

        int errors = 0;
        int warnings = 0;
        _log("OpenStepAsNewPart path=" + stepPath);
        ModelDoc2 model = _solidWorksApp.OpenDoc6(
            stepPath,
            (int)swDocumentTypes_e.swDocPART,
            (int)swOpenDocOptions_e.swOpenDocOptions_Silent,
            "",
            ref errors,
            ref warnings) as ModelDoc2;

        result.SolidWorksErrors = errors;
        result.SolidWorksWarnings = warnings;

        if (model == null || errors != 0)
        {
            result.ErrorMessage = "SolidWorks failed to open STEP. errors=" + errors + ", warnings=" + warnings;
            _log(result.ErrorMessage);
            return result;
        }

        result.Success = true;
        result.DocumentTitle = model.GetTitle();
        _solidWorksApp.ActivateDoc3(result.DocumentTitle, false, (int)swRebuildOnActivation_e.swUserDecision, ref errors);
        result.SolidWorksErrors = errors;
        _log("OpenStepAsNewPart success title=" + result.DocumentTitle + " activateErrors=" + errors);
        return result;
    }
    catch (Exception ex)
    {
        result.ErrorMessage = ex.GetType().Name + ": " + ex.Message;
        _log("OpenStepAsNewPart exception=" + result.ErrorMessage);
        return result;
    }
}
```

- [x] **Step 2: Wire preview service in `SwAddin`**

In `SwAddin.cs`, add a field:

```csharp
private SolidWorksPreviewService _previewService;
```

After `_workerService = new TubeCadWorkerService();`, add:

```csharp
_previewService = new SolidWorksPreviewService(_solidWorksApp, WriteSmokeLog);
```

In `DisconnectFromSW`, add:

```csharp
_previewService = null;
```

Change dialog construction from:

```csharp
using (var dialog = new ExportDialog(_payloadExportService, _workerService, _config ?? AddinConfig.Load()))
```

to:

```csharp
using (var dialog = new ExportDialog(_payloadExportService, _workerService, _previewService, _config ?? AddinConfig.Load()))
```

- [x] **Step 3: Add checkbox and constructor parameter to dialog**

In `ExportDialog.cs`, add using if missing:

```csharp
using TubeCAD.SolidWorksAddin.Models;
```

Add field:

```csharp
private readonly SolidWorksPreviewService _previewService;
private readonly CheckBox _openStepCheckBox = new CheckBox();
```

Change constructor signature to:

```csharp
public ExportDialog(PayloadExportService payloadExportService,
                    TubeCadWorkerService workerService,
                    SolidWorksPreviewService previewService,
                    AddinConfig config)
```

Inside constructor, assign:

```csharp
_previewService = previewService;
```

In `InitializeComponent`, after `_exportButton` setup and before result rows, add:

```csharp
_openStepCheckBox.Text = "Open straight STEP as new part after export";
_openStepCheckBox.Checked = true;
_openStepCheckBox.AutoSize = true;
_openStepCheckBox.Anchor = AnchorStyles.Left;
root.Controls.Add(_openStepCheckBox, 1, 2);
root.SetColumnSpan(_openStepCheckBox, 2);
```

Shift existing result rows down by one row:

```csharp
AddResultRow(root, 3, "Payload", _payloadLabel);
AddResultRow(root, 4, "Notches", _notchLabel);
AddResultRow(root, 5, "CAM-safe STEP", _camSafeLabel);
AddResultRow(root, 6, "Faces", _faceLabel);
AddResultRow(root, 7, "Straight STEP", _stepLabel);
root.Controls.Add(new Label { Text = "Status", AutoSize = true, Anchor = AnchorStyles.Left | AnchorStyles.Top }, 0, 8);
root.Controls.Add(_statusTextBox, 1, 8);
```

Update `RowCount` from `9` to `10` and add one more `RowStyle` for the checkbox row.

- [x] **Step 4: Call preview after worker success**

In `OnExport`, after `AppendStatus("Done.");` and before enabling open folder, add:

```csharp
if (_openStepCheckBox.Checked && _previewService != null)
{
    AppendStatus("Opening straight STEP in SolidWorks...");
    PostExportPreviewResult preview = _previewService.OpenStepAsNewPart(worker.StraightStepPath);
    if (preview.Success)
    {
        AppendStatus("Opened straight part: " + preview.DocumentTitle);
    }
    else
    {
        AppendStatus("Open straight STEP failed: " + preview.ErrorMessage);
        MessageBox.Show(this, preview.ErrorMessage, "TubeCAD Open Straight STEP", MessageBoxButtons.OK, MessageBoxIcon.Warning);
    }
}
```

- [x] **Step 5: Build Phase 1**

Run:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" `
  tools\solidworks-addin\TubeCAD.SolidWorksAddin\TubeCAD.SolidWorksAddin.csproj `
  /p:Configuration=Release `
  /p:Platform=AnyCPU `
  /p:RegisterForComInterop=false `
  /p:OutputPath=bin\ReleasePreviewPhase1\ `
  /v:minimal
```

Expected: build succeeds.

- [x] **Step 6: Manual SolidWorks smoke test Phase 1**

Register `ReleasePreviewPhase1` DLL with `RegAsm`, then in SolidWorks:

```text
1. Open bent tube part.
2. Click TubeCAD > Export Straight Tube.
3. Leave "Open straight STEP as new part after export" checked.
4. Run export.
5. Confirm worker success.
6. Confirm SolidWorks opens the straight STEP as a new part document.
7. Confirm original bent tube document remains open and unmodified.
```

Expected log contains:

```text
OpenStepAsNewPart path=...
OpenStepAsNewPart success title=...
```

---

## Task 3: Phase 2 - Optional Import Preview Body Into Current Part

**Research References:**
- `docs/research-solidworks-step-current-part-import-2025.md`
- `docs/research-solidworks-move-imported-surface-body-2025.md`

**Files:**
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/SolidWorksPreviewService.cs`
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Forms/ExportDialog.cs`
- Modify: `docs/PROJECT_STATUS.md`

- [x] **Step 1: Add helper methods for current-part diagnostics**

In `SolidWorksPreviewService.cs`, add these private helpers inside `SolidWorksPreviewService`:

```csharp
private static int CountBodies(ModelDoc2 model, int bodyType)
{
    PartDoc part = model as PartDoc;
    if (part == null)
    {
        return 0;
    }

    object bodiesObj = part.GetBodies2(bodyType, false);
    if (bodiesObj is object[] bodies)
    {
        return bodies.Length;
    }

    return 0;
}

private static string MakePreviewFeatureName()
{
    return "TubeCAD_StraightPreview_" + DateTime.Now.ToString("yyyyMMdd_HHmmss");
}
```

These helpers let the add-in log whether same-document import added sheet/solid bodies.

- [x] **Step 2: Implement direct `InsertImportedFeature` current-part import**

Replace `ImportStepIntoCurrentPart` in `SolidWorksPreviewService.cs` with:

```csharp
public PostExportPreviewResult ImportStepIntoCurrentPart(string stepPath)
{
    var result = new PostExportPreviewResult
    {
        Action = "importStepIntoCurrentPart",
        DocumentPath = stepPath ?? ""
    };

    try
    {
        if (_solidWorksApp == null)
        {
            result.ErrorMessage = "SolidWorks application is not connected.";
            return result;
        }

        ModelDoc2 sourceDoc = _solidWorksApp.ActiveDoc as ModelDoc2;
        PartDoc sourcePart = sourceDoc as PartDoc;
        if (sourceDoc == null || sourcePart == null)
        {
            result.ErrorMessage = "The active SolidWorks document is not a part.";
            return result;
        }

        if (string.IsNullOrWhiteSpace(stepPath) || !File.Exists(stepPath))
        {
            result.ErrorMessage = "STEP file not found: " + (stepPath ?? "");
            return result;
        }

        string normalizedStepPath = Path.GetFullPath(stepPath);
        string sourceTitle = sourceDoc.GetTitle();
        int activateErrors = 0;
        _solidWorksApp.ActivateDoc3(sourceTitle, false, (int)swRebuildOnActivation_e.swUserDecision, ref activateErrors);

        int solidBefore = CountBodies(sourceDoc, (int)swBodyType_e.swSolidBody);
        int sheetBefore = CountBodies(sourceDoc, (int)swBodyType_e.swSheetBody);
        string featureName = MakePreviewFeatureName();
        int importErrors = 0;

        _log("ImportStepIntoCurrentPart InsertImportedFeature path=" + normalizedStepPath
            + " source=" + sourceTitle
            + " solidBefore=" + solidBefore
            + " sheetBefore=" + sheetBefore);

        object featureObj = sourcePart.InsertImportedFeature(normalizedStepPath, ref importErrors);
        Feature feature = featureObj as Feature;
        result.SolidWorksErrors = importErrors;

        if (feature == null || importErrors != 0)
        {
            result.ErrorMessage = "InsertImportedFeature failed. errors=" + importErrors;
            _log(result.ErrorMessage);
            return result;
        }

        feature.Name = featureName;
        sourceDoc.ForceRebuild3(false);

        int solidAfter = CountBodies(sourceDoc, (int)swBodyType_e.swSolidBody);
        int sheetAfter = CountBodies(sourceDoc, (int)swBodyType_e.swSheetBody);
        result.Success = true;
        result.DocumentTitle = sourceTitle;
        result.ErrorMessage = "Imported preview feature " + featureName
            + ". solids " + solidBefore + "->" + solidAfter
            + ", sheets " + sheetBefore + "->" + sheetAfter + ".";

        _log("ImportStepIntoCurrentPart success feature=" + featureName
            + " solidAfter=" + solidAfter
            + " sheetAfter=" + sheetAfter);
        return result;
    }
    catch (Exception ex)
    {
        result.ErrorMessage = ex.GetType().Name + ": " + ex.Message;
        _log("ImportStepIntoCurrentPart exception=" + result.ErrorMessage);
        return result;
    }
}
```

This is the first official same-document import attempt. It is opt-in only and logs body counts.

- [x] **Step 3: Add explicit preview mode controls**

In `ExportDialog.cs`, replace the Phase 1 checkbox field:

```csharp
private readonly CheckBox _openStepCheckBox = new CheckBox();
```

with:

```csharp
private readonly RadioButton _openNewPartRadio = new RadioButton();
private readonly RadioButton _importCurrentPartRadio = new RadioButton();
private readonly RadioButton _noPreviewRadio = new RadioButton();
```

In `InitializeComponent`, replace the checkbox setup:

```csharp
_openStepCheckBox.Text = "Open straight STEP as new part after export";
_openStepCheckBox.Checked = true;
_openStepCheckBox.AutoSize = true;
_openStepCheckBox.Anchor = AnchorStyles.Left;
root.Controls.Add(_openStepCheckBox, 1, 2);
root.SetColumnSpan(_openStepCheckBox, 2);
```

with:

```csharp
var previewGroup = new GroupBox
{
    Text = "After export preview",
    Dock = DockStyle.Fill,
    Height = 72
};
var previewFlow = new FlowLayoutPanel { Dock = DockStyle.Fill };
_openNewPartRadio.Text = "Open as new part";
_openNewPartRadio.Checked = true;
_openNewPartRadio.AutoSize = true;
_importCurrentPartRadio.Text = "Import preview into current part (modifies document)";
_importCurrentPartRadio.AutoSize = true;
_noPreviewRadio.Text = "No SolidWorks preview";
_noPreviewRadio.AutoSize = true;
previewFlow.Controls.Add(_openNewPartRadio);
previewFlow.Controls.Add(_importCurrentPartRadio);
previewFlow.Controls.Add(_noPreviewRadio);
previewGroup.Controls.Add(previewFlow);
root.Controls.Add(previewGroup, 1, 2);
root.SetColumnSpan(previewGroup, 2);
```

If the radio text wraps poorly in SolidWorks, increase dialog width from `820` to `900`.

- [x] **Step 4: Route preview mode after worker success**

In `ExportDialog.cs`, replace the Phase 1 checkbox block:

```csharp
if (_openStepCheckBox.Checked && _previewService != null)
{
    AppendStatus("Opening straight STEP in SolidWorks...");
    PostExportPreviewResult preview = _previewService.OpenStepAsNewPart(worker.StraightStepPath);
    if (preview.Success)
    {
        AppendStatus("Opened straight part: " + preview.DocumentTitle);
    }
    else
    {
        AppendStatus("Open straight STEP failed: " + preview.ErrorMessage);
        MessageBox.Show(this, preview.ErrorMessage, "TubeCAD Open Straight STEP", MessageBoxButtons.OK, MessageBoxIcon.Warning);
    }
}
```

with:

```csharp
if (_previewService != null && !_noPreviewRadio.Checked)
{
    PostExportPreviewResult preview;
    if (_importCurrentPartRadio.Checked)
    {
        DialogResult confirm = MessageBox.Show(
            this,
            "Import preview into the current part will modify the active SolidWorks document. Continue?",
            "TubeCAD Preview Import",
            MessageBoxButtons.YesNo,
            MessageBoxIcon.Warning);
        if (confirm != DialogResult.Yes)
        {
            AppendStatus("Preview import skipped by user.");
            _openFolderButton.Enabled = true;
            return;
        }

        AppendStatus("Importing straight preview into current part...");
        preview = _previewService.ImportStepIntoCurrentPart(worker.StraightStepPath);
    }
    else
    {
        AppendStatus("Opening straight STEP in SolidWorks...");
        preview = _previewService.OpenStepAsNewPart(worker.StraightStepPath);
    }

    if (preview.Success)
    {
        AppendStatus("Preview action succeeded: " + preview.Action + " " + preview.DocumentTitle);
        if (!string.IsNullOrWhiteSpace(preview.ErrorMessage))
        {
            AppendStatus("Preview note: " + preview.ErrorMessage);
        }
    }
    else
    {
        AppendStatus("Preview action failed: " + preview.ErrorMessage);
        MessageBox.Show(this, preview.ErrorMessage, "TubeCAD Preview", MessageBoxButtons.OK, MessageBoxIcon.Warning);
    }
}
```

- [x] **Step 5: Build direct import Phase 2**

Run:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" `
  tools\solidworks-addin\TubeCAD.SolidWorksAddin\TubeCAD.SolidWorksAddin.csproj `
  /p:Configuration=Release `
  /p:Platform=AnyCPU `
  /p:RegisterForComInterop=false `
  /p:OutputPath=bin\ReleasePreviewPhase2\ `
  /v:minimal
```

Expected: build succeeds.

- [x] **Step 6: Manual SolidWorks smoke test direct import**

Register `ReleasePreviewPhase2`, then:

```text
1. Open bent tube source part.
2. Click TubeCAD > Export Straight Tube.
3. Select "Import preview into current part (modifies document)".
4. Run export.
5. Confirm warning dialog appears.
6. Choose Yes.
7. Confirm a new feature named TubeCAD_StraightPreview_<timestamp> appears in the FeatureManager tree.
8. Confirm worker output still reports success=true and camSafeStep=true.
9. Confirm original bent tube features remain present.
10. Do not save the source part unless this preview behavior is desired.
```

Expected log contains:

```text
ImportStepIntoCurrentPart InsertImportedFeature path=...
ImportStepIntoCurrentPart success feature=TubeCAD_StraightPreview_...
```

If direct import fails, expected log contains:

```text
InsertImportedFeature failed. errors=...
```

- [x] **Step 6A: Add automatic offset for same-document preview**

Manual smoke showed the imported straight STEP preview is usable, but it overlaps the source bent tube in the same part. Added `ReleasePreviewPhase2c` implementation:

- snapshot source bodies before/after `InsertImportedFeature`;
- detect newly added preview bodies;
- prefer new sheet/surface bodies;
- compute source/preview bounding boxes in meters;
- select preview bodies with `Body2.Select2(..., SelectData.Mark = 1)`;
- move the preview out of the source body with `FeatureManager.InsertMoveCopyBody2`;
- name generated import/body/move features with `TubeCAD_StraightPreview_*`;
- log source bbox, preview bbox, selected body info, offset vector, and move result.

Expected log contains:

```text
ImportStepIntoCurrentPart offset input previewBox=...
ImportStepIntoCurrentPart select previewBody ...
ImportStepIntoCurrentPart offset success feature=TubeCAD_StraightPreview_Offset_...
```

Build output:

```text
tools\solidworks-addin\TubeCAD.SolidWorksAddin\bin\ReleasePreviewPhase2c\TubeCAD.SolidWorksAddin.dll
```

- [ ] **Step 7: If direct import fails, implement temp SLDPRT fallback plan**

Only do this step if Step 6 direct import fails or imports unusable geometry.

Add a second method to `SolidWorksPreviewService.cs`:

```csharp
private PostExportPreviewResult ImportViaTemporaryPart(string stepPath, ModelDoc2 sourceDoc)
{
    var result = new PostExportPreviewResult
    {
        Action = "importStepIntoCurrentPartViaTemporaryPart",
        DocumentPath = stepPath ?? ""
    };

    // Implementation rule:
    // 1. Open straight.step as new part using the proven Phase 1 method flow.
    // 2. Save imported straight part to <worker>\straight_preview.sldprt.
    // 3. Reactivate sourceDoc.
    // 4. Call ((PartDoc)sourceDoc).InsertPart3(tempSldprtPath, options, "").
    // 5. Use options: swInsertPartImportSurfaces | swInsertPartImportSolids | swInsertPartBreakLink | swInsertPartDontZoomAll.
    // 6. Name the returned feature TubeCAD_StraightPreview_<timestamp>.
    // 7. Log before/after body counts.

    result.ErrorMessage = "Temporary SLDPRT fallback is planned but not implemented until direct import is manually verified.";
    return result;
}
```

Do not implement body-copy fallback in this task. Body-copy is Phase 2 advanced/future if both direct import and temp SLDPRT fallback are insufficient.

---
## Task 4: Phase 3 - Dedicated Preview Configuration Workflow

**Files:**
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/SolidWorksPreviewService.cs`
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Forms/ExportDialog.cs`
- Modify: `docs/solidworks-tube-payload/phase2a-addin-worker-method.md`

- [ ] **Step 1: Implement safe configuration creation shell**

Replace `ImportStepIntoPreviewConfiguration` with:

```csharp
public PostExportPreviewResult ImportStepIntoPreviewConfiguration(string stepPath, string configurationName)
{
    var result = new PostExportPreviewResult
    {
        Action = "importStepIntoPreviewConfiguration",
        DocumentPath = stepPath ?? ""
    };

    try
    {
        if (_solidWorksApp == null)
        {
            result.ErrorMessage = "SolidWorks application is not connected.";
            return result;
        }

        ModelDoc2 model = _solidWorksApp.ActiveDoc as ModelDoc2;
        if (model == null)
        {
            result.ErrorMessage = "No active SolidWorks part is available.";
            return result;
        }

        string configName = string.IsNullOrWhiteSpace(configurationName)
            ? "TubeCAD_StraightPreview"
            : configurationName.Trim();

        _log("ImportStepIntoPreviewConfiguration config=" + configName + " step=" + stepPath);
        bool showOk = model.ShowConfiguration2(configName);
        if (!showOk)
        {
            bool addOk = model.AddConfiguration3(
                configName,
                "TubeCAD straight preview generated by add-in",
                "",
                0);
            if (!addOk)
            {
                result.ErrorMessage = "Failed to create preview configuration: " + configName;
                _log(result.ErrorMessage);
                return result;
            }
            model.ShowConfiguration2(configName);
        }

        result.Success = true;
        result.DocumentTitle = model.GetTitle();
        result.ErrorMessage = "Preview configuration was created/activated. Automatic body import is deferred until Phase 2 body insertion is verified.";
        _log("ImportStepIntoPreviewConfiguration safe-shell success title=" + result.DocumentTitle);
        return result;
    }
    catch (Exception ex)
    {
        result.ErrorMessage = ex.GetType().Name + ": " + ex.Message;
        _log("ImportStepIntoPreviewConfiguration exception=" + result.ErrorMessage);
        return result;
    }
}
```

- [ ] **Step 2: Add configuration preview radio option**

In `ExportDialog.cs`, add:

```csharp
private readonly RadioButton _previewConfigurationRadio = new RadioButton();
```

Add it to the preview flow:

```csharp
_previewConfigurationRadio.Text = "Create/update TubeCAD_StraightPreview configuration";
_previewConfigurationRadio.AutoSize = true;
previewFlow.Controls.Add(_previewConfigurationRadio);
```

- [ ] **Step 3: Route configuration preview mode**

In preview routing, before `_importCurrentPartRadio.Checked`, add:

```csharp
if (_previewConfigurationRadio.Checked)
{
    DialogResult confirm = MessageBox.Show(
        this,
        "This will create or activate a TubeCAD_StraightPreview configuration in the current part. Continue?",
        "TubeCAD Preview Configuration",
        MessageBoxButtons.YesNo,
        MessageBoxIcon.Warning);
    if (confirm != DialogResult.Yes)
    {
        AppendStatus("Preview configuration skipped by user.");
        return;
    }

    AppendStatus("Creating/updating TubeCAD_StraightPreview configuration...");
    preview = _previewService.ImportStepIntoPreviewConfiguration(worker.StraightStepPath, "TubeCAD_StraightPreview");
}
else if (_importCurrentPartRadio.Checked)
{
    // existing import current part branch
}
```

- [ ] **Step 4: Build Phase 3 shell**

Run:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" `
  tools\solidworks-addin\TubeCAD.SolidWorksAddin\TubeCAD.SolidWorksAddin.csproj `
  /p:Configuration=Release `
  /p:Platform=AnyCPU `
  /p:RegisterForComInterop=false `
  /p:OutputPath=bin\ReleasePreviewPhase3\ `
  /v:minimal
```

Expected: build succeeds.

- [ ] **Step 5: Manual SolidWorks smoke test Phase 3 shell**

Register `ReleasePreviewPhase3`, then:

```text
1. Open bent tube source part.
2. Export with "Create/update TubeCAD_StraightPreview configuration" selected.
3. Confirm warning dialog appears.
4. Choose Yes.
5. Confirm SolidWorks creates or activates TubeCAD_StraightPreview configuration.
6. Confirm no automatic body insertion happens yet.
7. Confirm default configuration can still be selected.
```

Expected log contains:

```text
ImportStepIntoPreviewConfiguration safe-shell success
```

---

## Task 5: Documentation And Status Updates

**Files:**
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/README.md`
- Modify: `docs/solidworks-tube-payload/phase2a-addin-worker-method.md`
- Modify: `docs/PROJECT_STATUS.md`

- [ ] **Step 1: Update add-in README preview section**

Add this section to `tools/solidworks-addin/TubeCAD.SolidWorksAddin/README.md`:

```markdown
## Post-export SolidWorks Preview Options

After `tubecad_worker.exe` succeeds, the add-in can show the straight output in SolidWorks.

Recommended default:

- `Open as new part`: opens `worker\straight.step` in a new SolidWorks part document. This does not modify the source bent tube part.

Advanced options:

- `Import preview into current part`: intended to place the straight output in the active source part. This modifies the current document and must remain opt-in.
- `TubeCAD_StraightPreview configuration`: intended to isolate the straight preview in a dedicated configuration. This also modifies the current file and must remain opt-in.

If a preview action fails, the export result is still valid as long as `worker_result.json` reports `success=true`.
```

- [ ] **Step 2: Update method reference**

Add to `docs/solidworks-tube-payload/phase2a-addin-worker-method.md` under Data Flow:

````markdown
## Post-export Preview Flow

The worker always writes files first. SolidWorks preview actions happen after worker success:

```text
worker\straight.step
  -> default: OpenDoc6 as new SolidWorks part
  -> optional: import preview into current part
  -> optional: create/update TubeCAD_StraightPreview configuration
```

The default new-part preview is non-destructive. Same-document previews are opt-in because they modify the active SolidWorks file.
````

- [ ] **Step 3: Update project status**

Add current phase notes to `docs/PROJECT_STATUS.md`:

```markdown
- [ ] SolidWorks post-export preview workflow - Phase 1 opens `straight.step` as a new part; Phase 2/3 same-document preview paths are gated behind explicit opt-in and manual API verification.
```

- [ ] **Step 4: Verify docs**

Run:

```powershell
rg -n "Post-export SolidWorks Preview Options|Post-export Preview Flow|SolidWorks post-export preview" tools\solidworks-addin\TubeCAD.SolidWorksAddin\README.md docs\solidworks-tube-payload\phase2a-addin-worker-method.md docs\PROJECT_STATUS.md
```

Expected: all three docs contain the new preview wording.

---

## Acceptance Criteria

### Phase 1 acceptance

- Export still writes payload and worker outputs.
- Dialog has `Open straight STEP as new part after export` checked by default.
- Successful export opens `worker\straight.step` as a new SolidWorks part.
- Source bent tube part remains open and unmodified.
- Preview failure is shown as warning, not as export failure.

### Phase 2 acceptance

- Same-document preview is not default.
- User must explicitly select it and confirm warning.
- Safe draft does not silently alter the source part until body insertion API is verified.
- Logs record the preview action.

### Phase 3 acceptance

- Configuration preview is not default.
- User must explicitly select it and confirm warning.
- `TubeCAD_StraightPreview` configuration can be created/activated.
- Default configuration remains accessible.
- Automatic body insertion remains blocked until Phase 2 insertion is verified.

---

## Risk Controls

- **Risk: Source SolidWorks part is modified unexpectedly.**
  - Control: Phase 1 default opens a new part only. Phase 2/3 require explicit opt-in and confirmation.

- **Risk: Import body API corrupts active part.**
  - Control: Phase 2 first implementation is a safe draft. Do not implement automatic body insertion without manual SolidWorks 2025 API verification.

- **Risk: Export succeeds but preview fails.**
  - Control: Treat preview as post-export action. Keep `worker_result.json` as source of export truth.

- **Risk: SolidWorks add-in DLL gets locked.**
  - Control: Build new output directories for manual smoke tests.

- **Risk: Worker geometry regressions get hidden by UI work.**
  - Control: Do not change worker geometry code in this plan.

---

## Self-Review Checklist

- [ ] Three phases are explicit and ordered.
- [ ] Phase 1 is non-destructive and default.
- [ ] Phase 2 and Phase 3 are opt-in because they modify the current SolidWorks document.
- [ ] No TubeCAD GUI is launched.
- [ ] No worker geometry changes are included.
- [ ] Manual SolidWorks smoke tests are specified for each phase.

