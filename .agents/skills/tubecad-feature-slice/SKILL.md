---
name: tubecad-feature-slice
description: >-
  Guides end-to-end execution of a single TubeCAD feature or milestone slice
  using Spec-Driven Development, headless geometric TDD (RED-GREEN-REFACTOR),
  architecture guardrails, and honest checkpoint updates. Use whenever planning
  or implementing a new TubeCAD function, milestone slice, or bug fix.
---

# TubeCAD Feature Slice Workflow

Every implementation task in `stl_CAD` executes as a **small, verifiable vertical slice** (inspired by `obra/superpowers` + `OpenSpec`, adapted to TubeCAD's `docs/` and `debug_output/` layout).

## Step 1 — Load Lean Context & Verify Authorization

1. Read `docs/upgrades/mini-cad/UPGRADE_STATUS.md` (`< 150` lines), `docs/upgrades/mini-cad/BATCH_QUEUE.json`, and the relevant entries in `docs/upgrades/mini-cad/DECISIONS.md` (see `docs/upgrades/mini-cad/CLOSED_LOOP_EXECUTION_PLAYBOOK.md` for multi-batch continuous execution rules).
2. Read ONLY the spec sections for the active function/slice under `docs/scan-cad-ecosystem-spec/` (do NOT load unrelated historical plans).
3. Confirm user authorization covers the slice scope. Preserve existing dirty working tree and legacy tube/STEP workflows.

## Step 2 — Write or Verify the Active Slice Plan

Before editing C++ code, ensure a concise slice plan exists using [slice_plan_template.md](./resources/slice_plan_template.md):
- Exact task ID, Function IDs (`F01..F48`), and checklist IDs touched.
- Quantitative geometric acceptance criteria (e.g., tolerance `<= 0.05 mm`, `BRepCheck_Analyzer::IsValid() == true`, expected volume/angle/normal).
- Exact files to create/edit across Layers 1–4 (confirming zero bloat to `src/app/MainWindow.cpp`).

## Step 3 — Headless Geometry Test FIRST (`RED`)

1. Write a headless unit test under `tests/Unit/test_<feature>.cpp` (linking Layer 1/2 only — zero GUI/VTK required).
2. Include at least:
   - **1 positive analytic case** (known geometry with independent mathematical expectation),
   - **1 degenerate/error case** (e.g., non-intersecting tubes, collinear points, empty mesh selection) verifying explicit error diagnostics without crashing.
3. Build and run the targeted test via CTest and confirm it **fails for the expected reason (`RED`)** before implementing the feature.

## Step 4 — Implement Vertically (`GREEN`)

Activate `tubecad-architecture-guard` (and `tubecad-occt-vtk-handbook` when touching OCCT/VTK/SolveSpace):
1. Implement pure Layer 1/2 math/geometry first and make the headless test **PASS (`GREEN`)**.
2. Wire Layer 3 preview/picking adapters if visual interaction is in scope.
3. Wire Layer 4 `IInteractiveTool` + `PropertySchema` + 1-line `CommandRegistry` entry + atomic `QUndoCommand`.
4. Refactor any file approaching `550` lines (`.cpp`) or `220` lines (`.h`) before moving to verification.

## Step 5 — Mandatory Verification Gates (No Claims Without Fresh Output)

Run in the active build directory (`out/vscode-build`, Release configuration) using native x64 CMake (`C:/Program Files/CMake/bin/cmake.exe`):

1. Build affected targets + full Release build (`cmake --build out/vscode-build --config Release`).
2. Run targeted test AND full regression suite including guardrails:
   ```powershell
   ctest --test-dir out/vscode-build -C Release --output-on-failure
   ```
3. Confirm **`ArchitectureGuardrailsTest` PASSES** (`0` violations) and all existing tests remain green.
4. Distinguish clearly in your report between:
   - **Core / Headless PASS** (verified by CTest),
   - **UI / Interactive Runtime PASS** (verified on actual running `TubeCAD.exe` — never inferred from headless tests alone).

## Step 6 — Honest Checkpoint Handoff

Before finishing the slice or handing off:
1. Save fresh logs/summary under `debug_output/<slice-folder>/` (never scatter loose logs into `.superpowers/` or repo root).
2. Update `docs/upgrades/mini-cad/UPGRADE_STATUS.md` (keep `< 150` lines) with exact next action, changed files, and verification evidence.
3. Append a concise factual entry to `docs/upgrades/mini-cad/WORK_LOG.md` and record any architectural decision in `docs/upgrades/mini-cad/DECISIONS.md`.
