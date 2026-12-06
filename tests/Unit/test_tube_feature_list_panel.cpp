#include <ui/TubeFeatureListPresentation.h>
#include <viewer/PreviewTransform.h>

#include <Bnd_Box.hxx>

#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_EQ(a, b) \
    if (!((a) == (b))) { std::cerr << "FAIL " << __LINE__ << ": " #a " != " #b << std::endl; return 1; }

using TubeCAD::Import::MappedBoundaryFeature;
using TubeCAD::Tube::ReferenceSegment;
using TubeCAD::Tube::ReferenceSegmentType;

static int testPresentationRowKeepsMaterialCoordinatesIndependentOfPreview() {
    MappedBoundaryFeature feature;
    feature.id = QStringLiteral("side_cut");
    feature.status = QStringLiteral("partial");
    feature.sMinMm = 160.0;
    feature.sMaxMm = 180.0;
    feature.thetaMinRad = -0.40;
    feature.thetaMaxRad = 0.30;
    feature.warnings << QStringLiteral("edge has no pcurve");

    ReferenceSegment bend;
    bend.type = ReferenceSegmentType::Arc;
    bend.sStartMm = 100.0;
    bend.sEndMm = 150.0;

    const auto row = TubeCAD::Ui::makeFeatureListRow(feature, {bend});
    EXPECT_EQ(row.id, QStringLiteral("side_cut"));
    EXPECT_EQ(row.sRange, QStringLiteral("160.000 .. 180.000"));
    EXPECT_EQ(row.thetaGlobal, QStringLiteral("-0.4000 .. 0.3000"));
    EXPECT_EQ(row.thetaLocal, QStringLiteral("-0.4000 .. 0.3000"));
    EXPECT_EQ(row.nearestBend, QStringLiteral("bend_1"));
    EXPECT_EQ(row.bendCountFromDatum, QStringLiteral("1"));
    EXPECT_TRUE(row.warning);
    EXPECT_TRUE(row.warningTooltip.contains(QStringLiteral("no pcurve")));

    Bnd_Box source;
    Bnd_Box straight;
    source.Update(0, -25, -25, 200, 25, 25);
    straight.Update(0, -25, -25, 200, 25, 25);
    const gp_Trsf previewTransform = TubeCAD::Viewer::previewTransformFor(source, straight, 80.0);
    EXPECT_TRUE(std::abs(previewTransform.TranslationPart().Y()) > 0.0);
    EXPECT_EQ(row.sRange, QStringLiteral("160.000 .. 180.000"));
    EXPECT_EQ(row.thetaGlobal, QStringLiteral("-0.4000 .. 0.3000"));
    return 0;
}

int main() {
    if (int result = testPresentationRowKeepsMaterialCoordinatesIndependentOfPreview()) return result;
    std::cout << "test_tube_feature_list_panel OK" << std::endl;
    return 0;
}
