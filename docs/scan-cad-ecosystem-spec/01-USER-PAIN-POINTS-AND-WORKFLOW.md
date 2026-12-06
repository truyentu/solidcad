# 01 — Phân tích Pain Points Thực Chiến & Workflow Mục Tiêu

Tài liệu này tổng hợp những bất cập thực tế nhất mà kỹ sư thiết kế cơ khí, xưởng làm Roll Cage / Khung sườn (Chassis) và cộng đồng kỹ thuật ngược (`r/3DScanning`, `r/Fusion360`, `r/SolidWorks`, `r/projectcar`, các diễn đàn gia công ống CNC) đang gặp phải hàng ngày — làm căn cứ trực tiếp cho mọi quyết định tính năng của **TubeCAD**.

---

## 1. Chân dung người dùng & Bài toán thực tế

- **Đầu vào thực tế:** Một file lưới quét 3D (`.STL`, `.PLY`, `.OBJ` hoặc đám mây điểm) chụp từ khoang nội thất ô tô, hốc động cơ, gầm xe off-road, khung sườn máy hoặc một cụm ống mẫu cũ (thường nặng từ `2 triệu` đến `20 triệu` tam giác).
- **Công việc cần làm:** Thiết kế các chi tiết **lắp thêm lên bề mặt/không gian của mẫu scan đó**, bao gồm:
  1. Chân đế bắt sàn / mặt bích (`Footplates / Mounting Pads`), tai gá thiết bị / giảm xóc (`Brackets / Tabs`), bản mã tăng cứng góc ống (`Gussets`).
  2. Hệ khung ống chịu lực (`Roll Cage`, `Subframe`, `Bumper`, `Rock Sliders`, khung máy) có uốn cong CNC và cắt ngàm giao nhau.
- **Đầu ra mong muốn:** Lắp lên xe thật **vừa ngay từ lần cắt đầu tiên ("First-Try Fit")**, không cấn mỏ hàn/cờ-lê, không lệch góc xoay ngàm giữa khâu cắt Laser và khâu Uốn ống CNC.

---

## 2. Mười hai Pain Points thực chiến & Giải pháp trực diện của TubeCAD

### Nhóm A — Bất cập khi thao tác với dữ liệu Scan STL trong CAD

| # | Pain Point thực tế từ người dùng (Reddit / Xưởng) | Hậu quả trong phần mềm CAD phổ thông | Giải pháp & Function tương ứng trong TubeCAD |
|---|---|---|---|
| **P01** | **"Bức tường 500,000 tam giác" (`Mesh Bloat & Lag`)** | Đưa file scan khoang xe 5–15 triệu tam giác vào SolidWorks / Fusion 360 gây treo đơ; giảm lưới (decimate) mạnh bằng phần mềm ngoài thì làm tù mất gờ lắp ghép và mép lỗ ốc. | **Kiến trúc Kép `Raw vs. Display LOD`:** Hiển thị mượt 60 FPS bằng lưới giảm tải trên VTK, nhưng mọi phép cắt lát, đo đạc và Fit hình học luôn truy vấn ngầm trên **lưới Raw gốc 100% độ phân giải** + có **`Workzone Crop Box`** ẩn tạm vùng ngoài. |
| **P02** | **Sai đơn vị & Trôi tỷ lệ máy quét (`Unitless STL & Scale Drift`)** | STL không lưu đơn vị (nhầm `mm`/`inch`/`m`); quét dọc thân xe dài `2.5m` bằng máy cầm tay dễ bị trôi kích thước `2–4 mm` ở hai đầu làm trật lỗ bắt ốc. | **Hộp thoại Import hiện ngay `Bounding Box` thực tế** + Công cụ **`2-Point Caliper/Tape Calibration`** đối chiếu khoảng cách trên scan với thước kẹp/thước kéo ngoài đời để cảnh báo hoặc bù tỷ lệ. |
| **P03** | **Lưới STL phía trước che mù màn hình khi vào Sketch (`Foreground Occlusion`)** | Khi chọn mặt phẳng nằm sâu trong xe và xoay vuông góc (`Normal to Plane`) để vẽ Sketch, vách tôn/trần xe phía trước che kín tầm nhìn; bật `X-Ray` thì rối mắt vì xuyên luôn vách sau. | **`Auto-Clip Foreground in Sketch`:** Vào chế độ Sketch tự động cắt ẩn toàn bộ phần STL nằm giữa Camera và mặt phẳng Sketch (kèm thanh kéo lát mỏng `Depth Slice ±Δ mm`). Thoát Sketch tự khôi phục. |
| **P04** | **Cọ chọn điểm "ăn xuyên" sang mặt lưng tôn mỏng (`Backface Bleed-Through`)** | Khi quét chọn mặt bích tôn mỏng hoặc khung hộp, điểm chọn ăn xuyên sang mặt sau làm lệnh `Fit Plane` tính trung bình cả 2 lớp → mặt phẳng bị nghiêng sai. | **`Camera-Facing Selection Guard`:** Mọi công cụ `Pick / Brush / Magic Wand` mặc định loại bỏ tam giác khuất và tam giác có pháp tuyến quay lưng khỏi hướng nhìn camera. |
| **P05** | **Máy scan không quét được lòng lỗ ren tối (`Dark Hole / Thread Blindness`)** | Lỗ ốc trên STL luôn bị méo hoặc bít kín. Dân làm nghề phải **vặn hờ con bu-lông nhô ra** hoặc **đặt viên bi thép lên miệng lỗ** rồi mới quét, nhưng CAD thường không có nút bắt nhanh kiểu này. | **`1-Click Stud/Bolt & Sphere Extractor`:** Click vào thân bu-lông nhô ra (hoặc bi cầu định vị) trên STL → tự fit trục trụ / tâm cầu, tìm giao điểm với mặt bích và thả sẵn `Hole Center + Axis`. |
| **P06** | **Vết cắt mặt phẳng ra 5,000 đoạn vụn răng cưa (`0 Closed Profiles & Snap Lag`)** | Lệnh *Mesh Section* sinh ra hàng vạn đoạn gấp khúc vụn vỡ không `Extrude` được; rê chuột vẽ đè lên thì con trỏ hít loạn vào đỉnh tam giác thô gây khựng máy và lệch mặt phẳng. | **`Smart Fit-Segment on Slice` + Khóa `Snap`:** Mặc định tắt bắt điểm vào lưới thô khi vẽ Sketch; click lên vết cắt răng cưa để tự nắn thành đoạn `Line` hoặc cung `Arc/Circle` chuẩn kèm báo độ lệch. |

### Nhóm B — Bất cập khi dựng Chi tiết, Khung ống & Đưa ra Máy gia công

| # | Pain Point thực tế từ người dùng (Reddit / Xưởng) | Hậu quả ngoài xưởng chế tạo | Giải pháp & Function tương ứng trong TubeCAD |
|---|---|---|---|
| **P07** | **Xe thật bị vẹo không cân vs. Bản vẽ đối xứng (`As-Built Warpage vs. Symmetry`)** | Sườn xe thực tế thường lệch trái-phải `2–5 mm`. Bắt điểm mù quáng theo STL thì khung ống bị méo xấu; vẽ đối xứng cứng nhắc thì mang ra xe một bên hụt chân đế hoặc lệch lỗ ốc. | **Thiết kế khung chính theo `Center Symmetry Plane`**, nhưng hỗ trợ **đo so sánh độ lệch 2 bên STL**, tạo nhanh lỗ hạt đậu **`Slot`** trên chân đế và phóng chân ống chạm mặt sàn thực từng bên. |
| **P08** | **Khít `0.00 mm` trên CAD = Ra đời cấn sơn, keo gầm, mối hàn cũ (`Zero-Clearance Trap`)** | Bản mã cắt đúng bằng rãnh hoặc sát khít biên dạng STL không thể nhét lọt ngoài thực tế; góc vuông bản mã cấn con lươn mối hàn tại ngã ba ống. | **`Extrude/Trim Up-To-STL with Offset Gap` (`0.5–1.5 mm`)**, tự cộng dung sai khe lắp trong **`Tab & Slot`**, và nút tạo góc khoét né mối hàn **`Corner Relief ("Mouse Hole")`**. |
| **P09** | **Cấn cờ-lê, không xỏ lọt bu-lông & không đút vừa mỏ hàn TIG (`Tool Access Blindness`)** | Hàn xong mới phát hiện ống chéo chắn ngang đầu lỗ không xỏ được bu-lông dài, không đút lọt đầu khẩu tuýp, hoặc khe ống sát trần xe `< 10 mm` không luồn được mỏ hàn TIG 360°. | **`Virtual Tool & Fastener Keep-Out Zones`:** Bật bóng mờ hình trụ hành trình rút ốc/đầu tuýp trên lỗ `Hole` và cảnh báo màu vùng ống vi phạm khoảng hở mỏ hàn (`Weld Torch Clearance`) với STL. |
| **P10** | **Vẽ ống đẹp trên CAD nhưng máy uốn không kẹp được (`Clamp & CLR Violation`)** | CAD phổ thông cho vẽ 2 góc uốn quá sát nhau hoặc ngàm cắt lấn vào má kẹp máy uốn → phế liệu cả cây ống thép đắt tiền. | **Thư viện Khuôn uốn thực tế (`Calibrated CLR & Min Clamp Length`):** Báo lỗi thời gian thực ngay khi vẽ đường tâm ống nếu đoạn thẳng giữa 2 khúc uốn ngắn hơn má kẹp máy. |
| **P11** | **Cắt ngàm phức tạp & Hở bụng trong khi cắt Laser ống (`Coping Friction & ID Interference`)** | Hộp thoại `Trim/Extend` truyền thống bắt click quá nhiều bước; cắt Boolean mặt ngoài thông thường làm mép trong (`ID`) của thành ống dày đụng ống chính trước gây hở khe ngoài. | **Công cụ `2-Click Notch` & `Auto-Notch All`** siêu gọn + thuật toán **bù biên dạng bao thành trong/ngoài (`ID/OD Wall Envelope`)** chuẩn cho tia laser chiếu hướng tâm. |
| **P12** | **Trật góc xoay ngàm ("Out-of-Clock") & Khó định vị hàn tay ngoài xe** | Chuyển file rời giữa máy cắt laser ống và máy uốn làm trôi góc gốc `Theta = 0` khiến hai đầu ngàm xoay trật hướng; cầm tay chấm hàn tai gá dễ lệch góc. | **Gói lệnh khép kín `.tcjob` đồng bộ cứng gốc Chuck (`s=0, Theta=0`)** + **Khắc dấu vị trí hàn bằng Laser (`Laser Etch Marks`)** trên thân ống + Xuất mẫu thử **`1:1 PDF / 3D-Printed Jig`**. |

---

## 3. Luồng thao tác chuẩn từ đầu đến cuối (Target End-to-End Workflow)

> [!TIP]
> Mục tiêu thiết kế UX là một kỹ sư hoặc thợ chế tạo có thể học và thao tác trôi chảy luồng 6 bước dưới đây chỉ với **một thanh quy trình tuyến tính từ trái sang phải** trên đỉnh màn hình (`1. Scan Prep` → `2. Reference` → `3. Sketch` → `4. Solid/Bracket` → `5. Tube/Frame` → `6. Check & Export`).

1. **Bước 1 — Nạp & Căn chuẩn Scan (`Scan Prep`):**
   - Mở file `.STL` / Point Cloud → xác nhận đơn vị qua kích thước bao → (tùy chọn) kiểm tra 2 điểm bằng thước kẹp → kéo `Workzone Crop Box` quanh khu vực làm việc → chọn sàn xe + 2 điểm đối xứng để khóa hệ trục xe & `Center Symmetry Plane`.
2. **Bước 2 — Trích xuất Hình học Tham chiếu (`STL Reference`):**
   - Dùng `Pick Point`, `Stud/Hole Extractor` hoặc `Magic Wand / Brush` trên bề mặt STL để tạo các **`Point`**, **`Line / Axis`**, và **`Plane`** cần thiết.
3. **Bước 3 — Vẽ Gá đỡ / Chi tiết cơ khí (`2D Sketch & 3D CAD`):**
   - Chọn `Plane` → vào `Sketch` (tự động cắt ẩn STL chắn trước mặt + hiện đường cắt lát `Live Slice`) → vẽ/fit biên dạng phẳng, lỗ `Hole / Slot`, góc khoét `Mouse Hole`, gán kích thước `SolveSpace` → kéo mũi tên 3D `Extrude / Cut / Fillet / Mirror` kiểu Shapr3D để hoàn thiện `Bracket`.
4. **Bước 4 — Đi tuyến Khung ống & Cắt ngàm (`Tube Routing & Coping`):**
   - Chấm nối chuỗi các `Point` / hardpoints trong không gian 3D → chọn quy cách ống (`OD × Wall`) & khuôn uốn (`CLR`) → kiểm tra không báo đỏ `Min Clamp Length`.
   - Bấm **`2-Click Notch`** (hoặc **`Auto-Notch All`**) để cắt ngàm miệng cá tự động giữa các ống giao nhau; gắn thêm bản mã `Gusset` hoặc chốt mộng `Tab & Slot` giữa `Bracket` và `Tube`.
5. **Bước 5 — Kiểm chứng Lắp ghép & Công cụ (`Validation`):**
   - Bật kiểm tra khoảng hở vỏ ống/bản mã với `Raw STL`, vùng luồn mỏ hàn TIG và vùng rút bu-lông/đầu khẩu tuýp; chỉnh lại kích thước trên `Feature Tree` nếu vướng.
6. **Bước 6 — Xuất Gia công & Đẩy xuống Máy (`Manufacturing & Controller Output`):**
   - Xuất `Full STEP Assembly` để lưu/duyệt tổng thể, xuất `Production Pack` (`DXF` bản mã theo độ dày tôn + `STEP` từng chi tiết), và xuất gói **`Machine Job (.tcjob)`** (đã chạy qua module trải ống thẳng + gắn vạch khắc laser + bảng `YBC`) truyền thẳng sang **Controller Máy Cắt Laser + Uốn Ống**.
