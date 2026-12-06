# INS-SW-05 / B01 — Select Other (Chọn Xuyên Lớp), 8-Way Mouse Gestures & Thước Kéo Instant3D

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-select-other-ray, v2-mouse-gestures-8way, v3-instant3d-live-ruler
- functions: F01, F02, F03, F04, F05-EXCLUDED
- data: D01, D02, D03
- navigation: N01, N02
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SW-05-B01: đồng ý

## Functions

### F01 — Hộp nổi Select Other xếp theo độ sâu tia nhìn & RMB tạm ẩn mặt cản

- rule: ADOPT + ADAPT (R35 hidd_selectother_dlg.htm): Chuột phải trên vùng chồng lấp -> chọn 'Select Other' (hoặc nút Sel Other trên Ribbon) bật hộp danh sách thực thể dọc tia chiếu từ gần ra xa (STL Mesh, Solid Face, Solid Edge, Tube, Reference Plane). Rê chuột / lăn MMB / nhấn Tab để highlight thử trên 3D; nhấn RMB vào dòng Face/STL để tạm ẩn lớp che khuất; nhấn LMB để chọn.
- source: R30 PDF1 + R34 PDF4 (R35 hidd_selectother_dlg.htm)
- trigger: RMB trên Viewport -> Select Other (hoặc phím tắt Alt+RMB / nút Ribbon).
- preconditions: Có >= 1 thực thể dưới tia chiếu con trỏ.
- data_effect: Chuyển thực thể được chọn vào công cụ đang mở hoặc vùng chọn hiện hành; tự khôi phục các mặt tạm ẩn khi đóng hộp.
- cancel_or_failure: Nhấn Esc hoặc click ra ngoài đóng hộp và khôi phục hiển thị các mặt tạm ẩn.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v1-select-other-ray"]

### F02 — Bánh xe cử chỉ Chuột phải 8 hướng theo ngữ cảnh (Mouse Gestures)

- rule: ADOPT (R37 c_mouse_sestures.htm): Giữ chuột phải và kéo vượt ngưỡng 14 px hiện vòng bánh xe 8 ô quạt ngay tâm nhấn chuột; tự đổi bộ lệnh giữa 'SKETCH 2D Ring' (Line, CLine, CRect, Circle, Dim, Offset, Mirror, PTrim) và '3D PART Ring' (Sketch, Cut, Extrude, Hole, Fillet, Section, Measure, Normal To). Kéo xuyên qua ô rồi nhả chuột sẽ kích hoạt lệnh; kéo lùi về vòng tâm (< 44 px) rồi nhả sẽ hủy.
- source: R30 PDF2 (R37 c_mouse_sestures.htm)
- trigger: RMB press + drag >= 14 px trong vùng Viewport.
- preconditions: Cờ Mouse Gestures đang bật trên HUD (mặc định ON); click RMB nhả tại chỗ (< 14 px) vẫn mở menu ngữ cảnh RMB bình thường.
- data_effect: Gọi đúng Command ID tương ứng với ô hướng được chọn.
- cancel_or_failure: Nhả chuột trong vòng tròn tâm hoặc nhấn Esc hủy cử chỉ, không đổi công cụ hiện tại.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-mouse-gestures-8way"]

### F03 — Mũi tên kéo 3D & Thước chia độ trực quan Instant3D

- rule: ADAPT (R39/R40 c_instant3d_functionality.htm): Khi mở Extrude / Cut / Offset Face hoặc chọn một feature đùn trên 3D khi bật Instant3D, hiển thị mũi tên kéo dọc pháp tuyến kèm vạch thước mm trực tiếp trên màn hình (snap chẵn 5.0 mm, giữ Shift = 0.5 mm) đồng bộ hai chiều với ô Depth / Offset.
- source: R30 PDF3 + R34 PDF4 (R40 c_instant3d_functionality.htm)
- trigger: LMB nhấn-kéo đầu mũi tên Instant3D trong Viewport.
- preconditions: Instant3D đang ON và có Sketch kín hoặc feature Extrude/Cut/Offset đang chọn.
- data_effect: Cập nhật trực tiếp chiều sâu/khoảng dời + khối Live Preview 3D; nhả chuột ghi 1 bước QUndoCommand khi chỉnh sửa trực tiếp.
- cancel_or_failure: Nhấn Esc khi đang kéo trả về kích thước ban đầu trước khi nhấn chuột.
- gate: ADAPT_APPROVED_CANDIDATE
- variant_ids: ["v3-instant3d-live-ruler"]

### F04 — Nút bật/tắt nhanh Instant3D & Gestures trên Ribbon / HUD

- rule: ADAPT (R39 c_instant3d.htm): Bổ sung nút 'Instant3D' & 'Sel Other' trên Tab 3. 3D Part và chip trạng thái trên HUD để bật/tắt tức thì.
- source: R30 PDF3 (R39 c_instant3d.htm)
- gate: ADAPT_APPROVED_CANDIDATE

### F05-EXCLUDED — Danh mục Chủ động Loại bỏ (EXCLUDE) khỏi Gói INS-SW-05

- rule: EXCLUDE (intentional-difference): Không đưa vào vòng 12 hướng Drawings, hộp thoại kéo-thả tùy biến phức tạp, SOLIDWORKS Settings Wizard (.sldreg) và kéo sửa lắp ghép Assembly Mates trong Instant3D.
- source: R30 PDF2..3 (selective Inspire scope)
- gate: EXPLICIT_EXCLUDE


## Data

### D01 — orderedRayCandidates

- meaning: Danh sách thực thể sắp theo khoảng cách tia t (mm) từ camera
- source: SelectionArbitrator + ScanBvh + SolidRaycastHelper
- units: mm
- direction: read
- validity: t > 0, hữu hạn

### D02 — gestureSectorIndex

- meaning: Chỉ số góc phần tám 0..7 tính từ vector kéo RMB
- source: MouseGestureOverlay
- units: sector (45°)
- direction: read/write
- validity: dragRadiusPx >= 14

### D03 — instant3dDragDepthMm

- meaning: Giá trị chiều sâu/offset kéo trên thước 3D có snap
- source: Instant3DManipulator <-> ExtrudeCutTool / OffsetFaceTool
- units: mm
- direction: read/write
- validity: finite, != 0 cho Extrude


## Navigation

### N01 — RMB -> Select Other

- rule: Mở danh sách chọn xuyên lớp tại con trỏ; chọn xong đóng hộp và giữ nguyên Tab/Tool hiện hành.
- destination: SelectOtherPopup
- return_context: Active 3D/Sketch Tool
- cancel: Esc / Click outside

### N02 — RMB Drag -> 8-Way Gesture

- rule: Kéo RMB >= 14 px mở bánh xe cử chỉ; nhả ở ô lệnh chuyển ngay sang công cụ đích.
- destination: Selected Command Tool
- return_context: Viewport
- cancel: Return to center (< 44 px) / Esc


## Acceptance

### AC01 — 

- rule: Khi STL che mặt phẳng/mặt khối phía sau, RMB -> Select Other liệt kê đúng thứ tự gần->xa, cho RMB ẩn tạm lớp che và LMB chọn trúng mặt khuất.
- expected: Chọn được mặt/plane bị che 100% không cần xoay lật camera.

### AC02 — 

- rule: Click RMB ngắn (< 14 px) vẫn mở menu chuột phải; giữ RMB kéo >= 14 px hiện vòng 8 hướng đúng ngữ cảnh Sketch vs 3D Part và hủy sạch khi trả về tâm.
- expected: 0 xung đột với RMB context menu hiện có.

### AC03 — 

- rule: Kéo mũi tên Instant3D cập nhật mượt thước chia vạch mm, khối Preview 3D và ô số trên FloatingCommandCard.
- expected: Đồng bộ chính xác hai chiều + hỗ trợ Ctrl+Z.


## Open dependencies

- DEFERRED PER USER INSTRUCTION: Module chấn tôn Sheet Metal (Base Flange / Edge Flange / Flat Pattern) được hoãn sang giai đoạn riêng sau.

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
