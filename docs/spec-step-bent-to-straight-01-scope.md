# Spec 01 — Phạm vi và tiêu chí nghiệm thu

Ngày: 2026-09-25
Trạng thái: Draft để user review.

## 1. Mục tiêu người dùng

Người dùng mở một file STEP chứa một ống tròn đã uốn. File có thể có:

- nhiều đoạn thẳng và nhiều bend;
- bend plane khác nhau trong không gian;
- notch/cope ở hai đầu, do ống đối tác giao với ống hiện tại;
- lỗ, slot hoặc cut-extrude trên thân.

TubeCAD phải tạo một mô hình tham chiếu duy nhất cho toàn bộ ống, sau đó tách thành hai output:

1. Dữ liệu uốn YBC.
2. Mặt ngoài ống thẳng đã giữ biên dạng notch/cut cho máy laser.

## 2. Phạm vi MVP

### Hỗ trợ

- Một parent tube tròn liên tục trong một lần conversion.
- OD không đổi trên toàn tube.
- Centerline mở, không phân nhánh, gồm line + planar circular bend được chứng minh từ các mặt cylinder/torus; các bend có thể khác bán kính và khác mặt phẳng.
- Notch/cope hai đầu, closed side hole, open slot nối ra đầu và through-slot có topology xác định được. Các biên qua seam hoặc junction nằm trong mục tiêu kiểm thử của MVP, không được lờ đi để báo thành công.
- STEP có một tube solid hợp lệ, hoặc một OD shell đủ để xác định duy nhất đường tâm và các biên. Không tự chọn body lớn nhất trong assembly. Sheet hở không đủ dữ liệu phải báo unsupported.
- **Shell input không xác định được chiều sâu cut.** Spec 04 §6 yêu cầu dùng topology trong source solid để phân biệt cut xuyên với pocket không xuyên. Trên OD shell không có bằng chứng chiều sâu: một vòng kín trên shell có thể là footprint của lỗ xuyên hoặc của pocket. Do đó với shell input, mọi closed loop phải được ghi `cutDepth=undetermined`; nếu không xác lập được chiều sâu bằng nguồn khác thì trả `UnsupportedManufacturingFeature` và chặn laser export cho feature đó. Solid input là đường mặc định cho MVP; shell chỉ dùng được trọn vẹn khi part không có closed loop cần phán đoán chiều sâu.
- Chuẩn hóa units sang mm và áp placement đúng một lần; CAD gốc không giới hạn ở SolidWorks.
- SurfaceOfRevolution/Extrusion tương đương line/arc chỉ được bật khi adapter và fixture chứng minh tương đương. Fitting BSpline/freeform tự động không thuộc MVP.
- Bend 180°/cung lớn, tube tự giao và branch topology không được suy luận bằng riêng hai endpoint; chỉ được nhận khi xác định signed sweep duy nhất và vượt cổng kiểm thử baseline. Không đạt thì báo unsupported/ambiguous, không thay đổi công thức YBC âm thầm.

### Chưa nằm trong MVP

- Dựng mặt trong hoặc solid có wall thickness cho output laser.
- Tự dự đoán springback, neutral-axis shift, wall thinning hoặc ovalization từ STEP đơn lẻ.
- Freeform bending không biểu diễn được bằng chuỗi line + circular arc.
- Assembly nhiều parent tube trong một lần convert.
- Postprocessor riêng cho từng model máy uốn/laser.

## 3. Định nghĩa đúng/sai

Kết quả đúng phải thỏa đồng thời:

- centerline output phản ánh toàn bộ parent tube, không bị cắt thành chain con do một feature notch;
- YBC giữ đúng convention baseline `readstep`;
- mọi đoạn biên OD thực trong STEP được phân loại và truy vết. Logical feature có thể split qua nhiều panel hoặc merge với cut giao nhau; correspondence là một-nhiều/nhiều-một, không buộc số wire output bằng số wire input;
- biên output nằm đúng vị trí dọc `s` và đúng clocking `theta` so với chuỗi bend plane;
- output là mặt ngoài analytic trimmed surface hợp lệ cho downstream laser CAM;
- preview bent và straight có thể hiển thị cùng reference datum;
- không được đặt `conversionComplete` hoặc `laserExportEligible` nếu một biên bị bỏ qua. Giá trị `legacyBuilderCamSafe` chỉ là diagnostic tương thích của builder cũ, không chứng minh completeness.

## 4. Acceptance geometry

Khi đưa output straight qua một reference reconstruction nominal dùng cùng centerline/YBC và mapping ngược:

- không mất biên hoặc vùng cut thực. Sau split/merge, kiểm tra coverage trên source edge intervals và vùng vật liệu bị loại, không dựa riêng vào số feature;
- mỗi điểm/đoạn biên output có correspondence tới biên input;
- sai số hình học được báo theo tolerance cấu hình;
- rigid transform toàn bộ input không làm thay đổi các tọa độ tương đối trong tube reference frame;
- đổi đầu A/B phải đảo nhất quán chain, Y sequence, C convention và feature coordinates.

Round-trip là một kiểm tra, không phải bằng chứng duy nhất: phải có expected values độc lập cho các fixture chính.

## 5. Mức chính xác

MVP cam kết **nominal CAD conversion**. Không cam kết part sau laser + uốn thực đạt dung sai vật liệu nếu chưa có calibration máy.

Báo cáo phải tách:

- `nominalGeometry`: hình học tính từ STEP;
- `machineCompensation`: chưa áp dụng hoặc áp dụng từ bảng calibration;
- `verificationStatus`: complete, incomplete, unsupported hoặc ambiguous.

## 6. Input lỗi

Conversion phải dừng với diagnostic có cấu trúc khi:

- không chọn được OD duy nhất;
- centerline chain không nối hoặc có nhiều chain ứng viên;
- không xác định được đầu A/B;
- bend primitive thiếu geometry cần thiết;
- biên cut không map được;
- output analytic surface invalid;
- bất kỳ biên cần thiết nào chưa được phân loại hoặc bị bỏ qua. MVP không có nút bỏ qua lỗi để mở khóa export laser hoàn chỉnh.

Không dùng một chain một phần để xuất YBC như thể là toàn bộ ống.

## 7. Ngoài phạm vi SolidWorks

SolidWorks add-in/payload giữ vai trò fixture/debug oracle. Production path không được yêu cầu:

- `tube_metadata.json`;
- `AutoNotch_*`;
- `explicitCutExtrudes`;
- SolidWorks feature history.

## 8. Nguồn code hiện tại

- STEP import prototype: `src/core/import/step/StepBRepImporter.*`.
- STEP analyzer prototype: `src/core/import/step/StepTubeBRepAnalyzer.*`.
- Current orchestrator: `src/core/import/step/StepOnlyTubeUnfolder.*`.
- OD builder: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.*`.
- Existing reports/types: `src/core/export/StraightExportTypes.h`.
- Existing preview actors: `src/viewer/VTKViewerWidget.*`.
