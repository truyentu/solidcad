#include <core/tube/TubeDatumResolver.h>

#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD::Tube;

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
    const DatumResult result = TubeDatumResolver().resolve(lineThenBend(), 25.0);
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.datum.angularZeroSource == QStringLiteral("firstBendExtrados"));
    EXPECT_TRUE(result.datum.ybcExportable);
    EXPECT_NEAR(gp_Vec(result.datum.angularZero).Dot(gp_Vec(0, -1, 0)), 1.0, 1.0e-9);
    EXPECT_NEAR(gp_Vec(result.datum.feedDirection).Dot(gp_Vec(1, 0, 0)), 1.0, 1.0e-9);
    EXPECT_NEAR(gp_Vec(result.datum.angularZero).Dot(gp_Vec(result.datum.feedDirection)), 0.0, 1.0e-9);
    EXPECT_NEAR(gp_Vec(result.datum.angularPositive).Dot(gp_Vec(0, 0, -1)), 1.0, 1.0e-9);
    EXPECT_NEAR(result.datum.origin.X(), 0.0, 1.0e-9);
    return 0;
}

static int testOverhangFromMiterLimit() {
    DatumOptions options;
    options.maxEndMiterAngleDeg = 45.0;
    const DatumResult result = TubeDatumResolver().resolve(lineThenBend(), 20.0, options);
    EXPECT_TRUE(result.success);
    EXPECT_NEAR(result.datum.allowedOverhangStartMm, 20.0, 1.0e-9);
    EXPECT_NEAR(result.datum.allowedOverhangEndMm, 20.0, 1.0e-9);
    return 0;
}

static int testNoBendIsArbitraryAndNotYbcExportable() {
    const std::vector<ReferenceSegment> onlyLine = {lineThenBend().front()};
    const DatumResult result = TubeDatumResolver().resolve(onlyLine, 25.0);
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.datum.angularZeroSource == QStringLiteral("arbitrary"));
    EXPECT_TRUE(!result.datum.ybcExportable);
    EXPECT_TRUE(!result.warnings.isEmpty());
    return 0;
}

static int testEmptyChainFails() {
    const DatumResult result = TubeDatumResolver().resolve({}, 25.0);
    EXPECT_TRUE(!result.success);
    EXPECT_TRUE(!result.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int result = testAngularZeroIsFirstBendExtrados()) return result;
    if (int result = testOverhangFromMiterLimit()) return result;
    if (int result = testNoBendIsArbitraryAndNotYbcExportable()) return result;
    if (int result = testEmptyChainFails()) return result;
    std::cout << "test_tube_datum_resolver OK" << std::endl;
    return 0;
}
