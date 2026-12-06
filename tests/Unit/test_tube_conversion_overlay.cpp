#include <core/tube/TubeConversionOverlay.h>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, t) \
    if (std::abs((a) - (b)) > (t)) { std::cerr << "FAIL " << __LINE__ << std::endl; return 1; }

using namespace TubeCAD::Tube;

static int testBendMarkersPreserveOrderAndRanges() {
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

    const auto markers = buildBendMarkers({line, bend});
    EXPECT_TRUE(markers.size() == 1);
    EXPECT_TRUE(markers.front().label == QStringLiteral("bend_1"));
    EXPECT_NEAR(markers.front().sStartMm, 100.0, 1.0e-9);
    EXPECT_NEAR(markers.front().sEndMm, bend.sEndMm, 1.0e-9);
    EXPECT_NEAR(markers.front().bendAngleDeg, 90.0, 1.0e-9);
    EXPECT_NEAR(gp_Vec(markers.front().planeNormal).Dot(gp_Vec(0, 0, 1)), 1.0, 1.0e-9);
    EXPECT_NEAR(gp_Vec(markers.front().startTangent).Dot(gp_Vec(1, 0, 0)), 1.0, 1.0e-9);
    EXPECT_NEAR(gp_Vec(markers.front().endTangent).Dot(gp_Vec(0, 1, 0)), 1.0, 1.0e-9);
    return 0;
}

static int testCenterlinePolylineFollowsLineAndArc() {
    ReferenceSegment line;
    line.type = ReferenceSegmentType::Line;
    line.startPoint = gp_Pnt(0, 0, 0);
    line.endPoint = gp_Pnt(100, 0, 0);
    line.lengthMm = 100.0;

    ReferenceSegment bend;
    bend.type = ReferenceSegmentType::Arc;
    bend.startPoint = gp_Pnt(100, 0, 0);
    bend.endPoint = gp_Pnt(200, 100, 0);
    bend.bendCenter = gp_Pnt(100, 100, 0);
    bend.bendPlaneNormal = gp_Dir(0, 0, 1);
    bend.clrMm = 100.0;
    bend.signedSweepRad = M_PI / 2.0;
    bend.lengthMm = 100.0 * M_PI / 2.0;

    const auto polyline = sampleCenterlinePolyline({line, bend}, 1.0);
    EXPECT_TRUE(polyline.size() > 3);
    EXPECT_NEAR(polyline.front().Distance(gp_Pnt(0, 0, 0)), 0.0, 1.0e-9);
    EXPECT_NEAR(polyline.back().Distance(gp_Pnt(200, 100, 0)), 0.0, 1.0e-9);
    // Every sample past the line lies on the bend arc.
    for (std::size_t i = 1; i < polyline.size(); ++i) {
        EXPECT_NEAR(polyline[i].Z(), 0.0, 1.0e-9);
        if (polyline[i].X() > 100.0 + 1.0e-9) {
            EXPECT_NEAR(polyline[i].Distance(bend.bendCenter), 100.0, 1.0e-9);
        }
    }
    // Sagitta of each arc step stays within the requested chord error.
    const double stepRad = bend.signedSweepRad /
        static_cast<double>(polyline.size() - 2);
    EXPECT_TRUE(100.0 * (1.0 - std::cos(stepRad / 2.0)) <= 1.0 + 1.0e-9);
    return 0;
}

static int testThetaZeroLineTransportsAroundBend() {
    ReferenceSegment line;
    line.type = ReferenceSegmentType::Line;
    line.startPoint = gp_Pnt(0, 0, 0);
    line.endPoint = gp_Pnt(100, 0, 0);
    line.lengthMm = 100.0;

    ReferenceSegment bend;
    bend.type = ReferenceSegmentType::Arc;
    bend.startPoint = gp_Pnt(100, 0, 0);
    bend.endPoint = gp_Pnt(200, 100, 0);
    bend.bendCenter = gp_Pnt(100, 100, 0);
    bend.bendPlaneNormal = gp_Dir(0, 0, 1);
    bend.clrMm = 100.0;
    bend.signedSweepRad = M_PI / 2.0;
    bend.lengthMm = 100.0 * M_PI / 2.0;

    // Extrados of a bend turning toward +Y is -Y; OD radius 20.
    const auto zeroLine = sampleThetaZeroLine({line, bend}, gp_Dir(0, -1, 0), 20.0, 1.0);
    EXPECT_TRUE(zeroLine.size() > 3);
    EXPECT_NEAR(zeroLine.front().Distance(gp_Pnt(0, -20, 0)), 0.0, 1.0e-9);
    EXPECT_NEAR(zeroLine.back().Distance(gp_Pnt(220, 100, 0)), 0.0, 1.0e-9);
    for (const gp_Pnt& p : zeroLine) {
        if (p.X() > 100.0 + 1.0e-9) {
            // Extrados line stays at CLR + R from the bend center.
            EXPECT_NEAR(p.Distance(bend.bendCenter), 120.0, 1.0e-9);
        }
    }
    return 0;
}

static int testCenterlinePolylineEmptyInput() {
    EXPECT_TRUE(sampleCenterlinePolyline({}, 0.01).empty());
    return 0;
}

int main() {
    if (int result = testBendMarkersPreserveOrderAndRanges()) return result;
    if (int result = testCenterlinePolylineFollowsLineAndArc()) return result;
    if (int result = testCenterlinePolylineEmptyInput()) return result;
    if (int result = testThetaZeroLineTransportsAroundBend()) return result;
    std::cout << "test_tube_conversion_overlay OK" << std::endl;
    return 0;
}
