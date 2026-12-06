# Kiến trúc Workflow, Interaction Behavior, State Machine & Bản đồ Chức năng: Workspace `SURFACE / SUB-D & SCAN RETOPO` (TubeCAD)

- **Document ID:** `ARCH-SPEC-SF-01`
- **Version:** `v1.2-p5-verified`
- **Status:** `APPROVED · P5-SPIKE-GATE PASSED (Q1..Q6 LOCKED)` — Kiến trúc đã được User phê duyệt (`2026-12-05`), **Spike Headless `P5` (`[P5-SPIKE-GATE]`) đã PASS & xác minh trên SolidWorks**, 4 phát hiện thực nghiệm P5 đã tích hợp vào `INS-SF-04` và hồ sơ trực quan Inspire (`docs/upgrades/mini-cad/inspire-surface/`, `INS-SF-01..04`) sẵn sàng review trước khi freeze `B01`.
- **Date:** `2026-12-05`
- **Scope Boundary:** Tài liệu kiến trúc & hợp đồng hành vi (**Design-Only** — giữ nguyên kiến trúc sau Spike `P5`, chưa chỉnh sửa UI/Viewer/`MainWindow.cpp`).
- **Bộ 3 Tài liệu Đặc tả & Kiểm định Đồng hành (Khóa Đồng bộ 1:1):**
  - Đặc tả Master 25 Function Cards & Step-by-Step Operator Workflows: [`SPEC_SURFACE_SUBD_INSPIRE.md`](SPEC_SURFACE_SUBD_INSPIRE.md) (`SPEC-SF-INSPIRE-MASTER v1.1-p5-verified`).
  - Sổ cái Đối chiếu Hậu kiểm 6 Trục (`25/25` dòng): [`DISCREPANCY_LEDGER_SURFACE_SUBD.md`](../DISCREPANCY_LEDGER_SURFACE_SUBD.md).
  - Bộ Chuẩn Định lượng Vàng (`GB-SF-01..12`, `GB-SF-UI-01..02`, `GB-SF-NEG-01..06`): [`GOLDEN_SURFACE_SUBD_BENCHMARKS.md`](../GOLDEN_SURFACE_SUBD_BENCHMARKS.md).
  - Báo cáo Thực nghiệm Spike Headless `P5` (`[P5-SPIKE-GATE: PASSED]`): [`2026-12-05-surface-spike-p5-trim-split-report.md`](../reports/2026-12-05-surface-spike-p5-trim-split-report.md).
- **Traceability & Bằng chứng nguồn (100% đối chiếu trên repo sống):**
  - Nghiên cứu nỗi đau người dùng thực tế & Cross-Benchmark: [`research-surface-user-pain-points-and-cross-benchmark-2026-12-05.md`](../research-surface-user-pain-points-and-cross-benchmark-2026-12-05.md) (`PP-01..PP-10`, `UP-SF-01..08`).
  - Nghiên cứu Power Surfacing & yêu cầu Kernel: [`research-power-surfacing-workflow-and-kernel-reqs-2026-12-04.md`](../research-power-surfacing-workflow-and-kernel-reqs-2026-12-04.md) (`K-REQ-01..08`) & manual gốc [`PowerSurfacingHelp4.pdf`](../references/PowerSurfacingHelp4.pdf).
  - Báo cáo thực nghiệm Kernel POC `P1–P4` (đã kiểm chứng mở sạch trên SolidWorks / Parasolid): [`2026-12-04-surface-poc-p1-p4-report.md`](../reports/2026-12-04-surface-poc-p1-p4-report.md).
  - Kiến trúc tương tác & Shell v2.1 sống: [`09-INTERACTION-AND-STATE-MACHINE-SPEC.md`](../../../scan-cad-ecosystem-spec/09-INTERACTION-AND-STATE-MACHINE-SPEC.md), [`CommandManagerBarV2.cpp`](../../../../libs/TubeCAD.UI/src/Shell/CommandManagerBarV2.cpp), [`DualZoneSidebarPanel.h`](../../../../libs/TubeCAD.UI/include/TubeCAD/UI/Shell/DualZoneSidebarPanel.h), [`ModernHeaderBar.h`](../../../../libs/TubeCAD.UI/include/TubeCAD/UI/Shell/ModernHeaderBar.h), [`SheetMetalFoldSimBar.cpp`](../../../../libs/TubeCAD.UI/src/Widgets/SheetMetalFoldSimBar.cpp), [`SolidWorksInspireWiring.cpp`](../../../../src/app/SolidWorksInspireWiring.cpp), [`MainWindow.cpp`](../../../../src/app/MainWindow.cpp), [`SelectionArbitrator.h`](../../../../libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionArbitrator.h).
  - Kernel & Model sống: `libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/*.h`, `libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/*.h`, [`FeatureRegistry.cpp`](../../../../libs/TubeCAD.Model/src/Parametric/FeatureRegistry.cpp), [`BodyRegistry.h`](../../../../libs/TubeCAD.Model/include/TubeCAD/Model/Documents/BodyRegistry.h), [`TopoRef.h`](../../../../libs/TubeCAD.Model/include/TubeCAD/Model/Core/TopoRef.h), [`StepPartExporter.cpp`](../../../../libs/TubeCAD.Model/src/Persistence/StepPartExporter.cpp), [`SplitBodyFeature.cpp`](../../../../libs/TubeCAD.Model/src/Features/SplitBodyFeature.cpp), [`ExtrudeFeature.cpp`](../../../../libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp).

---

## 0. Tóm tắt Điều hành & 3 Use-Case Thực tế Hợp nhất Trong 1 Workspace

Thay vì tách rời 3 giao diện rời rạc (`Scan RE`, `Freeform Surface`, `Body Panels`) hoặc sao chép nguyên xi toàn bộ lệnh điêu khắc nghệ thuật của phần mềm bên thứ ba, TubeCAD định vị Workspace **`Surface / Sub-D`** là **một môi trường đồng nhất** lấy tư duy **Power Surfacing RE** (`Sub-D Control Cage → OpenSubdiv Limit → Direct C² NURBS B-Rep → Parametric Solid`) làm xương sống duy nhất, đồng thời cấy trực tiếp **12 nâng cấp cơ khí thực chiến (`UP-SF-01..12`)** để giải trọn vẹn 3 Use-Case sản xuất lõi trong **một Tab Contextual Ribbon duy nhất (17 nút theo `Q1`, rộng `1,026 px <= 1,366 px`, dư `340 px`)**:

| Use-Case | Bài toán thực tế của kỹ sư cơ khí / chế tạo | Luồng thao tác khép kín trong 1 Workspace `Surface / Sub-D` |
|---|---|---|
| **`UC1` — Reverse Engineering từ STL Scan** | Chuyển ốp nhựa / vỏ máy đã scan (`PG1_aligned.stl`, nhiều nhiễu bề mặt và lỗ bắt ốc thật) thành Solid B-Rep mượt Class-A để khoan cắt & xuất STEP gia công. | `Smart Scan ROI` (Box/Lasso/Plane/`Curved Wand`, phân biệt lỗ kim `<= 30` vs lỗ bắt ốc cần giữ) → `Auto-Quad Wrap` (`< 1.7 s`, lọc crease đa tỷ lệ `±1.8 mm`, `100%` quad) → `Edit Cage / Bridge-Fill / Crease Brush` → `Shrink Wrap (L0/L1)` + `Deviation Heatmap` (`Interior RMS <= 0.13 mm`) → `Diagnostic Thicken` → `✓ Finish Sub-D` (`AsyncBRepConvert`) → `Cut / Hole / STEP`. |
| **`UC2` — Thiết kế Mới Fairing / Dàn áo Xe máy Trên Khung sườn** | Đã có STL scan khung sườn trần + `Tube Frame` + cục máy/pô/phuộc/tai pát; cần thiết kế dàn áo ôm gọn khung, không cấn máy/phuộc và bắt vít chắc chắn từ mặt trong. | Bật khiên **Keep-Out Reference** cho Khung + Máy + Phuộc (`Sidebar`) → `Create ▾ → Offset Wrap +12 mm` (hoặc `Plane Sheet / Box / Loft`) → bật `Live Symmetry` (bám ICP Symmetry Plane) → `Edit Cage` với **Live Chassis Clearance Glow** (`[K]`, sáng đỏ nơi `dist - t < 10 mm`) + **Auto Push-Out** → `Crease Brush` (`Auto-Fade Dart Tips`) → `Diagnostic Thicken (t = 2.5 mm)` → `✓ Finish Sub-D` → `Overbuild & Trim` bằng Sketch 2D → **`Up-to-Fairing Boss`** mọc chân bắt ốc từ tai khung đâm vào `SubDInnerSkin` (`embed +0.4 mm`), bảo vệ cứng `0%` biến dạng `SubDOuterSkin`. |
| **`UC3` — Thiết kế Body Shell / Buggy / Kit-Car / Widebody Ô tô** | Đã có khung ống buggy hoặc scan thân xe zin; cần thiết kế vỏ thân xe liền lạc Class-A, né hoàn toàn hành trình 4 bánh xe, chia thành nhiều tấm ghép có khe hở đồng đều, gấp mép lắp ghép và kiểm tra khuôn carbon/composite. | Bật **Keep-Out Guard** cho khung + sinh **4 Wheel Arch Envelopes** (OD, bề rộng, Bump/Rebound, góc lái `±35°`) → tạo **Master A-Surface** liền khối (`Offset Wrap` / `Sub-D Loft` / `Auto-Quad` từ thân zin) → dùng chế độ lai **`Pin/Fit` (đỉnh tím bám sát thân zin) vs `Free-Pull` (kéo phồng tự do hốc bánh widebody)** trong `Shrink Wrap` → `Return Flange (15–25 mm)` gấp mép viền → bật **`Draft Angle Map`** + **`Thicken` + `Mold Clearance Offset` (`-0.3..-1.0 mm` đắp carbon)** → `✓ Finish Sub-D` → **`Split Panels + Gap (3–5 mm)`** bằng Sketch 2D chiếu xuống Master Shell → xuất STEP từng tấm với `panelUid` bền vững. |

### 3 Quyết định Kiến trúc Cốt lõi (Đã Xác minh Trên Mã nguồn Sống)
1. **Đặt trên Desktop UI Shell v2.1 (`CommandManagerBarV2` Tab #7 `Surface / Sub-D`), KHÔNG đụng `FusionRibbonSpecs.h` legacy:** Giữ nguyên bố cục 3 tầng (`Hero / SplitHero / CompactStack`), đúng **17 nút** (`Q1` — tách riêng `Fairing Boss` thành nút Hero #17 cho `UC2`), tổng rộng **`1,026 px <= 1,366 px`** (dư **`340 px`**, không bao giờ xảy ra lỗi double `▾ ▾` do `CommandManagerBarV2.cpp:277` tự nối `"\u25BE"`).
2. **Cách ly Sự kiện & Phím tắt 0% Xung đột (`MainWindow.cpp == 380` bất biến):** Giữ nguyên 100% phím điều hướng/view/workflow hiện hành của TubeCAD; chỉ kích hoạt phím Sub-D chuyên dụng bên trong `SubDEditMode` qua một `eventFilter` LIFO đặt ở dòng cuối tuyệt đối của `wireSolidWorksInspirePackages` ([`SolidWorksInspireWiring.cpp:540`](../../../../src/app/SolidWorksInspireWiring.cpp#L538-L541)), tự động tắt `Instant3D` & `SheetMetalFoldSimBar` khi vào `SubDEditMode` để chống 4 bộ chặn nền và chống chồng lấp vùng Đáy-Giữa viewport.
3. **Path A — `SubDSurfaceFeature` sống nguyên sinh trong `PartDocument` (`TubeCAD.Model → TubeCAD.SurfaceBRep → TubeCAD.SubDCore`):** Hoàn toàn phi chu trình (Layer 2 → Layer 1, `0%` QtGui/VTK, chi phí WASM đã đo thực nghiệm chỉ `+246.46 KiB` Brotli), dùng chung 1 `DependencyGraph` với `Cut / HoleWizard / Extrude / Rollback Bar`, giữ nguyên bất biến `FeatureRegistry::allDefinitions().size() == 17` qua `registerSurfaceDefinition(...)`.

---

## 1. Trụ cột (a) — Cross-Benchmark 5 Hệ sinh thái & Ma trận Zero-Omission (`SF-01..38`)

### 1.1. Chiến lược Hội tụ Đa hệ sinh thái (12 Nâng cấp Tường minh `UP-SF-01..12`)

TubeCAD **không** trộn lẫn mô hình dữ liệu T-Spline / Mesh Sculpt / NURBS đa tầng gây rối. Mọi thao tác đều vận hành trên **một biểu diễn lõi duy nhất** (`SubDCage` + `OpenSubdiv` + `Direct C² B-Rep`), nhưng hấp thụ có chọn lọc điểm mạnh tương tác từ 5 hệ sinh thái hàng đầu để tiêu diệt trọn bộ nỗi đau `PP-01..PP-10`:

| Upgrade ID | Giải quyết Pain Point | Nguồn tham chiếu tối ưu | Cơ chế thiết kế trong TubeCAD |
|---|---|---|---|
| **`UP-SF-01`** | `PP-02`, `PP-05` (Scan 5–10M tam giác đơ viewport & cắt mép răng cưa) | Geomagic Design X + `TubeCAD.Scan` BVH | **Smart Scan ROI**: `Box / Lasso / Plane Cut / Curved Surface Flood` (`planarityTol = ∞`) trên `ImmutableRawMesh` + tách rành mạch `Fill Pinholes (<= 30 tris)` vs `Keep Selected Holes` (khóa vành lỗ bắt ốc). |
| **`UP-SF-02`** | `PP-03`, `PP-04` (Auto-surfacing vụn nát, retopo tay chậm & crease giả) | Rhino 8 QuadRemesh + POC P3 | **Guided Auto-Quad Wrap**: 1-click sinh lưới `100%` quad (`100..1200` faces, `< 1.7 s`), lọc crease đa tỷ lệ `±1.8 mm` + scale calibration 1 bước (đã kiểm chứng trên `PG1`: `88 → 7` và `53 → 0` crease giả). |
| **`UP-SF-03`** | `PP-03`, `PP-07`, `PP-10` (Mệt mỏi đổi tool, Gizmo lệch camera & thiếu số mm) | Fusion Form + Maya Quad Draw + Plasticity | **Unified Edit Cage + Snap Magnet**: chọn trực tiếp `Any/V/E/F` (`4/5/6/7`), Triad `Normal / World / Slide [W]` + nhập số `mm` ngay cạnh con trỏ, giữ `A` để Additive (`Extrude / Insert Loop`), giữ `Shift` để Paint Relax. |
| **`UP-SF-04`** | `PP-04` (Crease nhị phân cứng 0%/100% & nhăn đầu cụt dart) | OpenSubdiv Semi-Sharp + POC P1/P2 | **Interactive Crease Brush** (`0 / 30 / 60 / 100%`, hiển thị phổ màu Xanh → Vàng → Đỏ) + **Auto-Fade Dart Tips** tự vuốt độ sắc `10 → 3 → 1 → 0` tại đỉnh cụt tránh nếp nhăn Parasolid. |
| **`UP-SF-05`** | `PP-04`, `PP-09` (Mù độ lệch scan & mù chất lượng Class-A lúc đang nặn) | QuickSurface + Rhino Analysis | **On-Canvas Inspection Strip** (5 nút gọn Đáy-Giữa): `Box/Smooth [Tab]`, `Heatmap [H]` (LUT 5 dải + HUD `RMS/P95/Max`), `Zebra [Z]`, `Topo/Thicken [T]`, `Draft Angle`. |
| **`UP-SF-06`** | `PP-01`, `PP-05` (Hộp đen lỗi Thicken/Offset & Fillet viền gãy) | SolidWorks / Rhino Wish + POC P2 | **Diagnostic Thicken**: đánh dấu đỏ ngay đỉnh bị kẹp `t_local < 0.7 * t` **trước** khi Convert B-Rep; hỗ trợ `Flat / Rounded / Soft Bevel (2.5)` + **Mold Clearance Offset** (`-0.3..-1.0 mm` đắp composite/carbon). |
| **`UP-SF-07`** | `PP-06` (Sống gờ giữa trục đối xứng & lệch trục scan) | Fusion Symmetry + TubeCAD ICP | **Scan-Linked Live Symmetry**: tự bắt `Symmetry Plane` từ `ScanAlignment` ICP, auto-weld đỉnh `\|d\| <= 0.5 mm`, khóa tiếp tuyến ngang trục `G¹ <= 0.1°` trước khi Convert. |
| **`UP-SF-08`** | `PP-05`, `PP-07`, `PP-08` (Vỏ hữu cơ tách rời CAD cơ khí, crash khi sửa lại & vỡ lịch sử) | SolidWorks Hybrid + `PartDocument` | **Native Hybrid Surface-to-Solid**: `Direct C²` patch packing (`-70%` faces, `EV G¹ <= 0.14°`, `0` 6-pole STEP), `Flatten → SubDFlatPad`, `Overbuild & Trim`, lưu phi phá hủy trong `.tcproj v3` + `TopoRef v2`. |
| **`UP-SF-09`** | `UC2 / UC3` (Fairing cấn khung/máy/phuộc/bánh xe) | Automotive Packaging + `ScanBvh` | **Keep-Out Guard & Auto Push-Out**: gom STL scan + Tube Frame + Solid + **4 Wheel Arch Envelopes** vào `Unified Keep-Out BVH` (`< 5 ms`), phát sáng vùng vi phạm `dist - t < 10 mm` (`[K]`) và đẩy vỏ tự động qua giải ngược stencil. |
| **`UP-SF-10`** | `UC3` (Chia mảnh thân xe có khe lắp ghép đều & gờ bắt tấm) | Body-in-White / Class-A Workflow | **Master A-Surface → Split Panels + Gap (`3–5 mm`)** bằng Sketch 2D chiếu xuống mặt (không phá vỡ Master Shell) + **`Return Flange` (`15–25 mm`)** trực tiếp từ mép biên Sub-D. |
| **`UP-SF-11`** | `UC3` (Độ widebody: viền ôm thân zin, hốc bánh kéo phồng tự do) | Widebody Hybrid Retopo | **Hybrid Pin/Fit Zone (tím) vs Free-Pull Zone**: ghim dải viền ôm khít thân xe gốc (`RMS <= 0.15 mm`) trong khi vùng phồng hốc bánh miễn lực hút `Shrink Wrap`, chuyển tiếp mượt `G²`. |
| **`UP-SF-12`** | `UC2 / UC3` (Mọc chân bắt ốc làm lún mặt sơn ngoài & kẹt tách khuôn) | Tooling & Injection/Composite DFM | **`Up-to-Fairing Boss`** (`upToBodyEmbedMm +0.4 mm <= 0.4 * t` vào `SubDInnerSkin`, khóa bất biến `0%` chạm `SubDOuterSkin`) + **Live Draft Angle Map** (`< 0°` Đỏ / `0..2°` Vàng / `>= 2°` Xanh). |

### 1.2. Ma trận Zero-Omission Disposition (`SF-01..SF-38`)

Mọi tính năng trong [`PowerSurfacingHelp4.pdf`](../references/PowerSurfacingHelp4.pdf) (trang 6–118), bổ sung Power Surfacing v5–v11 và yêu cầu đặc thù `UC2 / UC3` đều được định danh tường minh — **0 bỏ sót im lặng**:

| ID | Nguồn / Trang Manual | Chức năng gốc | Disposition | Ánh xạ TubeCAD & Lý do kỹ thuật |
|---|---|---|---|---|
| `SF-01` | Help4 p.6–9 | Create Primitives (`Plane`, `Box`, `Cylinder`) | **`UPGRADE`** | Ribbon `Create ▾` + bổ sung **`Offset Wrap +12 mm`** quanh Keep-Out (`UP-SF-09`). |
| `SF-02` | Help4 p.7–9 | Create `Torus`, `Cone`, `Draw on Plane` | **`DEFER`** | Wave 2; ít gặp trong fairing/body shell thực tế. |
| `SF-03` | Help4 p.10 | Create From Sketch / Loft | **`ADOPT`** | `Create ▾ → Sub-D Loft` từ 2+ Sketch 2D/3D (trụ cột `UC2/UC3`). |
| `SF-04` | Help4 p.11, 23, 87, 98 | Viewing Modes (`Box / Smooth`, `PushBack`, `Transparency`) | **`ADAPT_INTENTIONAL`** | Gộp vào `[Tab]` trên `SurfaceInspectionStrip` + PushBack tự động trên Scan. |
| `SF-05` | Help4 p.12, 17–22, 24–27, 77 | Selection (`V/E/F`, `Loop`, `Ring`, `By Element`, `By Angle`, `Partial Loop`, `Soft Selection`, `Paint Select`, `Expand/Shrink`) | **`UPGRADE`** | Hợp nhất trong `Edit Cage` (`4/5/6/7`, Double-Click Loop/Ring, `Shift+Drag` Paint, `Alt+Wheel` SoftSel, RMB Partial Loop / By Element / By Angle) (`UP-SF-03`). |
| `SF-06` | Help4 p.13, 24, 27, 29–30 | Triad Manipulator (`Move/Rotate/Scale`, `Normal/World/Local`, `A` Additive, numeric input) | **`UPGRADE`** | `SubDTriadGizmo`: `Normal / World / Slide [W]` + nhập `mm` tại con trỏ + giữ `A` Additive (`UP-SF-03`). |
| `SF-07` | Help4 p.15–16, 90 | Conversion Modes (`Normal`, `1-to-1 NURBS`, `Quality`) | **`UPGRADE`** | Direct `C²` Packing (`iso = 2` + `Bfr G¹` + 4-pole Bézier) giảm `-70%` face + tùy chọn `1-to-1` trong `Convert Settings` (`UP-SF-08`). |
| `SF-08` | Help4 p.16 | `1-to-1 Planar` fast preview mode | **`ADAPT_INTENTIONAL`** | Thay bằng Box Cage + `SubDFastTessellator` `< 4 ms` luôn mượt `>= 60 FPS`. |
| `SF-09` | Help4 p.31, 70 | `Flatten` / `Align to XYZ` | **`UPGRADE`** | `Flatten / Pin` card: ép phẳng `<= 0.01 mm` và gắn tag ngữ nghĩa `SubDFlatPad` bền vững qua `Thicken` (`UP-SF-08`). |
| `SF-10` | Help4 p.31, 70 | `Align Collinear / Parallel / Perpendicular / Equal Length` | **`DEFER`** | Wave 2; Wave 1 ưu tiên `Flatten`, `Align XYZ`, `CAD Match G0/G1`. |
| `SF-11` | Help4 p.32, 94–96 | Selection Sets (named static sets) | **`ADAPT_INTENTIONAL`** | Thay bằng ngữ nghĩa thực dụng: `Smart ROI`, `Pin/Free-Pull Zones`, `FlatPad`, `Boundary Tags` quản lý ngay trên Sidebar. |
| `SF-12` | Help4 p.28 | Sectioning View in Sub-D | **`ADAPT_INTENTIONAL`** | Tái dùng trực tiếp `eval.section_3d` + `X-Ray` sẵn có của TubeCAD, không nhân đôi lệnh. |
| `SF-13` | Help4 p.34 | Sub-D Geometry Checker (non-manifold, valence, self-intersect) | **`UPGRADE`** | Tích hợp vào nút `Topo/Thicken [T]` trên `SurfaceInspectionStrip`: kiểm non-manifold, 1-ring fold, self-intersect BVH và đỉnh `clamped` đỏ (`UP-SF-05, UP-SF-06`). |
| `SF-14` | Help4 p.33 | Command History Player (macro animation playback) | **`EXCLUDE`** | Dư thừa khi đã có Local Undo + Parametric Timeline + Rollback Bar. |
| `SF-15` | Help4 p.37, 76, 78 | `Extrude`, `Extend Border`, `Normal Push` | **`UPGRADE`** | Gộp `A + Drag` trong `Edit Cage` + lệnh chuyên biệt **`Return Flange (15–25 mm)`** có xem trước góc gấp & chiều sâu (`UP-SF-10`). |
| `SF-16` | Help4 p.39–40, 43, 51 | `Insert Loop`, `Offset Loop`, `Knife / Insert Edges`, `Chamfer Edge` | **`ADOPT`** | Cụm `Loop / Knife` trên Ribbon (chế độ Slide có bắt điểm trung điểm `50%`). |
| `SF-17` | Help4 p.22, 41–42 | `Hard Edge / Smooth Edge / Weight` (binary or numeric) | **`UPGRADE`** | **`Crease Brush [C]`** (`0 / 30 / 60 / 100%`) tô màu trực tiếp + **`Auto-Fade Dart Tips`** (`10 → 3 → 1 → 0`) (`UP-SF-04`). |
| `SF-18` | Help4 p.44 | `Erase / Dissolve` vs `Delete` | **`ADOPT`** | `Del` = Xóa face/edge; `Ctrl+Del` (hoặc RMB) = `Dissolve` giữ kín lưới không tạo lỗ. |
| `SF-19` | Help4 p.45–50, 113 | `Bridge`, `Quad/Face/Smart Fill`, `Merge Vertices`, `Sew`, `Glue` | **`UPGRADE`** | Gom vào 1 nút ngữ cảnh **`Bridge / Fill [B]`** tự suy luận theo loại phần tử đang chọn (`UP-SF-03`). |
| `SF-20` | Help4 p.52, 71–72, 76, 114 | `Smooth / Relax / Paint Relax`, `Subdivide`, `Flip Faces` | **`ADAPT_INTENTIONAL`** | Giữ `Shift` để Paint Relax ngay trong `Edit Cage`; `Subdivide Selection` và `Flip Normals` nằm gọn trong RMB context menu. |
| `SF-21` | Help4 p.77 | `Slice` Sub-D mesh | **`UPGRADE`** | Nâng cấp ở tầng B-Rep thành **`Overbuild & Trim`** (UC2) và **`Split Panels + Gap (3–5 mm)`** (UC3) bằng Sketch 2D không phá vỡ Master Shell (`UP-SF-10`). |
| `SF-22` | Help4 p.38, 53–54, 73–74 | `Curve Deform`, `Quadize`, `Hinge`, `Bend / Twist / Taper` | **`DEFER`** | Wave 2; hiếm dùng trong RE và fairing/widebody trên khung cố định. |
| `SF-23` | Help4 p.88–89, 115 | `Bake into Offset (L1)` | **`ADOPT`** | Chuyển kết quả `Shrink Wrap L1` thành offset chuẩn khi cần độ chính xác biên cao. |
| `SF-24` | Help4 p.55–56, 61, 88, 115 | `Bake into LOD (L1–L2 local-frame)` | **`DEFER`** | Wave 2 (chi tiết tinh cục bộ mức trung bình). |
| `SF-24b` | Help4 p.55–56 | High-res Sculpt LOD 3–4 (ZBrush-style multires sculpting) | **`EXCLUDE`** | Đi ngược triết lý CAD sản xuất cơ khí nhẹ & sạch B-Rep. |
| `SF-25` | Help4 p.57–58 | Mirror / Symmetry Plane | **`UPGRADE`** | **`Live Symmetry [M]`** gắn trực tiếp `ScanAlignment` ICP + auto-weld `<= 0.5 mm` + khóa `G¹ <= 0.1°` (`UP-SF-07`). |
| `SF-26` | Help4 p.59 | Boundary Edge Tagging (keep sharp / group boundary) | **`ADOPT`** | Tích hợp vào `SubDCage::edgeBoundaryTag` + mở rộng composite `faceBoundaryGroup` giữ nguyên tag qua `Thicken`. |
| `SF-27` | Help4 p.15, 60–67 | Reference Tools (`Match G0 / G1` tới B-Rep Edge/Face + `Delete & Knit`) | **`ADOPT`** | Tích hợp thành tab thứ 3 (`CAD Match G0/G1`) trong card `Flatten / Pin`. |
| `SF-28` | Help4 p.15, 60, 63–65 | `G2 Curvature Match` & `Create 3D Sketch` from Sub-D edges | **`DEFER`** | Wave 2 sau khi ổn định `G0/G1` và `TopoRef v2`. |
| `SF-29` | Help4 p.68–69 | `Retain Offset / Retain Ratio / Spatial Constraints` (footwear last) | **`EXCLUDE`** | Chuyên biệt ngành giày dép, làm phình UI và xung đột với bài toán cơ khí khung sườn. |
| `SF-30` | Help4 p.75 | Sub-D Thicken / Shell to Solid | **`UPGRADE`** | **`Diagnostic Thicken`**: kiểm kẹp cục bộ (`clampedVertexIndices`), `Flat / Rounded / Soft Bevel (2.5)` + **`Mold Clearance Offset`** (`UP-SF-06`). |
| `SF-31` | Power Surfacing v5–v11 | `Power Shell 5.0` / `Power Thicken` / `Dimension-Driven Sub-D` | **`DEFER`** | Wave 2; Wave 1 đã có `SubDCageThickener` (`25 ms`) + Triad nhập `mm` trực tiếp. |
| `SF-32` | Help4 p.79, 82 | Curvature / Zebra Stripes Analysis | **`UPGRADE`** | Nút `Zebra [Z]` + bổ sung **`Live Draft Angle Map`** (tách khuôn carbon/ép nhựa) ngay trên `SurfaceInspectionStrip` (`UP-SF-05, UP-SF-12`). |
| `SF-33` | Help4 p.80–82 & Modo/ZBrush | `.lxo / .ztl` import, UV Mapping, Texture, Displacement Paint (chỉ giữ `.obj` quad) | **`EXCLUDE`** | Hoàn toàn ngoài phạm vi CAD chế tạo (chỉ giữ Import/Export `.obj` quad nhẹ theo Help4 p.80, 82). |
| `SF-34` | Help4 p.91–102 | RE Prepare Mesh (Import, Clean, Crop, Selection Sets, Orientation) | **`UPGRADE`** | **`Smart Scan ROI`**: chạy không sao chép trực tiếp trên `ImmutableRawMesh + ScanBvh` + `CurvedSurfaceFlood` + phân biệt lỗ kim vs lỗ bắt ốc (`UP-SF-01`). |
| `SF-34b` | Help4 p.103–105 | `Edit Selected` (nặn trực tiếp lên lưới scan 10M tam giác) | **`EXCLUDE`** | Tốn RAM/chậm & phá dữ liệu đo gốc; TubeCAD khóa Scan ở chế độ bất biến (`ImmutableRawMesh`). |
| `SF-35` | Help4 p.108 (+ PS RE v6+) | Auto-Retopo / `Quad Wrap` over Reference Mesh | **`UPGRADE`** | **`Auto-Quad Wrap`**: `InstantMeshesAdapter` đa tỷ lệ `±1.8 mm` + 1-step scale calibration (`100%` quad, `< 1.7 s`) (`UP-SF-02`). |
| `SF-36` | Help4 p.88, 98–99, 109–113 | RE `Draw Edges`, `Paint Faces`, `Face Grid`, `Wrap Around`, `Add/Remove Constraint` | **`UPGRADE`** | Gộp vào **`Quad Draw`** (vẽ đỉnh 4 điểm, kéo cạnh bám scan, `Wrap Around` quanh ống khung) + chế độ **`Pin (tím) / Free-Pull`** lấy cảm hứng từ Help4 p.99 (`UP-SF-03, UP-SF-11`). |
| `SF-37` | Help4 p.88–90, 99, 115–118 | RE `Shrink Wrap`, `Clear Shrink Wrap`, `Distance` Display, `Show Ref. Mesh On Conversion` | **`UPGRADE`** | `Shrink Wrap` `L0/L1` + `Pin/Free-Pull` mask + **`Heatmap [H]`** (LUT 5 dải + HUD `RMS/P95/Max`) + tùy chọn giữ/ẩn Scan khi Convert (`UP-SF-05, UP-SF-11`). |
| `SF-38` | Đặc thù `UC2 / UC3` TubeCAD | Packaging Keep-Out, Wheel Arch, Fairing Boss | **`UPGRADE`** | Bộ ba độc quyền TubeCAD: **`Keep-Out Guard` + `Auto Push-Out`**, **`4 Wheel Arch Envelopes`**, và **`Up-to-Fairing Boss`** (`OuterSkin Safe`) (`UP-SF-09, UP-SF-12`). |

**Tổng kết Zero-Omission:** `6 ADOPT` + `18 UPGRADE` + `5 ADAPT_INTENTIONAL` + `6 DEFER (Wave 2)` + `3 EXCLUDE` (+ 2 mục loại trừ phụ `SF-24b`, `SF-34b`) = **100% bao phủ, 0 mục bị bỏ qua im lặng**.

---

## 2. State Machine (`SurfaceSubDStateMachine`) & Tích hợp Desktop UI Shell v2.1

### 2.1. Sơ đồ Trạng thái Đầy đủ (`stateDiagram-v2`)

```mermaid
stateDiagram-v2
    [*] --> Idle3D

    Idle3D --> ScanRoiPick : "Smart Scan ROI (UC1 / UC3)"
    ScanRoiPick --> AutoQuadPreview : "Auto-Quad Wrap (< 1.7 s)"
    ScanRoiPick --> Idle3D : "Cancel / Esc"
    AutoQuadPreview --> SubDEditIdle : "Apply / Enter"
    AutoQuadPreview --> ScanRoiPick : "Back / Esc"

    Idle3D --> SubDCreatePreview : "Create (Sheet / Box / Cyl / Loft / OffsetWrap +12 mm)"
    SubDCreatePreview --> SubDEditIdle : "Apply / Enter"
    SubDCreatePreview --> Idle3D : "Cancel / Esc"

    Idle3D --> SubDEditIdle : "New Sub-D / Edit Cage / DblClick SubD Feature"

    state SubDEditMode {
        [*] --> SubDEditIdle
        SubDEditIdle --> CageTransformDrag : "LMB Triad (Normal / World / Slide) or type mm (< 16 ms)"
        CageTransformDrag --> SubDEditIdle : "Release / Enter (Local Undo) | Esc (Rollback drag)"

        SubDEditIdle --> CageAdditiveOp : "Hold [A] + Drag (Extrude) or Click Edge (Insert Loop)"
        CageAdditiveOp --> SubDEditIdle : "Release (Local Undo) | Esc (Rollback)"

        SubDEditIdle --> SubDSubToolActive : "QuadDraw / Crease [C] / Loop-Knife / Bridge [B] / Flange / Flatten-Pin / KeepOut"
        SubDSubToolActive --> SubDEditIdle : "Toggle off / Esc (NEVER exits SubDEditMode)"

        SubDEditIdle --> ShrinkWrapLive : "Shrink Wrap (L0 ~0.4 s / L1 ~2-4 s)"
        ShrinkWrapLive --> SubDEditIdle : "Apply / Clear / Esc"

        SubDEditIdle --> ThickenPreCheck : "Thicken Shell (~25 ms + Red Clamped Check)"
        ThickenPreCheck --> SubDEditIdle : "Apply / Back / Esc"
    }

    SubDEditMode --> AsyncBRepConvert : "Finish Sub-D (Hero #1 Check)"
    SubDEditMode --> Idle3D : "Cancel Sub-D (Discard Local Edits)"

    state AsyncBRepConvert {
        [*] --> WorkerRunning : "Copy-on-Write Cage + generationId++"
        WorkerRunning --> CommitToPartDoc : "BRepCheck OK -> TopoRef v2 + cachedBrepZ"
        WorkerRunning --> DiagnosticFallback : "BRep Invalid -> Highlight Exact Faces"
        WorkerRunning --> WorkerCancelled : "User Cancel / Re-edit (Stale gen dropped)"
    }

    CommitToPartDoc --> Idle3D : "1 Atomic QUndoCommand + Recompute k+1..N"
    DiagnosticFallback --> SubDEditIdle : "Fix Cage & Retry"
    WorkerCancelled --> SubDEditIdle : "Resume Editing"

    Idle3D --> PanelTrimSplit : "Trim / Split (Overbuild Trim or Split Panels Gap 3-5 mm)"
    PanelTrimSplit --> Idle3D : "Apply / Cancel"

    Idle3D --> MountingBossTool : "Up-to-Fairing Boss (UC2 - OuterSkin Guard)"
    MountingBossTool --> Idle3D : "Apply / Cancel"
```

### 2.2. Hợp đồng Tích hợp Desktop UI Shell v2.1 (`0` dòng sửa `src/app/MainWindow.cpp`)

Kiểm toán trực tiếp trên mã nguồn sống xác nhận Shell hiện hành là **Desktop UI Shell v2.1** (không phải `FusionRibbonSpecs.h` legacy):

1. **`CommandManagerBarV2`** ([`CommandManagerBarV2.cpp:57-139`](../../../../libs/TubeCAD.UI/src/Shell/CommandManagerBarV2.cpp#L57-L139)):
   - Mở rộng `ModernDomainTab` (`kDomainTabCount: 6 → 7`) thêm Tab **`SurfaceSubD = 3`** (`"Surface / Sub-D"`, đặt ngay sau `SheetMetal = 2` để bảo toàn bất biến `static_cast<int>(ModernDomainTab::SheetMetal) == 2` trong `SheetMetalUiToolsTest`, tổng bề rộng 7 nhãn tab `~730 px << 1,366 px`).
   - Bổ sung `setSubDModeActive(bool active)` (theo mẫu `setSketchModeActive` / `updateExitSketchHeroVisual()`): vì nút #1 `surf.new_or_finish` là `SplitHero` (`CommandManagerBarV2.cpp:251-282` đặt `mainBtn` là `ToolButtonIconOnly` còn nhãn chữ nằm trên `arrowBtn`), bắt buộc lưu và cập nhật đồng thời **cả 2 nút con** (`m_subDMainBtn`: đổi icon `sf_subd_start ↔ sf_subd_finish` + property `exitSubDHero`; `m_subDArrowBtn`: đổi text `"Sub-D \u25BE" ↔ "Finish \u25BE"` + property `exitSubDHero`).
   - **Ràng buộc nhãn SplitHero:** Vì [`CommandManagerBarV2.cpp:277`](../../../../libs/TubeCAD.UI/src/Shell/CommandManagerBarV2.cpp#L277) tự nối `QStringLiteral(" \u25BE")`, mọi `RibbonCommandItemSpec::label` của `SplitHero` **tuyệt đối không** chứa ký tự `"▾"` (tránh lỗi hiển thị `Create ▾ ▾`).
2. **`ModernHeaderBar`** ([`ModernHeaderBar.h:30-31`](../../../../libs/TubeCAD.UI/include/TubeCAD/UI/Shell/ModernHeaderBar.h#L30-L31)):
   - Bổ sung `setSubDContext(bool active, const QString& subDName, int quadCount)` theo đúng mẫu `setSketchContext(...)`, hiển thị pill ngữ cảnh **`Editing SubD1 · 512 Quads`** khi đang ở trong `SubDEditMode`.
3. **`DualZoneSidebarPanel`** ([`DualZoneSidebarPanel.h:39-44`](../../../../libs/TubeCAD.UI/include/TubeCAD/UI/Shell/DualZoneSidebarPanel.h#L39-L44), [`DualZoneSidebarPanel.cpp:27-29`](../../../../libs/TubeCAD.UI/src/Shell/DualZoneSidebarPanel.cpp#L27-L29)):
   - Mở rộng `EntityFolder` (`kFolderCount: 4 → 5`) thêm **`SurfaceBodies = 4`** để chứa các mặt hở (`BodyKind::SurfaceShell`) trước khi `Thicken`, tách bạch với `SolidBodies` và `SheetMetalBodies`.
   - Mở rộng bảng thực thể Zone B từ 3 lên 4 cột (`kColEntityKeepOut = 3`, `kKeepOutRole = Qt::UserRole + 6`, signal `entityKeepOutToggled(const QString& id, bool enabled)`) đặt biểu tượng **Keep-Out Shield** 1-click cạnh icon Mắt/Khóa cho các thực thể trong `Scans`, `SolidBodies` và `TubeCutList` (`UC2 / UC3`).
4. **Điểm gắn LIFO & Chống Xung đột Overlay:**
   - Hàm `installSurfaceSubDUi(...)` bắt buộc được gọi ở **dòng cuối tuyệt đối** của `wireSolidWorksInspirePackages(...)` ([`SolidWorksInspireWiring.cpp:540`](../../../../src/app/SolidWorksInspireWiring.cpp#L538-L541)), sau `installModernShellV2`, `wireStageB1SketchEnhancements` và `wireStageB2SolidAndDatum`, bảo đảm thứ tự LIFO ngoài cùng trên `QApplication` và `VTKViewerWidget` với **0 dòng thay đổi trong `src/app/MainWindow.cpp` (`== 380` dòng)**.
   - Khi `OnEnter SubDEditMode`: tự động tắt `Instant3D`, gọi `SheetMetalTriViewController::toggleFoldSim(false)` để ẩn `SheetMetalFoldSimBar` ([`SheetMetalFoldSimBar.cpp:151-161`](../../../../libs/TubeCAD.UI/src/Widgets/SheetMetalFoldSimBar.cpp#L151-L161)), và hiển thị `SurfaceInspectionStrip`. Ngược lại, khi mở `FoldSim` thì không cho đè lên `SurfaceInspectionStrip` (Mutual Exclusion cứng).

---

## 3. Trụ cột (b) — Contextual Ribbon 17 Nút (`Q1`, `1366×768`), Kinh tế Thao tác & Latency Budget

### 3.1. Bố cục Ribbon Chính xác 17 Nút (`6 Hero + 3 SplitHero + 8 CompactStack`)

Tính theo đúng hằng số thực tế của [`CommandManagerBarV2.cpp:50,61,169-184`](../../../../libs/TubeCAD.UI/src/Shell/CommandManagerBarV2.cpp#L50-L184) (`toolStrip` lề trái/phải `8 + 8 = 16 px`, mỗi nhóm `host` lề `2 + 2 = 4 px`, khoảng cách nút `bodyRow = 3 px`, mỗi `RibbonGroupDivider` chiếm `1 px + 2 × 6 px = 13 px`):

| Nhóm (Trái → Phải) | # | Tier | Command ID | `spec.label` | Rộng (px) | Nhiệm vụ & Flyout / Card con |
|---|---:|---|---|---|---:|---|
| **1. Start & Scan** (`256 px`) | 1 | `SplitHero` | `surf.new_or_finish` | `Sub-D` / `Finish` | 66 | **Main:** Vào `SubDEditMode` hoặc `✓ Finish Sub-D` (chạy `AsyncBRepConvert`). **Sub:** `Convert Settings (iso / 1-to-1)`, `Keep Open Shell`, `✕ Cancel Sub-D`. |
| | 2 | `SplitHero` | `surf.create_prim` | `Create` | 62 | **Main:** `Plane Sheet`. **Sub:** `Box`, `Cylinder`, `Sub-D Loft`, **`Offset Wrap +12 mm`** (bao nhanh khung/thân xe). |
| | 3 | `CompactStack` (C1) | `surf.smart_roi` | `Smart Scan ROI` | 118 | Chọn vùng scan (`Box / Lasso / Plane / Curved Wand 18°`) + `Fill Pinholes (<= 30)` vs `Keep Holes`. |
| | 4 | `CompactStack` (C1) | `surf.auto_quad_wrap` | `Auto-Quad Wrap` | 118 | Tự động bọc lưới `100%` quad (`Target 100..1200`, lọc crease `±1.8 mm`, `< 1.7 s`). |
| **2. Sub-D Model** (`240 px`) | 5 | `Hero` | `surf.edit_cage` | `Edit\nCage` | 58 | Chế độ nặn trực tiếp: filter `4/5/6/7`, `SubDTriadGizmo`, giữ `A` Additive, giữ `Shift` Relax, `G` Magnet. |
| | 6 | `Hero` | `surf.quad_draw` | `Quad\nDraw` | 58 | Vẽ quad tay bám mặt scan (`Paint Faces`, `Wrap Around` ống khung, `Shift` Relax). |
| | 7 | `CompactStack` (C2) | `surf.loop_knife` | `Loop / Knife` | 114 | `Insert Edge Loop` (có bắt `50%`), `Offset Loop`, `Knife Split`, `Chamfer Edge`. |
| | 8 | `CompactStack` (C2) | `surf.bridge_fill` | `Bridge / Fill` | 114 | Tự suy luận ngữ cảnh: `Bridge`, `Quad Fill`, `Smart Fill`, `Merge / Sew` (phím `[B]`). |
| | 9 | `CompactStack` (C2) | `surf.return_flange` | `Return Flange` | 114 | Gấp mép viền hở tạo gờ lắp ghép thân xe **`15–25 mm`** (góc nghiêng + độ sắc cạnh gập). |
| **3. Shape & Guide** (`195 px`) | 10 | `Hero` | `surf.crease_brush` | `Crease\nBrush` | 60 | Quét độ sắc cạnh `0 / 30 / 60 / 100%` + **`Auto-Fade Dart Tips`** tự khử nhăn đầu cụt (`[C]`). |
| | 11 | `CompactStack` (C3) | `surf.live_symmetry` | `Live Symmetry` | 128 | Đối xứng thời gian thực bám `Symmetry Plane` ICP, auto-weld `<= 0.5 mm`, khóa `G¹` (`[M]`). |
| | 12 | `CompactStack` (C3) | `surf.flatten_pin` | `Flatten / Pin` | 128 | Floating Card 3 tab gọn: **`Flatten`** (`SubDFlatPad`), **`Pin / Free-Pull`** (tím vs tự do), **`CAD Match (G0/G1)`**. |
| | 13 | `CompactStack` (C3) | `surf.keep_out` | `Keep-Out Guard` | 128 | Quản lý Keep-Out (STL/Tube/Solid), sinh **4 Wheel Arch Envelopes (`Q4`)**, glow `[K]` + **`Auto Push-Out`**. |
| **4. Fit & Thicken** (`127 px`) | 14 | `Hero` | `surf.shrink_wrap` | `Shrink\nWrap` | 60 | Hút mặt giới hạn `L0 / L1` về Scan, thanh trượt `Smooth ↔ Fit`, tôn trọng `Pin / Free-Pull` & loại trừ lỗ. |
| | 15 | `Hero` | `surf.thicken` | `Thicken\nShell` | 60 | Tạo chiều dày `t`, báo đỏ đỉnh `clamped < 70% t`, chọn viền `Soft Bevel (2.5) / Rounded / Flat` + `Mold Offset`. |
| **5. Solid & Panels** (`140 px`) | 16 | `SplitHero` | `surf.trim_split` | `Trim / Split` | 70 | **Main:** `Overbuild & Trim` (cắt Shell/Solid bằng Sketch 2D). **Sub:** **`Split Panels + Gap (3–5 mm)`**, **`Export STEP (Solid / Shell)`**. |
| | 17 | `Hero` | `surf.fairing_boss` | `Fairing\nBoss` | 63 | **Nút 1-click riêng (`Q1`):** **`Up-to-Fairing Boss`** mọc chân bắt ốc vào `SubDInnerSkin` (`embed +0.4 mm`, khóa cứng `OuterSkinUntouched`). |

- **Kiểm toán chiều rộng màn hình (tính khớp từng pixel theo `CommandManagerBarV2.cpp`):**
  - Nhóm 1 = `4 + 66 + 3 + 62 + 3 + 118 = 256 px`; Nhóm 2 = `4 + 58 + 3 + 58 + 3 + 114 = 240 px`; Nhóm 3 = `4 + 60 + 3 + 128 = 195 px`; Nhóm 4 = `4 + 60 + 3 + 60 = 127 px`; Nhóm 5 = `4 + 70 + 3 + 63 = 140 px`.
  - Tổng = `16` (lề `toolStrip`) `+ 4 × 13` (`4` divider) `+ 256 + 240 + 195 + 127 + 140` = **`1,026 px <= 1,366 px`** (dư **`340 px >= 340 px`** cho màn hình laptop chuẩn `1366×768`, không cắt chữ, không scroll ngang, không lỗi double `"▾ ▾"` trên cả `Photo Booth` lẫn `Dark Sky`).
- **On-Canvas Inspection Strip (5 nút ngoài Ribbon, không làm phình Ribbon):** `Box/Smooth [Tab]`, `Heatmap [H]`, `Zebra [Z]`, `Topo/Thicken [T]`, `Draft Angle` nằm gọn ở đáy-giữa viewport (`~325 × 30 px`).

### 3.2. Kiểm toán Kinh tế Thao tác (Click-Count & Tool-Switching cho `UC1 / UC2 / UC3`)

| Use-Case | Kịch bản mô phỏng từng bước tay chuột + phím | Tổng Click | Tool-Switch | Thời gian máy dự kiến |
|---|---|---:|---:|---|
| **`UC1` — RE `PG1_aligned.stl`** | (1) `Smart Scan ROI` kéo Lasso + giữ lỗ bắt ốc (`5` clicks) → (2) `Auto-Quad Wrap (500q)` + `Enter` (`3` clicks) → (3) `Edit Cage` chỉnh 2 cạnh biên + `Crease Brush` (`5` clicks) → (4) `Shrink Wrap (L1)` + bật `[H]` xem `RMS` (`4` clicks) → (5) `Thicken (2.5 mm)` kiểm 0 đỉnh đỏ (`3` clicks) → (6) `✓ Finish Sub-D` → `Hole / STEP` (`2` clicks). | **`~22`** | **`6`** | **`< 35 s`** (`ROI 0.5 s + Quad 0.9 s + SW 2.5 s + Thicken 25 ms + B-Rep 15–28 s`) |
| **`UC2` — Fairing Xe máy trên Khung trần** | (1) Sidebar bật khiên Keep-Out cho Khung + Máy + Phuộc (`3` clicks) → (2) `Create ▾ → Offset Wrap +12 mm` (`3` clicks) → (3) `Live Symmetry [M]` bắt ICP (`2` clicks) → (4) `Edit Cage` nặn phom + `[K]` bật Glow + `Auto Push-Out (10 mm)` (`7` clicks) → (5) `Crease Brush [C]` vuốt gân khí động (`4` clicks) → (6) `Thicken (2.5 mm)` + `✓ Finish Sub-D` (`3` clicks) → (7) `Overbuild & Trim` bằng Sketch 2D (`3` clicks) → (8) 1-click Hero #17 **`Fairing Boss`** mọc 3 chân ốc (`2` clicks). | **`~27`** | **`7`** | **`~14–22 s`** (B-Rep Convert + Trim + Boss; toàn bộ quá trình nặn `< 16 ms`) |
| **`UC3` — Widebody / Body Shell Ô tô** | (1) Bật Keep-Out khung/thân zin + sinh `4 Wheel Arch Envelopes` (`5` clicks) → (2) `Auto-Quad` thân zin hoặc `Offset Wrap / Loft` (`3` clicks) → (3) `Flatten / Pin` quét vùng viền tím (`Pin`) + `Edit Cage` kéo phồng hốc bánh (`Free-Pull`) (`6` clicks) → (4) `Shrink Wrap (L1)` hút viền mượt `G²` (`2` clicks) → (5) `Return Flange (20 mm)` gấp mép lắp ghép (`3` clicks) → (6) Bật `Draft` + `Thicken (3.0 mm)` + `Mold Offset (-0.3 mm)` + `✓ Finish` (`4` clicks) → (7) `Trim/Split ▾ → Split Panels + Gap (4 mm)` với Sketch 2D chia 3 tấm (`5` clicks). | **`~28`** | **`7`** | **`~18–32 s`** (B-Rep Convert + `Split Panels`; nặn & kiểm tra `< 16 ms`) |

### 3.3. Ngân sách Độ trễ 4 Tầng (Latency Budget & Web Lite Cap)

| Tầng độ trễ | Ngưỡng cứng | Toán tử áp dụng | Cơ chế kỹ thuật bắt buộc |
|---|---|---|---|
| **Tầng 1 — Tương tác Thời gian thực** | **`< 16 ms`** (`>= 60 FPS`) | `SubDFastTessellator` (`< 4 ms`), kéo `SubDTriadGizmo`, `Live Symmetry`, `Crease Brush`, `Snap Magnet` (`ScanBvh 0.005 ms`), `Keep-Out Glow` (`< 5 ms`), VTK `Zebra` / `Draft Angle` shader/LUT. | Tiền tính `OpenSubdiv::Far::LimitStencilTable` (`4×4` / quad) chỉ chạy `UpdateValues` khi kéo đỉnh; tuyệt đối không gọi `PatchTableFactory::Create` hay OCCT trong lúc kéo chuột. |
| **Tầng 2 — Debounced Live Feedback** | **`16–50 ms`** (debounce `60 ms`) | `SubDCageThickener` (`~25 ms`), `SignedDeviationMap` (`oneTBB` song song), `Auto Push-Out` giải ngược stencil cục bộ, kiểm Self-Intersection 1-ring + BVH. | Chạy sau khi nhả chuột hoặc theo bộ hẹn debounce `60 ms` để không bao giờ giật khung hình kéo Gizmo. |
| **Tầng 3 — Tác vụ Nặng Ngắn (Progress Spinner)** | **`0.3–4.0 s`** | `ScanRoiMeshCleaner` (`~0.5 s`), `InstantMeshesAdapter` (`0.9–1.7 s`), `ShrinkWrapSolver L0` (`~0.4 s`) / `L1` (`~2.0–4.0 s`). | Chạy trên worker thread có thanh tiến trình gọn tại Header/Card + nút `Cancel` tức thì. |
| **Tầng 4 — Tác vụ Nền Hủy được (`AsyncBRepConvert` & `Trim/Split`)** | **`1–85 s`** (không treo UI; preview Sketch `< 50 ms`) | `OcctPatchBridge` (Direct `C²` + `Bfr G¹` + `Sewing` + `ShapeFix`), `OcctSurfaceTrimSplitOps` cho **MỌI `Solid` (`> 50` faces) hoặc `Shell > 200` faces** (đo thực tế P5: Master `62f` `1.0–2.3 s`, `PG1 3,082f` `51.7 s` Trim / `84.0 s` Split). | `SubDAsyncConvertWorker` / `TrimSplitWorker` nhận bản sao **Copy-on-Write** kèm đơn điệu `generationId`, thanh tiến trình & nút `Cancel`; lúc kéo Sketch chỉ vẽ preview 2D/mesh nhanh `< 50 ms`; ưu tiên đường cong giải tích `Line/Arc/Circle/Ellipse` (nhanh `2.1×`, giảm `2.8×` STEP); **Web Lite (WASM)** giới hạn `<= 500` quads, `ShrinkWrap L0`. |

---

## 4. Trụ cột (c) — Kiểm toán Xung đột Tương tác 0% & Cách ly Vùng Chọn

### 4.1. 4 Bộ Chặn Sự kiện Sống Đã Phát hiện & Giải pháp Cách ly LIFO

Kiểm toán trực tiếp mã nguồn phát hiện **4 điểm rò rỉ/xung đột thực sự** nếu chỉ gắn controller thông thường:
1. **`RepeatLastCommandTracker`** ([`RepeatLastCommandTracker.cpp`](../../../../src/app/RepeatLastCommandTracker.cpp)) + **`StageB1SketchWiring`** ([`StageB1SketchWiring.cpp`](../../../../src/app/StageB1SketchWiring.cpp)) nuốt phím `Enter` ở mức `qApp` để lặp lệnh Solid trước đó.
2. **`Instant3DAndGestureEvents`** ([`Instant3DAndGestureEvents.cpp`](../../../../src/app/Instant3DAndGestureEvents.cpp)) nuốt các phím số `0..9, '-'` (đụng trực tiếp phím lọc `4/5/6/7` của Sub-D!) và `RMB Drag >= 14 px` (8-Way Mouse Gesture).
3. **`MainWindow::hasActiveWorkbenchTool()`** ([`MainWindow.cpp:114-121`](../../../../src/app/MainWindow.cpp#L114-L121)) chỉ kiểm tra 5 controller cũ và file bị khóa cứng ở `380` dòng, nên [`SolidWorksViewportInteraction.cpp`](../../../../src/viewer/SolidWorksViewportInteraction.cpp) vẫn tự tô hover màu cam các Datum/Face nền khi di chuột trong `SubDEditMode`.
4. **`StageB2SolidDatumWiring`** ([`StageB2SolidDatumWiring.cpp`](../../../../src/app/StageB2SolidDatumWiring.cpp)) cài bộ lọc B3→B4 **sau** `installModernShellV2` ([`SolidWorksInspireWiring.cpp:538-540`](../../../../src/app/SolidWorksInspireWiring.cpp#L538-L540)).

**Giải pháp Kiến trúc Bắt buộc:**
- Đăng ký `installSurfaceSubDUi(...)` ở **dòng cuối cùng tuyệt đối** của `wireSolidWorksInspirePackages(...)` (`SolidWorksInspireWiring.cpp:540+`), đảm bảo `SurfaceSubDEventFilter` là bộ lọc LIFO ngoài cùng trên cả `qApp` và `VTKViewerWidget`.
- Khi `isInSubDEditMode() == true`:
  - Chủ động vô hiệu hóa cờ `Instant3D` và `SheetMetalFoldSimBar`;
  - Chặn cả `QEvent::ShortcutOverride` lẫn `QEvent::KeyPress` cho toàn bộ phím Sub-D và phím `Esc` (chặn trước `QShortcut(Qt::Key_Escape)` tại `MainWindowWorkbenchWiring.cpp:415`); tự động **nhả pass-through** khi focus nằm trong `QLineEdit / QDoubleSpinBox / QMenu / QDialog`, khi `activePopupWidget() != nullptr || activeModalWidget() != nullptr`, hoặc khi các overlay Shell (`CommandFinderPopup [S]`, `SpacebarOrientationOverlay [Space]`, `ConfirmPill [D]`) đang hiện (để nhấn `Esc` đóng được popup đó trước khi tới quy tắc `Esc` 4 nấc);
  - Chặn `QEvent::MouseMove` trên viewport trước khi tới `SolidWorksViewportInteraction` để diệt 100% lỗi hover cam các Datum nền (chỉ nhả khi đang giữ `MMB` để quay/pan camera);
  - Chặn `RMB Drag` của 8-Way Gesture để dành `RMB` cho menu ngữ cảnh Sub-D (`Subdivide / Dissolve / Partial Loop / Flip Normals`).
  - *(Xác nhận `CustomInteractorStyle.h` đã khóa VTK `OnChar` mặc định và `SketchToolbar` ẩn trong 3D.)*

### 4.2. Bảng Phím tắt & Chuột — 0% Xung đột

| Nhóm | Phím / Thao tác chuột | Hành vi trong `SubDEditMode` | Xung đột? |
|---|---|---|---|
| **Pass-Through 100% (Bất khả xâm phạm)** | `MMB`, `Ctrl+MMB`, `Shift+MMB`, `MMB DblClick`, `Wheel` | Orbit / Pan / Zoom Fit / Zoom nguyên bản của TubeCAD. | `0%` |
| **Pass-Through 100% (Bất khả xâm phạm)** | `1 / 2 / 3 / 0 / R / Ctrl+1..8 / Space` | Chuyển góc nhìn / View Cube / Orientation Dialog nguyên bản. *(**CẤM** dùng `1/2/3` đổi Box/Smooth!)* | `0%` |
| **Pass-Through 100% (Bất khả xâm phạm)** | `X / P / Shift+S / Ctrl+E / S / Ctrl+Shift+P / D / F9 / Ctrl+K / Ctrl+Z / Ctrl+Y / Ctrl+S / Ctrl+O / Ctrl+Shift+O` | Các lệnh lõi TubeCAD (`Ctrl+O` = Import STL, `Ctrl+Shift+O` = Open Project `.tcproj`, `Ctrl+S` = Save Project) & AI Co-Pilot (`Ctrl+K`) giữ nguyên. *(**CẤM** dùng `Alt+Drag` để Extrude vì đụng `Alt+LMB`; để trống `F` cho Fit.)* | `0%` |
| **Chế độ hiển thị Sub-D** | **`Tab`** | Chuyển nhanh **`Box Cage ↔ Smooth Limit`** (chỉ chạy khi `!hasActiveGhostPreview()` để không đụng Ghost Accept). | `0%` |
| **Lọc phần tử Sub-D** | **`4 / 5 / 6 / 7`** | `4 = Any (V/E/F)`, `5 = Vertex`, `6 = Edge`, `7 = Face` (chỉ chạy khi `Instant3D` đã tắt trong `SubDEditMode`). | `0%` |
| **Thao tác nặn & Tạo hình** | **`A` (giữ)** + Kéo Triad / Click Edge | **Additive Modifier**: Kéo cạnh/mặt = `Extrude`; Click cạnh = `Insert Edge Loop` (thay thế an toàn cho `Alt+Drag`). | `0%` |
| **Triad & Nhập số** | **`W`** · gõ số `0..9, '-', '.'` | Xoay hệ trục `SubDTriadGizmo` (`Normal → World → Slide`); khi đang có selection hoặc đang kéo, gõ số mở ngay ô nhập `mm` cạnh con trỏ. | `0%` |
| **Chỉnh & Công cụ nhanh** | **`G`**, **`C`**, **`B`**, **`M`**, **`Shift` (giữ)** | `G` = Snap Magnet; `C` = Crease Brush; `B` = Bridge/Fill; `M` = Live Symmetry; `Shift+Drag` = Paint Relax; `Alt+Wheel` = bán kính Soft Selection. | `0%` |
| **Phân tích & DFM trực tiếp** | **`K`**, **`H`**, **`Z`**, **`T`** | `K` = Keep-Out Clearance Glow; `H` = Deviation Heatmap; `Z` = Zebra Stripes; `T` = Topo/Thicken Pre-Check. | `0%` |
| **Xác nhận & Xóa** | **`Enter`**, **`Del`**, **`Ctrl+Del`** | `Enter` = chốt Gizmo/nhập số/sub-tool & **nuốt** `RepeatLastCommandTracker` tại `SubDEditIdle`; `Del` = Delete; `Ctrl+Del` = Dissolve giữ kín lưới. | `0%` |
| **Thoát an toàn 4 nấc** | **`Esc`** | **(1)** Hủy kéo/cọ/nhập `mm` đang dở → **(2)** Thoát sub-tool về `SubDEditIdle` → **(3)** Bỏ chọn toàn bộ → **(4)** **KHÔNG BAO GIỜ thoát ngầm `SubDEditMode`** (tránh mất phiên chỉnh sửa; chỉ thoát qua nút `✓ Finish` hoặc `✕ Cancel`). | `0%` |

### 4.3. Cách ly Vùng chọn (`SelectionArbitrator` + `SubDCagePicker`) & Overlay Controls

- **Mở rộng `SelectionArbitrator`** ([`SelectionArbitrator.h:12-38`](../../../../libs/TubeCAD.Viewer/include/TubeCAD/Viewer/Selection/SelectionArbitrator.h#L12-L38)):
  - Thêm 3 bit mới: `SubDVertex = 1u << 14` (Tier 2), `SubDEdge = 1u << 15` (Tier 3), `SubDFace = 1u << 16` (Tier 4), nâng `kAllCategories = 0x1FFFFu`.
  - Vì thực tế `SelectionArbitrator` hiện chỉ được nối tại [`SelectOtherAndGestureController.cpp`](../../../../src/app/SelectOtherAndGestureController.cpp), **cách ly thực thi** được bảo đảm bởi **`SubDCagePicker`** kết hợp LIFO outermost `eventFilter`:

| Trạng thái / Sub-Tool | Đối tượng ĐƯỢC phép Pick | Đối tượng BỊ KHÓA 100% |
|---|---|---|
| `SubDEditIdle` / `Edit Cage` / `Crease` / `Loop` / `Bridge` / `Flange` | `GizmoHandle (T1)`, `SubDVertex (T2)`, `SubDEdge (T3)`, `SubDFace (T4)` theo mask `4/5/6/7`. | `ScanMeshTriangle`, `BRepFace/Edge`, `DatumPlane/Axis`, `TubeBody`, vật cản Keep-Out. |
| `Quad Draw` / `Smart Scan ROI` | `SubDVertex (T2)` / `SubDEdge (T3)` (ưu tiên trên) + `ScanMeshTriangle (T5)` (bám mặt scan). | `BRepFace`, `DatumPlane`, `TubeBody` (trừ khi bật pick Keep-Out). |
| `Flatten / Pin / CAD Match` | `SubDFace/Edge` + (khi chọn đích) `DatumPlane` / `BRepEdge` / `BRepFace`. | `ScanMeshTriangle` (chống bấm nhầm nền scan khi chọn cạnh CAD). |
| `Keep-Out Guard` (chọn vật cản) | `ScanMesh`, `SolidBody`, `TubeBody` (qua viewport hoặc khiên Sidebar). | Sub-D vertices đang mở (chống tự lấy chính mình làm Keep-Out). |

- **`SubDTriadGizmo`** (theo mẫu `MoveBodyTriadGizmo`): hiển thị 3 mũi tên dịch chuyển, 3 cung xoay, 3 tay kéo scale, biểu tượng hệ trục (`N / W / S`), ô số `mm` nổi tại con trỏ và bóng mờ ghost khi giữ `A` (Additive).
- **`SurfaceInspectionStrip`** (`~325 × 30 px`): neo Đáy-Giữa viewport (`y = h - 42`, `x >= 110`), gồm 5 nút toggle (`Box/Smooth`, `Heatmap`, `Zebra`, `Topo`, `Draft`) kèm 1 pill thông số gọn thích ứng theo chế độ đang bật (`RMS 0.12 mm · P95 0.05 mm` / `Clamped: 0` / `MinClr: +11.4 mm`).

---

## 5. Trụ cột (d) — Data Model, Parametric History & Non-Destructive Lifecycle

### 5.1. Quyết định Đồ thị CMake & `PartDocument` (`Path A` vs `Path B`)

| Phương án | Liên kết thư viện (Layer DAG) | Ưu / Nhược điểm trên kiến trúc thực tế | Quyết định |
|---|---|---|---|
| **`Path A` — Native `IFeature` trong `PartDocument`** | `TubeCAD.Model` (L2) → `TubeCAD.SurfaceBRep` (L2) → `TubeCAD.SubDCore` (L1). Hoàn toàn **phi chu trình**, `0%` QtGui/QtWidgets/VTK. | `SubDSurfaceFeature`, `SurfaceTrimFeature`, `SplitPanelsFeature`, `Cut`, `HoleWizard`, `Up-to-Fairing Boss`, `Rollback Bar` sống chung **1 `DependencyGraph`**. Sửa lại dáng Sub-D tự động tái tính sạch toàn bộ cây phía sau! Chi phí WASM đã đo thực nghiệm ở POC: chỉ **`+246.46 KiB`** Brotli. | **CHỌN** |
| **`Path B` — Sidecar `SurfaceAssembly` trong `Workspace`** *(giống `SheetMetalAssembly`)* | Tách khỏi `PartDocument` sang lớp `Workspace`. | Không thể nối phụ thuộc tham số 2 chiều giữa Sub-D Solid và `Cut / Hole / Boss / Split` trong `PartDocument`; phải viết lại cầu đồng bộ tay dễ rò trạng thái. | **LOẠI** |

### 5.2. Mở rộng `Model` & Bảo toàn Bất biến Dự án

1. **`FeatureRegistry`** ([`FeatureRegistry.cpp:55-71`](../../../../libs/TubeCAD.Model/src/Parametric/FeatureRegistry.cpp#L55-L71)): Thêm `registerSurfaceDefinition(std::unique_ptr<IFeatureDefinition>)` và vùng chứa `m_surfaceDefinitions` (theo đúng mẫu `registerSheetMetalDefinition`), giữ nguyên cứng bất biến **`FeatureRegistry::allDefinitions().size() == 17`**, đồng thời `findByTypeId` / `findByModelTypeName` tra cứu thống nhất cho AI Schema & `.tcproj`.
2. **`BodyRegistry`** ([`BodyRegistry.h:17-24`](../../../../libs/TubeCAD.Model/include/TubeCAD/Model/Documents/BodyRegistry.h#L17-L24)): Thêm `enum class BodyKind { Solid = 0, SurfaceShell = 1 };` vào `SolidBodyRecord` để quản lý chính thống cả thân đặc lẫn Master Shell hở (không cần bọc giả thành Solid rỗng).
3. **`StepPartExporter`** ([`StepPartExporter.cpp:132-151`](../../../../libs/TubeCAD.Model/src/Persistence/StepPartExporter.cpp#L132-L151)): Thêm `bool allowSurfaceShells = false;` vào `StepExportOptions`. Khi `BodyKind::SurfaceShell` và `allowSurfaceShells == true`, kiểm tra `TopExp_Explorer(shape, TopAbs_SHELL)` + `BRepCheck_Analyzer::IsValid()` và bỏ qua kiểm tra `Volume > 1e-9` (vẫn khóa cứng cho `BodyKind::Solid`).
4. **`ExtrudeFeature` (`Up-to-Fairing Boss` — `UC2`)** ([`ExtrudeFeature.cpp:284-288`](../../../../libs/TubeCAD.Model/src/Features/ExtrudeFeature.cpp#L284-L288)): Bổ sung tham số `double upToBodyEmbedMm = 0.0` (cho phép `0 < embed <= min(0.4 mm, 0.4 * thicknessMm)`) để chân bắt ốc ăn sâu chắc chắn vào `SubDInnerSkin` tạo mối nối Boolean sạch mà không tạo khe vi mô, đi kèm **kiểm bất biến cứng `OuterSkinUntouched`**: xác nhận `100%` mặt mang `TopoRole::SubDOuterSkin` không bị `BRepAlgoAPI_Fuse` sửa đổi hoặc chia cắt — nếu vi phạm, chặn cứng với mã **`ERR_BOSS_BREACHED_OUTER_SKIN`**.

### 5.3. Chuỗi Truy vết `TopoRef v2` Không Vỡ Khi Sửa Master Shell

Kiểm toán mã nguồn phát hiện **3 điểm đứt gãy provenance** trong bản POC hiện hành và thiết kế chuỗi sửa liền mạch từ Layer 1 lên Layer 2:

1. **6 `TopoRole` mới trong [`TopoRef.h:16-37`](../../../../libs/TubeCAD.Model/include/TubeCAD/Model/Core/TopoRef.h#L16-L37):**
   - `SubDOuterSkin` (mặt sơn ngoài Class-A), `SubDInnerSkin` (mặt trong bắt ốc/gân), `SubDRim` (viền chiều dày), `SubDFlatPad` (mặt phẳng ép từ `Flatten`), `SubDFlange` (mép gấp `Return Flange`), `SubDPanelSeamWall` (vách khe ghép sau `Split Panels`).
2. **Sửa đứt gãy tại `SubDCageThickener`** ([`SubDCageThickener.cpp:381-388, 449-454`](../../../../libs/TubeCAD.SubDCore/src/SubDCageThickener.cpp#L381-L454)):
   - Thay vì ghi đè cứng `faceBoundaryGroup = 1 / 2` (làm mất sạch tag `SubDFlatPad` / `SubDFlange` đã gán trên mặt hở), mã hóa tổ hợp 32-bit: `packedGroup = (skinLayer << 16) | (userRegionId & 0xFFFF)` (`skinLayer`: `1 = Outer`, `2 = Inner`, `3 = Rim`).
   - Luôn gán `edgeBoundaryTag` cho cạnh biên ngay cả khi `rimCreaseSharpness == 0.0` (viền `Rounded` / `Soft Bevel`).
   - Xuất thêm `std::vector<int> clampedVertexIndices` và `std::vector<double> perVertexThicknessMm` trong [`SubDCageThickener.h:21-31`](../../../../libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDCageThickener.h#L21-L31) để giao diện tô đỏ chính xác từng đỉnh bị kẹp độ dày.
3. **Sửa đứt gãy tại `OcctPatchPacking` & `OcctPatchBridge`** ([`OcctPatchPacking.h:14-30`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctPatchPacking.h#L14-L30), [`OcctPatchBridge.cpp:364-408`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctPatchBridge.cpp#L364-L408)):
   - `PackedRegularBlock` lưu thêm `int groupTag` và `std::vector<int> baseFaceIds` (chỉ gom pack các patch cùng `groupTag` để không bao giờ gộp chung `SubDFlatPad` với `SubDOuterSkin` cong).
   - Sau bước `sewer.Perform()` và `fixer.Perform()`, truy vết từng `TopoDS_Face` nguồn qua `sewer.Modified(face)` và `fixer.Context()->Apply(face)` để xuất `FaceProvenanceMap` chuẩn xác vào `FeatureShapeHistory::setFaceKey` dùng đúng cấu trúc `SemanticFaceKey` hiện hành tại [`TopoRef.h:68-74`](../../../../libs/TubeCAD.Model/include/TubeCAD/Model/Core/TopoRef.h#L68-L74) (`{creatorFeatureId, role, profileIndex ← regionId, sketchEntityId ← baseFaceId, instanceIndex ← panelUid}` — bảo toàn 100% `operator==`, `operator<`, `isMeaningful()` và tương thích codec `TopoRef` cũ).
4. **Định danh Tấm bền vững (`panelUid`) cho `SplitPanelsFeature` (`UC3`):**
   - Mỗi tấm con sau `Split Panels + Gap` được gán `panelUid` ổn định theo chữ ký hình học `(normalizedCentroid, area)` so khớp Hungary/nearest với danh sách tấm trước lần sửa → khi kỹ sư sửa phồng Master Shell `+10 mm`, mọi lỗ bắt vít, tên tấm và danh mục xuất STEP trên từng tấm vẫn giữ nguyên danh tính.

### 5.4. Vòng đời `.tcproj v3` & Cơ chế Sửa lại Phi Phá Hủy

- **Định dạng lưu trong `.tcproj v3` (`features[]`):**
  - Lưu gọn `SubDCage` (tọa độ đỉnh, mặt, `edgeCreases`, `faceBoundaryGroup`, `pinnedVerts`, `freePullVerts`) + các spec tham số (`RoiSpec`, `QuadRecipe`, `SymmetrySpec`, `KeepOutRefs`, `WheelArchSpecs`, `ShrinkWrapSpec`, `ThickenSpec`) — tổng kích thước JSON chỉ `~40–150 KB` / vỏ.
  - Kèm trường tùy chọn **`cachedBrepZ`** (OCCT BRepTools nén zlib + Base64 có giới hạn chống zip-bomb và kiểm tổng **`cageSha256`**): khi mở file `.tcproj`, nếu `cageSha256` khớp thì nạp tức thì B-Rep trong **`< 0.5 s`** thay vì chờ `15–25 s` convert lại; khi cần sửa dáng thì tự động hủy cache và rebuild sạch.
- **Chu trình Sửa lại Không Vỡ:**
  - Double-click `SubDSurfaceFeature` thứ `k` trên Timeline → Rollback trực quan về trạng thái `k - 1` → mở `SubDEditMode` với Local Cage Undo riêng → nhấn `✓ Finish Sub-D` → chạy `AsyncBRepConvert` → commit **1 Atomic `QUndoCommand`** duy nhất vào Undo Stack tài liệu → `PartDocument` tự động tái tính tuần tự `k + 1 .. N` (`Overbuild Trim`, `Split Panels`, `HoleWizard`, `Up-to-Fairing Boss`).
  - Nếu người dùng xóa hẳn vùng topology khiến một tham chiếu con thực sự biến mất, `PartDocument` **không crash và không xóa cây**: cô lập feature con bằng cờ `WARN_MISSING_TOPOREF`, giữ bóng mờ kết quả gần nhất và cung cấp lệnh RMB **`Re-attach Reference`**.

---

## 6. Trụ cột (e) — Bản đồ Khoảng trống Kernel (Delta Từ Trình tự A → Wave 1)

### 6.1. Thành phần Đã Có Sẵn & Đã Kiểm chứng (Trình tự A — `P1..P4` PASS)

| Thư viện / Tầng | Module hiện hữu đã kiểm chứng | Bằng chứng đo thực nghiệm (`PG1` & SolidWorks) |
|---|---|---|
| **L1 `TubeCAD.SubDCore`** (`0%` OCCT/Qt/VTK, WASM OK) | `SubDCage` (validate + 5 primitives), `OpenSubdivEvaluator` (`Bfr` + `PatchTable` + `subdivideOnce`), `SubDCageThickener`, `ShrinkWrapSolver` (CG/SparseLU + anti-fold + hole exclude), `ScanRoiMeshCleaner`, `InstantMeshesAdapter` (multi-scale crease `±1.8 mm` + 1-step scale calib). | `ROI A`: `88 → 7` creases, `Interior RMS = 0.1263 mm`, `Thicken = 25 ms`; `ROI B`: `285 → 506` quads (`1.66 s`), `53 → 0` creases, `Interior RMS = 0.1302 mm`, `P95 = 0.0519 mm`. |
| **L2 `TubeCAD.SurfaceBRep`** (`0%` QtGui/VTK, WASM OK) | `OcctPatchPacking` (direct `C²` `-70%` faces), `OcctEvG1Refiner` (dyadic knots `{0, 0.25, 0.75, 1}`), `OcctPatchBridge` (`RemoveKnot` 4-pole Bézier), `SurfaceBRepOps`. | `maxDev = 0.0102–0.0106 mm`, `mean EV G¹ = 0.088°–0.139°`, `0` 6-pole STEP edges, `Cut Ø8.5 mm` `relErr = 0.062%–0.377%`, mở kính mượt trên SolidWorks. |
| **L1/L2 Hạ tầng dùng chung** | `TubeCAD.Scan` (`ImmutableRawMesh`, `ScanBvh 0.005 ms`, `ScanAlignment` ICP), `TubeCAD.Model` (`PartDocument`, `DependencyGraph`, `TopoRef`, `FeatureShapeHistory`). | `137/137` CTest + `ArchitectureGuardrailsTest` (`0` vi phạm / `984` files, `MainWindow.cpp == 380`), WASM Emscripten `3.1.56` (`+246.46 KiB` Brotli). |

### 6.2. Danh mục Toán tử Cần Viết Mới / Nâng cấp Cho Wave 1 Sản phẩm

Mọi file mới tuân thủ nghiêm ngặt guardrail dự án: **`.h <= 220` dòng, `.cpp <= 550` dòng, `MainWindow.cpp == 380` bất biến, `0` tăng ratchet**.

| Tầng & Thư viện | Module mới / Nâng cấp | Phạm vi kỹ thuật chính | Cỡ | Rủi ro OCCT 7.9 | WASM |
|---|---|---|---:|---|---|
| **L1 `SubDCore`** | `SubDTopologyOps` *(tách 3 `.cpp` `<= 550`)* | `Extrude`, `ReturnFlange`, `InsertLoop`, `Knife`, `Bridge`, `QuadFill`, `Dissolve`, `Delete`, `Merge/Sew`, `Flip`, `SubdivideSel`, `FlattenToPlane`, `AutoFadeDartTips`. | **M** | Không (`0` OCCT) | 100% |
| **L1 `SubDCore`** | `SubDSymmetryOps` | Phản chiếu theo `Symmetry Plane` ICP, auto-weld `\|d\| <= 0.5 mm`, khóa tiếp tuyến ngang trục `G¹ <= 0.1°`. | **S** | Không | 100% |
| **L1 `SubDCore`** | `SubDFastTessellator` | Pre-baked `OpenSubdiv::Far::LimitStencilTable` (`4×4`/quad) cập nhật đỉnh `< 4 ms` + tính vector pháp tuyến & góc `Draft Angle` từng đỉnh. | **M** | Không | 100% |
| **L1 `SubDCore`** | `KeepOutClearanceEngine` + `WheelArchEnvelopeBuilder` | Gom STL + Tube + Solid + **4 khối bao hành trình bánh xe** (`OD, W, Bump, Rebound, Steer ±35°`) vào `Unified Keep-Out ScanBvh` (`< 5 ms`) + **`Auto Push-Out`** giải ngược stencil đẩy vỏ ra `>= minClearance`. | **M** | Không | 100% |
| **L1 `SubDCore`** | `SubDPrimitivesExt` | `SubD Loft` (từ 2+ Sketch) + **`Offset Wrap +12 mm`** (vỏ bao nhanh quanh vật cản Keep-Out). | **M** | Không | 100% |
| **L1 `SubDCore` / `Scan`** | `ScanSmartRoiOps` | `Lasso` frustum, `Plane Cut`, **`CurvedSurfaceFlood`** (`planarityTol = ∞`, thay cho `magicWandSelect` vốn khóa `planarityTolMm = 1.5` tại [`ScanRegionGrowing.h:72`](../../../../libs/TubeCAD.Scan/include/TubeCAD/Scan/ScanRegionGrowing.h#L72)), `keepHoleLoopIds`. | **M** | Không | 100% |
| **L1 `SubDCore`** *(Nâng cấp)* | `SubDCageThickener` + `ShrinkWrapSolver` | Composite `faceBoundaryGroup`, xuất `clampedVertexIndices` & `perVertexThicknessMm`, `Soft Bevel (2.5)`, `Mold Clearance Offset`; bổ sung `pinnedVerts / freePullVerts` mask, symmetry constraint và `SignedDeviationMap`. | **M** | Không | 100% |
| **L2 `SurfaceBRep`** *(Nâng cấp)* | `OcctPatchPacking` + `OcctPatchBridge` | Lưu `groupTag + baseFaceIds` trong `PackedRegularBlock`; xuất `FaceProvenanceMap` xuyên qua `sewer.Modified` & `fixer.Context()->Apply`. | **S** | Thấp | 100% |
| **L2 `SurfaceBRep`** *(Spike `P5` PASSED)* | **`OcctSurfaceTrimSplitOps`** (`9` file production-ready) | `Overbuild & Trim` (`Shell` & `Solid`, ưu tiên đường cong giải tích `Line/Arc/Circle/Ellipse` nhanh `2.1×`) & **`Split Panels + Gap (3–5 mm)`** (dải khe 2D trực giao + nút L/T/X + `BRepAlgoAPI_Cut` non-destructive + `fuzzy = 1e-3` + bộ khớp Hungary `panelUid` động theo `SplitPanelsResult::panels`). | **L** | **ĐÃ XÁC MINH (`P5` PASSED `2026-12-05`):** Master `62f` (`1.0–2.3 s`, Fillet `10/10` cạnh PASS); `PG1 3,082f / 2,582f` (`29–84 s`, `0` sliver, `0` 6-pole STEP, `ROI B` tách `4` tấm Valid) → đẩy Worker nền Tầng 4 cho mọi `Solid > 50f` / `Shell > 200f`; vỏ scan dày dùng `Soft Bevel / Rounded` làm bo mép mặc định. | 100% |
| **L2 `SurfaceBRep`** | `OcctCadBoundaryMatcher` | Khớp mép biên Sub-D vào `BRepEdge / BRepFace` đạt `G0 <= 0.05 mm` / `G1 <= 1.0°` qua Eigen + tùy chọn `Delete & Knit`. | **M–L** | Trung bình | 100% |
| **L2 `Model`** | `SubDSurfaceFeature`, `SurfaceTrimFeature`, `SplitPanelsFeature`, mở rộng `BodyRegistry`, `TopoRef`, `ExtrudeFeature`, `StepPartExporter`, `.tcproj v3`, `VerifierLoop` | Tích hợp `Path A` vào `PartDocument`, `registerSurfaceDefinition`, `upToBodyEmbedMm + OuterSkinUntouched`, `allowSurfaceShells`, codec `.tcproj v3` (`cachedBrepZ`), và Oracle kiểm chứng cho AI Co-Pilot (`Ctrl+K`). | **M–L** | Thấp–TB | 100% |
| **L3–L4 `Viewer / UI / App`** | `SubDTriadGizmo`, `SubDCagePicker`, `SubDCageOverlay`, `SurfaceInspectionStrip`, `SubDAsyncConvertWorker`, `SurfaceSubDController`, `SurfaceSubDWiring` | Toàn bộ trải nghiệm Desktop Shell v2.1 (Zebra/Heatmap/Draft/Glow/Clamped, LIFO filter cuối `SolidWorksInspireWiring.cpp:540`). Web Lite dùng lại 100% L1/L2 WASM qua bridge nhẹ. | **L** | Không | Desktop *(Web Lite tái dùng L1/L2)* |

---

## 7. Trụ cột (f) — Red-Team Failure-Mode Audit (`RT-01..RT-10`)

Mọi tình huống hỏng hóc thực tế ngoài xưởng và trên diễn đàn CAD đều được gắn cơ chế phòng vệ cứng vào Hợp đồng Hành vi:

| ID | Tình huống Hỏng Thực tế (Red-Team Attack) | Cơ chế Phòng vệ & Phục hồi Gắn cứng vào Behavior Contract | Mã chẩn đoán |
|---|---|---|---|
| **`RT-01`** | **Tự cắt lưới Sub-D** (kéo đỉnh vượt qua mặt đối diện hoặc xoắn tứ giác hình nơ bướm). | Kiểm đảo pháp tuyến 1-ring (`< 2 ms`) ngay lúc kéo chuột → tô đỏ mặt bị lật tại chỗ; khi bật `[T]` hoặc nhấn `Finish` chạy thêm kiểm tự cắt BVH phi cục bộ, chặn xuất B-Rep lỗi và zoom/highlight đúng mặt cần kéo lại. | `ERR_SUBD_SELF_INTERSECT` |
| **`RT-02`** | **Sống gờ nhọn dọc trục đối xứng** (kỹ sư kéo lệch nhẹ `0.2–0.4 mm` quanh mặt giữa làm gãy tiếp tuyến). | `Live Symmetry [M]` tự hàn các đỉnh `\|d\| <= 0.5 mm` về chính xác `d = 0` trên `Symmetry Plane`, kẹp mềm không cho kéo xuyên qua trục, và khóa tiếp tuyến ngang trục `G¹ <= 0.1°` trước khi Convert. | `WARN_SYMMETRY_WELDED` |
| **`RT-03`** | **Lỗ khuyết lớn (`40–100 mm`) trên scan bị hút tụt hoặc vá bẹp.** | Tách cứng `Fill Pinholes (<= 30 tris)` vs `Keep Selected Holes` (`interiorHoleRimPoints`). `ShrinkWrapSolver` loại trừ lực hút trong bán kính `1.5 mm` quanh vành lỗ và tự bắc cầu trơn bằng năng lượng `wThinPlate` (đã chứng minh `RMS <= 0.13 mm`). | `INFO_HOLES_PRESERVED` |
| **`RT-04`** | **Mép hẹp bán kính `R < t` nổ khi `Thicken` hoặc gãy Fillet OCCT.** | `SubDCageThickener` tự kẹp cục bộ độ dày chống tự cắt và xuất `clampedVertexIndices`; UI tô đỏ ngay vùng `t_local < 0.7 * t` **trước** khi Convert; giữ **`Soft Bevel (2.5) / Rounded`** làm bo mép mặc định tin cậy **100%** cho vỏ scan mật độ dày (`~3,000f`, xác minh Spike P5); dành OCCT Fillet cạnh cắt sau `Overbuild & Trim` cho vỏ **Master sạch** (`800×400` PASS `10/10` cạnh `R = 0.8 mm`). | `WARN_THICKEN_CLAMPED` |
| **`RT-05`** | **Sửa Master Shell làm vỡ `TopoRef` của `Split Panels` / `Hole` / `Boss` phía sau.** | Composite `faceBoundaryGroup` giữ tag qua `Thicken`, `PackedRegularBlock` không trộn khác nhóm, truy vết xuyên `Sewing + ShapeFix`, và `panelUid` ổn định theo `(centroid, area)`. Nếu xóa hẳn vùng gốc, cô lập lỗi bằng cảnh báo + giữ hình gần nhất + RMB `Re-attach` (`0` crash). | `WARN_MISSING_TOPOREF` |
| **`RT-06`** | **Kỹ sư cơ khí truyền thống lần đầu đụng Sub-D bị ngợp / sợ mất dáng.** | Luôn mặc định lối vào **Auto-First** (`Auto-Quad Wrap` / `Offset Wrap +12 mm`), Triad hiển thị rõ tên trục `Normal / World / Slide` + ô nhập `mm` quen thuộc, nút `Flatten` tạo mặt phẳng đặt Sketch như SolidWorks, và `Esc` **không bao giờ** thoát ngầm làm mất công chỉnh sửa. | — |
| **`RT-07`** | **File scan 10 triệu tam giác làm treo máy khi chọn ROI hoặc bám Magnet.** | `ImmutableRawMesh + ScanBvh` chỉ đọc (`0.005 ms` / truy vấn), không bao giờ copy toàn bộ mesh; chỉ trích xuất `CleanTriMesh` riêng trong vùng ROI và tự giảm LOD hiển thị viewport. | `INFO_SCAN_LOD_ACTIVE` |
| **`RT-08`** | **Rò vùng chọn & sự kiện giữa Scan / Datum / Instant3D / FoldSim và Sub-D.** | Bộ lọc LIFO ngoài cùng cài cuối `wireSolidWorksInspirePackages`, chặn `MouseMove` hover nền + `Enter` + `4..7` + `RMB Drag`, tự tắt `Instant3D` & `SheetMetalFoldSimBar`, `SubDCagePicker` ép mask nghiêm ngặt theo từng sub-tool. | — |
| **`RT-09`** | **`Up-to-Fairing Boss` (`UC2`) đâm thủng hoặc làm gợn mặt sơn ngoài `SubDOuterSkin`.** | Khóa tham số `upToBodyEmbedMm <= min(0.4 mm, 0.4 * t)` khi cắt vào `SubDInnerSkin`, đồng thời chạy kiểm bất biến sau Boolean `OuterSkinUntouched` xác nhận `0%` mặt mang role `SubDOuterSkin` bị sửa/xóa; nếu vỏ quá mỏng thì từ chối phép nối và báo vị trí chính xác. | `ERR_BOSS_BREACHED_OUTER_SKIN` |
| **`RT-10`** | **Xung đột đa luồng (Race Condition) khi người dùng sửa tiếp hoặc Cancel trong lúc `AsyncBRepConvert` đang chạy.** | Mỗi job Convert nhận bản sao Copy-on-Write `SubDCage` + `generationId` tăng đơn điệu; mọi thao tác sửa/Undo/Cancel đều tăng `generationId` khiến kết quả luồng cũ tự hủy bỏ an toàn (`0` ghi đè dữ liệu cũ); lệnh `Save / Export` đợi đồng bộ gọn trước khi ghi đĩa. | `INFO_CONVERT_CANCELLED` |

---

## 8. 6-Facet Behavior Contracts Tóm lược (`G1..G8`)

| Nhóm lệnh | 1. Selection & Tree Sync | 2. Params & Defaults | 3. Live Affordances | 4. Math / DFM Contract | 5. Lifecycle, Undo & Save | 6. Edge Cases & Recovery |
|---|---|---|---|---|---|---|
| **`G1` Smart ROI & Auto-Quad** | Pick trực tiếp trên Scan; đồng bộ node `Scans` trên Sidebar. | `Box / Lasso / Plane / CurvedWand (18°)`; `Pinhole <= 30`; `Target = 500`; `Crease = 35°`. | Vùng chọn xanh ngọc, vành lỗ giữ lại viền cam, preview quad `< 1.7 s` có PushBack. | `quadRatio == 100%`, `nonManifold == 0`, lọc crease đa tỷ lệ `±1.8 mm` + scale calibration. | Lưu `RoiSpec + QuadRecipe` vào feature; 1 Atomic `QUndoCommand`. | ROI `0` tam giác → chặn `ERR_ROI_EMPTY_OR_DEGENERATE`; nhiều mảnh rời → chọn mảnh lớn nhất hoặc theo Seed; giữ lỗ `INFO_HOLES_PRESERVED`. |
| **`G2` Create Primitives** | Pre/Post chọn 2+ Sketch (`Loft`) hoặc nhóm Keep-Out (`Offset Wrap`). | `Plane 200×120`, `Box 100³`, `Cyl R50×120`, `Offset Wrap +12 mm`. | Lồng cage bán trong suốt + mũi tên kéo kích thước & độ hở. | `SubDCage::validate() == true`, pháp tuyến đồng nhất hướng ra ngoài. | Tạo `SubDSurfaceFeature` mới (1 Undo); cho phép Edit Feature lại. | Sketch hở/lệch loại khi `Loft` → chặn `ERR_LOFT_OPEN_OR_MISMATCH`; chưa chọn Keep-Out khi `Offset Wrap` → nhắc chọn vật cản. |
| **`G3` Edit Cage, Quad Draw & Topo Ops** | Mask `4/5/6/7`, Dbl-Click Loop/Ring; khóa 100% thực thể ngoài Sub-D (trừ Scan T5 trong `Quad Draw`). | `Triad [Normal/World/Slide]`, `SoftSel R = 40 mm`, `Magnet [Closest/Normal]`, `Return Flange = 20 mm`. | `SubDTriadGizmo` + ô gõ `mm` + bóng ghost `A` Additive + viền vàng Flange. | `SubDFastTessellator < 4 ms` (`>= 60 FPS`), mọi cạnh sau Topo Ops bảo toàn `incidentFaces <= 2`. | Local Cage Undo riêng trong phiên edit; `✓ Finish` gom thành 1 Doc Undo. | Gập mặt 1-ring → tô đỏ tức thì (`ERR_SUBD_SELF_INTERSECT`); `Bridge` lệch số cạnh → tự chèn 1 vòng chuyển tiếp hoặc nhắc chọn cân bằng. |
| **`G4` Crease Brush & Live Symmetry** | Quét trực tiếp trên `SubDEdge`; chọn `Symmetry Plane` ICP hoặc Datum Plane. | `0 / 30 / 60 / 100%`, `AutoFadeDart = ON`; `WeldTol = 0.5 mm`, `LockG1 = ON`. | Cạnh đổi màu Xanh → Vàng → Đỏ; mặt phẳng đối xứng bán trong suốt + đường trục hàn. | `AutoFadeDart` vuốt `10 → 3 → 1 → 0`; tiếp tuyến ngang trục `<= 0.1°`, `freeEdges == 0`. | Lưu `edgeCreases + SymmetrySpec` trong `.tcproj v3`. | Kéo đỉnh vượt qua mặt đối xứng → kẹp mềm về `d = 0`, tự hàn báo `WARN_SYMMETRY_WELDED`. |
| **`G5` Flatten, Pin/Free-Pull & CAD Match** | `Flatten`: Face + Plane; `Pin`: Verts/Faces; `Match`: Border Edge + `BRepEdge/Face`. | `SubDFlatPad` tag ON; chế độ `Pin (tím)` / `Free-Pull`; `Match G0/G1`, `Delete & Knit = OFF`. | Đỉnh tím (`Pin`), mặt lam (`FlatPad`), mũi tên tiếp tuyến `G1`. | Độ phẳng `SubDFlatPad <= 0.01 mm`; `CAD Match G0 <= 0.05 mm`, `G1 <= 1.0°`. | Tag `SubDFlatPad` sống xuyên `Thicken + Packing → TopoRef v2`. | Chọn 2 mặt đối diện để `Flatten` → cảnh báo biến dạng; `Knit` còn khe hở → phát `WARN_CAD_MATCH_GAP` đánh dấu tọa độ khe. |
| **`G6` Keep-Out Guard, Wheel Arch & Push-Out** | Pick STL/Tube/Solid (viewport hoặc khiên Sidebar); nhập tâm trục 4 bánh. | `MinClearance = 10 mm`, `IncludeThick = ON`; `OD, W, Bump, Rebound, Steer ±35°`. | Vùng vỏ vi phạm phát sáng đỏ (`[K]`); 4 khối `Wheel Arch` wireframe xanh lơ. | Truy vấn `Unified Keep-Out BVH < 5 ms`; `Auto Push-Out` đẩy đạt `min(dist - t) >= MinClearance`. | Lưu `KeepOutRefs + WheelArchSpecs` trong `.tcproj v3`; gắn Oracle cho `VerifierLoop`. | Vi phạm khoảng hở → `WARN_KEEPOUT_CLEARANCE`; thông số bánh sai → `ERR_INVALID_WHEEL_ARCH_PARAMS`; vỏ bị kẹp 2 phía → `WARN_PUSHOUT_PINCHED`. |
| **`G7` Shrink Wrap & Inspection Strip** | Chạy trên Cage đang mở; Strip toggle độc lập mọi thời điểm trong `SubDEditMode`. | `L0 / L1`, `Smooth ↔ Fit = 0.5`, `HoleExcl = 1.5 mm`, `DraftPull = +Z (2°)`. | LUT 5 dải + HUD `RMS / P95 / Max`; sọc `Zebra`; bản đồ `Draft` Đỏ / Vàng / Xanh. | Tôn trọng tuyệt đối mask `Pin / Free-Pull`; `PG1 Interior RMS <= 0.15 mm`. | `Clear ShrinkWrap` hồi sạch về L0; Strip mutually exclusive với `SheetMetalFoldSimBar`. | Vùng cách scan `> maxDist` giữ nguyên tự do; mặt `< 0°` phát `WARN_DRAFT_UNDERCUT`; đỉnh `Free-Pull` miễn lực hút. |
| **`G8` Thicken, Trim/Split & Fairing Boss** | Open Cage (`Thicken`); Master Shell/Solid + 2D Sketch (`Trim/Split`); Sketch + Fairing Solid (`Boss`). | `t = 2.5 mm`, `SoftBevel (2.5)` mặc định vỏ scan dày (`~3k` faces), `MoldOffset = 0 mm`; `Split Gap = 4.0 mm`; `BossEmbed = +0.4 mm`; Worker nền L4 cho mọi `Solid > 50f` / `Shell > 200f`. | Đỉnh `clamped` tô đỏ; kéo Sketch preview 2D/mesh `< 50 ms`; Worker progress/Cancel; mỗi tấm tô màu riêng + bảng `panelUid` **động theo `SplitPanelsResult::panels`**; badge `OuterSkin Safe`. | Direct `C²` (`-70%` faces, `maxDev <= 0.02 mm`, `EV G¹ <= 0.5°`, 4-pole STEP); ưu tiên đường giải tích `Line/Arc/Circle/Ellipse` (`2.1×` nhanh, `-2.8×` STEP); Master Fillet `10/10` PASS; `0%` `SubDOuterSkin` bị chạm. | `AsyncBRepConvert` (CoW + `generationId`) + Worker L4 Trim/Split + `cachedBrepZ` + `STEP Solid / Shell`. | `clamped > 0` → `WARN_THICKEN_CLAMPED`; BRep lỗi → `ERR_BREP_CONVERT_INVALID`; Sketch cụt/lỗ kín → `ERR_SPLIT_CURVE_INCOMPLETE`; gap lỗi/mất tấm → `ERR_INVALID_GAP / ERR_GAP_TOO_LARGE / ERR_NO_INTERSECTION`; Boss xuyên vỏ → `ERR_BOSS_BREACHED_OUTER_SKIN`. |

---

## 9. Kế hoạch Chia gói Hồ sơ Trực quan Inspire (`INS-SF-01..04`)

Theo các quyết định `Q1..Q6` đã khóa cứng và bộ khuôn mẫu chi tiết 25 Function IDs tại [`SPEC_SURFACE_SUBD_INSPIRE.md`](SPEC_SURFACE_SUBD_INSPIRE.md), giai đoạn `Inspire` sẽ xây dựng đúng **4 gói HTML/spec đối chuẩn** tại thư mục độc lập **`docs/upgrades/mini-cad/inspire-surface/`** (`Q6`), kiểm chứng trên cả 2 theme **`Photo Booth`** & **`Dark Sky`** ở độ phân giải chuẩn **`1366×768`**, tham chiếu nguồn `PowerSurfacingHelp4.pdf` render qua `inspire-venv`, đánh số nguồn tham chiếu từ **`R100+`** để tách hoàn toàn khỏi `R01..R99` của `inspire-solidworks/`:

| Gói Inspire | Phạm vi màn hình, Function IDs & thành phần UI cần đóng băng | Bao phủ Use-Case |
|---|---|---|
| **`INS-SF-01`** — Workspace Shell, Entry Flow, Smart Scan ROI & Auto-Quad (`F01..F06`) | Tab #7 `Surface / Sub-D` trên `CommandManagerBarV2` (đủ **17 nút** `Q1`, đo pixel thực `1,026 px <= 1,366 px`), `DualZoneSidebarPanel` (5 folder với `SurfaceBodies` + biểu tượng Keep-Out Shield), `ModernHeaderBar` Sub-D Context Pill, `Sub-D / Finish / Cancel` + `Convert Settings`, Flyout `Create` (`Offset Wrap +12 mm`), Floating Card `Smart Scan ROI` & `Auto-Quad Wrap`. | `UC1`, `UC2`, `UC3` |
| **`INS-SF-02`** — Sub-D Modeling, Topology Ops, Crease, Symmetry & Hybrid Pin/CAD Match (`F01..F08`) | `Edit Cage` + `SubDTriadGizmo` (`Normal / World / Slide [W]` + ô nhập `mm` + `A` Additive ghost + `Shift` Relax + `G` Magnet), `Quad Draw`, `Loop / Knife`, `Bridge / Fill`, `Return Flange (15–25 mm)`, `Crease Brush` (phổ màu + `Auto-Fade Dart Tips`), `Live Symmetry`, Card 3 tab `Flatten / Pin / CAD Match` (`SubDFlatPad`, vùng tím `Pin` vs `Free-Pull`, `G0/G1 Match + Delete & Knit`). | `UC1`, `UC2`, `UC3` |
| **`INS-SF-03`** — Keep-Out Guard & Wheel Arch, Shrink Wrap, Inspection Strip & Event Isolation (`F01..F04`) | Card `Keep-Out Guard` + **`4 Wheel Arch Envelopes` (`Q4`)** + Glow `[K]` + `Auto Push-Out`, Floating Card `Shrink Wrap` (`L0 / L1`, thanh `Smooth ↔ Fit`, bảo toàn `Pin / Free-Pull` & lỗ), thanh **`SurfaceInspectionStrip`** 5 nút Đáy-Giữa (`Box/Smooth [Tab]`, `Heatmap [H]` + HUD `RMS / P95 / Max`, `Zebra [Z]`, `Topo/Thicken [T]`, `Draft Angle` Đỏ/Vàng/Xanh) + Mutual Exclusion với `SheetMetalFoldSimBar`, và Quy tắc Phím tắt / Cách ly Sự kiện LIFO (`0%` xung đột). | `UC1`, `UC2`, `UC3` |
| **`INS-SF-04`** — Diagnostic Thicken, Async Convert, Trim/Split, Fairing Boss, `.tcproj v3` / STEP & DEFER (`F01..F07`) | Card `Diagnostic Thicken` (cảnh báo đỉnh `clamped` đỏ + `Soft Bevel 2.5` mặc định cho scan dày + `Mold Clearance Offset`), tiến trình & cứu hộ `AsyncBRepConvert`, Card `Overbuild & Trim` **`[P5-SPIKE-GATE: PASSED]`** (ưu tiên đường cong giải tích `2.1×` + Worker nền Tầng 4 cho mọi `Solid > 50f` / `Shell > 200f`), Card `Split Panels + Gap (3–5 mm)` + bảng `panelUid` **động theo `SplitPanelsResult::panels`** **`[P5-SPIKE-GATE: PASSED]`**, Card 1-click Hero #17 **`Up-to-Fairing Boss`** (badge `OuterSkin Safe`), hộp thoại `.tcproj v3` (`cachedBrepZ` `Q2`) / `Export STEP (Solid / SurfaceShell)` (`Q3`), và kiểm kê tường minh 6 lệnh `DEFER` Wave 2 trong Command Finder `[S]`. *(Spike `P5` đã **PASS** ngày `2026-12-05` & xác minh SolidWorks — đủ điều kiện mở review & đóng băng `B01` khi User phê duyệt.)* | `UC1`, `UC2`, `UC3` |

---

## 10. Golden Quantitative Benchmark Seed (`GB-SF-01..12`, `GB-SF-UI-01..02` & `GB-SF-NEG-01..06`)

Bản đặc tả định lượng chi tiết (đầu vào hình học, công thức/dung sai, chống false-positive/false-negative và target CTest/Vitest) được quản lý chính thức tại [`GOLDEN_SURFACE_SUBD_BENCHMARKS.md`](../GOLDEN_SURFACE_SUBD_BENCHMARKS.md) và đối chiếu 6 trục tại [`DISCREPANCY_LEDGER_SURFACE_SUBD.md`](../DISCREPANCY_LEDGER_SURFACE_SUBD.md). Tóm lược nhanh `20` bài kiểm thử chuẩn:

### 10.1. 12 Bài Kiểm thử Dương tính (`GB-SF-01..12`) & 2 Bài Kiểm thử UI / Guardrails (`GB-SF-UI-01..02`)

| ID | Bài toán kiểm chuẩn | Chỉ tiêu Đạt (Hard Acceptance Metrics) |
|---|---|---|
| `GB-SF-01` | `UC1`: `PG1_aligned.stl` ROI A (`Lasso` + giữ lỗ bắt ốc) → `Auto-Quad Wrap (500q)` → `Shrink Wrap L1` | `quadRatio == 100%`, `nonManifold == 0`, `creases <= 12`, lỗ giữ nguyên không bị lấp, Quad `< 2.5 s`, `Interior RMS <= 0.15 mm`. |
| `GB-SF-02` | `SubDFastTessellator` trên lưới `1,200` quads (`19.2k` display quads) | Cập nhật đỉnh toàn lưới `< 8 ms` (mục tiêu `< 4 ms`), sai số vị trí so với `Bfr::Evaluate` `<= 1e-6 mm`. |
| `GB-SF-03` | `Crease Brush` dải mở 5 cạnh + `Auto-Fade Dart Tips` → Convert STEP | `dart maxSmoothG1 <= 1.5°`, `maxDev <= 0.02 mm`, `0` 6-pole `.QUASI_UNIFORM_KNOTS.` trong STEP. |
| `GB-SF-04` | `Live Symmetry` trên cage nhiễu trục `±0.35 mm` → Convert Solid | Đỉnh trục `\|x\| <= 1e-6 mm`, tiếp tuyến ngang trục `G¹ <= 0.1°`, `freeEdges == 0`. |
| `GB-SF-05` | `Flatten (SubDFlatPad)` → `Thicken 2.5 mm` → `Hole M8` → kéo mặt cong lân cận `±8 mm` | Độ phẳng `SubDFlatPad <= 0.01 mm`, sau chỉnh dáng lỗ M8 tái tính đúng vị trí với `0` `WARN_MISSING_TOPOREF`. |
| `GB-SF-06` | `UC2/UC3`: Keep-Out + `Auto Push-Out (10 mm, t = 2.5 mm)` & `4 Wheel Arch Envelopes` (`Q4`) | Truy vấn Keep-Out `< 10 ms` (mục tiêu `< 5 ms`); sau Push-Out `min(dist - t) >= 9.95 mm`; sinh 4 khối Wheel Arch `< 15 ms`. |
| `GB-SF-07` | `UC2`: `Up-to-Fairing Boss` (Hero #17, `embed +0.4 mm`) từ tai pát khung vào fairing dày `2.5 mm` | `activeBodies == 1`, `BRepCheck == Valid`, `0%` mặt mang role `SubDOuterSkin` bị sửa đổi hay chia cắt. |
| `GB-SF-08` | `UC3`: Widebody `Pin` dải viền + `Free-Pull` phồng hốc bánh `+60 mm` → `Shrink Wrap L1` | Vùng `Pin` đạt `RMS <= 0.15 mm` bám thân zin; đỉnh vòm `Free-Pull` lệch không quá `\|Δ_apex\| <= 1.0 mm`. |
| `GB-SF-09` | `UC3`: Master Shell `800×400 mm` + `Return Flange 20 mm` + `Overbuild & Trim` + `Split Panels` (khe `4 mm`, kèm vỏ thật `PG1 ROI A/B`) `[P5 PASSED]` | Master ra `3` Solid (khe `4.0000 mm`, Fillet `10/10` cạnh PASS, phồng `+10 mm` giữ `100%` `panelUid`); `PG1 ROI A` `3` Solids / `ROI B` lõm `4` Solids (bảng `panelUid` đọc động), đường giải tích nhanh `2.1×` & STEP nhẹ `2.8×`. |
| `GB-SF-10` | `UC3`: Kiểm chứng `Draft Angle` (`+5° / +1° / -3°`) + `Mold Clearance Offset (-0.3 mm)` | Phân loại Đỏ / Vàng / Xanh chính xác `100%` mặt; bề dày giữ chuẩn `3.00 ± 0.05 mm` và mặt ngoài dịch `-0.30 ± 0.01 mm`. |
| `GB-SF-11` | `.tcproj v3` (`cachedBrepZ` `Q2`) Save → Reload → Edit → Export STEP (`Solid / Shell` `Q3`) + Guardrails | Reload `< 0.5 s` (ngưỡng cứng `< 1.0 s`); STEP round-trip `relVolErr < 1e-6`; `FeatureRegistry == 17`; `MainWindow.cpp == 380`. |
| `GB-SF-12` | WASM Parity (`300q + L0 + Thicken + Solid`) trên Emscripten + `VerifierLoop` | Sai lệch thể tích Desktop vs WASM `\|ΔV\| < 0.01%`, thời gian `< 5 s`, tăng dung lượng `.wasm.br <= +350 KiB`. |
| `GB-SF-UI-01` | Ribbon **17 nút** (`Q1`), Dual-Theme `1366×768`, 5 Folder Sidebar, Command Finder `[S]` & Guardrails | `17/17` SVG duy nhất, `0` double `"▾ ▾"`, rộng `1,026 px <= 1,366 px`, `6/6` lệnh Wave 2 hiện trong `[S]`, `0` vi phạm `check_guardrails.ps1`. |
| `GB-SF-UI-02` | `SurfaceInspectionStrip` Non-Overlap, Mutual Exclusion (`FoldSimBar`) & FPS Budget (`1366×768`) | `0 px²` chồng lấn HUD/Card/ViewCube; tắt `Instant3D` & `FoldSimBar` khi vào `SubDEditMode`; kéo Gizmo `< 16 ms`. |

### 10.2. 6 Bài Kiểm thử Âm tính (`GB-SF-NEG-01..06`)

| ID | Kịch bản Lỗi Cố ý | Hành vi Kỳ vọng Bắt buộc |
|---|---|---|
| `GB-SF-NEG-01` | `Thicken t = 3.0 mm` vào góc cong hẹp `R = 1.2 mm` | Trả về `WARN_THICKEN_CLAMPED`, `clampedVertexIndices` không rỗng, không sinh Solid tự cắt. |
| `GB-SF-NEG-02` | `Up-to-Fairing Boss` trên vỏ cực mỏng `t = 0.5 mm` với `embed = 0.4 mm` vượt quá `0.4 * t` | Chặn cứng với `ERR_BOSS_BREACHED_OUTER_SKIN`, bảo toàn nguyên vẹn `SubDOuterSkin`. |
| `GB-SF-NEG-03` | Kéo đỉnh làm tự cắt lưới Sub-D và nhấn `✓ Finish Sub-D` | Chặn chuyển đổi với `ERR_SUBD_SELF_INTERSECT`, highlight mặt lỗi, giữ nguyên phiên `SubDEditMode`. |
| `GB-SF-NEG-04` | Kiểm thử cách ly sự kiện trong `SubDEditMode` (`4..7`, `Enter`, `Esc`, `MouseMove`, `RMB Drag`, IME) | `0` sự kiện rò sang `Instant3D`, `RepeatLastCommandTracker`, `SolidWorksViewportInteraction`, `8-Way Gesture`; nhấn `Esc` 5 lần không thoát `SubDEditMode`. |
| `GB-SF-NEG-05` | `Overbuild & Trim` / `Split Panels` với đường Sketch 2D cụt, kẹt lỗ kín, vòng không giao hoặc `gap` phi vật lý `[P5 PASSED]` | Chặn cứng với `ERR_SPLIT_CURVE_INCOMPLETE` (tọa độ 3D đầu hở `<= 0.5 mm`), `ERR_INVALID_GAP`, `ERR_GAP_TOO_LARGE`, `ERR_NO_INTERSECTION` (`0` mutation). |
| `GB-SF-NEG-06` | Nhấn `Cancel` / sửa đỉnh giữa lúc `AsyncBRepConvert` đang chạy + kiểm zip-bomb `cachedBrepZ` | `generationId` cũ tự hủy sạch (`INFO_CONVERT_CANCELLED`), `0` data race; payload `> 64 MiB` / sai `cageSha256` bị chặn (`ERR_CACHE_CORRUPT_OR_ZIPBOMB`) và rebuild sạch. |

---

## 11. 6 Quyết định Kiến trúc Đã Được USER Phê duyệt & Khóa cứng (`Q1..Q6 LOCKED` — `2026-12-05`)

Toàn bộ 6 quyết định mở đã được người dùng chốt dứt khoát ngày `2026-12-05` và khóa làm ràng buộc bất biến cho Bước 2 (Spike Headless `P5`), hồ sơ Inspire (`INS-SF-01..04`) và triển khai Wave 1:

| Mã | Quyết định Đã Khóa | Nội dung Phê duyệt Chính thức | Ràng buộc Thực thi & Kiểm chứng |
|---|---|---|---|
| **`Q1`** | **17 Nút Ribbon (`LOCKED`)** | Chọn **17 nút** trên `CommandManagerBarV2` Tab #7 `Surface / Sub-D` (`6 Hero + 3 SplitHero + 8 CompactStack`), tách riêng **`Fairing\nBoss`** (`surf.fairing_boss`) thành nút **Hero #17** trong Nhóm 5 (`Solid & Panels`) để 1-click nhanh cho `UC2`. | Tổng bề rộng đo thực **`1,026 px <= 1,366 px`** (dư **`340 px >= 340 px`**), `17/17` SVG duy nhất, `0` lỗi double `"▾ ▾"` (`GB-SF-UI-01`). |
| **`Q2`** | **`cachedBrepZ` Mặc định (`LOCKED`)** | Bật mặc định **`cachedBrepZ`** trong `.tcproj v3` (kèm kiểm tổng **`cageSha256`** và **zip-bomb guard** tối đa `64 MiB` / tỷ lệ `<= 100×`) để mở file `< 0.5 s`; cung cấp checkbox tắt trong Save Options cho dự án ưu tiên dung lượng nhẹ. | Xác minh reload `< 0.5 s` và chặn payload hỏng/zip-bomb (`GB-SF-11`, `GB-SF-NEG-06`). |
| **`Q3`** | **Xuất STEP Kèm `SurfaceShell` (`LOCKED`)** | Cho phép `Export Part STEP` xuất kèm mặt hở **`BodyKind::SurfaceShell`** (`StepExportOptions::allowSurfaceShells`) kèm **banner cảnh báo rõ ràng (`WARN_STEP_CONTAINS_SURFACE_SHELL`)** và bộ lọc/checkbox **`Solid-only`**. | Khi `Solid-only = ON` chặn mặt hở (`ERR_STEP_SHELL_BLOCKED_SOLID_ONLY`); khi bật Shell vẫn kiểm `TopAbs_SHELL` + `BRepCheck` (`GB-SF-11`). |
| **`Q4`** | **`4 Wheel Arch Envelopes` ở Wave 1 (`LOCKED`)** | Triển khai ngay bộ sinh tham số **`4 Wheel Arch Envelopes`** (`WheelArchEnvelopeBuilder`, `< 200` dòng `.cpp` Layer 1: `OD, W, Bump, Rebound, Steer ±35°`) ngay trong **Wave 1** cho `UC3`. | Chạy `< 15 ms`, gom trực tiếp vào `Unified Keep-Out BVH`, từ chối tham số phi vật lý bằng `ERR_INVALID_WHEEL_ARCH_PARAMS` (`GB-SF-06`). |
| **`Q5`** | **Spike Headless `P5` (`LOCKED · PASSED 2026-12-05`)** | **Spike Headless `P5`** (`OcctSurfaceTrimSplitOps`: `Overbuild & Trim` + `Split Panels + Gap 4 mm` trên Master `800×400` và vỏ thật `PG1` `3,082f / 2,582f`) đã **100% PASS** (`SurfaceTrimSplitP5Test` CTest `#137`, `23/23` ca đối kháng `[P5-5]`, `7/7` file `.step` mở sạch trên SolidWorks). | Đóng cổng **`[P5-SPIKE-GATE: PASSED]`** & cập nhật đủ 4 phát hiện thực nghiệm vào `INS-SF-04/F03..F04` (`GB-SF-09`, `GB-SF-NEG-05`). |
| **`Q6`** | **Thư mục `inspire-surface/` & Nguồn `R100+` (`LOCKED`)** | Đặt toàn bộ hồ sơ trực quan Inspire (`INS-SF-01..04`, `APPROVALS.md`, `sources/`, `views/`) trong thư mục độc lập **`docs/upgrades/mini-cad/inspire-surface/`** và đánh số nguồn `PowerSurfacingHelp4.pdf` + tài liệu bổ sung từ **`R100+`** (tách hoàn toàn khỏi `R01..R99` của `inspire-solidworks/`). | Dùng `inspire-venv` render PDF + khóa SHA-256 `R100+`, đo benchmark FPS VTK `Zebra + Draft + Keep-Out` trên `1366×768` (`GB-SF-UI-02`). |
