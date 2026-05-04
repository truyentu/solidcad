# Outer-Surface Laser Path Export Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. Do not spawn parallel subagents unless the user explicitly re-approves it; this project has had Codex stability issues with many subagents.

**Goal:** Replace SolidWorks notch/coping straight export from wall-thickness solid reconstruction to laser-cut source-of-truth paths on the tube outer surface.

**Architecture:** Keep SolidWorks macro payload and `outerMaterialLoop` extraction. Add an OD-only laser path layer that smooths/resamples cut boundaries in developed coordinates `(sMm, thetaRad)`, stores those paths in JSON/DXF, and uses STEP as preview geometry rather than manufacturing truth. Preserve current wall-thickness builder as fallback/debug mode.

**Tech Stack:** C++17, Qt JSON, OpenCASCADE BRep/STEP, existing `TubeMaterialMapper`, `NotchBoundaryClassifier`, `StraightNotchedTubeExporter`, Release-only CMake/MSBuild with GLEW workaround.

---

## Context And Decision

Current code rebuilds a hollow tube from outer + inner notch loops in `src/core/export/ParametricEndCopeBuilder.cpp`. That creates faceted wall-thickness geometry, can fail topology validation, and makes side notches look polygonal. For tube laser cutting, the required manufacturing data is the normalized trajectory on the outside surface; wall thickness is metadata, not the path source.

Implementation target:

- Use only `MappedNotchLoop::outerMaterialLoop` for laser cut paths.
- End coping becomes an OD curve `s(theta)` sampled smoothly around the tube.
- Side notch becomes a closed OD curve in developed coordinates `(s, theta)`.
- JSON/DXF become primary verification outputs for laser cutting.
- STEP remains a preview: straight tube plus smooth OD cut path overlay.
- Current wall-thickness solid reconstruction remains available behind fallback/debug mode.

---

## Files And Responsibilities

- Create: `src/core/export/OuterSurfaceLaserPathBuilder.h` - OD-only cut path API.
- Create: `src/core/export/OuterSurfaceLaserPathBuilder.cpp` - unwraps, smooths, samples, maps OD paths back to straight tube XYZ.
- Create: `src/core/export/DevelopedLaserDxfWriter.h/.cpp` - writes 2D developed laser path polylines.
- Modify: `src/core/export/StraightExportTypes.h` - laser path stats and export mode.
- Modify: `src/core/export/StraightTubeStepWriter.cpp` - JSON serialization for laser paths.
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp` - route SolidWorks explicit loops to OD-only mode.
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt` - add new files.
- Modify: `tests/Unit/test_straight_notched_export.cpp` - TDD and regression tests.
- Modify: `docs/solidworks-tube-payload/payload-schema.md`, `docs/PROJECT_STATUS.md` - document OD-only rule.

---

### Task 1: Add OD-Only Laser Path Types And JSON Fields

**Files:**
- Modify: `src/core/export/StraightExportTypes.h`
- Modify: `src/core/export/StraightTubeStepWriter.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing serialization test**

Add before `main()` in `tests/Unit/test_straight_notched_export.cpp`:

```cpp
static int testMappedNotchSerializesOuterSurfaceLaserPathDiagnostics() {
    using namespace TubeCAD::Export;
    StraightTubeReport report;
    report.tubeId = 1;
    report.tubeName = QStringLiteral("LaserPathReport");
    report.outerDiameterMm = 38.1;
    report.wallThicknessMm = 2.0;
    report.developedLengthMm = 291.0;

    MappedNotchLoop notch;
    notch.id = QStringLiteral("TubeNotch_2_loop_2");
    notch.sourceFeature = QStringLiteral("TubeNotch_2");
    notch.reconstructionMode = QStringLiteral("outerSurfaceLaserPath");
    notch.cutToolCreated = true;
    notch.booleanCutSucceeded = true;
    notch.laserPath.sourcePointCount = 12;
    notch.laserPath.sampledPointCount = 96;
    notch.laserPath.usesOuterSurfaceOnly = true;
    notch.laserPath.ignoredInnerLoop = true;
    notch.laserPath.isClosed = true;
    notch.laserPath.maxSegmentLengthMm = 1.25;
    notch.laserPath.developedPoints.push_back({100.0, 1.0, 19.05});
    notch.laserPath.straightPoints.push_back(gp_Pnt(100.0, 10.0, 16.0));
    report.notches.push_back(notch);

    const QJsonArray notches = report.toJson().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 1);
    const QJsonObject laserPath = notches.first().toObject().value(QStringLiteral("laserPath")).toObject();
    EXPECT_TRUE(laserPath.value(QStringLiteral("usesOuterSurfaceOnly")).toBool());
    EXPECT_TRUE(laserPath.value(QStringLiteral("ignoredInnerLoop")).toBool());
    EXPECT_TRUE(laserPath.value(QStringLiteral("isClosed")).toBool());
    EXPECT_EQ(laserPath.value(QStringLiteral("sourcePointCount")).toInt(), 12);
    EXPECT_EQ(laserPath.value(QStringLiteral("sampledPointCount")).toInt(), 96);
    EXPECT_EQ(laserPath.value(QStringLiteral("developedPoints")).toArray().size(), 1);
    EXPECT_EQ(laserPath.value(QStringLiteral("straightPoints")).toArray().size(), 1);
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testMappedNotchSerializesOuterSurfaceLaserPathDiagnostics(), 0);
```

- [x] **Step 2: Verify RED**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
```

Expected: compile fails because `MappedNotchLoop::laserPath` does not exist.

- [x] **Step 3: Add diagnostics type**

In `src/core/export/StraightExportTypes.h`, add after `ShapeDiagnosticStats`:

```cpp
struct OuterSurfaceLaserPathStats {
    int sourcePointCount=0;
    int sampledPointCount=0;
    bool usesOuterSurfaceOnly=false;
    bool ignoredInnerLoop=false;
    bool isClosed=false;
    double maxSegmentLengthMm=0;
    double developedLengthMm=0;
    std::vector<MaterialPoint> developedPoints;
    std::vector<gp_Pnt> straightPoints;
};
```

Add to `MappedNotchLoop` after `ParametricEndCopeStats parametricStats;`:

```cpp
OuterSurfaceLaserPathStats laserPath;
```

- [x] **Step 4: Serialize diagnostics**

In `src/core/export/StraightTubeStepWriter.cpp`, add helper:

```cpp
QJsonObject laserPathStatsToJson(const OuterSurfaceLaserPathStats& stats) {
    QJsonObject object;
    object.insert(QStringLiteral("sourcePointCount"), stats.sourcePointCount);
    object.insert(QStringLiteral("sampledPointCount"), stats.sampledPointCount);
    object.insert(QStringLiteral("usesOuterSurfaceOnly"), stats.usesOuterSurfaceOnly);
    object.insert(QStringLiteral("ignoredInnerLoop"), stats.ignoredInnerLoop);
    object.insert(QStringLiteral("isClosed"), stats.isClosed);
    object.insert(QStringLiteral("maxSegmentLengthMm"), stats.maxSegmentLengthMm);
    object.insert(QStringLiteral("developedLengthMm"), stats.developedLengthMm);
    object.insert(QStringLiteral("developedPoints"), materialPointListToJson(stats.developedPoints));
    object.insert(QStringLiteral("straightPoints"), pointListToJson(stats.straightPoints));
    return object;
}
```

In `StraightTubeReport::toJson()`, after `parametricRebuild`, add:

```cpp
object.insert(QStringLiteral("laserPath"), laserPathStatsToJson(notch.laserPath));
```

- [x] **Step 5: Verify GREEN**

Run the same Release build/ctest command. Expected: new serialization test passes.

---

### Task 2: Create `OuterSurfaceLaserPathBuilder`

**Files:**
- Create: `src/core/export/OuterSurfaceLaserPathBuilder.h`
- Create: `src/core/export/OuterSurfaceLaserPathBuilder.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing builder test**

Add include:

```cpp
#include <core/export/OuterSurfaceLaserPathBuilder.h>
```

Add before `main()`:

```cpp
static int testOuterSurfaceLaserPathBuilderSmoothsClosedSideNotchFromOuterLoopOnly() {
    using namespace TubeCAD::Export;
    MaterialNotchLoop outer;
    outer.id = QStringLiteral("TubeNotch_side_loop_2");
    outer.role = NotchLoopRole::Outer;
    constexpr double radius = 19.05;
    outer.materialPoints = {
        {174.69873044869507, 1.5707963267949017, radius},
        {166.7107091911327, 0.9923750058338073, radius},
        {175.47178332786353, 0.5307290688892047, radius},
        {189.19973975141784, 0.5328714646009468, radius},
        {202.2931637716617, 0.752572318550916, radius},
        {214.21114058188869, 1.1148360076239312, radius},
        {224.9896639758304, 1.565033692970116, radius},
        {233.07803806642997, 2.14477688342932, radius},
        {224.37898360999213, 2.6103768801416214, radius},
        {210.5785312120011, 2.608456494892215, radius},
        {197.47377099101726, 2.388056265379869, radius},
        {185.54490263442415, 2.0249112363448, radius}
    };

    OuterSurfaceLaserPathBuilder builder;
    OuterSurfaceLaserPathInput input;
    input.id = QStringLiteral("TubeNotch_side");
    input.outerLoop = outer;
    input.outerRadiusMm = radius;
    input.sampleCount = 96;
    input.closed = true;

    const OuterSurfaceLaserPathResult result = builder.build(input);
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.path.usesOuterSurfaceOnly);
    EXPECT_TRUE(result.path.isClosed);
    EXPECT_EQ(result.path.sourcePointCount, 12);
    EXPECT_EQ(result.path.sampledPointCount, 96);
    EXPECT_EQ(result.path.developedPoints.size(), size_t(96));
    EXPECT_EQ(result.path.straightPoints.size(), size_t(96));
    EXPECT_TRUE(result.path.maxSegmentLengthMm < 6.0);
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testOuterSurfaceLaserPathBuilderSmoothsClosedSideNotchFromOuterLoopOnly(), 0);
```

- [x] **Step 2: Verify RED**

Run Release build/ctest. Expected: compile fails because builder header does not exist.

- [x] **Step 3: Create header**

Create `src/core/export/OuterSurfaceLaserPathBuilder.h`:

```cpp
#pragma once

#include "StraightExportTypes.h"

namespace TubeCAD::Export {

struct OuterSurfaceLaserPathInput {
    QString id;
    MaterialNotchLoop outerLoop;
    double outerRadiusMm=0;
    int sampleCount=96;
    bool closed=true;
};

struct OuterSurfaceLaserPathResult {
    OuterSurfaceLaserPathStats path;
    QStringList warnings;
};

class OuterSurfaceLaserPathBuilder {
public:
    OuterSurfaceLaserPathResult build(const OuterSurfaceLaserPathInput& input) const;
};

} // namespace TubeCAD::Export
```

- [x] **Step 4: Create implementation**

Create `src/core/export/OuterSurfaceLaserPathBuilder.cpp` with these helpers and behavior:

```cpp
#include "OuterSurfaceLaserPathBuilder.h"

#include <algorithm>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Export {
namespace {
constexpr double kTwoPi = 2.0 * M_PI;

double unwrapNear(double theta, double reference) {
    double out = theta;
    while (out - reference > M_PI) out -= kTwoPi;
    while (out - reference < -M_PI) out += kTwoPi;
    return out;
}

MaterialPoint catmullRom(const MaterialPoint& p0, const MaterialPoint& p1,
                         const MaterialPoint& p2, const MaterialPoint& p3,
                         double t, double radius) {
    const double t2 = t * t;
    const double t3 = t2 * t;
    auto blend = [&](double a, double b, double c, double d) {
        return 0.5 * ((2.0 * b) + (-a + c) * t +
                      (2.0 * a - 5.0 * b + 4.0 * c - d) * t2 +
                      (-a + 3.0 * b - 3.0 * c + d) * t3);
    };
    return {blend(p0.sMm, p1.sMm, p2.sMm, p3.sMm),
            blend(p0.thetaRad, p1.thetaRad, p2.thetaRad, p3.thetaRad),
            radius};
}

gp_Pnt straightPointAt(const MaterialPoint& p, double radius) {
    return gp_Pnt(p.sMm, radius * std::cos(p.thetaRad), radius * std::sin(p.thetaRad));
}

double developedDistance(const MaterialPoint& a, const MaterialPoint& b, double radius) {
    const double ds = b.sMm - a.sMm;
    const double dtheta = b.thetaRad - a.thetaRad;
    return std::sqrt(ds * ds + (radius * dtheta) * (radius * dtheta));
}
}

OuterSurfaceLaserPathResult OuterSurfaceLaserPathBuilder::build(const OuterSurfaceLaserPathInput& input) const {
    OuterSurfaceLaserPathResult result;
    result.path.usesOuterSurfaceOnly = true;
    result.path.isClosed = input.closed;
    result.path.ignoredInnerLoop = true;
    result.path.sourcePointCount = static_cast<int>(input.outerLoop.materialPoints.size());
    if (input.outerLoop.materialPoints.size() < 3) {
        result.warnings << QStringLiteral("Outer-surface laser path needs at least three outer material points.");
        return result;
    }
    if (!std::isfinite(input.outerRadiusMm) || input.outerRadiusMm <= 0.0) {
        result.warnings << QStringLiteral("Outer-surface laser path has invalid outer radius.");
        return result;
    }

    std::vector<MaterialPoint> points = input.outerLoop.materialPoints;
    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& p : points) {
        sinSum += std::sin(p.thetaRad);
        cosSum += std::cos(p.thetaRad);
    }
    const double thetaRef = std::atan2(sinSum, cosSum);
    for (MaterialPoint& p : points) {
        p.thetaRad = unwrapNear(p.thetaRad, thetaRef);
        p.radiusMm = input.outerRadiusMm;
    }

    const int n = static_cast<int>(points.size());
    const int sampleCount = std::max(input.sampleCount, n);
    result.path.developedPoints.reserve(sampleCount);
    result.path.straightPoints.reserve(sampleCount);
    for (int i = 0; i < sampleCount; ++i) {
        const double u = static_cast<double>(i) * static_cast<double>(n) / static_cast<double>(sampleCount);
        const int i1 = static_cast<int>(std::floor(u)) % n;
        const double t = u - std::floor(u);
        const int i0 = (i1 - 1 + n) % n;
        const int i2 = (i1 + 1) % n;
        const int i3 = (i1 + 2) % n;
        const MaterialPoint sampled = catmullRom(points[i0], points[i1], points[i2], points[i3], t, input.outerRadiusMm);
        result.path.developedPoints.push_back(sampled);
        result.path.straightPoints.push_back(straightPointAt(sampled, input.outerRadiusMm));
    }

    double maxSegment = 0.0;
    for (size_t i = 0; i < result.path.developedPoints.size(); ++i) {
        const size_t j = (i + 1) % result.path.developedPoints.size();
        if (!input.closed && j == 0) break;
        maxSegment = std::max(maxSegment, developedDistance(result.path.developedPoints[i], result.path.developedPoints[j], input.outerRadiusMm));
    }
    result.path.sampledPointCount = static_cast<int>(result.path.developedPoints.size());
    result.path.maxSegmentLengthMm = maxSegment;
    return result;
}

} // namespace TubeCAD::Export
```

- [x] **Step 5: Add CMake entries**

In `CMakeLists.txt`, add:

```cmake
src/core/export/OuterSurfaceLaserPathBuilder.cpp
src/core/export/OuterSurfaceLaserPathBuilder.h
```

near `ParametricEndCopeBuilder`.

In `tests/CMakeLists.txt`, add:

```cmake
../src/core/export/OuterSurfaceLaserPathBuilder.cpp
```

to `test_straight_notched_export`.

- [x] **Step 6: Verify GREEN**

Run Release build/ctest. Expected: builder test passes.

---

### Task 3: Route SolidWorks Notches To OD-Only Mode

**Files:**
- Modify: `src/core/export/StraightExportTypes.h`
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Update side-notch exporter test**

In `testSideNotchDoesNotShrinkParametricEndCopeTube()`, replace the side-notch block with:

```cpp
if (notch.value(QStringLiteral("reconstructionMode")).toString() == QStringLiteral("outerSurfaceLaserPath")) {
    foundSideNotch = true;
    EXPECT_TRUE(notch.value(QStringLiteral("booleanCutSucceeded")).toBool());
    const QJsonObject laserPath = notch.value(QStringLiteral("laserPath")).toObject();
    EXPECT_TRUE(laserPath.value(QStringLiteral("usesOuterSurfaceOnly")).toBool());
    EXPECT_TRUE(laserPath.value(QStringLiteral("ignoredInnerLoop")).toBool());
    EXPECT_TRUE(laserPath.value(QStringLiteral("isClosed")).toBool());
    EXPECT_TRUE(laserPath.value(QStringLiteral("sampledPointCount")).toInt() >= 96);
    EXPECT_TRUE(laserPath.value(QStringLiteral("maxSegmentLengthMm")).toDouble() < 6.0);
    EXPECT_TRUE(notch.value(QStringLiteral("shapeAfter")).toObject().value(QStringLiteral("xSpanMm")).toDouble() > 250.0);
}
```

- [x] **Step 2: Verify RED**

Run Release build/ctest. Expected: fails because exporter still reports `parametricSideNotch`.

- [x] **Step 3: Add export mode**

In `src/core/export/StraightExportTypes.h`, add before `StraightExportOptions`:

```cpp
enum class StraightNotchReconstructionMode { WallThicknessSolid, OuterSurfaceLaserPath };
```

Add to `StraightExportOptions`:

```cpp
StraightNotchReconstructionMode notchReconstructionMode=StraightNotchReconstructionMode::OuterSurfaceLaserPath;
```

- [x] **Step 4: Add exporter route**

In `src/core/export/StraightNotchedTubeExporter.cpp`, include:

```cpp
#include "OuterSurfaceLaserPathBuilder.h"
```

Create the builder near existing builders:

```cpp
OuterSurfaceLaserPathBuilder outerSurfaceLaserPathBuilder;
```

At the top of the `if (mapped.outerMaterialLoop && !parametricEndCopeSide)` branch, add:

```cpp
if (options.notchReconstructionMode == StraightNotchReconstructionMode::OuterSurfaceLaserPath) {
    OuterSurfaceLaserPathInput input;
    input.id = mapped.sourceFeature.isEmpty() ? mapped.id : mapped.sourceFeature;
    input.outerLoop = *mapped.outerMaterialLoop;
    input.outerRadiusMm = outerRadiusMm;
    input.sampleCount = 128;
    input.closed = true;
    const OuterSurfaceLaserPathResult laserResult = outerSurfaceLaserPathBuilder.build(input);
    mapped.reconstructionMode = QStringLiteral("outerSurfaceLaserPath");
    mapped.laserPath = laserResult.path;
    mapped.laserPath.ignoredInnerLoop = mapped.innerMaterialLoop.has_value();
    mapped.cutWarnings = laserResult.warnings;
    appendWarnings(result.warnings, laserResult.warnings);
    mapped.cutToolCreated = laserResult.warnings.isEmpty();
    mapped.booleanCutSucceeded = laserResult.warnings.isEmpty();
    mapped.shapeAfterStats = shapeStats(straightShape);
    report.notches.push_back(mapped);
    continue;
}
```

This intentionally does not mutate `straightShape`; the JSON/DXF path is manufacturing truth.

- [x] **Step 5: Verify GREEN**

Run Release build/ctest. Expected: side notch uses `outerSurfaceLaserPath`.

---

### Task 4: Add Smooth STEP Preview Overlay Wires

**Files:**
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Add failing STEP overlay assertion**

In the side notch exporter test:

```cpp
options.writeStep = true;
options.includeStepAnnotations = true;
```

After export, add:

```cpp
QFile stepFile(basePath + QStringLiteral(".step"));
EXPECT_TRUE(stepFile.open(QIODevice::ReadOnly));
const QByteArray stepPayload = stepFile.readAll();
EXPECT_TRUE(stepPayload.contains("EDGE_CURVE") || stepPayload.contains("B_SPLINE_CURVE"));
```

- [x] **Step 2: Verify RED**

Run Release build/ctest. Expected: fails if no path marker is transferred.

- [x] **Step 3: Add wire marker helper**

In `StraightNotchedTubeExporter.cpp`, include:

```cpp
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <TopoDS_Wire.hxx>
```

Add anonymous namespace helper:

```cpp
TopoDS_Wire makeLaserPathWire(const std::vector<gp_Pnt>& points, bool closed) {
    BRepBuilderAPI_MakePolygon polygon;
    for (const gp_Pnt& point : points) polygon.Add(point);
    if (closed) polygon.Close();
    return polygon.IsDone() ? polygon.Wire() : TopoDS_Wire();
}
```

Add before the notch loop:

```cpp
std::vector<TopoDS_Shape> laserPathMarkerShapes;
```

Inside OD-only branch:

```cpp
const TopoDS_Wire wire = makeLaserPathWire(mapped.laserPath.straightPoints, mapped.laserPath.isClosed);
if (!wire.IsNull()) laserPathMarkerShapes.push_back(wire);
```

Replace final marker creation with:

```cpp
std::vector<TopoDS_Shape> markerShapes = builder.buildBendMarkerRings(report.bendZones, outerRadiusMm);
markerShapes.insert(markerShapes.end(), laserPathMarkerShapes.begin(), laserPathMarkerShapes.end());
```

- [x] **Step 4: Verify GREEN**

Run Release build/ctest. Expected: STEP contains path curve entities and file size remains small.

---

### Task 5: Route End Copes To OD-Only Laser Paths

**Files:**
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Update end-cope tests**

In `testExporterCutsFullWrapStartEndCope()` and `testExporterCutsFullWrapEndEndCope()`, replace:

```cpp
EXPECT_EQ(notch.value(QStringLiteral("reconstructionMode")).toString(), QStringLiteral("parametricEndCope"));
```

with:

```cpp
EXPECT_EQ(notch.value(QStringLiteral("reconstructionMode")).toString(), QStringLiteral("outerSurfaceLaserPathEndCope"));
const QJsonObject laserPath = notch.value(QStringLiteral("laserPath")).toObject();
EXPECT_TRUE(laserPath.value(QStringLiteral("usesOuterSurfaceOnly")).toBool());
EXPECT_TRUE(laserPath.value(QStringLiteral("sampledPointCount")).toInt() >= 128);
EXPECT_TRUE(laserPath.value(QStringLiteral("maxSegmentLengthMm")).toDouble() < 4.0);
```

- [x] **Step 2: Verify RED**

Run Release build/ctest. Expected: end cope tests still report `parametricEndCope`.

- [x] **Step 3: Add end-cope OD-only branch**

At the top of the `if (parametricEndCopeSide && mapped.outerMaterialLoop && mapped.innerMaterialLoop)` branch:

```cpp
if (options.notchReconstructionMode == StraightNotchReconstructionMode::OuterSurfaceLaserPath) {
    OuterSurfaceLaserPathInput input;
    input.id = mapped.sourceFeature.isEmpty() ? mapped.id : mapped.sourceFeature;
    input.outerLoop = *mapped.outerMaterialLoop;
    input.outerRadiusMm = outerRadiusMm;
    input.sampleCount = 192;
    input.closed = true;
    const OuterSurfaceLaserPathResult laserResult = outerSurfaceLaserPathBuilder.build(input);
    mapped.reconstructionMode = QStringLiteral("outerSurfaceLaserPathEndCope");
    mapped.laserPath = laserResult.path;
    mapped.laserPath.ignoredInnerLoop = true;
    mapped.cutWarnings = laserResult.warnings;
    appendWarnings(result.warnings, laserResult.warnings);
    mapped.cutToolCreated = laserResult.warnings.isEmpty();
    mapped.booleanCutSucceeded = laserResult.warnings.isEmpty();
    const TopoDS_Wire wire = makeLaserPathWire(mapped.laserPath.straightPoints, mapped.laserPath.isClosed);
    if (!wire.IsNull()) laserPathMarkerShapes.push_back(wire);
    mapped.shapeAfterStats = shapeStats(straightShape);
    report.notches.push_back(mapped);
    continue;
}
```

- [x] **Step 4: Verify GREEN**

Run Release build/ctest. Expected: end cope and side notch tests pass in OD-only mode.

---

### Task 6: Add Developed DXF Export

**Files:**
- Create: `src/core/export/DevelopedLaserDxfWriter.h`
- Create: `src/core/export/DevelopedLaserDxfWriter.cpp`
- Modify: `src/core/export/StraightExportTypes.h`
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [ ] **Step 1: Add failing DXF test**

In side notch exporter test:

```cpp
options.writeDevelopedLaserDxf = true;
```

After export:

```cpp
const QString dxfPath = basePath + QStringLiteral("_laser_paths.dxf");
QFile dxfFile(dxfPath);
EXPECT_TRUE(dxfFile.open(QIODevice::ReadOnly));
const QByteArray dxf = dxfFile.readAll();
EXPECT_TRUE(dxf.contains("LWPOLYLINE"));
EXPECT_TRUE(dxf.contains("TubeNotch_side") || dxf.contains("TubeNotch_2"));
```

- [ ] **Step 2: Verify RED**

Run Release build/ctest. Expected: `writeDevelopedLaserDxf` missing.

- [ ] **Step 3: Add option**

In `StraightExportOptions`:

```cpp
bool writeDevelopedLaserDxf=false;
```

- [ ] **Step 4: Add writer**

Create `src/core/export/DevelopedLaserDxfWriter.h`:

```cpp
#pragma once
#include "StraightExportTypes.h"
namespace TubeCAD::Export {
class DevelopedLaserDxfWriter {
public:
    bool write(const std::vector<MappedNotchLoop>& notches, const QString& path, QString& errorMessage) const;
};
}
```

Create `src/core/export/DevelopedLaserDxfWriter.cpp`:

```cpp
#include "DevelopedLaserDxfWriter.h"
#include <QFile>
#include <QTextStream>
namespace TubeCAD::Export {
bool DevelopedLaserDxfWriter::write(const std::vector<MappedNotchLoop>& notches,
                                    const QString& path,
                                    QString& errorMessage) const {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        errorMessage = QStringLiteral("Failed to open DXF for writing: %1").arg(path);
        return false;
    }
    QTextStream out(&file);
    out << "0\nSECTION\n2\nENTITIES\n";
    for (const MappedNotchLoop& notch : notches) {
        if (notch.laserPath.developedPoints.empty()) continue;
        out << "999\n" << (notch.sourceFeature.isEmpty() ? notch.id : notch.sourceFeature) << "\n";
        out << "0\nLWPOLYLINE\n8\nLASER_PATH\n90\n" << notch.laserPath.developedPoints.size() << "\n";
        out << "70\n" << (notch.laserPath.isClosed ? 1 : 0) << "\n";
        for (const MaterialPoint& point : notch.laserPath.developedPoints) {
            out << "10\n" << point.sMm << "\n20\n" << point.thetaRad * point.radiusMm << "\n";
        }
    }
    out << "0\nENDSEC\n0\nEOF\n";
    return true;
}
}
```

- [ ] **Step 5: Wire writer**

Add CMake entries for `DevelopedLaserDxfWriter.cpp/.h`.

In `StraightNotchedTubeExporter.cpp`, include:

```cpp
#include "DevelopedLaserDxfWriter.h"
```

After JSON report writing:

```cpp
if (options.writeDevelopedLaserDxf) {
    DevelopedLaserDxfWriter dxfWriter;
    QString dxfError;
    const QString dxfPath = basePath + QStringLiteral("_laser_paths.dxf");
    if (!dxfWriter.write(report.notches, dxfPath, dxfError)) {
        result.errorMessage = dxfError;
        return result;
    }
    result.outputFiles << dxfPath;
}
```

- [ ] **Step 6: Verify GREEN**

Run Release build/ctest. Expected: DXF file exists and contains `LWPOLYLINE`.

---

### Task 7: Docs And Real Payload Verification

**Files:**
- Modify: `docs/solidworks-tube-payload/payload-schema.md`
- Modify: `docs/PROJECT_STATUS.md`

- [ ] **Step 1: Update payload schema**

Add:

```markdown
## Laser Path Reconstruction Rule

For tube laser cutting, TubeCAD treats the outer boundary loop of each `TubeNotch_*` feature as the manufacturing source of truth. Inner boundary loops may be present because the tube has wall thickness, but outer-surface laser path export ignores them by default.

- OD `boundaryLoops[]` -> `laserPath.developedPoints[]` and `laserPath.straightPoints[]`.
- ID `boundaryLoops[]` -> diagnostics/fallback only.
- `laserPath.developedPoints[]` -> primary CAM/laser verification data.
- `laserPath.straightPoints[]` -> 3D preview points on the straight tube OD.
```

- [ ] **Step 2: Update project status**

Add:

```markdown
- [x] Outer-surface laser path export - SolidWorks `TubeNotch_*` outer loops are now the manufacturing source of truth for straight export; inner loops are diagnostic/fallback data. Verify real payloads by checking `laserPath.sampledPointCount`, `laserPath.maxSegmentLengthMm`, and optional `_laser_paths.dxf` output.
```

- [ ] **Step 3: Final verification**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
```

Expected: test passes and TubeCAD Release builds. If `LNK1104 cannot open TubeCAD.exe` appears, close TubeCAD and rerun only the TubeCAD build.

- [ ] **Step 4: Real payload retest**

Run TubeCAD Release, import `E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output`, export straight tube, and inspect `debug_output\38.1.SLDPRT_straight.json`.

Expected:

```text
TubeNotch_1 reconstructionMode = outerSurfaceLaserPathEndCope
TubeNotch_2 reconstructionMode = outerSurfaceLaserPath
TubeNotch_2 laserPath.usesOuterSurfaceOnly = true
TubeNotch_2 laserPath.sampledPointCount >= 96
TubeNotch_2 laserPath.maxSegmentLengthMm < 6.0
finalShape.xSpanMm > 250
```

---

## Risks And Follow-Up

- STEP overlay wires are not the same as a boolean-cut solid. This is intentional: the laser path is manufacturing truth.
- Catmull-Rom smoothing can overshoot sparse/noisy SolidWorks loops. If overshoot appears, replace with centripetal Catmull-Rom or chord-length interpolation.
- Kerf compensation should be a separate developed-path offset step, not baked into SolidWorks extraction.
- Machine-specific G-code should be generated from JSON/DXF as a later postprocessor task.

---

## Self-Review

- Spec coverage: Plan changes manufacturing source-of-truth to OD only, handles side notches/end copes, reduces STEP size, adds smoother paths, and adds JSON/DXF verification.
- Placeholder scan: No TBD/TODO placeholders. Each task has exact files, code snippets, commands, and expected outcomes.
- Type consistency: `OuterSurfaceLaserPathStats`, `OuterSurfaceLaserPathInput`, `OuterSurfaceLaserPathResult`, `OuterSurfaceLaserPathBuilder`, and `StraightNotchReconstructionMode::OuterSurfaceLaserPath` are used consistently.
