# Analytic Cylinder STEP Preview Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. Do not spawn parallel subagents unless the user explicitly re-approves it; this project has had Codex stability issues with many subagents.

**Goal:** Replace the dense faceted OD-only straight tube STEP preview with a lighter SolidWorks-like analytic cylindrical surface preview while keeping JSON `laserPath` as the manufacturing source of truth.

**Architecture:** Add an analytic preview backend beside the current `OuterSurfaceTrimmedTubeBuilder`. The new backend builds a `Geom_CylindricalSurface`, creates trim wires from OD laser paths in UV space, validates the OCCT topology, and falls back to the current faceted builder if pcurve/seam topology fails. Existing JSON laser path generation remains unchanged.

**Tech Stack:** C++17, Qt JSON, OpenCASCADE 7.9 installed under `C:\OpenCASCADE`, OCCT BRep/Geom2d/STEP, existing `OuterSurfaceLaserPathBuilder`, `OuterSurfaceTrimmedTubeBuilder`, `StraightNotchedTubeExporter`, Release-only CMake/MSBuild with GLEW workaround.

---

## Context And Decision

Current straight STEP output is correct geometrically but heavy visually because `OuterSurfaceTrimmedTubeBuilder` tessellates the OD cylinder into many planar triangular faces. SolidWorks looks lighter because it represents a tube as analytic cylindrical faces with trim boundaries, and viewer tessellation happens internally.

The next backend should:

- keep `laserPath.developedPoints` as manufacturing truth
- build STEP preview from an analytic `Geom_CylindricalSurface`
- use `U = thetaRad`, `V = sMm`
- create trim wires as 2D pcurves on the cylinder surface
- validate with `BRepCheck_Analyzer`
- call `BRepLib::SameParameter`
- fallback to the current faceted preview when analytic trim is invalid

Do not add DXF export in this plan.

---

## Research Basis

Read before implementation:

- `docs/research-occt-analytic-trimmed-cylinder-step.md`
- `docs/solidworks-tube-payload/outer-surface-laser-path-method.md`

Key OCCT facts:

- `Geom_CylindricalSurface` equation maps directly to TubeCAD developed coordinates.
- `BRepBuilderAPI_MakeFace` can build faces from a surface plus wires.
- Non-planar trim wires need pcurves.
- `BRep_Builder::UpdateEdge` and `BRepLib::SameParameter` are required validation/healing tools.
- `STEPControl_Writer` can export shell-based surface models.

---

## Files And Responsibilities

- Create: `src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.h`
  - Public input/result API for analytic preview generation.
- Create: `src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp`
  - Seam selection, UV conversion, pcurve wire construction, analytic cylinder face creation, validation, diagnostics.
- Modify: `src/core/export/StraightExportTypes.h`
  - Add preview geometry mode enum and report diagnostics.
- Modify: `src/core/export/StraightTubeStepWriter.cpp`
  - Serialize preview backend diagnostics.
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
  - Route OD-only preview through analytic backend first, faceted fallback second.
- Modify: `CMakeLists.txt`
  - Add new builder source/header to app target.
- Modify: `tests/CMakeLists.txt`
  - Add new builder source to `test_straight_notched_export`.
- Modify: `tests/Unit/test_straight_notched_export.cpp`
  - Add TDD coverage for diagnostics, full cylinder, seam selection, end cope, side notch, fallback routing.
- Modify: `docs/solidworks-tube-payload/outer-surface-laser-path-method.md`
  - Document analytic preview backend and fallback.
- Modify: `docs/PROJECT_STATUS.md`
  - Record current feature status and verification commands.

---

## Build And Test Commands

Use these commands for every verification step:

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

If `TubeCAD.exe` is locked, close the running TubeCAD app and rerun only the TubeCAD build.

---

### Task 1: Add Preview Backend Mode And JSON Diagnostics

**Files:**
- Modify: `src/core/export/StraightExportTypes.h`
- Modify: `src/core/export/StraightTubeStepWriter.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [ ] **Step 1: Write failing serialization test**

Add before `main()` in `tests/Unit/test_straight_notched_export.cpp`:

```cpp
static int testStraightReportSerializesPreviewGeometryDiagnostics() {
    using namespace TubeCAD::Export;
    StraightTubeReport report;
    report.tubeId = 1;
    report.tubeName = QStringLiteral("AnalyticPreviewReport");
    report.outerDiameterMm = 38.1;
    report.wallThicknessMm = 2.0;
    report.developedLengthMm = 291.0;
    report.previewGeometryMode = QStringLiteral("analyticTrimmedCylinder");
    report.previewGeometryFallbackUsed = false;
    report.previewGeometryWarnings << QStringLiteral("diagnostic warning");

    const QJsonObject json = report.toJson();
    EXPECT_EQ(json.value(QStringLiteral("previewGeometryMode")).toString(),
              QStringLiteral("analyticTrimmedCylinder"));
    EXPECT_TRUE(!json.value(QStringLiteral("previewGeometryFallbackUsed")).toBool());
    EXPECT_EQ(json.value(QStringLiteral("previewGeometryWarnings")).toArray().size(), 1);
    return 0;
}
```

Add to `main()` before other exporter tests:

```cpp
EXPECT_EQ(testStraightReportSerializesPreviewGeometryDiagnostics(), 0);
```

- [ ] **Step 2: Verify RED**

Run the focused build/test command.

Expected: compile fails because `StraightTubeReport::previewGeometryMode`, `previewGeometryFallbackUsed`, and `previewGeometryWarnings` do not exist.

- [ ] **Step 3: Add mode enum and report fields**

In `src/core/export/StraightExportTypes.h`, add after `StraightNotchReconstructionMode`:

```cpp
enum class StraightPreviewGeometryMode {
    FacetedOuterSurface,
    AnalyticTrimmedCylinder
};

inline QString straightPreviewGeometryModeName(StraightPreviewGeometryMode mode) {
    switch (mode) {
        case StraightPreviewGeometryMode::FacetedOuterSurface:
            return QStringLiteral("facetedOuterSurface");
        case StraightPreviewGeometryMode::AnalyticTrimmedCylinder:
            return QStringLiteral("analyticTrimmedCylinder");
    }
    return QStringLiteral("facetedOuterSurface");
}
```

Add to `StraightExportOptions`:

```cpp
StraightPreviewGeometryMode previewGeometryMode=StraightPreviewGeometryMode::AnalyticTrimmedCylinder;
```

Add to `StraightTubeReport`:

```cpp
QString previewGeometryMode=QStringLiteral("facetedOuterSurface");
bool previewGeometryFallbackUsed=false;
QStringList previewGeometryWarnings;
```

- [ ] **Step 4: Serialize diagnostics**

In `StraightTubeStepWriter.cpp`, in `StraightTubeReport::toJson()`, insert:

```cpp
root.insert(QStringLiteral("previewGeometryMode"), previewGeometryMode);
root.insert(QStringLiteral("previewGeometryFallbackUsed"), previewGeometryFallbackUsed);
root.insert(QStringLiteral("previewGeometryWarnings"), stringListToJson(previewGeometryWarnings));
```

Use the existing local JSON object variable name. If the function uses `object` instead of `root`, insert the same fields into `object`.

- [ ] **Step 5: Verify GREEN**

Run the focused build/test command.

Expected: serialization test passes.

---

### Task 2: Create Analytic Full-Cylinder Preview Builder

**Files:**
- Create: `src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.h`
- Create: `src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [ ] **Step 1: Write failing builder test**

Add include:

```cpp
#include <core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.h>
```

Add before `main()`:

```cpp
static int countFaces(const TopoDS_Shape& shape) {
    int count = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        ++count;
    }
    return count;
}

static int testAnalyticCylinderPreviewBuildsSingleSmoothTubeFace() {
    using namespace TubeCAD::Export;
    OuterSurfaceAnalyticCylinderPreviewInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;

    OuterSurfaceAnalyticCylinderPreviewBuilder builder;
    const OuterSurfaceAnalyticCylinderPreviewResult result = builder.build(input);

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.usedAnalyticCylinder);
    EXPECT_TRUE(!result.usedFallback);
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) <= 2);
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testAnalyticCylinderPreviewBuildsSingleSmoothTubeFace(), 0);
```

- [ ] **Step 2: Verify RED**

Run the focused build/test command.

Expected: compile fails because `OuterSurfaceAnalyticCylinderPreviewBuilder.h` does not exist.

- [ ] **Step 3: Create header**

Create `src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.h`:

```cpp
#pragma once

#include "OuterSurfaceTrimmedTubeBuilder.h"

namespace TubeCAD::Export {

struct OuterSurfaceAnalyticCylinderPreviewInput {
    double developedLengthMm=0;
    double outerRadiusMm=0;
    std::optional<OuterSurfaceLaserPathStats> startCope;
    std::optional<OuterSurfaceLaserPathStats> endCope;
    std::vector<OuterSurfaceLaserPathStats> sideNotches;
};

struct OuterSurfaceAnalyticCylinderPreviewResult {
    TopoDS_Shape shape;
    bool usedAnalyticCylinder=false;
    bool usedFallback=false;
    QStringList warnings;
};

class OuterSurfaceAnalyticCylinderPreviewBuilder {
public:
    OuterSurfaceAnalyticCylinderPreviewResult build(const OuterSurfaceAnalyticCylinderPreviewInput& input) const;
};

} // namespace TubeCAD::Export
```

- [ ] **Step 4: Create minimal full-cylinder implementation**

Create `src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp`:

```cpp
#include "OuterSurfaceAnalyticCylinderPreviewBuilder.h"

#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepLib.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Precision.hxx>
#include <gp_Ax3.hxx>

#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Export {
namespace {
constexpr double kTwoPi = 2.0 * M_PI;

Handle(Geom_CylindricalSurface) makeCylinderSurface(double radiusMm) {
    // Cylinder axis is X in straight tube coordinates. OCCT cylinder V follows Ax3 ZDirection.
    gp_Ax3 axis(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(1.0, 0.0, 0.0), gp_Dir(0.0, 1.0, 0.0));
    return new Geom_CylindricalSurface(axis, radiusMm);
}
}

OuterSurfaceAnalyticCylinderPreviewResult OuterSurfaceAnalyticCylinderPreviewBuilder::build(
    const OuterSurfaceAnalyticCylinderPreviewInput& input) const {
    OuterSurfaceAnalyticCylinderPreviewResult result;
    if (!std::isfinite(input.developedLengthMm) || input.developedLengthMm <= 0.0 ||
        !std::isfinite(input.outerRadiusMm) || input.outerRadiusMm <= 0.0) {
        result.warnings << QStringLiteral("Invalid dimensions for analytic cylinder preview.");
        return result;
    }

    const Handle(Geom_CylindricalSurface) surface = makeCylinderSurface(input.outerRadiusMm);
    BRepBuilderAPI_MakeFace faceMaker(
        surface,
        0.0,
        kTwoPi,
        0.0,
        input.developedLengthMm,
        Precision::Confusion());
    if (!faceMaker.IsDone()) {
        result.warnings << QStringLiteral("Failed to build analytic cylinder face.");
        return result;
    }

    result.shape = faceMaker.Face();
    BRepLib::SameParameter(result.shape, 1.0e-5, Standard_True);
    if (!BRepCheck_Analyzer(result.shape).IsValid()) {
        result.warnings << QStringLiteral("Analytic cylinder face failed BRep validation.");
        result.shape.Nullify();
        return result;
    }

    result.usedAnalyticCylinder = true;
    return result;
}

} // namespace TubeCAD::Export
```

- [ ] **Step 5: Add CMake entries**

In `CMakeLists.txt`, add near `OuterSurfaceTrimmedTubeBuilder`:

```cmake
src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp
src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.h
```

In `tests/CMakeLists.txt`, add to `test_straight_notched_export`:

```cmake
../src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp
```

- [ ] **Step 6: Verify GREEN**

Run the focused build/test command.

Expected: full-cylinder analytic builder test passes.

---

### Task 3: Add Seam Selection And UV Conversion Helpers

**Files:**
- Modify: `src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [ ] **Step 1: Write seam regression test**

Add before `main()`:

```cpp
static int testAnalyticPreviewKeepsSideNotchUvContinuousAcrossZeroTheta() {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.usesOuterSurfaceOnly = true;
    path.isClosed = true;
    path.developedPoints = {
        {120.0, 6.20, 19.05},
        {130.0, 6.25, 19.05},
        {140.0, 0.02, 19.05},
        {130.0, 0.08, 19.05}
    };

    OuterSurfaceAnalyticCylinderPreviewInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.sideNotches.push_back(path);

    OuterSurfaceAnalyticCylinderPreviewBuilder builder;
    const OuterSurfaceAnalyticCylinderPreviewResult result = builder.build(input);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.usedAnalyticCylinder || result.usedFallback);
    EXPECT_TRUE(!result.warnings.contains(QStringLiteral("side notch theta span crosses analytic seam")));
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testAnalyticPreviewKeepsSideNotchUvContinuousAcrossZeroTheta(), 0);
```

- [ ] **Step 2: Verify RED**

Run the focused build/test command.

Expected: the test currently passes with a plain cylinder but does not actually trim the notch. Keep it as a guard for Task 5; the implementation in this task prepares the seam logic.

- [ ] **Step 3: Add seam selector helpers**

In the anonymous namespace of `OuterSurfaceAnalyticCylinderPreviewBuilder.cpp`, add:

```cpp
double normalizeTheta(double theta) {
    while (theta < 0.0) theta += kTwoPi;
    while (theta >= kTwoPi) theta -= kTwoPi;
    return theta;
}

double unwrapNear(double theta, double reference) {
    double out = theta;
    while (out - reference > M_PI) out -= kTwoPi;
    while (out - reference < -M_PI) out += kTwoPi;
    return out;
}

double circularMeanTheta(const std::vector<MaterialPoint>& points) {
    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& point : points) {
        sinSum += std::sin(point.thetaRad);
        cosSum += std::cos(point.thetaRad);
    }
    return normalizeTheta(std::atan2(sinSum, cosSum));
}

double chooseSeamOffset(const OuterSurfaceAnalyticCylinderPreviewInput& input) {
    if (input.sideNotches.empty()) {
        return 0.0;
    }
    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const OuterSurfaceLaserPathStats& path : input.sideNotches) {
        const double center = circularMeanTheta(path.developedPoints);
        sinSum += std::sin(center + M_PI);
        cosSum += std::cos(center + M_PI);
    }
    return normalizeTheta(std::atan2(sinSum, cosSum));
}

gp_Pnt2d uvPoint(const MaterialPoint& point, double seamOffset) {
    const double shifted = normalizeTheta(point.thetaRad - seamOffset);
    return gp_Pnt2d(shifted, point.sMm);
}
```

Add the include:

```cpp
#include <gp_Pnt2d.hxx>
```

- [ ] **Step 4: Use seam offset when creating the cylinder coordinate system**

Replace `makeCylinderSurface(double radiusMm)` with:

```cpp
Handle(Geom_CylindricalSurface) makeCylinderSurface(double radiusMm, double seamOffset) {
    const double c = std::cos(seamOffset);
    const double s = std::sin(seamOffset);
    gp_Ax3 axis(
        gp_Pnt(0.0, 0.0, 0.0),
        gp_Dir(1.0, 0.0, 0.0),
        gp_Dir(0.0, c, s));
    return new Geom_CylindricalSurface(axis, radiusMm);
}
```

In `build()`, before creating the surface:

```cpp
const double seamOffset = chooseSeamOffset(input);
const Handle(Geom_CylindricalSurface) surface = makeCylinderSurface(input.outerRadiusMm, seamOffset);
```

- [ ] **Step 5: Verify GREEN**

Run the focused build/test command.

Expected: seam regression test and full-cylinder test pass.

---

### Task 4: Add Analytic End-Cope Outer Boundary Trim

**Files:**
- Modify: `src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [ ] **Step 1: Write failing end-cope analytic test**

Add before `main()`:

```cpp
static OuterSurfaceLaserPathStats makeSyntheticFullWrapCope(double baseS, double amplitude, double radius) {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.usesOuterSurfaceOnly = true;
    path.ignoredInnerLoop = true;
    path.isClosed = true;
    path.sampledPointCount = 96;
    for (int i = 0; i < 96; ++i) {
        const double theta = 2.0 * M_PI * static_cast<double>(i) / 96.0;
        const double s = baseS + amplitude * std::sin(theta);
        path.developedPoints.push_back({s, theta, radius});
        path.straightPoints.push_back(gp_Pnt(s, radius * std::cos(theta), radius * std::sin(theta)));
    }
    return path;
}

static int testAnalyticCylinderPreviewBuildsEndCopeTrimWithoutFacetedGrid() {
    using namespace TubeCAD::Export;
    OuterSurfaceAnalyticCylinderPreviewInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);

    OuterSurfaceAnalyticCylinderPreviewBuilder builder;
    const OuterSurfaceAnalyticCylinderPreviewResult result = builder.build(input);
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.usedAnalyticCylinder);
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) <= 3);
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testAnalyticCylinderPreviewBuildsEndCopeTrimWithoutFacetedGrid(), 0);
```

- [ ] **Step 2: Verify RED**

Run the focused build/test command.

Expected: test fails because current builder ignores end-cope paths and returns rectangular full cylinder.

- [ ] **Step 3: Add UV pcurve edge helper**

In `OuterSurfaceAnalyticCylinderPreviewBuilder.cpp`, add includes:

```cpp
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <Geom2dAPI_PointsToBSpline.hxx>
#include <TColgp_Array1OfPnt2d.hxx>
#include <TopoDS_Wire.hxx>
```

Add helper:

```cpp
TopoDS_Edge makePcurveEdge(const std::vector<gp_Pnt2d>& points,
                           const Handle(Geom_CylindricalSurface)& surface) {
    if (points.size() < 2) {
        return TopoDS_Edge();
    }
    TColgp_Array1OfPnt2d array(1, static_cast<Standard_Integer>(points.size()));
    for (Standard_Integer i = 1; i <= array.Upper(); ++i) {
        array.SetValue(i, points[static_cast<size_t>(i - 1)]);
    }
    Geom2dAPI_PointsToBSpline fit(array, 3, 8, GeomAbs_C2, 1.0e-4);
    if (!fit.IsDone()) {
        return TopoDS_Edge();
    }
    BRepBuilderAPI_MakeEdge edgeMaker(fit.Curve(), surface);
    return edgeMaker.IsDone() ? edgeMaker.Edge() : TopoDS_Edge();
}
```

- [ ] **Step 4: Add full-wrap boundary wire helper**

Add helper:

```cpp
std::vector<gp_Pnt2d> sortedFullWrapUv(const OuterSurfaceLaserPathStats& path,
                                       double seamOffset,
                                       double fallbackS) {
    std::vector<gp_Pnt2d> points;
    points.reserve(path.developedPoints.size() + 1);
    for (const MaterialPoint& point : path.developedPoints) {
        points.push_back(uvPoint(point, seamOffset));
    }
    std::sort(points.begin(), points.end(), [](const gp_Pnt2d& a, const gp_Pnt2d& b) {
        return a.X() < b.X();
    });
    if (points.empty()) {
        points.push_back(gp_Pnt2d(0.0, fallbackS));
        points.push_back(gp_Pnt2d(kTwoPi, fallbackS));
    } else {
        points.insert(points.begin(), gp_Pnt2d(0.0, points.front().Y()));
        points.push_back(gp_Pnt2d(kTwoPi, points.back().Y()));
    }
    return points;
}

TopoDS_Wire makeEndCopeOuterBoundary(const OuterSurfaceAnalyticCylinderPreviewInput& input,
                                     const Handle(Geom_CylindricalSurface)& surface,
                                     double seamOffset) {
    const std::vector<gp_Pnt2d> start = input.startCope
        ? sortedFullWrapUv(*input.startCope, seamOffset, 0.0)
        : std::vector<gp_Pnt2d>{gp_Pnt2d(0.0, 0.0), gp_Pnt2d(kTwoPi, 0.0)};
    const std::vector<gp_Pnt2d> end = input.endCope
        ? sortedFullWrapUv(*input.endCope, seamOffset, input.developedLengthMm)
        : std::vector<gp_Pnt2d>{gp_Pnt2d(0.0, input.developedLengthMm), gp_Pnt2d(kTwoPi, input.developedLengthMm)};

    std::vector<gp_Pnt2d> boundary = start;
    boundary.push_back(gp_Pnt2d(kTwoPi, end.back().Y()));
    for (auto it = end.rbegin(); it != end.rend(); ++it) {
        boundary.push_back(*it);
    }
    boundary.push_back(gp_Pnt2d(0.0, start.front().Y()));

    const TopoDS_Edge edge = makePcurveEdge(boundary, surface);
    if (edge.IsNull()) {
        return TopoDS_Wire();
    }
    BRepBuilderAPI_MakeWire wireMaker(edge);
    return wireMaker.IsDone() ? wireMaker.Wire() : TopoDS_Wire();
}
```

- [ ] **Step 5: Use custom boundary when an end cope exists**

In `build()`, replace the rectangular face creation branch with:

```cpp
TopoDS_Shape candidate;
if (input.startCope || input.endCope) {
    const TopoDS_Wire outerWire = makeEndCopeOuterBoundary(input, surface, seamOffset);
    if (outerWire.IsNull()) {
        result.warnings << QStringLiteral("Failed to build analytic end-cope outer boundary wire.");
        return result;
    }
    BRepBuilderAPI_MakeFace faceMaker(surface, outerWire, Standard_True);
    if (!faceMaker.IsDone()) {
        result.warnings << QStringLiteral("Failed to build analytic end-cope cylinder face.");
        return result;
    }
    candidate = faceMaker.Face();
} else {
    BRepBuilderAPI_MakeFace faceMaker(surface, 0.0, kTwoPi, 0.0, input.developedLengthMm, Precision::Confusion());
    if (!faceMaker.IsDone()) {
        result.warnings << QStringLiteral("Failed to build analytic cylinder face.");
        return result;
    }
    candidate = faceMaker.Face();
}
```

Then run validation on `candidate` and assign `result.shape = candidate`.

- [ ] **Step 6: Verify GREEN**

Run the focused build/test command.

Expected: end-cope analytic preview test passes. If `BRepBuilderAPI_MakeFace(surface, outerWire, Standard_True)` is not available in local OCCT headers, replace it with `BRepBuilderAPI_MakeFace faceMaker(surface, Standard_False, Precision::Confusion()); faceMaker.Add(outerWire);`.

---

### Task 5: Add Side-Notch Hole Trims

**Files:**
- Modify: `src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing side-notch hole test**

Add before `main()`:

```cpp
static OuterSurfaceLaserPathStats makeSyntheticSideNotchPath(double radius) {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.usesOuterSurfaceOnly = true;
    path.ignoredInnerLoop = true;
    path.isClosed = true;
    path.sampledPointCount = 96;
    for (int i = 0; i < 96; ++i) {
        const double a = 2.0 * M_PI * static_cast<double>(i) / 96.0;
        const double s = 190.0 + 28.0 * std::cos(a);
        const double theta = 1.55 + 0.75 * std::sin(a);
        path.developedPoints.push_back({s, theta, radius});
        path.straightPoints.push_back(gp_Pnt(s, radius * std::cos(theta), radius * std::sin(theta)));
    }
    return path;
}

static int testAnalyticCylinderPreviewAddsSideNotchHoleWithoutFacetedGrid() {
    using namespace TubeCAD::Export;
    OuterSurfaceAnalyticCylinderPreviewInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);
    input.sideNotches.push_back(makeSyntheticSideNotchPath(19.05));

    OuterSurfaceAnalyticCylinderPreviewBuilder builder;
    const OuterSurfaceAnalyticCylinderPreviewResult result = builder.build(input);
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.usedAnalyticCylinder);
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) <= 6);
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testAnalyticCylinderPreviewAddsSideNotchHoleWithoutFacetedGrid(), 0);
```

- [x] **Step 2: Verify RED**

Run the focused build/test command.

Expected: test fails because side holes are not added yet.

- [x] **Step 3: Add side hole wire helper**

In `OuterSurfaceAnalyticCylinderPreviewBuilder.cpp`, add:

```cpp
TopoDS_Wire makeSideHoleWire(const OuterSurfaceLaserPathStats& path,
                             const Handle(Geom_CylindricalSurface)& surface,
                             double seamOffset,
                             QStringList& warnings) {
    if (path.developedPoints.size() < 4) {
        warnings << QStringLiteral("Analytic side notch needs at least four laser path points.");
        return TopoDS_Wire();
    }

    std::vector<gp_Pnt2d> uv;
    uv.reserve(path.developedPoints.size() + 1);
    for (const MaterialPoint& point : path.developedPoints) {
        uv.push_back(uvPoint(point, seamOffset));
    }
    double uMin = uv.front().X();
    double uMax = uv.front().X();
    for (const gp_Pnt2d& point : uv) {
        uMin = std::min(uMin, point.X());
        uMax = std::max(uMax, point.X());
    }
    if (uMax - uMin > M_PI) {
        warnings << QStringLiteral("side notch theta span crosses analytic seam");
        return TopoDS_Wire();
    }
    uv.push_back(uv.front());

    const TopoDS_Edge edge = makePcurveEdge(uv, surface);
    if (edge.IsNull()) {
        warnings << QStringLiteral("Failed to build analytic side-notch pcurve edge.");
        return TopoDS_Wire();
    }
    BRepBuilderAPI_MakeWire wireMaker(edge);
    return wireMaker.IsDone() ? wireMaker.Wire() : TopoDS_Wire();
}
```

- [x] **Step 4: Add holes to face**

After creating the face with outer boundary, add side holes:

```cpp
BRepBuilderAPI_MakeFace faceMaker(surface, outerWire, Standard_True);
for (const OuterSurfaceLaserPathStats& sideNotch : input.sideNotches) {
    const TopoDS_Wire holeWire = makeSideHoleWire(sideNotch, surface, seamOffset, result.warnings);
    if (holeWire.IsNull()) {
        return result;
    }
    faceMaker.Add(holeWire);
}
if (!faceMaker.IsDone()) {
    result.warnings << QStringLiteral("Failed to build analytic cylinder face with side-notch holes.");
    return result;
}
candidate = faceMaker.Face();
```

If using the `Init(surface, false)` form from Task 4, add the outer wire first and then the side hole wires in the same `faceMaker`.

- [x] **Step 5: Verify GREEN**

Run the focused build/test command.

Expected: side notch analytic preview test passes.

---

### Task 6: Route Exporter Through Analytic Preview With Faceted Fallback

**Files:**
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Modify: `CMakeLists.txt`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Update exporter test expectations**

In `testSideNotchDoesNotShrinkParametricEndCopeTube()`, after parsing the JSON report, add:

```cpp
EXPECT_EQ(document.object().value(QStringLiteral("previewGeometryMode")).toString(),
          QStringLiteral("analyticTrimmedCylinder"));
EXPECT_TRUE(!document.object().value(QStringLiteral("previewGeometryFallbackUsed")).toBool());
EXPECT_TRUE(document.object().value(QStringLiteral("finalShape")).toObject().value(QStringLiteral("faceCount")).toInt() < 50);
```

Keep the existing `laserPath.sampledPointCount >= 384` and `maxSegmentLengthMm < 2.0` assertions.

- [x] **Step 2: Verify RED**

Run the focused build/test command.

Expected: exporter still uses faceted preview and `faceCount` is high.

- [x] **Step 3: Include analytic builder**

In `StraightNotchedTubeExporter.cpp`, add:

```cpp
#include "OuterSurfaceAnalyticCylinderPreviewBuilder.h"
```

- [x] **Step 4: Route analytic first, fallback second**

Replace the current block that directly calls `OuterSurfaceTrimmedTubeBuilder` with:

```cpp
if (options.notchReconstructionMode == StraightNotchReconstructionMode::OuterSurfaceLaserPath &&
    (outerSurfaceTrimInput.startCope || outerSurfaceTrimInput.endCope || !outerSurfaceTrimInput.sideNotches.empty())) {
    if (options.previewGeometryMode == StraightPreviewGeometryMode::AnalyticTrimmedCylinder) {
        OuterSurfaceAnalyticCylinderPreviewInput analyticInput;
        analyticInput.developedLengthMm = outerSurfaceTrimInput.developedLengthMm;
        analyticInput.outerRadiusMm = outerSurfaceTrimInput.outerRadiusMm;
        analyticInput.startCope = outerSurfaceTrimInput.startCope;
        analyticInput.endCope = outerSurfaceTrimInput.endCope;
        analyticInput.sideNotches = outerSurfaceTrimInput.sideNotches;

        OuterSurfaceAnalyticCylinderPreviewBuilder analyticBuilder;
        const OuterSurfaceAnalyticCylinderPreviewResult analyticResult = analyticBuilder.build(analyticInput);
        report.previewGeometryMode = QStringLiteral("analyticTrimmedCylinder");
        report.previewGeometryWarnings = analyticResult.warnings;
        appendWarnings(result.warnings, analyticResult.warnings);
        if (!analyticResult.shape.IsNull()) {
            straightShape = analyticResult.shape;
        } else {
            report.previewGeometryFallbackUsed = true;
        }
    } else {
        report.previewGeometryMode = QStringLiteral("facetedOuterSurface");
        report.previewGeometryFallbackUsed = true;
    }

    if (report.previewGeometryFallbackUsed) {
        OuterSurfaceTrimmedTubeBuilder outerSurfaceTrimmedTubeBuilder;
        const OuterSurfaceTrimmedTubeResult trimResult = outerSurfaceTrimmedTubeBuilder.build(outerSurfaceTrimInput);
        appendWarnings(result.warnings, trimResult.warnings);
        report.previewGeometryWarnings += trimResult.warnings;
        if (!trimResult.shape.IsNull()) {
            straightShape = trimResult.shape;
        }
    }
}
```

- [x] **Step 5: Verify GREEN**

Run the focused build/test command.

Expected: exporter uses `analyticTrimmedCylinder`, no fallback, and final `faceCount < 50`.

---

### Task 7: STEP Entity And Real Payload Verification

**Files:**
- Modify: `tests/Unit/test_straight_notched_export.cpp`
- Modify: `docs/solidworks-tube-payload/outer-surface-laser-path-method.md`
- Modify: `docs/PROJECT_STATUS.md`

- [ ] **Step 1: Add STEP content assertion**

In `testSideNotchDoesNotShrinkParametricEndCopeTube()`, after reading `stepPayload`, add:

```cpp
EXPECT_TRUE(stepPayload.contains("CYLINDRICAL_SURFACE") ||
            stepPayload.contains("ADVANCED_FACE"));
EXPECT_TRUE(stepPayload.size() < 900000);
```

Use `900000` bytes as the first threshold because the current faceted output observed during manual testing was about `1.59 MB`. If analytic output is slightly above this but face count is low, inspect the STEP and adjust to a measured threshold with a comment explaining the measured file size.

- [ ] **Step 2: Verify tests**

Run the focused build/test command.

Expected: all straight notched export tests pass.

- [ ] **Step 3: Build TubeCAD Release**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
```

Expected: `build\bin\Release\TubeCAD.exe` builds successfully.

- [ ] **Step 4: Update method doc**

Append to `docs/solidworks-tube-payload/outer-surface-laser-path-method.md`:

```markdown
## Analytic STEP Preview Backend

TubeCAD now attempts an analytic cylindrical STEP preview before falling back to the faceted OD patch preview.

- `laserPath` remains the manufacturing source of truth.
- Analytic preview uses `Geom_CylindricalSurface`.
- UV mapping is `U = thetaRad`, `V = sMm`.
- Side notch loops become pcurve hole wires.
- End copes become custom outer boundary pcurves.
- If seam handling, pcurve construction, or BRep validation fails, TubeCAD falls back to `OuterSurfaceTrimmedTubeBuilder`.

Check these report fields:

- `previewGeometryMode`
- `previewGeometryFallbackUsed`
- `previewGeometryWarnings`
```

- [ ] **Step 5: Update project status**

Add to `docs/PROJECT_STATUS.md`:

```markdown
- Analytic cylinder STEP preview planned/implemented for SolidWorks OD-only straight export. Current manufacturing truth remains JSON `laserPath`; analytic STEP is display optimization with faceted fallback.
```

- [ ] **Step 6: Manual real payload verification**

Ask the user to:

1. Close TubeCAD if it is running.
2. Open `build\bin\Release\TubeCAD.exe`.
3. Import `E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output`.
4. Export straight output.
5. Report back when `debug_output\38.1.SLDPRT_straight.json` and `.step` have new timestamps.

Then inspect:

```powershell
$j = Get-Content debug_output\38.1.SLDPRT_straight.json -Raw | ConvertFrom-Json
$j.previewGeometryMode
$j.previewGeometryFallbackUsed
$j.previewGeometryWarnings
$j.finalShape
Get-Item debug_output\38.1.SLDPRT_straight.step | Select-Object Name,Length,LastWriteTime
```

Expected:

```text
previewGeometryMode = analyticTrimmedCylinder
previewGeometryFallbackUsed = false
finalShape.faceCount < 50
STEP size substantially smaller than the faceted output
SolidWorks/TubeCAD viewer shows much fewer surface grid lines
```

---

## Fallback Policy

Never let analytic preview failure break export.

If any of these fail:

- pcurve wire creation
- seam span validation
- `BRepBuilderAPI_MakeFace`
- `BRepLib::SameParameter`
- `BRepCheck_Analyzer`

Then:

1. Add the reason to `previewGeometryWarnings`.
2. Set `previewGeometryFallbackUsed = true`.
3. Build current faceted preview with `OuterSurfaceTrimmedTubeBuilder`.
4. Keep JSON `laserPath` unchanged.

---

## Risks And Mitigations

### Risk: seam crossing at `theta = 0 / 2*pi`

Mitigation:

- choose a seam offset away from side notch centers
- unwrap theta relative to seam offset
- reject/fallback when a side notch UV span is greater than `pi`

### Risk: invalid pcurve wire orientation

Mitigation:

- build tests for end cope and side hole separately
- validate every candidate face with `BRepCheck_Analyzer`
- fallback on invalid face

### Risk: OCCT API constructor differences

Mitigation:

- local OCCT is installed under `C:\OpenCASCADE`
- if a constructor in the plan does not compile, inspect the local header in `C:\OpenCASCADE\occt-vc144-64\inc`
- keep behavior unchanged and only adjust the API call form

### Risk: STEP viewer still shows more edges than SolidWorks

Mitigation:

- success metric is lower face count and smaller STEP size first
- visual parity is secondary and verified manually
- if needed later, move from BSpline-through-points pcurves to fewer fitted curves with larger tolerance

---

## Self-Review

- Spec coverage: Plan covers analytic cylinder, pcurves, seam handling, end copes, side notch holes, fallback, JSON diagnostics, tests, docs, and real payload verification.
- Placeholder scan: No placeholder steps; every task includes concrete files, code snippets, commands, and expected results.
- Type consistency: `OuterSurfaceAnalyticCylinderPreviewBuilder`, `OuterSurfaceAnalyticCylinderPreviewInput`, `OuterSurfaceAnalyticCylinderPreviewResult`, and `StraightPreviewGeometryMode::AnalyticTrimmedCylinder` are defined before use.
- Scope: DXF/export postprocessor work is explicitly excluded; this plan only changes STEP preview display geometry.
