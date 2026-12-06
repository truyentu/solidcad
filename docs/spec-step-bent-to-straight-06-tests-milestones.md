# Spec 06 — Test plan và implementation milestones

Ngày: 2026-09-25
Trạng thái: Draft để user review.

## 1. Nguyên tắc baseline

User đã xác nhận thuật toán `readstep` xuất YBC đã được test. Trong implementation, phải tạo baseline comparison từ cùng input/fixture và giữ rõ:

- `referenceYbc`: output readstep đã được user xác nhận;
- `tubecadYbc`: output adapter trong TubeCAD;
- `comparisonStatus`: match, mismatch, not-comparable.

Assistant chưa chạy readstep trong lượt thiết kế này. Không ghi claim rằng baseline đã được chạy lại. Source hash khóa ở Spec 02.

Golden test dùng cùng đầu A, cùng endpoint reference và cùng input. So sánh số hàng, thứ tự, Y/B/C/Larc/Radius theo **giá trị đã serialize và độ chính xác baseline**, không cho phép một angular tolerance lớn che đổi dấu C. Hash/timestamp/path không tham gia so bảng. Không tự cập nhật expected khi mismatch.

Giữ nguyên ±180°, shift C và rounding của reference trong adapter compatibility. Nếu fixture mới lộ mâu thuẫn geometry, report và tách thay đổi để user duyệt; không coi phản biện source là quyền sửa thuật toán đã được user test. Các test invariance mới có thể phát hiện trường hợp ngoài baseline; khi đó paired export bị khóa cho trường hợp đó thay vì đưa ra hai geometry khác nhau.

Golden output phải được user cung cấp sẵn hoặc tạo từ reference trong harness có output directory tách biệt. Không chạy CLI trực tiếp vào AppData/G60BMT; không giả định đặt working directory khác sẽ chuyển được đường output cố định.

## 2. Test centerline/YBC

### T1 — Một bend

Input line + torus + line. Verify:

- segment count;
- bend count = 1;
- CLR, B, Larc;
- Y trước bend và line cuối;
- C theo baseline readstep.

### T2 — Nhiều bend đồng phẳng

Verify C theo readstep convention và không đổi khi input rigid-transform.

### T3 — Nhiều bend không đồng phẳng

Verify từng bend plane, C giữa các bend và chuỗi A→B. So với known-good readstep output.

### T4 — Cope hai đầu

Centerline vẫn đủ tới hai endpoint tham chiếu dù outer circular boundary bị notch.

### T5 — Miter/ellipse end

Không dùng ellipse boundary như centerline endpoint trực tiếp; verify virtual reference được dùng đúng.

### T6 — Ambiguous/disconnected

Thiếu segment, nhiều path hoặc tangent discontinuity → fail rõ, không trả chain con.

## 3. Test mapping biên

### T7 — Một notch đầu lệch angular datum

Notch có orientation known-value so với first bend plane. Verify theta input/output.

### T8 — Notch hai đầu

Cả start/end cope đều xuất hiện trong straight OD surface; không phân loại thành side hole sai.

### T9 — Closed side cut trên line

Biên giữ đúng s/theta và hình dạng OD.

### T10 — Cut giữa hai bend plane

Feature ở giữa bend 1/2 giữ quan hệ với cả hai plane; verify global theta và local frame.

### T11 — Cut qua junction line/arc

Feature không bị split mất hoặc nối tắt. Nếu unsupported, status phải incomplete.

### T12 — Seam crossing

Feature crossing cylindrical periodic seam được unwrap, không tạo đường nối sai.

### T13 — Overlapping cuts

Các vùng giao nhau được group/union theo policy; source→output correspondence vẫn có.

## 4. Test output

### T14 — OD-only analytic

Output không cần ID/solid nhưng phải có analytic cylindrical surface, valid B-Rep và đúng radius/length.

### T15 — Feature completeness

Mỗi source logical feature có trạng thái mapped/partial/unsupported/ambiguous; source edge interval ledger không mất biên. Split/merge có thể đổi số output wires, phải kiểm tra correspondence nhiều-một/một-nhiều và miền vật liệu. Nếu có feature omitted thì `laserExportEligible=false` dù legacy builder báo camSafe.

### T16 — Preview memory path

Convert trả shape trong memory; viewer source/straight actors cùng hiển thị. Export file là bước riêng.

### T17 — Reverse datum A/B

Đảo A/B → chain/Y/C/features đổi nhất quán; không giữ stale straight preview.

### T18 — Contour có s tăng rồi giảm

Closed hole, polygon góc gấp và cope full-wrap không bị sort theo s, không bị đóng bằng chord qua seam. Coverage curve được kiểm tra, không ép point count input bằng output.

### T19 — Units, placements và split faces

Cùng part ở mm/inch, rotated/translated, face orientation đảo và cylindrical support chia nhiều patches → reference/material geometry tương đương trong budget, không double-count bend hoặc nhầm ID thành OD.

### T20 — Missing pcurve và gần hai nhánh ống

Không map sang global-nearest segment sai. Missing/invalid pcurve phải được phục hồi có residual hoặc báo incomplete; không giảm feature count âm thầm.

### T21 — Output bị omit và đảo miền vật liệu

Ép một hole invalid hoặc self-intersection → legacy builder có thể trả shape, nhưng `laserExportEligible=false`. Verify retained region/hole/island và source interval ledger, không chỉ B-Rep validity.

### T22 — Serialization, session và cancellation

STEP export→re-import giữ radius và toàn bộ biên trong budget. Import B trong lúc job A đang chạy, Reverse và Cancel không để kết quả stale vào viewer. Không có ghi file/AppData khi chỉ nhấn Convert.

### T23 — Trường hợp không hỗ trợ

Assembly/fused branch không chọn được một parent tube, freeform chưa validate, blind pocket, datum mismatch, input tolerance quá lớn → status rõ và khóa export thích hợp. U-bend/cung lớn cần signed-sweep fixture; không nhận chỉ vì lấy được hai endpoint.

## 5. Independent acceptance

Round-trip nominal có thể dùng để phát hiện sign/order/transform lỗi, nhưng cần thêm expected-value checks:

- known centerline endpoints;
- known bend CLR/B/C;
- known notch s/theta;
- known feature count;
- known analytic surface count.

Không dùng việc output tự import được làm bằng chứng đủ.

## 6. Fixture strategy

Tái sử dụng readstep fixtures sau khi xác nhận bằng TubeCAD importer:

- `Documentation/test_3d.STEP`;
- `Documentation/t3.STEP`;
- `Documentation/t4.STEP`;
- `Documentation/t6.STEP`;
- `Documentation/test_lo_and_fitting.STEP`;
- real bent payload STEP trong `stl_CAD/debug_output` làm debug oracle, không coi metadata SolidWorks là production input.

Bước fixture đầu tiên phải kiểm tra bộ có sẵn trước khi yêu cầu user tạo file mới. Các file trên mới được kiểm kê entity, chưa xác nhận từng ca đã đủ hai cope và side cut.

Trong implementation, bản sao fixture được quản lý dưới `tests/fixtures/step-unroll/` (không move/xóa nguồn), manifest ghi source/hash, expected geometry/YBC và datum. Test không phụ thuộc ổ C của máy tác giả hoặc sự tồn tại tùy chọn của debug_output. Fixture bắt buộc bị thiếu phải fail setup, không skip rồi báo pass.

Nếu bộ thực chưa đủ tổ hợp, tạo synthetic 3-bend không đồng phẳng với OD/CLR, góc từng bend và cutter primitives biết trước; hai đầu cope từ hai tube cutters đặt lệch góc khác nhau và side cut giữa hai bend. Expected geometry được dựng độc lập từ tham số thiết kế, không lấy lại từ hàm mapper cần test. Fixture này không thay thế golden YBC thực đã kiểm chứng.

Bộ đủ cần có nhiều bend khác mặt phẳng, notch hai đầu, cut giữa bend, expected YBC và expected correspondence; không suy ra tất cả từ tên file.

## 7. Milestone

### M0 — Contract/spec

- duyệt 6 file spec;
- chốt fixture, tolerance và YBC baseline;
- chưa đổi code.

### M1 — Reference model + YBC adapter

- port/integrate centerline recognition chọn lọc từ readstep;
- tạo ordered segments/bends/datum;
- tạo YBC adapter giữ baseline;
- thêm diagnostics;
- chưa dựng notch output production.

### M2 — OD boundary extraction

- nhận diện main OD faces;
- group source boundary edges/wires;
- phân loại start/end/side/open;
- giữ provenance.

### M3 — Straight OD surface

- map source boundary → material points;
- build analytic straight surface;
- completeness/validity checks;
- export STEP/report.

### M4 — Viewer workflow

- import source;
- overlays;
- in-memory straight preview;
- feature correspondence;
- export buttons.

### M5 — Validation và calibration hook

- test matrix;
- compare readstep baseline;
- round-trip nominal;
- thêm data model `s_geom/s_mat` nhưng chưa claim compensation nếu chưa có measured table.

## 8. Definition of done cho MVP

Chỉ claim MVP hoàn thành khi:

- M1–M5 được verify bằng fixture synthetic và thực; validation không phải phase có thể bỏ qua;
- YBC đối chiếu với baseline readstep đã xác nhận;
- hai notch đầu và cut trong phạm vi MVP đều có status mapped;
- straight output là OD analytic surface valid;
- viewer hiển thị source/straight và datum;
- report không có feature bắt buộc bị omit;
- tests chạy trong Release configuration và kết quả được ghi vào status.

## 9. Không làm trong implementation nếu chưa có phê duyệt thêm

- không sửa readstep project;
- không gọi executable readstep làm runtime dependency;
- không đưa SolidWorks metadata vào production contract;
- không tự thêm machine postprocessor;
- không tự thêm springback model/FEM;
- không claim hardware-ready chỉ từ STEP geometry.

## 10. Quyết định đưa ra để user review

Không yêu cầu user chọn lại những thứ đã chốt. Bản thiết kế này đề xuất mặc định cụ thể:

1. **YBC:** JSON tương thích console readstep; CSV legacy không nằm trong adapter mới.
2. **Đầu A:** theo pipeline reference lần import đó, hiển thị và user xác nhận trước export. Reverse tính lại toàn bộ và phải có reference test cho chiều mới.
3. **Dung sai:** profile nominal tại Spec 04; tách khỏi dung sai gia công thực tế.
4. **Fixture:** kiểm tra bộ Documentation có sẵn; bổ sung synthetic known-geometry thay vì yêu cầu user tự tính notch. Golden YBC của đúng fixture/version được khóa trước khi claim compatibility.
5. **Thông tin máy:** không chặn plan import/preview, nhưng postprocessor, clamp offset và acceptance gia công cần được duyệt riêng.

Các mặc định chỉ có hiệu lực thiết kế sau khi user duyệt bộ spec. Thiếu golden output vẫn có thể xây adapter/harness, nhưng trạng thái compatibility phải `not-comparable`, không báo đã khớp reference.

## 11. Build/test dự kiến và giới hạn bằng chứng

Môi trường hiện có: C++17, OCCT 7.9, Qt6, VTK; ưu tiên Release theo checkpoint dự án. Đây là lệnh dự kiến, **chưa chạy trong lượt viết spec**:

```text
cmake --build build --config Release --target TubeCAD test_step_only_tube_unfolder test_straight_notched_export
ctest --test-dir build -C Release --output-on-failure -R "StepOnlyTubeUnfolderTest|StraightNotchedExportTest"
```

Trước khi chạy, tách optional smoke đang ghi debug_output cố định sang thư mục kiểm thử mới; không overwrite báo cáo người dùng. Đăng ký và gọi thực sự tất cả test mới; source có hàm test nhưng main/CTest không gọi không tính là coverage. Các test frame/projection cũ cần được rà invocation khi tích hợp. Build/test chỉ chạy sau approval implementation, không clean build hoặc xóa artifact nếu chưa được phép.

Milestones ở mục 7 mô tả thứ tự chức năng, **không thay thế implementation plan**. User duyệt spec xong mới lập plan file-level/TDD và chọn phương thức triển khai.
