# Slice Plan: Stage 4 (`Stage 4A -> Stage 4B`) — `TubeScript` DSL, `tubecad-ai-sidecar`, 40-Case `AI-CAD Eval Suite`, `Local IPC Bridge` & `Spatial Co-Pilot UX (L0..L3)` (`M-AI-07 + M-AI-08 + M-AI-09`)

- **Date:** `2026-11-28`
- **Task ID:** `STAGE-4` (`Stage 4A`: `M-AI-07 + M-AI-08` -> `Stage 4B`: `M-AI-09`)
- **References:** `docs/upgrades/mini-cad/UPGRADE_STATUS.md`, `DEC-SC-028..031`, `docs/architecture-ai-native-cad-blueprint-2026-11-27.md` (§2.2, §2.4, §3.1, §3.2, §3.3, §4.2, §4.3, §4.4)
- **Authorization:** Continuous `Stage 4A -> Stage 4B` execution authorized by user (`Phase 5 / Batch 12` & `Sheet Metal` excluded).

## 1. Quantitative Acceptance Criteria

### Stage 4A (`M-AI-07 + M-AI-08`)
1. **Layer 1–2 Hardening (`libs/TubeCAD.Workspace`, `libs/TubeCAD.Scan`, `libs/TubeCAD.Model` — `0%` VTK/QtGui/QtWidgets):**
   - `CpuOrthoIdShader` supports local **3D ROI Crop/Zoom** (`hasRoiBox` / `roiMinMm..roiMaxMm` and `focusHandles` `"B1.F*"`/`"B1.E*"`), adaptive deflection, and priority boost so small holes/chamfers receive unoccluded `Set-of-Mark` labels (`0` occluded labels, `0` box overlap); exposed in `CadContextSnapshotBuilder` & `workspace.capture_snapshot`.
   - `CadTransaction` supports reversible `CreateSketchOp`, `CreateDatumPlaneOp`, and `WorkspaceDomainOp` (`tube.bent_member`, `tube.cut_weld_member`, `tube.notch`, `tube.auto_notch_all`, `tube.mirror`, `tube.corner_gusset`, `tube.tab_and_slot`, `tube.end_cap`, `scan.transform`, `scan.crop_box`) with lossless undo/redo and handle resolution.
   - `ScanSharedMemory` verified on real `PG1_aligned.stl` (`366,432,134` bytes / `7,328,641` triangles) across `6` (`4..8`) concurrent `tubecad_worker --mode=sandbox-rpc` processes: `attachTimeMs < 5.0 ms`, `hasMaterializedVectorCopy() == false` (`0` RAM copy), and clean OS handle reclamation upon both graceful exit and abrupt worker kill (`QProcess::kill()`).
2. **`TubeScript` Safe AST Compiler & `tubecad-ai-sidecar` (`tools/tubecad-ai-sidecar/`, Python 3):**
   - Pure `ast`-whitelisted compiler (`0` `eval`/`exec`, rejects imports/dunders/unbounded loops) compiling `Sketch 2D`, `Solid` (`FeatureRegistry` + `"B1.F*"`/`"B1.E*"`), and `Tube/Notch/Gusset` macros into canonical `CadTransaction` JSON.
   - Standalone `tubecad-ai-sidecar`: binary `Content-Length` MCP `stdio` client + worker pool, 2-phase closed-loop verification (`Phase 1` `VerifierLoop` up to 3 repair rounds + `Phase 2` `CADCodeVerify` Visual QA), `Best-of-N` ranking by $R_{\text{total}}$, pluggable providers (`MockDeterministic` default offline, `OpenAI-compatible / Ollama / vLLM`, `Gemini` via env/config, `0` hardcoded keys, `0` LLM SDK/prompt in C++).
3. **40-Case `AI-CAD Eval Suite` (`tools/ai-eval/`, `L1..L4`):**
   - `40` standardized tasks (`10` `L1` 2D Sketch & Flat DXF; `10` `L2` Scan-Referenced Bracket; `10` `L3` Multi-Feature Solid & `TopoRef v2`; `10` `L4` Roll Cage + Laser `ID` Notch + Gusset + DFM) with Golden Traces/References.
   - `Track B1` (`Stage4SidecarAndEvalTest`, CTest label `AI_REPLAY`, `0` LLM, `100%` offline) and `Track B2` (`tools/ai-eval/run_benchmark.py --model <id>`) computing all 6 quantitative metrics and appending `debug_output/ai_eval/eval_ledger.jsonl`.

### Stage 4B (`M-AI-09`)
1. **`Local IPC Bridge` (`QLocalServer` / Windows NamedPipe):**
   - Lifecycle gated by `L0..L3`: strictly disabled in `L0` (`0` pipe, `0` SHM, `0 MB` sidecar); serves `workspace.capture_snapshot`, `scan.query_analytic`, `sandbox.verify_candidate`, and `workspace.stage_or_commit` (`GhostPreview | CommitUndoable`) + `ScanSharedMemory` publishing when enabled (`L2/L3`).
2. **`Spatial Co-Pilot UX (L0..L3)` (`MainWindow.cpp = 380 <= 380`):**
   - `L0`: Pure offline default (`0` IPC, `0` sidecar, `0` network).
   - `L1`: Non-intrusive silent assistant (`SolveSpace` 1-click conflict fix, STL hole/stud bolt `M5..M20` suggestion, early DFM warning).
   - `L2`: Translucent 3D `Ghost Preview` (`0` mutation to live tree) + `[✓ Accept (Tab) | ✎ Tune in Card | ✕ Reject (Esc)]`; `Tab` commits real `CadTransactionUndoCommand` onto `QUndoStack` + `FlightRecorder` (`Esc`/reject/tune hides cleanly & records DPO pair).
   - `L3`: `Ctrl+K` Goal-Directed ROI Agent Palette (attaches active selection/STL ROI, dispatches asynchronously to `tubecad-ai-sidecar` keeping viewport `60 FPS`, stages `Ghost Preview` with `DFM Verified` badge).
3. **Final Verification:**
   - `Stage4CopilotBridgeAndUxTest` + full Release `CTest` `100% PASS` + `check_guardrails.ps1` `0` violations + live Windows Computer Use on `TubeCAD.exe` (`Photo Booth` & `Dark Sky` screenshots in `debug_output/stage4-copilot-eval/`, `ControlStatus(release=true)`).

## 2. Planned File Touch Map

- **Layer 1 (`libs/TubeCAD.Scan`):** `src/ScanSharedMemory.cpp`
- **Layer 2 (`libs/TubeCAD.Model`, `libs/TubeCAD.Workspace`):**
  - `libs/TubeCAD.Model/include/TubeCAD/Model/Parametric/IFeatureDefinition.h`
  - `libs/TubeCAD.Model/include/TubeCAD/Model/Transactions/CadTransaction.h`
  - `libs/TubeCAD.Model/src/Transactions/{CadTransactionCodec.cpp,CadTransactionHelpers.h,CadTransactionHelpers.cpp,CadTransactionExecutor.cpp}`
  - `libs/TubeCAD.Workspace/CMakeLists.txt`
  - `libs/TubeCAD.Workspace/include/TubeCAD/Workspace/{CpuOrthoIdShader.h,CadContextSnapshot.h,CadWorkspaceDocument.h,FlightRecorder.h,LocalIpcBridge.h}`
  - `libs/TubeCAD.Workspace/src/{CpuOrthoRoiHelpers.h,CpuOrthoRoiHelpers.cpp,CpuOrthoIdShader.cpp,CadContextSnapshot.cpp,SandboxRpcEngine.cpp,BRepTopologyHandleResolver.cpp,WorkspaceDomainOps.h,WorkspaceDomainOps.cpp,CadWorkspaceDocument.cpp,FlightRecorder.cpp,LocalIpcBridge.cpp,HlrSvgExporter.cpp,ScanAnalyticQueryEngine.cpp,TraceReplayRunner.cpp}`
- **Layer 4 (`libs/TubeCAD.UI`, `libs/TubeCAD.App`, `src/app/` — `MainWindow.cpp` untouched at `380` lines):**
  - `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/ParametricTimelineBar.h`, `src/Shell/ParametricTimelineBar.cpp`
  - `libs/TubeCAD.App/include/TubeCAD/App/Commands/CadTransactionUndoCommand.h`, `src/Commands/CadTransactionUndoCommand.cpp`
  - `src/app/{SpatialCopilotOverlays.h,SpatialCopilotOverlays.cpp,SpatialCopilotController.h,SpatialCopilotController.cpp,SpatialCopilotAssistAndSidecar.cpp,WorkspaceStage2BWiring.cpp}`
- **Sidecar & Eval (`Python 3`):**
  - `tools/tubecad-ai-sidecar/{sidecar_cli.py,tubecad_sidecar/__init__.py,tubecad_sidecar/tubescript_compiler.py,tubecad_sidecar/mcp_worker_pool.py,tubecad_sidecar/providers.py,tubecad_sidecar/orchestrator.py}`
  - `tools/ai-eval/{scan_fixture_gen.py,tasks_l1_l2.py,tasks_l3_l4.py,run_benchmark.py}`
- **Tests:** `tests/CMakeLists.txt`, `tests/Unit/test_stage4_sidecar_and_eval.cpp`, `tests/Unit/test_stage4_copilot_bridge_and_ux.cpp`


## Gate 4A -> 4B Checkpoint (2026-11-28)
- **Status:** `STAGE_4A_COMPLETE` — proceeding automatically to `Stage 4B` (`M-AI-09`).
- **Verification Evidence:**
  - `Stage4SidecarAndEvalTest` (`AI_REPLAY`): **PASSED** (`Suites A..D`: `CpuOrthoIdShader` ROI Crop/Zoom, `PG1_aligned.stl` 6-worker attach `0.046..0.065 ms < 5 ms` + abrupt kill handle reclamation, `TubeScript` AST security & unified `CadTransaction` Undo/Redo, 2-phase closed-loop self-repair + `40/40` `L1..L4` AI-CAD Eval Suite `100%` pass + `40/40` Track B1 `--mode=replay-trace` `100%` pass).
  - Full Release `CTest`: **`79/79` PASSED (`100%`)**.
  - `check_guardrails.ps1` & `ArchitectureGuardrailsTest`: **`0` violations** across `638` C++ files.
- **Next Action:** Execute `Stage 4B` TDD (`RED -> GREEN`): `LocalIpcBridge` (`QLocalServer` NamedPipe), `SpatialCopilotController` & `SpatialCopilotOverlays` (`L0..L3` + `Ctrl+K` + `Tab` Accept / `Esc` Reject + DPO trace), `Stage4CopilotBridgeAndUxTest`, full `80/80` Release CTest, and live Windows Computer Use verification (`Photo Booth` & `Dark Sky`).


## Stage 4B Final Completion Checkpoint (2026-11-28)
- **Status:** `STAGE_4_COMPLETE` (`Stage 4A + Stage 4B` CLOSED).
- **Verification Evidence:**
  - `Stage4CopilotBridgeAndUxTest` (`Suites A..D`): **PASSED (`0.70s`)** — verified `L0` offline zero-IPC/zero-SHM, `L1` silent SolveSpace conflict fix & STL `M10` bolt suggestion, `L2` NamedPipe `GhostPreview -> Tab Commit -> Ctrl+Z Undo` & `Esc -> Alternative Commit` DPO pair in `.tctrace.jsonl`, and `L3` `Ctrl+K` asynchronous sidecar round-trip keeping main Qt event loop non-blocking.
  - Full Release `CTest`: **`80/80` PASSED (`261.34s`, `100%`)** ([ctest_full_80_of_80.log](../../../../debug_output/stage4-copilot-eval/ctest_full_80_of_80.log)).
  - `check_guardrails.ps1` & `ArchitectureGuardrailsTest`: **`0` violations** across **`645` first-party C++ files** (`MainWindow.cpp = 380 <= 380`, `32` ratchets, `legacyCoreVtkAllowlist: 0`, [guardrails_stage4b.log](../../../../debug_output/stage4-copilot-eval/guardrails_stage4b.log)).
  - Live Windows Computer Use (`out/vscode-build/bin/Release/TubeCAD.exe`, `PID 7696`, `Photo Booth` & `Dark Sky`): verified `L0` default (`0` workers), `L1/L2/L3` mode strip, `Ctrl+K` palette, translucent 3D `Ghost Preview` + `[✓ DFM Verified]` + `Tab` Accept + `Ctrl+Z` Undo ([05_photo_booth_ghost_preview_verified.png](../../../../debug_output/stage4-copilot-eval/05_photo_booth_ghost_preview_verified.png), [06_photo_booth_tab_accepted_committed.png](../../../../debug_output/stage4-copilot-eval/06_photo_booth_tab_accepted_committed.png), [09_dark_sky_roll_cage_ghost_preview.png](../../../../debug_output/stage4-copilot-eval/09_dark_sky_roll_cage_ghost_preview.png), [10_dark_sky_roll_cage_accepted.png](../../../../debug_output/stage4-copilot-eval/10_dark_sky_roll_cage_accepted.png)), and `ControlStatus(release=true)`.


## Round-2 Independent Adversarial Review & Hardening Checkpoint (2026-11-29)
- **Status:** `STAGE_4_HARDENED_AND_VERIFIED` (`Suites A..E` across both Stage 4A & Stage 4B).
- **Defects Found & Fixed (`RED -> GREEN`):**
  1. **`[✎ Tune in Card]` Dead No-Op:** Fixed `tuneGhostInCommandCard()` + `WorkspaceStage2BWiring.cpp` to commit the Ghost Proposal onto `QUndoStack` and open `ParametricHistoryController::openEditFeatureCard(createdFeatureId)` on `3. 3D Part` (replacing dead `"cmd.solid.*"` IDs), emitting `"trigger": "ghost_rejected_or_tuned"` DPO pairs on subsequent edit.
  2. **Live `L1/L2/L3` Workbench Hooks & Reload Race:** Wired live `L1` STL BVH raycast bolt suggestion (`probeScanBoltSuggestion`), `L2` 2-tube intersection auto-complete (`TubeFrameController::assemblyUpdated` -> `proposeContextualAutoComplete`) & auto-dismiss on tool/sketch activation, `L3` `--focus-handles` + `CropBox` ROI forwarding, and mid-flight sidecar cancellation (`m_queryGeneration` + `cancelActiveQueryAndClearGhost`) on `.tcproj` reload.
  3. **Multi-Domain Ghost DPO Hash & Duplicate Preview Bodies:** Included `computeExtraDomainHash()` in `LocalIpcBridge` `prop.contextStateHash`, emitted `"trigger": "ghost_rejected_or_tuned"` in `FlightRecorder`, and filtered unchanged `baseBodyIds` out of `GhostProposal::previewShape`.
  4. **Eval Anti-Cheat (`golden_references.json` + `cadBBoxMm`) & Tier-L3 Non-Bypass:** Added independent Golden References (`expected_volume_mm3` + `expected_bbox_mm`) for all `40` tasks, upgraded `_compute_bbox_and_vol_iou` to 3D AABB-gated Volumetric IoU on `cadBBoxMm` (`0` self-comparison fallback), and replaced `L3` `stepwise_builder` bypass with genuine `_run_stepwise_provider_loop`.
  5. **AST `AugAssign`/DoS/`TypeError` Recovery & Loopback HTTP Providers (`OpenAI/Ollama` + `Gemini`):** Fixed `*=`/`/=`, bounded `** <= 64` & seq repeat `<= 256`, caught missing-arg `TypeError` as `TubeScriptCompileError` for 3-round repair, stripped `"gemini:"` prefix in `GeminiProvider`, and forwarded ROI `placedSomHandles` in `VerifierLoop` (`VQA_05`).
- **Verification Evidence:**
  - Full Release `CTest`: **`80/80` PASSED (`313.79s`, `100%`)** ([ctest_full_80_of_80_r2.log](../../../../debug_output/stage4-copilot-eval/ctest_full_80_of_80_r2.log), [ctest_stage4_r2_release.xml](../../../../debug_output/stage4-copilot-eval/ctest_stage4_r2_release.xml)).
  - `check_guardrails.ps1` & `ArchitectureGuardrailsTest`: **`0` violations** across `645` C++ files (`MainWindow.cpp = 380 <= 380`, [guardrails_stage4b_r2.log](../../../../debug_output/stage4-copilot-eval/guardrails_stage4b_r2.log)).
  - Live Windows Computer Use (`PID 12456`, `TubeCAD.exe` `7,289,856` bytes, `tubecad_worker.exe` `3,094,016` bytes): verified `L0` default ([12_r2_l0_offline_default.png](../../../../debug_output/stage4-copilot-eval/12_r2_l0_offline_default.png)), `Ctrl+K` Ghost Preview ([16_r2_flange_ghost_staged.png](../../../../debug_output/stage4-copilot-eval/16_r2_flange_ghost_staged.png)), live **`[✎ Tune in Card]`** opening `Edit FlangeBracket` card & `Instant3D` ([17_r2_tune_in_card_photo_booth.png](../../../../debug_output/stage4-copilot-eval/17_r2_tune_in_card_photo_booth.png)), tuning `10 -> 18 mm` & committing in `Dark Sky` ([18_r2_tuned_18mm_dark_sky.png](../../../../debug_output/stage4-copilot-eval/18_r2_tuned_18mm_dark_sky.png), [20_r2_tuned_committed_dark_sky.png](../../../../debug_output/stage4-copilot-eval/20_r2_tuned_committed_dark_sky.png)), `Ctrl+Z` atomic Undo back to clean `L0` ([21_r2_undone_clean_l0.png](../../../../debug_output/stage4-copilot-eval/21_r2_undone_clean_l0.png)), `0` orphan workers, and `ControlStatus(release=true)`.
