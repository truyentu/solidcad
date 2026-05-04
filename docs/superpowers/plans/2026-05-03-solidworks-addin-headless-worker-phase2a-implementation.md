# SolidWorks Add-in + TubeCAD Headless Worker Phase 2A Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. Do not spawn parallel subagents unless the user explicitly re-approves it; this project has had Codex stability issues with many subagents.

**Goal:** Build Phase 2A of the SolidWorks workflow: a thin SolidWorks Add-in UI that exports the same payload automatically and calls a TubeCAD headless worker executable, without opening the TubeCAD GUI.

**Architecture:** Keep SolidWorks API code isolated in the add-in and keep TubeCAD geometry/export logic isolated in a headless worker. Communication is file-based: `tube_metadata.json`, `tube_trimmed.step`, `straight.step`, and `straight.json`. This preserves the validated macro/payload method while giving the user a toolbar workflow inside SolidWorks.

**Tech Stack:** SolidWorks 2025, C#/.NET Framework SolidWorks COM Add-in for UI and SolidWorks API access, C++17/Qt/OCCT TubeCAD worker executable, JSON payload/result files, Release-only CMake/MSBuild with GLEW workaround.

---

## Roadmap Context

### Phase 1: Macro Payload Exporter - Done

The fast validation path is complete:

- `tools/solidworks/TubeCADExportPayload.bas`
- no manual `TubeNotch_*` rename required
- auto-detect cut/notch features
- export `tube_metadata.json`
- export `tube_trimmed.step`
- TubeCAD imports payload and exports CAM-safe straight STEP

This remains the debug/reference path.

### Phase 2A: SolidWorks Add-in + TubeCAD Headless Worker - This Plan

Build a production-like workflow without embedding TubeCAD into SolidWorks:

```text
SolidWorks Add-in
  -> Detect active part
  -> Export payload folder
  -> Run tubecad_worker.exe
  -> Read worker_result.json / straight.json
  -> Show detected features, warnings, and output paths
```

The add-in is thin. It owns SolidWorks UX and SolidWorks API calls. It does not own OCCT/TubeCAD geometry algorithms.

### Phase 2B: Optional In-Process TubeCADCore DLL - Later

If Phase 2A is stable and deployment needs fewer executables, split TubeCAD core export logic into a DLL and let the add-in call it directly. Do this only after worker workflow is reliable, because DLL dependency conflicts inside SolidWorks are riskier than an external worker.

### Phase 3: STEP-Only Auto Detect - Later

TubeCAD imports a generic STEP and tries to infer centerline/notches without SolidWorks metadata. This is the least dependent on SolidWorks but highest risk because STEP loses feature/sketch intent. Do after add-in workflow proves the geometry algorithm across real parts.

---

## Design Decisions

- Do **not** launch the TubeCAD GUI from SolidWorks. The add-in launches a background worker process only.
- Do **not** embed Qt/VTK/OCCT-heavy TubeCAD UI into the SolidWorks process in Phase 2A.
- Do **not** make the add-in responsible for straightening/notch reconstruction. It only exports payload and displays diagnostics.
- Keep file-based IPC for inspectability and crash isolation.
- Use the existing macro as behavior reference, but port the payload export logic into add-in services so the user does not run macros manually.

---

## Build And Verification Commands

TubeCAD worker/build commands use the existing GLEW workaround:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target tubecad_worker -- /m:1 /v:minimal
ctest --test-dir build -C Release -R SolidWorksTubePayloadTest --output-on-failure
ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure
```

Manual Phase 2A smoke test:

```text
1. Open SolidWorks 2025.
2. Load a bent tube part with cut/extrude notches.
3. Click TubeCAD toolbar button: Export Straight Tube.
4. Select or confirm output folder.
5. Add-in writes tube_metadata.json and tube_trimmed.step.
6. Add-in runs tubecad_worker.exe.
7. Add-in shows result summary.
8. Confirm straight.step and straight.json exist.
9. Confirm straight.json reports camSafeStep=true for the known sample.
```

---

## Files And Responsibilities

### Existing Files To Reuse

- `tools/solidworks/TubeCADExportPayload.bas`
  - Behavior reference for SolidWorks extraction.
- `src/core/import/solidworks/SolidWorksTubePayloadReader.*`
  - Worker reads payload metadata.
- `src/core/import/solidworks/SolidWorksTubePayloadConverter.*`
  - Worker converts payload to TubeCAD project/tube.
- `src/core/export/StraightNotchedTubeExporter.*`
  - Worker exports straight CAM-safe STEP and report.
- `tests/Unit/test_solidworks_tube_payload.cpp`
  - Payload reader/converter regression.
- `tests/Unit/test_straight_notched_export.cpp`
  - Exporter/CAM-safe regression.

### New Files To Create

- `src/cli/tubecad_worker_main.cpp`
  - Headless CLI entry point.
- `src/cli/WorkerResult.h`
  - Worker result schema and serialization helpers.
- `tests/Unit/test_tubecad_worker_cli.cpp`
  - Worker argument/result tests where practical.
- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/TubeCAD.SolidWorksAddin.csproj`
  - C# SolidWorks add-in project.
- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/SwAddin.cs`
  - COM add-in entry point and toolbar registration.
- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/PayloadExportService.cs`
  - C# port of macro payload export behavior.
- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/TubeCadWorkerService.cs`
  - Starts worker process and reads result JSON.
- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Forms/ExportDialog.cs`
  - Small UI showing detected features, output folder, export button, status.
- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Models/*.cs`
  - Typed DTOs for detected notches/results.
- `tools/solidworks-addin/TubeCAD.SolidWorksAddin/README.md`
  - Build/register/run instructions.
- `docs/solidworks-tube-payload/phase2a-addin-worker-method.md`
  - Method reference and workflow.

### Existing Files To Modify

- `CMakeLists.txt`
  - Add `tubecad_worker` target.
- `tests/CMakeLists.txt`
  - Add worker CLI tests if they do not require SolidWorks.
- `docs/PROJECT_STATUS.md`
  - Track Phase 2A progress.

---

## Worker CLI Contract

Command:

```powershell
tubecad_worker.exe `
  --input "E:\path\payload_folder" `
  --output "E:\path\output_folder" `
  --mode solidworks-payload-straight `
  --write-step `
  --write-report
```

Input folder must contain:

```text
tube_metadata.json
tube_trimmed.step
```

Output folder should contain:

```text
straight.step
straight.json
worker_result.json
worker.log
```

`worker_result.json`:

```json
{
  "success": true,
  "errorMessage": "",
  "inputFolder": "E:/...",
  "outputFolder": "E:/...",
  "straightStepPath": "E:/.../straight.step",
  "straightReportPath": "E:/.../straight.json",
  "camSafeStep": true,
  "camSafeFaceCount": 1,
  "camSafeCylindricalSurfaceCount": 1,
  "notchCount": 3,
  "warnings": []
}
```

Exit codes:

```text
0 = success
1 = bad arguments
2 = input payload missing/invalid
3 = conversion failed
4 = straight export failed
5 = unhandled exception
```

---

## Task 1: Worker Result Contract And CLI Argument Parser

**Files:**
- Create: `src/cli/WorkerResult.h`
- Create: `src/cli/tubecad_worker_main.cpp`
- Test: `tests/Unit/test_tubecad_worker_cli.cpp`
- Modify: `tests/CMakeLists.txt`

- [x] **Step 1: Write worker CLI parser tests**

Create `tests/Unit/test_tubecad_worker_cli.cpp`:

```cpp
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <iostream>

#include <cli/WorkerResult.h>

#define EXPECT_TRUE(e) do { if (!(e)) { std::cerr << "FAIL " #e " line " << __LINE__ << std::endl; return 1; } } while (0)
#define EXPECT_EQ(a,b) do { if (!((a)==(b))) { std::cerr << "FAIL EQ line " << __LINE__ << std::endl; return 1; } } while (0)

static int testWorkerResultSerializesCoreFields() {
    TubeCAD::Cli::WorkerResult result;
    result.success = true;
    result.inputFolder = QStringLiteral("E:/payload");
    result.outputFolder = QStringLiteral("E:/out");
    result.straightStepPath = QStringLiteral("E:/out/straight.step");
    result.straightReportPath = QStringLiteral("E:/out/straight.json");
    result.camSafeStep = true;
    result.camSafeFaceCount = 1;
    result.camSafeCylindricalSurfaceCount = 1;
    result.notchCount = 3;
    result.warnings << QStringLiteral("diagnostic");

    const QJsonObject json = TubeCAD::Cli::workerResultToJson(result);
    EXPECT_TRUE(json.value(QStringLiteral("success")).toBool());
    EXPECT_EQ(json.value(QStringLiteral("camSafeFaceCount")).toInt(), 1);
    EXPECT_EQ(json.value(QStringLiteral("notchCount")).toInt(), 3);
    EXPECT_EQ(json.value(QStringLiteral("warnings")).toArray().size(), 1);
    return 0;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    EXPECT_EQ(testWorkerResultSerializesCoreFields(), 0);
    return 0;
}
```

- [x] **Step 2: Verify RED**

Run:

```powershell
$env:GLEW_ROOT='C:/Users/brand/miniconda3/Library'
$env:PATH='C:/Users/brand/miniconda3/Library/bin;' + $env:PATH
cmake --build build --config Release --target test_tubecad_worker_cli -- /m:1 /v:minimal
```

Expected: fail because `cli/WorkerResult.h` and target do not exist.

- [x] **Step 3: Add worker result type**

Create `src/cli/WorkerResult.h`:

```cpp
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace TubeCAD::Cli {

struct WorkerResult {
    bool success=false;
    QString errorMessage;
    QString inputFolder;
    QString outputFolder;
    QString straightStepPath;
    QString straightReportPath;
    bool camSafeStep=false;
    int camSafeFaceCount=0;
    int camSafeCylindricalSurfaceCount=0;
    int notchCount=0;
    QStringList warnings;
};

inline QJsonArray stringListToJson(const QStringList& values) {
    QJsonArray array;
    for (const QString& value : values) {
        array.append(value);
    }
    return array;
}

inline QJsonObject workerResultToJson(const WorkerResult& result) {
    QJsonObject json;
    json.insert(QStringLiteral("success"), result.success);
    json.insert(QStringLiteral("errorMessage"), result.errorMessage);
    json.insert(QStringLiteral("inputFolder"), result.inputFolder);
    json.insert(QStringLiteral("outputFolder"), result.outputFolder);
    json.insert(QStringLiteral("straightStepPath"), result.straightStepPath);
    json.insert(QStringLiteral("straightReportPath"), result.straightReportPath);
    json.insert(QStringLiteral("camSafeStep"), result.camSafeStep);
    json.insert(QStringLiteral("camSafeFaceCount"), result.camSafeFaceCount);
    json.insert(QStringLiteral("camSafeCylindricalSurfaceCount"), result.camSafeCylindricalSurfaceCount);
    json.insert(QStringLiteral("notchCount"), result.notchCount);
    json.insert(QStringLiteral("warnings"), stringListToJson(result.warnings));
    return json;
}

} // namespace TubeCAD::Cli
```

- [x] **Step 4: Add CLI test target**

In `tests/CMakeLists.txt`, add:

```cmake
add_executable(test_tubecad_worker_cli
    Unit/test_tubecad_worker_cli.cpp
)
target_include_directories(test_tubecad_worker_cli PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(test_tubecad_worker_cli PRIVATE Qt6::Core)
set_target_properties(test_tubecad_worker_cli PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_test(NAME TubeCadWorkerCliTest COMMAND test_tubecad_worker_cli)
```

- [x] **Step 5: Verify GREEN**

Run:

```powershell
cmake --build build --config Release --target test_tubecad_worker_cli -- /m:1 /v:minimal
ctest --test-dir build -C Release -R TubeCadWorkerCliTest --output-on-failure
```

Expected: test passes.

---

## Task 2: Headless Worker Export From Existing Payload Folder

**Files:**
- Modify: `src/cli/tubecad_worker_main.cpp`
- Modify: `CMakeLists.txt`
- Test: manual with `debug_output`

- [x] **Step 1: Add `tubecad_worker` target**

In `CMakeLists.txt`, add a console executable target after the main `TubeCAD` target definitions:

```cmake
add_executable(tubecad_worker
    src/cli/tubecad_worker_main.cpp
    src/core/export/StraightNotchedTubeExporter.cpp
    src/core/export/StraightTubeBuilder.cpp
    src/core/export/StraightTubeStepWriter.cpp
    src/core/export/DevelopedCenterline.cpp
    src/core/export/CutNormalizer.cpp
    src/core/export/EndCopeCutNormalizer.cpp
    src/core/export/NotchLoopExtractor.cpp
    src/core/export/NotchBoundaryClassifier.cpp
    src/core/export/TubeMaterialMapper.cpp
    src/core/export/ParametricEndCopeBuilder.cpp
    src/core/export/OuterSurfaceLaserPathBuilder.cpp
    src/core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.cpp
    src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp
    src/core/export/OuterSurfaceCutTopology.cpp
    src/core/export/OuterSurfaceTrimmedTubeBuilder.cpp
    src/core/import/solidworks/SolidWorksTubePayloadReader.cpp
    src/core/import/solidworks/SolidWorksTubePayloadConverter.cpp
    src/core/import/StepImporter.cpp
)
target_include_directories(tubecad_worker PRIVATE ${CMAKE_SOURCE_DIR}/src ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(tubecad_worker PRIVATE Qt6::Core TKMath TKernel TKXSBase TKDE TKDESTEP)
set_target_properties(tubecad_worker PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
```

If source names differ, use the existing app/test source list as the source of truth and keep the target console-only.

- [x] **Step 2: Implement worker main skeleton**

Create `src/cli/tubecad_worker_main.cpp`:

```cpp
#include "WorkerResult.h"

#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTextStream>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("tubecad_worker"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("TubeCAD headless worker"));
    parser.addHelpOption();
    const QCommandLineOption inputOpt(QStringList{QStringLiteral("input")}, QStringLiteral("Payload input folder."), QStringLiteral("folder"));
    const QCommandLineOption outputOpt(QStringList{QStringLiteral("output")}, QStringLiteral("Output folder."), QStringLiteral("folder"));
    const QCommandLineOption modeOpt(QStringList{QStringLiteral("mode")}, QStringLiteral("Worker mode."), QStringLiteral("mode"), QStringLiteral("solidworks-payload-straight"));
    const QCommandLineOption writeStepOpt(QStringLiteral("write-step"), QStringLiteral("Write straight STEP."));
    const QCommandLineOption writeReportOpt(QStringLiteral("write-report"), QStringLiteral("Write straight JSON report."));
    parser.addOption(inputOpt);
    parser.addOption(outputOpt);
    parser.addOption(modeOpt);
    parser.addOption(writeStepOpt);
    parser.addOption(writeReportOpt);
    parser.process(app);

    TubeCAD::Cli::WorkerResult result;
    result.inputFolder = parser.value(inputOpt);
    result.outputFolder = parser.value(outputOpt);

    if (result.inputFolder.isEmpty() || result.outputFolder.isEmpty()) {
        result.errorMessage = QStringLiteral("--input and --output are required.");
        QTextStream(stderr) << result.errorMessage << Qt::endl;
        return 1;
    }

    QDir().mkpath(result.outputFolder);
    const QString resultPath = QDir(result.outputFolder).filePath(QStringLiteral("worker_result.json"));
    QFile file(resultPath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(TubeCAD::Cli::workerResultToJson(result)).toJson(QJsonDocument::Indented));
    }
    return 0;
}
```

- [x] **Step 3: Verify skeleton build**

Run:

```powershell
cmake --build build --config Release --target tubecad_worker -- /m:1 /v:minimal
```

Expected: `tubecad_worker.exe` builds.

- [x] **Step 4: Implement payload import/export**

Replace skeleton body after argument validation with logic:

```cpp
// Pseudocode to implement with existing project APIs:
// 1. Read tube_metadata.json using SolidWorksTubePayloadReader.
// 2. Convert payload to RollCageProject + TubeMember using SolidWorksTubePayloadConverter.
// 3. Export selected/first tube with StraightNotchedTubeExporter.
// 4. Write straight.step and straight.json into output folder.
// 5. Read StraightTubeReport JSON back or use exporter result/report to fill WorkerResult.
// 6. Write worker_result.json.
```

Use paths:

```cpp
const QString straightBase = QDir(result.outputFolder).filePath(QStringLiteral("straight"));
result.straightStepPath = straightBase + QStringLiteral(".step");
result.straightReportPath = straightBase + QStringLiteral(".json");
```

Set export options:

```cpp
TubeCAD::Export::StraightExportOptions options;
options.writeStep = parser.isSet(writeStepOpt);
options.writeReport = parser.isSet(writeReportOpt);
options.includeStepAnnotations = true;
options.notchReconstructionMode = TubeCAD::Export::StraightNotchReconstructionMode::OuterSurfaceLaserPath;
```

- [x] **Step 5: Manual worker verification**

Run:

```powershell
build\bin\Release\tubecad_worker.exe `
  --input "E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output" `
  --output "E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output\worker_phase2a" `
  --mode solidworks-payload-straight `
  --write-step `
  --write-report
```

Expected:

```text
debug_output\worker_phase2a\straight.step exists
debug_output\worker_phase2a\straight.json exists
debug_output\worker_phase2a\worker_result.json exists
worker_result.json success = true
worker_result.json camSafeStep = true
```

---

## Task 3: Worker Result Diagnostics And Failure Modes

**Files:**
- Modify: `src/cli/tubecad_worker_main.cpp`
- Modify: `src/cli/WorkerResult.h`
- Test: manual invalid input

- [x] **Step 1: Add robust result writing helper**

In `src/cli/tubecad_worker_main.cpp`, add:

```cpp
static void writeWorkerResult(const TubeCAD::Cli::WorkerResult& result) {
    QDir().mkpath(result.outputFolder);
    QFile file(QDir(result.outputFolder).filePath(QStringLiteral("worker_result.json")));
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(TubeCAD::Cli::workerResultToJson(result)).toJson(QJsonDocument::Indented));
    }
}
```

- [x] **Step 2: Map known failures to exit codes**

Use:

```cpp
if (!QFileInfo(QDir(result.inputFolder).filePath(QStringLiteral("tube_metadata.json"))).exists()) {
    result.errorMessage = QStringLiteral("Missing tube_metadata.json.");
    writeWorkerResult(result);
    return 2;
}
if (!QFileInfo(QDir(result.inputFolder).filePath(QStringLiteral("tube_trimmed.step"))).exists()) {
    result.errorMessage = QStringLiteral("Missing tube_trimmed.step.");
    writeWorkerResult(result);
    return 2;
}
```

For conversion failure return `3`; export failure return `4`; exception/unexpected catch return `5`.

- [x] **Step 3: Add worker log**

Write `worker.log` in output folder with:

```text
input folder
output folder
metadata path
step path
notch count
camSafeStep
warnings
elapsed ms
```

- [x] **Step 4: Verify invalid input**

Run:

```powershell
build\bin\Release\tubecad_worker.exe --input C:\tmp\missing_payload --output C:\tmp\tubecad_worker_bad --write-step --write-report
```

Expected:

```text
exit code = 2
C:\tmp\tubecad_worker_bad\worker_result.json exists
success = false
errorMessage = Missing tube_metadata.json.
```

---

## Task 4: SolidWorks Add-in Project Skeleton

**Files:**
- Create: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/TubeCAD.SolidWorksAddin.csproj`
- Create: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/SwAddin.cs`
- Create: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Properties/AssemblyInfo.cs`
- Create: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/README.md`

- [x] **Step 1: Create add-in project folder**

Create:

```text
tools/solidworks-addin/TubeCAD.SolidWorksAddin/
tools/solidworks-addin/TubeCAD.SolidWorksAddin/Properties/
tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/
tools/solidworks-addin/TubeCAD.SolidWorksAddin/Forms/
tools/solidworks-addin/TubeCAD.SolidWorksAddin/Models/
```

- [x] **Step 2: Add C# project file**

Create `TubeCAD.SolidWorksAddin.csproj` targeting .NET Framework and COM visibility. Use local SolidWorks references from the installed SolidWorks SDK/installation when configuring in Visual Studio.

Minimum project content:

```xml
<Project ToolsVersion="15.0" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <Import Project="$(MSBuildToolsPath)\Microsoft.CSharp.targets" />
  <PropertyGroup>
    <Configuration Condition=" '$(Configuration)' == '' ">Debug</Configuration>
    <Platform Condition=" '$(Platform)' == '' ">AnyCPU</Platform>
    <OutputType>Library</OutputType>
    <TargetFrameworkVersion>v4.8</TargetFrameworkVersion>
    <RootNamespace>TubeCAD.SolidWorksAddin</RootNamespace>
    <AssemblyName>TubeCAD.SolidWorksAddin</AssemblyName>
    <RegisterForComInterop>true</RegisterForComInterop>
    <ComVisible>true</ComVisible>
  </PropertyGroup>
  <ItemGroup>
    <Reference Include="System" />
    <Reference Include="System.Core" />
    <Reference Include="System.Windows.Forms" />
    <Reference Include="System.Drawing" />
  </ItemGroup>
  <ItemGroup>
    <Compile Include="SwAddin.cs" />
    <Compile Include="Properties\AssemblyInfo.cs" />
  </ItemGroup>
</Project>
```

- [x] **Step 3: Add COM add-in shell**

Create `SwAddin.cs` with:

```csharp
using System;
using System.Runtime.InteropServices;

namespace TubeCAD.SolidWorksAddin
{
    [ComVisible(true)]
    [Guid("7C42A60E-7E29-48F2-A7B4-3E2CBB3B4A31")]
    [ProgId("TubeCAD.SolidWorksAddin")]
    public class SwAddin
    {
        public bool ConnectToSW(object ThisSW, int Cookie)
        {
            // Store SolidWorks application object in later tasks.
            return true;
        }

        public bool DisconnectFromSW()
        {
            return true;
        }
    }
}
```

If SolidWorks requires implementing the official add-in interface in the local SDK, wire that interface in this task after adding SDK references in Visual Studio.

- [x] **Step 4: Add AssemblyInfo**

Create `Properties/AssemblyInfo.cs`:

```csharp
using System.Reflection;
using System.Runtime.InteropServices;

[assembly: AssemblyTitle("TubeCAD SolidWorks Add-in")]
[assembly: AssemblyDescription("SolidWorks payload exporter for TubeCAD")]
[assembly: AssemblyCompany("TubeCAD")]
[assembly: AssemblyProduct("TubeCAD SolidWorks Add-in")]
[assembly: ComVisible(true)]
[assembly: Guid("90B6C1EF-6995-4FA3-A09E-5DDECE1B8901")]
[assembly: AssemblyVersion("0.1.0.0")]
```

- [x] **Step 5: Build/register smoke test**

Use Visual Studio 2022:

```text
Open TubeCAD.SolidWorksAddin.csproj
Add SolidWorks interop references from local SolidWorks 2025 install/SDK
Build x64 Release
Register COM add-in as administrator if needed
Open SolidWorks 2025
Confirm add-in appears in Add-ins list
```

Expected: add-in loads/unloads without crashing SolidWorks.

---

## Task 5: Port Macro Payload Export To Add-in Service

**Files:**
- Create: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/PayloadExportService.cs`
- Create: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Models/PayloadExportResult.cs`
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/SwAddin.cs`

- [x] **Step 1: Add result DTO**

Create `Models/PayloadExportResult.cs`:

```csharp
using System.Collections.Generic;

namespace TubeCAD.SolidWorksAddin.Models
{
    public class PayloadExportResult
    {
        public bool Success { get; set; }
        public string ErrorMessage { get; set; } = "";
        public string OutputFolder { get; set; } = "";
        public string MetadataPath { get; set; } = "";
        public string StepPath { get; set; } = "";
        public int CenterlineSegmentCount { get; set; }
        public int NotchCount { get; set; }
        public List<string> Warnings { get; } = new List<string>();
    }
}
```

- [x] **Step 2: Add service shell**

Create `Services/PayloadExportService.cs`:

```csharp
using TubeCAD.SolidWorksAddin.Models;

namespace TubeCAD.SolidWorksAddin.Services
{
    public class PayloadExportService
    {
        private readonly object _solidWorksApp;

        public PayloadExportService(object solidWorksApp)
        {
            _solidWorksApp = solidWorksApp;
        }

        public PayloadExportResult ExportActivePart(string outputFolder)
        {
            var result = new PayloadExportResult { OutputFolder = outputFolder };
            // Port TubeCADExportPayload.bas behavior here:
            // active document validation, STEP export, centerline extraction,
            // cut feature scan, generated-face boundary loop sampling,
            // JSON metadata write.
            result.ErrorMessage = "Payload export service not implemented yet.";
            return result;
        }
    }
}
```

- [x] **Step 3: Port macro behavior method-by-method**

Port from `tools/solidworks/TubeCADExportPayload.bas` into C# service in this order:

```text
1. active part validation
2. output folder creation
3. STEP export to tube_trimmed.step
4. TubeCenterline sketch extraction
5. cut feature scan / auto notch IDs
6. generated face boundary loop sampling
7. tube_metadata.json write
8. summary counts and warnings
```

Keep JSON schema identical to `docs/solidworks-tube-payload/payload-schema.md`.

- [x] **Step 4: Manual compare against macro output**

On the same SolidWorks part:

```text
Run old macro -> output folder A
Run add-in export service -> output folder B
Compare:
  tube_metadata.json centerline count
  notches count
  boundaryLoops count
  tube_trimmed.step exists
```

Expected: add-in output matches macro counts and schema.

---

## Task 6: Add-in Worker Integration

**Files:**
- Create: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Services/TubeCadWorkerService.cs`
- Create: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Models/WorkerResult.cs`
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/TubeCAD.SolidWorksAddin.csproj`

- [x] **Step 1: Add WorkerResult DTO**

Create `Models/WorkerResult.cs` mirroring `src/cli/WorkerResult.h`:

```csharp
using System.Collections.Generic;

namespace TubeCAD.SolidWorksAddin.Models
{
    public class WorkerResult
    {
        public bool Success { get; set; }
        public string ErrorMessage { get; set; } = "";
        public string InputFolder { get; set; } = "";
        public string OutputFolder { get; set; } = "";
        public string StraightStepPath { get; set; } = "";
        public string StraightReportPath { get; set; } = "";
        public bool CamSafeStep { get; set; }
        public int CamSafeFaceCount { get; set; }
        public int CamSafeCylindricalSurfaceCount { get; set; }
        public int NotchCount { get; set; }
        public List<string> Warnings { get; set; } = new List<string>();
    }
}
```

- [x] **Step 2: Add worker service**

Create `Services/TubeCadWorkerService.cs`:

```csharp
using System;
using System.Diagnostics;
using System.IO;
using TubeCAD.SolidWorksAddin.Models;

namespace TubeCAD.SolidWorksAddin.Services
{
    public class TubeCadWorkerService
    {
        public WorkerResult Run(string workerExePath, string inputFolder, string outputFolder)
        {
            Directory.CreateDirectory(outputFolder);
            var resultPath = Path.Combine(outputFolder, "worker_result.json");
            var psi = new ProcessStartInfo
            {
                FileName = workerExePath,
                Arguments = $"--input \"{inputFolder}\" --output \"{outputFolder}\" --mode solidworks-payload-straight --write-step --write-report",
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true
            };
            using (var process = Process.Start(psi))
            {
                process.WaitForExit();
                if (!File.Exists(resultPath))
                {
                    return new WorkerResult
                    {
                        Success = false,
                        ErrorMessage = "Worker did not write worker_result.json."
                    };
                }
            }
            // Parse JSON with a minimal serializer available in the chosen .NET Framework setup.
            // If Newtonsoft/System.Text.Json is not available locally, implement a tiny parser for core fields or read straight.json separately.
            return new WorkerResult { Success = true, OutputFolder = outputFolder };
        }
    }
}
```

- [x] **Step 3: Add worker path configuration**

For Phase 2A, use a simple config file next to the add-in DLL:

```text
TubeCAD.SolidWorksAddin.config
workerExePath=E:\DEV_CONTEXT_PROJECTs\stl_CAD\build\bin\Release\tubecad_worker.exe
defaultOutputRoot=E:\DEV_CONTEXT_PROJECTs\stl_CAD\debug_output\solidworks_addin
```

Later packaging can replace this with installer registry settings.

- [x] **Step 4: Manual worker launch from add-in service**

Expected:

```text
worker process exits 0
worker_result.json parsed
straight.step path visible to add-in
camSafeStep displayed
```

---

## Task 7: Add-in UI And Toolbar Workflow

**Files:**
- Create: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/Forms/ExportDialog.cs`
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/SwAddin.cs`

- [x] **Step 1: Add export dialog**

Create a WinForms dialog with:

```text
Output folder textbox
Browse button
Detect/Export button
Status text area
Result labels:
  Payload export success
  notch count
  camSafeStep
  face count
  output straight.step
Warnings list
Open output folder button
```

- [x] **Step 2: Wire button flow**

Button sequence:

```csharp
var payload = payloadExportService.ExportActivePart(outputFolder);
if (!payload.Success) { show error; return; }
var workerResult = workerService.Run(workerExePath, payload.OutputFolder, outputFolder);
show workerResult summary;
```

- [x] **Step 3: Add toolbar/menu command**

Add a TubeCAD command:

```text
TubeCAD > Export Straight Tube
```

Click opens `ExportDialog`.

- [x] **Step 4: Manual UI smoke test**

Expected:

```text
SolidWorks toolbar/menu command appears
Dialog opens
Export runs
Status updates without freezing permanently
Output folder opens
Warnings are visible
```

---

## Task 8: Packaging And Developer Instructions

**Files:**
- Modify: `tools/solidworks-addin/TubeCAD.SolidWorksAddin/README.md`
- Create: `docs/solidworks-tube-payload/phase2a-addin-worker-method.md`
- Modify: `docs/PROJECT_STATUS.md`

- [x] **Step 1: Write add-in README**

Include:

```text
Prerequisites:
  SolidWorks 2025
  Visual Studio 2022
  TubeCAD Release build
  tubecad_worker.exe path

Build:
  build tubecad_worker Release
  build TubeCAD.SolidWorksAddin x64 Release

Register:
  run Visual Studio as admin or use regasm if needed

Run:
  enable add-in in SolidWorks
  click TubeCAD > Export Straight Tube
```

- [x] **Step 2: Write method reference**

Create `docs/solidworks-tube-payload/phase2a-addin-worker-method.md` with:

```markdown
# Phase 2A SolidWorks Add-in + TubeCAD Worker Method

## Why Worker, Not TubeCAD GUI

The add-in launches a headless worker, not the TubeCAD GUI. This gives SolidWorks a native-feeling workflow while keeping Qt/VTK/OCCT out of the SolidWorks process.

## Data Flow

SolidWorks Add-in -> payload folder -> tubecad_worker.exe -> straight.step/straight.json -> add-in result UI

## Crash Isolation

If TubeCAD geometry crashes, the worker process exits and SolidWorks remains open.

## Future Upgrade

Phase 2B can replace the worker with an in-process TubeCADCore DLL after the workflow is stable.
```

- [x] **Step 3: Update project status**

Add:

```markdown
- [ ] Phase 2A SolidWorks Add-in + TubeCAD worker - in progress.
```

and link this plan.

---

## Acceptance Criteria

Phase 2A is complete when:

- SolidWorks user does not manually run VBA macro.
- Add-in exports `tube_metadata.json` and `tube_trimmed.step`.
- Add-in launches `tubecad_worker.exe` without opening TubeCAD GUI.
- Worker writes `straight.step`, `straight.json`, and `worker_result.json`.
- Add-in displays `camSafeStep`, face counts, notch count, warnings, and output path.
- Known real payload with `AutoNotch_3` reports:

```text
camSafeStep = true
camSafeFaceCount = 1
camSafeCylindricalSurfaceCount = 1
AutoNotch_3 kind = endOpenSlot
previewGeometryFallbackUsed = false
```

---

## Risk Controls

- **Risk: SolidWorks crashes from TubeCAD dependencies.**
  - Control: Phase 2A uses a worker process; no Qt/VTK/OCCT DLLs loaded into SolidWorks.

- **Risk: Add-in payload output differs from macro output.**
  - Control: compare add-in output against macro output on the same part before worker integration.

- **Risk: Worker cannot reuse app-only code cleanly.**
  - Control: keep worker console-only and reuse import/export core files; if linking app code is too tangled, first extract a small `SolidWorksPayloadStraightExportService`.

- **Risk: Deployment path to `tubecad_worker.exe` changes.**
  - Control: Phase 2A uses explicit config file; installer/registry comes later.

- **Risk: STEP-only detection is tempting but unstable.**
  - Control: keep Phase 3 separate; do not mix STEP-only auto-detect into Phase 2A.

---

## Self-Review Checklist

- [ ] Plan keeps three phases explicit.
- [ ] Phase 2A does not launch TubeCAD GUI.
- [ ] Phase 2A keeps SolidWorks API code separate from TubeCAD geometry code.
- [ ] Worker has deterministic CLI contract and result JSON.
- [ ] Add-in can show diagnostics without needing TubeCAD UI.
- [ ] Existing macro remains as debug/reference path.
