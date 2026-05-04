# CAM-Safe Start Cope + Opposite End-Open Slot Fix Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. Do not spawn parallel subagents unless the user explicitly re-approves it; this project has had Codex stability issues with many subagents.

**Goal:** Fix CAM-safe analytic STEP export when a full-wrap cope exists on one tube end and an open slot exists on the opposite end, so the cope is not silently flattened.

**Architecture:** The CAM-safe builder must compose both tube-end boundary providers in one outer pcurve wire: start side can be flat, full-wrap cope, or start-open slot; end side can be flat, full-wrap cope, or end-open slot. The final face still uses one `Geom_CylindricalSurface` when the topology is one connected cylindrical sheet.

**Tech Stack:** C++17, Qt, OpenCASCADE 7.9, `Geom_CylindricalSurface`, pcurve wires, `BRepBuilderAPI_MakeFace`, Release-only CMake/MSBuild with GLEW workaround.

---

## Current Failure Evidence

Real payload log from `debug_output\38.1.SLDPRT_straight.json`:

```text
previewGeometryMode = camSafeTrimmedCylinder
camSafeStep = true
camSafeFaceCount = 1
camSafeCylindricalSurfaceCount = 1

AutoNotch_1_loop_2:
  reconstructionMode = outerSurfaceLaserPathEndCope
  sMin = 4.17
  sMax = 15.22

AutoNotch_3_loop_1:
  reconstructionMode = outerSurfaceOpenBoundarySlot
  outerSurfaceCut.kind = endOpenSlot
  sMin = 178.70
  sMax = 291.11

finalShape:
  xMin = -0.0000001
  xMax = 291.109568
```

Interpretation:

- `AutoNotch_1` has a start-side full-wrap cope and should push `xMin` to roughly `4.17mm`.
- `xMin` is still `0`, so the exported CAM-safe face uses a flat start boundary.
- The CAM-safe builder accepts the shape as valid because topology is valid, but semantically the start cope was omitted.

Root cause in `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`:

- `makeOuterBoundaryWire(...)` handles `endOpenSlots` in an early branch.
- That branch builds a boundary with `s=0` as a flat start edge.
- It does not compose `input.startCope` into the same outer boundary.

---

## Build And Test Commands

Focused verification:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
```

Final app build:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
```

Real payload check after manual re-export:

```powershell
$j = Get-Content debug_output\38.1.SLDPRT_straight.json -Raw | ConvertFrom-Json
[pscustomobject]@{
  previewGeometryMode=$j.previewGeometryMode
  camSafeStep=$j.camSafeStep
  camSafeFaceCount=$j.camSafeFaceCount
  camSafeCylindricalSurfaceCount=$j.camSafeCylindricalSurfaceCount
  xMin=$j.finalShape.xMinMm
  xMax=$j.finalShape.xMaxMm
  xSpan=$j.finalShape.xSpanMm
  warnings=($j.warnings -join ' | ')
  camSafeWarnings=($j.camSafeWarnings -join ' | ')
} | ConvertTo-Json -Depth 4

$j.notches | Select id,sourceFeature,reconstructionMode,
  @{n='kind';e={$_.outerSurfaceCut.kind}},
  @{n='sMin';e={$_.laserPath.sMinMm}},
  @{n='sMax';e={$_.laserPath.sMaxMm}},
  @{n='closed';e={$_.laserPath.isClosed}}
```

Expected real payload after fix:

```text
camSafeStep = true
camSafeFaceCount = 1
camSafeCylindricalSurfaceCount = 1
finalShape.xMinMm > 3.0
AutoNotch_1 remains outerSurfaceLaserPathEndCope
AutoNotch_3 remains outerSurfaceOpenBoundarySlot/endOpenSlot
No camSafeWarnings
```

---

## Files And Responsibilities

- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
  - Refactor outer boundary creation so start and end boundary providers are composed instead of using mutually exclusive branches.
  - Preserve same-end conflict guards: start cope + start open slot is still unsupported; end cope + end open slot is still unsupported.
- Modify: `tests/Unit/test_straight_notched_export.cpp`
  - Add regression tests for `startCope + endOpenSlot` and `endCope + startOpenSlot`.
- Modify: `docs/solidworks-tube-payload/cam-safe-single-trimmed-cylinder-method.md`
  - Document composed end-boundary method.
- Modify: `docs/PROJECT_STATUS.md`
  - Track fix and real payload result.

---

## Task 1: Regression Test For Start Cope + Opposite End-Open Slot

**Files:**
- Modify: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing builder test**

Add after `testCamSafeCylinderBuilderTrimsEndOpenSlotAsOuterBoundary()`:

```cpp
static int testCamSafeCylinderBuilderCombinesStartCopeWithEndOpenSlot() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot;
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.developedPoints = {
        mp(291.0, -0.10, 19.05),
        mp(260.0,  0.20, 19.05),
        mp(220.0,  0.10, 19.05),
        mp(190.0, -0.80, 19.05),
        mp(220.0, -2.30, 19.05),
        mp(260.0,  2.90, 19.05),
        mp(291.0,  2.94, 19.05)
    };

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);
    input.endOpenSlots.push_back(slot);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    EXPECT_TRUE(result.faceCount <= 1);
    EXPECT_TRUE(shapeXMin(result.shape) > 3.0);
    return 0;
}
```

Register in `main()` after `testCamSafeCylinderBuilderTrimsEndOpenSlotAsOuterBoundary()`:

```cpp
    EXPECT_EQ(testCamSafeCylinderBuilderCombinesStartCopeWithEndOpenSlot(), 0);
```

- [x] **Step 2: Verify RED**

Run focused test.

Expected: test fails because `shapeXMin(result.shape)` is near `0`, proving the start cope was flattened.

---

## Task 2: Refactor Boundary Composition Helpers

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`

- [x] **Step 1: Add boundary provider helpers**

Add near `sortedFullWrapUv(...)`:

```cpp
std::vector<gp_Pnt2d> flatBoundary(double s) {
    return {gp_Pnt2d(0.0, s), gp_Pnt2d(kTwoPi, s)};
}

std::vector<gp_Pnt2d> startBoundaryUv(const OuterSurfaceCamSafeCylinderInput& input,
                                      double seamOffset) {
    return input.startCope
        ? sortedFullWrapUv(*input.startCope, seamOffset, 0.0)
        : flatBoundary(0.0);
}

std::vector<gp_Pnt2d> endBoundaryUv(const OuterSurfaceCamSafeCylinderInput& input,
                                    double seamOffset) {
    return input.endCope
        ? sortedFullWrapUv(*input.endCope, seamOffset, input.developedLengthMm)
        : flatBoundary(input.developedLengthMm);
}
```

- [x] **Step 2: Add interpolation helper**

Add near `flatBoundary(...)`:

```cpp
double yAtU(const std::vector<gp_Pnt2d>& boundary, double u) {
    if (boundary.empty()) {
        return 0.0;
    }
    if (u <= boundary.front().X()) {
        return boundary.front().Y();
    }
    for (size_t i = 0; i + 1 < boundary.size(); ++i) {
        const double u0 = boundary[i].X();
        const double u1 = boundary[i + 1].X();
        if (u >= u0 && u <= u1) {
            const double span = u1 - u0;
            const double f = std::abs(span) <= 1.0e-9 ? 0.0 : (u - u0) / span;
            return boundary[i].Y() + (boundary[i + 1].Y() - boundary[i].Y()) * f;
        }
    }
    return boundary.back().Y();
}
```

- [x] **Step 3: Add append boundary segment helper**

Add near `yAtU(...)`:

```cpp
void appendBoundaryForward(std::vector<gp_Pnt2d>& out,
                           const std::vector<gp_Pnt2d>& boundary,
                           double u0,
                           double u1) {
    if (u1 < u0) {
        return;
    }
    out.push_back(gp_Pnt2d(u0, yAtU(boundary, u0)));
    for (const gp_Pnt2d& point : boundary) {
        if (point.X() > u0 + 1.0e-7 && point.X() < u1 - 1.0e-7) {
            out.push_back(point);
        }
    }
    out.push_back(gp_Pnt2d(u1, yAtU(boundary, u1)));
}

void appendBoundaryReverse(std::vector<gp_Pnt2d>& out,
                           const std::vector<gp_Pnt2d>& boundary,
                           double u1,
                           double u0) {
    std::vector<gp_Pnt2d> segment;
    appendBoundaryForward(segment, boundary, u0, u1);
    for (auto it = segment.rbegin(); it != segment.rend(); ++it) {
        out.push_back(*it);
    }
}
```

These helpers preserve cope waves instead of replacing them with flat `s=0`/`s=L` edges.

- [x] **Step 4: Verify compile**

Run focused build only:

```powershell
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
```

Expected: compile succeeds, test may still fail until Task 3.

---

## Task 3: Compose Start Boundary With End-Open Slot

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`

- [x] **Step 1: Replace end-open branch boundary**

In `makeOuterBoundaryWire(...)`, replace the `if (!input.endOpenSlots.empty())` boundary construction with:

```cpp
    if (!input.endOpenSlots.empty()) {
        std::vector<gp_Pnt2d> slot = openSlotUvPath(
            input.endOpenSlots.front(),
            input.developedLengthMm,
            QStringLiteral("End-open slot"));
        if (slot.empty()) {
            return TopoDS_Wire();
        }
        if (slot.front().X() < slot.back().X()) {
            std::reverse(slot.begin(), slot.end());
        }

        const std::vector<gp_Pnt2d> start = startBoundaryUv(input, seamOffset);
        const std::vector<gp_Pnt2d> end = endBoundaryUv(input, seamOffset);
        const double slotHighU = std::max(slot.front().X(), slot.back().X());
        const double slotLowU = std::min(slot.front().X(), slot.back().X());

        std::vector<gp_Pnt2d> boundary;
        appendBoundaryForward(boundary, start, 0.0, kTwoPi);
        boundary.push_back(gp_Pnt2d(kTwoPi, yAtU(end, kTwoPi)));
        appendBoundaryReverse(boundary, end, kTwoPi, slotHighU);
        boundary.insert(boundary.end(), slot.begin(), slot.end());
        appendBoundaryReverse(boundary, end, slotLowU, 0.0);
        boundary.push_back(gp_Pnt2d(0.0, yAtU(start, 0.0)));
        return makePcurveWire(boundary, surface);
    }
```

This keeps the start cope wave while replacing only the relevant portion of the end boundary with the open slot.

- [x] **Step 2: Verify GREEN**

Run focused test.

Expected: `testCamSafeCylinderBuilderCombinesStartCopeWithEndOpenSlot()` passes and existing end-open-slot tests pass.

---

## Task 4: Symmetric End Cope + Opposite Start-Open Slot

**Files:**
- Modify: `tests/Unit/test_straight_notched_export.cpp`
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`

- [x] **Step 1: Write symmetric regression test**

Add after `testCamSafeCylinderBuilderCombinesStartCopeWithEndOpenSlot()`:

```cpp
static int testCamSafeCylinderBuilderCombinesEndCopeWithStartOpenSlot() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot;
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.developedPoints = {
        mp(0.0, -0.10, 19.05),
        mp(30.0,  0.20, 19.05),
        mp(70.0,  0.10, 19.05),
        mp(100.0, -0.80, 19.05),
        mp(70.0, -2.30, 19.05),
        mp(30.0,  2.90, 19.05),
        mp(0.0,  2.94, 19.05)
    };

    OuterSurfaceLaserPathStats endCope = makeSyntheticFullWrapCope(285.0, 2.0, 19.05);

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startOpenSlots.push_back(slot);
    input.endCope = endCope;

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    EXPECT_TRUE(result.faceCount <= 1);
    return 0;
}
```

Register in `main()` after the start-cope/end-open test.

- [x] **Step 2: Replace start-open branch boundary**

In `makeOuterBoundaryWire(...)`, replace the `if (!input.startOpenSlots.empty())` boundary construction with:

```cpp
    if (!input.startOpenSlots.empty()) {
        std::vector<gp_Pnt2d> slot = openSlotUvPath(
            input.startOpenSlots.front(),
            0.0,
            QStringLiteral("Start-open slot"));
        if (slot.empty()) {
            return TopoDS_Wire();
        }
        if (slot.front().X() > slot.back().X()) {
            std::reverse(slot.begin(), slot.end());
        }

        const std::vector<gp_Pnt2d> start = startBoundaryUv(input, seamOffset);
        const std::vector<gp_Pnt2d> end = endBoundaryUv(input, seamOffset);
        const double slotLowU = std::min(slot.front().X(), slot.back().X());
        const double slotHighU = std::max(slot.front().X(), slot.back().X());

        std::vector<gp_Pnt2d> boundary;
        appendBoundaryForward(boundary, start, 0.0, slotLowU);
        boundary.insert(boundary.end(), slot.begin(), slot.end());
        appendBoundaryForward(boundary, start, slotHighU, kTwoPi);
        boundary.push_back(gp_Pnt2d(kTwoPi, yAtU(end, kTwoPi)));
        appendBoundaryReverse(boundary, end, kTwoPi, 0.0);
        boundary.push_back(gp_Pnt2d(0.0, yAtU(start, 0.0)));
        return makePcurveWire(boundary, surface);
    }
```

- [x] **Step 3: Verify GREEN**

Run focused test.

Expected: both opposite-end combined cases pass.

---

## Task 5: Real Payload Regression

**Files:**
- Modify: `docs/PROJECT_STATUS.md`
- Modify: `docs/solidworks-tube-payload/cam-safe-single-trimmed-cylinder-method.md`

- [x] **Step 1: Build TubeCAD Release**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
```

- [ ] **Step 2: Ask user to re-export real payload**

User action:

```text
Open build\bin\Release\TubeCAD.exe
Import SolidWorks Tube Payload folder: E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output
Export straight notched tube
```

- [ ] **Step 3: Check JSON**

Run the real payload check command from this plan.

Expected:

```text
finalShape.xMinMm > 3.0
camSafeStep = true
camSafeFaceCount = 1
camSafeCylindricalSurfaceCount = 1
camSafeWarnings empty
```

- [ ] **Step 4: Check STEP entities**

Run:

```powershell
$s = Get-Content debug_output\38.1.SLDPRT_straight.step -Raw
[pscustomobject]@{
  CYLINDRICAL_SURFACE=([regex]::Matches($s,'CYLINDRICAL_SURFACE')).Count
  ADVANCED_FACE=([regex]::Matches($s,'ADVANCED_FACE')).Count
  FACE_BOUND=([regex]::Matches($s,'FACE_BOUND')).Count
  EDGE_CURVE=([regex]::Matches($s,'EDGE_CURVE')).Count
} | ConvertTo-Json
```

Expected:

```text
CYLINDRICAL_SURFACE = 1
ADVANCED_FACE = 1
```

- [x] **Step 5: Update method docs**

In `docs/solidworks-tube-payload/cam-safe-single-trimmed-cylinder-method.md`, add under `CAM-Safe Open-Slot Seam Split`:

```markdown
### Combining Opposite-End Copes And Open Slots

The outer boundary wire is composed from both tube ends. A full-wrap cope on one end and an open slot on the opposite end must not be treated as mutually exclusive. The builder uses the cope pcurve as the start/end boundary and only replaces the relevant section of the opposite boundary with the open-slot chain.

Regression evidence: the real payload `AutoNotch_1` start cope plus `AutoNotch_3` end-open slot must keep `finalShape.xMinMm > 3.0`; `xMin=0` means the cope was flattened.
```

- [x] **Step 6: Update project status**

Add under `## Completed`:

```markdown
- [x] CAM-safe combined end-boundary fix - full-wrap cope on one end and opposite end-open slot now compose into one analytic cylindrical boundary without flattening the cope.
```

---

## Risk Controls

- **Risk: duplicate points create invalid pcurve wire.**
  - Control: `makePcurveWire(...)` already skips segments with distance `<= 1e-7`; keep this behavior.

- **Risk: same-end cope + open slot is still unsupported.**
  - Control: keep existing guard for `startCope + startOpenSlot` and `endCope + endOpenSlot`.

- **Risk: side-hole bounds with combined end boundaries become invalid.**
  - Control: existing side notch tests remain in focused suite; do not change side-hole wire construction.

- **Risk: real cope uses non-monotonic sorted full-wrap UV.**
  - Control: `sortedFullWrapUv(...)` already sorts by U and inserts seam endpoints; interpolation uses that sorted boundary.

---

## Self-Review Checklist

- [x] Regression test fails before implementation because `shapeXMin` is flat.
- [x] Start cope + end-open slot passes with `shapeXMin > 3.0`.
- [x] End cope + start-open slot passes.
- [x] Existing start cope only, end open only, and side notch tests still pass.
- [ ] Real payload keeps `camSafeStep=true` and has `finalShape.xMinMm > 3.0`.
