# Mini CAD scan-design upgrade — master spec

Program: SC-CAD-UPGRADE. Revision: 0.2. Date: 2026-11-08.
Document state: DRAFT — được tổng hợp từ research và phạm vi user đã xác nhận; **chưa được ghi nhận user duyệt toàn bộ spec hoặc implementation**.

Entry point và trạng thái công việc: [UPGRADE_STATUS.md](UPGRADE_STATUS.md). Trình tự: [ROADMAP.md](ROADMAP.md). Quyết định: [DECISIONS.md](DECISIONS.md).

## 1. Mục đích

User mở scan 3D/point cloud để thiết kế thêm bracket/gá đỡ và khung ống/roll cage. Scan là nguồn reference có units/transform/provenance; part mới là mô hình CAD có sketch, parameters, dependency và geometry có thể lưu/mở/sửa lại.

Đợt upgrade lấy cảm hứng chức năng/workflow SolidWorks, không cam kết mọi tính năng, file format hoặc API của SolidWorks. Hai workflow đầu là W1 bracket và W2 frame tích hợp bracket. Vỏ cong/freeform không thuộc đường găng hiện tại.

## 2. Context bắt buộc cho người chưa đọc chat

- Repo là TubeCAD, C++17/Qt6/VTK/OCCT 7.9/Eigen/SolveSpace. App chính ở `src/app`; có thư viện model/solver và một số library scaffolds chưa được tích hợp đầy đủ.
- Legacy tube/frame đã có anchor mesh, editable centerline line/arc, multi-tube, mirror/duplicate, build/trim và exports. Tái sử dụng có regression; không viết lại toàn bộ trước khi có baseline.
- Sketch và Extrude có UI; Cut/Revolve/Fillet/Chamfer có core nhưng handler tạo feature trong app chính còn stub tại thời điểm audit.
- Plane handling, raw/display, body ownership, CAD persistence, Release assertion và CAD export cần củng cố trước khi mở rộng workflow scan.
- Source/fixtures/fresh logs mới xác nhận trạng thái runtime; audit, test source tồn tại, binary hoặc plan cũ không đủ để tuyên bố feature hoạt động.

Evidence chi tiết: [audit](../../audit-mini-cad-features-2026-11-08.md). Cơ sở workflow/SolidWorks/version: [research](../../research-scan-reference-solidworks-2026-11-08.md).

## 3. Phạm vi và ngoài phạm vi

**MVP G0–G3 đề xuất:** foundation đúng, mesh/point-cloud reference workspace, ROI/alignment, datum/section/measurement, sketch và features đủ dựng bracket; frame theo hardpoint scan, trim/cope, bracket/gusset liên kết, clearance, editable project và exports/cut list có kiểm chứng.

**G4 theo nhu cầu:** feature nâng cao để thao tác nhanh hơn, thêm import formats, hole variants, fillet/chamfer/pattern/mirror tổng quát, drawing/DXF tối thiểu.

**Tương lai:** vỏ cong/spline/loft/boundary/surface/thicken/shell, sheet-metal subsystem đầy đủ, general mate solver, automatic reconstruction và registration nâng cao. Không tự kéo các mục này vào MVP.

Không thay đổi convention YBC đã dùng ở pipeline tube để thuận tiện cho CAD; không dùng readstep executable/AppData làm dependency mới. Không cam kết CAD feature history được bảo toàn trong STEP; native project mới là nguồn editable history.

## 4. Outcomes để nghiệm thu

### W1 — Bracket theo vùng scan

Import mesh và variant point cloud → xác nhận units/căn frame → chọn vùng mặt lắp/lỗ → fit datum có quality report → tạo sketch trên plane đúng → Extrude/Cut/Hole bracket → kiểm clearance/coverage → sửa dimension/đổi datum → undo/redo → save/reopen/rebuild → export selected bracket STEP và re-import kiểm expected geometry.

Part phải giữ source reference/nominal parameters, không chỉ là solid hiển thị tạm. Test phải có plane nghiêng/offset; không chỉ chạy trên XY.

### W2 — Frame và bracket trong cùng context

Scan không gian lắp → datum/hardpoints/symmetry → 3D layout → BentTube hoặc CutWeldMember rõ ràng → build multi-member → trim/corner policy → bracket/gusset dựa tube reference → check tube outer-envelope/part clearance → đổi hardpoint/OD/pose → save/reopen → member/frame STEP và cut list/bend data phù hợp.

Member/part có identity riêng; intermediate geometry không xuất hiện trong final result ngoài ý định. Source mất/thay đổi phải báo stale/broken, không âm thầm neo sai geometry.

## 5. Contract phải giữ qua mọi milestone

1. **Units/frame:** normalize vào model units ở một chỗ; origin/u/v/n của sketch dùng chung cho input, render, snap, wire và export. Tách model transform khỏi display-only offset.
2. **Scan fidelity:** raw scan immutable; LOD/mask/derived mesh có revision và source mapping. Thay LOD không đổi measurement/datum/anchor.
3. **Reference identity:** asset/part/body/feature/reference có IDs ổn định trong project; source revision/transform đủ để invalidation. Không coi face/cell index đơn lẻ là identity bền.
4. **Feature lifecycle:** selected inputs/body scope, preview, validation, commit/cancel rõ; failure không được ghi thành success hoặc mở export sai.
5. **Body history:** consumed inputs/final bodies rõ, base→cut không giữ base chưa cắt trong final compound.
6. **Edit/persistence:** dependencies/parameters/entities/constraints/frames/scan links/tube states đủ cho reopen-edit-rebuild; undo/redo là transaction phù hợp model.
7. **Fit/clearance:** residual, coverage, source quality, nominal-vs-fit và design clearance tách nhau. Cloud/open mesh không tự có inside/outside hoặc bảo đảm vùng chưa scan.
8. **Tube semantics:** CLR/line/arc/tangent của BentTube khác length/end treatment của CutWeldMember; profile/OD envelope mới là geometry dùng kiểm clearance.
9. **Verification:** mỗi lát có outcome hình học và acceptance cụ thể; Release checks còn hiệu lực; UI được kiểm thực hoặc có manual evidence phù hợp.
10. **Compatibility:** giữ existing user work và regression legacy tube/STEP; không mặc nhiên dùng path/cache/binary máy cũ.

## 6. Requirement traceability — không bỏ sót 100 ID

Acceptance chi tiết của từng ID nằm tại [checklist baseline](../../checklist-mini-cad-scan-design-2026-11-08.md). Bảng này gán mỗi ID vào đúng một nhóm requirement, không chép lại trạng thái tiến độ. Dải `S01-S12` nghĩa tất cả ID từ S01 đến S12.

| Requirement | Nhóm outcome | Checklist IDs sở hữu | Acceptance chính |
|---|---|---|---|
| REQ-SC-01 | Reference workspace và scan data | F01,F03,F04,F08,S01-S12 | Đúng units/raw/provenance/asset/transform, query/selection và reload có kiểm soát |
| REQ-SC-02 | Datum, section và sketch | F02,R01-R12,K01-K12 | Dựng reference/curve/sketch đúng local/world frame, constraints và scan quality |
| REQ-SC-03 | CAD feature/body/edit behavior | F05,F06,F09,F10,B01-B14 | Chọn đúng input/body, tạo/sửa/cancel feature, final geometry và history đúng |
| REQ-SC-04 | Native project và export | F07,F11 | Reopen-edit-rebuild và selected-body export/re-import đúng |
| REQ-SC-05 | Frame và integration bracket | T01-T14 | W2, legacy reuse, member semantics/clearance/trim/cut list chính xác |
| REQ-SC-06 | Verification và deliverables | F12,Q01-Q12 | Fixture/evidence/build/UI/negative cases và W1/W2 được kiểm đúng scope |
| REQ-SC-07 | Advanced/future | X01-X12 | Chỉ triển khai khi scope tương ứng được chọn; X11 có phần G4/F như baseline |

Khi triển khai một lát, ghi `task ID → requirement IDs → checklist IDs → acceptance/test/evidence`. Một ID có thể cần nhiều lát; chỉ đánh dấu nghiệm thu khi toàn bộ acceptance của ID được kiểm. Không renumber/xóa ID để làm tiến độ trông hoàn thành.

## 7. Những phần chưa chốt bằng chứng

- Scan thực, scanner quality/units, dữ liệu benchmark và dung sai lắp: chưa có từ user. Không lấy tolerance 0.05 mm của STEP tube làm mặc định cho scan.
- Exact interfaces/schema choices, persistence strategy, stable topology mechanism và command layer: cần spec của active slice, dựa source hiện có. Không tự chọn full OCAF migration.
- Toolchain/dependency paths và reproducible build: VS tools, Qt6.8.3/OCCT7.9.0 candidate và Eigen source đã locate; VTK candidate thiếu Qt. [P1 SDK spec/plan](specs/G0-00-P1-private-sdk.md) chuẩn bị stack riêng rồi P2 CMake integration; execution approval DEC-SC-011, actual evidence tại status. SC-G0-00 vẫn phải fresh configure/build/test; không reuse cache cũ.
- Vị trí approval: ghi tại DECISIONS và status khi user duyệt revision/scope. Draft này không phải lý do hỏi lại permission cho thao tác đã được user cho phép trước đó.

## 8. Contract của lát đầu tiên

[SC-G0-00 slice spec](specs/G0-00-baseline.md) revision 0.1 và [execution plan](plans/2026-11-08-g0-00-baseline.md) revision 0.2 APPROVED cho baseline scope tại DEC-SC-008, cụ thể hóa REQ-SC-06/Q02 bằng AC-G000-01…08. Lát này chỉ establish build/test baseline từ working tree hiện tại; không sửa CAD geometry, không đóng F12/Q01/W1/W2. Thiếu dependency/source portability là precondition phải ghi nhận, không giả thành baseline pass.

User đã yêu cầu hoàn thiện spec/plan và tiếp tục thực thi baseline (DEC-SC-008); master contract tổng thể vẫn DRAFT. Không tạo thêm approval gate cho thao tác đã được phép trong scope hiện tại.

## 9. Revision và thay đổi phạm vi

Khi user thay đổi outcome hoặc một design decision làm đổi contract: ghi decision/reason/affected IDs, sửa revision/spec và plan liên quan, sau đó status. Không đổi acceptance chỉ để test pass. Những phát hiện implementation không làm đổi scope được ghi như kỹ thuật thông thường và tiếp tục trong authorization hiện có.

Revision 0.1 — 2026-11-08: tổng hợp scope/research/backlog thành spec draft có traceability và entry point qua status; chưa implementation.

Revision 0.2 — 2026-11-08: liên kết contract/plan SC-G0-00, cập nhật evidence toolchain/dependency và ranh giới planning/execution. Không đổi scope W1/W2 hoặc 100 checklist IDs.
