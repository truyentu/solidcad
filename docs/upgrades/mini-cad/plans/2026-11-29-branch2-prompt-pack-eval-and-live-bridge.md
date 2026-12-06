# Execution Plan — Stage 4 Branch 2: `TubeScript` Prompt Pack, Blind Track B2 Eval Engine & Antigravity Live Spatial Co-Pilot Bridge (`DEC-SC-033`)

- **Date:** 2026-11-29
- **Slice / Decision ID:** `STAGE4-BRANCH2-LIVE-BRIDGE` (`DEC-SC-033`)
- **Upstream Baseline:** `DEC-SC-032` (`Stage 4A + 4B` CLOSED, `80/80` Release `CTest` PASS, `645` C++ files `0` guardrail violations, `MainWindow.cpp = 380 <= 380`)
- **Authorization:** User confirmed `"đồng ý"` for Branch 2 (`Prompt & Context Pack` + `Blind Checkpointed Track B2 Eval Harness` + `Antigravity <-> TubeCAD.exe Live Spatial Co-Pilot Bridge` + TDD/Release Build/Live Windows Computer Use).

## 1. Scope & Hard Architectural Invariants

1. **Platform & Credential Safety:**
   - Zero internal token/cookie scraping, zero undocumented port probing, zero hardcoded API keys.
   - `GeminiProvider` authenticates strictly via HTTP header `x-goog-api-key` (never `?key=` URL query parameter).
   - Both `GeminiProvider` and `OpenAiCompatibleProvider` implement bounded exponential `retry/backoff` (honoring numeric `Retry-After`) on HTTP `429` and `503`.
2. **4-Layer C++ Guardrails:**
   - `src/app/MainWindow.cpp` remains `380 <= 380` lines (untouched).
   - All touched/added headers `<= 220` lines, `.cpp` files `<= 550` lines, `0%` VTK/QtGui/QtWidgets in Layers 1–2, `0` violations in `check_guardrails.ps1`.
   - `L0_Offline` and `L1_SilentAssist` preserve `0` open NamedPipes and `0` `ScanSharedMemory` mappings.
3. **Anti-Leakage Benchmark Integrity:**
   - Non-mock providers NEVER receive `canonical_tubescript`, `suboptimal_tubescript`, `canonical_transaction`, `suboptimal_transaction`, `mock_step_synthesizers`, `expected_volume_mm3`, `expected_bbox_mm`, `faulty_initial_tubescript`, or `post_coedit_resize`.
   - Dynamic Few-Shot Exemplars (`L1..L4`) use independent synthetic dimensions/coordinates with `0` overlap against the 40 benchmark tasks or `golden_references.json`.

## 2. Files to Create / Modify

### Python Sidecar & Eval (`tools/tubecad-ai-sidecar/`, `tools/ai-eval/`)
1. **[NEW] `tools/tubecad-ai-sidecar/tubecad_sidecar/prompt_builder.py`**:
   - Complete `TubeScript` System Prompt + API Reference (`mm`/`deg`, local 2D `(u, v)` vs 3D World `(X, Y, Z)` frame contract, `"B1.F*"`/`"B1.E*"` topological handle rules, and all 5 Shop-Floor DFM Oracles).
   - Full `CadContextSnapshot` spatial serializer (`analyticObservations` from `Point2CAD`, `activeUserSelection`, `roiBoxMm` / `activeCropBoxMm` / `worldBBoxMm`, `parametricDag`, `brepWingedGraph`).
   - Leak-free Dynamic Few-Shot Exemplar selector (`L1..L4`) + `sanitize_task_spec_for_llm()` + `assert_zero_ground_truth_leakage()`.
   - Structured 2-phase repair formatter (embedding failed `TubeScript` + C++ `VerifierLoop` diagnostics + `dfmSummary`) and `CADCodeVerify` multimodal VQA prompt builder (`2×2` Ortho PNG + `TKHLR` hidden-line report + `placedSomHandles`).
2. **[MOD] `tools/tubecad-ai-sidecar/tubecad_sidecar/providers.py` & `__init__.py`**:
   - Integrate `prompt_builder` into `OpenAiCompatibleProvider` and `GeminiProvider`.
   - Migrate `GeminiProvider` auth from `?key=` query URL to `x-goog-api-key` HTTP header.
   - Add `_http_post_json_with_retry` (`429`/`503` exponential backoff + `Retry-After`).
   - Add `AntigravityBridgeProvider` (`antigravity-bridge`) using atomic queue files under `debug_output/copilot_queue/{pending,responses,completed}/`.
3. **[MOD] `tools/tubecad-ai-sidecar/tubecad_sidecar/orchestrator.py`**:
   - Strip ground-truth keys for all non-mock providers.
   - Attach `failedTubeScript` and `dfmSummary` to `repair_feedback` across both single-step and multi-step `L3` loops (`<= 3` rounds).
4. **[NEW] `tools/tubecad-ai-sidecar/antigravity_bridge_cli.py` & [MOD] `sidecar_cli.py`**:
   - Live bridge CLI supporting `discover`, `inspect`, `push` (`Antigravity -> TubeCAD.exe` Ghost Preview with C++ `VerifierLoop` gate), `list-pending`, `show-pending`, and `respond` (`TubeCAD.exe Ctrl+K -> Antigravity -> TubeCAD.exe`).
5. **[MOD] `tools/ai-eval/run_benchmark.py` & [NEW] `tools/ai-eval/blind_eval_harness.py`**:
   - Add `--checkpoint` atomic per-task resume and strict ground-truth stripping to `run_benchmark.py`.
   - Add `blind_eval_harness.py` (`init-or-prepare`, `ingest-candidates`, `prepare-vqa`, `ingest-vqa`, `finalize`) for running blind `agent(..., model="flash", tools=[])` waves via Antigravity `run_workflow` with `tubecad_worker.exe --mode=sandbox-rpc` and `golden_references.json`.

### Workspace Skill (`.agents/skills/`)
6. **[NEW] `.agents/skills/tubecad-live-copilot/SKILL.md`**:
   - Official workspace skill teaching Antigravity both `Push` (`Antigravity -> TubeCAD.exe`) and `Pull/Queue` (`Ctrl+K Antigravity (Live Bridge)`) workflows.

### Layer 4 C++ UX (`src/app/`) & CTest (`tests/`)
7. **[MOD] `src/app/SpatialCopilotOverlays.{h,cpp}`, `src/app/SpatialCopilotController.{h,cpp}`, `src/app/SpatialCopilotAssistAndSidecar.cpp`**:
   - Add `Antigravity (Live Bridge)` (`antigravity-bridge`) to `CopilotCtrlKPaletteWidget` + `selectModelSpec()` helper.
   - Display queue-waiting status message when `antigravity-bridge` is active and maintain `debug_output/copilot_queue/live_session.json` ONLY in `L2`/`L3` (`0` IPC/files active in `L0`/`L1`).
8. **[NEW] `tests/Unit/test_stage4_branch2_prompt_and_bridge.cpp` & [MOD] `tests/CMakeLists.txt`**:
   - Headless + widget TDD suite (`Stage4Branch2PromptPackAndLiveBridgeTest`) covering:
     - `prompt_builder.py` completeness (`analyticObservations`, `activeUserSelection`, `roiBoxMm`, `parametricDag`, `brepWingedGraph`, 5 DFM rules) + anti-leakage verification against all 40 tasks & `golden_references.json`.
     - `GeminiProvider` `x-goog-api-key` header (zero `?key=` in URL) + HTTP `429 -> 503 -> 200` retry/backoff + Round-1 failed `TubeScript` preservation in Round-2 repair prompt.
     - `AntigravityBridgeProvider` + `antigravity_bridge_cli.py` bidirectional Live Bridge (`Push` Ghost Preview + `Ctrl+K` `Antigravity (Live Bridge)` async queue round-trip with Round-1 DFM rejection -> Round-2 repair -> `Ghost Preview` `✓ DFM Verified` -> `Tab` Accept -> `Ctrl+Z` Undo).
     - `blind_eval_harness.py` per-task checkpointing, zero ground-truth leakage, multi-step `L3` progression, and `golden_references.json` IoU scoring.

## 3. Quantitative Acceptance Gates

- Targeted TDD `RED` verified before implementation, then `GREEN`.
- Full Release build (`TubeCAD.exe`, `tubecad_worker.exe`, all test targets) exits `0`.
- `check_guardrails.ps1` exits `0` (`0` violations, `MainWindow.cpp = 380 <= 380`).
- Full Release `CTest` **`81/81` PASS (`100%`)**.
- Live Windows Computer Use on `TubeCAD.exe` (`Photo Booth` & `Dark Sky`): novel Vietnamese prompts (3D Bracket & Roll Cage + Laser ID Notch + Gusset) via real Antigravity Live Bridge -> 3D `Ghost Preview` + `✓ DFM Verified` -> `Tab` Accept / `✎ Tune in Card` / `Ctrl+Z` Undo, screenshots saved in `debug_output/stage4-copilot-eval/`, `ControlStatus(release=true)`.
