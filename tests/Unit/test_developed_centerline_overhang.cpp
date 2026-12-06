#include <core/export/DevelopedCenterline.h>

#include <cmath>
#include <iostream>
#include <limits>

#define EXPECT_TRUE(e) \
    do { if (!(e)) { std::cerr << "FAIL " #e " line " << __LINE__ << std::endl; return 1; } } while (0)
#define EXPECT_NEAR(a,b,t) \
    do { const double error = std::abs((a) - (b)); \
        if (!std::isfinite(error) || error > (t)) { \
            std::cerr << "FAIL NEAR line " << __LINE__ << std::endl; return 1; } } while (0)

using TubeCAD::Export::DevelopedCenterline;

static CenterlineSegment makeLine(const gp_Pnt& a, const gp_Pnt& b) {
    CenterlineSegment line;
    line.p1 = a;
    line.p2 = b;
    return line;
}

static int testOverhangAtBothStraightEnds() {
    DevelopedCenterline line;
    EXPECT_TRUE(line.buildFromSegments({makeLine(gp_Pnt(0, 0, 0), gp_Pnt(100, 0, 0))}));
    const auto start = line.pointAt(-5.0, 10.0);
    const auto end = line.pointAt(107.0, 10.0);
    EXPECT_TRUE(start && end);
    EXPECT_NEAR(start->X(), -5.0, 1e-9);
    EXPECT_NEAR(end->X(), 107.0, 1e-9);
    for (const double s : {-10.0, -5.0, 0.0, 50.0, 100.0, 107.0, 110.0}) {
        const auto point = line.pointAt(s, 10.0);
        const auto frame = line.frameAt(s, 10.0);
        EXPECT_TRUE(point && frame);
        EXPECT_NEAR(point->Distance(frame->origin), 0.0, 1e-9);
        EXPECT_NEAR(frame->tangent.X(), 1.0, 1e-9);
    }
    EXPECT_TRUE(!line.pointAt(-10.01, 10.0).has_value());
    EXPECT_TRUE(!line.frameAt(110.01, 10.0).has_value());
    EXPECT_TRUE(!line.pointAt(-5.0).has_value());
    EXPECT_TRUE(!line.frameAt(105.0).has_value());
    // Mặc định vẫn snap sai số rất nhỏ ở hai đầu như API cũ.
    EXPECT_NEAR(line.pointAt(-1e-8)->X(), 0.0, 1e-12);
    EXPECT_NEAR(line.frameAt(100.0 + 1e-8)->origin.X(), 100.0, 1e-12);
    return 0;
}

static int testExtrapolationUsesLocalTangentAndPreservesFrame() {
    DevelopedCenterline line;
    EXPECT_TRUE(line.buildFromSegments({makeLine(gp_Pnt(12, 30, -4), gp_Pnt(12, 130, -4))}));
    const auto first = line.frameAt(0.0);
    const auto before = line.frameAt(-8.0, 8.0);
    const auto after = line.frameAt(108.0, 8.0);
    EXPECT_TRUE(first && before && after);
    EXPECT_NEAR(before->origin.Distance(gp_Pnt(12, 22, -4)), 0.0, 1e-9);
    EXPECT_NEAR(after->origin.Distance(gp_Pnt(12, 138, -4)), 0.0, 1e-9);
    EXPECT_NEAR(before->normal.Dot(first->normal), 1.0, 1e-9);
    EXPECT_NEAR(after->binormal.Dot(first->binormal), 1.0, 1e-9);
    EXPECT_NEAR(before->tangent.Dot(first->tangent), 1.0, 1e-9);
    return 0;
}

static int testInvalidQueriesAreRejected() {
    DevelopedCenterline empty;
    EXPECT_TRUE(!empty.pointAt(0.0, 10.0));
    EXPECT_TRUE(!empty.frameAt(0.0, 10.0));
    DevelopedCenterline line;
    EXPECT_TRUE(line.buildFromSegments({makeLine(gp_Pnt(0, 0, 0), gp_Pnt(100, 0, 0))}));
    for (const double bad : {std::numeric_limits<double>::quiet_NaN(),
                             std::numeric_limits<double>::infinity(),
                             -std::numeric_limits<double>::infinity()}) {
        EXPECT_TRUE(!line.pointAt(bad));
        EXPECT_TRUE(!line.frameAt(bad));
        EXPECT_TRUE(!line.pointAt(50.0, bad));
        EXPECT_TRUE(!line.frameAt(50.0, bad));
    }
    EXPECT_TRUE(!line.pointAt(50.0, -1.0));
    EXPECT_TRUE(!line.frameAt(50.0, -1.0));
    return 0;
}

static int testArcEndDoesNotInventStraightSupport() {
    CenterlineSegment arc;
    arc.type = CenterlineSegmentType::Arc;
    arc.center = gp_Pnt(0, 0, 0);
    arc.radius = 100.0;
    arc.normal = gp_Dir(0, 0, 1);
    arc.p1 = gp_Pnt(100, 0, 0);
    arc.p2 = gp_Pnt(100.0 / std::sqrt(2.0), 100.0 / std::sqrt(2.0), 0);
    arc.p3 = gp_Pnt(0, 100, 0);
    DevelopedCenterline centerline;
    EXPECT_TRUE(centerline.buildFromSegments({arc}));
    EXPECT_TRUE(centerline.frameAt(centerline.totalLengthMm()));
    // Chưa có support line ngoài đoạn arc: không tự tạo vật liệu mới bằng ngoại suy.
    EXPECT_TRUE(!centerline.pointAt(-5.0, 10.0));
    EXPECT_TRUE(!centerline.frameAt(-5.0, 10.0));
    EXPECT_TRUE(!centerline.pointAt(centerline.totalLengthMm() + 5.0, 10.0));
    EXPECT_TRUE(!centerline.frameAt(centerline.totalLengthMm() + 5.0, 10.0));
    return 0;
}

int main() {
    if (int r = testOverhangAtBothStraightEnds()) return r;
    if (int r = testExtrapolationUsesLocalTangentAndPreservesFrame()) return r;
    if (int r = testInvalidQueriesAreRejected()) return r;
    if (int r = testArcEndDoesNotInventStraightSupport()) return r;
    std::cout << "test_developed_centerline_overhang OK\n";
    return 0;
}
