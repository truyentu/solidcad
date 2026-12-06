# M3 — Straight OD surface, completeness gate và export

**Plan index:** [plan-step-bent-to-straight-index.md](plan-step-bent-to-straight-index.md)
**Spec:** [Spec 04 §1-§4, §7-§9](spec-step-bent-to-straight-04-output-validation.md), [Spec 03 §8-§10](spec-step-bent-to-straight-03-datum-mapping.md)

Task 15 dựng shape trong bộ nhớ. Task 16 quyết định `laserExportEligible`. Task 17 ghi file và re-import kiểm chứng. Thứ tự 15 → 16 → 17.

---

## Task 15: `StraightSurfaceService`

Spec 04 §1: MVP chỉ xuất mặt ngoài OD. Spec 04 §3: tái dùng `OuterSurfaceCamSafeCylinderBuilder` **sau khi** M0 đã thêm cổng đơn trị và bỏ clamp. Spec 03 §8: dùng `R_OD` thật, không bán kính lượng tử hóa.

**Files:**
- Create: `src/core/export/StraightSurfaceService.h`
- Create: `src/core/export/StraightSurfaceService.cpp`
- Test: `tests/Unit/test_straight_surface_service.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `OdMappingResult` (Task 14), `TubeDatum` (Task 10), `ToleranceProfile` (Task 1), `OuterSurfaceCutClassifier` (Task 3), `OuterSurfaceCamSafeCylinderBuilder` (Tasks 4–5).
- Produces:

```cpp
namespace TubeCAD::Export {

struct StraightSurfaceOutput {
    TopoDS_Shape shape;
    bool analytic = false;
    bool valid = false;
    bool complete = false;
    bool laserExportEligible = false;      // Task 16 đặt, không phải Task 15
    bool legacyBuilderCamSafe = false;
    double radiusMm = 0.0;
    double laserEnvelopeLengthMm = 0.0;
    double laserOriginShiftMm = 0.0;
    int sourceFeatureCount = 0;
    int mappedFeatureCount = 0;
    int partialFeatureCount = 0;
    int unsupportedFeatureCount = 0;
    int ambiguousFeatureCount = 0;
    int unresolvedBoundaryIntervalCount = 0;
    QStringList warnings;
};

class StraightSurfaceService {
public:
    StraightSurfaceOutput build(const TubeCAD::Import::OdMappingResult& mapping,
                                const TubeCAD::Tube::TubeDatum& datum,
                                double outerRadiusMm,
                                const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Export
```

Task 16 nhận `StraightSurfaceOutput` và đặt `complete`/`laserExportEligible`. Task 17 ghi nó ra file.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_straight_surface_service.cpp`:

```cpp
#include <core/export/StraightSurfaceService.h>
#include <BRepCheck_Analyzer.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD;

static Import::MappedBoundaryFeature closedHoleAt(double sCenter, double thetaCenter) {
    Import::MappedBoundaryFeature f;
    f.id = QStringLiteral("od_feature_1");
    f.status = QStringLiteral("mapped");
    for (int i = 0; i < 24; ++i) {
        const double a = 2.0 * M_PI * i / 24.0;
        Export::MaterialPoint p;
        p.sMm = sCenter + 6.0 * std::cos(a);
        p.thetaRad = thetaCenter + 0.24 * std::sin(a);
        p.radiusMm = 25.0;
        f.materialPoints.push_back(p);
    }
    f.sourcePointCount = 24;
    f.mappedPointCount = 24;
    f.sMinMm = sCenter - 6.0;
    f.sMaxMm = sCenter + 6.0;
    return f;
}

static Import::OdMappingResult oneHoleMapping() {
    Import::OdMappingResult m;
    m.success = true;
    m.features.push_back(closedHoleAt(100.0, 0.0));
    m.sOdMinMm = 0.0;
    m.sOdMaxMm = 200.0;
    return m;
}

static Tube::TubeDatum datumWithBend() {
    Tube::TubeDatum d;
    d.feedDirection = gp_Dir(1, 0, 0);
    d.angularZero = gp_Dir(0, 1, 0);
    d.angularPositive = gp_Dir(0, 0, 1);
    d.angularZeroSource = QStringLiteral("firstBendExtrados");
    d.ybcExportable = true;
    return d;
}

static int testOutputIsAnalyticAndValid() {
    const auto out = Export::StraightSurfaceService()
        .build(oneHoleMapping(), datumWithBend(), 25.0,
               Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(!out.shape.IsNull());
    EXPECT_TRUE(out.valid);
    EXPECT_TRUE(out.analytic);
    EXPECT_NEAR(out.radiusMm, 25.0, 1e-9);
    EXPECT_NEAR(out.laserEnvelopeLengthMm, 200.0, 1e-9);

    // Mọi mặt phải là cylindrical analytic — không facet.
    int cylinderFaces = 0;
    for (TopExp_Explorer e(out.shape, TopAbs_FACE); e.More(); e.Next()) {
        BRepAdaptor_Surface s(TopoDS::Face(e.Current()));
        EXPECT_TRUE(s.GetType() == GeomAbs_Cylinder);
        ++cylinderFaces;
    }
    EXPECT_TRUE(cylinderFaces >= 1);
    return 0;
}

static int testFeatureCountsAreTallied() {
    Import::OdMappingResult m = oneHoleMapping();
    Import::MappedBoundaryFeature partial = closedHoleAt(150.0, 1.0);
    partial.id = QStringLiteral("od_feature_2");
    partial.status = QStringLiteral("partial");
    partial.mappingFailureCount = 3;
    m.features.push_back(partial);

    const auto out = Export::StraightSurfaceService()
        .build(m, datumWithBend(), 25.0, Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(out.sourceFeatureCount == 2);
    EXPECT_TRUE(out.mappedFeatureCount == 1);
    EXPECT_TRUE(out.partialFeatureCount == 1);
    // Task 15 KHÔNG tự đặt laserExportEligible — đó là việc của Task 16.
    EXPECT_TRUE(!out.laserExportEligible);
    return 0;
}

static int testOriginShiftIsRecorded() {
    Import::OdMappingResult m = oneHoleMapping();
    m.sOdMinMm = -8.0;                 // biên đầu vát vượt ra trước datum
    m.sOdMaxMm = 200.0;
    const auto out = Export::StraightSurfaceService()
        .build(m, datumWithBend(), 25.0, Tube::ToleranceProfile::defaults());
    // xLaser = sReference - sOdMin  =>  shift = 8mm, envelope = 208mm
    EXPECT_NEAR(out.laserOriginShiftMm, 8.0, 1e-9);
    EXPECT_NEAR(out.laserEnvelopeLengthMm, 208.0, 1e-9);
    return 0;
}

static int testFailedMappingProducesNoShape() {
    Import::OdMappingResult bad;
    bad.success = false;
    const auto out = Export::StraightSurfaceService()
        .build(bad, datumWithBend(), 25.0, Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(out.shape.IsNull());
    EXPECT_TRUE(!out.valid);
    EXPECT_TRUE(!out.warnings.isEmpty());
    return 0;
}

int main() {
    if (int r = testOutputIsAnalyticAndValid()) return r;
    if (int r = testFeatureCountsAreTallied()) return r;
    if (int r = testOriginShiftIsRecorded()) return r;
    if (int r = testFailedMappingProducesNoShape()) return r;
    std::cout << "test_straight_surface_service OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_straight_surface_service
```

Expected: FAIL — header chưa tồn tại.

- [ ] **Step 3: Write the header**

`src/core/export/StraightSurfaceService.h` — đúng khối `Interfaces`, include `<core/import/step/OdBoundaryMapper.h>`, `"OuterSurfaceCamSafeCylinderBuilder.h"`.

- [ ] **Step 4: Implement**

Trong `StraightSurfaceService.cpp`, thứ tự:

1. `mapping.success == false` → trả output rỗng kèm warning, không dựng.
2. **Origin shift** theo Spec 03 §2.1: `laserOriginShiftMm = -min(0.0, mapping.sOdMinMm)`; `laserEnvelopeLengthMm = mapping.sOdMaxMm - mapping.sOdMinMm`. Áp cùng phép dịch cho **mọi** material point trước khi đưa vào builder: `sLaser = sReference + laserOriginShiftMm`. Không chỉ đổi riêng chiều dài.
3. Với mỗi feature `status == "mapped"` hoặc `"partial"`: chạy `OuterSurfaceCutClassifier` (Task 3) với `input.tolerances = tol`. Nếu `classificationRejected` → đếm vào `unsupportedFeatureCount`, ghi warning, **không** đưa vào builder.
4. Phân kênh theo `stats.kind` vào `OuterSurfaceCamSafeCylinderInput`:
   - `FullWrapStartCope` → `startCope`
   - `FullWrapEndCope` → `endCope`
   - `ClosedSideHole` → `sideNotches`
   - `StartOpenSlot` → `startOpenSlots`
   - `EndOpenSlot` → `endOpenSlots`
   - `ThroughSlot` → `throughSlots`
   - `Unknown` → `unsupportedFeatureCount`, không đưa vào builder
5. Đặt `input.outerRadiusMm = outerRadiusMm` (bán kính **thật** từ Task 8), `input.developedLengthMm = laserEnvelopeLengthMm`, `input.tolerances = tol`.
6. Gọi builder. `legacyBuilderCamSafe` = flag `camSafe` của builder — **chỉ** diagnostic, Spec 01 §3.
7. `valid` = `BRepCheck_Analyzer(shape).IsValid()`. `analytic` = mọi face có `GeomAbs_Cylinder`.
8. Đếm feature theo `status`. **Không** đặt `complete` hay `laserExportEligible` — Task 16 làm.
9. Builder trả shape null → giữ null, ghi warning, không rơi sang faceted (Spec 04 §3 mục 3).

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_straight_surface_service
ctest --test-dir build -C Release -R StraightSurfaceServiceTest --output-on-failure
```

Expected: PASS cả 4 test.

- [ ] **Step 6: Commit**

```bash
git add src/core/export/StraightSurfaceService.h src/core/export/StraightSurfaceService.cpp \
        tests/Unit/test_straight_surface_service.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(export): build analytic straight OD surface from mapped boundaries"
```

---

## Task 16: Completeness gate và `laserExportEligible`

Spec 04 §2: `laserExportEligible` chỉ true khi datum đã xác nhận, shape valid/analytic/complete, seam crossing xử lý xong, không có unresolved boundary. Spec 01 §3: `legacyBuilderCamSafe` **không** chứng minh completeness.

**Files:**
- Create: `src/core/export/StraightSurfaceGate.h`
- Create: `src/core/export/StraightSurfaceGate.cpp`
- Test: `tests/Unit/test_straight_surface_gate.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `StraightSurfaceOutput` (Task 15), `OdBoundaryResult::unresolvedEdgeCount` (Task 13), `TubeDatum::ybcExportable` (Task 10).
- Produces:

```cpp
namespace TubeCAD::Export {

struct GateInput {
    bool datumConfirmedByUser = false;
    int unresolvedEdgeCount = 0;
    bool boundariesAmbiguous = false;
};

/// Sửa tại chỗ: đặt complete và laserExportEligible, thêm warning giải thích.
class StraightSurfaceGate {
public:
    void apply(StraightSurfaceOutput& output, const GateInput& input) const;
};

} // namespace TubeCAD::Export
```

Task 17 chỉ ghi file khi `laserExportEligible == true`. Task 22 dùng cùng cờ để bật/tắt nút.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_straight_surface_gate.cpp`:

```cpp
#include <core/export/StraightSurfaceGate.h>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

using namespace TubeCAD::Export;

static StraightSurfaceOutput goodOutput() {
    StraightSurfaceOutput o;
    o.valid = true;
    o.analytic = true;
    o.radiusMm = 25.0;
    o.laserEnvelopeLengthMm = 200.0;
    o.sourceFeatureCount = 2;
    o.mappedFeatureCount = 2;
    o.legacyBuilderCamSafe = true;
    return o;
}

static GateInput goodGate() {
    GateInput g;
    g.datumConfirmedByUser = true;
    g.unresolvedEdgeCount = 0;
    g.boundariesAmbiguous = false;
    return g;
}

static int testAllGreenIsEligible() {
    StraightSurfaceOutput o = goodOutput();
    StraightSurfaceGate().apply(o, goodGate());
    EXPECT_TRUE(o.complete);
    EXPECT_TRUE(o.laserExportEligible);
    return 0;
}

static int testOmittedFeatureBlocksExportEvenWhenCamSafe() {
    StraightSurfaceOutput o = goodOutput();
    o.mappedFeatureCount = 1;
    o.unsupportedFeatureCount = 1;      // một biên bị bỏ
    o.legacyBuilderCamSafe = true;      // builder vẫn báo camSafe
    StraightSurfaceGate().apply(o, goodGate());
    EXPECT_TRUE(!o.complete);
    EXPECT_TRUE(!o.laserExportEligible);
    return 0;
}

static int testUnresolvedEdgeBlocksExport() {
    StraightSurfaceOutput o = goodOutput();
    GateInput g = goodGate();
    g.unresolvedEdgeCount = 1;
    StraightSurfaceGate().apply(o, g);
    EXPECT_TRUE(!o.complete);
    EXPECT_TRUE(!o.laserExportEligible);
    return 0;
}

static int testUnconfirmedDatumBlocksExport() {
    StraightSurfaceOutput o = goodOutput();
    GateInput g = goodGate();
    g.datumConfirmedByUser = false;
    StraightSurfaceGate().apply(o, g);
    EXPECT_TRUE(!o.laserExportEligible);
    return 0;
}

static int testNominalOnlyWarningDoesNotBlock() {
    StraightSurfaceOutput o = goodOutput();
    // Cảnh báo vật liệu tại bend: không phải lỗi hình học (Spec 04 §2).
    o.warnings << QStringLiteral("Feature od_feature_1 overlaps bend_1; nominalOnly=true.");
    StraightSurfaceGate().apply(o, goodGate());
    EXPECT_TRUE(o.complete);
    EXPECT_TRUE(o.laserExportEligible);
    return 0;
}

static int testFeatureCountArithmeticMustBalance() {
    StraightSurfaceOutput o = goodOutput();
    o.sourceFeatureCount = 5;           // 5 != 2 + 0 + 0 + 0
    StraightSurfaceGate().apply(o, goodGate());
    EXPECT_TRUE(!o.complete);
    EXPECT_TRUE(!o.laserExportEligible);
    return 0;
}

int main() {
    if (int r = testAllGreenIsEligible()) return r;
    if (int r = testOmittedFeatureBlocksExportEvenWhenCamSafe()) return r;
    if (int r = testUnresolvedEdgeBlocksExport()) return r;
    if (int r = testUnconfirmedDatumBlocksExport()) return r;
    if (int r = testNominalOnlyWarningDoesNotBlock()) return r;
    if (int r = testFeatureCountArithmeticMustBalance()) return r;
    std::cout << "test_straight_surface_gate OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_straight_surface_gate
```

Expected: FAIL — header chưa tồn tại.

- [ ] **Step 3: Implement the gate**

`src/core/export/StraightSurfaceGate.cpp`:

```cpp
#include "StraightSurfaceGate.h"

namespace TubeCAD::Export {

void StraightSurfaceGate::apply(StraightSurfaceOutput& output,
                                const GateInput& input) const {
    QStringList blockers;

    if (output.shape.IsNull()) blockers << QStringLiteral("output shape is null");
    if (!output.valid)         blockers << QStringLiteral("B-Rep is not valid");
    if (!output.analytic)      blockers << QStringLiteral("surface is not analytic");
    if (!(output.radiusMm > 0.0))
        blockers << QStringLiteral("OD radius is not positive");
    if (!(output.laserEnvelopeLengthMm > 0.0))
        blockers << QStringLiteral("laser envelope length is not positive");

    // Spec 04 §7: source = mapped + partial + unsupported + ambiguous.
    const int tallied = output.mappedFeatureCount + output.partialFeatureCount +
                        output.unsupportedFeatureCount + output.ambiguousFeatureCount;
    if (tallied != output.sourceFeatureCount) {
        blockers << QStringLiteral("feature tally %1 does not match source count %2")
                        .arg(tallied).arg(output.sourceFeatureCount);
    }

    // Spec 01 §3: bất kỳ biên bị bỏ đều chặn.
    if (output.partialFeatureCount > 0)
        blockers << QStringLiteral("%1 partial feature(s)").arg(output.partialFeatureCount);
    if (output.unsupportedFeatureCount > 0)
        blockers << QStringLiteral("%1 unsupported feature(s)").arg(output.unsupportedFeatureCount);
    if (output.ambiguousFeatureCount > 0)
        blockers << QStringLiteral("%1 ambiguous feature(s)").arg(output.ambiguousFeatureCount);
    if (output.unresolvedBoundaryIntervalCount > 0)
        blockers << QStringLiteral("%1 unresolved boundary interval(s)")
                        .arg(output.unresolvedBoundaryIntervalCount);
    if (input.unresolvedEdgeCount > 0)
        blockers << QStringLiteral("%1 unclassified OD edge(s)").arg(input.unresolvedEdgeCount);
    if (input.boundariesAmbiguous)
        blockers << QStringLiteral("boundary grouping is ambiguous");

    output.complete = blockers.isEmpty();

    // Datum chưa xác nhận: complete vẫn có thể true nhưng không được export laser.
    if (!input.datumConfirmedByUser) {
        blockers << QStringLiteral("datum not confirmed by user");
    }
    output.laserExportEligible = blockers.isEmpty();

    if (!output.laserExportEligible) {
        output.warnings << QStringLiteral("laserExportEligible=false: %1")
                               .arg(blockers.join(QStringLiteral("; ")));
    }
    // legacyBuilderCamSafe KHÔNG tham gia quyết định — chỉ là diagnostic.
}

} // namespace TubeCAD::Export
```

- [ ] **Step 4: Run test to verify it passes**

```
cmake --build build --config Release --target test_straight_surface_gate
ctest --test-dir build -C Release -R StraightSurfaceGateTest --output-on-failure
```

Expected: PASS cả 6 test.

- [ ] **Step 5: Commit**

```bash
git add src/core/export/StraightSurfaceGate.h src/core/export/StraightSurfaceGate.cpp \
        tests/Unit/test_straight_surface_gate.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(export): gate laser export on completeness, not legacy camSafe flag"
```

---

## Task 17: Export STEP, report và re-import verification

Spec 04 §7: re-import file vừa export rồi lặp lại validity/radius/boundary checks — preview đúng không chứng minh serialization đúng. Spec 04 §8: report có đủ field. Spec 04 §9: Convert không ghi file.

**Files:**
- Create: `src/core/export/StraightConversionReport.h`
- Create: `src/core/export/StraightConversionReport.cpp`
- Test: `tests/Unit/test_straight_conversion_report.cpp`
- Modify: `CMakeLists.txt`, `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `StraightSurfaceOutput` (Tasks 15–16), `YbcExportResult` (Task 12), `StepWriteSettings` (Task 6), `ToleranceProfile` (Task 1).
- Produces:

```cpp
namespace TubeCAD::Export {

struct ReImportCheck {
    bool attempted = false;
    bool succeeded = false;
    double radiusDeviationMm = 0.0;
    double maxBoundaryDeviationMm = 0.0;
    QStringList warnings;
};

class StraightConversionReport {
public:
    /// Ghi STEP rồi đọc lại và so sánh. Chỉ gọi khi laserExportEligible.
    ReImportCheck writeAndVerify(const StraightSurfaceOutput& output,
                                 const QString& stepPath,
                                 const StepWriteSettings& settings,
                                 const TubeCAD::Tube::ToleranceProfile& tol) const;

    QJsonObject buildReport(const StraightSurfaceOutput& output,
                            const ReImportCheck& check,
                            const StepWriteSettings& settings,
                            const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Export
```

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_straight_conversion_report.cpp`:

```cpp
#include <core/export/StraightConversionReport.h>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <QDir>
#include <QJsonObject>
#include <QTemporaryDir>
#include <gp_Ax3.hxx>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

using namespace TubeCAD;

static Export::StraightSurfaceOutput eligibleOutput() {
    Handle(Geom_CylindricalSurface) surface =
        new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), 25.0);
    Export::StraightSurfaceOutput o;
    o.shape = BRepBuilderAPI_MakeFace(surface, 0.0, 2.0 * M_PI, 0.0, 200.0, 1.0e-6).Face();
    o.valid = true;
    o.analytic = true;
    o.complete = true;
    o.laserExportEligible = true;
    o.radiusMm = 25.0;
    o.laserEnvelopeLengthMm = 200.0;
    o.sourceFeatureCount = 0;
    return o;
}

static int testReImportKeepsRadiusWithinBudget() {
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    const QString path = QDir(dir.path()).filePath(QStringLiteral("straight.step"));
    const auto tol = Tube::ToleranceProfile::defaults();

    const Export::ReImportCheck c = Export::StraightConversionReport()
        .writeAndVerify(eligibleOutput(), path, Export::StepWriteSettings{}, tol);
    EXPECT_TRUE(c.attempted);
    EXPECT_TRUE(c.succeeded);
    EXPECT_TRUE(c.radiusDeviationMm <= tol.boundaryDeviationMm);
    return 0;
}

static int testIneligibleOutputIsNotWritten() {
    QTemporaryDir dir;
    const QString path = QDir(dir.path()).filePath(QStringLiteral("nope.step"));
    Export::StraightSurfaceOutput o = eligibleOutput();
    o.laserExportEligible = false;

    const Export::ReImportCheck c = Export::StraightConversionReport()
        .writeAndVerify(o, path, Export::StepWriteSettings{}, Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(!c.attempted);
    EXPECT_TRUE(!QFileInfo::exists(path));    // Spec 04 §9: không ghi khi chưa đủ điều kiện
    return 0;
}

static int testReportCarriesRequiredFields() {
    const auto tol = Tube::ToleranceProfile::defaults();
    Export::ReImportCheck c;
    c.attempted = true;
    c.succeeded = true;
    const QJsonObject r = Export::StraightConversionReport()
        .buildReport(eligibleOutput(), c, Export::StepWriteSettings{}, tol);

    for (const char* key : {"outputShape", "laserExportEligible", "validation",
                            "toleranceProfile", "stepWriteSettings",
                            "nominalOnly", "compensationApplied", "warnings"}) {
        EXPECT_TRUE(r.contains(QString::fromLatin1(key)));
    }
    // MVP không được claim đã bù gia công (Spec 04 §10).
    EXPECT_TRUE(r.value(QStringLiteral("compensationApplied")).toBool() == false);
    EXPECT_TRUE(r.value(QStringLiteral("nominalOnly")).toBool() == true);
    return 0;
}

int main() {
    if (int r = testReImportKeepsRadiusWithinBudget()) return r;
    if (int r = testIneligibleOutputIsNotWritten()) return r;
    if (int r = testReportCarriesRequiredFields()) return r;
    std::cout << "test_straight_conversion_report OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_straight_conversion_report
```

Expected: FAIL — header chưa tồn tại.

- [ ] **Step 3: Implement**

`writeAndVerify`:

1. `output.laserExportEligible == false` → trả `attempted = false`, **không** tạo file.
2. Ghi bằng `StraightTubeStepWriter::writeStep(..., settings, warnings)` từ Task 6.
3. Đọc lại bằng `StepUnitNormalizer::load(stepPath)` từ Task 7 — cùng đường đọc như input thật, không dùng reader riêng.
4. So: bán kính cylindrical face lớn nhất vs `output.radiusMm` → `radiusDeviationMm`.
5. So biên: lấy mẫu các edge của shape gốc và shape đọc lại, tính khoảng cách hai chiều → `maxBoundaryDeviationMm`. Vượt `tol.boundaryDeviationMm` → `succeeded = false` kèm warning.
6. `succeeded` chỉ true khi cả radius và boundary trong budget và shape đọc lại `valid`.

`buildReport` trả JSON có các khóa ở Spec 04 §8, cộng `stepWriteSettings` (Task 6) và `toleranceProfile` (Task 1). `nominalOnly = true`, `compensationApplied = false` cứng trong MVP.

- [ ] **Step 4: Run test to verify it passes**

```
cmake --build build --config Release --target test_straight_conversion_report
ctest --test-dir build -C Release -R StraightConversionReportTest --output-on-failure
```

Expected: PASS cả 3 test.

- [ ] **Step 5: Commit**

```bash
git add src/core/export/StraightConversionReport.h src/core/export/StraightConversionReport.cpp \
        tests/Unit/test_straight_conversion_report.cpp CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(export): write straight STEP with re-import verification and report"
```

---

## M3 exit criteria

- Output là OD analytic surface; mọi face `GeomAbs_Cylinder`, `BRepCheck_Analyzer` valid.
- `laserOriginShiftMm` áp cho **mọi** material point, không chỉ đổi chiều dài.
- `laserExportEligible` độc lập với `legacyBuilderCamSafe`; feature bị bỏ luôn chặn export.
- Không ghi file nào khi chưa đủ điều kiện; Convert vẫn không ghi gì.
- STEP export → re-import giữ radius và biên trong `boundaryDeviationMm`.
- Report có `nominalOnly=true`, `compensationApplied=false`.
