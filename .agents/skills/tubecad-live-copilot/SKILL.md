---
name: tubecad-live-copilot
description: >-
  Operates the bidirectional Live Spatial Co-Pilot bridge between Antigravity
  and a running TubeCAD.exe window (L2 Ghost / L3 Ctrl+K Agent) via NamedPipe
  JSON-RPC, Zero-Copy ScanSharedMemory, C++ VerifierLoop, and Ghost Preview.
  Use whenever the user asks to generate, modify, notch, or preview 3D brackets,
  datums, sketches, or roll-cage frames in a live TubeCAD.exe session or via
  Ctrl+K 'Antigravity (Live Bridge)'.
---

# TubeCAD Live Spatial Co-Pilot (`Antigravity <-> TubeCAD.exe`)

This skill bridges the active Antigravity session directly to a live `TubeCAD.exe` viewport with **0 internal token scraping, 0 hardcoded API keys, and 100% C++ `VerifierLoop` + 5-Oracle Shop-Floor DFM gating**.

- **Bridge CLI:** `tools/tubecad-ai-sidecar/antigravity_bridge_cli.py`
- **Prompt & API Spec:** `tools/tubecad-ai-sidecar/tubecad_sidecar/prompt_builder.py`
- **Queue Directory:** `debug_output/copilot_queue/{pending,responses,completed}/` + `live_session.json`
- **Privacy Gate:** `TubeCAD.exe` opens its NamedPipe and `ScanSharedMemory` **ONLY** in `L2 Ghost` or `L3 Agent` (`Ctrl+K`). `L0 Offline` and `L1 Assist` keep `0` pipes open.

## Workflow 1 — Push Mode (`Antigravity Chat -> Live TubeCAD.exe Ghost Preview`)

When the user types a natural-language CAD/Roll-Cage request in Antigravity and wants to preview it on `TubeCAD.exe`:

1. **Discover & Inspect Live Workspace:**
   ```powershell
   python tools/tubecad-ai-sidecar/antigravity_bridge_cli.py discover
   python tools/tubecad-ai-sidecar/antigravity_bridge_cli.py inspect --detail Standard --formatted
   ```
   - If `found: false`, ask the user (or use authorized Windows Computer Use) to click **`L2 Ghost`**, **`L3 Agent`**, or press **`Ctrl+K`** inside `TubeCAD.exe`.
   - Read `brepWingedGraph` (`"B1.F*"`, `"B1.E*"`), `activeUserSelection`, `activeCropBoxMm`, and run `--analytic-query` (`fit_plane`, `fit_cylinder`, `extract_stud`, `raycast`, `live_section`) whenever designing against an STL scan.

2. **Synthesize `TubeScript` & Push Through C++ `VerifierLoop`:**
   - Follow `TUBESCRIPT_SYSTEM_PROMPT` (`prompt_builder.py`): `mm`/`deg`, local 2D `(u, v)` inside `sk.*` vs 3D World `(X, Y, Z)` on `datum_plane`/`hole_wizard`/`bent_tube`/`cut_weld_tube`, `mode='InnerDiameter'` on all laser notches, `min_clamp` bend tangents, DIN 3124 wrench clearance, TIG torch clearance.
   - Stage non-destructively as a 3D **Ghost Preview**:
     ```powershell
     python tools/tubecad-ai-sidecar/antigravity_bridge_cli.py push `
       --intent "Bolted Bracket / Roll Cage" `
       --tubescript-file debug_output/copilot_queue/draft.tubescript.py
     ```
   - If `push` exits with code `3` (AST error) or `4` (C++ `VerifierLoop` / DFM diagnostic), inspect the printed JSON diagnostics, repair the `TubeScript` (`<= 3` rounds), and re-run `push`.
   - Visually inspect `debug_output/copilot_queue/latest_push_sensors/verify_ortho_2x2.png` (`2x2` Orthographic Set-of-Mark sheet) and `verify_hlr.svg` when verifying complex 3D topology.
   - In `TubeCAD.exe`, the engineer can press **`Tab`** to Accept (`QUndoStack`), **`✎ Tune in Card`** to refine parameters live, or **`Esc`** to Reject.

## Workflow 2 — Pull / Queue Mode (`TubeCAD.exe Ctrl+K -> Antigravity -> Ghost Preview`)

When the engineer opens **`Ctrl+K`** inside `TubeCAD.exe`, selects **`Antigravity (Live Bridge)`**, and submits a prompt:

1. **Inspect Pending Request:**
   ```powershell
   python tools/tubecad-ai-sidecar/antigravity_bridge_cli.py list-pending
   python tools/tubecad-ai-sidecar/antigravity_bridge_cli.py show-pending --latest --prompt-only
   ```
2. **Respond with Verified `TubeScript`:**
   ```powershell
   python tools/tubecad-ai-sidecar/antigravity_bridge_cli.py respond `
     --latest `
     --tubescript-file debug_output/copilot_queue/reply.tubescript.py
   ```
3. **Automatic Closed-Loop Repair (`<= 3` Rounds):**
   - `SidecarOrchestrator` compiles your `TubeScript` and runs `tubecad_worker.exe --mode=sandbox-rpc` (`VerifierLoop` + `CADCodeVerify`).
   - If Round 1 fails any B-Rep or Shop-Floor DFM check, `SidecarOrchestrator` automatically posts a Round-2 repair request into `debug_output/copilot_queue/pending/` containing `failedTubeScript` and exact C++ diagnostic codes. Check `list-pending` briefly after responding; once `pendingCount == 0`, the `✓ DFM Verified` Ghost Preview is live on `TubeCAD.exe`!
