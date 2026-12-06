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

static ReferenceSegment line(const gp_Pnt& start,
                             const gp_Pnt& end,
                             const gp_Dir& tangent,
                             double sStartMm) {
    ReferenceSegment segment;
    segment.type = ReferenceSegmentType::Line;
    segment.startPoint = start;
    segment.endPoint = end;
    segment.startTangent = tangent;
    segment.endTangent = tangent;
    segment.lengthMm = start.Distance(end);
    segment.sStartMm = sStartMm;
    segment.sEndMm = sStartMm + segment.lengthMm;
    return segment;
}

static ReferenceSegment bend(const gp_Pnt& start,
                             const gp_Dir& startTangent,
                             const gp_Pnt& center,
                             const gp_Dir& normal,
                             double clrMm,
                             double sweepRad,
                             double sStartMm) {
    ReferenceSegment segment;
    segment.type = ReferenceSegmentType::Arc;
    segment.startPoint = start;
    segment.startTangent = startTangent;
    segment.bendCenter = center;
    segment.bendPlaneNormal = normal;
    segment.clrMm = clrMm;
    segment.signedSweepRad = sweepRad;
    segment.lengthMm = clrMm * std::abs(sweepRad);
    segment.sStartMm = sStartMm;
    segment.sEndMm = sStartMm + segment.lengthMm;
    segment.endTangent = startTangent;
    segment.endPoint = start;
    return segment;
}

static std::vector<ReferenceSegment> twoBendChain() {
    std::vector<ReferenceSegment> segments;
    segments.push_back(line(
        gp_Pnt(0, 0, 0), gp_Pnt(100, 0, 0), gp_Dir(1, 0, 0), 0.0));
    segments.push_back(bend(
        gp_Pnt(100, 0, 0), gp_Dir(1, 0, 0), gp_Pnt(100, 100, 0),
        gp_Dir(0, 0, 1), 100.0, M_PI / 2.0, segments.back().sEndMm));
    segments.push_back(line(
        gp_Pnt(200, 100, 0), gp_Pnt(200, 200, 0), gp_Dir(0, 1, 0),
        segments.back().sEndMm));
    segments.push_back(bend(
        gp_Pnt(200, 200, 0), gp_Dir(0, 1, 0), gp_Pnt(200, 200, 100),
        gp_Dir(1, 0, 0), 100.0, M_PI / 2.0, segments.back().sEndMm));
    segments.push_back(line(
        gp_Pnt(200, 300, 100), gp_Pnt(200, 300, 150), gp_Dir(0, 0, 1),
        segments.back().sEndMm));
    return segments;
}

static YbcResult runOn(const std::vector<ReferenceSegment>& segments) {
    const DatumResult datum = TubeDatumResolver().resolve(segments, 25.0);
    return YbcCalculator().calculate(segments, datum.datum);
}

static int testBaselineConventionRowsAndShift() {
    const YbcResult result = runOn(twoBendChain());
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.rows.size() == 3);
    EXPECT_NEAR(result.rows[0].yMm, 100.0, 1.0e-9);
    EXPECT_NEAR(result.rows[0].bDeg, 90.0, 1.0e-9);
    EXPECT_NEAR(result.rows[0].larcMm, 100.0 * M_PI / 2.0, 1.0e-9);
    EXPECT_NEAR(result.rows[0].radiusMm, 100.0, 1.0e-9);
    EXPECT_NEAR(result.rows[1].yMm, 100.0, 1.0e-9);
    EXPECT_NEAR(result.rows[1].bDeg, 90.0, 1.0e-9);
    EXPECT_NEAR(result.rows[2].yMm, 50.0, 1.0e-9);
    EXPECT_NEAR(result.rows[2].bDeg, 0.0, 1.0e-9);
    EXPECT_NEAR(result.rows[2].larcMm, 0.0, 1.0e-9);
    EXPECT_NEAR(result.rows[0].cDeg, 90.0, 1.0e-6);
    EXPECT_NEAR(result.rows[1].cDeg, 0.0, 1.0e-6);
    EXPECT_NEAR(result.rows[2].cDeg, 0.0, 1.0e-12);
    return 0;
}

static int testFlippedNormalGivesSameC() {
    std::vector<ReferenceSegment> flipped = twoBendChain();
    for (ReferenceSegment& segment : flipped) {
        if (segment.type == ReferenceSegmentType::Arc) {
            segment.bendPlaneNormal = segment.bendPlaneNormal.Reversed();
            segment.signedSweepRad = -segment.signedSweepRad;
        }
    }
    const YbcResult baseline = runOn(twoBendChain());
    const YbcResult flippedResult = runOn(flipped);
    EXPECT_TRUE(baseline.success && flippedResult.success);
    EXPECT_TRUE(baseline.rows.size() == flippedResult.rows.size());
    for (std::size_t i = 0; i < baseline.rows.size(); ++i) {
        EXPECT_NEAR(baseline.rows[i].bDeg, flippedResult.rows[i].bDeg, 1.0e-6);
        EXPECT_NEAR(baseline.rows[i].cDeg, flippedResult.rows[i].cDeg, 1.0e-6);
    }
    return 0;
}

static int testUnroundedValuesArePreserved() {
    std::vector<ReferenceSegment> segments = twoBendChain();
    segments[0].lengthMm = 100.004;
    segments[0].sEndMm = 100.004;
    const YbcResult result = runOn(segments);
    EXPECT_TRUE(result.success);
    EXPECT_NEAR(result.rows[0].yMm, 100.004, 1.0e-9);
    return 0;
}

static int testNoBendIsNotYbcExportable() {
    const std::vector<ReferenceSegment> onlyLine = {
        line(gp_Pnt(0, 0, 0), gp_Pnt(100, 0, 0), gp_Dir(1, 0, 0), 0.0)};
    const YbcResult result = runOn(onlyLine);
    EXPECT_TRUE(!result.success);
    EXPECT_TRUE(!result.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int result = testBaselineConventionRowsAndShift()) return result;
    if (int result = testFlippedNormalGivesSameC()) return result;
    if (int result = testUnroundedValuesArePreserved()) return result;
    if (int result = testNoBendIsNotYbcExportable()) return result;
    std::cout << "test_ybc_calculator OK" << std::endl;
    return 0;
}
