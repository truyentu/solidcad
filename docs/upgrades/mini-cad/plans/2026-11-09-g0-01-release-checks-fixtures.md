# SC-G0-01 implementation plan

> Use executing-plans inline; no agents/worktree/commit. Current user instruction DEC-SC-014 authorizes assertions/fixture work. Preserve dirty tree and legacy tube/STEP flows.

Revision0.2. [Spec](../specs/G0-01-release-checks-fixtures.md). Goal: effective Release test failures and reusable independent synthetic ground truth. Stack: existing VS2022/MSVC19.44 x64 Release /MD, Qt6.8.3/OCCT7.9.0/P1 SDK. Current user “ok,làm đi” resumes deployment fix/full verification and product scan/MainWindow checks after the proposed next steps; DEC-SC-015. No agents/worktree/commit.

## Resume design / execution adapter (2026-11-09)

Read-only runtime-conflict probe reproduced failure: Qt6Core/Gui/Widgets each resolves to deployed bin and private SDK with identical hashes. Installed CMake3.31 file.rst1069…1075 defines a conflict by same filename in different directories, not byte inequality. Production4/4 still matches original hashes before this fix.

Selected fix: add cmake/TubeCADRuntimeConflicts.cmake to merge a duplicate only when every canonical path lies under private SDK or deployment roots and every SHA256 equals an origin in the approved private runtime directories. Fail on differing bytes, foreign paths or missing private origin. Merge canonical private DLL back into the complete dependency closure; preserve unresolved/foreign/private-fingerprint checks and validate before any copy. Do not ignore conflict filenames or remove deployed DLLs. Resolving each executable/plugin separately would change traversal more broadly; staging/removing deployment would mutate artifacts unnecessarily.

- [x] RED/GREEN script tests/CMake/test_runtime_conflicts.cmake: identical accepted with SDK canonical origin, differing bytes rejected, foreign identical rejected, missing approved origin rejected. Work files/logs under debug_output; no new registered CTest count solely for script checks.
- [x] Patch deployment to use the guarded helper; verify actual repeated default incremental build/deployment succeeds, preserving original failure logs and before snapshot.
- [x] Adapt debug verification scripts for multiple recorded build attempts (latest successful attempt; retain failed attempts), current metadata and explicit new source freeze. Keep production4/4 hash requirement and full35-case runtime/guards/CTest acceptance. Final snapshot403 includes regression script through scoped .gitignore exception.
- [ ] Inspect approved PG1 import via actual product path and actual MainWindow, using confirmed mm with no source geometry/UI behavior changes. Full-view import is a fixture read/display check; exact bracket/tube measurement ROI/reference remains unspecified and cannot be inferred. GUI launch uses concrete prepared script with required sandbox escalation. Observe and record outcomes, then close only the new test instance normally.
- [ ] Update spec/decision/status/checklist/log with actual outcomes and exact remaining acceptance. Do not mark ROI-dependent physical accuracy or SC-G0-02 as achieved.

Checkpoint2026-11-09: resumed DEC-SC-015. [Final non-GUI verification](../../../../debug_output/mini-cad-g0-01/20261109_g001_01/verification.json): default/repeated Release build0, runtime107/37 exes,35/35 CTest16.21s,35 guarded targets,production4/4 unchanged,source403/delta0. [Runtime fix report](../reports/2026-11-09-g0-01-runtime-conflict.md). Original deployment failure retained. Actual window returned but Computer Use approval/capture timed out; latest user prioritizes capture triage over manual import (DEC-SC-016). Product StlLoader headless probe is separate and cannot certify rendered MainWindow.

## Capture triage adapter — DEC-SC-016 (same acceptance/revision)

Latest repair2026-11-11 (user “ok,tiến hành sửa”): [report](../reports/2026-11-11-computer-use-runtime-repair.md)/[evidence](../../../../debug_output/mini-cad-g0-01/20261111_runtime_repair/summary.json). Verified current-session node_repl/CUA launchers each retained an absent TEMP directory; recreate only those empty directories, allowing the existing runtime to regenerate assets. Real JS probe/Sky import pass; sky.list_windows returns15 windows/0 TubeCAD, CUA getState returns native app inventory. No screenshot/input/TubeCAD launch; source403/delta0. Removal cause unknown; CUA browser-host unavailability is separate. Earlier kernel-assets [RED evidence](../../../../debug_output/mini-cad-g0-01/20261111_helper_recheck/summary.json) is historical. Spec/plan0.2 acceptance unchanged; old PID/window/TEMP values are not a reusable repair recipe.

- [x] Preserve owned PID9648; read-only process query still returns correct executable, Responding=true, Session1. .NET MainWindowHandle0 does not establish hidden/minimized/absent native window. No loader/LOD/default-option change, app rebuild/relaunch or force termination.
- [x] Trace failure boundary: original app approval timeout → screenshot channel timeout → text-only request rejected45ms with active-request error. Supported node JS reset/reinitialize did not clear it; lightweight retry rejected26ms. These measurements are prior-turn handoff evidence, distinguished from new direct observations in the diagnostic JSON.
- [x] Re-read supported CUA documentation after handoff; fresh `cua.listWindows()` fails with the same active-request error29ms before app selection. Windows CUA uses Sky; this is a shared-path diagnostic, not an independent screenshot implementation or a permission workaround. No new capture/input attempted; CUA completion summary sent.
- [x] Review bundled API/recovery and available tool metadata: JS reset exists; no documented helper cancel/restart. Scoped read-only checks found no direct .log files in the recorded host directories; this is not a machine-wide absence claim. Official-domain lookup failed route404, so no unsupported host-menu instruction is claimed.
- [x] Runtime recovery/native inventory only11/11: two current-session missing TEMP directories restored after exact-path/ancestry validation and approved escalation. Supported JS/Sky/CUA inventory passes. No helper executable search/spawn/kill, alternate protocol, host termination or privacy/access change. Screenshot/TubeCAD checks remain below.
- [ ] After host recovery, verify fresh `listWindows`/`list_windows` first. Select exactly one returned TubeCAD window matching owned executable; obtain actual screenshot/AX state, inspect it, then resume MainWindow/menu/About/PG1/normal-close verification. If inventory is still rejected, stop and record the exact error without app mutation. Revalidate PID/exit watcher; do not trust historical window/session IDs.
- [ ] Keep AC06 partial/AC07 open and F12/Q01 unchecked until real evidence exists. Capture recovery alone cannot complete GUI or real-scan acceptance. Default180s product-loader timeout remains a separate diagnostic slice; do not start SC-G0-02.

Evidence: [UI triage report](../reports/2026-11-09-g0-01-ui-smoke.md), [capture record](../../../../debug_output/mini-cad-g0-01/20261109_g001_01/capture-helper-diagnostic.json), [capture checkpoint](../../../../debug_output/mini-cad-g0-01/20261109_g001_01/capture-checkpoint-summary.json). This adapter changes execution order, not spec0.2 acceptance or master approval.

## Files and responsibilities

- cmake/TubeCADTestChecks.cmake: target-scoped /UNDEBUG or -UNDEBUG plus forced tests/Support/RequireAssertions.h, attach to all executable targets in tests/ and sibling test_sketch_solver.
- tests/Support/RequireAssertions.h: compile error if NDEBUG remains. No production include.
- tests/Unit/test_release_assertions.cpp: QtCore QProcess parent with correct/incorrect expected child, child standard assert(42==expected), Windows stderr/abort behavior suppresses report UI; parent uses explicit failures independent of assert.
- libs/TubeCAD.Solver/tests/test_sketch_solver.cpp: return actual failures, controlled --expected-distance101 validation with constraint100 preserved.
- tests/Integration/test_mainwindow_integration.cpp: truthful PartDocument/model output, preserve actual expected behavior; tests/CMakeLists.txt changes only CTest name to PartDocumentIntegrationTest and adds two new executable tests.
- tests/fixtures/scan-cad/{plane-grid.xyz,hole-perimeter.xyz,bracket-hole.json,straight-tube.json,manifest.json,README.md}: four fixtures plus exact expected/provenance metadata; no legacy inventory edits.
- tests/Unit/test_scan_cad_fixtures.cpp: hash/schema/metadata/data/shape checks, --root argument supports controlled negative copies.
- docs/upgrades/mini-cad/{specs,plans,DECISIONS,UPGRADE_STATUS,WORK_LOG}.md and root router/checklist: scope/evidence/checkpoint only.

## Task1 — audit, scope and RED (AC01/02)

- [x] Save git/source391 before snapshot, baseline cache/production exe hashes and source copies in debug_output/mini-cad-g0-01/20261109_g001_01. Audit cassert versus custom macro and solver log-only checks. Preserve source already dirty.
- [x] Add test_release_assertions and its CTest registration WITHOUT enabling target assertion options. Build only this target using existing cache and run with sanitized deployed-bin/Windows PATH. Expect parent fail: incorrect child43 exits0 because NDEBUG is set; preserve RED logs.

Child behavior:

```cpp
const int observed = 42;
assert(observed == expected);
```

Parent requires positive42 exit0/child OK, negative43 nonzero and stderr assertion expression; reject missing DLL/timeout/start failure as evidence. Windows CRT installed stdlib.h documents _set_error_mode(_OUT_TO_STDERR) and _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT). CMake installed target_compile_options help verifies target scope. Web tool route404; use SDK/installed primary headers and runtime proof.

## Task2 — assertion enforcement and real exit codes (AC02/03)

- [x] Add test-only compile guard and helper, attach after all test targets are declared. All executable targets returned by BUILDSYSTEM_TARGETS plus test_sketch_solver get the options; skip utility/interface targets. No add_compile_options/global Release flag edit.

```cmake
if(MSVC)
  target_compile_options(${target} PRIVATE /UNDEBUG "/FI${header}")
else()
  target_compile_options(${target} PRIVATE -UNDEBUG -include "${header}")
endif()
```

```cpp
#ifdef NDEBUG
#error TubeCAD tests require active standard assertions
#endif
```

- [x] Rebuild ReleaseAssertionsTest and run GREEN with actual false assertion subprocess. Inspect generated test projects for /UNDEBUG/forced header and production projects for unchanged /DNDEBUG/options.

GREEN runtime observed: correct42 exit0, wrong43 exit3 with assertion diagnostic. Complete generated35-target/production-options audit passed in09-verify.ps1; MSVC project represents /UNDEBUG as UndefinePreprocessorDefinitions=NDEBUG.

- [x] Seed solver wrong expected distance101 while constraint stays100; first capture its old log-only failure exit0, then make every subcase return bool and aggregate failures into main exit1. Require actual SolveSpace, solved=true and finite geometry residual within original thresholds; replace PARTIAL with failure rather than changing expected/tolerance. Verify positive and controlled negative.
- [x] Rename CTest MainWindowIntegrationTest → PartDocumentIntegrationTest and correct source/output descriptions. Preserve legacy target/source filename to avoid unrelated moves; model checks remain unchanged. New failure after assertions are enabled must be diagnosed before any fixture/production fix.

## Task3 — fixture data and validator (AC04)

- [x] Write four files exactly per spec formulas; compute SHA256 once and put it in manifest. Expected plane centroid/bounds and radii/volumes are analytic, not generated from tested shape results. README records provenance and pending real input.
- [x] Implement ScanCadFixtureTest validator using QtCore and OCCT APIs already used in repository: QFile/QJson/QCryptographicHash, BRepPrimAPI_MakeBox/MakeCylinder, BRepAlgoAPI_Cut, BRepCheck_Analyzer, BRepGProp::VolumeProperties, BRepBndLib::Add. Point samples checked directly against plane/circle equations. Require mm/right-handed-world frame, unique IDs, four required types, finite numeric data and positive explicit tolerances.
- [x] Build and run positive fixture check. Copy fixture directory only into a new negative-case directory under debug_output. Alter one point without rehash: expect hash error. Alter units mm→m: expect metadata error. Alter bracket expected volume +100 mm³: expect geometry error. Do not edit original expected values to pass a failed check.

## Task4 — full verification/checkpoint (AC05/08)

- [x] Freeze changes; default incremental Release graph at out/mini-cad-g0-00/20261109_baseline_03, new logs under G001 run. CLI recipe uses tools/mini-cad-build/Session.ps1, overridden $logs, Invoke-BuildNative, process CL=/MP2 restored, --parallel2 /nr:false. Executed with401-file snapshot; result exit1 at deployment, not acceptance PASS.
- [x] Runtime fingerprint audit adapted from baseline03 for new current executable inventory; source CTest registrations must match full JSON inventory35 names (33 original,1 explicit rename,2 new). Every command points to deployed bin; no missing mandatory checks. Full CTest Release with offscreen Qt, solver verbose and negative probes; preserve native exits/JUnit/full log.
- [x] Compare source-before-resume-final02/source-after hashes and pre/post production flags/hashes. Incremental source403/delta0 and production4/4 unchanged. Original baseline03 remains historical frozen evidence; earlier source401/402 snapshots preserved.
- [x] Update status, roadmap links, decisions, plan, work log and checklist. Keep F12/Q01 unchecked for pending real-scan/actual-UI acceptance; no full G0/production conversion claim. Exact next action is acquire remaining inputs/evidence or diagnose actual failures, not automatic geometry implementation. Updated at failure/intake checkpoint; refresh again after subsequent verification.

## Task5 — remaining acceptance (AC06/07)

- [ ] When user supplies real scan path/units/coverage/purpose, verify file/hash/format and add provenance without inventing physical expected values. Until then record pending external input.

PG1_aligned.stl: byte-read/hash PASS,7328641 triangles/366432134 bytes, user confirms mm and mặt gá bracket/khung ống. [Metadata](../fixtures/pg1-aligned.metadata.json)/[read report](../reports/2026-11-09-g0-01-real-scan-intake.md). Resumed DEC-SC-015 product StlLoader default options timeout180s; full-resolution async read with only decimation disabled PASS72.602s, all polygons/bounds checked and input hash unchanged. Coverage is entire asset, not cropped measurement ROI. Actual UI/import/render remains unobserved; DEC-SC-016 prioritizes capture-helper recovery over the earlier manual request. Exact measurement ROI/frame/reference unspecified; candidate is not promoted to completed Q01 manifest acceptance. No production loader/default-options change.

- [ ] Obtain actual MainWindow/UI evidence when authorized/available; model QApplication alone is insufficient. Keep this acceptance open and state it clearly rather than marking F12 complete.
