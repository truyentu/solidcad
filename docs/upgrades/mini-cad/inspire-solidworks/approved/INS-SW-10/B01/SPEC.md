# INS-SW-10 / B01 — Flanges, Bends & Direct Pull / Instant3D (UP-03, UP-04, UP-06)

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-edge-flange-uptostl-pull-light, v2-miter-hem-jog-sketched-dark
- functions: F01, F02, F03, F04, F05, F06
- data: D01, D02
- navigation: N01
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SW-10-B01: duyệt

## Functions

### F01 — Edge Flange (Multi-Edge Auto-Miter, 3 Length Datums, 5 Positions, Up-to-STL UP-06)

- disposition: UPGRADE
- upgrade_source: UP-06 (TubeCAD Up-to-STL + Weld Gap) + UP-03 (Instant3D)
- rule: Chọn 1 hoặc nhiều cạnh thẳng mép tấm tôn để bẻ cánh chấn; tự động cắt vát góc Auto-Miter với khe hở Gap Distance (mặc định 0.50 mm) khi chọn các cạnh liền kề. Hỗ trợ đủ 3 chuẩn đo chiều dài (Outer Virtual Sharp / Inner Virtual Sharp / Tangent Bend), 5 vị trí chấn (Material Inside / Material Outside / Bend Outside / Bend from Virtual Sharp / Tangent to Bend), chế độ End Condition (Blind / Up to Vertex / Up to Edge & Merge / Up to STL + Weld Gap), Offset, Trim Side Bends, Edit Flange Profile và override R/K/Auto-Relief.
- source: R61 PDF1-2 (R72 HIDD_FEAT_SM_EDGE_FLANGE.htm) + R60 PDF12 (R71 c_Bend_Positions.htm) + UP-06
- trigger: Click "Edge Flange" trên Ribbon hoặc nút "↗ Pull Flange" trên On-Canvas Mini-Bar.
- preconditions: Có >= 1 Sheet-Metal Body; chọn >= 1 cạnh phẳng hợp lệ trên mặt trên/dưới tấm tôn.
- data_effect: Thêm EdgeFlangeFeature vào Feature History + cập nhật Bend Tree (1 BendNode/cạnh) + tự tính góc vát Auto-Miter.
- cancel_or_failure: Esc / Cancel hủy Ghost Preview; nếu chiều dài < L_min V-Die hoặc giao cắt cánh kế -> báo DFM đỏ/vàng tức thì.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-edge-flange-uptostl-pull-light"]
- behavior_contract: {"affordances":"Live 3D translucent flange preview, đường đứt nét cam Auto-Miter Gap, mũi tên đổi chiều ⇄ Flip, tay kéo Instant3D chiều dài & cung kéo góc, kiểm soát biên dạng cắt xéo theo lưới STL khi chọn Up-to-STL.","edge_cases":"Tự sinh Auto-Relief (Obround/Rect/Tear) khi Edit Flange Profile thu hẹp cánh vào trong thân tấm; cảnh báo ngay nếu Angle <= 0° hoặc >= 180°, hoặc flange đâm xuyên chính tấm gốc.","lifecycle":"Edit Feature in-place + Edit Flange Profile sketch (hỗ trợ thu hẹp/vát cánh), Rollback, Undo/Redo, .tcproj roundtrip, TubeScript edge_flange(...) trên Desktop & WASM.","math_protocol":"OCCT 7.9.0: Tính đúng dịch chuyển chân cánh theo từng Flange Position (Mat Inside không đổi kích thước phủ bì, Mat Outside cộng +T, Bend Outside cộng +R+T), tính chiều dài tiếp tuyến theo Outer/Inner Virtual Sharp chính xác <= 0.01 mm; Up-to-STL dùng BVH ray grid + detrended plane/contour trim giữ cạnh trên thẳng hoặc bám biên lưới cách đúng Weld Gap.","parameters_defaults":"Angle=90.0° (1..179°), EndCondition=Blind (default 45.0mm) | Up to Vertex | Up to Edge & Merge | Up to STL (Weld Gap 1.0mm), LengthDatum=Outer Virtual Sharp | Inner Virtual Sharp | Tangent Bend, FlangePosition=Material Inside (default) | Material Outside | Bend Outside | Bend from Virtual Sharp | Tangent to Bend, AutoMiterGap=0.50mm, TrimSideBends=ON, EditFlangeProfile, CustomR/K/Relief (collapsed).","selection_sync":"Pre/Post-select nhiều cạnh liên tiếp dạng Selection Chips (xóa lẻ từng cạnh bằng ×); đồng bộ highlight cạnh xanh dương, mạch Auto-Miter màu hổ phách và dòng Bend Table."}
- benchmark_ids: ["GB-SM-04","GB-SM-05","GB-SM-13","GB-SM-NEG-02"]

### F02 — Direct "Pull Edge -> Flange" Mini-Bar (UP-04) & Instant3D Flange Drag Handles (UP-03)

- disposition: UPGRADE
- upgrade_source: UP-04 (Ansys SpaceClaim Pull Edge -> Flange) + UP-03 (Siemens Solid Edge Synchronous / TubeCAD Instant3D)
- rule: Khi chọn cạnh mép tấm tôn ở trạng thái rảnh, bật On-Canvas Mini-Bar ngay cạnh con trỏ [↗ Pull Flange | ↻ Add Hem | ✂ Break Corner | ⇄ Flip] cho phép kéo thẳng chuột tạo cánh chấn trong 1 động tác không phải mở menu dài; trên mọi cánh chấn đã tạo, bật tay nắm Instant3D kéo trực tiếp chiều dài cánh (snap 5.0mm / Shift 0.5mm) và cung tròn xoay góc chấn (snap 5° / Shift 1°) kèm ô gõ số trực tiếp tại chỗ.
- source: Benchmark UP-03, UP-04 + INS-SW-05 Instant3DRulerOverlay
- trigger: Click cạnh mép tấm tôn ở chế độ rảnh (Mini-Bar) hoặc click mặt cánh chấn khi Instant3D ON (Drag handles).
- preconditions: Có Sheet-Metal Body hợp lệ; đối tượng chọn là cạnh mép tấm hoặc mặt cánh thuộc BendNode.
- data_effect: Tạo EdgeFlange mới (Pull) hoặc sửa trực tiếp lengthMm / angleDeg của EdgeFlangeFeature đang có kèm 1 bước QUndoCommand khi nhả chuột.
- cancel_or_failure: Esc giữa chừng khi kéo trả ngay về chiều dài/góc cũ; click ra ngoài ẩn Mini-Bar.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-edge-flange-uptostl-pull-light"]
- behavior_contract: {"affordances":"Thanh On-Canvas Mini-Bar tối nổi sát cạnh chọn, thước vạch vàng Instant3D, cung xoay góc màu xanh ngọc, tag số monospace kẹp biên không đè HUD/Card.","edge_cases":"Kéo đảo chiều vượt qua 0 tự lật hướng bẻ cánh (Flip Direction) mượt mà; không kích hoạt khi đang mở Section View hoặc Measure.","lifecycle":"Ghi nhận thành EdgeFlangeFeature tham số chuẩn (không phá hỏng lịch sử) + Undo/Redo nguyên tử.","math_protocol":"Tái chiếu tọa độ 3D->2D live theo vtkCamera::ModifiedEvent; khóa giới hạn góc [1°, 179°] và length > 0.","parameters_defaults":"Length snap=5.0 mm (Shift=0.5 mm), Angle snap=5.0° (Shift=1.0°), hỗ trợ nhập biểu thức toán (vd \"45+12.5\").","selection_sync":"Kéo tay nắm Instant3D đồng bộ live số mm/độ về FloatingCommandCard, Bend Table, 2D Flat Pattern và Status Bar."}
- benchmark_ids: ["GB-SM-04"]

### F03 — Miter Flange (Biên dạng Sketch vuông góc quét quanh chuỗi cạnh có Auto-Miter)

- disposition: ADOPT
- upgrade_source: null
- rule: Từ 1 Sketch hở đa đoạn vẽ trên mặt phẳng vuông góc với cạnh mép tấm tôn, quét đồng thời biên dạng cánh chấn dọc theo 1 hoặc nhiều cạnh liên tiếp (Propagate tiếp tuyến/kề nhau), tự động cắt vát góc Auto-Miter với Gap Distance, hỗ trợ Start/End Offset, 3 vị trí chấn và Trim Side Bends.
- source: R61 PDF6-7 (R73 HIDD_SHEET_METAL_DVE_MITERED_FLANGE.htm)
- trigger: Click "Miter Flange" trên Ribbon (Pre-select Sketch hở vuông góc cạnh hoặc Post-select cạnh rồi vẽ biên dạng).
- preconditions: Sketch hở gồm các đoạn Line/Arc liên tiếp nằm trong mặt phẳng vuông góc cạnh xuất phát của tấm tôn.
- data_effect: Tạo MiterFlangeFeature sinh nhiều BendNode nối tiếp dọc theo chuỗi cạnh và cắt góc vát tự động.
- cancel_or_failure: Esc / Cancel hủy preview; báo lỗi rõ nếu chuỗi cạnh bị gián đoạn không nối đỉnh hoặc biên dạng tự giao ở góc hẹp.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-miter-hem-jog-sketched-dark"]
- behavior_contract: {"affordances":"Live 3D preview toàn bộ chuỗi cánh chấn + vạch cam vị trí cắt góc Auto-Miter và mũi tên Start/End Offset.","edge_cases":"Xử lý đúng góc nối khác 90° (vd 45°/135°); chặn khi GapDistance lớn hơn bề rộng cánh.","lifecycle":"Edit Feature & Edit Profile Sketch in-place, Rollback, Undo/Redo, .tcproj roundtrip, TubeScript miter_flange(...).","math_protocol":"OCCT 7.9.0: Quét từng đoạn biên dạng trên mỗi cạnh, cắt giao phẳng phân giác góc nhị diện giữa 2 cạnh kề trừ 0.5*Gap mỗi phía, tạo BendNode cho cả đường chấn gốc lẫn các đường chấn phụ trong profile; dung sai <= 0.01 mm.","parameters_defaults":"FlangePosition=Material Inside (default) | Material Outside | Bend Outside, GapDistance=0.50mm, StartOffset=0mm, EndOffset=0mm, TrimSideBends=ON, UseDefaultRadius=ON.","selection_sync":"Chọn chuỗi cạnh bằng Selection Chips + nút \"Propagate\" tự gom chuỗi cạnh tiếp tuyến/kề nhau."}
- benchmark_ids: ["GB-SM-06"]

### F04 — Hem — Đủ 4 Kiểu Gập Mép (Closed / Open / Tear Drop / Rolled)

- disposition: ADOPT
- upgrade_source: null
- rule: Gập mép cạnh thẳng tấm tôn để tăng cứng và khử cạnh sắc bằng đủ 4 kiểu chuẩn SOLIDWORKS: (1) Closed (Length), (2) Open (Length + Gap Distance), (3) Tear Drop (Angle 180..270° + Radius), (4) Rolled (Angle 180..270° + Radius); hỗ trợ Material Inside vs Bend Outside, Reverse Direction, Miter Gap cho 2 mép gập giao nhau và Edit Hem Width.
- source: R61 PDF8-9 (R74 HIDD_SM_HEM.htm)
- trigger: Click "Hem ▾" trên Ribbon hoặc "↻ Add Hem" trên On-Canvas Mini-Bar.
- preconditions: Chọn >= 1 cạnh thẳng tự do trên tấm tôn.
- data_effect: Tạo HemFeature và thêm BendNode 180° (hoặc góc cuốn) vào Bend Tree; tính đúng triển khai trải phẳng theo độ dài cung mép gập.
- cancel_or_failure: Esc / Cancel hủy preview; cảnh báo DFM nếu chọn Closed Hem trên Nhôm cứng (Al 5052/6061) có nguy cơ nứt mép.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-miter-hem-jog-sketched-dark"]
- behavior_contract: {"affordances":"Segmented 4-kiểu Hem kèm sơ đồ mặt cắt minh họa, nút Flip Direction, nút tách biệt Edit Width…, banner cảnh báo bán kính gập an toàn theo vật liệu Rule.","edge_cases":"Từ chối Length <= R+T ở Open/Closed Hem hoặc Gap <= 0 ở Open Hem; tự cắt Miter Gap khi 2 Hem kề nhau chạm góc.","lifecycle":"Edit Feature in-place (đổi qua lại 4 kiểu Hem không mất ID), Rollback, Undo/Redo, .tcproj, TubeScript hem(...).","math_protocol":"Theo chuẩn icon R74: Hem Length L đo từ đỉnh cung ngoài (R_out = R_in + T) tới đầu mút tự do của gờ gập, nên đoạn thẳng gờ L_hem_straight = L - R_out. Open Hem: R_in = Gap/2, BA_hem = pi*(R_in + K*T), L_flat(Mat Inside) = (L_base - R_out) + BA_hem + (L - R_out), L_flat(Bend Outside) = L_base + BA_hem + (L - R_out); Closed Hem chuẩn hóa R_in tối thiểu theo hệ số dập ép; TearDrop/Rolled dùng đúng cung A và R; sai số <= 0.01 mm.","parameters_defaults":"Type=Open (default L=10.0mm, Gap=1.50mm) | Closed (L=10.0mm) | Tear Drop (Angle=210°, R=1.5mm) | Rolled (Angle=225°, R=2.0mm); Position=Material Inside | Bend Outside; MiterGap=0.50mm; EditHemWidth (Start/End offset).","selection_sync":"Chọn nhiều cạnh gập mép dạng Selection Chips; highlight mặt gập 3D và đường chấn Hem trên 2D Flat Pattern."}
- benchmark_ids: ["GB-SM-07"]

### F05 — Jog (Bậc Chấn Kép từ 1 Đường Sketch)

- disposition: ADOPT
- upgrade_source: null
- rule: Tạo bậc lệch song song gồm 2 đường chấn ngược chiều từ 1 đường thẳng Sketch trên mặt phẳng tấm tôn: chọn Fixed Face, nhập Offset Distance (3 chuẩn đo: Outside Offset / Inside Offset / Overall Dimension), chọn Jog Position (Bend Centerline / Material Inside / Material Outside / Bend Outside), bật/tắt Fix Projected Length và Jog Angle (mặc định 90°).
- source: R61 PDF10-11 (R75 c_Jogs.htm)
- trigger: Click "Jog" trên Ribbon (Pre-select Sketch chứa 1 đoạn thẳng trên mặt tấm tôn).
- preconditions: Sketch nằm trên mặt phẳng Sheet-Metal Body có 1 đoạn thẳng cắt ngang qua tấm.
- data_effect: Tạo JogFeature bổ sung cặp 2 BendNode ngược chiều (UP + DOWN) vào Bend Tree.
- cancel_or_failure: Esc / Cancel hủy; từ chối Offset quá nhỏ không đủ chứa 2 bán kính R+T.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-miter-hem-jog-sketched-dark"]
- behavior_contract: {"affordances":"Highlight xanh lá Fixed Face, vạch đứt nét đường Sketch Jog, mũi tên vàng đổi chiều lên/xuống ⇄ Flip.","edge_cases":"Từ chối nếu đường Jog đi xuyên qua vùng trụ uốn đã có hoặc không cắt hết phần tách bậc.","lifecycle":"Edit Feature & Edit Jog Sketch in-place, Rollback, Undo/Redo, .tcproj, TubeScript jog(...).","math_protocol":"OCCT 7.9.0 (2 góc chấn ngược chiều tạo bậc chữ Z): Điều kiện hình học tối thiểu không tự giao là H_overall >= T + (2*R + T)*(1 - cos(A)) [tương đương Outside Offset >= (2*R + T)*(1 - cos(A)) và Inside Offset >= (2*R + T)*(1 - cos(A)) - T; tại A=90°: H_overall >= 2*(R+T), Inside Offset >= 2*R]. Khi FixProjectedLength=ON tại A=90°, 2 nhánh ngang lệch nhau T nên L_flat = L_proj + H_overall - 4*R - 3*T + 2*BA = L_proj + H_outside_offset + 2*T - 2*BD (sai số <= 0.01 mm).","parameters_defaults":"OffsetDistance=12.0mm, DimensionRef=Outside Offset (default: mặt trên-tới-mặt trên = H_overall - T theo icon R75) | Inside Offset (H_overall - 2*T) | Overall Dimension (H_overall), FixProjectedLength=ON (bù thêm phôi giữ nguyên chiều dài hình chiếu 3D), JogPosition=Bend Centerline (default) | Material Inside | Material Outside | Bend Outside, JogAngle=90.0°.","selection_sync":"Click chọn Fixed Face (tô xanh ngọc trên 3D), phía còn lại tự động dịch chuyển bậc kèm preview sống."}
- benchmark_ids: ["GB-SM-08"]

### F06 — Sketched Bend (Chấn Theo Đường Vẽ 2D Bất Kỳ Trên Mặt Tấm)

- disposition: ADOPT
- upgrade_source: null
- rule: Bẻ cong 1 phần tấm tôn dọc theo 1 hoặc nhiều đường thẳng vẽ trên mặt phẳng tấm: chọn Fixed Face, chọn 1 trong 4 Bend Positions (Bend Centerline / Material Inside / Material Outside / Bend Outside), góc chấn Bend Angle (1..179°), Reverse Direction và bán kính/K-Factor tùy chọn.
- source: R61 PDF12 (R76 HIDD_SHEET_METAL_DVE_3D_BEND.htm) + R60 PDF12 (R71)
- trigger: Click "Sketched Bend" trên Ribbon (Pre/Post-select Sketch chứa >= 1 đường thẳng trên mặt tấm tôn).
- preconditions: Sketch nằm trên mặt phẳng tấm tôn chứa các đoạn thẳng không giao nhau.
- data_effect: Tạo SketchedBendFeature và sinh 1 BendNode/đường thẳng vào Bend Tree.
- cancel_or_failure: Esc / Cancel hủy; từ chối nếu 2 đường chấn cắt nhau trên cùng 1 mặt.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-miter-hem-jog-sketched-dark"]
- behavior_contract: {"affordances":"Highlight Fixed Face xanh lá, đường chấn nét đứt hổ phách, mũi tên ⇄ Flip hướng uốn lên/xuống, cung hiển thị góc.","edge_cases":"Từ chối đường chấn cắt nhau hoặc nằm hoàn toàn ngoài biên tấm tôn; tự cắt rãnh Relief nếu đường chấn chỉ kéo dài 1 phần bề rộng tấm.","lifecycle":"Edit Feature & Edit Sketch in-place, Rollback, Undo/Redo, .tcproj, TubeScript sketched_bend(...).","math_protocol":"OCCT 7.9.0: Tách vùng phẳng theo đường chấn (dịch biên tuyến tính theo BendPosition: -BA/2..+BA/2 cho Bend Centerline), dựng cung trụ bán kính R_in góc A và xoay cứng nhánh con quanh trục chấn; chiều dài triển khai bảo toàn <= 0.01 mm.","parameters_defaults":"BendPosition=Bend Centerline (default) | Material Inside | Material Outside | Bend Outside, BendAngle=90.0°, ReverseDirection=OFF, UseDefaultRadius=ON.","selection_sync":"Click Fixed Face trên 3D (tô xanh lá); phần di động preview uốn sống theo góc kéo hoặc số nhập."}
- benchmark_ids: ["GB-SM-08"]


## Data

### D01 — EdgeFlangeSpec

- meaning: Tham số đầy đủ Edge Flange (edgeRefs[], angleDeg, endCondition, lengthMm, upToStlGapMm, lengthDatum, flangePosition, autoMiterGapMm, trimSideBends, customProfileSketchId, localOverride)
- source: TubeCAD.Model::EdgeFlangeFeature
- units: mm / deg
- direction: read/write
- validity: 1 <= angleDeg <= 179, lengthMm > 0

### D02 — HemJogSketchedSpec

- meaning: Cấu trúc tham số hợp nhất cho Hem (4 types), MiterFlange (profile+chain), Jog (offset+fixProjLen) và SketchedBend (fixedFace+lines)
- source: TubeCAD.Model::SheetBendFeatures
- units: mm / deg
- direction: read/write
- validity: non-self-intersecting geometry


## Navigation

### N01 — Viewport Edge Click -> On-Canvas Pull Mini-Bar -> Edge Flange

- rule: Click cạnh mép tấm bật Mini-Bar; click "↗ Pull Flange" kéo ngay cánh mới và mở FloatingCommandCard đồng bộ.
- destination: EdgeFlangeCard + Instant3D
- return_context: Sheet Metal Tab
- cancel: Esc / Click outside


## Acceptance

### AC01 — 

- rule: Edge Flange đa cạnh tạo chính xác góc vát Auto-Miter 0.50 mm, phân biệt đúng 3 Length Datums và 5 Flange Positions, và cắt biên dạng khớp Up-to-STL + 1.0 mm Weld Gap.
- expected: Sai số kích thước phủ bì 3D & phôi 2D <= 0.01 mm.

### AC02 — 

- rule: Kéo tay nắm Instant3D Length & Angle trên cánh chấn cập nhật mượt 3D, Card và 2D Flat Pattern kèm Ctrl+Z hoàn tác nguyên tử.
- expected: 0 lệch đồng bộ giữa tay kéo 3D và số trên Card.

### AC03 — 

- rule: Miter Flange, đủ 4 kiểu Hem (Closed/Open/Tear Drop/Rolled), Jog (Fix Projected Length) và Sketched Bend đều trải phẳng hợp lệ sang 2D.
- expected: BRepCheck PASS và 0 tự giao phôi phẳng.


## Open dependencies

- DECISION GATE Q2: Xác nhận kích hoạt mặc định On-Canvas "Pull Edge -> Flange" Mini-Bar khi chọn cạnh mép tấm tôn ở chế độ rảnh (tắt được trong Settings nếu kỹ sư chỉ muốn dùng Ribbon).

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
