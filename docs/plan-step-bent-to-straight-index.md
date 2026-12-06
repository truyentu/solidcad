# STEP Bent Tube → Straight OD + YBC Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** TubeCAD import một file STEP ống tròn đã uốn (notch/cope hai đầu, cut trên thân, không cần metadata SolidWorks) rồi xuất dữ liệu uốn YBC tương thích baseline `readstep` cùng mặt ngoài ống thẳng dạng analytic trimmed surface giữ đúng vị trí `s`/`theta` của mọi biên cắt, và hiển thị cả hai hình trong viewer.

**Architecture:** Một `TubeReferenceModel` duy nhất được dựng từ B-Rep: face được gom thành đoạn vật lý, nối thành chain A→B, gắn datum dọc và datum góc từ bend đầu. Từ model đó tách hai nhánh đọc cùng frame: nhánh YBC giữ convention baseline `readstep`, nhánh laser map biên OD sang `(s, theta)` rồi dựng mặt trụ analytic. Bốn lỗi P0 trong code hiện có được sửa trước ở M0 vì chúng làm trái spec.

**Tech Stack:** C++17, OpenCASCADE 7.9, Qt6, VTK, CMake, Windows/MSVC, cấu hình Release.

**Spec:** [spec-step-bent-to-straight-index.md](spec-step-bent-to-straight-index.md) và 6 file thành phần (01-scope, 02-architecture, 03-datum-mapping, 04-output-validation, 05-ui-viewer, 06-tests-milestones).

**Các file plan:**

| Milestone | Task | File |
|---|---|---|
| M0 — Sửa nền tảng (P0) | 1–6 | [m0-preconditions](plan-step-bent-to-straight-m0-preconditions.md) |
| M1 — Reference model + YBC | 7–12 | [m1-reference](plan-step-bent-to-straight-m1-reference.md) |
| M2 — OD boundary | 13–14 | [m2-boundary](plan-step-bent-to-straight-m2-boundary.md) |
| M3 — Straight OD surface | 15–17 | [m3-surface](plan-step-bent-to-straight-m3-surface.md) |
| M4 + M5 — Viewer, validation | 18–26 | [m4-m5-viewer-validation](plan-step-bent-to-straight-m4-m5-viewer-validation.md) |

---

## Global Constraints

- **Không sửa** project tham khảo tại `C:/Users/brand/source/repos/readstep`. Chỉ đọc.
- **Không gọi** `readstep.exe` làm runtime dependency. **Không đọc/ghi** `%AppData%/G60BMT`.
- **YBC convention giữ nguyên baseline** (`readstep.cpp:4460-4495`): `Y` = chiều dài đoạn thẳng trước bend; `B` = bend angle độ, luôn dương; `C` = plane rotation tới bend kế tiếp **sau** bước shift `C[i] = C[i+1]` với hàng cuối `C = 0`; `Larc = CLR * B(rad)`; `Radius` = CLR. Hàng cuối chỉ chứa đoạn thẳng (`B=0, C=0, Larc=0`). Làm tròn 2 chữ số **chỉ tại ranh giới export**.
- **Ngân sách sai số YBC độc lập với ngân sách hình học.** Ngưỡng `0.05 mm` không bao giờ áp cho `Y/B/C/Larc/Radius/Lsum`. Không tính lại `Larc`/`Lsum` từ field đã làm tròn rồi so với raw.
- **Tolerance profile** (Spec 04 §7): ghép endpoint `0.01 mm`; tangent/frame tại junction `0.01°`; chord error khi sampling `0.01 mm`; max boundary deviation sau mapping và sau STEP re-import `0.05 mm`; clocking trên fixture có expected frame `0.05°`. Tất cả phải đặt tên và ghi vào report.
- **Laser output chỉ mặt ngoài OD.** Không ID, không wall thickness, không solid trong MVP.
- **Không đưa** SolidWorks payload types (`explicitNotchLoops`, `explicitCutExtrudes`, `AutoNotch_*`, `tube_metadata.json`) vào production contract. Add-in chỉ là fixture/debug oracle.
- **Test harness:** macro thủ công theo `tests/Unit/test_straight_notched_export.cpp` (`EXPECT_TRUE/EXPECT_EQ/EXPECT_NEAR/EXPECT_GT`, trả `1` khi fail). Dự án **không dùng gtest**. Mỗi test mới phải được thêm vào `tests/CMakeLists.txt` **và** được gọi thật trong `main()` — hàm test tồn tại nhưng không được gọi không tính là coverage.
- **Convert không ghi file.** Chỉ `Export *` mới ghi. Không ghi đè input STEP. Output trùng tên phải hỏi user.
- Mọi feature không nhận diện hoặc không map được đầy đủ → `laserExportEligible = false`. `legacyBuilderCamSafe` chỉ là diagnostic, không mở khóa export.

---

## Review Focus

Năm lớp input mà spec hàm ý nhưng dễ bị bỏ sót, xếp theo khả năng gây lỗi thực tế. Mỗi dòng đã được gán test vào task sở hữu code.

1. **STEP dùng đơn vị inch thay vì mm** — mọi kích thước sai hệ số 25.4 mà hình học vẫn hợp lệ, không có triệu chứng nào ngoài số đo. Test thuộc **Task 7** (`StepUnitNormalizer`): cùng một part xuất ở mm và inch phải cho `outerRadiusMm`/`nominalLengthMm` trùng trong `0.01 mm`.
2. **Cutter cylinder có bán kính trùng OD của ống** — chọn sai nhóm OD thì toàn bộ centerline sai. Test thuộc **Task 8** (`StepBendRecognizer`): shape có cylinder lỗ bán kính đúng bằng `R_OD` nhưng trục xuyên tâm → không được nhận là OD face.
3. **Bend đúng 180°** — `signedSweep` mất dấu khi hai endpoint đối nhau; `readstep` phải dùng bộ đếm luân phiên `count180` (`readstep.cpp:4434-4443`). Test thuộc **Task 9** (`StepTubeSegmentGraph`): bend 180° phải cho sweep có dấu xác định từ điểm giữa cung, không suy từ hai endpoint.
4. **Trục torus do OCCT trả về có dấu tùy ý** — cùng một bend có thể ra `n` hoặc `−n`, làm `C` lệch 180°. Test thuộc **Task 11** (`YbcCalculator`): đảo dấu `arcNormal` thủ công trong input → `C` phải không đổi.
5. **Hai nhánh ống nằm gần nhau** — projection "global nearest segment" gán điểm biên sang đoạn sai. Test thuộc **Task 14** (`OdBoundaryMapper`): điểm trên OD của đoạn A, cách đoạn B chỉ `2 mm`, phải map theo provenance face chứ không theo khoảng cách.

---

## File Structure

### Tạo mới

| File | Trách nhiệm |
|---|---|
| `src/core/tube/ToleranceProfile.h/.cpp` | Tất cả ngưỡng có tên, nạp/serialize, không hằng số rải rác |
| `src/core/tube/TubeReferenceTypes.h` | `ReferenceSegment`, `ReferenceBend`, `TubeDatum`, `SourceOdFace`, `SourceBoundaryFeature`, `TubeReferenceModel` |
| `src/core/tube/TubeDatumResolver.h/.cpp` | Chọn đầu A/B, dựng `angularZero` từ extrados bend đầu, tính `allowedOverhangMm` |
| `src/core/import/step/StepUnitNormalizer.h/.cpp` | Chuẩn hóa units → mm, áp placement đúng một lần |
| `src/core/import/step/StepBendRecognizer.h/.cpp` | Cylinder/torus → primitive; phân biệt OD với cutter/ID |
| `src/core/import/step/StepTubeSegmentGraph.h/.cpp` | Gom face → đoạn vật lý; nối chain A→B; phát hiện ambiguity |
| `src/core/tube/YbcCalculator.h/.cpp` | `BendGeometry` chưa làm tròn → hàng YBC theo convention baseline |
| `src/core/tube/YbcCompatibilityExporter.h/.cpp` | Ghi JSON tương thích `CalYBC.json`, làm tròn tại ranh giới |
| `src/core/import/step/OdBoundaryExtractor.h/.cpp` | Thu biên OD thật; loại seam và cạnh chia mặt nội bộ; group thành logical feature |
| `src/core/import/step/OdBoundaryMapper.h/.cpp` | Biên OD → `MaterialPoint` qua pcurve + frame chung |
| `src/core/export/StraightSurfaceService.h/.cpp` | Dựng/validate OD shape trong bộ nhớ; không I/O |
| `src/app/TubeConversionSession.h/.cpp` | Sở hữu source/reference/result + `sessionRevision` |

### Sửa

| File | Thay đổi |
|---|---|
| `src/core/export/DevelopedCenterline.h/.cpp` | `frameAt`/`pointAt` nhận `s` ngoài `[0,L]` trong `allowedOverhangMm` |
| `src/core/export/OuterSurfaceCutTopology.h/.cpp` | Cổng `droppedPointCount`; ba magic number → `ToleranceProfile` |
| `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp` | Bỏ clamp âm thầm ở `:493`; cổng đơn trị theta cho cope |
| `src/core/export/StraightTubeStepWriter.cpp` | Pin schema/units/precision qua `Interface_Static` |
| `src/core/import/step/StepTubeBRepAnalyzer.h/.cpp` | Nhận torus; report chứa segments/bends/datum/provenance |
| `src/core/import/step/StepOnlyTubeUnfolder.h/.cpp` | Trả shape trong bộ nhớ cùng report |
| `src/app/MainWindow.cpp` | Nối Convert vào viewer; tách Export; overlay datum |
| `src/viewer/VTKViewerWidget.h/.cpp` | Overlay centerline/bend/datum; `PreviewTransform` theo bounds |
| `CMakeLists.txt`, `tests/CMakeLists.txt` | Thêm source và test target mới |

### Test

`tests/Unit/` — một file cho mỗi unit ở trên. `tests/fixtures/step-unroll/` chứa bản sao fixture kèm `manifest.json` ghi source/hash/expected. Test **không** phụ thuộc ổ `C:` của máy tác giả hay sự tồn tại tùy chọn của `debug_output`.

---

## Milestones và task index

### M0 — Sửa nền tảng (P0, chặn mọi thứ sau)

Bốn hành vi code hiện có làm trái spec. Sửa trước vì chúng độc lập với model mới và test được bằng synthetic input.

| Task | Nội dung | File plan |
|---|---|---|
| 1 | `ToleranceProfile` + gỡ ba magic number khỏi `OuterSurfaceCutTopology` | [m0](plan-step-bent-to-straight-m0-preconditions.md) |
| 2 | `DevelopedCenterline` overhang extrapolation | m0 |
| 3 | Cổng `droppedPointCount` trong cut classifier | m0 |
| 4 | Bỏ clamp `s` âm thầm trong `seamSafeUvPath` | m0 |
| 5 | Cổng đơn trị theta cho cope path | m0 |
| 6 | Pin schema/units/precision khi ghi STEP | m0 |

### M1 — Reference model + YBC adapter

| Task | Nội dung |
|---|---|
| 7 | `StepUnitNormalizer` — units + placement |
| 8 | `StepBendRecognizer` — primitive, phân biệt OD/cutter/ID |
| 9 | `StepTubeSegmentGraph` — đoạn vật lý, chain A→B, ambiguity |
| 10 | `TubeDatumResolver` — đầu A/B, angular zero, allowedOverhang |
| 11 | `YbcCalculator` — bend geometry → hàng YBC baseline |
| 12 | `YbcCompatibilityExporter` — JSON + rounding tại ranh giới |

### M2 — OD boundary extraction

| Task | Nội dung |
|---|---|
| 13 | `OdBoundaryExtractor` — biên thật, loại seam, group logical feature |
| 14 | `OdBoundaryMapper` — pcurve → `MaterialPoint`, provenance-based projection |

### M3 — Straight OD surface

| Task | Nội dung |
|---|---|
| 15 | `StraightSurfaceService` — dựng analytic surface trong bộ nhớ |
| 16 | Completeness/validity gate + `laserExportEligible` |
| 17 | Export STEP + report, re-import verification |

### M4 — Viewer workflow

| Task | Nội dung |
|---|---|
| 18 | `TubeConversionSession` + job service, `sessionRevision` |
| 19 | Import action + source preview + overlay datum/bend |
| 20 | In-memory straight preview + `PreviewTransform` |
| 21 | Feature list + correspondence highlight |
| 22 | Export buttons theo status |

### M5 — Validation và calibration hook

| Task | Nội dung |
|---|---|
| 23 | Fixture manifest + expected values độc lập |
| 24 | Baseline YBC comparison harness |
| 25 | Round-trip nominal + invariance tests |
| 26 | `s_geom`/`s_mat` data model, `compensationApplied=false` |

---

## Thứ tự thực hiện và phụ thuộc

```text
M0 (1→6, song song được)
   │
   ├── Task 2 chặn Task 14 (mapping biên đầu miter)
   ├── Task 1 chặn Task 3, 16
   └── Task 4,5 chặn Task 15
   ↓
M1 (7→8→9→10→11→12)   Task 10 chặn Task 14
   ↓
M2 (13→14)
   ↓
M3 (15→16→17)
   ↓
M4 (18→19→20→21→22)
   ↓
M5 (23→24→25→26)
```

Task 7, 8 có thể chạy song song với M0. Task 12 phụ thuộc 11. Task 24 phụ thuộc 12 và 23.

Hết M1 là có luồng **YBC dùng được** kể cả khi nhánh laser chưa xong — Spec 04 §9 cho phép export YBC riêng nếu reference model đủ điều kiện.

---

## Definition of done

- Task 1–26 hoàn thành, mỗi task có test được gọi thật và pass ở Release.
- YBC đối chiếu baseline `readstep` với trạng thái `match` trên các fixture đã khóa golden, hoặc `not-comparable` được ghi rõ nếu chưa có golden.
- Notch hai đầu và cut trong phạm vi MVP đều có status `mapped`.
- Straight output là OD analytic surface valid, re-import giữ biên trong `0.05 mm`.
- Viewer hiển thị source + straight + datum overlay; Convert không ghi file.
- Report không có feature bắt buộc nào bị omit.
- Kết quả build/test được ghi vào `docs/PROJECT_STATUS.md`.
