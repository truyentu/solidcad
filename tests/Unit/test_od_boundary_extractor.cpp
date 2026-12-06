#include <core/import/step/OdBoundaryExtractor.h>
#include <core/import/step/StepBendRecognizer.h>
#include <core/import/step/StepTubeSegmentGraph.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <gp_Ax2.hxx>

#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

using namespace TubeCAD::Import;

static TopoDS_Shape straightTubeWithOneHole() {
    const TopoDS_Shape tube = BRepPrimAPI_MakeCylinder(
        gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), 25.0, 200.0).Shape();
    const TopoDS_Shape drill = BRepPrimAPI_MakeCylinder(
        gp_Ax2(gp_Pnt(100, 0, -40), gp_Dir(0, 0, 1)), 6.0, 80.0).Shape();
    return BRepAlgoAPI_Cut(tube, drill).Shape();
}

static OdBoundaryResult runOn(const TopoDS_Shape& shape) {
    const auto tolerance = TubeCAD::Tube::ToleranceProfile::defaults();
    const auto recognition = StepBendRecognizer().recognize(shape, tolerance);
    const auto chain = StepTubeSegmentGraph().build(recognition, tolerance);
    return OdBoundaryExtractor().extract(
        recognition, chain.orderedSegments, tolerance);
}

static int testSeamIsNotTakenAsCut() {
    const OdBoundaryResult result = runOn(straightTubeWithOneHole());
    EXPECT_TRUE(result.success);
    bool sawSeam = false;
    for (const OdEdgeRecord& edge : result.edges) {
        if (edge.role == OdEdgeRole::PeriodicSeam) {
            sawSeam = true;
        }
    }
    EXPECT_TRUE(sawSeam);
    EXPECT_TRUE(result.features.size() == 1);
    EXPECT_TRUE(!result.features.front().touchesChainStart);
    EXPECT_TRUE(!result.features.front().touchesChainEnd);
    return 0;
}

static int testEveryOdEdgeIsClassified() {
    const OdBoundaryResult result = runOn(straightTubeWithOneHole());
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.unresolvedEdgeCount == 0);
    for (const OdEdgeRecord& edge : result.edges) {
        EXPECT_TRUE(edge.role != OdEdgeRole::Unresolved);
    }
    return 0;
}

static int testEmptyRecognitionFails() {
    TubeRecognitionResult empty;
    const OdBoundaryResult result = OdBoundaryExtractor().extract(
        empty, {}, TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(!result.success);
    EXPECT_TRUE(!result.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int result = testSeamIsNotTakenAsCut()) return result;
    if (int result = testEveryOdEdgeIsClassified()) return result;
    if (int result = testEmptyRecognitionFails()) return result;
    std::cout << "test_od_boundary_extractor OK" << std::endl;
    return 0;
}
