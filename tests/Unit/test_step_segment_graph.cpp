#include <core/import/step/StepTubeSegmentGraph.h>
#include <core/import/step/StepBendRecognizer.h>

#include <BRepBuilderAPI_MakeFace.hxx>
#include <Geom_CylindricalSurface.hxx>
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

static TubePrimitive halfTurnBendPrimitive() {
    Handle(Geom_ToroidalSurface) torus = new Geom_ToroidalSurface(
        gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 100.0, 25.0);
    TubePrimitive primitive;
    primitive.kind = TubePrimitiveKind::BendOd;
    primitive.faceIndex = 0;
    primitive.face = BRepBuilderAPI_MakeFace(
        torus, 0.0, M_PI, 0.0, 2.0 * M_PI, 1.0e-6).Face();
    primitive.odRadiusMm = 25.0;
    primitive.clrMm = 100.0;
    primitive.bendCenter = gp_Pnt(0, 0, 0);
    primitive.axis = gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1));
    primitive.uMin = 0.0;
    primitive.uMax = M_PI;
    return primitive;
}

static TubePrimitive straightPrimitive() {
    Handle(Geom_CylindricalSurface) cylinder = new Geom_CylindricalSurface(
        gp_Ax3(gp_Pnt(-50, 0, 0), gp_Dir(1, 0, 0)), 25.0);
    TubePrimitive primitive;
    primitive.kind = TubePrimitiveKind::StraightOd;
    primitive.faceIndex = 2;
    primitive.face = BRepBuilderAPI_MakeFace(
        cylinder, 0.0, 2.0 * M_PI, 0.0, 100.0, 1.0e-6).Face();
    primitive.odRadiusMm = 25.0;
    primitive.axis = gp_Ax1(gp_Pnt(-50, 0, 0), gp_Dir(1, 0, 0));
    return primitive;
}

static int testHalfTurnBendHasDefiniteSignedSweep() {
    TubeRecognitionResult recognition;
    recognition.success = true;
    recognition.outerRadiusMm = 25.0;
    recognition.odPrimitives.push_back(halfTurnBendPrimitive());

    const SegmentChainResult result = StepTubeSegmentGraph().build(
        recognition, TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.orderedSegments.size() == 1);
    const auto& segment = result.orderedSegments.front();
    EXPECT_TRUE(segment.type == ReferenceSegmentType::Arc);
    EXPECT_NEAR(segment.clrMm, 100.0, 1.0e-6);
    EXPECT_NEAR(std::abs(segment.signedSweepRad), M_PI, 1.0e-6);
    EXPECT_TRUE(std::isfinite(segment.signedSweepRad));
    EXPECT_NEAR(segment.lengthMm, 100.0 * M_PI, 1.0e-6);
    return 0;
}

static int testStraightCylinderProducesLineSegment() {
    TubeRecognitionResult recognition;
    recognition.success = true;
    recognition.outerRadiusMm = 25.0;
    recognition.odPrimitives.push_back(straightPrimitive());

    const SegmentChainResult result = StepTubeSegmentGraph().build(
        recognition, TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.orderedSegments.size() == 1);
    const auto& segment = result.orderedSegments.front();
    EXPECT_TRUE(segment.type == ReferenceSegmentType::Line);
    EXPECT_NEAR(segment.lengthMm, 100.0, 1.0e-6);
    EXPECT_NEAR(segment.sStartMm, 0.0, 1.0e-6);
    EXPECT_NEAR(segment.sEndMm, 100.0, 1.0e-6);
    EXPECT_NEAR(segment.startPoint.X(), -50.0, 1.0e-6);
    EXPECT_NEAR(segment.endPoint.X(), 50.0, 1.0e-6);
    EXPECT_NEAR(gp_Vec(segment.startTangent).Dot(gp_Vec(1, 0, 0)), 1.0, 1.0e-6);
    return 0;
}

static int testAdjacentCylinderFacesMergeIntoOneLine() {
    Handle(Geom_CylindricalSurface) cylinder = new Geom_CylindricalSurface(
        gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), 25.0);
    TubePrimitive first;
    first.kind = TubePrimitiveKind::StraightOd;
    first.faceIndex = 3;
    first.face = BRepBuilderAPI_MakeFace(
        cylinder, 0.0, 2.0 * M_PI, 0.0, 50.0, 1.0e-6).Face();
    first.odRadiusMm = 25.0;
    first.axis = gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0));

    TubePrimitive second = first;
    second.faceIndex = 4;
    second.face = BRepBuilderAPI_MakeFace(
        cylinder, 0.0, 2.0 * M_PI, 50.0, 100.0, 1.0e-6).Face();

    TubeRecognitionResult recognition;
    recognition.success = true;
    recognition.outerRadiusMm = 25.0;
    recognition.odPrimitives = {second, first};

    const SegmentChainResult result = StepTubeSegmentGraph().build(
        recognition, TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.orderedSegments.size() == 1);
    const auto& segment = result.orderedSegments.front();
    EXPECT_TRUE(segment.type == ReferenceSegmentType::Line);
    EXPECT_NEAR(segment.lengthMm, 100.0, 1.0e-6);
    EXPECT_TRUE(segment.sourceFaceIndices.size() == 2);
    EXPECT_NEAR(segment.startPoint.X(), 0.0, 1.0e-6);
    EXPECT_NEAR(segment.endPoint.X(), 100.0, 1.0e-6);
    return 0;
}

static int testLineAndBendAreOrderedBySharedEndpoint() {
    Handle(Geom_CylindricalSurface) cylinder = new Geom_CylindricalSurface(
        gp_Ax3(gp_Pnt(-100, 0, 0), gp_Dir(1, 0, 0)), 25.0);
    TubePrimitive line;
    line.kind = TubePrimitiveKind::StraightOd;
    line.faceIndex = 5;
    line.face = BRepBuilderAPI_MakeFace(
        cylinder, 0.0, 2.0 * M_PI, 0.0, 100.0, 1.0e-6).Face();
    line.odRadiusMm = 25.0;
    line.axis = gp_Ax1(gp_Pnt(-100, 0, 0), gp_Dir(1, 0, 0));

    Handle(Geom_ToroidalSurface) torus = new Geom_ToroidalSurface(
        gp_Ax3(gp_Pnt(0, 100, 0), gp_Dir(0, 0, 1)), 100.0, 25.0);
    TubePrimitive bend;
    bend.kind = TubePrimitiveKind::BendOd;
    bend.faceIndex = 6;
    bend.face = BRepBuilderAPI_MakeFace(
        torus, -M_PI / 2.0, 0.0, 0.0, 2.0 * M_PI, 1.0e-6).Face();
    bend.odRadiusMm = 25.0;
    bend.clrMm = 100.0;
    bend.bendCenter = gp_Pnt(0, 100, 0);
    bend.axis = gp_Ax1(gp_Pnt(0, 100, 0), gp_Dir(0, 0, 1));
    bend.uMin = -M_PI / 2.0;
    bend.uMax = 0.0;

    TubeRecognitionResult recognition;
    recognition.success = true;
    recognition.outerRadiusMm = 25.0;
    recognition.odPrimitives = {bend, line};

    const SegmentChainResult result = StepTubeSegmentGraph().build(
        recognition, TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.orderedSegments.size() == 2);
    EXPECT_TRUE(result.orderedSegments[0].type == ReferenceSegmentType::Line);
    EXPECT_TRUE(result.orderedSegments[1].type == ReferenceSegmentType::Arc);
    EXPECT_NEAR(result.orderedSegments[0].endPoint.Distance(
        result.orderedSegments[1].startPoint), 0.0, 1.0e-6);
    EXPECT_NEAR(result.orderedSegments[0].endTangent.Angle(
        result.orderedSegments[1].startTangent), 0.0, 1.0e-6);
    EXPECT_NEAR(result.orderedSegments[1].sStartMm, 100.0, 1.0e-6);
    EXPECT_NEAR(result.totalLengthMm, 100.0 + 100.0 * M_PI / 2.0, 1.0e-6);
    return 0;
}

static int testBendUsesSourceSurfaceParameterFrame() {
    Handle(Geom_ToroidalSurface) torus = new Geom_ToroidalSurface(
        gp_Ax3(gp_Pnt(100, 100, 0), gp_Dir(0, 0, 1), gp_Dir(0, -1, 0)),
        100.0, 25.0);
    TubePrimitive primitive;
    primitive.kind = TubePrimitiveKind::BendOd;
    primitive.faceIndex = 0;
    primitive.face = BRepBuilderAPI_MakeFace(
        torus, 0.0, M_PI / 2.0, 0.0, 2.0 * M_PI, 1.0e-6).Face();
    primitive.axis = gp_Ax1(gp_Pnt(100, 100, 0), gp_Dir(0, 0, 1));
    primitive.bendCenter = gp_Pnt(100, 100, 0);
    primitive.clrMm = 100.0;
    primitive.odRadiusMm = 25.0;
    primitive.uMin = 0.0;
    primitive.uMax = M_PI / 2.0;
    TubeRecognitionResult recognition;
    recognition.success = true;
    recognition.outerRadiusMm = 25.0;
    recognition.odPrimitives.push_back(primitive);
    const auto tolerance = TubeCAD::Tube::ToleranceProfile::defaults();
    const auto chain = StepTubeSegmentGraph().build(recognition, tolerance);
    EXPECT_TRUE(chain.success);
    EXPECT_TRUE(chain.orderedSegments.size() == 1);
    const auto& bend = chain.orderedSegments.front();
    std::cerr << "[TorusFrame] start=(" << bend.startPoint.X() << ","
              << bend.startPoint.Y() << "," << bend.startPoint.Z()
              << ") | EXPECT: (100,0,0)" << std::endl;
    EXPECT_NEAR(bend.startPoint.Distance(gp_Pnt(100, 0, 0)), 0.0, 1.0e-6);
    EXPECT_NEAR(bend.endPoint.Distance(gp_Pnt(200, 100, 0)), 0.0, 1.0e-6);
    EXPECT_NEAR(bend.startTangent.Angle(gp_Dir(1, 0, 0)), 0.0, 1.0e-6);
    EXPECT_NEAR(bend.endTangent.Angle(gp_Dir(0, 1, 0)), 0.0, 1.0e-6);
    return 0;
}

static int testNoPrimitivesFailsCleanly() {
    TubeRecognitionResult recognition;
    recognition.success = true;
    const SegmentChainResult result = StepTubeSegmentGraph().build(
        recognition, TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(!result.success);
    EXPECT_TRUE(!result.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int result = testHalfTurnBendHasDefiniteSignedSweep()) return result;
    if (int result = testStraightCylinderProducesLineSegment()) return result;
    if (int result = testAdjacentCylinderFacesMergeIntoOneLine()) return result;
    if (int result = testLineAndBendAreOrderedBySharedEndpoint()) return result;
    if (int result = testBendUsesSourceSurfaceParameterFrame()) return result;
    if (int result = testNoPrimitivesFailsCleanly()) return result;
    std::cout << "test_step_segment_graph OK" << std::endl;
    return 0;
}
