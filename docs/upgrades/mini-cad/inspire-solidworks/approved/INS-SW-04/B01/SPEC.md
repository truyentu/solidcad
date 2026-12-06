# INS-SW-04 / B01 — Vòng Lặp Lịch Sử Tham Số: Edit Feature, Edit Sketch Plane, Suppress/Delete, Rollback Bar & What's Wrong

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-edit-feature-live-rebuild, v2-edit-sketch-plane-reattach, v3-timeline-rollback-suppress
- functions: F01, F02, F03, F04, F05, F06, F07, F08-EXCLUDED
- data: D01, D02, D03, D04
- navigation: N01, N02, N03, N04
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03, AC04, AC05, AC06

## User decisions

- DEC-INS-SW-04-B01: đồng ý thiết kế

## Functions

### F01 — Cây Feature Tree & Menu Chuột Phải Đầy Đủ (Edit Feature, Edit Sketch, Edit Plane, Suppress, Rollback, Delete)

- rule: ADOPT (manual-text R24, R25): Nối toàn bộ tín hiệu trên Feature Tree & Scene Browser: chọn 1 nút sẽ tô sáng quan hệ Cha (xanh dương, ví dụ Sketch1/Plane1) và Con phụ thuộc (xanh ngọc, ví dụ HoleWizard1/Fillet1); nháy đúp mở thẳng Edit Feature / Edit Sketch; chuột phải hiện menu Edit Feature, Edit Sketch, Edit Sketch Plane, Suppress/Unsuppress, Rollback to Here và Delete (có cảnh báo nếu còn Feature con phụ thuộc).
- source: R10 PDF1 (R24 t_Editing_Features.htm, R25 c_featuremanager_design_tree.htm)
- trigger: Double-click hoặc Right-click vào nút trên Feature Tree / Scene Browser.
- preconditions: PartDocument có ít nhất 1 Datum, Sketch hoặc Feature.
- data_effect: Khởi chạy phiên chỉnh sửa tham số hoặc đổi trạng thái suppressed / xóa có kiểm soát qua QUndoStack.
- cancel_or_failure: Khi bấm Delete trên Feature đang có con phụ thuộc, hiện hộp xác nhận rõ danh sách Feature con sẽ bị ảnh hưởng (cho chọn Cancel / Delete Only This / Delete With Children) thay vì xóa mù.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v1-edit-feature-live-rebuild"]

### F02 — Mở Lại FloatingCommandCard Với Thông Số Đã Lưu Khi Bấm Edit Feature

- rule: ADOPT (manual-text R24): Khi Edit một Feature đã tạo (Extrude, Cut, Revolve, Hole Wizard, Fillet, Chamfer, Shell, Offset Face, Split, Mirror/Pattern, Plane), tạm thời lùi trạng thái hiển thị về ngay trước Feature đó, nạp nguyên vẹn thông số cũ vào FloatingCommandCard và bật Live 3D Preview để người dùng đổi số / chọn lại cạnh mặt.
- source: R10 PDF1 (R24 t_Editing_Features.htm)
- trigger: Double-click Feature trên Tree / Timeline / Selection Breadcrumb hoặc chọn 'Edit Feature…'.
- preconditions: Không có lệnh tạo mới nào khác đang dở dang.
- data_effect: Khi bấm '✓ Update & Rebuild', ghi thông số mới vào Feature, chạy PartDocument::recompute() cập nhật toàn bộ các bước phía sau trong đúng 1 bước Undo nguyên tử.
- cancel_or_failure: Bấm '✕ Cancel' hoặc Esc khôi phục 100% thông số và hình học B-Rep trước lúc mở Edit.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v1-edit-feature-live-rebuild"]

### F03 — So Sánh Bóng Mờ Trước-Sau & Tự Động Cập Nhật Các Feature Con Phía Sau (Downstream Live Rebuild)

- rule: ADOPT + ADAPT (manual-text R24 + target-proposal): Trong lúc đang sửa thông số (ví dụ tăng chiều dày Extrude1 từ 25 mm lên 38 mm), hiển thị đường viền mờ của kích thước cũ để dễ căn đối chiếu trên nền scan STL, và tự động tính lại vị trí lỗ HoleWizard1 / cạnh bo Fillet1 phụ thuộc ngay sau khi chốt Update.
- source: R10 PDF1 (R24 t_Editing_Features.htm)
- trigger: Thay đổi giá trị trong thẻ Edit Feature.
- preconditions: Đang ở chế độ Edit Feature.
- data_effect: Cập nhật SolidFeaturePreviewOverlay tức thì và BodyRegistry sau khi commit.
- cancel_or_failure: Nếu thông số mới làm 1 Feature con phía sau lỗi tái tạo, vẫn cho commit bước cha và bật cảnh báo What's Wrong chỉ rõ bước con cần chỉnh.
- gate: ADAPT_APPROVED_CANDIDATE
- variant_ids: ["v1-edit-feature-live-rebuild"]

### F04 — Edit Sketch Plane: Chuyển Mặt Phẳng Đặt Sketch Kèm Hệ Trục (+N / XAxis) Xem Trước

- rule: ADOPT (manual-text R26, R27): Cho phép đổi mặt phẳng chủ (Host Plane / Planar Solid Face) của một Sketch đã vẽ sang Reference Plane khác (ví dụ từ mặt gốc XY sang mặt 3-Point Plane 2 vừa khớp trên lốc máy STL), hiển thị triad xem trước chiều pháp tuyến +N và trục ngang XAxis để hình 2D không bị lật ngược.
- source: R10 PDF2 (R26 HIDD_DVE_SKETCH_PLANE.htm, R27 t_Sketch_Planes_in_Configurations.htm)
- trigger: Chuột phải vào Sketch -> chọn 'Edit Sketch Plane…' -> click mặt phẳng mới.
- preconditions: Không tạo chu trình phụ thuộc ngược (mặt đích phải nằm trước Sketch đó trong lịch sử).
- data_effect: Cập nhật hostPlane của Sketch và tự động chạy PartDocument::recompute() cho mọi Extrude/Cut/Hole con.
- cancel_or_failure: Chặn chọn mặt thuộc về chính khối con sinh ra từ Sketch đó (ngăn vòng lặp DAG bằng Kahn cycle check sẵn có).
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-edit-sketch-plane-reattach"]

### F05 — Thẻ Edit Sketch Plane (Flip Normal & XAxis Alignment)

- rule: ADOPT (manual-text R26): Thẻ bên phải hiển thị mặt phẳng cũ -> mặt phẳng mới, nút 'Flip Normal' đảo mặt trước/sau và chế độ căn trục ngang XAxis để người dùng kiểm tra preview xanh trước khi bấm '✓ Re-attach & Rebuild'.
- source: R10 PDF2 (R26 HIDD_DVE_SKETCH_PLANE.htm)
- trigger: Mở lệnh Edit Sketch Plane.
- preconditions: Sketch hợp lệ được chọn.
- data_effect: Ghi bước đổi mặt phẳng vào QUndoStack.
- cancel_or_failure: Cancel giữ nguyên mặt phẳng cũ.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-edit-sketch-plane-reattach"]

### F06 — Thanh ParametricTimelineBar Tương Tác & Thanh Kéo Lùi Lịch Sử (Rollback Bar)

- rule: ADOPT + ADAPT (manual-text R28): Nối hoạt động thật cho thanh ParametricTimelineBar dưới đáy màn hình đồng bộ 2 chiều với Feature Tree: nháy đúp icon để Edit; kéo thanh vạch màu hổ phách (Rollback Bar) sang trái (hoặc chọn 'Rollback to Here') để tạm ẩn các bước phía sau và chèn thêm Feature mới (ví dụ thêm lỗ hoặc gân tăng cứng) vào đúng giữa dòng thời gian trước bước Fillet.
- source: R10 PDF3 (R28 c_rollback_bar.htm)
- trigger: Kéo thanh Rollback Bar hoặc chuột phải chọn 'Rollback to Here' / 'Roll to End'.
- preconditions: PartDocument có >= 1 Feature.
- data_effect: Cập nhật rollbackIndex của PartDocument; mọi Feature tạo mới khi đang Rollback sẽ được chèn ngay tại rollbackIndex thay vì nối đuôi cuối mảng.
- cancel_or_failure: Bấm 'Roll to End' bất kỳ lúc nào để chạy lại đầy đủ toàn bộ các bước cuối.
- gate: ADAPT_APPROVED_CANDIDATE

### F07 — Hộp Chẩn Đoán Lỗi Tái Tạo 'What's Wrong' & Nút Re-pick Tham Chiếu TopoRef Bị Đứt

- rule: ADOPT (manual-text R29): Khi sửa bước đầu làm đứt tham chiếu cạnh/mặt ở bước sau (ví dụ sửa biên dạng Sketch1 làm mất 1 cạnh của Fillet1), đánh dấu đỏ/vàng ngay trên nút đó ở Tree & Timeline; mở 'What's Wrong' giải thích rõ mã lỗi, tô xanh các cạnh còn sống / tô đỏ nét đứt cạnh bị mất trên Viewport, và cho bấm 'Re-pick Missing Edge…' hoặc 'Suppress' ngay lập tức.
- source: R10 PDF3 (R29 HIDD_NEW_WHATS_WRONG.htm)
- trigger: Tự hiện badge cảnh báo sau recompute() có lỗi/cảnh báo, hoặc click nút 'What's Wrong' trên menu chuột phải / Ribbon.
- preconditions: Có ít nhất 1 Feature ở trạng thái Warning hoặc Rebuild Error.
- data_effect: Giữ nguyên các tham chiếu còn hợp lệ và mở thẳng chế độ Edit Feature để người dùng chọn bù cạnh/mặt mới.
- cancel_or_failure: Không bao giờ âm thầm nuốt lỗi hoặc làm văng ứng dụng khi TopoRef không tìm thấy cạnh.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v3-timeline-rollback-suppress"]

### F08-EXCLUDED — Danh Mục Chủ Động Loại Bỏ (EXCLUDE) Khỏi Gói INS-SW-04

- rule: EXCLUDE (intentional-difference): Chủ động KHÔNG đưa vào TubeCAD các cơ chế quản trị cấu hình doanh nghiệp nặng nề của SolidWorks: (1) Design Tables liên kết Excel & đa Configurations lồng nhau, (2) Equations Manager toàn cục & Sensors cảnh báo khối lượng, (3) FeatureWorks nhận diện ngược cây lịch sử từ khối STEP đặc ngoại lai, (4) Freeze Bar tối ưu assembly hàng chục nghìn chi tiết & khóa PDM đa người dùng.
- source: R10 PDF1..PDF3 (explicit scope exclusion per selective Inspire strategy)
- gate: EXPLICIT_EXCLUDE


## Data

### D01 — FeatureEditSnapshot

- meaning: Bản chụp tham số JSON/struct nguyên gốc của Feature trước lúc người dùng mở Edit Feature, dùng để preview so sánh trước-sau, hoàn tác tức thì khi bấm Cancel và tạo lệnh Undo/Redo nguyên tử khi bấm Update.
- source: IFeature::serializeParams() + FeatureEditController
- units: structured feature parameter payload
- direction: read on open -> write on commit / restore on cancel
- validity: Khớp đúng featureId và kiểu động của IFeature trong PartDocument.

### D02 — RollbackIndex & SuppressedFlags

- meaning: Vị trí con trỏ Rollback hiện hành trong danh sách tuần tự các Feature của PartDocument (mặc định = features.size()) và cờ bool isSuppressed riêng cho từng Feature.
- source: PartDocument + ProjectSerializerV2 (.tcproj schema v2)
- units: 0 <= rollbackIndex <= featureCount + per-feature bool
- direction: read/write
- validity: recompute() chỉ thực thi các Feature có index < rollbackIndex và !isSuppressed.

### D03 — DependencyGraphHighlight (Parents & Children)

- meaning: Tập ID các phần tử Cha trực tiếp/gián tiếp (Plane, Sketch, Target Body) và các Feature Con phụ thuộc vào nút đang chọn, phục vụ tô màu trên Tree và kiểm tra an toàn trước khi Edit Sketch Plane hoặc Delete.
- source: DAG phụ thuộc trong PartDocument (đã có Kahn topological check)
- units: pair<set<NodeId>, set<NodeId>>
- direction: read
- validity: Đồ thị có hướng không chu trình (DAG).

### D04 — FeatureRebuildDiagnostic

- meaning: Bản ghi trạng thái tái tạo của từng Feature sau recompute(): {Ok, Warning, Error}, mã chẩn đoán (ví dụ WARN_MISSING_TOPOREF, ERR_SELF_INTERSECTING_WIRE, ERR_FILLET_RADIUS_TOO_LARGE), thông điệp tiếng Anh/Việt và danh sách TopoRef bị đứt.
- source: PartDocument::recompute() -> What's Wrong dialog & Tree/Timeline badges
- units: structured diagnostic list
- direction: write during recompute -> read by UI
- validity: Cập nhật đồng bộ sau mỗi lần recompute(), Undo hoặc Redo.


## Navigation

### N01 — Double-Click / RMB Nút Trên Tree Hoặc Timeline -> Mở Thẻ Edit Feature -> Update & Rebuild (Hoặc Cancel)

- rule: Từ bất kỳ tab nào trong DESIGN, nháy đúp vào một Feature trên Feature Tree, Scene Browser, ParametricTimelineBar hoặc Selection Breadcrumb đều chuyển sang thẻ Edit của đúng Feature đó với đầy đủ thông số cũ; bấm Update chạy lại lịch sử và đóng thẻ.
- destination: Phiên Edit Feature ngay trên Viewport hiện hành
- return_context: Trở lại trạng thái chọn bình thường sau khi Update hoặc Cancel.
- cancellation: Esc hoặc Cancel khôi phục nguyên trạng mô hình trước khi mở Edit.

### N02 — RMB Sketch -> Edit Sketch Plane -> Chọn Mặt Phẳng Mới -> Re-attach & Rebuild

- rule: Mở Edit Sketch Plane giữ nguyên toàn bộ nét vẽ 2D và ràng buộc bên trong Sketch, chỉ cho chọn mặt phẳng đích hợp lệ đứng trước Sketch đó rồi tự cập nhật toàn bộ khối 3D con.
- destination: Cập nhật mặt phẳng chủ của Sketch mà không vào chế độ vẽ 2D
- return_context: Giữ nguyên cây lịch sử phía sau.
- cancellation: Esc hoặc Cancel.

### N03 — Kéo Rollback Bar Lên Giữa Lịch Sử -> Tạo Feature Mới Chèn Giữa -> Kéo Rollback Về Cuối (Roll to End)

- rule: Khi kéo thanh Rollback về trước Fillet1, các bước từ Fillet1 trở đi tạm ẩn; mọi lệnh Sketch/Extrude/Cut/Hole thực hiện lúc này được chèn ngay trước Fillet1; kéo thanh Rollback về cuối tự động chạy lại Fillet1 trên hình học mới.
- destination: Trạng thái Rollback tạm thời trên cùng PartDocument
- return_context: Roll to End khôi phục đầy đủ chuỗi lịch sử.
- cancellation: Ctrl+Z hoàn tác thao tác kéo hoặc chèn.

### N04 — Cảnh Báo Đỏ/Vàng Trên Tree/Timeline -> Mở What's Wrong -> Click 'Re-pick Missing Edge…'

- rule: Từ hộp thoại What's Wrong, bấm 'Re-pick Missing Edge…' nhảy thẳng vào thẻ Edit Feature của bước bị lỗi với các cạnh cũ còn sống được giữ nguyên để người dùng chỉ việc click bù cạnh mới.
- destination: Thẻ Edit Feature của bước đang cần sửa tham chiếu
- return_context: Sau khi Update thành công, cờ lỗi tự xóa xanh sạch trên cả Tree và Timeline.
- cancellation: Có thể chọn 'Suppress' để tạm bỏ qua bước lỗi nếu chưa muốn sửa ngay.


## Acceptance

### AC01 — 

- rule: Nháy đúp hoặc chuột phải chọn 'Edit Feature' trên bất kỳ nút Feature nào trong Feature Tree, Scene Browser hoặc ParametricTimelineBar đều mở lại đúng FloatingCommandCard chứa thông số hiện tại của Feature đó kèm Live Preview; sửa thông số và bấm OK tự động chạy PartDocument::recompute() cập nhật chính xác mọi Feature phụ thuộc phía sau; bấm Cancel giữ nguyên 100% trạng thái cũ.

### AC02 — 

- rule: Edit Sketch Plane cho phép chuyển một Sketch đã có sang Reference Plane / Planar Solid Face hợp lệ khác (có nút Flip Normal và chặn vòng lặp phụ thuộc Cha-Con) và tự động tính lại các khối Extrude/Cut/Hole sinh ra từ Sketch đó.

### AC03 — 

- rule: Suppress / Unsuppress và Delete hoạt động đồng bộ trên cả Tree lẫn Timeline (có Undo/Redo đầy đủ và hộp cảnh báo rõ ràng khi xóa Feature đang có con phụ thuộc).

### AC04 — 

- rule: Thanh Rollback Bar cho phép lùi lịch sử về bước bất kỳ, chèn Feature mới vào đúng vị trí giữa lịch sử rồi Roll to End thành công, và trạng thái Suppress/Rollback được lưu/nạp chuẩn xác trong .tcproj v2.

### AC05 — 

- rule: Khi thay đổi hình học phía trước làm đứt tham chiếu cạnh/mặt ở bước sau, nút bị ảnh hưởng hiện rõ cảnh báo và hộp What's Wrong cho phép mở thẳng chế độ Re-pick tham chiếu hoặc Suppress mà không văng hay treo ứng dụng.

### AC06 — 

- rule: 100% CTest hiện hữu + unit/integration test vòng lặp lịch sử tham số cho INS-SW-04 PASS, 0 vi phạm check_guardrails.ps1, và kiểm thử thực tế bằng Windows Computer Use trên TubeCAD.exe PASS.


## Open dependencies

- Với các Feature tạo ống ở Tab 4 (BentTube / CutWeld / Gusset), cơ chế nháy đúp sửa lại thông số trên Roll Cage Dock & Scene Browser có thể nối chung một chuẩn tín hiệu editRequested để trải nghiệm xuyên suốt từ Tab 2 -> Tab 3 -> Tab 4.

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
