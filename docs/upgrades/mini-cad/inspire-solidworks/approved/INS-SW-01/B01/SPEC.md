# INS-SW-01 / B01 — Cubebox 26 Hướng Nhìn, Spacebar Orientation, Normal To Flip 180° & Thanh Ngữ Cảnh S / D

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-viewcube-hud, v2-spacebar-selector, v3-s-key-shortcut-bar, v4-d-key-pointer-confirm
- functions: F01, F02, F03, F04, F05, F06, F07, F08, F09, F10-EXCLUDED
- data: D01, D02, D03, D04, D05, D06
- navigation: N01, N02, N03, N04
- children: INS-SW-02, INS-SW-03, INS-SW-04
- acceptance: AC01, AC02, AC03, AC04, AC05, AC06, AC07, AC08

## User decisions

- DEC-INS-SW-01-B01: duyệt gói,sau đó Phương án B: Chuẩn bị tiếp hồ sơ REVIEW.html cho cả 3 gói còn lại (INS-SW-02..04) để duyệt thiết kế một lượt rồi mới code

## Functions

### F01 — Cụm nút HUD Orient [Space] & Normal To [Ctrl+8]

- rule: ADAPT (manual-text + target-proposal): Bổ sung 2 nút cố định cuối thanh ViewportHudOverlay: 'Orient [Space]' mở/đóng bảng Orientation & View Selector; 'Normal' xoay camera vuông góc với Plane/Face/Sketch đang chọn (hoặc mặt chuẩn XYZ gần nhất nếu chưa chọn gì).
- source: R01 PDF2 (R04 t_viewing_models_normal_to.htm, R07 c_heads_up_view_toolbar_commands.htm)
- trigger: Click chuột trái vào nút trên HUD hoặc nhấn phím Space / Ctrl+8.
- preconditions: Viewport 3D đang hiển thị (mọi tab DESIGN / SKETCH 2D).
- data_effect: Cập nhật hướng nhìn vtkCamera và trạng thái lật NormalFlipSign (+1 / -1).
- cancel_or_failure: Nếu chưa chọn Plane/Face và không ở Sketch Mode: căn theo mặt phẳng tọa độ gốc XY/XZ/YZ gần góc nhìn hiện tại nhất (đúng chuẩn SolidWorks).
- gate: ADAPT_APPROVED_CANDIDATE

### F02 — Khối hộp 3D ViewCube cố định góc trên-trái Viewport (Cubebox)

- rule: ADOPT + ADAPT (image-observation + target-proposal): Thay gizmo 3 bóng tròn X-Y-Z góc dưới bằng widget ViewCube trực quan ở góc trên-trái viewport gồm 6 mặt có chữ (FRONT/BACK/LEFT/RIGHT/TOP/BOTTOM), cạnh vát 45°, nút góc ISO (Ctrl+7), và 2 nút xoay ngang mặt màn hình ↺ 90° / ↻ 90°.
- source: R01 PDF1 (R02 c_view_selector.htm, R03 c_orientation_dialog_box.htm)
- trigger: Click mặt/cạnh/góc trên ViewCube hoặc nút ↺ 90° / ↻ 90° / ISO.
- preconditions: Luôn hiển thị trong 3D Viewport và đồng bộ góc xoay thời gian thực khi người dùng Orbit chuột giữa (MMB).
- data_effect: Xoay mượt camera về hướng chuẩn tương ứng, giữ tâm nhìn tại mô hình/STL.
- cancel_or_failure: Không che khuất ViewportHudOverlay (x >= 452) hay FloatingCommandCard (x >= 1074).
- gate: ADOPT_APPROVED_CANDIDATE

### F03 — Nút Normal To cố định kèm Đảo chiều 180° khi bấm lần 2 (Flip Backside)

- rule: ADOPT (manual-text R04): Nút '⌖ Normal To' nằm ngay dưới ViewCube. Bấm lần 1 xoay camera nhìn trực diện (+Normal) khóa trục ngang theo XAxis địa phương của Plane/Face; bấm liên tiếp lần 2 trên cùng Plane/Face tự động lật 180° sang nhìn từ mặt sau (-Normal) và hiện nhãn '-N 180°'.
- source: R01 PDF2 (R04 t_viewing_models_normal_to.htm: 'If you click Normal To again, the model flips 180°')
- trigger: Click nút '⌖ Normal To' dưới ViewCube hoặc nhấn Ctrl+8 lần 2 liên tiếp.
- preconditions: Có Reference Plane, Planar Solid Face hoặc active 2D Sketch.
- data_effect: Đảo dấu pháp tuyến nhìn (+N <-> -N), đồng thời đảo dấu XAxis ngang để hình Sketch không bị lật ngược trên-dưới.
- cancel_or_failure: Khi người dùng tự xoay Orbit bằng MMB lệch quá 5° khỏi phương vuông góc, trạng thái Flip reset để lần bấm kế tiếp quay lại +N chuẩn.
- gate: ADOPT_APPROVED_CANDIDATE

### F04 — Hộp thoại Orientation Palette khi nhấn phím Spacebar

- rule: ADOPT (manual-text R03): Nhấn phím Spacebar (khi không gõ chữ trong ô input) bật bảng Orientation nổi gồm: lưới 6 hướng chuẩn (Front/Back/Left/Right/Top/Bottom · Ctrl+1..6), bộ chọn kiểu góc xiên (Isometric Ctrl+7 / Dimetric / Trimetric), nút Normal To / Flip 180° (Ctrl+8), Previous View, nút Pin ghim bảng và '+ Save View' lưu góc nhìn tự đặt.
- source: R01 PDF1 (R03 c_orientation_dialog_box.htm)
- trigger: Phím Spacebar (hoặc nút Orient [Space] trên HUD).
- preconditions: Focus không nằm trong QLineEdit / ô nhập số.
- data_effect: Chọn hướng nhìn xong tự đóng bảng nếu chưa bấm Pin; nếu đã Pin thì giữ mở để chuyển góc liên tục.
- cancel_or_failure: Nhấn Esc, Spacebar lần nữa hoặc click ra ngoài vùng trống sẽ đóng bảng và ẩn khối View Selector.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-spacebar-selector"]

### F05 — Khối Hộp 3D Bán Trong Suốt 26 Hướng Nhìn (On-Model View Selector Cube)

- rule: ADOPT (image-observation + manual-text R02): Khi mở Orientation (Spacebar) hoặc nhấn Ctrl+Spacebar, hiển thị khối hộp vát cạnh bán trong suốt bao quanh mô hình gồm 6 mặt chính, 12 cạnh vát, 8 góc xiên (tổng 26 vùng chọn) cộng 3 cánh mở tách rời cho 3 mặt khuất phía sau (Back / Left / Bottom). Rê chuột tới vùng nào tô sáng xanh và báo tên hướng nhìn trước khi click.
- source: R01 PDF1 (R02 c_view_selector.htm + figure ldi1450448835215.image)
- trigger: Spacebar hoặc Ctrl+Spacebar -> rê & click chuột trái lên mặt/cạnh/góc của khối hộp.
- preconditions: Có mô hình STL hoặc khối 3D/Datum trong cảnh.
- data_effect: Xoay camera tới đúng véc-tơ hướng của mặt/cạnh/góc vừa click và tự tắt lớp phủ khối hộp.
- cancel_or_failure: Nhấn Esc hủy ngay không đổi góc nhìn hiện tại.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-spacebar-selector"]

### F06 — Thanh Shortcut Bar Ngữ Cảnh tại Con Trỏ Chuột (Phím S)

- rule: ADOPT + ADAPT (manual-text + figures R05): Nhấn phím S bật ngay tại vị trí con trỏ chuột (kẹp trong biên viewport) bảng 10 công cụ dùng nhiều nhất theo đúng chế độ hiện hành: (1) Datum STL: Fit Plane, Fit Cyl, Stud, Point, Line, Plane, Live Slice, Sketch, Measure, Auto-Clip; (2) Sketch 2D: Line, Rect, Circle, Slot, Trim, Dim, Project 3D, Slice STL, Extrude, Cut; (3) 3D Part: Sketch, Extrude, Cut, Fillet, Chamfer, Hole, Mirror, Offset Face, Split, Shell; (4) Tube Frame: Bent Tube, Cut-Weld, 2-Click Notch, Auto-Notch, Gusset, Mirror Tube, Jig, DFM.
- source: R01 PDF3 (R05 c_shortcut_bars.htm + figures fer1450448387230.image, urm1467310375598.image)
- trigger: Nhấn phím S trên bàn phím.
- preconditions: Focus không nằm trong ô nhập chữ/số.
- data_effect: Click lệnh hoặc dùng phím mũi tên + Enter kích hoạt ngay lệnh đó qua CommandRegistry và tự đóng bảng S.
- cancel_or_failure: Nhấn Esc hoặc click ra ngoài vùng bảng đóng ngay không kích hoạt lệnh.
- gate: ADAPT_APPROVED_CANDIDATE
- variant_ids: ["v3-s-key-shortcut-bar"]

### F07 — Ô Tìm Nhanh Lệnh 'Search All Commands' Tích Hợp Trong Bảng S

- rule: ADOPT (manual-text + figure aoz1611950288800.image R05): Ngay khi bảng S mở ra, ô Search All Commands nhận focus bàn phím để gõ lọc tức thì mọi lệnh đã đăng ký (theo tên & từ khóa Anh/Việt); nhấn Enter chạy ngay kết quả đầu tiên hoặc bấm '+ Pin' để ghim lệnh đó vào bảng S của chế độ hiện tại.
- source: R01 PDF3 (R05 c_shortcut_bars.htm + figure aoz1611950288800.image)
- trigger: Nhấn S rồi gõ ký tự tìm kiếm + Enter.
- preconditions: Bảng Shortcut Bar [S] đang mở.
- data_effect: Kích hoạt lệnh khớp từ khóa hoặc cập nhật danh sách ghim QSettings của người dùng.
- cancel_or_failure: Nếu không có lệnh khớp, hiện dòng báo 'No matching command' và giữ bảng mở để sửa từ khóa.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v3-s-key-shortcut-bar"]

### F08 — Phím D Kéo Cụm Xác Nhận [✓ OK | ✕ Cancel] Về Ngay Con Trỏ Chuột

- rule: ADOPT (manual-text + figure nxq1498654495362.image R06): Khi đang có công cụ FloatingCommandCard hoạt động (Extrude, Cut, Plane, Point, Fillet...) hoặc đang ở Sketch 2D, nhấn phím D lập tức đưa pill xác nhận '[✓ OK | ✕ Cancel]' (hoặc '[✓ Finish Sketch | ✕ Cancel]') tới ngay cạnh con trỏ chuột hiện tại để bấm chốt lệnh tại chỗ mà không phải kéo chuột sang mép phải màn hình.
- source: R01 PDF4 (R06 c_accepting_features.htm + figure nxq1498654495362.image)
- trigger: Nhấn phím D khi đang mở lệnh hoặc đang trong Sketch 2D.
- preconditions: Có active tool trong InteractionCoordinator hoặc đang mở Sketch 2D.
- data_effect: Click '✓ OK' gọi commitActiveTool() / onCloseSketch(); click '✕ Cancel' gọi cancelActiveTool(); nhấn D lần 2 ẩn pill tại chuột.
- cancel_or_failure: Nếu lệnh chưa đủ dữ liệu hợp lệ (validate() == Error), nút '✓ OK' bị khóa mờ và hiển thị tooltip lý do lỗi ngay tại chuột.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v4-d-key-pointer-confirm"]

### F09 — Thanh Selection Breadcrumbs Phân Cấp (Body ▸ Feature ▸ Sketch ▸ Plane)

- rule: ADOPT + ADAPT (manual-text + figure oil1466177608647.image R01 PDF4): Khi chọn một khối/mặt 3D ở chế độ nhàn rỗi (không mở FloatingCommandCard), hiện chuỗi phân cấp cha-con 'Body ▸ Feature tạo mặt ▸ Sketch gốc ▸ Reference Plane gốc' ở góc trên-trái viewport; nhấn phím D sẽ kéo thanh Breadcrumb này tới ngay con trỏ chuột để click nhảy thẳng vào sửa Sketch hoặc chọn Plane cha dù cây lịch sử đang đóng.
- source: R01 PDF4 (sldworks/c_selection_breadcrumbs.htm + figure oil1466177608647.image)
- trigger: Click chọn mặt/khối 3D trong viewport (nhấn D để kéo về vị trí chuột).
- preconditions: Không có hộp thoại FloatingCommandCard đang mở; đúng 1 thực thể được chọn.
- data_effect: Click node Sketch mở Edit Sketch; click node Plane chọn & bật thanh ngữ cảnh Plane; click node Feature chọn Feature (nối sang Edit Feature ở gói INS-SW-04).
- cancel_or_failure: Click vùng trống hoặc nhấn Esc tự ẩn Breadcrumb.
- gate: ADAPT_APPROVED_CANDIDATE
- variant_ids: ["v1-viewcube-hud"]

### F10-EXCLUDED — Danh mục Chủ động Loại bỏ (EXCLUDE) khỏi Gói INS-SW-01

- rule: EXCLUDE (intentional-difference): Chủ động KHÔNG đưa vào TubeCAD các tính năng ngách xuất hiện trong trang manual Orientation/Breadcrumbs của SolidWorks: (1) Chia 4 cửa sổ viewport đồng thời (Two/Four Viewports), (2) 3D Drawing View Mode (.slddrw), (3) Camera/Lights/Walkthrough & SOLIDWORKS Visualize/Composer snapshots, (4) Assembly Mates folder trong Breadcrumbs (do TubeCAD dùng kiến trúc Multi-Body Fabrication gọn nhẹ).
- source: R01 PDF1..PDF4 (explicit scope exclusion per selective Inspire strategy)
- gate: EXPLICIT_EXCLUDE


## Data

### D01 — NormalFlipState (lastTargetKey + flipSign)

- meaning: Lưu khóa đối tượng vừa căn Normal To gần nhất (planeId / sketchId / faceHash) và chiều pháp tuyến hiện tại (+1 hoặc -1) để nhận biết cú bấm Normal To liên tiếp lần 2 và lật 180°.
- source: In-memory session state trong SketchSessionController / VTKViewerWidget
- units: sign (+1 / -1)
- direction: read/write
- validity: Tự động reset về +1 nếu người dùng chọn đối tượng khác hoặc xoay Orbit lệch quá 5° khỏi trục nhìn.

### D02 — PlaneLocalUpFrame (Origin, Normal, XAxis)

- meaning: Hệ trục chuẩn trực phải của mặt phẳng nghiêng dùng để tính cả vị trí đặt camera lẫn véc-tơ ViewUp (YAxis = Normal × XAxis), đảm bảo khi lật 180° sang -Normal thì XAxis đảo sang -XAxis để trục Y lên-xuống không bị lộn ngược.
- source: TubeCAD::Geometry::Plane / OCCT gp_Pln
- units: mm + unit vectors
- direction: read
- validity: |Normal| = 1, |XAxis| = 1, |Normal · XAxis| < 1e-6.

### D03 — AxonometricCornerMode

- meaning: Chế độ góc nhìn khi click vào 8 góc của khối ViewCube / View Selector: Isometric (mặc định, 3 trục nghiêng đều), Dimetric hoặc Trimetric.
- source: QSettings ('view/axonometricMode') + Orientation Palette
- units: enum {Isometric, Dimetric, Trimetric}
- direction: read/write
- validity: Mặc định Isometric.

### D04 — SavedNamedViews

- meaning: Danh sách góc nhìn do người dùng tự đặt tên trong phiên làm việc (lưu Camera Position, FocalPoint, ViewUp, ParallelScale) để quay lại nhanh vị trí hốc sườn xe máy đang thiết kế dở.
- source: Session list trong ViewOrientationController (tùy chọn lưu .tcproj sau)
- units: mm + world vectors
- direction: read/write
- validity: Tên không rỗng, tối đa 16 custom views, các véc-tơ camera hữu hạn.

### D05 — ShortcutBarPinnedCommands

- meaning: Danh sách commandId hiển thị trong bảng phím S cho từng chế độ (DatumSTL, Sketch2D, Solid3D, TubeFrame), khởi tạo từ danh mục Pareto mặc định và cho phép ghim thêm từ Search All Commands.
- source: CommandRegistry + QSettings ('ui/shortcutBar/<mode>')
- units: list<commandId>
- direction: read/write
- validity: Mỗi commandId phải tồn tại trong CommandRegistry / FusionShellController; tối đa 12 nút/chế độ.

### D06 — SelectionBreadcrumbChain

- meaning: Chuỗi nút cha-con suy ra từ thực thể 3D đang chọn: Body (BodyRegistry) -> Feature sinh khối (IFeature) -> Sketch cơ sở (Sketch) -> ReferencePlane cơ sở.
- source: PartDocument + BodyRegistry + TopoRef
- units: ordered list<BreadcrumbNode>
- direction: read
- validity: Chỉ hiển thị các mắt xích còn tồn tại hợp lệ trong PartDocument.


## Navigation

### N01 — Spacebar / Ctrl+Spacebar <-> Orientation Palette & 26-View Selector Cube

- rule: Từ bất kỳ chế độ 3D/Sketch nào (ngoài ô gõ chữ), nhấn Spacebar mở đồng thời bảng Orientation và khối hộp 3D View Selector. Chọn 1 hướng nhìn sẽ xoay camera và tự đóng cả hai (trừ khi nút Pin 📌 đang bật). Nhấn Esc đóng ngay không đổi hướng.
- destination: Overlay Orientation Palette + View Selector Cube ngay trên Viewport hiện tại
- return_context: Giữ nguyên công cụ đang mở, lựa chọn hiện tại và chế độ DESIGN / SKETCH 2D.
- cancellation: Esc hoặc nhấn lại Spacebar / click ra vùng trống.

### N02 — Chuỗi nhấn Normal To (Ctrl+8) Lần 1 (+N) -> Lần 2 (-N Flip 180°)

- rule: Nhấn Ctrl+8 (hoặc nút Normal To dưới ViewCube / trên HUD): nếu góc nhìn hiện tại chưa vuông góc với đối tượng đích -> xoay về +Normal; nếu đã ở +Normal của cùng đối tượng -> lật 180° sang -Normal; nhấn lần 3 quay lại +Normal.
- destination: Góc nhìn trực diện +Normal hoặc mặt sau -Normal trên cùng Viewport
- return_context: Có thể nhấn 'Prev View' trong bảng Spacebar để lùi về góc 3D nghiêng trước đó.
- cancellation: Xoay MMB Orbit tự do bất kỳ lúc nào.

### N03 — Phím S -> Bảng Shortcut Bar tại Chuột -> Chạy Lệnh & Đóng

- rule: Nhấn S đặt bảng Shortcut Bar tại tọa độ chuột hiện tại (tự dịch vào trong nếu sát mép cửa sổ), nạp bộ nút ứng với mode hiện hành và đặt con trỏ gõ vào ô Search All Commands. Chọn nút hoặc nhấn Enter chạy lệnh ngay.
- destination: Kích hoạt công cụ đích (FloatingCommandCard hoặc công cụ vẽ Sketch)
- return_context: Tự đóng bảng S ngay khi lệnh bắt đầu hoặc khi nhấn Esc.
- cancellation: Esc hoặc click bên ngoài bảng S.

### N04 — Phím D -> Điều phối Thông minh [OK/Cancel tại Chuột] vs [Breadcrumb tại Chuột]

- rule: Nhấn D kiểm tra ngữ cảnh: (a) Nếu có lệnh FloatingCommandCard đang mở hoặc đang vẽ Sketch 2D -> đặt pill [✓ OK | ✕ Cancel] ngay cạnh con trỏ chuột; (b) Ngược lại nếu đang chọn thực thể 3D -> dời thanh Selection Breadcrumb từ góc trên-trái về ngay con trỏ chuột.
- destination: Commit/Cancel lệnh hiện hành hoặc nhảy tới phần tử cha qua Breadcrumb
- return_context: Sau khi OK/Cancel hoặc Esc, pill tự biến mất và trả quyền điều khiển về Viewport.
- cancellation: Nhấn D lần nữa hoặc Esc.


## Children

### INS-SW-02 — 

- rule: Gói kế tiếp (Ưu tiên #2 đã chốt): 2D Fast Sketcher — Auto-Inference Relations, On-Screen Numeric Input khi đang vẽ, Center Rectangle, Centerline & Power Trim.
- reference: docs/upgrades/mini-cad/research-solidworks-pareto-and-manuals-2026-11-25.md

### INS-SW-03 — 

- rule: Gói kế tiếp (Ưu tiên #3 đã chốt): Direct 3D Edge/Face Picking & Live Preview cho Fillet/Chamfer, Mirror qua mặt phẳng nghiêng bất kỳ, Extrude Selected Contours + Merge Result + Up-to-Body.
- reference: docs/upgrades/mini-cad/research-solidworks-pareto-and-manuals-2026-11-25.md

### INS-SW-04 — 

- rule: Gói kế tiếp (Ưu tiên #4 đã chốt): Vòng lặp Chỉnh sửa Lịch sử Tham số — Edit Feature / Edit Sketch / Edit Sketch Plane / Suppress / Delete từ Scene Browser & Timeline.
- reference: docs/upgrades/mini-cad/research-solidworks-pareto-and-manuals-2026-11-25.md


## Acceptance

### AC01 — 

- rule: ViewCube góc trên-trái viewport hiển thị rõ nhãn mặt (FRONT/TOP/RIGHT...), nút ISO, nút xoay 90°, không che khuất ViewportHudOverlay hay FloatingCommandCard ở độ phân giải 1366×768 trong cả 2 theme Photo Booth & Dark Sky.

### AC02 — 

- rule: Click mặt/cạnh/góc trên ViewCube hoặc chọn hướng trong bảng Spacebar xoay chính xác camera về 6 hướng chính và các hướng xiên (26 hướng chuẩn).

### AC03 — 

- rule: Khi chọn một Reference Plane nghiêng (ví dụ 3-Point Plane) hoặc Planar Solid Face: bấm Normal To (Ctrl+8) lần 1 nhìn trực diện +Normal (trục ngang khớp XAxis); bấm liên tiếp lần 2 lật đúng 180° sang -Normal mà không làm lộn ngược chiều trên-dưới.

### AC04 — 

- rule: Nhấn phím Spacebar (ngoài ô nhập liệu) bật bảng Orientation kèm lớp phủ khối hộp 3D View Selector (có cả 3 cánh mặt khuất); nhấn Esc hoặc chọn xong 1 mặt thì đóng gọn nếu chưa Pin.

### AC05 — 

- rule: Nhấn phím S bật bảng Shortcut Bar ngay tại vị trí con trỏ chuột với đúng bộ công cụ của chế độ hiện tại (Datum STL / Sketch 2D / 3D Part / Tube Frame); gõ từ khóa vào ô Search All Commands lọc đúng lệnh trong CommandRegistry và nhấn Enter kích hoạt được ngay.

### AC06 — 

- rule: Khi đang mở lệnh có FloatingCommandCard (ví dụ Extrude / Plane / Point), nhấn phím D đưa pill [✓ OK | ✕ Cancel] tới ngay con trỏ chuột và bấm ✓ OK chốt lệnh thành công giống hệt nút OK trên thẻ.

### AC07 — 

- rule: Khi click chọn một khối/mặt 3D ở trạng thái nhàn rỗi, thanh Selection Breadcrumb hiện đúng chuỗi 'Body ▸ Feature ▸ Sketch ▸ Plane', nhấn D dời thanh về con trỏ chuột và click vào Sketch mở ngay chế độ Edit Sketch.

### AC08 — 

- rule: Toàn bộ CTest hiện hữu + bài test mới cho INS-SW-01 PASS 100%, 0 vi phạm check_guardrails.ps1, và kiểm thử thực tế trên TubeCAD.exe bằng Windows Computer Use PASS đủ các thao tác trên.


## Open dependencies

- Tùy chọn nâng cao 'Ctrl + chọn 2 mặt phẳng để định hướng Normal + Top' của SolidWorks (R01 PDF2): có thể gộp luôn khi code F03 hoặc để sang INS-SW-03 khi nâng cấp bộ chọn đa mặt 3D.
- Danh sách Saved Named Views (D04) trước mắt lưu trong phiên làm việc + QSettings; nếu bạn muốn lưu kèm vào file .tcproj v2 thì chỉ cần mở rộng thêm 1 mảng nhỏ trong ProjectSerializerV2.

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
