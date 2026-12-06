# 06 — Kiến Trúc Giao Diện (UI Architecture) & Bản Đồ 48 Functions

Tài liệu này khóa chuẩn bố cục và ngôn ngữ thị giác (Visual Design System) của **TubeCAD**:
- **Theme màu sắc & Hệ thống Iconography chuẩn `Autodesk Fusion 360`:**
  - **Bảng màu giao diện:** Hỗ trợ song song tông sáng mặc định **`Photo Booth Light Gray`** (Titlebar than `#2D2D2D`, Ribbon xám sáng `#F5F5F5`, Browser nổi bán trong suốt, nền 3D Studio sáng rõ) và tông tối **`Dark Sky`** (`#2F3338` / `#191E26`).
  - **Mã màu ngữ nghĩa Icon theo chuẩn Autodesk HIG:**
    - *Nhóm `Solid / Bracket / Tube`:* Khối thép xám kết hợp mặt tác động **Xanh lam Fusion (`#0696D7` / `#38ABDF`)** và vùng cắt **Đỏ cam (`#EC4A41`)**.
    - *Nhóm `Construct / Inspect` (Mặt phẳng chuẩn, Trục, Thước đo):* **Vàng hổ phách ấm (`#F59E0B` / `#E08E0B`)**.
    - *Nhóm `Mesh / Scan` (Lưới STL & Mặt cắt):* **Tím Lavender đa giác (`#9B6EF3`)** & đường cắt lát **Đỏ gạch (`#E0533C`)**.
    - *Nhóm `Sketch`:* Nét lam mảnh kèm huy hiệu **Xanh lá (`#38AB49`)** cho `Create Sketch` và nút tròn `Finish Sketch`.
- **Kết hợp thao tác chuyên ngành:** Bổ sung menu nổi cạnh đối tượng kiểu **Shapr3D** và màn hình chia đôi Trải ống Laser / Bảng uốn YBC kiểu **BLM ArTube**.

---

## 1. Quy Tắc Bất Biến: Khung Cửa Sổ 5 Vùng (`5-Zone Unified Shell`)

Để loại bỏ triệt để tình trạng phân mảnh thành 4 bảng Dock rời rạc của phiên bản cũ, toàn bộ 48 functions của phần mềm bắt buộc vận hành bên trong **5 vùng giao diện cố định**:

1. **Vùng 1 — `Top Header & Workflow Ribbon`:**
   - **Góc trái (`Workspace Switcher`):** Chuyển đổi tách biệt giữa **`DESIGN (3D CAD trên nền Scan)`** và **`FABRICATE / CAM (Trải ống Laser + Chuỗi uốn YBC + Xếp cây 6m)`**.
   - **Giữa (`5 Linear Workflow Tabs`):** Dẫn dắt người dùng theo đúng trình tự thời gian từ trái sang phải:
     `1. Scan & Chuẩn bị` ➔ `2. Dựng chuẩn (STL)` ➔ `3. 3D Part / Bracket` ➔ `4. Khung ống & Ngàm` ➔ `5. Kiểm tra & Xuất`
     *(Tự động xuất hiện Tab ngữ cảnh **`[✏️ SKETCH 2D]`** kèm nút xanh **`✓ Hoàn tất Sketch`** khi người dùng vào chế độ phác thảo).*
2. **Vùng 2 — `Left Unified Scene Browser` (1 Cây Đối Tượng Duy Nhất):**
   - Quản lý tập trung toàn bộ vật thể trong không gian: `Scans`, `Reference Datums`, `Sketches`, `Brackets & Gussets`, và `Roll Cage Tubes` (bật/tắt hiển thị `👁`, khóa `🔒`, đổi màu) cùng ô tóm tắt trạng thái kiểm lỗi sản xuất (`DFM Live Status`) ở chân cột.
3. **Vùng 3 — `Center 3D Viewport + Floating HUD + On-Canvas Mini-Bar` (Chiếm ~85% diện tích):**
   - **Thanh nổi sát mép trên (`Viewport HUD`):** Giữ các công cụ bật/tắt xuyên suốt mọi lúc mà không cần chuyển Tab: `Độ mờ STL %`, `Crop Box`, `Live Slice`, `Ẩn STL chắn trước mặt khi Sketch`, và `Bộ lọc Snap`.
   - **Menu ngữ cảnh nổi ngay tại đối tượng chọn (`Shapr3D Adaptive Badge`):** Chọn `Plane` hiện ngay `[Sketch Here | Slice STL]`; chọn `Bracket` hiện mũi tên kéo chiều dày; chọn `Nút giao ống` hiện ngay `[⇄ Flip | Cope/Miter | Weld Gap]`.
4. **Vùng 4 — `Right Floating Command Card` (Thẻ Thông Số Động — Tự Ẩn Khi Rảnh):**
   - Thay thế hoàn toàn 2 cột Dock cố định bên phải trước đây. Chỉ xuất hiện ở góc trên phải vùng 3D khi một lệnh đang chạy (`QStackedWidget`), hiển thị đúng thông số của lệnh đó kèm nút `✓ Xác nhận (Enter)` và `✕ Hủy (Esc)`.
5. **Vùng 5 — `Bottom Parametric Timeline + Guided Prompt Bar`:**
   - **Dải lịch sử ngang (`Timeline`):** Xếp tuần tự các bước đã thực hiện (`Align → Stud Extract → Fit Plane → Sketch → Extrude → Hole → Tube → Notch → Tab&Slot`) để click mở sửa lại bất kỳ bước nào mà không làm dài cây bên trái.
   - **Thanh nhắc thao tác (`Prompt Bar`):** Luôn chỉ dẫn ngắn gọn bước tiếp theo người dùng cần click vào đâu.

---

## 2. Khuôn Mẫu Chuẩn 4 Nhịp Cho Mọi Function (`Unified Command Lifecycle`)

Mỗi tính năng trong 48 functions khi lập trình C++/Qt6 đều kế thừa chung một giao thức `ICadCommand`:
1. **`Activate`:** Mở thẻ `Floating Command Card` tương ứng + cập nhật câu nhắc dưới `Prompt Bar` + đặt bộ lọc chọn chuột trên `VTKViewerWidget`.
2. **`Pick & Live Preview`:** Hiển thị khối/mặt/ngàm cắt dạng preview thời gian thực ngay trên vùng 3D khi người dùng chọn đối tượng hoặc kéo mũi tên Gizmo.
3. **`Validate`:** Kiểm tra điều kiện hình học & gia công (như `Min Clamp Length`, `ID/OD Laser Envelope`, `OCCT BRepCheck`); cảnh báo màu đỏ/vàng ngay trên preview nếu vi phạm mà không bao giờ làm sập ứng dụng.
4. **`Commit / Cancel`:** Ghi nhận Transaction vào `Undo/Redo Stack` + thêm/cập nhật node trên `Timeline` khi bấm `Enter`, hoặc dọn sạch toàn bộ actor tạm khi bấm `Esc`.

---

## 3. Bản Đồ Ánh Xạ Toàn Bộ 48 Functions Vào Khung UI

| Vùng / Tab UI | Danh sách Functions thuộc vùng |
|---|---|
| **HUD Nổi Giữa Đỉnh 3D** *(Dùng mọi lúc)* | `(08)` Độ mờ & Khóa chọn STL • `(04)` Bật/Tắt `Workzone Crop Box` • `(18)` Bật/Tắt `Live Section Slice` • Tự động ẩn STL chắn mắt khi Sketch • Khóa `Snap` chuẩn • `(46a)` Thước đo nhanh `Measure` |
| **Tab 1: Scan & Chuẩn bị** | `(01)` Import Scan + Preview kích thước bao • `(02)` Import STEP Phụ tùng • `(03)` Hiệu chuẩn thước kẹp 2 điểm • `(04)` Kéo chỉnh `Crop Box` • `(05)` Căn trục xe `3-2-1` • `(06)` Mặt đối xứng `Symmetry Plane` • `(07)` Ẩn nhiễu rời `Clean Islands` |
| **Tab 2: Dựng chuẩn (STL)** | Chọn vùng (`Point` / `3-Pt Rim` / `Paint Brush` / `Magic Wand` lọc mặt trước) • `(09)` Point trên mặt • `(10)` Tâm vành lỗ • `(11)` **1-Click Stud/Bolt Extractor** • `(12)` **Sphere Target** • `(13)` Line 2 điểm / Giao mặt • `(14)` Fit Trục Ống `Cylinder` • `(15)` Fit Plane kèm báo `RMS` • `(16)` Construct Plane • `(17)` Offset / Angle / Mid-Plane |
| **Chế độ con: Sketch 2D** | `(19)` Line + `Construction [X]` • `(20)` Corner / Center Rect • `(21)` Circle & Arc • `(22)` Lỗ hạt đậu `Slot` & Polygon • `(23)` **Smart Fit từ vết cắt STL** • `(24)` Project 3D & Intersection Curve • `(25)` Trim & Extend • `(26)` Offset 2D • `(27)` Fillet 2D & **Góc khuyết né mối hàn `Mouse Hole`** • `(28)` Mirror & Pattern 2D • `(29)` Ràng buộc `SolveSpace` • `(30)` `Smart Dimension` & Tô màu miền kín |
| **Tab 3: 3D Part / Bracket** | `(31)` **Extrude / Cut hợp nhất** (có `Symmetric` & **`Up-to-STL + Offset Gap`**) • `(32)` Revolve • `(33)` Sweep & Loft cơ bản • `(34)` **Hole Wizard + Vùng cấm đầu khẩu tuýp** • `(35)` Fillet & Chamfer cạnh 3D • `(36)` Offset Face (`Push-Pull`) & Shell • `(37)` Boolean Combine & **Split Body (Kẹp 2 nửa)** • `(38)` Mirror & Pattern 3D • `(39)` Move / Rotate / Align • `(40)` **Corner Gusset & Mộng `Tab-and-Slot`** |
| **Tab 4: Khung ống & Ngàm** | `(41)` **Route BentTube** (kiểm `CLR` & báo đỏ `Min Clamp Length`) • `(42)` Thanh thẳng `CutWeldMember` • `(43)` **Tạo ngàm `2-Click Quick Notch`** (nút nổi `Flip / Cope / Miter / Gap` + bù thành `ID/OD` cho Laser) • `(44)` **Auto-Notch All** toàn khung • `(45)` Mirror Tube & **Tạo cục cữ hàn in 3D (`Welding Jig`)** |
| **Tab 5: Kiểm tra & Workspace FABRICATE / CAM** | `(46b)` Bản đồ va chạm STL & **Kiểm chỗ luồn mỏ hàn TIG** • `(47)` Quản lý thư viện khuôn `CLR` & đồng bộ `.tccalib` từ máy uốn • Màn hình chia đôi xem `Ống 3D + Bảng YBC` song song với `Phôi thẳng trải Laser + Xếp cây 6m` • `(48)` Xuất `Full STEP Assembly`, `Production Pack (STEP + DXF theo độ dày tôn)` và gói lệnh **`.tcjob`** sang Controller |
