# INS-SF-02 / B01 — Sub-D Modeling: Edit Cage, Topo Ops, Crease, Symmetry & Pin/Flange

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-edit-cage-triad-crease-light, v2-hybrid-pin-freepull-flange-dark
- functions: F01, F02, F03, F04, F05, F06, F07, F08
- data: D01, D02, D03
- navigation: N01
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SF-02-B01: duyệt

## Functions

### F01 — Edit Cage & SubDTriadGizmo (4/5/6/7, Normal/World/Slide [W], mm Input, [A] Additive, [Shift] Relax, [G] Magnet)

- disposition: UPGRADE
- upgrade_source: UP-SF-03 (Fusion Edit Form + Maya Quad Draw Relax + Plasticity Direct UX + SubDFastTessellator < 4 ms)
- rule: Công cụ mặc định trong SubDEditMode: lọc nhanh 4=Any / 5=V / 6=E / 7=F, Double-Click Loop/Ring, Alt+Wheel Soft Selection, SubDTriadGizmo 3 hệ trục Normal / World / Slide [W] kèm ô gõ số mm cạnh con trỏ, giữ [A]+Drag Extrude / [A]+Click Insert Loop, giữ [Shift]+Drag Paint Relax, [G] Snap-to-Scan Magnet, cập nhật <4 ms (>=60 FPS) + kiểm lật mặt 1-ring <2 ms.
- source: R102 tr.12-13, 17-22, 24-27, 29-30, 37, 77 + SPEC_SURFACE_SUBD_INSPIRE §4.2 F01 (UP-SF-03)
- trigger: Tự động bật khi vào SubDEditMode hoặc click Hero #5 Edit Cage.
- preconditions: Đang trong SubDEditMode có >=1 mặt SubDCage.
- data_effect: Cập nhật tọa độ đỉnh/topo SubDCage qua SubDFastTessellator (<4 ms) và đẩy 1 bước Local Cage Undo khi nhả chuột / Enter.
- cancel_or_failure: Esc nấc 1 hủy kéo trả tọa độ cũ; đảo pháp tuyến 1-ring tô đỏ chói ngay trong khung hình (ERR_SUBD_SELF_INTERSECT nếu Finish).
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-edit-cage-triad-crease-light"]
- step_by_step_workflow: ["1. Vào SubDEditMode -> Edit Cage tự kích hoạt; SubDCagePicker khóa 100% thực thể nền (Scan/Datum/B-Rep/Tube).","2. Nhấn 4/5/6/7 lọc Any/V/E/F, Double-Click chọn Loop/Ring, Alt+Wheel chỉnh bán kính Soft Selection.","3. Nhấn W xoay vòng hệ trục Triad (Normal / World / Slide), kéo mũi tên/cung xoay hoặc gõ trực tiếp số mm (vd +12.50) + Enter.","4. Giữ A+Drag để Extrude (bóng ghost vàng), A+Click cạnh để Insert Loop, Shift+Drag để Paint Relax, G bật/tắt Snap Magnet.","5. Nhả chuột/Enter ghi 1 Local Cage Undo; Esc hủy kéo hoặc bỏ chọn (không thoát SubDEditMode)."]
- behavior_contract: {"affordances":"Triad 3 trục RGB + huy hiệu N/W/S, ô nhập mm nổi sát con trỏ, bóng ghost vàng [A] Additive, mặt gập 1-ring tô đỏ tức thì.","edge_cases":"Cấm dùng Alt+Drag (đụng Alt+LMB) và 1/2/3 (view); kẹp mềm đỉnh trục khi Symmetry ON; pass-through số/IME trong spinbox.","lifecycle":"Mỗi lần nhả chuột/Enter ghi 1 Local Cage Undo (<5 ms); chốt 1 Atomic QUndoCommand khi Finish; toán tử L1 đồng bộ Desktop <-> WASM.","math_protocol":"SubDFastTessellator dùng pre-baked OpenSubdiv::Far::LimitStencilTable (4x4/quad) cập nhật <4 ms (cứng <8 ms, sai số <=1e-6 mm vs Bfr); kiểm 1-ring <2 ms.","parameters_defaults":"selectFilter=Any(4), triadFrame=Normal (Normal|World|Slide), softSelR=40 mm, magnet=OFF (Closest|NormalRay), relaxStrength=0.35.","selection_sync":"Status Bar đếm phần tử chọn live; đồng bộ 2 chiều với Live Symmetry [M]."}
- benchmark_ids: ["GB-SF-02","GB-SF-NEG-03","GB-SF-NEG-04"]

### F02 — Quad Draw (Draw Quads, Paint Faces, Wrap Around Trên Scan & Ống Khung)

- disposition: UPGRADE
- upgrade_source: UP-SF-03, UP-SF-11 (Maya Quad Draw + TubeCAD ScanBvh 0.005 ms + Wrap Around TubeFrame + Pin/Free-Pull Tag)
- rule: Vẽ quad thủ công trực tiếp trên bề mặt ScanBvh (0.005 ms/ray) với 3 chế độ (Draw Quads 4 chấm, Paint Faces quét dải dọc gân, Wrap Around bọc ống khung/hốc bánh có offset +mm), tự bật Snap Magnet & Reference Mesh Push Back, cho phép gắn ngay tag Normal / Pin (tím) / Free-Pull cho mặt mới.
- source: R102 tr.88, 98-99, 109-114 (Draw Edges, Paint Faces, Wrap Around, Paint Relax) + SPEC_SURFACE_SUBD_INSPIRE §4.2 F02
- trigger: Click Hero #6 Quad Draw trong SubDEditMode.
- preconditions: Đang trong SubDEditMode (có Scan ROI hoặc mặt phẳng làm việc).
- data_effect: Chèn mặt quad mới (CCW khớp pháp tuyến scan, incidentFaces <= 2) vào SubDCage hiện hành, tự hàn cạnh biên kề trong 10 px.
- cancel_or_failure: Cấm nối vào cạnh nội bộ đã có 2 mặt (tô đỏ chống non-manifold); Esc nấc 1 xóa chấm lẻ, nấc 2 về SubDEditIdle.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-edit-cage-triad-crease-light"]
- step_by_step_workflow: ["1. Bấm Hero #6 Quad Draw (SubDCagePicker mở SubD T2-T3 + Scan T5; Snap Magnet & PushBack tự bật ON).","2. Chọn chế độ: Draw Quads (chấm 4 điểm xanh lá -> click bóng cyan đóng mặt), Paint Faces (quét cọ dải quad), hoặc Wrap Around (bọc ống khung +offset).","3. Giữ Shift+Quét để Paint Relax ngay trên mặt scan; chọn tag Normal / Pin / Free-Pull cho vùng vừa vẽ.","4. Esc nấc 1 xóa điểm lẻ, nấc 2 về SubDEditIdle."]
- behavior_contract: {"affordances":"Chấm xanh lá 6 px trên scan, bóng preview quad cyan bán trong suốt, vòng cọ Paint Faces, lưới ống Wrap Around với PushBack ON.","edge_cases":"Từ chối tạo cạnh non-manifold (>2 faces); không copy mesh 10M tris (INFO_SCAN_LOD_ACTIVE); tự fallback vẽ trên mặt phẳng làm việc khi chưa có scan.","lifecycle":"Local Cage Undo từng quad/dải; đồng bộ Live Symmetry [M]; toán tử L1 chạy cả Desktop & WASM.","math_protocol":"Layer 1 SubDTopologyOps + ScanBvh::raycast (0.005 ms/ray); ép thứ tự đỉnh CCW trùng pháp tuyến scan, bất biến incidentFaces <= 2, <16 ms.","parameters_defaults":"mode=DrawQuads (DrawQuads|PaintFaces|WrapAround), snapMode=ClosestPoint, surfaceOffsetMm=0.0, paintStripWidthMm=20.0, wrapRadial=8, wrapLength=6, newFaceZoneTag=Normal.","selection_sync":"Nối chung vào SubDCage đang mở (cập nhật Header Pill Quad count); auto-weld đỉnh/cạnh biên hở trong 10 px (<=1.5 mm)."}
- benchmark_ids: ["GB-SF-01","GB-SF-02","GB-SF-08"]

### F03 — Loop / Knife (Insert Edge Loop 50% Snap, Offset Loop, Knife Split, Chamfer Edge)

- disposition: ADOPT
- upgrade_source: Power Surfacing v4 Topo Ops + 50% Midpoint Snap & Preserve Curvature ON
- rule: Gom 4 phép chia lưới topo vào nút #7 Loop / Knife: Insert Edge Loop (tự bắt trung điểm 50% trong ±3% + Preserve Curvature ON theo OpenSubdiv limit), Offset Loop (2 vòng support loops song song), Knife Split (cắt tự do qua đỉnh/cạnh/mặt) và Chamfer Edge (vát cạnh giữ quad).
- source: R102 tr.39-40, 43, 51 (Insert Loops, Offset Loops, Chamfer, Insert Edges) + SPEC_SURFACE_SUBD_INSPIRE §4.2 F03
- trigger: Click nút #7 Loop / Knife hoặc nhấn nhanh A + Click Edge ngay trong Edit Cage.
- preconditions: Đang trong SubDEditMode có >=1 mặt SubDCage.
- data_effect: Chia thêm vòng cạnh/mặt mới, tự kế thừa faceBoundaryGroup, edgeBoundaryTag và nội suy edgeCreases sang cạnh con.
- cancel_or_failure: Offset/Chamfer vượt nửa cạnh kề tự kẹp mềm 0.45*minAdjEdgeLen chống đảo mặt 1-ring; đường Knife tự cắt bị từ chối.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-edit-cage-triad-crease-light"]
- step_by_step_workflow: ["1. Click Loop / Knife (hoặc giữ A rà vào cạnh trong Edit Cage).","2. Insert Loop: rà chuột xem vòng vàng, bắt mốc xanh lá 50%, click chèn (hỗ trợ Segments 1..5 & Pinch).","3. Offset Loop / Knife Split / Chamfer Edge: chọn cạnh hoặc chấm điểm cắt, xem trước <16 ms và nhấn Enter để chốt.","4. Ghi 1 bước Local Cage Undo; Esc hủy đường cắt hoặc thoát về SubDEditIdle."]
- behavior_contract: {"affordances":"Vòng preview màu vàng cam #D97706/#FBBF24, nhãn tỷ lệ % đổi xanh lá khi bắt 50%, chấm cam tại đỉnh Knife.","edge_cases":"Kẹp mềm chống lật mặt cho Offset/Chamfer; gắn cảnh báo nhẹ trong [T] nếu Knife tạm sinh N-gon >4 cạnh.","lifecycle":"Local Cage Undo; đồng bộ Live Symmetry [M]; 100% Layer 1 Desktop + WASM (TubeScript subd_insert_loop/chamfer).","math_protocol":"Layer 1 SubDTopologyOps: kế thừa boundaryGroup/tag/crease, bù độ võng Catmull-Clark khi Preserve Curvature ON, bảo toàn nonManifold == 0, <16 ms.","parameters_defaults":"mode=InsertLoop (InsertLoop|OffsetLoop|Knife|Chamfer), segments=1, slideRatio=0.50 (snap 47..53%), preserveCurvature=true, offsetDistMm=5.0, chamferWidthMm=3.0.","selection_sync":"Hỗ trợ pre-select cạnh (Offset/Chamfer) hoặc hover-click trực tiếp; tự chọn sẵn vòng cạnh mới sau khi chèn."}
- benchmark_ids: ["GB-SF-02","GB-SF-03"]

### F04 — Bridge / Fill [B] (Contextual Bridge, Quad/Smart Fill, Merge/Sew, Del vs Dissolve, RMB Subdiv/Flip)

- disposition: UPGRADE
- upgrade_source: UP-SF-03 (Hợp nhất 5 lệnh nối/vá rời thành 1 nút ngữ cảnh [B] + Ctrl+Del Dissolve)
- rule: Tự suy luận ngữ cảnh từ đối tượng chọn khi bấm [B] hoặc nút #8 Bridge / Fill: 2 biên hở/2 mặt -> Bridge (Segments/Tension/Untwist); vòng lỗ chẵn -> Quad Fill; lỗ lẻ/góc -> Smart Fill; đỉnh/cạnh sát nhau -> Merge/Sew. Gắn cứng Del = Xóa mở lỗ, Ctrl+Del = Dissolve giữ kín lưới, RMB = Subdivide Selection / Flip Normals.
- source: R102 tr.44-50, 71-72, 76, 113 + SPEC_SURFACE_SUBD_INSPIRE §4.2 F04 (UP-SF-03)
- trigger: Nhấn [B], click nút #8 Bridge / Fill, bấm Del / Ctrl+Del, hoặc RMB context menu.
- preconditions: Đang trong SubDEditMode có selection phù hợp.
- data_effect: Tạo cầu nối/mảng vá giữ đồng nhất pháp tuyến CCW và nonManifold == 0; cập nhật số Quad Header Pill.
- cancel_or_failure: Bridge xoắn hiện cảnh báo cam kèm 1-click Untwist/Flip; Dissolve cạnh biên hở bị chặn an toàn.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-edit-cage-triad-crease-light"]
- step_by_step_workflow: ["1. Chọn 2 biên hở (Bridge), 1 vòng lỗ (Quad/Smart Fill), hoặc >=2 đỉnh gần nhau (Merge/Sew), rồi nhấn [B] hoặc nút #8.","2. Chỉnh Bridge Segments (1..12) / Tension (-1..+1) / Flip Bridge nếu cần trên Card gọn.","3. Dùng Del để xóa tạo lỗ, Ctrl+Del để Dissolve giữ kín lưới, RMB để Subdivide Selection hoặc Flip Normals.","4. Xem trước <16 ms -> Enter chốt 1 Local Cage Undo; Esc hủy sạch."]
- behavior_contract: {"affordances":"Preview cầu/mảng vá xanh cyan bán trong suốt, đường dẫn hướng Bridge xanh lá (đổi cam nếu xoắn), nhãn đếm cạnh hai bờ.","edge_cases":"Bridge lệch số cạnh tự chèn vòng chuyển tiếp quad hoặc nhắc cân bằng; chặn Dissolve làm thủng biên hở.","lifecycle":"Local Cage Undo; đồng bộ Live Symmetry [M]; 100% Layer 1 Desktop + WASM.","math_protocol":"Layer 1 SubDTopologyOps (9 toán tử): căn CCW đồng nhất hai bờ nối, kiểm nonManifoldEdgeCount == 0 trước commit.","parameters_defaults":"bridgeSegments=2 [1..16], bridgeTension=0.0 [-1..+1], mergeMode=Center (Center|First|Last), sewTolMm=2.0.","selection_sync":"Tự động phân loại 1 trong 4 mode từ selection (vẫn có segmented switcher ép mode); cập nhật Header Quad count."}
- benchmark_ids: ["GB-SF-01","GB-SF-NEG-03"]

### F05 — Return Flange (Gấp Mép Viền Hở 15–25 mm Gắn Tag TopoRole::SubDFlange)

- disposition: UPGRADE
- upgrade_source: UP-SF-10 (Automotive Body-in-White Return Flange 1-Click + Draft-Safe + TopoRole::SubDFlange)
- rule: Tạo gờ gấp mép lắp ghép 15–25 mm (mặc định 20.0 mm, 90° gập vào trong, Bend Crease 60% chống nứt sợi carbon) dọc chuỗi cạnh biên hở cong 3D chỉ trong 1 click, có tùy chọn Draft-Safe Alignment (+Z) và gắn cứng thẻ TopoRole::SubDFlange bền vững qua Thicken + OcctPatchPacking -> TopoRef v2.
- source: R102 tr.37, 59, 76, 78 (Extrude, Boundary, Normal Push, Extend) + SPEC_SURFACE_SUBD_INSPIRE §4.2 F05 (UP-SF-10)
- trigger: Chọn chuỗi cạnh biên hở (Double-Click biên) rồi click nút #9 Return Flange.
- preconditions: Đang trong SubDEditMode trên cage có cạnh biên hở (incidentFaces == 1).
- data_effect: Sinh dải mặt gờ quad dọc biên hở, gán userRegionId = kRegionFlange và edgeBoundaryTag dọc cạnh gập.
- cancel_or_failure: Lọc bỏ cạnh nội bộ; kẹp chống tự cắt tại góc cong lõm hẹp (ERR_SUBD_SELF_INTERSECT); báo WARN_DRAFT_UNDERCUT nếu tạo góc âm.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-hybrid-pin-freepull-flange-dark"]
- step_by_step_workflow: ["1. Chọn 1 hoặc nhiều chuỗi cạnh biên hở dọc hốc bánh/nắp capo/fairing rồi click nút #9 Return Flange.","2. Chỉnh Flange Width (20.0 mm), Fold Angle (90.0° Inward + ⇄ Flip), Bend Sharpness (60% mặc định composite) và bật Draft-Safe Alignment (+Z).","3. Xem trước dải gờ màu vàng cam ôm liền đường cong biên 3D (phản hồi live với [K] Keep-Out và Draft Angle).","4. Enter / ✓ Apply ghi 1 Local Cage Undo; Esc hủy sạch."]
- behavior_contract: {"affordances":"Dải gờ preview vàng cam #D97706/#FBBF24, cạnh gập cam đậm, mũi tên kéo mm + ⇄ Flip, badge SubDFlange Tagged.","edge_cases":"Từ chối cạnh nội bộ; góc cong lõm quá hẹp tự thu hẹp hoặc cảnh báo ERR_SUBD_SELF_INTERSECT; nháy WARN_DRAFT_UNDERCUT nếu gập ngược hướng rút khuôn.","lifecycle":"Local Cage Undo; bảo toàn tag SubDFlange xuyên Thicken (composite packedGroup) -> Packing -> TopoRef v2 trong .tcproj v3; đồng bộ Symmetry & WASM.","math_protocol":"Layer 1 SubDTopologyOps::buildReturnFlange: khung trực chuẩn (t, n, b) tại từng đỉnh biên, xoay góc θ quanh t, kẹp chống tự cắt góc lõm, sai số bề rộng sau Limit <= ±0.20 mm.","parameters_defaults":"flangeWidthMm=20.0 [2..100], foldAngleDeg=90.0° [15..165], foldInward=true, bendCreasePercent=60% (6.0), depthSpans=1, draftSafeAlign=false, tagAsSubDFlange=true.","selection_sync":"Chỉ cho pick SubDEdge biên hở (incidentFaces == 1); hiển thị Selection Chip số cạnh & chiều dài cung (14 Edges · 412.6 mm)."}
- benchmark_ids: ["GB-SF-09","GB-SF-10"]

### F06 — Crease Brush [C] (0 / 30 / 60 / 100% Phổ Màu + Auto-Fade Dart Tips 10→3→1→0)

- disposition: UPGRADE
- upgrade_source: UP-SF-04 (OpenSubdiv Semi-Sharp Crease Spectrum + Auto-Fade Dart Tips diệt gãy G¹ = 27.49°)
- rule: Quét trực tiếp độ sắc bán-sắc 0 / 30 / 60 / 100% (sharpness 0..10) bằng cọ [C] (Ctrl+Brush tẩy về 0%) với phổ màu Xanh → Vàng → Cam → Đỏ; bật mặc định Auto-Fade Dart Tips tự phát hiện đầu cụt crease nội bộ (RULE_DART) và vuốt mượt 10→3→1→0 đưa dart maxSmoothG1 <= 1.5° (0 nếp nhăn Parasolid).
- source: R102 tr.22, 41-42 (Edge Weight, Hard Edge, Smooth Edge) + SPEC_SURFACE_SUBD_INSPIRE §4.2 F06 (UP-SF-04)
- trigger: Nhấn [C] hoặc click Hero #10 Crease Brush trong SubDEditMode.
- preconditions: Đang trong SubDEditMode.
- data_effect: Cập nhật map edgeCreases và chạy Auto-Fade Dart Tips theo nét cọ, cập nhật mặt Smooth <16 ms.
- cancel_or_failure: Cạnh biên hở được bảo vệ không tự làm mềm (fadePreserveBoundaryEnds=true); Esc thoát về SubDEditIdle.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-edit-cage-triad-crease-light"]
- step_by_step_workflow: ["1. Nhấn [C] hoặc click Hero #10 Crease Brush để bật lớp phủ phổ màu độ sắc trên tất cả cạnh.","2. Chọn mức 0% / 30% / 60% / 100%, click/Double-Click Loop hoặc giữ LMB quét cọ dọc gân (Ctrl+Brush tẩy 0%).","3. Auto-Fade Dart Tips (ON) đánh dấu chấm chuyển sắc tại đầu cụt nội bộ và tự vuốt 10→3→1→0 (có nút Apply Auto-Fade All).","4. Mỗi nét quét ghi 1 Local Cage Undo; nhấn C hoặc Esc thoát về SubDEditIdle."]
- behavior_contract: {"affordances":"Phổ màu cạnh 0% xám -> 30% xanh lá -> 60% vàng cam -> 100% đỏ đậm, chấm chuyển màu đầu dart, vòng bán kính cọ.","edge_cases":"Không làm mềm đầu gân chạm biên hở; chuỗi chỉ 1 cạnh nội bộ vuốt về 3.0 kèm tooltip thay vì xóa trắng bất ngờ.","lifecycle":"Lưu edgeCreases + autoFadeDartTips trong .tcproj v3; Local Cage Undo mỗi nét; đồng bộ Symmetry & WASM.","math_protocol":"Layer 1 SubDCage::setEdgeCrease + SubDTopologyOps::autoFadeDartTips: nhận diện RULE_DART nội bộ, vuốt 10→3→1→0 trên chuỗi >=3 cạnh -> dart maxSmoothG1 <= 1.5°, maxDev <= 0.02 mm, 0 cạnh 6-pole STEP.","parameters_defaults":"targetCreasePercent=60% (0|30|60|100% <-> sharpness 0..10), brushRadiusPx=18, autoFadeDartTips=true, fadeProfile={3.0, 1.0, 0.0}, fadePreserveBoundaryEnds=true.","selection_sync":"Pre-select cạnh -> đổi preset áp ngay; không selection -> rà chuột highlight SubDEdge (T3) để quét."}
- benchmark_ids: ["GB-SF-03"]

### F07 — Live Symmetry [M] (Bám ICP Symmetry Plane, Auto-Weld <= 0.5 mm, Khóa G¹ <= 0.1°)

- disposition: UPGRADE
- upgrade_source: UP-SF-07 (Fusion Symmetry + TubeCAD ScanAlignment ICP + Auto-Weld & G¹ Centerline Lock)
- rule: Đối xứng thời gian thực [M] tự liên kết với ICP_SymPlane từ ScanAlignment (hoặc Plane YZ/DatumPlane); hỗ trợ Mirror Duplicate (UC2/UC3) & Internal Symmetry (UC1); tự hàn đỉnh trục |d| <= 0.5 mm về d=0 (WARN_SYMMETRY_WELDED), kẹp mềm không cho kéo xuyên trục và khóa tiếp tuyến ngang trục G¹ <= 0.1°.
- source: R102 tr.57-58 (Mirror: Toggle, Unify, On Mirror, Edit Plane) + SPEC_SURFACE_SUBD_INSPIRE §4.2 F07 (UP-SF-07, RT-02)
- trigger: Nhấn [M] hoặc click nút #11 Live Symmetry trong SubDEditMode.
- preconditions: Đang trong SubDEditMode.
- data_effect: Phản chiếu live <4 ms mọi phép chỉnh sửa sang nửa đối xứng, hàn mép trục (|x| <= 1e-6 mm) và khóa G¹.
- cancel_or_failure: Tắt Symmetry chọn KeepBothHalves giữ cả 2 nửa độc lập để tạo chi tiết bất đối xứng (vd hốc ống xả phải).
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v1-edit-cage-triad-crease-light"]
- step_by_step_workflow: ["1. Nhấn [M] hoặc click Live Symmetry mở Card cấu hình.","2. Xác nhận Symmetry Plane (mặc định ICP_SymPlane hoặc YZ), chọn Mirror Duplicate hoặc Internal Symmetry, Centerline Weld Tol 0.50 mm, Lock G¹ ON.","3. Viewport hiện đường seam xanh lá đậm + mặt phẳng mờ và tự hàn các đỉnh |d|<=0.5 mm (báo WARN_SYMMETRY_WELDED); Header Pill bật badge SYM.","4. Mọi thao tác Edit/QuadDraw/Loop/Bridge/Flange/Crease/ShrinkWrap tự đồng bộ 2 bên; tắt Symmetry chọn KeepBothHalves."]
- behavior_contract: {"affordances":"Đường seam xanh lá #059669/#34D399 ôm mặt giới hạn, mặt phẳng mờ alpha 0.08, badge SYM tương phản cao trên Header Pill.","edge_cases":"Kéo đỉnh trục băng qua mặt phẳng bị kẹp mềm về d=0 (chống đồng hồ cát RT-02); đỉnh >0.5 mm không bị hút nhầm; lệch >5 mm gợi ý Symmetrize L→R.","lifecycle":"Lưu SymmetrySpec trong .tcproj v3; bật/tắt & hàn ghi 1 Local Cage Undo; hỗ trợ đầy đủ Desktop & WASM.","math_protocol":"Layer 1 SubDSymmetryOps: chiếu đỉnh |d|<=weldTol đạt |d|<=1e-6 mm, phản chiếu cặp 1-ring khóa G¹ <= 0.1°, sau Convert freeEdges == 0.","parameters_defaults":"symmetryEnabled=false ([M]), planeRef=AutoIcpOrYZ, mode=AutoDetect (MirrorDuplicate|InternalSymmetry), weldToleranceMm=0.50, lockG1Tangent=true, softClampCenterline=true.","selection_sync":"Highlight 2 bên (chính xanh dương, phản chiếu xanh lá nhạt); chip Plane đồng bộ Zone A."}
- benchmark_ids: ["GB-SF-04"]

### F08 — Flatten / Pin / CAD Match (Card 3 Tab: SubDFlatPad <=0.01 mm, Pin Tím vs Free-Pull, G0/G1 Match + Knit)

- disposition: UPGRADE
- upgrade_source: UP-SF-08, UP-SF-11 (Widebody Hybrid Pin/Free-Pull + SubDFlatPad TopoRef v2 + G0/G1 CAD Match)
- rule: Hợp nhất 3 công cụ ràng buộc hình học vào 1 Floating Card 3 tab: Tab 1 Flatten ép cụm mặt phẳng <= 0.01 mm gắn TopoRole::SubDFlatPad sống xuyên Thicken/Packing; Tab 2 Pin (đỉnh tím ω=2.0 bám thân zin) vs Free-Pull (vòng cyan ω=0.0 miễn Shrink Wrap cho widebody +60 mm); Tab 3 CAD Match khóa biên Sub-D khớp BRepEdge/Face (G0 <= 0.05 mm, G1 <= 1.0°) + tùy chọn Delete & Knit.
- source: R102 tr.15, 31, 59, 60-67, 70, 88, 99, 109 + SPEC_SURFACE_SUBD_INSPIRE §4.2 F08 (UP-SF-08, UP-SF-11)
- trigger: Click nút #12 Flatten / Pin trong SubDEditMode (tự mở đúng tab theo selection).
- preconditions: Đang trong SubDEditMode; CAD Match yêu cầu có cạnh/mặt B-Rep đích.
- data_effect: Ép phẳng SubDFlatPad, ghi pinnedVertices/freePullVertices trên SubDCage, hoặc giải khớp biên G0/G1 với B-Rep.
- cancel_or_failure: Pin và Free-Pull loại trừ nhau trên cùng đỉnh; Delete & Knit còn khe > sewingTol phát WARN_CAD_MATCH_GAP không ép sinh Solid hỏng.
- gate: DESIGN_REVIEW_PENDING
- variant_ids: ["v2-hybrid-pin-freepull-flange-dark"]
- step_by_step_workflow: ["1. Bấm nút #12 Flatten / Pin mở Card 3 tab [Flatten | Pin / Free-Pull | CAD Match].","2. Tab 1 Flatten: chọn cụm >=2x2 mặt, chọn Best-Fit/XYZ/DatumPlane, giữ Tag as SubDFlatPad ON -> Apply (phẳng <=0.01 mm, tô lam).","3. Tab 2 Pin / Free-Pull (UC3): chọn Pin (tím) cho dải viền ôm thân zin và Free-Pull (cyan) cho vòm hốc bánh kéo phồng +60 mm -> Apply Zone.","4. Tab 3 CAD Match: chọn biên hở Sub-D + cạnh/mặt B-Rep đích (SubDCagePicker khóa 100% Scan nền), chọn G0/G1 + Delete & Knit -> ✓ Match."]
- behavior_contract: {"affordances":"FlatPad ánh lam #0284C7/#38BDF8, đỉnh Pin chấm tím 7 px #9333EA/#C084FC, Free-Pull vòng cyan #0891B2/#22D3EE, CAD Match mũi tên tiếp tuyến xanh lá.","edge_cases":"Cảnh báo khi Flatten 2 mặt đối diện; Pin/Free-Pull tự thay thế nhau; Delete & Knit hở phát WARN_CAD_MATCH_GAP kèm chấm vàng tọa độ khe.","lifecycle":"Lưu đủ 3 loại constraint trong .tcproj v3; SubDFlatPad sống qua Thicken+Packing giữ lỗ M8 ổn định khi kéo cong ±8 mm (0 WARN_MISSING_TOPOREF); Desktop + WASM.","math_protocol":"L1 SubDTopologyOps::flattenToPlane (PCA + 1-ring tangent <=0.01 mm, kRegionFlatPad); L1 pinnedVertices/freePullVertices -> ShrinkWrapSolver ω_i; L2 OcctCadBoundaryMatcher SparseLU (G0<=0.05 mm, G1<=1.0°).","parameters_defaults":"Flatten: BestFit, tagAsSubDFlatPad=true, tol<=0.01 mm; Pin/Free-Pull: pinWeight=2.0, freePullWeight=0.0, transitionRingBlend=1; CAD Match: G1, tangentStrength=1.0, deleteAndKnit=false.","selection_sync":"Pre-select tự chọn đúng tab (Face->Flatten, Border Edge->CAD Match); Tab 3 khóa ScanMeshTriangle chống bấm nhầm scan nền."}
- benchmark_ids: ["GB-SF-05","GB-SF-08"]


## Data

### D01 — SubDCageEditState

- meaning: Trạng thái phiên chỉnh sửa (selectFilter 4/5/6/7, triadFrame N/W/S, softSelR, magnetMode, localUndoStack[100])
- source: TubeCAD.Viewer::SubDTriadGizmo & SubDCore
- units: mm / deg / index
- direction: read/write
- validity: nonManifold == 0, 1-ring flip == 0

### D02 — CreaseAndSymmetryMap

- meaning: Map độ sắc cạnh edgeCreases (0..10, Auto-Fade Dart) và SymmetrySpec (ICP plane, weldTol 0.5 mm, lockG1)
- source: TubeCAD.SubDCore::SubDSymmetryOps
- units: sharpness / mm / deg
- direction: read/write
- validity: 0 <= sharpness <= 10, |x| <= 1e-6 on plane

### D03 — HybridZoneAndFlangeTags

- meaning: Tập đỉnh pinnedVertices (ω=2), freePullVertices (ω=0), composite faceBoundaryGroup (SubDFlatPad / SubDFlange) & CAD Match TopoRef
- source: TubeCAD.SubDCore::SubDCage & OcctCadBoundaryMatcher
- units: mm / deg / bitmask
- direction: read/write
- validity: Pin ∩ FreePull == ∅, FlatPad <= 0.01 mm


## Navigation

### N01 — Edit Cage (Default) <-> Sub-Tools (Quad Draw / Loop / Bridge / Flange / Crease / Symmetry / Flatten-Pin)

- rule: Chuyển 1-click giữa các sub-tool ngay trong SubDEditMode qua Ribbon hoặc phím tắt [C/B/M]; Esc trả về SubDEditIdle mà không thoát phiên.
- destination: SubDSubToolActive <-> SubDEditIdle
- return_context: SubDEditIdle (Edit Cage)
- cancel: Esc 4-tier (never exits SubDEditMode)


## Acceptance

### AC01 — 

- rule: Edit Cage + SubDTriadGizmo (Normal/World/Slide + ô mm + [A] Additive) cập nhật lưới 1,200 quads < 8 ms (mục tiêu < 4 ms) với sai số <= 1e-6 mm.
- expected: Đạt GB-SF-02 và 0 rò phím tắt GB-SF-NEG-04.

### AC02 — 

- rule: Crease Brush Auto-Fade Dart Tips đạt dart maxSmoothG1 <= 1.5°; Live Symmetry đạt |x|<=1e-6 mm, G¹<=0.1°, freeEdges==0.
- expected: Đạt GB-SF-03 và GB-SF-04.

### AC03 — 

- rule: Widebody Pin (tím) vs Free-Pull (cyan) + Return Flange 20 mm + SubDFlatPad <= 0.01 mm hiển thị rõ ràng Dual-Theme và bảo toàn TopoRef v2.
- expected: Đạt GB-SF-05, GB-SF-08, GB-SF-09.


## Open dependencies

- PENDING USER REVIEW (chưa freeze B01): Mời kiểm duyệt SubDTriadGizmo + Crease Brush + Live Symmetry (Photo Booth) và UC3 Widebody Card 3 tab Flatten/Pin/CAD Match + Return Flange 20 mm (Dark Sky).

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
