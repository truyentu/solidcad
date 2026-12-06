# INS-SW-02 / B01 — 2D Fast Sketcher: Auto-Relations, On-Screen Numeric Input, Center Rect, Power Trim & 3D Intersection Curve

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-auto-relations-numeric, v2-center-rect-power-trim, v3-convert-intersection-curve
- functions: F01, F02, F03, F04, F05, F06, F07, F08, F09, F10, F11-EXCLUDED
- data: D01, D02, D03, D04
- navigation: N01, N02, N03
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03, AC04, AC05, AC06

## User decisions

- DEC-INS-SW-02-B01: đồng ý thiết kế

## Functions

### F01 — Nhóm công cụ DRAW bổ sung Centerline & Center Rectangle trực tiếp

- rule: ADOPT (manual-text R15): Bổ sung nút 'Centerline' (vẽ đoạn thẳng nét đứt construction trực tiếp không cần vẽ Line rồi đổi kiểu) và 'Center Rect' (chọn tâm -> kéo góc kèm 2 đường chéo đối xứng construction) ngay trên dải Ribbon SKETCH 2D và bảng phím S.
- source: R08 PDF2 (R15 t_sketching_center_rectangles.htm)
- trigger: Click nút Centerline / Center Rect trên Ribbon SKETCH 2D hoặc bảng phím S.
- preconditions: Đang ở chế độ chỉnh sửa Sketch 2D.
- data_effect: Tạo thực thể Sketch (construction=true cho Centerline; 4 cạnh + 2 đường chéo construction + ràng buộc Midpoint tâm cho Center Rect).
- cancel_or_failure: Nhấn Esc hủy nét đang kéo dở mà không làm bẩn lịch sử Undo.
- gate: ADOPT_APPROVED_CANDIDATE

### F02 — Auto-Inference Sketch Relations & Đường gióng suy luận (Wake Guidelines)

- rule: ADOPT (manual-text R11, R12): Khi rê chuột vẽ Line / Arc / Circle / Rect, tự động phát hiện và hiện badge vàng cạnh con trỏ cho các quan hệ: Horizontal (—), Vertical (|), Coincident, Midpoint (⊙M), Perpendicular (⊥), Parallel (//), Tangent (◠) và Concentric (◎ với cung tròn / Stud STL). Click chốt điểm tự động ghi Constraint tương ứng vào SolveSpace; giữ phím Shift tạm tắt bắt dính tự động (đúng chuẩn SolidWorks).
- source: R08 PDF1 (R11 c_sketch_relations_overview.htm, R12 c_sketch_snaps.htm)
- trigger: Di chuyển chuột khi đang vẽ thực thể 2D và click chuột trái để chốt điểm.
- preconditions: Nút Auto-Rel trên Ribbon/HUD đang bật (mặc định ON) và không giữ phím Shift.
- data_effect: Thêm Constraint thật vào Sketch + chạy SketchSolver::solve(); hiện badge xanh lá xác nhận sau khi chốt.
- cancel_or_failure: Nếu thêm ràng buộc mới gây quá ràng buộc (Over-defined / DOF conflict), chỉ chốt tọa độ hình học và bỏ qua ràng buộc xung đột kèm thông báo nhẹ trên Statusbar.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v1-auto-relations-numeric"]

### F03 — Ô Nhập Kích Thước Động Ngay Khi Đang Vẽ (On-Screen Numeric Sketch Input)

- rule: ADOPT + ADAPT (manual-text R13, R14): Hiển thị hộp số nổi đi theo con trỏ khi đang kéo vẽ Line (Length + Angle), Circle (Diameter Ø), Corner/Center Rect (Width × Height) và Slot. Gõ chữ số bất kỳ trên bàn phím tự đưa vào ô đang chọn, nhấn Tab chuyển giữa 2 ô (ví dụ Width <-> Height), nhấn Enter tạo ngay thực thể VÀ gắn luôn Driving Dimension vào SolveSpace (nếu chỉ click chuột không gõ số thì không sinh Dimension rác, đúng chuẩn SolidWorks 'Add dimension only when value is entered').
- source: R08 PDF1 (R13 t_numeric_sketch_input.htm, R14 HIDD_OPTIONS_SKETCH.htm)
- trigger: Bắt đầu kéo thực thể 2D -> gõ phím số (0..9, '.', '-') -> Tab / Enter.
- preconditions: Toggle 'Numeric Input' đang ON (mặc định ON trong TubeCAD).
- data_effect: Khởi tạo thực thể đúng kích thước vừa nhập và gắn Constraint kích thước (Distance / Diameter / Angle) vào Sketch.
- cancel_or_failure: Giá trị <= 0 hoặc không hợp lệ bị viền đỏ và không đóng lệnh cho tới khi sửa hoặc nhấn Esc.
- gate: ADAPT_APPROVED_CANDIDATE
- variant_ids: ["v1-auto-relations-numeric"]

### F04 — Nút Bật/Tắt Nhanh Numeric Input & Auto-Relations Trên Thanh HUD

- rule: ADAPT (target-proposal từ R14): Thay vì giấu sâu trong Tools > Options > System Options > Sketch như SolidWorks, đặt pill trạng thái 'Numeric Input: ON · Auto-Rel: ON' ngay trên thanh ViewportHudOverlay khi vào Sketch 2D để bật/tắt 1-click và lưu vào QSettings.
- source: R08 PDF1 (R14 HIDD_OPTIONS_SKETCH.htm)
- trigger: Click vào pill trên thanh HUD trong chế độ Sketch 2D.
- preconditions: Đang mở Sketch 2D.
- data_effect: Cập nhật cờ enableNumericInput / enableAutoRelations trong phiên và QSettings.
- cancel_or_failure: Không ảnh hưởng các ràng buộc đã tạo trước đó.
- gate: ADAPT_APPROVED_CANDIDATE

### F05 — Hình Chữ Nhật Từ Tâm (Center Rectangle) Kèm Đường Chéo Construction & Tâm Đối Xứng

- rule: ADOPT (manual-text R15): Click lần 1 đặt tâm (bắt dính tốt vào gốc tọa độ, tâm lỗ Stud hoặc giao điểm Centerline), kéo ra góc hiện trực tiếp khung chữ nhật đối xứng kèm 2 đường chéo nét đứt giao tại tâm và hộp nhập W × H.
- source: R08 PDF2 (R15 t_sketching_center_rectangles.htm)
- trigger: Chọn Center Rect -> click tâm -> kéo góc hoặc gõ W [Tab] H [Enter].
- preconditions: Đang ở chế độ Sketch 2D.
- data_effect: Gọi SketchFabOps::addCenterRectangle + tự động gắn ràng buộc Horizontal/Vertical và đối xứng tâm.
- cancel_or_failure: Esc hủy ngay trước lần click thứ 2.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-center-rect-power-trim"]

### F06 — Power Trim Giữ Chuột Trái Quét Cắt Nhanh Kèm Vệt Kéo & Shift-Extend

- rule: ADOPT (manual-text R16): Nhấn giữ chuột trái ở vùng trống và quét qua các đoạn thừa để cắt tự động tới giao điểm gần nhất kèm đường vệt màu cam trực quan; đoạn sắp bị cắt tô đỏ đứt nét khi vệt chạm tới. Giữ phím Shift trong lúc kéo sẽ chuyển tức thời sang kéo dài đoạn thẳng/cung tròn tới biên kế tiếp (Extend).
- source: R08 PDF2 (R16 t_Trimming_with_Power_Trim.htm + t_Extending_with_Power_Trim.htm)
- trigger: Công cụ Power Trim đang bật -> LMB press + drag qua các cạnh Sketch.
- preconditions: Sketch có các thực thể giao nhau hoặc đoạn đơn.
- data_effect: Gom toàn bộ các nhát cắt trong 1 lần giữ-kéo chuột thành đúng 1 bước QUndoCommand nguyên tử và cập nhật ClosedProfileFinder ngay lập tức.
- cancel_or_failure: Ctrl+Z hoàn tác trọn vẹn cả đường quét vừa thực hiện.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-center-rect-power-trim"]

### F07 — Thẻ Tuỳ Chọn Trim / Extend (Keep Trimmed as Construction)

- rule: ADOPT (manual-text R16): FloatingCommandCard của Power Trim cho phép chọn giữa 'Power Trim (Drag)' và 'Trim to Closest (Click)', kèm checkbox 'Keep Trimmed as Construction' (biến đoạn bị cắt thành nét đứt thay vì xóa hẳn để không làm đứt ràng buộc tâm/đối xứng).
- source: R08 PDF2 (R16 t_Trimming_with_Power_Trim.htm)
- trigger: Tự mở bên phải khi chọn công cụ Power Trim.
- preconditions: Công cụ Power Trim đang hoạt động.
- data_effect: Điều khiển chế độ cắt của SketchTrimExtendTool.
- cancel_or_failure: Esc hoặc ✓ Done thoát công cụ Trim về Select.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-center-rect-power-trim"]

### F08 — Cụm Nút Convert Entities & Intersection Curve Trên Ribbon SKETCH 2D

- rule: ADOPT + ADAPT (manual-text R17, R18): Nâng cấp nhóm SCAN & 3D REFERENCE trong Sketch 2D với 2 công cụ chuyên biệt: 'Convert Ent' (chiếu đích danh cạnh/vòng lỗ/mặt phẳng 3D được chọn lên mặt phẳng Sketch) và 'Intersect Crv' (tính giao tuyến chính xác giữa mặt phẳng Sketch và thân ống Roll Cage / Solid Body).
- source: R08 PDF3 (R17 c_Convert_Entities.htm, R18 c_Intersection_Curves.htm)
- trigger: Click nút Convert Ent hoặc Intersect Crv trên Ribbon SKETCH 2D / bảng S.
- preconditions: Có ít nhất 1 Solid Body, Roll Cage Tube hoặc Reference Datum trong cảnh.
- data_effect: Mở chế độ pick thực thể 3D ngay trong lúc vẫn đang ở Sketch 2D.
- cancel_or_failure: Nếu mặt phẳng Sketch không cắt qua khối/ống đã chọn, báo rõ 'No intersection with active sketch plane'.
- gate: ADAPT_APPROVED_CANDIDATE

### F09 — Pick Trực Tiếp Cạnh/Mặt 3D & Thân Ống Khung Sườn Sinh Đường Sketch Chính Xác

- rule: ADOPT + ADAPT (manual-text R17, R18): Cho phép click chọn từng cạnh B-Rep (ví dụ vòng tròn lỗ M8, biên mặt bích) để chiếu vuông góc thành Line/Arc/Circle/BSpline 2D, hoặc click thân ống tròn Ø42.4 / khối 3D để dùng BRepAlgoAPI_Section cắt lấy đúng đường cong giao tuyến trên mặt Sketch (cực kỳ hữu ích khi vẽ ngàm ôm sát thân ống nghiêng).
- source: R08 PDF3 (R17 c_Convert_Entities.htm, R18 c_Intersection_Curves.htm)
- trigger: Click cạnh/mặt/ống 3D trên Viewport rồi bấm ✓ OK (hoặc phím D -> ✓ OK).
- preconditions: Công cụ Convert Ent / Intersect Crv đang mở.
- data_effect: Sinh các đường cong 2D khép kín/liên tục trong Sketch hiện hành (xấp xỉ elip/BSpline trong sai số <= 0.01 mm khi nghiêng).
- cancel_or_failure: Esc hủy không thêm nét vào Sketch.
- gate: ADAPT_APPROVED_CANDIDATE
- variant_ids: ["v3-convert-intersection-curve"]

### F10 — Thẻ Điều Khiển Convert & Intersection Curve (Select Chain / Construction)

- rule: ADOPT (manual-text R17, R18): Thẻ bên phải hiển thị danh sách cạnh/mặt/ống đang chọn, tuỳ chọn 'Select Chain / Inner Loops' (tự lấy trọn vòng biên mặt hoặc toàn bộ lỗ trong của mặt bích) và checkbox 'As Construction Geometry' (dùng làm đường gióng tham chiếu không chia cắt miền kín).
- source: R08 PDF3 (R17 c_Convert_Entities.htm, R18 c_Intersection_Curves.htm)
- trigger: Mở kèm lệnh Convert Ent / Intersect Crv.
- preconditions: Đang ở Sketch 2D.
- data_effect: Tạo các thực thể Sketch tương ứng trong 1 bước Undo.
- cancel_or_failure: Cancel xóa preview xanh lá trên mặt Sketch.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v3-convert-intersection-curve"]

### F11-EXCLUDED — Danh Mục Chủ Động Loại Bỏ (EXCLUDE) Khỏi Gói INS-SW-02

- rule: EXCLUDE (intentional-difference): Chủ động KHÔNG đưa vào TubeCAD Sketcher các công cụ phức tạp ít dùng trong chế tạo pát/khung ống: (1) 3D Sketch tự do nhiều mặt phẳng cho Spline không gian (tuyến ống đã có công cụ chuyên dụng BentTube 3D ở Tab 4), (2) Equation Driven Curve, (3) Sketch Picture / Autotrace ảnh bitmap, (4) Sketch Blocks / Belt-Chain / Layout Sketch truyền động.
- source: R08 PDF1..PDF3 (explicit scope exclusion per selective Inspire strategy)
- gate: EXPLICIT_EXCLUDE


## Data

### D01 — InferredRelationCandidate

- meaning: Cấu trúc ứng viên ràng buộc hình học phát hiện theo thời gian thực dưới con trỏ chuột (type: Horizontal/Vertical/Coincident/Midpoint/Perpendicular/Parallel/Tangent/Concentric, targetEntityIds, snapPoint2D, confidenceDistancePx).
- source: SketchInferenceEngine (Tầng 2/3) đọc từ active Sketch + chiếu tâm Stud/Axis 3D
- units: mm (2D sketch plane) + screen px threshold (8..12 px)
- direction: read -> transient preview -> write Constraint on click
- validity: Tự động bỏ qua khi người dùng đang giữ phím Shift.

### D02 — DynamicSketchNumericBuffer

- meaning: Bộ đệm chuỗi số người dùng đang gõ cho trường kích thước sơ cấp/thứ cấp (ví dụ Length/Angle hoặc Width/Height) kèm cờ userTypedValue để phân biệt click chuột thuần với nhập kích thước khóa cứng.
- source: Widget overlay cạnh con trỏ trong SketchSessionController
- units: mm / deg
- direction: read/write
- validity: Số thực hữu hạn > 1e-3 mm cho chiều dài/đường kính; góc trong [-360°, +360°].

### D03 — PowerTrimStrokePath

- meaning: Chuỗi điểm 2D trên mặt phẳng Sketch thu được trong một lần giữ-kéo chuột trái của Power Trim dùng để kiểm tra giao cắt đoạn thẳng-thực thể theo thứ tự quét.
- source: SketchInteractorStyle / SketchTrimExtendTool
- units: mm (2D sketch coordinates)
- direction: write (gom thành 1 QUndoCommand khi nhả chuột)
- validity: Tối thiểu 2 điểm lấy mẫu cách nhau >= 2 px màn hình.

### D04 — ConvertedOrIntersected3DRefs

- meaning: Danh sách TopoRef cạnh/mặt B-Rep hoặc ID thân ống Roll Cage được chiếu vuông góc (Convert) hay cắt phẳng BRepAlgoAPI_Section (Intersection Curve) sang hệ tọa độ 2D của Sketch hiện hành.
- source: BodyRegistry + TubeFrameController + TopoDS_Shape
- units: mm (3D world -> 2D local sketch UV)
- direction: read 3D -> write 2D Sketch entities
- validity: Sai số xấp xỉ cung tròn/elip sang thực thể 2D <= 0.01 mm.


## Navigation

### N01 — Đang Kéo Vẽ Hình -> Gõ Số Trực Tiếp -> Tab Đổi Ô -> Enter Chốt Hình + Driving Dimension

- rule: Không cần click vào ô input: ngay khi vừa chấm điểm đầu tiên của Line/Rect/Circle/Slot, bàn phím tự động hướng các phím số vào hộp kích thước cạnh con trỏ; Tab đổi sang ô thứ 2; Enter chốt luôn thực thể kèm kích thước SolveSpace và sẵn sàng vẽ nét tiếp theo.
- destination: Giữ nguyên công cụ vẽ hiện hành trong SKETCH 2D (chế độ chuỗi liên tiếp)
- return_context: Nhấn Esc 1 lần hủy nét dở dang; nhấn Esc lần 2 thoát về công cụ Select.
- cancellation: Esc xóa ngay thực thể nháp và hộp nhập số.

### N02 — Power Trim Giữ Chuột Quét <-> Giữ Phím Shift Tạm Chuyển Sang Extend

- rule: Trong công cụ Power Trim, giữ LMB quét để cắt; giữ thêm Shift + kéo đầu mút để nối dài tới cạnh gần nhất; nhả Shift quay lại cắt ngay mà không cần đổi lệnh trên Ribbon.
- destination: Cùng trạng thái Power Trim trong SKETCH 2D
- return_context: Ctrl+Z hoàn tác trọn lần quét vừa nhả chuột.
- cancellation: Esc hoặc ✓ Done đóng thẻ Trim.

### N03 — Sketch 2D -> Convert Entities / Intersection Curve (Xoay 3D Chọn Cạnh/Ống) -> Quay Về Mặt Sketch

- rule: Khi bấm Convert Ent hoặc Intersect Crv, người dùng có thể xoay nhẹ MMB Orbit để nhìn rõ cạnh khối 3D hoặc cây ống xuyên qua mặt Sketch, click chọn đối tượng, bấm ✓ OK (hoặc D -> OK) và nhấn Ctrl+8 để quay về nhìn trực diện Sketch.
- destination: Sinh đường cong 2D ngay trong Sketch đang mở
- return_context: Giữ nguyên phiên Sketch 2D không bị đóng giữa chừng.
- cancellation: Cancel hoặc Esc xóa đường preview không đổi Sketch.


## Acceptance

### AC01 — 

- rule: Khi rê vẽ Line/Arc/Circle/Rect trong Sketch 2D, hệ thống hiện đúng đường gióng suy luận và badge vàng cho Horizontal, Vertical, Midpoint, Perpendicular, Parallel, Tangent, Concentric; click chuột tự động ghi Constraint vào SolveSpace (giữ Shift thì tạm bỏ qua).

### AC02 — 

- rule: Khi đang kéo vẽ Line, Circle hoặc Corner/Center Rectangle, hộp số động đi theo con trỏ cho phép gõ trực tiếp kích thước, nhấn Tab đổi ô (W <-> H hoặc L <-> Angle) và nhấn Enter tạo ngay thực thể kèm Driving Dimension chuẩn xác (nếu chỉ click chuột không gõ số thì không tạo Dimension thừa).

### AC03 — 

- rule: Công cụ Center Rectangle và Centerline hoạt động trực tiếp từ Ribbon SKETCH 2D và bảng phím S, tạo đúng đường chéo nét đứt đối xứng tâm và cập nhật miền kín tô bóng xanh ngay khi hoàn tất.

### AC04 — 

- rule: Power Trim cho phép nhấn giữ chuột trái quét cắt liên tiếp nhiều đoạn thừa trong 1 thao tác kèm vệt kéo trực quan, gom gọn thành 1 bước Undo, hỗ trợ tùy chọn Keep Trimmed as Construction và giữ Shift để Extend.

### AC05 — 

- rule: Convert Entities chiếu chính xác cạnh/vòng lỗ/mặt phẳng B-Rep được chọn sang Sketch 2D; Intersection Curve cắt chính xác thân ống Roll Cage / Solid Body bằng mặt phẳng Sketch (kể cả ống nghiêng sinh giao tuyến cong khép kín dùng để Extrude tai gá ôm ống).

### AC06 — 

- rule: 100% CTest hiện hữu + unit test hình học mới cho INS-SW-02 PASS, 0 vi phạm check_guardrails.ps1, và kiểm thử trực tiếp bằng Windows Computer Use trên TubeCAD.exe PASS.


## Open dependencies

- Giao tuyến của ống tròn nghiêng với mặt phẳng Sketch là hình elip thật: khi chuyển sang Sketch 2D có thể xấp xỉ bằng chuỗi cung tròn bi-arc / đa giác mịn hoặc bổ sung thực thể Ellipse/BSpline 2D tùy theo khả năng giải của SolveSpace ở bước lập kế hoạch C++.

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
