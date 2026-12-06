# 04 — Đặc tả Khung Ống Roll Cage, Luật Máy Uốn & Tạo Ngàm Đơn Giản (`Tube, Frame & Simple Notch`)

Module này kế thừa và nâng cấp toàn diện thế mạnh sẵn có của dự án (`TubeBuilder`, `TubeIntersection`, `RollCageProject`), kết hợp chặt chẽ với không gian `STL Reference` (Module 02) và các chi tiết `Bracket / Gusset` (Module 03) để phục vụ thiết kế khung ống thực chiến.

---

## 1. Phân tách rõ 2 Ngữ nghĩa Thanh Khung (`Member Semantics`)

Để tránh nhầm lẫn nghiêm trọng khi xuất dữ liệu ra xưởng (không sinh nhầm bảng uốn cho cây giằng thẳng cắt vát, cũng không cắt vụn cây ống uốn liền thành nhiều khúc hàn), mỗi phần tử ống trong khung thuộc một trong hai chế độ rõ ràng:

1. **`BentTube` (Ống uốn CNC liên tục trên 1 cây phôi):**
   - Định nghĩa bởi chuỗi **Điểm giao đường tâm (`PI / Hardpoints`)** nối tiếp nhau bằng các đoạn thẳng (`Line`) và cung uốn tiếp tuyến (`Arc`) có bán kính đường tâm **`CLR` (Center Line Radius)** lấy từ khuôn uốn.
   - Cho phép cắt ngàm ở hai đầu mút, khoét lỗ/rãnh cắm bản mã (`Tab Slots`) dọc thân ống, và xuất ra bảng lệnh uốn **`YBC / LRA`** + phôi ống thẳng cho máy cắt Laser ống.
2. **`CutWeldMember` (Thanh thẳng cắt hàn — ống tròn, ống hộp vuông/chữ nhật):**
   - Định nghĩa bởi đoạn thẳng nối 2 nút (`Start Node → End Node`), quy cách tiết diện và kiểu xử lý hai đầu (`End Treatments`: cắt thẳng, cắt vát góc `Miter`, cắt ngàm miệng cá `Cope`).
   - Chỉ xuất ra chiều dài cắt phôi trong `Cut List / BOM` và file `STEP` cắt laser ống, không sinh chương trình uốn.

---

## 2. Đi tuyến 3D trên nền Scan & Ràng buộc DFM Máy uốn (`Routing & Bender Rules`)

1. **Đi tuyến đường tâm linh hoạt (`3D Centerline Routing`):**
   - Chấm bắt trực tiếp vào các `Reference Point` đã trích từ STL, trung điểm, điểm offset cách bề mặt STL một khoảng cố định (ví dụ: *"đi dọc trần xe nhưng luôn cách mặt trong trần STL `35 mm`"*), hoặc nhập tọa độ tương đối $(\Delta X, \Delta Y, \Delta Z)$ theo trục xe.
   - Hỗ trợ nhân bản đối xứng ống (`Symmetric / Mirror Tube`) qua `Vehicle Symmetry Plane` — sửa đường tâm bên trái tự động cập nhật ống đối xứng bên phải.
2. **Thư viện Khuôn uốn Hiệu chuẩn (`Calibrated Die & Material Library`):**
   - Lưu danh sách bộ khuôn thực tế của xưởng/máy uốn, mỗi bộ gồm:
     - Đường kính ngoài ống `OD` × Độ dày thành `Wall` × Vật liệu (`CT3 / SS400 / SUS304 / DOM 1020 / Chromoly 4130`).
     - Bán kính khuôn danh định & bán kính đạt thực tế (`Achieved CLR`).
     - **Chiều dài kẹp thẳng tối thiểu (`Min Clamp Length`)** giữa hai khúc uốn liên tiếp và chiều dài đầu mút tối thiểu trước/sau khúc uốn (`Min Start/End Grip`).
     - Hệ số hồi góc đàn hồi (`Springback`) và độ giãn dài vùng uốn (`Bend Elongation / K-factor`) — đồng bộ hai chiều với Controller máy uốn.
3. **Kiểm lỗi Gia công & Hàn Thời gian thực (`Live Fabrication & Clearance Guards`):**
   - **Cảnh báo kẹp khuôn:** Nếu đoạn thẳng giữa 2 góc uốn `< Min Clamp Length` (hoặc ngàm cắt hai đầu ăn lấn vào vùng má kẹp), đoạn đó lập tức tô đỏ kèm thông báo cụ thể (ví dụ: *"Đoạn thẳng còn 62 mm < chiều dài má kẹp tối thiểu 95 mm của khuôn Ø42.4 CLR 130"*).
   - **Cảnh báo va chạm & không gian mỏ hàn (`Tube Envelope & TIG Torch Clearance`):** Kiểm tra khoảng cách từ **mặt ngoài thực tế của vỏ ống** (bao gồm cả vùng uốn cong) tới `rawGeometry` của STL:
     - `< 0 mm`: Báo đỏ **Va chạm xuyên vào bề mặt xe (`Interference`)**.
     - `0 mm .. Ngưỡng mỏ hàn (ví dụ 20 mm)`: Báo vàng **Hẹp không gian luồn mỏ hàn 360° (`Tight Welding Clearance`)**.

---

## 3. Tính năng Tạo Ngàm 2 Ống Cắt Nhau Siêu Đơn Giản (`Simple Tube Coping / Notching`)

Mục tiêu UX là biến thao tác cắt miệng cá (`fishmouth cope`) và cắt vát (`miter`) phức tạp của CAD truyền thống thành **thao tác 1–2 cú click chuột trực quan nhất thị trường**:

### 3.1. Chế độ 1 — Công cụ `2-Click Quick Notch` (Thao tác tay tức thì)
1. Người dùng chọn công cụ **`Notch / Tạo Ngàm`**.
2. **Click lần 1 vào `Ống bị cắt (Branch)`** → **Click lần 2 vào `Ống làm chuẩn (Header)`** → **Hoàn tất tạo ngàm ngay lập tức!**
   - **Tự động cắt bỏ phần đuôi thừa (`Auto-Discard Overhang`):** Khi ống nhánh phóng dài đâm xuyên qua ống chính một đoạn ngắn (`overhang <= 3 × Header OD`), phần mềm tự động nhận biết đầu nào là thân ống cần giữ, đầu nào là mẩu dư thừa để loại bỏ luôn — không bắt người dùng click chọn giữ/xóa thủ công.
   - *(Trường hợp đặc biệt: nếu ống nhánh chạy xuyên suốt rất dài qua cả hai phía ống chính, phần mềm hỏi nhanh: `Cắt đứt tại ống chính` hay `Chỉ khoét ngàm yên ngựa Saddle Notch không cắt đứt`).*
3. **Nhãn điều khiển nổi ngay tại nút giao (`On-Scene Joint Badge`):**
   - Ngay tại mối nối trên màn hình 3D hiện một cụm nút nhỏ cho phép chỉnh nhanh không cần mở hộp thoại lớn:
     - **`Flip` (`⇄`):** Đảo ngược vai trò cho ống kia bị cắt ôm vào ống này.
     - **`Mode` (`Cope` / `Miter` / `Butt`):** Chuyển sang cắt vát chia đôi góc (`Miter`) khi hai ống cùng cỡ gặp nhau ở góc khung.
     - **`Weld Gap` (`mm`):** Nhập khe hở hàn (ví dụ `0.8 mm`) — tự động lùi mặt cắt để mối hàn ngấu sâu.
     - **`Cluster Add (+)`:** Tại ngã ba / ngã tư có 3–4 ống chụm vào cùng một nút (ví dụ trụ A + thanh nóc + thanh chéo cửa), chỉ cần click thêm ống thứ 3 làm chuẩn là đầu ống chéo tự động cắt ngàm kép (`Compound / Double Cope`) ôm khít cả 2 ống cùng lúc!

### 3.2. Chế độ 2 — Công cụ `1-Click Auto-Notch All` (Tự động toàn bộ khung)
- Khi đã đi tuyến xong toàn bộ dàn khung Roll Cage, bấm một nút **`Auto-Notch All`**:
  1. Tự động dò tất cả các cặp/cụm ống giao nhau trong khung.
  2. Áp dụng **Luật phân vai thông minh (`Smart Hierarchy Rule`)**:
     - Ưu tiên 1: Ống chạy xuyên qua nút giao làm `Header`, ống có điểm đầu/cuối kết thúc gần nút giao làm `Branch`.
     - Ưu tiên 2 (nếu cả 2 cùng kết thúc tại góc): Ống có `OD` lớn hơn làm `Header`; nếu bằng `OD` thì đề xuất `Cope` theo thứ tự khung chính (`Main Hoop` > `Side Hoop` > `Braces`) hoặc `Miter`.
  3. Hiển thị bảng preview danh sách toàn bộ mối nối (tô sáng trên 3D khi rê chuột qua); người dùng có thể bấm `Flip` tại bất kỳ nút nào muốn đổi ý rồi nhấn **`Apply All`**.

### 3.3. Bù độ dày thành ống chuẩn cho Cắt Laser (`Laser-Ready Inner/Outer Wall Compensation`)

> [!CAUTION]
> **Khác biệt sống còn giữa Boolean CAD thường và Cắt Laser Ống thực tế:**
> Trên máy cắt laser ống phổ biến (đầu cắt 2D/4 trục chiếu tia laser vuông góc hướng vào tâm ống, không nghiêng đầu vát mép `3D bevel`), mạch cắt xuyên qua thành ống dày $t$ tạo thành mặt cắt vuông góc với vỏ ống. Nếu chỉ lấy đường giao của **mặt ngoài ống nhánh (`OD`)** với mặt ngoài ống chính, thì khi lắp thật ngoài xưởng, **mép trong (`ID`) của thành ống nhánh sẽ đụng vào ống chính sớm hơn**, đẩy cây ống lùi ra và tạo khe hở toác ở mặt ngoài!

Do đó, bộ tạo ngàm của **TubeCAD** hỗ trợ 2 chế độ hình học rõ ràng:
1. **`Laser Normal-Cut Mode` (Mặc định cho Laser ống không vát bevel):** Tính đồng thời đường giao tại mặt ngoài ($r_{\text{out}}$) và đường giao tại mặt trong ($r_{\text{in}} = r_{\text{out}} - t$) của ống nhánh với mặt ngoài ống chính; lấy **đường bao rút ngắn sâu hơn (`Max Setback Envelope`)** cộng với `Weld Gap` để đảm bảo mép trong chạm khít vào ống chính mà không bao giờ bị kích cấn!
2. **`3D True-Bevel Mode` (Cho máy laser 5 trục vát mép hoặc hiển thị lắp khít lý tưởng):** Cắt Boolean B-Rep chuẩn giữa khối ống nhánh rỗng và mặt trụ ngoài của ống chính.

---

## 4. Liên kết Tham số Hai chiều `Bracket / Gusset ↔ Tube`

- Cho phép tạo mặt phẳng `Plane` đi qua **2 đường tâm ống giao nhau** chỉ bằng việc click chọn 2 cây ống → bấm `New Sketch` để vẽ ngay bản mã góc (**`Corner Gusset`**) nằm chính giữa kẽ 2 ống, tự động cắt biên ôm theo bán kính ngoài `OD` của cả 2 ống (cộng góc khoét né mối hàn `Mouse Hole` ở đỉnh giao).
- Hỗ trợ tạo mộng định vị **`Tab & Slot`** từ chân tai gá `Bracket` xuyên vào thành `Tube`: lỗ `Slot` này tự động trở thành một biên dạng cắt trên thân `Tube` để truyền sang bước trải phẳng cắt Laser ống!
- Khi thay đổi vị trí đường tâm hoặc đổi đường kính `OD` của ống trong `Feature Tree`, cả ngàm `Notch`, lỗ `Slot` lẫn các `Bracket / Gusset` tham chiếu tới ống đó đều tự động tính toán cập nhật lại (`Parametric Rebuild`).
