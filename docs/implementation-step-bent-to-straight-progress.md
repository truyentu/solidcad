# Nhật ký implementation — STEP bent-to-straight

Plan: [plan-step-bent-to-straight-index.md](plan-step-bent-to-straight-index.md)
Spec: [spec-step-bent-to-straight-index.md](spec-step-bent-to-straight-index.md)
Cập nhật: 2026-09-27
Chế độ: Native theo yêu cầu người dùng; nhánh feature tại working tree hiện có, không worktree.

## Điểm tiếp tục

**M0 và Task 7–18 đã hoàn thành ở working tree, chưa commit.** Task tiếp theo là **Task 19 — Import action và datum/bend overlays**. Không chạy lại Task 1–18 trừ khi regression mới chỉ ra lỗi.

## Ràng buộc

- Không commit/push/stage bulk khi user chưa yêu cầu.
- Không sửa/readstep runtime, không ghi `%AppData%/G60BMT`, không nới tolerance để test pass.
- Laser MVP chỉ OD; chưa claim full STEP bent conversion, viewer preview hoặc YBC chạy trên máy thật.
- Runtime build/test dùng OCCT 7.9 trước conda.
- Configure/build/test được chia riêng, timeout tối đa 60 giây/request.

## Completed

- M0 Tasks 1–6: tolerance profile, overhang, classification/CAM-safe gates và pinned STEP writer; full CTest Task 6: 12/12 pass.
- Task 7 `StepUnitNormalizer`: unit qua `FileUnits()`, transfer mm, không scale kép; full CTest: 13/13 pass.
- Task 8 `StepBendRecognizer`: cylinder/torus recognition, inward cylinder normal rejection và dominant radius-area group; full CTest: 14/14 pass.
- Task 9 `StepTubeSegmentGraph`: line/arc segments, midpoint signed sweep cho 180°, merge same-support cylinder faces, chain ordering, s ranges; full CTest: 15/15 pass.
- Task 10 `TubeDatumResolver`: `TubeDatum`, first-bend extrados angular zero, arbitrary no-bend frame với YBC lock, miter overhang; full CTest: 16/16 pass.
- Task 11 `YbcCalculator`: exact YBC rows, C shift, no internal rounding, axis sign canonicalization; full CTest: 17/17 pass.
- Task 12 `YbcCompatibilityExporter`: baseline JSON structure, export-boundary rounding và Lsum từ rounded values; full CTest: 18/18 pass.
- Task 13 `OdBoundaryExtractor`: OD edge provenance, seam/internal/material/unresolved roles, logical feature grouping; full CTest: 19/19 pass.
- Task 14 `OdBoundaryMapper`: provenance-first pcurve mapping to `(s,theta)`, no global-nearest fallback, source-face support; full CTest: 20/20 pass.
- Task 15 `StraightSurfaceService`: analytic straight OD surface, origin shift, feature counters và no faceted fallback; full CTest: 21/21 pass.
- Task 16 `StraightSurfaceGate`: completeness/eligibility gate độc lập với legacy camSafe; full CTest: 22/22 pass.
- Task 17 `StraightConversionReport`: export chỉ khi eligible, re-import radius/validity check và report JSON; full CTest: 23/23 pass.
- Task 18 `TubeConversionSession`:
  - Thêm [TubeConversionSession.h](../src/app/TubeConversionSession.h) và `.cpp`.
  - Session sở hữu source shape, straight result shape, status, datum confirmation, tolerances và revision.
  - `setSource`, `setDatumEnd`, `setTolerances` tăng revision và invalidate straight result cũ.
  - `acceptResult(producedAtRevision, output)` từ chối stale result, không ghi đè result hiện tại.
  - `confirmDatum` điều khiển trạng thái `NeedsDatumConfirmation`/`ReadyToConvert`.
  - Convert/session state chỉ hoạt động trong memory, không I/O.
  - TDD RED đã quan sát khi session source chưa tồn tại. Một test contract cho `StepLoadResult{success=true, shape null}` buộc source hợp lệ theo success flag, đã sửa implementation tương ứng.
  - Regression revision stale result, datum confirmation và tolerance revision.
  - Verification: focused `TubeConversionSessionTest` pass; TubeCAD và `tubecad_worker` Release build pass; full Release CTest OCCT 7.9: **24/24 pass**, 7.34 giây.

## Chưa kiểm chứng

UI import action/overlays, in-memory straight preview, feature list/correspondence, export buttons, fixture manifest, YBC golden comparison, rigid-transform invariance và hardware workflow.

## Files thay đổi bởi Task 18

- `src/app/TubeConversionSession.h/.cpp`
- `tests/Unit/test_tube_conversion_session.cpp`
- `tests/CMakeLists.txt`
- `CMakeLists.txt`

Các file M0/Task 7–17 vẫn được giữ nguyên trong working tree.

## Handoff

Task 19 là import action và datum/bend overlays trong UI/viewer. Phải giữ đường `Convert STEP-only Tube` debug hiện tại không đổi, thêm action `Import Bent STEP...`, chạy phân tích nền, hiển thị source shape và overlay riêng. Bắt đầu TDD/manual verification phù hợp; không commit tự động.

Detailed historical ledger: `.superpowers/sdd/plan-step-bent-to-straight-index/progress.md`.
