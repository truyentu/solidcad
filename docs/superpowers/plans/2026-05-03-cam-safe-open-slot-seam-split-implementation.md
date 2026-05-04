# CAM-Safe Open Slot Seam Split Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. Do not spawn parallel subagents unless the user explicitly re-approves it; this project has had Codex stability issues with many subagents.

**Goal:** Make SolidWorks open end slots export as bounded, CAM-safe analytic cylindrical STEP instead of faceted fallback when the slot crosses the current cylinder seam.

**Architecture:** First stabilize the OD laser path samples so open paths never overshoot the developed tube domain. Then choose the CAM-safe cylinder seam from the largest angular gap in open-slot/side-notch OD points and unwrap slot UV chains relative to that seam, so an end-open slot can be merged into the outer face boundary without crossing the pcurve seam. Keep the existing faceted fallback as a diagnostic-only escape path, not the normal output for this real payload.

**Tech Stack:** C++17, Qt JSON, OpenCASCADE 7.9 under `C:\OpenCASCADE`, OCCT `Geom_CylindricalSurface`, 2D pcurves, `BRepBuilderAPI_MakeFace`, `TopoDS_Compound`, Release-only CMake/MSBuild with GLEW workaround.

---

## Current Evidence

Latest real payload log:

```text
debug_output\38.1.SLDPRT_straight.json last write: 2026-05-03 02:35:08 +07:00

AutoNotch_3_loop_1:
  reconstructionMode = outerSurfaceOpenBoundarySlot
  outerSurfaceCut.kind = endOpenSlot
  laserPath.isClosed = false
  laserPath.maxSegmentLengthMm = 2.856
  laserPath.sMinMm = 178.573
  laserPath.sMaxMm = 292.638
  developedLengthMm = 291.1095683771965

Top-level:
  previewGeometryMode = facetedOuterSurface
  camSafeStep = false
  camSafeWarnings = Open slot crosses CAM-safe seam; Failed to build CAM-safe outer boundary wire.
  STEP ADVANCED_FACE = 4370
  STEP CYLINDRICAL_SURFACE = 0
```

Interpretation:

- OD topology classification is now correct.
- Open notch is not skipped anymore because fallback includes it.
- Remaining blockers are:
  - sampled open path overshoots `sMax` past tube length;
  - CAM-safe builder chooses/uses a seam that the end-open slot crosses;
  - output falls back to faceted preview instead of analytic cylinder.

---

## Build And Test Commands

Use this for every focused verification:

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

Real payload check after manual TubeCAD re-export:

```powershell
$j = Get-Content debug_output\38.1.SLDPRT_straight.json -Raw | ConvertFrom-Json
[pscustomobject]@{
  previewGeometryMode=$j.previewGeometryMode
  previewGeometryFallbackUsed=$j.previewGeometryFallbackUsed
  camSafeStep=$j.camSafeStep
  camSafeFaceCount=$j.camSafeFaceCount
  camSafeCylindricalSurfaceCount=$j.camSafeCylindricalSurfaceCount
  developedLengthMm=$j.developedLengthMm
  warnings=($j.warnings -join ' | ')
  camSafeWarnings=($j.camSafeWarnings -join ' | ')
} | ConvertTo-Json -Depth 4

$j.notches | Select id,sourceFeature,reconstructionMode,
  @{n='kind';e={$_.outerSurfaceCut.kind}},
  @{n='closed';e={$_.laserPath.isClosed}},
  @{n='maxSeg';e={$_.laserPath.maxSegmentLengthMm}},
  @{n='sMin';e={$_.laserPath.sMinMm}},
  @{n='sMax';e={$_.laserPath.sMaxMm}},
  @{n='thetaMin';e={$_.laserPath.thetaMinRad}},
  @{n='thetaMax';e={$_.laserPath.thetaMaxRad}}
```

STEP entity check:

```powershell
$s = Get-Content debug_output\38.1.SLDPRT_straight.step -Raw
[pscustomobject]@{
  CYLINDRICAL_SURFACE=([regex]::Matches($s,'CYLINDRICAL_SURFACE')).Count
  ADVANCED_FACE=([regex]::Matches($s,'ADVANCED_FACE')).Count
  FACE_BOUND=([regex]::Matches($s,'FACE_BOUND')).Count
  EDGE_CURVE=([regex]::Matches($s,'EDGE_CURVE')).Count
  B_SPLINE_CURVE=([regex]::Matches($s,'B_SPLINE_CURVE')).Count
} | ConvertTo-Json
```

Expected final real payload:

```text
AutoNotch_3_loop_1 -> endOpenSlot
AutoNotch_3 laserPath.isClosed = false
AutoNotch_3 laserPath.sMinMm >= 0
AutoNotch_3 laserPath.sMaxMm <= developedLengthMm
camSafeStep = true
previewGeometryMode = camSafeTrimmedCylinder
previewGeometryFallbackUsed = false
camSafeCylindricalSurfaceCount == camSafeFaceCount
CYLINDRICAL_SURFACE == ADVANCED_FACE
ADVANCED_FACE >= 1 and <= 4
No "Open slot crosses CAM-safe seam" warning
```

---

## Files And Responsibilities

- Modify: `src/core/export/OuterSurfaceLaserPathBuilder.h`
  - Add optional `developedLengthMm` to the input contract so open path samples can be clamped to the tube domain.
- Modify: `src/core/export/OuterSurfaceLaserPathBuilder.cpp`
  - Clamp open-path sample `sMm` to `[0, developedLengthMm]` when a valid length is supplied.
  - Clamp open-path Catmull-Rom samples to each segment's local `s/theta` envelope to prevent endpoint overshoot.
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
  - Pass `developedLengthMm` into all `OuterSurfaceLaserPathBuilder` calls.
  - Keep the current faceted fallback warning only when CAM-safe still fails after seam fix.
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
  - Replace mean-opposite seam selection for open slots with largest angular gap seam selection.
  - Unwrap open-slot UV chains relative to chosen seam, then validate against `[0, 2pi]`.
  - Build end-open/start-open outer boundary wires from seam-safe UV chains.
- Modify: `tests/Unit/test_straight_notched_export.cpp`
  - Add regression tests for bounded open-path sampling and seam-safe CAM-safe end-open slot.
- Modify: `docs/superpowers/plans/2026-05-03-outer-cylinder-uv-cut-topology-implementation.md`
  - Mark the old faceted fallback as temporary and link to this plan.
- Modify: `docs/PROJECT_STATUS.md`
  - Record the new CAM-safe open-slot seam split plan and manual validation status.

---

### Task 1: Clamp Open Laser Path Samples To Tube Domain

**Files:**
- Modify: `src/core/export/OuterSurfaceLaserPathBuilder.h`
- Modify: `src/core/export/OuterSurfaceLaserPathBuilder.cpp`
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing test for open path domain bounds**

In `tests/Unit/test_straight_notched_export.cpp`, update `testOuterSurfaceLaserPathBuilderSamplesOpenChainWithoutWrapJump()` after setting `input.closed = false;`:

```cpp
    input.developedLengthMm = 291.0;
```

Then add these assertions before `return 0;`:

```cpp
    EXPECT_TRUE(result.path.sMinMm >= 0.0);
    EXPECT_TRUE(result.path.sMaxMm <= 291.0);
    for (const MaterialPoint& point : result.path.developedPoints) {
        EXPECT_TRUE(point.sMm >= -1.0e-6);
        EXPECT_TRUE(point.sMm <= 291.0 + 1.0e-6);
    }
```

Add a second explicit overshoot regression before `testExporterRoutesMixedOpenSlotToOuterSurfaceOpenBoundary()`:

```cpp
static int testOuterSurfaceLaserPathBuilderClampsOpenSamplesToDevelopedLength() {
    using namespace TubeCAD::Export;

    MaterialNotchLoop chain;
    chain.id = QStringLiteral("OpenEndSlotOvershoot");
    chain.role = NotchLoopRole::Outer;
    chain.materialPoints = {
        mp(291.0, -0.10, 19.05),
        mp(270.0,  0.10, 19.05),
        mp(230.0,  0.19, 19.05),
        mp(187.0, -0.23, 19.05),
        mp(178.0, -1.08, 19.05),
        mp(193.0, -1.87, 19.05),
        mp(230.0, -2.95, 19.05),
        mp(270.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05)
    };

    OuterSurfaceLaserPathInput input;
    input.id = QStringLiteral("OpenEndSlotOvershoot");
    input.outerLoop = chain;
    input.outerRadiusMm = 19.05;
    input.developedLengthMm = 291.0;
    input.sampleCount = 384;
    input.closed = false;

    OuterSurfaceLaserPathBuilder builder;
    const OuterSurfaceLaserPathResult result = builder.build(input);

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(!result.path.isClosed);
    EXPECT_TRUE(result.path.sMinMm >= 0.0);
    EXPECT_TRUE(result.path.sMaxMm <= 291.0);
    EXPECT_NEAR(result.path.developedPoints.front().sMm, 291.0, 1.0e-6);
    EXPECT_NEAR(result.path.developedPoints.back().sMm, 291.0, 1.0e-6);
    return 0;
}
```

Register in `main()` after `testOuterSurfaceLaserPathBuilderSamplesOpenChainWithoutWrapJump()`:

```cpp
    EXPECT_EQ(testOuterSurfaceLaserPathBuilderClampsOpenSamplesToDevelopedLength(), 0);
```

- [x] **Step 2: Verify RED**

Run focused test.

Expected: compile fails because `OuterSurfaceLaserPathInput::developedLengthMm` does not exist, or test fails because `sMaxMm` can exceed the developed length.

- [x] **Step 3: Add input field**

In `src/core/export/OuterSurfaceLaserPathBuilder.h`, update `OuterSurfaceLaserPathInput`:

```cpp
struct OuterSurfaceLaserPathInput {
    QString id;
    MaterialNotchLoop outerLoop;
    double outerRadiusMm=0;
    double developedLengthMm=0;
    int sampleCount=96;
    bool closed=true;
};
```

- [x] **Step 4: Clamp open samples in builder**

In `src/core/export/OuterSurfaceLaserPathBuilder.cpp`, add helper near `developedDistance(...)`:

```cpp
double clampIfFinite(double value, double low, double high) {
    if (!std::isfinite(value)) {
        return low;
    }
    return std::max(low, std::min(high, value));
}
```

Replace:

```cpp
        const MaterialPoint sampled = catmullRom(p0, p1, p2, p3, t, input.outerRadiusMm);
        result.path.developedPoints.push_back(sampled);
        result.path.straightPoints.push_back(straightPointAt(sampled, input.outerRadiusMm));
```

with:

```cpp
        MaterialPoint sampled = catmullRom(p0, p1, p2, p3, t, input.outerRadiusMm);
        if (!input.closed) {
            const double sLow = std::min(p1.sMm, p2.sMm);
            const double sHigh = std::max(p1.sMm, p2.sMm);
            const double thetaLow = std::min(p1.thetaRad, p2.thetaRad);
            const double thetaHigh = std::max(p1.thetaRad, p2.thetaRad);
            sampled.sMm = clampIfFinite(sampled.sMm, sLow, sHigh);
            sampled.thetaRad = clampIfFinite(sampled.thetaRad, thetaLow, thetaHigh);
            if (std::isfinite(input.developedLengthMm) && input.developedLengthMm > 0.0) {
                sampled.sMm = clampIfFinite(sampled.sMm, 0.0, input.developedLengthMm);
            }
        }
        result.path.developedPoints.push_back(sampled);
        result.path.straightPoints.push_back(straightPointAt(sampled, input.outerRadiusMm));
```

- [x] **Step 5: Pass developed length from exporter**

In `src/core/export/StraightNotchedTubeExporter.cpp`, for every `OuterSurfaceLaserPathInput laserInput;` assignment block, add:

```cpp
            laserInput.developedLengthMm = centerline.totalLengthMm();
```

There are currently three branches to update:

- open boundary slot branch near `mapped.reconstructionMode = "outerSurfaceOpenBoundarySlot"`;
- full-wrap end cope branch near `mapped.reconstructionMode = "outerSurfaceLaserPathEndCope"`;
- closed side notch branch near `mapped.reconstructionMode = "outerSurfaceLaserPath"`.

- [x] **Step 6: Verify GREEN**

Run focused test.

Expected: `StraightNotchedExportTest` passes and open path bounds are inside `[0, developedLengthMm]`.

---

### Task 2: Choose CAM-Safe Seam From Largest Angular Gap

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing seam-choice test**

Add before `testCamSafeCylinderBuilderTrimsEndOpenSlotAsOuterBoundary()`:

```cpp
static int testCamSafeCylinderBuilderTrimsSeamCrossingEndOpenSlot() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot = makeSyntheticEndOpenSlotCrossingSeam(19.05);
    slot.sampledPointCount = static_cast<int>(slot.developedPoints.size());

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.endOpenSlots.push_back(slot);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.faceCount >= 1);
    EXPECT_TRUE(result.faceCount <= 3);
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    return 0;
}
```

Move `makeSyntheticEndOpenSlotCrossingSeam(...)` above this new test if needed, then register in `main()` before `testCamSafeCylinderBuilderTrimsEndOpenSlotAsOuterBoundary()`:

```cpp
    EXPECT_EQ(testCamSafeCylinderBuilderTrimsSeamCrossingEndOpenSlot(), 0);
```

- [x] **Step 2: Verify RED**

Run focused test.

Expected failure includes:

```text
Open slot crosses CAM-safe seam
Failed to build CAM-safe outer boundary wire
```

- [x] **Step 3: Add largest-gap seam helpers**

In `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`, add helpers near `circularMeanTheta(...)`:

```cpp
void collectPathThetas(std::vector<double>& thetas, const OuterSurfaceLaserPathStats& path) {
    for (const MaterialPoint& point : path.developedPoints) {
        if (std::isfinite(point.thetaRad)) {
            thetas.push_back(normalizeTheta(point.thetaRad));
        }
    }
}

double largestGapSeamOffset(const std::vector<double>& rawThetas) {
    if (rawThetas.size() < 2) {
        return 0.0;
    }

    std::vector<double> thetas = rawThetas;
    std::sort(thetas.begin(), thetas.end());
    thetas.erase(std::unique(thetas.begin(), thetas.end(), [](double a, double b) {
        return std::abs(a - b) <= 1.0e-6;
    }), thetas.end());
    if (thetas.size() < 2) {
        return normalizeTheta(thetas.front() + M_PI);
    }

    double bestGap = -1.0;
    double bestStart = thetas.back();
    double bestEnd = thetas.front() + kTwoPi;
    for (size_t i = 0; i < thetas.size(); ++i) {
        const double a = thetas[i];
        const double b = (i + 1 < thetas.size()) ? thetas[i + 1] : thetas.front() + kTwoPi;
        const double gap = b - a;
        if (gap > bestGap) {
            bestGap = gap;
            bestStart = a;
            bestEnd = b;
        }
    }
    return normalizeTheta(0.5 * (bestStart + bestEnd));
}
```

- [x] **Step 4: Use largest-gap seam when open slots exist**

Replace `chooseSeamOffset(...)` implementation with:

```cpp
double chooseSeamOffset(const OuterSurfaceCamSafeCylinderInput& input) {
    std::vector<double> openSlotThetas;
    for (const OuterSurfaceLaserPathStats& path : input.startOpenSlots) {
        collectPathThetas(openSlotThetas, path);
    }
    for (const OuterSurfaceLaserPathStats& path : input.endOpenSlots) {
        collectPathThetas(openSlotThetas, path);
    }
    for (const OuterSurfaceLaserPathStats& path : input.throughSlots) {
        collectPathThetas(openSlotThetas, path);
    }
    if (!openSlotThetas.empty()) {
        return largestGapSeamOffset(openSlotThetas);
    }

    std::vector<double> sideThetas;
    for (const OuterSurfaceLaserPathStats& path : input.sideNotches) {
        collectPathThetas(sideThetas, path);
    }
    if (!sideThetas.empty()) {
        return largestGapSeamOffset(sideThetas);
    }

    return 0.0;
}
```

This intentionally stops using mean-opposite seam selection for cuts, because a narrow open-slot angular gap is the safest place for the seam.

- [x] **Step 5: Verify GREEN for seam-choice test**

Run focused test.

Expected: if largest-gap seam alone is enough, the new test passes. If it still fails, continue to Task 3 without adding another strategy.

---

### Task 3: Make Open-Slot UV Chains Seam-Safe

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Keep the same failing test if Task 2 did not pass**

Use `testCamSafeCylinderBuilderTrimsSeamCrossingEndOpenSlot()` from Task 2 as the failing test. Do not add another test for the same symptom.

- [x] **Step 2: Add seam-safe UV conversion helper**

In `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`, add after `uvPoint(...)`:

```cpp
std::vector<gp_Pnt2d> seamSafeUvPath(const OuterSurfaceLaserPathStats& slot,
                                     double seamOffset,
                                     double developedLengthMm,
                                     QStringList& warnings,
                                     const QString& context) {
    std::vector<gp_Pnt2d> path;
    path.reserve(slot.developedPoints.size());
    double previousU = 0.0;
    bool hasPrevious = false;
    for (const MaterialPoint& point : slot.developedPoints) {
        gp_Pnt2d uv = uvPoint(point, seamOffset);
        if (hasPrevious) {
            double u = uv.X();
            while (u - previousU > M_PI) {
                u -= kTwoPi;
            }
            while (u - previousU < -M_PI) {
                u += kTwoPi;
            }
            uv.SetX(u);
        }
        uv.SetY(std::max(0.0, std::min(developedLengthMm, uv.Y())));
        path.push_back(uv);
        previousU = uv.X();
        hasPrevious = true;
    }

    if (path.size() < 2) {
        warnings << QStringLiteral("%1 needs at least two OD path points.").arg(context);
        return {};
    }

    double uMin = std::numeric_limits<double>::max();
    double uMax = -std::numeric_limits<double>::max();
    for (const gp_Pnt2d& point : path) {
        uMin = std::min(uMin, point.X());
        uMax = std::max(uMax, point.X());
    }
    if (uMax - uMin > kTwoPi - 1.0e-5) {
        warnings << QStringLiteral("%1 spans the full cylinder; classify it as a through slot or full-wrap cope.").arg(context);
        return {};
    }

    const double shift = (uMin < 0.0) ? std::ceil((-uMin) / kTwoPi) * kTwoPi : 0.0;
    for (gp_Pnt2d& point : path) {
        point.SetX(point.X() + shift);
    }

    uMin = std::numeric_limits<double>::max();
    uMax = -std::numeric_limits<double>::max();
    for (const gp_Pnt2d& point : path) {
        uMin = std::min(uMin, point.X());
        uMax = std::max(uMax, point.X());
    }
    if (uMin < -1.0e-6 || uMax > kTwoPi + 1.0e-6) {
        warnings << QStringLiteral("%1 could not be placed inside the CAM-safe UV domain.").arg(context);
        return {};
    }

    for (gp_Pnt2d& point : path) {
        point.SetX(std::max(0.0, std::min(kTwoPi, point.X())));
    }
    return path;
}
```

- [x] **Step 3: Replace openSlotUvPath lambda**

Inside `makeOuterBoundaryWire(...)`, replace the `openSlotUvPath` lambda body with a call to `seamSafeUvPath(...)`:

```cpp
    auto openSlotUvPath = [&](const OuterSurfaceLaserPathStats& slot,
                              double endS,
                              const QString& context) -> std::vector<gp_Pnt2d> {
        std::vector<gp_Pnt2d> path = seamSafeUvPath(
            slot,
            seamOffset,
            input.developedLengthMm,
            warnings,
            context);
        if (path.empty()) {
            return {};
        }
        path.front().SetY(endS);
        path.back().SetY(endS);
        return path;
    };
```

Update call sites:

```cpp
        std::vector<gp_Pnt2d> slot = openSlotUvPath(
            input.startOpenSlots.front(),
            0.0,
            QStringLiteral("Start-open slot"));
```

and:

```cpp
        std::vector<gp_Pnt2d> slot = openSlotUvPath(
            input.endOpenSlots.front(),
            input.developedLengthMm,
            QStringLiteral("End-open slot"));
```

Remove the old adjacent `abs(X diff) > M_PI` rejection because seamSafeUvPath now handles unwrapping and domain validation.

- [x] **Step 4: Verify GREEN**

Run focused test.

Expected:

```text
StraightNotchedExportTest Passed
```

and `testCamSafeCylinderBuilderTrimsSeamCrossingEndOpenSlot()` has:

```text
result.camSafe == true
result.cylindricalSurfaceCount == result.faceCount
result.faceCount <= 3
```

---

### Task 4: Route Exporter Back To CAM-Safe For Real Open Slots

**Files:**
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Strengthen exporter regression test**

In `testExporterRoutesMixedOpenSlotToOuterSurfaceOpenBoundary()`, after the existing `maxSegmentLengthMm` assertion, add:

```cpp
    EXPECT_EQ(document.object().value(QStringLiteral("previewGeometryMode")).toString(),
              QStringLiteral("camSafeTrimmedCylinder"));
    EXPECT_TRUE(!document.object().value(QStringLiteral("previewGeometryFallbackUsed")).toBool());
    EXPECT_TRUE(document.object().value(QStringLiteral("camSafeStep")).toBool());
    EXPECT_TRUE(document.object().value(QStringLiteral("camSafeFaceCount")).toInt() >= 1);
    EXPECT_EQ(document.object().value(QStringLiteral("camSafeFaceCount")).toInt(),
              document.object().value(QStringLiteral("camSafeCylindricalSurfaceCount")).toInt());
    EXPECT_EQ(document.object().value(QStringLiteral("camSafeWarnings")).toArray().size(), 0);
```

- [x] **Step 2: Verify RED if exporter still falls back**

Run focused test.

Expected before Tasks 2-3 are complete: failure because preview mode is `facetedOuterSurface` or `camSafeStep=false`.

- [x] **Step 3: Keep fallback only as escape path**

No new production code should be needed if Tasks 2-3 fixed CAM-safe. If the test still falls back, inspect `report.camSafeWarnings` and fix the specific CAM-safe builder warning instead of forcing preview mode.

The fallback block in `StraightNotchedTubeExporter.cpp` should remain:

```cpp
        } else if (report.previewGeometryFallbackUsed && hasOpenBoundarySlots) {
            const QString warning = QStringLiteral(
                "Analytic preview fallback skipped for open boundary slots; using faceted fallback so open notch trims remain visible.");
            report.previewGeometryWarnings << warning;
            result.warnings << warning;
            needFacetedFallback = true;
        }
```

but the strengthened exporter test should not enter it for the synthetic seam-safe open slot.

- [x] **Step 4: Verify GREEN**

Run focused test.

Expected: `testExporterRoutesMixedOpenSlotToOuterSurfaceOpenBoundary()` reports CAM-safe trimmed cylinder with no fallback.

---

### Task 5: Real Payload Regression And STEP Entity Check

**Files:**
- Modify: `docs/superpowers/plans/2026-05-03-outer-cylinder-uv-cut-topology-implementation.md`
- Modify: `docs/PROJECT_STATUS.md`

- [x] **Step 1: Build TubeCAD Release**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
```

Expected:

```text
TubeCAD.vcxproj -> E:\DEV_CONTEXT_PROJECTs\stl_CAD\build\bin\Release\TubeCAD.exe
```

- [x] **Step 2: Ask user to re-export real payload**

User action:

```text
Open build\bin\Release\TubeCAD.exe
Import SolidWorks Tube Payload folder: E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output
Export straight notched tube
```

- [x] **Step 3: Inspect real JSON**

Run the real payload check command from the top of this plan.

Expected:

```text
previewGeometryMode = camSafeTrimmedCylinder
previewGeometryFallbackUsed = false
camSafeStep = true
AutoNotch_3_loop_1 kind = endOpenSlot
AutoNotch_3_loop_1 isClosed = false
AutoNotch_3_loop_1 sMax <= developedLengthMm
No "Open slot crosses CAM-safe seam"
```

- [x] **Step 4: Inspect STEP entity counts**

Run the STEP entity check command from the top of this plan.

Expected:

```text
CYLINDRICAL_SURFACE == ADVANCED_FACE
ADVANCED_FACE >= 1
ADVANCED_FACE <= 4
CYLINDRICAL_SURFACE > 0
```

- [x] **Step 5: Update old plan and project status**

In `docs/superpowers/plans/2026-05-03-outer-cylinder-uv-cut-topology-implementation.md`, append under the Task 8 diagnostic note:

```markdown
Follow-up CAM-safe seam fix: open end slots that cross the previous seam are now sampled inside `[0, developedLengthMm]`, placed relative to a largest-gap CAM-safe seam, and exported as analytic cylindrical pcurve trims instead of faceted fallback.
```

In `docs/PROJECT_STATUS.md`, add under `## Completed`:

```markdown
- [x] CAM-safe open-slot seam split - SolidWorks `AutoNotch_3` end-open spline slot now exports as bounded OD path and analytic cylindrical STEP instead of faceted fallback.
```

If real manual validation still fails, add under `## In Progress` instead:

```markdown
- [ ] CAM-safe open-slot seam split manual validation - automated tests pass, but real payload still needs investigation: <copy exact warning>.
```

---

## Risk Controls

- **Risk: choosing seam from the open slot breaks side notches.**
  - Control: keep existing side-notch tests and use all cut-path theta samples for largest-gap seam when no open slots exist.

- **Risk: clamping Catmull-Rom samples damages smoothness.**
  - Control: clamp only open-path samples to segment/local and tube-domain bounds. Closed side holes remain unchanged.

- **Risk: an open slot truly consumes the full circumference.**
  - Control: if seam-safe UV span is effectively `2pi`, builder returns a clear warning telling classifier to treat it as through-slot/full-wrap cope instead of silently emitting invalid pcurves.

- **Risk: CAM-safe face is topologically invalid even with seam-safe UV.**
  - Control: keep `BRepCheck_Analyzer`, `BuildCurves3d`, and `SameParameter`; fallback remains available and logs why CAM-safe failed.

- **Risk: real SolidWorks spline has bend-zone compensation error.**
  - Control: keep existing warning `overlaps bend zone ... geometric-only compensation`; this plan only fixes straight OD path bounds and seam topology, not bend-zone material compensation.

---

## Self-Review Checklist

- [ ] Open path JSON `sMinMm/sMaxMm` never leaves `[0, developedLengthMm]`.
- [ ] `AutoNotch_3` remains `endOpenSlot`, not false end-cope.
- [ ] CAM-safe output uses `Geom_CylindricalSurface`.
- [ ] `CYLINDRICAL_SURFACE == ADVANCED_FACE`.
- [ ] No faceted fallback for the real open slot unless a new explicit warning explains why.
- [ ] Existing closed side notch and full-wrap end cope tests still pass.
