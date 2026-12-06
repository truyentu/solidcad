# SC-G0-00-F1 — baseline failure correction

Revision 0.2 — 2026-11-09. State: APPROVED bounded investigation/correction scope, DEC-SC-013. Measured contracts confirm stale test fixtures; correction stays in tests, no production behavior change. Parent SC-G0-00 / REQ-SC-06 / Q02. Master SPEC0.2 remains DRAFT.

## Scope and contract

Resolve BL-20261109-01 and BL-20261109-02 from [triage](../reports/2026-11-09-baseline-failures.md). Preserve existing dirty tree, production geometry/legacy STEP behavior and SDK. Diagnose before editing expectations. No GUI, hardware, global setup, commit/push/delete or delegation.

Classifier: the existing ToleranceProfile default maxDroppedPointRatio=0.02 is a safety contract, supported by Spec04 §3.1(c) and CutTopologyGateTest. Mixed input exceeding that budget must reject with Unknown. A valid OD-only end-open boundary must still classify EndOpenSlot. Do not relax the budget or force a classification on rejected survivors.

STEP: compare the same physical cylinder radius25 mm / height100 mm through MM and INCH files. Output-file units and input shape units are distinct; verify OCCT7.9 transfer semantics using SDK primary headers/source and actual encoded STEP geometry before changing fixture. Keep expected physical radius25±0.01 mm. Do not add a reader scale factor without evidence.

## Acceptance

| ID | Required evidence |
|---|---|
| AC-F1-01 | Fresh RED for both failures and exact classifier stats/rejection budget; preserved pre-edit snapshot |
| AC-F1-02 | Primary OCCT7.9 contract plus controlled file-unit/encoded-radius/readback evidence; distinguish fixture and implementation fault |
| AC-F1-03 | Minimal justified corrections; default mixed-loop rejection and valid OD EndOpenSlot independently checked; no tolerance weakening |
| AC-F1-04 | Targeted affected tests pass, later monolithic subcases actually execute; any new failure receives separate diagnosis |
| AC-F1-05 | New source boundary, fresh default Release configure/build/deploy and full33-case CTest with actual SolveSpace; source unchanged during baseline; limitations explicit |
| AC-F1-06 | Decision, plan, triage, status and work log link exact files/results/next action |

Use incremental build02 only for diagnostics/targeted cycles. Preserve baseline02 reports; final acceptance uses a new run directory. Green baseline can close SC-G0-00/Q02 with limitations, not G0/F12/Q01/W1/W2.

## Outcome — 2026-11-09

VERIFIED / PASS_WITH_LIMITATIONS. [F1 evidence](../../../../debug_output/mini-cad-fixes/20261109_f1_01/verification.json), [fresh baseline03](../../../../debug_output/mini-cad-g0-00/20261109_baseline_03/summary.json). Production source unchanged, two fixture test files corrected after RED/contract proof; default gate0.02 and expected radius25±0.01 preserved. Targeted4/4 and full33/33 PASS,35 fresh exes,107 verified runtime files, actual SolveSpace, source391/delta0. BL-LIM-03 legacy omitted-hole fallback remains open; no GUI/real scan/complete-production certification. Parent SC-G0-00/Q02 closes with limitations; SC-G0-01 planning is next.
