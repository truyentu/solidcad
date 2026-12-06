# INS-SW-07 / B01 — Revolve Trục Bất Kỳ (Boss/Cut), Direct-Face Shell & Offset, Gân Rib & Nắp Bịt Đầu Ống End Cap

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-revolve-arbitrary-axis, v2-shell-offset-direct-face, v3-rib-stiffener-open-sketch, v4-weldments-end-cap
- functions: F01, F02, F03, F04, F05-EXCLUDED
- data: D01, D02, D03
- navigation: N01
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SW-07-B01: đồng ý

## Functions

### F01 — Revolve Boss / Cut quanh Centerline, Line, Cạnh 3D hoặc Datum/Cylinder Axis

- rule: ADOPT + ADAPT (R49 hidd_dve_feat_rev.htm): Tự động chọn đường Centerline duy nhất trong Sketch làm trục xoay; cho phép đổi sang bất kỳ đoạn Line 2D, cạnh thẳng 3D hoặc Datum Axis / Fit Cylinder Axis từ STL; hỗ trợ cả Boss & Cut Revolve, Blind Angle / Mid-Plane, Selected Contours và Live Shaded Preview.
- source: R32 PDF1 (R49, R50)
- trigger: Click nút Revolve trên Tab 3. 3D Part hoặc SKETCH 2D -> Revolve.
- preconditions: Sketch có biên dạng kín không tự cắt qua trục xoay.
- data_effect: Tạo RevolveFeature hoặc CutRevolveFeature với gp_Ax1 bất kỳ.
- cancel_or_failure: Báo rõ nếu biên dạng cắt ngang qua trục xoay gây tự giao B-Rep.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v1-revolve-arbitrary-axis"]

### F02 — Click chọn đa mặt 3D trực tiếp trên Viewport cho Shell & Offset Face kèm Live Preview

- rule: ADOPT (R51 HIDD_DVE_FEAT_SHELL.htm): Cho phép click trực tiếp lên các mặt của khối 3D trên Viewport để thêm/bớt vào danh sách Faces to Remove của Shell (0 mặt = tạo khoang rỗng kín) hoặc mặt cần đẩy của Offset Face, hiển thị highlight mặt và khối Preview trước khi nhấn OK.
- source: R34 PDF2 (R51 HIDD_DVE_FEAT_SHELL.htm)
- trigger: Mở Shell hoặc Offset Face -> LMB click trực tiếp mặt khối 3D.
- preconditions: Có ít nhất 1 Active Solid Body.
- data_effect: Cập nhật openFaceIndices / faceIndex + TopoRef ổn định và dựng preview B-Rep.
- cancel_or_failure: Nếu chiều dày vách vượt bán kính cong nhỏ nhất của khối, báo chẩn đoán OCCT rõ ràng không crash.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-shell-offset-direct-face"]

### F03 — Công cụ Rib tạo gân tăng cứng từ nét Sketch hở (Open Sketch Contour)

- rule: ADOPT (R52 hidd_feat_rib.htm): Nhận 1 chuỗi nét thẳng/cung hở trong Sketch, tạo tấm gân có độ dày Thickness (Both / First / Second Side) đùn Parallel to Sketch hoặc Normal to Sketch mở rộng tự động tới vách khối 3D mục tiêu rồi Fuse hợp nhất.
- source: R32 PDF2 (R52 hidd_feat_rib.htm)
- trigger: Click nút Rib trên Tab 3. 3D Part.
- preconditions: Có 1 Active Solid Body và 1 Sketch chứa nét vẽ gân.
- data_effect: Sinh RibFeature hợp nhất sạch vào khối cơ sở (`BRepAlgoAPI_Fuse` + `BRepCheck`).
- cancel_or_failure: Nếu hướng Flip Material Side phóng ra ngoài không chạm khối, báo nhắc đảo chiều Flip.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v3-rib-stiffener-open-sketch"]

### F04 — Công cụ Weldments End Cap đóng nắp bịt đầu ống rỗng (Outward / Inward / Internal)

- rule: ADOPT + ADAPT (R53/R54 HIDD_DVE_FEAT_END_CAP.htm): Trên Tab 4. Tube Frame, chọn thanh ống và đầu ống (Start / End / Both) -> tạo tấm nắp phẳng dày Thickness theo hướng Outward, Inward hoặc Internal (thụt sâu Inset mm vào lòng ID), bù lùi mép hàn theo Thickness Ratio hoặc Offset mm, tùy chọn Chamfer/Fillet góc và đăng ký thành Active Plate Body xuất thẳng được Flat DXF 1:1.
- source: R32 PDF2 (R53, R54)
- trigger: Click nút End Cap trên Tab 4. Tube Frame -> click đầu ống.
- preconditions: Có ít nhất 1 thanh ống trong TubeFrameAssembly.
- data_effect: Sinh tấm End Cap B-Rep phẳng chuẩn xác trong PartDocument BodyRegistry.
- cancel_or_failure: Nếu Offset thu nhỏ lớn hơn bán kính ống, chặn xác thực rõ ràng.
- gate: ADAPT_APPROVED_CANDIDATE

### F05-EXCLUDED — Danh mục Chủ động Loại bỏ (EXCLUDE) khỏi Gói INS-SW-07

- rule: EXCLUDE (intentional-difference): Loại bỏ Thin Feature Revolve, Multi-thickness Shell phức tạp và góc thoát khuôn nhựa Draft trên Rib.
- source: R32 + R34 (selective Inspire scope)
- gate: EXPLICIT_EXCLUDE


## Data

### D01 — revolveAxis3D

- meaning: Trục xoay 3D tổng quát (điểm gốc + vector đơn vị)
- source: Sketch Centerline / Line / BRepEdge / DatumAxis
- units: mm, unitless
- direction: read/write
- validity: |dir| == 1

### D02 — shellOpenFaceIndices

- meaning: Danh sách mặt 3D được click chọn trực tiếp để bóc mở
- source: SolidDirectPickCoordinator -> ShellTool
- units: face indices
- direction: read/write
- validity: 0..N faces (0 = hollow cavity)

### D03 — endCapParams

- meaning: Thông số nắp bịt đầu ống (Direction, Thickness, Inset, Weld Offset)
- source: TubeEndCapBuilder / EndCapTool
- units: mm, ratio 0..1
- direction: read/write
- validity: thickness > 0, capRadius > 1.0 mm


## Navigation

### N01 — Tab 3 (Revolve / Rib / Shell / Offset) & Tab 4 (End Cap)

- rule: Mở thẻ lệnh bên phải kèm chọn trực tiếp trục/mặt/đầu ống trên Viewport và khối Preview mờ.
- destination: FloatingCommandCard + Live 3D Preview
- return_context: Tab 3 / Tab 4
- cancel: Esc / Cancel


## Acceptance

### AC01 — 

- rule: Vẽ biên dạng bạc lót + 1 đường Centerline -> bấm Revolve tự bắt ngay Centerline đó (hoặc đổi sang trục Cylinder STL) và tạo đúng Boss/Cut Revolve.
- expected: Thể tích khớp giải tích, BRepCheck hợp lệ.

### AC02 — 

- rule: Click trực tiếp 2 mặt trên khối hộp trong lệnh Shell tạo vỏ mỏng mở đúng 2 mặt đó; không chọn mặt nào tạo khối rỗng kín.
- expected: Highlight mặt trực quan + Live Preview mượt.

### AC03 — 

- rule: Rib tạo gân chữ L từ 1 đoạn thẳng hở và End Cap tạo nắp đầu ống xuất sạch sang FlatPlateDxfExporter 1:1.
- expected: DXF R12 1:1 hợp lệ cho cắt Laser.


## Open dependencies

- None recorded.

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
