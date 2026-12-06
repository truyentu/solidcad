# 02 — Đặc tả Module Xử lý STL, Vùng chọn & Dựng chuẩn (`STL Reference & Datum`)

Module này đóng vai trò tương đương một plugin Reverse Engineering tinh gọn (lấy cảm hứng từ **Xtract3D** kết hợp **Mesh2Surface**), biến dữ liệu quét 3D thô thành các đối tượng chuẩn toán học (`Point`, `Line/Axis`, `Plane`, `Section Curve`) để phục vụ thiết kế CAD và đi khung ống.

---

## 1. Kiến trúc dữ liệu Scan bất biến (`Immutable Raw vs. Display LOD`)

> [!IMPORTANT]
> Tuyệt đối không ghi đè lưới giảm tải (`decimated mesh`) lên dữ liệu gốc. Mọi phép đo khoảng cách, cắt lát mặt phẳng và khớp toán học đều phải chạy trên dữ liệu gốc để không làm sai lệch mép lỗ hay mặt lắp.

- **`ScanAsset` Model:**
  - `assetId` (UUID ổn định xuyên suốt vòng đời lưu/mở project), `sourcePath`, `sha256Hash`.
  - `confirmedUnits` (`mm`, `cm`, `m`, `inch`) → quy đổi về đơn vị nội bộ thống nhất của nhân CAD là **`mm`** thông qua ma trận tỷ lệ duy nhất, cộng với `calibrationScaleFactor` (mặc định `1.0`).
  - `worldTransform` (ma trận rigid body `R, t` đưa scan về hệ tọa độ xe/chuẩn thiết kế).
  - **`rawGeometry`:** Dữ liệu tam giác (`vtkPolyData` nguyên bản + cấu trúc tăng tốc không gian `KD-Tree / OBBTree / CellLocator`) giữ bất biến trong RAM.
  - **`displayGeometry`:** Bản giảm lưới (`LOD`) dùng riêng cho VTK Actor để đảm bảo xoay/phóng mượt `60 FPS` ngay cả với file `10+ triệu` tam giác.

---

## 2. Nhập file, Hiệu chuẩn Tỷ lệ & Cô lập Vùng làm việc (`Scan Prep`)

1. **Hộp thoại Import thông minh (`Smart Scan Import Dialog`):**
   - Hỗ trợ định dạng: `.stl` (binary/ASCII), `.ply` (mesh & point cloud), `.obj`, `.xyz / .asc`.
   - Hiển thị tức thì số lượng điểm/tam giác và **Kích thước bao thực tế (`Bounding Box: ΔX × ΔY × ΔZ`)** theo đơn vị đang chọn để người dùng nhận ra ngay nếu chọn nhầm `inch` hoặc `m`.
2. **Hiệu chuẩn bằng Thước thật (`2-Point Caliper / Tape Scale Check`):**
   - Người dùng chọn 2 điểm chuẩn hoặc 2 tâm lỗ trên scan → phần mềm hiện khoảng cách đo trên scan $D_{\text{scan}}$.
   - Người dùng nhập số đo thực tế bằng thước kẹp/thước dây ngoài xe $D_{\text{real}}$ → hiển thị sai số $\Delta = D_{\text{scan}} - D_{\text{real}}$ (mm & %) và cho phép áp dụng hệ số hiệu chuẩn $k = D_{\text{real}} / D_{\text{scan}}$ có lưu vết vào metadata của `ScanAsset`.
3. **Hộp Cô lập Không gian Làm việc (`3D Workzone / ROI Crop Box`):**
   - Khung hộp 3D có 6 tay nắm kéo trực tiếp trên màn hình để khoanh vùng (ví dụ: chỉ giữ lại hốc chân ghế trước trái, ẩn 90% thân xe còn lại).
   - Tự động gán tâm xoay camera (`Camera Focal / Orbit Center`) vào tâm `Crop Box` để thao tác phóng to góc hẹp không bị văng camera. Có nút bật/tắt nhanh `Crop Box` bất cứ lúc nào mà không làm mất dữ liệu `rawGeometry`.
4. **Căn chỉnh Hệ trục Xe & Mặt phẳng Đối xứng (`Vehicle Alignment & Symmetry`):**
   - Hỗ trợ căn chỉnh `3-2-1` (Mặt sàn chính → Trục dọc xe / Mặt bên → Điểm gốc) hoặc chọn cặp điểm đối xứng trái-phải để tự sinh **`Vehicle Symmetry Plane`** cố định trong `Feature Tree`.

---

## 3. Bộ Công cụ Chọn trên Bề mặt STL (`Smart Mesh Selection`)

Để khắc phục triệt để lỗi chọn xuyên qua lớp tôn mỏng (`backface bleed-through`), mọi công cụ chọn trên STL đều đi qua bộ lọc **`Camera-Facing Normal Filter`** (chỉ nhận các tam giác/điểm có tích vô hướng pháp tuyến với tia nhìn hướng về camera và không bị che khuất bởi Z-buffer):

| Công cụ chọn | Cơ chế hoạt động | Mục đích sử dụng chính |
|---|---|---|
| **`Point Pick`** | Bắt chính xác giao điểm tia nhìn với mặt tam giác `rawGeometry` (lưu `assetId + cellId + barycentric` hoặc tọa độ 3D). | Chấm điểm neo đường ống (`Hardpoint`), chọn 3 điểm dựng mặt phẳng. |
| **`Rim / Edge 3-Point Pick`** | Chấm 3 điểm quanh miệng lỗ hoặc gờ cong trên STL. | Nội suy nhanh đường tròn lỗ khi lòng lỗ không quét được. |
| **`Paint Brush` (Cọ tô vùng)** | Giữ chuột trái tô chọn cụm tam giác trong vòng tròn bán kính tùy chỉnh (`Lăn chuột + Alt` đổi cỡ cọ; `Shift` cộng thêm, `Ctrl` trừ bớt). | Tô chọn vùng mặt bích gồ ghề để `Fit Plane` hoặc thân ống/chốt để `Fit Cylinder`. |
| **`Magic Wand` (Đũa thần loang vùng)** | Click 1 lần vào một mặt trên STL → tự động loang chọn toàn bộ tam giác liền kề có độ lệch góc pháp tuyến nhỏ hơn ngưỡng $\theta_{\text{max}}$ (mặc định `8°–15°`, có thanh trượt chỉnh nhanh). | Chọn trọn vẹn 1 mặt phẳng dập hoặc 1 mặt trụ ống chỉ bằng **1 cú click duy nhất**. |

---

## 4. Chuỗi Dựng chuẩn Phân cấp: `STL → Point → Line/Axis → Plane`

Mọi đối tượng chuẩn tạo ra đều là phần tử hạng nhất (`First-Class Datum`) xuất hiện trong `Feature Tree`, có ID ổn định và lưu rõ nguồn gốc (`Provenance` + sai số khớp `RMS / Max Residual`):

### 4.1. Tạo `Reference Point`
1. **Điểm trên bề mặt STL (`Surface Point`):** Click trực tiếp lên STL.
2. **Tâm lỗ / Tâm mặt bích (`Fitted Hole Center`):** Từ vùng vành lỗ hoặc 3 điểm mép lỗ → chiếu lên mặt phẳng cục bộ và khớp đường tròn Least-Squares/RANSAC lấy tâm.
3. **Trích xuất Bu-lông / Chốt nhô ra (`1-Click Stud / Bolt Extractor`):**
   - Dành riêng cho mẹo vặn bu-lông vào lỗ ren trước khi scan: click vào thân bu-lông trên STL → tự động loang chọn thân trụ (`Fit Cylinder Axis`) + nhận diện mặt phẳng nền kế cận (`Base Plane`) → tạo cả **`Hole Axis`** lẫn **`Mounting Point`** tại đúng giao điểm chân lỗ!
4. **Trích xuất Bi cầu / Marker cầu (`1-Click Sphere Center`):** Click vào khối cầu định vị trên STL → RANSAC `Fit Sphere` lấy chính xác tâm cầu 3D.
5. **Điểm dựng hình học (`Constructed Point`):** Trung điểm đoạn thẳng, giao điểm `Line ∩ Plane`, giao điểm `Line ∩ STL`, chiếu vuông góc `Point` lên `Plane/Line`.

### 4.2. Tạo `Reference Line / Axis`
1. **Qua 2 Điểm (`Point-to-Point Line`):** Nối 2 `Reference Point` bất kỳ.
2. **Khớp Trục Trụ từ STL (`Fitted Cylinder Axis`):** Dùng `Magic Wand` hoặc `Brush` chọn bề mặt ống/trục trên STL → RANSAC + tối ưu phi tuyến khớp hình trụ, trả về `Axis` + đường kính khớp $D_{\text{fit}}$ (cho phép dùng trực tiếp để nối tiếp ống mới vào ống cũ).
3. **Giao tuyến 2 Mặt phẳng (`Plane-Plane Intersection`)** hoặc **Đường vuông góc (`Normal Line` đi qua `Point` và vuông góc với `Plane`)**.

### 4.3. Tạo `Reference Plane`
1. **Khớp Mặt phẳng từ vùng chọn STL (`Best-Fit Plane`):** Từ vùng `Magic Wand` / `Brush` → SVD/RANSAC loại bỏ nhiễu hạt (outliers), hiển thị màu xanh các điểm đạt chuẩn (`inliers`) và sai số `RMS (mm)`, cho phép đảo chiều pháp tuyến (`Flip Normal`).
2. **Qua 3 Điểm (`3-Point Plane`)** | **Qua 1 Điểm + 1 Đường thẳng (`Point & Line`)** | **Qua 1 Điểm + Vuông góc với 1 Trục (`Normal to Axis/Curve`)**.
3. **Mặt phẳng Song song cách khoảng (`Offset Plane`)**, **Mặt phẳng Nghiêng góc quanh trục (`Angle Plane`)**, và **Mặt phẳng Chia đôi / Đối xứng (`Midplane` giữa 2 mặt hoặc 2 điểm)**.

---

## 5. Cắt lát Trực tiếp & Hiển thị Thông minh khi Sketch (`Live Section & Foreground Clip`)

Đây là cầu nối quyết định trải nghiệm mượt mà khi chuyển từ bước `Plane` sang bước `Sketch`:

1. **`Live Section Slice` trên mọi `Plane`:**
   - Khi chọn bất kỳ `Plane` nào (hoặc kéo thanh trượt offset dọc theo pháp tuyến `Plane`), phần mềm tính giao tuyến thời gian thực giữa `Plane` và `rawGeometry` (với lưới tam giác dùng thuật toán cắt mặt phẳng–tam giác nối chuỗi contour; với đám mây điểm dùng dải mỏng `Slab ±δ mm` chiếu lên mặt phẳng).
   - Hiển thị đường cắt bằng nét màu nổi độ tương phản cao (ví dụ hồng neon / cam sáng), tách bạch các đoạn kín/hở và tuyệt đối **không tự nối tắt đường thẳng băng qua vùng khuyết thiếu dữ liệu scan**.
2. **`Auto-Clip Foreground` khi vào Sketch:**
   - Khi bấm `New Sketch` trên một `Plane`, camera quay vuông góc (`Normal to Plane`) và **tự động bật mặt phẳng cắt phần cứng (`VTK Clipping Plane`) ẩn toàn bộ phần lưới STL nằm phía trước mặt Sketch** để không bao giờ bị vách xe che tầm nhìn.
   - Cung cấp thanh công cụ nhỏ góc màn hình gồm 3 chế độ nhìn nền STL lúc Sketch:
     - `Hide Front (Default)`: Ẩn phía trước, nhìn thấy đường cắt lát + phần nền STL phía sau.
     - `Slice Only (±Δ mm)`: Chỉ hiện duy nhất dải cắt mỏng quanh mặt Sketch, ẩn sạch toàn bộ phần xe trước và sau cho màn hình trắng thoáng tuyệt đối.
     - `Full Ghost`: Hiện lại toàn bộ xe ở dạng bán trong suốt.
3. **`Smart Fit-Segment` từ đường cắt lát vào Sketch:**
   - Đường cắt lát STL mặc định nằm ở lớp tham chiếu nền (không gây nặng bộ giải `SolveSpace`, không bắt con trỏ hít bừa vào đỉnh tam giác thô).
   - Người dùng có thể vẽ đè tự do, bật `Snap to Slice`, hoặc dùng công cụ **`Fit Line / Fit Arc / Fit Circle`** quét lên một đoạn của đường cắt lát để sinh ra ngay thực thể Sketch chuẩn toán học kèm hiển thị độ lệch lớn nhất so với vết cắt thật.
