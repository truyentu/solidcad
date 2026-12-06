# M0 — Sửa nền tảng (P0)

**Plan index:** [plan-step-bent-to-straight-index.md](plan-step-bent-to-straight-index.md)
**Spec:** [Spec 04 §3.1](spec-step-bent-to-straight-04-output-validation.md), [Spec 03 §2.1](spec-step-bent-to-straight-03-datum-mapping.md), [Spec 04 §9.1](spec-step-bent-to-straight-04-output-validation.md)

Sáu task này sửa code hiện có đang làm **trái spec**. Chúng độc lập với reference model mới nên test được bằng synthetic input, và phải xong trước M2/M3.

Task 1, 2, 6 có thể chạy song song. Task 3 phụ thuộc Task 1. Task 4, 5 độc lập nhau nhưng cùng file nên làm tuần tự để tránh conflict.

---

## Task 1: `ToleranceProfile` và gỡ magic number khỏi cut classifier

Spec 04 §3.1(d) yêu cầu ba hằng số trong `OuterSurfaceCutTopology.cpp` phải vào profile có tên và ghi được vào report.

**Files:**
- Create: `src/core/tube/ToleranceProfile.h`
- Create: `src/core/tube/ToleranceProfile.cpp`
- Modify: `src/core/export/OuterSurfaceCutTopology.h` (thêm field vào `OuterSurfaceCutInput`)
- Modify: `src/core/export/OuterSurfaceCutTopology.cpp:10-13` (bỏ `constexpr`), `:81`, `:103-105`, `:109-110`
- Modify: `CMakeLists.txt` (thêm 2 source vào cả `TubeCAD` và `tubecad_worker`)
- Test: `tests/Unit/test_tolerance_profile.cpp`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Produces: `TubeCAD::Tube::ToleranceProfile` với `static ToleranceProfile defaults()` và `QJsonObject toJson() const`. Mọi task sau nhận profile qua tham số, không đọc hằng số toàn cục.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_tolerance_profile.cpp`:

```cpp
#include <core/tube/ToleranceProfile.h>
#include <QJsonObject>
#include <cmath>
#include <iostream>

#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }
#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

static int testDefaultsMatchSpec() {
    const auto p = TubeCAD::Tube::ToleranceProfile::defaults();
    EXPECT_NEAR(p.endpointJoinMm, 0.01, 1e-12);
    EXPECT_NEAR(p.tangentContinuityDeg, 0.01, 1e-12);
    EXPECT_NEAR(p.samplingChordMm, 0.01, 1e-12);
    EXPECT_NEAR(p.boundaryDeviationMm, 0.05, 1e-12);
    EXPECT_NEAR(p.clockingDeg, 0.05, 1e-12);
    EXPECT_NEAR(p.outerRadiusBandMm, 0.75, 1e-12);
    EXPECT_NEAR(p.endTouchMm, 2.0, 1e-12);
    EXPECT_NEAR(p.fullWrapThetaSpanRad, 4.5, 1e-12);
    EXPECT_NEAR(p.fullWrapAxialSpanRadiusFactor, 3.0, 1e-12);
    EXPECT_NEAR(p.maxDroppedPointRatio, 0.02, 1e-12);
    return 0;
}

static int testToJsonCarriesEveryField() {
    const QJsonObject o = TubeCAD::Tube::ToleranceProfile::defaults().toJson();
    for (const char* key : {"endpointJoinMm", "tangentContinuityDeg", "samplingChordMm",
                            "boundaryDeviationMm", "clockingDeg", "outerRadiusBandMm",
                            "endTouchMm", "fullWrapThetaSpanRad",
                            "fullWrapAxialSpanRadiusFactor", "maxDroppedPointRatio"}) {
        EXPECT_TRUE(o.contains(QString::fromLatin1(key)));
    }
    EXPECT_TRUE(o.size() == 10);
    return 0;
}

int main() {
    if (int r = testDefaultsMatchSpec()) return r;
    if (int r = testToJsonCarriesEveryField()) return r;
    std::cout << "test_tolerance_profile OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_tolerance_profile
```

Expected: FAIL — `Cannot open include file: 'core/tube/ToleranceProfile.h'`.

- [ ] **Step 3: Write the header**

`src/core/tube/ToleranceProfile.h`:

```cpp
#pragma once

#include <QJsonObject>

namespace TubeCAD::Tube {

/// Mọi ngưỡng có tên dùng cho STEP bent-to-straight. Spec 04 §7 và §3.1(d).
/// Không thêm hằng số tolerance rải rác trong thuật toán.
struct ToleranceProfile {
    // Spec 04 §7 — profile nominal
    double endpointJoinMm = 0.01;
    double tangentContinuityDeg = 0.01;
    double samplingChordMm = 0.01;
    double boundaryDeviationMm = 0.05;
    double clockingDeg = 0.05;

    // Spec 04 §3.1(d) — gỡ từ OuterSurfaceCutTopology.cpp
    double outerRadiusBandMm = 0.75;              // was kOuterRadiusToleranceMm
    double endTouchMm = 2.0;                      // was kEndTouchToleranceMm
    double fullWrapThetaSpanRad = 4.5;            // was literal 4.5
    double fullWrapAxialSpanRadiusFactor = 3.0;   // was literal 3.0

    // Spec 04 §3.1(c) — cổng mới
    double maxDroppedPointRatio = 0.02;

    QJsonObject toJson() const;
    static ToleranceProfile defaults();
};

} // namespace TubeCAD::Tube
```

- [ ] **Step 4: Write the implementation**

`src/core/tube/ToleranceProfile.cpp`:

```cpp
#include "ToleranceProfile.h"

namespace TubeCAD::Tube {

ToleranceProfile ToleranceProfile::defaults() {
    return ToleranceProfile{};
}

QJsonObject ToleranceProfile::toJson() const {
    QJsonObject o;
    o.insert(QStringLiteral("endpointJoinMm"), endpointJoinMm);
    o.insert(QStringLiteral("tangentContinuityDeg"), tangentContinuityDeg);
    o.insert(QStringLiteral("samplingChordMm"), samplingChordMm);
    o.insert(QStringLiteral("boundaryDeviationMm"), boundaryDeviationMm);
    o.insert(QStringLiteral("clockingDeg"), clockingDeg);
    o.insert(QStringLiteral("outerRadiusBandMm"), outerRadiusBandMm);
    o.insert(QStringLiteral("endTouchMm"), endTouchMm);
    o.insert(QStringLiteral("fullWrapThetaSpanRad"), fullWrapThetaSpanRad);
    o.insert(QStringLiteral("fullWrapAxialSpanRadiusFactor"), fullWrapAxialSpanRadiusFactor);
    o.insert(QStringLiteral("maxDroppedPointRatio"), maxDroppedPointRatio);
    return o;
}

} // namespace TubeCAD::Tube
```

- [ ] **Step 5: Register in CMake**

Trong `CMakeLists.txt`, thêm `src/core/tube/ToleranceProfile.cpp` vào **cả hai** danh sách source: target `${PROJECT_NAME}` (quanh dòng 101-117) và target `tubecad_worker` (quanh dòng 411-427). Thêm `src/core/tube/ToleranceProfile.h` vào danh sách HEADERS (quanh dòng 172-188).

Trong `tests/CMakeLists.txt`, thêm target mới theo đúng pattern của `test_step_only_tube_unfolder`, và thêm `add_test(NAME ToleranceProfileTest COMMAND test_tolerance_profile)`.

- [ ] **Step 6: Run test to verify it passes**

```
cmake --build build --config Release --target test_tolerance_profile
ctest --test-dir build -C Release -R ToleranceProfileTest --output-on-failure
```

Expected: PASS, `test_tolerance_profile OK`.

- [ ] **Step 7: Wire profile into cut classifier**

Trong `src/core/export/OuterSurfaceCutTopology.h`, thêm vào `OuterSurfaceCutInput`:

```cpp
#include <core/tube/ToleranceProfile.h>
// ...
    TubeCAD::Tube::ToleranceProfile tolerances =
        TubeCAD::Tube::ToleranceProfile::defaults();
```

Trong `OuterSurfaceCutTopology.cpp`: xóa `constexpr double kOuterRadiusToleranceMm = 0.75;` và `constexpr double kEndTouchToleranceMm = 2.0;` (dòng 10-11). Thay mọi chỗ dùng chúng bằng `input.tolerances.outerRadiusBandMm` và `input.tolerances.endTouchMm`. Thay literal ở dòng 109-110:

```cpp
const bool fullWrapCandidate =
    result.stats.thetaSpanRad >= input.tolerances.fullWrapThetaSpanRad &&
    axialSpanMm <= input.outerRadiusMm * input.tolerances.fullWrapAxialSpanRadiusFactor;
```

`developedDistance` và `updateBounds` là hàm free trong anonymous namespace — truyền thêm tham số hoặc chuyển thành lambda nhận `input`. Không để chúng đọc hằng số cũ.

- [ ] **Step 8: Verify no regression**

```
cmake --build build --config Release --target TubeCAD test_straight_notched_export test_step_only_tube_unfolder
ctest --test-dir build -C Release --output-on-failure
```

Expected: tất cả test cũ vẫn PASS (default profile giữ nguyên giá trị cũ nên hành vi không đổi).

- [ ] **Step 9: Commit**

```bash
git add src/core/tube/ToleranceProfile.h src/core/tube/ToleranceProfile.cpp \
        src/core/export/OuterSurfaceCutTopology.h src/core/export/OuterSurfaceCutTopology.cpp \
        CMakeLists.txt tests/CMakeLists.txt tests/Unit/test_tolerance_profile.cpp
git commit -m "feat(tube): add named ToleranceProfile and remove cut-classifier magic numbers"
```

---

## Task 2: `DevelopedCenterline` nhận `s` ngoài `[0, L]`

Spec 03 §2.1: biên OD của đầu vát bình thường vượt ra ngoài datum. Hiện `frameAt`/`pointAt` trả `nullopt` khi `s < 0` (`DevelopedCenterline.cpp:222-225`, `:238-241`) nên điểm đó không map được.

**Files:**
- Modify: `src/core/export/DevelopedCenterline.h:38-40`
- Modify: `src/core/export/DevelopedCenterline.cpp:221-268`
- Test: `tests/Unit/test_developed_centerline_overhang.cpp`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: không có (độc lập).
- Produces: `frameAt(double sMm, double allowedOverhangMm = 0.0)` và `pointAt(double sMm, double allowedOverhangMm = 0.0)`. Default `0.0` giữ hành vi cũ cho mọi caller hiện tại. Task 14 gọi với `allowedOverhangMm` từ `TubeDatum`.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_developed_centerline_overhang.cpp`:

```cpp
#include <core/export/DevelopedCenterline.h>
#include <core/occt/TubeBuilder.h>
#include <cmath>
#include <iostream>
#include <vector>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

// Ống thẳng đơn giản dọc +X, dài 100mm, để kiểm tra ngoại suy hai đầu.
static std::vector<CenterlineSegment> straightSegments() {
    CenterlineSegment s;
    s.type = CenterlineSegmentType::Line;
    s.p1 = gp_Pnt(0, 0, 0);
    s.p2 = gp_Pnt(100, 0, 0);
    return {s};
}

static int testNegativeSWithinOverhangExtrapolates() {
    TubeCAD::Export::DevelopedCenterline c;
    EXPECT_TRUE(c.buildFromSegments(straightSegments()));

    auto p = c.pointAt(-5.0, 10.0);
    EXPECT_TRUE(p.has_value());
    EXPECT_NEAR(p->X(), -5.0, 1e-9);

    auto f = c.frameAt(-5.0, 10.0);
    EXPECT_TRUE(f.has_value());
    EXPECT_NEAR(f->origin.X(), -5.0, 1e-9);
    // Tangent phải giữ nguyên hướng của segment đầu.
    EXPECT_NEAR(gp_Vec(f->tangent).Dot(gp_Vec(1, 0, 0)), 1.0, 1e-9);
    return 0;
}

static int testBeyondEndWithinOverhangExtrapolates() {
    TubeCAD::Export::DevelopedCenterline c;
    EXPECT_TRUE(c.buildFromSegments(straightSegments()));
    auto p = c.pointAt(107.0, 10.0);
    EXPECT_TRUE(p.has_value());
    EXPECT_NEAR(p->X(), 107.0, 1e-9);
    return 0;
}

static int testOverhangZeroKeepsOldBehaviour() {
    TubeCAD::Export::DevelopedCenterline c;
    EXPECT_TRUE(c.buildFromSegments(straightSegments()));
    EXPECT_TRUE(!c.pointAt(-5.0).has_value());
    EXPECT_TRUE(!c.frameAt(-5.0).has_value());
    EXPECT_TRUE(!c.pointAt(105.0).has_value());
    return 0;
}

static int testOutsideOverhangStillRejected() {
    TubeCAD::Export::DevelopedCenterline c;
    EXPECT_TRUE(c.buildFromSegments(straightSegments()));
    EXPECT_TRUE(!c.pointAt(-15.0, 10.0).has_value());
    EXPECT_TRUE(!c.frameAt(115.0, 10.0).has_value());
    return 0;
}

int main() {
    if (int r = testNegativeSWithinOverhangExtrapolates()) return r;
    if (int r = testBeyondEndWithinOverhangExtrapolates()) return r;
    if (int r = testOverhangZeroKeepsOldBehaviour()) return r;
    if (int r = testOutsideOverhangStillRejected()) return r;
    std::cout << "test_developed_centerline_overhang OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_developed_centerline_overhang
```

Expected: FAIL khi compile — `pointAt` không nhận 2 tham số.

- [ ] **Step 3: Change the declarations**

Trong `src/core/export/DevelopedCenterline.h`, thay ba dòng 38-40:

```cpp
    std::optional<gp_Pnt> pointAt(double sMm, double allowedOverhangMm = 0.0) const;
    std::optional<TubeFrame> frameAt(double sMm, double allowedOverhangMm = 0.0) const;
    std::optional<double> projectPointToS(const gp_Pnt& point) const;
```

- [ ] **Step 4: Implement extrapolation**

Trong `DevelopedCenterline.cpp`, thay phần đầu của `pointAt` và `frameAt`. Thêm helper trong anonymous namespace:

```cpp
// Trả về offset ngoài miền: <0 nếu trước đầu A, >0 nếu sau đầu B, 0 nếu trong miền.
double outOfRangeOffset(double sMm, double totalLengthMm) {
    if (sMm < 0.0) {
        return sMm;
    }
    if (sMm > totalLengthMm) {
        return sMm - totalLengthMm;
    }
    return 0.0;
}
```

`pointAt` trở thành:

```cpp
std::optional<gp_Pnt> DevelopedCenterline::pointAt(double sMm, double allowedOverhangMm) const {
    if (m_segments.empty()) {
        return std::nullopt;
    }

    const double budget = std::max(0.0, allowedOverhangMm) + kDistanceToleranceMm;
    const double offset = outOfRangeOffset(sMm, m_totalLengthMm);
    if (std::abs(offset) > budget) {
        return std::nullopt;
    }

    if (offset < 0.0) {
        const DevelopedSegment& first = m_segments.front();
        return first.p1.Translated(gp_Vec(first.startFrame.tangent) * offset);
    }
    if (offset > 0.0) {
        const DevelopedSegment& last = m_segments.back();
        const std::optional<gp_Pnt> endPoint = pointOnSegment(last, last.sEndMm);
        if (!endPoint.has_value()) {
            return std::nullopt;
        }
        return endPoint->Translated(gp_Vec(last.endFrame.tangent) * offset);
    }

    const double clampedS = clampS(sMm, 0.0, m_totalLengthMm);
    for (const DevelopedSegment& segment : m_segments) {
        if (clampedS <= segment.sEndMm + kDistanceToleranceMm) {
            return pointOnSegment(segment, clampedS);
        }
    }
    return pointOnSegment(m_segments.back(), clampedS);
}
```

`frameAt` dùng cùng cấu trúc: khi `offset != 0`, lấy `startFrame` của segment đầu (hoặc `endFrame` của segment cuối), giữ nguyên `tangent/normal/binormal`, chỉ dịch `origin` theo `tangent * offset`. Đoạn thẳng không xoay frame nên ngoại suy tuyến tính là đúng; nếu segment đầu/cuối là **arc**, ngoại suy theo tangent tại endpoint đó (tiếp tuyến thẳng, không kéo dài cung) và thêm warning vào diagnostics của caller — Spec 03 §2.1 chỉ yêu cầu overhang ở đầu ống, nơi luôn là đoạn thẳng trong phạm vi MVP.

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_developed_centerline_overhang
ctest --test-dir build -C Release -R DevelopedCenterlineOverhangTest --output-on-failure
```

Expected: PASS.

- [ ] **Step 6: Verify no regression**

```
ctest --test-dir build -C Release --output-on-failure
```

Expected: `test_straight_notched_export` và `test_step_only_tube_unfolder` vẫn PASS — default `allowedOverhangMm = 0.0` giữ nguyên hành vi.

- [ ] **Step 7: Commit**

```bash
git add src/core/export/DevelopedCenterline.h src/core/export/DevelopedCenterline.cpp \
        tests/Unit/test_developed_centerline_overhang.cpp tests/CMakeLists.txt
git commit -m "feat(export): allow frameAt/pointAt beyond datum within allowed overhang"
```

---

## Task 3: Cổng `droppedPointCount` trong cut classifier

Spec 04 §3.1(c): classifier hiện loại điểm ngoài band bán kính rồi **vẫn phân loại tiếp** trên phần còn lại (`OuterSurfaceCutTopology.cpp:80-93`, `:102-133`).

**Files:**
- Modify: `src/core/export/OuterSurfaceCutTopology.h` (thêm 2 field vào `OuterSurfaceCutStats`)
- Modify: `src/core/export/OuterSurfaceCutTopology.cpp:90-133`
- Test: `tests/Unit/test_cut_topology_gate.cpp`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `ToleranceProfile::maxDroppedPointRatio` từ Task 1.
- Produces: `OuterSurfaceCutStats::droppedPointRatio` (double) và `classificationRejected` (bool). Task 16 đọc `classificationRejected` để đặt `laserExportEligible = false`.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_cut_topology_gate.cpp`:

```cpp
#include <core/export/OuterSurfaceCutTopology.h>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD::Export;

// 10 điểm, n điểm đầu bị đặt lệch bán kính ra ngoài band.
static OuterSurfaceCutInput makeInput(int offRadiusCount) {
    OuterSurfaceCutInput in;
    in.developedLengthMm = 200.0;
    in.outerRadiusMm = 25.0;
    in.sourceFeature = QStringLiteral("cut_1");
    in.sourceLoop.id = QStringLiteral("loop_1");
    for (int i = 0; i < 10; ++i) {
        MaterialPoint p;
        p.sMm = 80.0 + i * 1.0;
        p.thetaRad = 0.1 * i;
        p.radiusMm = (i < offRadiusCount) ? 18.0 : 25.0;   // 18mm nằm ngoài band 0.75mm
        in.sourceLoop.materialPoints.push_back(p);
    }
    return in;
}

static int testCleanLoopIsClassified() {
    const OuterSurfaceCutResult r = OuterSurfaceCutClassifier().classify(makeInput(0));
    EXPECT_NEAR(r.stats.droppedPointRatio, 0.0, 1e-12);
    EXPECT_TRUE(!r.stats.classificationRejected);
    EXPECT_TRUE(r.stats.kind == OuterSurfaceCutKind::ClosedSideHole);
    return 0;
}

static int testDroppedPointsBlockClassification() {
    const OuterSurfaceCutResult r = OuterSurfaceCutClassifier().classify(makeInput(3));
    EXPECT_NEAR(r.stats.droppedPointRatio, 0.3, 1e-12);
    EXPECT_TRUE(r.stats.classificationRejected);
    EXPECT_TRUE(r.stats.kind == OuterSurfaceCutKind::Unknown);
    EXPECT_TRUE(!r.stats.warnings.isEmpty());
    return 0;
}

int main() {
    if (int r = testCleanLoopIsClassified()) return r;
    if (int r = testDroppedPointsBlockClassification()) return r;
    std::cout << "test_cut_topology_gate OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_cut_topology_gate
```

Expected: FAIL — `droppedPointRatio` và `classificationRejected` chưa tồn tại.

- [ ] **Step 3: Add the fields**

Trong `src/core/export/OuterSurfaceCutTopology.h`, thêm vào `OuterSurfaceCutStats`:

```cpp
    double droppedPointRatio = 0.0;
    bool classificationRejected = false;
```

- [ ] **Step 4: Apply the gate**

Trong `OuterSurfaceCutTopology.cpp`, ngay sau khi `droppedPointCount` được tính (hiện ở dòng 91), thêm:

```cpp
    result.stats.droppedPointRatio = result.stats.sourcePointCount > 0
        ? static_cast<double>(result.stats.droppedPointCount) /
          static_cast<double>(result.stats.sourcePointCount)
        : 0.0;
```

Rồi **trước** khối phân loại `kind` (hiện bắt đầu ở dòng 112), thêm cổng:

```cpp
    if (result.stats.droppedPointRatio > input.tolerances.maxDroppedPointRatio) {
        result.stats.classificationRejected = true;
        result.stats.kind = OuterSurfaceCutKind::Unknown;
        result.stats.isClosed = false;
        result.stats.warnings << QStringLiteral(
            "OD-only cut classifier dropped %1 of %2 points (ratio %3 > %4); "
            "classification rejected instead of proceeding on survivors.")
            .arg(result.stats.droppedPointCount)
            .arg(result.stats.sourcePointCount)
            .arg(result.stats.droppedPointRatio, 0, 'f', 4)
            .arg(input.tolerances.maxDroppedPointRatio, 0, 'f', 4);
        return result;
    }
```

Trả về sớm là cố ý: Spec 04 §3.1(c) cấm nhận `kind` rồi dựng tiếp.

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_cut_topology_gate
ctest --test-dir build -C Release -R CutTopologyGateTest --output-on-failure
```

Expected: PASS.

- [ ] **Step 6: Check existing tests for newly-rejected loops**

```
ctest --test-dir build -C Release --output-on-failure
```

Nếu một test cũ fail vì loop của nó vượt ngưỡng 2%: **không** nâng `maxDroppedPointRatio` để pass. Kiểm tra loop đó có thật sự sạch không. Nếu fixture cũ vốn có điểm lệch bán kính, sửa fixture; nếu nó là ca hợp lệ mà band 0.75mm quá chặt, ghi lại và đưa ra user quyết định — Spec 04 §7 cấm nâng ngưỡng ngầm để pass.

- [ ] **Step 7: Commit**

```bash
git add src/core/export/OuterSurfaceCutTopology.h src/core/export/OuterSurfaceCutTopology.cpp \
        tests/Unit/test_cut_topology_gate.cpp tests/CMakeLists.txt
git commit -m "feat(export): reject cut classification when too many OD points are dropped"
```

---

## Task 4: Bỏ clamp `s` âm thầm trong `seamSafeUvPath`

Spec 04 §3.1(b): `OuterSurfaceCamSafeCylinderBuilder.cpp:493` kéo mọi điểm ngoài miền về biên, không warning, không đếm.

Phân biệt hai trường hợp: lệch **trong** `endpointJoinMm` là sai số số học, snap về biên là hợp lệ; lệch **ngoài** ngưỡng là dữ liệu sai, phải thành `unresolved`.

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.h` (thêm `tolerances` vào `OuterSurfaceCamSafeCylinderInput`)
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp:472-534` (`seamSafeUvPath`)
- Test: `tests/Unit/test_camsafe_builder_gates.cpp`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `ToleranceProfile::endpointJoinMm` từ Task 1.
- Produces: `OuterSurfaceCamSafeCylinderInput::tolerances`. Task 5 dùng lại cùng field. Task 15 truyền profile xuống từ session.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_camsafe_builder_gates.cpp` (file này sẽ chứa cả test của Task 5):

```cpp
#include <core/export/OuterSurfaceCamSafeCylinderBuilder.h>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

using namespace TubeCAD::Export;

static OuterSurfaceLaserPathStats makeClosedHole(double sCenter, double thetaCenter) {
    OuterSurfaceLaserPathStats p;
    p.id = QStringLiteral("hole_1");
    for (int i = 0; i < 16; ++i) {
        const double a = 2.0 * M_PI * i / 16.0;
        MaterialPoint m;
        m.sMm = sCenter + 5.0 * std::cos(a);
        m.thetaRad = thetaCenter + 0.2 * std::sin(a);
        m.radiusMm = 25.0;
        p.developedPoints.push_back(m);
    }
    return p;
}

static OuterSurfaceCamSafeCylinderInput baseInput() {
    OuterSurfaceCamSafeCylinderInput in;
    in.developedLengthMm = 200.0;
    in.outerRadiusMm = 25.0;
    return in;
}

// Điểm lệch 0.005mm ngoài miền là sai số số học — vẫn dựng được.
static int testTinyOutOfRangeIsSnapped() {
    OuterSurfaceCamSafeCylinderInput in = baseInput();
    OuterSurfaceLaserPathStats hole = makeClosedHole(100.0, 0.0);
    hole.developedPoints.front().sMm = -0.005;
    in.sideNotches.push_back(hole);

    const OuterSurfaceCamSafeCylinderResult r = OuterSurfaceCamSafeCylinderBuilder().build(in);
    EXPECT_TRUE(!r.shape.IsNull());
    return 0;
}

// Điểm lệch 5mm ngoài miền là dữ liệu sai — phải báo, không kéo về biên.
static int testLargeOutOfRangeIsReportedNotClamped() {
    OuterSurfaceCamSafeCylinderInput in = baseInput();
    OuterSurfaceLaserPathStats hole = makeClosedHole(100.0, 0.0);
    hole.developedPoints.front().sMm = -5.0;
    in.sideNotches.push_back(hole);

    const OuterSurfaceCamSafeCylinderResult r = OuterSurfaceCamSafeCylinderBuilder().build(in);
    bool mentionsOutside = false;
    for (const QString& w : r.warnings) {
        if (w.contains(QStringLiteral("outside"), Qt::CaseInsensitive)) {
            mentionsOutside = true;
        }
    }
    EXPECT_TRUE(mentionsOutside);
    return 0;
}

int main() {
    if (int r = testTinyOutOfRangeIsSnapped()) return r;
    if (int r = testLargeOutOfRangeIsReportedNotClamped()) return r;
    std::cout << "test_camsafe_builder_gates OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_camsafe_builder_gates
ctest --test-dir build -C Release -R CamSafeBuilderGatesTest --output-on-failure
```

Expected: `testLargeOutOfRangeIsReportedNotClamped` FAIL — không có warning nào chứa "outside" vì điểm bị clamp im lặng.

- [ ] **Step 3: Add tolerances to the input struct**

Trong `src/core/export/OuterSurfaceCamSafeCylinderBuilder.h`:

```cpp
#include <core/tube/ToleranceProfile.h>
// ... trong OuterSurfaceCamSafeCylinderInput:
    TubeCAD::Tube::ToleranceProfile tolerances =
        TubeCAD::Tube::ToleranceProfile::defaults();
```

- [ ] **Step 4: Replace the clamp with a gate**

Trong `OuterSurfaceCamSafeCylinderBuilder.cpp`, thêm tham số cho `seamSafeUvPath`:

```cpp
std::vector<gp_Pnt2d> seamSafeUvPath(const OuterSurfaceLaserPathStats& slot,
                                     double seamOffset,
                                     double developedLengthMm,
                                     double snapToleranceMm,
                                     QStringList& warnings,
                                     const QString& context) {
```

Thay dòng 493 (`uv.SetY(std::max(...))`) bằng:

```cpp
        if (uv.Y() < -snapToleranceMm ||
            uv.Y() > developedLengthMm + snapToleranceMm) {
            warnings << QStringLiteral(
                "%1 has an OD path point at s=%2 mm outside [0, %3] beyond the %4 mm "
                "snap tolerance; point left unresolved instead of clamped.")
                .arg(context)
                .arg(uv.Y(), 0, 'f', 4)
                .arg(developedLengthMm, 0, 'f', 4)
                .arg(snapToleranceMm, 0, 'f', 4);
            return {};
        }
        uv.SetY(std::max(0.0, std::min(developedLengthMm, uv.Y())));
```

Cập nhật mọi call site của `seamSafeUvPath` để truyền `input.tolerances.endpointJoinMm`. Dùng grep để tìm hết, đừng sửa thủ công từng chỗ theo ký ức.

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_camsafe_builder_gates
ctest --test-dir build -C Release -R CamSafeBuilderGatesTest --output-on-failure
```

Expected: PASS cả hai test.

- [ ] **Step 6: Verify no regression**

```
ctest --test-dir build -C Release --output-on-failure
```

Nếu một test cũ fail vì path của nó vốn vượt miền: đó là phát hiện thật, không phải hồi quy. Ghi lại giá trị lệch và xử theo Step 6 của Task 3 — không nâng `endpointJoinMm` để pass.

- [ ] **Step 7: Commit**

```bash
git add src/core/export/OuterSurfaceCamSafeCylinderBuilder.h \
        src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp \
        tests/Unit/test_camsafe_builder_gates.cpp tests/CMakeLists.txt
git commit -m "fix(export): report out-of-range OD path points instead of clamping silently"
```

---

## Task 5: Cổng đơn trị theta cho cope path

Spec 04 §3.1(a): `sortedFullWrapUv` (`:734-753`) sort cope theo theta rồi `yAtU` (`:773-790`) nội suy **một** `s` cho mỗi theta. Biên quay lại theo theta bị reshape âm thầm.

MVP chọn phương án giới hạn class cope kèm cổng kiểm tra, không viết lại builder.

**Files:**
- Modify: `src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp` (thêm helper + gọi trong `build()`)
- Test: `tests/Unit/test_camsafe_builder_gates.cpp` (thêm 2 test)

**Interfaces:**
- Consumes: `OuterSurfaceCamSafeCylinderInput::tolerances` từ Task 4.
- Produces: warning chứa chuỗi `"not single-valued in theta"` khi cope bị từ chối. Task 16 map warning này thành `laserExportEligible = false`.

- [ ] **Step 1: Write the failing tests**

Thêm vào `tests/Unit/test_camsafe_builder_gates.cpp`:

```cpp
// Cope full-wrap đơn trị theo theta: s biến thiên trơn theo theta.
static OuterSurfaceLaserPathStats makeMonotonicCope(double sBase) {
    OuterSurfaceLaserPathStats p;
    p.id = QStringLiteral("cope_start");
    for (int i = 0; i <= 32; ++i) {
        const double th = 2.0 * M_PI * i / 32.0;
        MaterialPoint m;
        m.sMm = sBase + 8.0 * (1.0 - std::cos(th)) * 0.5;
        m.thetaRad = th;              // theta tăng đơn điệu
        m.radiusMm = 25.0;
        p.developedPoints.push_back(m);
    }
    return p;
}

// Cope có theta đảo chiều giữa đường: s(theta) đa trị.
static OuterSurfaceLaserPathStats makeReversingCope(double sBase) {
    OuterSurfaceLaserPathStats p = makeMonotonicCope(sBase);
    // Chèn đoạn quay lại: theta giảm rồi tăng lại.
    MaterialPoint back = p.developedPoints[20];
    back.thetaRad = p.developedPoints[16].thetaRad;
    back.sMm += 6.0;
    p.developedPoints.insert(p.developedPoints.begin() + 21, back);
    return p;
}

static int testMonotonicCopeIsAccepted() {
    OuterSurfaceCamSafeCylinderInput in = baseInput();
    in.startCope = makeMonotonicCope(0.0);
    const OuterSurfaceCamSafeCylinderResult r = OuterSurfaceCamSafeCylinderBuilder().build(in);
    for (const QString& w : r.warnings) {
        EXPECT_TRUE(!w.contains(QStringLiteral("not single-valued in theta")));
    }
    return 0;
}

static int testReversingCopeIsRejected() {
    OuterSurfaceCamSafeCylinderInput in = baseInput();
    in.startCope = makeReversingCope(0.0);
    const OuterSurfaceCamSafeCylinderResult r = OuterSurfaceCamSafeCylinderBuilder().build(in);
    bool rejected = false;
    for (const QString& w : r.warnings) {
        if (w.contains(QStringLiteral("not single-valued in theta"))) {
            rejected = true;
        }
    }
    EXPECT_TRUE(rejected);
    EXPECT_TRUE(r.shape.IsNull());
    return 0;
}
```

Thêm vào `main()`:

```cpp
    if (int r = testMonotonicCopeIsAccepted()) return r;
    if (int r = testReversingCopeIsRejected()) return r;
```

- [ ] **Step 2: Run tests to verify they fail**

```
cmake --build build --config Release --target test_camsafe_builder_gates
ctest --test-dir build -C Release -R CamSafeBuilderGatesTest --output-on-failure
```

Expected: `testReversingCopeIsRejected` FAIL — builder hiện sort rồi dựng, không từ chối.

- [ ] **Step 3: Add the monotonicity check**

Trong `OuterSurfaceCamSafeCylinderBuilder.cpp`, thêm vào anonymous namespace cạnh `unwrapNear`:

```cpp
/// Cope path phải đơn trị theo theta vì sortedFullWrapUv sort theo theta và
/// yAtU nội suy một s cho mỗi theta. Spec 04 §3.1(a).
bool isCopeSingleValuedInTheta(const OuterSurfaceLaserPathStats& path,
                               double toleranceRad) {
    if (path.developedPoints.size() < 3) {
        return true;
    }
    double previous = path.developedPoints.front().thetaRad;
    int sign = 0;
    for (size_t i = 1; i < path.developedPoints.size(); ++i) {
        const double current = unwrapNear(path.developedPoints[i].thetaRad, previous);
        const double delta = current - previous;
        if (std::abs(delta) > toleranceRad) {
            const int currentSign = delta > 0.0 ? 1 : -1;
            if (sign != 0 && currentSign != sign) {
                return false;   // theta đảo chiều → s(theta) đa trị
            }
            sign = currentSign;
        }
        previous = current;
    }
    return true;
}
```

Trong `OuterSurfaceCamSafeCylinderBuilder::build()`, **trước** mọi nhánh dựng shape:

```cpp
    const double thetaTol = input.tolerances.clockingDeg * M_PI / 180.0;
    for (const auto& copeRef : {input.startCope, input.endCope}) {
        if (!copeRef.has_value()) {
            continue;
        }
        if (!isCopeSingleValuedInTheta(*copeRef, thetaTol)) {
            out.warnings << QStringLiteral(
                "Cope path %1 is not single-valued in theta; the CAM-safe builder "
                "sorts cope points by theta and would reshape this boundary. "
                "Classify as unsupported instead.")
                .arg(copeRef->id.isEmpty() ? QStringLiteral("(unnamed)") : copeRef->id);
            return out;   // out.shape vẫn null
        }
    }
```

Tên biến `out` phải khớp biến result thực tế trong `build()` — đọc hàm trước khi chèn.

- [ ] **Step 4: Run tests to verify they pass**

```
ctest --test-dir build -C Release -R CamSafeBuilderGatesTest --output-on-failure
```

Expected: PASS cả 4 test trong file.

- [ ] **Step 5: Verify no regression**

```
ctest --test-dir build -C Release --output-on-failure
```

Các test cope hiện có dùng biên đơn trị nên phải vẫn PASS. Nếu một test cũ bị từ chối, đó là ca mà builder vốn đang reshape âm thầm — ghi lại, không nới ngưỡng.

- [ ] **Step 6: Commit**

```bash
git add src/core/export/OuterSurfaceCamSafeCylinderBuilder.cpp \
        tests/Unit/test_camsafe_builder_gates.cpp
git commit -m "fix(export): reject cope paths that are not single-valued in theta"
```

---

## Task 6: Pin schema, units và precision khi ghi STEP

Spec 04 §9.1: `StraightTubeStepWriter.cpp:244-245` dùng `STEPControl_AsIs` và không đặt `Interface_Static` nào, nên schema/units/precision lấy default OCCT. §7 lại yêu cầu re-import so biên trong `0.05 mm`.

**Files:**
- Modify: `src/core/export/StraightTubeStepWriter.h` (thêm struct tham số)
- Modify: `src/core/export/StraightTubeStepWriter.cpp:234-271`
- Test: `tests/Unit/test_step_writer_schema.cpp`
- Modify: `tests/CMakeLists.txt`

**Interfaces:**
- Produces: `StepWriteSettings{ QString schema; QString unit; int precisionMode; double precisionValue; }` và `writeStep(..., const StepWriteSettings&)`. Task 17 truyền settings này và ghi chúng vào report.

- [ ] **Step 1: Write the failing test**

`tests/Unit/test_step_writer_schema.cpp`:

```cpp
#include <core/export/StraightTubeStepWriter.h>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <gp_Ax3.hxx>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

static TopoDS_Shape analyticCylinderFace() {
    Handle(Geom_CylindricalSurface) surface =
        new Geom_CylindricalSurface(gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), 25.0);
    return BRepBuilderAPI_MakeFace(surface, 0.0, 2.0 * M_PI, 0.0, 100.0, 1.0e-6).Face();
}

static int testSchemaIsPinnedAndSurfaceStaysAnalytic() {
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    const QString path = QDir(dir.path()).filePath(QStringLiteral("out.step"));

    TubeCAD::Export::StepWriteSettings settings;   // defaults: AP214, MM
    QStringList warnings;
    TubeCAD::Export::StraightTubeStepWriter writer;
    EXPECT_TRUE(writer.writeStep(analyticCylinderFace(), {}, path, false, settings, warnings));

    QFile f(path);
    EXPECT_TRUE(f.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString text = QString::fromLatin1(f.readAll());

    EXPECT_TRUE(text.contains(QStringLiteral("AP214")));
    EXPECT_TRUE(text.contains(QStringLiteral("CYLINDRICAL_SURFACE")));
    // Không được tessellate mặt trụ thành lưới.
    EXPECT_TRUE(!text.contains(QStringLiteral("TRIANGULATED_SURFACE_SET")));
    return 0;
}

int main() {
    if (int r = testSchemaIsPinnedAndSurfaceStaysAnalytic()) return r;
    std::cout << "test_step_writer_schema OK" << std::endl;
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

```
cmake --build build --config Release --target test_step_writer_schema
```

Expected: FAIL khi compile — `StepWriteSettings` chưa tồn tại và `writeStep` chưa nhận tham số đó.

- [ ] **Step 3: Add the settings struct**

Trong `src/core/export/StraightTubeStepWriter.h`:

```cpp
namespace TubeCAD::Export {

/// Spec 04 §9.1 — pin tham số ghi STEP để re-import so sánh được ổn định.
struct StepWriteSettings {
    QString schema = QStringLiteral("AP214IS");
    QString unit = QStringLiteral("MM");
    int precisionMode = 2;            // 2 = dùng precisionValue của session
    double precisionValue = 1.0e-5;   // mm
    QJsonObject toJson() const;
};
```

Thêm overload `writeStep(..., const StepWriteSettings& settings, QStringList& warnings)`. Giữ overload cũ gọi vào overload mới với `StepWriteSettings{}` để không phải sửa mọi call site trong một lần.

- [ ] **Step 4: Set the static parameters before writing**

Trong `StraightTubeStepWriter.cpp`, thêm `#include <Interface_Static.hxx>` và đặt tham số **trước** khi tạo `STEPControl_Writer`:

```cpp
    Interface_Static::SetCVal("write.step.schema",
                              settings.schema.toLatin1().constData());
    Interface_Static::SetCVal("write.step.unit",
                              settings.unit.toLatin1().constData());
    Interface_Static::SetIVal("write.precision.mode", settings.precisionMode);
    Interface_Static::SetRVal("write.precision.val", settings.precisionValue);
    Interface_Static::SetIVal("write.surfacecurve.mode", 0);
```

**Xác minh tên và miền giá trị của từng tham số trong tài liệu OCCT 7.9 trước khi chốt.** `write.step.schema` nhận các giá trị dạng `AP203` / `AP214CD` / `AP214DIS` / `AP214IS` / `AP242DIS`; `write.precision.mode` có nhiều nghĩa tùy phiên bản. Nếu một tên không tồn tại trong 7.9, `SetCVal` sẽ im lặng không có tác dụng — test ở Step 1 là thứ phát hiện điều đó, đừng bỏ qua khi nó fail.

Giữ `STEPControl_AsIs` cho `Transfer`: nó truyền shape ở dạng hiện có, phù hợp với yêu cầu giữ analytic. Vấn đề trước đây là **thiếu** static params, không phải bản thân `AsIs`.

- [ ] **Step 5: Run test to verify it passes**

```
cmake --build build --config Release --target test_step_writer_schema
ctest --test-dir build -C Release -R StepWriterSchemaTest --output-on-failure
```

Expected: PASS. Nếu `AP214` không xuất hiện trong file, tên tham số sai — sửa tên, không sửa assert.

- [ ] **Step 6: Verify no regression**

```
ctest --test-dir build -C Release --output-on-failure
```

Expected: các test export cũ vẫn PASS qua overload cũ.

- [ ] **Step 7: Commit**

```bash
git add src/core/export/StraightTubeStepWriter.h src/core/export/StraightTubeStepWriter.cpp \
        tests/Unit/test_step_writer_schema.cpp tests/CMakeLists.txt
git commit -m "feat(export): pin STEP schema, unit and precision when writing"
```

---

## M0 exit criteria

- Sáu task commit xong, mỗi test mới được gọi thật trong `main()` và đăng ký trong CTest.
- `ctest --test-dir build -C Release --output-on-failure` pass toàn bộ.
- Không có ngưỡng nào bị nới để pass. Mọi ca bị cổng mới từ chối được ghi lại để user xem, kể cả khi nó là fixture cũ.
- Sau M0, `OuterSurfaceCutTopology` và `OuterSurfaceCamSafeCylinderBuilder` không còn hành vi nào trái Spec 04 §3.1.
