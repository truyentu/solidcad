# Slice Plan — Stage 2A (`M-AI-02` + `M-AI-01` Host-Face Slice): Persistent Topological Naming (`TopoRef v2`) & Parametric Host-Face Attachment

- **Date:** 2026-11-27
- **Mapped Functions / Gap IDs:** `G-04`, `M-AI-02`, `M-AI-01` (`Sketch::m_hostSupport`), `INS-SW-03/04/07/08` hardening
- **Spec References:**
  - `docs/architecture-ai-native-cad-blueprint-2026-11-27.md` (§1.2 `G-04`, §2.1, §2.4, §4.4)
  - `docs/upgrades/mini-cad/DECISIONS.md` (`DEC-SC-028`, `DEC-SC-029`)
- **Authorization:** User-approved `Stage 2A — Persistent Topological Naming (TopoRef v2) & Parametric Host-Face Attachment`

## 1. Objective & Non-Goals
- **Goal:** Eliminate topological fragility (`G-04`) across human and AI co-editing by upgrading `TopoRef` / `TopoRefResolver` / `SolidEdgeSelector` to a 3-tier resolution engine (`BRepTools_History` -> `SemanticFaceKey` / edge face-pair -> `BRepNet` invariant signature with `DihedralConvexity`, closed-circle axis invariance, and `bboxNormalizedCentroid`), migrating `OffsetFaceFeature` and `ShellFeature` from raw `int faceIndex` to `TopoRef` (with legacy `.tcproj` v2 backward compatibility), and anchoring 2D `Sketch` planes parametrically (`ReferencePlane` ID or 3D solid-face `TopoRef` with anti-180°-flip `U`-axis transport) through `DependencyGraph`, UI controllers, and `ProjectSerializerV2`.
- **Out of Scope:** `CadWorkspaceDocument` `.tcproj` v3 schema bump, `IFeatureDefinition` full schema migration (`M-AI-03`), `FlightRecorder` (`.tctrace`), `Phase 5` external tube unfolder (`Batch 12`), and Sheet Metal (still deferred).

## 2. Architecture Placement (4-Layer Check)
- **Layer 2 (`libs/TubeCAD.Model` — 0% VTK, 0% QtGui, 0% QtWidgets):**
  - `include/TubeCAD/Model/Core/TopoRef.h` & `src/Core/TopoRef.cpp`: `TopoRef v2` fields (`SemanticFaceKey`, `TopoGeomKind`, `DihedralConvexity`, `bboxNormalizedCentroid`, `curveRadius`, `isClosedLoop`), 3-tier face resolution, explicit `StaleMissingRef` / `Ambiguous` rejection.
  - `include/TubeCAD/Model/Core/FeatureShapeHistory.h` & `src/Core/FeatureShapeHistory.cpp`: OCCT `BRepTools_History` wrapper (`Modified` / `Generated` / `IsRemoved`) + semantic provenance propagation across Prism, Revolve, Boolean Cut/Fuse, Fillet, Chamfer, OffsetFace, Shell, HoleWizard, Rib, and TransformBody (with `StlTrimmedCap` grouping on `ExtrudeUpToStl`).
  - `include/TubeCAD/Model/Core/SolidEdgeSelector.h` & `src/Core/SolidEdgeSelector.cpp`: invariant `gp_Circ::Axis().Direction()` / `gp_Elips::Axis().Direction()` + radius for circular/elliptical edges, `bboxNormalizedCentroid`, co-edge pcurve `DihedralConvexity` (`Convex | Concave | Smooth`), and 3-tier edge resolution.
  - `include/TubeCAD/Model/Sketch/SketchWireBuilder.h` & `src/Sketch/SketchWireBuilder.cpp`: expose per-edge `sourceEntityId` provenance alongside built `TopoDS_Face` profiles.
  - `include/TubeCAD/Model/Sketch/SketchHostSupport.h` & `src/Sketch/SketchHostSupport.cpp` + `Sketch.{h,cpp}`: parametric `SketchHostSupport` (`FreePlane | ReferencePlane | SolidFace`), shortest-arc Rodrigues `U`-axis parallel transport (0°/180° flip proof), `Sketch::dependencies()`, and `StaleMissingRef` propagation to child solid features.
  - `OffsetFaceFeature.{h,cpp}` & `ShellFeature.{h,cpp}`: primary `TopoRef` (`faceRef` / `openFaceRefs`) resolution with legacy `faceIndex` / `openFaceIndices` fallback.
  - `PartDocument.{h,cpp}`, `PartDocumentBodies.cpp`, `PartHistoryOps.{h,cpp}`: host-face DAG wiring, cycle prevention, undo-detach restoration, transitive `Sketch -> Feature` downstream traversal, and `What's Wrong` diagnostics.
  - `ProjectSerializerV2*.{h,cpp}`: full `.tcproj` v2 round-trip for `TopoRef v2`, `OffsetFaceFeature::faceRef`, `ShellFeature::openFaceRefs`, and `Sketch::hostSupport`, plus backward-compatible loading of legacy `faceIndex / openFaceIndices / faceIndices`.
- **Layer 4 (`libs/TubeCAD.App/tools/solid/` & `src/app/` — `MainWindow.cpp == 380` untouched):**
  - `SolidModifyTools.{h,cpp}` + split `SolidSplitBodyTool.cpp` (keep all `.cpp <= 550` lines), `FilletChamferTool.cpp`, `SolidDirectPickCoordinator.cpp`.
  - `Instant3DManipulatorOps.{h,cpp}` & `Instant3DManipulatorCommit.cpp`.
  - `ParametricHistoryController.{h,cpp}` (`openEditSketchPlaneDialog` — actual codebase owner of `Edit Sketch Plane`) & `ParametricFeatureEditOps.cpp`.
  - `SketchSessionController.{h,cpp}` & `SolidFaceSketchCoordinator.cpp`.
- **Tests:**
  - `tests/Unit/test_stage2a_toporef_v2_and_host_face.cpp` (`Stage2ATopoRefV2AndHostFaceTest`).

## 3. Quantitative Acceptance Criteria
1. **Closed Circular Seam & `3x–5x` Scale Invariance:**
   - Rotating OCCT `gp_Circ` seam `XDirection` by `90°` / `137°` preserves `SolidEdgeSelector::resolveEdge` (`Valid`, `BRepCheck_Analyzer::IsValid() == true`).
   - Stretching plate dimensions `3x–5x` (`60 mm -> 240 mm` / `300 mm`) preserves selective `FilletFeature` and `ChamferFeature` on target end/hole edges with exact analytical volume (`|dV| <= 1e-2 mm³`).
   - `DihedralConvexity` classifies outer box edges as `Convex`, inner L-step/pocket floor edges as `Concave`, and tangent fillet boundaries as `Smooth`.
2. **Parametric Host-Face `Sketch` + `OffsetFace` + `Shell` Rebuild & `.tcproj` Round-Trip:**
   - Changing base feature thickness (`10 mm -> 28 mm`), position, or tilt angle (`20°` oblique plane) automatically updates host-attached `Sketch` frame (`|normal dot - 1| <= 1e-9`, `U`-axis dot `> 0` with zero `180°` flip) and recomputes child `Extrude` + `CutExtrude` + `OffsetFace` + `Shell` with exact volume (`|dV| <= 1e-3 mm³`) both live and after `.tcproj` save/load round-trip.
   - Legacy `.tcproj` JSON containing only `faceIndex` / `openFaceIndices` / `faceIndices` loads cleanly without error.
3. **Explicit `StaleMissingRef` / `Ambiguous` Safety (Zero Silent Wrong-Face Application):**
   - Deleting the originating `Sketch` entity (e.g., hole circle or boss wall segment) that generated a referenced face/edge transitions `TopoResolveResult::state` to `TopoRefState::StaleMissingRef` and marks dependent `Fillet` / `OffsetFace` / `Shell` / `Sketch` invalid cleanly with zero crash and zero misapplication onto surviving faces.
4. **Full Build, Regression & Guardrails:**
   - `out/vscode-build/bin/Release/TubeCAD.exe` rebuilt and relinked cleanly (`exit 0`).
   - Full Release `CTest` (`76/76` including `Stage2ATopoRefV2AndHostFaceTest` & `ArchitectureGuardrailsTest`) `100% PASS`.
   - `check_guardrails.ps1` `0` violations, `MainWindow.cpp == 380 <= 380`.

## 4. Execution Sequence
1. Write initial `tests/Unit/test_stage2a_toporef_v2_and_host_face.cpp` reproducing circular-seam rotation & `4x` stretch failure -> build & observe `RED`.
2. Expand `test_stage2a_toporef_v2_and_host_face.cpp` to cover all Stage 2A contracts (3-tier `TopoRef v2`, `OffsetFace`/`Shell` migration + legacy JSON, `Sketch` `m_hostSupport` thickness/translation/tilt + `.tcproj` round-trip, `StaleMissingRef` deletion safety).
3. Implement Layer 2 (`TopoRef v2`, `FeatureShapeHistory`, `SolidEdgeSelector`, `SketchWireBuilder`, `SketchHostSupport`, `OffsetFaceFeature`, `ShellFeature`, `PartDocument*`, `PartHistoryOps`, `ProjectSerializerV2*`) -> verify `Stage2ATopoRefV2AndHostFaceTest` `GREEN`.
4. Implement Layer 4 (`SolidModifyTools` + `SolidSplitBodyTool`, `FilletChamferTool`, `Instant3DManipulator*`, `ParametricHistoryController`, `ParametricFeatureEditOps`, `SketchSessionController`, `SolidFaceSketchCoordinator`, `SolidDirectPickCoordinator`).
5. Close any locked `TubeCAD.exe`, run full Release build + `76/76` CTest + `check_guardrails.ps1`, relaunch `TubeCAD.exe` cleanly (`ControlStatus(release=true)`), and update `DECISIONS.md`, `UPGRADE_STATUS.md`, and `WORK_LOG.md`.
