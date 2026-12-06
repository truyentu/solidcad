#include <core/export/OuterSurfaceCamSafeCylinderBuilder.h>

#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

using namespace TubeCAD::Export;

static OuterSurfaceLaserPathStats makeEndOpenSlot() {
    OuterSurfaceLaserPathStats path;
    path.id = QStringLiteral("end_open_slot");
    path.developedPoints = {
        {100.0, -0.20, 25.0},
        {82.0, -0.42, 25.0},
        {44.0, -0.40, 25.0},
        {25.0, -0.58, 25.0},
        {62.0, -0.70, 25.0},
        {100.0, -0.76, 25.0}
    };
    return path;
}

static OuterSurfaceCamSafeCylinderInput baseInput() {
    OuterSurfaceCamSafeCylinderInput in;
    in.developedLengthMm = 100.0;
    in.outerRadiusMm = 25.0;
    return in;
}

static int testTinyOutOfRangeIsSnapped() {
    OuterSurfaceCamSafeCylinderInput in = baseInput();
    OuterSurfaceLaserPathStats slot = makeEndOpenSlot();
    slot.developedPoints.front().sMm = 100.005;
    in.endOpenSlots.push_back(slot);

    const OuterSurfaceCamSafeCylinderResult r = OuterSurfaceCamSafeCylinderBuilder().build(in);
    EXPECT_TRUE(!r.shape.IsNull());
    return 0;
}

static int testLargeOutOfRangeIsReportedNotClamped() {
    OuterSurfaceCamSafeCylinderInput in = baseInput();
    OuterSurfaceLaserPathStats slot = makeEndOpenSlot();
    slot.developedPoints.front().sMm = 105.0;
    in.endOpenSlots.push_back(slot);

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

static int testThroughSlotAlsoReportsOutOfRange() {
    OuterSurfaceCamSafeCylinderInput in = baseInput();
    OuterSurfaceLaserPathStats slot = makeEndOpenSlot();
    for (MaterialPoint& point : slot.developedPoints) {
        point.sMm = -5.0;
    }
    in.throughSlots.push_back(slot);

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

static OuterSurfaceLaserPathStats makeMonotonicCope(double sBase) {
    OuterSurfaceLaserPathStats p;
    p.id = QStringLiteral("cope_start");
    for (int i = 0; i <= 32; ++i) {
        const double th = 2.0 * M_PI * i / 32.0;
        MaterialPoint m;
        m.sMm = sBase + 8.0 * (1.0 - std::cos(th)) * 0.5;
        m.thetaRad = th;
        m.radiusMm = 25.0;
        p.developedPoints.push_back(m);
    }
    return p;
}

static OuterSurfaceLaserPathStats makeReversingCope(double sBase) {
    OuterSurfaceLaserPathStats p = makeMonotonicCope(sBase);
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
    return 0;
}

int main() {
    if (int r = testTinyOutOfRangeIsSnapped()) return r;
    if (int r = testLargeOutOfRangeIsReportedNotClamped()) return r;
    if (int r = testThroughSlotAlsoReportsOutOfRange()) return r;
    if (int r = testMonotonicCopeIsAccepted()) return r;
    if (int r = testReversingCopeIsRejected()) return r;
    std::cout << "test_camsafe_builder_gates OK" << std::endl;
    return 0;
}

