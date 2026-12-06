#include <core/import/step/StepBendRecognizer.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Geom_ToroidalSurface.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>

#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD::Import;

// Solid cylinder R=25 along +X, with a through drill R=25 along +Z.
// The drill radius is deliberately equal to the tube radius.
static TopoDS_Shape tubeWithSameRadiusDrill() {
    const TopoDS_Shape tube =
        BRepPrimAPI_MakeCylinder(
            gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)),
            25.0,
            200.0).Shape();
    const TopoDS_Shape drill =
        BRepPrimAPI_MakeCylinder(
            gp_Ax2(gp_Pnt(100, 0, -60), gp_Dir(0, 0, 1)),
            25.0,
            120.0).Shape();
    return BRepAlgoAPI_Cut(tube, drill).Shape();
}

static int testDrillWallIsNotTakenAsOd() {
    const auto result = StepBendRecognizer().recognize(
        tubeWithSameRadiusDrill(),
        TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(result.success);
    EXPECT_NEAR(result.outerRadiusMm, 25.0, 0.01);
    EXPECT_TRUE(!result.odPrimitives.empty());

    for (const TubePrimitive& primitive : result.odPrimitives) {
        const double dot = std::abs(
            gp_Vec(primitive.axis.Direction()).Dot(gp_Vec(1, 0, 0)));
        EXPECT_NEAR(dot, 1.0, 1.0e-6);
    }

    bool rejectedRadialFace = false;
    for (const TubePrimitive& primitive : result.rejected) {
        if (std::abs(
                gp_Vec(primitive.axis.Direction()).Dot(gp_Vec(0, 0, 1))) > 0.99) {
            rejectedRadialFace = true;
        }
    }
    EXPECT_TRUE(rejectedRadialFace);
    return 0;
}

static int testToroidalOdIsRecognizedAsBend() {
    Handle(Geom_ToroidalSurface) surface = new Geom_ToroidalSurface(
        gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 100.0, 25.0);
    const TopoDS_Shape bend = BRepBuilderAPI_MakeFace(
        surface, 0.0, M_PI / 2.0, 0.0, 2.0 * M_PI, 1.0e-6).Face();

    const auto result = StepBendRecognizer().recognize(
        bend, TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.odPrimitives.size() == 1);
    const TubePrimitive& primitive = result.odPrimitives.front();
    EXPECT_TRUE(primitive.kind == TubePrimitiveKind::BendOd);
    EXPECT_NEAR(primitive.odRadiusMm, 25.0, 1.0e-6);
    EXPECT_NEAR(primitive.clrMm, 100.0, 1.0e-6);
    EXPECT_NEAR(primitive.bendCenter.Distance(gp_Pnt(0, 0, 0)), 0.0, 1.0e-6);
    return 0;
}
static int testEmptyShapeFailsCleanly() {
    const auto result = StepBendRecognizer().recognize(
        TopoDS_Shape(),
        TubeCAD::Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(!result.success);
    EXPECT_TRUE(!result.errorMessage.isEmpty());
    return 0;
}

int main() {
    if (int result = testDrillWallIsNotTakenAsOd()) {
        return result;
    }
    if (int result = testToroidalOdIsRecognizedAsBend()) {
        return result;
    }
    if (int result = testEmptyShapeFailsCleanly()) {
        return result;
    }
    std::cout << "test_step_bend_recognizer OK" << std::endl;
    return 0;
}
