# Manual test — STEP bent-to-straight (viewer)

Build: Release, OCCT 7.9. Chạy `build/bin/Release/TubeCAD.exe` với `C:/Users/brand/miniconda3/Library/bin` trong PATH.

## Task 19 — Import Bent STEP + overlay

Fixture: một STEP ống tròn đã uốn có ít nhất 1 bend (ví dụ file trong `tests/fixtures/step-unroll/` khi Task 23 đã có manifest).

- [ ] Menu `File` có `Import Bent STEP...` nằm riêng, không thay `Import STL...` và vẫn còn `Convert STEP-only Tube...`.
- [ ] Chọn fixture → bent tube hiện màu xám bán trong suốt, camera fit.
- [ ] Trong lúc phân tích, status bar hiện `Analyzing bent tube (<unit>)...`; UI vẫn xoay/zoom được (không block).
- [ ] Sau phân tích: centerline A→B màu vàng đi qua giữa ống, bám cung ở các bend.
- [ ] Mỗi bend có 2 ring cam tại `sStart`/`sEnd`, vuông góc với ống; mũi tên tím theo plane normal; nhãn `bend_k  B=..°  CLR=..`.
- [ ] Đường `theta=0` màu xanh lá nằm trên mặt OD từ đầu A tới đầu B, ở mặt extrados của bend đầu, đi vòng theo các bend không bị xoắn.
- [ ] Mũi tên xanh dương `feedDirection` và nhãn `A (datum)  theta=0: firstBendExtrados` đọc được tại đầu A.
- [ ] Status bar báo `OD R=.. mm, L=.. mm, N bend(s), datum A — confirm datum to convert.`
- [ ] Không có file nào được ghi ra cạnh input hay vào `debug_output/` (Convert/Import không ghi file).

## Task 19 — Analysis failure

- [ ] Import một STEP không phải ống tròn (ví dụ hộp) → source vẫn hiển thị, hộp thoại `Status: Unsupported` (hoặc `Ambiguous`), status bar ghi `export locked`, **không** có overlay centerline/bend/datum.
- [ ] Import file thứ hai trong khi file đầu còn đang phân tích → overlay chỉ thuộc file thứ hai (kết quả cũ bị bỏ vì revision stale).

## Task 20 — Straight preview in memory

- [ ] Khi datum A đang được hiển thị, chọn `File → Convert Bent STEP to Straight Preview` và xác nhận datum A.
- [ ] Khi convert, status bar hiện `Converting bent tube to straight preview...`; UI vẫn xoay/zoom được.
- [ ] Sau convert thành công, shape straight OD analytic màu xanh hiện cạnh source xám; không overlap, khoảng hở hiển thị khoảng 40 mm hoặc lớn hơn.
- [ ] Straight preview giữ nguyên sau khi fit camera; source và straight cùng nhìn thấy.
- [ ] Không có `straight.step`, JSON report hoặc thư mục mới được tạo ở cwd hay `debug_output/`; đây chỉ là preview trong bộ nhớ.
- [ ] Import một STEP khác trước khi conversion cũ hoàn thành → kết quả cũ không được thay actor của file mới.
