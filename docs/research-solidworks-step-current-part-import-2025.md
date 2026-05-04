# Research: SolidWorks 2025 API Import STEP Preview Into Existing Part

Date: 2026-05-03

## Question

How should the TubeCAD SolidWorks add-in import the generated `straight.step` as preview geometry into the currently active source part, while preserving surface bodies and avoiding accidental corruption of the user's bent tube part?

## Scope

Compared methods:

- `IPartDoc.InsertImportedFeature`
- `ISldWorks.LoadFile4`
- `IPartDoc.InsertPart3`
- Open STEP in a temporary part, copy `IBody2`, then create body feature in the source part via `CreateFeatureFromBody3` / `CreateSurfaceFeatureFromBody`

Priority sources were official SolidWorks API Help and local SolidWorks 2025 interop signatures.

## Sources

Official SolidWorks API Help:

- `LoadFile4 Method (ISldWorks)` 2025 / 2020 API Help  
  https://help.solidworks.com/2025/english/api/sldworksapi/SOLIDWORKS.Interop.sldworks~SOLIDWORKS.Interop.sldworks.ISldWorks~LoadFile4.html  
  https://help.solidworks.com/2020/English/api/sldworksapi/SolidWorks.Interop.sldworks~SolidWorks.Interop.sldworks.ISldWorks~LoadFile4.html
- `Import STEP File Example (C#)` 2023 API Help  
  https://help.solidworks.com/2023/english/api/sldworksapi/import_step_file_example_csharp.htm
- `Import STEP File Example (VBA)` 2021 API Help  
  https://help.solidworks.com/2021/english/api/sldworksapi/import_step_file_example_vb.htm
- `IPartDoc Interface Methods` 2021/2022 API Help  
  https://help.solidworks.com/2021/english/api/sldworksapi/solidworks.interop.sldworks~solidworks.interop.sldworks.ipartdoc_methods.html  
  https://help.solidworks.com/2022/english/api/sldworksapi/HelpViewerDS.aspx?lang=english&path=sldworksapi%2FSolidWorks.Interop.sldworks~SolidWorks.Interop.sldworks.IPartDoc_members.html&prod=api&version=2022
- `CreateFeatureFromBody3 Method (IPartDoc)` 2024 API Help  
  https://help.solidworks.com/2024/english/api/sldworksapi/SOLIDWORKS.Interop.sldworks~SOLIDWORKS.Interop.sldworks.IPartDoc~CreateFeatureFromBody3.html
- `CreateSurfaceFeatureFromBody Method (IPartDoc)` 2023 API Help  
  https://help.solidworks.com/2023/English/api/sldworksapi/SolidWorks.Interop.sldworks~SolidWorks.Interop.sldworks.IPartDoc~CreateSurfaceFeatureFromBody.html
- `InsertPart2 Method (IPartDoc)` 2022 API Help, which states it is superseded by `InsertPart3` and inserts a part at the origin  
  https://help.solidworks.com/2022/English/api/sldworksapi/SOLIDWORKS.Interop.sldworks~SOLIDWORKS.Interop.sldworks.IPartDoc~InsertPart2.html

Local SolidWorks 2025 interop verification:

- `IPartDoc.InsertImportedFeature(string FileName, ref int Errors)`
- `IPartDoc.InsertPart3(string FileName, int Options, string ConfigurationName)`
- `IPartDoc.CreateFeatureFromBody3(object Body, bool MakeRefSurface, int Options)`
- `IPartDoc.CreateSurfaceFeatureFromBody(object Body, int Options)`
- `IBody2.Copy()` / `IBody2.Copy2(bool PreserveFaceIDs)` / `IBody2.ApplyTransform(MathTransform)`
- `swInsertPartOptions_e` includes `swInsertPartImportSolids`, `swInsertPartImportSurfaces`, `swInsertPartBreakLink`, `swInsertPartDontZoomAll`, etc.

## Findings

### 1. `LoadFile4` is correct for opening/importing foreign files into a new SolidWorks document, not the best API for same-part preview

Official `LoadFile4` docs describe loading third-party CAD files into a new SolidWorks document. The same docs explicitly state that to import a third-party native CAD file into an existing SolidWorks part, use `IPartDoc.InsertImportedFeature`; for assemblies, use `IAssemblyDoc.InsertImportedComponent`.

The official STEP import examples use:

```vb
Set swImportStepData = swApp.GetImportFileData(stepFileName)
Set swPart = swApp.LoadFile4(stepFileName, "r", swImportStepData, errors)
errors = swPart.ImportDiagnosis(True, False, True, 0)
```

This matches what worked for Phase 1 after creating a new part/importing the STEP there. It is not the preferred same-document insertion method.

**Implication:** keep `LoadFile4` for Phase 1/new-part preview. Do not use it as the primary Phase 2 current-part insertion method.

### 2. `InsertImportedFeature` is the official first method to try for existing active part import

`IPartDoc` member docs list `InsertImportedFeature` as inserting a third-party native CAD file into a part. `LoadFile4` remarks say existing part import should use `IPartDoc.InsertImportedFeature`.

Local SolidWorks 2025 signature:

```csharp
object InsertImportedFeature(string FileName, ref int Errors)
```

Likely Phase 2 first implementation:

```csharp
PartDoc part = sourceDoc as PartDoc;
int errors = 0;
object featureObj = part.InsertImportedFeature(stepPath, ref errors);
Feature feature = featureObj as Feature;
if (feature != null) feature.Name = "TubeCAD_StraightPreview";
```

**Unknown that must be manually verified:** whether SolidWorks accepts our AP214 surface-model STEP with one `SHELL_BASED_SURFACE_MODEL`/one `ADVANCED_FACE` into an already active part. It probably should, but our STEP is CAM-safe surface geometry, not a watertight solid.

### 3. `InsertPart3` is for inserting existing SolidWorks part files/configurations, not raw STEP

Official `InsertPart2` docs say it inserts the specified part at the origin and is superseded by `InsertPart3`; local signature takes `FileName`, `Options`, and `ConfigurationName`. Options include importing solids/surfaces and breaking link.

This is useful only if we first convert `straight.step` into a temporary `.SLDPRT`, then call:

```csharp
part.InsertPart3(tempStraightPartPath,
    (int)swInsertPartOptions_e.swInsertPartImportSurfaces |
    (int)swInsertPartOptions_e.swInsertPartBreakLink |
    (int)swInsertPartOptions_e.swInsertPartDontZoomAll,
    "");
```

**Implication:** `InsertPart3` is a good fallback for same-document preview if direct `InsertImportedFeature(step)` fails. It requires creating/saving a temporary `straight_preview.sldprt` first.

### 4. Body-copy + `CreateFeatureFromBody3` / `CreateSurfaceFeatureFromBody` is the most controllable fallback, but higher complexity

Official docs for `CreateFeatureFromBody3` say it creates a new imported feature from a temporary body and is not limited to knitting results. The docs also warn that if it fails for sheet/surface bodies or multiple-shell bodies, use `CreateSurfaceFeatureFromBody`.

Local Body2 APIs support:

```csharp
Body2 copy = sourceBody.Copy2(true) as Body2;
copy.ApplyTransform(transform);
Feature f = part.CreateFeatureFromBody3(copy, true, options) as Feature;
// or for sheet/surface body:
object surfaceFeatures = part.CreateSurfaceFeatureFromBody(copy, options);
```

This route gives control over:

- copying only sheet bodies from the temp imported STEP part
- applying an offset transform before insertion
- naming generated feature/body
- avoiding source document import side effects until the final feature creation call

**Implication:** best fallback if direct `InsertImportedFeature` does not preserve the surface body or cannot offset/naming cleanly. But it requires more code and manual body-count validation.

### 5. Copy/paste through selection is least recommended

A selection-based `EditCopy`/`EditPaste` workflow is fragile in an add-in:

- depends on UI selection state
- can be disrupted by active document/window focus
- harder to make deterministic and testable
- less clear error reporting

**Implication:** avoid as primary method. Use API body-copy/feature creation instead.

## Recommended Phase 2 Method

### Phase 2A-safe implementation path

Do this in two manual smoke increments:

#### Increment A: Direct current-part import using `InsertImportedFeature`

1. Store source document title/path.
2. Confirm user warning because this modifies the current part.
3. Activate source document.
4. Record body/feature counts before insertion.
5. Call `IPartDoc.InsertImportedFeature(straight.step, ref errors)`.
6. If feature is returned:
   - name feature `TubeCAD_StraightPreview`
   - rebuild
   - record body/feature counts after insertion
   - log errors/counts
7. If it fails:
   - do not keep trying UI copy/paste
   - report failure and advise fallback B.

This is the most official same-part import method.

#### Increment B: Temp `.SLDPRT` fallback + `InsertPart3`

If `InsertImportedFeature` fails or imports badly:

1. Reuse Phase 1 new-part import to open `straight.step`.
2. Save that imported part as `<output>\worker\straight_preview.sldprt`.
3. Reactivate source document.
4. Call `InsertPart3(straight_preview.sldprt, swInsertPartImportSurfaces | swInsertPartImportSolids | swInsertPartBreakLink | swInsertPartDontZoomAll, "")`.
5. Name inserted part feature `TubeCAD_StraightPreview`.

This uses official part-insertion APIs and avoids directly inserting a foreign file into the current part.

#### Increment C: Body-copy fallback only if A/B fail or cannot offset

1. Open/import STEP into a temp new part.
2. Collect sheet bodies first (`swSheetBody`), then solid bodies (`swSolidBody`) if needed.
3. Copy each body with `Body2.Copy2(true)`.
4. Apply offset transform using `MathUtility.CreateTransform`.
5. In the source part, create features using `CreateSurfaceFeatureFromBody` for sheet bodies and `CreateFeatureFromBody3` for solids.
6. Name features/bodies.

Use this if we need deterministic body offset or if `InsertPart3` does not preserve our single-face surface body well.

## Offset Strategy

Do not offset by default in Increment A unless the API provides a clean transform hook. Direct imported features usually land at the STEP coordinates.

For body-copy fallback, offset is straightforward:

- Get source part bounding box with `ModelDoc2.GetPartBox(true)` or bodies' boxes.
- Offset preview along +Y or +Z by `sourceSpan + 2 * tubeDiameter`.
- Apply `IBody2.ApplyTransform` before `CreateSurfaceFeatureFromBody` / `CreateFeatureFromBody3`.

## Update/Delete Previous Preview

Do not delete anything in the first implementation.

Safer sequence:

1. Name new imported preview feature with timestamp suffix:
   `TubeCAD_StraightPreview_yyyyMMdd_HHmmss`
2. Later add a separate explicit button/action:
   `Remove TubeCAD previews`
3. Only delete features with name prefix `TubeCAD_StraightPreview_` after user confirmation.

This avoids accidentally deleting user geometry.

## Dirty State / Undo

Any same-document preview modifies the SolidWorks part. It cannot be the default.

Controls:

- Keep `Open as new part` as default.
- Same-document import requires radio selection and warning confirmation.
- Dialog must state: "This modifies the current SolidWorks document.".
- If import fails, leave export output intact and show warning only.
- Log before/after body counts and feature name.

## Recommendation

For Phase 2 implementation, update the plan before coding:

1. Replace current safe draft with a direct `InsertImportedFeature` smoke path.
2. Keep it opt-in with confirmation.
3. Add before/after body counts and feature name logging.
4. If direct import fails on the real payload, implement fallback B: temp `.SLDPRT` + `InsertPart3`.
5. Defer body-copy/offset until after A/B manual verification.

This gives the highest chance of using the official SolidWorks path while minimizing source-part corruption risk.
