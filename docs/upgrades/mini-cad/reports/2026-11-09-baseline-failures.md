# Baseline20261109 — failure triage

Date2026-11-09. Initial baseline02 sau P2:391 files/delta0,31/33 TEST_FAILURES. Current disposition: **RESOLVED_TEST_FIXTURES / baseline03 PASS_WITH_LIMITATIONS33/33**, SC-G0-00/F1/Q02 VERIFIED. BL-LIM-03 production fallback gap remains OPEN.
Entry: [status](../UPGRADE_STATUS.md). DEC-SC-012 scope giữ portability/source-preserving baseline; DEC-SC-013 continuation cho bounded F1 contract/corrections/verification. Không geometry/UI/SDK behavior changes.

Final evidence: [baseline03 summary](../../../../debug_output/mini-cad-g0-00/20261109_baseline_03/summary.json), [F1 verification](../../../../debug_output/mini-cad-fixes/20261109_f1_01/verification.json). Fresh configure/build0, runtime107 fingerprints/35 exes/worker-help0, full CTest33/33 exit0(9.83s), real SolveSpace, source391/delta0. Only2 test files changed before freeze; no tolerance weakening. Source guard initially false-failed due PS5.1 nested ConvertFrom-Json array; direct391-versus391 comparison passes, diagnostic delta preserved. Original failure findings below remain historical; F1 contract evidence/disposition records corrections.

## Fresh evidence

- [Summary](../../../../debug_output/mini-cad-g0-00/20261109_baseline_02/summary.json): configure0/build0, full CTest8, solver verbose0;33 registered/JUnit cases,31 passed/2 failed,0 CTest skipped/not-run.
- [JUnit](../../../../debug_output/mini-cad-g0-00/20261109_baseline_02/ctest-release.xml), [full LastTest](../../../../debug_output/mini-cad-g0-00/20261109_baseline_02/LastTest-full.log), [native commands](../../../../debug_output/mini-cad-g0-00/20261109_baseline_02/commands.jsonl).
- [Runtime audit](../../../../debug_output/mini-cad-g0-00/20261109_baseline_02/runtime-validation.json):107 copied DLL/plugin files khớp source/destination/P1 fingerprints,35 fresh exes, worker help0, sanitized process PATH. Actual SolveSpace backend PASS, không stub/FAILED nội bộ.
- Windows x64 Release /MD, VS2022/MSVC19.44, Qt6.8.3/VTK9.3.1/OCCT7.9.0/Eigen3.4.0. No missing-DLL startup failure trong failed cases; cả hai chạy đến explicit domain assertions. Không kết luận root cause chỉ từ labels.

## BL-20261109-01 — StraightNotchedExportTest

Observed: `START isolated mapper bend`, `FAIL EQ line 1379`, `FAIL EQ line 3016`; native case exit1.

Source tại [test_straight_notched_export.cpp](../../../../tests/Unit/test_straight_notched_export.cpp):1379 là `EXPECT_EQ(result.stats.kind, OuterSurfaceCutKind::EndOpenSlot)` trong `testOuterSurfaceCutClassifierExtractsEndOpenSlotFromMixedLoop`, gọi `OuterSurfaceCutClassifier::classify`. Line3016 là macro trong main nhận result1. Nhãn START không chỉ đúng assertion thực tế đang fail.

Fixture: mixed inner/outer loop18 points, developedLength291, outerRadius19.05, innerRadius17.05. Expected EndOpenSlot; actual enum chưa có trong log, chỉ biết không bằng expected. Chưa xác lập bug implementation hay fixture/contract; không giả root cause là mapper/ABI.

Next repro slice: instrument isolated copy/diagnostic cho input fixture này, log actual kind/touchesStart/touchesEnd/isClosed/dropped points/outer chain và tolerance profile; đối chiếu classifier contract trước khi chọn fix. Không đổi expected hoặc tolerance để làm suite xanh. Main returns ngay nên các subcases sau failure này chưa được thực thi trong run.

## BL-20261109-02 — StepUnitNormalizerTest

Observed: MM và INCH files được ghi/read thành công; `FAIL 70: 0.984252 vs 25`, native case exit1. Source: [test_step_unit_normalizer.cpp](../../../../tests/Unit/test_step_unit_normalizer.cpp):70, assertion radius của `inch.shape` bằng25±0.01; MM assertion trước đó pass, detected unit checks MM/INCH pass.

Fixture tạo millimetre cylinder radius25/height100, scale shape1/25.4 rồi gọi writer với unitINCH. [Writer](../../../../src/core/export/StraightTubeStepWriter.cpp) đặt `write.step.unit`; [reader](../../../../src/core/import/step/StepUnitNormalizer.cpp) gọi SetSystemLengthUnit(1.0) trước TransferRoots. `0.984252` xấp xỉ25/25.4. Đây là dữ liệu để kiểm fixture/write-unit/read-system-unit contract, chưa chứng minh normalizer phải nhân thêm25.4.

Next repro slice: kiểm STEP length-unit entity và cylinder radius encoded cho MM/INCH output; xác định writer input unit contract theo OCCT7.9 trước khi sửa reader/writer hoặc fixture. Không đổi expectation sang0.984252 hoặc nới tolerance. Missing-file subcase sau first function chưa chạy vì early return.

## Evidence limitations và disposition

### F1 contract evidence — 2026-11-09

DEC-SC-013 authorizes bounded correction after user continuation. Fresh [original RED](../../../../debug_output/mini-cad-fixes/20261109_f1_01/red-original-20261109_012257_826.stdout.log) reproduces both failures; [instrumented RED](../../../../debug_output/mini-cad-fixes/20261109_f1_01/red-diagnostics-20261109_013221_617.stdout.log) establishes:

- BL-01 actual Unknown, classificationRejected=true, source18/outer13/dropped5, ratio0.277778 > budget0.02, touches false before early return. Spec04 §3.1(c), ToleranceProfile and CutTopologyGateTest require rejection. Correct mixed test to check rejection and separately test explicit OD-only boundary acceptance; keep production gate unchanged.
- BL-02 MM encoded radius25/readback25. Prescaled-INCH encoded0.03875007750016 inch/readback0.984252 mm. Same-mm-shape-INCH encoded0.984251968504 inch/readback25 mm; both INCH files contain conversion25.4. STEP files retained in [F1 artifacts](../../../../debug_output/mini-cad-fixes/20261109_f1_01/). Fixture double-scaled the shape; use same mm shape for both writer output units, preserve expected25±0.01.
- Primary source: [OCCT V7_9_0 STEPControl_Writer.cxx](https://github.com/Open-Cascade-SAS/OCCT/blob/V7_9_0/src/STEPControl/STEPControl_Writer.cxx), Transfer sets local unit from UnitsMethods::GetCasCadeLengthUnit; official installed StepData_StepModel.hxx distinguishes local transfer unit and write unit. [Downloaded primary source](../../../../debug_output/mini-cad-fixes/20261109_f1_01/STEPControl_Writer-V7_9_0.cxx). Web tool route404; sandbox download failed, approved outside-sandbox read-only request succeeded.
- Initial direct dot-source was blocked by process ExecutionPolicy; no repro ran in that failed command. Subsequent scripts use powershell.exe -NoProfile -ExecutionPolicy Bypass -File (process only), Stop on errors, preserve native exits. No global policy changed.
- After classifier fixture correction, a newly reached exporter subcase failed expecting EndOpenSlot on another mixed loop. [RED/report](../../../../debug_output/mini-cad-fixes/20261109_f1_01/targeted-tests-20261109_013534_169.stdout.log): source12/outer9/dropped3=25%, Unknown, rejection warning. Corrected into separate mixed rejection diagnostics and clean9-point OD routing; accepted route keeps all original CAM-safe/cylindrical face checks. [Targeted4/4 PASS](../../../../debug_output/mini-cad-fixes/20261109_f1_01/targeted-tests-20261109_013627_994.stdout.log), all later export subcases finish. [Only2 test source files changed](../../../../debug_output/mini-cad-fixes/20261109_f1_01/source-fix-delta.json); no production/SDK/tolerance edit.
- New limitation **BL-LIM-03**: legacy exporter can continue into side-hole fallback after mixed topology rejection and emit an omitted-hole warning while writing output. F1 verifies diagnostics and valid OD route; it does not certify rejected-input output complete or production-ready. Preserve this gap for future export eligibility/completeness integration (Spec04 §2/3.1(c)); green baseline does not close it.

- Release cassert chưa được chứng minh có hiệu lực; F12/Q01 còn mở. Những failed EXPECT macros ở trên hoạt động trong Release nhưng không chứng minh mọi assert của toàn suite.
- Hai optional real STEP subcases trong StepOnlyTubeUnfolderTest skip vì relative path `debug_output/solidworks_addin/20260504_215110/payload/tube_trimmed.step` không có tại cwd `out/mini-cad-g0-00/20261109_baseline_02/tests`. CTest case vẫn pass; phân biệt với0 skipped ở JUnit. Không copy fixture user vào để che skip.
- MainWindowIntegrationTest kiểm model/QApplication, không actual MainWindow. Worker --help chỉ startup; Worker CLI unit test chỉ JSON. Manual GUI/OpenGL render, real scan và production conversion chưa run.
- Không sửa C++/tests/expected/SDK trong lượt P2. Chưa được phép biến source-preserving baseline thành domain fix. Next action là chuẩn bị/review fix slice cho hai failures với repro/acceptance/source ownership rồi full CTest lại sau fix; SC-G0-01 vẫn ở sau baseline đủ. Không mark Q02/G0/W1/W2 complete.
