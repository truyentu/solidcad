#include <core/export/StraightSurfaceService.h>
#include <BRepCheck_Analyzer.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a,b,t) \
    if (std::abs((a)-(b)) > (t)) { std::cerr << "FAIL " << __LINE__ << std::endl; return 1; }

using namespace TubeCAD;

static Import::MappedBoundaryFeature closedHoleAt(double sCenter, double thetaCenter) {
    Import::MappedBoundaryFeature feature;
    feature.id = QStringLiteral("od_feature_1");
    feature.status = QStringLiteral("mapped");
    for (int i = 0; i < 24; ++i) {
        const double angle = 2.0 * M_PI * i / 24.0;
        Export::MaterialPoint point;
        point.sMm = sCenter + 6.0 * std::cos(angle);
        point.thetaRad = thetaCenter + 0.24 * std::sin(angle);
        point.radiusMm = 25.0;
        feature.materialPoints.push_back(point);
    }
    feature.sourcePointCount = 24;
    feature.mappedPointCount = 24;
    feature.sMinMm = sCenter - 6.0;
    feature.sMaxMm = sCenter + 6.0;
    return feature;
}

static Import::OdMappingResult oneHoleMapping() {
    Import::OdMappingResult result;
    result.success = true;
    result.features.push_back(closedHoleAt(100.0, 0.0));
    result.sOdMinMm = 0.0;
    result.sOdMaxMm = 200.0;
    return result;
}

static Tube::TubeDatum datumWithBend() {
    Tube::TubeDatum datum;
    datum.feedDirection = gp_Dir(1, 0, 0);
    datum.angularZero = gp_Dir(0, 1, 0);
    datum.angularPositive = gp_Dir(0, 0, 1);
    datum.angularZeroSource = QStringLiteral("firstBendExtrados");
    datum.ybcExportable = true;
    return datum;
}

static int testOutputIsAnalyticAndValid() {
    const auto output = Export::StraightSurfaceService().build(
        oneHoleMapping(), datumWithBend(), 25.0,
        Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(!output.shape.IsNull());
    EXPECT_TRUE(output.valid);
    EXPECT_TRUE(output.analytic);
    EXPECT_NEAR(output.radiusMm, 25.0, 1e-9);
    EXPECT_NEAR(output.laserEnvelopeLengthMm, 200.0, 1e-9);
    int cylinders = 0;
    for (TopExp_Explorer explorer(output.shape, TopAbs_FACE);
         explorer.More(); explorer.Next()) {
        BRepAdaptor_Surface surface(TopoDS::Face(explorer.Current()));
        EXPECT_TRUE(surface.GetType() == GeomAbs_Cylinder);
        ++cylinders;
    }
    EXPECT_TRUE(cylinders >= 1);
    return 0;
}

static int testFeatureCountsAreTallied() {
    Import::OdMappingResult mapping = oneHoleMapping();
    Import::MappedBoundaryFeature partial = closedHoleAt(150.0, 1.0);
    partial.id = QStringLiteral("od_feature_2");
    partial.status = QStringLiteral("partial");
    partial.mappingFailureCount = 3;
    mapping.features.push_back(partial);
    const auto output = Export::StraightSurfaceService().build(
        mapping, datumWithBend(), 25.0, Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(output.sourceFeatureCount == 2);
    EXPECT_TRUE(output.mappedFeatureCount == 1);
    EXPECT_TRUE(output.partialFeatureCount == 1);
    EXPECT_TRUE(!output.laserExportEligible);
    return 0;
}

static int testOriginShiftIsRecorded() {
    Import::OdMappingResult mapping = oneHoleMapping();
    mapping.sOdMinMm = -8.0;
    mapping.sOdMaxMm = 200.0;
    const auto output = Export::StraightSurfaceService().build(
        mapping, datumWithBend(), 25.0, Tube::ToleranceProfile::defaults());
    EXPECT_NEAR(output.laserOriginShiftMm, 8.0, 1e-9);
    EXPECT_NEAR(output.laserEnvelopeLengthMm, 208.0, 1e-9);
    return 0;
}

static int testFailedMappingProducesNoShape() {
    Import::OdMappingResult bad;
    bad.success = false;
    const auto output = Export::StraightSurfaceService().build(
        bad, datumWithBend(), 25.0, Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(output.shape.IsNull());
    EXPECT_TRUE(!output.valid);
    EXPECT_TRUE(!output.warnings.isEmpty());
    return 0;
}

int main() {
    if (int result = testOutputIsAnalyticAndValid()) return result;
    if (int result = testFeatureCountsAreTallied()) return result;
    if (int result = testOriginShiftIsRecorded()) return result;
    if (int result = testFailedMappingProducesNoShape()) return result;
    std::cout << "test_straight_surface_service OK" << std::endl;
    return 0;
}
