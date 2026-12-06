# Nghiên cứu Đối sánh Sheet Metal Đa Phần mềm CAD/CAM (Vượt chuẩn SOLIDWORKS cho `TubeCAD`)

- **Ngày lập:** `2026-12-04`
- **Mục tiêu:** Trước khi chạy quy trình `inspire` từ tài liệu SOLIDWORKS Sheet Metal, rà soát các tính năng & workflow **vượt trội hơn SOLIDWORKS** ở các hệ CAD/CAM hàng đầu (**Onshape**, **Siemens Solid Edge**, **Autodesk Fusion 360 / Inventor**, **Ansys SpaceClaim**, **TruTops Boost / BySoft / Radbend**, **SendCutSend / Protocase Designer**) để chọn lọc các nâng cấp đắt giá cho module Sheet Metal của `TubeCAD` (Desktop + WASM + AI Co-Pilot).
- **Trạng thái:** `RESEARCH_ONLY` (chưa sửa code C++/Python/TS/CMake).

---

## 1. Bảng Đối chiếu 6 Điểm Yếu của SOLIDWORKS Sheet Metal & Giải pháp Hay Hơn từ CAD/CAM Khác

| # | Điểm yếu / Bất tiện cố hữu của SOLIDWORKS Sheet Metal | Phần mềm làm tốt hơn | Cơ chế vượt trội đã kiểm chứng | Cách tích hợp vào `TubeCAD` (`ADAPT / UPGRADE`) |
|---|---|---|---|---|
| **1** | **Mô hình tuần tự (Blind Modeling):** Vẽ 3D riêng, cuối cây mới bấm `Flatten`; nếu lỡ vẽ chồng cánh hoặc lỗi góc thoát chỉ phát hiện khi đã vẽ rất sâu -> lỗi đỏ cả cây feature. | **Onshape** (*Simultaneous Sheet Metal*) | **Tri-View đồng thời (3D Gấp ↔ 2D Trải phẳng ↔ Bend Table sống):** Tính trải phẳng song song sau mỗi thao tác; bấm chọn đường chấn ở bảng/2D thì sáng ngay mặt uốn 3D; sửa `R`, `K-Factor`, hoặc đổi `Bend ↔ Rip` trực tiếp trong bảng. | Thêm **`Live Flat Pattern Split / Drawer` + `Interactive Bend Table`** (đồng bộ highlight 2 chiều với Viewport 3D & cảnh báo tự giao trải phẳng ngay tức thì). |
| **2** | **Tham số vật liệu phân mảnh:** Tách rời Material, Gauge Table Excel ngoài, K-Factor/Bend Allowance và Auto-Relief -> dễ chỉnh lệch độ dày `T` với bán kính chấn `R` & cối V-die xưởng. | **Autodesk Fusion 360 & Inventor** (*Sheet Metal Rules*) | **1 Rule đóng gói trọn bộ chuẩn xưởng** (`Thickness`, `Inside Radius`, `K-Factor`, `Relief Shape/Ratio`, `V-Die`): đổi 1 Rule là toàn bộ chi tiết tự cập nhật đồng bộ, giảm sai sót chọn nhầm cối/tôn. | Xây **`Shop Sheet-Metal Rules`** có sẵn preset xưởng VN (`SS400 / Inox 304 / Al 5052` × `1.0..6.0 mm` × cối V chuẩn), vẫn cho override cục bộ từng đường chấn. |
| **3** | **Thiếu lệnh `Etch` khắc Laser gốc & yếu ở góc nghiêng đa mặt:** Muốn khắc vạch định vị hàn / chữ trên tôn phải lách bằng Split Line hoặc Cut nông 0.01 mm; `Close Corner` ở góc khác 90° hay báo lỗi `can't solve`. | **Siemens Solid Edge** (*Dedicated Sheet Metal + Synchronous*) | Có lệnh **`Etch` chuyên dụng** (khắc đường định vị hàn / đường chấn / mã part chạy thẳng ra layer `ETCH` trong DXF 1:1); **`Contour Flange`** vẽ 1 Sketch hở ra nhiều đoạn chấn; **`Bend Bulge Relief`** & **`Close Corner`** xử lý tốt cả góc nghiêng không vuông 90°; kéo mặt cánh trực tiếp không cần lục cây feature. | Thêm lệnh **`Etch / Weld Marking`** chạy thẳng vào layer `ETCH` của DXF 1:1; kết hợp kéo trực tiếp **`Instant3D`** có sẵn của `TubeCAD` cho chiều dài & góc cánh chấn; hỗ trợ `Close Corner` cho góc nghiêng bất kỳ. |
| **4** | **Khó dùng với file STEP trung tính nhập ngoài & mở hộp thoại nhiều bước khi kéo cánh:** Import `.step` từ khách hàng chạy `Insert Bends` hay gãy khi có sai số nhỏ; kéo 1 cánh mới phải qua PropertyManager dài. | **Ansys SpaceClaim** (*Direct Pull Flange & Geometry-First Unfold*) | **Kéo cạnh → Cánh (`Pull Edge → Flange`)** trực quan; thuật toán **`Unfold` theo hình học thuần** (phân tích đồ thị cặp mặt song song cách nhau `T` + cung trụ uốn nối giữa chúng) mở phẳng được cả file STEP trung tính không có cây lịch sử. | Nối tay nắm **`Pull Flange`** vào On-Canvas Mini-Bar khi chọn cạnh mép tấm tôn; xây nhân **`BendGraphUnfolder`** đọc được cả cây tham số nội bộ lẫn file `.step` tôn chấn nhập ngoài (`Recognize & Unfold STEP`). |
| **5** | **Mù lỗi máy chấn (Press-Brake DFM):** Cho phép vẽ lỗ sát đường chấn (bị méo ovan khi chấn), cánh ngắn hơn cối V-die (tụt mép), hoặc hộp sâu không có thứ tự chấn hợp lệ -> gửi xuống xưởng CAM mới bị trả về sửa. | **SendCutSend / Protocase Designer** (Instant DFM) & **TruTops Boost / BySoft / Radbend** (Press-Brake CAM) | Tự động bắt 4 lỗi chết người ngay lúc vẽ: (a) **Flat Pattern Self-Intersection**, (b) **Min Flange Length vs V-Die** ($L_{\min} \ge 4T + R$ / $0.7 V$), (c) **Hole-to-Bend Distance** ($d \ge 2.5T + R$ cho lỗ tròn, $4T + R$ cho rãnh dài), (d) **Bend Relief** ($\ge T + R$); kèm **kiểm thứ tự chấn & mô phỏng gấp `0% → 100%`** kiểm va chạm dao chấn cơ bản. | Gắn trọn 4 luật **Press-Brake DFM** vào **`Sidebar DFM Pill`** (đỏ/vàng trực tiếp trên 3D & 2D) **và `VerifierLoop`** của AI Co-Pilot; thêm thanh trượt **`Fold/Unfold 0%..100%`** + kiểm tra sơ bộ thứ tự chấn/va chạm dao trên (punch clearance). |
| **6** | **Không có ngữ cảnh Scan 3D & Khung ống hàn đa miền:** SOLIDWORKS tách rời mạnh mảng Scan lưới lớn, Weldments ống và Sheet Metal thành các workflow rời rạc. | **Lợi thế độc quyền của `TubeCAD`** | Kết hợp ngay các khối nền đã hoàn thiện ở Stage B-1..B-4 + AI Co-Pilot v2. | **`Base Flange` trên `Fit Plane / Live Section` STL**, **`Edge Flange Up-to-STL / Reference Plane`**, **`Tube-to-Sheet Tab & Slot`** (ngàm cánh tôn chấn thẳng vào ống tròn/`SHS/RHS`), kiểm **`STL Collision` + `Virtual Wrench` + `TIG`** trên pát chấn, xuất trọn trong **`Unified Shop Pack`** (`SheetMetal_FlatPatterns_1to1/*.dxf` + `Bend_Tables.csv`) và **`TubeScript` AI Co-Pilot**. |

---

## 2. Phân tầng Kiến nghị (Nền SOLIDWORKS + 6 Nâng cấp Đắt giá)

Để vừa giữ trọn bộ tính năng & thao tác quen thuộc của **SOLIDWORKS Sheet Metal**, vừa vượt trội rõ rệt ngoài xưởng mà **không phình quá đà**:

1. **Nền lõi SOLIDWORKS (100% quen thuộc với kỹ sư cơ khí):**
   - `Base Flange / Tab` (Sketch kín → tấm phẳng; Sketch hở → đa đoạn chấn kiểu `Contour Flange`), `Edge Flange` (đa cạnh + `Auto-Miter` + 3 chuẩn chiều dài + 4 vị trí chấn + Custom Profile/Offset), `Miter Flange`, `Sketched Bend`, `Hem`, `Jog`, `Closed Corner`, `Break Corner (Fillet/Chamfer)`, `Normal Cut` (lỗ cắt thẳng đứng qua bề mặt/vùng uốn), `Unfold / Fold`, `Flat Pattern`, `Convert to Sheet Metal`, và `Tab & Slot` (liên thông sẵn với Stage B-4).
   - *(Đề xuất tách vào Phase 2 nâng cao nếu cần sau: `Forming Tools / Louver`, `Lofted Bend` chuyển tiếp tròn–vuông, `Swept Flange` 3D phức tạp — hoặc đưa vào danh mục rõ để chốt cùng user khi chạy `/boost`.)*
2. **6 Nâng cấp vượt chuẩn SOLIDWORKS (giá trị cao, độ phức tạp kỹ thuật hoàn toàn nằm trong tầm kiểm soát của OCCT 7.9.0 + Qt6 + WASM):**
   1. **Unified Shop Sheet-Metal Rules** (kiểu Fusion/Inventor — 1 cú chọn đồng bộ `T / R / K-Factor / V-Die / Relief`).
   2. **Simultaneous Flat Pattern + Interactive Bend Table** (kiểu Onshape — xem đồng thời 3D ↔ 2D ↔ Bảng chấn, highlight 2 chiều, sửa nhanh `R/K/Bend↔Rip`, bắt tự giao tức thì).
   3. **Live Press-Brake DFM + Thanh trượt mô phỏng gấp `0%..100%`** (kiểu SendCutSend/Protocase/Radbend — bắt lỗi `Min Flange`, `Hole-to-Bend`, `Missing Relief`, `Flat Self-Intersection`, kiểm sơ bộ va chạm dao chấn & nối thẳng vào `VerifierLoop` AI Co-Pilot).
   4. **Native Laser `Etch` / Weld Marking + Xuất DXF 1:1 chuẩn máy cắt Laser** (kiểu Solid Edge — tự tách layer `CUT_OUTER`, `CUT_INNER`, `BEND_UP`, `BEND_DOWN`, `ETCH` + `Bend_Tables.csv` trong `Unified Shop Pack`).
   5. **Direct `Pull Edge → Flange` & `Instant3D` trên cánh chấn + `Recognize & Unfold STEP`** (kiểu Solid Edge Synchronous / SpaceClaim).
   6. **Scan-Referenced & Multi-Domain (`Up-to-STL Edge Flange`, `Tube-to-Sheet Tab & Slot`, `STL/Wrench/TIG DFM`, `TubeScript` AI Co-Pilot)**.

---

## 3. Nguồn tham khảo đã đối chiếu (`2026-12-04`)
- Onshape Simultaneous Sheet Metal & Sheet Metal Table/Flat View documentation & workflow benchmarks (`onshape.com`, `trimech.com`, `goengineer.com`).
- Siemens Solid Edge Sheet Metal & Synchronous Technology (Contour Flange, Bend Bulge Relief, Native Etch, Close Corner) comparisons (`siemens.com`, `prolim.com`, `solidworksclub.com`).
- Autodesk Fusion 360 / Inventor Sheet Metal Rules vs SOLIDWORKS Gauge/Bend Tables comparisons.
- Ansys SpaceClaim Direct Pull Flange & Geometry-Agnostic Unfold comparisons.
- Press-Brake Offline CAM & Instant Sheet Metal DFM rules: TRUMPF TruTops Boost, Bystronic BySoft, Hexagon Radan/Radbend, SendCutSend & Protocase Designer (`4T+R` min flange, `2.5T+R` hole-to-bend, `4T+R` slot-to-bend, `T+R` relief depth).
