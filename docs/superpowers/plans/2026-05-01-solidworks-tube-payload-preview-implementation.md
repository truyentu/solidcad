# SolidWorks Tube Payload Preview Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a SolidWorks 2025 macro plus TubeCAD payload importer/preview workflow for validating straight notched tube export with real SolidWorks-authored bent/notched tubes.

**Architecture:** Keep SolidWorks integration file-based for MVP. The macro writes `tube_trimmed.step` and `tube_metadata.json`; TubeCAD reads the payload, constructs a temporary `TubeMember`, runs `StraightNotchedTubeExporter`, and displays bent source plus straight result in the existing VTK viewer.

**Tech Stack:** SolidWorks 2025 VBA macro, C++17, Qt6, OpenCASCADE 7.9, VTK, existing TubeCAD `RollCageProject`, `TubeMember`, and `StraightNotchedTubeExporter`.

---

## Required Context

- Feature folder: `docs/solidworks-tube-payload/`
- Schema: `docs/solidworks-tube-payload/payload-schema.md`
- Straight exporter: `src/core/export/StraightNotchedTubeExporter.h/.cpp`
- Tube model: `src/core/occt/RollCageProject.h`
- Viewer: `src/viewer/VTKViewerWidget.h/.cpp`
- UI: `src/app/MainWindow.h/.cpp`
- Tests: `tests/Unit/test_straight_notched_export.cpp`, `tests/CMakeLists.txt`

## New Files

- `tools/solidworks/TubeCADExportPayload.bas`
- `src/core/import/solidworks/SolidWorksTubePayload.h`
- `src/core/import/solidworks/SolidWorksTubePayloadReader.h/.cpp`
- `src/core/import/solidworks/SolidWorksTubePayloadConverter.h/.cpp`
- `tests/Unit/test_solidworks_tube_payload.cpp`
- `docs/solidworks-tube-payload/samples/README.md`

## Modified Files

- `CMakeLists.txt`
- `tests/CMakeLists.txt`
- `src/app/MainWindow.h`
- `src/app/MainWindow.cpp`
- `src/viewer/VTKViewerWidget.h`
- `src/viewer/VTKViewerWidget.cpp`
- `docs/solidworks-tube-payload/payload-schema.md` only if schema defects are found.

---

## Task 1: Payload Types and JSON Reader Tests

**Files:**
- Create: `src/core/import/solidworks/SolidWorksTubePayload.h`
- Create: `src/core/import/solidworks/SolidWorksTubePayloadReader.h`
- Create: `src/core/import/solidworks/SolidWorksTubePayloadReader.cpp`
- Create: `tests/Unit/test_solidworks_tube_payload.cpp`
- Modify: `tests/CMakeLists.txt`
- Modify: `CMakeLists.txt`

- [x] **Step 1: Add failing JSON parse test**

Create `tests/Unit/test_solidworks_tube_payload.cpp`:

```cpp
#include <core/import/solidworks/SolidWorksTubePayloadReader.h>
#include <QTemporaryDir>
#include <QFile>
#include <iostream>

#define EXPECT_TRUE(e) do{if(!(e)){std::cerr<<"FAIL " #e " line "<<__LINE__<<std::endl;return 1;}}while(0)
#define EXPECT_EQ(a,b) do{if(!((a)==(b))){std::cerr<<"FAIL EQ line "<<__LINE__<<std::endl;return 1;}}while(0)
#define EXPECT_NEAR(a,b,t) do{if(std::abs((a)-(b))>(t)){std::cerr<<"FAIL NEAR line "<<__LINE__<<std::endl;return 1;}}while(0)

static bool writeText(const QString& path, const QByteArray& data) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    return f.write(data) == data.size();
}

static int testReadsValidPayloadMetadata() {
    using namespace TubeCAD::Import::SolidWorks;
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    EXPECT_TRUE(writeText(dir.filePath("tube_trimmed.step"), "ISO-10303-21;\nEND-ISO-10303-21;\n"));
    EXPECT_TRUE(writeText(dir.filePath("tube_metadata.json"), R"JSON({
      "schemaVersion": 1,
      "source": {"system":"SolidWorks","version":"2025","documentPath":"C:/tmp/tube.SLDPRT","bodyName":"TubeBody"},
      "units": "mm",
      "stepFile": "tube_trimmed.step",
      "tube": {"id": 7, "name": "SW Tube", "outerDiameterMm": 38.1, "wallThicknessMm": 2.0},
      "centerline": [
        {"type":"line","p1":[0,0,0],"p2":[100,0,0]},
        {"type":"arc","p1":[100,0,0],"p2":[135.355339,14.644661,0],"p3":[150,50,0],"center":[100,50,0],"normal":[0,0,1],"radiusMm":50}
      ]
    })JSON"));

    SolidWorksTubePayloadReader reader;
    QString error;
    auto payload = reader.readFolder(dir.path(), error);
    EXPECT_TRUE(payload.has_value());
    EXPECT_EQ(payload->tubeId, 7);
    EXPECT_EQ(payload->tubeName, QStringLiteral("SW Tube"));
    EXPECT_NEAR(payload->outerDiameterMm, 38.1, 1e-9);
    EXPECT_EQ(payload->segments.size(), size_t(2));
    EXPECT_TRUE(error.isEmpty());
    return 0;
}

static int testRejectsMissingMetadata() {
    using namespace TubeCAD::Import::SolidWorks;
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    SolidWorksTubePayloadReader reader;
    QString error;
    auto payload = reader.readFolder(dir.path(), error);
    EXPECT_TRUE(!payload.has_value());
    EXPECT_TRUE(error.contains("tube_metadata.json", Qt::CaseInsensitive));
    return 0;
}

int main() {
    EXPECT_EQ(testReadsValidPayloadMetadata(), 0);
    EXPECT_EQ(testRejectsMissingMetadata(), 0);
    std::cout << "SolidWorks tube payload tests passed" << std::endl;
    return 0;
}
```

- [x] **Step 2: Add test target and verify RED**

Append to `tests/CMakeLists.txt`:

```cmake
add_executable(test_solidworks_tube_payload
    Unit/test_solidworks_tube_payload.cpp
)
target_include_directories(test_solidworks_tube_payload PRIVATE ${CMAKE_SOURCE_DIR}/src ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(test_solidworks_tube_payload PRIVATE Qt6::Core TKernel TKMath)
set_target_properties(test_solidworks_tube_payload PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME SolidWorksTubePayloadTest COMMAND test_solidworks_tube_payload)
```

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_solidworks_tube_payload
```

Expected: FAIL because headers do not exist.

- [x] **Step 3: Implement payload types**

Create `src/core/import/solidworks/SolidWorksTubePayload.h`:

```cpp
#pragma once

#include <QString>
#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>
#include <vector>

namespace TubeCAD::Import::SolidWorks {

enum class PayloadSegmentType { Line, Arc };

struct PayloadSegment {
    PayloadSegmentType type = PayloadSegmentType::Line;
    gp_Pnt p1;
    gp_Pnt p2;
    gp_Pnt p3;
    gp_Pnt center;
    gp_Dir normal{0, 0, 1};
    double radiusMm = 0.0;
};

struct SolidWorksTubePayload {
    int schemaVersion = 1;
    QString sourceDocumentPath;
    QString bodyName;
    QString payloadFolder;
    QString stepPath;
    int tubeId = 1;
    QString tubeName;
    double outerDiameterMm = 0.0;
    double wallThicknessMm = 0.0;
    std::vector<PayloadSegment> segments;
};

} // namespace TubeCAD::Import::SolidWorks
```

- [x] **Step 4: Implement reader header**

Create `src/core/import/solidworks/SolidWorksTubePayloadReader.h`:

```cpp
#pragma once

#include "SolidWorksTubePayload.h"
#include <optional>

namespace TubeCAD::Import::SolidWorks {

class SolidWorksTubePayloadReader {
public:
    std::optional<SolidWorksTubePayload> readFolder(const QString& folderPath, QString& errorMessage) const;

private:
    std::optional<SolidWorksTubePayload> readJson(const QString& folderPath,
                                                  const QByteArray& jsonBytes,
                                                  QString& errorMessage) const;
};

} // namespace TubeCAD::Import::SolidWorks
```

- [x] **Step 5: Implement reader cpp**

Create `src/core/import/solidworks/SolidWorksTubePayloadReader.cpp`:

```cpp
#include "SolidWorksTubePayloadReader.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

namespace TubeCAD::Import::SolidWorks {

namespace {

std::optional<gp_Pnt> readPoint(const QJsonValue& value) {
    const QJsonArray a = value.toArray();
    if (a.size() != 3) return std::nullopt;
    return gp_Pnt(a.at(0).toDouble(), a.at(1).toDouble(), a.at(2).toDouble());
}

std::optional<gp_Dir> readDir(const QJsonValue& value) {
    const QJsonArray a = value.toArray();
    if (a.size() != 3) return std::nullopt;
    try {
        return gp_Dir(a.at(0).toDouble(), a.at(1).toDouble(), a.at(2).toDouble());
    } catch (...) {
        return std::nullopt;
    }
}

bool validDimensions(double od, double wt) {
    return std::isfinite(od) && std::isfinite(wt) && od > 0.0 && wt > 0.0 && wt < od * 0.5;
}

} // namespace

std::optional<SolidWorksTubePayload> SolidWorksTubePayloadReader::readFolder(const QString& folderPath,
                                                                             QString& errorMessage) const {
    errorMessage.clear();
    const QDir dir(folderPath);
    if (!dir.exists()) {
        errorMessage = QStringLiteral("Payload folder does not exist: %1").arg(folderPath);
        return std::nullopt;
    }

    QFile metadataFile(dir.filePath(QStringLiteral("tube_metadata.json")));
    if (!metadataFile.open(QIODevice::ReadOnly)) {
        errorMessage = QStringLiteral("Cannot open tube_metadata.json in payload folder: %1").arg(folderPath);
        return std::nullopt;
    }

    return readJson(folderPath, metadataFile.readAll(), errorMessage);
}

std::optional<SolidWorksTubePayload> SolidWorksTubePayloadReader::readJson(const QString& folderPath,
                                                                           const QByteArray& jsonBytes,
                                                                           QString& errorMessage) const {
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        errorMessage = QStringLiteral("Invalid tube_metadata.json: %1").arg(parseError.errorString());
        return std::nullopt;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("schemaVersion")).toInt() != 1) {
        errorMessage = QStringLiteral("Unsupported SolidWorks payload schemaVersion.");
        return std::nullopt;
    }
    if (root.value(QStringLiteral("units")).toString() != QStringLiteral("mm")) {
        errorMessage = QStringLiteral("SolidWorks payload units must be mm.");
        return std::nullopt;
    }

    SolidWorksTubePayload payload;
    payload.schemaVersion = 1;
    payload.payloadFolder = folderPath;
    payload.sourceDocumentPath = root.value(QStringLiteral("source")).toObject().value(QStringLiteral("documentPath")).toString();
    payload.bodyName = root.value(QStringLiteral("source")).toObject().value(QStringLiteral("bodyName")).toString();

    const QDir dir(folderPath);
    const QString stepFile = root.value(QStringLiteral("stepFile")).toString();
    payload.stepPath = dir.filePath(stepFile);
    if (stepFile.isEmpty() || !QFile::exists(payload.stepPath)) {
        errorMessage = QStringLiteral("Payload STEP file is missing: %1").arg(stepFile);
        return std::nullopt;
    }

    const QJsonObject tube = root.value(QStringLiteral("tube")).toObject();
    payload.tubeId = tube.value(QStringLiteral("id")).toInt(1);
    payload.tubeName = tube.value(QStringLiteral("name")).toString(QStringLiteral("SolidWorks Tube"));
    payload.outerDiameterMm = tube.value(QStringLiteral("outerDiameterMm")).toDouble();
    payload.wallThicknessMm = tube.value(QStringLiteral("wallThicknessMm")).toDouble();
    if (!validDimensions(payload.outerDiameterMm, payload.wallThicknessMm)) {
        errorMessage = QStringLiteral("Invalid tube dimensions in SolidWorks payload.");
        return std::nullopt;
    }

    const QJsonArray segments = root.value(QStringLiteral("centerline")).toArray();
    if (segments.isEmpty()) {
        errorMessage = QStringLiteral("SolidWorks payload centerline is empty.");
        return std::nullopt;
    }

    for (const QJsonValue& segmentValue : segments) {
        const QJsonObject obj = segmentValue.toObject();
        PayloadSegment segment;
        const QString type = obj.value(QStringLiteral("type")).toString();
        if (type == QStringLiteral("line")) {
            auto p1 = readPoint(obj.value(QStringLiteral("p1")));
            auto p2 = readPoint(obj.value(QStringLiteral("p2")));
            if (!p1 || !p2) {
                errorMessage = QStringLiteral("Invalid line segment in SolidWorks payload.");
                return std::nullopt;
            }
            segment.type = PayloadSegmentType::Line;
            segment.p1 = *p1;
            segment.p2 = *p2;
        } else if (type == QStringLiteral("arc")) {
            auto p1 = readPoint(obj.value(QStringLiteral("p1")));
            auto p2 = readPoint(obj.value(QStringLiteral("p2")));
            auto p3 = readPoint(obj.value(QStringLiteral("p3")));
            auto center = readPoint(obj.value(QStringLiteral("center")));
            auto normal = readDir(obj.value(QStringLiteral("normal")));
            const double radius = obj.value(QStringLiteral("radiusMm")).toDouble();
            if (!p1 || !p2 || !p3 || !center || !normal || !std::isfinite(radius) || radius <= 0.0) {
                errorMessage = QStringLiteral("Invalid arc segment in SolidWorks payload.");
                return std::nullopt;
            }
            segment.type = PayloadSegmentType::Arc;
            segment.p1 = *p1;
            segment.p2 = *p2;
            segment.p3 = *p3;
            segment.center = *center;
            segment.normal = *normal;
            segment.radiusMm = radius;
        } else {
            errorMessage = QStringLiteral("Unknown SolidWorks centerline segment type: %1").arg(type);
            return std::nullopt;
        }
        payload.segments.push_back(segment);
    }

    return payload;
}

} // namespace TubeCAD::Import::SolidWorks
```

- [x] **Step 6: Add CMake entries and verify GREEN**

Add to root `CMakeLists.txt` `SOURCES`:

```cmake
src/core/import/solidworks/SolidWorksTubePayloadReader.cpp
```

Add to root `CMakeLists.txt` `HEADERS`:

```cmake
src/core/import/solidworks/SolidWorksTubePayload.h
src/core/import/solidworks/SolidWorksTubePayloadReader.h
```

Update `tests/CMakeLists.txt` test target:

```cmake
add_executable(test_solidworks_tube_payload
    Unit/test_solidworks_tube_payload.cpp
    ../src/core/import/solidworks/SolidWorksTubePayloadReader.cpp
)
```

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_solidworks_tube_payload
ctest --test-dir build -C Release -R SolidWorksTubePayloadTest --output-on-failure
```

Expected: PASS.

- [ ] **Step 7: Commit**

```powershell
git add CMakeLists.txt tests/CMakeLists.txt tests/Unit/test_solidworks_tube_payload.cpp src/core/import/solidworks/SolidWorksTubePayload.h src/core/import/solidworks/SolidWorksTubePayloadReader.h src/core/import/solidworks/SolidWorksTubePayloadReader.cpp
git commit -m "feat: read SolidWorks tube payload metadata"
```

---

## Task 2: Convert Payload to TubeMember

**Files:**
- Create: `src/core/import/solidworks/SolidWorksTubePayloadConverter.h`
- Create: `src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp`
- Modify: `tests/Unit/test_solidworks_tube_payload.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`

- [x] **Step 1: Add failing converter test**

Append to `tests/Unit/test_solidworks_tube_payload.cpp`:

```cpp
#include <core/import/solidworks/SolidWorksTubePayloadConverter.h>

static int testConvertsPayloadToTubeMember() {
    using namespace TubeCAD::Import::SolidWorks;
    SolidWorksTubePayload payload;
    payload.tubeId = 42;
    payload.tubeName = QStringLiteral("Converted Tube");
    payload.outerDiameterMm = 38.1;
    payload.wallThicknessMm = 2.0;
    PayloadSegment line;
    line.type = PayloadSegmentType::Line;
    line.p1 = gp_Pnt(0,0,0);
    line.p2 = gp_Pnt(100,0,0);
    payload.segments.push_back(line);

    SolidWorksTubePayloadConverter converter;
    QString error;
    auto tube = converter.toTubeMember(payload, TopoDS_Shape(), error);
    EXPECT_TRUE(tube.has_value());
    EXPECT_EQ(tube->id, 42);
    EXPECT_EQ(tube->name, QStringLiteral("Converted Tube"));
    EXPECT_EQ(tube->builderSegments.size(), size_t(1));
    EXPECT_TRUE(tube->isBuilt);
    EXPECT_TRUE(tube->isTrimmed);
    return 0;
}
```

Call it from `main()`:

```cpp
EXPECT_EQ(testConvertsPayloadToTubeMember(), 0);
```

- [x] **Step 2: Run test to verify RED**

```powershell
cmake --build build --config Release --target test_solidworks_tube_payload
```

Expected: FAIL because converter header does not exist.

- [x] **Step 3: Implement converter header**

Create `src/core/import/solidworks/SolidWorksTubePayloadConverter.h`:

```cpp
#pragma once

#include "SolidWorksTubePayload.h"
#include <core/occt/RollCageProject.h>
#include <TopoDS_Shape.hxx>
#include <optional>

namespace TubeCAD::Import::SolidWorks {

class SolidWorksTubePayloadConverter {
public:
    std::optional<TubeMember> toTubeMember(const SolidWorksTubePayload& payload,
                                           const TopoDS_Shape& trimmedShape,
                                           QString& errorMessage) const;
};

} // namespace TubeCAD::Import::SolidWorks
```

- [x] **Step 4: Implement converter cpp**

Create `src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp`:

```cpp
#include "SolidWorksTubePayloadConverter.h"

#include <core/occt/TubeBuilder.h>

namespace TubeCAD::Import::SolidWorks {

std::optional<TubeMember> SolidWorksTubePayloadConverter::toTubeMember(const SolidWorksTubePayload& payload,
                                                                       const TopoDS_Shape& trimmedShape,
                                                                       QString& errorMessage) const {
    errorMessage.clear();
    if (payload.outerDiameterMm <= 0.0 || payload.wallThicknessMm <= 0.0 ||
        payload.wallThicknessMm >= payload.outerDiameterMm * 0.5) {
        errorMessage = QStringLiteral("Invalid tube dimensions in SolidWorks payload.");
        return std::nullopt;
    }
    if (payload.segments.empty()) {
        errorMessage = QStringLiteral("SolidWorks payload centerline is empty.");
        return std::nullopt;
    }

    TubeMember tube;
    tube.id = payload.tubeId;
    tube.name = payload.tubeName.isEmpty() ? QStringLiteral("SolidWorks Tube") : payload.tubeName;
    tube.outerDiameter = payload.outerDiameterMm;
    tube.wallThickness = payload.wallThicknessMm;
    tube.isBuilt = true;
    tube.isTrimmed = true;
    tube.solidShape = trimmedShape;
    tube.trimmedShape = trimmedShape;

    for (const PayloadSegment& payloadSegment : payload.segments) {
        CenterlineSegment segment;
        if (payloadSegment.type == PayloadSegmentType::Line) {
            segment.type = CenterlineSegmentType::Line;
            segment.p1 = payloadSegment.p1;
            segment.p2 = payloadSegment.p2;
        } else {
            segment.type = CenterlineSegmentType::Arc;
            segment.p1 = payloadSegment.p1;
            segment.p2 = payloadSegment.p2;
            segment.p3 = payloadSegment.p3;
            segment.center = payloadSegment.center;
            segment.normal = payloadSegment.normal;
            segment.radius = payloadSegment.radiusMm;
        }
        tube.builderSegments.push_back(segment);
    }

    return tube;
}

} // namespace TubeCAD::Import::SolidWorks
```

- [x] **Step 5: Add CMake and verify GREEN**

Add to root `CMakeLists.txt` `SOURCES`:

```cmake
src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp
```

Add to root `CMakeLists.txt` `HEADERS`:

```cmake
src/core/import/solidworks/SolidWorksTubePayloadConverter.h
```

Add to `test_solidworks_tube_payload` sources:

```cmake
../src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp
```

Run:

```powershell
cmake --build build --config Release --target test_solidworks_tube_payload
ctest --test-dir build -C Release -R SolidWorksTubePayloadTest --output-on-failure
```

Expected: PASS.

- [ ] **Step 6: Commit**

```powershell
git add CMakeLists.txt tests/CMakeLists.txt tests/Unit/test_solidworks_tube_payload.cpp src/core/import/solidworks/SolidWorksTubePayloadConverter.h src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp
git commit -m "feat: convert SolidWorks payload to tube member"
```

---

## Task 3: STEP Import for Payload Shape

**Files:**
- Modify: `src/core/import/solidworks/SolidWorksTubePayloadReader.h`
- Modify: `src/core/import/solidworks/SolidWorksTubePayloadReader.cpp`
- Modify: `tests/Unit/test_solidworks_tube_payload.cpp`
- Modify: `tests/CMakeLists.txt`

- [x] **Step 1: Add missing STEP import test**

Append to `tests/Unit/test_solidworks_tube_payload.cpp`:

```cpp
static int testImportStepRejectsInvalidStep() {
    using namespace TubeCAD::Import::SolidWorks;
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    const QString stepPath = dir.filePath("bad.step");
    EXPECT_TRUE(writeText(stepPath, "not a step file"));
    SolidWorksTubePayloadReader reader;
    QString error;
    TopoDS_Shape shape = reader.importStepShape(stepPath, error);
    EXPECT_TRUE(shape.IsNull());
    EXPECT_TRUE(error.contains("STEP", Qt::CaseInsensitive));
    return 0;
}
```

Call it from `main()`:

```cpp
EXPECT_EQ(testImportStepRejectsInvalidStep(), 0);
```

- [x] **Step 2: Verify RED**

```powershell
cmake --build build --config Release --target test_solidworks_tube_payload
```

Expected: FAIL because `importStepShape()` is missing.

- [x] **Step 3: Add reader API**

Add to `SolidWorksTubePayloadReader.h` public section:

```cpp
TopoDS_Shape importStepShape(const QString& stepPath, QString& errorMessage) const;
```

Add include:

```cpp
#include <TopoDS_Shape.hxx>
```

- [x] **Step 4: Implement STEP import**

Add to `SolidWorksTubePayloadReader.cpp`:

```cpp
#include <STEPControl_Reader.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <QFile>
```

Add method:

```cpp
TopoDS_Shape SolidWorksTubePayloadReader::importStepShape(const QString& stepPath,
                                                          QString& errorMessage) const {
    errorMessage.clear();
    if (!QFile::exists(stepPath)) {
        errorMessage = QStringLiteral("STEP file does not exist: %1").arg(stepPath);
        return TopoDS_Shape();
    }

    STEPControl_Reader reader;
    const QByteArray encoded = QFile::encodeName(stepPath);
    const IFSelect_ReturnStatus status = reader.ReadFile(encoded.constData());
    if (status != IFSelect_RetDone) {
        errorMessage = QStringLiteral("Failed to read STEP file: %1").arg(stepPath);
        return TopoDS_Shape();
    }

    reader.TransferRoots();
    TopoDS_Shape shape = reader.OneShape();
    if (shape.IsNull()) {
        errorMessage = QStringLiteral("STEP file did not contain an importable shape: %1").arg(stepPath);
    }
    return shape;
}
```

- [x] **Step 5: Update test links and verify**

Add OCCT STEP libs to `test_solidworks_tube_payload`:

```cmake
TKXSBase TKDE TKDESTEP
```

Run:

```powershell
cmake --build build --config Release --target test_solidworks_tube_payload
ctest --test-dir build -C Release -R SolidWorksTubePayloadTest --output-on-failure
```

Expected: PASS.

- [ ] **Step 6: Commit**

```powershell
git add tests/Unit/test_solidworks_tube_payload.cpp tests/CMakeLists.txt src/core/import/solidworks/SolidWorksTubePayloadReader.h src/core/import/solidworks/SolidWorksTubePayloadReader.cpp
git commit -m "feat: import SolidWorks payload STEP shape"
```

---

## Task 4: TubeCAD UI Import Action

**Files:**
- Modify: `src/app/MainWindow.h`
- Modify: `src/app/MainWindow.cpp`
- Modify: `CMakeLists.txt`

- [x] **Step 1: Add slot**

Add to `MainWindow.h` private slots:

```cpp
void onImportSolidWorksTubePayload();
```

- [x] **Step 2: Add include and menu action**

Add to `MainWindow.cpp`:

```cpp
#include "core/import/solidworks/SolidWorksTubePayloadReader.h"
#include "core/import/solidworks/SolidWorksTubePayloadConverter.h"
```

In `setupMenuBar()` after `Import STL...`, add:

```cpp
QAction* importSolidWorksTubePayloadAction = fileMenu->addAction(tr("Import SolidWorks Tube Payload..."));
connect(importSolidWorksTubePayloadAction, &QAction::triggered, this, &MainWindow::onImportSolidWorksTubePayload);
```

- [x] **Step 3: Implement handler**

Add to `MainWindow.cpp`:

```cpp
void MainWindow::onImportSolidWorksTubePayload()
{
    const QString folderPath = QFileDialog::getExistingDirectory(
        this,
        tr("Import SolidWorks Tube Payload"),
        QString());
    if (folderPath.isEmpty()) {
        return;
    }

    using namespace TubeCAD::Import::SolidWorks;
    SolidWorksTubePayloadReader reader;
    QString error;
    auto payload = reader.readFolder(folderPath, error);
    if (!payload) {
        QMessageBox::critical(this, tr("SolidWorks Tube Payload"), error);
        return;
    }

    TopoDS_Shape sourceShape = reader.importStepShape(payload->stepPath, error);
    if (sourceShape.IsNull()) {
        QMessageBox::critical(this, tr("SolidWorks Tube Payload"), error);
        return;
    }

    SolidWorksTubePayloadConverter converter;
    auto tube = converter.toTubeMember(*payload, sourceShape, error);
    if (!tube) {
        QMessageBox::critical(this, tr("SolidWorks Tube Payload"), error);
        return;
    }

    RollCageProject project;
    project.addTube(*tube);

    const QString outputBase = QDir(folderPath).filePath(payload->tubeName + QStringLiteral("_straight"));
    TubeCAD::Export::StraightExportOptions options;
    options.writeStep = true;
    options.writeStl = false;
    options.writeReport = true;

    TubeCAD::Export::StraightNotchedTubeExporter exporter;
    const auto result = exporter.exportTube(project, tube->id, outputBase, options);
    if (!result.success) {
        QMessageBox::critical(this, tr("SolidWorks Tube Payload"), result.errorMessage);
        return;
    }

    updateStatusBar(tr("Imported SolidWorks tube payload and generated straight preview."));
    QMessageBox::information(this,
        tr("SolidWorks Tube Payload"),
        tr("Generated straight tube outputs:\n%1").arg(result.outputFiles.join(QStringLiteral("\n"))));
}
```

- [x] **Step 4: Add CMake sources**

Add importer files to root `CMakeLists.txt` if not already added by earlier tasks.

- [x] **Step 5: Build**

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
```

Expected: PASS.

- [ ] **Step 6: Commit**

```powershell
git add CMakeLists.txt src/app/MainWindow.h src/app/MainWindow.cpp
git commit -m "feat: import SolidWorks tube payload in TubeCAD"
```

---

## Task 5: Preview Bent Source and Straight Result

**Files:**
- Modify: `src/viewer/VTKViewerWidget.h`
- Modify: `src/viewer/VTKViewerWidget.cpp`
- Modify: `src/app/MainWindow.cpp`

- [x] **Step 1: Add viewer API**

Add to `VTKViewerWidget.h` public methods:

```cpp
void setPreviewSourceShape(const TopoDS_Shape& shape);
void setPreviewStraightShape(const TopoDS_Shape& shape);
void clearSolidWorksPayloadPreview();
```

Add private actors:

```cpp
vtkSmartPointer<vtkActor> m_previewSourceActor;
vtkSmartPointer<vtkActor> m_previewStraightActor;
```

- [x] **Step 2: Extract shape-to-actor helper**

In `VTKViewerWidget.cpp`, factor the mesh conversion logic from `setPartDocumentShape()` into:

```cpp
vtkSmartPointer<vtkActor> VTKViewerWidget::createShapeActor(const TopoDS_Shape& shape,
                                                            const QColor& color,
                                                            double opacity,
                                                            const gp_Vec& offset);
```

Add declaration in private section of `VTKViewerWidget.h`:

```cpp
vtkSmartPointer<vtkActor> createShapeActor(const TopoDS_Shape& shape,
                                           const QColor& color,
                                           double opacity,
                                           const gp_Vec& offset);
```

- [x] **Step 3: Implement preview actor methods**

Implement:

```cpp
void VTKViewerWidget::setPreviewSourceShape(const TopoDS_Shape& shape)
{
    if (m_previewSourceActor) {
        m_renderer->RemoveActor(m_previewSourceActor);
        m_previewSourceActor = nullptr;
    }
    m_previewSourceActor = createShapeActor(shape, QColor(150, 150, 150), 0.35, gp_Vec(0, 0, 0));
    if (m_previewSourceActor) {
        m_renderer->AddActor(m_previewSourceActor);
    }
    renderWindow()->Render();
}

void VTKViewerWidget::setPreviewStraightShape(const TopoDS_Shape& shape)
{
    if (m_previewStraightActor) {
        m_renderer->RemoveActor(m_previewStraightActor);
        m_previewStraightActor = nullptr;
    }
    m_previewStraightActor = createShapeActor(shape, QColor(40, 170, 220), 1.0, gp_Vec(0, 250, 0));
    if (m_previewStraightActor) {
        m_renderer->AddActor(m_previewStraightActor);
    }
    renderWindow()->Render();
}

void VTKViewerWidget::clearSolidWorksPayloadPreview()
{
    if (m_previewSourceActor) {
        m_renderer->RemoveActor(m_previewSourceActor);
        m_previewSourceActor = nullptr;
    }
    if (m_previewStraightActor) {
        m_renderer->RemoveActor(m_previewStraightActor);
        m_previewStraightActor = nullptr;
    }
    renderWindow()->Render();
}
```

- [x] **Step 4: Return straight shape for preview**

If `StraightNotchedTubeExporter` does not expose the generated shape, do not change its public result yet. Import the generated `*_straight.step` in the UI handler with `SolidWorksTubePayloadReader::importStepShape()` and pass that shape to `setPreviewStraightShape()`.

Add after successful export in `onImportSolidWorksTubePayload()`:

```cpp
const QString straightStepPath = outputBase + QStringLiteral(".step");
TopoDS_Shape straightShape = reader.importStepShape(straightStepPath, error);
m_vtkWidget->clearSolidWorksPayloadPreview();
m_vtkWidget->setPreviewSourceShape(sourceShape);
if (!straightShape.IsNull()) {
    m_vtkWidget->setPreviewStraightShape(straightShape);
}
```

- [x] **Step 5: Build and manually verify**

```powershell
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
```

Manual:

1. Launch `build/bin/Release/TubeCAD.exe`.
2. Use `File > Import SolidWorks Tube Payload...`.
3. Select a payload folder.
4. Confirm source bent tube is translucent gray.
5. Confirm straight result appears offset in blue.
6. Confirm generated `*_straight.step` and `*_straight.json` exist.

- [ ] **Step 6: Commit**

```powershell
git add src/viewer/VTKViewerWidget.h src/viewer/VTKViewerWidget.cpp src/app/MainWindow.cpp
git commit -m "feat: preview SolidWorks tube payload conversion"
```

---

## Task 6: SolidWorks 2025 VBA Macro

**Files:**
- Create: `tools/solidworks/TubeCADExportPayload.bas`
- Create: `docs/solidworks-tube-payload/samples/README.md`

- [x] **Step 1: Create macro source folder**

```powershell
New-Item -ItemType Directory -Force tools/solidworks docs/solidworks-tube-payload/samples
```

- [x] **Step 2: Add macro skeleton**

Create `tools/solidworks/TubeCADExportPayload.bas`:

```vb
Attribute VB_Name = "TubeCADExportPayload"
Option Explicit

Const swDocPART As Long = 1
Const swSaveAsCurrentVersion As Long = 0
Const swSaveAsOptions_Silent As Long = 1

Sub main()
    Dim swApp As Object
    Set swApp = Application.SldWorks

    Dim model As Object
    Set model = swApp.ActiveDoc
    If model Is Nothing Then
        MsgBox "Open a SolidWorks part before running TubeCAD export.", vbCritical
        Exit Sub
    End If
    If model.GetType <> swDocPART Then
        MsgBox "TubeCAD payload MVP supports active Part documents only.", vbCritical
        Exit Sub
    End If

    Dim folder As String
    folder = BrowseForFolder("Select TubeCAD payload output folder")
    If Len(folder) = 0 Then Exit Sub

    Dim stepPath As String
    stepPath = folder & "\tube_trimmed.step"

    Dim errors As Long
    Dim warnings As Long
    Dim ok As Boolean
    ok = model.Extension.SaveAs(stepPath, swSaveAsCurrentVersion, swSaveAsOptions_Silent, Nothing, errors, warnings)
    If Not ok Then
        MsgBox "Failed to export STEP. SolidWorks error code: " & CStr(errors), vbCritical
        Exit Sub
    End If

    Dim metadataPath As String
    metadataPath = folder & "\tube_metadata.json"
    WriteMetadata model, metadataPath

    MsgBox "TubeCAD payload exported:" & vbCrLf & stepPath & vbCrLf & metadataPath, vbInformation
End Sub

Private Sub WriteMetadata(ByVal model As Object, ByVal metadataPath As String)
    Dim od As String
    Dim wt As String
    od = ReadCustomProperty(model, "OuterDiameterMm")
    wt = ReadCustomProperty(model, "WallThicknessMm")
    If Len(od) = 0 Or Len(wt) = 0 Then
        Err.Raise vbObjectError + 100, , "Custom properties OuterDiameterMm and WallThicknessMm are required."
    End If

    Dim json As String
    json = "{" & vbCrLf
    json = json & "  ""schemaVersion"": 1," & vbCrLf
    json = json & "  ""source"": {""system"": ""SolidWorks"", ""version"": ""2025"", ""documentPath"": """ & JsonEscape(model.GetPathName) & """, ""bodyName"": ""ActivePart""}," & vbCrLf
    json = json & "  ""units"": ""mm""," & vbCrLf
    json = json & "  ""stepFile"": ""tube_trimmed.step""," & vbCrLf
    json = json & "  ""tube"": {""id"": 1, ""name"": """ & JsonEscape(model.GetTitle) & """, ""outerDiameterMm"": " & od & ", ""wallThicknessMm"": " & wt & "}," & vbCrLf
    json = json & "  ""centerline"": [" & vbCrLf
    json = json & ReadTubeCenterlineJson(model)
    json = json & "  ]" & vbCrLf
    json = json & "}" & vbCrLf

    Dim f As Integer
    f = FreeFile
    Open metadataPath For Output As #f
    Print #f, json
    Close #f
End Sub
```

- [x] **Step 3: Add macro helper functions**

Append to the same `.bas`:

```vb
Private Function ReadCustomProperty(ByVal model As Object, ByVal name As String) As String
    Dim mgr As Object
    Set mgr = model.Extension.CustomPropertyManager("")
    Dim valueOut As String
    Dim resolvedValue As String
    Dim wasResolved As Boolean
    mgr.Get6 name, False, valueOut, resolvedValue, wasResolved, False
    ReadCustomProperty = resolvedValue
    If Len(ReadCustomProperty) = 0 Then ReadCustomProperty = valueOut
End Function

Private Function JsonEscape(ByVal s As String) As String
    s = Replace(s, "\", "\\")
    s = Replace(s, Chr$(34), "\" & Chr$(34))
    JsonEscape = s
End Function

Private Function Mm(ByVal meters As Double) As Double
    Mm = meters * 1000#
End Function

Private Function PointJson(ByVal p As Variant) As String
    PointJson = "[" & FormatNumberInvariant(Mm(CDbl(p(0)))) & "," & _
                      FormatNumberInvariant(Mm(CDbl(p(1)))) & "," & _
                      FormatNumberInvariant(Mm(CDbl(p(2)))) & "]"
End Function

Private Function FormatNumberInvariant(ByVal value As Double) As String
    FormatNumberInvariant = Replace(Format$(value, "0.############"), ",", ".")
End Function
```

- [x] **Step 4: Add centerline extraction placeholder with explicit failure**

Append:

```vb
Private Function ReadTubeCenterlineJson(ByVal model As Object) As String
    Err.Raise vbObjectError + 101, , "TubeCenterline sketch extraction is not implemented in this macro skeleton."
End Function

Private Function BrowseForFolder(ByVal prompt As String) As String
    Dim shellApp As Object
    Set shellApp = CreateObject("Shell.Application")
    Dim folder As Object
    Set folder = shellApp.BrowseForFolder(0, prompt, 0, 0)
    If folder Is Nothing Then
        BrowseForFolder = ""
    Else
        BrowseForFolder = folder.Self.Path
    End If
End Function
```

This task intentionally creates a macro shell that exports STEP and validates properties. Sketch segment extraction is implemented in Task 7 after the shell runs in SolidWorks.

- [x] **Step 5: Add sample README**

Create `docs/solidworks-tube-payload/samples/README.md`:

```markdown
# SolidWorks Tube Payload Samples

Place local manual test payloads here only if they are small and safe to commit.

For large STEP files, store them outside git and record paths/results in `docs/solidworks-tube-payload/verification.md`.
```

- [x] **Step 6: Manual macro smoke test**

In SolidWorks 2025:

1. Open a single tube part.
2. Add custom properties `OuterDiameterMm` and `WallThicknessMm`.
3. Open VBA editor.
4. Import `tools/solidworks/TubeCADExportPayload.bas`.
5. Run `main`.

Expected:

- STEP is written.
- Macro stops with the explicit `TubeCenterline sketch extraction is not implemented` error before metadata is complete.
- This confirms SolidWorks macro loading and STEP export path work before sketch extraction is added.

- [ ] **Step 7: Commit**

```powershell
git add tools/solidworks/TubeCADExportPayload.bas docs/solidworks-tube-payload/samples/README.md
git commit -m "tools: add SolidWorks TubeCAD payload macro shell"
```

---

## Task 7: SolidWorks Macro Centerline Extraction

**Files:**
- Modify: `tools/solidworks/TubeCADExportPayload.bas`
- Modify: `docs/solidworks-tube-payload/payload-schema.md` only if SolidWorks API returns fields that require schema clarification.

- [x] **Step 1: Replace explicit failure with sketch lookup**

In `ReadTubeCenterlineJson`, replace the explicit error with:

```vb
Private Function ReadTubeCenterlineJson(ByVal model As Object) As String
    Dim feat As Object
    Set feat = model.FirstFeature
    Do While Not feat Is Nothing
        If feat.Name = "TubeCenterline" Then
            ReadTubeCenterlineJson = ReadSketchSegmentsJson(feat)
            Exit Function
        End If
        Set feat = feat.GetNextFeature
    Loop
    Err.Raise vbObjectError + 102, , "Required 3D sketch named TubeCenterline was not found."
End Function
```

- [x] **Step 2: Add sketch segment JSON extraction**

Append:

```vb
Private Function ReadSketchSegmentsJson(ByVal sketchFeature As Object) As String
    Dim sketch As Object
    Set sketch = sketchFeature.GetSpecificFeature2
    If sketch Is Nothing Then
        Err.Raise vbObjectError + 103, , "TubeCenterline feature is not a sketch."
    End If

    Dim segments As Variant
    segments = sketch.GetSketchSegments
    If IsEmpty(segments) Then
        Err.Raise vbObjectError + 104, , "TubeCenterline sketch has no segments."
    End If

    Dim json As String
    Dim i As Long
    For i = LBound(segments) To UBound(segments)
        If Len(json) > 0 Then json = json & "," & vbCrLf
        json = json & "    " & SketchSegmentJson(segments(i))
    Next i
    ReadSketchSegmentsJson = json & vbCrLf
End Function
```

- [x] **Step 3: Add line/arc segment conversion**

Append:

```vb
Private Function SketchSegmentJson(ByVal segment As Object) As String
    Dim typeName As String
    typeName = TypeName(segment)
    If InStr(1, typeName, "SketchLine", vbTextCompare) > 0 Then
        SketchSegmentJson = SketchLineJson(segment)
    ElseIf InStr(1, typeName, "SketchArc", vbTextCompare) > 0 Then
        SketchSegmentJson = SketchArcJson(segment)
    Else
        Err.Raise vbObjectError + 105, , "Unsupported TubeCenterline sketch segment type: " & typeName
    End If
End Function

Private Function SketchLineJson(ByVal line As Object) As String
    Dim sp As Object
    Dim ep As Object
    Set sp = line.GetStartPoint2
    Set ep = line.GetEndPoint2
    SketchLineJson = "{""type"":""line"",""p1"":" & SketchPointJson(sp) & ",""p2"":" & SketchPointJson(ep) & "}"
End Function

Private Function SketchArcJson(ByVal arc As Object) As String
    Dim sp As Object
    Dim ep As Object
    Dim cp As Object
    Set sp = arc.GetStartPoint2
    Set ep = arc.GetEndPoint2
    Set cp = arc.GetCenterPoint2

    Dim mid(2) As Double
    mid(0) = (sp.X + ep.X) / 2#
    mid(1) = (sp.Y + ep.Y) / 2#
    mid(2) = (sp.Z + ep.Z) / 2#

    SketchArcJson = "{""type"":""arc"",""p1"":" & SketchPointJson(sp) & _
        ",""p2"":[" & FormatNumberInvariant(Mm(mid(0))) & "," & FormatNumberInvariant(Mm(mid(1))) & "," & FormatNumberInvariant(Mm(mid(2))) & "]" & _
        ",""p3"":" & SketchPointJson(ep) & _
        ",""center"":" & SketchPointJson(cp) & _
        ",""normal"":[0,0,1]" & _
        ",""radiusMm"":" & FormatNumberInvariant(Mm(arc.GetRadius)) & "}"
End Function

Private Function SketchPointJson(ByVal point As Object) As String
    SketchPointJson = "[" & FormatNumberInvariant(Mm(point.X)) & "," & _
                            FormatNumberInvariant(Mm(point.Y)) & "," & _
                            FormatNumberInvariant(Mm(point.Z)) & "]"
End Function
```

- [ ] **Step 4: Manual macro verification**

In SolidWorks 2025:

1. Create a part with one 3D sketch named `TubeCenterline`.
2. Add one line segment.
3. Add custom properties `OuterDiameterMm=38.1`, `WallThicknessMm=2.0`.
4. Run macro.
5. Inspect `tube_metadata.json`.

Expected:

- `centerline` contains one `line` segment.
- Points are in millimeters.
- `tube_trimmed.step` exists.

- [ ] **Step 5: Manual arc verification**

In SolidWorks 2025:

1. Add a payload with a line + arc centerline.
2. Run macro.
3. Import payload in TubeCAD after Task 4 is implemented.

Expected:

- TubeCAD accepts payload.
- If arc normal/midpoint is wrong, record the exact sample and fix macro arc extraction before proceeding.

- [ ] **Step 6: Commit**

```powershell
git add tools/solidworks/TubeCADExportPayload.bas docs/solidworks-tube-payload/payload-schema.md
git commit -m "tools: export SolidWorks tube centerline payload"
```

---

## Task 8: End-to-End Verification

**Files:**
- Create: `docs/solidworks-tube-payload/verification.md`
- Modify: `docs/solidworks-tube-payload/README.md`

- [ ] **Step 1: Create verification doc**

Create `docs/solidworks-tube-payload/verification.md`:

```markdown
# SolidWorks Tube Payload Verification

## Automated

- `cmake --build build --config Release --target test_solidworks_tube_payload`: PASS/FAIL
- `ctest --test-dir build -C Release -R SolidWorksTubePayloadTest --output-on-failure`: PASS/FAIL
- `cmake --build build --config Release --target test_straight_notched_export`: PASS/FAIL
- `ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure`: PASS/FAIL
- `cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal`: PASS/FAIL
- `ctest --test-dir build -C Release --output-on-failure`: PASS/FAIL

## Manual SolidWorks 2025

- Macro exports `tube_trimmed.step`: PASS/FAIL
- Macro exports valid `tube_metadata.json`: PASS/FAIL
- TubeCAD imports payload folder: PASS/FAIL
- Bent source appears translucent gray: PASS/FAIL
- Straight result appears offset in blue: PASS/FAIL
- `*_straight.step` exists: PASS/FAIL
- `*_straight.json` has `bendCompensationMode=geometricOnly`: PASS/FAIL

## Notes

- Record payload folder path.
- Record SolidWorks part name.
- Record warnings from TubeCAD.
- Record whether notch/coping visually maps correctly.
```

- [ ] **Step 2: Run automated tests**

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_solidworks_tube_payload -- /m:1 /v:minimal
ctest --test-dir build -C Release -R SolidWorksTubePayloadTest --output-on-failure
cmake --build build --config Release --target test_straight_notched_export -- /m:1 /v:minimal
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal
ctest --test-dir build -C Release --output-on-failure
```

Expected: PASS.

- [ ] **Step 3: Run manual SolidWorks test**

1. Open SolidWorks 2025.
2. Open a single-tube part.
3. Confirm `TubeCenterline` sketch exists.
4. Confirm required custom properties exist.
5. Run `TubeCADExportPayload.bas`.
6. Import payload in TubeCAD.
7. Generate and inspect straight result.

Expected: PASS or documented warning/failure.

- [ ] **Step 4: Update README with current status**

Add to `docs/solidworks-tube-payload/README.md`:

```markdown
## Current Status

- Macro: NOT STARTED before Task 6, then update to PASS/FAIL after SolidWorks 2025 smoke test.
- TubeCAD importer: NOT STARTED before Task 4, then update to PASS/FAIL after payload import test.
- Preview: NOT STARTED before Task 5, then update to PASS/FAIL after visual bent-vs-straight check.
- Known limitations: one tube body per payload, manual SolidWorks conventions, no full add-in yet.
```

Replace the status text with actual results.

- [ ] **Step 5: Commit**

```powershell
git add docs/solidworks-tube-payload/README.md docs/solidworks-tube-payload/verification.md
git commit -m "docs: verify SolidWorks tube payload workflow"
```

---

## Known Risks

- The macro arc midpoint/normal extraction may need refinement after testing with real SolidWorks 3D sketch arcs.
- STEP export of a selected body in a multi-body part is deferred; MVP assumes one tube body per part.
- TubeCAD Debug CTest remains unreliable with the current MSVC Debug CRT plus conda release runtime stack; use Release verification unless the runtime stack is changed.
- Visual preview uses the existing single VTK view; split view is deferred.

## Self-Review

- Spec coverage: macro export, schema, TubeCAD import, converter, preview, verification, and add-in deferral are covered.
- Placeholder scan: no implementation step uses a vague placeholder; Task 6 explicitly creates a macro shell and Task 7 implements sketch extraction.
- Type consistency: payload reader/converter names and namespaces match across tasks.
