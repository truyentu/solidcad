# Mini CAD upgrade — resume và checkpoint runbook

Revision 0.1 — 2026-11-08. Dùng cùng [UPGRADE_STATUS.md](UPGRADE_STATUS.md), [SPEC.md](SPEC.md), [ROADMAP.md](ROADMAP.md), [DECISIONS.md](DECISIONS.md), [WORK_LOG.md](WORK_LOG.md).

## 1. Vì sao tách các file này?

AGENTS là chỉ dẫn vào repo; những file status/spec/plan không tự trở thành context chỉ vì có trên disk. Hướng dẫn OpenAI mô tả AGENTS được đọc khi Codex xây instruction chain; file hướng dẫn nên ngắn và dẫn tới context chuyên biệt. Cách bố trí này là quy ước của project, không là tính năng tự đồng bộ hoặc bảo đảm agent không bao giờ bỏ sót. Nguồn: [OpenAI — AGENTS.md](https://learn.chatgpt.com/docs/agent-configuration/agents-md).

Tài liệu OpenAI về công việc dài nhấn mạnh spec/outcomes, milestone plan, runbook, verification và status/audit log. Ở repo này, tên file và quy tắc đã được điều chỉnh theo docs hiện có; không cần plugin, global config hoặc đọc lại toàn bộ research mỗi lần. Nguồn: [OpenAI — Long-horizon tasks](https://developers.openai.com/blog/run-long-horizon-tasks-with-codex).

## 2. Đầu session hoặc sau compaction

1. Xác định cwd/workspace thực và current user request. AGENTS/root guidance chỉ dẫn đọc top routing của PROJECT_STATUS và UPGRADE_STATUS.
2. Từ status, nêu đúng mục tiêu, active task, spec/approval state và bước kế tiếp. Không mặc định chat trước còn đầy đủ.
3. Đọc relevant SPEC contracts/requirement IDs, ROADMAP active slice, decisions liên quan và execution plan nếu đã có. Đọc phần log mới nhất cần thiết, không load toàn bộ lịch sử.
4. Kiểm source/diff và evidence được dẫn: log cũ có thể không còn ứng với working tree; không restore source để ép khớp status.
5. Tiếp tục trong user authorization đang có. Nếu chỉ planning thì hoàn thiện tài liệu; nếu implementation đã được duyệt thì làm/verify, không hỏi lại các bước thông thường đã được phép.
6. Nếu có mismatch, ghi actual observation và next action. Status là bản tóm tắt, không được thắng source/fresh command output về sự thật runtime.

## 3. Trong một task

- Gắn task ID với requirement/checklist IDs và acceptance; giữ scope đủ nhỏ để outcome kiểm được.
- Thực hiện kế hoạch có kiểm chứng. Thuật toán/API mới cần nguồn phù hợp phiên bản; debug unexpected behavior trước khi sửa theo phỏng đoán.
- Record discovery/decision quan trọng ngay khi biết, nhất là contract geometry, schema, units, references hoặc failure/repro.
- Chạy relevant verification sau thay đổi tương ứng; ghi cwd, command, configuration/toolchain, exit/result, source revision hoặc dirty snapshot và log path. Test source tồn tại không thay pass evidence.
- Không phải cập nhật mọi tài liệu sau mỗi edit: update status/log tại checkpoint có ý nghĩa, đổi task, trước handoff/end turn hoặc khi context sắp đầy; đổi spec/roadmap chỉ khi contract/sequence thực sự đổi.

## 4. Cuối lượt / handoff

UPGRADE_STATUS cần đủ các mục để session mới hiểu:

- Mục tiêu/phạm vi, active task ID và spec revision/approval.
- Đã làm gì, còn thiếu gì trong task; bước tiếp theo là hành động cụ thể, không chỉ “continue”.
- Changed files và vị trí diff/source cần xem. Ghi branch/commit/dirty state nếu kiểm được; không giả định git có sẵn.
- Verification thực: pass/fail/not-run; command/cwd/config/result và log. Tách docs check khỏi C++/GUI/real-scan verification.
- Current limitation, failed attempt/reason, inputs còn thiếu và decisions mới.
- Links tới active spec/plan, relevant decision và log entry. Giữ status ngắn; chuyển chi tiết cũ sang WORK_LOG.

WORK_LOG append entry với cùng task/revision/evidence; không ghi đè entry cũ. PROJECT_STATUS chỉ giữ routing + tóm tắt mức project, không tạo bảng upgrade progress thứ hai. Checklist chỉ đánh dấu nghiệm thu khi acceptance tương ứng đủ và dẫn được tới evidence.

## 5. State vocabulary

| Loại | State | Ý nghĩa |
|---|---|---|
| Spec/plan | DRAFT | Nội dung đang đề xuất, chưa có approval |
| Spec/plan | APPROVED | Có evidence user duyệt revision/scope hoặc instruction hiện tại đủ xác nhận |
| Task/gate | NOT_STARTED | Chưa thực hiện task/gate upgrade mới |
| Task/gate | IN_PROGRESS | Có công việc dở và next action rõ |
| Task/gate | IMPLEMENTED | Đã có change nhưng acceptance chưa đủ |
| Task/gate | VERIFIED | Acceptance trong scope được fresh verification và evidence phù hợp |
| Scope | DEFERRED | Chủ động để sau theo phạm vi đã ghi |
| Research | DOCUMENTED | Đã ghi findings; không phải runtime acceptance |

VERIFIED cho một task documentation chỉ xác nhận tài liệu của task đó; không lan sang CAD feature. Existing core/UI có thể tồn tại khi gate upgrade vẫn NOT_STARTED.

## 6. Nguồn thông tin và xử lý xung đột

- Current user instruction và authorization đã có quyết định scope được làm. Draft không tự là approval; cũng không yêu cầu hỏi lại nếu user đã duyệt.
- Approved SPEC/decisions giữ yêu cầu và rationale. ROADMAP/execution plan hướng dẫn thứ tự/cách làm, không tự thay acceptance.
- Source + fresh verification giữ sự thật implementation; status/log tóm tắt và dẫn evidence.
- Research/audit/checklist là nền tảng tham khảo có IDs, không phải chứng cứ runtime mới và không tự mở rộng scope.
- Thay contract cần decision + revision + affected IDs; thay routine implementation trong scope được phép là công việc thường, không thêm approval gate tùy tiện.

## 7. Coverage và checkpoint quality

Trước khi đóng một gate, đối chiếu tất cả IDs thuộc gate: có task owner, outcome/evidence, hoặc defer/unsupported reason đã ghi. Coverage không bị mất vì chuyển session hay tách task. Nhóm future vẫn được theo dõi nhưng không chặn W1/W2.

Khi kiểm bộ nhớ, tối thiểu kiểm: links tồn tại, IDs duy nhất, master traceability bao phủ 100 backlog IDs không trùng owner, active task/next action thống nhất, approval không bị nâng nhầm, docs/code verification được tách. Một lệnh lint tài liệu không chứng minh spec kỹ thuật đúng; phải review nội dung và source liên quan.

Không cần tạo lại toàn bộ spec mỗi session. Cập nhật phần thay đổi và ghi lý do. Không bảo đảm trạng thái mới nhất nếu session bị đóng đột ngột trước checkpoint; session sau phải đối chiếu source/diff/log và phục hồi status từ bằng chứng.

## 8. Prompt resume

> Tiếp tục mini CAD upgrade theo `docs/upgrades/mini-cad/UPGRADE_STATUS.md`. Đọc active spec/plan và decisions được dẫn, xác minh source/evidence liên quan, làm bước kế tiếp trong phạm vi đã duyệt, rồi cập nhật status/log.

Prompt này khởi động lại quy trình đọc trạng thái, không thay thế yêu cầu duyệt design khi chưa có và không phải lệnh tự động code toàn bộ backlog.
