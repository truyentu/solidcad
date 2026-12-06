# M1 — Reference model và YBC adapter

**Plan index:** [plan-step-bent-to-straight-index.md](plan-step-bent-to-straight-index.md)
**Spec:** [Spec 02](spec-step-bent-to-straight-02-architecture.md), [Spec 03 §2-§4](spec-step-bent-to-straight-03-datum-mapping.md)

Sáu task dựng `TubeReferenceModel` từ B-Rep rồi sinh YBC theo baseline `readstep`. Hết M1 là luồng YBC dùng được độc lập với nhánh laser.

Task 7, 8 độc lập nhau. Task 9 cần 8. Task 10 cần 9. Task 11 cần 10. Task 12 cần 11.

---

## Task 7: `StepUnitNormalizer`

Spec 01 §2: chuẩn hóa units sang mm và áp placement đúng một lần. Review Focus #1: STEP đơn vị inch làm mọi kích thước sai hệ số 25.4 mà hình học vẫn hợp lệ.

**Files:**
- Create: `src/core/import/step/StepUnitNormalizer.h`
- Create: `src/core/import/step/StepUnitNormalizer.cpp`
- Test: `tests/Unit/test_step_unit_normalizer.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `TubeCAD::Export::StepWriteSettings` từ Task 6 (chỉ trong test, để tạo file inch).
- Produces:

```cpp
namespace TubeCAD::Import {

struct StepLoadResult {
    TopoDS_Shape shape;
    QString detectedUnit;        // "MM", "INCH", hoặc "UNKNOWN"
    bool success = false;
    QString errorMessage;
    QStringList warnings;
};

class StepUnitNormalizer {
public:
    StepLoadResult load(const QString& path) const;
};

} // namespace TubeCAD::Import
```

Task 8 nhận `StepLoadResult::shape` đã ở mm.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_step_unit_normalizer.cpp`. Ý tưởng: ghi **cùng một** hình trụ R=25 L=100 ra hai file STEP, một `unit=MM` một `unit=INCH`, rồi đọc cả hai và đòi bán kính giống nhau. Không cần STEP mẫu ngoài.

```cpp
#include <core/import/step/StepUnitNormalizer.h>
#include <core/export/StraightTubeStepWriter.h>
#include <BRepAdaptor_Surface.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <QDir>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

// Bán kính lớn nhất trong các mặt trụ của shape.
static double maxCylinderRadius(const TopoDS_Shape& shape) {
    double best = 0.0;
    for (TopExp_Explorer e(shape, TopAbs_FACE); e.More(); e.Next()) {
        BRepAdaptor_Surface s(TopoDS::Face(e.Current()));
        if (s.GetType() == GeomAbs_Cylinder) {
            best = std::max(best, s.Cylinder().Radius());
        }
    }
    return best;
}

static bool writeWithUnit(const TopoDS_Shape& shape, const QString& path, const QString& unit) {
    TubeCAD::Export::StepWriteSettings settings;
    settings.unit = unit;
    QStringList warnings;
    return TubeCAD::Export::StraightTubeStepWriter()
        .writeStep(shape, {}, path, false, settings, warnings);
}

static int testMmAndInchGiveSameMillimetreGeometry() {
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    const TopoDS_Shape cyl = BRepPrimAPI_MakeCylinder(25.0, 100.0).Shape();

    const QString mmPath = QDir(dir.path()).filePath(QStringLiteral("mm.step"));
    const QString inPath = QDir(dir.path()).filePath(QStringLiteral("inch.step"));
    EXPECT_TRUE(writeWithUnit(cyl, mmPath, QStringLiteral("MM")));
    EXPECT_TRUE(writeWithUnit(cyl, inPath, QStringLiteral("INCH")));

    TubeCAD::Import::StepUnitNormalizer normalizer;
    const auto mm = normalizer.load(mmPath);
    const auto in = normalizer.load(inPath);
    EXPECT_TRUE(mm.success);
    EXPECT_TRUE(in.success);

    EXPECT_NEAR(maxCylinderRadius(mm.shape), 25.0, 0.01);
    EXPECT_NEAR(maxCylinderRadius(in.shape), 25.0, 0.01);
    return 0;
}

static int testMissingFileFailsCleanly() {
    const auto r = TubeCAD::Import::StepUnitNormalizer()
        .load(QStringLiteral("Z:/definitely/missing.step"));
    EXPECT_TRUE(!r.success);
    EXPECT_TRUE(!r.errorMessage.isEmpty());
    EXPECT_TRUE(r.shape.IsNull());
    return 0;
}

int main() {
    if (int r = testMmAndInchGiveSameMillimetreGeometry()) return r;
    if (int r = testMissingFileFailsCleanly()) return r;
    std::cout << "test_step_unit_normalizer OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_step_unit_normalizer
```

Expected: FAIL — `StepUnitNormalizer.h` chưa tồn tại.

- [ ] **Step 3: Write the header**

`src/core/import/step/StepUnitNormalizer.h` — đúng nội dung khối `Interfaces` ở trên, kèm `#include <TopoDS_Shape.hxx>`, `<QString>`, `<QStringList>`.

- [ ] **Step 4: Write the implementation**

`src/core/import/step/StepUnitNormalizer.cpp`:

```cpp
#include "StepUnitNormalizer.h"

#include <IFSelect_ReturnStatus.hxx>
#include <Interface_Static.hxx>
#include <STEPControl_Reader.hxx>
#include <QFileInfo>

namespace TubeCAD::Import {

StepLoadResult StepUnitNormalizer::load(const QString& path) const {
    StepLoadResult out;
    out.detectedUnit = QStringLiteral("UNKNOWN");

    if (!QFileInfo::exists(path)) {
        out.errorMessage = QStringLiteral("STEP file does not exist: %1").arg(path);
        return out;
    }

    // Đích luôn là mm. OCCT scale theo unit khai báo trong header STEP.
    Interface_Static::SetCVal("xstep.cascade.unit", "MM");

    STEPControl_Reader reader;
    if (reader.ReadFile(QFile::encodeName(path).constData()) != IFSelect_RetDone) {
        out.errorMessage = QStringLiteral("Failed to read STEP file: %1").arg(path);
        return out;
    }

    // Unit khai báo trong file, chỉ để report — không dùng để tự scale lần hai.
    if (const char* unit = Interface_Static::CVal("xstep.cascade.unit")) {
        out.detectedUnit = QString::fromLatin1(unit);
    }

    reader.TransferRoots();
    out.shape = reader.OneShape();
    if (out.shape.IsNull()) {
        out.errorMessage = QStringLiteral("STEP file produced no shape: %1").arg(path);
        return out;
    }

    out.success = true;
    return out;
}

} // namespace TubeCAD::Import
```

**Không tự nhân thêm hệ số scale.** OCCT đã chuyển sang mm khi `xstep.cascade.unit = MM`; nhân lần nữa là nguồn lỗi 25.4 kinh điển. Test ở Step 1 chính là thứ chứng minh điều đó — nếu nó fail theo hướng `635 mm` thay vì `25 mm`, nghĩa là có scale kép.

- [ ] **Step 5: Register in CMake**

Thêm `.cpp` vào cả hai target (`${PROJECT_NAME}` và `tubecad_worker`), `.h` vào HEADERS, và test target + `add_test(NAME StepUnitNormalizerTest ...)`.

- [ ] **Step 6: Run test to verify it passes**

```
cmake --build build --config Release --target test_step_unit_normalizer
ctest --test-dir build -C Release -R StepUnitNormalizerTest --output-on-failure
```

Expected: PASS. Nếu bán kính đọc từ file inch ra `635` hoặc `0.984`, dừng lại và xử scale — đừng sửa assert.

- [ ] **Step 7: Commit**

```bash
git add src/core/import/step/StepUnitNormalizer.h src/core/import/step/StepUnitNormalizer.cpp \
        tests/Unit/test_step_unit_normalizer.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(import): normalize STEP input to millimetres on load"
```

---

## Task 8: `StepBendRecognizer`

Spec 02 §5.1: không chọn OD chỉ bằng bán kính — cutter cylinder, flange và ID có thể cùng hoặc gần bán kính. Review Focus #2: lỗ khoan có bán kính **đúng bằng** `R_OD`.

Phân biệt bằng **hướng pháp tuyến**: mặt OD của solid có normal hướng **ra xa** trục; vách lỗ khoan có normal hướng **về** trục. Đây là dấu hiệu hình học thật, không phải heuristic bán kính.

**Files:**
- Create: `src/core/import/step/StepBendRecognizer.h`
- Create: `src/core/import/step/StepBendRecognizer.cpp`
- Test: `tests/Unit/test_step_bend_recognizer.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: shape đã ở mm từ Task 7; `ToleranceProfile` từ Task 1.
- Produces:

```cpp
namespace TubeCAD::Import {

enum class TubePrimitiveKind { StraightOd, BendOd, Rejected };

struct TubePrimitive {
    TubePrimitiveKind kind = TubePrimitiveKind::Rejected;
    int faceIndex = -1;
    TopoDS_Face face;
    double odRadiusMm = 0.0;     // cylinder radius, hoặc torus minor radius
    gp_Ax1 axis;                 // straight: trục ống; bend: trục torus
    gp_Pnt bendCenter;           // bend only
    double clrMm = 0.0;          // bend only = torus major radius
    double uMin = 0.0;
    double uMax = 0.0;
    QString rejectionReason;
};

struct TubeRecognitionResult {
    double outerRadiusMm = 0.0;
    std::vector<TubePrimitive> odPrimitives;   // chỉ mặt OD của parent tube
    std::vector<TubePrimitive> rejected;
    bool success = false;
    QString errorMessage;
    QStringList warnings;
};

class StepBendRecognizer {
public:
    TubeRecognitionResult recognize(const TopoDS_Shape& shape,
                                    const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Import
```

Task 9 nhận `odPrimitives` để gom thành đoạn vật lý.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_step_bend_recognizer.cpp`:

```cpp
#include <core/import/step/StepBendRecognizer.h>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <gp_Ax2.hxx>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD::Import;

// Ống đặc R=25 dọc +X, khoan xuyên một lỗ R=25 dọc +Z.
// Lỗ có bán kính ĐÚNG BẰNG OD nên không thể phân biệt bằng bán kính.
static TopoDS_Shape tubeWithSameRadiusDrill() {
    const TopoDS_Shape tube =
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), 25.0, 200.0).Shape();
    const TopoDS_Shape drill =
        BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(100, 0, -60), gp_Dir(0, 0, 1)), 25.0, 120.0).Shape();
    return BRepAlgoAPI_Cut(tube, drill).Shape();
}

static int testDrillWallIsNotTakenAsOd() {
    const auto r = StepBendRecognizer().recognize(
        tubeWithSameRadiusDrill(), TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(r.success);
    EXPECT_NEAR(r.outerRadiusMm, 25.0, 0.01);
    EXPECT_TRUE(!r.odPrimitives.empty());

    // Mọi primitive được nhận là OD phải có trục song song +X.
    for (const TubePrimitive& p : r.odPrimitives) {
        const double dot = std::abs(gp_Vec(p.axis.Direction()).Dot(gp_Vec(1, 0, 0)));
        EXPECT_NEAR(dot, 1.0, 1e-6);
    }
    // Và vách lỗ dọc +Z phải nằm trong rejected.
    bool rejectedRadialFace = false;
    for (const TubePrimitive& p : r.rejected) {
        if (std::abs(gp_Vec(p.axis.Direction()).Dot(gp_Vec(0, 0, 1))) > 0.99) {
            rejectedRadialFace = true;
        }
    }
    EXPECT_TRUE(rejectedRadialFace);
    return 0;
}

static int testEmptyShapeFailsCleanly() {
    const auto r = StepBendRecognizer().recognize(
        TopoDS_Shape(), TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(!r.success);
    EXPECT_TRUE(!r.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int r = testDrillWallIsNotTakenAsOd()) return r;
    if (int r = testEmptyShapeFailsCleanly()) return r;
    std::cout << "test_step_bend_recognizer OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_step_bend_recognizer
```

Expected: FAIL — header chưa tồn tại.

- [ ] **Step 3: Write the header**

`src/core/import/step/StepBendRecognizer.h` — đúng khối `Interfaces` ở trên, kèm include `<TopoDS_Face.hxx>`, `<gp_Ax1.hxx>`, `<gp_Pnt.hxx>`, `<core/tube/ToleranceProfile.h>`.

- [ ] **Step 4: Implement the outward-normal discriminator**

Trong `StepBendRecognizer.cpp`, helper cốt lõi:

```cpp
#include <BRepLProp_SLProps.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepTools.hxx>
#include <TopoDS.hxx>
#include <TopExp_Explorer.hxx>

namespace {

/// Mặt trụ của OD có normal hướng RA XA trục; vách lỗ khoan hướng VỀ trục.
/// Trả false nếu không tính được normal.
bool cylinderNormalPointsAwayFromAxis(const TopoDS_Face& face, const gp_Ax1& axis) {
    double uMin = 0.0, uMax = 0.0, vMin = 0.0, vMax = 0.0;
    BRepTools::UVBounds(face, uMin, uMax, vMin, vMax);
    const double u = 0.5 * (uMin + uMax);
    const double v = 0.5 * (vMin + vMax);

    BRepAdaptor_Surface surface(face, Standard_True);
    BRepLProp_SLProps props(surface, u, v, 1, 1.0e-7);
    if (!props.IsNormalDefined()) {
        return false;
    }

    gp_Vec normal(props.Normal());
    // BRepLProp trả normal của surface; đảo theo orientation của face.
    if (face.Orientation() == TopAbs_REVERSED) {
        normal.Reverse();
    }

    const gp_Pnt point = props.Value();
    // Thành phần xuyên tâm: bỏ phần dọc trục.
    gp_Vec radial(axis.Location(), point);
    const gp_Vec axisDir(axis.Direction());
    radial -= axisDir * radial.Dot(axisDir);
    if (radial.Magnitude() <= 1.0e-9) {
        return false;
    }
    radial.Normalize();

    return normal.Dot(radial) > 0.0;
}

} // namespace
```

Thuật toán `recognize`:

1. Duyệt face; với `GeomAbs_Cylinder` lấy `radius`/`axis`, với `GeomAbs_Torus` lấy `MinorRadius` làm `odRadiusMm`, `MajorRadius` làm `clrMm`, `Axis()` làm `axis`, `Location()` làm `bendCenter`.
2. Bỏ ngay face có `cylinderNormalPointsAwayFromAxis == false` với `rejectionReason = "normalPointsInward"` — đây là ID hoặc vách lỗ.
3. Gom face còn lại theo bán kính, bước lượng tử `tol.endpointJoinMm * 10` **chỉ để gom nhóm**; `outerRadiusMm` lấy từ **bán kính thật** của face có diện tích lớn nhất trong nhóm thắng, không lấy giá trị đã lượng tử hóa (Spec 03 §8).
4. Nhóm thắng là nhóm có tổng diện tích lớn nhất (`GProp_GProps` qua `BRepGProp::SurfaceProperties`).
5. Face trong nhóm thắng → `StraightOd` hoặc `BendOd`. Face ngoài nhóm → `rejected` với lý do `"radiusGroupNotDominant"`.
6. Shape null hoặc không có face nào → `success = false`.

**Không** dùng bán kính lượng tử hóa cho `outerRadiusMm`: Spec 03 §8 cấm, và Task 15 chiếu biên về `R_OD` này.

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_step_bend_recognizer
ctest --test-dir build -C Release -R StepBendRecognizerTest --output-on-failure
```

Expected: PASS. Nếu vách lỗ vẫn vào `odPrimitives`, kiểm tra dấu `TopAbs_REVERSED` — đây đúng là Pattern 3 trong `known-bug-patterns.md` (sign convention), thử đảo dấu và xác nhận bằng test chứ không đoán.

- [ ] **Step 6: Commit**

```bash
git add src/core/import/step/StepBendRecognizer.h src/core/import/step/StepBendRecognizer.cpp \
        tests/Unit/test_step_bend_recognizer.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(import): recognise tube OD primitives by outward normal, not radius alone"
```

---

## Task 9: `StepTubeSegmentGraph`

Spec 02 §5.2: node của graph là **đoạn vật lý**, không phải một face. Spec 01 §2: bend 180° không được suy từ riêng hai endpoint. Review Focus #3: hai endpoint của cung 180° đối xứng qua tâm nên cross product bằng 0 — dấu sweep không xác định được từ chúng.

**Files:**
- Create: `src/core/tube/TubeReferenceTypes.h`
- Create: `src/core/import/step/StepTubeSegmentGraph.h`
- Create: `src/core/import/step/StepTubeSegmentGraph.cpp`
- Test: `tests/Unit/test_step_segment_graph.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `TubeRecognitionResult::odPrimitives` từ Task 8; `ToleranceProfile` từ Task 1.
- Produces:

```cpp
// src/core/tube/TubeReferenceTypes.h
namespace TubeCAD::Tube {

enum class ReferenceSegmentType { Line, Arc };

struct ReferenceSegment {
    ReferenceSegmentType type = ReferenceSegmentType::Line;
    gp_Pnt startPoint;
    gp_Pnt endPoint;
    gp_Dir startTangent;          // theo chiều A→B
    gp_Dir endTangent;
    double lengthMm = 0.0;
    double sStartMm = 0.0;
    double sEndMm = 0.0;

    // chỉ Arc
    gp_Pnt bendCenter;
    gp_Dir bendPlaneNormal;       // đã canonicalize theo chiều duyệt
    double clrMm = 0.0;
    double signedSweepRad = 0.0;  // dấu theo bendPlaneNormal và chiều A→B

    std::vector<int> sourceFaceIndices;
};

} // namespace TubeCAD::Tube
```

```cpp
// src/core/import/step/StepTubeSegmentGraph.h
namespace TubeCAD::Import {

struct SegmentChainResult {
    std::vector<TubeCAD::Tube::ReferenceSegment> orderedSegments;
    double totalLengthMm = 0.0;
    bool success = false;
    bool ambiguous = false;
    QString errorMessage;
    QStringList warnings;
};

class StepTubeSegmentGraph {
public:
    SegmentChainResult build(const TubeRecognitionResult& recognition,
                             const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Import
```

Task 10 nhận `orderedSegments` để đặt datum. Task 11 nhận chúng để tính YBC.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_step_segment_graph.cpp`:

```cpp
#include <core/import/step/StepTubeSegmentGraph.h>
#include <core/import/step/StepBendRecognizer.h>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <Geom_ToroidalSurface.hxx>
#include <gp_Ax3.hxx>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD::Import;
using TubeCAD::Tube::ReferenceSegmentType;

// Bend 180°: CLR=100, tube R=25, bend plane normal +Z.
// Endpoint u=0 -> (100,0,0); u=pi -> (-100,0,0) — đối xứng qua tâm.
// Cross product của hai vector bán kính bằng 0, nên dấu sweep PHẢI lấy từ
// điểm giữa u=pi/2 -> (0,100,0), không lấy từ hai endpoint.
static TubePrimitive halfTurnBendPrimitive() {
    Handle(Geom_ToroidalSurface) torus =
        new Geom_ToroidalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 100.0, 25.0);

    TubePrimitive p;
    p.kind = TubePrimitiveKind::BendOd;
    p.faceIndex = 0;
    p.face = BRepBuilderAPI_MakeFace(torus, 0.0, M_PI, 0.0, 2.0 * M_PI, 1.0e-6).Face();
    p.odRadiusMm = 25.0;
    p.clrMm = 100.0;
    p.bendCenter = gp_Pnt(0, 0, 0);
    p.axis = gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1));
    p.uMin = 0.0;
    p.uMax = M_PI;
    return p;
}

static int testHalfTurnBendHasDefiniteSignedSweep() {
    TubeRecognitionResult rec;
    rec.success = true;
    rec.outerRadiusMm = 25.0;
    rec.odPrimitives.push_back(halfTurnBendPrimitive());

    const SegmentChainResult r = StepTubeSegmentGraph()
        .build(rec, TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(r.success);
    EXPECT_TRUE(r.orderedSegments.size() == 1);

    const auto& seg = r.orderedSegments.front();
    EXPECT_TRUE(seg.type == ReferenceSegmentType::Arc);
    EXPECT_NEAR(seg.clrMm, 100.0, 1e-6);
    // |sweep| = pi, và dấu phải xác định (không 0, không NaN).
    EXPECT_NEAR(std::abs(seg.signedSweepRad), M_PI, 1e-6);
    EXPECT_TRUE(std::isfinite(seg.signedSweepRad));
    // Arc length = CLR * |sweep|
    EXPECT_NEAR(seg.lengthMm, 100.0 * M_PI, 1e-6);
    return 0;
}

static int testNoPrimitivesFailsCleanly() {
    TubeRecognitionResult rec;
    rec.success = true;
    const SegmentChainResult r = StepTubeSegmentGraph()
        .build(rec, TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(!r.success);
    EXPECT_TRUE(!r.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int r = testHalfTurnBendHasDefiniteSignedSweep()) return r;
    if (int r = testNoPrimitivesFailsCleanly()) return r;
    std::cout << "test_step_segment_graph OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_step_segment_graph
```

Expected: FAIL — `TubeReferenceTypes.h` và `StepTubeSegmentGraph.h` chưa tồn tại.

- [ ] **Step 3: Write the two headers**

Đúng nội dung khối `Interfaces` ở trên. `TubeReferenceTypes.h` cần `<gp_Pnt.hxx>`, `<gp_Dir.hxx>`, `<vector>`. `StepTubeSegmentGraph.h` cần `#include "StepBendRecognizer.h"` và `<core/tube/ToleranceProfile.h>`.

- [ ] **Step 4: Implement midpoint-based signed sweep**

Trong `StepTubeSegmentGraph.cpp`, helper cốt lõi — đây là chỗ Review Focus #3 được xử lý:

```cpp
namespace {

/// Điểm trên major circle của torus tại tham số u.
gp_Pnt bendCenterlinePointAt(const TubePrimitive& bend, double u) {
    const gp_Ax1 axis = bend.axis;
    // Dựng hệ trực chuẩn trong mặt phẳng bend.
    gp_Dir xDir = gp_Ax3(axis.Location(), axis.Direction()).XDirection();
    gp_Dir yDir = axis.Direction().Crossed(xDir);
    const gp_Vec radial = gp_Vec(xDir) * std::cos(u) + gp_Vec(yDir) * std::sin(u);
    return axis.Location().Translated(radial * bend.clrMm);
}

/// Sweep CÓ DẤU lấy qua điểm giữa cung.
/// Không dùng cross(v1, v2) của hai endpoint: với cung 180° nó bằng 0 nên
/// dấu không xác định, và với cung > 180° nó cho góc bù sai.
double signedSweepThroughMidpoint(const TubePrimitive& bend) {
    const double uMid = 0.5 * (bend.uMin + bend.uMax);
    const gp_Pnt p1 = bendCenterlinePointAt(bend, bend.uMin);
    const gp_Pnt pm = bendCenterlinePointAt(bend, uMid);
    const gp_Pnt p2 = bendCenterlinePointAt(bend, bend.uMax);

    const gp_Vec v1(bend.bendCenter, p1);
    const gp_Vec vm(bend.bendCenter, pm);
    const gp_Vec v2(bend.bendCenter, p2);
    const gp_Vec normal(bend.axis.Direction());

    // Góc từ v1 sang vm rồi vm sang v2 — cộng dồn nên đi qua được 180°.
    const double a1 = std::atan2(normal.Dot(v1.Crossed(vm)), v1.Dot(vm));
    const double a2 = std::atan2(normal.Dot(vm.Crossed(v2)), vm.Dot(v2));
    return a1 + a2;
}

} // namespace
```

Thuật toán `build`:

1. Gom `odPrimitives` theo **support geometry** (cùng `gp_Cylinder`/`gp_Torus` trong `endpointJoinMm` và `tangentContinuityDeg`) thành đoạn vật lý; giữ đủ `sourceFaceIndices`. Nhiều face do STEP chia mặt phải thành **một** segment, không phải nhiều segment nối tiếp.
2. Với đoạn thẳng: `startPoint/endPoint` từ extent của trục; `lengthMm` = khoảng cách.
3. Với bend: `signedSweepRad = signedSweepThroughMidpoint(...)`; `lengthMm = clrMm * |signedSweepRad|`; `bendPlaneNormal` = `axis.Direction()` **đã canonicalize** sao cho `signedSweepRad > 0` (nếu sweep âm thì đảo normal và đảo dấu sweep). Điều này khóa quy ước dấu một lần, tránh Pattern 3.
4. Nối cạnh khi endpoint trùng trong `endpointJoinMm` **và** tangent liên tục trong `tangentContinuityDeg` **và** `odRadiusMm` tương thích.
5. Tìm path phủ **toàn bộ** primitive. Nhiều path hợp lệ → `ambiguous = true`, `success = false`.
6. Gán `sStartMm/sEndMm` tích lũy theo chiều duyệt; `totalLengthMm` là tổng.
7. Không có primitive → `success = false` với message rõ.

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_step_segment_graph
ctest --test-dir build -C Release -R StepSegmentGraphTest --output-on-failure
```

Expected: PASS. Nếu `signedSweepRad` ra `0` với cung 180°, nghĩa là code vẫn dùng hai endpoint — sửa về midpoint.

- [ ] **Step 6: Commit**

```bash
git add src/core/tube/TubeReferenceTypes.h \
        src/core/import/step/StepTubeSegmentGraph.h src/core/import/step/StepTubeSegmentGraph.cpp \
        tests/Unit/test_step_segment_graph.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(import): chain OD primitives into ordered segments with midpoint signed sweep"
```

---

## Task 10: `TubeDatumResolver`

Spec 03 §3: `angularZeroSource = firstBendExtrados`. Nếu không có bend có hướng duy nhất, **không** tự lấy cut bất đối xứng hay trục global làm datum — ống không bend giữ datum `arbitrary` có nhãn và không được export YBC.

Spec 03 §2.1: `allowedOverhangMm` suy từ hình học đầu ống, giới hạn bởi góc vát tối đa cho phép.

**Files:**
- Create: `src/core/tube/TubeDatumResolver.h`
- Create: `src/core/tube/TubeDatumResolver.cpp`
- Modify: `src/core/tube/TubeReferenceTypes.h` (thêm `TubeDatum`)
- Test: `tests/Unit/test_tube_datum_resolver.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `SegmentChainResult::orderedSegments` từ Task 9; `TubeRecognitionResult::outerRadiusMm` từ Task 8.
- Produces:

```cpp
// thêm vào src/core/tube/TubeReferenceTypes.h
struct TubeDatum {
    int datumEndIndex = 0;                 // 0 = đầu A của chain, 1 = đầu B
    gp_Pnt origin;                         // điểm s=0 trên centerline
    gp_Dir feedDirection;                  // t0, chiều A→B
    gp_Dir angularZero;                    // e1, extrados bend đầu
    gp_Dir angularPositive;                // b1 = t0 x e1
    QString angularZeroSource;             // "firstBendExtrados" | "arbitrary"
    double allowedOverhangStartMm = 0.0;
    double allowedOverhangEndMm = 0.0;
    bool ybcExportable = false;
};
```

```cpp
// src/core/tube/TubeDatumResolver.h
namespace TubeCAD::Tube {

struct DatumOptions {
    int preferredDatumEndIndex = -1;       // -1 = tự chọn theo chain order
    double maxEndMiterAngleDeg = 60.0;     // giới hạn overhang cho đầu vát
};

struct DatumResult {
    TubeDatum datum;
    bool success = false;
    QString errorMessage;
    QStringList warnings;
};

class TubeDatumResolver {
public:
    DatumResult resolve(const std::vector<ReferenceSegment>& orderedSegments,
                        double outerRadiusMm,
                        const DatumOptions& options = {}) const;
};

} // namespace TubeCAD::Tube
```

Task 11 đọc `datum.angularZero/angularPositive` để tính `C`. Task 14 đọc `allowedOverhang*Mm` khi gọi `frameAt` từ Task 2.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_tube_datum_resolver.cpp`:

```cpp
#include <core/tube/TubeDatumResolver.h>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD::Tube;

// Line dọc +X tới (100,0,0), rồi bend 90° quanh +Z, tâm (100,100,0), CLR=100.
// Extrados tại điểm tiếp tuyến = hướng từ tâm ra điểm = (0,-1,0).
static std::vector<ReferenceSegment> lineThenBend() {
    ReferenceSegment line;
    line.type = ReferenceSegmentType::Line;
    line.startPoint = gp_Pnt(0, 0, 0);
    line.endPoint = gp_Pnt(100, 0, 0);
    line.startTangent = gp_Dir(1, 0, 0);
    line.endTangent = gp_Dir(1, 0, 0);
    line.lengthMm = 100.0;
    line.sStartMm = 0.0;
    line.sEndMm = 100.0;

    ReferenceSegment bend;
    bend.type = ReferenceSegmentType::Arc;
    bend.startPoint = gp_Pnt(100, 0, 0);
    bend.endPoint = gp_Pnt(200, 100, 0);
    bend.startTangent = gp_Dir(1, 0, 0);
    bend.endTangent = gp_Dir(0, 1, 0);
    bend.bendCenter = gp_Pnt(100, 100, 0);
    bend.bendPlaneNormal = gp_Dir(0, 0, 1);
    bend.clrMm = 100.0;
    bend.signedSweepRad = M_PI / 2.0;
    bend.lengthMm = 100.0 * M_PI / 2.0;
    bend.sStartMm = 100.0;
    bend.sEndMm = 100.0 + bend.lengthMm;
    return {line, bend};
}

static int testAngularZeroIsFirstBendExtrados() {
    const DatumResult r = TubeDatumResolver().resolve(lineThenBend(), 25.0);
    EXPECT_TRUE(r.success);
    EXPECT_TRUE(r.datum.angularZeroSource == QStringLiteral("firstBendExtrados"));
    EXPECT_TRUE(r.datum.ybcExportable);

    // e1 = normalize(P1 - O1) = (100,0,0) - (100,100,0) = (0,-1,0)
    EXPECT_NEAR(gp_Vec(r.datum.angularZero).Dot(gp_Vec(0, -1, 0)), 1.0, 1e-9);
    // t0 = (1,0,0)
    EXPECT_NEAR(gp_Vec(r.datum.feedDirection).Dot(gp_Vec(1, 0, 0)), 1.0, 1e-9);
    // Trực giao: e1 . t0 = 0
    EXPECT_NEAR(gp_Vec(r.datum.angularZero).Dot(gp_Vec(r.datum.feedDirection)), 0.0, 1e-9);
    // b1 = t0 x e1 = (1,0,0) x (0,-1,0) = (0,0,-1)
    EXPECT_NEAR(gp_Vec(r.datum.angularPositive).Dot(gp_Vec(0, 0, -1)), 1.0, 1e-9);
    // origin = đầu A
    EXPECT_NEAR(r.datum.origin.X(), 0.0, 1e-9);
    return 0;
}

static int testOverhangFromMiterLimit() {
    DatumOptions options;
    options.maxEndMiterAngleDeg = 45.0;
    const DatumResult r = TubeDatumResolver().resolve(lineThenBend(), 20.0, options);
    EXPECT_TRUE(r.success);
    // R * tan(45) = 20
    EXPECT_NEAR(r.datum.allowedOverhangStartMm, 20.0, 1e-9);
    EXPECT_NEAR(r.datum.allowedOverhangEndMm, 20.0, 1e-9);
    return 0;
}

static int testNoBendIsArbitraryAndNotYbcExportable() {
    std::vector<ReferenceSegment> onlyLine = {lineThenBend().front()};
    const DatumResult r = TubeDatumResolver().resolve(onlyLine, 25.0);
    EXPECT_TRUE(r.success);   // vẫn dựng được datum để preview
    EXPECT_TRUE(r.datum.angularZeroSource == QStringLiteral("arbitrary"));
    EXPECT_TRUE(!r.datum.ybcExportable);
    EXPECT_TRUE(!r.warnings.isEmpty());
    return 0;
}

static int testEmptyChainFails() {
    const DatumResult r = TubeDatumResolver().resolve({}, 25.0);
    EXPECT_TRUE(!r.success);
    EXPECT_TRUE(!r.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int r = testAngularZeroIsFirstBendExtrados()) return r;
    if (int r = testOverhangFromMiterLimit()) return r;
    if (int r = testNoBendIsArbitraryAndNotYbcExportable()) return r;
    if (int r = testEmptyChainFails()) return r;
    std::cout << "test_tube_datum_resolver OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_tube_datum_resolver
```

Expected: FAIL — `TubeDatumResolver.h` chưa tồn tại.

- [ ] **Step 3: Write header và struct**

Thêm `TubeDatum` vào `TubeReferenceTypes.h`; tạo `TubeDatumResolver.h` đúng khối `Interfaces`.

- [ ] **Step 4: Implement**

`src/core/tube/TubeDatumResolver.cpp`:

```cpp
#include "TubeDatumResolver.h"

#include <cmath>

namespace TubeCAD::Tube {

DatumResult TubeDatumResolver::resolve(const std::vector<ReferenceSegment>& orderedSegments,
                                      double outerRadiusMm,
                                      const DatumOptions& options) const {
    DatumResult out;
    if (orderedSegments.empty()) {
        out.errorMessage = QStringLiteral("Cannot resolve datum from an empty segment chain.");
        return out;
    }
    if (!(outerRadiusMm > 0.0)) {
        out.errorMessage = QStringLiteral("Cannot resolve datum without a positive OD radius.");
        return out;
    }

    const ReferenceSegment& first = orderedSegments.front();
    out.datum.datumEndIndex = options.preferredDatumEndIndex < 0
        ? 0
        : options.preferredDatumEndIndex;
    out.datum.origin = first.startPoint;
    out.datum.feedDirection = first.startTangent;

    // Overhang cho phép ở hai đầu: R * tan(góc vát tối đa).
    const double miterRad = options.maxEndMiterAngleDeg * M_PI / 180.0;
    const double overhang = outerRadiusMm * std::tan(miterRad);
    out.datum.allowedOverhangStartMm = overhang;
    out.datum.allowedOverhangEndMm = overhang;

    // Tìm bend đầu tiên theo chiều A->B.
    const ReferenceSegment* firstBend = nullptr;
    for (const ReferenceSegment& s : orderedSegments) {
        if (s.type == ReferenceSegmentType::Arc && s.clrMm > 0.0) {
            firstBend = &s;
            break;
        }
    }

    if (firstBend == nullptr) {
        // Spec 03 §3: không giả làm bend datum. Đánh dấu arbitrary, khóa YBC.
        out.datum.angularZeroSource = QStringLiteral("arbitrary");
        out.datum.ybcExportable = false;
        gp_Vec reference(0, 1, 0);
        const gp_Vec tangent(out.datum.feedDirection);
        if (std::abs(tangent.Dot(reference)) > 0.99) {
            reference = gp_Vec(0, 0, 1);
        }
        gp_Vec normal = reference - tangent * reference.Dot(tangent);
        normal.Normalize();
        out.datum.angularZero = gp_Dir(normal);
        out.datum.angularPositive = gp_Dir(tangent.Crossed(normal));
        out.warnings << QStringLiteral(
            "No bend found in the chain; angular datum is arbitrary and YBC export is disabled.");
        out.success = true;
        return out;
    }

    // e1 = extrados tại điểm tiếp tuyến vào bend đầu.
    gp_Vec e1(firstBend->bendCenter, firstBend->startPoint);
    if (e1.Magnitude() <= 1.0e-9) {
        out.errorMessage = QStringLiteral("First bend has a degenerate radius vector.");
        return out;
    }
    e1.Normalize();

    // Transport e1 về đầu A: đoạn thẳng không xoay frame nên e1 giữ nguyên.
    // Kiểm tra trực giao với tangent — tại điểm tiếp tuyến bán kính vuông góc tangent.
    const gp_Vec t0(out.datum.feedDirection);
    const double residual = std::abs(e1.Dot(t0));
    if (residual > 1.0e-6) {
        out.warnings << QStringLiteral(
            "First bend extrados is not perpendicular to the feed tangent (residual %1); "
            "chain tangency may be wrong.").arg(residual, 0, 'e', 3);
        // Gram-Schmidt để vẫn có frame hợp lệ.
        e1 -= t0 * e1.Dot(t0);
        e1.Normalize();
    }

    out.datum.angularZero = gp_Dir(e1);
    out.datum.angularPositive = gp_Dir(t0.Crossed(e1));
    out.datum.angularZeroSource = QStringLiteral("firstBendExtrados");
    out.datum.ybcExportable = true;
    out.success = true;
    return out;
}

} // namespace TubeCAD::Tube
```

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_tube_datum_resolver
ctest --test-dir build -C Release -R TubeDatumResolverTest --output-on-failure
```

Expected: PASS cả 4 test.

- [ ] **Step 6: Commit**

```bash
git add src/core/tube/TubeReferenceTypes.h \
        src/core/tube/TubeDatumResolver.h src/core/tube/TubeDatumResolver.cpp \
        tests/Unit/test_tube_datum_resolver.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(tube): resolve datum from first bend extrados with overhang budget"
```

---

## Task 11: `YbcCalculator`

Spec 02 §3: giữ đúng convention baseline. `C` là plane rotation **tới bend kế tiếp**, tính xong rồi shift `C[i] = C[i+1]` với hàng cuối `C = 0`. Hàng cuối chỉ chứa đoạn thẳng.

Review Focus #4: OCCT trả trục torus với dấu tùy ý. Task 9 đã canonicalize, nhưng calculator vẫn phải **bất biến** với hai cách biểu diễn cùng một hình học — nếu không, một lần nâng OCCT có thể làm `C` lệch 180°.

**Files:**
- Create: `src/core/tube/YbcCalculator.h`
- Create: `src/core/tube/YbcCalculator.cpp`
- Test: `tests/Unit/test_ybc_calculator.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `orderedSegments` từ Task 9; `TubeDatum` từ Task 10.
- Produces:

```cpp
namespace TubeCAD::Tube {

/// Dữ liệu bend CHƯA làm tròn. Spec 02 §3 — YBCRow chỉ là output adapter.
struct BendGeometry {
    int index = 0;
    double feedBeforeMm = 0.0;
    double bendAngleRad = 0.0;
    double planeRotationToNextRad = 0.0;
    double clrMm = 0.0;
    double arcLengthMm = 0.0;
    gp_Pnt center;
    gp_Dir planeNormal;
};

/// Một hàng YBC ở độ chính xác đầy đủ. C đã shift theo baseline.
struct YbcRowExact {
    double yMm = 0.0;
    double bDeg = 0.0;
    double cDeg = 0.0;
    double larcMm = 0.0;
    double radiusMm = 0.0;
};

struct YbcResult {
    std::vector<BendGeometry> bends;
    std::vector<YbcRowExact> rows;
    double totalLengthMm = 0.0;
    bool success = false;
    QString errorMessage;
    QStringList warnings;
};

class YbcCalculator {
public:
    YbcResult calculate(const std::vector<ReferenceSegment>& orderedSegments,
                        const TubeDatum& datum) const;
};

} // namespace TubeCAD::Tube
```

Task 12 nhận `YbcResult::rows` và làm tròn khi ghi.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_ybc_calculator.cpp`:

```cpp
#include <core/tube/YbcCalculator.h>
#include <core/tube/TubeDatumResolver.h>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD::Tube;

static ReferenceSegment line(const gp_Pnt& a, const gp_Pnt& b, const gp_Dir& t,
                             double sStart) {
    ReferenceSegment s;
    s.type = ReferenceSegmentType::Line;
    s.startPoint = a;
    s.endPoint = b;
    s.startTangent = t;
    s.endTangent = t;
    s.lengthMm = a.Distance(b);
    s.sStartMm = sStart;
    s.sEndMm = sStart + s.lengthMm;
    return s;
}

static ReferenceSegment bend(const gp_Pnt& start, const gp_Dir& tStart,
                            const gp_Pnt& center, const gp_Dir& normal,
                            double clr, double sweepRad, double sStart) {
    ReferenceSegment s;
    s.type = ReferenceSegmentType::Arc;
    s.startPoint = start;
    s.startTangent = tStart;
    s.bendCenter = center;
    s.bendPlaneNormal = normal;
    s.clrMm = clr;
    s.signedSweepRad = sweepRad;
    s.lengthMm = clr * std::abs(sweepRad);
    s.sStartMm = sStart;
    s.sEndMm = sStart + s.lengthMm;
    // endTangent/endPoint không ảnh hưởng Y/B/C trong test này.
    s.endTangent = tStart;
    s.endPoint = start;
    return s;
}

// Line 100 -> bend1 (normal +Z) -> line 100 -> bend2 (normal +X) -> line 50.
// C của bend2 = atan2((n1 x n2).t2, n1.n2) với t2 = +Y
//             = atan2((Z x X).Y, Z.X) = atan2(1, 0) = +90 deg.
// Raw C = [0, 90], thêm hàng cuối -> [0, 90, 0]; sau shift -> [90, 0, 0].
static std::vector<ReferenceSegment> twoBendChain() {
    std::vector<ReferenceSegment> v;
    v.push_back(line(gp_Pnt(0, 0, 0), gp_Pnt(100, 0, 0), gp_Dir(1, 0, 0), 0.0));
    v.push_back(bend(gp_Pnt(100, 0, 0), gp_Dir(1, 0, 0), gp_Pnt(100, 100, 0),
                     gp_Dir(0, 0, 1), 100.0, M_PI / 2.0, v.back().sEndMm));
    v.push_back(line(gp_Pnt(200, 100, 0), gp_Pnt(200, 200, 0), gp_Dir(0, 1, 0),
                     v.back().sEndMm));
    v.push_back(bend(gp_Pnt(200, 200, 0), gp_Dir(0, 1, 0), gp_Pnt(200, 200, 100),
                     gp_Dir(1, 0, 0), 100.0, M_PI / 2.0, v.back().sEndMm));
    v.push_back(line(gp_Pnt(200, 300, 100), gp_Pnt(200, 300, 150), gp_Dir(0, 0, 1),
                     v.back().sEndMm));
    return v;
}

static YbcResult runOn(const std::vector<ReferenceSegment>& segs) {
    const DatumResult d = TubeDatumResolver().resolve(segs, 25.0);
    return YbcCalculator().calculate(segs, d.datum);
}

static int testBaselineConventionRowsAndShift() {
    const YbcResult r = runOn(twoBendChain());
    EXPECT_TRUE(r.success);
    // 2 bend + 1 hàng cuối cho đoạn thẳng cuối.
    EXPECT_TRUE(r.rows.size() == 3);

    EXPECT_NEAR(r.rows[0].yMm, 100.0, 1e-9);
    EXPECT_NEAR(r.rows[0].bDeg, 90.0, 1e-9);
    EXPECT_NEAR(r.rows[0].larcMm, 100.0 * M_PI / 2.0, 1e-9);
    EXPECT_NEAR(r.rows[0].radiusMm, 100.0, 1e-9);

    EXPECT_NEAR(r.rows[1].yMm, 100.0, 1e-9);
    EXPECT_NEAR(r.rows[1].bDeg, 90.0, 1e-9);

    // Hàng cuối chỉ đoạn thẳng.
    EXPECT_NEAR(r.rows[2].yMm, 50.0, 1e-9);
    EXPECT_NEAR(r.rows[2].bDeg, 0.0, 1e-9);
    EXPECT_NEAR(r.rows[2].larcMm, 0.0, 1e-9);

    // C đã shift: [90, 0, 0]
    EXPECT_NEAR(r.rows[0].cDeg, 90.0, 1e-6);
    EXPECT_NEAR(r.rows[1].cDeg, 0.0, 1e-6);
    EXPECT_NEAR(r.rows[2].cDeg, 0.0, 1e-12);
    return 0;
}

// Review Focus #4: đảo dấu normal VÀ dấu sweep là cùng một hình học.
// C phải không đổi.
static int testFlippedNormalGivesSameC() {
    std::vector<ReferenceSegment> flipped = twoBendChain();
    for (ReferenceSegment& s : flipped) {
        if (s.type == ReferenceSegmentType::Arc) {
            s.bendPlaneNormal = s.bendPlaneNormal.Reversed();
            s.signedSweepRad = -s.signedSweepRad;
        }
    }
    const YbcResult a = runOn(twoBendChain());
    const YbcResult b = runOn(flipped);
    EXPECT_TRUE(a.success && b.success);
    EXPECT_TRUE(a.rows.size() == b.rows.size());
    for (size_t i = 0; i < a.rows.size(); ++i) {
        EXPECT_NEAR(a.rows[i].bDeg, b.rows[i].bDeg, 1e-6);
        EXPECT_NEAR(a.rows[i].cDeg, b.rows[i].cDeg, 1e-6);
    }
    return 0;
}

static int testUnroundedValuesArePreserved() {
    std::vector<ReferenceSegment> segs = twoBendChain();
    segs[0].lengthMm = 100.004;          // giá trị sẽ mất khi làm tròn 2 số
    segs[0].sEndMm = 100.004;
    const YbcResult r = runOn(segs);
    EXPECT_TRUE(r.success);
    EXPECT_NEAR(r.rows[0].yMm, 100.004, 1e-9);   // calculator KHÔNG làm tròn
    return 0;
}

static int testNoBendIsNotYbcExportable() {
    std::vector<ReferenceSegment> onlyLine =
        {line(gp_Pnt(0, 0, 0), gp_Pnt(100, 0, 0), gp_Dir(1, 0, 0), 0.0)};
    const YbcResult r = runOn(onlyLine);
    EXPECT_TRUE(!r.success);
    EXPECT_TRUE(!r.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int r = testBaselineConventionRowsAndShift()) return r;
    if (int r = testFlippedNormalGivesSameC()) return r;
    if (int r = testUnroundedValuesArePreserved()) return r;
    if (int r = testNoBendIsNotYbcExportable()) return r;
    std::cout << "test_ybc_calculator OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_ybc_calculator
```

Expected: FAIL — `YbcCalculator.h` chưa tồn tại.

- [ ] **Step 3: Write the header**

`src/core/tube/YbcCalculator.h` — đúng khối `Interfaces`, include `"TubeReferenceTypes.h"`.

- [ ] **Step 4: Implement**

`src/core/tube/YbcCalculator.cpp`. Thứ tự đúng theo baseline:

```cpp
#include "YbcCalculator.h"

#include <cmath>

namespace TubeCAD::Tube {
namespace {

constexpr double kRadToDeg = 180.0 / M_PI;

/// Góc quay từ mặt phẳng bend trước sang mặt phẳng bend hiện tại,
/// đo quanh tangent của đoạn thẳng nối giữa hai bend. Spec 03 §3.
double planeRotationRad(const gp_Dir& previousNormal,
                        const gp_Dir& currentNormal,
                        const gp_Dir& connectingTangent) {
    const gp_Vec n0(previousNormal);
    const gp_Vec n1(currentNormal);
    const gp_Vec t(connectingTangent);
    return std::atan2(n0.Crossed(n1).Dot(t), n0.Dot(n1));
}

/// Chuẩn hóa biểu diễn bend: sweep dương, normal theo chiều duyệt.
/// Khiến kết quả bất biến với dấu trục torus do OCCT trả về.
void canonicalizeBend(gp_Dir& normal, double& sweepRad) {
    if (sweepRad < 0.0) {
        normal = normal.Reversed();
        sweepRad = -sweepRad;
    }
}

} // namespace

YbcResult YbcCalculator::calculate(const std::vector<ReferenceSegment>& orderedSegments,
                                   const TubeDatum& datum) const {
    YbcResult out;
    if (orderedSegments.empty()) {
        out.errorMessage = QStringLiteral("Cannot compute YBC from an empty chain.");
        return out;
    }
    if (!datum.ybcExportable) {
        out.errorMessage = QStringLiteral(
            "Datum is not YBC-exportable (angularZeroSource=%1).").arg(datum.angularZeroSource);
        return out;
    }

    double pendingStraightMm = 0.0;
    bool hasPreviousNormal = false;
    gp_Dir previousNormal;
    gp_Dir lastConnectingTangent = datum.feedDirection;
    double lastClrMm = 0.0;
    int bendIndex = 0;

    // Bước 1: tính từng bend với C = rotation TỪ bend trước SANG bend này.
    for (const ReferenceSegment& segment : orderedSegments) {
        if (segment.type == ReferenceSegmentType::Line) {
            pendingStraightMm = segment.lengthMm;
            lastConnectingTangent = segment.startTangent;
            continue;
        }

        gp_Dir normal = segment.bendPlaneNormal;
        double sweep = segment.signedSweepRad;
        canonicalizeBend(normal, sweep);

        BendGeometry g;
        g.index = bendIndex++;
        g.feedBeforeMm = pendingStraightMm;
        g.bendAngleRad = std::abs(sweep);
        g.clrMm = segment.clrMm;
        g.arcLengthMm = segment.clrMm * std::abs(sweep);
        g.center = segment.bendCenter;
        g.planeNormal = normal;
        g.planeRotationToNextRad = hasPreviousNormal
            ? planeRotationRad(previousNormal, normal, lastConnectingTangent)
            : 0.0;

        out.bends.push_back(g);
        previousNormal = normal;
        hasPreviousNormal = true;
        lastClrMm = segment.clrMm;
        pendingStraightMm = 0.0;
    }

    if (out.bends.empty()) {
        out.errorMessage = QStringLiteral("Chain has no bend; YBC requires at least one bend.");
        return out;
    }

    // Bước 2: hàng YBC ở độ chính xác đầy đủ.
    for (const BendGeometry& g : out.bends) {
        YbcRowExact row;
        row.yMm = g.feedBeforeMm;
        row.bDeg = g.bendAngleRad * kRadToDeg;
        row.cDeg = g.planeRotationToNextRad * kRadToDeg;
        row.larcMm = g.arcLengthMm;
        row.radiusMm = g.clrMm;
        out.rows.push_back(row);
    }

    // Bước 3: hàng cuối cho đoạn thẳng cuối, nếu có.
    if (pendingStraightMm > 0.0) {
        YbcRowExact tail;
        tail.yMm = pendingStraightMm;
        tail.radiusMm = lastClrMm;
        out.rows.push_back(tail);
    }

    // Bước 4: SHIFT C theo baseline — C[i] = C[i+1], hàng cuối = 0.
    if (out.rows.size() > 1) {
        for (size_t i = 0; i + 1 < out.rows.size(); ++i) {
            out.rows[i].cDeg = out.rows[i + 1].cDeg;
        }
        out.rows.back().cDeg = 0.0;
    } else {
        out.rows.back().cDeg = 0.0;
    }

    out.totalLengthMm = orderedSegments.back().sEndMm;
    out.success = true;
    return out;
}

} // namespace TubeCAD::Tube
```

**Không làm tròn ở đây.** Task 12 làm tròn tại ranh giới export. Spec 04 §7 cấm dùng số đã làm tròn cho hình học.

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_ybc_calculator
ctest --test-dir build -C Release -R YbcCalculatorTest --output-on-failure
```

Expected: PASS cả 4 test. Nếu `testFlippedNormalGivesSameC` fail, `canonicalizeBend` chưa được gọi trước khi tính `C`.

- [ ] **Step 6: Commit**

```bash
git add src/core/tube/YbcCalculator.h src/core/tube/YbcCalculator.cpp \
        tests/Unit/test_ybc_calculator.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(tube): compute exact YBC rows with baseline C-shift convention"
```

---

## Task 12: `YbcCompatibilityExporter`

Spec 04 §9: ghi JSON tương thích **cấu trúc console** `readstep`, giữ nguyên field names, row order, C shift và chính sách làm tròn.

Chi tiết quan trọng đã đọc trong source: `readstep.cpp:4462-4469` làm tròn từng field **rồi** cộng `Lsum += row.Y + row.Larc` từ giá trị **đã làm tròn**. Vậy `Lsum` của baseline **không** bằng `round(sum(raw))`. Ví dụ đã tính: ba đoạn 100.004 mm cho `Lsum = 300.00`, còn `round(sum raw) = 300.01`. Exporter phải lặp lại đúng hành vi này, không "sửa cho đúng hơn".

**Files:**
- Create: `src/core/tube/YbcCompatibilityExporter.h`
- Create: `src/core/tube/YbcCompatibilityExporter.cpp`
- Test: `tests/Unit/test_ybc_compatibility_exporter.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `YbcResult` từ Task 11.
- Produces:

```cpp
namespace TubeCAD::Tube {

struct YbcExportOptions {
    QString tubeName = QStringLiteral("Tube_0");
    double diameterMm = 0.0;      // <= 0 -> ghi null như baseline
    int decimals = 2;             // baseline: 2
};

struct YbcExportResult {
    QJsonObject json;
    double lsumMm = 0.0;          // cộng dồn từ giá trị ĐÃ làm tròn
    bool success = false;
    QString errorMessage;
};

class YbcCompatibilityExporter {
public:
    YbcExportResult buildJson(const YbcResult& ybc,
                              const YbcExportOptions& options = {}) const;
    bool writeJson(const YbcExportResult& built,
                   const QString& path,
                   QString& errorMessage) const;
};

} // namespace TubeCAD::Tube
```

Task 17 gọi `buildJson` rồi `writeJson`, và ghi `roundingPolicy` vào report.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_ybc_compatibility_exporter.cpp`:

```cpp
#include <core/tube/YbcCompatibilityExporter.h>
#include <QJsonArray>
#include <QJsonObject>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD::Tube;

static YbcResult threeRowsOf100004() {
    YbcResult r;
    r.success = true;
    for (int i = 0; i < 3; ++i) {
        YbcRowExact row;
        row.yMm = 100.004;      // làm tròn 2 số -> 100.00
        row.bDeg = 45.0;
        row.cDeg = 0.0;
        row.larcMm = 0.0;
        row.radiusMm = 100.0;
        r.rows.push_back(row);
    }
    return r;
}

// Baseline cộng Lsum từ giá trị ĐÃ làm tròn: 100.00*3 = 300.00
// KHÔNG phải round(100.004*3) = 300.01
static int testLsumAccumulatesRoundedValues() {
    const YbcExportResult e = YbcCompatibilityExporter().buildJson(threeRowsOf100004());
    EXPECT_TRUE(e.success);
    EXPECT_NEAR(e.lsumMm, 300.00, 1e-9);
    return 0;
}

static int testStructureMatchesConsoleBaseline() {
    YbcExportOptions options;
    options.tubeName = QStringLiteral("Tube_0");
    options.diameterMm = 25.0;
    const YbcExportResult e = YbcCompatibilityExporter().buildJson(threeRowsOf100004(), options);
    EXPECT_TRUE(e.success);

    EXPECT_TRUE(e.json.value(QStringLiteral("tube_count")).toInt() == 1);
    const QJsonArray tubes = e.json.value(QStringLiteral("tubes")).toArray();
    EXPECT_TRUE(tubes.size() == 1);

    const QJsonObject tube = tubes.at(0).toObject();
    EXPECT_TRUE(tube.value(QStringLiteral("name")).toString() == QStringLiteral("Tube_0"));
    EXPECT_NEAR(tube.value(QStringLiteral("Diameter")).toDouble(), 25.0, 1e-9);
    EXPECT_NEAR(tube.value(QStringLiteral("Lsum")).toDouble(), 300.00, 1e-9);

    const QJsonArray rows = tube.value(QStringLiteral("YBC")).toArray();
    EXPECT_TRUE(rows.size() == 3);
    const QJsonObject row0 = rows.at(0).toObject();
    // Đúng 5 field, đúng tên của baseline.
    EXPECT_TRUE(row0.size() == 5);
    for (const char* key : {"Y", "B", "C", "Larc", "Radius"}) {
        EXPECT_TRUE(row0.contains(QString::fromLatin1(key)));
    }
    EXPECT_NEAR(row0.value(QStringLiteral("Y")).toDouble(), 100.00, 1e-9);
    return 0;
}

static int testNonPositiveDiameterWritesNull() {
    YbcExportOptions options;
    options.diameterMm = 0.0;
    const YbcExportResult e = YbcCompatibilityExporter().buildJson(threeRowsOf100004(), options);
    const QJsonObject tube = e.json.value(QStringLiteral("tubes")).toArray().at(0).toObject();
    EXPECT_TRUE(tube.value(QStringLiteral("Diameter")).isNull());
    return 0;
}

static int testFailedYbcIsNotExported() {
    YbcResult bad;
    bad.success = false;
    bad.errorMessage = QStringLiteral("no bend");
    const YbcExportResult e = YbcCompatibilityExporter().buildJson(bad);
    EXPECT_TRUE(!e.success);
    EXPECT_TRUE(!e.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int r = testLsumAccumulatesRoundedValues()) return r;
    if (int r = testStructureMatchesConsoleBaseline()) return r;
    if (int r = testNonPositiveDiameterWritesNull()) return r;
    if (int r = testFailedYbcIsNotExported()) return r;
    std::cout << "test_ybc_compatibility_exporter OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_ybc_compatibility_exporter
```

Expected: FAIL — header chưa tồn tại.

- [ ] **Step 3: Write the header**

`src/core/tube/YbcCompatibilityExporter.h` — đúng khối `Interfaces`, include `"YbcCalculator.h"`, `<QJsonObject>`.

- [ ] **Step 4: Implement**

`src/core/tube/YbcCompatibilityExporter.cpp`:

```cpp
#include "YbcCompatibilityExporter.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>

namespace TubeCAD::Tube {
namespace {

/// Làm tròn đúng như baseline: std::round(v * 100) / 100 với decimals = 2.
double roundTo(double value, int decimals) {
    const double factor = std::pow(10.0, decimals);
    return std::round(value * factor) / factor;
}

} // namespace

YbcExportResult YbcCompatibilityExporter::buildJson(const YbcResult& ybc,
                                                    const YbcExportOptions& options) const {
    YbcExportResult out;
    if (!ybc.success) {
        out.errorMessage = ybc.errorMessage.isEmpty()
            ? QStringLiteral("YBC result is not valid; nothing to export.")
            : ybc.errorMessage;
        return out;
    }
    if (ybc.rows.empty()) {
        out.errorMessage = QStringLiteral("YBC result has no rows.");
        return out;
    }

    QJsonArray rows;
    double lsum = 0.0;
    for (const YbcRowExact& exact : ybc.rows) {
        const double y = roundTo(exact.yMm, options.decimals);
        const double larc = roundTo(exact.larcMm, options.decimals);

        QJsonObject row;
        row.insert(QStringLiteral("Y"), y);
        row.insert(QStringLiteral("B"), roundTo(exact.bDeg, options.decimals));
        row.insert(QStringLiteral("C"), roundTo(exact.cDeg, options.decimals));
        row.insert(QStringLiteral("Larc"), larc);
        row.insert(QStringLiteral("Radius"), roundTo(exact.radiusMm, options.decimals));
        rows.append(row);

        // Baseline cộng dồn từ giá trị ĐÃ làm tròn (readstep.cpp:4469).
        // Không đổi thành roundTo(sum(raw)) — sẽ lệch khỏi reference.
        lsum += y + larc;
    }

    QJsonObject tube;
    tube.insert(QStringLiteral("name"), options.tubeName);
    tube.insert(QStringLiteral("Lsum"), roundTo(lsum, options.decimals));
    if (options.diameterMm > 0.0) {
        tube.insert(QStringLiteral("Diameter"), roundTo(options.diameterMm, options.decimals));
    } else {
        tube.insert(QStringLiteral("Diameter"), QJsonValue());   // null như baseline
    }
    tube.insert(QStringLiteral("YBC"), rows);

    QJsonArray tubes;
    tubes.append(tube);

    out.json.insert(QStringLiteral("tube_count"), 1);
    out.json.insert(QStringLiteral("tubes"), tubes);
    out.lsumMm = roundTo(lsum, options.decimals);
    out.success = true;
    return out;
}

bool YbcCompatibilityExporter::writeJson(const YbcExportResult& built,
                                         const QString& path,
                                         QString& errorMessage) const {
    errorMessage.clear();
    if (!built.success) {
        errorMessage = QStringLiteral("Refusing to write an invalid YBC result.");
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        errorMessage = QStringLiteral("Cannot open %1 for writing: %2")
            .arg(path, file.errorString());
        return false;
    }
    file.write(QJsonDocument(built.json).toJson(QJsonDocument::Indented));
    return true;
}

} // namespace TubeCAD::Tube
```

**Không ghi vào `%AppData%/G60BMT`.** Đường dẫn do caller truyền; Spec 04 §9 cấm ghi vào thư mục của baseline.

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_ybc_compatibility_exporter
ctest --test-dir build -C Release -R YbcCompatibilityExporterTest --output-on-failure
```

Expected: PASS cả 4 test. Nếu `testLsumAccumulatesRoundedValues` cho `300.01`, code đang cộng raw rồi mới làm tròn — sửa về thứ tự của baseline.

- [ ] **Step 6: Commit**

```bash
git add src/core/tube/YbcCompatibilityExporter.h src/core/tube/YbcCompatibilityExporter.cpp \
        tests/Unit/test_ybc_compatibility_exporter.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(tube): export baseline-compatible YBC JSON with reference rounding"
```

---

## M1 exit criteria

- Task 7–12 commit xong, mỗi test được gọi thật trong `main()` và đăng ký CTest.
- Có luồng **STEP → centerline → YBC JSON** chạy được end-to-end trên fixture tổng hợp, độc lập với nhánh laser.
- `ybcExportable = false` khi không có bend; không tự dựng datum giả.
- Giá trị chưa làm tròn được giữ trong `YbcRowExact`; chỉ `YbcCompatibilityExporter` làm tròn.
- Chưa đối chiếu với golden output thật của `readstep` — việc đó ở Task 24 (M5). Đến hết M1, trạng thái compatibility phải ghi là `not-comparable`, không được báo đã khớp reference.
