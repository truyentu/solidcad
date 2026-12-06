# INS-SW-08 / B01 — Edit Sketch Plane (Đổi Mặt Tham Chiếu Sketch), 3D CAD Section View & Mass Properties (Trọng Tâm COM)

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-edit-sketch-plane, v2-section-view-3d-cap, v3-mass-properties-com
- functions: F01, F02, F03, F04-EXCLUDED
- data: D01, D02, D03
- navigation: N01
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SW-08-B01: đồng ý

## Functions

### F01 — Lệnh Edit Sketch Plane trên menu chuột phải của Feature Tree & Timeline

- rule: ADOPT (R55/R56 sw_pkg4_changing_sketch_plane): Chuột phải lên bất kỳ Sketch nào -> chọn 'Edit Sketch Plane…' mở thẻ chọn Reference Plane mới hoặc click mặt phẳng khối 3D trên Viewport (có tùy chọn Flip Normal), giữ nguyên toàn bộ thực thể/ràng buộc 2D và tự động recompute() các feature 3D phụ thuộc (hỗ trợ Undo/Redo).
- source: R34 PDF3 (R55, R56)
- trigger: RMB trên Sketch trong Feature Tree hoặc Parametric Timeline -> Edit Sketch Plane…
- preconditions: Sketch đang không ở trong chế độ vẽ trực tiếp.
- data_effect: Cập nhật Sketch::setPlane(newPlane) qua QUndoCommand và chạy PartDocument::recompute().
- cancel_or_failure: Esc / Cancel giữ nguyên mặt phẳng cũ.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v1-edit-sketch-plane"]

### F02 — Công cụ 3D CAD Section View trên HUD & Tab 5 (Cắt Khối Solid + Khung Ống)

- rule: ADOPT (R57 HIDD_DVE_DYNAMIC_SECTION.htm): Bật/tắt mặt cắt hiển thị thời gian thực qua Front / Top / Right hoặc Reference Plane bất kỳ, điều chỉnh thanh trượt Offset Distance, góc nghiêng X/Y, Reverse Section Direction và bật/tắt cắt riêng Solid Bodies / Roll Cage Tubes / STL mà không làm bẩn lịch sử B-Rep.
- source: R33 PDF2 + R34 PDF4 (R57)
- trigger: Click chip 'Section 3D' trên HUD hoặc nút trên Tab 5. Inspect & Export.
- preconditions: Có ít nhất 1 Solid Body, Tube hoặc STL đang hiển thị.
- data_effect: Áp dụng vtkPlane clipping đồng bộ lên các actor 3D tương ứng + mặt phẳng dẫn hướng bán trong suốt.
- cancel_or_failure: Tắt nút Section 3D gỡ bỏ ngay toàn bộ mặt cắt đồ họa.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-section-view-3d-cap"]

### F03 — Bảng Mass Properties kèm Vật liệu Xưởng, Trọng tâm COM 3D & Copy Report

- rule: ADOPT + ADAPT (R58/R59 HIDD_MASSPROPERTY_TEXT_DLG.htm): Cho chọn vật liệu chế tạo (Steel 1020/SS400, Chromoly 4130, Stainless 304, Aluminum 6061-T6, Custom g/cm³), tính chính xác tổng Khối lượng (kg & g), Thể tích (cm³/mm³), Diện tích bề mặt (m²/mm²), Tọa độ Trọng tâm COM (X, Y, Z) và Mô-men quán tính chính trên toàn bộ Active Solid Bodies + Roll Cage Tubes, vẽ biểu tượng cầu COM + 3 trục chính trên 3D và hỗ trợ Copy to Clipboard.
- source: R33 PDF3 + R34 PDF3 (R58, R59)
- trigger: Click nút 'Mass Props' trên Tab 5 hoặc chip 'Mass' trên HUD.
- preconditions: Có ít nhất 1 Active Solid Body hoặc Tube Member.
- data_effect: Tính toán read-only bằng BRepGProp::VolumeProperties / SurfaceProperties (tự động loại trừ lưới STL tham chiếu).
- cancel_or_failure: Nếu chưa có khối 3D/ống nào, báo rõ 'No active 3D solid or tube bodies to evaluate'.
- gate: ADAPT_APPROVED_CANDIDATE

### F04-EXCLUDED — Danh mục Chủ động Loại bỏ (EXCLUDE) khỏi Gói INS-SW-08

- rule: EXCLUDE (intentional-difference): Không đưa vào Override Mass Properties giả lập, Configurations đa biến thể cho Sketch Plane và Section View xuất sang bản vẽ giấy 2D (.slddrw).
- source: R33 + R34 (selective Inspire scope)
- gate: EXPLICIT_EXCLUDE


## Data

### D01 — reattachedSketchPlane

- meaning: Hệ trục mặt phẳng đích mới của Sketch (Origin, Normal, XAxis)
- source: EditSketchPlaneCommand -> Sketch
- units: mm, unitless
- direction: read/write
- validity: Orthonormal right-handed Plane

### D02 — cadSectionPlaneState

- meaning: Mặt phẳng cắt đồ họa 3D (normal, origin, offsetMm, tiltX/Y, reverse)
- source: CadSectionViewController
- units: mm, deg
- direction: read/write
- validity: Display-only, zero B-Rep mutation

### D03 — massPropertiesReport

- meaning: Khối lượng, thể tích, diện tích, COM (X,Y,Z) và quán tính chính Ixx..Izz
- source: MassPropertiesCalculator (OCCT BRepGProp)
- units: kg, cm³, m², mm, g·cm²
- direction: read
- validity: density > 0, volume >= 0


## Navigation

### N01 — Tree/Timeline RMB -> Edit Sketch Plane & HUD/Tab 5 -> Section 3D / Mass Props

- rule: Truy cập 1-click từ HUD và Tab 5. Inspect & Export hoặc chuột phải trên Sketch.
- destination: FloatingCommandCard + Viewport Overlay
- return_context: Current Tab
- cancel: Esc / Close


## Acceptance

### AC01 — 

- rule: Đổi mặt phẳng của Sketch1 từ Front Plane sang mặt phẳng nghiêng 3-Point Plane tự động xoay cả khối Extrude + Fillet con theo mặt mới và hỗ trợ Ctrl+Z.
- expected: 0 lỗi gãy ràng buộc nội bộ 2D.

### AC02 — 

- rule: Bật Section 3D cắt xuyên qua cả khối Solid có lỗ và ống Roll Cage theo thời gian thực; tắt Section 3D trả nguyên khối đặc không đổi ID/thể tích.
- expected: Tốc độ kéo thanh trượt mượt >= 30 FPS.

### AC03 — 

- rule: Mass Properties tính khối lượng hộp thép 100×50×10 mm (7.85 g/cm³) đúng 0.3925 kg (sai số <= 1e-4) và hiển thị đúng tâm COM tại trung điểm khối.
- expected: Khớp công thức giải tích 100%, không cộng nhầm lưới STL.


## Open dependencies

- None recorded.

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
