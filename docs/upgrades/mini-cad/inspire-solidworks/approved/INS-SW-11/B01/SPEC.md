# INS-SW-11 / B01 — Corners, Cuts, Etch (UP-03), Tab & Slot (UP-06) & STEP Unfold (UP-04)

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-corners-etch-tabslot-light, v2-convert-rip-step-unfold-dark
- functions: F01, F02, F03, F04, F05, F06, F07, F08, F09, F10
- data: D01, D02, D03
- navigation: N01, N02
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SW-11-B01: duyệt

## Functions

### F01 — Closed Corner (Butt / Overlap / Underlap + Multi-Angle Non-90° UP-03)

- disposition: UPGRADE
- upgrade_source: UP-03 (Siemens Solid Edge Multi-Angle Close Corner)
- rule: Đóng kín khe hở giữa 2 cánh chấn giao góc: chọn Faces to Extend & Faces to Match (hỗ trợ Auto-Propagation), chọn loại góc Butt / Overlap / Underlap, Gap Distance (default 0.50 mm), Overlap/Underlap Ratio (0..1), Open Bend Region và Coplanar Faces; nâng cấp giải ổn định cả các góc nghiêng không vuông 90° (30°..150°).
- source: R62 PDF1-3 (R77 c_closed_corners.htm) + Benchmark UP-03
- trigger: Click "Corners ▾ -> Closed Corner" trên Ribbon.
- preconditions: Có >= 2 cánh chấn kề nhau tạo khe hở góc trên cùng Sheet-Metal Body.
- data_effect: Kéo dài mặt biên cánh theo kiểu Butt/Overlap/Underlap và tự cắt lại đường bao 2D Flat Pattern tương ứng.
- cancel_or_failure: Esc / Cancel hủy; báo lỗi không phá hủy nếu 2 mặt không giao nhau trong giới hạn hình học.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-corners-etch-tabslot-light"]
- behavior_contract: {"affordances":"Highlight xanh mặt kéo dài, tím mặt đối diện, đường vàng đậm đánh dấu khe hở Gap live trước khi OK.","edge_cases":"Tự động ngăn chồng lấn vùng bán kính uốn (Open Bend Region) khi khe Gap < 0.2 mm.","lifecycle":"Edit Feature in-place, Rollback, Undo/Redo, .tcproj, TubeScript closed_corner(...).","math_protocol":"OCCT 7.9.0: Tính giao tuyến mặt phẳng bù trừ đúng 0.5*Gap (Butt) hoặc phủ chồng mặt đối diện theo tỷ lệ Ratio (Overlap/Underlap) cho mọi góc nhị diện 30°..150°; kiểm chứng 0 tự giao khi trải phẳng.","parameters_defaults":"CornerType=Butt (default) | Overlap | Underlap, GapDistance=0.50mm, OverlapRatio=1.0, OpenBendRegion=OFF, CoplanarFaces=ON.","selection_sync":"Click 1 mặt cạnh bên cánh (Faces to Extend) tự nhận mặt đối diện (Faces to Match) khi Auto-Propagation ON."}
- benchmark_ids: ["GB-SM-09"]

### F02 — Welded Corner (Mối Hàn Góc Tôn Chấn)

- disposition: ADOPT
- upgrade_source: null
- rule: Đóng góc giao giữa 2 cánh chấn bằng mối hàn góc (Weld Bead) phục vụ mô phỏng TIG/MIG và bảng BOM hàn: chọn Side Face, bán kính/bề rộng đường hàn Fillet Radius, tùy chọn Stop at Bend và gắn siêu dữ liệu Weld Symbol.
- source: R62 PDF4-5 (R78 HIDD_SHEET_METAL_WELD_BEAD.htm)
- trigger: Click "Corners ▾ -> Welded Corner" trên Ribbon.
- preconditions: 2 cánh tôn chấn cùng độ dày tạo góc khe hàn.
- data_effect: Thêm hình học mối hàn hiển thị ở trạng thái 3D gấp (tự ẩn khi trải phẳng 2D Flat Pattern để không làm sai biên cắt Laser!).
- cancel_or_failure: Esc / Cancel hủy.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-corners-etch-tabslot-light"]
- behavior_contract: {"affordances":"Preview mối hàn màu hổ phách-đồng tại góc ghép 3D.","edge_cases":"Bỏ qua an toàn khi trải phẳng Flat Pattern; tham gia kiểm tra TIG Torch Clearance.","lifecycle":"Edit Feature, Suppress, Undo/Redo, .tcproj.","math_protocol":"Tạo fillet/prism lấp khe 3D nhưng gắn cờ ExcludeFromFlatPattern=true để giữ nguyên khe cắt Laser 1:1.","parameters_defaults":"WeldRadius=2.0mm, StopAtBend=ON, AddWeldSymbol=ON.","selection_sync":"Chọn cạnh/mặt khe góc trên 3D; tự ghi chú vào Cut-List / Shop Pack."}
- benchmark_ids: ["GB-SM-09"]

### F03 — Break-Corner / Corner-Trim (Vát/Bo Góc & Cắt Góc Thoát Khi Phẳng)

- disposition: ADOPT
- upgrade_source: null
- rule: Ở trạng thái 3D gấp ("Break-Corner"): vát mép Chamfer hoặc bo tròn Fillet hàng loạt góc nhọn tấm tôn (chọn từng cạnh hoặc chọn cả mặt tấm để lấy toàn bộ góc ngoài/trong). Ở trạng thái trải phẳng ("Corner-Trim"): cắt góc thoát hình Circular / Square / Bend Waist tại các giao điểm đường chấn.
- source: R62 PDF6-8 (R79 HIDD_SHEET_METAL_BREAK_CORNER.htm)
- trigger: Click "Corners ▾ -> Break-Corner / Corner-Trim" hoặc nút "✂ Break Corner" trên On-Canvas Mini-Bar.
- preconditions: Có Sheet-Metal Body; Corner-Trim khả dụng ở trạng thái Flattened / Tri-View.
- data_effect: Bo/vát toàn bộ chiều dày tấm tôn luôn vuông góc mặt tấm để cắt Laser 2D sạch tuyệt đối.
- cancel_or_failure: Esc / Cancel hủy; từ chối bán kính/khoảng vát vượt quá chiều dài cạnh.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-corners-etch-tabslot-light"]
- behavior_contract: {"affordances":"Preview 3D & 2D đồng thời đường vát/bo góc.","edge_cases":"Từ chối cạnh nằm trên đường chấn trụ (chỉ áp dụng cạnh cắt xuyên chiều dày).","lifecycle":"Edit Feature, Rollback, Undo/Redo, .tcproj, TubeScript break_corner(...).","math_protocol":"OCCT 7.9.0: BRepFilletAPI_MakeFillet / MakeChamfer chỉ trên các cạnh vuông góc mặt tấm (đảm bảo thành cắt luôn Normal 90°).","parameters_defaults":"BreakType=Chamfer (default 3.0mm) | Fillet (R=3.0mm); InternalCornersOnly=OFF; CornerTrim=Circular/Square/BendWaist (Ratio=0.5*T).","selection_sync":"Chọn nhiều cạnh đứng hoặc 1 mặt phẳng tấm (tự thu tập góc trong/ngoài); highlight xanh các góc xử lý."}
- benchmark_ids: ["GB-SM-09"]

### F04 — Corner Relief (2-Bend / 3-Bend) + Solid Edge Bend Bulge Relief (UP-03)

- disposition: UPGRADE
- upgrade_source: UP-03 (Siemens Solid Edge Bend Bulge Relief)
- rule: Cắt góc thoát ứng suất tại giao điểm 2 đường chấn hoặc 3 đường chấn (hộp kín) bằng đủ 5 dạng chuẩn SOLIDWORKS: Rectangular, Circular, Tear, Obround, Constant Width (hỗ trợ Collect All Corners, Centered on Bend Lines, Ratio to Thickness); bổ sung chế độ "Bend Bulge Relief" (UP-03) khoét tròn/elip nhỏ tại đầu đường chấn để chống phình mép tôn khi dập máy chấn.
- source: R62 PDF9-12 (R80 HIDD_SHEET_METAL_CORNER_RELIEF.htm) + Benchmark UP-03
- trigger: Click "Corners ▾ -> Corner Relief".
- preconditions: Có >= 1 giao điểm 2-bend hoặc 3-bend trên Sheet-Metal Body.
- data_effect: Tạo lỗ/rãnh thoát ứng suất trong cả 3D lẫn 2D Flat Pattern và xóa cảnh báo WARN_MISSING_RELIEF.
- cancel_or_failure: Esc / Cancel hủy.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-corners-etch-tabslot-light"]
- behavior_contract: {"affordances":"Khoanh tròn vàng hổ phách vị trí cắt thoát góc ngay trên 3D và 2D Flat Pattern.","edge_cases":"Cảnh báo nếu chọn kích thước lỗ thoát ăn chạm vào lỗ bắt bu-lông lân cận.","lifecycle":"Edit Feature, Undo/Redo, .tcproj, TubeScript corner_relief(...).","math_protocol":"Đảm bảo chiều sâu cắt thoát >= T + R theo luật Press-Brake DFM (UP-05), biên cắt kín không mảnh vỡ sliver.","parameters_defaults":"CornerType=2-Bend | 3-Bend, ReliefType=Circular (default Ø=2*T=4.0mm) | Rectangular | Obround | Tear | Constant Width | Bend Bulge Relief (UP-03), RatioToThickness=ON (min depth >= T+R).","selection_sync":"Nút \"Collect All Corners\" tự quét toàn bộ nút giao 2-bend / 3-bend và gán chip chọn trên Card."}
- benchmark_ids: ["GB-SM-09","GB-SM-NEG-04"]

### F05 — Normal Cut, Extruded Cut (Link to Thickness) & Hole Wizard trên Sheet Metal

- disposition: ADOPT
- upgrade_source: null
- rule: Lệnh "Normal Cut" và tùy chọn "Normal Cut + Link to Thickness" trong Extruded Cut đảm bảo mọi vách lỗ/rãnh cắt trên tôn (kể cả cắt xiên qua vùng uốn trụ) luôn vuông góc 90° với mặt tấm khi trải phẳng (đúng vật lý tia Laser 2D, không tạo vách vát gây sai biên cắt). Hỗ trợ trọn vẹn Hole Wizard (ISO 273 + DIN 3124 Virtual Wrench) nối trực tiếp vào luật Hole-to-Bend DFM.
- source: R62 PDF13 (R81 r_normal_cut_propertymanager.htm)
- trigger: Click "Normal Cut" trên Ribbon Sheet Metal hoặc bật checkbox "Normal Cut / Link to Thickness" trong Extruded Cut.
- preconditions: Có Sketch cắt và Sheet-Metal Body.
- data_effect: Cắt xuyên chiều dày tấm với thành lỗ vuông góc bề mặt ngoài/trong (hỗ trợ Optimize Geometry gộp biên cắt gọn).
- cancel_or_failure: Esc / Cancel hủy; tự bật cảnh báo WARN_HOLE_TO_BEND nếu mép lỗ cách đường chấn < 2.5T+R (hoặc rãnh < 4T+R).
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-corners-etch-tabslot-light"]
- behavior_contract: {"affordances":"Preview lỗ cắt màu đỏ nhạt + kiểm tra live khoảng cách tới đường chấn gần nhất.","edge_cases":"Phát hiện và cảnh báo nếu lỗ cắt cắt đứt hoàn toàn đường chấn làm tách rời thành 2 mảnh rời.","lifecycle":"Edit Feature, Rollback, Undo/Redo, .tcproj, xuất lớp CUT_INNER chuẩn DXF.","math_protocol":"OCCT 7.9.0: Chiếu biên Sketch lên mặt trung hòa/ngoài của vùng uốn, trải sang không gian phẳng 2D để cắt vuông góc rồi cuộn ngược về 3D (chính xác 100% đường cắt tia Laser 2D, sai số <= 0.01 mm).","parameters_defaults":"LinkToThickness=ON (mặc định cắt đúng T không cần gõ chiều sâu), NormalCut=ON, OptimizeGeometry=ON, OffsetPlane=Auto.","selection_sync":"Chọn Sketch hoặc các mặt cần chuẩn hóa vách cắt; highlight đỏ biên cắt trên 3D và lớp CUT_INNER trên 2D."}
- benchmark_ids: ["GB-SM-10","GB-SM-NEG-03"]

### F06 — Bend Notch — Khía Định Vị Đường Chấn Chuẩn SOLIDWORKS 2025/2026

- disposition: ADOPT
- upgrade_source: null
- rule: Cắt khía định vị cơ khí trực tiếp tại 2 đầu đường chấn ở trạng thái trải phẳng Flat Pattern (đủ 3 hình học SOLIDWORKS 2025/2026: Triangular W×D, Circular R, Rectangular W×D + nút Collect All Bends) để thợ vận hành máy chấn căn lưỡi dao chuẩn từng milimet.
- source: R62 PDF14 (R82 r_bend_notch_propertymanager.htm)
- trigger: Click "Bend Notch" trên Ribbon Sheet Metal (khả dụng khi mở Tri-View 2D hoặc Flatten).
- preconditions: Sheet-Metal Body có >= 1 đường chấn.
- data_effect: Gắn khía định vị vào Flat-Pattern (chỉ sinh hình học khi trải phẳng để không làm nặng rebuild 3D) và xuất thẳng ra lớp CUT_OUTER của DXF 1:1.
- cancel_or_failure: Esc / Cancel hủy; từ chối kích thước khía lớn hơn 0.4× chiều dài đường chấn.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-corners-etch-tabslot-light"]
- behavior_contract: {"affordances":"Preview khía chữ V/tròn/vuông tại 2 đầu đường chấn ngay trên cửa sổ 2D Flat Pattern.","edge_cases":"Bỏ qua khía tại đầu đường chấn đã có lỗ Corner Relief lớn hơn kích thước khía.","lifecycle":"Edit Feature, Suppress, Undo/Redo, .tcproj, xuất DXF CUT_OUTER.","math_protocol":"Boolean 2D cắt chính xác tại giao điểm đường tâm chấn và biên CUT_OUTER, giữ đường bao kín 1 vòng liên tục (0 cạnh trùng).","parameters_defaults":"NotchType=Triangular (default Width=3.0mm, Depth=2.0mm) | Circular (R=1.5mm) | Rectangular (Width=2.5mm, Depth=2.0mm); ApplyToFlatOnly=ON.","selection_sync":"Click từng đường chấn trên 2D/Bend Table hoặc bấm \"Collect All Bends\"."}
- benchmark_ids: ["GB-SM-10"]

### F07 — Native Laser Etch / Weld Marking (UP-03 Solid Edge)

- disposition: UPGRADE
- upgrade_source: UP-03 (Siemens Solid Edge Native Etch)
- rule: Công cụ chuyên dụng khắc vạch định vị hàn, dấu lắp ráp, tâm lỗ hoặc mã chi tiết chữ đơn nét (Single-Stroke Stick Font) trực tiếp lên mặt tấm tôn (không cần lách bằng Split Line hay Cut 0.01 mm). Giữ nguyên trên cả 3D gấp lẫn 2D trải phẳng (kể cả đi xuyên qua vùng uốn) và xuất thẳng vào lớp "ETCH" (màu Magenta) trong DXF 1:1.
- source: Benchmark UP-03 (Solid Edge Etch) + R63 PDF1 (R88 Retain Scribed Faces)
- trigger: Click "Laser Etch" trên Ribbon Sheet Metal.
- preconditions: Chọn mặt tấm tôn và 1 Sketch 2D (nét hở/kín) hoặc nhập chuỗi mã Part ID / vị trí dấu hàn.
- data_effect: Tạo LaserEtchFeature (non-cutting metadata + 3D/2D projected polylines) gắn vào Sheet-Metal Body.
- cancel_or_failure: Esc / Cancel hủy.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-corners-etch-tabslot-light"]
- behavior_contract: {"affordances":"Preview nét khắc tím Magenta trực tiếp trên mặt tấm tôn (không cắt thủng khối 3D).","edge_cases":"Cảnh báo nếu nét khắc vượt ra ngoài biên tấm tôn (tự cắt gọn theo biên phôi phẳng).","lifecycle":"Edit Feature, Suppress, Undo/Redo, .tcproj, TubeScript laser_etch(...).","math_protocol":"Chiếu và ánh xạ đẳng cự (isometric UV unfold) qua từng mặt phẳng/mặt trụ uốn về tọa độ phẳng 2D <= 0.01 mm; xuất DXF chỉ trên layer ETCH.","parameters_defaults":"Source=Sketch Entities | Part ID Text (Single-Stroke CNC Font, height=6.0mm) | Auto Weld Locator Ticks; TargetSide=Top Face | Bottom Face; LayerName=ETCH.","selection_sync":"Tô nét đứt màu tím Magenta (#C026D3 / #E879F9) đồng bộ trên cả 3D Viewport và 2D Flat Pattern."}
- benchmark_ids: ["GB-SM-10","GB-SM-15"]

### F08 — Tab & Slot Hợp Nhất: Sheet-to-Sheet (SOLIDWORKS) + Tube-to-Sheet Round/SHS/RHS (UP-06)

- disposition: UPGRADE
- upgrade_source: UP-06 (TubeCAD Stage B-4 Tube-to-Sheet Tab & Slot)
- rule: Hỗ trợ trọn vẹn Tab and Slot chuẩn SOLIDWORKS giữa 2 tấm tôn (Group List, Link Groups, Equal Spacing / Spacing Length / Center Align, Start/End Offset, Tab Length/Height/Thickness, Instances to Skip, Tab/Slot Fillet/Chamfer, Slot Clearance) VÀ mở rộng độc quyền TubeCAD cho phép ngàm trực tiếp cánh tôn chấn vào ống tròn / SHS / RHS của TubeFrameAssembly — tự động đồng bộ lỗ cắt vào cả Flat DXF tấm tôn lẫn Straight Notched Tube STEP!
- source: R62 PDF15-17 (R83 r_tab_slot_propertymanager.htm) + Benchmark UP-06
- trigger: Click "Tab & Slot" trên Ribbon Sheet Metal (dùng chung nhân với Stage B-4 tube.tab_and_slot).
- preconditions: Chọn 1 Tab Edge trên Sheet-Metal Body và 1 Slot Face trên Sheet-Metal Body khác hoặc TubeMember (Round/SHS/RHS).
- data_effect: Thêm ngàm lồi (Tab) vào Sheet-Metal Body (hiện ngay trên Flat DXF 1:1) và cắt lỗ mộng (Slot) có khe hở Laser Clearance trên tấm đối diện hoặc ghi TubeSlotCutSpec lên ống TubeFrameAssembly.
- cancel_or_failure: Esc / Cancel hủy; từ chối nếu Tab Edge không tiếp giáp/giao với Slot Face trong dung sai.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-corners-etch-tabslot-light"]
- behavior_contract: {"affordances":"Preview ngàm màu vàng cam cắm khớp vào rãnh trên ống/tấm + thông số khe hở hàn TIG ngay trên 3D.","edge_cases":"Từ chối khi Tab đâm xuyên vào vùng Bend Cylinder hoặc chồng lên lỗ bu-lông sẵn có; bảo toàn bất biến FeatureRegistry == 17 hoặc mở rộng có kiểm soát theo quyết định kiến trúc.","lifecycle":"Edit Feature in-place, Rollback, Undo/Redo, .tcproj v3, xuất đồng bộ trong Unified Shop Pack + TubeScript tab_and_slot(...).","math_protocol":"OCCT 7.9.0: Bảo đảm chiều dài & chiều rộng rãnh = Tab + 2*Clearance (sai số <= 0.05 mm); trên ống tròn/SHS/RHS sinh TubeSlotCutSpec đồng bộ trải phẳng Laser ống.","parameters_defaults":"Spacing=Equal Spacing (default 3 instances) | Spacing Length | Center Align; Start/EndOffset=15.0mm; TabLength=15.0mm; TabHeight=Up to Surface / Blind 3.0mm; SlotClearance=0.10mm (Laser); TabEdgeTreat=Chamfer 1.0mm; SlotCorner=Fillet 0.5mm; SkipInstances list.","selection_sync":"Slot 1 (xanh dương) = Tab Edge; Slot 2 (tím) = Slot Face (tấm tôn hoặc mặt ống RHS/SHS/Round); hỗ trợ nhiều Group liên kết."}
- benchmark_ids: ["GB-SM-11","GB-SM-15"]

### F09 — Convert to Sheet Metal, Rip, Insert Bends & Recognize & Unfold STEP (UP-04)

- disposition: UPGRADE
- upgrade_source: UP-04 (Ansys SpaceClaim Geometry-First BendGraphUnfolder)
- rule: Hỗ trợ đủ 3 lệnh chuyển đổi chuẩn SOLIDWORKS: (1) Convert to Sheet Metal (khối đặc -> vỏ tôn: chọn Fixed Face, Bend Edges / Collect All Bends, Rip Edges/Sketches tự động, Corner Defaults Butt/Overlap/Underlap, Keep Body), (2) Rip (xẻ đường rách cạnh/góc độc lập 1/2 phía với Gap), (3) Insert Bends (vỏ mỏng có sẵn góc bo -> Sheet Metal) — VÀ nâng cấp nhân hình học thuần "BendGraphUnfolder" (UP-04) tự nhận diện & trải phẳng trực tiếp file .step tôn chấn trung tính nhập ngoài (quét cặp mặt song song cách đều T, nhận diện mặt trụ uốn & tự cắt chu trình thành đường Rip hợp lệ)!
- source: R62 PDF18-22 (R84/R85/R86) + Benchmark UP-04
- trigger: Click "Convert to Sheet Metal", "Recognize STEP" hoặc "Insert Bends / Rip" trên nhóm BASE & RULES.
- preconditions: Có >= 1 Solid Body (tạo nội bộ hoặc Import STEP).
- data_effect: Chuyển đổi khối đặc/STEP thành SheetMetalBody hoàn chỉnh có Bend Tree & Flat Pattern sống (tùy chọn Keep Body giữ nguyên khối gốc).
- cancel_or_failure: Esc / Cancel hủy; nếu file STEP có bề dày biến thiên vượt dung sai (> ±0.05 mm) hoặc mặt cong tự do không khai triển được -> tô đỏ đúng các mặt lỗi và giải thích rõ.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-convert-rip-step-unfold-dark"]
- behavior_contract: {"affordances":"Tô màu phân vai trực quan (Fixed=Xanh lá, Bends=Cyan, Rips=Cam nét đứt), callout pill trên từng góc, banner xác nhận \"Uniform wall T ± delta · Spanning tree valid\".","edge_cases":"Từ chối sạch khối đúc biến thiên bề dày (ERR_NON_UNIFORM_THICKNESS) hoặc hình hộp kín không chọn Rip (tự đề xuất 4 cạnh Rip tối ưu thay vì treo).","lifecycle":"Edit Feature in-place (đổi Fixed Face / Bend <-> Rip / Rule), Undo/Redo, .tcproj, TubeScript unfold_step(...) trên Desktop & WASM.","math_protocol":"OCCT 7.9.0 + BendGraphUnfolder: Xây đồ thị kề giữa các cặp mặt phẳng song song (khoảng cách d = T ± 0.02 mm, pháp tuyến ngược nhau) nối bởi mặt trụ đồng trục (R_out - R_in = T ± 0.02 mm); tìm cây khung tối ưu (Spanning Tree) từ Fixed Face, tự đánh dấu cạnh thừa chu trình thành Rip; kiểm nghiệm sai số độ dày & diện tích trải phẳng <= 0.01 mm.","parameters_defaults":"Mode=Auto STEP Unfold (UP-04) | Convert Solid | Rip; Thickness=Auto-detected (STEP) hoặc theo Shop Rule; CornerDefault=Open Butt (Gap=0.50mm) | Overlap | Underlap; KeepOriginalBody=OFF; ShowCallouts=ON.","selection_sync":"Click Fixed Face (tô xanh lá); chế độ Auto STEP Unfold tự tô xanh cyan toàn bộ Bend Cylinders và nét đứt cam toàn bộ Rip Seams kèm nhãn callout trên 3D (click vào từng cạnh cho phép đổi qua lại Bend <-> Rip)."}
- benchmark_ids: ["GB-SM-12","GB-SM-NEG-06"]

### F10 — Unfold / Fold Feature Pair & No Bends

- disposition: ADOPT
- upgrade_source: null
- rule: Cặp lệnh tham số trên Feature History "Unfold" (chọn Fixed Face + Bends to Unfold / Collect All Bends) để trải tạm các đường chấn được chọn, vẽ cắt lỗ/khắc Etch xuyên qua vùng uốn, rồi dùng "Fold" gập trả lại thành 3D chính xác; kèm lệnh "No Bends" lùi tạm cây lịch sử về trước các đường chấn để chỉnh sửa gốc.
- source: R62 PDF23 (R87 t_Flattening_Sheet_Metal_Bends.htm) + R63 PDF8-9 (R92 c_No_Bends.htm)
- trigger: Click "Unfold / Fold" hoặc "Flatten / No Bends" trên Ribbon.
- preconditions: Sheet-Metal Body có >= 1 đường chấn (Fold yêu cầu đã có feature Unfold phía trên).
- data_effect: Ghi UnfoldFeature / FoldFeature trực tiếp vào cây tham số (khác với trạng thái xem tạm Flatten/Tri-View).
- cancel_or_failure: Esc / Cancel hủy.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-corners-etch-tabslot-light","v2-convert-rip-step-unfold-dark"]
- behavior_contract: {"affordances":"Highlight mặt trụ uốn đang chọn màu cyan; chuyển đổi mượt giữa trạng thái gập và trải tạm.","edge_cases":"Cảnh báo nếu người dùng quên thêm Fold tương ứng trước khi xuất 3D STEP lắp ghép.","lifecycle":"Nằm chính thức trong Feature History, hỗ trợ Rollback, Suppress, Undo/Redo, .tcproj.","math_protocol":"Biến đổi ngược/xuôi chính xác qua BendNode neutral arc mapping giữ nguyên mọi cut/etch feature nằm giữa cặp Unfold -> Fold.","parameters_defaults":"FixedFace=Auto Base Face, BendsToUnfold=Selected / Collect All Bends.","selection_sync":"Click Fixed Face + click từng mặt trụ chấn (hoặc Collect All Bends) dạng Selection Chips."}
- benchmark_ids: ["GB-SM-10"]


## Data

### D01 — CornerAndCutSpecs

- meaning: Tham số ClosedCorner, WeldedCorner, BreakCorner, CornerRelief (gồm BendBulge), NormalCut, BendNotch và LaserEtch
- source: TubeCAD.Model::SheetCornerCutFeatures
- units: mm / deg
- direction: read/write
- validity: finite, non-negative gap/radius

### D02 — TubeSheetTabSlotSpec

- meaning: Liên kết Tab & Slot hai miền (sheetBodyId, tabEdgeRef, targetId [sheet hoặc tubeMemberId], count, tabL, tabH, clearanceMm)
- source: TubeCAD.Model + TubeCAD.TubeCore
- units: mm
- direction: read/write
- validity: clearanceMm >= 0.05

### D03 — StepBendGraphResult

- meaning: Đồ thị mặt song song & cầu trụ uốn từ BendGraphUnfolder (detectedThicknessMm, thicknessSpreadMm, fixedFaceIdx, bendEdges[], ripEdges[], valid)
- source: TubeCAD.SheetMetalCore::BendGraphUnfolder
- units: mm
- direction: read
- validity: thicknessSpreadMm <= 0.05


## Navigation

### N01 — Ribbon Corners/Cuts -> FloatingCommandCard

- rule: Mở thẻ lệnh gọn cạnh Sidebar, tự ẩn trường nâng cao (Progressive Disclosure) không gây thanh cuộn ở 1366x768.
- destination: FloatingCommandCard
- return_context: Sheet Metal Tab
- cancel: Esc / ✕

### N02 — Import STEP -> Recognize STEP -> Live Tri-View

- rule: Sau khi nhấn OK ở Recognize STEP, có nút 1-click mở ngay Simultaneous Tri-View kiểm tra 2D Flat Pattern & Bend Table.
- destination: INS-SW-12 Tri-View
- return_context: Sheet Metal Tab
- cancel: Esc


## Acceptance

### AC01 — 

- rule: Closed Corner đóng khít góc 90° và góc nghiêng 115° (Butt/Overlap/Underlap); Corner Relief & Bend Bulge tạo rãnh thoát đạt chuẩn >= T+R.
- expected: 0 lỗi self-intersection khi trải phẳng.

### AC02 — 

- rule: Laser Etch hiển thị nét tím Magenta trên 3D & 2D và xuất đúng lớp ETCH trong DXF; Bend Notch tạo khía V/Tròn/Vuông trên 2D Flat Pattern.
- expected: DXF tách lớp chuẩn 100%, không cắt nhầm nét Etch vào CUT_OUTER.

### AC03 — 

- rule: Tab & Slot nối cánh tôn chấn với ống RHS 60x40x3 đạt sai số khe hở <= ±0.05 mm; Recognize & Unfold STEP trải phẳng đúng hộp 4 cánh nhập từ .step trung tính.
- expected: Tự nhận diện đúng 4 bends + 4 rips với sai số bề dày <= 0.01 mm.


## Open dependencies

- DECISION GATE Q3: Xác nhận hợp nhất lệnh "Tab & Slot" giữa Sheet Metal và Tube & Weldments dùng chung 1 nhân (hỗ trợ cả Sheet↔Sheet lẫn Sheet↔Tube Round/SHS/RHS) và thống nhất cách giữ/nâng ngưỡng FeatureRegistry (hiện đang là 17).

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
