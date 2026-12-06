#include <core/tube/ToleranceProfile.h>
#include <core/export/OuterSurfaceCutTopology.h>
#include <QJsonObject>
#include <cmath>
#include <iostream>

#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }
#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

static int testDefaultsMatchSpec() {
    const auto p = TubeCAD::Tube::ToleranceProfile::defaults();
    EXPECT_NEAR(p.endpointJoinMm, 0.01, 1e-12);
    EXPECT_NEAR(p.tangentContinuityDeg, 0.01, 1e-12);
    EXPECT_NEAR(p.samplingChordMm, 0.01, 1e-12);
    EXPECT_NEAR(p.boundaryDeviationMm, 0.05, 1e-12);
    EXPECT_NEAR(p.clockingDeg, 0.05, 1e-12);
    EXPECT_NEAR(p.outerRadiusBandMm, 0.75, 1e-12);
    EXPECT_NEAR(p.endTouchMm, 2.0, 1e-12);
    EXPECT_NEAR(p.fullWrapThetaSpanRad, 4.5, 1e-12);
    EXPECT_NEAR(p.fullWrapAxialSpanRadiusFactor, 3.0, 1e-12);
    EXPECT_NEAR(p.maxDroppedPointRatio, 0.02, 1e-12);
    return 0;
}

static int testToJsonCarriesEveryField() {
    const QJsonObject o = TubeCAD::Tube::ToleranceProfile::defaults().toJson();
    for (const char* key : {"endpointJoinMm", "tangentContinuityDeg", "samplingChordMm",
                            "boundaryDeviationMm", "clockingDeg", "outerRadiusBandMm",
                            "endTouchMm", "fullWrapThetaSpanRad",
                            "fullWrapAxialSpanRadiusFactor", "maxDroppedPointRatio"}) {
        EXPECT_TRUE(o.contains(QString::fromLatin1(key)));
    }
    EXPECT_TRUE(o.size() == 10);
    return 0;
}

static TubeCAD::Export::OuterSurfaceCutInput makeCutInput() {
    TubeCAD::Export::OuterSurfaceCutInput input;
    input.developedLengthMm = 200.0;
    input.outerRadiusMm = 25.0;
    input.sourceLoop.materialPoints = {
        {3.0, -2.5, 25.0},
        {5.0, 0.0, 25.0},
        {7.0, 2.5, 25.0}
    };
    return input;
}

static int testClassifierReadsConfiguredThresholds() {
    using namespace TubeCAD::Export;
    const OuterSurfaceCutClassifier classifier;
    auto input = makeCutInput();
    EXPECT_TRUE(classifier.classify(input).stats.kind == OuterSurfaceCutKind::ClosedSideHole);

    input.tolerances.endTouchMm = 4.0;
    EXPECT_TRUE(classifier.classify(input).stats.kind == OuterSurfaceCutKind::FullWrapStartCope);
    input.tolerances.fullWrapThetaSpanRad = 5.5;
    EXPECT_TRUE(classifier.classify(input).stats.kind == OuterSurfaceCutKind::StartOpenSlot);
    input.tolerances.fullWrapThetaSpanRad = 4.5;
    input.tolerances.fullWrapAxialSpanRadiusFactor = 0.1;
    EXPECT_TRUE(classifier.classify(input).stats.kind == OuterSurfaceCutKind::StartOpenSlot);

    input = makeCutInput();
    input.sourceLoop.materialPoints.front().radiusMm = 25.5;
    EXPECT_TRUE(classifier.classify(input).stats.droppedPointCount == 0);
    input.tolerances.outerRadiusBandMm = 0.1;
    EXPECT_TRUE(classifier.classify(input).stats.droppedPointCount == 1);

    input = makeCutInput();
    for (auto& point : input.sourceLoop.materialPoints) point.sMm = 200.0 - point.sMm;
    EXPECT_TRUE(classifier.classify(input).stats.kind == OuterSurfaceCutKind::ClosedSideHole);
    input.tolerances.endTouchMm = 4.0;
    EXPECT_TRUE(classifier.classify(input).stats.kind == OuterSurfaceCutKind::FullWrapEndCope);
    return 0;
}

static int testJsonKeepsChangedValues() {
    auto profile = TubeCAD::Tube::ToleranceProfile::defaults();
    profile.endTouchMm = 0.125;
    profile.fullWrapThetaSpanRad = 5.25;
    const QJsonObject json = profile.toJson();
    EXPECT_NEAR(json.value(QStringLiteral("endTouchMm")).toDouble(), 0.125, 1e-12);
    EXPECT_NEAR(json.value(QStringLiteral("fullWrapThetaSpanRad")).toDouble(), 5.25, 1e-12);
    return 0;
}

int main() {
    if (int r = testDefaultsMatchSpec()) return r;
    if (int r = testClassifierReadsConfiguredThresholds()) return r;
    if (int r = testJsonKeepsChangedValues()) return r;
    if (int r = testToJsonCarriesEveryField()) return r;
    std::cout << "test_tolerance_profile OK" << std::endl;
    return 0;
}
