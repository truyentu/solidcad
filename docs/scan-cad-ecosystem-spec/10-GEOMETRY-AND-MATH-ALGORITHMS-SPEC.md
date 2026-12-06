# 10 — Đặc Tả Thuật Toán Toán Học & Hình Học Cốt Lõi (Geometry & Math Algorithms Spec)

- **Ngày lập:** 2026-11-24
- **Phiên bản:** `1.0 — Core Computational Geometry & CAD Algorithms Spec`
- **Tài liệu liên kết:** [07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md](07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md) | [08-MASTER-ROADMAP.md](08-MASTER-ROADMAP.md) | [09-INTERACTION-AND-STATE-MACHINE-SPEC.md](09-INTERACTION-AND-STATE-MACHINE-SPEC.md)
- **Mục đích:** Định nghĩa rõ mô hình toán học, cấu trúc dữ liệu, độ phức tạp tính toán, cách xử lý trường hợp suy biến (*edge cases*) và ngưỡng nghiệm thu định lượng (`Headless TDD`) cho toàn bộ 4 trụ cột thuật toán của **TubeCAD** trên nền `Eigen 3.4.0`, `OCCT 7.9.0`, `SolveSpace`, và `VTK 9.3.1`.

---

## 1. Trụ Cột 1 — Xử Lý Lưới STL Lớn, Chống Xuyên Vách & Khớp Chuẩn (`TubeCAD.Scan` — Tầng 1, Eigen-Only)

### 1.1. Cấu Trúc `ImmutableRawMesh`, BVH & `DisplayLodMesh` (`(01), (04), (07)`)
Để nạp và thao tác mượt file scan thực địa như `PG1_aligned.stl` (`366 MB`, `7,328,641` tam giác) mà không làm sai lệch tọa độ đo:

- **Tách dữ liệu bất biến:**
  - `ImmutableRawMesh` (Tầng 1, chỉ đọc sau khi nạp): lưu mảng phẳng liên tục trong bộ nhớ (`std::vector<Eigen::Vector3f> vertices`, `std::vector<uint32_t> indices`, `std::vector<Eigen::Vector3f> faceNormals`, và bảng kề `triangleAdjacency[3 * numTris]` xây bằng hash cạnh `(min(u,v), max(u,v))` để phục vụ `Magic Wand` trong $O(1)$/bước).
  - `DisplayLodMesh` (Tầng 3, VTK): sinh từ bản sao qua **Spatial Grid Vertex Clustering** (tạo lưới LOD ~`300k–500k` tam giác trong `< 2s`, nhanh gấp ~30 lần `vtkQuadricDecimation` trên 7.3M tam giác!) và cập nhật nhanh khi người dùng kéo `Workzone Crop Box`.
- **Cây chỉ mục không gian BVH (Bounding Volume Hierarchy — Binned SAH):**
  - Mỗi nút lưu `AABB (min, max)` và chỉ số dải tam giác (`leafSize <= 16`).
  - **Độ phức tạp & hiệu năng mục tiêu trên `7.3M` tam giác:**
    - Dựng BVH đa luồng: `< 3–4s` (chạy nền sau khi hiện LOD).
    - Truy vấn tia `Ray-Triangle` (thuật toán **Möller–Trumbore**): $O(\log N)$, `< 0.1 ms`/click.
    - Truy vấn vùng lân cận bán kính $R$ hoặc lọc `Workzone Crop Box`: $O(\log N + k)$, `< 2 ms`.
    - Cắt mặt phẳng `Live Section Slice`: chỉ duyệt nhánh BVH có AABB nằm 2 phía mặt phẳng → `< 30 ms` trong `Crop Box`.
- **Ẩn nhiễu rời `Clean Islands` (`(07)`):** Chạy BFS/Union-Find trên `triangleAdjacency` tìm các thành phần liên thông (*Connected Components*); gắn cờ ẩn (`hiddenFlag`, không xóa khỏi Raw Mesh) mọi cụm có số tam giác `< minIslandRatio * maxComponentTriangles` (mặc định `< 0.5%` hoặc `< 500` tam giác).

### 1.2. Lọc Chống Xuyên Vách (`Camera-Facing Anti-Bleed`) & `Magic Wand` (`(09)–(15)`)
- **Chống xuyên vách tôn mỏng:** Khi người dùng dùng `Paint Brush` hoặc `Magic Wand` trên thân xe scan 2 mặt, một tam giác $t_i$ có pháp tuyến đơn vị $\mathbf{n}_i$ chỉ được nhận nếu:
  $$\mathbf{n}_i \cdot \mathbf{v}_{\text{toCam}} > \cos(\theta_{\max}) \quad (\text{mặc định } \theta_{\max} = 75^\circ)$$
  kết hợp kiểm tra độ sâu tia đầu tiên (*front-surface hit*) theo hướng nhìn camera để loại bỏ hoàn toàn bề mặt bên kia vách tôn.
- **Thuật toán `Magic Wand` (Region Growing):** Bắt đầu từ tam giác gốc $t_0$ có pháp tuyến $\mathbf{n}_0$, loang BFS qua `triangleAdjacency`: nhận tam giác kề $t_j$ nếu:
  1. $t_j$ nằm trong `Workzone Crop Box` và thỏa `Camera-Facing`,
  2. $\arccos(\operatorname{clamp}(\mathbf{n}_j \cdot \mathbf{n}_0, -1, 1)) \le \alpha_{\text{global}}$ (mặc định `15°`) và góc với tam giác cha $\le \alpha_{\text{step}}$ (mặc định `8°`),
  3. Khoảng cách trực giao tới mặt phẳng trung bình cập nhật không vượt quá ngưỡng `planarityTolMm` (mặc định `1.5 mm`).

### 1.3. `Best-Fit Plane` Chống Ngoại Lai (SVD + Huber IRLS) (`(15)`)
- **Đầu vào:** Tập điểm $\{\mathbf{p}_i\}_{i=1}^N \subset \mathbb{R}^3$ trích từ các đỉnh tam giác đã chọn (lấy trực tiếp từ `ImmutableRawMesh`, tối thiểu $N \ge 3$).
- **Bước 1 (Khởi tạo SVD):** Tính trọng tâm $\bar{\mathbf{p}} = \frac{1}{N}\sum_{i=1}^N \mathbf{p}_i$ và ma trận hiệp phương sai $C = \frac{1}{N}\sum_{i=1}^N (\mathbf{p}_i - \bar{\mathbf{p}})(\mathbf{p}_i - \bar{\mathbf{p}})^T$. Dùng `Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d>` tìm trị riêng $\lambda_0 \le \lambda_1 \le \lambda_2$; vector riêng $\mathbf{e}_0$ ứng với $\lambda_0$ là pháp tuyến khởi tạo $\mathbf{n}^{(0)}$.
  - *Kiểm tra suy biến đồng tuyến:* Nếu $\lambda_1 < 10^{-8} \cdot \lambda_2$ (các điểm thẳng hàng) → trả lỗi `ERR_COLLINEAR_POINTS`.
- **Bước 2 (Tinh chỉnh chống điểm nhiễu gỉ/mối hàn — Huber IRLS 5 vòng):**
  - Tại vòng $k$, tính khoảng cách có dấu $r_i = (\mathbf{p}_i - \bar{\mathbf{p}}^{(k)}) \cdot \mathbf{n}^{(k)}$.
  - Tính độ lệch chuẩn bền vững $\sigma = 1.4826 \cdot \operatorname{median}(|r_i|)$ (kẹp tối thiểu `0.02 mm`).
  - Gán trọng số Huber $w_i = 1$ nếu $|r_i| \le 1.5\sigma$, ngược lại $w_i = \frac{1.5\sigma}{|r_i|}$ (và cắt cứng $w_i = 0$ nếu $|r_i| > 3.5\sigma$).
  - Tính lại trọng tâm & ma trận hiệp phương sai có trọng số $w_i$ → cập nhật $\mathbf{n}^{(k+1)}$ (đảo dấu để hướng về phía camera).
- **Đầu ra định lượng:** `Origin`, `Normal`, `U`, `V`, `rmsErrorMm` $= \sqrt{\frac{1}{N_{\text{in}}}\sum_{i \in \text{in}} r_i^2}$, `maxErrorMm`, và `inlierRatio`.

### 1.4. `Fit Cylinder`, `1-Click Stud/Bolt Extractor` & `Sphere Target` (`(11), (12), (14)`)
1. **`Fit Cylinder / Tube Axis` (`(14)` — 2 tầng: RANSAC + Levenberg–Marquardt):**
   - **Tầng 1 (Kế thừa & tách khỏi VTK từ `SnapPicker`):** 2-point normal RANSAC sinh ứng viên trục $\mathbf{a} = \frac{\mathbf{n}_1 \times \mathbf{n}_2}{\|\mathbf{n}_1 \times \mathbf{n}_2\|}$, chiếu các điểm lên mặt phẳng vuông góc $\mathbf{a}$ để ước lượng tâm $\mathbf{c}_0$ và bán kính $R_0$, chọn mô hình có nhiều inlier nhất (`distanceThreshold` mặc định `1.5 mm`).
   - **Tầng 2 (Tinh chỉnh phi tuyến Gauss–Newton / LM trên tập inlier):**
     - Tham số hóa đường trục quanh ước lượng ban đầu bằng 4 biến tối giản $(\delta u, \delta v, \delta \alpha, \delta \beta)$ trong khung trực chuẩn $(\mathbf{u}_0, \mathbf{v}_0, \mathbf{a}_0)$ cộng 1 biến bán kính $R$ (tổng 5 ẩn, không bị dư bậc tự do hay suy biến dọc trục!).
     - Tối thiểu hóa mục tiêu $E = \sum_{i \in \text{in}} \left( \|(\mathbf{p}_i - \mathbf{c}) \times \mathbf{a}\| - R \right)^2$ bằng tối đa 15 bước LM (hội tụ khi $|\Delta E| < 10^{-9}$).
     - *Edge case:* Nếu cung quét chỉ phủ `< 60°` chu vi ống → đánh cờ cảnh báo `WARN_LOW_ARC_COVERAGE` (khuyên người dùng khóa đường kính ống danh định $R$ đã biết để tăng độ chính xác tâm lên 10 lần!).
2. **`1-Click Stud/Bolt Extractor` (`(11)`):**
   - Từ điểm click trên thân bu-lông, trích 2 vùng cục bộ bán kính `25 mm` quanh điểm click từ BVH:
     - **Cụm trụ (`Stud Shaft`):** Các tam giác có góc pháp tuyến biến thiên đều quanh 1 trục → chạy `Fit Cylinder` lấy trục $\mathbf{a}$ và bán kính $R_{\text{stud}}$ (gợi ý chuẩn M6/M8/M10/M12).
     - **Cụm mặt bích chân (`Base Flange`):** Các tam giác xung quanh có $|\mathbf{n}_j \cdot \mathbf{a}| > 0.90$ → chạy `Best-Fit Plane` tìm mặt bích $\pi_{\text{base}}$.
   - **Giao điểm gốc:** Giao tia trục $\mathbf{a}$ với $\pi_{\text{base}}$ cho ra đúng **`DatumPoint` tâm chân bu-lông** + **`DatumAxis` hướng trục bu-lông** trong 1 cú click.
3. **`Sphere Target Extractor` (`(12)`):**
   - Giải khởi tạo tuyến tính bằng `Eigen::ColPivHouseholderQR` từ phương trình chuẩn hóa:
     $$2 x_i c_x + 2 y_i c_y + 2 z_i c_z + d = x_i^2 + y_i^2 + z_i^2 \quad \text{với } d = R^2 - \|\mathbf{c}\|^2$$
   - Tinh chỉnh 5 vòng Gauss–Newton trên sai số bán kính thực $e_i = \|\mathbf{p}_i - \mathbf{c}\| - R$ (bác bỏ ngoại lai bằng IRLS tương tự mặt phẳng).

### 1.5. Căn Trục `3-2-1` (`(05)`), `Symmetry Plane` (`(06)`), `Live Section` (`(18)`) & `Smart Fit` (`(23)`)
- **Căn trục `3-2-1`:** Từ `Primary Plane` ($\hat{\mathbf{z}}$), chiếu vector `Secondary Axis` $\mathbf{d}_2$ lên mặt phẳng: $\hat{\mathbf{x}} = \operatorname{normalize}(\mathbf{d}_2 - (\mathbf{d}_2 \cdot \hat{\mathbf{z}})\hat{\mathbf{z}})$, $\hat{\mathbf{y}} = \hat{\mathbf{z}} \times \hat{\mathbf{x}}$. Tạo ma trận biến đổi cứng `Eigen::Isometry3d` đưa `Origin Point` về $(0,0,0)$. Kiểm tra $|\mathbf{d}_2 \cdot \hat{\mathbf{z}}| < 0.985$ (cấm trục thứ cấp song song pháp tuyến mặt chính).
- **`Symmetry Plane`:** Với cặp điểm trái/phải $(\mathbf{p}_L, \mathbf{p}_R)$ do người dùng chọn (hoặc mẫu đối xứng), mặt phẳng khởi tạo đi qua trung điểm $\mathbf{m} = \frac{\mathbf{p}_L + \mathbf{p}_R}{2}$ với pháp tuyến $\mathbf{n} = \operatorname{normalize}(\mathbf{p}_R - \mathbf{p}_L)$; tùy chọn chạy 5 vòng **Symmetric ICP** phản chiếu tập điểm trong `Crop Box` qua mặt phẳng và tối ưu hóa đối xứng cực nhỏ.
- **`Live Section Slice`:** Duyệt BVH tìm tất cả tam giác cắt mặt phẳng $\pi$ ($s_a = (\mathbf{v}_a - \mathbf{O})\cdot\mathbf{n}$ đổi dấu giữa 3 đỉnh), nội suy tuyến tính 2 giao điểm trên cạnh tam giác tạo đoạn thẳng $e_k$, nối đoạn qua bảng băm tọa độ lượng tử hóa $10^{-4}\text{ mm}$ thành danh sách `Polyline2D` trong hệ $(u, v)$ của $\pi$.
- **`Smart Fit-Segment` trong Sketch (`(23)`):**
  1. Đơn giản hóa polyline bằng **Ramer–Douglas–Peucker** ($\varepsilon = 0.05\text{ mm}$) và tách tại các đỉnh góc gãy $> 20^\circ$.
  2. Trên mỗi chuỗi điểm con: thử song song **PCA Line Fit** (`rms_line`) và **Taubin Algebraic Circle Fit** (`rms_arc`).
  3. Chọn `Arc/Circle` nếu `rms_arc < 0.6 * rms_line` VÀ góc cung $\ge 15^\circ$ VÀ bán kính $1.0\text{ mm} \le R \le 2000\text{ mm}$; ngược lại xuất `Line`.

---

## 2. Trụ Cột 2 — 2D Sketch trên Mặt Phẳng 3D Tổng Quát & `SolveSpace` (`TubeCAD.Model` — Tầng 2)

### 2.1. Hệ Tọa Độ Mặt Phẳng 3D Tổng Quát (`SketchPlaneFrame` — Vá triệt để `SC-G0-02`)
Mọi `Sketch` đều gắn cứng một khung trực chuẩn phải $F = (\mathbf{O}, \hat{\mathbf{U}}, \hat{\mathbf{V}}, \hat{\mathbf{N}})$ (`gp_Ax2` trong OCCT):
- **Ánh xạ 2D → 3D:** $\mathbf{P}_{3D}(u, v) = \mathbf{O} + u\hat{\mathbf{U}} + v\hat{\mathbf{V}}$.
- **Ánh xạ 3D → 2D:** $u = (\mathbf{P}_{3D} - \mathbf{O})\cdot\hat{\mathbf{U}}, \quad v = (\mathbf{P}_{3D} - \mathbf{O})\cdot\hat{\mathbf{V}}$.
- **Quy tắc đơn nguồn (Single Source of Truth):**
  - `SolveSpace` (`libslvs`) chỉ giải ràng buộc trong mặt phẳng 2D cục bộ $(u, v)$.
  - Cả `SketchVisualizer` (VTK), `SketchInteractorStyle` (ray-plane intersection khi di chuột), lẫn `Sketch::toWire()` / `toFace()` (OCCT `gp_Circ(gp_Ax2(center3D, N, U), r)` và `BRepBuilderAPI_MakeEdge`) đều dùng duy nhất hàm chuyển đổi của `SketchPlaneFrame`. **Không một dòng code nào được phép giả định $z = 0$.**

### 2.2. Thuật Toán Tìm Miền Kín Đa Lỗ (`ClosedProfileFinder` — Planar Half-Edge Arrangement)
Để người dùng vẽ nhiều hình đè nhau/giao nhau vẫn click chọn được từng ô kín (giống Fusion 360 / Shapr3D) và tự xử lý lỗ bên trong:
1. **Lọc thực thể thực:** Bỏ qua mọi `isConstruction == true`.
2. **Tách tại giao điểm (*Planar Subdivision*):** Tìm toàn bộ giao điểm giữa các cặp `Line–Line`, `Line–Arc/Circle`, `Arc–Arc` (dung sai nối đầu mút `1e-4 mm`), chia nhỏ thành tập đoạn/cung sơ cấp không cắt nhau ở giữa.
3. **Loại bỏ cạnh cụt (*Dangling Edge Pruning*):** Xóa lặp các đỉnh có bậc `deg <= 1` (không thể thuộc chu trình kín).
4. **Duyệt mặt tối thiểu (*Minimal Face Extraction*):** Tại mỗi đỉnh, sắp xếp các nửa cạnh đi ra theo góc tiếp tuyến tăng dần; đi theo quy tắc *rẽ phải/trái sát nhất kế tiếp* để liệt kê toàn bộ chu trình sơ cấp không chồng lấn.
5. **Phân cấp Biên Ngoài (`CCW`) vs Lỗ Trong (`CW`):** Tính diện tích có dấu của từng chu trình bằng tích phân Green (xấp xỉ cung bằng đa giác mịn cho bước phân loại); dựng cây chứa nhau bằng kiểm tra *Winding Number* → mỗi miền kín xuất ra `SketchProfile { outerEdges, innerHoleLoops[] }` chuyển thẳng sang `BRepBuilderAPI_MakeFace(outerWire)` + `faceBuilder.Add(innerHoleWire)` (chú ý đảo chiều wire lỗ đúng quy chuẩn OCCT!).

### 2.3. `Corner Relief ("Mouse Hole")` (`(27)`) & `Trim/Extend` (`(25)`)
- **`Corner Relief` tại góc giao $V$ của 2 cạnh đơn vị $\hat{\mathbf{t}}_1, \hat{\mathbf{t}}_2$:**
  - Vector phân giác trong $\hat{\mathbf{b}} = \operatorname{normalize}(\hat{\mathbf{t}}_1 + \hat{\mathbf{t}}_2)$, nửa góc $\phi = \frac{1}{2}\arccos(\hat{\mathbf{t}}_1\cdot\hat{\mathbf{t}}_2)$.
  - Với kiểu *Circular Relief* bán kính $R$ lùi vào góc: đặt tâm cung tròn tại $V$ (hoặc dịch nhẹ dọc $-\hat{\mathbf{b}}$ một đoạn $\delta$ theo chế độ *Teardrop / Offset Relief*), cắt bỏ đoạn dài $d$ trên 2 cạnh gốc rồi nối bằng cung tròn $270^\circ$ (hoặc $2\pi - 2\phi$) hướng ra ngoài góc → đảm bảo miền kín hợp lệ 100% cho tia cắt laser.

---

## 3. Trụ Cột 3 — 3D Solid Modeling, `Up-to-STL + Offset` & `TopoRef` (`OCCT 7.9` — Tầng 2)

### 3.1. Quản Lý Body (`BodyRegistry`) & `Persistent TopoRef` (Vá triệt để `SC-G0-04/05`)
- **`BodyRegistry` trong `PartDocument`:** Thay thế 1 biến `m_combinedShape` duy nhất bằng `std::vector<SolidBodyRecord> { bodyId, name, material, status (Active/Consumed/Suppressed), TopoDS_Shape, lastFeatureId }`.
  - `New Body`: thêm `SolidBodyRecord` mới ở trạng thái `Active`.
  - `Join / Cut / Intersect`: thực hiện Boolean trên các `Active` body mục tiêu, chuyển snapshot cũ sang `Consumed` và cập nhật shape mới vào đúng `bodyId` đích → **không bao giờ xuất lẫn khối trung gian đã bị cắt bỏ ra STEP/STL**.
  - `Symmetric Extrude` & `TwoSides` (khớp hợp đồng `ExtrudeFeature` hiện hữu với `m_depth` và `m_depth2`):
    - Khi `mode == Symmetric` và `m_depth2 <= 0`: hiểu `m_depth` là tổng chiều dày đối xứng (`-m_depth/2` đến `+m_depth/2`); dịch `profileFace` lùi $-\frac{h}{2}\hat{\mathbf{n}}$ và dùng **1 phép duy nhất** `BRepPrimAPI_MakePrism(translatedFace, +h * n)`.
    - Khi `mode == TwoSides` (hoặc `Symmetric` có `m_depth2 > 0` từ caller cũ): dịch `profileFace` lùi $-d_2\hat{\mathbf{n}}$ và đùn **1 phép duy nhất** chiều dài $+(d_1 + d_2)\hat{\mathbf{n}}$ — luôn sạch tuyệt đối, không tạo đường seam thừa ở giữa như việc ghép 2 prism!
- **Định danh mặt/cạnh bền vững (`TopoRef`):**
  - Không lưu chỉ số `TopTools_IndexedMapOfShape` trực tiếp vào file lưu.
  - Cấu trúc `TopoRef`: `{ ownerBodyId, creatorFeatureId, role (CapStart | CapEnd | SideWall | BlendFace | SplitFace), sourceSketchEntityId, geometricSignature (centroid, normal, area/length) }`.
  - Khi rebuild Feature DAG: bước 1 truy vết qua `BRepAlgoAPI::Modified() / Generated()` của OCCT; nếu không khớp duy nhất, bước 2 đối chiếu theo `(creatorFeatureId, role, sourceSketchEntityId)` + điểm gần nhất `geometricSignature`; nếu vẫn không tìm thấy (do người dùng xóa hẳn nét Sketch gốc) → đánh trạng thái `STALE_MISSING_REF` lên đúng feature phụ thuộc mà không làm hỏng tài liệu.

### 3.2. Thuật Toán `Extrude Up-to-STL Surface + Weld Offset Gap` (`(31)`)
Tránh tuyệt đối việc đưa cả lưới STL hàng triệu tam giác vào Boolean OCCT (vốn gây treo hoặc lỗi non-manifold). Quy trình 4 bước định lượng:

1. **Trích tập tam giác chân đùn (BVH Clipping):** Lấy hộp bao 2D của `SketchProfile` mở rộng viền `+5 mm`, quét khối hộp vô hạn dọc hướng đùn $\hat{\mathbf{d}}$ qua BVH của `ImmutableRawMesh` để thu thập đúng tập tam giác $T_{\text{roi}}$ giao với vùng đùn (thường chỉ `200 – 5,000` tam giác).
   - *Edge case:* Nếu $T_{\text{roi}} = \emptyset$ (hướng đùn không chạm vào STL) → trả ngay `ERR_NO_STL_INTERSECTION` kèm gợi ý đảo chiều đùn (`Flip Direction`).
2. **Đùn khối thô quá tầm:** Tính $h_{\max} = \max_{\mathbf{p} \in T_{\text{roi}}} (\mathbf{p} - \mathbf{O}_{\text{sketch}}) \cdot \hat{\mathbf{d}} + 10\text{ mm}$, tạo `rawSolid = BRepPrimAPI_MakePrism(profileFace, h_max * d)`.
3. **Tạo Mặt Cắt Chuẩn (Dual-Strategy Surface Cutter):**
   - **Chiến lược ưu tiên (Smooth B-Spline Surface — dành cho 90% mặt tôn/sườn xe):** Lấy lưới lấy mẫu đều $(u_i, v_j)$ (`25×25` đến `40×40` tia bắn song song $\hat{\mathbf{d}}$ trúng $T_{\text{roi}}$). Với các ô lưới bị tia bắn trượt do **lỗ thủng cục bộ trên lưới scan STL**, nội suy lấp giá trị độ sâu bằng **Inverse Distance Weighting (IDW)** từ các tia láng giềng hợp lệ (cảnh báo `WARN_STL_HOLE_INTERPOLATED` nếu tỉ lệ trượt `> 15%`, từ chối `ERR_INSUFFICIENT_STL_SUPPORT` nếu `> 60%`). Sau đó trừ mỗi độ sâu đi đúng **`weldOffsetGapMm`**, rồi dựng mặt trơn bằng `GeomAPI_PointsToBSplineSurface` (`DegMin=3, DegMax=3, Continuity=C2`, sai số `< 0.15 mm`).
   - **Chiến lược dự phòng (Local Triangulated Shell — cho góc gãy sắc):** Khi độ cong/góc gãy của $T_{\text{roi}}$ vượt quá khả năng mặt trơn, dịch đỉnh $T_{\text{roi}}$ lùi $-\text{weldOffsetGapMm} \cdot \hat{\mathbf{d}}$, khâu thành `TopoDS_Shell` bằng `BRepBuilderAPI_Sewing` làm dao cắt.
4. **Cắt & Kiểm chứng (`BOPAlgo_Splitter`):** Tách `rawSolid` bằng mặt cắt trên, chọn mảnh chứa mặt gốc `profileFace`, kiểm chứng `BRepCheck_Analyzer::IsValid() == true`.

### 3.3. `Hole Wizard + Wrench Clearance` (`(34)`), `Fillet/Chamfer` (`(35)`) & `Flat Plate DXF` (`(48)`)
- **`Virtual Wrench Clearance` (`(34)`):** Dựng khối trụ ảo đồng trục lỗ có bán kính $R_{\text{socket}}$ (tra bảng tiêu chuẩn đầu khẩu tuýp DIN 3124 cho từng cỡ bu-lông + `2 mm` khe lọt) và chiều dài $L_{\text{socket}}$, kiểm tra:
  - Va chạm với `ImmutableRawMesh` qua BVH (khoảng cách tam giác tới đoạn trục trụ `< R_socket`).
  - Va chạm với các `SolidBody` / `Tube` lân cận qua `BRepExtrema_DistShapeShape::Value() < 0.1 mm`.
- **`Fillet / Chamfer` An Toàn (`(35)`):** Bọc `try/catch (const Standard_Failure&)`; trước khi chạy `BRepFilletAPI_MakeFillet`, kiểm tra nhanh $r < 0.49 \cdot \min(\text{adjacentEdgeLength})$ để trả cảnh báo sớm `ERR_FILLET_RADIUS_TOO_LARGE` kèm danh sách cạnh quá nhỏ.
- **Trích Biên Dạng Phẳng `Flat Plate DXF 1:1`:** Quét các `TopAbs_FACE` dạng `GeomAbs_Plane` trên body, tìm cặp mặt phẳng song song có diện tích lớn nhất & đối pháp tuyến cách nhau đúng chiều dày $t$; xác minh mọi mặt thành bên đều vuông góc với 2 mặt đó (là tấm phẳng cắt laser 2D); chiếu outer wire + inner hole wires về hệ tọa độ 2D mặt phẳng và xuất ra thực thể `LINE / ARC / CIRCLE` (nội suy spline hiếm gặp thành `BiArc` dung sai `≤ 0.02 mm` để máy cắt laser chạy mượt không giật).

---

## 4. Trụ Cột 4 — Khung Ống Roll Cage, `2-Click / Auto-Notch` Bù ID/OD Laser & Kiểm Lỗi Gia Công (`TubeCore` — Tầng 2)

### 4.1. Hình Học `BentTube` & Kiểm Lỗi Vật Lý Khuôn Uốn (`(41), (42), (47)`)
Cho đường tâm gồm $M+1$ đỉnh $\mathbf{P}_0, \dots, \mathbf{P}_M$ và khuôn uốn bán kính $R_{\text{CLR}}$, chiều dài kẹp tối thiểu $L_{\text{clamp}}^{\min}$:
- Tại mỗi đỉnh uốn $i \in \{1 \dots M-1\}$:
  - Vector vào $\hat{\mathbf{u}}_i = \operatorname{normalize}(\mathbf{P}_i - \mathbf{P}_{i-1})$, vector ra $\hat{\mathbf{v}}_i = \operatorname{normalize}(\mathbf{P}_{i+1} - \mathbf{P}_i)$.
  - Góc uốn (Bend Angle): $\theta_i = \arccos(\operatorname{clamp}(\hat{\mathbf{u}}_i \cdot \hat{\mathbf{v}}_i, -1, 1))$.
  - Độ lùi tiếp tuyến (*Tangent Setback*): $T_i = R_{\text{CLR}} \cdot \tan(\theta_i / 2)$.
- **Độ dài đoạn thẳng khả dụng giữa 2 lần uốn:**
  - Đầu ống: $L_0 = \|\mathbf{P}_1 - \mathbf{P}_0\| - T_1$.
  - Giữa 2 góc uốn: $L_i = \|\mathbf{P}_{i+1} - \mathbf{P}_i\| - T_i - T_{i+1}$.
  - Cuối ống: $L_{M-1} = \|\mathbf{P}_M - \mathbf{P}_{M-1}\| - T_{M-1}$.
- **Cổng kiểm lỗi DFM:**
  - Nếu bất kỳ $L_i < 0$: `ERR_BEND_OVERLAP` (2 cung uốn đè nhau, không thể dựng cung tiếp tuyến).
  - Nếu $0 \le L_i < L_{\text{clamp}}^{\min}$: `ERR_MIN_CLAMP_VIOLATION` (máy uốn không đủ chỗ ngậm má kẹp giữa 2 bend; vẫn vẽ preview nhưng tô đỏ đoạn $i$).
- **Quy ước phân tách cứng:** `CutWeldMember` chỉ lưu `(P_start, P_end, OD, Wall)` và tuyệt đối không tính `CLR / YBC` (bảo toàn bất biến `DEC-SC-004`).

### 4.2. Thuật Toán `2-Click Quick Notch` với Bù Thành Ống `ID/OD` cho Máy Cắt Laser (`(43)`)

Đây là bài toán kỹ thuật quan trọng nhất của nhánh gia công ống. Với máy cắt Laser ống 4 trục tiêu chuẩn (tia laser luôn chiếu xuyên qua tâm ống, cắt vuông góc thành ống chứ không vát nghiêng 5 trục), **nếu chỉ trừ mặt trụ ngoài (`OD`) của ống chính thì thành trong (`ID`) của ống nhánh sẽ đụng vào ống chính và không thể lắp lọt!**

#### Quy trình 5 bước xử lý chính xác & chống lỗi OCCT:
1. **Nhận diện hình học cục bộ tại nút giao:**
   - Tìm đoạn/cung gần nhất trên đường tâm `Branch` (bán kính ngoài $R_b = D_b/2$, bán kính trong $r_b = R_b - t_b$) và đường tâm `Header` (bán kính ngoài $R_h = D_h/2$).
   - Kiểm tra nhanh khoảng cách tối thiểu $d_{\min}$ giữa 2 đường tâm: nếu $d_{\min} \ge R_b + R_h + g_{\text{weld}}$ → trả ngay `ERR_TUBES_DO_NOT_INTERSECT` (không gọi Boolean vô ích).
2. **Tạo Khối Dao Cắt Mở Rộng (`Extended Cutter Solid` — Diệt lỗi mặt tiếp tuyến OCCT):**
   - Bán kính dao cắt hiệu dụng: $R_{\text{cut}} = R_h + g_{\text{weld}}$ (với $g_{\text{weld}} \ge 0$ là khe hở hàn người dùng nhập).
   - **Kéo dài 2 đầu dao cắt:** Nếu `Header` là đoạn thẳng hoặc cung uốn kết thúc gần vùng giao, kéo dài tiếp tuyến 2 đầu khối đặc `Header` thêm $\Delta L_{\text{ext}} = \max(15\text{ mm}, D_h)$ để dao cắt luôn xuyên hoàn toàn qua thành ống nhánh, loại bỏ 100% trường hợp coplanar/tangent khiến `BRepAlgoAPI_Cut` lỗi!
3. **Phân nhánh chế độ bù thành Laser (`LaserWallMode`):**
   - **Chế độ `OuterDiameter (OD)` (cho máy cắt plasma/laser 5 trục có vát mép hoặc kiểm tra ghép hình khối thực):**
     - Cắt trực tiếp khối đặc rỗng `BranchSolid` bằng khối đặc đặc ruột `ExtendedHeaderCutter` thông qua `BRepAlgoAPI_Cut` với `SetFuzzyValue(min(1e-3, 1e-4 * min(R_b, R_h)))`.
   - **Chế độ `InnerDiameter (ID)` (Mặc định chuẩn cho máy cắt Laser 4 trục xuyên tâm):**
     - Mục tiêu: đường cắt xuyên tâm vuông góc trục ống nhánh sao cho **mép trong (`ID`) của ống nhánh vừa khít bề mặt ngoài $R_{\text{cut}}$ của ống chính** (không bao giờ bị cấn thành ống khi lắp ghép).
     - **Cách tính hình học chính xác cho mọi góc nghiêng $\alpha$ & độ lệch tâm (*offset*):**
       1. Với đoạn thẳng đầu ống nhánh (trục $\hat{\mathbf{a}}_b$, gốc $\mathbf{O}_b$, góc quanh chu vi $\varphi \in [0, 2\pi)$):
          - Tại mỗi góc $\varphi$, xét tia dọc trục ống nhánh nằm trên **mặt trụ trong** bán kính $r_b$: $\mathbf{q}(s, \varphi) = \mathbf{O}_b + r_b(\cos\varphi\,\hat{\mathbf{u}}_b + \sin\varphi\,\hat{\mathbf{v}}_b) + s\hat{\mathbf{a}}_b$.
          - Tìm giao điểm $s_{\text{ID}}(\varphi)$ của tia này với bề mặt `ExtendedHeaderCutter` (giải phương trình bậc 2 giải tích với trụ thẳng, hoặc `IntCurvesFace_ShapeIntersector` cho đoạn ống chính đang uốn cong!).
          - *Bù cả góc cắt lệch mạnh:* Tính đồng thời $s_{\text{OD}}(\varphi)$ trên mặt trụ ngoài $R_b$; chọn giá trị lùi sâu an toàn hơn về phía thân giữ lại: $s_{\text{safe}}(\varphi) = \min_{\text{toward keep}}(s_{\text{ID}}(\varphi), s_{\text{OD}}(\varphi))$ (đảm bảo **cả thành trong lẫn thành ngoài đều không bao giờ xâm phạm vào ống chính**!).
       2. Dựng **Mặt Cắt Ruled Xuyên Tâm (`Radial Laser Cut Surface`)** nối đường cong 3D trên mặt trong $(r_b, \varphi, s_{\text{safe}}(\varphi))$ ra ngoài bán kính $R_b + 5\text{ mm}$ theo đúng phương tia laser xuyên tâm $(\cos\varphi\,\hat{\mathbf{u}}_b + \sin\varphi\,\hat{\mathbf{v}}_b)$ → tạo khối cắt phụ và cắt `BranchSolid` bằng `BRepAlgoAPI_Cut`!
       3. Kết quả thu được là khối 3D B-Rep hợp lệ có **thành vết cắt vuông góc hoàn toàn với tâm ống**, đưa sang `ITubeUnfoldAdapter` ở Phase 5 cho ra đường cắt Laser 4 trục chính xác tuyệt đối không cần xấp xỉ lại!
4. **Chế độ `Miter Joint` (Cắt vát góc nối 2 đầu ống):**
   - Tại điểm giao $\mathbf{P}_J$ của 2 trục hướng về nút giao $\hat{\mathbf{t}}_1, \hat{\mathbf{t}}_2$, pháp tuyến mặt phẳng phân giác là $\hat{\mathbf{n}}_{\text{miter}} = \operatorname{normalize}(\hat{\mathbf{t}}_1 - \hat{\mathbf{t}}_2)$.
   - Cắt mỗi ống bằng nửa không gian (*Half-Space Solid*) đặt cách $\mathbf{P}_J$ một khoảng $\frac{1}{2}g_{\text{weld}}$ về phía thân ống đó.
5. **Chọn mảnh giữ lại (`Keep Side` / `Flip`) & Kiểm chứng B-Rep:**
   - Sau cắt, nếu kết quả gồm $\ge 2$ `TopAbs_SOLID` (do ống nhánh đâm xuyên qua ống chính), chọn solid có khoảng cách tới điểm click người dùng (hoặc đầu xa giao điểm của ống nhánh) nhỏ nhất; đảo mảnh khi `flipSide == true`.
   - Kiểm chứng bắt buộc: `BRepCheck_Analyzer(result).IsValid()`; nếu có lỗi vi mô dung sai → chạy 1 lượt `ShapeFix_Shape` rồi kiểm lại, nếu vẫn lỗi trả mã `ERR_NOTCH_BOOLEAN_INVALID`.

### 4.3. Thuật Toán `Auto-Notch All` (`(44)`)
1. Xây đồ thị giao cắt $G = (V, E)$ bằng quét cặp ống có AABB mở rộng giao nhau và $d_{\min} < R_1 + R_2 + 2\text{ mm}$.
2. Xác định quan hệ `(Branch, Header)` cho mỗi cạnh $e = (T_a, T_b)$ theo 3 tầng ưu tiên rõ ràng:
   - **Ưu tiên 1 (Role):** `MainHoop > A_Pillar / Halo > DoorBar / CrossBar > GussetBrace` (nếu người dùng gắn vai trò).
   - **Ưu tiên 2 (Topology — Quan trọng nhất):** Nếu 1 đầu mút của $T_a$ nằm trong bán kính $1.5 R_b$ quanh điểm giao còn $T_b$ chạy xuyên qua liên tục → **`T_a` là Branch, `T_b` là Header**.
   - **Ưu tiên 3 (Geometry):** Nếu cả 2 đều xuyên qua hoặc cùng kết thúc ở nút giao → ống có `OD` lớn hơn làm `Header`; nếu bằng `OD` và cùng kết thúc tại đỉnh → đề xuất `Miter Joint`.
3. Thực thi từng nút giao độc lập và tổng hợp `AutoNotchReport` (đếm `succeeded / warnings / failed`) để người dùng duyệt hoặc đảo `Flip` riêng từng nút.

### 4.4. Bản Đồ Va Chạm STL, Kiểm Mỏ Hàn `TIG Clearance` (`(46b)`) & `Welding Jig` (`(45)`)
- **Bản đồ khoảng hở với STL:** Lấy mẫu bề mặt toàn khung ống + Bracket (`step ~ 3–5 mm`), truy vấn khoảng cách ngắn nhất tới `ImmutableRawMesh` qua BVH → tô màu đỉnh (`< 0 mm`: Đỏ va chạm; `0–5 mm`: Cam quá sát; `> 5 mm`: Xanh an toàn).
- **Kiểm không gian luồn mỏ hàn `TIG Torch Clearance`:**
  - Dọc theo vòng giao tuyến ngàm mỗi $15^\circ$ (24 điểm quanh mối hàn), xét góc tiếp cận mỏ hàn $\beta \in [45^\circ, 75^\circ]$ nằm trong mặt phẳng vuông góc tiếp tuyến đường hàn.
  - Mô hình mỏ hàn TIG dạng hình nón cụt (đầu chụp sứ `Ø14 mm` ở khoảng cách `5 mm` từ vũng hàn, mở rộng tới `Ø24 mm` ở chiều dài `120 mm`).
  - Tại mỗi điểm, chỉ cần tồn tại **ít nhất 1 hướng nghiêng hợp lệ $\beta$** mà hình nón không giao với STL BVH và các ống/bracket lân cận → điểm đó **Hàn được (Xanh)**; nếu bị chặn mọi hướng → đánh dấu **Đỏ (Kẹt mỏ hàn)** kèm cảnh báo!
- **Sinh cục dưỡng hàn in 3D `Welding Jig` (`(45)`):** Tạo khối bao quanh nút giao 2 ống (dài `40 mm` dọc mỗi nhánh, dày thành `8 mm`), trừ đi (`BRepAlgoAPI_Cut`) 2 ống đã tăng bán kính thêm `+0.30 mm` (dung sai nhựa in 3D FDM) và xẻ rãnh mở $110^\circ$ phía trên để cài/tháo ống dễ dàng → tessellate mịn `0.05 mm` xuất `.stl`.

---

## 5. Trụ Cột 5 — Đồng Bộ Gốc Chuck, `6m Bar Nesting` & Bảng Ngưỡng Kiểm Thử TDD

### 5.1. Đồng Bộ Gốc `Chuck (s=0, Theta=0)` & Hiệu Chuẩn `.tccalib`
- **Gốc cứng 1 chiều:** Mọi tọa độ cắt Laser $(s, \theta)$ do `ITubeUnfoldAdapter` trả về và bảng lệnh uốn $(Y_i, B_i, C_i)$ đều đo từ cùng 1 mốc đầu kẹp `chuckEnd` ($s = 0$) và cùng 1 vector tham chiếu góc xoay `thetaZeroReference` ($\theta = 0^\circ$).
- **Nội suy hiệu chuẩn thực nghiệm (`.tccalib`):** Cho bảng đo thực tế từ máy uốn $\{(C_k^{\text{target}}, \Delta C_k^{\text{springback}}, \Delta L_k^{\text{elong}})\}$ tại các góc chuẩn `30° / 45° / 90° / 120°`, dùng nội suy tuyến tính từng đoạn (*piecewise linear interpolation*) có chặn ngoại suy an toàn để tính góc bù máy uốn và hệ số giãn dài trục trung hòa cho từng góc uốn bất kỳ.

### 5.2. Xếp Cây 6m (`1D Bar Nesting`)
- Gom nhóm mọi chi tiết ống theo khóa `(Material, OD, Wall)`.
- Cho cây nguyên dài $L_{\text{stock}} = 6000\text{ mm}$, vùng kẹp chết cuối cây $L_{\text{dead}}$ (mặc định `150 mm`), mạch cắt laser $w_{\text{kerf}}$ (mặc định `0.3 mm`), chiều dài khả dụng $L_{\text{usable}} = L_{\text{stock}} - L_{\text{dead}}$.
- Áp dụng **Best-Fit Decreasing (BFD)** kèm tối ưu cục bộ **2-Swap Refinement** (chạy `< 10 ms` cho `< 200` đoạn ống, đạt tỷ lệ tận dụng vật liệu `> 92–97%`).

### 5.3. Bảng Ngưỡng Nghiệm Thu Định Lượng cho Headless TDD (Cơ sở cho Bước 4)

Mọi Milestone ở Bước 4 đều phải viết bài test C++ tự động kiểm chứng đúng các ngưỡng toán học sau trước khi viết mã thực thi:

| Nhóm Thuật Toán | Fixture Kiểm Thử Chuẩn | Ngưỡng Định Lượng Bắt Buộc (PASS Gate) |
|---|---|---|
| **BVH + `Live Section`** | Mặt cầu/trụ/hộp synthetic + vùng cắt `PG1_aligned.stl` | Sai số tọa độ điểm giao `≤ 1e-4 mm`; thời gian cắt trong Crop Box `< 50 ms` |
| **`Fit Plane` (SVD + IRLS)** | Mặt phẳng nghiêng + 10% điểm nhiễu ngoại lai (`+5 mm`) | Sai số góc pháp tuyến `≤ 0.05°`; sai số khoảng cách gốc `≤ 0.02 mm` |
| **`Fit Cylinder` & `Stud`** | Trụ `Ø48.3 mm` & Bu-lông `M10` có nhiễu Gaussian `0.05 mm` | Sai số bán kính `≤ 0.05 mm`; góc trục `≤ 0.1°`; tâm chân bu-lông `≤ 0.08 mm` |
| **Sketch 3D Frame & Loop** | Sketch trên mặt phẳng nghiêng `37°` có 1 biên ngoài + 2 lỗ trong | Tọa độ đỉnh 3D khớp `O + uU + vV` trong `≤ 1e-6 mm`; số wire = `3`; `BRepCheck` valid |
| **Extrude `Up-to-STL + Gap`** | Đùn tấm vuông chạm mặt STL nghiêng/cong, `gap = 1.5 mm` | Khoảng cách thực tế từ mặt cuối tới STL bằng `1.5 ± 0.15 mm`; `BRepCheck` valid |
| **`2-Click Notch (ID/OD)`** | Ống nhánh `Ø38×2.5` cắt vào ống chính `Ø48.3×3.0` ở `45°, 60°, 90°` | `BRepCheck` valid; ở chế độ `ID`, không có điểm nào của thành trong xuyên vào ống chính (`penetration = 0.0 mm`, sai số ôm mép `≤ 0.05 mm`) |
| **`Min Clamp` & `1D Nesting`** | Ống 3 bend có 1 đoạn `40 mm < 65 mm`; tập 20 ống xếp cây `6000 mm` | Trả đúng mã `ERR_MIN_CLAMP_VIOLATION` ở đoạn số 2; tổng chiều dài mỗi cây `≤ L_usable` không tràn phôi |
