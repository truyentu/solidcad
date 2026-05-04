# CAM-Safe Single Trimmed Cylinder STEP Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. Do not spawn parallel subagents unless the user explicitly re-approves it; this project has had Codex stability issues with many subagents.

**Goal:** Add a CAM-safe STEP backend that exports the OD tube as a single/low-face analytic trimmed cylindrical surface, so LaserCAM/OpenCascade does not misread preview strip seams as toolpath edges.

**Architecture:** Keep the current strip-based `OuterSurfaceAnalyticCylinderPreviewBuilder` as visual fallback only. Add a separate CAM-safe builder that attempts one `Geom_CylindricalSurface` `TopoDS_Face` with pcurve outer boundary for end copes and pcurve inner hole wires for side notches; validate topology strictly and report `camSafe=false` instead of silently treating strip fallback as CAM-safe.

**Tech Stack:** C++17, Qt JSON, OpenCASCADE 7.9 under `C:\OpenCASCADE`, OCCT `Geom_CylindricalSurface`, pcurves, `BRepBuilderAPI_MakeFace`, `BRepLib::BuildCurves3d`, `BRepLib::SameParameter`, `BRepCheck_Analyzer`, Release-only CMake/MSBuild with GLEW workaround.

---

## Context

Current output is visually improved but not CAM-safe:

- Real payload JSON shows `previewGeometryMode=analyticTrimmedCylinder`, `previewGeometryFallbackUsed=false`.
- STEP contained `CYLINDRICAL_SURFACE=112`, `ADVANCED_FACE=112`, `EDGE_CURVE=448`, `B_SPLINE_CURVE=592`.
- The blue longitudinal lines are topological edges between analytic strip faces.
- This can confuse LaserCAM/OpenCascade because strip seams may be interpreted as cut/toolpath boundaries.

CAM-safe success criteria:

- No artificial longitudinal strip seams.
- Primary OD body is one trimmed analytic cylindrical face, or a very small number if OCCT requires a seam split.
- End cope is represented by the outer face boundary.
- Side notch is represented by inner `FACE_BOUND` hole wire(s).
- If single-face topology fails, export must report `camSafeStep=false`; strip fallback is visual only.

---

## Build And Test Commands

Use for every verification:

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

---

## Files And Responsibilities

- Create: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.h`
  - Public input/result API for CAM-safe single/low-face trimmed cylinder.
- Create: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
  - Seam selection, UV loop conversion, pcurve wire construction, single-face build, validation, entity diagnostics.
- Modify: `src/core/export/StraightExportTypes.h`
  - Add CAM-safe report fields.
- Modify: `src/core/export/StraightTubeStepWriter.cpp`
  - Serialize CAM-safe diagnostics to JSON.
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
  - Try CAM-safe builder first; run strip analytic preview only as visual fallback.
- Modify: `CMakeLists.txt`
  - Add new builder to app target.
- Modify: `tests/CMakeLists.txt`
  - Add new builder to focused test target.
- Modify: `tests/Unit/test_straight_notched_export.cpp`
  - Add TDD coverage for diagnostics, builder, exporter routing, and STEP entity counts.
- Modify: `docs/solidworks-tube-payload/outer-surface-laser-path-method.md`
  - Document CAM-safe vs visual-preview distinction.
- Modify: `docs/PROJECT_STATUS.md`
  - Record CAM-safe STEP status.

---

### Task 1: Add CAM-Safe Diagnostics To Report JSON

**Files:**
- Modify: `src/core/export/StraightExportTypes.h`
- Modify: `src/core/export/StraightTubeStepWriter.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing serialization test**

Add before `main()`:

```cpp
static int testStraightReportSerializesCamSafePreviewDiagnostics() {
    using namespace TubeCAD::Export;
    StraightTubeReport report;
    report.tubeId = 7;
    report.tubeName = QStringLiteral("CamSafeReport");
    report.outerDiameterMm = 38.1;
    report.wallThicknessMm = 2.0;
    report.developedLengthMm = 291.0;
    report.previewGeometryMode = QStringLiteral("camSafeTrimmedCylinder");
    report.camSafeStep = true;
    report.camSafeFaceCount = 1;
    report.camSafeCylindricalSurfaceCount = 1;
    report.camSafeWarnings << QStringLiteral("cam diagnostic");

    const QJsonObject json = report.toJson();
    EXPECT_TRUE(json.value(QStringLiteral("camSafeStep")).toBool());
    EXPECT_EQ(json.value(QStringLiteral("camSafeFaceCount")).toInt(), 1);
    EXPECT_EQ(json.value(QStringLiteral("camSafeCylindricalSurfaceCount")).toInt(), 1);
    EXPECT_EQ(json.value(QStringLiteral("camSafeWarnings")).toArray().size(), 1);
    return 0;
}
```

Add to `main()` after `testStraightReportSerializesPreviewGeometryDiagnostics()`:

```cpp
EXPECT_EQ(testStraightReportSerializesCamSafePreviewDiagnostics(), 0);
```

- [x] **Step 2: Verify RED**

Run focused build/test.

Expected: compile fails because CAM-safe report fields do not exist.

- [x] **Step 3: Add report fields**

In `src/core/export/StraightExportTypes.h`, add to `StraightTubeReport` after `previewGeometryWarnings`:

```cpp
bool camSafeStep=false;
int camSafeFaceCount=0;
int camSafeCylindricalSurfaceCount=0;
QStringList camSafeWarnings;
```

- [x] **Step 4: Serialize fields**

In `StraightTubeStepWriter.cpp`, inside `StraightTubeReport::toJson()`, insert after preview fields:

```cpp
object.insert(QStringLiteral("camSafeStep"), camSafeStep);
object.insert(QStringLiteral("camSafeFaceCount"), camSafeFaceCount);
object.insert(QStringLiteral("camSafeCylindricalSurfaceCount"), camSafeCylindricalSurfaceCount);
object.insert(QStringLiteral("camSafeWarnings"), stringListToJson(camSafeWarnings));
```

Use `root.insert(...)` if the local JSON variable is named `root`.

- [x] **Step 5: Verify GREEN**

Run focused build/test.

Expected: serialization test passes.

---

### Task 2: Create CAM-Safe Builder API And Full Cylinder Baseline

**Files:**
- Create: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.h`
- Create: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing full-cylinder test**

Add include:

```cpp
#include <core/export/OuterSurfaceCamSafeCylinderBuilder.h>
```

Add before `main()`:

```cpp
static int testCamSafeCylinderBuilderBuildsSingleFaceFullTube() {
    using namespace TubeCAD::Export;
    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);

    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) <= 1);
    EXPECT_EQ(result.faceCount, 1);
    EXPECT_EQ(result.cylindricalSurfaceCount, 1);
    return 0;
}
```

Add to `main()` after analytic builder tests:

```cpp
EXPECT_EQ(testCamSafeCylinderBuilderBuildsSingleFaceFullTube(), 0);
```

- [x] **Step 2: Verify RED**

Run focused build/test.

Expected: compile fails because `OuterSurfaceCamSafeCylinderBuilder.h` does not exist.

- [x] **Step 3: Create header**

Create `src/core/export/OuterSurfaceCamSafeCylinderBuilder.h`:

```cpp
#pragma once

#include "OuterSurfaceTrimmedTubeBuilder.h"

namespace TubeCAD::Export {

struct OuterSurfaceCamSafeCylinderInput {
    double developedLengthMm=0.0;
    double outerRadiusMm=0.0;
    std::optional<OuterSurfaceLaserPathStats> startCope;
    std::optional<OuterSurfaceLaserPathStats> endCope;
    std::vector<OuterSurfaceLaserPathStats> sideNotches;
};

struct OuterSurfaceCamSafeCylinderResult {
    TopoDS_Shape shape;
    bool camSafe=false;
    int faceCount=0;
    int cylindricalSurfaceCount=0;
    QStringList warnings;
};

class OuterSurfaceCamSafeCylinderBuilder {
public:
    OuterSurfaceCamSafeCylinderResult build(const OuterSurfaceCamSafeCylinderInput& input) const;
};

} // namespace TubeCAD::Export
```

- [x] **Step 4: Create minimal implementation**

Create `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`:

```cpp
#include "OuterSurfaceCamSafeCylinderBuilder.h"

#include <BRep_Tool.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepLib.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_Surface.hxx>
#include <Precision.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Ax3.hxx>

#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Export {
namespace {
constexpr double kTwoPi = 2.0 * M_PI;

Handle(Geom_CylindricalSurface) makeCylinderSurface(double radiusMm, double seamOffset) {
    const double c = std::cos(seamOffset);
    const double s = std::sin(seamOffset);
    gp_Ax3 axis(gp_Pnt(0.0, 0.0, 0.0), gp_Dir(1.0, 0.0, 0.0), gp_Dir(0.0, c, s));
    return new Geom_CylindricalSurface(axis, radiusMm);
}

int countShapeFaces(const TopoDS_Shape& shape) {
    int count = 0;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        ++count;
    }
    return count;
}

int countCylindricalFaces(const TopoDS_Shape& shape) {
    int count = 0;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face face = TopoDS::Face(ex.Current());
        Handle(Geom_Surface) surface = BRep_Tool::Surface(face);
        if (!surface.IsNull() && surface->DynamicType() == STANDARD_TYPE(Geom_CylindricalSurface)) {
            ++count;
        }
    }
    return count;
}
} // namespace

OuterSurfaceCamSafeCylinderResult OuterSurfaceCamSafeCylinderBuilder::build(
    const OuterSurfaceCamSafeCylinderInput& input) const {
    OuterSurfaceCamSafeCylinderResult result;
    if (!std::isfinite(input.developedLengthMm) || input.developedLengthMm <= 0.0 ||
        !std::isfinite(input.outerRadiusMm) || input.outerRadiusMm <= 0.0) {
        result.warnings << QStringLiteral("Invalid dimensions for CAM-safe cylinder.");
        return result;
    }

    const Handle(Geom_CylindricalSurface) surface = makeCylinderSurface(input.outerRadiusMm, 0.0);
    BRepBuilderAPI_MakeFace faceMaker(surface, 0.0, kTwoPi, 0.0, input.developedLengthMm, Precision::Confusion());
    if (!faceMaker.IsDone()) {
        result.warnings << QStringLiteral("Failed to build CAM-safe full cylinder face.");
        return result;
    }

    result.shape = faceMaker.Shape();
    BRepLib::BuildCurves3d(result.shape);
    BRepLib::SameParameter(result.shape, 1.0e-5, Standard_True);
    if (!BRepCheck_Analyzer(result.shape).IsValid()) {
        result.warnings << QStringLiteral("CAM-safe full cylinder failed BRep validation.");
        result.shape.Nullify();
        return result;
    }

    result.faceCount = countShapeFaces(result.shape);
    result.cylindricalSurfaceCount = countCylindricalFaces(result.shape);
    result.camSafe = result.faceCount <= 1 && result.cylindricalSurfaceCount == result.faceCount;
    if (!result.camSafe) {
        result.warnings << QStringLiteral("CAM-safe full cylinder has unexpected face/surface count.");
    }
    return result;
}

} // namespace TubeCAD::Export
```

- [x] **Step 5: Add CMake entries**

In root `CMakeLists.txt`, add near analytic builder:

```cmake
src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp
src/core/export/OuterSurfaceCamSafeCylinderBuilder.h
```

In `tests/CMakeLists.txt`, add to `test_straight_notched_export`:

```cmake
../src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp
```

- [x] **Step 6: Verify GREEN**

Run focused build/test.

Expected: full-cylinder CAM-safe builder test passes.

---

### Task 3: Add Seam Selection And Pcurve Helpers

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Add seam guard test**

Add before `main()`:

```cpp
static int testCamSafeCylinderBuilderKeepsNotchContinuousAcrossZeroTheta() {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.usesOuterSurfaceOnly = true;
    path.ignoredInnerLoop = true;
    path.isClosed = true;
    path.developedPoints = {
        {120.0, 6.20, 19.05},
        {130.0, 6.25, 19.05},
        {140.0, 0.02, 19.05},
        {130.0, 0.08, 19.05}
    };

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.sideNotches.push_back(path);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    EXPECT_TRUE(!result.warnings.contains(QStringLiteral("CAM-safe side notch crosses cylinder seam.")));
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testCamSafeCylinderBuilderKeepsNotchContinuousAcrossZeroTheta(), 0);
```

- [x] **Step 2: Verify guard**

Run focused build/test.

Expected: currently passes because side holes are not used yet; keep as guard for Task 5.

- [x] **Step 3: Add helpers**

Add includes:

```cpp
#include <gp_Pnt2d.hxx>
#include <algorithm>
#include <vector>
```

Add helpers in anonymous namespace:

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

double chooseSeamOffset(const OuterSurfaceCamSafeCylinderInput& input) {
    if (input.sideNotches.empty()) return 0.0;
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
    return gp_Pnt2d(normalizeTheta(point.thetaRad - seamOffset), point.sMm);
}
```

- [x] **Step 4: Use seam offset**

In `build()`, replace surface creation with:

```cpp
const double seamOffset = chooseSeamOffset(input);
const Handle(Geom_CylindricalSurface) surface = makeCylinderSurface(input.outerRadiusMm, seamOffset);
```

- [x] **Step 5: Verify GREEN**

Run focused build/test.

Expected: full-cylinder and seam guard tests pass.

---

### Task 4: Build Single Trimmed Cylinder With End-Cope Outer Boundary

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing end-cope test**

Add before `main()`:

```cpp
static int testCamSafeCylinderBuilderBuildsSingleFaceStartCope() {
    using namespace TubeCAD::Export;
    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) <= 1);
    EXPECT_TRUE(shapeXMin(result.shape) > 3.0);
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testCamSafeCylinderBuilderBuildsSingleFaceStartCope(), 0);
```

- [x] **Step 2: Verify RED**

Run focused build/test.

Expected: fails because current builder ignores start cope.

- [x] **Step 3: Add pcurve wire helper**

Add includes:

```cpp
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <Geom2d_Curve.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <GCE2d_MakeSegment.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Wire.hxx>
```

Add helper:

```cpp
TopoDS_Wire makePcurveWire(const std::vector<gp_Pnt2d>& points,
                           const Handle(Geom_CylindricalSurface)& surface) {
    if (points.size() < 2) return TopoDS_Wire();
    Handle(Geom_Surface) baseSurface = surface;
    BRepBuilderAPI_MakeWire wireMaker;
    for (size_t i = 0; i + 1 < points.size(); ++i) {
        if (points[i].Distance(points[i + 1]) <= 1.0e-7) continue;
        GCE2d_MakeSegment segmentMaker(points[i], points[i + 1]);
        const Handle(Geom2d_TrimmedCurve)& segment = segmentMaker.Value();
        Handle(Geom2d_Curve) curve = segment;
        BRepBuilderAPI_MakeEdge edgeMaker(curve, baseSurface);
        if (!edgeMaker.IsDone()) return TopoDS_Wire();
        wireMaker.Add(edgeMaker.Edge());
    }
    return wireMaker.IsDone() ? wireMaker.Wire() : TopoDS_Wire();
}
```

- [x] **Step 4: Add outer boundary helper**

Add helpers:

```cpp
std::vector<gp_Pnt2d> sortedFullWrapUv(const OuterSurfaceLaserPathStats& path,
                                       double seamOffset,
                                       double fallbackS) {
    std::vector<gp_Pnt2d> points;
    points.reserve(path.developedPoints.size() + 2);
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

TopoDS_Wire makeOuterBoundaryWire(const OuterSurfaceCamSafeCylinderInput& input,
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
    return makePcurveWire(boundary, surface);
}
```

- [x] **Step 5: Use custom outer boundary**

In `build()`, replace full-cylinder-only face creation with:

```cpp
TopoDS_Shape candidate;
if (input.startCope || input.endCope || !input.sideNotches.empty()) {
    const TopoDS_Wire outerWire = makeOuterBoundaryWire(input, surface, seamOffset);
    if (outerWire.IsNull()) {
        result.warnings << QStringLiteral("Failed to build CAM-safe outer boundary wire.");
        return result;
    }
    BRepBuilderAPI_MakeFace faceMaker(surface, outerWire, Standard_True);
    if (!faceMaker.IsDone()) {
        result.warnings << QStringLiteral("Failed to build CAM-safe trimmed cylinder face.");
        return result;
    }
    candidate = faceMaker.Shape();
} else {
    BRepBuilderAPI_MakeFace faceMaker(surface, 0.0, kTwoPi, 0.0, input.developedLengthMm, Precision::Confusion());
    if (!faceMaker.IsDone()) {
        result.warnings << QStringLiteral("Failed to build CAM-safe full cylinder face.");
        return result;
    }
    candidate = faceMaker.Shape();
}
result.shape = candidate;
```

- [x] **Step 6: Verify GREEN Or Explicit Limitation**

Run focused build/test.

Expected: end-cope test passes. If OCCT rejects the periodic custom outer wire, keep CAM-safe failure explicit; do not switch this builder to strips.

---

### Task 5: Add Side-Notch Hole Wires On Single Cylindrical Face

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Write failing side-hole test**

Add before `main()`:

```cpp
static int testCamSafeCylinderBuilderBuildsSideNotchAsFaceBoundHole() {
    using namespace TubeCAD::Export;
    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);
    input.sideNotches.push_back(makeSyntheticSideNotchPath(19.05));

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) <= 1);
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    return 0;
}
```

Add to `main()`:

```cpp
EXPECT_EQ(testCamSafeCylinderBuilderBuildsSideNotchAsFaceBoundHole(), 0);
```

- [x] **Step 2: Verify RED**

Run focused build/test.

Expected: fails because side holes are not added.

- [x] **Step 3: Add side-hole wire helper**

Add include:

```cpp
#include <limits>
```

Add helper:

```cpp
TopoDS_Wire makeSideHoleWire(const OuterSurfaceLaserPathStats& path,
                             const Handle(Geom_CylindricalSurface)& surface,
                             double seamOffset,
                             QStringList& warnings) {
    if (path.developedPoints.size() < 4) {
        warnings << QStringLiteral("CAM-safe side notch needs at least four laser path points.");
        return TopoDS_Wire();
    }

    std::vector<gp_Pnt2d> uv;
    uv.reserve(path.developedPoints.size() + 1);
    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& point : path.developedPoints) {
        const gp_Pnt2d shifted = uvPoint(point, seamOffset);
        sinSum += std::sin(shifted.X());
        cosSum += std::cos(shifted.X());
        uv.push_back(shifted);
    }

    const double center = normalizeTheta(std::atan2(sinSum, cosSum));
    double uMin = std::numeric_limits<double>::max();
    double uMax = -std::numeric_limits<double>::max();
    for (gp_Pnt2d& point : uv) {
        const double unwrapped = unwrapNear(point.X(), center);
        point.SetX(unwrapped);
        uMin = std::min(uMin, unwrapped);
        uMax = std::max(uMax, unwrapped);
    }
    if (uMax - uMin > M_PI) {
        warnings << QStringLiteral("CAM-safe side notch crosses cylinder seam.");
        return TopoDS_Wire();
    }

    uv.push_back(uv.front());
    return makePcurveWire(uv, surface);
}
```

- [x] **Step 4: Add hole wires to face**

In the trimmed-face branch, after constructing `faceMaker(surface, outerWire, Standard_True)`, add:

```cpp
for (const OuterSurfaceLaserPathStats& sideNotch : input.sideNotches) {
    const TopoDS_Wire holeWire = makeSideHoleWire(sideNotch, surface, seamOffset, result.warnings);
    if (holeWire.IsNull()) {
        return result;
    }
    faceMaker.Add(holeWire);
}
```

Keep `candidate = faceMaker.Shape();` after `faceMaker.IsDone()` check.

- [x] **Step 5: Verify GREEN Or Explicit Failure**

Run focused build/test.

Expected: one-face side-hole test passes. If OCCT rejects it, update the test to expect explicit CAM-safe failure:

```cpp
EXPECT_TRUE(!result.camSafe);
EXPECT_TRUE(result.shape.IsNull());
EXPECT_TRUE(!result.warnings.isEmpty());
```

Do not add strip fallback inside `OuterSurfaceCamSafeCylinderBuilder`.

---

### Task 6: Route Exporter Through CAM-Safe First, Strip Preview Second

**Files:**
- Modify: `src/core/export/StraightNotchedTubeExporter.cpp`
- Test: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Update exporter expectations**

In `testSideNotchDoesNotShrinkParametricEndCopeTube()`, after preview assertions, add success expectations:

```cpp
EXPECT_TRUE(document.object().value(QStringLiteral("camSafeStep")).toBool());
EXPECT_TRUE(document.object().value(QStringLiteral("camSafeFaceCount")).toInt() <= 3);
EXPECT_TRUE(document.object().value(QStringLiteral("camSafeCylindricalSurfaceCount")).toInt() <= 3);
EXPECT_EQ(document.object().value(QStringLiteral("camSafeWarnings")).toArray().size(), 0);
```

If Task 4/5 proved OCCT limitation locally, use explicit fallback expectations instead:

```cpp
EXPECT_TRUE(!document.object().value(QStringLiteral("camSafeStep")).toBool());
EXPECT_TRUE(document.object().value(QStringLiteral("previewGeometryFallbackUsed")).toBool());
EXPECT_TRUE(document.object().value(QStringLiteral("camSafeWarnings")).toArray().size() > 0);
```

- [x] **Step 2: Verify RED**

Run focused build/test.

Expected: exporter does not yet populate CAM-safe fields.

- [x] **Step 3: Include builder**

In `StraightNotchedTubeExporter.cpp`, add:

```cpp
#include "OuterSurfaceCamSafeCylinderBuilder.h"
```

- [x] **Step 4: Try CAM-safe before strip preview**

Inside the existing `OuterSurfaceLaserPath` preview block, before `OuterSurfaceAnalyticCylinderPreviewBuilder`, insert:

```cpp
OuterSurfaceCamSafeCylinderInput camSafeInput;
camSafeInput.developedLengthMm = outerSurfaceTrimInput.developedLengthMm;
camSafeInput.outerRadiusMm = outerSurfaceTrimInput.outerRadiusMm;
camSafeInput.startCope = outerSurfaceTrimInput.startCope;
camSafeInput.endCope = outerSurfaceTrimInput.endCope;
camSafeInput.sideNotches = outerSurfaceTrimInput.sideNotches;

OuterSurfaceCamSafeCylinderBuilder camSafeBuilder;
const OuterSurfaceCamSafeCylinderResult camSafeResult = camSafeBuilder.build(camSafeInput);
report.camSafeStep = camSafeResult.camSafe;
report.camSafeFaceCount = camSafeResult.faceCount;
report.camSafeCylindricalSurfaceCount = camSafeResult.cylindricalSurfaceCount;
report.camSafeWarnings = camSafeResult.warnings;
appendWarnings(result.warnings, camSafeResult.warnings);
if (camSafeResult.camSafe && !camSafeResult.shape.IsNull()) {
    report.previewGeometryMode = QStringLiteral("camSafeTrimmedCylinder");
    report.previewGeometryFallbackUsed = false;
    straightShape = camSafeResult.shape;
} else {
    report.previewGeometryMode = QStringLiteral("analyticTrimmedCylinder");
    report.previewGeometryFallbackUsed = true;
}
```

- [x] **Step 5: Run strip preview only when CAM-safe failed**

Wrap the existing analytic strip preview call with:

```cpp
if (report.previewGeometryFallbackUsed) {
    // existing OuterSurfaceAnalyticCylinderPreviewBuilder logic
}
```

When strip preview succeeds, keep `report.camSafeStep=false` and `report.previewGeometryFallbackUsed=true`.

- [x] **Step 6: Verify GREEN**

Run focused build/test.

Expected: exporter either produces CAM-safe low-face STEP or explicit visual fallback with `camSafeStep=false`.

---

### Task 7: STEP Entity Count Verification And Docs

**Files:**
- Modify: `tests/Unit/test_straight_notched_export.cpp`
- Modify: `docs/solidworks-tube-payload/outer-surface-laser-path-method.md`
- Modify: `docs/PROJECT_STATUS.md`

- [x] **Step 1: Add STEP entity assertions**

In `testSideNotchDoesNotShrinkParametricEndCopeTube()`, after reading `stepPayload`, add:

```cpp
const int cylindricalCount = stepPayload.count("CYLINDRICAL_SURFACE");
const int advancedFaceCount = stepPayload.count("ADVANCED_FACE");
if (document.object().value(QStringLiteral("camSafeStep")).toBool()) {
    EXPECT_TRUE(cylindricalCount <= 3);
    EXPECT_TRUE(advancedFaceCount <= 3);
    EXPECT_TRUE(stepPayload.size() < 500000);
} else {
    EXPECT_TRUE(document.object().value(QStringLiteral("camSafeWarnings")).toArray().size() > 0);
    EXPECT_TRUE(cylindricalCount > 3 || advancedFaceCount > 3);
}
```

- [x] **Step 2: Verify focused tests**

Run focused build/test.

Expected: tests pass and clearly distinguish CAM-safe output from visual fallback.

- [x] **Step 3: Build TubeCAD Release**

Run final app build.

Expected: `build\bin\Release\TubeCAD.exe` builds. If locked, close TubeCAD and rerun.

- [x] **Step 4: Update method doc**

Append to `docs/solidworks-tube-payload/outer-surface-laser-path-method.md`:

```markdown
## CAM-Safe STEP Versus Visual Preview STEP

TubeCAD distinguishes CAM-safe topology from visual preview topology.

- `laserPath` remains the manufacturing source of truth.
- CAM-safe STEP attempts one trimmed `Geom_CylindricalSurface` face for the OD tube.
- End copes are outer boundary pcurves on that cylinder.
- Side notches are inner `FACE_BOUND` pcurve loops on that cylinder.
- CAM-safe success requires low face/entity count and no artificial longitudinal strip seams.
- If single-face topology fails OCCT validation, TubeCAD may still export visual strip preview, but JSON reports `camSafeStep=false`.

Check these report fields:

- `camSafeStep`
- `camSafeFaceCount`
- `camSafeCylindricalSurfaceCount`
- `camSafeWarnings`
- `previewGeometryFallbackUsed`
```

- [x] **Step 5: Update project status**

Add to `docs/PROJECT_STATUS.md`:

```markdown
- CAM-safe STEP backend planned/implemented for SolidWorks OD-only straight export. It attempts a single trimmed cylindrical face for LaserCAM/OpenCascade recognition and keeps strip-based analytic preview only as visual fallback. JSON reports `camSafeStep` and related entity counts.
```

- [ ] **Step 6: Manual real payload verification**

Ask user to close TubeCAD, open `build\bin\Release\TubeCAD.exe`, import `E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output`, export straight output, then report when timestamps update.

Inspect:

```powershell
$j = Get-Content debug_output\38.1.SLDPRT_straight.json -Raw | ConvertFrom-Json
$j.previewGeometryMode
$j.previewGeometryFallbackUsed
$j.camSafeStep
$j.camSafeFaceCount
$j.camSafeCylindricalSurfaceCount
$j.camSafeWarnings
$j.finalShape
$s = Get-Content debug_output\38.1.SLDPRT_straight.step -Raw
[pscustomobject]@{
  CYLINDRICAL_SURFACE=([regex]::Matches($s,'CYLINDRICAL_SURFACE')).Count
  ADVANCED_FACE=([regex]::Matches($s,'ADVANCED_FACE')).Count
  EDGE_CURVE=([regex]::Matches($s,'EDGE_CURVE')).Count
  B_SPLINE_CURVE=([regex]::Matches($s,'B_SPLINE_CURVE')).Count
}
Get-Item debug_output\38.1.SLDPRT_straight.step | Select-Object Name,Length,LastWriteTime
```

Expected CAM-safe success:

```text
previewGeometryMode = camSafeTrimmedCylinder
previewGeometryFallbackUsed = false
camSafeStep = true
camSafeFaceCount <= 3
camSafeCylindricalSurfaceCount <= 3
CYLINDRICAL_SURFACE <= 3
ADVANCED_FACE <= 3
No dense blue longitudinal strip edges
```

Expected explicit fallback:

```text
previewGeometryMode = analyticTrimmedCylinder
previewGeometryFallbackUsed = true
camSafeStep = false
camSafeWarnings contains build/validation reason
STEP remains visual fallback only, not CAM-safe for LaserCAM
```

---

## Fallback Policy

The CAM-safe builder must never hide failure by returning strip geometry.

If pcurve creation, seam validation, face construction, `BuildCurves3d`, `SameParameter`, `BRepCheck_Analyzer`, or face/entity thresholds fail:

1. Return `camSafe=false`.
2. Add a clear warning.
3. Leave `OuterSurfaceCamSafeCylinderResult::shape` null.
4. Let `StraightNotchedTubeExporter` run visual strip fallback.
5. Keep `camSafeStep=false` in JSON.

---

## Risks And Mitigations

### Risk: OCCT rejects one periodic cylindrical face with custom pcurve outer boundary and holes

Mitigation: keep failure explicit in `camSafeWarnings`; do not mark strip fallback as CAM-safe.

### Risk: hole wire orientation is reversed

Mitigation: validate with `BRepCheck_Analyzer`; if needed during implementation, retry once with reversed hole point order before failing.

### Risk: seam intersects notch loop

Mitigation: choose seam opposite side notch circular means; reject loop if unwrapped span is greater than `pi`.

### Risk: LaserCAM still cannot infer toolpath from trimmed surface STEP

Mitigation: JSON `laserPath` remains the source of truth; future work can export LaserCAM-native curves directly from `laserPath`.

---

## Self-Review

- Spec coverage: Covers report diagnostics, new CAM-safe builder, full cylinder, seam handling, end cope boundary, side notch hole bounds, exporter routing, fallback policy, STEP entity verification, docs, and real-payload checks.
- Placeholder scan: No TBD/TODO placeholders. Each task has concrete files, snippets, commands, and expected results.
- Type consistency: `OuterSurfaceCamSafeCylinderInput`, `OuterSurfaceCamSafeCylinderResult`, and `OuterSurfaceCamSafeCylinderBuilder` are defined before use. Report fields are defined before serialization/exporter use.
- Scope: Only CAM-safe STEP topology and diagnostics. No DXF, LaserCAM postprocessor, or unrelated UI changes.

