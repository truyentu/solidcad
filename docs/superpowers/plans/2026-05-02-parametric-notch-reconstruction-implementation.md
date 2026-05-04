# Parametric Notch Reconstruction Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. This project owner requested local inline work; do not spawn subagents unless explicitly asked.

**Goal:** Replace unreliable end-cope boolean conversion with boundary-loop material remapping and parametric straight-tube reconstruction, with JSON diagnostics detailed enough to debug without screenshots.

**Architecture:** SolidWorks payload loops are grouped by notch feature and classified as outer/inner by radius against the developed centerline. End-coping loops are rebuilt as a straight tube BRep from sampled parametric curves `s(theta)` on OD/ID; side notches keep the current cutter path initially but receive full loop diagnostics so the next phase can move them to trimmed-surface reconstruction too.

**Tech Stack:** C++17, Qt JSON, OpenCASCADE BRep/Sewing/Solid builders, existing `DevelopedCenterline`, `TubeMaterialMapper`, and Release-only CTest/Visual Studio builds with `GLEW_ROOT=C:/Users/brand/miniconda3/Library`.

---

## File Structure

- Create `src/core/export/NotchBoundaryClassifier.h/.cpp`: groups explicit SolidWorks loops by `sourceFeature`, sanitizes points, classifies loop role (`Outer`, `Inner`, `Unknown`) by average material radius, and preserves all loops for diagnostics.
- Create `src/core/export/ParametricEndCopeBuilder.h/.cpp`: resamples outer/inner material loops by theta, builds a triangulated but closed BRep solid for start/end coping, and emits geometry stats.
- Modify `src/core/export/StraightExportTypes.h`: add loop-role, loop-pair, material-loop, and diagnostic structs; add fields to report classifier/rebuild details.
- Modify `src/core/export/StraightNotchedTubeExporter.cpp`: route full-wrap end-copes to `ParametricEndCopeBuilder`, keep side notch path as fallback, and serialize end-to-end debug fields.
- Modify `src/core/export/StraightTubeStepWriter.cpp`: include enough per-notch JSON to diagnose without images: raw loop roles, material bounds, theta unwrap, resample counts, BRep face counts, and selected operation.
- Modify `CMakeLists.txt` and `tests/CMakeLists.txt`: add new source/header files to app and tests.
- Modify `tests/Unit/test_straight_notched_export.cpp`: add RED/GREEN tests for outer+inner end cope reconstruction and report diagnostics.
- Update `docs/solidworks-tube-payload/payload-schema.md`: document current macro output and how TubeCAD classifies outer/inner loops.

---

### Task 1: Add Loop Classification Data Model and Tests

**Files:**
- Modify: `src/core/export/StraightExportTypes.h`
- Create: `src/core/export/NotchBoundaryClassifier.h`
- Create: `src/core/export/NotchBoundaryClassifier.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`
- Modify: `tests/CMakeLists.txt`
- Modify: `CMakeLists.txt`

- [ ] **Step 1: Add failing test for outer/inner loop classification**

Add this test near existing explicit-loop tests in `tests/Unit/test_straight_notched_export.cpp`:

```cpp
static int testClassifierKeepsOuterAndInnerLoopsPerFeature() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 101;
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;

    CenterlineSegment centerline;
    centerline.type = CenterlineSegmentType::Line;
    centerline.p1 = gp_Pnt(0, 0, 0);
    centerline.p2 = gp_Pnt(120, 0, 0);
    tube.builderSegments.push_back(centerline);

    TubeNotchBoundaryLoop inner;
    inner.id = QStringLiteral("TubeNotch_1_loop_1");
    inner.sourceFeature = QStringLiteral("TubeNotch_1");
    inner.points = {
        gp_Pnt(8, 17.05, 0), gp_Pnt(10, 0, 17.05),
        gp_Pnt(8, -17.05, 0), gp_Pnt(6, 0, -17.05), gp_Pnt(8, 17.05, 0)
    };

    TubeNotchBoundaryLoop outer;
    outer.id = QStringLiteral("TubeNotch_1_loop_2");
    outer.sourceFeature = QStringLiteral("TubeNotch_1");
    outer.points = {
        gp_Pnt(9, 19.05, 0), gp_Pnt(12, 0, 19.05),
        gp_Pnt(9, -19.05, 0), gp_Pnt(5, 0, -19.05), gp_Pnt(9, 19.05, 0)
    };

    tube.explicitNotchLoops.push_back(inner);
    tube.explicitNotchLoops.push_back(outer);

    NotchBoundaryClassifier classifier;
    const auto groups = classifier.classify(tube);
    EXPECT_EQ(groups.size(), size_t(1));
    EXPECT_EQ(groups[0].sourceFeature, QStringLiteral("TubeNotch_1"));
    EXPECT_TRUE(groups[0].outerLoop.has_value());
    EXPECT_TRUE(groups[0].innerLoop.has_value());
    EXPECT_EQ(groups[0].outerLoop->id, QStringLiteral("TubeNotch_1_loop_2"));
    EXPECT_EQ(groups[0].innerLoop->id, QStringLiteral("TubeNotch_1_loop_1"));
    EXPECT_NEAR(groups[0].outerLoop->averageRadiusMm, 19.05, 0.05);
    EXPECT_NEAR(groups[0].innerLoop->averageRadiusMm, 17.05, 0.05);
    return 0;
}
```

Call it from `main()` before exporter integration tests:

```cpp
EXPECT_EQ(testClassifierKeepsOuterAndInnerLoopsPerFeature(), 0);
```

- [ ] **Step 2: Run test and verify RED**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
```

Expected: build fails because `NotchBoundaryClassifier` is not defined.

- [ ] **Step 3: Implement minimal classifier types**

Add to `src/core/export/StraightExportTypes.h`:

```cpp
enum class NotchLoopRole { Outer, Inner, Unknown };

inline QString notchLoopRoleName(NotchLoopRole role) {
    switch (role) {
        case NotchLoopRole::Outer: return QStringLiteral("outer");
        case NotchLoopRole::Inner: return QStringLiteral("inner");
        case NotchLoopRole::Unknown: return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

struct ClassifiedNotchLoop {
    QString id;
    QString sourceFeature;
    NotchLoopRole role=NotchLoopRole::Unknown;
    std::vector<gp_Pnt> bentPoints;
    double averageRadiusMm=0;
    double targetRadiusMm=0;
    double radiusErrorMm=0;
};

struct ClassifiedNotchFeature {
    QString sourceFeature;
    std::vector<ClassifiedNotchLoop> loops;
    std::optional<ClassifiedNotchLoop> outerLoop;
    std::optional<ClassifiedNotchLoop> innerLoop;
    QStringList warnings;
};
```

Add `#include <optional>` to the same header if missing.

- [ ] **Step 4: Implement `NotchBoundaryClassifier`**

Create `src/core/export/NotchBoundaryClassifier.h`:

```cpp
#pragma once

#include "StraightExportTypes.h"
#include <core/occt/RollCageProject.h>

namespace TubeCAD::Export {

class NotchBoundaryClassifier {
public:
    std::vector<ClassifiedNotchFeature> classify(const TubeMember& tube) const;
};

} // namespace TubeCAD::Export
```

Create `src/core/export/NotchBoundaryClassifier.cpp` with these implementation details:

```cpp
#include "NotchBoundaryClassifier.h"
#include "DevelopedCenterline.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace TubeCAD::Export {
namespace {
constexpr double kDuplicatePointToleranceMm = 1.0e-5;

std::vector<gp_Pnt> sanitize(const std::vector<gp_Pnt>& points) {
    std::vector<gp_Pnt> out;
    out.reserve(points.size());
    for (const gp_Pnt& p : points) {
        if (!out.empty() && out.back().Distance(p) <= kDuplicatePointToleranceMm) {
            continue;
        }
        out.push_back(p);
    }
    if (out.size() >= 2 && out.front().Distance(out.back()) <= kDuplicatePointToleranceMm) {
        out.pop_back();
    }
    return out;
}

double averageRadius(const DevelopedCenterline& centerline, const std::vector<gp_Pnt>& points) {
    double sum = 0.0;
    int count = 0;
    for (const gp_Pnt& p : points) {
        auto s = centerline.projectPointToS(p);
        if (!s) continue;
        auto frame = centerline.frameAt(*s);
        if (!frame) continue;
        sum += frame->origin.Distance(p);
        ++count;
    }
    return count > 0 ? sum / static_cast<double>(count) : std::numeric_limits<double>::quiet_NaN();
}
}

std::vector<ClassifiedNotchFeature> NotchBoundaryClassifier::classify(const TubeMember& tube) const {
    DevelopedCenterline centerline;
    if (!centerline.buildFromTube(tube)) {
        return {};
    }

    std::map<QString, std::vector<const TubeNotchBoundaryLoop*>> byFeature;
    for (const TubeNotchBoundaryLoop& loop : tube.explicitNotchLoops) {
        const QString key = loop.sourceFeature.isEmpty() ? loop.id : loop.sourceFeature;
        byFeature[key].push_back(&loop);
    }

    const double outerRadius = tube.outerDiameter * 0.5;
    const double innerRadius = outerRadius - tube.wallThickness;
    std::vector<ClassifiedNotchFeature> features;
    for (const auto& entry : byFeature) {
        ClassifiedNotchFeature feature;
        feature.sourceFeature = entry.first;
        double bestOuterError = std::numeric_limits<double>::max();
        double bestInnerError = std::numeric_limits<double>::max();

        for (const TubeNotchBoundaryLoop* source : entry.second) {
            ClassifiedNotchLoop loop;
            loop.id = source->id;
            loop.sourceFeature = source->sourceFeature;
            loop.bentPoints = sanitize(source->points);
            if (loop.bentPoints.size() < 3) {
                feature.warnings << QStringLiteral("Skipping loop %1: fewer than three points.").arg(source->id);
                continue;
            }

            loop.averageRadiusMm = averageRadius(centerline, loop.bentPoints);
            const double outerError = std::abs(loop.averageRadiusMm - outerRadius);
            const double innerError = std::abs(loop.averageRadiusMm - innerRadius);
            loop.role = outerError <= innerError ? NotchLoopRole::Outer : NotchLoopRole::Inner;
            loop.targetRadiusMm = loop.role == NotchLoopRole::Outer ? outerRadius : innerRadius;
            loop.radiusErrorMm = std::min(outerError, innerError);
            feature.loops.push_back(loop);

            if (outerError < bestOuterError) {
                bestOuterError = outerError;
                feature.outerLoop = loop;
            }
            if (innerError < bestInnerError) {
                bestInnerError = innerError;
                feature.innerLoop = loop;
            }
        }

        features.push_back(std::move(feature));
    }
    return features;
}

} // namespace TubeCAD::Export
```

- [ ] **Step 5: Add CMake entries**

Add `src/core/export/NotchBoundaryClassifier.cpp` and `.h` to `CMakeLists.txt`; add `../src/core/export/NotchBoundaryClassifier.cpp` to `tests/CMakeLists.txt` target `test_straight_notched_export`.

- [ ] **Step 6: Run test and verify GREEN**

Run the same Release build/ctest command. Expected: `StraightNotchedExportTest` passes.

---

### Task 2: Add Material Loop Mapping and Full Debug JSON

**Files:**
- Modify: `src/core/export/StraightExportTypes.h`
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Modify: `src/core/export/StraightTubeStepWriter.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`

- [ ] **Step 1: Add failing test for debug JSON containing all loops**

Extend the exporter test that uses both inner and outer loops. After reading report JSON, assert:

```cpp
const QJsonObject notch = notches.at(0).toObject();
EXPECT_TRUE(notch.contains(QStringLiteral("classifiedLoops")));
EXPECT_TRUE(notch.value(QStringLiteral("classifiedLoops")).toArray().size() == 2);
EXPECT_TRUE(notch.contains(QStringLiteral("outerMaterialLoop")));
EXPECT_TRUE(notch.contains(QStringLiteral("innerMaterialLoop")));
EXPECT_TRUE(notch.contains(QStringLiteral("reconstructionMode")));
```

Expected RED: fields do not exist.

- [ ] **Step 2: Add material-loop structs**

Add to `StraightExportTypes.h`:

```cpp
struct MaterialNotchLoop {
    QString id;
    QString sourceFeature;
    NotchLoopRole role=NotchLoopRole::Unknown;
    std::vector<gp_Pnt> bentPoints;
    std::vector<MaterialPoint> materialPoints;
    std::vector<gp_Pnt> straightPreviewPoints;
    int mappingFailureCount=0;
    double radiusAverageMm=0;
    double sMinMm=0;
    double sMaxMm=0;
    double thetaMinRad=0;
    double thetaMaxRad=0;
    double thetaSpanRad=0;
};
```

Extend `MappedNotchLoop`:

```cpp
QString sourceFeature;
QString reconstructionMode=QStringLiteral("legacyBoolean");
std::vector<ClassifiedNotchLoop> classifiedLoops;
std::optional<MaterialNotchLoop> outerMaterialLoop;
std::optional<MaterialNotchLoop> innerMaterialLoop;
```

- [ ] **Step 3: Map classified loops to material loops**

In `StraightNotchedTubeExporter.cpp`, add a helper in anonymous namespace:

```cpp
MaterialNotchLoop mapClassifiedLoop(const ClassifiedNotchLoop& loop, const TubeMaterialMapper& mapper) {
    MaterialNotchLoop out;
    out.id = loop.id;
    out.sourceFeature = loop.sourceFeature;
    out.role = loop.role;
    out.bentPoints = loop.bentPoints;
    out.radiusAverageMm = loop.averageRadiusMm;
    for (const gp_Pnt& p : loop.bentPoints) {
        auto mp = mapper.bentPointToMaterial(p);
        if (mp) {
            out.materialPoints.push_back(*mp);
            out.straightPreviewPoints.push_back(mapper.materialToStraightPoint(*mp));
        } else {
            ++out.mappingFailureCount;
        }
    }
    if (!out.materialPoints.empty()) {
        out.sMinMm = std::numeric_limits<double>::max();
        out.sMaxMm = -std::numeric_limits<double>::max();
        out.thetaMinRad = std::numeric_limits<double>::max();
        out.thetaMaxRad = -std::numeric_limits<double>::max();
        for (const MaterialPoint& mp : out.materialPoints) {
            out.sMinMm = std::min(out.sMinMm, mp.sMm);
            out.sMaxMm = std::max(out.sMaxMm, mp.sMm);
            out.thetaMinRad = std::min(out.thetaMinRad, mp.thetaRad);
            out.thetaMaxRad = std::max(out.thetaMaxRad, mp.thetaRad);
        }
        out.thetaSpanRad = out.thetaMaxRad - out.thetaMinRad;
    }
    return out;
}
```

- [ ] **Step 4: Serialize loop diagnostics**

In `StraightTubeStepWriter.cpp`, add JSON helpers for `ClassifiedNotchLoop` and `MaterialNotchLoop`. Emit fields:

```json
"reconstructionMode": "parametricEndCope" | "legacyBoolean" | "skipped",
"classifiedLoops": [{"id":"...","role":"outer","averageRadiusMm":19.05,"radiusErrorMm":0.0,"pointCount":12}],
"outerMaterialLoop": {"id":"...","sMinMm":...,"sMaxMm":...,"thetaSpanRad":...,"materialPoints":[...]},
"innerMaterialLoop": {...}
```

- [ ] **Step 5: Run Release test**

Expected: JSON tests pass and old report fields remain present.

---

### Task 3: Build Parametric End-Cope Solid From Outer/Inner Loops

**Files:**
- Create: `src/core/export/ParametricEndCopeBuilder.h`
- Create: `src/core/export/ParametricEndCopeBuilder.cpp`
- Modify: `src/core/export/StraightExportTypes.h`
- Modify: `tests/Unit/test_straight_notched_export.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`

- [ ] **Step 1: Add failing test for parametric builder geometry stats**

Create test data with outer loop at radius 19.05 and inner loop at radius 17.05, both full-wrap near start. Assert builder returns a non-null shape, valid topology, and stats:

```cpp
static int testParametricEndCopeBuilderCreatesSolidWithWallThickness() {
    using namespace TubeCAD::Export;

    MaterialNotchLoop outer;
    outer.id = QStringLiteral("outer");
    outer.role = NotchLoopRole::Outer;
    MaterialNotchLoop inner;
    inner.id = QStringLiteral("inner");
    inner.role = NotchLoopRole::Inner;

    for (int i = 0; i < 24; ++i) {
        const double theta = -M_PI + 2.0 * M_PI * static_cast<double>(i) / 24.0;
        const double sOuter = 10.0 + 5.0 * std::cos(theta);
        const double sInner = 8.5 + 4.5 * std::cos(theta);
        outer.materialPoints.push_back({sOuter, theta, 19.05});
        inner.materialPoints.push_back({sInner, theta, 17.05});
    }

    ParametricEndCopeBuilder builder;
    ParametricEndCopeInput input;
    input.id = QStringLiteral("TubeNotch_1");
    input.side = EndCopeSide::Start;
    input.outerLoop = outer;
    input.innerLoop = inner;
    input.developedLengthMm = 291.1095683771965;
    input.outerRadiusMm = 19.05;
    input.innerRadiusMm = 17.05;
    input.thetaSampleCount = 72;

    const ParametricEndCopeResult result = builder.build(input);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.stats.faceCount > 20);
    EXPECT_TRUE(result.stats.outerSampleCount == 72);
    EXPECT_TRUE(result.stats.innerSampleCount == 72);
    BRepCheck_Analyzer analyzer(result.shape);
    EXPECT_TRUE(analyzer.IsValid());
    return 0;
}
```

Expected RED: `ParametricEndCopeBuilder` is undefined.

- [ ] **Step 2: Define builder API**

Create `ParametricEndCopeBuilder.h`:

```cpp
#pragma once

#include "EndCopeCutNormalizer.h"
#include "StraightExportTypes.h"

namespace TubeCAD::Export {

struct ParametricEndCopeStats {
    int thetaSampleCount=0;
    int outerSampleCount=0;
    int innerSampleCount=0;
    int faceCount=0;
    double sMinMm=0;
    double sMaxMm=0;
};

struct ParametricEndCopeInput {
    QString id;
    EndCopeSide side=EndCopeSide::Start;
    MaterialNotchLoop outerLoop;
    MaterialNotchLoop innerLoop;
    double developedLengthMm=0;
    double outerRadiusMm=0;
    double innerRadiusMm=0;
    int thetaSampleCount=96;
};

struct ParametricEndCopeResult {
    TopoDS_Shape shape;
    ParametricEndCopeStats stats;
    QStringList warnings;
};

class ParametricEndCopeBuilder {
public:
    ParametricEndCopeResult build(const ParametricEndCopeInput& input) const;
};

} // namespace TubeCAD::Export
```

- [ ] **Step 3: Implement theta resampling**

In `ParametricEndCopeBuilder.cpp`, implement helpers:

```cpp
static double normalizeTheta0To2Pi(double theta);
static std::vector<MaterialPoint> sortedLoop0To2Pi(const std::vector<MaterialPoint>& pts);
static double interpolateSAtTheta(const std::vector<MaterialPoint>& sorted, double theta);
static gp_Pnt pointAt(double s, double theta, double r);
```

Rules:
- Convert theta to `[0, 2pi)`.
- Sort by theta.
- Interpolate cyclically between adjacent theta samples; handle wrap segment from last to first + `2pi`.
- For `EndCopeSide::Start`, surface runs from `sStart(theta)` to `developedLengthMm`.
- For `EndCopeSide::End`, surface runs from `0` to `sEnd(theta)`.

- [ ] **Step 4: Build triangulated BRep solid**

Use `BRepBuilderAPI_MakePolygon`, `BRepBuilderAPI_MakeFace`, `BRepBuilderAPI_Sewing`, `BRepBuilderAPI_MakeSolid`.

For each theta interval `i -> i+1`, create quads as two triangles:
- outer surface: outer boundary to far outer ring
- inner surface: far inner ring to inner boundary, reversed orientation
- cope cut face: outer boundary to inner boundary
- far end annular face: far outer ring to far inner ring

Keep `faceCount` incremented for every successfully added triangle.

- [ ] **Step 5: Run test and verify GREEN**

Run Release `StraightNotchedExportTest`. Expected: pass.

---

### Task 4: Route Full-Wrap End Copes to Parametric Reconstruction

**Files:**
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Modify: `src/core/export/StraightExportTypes.h`
- Modify: `src/core/export/StraightTubeStepWriter.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`

- [ ] **Step 1: Add failing integration test using real `TubeNotch_1` data**

Use the existing real outer loop points from `debug_output/38.1.SLDPRT_straight.json` and add an inner loop by scaling radius to `17.05` with the same theta/s distribution. Assert:

```cpp
EXPECT_EQ(notch.value("reconstructionMode").toString(), QStringLiteral("parametricEndCope"));
EXPECT_TRUE(notch.value("parametricRebuild").toObject().value("faceCount").toInt() > 100);
EXPECT_TRUE(stepPayload.contains("ADVANCED_FACE"));
EXPECT_TRUE(stepPayload.contains("MANIFOLD_SOLID_BREP"));
```

- [ ] **Step 2: Implement routing**

In `StraightNotchedTubeExporter.cpp`:
- If a feature has `outerMaterialLoop` and `innerMaterialLoop`.
- If outer loop `thetaSpanRad > 4.5`.
- If `sMin < outerDiameter` classify as start end-cope.
- If `developedLength - sMax < outerDiameter` classify as end end-cope.
- Build a replacement straight shape with `ParametricEndCopeBuilder` before side-notch cuts.
- Set `mapped.reconstructionMode = "parametricEndCope"`.

- [ ] **Step 3: Preserve fallback behavior**

If no inner loop exists:
- Set `reconstructionMode = "legacyBooleanMissingInnerLoop"`.
- Use existing outer-loop legacy path.
- Add report warning: `Parametric end-cope skipped for <id>: missing inner loop.`

- [ ] **Step 4: Run Release test**

Expected: integration test passes, side notch test still passes.

---

### Task 5: Add Full Debug Report for Non-Image Verification

**Files:**
- Modify: `src/core/export/StraightExportTypes.h`
- Modify: `src/core/export/StraightTubeStepWriter.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`

- [ ] **Step 1: Add report fields**

Add `ParametricEndCopeStats parametricStats;` to `MappedNotchLoop` and serialize:

```json
"parametricRebuild": {
  "thetaSampleCount": 96,
  "outerSampleCount": 96,
  "innerSampleCount": 96,
  "faceCount": 384,
  "sMinMm": 4.17,
  "sMaxMm": 291.109
}
```

- [ ] **Step 2: Add test assertions**

Assert JSON includes:

```cpp
const QJsonObject rebuild = notch.value(QStringLiteral("parametricRebuild")).toObject();
EXPECT_TRUE(rebuild.value(QStringLiteral("thetaSampleCount")).toInt() >= 48);
EXPECT_TRUE(rebuild.value(QStringLiteral("faceCount")).toInt() > 0);
EXPECT_TRUE(rebuild.value(QStringLiteral("sMaxMm")).toDouble() > 100.0);
```

- [ ] **Step 3: Run Release tests**

Expected: pass.

---

### Task 6: Document Current Macro Limits and Required Future Exact-Bevel Data

**Files:**
- Modify: `docs/solidworks-tube-payload/payload-schema.md`
- Modify: `docs/PROJECT_STATUS.md`

- [ ] **Step 1: Update schema notes**

Add section:

```markdown
## Notch/Coping Boundary Interpretation

SolidWorks cut features on a tube with wall thickness produce at least two useful loops: an outer OD loop and an inner ID loop. TubeCAD classifies loops by average radius after projecting points to the developed centerline. For straight export, end-coping is rebuilt from both loops as `s(theta)` curves.

Current macro does not export exact cut-face surface normals, sketch plane transform, or extrude direction. Therefore TubeCAD preserves outer/inner trim boundaries and approximates the cut face as a ruled triangulated surface between those loops. Exact bevel preservation requires future macro fields for cut-face mesh or SolidWorks cut definition.
```

- [ ] **Step 2: Update project status**

Add latest status and verification commands to `docs/PROJECT_STATUS.md`.

---

### Task 7: Final Release Verification and User Retest Instructions

**Files:**
- No code changes unless tests expose a bug.

- [ ] **Step 1: Run Release unit tests**

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
```

Expected: `100% tests passed`.

- [ ] **Step 2: Build TubeCAD Release**

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
```

Expected: `TubeCAD.vcxproj -> ...\build\bin\Release\TubeCAD.exe`.

- [ ] **Step 3: Manual retest**

User opens `build\bin\Release\TubeCAD.exe`, imports the SolidWorks payload folder, exports straight, and sends:

```text
debug_output\38.1.SLDPRT_straight.json
debug_output\38.1.SLDPRT_straight.step
```

Verify without images:
- JSON has `reconstructionMode = "parametricEndCope"` for `TubeNotch_1`.
- JSON has `outerMaterialLoop` and `innerMaterialLoop`.
- JSON has `parametricRebuild.faceCount > 0`.
- STEP has `ADVANCED_FACE > 0` and `MANIFOLD_SOLID_BREP > 0`.
- No warnings about missing inner loop for `TubeNotch_1`.

---

## Self-Review

- Spec coverage: plan covers loop extraction/classification, outer+inner wall thickness, parametric end-coping reconstruction, debug JSON, docs, and Release verification.
- Scope note: side notch parametric trimming is logged but not fully replaced in this plan; current observed failure is end coping. Side-notch reconstruction should be a follow-up plan after end-coping is validated.
- Placeholder scan: no TBD/TODO placeholders remain.
- Type consistency: `ClassifiedNotchLoop`, `MaterialNotchLoop`, `ParametricEndCopeBuilder`, and `parametricRebuild` are consistently named across tasks.
- Safety: all validation is dry-run/export/report only; no machine/CNC output is generated.
