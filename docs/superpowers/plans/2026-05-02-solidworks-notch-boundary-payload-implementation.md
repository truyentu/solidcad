# SolidWorks Notch Boundary Payload Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make TubeCAD consume SolidWorks `TubeNotch_*` boundary-loop metadata and generate straight notched/coped tube outputs from imported payloads.

**Architecture:** Keep SolidWorks as a file-based payload producer. The macro exports `notches[].boundaryLoops[].points`; TubeCAD parses those loops, stores them on the imported `TubeMember` as explicit bent notch loops, and `NotchLoopExtractor` prefers those loops over STEP-edge fallback extraction. The SolidWorks payload UI enables notch extraction only when explicit notch loops exist, preventing the previous freeze from scanning every STEP edge.

**Tech Stack:** C++17, Qt6 JSON/file APIs, OpenCASCADE `gp_Pnt`, existing `RollCageProject`, `NotchLoopExtractor`, `TubeMaterialMapper`, `StraightNotchedTubeExporter`, Release CTest on Windows with GLEW conda workaround.

---

## Current Evidence

- SolidWorks macro now exports `tube_metadata.json` with:
  - `centerline`
  - `notches[].boundaryLoops[].points`
  - `notches[].profileSegments` for debug
- The sample payload at `debug_output/tube_metadata.json` has two notches:
  - `TubeNotch_1`: 2 boundary loops, 13 points per loop
  - `TubeNotch_2`: 2 boundary loops, 13 points per loop
- Current TubeCAD import no longer freezes because SolidWorks payload import sets `options.extractNotches=false`.
- This plan changes TubeCAD so it can safely set `extractNotches=true` when explicit boundary loops exist.

## Files

- Modify: `src/core/import/solidworks/SolidWorksTubePayload.h`
- Modify: `src/core/import/solidworks/SolidWorksTubePayloadReader.cpp`
- Modify: `src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp`
- Modify: `src/core/occt/RollCageProject.h`
- Modify: `src/core/export/NotchLoopExtractor.h`
- Modify: `src/core/export/NotchLoopExtractor.cpp`
- Modify: `src/app/MainWindow.cpp`
- Modify: `tests/Unit/test_solidworks_tube_payload.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`
- Modify: `docs/solidworks-tube-payload/README.md`
- Modify: `docs/solidworks-tube-payload/verification.md` if it exists; otherwise create it.
- Modify: `docs/PROJECT_STATUS.md`

## Verification Environment

Use Release only:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
```

Avoid Debug test executables because this workspace has known MSVC Debug CRT plus conda Release runtime instability.

---

## Task 1: Parse SolidWorks Notch Boundary Loops

**Files:**
- Modify: `src/core/import/solidworks/SolidWorksTubePayload.h`
- Modify: `src/core/import/solidworks/SolidWorksTubePayloadReader.cpp`
- Modify: `tests/Unit/test_solidworks_tube_payload.cpp`

- [x] **Step 1: Add failing reader test for `notches[].boundaryLoops`**

Append this test to `tests/Unit/test_solidworks_tube_payload.cpp`:

```cpp
static int testReadsNotchBoundaryLoops() {
    using namespace TubeCAD::Import::SolidWorks;

    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    EXPECT_TRUE(writeText(dir.filePath("tube_trimmed.step"), "ISO-10303-21;\nEND-ISO-10303-21;\n"));
    EXPECT_TRUE(writeText(dir.filePath("tube_metadata.json"), R"JSON({
      "schemaVersion": 1,
      "source": {"system":"SolidWorks","version":"2025","documentPath":"C:/tmp/tube.SLDPRT","bodyName":"ActivePart"},
      "units": "mm",
      "stepFile": "tube_trimmed.step",
      "tube": {"id": 1, "name": "Notched Tube", "outerDiameterMm": 38.1, "wallThicknessMm": 2.0},
      "centerline": [
        {"type":"line","p1":[0,0,0],"p2":[120,0,0]}
      ],
      "notches": [
        {
          "id": "TubeNotch_1",
          "sourceFeature": "TubeNotch_1",
          "sourceSketch": "Sketch14",
          "extraction": "featureCutBoundary",
          "boundaryLoops": [
            {
              "id": "TubeNotch_1_loop_1",
              "extraction": "featureFaceLoop",
              "points": [[60,19.05,0],[60,0,19.05],[60,-19.05,0],[60,0,-19.05]]
            }
          ],
          "profileSegments": [
            {"type":"circle","center":[60,0,0],"normal":[1,0,0],"radiusMm":19.05}
          ]
        }
      ]
    })JSON"));

    SolidWorksTubePayloadReader reader;
    QString error;
    auto payload = reader.readFolder(dir.path(), error);
    EXPECT_TRUE(payload.has_value());
    EXPECT_EQ(payload->notches.size(), size_t(1));
    EXPECT_EQ(payload->notches[0].id, QStringLiteral("TubeNotch_1"));
    EXPECT_EQ(payload->notches[0].sourceFeature, QStringLiteral("TubeNotch_1"));
    EXPECT_EQ(payload->notches[0].boundaryLoops.size(), size_t(1));
    EXPECT_EQ(payload->notches[0].boundaryLoops[0].id, QStringLiteral("TubeNotch_1_loop_1"));
    EXPECT_EQ(payload->notches[0].boundaryLoops[0].points.size(), size_t(4));
    EXPECT_NEAR(payload->notches[0].boundaryLoops[0].points[0].X(), 60.0, 1e-9);
    EXPECT_TRUE(error.isEmpty());
    return 0;
}
```

Call it from `main()` before the STEP test:

```cpp
EXPECT_EQ(testReadsNotchBoundaryLoops(), 0);
```

- [x] **Step 2: Verify RED**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_solidworks_tube_payload -- /m:1 /v:minimal
```

Expected: FAIL because `SolidWorksTubePayload::notches` does not exist.

- [x] **Step 3: Add payload notch types**

In `src/core/import/solidworks/SolidWorksTubePayload.h`, insert after `PayloadSegment`:

```cpp
struct PayloadNotchBoundaryLoop {
    QString id;
    QString extraction;
    std::vector<gp_Pnt> points;
};

struct PayloadNotch {
    QString id;
    QString sourceFeature;
    QString sourceSketch;
    QString extraction;
    std::vector<PayloadNotchBoundaryLoop> boundaryLoops;
};
```

Add to `SolidWorksTubePayload`:

```cpp
std::vector<PayloadNotch> notches;
```

- [x] **Step 4: Parse notch boundary loops**

In `src/core/import/solidworks/SolidWorksTubePayloadReader.cpp`, add helper functions in the anonymous namespace:

```cpp
std::optional<std::vector<gp_Pnt>> readPointList(const QJsonValue& value) {
    const QJsonArray array = value.toArray();
    if (array.isEmpty()) {
        return std::nullopt;
    }

    std::vector<gp_Pnt> points;
    points.reserve(static_cast<size_t>(array.size()));
    for (const QJsonValue& pointValue : array) {
        auto point = readPoint(pointValue);
        if (!point) {
            return std::nullopt;
        }
        points.push_back(*point);
    }
    return points;
}

bool validBoundaryLoop(const PayloadNotchBoundaryLoop& loop) {
    return !loop.id.trimmed().isEmpty() && loop.points.size() >= 3;
}
```

In `readJson()`, after the centerline parsing loop and before `return payload;`, add:

```cpp
const QJsonArray notches = root.value(QStringLiteral("notches")).toArray();
for (const QJsonValue& notchValue : notches) {
    const QJsonObject notchObject = notchValue.toObject();
    PayloadNotch notch;
    notch.id = notchObject.value(QStringLiteral("id")).toString();
    notch.sourceFeature = notchObject.value(QStringLiteral("sourceFeature")).toString();
    notch.sourceSketch = notchObject.value(QStringLiteral("sourceSketch")).toString();
    notch.extraction = notchObject.value(QStringLiteral("extraction")).toString();
    if (notch.id.trimmed().isEmpty()) {
        errorMessage = QStringLiteral("SolidWorks notch entry is missing an id.");
        return std::nullopt;
    }

    const QJsonArray loops = notchObject.value(QStringLiteral("boundaryLoops")).toArray();
    for (const QJsonValue& loopValue : loops) {
        const QJsonObject loopObject = loopValue.toObject();
        PayloadNotchBoundaryLoop loop;
        loop.id = loopObject.value(QStringLiteral("id")).toString();
        loop.extraction = loopObject.value(QStringLiteral("extraction")).toString();

        auto points = readPointList(loopObject.value(QStringLiteral("points")));
        if (!points) {
            errorMessage = QStringLiteral("SolidWorks notch %1 has an invalid boundary loop.").arg(notch.id);
            return std::nullopt;
        }
        loop.points = *points;

        if (!validBoundaryLoop(loop)) {
            errorMessage = QStringLiteral("SolidWorks notch %1 boundary loop must have an id and at least three points.").arg(notch.id);
            return std::nullopt;
        }
        notch.boundaryLoops.push_back(loop);
    }

    payload.notches.push_back(notch);
}
```

- [x] **Step 5: Verify GREEN**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_solidworks_tube_payload -- /m:1 /v:minimal
ctest --test-dir build -C Release -R SolidWorksTubePayloadTest --output-on-failure
```

Expected: PASS.

- [x] **Step 6: Checkpoint**

Do not commit unless the user explicitly asks. Record changed files in the final task report.

---

## Task 2: Store Explicit Notch Loops on Imported TubeMember

**Files:**
- Modify: `src/core/occt/RollCageProject.h`
- Modify: `src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp`
- Modify: `tests/Unit/test_solidworks_tube_payload.cpp`

- [x] **Step 1: Add failing converter test**

Append this test to `tests/Unit/test_solidworks_tube_payload.cpp`:

```cpp
static int testConvertsNotchBoundaryLoopsToTubeMember() {
    using namespace TubeCAD::Import::SolidWorks;

    SolidWorksTubePayload payload;
    payload.tubeId = 44;
    payload.tubeName = QStringLiteral("Notched Converted Tube");
    payload.outerDiameterMm = 38.1;
    payload.wallThicknessMm = 2.0;

    PayloadSegment line;
    line.type = PayloadSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(120, 0, 0);
    payload.segments.push_back(line);

    PayloadNotch notch;
    notch.id = QStringLiteral("TubeNotch_1");
    notch.sourceFeature = QStringLiteral("TubeNotch_1");
    PayloadNotchBoundaryLoop loop;
    loop.id = QStringLiteral("TubeNotch_1_loop_1");
    loop.points = {gp_Pnt(60, 19.05, 0), gp_Pnt(60, 0, 19.05), gp_Pnt(60, -19.05, 0)};
    notch.boundaryLoops.push_back(loop);
    payload.notches.push_back(notch);

    SolidWorksTubePayloadConverter converter;
    QString error;
    auto tube = converter.toTubeMember(payload, TopoDS_Shape(), error);
    EXPECT_TRUE(tube.has_value());
    EXPECT_EQ(tube->explicitNotchLoops.size(), size_t(1));
    EXPECT_EQ(tube->explicitNotchLoops[0].id, QStringLiteral("TubeNotch_1_loop_1"));
    EXPECT_EQ(tube->explicitNotchLoops[0].sourceFeature, QStringLiteral("TubeNotch_1"));
    EXPECT_EQ(tube->explicitNotchLoops[0].points.size(), size_t(3));
    EXPECT_TRUE(error.isEmpty());
    return 0;
}
```

Call it from `main()` after `testConvertsPayloadToTubeMember()`:

```cpp
EXPECT_EQ(testConvertsNotchBoundaryLoopsToTubeMember(), 0);
```

- [x] **Step 2: Verify RED**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_solidworks_tube_payload -- /m:1 /v:minimal
```

Expected: FAIL because `TubeMember::explicitNotchLoops` does not exist.

- [x] **Step 3: Add explicit notch loop storage**

In `src/core/occt/RollCageProject.h`, insert before `struct TubeMember`:

```cpp
struct TubeNotchBoundaryLoop {
    QString id;
    QString sourceFeature;
    std::vector<gp_Pnt> points;
};
```

Add to `TubeMember` after `builderSegments`:

```cpp
std::vector<TubeNotchBoundaryLoop> explicitNotchLoops; // Imported cut-boundary loops from SolidWorks payloads
```

Update all `TubeMember` copy/move constructors and assignment operators in the same header:

```cpp
explicitNotchLoops(std::move(other.explicitNotchLoops))
```

for move construction, and:

```cpp
explicitNotchLoops = std::move(other.explicitNotchLoops);
```

for move assignment. For copy construction/assignment, use:

```cpp
explicitNotchLoops(other.explicitNotchLoops)
```

and:

```cpp
explicitNotchLoops = other.explicitNotchLoops;
```

- [x] **Step 4: Copy payload notch loops in converter**

In `src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp`, after assigning `tube.builderSegments`, add:

```cpp
for (const PayloadNotch& payloadNotch : payload.notches) {
    for (const PayloadNotchBoundaryLoop& payloadLoop : payloadNotch.boundaryLoops) {
        if (payloadLoop.points.size() < 3) {
            errorMessage = QStringLiteral("SolidWorks notch %1 boundary loop must contain at least three points.")
                .arg(payloadNotch.id);
            return std::nullopt;
        }

        TubeNotchBoundaryLoop tubeLoop;
        tubeLoop.id = payloadLoop.id.isEmpty()
            ? QStringLiteral("%1_loop").arg(payloadNotch.id)
            : payloadLoop.id;
        tubeLoop.sourceFeature = payloadNotch.sourceFeature.isEmpty()
            ? payloadNotch.id
            : payloadNotch.sourceFeature;
        tubeLoop.points = payloadLoop.points;
        tube.explicitNotchLoops.push_back(tubeLoop);
    }
}
```

- [x] **Step 5: Verify GREEN**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_solidworks_tube_payload -- /m:1 /v:minimal
ctest --test-dir build -C Release -R SolidWorksTubePayloadTest --output-on-failure
```

Expected: PASS.

- [x] **Step 6: Checkpoint**

Do not commit unless the user explicitly asks. Record changed files in the final task report.

---

## Task 3: Make NotchLoopExtractor Prefer Explicit Payload Loops

**Files:**
- Modify: `src/core/export/NotchLoopExtractor.h`
- Modify: `src/core/export/NotchLoopExtractor.cpp`
- Modify: `tests/Unit/test_straight_notched_export.cpp`

- [x] **Step 1: Add failing extractor test**

Append this test to `tests/Unit/test_straight_notched_export.cpp`:

```cpp
static int testExtractorUsesExplicitTubeNotchLoopsWithoutTrimmedShape() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 77;
    tube.isBuilt = true;
    tube.isTrimmed = true;

    TubeNotchBoundaryLoop loop;
    loop.id = QStringLiteral("TubeNotch_1_loop_1");
    loop.sourceFeature = QStringLiteral("TubeNotch_1");
    loop.points = {
        gp_Pnt(60, 19.05, 0),
        gp_Pnt(60, 0, 19.05),
        gp_Pnt(60, -19.05, 0),
        gp_Pnt(60, 0, -19.05)
    };
    tube.explicitNotchLoops.push_back(loop);

    NotchLoopExtractor extractor;
    const auto loops = extractor.extractFromTube(tube, 0.25);
    EXPECT_EQ(loops.size(), size_t(1));
    EXPECT_EQ(loops[0].id, QStringLiteral("TubeNotch_1_loop_1"));
    EXPECT_EQ(loops[0].tubeId, 77);
    EXPECT_EQ(loops[0].relatedTubeId, -1);
    EXPECT_EQ(loops[0].bentPoints.size(), size_t(4));
    return 0;
}
```

Call it from `main()` before tests that use full export:

```cpp
EXPECT_EQ(testExtractorUsesExplicitTubeNotchLoopsWithoutTrimmedShape(), 0);
```

- [x] **Step 2: Verify RED**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
```

Expected: FAIL because `extractFromTube()` still returns empty when `trimmedShape` is null.

- [x] **Step 3: Add explicit-loop extractor method declaration**

In `src/core/export/NotchLoopExtractor.h`, add a private declaration:

```cpp
std::vector<NotchLoop> extractExplicitBoundaryLoops(const TubeMember& tube) const;
```

- [x] **Step 4: Prefer explicit loops in extractor**

In `src/core/export/NotchLoopExtractor.cpp`, replace the start of `extractFromTube()` with:

```cpp
std::vector<NotchLoop> NotchLoopExtractor::extractFromTube(
    const TubeMember& tube,
    double sampleToleranceMm) const {
    if (!tube.explicitNotchLoops.empty()) {
        return extractExplicitBoundaryLoops(tube);
    }

    if (!tube.isBuilt || !tube.isTrimmed || tube.trimmedShape.IsNull()) {
        return {};
    }

    return extractFallbackBoundaryLoops(tube, sampleToleranceMm);
}
```

Add the new method before `extractFallbackBoundaryLoops()`:

```cpp
std::vector<NotchLoop> NotchLoopExtractor::extractExplicitBoundaryLoops(const TubeMember& tube) const {
    std::vector<NotchLoop> loops;
    loops.reserve(tube.explicitNotchLoops.size());

    for (const TubeNotchBoundaryLoop& explicitLoop : tube.explicitNotchLoops) {
        if (explicitLoop.points.size() < 3) {
            continue;
        }

        NotchLoop loop;
        loop.id = explicitLoop.id.isEmpty()
            ? QStringLiteral("explicit_notch_%1").arg(loops.size() + 1)
            : explicitLoop.id;
        loop.tubeId = tube.id;
        loop.relatedTubeId = -1;
        loop.bentPoints = explicitLoop.points;
        loops.push_back(std::move(loop));
    }

    return loops;
}
```

- [x] **Step 5: Verify GREEN**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
```

Expected: PASS.

- [x] **Step 6: Checkpoint**

Do not commit unless the user explicitly asks. Record changed files in the final task report.

---

## Task 4: Re-enable Notch Extraction for SolidWorks Payloads Only When Explicit Loops Exist

**Files:**
- Modify: `src/app/MainWindow.cpp`
- Modify: `tests/Unit/test_solidworks_tube_payload.cpp`

- [x] **Step 1: Add converter test for empty notches stays empty**

In `tests/Unit/test_solidworks_tube_payload.cpp`, add this check to `testConvertsPayloadToTubeMember()` after `EXPECT_EQ(tube->builderSegments.size(), size_t(1));`:

```cpp
EXPECT_TRUE(tube->explicitNotchLoops.empty());
```

- [x] **Step 2: Update UI import export options**

In `src/app/MainWindow.cpp`, in `MainWindow::onImportSolidWorksTubePayload()`, replace:

```cpp
// SolidWorks payloads currently provide centerline metadata only. The STEP
// fallback notch extractor treats every body edge as a candidate notch and
// can be very expensive on unnotched bent tubes.
options.extractNotches = false;
```

with:

```cpp
// Avoid STEP-edge fallback scanning for SolidWorks payloads. It is expensive
// and treats normal tube seams as notch candidates. Explicit TubeNotch_*
// boundary loops are safe because the macro already identified them.
options.extractNotches = !tube->explicitNotchLoops.empty();
```

- [x] **Step 3: Verify focused tests**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_solidworks_tube_payload -- /m:1 /v:minimal
ctest --test-dir build -C Release -R SolidWorksTubePayloadTest --output-on-failure
```

Expected: PASS.

- [x] **Step 4: Verify TubeCAD Release build**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
```

Expected: PASS.

- [ ] **Step 5: Manual import smoke test**

Use the current SolidWorks-generated folder:

```text
E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output
```

Manual steps:

1. Launch `build\bin\Release\TubeCAD.exe`.
2. Choose `File > Import SolidWorks Tube Payload...`.
3. Select `E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output`.
4. Confirm TubeCAD does not freeze.
5. Confirm dialog output includes `38.1.SLDPRT_straight.step` and `38.1.SLDPRT_straight.json`.
6. Open `debug_output\38.1.SLDPRT_straight.json`.
7. Confirm `notches` is not empty.

Expected: import completes. The straight STEP should show visible cuts if the mapped boundary loops form valid cutting tools. If boolean cut fails, the JSON report must still include mapped notch metadata plus warnings.

- [x] **Step 6: Checkpoint**

Do not commit unless the user explicitly asks. Record changed files and manual result.

---

## Task 5: Add End-to-End Explicit Notch Report Coverage

**Files:**
- Modify: `tests/Unit/test_straight_notched_export.cpp`

- [ ] **Step 1: Add failing export report test**

Append this test to `tests/Unit/test_straight_notched_export.cpp`:

```cpp
static int testExportReportIncludesExplicitNotchLoop() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 88;
    tube.name = QStringLiteral("Explicit Notch Tube");
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(120, 0, 0);
    tube.builderSegments.push_back(line);

    const double r = tube.outerDiameter * 0.5;
    TubeNotchBoundaryLoop loop;
    loop.id = QStringLiteral("TubeNotch_1_loop_1");
    loop.sourceFeature = QStringLiteral("TubeNotch_1");
    loop.points = {
        gp_Pnt(60, r, 0),
        gp_Pnt(60, 0, r),
        gp_Pnt(60, -r, 0),
        gp_Pnt(60, 0, -r)
    };
    tube.explicitNotchLoops.push_back(loop);

    RollCageProject project;
    project.addTube(tube);

    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    StraightExportOptions options;
    options.writeStep = false;
    options.writeStl = false;
    options.writeReport = true;
    options.extractNotches = true;

    StraightNotchedTubeExporter exporter;
    const QString outputBase = dir.filePath(QStringLiteral("explicit_notch"));
    const auto result = exporter.exportTube(project, tube.id, outputBase, options);
    EXPECT_TRUE(result.success);
    EXPECT_EQ(result.outputFiles.size(), 1);

    QFile reportFile(outputBase + QStringLiteral(".json"));
    EXPECT_TRUE(reportFile.open(QIODevice::ReadOnly));
    const QJsonDocument reportDoc = QJsonDocument::fromJson(reportFile.readAll());
    EXPECT_TRUE(reportDoc.isObject());
    const QJsonArray notches = reportDoc.object().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 1);
    EXPECT_EQ(notches.at(0).toObject().value(QStringLiteral("id")).toString(), QStringLiteral("TubeNotch_1_loop_1"));
    return 0;
}
```

Add missing include at the top if not already present:

```cpp
#include <QFile>
#include <QJsonDocument>
```

Call it from `main()` after the existing report-writing tests:

```cpp
EXPECT_EQ(testExportReportIncludesExplicitNotchLoop(), 0);
```

- [ ] **Step 2: Verify RED or GREEN intentionally**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
```

Expected after Tasks 2-4: PASS. If it fails because the boolean cut rejects the loop, keep `result.success` expectation and inspect the output warning; the report should still be written because failed individual notch cuts are warnings, not fatal export errors.

- [ ] **Step 3: If report misses notches, fix exporter report ordering**

If `notches.size()` is `0`, verify this block in `StraightNotchedTubeExporter::exportTube()` still pushes `report.notches.push_back(mapped);` before the `mapped.materialPoints.size() < 3` skip:

```cpp
mapper.annotateBendOverlap(mapped);
mapped.warnings = mappingWarnings + mapped.warnings;
appendWarnings(result.warnings, mapped.warnings);
report.notches.push_back(mapped);
```

If the block is after a skip, move `report.notches.push_back(mapped);` before skip decisions so reports capture imported notch metadata even when cutting is skipped.

- [ ] **Step 4: Verify GREEN**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
```

Expected: PASS.

- [ ] **Step 5: Checkpoint**

Do not commit unless the user explicitly asks. Record changed files.

---

## Task 6: Documentation and Manual Verification Record

**Files:**
- Modify: `docs/solidworks-tube-payload/README.md`
- Create or modify: `docs/solidworks-tube-payload/verification.md`
- Modify: `docs/PROJECT_STATUS.md`

- [ ] **Step 1: Update README workflow**

Add this section to `docs/solidworks-tube-payload/README.md`:

```markdown
## Notch/Coping Workflow

1. In SolidWorks, keep the 3D sketch named `TubeCenterline`.
2. Rename each notch/coping `Cut-Extrude` feature to `TubeNotch_1`, `TubeNotch_2`, etc.
3. Run `tools/solidworks/TubeCADExportPayload.bas`.
4. Confirm `tube_metadata.json` contains `notches[].boundaryLoops[].points`.
5. In TubeCAD, choose `File > Import SolidWorks Tube Payload...` and select the payload folder.
6. TubeCAD maps explicit notch boundary loops onto the developed straight tube. It does not scan all STEP edges for SolidWorks payloads.
```

- [ ] **Step 2: Create or update verification doc**

If `docs/solidworks-tube-payload/verification.md` does not exist, create it with:

```markdown
# SolidWorks Tube Payload Verification

## Latest Manual Payload

- Payload folder: `E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output`
- Source SolidWorks part: `38.1.SLDPRT`
- Centerline: `TubeCenterline`
- Notch features: `TubeNotch_1`, `TubeNotch_2`

## Automated Checks

- `SolidWorksTubePayloadTest`: PENDING
- `StraightNotchedExportTest`: PENDING
- `TubeCAD Release build`: PENDING

## Manual Checks

- Macro exports `tube_trimmed.step`: PASS
- Macro exports `tube_metadata.json`: PASS
- JSON has `notches[].boundaryLoops[].points`: PASS
- TubeCAD imports payload without freezing: PENDING
- Straight JSON has non-empty `notches`: PENDING
- Straight STEP shows notch/coping cuts: PENDING

## Notes

- SolidWorks payload import must avoid fallback STEP-edge notch scanning.
- If individual boolean cuts fail, preserve mapped notch report data and warnings.
```

If it exists, update the same fields instead of duplicating sections.

- [ ] **Step 3: Update project status**

In `docs/PROJECT_STATUS.md`, update `In Progress` to:

```markdown
- [ ] Implement SolidWorks notch/coping payload support in TubeCAD - next task: parse `notches[].boundaryLoops` and map explicit loops through the straight exporter.
```

Add a completed bullet after implementation:

```markdown
- [x] SolidWorks notch boundary payload plan - created plan for parsing, storing, extracting, exporting, and verifying `TubeNotch_*` boundary loops.
```

- [ ] **Step 4: Full Release verification**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_solidworks_tube_payload -- /m:1 /v:minimal
ctest --test-dir build -C Release -R SolidWorksTubePayloadTest --output-on-failure
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
```

Expected: all commands PASS.

- [ ] **Step 5: Manual verification**

1. Run SolidWorks macro on the notched `38.1.SLDPRT` sample.
2. Import `E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output` in rebuilt TubeCAD Release.
3. Confirm TubeCAD does not freeze.
4. Open `debug_output\38.1.SLDPRT_straight.json`.
5. Confirm:

```json
"notches": [
```

is non-empty and includes `TubeNotch_1_loop_` and `TubeNotch_2_loop_` ids.

6. Inspect `debug_output\38.1.SLDPRT_straight.step` visually.
7. Record whether the straight tube cuts are visible, misplaced, or only reported with warnings.

- [ ] **Step 6: Checkpoint**

Do not commit unless the user explicitly asks. Summarize automated and manual results.

---

## Known Risks and Fix Strategy

- SolidWorks can emit two loops per notch because the tube is hollow. Initial exporter behavior uses every explicit loop. If this over-cuts, add a follow-up filter that keeps the loop whose average radius from the developed centerline is closest to `outerDiameterMm / 2`.
- If boundary-loop points are not ordered, `CutNormalizer` may create a weak cutting solid. First implementation preserves macro order. If cuts fail, add loop ordering by nearest-neighbor in material coordinates after mapping.
- If a notch crosses a bend zone, the current exporter reports geometric-only compensation warnings. This is acceptable for MVP validation.
- If the straight STEP lacks visible cuts but JSON has mapped notches, keep the report data and improve cutting-tool generation in a follow-up task.

## Self-Review

- Spec coverage: covers parsing SolidWorks notch JSON, storing explicit loops, extracting loops without STEP-edge fallback, enabling import-time notch extraction, automated tests, and manual validation.
- Placeholder scan: no placeholder markers or unspecified "handle edge cases" steps remain.
- Type consistency: `PayloadNotchBoundaryLoop`, `PayloadNotch`, `TubeNotchBoundaryLoop`, `explicitNotchLoops`, and `boundaryLoops` names match across tasks.
