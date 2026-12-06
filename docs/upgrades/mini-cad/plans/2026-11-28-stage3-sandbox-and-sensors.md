# Slice Plan: Stage 3 — Headless Sandbox RPC, Multi-Modal Spatial Sensors & Closed-Loop DFM Verifier (`M-AI-05 + M-AI-06`, `AD-02..AD-04`)

- **Date:** `2026-11-28`
- **Task ID:** `STAGE-3` (`M-AI-05`, `M-AI-06` per `docs/architecture-ai-native-cad-blueprint-2026-11-27.md` §2.4, §3.1, §3.2, §3.3, §4.1, §4.2, §4.4)
- **Authorization:** User-approved `Stage 3` execution scope (`DEC-SC-028..031`).
- **Status:** `VERIFIED` (`78/78` Release CTest PASS, `0` guardrail violations across `632` C++ files, `TubeCAD.exe` & `tubecad_worker.exe` relinked & verified).

## 1. Quantitative Acceptance Criteria

1. **`BRepTopologyExtractor` & `CadContextSnapshot` v1 (`AD-02` + `AD-04` — Layer 2 `0%` VTK/QtGui/QtWidgets):**
   - `BRepTopologyExtractor` extracts deterministic `BRepNet`-style winged half-edge topology (`brepWingedGraph`) for all Active Solid Bodies (`"B1.F1"`, `"B1.E5"`) and Tube Members (`"T1"`, `"T1.F1"`, `"T1.E1"`), classifying surface/curve types, exact area/length/radius, adjacent face pairs, dihedral angle, and `Convex | Concave | Smooth` edge convexity.
   - Lossless bidirectional `Handle <-> TopoRef v2` mapping enables direct `"B1.E*"` / `"B1.F*"` string handles inside `CadTransaction` (`Fillet`, `Chamfer`, `Shell`, `OffsetFace`), matching direct `TopoRef v2` volume within `|dV| <= 1e-4 mm³` and rejecting unknown handles cleanly (`ERR_UNKNOWN_TOPO_HANDLE`).
   - `CadContextSnapshot` v1 packages the 4-tier hierarchy (`globalAndScan`, `parametricDag`, `brepWingedGraph`, `visualSensors`, `structuredDiagnostics`) across `Compact | Standard | Full` detail levels, paired with on-demand `Point2CAD` analytic queries (`scan.fit_plane`, `scan.fit_cylinder`, `scan.extract_stud`, `scan.raycast`, `scan.live_section` executing in `< 5 ms` on `ImmutableRawMesh` + `ScanBvh`).
2. **Dual-Mode Orthographic Visual Sensors (`CpuOrthoIdShader` + `HlrSvgExporter` + `VtkOffscreenSensor` — `AD-04`):**
   - `CpuOrthoIdShader` (100% pure CPU, `0` OpenGL, `0` QtGui, `0` VTK) renders a `1024×1024` `2×2` orthographic quad sheet (`Front`, `Top`, `Right`, `Iso-Ortho`) with exact per-pixel Z-buffer and Face/Body ID-buffer, placing `Set-of-Mark` labels (`"B1.F1"`, `"B1.E5"`, `"T1"`) strictly on unoccluded visible elements (`0` labels on occluded faces, `0` label bounding-box overlap).
   - `HlrSvgExporter` (`OCCT TKHLR`) exports analytic `2×2` orthographic `.svg` drawings containing both solid visible strokes (`hlr-visible`) and dashed hidden-line strokes (`hlr-hidden`).
   - `VtkOffscreenSensor` (`VTK::IOImage` in `libs/TubeCAD.Viewer`) enforces `ParallelProjectionOn()` for Desktop Co-Pilot viewport capture.
3. **Multi-Process `tubecad_worker` (`sandbox-rpc` & `replay-trace`), Zero-Copy Read-Only Shared Memory & `VerifierLoop` (`AD-03`):**
   - `ScanSharedMemoryPublisher` / `ScanSharedMemoryClient` publish and attach `ImmutableRawMesh` + `ScanBvh` via OS Read-Only Shared Memory (`FILE_MAP_READ` / `PAGE_READONLY`) in `< 5 ms` with zero vertex/BVH heap duplication; cross-process `scan.query_analytic` matches in-process results within `<= 1e-6`.
   - `VerifierLoop` evaluates deterministic geometry/topology health (`BRepCheck`, `DangEL == 0 mm`, `SIR == 0%`, `TopoRef v2` intact, `SolveSpace` `0` conflicts) + all 5 Shop-Floor DFM Oracles (`BentTubeValidator`, `TubeNotchEngine` Laser `ID` `pen == 0.000 mm`, `StlCollisionClearanceMap`, `VirtualWrenchClearanceChecker` DIN 3124 & `TigTorchClearanceChecker` 24-pt, `FlatPlateDxfExporter`), returning normalized $R_{\text{total}} \in [-10, +10]$ (`R_total = -10.0` for invalid geometry, and strictly `R_total(DFM-violating) < R_total(DFM-clean)`).
   - `tubecad_worker` supports `--mode=sandbox-rpc` (`stdio` JSON-RPC 2.0 / MCP-compatible: `workspace.capture_snapshot`, `scan.query_analytic`, `sandbox.verify_candidate`, `workspace.stage_or_commit`) and `--mode=replay-trace` (deterministic `.tctrace.jsonl` replay verifying state hashes/volumes and emitting `Ortho 2×2 PNG`, `TKHLR SVG`, `BRepNet JSON`).
4. **Guardrails & Regression:**
   - Every new `.h <= 220` lines, `.cpp <= 550` lines, `MainWindow.cpp <= 380` lines, `0%` VTK/QtGui/QtWidgets in Layer 1–2, `ArchitectureGuardrailsTest` `0` violations, and `100%` Release CTest PASS.

## 2. Planned File Touch Map (Layers 1–4)

- **Layer 1 (`libs/TubeCAD.Scan` — `0%` Qt/OCCT/VTK):**
  - `include/TubeCAD/Scan/{ImmutableRawMesh.h,ScanBvh.h,ScanSharedMemory.h}`
  - `src/{ImmutableRawMesh.cpp,ScanBvh.cpp,ScanBvhQueries.cpp,ScanSharedMemory.cpp,GridLodBuilder.cpp,LiveSectionSlicer.cpp,ScanAlignment.cpp,ScanCylinderAndStudFit.cpp,ScanFilteredLod.cpp,ScanPlaneAndSphereFit.cpp,ScanPrepOps.cpp,ScanRegionGrowing.cpp}`
- **Layer 2 (`libs/TubeCAD.Model`, `libs/TubeCAD.Workspace` — `0%` VTK/QtGui/QtWidgets):**
  - `libs/TubeCAD.Model/include/TubeCAD/Model/Parametric/ParamTypes.h`, `src/Parametric/ParamTypes.cpp`, `src/Features/VirtualWrenchClearance.cpp`
  - `libs/TubeCAD.Workspace/CMakeLists.txt`
  - `libs/TubeCAD.Workspace/include/TubeCAD/Workspace/{CadWorkspaceDocument.h,FlightRecorder.h,BRepTopologyExtractor.h,ScanAnalyticQueryEngine.h,CpuOrthoIdShader.h,HlrSvgExporter.h,CadContextSnapshot.h,VerifierLoop.h,SandboxRpcEngine.h}`
  - `libs/TubeCAD.Workspace/src/{CadWorkspaceDocument.cpp,FlightRecorder.cpp,BRepTopologyExtractor.cpp,ScanAnalyticQueryEngine.cpp,PngAndFontCodec.h,PngAndFontCodec.cpp,CpuOrthoIdShader.cpp,HlrSvgExporter.cpp,CadContextSnapshot.cpp,VerifierLoop.cpp,SandboxRpcEngine.cpp,TraceReplayRunner.cpp}`
- **Layer 3 (`libs/TubeCAD.Viewer`):**
  - `libs/TubeCAD.Viewer/CMakeLists.txt`, `include/TubeCAD/Viewer/Sensors/VtkOffscreenSensor.h`, `src/Sensors/VtkOffscreenSensor.cpp`
- **Layer 4 / CLI & Tests:**
  - `CMakeLists.txt`, `src/cli/tubecad_worker_main.cpp`, `tests/CMakeLists.txt`, `tests/Unit/test_stage3_sandbox_and_sensors.cpp`
