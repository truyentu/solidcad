# Phase 0: Migration Strategy

> **Parent:** See `00-MASTER-PLAN.md` for overview
> **Dependencies:** None
> **Next Phase:** `phase-1-foundation.md`

**Goal:** Establish migration strategy from current codebase to new 7-layer architecture.

**Tasks:**
- 0.1: Existing Components Mapping
- 0.2: Components to Remove
- 0.3: Migration Order
- 0.4: Backward Compatibility (Adapter pattern)
- 0.5: Feature Flag Mechanism
- 0.6: Data Migration Plan

---

## 0.1 Existing Components Mapping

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

---

## 0.2 Components to Remove (After Migration)

| Component | Reason |
|-----------|--------|
| `src/core/pcl/PclBridge.*` | Không dùng PCL trong architecture mới |
| `src/core/pcl/SnapPicker.*` | Replace bằng mesh picking trong Viewer |

---

## 0.3 Migration Order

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

---

## 0.4 Backward Compatibility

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

---

## 0.5 Feature Flag Mechanism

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

---

## 0.6 Data Migration Plan

### Project File Format Evolution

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

### Migration Utility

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

### Migration Logic (V1 → V2)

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

### Auto-Migration on Load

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

## Phase 0.5: Tube-Specific Workflow Design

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

## Testing Strategy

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
