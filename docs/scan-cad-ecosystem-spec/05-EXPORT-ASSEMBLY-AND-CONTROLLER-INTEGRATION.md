# 05 — Đặc tả Xuất Dữ Liệu, Cổng Ghép Module Trải Ống & Tích Hợp Controller Laser–Uốn

Tài liệu này định nghĩa đầu ra cuối cùng của hệ sinh thái: từ các định dạng chuẩn mở (`STEP Assembly`, `Per-Part STEP/DXF`, `BOM`, `Test-Fit Jig`) cho tới kiến trúc ghép nối **Module Trải Ống ngoài** và gói lệnh khép kín truyền thẳng xuống **Controller Máy Cắt Laser tích hợp Máy Uốn Ống CNC**.

---

## 1. Cổng tích hợp Module Trải Ống (`External Tube Unfold Module Contract`)

Theo định hướng đã chốt, thuật toán chuyển đổi **ống cong đã cắt ngàm/khoét lỗ sang phôi ống thẳng** sẽ được mang từ project chuyên biệt riêng sang tích hợp. Để quá trình ghép nối diễn ra gọn sạch (`Plug-and-Play`) mà không làm rối lõi CAD, **TubeCAD** định nghĩa rõ tầng giao tiếp `ITubeUnfoldAdapter`:

### 1.1. Dữ liệu đầu vào TubeCAD cung cấp cho Module Trải Ống (`UnfoldInputPayload`)
Đối với mỗi `BentTube` đã hoàn thiện trong khung:
1. **Hình học B-Rep 3D (`TopoDS_Shape` / chuẩn hóa `mm`):** Khối ống 3D đã bao gồm toàn bộ các vết cắt ngàm hai đầu (`End Copes / Miters`), các lỗ xuyên và rãnh cắm bản mã (`Tab Slots`) trên thân ống.
2. **Đường tâm tham số chính xác (`Centerline Definition`):** Danh sách có thứ tự các phân đoạn `Line` và `Arc` (tọa độ chính xác chưa làm tròn, `OD`, `Wall Thickness`, `CLR`, vật liệu).
3. **Quy ước Mốc Gá Kẹp & Góc Xoay Gốc (`Chuck & Seam Datum`):**
   - `chuckEnd`: Đầu nào của ống (`Start A` hay `End B`) được ngậm vào mâm cặp đẩy phôi (`s = 0`).
   - `thetaZeroReference`: Vector/mặt phẳng quy chiếu góc xoay `0°` (ví dụ khóa theo hướng đường hàn dọc ống hoặc mặt phẳng uốn đầu tiên `extrados/intrados`).
4. **Đường khắc dấu phụ trợ (`Marking / Etching Curves`):** Các vạch định vị nơi hàn `Bracket` hoặc chữ ký hiệu mã ống trên mặt ngoài 3D để module trải phẳng ánh xạ luôn sang tọa độ ống thẳng.
5. **Tham số vật liệu từ Controller (nếu có):** Hệ số giãn dài thực tế (`elongation` / trục trung hòa dịch chuyển `k-factor`) theo từng khuôn `CLR`.

### 1.2. Dữ liệu đầu ra nhận về từ Module Trải Ống (`UnfoldOutputResult`)
1. **Mô hình `STEP` ống thẳng (`straight_tube.step`):** Mặt trụ giải tích chuẩn (`CAM-safe`) chứa biên dạng cắt đứt 2 đầu và các lỗ khoét đã bù biến dạng uốn.
2. **Đường chạy dao Laser trên hệ trụ `(s, theta)` (`LaserCutPaths` & `LaserEtchPaths`):** Phân loại rõ đường cắt đứt xuyên thành (`ThroughCut`) và đường khắc mờ đánh dấu (`SurfaceEtch`), kèm thứ tự cắt tối ưu.
3. **Chiều dài phôi thẳng thực tế (`DevelopedCutLengthMm`), bảng lệnh uốn `YBC / LRA` đồng bộ gốc, và danh sách cảnh báo DFM** (ví dụ: lỗ khoét nằm đè trực tiếp lên vùng biến dạng uốn nặng).

---

## 2. Tầng Xuất 1 — Chuẩn Mở CAD, Gia công Tấm & Dưỡng Thử (`Open CAD & Shop Exports`)

Người dùng có thể bấm chuột phải xuất lẻ từng chi tiết trong `Feature Tree`, hoặc bấm **1 nút duy nhất `Export Production Package...`** để xuất đồng bộ toàn bộ dự án:

```text
Project_Export_YYYYMMDD/
├── 01_Full_Assembly/
│   └── RollCage_With_Brackets_Assy.step      # STEP AP214/AP242 có cấu trúc cây tên Part/Tube, màu sắc, đúng tọa độ 3D (không kèm lưới STL nặng)
├── 02_Tubes_3D_Final/
│   ├── TUBE_01_MainHoop.step                 # Từng ống cong 3D đã cắt ngàm
│   └── TUBE_02_APillar_L.step
├── 03_Tubes_Straight_Laser/
│   ├── TUBE_01_MainHoop_Straight.step        # Từng ống thẳng xuất từ Module Trải Ống
│   └── TUBE_02_APillar_L_Straight.step
├── 04_Brackets_And_Plates/
│   ├── Solid_STEP/
│   │   ├── BRK_01_FloorPad_FL.step           # Khối 3D cho chi tiết cần phay CNC / chấn gấp
│   │   └── GUS_01_CornerGusset.step
│   └── Laser_DXF_By_Thickness/               # Tự động nhận diện tấm phẳng & gom thư mục theo chiều dày tôn!
│       ├── Steel_3.0mm/
│       │   └── GUS_01_CornerGusset_x4.dxf    # Biên dạng phẳng 1:1 sạch (chỉ Line/Arc/Circle, không nét trùng, tách layer Cut vs Etch)
│       └── Steel_5.0mm/
│           └── BRK_01_FloorPad_FL_x1.dxf
├── 05_Fitment_And_Jigs/                      # Phục vụ ướm thử ngoài xe & gá hàn
│   ├── Templates_1to1_Print.pdf              # Bản in giấy A4/A3 tỷ lệ chuẩn 1:1 có ô thước kiểm 50x50mm
│   └── Welding_Jigs_3DPrint/*.stl            # Các cục dưỡng nhựa in 3D định vị góc hàn lên sườn xe
└── 06_Reports/
    ├── BOM_CutList.csv                       # Bảng tổng hợp vật tư, số lượng, chiều dài cắt, khối lượng
    └── Bend_Sheets_YBC_LRA.html              # Phiếu hướng dẫn uốn & lắp ráp trực quan cho thợ đứng máy
```

> [!TIP]
> **Kiểm chứng khép kín trước khi ghi đĩa (`Export Verification Gate`):** Mọi file `STEP` và `DXF` xuất ra đều được kiểm tra số lượng solid/loop kín, đơn vị (`mm`) và không lọt các khối trung gian đã bị cắt bỏ (`consumed intermediate shapes`) hay lưới `STL` tham chiếu.

---

## 3. Tầng Xuất 2 — Gói Lệnh Khép Kín cho Controller Máy Cắt Laser + Uốn Ống (`Unified Machine Job`)

Vì hệ sinh thái sở hữu luôn **Controller điều khiển máy uốn ống tích hợp đầu cắt Laser**, phần mềm xuất trực tiếp gói công việc chuẩn hóa **`.tcjob`** (ZIP/JSON container kèm hình học đường cắt) giải quyết trọn vẹn bài toán **"Xử lý 1 lần (`Single-Setup Processing`)"**:

```mermaid
sequenceDiagram
    participant CAD as TubeCAD (Scan + CAD + Frame)
    participant Unfold as Module Trải Ống (Integrated)
    participant Job as Gói Lệnh .tcjob (Bar Nested)
    participant Ctrl as Controller Máy Laser + Uốn Ống

    CAD->>Unfold: Gửi Tube 3D có ngàm + Centerline + Chuck Datum (s=0, Theta=0)
    Unfold-->>CAD: Trả Phôi thẳng bù giãn dài + Đường cắt/khắc (s, Theta) + Bảng YBC
    CAD->>Job: Gom nhóm ống cùng ODxWall (6m Bar Nesting) + Đóng gói .tcjob
    Job->>Ctrl: Nạp 1 lần qua LAN / USB vào Controller
    Ctrl->>Ctrl: Bước 1: Cắt Laser lỗ/rãnh, khắc mã & vạch hàn Bracket, cắt ngàm đầu trước
    Ctrl->>Ctrl: Bước 2: Đẩy phôi theo trục Y/B/C vào đầu uốn (giữ nguyên kẹp Chuck -> Sai số xoay = 0°)
    Ctrl->>Ctrl: Bước 3: Cắt đứt ngàm đuôi ống -> Hoàn thành chi tiết rời máy!
    Ctrl-->>CAD: Đồng bộ ngược dữ liệu hiệu chuẩn Springback / Elongation thực nghiệm
```

### Các thành phần cốt lõi bên trong `.tcjob`
1. **Metadata Phôi Nguyên (`Stock & Bar Nesting Plan`):**
   - Nhóm các chi tiết ống có cùng `Material + OD + Wall` xếp tối ưu trên cây ống thương phẩm dài `6000 mm` (trừ đoạn kẹp chết cuối cây `dead-zone grip` của mâm cặp và độ rộng mạch cắt laser `kerf`).
2. **Chương trình Gia công Hợp nhất cho từng Ống (`Unified Part Program`):**
   - **`datumContract`:** Khóa cứng gốc hành trình đẩy phôi `Y/s = 0` và gốc trục xoay mâm cặp `B/Theta = 0` giữa chu trình Laser và chu trình Uốn.
   - **`laserOperations`:** Danh sách đường chạy tia trên hệ tọa độ trụ `(s_mm, theta_deg, feed_override, power_mode)`:
     - `MODE_ETCH`: Khắc nông mã chi tiết, vạch tâm lắp `Bracket`, mũi tên hướng lắp lên xe.
     - `MODE_CUT_INNER`: Khoét các lỗ bắt ốc và rãnh mộng `Tab & Slot` dọc thân ống trước.
     - `MODE_CUT_END_START` / `MODE_CUT_END_FINAL`: Cắt biên dạng ngàm miệng cá hai đầu (tối ưu thời điểm cắt rời để ống vẫn cứng vững khi đi qua khuôn uốn).
   - **`bendOperations`:** Mảng lệnh tuần tự `[{ bendIndex, feedY_mm, rotateB_deg, bendAngleC_deg, dieClr_mm, springbackComp_deg }]`.
3. **Hồ sơ Hiệu chuẩn Ngược (`Machine Calibration Profile` — `.tccalib`):**
   - Tệp JSON nhẹ xuất từ Controller máy uốn sau khi kỹ thuật viên bấm test uốn thực tế mỗi mẻ ống mới (ghi lại góc hồi `springback` và độ rút/giãn thực tế cho từng góc `30° / 45° / 90° / 120°`), nạp ngược vào TubeCAD để mọi dự án tiếp theo đạt độ chính xác tuyệt đối ngay từ cây ống đầu tiên.

---

## 4. Lộ trình Phát triển Đề xuất (Từ Nền tảng Hiện tại đến Trọn vẹn Hệ sinh thái)

Để phát triển chắc chắn, kiểm thử được từng bước và luôn giữ phần mềm chạy ổn định trên VS Code, lộ trình được chia thành **5 giai đoạn (Phases)** nối tiếp trực tiếp từ trạng thái `G0` hiện tại:

| Giai đoạn | Mục tiêu bàn giao rõ ràng (Deliverable) | Các nhóm Function chính triển khai |
|---|---|---|
| **Phase 1 — Củng cố Lõi CAD Nền tảng (`Foundation G0`)** | Vẽ Sketch chuẩn trên mọi mặt phẳng nghiêng 3D; quản lý đa Body đúng; giao diện hiện rõ thanh công cụ CAD; lưu/mở & xuất STEP chi tiết đơn lẻ sạch. | • Đóng kiểm chứng GUI hiện tại.<br>• Hệ trục Sketch 3D tổng quát (`Origin, U, V, N`).<br>• Tách `Raw Scan` bất biến khỏi lưới `Display LOD`.<br>• Body ownership (`consumed` shapes), `Symmetric Extrude`, `Undo/Redo` thống nhất, đưa thanh công cụ CAD ra màn hình chính. |
| **Phase 2 — Bộ Công cụ STL Reference kiểu Xtract3D + Mesh2Surface (`Scan-to-Datum`)** | Nạp STL khoang xe lớn mượt 60 FPS → trích xuất `Point → Line → Plane` + cắt lát `Live Slice` để bắt đầu vẽ trên mọi vị trí của STL. | • Hộp thoại Import hiện `Bounding Box` + `2-Point Caliper Scale Check` + `Workzone Crop Box`.<br>• Chọn vùng `Point / Rim / Brush / Magic Wand` có lọc chống xuyên vách tôn.<br>• `1-Click Stud/Bolt & Sphere Extractor`, `Best-Fit Plane / Cylinder Axis`, `Symmetry Plane`.<br>• `Live Section Slice` + `Auto-Clip Foreground` khi vào Sketch + `Smart Fit-Segment`. |
| **Phase 3 — Hoàn thiện 2D/3D CAD Cơ khí kiểu Shapr3D (`Bracket & Hardware CAD`)** | Thiết kế trọn vẹn mọi loại chân đế, tai gá, bản mã, cùm kẹp trên mặt STL và xuất `STEP` / `DXF` phẳng 1:1. | • Tô màu chọn miền Sketch kín (`Closed Profiles`), `Slot`, `Offset`, `Trim/Extend` chuẩn, góc khuyết `Corner Relief ("Mouse Hole")`, `Project / Convert Entities`.<br>• Kéo mũi tên 3D `Extrude / Cut` (kể cả `Up-to-STL with Offset Gap`), `Revolve`, `Hole Wizard` (+ bóng mờ kiểm cờ-lê), `Fillet / Chamfer` chọn cạnh trực tiếp, `Split Body`, `Mirror / Pattern`, `Import External STEP`. |
| **Phase 4 — Roll Cage Thực Chiến, Ngàm `2-Click` & Liên kết Bản mã (`Frame + Bracket`)** | Dựng trọn bộ khung Roll Cage + Bracket/Gusset ăn khớp nhau, kiểm tra không cấn xe/mỏ hàn/má kẹp máy uốn. | • Phân tách `BentTube` vs `CutWeldMember`, thư viện khuôn `CLR` + báo đỏ `Min Clamp Length`.<br>• Công cụ tạo ngàm **`2-Click Quick Notch`** & **`Auto-Notch All`** có bù độ dày thành trong/ngoài (`ID/OD Envelope`) cho Laser.<br>• Tự tạo mộng **`Tab & Slot`** có bù dung sai giữa `Bracket ↔ Tube`, kiểm tra `TIG Torch Clearance`, xuất `1:1 PDF` & `3D-Printed Jig`. |
| **Phase 5 — Ghép Module Trải Ống & Xuất Gói Job Controller (`Closed-Loop CAM`)** | Hệ sinh thái khép kín từ Scan 3D → xuất Assembly/Production Pack và đẩy thẳng `.tcjob` sang Controller Máy Laser + Uốn Ống. | • Cắm **Module Trải Ống riêng** vào cổng `ITubeUnfoldAdapter`.<br>• Xuất `Full STEP Assembly (TKXCAF)` + `Production Pack` phân loại tự động.<br>• Đóng gói `.tcjob` đồng bộ gốc Chuck `(s=0, Theta=0)` + lớp khắc dấu `Laser Etching` + `6m Bar Nesting` + nhận ngược file hiệu chuẩn `.tccalib` từ Controller. |
