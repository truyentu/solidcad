# Nghiên cứu Power Surfacing & Power Surfacing RE — Workflow, Lệnh 80/20 và Yêu cầu Kernel cho TubeCAD (Nhịp 1)

- **Ngày thực hiện:** 2026-12-04
- **Trạng thái:** `RESEARCH_PHASE1_DONE` (chưa phê duyệt triển khai code; làm đầu vào trực tiếp cho Nhịp 2 `/boost` khảo sát các repo kernel mã nguồn mở)
- **Nguồn tài liệu gốc đã tải & đọc toàn văn (`100%` — `118/118` trang):**
  - Manual PDF chính thức: [PowerSurfacingHelp4.pdf](references/PowerSurfacingHelp4.pdf)
    - URL gốc: https://www.npowersoftware.com/SolidWorks/PowerSurfacingHelp4.pdf
    - Dung lượng: `8,367,541` bytes | SHA-256: `0E6A9536EED0130C886560F08961E2C3BA59C12098CDECE5F5E41178FB53BA7C`
    - Metadata PDF thực tế: `118` trang, tác giả `Gary` (Gary Crocker — CTO IntegrityWare), tạo bằng Microsoft Publisher 2016 ngày `2017-09-25` (v4 manual; server tái phát hành `2026-10-15`).
  - Delta tính năng **v5 → v11.0 (2018–2026)** đối chiếu trực tiếp từ website hãng:
    - [Release Notes](https://www.npowersoftware.com/support/release-notes/), [SOLIDWORKS Downloads](https://www.npowersoftware.com/pricing/downloads/solidworks/), [Power Surfacing](https://www.npowersoftware.com/products/power-surfacing-solidworks/), [Power Surfacing RE](https://www.npowersoftware.com/products/power-surfacing-re-solidworks/), [Power Shell](https://www.npowersoftware.com/products/power-shell-solidworks/).

---

## 1. Giải mã 6 cơ chế lõi phía sau 118 trang Manual (rút ra từ chính thiết kế sản phẩm)

Đọc toàn văn manual `PowerSurfacingHelp4.pdf` để lộ rất rõ cách kernel **`SOLIDS++ / SOLIDS#`** vận hành thực tế để giải quyết sự rườm rà của SOLIDWORKS Surface gốc:

1. **Chuyển đổi `Sub-D → NURBS` có 3 chế độ và `Adaptive Subdivision` (tr. 16):**
   - `Normal`: gộp các vùng quad đều thành **số lượng mặt NURBS tối thiểu** (*Face Packing*) — đây là chế độ mặc định để giảm nhẹ file và tránh vỡ lệnh CAD phía sau.
   - `1 to 1 NURBS`: xuất đúng `1 quad = 1 mặt NURBS untrimmed` — dùng khi cần cố định topo cạnh Sub-D để gắn `Fillet` tham số phía sau.
   - `1 to 1 Planar`: xuất mặt phẳng thô theo control cage để lưu nháp tức thì không tốn thời gian convert.
   - `Manual Override` tách rõ **2 cấp chia**: `Subdivision Levels` + `Finer Subdivision Levels` (tổng `<= 6`; ví dụ hộp mặc định ở mức Medium dùng `3 + 2`, còn mesh ZBrush 1–5 triệu quad đặt `0 + 0`). Cho thấy engine chia lưới thích nghi theo góc giữa các mặt trước khi khớp NURBS.
2. **Bảo toàn cạnh B-Rep sau khi gộp mảng (`Boundary`, tr. 59):**
   - Người dùng đánh dấu các nhóm mặt tạo ranh giới xanh (`Boundary`). Khi gộp mảng sang NURBS, kernel **bắt buộc giữ nguyên cạnh B-Rep tại đường ranh giới đó** để các lệnh cơ khí phía sau (Fillet, Mate, Sketch) không bị mất tham chiếu khi sửa lại Sub-D.
3. **`Thicken` chạy ngay trên Sub-D Cage trước khi sang NURBS (tr. 75):**
   - Lệnh `Thicken` trong editor không gọi `Shell` của Parasolid mà **offset từng đỉnh theo pháp tuyến trên lưới Sub-D** rồi nối vỏ trong–ngoài thành khối kín *ngay ở tầng Sub-D* (kèm giữ nguyên ràng buộc mặt nếu có). Nhờ vậy né được phần lớn lỗi tự cắt (*self-intersection*) của B-Rep `ThickSolid`. *(Từ v5+, hãng bổ sung thêm `Power Shell 5.0` xử lý các ca B-Rep phức tạp ngoài Sub-D).*
4. **Bí quyết thực sự của Reverse Engineering là `Shrink Wrap` (tr. 88, 115) + `LOD` khung cục bộ (tr. 55–56):**
   - Đặt đỉnh Control Mesh nằm lên STL scan **chưa đủ**, vì bề mặt giới hạn Catmull-Clark (*limit surface*) luôn bị **co rút vào trong** (*shrink inward*).
   - `Shrink Wrap` (tên cũ `Add Interpolation`) giải bài toán nghịch: tính độ dịch chuyển ở **1–2 cấp chia** để kéo **mặt giới hạn Sub-D** bung ngược ra ôm sát bề mặt scan STL.
   - Có 2 cách lưu kết quả bền vững: `Bake into Offset` (chia thật 1 cấp và đẩy đỉnh ra ngoài để mặt limit khớp scan) hoặc `Bake into Level of Detail (LOD)` (lưu vector dịch chuyển trong **hệ tọa độ cục bộ của từng mặt gốc**, giúp chỉnh dáng tổng thể ở Level 0 mà chi tiết scan ở Level 1–2 vẫn đi theo tự nhiên).
5. **Mẹo UX cực thông minh khi Retopo scan thực tế (tr. 87, 94, 98–99):**
   - **`Selection Set` biến thành tường chặn cạnh cứng (tr. 94):** Khi ẩn một vùng mặt của mesh scan, biên giới giữa vùng hiện và vùng ẩn được xử lý như **cạnh hở (`open edge`)**, khiến đỉnh Retopo bị khóa tự động **dừng khựng lại đúng đường gân sắc** của chi tiết scan!
   - **`Reference Mesh Push Back` (tr. 87, 98):** Tắt Z-buffer / đẩy độ sâu mesh scan lùi nhẹ so với lưới Control Mesh để lưới quad phẳng không bị chìm lấp vào scan cong gây Z-fighting.
   - **2 chế độ bắt dính (`Snap Closest Point` vs `Snap Normal`, tr. 99):** `Snap Closest Point` tốt cho bề mặt lồi/trơn; `Snap Normal` (bắn tia theo pháp tuyến đỉnh) tốt hơn hẳn khi phủ qua hốc lõm.
6. **Gắn ghép lai `Sub-D ↔ CAD` thực thụ (`Reference Tools` + `Delete and Knit`, tr. 15, 60–69):**
   - Cho phép nhập mặt/cạnh CAD có sẵn làm tham chiếu (`Import Reference`), khóa biên Sub-D `To Face / To Edge / To Vertex` với tùy chọn `G0 / G1 (Tangency + Strength + Angle) / G2 (Curvature) / Perpendicular / Offset`.
   - Khi bấm OK, `Delete and Knit` tự động xóa các mặt bị thay thế trên khối CAD cũ và khâu nối mặt NURBS mới thành **1 Solid kín nước duy nhất** (thậm chí nối cầu 2 khối riêng biệt).

---

## 2. Bản đồ đầy đủ các nhóm lệnh trong Power Surfacing & RE (`~95` lệnh)

| Nhóm chức năng | Trang PDF | Các lệnh tiêu biểu | Delta bổ sung v5 → v11.0 (2018–2026) |
| :--- | :--- | :--- | :--- |
| **1. Khởi tạo & Nhập** | tr. 6–10, 80–82 | Primitives (`Box, Torus, Cylinder, Plane, Cone`), `Draw on Plane`, `Create from Sketch` (Solid/Planar), Import/Export `OBJ/FBX/STL` | `Dimension-Driven Sub-D` (kích thước tham số trực tiếp trên Sub-D), cải tiến multi-body |
| **2. Chọn & Hiển thị** | tr. 11–12, 17–28, 32 | `Control / SubD / SubD Cage`, `Select Any/Face/Edge/Vertex`, Double-Click (`Edge Loop / Edge Ring / Face Ring`), `Select by Element`, `Select by Angle`, `Partial Loop`, `Expand/Contract`, `Soft Selection`, `Paint Selection`, `Selection Filters` (co-planar, weight `0/partial/100%`), `Selection Set Manager`, `Section View` (X-Ray/Cutaway) | Cải tiến hiệu năng preview |
| **3. Gizmo & Căn chỉnh** | tr. 13, 21–22, 24, 27, 29–31, 70 | Context `Transform Triad` (Move/Rotate/Scale 1 & 2 trục, Local/Screen/World, Static Pivot), phím **`A` Additive Mode** (kéo = Extrude/Extend, rà cạnh = Insert Loop), `Quick Move`, `Constrained Move` (trượt dọc cạnh), `Vertex XYZ Editor`, `Alignment Tools` (X/Y/Z, Collinear, Parallel, Perpendicular, Equal Length, Coplanar, Flatten, Snap to Plane) | — |
| **4. Chỉnh topo Sub-D** | tr. 37–54, 71–78 | `Extrude`, `Hinge`, `Insert Loops` (segments/slide/pinch), `Offset Loops`, `Hard Edge (100%)` / `Smooth Edge (0%)` / `Weight (0..100%)`, `Chamfer`, `Erase` (dissolve edge), `Delete`, `Bridge` (tension/segments), `Merge Vertices`, `Sew / Unsew`, `Quad Fill`, `Face Fill`, `Insert Edges` (knife), `Relax`, `Curve`, `Quadize`, `Subdivide All/Selected`, `Bend / Twist / Taper`, `Thicken`, `Normal Push`, `Flip Faces`, `Slice`, `Extend` | Cải tiến điều khiển Crease/Edge & đối xứng; tặng kèm **`Power Shell 5.0` & `Power Thicken`** (biến đổi bề dày vỏ phức tạp ngoài Sub-D) |
| **5. Đối xứng, LOD & Kiểm tra** | tr. 33–34, 55–59, 79 | `Mirror` (`Toggle / Unify / On Mirror / Edit Plane`), `LOD 1..4`, `Boundary`, `Zebra`, `Curvature Map`, `SubD Checker`, `Command History Player` | — |
| **6. Ràng buộc CAD lai** | tr. 15–16, 60–69 | `Import Reference`, `To Face`, `To Edge`, `To Vertex`, `Override Constraint` (G0/G1/G2, strength, angle, offset, perp), `Retain Offset / Retain Ratio / Spatial Constraint`, `Bake to LOD`, `Create 3D Sketch`, `Delete and Knit` | Cải tiến convert Sub-D sang Solid |
| **7. RE — Chuẩn bị Scan Mesh** | tr. 83–87, 91–105 | Import `STL/OBJ` + đơn vị, `Edit Reference Mesh`, `Select by Element` (xóa mảnh nhiễu rời), `Mesh Orientation` (Orient X/Y/Z/Plane, Move to Origin), `Paint Select + Delete`, `Edit Selected` (cắt mảnh nhỏ đi vá lỗ `Quad Fill + Smooth`), `Selection Sets` (chia vùng gân cứng), `Proxy Surfaces` (`Add to Mesh`), `Push Back` / Z-buffer toggle | Cải tiến tốc độ import mesh/point cloud, `Mesh Smooth` & `Mesh Offset`, sửa lỗi rách/lỗ scan tự động |
| **8. RE — Retopo & Khớp Scan** | tr. 88–90, 106–118 | **`Quad Wrap`** (auto quad remesh theo `%`, `Mesh is a Solid`, `Refill Concave Areas`), **`Draw Edges`** (vẽ quad trực tiếp lên scan — *công cụ chính*), **`Paint Faces`** (cọ vẽ dải quad), **`Wrap Around`** (bọc vùng ống/trụ bằng đường dẫn + hàng/cột), `Face Grid`, `Smart Fill`, `Glue Edge Group`, `Paint Relax`, `Add/Remove Constraint`, `Snap Vertices` (`Closest Point` / `Normal`), **`Shrink Wrap`** (`1..2` cấp, `Bake into Offset` / `LOD`), **`Distance`** (Heatmap sai số Đỏ/Xanh lá/Xanh dương có dấu theo mm), `Show Ref. Mesh On Conversion` | Auto-Surface / chuyển thẳng Topology Study sang Solid; `Shrink Wrap` tự sửa self-intersection; nâng cấp phân tích sai số |

---

## 3. Ba Workflow thực tế cốt lõi (đối chiếu trực tiếp bài toán `TubeCAD`)

### Workflow A — Thiết kế tự do hữu cơ kết hợp cơ khí (Freeform → Mechanical CAD)
1. Khởi tạo từ Primitive (`Box/Plane/Cylinder`) hoặc Sketch + bật `Mirror` đối xứng giữa xe.
2. Kéo nặn dáng lớn bằng `Transform Triad`, `Extrude`, `Insert Loops`, `Bridge`, phím `A` (Additive) + `Soft Selection`.
3. Tạo đường gân cơ khí bằng `Hard Edge (100%)` hoặc `Edge Weight (20%..80%)` + `Alignment Tools` (Flatten, Coplanar).
4. Khóa biên lắp ghép (`To Face / To Edge` G0/G1) vào mặt bích/khung ống OCCT có sẵn.
5. Kiểm tra chất lượng phản xạ bằng `Zebra` / `Curvature` + `SubD Checker`.
6. Dùng `Thicken` (tạo chiều dày dàn áo 2–3 mm) → Convert (`Normal` Face Packing) thành OCCT Solid → khoét lỗ bắt ốc, Fillet, xuất STEP.

### Workflow B — Scan-to-CAD bán tự động (Semi-Auto Retopo trên scan thực tế như `PG1_aligned.stl`)
1. Import STL → lọc mảnh nhiễu rời (`Select by Element`) → căn trục xe (`Orient / Move to Origin`).
2. Ẩn/cắt vùng cần thiết kế (vd: ốp hông, dè chắn bùn, bình xăng) → tạo `Selection Set` theo các đường gân sắc để làm tường chặn.
3. Tạo lưới Quad nền bằng **`Quad Wrap`** (cho vùng tổng thể) hoặc **`Draw Edges` + `Paint Faces` + `Wrap Around`** (cho vùng cần dòng lưới sạch theo gân khí động học) + `Smart Fill` + `Paint Relax`.
4. Đánh dấu `Hard Edge` dọc các đường gân sắc → chạy **`Shrink Wrap`** (`1–2` cấp) để mặt giới hạn Sub-D ôm sát STL scan.
5. Bật **`Distance` Heatmap** kiểm tra sai số mm (mục tiêu mảng xanh đều, `<= 0.2–0.5 mm`). Nếu vùng nào lệch đỏ/xanh đậm → `Clear Shrink Wrap` → thêm 1 edge loop → `Shrink Wrap` lại.
6. Bỏ khóa (`Remove Constraint`) vùng muốn độ/chỉnh kiểu dáng → `Thicken` → Convert sang **OCCT B-Rep Solid** → giữ scan hiện (`Show Ref. Mesh On Conversion`) để khoan lỗ bắt pát vào khung ống `TubeCAD`.

### Workflow C — Nối mặt hữu cơ giữa 2 chi tiết cơ khí (Hybrid Bridge)
1. `Import Reference` chọn mặt/cạnh từ 2 chi tiết Solid/SheetMetal/Tube có sẵn.
2. Tạo Sub-D cầu nối → gắn `To Edge / To Face` (G1/G2) ở cả 2 đầu.
3. Convert kèm `Delete and Knit` → gộp thành 1 OCCT Solid khép kín duy nhất.

---

## 4. Bộ lọc Pareto 80/20 cho `TubeCAD`: Cái gì đã có, cái gì MUST-HAVE, cái gì DEFER?

### 4.1. Tài sản `TubeCAD` ĐÃ CÓ SẴN (giảm ~25–30% khối lượng so với làm từ trắng)
- **Tầng 1 `ScanBvh` tốc độ cao (đã đo 7.33M tris `0.0049 ms/ray`):** Dùng ngay cho `Draw Edges`, `Paint Faces`, `Snap Closest Point`, `Snap Normal`, `Paint Relax` và `Distance Heatmap`!
- **Căn trục & quản lý Scan (`ScanAlignTool`, `ScanCropTool`, `LiveSectionSlicer`):** Đã phủ sẵn phần `Mesh Orientation`, cắt vùng scan và `Section View`!
- **Hạ tầng B-Rep & Toán (`OCCT 7.9.0` + `Eigen 3.4.0` + `VTK 9.3.1`):** Đã có sẵn bộ giải ma trận thưa/least-squares (`Eigen`), hệ dựng `Geom_BSplineSurface` / `BRepBuilderAPI_Sewing` / `STEP` (`OCCT`) và hiển thị màu theo đỉnh/Zebra shader (`VTK`).

### 4.2. Tier 1 — MUST-HAVE (20% lệnh mang lại 80% giá trị thực tế cho `TubeCAD`)
- **Tạo & Sửa Sub-D (`14` lệnh lõi):**
  - `Primitives` (`Box, Plane, Cylinder`), `Mirror` (đối xứng 1 trục), `Transform Triad` (Local/World), `Smart Select` (Loop/Ring + Soft Selection), `Extrude`, `Insert Edge Loop` (slide), `Bridge`, `Insert Edges` (knife), `Erase / Delete`, `Merge / Sew`, `Quad Fill`, `Extend`, `Crease / Edge Weight (0..100%)`, `Sub-D Thicken`.
- **Scan Retopo (`8` lệnh lõi):**
  - `Remove Stray Components` (connected components), `Quad Wrap` (auto quad remesh hỗ trợ **cả mặt hở & khối kín**), `Draw Edges`, `Paint Faces` (dải quad), `Wrap Around` (ống/trụ), `Paint Relax`, **`Shrink Wrap` (`1–2` cấp inverse limit-surface fit)**, **`Distance` Live Signed Heatmap**.
- **Chuyển CAD & Gắn ghép (`4` lệnh lõi):**
  - `Convert Sub-D → OCCT B-Rep` (`Normal` có **Face Packing** + tùy chọn `1-to-1 NURBS` + bảo toàn `Boundary`), `CAD Boundary Constraint` (`To Face / To Edge` G0/G1), `Zebra / Curvature / SubD Checker`.

### 4.3. Tier 2 — DEFER (ROI thấp ở giai đoạn đầu, không để làm phình kernel)
- `LOD Levels 3..4` kiểu điêu khắc ZBrush (cơ khí & dàn áo xe chỉ cần tối đa `1–2` cấp cho `Shrink Wrap`).
- `Hinge`, `Bend`, `Twist`, `Taper` (bổ sung sau rất dễ vì chỉ là biến đổi tọa độ đỉnh thuần toán).
- `Spatial Constraint` (co giãn size giày theo nhiều mặt phẳng trực giao), `Retain Ratio`, `Command History Player` chạy animation.
- `Power Shell 5.0` thay thế hoàn toàn B-Rep Shell cho mọi khối tùy ý (ưu tiên **`Sub-D Cage Thicken`** trước vì xử lý được 80–90% bài toán vỏ dày 2–4 mm với chi phí chỉ bằng 1/10).
- Chỉnh sửa trực tiếp mesh scan triệu tam giác kiểu `Edit Selected` (chỉ cần lọc nhiễu rời + chọn/ẩn vùng scan).

---

## 5. Đặc tả 8 Yêu cầu Kernel (`K-REQ-01..K-REQ-08`) — Bảng chấm điểm cho Nhịp 2 (`/boost`)

Đây là **checklist kỹ thuật chuẩn** để khảo sát và chấm điểm các dự án GitHub ở Nhịp 2 (nhắc lại: giai đoạn Demo/Testing **cho phép đánh giá cả repo `GPL-3.0 / AGPL-3.0`** để biết trần chất lượng thực tế trước khi quyết định):

| Mã YC | Nhóm năng lực Kernel | Yêu cầu kỹ thuật cụ thể | Tiêu chí đạt mục tiêu (Demo / POC) |
| :--- | :--- | :--- | :--- |
| **`K-REQ-01`** | **Cấu trúc Sub-D & Catmull-Clark + Crease** | Half-Edge / Face-Vertex topology hỗ trợ quad + mặt hở + semi-sharp crease (`0..100%`) + chỉnh topo (`Extrude, Loop, Bridge, Knife, Fill, Mirror`). | Đánh giá mặt giới hạn (`limit surface` + đạo hàm bậc 1/2) mượt `< 16 ms` cho cage `<= 5,000` quads. |
| **`K-REQ-02`** | **Xuất Patch & `Sub-D → OCCT B-Rep`** | Chuyển ô đều (`valence = 4`) → `Geom_BSplineSurface` bậc 3×3 chính xác; xử lý đỉnh kỳ dị (`valence ≠ 4`) bằng Gregory/B-Spline đạt `G1` kín mép; có **Face Packing** gộp mảng + bảo toàn `Boundary` + `BRepBuilderAPI_Sewing`. | Xuất ra `TopoDS_Solid` / `TopoDS_Shell` hợp lệ (`BRepCheck_Analyzer == true`), xuất `STEP`, chạy được `BRepAlgoAPI_Cut` & `BRepFilletAPI_MakeFillet` trên cạnh crease 100%. |
| **`K-REQ-03`** | **`Shrink Wrap` (Inverse Limit-Surface Fitting)** | Giải ngược vị trí control vertex hoặc displacement cấp 1–2 sao cho **mặt giới hạn Sub-D** (không chỉ đỉnh cage) khớp lên STL scan, tránh lỗi co rút vào trong. | Sai số RMS `<= 0.15 mm`, max `<= 0.50 mm` trên mảng scan cong `PG1_aligned.stl` ở cấp `1–2`, không tự cắt lưới. |
| **`K-REQ-04`** | **Auto `Quad Wrap` trên Scan STL (cả mặt hở!)** | Tự động tái tạo lưới quad sạch theo đường cong chính & cạnh sắc từ STL scan (kể cả **open shell** cắt từ `PG1_aligned.stl`, không đòi hỏi khối kín nước). | Chạy `< 10 s` cho vùng scan `50k–200k` tris; tỷ lệ quad `>= 95%`, tôn trọng cạnh gân sắc (`sharp feature`). |
| **`K-REQ-05`** | **Retopo tương tác & `Distance` Heatmap** | `Draw Edges`, `Paint Faces`, `Wrap Around`, `Paint Relax`, `Snap Closest/Normal` và Heatmap sai số có dấu tích hợp trực tiếp `TubeCAD::ScanBvh`. | Tương tác thời gian thực `>= 30 FPS`, cập nhật màu sai số `< 50 ms` khi kéo đỉnh trên `PG1_aligned.stl`. |
| **`K-REQ-06`** | **`Sub-D Cage Thicken` (Tạo vỏ dày chống chết Shell)** | Offset lưới Sub-D hở thành khối vỏ kín (vỏ ngoài + vỏ trong + cạnh viền + giữ crease), chống tự cắt cục bộ trước khi convert sang OCCT Solid. | Tạo vỏ dày `2.5–3.0 mm` thành công thành `TopoDS_Solid` kín trên mảng dàn áo cong mà `BRepOffsetAPI_MakeThickSolid` thường thất bại. |
| **`K-REQ-07`** | **Hybrid `CAD Boundary Constraints` (`G0/G1`)** | Khóa biên hở của Sub-D vào mặt/cạnh `TopoDS_Face/Edge` có sẵn (tối ưu bằng `Eigen`) đạt tiếp xúc `G0` (`<= 0.05 mm`) và tiếp tuyến `G1` (`<= 1°`), kèm `Delete & Knit`. | Nối mượt vỏ Sub-D vào mặt bích / ống `TubeCAD` tạo thành 1 khối Solid kín nước. |
| **`K-REQ-08`** | **Khả năng tích hợp Build (`MSVC x64` & `WASM`)** | CMake sạch, ít dependency xung đột (không đòi hỏi solver thương mại như Gurobi), tách được qua Interface C++ (`Adapter Pattern`) để dễ thay thế nếu sau này đổi từ GPL sang MIT/Apache. | Compile được thành công trên Windows MSVC 2022 x64 (ưu tiên có đường biên dịch Emscripten WASM cho lõi Sub-D). |

---

## 6. Danh sách ứng viên GitHub chuẩn bị khảo sát ở Nhịp 2 (`/boost`)

Ở Nhịp 2, ta sẽ khảo sát sâu mã nguồn, CMake, dependencies và chấm điểm theo ma trận **`K-REQ-01..08` × Effort × Rủi ro tích hợp** cho 3 cụm repo sau:

1. **Cụm Sub-D & `Sub-D → NURBS/OCCT`:**
   - `PixarAnimationStudios/OpenSubdiv` (Apache 2.0 — `Far::PatchTable` B-Spline + Gregory/BSpline Endcap)
   - `sedatkrn/FcSubDModelerWB` (MIT — tham khảo pipeline Sub-D → OCCT Solid)
   - `jovobe/tsl` (MIT/Apache 2.0 — T-Spline)
   - *Phương án đối chứng:* Lõi Catmull-Clark Half-Edge nhẹ tự viết + Eigen.
2. **Cụm Auto `Quad Wrap` trên STL (bao gồm cả GPL để đánh giá trần chất lượng):**
   - `cgg-bern/quadwild-bimdf` (GPL-3.0 — feature-line quad remesh không cần Gurobi)
   - `hjwdzh/quadriflow` (MIT — scalable quadrangulation + `-sharp`)
   - `wjakob/instant-meshes` (BSD-3 — field-aligned siêu nhanh, có hỗ trợ open mesh & strokes)
   - `komietty/metriko` (MPL-2.0 — header-only quad + T-mesh)
3. **Cụm Surface Fitting / Reverse Engineering & OCCT Bridge:**
   - `Analysis Situs` (BSD-3 — Coons/Gordon/Plate/Repatching ngay trên OCCT)
   - `SINTEF-Geometry/GoTools` (AGPL-3.0 — spline/parametrization)
   - `OCCT 7.9.0` native (`Geom_BSplineSurface`, `GeomPlate`, `BRepBuilderAPI_Sewing`, `ShapeUpgrade`).
