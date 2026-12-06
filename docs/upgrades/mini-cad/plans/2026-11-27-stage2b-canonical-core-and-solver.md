# Slice Plan: Stage 2B — Dual-Native Core Part 2 (`G-05`, `G-06`, `G-08`, `AD-02`, `AD-05`)

- **Date:** `2026-11-27`
- **Task ID:** `STAGE-2B` (`M-AI-01`, `M-AI-03`, `M-AI-04` partial per `docs/architecture-ai-native-cad-blueprint-2026-11-27.md`)
- **Authorization:** User-approved `Stage 2B` execution scope (`DEC-SC-028..030`).

## 1. Quantitative Acceptance Criteria

1. **SolveSpace Process Safety & Two-Stage Conflict Diagnostics (`G-05`, `G-08`):**
   - `Platform::FatalError` in `libslvs` never calls `abort()`; it cleans temporary arena allocations (`Platform::FreeAllTemporary()`) and throws an internal exception caught at the `Slvs_Solve` boundary, returning `SLVS_RESULT_FATAL_ERROR`.
   - `SketchSolver::solve()` serializes access to `libslvs` globals (`SK`, `SYS`, `dragged`) with a process-wide `std::mutex`; `StepPartExporter` and `StepHardwareImporter` serialize OCCT `Interface_Static` mutations with a shared `std::mutex`. Concurrent multi-threaded execution (`8` threads × `50` iterations) completes with `0` crashes/races.
   - Normal solves keep `sys.calculateFaileds = 0`; only `SLVS_RESULT_INCONSISTENT` / `SLVS_RESULT_DIDNT_CONVERGE` trigger Stage 2 (`calculateFaileds = 1` + `failedBuf`) and map 2-hop (`Slvs_hConstraint -> solverConstraintId -> SketchConstraintRecord::id`, deduplicating 3-handle `Tangent` / `Equal`) into `Sketch::conflictingConstraintIds()`, surfaced to Sketch UI & `What's Wrong`.
2. **Canonical `IFeatureDefinition` + `FeatureRegistry` & `CadTransaction` (`G-06`, `AD-02`):**
   - `ParamValue` / `ParamBag` preserve IEEE-754 `double` (`mm` / `deg`) alongside `std::optional<QString> expression`.
   - `FeatureRegistry` covers all `17` Solid features (`Extrude`, `CutExtrude`, `Revolve`, `CutRevolve`, `Fillet`, `Chamfer`, `HoleWizard`, `Sweep`, `Loft`, `Rib`, `OffsetFace`, `Shell`, `SplitBody`, `Pattern3D`, `TransformBody`, `ImportedBody`, `Boolean`); round-trip `extractParams -> validate -> createInstance -> applyParams -> recompute` matches B-Rep volume within `|dV| <= 1e-4 mm³`.
   - `CadTransaction` AST (`CreateFeatureOp`, `UpdateFeatureParamsOp`, `DeleteFeatureOp`, `SetSuppressedOp`, `SetRollbackIndexOp`, `PatchSketchOp`) + `CadTransactionUndoCommand` use real `detachFeatureForUndo` / `restoreDetachedFeature` (`0` ghost features, `0` mutation of user `isSuppressed`).
   - `SketchConstraintController` supports `QUndoStack` for adding, editing, and removing constraints and dimensions; `ParametricFeatureEditOps` routes through `FeatureRegistry` + `CadTransactionUndoCommand`; `tubecad_worker --mode=export-ai-schema` exits `0` with valid JSON Schema.
3. **Unified `CadWorkspaceDocument` & Lock-Free `FlightRecorder` (`AD-05`):**
   - `libs/TubeCAD.Workspace` (`0%` VTK/QtGui/QtWidgets, enforced by `strictNoGuiOrVtkPrefixes`) unifies `PartDocument`, `ProjectScanRef` + `ProjectScanStateV2`, and `TubeCore::TubeFrameAssembly`, reading 100% of `.tcproj` `schemaVersion: 2` files and reading/writing `.tcproj` `schemaVersion: 3`.
   - `FlightRecorder` enqueues via a lock-free bounded atomic ring buffer to a background JSONL writer (`debug_output/traces/*.tctrace.jsonl`, local-only, toggleable), coalesces `Instant3D`/Sketch drags on release, and emits DPO `(Rejected, Chosen)` records on `Commit -> Undo -> Commit` and immediate `Edit Feature` parameter corrections.
4. **Guardrails & Regression:**
   - Every new `.h <= 220` lines, `.cpp <= 550` lines, `MainWindow.cpp <= 380` lines, `ArchitectureGuardrailsTest` `0` violations, and `100%` Release CTest PASS.

## 2. Planned File Touch Map (Layers 2–4)

- **Layer 2 (`TubeCAD.Solver`, `TubeCAD.Model`, `TubeCAD.Workspace`):**
  - `libs/TubeCAD.Solver/thirdparty/solvespace/include/slvs.h`, `src/slvs/lib.cpp`
  - `libs/TubeCAD.Solver/include/TubeCAD/Solver/Sketch/{ConstraintTypes.h,SketchSolver.h}`
  - `libs/TubeCAD.Solver/src/Sketch/{SketchSolverImpl.h,SketchSolverSystemBuilder.cpp,SketchSolver.cpp}`
  - `libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/Sketch.h`, `src/Sketch/{Sketch.cpp,SketchDimensions.cpp}`
  - `libs/TubeCAD.Model/src/Persistence/{StepStaticMutex.h,StepPartExporter.cpp}`, `src/Features/ImportedBodyFeature.cpp`
  - `libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartHistoryOps.h`, `src/Documents/PartHistoryOps.cpp`
  - `libs/TubeCAD.Model/include/TubeCAD/Model/Parametric/{ParamTypes.h,IFeatureDefinition.h}`
  - `libs/TubeCAD.Model/src/Parametric/{ParamTypes.cpp,FeatureRegistry.cpp,FeatureDefsSketchBased.cpp,FeatureDefsEdgeAndHole.cpp,FeatureDefsModifyAndBody.cpp}`
  - `libs/TubeCAD.Model/include/TubeCAD/Model/Transactions/CadTransaction.h`
  - `libs/TubeCAD.Model/src/Transactions/{CadTransactionCodec.cpp,CadTransactionExecutor.cpp}`
  - `libs/TubeCAD.Workspace/{CMakeLists.txt,include/TubeCAD/Workspace/FlightRecorder.h,include/TubeCAD/Workspace/CadWorkspaceDocument.h,src/FlightRecorder.cpp,src/CadWorkspaceDocument.cpp}`
- **Layer 4 (`TubeCAD.AppCore`, `src/app/`, `src/cli/`):**
  - `libs/TubeCAD.App/include/TubeCAD/App/Commands/CadTransactionUndoCommand.h`, `src/Commands/CadTransactionUndoCommand.cpp`
  - `src/app/{SketchConstraintController.h,SketchConstraintController.cpp,ParametricHistoryController.h,ParametricHistoryController.cpp,ParametricFeatureEditOps.cpp,Instant3DManipulatorCommit.cpp,ProjectPersistenceController.cpp,WorkspaceStage2BWiring.h,WorkspaceStage2BWiring.cpp,SolidWorksInspireWiring.cpp}`
  - `src/ui/{SketchToolbar.h,SketchToolbar.cpp}`
  - `src/cli/tubecad_worker_main.cpp`, `CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/Unit/test_stage2b_canonical_core_and_solver.cpp`
