# SolidWorks AutoDetect Payload Exporter Phase 1 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. Do not spawn parallel subagents unless the user explicitly re-approves it; this project has had Codex stability issues with many subagents.

**Goal:** Upgrade the current SolidWorks VBA macro so users no longer need to rename cut features to `TubeNotch_*`; the macro automatically detects cut/notch features with generated boundary loops and exports the same TubeCAD payload schema.

**Architecture:** Keep the current payload contract (`tube_trimmed.step` + `tube_metadata.json`) and TubeCAD importer unchanged for Phase 1. Replace name-based notch discovery in `TubeCADExportPayload.bas` with auto-detection that scans feature faces/loops, filters features that expose valid boundary loops, assigns stable generated IDs, and records diagnostics in JSON.

**Tech Stack:** SolidWorks 2025 VBA macro, SolidWorks feature/face/loop/edge APIs, existing TubeCAD payload JSON parser, existing Release CMake tests for payload parsing/export.

---

## Scope

Phase 1 only changes the macro-side workflow:

- User still runs the macro.
- User still chooses an output folder.
- Macro still writes `tube_trimmed.step` and `tube_metadata.json`.
- User no longer has to rename cut features to `TubeNotch_*`.

Out of scope for Phase 1:

- SolidWorks add-in toolbar button.
- Direct TubeCAD launch/watched folder.
- STEP-only TubeCAD detection.
- Removing JSON metadata.
- Automatic centerline detection without `TubeCenterline` sketch.

---

## Current Macro Behavior

Current file:

```text
tools/solidworks/TubeCADExportPayload.bas
```

Current notch discovery:

```vb
Private Function IsTubeNotchFeature(ByVal feat As Object) As Boolean
    IsTubeNotchFeature = (StrComp(Left$(feat.Name, Len("TubeNotch_")), "TubeNotch_", vbTextCompare) = 0)
End Function
```

Only features named `TubeNotch_*` are exported. This is reliable but manual and error-prone.

---

## Target Detection Method

The macro should scan all features and detect notch/cut candidates by geometry:

1. Visit every feature in the active part.
2. Skip sketch-only/reference/suppressed features.
3. Get generated faces with `feat.GetFaces`.
4. For each face, get loops with `face.GetLoops`; fallback to `face.GetEdges`.
5. Sample loop edges into 3D points using the existing `EdgeSamplePointsJson`.
6. Keep only loops with enough non-duplicate points.
7. Keep only features with at least one valid boundary loop.
8. Assign generated ID:

```text
AutoNotch_1
AutoNotch_2
...
```

9. Preserve source feature name for debugging:

```json
"sourceFeature": "Cut-Extrude3",
"sourceFeatureType": "Cut",
"autoDetected": true
```

10. If feature was explicitly named `TubeNotch_*`, keep the old ID for backward compatibility:

```text
TubeNotch_1
```

This makes existing manual samples continue to work while enabling no-rename operation.

---

## Risk Controls

Auto-detecting every face loop can over-detect unrelated features. Phase 1 uses conservative filters:

- Feature must produce at least one face with at least one closed-ish boundary loop.
- Feature type/name should look like a cut/removal feature when available.
- Exclude sketches, planes, axes, folders, mates, reference geometry.
- Exclude features with too many loops unless explicitly named `TubeNotch_*`.
- Add diagnostics counts to metadata so false positives are visible.

If auto-detection misses a feature, user can still rename it `TubeNotch_*` as an override.

---

## Files And Responsibilities

- Modify: `tools/solidworks/TubeCADExportPayload.bas`
  - Add auto-detection helpers.
  - Replace `ReadTubeNotchesJson` with mixed explicit + auto detection.
  - Add diagnostics in metadata.
- Modify: `docs/solidworks-tube-payload/payload-schema.md`
  - Document `autoDetected`, `sourceFeatureType`, and generated `AutoNotch_*` IDs.
- Modify: `docs/solidworks-tube-payload/README.md`
  - Update user workflow: no rename required, rename remains optional override.
- Modify: `docs/PROJECT_STATUS.md`
  - Record Phase 1 plan/status.

No TubeCAD C++ code should be required unless the current parser rejects additional JSON fields. The reader already ignores unknown fields in notch objects, so this should remain backward compatible.

---

## Verification Strategy

Because SolidWorks macro execution cannot be fully automated in CTest here:

1. Use text/static checks on the macro to ensure old name-only gate is removed from the main path.
2. Keep existing C++ payload/import/export tests passing.
3. Manually run the macro in SolidWorks 2025 on a part whose cut features are not named `TubeNotch_*`.
4. Confirm `tube_metadata.json` has `notches[]` entries with `AutoNotch_*`.
5. Import/export in TubeCAD and confirm CAM-safe straight STEP still reports `camSafeStep=true`.

Build/test command:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_solidworks_tube_payload test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R "SolidWorksTubePayloadTest|StraightNotchedExportTest" --output-on-failure
```

If CMake target syntax rejects multiple targets, run the two targets separately.

---

### Task 1: Add Macro Diagnostics Fields

**Files:**
- Modify: `tools/solidworks/TubeCADExportPayload.bas`

- [x] **Step 1: Add module-level counters**

Near constants at the top of the macro, add:

```vb
Private mAutoDetectVisitedFeatures As Long
Private mAutoDetectCandidateFeatures As Long
Private mAutoDetectExportedFeatures As Long
Private mAutoDetectSkippedFeatures As Long
```

- [x] **Step 2: Reset counters before writing metadata**

At the start of `WriteMetadata`, before reading custom properties, add:

```vb
mAutoDetectVisitedFeatures = 0
mAutoDetectCandidateFeatures = 0
mAutoDetectExportedFeatures = 0
mAutoDetectSkippedFeatures = 0
```

- [x] **Step 3: Add diagnostics JSON helper**

Add after `ReadNumericCustomPropertyJson`:

```vb
Private Function AutoDetectDiagnosticsJson() As String
    AutoDetectDiagnosticsJson = "{""visitedFeatures"":" & CStr(mAutoDetectVisitedFeatures) & _
        ",""candidateFeatures"":" & CStr(mAutoDetectCandidateFeatures) & _
        ",""exportedFeatures"":" & CStr(mAutoDetectExportedFeatures) & _
        ",""skippedFeatures"":" & CStr(mAutoDetectSkippedFeatures) & "}"
End Function
```

- [x] **Step 4: Insert diagnostics into metadata**

In `WriteMetadata`, after `notches` array, change:

```vb
json = json & "  ]" & vbCrLf
```

to:

```vb
json = json & "  ]," & vbCrLf
json = json & "  ""autoDetectDiagnostics"": " & AutoDetectDiagnosticsJson() & vbCrLf
```

- [x] **Step 5: Static verify**

Run:

```powershell
rg -n "autoDetectDiagnostics|mAutoDetectVisitedFeatures|AutoDetectDiagnosticsJson" tools/solidworks/TubeCADExportPayload.bas
```

Expected: all new diagnostics symbols are present.

---

### Task 2: Add Feature Type Filtering Helpers

**Files:**
- Modify: `tools/solidworks/TubeCADExportPayload.bas`

- [x] **Step 1: Add safe type-name helper**

Add after `IsTubeNotchFeature`:

```vb
Private Function SafeFeatureTypeName(ByVal feat As Object) As String
    On Error GoTo TypeError
    SafeFeatureTypeName = feat.GetTypeName2
    Exit Function
TypeError:
    Err.Clear
    SafeFeatureTypeName = ""
End Function
```

- [x] **Step 2: Add excluded feature type helper**

Add after `SafeFeatureTypeName`:

```vb
Private Function IsExcludedFeatureType(ByVal typeName As String) As Boolean
    IsExcludedFeatureType = _
        (StrComp(typeName, "ProfileFeature", vbTextCompare) = 0 Or _
         StrComp(typeName, "3DProfileFeature", vbTextCompare) = 0 Or _
         StrComp(typeName, "RefPlane", vbTextCompare) = 0 Or _
         StrComp(typeName, "RefAxis", vbTextCompare) = 0 Or _
         StrComp(typeName, "OriginProfileFeature", vbTextCompare) = 0 Or _
         StrComp(typeName, "HistoryFolder", vbTextCompare) = 0 Or _
         StrComp(typeName, "CommentsFolder", vbTextCompare) = 0 Or _
         StrComp(typeName, "SolidBodyFolder", vbTextCompare) = 0)
End Function
```

- [x] **Step 3: Add cut-like feature helper**

Add after `IsExcludedFeatureType`:

```vb
Private Function IsCutLikeFeature(ByVal feat As Object, ByVal typeName As String) As Boolean
    If IsTubeNotchFeature(feat) Then
        IsCutLikeFeature = True
        Exit Function
    End If

    If InStr(1, typeName, "Cut", vbTextCompare) > 0 Then
        IsCutLikeFeature = True
        Exit Function
    End If

    If InStr(1, feat.Name, "cut", vbTextCompare) > 0 Then
        IsCutLikeFeature = True
        Exit Function
    End If

    If InStr(1, feat.Name, "notch", vbTextCompare) > 0 Then
        IsCutLikeFeature = True
        Exit Function
    End If
End Function
```

- [x] **Step 4: Static verify**

Run:

```powershell
rg -n "SafeFeatureTypeName|IsExcludedFeatureType|IsCutLikeFeature" tools/solidworks/TubeCADExportPayload.bas
```

Expected: helper functions are present.

---

### Task 3: Add Boundary Loop Counting And Candidate Detection

**Files:**
- Modify: `tools/solidworks/TubeCADExportPayload.bas`

- [x] **Step 1: Add valid loop counter**

Add before `ReadNotchBoundaryLoopsJson`:

```vb
Private Function CountValidBoundaryLoops(ByVal notchFeature As Object) As Long
    On Error GoTo CountError

    Dim faces As Variant
    faces = notchFeature.GetFaces
    If Not VariantHasArrayItems(faces) Then Exit Function

    Dim faceIndex As Long
    For faceIndex = LBound(faces) To UBound(faces)
        Dim face As Object
        Set face = faces(faceIndex)

        Dim loops As Variant
        loops = face.GetLoops
        If VariantHasArrayItems(loops) Then
            Dim loopIndex As Long
            For loopIndex = LBound(loops) To UBound(loops)
                Dim loopObj As Object
                Set loopObj = loops(loopIndex)
                Dim loopEdges As Variant
                loopEdges = loopObj.GetEdges
                If VariantHasArrayItems(loopEdges) Then
                    CountValidBoundaryLoops = CountValidBoundaryLoops + 1
                End If
            Next loopIndex
        Else
            Dim faceEdges As Variant
            faceEdges = face.GetEdges
            If VariantHasArrayItems(faceEdges) Then
                CountValidBoundaryLoops = CountValidBoundaryLoops + 1
            End If
        End If
    Next faceIndex
    Exit Function

CountError:
    Err.Clear
    CountValidBoundaryLoops = 0
End Function
```

- [x] **Step 2: Add candidate helper**

Add after `CountValidBoundaryLoops`:

```vb
Private Function IsAutoNotchCandidate(ByVal feat As Object) As Boolean
    Dim typeName As String
    typeName = SafeFeatureTypeName(feat)

    If IsExcludedFeatureType(typeName) Then Exit Function
    If Not IsCutLikeFeature(feat, typeName) Then Exit Function

    Dim loopCount As Long
    loopCount = CountValidBoundaryLoops(feat)
    If loopCount <= 0 Then Exit Function

    If Not IsTubeNotchFeature(feat) And loopCount > 12 Then Exit Function

    IsAutoNotchCandidate = True
End Function
```

- [x] **Step 3: Static verify**

Run:

```powershell
rg -n "CountValidBoundaryLoops|IsAutoNotchCandidate" tools/solidworks/TubeCADExportPayload.bas
```

Expected: both helpers are present.

---

### Task 4: Generate Stable AutoNotch IDs

**Files:**
- Modify: `tools/solidworks/TubeCADExportPayload.bas`

- [x] **Step 1: Add generated ID helper**

Add after `IsAutoNotchCandidate`:

```vb
Private Function ExportNotchId(ByVal feat As Object, ByVal autoIndex As Long) As String
    If IsTubeNotchFeature(feat) Then
        ExportNotchId = feat.Name
    Else
        ExportNotchId = "AutoNotch_" & CStr(autoIndex)
    End If
End Function
```

- [x] **Step 2: Static verify**

Run:

```powershell
rg -n "ExportNotchId|AutoNotch_" tools/solidworks/TubeCADExportPayload.bas
```

Expected: helper and generated prefix are present.

---

### Task 5: Replace Name-Based Notch Scan With Auto Detection

**Files:**
- Modify: `tools/solidworks/TubeCADExportPayload.bas`

- [x] **Step 1: Replace `ReadTubeNotchesJson`**

Replace the full `ReadTubeNotchesJson` function with:

```vb
Private Function ReadTubeNotchesJson(ByVal model As Object) As String
    Dim json As String
    Dim feat As Object
    Dim autoIndex As Long
    Set feat = model.FirstFeature

    Do While Not feat Is Nothing
        mAutoDetectVisitedFeatures = mAutoDetectVisitedFeatures + 1

        If IsAutoNotchCandidate(feat) Then
            mAutoDetectCandidateFeatures = mAutoDetectCandidateFeatures + 1

            Dim notchId As String
            notchId = ExportNotchId(feat, autoIndex + 1)

            Dim featureJson As String
            featureJson = NotchFeatureJson(feat, notchId, Not IsTubeNotchFeature(feat))
            If Len(featureJson) > 0 Then
                If Len(json) > 0 Then json = json & "," & vbCrLf
                json = json & featureJson
                mAutoDetectExportedFeatures = mAutoDetectExportedFeatures + 1
                If Not IsTubeNotchFeature(feat) Then autoIndex = autoIndex + 1
            Else
                mAutoDetectSkippedFeatures = mAutoDetectSkippedFeatures + 1
            End If
        End If

        Set feat = feat.GetNextFeature
    Loop

    If Len(json) > 0 Then json = json & vbCrLf
    ReadTubeNotchesJson = json
End Function
```

- [x] **Step 2: Update `NotchFeatureJson` signature**

Change:

```vb
Private Function NotchFeatureJson(ByVal notchFeature As Object) As String
```

to:

```vb
Private Function NotchFeatureJson(ByVal notchFeature As Object, ByVal notchId As String, ByVal autoDetected As Boolean) As String
```

- [x] **Step 3: Update `NotchFeatureJson` body**

Inside `NotchFeatureJson`, replace id/source/extraction lines with:

```vb
    Dim typeName As String
    typeName = SafeFeatureTypeName(notchFeature)

    Dim json As String
    json = "    {" & vbCrLf
    json = json & "      ""id"": """ & JsonEscape(notchId) & """," & vbCrLf
    json = json & "      ""sourceFeature"": """ & JsonEscape(notchId) & """," & vbCrLf
    json = json & "      ""sourceSolidWorksFeature"": """ & JsonEscape(notchFeature.Name) & """," & vbCrLf
    json = json & "      ""sourceFeatureType"": """ & JsonEscape(typeName) & """," & vbCrLf
    json = json & "      ""autoDetected"": " & LCase$(CStr(autoDetected)) & "," & vbCrLf
    json = json & "      ""sourceSketch"": """ & JsonEscape(sketchFeature.Name) & """," & vbCrLf
    json = json & "      ""extraction"": ""autoFeatureCutBoundary""," & vbCrLf
```

Keep the existing `boundaryLoops` and `profileSegments` JSON after these lines.

- [x] **Step 4: Update boundary loop ID call**

Inside `NotchFeatureJson`, change:

```vb
json = json & ReadNotchBoundaryLoopsJson(notchFeature, "        ")
```

to:

```vb
json = json & ReadNotchBoundaryLoopsJson(notchFeature, notchId, "        ")
```

- [x] **Step 5: Update `ReadNotchBoundaryLoopsJson` signature**

Change:

```vb
Private Function ReadNotchBoundaryLoopsJson(ByVal notchFeature As Object, ByVal indent As String) As String
```

to:

```vb
Private Function ReadNotchBoundaryLoopsJson(ByVal notchFeature As Object, ByVal exportFeatureName As String, ByVal indent As String) As String
```

- [x] **Step 6: Update boundary loop append calls**

In `ReadNotchBoundaryLoopsJson`, replace both calls:

```vb
AppendBoundaryLoopJson json, notchFeature.Name, loopId, loopEdges, indent
AppendBoundaryLoopJson json, notchFeature.Name, loopId, faceEdges, indent
```

with:

```vb
AppendBoundaryLoopJson json, exportFeatureName, loopId, loopEdges, indent
AppendBoundaryLoopJson json, exportFeatureName, loopId, faceEdges, indent
```

- [x] **Step 7: Static verify**

Run:

```powershell
rg -n "NotchFeatureJson\\(|ReadNotchBoundaryLoopsJson\\(|sourceSolidWorksFeature|autoFeatureCutBoundary|IsTubeNotchFeature\\(feat\\)" tools/solidworks/TubeCADExportPayload.bas
```

Expected:

- `ReadTubeNotchesJson` calls `IsAutoNotchCandidate`.
- `IsTubeNotchFeature(feat)` is no longer the only gate in `ReadTubeNotchesJson`.
- JSON includes `sourceSolidWorksFeature`, `sourceFeatureType`, and `autoDetected`.

---

### Task 6: Handle Features Without Sketch Subfeatures

**Files:**
- Modify: `tools/solidworks/TubeCADExportPayload.bas`

- [x] **Step 1: Make sourceSketch/profileSegments optional**

In `NotchFeatureJson`, replace the current fatal sketch block:

```vb
    Dim sketchFeature As Object
    Set sketchFeature = FindFirstSketchSubFeature(notchFeature)
    If sketchFeature Is Nothing Then
        Err.Raise vbObjectError + 120, , "Tube notch feature '" & notchFeature.Name & "' has no sketch subfeature to export."
    End If
```

with:

```vb
    Dim sketchFeature As Object
    Set sketchFeature = FindFirstSketchSubFeature(notchFeature)
```

- [x] **Step 2: Emit nullable sketch fields**

Replace source sketch/profile segment output with conditional code:

```vb
    If sketchFeature Is Nothing Then
        json = json & "      ""sourceSketch"": null," & vbCrLf
    Else
        json = json & "      ""sourceSketch"": """ & JsonEscape(sketchFeature.Name) & """," & vbCrLf
    End If
```

For profile segments, replace:

```vb
    json = json & "      ""profileSegments"": [" & vbCrLf
    json = json & ReadSketchSegmentsJsonWithIndent(sketchFeature, "        ")
    json = json & "      ]" & vbCrLf
```

with:

```vb
    json = json & "      ""profileSegments"": ["
    If sketchFeature Is Nothing Then
        json = json & "]" & vbCrLf
    Else
        json = json & vbCrLf
        json = json & ReadSketchSegmentsJsonWithIndent(sketchFeature, "        ")
        json = json & "      ]" & vbCrLf
    End If
```

- [x] **Step 3: Static verify**

Run:

```powershell
rg -n "sourceSketch.*null|profileSegments|Err.Raise vbObjectError \\+ 120" tools/solidworks/TubeCADExportPayload.bas
```

Expected: nullable source sketch exists; old fatal sketch error is gone.

---

### Task 7: Update Docs For No-Rename Workflow

**Files:**
- Modify: `docs/solidworks-tube-payload/payload-schema.md`
- Modify: `docs/solidworks-tube-payload/README.md`
- Modify: `docs/PROJECT_STATUS.md`

- [x] **Step 1: Update payload schema convention**

In `payload-schema.md`, replace the authoring convention that says notch names are required with:

```markdown
- Notch/coping cut feature rename is optional in Phase 1 AutoDetect exporter.
  - If a feature is named `TubeNotch_*`, the macro preserves that id.
  - If a cut/notch feature is not renamed, the macro may export it as `AutoNotch_1`, `AutoNotch_2`, etc.
  - `sourceSolidWorksFeature` stores the original SolidWorks feature name for debugging.
```

- [x] **Step 2: Document new notch fields**

Add under notch schema notes:

```markdown
Optional macro diagnostics fields:

- `notches[].autoDetected`: true when the macro generated the `AutoNotch_*` id.
- `notches[].sourceSolidWorksFeature`: original SolidWorks feature name.
- `notches[].sourceFeatureType`: SolidWorks `Feature.GetTypeName2()` string when available.
- `autoDetectDiagnostics`: counts visited/candidate/exported/skipped features from the macro pass.
```

- [x] **Step 3: Update README workflow**

In `README.md`, add:

```markdown
Phase 1 AutoDetect workflow:

1. Keep `TubeCenterline` sketch.
2. Create cut/extrude notch and cope features normally.
3. Renaming cut features to `TubeNotch_*` is optional, not required.
4. Run `tools/solidworks/TubeCADExportPayload.bas`.
5. Check `tube_metadata.json.autoDetectDiagnostics.exportedFeatures`.
```

- [x] **Step 4: Update project status**

Add to `docs/PROJECT_STATUS.md` completed/in-progress section:

```markdown
- SolidWorks Phase 1 AutoDetect payload exporter planned/implemented: macro detects cut/notch features without requiring `TubeNotch_*` rename and preserves generated `AutoNotch_*` ids in metadata.
```

- [x] **Step 5: Static verify docs**

Run:

```powershell
rg -n "AutoDetect|AutoNotch|sourceSolidWorksFeature|autoDetectDiagnostics" docs/solidworks-tube-payload docs/PROJECT_STATUS.md
```

Expected: docs mention no-rename workflow and new metadata fields.

---

### Task 8: Manual SolidWorks Smoke Test

**Files:**
- Read/verify: `debug_output/tube_metadata.json`
- Read/verify: `debug_output/38.1.SLDPRT_straight.json`

- [ ] **Step 1: Ask user to test in SolidWorks**

Ask the user:

1. Open SolidWorks 2025 part.
2. Rename cut features back to normal names such as `Cut-Extrude1`, not `TubeNotch_*`.
3. Run `tools/solidworks/TubeCADExportPayload.bas`.
4. Export to `E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output`.
5. Confirm `tube_metadata.json` timestamp changed.

- [ ] **Step 2: Verify macro output**

Run:

```powershell
$m = Get-Content debug_output\tube_metadata.json -Raw | ConvertFrom-Json
$m.autoDetectDiagnostics
$m.notches | Select-Object id,sourceFeature,sourceSolidWorksFeature,sourceFeatureType,autoDetected,@{n='loops';e={@($_.boundaryLoops).Count}}
```

Expected:

- `autoDetectDiagnostics.exportedFeatures >= 1`
- notches use `AutoNotch_*` when features are not explicitly named
- each notch has boundary loops

- [ ] **Step 3: Verify TubeCAD straight export**

After importing/exporting in TubeCAD, run:

```powershell
$j = Get-Content debug_output\38.1.SLDPRT_straight.json -Raw | ConvertFrom-Json
$j.previewGeometryMode
$j.camSafeStep
$j.camSafeFaceCount
$j.notches | Select-Object id,sourceFeature,reconstructionMode,booleanCutSucceeded,@{n='sampled';e={$_.laserPath.sampledPointCount}},@{n='maxSeg';e={$_.laserPath.maxSegmentLengthMm}}
```

Expected:

- `previewGeometryMode = camSafeTrimmedCylinder`
- `camSafeStep = true`
- `camSafeFaceCount = 1`
- notches reconstruct successfully

---

## Fallback Policy

If auto-detect over-detects unrelated cut features:

1. Keep explicit `TubeNotch_*` rename as override.
2. Tighten `IsCutLikeFeature` and loop count filters.
3. Add diagnostics to identify skipped/exported feature names.

If auto-detect misses a notch:

1. Confirm feature exposes faces through `feat.GetFaces`.
2. Confirm feature type/name passes `IsCutLikeFeature`.
3. Temporarily rename to `TubeNotch_*` to unblock.
4. Add the observed SolidWorks feature type to `IsCutLikeFeature`.

---

## Self-Review

- Spec coverage: Covers no-rename macro detection, generated IDs, backward compatibility, diagnostics, docs, and manual SolidWorks verification.
- Placeholder scan: No TBD/TODO placeholders. Each task has exact files, snippets, commands, and expected output.
- Type consistency: Macro helper names are defined before use in later tasks.
- Scope: Phase 1 only upgrades the macro. Add-in/direct TubeCAD launch remains future Phase 2/3 work.

