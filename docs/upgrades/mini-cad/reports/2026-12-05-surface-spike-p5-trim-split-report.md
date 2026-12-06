# Báo cáo Thực nghiệm Spike Headless P5 (`[P5-SPIKE-GATE]`): `OcctSurfaceTrimSplitOps` (`Overbuild & Trim` + `Split Panels + Gap 4 mm` + `panelUid`) trên OCCT 7.9.0

- **Ngày thực hiện:** `2026-12-05`
- **Cổng kiểm chứng:** `[P5-SPIKE-GATE]` (`Q5`, trước khi đóng băng hồ sơ UI `INS-SF-04/F03` & `INS-SF-04/F04`)
- **Chuẩn đối chiếu:** [`SPEC_SURFACE_SUBD_INSPIRE.md`](../specs/SPEC_SURFACE_SUBD_INSPIRE.md) (`INS-SF-04/F03`, `INS-SF-04/F04`), [`GOLDEN_SURFACE_SUBD_BENCHMARKS.md`](../GOLDEN_SURFACE_SUBD_BENCHMARKS.md) (`GB-SF-09`, `GB-SF-NEG-05`), [`2026-12-04-surface-poc-p1-p4-report.md`](2026-12-04-surface-poc-p1-p4-report.md)
- **Phạm vi:** 100% Headless Layer 2 (`libs/TubeCAD.SurfaceBRep/`, thuần C++17 + Eigen3 + OCCT 7.9.0; `0%` Qt, `0%` VTK, `0` sửa UI/Viewer/`MainWindow.cpp`)
- **Build & Log gốc:** MSVC x64 Release trên `out/vscode-build` — log đầy đủ tại [`p5_spike_run.log`](../../../../debug_output/surface-poc-p5/p5_spike_run.log) và [`guardrails_p5.log`](../../../../debug_output/surface-poc-p5/guardrails_p5.log)

---

## 1. Tóm tắt Điều hành & Xác minh Bất biến Kiến trúc

Toàn bộ Spike Headless **P5 (`[P5-SPIKE-GATE]`)** đã được thiết kế, implement production-ready trong `libs/TubeCAD.SurfaceBRep/` và kiểm chứng TDD tự động (`SurfaceTrimSplitP5Test` **100% PASS**) trên cả mẫu cong chuẩn `800 × 400 mm` (`SurfaceShell` hở & `Solid` đặc `t = 3.0 mm`) lẫn **2 vỏ thật xe máy `PG1`** (`poc_pg1_fairing.step` `3,082` faces ROI A và `poc_pg1_fairing_roiB.step` `2,582` faces ROI B).

### Bất biến Kiến trúc & Hồi quy (Fresh Evidence)

| Bất biến / Target Kiểm thử | Yêu cầu | Kết quả đo tươi | Trạng thái |
|---|---|---|---|
| `src/app/MainWindow.cpp` | `== 380` dòng, không chỉnh sửa | **`380` dòng** (`0` thay đổi UI/Qt/VTK) | **PASS** |
| `check_guardrails.ps1` | `0` vi phạm, `0` tăng `oversizedFileRatchet` | **PASS: `0` vi phạm / `997` file C++**, `32` ratchet giữ nguyên | **PASS** |
| Giới hạn file mới `TubeCAD.SurfaceBRep` | `.h <= 220`, `.cpp <= 550`, `0%` Qt/VTK | Max `.h` = **`157`**, max `.cpp` = **`490`**, `AUTOMOC OFF` | **PASS** |
| Cấm `CompBezierSurfacesToBSplineSurface` 3 tham số | `0` lời gọi | **`0`** lời gọi (chỉ có 1 dòng comment nhắc cấm) | **PASS** |
| `SurfaceTrimSplitP5Test` (CTest `#137`) | `100%` PASS (`[P5-1]..[P5-5]`) | **PASS (`527.50 s`)** — gồm `23/23` kiểm thử đối kháng `[P5-5]`, assert Release bật `/UNDEBUG` | **PASS** |
| Regression `SurfacePocP1/P2/P3` + `ArchitectureGuardrailsTest` | `4/4` PASS | **4/4 PASS** (`19.81 s`, `1.89 s`, `0.33 s`, `11.17 s`) | **PASS** |

### Danh mục Module Layer 2 Đã Implement (`libs/TubeCAD.SurfaceBRep/`)

| File | Số dòng | Giới hạn | Trách nhiệm |
|---|---:|---:|---|
| [`OcctSurfaceTrimSplitOps.h`](../../../../libs/TubeCAD.SurfaceBRep/include/TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h) | 157 | 220 | API công khai Layer 2 (`ProjectionPlaneFrame`, `trimByProjectedSketch`, `splitPanelsWithGap`, `matchPanelUids`) |
| [`OcctFootprintValidator.h`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctFootprintValidator.h) / [`.cpp`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctFootprintValidator.cpp) | 108 / 490 | 220 / 550 | Chiếu lưới 2D footprint tăng tốc lưới đều, kiểm lỗ trong không xuyên vách (24-ray + best-first grid escape), nâng chính xác tọa độ 3D đầu mút cụt |
| [`OcctSketchCurveValidator.cpp`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctSketchCurveValidator.cpp) | 485 | 550 | Kiểm kín/vắt xuyên biên (`ERR_SPLIT_CURVE_INCOMPLETE`), nối dây L-junction/collinear (`chainEndToEndSplitCurves`), nhận diện giải tích `Circle/Ellipse` có kiểm bước góc & khóa chống dao động Runge cho spline |
| [`OcctCutStripBuilder.h`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctCutStripBuilder.h) / [`.cpp`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctCutStripBuilder.cpp) | 68 / 487 | 220 / 550 | Dựng dải khe 2D `±gap/2` (`Round`/`Miter`), rút đầu nhánh T theo chiều dài cung tích lũy (an toàn cho polyline dày `1 mm`), 2D Boolean Fuse + `ShapeUpgrade_UnifySameDomain`, đùn lăng trụ/mặt cắt 3D |
| [`OcctSeamGapMeasurer.cpp`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctSeamGapMeasurer.cpp) | 394 | 550 | Đo khe thực 3D giữa mọi cặp vách khe đối diện (Solid & Shell), hỗ trợ dịch theo đường sinh `projDir` cho mặt phẳng chiếu nghiêng / sườn vỏ dốc `> 37°` |
| [`PanelUidMatcher.h`](../../../../libs/TubeCAD.SurfaceBRep/src/PanelUidMatcher.h) / [`.cpp`](../../../../libs/TubeCAD.SurfaceBRep/src/PanelUidMatcher.cpp) | 63 / 368 | 220 / 550 | Chữ ký `(normalizedCentroid, normalizedArea)`, độ rộng tấm nhỏ nhất theo bao lồi xoay 2D (convex hull calipers), gán tối ưu Hungary $M \times N$ an toàn `NaN/Inf` + thứ tự không gian xác định cho tấm mới |
| [`OcctTrimSplitCommon.h`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctTrimSplitCommon.h) / [`.cpp`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctTrimSplitCommon.cpp) | 50 / 416 | 220 / 550 | Tách thành phần liên thông `TopoDS_Shell`, truy vết `Modified()` & ánh xạ lại qua `ShapeFix_Shape::Context()`, khử nút thừa không làm biến đổi cạnh chia sẻ của `targetShape` |
| [`OcctSurfaceTrimSplitOps.cpp`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctSurfaceTrimSplitOps.cpp) | 359 | 550 | Thực thi `trimByProjectedSketch` (`Solid` & `Shell`, `Forward`/`Bidirectional`/`CustomDir`, chọn từng vòng kín riêng lẻ, chặn vòng bao trùm không giao) |
| [`OcctSurfaceSplitPanelsOps.cpp`](../../../../libs/TubeCAD.SurfaceBRep/src/OcctSurfaceSplitPanelsOps.cpp) | 395 | 550 | Thực thi `splitPanelsWithGap` (`Solid` & `Shell`, mặt phẳng dải trực giao cho `CustomDir` nghiêng, kiểm 2 phía sống sót phát hiện tấm biến mất, lọc sliver `< 0.01 mm²`) |

---

## 2. Kết quả Đo Thực nghiệm Định lượng (OCCT 7.9.0 Release, `SetRunParallel(true)`)

### 2.1. `[P5-1]` & `[P5-2]` — Master Cong `800 × 400 mm` (`SubDCage` + `Thicken 3.0 mm` + `OcctPatchBridge Normal`)

| Kịch bản Kiểm thử | Đầu vào (`Faces`) | Kết quả (`Faces / Panels`) | `BRepCheck` | Khe thực `min / mean / max` (mm) | Thời gian (ms) | Ghi chú |
|---|---:|---|---:|---|---:|---|
| `[P5-1A]` `Shell` Closed-Oval Trim | `1` (`SurfaceShell`) | `1` face (`1` cut edge) | **Valid** | N/A | **337.4** | Giữ phần trong vòng elip `640 × 300 mm` |
| `[P5-1B]` `Shell` Open-Curve Trim | `1` (`SurfaceShell`) | `1` face (`kept=1, disc=1`) | **Valid** | N/A | **83.7** | Cắt đường hở vắt biên + điểm chọn 3D |
| `[P5-1C]` `Solid` Closed-Oval Trim | `62` (`Solid t=3.0 mm`) | `7` faces (`10` cut edges, `minArea=1408.9 mm²`) | **Valid** | N/A | **1,002.3** | **Fillet `R=0.8 mm` trên `10/10` cạnh cắt: PASS** (`faultyContours=0`, `faultyVertices=0`, `V=454,918 mm³`) |
| `[P5-1D]` `Solid` `Forward` & `CustomDir` Cutout | `62` (`Solid`) | Valid (`RemoveSelected`, exact rounded-rect) | **Valid** | N/A | **1,763.1 / 1,445.1** | Xác minh cả hướng `+normal` và hướng chiếu nghiêng `(0.12, 0.05, 1)` với 0 biến dạng Runge |
| `[P5-1E]` `Solid` Open-Curve Trim | `62` (`Solid`) | `36` faces (`8` cut edges) | **Valid** | N/A | **879.7** | `BRepAlgoAPI_Splitter` trên `TopoDS_Solid` |
| `[P5-2A]` `Shell` T-Split (`gap = 4.00 mm`) | `1` (`SurfaceShell`) | **`3` `TopoDS_Shell`** | **3/3 Valid** | **`4.0000 / 4.0000 / 4.0000`** (`3` cặp) | **326.8** | Hoạt động đồng nhất trên mặt hở `SurfaceShell` |
| `[P5-2B]` `Solid` T-Split gốc (`gap = 4.00 mm`) | `62` (`Solid t=3.0 mm`) | **`3` `TopoDS_Solid`** (`21/36/21` faces, `0` sliver) | **3/3 Valid** | **`4.0000 / 4.0000 / 4.0000`** (`3` cặp) | **2,334.9** | `uid = 1, 2, 3`, `minFaceArea >= 0.01 mm²` |
| `[P5-2C]` `Solid` Phồng giữa **`+10.0 mm`** → Rebuild T-Split | `62` (`Solid` mới) | **`3` `TopoDS_Solid`** | **3/3 Valid** | **`4.0000 / 4.0000 / 4.0000`** (`3` cặp) | **1,936.8** | **`3/3` `panelUid` khớp 100%** (`1→1, 2→2, 3→3`) đúng từng góc phần tư |
| `[P5-2D]` `Solid` Đường gãy chữ Z (`Round`) + Nhánh T xiên (hở `0.25 mm`) | `62` (`Solid`) | **`3` `TopoDS_Solid`** | **3/3 Valid** | **`4.0000 / 4.0000 / 4.0000`** (`3` cặp) | **2,217.1** | Xác minh `BRepOffsetAPI_MakeOffset(GeomAbs_Arc)` & auto-snap nút T |

### 2.2. `[P5-3]` — Vỏ Thật Xe Máy `PG1` (~3,082 Face ROI A & ~2,582 Face ROI B)

| Vỏ Thật `PG1` | Phép toán (`fuzzyTol = 1e-3 mm`) | Faces (Vào → Ra) | Số tấm | `BRepCheck` | Slivers (`< 0.01 mm²`) | Khe đo `min / mean / max` (mm) | Thời gian (ms) |
|---|---|---:|---:|---:|---:|---|---:|
| **PG1 ROI A** (`poc_pg1_fairing.step`, `3,082` faces) | **`Overbuild & Trim`** (vòng elip kín mượt) | `3,082 → 1,426` (`121` cut edges) | `1` Solid | **Valid** | `0` mảnh rời | N/A | **51,748.1** (`51.7 s`) |
| **PG1 ROI A** (`3,082` faces) | **`Split Panels` T-Junction (`gap = 4.00 mm`)** | `1,020 + 1,431 + 689` faces | **`3` Solids** | **3/3 Valid** | **`0`** | **`4.0000 / 4.0000 / 4.0000`** (`3` cặp) | **84,019.5** (`84.0 s`) |
| **PG1 ROI B** (`poc_pg1_fairing_roiB.step`, `2,582` faces) | **`Overbuild & Trim`** (vòng elip kín mượt) | `2,582 → 269` (`24` cut edges) | `1` Solid | **Valid** | `0` mảnh rời (`minFaceArea = 0.0171 mm²`) | N/A | **29,384.3** (`29.4 s`) |
| **PG1 ROI B** (`2,582` faces) | **`Split Panels` T-Junction (`gap = 4.00 mm`)** | `102 + 1,994 + 492 + 40` faces | **`4` Solids*** | **4/4 Valid** | **`0`** | **`4.0000 / 4.0000 / 4.0000`** (`4` cặp) | **77,236.5** (`77.2 s`) |

> *Ghi chú PG1 ROI B (`4` tấm): Vỏ phải `ROI B` có hình dạng lõm chữ C quanh khoang động cơ nên đường cắt ngang đi qua tâm hình hộp cắt tự nhiên thành **4** thân độc lập hợp lệ (tất cả 4 thân đều có diện tích `1,235 .. 32,991 mm²`, `BRepCheck == Valid`, khe chuẩn `4.0000 mm` ở cả 4 cặp vách đối diện).*

#### Khảo sát Thẳng thắn `BRepFilletAPI_MakeFillet` trên Cạnh Cắt Mới của `PG1` Sau `Overbuild & Trim`

- **PG1 ROI A (`1,426` faces, `121` cạnh cắt mới):**
  - `R = 0.8 mm`: `isDone = 1`, `faultyContours = 0`, `faultyVertices = 0` (`3,855 ms`), nhưng `BRepCheck_Analyzer` trả `valid = 0` (khác hẳn Gate 6B trên viền scan thô vốn fail cứng `isDone = 0`, `faultyVertices = 2` / `ChFiDS_TwistedSurface`). Nguyên nhân gốc: có 1 mảnh cắt lướt góc patch `minFaceArea = 0.0007 mm²` trên lưới NURBS dày của PG1 gây cảnh báo dung sai cạnh sau fillet.
  - `R = 0.5 mm`: `isDone = 0`, `faultyVertices = 1` (`2,549 ms`).
- **PG1 ROI B (`269` faces, `24` cạnh cắt mới, `minFaceArea = 0.0171 mm²`):**
  - `R = 0.8 mm`: `isDone = 1`, `faultyContours = 0`, `faultyVertices = 0` (`905 ms`), `BRepCheck_Analyzer` trả `valid = 0`.
  - `R = 0.5 mm`: `isDone = 1`, `faultyContours = 0`, `faultyVertices = 0` (`823 ms`), `BRepCheck_Analyzer` trả `valid = 0`.
- **Kết luận Fillet thực nghiệm:** Trên Master vỏ thiết kế sạch (`62 → 7` faces), `Overbuild & Trim` cho phép Fillet `R = 0.8 mm` **PASS 100% (`BRepCheck == Valid`)**. Trên vỏ scan mật độ rất dày (`~3,000` faces), `Overbuild & Trim` loại bỏ lỗi sập hình học `ChFiDS_TwistedSurface`, nhưng viền bo `Soft Bevel / Rounded` từ `SubDCageThickener` vẫn nên giữ làm lựa chọn bo mép mặc định tin cậy 100% cho vỏ scan dày.

### 2.3. `[P5-4]` — Kiểm thử Âm tính / Red-Team (`GB-SF-NEG-05`)

| Case | Đầu vào Cố tình Lỗi | Mã lỗi trả về | Tọa độ đầu cụt 3D / Kết quả | Mutation |
|---|---|---|---|---|
| `4A` Đường cắt cụt 60% chiều rộng (2 đầu lơ lửng `[-240, +240]`) | `Trim` & `Split` trên Master `800×400` | **`ERR_SPLIT_CURVE_INCOMPLETE`** | `2` điểm: `(-240.00, 0.00, 22.36)` & `(240.00, 0.00, 22.36)` (sai lệch UV `0.000 mm <= 0.5 mm`) | **`0`** |
| `4B` Đường cắt cụt 1 đầu (`[-410, +80]`) | `Split` | **`ERR_SPLIT_CURVE_INCOMPLETE`** | `1` điểm: `(80.00, 0.00, 32.16)` (khớp chính xác bề mặt vỏ `<= 0.5 mm`) | **`0`** |
| `4C` Nút giao chữ T có nhánh đứng cụt tại `(0, +120)` | `Split` | **`ERR_SPLIT_CURVE_INCOMPLETE`** | `1` điểm: `(0.00, 120.00, 22.33)` | **`0`** |
| `4D` `panelGapMm ∈ {0.0, -2.0, NaN, +Inf, 250.0}` | `Split` | **`ERR_INVALID_GAP`** | Chặn sạch, `0` crash | **`0`** |
| `4D` `panelGapMm = 15.0 mm` sát biên `15 mm` (`>= 0.5 * minExtent`) | `Split` | **`ERR_GAP_TOO_LARGE`** | Chặn sạch khi 1 tấm bị thu hẹp quá mức | **`0`** |
| `4E` Đối chứng dương (kéo dài vượt biên `+5 mm`, `gap = 4.0 mm`) | `Split` (`[-405, +405]`) | **PASS (`ok = 1`)** | `2` Solids hợp lệ, khe `4.0000 / 4.0000 / 4.0000 mm` | Hợp lệ |
| `4F` `matchPanelUids` (thêm tấm mới / xóa tấm / đảo thứ tự) | Unit test trực tiếp | **PASS** | Giữ `100%` UID tấm cũ, cấp UID mới duy nhất cho tấm phát sinh | Hợp lệ |

### 2.4. `[P5-5]` — Bộ Kiểm Toán Đối Kháng & Gia Cố Edge-Case (`23/23` PASS)

Sau vòng phản biện sâu, đã bổ sung và vượt qua **23/23** ca kiểm thử đối kháng trực tiếp trong `SurfaceTrimSplitP5Test`:
- **`A1–A2` (`CustomDir` nghiêng `30°` trên Solid & Shell):** Chiếu đường chia sang mặt phẳng dải trực giao `stripPlane ⊥ projDir` → khe 3D thực đạt **`4.0000 / 4.0000 / 4.0000 mm`** (khắc phục lỗi co khe `4·cos(30°) = 3.464 mm`).
- **`B`, `C`, `I6`, `I6b` (Tấm biến mất & dải chéo hẹp `45°`):** Kiểm 2 phía sống sót trước cắt + độ rộng nhỏ nhất bao lồi xoay 2D (convex hull calipers) chặn cứng **`ERR_GAP_TOO_LARGE`** cho 2 đường song song sát nhau (`3 mm < gap 4 mm`), đường sát biên nuốt mất dải ngoài (`1.5 mm`), và dải chéo `45°` rộng `6 mm < 2×8 mm`.
- **`D1–D2`, `E` (Nút chữ L nối đầu-đầu `Round`/`Miter` & nhánh T cong dày `1 mm`):** Gộp dây nối đầu-đầu `chainEndToEndSplitCurves` + rút nhánh T theo chiều dài cung tích lũy → góc ngoài bo tròn chuẩn (`minDistFromCorner = 2.0000 mm`), không còn khuyết góc `0 mm`.
- **`F1–F3` (Độ trung thực hình học `12-gon`, vòng tròn cắt dây cung `270°`, hình chữ nhật bo góc):** Khóa điều kiện nhận diện giải tích (`>= 24` đỉnh, bước góc `<= 15.5°`, quét kín `2π`) + kiểm tỷ lệ bước đoạn & sai lệch trung điểm spline → `12-gon` sai số thể tích `0.00%`, chữ nhật bo góc độ vồng cạnh thẳng **`7.1 × 10⁻¹⁵ mm`** (khắc phục dao động Runge `+2.95 mm`).
- **`G`, `H1–H3` (`Forward` đồng phẳng mặt đáy, vòng bao trùm toàn bộ thân, chọn/xóa 1 trong 2 vòng kín rời nhau):** Đều PASS chuẩn (`ERR_NO_INTERSECTION` khi vòng không cắt biên; chọn đúng `1` vòng kín theo `selectionPoints3D`).
- **`I1–I5` (Mặt phẳng nghiêng 3D bất kỳ, nút chữ X góc nhọn `15°` → `4` tấm, nắp tròn kín `R=80 mm` khe `4 mm`, đầu mút kẹt trong lỗ bắt ốc `R=30 mm` vs vịnh lõm hở góc `22.5°`):** Đo khe dịch theo đường sinh `projDir` trả chuẩn **`4.0000 mm`** trên mặt nghiêng; tìm đường thoát 2D không xuyên vách phân biệt chính xác lỗ kín (`ERR_SPLIT_CURVE_INCOMPLETE`) với vịnh lõm mở (`PASS`).
- **`J1–J2` (An toàn `NaN` trong bộ giải Hungary & thứ tự không gian xác định cho nhiều tấm mới):** Không còn vòng lặp vô tận khi chữ ký chứa `NaN`, và thứ tự gán UID tấm mới bất biến theo thứ tự duyệt OCCT.

---

## 3. Kiểm chứng File `.step` Xuất Ra (Sẵn sàng Mở Kiểm trên SolidWorks)

Tất cả file `.step` trong `debug_output/surface-poc-p5/` đã được xuất ở đơn vị chuẩn `MM` (`AP214`), đọc lại bằng `STEPControl_Reader` với `BRepCheck_Analyzer == Valid`, `relVolErr < 1e-10` và **`0` cạnh 6-pole `.QUASI_UNIFORM_KNOTS.` (`(4,1,1,4)`)**:

| File `.step` (`debug_output/surface-poc-p5/`) | Dung lượng (Bytes) | Re-import `BRepCheck` | `relVolErr` | 6-Pole Edge `.QUASI_UNIFORM_KNOTS.` | Multi-span Curve / Surf Quasi* |
|---|---:|---|---:|---:|---:|
| [`p5_master_800x400_overbuild_trim_fillet.step`](../../../../debug_output/surface-poc-p5/p5_master_800x400_overbuild_trim_fillet.step) | `400,388` | **Valid** | `2.72e-12` | **`0`** | `0` / `2` |
| [`p5_master_800x400_split_3panels_gap4mm.step`](../../../../debug_output/surface-poc-p5/p5_master_800x400_split_3panels_gap4mm.step) | `668,986` | **Valid** | `0.00e+00` | **`0`** | `0` / `10` |
| [`p5_master_800x400_bulged10mm_split_3panels.step`](../../../../debug_output/surface-poc-p5/p5_master_800x400_bulged10mm_split_3panels.step) | `699,941` | **Valid** | `0.00e+00` | **`0`** | `0` / `10` |
| [`p5_pg1_overbuild_trim.step`](../../../../debug_output/surface-poc-p5/p5_pg1_overbuild_trim.step) | `15,325,087` | **Valid** | `0.00e+00` | **`0`** | `7` / `142` |
| [`p5_pg1_split_3panels_gap4mm.step`](../../../../debug_output/surface-poc-p5/p5_pg1_split_3panels_gap4mm.step) | `32,278,794` | **Valid** | `0.00e+00` | **`0`** | `7` / `300` |
| [`p5_pg1_roiB_overbuild_trim.step`](../../../../debug_output/surface-poc-p5/p5_pg1_roiB_overbuild_trim.step) | `2,502,952` | **Valid** | `0.00e+00` | **`0`** | `0` / `24` |
| [`p5_pg1_roiB_split_panels_gap4mm.step`](../../../../debug_output/surface-poc-p5/p5_pg1_roiB_split_panels_gap4mm.step) | `27,870,075` | **Valid** | `0.00e+00` | **`0`** | `5` / `244` |

> *Ghi chú minh bạch về cột `Multi-span Curve / Surf Quasi`: `surfQuasi` là các mặt B-Spline `Direct C²` đa nhịp hợp chuẩn (nút nguyên `0, 1, 2, ...`). Trên `PG1 ROI A/B`, `5–7` cạnh `B_SPLINE_CURVE_WITH_KNOTS` có `45..177` nút đều (`curveQuasi`) là các đường cong biên đa nhịp được `BRepLib::BuildCurves3d` tái tạo lại sau vòng đọc `STEPControl_Reader` (KHÔNG phải cạnh lỗi 6-pole `(4,1,1,4)` từ mặt EV; số cạnh 6-pole lỗi bằng **0/7** file).*

---

## 4. Các Phát hiện & Giới hạn OCCT 7.9.0 Cần Cập nhật Trước Khi Đóng băng UI `INS-SF-04`

1. **Hạ ngưỡng kích hoạt Worker nền Tầng 4 từ `> 1,500` faces xuống `> 50` faces (hoặc MỌI `Solid`) cho `INS-SF-04/F03` & `F04`:**
   - Thực nghiệm chứng minh trên OCCT 7.9.0 Release (dù đã bật `SetRunParallel(true)`):
     * `Master Solid` (`62` faces): Trim **`1.00 s`** (`1,002.3 ms`), Split 3 tấm **`2.33 s`** (`2,334.9 ms`) — đã vượt ngân sách mượt UI `200 ms`.
     * `PG1 ROI B` (`2,582` faces): Trim **`29.4 s`** (`29,384.3 ms`), Split **`77.2 s`** (`77,236.5 ms`).
     * `PG1 ROI A` (`3,082` faces): Trim **`51.7 s`** (`51,748.1 ms`), Split **`84.0 s`** (`84,019.5 ms`).
   - **Cập nhật bắt buộc vào `INS-SF-04`:** Khi kéo/sửa Sketch 2D chỉ hiển thị **preview 2D/mesh nhanh (`< 50 ms`)**; khi bấm `✓ Apply` luôn đẩy `trimByProjectedSketch` / `splitPanelsWithGap` sang **worker nền có thanh tiến trình & nút `Cancel`** với mọi `Solid` (hoặc `Shell > 200` faces).
2. **Ưu tiên truyền đường cong giải tích (`Line / Arc / Circle / Ellipse`) từ Sketch 2D vào `OcctCutStripBuilder`:**
   - Khi nâng cấp vòng kín elip từ `48`-pole `GeomAPI_Interpolate` sang `Geom_Ellipse` giải tích, tốc độ cắt Master tăng **~2.1×** (`2.09 s → 1.00 s`), dung lượng STEP giảm **2.8×** (`1.14 MB → 400 KB`), và tốc độ cắt `PG1 ROI A` giảm từ `77.4 s → 51.7 s`.
3. **Không giả định cứng `N_panels == N_curves + 1` trên UI `INS-SF-04/F04`:**
   - Trên vỏ lõm thực tế như `PG1 ROI B`, `2` đường cắt chữ T tách ra **4** tấm hợp lệ thay vì `3`. Bảng danh sách tấm `panelUid` trên Floating Card phải đọc động đúng danh sách trả về từ `SplitPanelsResult::panels` (bộ khớp Hungary đã hỗ trợ đầy đủ mọi trường hợp thêm/bớt/đổi số lượng tấm).
4. **Cơ chế đo khe & kiểm mặt cắt lướt nhỏ trên vỏ scan dày:**
   - Với các vách khe dạng dải cong mảnh `2.5 mm` trải dài `80 mm` theo Z như `PG1`, lấy mẫu UV lưới thô dễ lọt ra ngoài mặt; lấy mẫu tâm tam giác từ triangulation nội bộ kết hợp `BRepExtrema_DistShapeShape` đảm bảo đo đúng `100%` các cặp vách đối diện (`4.0000 ± 0.0000 mm`).
   - Khi đường cắt `Overbuild & Trim` sượt qua góc một patch NURBS trên vỏ scan `~3,000` faces, OCCT có thể sinh 1 mặt biên nội bộ rất nhỏ (`0.0007 mm²` trên ROI A dù không phải mảnh rắn rời). Dù khối vẫn `BRepCheck == Valid` và xuất STEP chuẩn, đây là nguyên nhân khiến `BRepFilletAPI_MakeFillet` hậu kỳ trên vỏ scan dày trả `isDone = 1` nhưng `BRepCheck = 0`. Do đó `INS-SF-04` nên hướng dẫn kỹ sư dùng `Soft Bevel / Rounded` của `SubDCageThickener` cho vỏ scan dày, và dành OCCT Fillet cạnh cắt cho vỏ Master sạch hoặc sau khi chạy `ShapeFix`.
5. **Tối ưu hiệu năng Wave 1/2 (tùy chọn sau Inspire):**
   - Với vỏ `> 2,000` faces, `BRepAlgoAPI_Cut` mất `50–85 s` chủ yếu vì `BOPAlgo_PaveFiller` tái phân loại cả ~2,900 mặt không chạm dao cắt. Ở Wave 2 có thể tăng tốc `5–10×` bằng chiến lược cắt cục bộ chỉ nhóm face giao AABB dao cắt + khâu lại (`Sewing`).

---

## 5. Kết luận Gate `[P5-SPIKE-GATE]`

- **Trạng thái:** **PASSED — ĐỦ ĐIỀU KIỆN ĐÓNG BĂNG UI `INS-SF-04` (kèm 4 cập nhật thực nghiệm ở Mục 4).**
- Người dùng có thể mở trực tiếp 7 file `.step` trong [`debug_output/surface-poc-p5/`](../../../../debug_output/surface-poc-p5/) trên SolidWorks để kiểm tra trực quan bề mặt cắt, fillet `R = 0.8 mm`, nút giao chữ T khe `4.00 mm`, và tính nhất quán trên vỏ thật `PG1`.
