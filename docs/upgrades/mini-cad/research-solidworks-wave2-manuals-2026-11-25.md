# Nghiên cứu Manual SOLIDWORKS Đợt 2 (Wave 2): Workflow, Behavior & Chiến lược Selective `inspire` (`INS-SW-05..08`)

- **Ngày thực hiện:** 2026-11-25
- **Quyết định phạm vi của User:** Hoãn mảng *Sheet Metal* (`Base Flange / Edge Flange / Flat Pattern`) sang giai đoạn sau; tập trung nghiên cứu sâu tài liệu chính thức của **SOLIDWORKS** qua quy trình `inspire` để nắm vững **Workflow & Behavior** của toàn bộ **12 nhóm chức năng cơ khí thực chiến còn thiếu** trong `TubeCAD`.
- **Trạng thái kiểm chứng trực quan (`inspire` Visual Audit):** Đã tải và lưu nguyên bản `31` trang SSR HTML gốc từ `help.solidworks.com` + hơn `80` ảnh minh họa gốc của Dassault Systèmes trong `docs/upgrades/mini-cad/inspire-solidworks/sources/raw/`, kết xuất `15` trang tham chiếu vật lý (`150 DPI`) thuộc `5` bộ Compendium PDF (`R30..R34`) bằng `inspire/scripts/render_manual.py`, và **đã mở đọc kiểm tra trực quan toàn bộ `15/15` trang PNG** (`render-r30/pdf-001..003.png`, `render-r31/pdf-001..003.png`, `render-r32/pdf-001..002.png`, `render-r33/pdf-001..003.png`, `render-r34/pdf-001..004.png`).

---

## 1. Danh mục Nguồn Tài liệu Chính hãng Đã Thu thập & Kiểm chứng (`R30..R34`)

| Mã Nguồn | File PDF Compendium & Hashes | Các Chủ đề SOLIDWORKS Official Help (`sources/raw/`) | Trang Đã Mở Xem Trực Quan |
|---|---|---|---|
| **`R30`** | `sources/R30_SW2025_Selection_Gestures_Instant3D.pdf`<br>`sha256: 10ecd3d89521fd88...` | • `hidd_selectother_dlg.htm` (*Select Other*)<br>• `c_moving2d3d_selection.htm` (*Selection Methods / Chain / Loop / Filter*)<br>• `c_mouse_sestures.htm` & `t_Customizing_Mouse_Gestures.htm` (*Mouse Gestures*)<br>• `c_instant3d.htm` & `c_instant3d_functionality.htm` (*Instant3D Drag Handles & Rulers*) | `render-r30/pdf-001.png`..`003.png` + hình gốc `cje1450448879739.image`, `vpk1450448427758.image` trên `R34` p.4 |
| **`R31`** | `sources/R31_SW2025_Sketch_Modify_Patterns_Polygons.pdf`<br>`sha256: 2bf8ae21737aa926...` | • `c_Sketch_Fillets.htm` & `HIDD_DVE_SKETCH_FILLET.htm` (*Sketch Fillet PM*)<br>• `c_Mirror_Entities.htm` & `HIDD_DVE_SKETCH_MIRRORING.htm` (*Mirror Entities PM*)<br>• `hidd_dve_sketch_pattern_linear.htm` & `t_Creating_Linear_Sketch_Patterns.htm`<br>• `t_sketching_polygons.htm` (*Polygons 3–40 sides*) | `render-r31/pdf-001.png`..`003.png` |
| **`R32`** | `sources/R32_SW2025_Revolve_Shell_MoveFace_Rib_EndCap.pdf`<br>`sha256: 8bd052b4b7703c85...` | • `hidd_dve_feat_rev.htm` & `t_creating_revolve_features.htm` (*Revolve PM*)<br>• `hidd_feat_rib.htm` (*Rib PropertyManager*)<br>• `t_adding_an_end_cap.htm` & `HIDD_DVE_FEAT_END_CAP.htm` (*Weldments End Cap PM*) | `render-r32/pdf-001.png`..`002.png` |
| **`R33`** | `sources/R33_SW2025_EditPlane_SectionView_MassProps.pdf`<br>`sha256: 04d04b1de0643ce9...` | • `t_Sketch_Planes_in_Configurations.htm` (*Edit Sketch Plane*)<br>• `HIDD_DVE_DYNAMIC_SECTION.htm` (*Section View PropertyManager — Models*)<br>• `HIDD_SIM_MASS_PROPERTIES.htm` & `HIDD_MEASURE_OPTIONS.htm` (*Mass Options*) | `render-r33/pdf-001.png`..`003.png` |
| **`R34`** | `sources/R34_SW2025_Supplement_Shell_Chamfer_CircPat_MoveFace_Mass.pdf`<br>`sha256: aa9ce36297a29b9f...` | • `t_Sketching_Sketch_Chamfers.htm` & `HIDD_DVE_SKETCH_CHAMFER.htm`<br>• `hidd_dve_sketch_pattern_circular.htm` (*Circular Sketch Pattern PM*)<br>• `HIDD_DVE_FEAT_SHELL.htm` & `t_shell_with_multithickness_faces.htm` (*Shell PM*)<br>• `hidd_dve_feat_move_surf.htm` (*Move/Copy Body PM*)<br>• `sw_pkg4_changing_sketch_plane.html` (*Sketch Plane PM*)<br>• `HIDD_MASSPROPERTY_TEXT_DLG.htm` (*Mass Properties Dialog Box*) + **Gallery 12 ảnh gốc** | `render-r34/pdf-001.png`..`004.png` |

---

## 2. Giải phẫu Chi tiết Workflow & Behavior trong Manual SOLIDWORKS (12 Nhóm Chức năng)

### Cụm 1 — `INS-SW-05`: Tương tác Chọn Xuyên Lớp, Cử chỉ Chuột Phải & Kéo Khối Trực tiếp (`Select Other`, `Mouse Gestures`, `Instant3D`)

#### 1.1. `Select Other` (Chọn thực thể bị che khuất — `hidd_selectother_dlg.htm`, hình `cje1450448879739.image`)
- **Workflow chuẩn của SOLIDWORKS (`manual-text` + `image-observation`):**
  1. Khi con trỏ đặt trên vùng chồng lấp (ví dụ mặt trước khối 3D hoặc lưới STL che khuất mặt sau / cạnh lỗ / mặt chuẩn `Plane` bên trong), người dùng **nhấn Chuột phải (RMB) → chọn `Select Other`**.
  2. Một hộp nổi nhỏ gọn hiện ngay cạnh con trỏ chuột (có thanh tiêu đề `Select Other [x]`), liệt kê **tất cả các thực thể nằm dọc tia chiếu dưới mũi chuột theo đúng thứ tự độ sâu từ gần ra xa** (*in the order in which they are encountered*), mỗi dòng có icon phân biệt loại (`Edge`, `Face`, `Plane`, `Body`...).
  3. **Behavior tương tác tinh tế:**
     - **Rê chuột qua từng dòng (Hover)** hoặc **lăn chuột giữa (`MMB Wheel`) / nhấn phím `Tab`** để duyệt từng ứng viên → thực thể tương ứng sáng lên trực tiếp trong không gian 3D.
     - **Nhấn Chuột phải (RMB) lên một dòng `Face` đang che khuất** sẽ **tạm ẩn mặt đó đi** để nhìn xuyên vào lòng chi tiết!
     - **Nhấn Chuột trái (LMB)** vào dòng trong danh sách để chốt chọn thực thể (kể cả khi đang mở một lệnh như `Fillet`, `Shell`, `Sketch on Face` hoặc `Extrude Up-to-Body`).
- **Ánh xạ sang `TubeCAD` (`ADOPT` + `ADAPT`):** Nối trực tiếp vào `SelectionArbitrator::selectOtherCandidates()` đã có sẵn ở Tầng 3, bổ sung thu thập tia xuyên qua cả `ScanMesh`, `ReferencePlane`, `DatumAxis/Point`, `BRepFace`, `BRepEdge` và `TubeBody`!

#### 1.2. `Mouse Gestures` (Bánh xe cử chỉ Chuột phải — `c_mouse_sestures.htm`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text`):**
  1. Tại vùng đồ họa, người dùng **nhấn giữ Chuột phải (RMB) và kéo nhẹ (`right-drag`) vượt ngưỡng khởi động** theo hướng lệnh mong muốn.
  2. Một **vòng tròn hướng dẫn (*Mouse Gesture Guide*)** chia **4 hoặc 8 ô quạt** hiện ngay tâm điểm nhấn chuột (mặc định 4 hướng Bắc/Nam/Đông/Tây hoặc 8 hướng thêm 4 góc chéo `45°`).
  3. **Quy tắc kích hoạt & hủy cực kỳ quan trọng (tránh bấm nhầm menu chuột phải):**
     - Nếu nhả RMB **ngay tại chỗ** (`drag < threshold`, ví dụ `< 14 px`) → mở **Menu ngữ cảnh RMB bình thường** (`Select Other`, `New Sketch on Face`...).
     - Khi kéo vượt ngưỡng hiện vòng bánh xe: rê xuyên qua ô icon (**ô đó sáng nổi bật**) rồi nhả chuột → **kích hoạt lệnh ngay lập tức**.
     - Nếu đổi ý, **kéo ngược con trỏ về lại vùng tâm vòng tròn rồi nhả chuột** → **hủy cử chỉ (`Cancel`)**, không chạy lệnh nào!
  4. **Tự động đổi bộ lệnh theo môi trường (*Context-Sensitive Rings*):** Bánh xe tự chuyển bộ icon riêng cho **Sketch 2D** (ví dụ: Bắc=`Line`, Đông=`Circle`, Nam=`Smart Dim`, Tây=`Power Trim`, ĐB=`CRect`, ĐN=`Offset`, TN=`Mirror`, TB=`Finish Sketch`) và **3D Part / Scan / Tube** (Bắc=`Sketch`, Đông=`Extrude`, Nam=`Fillet`, Tây=`Measure`, ĐB=`Cut`, ĐN=`Hole`, TN=`Section View`, TB=`Normal To`).
- **Ánh xạ sang `TubeCAD` (`ADOPT` 8-sector ring; `EXCLUDE` hộp thoại kéo-thả 12 hướng phức tạp & trình *Settings Wizard* rời).**

#### 1.3. `Instant3D` (Mũi tên kéo 3D & Thước đo trực tiếp trên Viewport — `c_instant3d_functionality.htm`, hình `vpk1450448427758.image`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text` + `image-observation`):**
  1. Khi chọn một mặt/miền kín Sketch ở 3D hoặc click vào một feature `Extrude / Cut / Offset Face`, một **mũi tên kéo 3D (*Drag Manipulator*)** xuất hiện vuông góc tại tâm mặt cùng **cây thước vạch chia độ trực quan (*On-Screen Ruler*: `-1.8 ... -0.75 ... 0.0 ... +5.0 mm`)** chạy dọc theo hướng kéo.
  2. Kéo đầu mũi tên dọc thước sẽ **snap theo bước chia chẵn** (ví dụ `1 mm` hoặc `5 mm` tùy độ phóng đại), cập nhật khối Preview 3D theo thời gian thực và đồng bộ ngược giá trị vào ô `Depth / Offset` trên bảng lệnh!
- **Ánh xạ sang `TubeCAD` (`ADAPT`):** Gắn mũi tên kéo 3D + thước chia vạch trực tiếp vào `ExtrudeCutTool` và `OffsetFaceTool` (hòa quyện tự nhiên với `FloatingCommandCard`).

---

### Cụm 2 — `INS-SW-06`: Hoàn thiện Bộ Công cụ 2D Sketcher (`Sketch Fillet / Chamfer`, `Mirror Entities`, `2D Linear / Circular Pattern`, `Polygon & Rectangles`)

#### 2.1. `Sketch Fillet` & `Sketch Chamfer` (`HIDD_DVE_SKETCH_FILLET.htm`, `t_Sketching_Sketch_Chamfers.htm`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text`):**
  - **2 cách chọn đầu vào linh hoạt:** (a) Click trực tiếp vào **đỉnh góc (`Vertex`)** nối 2 đoạn, HOẶC (b) click lần lượt **2 cạnh Sketch** (kể cả cắt nhau chữ X hoặc chưa chạm nhau — phần mềm tự xén/kéo dài tới giao điểm để bo/vát!).
  - **`Keep constrained corners` (Giữ điểm giao ảo *Virtual Sharp*):** Đây là chi tiết ăn tiền nhất của SOLIDWORKS! Khi một góc vuông chữ nhật đang có ràng buộc kích thước tổng `W × H`, nếu bo tròn góc mà xóa mất đỉnh thì Sketch sẽ bị tuột kích thước. Khi bật `Keep constrained corners`, điểm góc cũ được giữ lại làm điểm tham chiếu ảo để bảo toàn kích thước tổng!
  - **`Equal relation` liên hoàn:** Bo nhiều góc liên tiếp cùng bán kính `R` trong một lần mở lệnh sẽ tự gắn ràng buộc `Equal` với cung đầu tiên (sửa 1 góc là cả 4 góc đổi theo).
  - **`Sketch Chamfer` có 2 chế độ:** `Distance - Distance` (có tích chọn **`Equal distance`**, ví dụ `C5 × 45°`, hoặc 2 khoảng cách `D1 ≠ D2` tính theo thứ tự cạnh chọn 1 → 2) và `Angle - Distance` (`D1` trên cạnh 1 + góc vát sang cạnh 2).

#### 2.2. `Mirror Entities` (`c_Mirror_Entities.htm`, `HIDD_DVE_SKETCH_MIRRORING.htm`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text`):**
  - Gồm 2 ô chọn rõ ràng: **`Entities to mirror`** (các nét `Line / Arc / Circle / Slot` cần lấy đối xứng) và **`Mirror about`** (chấp nhận cả `Centerline` nét đứt lẫn `Line` thường hoặc cạnh thẳng chiếu từ 3D).
  - Checkbox **`Copy`** (mặc định `ON`): giữ cả hình gốc và hình đối xứng; nếu bỏ tích `Copy` thì lật chuyển sang phía bên kia (xóa hình gốc).
  - **Tự sinh ràng buộc `Symmetric`:** Các cặp điểm đầu mút và tâm cung đối xứng được khóa ràng buộc qua trục gương trong bộ giải `SolveSpace` để khi kéo sửa bên trái, bên phải tự co giãn theo.

#### 2.3. `Linear Sketch Pattern` & `Circular Sketch Pattern` (`hidd_dve_sketch_pattern_linear.htm`, `hidd_dve_sketch_pattern_circular.htm`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text`):**
  - **Linear Pattern:** Hỗ trợ `Direction 1` (khoảng cách `Spacing`, số lượng `Number of Instances >= 1` tính cả gốc `seed`, góc nghiêng `Angle`, nút đảo chiều `Reverse direction`) và `Direction 2` (tự bật khi tăng `Instances > 1`), kèm tùy chọn `Dimension spacing` và **`Instances to Skip`** (click bỏ chọn từng phần tử lẻ bị vướng lỗ khác trên bản mã!).
  - **Circular Pattern:** Chọn tâm xoay (**mặc định là `Sketch Origin (0,0)`**, hoặc click chọn bất kỳ `Sketch Point` / tâm lỗ tròn nào!), tổng góc phủ (`360°` mặc định), checkbox **`Equal spacing`** (chia đều `360° / N`), số lượng `Instances`, và **`Instances to Skip`**.

#### 2.4. `Polygon` & `Rectangle Flyout` (`t_sketching_polygons.htm`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text`):**
  - **Polygon (`3..40` cạnh, mặc định `6` cạnh cho ốc lục giác):** Click tâm → kéo ra ngoài; cho chọn **`Inscribed circle`** (đường tròn nội tiếp — đo **khoảng mở cờ-lê `Across Flats`** của đai ốc!) hoặc **`Circumscribed circle`** (đường tròn ngoại tiếp — đo qua đỉnh).
  - **Rectangle Types:** Gộp gọn trên nút `Rect` của `SKETCH 2D` gồm `Center Rectangle` (từ tâm + 2 đường chéo), `Corner Rectangle` (2 góc chéo) và `3-Point Corner Rectangle` (vẽ chữ nhật nghiêng theo cạnh pát xéo!).

---

### Cụm 3 — `INS-SW-07`: Khối Xoay Trục Bất kỳ, Bóc Rỗng/Dời Mặt Trực tiếp, Gân Tăng Cứng & Nắp Bịt Đầu Ống (`Revolve`, `Shell`, `Offset Face`, `Rib`, `End Cap`)

#### 3.1. `Revolve Boss / Cut` quanh Trục Bất kỳ (`hidd_dve_feat_rev.htm`, hình trên `R32` p.1)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text` + `image-observation`):**
  - Hỗ trợ cả **`Revolved Boss/Base`** (đắp khối xoay: bạc lót, ống ren *weld bung*, mặt bích tròn) và **`Revolved Cut`** (tiện rãnh chữ O-ring, vát miệng lỗ côn).
  - **`Axis of Revolution` thông minh:**
    1. Nếu trong Sketch có **đúng 1 đường `Centerline` (`construction line`)**, SOLIDWORKS **tự động chọn luôn đường đó làm trục xoay** và hiện khối Preview 3D ngay lập tức mà không bắt click thêm!
    2. Người dùng có thể click chọn bất kỳ đường `Centerline`, đoạn `Line` thẳng trong Sketch, **cạnh thẳng 3D (`BRepEdge`)**, hoặc **`Datum Axis / Fit Cylinder Axis`** ngoài không gian 3D!
  - Kiểu góc xoay: `Blind (Angle)` (mặc định `360°`), `Mid-Plane` (xoay đều 2 phía khỏi mặt Sketch), nút `Reverse Direction`, và chọn lẻ `Selected Contours`. *(Chủ động `EXCLUDE` `Thin Feature Revolve` để giữ bảng lệnh gọn).*

#### 3.2. Direct 3D Face Picking cho `Shell` & `Offset Face` (`HIDD_DVE_FEAT_SHELL.htm`, `t_shell_with_multithickness_faces.htm`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text`):**
  - **`Shell`:** Click trực tiếp **1 hoặc nhiều mặt phẳng/cong trên khối 3D** vào danh sách `Faces to Remove` (các mặt được chọn đổi màu hồng/xanh nổi bật; click lần 2 để bỏ chọn). **Behavior đặc biệt:** nếu không chọn mặt nào (`0 faces selected`) và bấm `OK`, khối sẽ được khoét rỗng kín bên trong (*enclosed hollow cavity*)! Có checkbox **`Shell outward`** (đẩy chiều dày vách ra ngoài để giữ nguyên lòng trong) và **`Show preview`** (hiện khối bóc rỗng trực tiếp trước khi `OK`). *(Chủ động `EXCLUDE` `Multi-thickness faces` phức tạp ở đợt này hoặc để tùy chọn nâng cao).*
  - **`Offset Face` (Direct Editing *Move Face → Offset*):** Click chọn trực tiếp 1 hoặc nhiều mặt trên khối 3D → hiện Live Preview + mũi tên kéo đẩy mặt ra/vào (`Flip offset`), cực hữu ích để nới rộng khe lắp pát hoặc chỉnh dày mặt bích sau khi `Import STEP` phụ tùng ngoài!

#### 3.3. `Rib` (Gân tăng cứng cơ khí — `hidd_feat_rib.htm`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text`):**
  - Khác với `Extrude` đòi hỏi biên dạng kín (`Closed Profile`), lệnh **`Rib` nhận một nét vẽ hở (`Open Sketch Line / Arc`)** nằm trên mặt phẳng cắt ngang góc chữ L!
  - Chọn độ dày gân `Thickness` đùn sang `First Side | Both Sides | Second Side`, hướng đùn **`Parallel to Sketch`** (phóng thẳng trong mặt phẳng Sketch tới khi tự chạm các vách khối 3D hiện hữu — dùng 95% trường hợp gân pát chữ L!) hoặc **`Normal to Sketch`**, cùng nút **`Flip material side`** (đảo mũi tên hướng lấp đầy vật liệu về phía góc trong của pát). *(Chủ động `EXCLUDE` `Draft Angle` của khuôn nhựa).*

#### 3.4. `Weldments — End Cap` (Nắp bịt đầu ống kết cấu — `t_adding_an_end_cap.htm`, `HIDD_DVE_FEAT_END_CAP.htm`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text`):**
  - Trên Tab `4. Tube Frame`, click vào **mặt đầu hở của cây ống** (`CutWeld` hoặc `BentTube`).
  - **3 hướng đặt nắp (`Thickness direction`):**
    1. **`Outward`:** Đắp nắp ra ngoài mặt đầu ống (tăng tổng chiều dài).
    2. **`Inward`:** Thụt nắp từ mặt đầu vào trong (giữ nguyên tổng chiều dài phủ bì).
    3. **`Internal`:** Đút tấm nắp nằm lọt hẳn bên trong lòng ống (`ID`) lùi sâu một đoạn `Inset Distance` để đi đường hàn góc xung quanh mép trong!
  - **Bù vách hàn (`Offset` — `Thickness Ratio` `0..1` hoặc `Offset Value` `mm`):** Thu nhỏ mép ngoài của tấm nắp lùi vào một khoảng bằng `0.5 × chiều dày thành ống` để chừa rãnh đi mối hàn TIG gọn đẹp, kèm tùy chọn bo góc `Corner Treatment (Fillet / Chamfer)` — và tấm `End Cap` tạo ra xuất thẳng được sang **`Flat DXF 1:1`** để cắt laser!

---

### Cụm 4 — `INS-SW-08`: Đổi Mặt Phẳng Sketch & Bộ Công cụ Kiểm định Kỹ thuật (`Edit Sketch Plane`, `3D Section View`, `Mass Properties`)

#### 4.1. `Edit Sketch Plane` (`sw_pkg4_changing_sketch_plane.html`, `t_Sketch_Planes_in_Configurations.htm`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text`):**
  1. Chuột phải lên bất kỳ `Sketch` nào trên `Feature Tree` hoặc `Parametric Timeline` → chọn **`Edit Sketch Plane…`**.
  2. Hộp thoại hiện mặt phẳng hiện tại; người dùng click chọn một **`Reference Plane` mới** (ví dụ đổi từ `Front Plane` sang `3-Point Plane` vừa đo lại trên STL) hoặc **mặt phẳng khối 3D khác**.
  3. Bấm `OK` → toàn bộ hình học 2D & ràng buộc `SolveSpace` của Sketch được ánh xạ nguyên vẹn sang hệ tọa độ mặt phẳng mới (`Origin, XAxis, Normal`), và mọi lệnh `Extrude / Cut / Fillet` con phía sau tự động `recompute()` theo vị trí mới (hỗ trợ `Ctrl+Z` hoàn tác)! *(Chủ động `EXCLUDE` bảng chọn `Configurations`).*

#### 4.2. `Section View` cho Mô hình CAD 3D (`HIDD_DVE_DYNAMIC_SECTION.htm`, hình `enu1652713227500.image`, `wfp1450448811178.image`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text` + `image-observation`):**
  1. Mở từ thanh **Heads-Up View Toolbar (`HUD`)** hoặc menu `View > Section View` (hoạt động độc lập ở tầng hiển thị đồ họa **mà không làm thay đổi dữ liệu B-Rep hay cây lịch sử Feature**!).
  2. Chọn mặt cắt **`Section 1`**: nhanh bằng 3 nút `Front / Top / Right` hoặc bất kỳ `Reference Plane / Planar Face` nào; có nút **`Reverse Section Direction`** (đảo chiều nửa giữ lại), thanh trượt/ô nhập **`Offset Distance`**, góc xoay **`X / Y Rotation`**, và tùy chọn tô màu mặt cắt **`Show section cap`** + bật/tắt cắt đồng thời cả khối `3D Solid`, `Roll Cage Tubes` và `STL Scan`!
  3. Cực kỳ hữu ích khi kiểm tra độ ăn khớp của lỗ bậc `Counterbore`, khe mộng `Tab & Slot`, nắp `Internal End Cap` hay khe hở hàn bên trong ống!

#### 4.3. `Mass Properties` & Vật liệu Cơ khí (`HIDD_MASSPROPERTY_TEXT_DLG.htm`, `HIDD_MEASURE_OPTIONS.htm`)
- **Workflow & Behavior chuẩn của SOLIDWORKS (`manual-text`):**
  1. Mở từ Tab `5. Inspect & Export` (hoặc HUD `Measure ▾ / Mass`) → tính cho **toàn bộ mô hình** (cả các `Solid Bodies` + toàn bộ khung ống `Tube Frame`, tự động loại lưới `STL` tham chiếu!) hoặc chỉ các khối đang chọn (`Selected items`).
  2. Cho chọn nhanh vật liệu chế tạo thực tế: **Thép kết cấu `AISI 1020 / SS400` (`7.85 g/cm³`)**, **Thép ống Roll Cage `Chromoly 4130` (`7.85 g/cm³`)**, **Inox `SUS 304` (`8.00 g/cm³`)**, **Nhôm `6061-T6` (`2.70 g/cm³`)**, **Nhựa in 3D `PETG/PLA` (`1.25 g/cm³`)**, hoặc nhập khối lượng riêng tùy chỉnh (`Custom Density`).
  3. Hiển thị tức thì & cho nút **`Copy to Clipboard`**:
     - **Khối lượng (`Mass`)** theo `kg` và `grams` (rất quan trọng khi cân trọng lượng khung chống lật Roll Cage / pát gá đua!)
     - **Thể tích (`Volume`, `mm³` / `cm³`)** & **Diện tích bề mặt (`Surface Area`, `mm²` / `m²` — tính định mức sơn tĩnh điện!)**
     - **Tọa độ Trọng tâm (`Center of Mass`: `X, Y, Z` mm)** kèm tùy chọn **`Show Center of Mass`** vẽ quả cầu tiêu điểm `COM` 3D trực tiếp lên Viewport, và ma trận **Mô-men quán tính chính (`Principal Moments of Inertia` `Px, Py, Pz` & `Ixx..Izz`)** tính bằng `OCCT BRepGProp::VolumeProperties`.

---

## 3. Đề xuất Lộ trình `inspire` Đợt 2 (`INS-SW-05` → `INS-SW-08`)

Để giữ đúng chuẩn mực chặt chẽ đã rất thành công ở Đợt 1 (`INS-SW-01..04`), toàn bộ 12 nhóm chức năng trên (không gồm *Sheet Metal*) được đóng gói gọn thành **4 bộ hồ sơ thiết kế `inspire` (`INS-SW-05..08`)** trong cùng thư mục `docs/upgrades/mini-cad/inspire-solidworks/`:

| Mã Gói | Tên Gói Hồ sơ `inspire` | Nguồn Manual Đã Sẵn Sàng | Tận dụng Lõi C++ Có Sẵn trong `TubeCAD` |
|---|---|---|---|
| **`INS-SW-05`** | **Select Other, 8-Way Mouse Gestures & Instant3D Drag Ruler** | `R30` (`3` trang) + `R34` p.4 | Đã có `SelectionArbitrator::selectOtherCandidates()` ở Tầng 3 |
| **`INS-SW-06`** | **Complete 2D Sketcher: Fillet/Chamfer, Mirror, Linear/Circular Pattern, Polygon & Rect Flyout** | `R31` (`3` trang) + `R34` p.1 | Đã có `filletCorner2D`, `mirrorEntities2D`, `linearPattern2D`, `circularPattern2D`, `addRegularPolygon` trong `SketchFabOps`! |
| **`INS-SW-07`** | **Arbitrary-Axis Revolve, Direct-Face Shell & Offset, Rib Stiffener & Tube End Cap** | `R32` (`2` trang) + `R34` p.2 | Đã có `RevolveFeature::setAxis(gp_Ax1)`, `ShellFeature::setOpenFaceIndices(vector)`, `OffsetFaceFeature` ở Tầng 2! |
| **`INS-SW-08`** | **Edit Sketch Plane, 3D CAD Section View & Material Mass Properties (`COM`)** | `R33` (`3` trang) + `R34` p.3–4 | Đã có `Plane` 3-arg frame, `vtkPlane` hardware clipping, `OCCT BRepGProp`! |

### Bước Tiếp Theo Đề Xuất
Nếu bạn đồng ý với kết quả phân tích Manual, quy tắc `ADOPT / ADAPT / EXCLUDE` và cách chia 4 gói **`INS-SW-05..08`** này, tôi sẽ tiến hành ngay bước dựng **4 Prototype `1366×768` + Trang đối chiếu gộp `REVIEW_WAVE2.html`** (theo đúng chuẩn Phương án B như Đợt 1) để bạn duyệt thiết kế trực quan một lượt trước khi bắt tay vào code C++ và test bằng Computer Use.
