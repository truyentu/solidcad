# Research: Move Imported STEP Surface Body In Current SOLIDWORKS Part

Date: 2026-05-03

Context: TubeCAD SolidWorks 2025 add-in imports `straight.step` into the active bent-tube part via `IPartDoc.InsertImportedFeature`. The imported preview works but overlaps the source body. Goal: offset the imported sheet/surface preview safely, name it, log diagnostics, and avoid source-part corruption.

## Decision

Use `IFeatureManager.InsertMoveCopyBody2` as the primary method immediately after `InsertImportedFeature`.

Why:
- Official API says `InsertMoveCopyBody2` moves/copies selected solid bodies or surfaces.
- Current test imported one sheet body (`sheets 0->1`), and Move/Copy explicitly supports body or surface selection.
- It creates an editable SOLIDWORKS feature, so the preview can be named, suppressed, deleted, or inspected in the feature tree.
- It matches the normal UI command: Insert > Features > Move/Copy.

Fallback only if Move/Copy fails: `IBody2.Copy2(true)` -> `IBody2.ApplyTransform(MathTransform)` -> `IPartDoc.CreateSurfaceFeatureFromBody(...)` for sheet bodies. This is less transparent than a Move/Copy feature but can create a transformed surface feature from a temporary body.

## Primary API

Local SolidWorks 2025 interop signature:

```csharp
Feature InsertMoveCopyBody2(
    double TransX, double TransY, double TransZ, double TransDist,
    double RotPointX, double RotPointY, double RotPointZ,
    double RotAngleX, double RotAngleY, double RotAngleZ,
    bool BCopy, int NumCopies);
```

Official notes:
- Select the body/surface with selection mark `1`.
- Translation and rotation should not be mixed in one feature. For this workflow use translation only and all rotation values `0`.
- Return value is an `IFeature`.

Recommended call:

```csharp
model.ClearSelection2(true);
var selectData = selectionMgr.CreateSelectData();
selectData.Mark = 1;
var ok = importedBody.Select2(false, selectData);

var moveFeature = model.FeatureManager.InsertMoveCopyBody2(
    dx, dy, dz,
    0.0,
    0.0, 0.0, 0.0,
    0.0, 0.0, 0.0,
    false,
    1);
```

Use `BCopy=false` because the imported STEP body already is the preview. `BCopy=true` would leave the original overlapping body unless additional cleanup is added.

## Units

SolidWorks API length values are meters and angles are radians unless an API says otherwise.

Implementation implication:
- `dx/dy/dz` are meters.
- Config/UI margin can be millimeters, but convert to meters internally.
- Example: `250 mm = 0.25`.

## Selecting The Imported Body

Use direct `Body2` pointer selection, not `SelectByID2` by name or coordinates.

Recommended flow:
1. Snapshot bodies before import with `IPartDoc.GetBodies2(swAllBodies, false)`.
2. Run `InsertImportedFeature(stepPath, out errors)`.
3. Snapshot bodies after import.
4. Identify newly added bodies by comparing before/after body pointers where possible.
5. Prefer newly added sheet/surface bodies because TubeCAD straight preview is a surface-body STEP.
6. Select the new body with `Body2.Select2(false, selectData)` and `selectData.Mark = 1`.

Important:
- `GetBodies2` returns solid and sheet bodies; order may vary, so do not assume the last body is the imported preview without validation/logging.
- `swBodyType_e.swAllBodies = -1`, `swSolidBody = 0`, `swSheetBody = 1`.

## Offset Direction And Bounding Boxes

Use bounding boxes for visual layout only, not precision CAM validation.

Official `IBody2.GetBodyBox()` returns:

```text
[xmin, ymin, zmin, xmax, ymax, zmax]
```

SolidWorks warns this box is approximate and may vary after rebuild, so it is safe for display clearance but not for exact geometry decisions.

Recommended initial offset:
- Default axis: `+Y`.
- Compute source bbox from original bodies before import.
- Compute preview bbox from imported body/bodies.
- `dy = sourceYMax - previewYMin + margin`.
- Default margin: `max(0.05 m, configured margin)`, with config default `250 mm`.

Log:
- source bbox;
- preview bbox before move;
- selected body names/types;
- computed offset vector;
- move feature name/result.

## Naming

After import:
- Imported feature: `TubeCAD_StraightPreview_Import_<timestamp>`.
- Imported body: `TubeCAD_StraightPreview_Body_<timestamp>` if `IBody2.Name` setter succeeds.
- Move feature: `TubeCAD_StraightPreview_Offset_<timestamp>`.

This keeps manual cleanup and debugging easy.

## Fallback: Copy/Transform/Create Surface Feature

Use only if `InsertMoveCopyBody2` returns null or selection fails.

Flow:
1. `var temp = (Body2)importedBody.Copy2(true);`
2. Build translation transform with `IMathUtility.CreateTransform(double[16])`.
3. Translation vector goes in matrix indices `9, 10, 11`; scale index `12 = 1`.
4. `temp.ApplyTransform(transform)`.
5. For sheet bodies, use `IPartDoc.CreateSurfaceFeatureFromBody(temp, options)`.
6. For solid fallback, use `CreateFeatureFromBody3(temp, true, options)`, but official docs warn sheet/multiple-shell failures should route to `CreateSurfaceFeatureFromBody`.

Translation matrix:

```csharp
var matrix = new double[]
{
    1, 0, 0,
    0, 1, 0,
    0, 0, 1,
    dx, dy, dz,
    1,
    0, 0, 0
};
var transform = (MathTransform)mathUtility.CreateTransform(matrix);
```

## Main Risk

Largest risk: selecting and moving the user's original bent-tube body instead of the newly imported preview.

Mitigation:
- Snapshot before/after import and only operate on newly added bodies.
- Prefer direct `Body2.Select2` pointer selection.
- Require at least one newly added body; if none found, skip move and log warning.
- Name all TubeCAD-generated features/bodies.
- Keep same-document import opt-in, not default.
- Warn user: current part is modified; do not save unless preview should be kept.

## Implementation Recommendation

1. Keep default UX as `Open as new part`.
2. For optional same-part preview:
   - import STEP into current part;
   - find newly added sheet body/bodies;
   - compute preview offset from bbox;
   - run `InsertMoveCopyBody2` with selection mark `1`;
   - zoom-to-fit;
   - log all diagnostics.
3. Add config:
   - `previewImportOffsetAxis=Y`
   - `previewImportOffsetMarginMm=250`
   - `previewImportMoveMethod=MoveCopyBody2`
4. Add fallback `Copy2 + ApplyTransform + CreateSurfaceFeatureFromBody`, but activate it only if Move/Copy fails.

## Sources

Official SolidWorks docs:
- Units: https://help.solidworks.com/2025/english/api/sldworksapiprogguide/Overview/Units.htm
- `IFeatureManager.InsertMoveCopyBody2`: https://help.solidworks.com/2020/English/api/sldworksapi/SOLIDWORKS.Interop.sldworks~SOLIDWORKS.Interop.sldworks.IFeatureManager~InsertMoveCopyBody2.html
- Move Bodies C# example: https://help.solidworks.com/2023/English/api/sldworksapi/Move_Bodies_Example_CSharp.htm
- Set Bodies for Move/Copy C# example: https://help.solidworks.com/2022/English/api/sldworksapi/Set_Bodies_for_Move_Copy_Example_CSharp.htm
- `IBody2.Select2`: https://help.solidworks.com/2025/english/api/sldworksapi/SOLIDWORKS.Interop.sldworks~SOLIDWORKS.Interop.sldworks.IBody2~Select2.html
- `ISelectionMgr.CreateSelectData`: https://help.solidworks.com/2023/English/api/sldworksapi/SOLIDWORKS.Interop.sldworks~SOLIDWORKS.Interop.sldworks.ISelectionMgr~CreateSelectData.html
- `ISelectData.Mark`: https://help.solidworks.com/2026/english/api/sldworksapi/SolidWorks.Interop.sldworks~SolidWorks.Interop.sldworks.ISelectData~Mark.html
- `IPartDoc.GetBodies2`: https://help.solidworks.com/2025/english/api/sldworksapi/SolidWorks.interop.sldworks~SolidWorks.interop.sldworks.IPartDoc~GetBodies2.html
- `swBodyType_e`: https://help.solidworks.com/2025/English/api/swconst/SolidWorks.Interop.swconst~SolidWorks.Interop.swconst.swBodyType_e.html
- `IBody2.GetBodyBox`: https://help.solidworks.com/2023/english/api/sldworksapi/SOLIDWORKS.Interop.sldworks~SOLIDWORKS.Interop.sldworks.IBody2~GetBodyBox.html
- `IBody2.Copy2`: https://help.solidworks.com/2020/English/api/sldworksapi/SolidWorks.Interop.sldworks~SolidWorks.Interop.sldworks.IBody2~Copy2.html
- `IBody2.ApplyTransform`: https://help.solidworks.com/2016/english/api/sldworksapi/solidworks.interop.sldworks~solidworks.interop.sldworks.ibody2~applytransform.html
- `IMathUtility.CreateTransform`: https://help.solidworks.com/2022/english/api/sldworksapi/solidworks.interop.sldworks~solidworks.interop.sldworks.imathutility~createtransform.html
- `IPartDoc.CreateSurfaceFeatureFromBody`: https://help.solidworks.com/2023/English/api/sldworksapi/SolidWorks.Interop.sldworks~SolidWorks.Interop.sldworks.IPartDoc~CreateSurfaceFeatureFromBody.html
- `IPartDoc.CreateFeatureFromBody3`: https://help.solidworks.com/2024/english/api/sldworksapi/SOLIDWORKS.Interop.sldworks~SOLIDWORKS.Interop.sldworks.IPartDoc~CreateFeatureFromBody3.html

Supplemental:
- CodeStack selection marks/direct selection: https://www.codestack.net/solidworks-api/document/selection/
- CodeStack transform matrix order: https://www.codestack.net/solidworks-api/geometry/transformation/
