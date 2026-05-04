# Straight Notched Tube Export Verification

## Automated

- `cmake --build build --config Debug --target test_straight_notched_export`: PASS with local env workaround: `GLEW_ROOT=C:/Users/brand/miniconda3/Library` and `PATH` prefixed with `C:/Users/brand/miniconda3/Library/bin`.
- `ctest --test-dir build -C Debug -R StraightNotchedExportTest --output-on-failure`: FAIL/HANG - Debug test hits MSVC Debug CRT heap/assertion in the conda Qt/Debug runtime combination. A rerun with `_NO_DEBUG_HEAP=1` avoided the popup but hung and was stopped.
- `cmake --build build --config Release --target test_straight_notched_export`: PASS with the same local env workaround.
- `ctest --test-dir build -C Release -R StraightNotchedExportTest --output-on-failure`: PASS.
- `cmake --build build --config Release --target TubeCAD -- /m:1 /v:minimal`: PASS with the same local env workaround.
- `cmake --build build --config Debug --target TubeCAD -- /m:1 /v:minimal`: PASS with the same local env workaround; linker emitted `LNK4098` default CRT conflict warning.
- `ctest --test-dir build -C Release --output-on-failure`: PASS, 4/4 tests passed (`SketchSolverTest`, `HybridCADTest`, `MainWindowIntegrationTest`, `StraightNotchedExportTest`).
- `ctest --test-dir build -C Debug --output-on-failure`: NOT RUN fully because focused Debug straight-export test is not reliable in this runtime stack.

## Manual

- Selected tube export: NOT RUN - UI handler compiled; manual dialog/export flow still needs app launch validation.
- Batch export: NOT RUN - UI handler compiled; manual dialog/export flow still needs app launch validation.
- Existing STEP/STL/LRA exports unchanged: NOT RUN manually; code review confirms the existing `onExportSTEP`, `onExportLRA`, and RollCageProject export paths were not modified by this feature.

## Notes

- Root CMake still needs the local GLEW environment workaround (`GLEW_ROOT` plus conda `Library/bin` on `PATH`) on this machine.
- Debug CTest is not a reliable signal while using conda release Qt/OCCT binaries with MSVC Debug CRT; use Release for automated export verification until the runtime stack is made Debug-compatible.
- The new feature is intentionally separate from existing export actions; existing STEP/STL/LRA code paths were not modified.
