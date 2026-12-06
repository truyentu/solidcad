# INS-SW-06 / B01 — Hoàn Thiện 2D Sketcher: Fillet/Chamfer (Virtual Sharp), Mirror, Linear/Circular Pattern, Polygon & Rect Flyout

## Approved scope

Design approval only. Product implementation and destination layouts are not verified by this package.

- layout: v1-sketch-fillet-chamfer, v2-mirror-and-linear-pattern, v3-circular-pattern-polygon-rect
- functions: F01, F02, F03, F04, F05-EXCLUDED
- data: D01, D02, D03
- navigation: N01
- children: NOT_REVIEWED
- acceptance: AC01, AC02, AC03

## User decisions

- DEC-INS-SW-06-B01: đồng ý

## Functions

### F01 — Sketch Fillet & Sketch Chamfer 2D kèm Keep Constrained Corners (Virtual Sharp)

- rule: ADOPT (R42 HIDD_DVE_SKETCH_FILLET.htm, R43 t_Sketching_Sketch_Chamfers.htm): Cho phép click đỉnh góc (Vertex) hoặc 2 đoạn Sketch để bo cung tiếp tuyến (Fillet) hoặc vát góc (Chamfer: Distance-Distance Equal/Asymmetric & Angle-Distance). Khi bật 'Keep Constrained Corners', bảo toàn điểm giao ảo để không làm mất kích thước tổng của hình chữ nhật.
- source: R31 PDF1 + R34 PDF1 (R42, R43)
- trigger: Click nút Fillet2D / Chamf2D trên Ribbon SKETCH 2D -> click đỉnh hoặc 2 cạnh.
- preconditions: 2 cạnh không song song và bán kính/khoảng vát nhỏ hơn chiều dài cạnh.
- data_effect: Cắt xén góc, chèn cung tiếp tuyến / đoạn vát, giữ điểm giao ảo construction nếu có ràng buộc và gắn Equal cho chuỗi góc cùng bán kính.
- cancel_or_failure: Báo rõ nếu bán kính vượt quá chiều dài đoạn ngắn nhất; Ctrl+Z hoàn tác từng góc.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v1-sketch-fillet-chamfer"]

### F02 — Mirror Entities 2D (Copy Toggle & Ràng buộc Symmetric tự động)

- rule: ADOPT (R44/R45 HIDD_DVE_SKETCH_MIRRORING.htm): Chọn các thực thể cần đối xứng và đường trục gương (Centerline hoặc Line bất kỳ); checkbox 'Copy' giữ hoặc xóa bản gốc; tự gắn ràng buộc Symmetric trong SolveSpace.
- source: R31 PDF2 (R44, R45)
- trigger: Click nút Mirror trên SKETCH 2D.
- preconditions: Có ít nhất 1 thực thể và 1 đường thẳng làm trục đối xứng.
- data_effect: Gọi SketchFabOps::mirrorEntities2D + thêm ràng buộc Symmetric giữa các cặp điểm.
- cancel_or_failure: Esc hủy không thay đổi Sketch.
- gate: ADOPT_APPROVED_CANDIDATE
- variant_ids: ["v2-mirror-and-linear-pattern"]

### F03 — Linear & Circular Sketch Pattern kèm Instances to Skip

- rule: ADOPT (R46/R47 hidd_dve_sketch_pattern_linear/circular.htm): Hỗ trợ mảng thẳng 2 phương (Spacing, Count, Angle, Reverse) và mảng tròn quanh Origin hoặc điểm bất kỳ (360° Equal Spacing, Count) kèm danh sách chỉ số bỏ qua 'Instances to Skip'.
- source: R31 PDF2 + R34 PDF1 (R46, R47)
- trigger: Click nút Pattern trên SKETCH 2D -> chọn chế độ Linear 2D hoặc Circular 2D.
- preconditions: Có thực thể hạt giống (seed) được chọn hoặc miền kín cuối cùng.
- data_effect: Sinh các bản sao chính xác trong 1 bước QUndoCommand và cập nhật ClosedProfileFinder.
- cancel_or_failure: Count < 2 báo lỗi xác thực nhẹ trên thẻ lệnh.
- gate: ADOPT_APPROVED_CANDIDATE

### F04 — Polygon (3..40 cạnh Nội/Ngoại tiếp) & Menu gộp Rect ▾ trên Ribbon

- rule: ADOPT + ADAPT (R48 t_sketching_polygons.htm): Bổ sung công cụ Polygon (chọn số cạnh 3..40, đường tròn nội tiếp Inscribed cho cỡ cờ-lê đai ốc hoặc ngoại tiếp Circumscribed) và menu thả 'Rect ▾' (Center Rect / Corner Rect / 3-Point Skew Rect) giữ trọn dải SKETCH 2D gọn trong 1366 px.
- source: R31 PDF3 (R48 t_sketching_polygons.htm)
- trigger: Click Polygon hoặc Rect ▾ trên nhóm DRAW.
- preconditions: Đang ở chế độ SKETCH 2D.
- data_effect: Tạo đa giác đều kèm vòng tròn construction nội/ngoại tiếp hoặc hình chữ nhật đúng kiểu chọn.
- cancel_or_failure: Esc hủy thao tác đang kéo.
- gate: ADAPT_APPROVED_CANDIDATE

### F05-EXCLUDED — Danh mục Chủ động Loại bỏ (EXCLUDE) khỏi Gói INS-SW-06

- rule: EXCLUDE (intentional-difference): Loại bỏ Dynamic Mirror tự nhân đôi mọi nét về sau dễ gây rối, Parallelogram hiếm dùng và Sketch Driven Pattern trong 2D.
- source: R31 PDF1..3 (selective Inspire scope)
- gate: EXPLICIT_EXCLUDE


## Data

### D01 — keepConstrainedCorners

- meaning: Cờ giữ điểm giao ảo khi bo/vát góc 2D
- source: SketchFilletChamferTool
- units: bool
- direction: read/write
- validity: true/false

### D02 — skippedInstanceIndices

- meaning: Tập chỉ số phần tử bị bỏ qua trong Linear/Circular Sketch Pattern
- source: SketchPatternTool
- units: 0-based indices
- direction: read/write
- validity: 1 <= idx < totalInstances

### D03 — polygonInscribed

- meaning: Chế độ đường tròn nội tiếp (Across Flats) hay ngoại tiếp của đa giác
- source: SketchPolygonTool
- units: enum
- direction: read/write
- validity: 3 <= sides <= 40, radius > 0


## Navigation

### N01 — SKETCH 2D Ribbon -> Rect ▾ Flyout & Pattern/Fillet Cards

- rule: Chọn kiểu Rect đổi ngay công cụ vẽ; chọn Fillet2D/Chamf2D/Mirror/Pattern/Polygon mở FloatingCommandCard bên phải không che tâm Sketch.
- destination: Active 2D Sketch Tool
- return_context: SKETCH 2D
- cancel: Esc / Cancel


## Acceptance

### AC01 — 

- rule: Bo tròn 4 góc hình chữ nhật có kích thước 140×90 mm với Keep Constrained Corners = ON giữ nguyên kích thước 140×90 và DOF không bị báo lỗi.
- expected: ClosedProfileFinder nhận đúng 1 miền kín bo tròn 4 góc hợp lệ để Extrude.

### AC02 — 

- rule: Mirror, Linear Pattern và Circular Pattern (kể cả có Instances to Skip) hoạt động mượt, hỗ trợ Undo/Redo nguyên tử.
- expected: Sinh đúng số lỗ/biên dạng mong muốn.

### AC03 — 

- rule: Toàn bộ thanh Ribbon SKETCH 2D ở 1366×768 không có bất kỳ nhãn nào bị cắt '...'.
- expected: 0 nhãn bị cắt chữ ở 1366×768.


## Open dependencies

- None recorded.

## Evidence

See BASELINE.json for exact source/artifact hashes and approval records. Rendered or captured does not mean visually inspected. Acceptance criteria are not passing test results.
