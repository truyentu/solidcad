# 07 — Kiến Trúc Hệ Thống 4 Tầng & Kỷ Luật Chống Nợ Kỹ Thuật (Architecture & Guardrails)

- **Ngày lập:** 2026-11-24
- **Phiên bản:** `1.0 — Engineering Architecture & AI Governance Baseline`
- **Tham chiếu:** [00-INDEX-AND-GOALS.md](00-INDEX-AND-GOALS.md) | [06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md](06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md)
- **Mục đích:** Khóa ranh giới kiến trúc C++17 / Qt6 / VTK / OCCT / SolveSpace, mẫu gói tính năng cắm-và-chạy cho 48+ functions, chiến lược dọn dẹp an toàn (`Strangler Fig`), và hệ thống cổng chặn tự động (Architecture Fitness Gates) chống phát sinh nợ kỹ thuật trong suốt vòng đời dự án.

---

## 1. Thực Trạng Baseline Nợ Kỹ Thuật (Đo ngày 2026-11-24)

Số liệu đo trực tiếp trên toàn bộ mã nguồn first-party (`src/` và `libs/`, loại trừ thư viện ngoài `thirdparty/`):

1. **Tập trung quá mức vào God Class:**
   - Tổng cộng có **`38` file first-party** vượt ngưỡng sạch (`22` file `.cpp > 550` dòng và `16` file `.h > 220` dòng), đứng đầu là:
     - `src/app/MainWindow.cpp`: **`3,866` dòng** (ôm menu, trạng thái chuột VTK, Sketch, OCCT, RollCage, export).
     - `src/viewer/SegmentManager.cpp`: **`2,592` dòng**; `src/ui/RollCageDock.cpp`: **`2,122` dòng**; `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp`: **`1,815` dòng**.
2. **Ranh giới phân tầng đang trong trạng thái nửa vời (`Split-Brain`):**
   - `libs/TubeCAD.{Geometry,Solver,Parametric,Model}` (`58` file first-party) đã sạch **`0` vi phạm** `#include` `QtWidgets` hay `VTK` — đây là nền lõi tốt cần kế thừa.
   - `src/core/` có **`7` file** phụ thuộc trực tiếp vào `VTK` (`StlLoader.{h,cpp}`, `PclBridge.{h,cpp}`, `CenterlineExtractor.{h,cpp}`, `CenterlinePoint.h`), và **`0` file** phụ thuộc `QtWidgets`.
   - `CMakeLists.txt` đang biên dịch ~85 file `src/` trực tiếp vào `TubeCAD.exe` và biên dịch lặp lại ~35 file `src/core/` vào `tubecad_worker.exe`; đồng thời duy trì 3 cờ di cư dở dang (`TUBECAD_USE_NEW_MODEL=ON`, `NEW_GEOMETRY=OFF`, `NEW_VIEWER=OFF`) gây trùng class giữa `src/` và `libs/TubeCAD.{Viewer,UI,App}`.
3. **Nút giả (Dead Stubs):**
   - Một số lệnh CAD trên giao diện cũ (`CutExtrude`, `Revolve`, `Fillet`, `Chamfer`) có nút/slot nhưng chưa nối chức năng đầy đủ vào kernel.

---

## 2. Kiến Trúc 4 Tầng Một Chiều (Strict Acyclic Layering)

Học hỏi từ `fougue/mayo` (C++17 + Qt + OCCT), `dune3d/dune3d` (SolveSpace + OCCT) và nguyên lý *Physical Design* (John Lakos), mọi mã nguồn mới và phần di cư đều tuân thủ **4 tầng phụ thuộc một chiều**, được khóa vật lý bằng `target_link_libraries` trong CMake và kiểm tra tĩnh trong CTest:

```mermaid
flowchart TD
    L4["Tầng 4: App Shell & Self-Contained Feature Tools<br/>(Qt6 Widgets, Fusion 360 QSS/SVG, CommandRegistry, InteractiveTool, PropertyDialog)"]
    L3["Tầng 3: Viewport & Picking Engine<br/>(VTK ScenePresenter, Snap/Selection Arbitrator, AutoClipForeground, 3D Gizmos)"]
    L2["Tầng 2: Parametric CAD & Tube Kernel<br/>(OCCT B-Rep, SolveSpace, Feature DAG, TopoId, Notch Engine, ITubeUnfoldAdapter, STEP/DXF/tcjob)"]
    L1["Tầng 1: Foundation & Scan Math<br/>(C++17 STL, Eigen3, ImmutableRawMesh vs DisplayLodMesh, BVH/Kd-Tree, RANSAC/SVD, LiveSlicer)"]

    L4 --> L3
    L4 --> L2
    L3 --> L2
    L3 --> L1
    L2 --> L1
```

### Quy tắc bất biến cho từng tầng

| Tầng | Thư viện / Phạm vi đích | Cho phép phụ thuộc | **Cấm tuyệt đối** | Kiểm thử chính |
|---|---|---|---|---|
| **Tầng 1 — Foundation & Scan** | `libs/TubeCAD.Geometry`, `libs/TubeCAD.Scan` *(mới)* | C++17 STL, `Eigen3` | `QtWidgets`, `QtGui`, `VTK`, `OCCT UI` | Headless CTest `< 0.5s` (synthetic point cloud/STL) |
| **Tầng 2 — CAD & Tube Kernel** | `libs/TubeCAD.Solver`, `libs/TubeCAD.Parametric`, `libs/TubeCAD.Model`, `libs/TubeCAD.TubeCore` *(tách từ `src/core/`)* | Tầng 1, `OCCT` (không `TKIVtk`), `SolveSpace`, `Qt6::Core` *(riêng nhánh legacy `StepOnlyTubeUnfolder` trong `TubeCAD.LegacyCore` giữ `Qt6::Gui` vì `QPainterPath/QPolygonF`)* | **`QtWidgets`**, **`VTK`**, **`QtGui` (ở mọi lib Tầng 1/2 mới)** | Headless CTest kiểm hình học định lượng (`BRepCheck`, thể tích, khe hở) |
| **Tầng 3 — Viewport & Picking** | `libs/TubeCAD.Viewer` *(hợp nhất dần từ `src/viewer/`)* | Tầng 1–2, `VTK`, `Qt6::Core/Gui/OpenGLWidgets` | Công thức tính CAD/Boolean/RANSAC trực tiếp | Presenter / Transform / Picking unit tests |
| **Tầng 4 — App Shell & Tools** | `libs/TubeCAD.UI`, `libs/TubeCAD.App`, `src/app/` | Tầng 1–3, `Qt6::Widgets` | Viết toán hình học OCCT/Eigen trong `MainWindow` hoặc `QWidget` | Command state-machine tests + GUI smoke |

> [!IMPORTANT]
> **Lợi ích trực tiếp cho `tubecad_worker` và TDD:** Khi Tầng 1 + Tầng 2 hoàn toàn không dính `VTK` hay `QtWidgets`, cả `TubeCAD.exe`, `tubecad_worker.exe` và toàn bộ bộ test hình học đều link chung thư viện tĩnh thay vì biên dịch lặp hàng chục file `.cpp`.

---

## 3. Khuôn Mẫu Gói Tính Năng Dọc (`Vertical Feature Slice`)

Để mở rộng trọn bộ **48+ functions** (và các tính năng thứ 49, 60 về sau) mà không bao giờ làm phình `MainWindow`, mọi lệnh CAD/Scan/Tube mới phải tuân theo khuôn mẫu **4 thành phần tách biệt**:

1. **`IFeature` (Tầng 1 hoặc Tầng 2 — Thuần dữ liệu & toán học):**
   - Nhận `FeatureParams` (cấu trúc POD/JSON-serializable), thực thi tính toán (Eigen/SolveSpace/OCCT), trả về `FeatureResult` (hình học + chẩn đoán lỗi/cảnh báo tường minh, không bao giờ ném ngoại lệ chưa bắt ra UI).
   - Có hàm `serialize()` / `deserialize()` và định danh tham chiếu bền vững (`TopoRef`) để cây lịch sử (Timeline) tự dựng lại khi người dùng sửa tham số trước đó.
2. **`PropertySchema` (Khai báo tham số kiểu `Mayo` / Fusion Command Dialog):**
   - Thay vì tự thiết kế 48 class `QDialog` rời rạc, mỗi lệnh khai báo danh sách trường dữ liệu (`PickSlot`, `DoubleSpin`, `EnumToggle`, `Checkbox`) → bộ dựng chung `FloatingCommandCard` tự động render đúng giao diện Fusion 360, tự gắn phím `Enter` (Commit) / `Esc` (Cancel) và tự gọi lại `updatePreview()` khi thông số đổi.
3. **`IInteractiveTool` (Tầng 4 — Máy trạng thái 4 nhịp):**
   - Triển khai đúng chu trình từ [06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md](06-UI-ARCHITECTURE-AND-FUNCTION-MAP.md):
     `Activate` → `Pick & Live Preview` (đặt bộ lọc bắt điểm qua `SelectionArbitrator`) → `Validate` (hiển thị cảnh báo DFM màu đỏ/vàng ngay trên preview) → `Commit` (đóng gói trong 1 `QUndoCommand` transaction duy nhất) / `Cancel` (xóa sạch preview actor).
4. **`CommandRegistry` (Đăng ký 1 dòng — Không sửa `MainWindow.cpp`):**
   - Mỗi gói tính năng tự cung cấp `CommandDescriptor` (`id`, `label`, `ribbonTab`, `ribbonGroup`, `fusionIconPath`, `shortcut`, `toolFactory`).
   - `MainWindow` chỉ đọc `CommandRegistry` để dựng các nút trên 5 Workflow Tabs & Workspace Switcher.

---

## 4. Cổng Cắm Ngoài (`ITubeUnfoldAdapter`)

Theo `DEC-SC-018`, thuật toán chuyển đổi **ống cong có ngàm → ống thẳng cho cắt laser** sẽ được đưa từ project chuyên biệt riêng sang tích hợp sau. Để tránh phụ thuộc ngược hoặc phá vỡ cấu trúc CAM:

- Tầng 2 định nghĩa giao diện thuần C++ `ITubeUnfoldAdapter`:
  - **Input (`TubeUnfoldRequest`):** `TopoDS_Shape` ống 3D đã cắt ngàm, danh sách điểm/bán kính uốn (`Centerline + CLR`), kích thước `OD / WallThickness`, hệ số bù vật liệu (`K-factor / Elongation`), gốc kẹp `ChuckDatum (s=0, Theta=0)`, và tùy chọn bù laser `ID / OD`.
  - **Output (`TubeUnfoldResult`):** Trạng thái hợp lệ, mã lỗi tường minh nếu từ chối, hình học phôi thẳng (`TopoDS_Shape` / đường cắt 2D `(s, Theta)`), bảng uốn `YBC`, và báo cáo sai số.
- Mặc định hệ thống có thể cung cấp một `LegacyOrStubAdapter` tách biệt hoàn toàn với lõi thiết kế Frame/Notch; khi project trải ống ngoài sẵn sàng, chỉ cần đăng ký triển khai mới vào `AdapterRegistry` là toàn bộ luồng xuất `.tcjob` và màn hình `FABRICATE / CAM` hoạt động liền mạch.

---

## 5. Chiến Lược Dọn Dẹp An Toàn (`Strangler Fig` — Không Đập Bỏ Code Đang Chạy)

Không dừng dự án nhiều tuần để viết lại từ đầu. Mọi quá trình thu gọn `src/` và `libs/` diễn ra cuốn chiếu qua 3 bước nhỏ, giữ `100%` bộ CTest hiện có (`35+` bài) xanh liên tục sau từng lát cắt:

1. **Chặng A (Khóa nợ ngay lập tức — Hoàn thành ở Bước 1 này):**
   - Bật cổng `ArchitectureGuardrailsTest` trong CTest với file baseline snapshot. Từ thời điểm này: **nợ cũ không thể phình thêm 1 dòng**, mọi code mới 100% theo chuẩn 4 tầng và giới hạn kích thước.
2. **Chặng B (Đóng gói lõi dùng chung & Bóc vỏ `MainWindow` trong Phase 0/1):**
   - Gom các file `src/core/{tube,occt,datum,export,import}` (đã sạch `0` QtWidgets/VTK trừ `CenterlinePoint.h` dính 1 dòng `#include <vtkType.h>`) thành thư viện tĩnh `TubeCAD.LegacyCore` để cả `TubeCAD.exe`, `tubecad_worker.exe` và các test link chung (chấm dứt compile lặp).
   - Loại bỏ các bản sao không dùng tới trong `libs/TubeCAD.{UI,App}` cũ hoặc hợp nhất chúng thành khung Fusion 360 5-Zone chính thức; chuyển từng cụm slot trong `src/app/MainWindow.cpp` sang `CommandRegistry` và hạ dần trần `guardrails_baseline.json` sau mỗi lát cắt.
3. **Chặng C (Tách hẳn Scan Math khỏi VTK ở Phase 1):**
   - Khi triển khai `ImmutableRawMesh` vs `DisplayLodMesh`, tách thuật toán lưới/RANSAC ra khỏi `vtkPolyData` sang cấu trúc Eigen/RawMesh thuần ở Tầng 1, để `StlLoader` và `PclBridge` chỉ còn là bộ chuyển đổi mỏng ở ranh giới I/O–Viewport.

---

## 6. Bộ Kỷ Luật AI & Cổng Chặn Tự Động (`.agents/skills/` + CTest)

Dự án kết hợp **Hướng dẫn ngữ cảnh nhẹ (`Progressive Disclosure`)** và **Kiểm chứng cứng bằng máy (`CTest Gate`)**:

### A. 3 Workspace Skills nội bộ trong `.agents/skills/`
1. **`tubecad-architecture-guard`** (`.agents/skills/tubecad-architecture-guard/SKILL.md`): Khóa luật 4 tầng CMake, kích thước file, khuôn mẫu `Vertical Feature Slice` trong `examples/`, và script kiểm tra `check_guardrails.ps1`.
2. **`tubecad-feature-slice`** (`.agents/skills/tubecad-feature-slice/SKILL.md`): Khóa quy trình 6 bước phát triển từng tính năng (Spec → Slice Plan → Headless TDD `RED` → Vertical Implementation `GREEN` → Verify CTest + Guardrails → Honest Checkpoint).
3. **`tubecad-occt-vtk-handbook`** (`.agents/skills/tubecad-occt-vtk-handbook/SKILL.md`): Sổ tay chống bẫy đặc thù OCCT 7.9 / VTK 9.3 / SolveSpace / MSVC (Boolean safety, cutter extension, `BRepCheck`, `vtkSmartPointer`, ưu tiên bắt điểm).

### B. Các luật bị CTest `ArchitectureGuardrailsTest` đánh trượt tự động (FAIL)
1. **Trần kích thước file mới (`FILE_SIZE_VIOLATION`):**
   - File `.cpp` mới không được vượt quá **`550` dòng**.
   - File `.h` / `.hpp` mới không được vượt quá **`220` dòng**.
2. **Cơ chế bánh cóc cho file cũ (`BASELINE_RATCHET_VIOLATION`):**
   - 38 file đã vượt ngưỡng trước ngày 2026-11-24 được khóa tại `.agents/skills/tubecad-architecture-guard/scripts/guardrails_baseline.json`.
   - Mọi chỉnh sửa **chỉ được giữ nguyên hoặc giảm số dòng**; tăng thêm dù chỉ 1 dòng (đặc biệt ở `src/app/MainWindow.cpp`) sẽ làm CTest FAIL ngay lập tức. Khi refactor rút gọn được file cũ, cập nhật **giảm** giá trị trong baseline xuống mức mới.
3. **Ranh giới phân tầng (`LAYER_BOUNDARY_VIOLATION`):**
   - Mọi file trong `libs/TubeCAD.{Geometry,Solver,Parametric,Model,Scan,Kernel,TubeCore}` (ngoại trừ `thirdparty/`) **cấm tuyệt đối** `#include` bất kỳ header `QWidget*`, `QMainWindow`, `QDialog`, `QApplication`, hay `vtk*`.
   - Mọi file trong `src/core/` **cấm tuyệt đối** `QtWidgets`; chỉ 7 file legacy ghi trong baseline được phép giữ `#include <vtk*>` cho tới Chặng C, cấm phát sinh file mới vi phạm.
4. **Cấm nút giả trên lệnh mới (`DEAD_STUB_VIOLATION`):**
   - Bất kỳ file mới nào trong `libs/TubeCAD.App/tools/` hoặc `libs/TubeCAD.Model/src/Features/` có dấu hiệu stub rỗng (`"not implemented"`, `TODO_STUB`) bị cảnh báo/chặn trong kiểm tra tự động.
