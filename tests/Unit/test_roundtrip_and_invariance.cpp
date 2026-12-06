#include <core/import/step/OdBoundaryExtractor.h>
#include <core/import/step/OdBoundaryMapper.h>
#include <core/import/step/StepBendRecognizer.h>
#include <core/import/step/StepTubeSegmentGraph.h>
#include <core/tube/TubeDatumResolver.h>
#include <core/tube/YbcCalculator.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Builder.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_ToroidalSurface.hxx>
#include <TopoDS_Compound.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>
#include <gp_Trsf.hxx>

#include <algorithm>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

using namespace TubeCAD;

namespace {

constexpr double kOdRadius = 25.0;
constexpr double kClr = 100.0;
constexpr double kLineLength = 100.0;

TopoDS_Face cylinderFace(const gp_Pnt& origin, const gp_Dir& axis, double length) {
    Handle(Geom_CylindricalSurface) surface =
        new Geom_CylindricalSurface(gp_Ax3(origin, axis), kOdRadius);
    return BRepBuilderAPI_MakeFace(surface, 0.0, 2.0 * M_PI, 0.0, length, 1.0e-6).Face();
}

TopoDS_Face torusFace(const gp_Pnt& center, const gp_Dir& normal, const gp_Dir& startRadial) {
    Handle(Geom_ToroidalSurface) surface = new Geom_ToroidalSurface(
        gp_Ax3(center, normal, startRadial), kClr, kOdRadius);
    return BRepBuilderAPI_MakeFace(surface, 0.0, M_PI / 2.0, 0.0, 2.0 * M_PI, 1.0e-6).Face();
}

// Design: line +X (100) -> bend 90 deg in XY toward +Y -> line +Y (100)
// -> bend 90 deg in YZ toward +Z -> line +Z (100). Expected values below come
// from these parameters, not from the code under test.
TopoDS_Shape twoBendNonPlanarTube() {
    TopoDS_Compound compound;
    BRep_Builder builder;
    builder.MakeCompound(compound);
    builder.Add(compound, cylinderFace(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0), kLineLength));
    builder.Add(compound, torusFace(gp_Pnt(100, 100, 0), gp_Dir(0, 0, 1), gp_Dir(0, -1, 0)));
    builder.Add(compound, cylinderFace(gp_Pnt(200, 100, 0), gp_Dir(0, 1, 0), kLineLength));
    builder.Add(compound, torusFace(gp_Pnt(200, 200, 100), gp_Dir(1, 0, 0), gp_Dir(0, 0, -1)));
    builder.Add(compound, cylinderFace(gp_Pnt(200, 300, 100), gp_Dir(0, 0, 1), kLineLength));
    return compound;
}

TopoDS_Shape straightTubeWithHole() {
    const TopoDS_Shape tube = BRepPrimAPI_MakeCylinder(
        gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), kOdRadius, 200.0).Shape();
    const TopoDS_Shape drill = BRepPrimAPI_MakeCylinder(
        gp_Ax2(gp_Pnt(100, 0, 0), gp_Dir(0, 0, 1)), 6.0, 60.0).Shape();
    return BRepAlgoAPI_Cut(tube, drill).Shape();
}

gp_Trsf rigidTransform() {
    gp_Trsf rotation;
    rotation.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(1, 2, 3)), 0.7);
    gp_Trsf translation;
    translation.SetTranslation(gp_Vec(123.0, -45.0, 678.0));
    return translation * rotation;
}

TopoDS_Shape transformed(const TopoDS_Shape& shape) {
    return BRepBuilderAPI_Transform(shape, rigidTransform(), Standard_True).Shape();
}

struct Reference {
    bool success = false;
    double outerRadiusMm = 0.0;
    Tube::YbcResult ybc;
    std::vector<Tube::ReferenceSegment> segments;
    Tube::TubeDatum datum;
};

Reference analyze(const TopoDS_Shape& shape) {
    Reference reference;
    const auto tol = Tube::ToleranceProfile::defaults();
    const auto recognition = Import::StepBendRecognizer().recognize(shape, tol);
    if (!recognition.success) {
        std::cerr << "recognize: " << recognition.errorMessage.toStdString() << std::endl;
        return reference;
    }
    const auto chain = Import::StepTubeSegmentGraph().build(recognition, tol);
    if (!chain.success) {
        std::cerr << "chain: " << chain.errorMessage.toStdString() << std::endl;
        return reference;
    }
    const auto datum = Tube::TubeDatumResolver().resolve(
        chain.orderedSegments, recognition.outerRadiusMm);
    if (!datum.success) {
        std::cerr << "datum: " << datum.errorMessage.toStdString() << std::endl;
        return reference;
    }
    reference.outerRadiusMm = recognition.outerRadiusMm;
    reference.segments = chain.orderedSegments;
    reference.datum = datum.datum;
    reference.ybc = Tube::YbcCalculator().calculate(chain.orderedSegments, datum.datum);
    reference.success = true;
    return reference;
}

Import::OdMappingResult mapHole(const TopoDS_Shape& shape) {
    const auto tol = Tube::ToleranceProfile::defaults();
    const auto recognition = Import::StepBendRecognizer().recognize(shape, tol);
    const auto chain = Import::StepTubeSegmentGraph().build(recognition, tol);
    const auto datum = Tube::TubeDatumResolver()
        .resolve(chain.orderedSegments, recognition.outerRadiusMm).datum;
    const auto boundaries = Import::OdBoundaryExtractor().extract(
        recognition, chain.orderedSegments, tol);
    return Import::OdBoundaryMapper().map(
        boundaries, chain.orderedSegments, datum, recognition.outerRadiusMm, tol);
}

} // namespace

static int testDesignValuesOfTwoBendTube() {
    const Reference r = analyze(twoBendNonPlanarTube());
    EXPECT_TRUE(r.success);
    EXPECT_TRUE(r.ybc.success);
    EXPECT_NEAR(r.outerRadiusMm, kOdRadius, 1.0e-6);
    EXPECT_TRUE(r.ybc.bends.size() == 2);
    EXPECT_TRUE(r.ybc.rows.size() == 3);
    EXPECT_NEAR(r.ybc.rows[0].yMm, kLineLength, 0.01);
    EXPECT_NEAR(r.ybc.rows[0].bDeg, 90.0, 0.01);
    EXPECT_NEAR(std::abs(r.ybc.rows[0].cDeg), 90.0, 0.01);
    EXPECT_NEAR(r.ybc.rows[0].radiusMm, kClr, 0.01);
    EXPECT_NEAR(r.ybc.rows[1].yMm, kLineLength, 0.01);
    EXPECT_NEAR(r.ybc.rows[1].bDeg, 90.0, 0.01);
    EXPECT_NEAR(r.ybc.rows[2].yMm, kLineLength, 0.01);
    return 0;
}

static int testYbcIsInvariantUnderRigidTransform() {
    const Reference base = analyze(twoBendNonPlanarTube());
    const Reference moved = analyze(transformed(twoBendNonPlanarTube()));
    EXPECT_TRUE(base.success && moved.success);
    EXPECT_NEAR(moved.outerRadiusMm, base.outerRadiusMm, 1.0e-6);
    EXPECT_TRUE(moved.ybc.rows.size() == base.ybc.rows.size());
    for (std::size_t i = 0; i < base.ybc.rows.size(); ++i) {
        EXPECT_NEAR(moved.ybc.rows[i].yMm, base.ybc.rows[i].yMm, 0.01);
        EXPECT_NEAR(moved.ybc.rows[i].bDeg, base.ybc.rows[i].bDeg, 0.01);
        EXPECT_NEAR(moved.ybc.rows[i].cDeg, base.ybc.rows[i].cDeg, 0.01);
        EXPECT_NEAR(moved.ybc.rows[i].larcMm, base.ybc.rows[i].larcMm, 0.01);
    }
    return 0;
}

static int testFeatureSRangeIsInvariantUnderRigidTransform() {
    const auto base = mapHole(straightTubeWithHole());
    const auto moved = mapHole(transformed(straightTubeWithHole()));
    EXPECT_TRUE(base.success && moved.success);
    EXPECT_TRUE(base.features.size() == 1 && moved.features.size() == 1);
    const auto& a = base.features.front();
    const auto& b = moved.features.front();
    EXPECT_NEAR(b.sMinMm, a.sMinMm, 0.05);
    EXPECT_NEAR(b.sMaxMm, a.sMaxMm, 0.05);
    // No-bend datum is arbitrary, so absolute theta may shift; the span may not.
    EXPECT_NEAR(b.thetaMaxRad - b.thetaMinRad, a.thetaMaxRad - a.thetaMinRad, 1.0e-3);
    return 0;
}

// Biên mặt torus ở bend đầu: frame extrados đi từ -Y sang +X.
// Giá trị kỳ vọng lấy từ thiết kế, không dùng mapper để dựng expected.
static int testBendBoundaryUsesTransportedFrame() {
    const TopoDS_Shape baseShape = twoBendNonPlanarTube();
    Import::OdMappingResult baseline;
    for (int moved = 0; moved < 2; ++moved) {
        const TopoDS_Shape shape = moved ? transformed(baseShape) : baseShape;
        const auto reference = analyze(shape);
        EXPECT_TRUE(reference.success);
        const auto tolerance = Tube::ToleranceProfile::defaults();
        const auto recognition = Import::StepBendRecognizer().recognize(shape, tolerance);
        Import::OdBoundaryResult boundaries;
        boundaries.success = true;
        Import::SourceBoundaryFeature feature;
        feature.id = QStringLiteral("first_bend_boundary");
        for (const auto& primitive : recognition.odPrimitives) {
            if (primitive.faceIndex != 1) continue;
            feature.sourceFaceIndices.push_back(primitive.faceIndex);
            for (TopExp_Explorer edges(primitive.face, TopAbs_EDGE); edges.More(); edges.Next()) {
                Import::OdEdgeRecord edge;
                edge.edgeIndex = static_cast<int>(boundaries.edges.size());
                edge.edge = TopoDS::Edge(edges.Current());
                edge.sourceFace = primitive.face;
                edge.sourceFaceIndex = primitive.faceIndex;
                edge.role = Import::OdEdgeRole::MaterialBoundary;
                feature.edgeIndices.push_back(edge.edgeIndex);
                boundaries.edges.push_back(edge);
            }
        }
        EXPECT_TRUE(!feature.edgeIndices.empty());
        boundaries.features.push_back(feature);
        const auto mapping = Import::OdBoundaryMapper().map(boundaries, reference.segments,
            reference.datum, kOdRadius, tolerance);
        EXPECT_TRUE(mapping.features.size() == 1);
        const auto& mapped = mapping.features.front();
        std::cerr << "[BendMapping] mapped=" << mapped.mappedPointCount
                  << " failures=" << mapped.mappingFailureCount
                  << " | EXPECT: failures=0" << std::endl;
        EXPECT_TRUE(mapping.success);
        EXPECT_TRUE(mapped.mappingFailureCount == 0);
        EXPECT_NEAR(mapped.sMinMm, 100.0, 0.01);
        EXPECT_NEAR(mapped.sMaxMm, 100.0 + 50.0 * M_PI, 0.01);
        EXPECT_TRUE(mapped.materialPoints.size() == mapped.sourcePoints.size());
        for (std::size_t i = 0; i < mapped.materialPoints.size(); ++i) {
            const auto& mp = mapped.materialPoints[i];
            const double angle = (mp.sMm - 100.0) / kClr;
            const gp_Pnt center(100.0 + kClr * std::sin(angle),
                                100.0 - kClr * std::cos(angle), 0.0);
            const gp_Vec zero(std::sin(angle), -std::cos(angle), 0.0);
            gp_Pnt expected = center.Translated(zero * (kOdRadius * std::cos(mp.thetaRad)) +
                gp_Vec(0, 0, -1) * (kOdRadius * std::sin(mp.thetaRad)));
            if (moved) expected.Transform(rigidTransform());
            EXPECT_NEAR(expected.Distance(mapped.sourcePoints[i]), 0.0, 0.05);
        }
        if (!moved) {
            baseline = mapping;
        } else {
            const auto& original = baseline.features.front().materialPoints;
            EXPECT_TRUE(original.size() == mapped.materialPoints.size());
            for (std::size_t i = 0; i < original.size(); ++i) {
                EXPECT_NEAR(mapped.materialPoints[i].sMm, original[i].sMm, 0.01);
                EXPECT_NEAR(std::remainder(mapped.materialPoints[i].thetaRad - original[i].thetaRad,
                                           2.0 * M_PI), 0.0, 1.0e-6);
            }
        }
    }
    return 0;
}

static int testRoundTripReconstructsSourceBoundary() {
    const auto tol = Tube::ToleranceProfile::defaults();
    const TopoDS_Shape shape = straightTubeWithHole();
    const Reference r = analyze(shape);
    EXPECT_TRUE(r.success);
    const auto mapping = mapHole(shape);
    EXPECT_TRUE(mapping.success);
    const auto& feature = mapping.features.front();
    EXPECT_TRUE(feature.sourcePoints.size() == feature.materialPoints.size());
    EXPECT_TRUE(!feature.sourcePoints.empty());

    const auto& line = r.segments.front();
    double maxDeviation = 0.0;
    for (std::size_t i = 0; i < feature.materialPoints.size(); ++i) {
        const auto& m = feature.materialPoints[i];
        const gp_Vec radial = gp_Vec(r.datum.angularZero) * std::cos(m.thetaRad) +
                              gp_Vec(r.datum.angularPositive) * std::sin(m.thetaRad);
        const gp_Pnt rebuilt = line.startPoint
            .Translated(gp_Vec(line.startTangent) * (m.sMm - line.sStartMm))
            .Translated(radial * m.radiusMm);
        maxDeviation = std::max(maxDeviation, rebuilt.Distance(feature.sourcePoints[i]));
    }
    EXPECT_TRUE(maxDeviation <= tol.boundaryDeviationMm);
    return 0;
}

static int testClosedContourOrderIsNotSortedByS() {
    const auto mapping = mapHole(straightTubeWithHole());
    EXPECT_TRUE(mapping.success);
    const auto& points = mapping.features.front().materialPoints;
    bool increases = false;
    bool decreases = false;
    for (std::size_t i = 1; i < points.size(); ++i) {
        if (points[i].sMm > points[i - 1].sMm + 1.0e-6) increases = true;
        if (points[i].sMm < points[i - 1].sMm - 1.0e-6) decreases = true;
    }
    EXPECT_TRUE(increases && decreases);
    return 0;
}

static int testReverseDatumUsesReversedChainAndMaterialS() {
    const Reference r = analyze(twoBendNonPlanarTube());
    EXPECT_TRUE(r.success);
    Tube::DatumOptions options;
    options.preferredDatumEndIndex = 1;
    const auto reversed = Tube::TubeDatumResolver().resolve(r.segments, r.outerRadiusMm, options);
    EXPECT_TRUE(reversed.success);
    EXPECT_TRUE(reversed.datum.datumEndIndex == 1);
    EXPECT_NEAR(reversed.datum.origin.Distance(r.segments.back().endPoint), 0.0, 1.0e-6);
    const auto backward = Tube::YbcCalculator().calculate(reversed.orderedSegments, reversed.datum);
    EXPECT_TRUE(backward.success);
    EXPECT_TRUE(backward.rows.size() == r.ybc.rows.size());
    for (std::size_t i = 0; i < backward.rows.size(); ++i) {
        EXPECT_NEAR(backward.rows[i].yMm, r.ybc.rows[r.ybc.rows.size() - 1 - i].yMm, 0.01);
    }
    // Đảo thứ tự hai pháp tuyến và hướng tangent: hai dấu trừ triệt tiêu nhau.
    EXPECT_NEAR(backward.rows[0].cDeg, r.ybc.rows[0].cDeg, 0.01);
    EXPECT_NEAR(backward.totalLengthMm, r.ybc.totalLengthMm, 0.01);

    const auto shape = straightTubeWithHole();
    const auto tol = Tube::ToleranceProfile::defaults();
    const auto recognition = Import::StepBendRecognizer().recognize(shape, tol);
    const auto forward = analyze(shape);
    const auto reverseLine = Tube::TubeDatumResolver().resolve(
        forward.segments, kOdRadius, options);
    EXPECT_TRUE(reverseLine.success);
    const auto boundaries = Import::OdBoundaryExtractor().extract(recognition, forward.segments, tol);
    const auto a = Import::OdBoundaryMapper().map(boundaries, forward.segments,
        forward.datum, kOdRadius, tol);
    const auto b = Import::OdBoundaryMapper().map(boundaries, reverseLine.orderedSegments,
        reverseLine.datum, kOdRadius, tol);
    EXPECT_TRUE(a.success && b.success);
    const auto& ap = a.features.front().materialPoints;
    const auto& bp = b.features.front().materialPoints;
    EXPECT_TRUE(ap.size() == bp.size());
    for (std::size_t i = 0; i < ap.size(); ++i) {
        EXPECT_NEAR(bp[i].sMm, 200.0 - ap[i].sMm, 0.01);
    }
    EXPECT_NEAR(forward.segments.front().startPoint.X(), 0.0, 1.0e-6);
    return 0;
}

int main() {
    if (int result = testDesignValuesOfTwoBendTube()) return result;
    if (int result = testYbcIsInvariantUnderRigidTransform()) return result;
    if (int result = testFeatureSRangeIsInvariantUnderRigidTransform()) return result;
    if (int result = testBendBoundaryUsesTransportedFrame()) return result;
    if (int result = testRoundTripReconstructsSourceBoundary()) return result;
    if (int result = testClosedContourOrderIsNotSortedByS()) return result;
    if (int result = testReverseDatumUsesReversedChainAndMaterialS()) return result;
    std::cout << "test_roundtrip_and_invariance OK" << std::endl;
    return 0;
}
