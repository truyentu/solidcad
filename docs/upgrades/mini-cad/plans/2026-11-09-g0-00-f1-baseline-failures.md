# SC-G0-00-F1 execution plan

> Use executing-plans inline, no agents/worktree/commit. User continuation DEC-SC-013 authorizes the bounded fixes and verification.

Revision 0.2 — measured fixture corrections. Spec: [F1](../specs/G0-00-F1-baseline-failures.md). Goal: correct two baseline failures from measured contracts, retain safety and physical expectations. Stack: VS2022 x64 Release /MD, P1 READY Qt6.8.3/VTK9.3.1/OCCT7.9.0/Eigen3.4.0, real SolveSpace.

## Task 1 — capture RED and diagnostics (AC-F1-01/02)

- [x] Save Source-Snapshot/git state and copies of two test files under debug_output/mini-cad-fixes/20261109_f1_01 before edits.
- [x] Run CTest Release -R '^(StraightNotchedExportTest|StepUnitNormalizerTest)$' -V against build02 with bin/Release + Windows-only PATH; save exit8/full output. These four selected console tests require no QApplication.
- [x] In tests/Unit/test_straight_notched_export.cpp, log outerSurfaceCutKindName(result.stats.kind), classificationRejected, sourcePointCount, outerCandidatePointCount, droppedPointRatio, maxDroppedPointRatio and touches flags immediately before mixed-loop assertion. Rebuild test_straight_notched_export and rerun RED.
- [x] In tests/Unit/test_step_unit_normalizer.cpp, log CYLINDRICAL_SURFACE/unit STEP entities and readback radii for MM, prescaled INCH and same-mm-shape INCH. Rebuild test_step_unit_normalizer and rerun RED with radius25 assertion retained.
- [x] Read official SDK StepData_StepModel local/write-unit separation and obtain OCCT7.9 source if reachable; save source URLs/errors and controlled results. Record root cause; update implementation tasks with exact minimal changes before applying corrections.

Native commands use tools/mini-cad-build/Session.ps1, overridden $logs, Invoke-BuildNative, --config Release --parallel 2 -- /nr:false and process-local CL=/MP2 restored in finally. Do not mutate SDK or source outside named files for diagnosis.

## Task 2 — bounded correction (AC-F1-03/04)

Task1 evidence: [diagnostic RED](../../../../debug_output/mini-cad-fixes/20261109_f1_01/red-diagnostics-20261109_013221_617.stdout.log). Classifier rejected5/18=0.277778 against0.02, Unknown. OCCT V7_9_0 STEPControl_Writer::Transfer sets local unit from UnitsMethods; StepData_StepModel distinguishes local/write unit. Prescaled INCH encoded radius0.03875007750016 inch gives0.9842519685 mm; same-mm-shape INCH encoded0.984251968504 inch with conversion25.4 gives25 mm. MM radius25 returns25. Production behavior agrees with contract; correct test fixtures, no src/ changes.

Exact edits in tests/Unit/test_straight_notched_export.cpp:

1. Rename mixed test to testOuterSurfaceCutClassifierRejectsMixedLoopAboveDropBudget; preserve all18 input points. Replace stale accepted assertions with:

```cpp
EXPECT_EQ(result.stats.kind, OuterSurfaceCutKind::Unknown);
EXPECT_TRUE(result.stats.classificationRejected);
EXPECT_EQ(result.stats.sourcePointCount, 18);
EXPECT_EQ(result.stats.outerCandidatePointCount, 13);
EXPECT_EQ(result.stats.droppedPointCount, 5);
EXPECT_NEAR(result.stats.droppedPointRatio, 5.0 / 18.0, 1e-12);
EXPECT_TRUE(!result.stats.isClosed);
EXPECT_TRUE(!result.stats.warnings.isEmpty());
```

2. Add testOuterSurfaceCutClassifierKeepsOdEndOpenSlot with the13 explicit OD points of that boundary, same dimensions/default profile. Preserve EndOpenSlot/touchesEnd/!touchesStart/!isClosed assertions, require source13/outer13/dropped0/!rejected. Register it immediately after mixed rejection in existing main. Do not feed rejected survivors into production.
3. In tests/Unit/test_step_unit_normalizer.cpp remove inchScale/BRepBuilderAPI_Transform and pass millimetreCylinder to both writeWithUnit calls. Keep detected MM/INCH and radius25±0.01 checks; remove temporary third-write/file-copy diagnostics (retained under debug_output).

```cpp
EXPECT_TRUE(writeWithUnit(millimetreCylinder, mmPath, QStringLiteral("MM")));
EXPECT_TRUE(writeWithUnit(millimetreCylinder, inchPath, QStringLiteral("INCH")));
```

4. Rebuild two test targets and run the four targeted names using Invoke-BuildNative. If another mixed exporter assertion is newly reached, capture the report before selecting its disposition; do not bypass the classifier gate.

Newly reached RED: [export report diagnostic](../../../../debug_output/mini-cad-fixes/20261109_f1_01/targeted-tests-20261109_013534_169.stdout.log) confirms mixed exporter input12/outer9/dropped3=25%, Unknown and rejection warning. Existing test falsely expects EndOpenSlot; legacy exporter then attempts a side-hole fallback and warns it omitted the invalid hole. This is NOT verified complete production conversion. Retain it as a diagnostic-rejection case, separately exercise OD-only routing with the same9 OD points. In tests/Unit/test_straight_notched_export.cpp parameterize common setup as checkExporterOpenSlotClassification(bool mixedInput); include3 inner points only for mixedInput. Before accepted-route assertions:

```cpp
if (mixedInput) {
    EXPECT_EQ(cut.value(QStringLiteral("kind")).toString(), QStringLiteral("unknown"));
    EXPECT_EQ(cut.value(QStringLiteral("sourcePointCount")).toInt(), 12);
    EXPECT_EQ(cut.value(QStringLiteral("outerCandidatePointCount")).toInt(), 9);
    EXPECT_EQ(cut.value(QStringLiteral("droppedPointCount")).toInt(), 3);
    EXPECT_TRUE(result.warnings.join(QStringLiteral(" | ")).contains(QStringLiteral("classification rejected")));
    EXPECT_TRUE(notch.value(QStringLiteral("reconstructionMode")).toString() != QStringLiteral("outerSurfaceOpenBoundarySlot"));
    return 0;
}
```

Two named wrappers register mixed diagnostics and OD-only acceptance; do not require success or camSafeStep for mixed geometry. Preserve all accepted-route geometry checks for clean input. Add final suite completion output after testMapperBendWarning succeeds so fresh logs establish later subcases ran. Report legacy fallback behavior as open production-conversion limitation; do not silently fix unrelated export flow.

- [x] Select fixture correction only if Task1 proves stale inputs/expectations; otherwise define a separate production change and regression before editing it. Keep default ratio0.02 and physical radius25±0.01.
- [x] Run targeted CutTopologyGateTest, StraightNotchedExportTest, StepUnitNormalizerTest and StepWriterSchemaTest. Diagnose newly reached failures independently; no broad expected edits. [Final4/4 PASS](../../../../debug_output/mini-cad-fixes/20261109_f1_01/targeted-tests-20261109_013627_994.stdout.log), export suite all-subcases marker present, STEP missing-file subcase reached.

Self-review against before-copies: only two test files changed ([source delta](../../../../debug_output/mini-cad-fixes/20261109_f1_01/source-fix-delta.json)); production/SDK/expected25/tolerance profiles/registrations unchanged. Mixed inputs preserved, accepted OD input checks retained, no use of rejected survivors in production. Inline review honors no-delegation instruction; no independent reviewer claimed.

## Task 3 — final baseline and checkpoint (AC-F1-05/06)

- [x] Freeze source after corrections. New run20261109_baseline_03 under out/mini-cad-g0-00 and debug_output/mini-cad-g0-00. Use existing baseline02 configure/build/runtime/CTest recipes with new run paths; no old-output overwrite.
- [x] Verify all8 parent acceptance IDs via default graph,107 runtime fingerprints,35 fresh exes, all33 registered cases, real SolveSpace and source-before/after delta0. Keep mandatory versus optional skips explicit.
- [x] Update triage disposition, spec/plan progress, status and append WORK_LOG. Record changed files, evidence, limits and next SC-G0-01 action only if baseline passes.

Final outcome VERIFIED / PASS_WITH_LIMITATIONS: [baseline03 summary](../../../../debug_output/mini-cad-g0-00/20261109_baseline_03/summary.json), [F1 evidence](../../../../debug_output/mini-cad-fixes/20261109_f1_01/verification.json). Full CTest33/33,9.83s, no JUnit skipped/not-run;2 optional internal real STEP skips, cassert/GUI/production conversion remain open. Finalizer first attempt falsely compared one nested JSON array against391 objects in PS5.1; direct assignment gives391 versus391/delta0. Only debug verification helper changed; no source/build changes or redundant full rebuild. Diagnostic delta retained separately. Next action SC-G0-01 planning only.
