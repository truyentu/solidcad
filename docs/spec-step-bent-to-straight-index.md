# Spec index — STEP bent tube → straight OD + YBC

Ngày: 2026-09-25
Trạng thái: Bản thiết kế chính thức để người dùng review — CHƯA ĐƯỢC DUYỆT; chưa implementation.

Bộ 7 file này thay thế các đề xuất trong [bản nháp cải tiến trước](spec-bent-to-straight-improvements.md) khi có mâu thuẫn. Không gộp các claim cũ như UV sai số bằng 0, feature s luôn tăng hoặc `camSafe` tự chứng minh đủ notch vào implementation.

## Mục tiêu
TubeCAD import STEP ống tròn đã uốn, có notch/cope hai đầu và cut trên thân; xuất:

- YBC tương thích baseline `readstep` đã được user kiểm chứng.
- Mặt ngoài ống thẳng dạng analytic trimmed surface cho laser.
- Preview bent + straight trực tiếp trong TubeCAD.

Laser chỉ cần OD surface, không dựng ID/solid trong MVP.

## Các phần spec

1. [Phạm vi và acceptance](spec-step-bent-to-straight-01-scope.md)
2. [Kiến trúc và tích hợp readstep](spec-step-bent-to-straight-02-architecture.md)
3. [Datum, frame và mapping](spec-step-bent-to-straight-03-datum-mapping.md)
4. [OD surface, validation và export](spec-step-bent-to-straight-04-output-validation.md)
5. [UI và viewer](spec-step-bent-to-straight-05-ui-viewer.md)
6. [Test plan và implementation milestones](spec-step-bent-to-straight-06-tests-milestones.md)

## Nguồn tham khảo

- YBC reference: `C:/Users/brand/source/repos/readstep/readstep/readstep.cpp`
- Readstep analysis notes: [research-readstep-reuse-for-step-unroll.md](research-readstep-reuse-for-step-unroll.md)
- Existing TubeCAD code: `src/core/import/step`, `src/core/export`, `src/viewer`, `src/app/MainWindow.cpp`

## Quy tắc đọc

- `readstep` chỉ là nguồn tham khảo cho STEP → centerline → YBC; không yêu cầu nó xử lý notch.
- Không dùng bảng YBC đã làm tròn để định vị biên laser.
- Tất cả feature laser phải truy về biên OD trong STEP gốc và dùng cùng reference model/datum với centerline.
- Nếu không nhận diện hoặc không chuyển được đầy đủ một feature, không báo conversion hoàn chỉnh.
- Compensation springback/elongation thực tế không tự suy ra từ STEP đơn lẻ; MVP báo nominal geometry và để calibration là phase sau.

## Các quyết định chính để duyệt

| Nội dung | Thiết kế đề xuất |
|---|---|
| Input | Một parent tube tròn line/arc, không phụ thuộc CAD xuất STEP; không nhận mọi STEP vô điều kiện |
| YBC | Giữ baseline console readstep, JSON tương thích; không tự thay bằng thuật toán GUI/LRA khác |
| Laser | Chỉ OD analytic surface có đủ biên; `laserExportEligible` khác `legacyBuilderCamSafe` |
| Datum | Đầu A đề xuất theo reference, user xác nhận; theta=0 theo extrados bend đầu; lưu riêng offset origin laser nếu có |
| UI | Source + straight trong bộ nhớ; danh sách feature highlight hai bên; export tách khỏi Convert |
| Precision | Profile nominal ở Spec 04; không claim đã bù gia công |
| Review gate | Duyệt bộ spec trước, sau đó mới viết implementation plan; không commit/code trong lượt này |

## Bằng chứng của lượt viết spec

Source được khảo sát trực tiếp và fingerprint baseline được ghi ở Spec 02. Người dùng xác nhận readstep đã được test YBC; assistant chưa chạy lại executable. Workflow review độc lập bị lỗi dịch vụ 429/503, không có kết quả review agent. Đã tự rà soát thiết kế; kiểm tra liên kết/cấu trúc tài liệu không thay thế build, test C++ hay visual verification của tính năng.
