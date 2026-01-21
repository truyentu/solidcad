# TubeCAD Parametric CAD Architecture - Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Refactor TubeCAD từ tube-focused app thành full parametric CAD software với Part + Assembly + Drawing capabilities, tương tự SolidWorks. Giữ nguyên 3D tube drawing workflow hiện tại.

**Architecture:** 7-layer architecture với separate libraries: Geometry (OCCT wrapper), Solver (SolveSpace integration), Parametric (dependency graph + recompute), Model (Part/Assembly/Drawing documents), Viewer (VTK + tools + selection), UI (Qt panels/dialogs), App (MainWindow + commands).

**Tech Stack:** C++17, Qt6, VTK9, OpenCASCADE 7.9, SolveSpace (constraint solver), Eigen3, CMake 3.20+

**License:** GPL v3 (do SolveSpace dependency)

**Core Use Case:** Tube Design chuyên dụng - thiết kế tube/pipe cho CNC uốn

**Dual Workflow:**
- **Workflow A:** 2D Sketch → Features (như SolidWorks)
- **Workflow B:** 3D Interactive Tube Drawing (workflow hiện tại)

---

## Architecture Overview

```
┌─────────────────────────────────────────────────────────────┐
│                    APPLICATION LAYER                         │
│         TubeCAD.App - MainWindow, Commands, Actions         │
├─────────────────────────────────────────────────────────────┤
│                       UI LAYER                               │
│    TubeCAD.UI - Panels, Dialogs, Toolbars, Widgets          │
├─────────────────────────────────────────────────────────────┤
│                     VIEWER LAYER                             │
│   TubeCAD.Viewer - 3D View, Selection, Tools, Modes        │
├─────────────────────────────────────────────────────────────┤
│                     MODEL LAYER                              │
│  TubeCAD.Model - Part, Assembly, Drawing, Features          │
├─────────────────────────────────────────────────────────────┤
│                   PARAMETRIC ENGINE                          │
│  TubeCAD.Parametric - DependencyGraph, Recompute, Txn       │
├─────────────────────────────────────────────────────────────┤
│                  CONSTRAINT SOLVER                           │
│     TubeCAD.Solver - SolveSpace 2D/3D integration           │
├─────────────────────────────────────────────────────────────┤
│                    GEOMETRY KERNEL                           │
│   TubeCAD.Geometry - OCCT wrapper, Math, Operations         │
└─────────────────────────────────────────────────────────────┘
```

**Dependency Rules:**
- Layer trên chỉ depend vào layer dưới (không ngược lại)
- Mỗi layer là 1 static library riêng biệt
- Interfaces rõ ràng giữa các layers

---

## Phase 0: Migration Strategy (NEW)

### 0.1 Existing Components Mapping

| Existing File | New Location | Strategy | Priority |
|---------------|--------------|----------|----------|
| `RollCageProject.h/cpp` | `TubeCAD.Model/Documents/` | Refactor → inherit từ PartDocument | HIGH |
| `TubeMember` struct | `TubeCAD.Model/Features/TubeFeature` | Extract thành TubeFeature class | HIGH |
| `TubeCenterline.h/cpp` | `TubeCAD.Model/Features/` | Keep logic, implement IParametricObject | HIGH |
| `TubeBuilder.h/cpp` | `TubeCAD.Geometry/Solids/` | Move OCCT sweep operations | MEDIUM |
| `MultiTubeManager.h/cpp` | `TubeCAD.Viewer/Renderers/` | Rename → FeatureActorManager | MEDIUM |
| `SegmentManager.h/cpp` | `TubeCAD.Viewer/Renderers/` | Merge with CenterlineVisualizer | MEDIUM |
| `CenterlineVisualizer.h/cpp` | `TubeCAD.Viewer/Renderers/` | Keep, add interface | LOW |
| `TubeListPanel.h/cpp` | `TubeCAD.UI/Panels/` | Refactor → FeatureTreePanel | MEDIUM |
| `TubePropertiesPanel.h/cpp` | `TubeCAD.UI/Panels/` | Refactor → PropertyPanel | MEDIUM |
| `RollCageDock.h/cpp` | `TubeCAD.UI/Panels/` | Refactor | LOW |
| `DatumManager.h/cpp` | `TubeCAD.Model/Sketch/` | Integrate với Sketch plane selection | MEDIUM |
| `CustomInteractorStyle.h/cpp` | `TubeCAD.Viewer/Core/` | Extend cho Sketch mode | HIGH |
| `VTKViewerWidget.h/cpp` | `TubeCAD.Viewer/Core/` | Keep, add mode switching | HIGH |

### 0.2 Components to Remove (After Migration)

| Component | Reason |
|-----------|--------|
| `src/core/pcl/PclBridge.*` | Không dùng PCL trong architecture mới |
| `src/core/pcl/SnapPicker.*` | Replace bằng mesh picking trong Viewer |

### 0.3 Migration Order

```
Phase 0.A: Parallel Development
├── Tạo libs/ structure song song với src/
├── src/ vẫn hoạt động bình thường
└── Build cả hai: old app + new libraries

Phase 0.B: Gradual Migration
├── 1. Move Geometry operations → TubeCAD.Geometry
├── 2. Move TubeBuilder logic → TubeCAD.Geometry/Solids
├── 3. Create TubeFeature wrapper cho TubeMember
├── 4. Create PartDocument wrapper cho RollCageProject
├── 5. Update Viewer to use new Model layer
└── 6. Update UI panels

Phase 0.C: Switch Over
├── Update MainWindow to use new architecture
├── Run both old and new code paths (feature flag)
├── Test thoroughly
└── Remove old code paths
```

### 0.4 Backward Compatibility

```cpp
// Adapter pattern for gradual migration
class RollCageProjectAdapter : public PartDocument {
public:
    // Wrap existing RollCageProject functionality
    RollCageProjectAdapter(RollCageProject* legacy);

    // IDocument interface
    bool save(const QString& path) override;
    bool load(const QString& path) override;

    // Access legacy object during migration
    RollCageProject* legacyProject() { return m_legacy; }

private:
    RollCageProject* m_legacy;
};
```

### 0.5 Feature Flag Mechanism

```cpp
// libs/TubeCAD.Core/include/TubeCAD/Core/FeatureFlags.h
#pragma once

#include <QSettings>

namespace TubeCAD::Core {

/**
 * @brief Feature flags for gradual migration
 *
 * Cho phép switch giữa old/new code paths trong quá trình migration.
 * Flags được lưu trong QSettings để persist giữa các sessions.
 */
class FeatureFlags {
public:
    static FeatureFlags& instance();

    // === Architecture Flags ===

    /**
     * @brief Use new PartDocument instead of RollCageProject
     * Default: false (use legacy)
     */
    bool useNewDocumentModel() const;
    void setUseNewDocumentModel(bool enabled);

    /**
     * @brief Use new Viewer layer instead of VTKViewerWidget
     * Default: false (use legacy)
     */
    bool useNewViewerLayer() const;
    void setUseNewViewerLayer(bool enabled);

    /**
     * @brief Use new UI panels instead of existing panels
     * Default: false (use legacy)
     */
    bool useNewUILayer() const;
    void setUseNewUILayer(bool enabled);

    /**
     * @brief Enable parametric recompute engine
     * Default: false (manual rebuild only)
     */
    bool useParametricEngine() const;
    void setUseParametricEngine(bool enabled);

    /**
     * @brief Enable SolveSpace constraint solver
     * Default: false (no constraints)
     */
    bool useConstraintSolver() const;
    void setUseConstraintSolver(bool enabled);

    // === Debug Flags ===

    /**
     * @brief Log all layer interactions for debugging
     */
    bool debugLayerCalls() const;
    void setDebugLayerCalls(bool enabled);

    /**
     * @brief Run both old and new code paths, compare results
     */
    bool parallelValidation() const;
    void setParallelValidation(bool enabled);

    // === Reset ===
    void resetToDefaults();

private:
    FeatureFlags();
    QSettings m_settings;
};

// Convenience macros
#define FF_USE_NEW_DOCUMENT TubeCAD::Core::FeatureFlags::instance().useNewDocumentModel()
#define FF_USE_NEW_VIEWER   TubeCAD::Core::FeatureFlags::instance().useNewViewerLayer()
#define FF_USE_PARAMETRIC   TubeCAD::Core::FeatureFlags::instance().useParametricEngine()

} // namespace TubeCAD::Core
```

**Usage trong code:**

```cpp
// Trong MainWindow hoặc bất kỳ đâu cần switch behavior
void MainWindow::createNewProject() {
    if (FF_USE_NEW_DOCUMENT) {
        m_document = std::make_unique<PartDocument>();
    } else {
        m_legacyProject = std::make_unique<RollCageProject>();
    }
}

// Parallel validation - chạy cả 2 paths, so sánh kết quả
void MainWindow::buildTubes() {
    if (FeatureFlags::instance().parallelValidation()) {
        auto legacyResult = m_legacyProject->buildAllTubes();
        auto newResult = m_document->buildAllTubes();

        // Compare results
        validateResults(legacyResult, newResult);
    } else if (FF_USE_NEW_DOCUMENT) {
        m_document->buildAllTubes();
    } else {
        m_legacyProject->buildAllTubes();
    }
}
```

### 0.6 Data Migration Plan

#### Project File Format Evolution

```
Version 1.0 (Current):
├── Format: JSON
├── Extension: .tubecad.json
├── Structure:
│   ├── tubes: [TubeMember objects]
│   ├── settings: {diameter, wallThickness, ...}
│   └── meshPath: "path/to/stl"

Version 2.0 (New):
├── Format: JSON (backward compatible)
├── Extension: .tubecad (hoặc .tubecad.json)
├── Structure:
│   ├── version: "2.0"
│   ├── type: "Part" | "Assembly" | "Drawing"
│   ├── features: [IFeature objects with type discriminator]
│   ├── sketches: [Sketch objects]
│   ├── parameters: {global parameters}
│   └── metadata: {created, modified, author}
```

#### Migration Utility

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/IO/ProjectMigrator.h
#pragma once

#include <QString>
#include <QJsonDocument>
#include <optional>

namespace TubeCAD::Model {

class PartDocument;

/**
 * @brief Migrates legacy project files to new format
 */
class ProjectMigrator {
public:
    /**
     * @brief Detect file version
     * @return Version string ("1.0", "2.0", etc.) or nullopt if unknown
     */
    static std::optional<QString> detectVersion(const QString& filePath);

    /**
     * @brief Check if file needs migration
     */
    static bool needsMigration(const QString& filePath);

    /**
     * @brief Migrate v1.0 to v2.0
     * @param filePath Path to legacy file
     * @param backupFirst Create .bak file before migration
     * @return Migrated document or nullptr on failure
     */
    static std::unique_ptr<PartDocument> migrateV1ToV2(
        const QString& filePath,
        bool backupFirst = true
    );

    /**
     * @brief Get migration report
     */
    struct MigrationReport {
        bool success;
        QString sourceVersion;
        QString targetVersion;
        int tubesMigrated;
        int sketchesMigrated;
        QStringList warnings;
        QStringList errors;
    };

    static MigrationReport lastReport();

private:
    static MigrationReport s_lastReport;
};

} // namespace TubeCAD::Model
```

#### Migration Logic (V1 → V2)

```cpp
// libs/TubeCAD.Model/src/IO/ProjectMigrator.cpp

std::unique_ptr<PartDocument> ProjectMigrator::migrateV1ToV2(
    const QString& filePath,
    bool backupFirst
) {
    s_lastReport = MigrationReport{};
    s_lastReport.sourceVersion = "1.0";
    s_lastReport.targetVersion = "2.0";

    // 1. Backup original file
    if (backupFirst) {
        QString backupPath = filePath + ".v1.bak";
        QFile::copy(filePath, backupPath);
    }

    // 2. Load legacy JSON
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        s_lastReport.errors << "Cannot open file: " + filePath;
        s_lastReport.success = false;
        return nullptr;
    }

    QJsonDocument legacyDoc = QJsonDocument::fromJson(file.readAll());
    QJsonObject root = legacyDoc.object();

    // 3. Create new PartDocument
    auto doc = std::make_unique<PartDocument>();

    // 4. Migrate tubes
    QJsonArray tubesArray = root["tubes"].toArray();
    for (const QJsonValue& tubeVal : tubesArray) {
        QJsonObject tubeObj = tubeVal.toObject();

        // Create TubeFeature from TubeMember data
        auto* tubeFeature = doc->addTube(tubeObj["name"].toString());

        // Migrate centerline
        auto centerline = std::make_unique<TubeCenterline>();

        QJsonArray pointsArray = tubeObj["centerlinePoints"].toArray();
        for (int i = 0; i < pointsArray.size(); ++i) {
            QJsonObject pt = pointsArray[i].toObject();
            gp_Pnt point(pt["x"].toDouble(), pt["y"].toDouble(), pt["z"].toDouble());

            if (i == 0) {
                // First point is anchor
                centerline->addAnchorPoint(point, 0, 0, 0, 0);
            } else {
                centerline->addFixedPoint(point);
            }
        }
        centerline->finish();

        tubeFeature->setCenterline(centerline.release());
        tubeFeature->setOuterDiameter(tubeObj["outerDiameter"].toDouble());
        tubeFeature->setWallThickness(tubeObj["wallThickness"].toDouble());

        s_lastReport.tubesMigrated++;
    }

    // 5. Migrate settings as global parameters
    QJsonObject settings = root["settings"].toObject();
    doc->setDefaultOuterDiameter(settings["defaultDiameter"].toDouble(50.8));
    doc->setDefaultWallThickness(settings["defaultWallThickness"].toDouble(3.0));

    // 6. Handle mesh reference
    QString meshPath = root["meshPath"].toString();
    if (!meshPath.isEmpty()) {
        doc->setReferenceMeshPath(meshPath);
        s_lastReport.warnings << "Mesh reference preserved but not embedded: " + meshPath;
    }

    s_lastReport.success = true;
    return doc;
}
```

#### Auto-Migration on Load

```cpp
// Trong PartDocument::load()
bool PartDocument::load(const QString& path) {
    // Check if migration needed
    if (ProjectMigrator::needsMigration(path)) {
        auto version = ProjectMigrator::detectVersion(path);

        // Show migration dialog
        QMessageBox::StandardButton reply = QMessageBox::question(
            nullptr,
            tr("Project Migration"),
            tr("This project uses format v%1.\n"
               "It will be migrated to v2.0.\n"
               "A backup will be created.\n\n"
               "Continue?").arg(*version),
            QMessageBox::Yes | QMessageBox::No
        );

        if (reply == QMessageBox::Yes) {
            auto migrated = ProjectMigrator::migrateV1ToV2(path, true);
            if (migrated) {
                *this = std::move(*migrated);
                setModified(true);  // Prompt save
                return true;
            }
        }
        return false;
    }

    // Normal v2.0 loading
    return loadV2(path);
}
```

---

## Phase 0.5: Tube-Specific Workflow Design (NEW)

### Dual Workflow Support

TubeCAD hỗ trợ 2 workflow song song:

#### Workflow A: 2D Sketch → Sweep (Mới)

```
1. Chọn Datum Plane (XY, XZ, YZ hoặc custom)
2. Vào Sketch Mode
3. Vẽ profile (circle cho tube cross-section)
4. Vẽ path (polyline với arcs)
5. Exit Sketch
6. Create Sweep Feature
7. Build solid
```

**Use cases:** Thiết kế tube mới từ đầu, cần chính xác theo dimensions.

#### Workflow B: 3D Interactive Drawing (Hiện tại - GIỮ NGUYÊN)

```
1. Import STL mesh (chassis/frame)
2. Vào Tube Drawing Mode
3. Click để đặt Anchor point (trên mesh)
4. Click để thêm FIXED points
5. Auto-arc được insert tự động
6. Adjust bend radius
7. Finish centerline
8. Build solid tube
```

**Use cases:** Reverse engineering từ scan, fitting tube vào existing geometry.

### TubeFeature Design

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Features/TubeFeature.h

/**
 * @brief Feature that creates a tube solid
 *
 * Supports two creation modes:
 * - From Sketch: Uses sketch profile + path
 * - From Centerline: Uses TubeCenterline (interactive drawing)
 */
class TubeFeature : public IFeature {
public:
    enum class CreationMode {
        FromSketch,      // Workflow A: 2D Sketch → Sweep
        FromCenterline   // Workflow B: 3D Interactive
    };

    // === IParametricObject ===
    int id() const override;
    QString name() const override;
    QString typeName() const override { return "TubeFeature"; }
    std::vector<int> dependencies() const override;
    bool execute() override;
    bool isValid() const override;

    // === Tube Parameters ===
    double outerDiameter() const;
    void setOuterDiameter(double od);

    double wallThickness() const;
    void setWallThickness(double wt);

    // === Creation Mode ===
    CreationMode creationMode() const { return m_creationMode; }

    // Mode A: From Sketch
    void setProfileSketch(Sketch* profile);
    void setPathSketch(Sketch* path);

    // Mode B: From Centerline (3D interactive)
    void setCenterline(TubeCenterline* centerline);
    TubeCenterline* centerline() { return m_centerline; }

    // === Output ===
    const TopoDS_Shape& solidShape() const;

    // === State (from TubeMember) ===
    TubeState state() const;
    void setState(TubeState state);

private:
    CreationMode m_creationMode = CreationMode::FromCenterline;

    // Mode A data
    Sketch* m_profileSketch = nullptr;
    Sketch* m_pathSketch = nullptr;

    // Mode B data (existing TubeCenterline)
    TubeCenterline* m_centerline = nullptr;

    // Parameters
    double m_outerDiameter = 50.8;  // 2" default
    double m_wallThickness = 3.0;

    // Output
    TopoDS_Shape m_solidShape;
    TubeState m_state = TubeState::DRAWING;
};
```

### Centerline Compatibility Layer

```cpp
// Wrapper để TubeCenterline tham gia vào parametric system
class TubeCenterlineFeature : public IFeature {
public:
    explicit TubeCenterlineFeature(TubeCenterline* centerline);

    // IParametricObject
    bool execute() override {
        // Rebuild segments from points
        m_centerline->rebuildSegments();
        return true;
    }

    std::vector<int> dependencies() const override {
        // Depends on datum plane (if any)
        return {};
    }

    // Access underlying centerline
    TubeCenterline* centerline() { return m_centerline; }

private:
    TubeCenterline* m_centerline;
};
```

---

## Testing Strategy (NEW)

### Unit Tests

```
tests/
├── Geometry/
│   ├── test_Vector3.cpp        # Vector operations
│   ├── test_Point3.cpp         # Point operations
│   ├── test_Plane.cpp          # Plane math
│   └── test_SweepOps.cpp       # Tube sweep generation
├── Solver/
│   ├── test_SketchSolver.cpp   # Constraint solving
│   └── test_Constraints.cpp    # Individual constraints
├── Parametric/
│   ├── test_DependencyGraph.cpp    # DAG operations
│   ├── test_RecomputeEngine.cpp    # Recompute ordering
│   └── test_TransactionManager.cpp # Undo/redo
├── Model/
│   ├── test_Sketch.cpp         # Sketch entities
│   ├── test_SketchConstraints.cpp
│   ├── test_TubeFeature.cpp    # Tube creation
│   └── test_PartDocument.cpp   # Document operations
└── Integration/
    ├── test_SketchToExtrude.cpp    # Full workflow A
    ├── test_CenterlineToTube.cpp   # Full workflow B
    └── test_MultiTubeProject.cpp   # Multi-tube assembly
```

### Test Framework Setup

```cmake
# tests/CMakeLists.txt
find_package(GTest REQUIRED)

enable_testing()

# Geometry tests
add_executable(test_Geometry
    Geometry/test_Vector3.cpp
    Geometry/test_Point3.cpp
)
target_link_libraries(test_Geometry
    TubeCAD.Geometry
    GTest::gtest_main
)
add_test(NAME GeometryTests COMMAND test_Geometry)

# ... similar for other test targets
```

### Critical Test Cases

```cpp
// tests/Integration/test_CenterlineToTube.cpp

TEST(TubeWorkflow, InteractiveDrawingToSolid) {
    // Simulate workflow B (existing 3D tube drawing)

    // 1. Create centerline with points
    TubeCenterline centerline;
    centerline.addAnchorPoint(gp_Pnt(0, 0, 0), 0, 0, 0, 0);
    centerline.addFixedPoint(gp_Pnt(100, 0, 0));
    centerline.addFixedPoint(gp_Pnt(100, 100, 0));
    centerline.finish();

    // 2. Create TubeFeature
    TubeFeature feature;
    feature.setCenterline(&centerline);
    feature.setOuterDiameter(50.8);
    feature.setWallThickness(3.0);

    // 3. Execute (build solid)
    EXPECT_TRUE(feature.execute());
    EXPECT_FALSE(feature.solidShape().IsNull());

    // 4. Verify geometry
    // ... check volume, bounding box, etc.
}

TEST(TubeWorkflow, SketchBasedTube) {
    // Simulate workflow A (2D sketch → sweep)

    // 1. Create profile sketch (circle)
    Sketch profile(Geometry::Plane::XY());
    profile.addCircle(0, 0, 25.4);  // 1" radius

    // 2. Create path sketch
    Sketch path(Geometry::Plane::XY());
    auto* p1 = path.addPoint(0, 0);
    auto* p2 = path.addPoint(100, 0);
    auto* p3 = path.addPoint(100, 100);
    path.addLine(p1, p2);
    path.addLine(p2, p3);

    // 3. Create TubeFeature
    TubeFeature feature;
    feature.setProfileSketch(&profile);
    feature.setPathSketch(&path);

    // 4. Execute
    EXPECT_TRUE(feature.execute());
    EXPECT_FALSE(feature.solidShape().IsNull());
}
```

---

## SolveSpace Build Instructions (NEW)

### Windows Build

```bash
# Prerequisites
# - Visual Studio 2019+ with C++ workload
# - CMake 3.20+
# - Git

# Clone SolveSpace
cd libs/TubeCAD.Solver/thirdparty
git clone https://github.com/solvespace/solvespace.git
cd solvespace
git checkout v3.1  # Stable release

# Configure for library-only build (no GUI)
mkdir build && cd build
cmake .. -G "Visual Studio 17 2022" -A x64 \
    -DENABLE_GUI=OFF \
    -DENABLE_CLI=OFF \
    -DENABLE_TESTS=OFF

# Build
cmake --build . --config Release --target slvs

# Library will be at:
# build/src/Release/slvs.lib
```

### CMake Integration

```cmake
# libs/TubeCAD.Solver/CMakeLists.txt

# Option 1: Build from source (recommended)
if(NOT TARGET slvs)
    set(ENABLE_GUI OFF CACHE BOOL "" FORCE)
    set(ENABLE_CLI OFF CACHE BOOL "" FORCE)
    set(ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory(thirdparty/solvespace EXCLUDE_FROM_ALL)
endif()

# Option 2: Use pre-built library
# set(SOLVESPACE_LIB_DIR "path/to/solvespace/build/src/Release")
# find_library(SLVS_LIBRARY slvs PATHS ${SOLVESPACE_LIB_DIR})
```

### License Implications

```
SolveSpace: GPL v3
    ↓
TubeCAD.Solver: GPL v3 (links to SolveSpace)
    ↓
TubeCAD.* (all layers): GPL v3 (transitively)
    ↓
TubeCAD Application: GPL v3

Implications:
- Source code must be available
- Derivative works must be GPL v3
- OK for internal use
- OK for commercial use (with source distribution)
```

---

## Serialization & Persistence Format

### File Format Specification (v2.0)

```json
{
  "$schema": "https://tubecad.local/schema/v2.0.json",
  "version": "2.0",
  "type": "Part",
  "metadata": {
    "name": "RollCage_Main",
    "created": "2026-01-20T10:30:00Z",
    "modified": "2026-01-20T15:45:00Z",
    "author": "John Doe",
    "description": "Main roll cage frame",
    "units": "mm"
  },
  "parameters": {
    "defaultOuterDiameter": 50.8,
    "defaultWallThickness": 3.0,
    "defaultBendRadius": 76.2
  },
  "referenceMesh": {
    "path": "chassis_scan.stl",
    "embedded": false,
    "transform": [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]
  },
  "sketches": [
    {
      "id": 1,
      "name": "Profile Sketch",
      "plane": {"origin": [0,0,0], "normal": [0,0,1], "xAxis": [1,0,0]},
      "entities": [
        {"type": "Circle", "id": 101, "center": [0,0], "radius": 25.4}
      ],
      "constraints": [
        {"type": "Fixed", "entityId": 101}
      ]
    }
  ],
  "features": [
    {
      "type": "TubeFeature",
      "id": 1,
      "name": "Tube_MainHoop",
      "creationMode": "FromCenterline",
      "outerDiameter": 50.8,
      "wallThickness": 3.0,
      "state": "BUILT",
      "centerline": {
        "points": [
          {"type": "Anchor", "position": [0, 0, 0], "meshNormal": [0, 0, 1]},
          {"type": "Fixed", "position": [0, 0, 500]},
          {"type": "Fixed", "position": [200, 0, 800]},
          {"type": "Fixed", "position": [200, 0, 0]}
        ],
        "bendRadii": [76.2, 76.2],
        "autoArc": true
      },
      "dependencies": [],
      "suppressed": false
    },
    {
      "type": "TubeFeature",
      "id": 2,
      "name": "Tube_CrossBar",
      "creationMode": "FromSketch",
      "profileSketchId": 1,
      "pathSketchId": 2,
      "outerDiameter": 38.1,
      "wallThickness": 2.5,
      "state": "BUILT",
      "dependencies": [1]
    }
  ]
}
```

### Feature Type Discriminator

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/IO/FeatureSerializer.h
#pragma once

#include <QJsonObject>
#include <memory>
#include <unordered_map>
#include <functional>

namespace TubeCAD::Model {

class IFeature;

/**
 * @brief Factory for serializing/deserializing features
 *
 * Uses type discriminator pattern for polymorphic JSON serialization.
 */
class FeatureSerializer {
public:
    using FactoryFunc = std::function<std::unique_ptr<IFeature>(const QJsonObject&)>;

    static FeatureSerializer& instance();

    /**
     * @brief Register a feature type for deserialization
     */
    void registerType(const QString& typeName, FactoryFunc factory);

    /**
     * @brief Serialize a feature to JSON
     */
    QJsonObject serialize(const IFeature* feature) const;

    /**
     * @brief Deserialize a feature from JSON
     */
    std::unique_ptr<IFeature> deserialize(const QJsonObject& json) const;

private:
    FeatureSerializer();
    std::unordered_map<QString, FactoryFunc> m_factories;
};

// Registration macro
#define REGISTER_FEATURE_TYPE(TypeName, ClassName) \
    static bool _registered_##ClassName = []() { \
        FeatureSerializer::instance().registerType( \
            TypeName, \
            [](const QJsonObject& json) { return ClassName::fromJson(json); } \
        ); \
        return true; \
    }()

} // namespace TubeCAD::Model
```

### Binary Format (Optional - for large projects)

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/IO/BinaryFormat.h
#pragma once

/**
 * @brief Binary format for large projects
 *
 * Structure:
 * [Header: 32 bytes]
 *   - Magic: "TCAD" (4 bytes)
 *   - Version: uint16 (2 bytes)
 *   - Flags: uint16 (2 bytes)
 *   - FeatureCount: uint32 (4 bytes)
 *   - SketchCount: uint32 (4 bytes)
 *   - Reserved: 16 bytes
 *
 * [Index Table]
 *   - Feature offsets: uint64[] (8 bytes each)
 *   - Sketch offsets: uint64[] (8 bytes each)
 *
 * [Feature Data]
 *   - Serialized features (variable length)
 *
 * [Sketch Data]
 *   - Serialized sketches (variable length)
 *
 * [Shape Cache] (optional, for fast loading)
 *   - OCCT BRep shapes in binary format
 *
 * Compression: LZ4 or ZSTD for shape data
 */

struct BinaryHeader {
    char magic[4];        // "TCAD"
    uint16_t version;
    uint16_t flags;
    uint32_t featureCount;
    uint32_t sketchCount;
    uint8_t reserved[16];
};

enum class BinaryFlags : uint16_t {
    None = 0,
    Compressed = 1 << 0,
    HasShapeCache = 1 << 1,
    HasEmbeddedMesh = 1 << 2
};
```

---

## Error Handling Strategy

### Centralized Error System

```cpp
// libs/TubeCAD.Core/include/TubeCAD/Core/Error.h
#pragma once

#include <QString>
#include <QDebug>
#include <optional>
#include <variant>

namespace TubeCAD::Core {

/**
 * @brief Error categories
 */
enum class ErrorCategory {
    None,
    Geometry,       // OCCT geometry operations failed
    Constraint,     // SolveSpace constraint solving failed
    IO,             // File read/write errors
    Validation,     // Input validation errors
    Internal,       // Unexpected internal errors
    User            // User-caused errors (e.g., invalid input)
};

/**
 * @brief Error with context information
 */
class Error {
public:
    Error() = default;
    Error(ErrorCategory category, const QString& message,
          const QString& detail = QString(),
          const QString& location = QString());

    bool isError() const { return m_category != ErrorCategory::None; }
    ErrorCategory category() const { return m_category; }
    QString message() const { return m_message; }
    QString detail() const { return m_detail; }
    QString location() const { return m_location; }

    // For logging
    QString toString() const;

    // Factory methods
    static Error geometry(const QString& msg, const QString& detail = QString());
    static Error constraint(const QString& msg, const QString& detail = QString());
    static Error io(const QString& msg, const QString& detail = QString());
    static Error validation(const QString& msg, const QString& detail = QString());
    static Error internal(const QString& msg, const QString& detail = QString());
    static Error none() { return Error(); }

private:
    ErrorCategory m_category = ErrorCategory::None;
    QString m_message;
    QString m_detail;
    QString m_location;
};

/**
 * @brief Result type for operations that can fail
 *
 * Usage:
 *   Result<TopoDS_Shape> buildTube(const TubeCenterline& cl);
 *
 *   auto result = buildTube(centerline);
 *   if (result.hasValue()) {
 *       auto shape = result.value();
 *   } else {
 *       logError(result.error());
 *   }
 */
template<typename T>
class Result {
public:
    Result(T value) : m_data(std::move(value)) {}
    Result(Error error) : m_data(std::move(error)) {}

    bool hasValue() const { return std::holds_alternative<T>(m_data); }
    bool hasError() const { return std::holds_alternative<Error>(m_data); }

    const T& value() const { return std::get<T>(m_data); }
    T& value() { return std::get<T>(m_data); }

    const Error& error() const { return std::get<Error>(m_data); }

    // Convenience operators
    explicit operator bool() const { return hasValue(); }
    const T& operator*() const { return value(); }
    T& operator*() { return value(); }

private:
    std::variant<T, Error> m_data;
};

// Void result specialization
using VoidResult = Result<std::monostate>;

} // namespace TubeCAD::Core
```

### Logging Framework

```cpp
// libs/TubeCAD.Core/include/TubeCAD/Core/Logger.h
#pragma once

#include <QString>
#include <QFile>
#include <QMutex>
#include <functional>

namespace TubeCAD::Core {

enum class LogLevel {
    Trace,      // Very detailed (geometry coords, etc.)
    Debug,      // Debug info
    Info,       // Normal operations
    Warning,    // Something unexpected but recoverable
    Error,      // Operation failed
    Fatal       // Application must terminate
};

/**
 * @brief Thread-safe logger with file and console output
 */
class Logger {
public:
    static Logger& instance();

    void setLogLevel(LogLevel level);
    void setLogFile(const QString& path);
    void setConsoleEnabled(bool enabled);

    // Log methods
    void log(LogLevel level, const QString& category, const QString& message);
    void trace(const QString& category, const QString& message);
    void debug(const QString& category, const QString& message);
    void info(const QString& category, const QString& message);
    void warning(const QString& category, const QString& message);
    void error(const QString& category, const QString& message);
    void fatal(const QString& category, const QString& message);

    // Custom log handler (e.g., for crash reporting)
    using LogHandler = std::function<void(LogLevel, const QString&, const QString&)>;
    void addHandler(LogHandler handler);

private:
    Logger();
    QMutex m_mutex;
    LogLevel m_level = LogLevel::Info;
    QFile m_logFile;
    bool m_consoleEnabled = true;
    std::vector<LogHandler> m_handlers;
};

// Convenience macros
#define TLOG_TRACE(cat, msg) TubeCAD::Core::Logger::instance().trace(cat, msg)
#define TLOG_DEBUG(cat, msg) TubeCAD::Core::Logger::instance().debug(cat, msg)
#define TLOG_INFO(cat, msg)  TubeCAD::Core::Logger::instance().info(cat, msg)
#define TLOG_WARN(cat, msg)  TubeCAD::Core::Logger::instance().warning(cat, msg)
#define TLOG_ERROR(cat, msg) TubeCAD::Core::Logger::instance().error(cat, msg)

// Category constants
constexpr const char* LOG_GEOMETRY = "Geometry";
constexpr const char* LOG_SOLVER = "Solver";
constexpr const char* LOG_PARAMETRIC = "Parametric";
constexpr const char* LOG_MODEL = "Model";
constexpr const char* LOG_VIEWER = "Viewer";
constexpr const char* LOG_UI = "UI";
constexpr const char* LOG_IO = "IO";

} // namespace TubeCAD::Core
```

### Crash Recovery

```cpp
// libs/TubeCAD.Core/include/TubeCAD/Core/CrashRecovery.h
#pragma once

#include <QString>
#include <QTimer>

namespace TubeCAD::Core {

/**
 * @brief Auto-save và crash recovery system
 */
class CrashRecovery {
public:
    static CrashRecovery& instance();

    /**
     * @brief Enable auto-save with interval (ms)
     * Default: 60000 (1 minute)
     */
    void setAutoSaveInterval(int intervalMs);
    void setAutoSaveEnabled(bool enabled);

    /**
     * @brief Set recovery directory
     * Default: QStandardPaths::AppDataLocation + "/recovery"
     */
    void setRecoveryDir(const QString& path);

    /**
     * @brief Check if recovery files exist from previous crash
     */
    bool hasRecoveryFiles() const;

    /**
     * @brief List available recovery files
     */
    QStringList recoveryFiles() const;

    /**
     * @brief Recover document from crash
     */
    bool recoverDocument(const QString& recoveryPath, const QString& targetPath);

    /**
     * @brief Clear old recovery files
     */
    void clearRecoveryFiles(int olderThanDays = 7);

    /**
     * @brief Mark document for recovery (called on save)
     */
    void markForRecovery(const QString& documentPath, const QByteArray& data);

    /**
     * @brief Clear recovery mark (called on clean exit)
     */
    void clearRecoveryMark(const QString& documentPath);

signals:
    void autoSaveTriggered();
    void recoveryAvailable(const QStringList& files);

private:
    CrashRecovery();
    QTimer m_autoSaveTimer;
    QString m_recoveryDir;
    bool m_enabled = true;
};

} // namespace TubeCAD::Core
```

---

## Performance & Threading Model

### Threading Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                     MAIN THREAD (UI)                        │
│  Qt Event Loop, User Input, Rendering Commands              │
├─────────────────────────────────────────────────────────────┤
│                   RECOMPUTE THREAD                          │
│  Parametric engine, Constraint solving, Feature execution   │
├─────────────────────────────────────────────────────────────┤
│                   RENDER THREAD (VTK)                       │
│  VTK rendering, GPU operations                              │
├─────────────────────────────────────────────────────────────┤
│                  BACKGROUND WORKERS                         │
│  File I/O, Export operations, Mesh loading                  │
└─────────────────────────────────────────────────────────────┘
```

### Async Recompute Engine

```cpp
// libs/TubeCAD.Parametric/include/TubeCAD/Parametric/AsyncRecompute.h
#pragma once

#include <QObject>
#include <QThread>
#include <QFuture>
#include <QtConcurrent>
#include <atomic>

namespace TubeCAD::Parametric {

class DependencyGraph;
class IParametricObject;

/**
 * @brief Async recompute engine for non-blocking UI
 *
 * Recompute operations run on background thread.
 * Results are marshaled back to main thread via signals.
 */
class AsyncRecomputeEngine : public QObject {
    Q_OBJECT

public:
    explicit AsyncRecomputeEngine(DependencyGraph* graph, QObject* parent = nullptr);
    ~AsyncRecomputeEngine();

    /**
     * @brief Start async recompute for dirty objects
     * @return Future that resolves when recompute completes
     */
    QFuture<bool> recomputeAsync();

    /**
     * @brief Cancel ongoing recompute
     */
    void cancel();

    /**
     * @brief Check if recompute is running
     */
    bool isRunning() const { return m_running.load(); }

    /**
     * @brief Set progress callback
     */
    void setProgressCallback(std::function<void(int current, int total)> callback);

signals:
    void recomputeStarted();
    void recomputeProgress(int current, int total);
    void objectRecomputed(int objectId, bool success);
    void recomputeFinished(bool success);
    void recomputeCancelled();

private:
    bool executeRecompute();
    void reportProgress(int current, int total);

    DependencyGraph* m_graph;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_cancelled{false};
    QFuture<bool> m_future;
    std::function<void(int, int)> m_progressCallback;
};

} // namespace TubeCAD::Parametric
```

### Memory Management

```cpp
// libs/TubeCAD.Core/include/TubeCAD/Core/MemoryManager.h
#pragma once

#include <cstddef>
#include <atomic>

namespace TubeCAD::Core {

/**
 * @brief Memory usage tracking and limits
 */
class MemoryManager {
public:
    static MemoryManager& instance();

    /**
     * @brief Set memory limit for shape cache (bytes)
     * Default: 512 MB
     */
    void setShapeCacheLimit(size_t bytes);

    /**
     * @brief Set memory limit for undo stack (bytes)
     * Default: 256 MB
     */
    void setUndoStackLimit(size_t bytes);

    /**
     * @brief Get current memory usage
     */
    size_t currentUsage() const;
    size_t shapeCacheUsage() const;
    size_t undoStackUsage() const;

    /**
     * @brief Report memory allocation (for tracking)
     */
    void reportAllocation(const char* category, size_t bytes);
    void reportDeallocation(const char* category, size_t bytes);

    /**
     * @brief Trigger garbage collection when approaching limits
     */
    void collectGarbage();

    /**
     * @brief Check if we're approaching memory limits
     */
    bool isMemoryPressure() const;

private:
    MemoryManager();
    std::atomic<size_t> m_shapeCache{0};
    std::atomic<size_t> m_undoStack{0};
    size_t m_shapeCacheLimit = 512 * 1024 * 1024;  // 512 MB
    size_t m_undoStackLimit = 256 * 1024 * 1024;   // 256 MB
};

// RAII helper for tracking allocations
class ScopedAllocation {
public:
    ScopedAllocation(const char* category, size_t bytes);
    ~ScopedAllocation();
private:
    const char* m_category;
    size_t m_bytes;
};

} // namespace TubeCAD::Core
```

### Large Assembly Performance

```cpp
/**
 * @brief LOD (Level of Detail) for large assemblies
 *
 * When assembly has > 50 features:
 * - Far camera: Show bounding boxes only
 * - Medium: Show simplified mesh (decimated)
 * - Close: Show full geometry
 *
 * When assembly has > 200 features:
 * - Enable frustum culling
 * - Use octree spatial index
 * - Lazy loading of distant components
 */

class LodManager {
public:
    enum class LodLevel {
        Full,           // Full geometry
        Simplified,     // Decimated mesh
        BoundingBox,    // Only bounding box
        Hidden          // Not rendered
    };

    void setCameraDistance(double distance);
    LodLevel getLodLevel(int featureId) const;

    // Thresholds
    void setFullDetailDistance(double d);       // Default: 500mm
    void setSimplifiedDistance(double d);       // Default: 2000mm
    void setBoundingBoxDistance(double d);      // Default: 5000mm
};
```

---

## Undo/Redo System Details

### Transaction Manager Design

```cpp
// libs/TubeCAD.Parametric/include/TubeCAD/Parametric/TransactionManager.h
#pragma once

#include <QString>
#include <QObject>
#include <memory>
#include <vector>
#include <functional>

namespace TubeCAD::Parametric {

class IParametricObject;

/**
 * @brief Represents a single undoable change
 */
class IUndoableAction {
public:
    virtual ~IUndoableAction() = default;
    virtual void undo() = 0;
    virtual void redo() = 0;
    virtual QString description() const = 0;
    virtual size_t memoryUsage() const = 0;
};

/**
 * @brief Groups multiple actions into one undo step
 */
class Transaction {
public:
    explicit Transaction(const QString& name);

    void addAction(std::unique_ptr<IUndoableAction> action);
    void undo();
    void redo();

    QString name() const { return m_name; }
    size_t memoryUsage() const;
    int actionCount() const { return static_cast<int>(m_actions.size()); }

private:
    QString m_name;
    std::vector<std::unique_ptr<IUndoableAction>> m_actions;
};

/**
 * @brief Manages undo/redo stack with memory limits
 */
class TransactionManager : public QObject {
    Q_OBJECT

public:
    explicit TransactionManager(QObject* parent = nullptr);
    ~TransactionManager();

    // === Transaction API ===

    /**
     * @brief Begin a new transaction
     * All changes until commit/rollback are grouped
     */
    void beginTransaction(const QString& name);

    /**
     * @brief Commit current transaction to undo stack
     */
    void commitTransaction();

    /**
     * @brief Rollback current transaction (discard changes)
     */
    void rollbackTransaction();

    /**
     * @brief Check if in transaction
     */
    bool inTransaction() const { return m_currentTransaction != nullptr; }

    // === Record Changes ===

    /**
     * @brief Record property change
     */
    template<typename T>
    void recordPropertyChange(IParametricObject* obj, const QString& property,
                              const T& oldValue, const T& newValue);

    /**
     * @brief Record object creation
     */
    void recordObjectCreation(std::unique_ptr<IParametricObject> obj);

    /**
     * @brief Record object deletion
     */
    void recordObjectDeletion(std::unique_ptr<IParametricObject> obj);

    // === Undo/Redo ===

    bool canUndo() const { return !m_undoStack.empty(); }
    bool canRedo() const { return !m_redoStack.empty(); }

    QString undoText() const;
    QString redoText() const;

    void undo();
    void redo();

    // === Stack Management ===

    /**
     * @brief Set memory limit for undo stack
     * Oldest transactions are removed when limit exceeded
     */
    void setMemoryLimit(size_t bytes);
    size_t memoryUsage() const;

    /**
     * @brief Set max undo levels
     * Default: 100
     */
    void setMaxUndoLevels(int levels);

    /**
     * @brief Clear all undo/redo history
     */
    void clear();

signals:
    void undoAvailableChanged(bool available);
    void redoAvailableChanged(bool available);
    void transactionCommitted(const QString& name);
    void undoPerformed(const QString& name);
    void redoPerformed(const QString& name);

private:
    void trimUndoStack();

    std::unique_ptr<Transaction> m_currentTransaction;
    std::vector<std::unique_ptr<Transaction>> m_undoStack;
    std::vector<std::unique_ptr<Transaction>> m_redoStack;
    size_t m_memoryLimit = 256 * 1024 * 1024;  // 256 MB
    int m_maxUndoLevels = 100;
};

// RAII helper for transactions
class ScopedTransaction {
public:
    ScopedTransaction(TransactionManager* mgr, const QString& name);
    ~ScopedTransaction();

    void commit();
    void rollback();

private:
    TransactionManager* m_mgr;
    bool m_committed = false;
};

} // namespace TubeCAD::Parametric
```

### Undo Action Examples

```cpp
// libs/TubeCAD.Parametric/include/TubeCAD/Parametric/UndoActions.h
#pragma once

#include "TransactionManager.h"
#include <QVariant>

namespace TubeCAD::Parametric {

/**
 * @brief Property change action
 */
class PropertyChangeAction : public IUndoableAction {
public:
    PropertyChangeAction(IParametricObject* obj, const QString& property,
                         const QVariant& oldValue, const QVariant& newValue);

    void undo() override;
    void redo() override;
    QString description() const override;
    size_t memoryUsage() const override;

private:
    int m_objectId;  // Store ID, not pointer (object may be deleted)
    QString m_property;
    QVariant m_oldValue;
    QVariant m_newValue;
};

/**
 * @brief Feature creation action
 */
class FeatureCreationAction : public IUndoableAction {
public:
    explicit FeatureCreationAction(std::unique_ptr<IFeature> feature);

    void undo() override;  // Remove from document
    void redo() override;  // Add back to document
    QString description() const override;
    size_t memoryUsage() const override;

private:
    std::unique_ptr<IFeature> m_feature;
    int m_documentId;
    int m_insertIndex;
};

/**
 * @brief Point move action (for tube centerline editing)
 */
class CenterlinePointMoveAction : public IUndoableAction {
public:
    CenterlinePointMoveAction(int tubeId, int pointIndex,
                               const gp_Pnt& oldPos, const gp_Pnt& newPos);

    void undo() override;
    void redo() override;
    QString description() const override;
    size_t memoryUsage() const override;

private:
    int m_tubeId;
    int m_pointIndex;
    gp_Pnt m_oldPosition;
    gp_Pnt m_newPosition;
};

} // namespace TubeCAD::Parametric
```

### Undo Behavior During Recompute

```cpp
/**
 * @brief Handling undo when recompute fails
 *
 * Scenario: User changes parameter → Recompute fails → Undo
 *
 * Strategy:
 * 1. Before recompute: Transaction already committed
 * 2. Recompute fails: Feature marked as invalid (but undo still available)
 * 3. User can:
 *    a) Undo the change (restore previous valid state)
 *    b) Fix the parameter (try recompute again)
 *    c) Suppress the feature (exclude from model)
 *
 * Key: Never auto-undo on failure. Let user decide.
 */

void TubeFeature::setOuterDiameter(double od) {
    // Record change in transaction
    TransactionManager::instance().recordPropertyChange(
        this, "outerDiameter", m_outerDiameter, od
    );

    m_outerDiameter = od;
    markDirty();  // Will trigger recompute

    // Note: If recompute fails, feature becomes invalid
    // but the change is still in undo history
}

void RecomputeEngine::handleFailure(IParametricObject* obj, const Error& error) {
    obj->setValid(false);
    obj->setErrorMessage(error.message());

    // Emit signal so UI can show error
    emit objectRecomputeFailed(obj->id(), error);

    // DO NOT auto-undo. User can:
    // 1. Undo manually
    // 2. Fix the parameter
    // 3. Suppress the feature
}
```

---

## Task Dependencies & Critical Path

### Dependency Graph

```
Phase 0 (Migration Strategy)
├── 0.1 Existing Components Mapping
├── 0.2 Components to Remove
├── 0.3 Migration Order
├── 0.4 Backward Compatibility
├── 0.5 Feature Flag Mechanism ──┐
└── 0.6 Data Migration Plan ─────┼─→ Prerequisite for all following phases
                                 │
Phase 1 (Foundation) ────────────┘
├── 1.1 Directory Structure ──────────→ Must be first
├── 1.2 TubeCAD.Geometry ─────┬───────→ Can parallel with 1.3
├── 1.3 TubeCAD.Solver ───────┤
│   └── SolveSpace build ─────┴───────→ BLOCKER: If fails, need alternative
├── 1.4 TubeCAD.Parametric ───────────→ Depends on 1.2 (uses Geometry types)
└── 1.5 Root CMakeLists ──────────────→ Depends on all 1.x

Phase 2 (Model Layer)
├── 2.1 Sketch Entities ──────────────→ Depends on 1.2, 1.3
├── 2.2 Feature System ───────────────→ Depends on 1.4
│   └── TubeFeature ──────────────────→ Depends on existing TubeCenterline
└── 2.3 PartDocument ─────────────────→ Depends on 2.1, 2.2

Phase 3 (Viewer Layer)
├── 3.1 ViewerWidget ─────────────────→ Depends on 2.3 (needs document to display)
├── 3.2 SelectionManager ─────────────→ Can parallel with 3.1
├── 3.3 ViewerModes ──────────────────→ Depends on 3.1
├── 3.4 Sketch Tools ─────────────────→ Depends on 3.3
└── 3.5 Tube Drawing Tools ───────────→ Depends on 3.3, migrates existing code

Phase 4 (UI Layer)
├── 4.1 FeatureTreePanel ─────────────→ Depends on 2.3, 3.2
├── 4.2 PropertyPanel ────────────────→ Depends on 2.2
├── 4.3 Sketch Toolbar ───────────────→ Depends on 3.4
└── 4.4 Tube Toolbar ─────────────────→ Depends on 3.5

Phase 5 (Application)
├── 5.1 MainWindow (new) ─────────────→ Depends on all Phase 4
├── 5.2 Command System ───────────────→ Can parallel with 5.1
└── 5.3 DocumentManager ──────────────→ Depends on 2.3

Phase 6 (Assembly & Drawing)
├── 6.1 AssemblyDocument ─────────────→ Depends on 2.3
├── 6.2 Assembly Constraints ─────────→ Depends on 1.3, 6.1
└── 6.3-6.5 Drawing ──────────────────→ Depends on 6.1
```

### Critical Path

```
CRITICAL PATH (longest dependency chain):
1.1 → 1.2 → 1.4 → 2.2 → 2.3 → 3.1 → 3.3 → 3.5 → 4.4 → 5.1

PARALLEL TRACKS:
Track A (Core): 1.2 → 2.1 → 2.2 → 2.3
Track B (Solver): 1.3 → 2.1 (constraints)
Track C (Viewer): 3.1 → 3.2 → 3.3 → 3.4/3.5
```

### Risk Mitigation - Fallback Plans

```
RISK 1: SolveSpace integration fails
├── Impact: HIGH - Blocks constraint solving
├── Detection: Build errors or runtime crashes in Phase 1.3
├── Fallback:
│   ├── Option A: Use simpler constraint solver (e.g., OpenCASCADE's constraint tools)
│   ├── Option B: Implement basic constraints manually (horizontal, vertical, fixed)
│   └── Option C: Skip sketch constraints, focus on Workflow B only
└── Decision point: End of Phase 1.3

RISK 2: Migration breaks existing workflow
├── Impact: CRITICAL - Breaks current users
├── Detection: Integration tests fail after migration
├── Fallback:
│   ├── Feature flags allow rollback to old code
│   └── Parallel validation catches discrepancies
└── Decision point: Phase 0.C (Switch Over)

RISK 3: Performance degradation with parametric engine
├── Impact: MEDIUM - Slow recompute
├── Detection: Recompute > 1 second for typical project
├── Fallback:
│   ├── Disable async recompute, use on-demand rebuild
│   └── Simplify dependency tracking
└── Decision point: End of Phase 1.4
```

### Milestones Checklist

```
MILESTONE 1: Foundation Complete
☐ All libraries build successfully
☐ Basic unit tests pass
☐ SolveSpace solves simple constraint (2 lines + perpendicular)
☐ DependencyGraph handles 10+ objects

MILESTONE 2: Part Modeling Works
☐ Create PartDocument
☐ Add Sketch with circle
☐ Extrude sketch to solid
☐ TubeFeature (Workflow B) produces same output as legacy

MILESTONE 3: Interactive Editing Works
☐ ViewerWidget displays Part
☐ Selection highlights entities
☐ SketchMode allows drawing
☐ TubeDrawingMode works like legacy

MILESTONE 4: Full Application
☐ MainWindow integrates all panels
☐ File save/load works
☐ Undo/redo works
☐ Export STEP/STL works

MILESTONE 5: Assembly Support
☐ Create Assembly with 2 Parts
☐ Mate constraints work
☐ Assembly recomputes when Part changes
```

---

## Phase 1: Foundation Setup

### Task 1.1: Tạo cấu trúc thư mục mới

**Files:**
- Create: `libs/TubeCAD.Geometry/CMakeLists.txt`
- Create: `libs/TubeCAD.Solver/CMakeLists.txt`
- Create: `libs/TubeCAD.Parametric/CMakeLists.txt`
- Create: `libs/TubeCAD.Model/CMakeLists.txt`
- Create: `libs/TubeCAD.Viewer/CMakeLists.txt`
- Create: `libs/TubeCAD.UI/CMakeLists.txt`
- Create: `apps/TubeCAD/CMakeLists.txt`

**Step 1: Tạo thư mục structure**

```bash
# Geometry layer
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Curves
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Surfaces
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Solids
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Operations
mkdir -p libs/TubeCAD.Geometry/include/TubeCAD/Geometry/IO
mkdir -p libs/TubeCAD.Geometry/src

# Solver layer
mkdir -p libs/TubeCAD.Solver/include/TubeCAD/Solver/Sketch
mkdir -p libs/TubeCAD.Solver/include/TubeCAD/Solver/Assembly
mkdir -p libs/TubeCAD.Solver/src
mkdir -p libs/TubeCAD.Solver/thirdparty

# Parametric layer
mkdir -p libs/TubeCAD.Parametric/include/TubeCAD/Parametric
mkdir -p libs/TubeCAD.Parametric/src

# Model layer
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Documents
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Sketch
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Features
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Features/Tube
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Assembly
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Drawing
mkdir -p libs/TubeCAD.Model/include/TubeCAD/Model/Common
mkdir -p libs/TubeCAD.Model/src

# Viewer layer
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Core
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/TubeTools
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/FeatureTools
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Renderers
mkdir -p libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes
mkdir -p libs/TubeCAD.Viewer/src

# UI layer
mkdir -p libs/TubeCAD.UI/include/TubeCAD/UI/Panels
mkdir -p libs/TubeCAD.UI/include/TubeCAD/UI/Dialogs
mkdir -p libs/TubeCAD.UI/include/TubeCAD/UI/Widgets
mkdir -p libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars
mkdir -p libs/TubeCAD.UI/src

# App layer
mkdir -p apps/TubeCAD/include/Commands/Sketch
mkdir -p apps/TubeCAD/include/Commands/Feature
mkdir -p apps/TubeCAD/include/Commands/Tube
mkdir -p apps/TubeCAD/include/Commands/Assembly
mkdir -p apps/TubeCAD/include/Actions
mkdir -p apps/TubeCAD/include/Settings
mkdir -p apps/TubeCAD/src
mkdir -p apps/TubeCAD/resources/icons
mkdir -p apps/TubeCAD/resources/styles
mkdir -p apps/TubeCAD/resources/templates

# Tests
mkdir -p tests/Geometry
mkdir -p tests/Solver
mkdir -p tests/Parametric
mkdir -p tests/Model
mkdir -p tests/Viewer
mkdir -p tests/Integration
```

**Step 2: Commit structure**

```bash
git add libs/ apps/ tests/
git commit -m "chore: create 7-layer modular architecture structure

- TubeCAD.Geometry: OCCT wrapper layer
- TubeCAD.Solver: SolveSpace constraint solver
- TubeCAD.Parametric: Dependency graph and recompute engine
- TubeCAD.Model: Part, Assembly, Drawing documents
- TubeCAD.Viewer: VTK visualization and tools
- TubeCAD.UI: Qt panels and dialogs
- TubeCAD.App: Main application

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

### Task 1.2: Setup CMakeLists.txt cho TubeCAD.Geometry

**Files:**
- Create: `libs/TubeCAD.Geometry/CMakeLists.txt`
- Create: `libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Vector3.h`
- Create: `libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Point3.h`
- Create: `libs/TubeCAD.Geometry/src/Math/Vector3.cpp`
- Create: `libs/TubeCAD.Geometry/src/Math/Point3.cpp`

**Step 1: Viết CMakeLists.txt**

```cmake
# libs/TubeCAD.Geometry/CMakeLists.txt
cmake_minimum_required(VERSION 3.20)

project(TubeCAD.Geometry LANGUAGES CXX)

set(GEOMETRY_SOURCES
    src/Math/Vector3.cpp
    src/Math/Point3.cpp
    src/Math/Matrix4.cpp
    src/Math/Plane.cpp
    src/Curves/Line.cpp
    src/Curves/Arc.cpp
    src/Curves/Circle.cpp
    src/Solids/Box.cpp
    src/Solids/Cylinder.cpp
    src/Solids/BRepSolid.cpp
    src/Solids/TubeSweep.cpp
    src/Operations/BooleanOps.cpp
    src/Operations/FilletOps.cpp
    src/Operations/SweepOps.cpp
    src/IO/StepIO.cpp
    src/IO/StlIO.cpp
)

set(GEOMETRY_HEADERS
    include/TubeCAD/Geometry/Math/Vector3.h
    include/TubeCAD/Geometry/Math/Point3.h
    include/TubeCAD/Geometry/Math/Matrix4.h
    include/TubeCAD/Geometry/Math/Plane.h
    include/TubeCAD/Geometry/Curves/ICurve.h
    include/TubeCAD/Geometry/Curves/Line.h
    include/TubeCAD/Geometry/Curves/Arc.h
    include/TubeCAD/Geometry/Curves/Circle.h
    include/TubeCAD/Geometry/Solids/ISolid.h
    include/TubeCAD/Geometry/Solids/Box.h
    include/TubeCAD/Geometry/Solids/Cylinder.h
    include/TubeCAD/Geometry/Solids/BRepSolid.h
    include/TubeCAD/Geometry/Solids/TubeSweep.h
    include/TubeCAD/Geometry/Operations/BooleanOps.h
    include/TubeCAD/Geometry/Operations/FilletOps.h
    include/TubeCAD/Geometry/Operations/SweepOps.h
    include/TubeCAD/Geometry/IO/StepIO.h
    include/TubeCAD/Geometry/IO/StlIO.h
)

add_library(TubeCAD.Geometry STATIC ${GEOMETRY_SOURCES} ${GEOMETRY_HEADERS})

target_include_directories(TubeCAD.Geometry
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${OpenCASCADE_INCLUDE_DIR}
        ${EIGEN3_INCLUDE_DIR}
)

target_link_libraries(TubeCAD.Geometry
    PRIVATE
        TKernel TKMath TKG2d TKG3d TKGeomBase TKGeomAlgo
        TKBRep TKTopAlgo TKPrim TKShHealing TKOffset TKFillet TKBool
        TKDESTEP TKDESTL TKDEIGES TKDE TKXSBase
        Eigen3::Eigen
)

set_target_properties(TubeCAD.Geometry PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
```

**Step 2: Viết Vector3.h wrapper**

```cpp
// libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Vector3.h
#pragma once

#include <gp_Vec.hxx>
#include <cmath>

namespace TubeCAD::Geometry {

/**
 * @brief 3D Vector wrapper around gp_Vec
 *
 * Provides simpler API than raw OpenCASCADE.
 */
class Vector3 {
public:
    Vector3() : m_vec(0, 0, 0) {}
    Vector3(double x, double y, double z) : m_vec(x, y, z) {}
    explicit Vector3(const gp_Vec& vec) : m_vec(vec) {}

    // Accessors
    double x() const { return m_vec.X(); }
    double y() const { return m_vec.Y(); }
    double z() const { return m_vec.Z(); }

    void setX(double x) { m_vec.SetX(x); }
    void setY(double y) { m_vec.SetY(y); }
    void setZ(double z) { m_vec.SetZ(z); }

    // Operations
    double length() const { return m_vec.Magnitude(); }
    double lengthSquared() const { return m_vec.SquareMagnitude(); }

    Vector3 normalized() const {
        gp_Vec n = m_vec.Normalized();
        return Vector3(n);
    }

    void normalize() {
        m_vec.Normalize();
    }

    double dot(const Vector3& other) const {
        return m_vec.Dot(other.m_vec);
    }

    Vector3 cross(const Vector3& other) const {
        return Vector3(m_vec.Crossed(other.m_vec));
    }

    double angle(const Vector3& other) const {
        return m_vec.Angle(other.m_vec);
    }

    // Operators
    Vector3 operator+(const Vector3& other) const {
        return Vector3(m_vec.Added(other.m_vec));
    }

    Vector3 operator-(const Vector3& other) const {
        return Vector3(m_vec.Subtracted(other.m_vec));
    }

    Vector3 operator*(double scalar) const {
        return Vector3(m_vec.Multiplied(scalar));
    }

    Vector3 operator/(double scalar) const {
        return Vector3(m_vec.Divided(scalar));
    }

    Vector3& operator+=(const Vector3& other) {
        m_vec.Add(other.m_vec);
        return *this;
    }

    Vector3& operator-=(const Vector3& other) {
        m_vec.Subtract(other.m_vec);
        return *this;
    }

    Vector3& operator*=(double scalar) {
        m_vec.Multiply(scalar);
        return *this;
    }

    bool operator==(const Vector3& other) const {
        return m_vec.IsEqual(other.m_vec, 1e-10, 1e-10);
    }

    // OCCT interop
    const gp_Vec& toOcct() const { return m_vec; }
    gp_Vec& toOcct() { return m_vec; }

    // Static helpers
    static Vector3 unitX() { return Vector3(1, 0, 0); }
    static Vector3 unitY() { return Vector3(0, 1, 0); }
    static Vector3 unitZ() { return Vector3(0, 0, 1); }
    static Vector3 zero() { return Vector3(0, 0, 0); }

private:
    gp_Vec m_vec;
};

// Non-member operators
inline Vector3 operator*(double scalar, const Vector3& vec) {
    return vec * scalar;
}

} // namespace TubeCAD::Geometry
```

**Step 3: Viết Point3.h wrapper**

```cpp
// libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Point3.h
#pragma once

#include "Vector3.h"
#include <gp_Pnt.hxx>

namespace TubeCAD::Geometry {

/**
 * @brief 3D Point wrapper around gp_Pnt
 */
class Point3 {
public:
    Point3() : m_pnt(0, 0, 0) {}
    Point3(double x, double y, double z) : m_pnt(x, y, z) {}
    explicit Point3(const gp_Pnt& pnt) : m_pnt(pnt) {}

    // Accessors
    double x() const { return m_pnt.X(); }
    double y() const { return m_pnt.Y(); }
    double z() const { return m_pnt.Z(); }

    void setX(double x) { m_pnt.SetX(x); }
    void setY(double y) { m_pnt.SetY(y); }
    void setZ(double z) { m_pnt.SetZ(z); }

    // Operations
    double distanceTo(const Point3& other) const {
        return m_pnt.Distance(other.m_pnt);
    }

    double distanceSquaredTo(const Point3& other) const {
        return m_pnt.SquareDistance(other.m_pnt);
    }

    Point3 midpoint(const Point3& other) const {
        return Point3(
            (x() + other.x()) / 2.0,
            (y() + other.y()) / 2.0,
            (z() + other.z()) / 2.0
        );
    }

    // Point + Vector = Point
    Point3 operator+(const Vector3& vec) const {
        return Point3(m_pnt.Translated(vec.toOcct()));
    }

    Point3& operator+=(const Vector3& vec) {
        m_pnt.Translate(vec.toOcct());
        return *this;
    }

    // Point - Point = Vector
    Vector3 operator-(const Point3& other) const {
        return Vector3(
            x() - other.x(),
            y() - other.y(),
            z() - other.z()
        );
    }

    // Point - Vector = Point
    Point3 operator-(const Vector3& vec) const {
        return Point3(
            x() - vec.x(),
            y() - vec.y(),
            z() - vec.z()
        );
    }

    bool operator==(const Point3& other) const {
        return m_pnt.IsEqual(other.m_pnt, 1e-10);
    }

    // OCCT interop
    const gp_Pnt& toOcct() const { return m_pnt; }
    gp_Pnt& toOcct() { return m_pnt; }

    // Static helpers
    static Point3 origin() { return Point3(0, 0, 0); }

private:
    gp_Pnt m_pnt;
};

} // namespace TubeCAD::Geometry
```

**Step 4: Commit**

```bash
git add libs/TubeCAD.Geometry/
git commit -m "feat(geometry): add TubeCAD.Geometry library with OCCT wrappers

- Vector3: gp_Vec wrapper with simplified API
- Point3: gp_Pnt wrapper with simplified API
- CMake setup for static library

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

### Task 1.3: Integrate SolveSpace vào TubeCAD.Solver

(Giữ nguyên nội dung cũ - đã có chi tiết)

---

### Task 1.4: Setup TubeCAD.Parametric

(Giữ nguyên nội dung cũ - đã có chi tiết)

---

### Task 1.5: Update Root CMakeLists.txt

(Giữ nguyên nội dung cũ - đã có chi tiết)

---

## Phase 2: Model Layer - Sketch & Features

### Task 2.1: Implement Sketch Entities

(Giữ nguyên nội dung cũ - đã có chi tiết)

---

### Task 2.2: Implement Feature System

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/IFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/SketchBasedFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/ExtrudeFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/RevolveFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/SweepFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/FilletFeature.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Features/Tube/TubeFeature.h`

**Step 1: Viết IFeature.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Features/IFeature.h
#pragma once

#include <TubeCAD/Parametric/IParametricObject.h>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::Model {

/**
 * @brief Base interface for all features
 *
 * Features are parametric objects that produce geometry.
 */
class IFeature : public Parametric::IParametricObject {
public:
    virtual ~IFeature() = default;

    /**
     * @brief Get the output shape
     */
    virtual const TopoDS_Shape& shape() const = 0;

    /**
     * @brief Check if feature has valid output geometry
     */
    virtual bool hasShape() const = 0;

    /**
     * @brief Feature is suppressed (excluded from model)
     */
    virtual bool isSuppressed() const = 0;
    virtual void setSuppressed(bool suppressed) = 0;
};

} // namespace TubeCAD::Model
```

**Step 2: Viết TubeFeature.h (Tube-specific)**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Features/Tube/TubeFeature.h
#pragma once

#include "../IFeature.h"
#include <TubeCAD/Geometry/Solids/TubeSweep.h>
#include <QString>
#include <memory>

// Forward declarations
class TubeCenterline;

namespace TubeCAD::Model {

class Sketch;

/**
 * @brief Tube workflow state (from existing TubeState)
 */
enum class TubeState {
    DRAWING,    // Actively being drawn
    FINISHED,   // Centerline complete
    BUILT,      // Solid generated
    TRIMMED     // Intersections cut
};

/**
 * @brief Feature that creates a tube solid
 *
 * Supports two creation modes:
 * - FromSketch: 2D profile + path (Workflow A)
 * - FromCenterline: Interactive 3D drawing (Workflow B)
 */
class TubeFeature : public IFeature {
public:
    enum class CreationMode {
        FromSketch,      // Workflow A
        FromCenterline   // Workflow B (existing)
    };

    TubeFeature();
    ~TubeFeature() override;

    // === IParametricObject ===
    int id() const override { return m_id; }
    QString name() const override { return m_name; }
    void setName(const QString& name) override { m_name = name; }
    QString typeName() const override { return "TubeFeature"; }
    std::vector<int> dependencies() const override;
    bool execute() override;
    bool isValid() const override;
    QString errorMessage() const override { return m_errorMessage; }
    void markDirty() override { m_isDirty = true; }
    bool isDirty() const override { return m_isDirty; }

    // === IFeature ===
    const TopoDS_Shape& shape() const override { return m_solidShape; }
    bool hasShape() const override { return !m_solidShape.IsNull(); }
    bool isSuppressed() const override { return m_isSuppressed; }
    void setSuppressed(bool suppressed) override { m_isSuppressed = suppressed; }

    // === Tube Parameters ===
    double outerDiameter() const { return m_outerDiameter; }
    void setOuterDiameter(double od);

    double wallThickness() const { return m_wallThickness; }
    void setWallThickness(double wt);

    // === Creation Mode ===
    CreationMode creationMode() const { return m_creationMode; }

    // Mode A: From Sketch
    void setProfileSketch(Sketch* profile);
    void setPathSketch(Sketch* path);
    Sketch* profileSketch() const { return m_profileSketch; }
    Sketch* pathSketch() const { return m_pathSketch; }

    // Mode B: From Centerline (3D interactive - EXISTING WORKFLOW)
    void setCenterline(TubeCenterline* centerline);
    TubeCenterline* centerline() const { return m_centerline; }

    // === Tube State ===
    TubeState state() const { return m_state; }
    void setState(TubeState state);

    // === Trimmed Shape (for intersections) ===
    const TopoDS_Shape& trimmedShape() const { return m_trimmedShape; }
    void setTrimmedShape(const TopoDS_Shape& shape);
    bool hasTrimmedShape() const { return !m_trimmedShape.IsNull(); }

    // === Part Number (for BOM) ===
    QString partNumber() const { return m_partNumber; }
    void setPartNumber(const QString& pn) { m_partNumber = pn; }

private:
    bool executeFromSketch();
    bool executeFromCenterline();

    int m_id;
    QString m_name;
    QString m_partNumber;
    QString m_errorMessage;
    bool m_isDirty = true;
    bool m_isSuppressed = false;

    CreationMode m_creationMode = CreationMode::FromCenterline;

    // Mode A
    Sketch* m_profileSketch = nullptr;
    Sketch* m_pathSketch = nullptr;

    // Mode B
    TubeCenterline* m_centerline = nullptr;

    // Parameters
    double m_outerDiameter = 50.8;  // 2" default
    double m_wallThickness = 3.0;

    // State
    TubeState m_state = TubeState::DRAWING;

    // Output
    TopoDS_Shape m_solidShape;
    TopoDS_Shape m_trimmedShape;

    static int s_nextId;
};

} // namespace TubeCAD::Model
```

**Step 3: Commit**

```bash
git add libs/TubeCAD.Model/
git commit -m "feat(model): add Feature system with TubeFeature

- IFeature: Base interface for all features
- TubeFeature: Tube creation with dual workflow support
  - FromSketch: 2D profile + path
  - FromCenterline: Interactive 3D drawing (existing workflow)
- TubeState: Workflow state machine

Co-Authored-By: Claude <noreply@anthropic.com>"
```

---

### Task 2.3: Implement PartDocument

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/IDocument.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.h`

**Step 1: Viết IDocument.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/IDocument.h
#pragma once

#include <QString>
#include <QObject>

namespace TubeCAD::Model {

/**
 * @brief Document type enumeration
 */
enum class DocumentType {
    Part,
    Assembly,
    Drawing
};

/**
 * @brief Base interface for all documents
 */
class IDocument : public QObject {
    Q_OBJECT

public:
    explicit IDocument(QObject* parent = nullptr) : QObject(parent) {}
    virtual ~IDocument() = default;

    virtual DocumentType type() const = 0;
    virtual QString typeName() const = 0;

    virtual QString name() const = 0;
    virtual void setName(const QString& name) = 0;

    virtual QString filePath() const = 0;
    virtual void setFilePath(const QString& path) = 0;

    virtual bool isModified() const = 0;
    virtual void setModified(bool modified) = 0;

    virtual bool save() = 0;
    virtual bool saveAs(const QString& path) = 0;
    virtual bool load(const QString& path) = 0;

    virtual bool exportSTEP(const QString& path) const = 0;
    virtual bool exportSTL(const QString& path) const = 0;

signals:
    void modified();
    void saved();
    void loaded();
    void nameChanged(const QString& name);
};

} // namespace TubeCAD::Model
```

**Step 2: Viết PartDocument.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.h
#pragma once

#include "IDocument.h"
#include <TubeCAD/Parametric/DependencyGraph.h>
#include <TubeCAD/Parametric/RecomputeEngine.h>
#include <vector>
#include <memory>

namespace TubeCAD::Model {

class IFeature;
class Sketch;
class TubeFeature;

/**
 * @brief Part document - contains features that build a single part
 *
 * Manages:
 * - Feature tree (ordered list of features)
 * - Dependency graph
 * - Recompute engine
 * - Combined output shape
 */
class PartDocument : public IDocument {
    Q_OBJECT

public:
    explicit PartDocument(QObject* parent = nullptr);
    ~PartDocument() override;

    // === IDocument ===
    DocumentType type() const override { return DocumentType::Part; }
    QString typeName() const override { return "Part"; }

    QString name() const override { return m_name; }
    void setName(const QString& name) override;

    QString filePath() const override { return m_filePath; }
    void setFilePath(const QString& path) override { m_filePath = path; }

    bool isModified() const override { return m_isModified; }
    void setModified(bool modified) override;

    bool save() override;
    bool saveAs(const QString& path) override;
    bool load(const QString& path) override;

    bool exportSTEP(const QString& path) const override;
    bool exportSTL(const QString& path) const override;

    // === Feature Management ===

    /**
     * @brief Add a feature to the document
     */
    void addFeature(std::unique_ptr<IFeature> feature);

    /**
     * @brief Remove a feature by ID
     */
    bool removeFeature(int featureId);

    /**
     * @brief Get feature by ID
     */
    IFeature* feature(int id) const;

    /**
     * @brief Get all features (ordered)
     */
    const std::vector<std::unique_ptr<IFeature>>& features() const { return m_features; }

    /**
     * @brief Get feature count
     */
    int featureCount() const { return static_cast<int>(m_features.size()); }

    // === Tube-Specific (for RollCageProject compatibility) ===

    /**
     * @brief Add a new tube feature
     */
    TubeFeature* addTube(const QString& name);

    /**
     * @brief Get all tube features
     */
    std::vector<TubeFeature*> tubeFeatures() const;

    /**
     * @brief Build all tube solids
     */
    bool buildAllTubes();

    // === Sketch Management ===

    /**
     * @brief Add a sketch on a plane
     */
    Sketch* addSketch(const Geometry::Plane& plane);

    /**
     * @brief Get all sketches
     */
    std::vector<Sketch*> sketches() const;

    // === Recompute ===

    /**
     * @brief Recompute all dirty features
     */
    void recompute();

    /**
     * @brief Force recompute all features
     */
    void rebuild();

    // === Combined Shape ===

    /**
     * @brief Get combined shape of all features
     */
    const TopoDS_Shape& shape() const { return m_combinedShape; }

signals:
    void featureAdded(int featureId);
    void featureRemoved(int featureId);
    void featureModified(int featureId);
    void recomputeStarted();
    void recomputeFinished();

private:
    void updateCombinedShape();

    QString m_name;
    QString m_filePath;
    bool m_isModified = false;

    std::vector<std::unique_ptr<IFeature>> m_features;
    std::vector<std::unique_ptr<Sketch>> m_sketches;

    std::unique_ptr<Parametric::DependencyGraph> m_dependencyGraph;
    std::unique_ptr<Parametric::RecomputeEngine> m_recomputeEngine;

    TopoDS_Shape m_combinedShape;
};

} // namespace TubeCAD::Model
```

---

## Phase 3: Viewer Layer (EXPANDED)

### Task 3.1: Implement ViewerWidget

**Files:**
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Core/ViewerWidget.h`
- Create: `libs/TubeCAD.Viewer/src/Core/ViewerWidget.cpp`

**Key responsibilities:**
- VTK render window integration
- Camera controls
- Mode switching (Normal, Sketch, TubeDrawing)
- Picking support

**Step 1: Viết ViewerWidget.h**

```cpp
// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Core/ViewerWidget.h
#pragma once

#include <QWidget>
#include <QVTKOpenGLNativeWidget.h>
#include <vtkSmartPointer.h>
#include <vtkRenderer.h>
#include <vtkRenderWindow.h>
#include <memory>

class vtkActor;
class vtkInteractorStyle;

namespace TubeCAD::Model {
class IDocument;
class PartDocument;
}

namespace TubeCAD::Viewer {

class IViewerMode;
class SelectionManager;
class FeatureRenderer;

/**
 * @brief Main 3D viewer widget
 *
 * Wraps VTK rendering with Qt integration.
 * Supports multiple interaction modes.
 */
class ViewerWidget : public QVTKOpenGLNativeWidget {
    Q_OBJECT

public:
    explicit ViewerWidget(QWidget* parent = nullptr);
    ~ViewerWidget() override;

    // === Document ===

    /**
     * @brief Set the document to display
     */
    void setDocument(Model::PartDocument* document);
    Model::PartDocument* document() const { return m_document; }

    // === Renderer Access ===

    vtkRenderer* renderer() const { return m_renderer; }
    vtkRenderWindow* renderWindow() const;

    // === Mode Management ===

    enum class ViewerModeType {
        Normal,         // Pan, zoom, rotate
        Sketch,         // 2D sketch editing
        TubeDrawing,    // 3D tube centerline drawing
        PointEdit       // Edit existing centerline points
    };

    /**
     * @brief Switch to a different interaction mode
     */
    void setMode(ViewerModeType mode);
    ViewerModeType currentMode() const { return m_currentModeType; }
    IViewerMode* currentModeObject() const { return m_currentMode; }

    // === Camera ===

    void resetCamera();
    void setViewFront();
    void setViewBack();
    void setViewLeft();
    void setViewRight();
    void setViewTop();
    void setViewBottom();
    void setViewIsometric();

    /**
     * @brief Fit all visible geometry in view
     */
    void fitAll();

    /**
     * @brief Fit selected objects in view
     */
    void fitSelected();

    // === Picking ===

    /**
     * @brief Pick point on mesh at screen coordinates
     * @return World coordinates or nullopt if no hit
     */
    std::optional<gp_Pnt> pickPointOnMesh(int screenX, int screenY);

    /**
     * @brief Pick feature at screen coordinates
     * @return Feature ID or -1 if no hit
     */
    int pickFeature(int screenX, int screenY);

    // === Display ===

    /**
     * @brief Show/hide reference mesh
     */
    void setMeshVisible(bool visible);
    bool isMeshVisible() const;

    /**
     * @brief Show/hide datum planes
     */
    void setDatumVisible(bool visible);
    bool isDatumVisible() const;

    /**
     * @brief Show/hide origin axes
     */
    void setOriginVisible(bool visible);
    bool isOriginVisible() const;

    /**
     * @brief Refresh the view
     */
    void refresh();

    // === Selection ===

    SelectionManager* selectionManager() const { return m_selectionManager.get(); }

signals:
    void modeChanged(ViewerModeType mode);
    void pickCompleted(const gp_Pnt& point);
    void featurePicked(int featureId);
    void viewChanged();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void setupRenderer();
    void setupInteractor();
    void createModes();
    void updateDocumentDisplay();

    Model::PartDocument* m_document = nullptr;

    vtkSmartPointer<vtkRenderer> m_renderer;
    vtkSmartPointer<vtkInteractorStyle> m_interactorStyle;

    std::unique_ptr<SelectionManager> m_selectionManager;
    std::unique_ptr<FeatureRenderer> m_featureRenderer;

    // Modes
    ViewerModeType m_currentModeType = ViewerModeType::Normal;
    IViewerMode* m_currentMode = nullptr;
    std::unique_ptr<IViewerMode> m_normalMode;
    std::unique_ptr<IViewerMode> m_sketchMode;
    std::unique_ptr<IViewerMode> m_tubeDrawingMode;
    std::unique_ptr<IViewerMode> m_pointEditMode;

    // Visibility flags
    bool m_meshVisible = true;
    bool m_datumVisible = true;
    bool m_originVisible = true;
};

} // namespace TubeCAD::Viewer
```

**Step 2: Viết ViewerWidget.cpp (partial)**

```cpp
// libs/TubeCAD.Viewer/src/Core/ViewerWidget.cpp

#include <TubeCAD/Viewer/Core/ViewerWidget.h>
#include <TubeCAD/Viewer/Selection/SelectionManager.h>
#include <TubeCAD/Viewer/Modes/NormalMode.h>
#include <TubeCAD/Viewer/Modes/SketchMode.h>
#include <TubeCAD/Viewer/Modes/TubeDrawingMode.h>

#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkCellPicker.h>
#include <vtkCamera.h>

namespace TubeCAD::Viewer {

ViewerWidget::ViewerWidget(QWidget* parent)
    : QVTKOpenGLNativeWidget(parent)
{
    setupRenderer();
    setupInteractor();
    createModes();

    m_selectionManager = std::make_unique<SelectionManager>(m_renderer);

    // Start in normal mode
    setMode(ViewerModeType::Normal);
}

ViewerWidget::~ViewerWidget() = default;

void ViewerWidget::setupRenderer() {
    auto renWin = vtkSmartPointer<vtkGenericOpenGLRenderWindow>::New();
    setRenderWindow(renWin);

    m_renderer = vtkSmartPointer<vtkRenderer>::New();
    m_renderer->SetBackground(0.2, 0.2, 0.2);  // Dark gray background
    m_renderer->SetBackground2(0.4, 0.4, 0.4);
    m_renderer->GradientBackgroundOn();

    renWin->AddRenderer(m_renderer);
}

void ViewerWidget::setupInteractor() {
    m_interactorStyle = vtkSmartPointer<vtkInteractorStyleTrackballCamera>::New();
    renderWindow()->GetInteractor()->SetInteractorStyle(m_interactorStyle);
}

void ViewerWidget::createModes() {
    m_normalMode = std::make_unique<NormalMode>(this);
    m_sketchMode = std::make_unique<SketchMode>(this);
    m_tubeDrawingMode = std::make_unique<TubeDrawingMode>(this);
    m_pointEditMode = std::make_unique<PointEditMode>(this);
}

void ViewerWidget::setMode(ViewerModeType mode) {
    if (m_currentMode) {
        m_currentMode->deactivate();
    }

    m_currentModeType = mode;

    switch (mode) {
        case ViewerModeType::Normal:
            m_currentMode = m_normalMode.get();
            break;
        case ViewerModeType::Sketch:
            m_currentMode = m_sketchMode.get();
            break;
        case ViewerModeType::TubeDrawing:
            m_currentMode = m_tubeDrawingMode.get();
            break;
        case ViewerModeType::PointEdit:
            m_currentMode = m_pointEditMode.get();
            break;
    }

    if (m_currentMode) {
        m_currentMode->activate();
    }

    emit modeChanged(mode);
}

void ViewerWidget::setDocument(Model::PartDocument* document) {
    m_document = document;
    updateDocumentDisplay();

    // Connect to document signals
    if (m_document) {
        connect(m_document, &Model::PartDocument::featureModified,
                this, &ViewerWidget::updateDocumentDisplay);
        connect(m_document, &Model::PartDocument::recomputeFinished,
                this, &ViewerWidget::updateDocumentDisplay);
    }
}

std::optional<gp_Pnt> ViewerWidget::pickPointOnMesh(int screenX, int screenY) {
    auto picker = vtkSmartPointer<vtkCellPicker>::New();
    picker->SetTolerance(0.005);

    if (picker->Pick(screenX, screenY, 0, m_renderer)) {
        double* pos = picker->GetPickPosition();
        return gp_Pnt(pos[0], pos[1], pos[2]);
    }

    return std::nullopt;
}

// Camera methods
void ViewerWidget::resetCamera() {
    m_renderer->ResetCamera();
    refresh();
}

void ViewerWidget::setViewFront() {
    auto camera = m_renderer->GetActiveCamera();
    camera->SetPosition(0, -1000, 0);
    camera->SetFocalPoint(0, 0, 0);
    camera->SetViewUp(0, 0, 1);
    resetCamera();
}

void ViewerWidget::setViewIsometric() {
    auto camera = m_renderer->GetActiveCamera();
    camera->SetPosition(1000, -1000, 1000);
    camera->SetFocalPoint(0, 0, 0);
    camera->SetViewUp(0, 0, 1);
    resetCamera();
}

void ViewerWidget::refresh() {
    renderWindow()->Render();
}

// Event forwarding to current mode
void ViewerWidget::mousePressEvent(QMouseEvent* event) {
    if (m_currentMode) {
        m_currentMode->onMousePress(event->x(), event->y(), event->button());
    }
    QVTKOpenGLNativeWidget::mousePressEvent(event);
}

void ViewerWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_currentMode) {
        m_currentMode->onMouseMove(event->x(), event->y());
    }
    QVTKOpenGLNativeWidget::mouseMoveEvent(event);
}

void ViewerWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (m_currentMode) {
        m_currentMode->onMouseRelease(event->x(), event->y(), event->button());
    }
    QVTKOpenGLNativeWidget::mouseReleaseEvent(event);
}

void ViewerWidget::keyPressEvent(QKeyEvent* event) {
    if (m_currentMode) {
        m_currentMode->onKeyPress(event->key());
    }
    QVTKOpenGLNativeWidget::keyPressEvent(event);
}

} // namespace TubeCAD::Viewer
```

### Task 3.2: Implement SelectionManager

**Files:**
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionManager.h`
- Create: `libs/TubeCAD.Viewer/src/Selection/SelectionManager.cpp`

**Key responsibilities:**
- Entity selection (vertex, edge, face, solid)
- Multi-selection support
- Selection highlighting

**Step 1: Viết SelectionManager.h**

```cpp
// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionManager.h
#pragma once

#include <QObject>
#include <vtkSmartPointer.h>
#include <set>
#include <optional>

class vtkRenderer;
class vtkActor;

namespace TubeCAD::Viewer {

/**
 * @brief Types of selectable entities
 */
enum class SelectionType {
    None,
    Vertex,
    Edge,
    Face,
    Feature,    // Entire tube/feature
    Point       // Centerline point
};

/**
 * @brief Represents a single selection
 */
struct SelectionInfo {
    SelectionType type = SelectionType::None;
    int featureId = -1;
    int entityIndex = -1;   // Vertex/edge/face index within feature
    int pointIndex = -1;    // For centerline point selection
    gp_Pnt worldPosition;   // Pick position in world coords
};

/**
 * @brief Manages entity selection and highlighting
 */
class SelectionManager : public QObject {
    Q_OBJECT

public:
    explicit SelectionManager(vtkRenderer* renderer, QObject* parent = nullptr);
    ~SelectionManager();

    // === Selection Mode ===

    /**
     * @brief Set what type of entities can be selected
     */
    void setSelectionFilter(SelectionType filter);
    SelectionType selectionFilter() const { return m_filter; }

    /**
     * @brief Enable/disable multi-selection (Ctrl+click)
     */
    void setMultiSelectEnabled(bool enabled);
    bool isMultiSelectEnabled() const { return m_multiSelect; }

    // === Selection Operations ===

    /**
     * @brief Select entity at screen position
     * @param screenX, screenY Screen coordinates
     * @param add If true, add to selection; if false, replace selection
     */
    void selectAt(int screenX, int screenY, bool add = false);

    /**
     * @brief Add a feature to selection
     */
    void select(int featureId);

    /**
     * @brief Add a specific entity to selection
     */
    void select(const SelectionInfo& info);

    /**
     * @brief Remove from selection
     */
    void deselect(int featureId);

    /**
     * @brief Clear all selections
     */
    void clearSelection();

    /**
     * @brief Toggle selection state
     */
    void toggleSelection(int featureId);

    // === Query ===

    /**
     * @brief Check if anything is selected
     */
    bool hasSelection() const { return !m_selectedFeatures.empty(); }

    /**
     * @brief Get selected feature IDs
     */
    std::set<int> selectedFeatures() const { return m_selectedFeatures; }

    /**
     * @brief Get first selected feature
     */
    std::optional<int> firstSelectedFeature() const;

    /**
     * @brief Check if feature is selected
     */
    bool isSelected(int featureId) const;

    /**
     * @brief Get detailed selection info for all selected items
     */
    std::vector<SelectionInfo> selectionInfos() const { return m_selectionInfos; }

    // === Highlighting ===

    /**
     * @brief Set highlight color for selected entities
     */
    void setSelectionColor(double r, double g, double b);

    /**
     * @brief Set highlight color for hovered entity (pre-selection)
     */
    void setPreselectionColor(double r, double g, double b);

    /**
     * @brief Update preselection highlight at position (for hover)
     */
    void updatePreselection(int screenX, int screenY);

    /**
     * @brief Clear preselection highlight
     */
    void clearPreselection();

signals:
    void selectionChanged();
    void preselectionChanged(int featureId);

private:
    void updateHighlighting();
    void highlightActor(vtkActor* actor, bool selected);
    vtkActor* findActorForFeature(int featureId);

    vtkRenderer* m_renderer;

    SelectionType m_filter = SelectionType::Feature;
    bool m_multiSelect = false;

    std::set<int> m_selectedFeatures;
    std::vector<SelectionInfo> m_selectionInfos;
    int m_preselectedFeature = -1;

    // Colors
    double m_selectionColor[3] = {0.0, 0.8, 0.0};   // Green
    double m_preselectionColor[3] = {0.8, 0.8, 0.0}; // Yellow

    // Original colors for restoration
    std::map<vtkActor*, std::array<double, 3>> m_originalColors;
};

} // namespace TubeCAD::Viewer
```

### Task 3.3: Implement ViewerModes

**Files:**
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/IViewerMode.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/NormalMode.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/SketchMode.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/TubeDrawingMode.h`

```cpp
// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Modes/IViewerMode.h
#pragma once

#include <QObject>

class vtkRenderWindowInteractor;

namespace TubeCAD::Viewer {

/**
 * @brief Base interface for viewer interaction modes
 */
class IViewerMode : public QObject {
    Q_OBJECT

public:
    explicit IViewerMode(QObject* parent = nullptr) : QObject(parent) {}
    virtual ~IViewerMode() = default;

    virtual QString name() const = 0;

    virtual void activate() = 0;
    virtual void deactivate() = 0;

    virtual void onMousePress(int x, int y, Qt::MouseButton button) = 0;
    virtual void onMouseMove(int x, int y) = 0;
    virtual void onMouseRelease(int x, int y, Qt::MouseButton button) = 0;
    virtual void onKeyPress(int key) = 0;

signals:
    void modeCompleted();
    void modeCancelled();
};

} // namespace TubeCAD::Viewer
```

### Task 3.4: Implement Sketch Tools

**Files:**
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools/ISketchTool.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools/LineTool.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools/CircleTool.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/SketchTools/ArcTool.h`

### Task 3.5: Implement Tube Drawing Tools (EXISTING WORKFLOW)

**Files:**
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/TubeTools/TubeDrawingTool.h`
- Create: `libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/TubeTools/PointEditTool.h`

```cpp
// libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Tools/TubeTools/TubeDrawingTool.h
#pragma once

#include "../ITool.h"

namespace TubeCAD::Viewer {

/**
 * @brief Tool for interactive tube centerline drawing
 *
 * This implements Workflow B - the existing 3D tube drawing workflow.
 *
 * Usage:
 * 1. First click: Place anchor point on mesh
 * 2. Subsequent clicks: Add FIXED points
 * 3. Mouse move: Preview flexible point position
 * 4. Enter/Double-click: Finish centerline
 * 5. Escape: Cancel
 */
class TubeDrawingTool : public ITool {
    Q_OBJECT

public:
    explicit TubeDrawingTool(QObject* parent = nullptr);

    QString name() const override { return "Tube Drawing"; }

    void activate() override;
    void deactivate() override;

    void onMousePress(int x, int y, Qt::MouseButton button) override;
    void onMouseMove(int x, int y) override;
    void onMouseRelease(int x, int y, Qt::MouseButton button) override;
    void onKeyPress(int key) override;

    // === Tube Parameters ===
    void setOuterDiameter(double od);
    void setDefaultBendRadius(double radius);
    void setAutoArcEnabled(bool enabled);

signals:
    void anchorPlaced(const gp_Pnt& position);
    void pointAdded(int index, const gp_Pnt& position);
    void pointMoved(int index, const gp_Pnt& position);
    void centerlineCompleted();
    void bendRadiusRequired(int pointIndex, double angle);

private:
    class Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace TubeCAD::Viewer
```

---

## Phase 4: UI Layer (EXPANDED)

### Task 4.1: Implement FeatureTreePanel

**Files:**
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Panels/FeatureTreePanel.h`
- Create: `libs/TubeCAD.UI/src/Panels/FeatureTreePanel.cpp`

**Key features:**
- Tree view of all features
- Drag & drop reordering
- Context menu (edit, delete, suppress)
- Icons for feature types

**Step 1: Viết FeatureTreePanel.h**

```cpp
// libs/TubeCAD.UI/include/TubeCAD/UI/Panels/FeatureTreePanel.h
#pragma once

#include <QDockWidget>
#include <QTreeView>
#include <QStandardItemModel>
#include <memory>

namespace TubeCAD::Model {
class PartDocument;
class IFeature;
}

namespace TubeCAD::UI {

/**
 * @brief Feature tree panel showing document structure
 *
 * Displays:
 * - Document root
 *   - Origin (XY, XZ, YZ planes)
 *   - Sketches
 *   - Features (tubes, extrudes, etc.)
 */
class FeatureTreePanel : public QDockWidget {
    Q_OBJECT

public:
    explicit FeatureTreePanel(QWidget* parent = nullptr);
    ~FeatureTreePanel();

    /**
     * @brief Set the document to display
     */
    void setDocument(Model::PartDocument* document);

    /**
     * @brief Get currently selected feature ID
     * @return Feature ID or -1 if none selected
     */
    int selectedFeatureId() const;

    /**
     * @brief Select feature in tree
     */
    void selectFeature(int featureId);

signals:
    void featureSelected(int featureId);
    void featureDoubleClicked(int featureId);
    void featureContextMenu(int featureId, const QPoint& globalPos);

    // Edit requests
    void editFeatureRequested(int featureId);
    void deleteFeatureRequested(int featureId);
    void suppressFeatureRequested(int featureId, bool suppress);
    void renameFeatureRequested(int featureId, const QString& newName);

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;

private slots:
    void onSelectionChanged();
    void onItemDoubleClicked(const QModelIndex& index);
    void onDocumentChanged();

private:
    void setupUI();
    void rebuildTree();
    void addFeatureItem(Model::IFeature* feature, QStandardItem* parent);
    QIcon iconForFeature(Model::IFeature* feature) const;
    QString displayNameForFeature(Model::IFeature* feature) const;

    QTreeView* m_treeView;
    QStandardItemModel* m_model;
    Model::PartDocument* m_document = nullptr;

    // Item roles for storing data
    static constexpr int FeatureIdRole = Qt::UserRole + 1;
    static constexpr int FeatureTypeRole = Qt::UserRole + 2;
};

} // namespace TubeCAD::UI
```

**Step 2: Viết FeatureTreePanel.cpp (partial)**

```cpp
// libs/TubeCAD.UI/src/Panels/FeatureTreePanel.cpp

#include <TubeCAD/UI/Panels/FeatureTreePanel.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/Tube/TubeFeature.h>

#include <QVBoxLayout>
#include <QMenu>
#include <QAction>
#include <QInputDialog>

namespace TubeCAD::UI {

FeatureTreePanel::FeatureTreePanel(QWidget* parent)
    : QDockWidget(tr("Feature Tree"), parent)
{
    setupUI();
}

FeatureTreePanel::~FeatureTreePanel() = default;

void FeatureTreePanel::setupUI() {
    auto* widget = new QWidget(this);
    auto* layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);

    m_treeView = new QTreeView(widget);
    m_treeView->setHeaderHidden(true);
    m_treeView->setContextMenuPolicy(Qt::DefaultContextMenu);
    m_treeView->setDragEnabled(true);
    m_treeView->setAcceptDrops(true);
    m_treeView->setDropIndicatorShown(true);
    m_treeView->setDragDropMode(QAbstractItemView::InternalMove);

    m_model = new QStandardItemModel(this);
    m_treeView->setModel(m_model);

    layout->addWidget(m_treeView);
    setWidget(widget);

    // Connections
    connect(m_treeView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &FeatureTreePanel::onSelectionChanged);
    connect(m_treeView, &QTreeView::doubleClicked,
            this, &FeatureTreePanel::onItemDoubleClicked);
}

void FeatureTreePanel::setDocument(Model::PartDocument* document) {
    if (m_document) {
        disconnect(m_document, nullptr, this, nullptr);
    }

    m_document = document;

    if (m_document) {
        connect(m_document, &Model::PartDocument::featureAdded,
                this, &FeatureTreePanel::onDocumentChanged);
        connect(m_document, &Model::PartDocument::featureRemoved,
                this, &FeatureTreePanel::onDocumentChanged);
        connect(m_document, &Model::PartDocument::featureModified,
                this, &FeatureTreePanel::onDocumentChanged);
    }

    rebuildTree();
}

void FeatureTreePanel::rebuildTree() {
    m_model->clear();

    if (!m_document) return;

    // Root item
    auto* root = new QStandardItem(QIcon(":/icons/part.png"), m_document->name());
    m_model->appendRow(root);

    // Origin group
    auto* origin = new QStandardItem(QIcon(":/icons/origin.png"), tr("Origin"));
    root->appendRow(origin);

    auto* xyPlane = new QStandardItem(QIcon(":/icons/plane.png"), tr("XY Plane"));
    auto* xzPlane = new QStandardItem(QIcon(":/icons/plane.png"), tr("XZ Plane"));
    auto* yzPlane = new QStandardItem(QIcon(":/icons/plane.png"), tr("YZ Plane"));
    origin->appendRow(xyPlane);
    origin->appendRow(xzPlane);
    origin->appendRow(yzPlane);

    // Features
    for (const auto& feature : m_document->features()) {
        addFeatureItem(feature.get(), root);
    }

    m_treeView->expandAll();
}

void FeatureTreePanel::addFeatureItem(Model::IFeature* feature, QStandardItem* parent) {
    auto* item = new QStandardItem(
        iconForFeature(feature),
        displayNameForFeature(feature)
    );

    item->setData(feature->id(), FeatureIdRole);
    item->setData(feature->typeName(), FeatureTypeRole);

    // Gray out suppressed features
    if (feature->isSuppressed()) {
        item->setForeground(Qt::gray);
        item->setIcon(QIcon(":/icons/suppressed.png"));
    }

    // Show error indicator for invalid features
    if (!feature->isValid()) {
        item->setForeground(Qt::red);
        item->setToolTip(feature->errorMessage());
    }

    parent->appendRow(item);
}

void FeatureTreePanel::contextMenuEvent(QContextMenuEvent* event) {
    QModelIndex index = m_treeView->indexAt(m_treeView->viewport()->mapFromGlobal(event->globalPos()));

    if (!index.isValid()) return;

    int featureId = index.data(FeatureIdRole).toInt();
    if (featureId <= 0) return;

    QMenu menu(this);

    auto* editAction = menu.addAction(QIcon(":/icons/edit.png"), tr("Edit"));
    connect(editAction, &QAction::triggered, [this, featureId]() {
        emit editFeatureRequested(featureId);
    });

    auto* renameAction = menu.addAction(tr("Rename"));
    connect(renameAction, &QAction::triggered, [this, featureId, index]() {
        bool ok;
        QString newName = QInputDialog::getText(this, tr("Rename Feature"),
            tr("New name:"), QLineEdit::Normal, index.data().toString(), &ok);
        if (ok && !newName.isEmpty()) {
            emit renameFeatureRequested(featureId, newName);
        }
    });

    menu.addSeparator();

    auto* suppressAction = menu.addAction(tr("Suppress"));
    suppressAction->setCheckable(true);
    // Check current state from model
    connect(suppressAction, &QAction::triggered, [this, featureId](bool checked) {
        emit suppressFeatureRequested(featureId, checked);
    });

    menu.addSeparator();

    auto* deleteAction = menu.addAction(QIcon(":/icons/delete.png"), tr("Delete"));
    connect(deleteAction, &QAction::triggered, [this, featureId]() {
        emit deleteFeatureRequested(featureId);
    });

    menu.exec(event->globalPos());
}

QIcon FeatureTreePanel::iconForFeature(Model::IFeature* feature) const {
    QString typeName = feature->typeName();

    if (typeName == "TubeFeature") {
        return QIcon(":/icons/tube.png");
    } else if (typeName == "ExtrudeFeature") {
        return QIcon(":/icons/extrude.png");
    } else if (typeName == "Sketch") {
        return QIcon(":/icons/sketch.png");
    }

    return QIcon(":/icons/feature.png");
}

QString FeatureTreePanel::displayNameForFeature(Model::IFeature* feature) const {
    QString name = feature->name();

    // Append state indicator for tubes
    if (auto* tube = dynamic_cast<Model::TubeFeature*>(feature)) {
        switch (tube->state()) {
            case Model::TubeState::DRAWING:
                name += tr(" (Drawing)");
                break;
            case Model::TubeState::FINISHED:
                name += tr(" (Finished)");
                break;
            case Model::TubeState::BUILT:
                break;  // Normal state, no indicator
            case Model::TubeState::TRIMMED:
                name += tr(" (Trimmed)");
                break;
        }
    }

    return name;
}

} // namespace TubeCAD::UI
```

### Task 4.2: Implement PropertyPanel

**Files:**
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Panels/PropertyPanel.h`
- Create: `libs/TubeCAD.UI/src/Panels/PropertyPanel.cpp`

**Key features:**
- Dynamic property editing
- Support for different feature types
- Tube parameters (OD, wall, bend radius)
- Constraint editing for sketches

**Step 1: Viết PropertyPanel.h**

```cpp
// libs/TubeCAD.UI/include/TubeCAD/UI/Panels/PropertyPanel.h
#pragma once

#include <QDockWidget>
#include <QFormLayout>
#include <QScrollArea>
#include <memory>
#include <functional>

namespace TubeCAD::Model {
class IFeature;
class TubeFeature;
class Sketch;
}

namespace TubeCAD::UI {

/**
 * @brief Property panel for editing selected feature
 *
 * Dynamically shows relevant properties based on feature type.
 */
class PropertyPanel : public QDockWidget {
    Q_OBJECT

public:
    explicit PropertyPanel(QWidget* parent = nullptr);
    ~PropertyPanel();

    /**
     * @brief Set the feature to edit
     * @param feature Feature to edit, or nullptr to clear
     */
    void setFeature(Model::IFeature* feature);

    /**
     * @brief Clear the panel
     */
    void clear();

signals:
    void propertyChanged(int featureId, const QString& property, const QVariant& value);

private:
    void setupUI();
    void buildPropertiesForTube(Model::TubeFeature* tube);
    void buildPropertiesForSketch(Model::Sketch* sketch);
    void buildGenericProperties(Model::IFeature* feature);

    // Helper to add property row
    template<typename T>
    void addProperty(const QString& label, T value,
                     std::function<void(T)> onChange);

    void addDoubleProperty(const QString& label, double value,
                           double min, double max, double step,
                           std::function<void(double)> onChange);

    void addStringProperty(const QString& label, const QString& value,
                           std::function<void(const QString&)> onChange);

    void addBoolProperty(const QString& label, bool value,
                         std::function<void(bool)> onChange);

    QScrollArea* m_scrollArea;
    QWidget* m_contentWidget;
    QFormLayout* m_formLayout;
    Model::IFeature* m_feature = nullptr;
};

} // namespace TubeCAD::UI
```

**Step 2: PropertyPanel implementation (key parts)**

```cpp
// libs/TubeCAD.UI/src/Panels/PropertyPanel.cpp

void PropertyPanel::setFeature(Model::IFeature* feature) {
    m_feature = feature;

    // Clear existing widgets
    QLayoutItem* item;
    while ((item = m_formLayout->takeAt(0)) != nullptr) {
        delete item->widget();
        delete item;
    }

    if (!feature) return;

    // Add common properties
    addStringProperty(tr("Name"), feature->name(), [this](const QString& name) {
        if (m_feature) {
            m_feature->setName(name);
            emit propertyChanged(m_feature->id(), "name", name);
        }
    });

    addBoolProperty(tr("Suppressed"), feature->isSuppressed(), [this](bool suppressed) {
        if (m_feature) {
            m_feature->setSuppressed(suppressed);
            emit propertyChanged(m_feature->id(), "suppressed", suppressed);
        }
    });

    // Type-specific properties
    if (auto* tube = dynamic_cast<Model::TubeFeature*>(feature)) {
        buildPropertiesForTube(tube);
    } else if (auto* sketch = dynamic_cast<Model::Sketch*>(feature)) {
        buildPropertiesForSketch(sketch);
    } else {
        buildGenericProperties(feature);
    }
}

void PropertyPanel::buildPropertiesForTube(Model::TubeFeature* tube) {
    // Section header
    m_formLayout->addRow(new QLabel(tr("<b>Tube Parameters</b>")));

    addDoubleProperty(tr("Outer Diameter"), tube->outerDiameter(),
                      10.0, 200.0, 0.1, [this, tube](double value) {
        tube->setOuterDiameter(value);
        emit propertyChanged(tube->id(), "outerDiameter", value);
    });

    addDoubleProperty(tr("Wall Thickness"), tube->wallThickness(),
                      0.5, 20.0, 0.1, [this, tube](double value) {
        tube->setWallThickness(value);
        emit propertyChanged(tube->id(), "wallThickness", value);
    });

    // Centerline info (read-only)
    if (tube->centerline()) {
        m_formLayout->addRow(new QLabel(tr("<b>Centerline</b>")));

        auto* pointCount = new QLabel(QString::number(tube->centerline()->pointCount()));
        m_formLayout->addRow(tr("Points:"), pointCount);

        auto* segmentCount = new QLabel(QString::number(tube->centerline()->segmentCount()));
        m_formLayout->addRow(tr("Segments:"), segmentCount);

        double length = tube->centerline()->totalLength();
        auto* lengthLabel = new QLabel(QString("%1 mm").arg(length, 0, 'f', 1));
        m_formLayout->addRow(tr("Total Length:"), lengthLabel);
    }

    // State info
    m_formLayout->addRow(new QLabel(tr("<b>State</b>")));
    QString stateText;
    switch (tube->state()) {
        case Model::TubeState::DRAWING: stateText = tr("Drawing"); break;
        case Model::TubeState::FINISHED: stateText = tr("Finished"); break;
        case Model::TubeState::BUILT: stateText = tr("Built"); break;
        case Model::TubeState::TRIMMED: stateText = tr("Trimmed"); break;
    }
    m_formLayout->addRow(tr("State:"), new QLabel(stateText));
}

void PropertyPanel::addDoubleProperty(const QString& label, double value,
                                       double min, double max, double step,
                                       std::function<void(double)> onChange) {
    auto* spinBox = new QDoubleSpinBox();
    spinBox->setRange(min, max);
    spinBox->setSingleStep(step);
    spinBox->setDecimals(2);
    spinBox->setValue(value);
    spinBox->setSuffix(" mm");

    connect(spinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged), onChange);

    m_formLayout->addRow(label, spinBox);
}
```

### Task 4.3: Implement Sketch Toolbar

**Files:**
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/SketchToolbar.h`

**Tools:**
- Line, Circle, Arc, Rectangle
- Constraints (Horizontal, Vertical, Coincident, etc.)
- Dimensions

**Step 1: Viết SketchToolbar.h**

```cpp
// libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/SketchToolbar.h
#pragma once

#include <QToolBar>
#include <QActionGroup>

namespace TubeCAD::UI {

/**
 * @brief Toolbar for sketch editing tools
 */
class SketchToolbar : public QToolBar {
    Q_OBJECT

public:
    explicit SketchToolbar(QWidget* parent = nullptr);

    enum class Tool {
        Select,
        Line,
        Circle,
        Arc,
        Rectangle,
        Point,
        Spline
    };

    Tool currentTool() const { return m_currentTool; }

signals:
    void toolSelected(Tool tool);
    void exitSketchRequested();

    // Constraint actions
    void addHorizontalConstraint();
    void addVerticalConstraint();
    void addCoincidentConstraint();
    void addPerpendicularConstraint();
    void addParallelConstraint();
    void addEqualConstraint();
    void addFixedConstraint();

    // Dimension actions
    void addLinearDimension();
    void addRadialDimension();
    void addAngularDimension();

private:
    void setupActions();
    void setupDrawingTools();
    void setupConstraintTools();
    void setupDimensionTools();

    Tool m_currentTool = Tool::Select;
    QActionGroup* m_toolGroup;
};

} // namespace TubeCAD::UI
```

### Task 4.4: Implement Tube Toolbar

**Files:**
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/TubeToolbar.h`

**Tools:**
- New Tube (starts drawing mode)
- Edit Tube (enter editing mode for selected tube)
- Finish/Cancel
- Build All
- Trim Intersections

**Step 1: Viết TubeToolbar.h**

```cpp
// libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/TubeToolbar.h
#pragma once

#include <QToolBar>
#include <QSpinBox>
#include <QDoubleSpinBox>

namespace TubeCAD::UI {

/**
 * @brief Toolbar for tube drawing and editing
 */
class TubeToolbar : public QToolBar {
    Q_OBJECT

public:
    explicit TubeToolbar(QWidget* parent = nullptr);

    // === State ===

    /**
     * @brief Enable/disable controls based on mode
     */
    void setDrawingMode(bool drawing);
    void setEditingMode(bool editing);

    // === Current Parameters ===

    double outerDiameter() const;
    double wallThickness() const;
    double bendRadius() const;
    bool autoArcEnabled() const;

signals:
    // Tube creation
    void newTubeRequested();
    void editTubeRequested();
    void finishTubeRequested();
    void cancelTubeRequested();

    // Build operations
    void buildAllRequested();
    void buildSelectedRequested();
    void trimIntersectionsRequested();
    void detectNodesRequested();

    // Parameter changes
    void outerDiameterChanged(double od);
    void wallThicknessChanged(double wt);
    void bendRadiusChanged(double br);
    void autoArcChanged(bool enabled);

    // Export
    void exportBendDataRequested();

private:
    void setupActions();
    void setupParameterWidgets();

    QAction* m_newTubeAction;
    QAction* m_editTubeAction;
    QAction* m_finishAction;
    QAction* m_cancelAction;
    QAction* m_buildAllAction;
    QAction* m_trimAction;

    QDoubleSpinBox* m_odSpinBox;
    QDoubleSpinBox* m_wtSpinBox;
    QDoubleSpinBox* m_brSpinBox;
    QAction* m_autoArcAction;
};

} // namespace TubeCAD::UI
```

### Task 4.5: Keyboard Shortcuts Specification

```cpp
/**
 * Keyboard Shortcuts for TubeCAD
 *
 * === Global ===
 * Ctrl+N          New Part
 * Ctrl+O          Open
 * Ctrl+S          Save
 * Ctrl+Shift+S    Save As
 * Ctrl+Z          Undo
 * Ctrl+Y          Redo
 * Ctrl+Shift+Z    Redo (alternate)
 * Delete          Delete selected
 * Escape          Cancel current operation / Exit mode
 * F               Fit all
 * Home            Reset view to isometric
 *
 * === Viewer ===
 * Middle Mouse    Rotate
 * Shift+Middle    Pan
 * Scroll          Zoom
 * 1               Front view
 * 2               Back view
 * 3               Left view
 * 4               Right view
 * 5               Top view
 * 6               Bottom view
 * 7               Isometric view
 *
 * === Tube Drawing Mode ===
 * Enter           Finish centerline
 * Escape          Cancel current tube
 * Backspace       Remove last point
 * R               Set bend radius for selected point
 *
 * === Sketch Mode ===
 * L               Line tool
 * C               Circle tool
 * A               Arc tool
 * P               Point tool
 * H               Add horizontal constraint
 * V               Add vertical constraint
 * E               Add equal constraint
 * Enter           Exit sketch mode
 *
 * === Selection ===
 * Ctrl+Click      Add to selection
 * Shift+Click     Range selection (in tree)
 * Ctrl+A          Select all features
 */
```

---

## Phase 5: Application Layer (EXPANDED)

### Task 5.1: Implement New MainWindow

**Files:**
- Create: `apps/TubeCAD/include/MainWindow.h`
- Create: `apps/TubeCAD/src/MainWindow.cpp`

**Key changes from current:**
- Mode-based UI (Normal, Sketch, TubeDrawing)
- Toolbar switching based on mode
- Feature tree integration

**Step 1: Viết MainWindow.h**

```cpp
// apps/TubeCAD/include/MainWindow.h
#pragma once

#include <QMainWindow>
#include <memory>

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::Viewer {
class ViewerWidget;
}

namespace TubeCAD::UI {
class FeatureTreePanel;
class PropertyPanel;
class TubeToolbar;
class SketchToolbar;
}

namespace TubeCAD::App {

class DocumentManager;
class CommandManager;

/**
 * @brief Main application window
 *
 * Manages:
 * - Document lifecycle
 * - UI mode switching
 * - Tool/menu integration
 */
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow();

    // === Document ===
    Model::PartDocument* currentDocument() const;
    void setCurrentDocument(Model::PartDocument* document);

    // === Mode ===
    enum class AppMode {
        Normal,
        Sketch,
        TubeDrawing
    };

    AppMode currentMode() const { return m_currentMode; }
    void setMode(AppMode mode);

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    // File menu
    void onNewPart();
    void onOpen();
    void onSave();
    void onSaveAs();
    void onExportSTEP();
    void onExportSTL();
    void onRecentFile();

    // Edit menu
    void onUndo();
    void onRedo();
    void onDelete();

    // Tube menu
    void onNewTube();
    void onEditTube();
    void onFinishTube();
    void onCancelTube();
    void onBuildAll();
    void onTrimIntersections();
    void onDetectNodes();
    void onExportBendData();

    // View menu
    void onFitAll();
    void onSetView(int viewIndex);
    void onToggleMesh();
    void onToggleDatum();

    // Mode changes
    void onModeChanged(AppMode mode);
    void onViewerModeChanged(Viewer::ViewerWidget::ViewerModeType mode);

    // Document
    void onDocumentModified();
    void onSelectionChanged();

private:
    void setupUI();
    void setupMenus();
    void setupToolbars();
    void setupDockWidgets();
    void setupStatusBar();
    void setupConnections();

    void updateWindowTitle();
    void updateToolbarsForMode(AppMode mode);
    void checkUnsavedChanges();

    // Managers
    std::unique_ptr<DocumentManager> m_documentManager;
    std::unique_ptr<CommandManager> m_commandManager;

    // Widgets
    Viewer::ViewerWidget* m_viewer;
    UI::FeatureTreePanel* m_featureTree;
    UI::PropertyPanel* m_propertyPanel;

    // Toolbars
    UI::TubeToolbar* m_tubeToolbar;
    UI::SketchToolbar* m_sketchToolbar;
    QToolBar* m_viewToolbar;
    QToolBar* m_fileToolbar;

    // State
    AppMode m_currentMode = AppMode::Normal;

    // Menus
    QMenu* m_fileMenu;
    QMenu* m_editMenu;
    QMenu* m_viewMenu;
    QMenu* m_tubeMenu;
    QMenu* m_helpMenu;
    QMenu* m_recentFilesMenu;
};

} // namespace TubeCAD::App
```

**Step 2: MainWindow.cpp (key parts)**

```cpp
// apps/TubeCAD/src/MainWindow.cpp

#include "MainWindow.h"
#include <TubeCAD/Viewer/Core/ViewerWidget.h>
#include <TubeCAD/UI/Panels/FeatureTreePanel.h>
#include <TubeCAD/UI/Panels/PropertyPanel.h>
#include <TubeCAD/UI/Toolbars/TubeToolbar.h>
#include <TubeCAD/UI/Toolbars/SketchToolbar.h>
#include <TubeCAD/Model/Documents/PartDocument.h>

#include <QMenuBar>
#include <QStatusBar>
#include <QMessageBox>
#include <QFileDialog>

namespace TubeCAD::App {

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    setupUI();
    setupMenus();
    setupToolbars();
    setupDockWidgets();
    setupStatusBar();
    setupConnections();

    // Create initial empty document
    onNewPart();

    updateWindowTitle();
}

void MainWindow::setupUI() {
    setWindowTitle(tr("TubeCAD"));
    resize(1400, 900);

    // Central widget - 3D viewer
    m_viewer = new Viewer::ViewerWidget(this);
    setCentralWidget(m_viewer);
}

void MainWindow::setupMenus() {
    // File menu
    m_fileMenu = menuBar()->addMenu(tr("&File"));

    m_fileMenu->addAction(tr("&New Part"), this, &MainWindow::onNewPart, QKeySequence::New);
    m_fileMenu->addAction(tr("&Open..."), this, &MainWindow::onOpen, QKeySequence::Open);
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(tr("&Save"), this, &MainWindow::onSave, QKeySequence::Save);
    m_fileMenu->addAction(tr("Save &As..."), this, &MainWindow::onSaveAs, QKeySequence::SaveAs);
    m_fileMenu->addSeparator();

    m_recentFilesMenu = m_fileMenu->addMenu(tr("Recent Files"));
    // Populate from settings

    m_fileMenu->addSeparator();

    auto* exportMenu = m_fileMenu->addMenu(tr("Export"));
    exportMenu->addAction(tr("STEP..."), this, &MainWindow::onExportSTEP);
    exportMenu->addAction(tr("STL..."), this, &MainWindow::onExportSTL);
    exportMenu->addAction(tr("Bend Data (CSV)..."), this, &MainWindow::onExportBendData);

    m_fileMenu->addSeparator();
    m_fileMenu->addAction(tr("E&xit"), this, &QMainWindow::close, QKeySequence::Quit);

    // Edit menu
    m_editMenu = menuBar()->addMenu(tr("&Edit"));
    m_editMenu->addAction(tr("&Undo"), this, &MainWindow::onUndo, QKeySequence::Undo);
    m_editMenu->addAction(tr("&Redo"), this, &MainWindow::onRedo, QKeySequence::Redo);
    m_editMenu->addSeparator();
    m_editMenu->addAction(tr("&Delete"), this, &MainWindow::onDelete, QKeySequence::Delete);

    // View menu
    m_viewMenu = menuBar()->addMenu(tr("&View"));
    m_viewMenu->addAction(tr("Fit All"), this, &MainWindow::onFitAll, Qt::Key_F);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(tr("Front"), [this]() { onSetView(1); }, Qt::Key_1);
    m_viewMenu->addAction(tr("Back"), [this]() { onSetView(2); }, Qt::Key_2);
    m_viewMenu->addAction(tr("Left"), [this]() { onSetView(3); }, Qt::Key_3);
    m_viewMenu->addAction(tr("Right"), [this]() { onSetView(4); }, Qt::Key_4);
    m_viewMenu->addAction(tr("Top"), [this]() { onSetView(5); }, Qt::Key_5);
    m_viewMenu->addAction(tr("Bottom"), [this]() { onSetView(6); }, Qt::Key_6);
    m_viewMenu->addAction(tr("Isometric"), [this]() { onSetView(7); }, Qt::Key_7);
    m_viewMenu->addSeparator();

    auto* meshAction = m_viewMenu->addAction(tr("Show Mesh"));
    meshAction->setCheckable(true);
    meshAction->setChecked(true);
    connect(meshAction, &QAction::toggled, this, &MainWindow::onToggleMesh);

    auto* datumAction = m_viewMenu->addAction(tr("Show Datum Planes"));
    datumAction->setCheckable(true);
    datumAction->setChecked(true);
    connect(datumAction, &QAction::toggled, this, &MainWindow::onToggleDatum);

    // Tube menu
    m_tubeMenu = menuBar()->addMenu(tr("&Tube"));
    m_tubeMenu->addAction(tr("&New Tube"), this, &MainWindow::onNewTube);
    m_tubeMenu->addAction(tr("&Edit Tube"), this, &MainWindow::onEditTube);
    m_tubeMenu->addSeparator();
    m_tubeMenu->addAction(tr("Build All"), this, &MainWindow::onBuildAll);
    m_tubeMenu->addAction(tr("Trim Intersections"), this, &MainWindow::onTrimIntersections);
    m_tubeMenu->addAction(tr("Detect Nodes"), this, &MainWindow::onDetectNodes);

    // Help menu
    m_helpMenu = menuBar()->addMenu(tr("&Help"));
    m_helpMenu->addAction(tr("About TubeCAD"), [this]() {
        QMessageBox::about(this, tr("About TubeCAD"),
            tr("TubeCAD - Parametric Tube Design\n\n"
               "Version 2.0\n\n"
               "A parametric CAD application for tube/pipe design."));
    });
}

void MainWindow::setupToolbars() {
    // File toolbar
    m_fileToolbar = addToolBar(tr("File"));
    m_fileToolbar->addAction(QIcon(":/icons/new.png"), tr("New"), this, &MainWindow::onNewPart);
    m_fileToolbar->addAction(QIcon(":/icons/open.png"), tr("Open"), this, &MainWindow::onOpen);
    m_fileToolbar->addAction(QIcon(":/icons/save.png"), tr("Save"), this, &MainWindow::onSave);

    // View toolbar
    m_viewToolbar = addToolBar(tr("View"));
    m_viewToolbar->addAction(QIcon(":/icons/fitall.png"), tr("Fit All"), this, &MainWindow::onFitAll);
    m_viewToolbar->addAction(QIcon(":/icons/isometric.png"), tr("Isometric"),
                             [this]() { onSetView(7); });

    // Tube toolbar
    m_tubeToolbar = new UI::TubeToolbar(this);
    addToolBar(m_tubeToolbar);

    // Sketch toolbar (initially hidden)
    m_sketchToolbar = new UI::SketchToolbar(this);
    addToolBar(m_sketchToolbar);
    m_sketchToolbar->hide();
}

void MainWindow::setupDockWidgets() {
    // Feature tree (left side)
    m_featureTree = new UI::FeatureTreePanel(this);
    addDockWidget(Qt::LeftDockWidgetArea, m_featureTree);

    // Property panel (right side)
    m_propertyPanel = new UI::PropertyPanel(this);
    addDockWidget(Qt::RightDockWidgetArea, m_propertyPanel);
}

void MainWindow::setMode(AppMode mode) {
    if (m_currentMode == mode) return;

    m_currentMode = mode;
    updateToolbarsForMode(mode);

    // Update viewer mode
    switch (mode) {
        case AppMode::Normal:
            m_viewer->setMode(Viewer::ViewerWidget::ViewerModeType::Normal);
            break;
        case AppMode::Sketch:
            m_viewer->setMode(Viewer::ViewerWidget::ViewerModeType::Sketch);
            break;
        case AppMode::TubeDrawing:
            m_viewer->setMode(Viewer::ViewerWidget::ViewerModeType::TubeDrawing);
            break;
    }

    emit onModeChanged(mode);
}

void MainWindow::updateToolbarsForMode(AppMode mode) {
    switch (mode) {
        case AppMode::Normal:
            m_tubeToolbar->show();
            m_tubeToolbar->setDrawingMode(false);
            m_sketchToolbar->hide();
            break;
        case AppMode::Sketch:
            m_tubeToolbar->hide();
            m_sketchToolbar->show();
            break;
        case AppMode::TubeDrawing:
            m_tubeToolbar->show();
            m_tubeToolbar->setDrawingMode(true);
            m_sketchToolbar->hide();
            break;
    }
}

void MainWindow::onNewTube() {
    setMode(AppMode::TubeDrawing);
    // Viewer will handle tube creation through TubeDrawingMode
}

void MainWindow::onFinishTube() {
    // Signal viewer to finish current tube
    setMode(AppMode::Normal);
}

void MainWindow::onCancelTube() {
    // Signal viewer to cancel current tube
    setMode(AppMode::Normal);
}

} // namespace TubeCAD::App
```

### Task 5.2: Implement Command System

**Files:**
- Create: `apps/TubeCAD/include/Commands/ICommand.h`
- Create: `apps/TubeCAD/include/Commands/CommandManager.h`
- Create: `apps/TubeCAD/src/Commands/CommandManager.cpp`

**Step 1: Viết ICommand.h**

```cpp
// apps/TubeCAD/include/Commands/ICommand.h
#pragma once

#include <QString>
#include <memory>

namespace TubeCAD::App {

/**
 * @brief Base interface for commands
 *
 * Commands encapsulate operations that can be:
 * - Executed
 * - Undone (via TransactionManager)
 * - Repeated
 */
class ICommand {
public:
    virtual ~ICommand() = default;

    /**
     * @brief Get command name for display
     */
    virtual QString name() const = 0;

    /**
     * @brief Execute the command
     * @return true if successful
     */
    virtual bool execute() = 0;

    /**
     * @brief Check if command can be executed in current state
     */
    virtual bool canExecute() const = 0;
};

/**
 * @brief Factory function type for creating commands
 */
using CommandFactory = std::function<std::unique_ptr<ICommand>()>;

} // namespace TubeCAD::App
```

**Step 2: Viết CommandManager.h**

```cpp
// apps/TubeCAD/include/Commands/CommandManager.h
#pragma once

#include "ICommand.h"
#include <QObject>
#include <unordered_map>
#include <functional>

namespace TubeCAD::App {

/**
 * @brief Manages command registration and execution
 */
class CommandManager : public QObject {
    Q_OBJECT

public:
    explicit CommandManager(QObject* parent = nullptr);

    /**
     * @brief Register a command factory
     * @param id Command ID (e.g., "File.New", "Tube.Build")
     * @param factory Function that creates the command
     */
    void registerCommand(const QString& id, CommandFactory factory);

    /**
     * @brief Execute a command by ID
     * @return true if command was executed successfully
     */
    bool executeCommand(const QString& id);

    /**
     * @brief Check if command can be executed
     */
    bool canExecuteCommand(const QString& id) const;

    /**
     * @brief Get list of registered command IDs
     */
    QStringList registeredCommands() const;

signals:
    void commandExecuted(const QString& id, bool success);
    void commandFailed(const QString& id, const QString& error);

private:
    std::unordered_map<QString, CommandFactory> m_factories;
};

} // namespace TubeCAD::App
```

### Task 5.3: Implement DocumentManager

**Files:**
- Create: `apps/TubeCAD/include/DocumentManager.h`
- Create: `apps/TubeCAD/src/DocumentManager.cpp`

**Key features:**
- Multiple document support
- Recent files
- Auto-save

**Step 1: Viết DocumentManager.h**

```cpp
// apps/TubeCAD/include/DocumentManager.h
#pragma once

#include <QObject>
#include <QStringList>
#include <memory>
#include <vector>

namespace TubeCAD::Model {
class IDocument;
class PartDocument;
class AssemblyDocument;
}

namespace TubeCAD::App {

/**
 * @brief Manages document lifecycle
 */
class DocumentManager : public QObject {
    Q_OBJECT

public:
    explicit DocumentManager(QObject* parent = nullptr);
    ~DocumentManager();

    // === Document Operations ===

    /**
     * @brief Create a new Part document
     */
    Model::PartDocument* newPart();

    /**
     * @brief Create a new Assembly document
     */
    Model::AssemblyDocument* newAssembly();

    /**
     * @brief Open a document from file
     */
    Model::IDocument* open(const QString& path);

    /**
     * @brief Save document to its current path
     */
    bool save(Model::IDocument* document);

    /**
     * @brief Save document to new path
     */
    bool saveAs(Model::IDocument* document, const QString& path);

    /**
     * @brief Close a document
     * @return false if user cancelled (unsaved changes)
     */
    bool close(Model::IDocument* document);

    /**
     * @brief Close all documents
     * @return false if user cancelled
     */
    bool closeAll();

    // === Document Access ===

    /**
     * @brief Get all open documents
     */
    std::vector<Model::IDocument*> documents() const;

    /**
     * @brief Get current (active) document
     */
    Model::IDocument* currentDocument() const { return m_currentDocument; }

    /**
     * @brief Set current document
     */
    void setCurrentDocument(Model::IDocument* document);

    // === Recent Files ===

    /**
     * @brief Get recent file list
     */
    QStringList recentFiles() const;

    /**
     * @brief Add file to recent list
     */
    void addRecentFile(const QString& path);

    /**
     * @brief Clear recent files list
     */
    void clearRecentFiles();

    /**
     * @brief Set max number of recent files
     */
    void setMaxRecentFiles(int count);

    // === Auto-Save ===

    /**
     * @brief Enable/disable auto-save
     */
    void setAutoSaveEnabled(bool enabled);
    bool isAutoSaveEnabled() const;

    /**
     * @brief Set auto-save interval (ms)
     */
    void setAutoSaveInterval(int ms);

signals:
    void documentCreated(Model::IDocument* document);
    void documentOpened(Model::IDocument* document);
    void documentSaved(Model::IDocument* document);
    void documentClosed(Model::IDocument* document);
    void currentDocumentChanged(Model::IDocument* document);
    void recentFilesChanged();

private slots:
    void onAutoSaveTimer();

private:
    void loadRecentFiles();
    void saveRecentFiles();

    std::vector<std::unique_ptr<Model::IDocument>> m_documents;
    Model::IDocument* m_currentDocument = nullptr;

    QStringList m_recentFiles;
    int m_maxRecentFiles = 10;

    bool m_autoSaveEnabled = true;
    int m_autoSaveInterval = 60000;  // 1 minute
    QTimer* m_autoSaveTimer;
};

} // namespace TubeCAD::App
```

---

## Phase 6: Assembly & Drawing (EXPANDED)

### Task 6.1: Implement AssemblyDocument

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/AssemblyDocument.h`
- Create: `libs/TubeCAD.Model/src/Documents/AssemblyDocument.cpp`

**Key features:**
- Insert parts (PartDocument references)
- Component positioning
- Assembly constraints (Coincident, Concentric, etc.)

**Step 1: Viết AssemblyDocument.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/AssemblyDocument.h
#pragma once

#include "IDocument.h"
#include <TubeCAD/Geometry/Math/Matrix4.h>
#include <vector>
#include <memory>

namespace TubeCAD::Model {

class PartDocument;
class AssemblyConstraint;

/**
 * @brief Represents a component in an assembly
 */
struct AssemblyComponent {
    int id;
    QString name;
    QString partPath;           // Path to PartDocument
    PartDocument* partDocument; // Loaded document (may be null if not loaded)
    Geometry::Matrix4 transform; // Position/orientation in assembly
    bool isFixed = false;       // If true, component cannot be moved by solver
    bool isSuppressed = false;
};

/**
 * @brief Assembly document - contains positioned parts and constraints
 */
class AssemblyDocument : public IDocument {
    Q_OBJECT

public:
    explicit AssemblyDocument(QObject* parent = nullptr);
    ~AssemblyDocument() override;

    // === IDocument ===
    DocumentType type() const override { return DocumentType::Assembly; }
    QString typeName() const override { return "Assembly"; }

    QString name() const override { return m_name; }
    void setName(const QString& name) override;

    QString filePath() const override { return m_filePath; }
    void setFilePath(const QString& path) override { m_filePath = path; }

    bool isModified() const override { return m_isModified; }
    void setModified(bool modified) override;

    bool save() override;
    bool saveAs(const QString& path) override;
    bool load(const QString& path) override;

    bool exportSTEP(const QString& path) const override;
    bool exportSTL(const QString& path) const override;

    // === Component Management ===

    /**
     * @brief Insert a part into the assembly
     * @param partPath Path to the part document
     * @param transform Initial position/orientation
     * @return Component ID
     */
    int insertPart(const QString& partPath, const Geometry::Matrix4& transform = Geometry::Matrix4::identity());

    /**
     * @brief Remove a component
     */
    bool removeComponent(int componentId);

    /**
     * @brief Get component by ID
     */
    AssemblyComponent* component(int id);
    const AssemblyComponent* component(int id) const;

    /**
     * @brief Get all components
     */
    std::vector<AssemblyComponent>& components() { return m_components; }
    const std::vector<AssemblyComponent>& components() const { return m_components; }

    /**
     * @brief Move component (apply transform)
     */
    void moveComponent(int componentId, const Geometry::Matrix4& transform);

    /**
     * @brief Set component fixed state
     */
    void setComponentFixed(int componentId, bool fixed);

    // === Constraints ===

    /**
     * @brief Add a constraint between components
     */
    int addConstraint(std::unique_ptr<AssemblyConstraint> constraint);

    /**
     * @brief Remove a constraint
     */
    bool removeConstraint(int constraintId);

    /**
     * @brief Get all constraints
     */
    const std::vector<std::unique_ptr<AssemblyConstraint>>& constraints() const { return m_constraints; }

    /**
     * @brief Solve all constraints (update component positions)
     */
    bool solveConstraints();

    // === Combined Shape ===

    /**
     * @brief Get combined shape of all components
     */
    const TopoDS_Shape& shape() const { return m_combinedShape; }

    /**
     * @brief Rebuild combined shape from components
     */
    void rebuildShape();

signals:
    void componentAdded(int componentId);
    void componentRemoved(int componentId);
    void componentMoved(int componentId);
    void constraintAdded(int constraintId);
    void constraintRemoved(int constraintId);
    void solveCompleted(bool success);

private:
    QString m_name;
    QString m_filePath;
    bool m_isModified = false;

    std::vector<AssemblyComponent> m_components;
    std::vector<std::unique_ptr<AssemblyConstraint>> m_constraints;

    TopoDS_Shape m_combinedShape;

    int m_nextComponentId = 1;
    int m_nextConstraintId = 1;
};

} // namespace TubeCAD::Model
```

### Task 6.2: Implement Assembly Constraints

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Assembly/AssemblyConstraint.h`

**Constraint types:**
- Coincident (point-point, point-plane)
- Concentric (axis-axis)
- Parallel
- Perpendicular
- Distance
- Angle

**Step 1: Viết AssemblyConstraint.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Assembly/AssemblyConstraint.h
#pragma once

#include <QString>

namespace TubeCAD::Model {

/**
 * @brief Types of assembly constraints
 */
enum class ConstraintType {
    Coincident,     // Two points are at same location
    Concentric,     // Two axes are colinear
    Parallel,       // Two planes/lines are parallel
    Perpendicular,  // Two planes/lines are perpendicular
    Distance,       // Distance between entities
    Angle           // Angle between entities
};

/**
 * @brief Reference to an entity in a component
 */
struct EntityReference {
    int componentId;
    QString entityType;  // "Face", "Edge", "Vertex", "Axis", "Point"
    int entityIndex;     // Index within component's shape
};

/**
 * @brief Base class for assembly constraints
 */
class AssemblyConstraint {
public:
    virtual ~AssemblyConstraint() = default;

    int id() const { return m_id; }
    void setId(int id) { m_id = id; }

    QString name() const { return m_name; }
    void setName(const QString& name) { m_name = name; }

    virtual ConstraintType type() const = 0;
    virtual QString typeName() const = 0;

    /**
     * @brief First entity in constraint
     */
    EntityReference entity1() const { return m_entity1; }
    void setEntity1(const EntityReference& ref) { m_entity1 = ref; }

    /**
     * @brief Second entity in constraint
     */
    EntityReference entity2() const { return m_entity2; }
    void setEntity2(const EntityReference& ref) { m_entity2 = ref; }

    /**
     * @brief Check if constraint is satisfied
     */
    virtual bool isSatisfied(double tolerance = 1e-6) const = 0;

    /**
     * @brief Constraint is suppressed
     */
    bool isSuppressed() const { return m_suppressed; }
    void setSuppressed(bool suppressed) { m_suppressed = suppressed; }

protected:
    int m_id = 0;
    QString m_name;
    EntityReference m_entity1;
    EntityReference m_entity2;
    bool m_suppressed = false;
};

/**
 * @brief Coincident constraint - two points at same location
 */
class CoincidentConstraint : public AssemblyConstraint {
public:
    ConstraintType type() const override { return ConstraintType::Coincident; }
    QString typeName() const override { return "Coincident"; }
    bool isSatisfied(double tolerance = 1e-6) const override;
};

/**
 * @brief Concentric constraint - two axes are colinear
 */
class ConcentricConstraint : public AssemblyConstraint {
public:
    ConstraintType type() const override { return ConstraintType::Concentric; }
    QString typeName() const override { return "Concentric"; }
    bool isSatisfied(double tolerance = 1e-6) const override;
};

/**
 * @brief Distance constraint
 */
class DistanceConstraint : public AssemblyConstraint {
public:
    ConstraintType type() const override { return ConstraintType::Distance; }
    QString typeName() const override { return "Distance"; }
    bool isSatisfied(double tolerance = 1e-6) const override;

    double distance() const { return m_distance; }
    void setDistance(double d) { m_distance = d; }

private:
    double m_distance = 0.0;
};

/**
 * @brief Angle constraint
 */
class AngleConstraint : public AssemblyConstraint {
public:
    ConstraintType type() const override { return ConstraintType::Angle; }
    QString typeName() const override { return "Angle"; }
    bool isSatisfied(double tolerance = 1e-6) const override;

    double angle() const { return m_angle; }  // In degrees
    void setAngle(double a) { m_angle = a; }

private:
    double m_angle = 0.0;
};

} // namespace TubeCAD::Model
```

### Task 6.3-6.5: Drawing Document

**Files:**
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/DrawingDocument.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/DrawingView.h`
- Create: `libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/Annotation.h`

**Step 1: Viết DrawingDocument.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/DrawingDocument.h
#pragma once

#include "IDocument.h"
#include <vector>
#include <memory>

namespace TubeCAD::Model {

class DrawingView;
class Annotation;
class PartDocument;
class AssemblyDocument;

/**
 * @brief Drawing sheet size
 */
enum class SheetSize {
    A4,         // 210 x 297 mm
    A3,         // 297 x 420 mm
    A2,         // 420 x 594 mm
    A1,         // 594 x 841 mm
    A0,         // 841 x 1189 mm
    Custom
};

/**
 * @brief Drawing document - 2D views of parts/assemblies
 */
class DrawingDocument : public IDocument {
    Q_OBJECT

public:
    explicit DrawingDocument(QObject* parent = nullptr);
    ~DrawingDocument() override;

    // === IDocument ===
    DocumentType type() const override { return DocumentType::Drawing; }
    QString typeName() const override { return "Drawing"; }

    QString name() const override { return m_name; }
    void setName(const QString& name) override;

    QString filePath() const override { return m_filePath; }
    void setFilePath(const QString& path) override { m_filePath = path; }

    bool isModified() const override { return m_isModified; }
    void setModified(bool modified) override;

    bool save() override;
    bool saveAs(const QString& path) override;
    bool load(const QString& path) override;

    bool exportSTEP(const QString& path) const override { return false; }  // Not applicable
    bool exportSTL(const QString& path) const override { return false; }   // Not applicable

    /**
     * @brief Export to PDF
     */
    bool exportPDF(const QString& path) const;

    /**
     * @brief Export to DXF
     */
    bool exportDXF(const QString& path) const;

    // === Sheet Settings ===

    SheetSize sheetSize() const { return m_sheetSize; }
    void setSheetSize(SheetSize size);

    double sheetWidth() const { return m_sheetWidth; }
    double sheetHeight() const { return m_sheetHeight; }
    void setCustomSheetSize(double width, double height);

    double scale() const { return m_scale; }
    void setScale(double scale);

    // === Views ===

    /**
     * @brief Add a view of a part/assembly
     */
    DrawingView* addView(IDocument* sourceDocument, const QString& viewType);

    /**
     * @brief Remove a view
     */
    bool removeView(int viewId);

    /**
     * @brief Get all views
     */
    const std::vector<std::unique_ptr<DrawingView>>& views() const { return m_views; }

    // === Annotations ===

    /**
     * @brief Add an annotation
     */
    Annotation* addAnnotation(std::unique_ptr<Annotation> annotation);

    /**
     * @brief Get all annotations
     */
    const std::vector<std::unique_ptr<Annotation>>& annotations() const { return m_annotations; }

signals:
    void viewAdded(int viewId);
    void viewRemoved(int viewId);
    void annotationAdded(int annotationId);

private:
    QString m_name;
    QString m_filePath;
    bool m_isModified = false;

    SheetSize m_sheetSize = SheetSize::A3;
    double m_sheetWidth = 420.0;   // mm
    double m_sheetHeight = 297.0;  // mm
    double m_scale = 1.0;

    std::vector<std::unique_ptr<DrawingView>> m_views;
    std::vector<std::unique_ptr<Annotation>> m_annotations;
};

} // namespace TubeCAD::Model
```

**Step 2: Viết DrawingView.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/DrawingView.h
#pragma once

#include <QString>
#include <TubeCAD/Geometry/Math/Point3.h>

namespace TubeCAD::Model {

class IDocument;

/**
 * @brief Types of drawing views
 */
enum class ViewType {
    Front,
    Back,
    Left,
    Right,
    Top,
    Bottom,
    Isometric,
    Section,    // Cross-section view
    Detail      // Detailed view of a region
};

/**
 * @brief A 2D view in a drawing
 */
class DrawingView {
public:
    DrawingView(IDocument* source, ViewType type);

    int id() const { return m_id; }
    void setId(int id) { m_id = id; }

    QString name() const { return m_name; }
    void setName(const QString& name) { m_name = name; }

    ViewType viewType() const { return m_viewType; }

    /**
     * @brief Source document being viewed
     */
    IDocument* sourceDocument() const { return m_source; }

    /**
     * @brief Position on sheet (mm from bottom-left)
     */
    double positionX() const { return m_posX; }
    double positionY() const { return m_posY; }
    void setPosition(double x, double y);

    /**
     * @brief View scale (relative to sheet scale)
     */
    double scale() const { return m_scale; }
    void setScale(double scale);

    /**
     * @brief View rotation (degrees)
     */
    double rotation() const { return m_rotation; }
    void setRotation(double degrees);

    /**
     * @brief Show hidden lines
     */
    bool showHiddenLines() const { return m_showHiddenLines; }
    void setShowHiddenLines(bool show);

    /**
     * @brief Rebuild the view geometry
     */
    void rebuild();

    // === Section View Settings ===

    /**
     * @brief Section plane (for section views)
     */
    Geometry::Plane sectionPlane() const { return m_sectionPlane; }
    void setSectionPlane(const Geometry::Plane& plane);

private:
    int m_id = 0;
    QString m_name;
    ViewType m_viewType;
    IDocument* m_source;

    double m_posX = 0.0;
    double m_posY = 0.0;
    double m_scale = 1.0;
    double m_rotation = 0.0;
    bool m_showHiddenLines = false;

    Geometry::Plane m_sectionPlane;
};

} // namespace TubeCAD::Model
```

**Step 3: Viết Annotation.h**

```cpp
// libs/TubeCAD.Model/include/TubeCAD/Model/Drawing/Annotation.h
#pragma once

#include <QString>

namespace TubeCAD::Model {

/**
 * @brief Types of annotations
 */
enum class AnnotationType {
    LinearDimension,
    RadialDimension,
    AngularDimension,
    Note,
    Leader,
    BalloonNote,    // For part numbers
    CenterMark,
    SectionLine
};

/**
 * @brief Base class for drawing annotations
 */
class Annotation {
public:
    virtual ~Annotation() = default;

    int id() const { return m_id; }
    void setId(int id) { m_id = id; }

    virtual AnnotationType type() const = 0;
    virtual QString typeName() const = 0;

    /**
     * @brief Position (mm from sheet origin)
     */
    double x() const { return m_x; }
    double y() const { return m_y; }
    void setPosition(double x, double y) { m_x = x; m_y = y; }

protected:
    int m_id = 0;
    double m_x = 0.0;
    double m_y = 0.0;
};

/**
 * @brief Linear dimension annotation
 */
class LinearDimension : public Annotation {
public:
    AnnotationType type() const override { return AnnotationType::LinearDimension; }
    QString typeName() const override { return "Linear Dimension"; }

    double value() const { return m_value; }
    void setValue(double v) { m_value = v; }

    QString text() const;  // Returns formatted dimension text

    // Start and end points
    double startX() const { return m_startX; }
    double startY() const { return m_startY; }
    double endX() const { return m_endX; }
    double endY() const { return m_endY; }

    void setPoints(double startX, double startY, double endX, double endY);

private:
    double m_value = 0.0;
    double m_startX = 0.0, m_startY = 0.0;
    double m_endX = 0.0, m_endY = 0.0;
};

/**
 * @brief Note annotation (text)
 */
class NoteAnnotation : public Annotation {
public:
    AnnotationType type() const override { return AnnotationType::Note; }
    QString typeName() const override { return "Note"; }

    QString text() const { return m_text; }
    void setText(const QString& text) { m_text = text; }

    double fontSize() const { return m_fontSize; }
    void setFontSize(double size) { m_fontSize = size; }

private:
    QString m_text;
    double m_fontSize = 3.5;  // mm
};

/**
 * @brief Balloon annotation for BOM references
 */
class BalloonAnnotation : public Annotation {
public:
    AnnotationType type() const override { return AnnotationType::BalloonNote; }
    QString typeName() const override { return "Balloon"; }

    int itemNumber() const { return m_itemNumber; }
    void setItemNumber(int num) { m_itemNumber = num; }

    // Leader line points
    double leaderX() const { return m_leaderX; }
    double leaderY() const { return m_leaderY; }
    void setLeaderPoint(double x, double y) { m_leaderX = x; m_leaderY = y; }

private:
    int m_itemNumber = 1;
    double m_leaderX = 0.0;
    double m_leaderY = 0.0;
};

} // namespace TubeCAD::Model
```

---

## Summary

| Phase | Tasks | Purpose |
|-------|-------|---------|
| Phase 0 | 0.1-0.4 | Migration Strategy - mapping existing code |
| Phase 0.5 | - | Tube-specific workflow design |
| Phase 1 | 1.1-1.5 | Foundation - CMake, Geometry, Solver, Parametric |
| Phase 2 | 2.1-2.3 | Model Layer - Sketch, Features, TubeFeature, PartDocument |
| Phase 3 | 3.1-3.5 | Viewer Layer - VTK, Selection, Tools, Modes |
| Phase 4 | 4.1-4.4 | UI Layer - Panels, Toolbars |
| Phase 5 | 5.1-5.4 | Application - MainWindow, Commands |
| Phase 6 | 6.1-6.5 | Assembly & Drawing documents |

**Key dependencies:**
- SolveSpace (GPL v3) - Constraint solver
- OpenCASCADE - Geometry kernel
- VTK - 3D visualization
- Qt6 - UI framework

**Milestones:**
1. End of Phase 0: Migration plan complete, structure created
2. End of Phase 2: Can create Part with Sketch → Extrude AND Tube (both workflows)
3. End of Phase 4: Full Part modeling with UI
4. End of Phase 6: Complete CAD with Part + Assembly + Drawing

**Critical Success Factors:**
1. Workflow B (3D tube drawing) MUST work exactly like current app
2. Existing projects can be loaded (via adapter)
3. Both workflows produce identical tube geometry
