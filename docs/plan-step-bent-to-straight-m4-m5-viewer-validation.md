# M4 — Viewer workflow · M5 — Validation và calibration hook

**Plan index:** [plan-step-bent-to-straight-index.md](plan-step-bent-to-straight-index.md)
**Spec:** [Spec 05](spec-step-bent-to-straight-05-ui-viewer.md), [Spec 06](spec-step-bent-to-straight-06-tests-milestones.md)

---

# M4 — Viewer workflow

## Task 18: `TubeConversionSession` và job service

Spec 05 §9: một job hình học mỗi session; UI thread chỉ nhận DTO. Không dùng `processEvents()`. Spec 05 §6: đổi A/B phải invalidate kết quả cũ.

**Files:**
- Create: `src/app/TubeConversionSession.h`, `src/app/TubeConversionSession.cpp`
- Test: `tests/Unit/test_tube_conversion_session.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `StepLoadResult` (7), `TubeRecognitionResult` (8), `SegmentChainResult` (9), `TubeDatum` (10), `YbcResult` (11), `OdMappingResult` (14), `StraightSurfaceOutput` (15–16).
- Produces:

```cpp
namespace TubeCAD::App {

enum class ConversionStatus {
    Empty, Imported, Analyzing, NeedsDatumConfirmation, ReadyToConvert,
    Converting, ConvertedComplete, ConvertedWithWarnings,
    Incomplete, Ambiguous, Unsupported, Failed, Cancelled
};

class TubeConversionSession {
public:
    int sessionRevision() const;
    ConversionStatus status() const;

    /// Mọi mutation tăng revision và invalidate result cũ.
    void setSource(const TubeCAD::Import::StepLoadResult& loaded);
    void setDatumEnd(int endIndex);          // Reverse
    void setTolerances(const TubeCAD::Tube::ToleranceProfile& tol);
    void confirmDatum(bool confirmed);

    bool acceptResult(int producedAtRevision,
                      const TubeCAD::Export::StraightSurfaceOutput& output);

    const TopoDS_Shape& sourceShape() const;
    const TopoDS_Shape& straightShape() const;
    bool datumConfirmed() const;
};

} // namespace TubeCAD::App
```

- [ ] **Step 1: Write the failing test**

```cpp
// tests/Unit/test_tube_conversion_session.cpp
#include <app/TubeConversionSession.h>
#include <iostream>
#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

using namespace TubeCAD::App;

static int testReverseInvalidatesStaleResult() {
    TubeConversionSession s;
    TubeCAD::Import::StepLoadResult loaded;
    loaded.success = true;
    s.setSource(loaded);
    const int r0 = s.sessionRevision();

    s.setDatumEnd(1);                       // Reverse
    EXPECT_TRUE(s.sessionRevision() > r0);

    TubeCAD::Export::StraightSurfaceOutput stale;
    stale.laserExportEligible = true;
    // Kết quả tính ở revision cũ phải bị từ chối.
    EXPECT_TRUE(!s.acceptResult(r0, stale));
    EXPECT_TRUE(s.straightShape().IsNull());
    return 0;
}

static int testDatumConfirmationGatesReadyState() {
    TubeConversionSession s;
    TubeCAD::Import::StepLoadResult loaded;
    loaded.success = true;
    s.setSource(loaded);
    EXPECT_TRUE(s.status() == ConversionStatus::Imported);
    EXPECT_TRUE(!s.datumConfirmed());
    s.confirmDatum(true);
    EXPECT_TRUE(s.datumConfirmed());
    return 0;
}

static int testToleranceChangeBumpsRevision() {
    TubeConversionSession s;
    const int r0 = s.sessionRevision();
    s.setTolerances(TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(s.sessionRevision() > r0);
    return 0;
}

int main() {
    if (int r = testReverseInvalidatesStaleResult()) return r;
    if (int r = testDatumConfirmationGatesReadyState()) return r;
    if (int r = testToleranceChangeBumpsRevision()) return r;
    std::cout << "test_tube_conversion_session OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run to verify FAIL** — `cmake --build build --config Release --target test_tube_conversion_session`. Expected: header missing.
- [ ] **Step 3: Implement.** `m_revision` tăng trong `setSource`/`setDatumEnd`/`setTolerances`. `acceptResult` trả `false` nếu `producedAtRevision != m_revision` và **không** thay `m_straightShape`. `confirmDatum(false)` khi `setDatumEnd` được gọi. Source shape giữ bản sao riêng; tessellation dùng copy để không share dữ liệu mutable với viewer (Spec 02 §4).
- [ ] **Step 4: Run to verify PASS** — `ctest --test-dir build -C Release -R TubeConversionSessionTest --output-on-failure`.
- [ ] **Step 5: Commit** — `git commit -m "feat(app): add conversion session with revision-based result invalidation"`

---

## Task 19: Import action và overlay datum/bend

Spec 05 §2: action riêng, không dùng nhầm `Import STL`. Spec 05 §4: overlay centerline A→B, bend index/plane, `theta=0`, vùng `sStart/sEnd`.

**Files:**
- Modify: `src/app/MainWindow.h`, `src/app/MainWindow.cpp` (thêm `onImportBentStep`)
- Modify: `src/viewer/VTKViewerWidget.h`, `src/viewer/VTKViewerWidget.cpp` (thêm overlay API)
- Test: manual script — `docs/manual-test-step-bent-to-straight.md`

**Interfaces:**
- Produces trên viewer:

```cpp
// Thêm vào src/core/tube/TubeReferenceTypes.h trong Task 19.
namespace TubeCAD::Tube {
struct BendMarker {
    QString label;          // "bend_1"
    double sStartMm = 0.0;
    double sEndMm = 0.0;
    gp_Pnt startPoint;
    gp_Pnt endPoint;
    gp_Dir planeNormal;
    double clrMm = 0.0;
    double bendAngleDeg = 0.0;
};
} // namespace TubeCAD::Tube
```

```cpp
// API mới trên src/viewer/VTKViewerWidget.h
void setCenterlineOverlay(const std::vector<gp_Pnt>& polyline);
void setBendMarkers(const std::vector<TubeCAD::Tube::BendMarker>& markers);
void setDatumOverlay(const TubeCAD::Tube::TubeDatum& datum, double lengthMm);
void clearTubeOverlays();
```

`BendMarker` dựng từ `ReferenceSegment` (Task 9) có `type == Arc`: `label` theo thứ tự bend, `sStartMm/sEndMm` và `planeNormal` lấy trực tiếp, `bendAngleDeg = |signedSweepRad| * 180/pi`.

- [ ] **Step 1: Add the menu action.** Trong `MainWindow::createMenus`, thêm `File → Import Bent STEP...` gọi `onImportBentStep`. **Không** sửa `onConvertStepOnlyTube` hiện có trong bước này — nó vẫn là đường debug.
- [ ] **Step 2: Implement handler.** `QFileDialog` → `StepUnitNormalizer::load` (Task 7) → `session.setSource(...)` → `m_vtkWidget->setPreviewSourceShape(shape)`. Chạy phân tích (Tasks 8–11) trong job nền, không block UI.
- [ ] **Step 3: Implement overlays.** Centerline: polyline lấy mẫu từ `orderedSegments`. Bend marker: một ring tại `sStart` và `sEnd` mỗi bend, kèm label `bend_k`. Datum: đường thẳng dọc `theta=0` từ `s=0` tới `s=L` cộng mũi tên `feedDirection` và nhãn đầu A/B. Overlay là actor riêng, **không** ghi vào shape (Spec 05 §4).
- [ ] **Step 4: Handle analysis failure.** Import thành công nhưng centerline chưa nhận diện → vẫn hiển thị source, đặt status `Unsupported`/`Ambiguous`, khóa export. Không hiện overlay giả.
- [ ] **Step 5: Write manual test script.** Tạo `docs/manual-test-step-bent-to-straight.md` với checklist: mở fixture, thấy bent tube, thấy centerline/bend/datum, đọc được nhãn đầu A.
- [ ] **Step 6: Commit** — `git commit -m "feat(app): add Import Bent STEP action with centerline and datum overlays"`

---

## Task 20: In-memory straight preview

Spec 05 §3: Convert trả shape trong bộ nhớ, **không** bắt ghi STEP rồi import lại. `PreviewTransform` tính từ bounds, không hardcode 250 mm.

**Files:**
- Modify: `src/core/import/step/StepOnlyTubeUnfolder.h/.cpp` (trả shape trong result)
- Modify: `src/viewer/VTKViewerWidget.cpp` (`PreviewTransform` theo bounds)
- Modify: `src/app/MainWindow.cpp` (`onConvertBentToStraight`)
- Test: `tests/Unit/test_preview_transform.cpp`

**Interfaces:**
- Produces: `TopoDS_Shape StepOnlyUnfoldResult::straightShape` và `gp_Trsf VTKViewerWidget::previewTransformFor(const Bnd_Box& source, const Bnd_Box& straight, double gapMm)`.

- [ ] **Step 1: Write the failing test**

```cpp
// tests/Unit/test_preview_transform.cpp — hình học thuần, không cần VTK context
static int testTransformSeparatesWithoutOverlap() {
    Bnd_Box src; src.Update(0, -25, -25, 200, 25, 25);
    Bnd_Box str; str.Update(0, -25, -25, 208, 25, 25);
    const gp_Trsf t = TubeCAD::Viewer::previewTransformFor(src, str, 40.0);
    // Dịch đủ để không chồng: >= chiều rộng src theo trục tách + gap
    EXPECT_TRUE(std::abs(t.TranslationPart().Y()) >= 50.0 + 40.0 - 1e-6);
    return 0;
}
static int testTransformIsPureTranslation() {
    Bnd_Box src; src.Update(0, -25, -25, 200, 25, 25);
    const gp_Trsf t = TubeCAD::Viewer::previewTransformFor(src, src, 40.0);
    EXPECT_TRUE(t.Form() == gp_Translation);   // không xoay, không scale
    return 0;
}
```

- [ ] **Step 2: Run to verify FAIL.**
- [ ] **Step 3: Implement.** `previewTransformFor` là hàm free trong namespace `TubeCAD::Viewer`, tách khỏi widget để test được không cần VTK. Dịch theo trục vuông góc trục ống, khoảng cách = nửa bề rộng src + nửa bề rộng straight + gap.
- [ ] **Step 4: Wire Convert.** `onConvertBentToStraight` chạy Tasks 13–16 trong job nền, nhận `StraightSurfaceOutput`, gọi `session.acceptResult(revision, output)`; nếu accept thì `setPreviewStraightShape(output.shape)` và áp `previewTransformFor`. Transform áp đồng bộ cho shape, biên, bend marker và datum của hình thẳng; **không** đổi toạ độ export.
- [ ] **Step 5: Verify no file is written.** Chạy Convert rồi kiểm tra không có file mới trong `debug_output` hay cwd (Spec 04 §9).
- [ ] **Step 6: Commit** — `git commit -m "feat(viewer): preview straight shape from memory with bounds-based transform"`

---

## Task 21: Feature list và correspondence

Spec 05 §5: MVP **bắt buộc** có danh sách feature; chọn một dòng highlight biên tương ứng ở **cả hai** shape. Click trên actor là mở rộng, không chặn MVP — preview actors hiện không pickable.

**Files:**
- Create: `src/ui/TubeFeatureListPanel.h`, `src/ui/TubeFeatureListPanel.cpp`
- Modify: `src/app/MainWindow.cpp`, `src/viewer/VTKViewerWidget.h/.cpp` (highlight API)

**Interfaces:**
- Produces: `void VTKViewerWidget::highlightFeature(const QString& featureId)` và signal `TubeFeatureListPanel::featureSelected(QString)`.

- [ ] **Step 1: Build the panel.** Bảng cột: `id`, `kind`, `status`, `s range`, `theta global`, `theta local`, `bend gần nhất`, `#bend từ datum`. Dữ liệu từ `MappedBoundaryFeature` (Task 14) + `StraightSurfaceOutput` (Task 15).
- [ ] **Step 2: Wire selection.** `featureSelected` → `highlightFeature` trên cả source và straight actor. Quan hệ split/merge: một `id` có thể ứng nhiều wire — highlight **tất cả**.
- [ ] **Step 3: Show warnings.** Feature `partial`/`unsupported`/`ambiguous` hiển thị màu khác và tooltip chứa warning.
- [ ] **Step 4: Verify numbers are viewer-independent.** `s`/`theta` trong bảng **không** đổi khi preview transform thay đổi (Spec 05 §5).
- [ ] **Step 5: Commit** — `git commit -m "feat(ui): add tube feature list with source/straight correspondence highlight"`

---

## Task 22: Export buttons theo status

Spec 04 §9: bốn hành động tách biệt. Spec 05 §7: report luôn xuất được; YBC riêng chỉ mở khi reference đủ điều kiện.

**Files:**
- Modify: `src/app/MainWindow.h`, `src/app/MainWindow.cpp`

- [ ] **Step 1: Add four actions.** `Export Straight Surface...`, `Export YBC...`, `Export Report...`, và giữ `Convert` riêng.
- [ ] **Step 2: Wire enable rules.**

| Action | Điều kiện bật |
|---|---|
| `Export Straight Surface` | `output.laserExportEligible == true` |
| `Export YBC` | `datum.ybcExportable && ybc.success` — **độc lập** với nhánh laser |
| `Export Report` | luôn bật khi đã có kết quả phân tích, kể cả `Incomplete`/`Unsupported` |

- [ ] **Step 3: Pair fingerprint.** Khi xuất cả hai, ghi cùng `sourceFingerprint`/`sessionRevision`/`datum` vào cả hai file. Thay đổi một phần làm kết quả cũ stale (Spec 04 §9).
- [ ] **Step 4: Overwrite guard.** File trùng tên → hỏi user. Không ghi đè input STEP, không ghi vào `%AppData%/G60BMT`.
- [ ] **Step 5: Commit** — `git commit -m "feat(app): gate export actions on conversion status"`

---

# M5 — Validation và calibration hook

## Task 23: Fixture manifest và expected values

Spec 06 §6: bản sao fixture dưới `tests/fixtures/step-unroll/`, manifest ghi source/hash/expected. Test **không** phụ thuộc ổ `C:` hay `debug_output`.

**Files:**
- Create: `tests/fixtures/step-unroll/manifest.json`
- Create: `tests/Unit/test_fixture_manifest.cpp`

- [ ] **Step 1: Inventory the reference set.** Kiểm tra bộ có sẵn trong `readstep/Documentation` **trước** khi yêu cầu user tạo file mới. Với mỗi file: chạy `StepUnitNormalizer` + `StepBendRecognizer` + `StepTubeSegmentGraph`, ghi nhận bend count, OD radius, chain có nối được không. Đây là bước **khảo sát**, kết quả chưa phải expected value.
- [ ] **Step 2: Copy, don't move.** Sao chép vào `tests/fixtures/step-unroll/`, giữ nguyên nguồn. Ghi `sourcePath` + `sha256` vào manifest.
- [ ] **Step 3: Derive expected values independently.** Với fixture synthetic: expected dựng từ **tham số thiết kế** (OD, CLR, góc từng bend, vị trí cutter), không lấy lại từ hàm mapper đang cần test. Với fixture thật: expected chỉ ghi những gì đo được độc lập (OD từ bản vẽ, số bend đếm bằng mắt trong viewer).
- [ ] **Step 4: Manifest schema.**

```json
{
  "fixtures": [
    {
      "name": "synthetic-3bend-nonplanar",
      "file": "synthetic-3bend-nonplanar.step",
      "sha256": "...",
      "origin": "generated by tests/tools/make_synthetic_tube.cpp",
      "expected": {
        "outerDiameterMm": 50.0,
        "bendCount": 3,
        "clrMm": [100.0, 100.0, 150.0],
        "bendAngleDeg": [90.0, 45.0, 30.0],
        "cDeg": [0.0, 90.0, -45.0],
        "featureCount": 3,
        "featureIds": ["startCope", "sideCut", "endCope"]
      }
    }
  ]
}
```

- [ ] **Step 5: Fail setup on missing required fixture.** Fixture bắt buộc thiếu → fail, **không** skip rồi báo pass (Spec 06 §6).
- [ ] **Step 6: Commit** — `git commit -m "test: add step-unroll fixture manifest with independent expected values"`

## Task 24: Baseline YBC comparison harness

Spec 06 §1: ba trạng thái `match` / `mismatch` / `not-comparable`. Golden output phải do user cung cấp hoặc tạo trong harness có output directory **tách biệt**. Không chạy CLI vào `%AppData%/G60BMT`.

**Files:**
- Create: `tests/Unit/test_ybc_baseline_comparison.cpp`
- Create: `tests/fixtures/step-unroll/golden-ybc/` (trống ban đầu, kèm `README.md`)

- [ ] **Step 1: Define comparison semantics.**

```cpp
enum class YbcComparisonStatus { Match, Mismatch, NotComparable };
```

So theo **giá trị đã serialize ở độ chính xác baseline** (2 chữ số): số hàng, thứ tự, rồi từng field `Y/B/C/Larc/Radius`. `Lsum` so riêng. Hash/timestamp/path **không** tham gia. Không cho angular tolerance lớn che đổi dấu `C`.

- [ ] **Step 2: Absent golden means NotComparable, not Match.** Không có file golden cho fixture → `NotComparable`. Test assert đúng trạng thái đó; **không** tự sinh expected rồi báo khớp.
- [ ] **Step 3: Never auto-update expected on mismatch.** Mismatch → test fail và in diff từng field. Cập nhật golden là hành động thủ công có user duyệt (Spec 06 §1).
- [ ] **Step 4: Commit** — `git commit -m "test: add YBC baseline comparison harness with not-comparable state"`

## Task 25: Round-trip nominal và invariance

Spec 01 §4: round-trip là **một** kiểm tra, không phải bằng chứng duy nhất — phải có expected values độc lập.

**Files:**
- Create: `tests/Unit/test_roundtrip_and_invariance.cpp`

- [ ] **Step 1: Rigid-transform invariance.** Xoay + dịch toàn bộ input bằng `gp_Trsf` → `outerRadiusMm`, `bendCount`, mọi `B`, mọi `C`, và `(s, theta)` của mọi feature phải không đổi trong tolerance. Đây là test mạnh nhất bắt lỗi neo datum vào trục global.
- [ ] **Step 2: Reverse A/B consistency.** Đảo `datumEnd` → chain đảo, thứ tự `Y` đảo, `C` đổi theo convention, feature `s` thành `L - s`. Assert quan hệ, không assert giá trị tuyệt đối.
- [ ] **Step 3: Round-trip nominal.** Dựng lại trạng thái uốn từ `orderedSegments` + material points, so biên với source **hai chiều** trên curve interval. Vượt `boundaryDeviationMm` → fail.
- [ ] **Step 4: Contour order preserved.** Feature có `s` tăng rồi giảm (loop kín, polygon góc gấp, cope full-wrap) không bị sort, không bị đóng bằng chord qua seam (Spec 06 T18).
- [ ] **Step 5: Units and split faces.** Cùng part ở mm/inch, face orientation đảo, cylindrical support chia nhiều patch → reference geometry tương đương trong budget; không double-count bend, không nhầm ID thành OD.
- [ ] **Step 6: Commit** — `git commit -m "test: add round-trip and rigid-transform invariance suite"`

## Task 26: `s_geom`/`s_mat` data model

Spec 04 §10: để chừa chỗ cho compensation nhưng MVP ghi `compensationApplied=false`.

**Files:**
- Modify: `src/core/tube/TubeReferenceTypes.h`
- Create: `src/core/tube/MaterialLengthMap.h`, `src/core/tube/MaterialLengthMap.cpp`
- Test: `tests/Unit/test_material_length_map.cpp`

**Interfaces:**

```cpp
namespace TubeCAD::Tube {

/// Hai thang arc-length. Bảng rỗng -> s_mat == s_geom, không đổi hành vi.
class MaterialLengthMap {
public:
    void setBendElongation(int bendIndex, double elongationMm);
    double toMaterial(double sGeomMm, const std::vector<ReferenceSegment>& segments) const;
    bool isIdentity() const;
    QJsonObject toJson() const;
};

} // namespace TubeCAD::Tube
```

- [ ] **Step 1: Write the failing test**

```cpp
static int testEmptyMapIsIdentity() {
    MaterialLengthMap m;
    EXPECT_TRUE(m.isIdentity());
    EXPECT_NEAR(m.toMaterial(137.5, segs), 137.5, 1e-12);
    return 0;
}
static int testElongationShiftsOnlyDownstream() {
    MaterialLengthMap m;
    m.setBendElongation(0, 2.0);        // bend 0 dài thêm 2mm
    // Trước bend 0: không đổi
    EXPECT_NEAR(m.toMaterial(50.0, segs), 50.0, 1e-9);
    // Sau bend 0: dịch đúng 2mm
    EXPECT_NEAR(m.toMaterial(300.0, segs), 298.0, 1e-9);
    return 0;
}
```

- [ ] **Step 2: Run to verify FAIL.**
- [ ] **Step 3: Implement.** `toMaterial` trừ tổng elongation của các bend có `sEndMm <= sGeomMm`. Trong lòng một bend, nội suy tuyến tính theo tỉ lệ đã đi qua.
- [ ] **Step 4: Report `compensationApplied`.** `StraightConversionReport` (Task 17) đọc `isIdentity()`: true → `compensationApplied=false`, `nominalOnly=true`. MVP **không** nạp bảng thật.
- [ ] **Step 5: Run to verify PASS.**
- [ ] **Step 6: Commit** — `git commit -m "feat(tube): add s_geom/s_mat map with identity default"`

---

## M4/M5 exit criteria

- Import → thấy bent tube + centerline + bend + datum trong TubeCAD, không cần SolidWorks.
- Convert → thấy straight OD surface cạnh source, **không ghi file nào**.
- Danh sách feature chọn được, highlight cả hai bên, số liệu không đổi theo preview transform.
- Export tách khỏi Convert; `Export YBC` hoạt động độc lập với nhánh laser.
- Rigid-transform invariance và reverse A/B pass.
- Trạng thái so baseline YBC là `match` trên fixture có golden, `not-comparable` khi chưa có — không bao giờ báo khớp khi thiếu golden.
- `compensationApplied=false`, `nominalOnly=true` trong mọi report của MVP.
