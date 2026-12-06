#include <core/export/DevelopedCenterline.h>
#include <core/export/StraightTubeBuilder.h>
#include <core/export/StraightExportTypes.h>
#include <core/export/StraightNotchedTubeExporter.h>
#include <core/export/StraightTubeStepWriter.h>
#include <core/export/CutNormalizer.h>
#include <core/export/CutterContourSectionBuilder.h>
#include <core/export/NotchBoundaryClassifier.h>
#include <core/export/NotchLoopExtractor.h>
#include <core/export/OuterSurfaceAnalyticCylinderPreviewBuilder.h>
#include <core/export/OuterSurfaceCamSafeCylinderBuilder.h>
#include <core/export/OuterSurfaceCutTopology.h>
#include <core/export/OuterSurfaceLaserPathBuilder.h>
#include <core/export/OuterSurfaceTrimmedTubeBuilder.h>
#include <core/export/ParametricEndCopeBuilder.h>
#include <core/export/TubeMaterialMapper.h>
#include <core/occt/TubeBuilder.h>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <Bnd_Box.hxx>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <gp_Vec.hxx>
#include <cmath>
#include <iostream>
#include <limits>
#include <optional>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define EXPECT_TRUE(e) \
    do { \
        if (!(e)) { \
            std::cerr << "FAIL " #e " line " << __LINE__ << std::endl; \
            return 1; \
        } \
    } while (0)

#define EXPECT_EQ(a,b) \
    do { \
        if (!((a)==(b))) { \
            std::cerr << "FAIL EQ line " << __LINE__ << std::endl; \
            return 1; \
        } \
    } while (0)

#define EXPECT_NEAR(a,b,t) \
    do { \
        if (std::abs((a)-(b))>(t)) { \
            std::cerr << "FAIL NEAR line " << __LINE__ << std::endl; \
            return 1; \
        } \
    } while (0)

#define EXPECT_GT(a,b) \
    do { \
        if (!((a)>(b))) { \
            std::cerr << "FAIL GT line " << __LINE__ << std::endl; \
            return 1; \
        } \
    } while (0)

static TubeCAD::Export::MaterialPoint mp(double s, double theta, double r) {
    TubeCAD::Export::MaterialPoint p;
    p.sMm = s;
    p.thetaRad = theta;
    p.radiusMm = r;
    return p;
}

static gp_Pnt bentSurfacePoint(const TubeCAD::Export::DevelopedCenterline& centerline,
                               const TubeCAD::Export::MaterialPoint& p) {
    const std::optional<TubeCAD::Export::TubeFrame> frame = centerline.frameAt(p.sMm);
    if (!frame) {
        return gp_Pnt(p.sMm, p.radiusMm * std::cos(p.thetaRad), p.radiusMm * std::sin(p.thetaRad));
    }
    gp_Vec radial(frame->normal);
    radial.Multiply(p.radiusMm * std::cos(p.thetaRad));
    gp_Vec binormal(frame->binormal);
    binormal.Multiply(p.radiusMm * std::sin(p.thetaRad));
    return frame->origin.Translated(radial + binormal);
}

static TubeCAD::Export::OuterSurfaceLaserPathStats makeSyntheticRoundedSlotPath(double radius) {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.usesOuterSurfaceOnly = true;
    path.ignoredInnerLoop = true;
    path.isClosed = true;
    path.sampledPointCount = 160;

    const double centerS = 150.0;
    const double halfLength = 32.0;
    const double halfTheta = 0.32;
    const double capRadiusS = 12.0;
    for (int i = 0; i < 160; ++i) {
        const double t = 2.0 * M_PI * static_cast<double>(i) / 160.0;
        double s = centerS;
        double theta = 1.2;
        if (std::cos(t) >= 0.0) {
            s = centerS + halfLength + capRadiusS * std::cos(t);
            theta += halfTheta * std::sin(t);
        } else {
            s = centerS - halfLength + capRadiusS * std::cos(t);
            theta += halfTheta * std::sin(t);
        }
        path.developedPoints.push_back({s, theta, radius});
        path.straightPoints.push_back(gp_Pnt(s, radius * std::cos(theta), radius * std::sin(theta)));
    }
    return path;
}

static int testDevelopedLine() {
    using namespace TubeCAD::Export;

    CenterlineSegment s;
    s.type = CenterlineSegmentType::Line;
    s.p1 = gp_Pnt(0, 0, 0);
    s.p2 = gp_Pnt(100, 0, 0);

    DevelopedCenterline c;
    EXPECT_TRUE(c.buildFromSegments({s}));
    EXPECT_NEAR(c.totalLengthMm(), 100, 1e-6);
    EXPECT_EQ(c.bendZones().size(), size_t(0));

    auto f = c.frameAt(50);
    EXPECT_TRUE(f.has_value());
    EXPECT_NEAR(f->origin.X(), 50, 1e-6);

    return 0;
}

static int testDevelopedArc() {
    using namespace TubeCAD::Export;

    CenterlineSegment a;
    a.type = CenterlineSegmentType::Arc;
    a.center = gp_Pnt(0, 0, 0);
    a.radius = 50;
    a.normal = gp_Dir(0, 0, 1);
    a.p1 = gp_Pnt(50, 0, 0);
    a.p2 = gp_Pnt(35.3553390593, 35.3553390593, 0);
    a.p3 = gp_Pnt(0, 50, 0);

    DevelopedCenterline c;
    EXPECT_TRUE(c.buildFromSegments({a}));
    EXPECT_NEAR(c.totalLengthMm(), 50 * M_PI / 2, 1e-6);
    EXPECT_EQ(c.bendZones().size(), size_t(1));
    EXPECT_NEAR(c.bendZones()[0].bendAngleDeg, 90, 1e-6);

    return 0;
}

static int testDevelopedEmptySegmentsFail() {
    using namespace TubeCAD::Export;

    DevelopedCenterline c;
    EXPECT_TRUE(!c.buildFromSegments({}));
    EXPECT_NEAR(c.totalLengthMm(), 0, 1e-9);

    return 0;
}

static int testDevelopedLineProjectionAccuracy() {
    using namespace TubeCAD::Export;

    CenterlineSegment s;
    s.type = CenterlineSegmentType::Line;
    s.p1 = gp_Pnt(0, 0, 0);
    s.p2 = gp_Pnt(10000, 0, 0);

    DevelopedCenterline c;
    EXPECT_TRUE(c.buildFromSegments({s}));

    auto projected = c.projectPointToS(gp_Pnt(1234.5, 12.0, -4.0));
    EXPECT_TRUE(projected.has_value());
    EXPECT_NEAR(*projected, 1234.5, 1e-6);

    return 0;
}

static int testDevelopedNegativeArcLengthPositive() {
    using namespace TubeCAD::Export;

    CenterlineSegment a;
    a.type = CenterlineSegmentType::Arc;
    a.center = gp_Pnt(0, 0, 0);
    a.radius = 50;
    a.normal = gp_Dir(0, 0, 1);
    a.p1 = gp_Pnt(50, 0, 0);
    a.p2 = gp_Pnt(35.3553390593, -35.3553390593, 0);
    a.p3 = gp_Pnt(0, -50, 0);

    DevelopedCenterline c;
    EXPECT_TRUE(c.buildFromSegments({a}));
    EXPECT_NEAR(c.totalLengthMm(), 50 * M_PI / 2, 1e-6);
    EXPECT_EQ(c.bendZones().size(), size_t(1));
    EXPECT_NEAR(c.bendZones()[0].bendAngleDeg, 90, 1e-6);

    return 0;
}

static int testDevelopedInvalidArcOffRadiusFails() {
    using namespace TubeCAD::Export;

    CenterlineSegment a;
    a.type = CenterlineSegmentType::Arc;
    a.center = gp_Pnt(0, 0, 0);
    a.radius = 50;
    a.normal = gp_Dir(0, 0, 1);
    a.p1 = gp_Pnt(50, 0, 0);
    a.p2 = gp_Pnt(45, 35.3553390593, 0);
    a.p3 = gp_Pnt(0, 55, 0);

    DevelopedCenterline c;
    EXPECT_TRUE(!c.buildFromSegments({a}));

    return 0;
}

static int testDevelopedArcProjectionAccuracy() {
    using namespace TubeCAD::Export;

    CenterlineSegment a;
    a.type = CenterlineSegmentType::Arc;
    a.center = gp_Pnt(0, 0, 0);
    a.radius = 50;
    a.normal = gp_Dir(0, 0, 1);
    a.p1 = gp_Pnt(50, 0, 0);
    a.p2 = gp_Pnt(35.3553390593, 35.3553390593, 0);
    a.p3 = gp_Pnt(0, 50, 0);

    DevelopedCenterline c;
    EXPECT_TRUE(c.buildFromSegments({a}));

    auto projected = c.projectPointToS(gp_Pnt(36.0624458405, 36.0624458405, 3));
    EXPECT_TRUE(projected.has_value());
    EXPECT_NEAR(*projected, 50 * M_PI / 4, 1e-6);

    return 0;
}

static int testDevelopedInvalidArcOffPlaneFails() {
    using namespace TubeCAD::Export;

    CenterlineSegment a;
    a.type = CenterlineSegmentType::Arc;
    a.center = gp_Pnt(0, 0, 0);
    a.radius = 50;
    a.normal = gp_Dir(0, 0, 1);
    a.p1 = gp_Pnt(50, 0, 0);
    a.p2 = gp_Pnt(35.0, 35.3553390593, 5.0);
    a.p3 = gp_Pnt(0, 50, 0);

    DevelopedCenterline c;
    EXPECT_TRUE(!c.buildFromSegments({a}));

    return 0;
}

static int testDevelopedLineToArcFrameContinuity() {
    using namespace TubeCAD::Export;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(50, -100, 0);
    line.p2 = gp_Pnt(50, 0, 0);

    CenterlineSegment arc;
    arc.type = CenterlineSegmentType::Arc;
    arc.center = gp_Pnt(0, 0, 0);
    arc.radius = 50;
    arc.normal = gp_Dir(0, 0, 1);
    arc.p1 = gp_Pnt(50, 0, 0);
    arc.p2 = gp_Pnt(35.3553390593, 35.3553390593, 0);
    arc.p3 = gp_Pnt(0, 50, 0);

    DevelopedCenterline c;
    EXPECT_TRUE(c.buildFromSegments({line, arc}));

    const double joinS = 100;
    auto before = c.frameAt(joinS - 1e-5);
    auto after = c.frameAt(joinS + 1e-5);
    EXPECT_TRUE(before.has_value());
    EXPECT_TRUE(after.has_value());
    EXPECT_GT(gp_Vec(before->normal).Dot(gp_Vec(after->normal)), 0.99);
    EXPECT_GT(gp_Vec(before->binormal).Dot(gp_Vec(after->binormal)), 0.99);

    return 0;
}

static int testMapperLine() {
    using namespace TubeCAD::Export;

    CenterlineSegment s;
    s.type = CenterlineSegmentType::Line;
    s.p1 = gp_Pnt(0, 0, 0);
    s.p2 = gp_Pnt(100, 0, 0);

    DevelopedCenterline c;
    EXPECT_TRUE(c.buildFromSegments({s}));

    TubeMaterialMapper m(c);
    auto mp = m.bentPointToMaterial(gp_Pnt(25, 10, 5));
    EXPECT_TRUE(mp.has_value());
    EXPECT_NEAR(mp->sMm, 25, 1e-3);
    EXPECT_NEAR(mp->thetaRad, std::atan2(5.0, 10.0), 1e-6);
    EXPECT_NEAR(mp->radiusMm, std::sqrt(125.0), 1e-3);

    gp_Pnt p = m.materialToStraightPoint(*mp);
    EXPECT_NEAR(p.X(), 25, 1e-6);
    EXPECT_NEAR(p.Y(), 10, 1e-6);
    EXPECT_NEAR(p.Z(), 5, 1e-6);

    auto centerlinePoint = m.bentPointToMaterial(gp_Pnt(25, 0, 0));
    EXPECT_TRUE(!centerlinePoint.has_value());

    return 0;
}

static int testMapperBendWarning() {
    std::cerr << "ENTER testMapperBendWarning" << std::endl;
    using namespace TubeCAD::Export;
    std::cerr << "AFTER 0" << std::endl;

    CenterlineSegment a;
    std::cerr << "AFTER 1" << std::endl;
    a.type = CenterlineSegmentType::Arc;
    std::cerr << "AFTER 2" << std::endl;
    a.center = gp_Pnt(0, 0, 0);
    std::cerr << "AFTER 3" << std::endl;
    a.radius = 50;
    std::cerr << "AFTER 4" << std::endl;
    a.normal = gp_Dir(0, 0, 1);
    std::cerr << "AFTER 5" << std::endl;
    a.p1 = gp_Pnt(50, 0, 0);
    std::cerr << "AFTER 6" << std::endl;
    a.p2 = gp_Pnt(35.3553390593, 35.3553390593, 0);
    std::cerr << "AFTER 7" << std::endl;
    a.p3 = gp_Pnt(0, 50, 0);
    std::cerr << "AFTER 8" << std::endl;

    DevelopedCenterline c;
    std::cerr << "AFTER 9" << std::endl;
    EXPECT_TRUE(c.buildFromSegments({a}));
    std::cerr << "AFTER 10" << std::endl;

    TubeMaterialMapper m(c);
    std::cerr << "AFTER 11" << std::endl;
    MappedNotchLoop loop;
    std::cerr << "AFTER 12" << std::endl;
    loop.id = QStringLiteral("N1");
    std::cerr << "AFTER B0" << std::endl;
    loop.materialPoints.push_back({10, 0, 20});
    std::cerr << "AFTER B1" << std::endl;
    loop.materialPoints.push_back({20, 0.2, 20});
    std::cerr << "AFTER B2" << std::endl;

    m.annotateBendOverlap(loop);
    std::cerr << "AFTER B3" << std::endl;
    EXPECT_TRUE(loop.overlapsBend);
    std::cerr << "AFTER B4" << std::endl;
    EXPECT_EQ(loop.overlapBendIds.size(), 1);
    std::cerr << "AFTER B5" << std::endl;
    EXPECT_TRUE(!loop.warnings.isEmpty());
    std::cerr << "AFTER B6" << std::endl;
    EXPECT_TRUE(loop.warnings.join(QStringLiteral("\n")).contains(QStringLiteral("geometric-only compensation")));
    std::cerr << "AFTER B7" << std::endl;

    m.annotateBendOverlap(loop);
    std::cerr << "AFTER C_ANNOTATE" << std::endl;
    EXPECT_TRUE(loop.overlapsBend);
    std::cerr << "AFTER C_OVERLAPS" << std::endl;
    EXPECT_EQ(loop.overlapBendIds.size(), 1);
    std::cerr << "AFTER C_IDS" << std::endl;
    EXPECT_EQ(loop.warnings.size(), 1);
    std::cerr << "AFTER C_WARN_SIZE" << std::endl;
    EXPECT_TRUE(loop.warnings.front().contains(QStringLiteral("Notch N1 overlaps bend zone")));
    std::cerr << "AFTER C_WARN_TEXT1" << std::endl;
    EXPECT_TRUE(loop.warnings.front().contains(QStringLiteral("geometric-only compensation")));
    std::cerr << "AFTER C_WARN_TEXT2" << std::endl;

    loop.materialPoints.clear();
    std::cerr << "AFTER D0" << std::endl;
    loop.materialPoints.push_back({100, 0, 20});
    std::cerr << "AFTER D1" << std::endl;
    loop.materialPoints.push_back({110, 0.2, 20});
    std::cerr << "AFTER D2" << std::endl;

    m.annotateBendOverlap(loop);
    std::cerr << "AFTER D3" << std::endl;
    EXPECT_TRUE(!loop.overlapsBend);
    std::cerr << "AFTER D4" << std::endl;
    EXPECT_EQ(loop.overlapBendIds.size(), 0);
    std::cerr << "AFTER D5" << std::endl;
    EXPECT_TRUE(loop.warnings.isEmpty());
    std::cerr << "AFTER D6" << std::endl;

    return 0;
}

static int testStraightTubeBuilder() {
    using namespace TubeCAD::Export;

    StraightTubeBuilder b;
    TopoDS_Shape s = b.buildHollowTube(100, 20, 2);
    EXPECT_TRUE(!s.IsNull());

    BRepCheck_Analyzer a(s);
    EXPECT_TRUE(a.IsValid());

    auto rings = b.buildBendMarkerRings({{"B1", 10, 20, 45, 50}}, 10);
    EXPECT_EQ(rings.size(), size_t(2));
    EXPECT_TRUE(!rings[0].IsNull());
    EXPECT_TRUE(!rings[1].IsNull());

    return 0;
}

static int testStraightTubeBuilderInvalidTubeDimensions() {
    using namespace TubeCAD::Export;

    StraightTubeBuilder b;
    EXPECT_TRUE(b.buildHollowTube(0, 20, 2).IsNull());
    EXPECT_TRUE(b.buildHollowTube(-1, 20, 2).IsNull());
    EXPECT_TRUE(b.buildHollowTube(100, 0, 2).IsNull());
    EXPECT_TRUE(b.buildHollowTube(100, -20, 2).IsNull());
    EXPECT_TRUE(b.buildHollowTube(100, 20, 0).IsNull());
    EXPECT_TRUE(b.buildHollowTube(100, 20, -1).IsNull());
    EXPECT_TRUE(b.buildHollowTube(100, 20, 10).IsNull());
    EXPECT_TRUE(b.buildHollowTube(std::numeric_limits<double>::quiet_NaN(), 20, 2).IsNull());
    EXPECT_TRUE(b.buildHollowTube(std::numeric_limits<double>::infinity(), 20, 2).IsNull());
    EXPECT_TRUE(b.buildHollowTube(100, std::numeric_limits<double>::quiet_NaN(), 2).IsNull());
    EXPECT_TRUE(b.buildHollowTube(100, 20, std::numeric_limits<double>::quiet_NaN()).IsNull());
    EXPECT_TRUE(b.buildHollowTube(100, 20, std::numeric_limits<double>::infinity()).IsNull());

    return 0;
}

static int testStraightTubeBuilderInvalidMarkerInputs() {
    using namespace TubeCAD::Export;

    StraightTubeBuilder b;
    EXPECT_TRUE(b.buildBendMarkerRings({{"B1", 10, 20, 45, 50}}, 0).empty());
    EXPECT_TRUE(b.buildBendMarkerRings({{"B1", 10, 20, 45, 50}}, -1).empty());
    EXPECT_TRUE(b.buildBendMarkerRings({{"B1", 10, 20, 45, 50}}, std::numeric_limits<double>::infinity()).empty());

    auto rings = b.buildBendMarkerRings({
        {"B1", 10, 20, 45, 50},
        {"B2", std::numeric_limits<double>::quiet_NaN(), 30, 45, 50},
        {"B3", 40, std::numeric_limits<double>::infinity(), 45, 50},
        {"B4", -1, 5, 45, 50},
        {"B5", 50, 40, 45, 50},
    }, 10);

    EXPECT_EQ(rings.size(), size_t(2));
    EXPECT_TRUE(!rings[0].IsNull());
    EXPECT_TRUE(!rings[1].IsNull());

    auto invalidRangeRings = b.buildBendMarkerRings({
        {"B1", -1, 5, 45, 50},
        {"B2", 50, 40, 45, 50},
    }, 10);
    EXPECT_TRUE(invalidRangeRings.empty());

    return 0;
}

static int testCutNormalizer() {
    using namespace TubeCAD::Export;

    NotchLoop loop;
    loop.id = QStringLiteral("N1");

    std::vector<MaterialPoint> pts = {
        {20, -0.2, 10},
        {20, 0.2, 10},
        {30, 0.2, 10},
        {30, -0.2, 10},
    };

    CutNormalizer n;
    auto cut = n.buildCuttingTool(
        loop,
        pts,
        10,
        8,
        CutNormalizationMode::NormalToTubeSurface);

    EXPECT_TRUE(!cut.cuttingTool.IsNull());
    EXPECT_EQ(cut.mode, CutNormalizationMode::NormalToTubeSurface);

    int solidCount = 0;
    for (TopExp_Explorer ex(cut.cuttingTool, TopAbs_SOLID); ex.More(); ex.Next()) {
        ++solidCount;
    }
    EXPECT_GT(solidCount, 0);

    int faceCount = 0;
    for (TopExp_Explorer ex(cut.cuttingTool, TopAbs_FACE); ex.More(); ex.Next()) {
        ++faceCount;
    }
    EXPECT_GT(faceCount, 5);

    BRepCheck_Analyzer analyzer(cut.cuttingTool);
    EXPECT_TRUE(analyzer.IsValid());

    return 0;
}

static int testCutNormalizerInvalidRadii() {
    using namespace TubeCAD::Export;

    NotchLoop loop;
    loop.id = QStringLiteral("N1");

    const std::vector<MaterialPoint> pts = {
        {20, -0.2, 10},
        {20, 0.2, 10},
        {30, 0.2, 10},
        {30, -0.2, 10},
    };

    CutNormalizer n;

    auto zeroOuter = n.buildCuttingTool(loop, pts, 0, 0, CutNormalizationMode::NormalToTubeSurface);
    EXPECT_TRUE(zeroOuter.cuttingTool.IsNull());
    EXPECT_TRUE(!zeroOuter.warnings.isEmpty());

    auto negativeInner = n.buildCuttingTool(loop, pts, 10, -1, CutNormalizationMode::NormalToTubeSurface);
    EXPECT_TRUE(negativeInner.cuttingTool.IsNull());
    EXPECT_TRUE(!negativeInner.warnings.isEmpty());

    auto nanOuter = n.buildCuttingTool(
        loop,
        pts,
        std::numeric_limits<double>::quiet_NaN(),
        8,
        CutNormalizationMode::NormalToTubeSurface);
    EXPECT_TRUE(nanOuter.cuttingTool.IsNull());
    EXPECT_TRUE(!nanOuter.warnings.isEmpty());

    auto nanInner = n.buildCuttingTool(
        loop,
        pts,
        10,
        std::numeric_limits<double>::quiet_NaN(),
        CutNormalizationMode::NormalToTubeSurface);
    EXPECT_TRUE(nanInner.cuttingTool.IsNull());
    EXPECT_TRUE(!nanInner.warnings.isEmpty());

    return 0;
}

static int testCutNormalizerInvalidMaterialPoints() {
    using namespace TubeCAD::Export;

    NotchLoop loop;
    loop.id = QStringLiteral("N1");

    const std::vector<MaterialPoint> validPts = {
        {20, -0.2, 10},
        {20, 0.2, 10},
        {30, 0.2, 10},
        {30, -0.2, 10},
    };

    CutNormalizer n;

    auto invalidS = validPts;
    invalidS[0].sMm = std::numeric_limits<double>::quiet_NaN();
    auto nanS = n.buildCuttingTool(loop, invalidS, 10, 8, CutNormalizationMode::NormalToTubeSurface);
    EXPECT_TRUE(nanS.cuttingTool.IsNull());
    EXPECT_TRUE(!nanS.warnings.isEmpty());

    auto invalidTheta = validPts;
    invalidTheta[1].thetaRad = std::numeric_limits<double>::infinity();
    auto infTheta = n.buildCuttingTool(loop, invalidTheta, 10, 8, CutNormalizationMode::NormalToTubeSurface);
    EXPECT_TRUE(infTheta.cuttingTool.IsNull());
    EXPECT_TRUE(!infTheta.warnings.isEmpty());

    auto invalidRadius = validPts;
    invalidRadius[2].radiusMm = std::numeric_limits<double>::quiet_NaN();
    auto nanRadius = n.buildCuttingTool(loop, invalidRadius, 10, 8, CutNormalizationMode::NormalToTubeSurface);
    EXPECT_TRUE(nanRadius.cuttingTool.IsNull());
    EXPECT_TRUE(!nanRadius.warnings.isEmpty());

    return 0;
}

static int testParametricEndCopeBuilderCreatesSolidWithWallThickness() {
    using namespace TubeCAD::Export;

    MaterialNotchLoop outer;
    outer.id = QStringLiteral("outer");
    outer.role = NotchLoopRole::Outer;
    MaterialNotchLoop inner;
    inner.id = QStringLiteral("inner");
    inner.role = NotchLoopRole::Inner;

    for (int i = 0; i < 24; ++i) {
        const double theta = -M_PI + 2.0 * M_PI * static_cast<double>(i) / 24.0;
        const double sOuter = 10.0 + 5.0 * std::cos(theta);
        const double sInner = 8.5 + 4.5 * std::cos(theta);
        outer.materialPoints.push_back({sOuter, theta, 19.05});
        inner.materialPoints.push_back({sInner, theta, 17.05});
    }

    ParametricEndCopeBuilder builder;
    ParametricEndCopeInput input;
    input.id = QStringLiteral("TubeNotch_1");
    input.side = EndCopeSide::Start;
    input.outerLoop = outer;
    input.innerLoop = inner;
    input.developedLengthMm = 291.1095683771965;
    input.outerRadiusMm = 19.05;
    input.innerRadiusMm = 17.05;
    input.thetaSampleCount = 72;

    const ParametricEndCopeResult result = builder.build(input);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.stats.faceCount > 20);
    EXPECT_TRUE(result.stats.outerSampleCount == 72);
    EXPECT_TRUE(result.stats.innerSampleCount == 72);
    BRepCheck_Analyzer analyzer(result.shape);
    EXPECT_TRUE(analyzer.IsValid());
    return 0;
}

static int testNotchExtractorEmpty() {
    using namespace TubeCAD::Export;

    TubeMember t;
    t.id = 7;
    t.name = "Untrimmed";
    t.isBuilt = true;
    t.isTrimmed = false;

    NotchLoopExtractor e;
    auto loops = e.extractFromTube(t, 0.25);
    EXPECT_EQ(loops.size(), size_t(0));

    return 0;
}

static int testExtractorUsesExplicitTubeNotchLoopsWithoutTrimmedShape() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 77;
    tube.isBuilt = true;
    tube.isTrimmed = true;

    TubeNotchBoundaryLoop loop;
    loop.id = QStringLiteral("TubeNotch_1_loop_1");
    loop.sourceFeature = QStringLiteral("TubeNotch_1");
    loop.points = {
        gp_Pnt(60, 19.05, 0),
        gp_Pnt(60, 0, 19.05),
        gp_Pnt(60, -19.05, 0),
        gp_Pnt(60, 0, -19.05)
    };
    tube.explicitNotchLoops.push_back(loop);

    NotchLoopExtractor extractor;
    const auto loops = extractor.extractFromTube(tube, 0.25);
    EXPECT_EQ(loops.size(), size_t(1));
    EXPECT_EQ(loops[0].id, QStringLiteral("TubeNotch_1_loop_1"));
    EXPECT_EQ(loops[0].tubeId, 77);
    EXPECT_EQ(loops[0].relatedTubeId, -1);
    EXPECT_EQ(loops[0].bentPoints.size(), size_t(4));
    return 0;
}

static int testExtractorKeepsOuterExplicitLoopPerSourceFeature() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 78;
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;

    CenterlineSegment centerline;
    centerline.type = CenterlineSegmentType::Line;
    centerline.p1 = gp_Pnt(0, 0, 0);
    centerline.p2 = gp_Pnt(120, 0, 0);
    tube.builderSegments.push_back(centerline);

    TubeNotchBoundaryLoop inner;
    inner.id = QStringLiteral("TubeNotch_1_loop_1");
    inner.sourceFeature = QStringLiteral("TubeNotch_1");
    inner.points = {
        gp_Pnt(60, 17.05, 0),
        gp_Pnt(60, 0, 17.05),
        gp_Pnt(60, -17.05, 0),
        gp_Pnt(60, 17.05, 0)
    };

    TubeNotchBoundaryLoop outer;
    outer.id = QStringLiteral("TubeNotch_1_loop_2");
    outer.sourceFeature = QStringLiteral("TubeNotch_1");
    outer.points = {
        gp_Pnt(60, 19.05, 0),
        gp_Pnt(60, 0, 19.05),
        gp_Pnt(60, -19.05, 0),
        gp_Pnt(60, 19.05, 0)
    };

    tube.explicitNotchLoops.push_back(inner);
    tube.explicitNotchLoops.push_back(outer);

    NotchLoopExtractor extractor;
    const auto loops = extractor.extractFromTube(tube, 0.25);
    EXPECT_EQ(loops.size(), size_t(1));
    EXPECT_EQ(loops[0].id, QStringLiteral("TubeNotch_1_loop_2"));
    EXPECT_EQ(loops[0].bentPoints.size(), size_t(3));
    return 0;
}

static int testClassifierKeepsOuterAndInnerLoopsPerFeature() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 101;
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;

    CenterlineSegment centerline;
    centerline.type = CenterlineSegmentType::Line;
    centerline.p1 = gp_Pnt(0, 0, 0);
    centerline.p2 = gp_Pnt(120, 0, 0);
    tube.builderSegments.push_back(centerline);

    TubeNotchBoundaryLoop inner;
    inner.id = QStringLiteral("TubeNotch_1_loop_1");
    inner.sourceFeature = QStringLiteral("TubeNotch_1");
    inner.points = {
        gp_Pnt(8, 17.05, 0), gp_Pnt(10, 0, 17.05),
        gp_Pnt(8, -17.05, 0), gp_Pnt(6, 0, -17.05), gp_Pnt(8, 17.05, 0)
    };

    TubeNotchBoundaryLoop outer;
    outer.id = QStringLiteral("TubeNotch_1_loop_2");
    outer.sourceFeature = QStringLiteral("TubeNotch_1");
    outer.points = {
        gp_Pnt(9, 19.05, 0), gp_Pnt(12, 0, 19.05),
        gp_Pnt(9, -19.05, 0), gp_Pnt(5, 0, -19.05), gp_Pnt(9, 19.05, 0)
    };

    tube.explicitNotchLoops.push_back(inner);
    tube.explicitNotchLoops.push_back(outer);

    NotchBoundaryClassifier classifier;
    const auto groups = classifier.classify(tube);
    EXPECT_EQ(groups.size(), size_t(1));
    EXPECT_EQ(groups[0].sourceFeature, QStringLiteral("TubeNotch_1"));
    EXPECT_TRUE(groups[0].outerLoop.has_value());
    EXPECT_TRUE(groups[0].innerLoop.has_value());
    EXPECT_EQ(groups[0].outerLoop->id, QStringLiteral("TubeNotch_1_loop_2"));
    EXPECT_EQ(groups[0].innerLoop->id, QStringLiteral("TubeNotch_1_loop_1"));
    EXPECT_NEAR(groups[0].outerLoop->averageRadiusMm, 19.05, 0.05);
    EXPECT_NEAR(groups[0].innerLoop->averageRadiusMm, 17.05, 0.05);
    return 0;
}

static int testNotchBoundaryClassifierDoesNotAssignMixedSingleLoopAsBothWalls() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 777;
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(291, 0, 0);
    tube.builderSegments.push_back(line);

    TubeNotchBoundaryLoop loop;
    loop.id = QStringLiteral("mixed_loop");
    loop.sourceFeature = QStringLiteral("mixed_feature");
    loop.points.push_back(gp_Pnt(291, 17.05, 0));
    loop.points.push_back(gp_Pnt(270, 17.05, 0));
    loop.points.push_back(gp_Pnt(291, 19.05, 0));
    loop.points.push_back(gp_Pnt(270, 19.05, 0));
    tube.explicitNotchLoops.push_back(loop);

    NotchBoundaryClassifier classifier;
    const auto features = classifier.classify(tube);
    EXPECT_EQ(features.size(), size_t(1));
    EXPECT_TRUE(!features.front().outerLoop.has_value() || !features.front().innerLoop.has_value());
    EXPECT_TRUE(!(features.front().outerLoop.has_value() && features.front().innerLoop.has_value()));
    return 0;
}

static int testReportJson() {
    using namespace TubeCAD::Export;

    StraightTubeReport r;
    r.tubeId = 3;
    r.tubeName = "Tube 3";
    r.outerDiameterMm = 25;
    r.wallThicknessMm = 2;
    r.developedLengthMm = 500;
    r.warnings << "sample warning";

    QJsonObject j = r.toJson();
    EXPECT_EQ(j.value("tubeId").toInt(), 3);
    EXPECT_EQ(j.value("cutNormalizationMode").toString(), QStringLiteral("normalToTubeSurface"));
    EXPECT_EQ(j.value("bendCompensationMode").toString(), QStringLiteral("geometricOnly"));
    EXPECT_TRUE(j.value("warnings").toArray().size() == 1);

    return 0;
}

static int testExporterRejectsMissingTube() {
    using namespace TubeCAD::Export;

    RollCageProject project;
    StraightNotchedTubeExporter exporter;
    StraightExportOptions options;
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    auto result = exporter.exportTube(project, 999, dir.path() + "/missing", options);
    EXPECT_TRUE(!result.success);
    EXPECT_TRUE(result.errorMessage.contains("not found", Qt::CaseInsensitive));

    return 0;
}

static int testExporterCutsFullWrapStartEndCope() {
    using namespace TubeCAD::Export;

    constexpr double outerRadius = 19.05;
    constexpr double innerRadius = 17.05;
    RollCageProject project;

    TubeMember tube;
    tube.id = 91;
    tube.name = QStringLiteral("FullWrapStartCope");
    tube.outerDiameter = outerRadius * 2.0;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;
    tube.state = TubeState::TRIMMED;

    CenterlineSegment segment;
    segment.type = CenterlineSegmentType::Line;
    segment.p1 = gp_Pnt(0, 0, 0);
    segment.p2 = gp_Pnt(120, 0, 0);
    tube.builderSegments.push_back(segment);

    TubeNotchBoundaryLoop outerLoop;
    outerLoop.id = QStringLiteral("TubeNotch_start_loop_2");
    outerLoop.sourceFeature = QStringLiteral("TubeNotch_start");
    outerLoop.points = {
        gp_Pnt(15.220897233536995, 1.166476076187854e-15, -19.05),
        gp_Pnt(13.301303372362996, 9.894009202433999, -16.279160970461003),
        gp_Pnt(8.882789242563994, 16.554409266215, -9.426241766827),
        gp_Pnt(6.0969184791789965, 19.047406535055003, 0.31433149435999996),
        gp_Pnt(9.150950951467998, 16.267272717978997, 9.913543176831999),
        gp_Pnt(13.508365094384999, 9.404551926986, 16.566740869967),
        gp_Pnt(15.195745043136993, -0.6047568780620017, 19.040398344532004),
        gp_Pnt(12.474708254088995, -10.280141511065997, 16.038116800686),
        gp_Pnt(7.437109596097997, -16.635857571314, 9.281742447781998),
        gp_Pnt(4.170500844408998, -19.047331120252, -0.3188686179120033),
        gp_Pnt(7.742384412490999, -16.361073076871, -9.757960226055998),
        gp_Pnt(12.723741395211995, -9.804105354739, -16.333463141452)
    };
    TubeNotchBoundaryLoop innerLoop;
    innerLoop.id = QStringLiteral("TubeNotch_start_loop_1");
    innerLoop.sourceFeature = QStringLiteral("TubeNotch_start");
    for (const gp_Pnt& point : outerLoop.points) {
        const double theta = std::atan2(point.Z(), point.Y());
        innerLoop.points.push_back(gp_Pnt(
            point.X() - 1.0,
            innerRadius * std::cos(theta),
            innerRadius * std::sin(theta)));
    }
    tube.explicitNotchLoops.push_back(innerLoop);
    tube.explicitNotchLoops.push_back(outerLoop);

    const int tubeId = project.addTube(tube);
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    StraightNotchedTubeExporter exporter;
    StraightExportOptions options;
    options.writeStep = true;
    options.writeReport = true;

    const QString basePath = dir.path() + QStringLiteral("/full_wrap_start");
    const StraightExportResult result = exporter.exportTube(project, tubeId, basePath, options);
    EXPECT_TRUE(result.success);

    QFile reportFile(basePath + QStringLiteral(".json"));
    EXPECT_TRUE(reportFile.open(QIODevice::ReadOnly));
    const QJsonDocument document = QJsonDocument::fromJson(reportFile.readAll());
    EXPECT_TRUE(document.isObject());

    const QJsonArray notches = document.object().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 1);
    const QJsonObject notch = notches.at(0).toObject();
    EXPECT_TRUE(notch.contains(QStringLiteral("classifiedLoops")));
    EXPECT_TRUE(notch.value(QStringLiteral("classifiedLoops")).toArray().size() == 2);
    EXPECT_TRUE(notch.contains(QStringLiteral("outerMaterialLoop")));
    EXPECT_TRUE(notch.contains(QStringLiteral("innerMaterialLoop")));
    EXPECT_TRUE(notch.contains(QStringLiteral("reconstructionMode")));
    EXPECT_EQ(notch.value(QStringLiteral("reconstructionMode")).toString(), QStringLiteral("outerSurfaceLaserPathEndCope"));
    const QJsonObject laserPath = notch.value(QStringLiteral("laserPath")).toObject();
    EXPECT_TRUE(laserPath.value(QStringLiteral("usesOuterSurfaceOnly")).toBool());
    EXPECT_TRUE(laserPath.value(QStringLiteral("sampledPointCount")).toInt() >= 128);
    EXPECT_TRUE(laserPath.value(QStringLiteral("maxSegmentLengthMm")).toDouble() < 6.0);
    EXPECT_TRUE(notch.value(QStringLiteral("shapeAfter")).toObject().value(QStringLiteral("xSpanMm")).toDouble() > 100.0);
    if (!notch.value(QStringLiteral("cutToolCreated")).toBool() ||
        !notch.value(QStringLiteral("booleanCutSucceeded")).toBool()) {
        std::cerr << QJsonDocument(notch).toJson(QJsonDocument::Compact).constData() << std::endl;
    }
    EXPECT_TRUE(notch.value(QStringLiteral("cutToolCreated")).toBool());
    EXPECT_TRUE(notch.value(QStringLiteral("booleanCutSucceeded")).toBool());
    EXPECT_TRUE(notch.value(QStringLiteral("cutWarnings")).toArray().isEmpty());

    QFile stepFile(basePath + QStringLiteral(".step"));
    EXPECT_TRUE(stepFile.open(QIODevice::ReadOnly));
    const QByteArray stepPayload = stepFile.readAll();
    EXPECT_TRUE(stepPayload.contains("ADVANCED_FACE"));
    EXPECT_TRUE(stepPayload.contains("SHELL_BASED_SURFACE_MODEL") || stepPayload.contains("OPEN_SHELL"));
    EXPECT_TRUE(document.object().value(QStringLiteral("finalShape")).toObject().value(QStringLiteral("xSpanMm")).toDouble() > 100.0);

    return 0;
}

static int testExporterCutsFullWrapEndEndCope() {
    using namespace TubeCAD::Export;

    constexpr double outerRadius = 19.05;
    constexpr double innerRadius = 17.05;
    constexpr double length = 120.0;
    RollCageProject project;

    TubeMember tube;
    tube.id = 92;
    tube.name = QStringLiteral("FullWrapEndCope");
    tube.outerDiameter = outerRadius * 2.0;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;
    tube.state = TubeState::TRIMMED;

    CenterlineSegment segment;
    segment.type = CenterlineSegmentType::Line;
    segment.p1 = gp_Pnt(0, 0, 0);
    segment.p2 = gp_Pnt(length, 0, 0);
    tube.builderSegments.push_back(segment);

    TubeNotchBoundaryLoop outerLoop;
    outerLoop.id = QStringLiteral("TubeNotch_end_loop_2");
    outerLoop.sourceFeature = QStringLiteral("TubeNotch_end");
    const std::vector<gp_Pnt> startCope = {
        gp_Pnt(15.220897233536995, 1.166476076187854e-15, -19.05),
        gp_Pnt(13.301303372362996, 9.894009202433999, -16.279160970461003),
        gp_Pnt(8.882789242563994, 16.554409266215, -9.426241766827),
        gp_Pnt(6.0969184791789965, 19.047406535055003, 0.31433149435999996),
        gp_Pnt(9.150950951467998, 16.267272717978997, 9.913543176831999),
        gp_Pnt(13.508365094384999, 9.404551926986, 16.566740869967),
        gp_Pnt(15.195745043136993, -0.6047568780620017, 19.040398344532004),
        gp_Pnt(12.474708254088995, -10.280141511065997, 16.038116800686),
        gp_Pnt(7.437109596097997, -16.635857571314, 9.281742447781998),
        gp_Pnt(4.170500844408998, -19.047331120252, -0.3188686179120033),
        gp_Pnt(7.742384412490999, -16.361073076871, -9.757960226055998),
        gp_Pnt(12.723741395211995, -9.804105354739, -16.333463141452)
    };
    for (const gp_Pnt& point : startCope) {
        outerLoop.points.push_back(gp_Pnt(length - point.X(), point.Y(), point.Z()));
    }
    TubeNotchBoundaryLoop innerLoop;
    innerLoop.id = QStringLiteral("TubeNotch_end_loop_1");
    innerLoop.sourceFeature = QStringLiteral("TubeNotch_end");
    for (const gp_Pnt& point : outerLoop.points) {
        const double theta = std::atan2(point.Z(), point.Y());
        innerLoop.points.push_back(gp_Pnt(
            point.X() + 1.0,
            innerRadius * std::cos(theta),
            innerRadius * std::sin(theta)));
    }
    tube.explicitNotchLoops.push_back(innerLoop);
    tube.explicitNotchLoops.push_back(outerLoop);

    const int tubeId = project.addTube(tube);
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    StraightNotchedTubeExporter exporter;
    StraightExportOptions options;
    options.writeStep = true;
    options.writeReport = true;

    const QString basePath = dir.path() + QStringLiteral("/full_wrap_end");
    const StraightExportResult result = exporter.exportTube(project, tubeId, basePath, options);
    EXPECT_TRUE(result.success);

    QFile reportFile(basePath + QStringLiteral(".json"));
    EXPECT_TRUE(reportFile.open(QIODevice::ReadOnly));
    const QJsonDocument document = QJsonDocument::fromJson(reportFile.readAll());
    EXPECT_TRUE(document.isObject());

    const QJsonArray notches = document.object().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 1);
    const QJsonObject notch = notches.at(0).toObject();
    EXPECT_EQ(notch.value(QStringLiteral("reconstructionMode")).toString(), QStringLiteral("outerSurfaceLaserPathEndCope"));
    const QJsonObject laserPath = notch.value(QStringLiteral("laserPath")).toObject();
    EXPECT_TRUE(laserPath.value(QStringLiteral("usesOuterSurfaceOnly")).toBool());
    EXPECT_TRUE(laserPath.value(QStringLiteral("sampledPointCount")).toInt() >= 128);
    EXPECT_TRUE(laserPath.value(QStringLiteral("maxSegmentLengthMm")).toDouble() < 6.0);
    if (!notch.value(QStringLiteral("cutToolCreated")).toBool() ||
        !notch.value(QStringLiteral("booleanCutSucceeded")).toBool()) {
        std::cerr << QJsonDocument(notch).toJson(QJsonDocument::Compact).constData() << std::endl;
    }
    EXPECT_TRUE(notch.value(QStringLiteral("cutToolCreated")).toBool());
    EXPECT_TRUE(notch.value(QStringLiteral("booleanCutSucceeded")).toBool());
    EXPECT_TRUE(notch.value(QStringLiteral("cutWarnings")).toArray().isEmpty());

    QFile stepFile(basePath + QStringLiteral(".step"));
    EXPECT_TRUE(stepFile.open(QIODevice::ReadOnly));
    const QByteArray stepPayload = stepFile.readAll();
    EXPECT_TRUE(stepPayload.contains("ADVANCED_FACE"));
    EXPECT_TRUE(stepPayload.contains("SHELL_BASED_SURFACE_MODEL") || stepPayload.contains("OPEN_SHELL"));

    return 0;
}

static int testSideNotchDoesNotShrinkParametricEndCopeTube() {
    using namespace TubeCAD::Export;

    constexpr double outerRadius = 19.05;
    constexpr double innerRadius = 17.05;
    constexpr double length = 291.1095683771965;
    RollCageProject project;

    TubeMember tube;
    tube.id = 93;
    tube.name = QStringLiteral("FullWrapPlusSideNotch");
    tube.outerDiameter = outerRadius * 2.0;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;
    tube.state = TubeState::TRIMMED;

    CenterlineSegment segment;
    segment.type = CenterlineSegmentType::Line;
    segment.p1 = gp_Pnt(0, 0, 0);
    segment.p2 = gp_Pnt(length, 0, 0);
    tube.builderSegments.push_back(segment);

    const std::vector<gp_Pnt> endOuter = {
        gp_Pnt(15.220897233536995, 1.166476076187854e-15, -19.05),
        gp_Pnt(13.301303372362996, 9.894009202433999, -16.279160970461003),
        gp_Pnt(8.882789242563994, 16.554409266215, -9.426241766827),
        gp_Pnt(6.0969184791789965, 19.047406535055003, 0.31433149435999996),
        gp_Pnt(9.150950951467998, 16.267272717978997, 9.913543176831999),
        gp_Pnt(13.508365094384999, 9.404551926986, 16.566740869967),
        gp_Pnt(15.195745043136993, -0.6047568780620017, 19.040398344532004),
        gp_Pnt(12.474708254088995, -10.280141511065997, 16.038116800686),
        gp_Pnt(7.437109596097997, -16.635857571314, 9.281742447781998),
        gp_Pnt(4.170500844408998, -19.047331120252, -0.3188686179120033),
        gp_Pnt(7.742384412490999, -16.361073076871, -9.757960226055998),
        gp_Pnt(12.723741395211995, -9.804105354739, -16.333463141452)
    };

    TubeNotchBoundaryLoop endInner;
    endInner.id = QStringLiteral("TubeNotch_start_loop_1");
    endInner.sourceFeature = QStringLiteral("TubeNotch_start");
    TubeNotchBoundaryLoop endOuterLoop;
    endOuterLoop.id = QStringLiteral("TubeNotch_start_loop_2");
    endOuterLoop.sourceFeature = QStringLiteral("TubeNotch_start");
    endOuterLoop.points = endOuter;
    for (const gp_Pnt& point : endOuter) {
        const double theta = std::atan2(point.Z(), point.Y());
        endInner.points.push_back(gp_Pnt(point.X() - 1.0, innerRadius * std::cos(theta), innerRadius * std::sin(theta)));
    }
    tube.explicitNotchLoops.push_back(endInner);
    tube.explicitNotchLoops.push_back(endOuterLoop);

    TubeNotchBoundaryLoop sideInner;
    sideInner.id = QStringLiteral("TubeNotch_side_loop_1");
    sideInner.sourceFeature = QStringLiteral("TubeNotch_side");
    TubeNotchBoundaryLoop sideOuter;
    sideOuter.id = QStringLiteral("TubeNotch_side_loop_2");
    sideOuter.sourceFeature = QStringLiteral("TubeNotch_side");
    const std::vector<MaterialPoint> sideOuterMaterial = {
        {174.69873044869507, 1.5707963267949017, outerRadius},
        {166.7107091911327, 0.9923750058338073, outerRadius},
        {175.47178332786353, 0.5307290688892047, outerRadius},
        {189.19973975141784, 0.5328714646009468, outerRadius},
        {202.2931637716617, 0.752572318550916, outerRadius},
        {214.21114058188869, 1.1148360076239312, outerRadius},
        {224.9896639758304, 1.565033692970116, outerRadius},
        {233.07803806642997, 2.14477688342932, outerRadius},
        {224.37898360999213, 2.6103768801416214, outerRadius},
        {210.5785312120011, 2.608456494892215, outerRadius},
        {197.47377099101726, 2.388056265379869, outerRadius},
        {185.54490263442415, 2.0249112363448, outerRadius}
    };
    for (const MaterialPoint& point : sideOuterMaterial) {
        sideOuter.points.push_back(gp_Pnt(point.sMm, outerRadius * std::cos(point.thetaRad), outerRadius * std::sin(point.thetaRad)));
        sideInner.points.push_back(gp_Pnt(point.sMm, innerRadius * std::cos(point.thetaRad), innerRadius * std::sin(point.thetaRad)));
    }
    tube.explicitNotchLoops.push_back(sideInner);
    tube.explicitNotchLoops.push_back(sideOuter);

    const int tubeId = project.addTube(tube);
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    StraightNotchedTubeExporter exporter;
    StraightExportOptions options;
    options.writeStep = true;
    options.includeStepAnnotations = true;
    options.writeReport = true;

    const QString basePath = dir.path() + QStringLiteral("/full_wrap_plus_side");
    const StraightExportResult result = exporter.exportTube(project, tubeId, basePath, options);
    EXPECT_TRUE(result.success);

    QFile reportFile(basePath + QStringLiteral(".json"));
    EXPECT_TRUE(reportFile.open(QIODevice::ReadOnly));
    const QJsonDocument document = QJsonDocument::fromJson(reportFile.readAll());
    EXPECT_TRUE(document.isObject());
    QFile stepFile(basePath + QStringLiteral(".step"));
    EXPECT_TRUE(stepFile.open(QIODevice::ReadOnly));
    const QByteArray stepPayload = stepFile.readAll();
    EXPECT_TRUE(stepPayload.contains("EDGE_CURVE") || stepPayload.contains("B_SPLINE_CURVE"));
    const int cylindricalCount = stepPayload.count("CYLINDRICAL_SURFACE");
    const int advancedFaceCount = stepPayload.count("ADVANCED_FACE");
    const QJsonArray notches = document.object().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 2);
    if (document.object().value(QStringLiteral("finalShape")).toObject().value(QStringLiteral("xSpanMm")).toDouble() <= 250.0) {
        std::cerr << QJsonDocument(document.object()).toJson(QJsonDocument::Indented).constData() << std::endl;
    }
    EXPECT_EQ(document.object().value(QStringLiteral("previewGeometryMode")).toString(),
              QStringLiteral("camSafeTrimmedCylinder"));
    EXPECT_TRUE(!document.object().value(QStringLiteral("previewGeometryFallbackUsed")).toBool());
    EXPECT_TRUE(document.object().value(QStringLiteral("camSafeStep")).toBool());
    EXPECT_TRUE(document.object().value(QStringLiteral("camSafeFaceCount")).toInt() <= 3);
    EXPECT_TRUE(document.object().value(QStringLiteral("camSafeCylindricalSurfaceCount")).toInt() <= 3);
    EXPECT_EQ(document.object().value(QStringLiteral("camSafeWarnings")).toArray().size(), 0);
    EXPECT_TRUE(cylindricalCount <= 3);
    EXPECT_TRUE(advancedFaceCount <= 3);
    // Measured with optional annotation wires enabled: ~1.28 MB. CAM-safety is enforced by face/entity counts.
    EXPECT_TRUE(stepPayload.size() < 1500000);
    EXPECT_TRUE(document.object().value(QStringLiteral("finalShape")).toObject().value(QStringLiteral("xSpanMm")).toDouble() > 250.0);
    EXPECT_TRUE(document.object().value(QStringLiteral("finalShape")).toObject().value(QStringLiteral("faceCount")).toInt() <= 3);
    bool foundSideNotch = false;
    for (const QJsonValue& value : notches) {
        const QJsonObject notch = value.toObject();
        if (notch.value(QStringLiteral("reconstructionMode")).toString() == QStringLiteral("outerSurfaceLaserPath")) {
            foundSideNotch = true;
            EXPECT_TRUE(notch.value(QStringLiteral("booleanCutSucceeded")).toBool());
            const QJsonObject laserPath = notch.value(QStringLiteral("laserPath")).toObject();
            EXPECT_TRUE(laserPath.value(QStringLiteral("usesOuterSurfaceOnly")).toBool());
            EXPECT_TRUE(laserPath.value(QStringLiteral("ignoredInnerLoop")).toBool());
            EXPECT_TRUE(laserPath.value(QStringLiteral("isClosed")).toBool());
            EXPECT_TRUE(laserPath.value(QStringLiteral("sampledPointCount")).toInt() >= 384);
            EXPECT_TRUE(laserPath.value(QStringLiteral("maxSegmentLengthMm")).toDouble() < 2.0);
            EXPECT_TRUE(notch.value(QStringLiteral("shapeAfter")).toObject().value(QStringLiteral("xSpanMm")).toDouble() > 250.0);
        }
    }
    EXPECT_TRUE(foundSideNotch);

    return 0;
}

static int testMappedNotchSerializesOuterSurfaceLaserPathDiagnostics() {
    using namespace TubeCAD::Export;
    StraightTubeReport report;
    report.tubeId = 1;
    report.tubeName = QStringLiteral("LaserPathReport");
    report.outerDiameterMm = 38.1;
    report.wallThicknessMm = 2.0;
    report.developedLengthMm = 291.0;

    MappedNotchLoop notch;
    notch.id = QStringLiteral("TubeNotch_2_loop_2");
    notch.sourceFeature = QStringLiteral("TubeNotch_2");
    notch.reconstructionMode = QStringLiteral("outerSurfaceLaserPath");
    notch.cutToolCreated = true;
    notch.booleanCutSucceeded = true;
    notch.laserPath.sourcePointCount = 12;
    notch.laserPath.sampledPointCount = 96;
    notch.laserPath.usesOuterSurfaceOnly = true;
    notch.laserPath.ignoredInnerLoop = true;
    notch.laserPath.isClosed = true;
    notch.laserPath.maxSegmentLengthMm = 1.25;
    notch.laserPath.developedPoints.push_back({100.0, 1.0, 19.05});
    notch.laserPath.straightPoints.push_back(gp_Pnt(100.0, 10.0, 16.0));
    report.notches.push_back(notch);

    const QJsonArray notches = report.toJson().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 1);
    const QJsonObject laserPath = notches.first().toObject().value(QStringLiteral("laserPath")).toObject();
    EXPECT_TRUE(laserPath.value(QStringLiteral("usesOuterSurfaceOnly")).toBool());
    EXPECT_TRUE(laserPath.value(QStringLiteral("ignoredInnerLoop")).toBool());
    EXPECT_TRUE(laserPath.value(QStringLiteral("isClosed")).toBool());
    EXPECT_EQ(laserPath.value(QStringLiteral("sourcePointCount")).toInt(), 12);
    EXPECT_EQ(laserPath.value(QStringLiteral("sampledPointCount")).toInt(), 96);
    EXPECT_EQ(laserPath.value(QStringLiteral("developedPoints")).toArray().size(), 1);
    EXPECT_EQ(laserPath.value(QStringLiteral("straightPoints")).toArray().size(), 1);
    return 0;
}

static int testOuterSurfaceLaserPathBuilderSmoothsClosedSideNotchFromOuterLoopOnly() {
    using namespace TubeCAD::Export;
    MaterialNotchLoop outer;
    outer.id = QStringLiteral("TubeNotch_side_loop_2");
    outer.role = NotchLoopRole::Outer;
    constexpr double radius = 19.05;
    outer.materialPoints = {
        {174.69873044869507, 1.5707963267949017, radius},
        {166.7107091911327, 0.9923750058338073, radius},
        {175.47178332786353, 0.5307290688892047, radius},
        {189.19973975141784, 0.5328714646009468, radius},
        {202.2931637716617, 0.752572318550916, radius},
        {214.21114058188869, 1.1148360076239312, radius},
        {224.9896639758304, 1.565033692970116, radius},
        {233.07803806642997, 2.14477688342932, radius},
        {224.37898360999213, 2.6103768801416214, radius},
        {210.5785312120011, 2.608456494892215, radius},
        {197.47377099101726, 2.388056265379869, radius},
        {185.54490263442415, 2.0249112363448, radius}
    };

    OuterSurfaceLaserPathBuilder builder;
    OuterSurfaceLaserPathInput input;
    input.id = QStringLiteral("TubeNotch_side");
    input.outerLoop = outer;
    input.outerRadiusMm = radius;
    input.sampleCount = 96;
    input.closed = true;

    const OuterSurfaceLaserPathResult result = builder.build(input);
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.path.usesOuterSurfaceOnly);
    EXPECT_TRUE(result.path.isClosed);
    EXPECT_EQ(result.path.sourcePointCount, 12);
    EXPECT_EQ(result.path.sampledPointCount, 96);
    EXPECT_EQ(result.path.developedPoints.size(), size_t(96));
    EXPECT_EQ(result.path.straightPoints.size(), size_t(96));
    EXPECT_TRUE(result.path.maxSegmentLengthMm < 6.0);
    return 0;
}

static int testStraightReportSerializesPreviewGeometryDiagnostics() {
    using namespace TubeCAD::Export;
    StraightTubeReport report;
    report.tubeId = 1;
    report.tubeName = QStringLiteral("AnalyticPreviewReport");
    report.outerDiameterMm = 38.1;
    report.wallThicknessMm = 2.0;
    report.developedLengthMm = 291.0;
    report.previewGeometryMode = QStringLiteral("analyticTrimmedCylinder");
    report.previewGeometryFallbackUsed = false;
    report.previewGeometryWarnings << QStringLiteral("diagnostic warning");

    const QJsonObject json = report.toJson();
    EXPECT_EQ(json.value(QStringLiteral("previewGeometryMode")).toString(),
              QStringLiteral("analyticTrimmedCylinder"));
    EXPECT_TRUE(!json.value(QStringLiteral("previewGeometryFallbackUsed")).toBool());
    EXPECT_EQ(json.value(QStringLiteral("previewGeometryWarnings")).toArray().size(), 1);
    return 0;
}

static int testStraightReportSerializesCamSafePreviewDiagnostics() {
    using namespace TubeCAD::Export;
    StraightTubeReport report;
    report.tubeId = 7;
    report.tubeName = QStringLiteral("CamSafeReport");
    report.outerDiameterMm = 38.1;
    report.wallThicknessMm = 2.0;
    report.developedLengthMm = 291.0;
    report.previewGeometryMode = QStringLiteral("camSafeTrimmedCylinder");
    report.camSafeStep = true;
    report.camSafeFaceCount = 1;
    report.camSafeCylindricalSurfaceCount = 1;
    report.camSafeWarnings << QStringLiteral("cam diagnostic");

    const QJsonObject json = report.toJson();
    EXPECT_TRUE(json.value(QStringLiteral("camSafeStep")).toBool());
    EXPECT_EQ(json.value(QStringLiteral("camSafeFaceCount")).toInt(), 1);
    EXPECT_EQ(json.value(QStringLiteral("camSafeCylindricalSurfaceCount")).toInt(), 1);
    EXPECT_EQ(json.value(QStringLiteral("camSafeWarnings")).toArray().size(), 1);
    return 0;
}

static int testStraightReportSerializesOuterSurfaceCutDiagnostics() {
    using namespace TubeCAD::Export;

    StraightTubeReport report;
    report.tubeId = 42;
    report.tubeName = QStringLiteral("CutTopologyReport");
    report.outerDiameterMm = 38.1;
    report.wallThicknessMm = 2.0;
    report.developedLengthMm = 291.0;

    MappedNotchLoop notch;
    notch.id = QStringLiteral("AutoNotch_3_loop_1");
    notch.sourceFeature = QStringLiteral("AutoNotch_3");
    notch.reconstructionMode = QStringLiteral("outerSurfaceOpenBoundarySlot");
    notch.outerSurfaceCut.kind = OuterSurfaceCutKind::EndOpenSlot;
    notch.outerSurfaceCut.touchesEnd = true;
    notch.outerSurfaceCut.outerCandidatePointCount = 13;
    notch.outerSurfaceCut.droppedPointCount = 27;
    notch.outerSurfaceCut.sMinMm = 178.0;
    notch.outerSurfaceCut.sMaxMm = 291.0;
    notch.outerSurfaceCut.thetaSpanRad = 2.3;
    report.notches.push_back(notch);

    const QJsonObject json = report.toJson();
    const QJsonObject cut = json.value(QStringLiteral("notches"))
        .toArray().at(0).toObject()
        .value(QStringLiteral("outerSurfaceCut")).toObject();

    EXPECT_EQ(cut.value(QStringLiteral("kind")).toString(), QStringLiteral("endOpenSlot"));
    EXPECT_TRUE(cut.value(QStringLiteral("touchesEnd")).toBool());
    EXPECT_EQ(cut.value(QStringLiteral("outerCandidatePointCount")).toInt(), 13);
    EXPECT_EQ(cut.value(QStringLiteral("droppedPointCount")).toInt(), 27);
    return 0;
}

static int testOuterSurfaceCutClassifierRejectsMixedLoopAboveDropBudget() {
    using namespace TubeCAD::Export;

    MaterialNotchLoop mixed;
    mixed.id = QStringLiteral("AutoNotch_3_loop_1");
    mixed.sourceFeature = QStringLiteral("AutoNotch_3");
    mixed.materialPoints = {
        mp(291.0, -0.10, 17.05),
        mp(270.0,  0.10, 17.05),
        mp(250.0,  0.20, 17.05),
        mp(291.0,  2.90, 17.05),
        mp(291.0,  2.94, 18.00),
        mp(291.0, -0.10, 19.05),
        mp(270.0,  0.11, 19.05),
        mp(249.0,  0.20, 19.05),
        mp(228.0,  0.19, 19.05),
        mp(207.0,  0.07, 19.05),
        mp(187.0, -0.23, 19.05),
        mp(178.0, -1.08, 19.05),
        mp(193.0, -1.87, 19.05),
        mp(210.0, -2.49, 19.05),
        mp(229.0, -2.95, 19.05),
        mp(249.0,  3.06, 19.05),
        mp(270.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05)
    };

    OuterSurfaceCutClassifier classifier;
    const OuterSurfaceCutInput input{
        QStringLiteral("AutoNotch_3"),
        mixed,
        291.0,
        19.05,
        17.05
    };
    const OuterSurfaceCutResult result = classifier.classify(input);

    std::cerr << "mixed-loop diagnostic: kind="
              << outerSurfaceCutKindName(result.stats.kind).toStdString()
              << " rejected=" << result.stats.classificationRejected
              << " source=" << result.stats.sourcePointCount
              << " outer=" << result.stats.outerCandidatePointCount
              << " dropped=" << result.stats.droppedPointCount
              << " ratio=" << result.stats.droppedPointRatio
              << " budget=" << input.tolerances.maxDroppedPointRatio
              << " touches=" << result.stats.touchesStart << "," << result.stats.touchesEnd
              << " warnings=" << result.stats.warnings.join(" | ").toStdString() << std::endl;
    // Spec04 3.1(c): topology cannot be accepted after dropping this much input.
    EXPECT_EQ(result.stats.kind, OuterSurfaceCutKind::Unknown);
    EXPECT_TRUE(result.stats.classificationRejected);
    EXPECT_EQ(result.stats.sourcePointCount, 18);
    EXPECT_EQ(result.stats.outerCandidatePointCount, 13);
    EXPECT_EQ(result.stats.droppedPointCount, 5);
    EXPECT_NEAR(result.stats.droppedPointRatio, 5.0 / 18.0, 1e-12);
    EXPECT_TRUE(!result.stats.isClosed);
    EXPECT_TRUE(!result.stats.warnings.isEmpty());
    return 0;
}

static int testOuterSurfaceCutClassifierKeepsOdEndOpenSlot() {
    using namespace TubeCAD::Export;

    // An explicit OD boundary is a different input from the rejected mixed loop.
    MaterialNotchLoop outer;
    outer.id = QStringLiteral("AutoNotch_3_od_loop_1");
    outer.sourceFeature = QStringLiteral("AutoNotch_3");
    outer.materialPoints = {
        mp(291.0, -0.10, 19.05),
        mp(270.0,  0.11, 19.05),
        mp(249.0,  0.20, 19.05),
        mp(228.0,  0.19, 19.05),
        mp(207.0,  0.07, 19.05),
        mp(187.0, -0.23, 19.05),
        mp(178.0, -1.08, 19.05),
        mp(193.0, -1.87, 19.05),
        mp(210.0, -2.49, 19.05),
        mp(229.0, -2.95, 19.05),
        mp(249.0,  3.06, 19.05),
        mp(270.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05)
    };
    const OuterSurfaceCutResult result = OuterSurfaceCutClassifier().classify({
        QStringLiteral("AutoNotch_3"), outer, 291.0, 19.05, 17.05
    });

    EXPECT_EQ(result.stats.kind, OuterSurfaceCutKind::EndOpenSlot);
    EXPECT_TRUE(!result.stats.classificationRejected);
    EXPECT_TRUE(result.stats.touchesEnd);
    EXPECT_TRUE(!result.stats.touchesStart);
    EXPECT_TRUE(!result.stats.isClosed);
    EXPECT_EQ(result.stats.sourcePointCount, 13);
    EXPECT_EQ(result.stats.outerCandidatePointCount, 13);
    EXPECT_EQ(result.stats.droppedPointCount, 0);
    EXPECT_EQ(result.outerChain.materialPoints.size(), size_t(13));
    return 0;
}

static int testOuterSurfaceCutClassifierKeepsClosedSlotAsSideHole() {
    using namespace TubeCAD::Export;

    MaterialNotchLoop slot;
    slot.id = QStringLiteral("AutoNotch_slot_od_loop_1");
    slot.sourceFeature = QStringLiteral("AutoNotch_slot");
    slot.materialPoints = makeSyntheticRoundedSlotPath(19.05).developedPoints;

    OuterSurfaceCutClassifier classifier;
    const OuterSurfaceCutResult result = classifier.classify({
        QStringLiteral("AutoNotch_slot"),
        slot,
        291.0,
        19.05,
        17.05
    });

    EXPECT_EQ(result.stats.kind, OuterSurfaceCutKind::ClosedSideHole);
    EXPECT_TRUE(result.stats.isClosed);
    EXPECT_TRUE(!result.stats.touchesStart);
    EXPECT_TRUE(!result.stats.touchesEnd);
    EXPECT_EQ(result.stats.droppedPointCount, 0);
    EXPECT_TRUE(result.outerChain.materialPoints.size() >= 100);
    return 0;
}

static int testOuterSurfaceLaserPathBuilderSamplesOpenChainWithoutWrapJump() {
    using namespace TubeCAD::Export;

    MaterialNotchLoop chain;
    chain.id = QStringLiteral("OpenEndSlot");
    chain.role = NotchLoopRole::Outer;
    chain.materialPoints = {
        mp(291.0, -0.10, 19.05),
        mp(270.0,  0.10, 19.05),
        mp(230.0,  0.20, 19.05),
        mp(190.0, -0.30, 19.05),
        mp(178.0, -1.10, 19.05),
        mp(193.0, -1.90, 19.05),
        mp(230.0, -2.95, 19.05),
        mp(270.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05)
    };

    OuterSurfaceLaserPathInput input;
    input.id = QStringLiteral("OpenEndSlot");
    input.outerLoop = chain;
    input.outerRadiusMm = 19.05;
    input.developedLengthMm = 291.0;
    input.sampleCount = 128;
    input.closed = false;

    OuterSurfaceLaserPathBuilder builder;
    const OuterSurfaceLaserPathResult result = builder.build(input);

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(!result.path.isClosed);
    EXPECT_EQ(result.path.sampledPointCount, 128);
    EXPECT_TRUE(result.path.maxSegmentLengthMm < 5.0);
    EXPECT_NEAR(result.path.developedPoints.front().sMm, 291.0, 1.0);
    EXPECT_NEAR(result.path.developedPoints.back().sMm, 291.0, 1.0);
    EXPECT_TRUE(result.path.sMinMm >= 0.0);
    EXPECT_TRUE(result.path.sMaxMm <= 291.0);
    for (const MaterialPoint& point : result.path.developedPoints) {
        EXPECT_TRUE(point.sMm >= -1.0e-6);
        EXPECT_TRUE(point.sMm <= 291.0 + 1.0e-6);
    }
    return 0;
}

static int testOuterSurfaceLaserPathBuilderClampsOpenSamplesToDevelopedLength() {
    using namespace TubeCAD::Export;

    MaterialNotchLoop chain;
    chain.id = QStringLiteral("OpenEndSlotOvershoot");
    chain.role = NotchLoopRole::Outer;
    chain.materialPoints = {
        mp(291.0, -0.10, 19.05),
        mp(270.0,  0.10, 19.05),
        mp(230.0,  0.19, 19.05),
        mp(187.0, -0.23, 19.05),
        mp(178.0, -1.08, 19.05),
        mp(193.0, -1.87, 19.05),
        mp(230.0, -2.95, 19.05),
        mp(270.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05)
    };

    OuterSurfaceLaserPathInput input;
    input.id = QStringLiteral("OpenEndSlotOvershoot");
    input.outerLoop = chain;
    input.outerRadiusMm = 19.05;
    input.developedLengthMm = 291.0;
    input.sampleCount = 384;
    input.closed = false;

    OuterSurfaceLaserPathBuilder builder;
    const OuterSurfaceLaserPathResult result = builder.build(input);

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(!result.path.isClosed);
    EXPECT_TRUE(result.path.sMinMm >= 0.0);
    EXPECT_TRUE(result.path.sMaxMm <= 291.0);
    EXPECT_NEAR(result.path.developedPoints.front().sMm, 291.0, 1.0e-6);
    EXPECT_NEAR(result.path.developedPoints.back().sMm, 291.0, 1.0e-6);
    return 0;
}

static int checkExporterOpenSlotClassification(bool mixedInput) {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 301;
    tube.name = QStringLiteral("OpenSlotTube");
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;
    tube.state = TubeState::TRIMMED;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(291, 0, 0);
    tube.builderSegments.push_back(line);

    TubeNotchBoundaryLoop loop;
    loop.id = QStringLiteral("AutoNotch_3_loop_1");
    loop.sourceFeature = QStringLiteral("AutoNotch_3");
    auto add = [&](double s, double theta, double r) {
        loop.points.push_back(gp_Pnt(s, r * std::cos(theta), r * std::sin(theta)));
    };
    if (mixedInput) {
        add(291.0, -0.10, 17.05);
        add(270.0,  0.10, 17.05);
        add(291.0,  2.90, 17.05);
    }
    add(291.0, -0.10, 19.05);
    add(270.0,  0.11, 19.05);
    add(230.0,  0.19, 19.05);
    add(187.0, -0.23, 19.05);
    add(178.0, -1.08, 19.05);
    add(193.0, -1.87, 19.05);
    add(230.0, -2.95, 19.05);
    add(270.0,  2.94, 19.05);
    add(291.0,  2.94, 19.05);
    tube.explicitNotchLoops.push_back(loop);

    RollCageProject project;
    const int tubeId = project.addTube(tube);
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    StraightNotchedTubeExporter exporter;
    StraightExportOptions options;
    options.writeStep = true;
    options.writeReport = true;
    options.notchReconstructionMode = StraightNotchReconstructionMode::OuterSurfaceLaserPath;

    const QString basePath = dir.path() + QStringLiteral("/open_slot");
    const StraightExportResult result = exporter.exportTube(project, tubeId, basePath, options);
    if (!mixedInput) {
        EXPECT_TRUE(result.success);
    }

    QFile reportFile(basePath + QStringLiteral(".json"));
    EXPECT_TRUE(reportFile.open(QIODevice::ReadOnly));
    const QJsonDocument document = QJsonDocument::fromJson(reportFile.readAll());
    EXPECT_TRUE(document.isObject());
    const QJsonArray notches = document.object().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 1);
    const QJsonObject notch = notches.at(0).toObject();
    const QJsonObject cut = notch.value(QStringLiteral("outerSurfaceCut")).toObject();
    std::cerr << "open-slot export diagnostic: "
              << QJsonDocument(cut).toJson(QJsonDocument::Compact).toStdString()
              << " mode=" << notch.value(QStringLiteral("reconstructionMode")).toString().toStdString()
              << " warnings=" << result.warnings.join(" | ").toStdString() << std::endl;
    if (mixedInput) {
        // A diagnostic report is not acceptance of fallback geometry or export eligibility.
        EXPECT_EQ(cut.value(QStringLiteral("kind")).toString(), QStringLiteral("unknown"));
        EXPECT_EQ(cut.value(QStringLiteral("sourcePointCount")).toInt(), 12);
        EXPECT_EQ(cut.value(QStringLiteral("outerCandidatePointCount")).toInt(), 9);
        EXPECT_EQ(cut.value(QStringLiteral("droppedPointCount")).toInt(), 3);
        EXPECT_TRUE(result.warnings.join(QStringLiteral(" | "))
                        .contains(QStringLiteral("classification rejected")));
        EXPECT_TRUE(notch.value(QStringLiteral("reconstructionMode")).toString() !=
                    QStringLiteral("outerSurfaceOpenBoundarySlot"));
        return 0;
    }
    EXPECT_EQ(cut.value(QStringLiteral("kind")).toString(), QStringLiteral("endOpenSlot"));
    EXPECT_EQ(notch.value(QStringLiteral("reconstructionMode")).toString(),
              QStringLiteral("outerSurfaceOpenBoundarySlot"));
    EXPECT_TRUE(notch.value(QStringLiteral("laserPath")).toObject()
                    .value(QStringLiteral("maxSegmentLengthMm")).toDouble() < 5.0);
    EXPECT_EQ(document.object().value(QStringLiteral("previewGeometryMode")).toString(),
              QStringLiteral("camSafeTrimmedCylinder"));
    EXPECT_TRUE(!document.object().value(QStringLiteral("previewGeometryFallbackUsed")).toBool());
    EXPECT_TRUE(document.object().value(QStringLiteral("camSafeStep")).toBool());
    EXPECT_TRUE(document.object().value(QStringLiteral("camSafeFaceCount")).toInt() >= 1);
    EXPECT_EQ(document.object().value(QStringLiteral("camSafeFaceCount")).toInt(),
              document.object().value(QStringLiteral("camSafeCylindricalSurfaceCount")).toInt());
    EXPECT_EQ(document.object().value(QStringLiteral("camSafeWarnings")).toArray().size(), 0);
    return 0;
}

static int testExporterReportsRejectedMixedOpenSlot() {
    return checkExporterOpenSlotClassification(true);
}

static int testExporterRoutesOdOpenSlotToOuterSurfaceOpenBoundary() {
    return checkExporterOpenSlotClassification(false);
}

static int testExporterRoutesOdClosedSlotToCamSafeSideHole() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 302;
    tube.name = QStringLiteral("ClosedSlotTube");
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;
    tube.state = TubeState::TRIMMED;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(291, 0, 0);
    tube.builderSegments.push_back(line);

    TubeNotchBoundaryLoop loop;
    loop.id = QStringLiteral("AutoNotch_slot_od_loop_1");
    loop.sourceFeature = QStringLiteral("AutoNotch_slot");
    for (const MaterialPoint& p : makeSyntheticRoundedSlotPath(19.05).developedPoints) {
        loop.points.push_back(gp_Pnt(p.sMm, p.radiusMm * std::cos(p.thetaRad), p.radiusMm * std::sin(p.thetaRad)));
    }
    tube.explicitNotchLoops.push_back(loop);

    RollCageProject project;
    const int tubeId = project.addTube(tube);
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    StraightNotchedTubeExporter exporter;
    StraightExportOptions options;
    options.writeStep = true;
    options.writeReport = true;
    options.notchReconstructionMode = StraightNotchReconstructionMode::OuterSurfaceLaserPath;

    const QString basePath = dir.path() + QStringLiteral("/closed_slot");
    const StraightExportResult result = exporter.exportTube(project, tubeId, basePath, options);
    EXPECT_TRUE(result.success);

    QFile reportFile(basePath + QStringLiteral(".json"));
    EXPECT_TRUE(reportFile.open(QIODevice::ReadOnly));
    const QJsonDocument document = QJsonDocument::fromJson(reportFile.readAll());
    EXPECT_TRUE(document.isObject());
    const QJsonArray notches = document.object().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 1);
    const QJsonObject notch = notches.at(0).toObject();
    const QJsonObject cut = notch.value(QStringLiteral("outerSurfaceCut")).toObject();
    EXPECT_EQ(cut.value(QStringLiteral("kind")).toString(), QStringLiteral("closedSideHole"));
    EXPECT_EQ(notch.value(QStringLiteral("reconstructionMode")).toString(),
              QStringLiteral("outerSurfaceLaserPath"));
    EXPECT_TRUE(notch.value(QStringLiteral("laserPath")).toObject()
                    .value(QStringLiteral("isClosed")).toBool());
    EXPECT_EQ(document.object().value(QStringLiteral("previewGeometryMode")).toString(),
              QStringLiteral("camSafeTrimmedCylinder"));
    EXPECT_TRUE(document.object().value(QStringLiteral("camSafeStep")).toBool());
    EXPECT_EQ(document.object().value(QStringLiteral("camSafeFaceCount")).toInt(), 1);
    EXPECT_EQ(document.object().value(QStringLiteral("camSafeCylindricalSurfaceCount")).toInt(), 1);
    EXPECT_EQ(document.object().value(QStringLiteral("camSafeWarnings")).toArray().size(), 0);
    return 0;
}

static TubeCutExtrudeIntent makeSyntheticSlotCutIntent(const QString& sourceFeature) {
    TubeCutExtrudeIntent intent;
    intent.notchId = sourceFeature;
    intent.sourceFeature = sourceFeature;
    intent.sourceSolidWorksFeature = QStringLiteral("Cut-Extrude-slot");
    intent.depthMm = 80.0;
    intent.direction = gp_Dir(0, 0, 1);

    TubeCutterContour contour;
    contour.id = sourceFeature + QStringLiteral("_contour_1");
    contour.sourceSketch = QStringLiteral("Sketch-slot");
    contour.closed = true;

    TubeCutterSegment leftArc;
    leftArc.type = QStringLiteral("arc");
    leftArc.p1 = gp_Pnt(128.0, 8.0, 0.0);
    leftArc.p2 = gp_Pnt(120.0, 0.0, 0.0);
    leftArc.p3 = gp_Pnt(128.0, -8.0, 0.0);
    leftArc.center = gp_Pnt(128.0, 0.0, 0.0);
    leftArc.normal = gp_Dir(0, 0, 1);
    leftArc.radiusMm = 8.0;
    contour.segments.push_back(leftArc);

    TubeCutterSegment rightArc;
    rightArc.type = QStringLiteral("arc");
    rightArc.p1 = gp_Pnt(172.0, -8.0, 0.0);
    rightArc.p2 = gp_Pnt(180.0, 0.0, 0.0);
    rightArc.p3 = gp_Pnt(172.0, 8.0, 0.0);
    rightArc.center = gp_Pnt(172.0, 0.0, 0.0);
    rightArc.normal = gp_Dir(0, 0, 1);
    rightArc.radiusMm = 8.0;
    contour.segments.push_back(rightArc);

    TubeCutterSegment topLine;
    topLine.type = QStringLiteral("line");
    topLine.p1 = gp_Pnt(128.0, 8.0, 0.0);
    topLine.p2 = gp_Pnt(172.0, 8.0, 0.0);
    contour.segments.push_back(topLine);

    TubeCutterSegment bottomLine;
    bottomLine.type = QStringLiteral("line");
    bottomLine.p1 = gp_Pnt(128.0, -8.0, 0.0);
    bottomLine.p2 = gp_Pnt(172.0, -8.0, 0.0);
    contour.segments.push_back(bottomLine);

    intent.contours.push_back(contour);
    return intent;
}

static TubeCutExtrudeIntent makeSyntheticBlindHexCutIntent(const QString& sourceFeature) {
    TubeCutExtrudeIntent intent;
    intent.notchId = sourceFeature;
    intent.sourceFeature = sourceFeature;
    intent.sourceSolidWorksFeature = QStringLiteral("Cut-Extrude-hex");
    intent.endCondition = QStringLiteral("0");
    intent.depthMm = 10.0;
    intent.direction = gp_Dir(0, 0, 1);

    const double cx = 150.0;
    const double cy = -16.0;
    const std::vector<gp_Pnt> vertices{
        gp_Pnt(cx + 10.0, cy, 0.0),
        gp_Pnt(cx + 5.0, cy + 7.5, 0.0),
        gp_Pnt(cx - 5.0, cy + 7.5, 0.0),
        gp_Pnt(cx - 10.0, cy, 0.0),
        gp_Pnt(cx - 5.0, cy - 7.5, 0.0),
        gp_Pnt(cx + 5.0, cy - 7.5, 0.0)
    };

    TubeCutterContour contour;
    contour.id = sourceFeature + QStringLiteral("_contour_1");
    contour.sourceSketch = QStringLiteral("Sketch-hex");
    contour.closed = true;
    for (size_t i = 0; i < vertices.size(); ++i) {
        TubeCutterSegment segment;
        segment.type = QStringLiteral("line");
        segment.p1 = vertices[i];
        segment.p2 = vertices[(i + 1) % vertices.size()];
        contour.segments.push_back(segment);
    }
    intent.contours.push_back(contour);
    return intent;
}

static int testCutterContourSectionBuildsRoundedSlotOdPath() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 401;
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.state = TubeState::TRIMMED;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(291, 0, 0);
    tube.builderSegments.push_back(line);

    DevelopedCenterline centerline;
    EXPECT_TRUE(centerline.buildFromTube(tube));

    CutterContourSectionInput input;
    input.sourceFeature = QStringLiteral("AutoNotch_slot");
    input.intent = makeSyntheticSlotCutIntent(input.sourceFeature);
    input.centerline = centerline;
    input.outerRadiusMm = 19.05;
    input.developedLengthMm = 291.0;
    input.sampleCount = 384;

    CutterContourSectionBuilder builder;
    const CutterContourSectionResult result = builder.build(input);
    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.outerLoop.materialPoints.size() > 20);
    EXPECT_NEAR(result.outerLoop.radiusAverageMm, 19.05, 0.25);
    EXPECT_TRUE(result.outerLoop.sMaxMm > result.outerLoop.sMinMm);
    EXPECT_TRUE(result.outerLoop.thetaSpanRad > 0.2);
    return 0;
}

static int testCutterContourSectionBuildsBlindHexCutVolumeOdFootprint() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 403;
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.state = TubeState::TRIMMED;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(291, 0, 0);
    tube.builderSegments.push_back(line);

    DevelopedCenterline centerline;
    EXPECT_TRUE(centerline.buildFromTube(tube));

    CutterContourSectionInput input;
    input.sourceFeature = QStringLiteral("AutoNotch_hex");
    input.intent = makeSyntheticBlindHexCutIntent(input.sourceFeature);
    input.centerline = centerline;
    input.outerRadiusMm = 19.05;
    input.developedLengthMm = 291.0;
    input.sampleCount = 384;

    CutterContourSectionBuilder builder;
    const CutterContourSectionResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.success);
    EXPECT_TRUE(result.mappedPointCount > 60);
    EXPECT_TRUE(result.outerLoop.materialPoints.size() >= 6);
    EXPECT_TRUE(result.outerLoop.sMaxMm - result.outerLoop.sMinMm > 18.0);
    EXPECT_TRUE(result.outerLoop.thetaSpanRad > 0.35);
    return 0;
}

static int testExporterPrefersCutExtrudeSectionOverBadOdLoop() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 402;
    tube.name = QStringLiteral("CutExtrudeSlotTube");
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;
    tube.state = TubeState::TRIMMED;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(291, 0, 0);
    tube.builderSegments.push_back(line);

    TubeNotchBoundaryLoop badLoop;
    badLoop.id = QStringLiteral("AutoNotch_slot_body_od_loop_1");
    badLoop.sourceFeature = QStringLiteral("AutoNotch_slot");
    for (int i = 0; i < 12; ++i) {
        badLoop.points.push_back(gp_Pnt(150.0 + i, 80.0, 80.0));
    }
    tube.explicitNotchLoops.push_back(badLoop);
    tube.explicitCutExtrudes.push_back(makeSyntheticSlotCutIntent(QStringLiteral("AutoNotch_slot")));

    RollCageProject project;
    const int tubeId = project.addTube(tube);
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    StraightNotchedTubeExporter exporter;
    StraightExportOptions options;
    options.writeStep = true;
    options.writeReport = true;
    options.notchReconstructionMode = StraightNotchReconstructionMode::OuterSurfaceLaserPath;

    const QString basePath = dir.path() + QStringLiteral("/cut_extrude_slot");
    const StraightExportResult result = exporter.exportTube(project, tubeId, basePath, options);
    EXPECT_TRUE(result.success);

    QFile reportFile(basePath + QStringLiteral(".json"));
    EXPECT_TRUE(reportFile.open(QIODevice::ReadOnly));
    const QJsonDocument document = QJsonDocument::fromJson(reportFile.readAll());
    EXPECT_TRUE(document.isObject());
    const QJsonArray notches = document.object().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 1);
    const QJsonObject notch = notches.at(0).toObject();
    EXPECT_EQ(notch.value(QStringLiteral("reconstructionMode")).toString(),
              QStringLiteral("cutExtrudeOdSection"));
    EXPECT_EQ(document.object().value(QStringLiteral("previewGeometryMode")).toString(),
              QStringLiteral("camSafeTrimmedCylinder"));
    EXPECT_TRUE(document.object().value(QStringLiteral("camSafeStep")).toBool());
    EXPECT_EQ(document.object().value(QStringLiteral("camSafeFaceCount")).toInt(), 1);
    EXPECT_EQ(document.object().value(QStringLiteral("camSafeCylindricalSurfaceCount")).toInt(), 1);
    return 0;
}

static TubeCutExtrudeIntent makeSparseSketchFallbackCutIntent(const QString& sourceFeature) {
    TubeCutExtrudeIntent intent;
    intent.notchId = sourceFeature;
    intent.sourceFeature = sourceFeature;
    intent.sourceSolidWorksFeature = QStringLiteral("Cut-Extrude-sparse-spline");
    intent.endCondition = QStringLiteral("0");
    intent.depthMm = 10.0;
    intent.direction = gp_Dir(0, 0, 1);
    intent.warning = QStringLiteral(
        "ExtrudeFeatureData2 contours unavailable; used source sketch fallback with 3 exported segments and 0 skipped construction segments; sketchToModelTransform=notApplied_pointsAlreadyModelSpace.");

    TubeCutterContour contour;
    contour.id = sourceFeature + QStringLiteral("_sketch_fallback_contour_1");
    contour.sourceSketch = QStringLiteral("Sketch-sparse-spline");
    contour.closed = true;

    const std::vector<gp_Pnt> vertices{
        gp_Pnt(120.0, 12.0, 0.0),
        gp_Pnt(104.0, -6.0, 0.0),
        gp_Pnt(136.0, -7.0, 0.0)
    };
    for (size_t i = 0; i < vertices.size(); ++i) {
        TubeCutterSegment segment;
        segment.type = QStringLiteral("line");
        segment.p1 = vertices[i];
        segment.p2 = vertices[(i + 1) % vertices.size()];
        contour.segments.push_back(segment);
    }

    intent.contours.push_back(contour);
    return intent;
}

static TubeCutExtrudeIntent makeSparseSplineSketchFallbackCutExtrude(const QString& notchId,
                                                                     const QString& solidWorksFeature,
                                                                     int segmentCount) {
    TubeCutExtrudeIntent intent;
    intent.notchId = notchId;
    intent.sourceFeature = notchId;
    intent.sourceSolidWorksFeature = solidWorksFeature;
    intent.endCondition = QStringLiteral("blind");
    intent.depthMm = 18.0;
    intent.direction = gp_Dir(0, 0, 1);
    intent.warning = QStringLiteral(
        "ExtrudeFeatureData2 contours unavailable; used source sketch fallback with %1 exported segments and 0 skipped construction segments; sketchToModelTransform=notApplied_pointsAlreadyModelSpace.")
        .arg(segmentCount);

    TubeCutterContour contour;
    contour.id = notchId + QStringLiteral("_sketch_fallback_contour_1");
    contour.sourceSketch = QStringLiteral("Sketch22");
    contour.closed = true;

    const double centerS = 300.0;
    const double radiusS = 16.0;
    const double radiusY = 14.0;
    const int safeSegmentCount = std::max(3, segmentCount);
    for (int i = 0; i < safeSegmentCount; ++i) {
        const double a0 = 2.0 * M_PI * static_cast<double>(i) / static_cast<double>(safeSegmentCount);
        const double a1 = 2.0 * M_PI * static_cast<double>((i + 1) % safeSegmentCount) /
            static_cast<double>(safeSegmentCount);
        TubeCutterSegment segment;
        segment.type = QStringLiteral("line");
        segment.p1 = gp_Pnt(centerS + radiusS * std::cos(a0), radiusY * std::sin(a0), 0.0);
        segment.p2 = gp_Pnt(centerS + radiusS * std::cos(a1), radiusY * std::sin(a1), 0.0);
        contour.segments.push_back(segment);
    }

    intent.contours.push_back(contour);
    return intent;
}

static TubeNotchBoundaryLoop makeDenseClosedSideLoop(const QString& loopId,
                                                     const QString& sourceFeature,
                                                     const TubeCAD::Export::DevelopedCenterline& centerline,
                                                     int pointCount,
                                                     double sCenterMm,
                                                     double sSpanMm,
                                                     double thetaSpanRad,
                                                     double outerRadiusMm) {
    TubeNotchBoundaryLoop loop;
    loop.id = loopId;
    loop.sourceFeature = sourceFeature;
    loop.extraction = QStringLiteral("legacyFallback:featureFaceLoop");
    for (int i = 0; i < pointCount; ++i) {
        const double angle = 2.0 * M_PI * static_cast<double>(i) / static_cast<double>(pointCount);
        const double s = sCenterMm + 0.5 * sSpanMm * std::cos(angle);
        const double theta = 0.9 + 0.5 * thetaSpanRad * std::sin(angle);
        loop.points.push_back(bentSurfacePoint(centerline, mp(s, theta, outerRadiusMm)));
    }
    loop.points.push_back(loop.points.front());
    return loop;
}

static int testOdFootprintResolverRejectsSparseSketchFallbackWhenDenseGeometryLoopMaps() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 407;
    tube.name = QStringLiteral("AutoNotch7SparseFallbackTube");
    tube.outerDiameter = 50.0;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;
    tube.state = TubeState::TRIMMED;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(650, 0, 0);
    tube.builderSegments.push_back(line);

    DevelopedCenterline centerline;
    EXPECT_TRUE(centerline.buildFromTube(tube));

    tube.explicitCutExtrudes.push_back(makeSparseSplineSketchFallbackCutExtrude(
        QStringLiteral("AutoNotch_7"),
        QStringLiteral("Cut-Extrude8"),
        5));
    tube.explicitNotchLoops.push_back(makeDenseClosedSideLoop(
        QStringLiteral("AutoNotch_7_loop_1__legacy"),
        QStringLiteral("AutoNotch_7"),
        centerline,
        128,
        300.0,
        30.0,
        0.72,
        25.0));

    RollCageProject project;
    const int tubeId = project.addTube(tube);
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    StraightNotchedTubeExporter exporter;
    StraightExportOptions options;
    options.writeStep = true;
    options.writeReport = true;
    options.extractNotches = true;
    options.notchReconstructionMode = StraightNotchReconstructionMode::OuterSurfaceLaserPath;
    options.previewGeometryMode = StraightPreviewGeometryMode::AnalyticTrimmedCylinder;

    const QString basePath = dir.path() + QStringLiteral("/autonotch7_sparse_fallback");
    const StraightExportResult result = exporter.exportTube(project, tubeId, basePath, options);
    EXPECT_TRUE(result.success);

    QFile reportFile(basePath + QStringLiteral(".json"));
    EXPECT_TRUE(reportFile.open(QIODevice::ReadOnly));
    const QJsonDocument document = QJsonDocument::fromJson(reportFile.readAll());
    EXPECT_TRUE(document.isObject());
    const QJsonArray notches = document.object().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 1);
    const QJsonObject autoNotch7 = notches.at(0).toObject();
    EXPECT_EQ(autoNotch7.value(QStringLiteral("sourceFeature")).toString(),
              QStringLiteral("AutoNotch_7"));
    EXPECT_TRUE(autoNotch7.value(QStringLiteral("reconstructionMode")).toString() !=
                QStringLiteral("cutExtrudeOdSection"));
    EXPECT_TRUE(autoNotch7.value(QStringLiteral("mappedPointCount")).toInt() >= 100);
    EXPECT_EQ(autoNotch7.value(QStringLiteral("mappingFailureCount")).toInt(), 0);
    return 0;
}

static int testExporterPrefersSolidWorksGeometryLoopOverSparseSketchFallback() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 405;
    tube.name = QStringLiteral("SparseSketchFallbackTube");
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;
    tube.isBuilt = true;
    tube.isTrimmed = true;
    tube.state = TubeState::TRIMMED;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(291, 0, 0);
    tube.builderSegments.push_back(line);

    DevelopedCenterline centerline;
    EXPECT_TRUE(centerline.buildFromTube(tube));

    TubeNotchBoundaryLoop smoothLoop;
    smoothLoop.id = QStringLiteral("AutoNotch_sparse_loop_1__legacy");
    smoothLoop.sourceFeature = QStringLiteral("AutoNotch_sparse");
    smoothLoop.extraction = QStringLiteral("legacyFallback:featureFaceLoop");
    for (int i = 0; i < 128; ++i) {
        const double angle = 2.0 * M_PI * static_cast<double>(i) / 128.0;
        const double s = 120.0 + 18.0 * std::cos(angle);
        const double theta = 0.7 + 0.45 * std::sin(angle);
        smoothLoop.points.push_back(bentSurfacePoint(centerline, mp(s, theta, 19.05)));
    }
    smoothLoop.points.push_back(smoothLoop.points.front());
    tube.explicitNotchLoops.push_back(smoothLoop);
    tube.explicitCutExtrudes.push_back(makeSparseSketchFallbackCutIntent(QStringLiteral("AutoNotch_sparse")));

    RollCageProject project;
    const int tubeId = project.addTube(tube);
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    StraightNotchedTubeExporter exporter;
    StraightExportOptions options;
    options.writeStep = true;
    options.writeReport = true;
    options.notchReconstructionMode = StraightNotchReconstructionMode::OuterSurfaceLaserPath;

    const QString basePath = dir.path() + QStringLiteral("/sparse_sketch_fallback");
    const StraightExportResult result = exporter.exportTube(project, tubeId, basePath, options);
    EXPECT_TRUE(result.success);

    QFile reportFile(basePath + QStringLiteral(".json"));
    EXPECT_TRUE(reportFile.open(QIODevice::ReadOnly));
    const QJsonDocument document = QJsonDocument::fromJson(reportFile.readAll());
    EXPECT_TRUE(document.isObject());
    const QJsonArray notches = document.object().value(QStringLiteral("notches")).toArray();
    EXPECT_EQ(notches.size(), 1);
    const QJsonObject notch = notches.at(0).toObject();
    EXPECT_EQ(notch.value(QStringLiteral("id")).toString(),
              QStringLiteral("AutoNotch_sparse_loop_1__legacy"));
    EXPECT_EQ(notch.value(QStringLiteral("reconstructionMode")).toString(),
              QStringLiteral("outerSurfaceLaserPath"));
    EXPECT_TRUE(notch.value(QStringLiteral("mappedPointCount")).toInt() >= 100);
    EXPECT_TRUE(notch.value(QStringLiteral("mappingFailureCount")).toInt() == 0);
    EXPECT_EQ(document.object().value(QStringLiteral("previewGeometryMode")).toString(),
              QStringLiteral("camSafeTrimmedCylinder"));
    EXPECT_TRUE(document.object().value(QStringLiteral("camSafeStep")).toBool());
    return 0;
}

static int testLegacyEndBoundaryHintAllowsLargeOpenSlotLoop() {
    using namespace TubeCAD::Export;

    TubeMember tube;
    tube.id = 404;
    tube.outerDiameter = 38.1;
    tube.wallThickness = 2.0;
    tube.state = TubeState::TRIMMED;

    CenterlineSegment line;
    line.type = CenterlineSegmentType::Line;
    line.p1 = gp_Pnt(0, 0, 0);
    line.p2 = gp_Pnt(291, 0, 0);
    tube.builderSegments.push_back(line);

    DevelopedCenterline centerline;
    EXPECT_TRUE(centerline.buildFromTube(tube));

    NotchLoop legacyEndLoop;
    legacyEndLoop.id = QStringLiteral("AutoNotch_open_loop_1__legacy");
    const std::vector<MaterialPoint> legacyPath = {
        mp(291.0, -0.10, 19.05),
        mp(270.0,  0.10, 19.05),
        mp(230.0,  0.19, 19.05),
        mp(187.0, -0.23, 19.05),
        mp(178.0, -1.08, 19.05),
        mp(193.0, -1.87, 19.05),
        mp(230.0, -2.95, 19.05),
        mp(270.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05)
    };
    for (const MaterialPoint& p : legacyPath) {
        legacyEndLoop.bentPoints.push_back(bentSurfacePoint(centerline, p));
    }

    NotchLoop bodyOdLoop = legacyEndLoop;
    bodyOdLoop.id = QStringLiteral("AutoNotch_open_body_od_loop_1");

    EXPECT_TRUE(isEndTouchingLegacyBoundaryHint(legacyEndLoop, centerline));
    EXPECT_TRUE(!isEndTouchingLegacyBoundaryHint(bodyOdLoop, centerline));
    return 0;
}

static int countFaces(const TopoDS_Shape& shape) {
    int count = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        ++count;
    }
    return count;
}

static int countWires(const TopoDS_Shape& shape) {
    int count = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_WIRE); explorer.More(); explorer.Next()) {
        ++count;
    }
    return count;
}

static double shapeXMin(const TopoDS_Shape& shape) {
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    double xMin = 0.0;
    double yMin = 0.0;
    double zMin = 0.0;
    double xMax = 0.0;
    double yMax = 0.0;
    double zMax = 0.0;
    box.Get(xMin, yMin, zMin, xMax, yMax, zMax);
    return xMin;
}

static double shapeXMax(const TopoDS_Shape& shape) {
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    double xMin = 0.0;
    double yMin = 0.0;
    double zMin = 0.0;
    double xMax = 0.0;
    double yMax = 0.0;
    double zMax = 0.0;
    box.Get(xMin, yMin, zMin, xMax, yMax, zMax);
    return xMax;
}

static int testAnalyticCylinderPreviewBuildsSingleSmoothTubeFace() {
    using namespace TubeCAD::Export;
    OuterSurfaceAnalyticCylinderPreviewInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;

    OuterSurfaceAnalyticCylinderPreviewBuilder builder;
    const OuterSurfaceAnalyticCylinderPreviewResult result = builder.build(input);

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.usedAnalyticCylinder);
    EXPECT_TRUE(!result.usedFallback);
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) <= 2);
    return 0;
}

static int testCamSafeCylinderBuilderBuildsSingleFaceFullTube() {
    using namespace TubeCAD::Export;
    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);

    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) <= 1);
    EXPECT_EQ(result.faceCount, 1);
    EXPECT_EQ(result.cylindricalSurfaceCount, 1);
    return 0;
}

static int testCamSafeCylinderBuilderKeepsNotchContinuousAcrossZeroTheta() {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.usesOuterSurfaceOnly = true;
    path.ignoredInnerLoop = true;
    path.isClosed = true;
    path.developedPoints = {
        {120.0, 6.20, 19.05},
        {130.0, 6.25, 19.05},
        {140.0, 0.02, 19.05},
        {130.0, 0.08, 19.05}
    };

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.sideNotches.push_back(path);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    EXPECT_TRUE(!result.warnings.contains(QStringLiteral("CAM-safe side notch crosses cylinder seam.")));
    return 0;
}

static int testAnalyticPreviewKeepsSideNotchUvContinuousAcrossZeroTheta() {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.usesOuterSurfaceOnly = true;
    path.isClosed = true;
    path.developedPoints = {
        {120.0, 6.20, 19.05},
        {130.0, 6.25, 19.05},
        {140.0, 0.02, 19.05},
        {130.0, 0.08, 19.05}
    };

    OuterSurfaceAnalyticCylinderPreviewInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.sideNotches.push_back(path);

    OuterSurfaceAnalyticCylinderPreviewBuilder builder;
    const OuterSurfaceAnalyticCylinderPreviewResult result = builder.build(input);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.usedAnalyticCylinder || result.usedFallback);
    EXPECT_TRUE(!result.warnings.contains(QStringLiteral("side notch theta span crosses analytic seam")));
    return 0;
}

static TubeCAD::Export::OuterSurfaceLaserPathStats makeSyntheticFullWrapCope(double baseS, double amplitude, double radius) {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.usesOuterSurfaceOnly = true;
    path.ignoredInnerLoop = true;
    path.isClosed = true;
    path.sampledPointCount = 96;
    for (int i = 0; i < 96; ++i) {
        const double theta = 2.0 * M_PI * static_cast<double>(i) / 96.0;
        const double s = baseS + amplitude * std::sin(theta);
        path.developedPoints.push_back({s, theta, radius});
        path.straightPoints.push_back(gp_Pnt(s, radius * std::cos(theta), radius * std::sin(theta)));
    }
    return path;
}

static int testCamSafeCylinderBuilderBuildsSingleFaceStartCope() {
    using namespace TubeCAD::Export;
    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) <= 1);
    EXPECT_TRUE(shapeXMin(result.shape) > 3.0);
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    return 0;
}

static int testAnalyticCylinderPreviewBuildsEndCopeTrimWithoutFacetedGrid() {
    using namespace TubeCAD::Export;
    OuterSurfaceAnalyticCylinderPreviewInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);

    OuterSurfaceAnalyticCylinderPreviewBuilder builder;
    const OuterSurfaceAnalyticCylinderPreviewResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.usedAnalyticCylinder);
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) <= 60);
    EXPECT_TRUE(shapeXMin(result.shape) > 3.0);
    return 0;
}

static TubeCAD::Export::OuterSurfaceLaserPathStats makeSyntheticSideNotchPath(double radius) {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.usesOuterSurfaceOnly = true;
    path.ignoredInnerLoop = true;
    path.isClosed = true;
    path.sampledPointCount = 96;
    for (int i = 0; i < 96; ++i) {
        const double a = 2.0 * M_PI * static_cast<double>(i) / 96.0;
        const double s = 190.0 + 28.0 * std::cos(a);
        const double theta = 1.55 + 0.75 * std::sin(a);
        path.developedPoints.push_back({s, theta, radius});
        path.straightPoints.push_back(gp_Pnt(s, radius * std::cos(theta), radius * std::sin(theta)));
    }
    return path;
}

static TubeCAD::Export::OuterSurfaceLaserPathStats makeOffsetSyntheticSideNotchPath(
    const QString& id,
    double radius,
    double sOffset,
    double thetaOffset) {
    TubeCAD::Export::OuterSurfaceLaserPathStats path = makeSyntheticSideNotchPath(radius);
    path.id = id;
    for (TubeCAD::Export::MaterialPoint& point : path.developedPoints) {
        point.sMm += sOffset;
        point.thetaRad += thetaOffset;
    }
    path.straightPoints.clear();
    for (const TubeCAD::Export::MaterialPoint& point : path.developedPoints) {
        path.straightPoints.push_back(gp_Pnt(point.sMm,
                                             radius * std::cos(point.thetaRad),
                                             radius * std::sin(point.thetaRad)));
    }
    return path;
}

static TubeCAD::Export::OuterSurfaceLaserPathStats makeInvalidThreePointSideNotchPath(
    const QString& id,
    double radius) {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.id = id;
    path.usesOuterSurfaceOnly = true;
    path.ignoredInnerLoop = true;
    path.isClosed = true;
    path.developedPoints = {
        mp(138.0, 3.0, radius),
        mp(152.0, 3.25, radius),
        mp(145.0, 3.55, radius)
    };
    path.sampledPointCount = static_cast<int>(path.developedPoints.size());
    for (const MaterialPoint& point : path.developedPoints) {
        path.straightPoints.push_back(gp_Pnt(point.sMm,
                                             radius * std::cos(point.thetaRad),
                                             radius * std::sin(point.thetaRad)));
    }
    return path;
}

static bool hasAcceptedHole(const std::vector<TubeCAD::Export::OuterSurfaceCamSafeHoleDiagnostic>& diagnostics,
                            const QString& id) {
    for (const TubeCAD::Export::OuterSurfaceCamSafeHoleDiagnostic& diagnostic : diagnostics) {
        if (diagnostic.id == id) {
            return diagnostic.accepted;
        }
    }
    return false;
}

static TubeCAD::Export::OuterSurfaceLaserPathStats makeSyntheticHexSideNotchPath(double radius) {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.id = QStringLiteral("AutoNotch_hex");
    path.usesOuterSurfaceOnly = true;
    path.ignoredInnerLoop = true;
    path.isClosed = true;
    path.developedPoints = {
        mp(67.2572310470379, 2.548709589540507, radius),
        mp(67.28864063213048, 2.5947739709814606, radius),
        mp(67.32005021722304, 2.6446261860432676, radius),
        mp(67.3514598023156, 2.699556969079267, radius),
        mp(67.38286938740818, 2.7617757831526593, radius),
        mp(67.41427897250074, 2.835712842447796, radius),
        mp(67.4456885575933, 2.93352651428586, radius),
        mp(48.52437708765396, 3.0358642355014234, radius),
        mp(48.49296750256134, 2.894248700606011, radius),
        mp(48.46155791746873, 2.8075245665096795, radius),
        mp(48.43014833237613, 2.7385361824081413, radius),
        mp(48.39873874728352, 2.6792647708579524, radius),
        mp(48.367329162190906, 2.6263369998293933, radius),
        mp(48.3359195770983, 2.5779544418757285, radius)
    };
    path.sampledPointCount = static_cast<int>(path.developedPoints.size());
    for (const MaterialPoint& point : path.developedPoints) {
        path.straightPoints.push_back(gp_Pnt(point.sMm,
                                             radius * std::cos(point.thetaRad),
                                             radius * std::sin(point.thetaRad)));
    }
    return path;
}

static TubeCAD::Export::OuterSurfaceLaserPathStats makeRealSeamEndOpenSlotPath(double radius) {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.id = QStringLiteral("AutoNotch_3_loop_1__legacy");
    path.isClosed = false;
    path.usesOuterSurfaceOnly = true;
    path.ignoredInnerLoop = true;
    path.developedPoints = {
        mp(291.109568377197, -3.345929434696, radius),
        mp(291.109568377196, -3.347337069368, radius),
        mp(275.903062533027, -6.289571434882, radius),
        mp(236.043152307247, -6.078858715148, radius),
        mp(196.228742966540, -6.324229438944, radius),
        mp(182.706134311921, -7.691204923779, radius),
        mp(215.620804628041, -8.921348846374, radius),
        mp(252.930769946674, -9.533697980529, radius),
        mp(291.109568377197, -9.625971962160, radius)
    };
    path.sampledPointCount = static_cast<int>(path.developedPoints.size());
    return path;
}

static TubeCAD::Export::OuterSurfaceLaserPathStats makeRealSlotSideNotchPath(double radius) {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats path;
    path.id = QStringLiteral("AutoNotch_4");
    path.isClosed = true;
    path.usesOuterSurfaceOnly = true;
    path.ignoredInnerLoop = true;
    path.developedPoints = {
        mp(55.418953881955, 0.915695246779, radius),
        mp(68.548714226356, 1.163611929964, radius),
        mp(81.726792303049, 1.392611052390, radius),
        mp(86.243863659632, 2.065529176745, radius),
        mp(73.870939283900, 2.370976274421, radius),
        mp(60.741178939499, 2.099329875963, radius),
        mp(47.563100862806, 1.860309739086, radius),
        mp(43.046029506223, 1.195494231191, radius),
        mp(55.147594579799, 0.909990731131, radius)
    };
    path.sampledPointCount = static_cast<int>(path.developedPoints.size());
    return path;
}

static int testAnalyticCylinderPreviewAddsSideNotchHoleWithoutFacetedGrid() {
    using namespace TubeCAD::Export;
    OuterSurfaceAnalyticCylinderPreviewInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);
    input.sideNotches.push_back(makeSyntheticSideNotchPath(19.05));

    OuterSurfaceAnalyticCylinderPreviewBuilder builder;
    const OuterSurfaceAnalyticCylinderPreviewResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.usedAnalyticCylinder);
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) > 48);
    EXPECT_TRUE(countFaces(result.shape) <= 120);
    return 0;
}

static int testCamSafeCylinderBuilderKeepsHexSideHoleWhenEndSlotForcesSeamThroughIt() {
    using namespace TubeCAD::Export;

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.109568377197;
    input.outerRadiusMm = 19.05;
    input.endOpenSlots.push_back(makeRealSeamEndOpenSlotPath(19.05));
    input.sideNotches.push_back(makeRealSlotSideNotchPath(19.05));
    input.sideNotches.push_back(makeSyntheticHexSideNotchPath(19.05));

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    EXPECT_TRUE(result.faceCount >= 2);
    EXPECT_TRUE(countWires(result.shape) >= 4);
    return 0;
}

static int testCamSafeCylinderBuilderKeepsEndSlotOverlappingSideHolesInBand() {
    using namespace TubeCAD::Export;

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.109568377197;
    input.outerRadiusMm = 19.05;
    input.endOpenSlots.push_back(makeRealSeamEndOpenSlotPath(19.05));
    input.sideNotches.push_back(makeRealSlotSideNotchPath(19.05));
    input.sideNotches.push_back(makeSyntheticHexSideNotchPath(19.05));
    input.sideNotches.push_back(makeSyntheticSideNotchPath(19.05));

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    EXPECT_TRUE(countWires(result.shape) >= 5);
    return 0;
}

static int testCamSafeCylinderBuilderAcceptsPolygonSideHoleWithEndOpenSlot() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats endSlot;
    endSlot.id = QStringLiteral("AutoNotch_end_open");
    endSlot.isClosed = false;
    endSlot.usesOuterSurfaceOnly = true;
    endSlot.developedPoints = {
        mp(291.0, -0.10, 19.05),
        mp(260.0,  0.20, 19.05),
        mp(220.0,  0.10, 19.05),
        mp(190.0, -0.80, 19.05),
        mp(220.0, -2.30, 19.05),
        mp(260.0,  2.90, 19.05),
        mp(291.0,  2.94, 19.05)
    };

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);
    input.endOpenSlots.push_back(endSlot);
    input.sideNotches.push_back(makeSyntheticHexSideNotchPath(19.05));

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    return 0;
}

static int testCamSafeCylinderBuilderBuildsSideNotchAsFaceBoundHole() {
    using namespace TubeCAD::Export;
    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);
    input.sideNotches.push_back(makeSyntheticSideNotchPath(19.05));

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }
    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_TRUE(countFaces(result.shape) <= 1);
    EXPECT_TRUE(countWires(result.shape) >= 2);
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    return 0;
}

static int testCamSafeCylinderBuilderBuildsRoundedSlotAsInnerHole() {
    using namespace TubeCAD::Export;
    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.sideNotches.push_back(makeSyntheticRoundedSlotPath(19.05));

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_EQ(result.faceCount, 1);
    EXPECT_EQ(result.cylindricalSurfaceCount, 1);
    EXPECT_TRUE(countWires(result.shape) >= 2);
    return 0;
}

static int testCamSafeCylinderBuilderIsolatesInvalidSideHole() {
    using namespace TubeCAD::Export;

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.sideNotches.push_back(makeOffsetSyntheticSideNotchPath(
        QStringLiteral("good_side_notch_1"),
        19.05,
        -95.0,
        -0.85));
    input.sideNotches.push_back(makeInvalidThreePointSideNotchPath(
        QStringLiteral("bad_side_notch"),
        19.05));
    input.sideNotches.push_back(makeOffsetSyntheticSideNotchPath(
        QStringLiteral("good_side_notch_2"),
        19.05,
        55.0,
        0.85));

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.faceCount >= 1);
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    EXPECT_TRUE(result.warnings.join(QStringLiteral("\n")).contains(QStringLiteral("omitted only this hole")));
    EXPECT_TRUE(hasAcceptedHole(result.sideHoleDiagnostics, QStringLiteral("good_side_notch_1")));
    EXPECT_TRUE(hasAcceptedHole(result.sideHoleDiagnostics, QStringLiteral("good_side_notch_2")));
    EXPECT_TRUE(!hasAcceptedHole(result.sideHoleDiagnostics, QStringLiteral("bad_side_notch")));
    return 0;
}

static int testCamSafeCylinderBuilderTrimsEndOpenSlotAsOuterBoundary() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot;
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.developedPoints = {
        mp(291.0, -0.10, 19.05),
        mp(260.0,  0.20, 19.05),
        mp(220.0,  0.10, 19.05),
        mp(190.0, -0.80, 19.05),
        mp(220.0, -2.30, 19.05),
        mp(260.0,  2.90, 19.05),
        mp(291.0,  2.94, 19.05)
    };

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.endOpenSlots.push_back(slot);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.faceCount >= 1);
    EXPECT_TRUE(result.cylindricalSurfaceCount == result.faceCount);
    EXPECT_TRUE(result.warnings.isEmpty());
    return 0;
}

static int testCamSafeCylinderBuilderCombinesStartCopeWithEndOpenSlot() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot;
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.developedPoints = {
        mp(291.0, -0.10, 19.05),
        mp(260.0,  0.20, 19.05),
        mp(220.0,  0.10, 19.05),
        mp(190.0, -0.80, 19.05),
        mp(220.0, -2.30, 19.05),
        mp(260.0,  2.90, 19.05),
        mp(291.0,  2.94, 19.05)
    };

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);
    input.endOpenSlots.push_back(slot);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    EXPECT_TRUE(result.faceCount <= 1);
    EXPECT_TRUE(shapeXMin(result.shape) > 3.0);
    return 0;
}

static int testCamSafeCylinderBuilderCombinesEndCopeWithStartOpenSlot() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot;
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.developedPoints = {
        mp(0.0, -0.10, 19.05),
        mp(30.0,  0.20, 19.05),
        mp(70.0,  0.10, 19.05),
        mp(100.0, -0.80, 19.05),
        mp(70.0, -2.30, 19.05),
        mp(30.0,  2.90, 19.05),
        mp(0.0,  2.94, 19.05)
    };

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startOpenSlots.push_back(slot);
    input.endCope = makeSyntheticFullWrapCope(285.0, 2.0, 19.05);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    EXPECT_TRUE(result.faceCount <= 1);
    EXPECT_TRUE(shapeXMax(result.shape) < 289.0);
    return 0;
}

static int testCamSafeCylinderBuilderCombinesStartCopeWithStartOpenSlot() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot;
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.developedPoints = {
        mp(0.0, -0.10, 19.05),
        mp(30.0,  0.20, 19.05),
        mp(70.0,  0.10, 19.05),
        mp(100.0, -0.80, 19.05),
        mp(70.0, -2.30, 19.05),
        mp(30.0,  2.90, 19.05),
        mp(0.0,  2.94, 19.05)
    };

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startCope = makeSyntheticFullWrapCope(6.0, 2.0, 19.05);
    input.startOpenSlots.push_back(slot);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    return 0;
}

static int testCamSafeCylinderBuilderDeduplicatesEquivalentStartOpenSlots() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot;
    slot.id = QStringLiteral("AutoNotch_start_open_a");
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.developedPoints = {
        mp(0.0, -0.10, 19.05),
        mp(30.0,  0.20, 19.05),
        mp(70.0,  0.10, 19.05),
        mp(100.0, -0.80, 19.05),
        mp(70.0, -2.30, 19.05),
        mp(30.0,  2.90, 19.05),
        mp(0.0,  2.94, 19.05)
    };
    OuterSurfaceLaserPathStats duplicate = slot;
    duplicate.id = QStringLiteral("AutoNotch_start_open_duplicate");

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.startOpenSlots.push_back(slot);
    input.startOpenSlots.push_back(duplicate);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(BRepCheck_Analyzer(result.shape).IsValid());
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    return 0;
}

static TubeCAD::Export::OuterSurfaceLaserPathStats makeSyntheticEndOpenSlotCrossingSeam(double radius) {
    using namespace TubeCAD::Export;
    OuterSurfaceLaserPathStats slot;
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.ignoredInnerLoop = true;
    slot.developedPoints = {
        mp(291.0, -0.10, radius),
        mp(270.0,  0.10, radius),
        mp(230.0,  0.19, radius),
        mp(187.0, -0.23, radius),
        mp(178.0, -1.08, radius),
        mp(193.0, -1.87, radius),
        mp(230.0, -2.95, radius),
        mp(270.0,  2.94, radius),
        mp(291.0,  2.94, radius)
    };
    return slot;
}

static int testCamSafeCylinderBuilderTrimsSeamCrossingEndOpenSlot() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot;
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.ignoredInnerLoop = true;
    slot.developedPoints = {
        mp(291.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05),
        mp(291.0,  2.94, 19.05),
        mp(270.0,  2.94, 19.05),
        mp(230.0, -2.95, 19.05),
        mp(193.0, -1.87, 19.05),
        mp(178.0, -1.08, 19.05),
        mp(187.0, -0.23, 19.05),
        mp(230.0,  0.19, 19.05),
        mp(270.0,  0.10, 19.05),
        mp(291.0, -0.10, 19.05)
    };
    slot.sampledPointCount = static_cast<int>(slot.developedPoints.size());

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.endOpenSlots.push_back(slot);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.faceCount >= 1);
    EXPECT_TRUE(result.faceCount <= 3);
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    return 0;
}

static int testCamSafeCylinderBuilderUnwrapsOpenSlotUvChainIntoDomain() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot;
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.ignoredInnerLoop = true;
    slot.developedPoints = {
        mp(291.0, -3.6349705742685194, 19.05),
        mp(250.0, -2.1929045757046180, 19.05),
        mp(210.0, -0.9279892774613556, 19.05),
        mp(250.0,  0.5019328932515270, 19.05),
        mp(291.0,  1.7902174423414556, 19.05)
    };
    slot.sampledPointCount = static_cast<int>(slot.developedPoints.size());

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.endOpenSlots.push_back(slot);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.warnings.isEmpty());
    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_EQ(result.cylindricalSurfaceCount, result.faceCount);
    return 0;
}

static int testFacetedTrimmedTubeIncludesEndOpenSlotFallback() {
    using namespace TubeCAD::Export;

    OuterSurfaceTrimmedTubeInput fullInput;
    fullInput.developedLengthMm = 291.0;
    fullInput.outerRadiusMm = 19.05;
    fullInput.thetaSampleCount = 96;

    OuterSurfaceTrimmedTubeBuilder builder;
    const OuterSurfaceTrimmedTubeResult full = builder.build(fullInput);
    EXPECT_TRUE(!full.shape.IsNull());

    OuterSurfaceTrimmedTubeInput slottedInput = fullInput;
    slottedInput.endOpenSlots.push_back(makeSyntheticEndOpenSlotCrossingSeam(19.05));
    const OuterSurfaceTrimmedTubeResult slotted = builder.build(slottedInput);
    if (!slotted.warnings.isEmpty()) {
        std::cerr << slotted.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(slotted.warnings.isEmpty());
    EXPECT_TRUE(!slotted.shape.IsNull());
    EXPECT_TRUE(slotted.faceCount > full.faceCount);
    return 0;
}

static int testCamSafeCylinderBuilderSplitsThroughSlotIntoCylindricalFaces() {
    using namespace TubeCAD::Export;

    OuterSurfaceLaserPathStats slot;
    slot.isClosed = false;
    slot.usesOuterSurfaceOnly = true;
    slot.developedPoints = {
        mp(0.0,   -0.50, 19.05),
        mp(60.0,  -0.20, 19.05),
        mp(140.0,  0.30, 19.05),
        mp(220.0,  0.10, 19.05),
        mp(291.0, -0.30, 19.05),
        mp(291.0,  2.70, 19.05),
        mp(220.0,  2.90, 19.05),
        mp(140.0, -2.80, 19.05),
        mp(60.0,  -2.90, 19.05),
        mp(0.0,    2.80, 19.05)
    };

    OuterSurfaceCamSafeCylinderInput input;
    input.developedLengthMm = 291.0;
    input.outerRadiusMm = 19.05;
    input.throughSlots.push_back(slot);

    OuterSurfaceCamSafeCylinderBuilder builder;
    const OuterSurfaceCamSafeCylinderResult result = builder.build(input);
    if (!result.warnings.isEmpty()) {
        std::cerr << result.warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }

    EXPECT_TRUE(result.camSafe);
    EXPECT_TRUE(!result.shape.IsNull());
    EXPECT_TRUE(result.faceCount >= 2);
    EXPECT_TRUE(result.cylindricalSurfaceCount == result.faceCount);
    return 0;
}

int main() {
    std::cerr << "START straight-notched export regression suite" << std::endl;
    EXPECT_EQ(testMappedNotchSerializesOuterSurfaceLaserPathDiagnostics(), 0);
    EXPECT_EQ(testOuterSurfaceLaserPathBuilderSmoothsClosedSideNotchFromOuterLoopOnly(), 0);
    EXPECT_EQ(testStraightReportSerializesPreviewGeometryDiagnostics(), 0);
    EXPECT_EQ(testStraightReportSerializesCamSafePreviewDiagnostics(), 0);
    EXPECT_EQ(testStraightReportSerializesOuterSurfaceCutDiagnostics(), 0);
    EXPECT_EQ(testOuterSurfaceCutClassifierRejectsMixedLoopAboveDropBudget(), 0);
    EXPECT_EQ(testOuterSurfaceCutClassifierKeepsOdEndOpenSlot(), 0);
    EXPECT_EQ(testOuterSurfaceCutClassifierKeepsClosedSlotAsSideHole(), 0);
    EXPECT_EQ(testOuterSurfaceLaserPathBuilderSamplesOpenChainWithoutWrapJump(), 0);
    EXPECT_EQ(testOuterSurfaceLaserPathBuilderClampsOpenSamplesToDevelopedLength(), 0);
    EXPECT_EQ(testExporterReportsRejectedMixedOpenSlot(), 0);
    EXPECT_EQ(testExporterRoutesOdOpenSlotToOuterSurfaceOpenBoundary(), 0);
    EXPECT_EQ(testExporterRoutesOdClosedSlotToCamSafeSideHole(), 0);
    EXPECT_EQ(testCutterContourSectionBuildsRoundedSlotOdPath(), 0);
    EXPECT_EQ(testCutterContourSectionBuildsBlindHexCutVolumeOdFootprint(), 0);
    EXPECT_EQ(testExporterPrefersCutExtrudeSectionOverBadOdLoop(), 0);
    EXPECT_EQ(testOdFootprintResolverRejectsSparseSketchFallbackWhenDenseGeometryLoopMaps(), 0);
    EXPECT_EQ(testExporterPrefersSolidWorksGeometryLoopOverSparseSketchFallback(), 0);
    EXPECT_EQ(testLegacyEndBoundaryHintAllowsLargeOpenSlotLoop(), 0);
    EXPECT_EQ(testAnalyticCylinderPreviewBuildsSingleSmoothTubeFace(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderBuildsSingleFaceFullTube(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderKeepsNotchContinuousAcrossZeroTheta(), 0);
    EXPECT_EQ(testAnalyticPreviewKeepsSideNotchUvContinuousAcrossZeroTheta(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderBuildsSingleFaceStartCope(), 0);
    EXPECT_EQ(testAnalyticCylinderPreviewBuildsEndCopeTrimWithoutFacetedGrid(), 0);
    EXPECT_EQ(testAnalyticCylinderPreviewAddsSideNotchHoleWithoutFacetedGrid(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderKeepsHexSideHoleWhenEndSlotForcesSeamThroughIt(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderKeepsEndSlotOverlappingSideHolesInBand(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderAcceptsPolygonSideHoleWithEndOpenSlot(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderBuildsSideNotchAsFaceBoundHole(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderBuildsRoundedSlotAsInnerHole(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderIsolatesInvalidSideHole(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderTrimsSeamCrossingEndOpenSlot(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderUnwrapsOpenSlotUvChainIntoDomain(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderTrimsEndOpenSlotAsOuterBoundary(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderCombinesStartCopeWithEndOpenSlot(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderCombinesEndCopeWithStartOpenSlot(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderCombinesStartCopeWithStartOpenSlot(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderDeduplicatesEquivalentStartOpenSlots(), 0);
    EXPECT_EQ(testFacetedTrimmedTubeIncludesEndOpenSlotFallback(), 0);
    EXPECT_EQ(testCamSafeCylinderBuilderSplitsThroughSlotIntoCylindricalFaces(), 0);
    EXPECT_EQ(testClassifierKeepsOuterAndInnerLoopsPerFeature(), 0);
    EXPECT_EQ(testNotchBoundaryClassifierDoesNotAssignMixedSingleLoopAsBothWalls(), 0);
    EXPECT_EQ(testParametricEndCopeBuilderCreatesSolidWithWallThickness(), 0);
    EXPECT_EQ(testExporterCutsFullWrapStartEndCope(), 0);
    EXPECT_EQ(testExporterCutsFullWrapEndEndCope(), 0);
    EXPECT_EQ(testSideNotchDoesNotShrinkParametricEndCopeTube(), 0);
    EXPECT_EQ(testExtractorUsesExplicitTubeNotchLoopsWithoutTrimmedShape(), 0);
    EXPECT_EQ(testExtractorKeepsOuterExplicitLoopPerSourceFeature(), 0);
    EXPECT_EQ(testMapperBendWarning(), 0);
    std::cout << "test_straight_notched_export OK (all subcases completed)" << std::endl;
    return 0;
}
