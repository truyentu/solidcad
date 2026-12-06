# Golden YBC

Thư mục này chứa YBC golden đã được user xác nhận, mỗi fixture một file `<fixture-name>.json` (tên theo `name` trong `../manifest.json`).

- Hiện chưa có golden nào, nên mọi fixture có trạng thái `not-comparable`.
- Golden phải do user cung cấp, hoặc tạo từ readstep trong harness có output directory tách biệt. Không chạy readstep CLI vào `%AppData%/G60BMT`.
- Không tự cập nhật golden khi test mismatch. Cập nhật là thao tác thủ công, cần user duyệt.
- Định dạng giống JSON xuất bởi `YbcCompatibilityExporter` (`tubes[0].YBC` và `Lsum`). Các field như hash, timestamp, path không tham gia so sánh.
