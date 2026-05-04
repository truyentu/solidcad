# Cutter-Contour OD Section Slot Notch Fix Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. For this project, the user prefers **Inline Execution** and no subagents unless explicitly re-approved.

**Goal:** Fix SolidWorks slot/polygon/spline cut-extrude notch conversion by deriving the laser path from the cut-extrude cutter contour intersected with the tube OD surface, instead of unreliable SolidWorks body loops.

**Architecture:** The SolidWorks add-in exports cut-extrude cutter intent (`cutExtrude` + `cutterContours`) as payload metadata. TubeCAD reconstructs the cutter volume in OCCT, sections it against the analytic tube OD cylinder/centerline material surface, and uses the resulting OD section loop as the primary laser path. Existing `odBoundaryLoops` and `boundaryLoops` remain diagnostic/fallback only, and bad imported OD loops must not poison CAM-safe export.

**Tech Stack:** SolidWorks 2025 COM API C# add-in (`IExtrudeFeatureData2`, `ISketchContour`, `ISketchSegment`, `IMathTransform`), TubeCAD C++/Qt payload reader/converter, OCCT (`BRepPrimAPI_MakePrism`, `BRepAlgoAPI_Section`, `TopoDS_Wire`, `Geom_CylindricalSurface`), existing Release test binaries and `tubecad_worker.exe`.

---

## Current Evidence And Problem Statement

Latest failing run: `debug_output\solidworks_addin\20260503_175034`.

- `camSafeStep=false`, `camSafeFaceCount=0`, `camSafeCylindricalSurfaceCount=0`.
- `straight.step=1,913,885 bytes`; not the old 21 MB faceted explosion, but still not CAM-safe analytic.
- `GetAffectedFaces()` diagnostics still report `affectedOdInnerLoopCount=0` for all notches.
- Slot notch `AutoNotch_4` uses `AutoNotch_4_loop_4__legacy`; this is a generated/cut-face loop, not the true tube OD contact curve, so the slot shape is wrong.
- Body-loop scan remains ambiguous because the same final-body OD loop can match several features.

**Decision:** Stop trying to infer the slot contact loop from SolidWorks final body loops. Export the actual cut-extrude contour and compute `tube OD surface ∩ cutter volume` in TubeCAD.

**Latest diagnostic update, 2026-05-03 18:36 run:** `debug_output\solidworks_addin\20260503_183626` still exports `cutExtrude.available=false` for all four detected notches because `AccessSelections` failed with `ArgumentException: Could not convert argument 0 for call to AccessSelections.` The add-in export code was updated to cast the feature definition to `IExtrudeFeatureData2` and call typed `IAccessSelections(ModelDoc2, null)`, then rebuilt into `ReleaseCutterIntent1` and `ReleaseCutterIntent2`. Manual SolidWorks re-smoke is still required.

**Latest diagnostic update, 2026-05-03 18:46 run:** `debug_output\solidworks_addin\20260503_184636` no longer shows the COM argument conversion exception, so the typed API change loaded. However, `IExtrudeFeatureData2.Contours` still returned no contours for all four notches and `accessSelectionsOk=false`; the add-in fell back to legacy/body loops and worker remained `camSafeStep=false`. Add-in was updated again to export a `cutExtrude` contour from the source sketch subfeature when SolidWorks selected contours are unavailable, skipping construction geometry so slot centerlines do not poison the contour. Rebuilt into `ReleaseCutterIntent1`; manual SolidWorks re-smoke is required.

---

## Files And Responsibilities

### SolidWorks Add-in

- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/PayloadExportService.cs`
  - Add `cutExtrude` JSON block per notch when the source feature has `IExtrudeFeatureData2`.
  - Export selected sketch contours and segment geometry in model coordinates.
  - Export cut direction/depth/end condition diagnostics.
  - Preserve existing `boundaryLoops`, `odBoundaryLoops`, and diagnostics.

### TubeCAD Payload Import

- Modify: `src/core/import/solidworks/SolidWorksTubePayload.h`
  - Add payload structs for cutter contour segments and cut extrude metadata.
- Modify: `src/core/import/solidworks/SolidWorksTubePayloadReader.cpp`
  - Parse optional `notches[].cutExtrude`.
- Modify: `src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp`
  - Store cutter contour metadata on `TubeMember` or a new notch intent container.
- Modify: `src/core/occt/RollCageProject.h`
  - Add minimal external cut intent structs next to `TubeNotchBoundaryLoop`.

### TubeCAD OD Section Reconstruction

- Create: `src/core/export/CutterContourSectionBuilder.h`
- Create: `src/core/export/CutterContourSectionBuilder.cpp`
  - Build OCCT contour wire/face from cutter contour segments.
  - Sweep into a cutter prism.
  - Section against straight tube OD cylinder/material surface.
  - Return `MaterialNotchLoop` / `OuterSurfaceLaserPathStats`-ready points.
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
  - Prefer computed cutter-section loop for features with valid cut intent.
  - Use imported `odBoundaryLoops` only when no cut intent exists.
  - Use legacy fallback only when both cut intent and OD loops fail.

### Tests And Docs

- Modify: `tests/Unit/test_solidworks_tube_payload.cpp`
  - Reader/converter tests for `cutExtrude` payload.
- Modify: `tests/Unit/test_straight_notched_export.cpp`
  - Synthetic slot contour -> cutter section -> CAM-safe closed side-hole regression.
- Modify: `tests/CMakeLists.txt`
  - Add new `CutterContourSectionBuilder.cpp` to test target(s).
- Modify: `docs/solidworks-tube-payload/payload-schema.md`
  - Document `cutExtrude` and priority order.
- Modify: `docs/PROJECT_STATUS.md`
  - Track tasks and manual SolidWorks smoke matrix.

---

## Payload Schema Additions

Each notch may include this optional block:

```json
"cutExtrude": {
  "sourceFeatureType": "ICE",
  "sourceSolidWorksFeature": "Cut-Extrude3",
  "available": true,
  "depthMm": 100.0,
  "direction": [0.0, 0.0, -1.0],
  "endCondition": "throughAll-or-depth-diagnostic",
  "contours": [
    {
      "id": "AutoNotch_4_contour_1",
      "closed": true,
      "sourceSketch": "Sketch17",
      "segments": [
        {"type":"line", "p1":[0,0,0], "p2":[10,0,0]},
        {"type":"arc", "p1":[10,0,0], "p2":[15,5,0], "p3":[10,10,0], "center":[10,5,0], "normal":[0,0,1], "radiusMm":5.0},
        {"type":"splinePolyline", "points":[[10,10,0],[5,10,0],[0,10,0]]}
      ]
    }
  ],
  "diagnostics": {
    "accessSelectionsOk": true,
    "contourCount": 1,
    "exportedContourCount": 1,
    "warning": ""
  }
}
```

Priority in TubeCAD:

1. Valid `cutExtrude` section loop.
2. Valid `odBoundaryLoops` with clean material mapping.
3. Legacy `boundaryLoops` fallback.
4. Skip notch with explicit warning; never let a bad loop force global faceted fallback.

---

## Task 1: Payload Types And Reader Tests For `cutExtrude`

**Files:**
- Modify: `src/core/import/solidworks/SolidWorksTubePayload.h`
- Modify: `src/core/import/solidworks/SolidWorksTubePayloadReader.cpp`
- Test: `tests/Unit/test_solidworks_tube_payload.cpp`

- [ ] **Step 1: Add payload structs**

In `SolidWorksTubePayload.h`, add segment/contour/feature structs:

```cpp
enum class PayloadCutterSegmentType { Line, Arc, SplinePolyline };

struct PayloadCutterSegment {
    PayloadCutterSegmentType type = PayloadCutterSegmentType::Line;
    gp_Pnt p1;
    gp_Pnt p2;
    gp_Pnt p3;
    gp_Pnt center;
    gp_Dir normal{0, 0, 1};
    double radiusMm = 0.0;
    std::vector<gp_Pnt> points;
};

struct PayloadCutterContour {
    QString id;
    QString sourceSketch;
    bool closed = false;
    std::vector<PayloadCutterSegment> segments;
};

struct PayloadCutExtrude {
    bool available = false;
    QString sourceFeatureType;
    QString sourceSolidWorksFeature;
    QString endCondition;
    double depthMm = 0.0;
    gp_Dir direction{0, 0, 1};
    QString warning;
    std::vector<PayloadCutterContour> contours;
};
```

Add to `PayloadNotch`:

```cpp
PayloadCutExtrude cutExtrude;
```

- [ ] **Step 2: Write failing reader test**

In `tests/Unit/test_solidworks_tube_payload.cpp`, add `testReadsCutExtrudeCutterContour()` with a minimal payload containing one closed contour: two lines and two arcs forming a slot. Assert:

```cpp
EXPECT_TRUE(payload->notches[0].cutExtrude.available);
EXPECT_EQ(payload->notches[0].cutExtrude.contours.size(), size_t(1));
EXPECT_TRUE(payload->notches[0].cutExtrude.contours[0].closed);
EXPECT_EQ(payload->notches[0].cutExtrude.contours[0].segments.size(), size_t(4));
EXPECT_EQ(payload->notches[0].cutExtrude.contours[0].segments[1].type, PayloadCutterSegmentType::Arc);
```

Add it to `main()` after existing `odBoundaryLoops` reader tests.

- [ ] **Step 3: Run failing test**

Run:

```powershell
& .\build\bin\Release\test_solidworks_tube_payload.exe
```

Expected: fail/compile error because `cutExtrude` structs are not parsed yet.

- [ ] **Step 4: Parse `cutExtrude` JSON**

In `SolidWorksTubePayloadReader.cpp`:

- Add `readCutterSegment()` handling `line`, `arc`, and `splinePolyline`.
- Add `readCutterContour()` requiring non-empty id and at least one segment.
- Parse `notchObject.value("cutExtrude").toObject()` only when present.
- Set `available=false` when object is missing or `available` is false.

Validation rules:

```cpp
line: p1 and p2 required
arc: p1, p2, p3, center, normal, radiusMm > 0 required
splinePolyline: points.size() >= 2 required
contour: segments.size() >= 1 and id non-empty
direction: valid gp_Dir or default [0,0,1] with warning
```

- [ ] **Step 5: Verify reader test passes**

Run:

```powershell
& .\build\bin\Release\test_solidworks_tube_payload.exe
```

Expected: `SolidWorks tube payload tests passed`.

---

## Task 2: Store Cut Intent On TubeMember

**Files:**
- Modify: `src/core/occt/RollCageProject.h`
- Modify: `src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp`
- Test: `tests/Unit/test_solidworks_tube_payload.cpp`

- [ ] **Step 1: Add runtime cut intent structs**

In `RollCageProject.h`, add:

```cpp
struct TubeCutterSegment {
    QString type;
    gp_Pnt p1;
    gp_Pnt p2;
    gp_Pnt p3;
    gp_Pnt center;
    gp_Dir normal{0, 0, 1};
    double radiusMm = 0.0;
    std::vector<gp_Pnt> points;
};

struct TubeCutterContour {
    QString id;
    QString sourceSketch;
    bool closed = false;
    std::vector<TubeCutterSegment> segments;
};

struct TubeCutExtrudeIntent {
    QString notchId;
    QString sourceFeature;
    QString sourceSolidWorksFeature;
    QString endCondition;
    double depthMm = 0.0;
    gp_Dir direction{0, 0, 1};
    QString warning;
    std::vector<TubeCutterContour> contours;
};
```

Add to `TubeMember`:

```cpp
std::vector<TubeCutExtrudeIntent> explicitCutExtrudes;
```

- [ ] **Step 2: Add converter test**

In `test_solidworks_tube_payload.cpp`, create `testConvertsCutExtrudeIntentToTubeMember()` that builds a `SolidWorksTubePayload` in memory with one `PayloadCutExtrude` and asserts:

```cpp
EXPECT_EQ(tube->explicitCutExtrudes.size(), size_t(1));
EXPECT_EQ(tube->explicitCutExtrudes[0].sourceFeature, QStringLiteral("AutoNotch_slot"));
EXPECT_EQ(tube->explicitCutExtrudes[0].contours.size(), size_t(1));
EXPECT_EQ(tube->explicitCutExtrudes[0].contours[0].segments.size(), size_t(4));
```

- [ ] **Step 3: Convert payload cut intent**

In `SolidWorksTubePayloadConverter.cpp`, when `payloadNotch.cutExtrude.available` and `contours` not empty:

```cpp
TubeCutExtrudeIntent intent;
intent.notchId = payloadNotch.id;
intent.sourceFeature = payloadNotch.sourceFeature.isEmpty() ? payloadNotch.id : payloadNotch.sourceFeature;
intent.sourceSolidWorksFeature = payloadNotch.cutExtrude.sourceSolidWorksFeature;
intent.endCondition = payloadNotch.cutExtrude.endCondition;
intent.depthMm = payloadNotch.cutExtrude.depthMm;
intent.direction = payloadNotch.cutExtrude.direction;
intent.warning = payloadNotch.cutExtrude.warning;
// copy contours and segments
```

Push to `tube.explicitCutExtrudes`.

- [ ] **Step 4: Verify converter tests**

Run:

```powershell
& .\build\bin\Release\test_solidworks_tube_payload.exe
```

Expected: pass.

---

## Task 3: SolidWorks Add-in Export Cut-Extrude Contours

**Files:**
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/PayloadExportService.cs`

- [ ] **Step 1: Add `cutExtrude` field to notch JSON**

In `NotchFeatureJson(...)`, before `profileDiagnostics`, write:

```csharp
json.AppendLine("      \"cutExtrude\": {");
json.Append(ReadCutExtrudeJson(notchFeature, notchId, "        "));
json.AppendLine("      },");
```

- [ ] **Step 2: Add safe `ReadCutExtrudeJson` wrapper**

Implement:

```csharp
private string ReadCutExtrudeJson(dynamic notchFeature, string notchId, string indent)
```

Behavior:

- Call `notchFeature.GetDefinition()`.
- If definition is null, return JSON with `available=false` and warning.
- Cast to `IExtrudeFeatureData2` and call `definition.IAccessSelections(modelDoc2, null)`.
- In `finally`, call `definition.ReleaseSelectionAccess()` when access was granted.
- Read contour count and contours if available.
- Never throw out of notch export; return warning JSON instead.

- [ ] **Step 3: Export contours from `IExtrudeFeatureData2`**

Inside `ReadCutExtrudeJson`, attempt these in order:

```csharp
object[] contours = ToObjectArray(definition.Contours);
if (contours.Length == 0) contours = ToObjectArray(definition.IGetContours(definition.GetContoursCount()));
```

For each contour:

- Export `id = notchId + "_contour_" + index`.
- Export `closed` using best available contour property; if no property exists, infer by first/last transformed points within tolerance.
- Export sketch segments with `contour.GetSketchSegments()` or `contour.IGetSketchSegments(contour.GetSketchSegmentsCount())`.

If contours are unavailable, return `available=false` with warning:

```json
"warning":"ExtrudeFeatureData2 contours unavailable; falling back to legacy loops."
```

- [ ] **Step 4: Transform sketch segment points into model coordinates**

Add helpers:

```csharp
private object ModelPointFromSketchPoint(dynamic sketchFeature, dynamic sketchPoint)
private string ModelPointJsonFromSketchPoint(dynamic sketchFeature, dynamic sketchPoint)
```

Use `sketch.GetModelToSketchTransform().Inverse()` or equivalent `ModelToSketchTransform.Inverse()` to map sketch coordinates to model coordinates. If transform fails, use existing `SketchPointJson` and add diagnostic warning.

- [ ] **Step 5: Reuse segment exporters with model coordinates**

Add model-space versions of:

- line segment JSON
- arc segment JSON
- spline polyline JSON

Segment type output must match Task 1 schema.

- [ ] **Step 6: Build add-in**

Run:

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" `
  tools\solidworks-addin\TubeCAD.SolidWorksAddin\TubeCAD.SolidWorksAddin.csproj `
  /p:Configuration=Release `
  /p:Platform=AnyCPU `
  /p:RegisterForComInterop=false `
  /p:OutputPath=bin\ReleaseCutterIntent1\ `
  /v:minimal
```

Expected: `TubeCAD.SolidWorksAddin.dll` built. Current verified build path: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/bin/ReleaseCutterIntent1/TubeCAD.SolidWorksAddin.dll`.

- [ ] **Step 7: Manual SolidWorks diagnostic smoke**

Register `ReleaseCutterIntent1`, export the current slot part, and verify `payload\tube_metadata.json` contains:

```json
"cutExtrude": {"available": true, "contours": [...]}
```

If unavailable, inspect `cutExtrude.diagnostics.warning` and adjust API calls before proceeding to Task 4.

---

## Task 4: CutterContourSectionBuilder Unit Test With Synthetic Slot

**Files:**
- Create: `src/core/export/CutterContourSectionBuilder.h`
- Create: `src/core/export/CutterContourSectionBuilder.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`
- Modify: `tests/CMakeLists.txt`

- [x] **Step 1: Define builder interface**

Create header:

```cpp
#pragma once

#include "StraightExportTypes.h"
#include <core/occt/RollCageProject.h>

namespace TubeCAD::Export {

struct CutterContourSectionInput {
    QString sourceFeature;
    TubeCutExtrudeIntent intent;
    DevelopedCenterline centerline;
    double outerRadiusMm = 0.0;
    double developedLengthMm = 0.0;
    int sampleCount = 384;
};

struct CutterContourSectionResult {
    bool success = false;
    MaterialNotchLoop outerLoop;
    QStringList warnings;
    int sectionEdgeCount = 0;
    int mappedPointCount = 0;
    int mappingFailureCount = 0;
};

class CutterContourSectionBuilder {
public:
    CutterContourSectionResult build(const CutterContourSectionInput& input) const;
};

}
```

- [x] **Step 2: Add failing synthetic test**

In `test_straight_notched_export.cpp`, add `testCutterContourSectionBuildsRoundedSlotOdPath()`:

- Tube centerline: straight line `0..291` on X.
- Outer radius: `19.05`.
- Cutter contour: slot-like rectangle with two semicircular arcs on a plane crossing the cylinder.
- Direction: through tube diameter.
- Assert:

```cpp
EXPECT_TRUE(result.success);
EXPECT_TRUE(result.outerLoop.materialPoints.size() > 20);
EXPECT_NEAR(result.outerLoop.radiusAverageMm, 19.05, 0.25);
EXPECT_TRUE(result.outerLoop.sMaxMm > result.outerLoop.sMinMm);
EXPECT_TRUE(result.outerLoop.thetaSpanRad > 0.2);
```

- [x] **Step 3: Add file to CMake**

In `tests/CMakeLists.txt`, add:

```cmake
../src/core/export/CutterContourSectionBuilder.cpp
```

- [x] **Step 4: Run failing test**

Run:

```powershell
& .\build\bin\Release\test_straight_notched_export.exe
```

Expected: compile fail because builder is not implemented.

---

## Task 5: Implement OCCT Cutter Prism Section

**Files:**
- Modify: `src/core/export/CutterContourSectionBuilder.cpp`
- Modify: `src/core/export/CutterContourSectionBuilder.h`

- [x] **Step 1: Build ordered contour chain**

For each `TubeCutterSegment`:

- `line`: `BRepBuilderAPI_MakeEdge(p1, p2)`.
- `arc`: `GC_MakeArcOfCircle(p1, p2, p3)` then edge.
- `splinePolyline`: make edges between consecutive points.

Add edges to `BRepBuilderAPI_MakeWire`. If wire is not done, return warning:

```text
Cutter contour wire build failed for <sourceFeature>.
```

- [x] **Step 2: Build ordered cutter-boundary OD projection**

Use:

```cpp
TopoDS_Face contourFace = BRepBuilderAPI_MakeFace(wire);
gp_Vec prismVector(input.intent.direction);
prismVector.Multiply(std::max(input.intent.depthMm, input.outerRadiusMm * 4.0));
TopoDS_Shape cutterPrism = BRepPrimAPI_MakePrism(contourFace, prismVector, false, true).Shape();
```

If direction/depth is uncertain, also try negative direction and choose the section result with more mapped points.

- [x] **Step 3: Use straight OD cylinder projection target**

For MVP, build the straight cylinder surface corresponding to developed tube:

```cpp
// cylinder axis along X, radius outerRadiusMm, length developedLengthMm
```

The section target can be a thin cylindrical face/shell created from existing outer-surface CAM-safe helper or a local cylindrical face builder.

- [x] **Step 4: Intersect cutter-boundary rays with OD target**

Use:

```cpp
BRepAlgoAPI_Section section(cutterPrism, odCylinderShape, false);
section.ComputePCurveOn1(true);
section.ComputePCurveOn2(true);
section.Approximation(true);
section.Build();
```

Collect `TopAbs_EDGE` from `section.Shape()`.

- [x] **Step 5: Sample cutter boundary and map to material loop**

For each section edge:

- Sample 24 points per edge.
- Map point to material coordinates using straight-cylinder convention for the MVP:
  - `s = point.X()`
  - `theta = atan2(point.Z(), point.Y())`
  - `radius = sqrt(Y^2 + Z^2)`
- Keep points with radius near `outerRadiusMm` and `s` within `[0, developedLengthMm]`.

Return `MaterialNotchLoop` with `role=Outer`, `sourceFeature=input.sourceFeature`, and `mappingFailureCount`.

- [x] **Step 6: Verify synthetic test passes**

Run:

```powershell
& .\build\bin\Release\test_straight_notched_export.exe
```

Expected: synthetic cutter-section test passes.

---

## Task 6: Route Straight Export Through Cutter Section

**Files:**
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Add exporter regression**

Create `testExporterPrefersCutExtrudeSectionOverBadOdLoop()`:

- Build a tube with:
  - bad imported OD loop similar to `AutoNotch_4_body_od_loop_1` that has points outside material mapping.
  - legacy loop that would produce wrong shape.
  - valid `explicitCutExtrudes` slot contour.
- Assert exporter uses reconstruction mode:

```cpp
EXPECT_EQ(notch.value("reconstructionMode").toString(), QStringLiteral("cutExtrudeOdSection"));
EXPECT_TRUE(document.object().value("camSafeStep").toBool());
EXPECT_EQ(document.object().value("previewGeometryMode").toString(), QStringLiteral("camSafeTrimmedCylinder"));
```

- [x] **Step 2: Instantiate builder in exporter**

In `StraightNotchedTubeExporter.cpp`, before imported loop processing for a source feature, build cutter-section loops from `tube.explicitCutExtrudes`.

Implementation rule:

```text
If cutter-section result succeeds and has >= 3 material points, use it as mapped.outerMaterialLoop and do not process imported OD/legacy loops for that source feature.
```

Set diagnostics:

```cpp
mapped.reconstructionMode = QStringLiteral("cutExtrudeOdSection");
mapped.laserPath.ignoredInnerLoop = true;
```

- [x] **Step 3: Feed cutter-section path to CAM-safe input**

Classify the section loop through `OuterSurfaceCutClassifier`:

- closed side slot -> `sideNotches`
- end-open slot -> `startOpenSlots` / `endOpenSlots`
- through slot -> `throughSlots`

- [x] **Step 4: Verify exporter regression**

Run:

```powershell
& .\build\bin\Release\test_straight_notched_export.exe
```

Expected: new regression and existing tests pass.

---

## Task 7: Manual SolidWorks Slot Smoke

**Files:**
- Build artifact: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/bin/ReleaseCutterIntent1/TubeCAD.SolidWorksAddin.dll`
- Build artifact: `build/bin/Release/tubecad_worker.exe`
- Debug output: `debug_output/solidworks_addin/<timestamp>/`

- [ ] **Step 1: Build worker**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target tubecad_worker -- /m:1 /v:minimal
```

Expected: `build\bin\Release\tubecad_worker.exe` updated.

- [ ] **Step 2: Register add-in**

Run:

```powershell
$dll = "E:\DEV_CONTEXT_PROJECTs\stl_CAD\tools\solidworks-addin\TubeCAD.SolidWorksAddin\bin\ReleaseCutterIntent1\TubeCAD.SolidWorksAddin.dll"
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\RegAsm.exe" $dll /codebase /verbose
```

- [ ] **Step 3: Export current test part from SolidWorks**

In SolidWorks 2025:

- Open the bent tube part.
- Use TubeCAD -> Export Straight Tube.
- Keep current preview mode.
- Save output under `debug_output\solidworks_addin\<timestamp>`.

- [ ] **Step 4: Verify payload**

Check `payload\tube_metadata.json`:

```text
AutoNotch_4.cutExtrude.available == true
AutoNotch_4.cutExtrude.contours.length >= 1
AutoNotch_4.cutExtrude.contours[0].segments includes slot arcs/lines or splinePolyline chords
```

- [ ] **Step 5: Verify worker output**

Check `worker\worker_result.json`:

```text
success=true
camSafeStep=true
camSafeFaceCount=1
camSafeCylindricalSurfaceCount=1
straight.step size close to analytic output, not multi-MB faceted fallback
```

Check `worker\straight.json`:

```text
AutoNotch_4 reconstructionMode == cutExtrudeOdSection
AutoNotch_4 outerSurfaceCut.kind == closedSideHole or correct open/through kind
previewGeometryMode == camSafeTrimmedCylinder
```

**Automated/core status, 2026-05-03:** Tasks 4-6 are implemented. `CutterContourSectionBuilder` currently uses ordered cutter-contour boundary sampling plus ray/OD-cylinder intersection to preserve contour order and CAM-safe hole orientation; this replaced raw OCCT section-edge collection because raw section edges were unordered and produced invalid side-hole pcurves. Focused tests pass and `tubecad_worker.exe` rebuilds. Real payload `debug_output\solidworks_addin\20260503_190129` now routes `AutoNotch_2`, `AutoNotch_3`, and `AutoNotch_4` through `reconstructionMode=cutExtrudeOdSection`; `AutoNotch_4` classifies as `startOpenSlot`. The full real payload still falls back to `facetedOuterSurface` because it combines full-wrap/end/open cuts in a CAM-safe combination not yet supported, and `AutoNotch_1` still needs sketch model-coordinate transform or a legacy cope fallback.

**Add-in/crash hotfix status, 2026-05-03:** A manual run showed applying `Sketch.ModelToSketchTransform.IInverse()` corrupts fallback cutExtrude contour planes in this SolidWorks workflow; `SketchSegment.Get*Point2()` is already usable as model-space. `ReleaseCutterIntent1` now leaves fallback points unchanged and records `sketchToModelTransform=notApplied_pointsAlreadyModelSpace`. The worker also skips unstable faceted fallback for complex open-slot/full-wrap/side-notch combinations, so the previous crash payload `20260503_194202` now exits `0` and writes `worker_result.json` instead of failing with `-1073741571`.

---

## Task 8: Documentation And Status

**Files:**
- Modify: `docs/solidworks-tube-payload/payload-schema.md`
- Modify: `docs/research-solidworks-od-contact-loop-extraction-2025.md`
- Modify: `docs/PROJECT_STATUS.md`

- [x] **Step 1: Update schema doc**

Document:

- `cutExtrude` block.
- Extraction priority.
- `profileSegments` remains diagnostic only.
- `odBoundaryLoops` remains fallback/diagnostic.

- [x] **Step 2: Update research note**

Append manual outcome:

```text
ReleaseCutterIntent1 manual smoke: <timestamp>, contour availability, worker CAM-safe result, remaining issues.
```

- [x] **Step 3: Update project status**

Add completed/in-progress bullets for:

- cut-extrude contour payload,
- OCCT cutter-prism section,
- manual SolidWorks smoke status.

---

## Acceptance Criteria

- Slot cut made from SolidWorks slot sketch no longer depends on `bodyOdFaceInnerLoop` or legacy generated-face loop for final laser path.
- `AutoNotch_4` exports valid `cutExtrude.contours`.
- TubeCAD reconstructs a rounded slot OD section matching SolidWorks slot intent.
- `worker_result.json` reports `camSafeStep=true` for the real payload or reports a precise non-faceted failure explaining which stage failed.
- `straight.step` remains analytic/small, not a large faceted fallback.
- Previous working cases remain supported:
  - start/end cope,
  - side notch,
  - end-open slot,
  - through/open slot,
  - legacy payloads without `cutExtrude`.

---

## Risk Controls

- **Risk: SolidWorks contours are unavailable for some cut features.**
  - Control: keep existing `odBoundaryLoops` and `boundaryLoops` fallback, but mark exact warning in `cutExtrude.diagnostics.warning`.

- **Risk: Sketch-to-model transform is wrong.**
  - Control: payload exports contour bbox diagnostics and worker compares cutter-section bbox to legacy/body-loop bbox.

- **Risk: Cut direction/depth is wrong.**
  - Control: worker tries both positive and negative direction and selects the section with more valid OD material points.

- **Risk: OCCT section edges are unordered.**
  - Control: first pass samples all edges; follow-up task can order by vertex connectivity if path visualization shows discontinuity.

- **Risk: Bends make straight-cylinder section invalid.**
  - Control: MVP supports straight-section reconstruction first; bend-zone cuts retain geometric-only compensation warning until bend-aware cutter sweep is added.

- **Risk: Legacy fallback duplicates cuts.**
  - Control: existing worker guard processes legacy only when primary cut intent/OD loop fails for that source feature.

---

## Verification Commands

Run after implementation:

```powershell
& .\build\bin\Release\test_solidworks_tube_payload.exe
& .\build\bin\Release\test_straight_notched_export.exe
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target tubecad_worker -- /m:1 /v:minimal
& "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" `
  tools\solidworks-addin\TubeCAD.SolidWorksAddin\TubeCAD.SolidWorksAddin.csproj `
  /p:Configuration=Release `
  /p:Platform=AnyCPU `
  /p:RegisterForComInterop=false `
  /p:OutputPath=bin\ReleaseCutterIntent1\ `
  /v:minimal
```

---

## Self-Review Checklist

- [x] Plan targets the real failure shown in `20260503_175034`: legacy/body loops are not true OD slot contact curves.
- [x] Plan avoids continuing unreliable final-body OD loop inference.
- [x] Plan keeps existing working fallbacks and diagnostics.
- [x] Plan includes add-in, payload, worker, OCCT, tests, docs, and manual SolidWorks smoke.
- [x] Plan keeps DXF export out of scope.
