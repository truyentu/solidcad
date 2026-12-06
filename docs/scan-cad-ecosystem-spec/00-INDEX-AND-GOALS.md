# TubeCAD Ecosystem — Master Goals & Product Specification Index

- **Ngày lập:** 2026-11-24
- **Phiên bản:** `1.0 — Master Vision & Functional Baseline`
- **Trạng thái:** Tiền đề thiết kế tổng thể (Product & Architecture Baseline) làm cơ sở phát triển chi tiết từng module/function.
- **Liên kết trạng thái triển khai hiện hành:** [UPGRADE_STATUS.md](../upgrades/mini-cad/UPGRADE_STATUS.md) | [PROJECT_STATUS.md](../PROJECT_STATUS.md)

---

## 1. Tầm nhìn cốt lõi: Hệ sinh thái Thiết kế – Gia công Khép kín (Closed-Loop Ecosystem)

**TubeCAD** được định vị là nền tảng **Scan-Referenced Fabrication CAD** kết nối xuyên suốt từ dữ liệu quét 3D ngoài thực địa đến thẳng bộ điều khiển máy gia công ống tích hợp (**Laser Cutting + CNC Tube Bending Controller**).

Thay vì ép người dùng phải mua, học và chuyển đổi dữ liệu qua 3–4 phần mềm rời rạc dễ đứt gãy hệ trục (*Scanner App → QuickSurface/Geomagic → SolidWorks/Fusion 360 → Bend-Tech → CAM Laser/Bender*), hệ sinh thái giải quyết trọn vẹn trong một luồng dữ liệu duy nhất:

```mermaid
flowchart TD
    A["1. Dữ liệu thực tế: STL Mesh / Point Cloud"] --> B["2. Trích xuất chuẩn STL kiểu Xtract3D + Mesh2Surface"]
    B --> C["Chuỗi chuẩn phân cấp: Point -> Line/Axis -> Plane + Live Slice"]
    C --> D["3A. Thiết kế Part / Bracket kiểu Shapr3D + SolidWorks"]
    C --> E["3B. Đi tuyến Roll Cage / Frame & Cắt ngàm 2-Click / Auto-Notch"]
    D <-->|"Tab & Slot / Liên kết tham số"| E
    D --> F["4A. Xuất Open CAD: Full STEP Assembly / Từng Part STEP + DXF + Jig"]
    E --> G["4B. Cổng tích hợp Module Trải Ống Cong Có Ngàm -> Ống Thẳng"]
    G --> F
    G --> H["5. Gói lệnh One-Pass Job (.tcjob) đồng bộ gốc Chuck (s=0, Theta=0)"]
    H --> I["6. Controller Máy Cắt Laser + Uốn Ống CNC tích hợp"]
    I -.->|"Phản hồi Springback / Elongation thực tế"| E
```

> [!IMPORTANT]
> **Quyết định kiến trúc về Module Trải Ống (`Bent-Notched Tube -> Straight Tube`):**
> Phần thuật toán chuyển đổi ống cong có ngàm sang ống thẳng sẽ được **tích hợp từ project chuyên biệt riêng** sang hệ thống này ở giai đoạn ghép nối CAM, thông qua một interface chuẩn hóa sạch sẽ — không tốn nguồn lực viết lại hay duy trì trùng lặp nhánh prototype cũ trong repo hiện tại.

---

## 2. Ba trụ cột triết lý sản phẩm

1. **Trích xuất tham chiếu trên STL cực nhanh & chống nhiễu (Học từ *Xtract3D* + *Mesh2Surface*):**
   - Không biến toàn bộ lưới STL hàng triệu tam giác của khoang xe thành khối đặc B-Rep nặng nề.
   - Giữ STL làm **không gian tham chiếu bất biến**; cung cấp công cụ chấm điểm và quét vùng thông minh (`Magic Wand / Paint Brush`) để dựng nhanh hệ chuẩn **`Point → Line/Axis → Plane`** cùng lát cắt trực tiếp **`Live Section Slice`**.
2. **Môi trường 2D Sketch & 3D Modeling tinh gọn, hiện đại (Học từ *Shapr3D* + *SolidWorks*):**
   - Ngay khi có `Plane`, người dùng bước vào môi trường 3D CAD cơ khí đầy đủ (quy tắc 80/20).
   - Kết hợp **Adaptive UI của Shapr3D** (chọn mặt/miền kín/cạnh là hiện ngay mũi tên kéo và menu đúng ngữ cảnh, không ngập trong hàng trăm icon) với **Cây lịch sử tham số (`Feature Tree` + `SolveSpace`) của SolidWorks** để nháy đúp sửa kích thước và tự động cập nhật toàn bộ liên kết.
3. **Thiết kế Khung ống hiểu máy gia công & Xuất dữ liệu Đồng bộ Gốc Kẹp (Học từ *Bend-Tech* + *BLM Group ArTube*):**
   - Hiểu giới hạn vật lý của máy uốn (khuôn `CLR`, chiều dài kẹp tối thiểu `Min Clamp Length`), mỏ hàn TIG và khoảng lọt cờ-lê.
   - Cắt ngàm giao nhau giữa 2 ống bằng thao tác **`2-Click` hoặc `Auto-Notch`** có bù chiều dày thành ống chuẩn cho tia cắt laser.
   - Xuất linh hoạt cả **Full Assembly**, **Từng file rời theo công đoạn**, lẫn **Gói Job nội bộ** khóa cứng gốc mâm cặp (`s = 0, Theta = 0`) xuống thẳng Controller Máy Cắt Laser + Uốn Ống để xử lý trong một lần gá kẹp.

---

## 3. Cấu trúc bộ tài liệu đặc tả trong thư mục này

Mỗi file dưới đây đặc tả sâu một mảng chức năng độc lập, dùng làm tài liệu gốc để bóc tách thành các lát triển khai kỹ thuật (implementation slices):

| STT | Tài liệu | Nội dung trọng tâm |
|---|---|---|
| **01** | [01-USER-PAIN-POINTS-AND-WORKFLOW.md](01-USER-PAIN-POINTS-AND-WORKFLOW.md) | Tổng hợp phản hồi thực chiến từ người dùng (`Reddit r/3DScanning, r/Fusion360, r/SolidWorks, r/projectcar`, các xưởng độ chế Roll Cage/Chassis), bảng ánh xạ *Pain Point → Tính năng giải quyết* và kịch bản sử dụng End-to-End. |
| **02** | [02-STL-REFERENCE-AND-DATUM-SPEC.md](02-STL-REFERENCE-AND-DATUM-SPEC.md) | Đặc tả quản lý lưới STL lớn (`Raw` vs `Display LOD`), kiểm chuẩn kích thước bằng thước kẹp, hộp cô lập vùng làm việc (`Crop Box`), chọn vùng chống xuyên vách tôn, trích xuất bu-lông/bi cầu, dựng `Point → Line → Plane` và cắt lát `Live Slice` tự ẩn vật cản trước camera. |
| **03** | [03-CORE-2D-3D-CAD-SPEC.md](03-CORE-2D-3D-CAD-SPEC.md) | Đặc tả bộ công cụ 2D Sketch (`SolveSpace`) và 3D Solid Modeling (`OpenCascade`) chuẩn *Shapr3D UX + SolidWorks Parametric*: các lệnh vẽ/sửa 2D, chiếu hình học 3D xuống Sketch, `Extrude/Cut` (kể cả cắt cách mặt STL một khe hở hàn), `Revolve`, `Hole`, `Fillet/Chamfer`, `Split Body`, `Pattern/Mirror`, `Tab & Slot`, `Corner Relief`. |
| **04** | [04-TUBE-FRAME-AND-SIMPLE-NOTCH-SPEC.md](04-TUBE-FRAME-AND-SIMPLE-NOTCH-SPEC.md) | Đặc tả thiết kế Roll Cage / Khung ống: phân biệt `BentTube` vs `CutWeldMember`, thư viện khuôn `CLR` & kiểm lỗi `Min Clamp Length`, UX tạo ngàm **`2-Click Notch` & `Auto-Notch All`**, bù độ dày thành ống trong/ngoài (`ID/OD Envelope`) cho cắt Laser và kiểm tra va chạm/vùng mỏ hàn. |
| **05** | [05-EXPORT-ASSEMBLY-AND-CONTROLLER-INTEGRATION.md](05-EXPORT-ASSEMBLY-AND-CONTROLLER-INTEGRATION.md) | Đặc tả xuất `Full STEP Assembly`, `Production Pack` (từng file STEP/DXF/PDF/Jig/BOM), hợp đồng ghép nối **Module Trải Ống ngoài**, cấu trúc gói **One-Pass Machine Job (`.tcjob`)** kèm khắc dấu Laser (`Laser Etching`) cho Controller Máy Laser + Uốn, và lộ trình phát triển phân giai đoạn. |
| **06** | [06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md](06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md) | Đặc tả **Khung Giao diện 5 Vùng (`5-Zone Unified Shell`)** kết hợp tinh hoa *Fusion 360 + QUICKSURFACE + Shapr3D + BLM ArTube*, giao thức lệnh 4 nhịp và bản đồ ánh xạ toàn bộ **48 Functions** lên từng vị trí UI. |
| **07** | [07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md](07-SYSTEM-ARCHITECTURE-AND-GUARDRAILS.md) | Đặc tả **Kiến trúc 4 Tầng Một Chiều**, khuôn mẫu **Gói tính năng dọc (`Feature + PropertySchema + InteractiveTool + CommandRegistry`)**, cổng `ITubeUnfoldAdapter`, lộ trình dọn dẹp `Strangler Fig` và **Bộ 3 Skill + CTest khóa nợ kỹ thuật tự động**. |
| **08** | [08-MASTER-ROADMAP.md](08-MASTER-ROADMAP.md) | **Master Roadmap 6 Giai Đoạn (`Phase 0 → Phase 5`):** Sơ đồ phụ thuộc đường găng, ánh xạ kín `48/48` functions và 100 Checklist IDs cũ, mục tiêu hạ trần nợ kỹ thuật `Strangler Fig` và tiêu chí nghiệm thu thực tế cuối mỗi Phase. |
| **09** | [09-INTERACTION-AND-STATE-MACHINE-SPEC.md](09-INTERACTION-AND-STATE-MACHINE-SPEC.md) | **Đặc tả Tương tác & Máy Trạng Thái:** Kiểm chứng khớp 1-1 giữa UI 5 Vùng Fusion 360 với Workflow, `SelectionArbitrator` 5 tầng ưu tiên, cơ chế `PropertySchema → FloatingCommandCard`, `On-Canvas Mini-Bar` và luồng từng bước cho 8 cụm lệnh chủ lực. |
| **10** | [10-GEOMETRY-AND-MATH-ALGORITHMS-SPEC.md](10-GEOMETRY-AND-MATH-ALGORITHMS-SPEC.md) | **Đặc tả Thuật toán Toán/Hình học Cốt lõi:** BVH + QEM LOD, Camera-Facing Anti-Bleed, SVD+IRLS Plane, RANSAC+LM Cylinder/Stud/Sphere, Planar Half-Edge Sketch Loop, `Up-to-STL + Offset`, `2-Click/Auto-Notch` bù thành Laser `ID/OD`, `TIG Clearance` và bảng ngưỡng kiểm thử TDD. |
| **11** | [11-PHASE0-MILESTONES-AND-SLICE-PLANS.md](11-PHASE0-MILESTONES-AND-SLICE-PLANS.md) | **Bản đồ Milestones & Kế hoạch Vertical Slices (`Phase 0 M0-01..M0-06` chi tiết mức file/TDD + khung `23` Milestones `Phase 1..5`):** Điểm xuất phát trực tiếp để bước vào thực thi mã nguồn C++ theo chu trình `RED → GREEN → Guardrails`. |

---

## 4. Nền tảng công nghệ tái sử dụng từ codebase hiện tại

- **Ngôn ngữ & Giao diện:** `C++17`, `Qt 6.8.3` (`Widgets`, `OpenGLWidgets`), kiến trúc tương tác trên `VTK 9.3.1` (`QVTKOpenGLNativeWidget`).
- **Nhân hình học B-Rep & Xuất nhập CAD:** `OpenCASCADE (OCCT) 7.9.0` (`TKPrim`, `TKBool`, `TKFillet`, `TKOffset`, `TKDESTEP`, `TKDESTL`, `TKXCAF` cho cấu trúc màu/tên Assembly).
- **Toán học khớp hình & Giải ràng buộc Sketch:** `Eigen 3.4.0` (RANSAC / SVD best-fit planes, circles, cylinders, spheres) + `SolveSpace` (`libslvs` cho ràng buộc 2D/DOF).
- **Các cụm tính năng có sẵn làm bàn đạp:** Async `StlLoader`, `SnapPicker` RANSAC trụ, `Sketch` + `SolveSpace` wiring, core `Extrude / CutExtrude / Revolve / Fillet / Chamfer / Boolean` trong `libs/TubeCAD.Model`, và `TubeBuilder` + `TubeIntersection` + `RollCageProject` trong `src/core/occt/`.
