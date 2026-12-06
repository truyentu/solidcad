# INS-SW-03 / B01 — Direct 3D Picking & Live Shaded Preview: Extrude Contours/Merge/Up-to-Body, Fillet Edge Pick, Hole Wizard & Mirror

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-extrude-contours-merge-uptobody, v2-fillet-3d-edge-tangent, v3-hole-wizard-multi-face, v4-mirror-arbitrary-plane
- functions: F01, F02, F03, F04, F05, F06, F07, F08, F09-EXCLUDED
- data: D01, D02, D03, D04, D05
- navigation: N01, N02, N03, N04
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03, AC04, AC05

## User decisions

- DEC-INS-SW-03-B01: đồng ý thiết kế

## Functions

### F01 — Click Chọn Từng Miền Kín Selected Contours + Kéo Mũi Tên 3D Instant3D + Đùn Tới Thân Ống/Khối (Up to Body)

- rule: ADOPT + ADAPT (manual-text R19): Cho phép click chọn 1 hoặc nhiều miền kín con (Selected Contours) từ một Master Sketch nhiều ô thay vì bắt buộc đùn hết mọi miền; hiển thị mũi tên kéo chiều sâu trực tiếp trong không gian 3D (Instant3D) và bổ sung điều kiện kết thúc 'Up to Surface / Body' để pát đùn ra tự động ôm khít mặt ngoài thân ống Roll Cage hoặc khối 3D đích (có tùy chọn khe hở hàn Weld Clearance).
- source: R09 PDF1 (R19 r_extrude_propertymanager.htm)
- trigger: Mở Extrude / Cut -> click miền kín trên mặt Sketch hoặc kéo mũi tên vàng trên Viewport.
- preconditions: Có Sketch chứa ít nhất 1 miền kín hợp lệ.
- data_effect: Cập nhật danh sách contourIndices, chiều sâu hoặc targetBodyId/targetFaceRef và dựng lại khối Preview 3D mờ ngay lập tức.
- cancel_or_failure: Nếu miền đùn không giao với mặt/khối đích trong chế độ Up to Body, báo rõ lỗi và giữ khối gốc nguyên vẹn.
- gate: ADAPT_APPROVED_CANDIDATE
- variant_ids: ["v1-extrude-contours-merge-uptobody"]

### F02 — Thẻ Extrude / Cut Hoàn Chỉnh (From Offset + End Condition + Merge Result Toggle)

- rule: ADOPT (manual-text R19): Nâng cấp FloatingCommandCard của Extrude: bổ sung 'From: Sketch Plane | Offset', 'End Condition: Blind | Symmetric | Two Sides | Through All | Up to Surface/Body | Up to STL', ô hiển thị 'Selected Contours', và checkbox 'Merge Result' (bật = gộp Boolean Fuse vào khối chạm nhau; tắt = tạo New Body độc lập trong BodyRegistry để tách chi tiết hàn riêng).
- source: R09 PDF1 (R19 r_extrude_propertymanager.htm)
- trigger: Mở lệnh Extrude / Cut.
- preconditions: Có Sketch khả dụng.
- data_effect: Truyền đủ cờ mergeResult, fromOffsetMm, contourIds và upToTarget vào ExtrudeFeature.
- cancel_or_failure: Cancel hoặc Esc xóa sạch preview 3D.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v1-extrude-contours-merge-uptobody"]

### F03 — Interactive 3D Edge Picking + Tangent Propagation + Full Shaded Preview Cho Fillet & Chamfer

- rule: ADOPT (manual-text R20): Cho phép rê chuột (hover cam) và click chọn trực tiếp từng cạnh B-Rep (TopoDS_Edge) trên khối 3D để thêm/bớt vào danh sách bo tròn/vát mép; khi bật 'Tangent Propagation' sẽ tự động gom chuỗi cạnh nối tiếp tuyến G1; hiển thị khối Preview bo/vát thực tế (Full Preview) trước khi bấm OK.
- source: R09 PDF2 (R20 c_fillet_propertymanager.htm)
- trigger: Mở Fillet hoặc Chamfer -> click từng cạnh 3D trên khối Solid.
- preconditions: Có ít nhất 1 Active Solid Body trong cảnh.
- data_effect: Lưu danh sách ổn định std::vector<TopoRef> của các cạnh đã chọn vào FilletFeature / ChamferFeature (allEdges = false).
- cancel_or_failure: Nếu bán kính R quá lớn gây lỗi BRepFilletAPI, hiện cảnh báo 'Radius too large for selected edge' trên thẻ và giữ nguyên các cạnh đã chọn để giảm R ngay tại chỗ.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-fillet-3d-edge-tangent"]

### F04 — Thẻ Fillet / Chamfer Quản Lý Danh Sách Cạnh Đã Chọn (Items to Fillet)

- rule: ADOPT (manual-text R20): Hiển thị danh sách cạnh đang chọn (click lại cạnh hoặc bấm Clear để bỏ chọn), ô nhập Radius / Distance-Angle, checkbox 'Tangent Propagation', 'Full Shaded Preview' và giữ 'All Solid Edges' làm tùy chọn phụ không bật mặc định.
- source: R09 PDF2 (R20 c_fillet_propertymanager.htm)
- trigger: Mở lệnh Fillet hoặc Chamfer từ Tab 3 / bảng phím S.
- preconditions: Có Solid Body.
- data_effect: Cập nhật thông số bo/vát và dựng lại SolidFeaturePreviewOverlay tức thì.
- cancel_or_failure: Esc hủy preview không sửa khối gốc.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-fillet-3d-edge-tangent"]

### F05 — Đặt Đa Điểm Lỗ Trên Mặt Phẳng 3D (Multi-Point Hole Wizard) + Bắt Tâm Cung Tròn + Kiểm Tra Khẩu DIN 3124

- rule: ADOPT + ADAPT (manual-text R21, R22): Click lên bất kỳ mặt phẳng 3D nào của pát để khóa mặt đặt lỗ (tự lấy pháp tuyến đi vào trong khối), sau đó mỗi cú click tiếp theo đặt thêm 1 tâm lỗ (hỗ trợ bắt đồng tâm Concentric khi rê qua mép tai bo tròn và bắt lưới/điểm Sketch), dựng đồng thời toàn bộ khối preview lỗ kèm vòng kiểm tra đầu khẩu cờ-lê DIN 3124 xanh/đỏ.
- source: R09 PDF3 (R21 c_Hole_Wizard_Overview.htm, R22 r_HIDD_DVE_HW_HOLE_SPEC.htm)
- trigger: Tab Positions trong Hole Wizard -> click mặt phẳng 3D -> click chấm N tâm lỗ.
- preconditions: Có mặt phẳng hợp lệ trên Solid Body.
- data_effect: Lưu mảng holeCenters vào một HoleWizardFeature duy nhất thay vì phải lặp lại lệnh N lần.
- cancel_or_failure: Chuột phải vào 1 tâm nháp hoặc bấm Undo-Last-Point để bỏ điểm chấm nhầm mà không mất các tâm khác.
- gate: ADAPT_APPROVED_CANDIDATE
- variant_ids: ["v3-hole-wizard-multi-face"]

### F06 — Thẻ Hole Wizard 2 Tab Chuẩn SolidWorks (1. Type | 2. Positions)

- rule: ADOPT (manual-text R21, R22): Chia rõ 2 bước trên thẻ: Tab '1. Type' chọn kiểu lỗ (Simple, Counterbore, Countersink, Tapped ISO M5..M20) & điều kiện chiều sâu (Blind / Through All); Tab '2. Positions' quản lý mặt phẳng 3D và danh sách N tọa độ tâm lỗ + trạng thái DIN 3124 Wrench Clearance.
- source: R09 PDF3 (R21 c_Hole_Wizard_Overview.htm, R22 r_HIDD_DVE_HW_HOLE_SPEC.htm)
- trigger: Mở lệnh Hole Wizard.
- preconditions: Có Solid Body.
- data_effect: Tạo/cập nhật HoleWizardFeature đa lỗ và xuất đúng đường tròn thông suốt khi sang FlatPlateDxfExporter 1:1.
- cancel_or_failure: Cancel đóng thẻ và ẩn vòng kiểm tra cờ-lê tạm thời.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v3-hole-wizard-multi-face"]

### F07 — Mirror & Pattern 3D Qua Mặt Phẳng Nghiêng / Mặt Khối / Trục Datum Bất Kỳ Có Live Preview

- rule: ADOPT (manual-text R23): Cho phép click chọn trực tiếp bất kỳ Reference Plane nào (Symmetry Plane ICP, 3-Point Plane, Offset/Angle Plane) hoặc mặt phẳng của khối 3D làm mặt gương Mirror (và bất kỳ Datum Axis / cạnh thẳng nào làm trục Linear/Circular Pattern), hiển thị ngay khối đối xứng Preview mờ ở phía bên kia khung xe STL.
- source: R09 PDF4 (R23 t_mirroring_features_general.htm)
- trigger: Mở Mirror / Pattern 3D -> click mặt phẳng Datum/Solid trên Viewport hoặc trên Scene Browser.
- preconditions: Có ít nhất 1 Solid Body và 1 Plane / Planar Face / Axis.
- data_effect: Lưu planeId hoặc TopoRef mặt phẳng/trục vào Pattern3DFeature và sinh khối đối xứng/mảng chuẩn xác (bỏ khóa cứng 0=YZ, 1=XZ, 2=XY).
- cancel_or_failure: Nếu bật Merge Solids mà 2 nửa tách rời không chạm nhau, tự tạo thành 2 Active Bodies độc lập (ví dụ Bracket_LH & Bracket_RH) kèm thông báo rõ.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v4-mirror-arbitrary-plane"]

### F08 — Thẻ Mirror / Pattern 3D Với Ô Chọn Mặt/Trục Trực Tiếp & Tùy Chọn Merge Solids

- rule: ADOPT (manual-text R23): Thay combobox 3 mặt cố định bằng ô Pick 'Mirror Plane / Planar Face' (hoặc 'Pattern Direction Axis'), bộ chọn 'Bodies to Mirror' và checkbox 'Merge Solids' (tắt mặc định khi đối xứng qua mặt giữa xe máy để tạo cặp pát Trái/Phải rời nhau).
- source: R09 PDF4 (R23 t_mirroring_features_general.htm)
- trigger: Mở lệnh Mirror / Pattern 3D.
- preconditions: Có Solid Body.
- data_effect: Ghi đầy đủ tham chiếu mặt/trục vào Pattern3DFeature và tuần tự hóa sạch vào .tcproj v2.
- cancel_or_failure: Cancel xóa khối đối xứng preview.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v4-mirror-arbitrary-plane"]

### F09-EXCLUDED — Danh Mục Chủ Động Loại Bỏ (EXCLUDE) Khỏi Gói INS-SW-03

- rule: EXCLUDE (intentional-difference): Chủ động KHÔNG đưa vào TubeCAD các tùy chọn khuôn đúc/hàng tiêu dùng phức tạp trong các PropertyManager trên: (1) Draft / Draft Outward trong Extrude, (2) Variable Size / Face Fillet / Full Round / Setback Fillet, (3) Cosmetic Thread textures & Pipe Tap standards ngách trong Hole Wizard, (4) Vary Sketch / Geometry Pattern / Table-Driven & Fill Pattern.
- source: R09 PDF1..PDF4 (explicit scope exclusion per selective Inspire strategy)
- gate: EXPLICIT_EXCLUDE


## Data

### D01 — SelectedContourIndices

- meaning: Danh sách chỉ số các miền kín (ClosedProfile) người dùng click chọn trong Sketch để Extrude/Cut (rỗng = mặc định chọn toàn bộ miền kín ngoài cùng như hiện tại để giữ tương thích ngược).
- source: ClosedProfileFinder + ExtrudeFeature
- units: list<int> / profile wire signatures
- direction: read/write (lưu trong .tcproj v2)
- validity: Mỗi miền phải là wire phẳng khép kín không tự cắt.

### D02 — ExtrudeUpToBodyTarget & MergeFlag

- meaning: Tham chiếu khối Solid hoặc thân ống đích (bodyId / tubeId + weldClearanceMm) cho chế độ Up to Surface/Body, cùng cờ boolean mergeResult quyết định Boolean Fuse hay sinh New Body độc lập.
- source: BodyRegistry + TubeFrameController + ExtrudeFeature
- units: ID + mm + bool
- direction: read/write
- validity: weldClearanceMm >= 0.0 mm; khối đích tồn tại và giao với hình lăng trụ quét thử.

### D03 — SelectedEdgeTopoRefs & TangentPropagation

- meaning: Tập các tham chiếu cạnh hình học ổn định (TopoRef: tạo bởi feature gốc + tâm/hướng/chiều dài đặc trưng cạnh) được chọn cho Fillet/Chamfer kèm cờ tự lan tiếp tuyến G1.
- source: SolidEdgePicker (VTK/OCCT ray/frustum edge pick) -> FilletFeature / ChamferFeature
- units: vector<TopoRef> + bool
- direction: read/write (lưu trong .tcproj v2)
- validity: Tối thiểu 1 cạnh hợp lệ khi allEdges == false; bán kính R > 0.05 mm.

### D04 — MultiHolePlacementSet

- meaning: Mặt phẳng cơ sở TopoRef cộng danh sách N điểm tâm lỗ 2D/3D đặt trong một lệnh Hole Wizard duy nhất và kết quả kiểm tra va chạm đầu khẩu DIN 3124 cho từng lỗ.
- source: SolidRaycastHelper + HoleWizardFeature + VirtualWrenchClearanceChecker
- units: TopoRef + vector<gp_Pnt> (mm)
- direction: read/write
- validity: N >= 1, khoảng cách giữa 2 tâm lỗ >= đường kính lỗ ngoài (tránh giao nhau suy biến).

### D05 — ArbitraryMirrorFrameOrAxis

- meaning: Tham chiếu mặt phẳng đối xứng tổng quát (ReferencePlane ID hoặc Planar Face TopoRef -> gp_Ax2) hay trục mảng (DatumAxis ID / Linear Edge TopoRef -> gp_Ax1) thay thế chỉ số 0/1/2 cứng.
- source: PartDocument Datums + BodyRegistry + Pattern3DFeature
- units: Origin (mm) + unit direction vector
- direction: read/write (tương thích ngược với axisIndex 0/1/2 cũ trong .tcproj)
- validity: |Normal| = 1.


## Navigation

### N01 — Master Sketch -> Click Từng Miền Selected Contours -> Kéo Mũi Tên 3D / Chọn Khối Đích -> Nhấn D Chốt Lệnh

- rule: Khi mở Extrude trên một Sketch có nhiều miền kín, click vào miền nào tô sáng miền đó và dựng ngay khối Preview; có thể tái sử dụng cùng một Master Sketch cho nhiều lệnh Extrude/Cut kế tiếp nhau giống hệt SolidWorks.
- destination: Tạo Boss/Cut Feature mới và giữ Master Sketch có thể bật lại trong cây
- return_context: Thoát về Tab 3. 3D Part với khối mới được chọn.
- cancellation: Esc hoặc Cancel hủy preview.

### N02 — Fillet / Chamfer -> Hover Cam & Click Từng Cạnh 3D Trên Khối -> Full Preview -> OK

- rule: Mở Fillet/Chamfer tự động bật bộ lọc bắt cạnh 3D (ưu tiên Edge trên Solid hơn mặt và lưới STL); click lần 1 chọn cạnh, click lại cạnh đã sáng xanh để bỏ chọn; khối Preview cập nhật ngay sau mỗi cú click.
- destination: Ghi FilletFeature / ChamferFeature chọn lọc cạnh vào PartDocument
- return_context: Trả bộ lọc chọn của Viewport về chế độ mặc định.
- cancellation: Esc hoặc Cancel khôi phục hiển thị khối sắc cạnh ban đầu.

### N03 — Hole Wizard Tab 1 (Type) <-> Tab 2 (Positions: Click Mặt 3D Rồi Chấm Nhiều Tâm Lỗ)

- rule: Chọn thông số lỗ ở Tab 1 (hoặc đổi bất kỳ lúc nào), sang Tab 2 click mặt phẳng đặt lỗ lần đầu rồi chấm liên tiếp N vị trí tâm lỗ (rê gần cung tròn tự bắt tâm Concentric); bấm OK khoan toàn bộ N lỗ trong 1 lần.
- destination: Sinh 1 HoleWizardFeature chứa N lỗ
- return_context: Cập nhật hiển thị vòng kiểm tra cờ-lê nếu người dùng ghim DFM.
- cancellation: Esc hủy toàn bộ lỗ nháp chưa chốt.

### N04 — Mirror / Pattern 3D -> Click Chọn Symmetry Plane / 3-Point Plane Trên Viewport Hoặc Cây -> Xem Preview -> OK

- rule: Khi ô 'Mirror Plane / Face' đang active, click vào bất kỳ Reference Plane nghiêng nào trên màn hình hoặc trong Scene Browser đều nhận ngay làm mặt đối xứng và bật khối Preview bên đối diện.
- destination: Sinh khối đối xứng mới (Bracket_RH) hoặc gộp khối
- return_context: Quay về chế độ 3D Part.
- cancellation: Esc hoặc Cancel.


## Acceptance

### AC01 — 

- rule: Extrude / Cut cho phép click chọn tập con miền kín (Selected Contours) từ Master Sketch, bật/tắt Merge Result (gộp khối vs tạo New Body riêng), hỗ trợ From Offset, kéo mũi tên chiều sâu 3D trực tiếp và đùn Up to Surface/Body chạm khít khối 3D hoặc thân ống Roll Cage.

### AC02 — 

- rule: Fillet và Chamfer cho phép click chọn trực tiếp từng cạnh 3D riêng lẻ trên Viewport (không ép bo toàn bộ mọi cạnh khối), hỗ trợ Tangent Propagation, hiển thị Full Shaded Preview trước khi bấm OK và lưu/mở lại đúng cạnh qua .tcproj v2.

### AC03 — 

- rule: Hole Wizard cho phép chọn mặt phẳng 3D bất kỳ và chấm nhiều tâm lỗ trong 1 lệnh (có bắt đồng tâm cung tròn Concentric), hiển thị đồng thời preview lỗ + kiểm tra vướng khẩu cờ-lê DIN 3124.

### AC04 — 

- rule: Mirror và Pattern 3D nhận trực tiếp mọi Reference Plane tự tạo (Symmetry Plane ICP, 3-Point Plane, Offset/Angle Plane), mặt phẳng khối 3D và Datum Axis kèm Live 3D Preview chuẩn xác.

### AC05 — 

- rule: 100% CTest hiện hữu + bài test hình học mới cho INS-SW-03 PASS, 0 vi phạm check_guardrails.ps1, và kiểm thử trực tiếp bằng Windows Computer Use trên TubeCAD.exe PASS.


## Open dependencies

- Shell và Offset Face cũng sẽ dùng chung bộ chọn mặt phẳng/mặt cong trực tiếp (SolidFacePicker + Live Shaded Preview) của gói INS-SW-03 để loại bỏ hoàn toàn việc phải đoán chỉ số faceIndex thủ công.

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
