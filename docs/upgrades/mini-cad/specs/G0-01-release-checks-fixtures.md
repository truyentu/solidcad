# SC-G0-01 — Release assertions và fixture manifest

Revision0.2 — 2026-11-09. Scope APPROVED by user instructions DEC-SC-014/015, active plan0.2. Resume adapter covers byte-identical runtime duplicates and product read/MainWindow evidence; acceptance IDs/outcomes below unchanged. Parent REQ-SC-06, F12/Q01; Q02 baseline03 remains historical VERIFIED, master SPEC0.2 remains DRAFT.

## Outcomes and design

Every registered test target, including sibling test_sketch_solver, keeps standard assert effective in optimized builds. Apply target-scoped /UNDEBUG (MSVC) or -UNDEBUG plus a forced test-only header that errors if NDEBUG remains. Production libraries/app/worker flags stay unchanged. Alternative replacing every assertion is broader and duplicates runtime checks; global NDEBUG removal changes production semantics. Neither is selected.

A parent/child Release assertion test must observe correct expected42 succeed and incorrect43 fail specifically at a standard assert, without GUI crash dialogs. Solver checks must return failure for unsolved/incorrect residuals/missing required backend, rather than log FAILED/PARTIAL and exit0. Its controlled wrong distance expected101 (constraint still100) must exit nonzero. Model/QApplication integration gets the accurate CTest name PartDocumentIntegrationTest; it is not an actual MainWindow test.

New fixture set tests/fixtures/scan-cad has literal point files and declarative CAD recipes; each entry has stable ID, SHA256, mm units, right-handed world frame, provenance/version, coverage/purpose, independent expected values and explicit length/volume tolerances. Existing five STEP inventory fixtures and not-comparable labels remain untouched.

Synthetic cases:

- Oblique plane grid9 points: origin(10,4,6), x+2y+2z=30, unit normal(1/3,2/3,2/3), centroid(10,4,6). Grid coordinates origin+i(2,-2,1)+j(2,1,-2), i,j=-10,0,10; bounds(-30,-26,-24)…(50,34,36).
- Hole perimeter12 points: center(10,-5,6), radius5, axisZ, complete circle sampled using cardinal and3-4-5 offsets. Point residual/centroid/radius independent of fitting code.
- CAD bracket through-hole: box80×40×8, hole radius5 at(20,20), throughZ. Expected volume25600-200π mm³, one solid, bounds(0,0,0)…(80,40,8).
- Straight annular tube: axisX, outer10/inner8, length120. Expected volume4320π mm³, one solid, bounds(0,-10,-10)…(120,10,10).

Fixture validation checks actual data/OCCT primitive shapes against these expectations. Point residuals and analytic-volume formulas are not obtained from a product fit/result. SHA tampering, invalid units and deliberately wrong expected volume must fail against copies under debug_output. No new production geometry/fitting API is introduced.

## Acceptance

| ID | Required outcome/evidence |
|---|---|
| AC-G001-01 | Source/git/target/assertion audit and preserved before snapshot; requirements mapped F12/Q01 |
| AC-G001-02 | RED: standard assert disappears in current Release; GREEN: wrong expected fails with assertion diagnostic, correct succeeds; all test targets protected, production flags unchanged |
| AC-G001-03 | Solver failures produce nonzero, controlled wrong expected101 fails, normal real SolveSpace passes; truthful PartDocument test naming |
| AC-G001-04 | Four synthetic fixtures with hashes/units/frame/provenance/independent expected and positive geometry checks; negative hash/units/volume checks fail |
| AC-G001-05 | Default incremental Release graph + deployed-runtime audit + full registered CTest, no dropped old cases except explicit name correction; source boundary stable during final verification |
| AC-G001-06 | Real scan fixture has user-confirmed units, coverage/purpose, content hash and provenance, read/import verification; never relabel synthetic as real |
| AC-G001-07 | Actual MainWindow/UI evidence or scoped manual checklist per F12; model test rename alone cannot satisfy this |
| AC-G001-08 | Status/log/plan/decision/checklist accurately distinguish implemented synthetic/assertion foundation from unavailable real/UI evidence |

Intake checkpoint2026-11-09: PG1_aligned.stl,366432134 bytes/7328641 triangles, byte-read/hash verified and user-confirmed mm/purposes mặt gá bracket/khung ống in [metadata](../fixtures/pg1-aligned.metadata.json). Actual StlLoader async full-resolution read (enableDecimation=false only) PASS72.602s, all polygons/bounds preserved; default options timed out at diagnostic180s cap. Entire-asset read coverage is recorded; exact measurement ROI/frame/reference remains unspecified. [Report](../reports/2026-11-09-g0-01-real-scan-intake.md). MainWindow/menu/render outcome pending after Computer Use capture failure; AC06 remains partial and AC07 open. No UI evidence inferred from headless product read or model checks. F12/Q01 stay unchecked while acceptance remains incomplete; no silent synthetic-as-real substitution or master approval change.

## Verification boundary

Use existing baseline03 build cache for incremental verification; retain original baseline03 evidence and failed G001 build logs. New logs under debug_output/mini-cad-g0-01/20261109_g001_01. Production executables/libraries must remain unchanged or have an explained build-metadata-only relink. DEC-SC-015 permits guarded identical-runtime duplicate handling and product PG1 read/display plus actual MainWindow checks. GUI launch requires sandbox command escalation. No SDK/global settings/production geometry or UI behavior changes, agents/worktree/commit/push/delete. Keep BL-LIM-03 open.
