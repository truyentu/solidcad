# 08 — Master Roadmap: Lộ Trình Tổng Thể 6 Giai Đoạn (Phase 0 → Phase 5)

- **Ngày lập:** 2026-11-24
- **Phiên bản:** `1.0 — Master Execution Roadmap (Draft for Review)`
- **Tài liệu gốc:** [00-INDEX-AND-GOALS.md](00-INDEX-AND-GOALS.md) | [06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md](06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md) | [07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md](07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md)
- **Liên kết truy vết 100 Checklist IDs:** [ROADMAP.md](../upgrades/mini-cad/ROADMAP.md) | [checklist-mini-cad-scan-design-2026-11-08.md](../checklist-mini-cad-scan-design-2026-11-08.md)

---

## 1. Nguyên Tắc Thiết Kế Lộ Trình (Tránh Bẫy Dự Án Dài Hơi)

1. **Mỗi Phase đều ra sản phẩm dùng được ngay (Shippable Value):** Không có giai đoạn nào viết hàng chục ngàn dòng code ngầm mà không kiểm chứng được trên file STL hoặc ống thật. Cuối mỗi Phase đều có bộ tiêu chí **Headless CTest** và **Thao tác GUI thực tế** rõ ràng.
2. **Dọn nợ kỹ thuật đi song song tính năng (`Strangler Fig`):** Không đóng băng dự án nhiều tháng để viết lại từ đầu; mỗi Phase đều thu gọn thêm một phần nợ cũ giữa `src/` và `libs/` rồi **hạ trần `guardrails_baseline.json`** để không bao giờ phình ngược lại.
3. **100% ánh xạ kín 48 Functions:** Mọi hàm từ `(01)` đến `(48)` trong [06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md](06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md) đều có đúng 1 chủ sở hữu (Phase + Milestone), đồng thời giữ ổn định toàn bộ 100 Checklist IDs cũ (`F/S/R/K/B/T/Q`).
4. **Tách biệt cứng Module Trải Ống Ngoài:** Mọi Phase từ `0..4` không chạm vào thuật toán trải phẳng ống cong prototype cũ; Phase 5 chỉ cắm module trải ống từ project chuyên biệt của bạn vào qua `ITubeUnfoldAdapter`.

---

## 2. Sơ Đồ Đường Găng & Phụ Thuộc Giữa Các Phase

```mermaid
flowchart LR
    P0["Phase 0 (G0 Core)<br/>Kiến trúc 4 tầng, Khung UI Fusion,<br/>Sửa 4 lỗi P0 & Strangler Chặng B"]
    P1["Phase 1 (G1)<br/>STL Reference, Datum Point-Line-Plane,<br/>Live Slice & Strangler Chặng C"]
    P2["Phase 2 (G2A)<br/>2D Sketch 3D-Plane,<br/>SolveSpace & Smart Fit STL"]
    P3["Phase 3 (G2B — W1 Done)<br/>3D Solid Bracket/Hardware,<br/>Up-to-STL, Split Body, DXF/STEP"]
    P4["Phase 4 (G3 — W2 Done)<br/>Roll Cage Bent/Straight,<br/>2-Click/Auto-Notch ID/OD, Tab&Slot, TIG"]
    P5["Phase 5 (G4 — Closed-Loop)<br/>Cắm ITubeUnfoldAdapter,<br/>Full Assembly, Production Pack & .tcjob"]

    P0 --> P1
    P0 --> P2
    P1 --> P2
    P2 --> P3
    P1 --> P4
    P3 --> P4
    P4 --> P5
    P3 --> P5
```

---

## 3. Chi Tiết 6 Giai Đoạn, 48 Functions & Mục Tiêu Thu Gọn Nợ Kỹ Thuật

### Phase 0 — Nền Kiến Trúc, Khung Giao Diện Fusion 360 & Sửa Lỗi Lõi P0 (`Gate G0`)

- **Mục tiêu cốt lõi:** Lắp xong "đường ray" chuẩn 4 tầng để 48 functions phía sau cắm vào không đụng `MainWindow.cpp`; vá dứt điểm 4 lỗi nền tảng P0 đã phát hiện từ audit; hoàn tất kiểm chứng GUI mở đầu trên máy hiện tại.
- **Map Checklist IDs cũ:** `F01–F12`, `Q01–Q02` (`SC-G0-01` phần GUI còn lại + `SC-G0-02..11`).
- **Map Functions (06):** Nền giao diện cho toàn bộ 5 Vùng + cơ sở HUD `(08)` (Độ mờ/Khóa chọn STL) + giao thức 4 nhịp `ICadCommand / IInteractiveTool / PropertySchema`.
- **Các cụm Milestone (`M0-01` → `M0-06`):**
  - `M0-01` — **Hợp nhất CMake Core (`Strangler Chặng B1`):** Gom `src/core/{tube,occt,datum,export,import}` thành thư viện tĩnh `TubeCAD.LegacyCore` dùng chung giữa `TubeCAD.exe`, `tubecad_worker.exe` và CTests (xóa compile lặp 35 file).
  - `M0-02` — **Khung `CommandRegistry`, `IInteractiveTool`, `PropertySchema` & `QUndoStack`:** Dựng bộ xương Tầng 4 (`FloatingCommandCard` tự sinh, `SelectionArbitrator` 5 mức ưu tiên, PreviewActor lifecycle tự dọn khi `Cancel/Commit`).
  - `M0-03` — **Khung Cửa Sổ 5 Vùng Chuẩn Autodesk Fusion 360 (`Photo Booth` + `Dark Sky` + SVG HIG Icons):** Chuyển `MainWindow` sang bố cục 5 vùng đã duyệt (`DEC-SC-019`), kết nối các chức năng đang chạy sẵn và rút gọn `MainWindow.cpp` từ `3,866` xuống `< 1,800` dòng (bước 1 của Strangler).
  - `M0-04` — **Sửa 2 Lỗi P0 Hình Học (`SC-G0-02` & `SC-G0-03`):** Hệ trục Sketch 3D tổng quát `(Origin, U, V, N)` chạy đúng trên mọi mặt phẳng nghiêng/offset (bỏ giả định `Z=0`); tách cứng `ImmutableRawMesh` bất biến khỏi `DisplayLodMesh` + HUD độ mờ/khóa chọn `(08)`.
  - `M0-05` — **Sửa Lỗi P0 Body Ownership & Solid (`SC-G0-04` & `SC-G0-05`):** Chuẩn hóa `PartDocument` không trộn intermediate consumed shapes, sửa `Symmetric Extrude`, dựng khung `TopoRef` định danh mặt/cạnh bền vững và quản lý trạng thái lỗi/stale trong Feature DAG.
  - `M0-06` — **Native Project Save/Load v2 & Đóng Gate G0 (`SC-G0-06..11`):** Lưu/mở trọn vẹn Document (Scan Ref + Datum + Sketch + Body + Tube) không mất lịch sử, xuất single-body STEP sạch, và đóng kiểm chứng GUI mở `PG1_aligned.stl` mượt.
- **Tiêu chí ra khỏi Phase 0 (Exit Gate):**
  - `100%` CTest (bao gồm `ArchitectureGuardrailsTest` + test mặt phẳng nghiêng + test Raw vs LOD + test Body Ownership) PASS.
  - Mở `TubeCAD.exe` hiển thị giao diện Fusion 360 5 vùng, load `PG1_aligned.stl` (366 MB) không treo UI, mở/lưu lại dự án giữ đúng hình học.

---

### Phase 1 — Tham Chiếu STL & Hệ Chuẩn `Point → Line → Plane + Live Slice` (`Gate G1`)

- **Mục tiêu cốt lõi:** Giải quyết triệt để nỗi đau xử lý STL thực địa kiểu **Xtract3D + Mesh2Surface** — biến file scan khoang xe hàng triệu tam giác thành hệ tọa độ và lát cắt chuẩn xác trong vài phút.
- **Map Checklist IDs cũ:** `S01, S03–S07, S09–S12, R01–R12, Q06`.
- **Map Functions (06):** **`(01), (03), (04), (05), (06), (07), (08), (09), (10), (11), (12), (13), (14), (15), (16), (17), (18), (46a)`** *(18 functions)*.
- **Thu gọn nợ kỹ thuật (`Strangler Chặng C`):** Tạo thư viện Tầng 1 **`TubeCAD.Scan`** (thuần C++17 + Eigen3 + BVH/Kd-Tree, `0%` VTK), rút toàn bộ thuật toán lưới/RANSAC ra khỏi `src/core/{stl,pcl,centerline}` để giảm allowlist VTK từ `7` về `0`.
- **Các cụm Milestone (`M1-01` → `M1-06`):**
  - `M1-01` — **Smart STL Import `(01)` & Display LOD Engine:** Hộp thoại nạp STL hiện trước `Bounding Box`, cảnh báo đơn vị `mm/inch/m`, tải bất đồng bộ tách `ImmutableRawMesh` (Tầng 1) + `DisplayLodMesh` 60 FPS (Tầng 3).
  - `M1-02` — **Scan Prep & Quick Measure `(03), (04), (07), (46a)`:** `2-Point Caliper Scale Check`, `Workzone Crop Box` kéo mặt trực tiếp trong 3D, `Clean Islands` ẩn rác rời, và thước đo nhanh `Measure` trên HUD.
  - `M1-03` — **Vehicle Alignment `(05), (06)`:** Căn hệ trục xe `3-2-1` (Plane → Axis → Origin) và tự tìm `Symmetry Plane` đối xứng trái/phải xe.
  - `M1-04` — **Smart Selection (Anti-Bleed) & Core Datums `(09), (10), (13), (15)`:** Chọn vùng `Point / 3-Pt Rim / Paint Brush / Magic Wand` có lọc hướng mặt `Camera-Facing` chống xuyên vách tôn; trích `Point`, `Hole Center`, `Line` và `Best-Fit Plane` kèm hiển thị độ lệch `RMS (mm)` + tô màu độ phẳng.
  - `M1-05` — **Pro Hardware Extractors `(11), (12), (14)`:** `1-Click Stud/Bolt Extractor` (bắt trụ bu-lông nhô ra + điểm gốc mặt bích), `Sphere Target Extractor`, và `Fit Cylinder/Tube Axis` (RANSAC + nonlinear refinement).
  - `M1-06` — **Construct Planes & Live Section Engine `(16), (17), (18)`:** `Construct Plane` (3-Point, Point+Normal, Line+Point), `Offset / Angle / Mid-Plane`, và **`Live Section Slice`** cắt ngang lưới STL theo thời gian thực kèm tùy chọn `Auto-Clip Foreground` tự ẩn STL chắn trước mặt phẳng đang làm việc.
- **Tiêu chí ra khỏi Phase 1 (Exit Gate):**
  - Headless CTest trên synthetic fixtures + vùng mẫu cắt từ `PG1_aligned.stl`: sai số fit mặt phẳng/trụ/bu-lông `≤ 0.05 mm` trên lưới nhiễu chuẩn, cắt lát `Live Section` phản hồi `< 50 ms` trong `Workzone Crop Box`.
  - **Giá trị dùng thật:** Nạp scan xe thật, căn trục 3-2-1, trích lỗ bắt ốc & mặt bích, xuất mặt cắt chuẩn làm gốc thiết kế.

---

### Phase 2 — Môi Trường 2D Sketch Tham Số trên Mọi Mặt Phẳng 3D (`Gate G2A`)

- **Mục tiêu cốt lõi:** Vẽ biên dạng 2D nhanh như Shapr3D nhưng chặt chẽ ràng buộc tham số như SolidWorks (`SolveSpace`), tận dụng trực tiếp vết cắt STL.
- **Map Checklist IDs cũ:** `K01–K05, K08, K11–K12, Q03`.
- **Map Functions (06):** **`(19), (20), (21), (22), (23), (24), (25), (26), (27), (28), (29), (30)`** *(12 functions)*.
- **Thu gọn nợ kỹ thuật:** Thu gọn `libs/TubeCAD.Model/src/Sketch/Sketch.cpp` (`781` → `< 500` dòng bằng cách tách Sketch Entities / Loop Finder / OCCT Wire Builder) và rút gọn `SketchVisualizer.cpp` (`1,359` → `< 550`).
- **Các cụm Milestone (`M2-01` → `M2-03`):**
  - `M2-01` — **Core 2D Primitives, SolveSpace & Closed Profile Shading `(19), (20), (21), (29), (30)`:** `Line` + `Construction [X]`, `Corner/Center Rect`, `Circle/Arc`, bộ ràng buộc `SolveSpace` đầy đủ (báo DOF & đổi màu `Under/Fully/Over-constrained`), `Smart Dimension` nhập số trực tiếp, và thuật toán tự tìm & tô màu miền kín (`Closed Profiles`) chọn bấm 1 click.
  - `M2-02` — **Fabrication 2D Tools `(22), (25), (26), (27), (28)`:** Lỗ hạt đậu `Slot`, `Polygon`, `Trim/Extend`, `Offset 2D`, `Fillet 2D` kèm **`Corner Relief ("Mouse Hole")`** né góc mối hàn, và `Mirror / Pattern 2D`.
  - `M2-03` — **Scan & 3D-to-2D Projection `(23), (24)`:** **`Smart Fit-Segment`** click/quét trực tiếp lên đường vết cắt `Live Section` của STL để biến điểm rời thành `Line/Arc/Circle` chuẩn CAD; `Project 3D Entities` & `Intersection Curve` từ B-Rep/Datum có liên kết cập nhật tham số.
- **Tiêu chí ra khỏi Phase 2 (Exit Gate):**
  - Headless CTest kiểm tra SolveSpace giải chính xác trên mặt phẳng nghiêng bất kỳ (XY, XZ, 37° oblique), `Closed Profile` tách đúng đa miền có lỗ bên trong (`outer + inner wires`), và `Corner Relief` tạo biên dạng kín sạch cho OCCT wire.

---

### Phase 3 — 3D Solid Modeling cho Bracket, Tai Gá & Phụ Tùng (`Gate G2B — Nghiệm Thu Workflow W1`)

- **Mục tiêu cốt lõi:** Thiết kế trọn vẹn mọi loại chân đế, tai gá, cùm kẹp 2 nửa, bản mã ôm khít bề mặt STL và xuất ngay ra `STEP` + `DXF` đi cắt laser tôn / gia công CNC.
- **Map Checklist IDs cũ:** `B01–B02, B04–B05, B14, Q05, Q08, Q10`.
- **Map Functions (06):** **`(02), (31), (32), (33), (34), (35), (36), (37), (38), (39)`** + nền xuất `Single-Part STEP & 2D Flat DXF` *(10 functions)*.
- **Thu gọn nợ kỹ thuật:** Thay thế hoàn toàn các nút stub cũ (`CutExtrude`, `Revolve`, `Fillet`, `Chamfer`) bằng các Vertical Feature Packages thật; tiếp tục rút `MainWindow.cpp` xuống `< 900` dòng.
- **Các cụm Milestone (`M3-01` → `M3-05`):**
  - `M3-01` — **Unified Extrude / Cut + 3D Gizmo `(31)`:** Gộp `New Body / Join / Cut / Intersect`, `Blind / Symmetric / Through All`, và tính năng đặc sản **`Up-to-STL Surface + Weld Offset Gap`** (tự kéo tấm/tai gá chạm bề mặt lưới STL trừ khe hở hàn).
  - `M3-02` — **Revolve, Sweep & Loft `(32), (33)`:** Xoay tròn chi tiết tiện/bushing (`Revolve`) và tạo gân chuyển tiếp (`Sweep`, `Loft` cơ bản giữa 2–3 mặt cắt).
  - `M3-03` — **Hole Wizard + Wrench Clearance & Edge Finishing `(34), (35)`:** Lỗ tiêu chuẩn (Simple / Counterbore / Countersink / Threaded) kèm **bóng mờ kiểm vùng lọt đầu khẩu tuýp/cờ-lê (`Virtual Wrench Clearance`)**; `Fillet` & `Chamfer` chọn cạnh trực tiếp có live preview và xử lý an toàn khi bán kính vượt giới hạn.
  - `M3-04` — **Direct Push-Pull, Boolean/Split & Pattern 3D `(36), (37), (38)`:** `Offset Face (Push-Pull)`, `Shell`, `Combine`, **`Split Body`** (cắt đôi khối thành cùm kẹp 2 nửa kèm khe siết), `Mirror / Linear / Circular Pattern 3D`.
  - `M3-05` — **External STEP Hardware & W1 Shop Export `(02), (39)`:** Import phụ tùng STEP ngoài (ghế, bình dầu, két nước), `Move / Rotate / Align` định vị lên khung xe; xuất sạch từng `Part STEP` và `Flat Plate DXF 1:1` (chỉ Line/Arc/Circle, không nét trùng).
- **Tiêu chí ra khỏi Phase 3 (Exit Gate — ĐÓNG WORKFLOW W1!):**
  - Thiết kế hoàn chỉnh 1 bộ Bracket gá thực tế trực tiếp trên mặt nghiêng của `PG1_aligned.stl` (có `Up-to-STL + 1.5 mm gap`, lỗ bu-lông, `Fillet`, `Split Body`), nháy đúp Timeline đổi kích thước toàn bộ khối cập nhật sạch (`0` lỗi B-Rep), và mở kiểm tra file `.step` + `.dxf` xuất ra đạt chuẩn cắt laser tôn.

---

### Phase 4 — Roll Cage Thực Chiến, Ngàm `2-Click / Auto-Notch` & Liên Kết Bản Mã (`Gate G3 — Nghiệm Thu Workflow W2`)

- **Mục tiêu cốt lõi:** Dựng hoàn chỉnh khung Roll Cage / ống cong + thanh thẳng tích hợp ăn khớp với Bracket/Gusset, cắt ngàm siêu nhanh có bù thành ống chuẩn Laser và kiểm lỗi gia công trước khi uốn.
- **Map Checklist IDs cũ:** `T01–T14, B13, Q04, Q07, Q09, Q11`.
- **Map Functions (06):** **`(40), (41), (42), (43), (44), (45), (46b)`** + phần quản lý Thư viện khuôn `CLR` của **`(47)`** *(8 functions)*.
- **Thu gọn nợ kỹ thuật:** Tách nhỏ `RollCageDock.cpp` (`2,122` → `< 500` dòng, đẩy logic vào `CommandRegistry` tools), `RollCageProject.cpp` (`1,252` → tách TubeGraph / BendValidator / Serializer), và hoàn tất rút `MainWindow.cpp` xuống mục tiêu **`< 400` dòng**!
- **Các cụm Milestone (`M4-01` → `M4-05`):**
  - `M4-01` — **Dual Tube Semantics & CLR Die Validator `(41), (42), (47a)`:** Phân tách cứng **`BentTube`** (ống uốn liên tục gắn khuôn `CLR` + báo đỏ ngay khi đoạn thẳng ngắn hơn `Min Clamp Length` hoặc góc uốn vượt giới hạn) và **`CutWeldMember`** (thanh thẳng hàn nối); hỗ trợ đường tâm bám điểm 3D/Datum từ STL.
  - `M4-02` — **`2-Click Quick Notch` với Bù Thành Laser ID/OD `(43)`:** Click 1 chọn ống bị cắt → Click 2 chọn ống cắt → hiện ngàm preview + thanh mini-bar nổi **`[⇄ Flip | Cope / Miter | Weld Gap | Laser ID / OD]`** (xử lý chuẩn hình học tiếp tuyến bằng cutter extension, tránh lỗi `BRepAlgoAPI_Cut`).
  - `M4-03` — **`Auto-Notch All` Toàn Khung `(44)`:** Tự động quét đồ thị giao cắt của toàn khung Roll Cage, xác định ống chính (Master) vs ống nhánh (Branch), áp dụng ngàm đồng loạt kèm danh sách chẩn đoán từng nút giao để người dùng tinh chỉnh ngoại lệ.
  - `M4-04` — **Bracket–Tube Integration & 3D-Printed Welding Jigs `(40), (45)`:** `Corner Gusset` (bản mã tam giác tự ôm theo 2 ống giao nhau), **`Tab & Slot`** tự khoét rãnh có bù khe hở lắp ráp trên thành ống/tấm, `Mirror Tube` qua mặt phẳng đối xứng xe, và sinh cục cữ định vị góc hàn in 3D (`Welding Jig STL`).
  - `M4-05` — **DFM Collision & TIG Torch Clearance `(46b)`:** Bản đồ màu khoảng hở giữa toàn khung ống/Bracket với vỏ xe STL (báo đỏ vùng cấn < ngưỡng an toàn) và kiểm tra không gian luồn mỏ hàn TIG quanh mỗi mối nối ngàm.
- **Tiêu chí ra khỏi Phase 4 (Exit Gate — ĐÓNG WORKFLOW W2!):**
  - Headless CTest định lượng cho `2-Click Notch` (`ID` vs `OD` envelope, góc 30°/60°/90°, khe hở hàn `0 / 1.0 mm`, `BRepCheck_Analyzer::IsValid() == true`), `Min Clamp Length` đỏ/xanh chính xác, `Tab & Slot` ăn khớp dung sai `±0.05 mm`.
  - **Giá trị dùng thật:** Dựng trọn 1 cụm Roll Cage + chân đế gá lên `PG1_aligned.stl`, chạy `Auto-Notch All`, kiểm không cấn vỏ xe và không cấn mỏ hàn TIG.

---

### Phase 5 — Ghép Cổng Module Trải Ống Ngoài & Xuất Gói Controller Khép Kín (`Gate G4 — Closed-Loop Ecosystem`)

- **Mục tiêu cốt lõi:** Khép kín vòng đời `Scan → CAD → Laser + CNC Tube Bender` bằng cách cắm project trải ống riêng của bạn vào `ITubeUnfoldAdapter` và hoàn thiện Workspace **`FABRICATE / CAM`**.
- **Map Checklist IDs cũ:** Các mục `G4` + `Q12`.
- **Map Functions (06):** Phần đồng bộ `.tccalib` của **`(47)`** + toàn bộ **`(48)`** *(Full STEP Assembly, Production Pack, FABRICATE Split-View, 6m Bar Nesting, `.tcjob`)*.
- **Các cụm Milestone (`M5-01` → `M5-04`):**
  - `M5-01` — **Cắm Module Trải Ống Ngoài (`ITubeUnfoldAdapter`):** Hoàn thiện hợp đồng payload (`TopoDS_Shape` ống có ngàm + đường tâm chưa làm tròn + `ChuckDatum (s=0, Theta=0)` + đường khắc `Etching`), kết nối module từ project riêng của bạn và chạy bộ kiểm chứng hồi quy trên ống cong thật.
  - `M5-02` — **Workspace `FABRICATE / CAM` Split-View:** Giao diện chia đôi chuẩn BLM ArTube (Trái: Ống cong 3D + Bảng YBC/LRA; Phải: Phôi ống thẳng trải laser + biểu đồ xếp cây `6m Bar Nesting` tối ưu phế liệu trừ vùng kẹp chết `dead-zone`).
  - `M5-03` — **Open CAD & Shop `Production Pack` `(48a)`:** Xuất `Full STEP Assembly (TKXCAF)` giữ nguyên cấu trúc tên Part/Tube và màu sắc (tự loại STL & khối trung gian); 1 click xuất `Production Pack` tự phân thư mục `DXF` theo chiều dày tôn (`Steel_3.0mm`, `Steel_5.0mm`...), `1:1 Print PDF` có ô kiểm chuẩn `50×50 mm`, `Welding Jig STL` và `BOM_CutList.csv`.
  - `M5-04` — **Gói Lệnh One-Pass `.tcjob` & Hiệu Chuẩn Ngược `.tccalib` `(47b), (48b)`:** Đóng gói `.tcjob` khóa cứng trục `Y/s = 0` & `B/Theta = 0` kèm lớp `MODE_ETCH` (khắc mã ống, vạch hàn Bracket) + `MODE_CUT_INNER` + `MODE_CUT_END` + `bendOperations`; đọc file hiệu chuẩn thực nghiệm `.tccalib` (springback/elongation) từ Controller máy uốn cập nhật ngược về thư viện khuôn.
- **Tiêu chí ra khỏi Phase 5 (Exit Gate — KHÉP KÍN HỆ SINH THÁI!):**
  - Xuất `Full STEP Assembly` mở chuẩn trong SolidWorks/Fusion 360; xuất `.tcjob` vượt qua schema validator & đồng bộ gốc Chuck `0° / 0 mm` nạp thẳng được xuống Controller máy cắt Laser + uốn ống.

---

## 4. Bảng Tổng Hợp Truy Vết Toàn Bộ 48 Functions

| Phase | Gate cũ | Số Functions | Danh sách Function IDs (`06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md`) | Mục tiêu `MainWindow.cpp` |
|---|---|---|---|---|
| **Phase 0** | `G0` | **1** (+Nền UI) | Khung 5-Zone Fusion UI, `CommandRegistry`, `SelectionArbitrator`, sửa 4 lỗi P0, **`(08)`** HUD STL | `3,866` → `< 1,800` dòng |
| **Phase 1** | `G1` | **16.5** | `(01), (03)–(07), (09)–(18), (46a)` *(Scan Prep, Datum, Live Slice, Measure)* | `< 1,400` dòng *(VTK core = 0)* |
| **Phase 2** | `G2A` | **12** | `(19)–(30)` *(Full 2D Sketch + SolveSpace + Smart Fit STL)* | `< 1,200` dòng |
| **Phase 3** | `G2B (W1)` | **10** | `(02), (31)–(39)` *(3D Solid Bracket/Hardware + nền xuất Single-Part STEP/DXF của `48`)* | `< 900` dòng |
| **Phase 4** | `G3 (W2)` | **7** | `(40)–(45), (46b), (47a)` *(Roll Cage + 2-Click/Auto-Notch + TIG + Jig + CLR Lib)* | **`< 400` dòng** *(mục tiêu cuối)* |
| **Phase 5** | `G4 (CAM)` | **1.5** | `(47b), (48)` *(ITubeUnfoldAdapter + Split CAM + Assembly + Production Pack + `.tcjob` / `.tccalib`)* | Giữ nguyên `< 400` dòng |
| **Tổng cộng** | **`G0–G4`** | **`48.0 / 48`** | **Đủ 100% 48 mã gốc** *(trong đó `46` chia `46a/46b` và `47` chia `47a/47b`, không trùng đếm)* | Giảm `> 89%` God Class |

---

## 5. Thứ Tự Tài Liệu Tiếp Theo (Bước 3 & Bước 4 Trước Khi Code)

Theo quy tắc không viết hàng trăm trang spec rỗng dễ lệch nhau:
1. **Bước 3 (Ngay sau khi chốt Master Roadmap này):** Viết 2 tài liệu kỹ thuật trọng tâm giải quyết trọn vẹn câu hỏi *"UI khớp workflow ra sao và thuật toán các lệnh chạy thế nào?"*:
   - `09-INTERACTION-AND-STATE-MACHINE-SPEC.md` — Đặc tả cơ chế tương tác: `SelectionArbitrator`, máy trạng thái 4 nhịp của từng nhóm lệnh, cơ chế `PropertySchema → FloatingCommandCard`, `On-Canvas Mini-Bar`, `Live Preview` và `Undo/Redo`.
   - `10-GEOMETRY-AND-MATH-ALGORITHMS-SPEC.md` — Đặc tả thuật toán toán học & hình học chi tiết cho 4 trụ cột: Scan Fitting & Live Slice (`Eigen`/BVH/RANSAC), 2D Sketch 3D-Frame & Loop Finder (`SolveSpace`), 3D Solid & `Up-to-STL` (`OCCT`), và `2-Click/Auto-Notch ID/OD` + `TIG Clearance`.
2. **Bước 4 (Bóc tách Milestones Thực Thi):** Chia chi tiết **Phase 0 (`M0-01` → `M0-06`)** thành từng Vertical Slice có danh sách file cụ thể, đầu vào/ra và bài test TDD định lượng — sau đó mới bắt đầu viết dòng C++ đầu tiên ở `M0-01`.
