#include <core/export/StraightSurfaceGate.h>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <gp_Ax3.hxx>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

using namespace TubeCAD::Export;

static StraightSurfaceOutput goodOutput() {
    Handle(Geom_CylindricalSurface) surface = new Geom_CylindricalSurface(
        gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), 25.0);
    StraightSurfaceOutput output;
    output.shape = BRepBuilderAPI_MakeFace(
        surface, 0.0, 2.0 * M_PI, 0.0, 200.0, 1.0e-6).Face();
    output.valid = true;
    output.analytic = true;
    output.radiusMm = 25.0;
    output.laserEnvelopeLengthMm = 200.0;
    output.sourceFeatureCount = 2;
    output.mappedFeatureCount = 2;
    output.legacyBuilderCamSafe = true;
    return output;
}

static GateInput goodGate() {
    GateInput input;
    input.datumConfirmedByUser = true;
    return input;
}

static int testAllGreenIsEligible() {
    StraightSurfaceOutput output = goodOutput();
    StraightSurfaceGate().apply(output, goodGate());
    EXPECT_TRUE(output.complete);
    EXPECT_TRUE(output.laserExportEligible);
    return 0;
}

static int testOmittedFeatureBlocksExportEvenWhenCamSafe() {
    StraightSurfaceOutput output = goodOutput();
    output.mappedFeatureCount = 1;
    output.unsupportedFeatureCount = 1;
    StraightSurfaceGate().apply(output, goodGate());
    EXPECT_TRUE(!output.complete);
    EXPECT_TRUE(!output.laserExportEligible);
    return 0;
}

static int testUnresolvedEdgeBlocksExport() {
    StraightSurfaceOutput output = goodOutput();
    GateInput input = goodGate();
    input.unresolvedEdgeCount = 1;
    StraightSurfaceGate().apply(output, input);
    EXPECT_TRUE(!output.complete);
    EXPECT_TRUE(!output.laserExportEligible);
    return 0;
}

static int testUnconfirmedDatumBlocksExport() {
    StraightSurfaceOutput output = goodOutput();
    GateInput input = goodGate();
    input.datumConfirmedByUser = false;
    StraightSurfaceGate().apply(output, input);
    EXPECT_TRUE(output.complete);
    EXPECT_TRUE(!output.laserExportEligible);
    return 0;
}

static int testNominalOnlyWarningDoesNotBlock() {
    StraightSurfaceOutput output = goodOutput();
    output.warnings << QStringLiteral(
        "Feature overlaps bend; nominalOnly=true.");
    StraightSurfaceGate().apply(output, goodGate());
    EXPECT_TRUE(output.complete);
    EXPECT_TRUE(output.laserExportEligible);
    return 0;
}

static int testFeatureCountArithmeticMustBalance() {
    StraightSurfaceOutput output = goodOutput();
    output.sourceFeatureCount = 5;
    StraightSurfaceGate().apply(output, goodGate());
    EXPECT_TRUE(!output.complete);
    EXPECT_TRUE(!output.laserExportEligible);
    return 0;
}

int main() {
    if (int result = testAllGreenIsEligible()) return result;
    if (int result = testOmittedFeatureBlocksExportEvenWhenCamSafe()) return result;
    if (int result = testUnresolvedEdgeBlocksExport()) return result;
    if (int result = testUnconfirmedDatumBlocksExport()) return result;
    if (int result = testNominalOnlyWarningDoesNotBlock()) return result;
    if (int result = testFeatureCountArithmeticMustBalance()) return result;
    std::cout << "test_straight_surface_gate OK" << std::endl;
    return 0;
}
