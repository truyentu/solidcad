# Spec 05 — UI và viewer

Ngày: 2026-09-25
Trạng thái: Draft để user review.

## 1. Luồng người dùng

```text
File → Import Bent STEP
    ↓
Hiển thị source bent pipe
    ↓
Phân tích geometry + centerline + YBC
    ↓
Hiển thị diagnostic/datum
    ↓
Convert to Straight Surface
    ↓
Hiển thị bent + straight cùng viewer
    ↓
User kiểm tra
    ├── Export straight OD STEP
    ├── Export YBC
    └── Export report
```

Convert không được bắt buộc user mở SolidWorks để kiểm tra.

## 2. Import

MVP cần action riêng, không dùng nhầm `Import STL` hoặc SolidWorks payload action.

Sau import:

- giữ `TopoDS_Shape sourceShape` trong session;
- hiển thị source shape;
- hiển thị centerline overlay nếu nhận diện thành công;
- hiển thị bend plane markers;
- hiển thị đầu A/B và direction arrow;
- show trạng thái YBC baseline.

Nếu import thành công nhưng centerline chưa nhận diện, vẫn có thể hiển thị source để người dùng xem, nhưng không cho export YBC/straight complete.

## 3. Preview bent/straight

Viewer đã có actor nền tảng:

- `setPreviewSourceShape()`;
- `setPreviewStraightShape()`.

Luồng STEP-only mới cần trả shape trong memory để gọi các actor này trực tiếp, không bắt buộc write STEP rồi import lại.

Có thể dùng output reload làm fallback debug, nhưng không dùng làm kiến trúc chính.

Straight preview đặt cạnh source bằng `PreviewTransform` tính từ bounds và khoảng hở hiển thị, không hardcode dịch 250 mm. Transform này áp dụng đồng bộ cho shape, biên, bend markers và datum của hình thẳng, không làm thay đổi tọa độ export. Fit camera sau khi có cả hai shape, giữ toggle source/straight riêng. Source dùng màu xám; straight dùng màu xanh, boundary được vẽ rõ.

## 4. Overlay cần có

MVP overlay:

- centerline A→B;
- bend index và plane marker;
- datum angular-zero line;
- bend plane normal/arrow;
- vùng `sStart/sEnd` của từng bend;
- feature ID cho notch/cut;
- màu khác nhau cho source feature và mapped feature.

Overlay là visualization, không được ghi ngược vào STEP shape.

## 5. Correspondence inspection

Khi user click feature trên source hoặc straight:

- highlight feature tương ứng ở view còn lại;
- show `id`, kind, source face/edge, s range, theta range, status;
- show warning nếu feature partial/unsupported.

MVP bắt buộc có **danh sách feature**, chọn một dòng sẽ highlight các boundary tương ứng ở cả hai shape, kể cả quan hệ split/merge. Click trực tiếp trên actor là phần mở rộng nếu picking đã sẵn; không phải điều kiện chặn MVP. Preview actors hiện không pickable, nên không giả định face picking đã hoạt động. Bảng hiển thị `s`, clocking và các bend kề; số liệu không thay đổi do offset viewer.

## 6. Điều khiển datum

Trước Convert cho phép:

- chọn đầu A/B hoặc Reverse direction;
- xem angular datum source;
- xem convention YBC;
- xem compensation state (MVP = none);
- xem tolerance profile.

Thay đổi A/B phải invalidate result preview cũ và bắt Convert lại. Không giữ straight result cũ với datum mới.

## 7. Status/error UX

Các trạng thái:

- `Imported`
- `Analyzing`
- `NeedsDatumConfirmation`: reference hợp lệ nhưng user chưa xác nhận đầu A; preview phân tích được phép.
- `ReadyToConvert`: reference/datum đã xác nhận.
- `Converting`
- `ConvertedComplete`: đủ biên, valid và analytic.
- `ConvertedWithWarnings`: complete nhưng có cảnh báo không mất hình học, ví dụ nominal-only tại bend.
- `Incomplete`: reference hợp lệ nhưng còn biên chưa map/build được; laser export bị khóa.
- `Ambiguous`: có nhiều lời giải reference/topology; export liên quan bị khóa.
- `Unsupported`
- `Failed`
- `Cancelled`

Các trạng thái UI ánh xạ tới kết quả hình học ở Spec 04; `ConvertedWithWarnings` không dùng cho omitted hole. Report luôn xuất được; YBC riêng chỉ mở khi reference đủ điều kiện.

Dialog phải show:

- source path;
- selected tube/OD;
- bend count và segment count;
- feature count mapped/partial/unsupported;
- cam-safe/analytic;
- YBC rows;
- compensation applied hay chưa;
- report path nếu đã export.

## 8. Session lifecycle

Khi import file mới:

- clear source/straight preview cũ;
- clear overlays và feature correspondence;
- clear stale report/result;
- không xóa file output cũ trong debug_output;
- không overwrite input.

Khi conversion fail:

- giữ source preview để user xem lỗi;
- không hiển thị straight shape cũ;
- report lỗi và checkpoint đầu tiên.

## 9. Threading

Analysis/Convert chạy qua một job service nền, một job hình học mỗi session; UI thread chỉ nhận DTO/result và cập nhật VTK. Không dùng `processEvents()` để giả lập responsiveness giữa các thao tác OCCT.

- Snapshot nguồn, datum và tolerance theo `sessionRevision` tại lúc chạy.
- Không share OCCT shape mutable đang được mesh/repair với viewer; dùng ownership/copy theo Spec 02.
- Cancel ở ranh giới stage, không cưỡng bức hủy giữa kernel operation. OCCT đang chạy có thể phải hoàn tất stage mới trả Cancelled.
- Import mới, Reverse hoặc đổi tolerance tăng revision và invalidate kết quả cũ. Kết quả job có revision cũ bị bỏ qua, không thay actor mới.
- Các cấu hình OCCT/global translator và adapter legacy không giả định thread-safe; serialize các thao tác liên quan. Không thêm nhiều worker song song cho MVP.
- Progress theo các stage read/reference/boundary/map/build/verify; không đưa phần trăm giả trong kernel call chưa có progress.

## 10. Acceptance UI

- Import source STEP và nhìn thấy bent tube trong TubeCAD.
- Nhìn thấy centerline/bend planes/datum nếu analysis thành công.
- Nhấn Convert và thấy straight OD surface cùng lúc với source.
- Toggle source/straight không làm mất shape hoặc đổi tọa độ output.
- Click/chọn feature hoặc danh sách feature cho biết correspondence.
- Export chỉ hoạt động khi result status cho phép.
- SolidWorks không cần cài/chạy cho production path.
