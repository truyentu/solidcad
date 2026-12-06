# Nghiên cứu Pain Points Người Dùng Thực Tế & Cross-Product Benchmark — Surface / Sub-D & Scan-to-CAD

- **Ngày:** 2026-12-05
- **Mục đích:** Tiền đề bắt buộc trước khi lập hồ sơ `Inspire` (`INS-SF-01..04`) cho Workspace **Surface / Sub-D & Scan Retopo** của TubeCAD theo chuẩn `Upgrade-Beyond-Copy` (`parity-and-upgrade-methodology.md`).
- **Nguồn khảo sát thực tế (11 truy vấn web sâu trên cộng đồng kỹ sư & nhà thiết kế):**
  - Reddit: `r/SolidWorks`, `r/Fusion360`, `r/3DScanning`, `r/rhino`, `r/Plasticity3D`, `r/CAD`, `r/blender`, `r/quicksurface`
  - Diễn đàn kỹ thuật: Autodesk Forums, McNeel Discourse (`discourse.mcneel.com`), tài liệu Power Surfacing / Rhino 8 / QuickSurface / Geomagic Design X.
  - Đối chiếu trực tiếp với kết quả thực nghiệm nội bộ Trình tự A trên `PG1_aligned.stl` ([2026-12-04-surface-poc-p1-p4-report.md](reports/2026-12-04-surface-poc-p1-p4-report.md)).

---

## 1. 10 Pain Points Lớn Nhất Của Người Dùng Surface & Scan-to-CAD Trên Thực Tế

### PP-01 — "Hộp đen lỗi Thicken / Offset / Finish Form" (Nỗi đau số 1 toàn ngành)
- **Nguồn:** `r/SolidWorks`, `r/Fusion360`, `r/rhino`, Autodesk Forums.
- **Vấn đề thực tế:** Người dùng mất hàng giờ nặn bề mặt cong đẹp, nhưng bấm `Thicken` / `Offset` / `Finish Form` chỉ nhận câu lỗi mơ hồ (*"Failed to offset or face could not be deleted"*, *"T-Spline failed to convert — self-intersection"*) mà **không chỉ rõ hỏng ở tọa độ/mặt nào**. Kỹ sư buộc phải cắt đôi mặt thủ công nhiều lần để mò chỗ gấp khúc (`R_local < thickness`) hoặc vùng lưới tự cắt.
- **Điều người dùng mong muốn nhất:** Cảnh báo trực quan **TRƯỚC** khi bấm nút — tô đỏ ngay vị trí có bán kính cong nhỏ hơn chiều dày (`Thickenability / Min-Radius Heatmap`) hoặc mặt bị tự cắt/gập nếp, kèm công cụ sửa cục bộ tại chỗ.

### PP-02 — Đơ Viewport với Scan 5–10M Tam Giác & "Bóng bàn 3 Phần Mềm"
- **Nguồn:** `r/3DScanning`, `r/SolidWorks`, `r/Fusion360`, `r/MechanicalEngineering`.
- **Vấn đề thực tế:** Máy scan cầm tay (Otter, Raptor, Einstar...) xuất lưới 5–10M tam giác khiến SolidWorks/Fusion treo cứng (cắt 1 lát section mất >5 phút). Kỹ sư phải xuất qua lại 3 phần mềm: `MeshMixer/Blender` (dọn & giảm lưới) → `QuickSurface/Rhino` (retopo) → `SolidWorks/Fusion` (cắt lỗ, dựng boss).
- **Lợi thế sẵn có của TubeCAD:** Đã có `ImmutableRawMesh + GridLodBuilder + ScanBvh` (`7.33M` tris load `2 s`, raycast `0.005 ms`, `Live Slice 0.69 ms`) — phải xử lý **trọn gói 1 phần mềm** không cần decimate ngoài.

### PP-03 — Bẫy "Auto-Surfacing Vụn Nát" vs. "Ác Mộng Retopo Thủ Công"
- **Nguồn:** `r/3DScanning`, `r/rhino`, `r/blender`, McNeel Discourse.
- **Vấn đề thực tế:**
  - *Auto-surfacing mù:* tạo hàng ngàn miếng NURBS nhỏ vụn, STEP nặng hàng trăm MB, không thể sửa thiết kế hay fillet.
  - *Vẽ tay toàn bộ (`Boundary Surface` / `RetopoFlow` / `Quad Draw` từ con số 0):* tốn hàng chục giờ, mỏi tay, lag khi lưới nền >100k mặt, đổi tool liên tục.
- **Workflow tối ưu cộng đồng đồng thuận:** **Auto-First, Edit-Second** — tự động bọc lưới Quad sạch ít mặt (`200–800` quads) trong `< 2 s` làm nền, rồi chỉ chỉnh tay cục bộ ở 10% vị trí khó (`Bridge`, `Fill Hole`, `Insert Loop`, `Quad Draw`, `Delete/Relax`).

### PP-04 — Crease "Cứng 0% hoặc 100%" & Bài Toán "Nhiễu Scan vs. Đường Gân Thật"
- **Nguồn:** `r/Fusion360`, `r/3DScanning`, `r/SolidWorks`.
- **Vấn đề thực tế:**
  - Trong Fusion Form, `Crease` là bật/tắt cứng (all-or-nothing), thiếu độ chuyển mượt (`falloff/taper`) → dễ sinh vết nhăn `dart pinch` phá vằn Zebra.
  - Khi scan ốp xe máy/thân xe nhựa: bám quá sát thì chép luôn sóng nhựa cong vênh & nhiễu scan sang khuôn carbon; làm mượt quá thì mất gân dập thiết kế và mặt bắt ốc.
- **Điều người dùng cần:** `Crease Brush` điều chỉnh được độ sắc (`0%..100%` + vuốt mềm đầu mút), kết hợp thanh trượt `Smoothness ↔ Scan Fit` đi kèm **Bản đồ sai số thời gian thực (Deviation Heatmap)** giống QuickSurface/Geomagic Design X.

### PP-05 — Cắt Mép Scan Răng Cưa Thay Vì "Overbuild & Trim"
- **Nguồn:** `r/SolidWorks`, `r/3DScanning`, thực nghiệm Gate 6B trên `PG1_aligned.stl`.
- **Vấn đề thực tế:** Mọi chuyên gia surfacing đều nhấn mạnh nguyên tắc **"Overbuild and Trim"** — không bao giờ cố nắn mặt Sub-D ôm theo đường cắt scan răng cưa; hãy tạo mặt rộng/mượt hơn rồi cắt biên sạch bằng Plane/Curve/Sketch. Viền cắt thô là nguyên nhân hàng đầu khiến `Fillet` viền gãy và khuôn carbon bị gợn mép.

### PP-06 — Gờ Giữa Khi Đối Xứng (Symmetry Seam Ridge) & Lệch Trục Scan
- **Nguồn:** `r/3DScanning`, `r/Fusion360`.
- **Vấn đề thực tế:** Ốp đầu xe/dè xe/capo thực tế bị vênh nhẹ hoặc vỡ một bên. Khi bật Symmetry trên Fusion/Blender, sai số nhỏ ở đỉnh giữa tạo ra sống gờ sắc dọc mặt phẳng đối xứng → lỗi convert Solid hoặc phải chà bả matit thủ công trên khuôn thật.
- **Điều người dùng cần:** Gắn trực tiếp mặt phẳng đối xứng (`Symmetry Plane` ICP đã có sẵn ở Tab 1 TubeCAD) vào chế độ **Live Sub-D Symmetry** có khóa phẳng tiếp tuyến qua trục giữa (`G¹` across symmetry plane) & hàn đỉnh giữa tự động.

### PP-07 — Hộp Đen Tách Rời, Crash Khi Sửa Lại & Gizmo Lệch Góc Camera
- **Nguồn:** `r/SolidWorks` (`Power Surfacing`), `r/Fusion360`, `r/Plasticity3D`.
- **Vấn đề thực tế:**
  - `Power Surfacing` bị phàn nàn hay crash khi lưu → đóng → mở lại sửa Sub-D, và file bị khóa chết nếu đồng nghiệp không mua plugin.
  - `Fusion Edit Form` bị chê tay nắm gizmo phụ thuộc góc nhìn camera, dễ kéo méo hình ngoài ý muốn; `Plasticity` bị chê thiếu nhập kích thước chính xác bằng số.
  - Sửa lại Sub-D làm gãy các lệnh `Cut / Hole / Boss` phía sau trong cây lịch sử.
- **Điều người dùng cần:** Lưu nguyên sinh trong `.tcproj` không cần plugin ngoài, Gizmo chọn rõ hệ trục (**`Surface Normal` / `World XYZ` / `Edge Slide`**) kèm nhập số `mm` trực tiếp tại con trỏ, và gắn nhãn mặt (`Top / Bottom / Rim`) ổn định cho các lệnh 3D Part phía sau.

### PP-08 — Vực Ngăn Giữa "Vỏ Cong Organic" và "Chi Tiết Cơ Khí Phẳng Chính Xác"
- **Nguồn:** `r/3DScanning`, `r/SolidWorks`, `r/rhino`, `r/quicksurface`.
- **Vấn đề thực tế:** Ốp xe máy, vỏ tay cầm, nắp động cơ thực tế luôn là **80% vỏ cong tự do + 20% mặt bích phẳng, lỗ bu-lông, gân tăng cứng, ngàm gài chính xác**. Sub-D thuần làm chảy tròn mặt phẳng kỹ thuật; CAD thuần không nặn nổi vỏ cong.
- **Lợi thế độc nhất của TubeCAD:** Kết hợp thẳng Sub-D Solid với hệ **Datum STL (`Fit Plane`, `Stud/Bolt`, `Live Slice`) + 3D Part (`Up to STL`, `Cut`, `Hole Wizard`, `Rib`, `Split Body`) + `Tube Frame` (`DFM Collision`)** trong cùng một phiên làm việc.

### PP-09 — "Mù Chất Lượng Bề Mặt" Cho Tới Khi Xuất Sang Phần Mềm Khác
- **Nguồn:** `r/SolidWorks`, `r/rhino`, kinh nghiệm thực tế khi kiểm chứng 3 file STEP POC.
- **Vấn đề thực tế:** Không phát hiện được vết gợn, lỗ hở nhỏ (`naked edges`), đỉnh EV bậc cao hay góc gãy G¹ ngay trong lúc chỉnh lưới; xuất STEP sang SolidWorks/CAM mới phát hiện lỗi.
- **Điều người dùng cần:** Thanh kiểm tra bề mặt 1-click ngay trên viewport: **`Box / Smooth` (`1/2/3`)**, **`Deviation Heatmap` (`RMS / P95`)**, **`Zebra Stripes`**, và **`Topology / Thicken Pre-Check`** (tô sáng Open Edges, Self-Intersections, Star Points EV, Clamped Thickness Zones).

### PP-10 — Quá Tải Nút Bấm & Mệt Mỏi Đổi Công Cụ
- **Nguồn:** `r/Plasticity3D`, `r/blender`, đánh giá `Power Surfacing`.
- **Vấn đề thực tế:** Power Surfacing có >60 lệnh (nhiều lệnh điêu khắc nghệ thuật/UV thừa với kỹ sư cơ khí); Blender RetopoFlow bị chê phải đổi qua lại nhiều mode. Ngược lại, **Plasticity** được yêu thích vì UI tối giản, hành động trực tiếp, phím tắt thống nhất, ít "thủ tục hành chính".

---

## 2. Ma trận Cross-Product Superiority Benchmarking (`Upgrade-Beyond-Copy`)

Giữ **Power Surfacing RE** làm xương sống khái niệm (`Sub-D Cage → OpenSubdiv Limit → Direct C² NURBS B-Rep`), kết hợp **8 nâng cấp tường minh (`UP-SF-01 .. UP-SF-08`)** giải quyết trực tiếp 10 nỗi đau trên:

| Mã `UP` | Hạn chế / Nỗi đau ở Power Surfacing RE | Nguồn chuẩn vượt trội (Peer / Host) | Cơ chế đã xác minh | Thiết kế nâng cấp trong TubeCAD |
|---|---|---|---|---|
| **`UP-SF-01`** | Chọn vùng scan bằng brush chậm trên lưới lớn; cắt hộp thô để lại viền răng cưa (`PP-02, PP-05`). | **Geomagic Design X** + **TubeCAD `ScanBvh` / `ScanRegionGrowing`** | Cắt vùng bằng Lasso/Plane/Magic Wand theo pháp tuyến tức thời trên BVH gốc `7.33M` tris. | **Smart ROI Selector:** 4 chế độ chọn vùng trực tiếp trên scan gốc (`Crop Box` / `Lasso Polygon` / `Plane Cut` / `Magic Wand Normal Flood`) + nút phân loại lỗ scan (`Auto Fill Pinholes` vs `Keep Selected Holes`). |
| **`UP-SF-02`** | Auto-Quad Wrap tự bắt crease mù theo góc lưới thô → tạo hàng chục đường gân giả trên mặt bo trơn (`PP-03, PP-04`). | **Rhino 8 `QuadRemesh`** + **Kernel đa tỷ lệ TubeCAD** | Lọc crease đa tỷ lệ trên lưới scan gốc (`±1.8 mm`) + hiệu chuẩn `scale` giữ đủ số quad yêu cầu. | **Guided Auto-Quad Wrap:** Thanh trượt `Target Quads (100..1200)` + `Crease Sensitivity` chạy bộ lọc đa tỷ lệ đã chứng minh (`88→7` ROI A, `53→0` ROI B) + xem trước lưới Quad tức thì (`< 1.7 s`). |
| **`UP-SF-03`** | Retopo tay và Auto-Wrap tách rời; đổi công cụ mệt mỏi (`PP-03, PP-10`). | **Maya/Blender `Quad Draw`** + **Plasticity Direct UX** | 1 công cụ đa năng ngữ cảnh (click đặt điểm/quad, kéo cạnh = extrude, Shift = relax, Ctrl = insert loop) tự hút lên mặt scan. | **Hybrid Sub-D Edit + `Snap-to-Scan Magnet`:** Hợp nhất chỉnh đỉnh/cạnh/mặt + `Extrude Edge` + `Bridge` + `Fill Hole` + `Insert Loop` + `Relax` với **Magnet dính scan (ON/OFF)** và **Gizmo chọn trục (`Normal / World / Slide`) + nhập số mm**. |
| **`UP-SF-04`** | Crease bật/tắt cứng 0%/100%, dễ sinh vết nhăn dart hoặc phải chọn menu sâu (`PP-04`). | **OpenSubdiv Semi-Sharp** + **Sub-D Brush UX** | Quét trực tiếp lên cạnh để gán độ sắc biến thiên `0%..100%` + tùy chọn làm mềm đầu mút chuỗi mở. | **Interactive Crease Brush (`0% / 30% / 60% / 100%`):** Click hoặc quét cạnh để tăng/giảm độ sắc, màu cạnh hiển thị theo mức sắc (Xanh lá → Vàng → Đỏ), có nút **Auto-Fade Dart Tips**. |
| **`UP-SF-05`** | Mù sai số so với scan gốc & mù chất lượng Class-A lúc đang chỉnh (`PP-04, PP-09`). | **QUICKSURFACE / Geomagic Accuracy Analyzer** + **Rhino Zebra** | Heatmap sai số cập nhật trực tiếp + vằn Zebra + lọc xem nhanh `Box / Smooth`. | **On-Canvas Surface Inspection Strip:** 4 nút 1-click ngay trên viewport: `Box/Smooth (1/2)`, `Deviation Heatmap (mm + RMS/P95 HUD)`, `Zebra Stripes`, `Topology/EV Check` (tô sáng Open Edges, Self-Intersections, Star Points). |
| **`UP-SF-06`** | Lỗi hộp đen *"Failed to Thicken / Offset"* không rõ lý do; mép cắt thô làm gãy Fillet (`PP-01, PP-05`). | **SolidWorks / Rhino UX Wish** + **TubeCAD `SubDCageThickener`** | Pre-check hiển thị vùng `clamped (R < t)` trước khi chạy + tùy chọn bo viền ngay tầng Sub-D. | **Diagnostic Sub-D Thicken:** Xem trước độ dày + **Thickenability Red-Flag** tô sáng chính xác đỉnh bị `clamped < 70% t` trước khi convert + 3 kiểu viền **`Flat` / `Rounded (G¹/G²)` / `Soft Bevel`** + tùy chọn bù khe hở khuôn carbon (`Mold Clearance Offset`). |
| **`UP-SF-07`** | Gãy đường trục giữa khi đối xứng chi tiết bị vênh/vỡ 1 bên (`PP-06`). | **Fusion Form Symmetry** + **TubeCAD `Symmetry Plane` ICP** | Khóa phẳng tiếp tuyến & hàn đỉnh trục giữa theo đúng mặt phẳng đối xứng ICP của scan. | **Scan-Linked Symmetry Mirror:** 1 click bám theo `Symmetry Plane` từ Tab 1 (hoặc Plane chuẩn bất kỳ), tự hàn đỉnh trục & giữ tiếp tuyến ngang mặt đối xứng (`0` sống gờ giữa). |
| **`UP-SF-08`** | Sub-D bị cô lập dạng plugin ngoài, khó kết hợp mặt phẳng kỹ thuật & hay lỗi khi sửa lại (`PP-05, PP-07, PP-08`). | **SolidWorks Hybrid Surfacing** + **TubeCAD Native `PartDocument`** | Lưu nguyên sinh trong `.tcproj`, `Overbuild & Trim` bằng Plane/Sketch, xuất thẳng sang Solid để Cut/Hole/Rib/Notch. | **Native Hybrid Surface-to-Solid Integration:** `Flatten to Plane` trực tiếp trên nhóm mặt Sub-D (tạo đế bắt ốc phẳng ngay trên vỏ cong), **Trim Solid bằng Reference Plane / Sketch 2D**, lưu nguyên `SubDCage` trong `.tcproj` (`Edit Feature…` + Undo/Redo nguyên tử) & `Normal` Direct $C^2$ Packing giảm `70%+` số face. |

---

## 3. Phân nhóm Đề xuất cho Hồ sơ `Inspire` (`INS-SF-01 .. INS-SF-04`)

Đảm bảo tuân thủ tuyệt đối kiến trúc 5 vùng `Photo Booth / Dark Sky` của TubeCAD, vừa khít chiều ngang `1366×768`, giữ cứng `MainWindow.cpp == 380`:

1. **`INS-SF-01` — Contextual Ribbon `SURFACE / SUB-D` & Step 1–2: Smart Scan ROI + Guided Auto-Quad Wrap**
   - Bố cục thanh Ribbon gọn `~15` nút chia 5 cụm tuyến tính từ trái sang phải (`1. Scan ROI` | `2. Quad Wrap` | `3. Sub-D Edit` | `4. Fit & Inspect` | `5. Solid & Export`).
   - Card `Smart ROI` (`Crop Box / Lasso / Plane Cut / Magic Wand` + `Pinhole vs Keep Hole`) và Card `Auto-Quad Wrap` (`Target Quads`, `Crease Sensitivity`, `Symmetry Link`, xem trước lưới Quad).
2. **`INS-SF-02` — Interactive Sub-D Modeling (`Direct Edit`, `Quad Draw`, `Bridge / Fill Hole`, `Insert Loop`, `Crease Brush`, `Flatten to Plane`)**
   - Tương tác chọn `Vertex / Edge / Face / Loop` + Gizmo chọn trục (`Normal / World / Slide`) + nhập số `mm` tại con trỏ + `Snap-to-Scan Magnet` + `Crease Brush` có mã màu độ sắc + `Live Symmetry`.
3. **`INS-SF-03` — Shrink Wrap & On-Canvas Inspection Strip (`Deviation Heatmap`, `Zebra Stripes`, `Topology / Min-Radius Pre-Check`)**
   - Card `Shrink Wrap` (`L0 Interactive` vs `L1 Detail Bake`, thanh trượt `Smoothness ↔ Scan Fit`, khóa biên chống co, bỏ qua vành lỗ scan) + HUD trực tiếp `RMS / P95 / Max` + thanh công cụ 4 nút kiểm định bề mặt ngay trên canvas.
4. **`INS-SF-04` — Diagnostic `Thicken`, `Overbuild & Trim`, `Convert to Solid` & `.tcproj / STEP` Handoff**
   - Card `Thicken` (`Flat / Rounded / Soft Bevel`, `Mold Offset`, tô đỏ vùng `clamped` trước khi dựng), nút `Trim by Plane/Sketch`, `Convert to B-Rep Solid` (`Normal` Direct $C^2$ Packing mặc định giảm `70%+` face, chạy nền có thanh tiến độ) → bàn giao mượt sang Tab `3D Part` (`Cut / Hole Wizard / Rib / Fillet`) và `Inspect & Export` (`Part STEP`).

---

## 4. Các Tính Năng Của Power Surfacing Đề Xuất `EXCLUDE / DEFER` Ở Wave 1 (Giữ Gọn Theo Pareto 80/20)
- **EXCLUDE:** UV Mapping / Texture Painting / Displacement Sculpting kiểu mỹ thuật game (ZBrush/Modo), Animation/Rigging, Import định dạng nghệ thuật `.lxo`/`.ztl` (không phục vụ kỹ sư cơ khí/xe máy).
- **DEFER (Wave 2+):** Full T-Spline non-uniform knot insertion, Multi-Surface G² Blend Patch rời kiểu Alias Class-A, Grasshopper-style node graph, Web Lite full interactive Sub-D sculpting (Web Lite giữ trước chế độ chạy pipeline xem/chuyển đổi nhẹ với `Target Quads <= 500`).
