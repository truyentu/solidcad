# Batch 04 Execution Plan — `M0-06` (`ProjectSerializerV2` `.tcproj`, `StepPartExporter`, Unified `QUndoStack` & Gate G0 Exit)

- **Date:** 2026-11-24
- **Authorization:** `DEC-SC-024` (Subagent-Driven Development with `Model: "inherit"` = Gemini 4 Neon XHigh, 2-Stage Review, Windows Computer Use #3 — final Phase 0 batch).
- **Milestone:** `M0-06` (`F01`, `F07`, `F09`, `F11`, `F12`, `Q01`, `Q02`, `SC-G0-06..11`).
- **Preconditions:** Batch 01–03 CLOSED (`41/41` CTest PASS, `MainWindow.cpp` = `1,340` lines, `ArchitectureGuardrailsTest` = `0` violations).

---

## Strict Architecture & Guardrails Rules for Batch 04

1. **New File Limits:** Every new `.cpp <= 550` lines, every new `.h <= 220` lines.
2. **Layer Isolation:**
   - `libs/TubeCAD.Model/Persistence/`: Layer 2 — **ZERO** VTK, **ZERO** `QtWidgets`, **ZERO** `QtGui` (only `Qt6::Core` + OCCT + `TubeCAD.Geometry`/`Solver`/`Parametric`/`Model`)!
   - `libs/TubeCAD.Scan/`: untouched Layer 1 (`0%` VTK/Qt/OCCT).
3. **Ratchet Integrity (NEVER raise any baseline cap!):**
   - `libs/TubeCAD.Model/src/Sketch/Sketch.cpp <= 733` lines (compress repetitive `add*Constraint` boilerplate via 1 helper so recording constraints shrinks or holds `<= 733`!).
   - `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.h <= 234` lines (currently `141`).
   - `src/app/FusionShellController.cpp <= 550` lines (currently `544`).
   - `src/app/MainWindow.h <= 226` lines.
   - `src/app/MainWindow.cpp`: MUST shrink below `1,340` lines by extracting project save/open/STEP-export to `src/app/ProjectPersistenceController.{h,cpp}` -> lower baseline cap in `guardrails_baseline.json`!
4. **Release Assertion Guard:** Register `ProjectRoundTripV2Test` in `tests/CMakeLists.txt` BEFORE `tubecad_enable_directory_test_assertions()` AND `#include "../Support/RequireAssertions.h"`.

---

## Tasks (`B4-T1` → `B4-T4`)

### Task `B4-T1`: Layer-2 `StepPartExporter`, `ProjectSerializerV2` (`.tcproj` v2) & `Sketch` Constraint History

1. **`libs/TubeCAD.Model/include/TubeCAD/Model/Persistence/StepPartExporter.h` (`<= 90` lines) + `src/Persistence/StepPartExporter.cpp` (`<= 190` lines):**
   - `struct StepExportOptions { QString unit = QStringLiteral("MM"); bool activeBodiesOnly = true; bool validateBRep = true; std::vector<int> selectedBodyIds; };`
   - `struct StepExportResult { bool ok = false; int exportedBodyCount = 0; double totalVolumeMm3 = 0.0; QString errorMessage; };`
   - `StepPartExporter::exportDocument(const PartDocument& doc, const QString& path, const StepExportOptions& opts = {})`:
     - Initializes `STEPControl_Controller::Init()`, sets `Interface_Static::SetCVal("write.step.unit", unit)`.
     - Iterates ONLY `doc.bodyRegistry().activeBodies()` (filtering by `selectedBodyIds` if non-empty), validates `BRepCheck_Analyzer` & positive solid volume (`> 1e-9`) when `validateBRep == true`, transfers each shape via `STEPControl_Writer`, writes via `QFile::encodeName(path)`, returns `StepExportResult`!
   - Update `PartDocument::exportSTEP(const QString& path) const` to delegate directly to `StepPartExporter::exportDocument(*this, path)`.

2. **`libs/TubeCAD.Model/include|src/Sketch/Sketch.{h,cpp}` (`Sketch.h <= 220`, `Sketch.cpp <= 733`!):**
   - Add `struct SketchConstraintRecord { int id = 0; Solver::ConstraintType type; int entity1Id = -1; int entity2Id = -1; double value = 0.0; };`.
   - Record every added constraint in `std::vector<SketchConstraintRecord> m_constraints` (and remove on `removeConstraint`), exposed via `const std::vector<SketchConstraintRecord>& constraints() const`.
   - Refactor the 10 repetitive `add*Constraint(...)` methods in `Sketch.cpp` through one private helper `recordConstraint(Solver::ConstraintType, int, int, double)` so `Sketch.cpp` stays **`<= 733`** lines!
   - Add deserialization helpers `addPointWithId(...)`, `addLineWithId(...)`, `addCircleWithId(...)`, `addArcWithId(...)`, `addConstraintRecord(...)`, `addDimensionInfo(...)` (or keep `Sketch.cpp <= 733` by putting compact `WithId` overloads using shared private registration helpers!).
   - Also check `Plane`: add `Plane(const Point3& origin, const Vector3& normal, const Vector3& xAxis)` constructor (`gp_Pln(gp_Ax3(origin, normal, xAxis))`) in `libs/TubeCAD.Geometry/include/TubeCAD/Geometry/Math/Plane.h` (`<= 140` lines) so oblique 3D sketch/reference planes round-trip with **exact `xAxis` and `yAxis` orientation** (zero axis twist on reload!).

3. **`libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartDocument.{h,cpp}` (`PartDocument.h <= 234`):**
   - Add `void clearForLoad()`, `int addReferencePlaneWithId(int id, const QString& name, const Geometry::Plane& plane, bool visible)`, `Sketch* addSketchWithId(int id, const Geometry::Plane& plane)`, `Sketch* sketch(int id) const`, `void setNextObjectId(int nextId)`, `int nextObjectIdValue() const`.

4. **`libs/TubeCAD.Model/include/TubeCAD/Model/Persistence/ProjectSerializerV2.h` (`<= 120` lines) + `src/Persistence/ProjectSerializerV2.cpp` (`<= 500` lines):**
   - `struct ProjectScanRef { QString filePath; QString relativePath; qint64 originalTriangles = 0; qint64 displayTriangles = 0; };`
   - `struct ProjectMetadataV2 { ProjectScanRef scanRef; QJsonObject legacyTubeData; QJsonObject rollCageData; std::vector<TopoRef> topoRefs; };`
   - JSON `schemaVersion: 2`, `"format": "TubeCAD.Project.v2"`, `"units": "mm"`:
     - Saves atomically via `QSaveFile` (`write` + `commit`).
     - Serializes: `scanRef`, `document` (name, defaults, nextObjectId), custom `referencePlanes` (`origin`, `normal`, `xAxis`, `visible`), `sketches` (plane frame, entities with exact IDs & construction flags, constraints with exact types/entity IDs/values, dimensions), `features` (all non-suppressed features: `ExtrudeFeature`, `CutExtrudeFeature`, `RevolveFeature`, `CutRevolveFeature`, `FilletFeature`, `ChamferFeature`, `TubeFeature` with exact IDs & target/base feature IDs), `bodyRegistry` summary, `topoRefs`, and optional `legacyTubeData`/`rollCageData`.
     - `loadFromFile(PartDocument& doc, ProjectMetadataV2& metaOut, const QString& path, QString* errorOut)`:
       - Validates JSON object & `schemaVersion == 2` cleanly (rejects corrupt JSON, wrong schema version, missing file without mutating `doc` until validated!).
       - Clears & rebuilds `doc` with exact IDs, resolves relative/absolute `scanRef.filePath` against the `.tcproj` directory, calls `doc.rebuild()`, verifies clean geometry!
   - Register `StepPartExporter.{h,cpp}` and `ProjectSerializerV2.{h,cpp}` in `libs/TubeCAD.Model/CMakeLists.txt`.

### Task `B4-T2`: `ProjectPersistenceController`, Unified `QUndoStack`, `Export Part STEP` & CLI `.tcproj` Loader

1. **Create `src/app/ProjectPersistenceController.{h,cpp}` (`<= 110` `.h` / `<= 320` `.cpp`):**
   - Handles:
     - `saveProject(QWidget* parent, const QString& currentProjectPath, ...)`: default filter `"TubeCAD Project v2 (*.tcproj);;Legacy Tube Project (*.tubeproj);;All Files (*)"`. Writes `.tcproj` via `ProjectSerializerV2` (embedding ScanRef + optional RollCage/Segment data) or legacy `.tubeproj` via `ProjectManager` if user explicitly picks `.tubeproj`.
     - `openProject(QWidget* parent, const QString& explicitPath = QString())`: opens `.tcproj` (via `ProjectSerializerV2`) OR legacy `.tubeproj` (via `ProjectManager`), rebuilds `FeatureTreeWidget`, `SceneBrowserPanel`, `ParametricTimelineBar`, and VTK 3D solid viewport (`setPartDocumentShape`), reloads `ScanRef` STL if present, clears & sets clean on the unified `QUndoStack`!
     - `exportPartStep(QWidget* parent)`: invokes `StepPartExporter::exportDocument(*m_partDocument, path)` exporting ONLY active 3D solid bodies in `mm`, reporting exported body count & volume cleanly!
   - Guards all non-owned Qt/VTK pointers with `QPointer<>`!
2. **Update `src/app/FusionShellController.cpp` (keep `<= 550` lines!):**
   - Add `export.part_step` (`Export Part STEP`) on Tab `5. Inspect & Export` (`Solid Export` / `Laser Cut` group), update `Open Project` / `Save Project` tooltips to mention `.tcproj`.
3. **Update `src/app/MainWindow.{h,cpp}` & `src/main.cpp`:**
   - Replace inline `onSaveProject()` / `onOpenProject()` body with `m_persistenceController` delegation, add `File -> Export Part STEP...` & Ribbon `export.part_step` binding, add public `openProjectFile(const QString& path)`, verify `MainWindow::m_undoStack` is the SINGLE unified `QUndoStack` shared by Tube commands & `SolidToolController` (`InteractionCoordinator`), refresh solid viewport/browser on Undo/Redo!
   - Lower `src/app/MainWindow.cpp` cap in `guardrails_baseline.json` to its new shrunk line count (`< 1,300`!).
   - In `src/main.cpp`, support optional positional `.tcproj` CLI argument (calling `window.openProjectFile(path)` via `QTimer::singleShot(250, ...)`) in addition to `.stl`!

### Task `B4-T3`: Headless TDD `tests/Unit/test_project_roundtrip_v2.cpp` (`ProjectRoundTripV2Test`)

- Register in `tests/CMakeLists.txt` BEFORE `tubecad_enable_directory_test_assertions()`, `#include "../Support/RequireAssertions.h"`.
- **Suite 1:** Oblique `37°` reference plane -> Sketch 1 (SolveSpace `Fixed` + `Horizontal` + `Vertical` + `Distance` 40×20, assert `DOF == 0`) -> Boss Symmetric Extrude (`depth=16`, vol `12800.0`) -> Sketch 2 (Circle `R=4` on oblique `37°`) -> Cut `ThroughAll` -> Fillet `R=1.5` via unified `CommandRegistry + InteractionCoordinator + QUndoStack` -> **Undo 2 steps** (assert vol returns to `12800.0 ± 1e-2`) -> **Redo 2 steps** (assert vol returns to `V_final ± 1e-3`) -> **Save `.tcproj`** -> **Load into empty `PartDocument`** -> `rebuild()` -> assert `|vol - V_final| <= 1e-3 mm³`, `activeBodies == 1`, `DOF == 0`, exact oblique plane frame, full timeline!
- **Suite 2:** `StepPartExporter::exportDocument()` on reloaded document -> assert `ok`, `exportedBodyCount == 1`, read back via OCCT `STEPControl_Reader` -> assert **`1` solid** (zero consumed shapes!), valid `BRepCheck`, `|stepVol - V_final| <= 1e-2 mm³`!
- **Suite 3:** Negative cases (corrupt JSON, `schemaVersion: 99`, missing file, empty document STEP export) -> clean `false` + diagnostic, zero crash!
- **Optional CLI helper (`--write-demo <tcprojPath> [stlPath]`):** generates a real oblique-37° bracket `.tcproj` referencing `PG1_aligned.stl` for Windows Computer Use #3 Gate G0 visual verification!

### Task `B4-T4`: 2-Stage Neon XHigh Review + Windows Computer Use #3 (Gate G0 Exit)

1. Release Build + Full CTest (`42/42` PASS, `ArchitectureGuardrailsTest` `0` violations).
2. Parallel 2-Stage Neon XHigh Review (`SPEC_APPROVED` + `CODE_APPROVED`).
3. **Windows Computer Use #3 (Gate G0 Exit)** on `out/vscode-build/bin/Release/TubeCAD.exe`:
   - Generate verified oblique-37° bracket `.tcproj` (referencing `PG1_aligned.stl`) into `debug_output/batch-04/gui/g0-demo-bracket.tcproj`.
   - Launch `TubeCAD.exe g0-demo-bracket.tcproj` -> visually verify BOTH `PG1_aligned.stl` LOD AND the rebuilt 3D oblique bracket solid + Scene Browser (`Scans`, `Sketches`, `Solid Bodies`) + Parametric Timeline!
   - Switch to Dark Sky + test Undo/Redo + open `Help -> About` dialog -> close About -> close `TubeCAD.exe` cleanly -> verify `TUBECAD_CLOSED_CLEANLY` & `ControlStatus(release=true)`!
   - Close `Batch 04` & **Gate G0** in `BATCH_QUEUE.json`, `UPGRADE_STATUS.md`, `WORK_LOG.md`!
