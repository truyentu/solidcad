# Mini CAD upgrade — roadmap và thứ tự phụ thuộc

Revision 0.4 — 2026-11-24. State: DRAFT (Master Roadmap tích hợp 48 Functions & 6 Phases đã mở rộng tại [08-MASTER-ROADMAP.md](../../scan-cad-ecosystem-spec/08-MASTER-ROADMAP.md), vẫn giữ nguyên ánh xạ 100 Checklist IDs `G0→G4` bên dưới).
Tiến độ live chỉ ở [UPGRADE_STATUS.md](UPGRADE_STATUS.md). Contract: [SPEC.md](SPEC.md). [Checklist](../../checklist-mini-cad-scan-design-2026-11-08.md) giữ acceptance chi tiết của 100 function IDs.

## 1. Thứ tự gate

| Gate | Scope đề xuất | Observable outcome | Điều kiện chuyển tiếp |
|---|---|---|---|
| G0 | F01-F12, Q01-Q02 | CAD đơn giản đúng plane/units/body, lưu/mở/export đúng, baseline kiểm được | Fresh evidence cho contract nền tảng, không có known failure làm sai outcome tiếp theo |
| G1 | S01,S03-S07,S09-S12,R01-R12,Q06 | Mesh/cloud → ROI/alignment → datum/section/measurement có provenance | Geometry/reference/LOD/coverage có expected fixtures và behavior phù hợp |
| G2 | K01-K05,K08,K11-K12,B01-B02,B04-B05,B14,Q03,Q05,Q08,Q10 | W1 bracket theo scan, editable/save/export | Kiểm mesh/cloud và plane nghiêng, manual/UI evidence và geometry độc lập |
| G3 | T01-T14,B13,Q04,Q07,Q09,Q11 | W2 frame + bracket theo hardpoints, trim/clearance/cut list | Update/reopen/export giữ geometry/reference/member semantics |
| G4 | Các dòng G4 trong checklist, Q12; phần phù hợp của X11 | Productivity/manufacturing theo nhu cầu | Không kéo vào đường găng trước khi W1/W2 ổn nếu chưa cần |
| Future | Các dòng F trong checklist; phần advanced X11 | Freeform/advanced workflows | Spec và scope riêng khi user chọn |

Gate là tập acceptance, không phải một task khổng lồ. Không triển khai cả gate trong một patch. Spec/plan của lát đang active phải đủ hẹp để finish và verify rõ ràng.

## 2. Lát G0 và prerequisites đề xuất

| Task ID | Outcome | Coverage chính | Phụ thuộc |
|---|---|---|---|
| SC-G0-00 | Xác định toolchain/dependencies, current branch/dirty state, baseline build/test và command chạy được trên máy hiện tại; [slice spec](specs/G0-00-baseline.md), [plan](plans/2026-11-08-g0-00-baseline.md) | Q02 | Source giữ nguyên; build mới; thiếu deps/portability là prerequisite, không thành baseline pass |
| SC-G0-00-P1 | SDK riêng + consumer compile/link/offscreen probe; [spec](specs/G0-00-P1-private-sdk.md), [plan](plans/2026-11-08-g0-00-p1-private-sdk.md) | Hỗ trợ Q02, không đóng ID | P1 execution approved DEC-SC-011; actual progress tại status |
| SC-G0-00-P2 | TubeCAD CMake discovery/deployment tiêu thụ P1 SDK; contract trong P1 spec | Hỗ trợ Q02, không geometry fix | P1 outcome + spec/plan P2 riêng; xong lấy source boundary mới rồi rerun SC-G0-00 |
| SC-G0-01 | [Fixture/assertions spec](specs/G0-01-release-checks-fixtures.md), [execution plan](plans/2026-11-09-g0-01-release-checks-fixtures.md) | F12,Q01 | SC-G0-00 |
| SC-G0-02 | Local/world sketch frame và units đúng từ input tới wire/export | F02,F04 | SC-G0-01; verify XY/XZ/YZ/oblique/offset |
| SC-G0-03 | Raw/display scan tách đúng và query không phụ thuộc LOD | F03 | SC-G0-01; giữ source IDs/revision |
| SC-G0-04 | Body ownership/final result, base→cut không lẫn base trung gian | F05 | SC-G0-01; fixture volume/body count |
| SC-G0-05 | Dependencies/error/stale/reference identity foundation | F06,F08 | SC-G0-02–04 và contract source/geometry IDs |
| SC-G0-06 | Native schema cho sketch/feature/frames/dependencies và round-trip tối thiểu | F07 | SC-G0-05; chốt schema trong slice spec |
| SC-G0-07 | Workspace ownership/active part với scan reference và tube adapter boundary | F01 | SC-G0-05–06; không xây full general mate solver |
| SC-G0-08 | Command transactions/undo/redo nhất quán model | F09 | Ownership/schema contracts cần thiết đã rõ |
| SC-G0-09 | Feature input→preview→commit/cancel lifecycle có selected body/profile | F10 | SC-G0-07–08 |
| SC-G0-10 | CAD selected-body STEP/STL export/re-import đúng units/final shapes | F11 | SC-G0-02/04/06/09 |
| SC-G0-11 | Tổng kiểm G0, regression legacy và handoff sang G1 | F01-F12,Q01-Q02 | Tất cả acceptance G0 cần thiết |

Đây là decomposition ban đầu, có thể tách nhỏ hoặc đổi thứ tự khi source/dependency thực tế yêu cầu. Ghi lý do/affected IDs khi thay đổi; không coi thứ tự bảng là kiến trúc đã được user phê duyệt.

## 3. Deliverable planning đầu tiên

**SC-PLAN-001:** đã chuẩn bị và tự review master SPEC 0.2 cùng slice spec/plan SC-G0-00. Planning completion không là runtime evidence. Approval/progress/revision hiện tại xem UPGRADE_STATUS/DECISIONS, không duy trì bảng execution progress ở roadmap.

Chọn SC-G0-00 trước SC-G0-01/02: native tools đã locate, nhưng stack VTK Qt chưa đủ và cache cũ trỏ checkout khác. DEC-SC-009 xác nhận planning SDK riêng; DEC-SC-010 tách tên P1 umbrella trước đây thành P1 SDK/probe và P2 CMake/deployment. Baseline rerun sau P2; không mở rộng source-preserving baseline thành refactor âm thầm.

Deliverable của một slice spec/plan phải nêu:

- User outcome và thao tác nhìn thấy được; requirement/checklist IDs.
- Source hiện trạng, regression cần giữ, boundaries và việc không làm trong lát.
- Geometry/data/interface decisions đã đủ để implement; đơn vị/frame/tolerance/error rules rõ.
- Files dự kiến sửa và dependency; lựa chọn thông thường được quyết định trong phạm vi task, không cần hỏi lại permission từng file.
- Steps nhỏ có kiểm chứng, exact command sau khi đã xác minh môi trường, expected output và negative cases quan trọng.
- Manual check khi UI cần, log/evidence location, native-save/export behavior nếu bị ảnh hưởng.
- Plan revision, actual approval reference, current progress, failures/discoveries, next action và outcomes.

Chưa tạo hàng loạt spec rỗng cho G1–Future. Khi đến gate nào, làm rõ gate/lát đó từ research/source và các contract đã chốt; tránh 100 bản spec dở dang dễ lệch nhau.

## 4. Chống drift khi làm nhiều session

- Một active task trong upgrade; có thể thêm task phát sinh nhưng phải ghi reason/coverage, không bỏ task cũ âm thầm.
- Plan mô tả cách làm, status mô tả hiện tại, work log ghi lịch sử/evidence. Không duy trì ba bảng tiến độ độc lập.
- Nếu một requirement có nhiều lát, giữ trạng thái partially implemented cho tới khi acceptance trọn vẹn được verify.
- Chỉ đổi gate sau khi ghi kết quả hoặc điều chỉnh scope/dependency có lý do rõ. Failure thật không được che bằng nới tolerance hay sửa expected để pass.
- Nếu user duyệt scope/plan rồi, tiếp tục công việc thông thường trong phạm vi đó; approval tồn tại qua session và phải được ghi nhận, không hỏi lại từ đầu.
