#include <core/import/step/OdBoundaryMapper.h>
#include <core/import/step/OdBoundaryExtractor.h>
#include <core/import/step/StepBendRecognizer.h>
#include <core/import/step/StepTubeSegmentGraph.h>
#include <core/tube/TubeDatumResolver.h>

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

static TopoDS_Shape tubeWithTopHole() {
    const TopoDS_Shape tube = BRepPrimAPI_MakeCylinder(
        gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), 25.0, 200.0).Shape();
    const TopoDS_Shape drill = BRepPrimAPI_MakeCylinder(
        gp_Ax2(gp_Pnt(100, 0, 0), gp_Dir(0, 0, 1)), 6.0, 60.0).Shape();
    return BRepAlgoAPI_Cut(tube, drill).Shape();
}

static int testHoleMapsToExpectedSRange() {
    const auto tolerance = TubeCAD::Tube::ToleranceProfile::defaults();
    const TopoDS_Shape shape = tubeWithTopHole();
    const auto recognition = StepBendRecognizer().recognize(shape, tolerance);
    const auto chain = StepTubeSegmentGraph().build(recognition, tolerance);
    const auto datum = TubeCAD::Tube::TubeDatumResolver()
        .resolve(chain.orderedSegments, recognition.outerRadiusMm).datum;
    const auto boundaries = OdBoundaryExtractor().extract(
        recognition, chain.orderedSegments, tolerance);

    const OdMappingResult result = OdBoundaryMapper().map(
        boundaries, chain.orderedSegments, datum, recognition.outerRadiusMm, tolerance);
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.features.size() == 1);
    const auto& feature = result.features.front();
    EXPECT_TRUE(feature.status == QStringLiteral("mapped"));
    EXPECT_TRUE(feature.mappingFailureCount == 0);
    EXPECT_NEAR(0.5 * (feature.sMinMm + feature.sMaxMm), 100.0, 1.0);
    EXPECT_TRUE(feature.sMaxMm - feature.sMinMm > 8.0);
    EXPECT_TRUE(feature.sMaxMm - feature.sMinMm < 20.0);
    return 0;
}

static int testNearbyParallelTubeDoesNotStealPoints() {
    const auto tolerance = TubeCAD::Tube::ToleranceProfile::defaults();
    const TopoDS_Shape shape = tubeWithTopHole();
    const auto recognition = StepBendRecognizer().recognize(shape, tolerance);
    const auto chain = StepTubeSegmentGraph().build(recognition, tolerance);
    const auto datum = TubeCAD::Tube::TubeDatumResolver()
        .resolve(chain.orderedSegments, recognition.outerRadiusMm).datum;
    const auto boundaries = OdBoundaryExtractor().extract(
        recognition, chain.orderedSegments, tolerance);

    std::vector<TubeCAD::Tube::ReferenceSegment> withDecoy = chain.orderedSegments;
    TubeCAD::Tube::ReferenceSegment decoy = withDecoy.front();
    decoy.startPoint = gp_Pnt(0, 52, 0);
    decoy.endPoint = gp_Pnt(200, 52, 0);
    decoy.sStartMm = 1000.0;
    decoy.sEndMm = 1200.0;
    decoy.sourceFaceIndices.clear();
    withDecoy.push_back(decoy);

    const OdMappingResult result = OdBoundaryMapper().map(
        boundaries, withDecoy, datum, recognition.outerRadiusMm, tolerance);
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.features.size() == 1);
    EXPECT_TRUE(result.features.front().sMaxMm < 500.0);
    return 0;
}

static int testEmptyBoundariesFailCleanly() {
    OdBoundaryResult empty;
    const OdMappingResult result = OdBoundaryMapper().map(
        empty, {}, TubeCAD::Tube::TubeDatum{}, 25.0,
        TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(!result.success);
    EXPECT_TRUE(!result.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int result = testHoleMapsToExpectedSRange()) return result;
    if (int result = testNearbyParallelTubeDoesNotStealPoints()) return result;
    if (int result = testEmptyBoundariesFailCleanly()) return result;
    std::cout << "test_od_boundary_mapper OK" << std::endl;
    return 0;
}
