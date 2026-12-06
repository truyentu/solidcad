# M2 — OD boundary extraction và mapping

**Plan index:** [plan-step-bent-to-straight-index.md](plan-step-bent-to-straight-index.md)
**Spec:** [Spec 03 §5-§7](spec-step-bent-to-straight-03-datum-mapping.md), [Spec 04 §5-§6](spec-step-bent-to-straight-04-output-validation.md)

Task 13 thu biên OD thật từ B-Rep và gom thành logical feature. Task 14 chuyển biên sang `(s, theta)` qua frame chung. Task 14 cần Task 13, Task 10 và Task 2.

---

## Task 13: `OdBoundaryExtractor`

Spec 03 §7: một notch có thể bị chia bởi seam, junction, hoặc do STEP export chia mặt. **Không** coi mỗi inner wire của mỗi face là một notch độc lập. Spec 04 §5: biên cope đầu không nhất thiết là inner wire kín — có thể là outer boundary đã bị cắt.

Phân loại mỗi edge liên quan OD thành đúng một trong bốn loại, không để loại `unresolved` lọt qua âm thầm.

**Files:**
- Create: `src/core/import/step/OdBoundaryExtractor.h`
- Create: `src/core/import/step/OdBoundaryExtractor.cpp`
- Test: `tests/Unit/test_od_boundary_extractor.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `TubeRecognitionResult::odPrimitives` (Task 8), `SegmentChainResult::orderedSegments` (Task 9), `ToleranceProfile` (Task 1).
- Produces:

```cpp
namespace TubeCAD::Import {

enum class OdEdgeRole {
    MaterialBoundary,   // biên cắt thật — vào laser contour
    InternalJunction,   // cạnh giữa hai patch OD cùng support, hoặc line↔arc
    PeriodicSeam,       // seam của cylindrical/torus face
    Unresolved          // chưa phân loại được — CHẶN completeness
};

struct OdEdgeRecord {
    int edgeIndex = -1;
    TopoDS_Edge edge;
    int sourceFaceIndex = -1;
    OdEdgeRole role = OdEdgeRole::Unresolved;
    QString reason;
};

struct SourceBoundaryFeature {
    QString id;                       // ổn định trong phiên conversion
    std::vector<int> edgeIndices;     // nhiều edge -> một logical feature
    std::vector<int> sourceFaceIndices;
    bool touchesChainStart = false;
    bool touchesChainEnd = false;
    QStringList warnings;
};

struct OdBoundaryResult {
    std::vector<OdEdgeRecord> edges;
    std::vector<SourceBoundaryFeature> features;
    int unresolvedEdgeCount = 0;
    bool success = false;
    bool ambiguous = false;
    QString errorMessage;
    QStringList warnings;
};

class OdBoundaryExtractor {
public:
    OdBoundaryResult extract(const TubeRecognitionResult& recognition,
                             const std::vector<TubeCAD::Tube::ReferenceSegment>& segments,
                             const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Import
```

Task 14 nhận `features` + `edges`. Task 16 đọc `unresolvedEdgeCount` để chặn `laserExportEligible`.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_od_boundary_extractor.cpp`:

```cpp
#include <core/import/step/OdBoundaryExtractor.h>
#include <core/import/step/StepBendRecognizer.h>
#include <core/import/step/StepTubeSegmentGraph.h>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <gp_Ax2.hxx>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

using namespace TubeCAD::Import;

// Ống thẳng R=25 dọc +X dài 200, khoan một lỗ nhỏ R=6 xuyên qua thân.
static TopoDS_Shape straightTubeWithOneHole() {
    const TopoDS_Shape tube =
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), 25.0, 200.0).Shape();
    const TopoDS_Shape drill =
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(100, 0, -40), gp_Dir(0, 0, 1)), 6.0, 80.0).Shape();
    return BRepAlgoAPI_Cut(tube, drill).Shape();
}

static OdBoundaryResult runOn(const TopoDS_Shape& shape) {
    const auto tol = TubeCAD::Tube::ToleranceProfile::defaults();
    const auto rec = StepBendRecognizer().recognize(shape, tol);
    const auto chain = StepTubeSegmentGraph().build(rec, tol);
    return OdBoundaryExtractor().extract(rec, chain.orderedSegments, tol);
}

static int testSeamIsNotTakenAsCut() {
    const OdBoundaryResult r = runOn(straightTubeWithOneHole());
    EXPECT_TRUE(r.success);
    // Mặt trụ kín có seam; seam không được thành logical feature.
    bool sawSeam = false;
    for (const OdEdgeRecord& e : r.edges) {
        if (e.role == OdEdgeRole::PeriodicSeam) {
            sawSeam = true;
        }
    }
    EXPECT_TRUE(sawSeam);

    // Đúng một logical feature: lỗ khoan. Seam và end circle không tính.
    EXPECT_TRUE(r.features.size() == 1);
    EXPECT_TRUE(!r.features.front().touchesChainStart);
    EXPECT_TRUE(!r.features.front().touchesChainEnd);
    return 0;
}

static int testEveryOdEdgeIsClassified() {
    const OdBoundaryResult r = runOn(straightTubeWithOneHole());
    EXPECT_TRUE(r.success);
    // Spec 03 §10: mọi edge liên quan OD phải được phân loại.
    EXPECT_TRUE(r.unresolvedEdgeCount == 0);
    for (const OdEdgeRecord& e : r.edges) {
        EXPECT_TRUE(e.role != OdEdgeRole::Unresolved);
    }
    return 0;
}

static int testEmptyRecognitionFails() {
    TubeRecognitionResult empty;
    const OdBoundaryResult r = OdBoundaryExtractor()
        .extract(empty, {}, TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(!r.success);
    EXPECT_TRUE(!r.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int r = testSeamIsNotTakenAsCut()) return r;
    if (int r = testEveryOdEdgeIsClassified()) return r;
    if (int r = testEmptyRecognitionFails()) return r;
    std::cout << "test_od_boundary_extractor OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_od_boundary_extractor
```

Expected: FAIL — header chưa tồn tại.

- [ ] **Step 3: Write the header**

`src/core/import/step/OdBoundaryExtractor.h` — đúng khối `Interfaces`.

- [ ] **Step 4: Implement classification then grouping**

Trong `OdBoundaryExtractor.cpp`, hai bước tách biệt.

**Bước phân loại.** Với mỗi edge của mỗi OD face:

```cpp
// PeriodicSeam: OCCT đánh dấu trực tiếp.
if (BRep_Tool::IsClosed(edge, face)) {
    role = OdEdgeRole::PeriodicSeam;
}
// InternalJunction: edge được chia sẻ bởi HAI face đều nằm trong odPrimitives.
// Dùng TopExp::MapShapesAndAncestors để lấy danh sách face kề.
else if (adjacentOdFaceCount(edge) >= 2) {
    role = OdEdgeRole::InternalJunction;
}
// MaterialBoundary: edge chia sẻ với một face KHÔNG thuộc OD (mặt cắt),
// hoặc là free edge ở đầu ống.
else if (adjacentNonOdFaceCount(edge) >= 1 || isFreeEdge(edge)) {
    role = OdEdgeRole::MaterialBoundary;
}
else {
    role = OdEdgeRole::Unresolved;   // đếm vào unresolvedEdgeCount
}
```

Dùng `TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, map)` một lần rồi tra, không duyệt lại toàn shape cho mỗi edge.

**Bước grouping.** Spec 03 §7: ưu tiên **edge adjacency**, không dùng endpoint proximity làm bằng chứng đủ.

1. Chỉ xét edge có `role == MaterialBoundary`.
2. Union-Find: union hai edge khi chúng **chia sẻ vertex** (dùng `TopExp::MapShapesAndAncestors` với `TopAbs_VERTEX`), hoặc khi cùng thuộc một wire của cùng face.
3. Giữ góc cạnh: tangent **không** liên tục tại góc polygon là hợp lệ — không tách feature vì gãy tangent.
4. Đánh dấu `touchesChainStart/End` khi feature có vertex nằm trong `endpointJoinMm` của `segments.front().startPoint` / `segments.back().endPoint`.
5. Nếu một tập edge có **hai** cách group hợp lý (ví dụ hai cut giao nhau có thể là một vùng hoặc hai) → `ambiguous = true`, ghi diagnostic, **không** chọn first match.
6. `id` sinh theo thứ tự ổn định: sắp theo `(min sourceFaceIndex, min edgeIndex)` rồi đặt `od_feature_1..N`. Không dùng thứ tự `TopExp_Explorer` trực tiếp làm ID.

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_od_boundary_extractor
ctest --test-dir build -C Release -R OdBoundaryExtractorTest --output-on-failure
```

Expected: PASS. Nếu `features.size()` ra 2+ cho một lỗ, grouping chưa union đủ — đây đúng là Pattern 5 trong `known-bug-patterns.md` (grouping thiếu loại quan hệ), kiểm tra cả shared-vertex và shared-wire.

- [ ] **Step 6: Commit**

```bash
git add src/core/import/step/OdBoundaryExtractor.h src/core/import/step/OdBoundaryExtractor.cpp \
        tests/Unit/test_od_boundary_extractor.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(import): classify OD edges and group cut boundaries into logical features"
```

---

## Task 14: `OdBoundaryMapper`

Spec 03 §5: ưu tiên **pcurve** trên source face (`BRep_Tool::CurveOnSurface`), không dùng `BRepAdaptor_Surface::Parameter(p)`. Projection centerline chỉ trong segment **đã gắn provenance**.

Review Focus #5: hai nhánh ống gần nhau — "global nearest segment" gán điểm biên sang đoạn sai.

**Files:**
- Create: `src/core/import/step/OdBoundaryMapper.h`
- Create: `src/core/import/step/OdBoundaryMapper.cpp`
- Test: `tests/Unit/test_od_boundary_mapper.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `OdBoundaryResult` (Task 13), `orderedSegments` (Task 9), `TubeDatum` (Task 10), `DevelopedCenterline::frameAt(s, allowedOverhangMm)` (Task 2), `ToleranceProfile` (Task 1).
- Produces:

```cpp
namespace TubeCAD::Import {

struct MappedBoundaryFeature {
    QString id;
    std::vector<TubeCAD::Export::MaterialPoint> materialPoints;
    int sourcePointCount = 0;
    int mappedPointCount = 0;
    int mappingFailureCount = 0;
    double sMinMm = 0.0;
    double sMaxMm = 0.0;
    double thetaMinRad = 0.0;
    double thetaMaxRad = 0.0;
    QString status;              // "mapped" | "partial" | "unsupported" | "ambiguous"
    QStringList warnings;
};

struct OdMappingResult {
    std::vector<MappedBoundaryFeature> features;
    double sOdMinMm = 0.0;
    double sOdMaxMm = 0.0;
    bool success = false;
    QString errorMessage;
    QStringList warnings;
};

class OdBoundaryMapper {
public:
    OdMappingResult map(const OdBoundaryResult& boundaries,
                        const std::vector<TubeCAD::Tube::ReferenceSegment>& segments,
                        const TubeCAD::Tube::TubeDatum& datum,
                        double outerRadiusMm,
                        const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Import
```

Task 15 nhận `features` để dựng material path. Task 16 đọc `status` và `sOdMin/Max`.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_od_boundary_mapper.cpp`. Test then chốt là Review Focus #5: **hai** ống song song cách nhau nhỏ, chỉ một ống là parent.

```cpp
#include <core/import/step/OdBoundaryMapper.h>
#include <core/import/step/OdBoundaryExtractor.h>
#include <core/import/step/StepBendRecognizer.h>
#include <core/import/step/StepTubeSegmentGraph.h>
#include <core/tube/TubeDatumResolver.h>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD::Import;

// Ống R=25 dọc +X, lỗ R=6 tại x=100 khoan theo +Z.
// Lỗ nằm ở theta = +90 độ (phía +Z) nếu angularZero là +Y.
static TopoDS_Shape tubeWithTopHole() {
    const TopoDS_Shape tube =
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), 25.0, 200.0).Shape();
    const TopoDS_Shape drill =
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(100, 0, 0), gp_Dir(0, 0, 1)), 6.0, 60.0).Shape();
    return BRepAlgoAPI_Cut(tube, drill).Shape();
}

static int testHoleMapsToExpectedSRange() {
    const auto tol = TubeCAD::Tube::ToleranceProfile::defaults();
    const TopoDS_Shape shape = tubeWithTopHole();
    const auto rec = StepBendRecognizer().recognize(shape, tol);
    const auto chain = StepTubeSegmentGraph().build(rec, tol);
    const auto datum = TubeCAD::Tube::TubeDatumResolver()
        .resolve(chain.orderedSegments, rec.outerRadiusMm).datum;
    const auto boundaries = OdBoundaryExtractor().extract(rec, chain.orderedSegments, tol);

    const OdMappingResult r = OdBoundaryMapper()
        .map(boundaries, chain.orderedSegments, datum, rec.outerRadiusMm, tol);
    EXPECT_TRUE(r.success);
    EXPECT_TRUE(r.features.size() == 1);

    const auto& f = r.features.front();
    EXPECT_TRUE(f.status == QStringLiteral("mapped"));
    EXPECT_TRUE(f.mappingFailureCount == 0);
    // Lỗ R=6 tại x=100 -> s nằm quanh 100, rộng khoảng 12mm.
    EXPECT_NEAR(0.5 * (f.sMinMm + f.sMaxMm), 100.0, 1.0);
    EXPECT_TRUE(f.sMaxMm - f.sMinMm > 8.0);
    EXPECT_TRUE(f.sMaxMm - f.sMinMm < 20.0);
    return 0;
}

// Review Focus #5: một ống thứ hai chạy song song cách 2mm.
// Điểm biên của ống parent KHÔNG được map theo đoạn gần nhất toàn cục.
static int testNearbyParallelTubeDoesNotStealPoints() {
    const auto tol = TubeCAD::Tube::ToleranceProfile::defaults();
    const TopoDS_Shape shape = tubeWithTopHole();
    const auto rec = StepBendRecognizer().recognize(shape, tol);
    const auto chain = StepTubeSegmentGraph().build(rec, tol);
    const auto datum = TubeCAD::Tube::TubeDatumResolver()
        .resolve(chain.orderedSegments, rec.outerRadiusMm).datum;
    const auto boundaries = OdBoundaryExtractor().extract(rec, chain.orderedSegments, tol);

    // Thêm một segment "giả" song song, cách 52mm (đường kính + 2mm khe),
    // đứng SAU trong danh sách nên nearest-global có thể chọn nó.
    std::vector<TubeCAD::Tube::ReferenceSegment> withDecoy = chain.orderedSegments;
    TubeCAD::Tube::ReferenceSegment decoy = withDecoy.front();
    decoy.startPoint = gp_Pnt(0, 52, 0);
    decoy.endPoint = gp_Pnt(200, 52, 0);
    decoy.sStartMm = 1000.0;                 // s hoàn toàn khác
    decoy.sEndMm = 1200.0;
    decoy.sourceFaceIndices.clear();         // KHÔNG có provenance tới face nào
    withDecoy.push_back(decoy);

    const OdMappingResult r = OdBoundaryMapper()
        .map(boundaries, withDecoy, datum, rec.outerRadiusMm, tol);
    EXPECT_TRUE(r.success);
    EXPECT_TRUE(r.features.size() == 1);
    // s phải vẫn quanh 100, KHÔNG nhảy sang miền 1000-1200 của decoy.
    EXPECT_TRUE(r.features.front().sMaxMm < 500.0);
    return 0;
}

int main() {
    if (int r = testHoleMapsToExpectedSRange()) return r;
    if (int r = testNearbyParallelTubeDoesNotStealPoints()) return r;
    std::cout << "test_od_boundary_mapper OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_od_boundary_mapper
```

Expected: FAIL — header chưa tồn tại.

- [ ] **Step 3: Write the header**

`src/core/import/step/OdBoundaryMapper.h` — đúng khối `Interfaces`, include `<core/export/StraightExportTypes.h>` cho `MaterialPoint`.

- [ ] **Step 4: Implement provenance-first mapping**

Điểm cốt lõi — **không** chọn segment theo khoảng cách toàn cục:

```cpp
/// Segment nào sở hữu edge này? Tra qua sourceFaceIndices, KHÔNG qua khoảng cách.
/// Review Focus #5: nearest-global làm điểm nhảy sang nhánh ống khác.
int segmentIndexForFace(const std::vector<TubeCAD::Tube::ReferenceSegment>& segments,
                        int sourceFaceIndex) {
    for (size_t i = 0; i < segments.size(); ++i) {
        const auto& ids = segments[i].sourceFaceIndices;
        if (std::find(ids.begin(), ids.end(), sourceFaceIndex) != ids.end()) {
            return static_cast<int>(i);
        }
    }
    return -1;   // không có provenance -> unresolved, KHÔNG fallback nearest
}
```

Với mỗi edge của mỗi feature:

1. `segIndex = segmentIndexForFace(segments, record.sourceFaceIndex)`. Nếu `-1` → tăng `mappingFailureCount`, ghi warning, **không** đoán segment.
2. Lấy pcurve: `BRep_Tool::CurveOnSurface(edge, face, first, last)`. Thiếu pcurve → dựng có kiểm soát bằng projection **chỉ trong** `segments[segIndex]`, ghi residual; vượt `boundaryDeviationMm` → `mappingFailureCount`.
3. Sampling thích nghi: dùng `GCPnts_TangentialDeflection` trên `BRepAdaptor_Curve` với deflection = `tol.samplingChordMm`. **Không** dùng số điểm cố định.
4. Với mỗi điểm 3D `p`:
   - `s` tính trong segment đã biết: line → chiếu lên trục segment; arc → góc quét quanh `bendCenter` nhân `clrMm`, cộng `sStartMm`.
   - `frame = centerline.frameAt(s, overhangFor(s, datum))` — dùng Task 2 để điểm đầu vát không bị loại.
   - `v = p - frame.origin`; `theta = atan2(v·binormal, v·normal)` với `normal = datum.angularZero` đã transport, `binormal = datum.angularPositive`.
   - `r = sqrt((v·normal)^2 + (v·binormal)^2)`; `|r - outerRadiusMm| > tol.outerRadiusBandMm` → `mappingFailureCount`, giữ điểm trong diagnostics, **không** xóa.
5. `status`: `mapped` khi `mappingFailureCount == 0`; `partial` khi > 0; `unsupported` khi không có điểm nào map được; `ambiguous` khi `boundaries.ambiguous`.
6. `sOdMinMm/sOdMaxMm` = bao của tất cả feature — Task 16 dùng để kiểm tra envelope theo Spec 03 §2.1.

Theo Spec 03 §10: **không** sort điểm theo `s`. Trên loop kín, `s` và `theta` tăng rồi giảm là bình thường. Giữ thứ tự duyệt wire.

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_od_boundary_mapper
ctest --test-dir build -C Release -R OdBoundaryMapperTest --output-on-failure
```

Expected: PASS. Nếu `testNearbyParallelTubeDoesNotStealPoints` fail với `sMax` quanh 1100, code đang dùng nearest-global — sửa về provenance.

- [ ] **Step 6: Commit**

```bash
git add src/core/import/step/OdBoundaryMapper.h src/core/import/step/OdBoundaryMapper.cpp \
        tests/Unit/test_od_boundary_mapper.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(import): map OD boundaries to material coordinates via face provenance"
```

---

## M2 exit criteria

- Mọi edge liên quan OD được phân loại; `unresolvedEdgeCount == 0` trên fixture hợp lệ.
- Seam và internal junction không lọt vào laser contour.
- Một logical feature bị chia qua nhiều face vẫn là **một** feature.
- Điểm biên map theo provenance face, không theo khoảng cách toàn cục.
- Điểm không map được vẫn nằm trong diagnostics, không bị xóa để loop trông hợp lệ.
- `status` của mỗi feature là một trong `mapped`/`partial`/`unsupported`/`ambiguous`.
