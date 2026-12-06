# Stage UI-1 (`Desktop UI Shell v2.1`) Implementation Plan

- **Spec Reference:** [SPEC_DESKTOP_UI_V2.md](../specs/SPEC_DESKTOP_UI_V2.md) (v2.0 — Track A `Stage UI-1`, approved `2026-12-03`)
- **Goal:** Upgrade `TubeCAD Desktop Pro` from the legacy 5-Zone Fusion Shell to the modern Vector CAD **UI Shell v2.1** (`ModernHeaderBar` + `CommandFinderPopup [S]`, 3-tier `CommandManagerBarV2` with bottom Domain Tabs & `Sketch 2×4 Grid`, unified 2-zone `DualZoneSidebarPanel` with vertical `Rollback Bar`, adjacent `246 px` compact `FloatingCommandCard` with Progressive Disclosure & Selection Chips, `ProgressiveGizmoCallout`, `HeadsUpViewPillV2` + `ScanLensPopover` + bottom-left `64×64` Compact Triad, and `EngineeringStatusBarV2`) with **0** regressions across `91/91` existing CTests and `MainWindow.cpp == 380 <= 380`.
- **Architecture:** Non-breaking Layer-4 composition (`libs/TubeCAD.UI` + `src/app/ModernShellWiring.{h,cpp}` + `resources/`). Every legacy shell widget (`WorkflowRibbonBar`, `SceneBrowserPanel`, `ViewportHudOverlay`, `ParametricTimelineBar`) keeps its default constructor and public API intact so `test_fusion_shell_widgets` and all `91` existing CTests remain 100% green. Every new `.cpp <= 550` lines (target `<= 450`), every new `.h <= 220` lines, `0` changes to `MainWindow.cpp`, `0` Layer 1–2 edits, `0` emojis.
- **Tech Stack:** C++17, Qt 6.8.3 (`Qt6::Widgets`, `Qt6::Gui`, `Qt6::Core`), `FusionSvgRenderer`, QSS (`Photo Booth` & `Dark Sky`), CTest (`test_desktop_ui_v2_shell.cpp`), Windows Computer Use (`1366×768`).

---

## File Map & Size Budget (`<= 500` `.cpp` / `<= 210` `.h`)

### New Vector SVG Icons (`resources/icons/fusion/` + `resources/tubecad_fusion.qrc`)
- `menu_hamburger.svg`, `search.svg`, `filter.svg`, `eye_on.svg`, `eye_off.svg`, `lock_on.svg`, `lock_off.svg`, `chevron_down.svg`, `copilot_spark.svg`, `display_style.svg`, `rebuild.svg`, `combine.svg`

### Slice `UI2-S1` — Themes v2.1, `ModernHeaderBar` & `CommandFinderPopup`
- Modify: `resources/themes/fusion_photo_booth.qss`, `resources/themes/fusion_dark_sky.qss` (append v2.1 selectors + crisp `QComboBox::down-arrow` + light/dark popup glass tokens; preserve all existing selectors tested by `test_fusion_shell_widgets`)
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/ModernHeaderBar.h`, `libs/TubeCAD.UI/src/Shell/ModernHeaderBar.cpp`
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/CommandFinderPopup.h`, `libs/TubeCAD.UI/src/Widgets/CommandFinderPopup.cpp`

### Slice `UI2-S2` — `CommandManagerBarV2` (3-Tier Ribbon, `SplitToolButton`, `Sketch 2×4 Grid`, UIA `toggled`)
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/CommandManagerBarV2.h`, `libs/TubeCAD.UI/src/Shell/CommandManagerBarV2.cpp`
- Create: `src/app/ModernRibbonSpecs.h` (declarative 5-Domain-Tab 3-tier spec table, zero abbreviated labels, zero legacy buttons, zero dead stubs)

### Slice `UI2-S3` — `DualZoneSidebarPanel` (Feature History + Vertical Rollback / 3 Accordion Folders + Cut-List)
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/DualZoneSidebarPanel.h`, `libs/TubeCAD.UI/src/Shell/DualZoneSidebarPanel.cpp`

### Slice `UI2-S4` — Compact Adjacent `FloatingCommandCard`, Selection Chips, Progressive Disclosure & `ProgressiveGizmoCallout`
- Modify: `libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/FloatingCommandCard.h` (add `setModernCompactMode(bool)`, `isCollapsed()`, `setCollapsed(bool)`, `setSelectionChips(int, const QStringList&)`, `setSelectionIntentMode(int)`, `collapsedChanged(bool)`, `selectionChipRemoved(int, int)`, `selectionIntentChanged(int)`)
- Modify: `libs/TubeCAD.UI/src/Widgets/FloatingCommandCard.cpp` (wire compact chrome hook, escape `&` -> `&&` on checkboxes, deduplicate validation + live metric banner)
- Create: `libs/TubeCAD.UI/src/Widgets/FloatingCommandCardCompact.cpp` (compact `246 px` header with `⋮⋮` free-drag, `–` collapse, single `✓ / ✕`, Onshape Selection Chips, contextual `Intent: Single | Tangent | Loop`, Progressive Disclosure rules, friendly error string formatter)
- Modify: `libs/TubeCAD.UI/src/Widgets/Instant3DRulerOverlay.cpp` (`D1 · 25.0 mm` sleek tag, light/dark theme parity)
- Modify: `libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SolidWorksHudWidgets.h`, `libs/TubeCAD.UI/src/Widgets/SolidWorksInContextPopups.cpp`, `libs/TubeCAD.UI/src/Widgets/SolidWorksViewCubeWidget.cpp` (add `setDarkTheme(bool)` to `ConfirmationCornerWidget`, `ShortcutBarPopup`, `PointerConfirmPill`, and `setCompactTriadMode(bool)` `64×64 px` bottom-left triad to `ViewCubeOverlayWidget`)

### Slice `UI2-S5` — `HeadsUpViewPillV2`, `ScanLensPopover`, `EngineeringStatusBarV2` & App Wiring
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/HeadsUpViewPillV2.h`, `libs/TubeCAD.UI/src/Shell/HeadsUpViewPillV2.cpp`
- Create: `libs/TubeCAD.UI/include/TubeCAD/UI/Shell/EngineeringStatusBarV2.h`, `libs/TubeCAD.UI/src/Shell/EngineeringStatusBarV2.cpp`
- Modify: `libs/TubeCAD.UI/CMakeLists.txt` (register all new Layer-4 UI headers/sources)
- Create: `src/app/ModernShellWiring.h`, `src/app/ModernShellWiring.cpp` (installs v2.1 Top Header + `CommandManagerBarV2`, replaces left dock with `DualZoneSidebarPanel`, docks `HeadsUpViewPillV2` + bottom-left Compact Triad, enables `FloatingCommandCard` compact adjacent mode at `(12, 12)`, mounts `EngineeringStatusBarV2`, hides redundant legacy `QMenuBar`/`QStatusBar`/`ParametricTimelineBar` with menu toggles, wires `Co-Pilot Ctrl+K` & `CommandFinder [S]`)
- Modify: `src/app/FusionShellController.h`, `src/app/FusionShellController.cpp` (minimal hooks: expose `repositionViewportOverlays` support for `(12, 12)` compact card + `HeadsUpViewPillV2` + delegate v2.1 shell attachment; stay `<= 545` lines)
- Modify: `src/app/ViewAndShortcutPopups.cpp`, `src/app/ViewAndShortcutController.cpp` (mutual-exclusion `ConfirmationCornerWidget` rule + bottom-left Compact Triad placement + theme sync to popups)
- Modify: `src/app/PlaneContextToolbar.h`, `src/app/PlaneContextToolbar.cpp` (add `setDarkTheme(bool)` light/dark frosted styling)
- Modify: `src/app/SolidWorksInspireWiring.cpp` (1-line call to `installModernShellV2(...)`; keep `<= 548` lines)
- Modify: `CMakeLists.txt` (add `src/app/ModernShellWiring.{h,cpp}` & `src/app/ModernRibbonSpecs.h`)

---

## TDD & Verification Gates (`UI2-T0 .. UI2-T7`)
- Create: `tests/Unit/test_desktop_ui_v2_shell.cpp` (`DesktopUiV2ShellTest` in `tests/CMakeLists.txt`):
  - `UI2-T2`: `CommandManagerBarV2` 5 bottom Domain Tabs, `toggled(bool)` UIA switch, 3-tier `Hero / SplitToolButton / CompactStack / Sketch 2×4 Grid`, zero abbreviated labels, `CommandFinderPopup` fuzzy search + `Locate` flash.
  - `UI2-T3`: `DualZoneSidebarPanel` zero nested tabs, collapsed `Origin & Base Planes (4)`, `:sketch/:tube` filter, vertical `Rollback Bar` drag signal, 3 bottom Accordion Folders (`Scans / Solid Bodies / Tube Cut-List`) + Eye/Lock hover toggle signals.
  - `UI2-T4`: `FloatingCommandCard` compact mode (`<= 252 px`), single header `✓/✕`, `–` collapse mutual-exclusion signal, `Selection Chips` removal, contextual `Selection Intent` visible on Edge/Face mask & hidden on Extrude/Scan, `&` -> `&&` checkbox escape, deduplicated friendly banner, Progressive Disclosure hiding dependent rows (`Tab Width`, `Internal Inset`).
  - `UI2-T5`: `HeadsUpViewPillV2` 6 icon-only buttons + `ScanLensPopover` slider/toggle parity + `ViewCubeOverlayWidget` `64×64` compact triad + Light/Dark theme parity across popups.
  - `UI2-T6`: `EngineeringStatusBarV2` (`26–28 px`) prompt, `Filter: All/Face/Edge/Body`, `X/Y/Z mm`, `DOF` badge, `Instant Measure` readout, `MMGS`.
- Build: `C:/Program Files/CMake/bin/cmake.exe --build out/vscode-build --config Release` (`exit 0`)
- Test: `ctest --test-dir out/vscode-build -C Release --output-on-failure` (**`92/92` PASS**) + `check_guardrails.ps1` (**`0` violations**, `MainWindow.cpp == 380`).
- Live E2E (`UI2-T7`): Launch rebuilt `out/vscode-build/bin/Release/TubeCAD.exe`, capture & inspect via `read_file` across `Photo Booth` & `Dark Sky` at `1366×768` (`Features`, `Sketch`, `Tube & Weldments`, `3D Scan`, `Evaluate & Export`, `Extrude` compact card, `Fillet` contextual `Intent`, `Corner Gusset` Progressive Disclosure, `ScanLensPopover`, `CommandFinder [S]`), then release `ControlStatus(release=true)`.
