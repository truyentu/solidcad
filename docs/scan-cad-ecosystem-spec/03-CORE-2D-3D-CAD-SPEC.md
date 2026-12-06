# 03 — Đặc tả Module 2D Sketch & 3D Solid Modeling (`Shapr3D UX + SolidWorks Parametric`)

Khi người dùng đã có một `Plane` (từ gốc tọa độ, từ lưới STL ở Module 02, hoặc từ chính bề mặt phẳng của một khối 3D vừa dựng), phần mềm hoạt động như một **3D CAD cơ khí hiện đại**, kết hợp **giao diện ngữ cảnh cực gọn của Shapr3D** với **cây lịch sử tham số bền vững của SolidWorks**.

---

## 1. Triết lý Giao diện Tương tác (`Adaptive Parametric UI`)

1. **Thanh công cụ hiển thị rõ ràng, phân tách theo ngữ cảnh:**
   - Không giấu tính năng vào menu chữ sâu nhiều tầng. Trên thanh công cụ chính luôn có nhóm nút trực quan theo luồng: `Scan Reference` | `New Sketch` | `Extrude / Cut` | `Modify (Fillet, Chamfer, Hole, Shell, Split)` | `Pattern / Mirror` | `Tube / Notch` | `Measure` | `Export`.
2. **Thao tác trực tiếp trên không gian 3D (`On-Canvas Direct Manipulation` kiểu Shapr3D):**
   - **Click vào mặt phẳng (`Datum Plane` hoặc `Planar CAD Face`):** Hiện ngay nút nổi `Sketch Here` và `Offset Plane`.
   - **Click vào miền Sketch khép kín (`Shaded Closed Profile`):** Hiện ngay mũi tên kéo 3D (`Gizmo`) kèm ô nhập số trực tiếp cạnh chuột — kéo ra vùng trống tự nhận là **`Extrude (New/Add Body)`**, kéo đâm ngược vào khối có sẵn tự chuyển sang màu đỏ **`Cut Extrude (Subtract)`**!
   - **Click vào cạnh 3D (`Solid Edge`):** Hiện ngay mũi tên kéo trực tiếp cho **`Fillet` (bo tròn)** hoặc **`Chamfer` (vát mép)** kèm preview thời gian thực.
3. **Lưu vết Tham số Đầy đủ (`Parametric History Tree` kiểu SolidWorks):**
   - Dù tạo nhanh bằng kéo mũi tên trên màn hình, mọi bước đều sinh ra node chuẩn trong `Feature Tree` (bên trái) và thông số chi tiết ở `Properties` (bên phải). Nháy đúp vào Sketch hoặc Feature cũ bất kỳ để sửa kích thước → đồ thị phụ thuộc (`DependencyGraph`) tự động tính toán lại toàn bộ các khối phía sau.

---

## 2. Hệ quy chiếu Sketch 3D & Bộ Công cụ 2D Sketch (`SolveSpace`)

### 2.1. Khung tọa độ Sketch thống nhất (`Unified Sketch Frame`)
- Mỗi `Sketch` sở hữu một hệ trục chuẩn trực phải `Frame(Origin, U, V, N)` bất biến.
- Toàn bộ chuỗi biến đổi `Tọa độ chuột màn hình → Tọa độ 2D cục bộ (u, v) → Hiển thị VTK 3D → Dựng TopoDS_Wire/Face của OCCT → Lưu/Xuất file` đều đi qua đúng một cặp phép biến đổi `localToWorld(u, v)` và `worldToLocal(P)`, hoạt động đồng nhất trên mọi mặt phẳng nghiêng bất kỳ trong không gian 3D.

### 2.2. Danh mục Công cụ Vẽ & Biến đổi 2D

| Nhóm | Danh sách công cụ chi tiết | Ghi chú ứng dụng thực tế |
|---|---|---|
| **Hình học cơ bản (`Primitives`)** | • `Line` / chuỗi `Polyline` liên tục<br>• Chuyển đổi nét thật ↔ **`Construction Line` (nét đứt dựng hình)** (`Phím X`)<br>• `Corner Rectangle` (2 góc) & **`Center Rectangle` (từ tâm)**<br>• `Circle` (Tâm-Đường kính & 3 điểm), `Arc` (3 điểm, Tâm, Tiếp tuyến)<br>• **`Slot`** (rãnh thẳng tâm-tâm & rãnh cong)<br>• `Polygon` (lục giác/đa giác đều), `Spline` nội suy cơ bản | `Center Rectangle`, `Construction Line` và lỗ hạt đậu `Slot` là 3 công cụ dùng nhiều nhất khi vẽ mặt bích & tai gá đối xứng có dung sai lắp. |
| **Biến đổi & Tiện ích cơ khí (`Modify 2D`)** | • **`Trim`** (cắt đúng đoạn giữa 2 giao điểm gần nhất) & **`Extend`** (phóng chạm cạnh)<br>• **`Offset`** (tạo biên song song 1 phía / 2 phía, tùy chọn đóng nắp 2 đầu)<br>• `Sketch Fillet` & `Sketch Chamfer` tại đỉnh giao 2 nét<br>• **`Corner Relief ("Mouse Hole")`:** chấm vào góc trong của 2 đoạn thẳng để tạo rãnh khuyết tròn né mối hàn tự động<br>• `Mirror 2D` qua đường `Construction` & `Linear / Circular Sketch Pattern` | Góc khuyết `Corner Relief` giúp bản mã góc (`Gusset`) áp khít vào ngã ba ống đã hàn mà không cấn gờ mối hàn. |
| **Chiếu 3D xuống Sketch (`Project`)** | • **`Project / Convert Entities`:** chiếu cạnh/đỉnh/tâm lỗ của khối CAD 3D hoặc `Reference Point / Line` từ STL xuống mặt Sketch (giữ liên kết tham chiếu `associative` hoặc ngắt liên kết `break link`)<br>• **`Intersection Curve`:** sinh đường giao giữa mặt phẳng Sketch hiện tại với các khối Solid / Tube đang chọn | Giúp thiết kế tai gá mới ăn khớp chính xác với lỗ/mặt của chi tiết bên cạnh hoặc linh kiện `STEP` nhập ngoài. |
| **Ràng buộc & Kích thước (`SolveSpace`)** | • Ràng buộc: `Coincident`, **`Midpoint`**, `Horizontal`, `Vertical`, `Parallel`, `Perpendicular`, **`Tangent`**, **`Concentric`**, `Equal`, **`Symmetric`**, `Fix`<br>• **`Smart Dimension`:** tự nhận diện khoảng cách điểm-điểm, điểm-đường, chiều dài, góc giữa 2 đường, bán kính `R` / đường kính `Ø` | Hiển thị icon ràng buộc rõ ràng (ẩn/hiện được), báo màu trạng thái `Under-constrained` / `Fully-constrained (DOF=0)` / `Over-constrained` (không làm hỏng hình khi dư ràng buộc). |
| **Nhận diện Miền kín (`Closed Profiles`)** | • Tự động phân tích đồ thị phẳng (planar face arrangement) để **tô màu nền mờ các miền khép kín**.<br>• Cho phép click chọn 1 hoặc nhiều miền (tự động đục lỗ trong nếu miền ngoài chứa các vòng tròn lỗ con `nested inner loops`). | Loại bỏ hoàn toàn giới hạn cũ "chỉ lấy sketch kín đầu tiên"; một Sketch chính (`Master Sketch`) có thể dùng lại để đùn nhiều phần chiều dày khác nhau. |

---

## 3. Danh mục Công cụ Dựng & Chỉnh sửa Khối 3D (`3D Solid Modeling`)

> [!NOTE]
> Quy tắc quản lý Body (`Multi-Body & Part Ownership`): Mỗi thao tác tạo khối chỉ định rõ phạm vi mục tiêu (`Target Body Scope`). Khi thực hiện phép cắt/bo cạnh trên một Body, phiên bản trung gian trước đó được đánh dấu `consumed` (ẩn khỏi cảnh 3D và file xuất), đảm bảo không bao giờ bị chồng chéo khối cũ lên khối mới.

### 3.1. Nhóm Tạo khối từ Sketch (`Sketch-Based Features`)
1. **`Extrude` (Đùn khối & Cắt khối hợp nhất):**
   - *Chế độ Boolean:* `New Body` (tạo chi tiết mới độc lập) | `Add / Merge` (gộp vào Body chọn) | `Cut / Subtract` (đục khối chọn) | `Intersect`.
   - *Điều kiện kết thúc (`End Conditions` — thiết lập riêng được cho cả 2 chiều `Direction 1` & `Direction 2`):*
     - `Blind` (chiều sâu cố định `mm`).
     - `Symmetric / Mid-Plane` (đùn đối xứng đều 2 phía quanh mặt Sketch — rất chuẩn cho tai gá giữa tâm ống).
     - `Through All` (cắt xuyên toàn bộ).
     - `Up to Face / Up to Body` (đùn/cắt dừng chính xác trên mặt phẳng hoặc mặt trụ của một cây ống / chi tiết khác!).
     - **`Up to STL Mesh with Offset Gap` (`Δ mm`):** Đùn chân bản mã hướng tới bề mặt lưới `STL` nhưng tự động dừng cách bề mặt STL một khe hở đều `Δ` (ví dụ `1.0 mm` để né lớp sơn/keo gầm và chừa khe điền mối hàn).
2. **`Revolve` (Xoay tròn khối & Cắt rãnh xoay):**
   - Chọn miền kín + trục xoay (`Construction Line`, cạnh thẳng hoặc `Reference Axis`), góc quay `0°–360°` (1 phía hoặc đối xứng) → tạo nhanh bạc lót (`bushing`), ống ren (`weld bung`), mặt bích tròn.
3. **`Sweep` & `Loft` cơ bản:**
   - `Sweep`: Quét 1 miền Sketch dọc theo đường dẫn 2D/3D (dựng thanh giằng dẹt uốn cong, nẹp viền, ống hộp vuông/chữ nhật).
   - `Loft`: Nối khối qua 2 hoặc nhiều mặt cắt Sketch (dựng chân gá chuyển tiếp tiết diện).

### 3.2. Nhóm Cơ khí Chuyên dụng, Tinh chỉnh Cạnh & Biến đổi Trực tiếp (`Direct & Fabrication Features`)
1. **`Hole Wizard` + Vùng kiểm tra Lắp ốc (`Fastener & Wrench Clearance`):**
   - Chấm điểm đặt lỗ hệ Mét/Inch tiêu chuẩn (`M5, M6, M8, M10, M12, M14, M16...`): lỗ thông (`Clearance`), lỗ bậc chìm đầu lục giác (`Counterbore`), lỗ vát côn (`Countersink`).
   - Tùy chọn bật hiển thị **Vùng không gian hành trình rút bu-lông & đầu khẩu tuýp (`Virtual Wrench/Bolt Keep-Out Cylinder`)** để phát hiện ngay nếu bị ống hoặc vách STL che mất đường vặn ốc.
2. **`Fillet` (Bo tròn cạnh) & `Chamfer` (Vát mép):**
   - Hỗ trợ chọn từng cạnh 3D hoặc chuỗi cạnh tiếp tuyến (`Tangent Propagation`) trên VTK Viewer, có preview trực tiếp; nếu bán kính quá lớn gây lỗi hình học OCCT thì giữ nguyên khối hợp lệ trước đó và báo rõ cạnh vướng.
3. **`Offset Face / Push-Pull` (Kéo mặt trực tiếp):**
   - Chọn mặt phẳng/mặt trụ của khối Solid → đẩy ra hoặc lùi vào `±δ mm` (dùng cực nhiều để tinh chỉnh nhanh khe hở lắp ghép hoặc chiều dài tai gá mà không cần sửa Sketch gốc).
4. **`Split Body` & `Boolean Combine` (`Union / Subtract / Intersect`):**
   - `Split Body`: Dùng `Plane` chẻ 1 khối thành 2 chi tiết rời (ví dụ làm cùm kẹp ống 2 mảnh bắt ốc `2-Piece Clamp`).
   - `Boolean Subtract` với tùy chọn `Keep Tool Body` + **`Clearance Offset`**: Ví dụ lấy cây ống đục rãnh lõm ôm ống trên chân gá đỡ và tự nới rộng bán kính thêm `0.25 mm` để lắp trơn tru.
5. **`Shell` (Làm rỗng đều chiều dày)**, **`Mirror` (Đối xứng Feature / Body qua mặt phẳng — đặc biệt là `Vehicle Symmetry Plane`)**, **`Linear / Circular Pattern`** và **`Move / Rotate / Face-to-Face Align`**.
6. **Liên kết mộng định vị hàn `Tab & Slot Generator` (giữa `Bracket` ↔ `Bracket` hoặc `Bracket` ↔ `Tube`):**
   - Chọn cạnh tiếp giáp của bản mã và mặt tấm/ống nhận → tự sinh vấu lồi `Tab` trên bản mã và rãnh khoét `Slot` tương ứng trên tấm/ống kia, **tự động cộng khe hở lắp ghép (`Kerf / Coating Clearance`, mặc định `+0.15 mm` mỗi bên)** và góc bo thoát dao/tia laser (`Corner Relief`) để xỏ vào chấm hàn ngay không cần đồ gá!

---

## 4. Nhập Linh kiện Ngoài, Đo kiểm & Quản lý Lịch sử (`Workspace, STEP Import & Undo/Redo`)

- **Import `STEP` Phụ tùng tham chiếu (`External STEP Components`):** Cho phép nạp file `.step / .stp` của phụ tùng mua sẵn (ghế đua, cụm phanh, giảm xóc, pát bản lề, động cơ) vào cây `Components`, dịch chuyển/căn chỉnh vị trí và dùng mặt/lỗ của chúng để `Project` vào Sketch thiết kế gá đỡ.
- **Công cụ Đo kiểm Đa năng (`Unified Measure & Clearance`):** Đo điểm-điểm, tâm-tâm lỗ, góc giữa 2 mặt/trục, khoảng cách ngắn nhất giữa 2 Body hoặc giữa `Body ↔ Raw STL` (hiển thị vạch nối đỏ tại đúng vị trí hẹp nhất).
- **Transaction `Undo / Redo` Toàn cục:** Mọi thao tác từ tạo Datum, vẽ/sửa Sketch, tạo/sửa/xóa Feature đến dịch chuyển ống đều đi qua một `Command Stack` thống nhất (`Ctrl+Z` / `Ctrl+Y`), khôi phục nhất quán cả hình học 3D, cây lịch sử lẫn trạng thái phụ thuộc.
