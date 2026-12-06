# STEP-Only B-Rep Tube Unfolder Prototype Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. For this project, use **Inline Execution** unless the user explicitly re-approves subagents.

**Goal:** Build a prototype that imports a standard STEP tube directly, detects the tube OD B-Rep faces, extracts OD trim loops, maps those loops to material coordinates, and rebuilds a straight analytic STEP without using SolidWorks `tube_metadata.json`.

**Architecture:** Add a new STEP-only pipeline beside the existing SolidWorks payload pipeline. The first prototype targets one round tube body whose STEP contains analytic cylindrical OD faces; it produces diagnostics even when full unfolding is not possible. Existing CAM-safe straight-cylinder rebuild and UV/seam infrastructure are reused after the STEP-only extractor produces `OuterSurfaceLaserPathStats`.

**Tech Stack:** C++17, Qt Core JSON/file utilities, OpenCascade/OCCT `STEPControl_Reader`, `TopoDS`, `TopExp_Explorer`, `BRepAdaptor_Surface`, `BRep_Tool`, `BRepTools`, existing `OuterSurfaceCamSafeCylinderBuilder`, existing Release build/test workflow.

---

## Current Context

Reference method doc:

- `docs/solidworks-tube-payload/step-only-brep-tube-unfolding-method.md`

Existing reusable code:

- `src/core/import/solidworks/SolidWorksTubePayloadReader.cpp` has a working STEP import helper.
- `src/core/export/OuterSurfaceCamSafeCylinderBuilder.*` can rebuild analytic straight cylindrical STEP from material-space trim paths.
- `src/core/export/StraightTubeStepWriter.*` can write STEP.
- `src/core/export/OuterSurfaceCutTopology.*` and `OuterSurfaceLaserPathBuilder.*` define the material-path topology types used by reports and CAM-safe builder.

Prototype scope:

- One STEP file input.
- Round tube with analytic cylindrical OD faces.
- Straight tube or locally straight OD cylindrical face extraction first.
- Bent/toroidal centerline and BSpline surface fitting are diagnostics only in this plan, not full production.
- No SolidWorks metadata is read.

---

## Files And Responsibilities

### New STEP-Only Module

- Create: `src/core/import/step/StepBRepImporter.h`
  - Generic STEP importer returning `TopoDS_Shape` plus diagnostics.
- Create: `src/core/import/step/StepBRepImporter.cpp`
  - Wrap `STEPControl_Reader`; validate result shape; count faces/edges/surface types.
- Create: `src/core/import/step/StepTubeBRepAnalyzer.h`
  - Public DTOs for tube face diagnostics, OD face candidates, extracted trim loops, and prototype result.
- Create: `src/core/import/step/StepTubeBRepAnalyzer.cpp`
  - Recognize cylindrical OD face candidates; extract face wires/pcurves; classify outer vs inner wires; produce material-space trim paths for straight cylindrical faces.
- Create: `src/core/import/step/StepOnlyTubeUnfolder.h`
  - Orchestrator API from STEP path to straight STEP/report output.
- Create: `src/core/import/step/StepOnlyTubeUnfolder.cpp`
  - Use importer + analyzer + `OuterSurfaceCamSafeCylinderBuilder` + `StraightTubeStepWriter`.

### Tests

- Create: `tests/Unit/test_step_only_tube_unfolder.cpp`
  - Synthetic OCCT STEP fixtures for straight tube, closed side hole, and unsupported/failure diagnostics.
- Modify: `tests/CMakeLists.txt`
  - Add `test_step_only_tube_unfolder` target and link OCCT/Qt.

### Build

- Modify: `CMakeLists.txt`
  - Add new source/header files to the app build.
  - Add them to any worker target source list if `tubecad_worker` should expose this path in a later task.

### Docs / Status

- Modify: `docs/PROJECT_STATUS.md`
  - Mark plan path and current task.
- Optional after implementation: create `docs/solidworks-tube-payload/step-only-prototype-results.md`
  - Summarize fixture results and limitations.

---

## Public Types To Add

Use these names consistently across tasks.

```cpp
namespace TubeCAD::Import {

struct StepImportReport {
    bool success = false;
    QString errorMessage;
    QString stepPath;
    int rootCount = 0;
    int transferredRootCount = 0;
    int solidCount = 0;
    int shellCount = 0;
    int faceCount = 0;
    int edgeCount = 0;
    int cylindricalFaceCount = 0;
    int toroidalFaceCount = 0;
    int planeFaceCount = 0;
    int bsplineFaceCount = 0;
    bool shapeValid = false;
    QStringList warnings;
    QJsonObject toJson() const;
};

struct StepImportResult {
    TopoDS_Shape shape;
    StepImportReport report;
};

struct StepTubeFaceCandidate {
    int faceIndex = -1;
    QString surfaceType;
    double radiusMm = 0.0;
    double areaApproxMm2 = 0.0;
    int wireCount = 0;
    int innerWireCount = 0;
    bool selectedOd = false;
    QString rejectionReason;
};

struct StepTrimLoopPath {
    QString id;
    int sourceFaceIndex = -1;
    int sourceWireIndex = -1;
    bool closed = false;
    std::vector<TubeCAD::Export::MaterialPoint> materialPoints;
    QStringList warnings;
};

struct StepTubeAnalysisReport {
    bool success = false;
    QString errorMessage;
    double outerRadiusMm = 0.0;
    double developedLengthMm = 0.0;
    int odFaceCount = 0;
    int trimLoopCount = 0;
    QStringList warnings;
    std::vector<StepTubeFaceCandidate> faceCandidates;
    std::vector<StepTrimLoopPath> trimLoops;
    QJsonObject toJson() const;
};

struct StepOnlyUnfoldOptions {
    bool writeStep = true;
    bool writeReport = true;
    int sampleCountPerEdge = 24;
};

struct StepOnlyUnfoldResult {
    bool success = false;
    QString errorMessage;
    QString outputStepPath;
    QString outputReportPath;
    StepImportReport importReport;
    StepTubeAnalysisReport analysisReport;
    QStringList warnings;
    QJsonObject toJson() const;
};

}
```

---

## Task 1: Add STEP Importer With Diagnostics

**Files:**
- Create: `src/core/import/step/StepBRepImporter.h`
- Create: `src/core/import/step/StepBRepImporter.cpp`
- Modify: `tests/CMakeLists.txt`
- Create: `tests/Unit/test_step_only_tube_unfolder.cpp`

- [ ] **Step 1: Write failing importer test**

Create `tests/Unit/test_step_only_tube_unfolder.cpp`:

```cpp
#include <core/import/step/StepBRepImporter.h>

#include <BRepPrimAPI_MakeCylinder.hxx>
#include <STEPControl_Writer.hxx>
#include <STEPControl_StepModelType.hxx>

#include <QDir>
#include <QTemporaryDir>

#include <cassert>
#include <iostream>

namespace {

QString writeCylinderStep(QTemporaryDir& dir) {
    const QString path = dir.filePath(QStringLiteral("straight_cylinder.step"));
    const TopoDS_Shape shape = BRepPrimAPI_MakeCylinder(19.05, 120.0).Shape();
    STEPControl_Writer writer;
    assert(writer.Transfer(shape, STEPControl_AsIs) == IFSelect_RetDone);
    assert(writer.Write(path.toUtf8().constData()) == IFSelect_RetDone);
    return path;
}

void testStepImporterReadsCylinderBRep() {
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString stepPath = writeCylinderStep(dir);

    TubeCAD::Import::StepBRepImporter importer;
    const TubeCAD::Import::StepImportResult result = importer.importFile(stepPath);

    assert(result.report.success);
    assert(result.report.errorMessage.isEmpty());
    assert(!result.shape.IsNull());
    assert(result.report.faceCount >= 3);
    assert(result.report.edgeCount > 0);
    assert(result.report.cylindricalFaceCount >= 1);
    assert(result.report.shapeValid);
}

void testStepImporterReportsMissingFile() {
    TubeCAD::Import::StepBRepImporter importer;
    const TubeCAD::Import::StepImportResult result = importer.importFile(QStringLiteral("missing_file.step"));

    assert(!result.report.success);
    assert(result.shape.IsNull());
    assert(result.report.errorMessage.contains(QStringLiteral("does not exist")));
}

}

int main() {
    testStepImporterReadsCylinderBRep();
    testStepImporterReportsMissingFile();
    std::cout << "test_step_only_tube_unfolder passed\n";
    return 0;
}
```

- [ ] **Step 2: Add test target and verify it fails to compile**

Modify `tests/CMakeLists.txt`:

```cmake
add_executable(test_step_only_tube_unfolder
    Unit/test_step_only_tube_unfolder.cpp
    ../src/core/import/step/StepBRepImporter.cpp
)
target_include_directories(test_step_only_tube_unfolder PRIVATE ${CMAKE_SOURCE_DIR}/src ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(test_step_only_tube_unfolder PRIVATE Qt6::Core TKernel TKMath TKG2d TKG3d TKBRep TKTopAlgo TKPrim TKShHealing TKXSBase TKDE TKDESTEP)
set_target_properties(test_step_only_tube_unfolder PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME StepOnlyTubeUnfolderTest COMMAND test_step_only_tube_unfolder)
```

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;C:/OpenCASCADE/occt-vc144-64/win64/vc14/bin;' + $env:PATH
cmake --build build --config Release --target test_step_only_tube_unfolder -- /m:1 /v:minimal
```

Expected: compile fails because `StepBRepImporter.h` does not exist.

- [ ] **Step 3: Add importer header**

Create `src/core/import/step/StepBRepImporter.h`:

```cpp
#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <TopoDS_Shape.hxx>

namespace TubeCAD::Import {

struct StepImportReport {
    bool success = false;
    QString errorMessage;
    QString stepPath;
    int rootCount = 0;
    int transferredRootCount = 0;
    int solidCount = 0;
    int shellCount = 0;
    int faceCount = 0;
    int edgeCount = 0;
    int cylindricalFaceCount = 0;
    int toroidalFaceCount = 0;
    int planeFaceCount = 0;
    int bsplineFaceCount = 0;
    bool shapeValid = false;
    QStringList warnings;
    QJsonObject toJson() const;
};

struct StepImportResult {
    TopoDS_Shape shape;
    StepImportReport report;
};

class StepBRepImporter {
public:
    StepImportResult importFile(const QString& stepPath) const;
};

} // namespace TubeCAD::Import
```

- [ ] **Step 4: Implement importer**

Create `src/core/import/step/StepBRepImporter.cpp`:

```cpp
#include "StepBRepImporter.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <STEPControl_Reader.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <QFileInfo>
#include <QJsonArray>

namespace TubeCAD::Import {
namespace {

QString surfaceTypeName(GeomAbs_SurfaceType type) {
    switch (type) {
        case GeomAbs_Plane: return QStringLiteral("plane");
        case GeomAbs_Cylinder: return QStringLiteral("cylinder");
        case GeomAbs_Cone: return QStringLiteral("cone");
        case GeomAbs_Sphere: return QStringLiteral("sphere");
        case GeomAbs_Torus: return QStringLiteral("torus");
        case GeomAbs_BezierSurface: return QStringLiteral("bezier");
        case GeomAbs_BSplineSurface: return QStringLiteral("bspline");
        case GeomAbs_SurfaceOfRevolution: return QStringLiteral("surfaceOfRevolution");
        case GeomAbs_SurfaceOfExtrusion: return QStringLiteral("surfaceOfExtrusion");
        case GeomAbs_OffsetSurface: return QStringLiteral("offset");
        case GeomAbs_OtherSurface: return QStringLiteral("other");
    }
    return QStringLiteral("other");
}

void countTopologyAndSurfaces(const TopoDS_Shape& shape, StepImportReport& report) {
    for (TopExp_Explorer ex(shape, TopAbs_SOLID); ex.More(); ex.Next()) {
        ++report.solidCount;
    }
    for (TopExp_Explorer ex(shape, TopAbs_SHELL); ex.More(); ex.Next()) {
        ++report.shellCount;
    }
    for (TopExp_Explorer ex(shape, TopAbs_EDGE); ex.More(); ex.Next()) {
        ++report.edgeCount;
    }
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        ++report.faceCount;
        const TopoDS_Face face = TopoDS::Face(ex.Current());
        BRepAdaptor_Surface adaptor(face);
        switch (adaptor.GetType()) {
            case GeomAbs_Cylinder:
                ++report.cylindricalFaceCount;
                break;
            case GeomAbs_Torus:
                ++report.toroidalFaceCount;
                break;
            case GeomAbs_Plane:
                ++report.planeFaceCount;
                break;
            case GeomAbs_BSplineSurface:
                ++report.bsplineFaceCount;
                break;
            default:
                break;
        }
    }
}

QJsonArray stringListToJson(const QStringList& values) {
    QJsonArray array;
    for (const QString& value : values) {
        array.append(value);
    }
    return array;
}

} // namespace

QJsonObject StepImportReport::toJson() const {
    QJsonObject object;
    object.insert(QStringLiteral("success"), success);
    object.insert(QStringLiteral("errorMessage"), errorMessage);
    object.insert(QStringLiteral("stepPath"), stepPath);
    object.insert(QStringLiteral("rootCount"), rootCount);
    object.insert(QStringLiteral("transferredRootCount"), transferredRootCount);
    object.insert(QStringLiteral("solidCount"), solidCount);
    object.insert(QStringLiteral("shellCount"), shellCount);
    object.insert(QStringLiteral("faceCount"), faceCount);
    object.insert(QStringLiteral("edgeCount"), edgeCount);
    object.insert(QStringLiteral("cylindricalFaceCount"), cylindricalFaceCount);
    object.insert(QStringLiteral("toroidalFaceCount"), toroidalFaceCount);
    object.insert(QStringLiteral("planeFaceCount"), planeFaceCount);
    object.insert(QStringLiteral("bsplineFaceCount"), bsplineFaceCount);
    object.insert(QStringLiteral("shapeValid"), shapeValid);
    object.insert(QStringLiteral("warnings"), stringListToJson(warnings));
    return object;
}

StepImportResult StepBRepImporter::importFile(const QString& stepPath) const {
    StepImportResult result;
    result.report.stepPath = stepPath;

    const QFileInfo info(stepPath);
    if (!info.exists() || !info.isFile()) {
        result.report.errorMessage = QStringLiteral("STEP file does not exist: %1").arg(stepPath);
        return result;
    }

    STEPControl_Reader reader;
    const IFSelect_ReturnStatus status = reader.ReadFile(stepPath.toUtf8().constData());
    if (status != IFSelect_RetDone) {
        result.report.errorMessage = QStringLiteral("Failed to read STEP file: %1").arg(stepPath);
        return result;
    }

    result.report.rootCount = reader.NbRootsForTransfer();
    result.report.transferredRootCount = reader.TransferRoots();
    result.shape = reader.OneShape();
    if (result.shape.IsNull()) {
        result.report.errorMessage = QStringLiteral("STEP transfer produced an empty shape: %1").arg(stepPath);
        return result;
    }

    countTopologyAndSurfaces(result.shape, result.report);
    result.report.shapeValid = BRepCheck_Analyzer(result.shape).IsValid();
    if (!result.report.shapeValid) {
        result.report.warnings << QStringLiteral("Imported STEP shape is not BRepCheck-valid.");
    }
    if (result.report.cylindricalFaceCount == 0 && result.report.toroidalFaceCount == 0) {
        result.report.warnings << QStringLiteral("No analytic cylindrical or toroidal faces detected.");
    }

    result.report.success = true;
    return result;
}

} // namespace TubeCAD::Import
```

- [ ] **Step 5: Build and run importer test**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;C:/OpenCASCADE/occt-vc144-64/win64/vc14/bin;' + $env:PATH
cmake --build build --config Release --target test_step_only_tube_unfolder -- /m:1 /v:minimal
.\build\bin\Release\test_step_only_tube_unfolder.exe
```

Expected: test prints `test_step_only_tube_unfolder passed`.

---

## Task 2: Add Straight Cylindrical OD Face Analyzer

**Files:**
- Create: `src/core/import/step/StepTubeBRepAnalyzer.h`
- Create: `src/core/import/step/StepTubeBRepAnalyzer.cpp`
- Modify: `tests/Unit/test_step_only_tube_unfolder.cpp`
- Modify: `tests/CMakeLists.txt`

- [ ] **Step 1: Add failing analyzer test for OD cylinder**

Append to `tests/Unit/test_step_only_tube_unfolder.cpp`:

```cpp
#include <core/import/step/StepTubeBRepAnalyzer.h>
```

Add this test:

```cpp
void testAnalyzerFindsStraightCylinderOdFace() {
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString stepPath = writeCylinderStep(dir);

    TubeCAD::Import::StepBRepImporter importer;
    const TubeCAD::Import::StepImportResult imported = importer.importFile(stepPath);
    assert(imported.report.success);

    TubeCAD::Import::StepTubeBRepAnalyzer analyzer;
    const TubeCAD::Import::StepTubeAnalysisReport report = analyzer.analyze(imported.shape);

    assert(report.success);
    assert(report.outerRadiusMm > 19.0 && report.outerRadiusMm < 19.1);
    assert(report.developedLengthMm > 119.0 && report.developedLengthMm < 121.0);
    assert(report.odFaceCount >= 1);
    assert(!report.faceCandidates.empty());
}
```

Call it from `main()`:

```cpp
testAnalyzerFindsStraightCylinderOdFace();
```

- [ ] **Step 2: Add analyzer to test target and verify compile fails**

Modify `tests/CMakeLists.txt` target:

```cmake
add_executable(test_step_only_tube_unfolder
    Unit/test_step_only_tube_unfolder.cpp
    ../src/core/import/step/StepBRepImporter.cpp
    ../src/core/import/step/StepTubeBRepAnalyzer.cpp
)
```

Run build. Expected: compile fails because analyzer files do not exist.

- [ ] **Step 3: Add analyzer header**

Create `src/core/import/step/StepTubeBRepAnalyzer.h`:

```cpp
#pragma once

#include <core/export/StraightExportTypes.h>

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Import {

struct StepTubeFaceCandidate {
    int faceIndex = -1;
    QString surfaceType;
    double radiusMm = 0.0;
    double uMin = 0.0;
    double uMax = 0.0;
    double vMin = 0.0;
    double vMax = 0.0;
    int wireCount = 0;
    int innerWireCount = 0;
    bool selectedOd = false;
    QString rejectionReason;
    QJsonObject toJson() const;
};

struct StepTrimLoopPath {
    QString id;
    int sourceFaceIndex = -1;
    int sourceWireIndex = -1;
    bool closed = false;
    std::vector<TubeCAD::Export::MaterialPoint> materialPoints;
    QStringList warnings;
    QJsonObject toJson() const;
};

struct StepTubeAnalysisReport {
    bool success = false;
    QString errorMessage;
    double outerRadiusMm = 0.0;
    double developedLengthMm = 0.0;
    int odFaceCount = 0;
    int trimLoopCount = 0;
    QStringList warnings;
    std::vector<StepTubeFaceCandidate> faceCandidates;
    std::vector<StepTrimLoopPath> trimLoops;
    QJsonObject toJson() const;
};

class StepTubeBRepAnalyzer {
public:
    StepTubeAnalysisReport analyze(const TopoDS_Shape& shape) const;
};

} // namespace TubeCAD::Import
```

- [ ] **Step 4: Implement straight cylinder detection**

Create `src/core/import/step/StepTubeBRepAnalyzer.cpp`:

```cpp
#include "StepTubeBRepAnalyzer.h"

#include <BRepAdaptor_Surface.hxx>
#include <BRepTools.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>

#include <QJsonArray>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Import {
namespace {

constexpr double kTwoPi = 6.28318530717958647692;

QJsonArray stringListToJson(const QStringList& values) {
    QJsonArray array;
    for (const QString& value : values) {
        array.append(value);
    }
    return array;
}

int countWires(const TopoDS_Face& face) {
    int count = 0;
    for (TopExp_Explorer ex(face, TopAbs_WIRE); ex.More(); ex.Next()) {
        ++count;
    }
    return count;
}

QString surfaceTypeName(GeomAbs_SurfaceType type) {
    switch (type) {
        case GeomAbs_Cylinder: return QStringLiteral("cylinder");
        case GeomAbs_Torus: return QStringLiteral("torus");
        case GeomAbs_Plane: return QStringLiteral("plane");
        case GeomAbs_BSplineSurface: return QStringLiteral("bspline");
        case GeomAbs_SurfaceOfRevolution: return QStringLiteral("surfaceOfRevolution");
        default: return QStringLiteral("other");
    }
}

} // namespace

QJsonObject StepTubeFaceCandidate::toJson() const {
    QJsonObject object;
    object.insert(QStringLiteral("faceIndex"), faceIndex);
    object.insert(QStringLiteral("surfaceType"), surfaceType);
    object.insert(QStringLiteral("radiusMm"), radiusMm);
    object.insert(QStringLiteral("uMin"), uMin);
    object.insert(QStringLiteral("uMax"), uMax);
    object.insert(QStringLiteral("vMin"), vMin);
    object.insert(QStringLiteral("vMax"), vMax);
    object.insert(QStringLiteral("wireCount"), wireCount);
    object.insert(QStringLiteral("innerWireCount"), innerWireCount);
    object.insert(QStringLiteral("selectedOd"), selectedOd);
    object.insert(QStringLiteral("rejectionReason"), rejectionReason);
    return object;
}

QJsonObject StepTrimLoopPath::toJson() const {
    QJsonObject object;
    object.insert(QStringLiteral("id"), id);
    object.insert(QStringLiteral("sourceFaceIndex"), sourceFaceIndex);
    object.insert(QStringLiteral("sourceWireIndex"), sourceWireIndex);
    object.insert(QStringLiteral("closed"), closed);
    object.insert(QStringLiteral("pointCount"), static_cast<int>(materialPoints.size()));
    object.insert(QStringLiteral("warnings"), stringListToJson(warnings));
    return object;
}

QJsonObject StepTubeAnalysisReport::toJson() const {
    QJsonObject faces;
    QJsonArray faceArray;
    for (const StepTubeFaceCandidate& candidate : faceCandidates) {
        faceArray.append(candidate.toJson());
    }
    QJsonArray trimArray;
    for (const StepTrimLoopPath& loop : trimLoops) {
        trimArray.append(loop.toJson());
    }

    QJsonObject object;
    object.insert(QStringLiteral("success"), success);
    object.insert(QStringLiteral("errorMessage"), errorMessage);
    object.insert(QStringLiteral("outerRadiusMm"), outerRadiusMm);
    object.insert(QStringLiteral("developedLengthMm"), developedLengthMm);
    object.insert(QStringLiteral("odFaceCount"), odFaceCount);
    object.insert(QStringLiteral("trimLoopCount"), trimLoopCount);
    object.insert(QStringLiteral("warnings"), stringListToJson(warnings));
    object.insert(QStringLiteral("faceCandidates"), faceArray);
    object.insert(QStringLiteral("trimLoops"), trimArray);
    return object;
}

StepTubeAnalysisReport StepTubeBRepAnalyzer::analyze(const TopoDS_Shape& shape) const {
    StepTubeAnalysisReport report;
    if (shape.IsNull()) {
        report.errorMessage = QStringLiteral("Cannot analyze an empty STEP shape.");
        return report;
    }

    int faceIndex = 0;
    double bestRadius = 0.0;
    double bestLength = 0.0;
    int bestIndex = -1;

    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next(), ++faceIndex) {
        const TopoDS_Face face = TopoDS::Face(ex.Current());
        BRepAdaptor_Surface adaptor(face);

        StepTubeFaceCandidate candidate;
        candidate.faceIndex = faceIndex;
        candidate.surfaceType = surfaceTypeName(adaptor.GetType());
        candidate.wireCount = countWires(face);
        candidate.innerWireCount = std::max(0, candidate.wireCount - 1);
        BRepTools::UVBounds(face, candidate.uMin, candidate.uMax, candidate.vMin, candidate.vMax);

        if (adaptor.GetType() != GeomAbs_Cylinder) {
            candidate.rejectionReason = QStringLiteral("not-cylinder");
            report.faceCandidates.push_back(candidate);
            continue;
        }

        candidate.radiusMm = adaptor.Cylinder().Radius();
        const double uSpan = std::abs(candidate.uMax - candidate.uMin);
        const double vSpan = std::abs(candidate.vMax - candidate.vMin);
        if (uSpan < kTwoPi * 0.25 || vSpan <= 1.0e-6) {
            candidate.rejectionReason = QStringLiteral("insufficient-cylinder-domain");
            report.faceCandidates.push_back(candidate);
            continue;
        }

        candidate.selectedOd = true;
        report.faceCandidates.push_back(candidate);
        ++report.odFaceCount;

        if (candidate.radiusMm > bestRadius) {
            bestRadius = candidate.radiusMm;
            bestLength = vSpan;
            bestIndex = candidate.faceIndex;
        }
    }

    if (bestIndex < 0) {
        report.errorMessage = QStringLiteral("No analytic cylindrical OD face candidate found.");
        return report;
    }

    report.outerRadiusMm = bestRadius;
    report.developedLengthMm = bestLength;
    report.success = true;
    return report;
}

} // namespace TubeCAD::Import
```

- [ ] **Step 5: Build and run analyzer test**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;C:/OpenCASCADE/occt-vc144-64/win64/vc14/bin;' + $env:PATH
cmake --build build --config Release --target test_step_only_tube_unfolder -- /m:1 /v:minimal
.\build\bin\Release\test_step_only_tube_unfolder.exe
```

Expected: tests pass.

---

## Task 3: Extract Inner Trim Wires From Cylindrical OD Faces

**Files:**
- Modify: `src/core/import/step/StepTubeBRepAnalyzer.cpp`
- Modify: `tests/Unit/test_step_only_tube_unfolder.cpp`

- [ ] **Step 1: Add fixture that creates a cylinder face with one side-hole pcurve**

Append helper code to `tests/Unit/test_step_only_tube_unfolder.cpp`:

```cpp
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <GCE2d_MakeSegment.hxx>
#include <Geom2d_TrimmedCurve.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <gp_Ax3.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt2d.hxx>
```

Add helper:

```cpp
QString writeTrimmedCylinderWithRectHoleStep(QTemporaryDir& dir) {
    const double radius = 19.05;
    const double length = 120.0;
    gp_Ax3 axis(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1), gp_Dir(1, 0, 0));
    Handle(Geom_CylindricalSurface) surface = new Geom_CylindricalSurface(axis, radius);

    BRepBuilderAPI_MakeFace faceMaker(surface, 0.0, 2.0 * M_PI, 0.0, length, Precision::Confusion());

    const std::vector<gp_Pnt2d> hole{
        gp_Pnt2d(0.4, 40.0),
        gp_Pnt2d(1.0, 40.0),
        gp_Pnt2d(1.0, 65.0),
        gp_Pnt2d(0.4, 65.0),
        gp_Pnt2d(0.4, 40.0)
    };
    BRepBuilderAPI_MakeWire wireMaker;
    for (size_t i = 0; i + 1 < hole.size(); ++i) {
        Handle(Geom2d_TrimmedCurve) segment = GCE2d_MakeSegment(hole[i], hole[i + 1]).Value();
        wireMaker.Add(BRepBuilderAPI_MakeEdge(segment, surface).Edge());
    }
    faceMaker.Add(wireMaker.Wire());

    const QString path = dir.filePath(QStringLiteral("trimmed_cylinder_rect_hole.step"));
    STEPControl_Writer writer;
    assert(writer.Transfer(faceMaker.Shape(), STEPControl_AsIs) == IFSelect_RetDone);
    assert(writer.Write(path.toUtf8().constData()) == IFSelect_RetDone);
    return path;
}
```

- [ ] **Step 2: Add failing trim extraction test**

Add:

```cpp
void testAnalyzerExtractsClosedSideHoleTrimLoop() {
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString stepPath = writeTrimmedCylinderWithRectHoleStep(dir);

    TubeCAD::Import::StepBRepImporter importer;
    const TubeCAD::Import::StepImportResult imported = importer.importFile(stepPath);
    assert(imported.report.success);

    TubeCAD::Import::StepTubeBRepAnalyzer analyzer;
    const TubeCAD::Import::StepTubeAnalysisReport report = analyzer.analyze(imported.shape);

    assert(report.success);
    assert(report.trimLoopCount == 1);
    assert(report.trimLoops.size() == 1);
    assert(report.trimLoops.front().closed);
    assert(report.trimLoops.front().materialPoints.size() >= 4);
    assert(report.trimLoops.front().materialPoints.front().sMm >= 39.0);
    assert(report.trimLoops.front().materialPoints.front().sMm <= 66.0);
}
```

Call from `main()`:

```cpp
testAnalyzerExtractsClosedSideHoleTrimLoop();
```

Run test. Expected: fails because trim extraction is not implemented.

- [ ] **Step 3: Implement wire-to-material-loop extraction**

Modify `src/core/import/step/StepTubeBRepAnalyzer.cpp`.

Add includes:

```cpp
#include <BRep_Tool.hxx>
#include <Geom2d_Curve.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Wire.hxx>
```

Add helper functions in anonymous namespace:

```cpp
std::vector<gp_Pnt2d> sampleWirePcurves(const TopoDS_Wire& wire,
                                        const TopoDS_Face& face,
                                        int samplesPerEdge,
                                        QStringList& warnings) {
    std::vector<gp_Pnt2d> points;
    for (TopExp_Explorer edgeEx(wire, TopAbs_EDGE); edgeEx.More(); edgeEx.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(edgeEx.Current());
        Standard_Real first = 0.0;
        Standard_Real last = 0.0;
        Handle(Geom2d_Curve) curve = BRep_Tool::CurveOnSurface(edge, face, first, last);
        if (curve.IsNull()) {
            warnings << QStringLiteral("Edge is missing pcurve on cylindrical face.");
            continue;
        }
        const int count = std::max(2, samplesPerEdge);
        for (int i = 0; i < count; ++i) {
            if (!points.empty() && i == 0) {
                continue;
            }
            const double t = first + (last - first) * static_cast<double>(i) / static_cast<double>(count - 1);
            points.push_back(curve->Value(t));
        }
    }
    if (points.size() >= 2 && points.front().Distance(points.back()) > 1.0e-6) {
        points.push_back(points.front());
    }
    return points;
}

bool sameUvPoint(const gp_Pnt2d& a, const gp_Pnt2d& b) {
    return a.Distance(b) <= 1.0e-6;
}

bool isOuterDomainWire(const std::vector<gp_Pnt2d>& uv,
                       double uMin,
                       double uMax,
                       double vMin,
                       double vMax) {
    if (uv.size() < 4) {
        return false;
    }
    int boundaryHits = 0;
    for (const gp_Pnt2d& p : uv) {
        if (std::abs(p.X() - uMin) <= 1.0e-5 ||
            std::abs(p.X() - uMax) <= 1.0e-5 ||
            std::abs(p.Y() - vMin) <= 1.0e-5 ||
            std::abs(p.Y() - vMax) <= 1.0e-5) {
            ++boundaryHits;
        }
    }
    return boundaryHits >= 4;
}

StepTrimLoopPath makeTrimLoopPath(const QString& id,
                                  int faceIndex,
                                  int wireIndex,
                                  const std::vector<gp_Pnt2d>& uv,
                                  double radiusMm,
                                  double developedLengthMm) {
    StepTrimLoopPath path;
    path.id = id;
    path.sourceFaceIndex = faceIndex;
    path.sourceWireIndex = wireIndex;
    path.closed = uv.size() >= 4 && sameUvPoint(uv.front(), uv.back());
    for (const gp_Pnt2d& point : uv) {
        TubeCAD::Export::MaterialPoint material;
        material.thetaRad = point.X();
        material.sMm = std::max(0.0, std::min(developedLengthMm, point.Y()));
        material.radiusMm = radiusMm;
        path.materialPoints.push_back(material);
    }
    return path;
}
```

Inside `StepTubeBRepAnalyzer::analyze`, when a cylindrical face is selected, loop over wires:

```cpp
int wireIndex = 0;
for (TopExp_Explorer wireEx(face, TopAbs_WIRE); wireEx.More(); wireEx.Next(), ++wireIndex) {
    const TopoDS_Wire wire = TopoDS::Wire(wireEx.Current());
    QStringList wireWarnings;
    const std::vector<gp_Pnt2d> uv = sampleWirePcurves(wire, face, 16, wireWarnings);
    if (uv.size() < 4) {
        continue;
    }
    if (isOuterDomainWire(uv, candidate.uMin, candidate.uMax, candidate.vMin, candidate.vMax)) {
        continue;
    }
    StepTrimLoopPath trim = makeTrimLoopPath(
        QStringLiteral("step_face_%1_wire_%2").arg(faceIndex).arg(wireIndex),
        faceIndex,
        wireIndex,
        uv,
        candidate.radiusMm,
        vSpan);
    trim.warnings = wireWarnings;
    report.trimLoops.push_back(trim);
}
```

After loop:

```cpp
report.trimLoopCount = static_cast<int>(report.trimLoops.size());
```

- [ ] **Step 4: Build and run trim extraction test**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;C:/OpenCASCADE/occt-vc144-64/win64/vc14/bin;' + $env:PATH
cmake --build build --config Release --target test_step_only_tube_unfolder -- /m:1 /v:minimal
.\build\bin\Release\test_step_only_tube_unfolder.exe
```

Expected: test passes and `trimLoopCount == 1`.

---

## Task 4: Rebuild Straight Analytic STEP From Extracted Trim Loops

**Files:**
- Create: `src/core/import/step/StepOnlyTubeUnfolder.h`
- Create: `src/core/import/step/StepOnlyTubeUnfolder.cpp`
- Modify: `tests/Unit/test_step_only_tube_unfolder.cpp`
- Modify: `tests/CMakeLists.txt`

- [ ] **Step 1: Add failing end-to-end test**

Append include:

```cpp
#include <core/import/step/StepOnlyTubeUnfolder.h>
```

Add test:

```cpp
void testStepOnlyUnfolderWritesAnalyticStraightStepWithSideHole() {
    QTemporaryDir dir;
    assert(dir.isValid());
    const QString inputStep = writeTrimmedCylinderWithRectHoleStep(dir);
    const QString outputDir = dir.filePath(QStringLiteral("out"));
    QDir().mkpath(outputDir);

    TubeCAD::Import::StepOnlyTubeUnfolder unfolder;
    TubeCAD::Import::StepOnlyUnfoldOptions options;
    const TubeCAD::Import::StepOnlyUnfoldResult result = unfolder.unfold(inputStep, outputDir, options);

    assert(result.success);
    assert(result.outputStepPath.endsWith(QStringLiteral("straight.step")));
    assert(QFileInfo::exists(result.outputStepPath));
    assert(QFileInfo::exists(result.outputReportPath));
    assert(result.analysisReport.trimLoopCount == 1);
}
```

Call from `main()`:

```cpp
testStepOnlyUnfolderWritesAnalyticStraightStepWithSideHole();
```

- [ ] **Step 2: Add target sources and verify compile fails**

Modify `tests/CMakeLists.txt` target:

```cmake
add_executable(test_step_only_tube_unfolder
    Unit/test_step_only_tube_unfolder.cpp
    ../src/core/import/step/StepBRepImporter.cpp
    ../src/core/import/step/StepTubeBRepAnalyzer.cpp
    ../src/core/import/step/StepOnlyTubeUnfolder.cpp
    ../src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp
    ../src/core/export/StraightTubeStepWriter.cpp
)
```

Run build. Expected: compile fails because `StepOnlyTubeUnfolder` files do not exist.

- [ ] **Step 3: Add unfolder header**

Create `src/core/import/step/StepOnlyTubeUnfolder.h`:

```cpp
#pragma once

#include "StepBRepImporter.h"
#include "StepTubeBRepAnalyzer.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace TubeCAD::Import {

struct StepOnlyUnfoldOptions {
    bool writeStep = true;
    bool writeReport = true;
    int sampleCountPerEdge = 24;
};

struct StepOnlyUnfoldResult {
    bool success = false;
    QString errorMessage;
    QString outputStepPath;
    QString outputReportPath;
    StepImportReport importReport;
    StepTubeAnalysisReport analysisReport;
    QStringList warnings;
    QJsonObject toJson() const;
};

class StepOnlyTubeUnfolder {
public:
    StepOnlyUnfoldResult unfold(const QString& inputStepPath,
                                const QString& outputFolder,
                                const StepOnlyUnfoldOptions& options = {}) const;
};

} // namespace TubeCAD::Import
```

- [ ] **Step 4: Implement straight STEP rebuild orchestration**

Create `src/core/import/step/StepOnlyTubeUnfolder.cpp`:

```cpp
#include "StepOnlyTubeUnfolder.h"

#include <core/export/OuterSurfaceCamSafeCylinderBuilder.h>
#include <core/export/StraightTubeStepWriter.h>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

namespace TubeCAD::Import {
namespace {

QJsonArray stringListToJson(const QStringList& values) {
    QJsonArray array;
    for (const QString& value : values) {
        array.append(value);
    }
    return array;
}

TubeCAD::Export::OuterSurfaceLaserPathStats toLaserPath(const StepTrimLoopPath& trim,
                                                        double developedLengthMm) {
    TubeCAD::Export::OuterSurfaceLaserPathStats path;
    path.id = trim.id;
    path.sourcePointCount = static_cast<int>(trim.materialPoints.size());
    path.sampledPointCount = static_cast<int>(trim.materialPoints.size());
    path.usesOuterSurfaceOnly = true;
    path.isClosed = trim.closed;
    path.developedLengthMm = developedLengthMm;
    path.developedPoints = trim.materialPoints;
    if (!trim.materialPoints.empty()) {
        path.sMinMm = trim.materialPoints.front().sMm;
        path.sMaxMm = trim.materialPoints.front().sMm;
        path.thetaMinRad = trim.materialPoints.front().thetaRad;
        path.thetaMaxRad = trim.materialPoints.front().thetaRad;
        for (const TubeCAD::Export::MaterialPoint& point : trim.materialPoints) {
            path.sMinMm = std::min(path.sMinMm, point.sMm);
            path.sMaxMm = std::max(path.sMaxMm, point.sMm);
            path.thetaMinRad = std::min(path.thetaMinRad, point.thetaRad);
            path.thetaMaxRad = std::max(path.thetaMaxRad, point.thetaRad);
        }
    }
    return path;
}

} // namespace

QJsonObject StepOnlyUnfoldResult::toJson() const {
    QJsonObject object;
    object.insert(QStringLiteral("success"), success);
    object.insert(QStringLiteral("errorMessage"), errorMessage);
    object.insert(QStringLiteral("outputStepPath"), outputStepPath);
    object.insert(QStringLiteral("outputReportPath"), outputReportPath);
    object.insert(QStringLiteral("warnings"), stringListToJson(warnings));
    object.insert(QStringLiteral("import"), importReport.toJson());
    object.insert(QStringLiteral("analysis"), analysisReport.toJson());
    return object;
}

StepOnlyUnfoldResult StepOnlyTubeUnfolder::unfold(const QString& inputStepPath,
                                                  const QString& outputFolder,
                                                  const StepOnlyUnfoldOptions& options) const {
    StepOnlyUnfoldResult result;

    StepBRepImporter importer;
    const StepImportResult imported = importer.importFile(inputStepPath);
    result.importReport = imported.report;
    result.warnings += imported.report.warnings;
    if (!imported.report.success) {
        result.errorMessage = imported.report.errorMessage;
        return result;
    }

    StepTubeBRepAnalyzer analyzer;
    result.analysisReport = analyzer.analyze(imported.shape);
    result.warnings += result.analysisReport.warnings;
    if (!result.analysisReport.success) {
        result.errorMessage = result.analysisReport.errorMessage;
        return result;
    }

    TubeCAD::Export::OuterSurfaceCamSafeCylinderInput camInput;
    camInput.outerRadiusMm = result.analysisReport.outerRadiusMm;
    camInput.developedLengthMm = result.analysisReport.developedLengthMm;
    for (const StepTrimLoopPath& trim : result.analysisReport.trimLoops) {
        if (trim.closed) {
            camInput.sideNotches.push_back(toLaserPath(trim, camInput.developedLengthMm));
        } else {
            result.warnings << QStringLiteral("Open STEP trim loop %1 is reported but not rebuilt in prototype.").arg(trim.id);
        }
    }

    TubeCAD::Export::OuterSurfaceCamSafeCylinderBuilder builder;
    const TubeCAD::Export::OuterSurfaceCamSafeCylinderResult camResult = builder.build(camInput);
    result.warnings += camResult.warnings;
    if (!camResult.camSafe || camResult.shape.IsNull()) {
        result.errorMessage = QStringLiteral("Failed to build analytic straight STEP-only cylinder.");
        return result;
    }

    QDir dir(outputFolder);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        result.errorMessage = QStringLiteral("Failed to create output folder: %1").arg(outputFolder);
        return result;
    }

    if (options.writeStep) {
        result.outputStepPath = dir.filePath(QStringLiteral("straight.step"));
        TubeCAD::Export::StraightTubeStepWriter writer;
        QString writeError;
        if (!writer.writeStep(camResult.shape, {}, result.outputStepPath, writeError)) {
            result.errorMessage = writeError;
            return result;
        }
    }

    if (options.writeReport) {
        result.outputReportPath = dir.filePath(QStringLiteral("step_only_report.json"));
        QFile file(result.outputReportPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            result.errorMessage = QStringLiteral("Failed to write report: %1").arg(result.outputReportPath);
            return result;
        }
        result.success = true;
        file.write(QJsonDocument(result.toJson()).toJson(QJsonDocument::Indented));
        return result;
    }

    result.success = true;
    return result;
}

} // namespace TubeCAD::Import
```

- [ ] **Step 5: Build and run end-to-end test**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;C:/OpenCASCADE/occt-vc144-64/win64/vc14/bin;' + $env:PATH
cmake --build build --config Release --target test_step_only_tube_unfolder -- /m:1 /v:minimal
.\build\bin\Release\test_step_only_tube_unfolder.exe
```

Expected: test passes and writes `straight.step` for the synthetic trimmed cylinder.

---

## Task 5: Add Real Payload STEP Diagnostic Smoke

**Files:**
- Modify: `tests/Unit/test_step_only_tube_unfolder.cpp`
- Optionally no code changes if real file is absent.

- [ ] **Step 1: Add optional real-file smoke test**

Append:

```cpp
void testOptionalRealSolidWorksStepReportsOdFaces() {
    const QString path = QStringLiteral("debug_output/solidworks_addin/20260504_215110/payload/tube_trimmed.step");
    if (!QFileInfo::exists(path)) {
        std::cout << "Skipping optional real STEP smoke; file not found: "
                  << path.toStdString() << "\n";
        return;
    }

    TubeCAD::Import::StepBRepImporter importer;
    const TubeCAD::Import::StepImportResult imported = importer.importFile(path);
    assert(imported.report.success);

    TubeCAD::Import::StepTubeBRepAnalyzer analyzer;
    const TubeCAD::Import::StepTubeAnalysisReport report = analyzer.analyze(imported.shape);

    assert(report.faceCandidates.size() > 0);
    assert(imported.report.faceCount > 0);
    if (!report.success) {
        std::cout << "Real STEP analysis not complete yet: "
                  << report.errorMessage.toStdString() << "\n";
    } else {
        std::cout << "Real STEP OD faces: " << report.odFaceCount
                  << ", trim loops: " << report.trimLoopCount << "\n";
    }
}
```

Call from `main()`:

```cpp
testOptionalRealSolidWorksStepReportsOdFaces();
```

- [ ] **Step 2: Run with and without real file**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;C:/OpenCASCADE/occt-vc144-64/win64/vc14/bin;' + $env:PATH
cmake --build build --config Release --target test_step_only_tube_unfolder -- /m:1 /v:minimal
.\build\bin\Release\test_step_only_tube_unfolder.exe
```

Expected:

- If file exists: test logs OD face/trim loop counts.
- If file does not exist: test prints skip message and still passes.

---

## Task 6: Wire New Sources Into Main Build

**Files:**
- Modify: `CMakeLists.txt`
- Modify: `docs/PROJECT_STATUS.md`

- [ ] **Step 1: Add new source files to app build**

In root `CMakeLists.txt`, add to `SOURCES`:

```cmake
    src/core/import/step/StepBRepImporter.cpp
    src/core/import/step/StepTubeBRepAnalyzer.cpp
    src/core/import/step/StepOnlyTubeUnfolder.cpp
```

Add to `HEADERS`:

```cmake
    src/core/import/step/StepBRepImporter.h
    src/core/import/step/StepTubeBRepAnalyzer.h
    src/core/import/step/StepOnlyTubeUnfolder.h
```

- [ ] **Step 2: Build app and test target**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;C:/OpenCASCADE/occt-vc144-64/win64/vc14/bin;' + $env:PATH
cmake --build build --config Release --target TubeCAD test_step_only_tube_unfolder -- /m:1 /v:minimal
.\build\bin\Release\test_step_only_tube_unfolder.exe
```

Expected: build succeeds and tests pass.

- [ ] **Step 3: Update project status**

Add to `docs/PROJECT_STATUS.md`:

```markdown
- [x] STEP-only B-Rep prototype Task 1-6 - added `StepBRepImporter`, `StepTubeBRepAnalyzer`, and `StepOnlyTubeUnfolder` prototype. Synthetic straight cylinder and trimmed-cylinder-with-side-hole tests pass. The prototype imports STEP without `tube_metadata.json`, detects cylindrical OD faces, extracts inner trim wires via pcurves, and writes an analytic straight STEP for closed side-hole trims.
```

---

## Verification Matrix

Run before claiming this prototype is complete:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;C:/OpenCASCADE/occt-vc144-64/win64/vc14/bin;' + $env:PATH
cmake --build build --config Release --target test_step_only_tube_unfolder TubeCAD -- /m:1 /v:minimal
.\build\bin\Release\test_step_only_tube_unfolder.exe
```

Optional real-file smoke:

```powershell
.\build\bin\Release\test_step_only_tube_unfolder.exe
```

The optional smoke should report real STEP OD/trim counts when `debug_output\solidworks_addin\20260504_215110\payload\tube_trimmed.step` exists.

---

## Known Limitations After This Plan

- Bent/toroidal tube centerline reconstruction is diagnostic-only; full bend support requires the next plan.
- BSpline/NURBS cylinder fitting is not implemented.
- Open slots/end copes from arbitrary STEP wires are not rebuilt yet.
- Multi-body or multi-tube STEP selection is not implemented.
- The prototype does not expose UI or CLI yet; tests and library API are the first deliverable.

---

## Self-Review

- Spec coverage: plan covers STEP import, analytic cylindrical OD detection, trim-loop extraction, material coordinate mapping for straight cylinders, analytic STEP rebuild, diagnostics, and verification.
- Placeholder scan: no placeholder implementation tasks remain; unsupported items are explicitly listed as known limitations.
- Type consistency: public DTO names match across header, implementation, and tests.
