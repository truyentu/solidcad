#include <core/export/OuterSurfaceCutTopology.h>

#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD::Export;

static OuterSurfaceCutInput makeInput(int offRadiusCount) {
    OuterSurfaceCutInput in;
    in.developedLengthMm = 200.0;
    in.outerRadiusMm = 25.0;
    in.sourceFeature = QStringLiteral("cut_1");
    in.sourceLoop.id = QStringLiteral("loop_1");
    for (int i = 0; i < 10; ++i) {
        MaterialPoint p;
        p.sMm = 80.0 + i * 1.0;
        p.thetaRad = 0.1 * i;
        p.radiusMm = (i < offRadiusCount) ? 18.0 : 25.0;
        in.sourceLoop.materialPoints.push_back(p);
    }
    return in;
}

static int testCleanLoopIsClassified() {
    const OuterSurfaceCutResult r = OuterSurfaceCutClassifier().classify(makeInput(0));
    EXPECT_NEAR(r.stats.droppedPointRatio, 0.0, 1e-12);
    EXPECT_TRUE(!r.stats.classificationRejected);
    EXPECT_TRUE(r.stats.kind == OuterSurfaceCutKind::ClosedSideHole);
    return 0;
}

static int testDroppedPointsBlockClassification() {
    const OuterSurfaceCutResult r = OuterSurfaceCutClassifier().classify(makeInput(3));
    EXPECT_NEAR(r.stats.droppedPointRatio, 0.3, 1e-12);
    EXPECT_TRUE(r.stats.classificationRejected);
    EXPECT_TRUE(r.stats.kind == OuterSurfaceCutKind::Unknown);
    EXPECT_TRUE(!r.stats.warnings.isEmpty());
    return 0;
}

static int testConfiguredRatioControlsGate() {
    auto input = makeInput(1);
    input.tolerances.maxDroppedPointRatio = 0.05;
    const OuterSurfaceCutResult strict = OuterSurfaceCutClassifier().classify(input);
    EXPECT_TRUE(strict.stats.classificationRejected);

    input.tolerances.maxDroppedPointRatio = 0.15;
    const OuterSurfaceCutResult relaxed = OuterSurfaceCutClassifier().classify(input);
    EXPECT_TRUE(!relaxed.stats.classificationRejected);
    EXPECT_TRUE(relaxed.stats.kind == OuterSurfaceCutKind::ClosedSideHole);
    return 0;
}

int main() {
    if (int r = testCleanLoopIsClassified()) return r;
    if (int r = testDroppedPointsBlockClassification()) return r;
    if (int r = testConfiguredRatioControlsGate()) return r;
    std::cout << "test_cut_topology_gate OK" << std::endl;
    return 0;
}
