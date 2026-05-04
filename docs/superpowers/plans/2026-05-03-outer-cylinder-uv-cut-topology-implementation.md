# Outer Cylinder UV Cut Topology Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. Do not spawn parallel subagents unless the user explicitly re-approves it; this project has had Codex stability issues with many subagents.

**Goal:** Replace loop-count notch heuristics with OD-only cylindrical UV cut topology so TubeCAD can export smooth CAM-safe straight STEP for closed side notches, end copes, open slots to one end, and through slots.

**Architecture:** Keep SolidWorks macro extraction as raw evidence only: boundary loops are projected to material coordinates, then an OD-only classifier extracts laser chains and classifies how each chain interacts with the cylinder domain boundary. `OuterSurfaceLaserPathBuilder` becomes responsible for stable closed/open path sampling, and `OuterSurfaceCamSafeCylinderBuilder` becomes responsible for building one or more analytic cylindrical trimmed faces from UV arrangements instead of assuming all side cuts are closed holes.

**Tech Stack:** C++17, Qt JSON, OpenCASCADE 7.9 under `C:\OpenCASCADE`, OCCT `Geom_CylindricalSurface`, 2D pcurves, `BRepBuilderAPI_MakeFace`, `TopoDS_Compound`, `BRepCheck_Analyzer`, Release-only CMake/MSBuild with GLEW workaround.

---

## Context

The current pipeline works for simple cases:

- `AutoNotch_1`: full-wrap near-end cope.
- `AutoNotch_2`: closed side notch.
- CAM-safe STEP: `CYLINDRICAL_SURFACE=1`, `ADVANCED_FACE=1`.

The new failing case is `AutoNotch_3` from `Cut-Extrude2`, a spline-based open slot on the body that runs to an end face.

Current bad log evidence from `debug_output\38.1.SLDPRT_straight.json`:

- `AutoNotch_3_loop_1` has only one mixed loop.
- It contains OD, ID, end-face, and cut-face points in one sequence.
- `NotchBoundaryClassifier` classifies the same mixed loop as both inner/outer candidate indirectly.
- Exporter treats it as `outerSurfaceLaserPathEndCope`.
- `maxSegmentLengthMm = 33.53`, which is a bad seam/wrap jump.
- `developedPoints.sMax = 303.42` while `developedLengthMm = 291.11`.
- `thetaMin = -9.72 rad`, proving unwrap continuity is wrong.

The fix must not special-case `AutoNotch_3`. It must operate on the cylindrical material domain.

---

## Build And Test Commands

Use this for every focused verification:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
```

Payload reader regression:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_solidworks_tube_payload -- /m:1 /v:minimal
ctest --test-dir build -C Release -R SolidWorksTubePayloadTest --output-on-failure
```

Final app build:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
```

Manual real-payload validation after each exporter change:

```powershell
$j = Get-Content debug_output\38.1.SLDPRT_straight.json -Raw | ConvertFrom-Json
$j.previewGeometryMode
$j.camSafeStep
$j.camSafeFaceCount
$j.camSafeCylindricalSurfaceCount
$j.notches | Select id,sourceFeature,reconstructionMode,booleanCutSucceeded,
    @{n='kind';e={$_.outerSurfaceCut.kind}},
    @{n='sampled';e={$_.laserPath.sampledPointCount}},
    @{n='maxSeg';e={$_.laserPath.maxSegmentLengthMm}},
    @{n='sMin';e={$_.laserPath.sMinMm}},
    @{n='sMax';e={$_.laserPath.sMaxMm}},
    @{n='warnings';e={$_.warnings -join ';'}}
```

Expected for `AutoNotch_3` after this plan:

- No `outerSurfaceLaserPathEndCope` mode unless the cut is truly full-wrap.
- `outerSurfaceCut.kind = endOpenSlot` or equivalent.
- `laserPath.maxSegmentLengthMm < 2.0`.
- All developed `s` points are clamped to `0 <= s <= developedLengthMm`.
- CAM-safe output remains analytic cylindrical: `cylindricalSurfaceCount == faceCount`.

---

## Files And Responsibilities

- Create: `src/core/export/OuterSurfaceCutTopology.h`
  - Public topology types for OD-only cut classification and UV-domain build inputs.
- Create: `src/core/export/OuterSurfaceCutTopology.cpp`
  - Extract OD-only chains from mixed material loops, classify closed/open/through cuts, compute diagnostics.
- Modify: `src/core/export/StraightExportTypes.h`
  - Add reportable `OuterSurfaceCutStats`, topology kind, open/closed path bounds, dropped-point counts.
- Modify: `src/core/export/StraightTubeStepWriter.cpp`
  - Serialize cut-topology diagnostics into per-notch JSON.
- Modify: `src/core/export/OuterSurfaceLaserPathBuilder.h`
  - Preserve current API but make `closed=false` a first-class contract.
- Modify: `src/core/export/OuterSurfaceLaserPathBuilder.cpp`
  - Fix open-chain sampling, seam unwrap, bounds, and max segment diagnostics.
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.h`
  - Add start/end open slots and through-slot region inputs.
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
  - Build trimmed cylindrical faces from closed holes plus open boundary cuts; allow low-face multi-face output.
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
  - Route notches through OD-only topology before legacy/end-cope heuristics.
- Modify: `CMakeLists.txt`
  - Add new topology source to app target.
- Modify: `tests/CMakeLists.txt`
  - Add new topology source to focused test target.
- Modify: `tests/Unit/test_straight_notched_export.cpp`
  - Add tests for mixed-loop extraction, open path sampling, CAM-safe open slot, through-slot split, and regression of existing cases.
- Modify: `docs/solidworks-tube-payload/cam-safe-single-trimmed-cylinder-method.md`
  - Document that CAM-safe output may be low-face multi-face, not always one face.
- Modify: `docs/solidworks-tube-payload/outer-surface-laser-path-method.md`
  - Document OD-only topology and why wall thickness/cut-face points are dropped.
- Modify: `docs/PROJECT_STATUS.md`
  - Record the new topology method and real-payload validation status.

---

### Task 1: Add Reportable OD Cut Topology Types

**Files:**
- Modify: `src/core/export/StraightExportTypes.h`
- Modify: `src/core/export/StraightTubeStepWriter.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing JSON serialization test**

Add before `main()` in `tests/Unit/test_straight_notched_export.cpp`:

```cpp
static int testStraightReportSerializesOuterSurfaceCutDiagnostics() {
    using namespace TubeCAD::Export;

    StraightTubeReport report;
    report.tubeId = 42;
    report.tubeName = QStringLiteral("CutTopologyReport");
    report.outerDiameterMm = 38.1;
    report.wallThicknessMm = 2.0;
    report.developedLengthMm = 291.0;

    MappedNotchLoop notch;
    notch.id = QStringLiteral("AutoNotch_3_loop_1");
    notch.sourceFeature = QStringLiteral("AutoNotch_3");
    notch.reconstructionMode = QStringLiteral("outerSurfaceOpenBoundarySlot");
    notch.outerSurfaceCut.kind = OuterSurfaceCutKind::EndOpenSlot;
    notch.outerSurfaceCut.touchesEnd = true;
    notch.outerSurfaceCut.outerCandidatePointCount = 13;
    notch.outerSurfaceCut.droppedPointCount = 27;
    notch.outerSurfaceCut.sMinMm = 178.0;
    notch.outerSurfaceCut.sMaxMm = 291.0;
    notch.outerSurfaceCut.thetaSpanRad = 2.3;
    report.notches.push_back(notch);

    const QJsonObject json = report.toJson();
    const QJsonObject cut = json.value(QStringLiteral("notches"))
        .toArray().at(0).toObject()
        .value(QStringLiteral("outerSurfaceCut")).toObject();

    EXPECT_EQ(cut.value(QStringLiteral("kind")).toString(), QStringLiteral("endOpenSlot"));
    EXPECT_TRUE(cut.value(QStringLiteral("touchesEnd")).toBool());
    EXPECT_EQ(cut.value(QStringLiteral("outerCandidatePointCount")).toInt(), 13);
    EXPECT_EQ(cut.value(QStringLiteral("droppedPointCount")).toInt(), 27);
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testStraightReportSerializesOuterSurfaceCutDiagnostics(), 0);
```

- [x] **Step 2: Verify RED**

Run focused test.

Expected: compile fails because `OuterSurfaceCutKind` and `MappedNotchLoop::outerSurfaceCut` do not exist.

- [x] **Step 3: Add topology stats types**

In `src/core/export/StraightExportTypes.h`, after `OuterSurfaceLaserPathStats`, add:

```cpp
enum class OuterSurfaceCutKind {
    Unknown,
    ClosedSideHole,
    StartOpenSlot,
    EndOpenSlot,
    ThroughSlot,
    FullWrapStartCope,
    FullWrapEndCope
};

inline QString outerSurfaceCutKindName(OuterSurfaceCutKind kind) {
    switch (kind) {
        case OuterSurfaceCutKind::ClosedSideHole:
            return QStringLiteral("closedSideHole");
        case OuterSurfaceCutKind::StartOpenSlot:
            return QStringLiteral("startOpenSlot");
        case OuterSurfaceCutKind::EndOpenSlot:
            return QStringLiteral("endOpenSlot");
        case OuterSurfaceCutKind::ThroughSlot:
            return QStringLiteral("throughSlot");
        case OuterSurfaceCutKind::FullWrapStartCope:
            return QStringLiteral("fullWrapStartCope");
        case OuterSurfaceCutKind::FullWrapEndCope:
            return QStringLiteral("fullWrapEndCope");
        case OuterSurfaceCutKind::Unknown:
            return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

struct OuterSurfaceCutStats {
    OuterSurfaceCutKind kind=OuterSurfaceCutKind::Unknown;
    bool touchesStart=false;
    bool touchesEnd=false;
    bool isClosed=false;
    bool usesOuterSurfaceOnly=false;
    int sourcePointCount=0;
    int outerCandidatePointCount=0;
    int droppedPointCount=0;
    int chainCount=0;
    double sMinMm=0.0;
    double sMaxMm=0.0;
    double thetaMinRad=0.0;
    double thetaMaxRad=0.0;
    double thetaSpanRad=0.0;
    double maxSourceSegmentLengthMm=0.0;
    QStringList warnings;
};
```

In `MappedNotchLoop`, add after `laserPath`:

```cpp
OuterSurfaceCutStats outerSurfaceCut;
```

- [x] **Step 4: Serialize diagnostics**

In `src/core/export/StraightTubeStepWriter.cpp`, add helper near other JSON helpers:

```cpp
QJsonObject outerSurfaceCutStatsToJson(const OuterSurfaceCutStats& stats) {
    QJsonObject object;
    object.insert(QStringLiteral("kind"), outerSurfaceCutKindName(stats.kind));
    object.insert(QStringLiteral("touchesStart"), stats.touchesStart);
    object.insert(QStringLiteral("touchesEnd"), stats.touchesEnd);
    object.insert(QStringLiteral("isClosed"), stats.isClosed);
    object.insert(QStringLiteral("usesOuterSurfaceOnly"), stats.usesOuterSurfaceOnly);
    object.insert(QStringLiteral("sourcePointCount"), stats.sourcePointCount);
    object.insert(QStringLiteral("outerCandidatePointCount"), stats.outerCandidatePointCount);
    object.insert(QStringLiteral("droppedPointCount"), stats.droppedPointCount);
    object.insert(QStringLiteral("chainCount"), stats.chainCount);
    object.insert(QStringLiteral("sMinMm"), stats.sMinMm);
    object.insert(QStringLiteral("sMaxMm"), stats.sMaxMm);
    object.insert(QStringLiteral("thetaMinRad"), stats.thetaMinRad);
    object.insert(QStringLiteral("thetaMaxRad"), stats.thetaMaxRad);
    object.insert(QStringLiteral("thetaSpanRad"), stats.thetaSpanRad);
    object.insert(QStringLiteral("maxSourceSegmentLengthMm"), stats.maxSourceSegmentLengthMm);
    object.insert(QStringLiteral("warnings"), stringListToJson(stats.warnings));
    return object;
}
```

In `mappedNotchToJson(...)`, insert:

```cpp
object.insert(QStringLiteral("outerSurfaceCut"), outerSurfaceCutStatsToJson(notch.outerSurfaceCut));
```

- [x] **Step 5: Verify GREEN**

Run focused test.

Expected: serialization test passes.

---

### Task 2: Create OD-Only Cut Topology Classifier

**Files:**
- Create: `src/core/export/OuterSurfaceCutTopology.h`
- Create: `src/core/export/OuterSurfaceCutTopology.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing mixed-loop classification test**

Add include:

```cpp
#include <core/export/OuterSurfaceCutTopology.h>
```

Add helper:

```cpp
static MaterialPoint mp(double s, double theta, double r) {
    MaterialPoint p;
    p.sMm = s;
    p.thetaRad = theta;
    p.radiusMm = r;
    return p;
}
```

Add test:

```cpp
static int testOuterSurfaceCutClassifierExtractsEndOpenSlotFromMixedLoop() {
    using namespace TubeCAD::Export;

    MaterialNotchLoop mixed;
    mixed.id = QStringLiteral("AutoNotch_3_loop_1");
    mixed.sourceFeature = QStringLiteral("AutoNotch_3");
    mixed.materialPoints = {
        mp(291.0, -0.10, 17.05),
        mp(270.0,  0.10, 17.05),
        mp(250.0,  0.20, 17.05),
        mp(291.0,  2.90, 17.05),
        mp(291.0,  2.94, 18.00),
        mp(291.0, -0.10, 19.05),
        mp(270.0,  0.11, 19.05),
        mp(249.0,  0.20, 19.05),
        mp(228.0,  0.19, 19.05),
        mp(207.0,  0.07, 19.05),
        mp(187.0, -0.23, 19.05),
        mp(178.0, -1.08, 19.05),
        mp(193.0, -1.87, 19.05),
        mp(210.0, -2.49, 19.05),
        mp(229.0, -2.95, 19.05),
        mp(249.0,  3.06, 19.05),
        mp(270.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05)
    };

    OuterSurfaceCutClassifier classifier;
    const OuterSurfaceCutInput input{
        QStringLiteral("AutoNotch_3"),
        mixed,
        291.0,
        19.05,
        17.05
    };
    const OuterSurfaceCutResult result = classifier.classify(input);

    EXPECT_EQ(result.stats.kind, OuterSurfaceCutKind::EndOpenSlot);
    EXPECT_TRUE(result.stats.touchesEnd);
    EXPECT_TRUE(!result.stats.touchesStart);
    EXPECT_TRUE(!result.stats.isClosed);
    EXPECT_TRUE(result.stats.outerCandidatePointCount >= 10);
    EXPECT_TRUE(result.stats.droppedPointCount >= 4);
    EXPECT_TRUE(result.outerChain.materialPoints.size() >= 10);
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testOuterSurfaceCutClassifierExtractsEndOpenSlotFromMixedLoop(), 0);
```

- [x] **Step 2: Verify RED**

Run focused test.

Expected: compile fails because `OuterSurfaceCutTopology.h` does not exist.

- [x] **Step 3: Add classifier API**

Create `src/core/export/OuterSurfaceCutTopology.h`:

```cpp
#pragma once

#include "StraightExportTypes.h"

namespace TubeCAD::Export {

struct OuterSurfaceCutInput {
    QString sourceFeature;
    MaterialNotchLoop sourceLoop;
    double developedLengthMm=0.0;
    double outerRadiusMm=0.0;
    double innerRadiusMm=0.0;
};

struct OuterSurfaceCutResult {
    MaterialNotchLoop outerChain;
    OuterSurfaceCutStats stats;
};

class OuterSurfaceCutClassifier {
public:
    OuterSurfaceCutResult classify(const OuterSurfaceCutInput& input) const;
};

} // namespace TubeCAD::Export
```

- [x] **Step 4: Implement minimal classifier**

Create `src/core/export/OuterSurfaceCutTopology.cpp`:

```cpp
#include "OuterSurfaceCutTopology.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace TubeCAD::Export {
namespace {

constexpr double kOuterRadiusToleranceMm = 0.75;
constexpr double kEndTouchToleranceMm = 2.0;

double normalizeTheta(double theta) {
    constexpr double twoPi = 6.28318530717958647692;
    while (theta < -3.14159265358979323846) theta += twoPi;
    while (theta > 3.14159265358979323846) theta -= twoPi;
    return theta;
}

void updateBounds(OuterSurfaceCutResult& result) {
    if (result.outerChain.materialPoints.empty()) return;
    result.stats.sMinMm = std::numeric_limits<double>::max();
    result.stats.sMaxMm = -std::numeric_limits<double>::max();
    result.stats.thetaMinRad = std::numeric_limits<double>::max();
    result.stats.thetaMaxRad = -std::numeric_limits<double>::max();
    for (const MaterialPoint& p : result.outerChain.materialPoints) {
        result.stats.sMinMm = std::min(result.stats.sMinMm, p.sMm);
        result.stats.sMaxMm = std::max(result.stats.sMaxMm, p.sMm);
        result.stats.thetaMinRad = std::min(result.stats.thetaMinRad, p.thetaRad);
        result.stats.thetaMaxRad = std::max(result.stats.thetaMaxRad, p.thetaRad);
    }
    result.stats.thetaSpanRad = result.stats.thetaMaxRad - result.stats.thetaMinRad;
}

} // namespace

OuterSurfaceCutResult OuterSurfaceCutClassifier::classify(const OuterSurfaceCutInput& input) const {
    OuterSurfaceCutResult result;
    result.outerChain.id = input.sourceLoop.id;
    result.outerChain.sourceFeature = input.sourceFeature;
    result.outerChain.role = NotchLoopRole::Outer;
    result.stats.sourcePointCount = static_cast<int>(input.sourceLoop.materialPoints.size());
    result.stats.usesOuterSurfaceOnly = true;

    for (MaterialPoint p : input.sourceLoop.materialPoints) {
        if (std::abs(p.radiusMm - input.outerRadiusMm) <= kOuterRadiusToleranceMm) {
            p.radiusMm = input.outerRadiusMm;
            p.thetaRad = normalizeTheta(p.thetaRad);
            result.outerChain.materialPoints.push_back(p);
        }
    }

    result.stats.outerCandidatePointCount = static_cast<int>(result.outerChain.materialPoints.size());
    result.stats.droppedPointCount = result.stats.sourcePointCount - result.stats.outerCandidatePointCount;
    result.stats.chainCount = result.outerChain.materialPoints.empty() ? 0 : 1;
    updateBounds(result);

    result.stats.touchesStart = result.stats.outerCandidatePointCount > 0 && result.stats.sMinMm <= kEndTouchToleranceMm;
    result.stats.touchesEnd = result.stats.outerCandidatePointCount > 0 &&
        input.developedLengthMm - result.stats.sMaxMm <= kEndTouchToleranceMm;
    result.stats.isClosed = !result.stats.touchesStart && !result.stats.touchesEnd;

    if (result.stats.touchesStart && result.stats.touchesEnd) {
        result.stats.kind = OuterSurfaceCutKind::ThroughSlot;
    } else if (result.stats.touchesStart) {
        result.stats.kind = OuterSurfaceCutKind::StartOpenSlot;
    } else if (result.stats.touchesEnd) {
        result.stats.kind = OuterSurfaceCutKind::EndOpenSlot;
    } else {
        result.stats.kind = OuterSurfaceCutKind::ClosedSideHole;
        result.stats.isClosed = true;
    }

    if (result.stats.outerCandidatePointCount < 3) {
        result.stats.kind = OuterSurfaceCutKind::Unknown;
        result.stats.warnings << QStringLiteral("OD-only cut classifier found fewer than three outer-surface points.");
    }
    return result;
}

} // namespace TubeCAD::Export
```

- [x] **Step 5: Wire build files**

Add `src/core/export/OuterSurfaceCutTopology.cpp` beside other export sources in `CMakeLists.txt`.

Add `../src/core/export/OuterSurfaceCutTopology.cpp` to the `test_straight_notched_export` source list in `tests/CMakeLists.txt`.

- [x] **Step 6: Verify GREEN**

Run focused test.

Expected: mixed-loop test passes.

---

### Task 3: Make Open Laser Path Sampling Correct

**Files:**
- Modify: `src/core/export/OuterSurfaceLaserPathBuilder.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing open-chain sampling test**

Add before `main()`:

```cpp
static int testOuterSurfaceLaserPathBuilderSamplesOpenChainWithoutWrapJump() {
    using namespace TubeCAD::Export;

    MaterialNotchLoop chain;
    chain.id = QStringLiteral("OpenEndSlot");
    chain.role = NotchLoopRole::Outer;
    chain.materialPoints = {
        mp(291.0, -0.10, 19.05),
        mp(270.0,  0.10, 19.05),
        mp(230.0,  0.20, 19.05),
        mp(190.0, -0.30, 19.05),
        mp(178.0, -1.10, 19.05),
        mp(193.0, -1.90, 19.05),
        mp(230.0, -2.95, 19.05),
        mp(270.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05)
    };

    OuterSurfaceLaserPathInput input;
    input.id = QStringLiteral("OpenEndSlot");
    input.outerLoop = chain;
    input.outerRadiusMm = 19.05;
    input.sampleCount = 128;
    input.closed = false;

    OuterSurfaceLaserPathBuilder builder;
    const OuterSurfaceLaserPathResult result = builder.build(input);

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(!result.path.isClosed);
    EXPECT_TRUE(result.path.sampledPointCount == 128);
    EXPECT_TRUE(result.path.maxSegmentLengthMm < 5.0);
    EXPECT_NEAR(result.path.developedPoints.front().sMm, 291.0, 1.0);
    EXPECT_NEAR(result.path.developedPoints.back().sMm, 291.0, 1.0);
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testOuterSurfaceLaserPathBuilderSamplesOpenChainWithoutWrapJump(), 0);
```

- [x] **Step 2: Verify RED**

Run focused test.

Expected: fails because current Catmull-Rom code uses modulo neighbors even for `closed=false`, which can create wrap jumps.

- [x] **Step 3: Implement open-chain sampling**

In `OuterSurfaceLaserPathBuilder.cpp`, replace neighbor indexing inside the sampling loop with:

```cpp
auto clampIndex = [n](int index) {
    return std::max(0, std::min(n - 1, index));
};

const int segmentCount = input.closed ? n : n - 1;
const int sampleCount = std::max(input.sampleCount, input.closed ? n : n * 2);
for (int i = 0; i < sampleCount; ++i) {
    const double denom = input.closed
        ? static_cast<double>(sampleCount)
        : static_cast<double>(sampleCount - 1);
    const double u = input.closed
        ? static_cast<double>(i) * static_cast<double>(n) / static_cast<double>(sampleCount)
        : static_cast<double>(i) * static_cast<double>(segmentCount) / denom;
    const int i1 = input.closed
        ? static_cast<int>(std::floor(u)) % n
        : std::min(static_cast<int>(std::floor(u)), n - 2);
    const double t = u - std::floor(u);
    const int i0 = input.closed ? (i1 - 1 + n) % n : clampIndex(i1 - 1);
    const int i2 = input.closed ? (i1 + 1) % n : clampIndex(i1 + 1);
    const int i3 = input.closed ? (i1 + 2) % n : clampIndex(i1 + 2);
    MaterialPoint p0 = points[i0];
    MaterialPoint p1 = points[i1];
    MaterialPoint p2 = points[i2];
    MaterialPoint p3 = points[i3];
    p0.thetaRad = unwrapNear(p0.thetaRad, p1.thetaRad);
    p2.thetaRad = unwrapNear(p2.thetaRad, p1.thetaRad);
    p3.thetaRad = unwrapNear(p3.thetaRad, p2.thetaRad);
    const MaterialPoint sampled = catmullRom(p0, p1, p2, p3, t, input.outerRadiusMm);
    result.path.developedPoints.push_back(sampled);
    result.path.straightPoints.push_back(straightPointAt(sampled, input.outerRadiusMm));
}
```

Also set bounds in the result:

```cpp
result.path.sMinMm = std::numeric_limits<double>::max();
result.path.sMaxMm = -std::numeric_limits<double>::max();
for (const MaterialPoint& p : result.path.developedPoints) {
    result.path.sMinMm = std::min(result.path.sMinMm, p.sMm);
    result.path.sMaxMm = std::max(result.path.sMaxMm, p.sMm);
}
```

If `OuterSurfaceLaserPathStats` does not yet have `sMinMm/sMaxMm`, add:

```cpp
double sMinMm=0;
double sMaxMm=0;
double thetaMinRad=0;
double thetaMaxRad=0;
```

and serialize them in `StraightTubeStepWriter.cpp`.

- [x] **Step 4: Verify GREEN**

Run focused test.

Expected: open-chain test passes and existing closed-notch tests still pass.

---

### Task 4: Route Exporter Through OD-Only Topology

**Files:**
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Modify: `src/core/export/OuterSurfaceTrimmedTubeBuilder.h`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing exporter routing test**

Add before `main()`:

```cpp
static int testExporterRoutesMixedOpenSlotToOuterSurfaceOpenBoundary() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 301;
    tube.name = QStringLiteral("OpenSlotTube");
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(291, 0, 0);
    tube.builderSegments.push_back(line);

    TubeNotchBoundaryLoop loop;
    loop.id = QStringLiteral("AutoNotch_3_loop_1");
    loop.sourceFeature = QStringLiteral("AutoNotch_3");
    auto add = [&](double s, double theta, double r) {
        loop.points.push_back(gp_Pnt(s, r * std::cos(theta), r * std::sin(theta)));
    };
    add(291.0, -0.10, 17.05);
    add(270.0,  0.10, 17.05);
    add(291.0,  2.90, 17.05);
    add(291.0, -0.10, 19.05);
    add(270.0,  0.11, 19.05);
    add(230.0,  0.19, 19.05);
    add(187.0, -0.23, 19.05);
    add(178.0, -1.08, 19.05);
    add(193.0, -1.87, 19.05);
    add(230.0, -2.95, 19.05);
    add(270.0,  2.94, 19.05);
    add(291.0,  2.94, 19.05);
    tube.explicitNotchLoops.push_back(loop);

    RollCageProject project;
    project.tubes.push_back(tube);
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    StraightNotchedTubeExporter exporter;
    StraightExportOptions options;
    options.writeStep = true;
    options.writeReport = true;
    options.notchReconstructionMode = StraightNotchReconstructionMode::OuterSurfaceLaserPath;

    const QString basePath = dir.path() + QStringLiteral("/open_slot");
    StraightExportResult result = exporter.exportTube(project, 301, basePath, options);
    EXPECT_TRUE(result.success);

    QFile reportFile(basePath + QStringLiteral(".json"));
    EXPECT_TRUE(reportFile.open(QIODevice::ReadOnly));
    const QJsonDocument document = QJsonDocument::fromJson(reportFile.readAll());
    EXPECT_TRUE(document.isObject());
    const QJsonArray notches = document.object().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 1);
    const QJsonObject notch = notches.at(0).toObject();
    const QJsonObject cut = notch.value(QStringLiteral("outerSurfaceCut")).toObject();
    EXPECT_EQ(cut.value(QStringLiteral("kind")).toString(), QStringLiteral("endOpenSlot"));
    EXPECT_EQ(notch.value(QStringLiteral("reconstructionMode")).toString(),
              QStringLiteral("outerSurfaceOpenBoundarySlot"));
    EXPECT_TRUE(notch.value(QStringLiteral("laserPath")).toObject()
                    .value(QStringLiteral("maxSegmentLengthMm")).toDouble() < 5.0);
    return 0;
}
```

- [x] **Step 2: Verify RED**

Run focused test.

Expected: current exporter routes mixed loop as `outerSurfaceLaserPathEndCope` or fails the new kind assertion.

- [x] **Step 3: Add OD topology routing**

In `StraightNotchedTubeExporter.cpp`, after `mapped.materialPoints` are built and before `classifyParametricEndCope(...)`, add:

```cpp
OuterSurfaceCutClassifier cutClassifier;
if (!mapped.materialPoints.empty()) {
    MaterialNotchLoop sourceMaterialLoop;
    sourceMaterialLoop.id = mapped.id;
    sourceMaterialLoop.sourceFeature = mapped.sourceFeature;
    sourceMaterialLoop.role = NotchLoopRole::Unknown;
    sourceMaterialLoop.bentPoints = mapped.bentPoints;
    sourceMaterialLoop.materialPoints = mapped.materialPoints;

    const OuterSurfaceCutResult cutTopology = cutClassifier.classify({
        mapped.sourceFeature.isEmpty() ? mapped.id : mapped.sourceFeature,
        sourceMaterialLoop,
        centerline.totalLengthMm(),
        outerRadiusMm,
        innerRadiusMm
    });
    mapped.outerSurfaceCut = cutTopology.stats;
    mapped.warnings += cutTopology.stats.warnings;

    if (cutTopology.stats.kind == OuterSurfaceCutKind::ClosedSideHole ||
        cutTopology.stats.kind == OuterSurfaceCutKind::StartOpenSlot ||
        cutTopology.stats.kind == OuterSurfaceCutKind::EndOpenSlot ||
        cutTopology.stats.kind == OuterSurfaceCutKind::ThroughSlot) {
        mapped.outerMaterialLoop = cutTopology.outerChain;
    }
}
```

Move this before old `parametricEndCopeSide` logic so mixed single loops do not reuse the old inner/outer heuristic.

- [x] **Step 4: Route open kinds**

Still in `StraightNotchedTubeExporter.cpp`, before `classifyParametricEndCope(...)`, add:

```cpp
const bool openBoundaryCut =
    mapped.outerSurfaceCut.kind == OuterSurfaceCutKind::StartOpenSlot ||
    mapped.outerSurfaceCut.kind == OuterSurfaceCutKind::EndOpenSlot ||
    mapped.outerSurfaceCut.kind == OuterSurfaceCutKind::ThroughSlot;

if (openBoundaryCut && mapped.outerMaterialLoop &&
    options.notchReconstructionMode == StraightNotchReconstructionMode::OuterSurfaceLaserPath) {
    OuterSurfaceLaserPathInput input;
    input.id = mapped.sourceFeature.isEmpty() ? mapped.id : mapped.sourceFeature;
    input.outerLoop = *mapped.outerMaterialLoop;
    input.outerRadiusMm = outerRadiusMm;
    input.sampleCount = 384;
    input.closed = false;
    const OuterSurfaceLaserPathResult laserResult = outerSurfaceLaserPathBuilder.build(input);

    mapped.reconstructionMode = QStringLiteral("outerSurfaceOpenBoundarySlot");
    mapped.laserPath = laserResult.path;
    mapped.laserPath.ignoredInnerLoop = true;
    mapped.cutWarnings = laserResult.warnings;
    appendWarnings(result.warnings, laserResult.warnings);
    mapped.cutToolCreated = laserResult.warnings.isEmpty();
    mapped.booleanCutSucceeded = laserResult.warnings.isEmpty();

    if (mapped.outerSurfaceCut.kind == OuterSurfaceCutKind::StartOpenSlot) {
        outerSurfaceTrimInput.startOpenSlots.push_back(mapped.laserPath);
    } else if (mapped.outerSurfaceCut.kind == OuterSurfaceCutKind::EndOpenSlot) {
        outerSurfaceTrimInput.endOpenSlots.push_back(mapped.laserPath);
    } else {
        outerSurfaceTrimInput.throughSlots.push_back(mapped.laserPath);
    }
    report.notches.push_back(mapped);
    continue;
}
```

This step stores open slots in `OuterSurfaceTrimmedTubeInput`; Task 5 will teach the CAM-safe builder to consume them.

- [x] **Step 5: Verify exporter routing regression passes**

Run focused build/test.

Expected: focused test passes and `testExporterRoutesMixedOpenSlotToOuterSurfaceOpenBoundary()` reports `outerSurfaceCut.kind=endOpenSlot` with `reconstructionMode=outerSurfaceOpenBoundarySlot`.

---

### Task 5: Extend CAM-Safe Builder For One-End Open Slots

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.h`
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing builder test for end-open slot**

Add before `main()`:

```cpp
static int testCamSafeCylinderBuilderTrimsEndOpenSlotAsOuterBoundary() {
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
    input.endOpenSlots.push_back(slot);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);

    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.faceCount >= 1);
    EXPECT_TRUE(result.cylindricalSurfaceCount == result.faceCount);
    EXPECT_TRUE(result.warnings.isEmpty());
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testCamSafeCylinderBuilderTrimsEndOpenSlotAsOuterBoundary(), 0);
```

- [x] **Step 2: Add input vectors**

In `OuterSurfaceCamSafeCylinderBuilder.h`, add to `OuterSurfaceCamSafeCylinderInput`:

```cpp
std::vector<OuterSurfaceLaserPathStats> startOpenSlots;
std::vector<OuterSurfaceLaserPathStats> endOpenSlots;
std::vector<OuterSurfaceLaserPathStats> throughSlots;
```

- [x] **Step 3: Implement end-open outer boundary merge**

In `OuterSurfaceCamSafeCylinderBuilder.cpp`, add a helper that merges one end-open slot into the end boundary. The first implementation may support one open slot per end and return a clear warning for more than one.

Add helper near `makeOuterBoundaryWire(...)`:

```cpp
std::vector<gp_Pnt2d> openSlotUvPath(const OuterSurfaceLaserPathStats& slot,
                                     double seamOffset,
                                     double endS,
                                     QStringList& warnings) {
    std::vector<gp_Pnt2d> path;
    for (const MaterialPoint& p : slot.developedPoints) {
        gp_Pnt2d uv = uvPoint(p, seamOffset);
        uv.SetY(std::max(0.0, std::min(endS, uv.Y())));
        path.push_back(uv);
    }
    if (path.size() < 2) {
        warnings << QStringLiteral("Open slot needs at least two OD path points.");
        return {};
    }
    return path;
}
```

Update outer boundary construction:

```cpp
// End-open slot replaces a portion of the end boundary; it is not a FACE_BOUND hole.
// The path is open, and the missing closure is the existing s=endS boundary edge.
```

Build the boundary as:

- Start boundary from `u=0` to `u=2pi`.
- Right seam to end.
- End boundary is split by slot endpoint `u` values:
  - go along end boundary to slot first endpoint,
  - follow reversed slot path into/out of material,
  - continue along end boundary to `u=0`.
- Left seam back to start.

If implementation detects slot crosses seam, add warning and return null for this task:

```cpp
warnings << QStringLiteral("End-open slot crosses CAM-safe seam; seam split support is handled by the through-slot task.");
```

- [x] **Step 4: Allow low-face CAM-safe**

At the end of `build(...)`, change:

```cpp
result.camSafe = result.faceCount <= 1 && result.cylindricalSurfaceCount == result.faceCount;
```

to:

```cpp
result.camSafe = result.faceCount >= 1 && result.cylindricalSurfaceCount == result.faceCount;
```

This reflects the new rule: low-face multi-face is CAM-safe if every face uses an analytic cylindrical surface.

- [x] **Step 5: Verify GREEN**

Run focused test.

Expected: end-open slot builder test passes and existing closed hole/end cope tests still pass.

---

### Task 6: Add Through-Slot Multi-Face Support

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing through-slot builder test**

Add before `main()`:

```cpp
static int testCamSafeCylinderBuilderSplitsThroughSlotIntoCylindricalFaces() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot;
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.developedPoints = {
        mp(0.0,   -0.50, 19.05),
        mp(60.0,  -0.20, 19.05),
        mp(140.0,  0.30, 19.05),
        mp(220.0,  0.10, 19.05),
        mp(291.0, -0.30, 19.05),
        mp(291.0,  2.70, 19.05),
        mp(220.0,  2.90, 19.05),
        mp(140.0, -2.80, 19.05),
        mp(60.0,  -2.90, 19.05),
        mp(0.0,    2.80, 19.05)
    };

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.throughSlots.push_back(slot);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);

    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.faceCount >= 2);
    EXPECT_TRUE(result.cylindricalSurfaceCount == result.faceCount);
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testCamSafeCylinderBuilderSplitsThroughSlotIntoCylindricalFaces(), 0);
```

- [x] **Step 2: Verify RED**

Run focused test.

Expected: builder warns or returns null because through-slot is not supported.

- [x] **Step 3: Implement two-island split**

In `OuterSurfaceCamSafeCylinderBuilder.cpp`, when `input.throughSlots.size() == 1`:

- Convert slot to UV.
- Split the open path into two chains:
  - chain A connects `s=0` to `s=L`.
  - chain B connects `s=L` back to `s=0`.
- Build two outer wires, each bounded by:
  - one seam/domain side,
  - one slot chain,
  - start/end boundary segments.
- Add both faces into a `TopoDS_Compound`.

Use `BRep_Builder`:

```cpp
BRep_Builder builder;
TopoDS_Compound compound;
builder.MakeCompound(compound);
builder.Add(compound, firstFace);
builder.Add(compound, secondFace);
candidate = compound;
```

If slot endpoints cannot be paired with both start/end boundaries, return:

```cpp
result.warnings << QStringLiteral("Through slot must have OD path endpoints on both tube ends.");
```

- [x] **Step 4: Verify GREEN**

Run focused test.

Expected: through-slot test passes with `faceCount >= 2` and all faces cylindrical.

---

### Task 7: Prevent Old End-Cope Heuristic From Capturing Mixed Loops

**Files:**
- Modify: `src/core/export/NotchBoundaryClassifier.cpp`
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing classifier guard test**

Add before `main()`:

```cpp
static int testNotchBoundaryClassifierDoesNotAssignMixedSingleLoopAsBothWalls() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 777;
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(291, 0, 0);
    tube.builderSegments.push_back(line);

    TubeNotchBoundaryLoop loop;
    loop.id = QStringLiteral("mixed_loop");
    loop.sourceFeature = QStringLiteral("mixed_feature");
    loop.points.push_back(gp_Pnt(291, 17.05, 0));
    loop.points.push_back(gp_Pnt(270, 17.05, 0));
    loop.points.push_back(gp_Pnt(291, 19.05, 0));
    loop.points.push_back(gp_Pnt(270, 19.05, 0));
    tube.explicitNotchLoops.push_back(loop);

    NotchBoundaryClassifier classifier;
    const auto features = classifier.classify(tube);
    EXPECT_TRUE(features.size() == 1);
    EXPECT_TRUE(!features.front().outerLoop.has_value() || !features.front().innerLoop.has_value());
    EXPECT_TRUE(!(features.front().outerLoop.has_value() && features.front().innerLoop.has_value()));
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testNotchBoundaryClassifierDoesNotAssignMixedSingleLoopAsBothWalls(), 0);
```

- [x] **Step 2: Verify RED**

Run focused test.

Expected: current classifier may still produce misleading best outer/inner candidates for a single loop.

- [x] **Step 3: Guard single mixed loop**

In `NotchBoundaryClassifier.cpp`, after collecting loops for a feature:

```cpp
const bool singleLoopFeature = entry.second.size() == 1;
```

After computing `outerError` and `innerError`, if single-loop radius range is broad or radius error is too large, keep role `Unknown` and do not set both `feature.outerLoop` and `feature.innerLoop` from the same source loop.

Use:

```cpp
constexpr double kWallLoopRadiusToleranceMm = 0.75;
if (singleLoopFeature && loop.radiusErrorMm > kWallLoopRadiusToleranceMm) {
    loop.role = NotchLoopRole::Unknown;
    loop.targetRadiusMm = 0.0;
    feature.warnings << QStringLiteral("Loop %1 is mixed-radius; OD-only topology will classify it.").arg(source->id);
    feature.loops.push_back(loop);
    continue;
}
```

- [x] **Step 4: Verify GREEN**

Run focused test.

Expected: mixed single loop is not eligible for old full-wrap end-cope path.

---

### Task 8: Real Payload Regression And Diagnostics

**Files:**
- Modify: `src/core/export/StraightTubeStepWriter.cpp`
- Modify: `docs/solidworks-tube-payload/cam-safe-single-trimmed-cylinder-method.md`
- Modify: `docs/solidworks-tube-payload/outer-surface-laser-path-method.md`
- Modify: `docs/PROJECT_STATUS.md`

- [x] **Step 1: Add missing laser path diagnostics to JSON**

If not already present from Task 3, serialize these in `laserPathStatsToJson(...)`:

```cpp
object.insert(QStringLiteral("sMinMm"), stats.sMinMm);
object.insert(QStringLiteral("sMaxMm"), stats.sMaxMm);
object.insert(QStringLiteral("thetaMinRad"), stats.thetaMinRad);
object.insert(QStringLiteral("thetaMaxRad"), stats.thetaMaxRad);
```

- [x] **Step 2: Build app**

Run final app build.

Expected: `TubeCAD` target builds in Release.

- [ ] **Step 3: Manual real-payload test**

Use the current SolidWorks payload in `debug_output`:

1. Open TubeCAD.
2. Import SolidWorks Tube Payload folder: `E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output`.
3. Export straight notched tube.
4. Inspect `debug_output\38.1.SLDPRT_straight.json`.

Expected:

```text
AutoNotch_1_loop_2 -> fullWrap/start/end cope path remains valid.
AutoNotch_2_loop_2 -> closedSideHole.
AutoNotch_3_loop_1 -> endOpenSlot or throughSlot, not outerSurfaceLaserPathEndCope.
camSafeStep = true.
camSafeCylindricalSurfaceCount == camSafeFaceCount.
AutoNotch_3 maxSegmentLengthMm < 2.0 preferred, < 5.0 acceptable.
No developed s values outside [0, developedLengthMm].
```

Latest local diagnostic before manual re-export: `debug_output\38.1.SLDPRT_straight.json` was last written at `2026-05-03 01:23:00 +07:00` and does not contain the new `outerSurfaceCut` / `laserPath.sMinMm` diagnostics, so it is stale relative to the current Task 8 build. Re-run TubeCAD import/export before marking this step complete.

Follow-up diagnostic from `2026-05-03 02:23:49 +07:00`: `AutoNotch_3_loop_1` was correctly classified as `outerSurfaceCut.kind=endOpenSlot` and `reconstructionMode=outerSurfaceOpenBoundarySlot`, but CAM-safe rejected the slot with `Open slot crosses CAM-safe seam`. The analytic fallback then omitted open boundary slots, so the visible straight preview looked like the open notch was skipped. The fallback route now switches open-slot seam failures to the faceted trimmed builder, and that builder includes `startOpenSlots`, `endOpenSlots`, and `throughSlots` in OD trim clipping.

Follow-up CAM-safe seam fix from `2026-05-03 02:58:00 +07:00`: open end slots that cross the previous seam are now sampled inside `[0, developedLengthMm]`, placed relative to an ordered open-path/largest-gap CAM-safe seam, and exported as analytic cylindrical pcurve trims instead of faceted fallback. Real payload result: `previewGeometryMode=camSafeTrimmedCylinder`, `previewGeometryFallbackUsed=false`, `camSafeStep=true`, `camSafeFaceCount=1`, `camSafeCylindricalSurfaceCount=1`, `AutoNotch_3_loop_1 kind=endOpenSlot`, `laserPath.isClosed=false`, `sMin=178.698`, `sMax=291.11`, `developedLengthMm=291.11`, STEP `CYLINDRICAL_SURFACE=1`, `ADVANCED_FACE=1`.

- [ ] **Step 4: STEP entity check**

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
CYLINDRICAL_SURFACE == ADVANCED_FACE
ADVANCED_FACE >= 1
No strip-like excessive face count.
```

- [x] **Step 5: Update method docs**

In `docs/solidworks-tube-payload/cam-safe-single-trimmed-cylinder-method.md`, add:

```markdown
## OD-Only UV Cut Topology

The CAM-safe backend treats the tube OD as a cylindrical UV domain. Boundary loops from SolidWorks are raw evidence, not final toolpaths. Each loop is projected to material coordinates, OD-radius points are extracted, and ID/cut-face/end-face connector points are dropped for laser-path reconstruction.

Closed side cuts become inner face bounds. Cuts that touch `s=0` or `s=L` are merged into the outer face boundary. Cuts that touch both ends may split the material into multiple analytic cylindrical faces. Multi-face output is still CAM-safe when every face is backed by `Geom_CylindricalSurface`; the old one-face ideal remains a simple-case optimization, not a hard requirement.
```

In `docs/solidworks-tube-payload/outer-surface-laser-path-method.md`, add:

```markdown
## Mixed SolidWorks Loops

Open slots and bevelled cuts can produce one SolidWorks boundary loop containing OD, ID, end-face, and cut-face points. TubeCAD must not use that mixed loop directly as a closed laser path. The supported method is to extract only OD-radius chains, classify their contact with the developed tube domain, then build open or closed pcurve trims from those chains.
```

- [x] **Step 6: Update project status**

In `docs/PROJECT_STATUS.md`, add a short entry:

```markdown
- Straight notched TubeCAD/SolidWorks payload: upgraded CAM-safe export plan to OD-only cylindrical UV cut topology so open spline slots to tube ends are handled as boundary trims instead of false full-wrap end copes.
```

---

## Risk Controls

- **Risk: open slot crosses the cylinder seam.**
  - Control: classifier/builder logs seam-crossing and either chooses a new seam or splits into multiple faces. Never silently emits a path with `thetaSpan > 2pi` or `s` outside domain.

- **Risk: filtering OD points drops too much data.**
  - Control: JSON logs `outerCandidatePointCount`, `droppedPointCount`, and `warnings`. If fewer than three OD points remain, export marks that notch failed instead of fake-success.

- **Risk: LaserCAM expects a single face.**
  - Control: method defines CAM-safe as all faces using analytic cylindrical surfaces. Keep face count low and log `camSafeFaceCount` and `camSafeCylindricalSurfaceCount`.

- **Risk: old simple cases regress.**
  - Control: keep existing tests for closed side notch, full-wrap end cope, and real-payload checks. New classifier only intercepts OD topology when valid.

- **Risk: spline sketch profile is mistaken for final toolpath.**
  - Control: macro profile segments remain debug-only. Geometry comes from SolidWorks cut boundary loops projected to OD.

---

## Self-Review Checklist

- [ ] Every new type has a file and serialization path.
- [ ] Every new exporter branch has a test that fails before implementation.
- [ ] Open paths use `closed=false` and never wrap sample endpoints.
- [ ] Mixed loops are never used directly as a closed hole or full-wrap end cope.
- [ ] Real payload `AutoNotch_3` has explicit JSON diagnostics proving the new path.
- [ ] Final STEP entity counts prove analytic cylindrical output, not faceted strips.

Follow-up CAM-safe seam-crossing side-hole fix from `2026-05-03`: Real payload `debug_output\solidworks_addin\20260503_214858` showed `AutoNotch_5` lục giác detected as `cutExtrudeOdSection/closedSideHole` with a valid 384-sample OD laser path, but the end-open slot forced the CAM-safe UV seam through that lục giác. A closed inner wire cannot cross the rectangular `[0, 2pi]` pcurve domain, so OCCT made the face invalid and the previous isolation path omitted only `AutoNotch_5`.

Implemented method: detect side-hole pcurve ranges that cross the current domain seam; if a crossing side-hole exists, split the tube axially into low/middle/high analytic cylindrical bands. The middle band contains the overlapping closed side holes and gets its own largest-gap seam, so polygon/slot holes become ordinary inner face-bound wires. The low/high bands keep the original open-slot-safe seam, so end-open slots and copes remain valid. Output is still CAM-safe because every band face is backed by `Geom_CylindricalSurface`; multi-face is expected for this topology.

Verification: added regression `testCamSafeCylinderBuilderKeepsHexSideHoleWhenEndSlotForcesSeamThroughIt` using real `endOpenSlot + AutoNotch_4 + AutoNotch_5` material coordinates. Release `test_straight_notched_export.exe` passes. Rebuilt `tubecad_worker.exe` and ran real payload to `debug_output\worker_verify_hex_seam_band`: `success=true`, `previewGeometryMode=camSafeTrimmedCylinder`, `previewGeometryFallbackUsed=false`, `camSafeStep=true`, `camSafeFaceCount=3`, `camSafeCylindricalSurfaceCount=3`, `camSafeWarnings=[]`, `straight.step=3.22 MB`; the old `AutoNotch_5 ... omitted` warning is gone.

Follow-up blind cut-volume footprint from `2026-05-03`: closed blind polygon contours can collapse if TubeCAD only samples sketch edges and ray-projects them by SolidWorks blind depth. The new worker path samples the OD material domain near the cut, evaluates whether each OD point lies inside the finite extruded sketch prism (`closed contour + cut direction + depth`), extracts the inside/outside boundary, and orders the resulting OD footprint in developed coordinates. This is still analytic/CAM-safe because the final geometry remains pcurve trims on `Geom_CylindricalSurface`; the sampled footprint only defines the trimming wire.

Verification: added `testCutterContourSectionBuildsBlindHexCutVolumeOdFootprint`; Release `test_straight_notched_export.exe` passes. Real payload `debug_output\solidworks_addin\20260503_221551` now exports to `debug_output\worker_verify_hex_domain_footprint_unwrapped` with `success=true`, `previewGeometryMode=camSafeTrimmedCylinder`, `previewGeometryFallbackUsed=false`, `camSafeStep=true`, `camSafeFaceCount=3`, `camSafeCylindricalSurfaceCount=3`, and no CAM-safe warnings. `AutoNotch_5` reports a 7-point OD footprint and no longer depends on the collapsed 14-point sketch-edge-only path.

Follow-up real payload same-end cope/tangent open-slot guard from `2026-05-04`: payload `debug_output\solidworks_addin\20260503_231851` exposed a topology class where a spline cut touches the same start end as a full-wrap cope at effectively one contact cluster. Treating that loop as a normal two-endpoint open slot produced a self-intersecting outer pcurve and forced faceted fallback. The CAM-safe builder now only promotes same-end cope + open-slot trims when two distinct end-contact clusters exist; one-cluster/tangent cuts are demoted to side-hole handling instead of poisoning the outer boundary. Side-hole validation was also relaxed from `thetaSpan <= pi` to `< 2pi`, because large-but-valid OD loops can wrap more than 180 degrees without crossing the periodic cylinder seam.

Verification: Release `test_straight_notched_export.exe` passes. Real payload `debug_output\solidworks_addin\20260503_231851` verified to `debug_output\worker_verify_large_side_span_231851`: `success=true`, `previewGeometryMode=camSafeTrimmedCylinder`, `previewGeometryFallbackUsed=false`, `camSafeStep=true`, `camSafeFaceCount=1`, `camSafeCylindricalSurfaceCount=1`, `straight.step=2.79 MB`. Current limitation is explicit in diagnostics: `AutoNotch_3` tangent/open spline is omitted from the CAM-safe trimmed surface (`CAM-safe side notch AutoNotch_3 made the cylinder face invalid`) and remains available as marker/debug path; full analytic union of one-point tangent open notches with same-end copes needs a follow-up UV boolean/topology task.
