# SolidWorks Robust OD Footprint Resolver Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. For this project, the user prefers **Inline Execution** and no subagents unless explicitly re-approved.

**Goal:** Make SolidWorks notch conversion robust when new spline/slot/polygon cut features are added by selecting the best OD laser-path source per feature and isolating CAM-safe side-hole failures.

**Architecture:** TubeCAD will stop using a fixed priority of `cutExtrude` first, `odBoundaryLoops` second, and legacy `boundaryLoops` last. Instead it will build several OD footprint candidates for each SolidWorks notch, score them using geometry quality, mapping quality, point density, and cut topology, then route only the winning candidate into the straight-tube trim model. The CAM-safe OCCT cylinder builder will validate each side-hole independently so one bad UV wire cannot remove unrelated holes or force a faceted fallback.

**Tech Stack:** C++/Qt TubeCAD exporter, SolidWorks 2025 payload JSON (`cutExtrude`, `odBoundaryLoops`, `boundaryLoops`), OCCT analytic cylindrical faces, existing `tubecad_worker.exe`, GoogleTest unit regressions, manual SolidWorks add-in smoke tests.

---

## Current Evidence And Problem Statement

Latest problematic run to reproduce from: `debug_output\solidworks_addin\20260504_193355`.

- Payload exports `notchCount=7`.
- New closed spline side notch is `AutoNotch_7`, SolidWorks feature `Cut-Extrude8`, sketch `Sketch22`.
- `AutoNotch_7` has dense SolidWorks body loops:
  - `boundaryLoops`: 129, 129, 103, 52 points.
  - `odBoundaryLoops`: 129, 294, 201, 129 points.
- The same feature also exports sketch fallback cut intent with only 5 line segments:
  - Warning includes `ExtrudeFeatureData2 contours unavailable; used source sketch fallback with 5 exported segments`.
- Current worker chooses `cutExtrudeOdSection` for `AutoNotch_7`.
- Result diagnostics show `AutoNotch_7: mapped=11, failures=10`.
- CAM-safe builder then emits side-hole invalid warnings and omits multiple holes:
  - `AutoNotch_4`
  - `AutoNotch_7`
  - `AutoNotch_2`
- The resulting STEP remains analytic in some runs, but holes can be omitted or neighboring good notches can be lost.

**Decision:** Add a candidate resolver in the TubeCAD worker. Do not rely on the SolidWorks sketch fallback when it produces too few segments, long chords, mapping failures, or an implausible footprint while dense geometry loops exist. Preserve existing working cases: slot, hex/polygon, closed spline, open spline-to-end, start/end coping, opposite end-open slot, and previous sparse-spline fallback success.

---

## Files And Responsibilities

### New Candidate Resolver

- Create: `src/core/export/OdFootprintCandidateResolver.h`
  - Public types for candidate source, score, diagnostics, and selection result.
  - Public `OdFootprintCandidateResolver::resolve(...)`.
- Create: `src/core/export/OdFootprintCandidateResolver.cpp`
  - Build candidate from `TubeCutExtrudeIntent` via `CutterContourSectionBuilder`.
  - Build candidates from imported `NotchLoop` entries (`odBoundaryLoops` and legacy geometry loops).
  - Classify each candidate with `OuterSurfaceCutClassifier`.
  - Score candidate quality and choose one winner per feature.
  - Reject bad sketch fallback when a dense mapped geometry loop exists.
- Modify: `CMakeLists.txt`
  - Add `src/core/export/OdFootprintCandidateResolver.cpp` and `.h` to main targets.
- Modify: `tests/CMakeLists.txt`
  - Add `../src/core/export/OdFootprintCandidateResolver.cpp` to test target sources.

### Exporter Integration

- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
  - Replace hard-coded cut-extrude loop from lines around `466-590` with resolver selection.
  - Keep `isSingleCircleCutterIntent`, end-touching fallback, and coping guard behavior, but move decisions into candidate scoring where possible.
  - Emit `MappedNotchLoop` diagnostics describing rejected candidates.

### CAM-safe Isolation

- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.h`
  - Add optional per-hole diagnostics to `OuterSurfaceCamSafeCylinderResult`.
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
  - Validate generated UV wire per side notch before adding it to face maker.
  - Try each side hole independently.
  - If one hole invalid, omit only that hole and keep all accepted holes.
  - Log notch id, point count, seam crossing, theta span, and validation failure reason.

### Regression Tests And Diagnostics

- Modify: `tests/Unit/test_straight_notched_export.cpp`
  - Add synthetic regression for `AutoNotch_7` sparse sketch fallback with dense geometry loops.
  - Add candidate-score test for sparse sketch fallback rejection.
  - Add CAM-safe isolation test proving one invalid hole does not drop unrelated valid holes.
- Optionally create: `tests/fixtures/solidworks/20260504_193355_minimal_payload.json`
  - Minimal payload extracted from the real run, only if synthetic setup cannot cover the bug.
- Modify: `docs/PROJECT_STATUS.md`
  - Record plan path, current task, latest known failing run, and manual verification steps.
- Modify or create: `docs/solidworks-tube-payload/robust-od-footprint-resolver.md`
  - Document the final method after implementation passes.

---

## Candidate Priority And Scoring Rules

Each notch feature should produce zero or more `OdFootprintCandidate` records:

```cpp
enum class OdFootprintCandidateSource {
    CutExtrudeOdSection,
    OdBoundaryLoop,
    BoundaryLoop,
    LegacyLoop
};

struct OdFootprintCandidate {
    QString featureKey;
    QString notchId;
    QString sourceLoopId;
    OdFootprintCandidateSource source = OdFootprintCandidateSource::LegacyLoop;
    MaterialNotchLoop materialLoop;
    OuterSurfaceCutResult cutTopology;
    OuterSurfaceLaserPathResult laserPath;
    int sourcePointCount = 0;
    int mappedPointCount = 0;
    int mappingFailureCount = 0;
    double maxSegmentLengthMm = 0.0;
    bool fromSketchFallback = false;
    bool denseGeometryLoopAvailable = false;
    bool valid = false;
    int score = 0;
    QStringList warnings;
};
```

Baseline score:

```text
+100 valid mapped loop with >= 32 material points
+35  source is cutExtrudeOdSection and mappingFailureCount == 0
+30  source is odBoundaryLoop and mappingFailureCount == 0
+20  source is boundaryLoop and mappingFailureCount == 0
+20  cut topology is known and usable
+15  closed side-hole has >= 64 points
+15  open slot/end cope has >= 64 points
-120 mappingFailureCount > 0
-80  sketch fallback and sourcePointCount <= 8
-60  maxSegmentLengthMm > 8.0
-50  cut topology is unknown
-40  source produced fewer than 16 mapped points
+80  dense geometry loop exists while sketch fallback has mapping failures
```

Hard rejection:

```text
reject if mappedPointCount < 3
reject if mappingFailureCount > 0 and another candidate for same feature has mappingFailureCount == 0
reject sketch fallback if sourcePointCount <= 8 and dense geometry loop exists
reject cutExtrudeOdSection if it classifies as closed side-hole but dense end-touching boundary loop classifies as open/end slot
```

Expected route for latest failing case:

```text
AutoNotch_7:
  cutExtrudeOdSection sketch fallback: sourcePointCount=5, mapped=11, failures=10 -> reject
  dense odBoundaryLoop/boundaryLoop: pointCount>=100, failures=0 -> select
```

---

### Task 1: Add Candidate Resolver Types And Build Wiring

**Files:**
- Create: `src/core/export/OdFootprintCandidateResolver.h`
- Create: `src/core/export/OdFootprintCandidateResolver.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`

- [x] **Step 1: Create the resolver header**

Add this public shape. Keep it intentionally small so tests can construct resolver input without needing SolidWorks.

```cpp
#pragma once

#include "CutterContourSectionBuilder.h"
#include "OuterSurfaceCutClassifier.h"
#include "OuterSurfaceLaserPathBuilder.h"

#include <core/occt/RollCageProject.h>

namespace TubeCAD::Export {

enum class OdFootprintCandidateSource {
    CutExtrudeOdSection,
    OdBoundaryLoop,
    BoundaryLoop,
    LegacyLoop
};

QString odFootprintCandidateSourceName(OdFootprintCandidateSource source);

struct OdFootprintCandidate {
    QString featureKey;
    QString notchId;
    QString sourceLoopId;
    OdFootprintCandidateSource source = OdFootprintCandidateSource::LegacyLoop;
    MaterialNotchLoop materialLoop;
    OuterSurfaceCutResult cutTopology;
    OuterSurfaceLaserPathResult laserPath;
    int sourcePointCount = 0;
    int mappedPointCount = 0;
    int mappingFailureCount = 0;
    double maxSegmentLengthMm = 0.0;
    bool fromSketchFallback = false;
    bool denseGeometryLoopAvailable = false;
    bool valid = false;
    int score = 0;
    QStringList warnings;
};

struct OdFootprintResolverInput {
    QString featureKey;
    QString notchId;
    std::optional<TubeCutExtrudeIntent> cutExtrude;
    std::vector<NotchLoop> loops;
    DevelopedCenterline centerline;
    double outerRadiusMm = 0.0;
    double innerRadiusMm = 0.0;
    double developedLengthMm = 0.0;
    int sampleCount = 384;
};

struct OdFootprintResolverResult {
    bool success = false;
    OdFootprintCandidate selected;
    std::vector<OdFootprintCandidate> candidates;
    QStringList warnings;
};

class OdFootprintCandidateResolver {
public:
    OdFootprintResolverResult resolve(const OdFootprintResolverInput& input) const;
};

} // namespace TubeCAD::Export
```

- [x] **Step 2: Add the empty implementation**

Start with source-name helper and a stub that returns a clear warning. Later tasks will fill this in.

```cpp
#include "OdFootprintCandidateResolver.h"

namespace TubeCAD::Export {

QString odFootprintCandidateSourceName(OdFootprintCandidateSource source) {
    switch (source) {
        case OdFootprintCandidateSource::CutExtrudeOdSection:
            return QStringLiteral("cutExtrudeOdSection");
        case OdFootprintCandidateSource::OdBoundaryLoop:
            return QStringLiteral("odBoundaryLoop");
        case OdFootprintCandidateSource::BoundaryLoop:
            return QStringLiteral("boundaryLoop");
        case OdFootprintCandidateSource::LegacyLoop:
            return QStringLiteral("legacyLoop");
    }
    return QStringLiteral("legacyLoop");
}

OdFootprintResolverResult OdFootprintCandidateResolver::resolve(const OdFootprintResolverInput& input) const {
    OdFootprintResolverResult result;
    result.warnings << QStringLiteral("OD footprint resolver has no candidates for %1.").arg(input.featureKey);
    return result;
}

} // namespace TubeCAD::Export
```

- [x] **Step 3: Add files to CMake**

Add `src/core/export/OdFootprintCandidateResolver.cpp` to both source lists that already include `CutterContourSectionBuilder.cpp`.

Add `src/core/export/OdFootprintCandidateResolver.h` to the header list near `StraightNotchedTubeExporter.h`.

Add `../src/core/export/OdFootprintCandidateResolver.cpp` to `tests/CMakeLists.txt` near `CutterContourSectionBuilder.cpp`.

- [x] **Step 4: Build to prove the new file is wired**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
```

Expected: target builds. No behavior change is expected yet.

---

### Task 2: Write Resolver Regression For Sparse Sketch Fallback Versus Dense Geometry Loop

**Files:**
- Modify: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Add a synthetic `AutoNotch_7` regression**

Add a test near the previous sparse fallback regression. The test must model this exact choice:

```cpp
TEST(StraightNotchedTubeExport, odFootprintResolverRejectsSparseSketchFallbackWhenDenseGeometryLoopMaps) {
    RollCageProject project;
    TubeMember tube;
    tube.id = 1;
    tube.outerDiameter = 50.0;
    tube.wallThickness = 2.0;
    tube.explicitCutExtrudes.push_back(makeSparseSplineSketchFallbackCutExtrude(
        QStringLiteral("AutoNotch_7"),
        QStringLiteral("Cut-Extrude8"),
        5));
    tube.notchBoundaryLoops.push_back(makeDenseClosedSideLoop(
        QStringLiteral("AutoNotch_7_loop_1__legacy"),
        128,
        300.0,
        30.0,
        18.0));
    project.tubes.push_back(tube);

    StraightNotchedTubeExporter exporter;
    StraightExportOptions options;
    options.extractNotches = true;
    options.notchReconstructionMode = StraightNotchReconstructionMode::OuterSurfaceLaserPath;
    options.previewGeometryMode = StraightPreviewGeometryMode::OuterSurface;

    const StraightExportResult result = exporter.exportTube(project, 1, options);
    ASSERT_TRUE(result.success) << result.errorMessage;

    const QJsonObject json = straightExportReportToJson(result.report);
    const QJsonArray notches = json.value(QStringLiteral("notches")).toArray();
    const QJsonObject autoNotch7 = findNotchBySourceFeature(notches, QStringLiteral("Cut-Extrude8"));
    EXPECT_NE(autoNotch7.value(QStringLiteral("reconstructionMode")).toString(),
              QStringLiteral("cutExtrudeOdSection"));
    EXPECT_GE(autoNotch7.value(QStringLiteral("materialPointCount")).toInt(), 100);
    EXPECT_EQ(autoNotch7.value(QStringLiteral("mappingFailureCount")).toInt(), 0);
}
```

If helper names differ in the test file, create local helpers with those names in the anonymous namespace:

```cpp
TubeCutExtrudeIntent makeSparseSplineSketchFallbackCutExtrude(
    const QString& notchId,
    const QString& feature,
    int segmentCount);

NotchLoop makeDenseClosedSideLoop(
    const QString& loopId,
    int pointCount,
    double sCenterMm,
    double sSpanMm,
    double thetaSpanMm);
```

- [x] **Step 2: Run the failing test**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
.\build\bin\Release\test_straight_notched_export.exe --gtest_filter=StraightNotchedTubeExport.odFootprintResolverRejectsSparseSketchFallbackWhenDenseGeometryLoopMaps
```

Expected before implementation: FAIL because exporter still selects the sparse sketch fallback or reports too few mapped points.

---

### Task 3: Implement Candidate Building And Scoring

**Files:**
- Modify: `src/core/export/OdFootprintCandidateResolver.cpp`
- Modify: `src/core/export/OdFootprintCandidateResolver.h`

- [x] **Step 1: Add geometry-quality helpers**

Implement these private helpers in an anonymous namespace:

```cpp
double maxMaterialSegmentLength(const MaterialNotchLoop& loop) {
    double maxLength = 0.0;
    for (size_t i = 1; i < loop.materialPoints.size(); ++i) {
        maxLength = std::max(maxLength, loop.materialPoints[i - 1].point.Distance(loop.materialPoints[i].point));
    }
    if (loop.materialPoints.size() > 2) {
        maxLength = std::max(maxLength, loop.materialPoints.back().point.Distance(loop.materialPoints.front().point));
    }
    return maxLength;
}

bool loopMatchesFeature(const NotchLoop& loop, const QString& featureKey) {
    return !featureKey.isEmpty() &&
        (loop.id.compare(featureKey, Qt::CaseInsensitive) == 0 ||
         loop.id.startsWith(featureKey + QStringLiteral("_"), Qt::CaseInsensitive));
}

bool isSketchFallbackIntent(const TubeCutExtrudeIntent& intent) {
    return intent.warning.contains(QStringLiteral("sketch fallback"), Qt::CaseInsensitive);
}

int scoreCandidate(const OdFootprintCandidate& candidate) {
    int score = 0;
    if (candidate.valid && candidate.mappedPointCount >= 32) score += 100;
    if (candidate.source == OdFootprintCandidateSource::CutExtrudeOdSection && candidate.mappingFailureCount == 0) score += 35;
    if (candidate.source == OdFootprintCandidateSource::OdBoundaryLoop && candidate.mappingFailureCount == 0) score += 30;
    if (candidate.source == OdFootprintCandidateSource::BoundaryLoop && candidate.mappingFailureCount == 0) score += 20;
    if (candidate.cutTopology.stats.kind != OuterSurfaceCutKind::Unknown) score += 20;
    if (candidate.mappedPointCount >= 64) score += 15;
    if (candidate.mappingFailureCount > 0) score -= 120;
    if (candidate.fromSketchFallback && candidate.sourcePointCount <= 8) score -= 80;
    if (candidate.maxSegmentLengthMm > 8.0) score -= 60;
    if (candidate.cutTopology.stats.kind == OuterSurfaceCutKind::Unknown) score -= 50;
    if (candidate.mappedPointCount < 16) score -= 40;
    if (candidate.denseGeometryLoopAvailable && candidate.fromSketchFallback && candidate.mappingFailureCount > 0) score -= 80;
    return score;
}
```

- [x] **Step 2: Build cut-extrude candidate**

Use `CutterContourSectionBuilder` first, but do not automatically accept its result.

```cpp
std::optional<OdFootprintCandidate> buildCutExtrudeCandidate(
    const OdFootprintResolverInput& input,
    bool denseGeometryLoopAvailable) {
    if (!input.cutExtrude) {
        return std::nullopt;
    }

    CutterContourSectionInput sectionInput;
    sectionInput.sourceFeature = input.featureKey;
    sectionInput.intent = *input.cutExtrude;
    sectionInput.centerline = input.centerline;
    sectionInput.outerRadiusMm = input.outerRadiusMm;
    sectionInput.developedLengthMm = input.developedLengthMm;
    sectionInput.sampleCount = input.sampleCount;

    CutterContourSectionBuilder builder;
    const CutterContourSectionResult section = builder.build(sectionInput);

    OdFootprintCandidate candidate;
    candidate.featureKey = input.featureKey;
    candidate.notchId = input.notchId;
    candidate.sourceLoopId = input.cutExtrude->notchId;
    candidate.source = OdFootprintCandidateSource::CutExtrudeOdSection;
    candidate.materialLoop = section.outerLoop;
    candidate.sourcePointCount = countIntentSegments(*input.cutExtrude);
    candidate.mappedPointCount = section.mappedPointCount;
    candidate.mappingFailureCount = section.mappingFailureCount;
    candidate.fromSketchFallback = isSketchFallbackIntent(*input.cutExtrude);
    candidate.denseGeometryLoopAvailable = denseGeometryLoopAvailable;
    candidate.warnings = section.warnings;
    candidate.valid = section.success && section.outerLoop.materialPoints.size() >= 3;
    return candidate;
}
```

Use the existing local `countCutterSegments` logic or duplicate it in this resolver as `countIntentSegments`.

- [x] **Step 3: Build imported-loop candidates**

For each matching `NotchLoop`, map it with the same path currently used by `StraightNotchedTubeExporter.cpp` for legacy/body loops. The result must fill:

```cpp
candidate.source = loop.id.contains(QStringLiteral("_od_"), Qt::CaseInsensitive)
    ? OdFootprintCandidateSource::OdBoundaryLoop
    : OdFootprintCandidateSource::BoundaryLoop;
candidate.sourceLoopId = loop.id;
candidate.sourcePointCount = static_cast<int>(loop.bentPoints.size());
candidate.mappingFailureCount = mapped.mappingFailureCount;
candidate.mappedPointCount = static_cast<int>(candidate.materialLoop.materialPoints.size());
candidate.maxSegmentLengthMm = maxMaterialSegmentLength(candidate.materialLoop);
candidate.valid = candidate.mappingFailureCount == 0 && candidate.mappedPointCount >= 3;
```

If the existing mapping code is not reusable, first extract the mapping block from `StraightNotchedTubeExporter.cpp` into a private helper in `StraightNotchedTubeExporter.cpp`, then move it into the resolver only after the test passes.

- [x] **Step 4: Classify and score every candidate**

For each candidate with at least 3 material points:

```cpp
OuterSurfaceCutClassifier classifier;
candidate.cutTopology = classifier.classify({
    input.featureKey,
    candidate.materialLoop,
    input.developedLengthMm,
    input.outerRadiusMm,
    input.innerRadiusMm
});
candidate.warnings += candidate.cutTopology.stats.warnings;
candidate.valid = candidate.valid &&
    candidate.cutTopology.stats.kind != OuterSurfaceCutKind::Unknown &&
    candidate.cutTopology.outerChain.materialPoints.size() >= 3;
candidate.score = scoreCandidate(candidate);
```

- [x] **Step 5: Select winner with hard-rejection rules**

Sort by `score` descending, but reject sparse sketch fallback if a dense zero-failure candidate exists.

```cpp
const auto hasDenseZeroFailure = std::any_of(candidates.begin(), candidates.end(), [](const OdFootprintCandidate& c) {
    return c.source != OdFootprintCandidateSource::CutExtrudeOdSection &&
           c.mappingFailureCount == 0 &&
           c.mappedPointCount >= 64 &&
           c.valid;
});

for (OdFootprintCandidate& candidate : candidates) {
    if (candidate.fromSketchFallback && candidate.sourcePointCount <= 8 && hasDenseZeroFailure) {
        candidate.valid = false;
        candidate.warnings << QStringLiteral(
            "Rejected sparse sketch fallback because dense SolidWorks geometry loop mapped cleanly.");
    }
    if (candidate.mappingFailureCount > 0 && hasDenseZeroFailure) {
        candidate.valid = false;
        candidate.warnings << QStringLiteral(
            "Rejected candidate because another source mapped with zero failures.");
    }
}
```

Expected result for `AutoNotch_7`: selected source is `OdBoundaryLoop` or `BoundaryLoop`, not `CutExtrudeOdSection`.

- [x] **Step 6: Run focused resolver regression**

Run the same command from Task 2.

Expected after implementation: PASS.

---

### Task 4: Route Exporter Through Resolver

**Files:**
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Include the resolver**

Add:

```cpp
#include "OdFootprintCandidateResolver.h"
```

- [x] **Step 2: Replace direct cut-extrude processing**

Replace the current `for (const TubeCutExtrudeIntent& intent : tube->explicitCutExtrudes)` block with:

```cpp
OdFootprintCandidateResolver resolver;
for (const TubeCutExtrudeIntent& intent : tube->explicitCutExtrudes) {
    const QString featureKey = intent.sourceFeature.isEmpty() ? intent.notchId : intent.sourceFeature;
    if (featureKey.isEmpty()) {
        continue;
    }

    OdFootprintResolverInput resolverInput;
    resolverInput.featureKey = featureKey;
    resolverInput.notchId = intent.notchId.isEmpty() ? featureKey : intent.notchId;
    resolverInput.cutExtrude = intent;
    resolverInput.loops = loopsForFeature(loops, featureKey);
    resolverInput.centerline = centerline;
    resolverInput.outerRadiusMm = outerRadiusMm;
    resolverInput.innerRadiusMm = innerRadiusMm;
    resolverInput.developedLengthMm = centerline.totalLengthMm();
    resolverInput.sampleCount = 384;

    const OdFootprintResolverResult resolved = resolver.resolve(resolverInput);
    appendWarnings(result.warnings, resolved.warnings);
    if (!resolved.success) {
        droppedPrimaryFeatures.insert(featureKey);
        continue;
    }

    MappedNotchLoop mapped = mappedLoopFromResolvedCandidate(
        tube->id,
        resolved.selected,
        outerSurfaceLaserPathBuilder,
        result);

    routeMappedLaserPathToTrimInput(
        mapped,
        outerSurfaceTrimInput,
        activeParametricTubeInput,
        result);

    cutSectionFeatures.insert(featureKey);
    acceptedPrimaryFeatures.insert(featureKey);
    report.notches.push_back(mapped);
}
```

Implement `loopsForFeature`, `mappedLoopFromResolvedCandidate`, and `routeMappedLaserPathToTrimInput` as local helpers in `StraightNotchedTubeExporter.cpp` if moving more code would create too much churn.

- [x] **Step 3: Preserve current working guards**

Keep these behaviors:

```text
single circle cut-extrude + dense boundary loop -> use boundary loop for coping/circular OD topology
closed cut-extrude fallback + end-touching boundary loop -> use boundary loop for open/end slot topology
second full-wrap near tube start/end must not overwrite existing startCope/endCope
acceptedPrimaryFeatures prevents duplicate legacy pass for same feature
```

- [x] **Step 4: Add JSON diagnostics for resolver choice**

Each `MappedNotchLoop.warnings` should include readable candidate decisions:

```text
OD footprint candidate Cut-Extrude8/cutExtrudeOdSection rejected: sketch fallback 5 segments, mapping failures 10.
OD footprint candidate Cut-Extrude8/AutoNotch_7_loop_2__legacy selected: score 165, mapped 129, failures 0.
```

If report JSON does not already serialize `warnings`, update `StraightTubeStepWriter.cpp` only if needed.

- [x] **Step 5: Run full straight notch test binary**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
.\build\bin\Release\test_straight_notched_export.exe
```

Expected: all existing straight-notched tests pass, including previous slot/hex/spline/open-slot regressions.

---

### Task 5: Add CAM-safe Side-Hole Isolation Diagnostics

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.h`
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Add diagnostic struct**

Add to header:

```cpp
struct OuterSurfaceCamSafeHoleDiagnostic {
    QString id;
    int pointCount = 0;
    bool seamCrossing = false;
    bool accepted = false;
    QString reason;
};
```

Add to result:

```cpp
std::vector<OuterSurfaceCamSafeHoleDiagnostic> sideHoleDiagnostics;
```

- [x] **Step 2: Validate one hole at a time**

In `OuterSurfaceCamSafeCylinderBuilder.cpp`, replace the current "remove one hole and retry" logic with incremental accepted-hole building:

```cpp
std::vector<std::pair<QString, TopoDS_Wire>> acceptedHoles;
for (const OuterSurfaceLaserPathStats& sideNotch : input.sideNotches) {
    OuterSurfaceCamSafeHoleDiagnostic diagnostic;
    diagnostic.id = sideNotch.id;
    diagnostic.pointCount = static_cast<int>(sideNotch.uvPoints.size());
    diagnostic.seamCrossing = sideHoleUvRange(sideNotch, seamOffset).crossesSeam;

    const TopoDS_Wire holeWire = makeSideHoleWire(sideNotch, diagnostic.id, surface, seamOffset, result.warnings);
    if (holeWire.IsNull()) {
        diagnostic.accepted = false;
        diagnostic.reason = QStringLiteral("wire-build-failed");
        result.sideHoleDiagnostics.push_back(diagnostic);
        continue;
    }

    std::vector<std::pair<QString, TopoDS_Wire>> trial = acceptedHoles;
    trial.emplace_back(diagnostic.id, holeWire);
    const TopoDS_Shape trialShape = makeTrimmedFaceWithSideHoles(surface, outerWire, trial);
    if (validShape(trialShape)) {
        acceptedHoles = std::move(trial);
        candidate = trialShape;
        diagnostic.accepted = true;
        diagnostic.reason = QStringLiteral("accepted");
    } else {
        diagnostic.accepted = false;
        diagnostic.reason = QStringLiteral("invalid-trimmed-face");
        result.warnings << QStringLiteral(
            "CAM-safe side notch %1 invalid as side-hole; omitted only this hole.")
            .arg(diagnostic.id);
    }
    result.sideHoleDiagnostics.push_back(diagnostic);
}
```

Retain the existing band/split fallback, but only for the side-hole that needs seam-safe handling. Do not allow one invalid hole to clear `acceptedHoles`.

- [x] **Step 3: Add regression for one invalid side hole**

Create a test that passes two valid side holes and one intentionally invalid self-crossing or seam-poisoned hole.

Assertions:

```cpp
EXPECT_TRUE(result.camSafe);
EXPECT_GE(result.faceCount, 1);
EXPECT_THAT(result.warnings.join('\n').toStdString(),
            testing::HasSubstr("omitted only this hole"));
EXPECT_TRUE(hasAcceptedHole(result.sideHoleDiagnostics, QStringLiteral("good_side_notch_1")));
EXPECT_TRUE(hasAcceptedHole(result.sideHoleDiagnostics, QStringLiteral("good_side_notch_2")));
EXPECT_FALSE(hasAcceptedHole(result.sideHoleDiagnostics, QStringLiteral("bad_side_notch")));
```

- [x] **Step 4: Run CAM-safe specific tests**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
.\build\bin\Release\test_straight_notched_export.exe --gtest_filter=*CamSafe*:*camSafe*
```

Expected: no fallback to faceted geometry; good holes remain visible even when one hole is rejected.

---

### Task 6: Verify Against Real Payload `20260504_193355`

**Files:**
- Modify only if needed: `tests/Unit/test_tubecad_worker_cli.cpp`
- Read-only verification: `debug_output\solidworks_addin\20260504_193355`

- [x] **Step 1: Run worker on real payload**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;C:/OpenCASCADE/occt-vc144-64/win64/vc14/bin;' + $env:PATH
.\build\bin\Release\tubecad_worker.exe --input debug_output\solidworks_addin\20260504_193355\payload --output debug_output\verify_robust_od_193355 --write-step --write-report
```

Expected:

```text
worker_result.json: success=true
worker_result.json: camSafeStep=true
worker_result.json: previewGeometryMode=camSafeTrimmedCylinder
worker_result.json: previewGeometryFallbackUsed=false
straight.step size should stay analytic-scale, not tens of MB faceted fallback
```

- [x] **Step 2: Inspect selected notch diagnostics**

Run:

```powershell
Get-Content debug_output\verify_robust_od_193355\38.1.SLDPRT_straight.json | Select-String -Pattern "AutoNotch_7|reconstructionMode|mappingFailureCount|candidate|camSafeWarnings" -Context 0,3
```

Expected for `AutoNotch_7`:

```text
reconstructionMode != cutExtrudeOdSection
material/mapped point count >= 100
mappingFailureCount = 0
warning says sparse sketch fallback rejected
```

Expected for existing notches:

```text
start/end coping still present
slot notch still present
hex/polygon notch still present
closed spline notch still present
open spline-to-end notch still present
camSafeWarnings has no unrelated hole omission
```

- [ ] **Step 3: Ask user for manual SolidWorks visual smoke**

The user should run the add-in export from SolidWorks 2025 on the same part and confirm:

```text
straight STEP opens automatically
preview/import body remains offset from the original bent part if enabled
coping at tube end is visible
slot notch is visible
hex notch is visible
closed spline notches are visible
open spline-to-end notch is visible
surface remains smooth analytic, not jagged faceted mesh
```

**2026-05-04 update:** Latest user rerun is `debug_output\solidworks_addin\20260504_204154`. Initial add-in output still omitted `AutoNotch_4`, `AutoNotch_7`, and `AutoNotch_2` from CAM-safe side-hole trims. Root cause was not candidate selection; it was duplicate/equivalent closed side-hole loops poisoning the OCCT inner-wire face build before the seam-safe split-band retention path could succeed. `OuterSurfaceCamSafeCylinderBuilder` now deduplicates equivalent closed side notches in material UV before building CAM-safe faces. Local rerun:

```powershell
.\build\bin\Release\tubecad_worker.exe --input debug_output\solidworks_addin\20260504_204154\payload --output debug_output\verify_latest_204154_dedupe --write-step --write-report
```

Result: `success=true`, `camSafeStep=true`, `previewGeometryMode=camSafeTrimmedCylinder`, `camSafeFaceCount=2`, `camSafeCylindricalSurfaceCount=2`, no `CAM-safe side notch ... omitted only this hole` warnings, STEP `4.1 MB`. Manual SolidWorks visual smoke is still required after the updated worker is used by the add-in.

---

### Task 7: Optional Add-in Spline Tessellation Upgrade

**Files:**
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/PayloadExportService.cs`
- Modify: `docs/solidworks-tube-payload/payload-schema.md`
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/README.md`

This is not required to fix the worker route if Task 1-6 pass. Do this only if SolidWorks keeps exporting sparse sketch fallback for many new spline notches and the worker lacks dense body loops.

- [ ] **Step 1: Add adaptive spline sampling in the add-in**

When an `ISketchSegment` is a spline, do not serialize only `GetPoints2()` control/end points. Sample the curve by chord tolerance and angle tolerance.

Payload intent:

```json
{
  "type": "spline",
  "sampledPointCount": 64,
  "source": "adaptiveCurveSampling",
  "points": [
    { "x": 0.0, "y": 0.0, "z": 0.0 }
  ]
}
```

- [ ] **Step 2: Add export diagnostics**

Log:

```text
feature=Cut-Extrude8 sketch=Sketch22 segment=spline rawGetPoints2=5 adaptiveSampled=96 toleranceMm=0.25
```

- [ ] **Step 3: Manual SolidWorks rebuild and smoke**

Build:

```powershell
& 'C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe' tools\solidworks-addin\TubeCAD.SolidWorksAddin\TubeCAD.SolidWorksAddin.csproj /p:Configuration=Release /p:Platform=AnyCPU /p:RegisterForComInterop=false /v:minimal
```

Then copy the DLL/config to the COM-registered `ReleaseCutterIntent1` folder if the registry still points there.

Expected: payload no longer reports 5-point spline fallback for normal closed spline cuts.

---

## Verification Matrix

Run before claiming complete:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export tubecad_worker -- /m:1 /v:minimal
.\build\bin\Release\test_straight_notched_export.exe
.\build\bin\Release\tubecad_worker.exe --input debug_output\solidworks_addin\20260504_193355\payload --output debug_output\verify_robust_od_193355 --write-step --write-report
```

Manual SolidWorks 2025 verification is still required because the real add-in payload depends on the active SolidWorks document and COM API behavior.

---

## Self-Review Checklist

- [ ] Plan covers root cause: sketch fallback can be sparse and unreliable.
- [ ] Plan preserves existing working cases: coping, slot, hex, closed spline, open spline-to-end.
- [x] Plan prevents one invalid CAM-safe side hole from removing other holes.
- [x] Plan includes real payload verification for `20260504_193355` and latest `20260504_204154`.
- [ ] Plan keeps add-in spline tessellation as optional later work, not a blocker for worker robustness.
- [ ] Plan avoids destructive commands and does not require network access.
