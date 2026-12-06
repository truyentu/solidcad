# Batch 02 Execution Plan — Phase 0 (`M0-03`: Fusion 360 5-Zone UI Shell + MainWindow Extraction #1 + Computer Use #1)

- **Authorization:** `DEC-SC-024` (Subagent-Driven Development `Gemini 4 Neon XHigh` + 2-Stage Review + Windows Computer Use Closed Loop #1).
- **Queue State:** [BATCH_QUEUE.json](../BATCH_QUEUE.json) | **Playbook:** [CLOSED_LOOP_EXECUTION_PLAYBOOK.md](../CLOSED_LOOP_EXECUTION_PLAYBOOK.md)
- **Specs:** [06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md](../../../scan-cad-ecosystem-spec/06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md) | [09-INTERACTION-AND-STATE-MACHINE-SPEC.md](../../../scan-cad-ecosystem-spec/09-INTERACTION-AND-STATE-MACHINE-SPEC.md) | [11-PHASE0-MILESTONES-AND-SLICE-PLANS.md](../../../scan-cad-ecosystem-spec/11-PHASE0-MILESTONES-AND-SLICE-PLANS.md)

---

## Wave 2A (`B2-T1` + `B2-T2`): Fusion 360 Assets, 5-Zone Shell Widgets & Offscreen Unit Test

- **Owned Files (ZERO edits to `src/app/MainWindow.cpp` in Wave 2A; every new `.cpp <= 550` lines, `.h <= 220` lines):**
  1. **Themes & Vector HIG SVG Icons (`resources/`):**
     - `resources/themes/fusion_photo_booth.qss` (Default Light Gray: charcoal header `#2D2D2D`, ribbon `#F5F5F5`, surface `#FFFFFF`, borders `#D4D4D8`, Fusion blue `#0696D7`, semantic badges)
     - `resources/themes/fusion_dark_sky.qss` (Dark Sky: `#24282E` / `#2F3338` / `#191E26`, `#0696D7` accents, crisp text `#E6E8EC`)
     - `resources/icons/fusion/*.svg` (18 vector SVG icons using Autodesk Fusion HIG palette: Solid `#0696D7`, Cut `#EC4A41`, Construct/Inspect `#F59E0B`, Mesh `#9B6EF3`, Sketch `#38AB49`)
     - `resources/tubecad_fusion.qrc` (compiled into `TubeCAD.UI` via `AUTORCC ON`)
  2. **5-Zone Shell Widgets (`libs/TubeCAD.UI/include|src/Shell/`):**
     - `ThemeManager.{h,cpp}` (`FusionTheme::PhotoBoothLight`, `FusionTheme::DarkSky`, loads QRC QSS, applies to `QApplication`/`QWidget`, `toggleTheme()`)
     - `WorkflowRibbonBar.{h,cpp}` (Zone 1: `Workspace Switcher [DESIGN | FABRICATE]`, 5 Workflow Tabs + contextual green `[SKETCH 2D]` tab with `Finish Sketch`, Theme toggle button, builds tab buttons from `CommandRegistry` or explicit action descriptors)
     - `SceneBrowserPanel.{h,cpp}` (Zone 2: Unified tree with `Scans`, `Reference Datums`, `Sketches`, `Solid Bodies`, `Roll Cage Tubes`, visibility/lock toggles & DFM footer)
     - `ViewportHudOverlay.{h,cpp}` (Zone 3 floating top pill: `STL Opacity %` slider, `Lock STL`, `Crop Box`, `Live Slice`, `Auto-Clip`, `Measure` button)
     - `ParametricTimelineBar.{h,cpp}` (Zone 5 bottom bar: horizontal square-icon parametric timeline strip + Guided Prompt Bar + polygon/status label)
  3. **CMake & Offscreen Widget Test:**
     - `libs/TubeCAD.UI/CMakeLists.txt` (add `Shell/*` + `${CMAKE_SOURCE_DIR}/resources/tubecad_fusion.qrc`)
     - `tests/Unit/test_fusion_shell_widgets.cpp` + `tests/CMakeLists.txt` (`FusionShellWidgetsTest` before `tubecad_enable_directory_test_assertions()`, offscreen Qt6 Widgets test verifying QRC assets, both QSS themes, SVG icon loading, dynamic ribbon tabs + `[SKETCH 2D]` visibility with `InteractionCoordinator`, HUD signals, SceneBrowser tree categories, Timeline node addition/selection)

## Wave 2B (`B2-T3` + `B2-T4`): Extract Controllers from `MainWindow.cpp` & Wire Fusion 360 5-Zone Shell into `TubeCAD.exe`

- **Owned Files:**
  - Extract cohesive legacy blocks out of `src/app/MainWindow.cpp` (each new `.cpp <= 500` lines, `.h <= 200` lines):
    1. `src/app/SolidWorksPayloadController.{h,cpp}` (extracts `onImportSolidWorksTubePayload`, `onExportSelectedStraightNotchedTube`, `onExportAllStraightNotchedTubes` + helpers)
    2. `src/app/BentStepWorkflowController.{h,cpp}` (extracts `onImportBentStep`, `onConvertBentToStraight`, `onExportBentStraightSurface`, `onExportBentYbc`, `onExportBentReport`, `onConvertStepOnlyTube`)
    3. `src/app/SketchConstraintController.{h,cpp}` (extracts all 10 Sketch constraint slots `onCoincidentConstraint`..`onFixConstraint`)
  - `CMakeLists.txt`: add extracted controller sources to `TubeCAD`, link `TubeCAD.UI`, `TubeCAD.AppCore`, `TubeCAD.SelectionCore` into `TubeCAD` (do NOT link unused legacy `libs/TubeCAD.App/src/MainWindow.cpp`).
  - `src/app/MainWindow.{h,cpp}`: integrate `ThemeManager` (default `PhotoBoothLight` + toggle `DarkSky`), `WorkflowRibbonBar` (Zone 1 wiring all real working features — no fake stubs), `ViewportHudOverlay` (Zone 3 overlaid on `m_vtkWidget`), `FloatingCommandCard` overlay (Zone 4), `ParametricTimelineBar` (Zone 5), and clean unified left browser hosting existing `FeatureTreeWidget` / `RollCageDock` tabs; **shrink `src/app/MainWindow.cpp` from `3,866` down to `< 2,200` lines!**
  - `.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json`: **lower** `"src/app/MainWindow.cpp"` ratchet cap from `3866` to the new verified line count (`< 2200`).

## Wave 2C (`B2-T5`): 2-Stage Neon XHigh Review + Windows Computer Use Closed Loop #1

- Full Release build + **`38/38` CTest PASS** + `ArchitectureGuardrailsTest` PASS (`0` violations, lowered `MainWindow.cpp` ratchet).
- **Windows Computer Use (`brand-windows-desktop`):**
  1. `ControlStatus` → `App(mode="launch_executable", executable="C:/Users/PC/Documents/stl_CAD/out/vscode-build/bin/Release/TubeCAD.exe", cwd="C:/Users/PC/Documents/stl_CAD/out/vscode-build/bin/Release")`.
  2. `Screenshot` #1 (`debug_output/batch-02/gui-01-photo-booth.png`) → inspect image directly confirming Fusion 360 **Photo Booth Light Gray** 5-Zone layout (Ribbon, Browser, 3D Viewport + HUD, Timeline).
  3. Toggle theme to **Dark Sky** → `Screenshot` #2 (`debug_output/batch-02/gui-02-dark-sky.png`) → inspect image directly confirming clean Dark Sky styling.
  4. Click through workflow tabs (`Scan & Prep`, `Datum (STL)`, `3D Part`, `Tube Frame`, `Inspect & Export`) → `Screenshot` #3 (`debug_output/batch-02/gui-03-tabs.png`) → verify zero crashes/layout clipping.
  5. Close `TubeCAD.exe` cleanly → `ControlStatus(release=true)`.
  6. If ANY visual defect/clipping/crash is observed → dispatch fix → rebuild → re-verify (max 2 GUI retries per Playbook).
