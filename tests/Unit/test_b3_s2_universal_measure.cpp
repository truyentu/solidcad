// tests/Unit/test_b3_s2_universal_measure.cpp
#include <TubeCAD/Model/Analysis/UniversalMeasureEngine.h>
#include <TubeCAD/Scan/ScanTransform.h>
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <QApplication>

#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace TubeCAD::Model;
using namespace TubeCAD::Scan;

namespace {

void testSingleEntityAndParallelFaceMeasure()
{
    // 60 x 40 x 6 mm plate (NO STL loaded!)
    const TopoDS_Shape plate = BRepPrimAPI_MakeBox(60.0, 40.0, 6.0).Shape();

    TopoDS_Face topFace, botFace, frontFace;
    TopoDS_Edge edge60;
    for (TopExp_Explorer fExp(plate, TopAbs_FACE); fExp.More(); fExp.Next()) {
        const TopoDS_Face f = TopoDS::Face(fExp.Current());
        const auto ent = UniversalMeasureEngine::fromFace(f, QStringLiteral("B-Rep"));
        if (ent.kind == MeasureEntityKind::PlanarFace) {
            if (ent.axisOrNormalWorld.z() > 0.99) topFace = f;
            else if (ent.axisOrNormalWorld.z() < -0.99) botFace = f;
            else if (ent.axisOrNormalWorld.y() < -0.99) frontFace = f;
        }
    }
    for (TopExp_Explorer eExp(plate, TopAbs_EDGE); eExp.More(); eExp.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(eExp.Current());
        const auto ent = UniversalMeasureEngine::fromEdge(e, QStringLiteral("B-Rep"));
        if (ent.kind == MeasureEntityKind::LinearEdge && std::abs(ent.lengthMm - 60.0) < 1e-4) {
            edge60 = e;
            break;
        }
    }

    assert(!topFace.IsNull() && !botFace.IsNull() && !frontFace.IsNull() && !edge60.IsNull());

    // 1. Single Edge Length = 60.000 mm
    const auto eEnt = UniversalMeasureEngine::fromEdge(edge60, QStringLiteral("B-Rep"), QStringLiteral("Edge #1"));
    const auto eRes = UniversalMeasureEngine::measureSingle(eEnt);
    assert(eRes.valid && eRes.hasLength);
    assert(std::abs(eRes.lengthMm - 60.0) < 1e-4);

    // 2. Single Planar Face Area = 60 * 40 = 2400 mm^2
    const auto topEnt = UniversalMeasureEngine::fromFace(topFace, QStringLiteral("B-Rep"), QStringLiteral("Top Face"));
    const auto topRes = UniversalMeasureEngine::measureSingle(topEnt);
    assert(topRes.valid && topRes.hasArea);
    assert(std::abs(topRes.areaMm2 - 2400.0) < 1e-2);

    // 3. Parallel Planar Face Distance = plate thickness 6.000 mm
    const auto botEnt = UniversalMeasureEngine::fromFace(botFace, QStringLiteral("B-Rep"), QStringLiteral("Bottom Face"));
    const auto thickRes = UniversalMeasureEngine::measurePair(topEnt, botEnt, MeasureDistanceMode::MinClearance);
    assert(thickRes.valid && thickRes.isPair);
    assert(thickRes.hasParallelPlaneDist);
    assert(std::abs(thickRes.parallelPlaneDistMm - 6.0) < 1e-4);
    assert(std::abs(thickRes.minDistanceMm - 6.0) < 1e-4);
    assert(std::abs(std::abs(thickRes.deltaMm.z()) - 6.0) < 1e-4);

    // 4. Perpendicular Planar Face Angle = 90.00 deg
    const auto frontEnt = UniversalMeasureEngine::fromFace(frontFace, QStringLiteral("B-Rep"), QStringLiteral("Front Face"));
    const auto perpRes = UniversalMeasureEngine::measurePair(topEnt, frontEnt);
    assert(perpRes.valid && perpRes.hasAngle);
    assert(std::abs(perpRes.angleDeg - 90.0) < 1e-3);
}

void testHolesCenterToCenterMinMaxAndConcentric()
{
    // Plate with two parallel through holes:
    // Hole 1 at (15, 20), R = 5.5 (Ø11), Hole 2 at (65, 20), R = 5.5 (Ø11) -> C-to-C = 50, Min Clear = 39, Max = 61
    TopoDS_Shape plate = BRepPrimAPI_MakeBox(100.0, 40.0, 10.0).Shape();
    const TopoDS_Shape h1 = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(15.0, 20.0, -2.0), gp_Dir(0, 0, 1)), 5.5, 14.0).Shape();
    const TopoDS_Shape h2 = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(65.0, 20.0, -2.0), gp_Dir(0, 0, 1)), 5.5, 14.0).Shape();
    plate = BRepAlgoAPI_Cut(plate, h1).Shape();
    plate = BRepAlgoAPI_Cut(plate, h2).Shape();

    std::vector<MeasureEntity> cyls;
    for (TopExp_Explorer fExp(plate, TopAbs_FACE); fExp.More(); fExp.Next()) {
        const auto ent = UniversalMeasureEngine::fromFace(TopoDS::Face(fExp.Current()), QStringLiteral("B-Rep"));
        if (ent.kind == MeasureEntityKind::CylindricalFace) cyls.push_back(ent);
    }
    assert(cyls.size() == 2);
    assert(cyls[0].isInternalHole && cyls[1].isInternalHole);

    const auto singleHole = UniversalMeasureEngine::measureSingle(cyls[0]);
    assert(singleHole.valid && singleHole.hasDiameter);
    assert(std::abs(singleHole.diameterMm - 11.0) < 1e-3);

    const auto c2c = UniversalMeasureEngine::measurePair(cyls[0], cyls[1], MeasureDistanceMode::CenterToCenter);
    assert(c2c.valid && c2c.hasCenterToCenter);
    assert(std::abs(c2c.centerToCenterMm - 50.0) < 1e-3);
    assert(std::abs(c2c.displayedDistanceMm - 50.0) < 1e-3);
    assert(std::abs(c2c.minDistanceMm - 39.0) < 1e-3);
    assert(std::abs(c2c.maxExtentMm - 61.0) < 1e-3);
    assert(std::abs(std::abs(c2c.deltaMm.x()) - 50.0) < 1e-3);

    const auto maxExt = UniversalMeasureEngine::measurePair(cyls[0], cyls[1], MeasureDistanceMode::MaxExtent);
    assert(std::abs(maxExt.displayedDistanceMm - 61.0) < 1e-3);

    // Concentric cylinders: R=10 and R=6 at same axis -> C-to-C = 0, MinClear = 4, Max = 16
    const TopoDS_Shape cOuter = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 10.0, 20.0).Shape();
    const TopoDS_Shape cInner = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), 6.0, 20.0).Shape();
    MeasureEntity entOuter, entInner;
    for (TopExp_Explorer f(cOuter, TopAbs_FACE); f.More(); f.Next()) {
        auto e = UniversalMeasureEngine::fromFace(TopoDS::Face(f.Current()), QStringLiteral("Tube"));
        if (e.kind == MeasureEntityKind::CylindricalFace) entOuter = e;
    }
    for (TopExp_Explorer f(cInner, TopAbs_FACE); f.More(); f.Next()) {
        auto e = UniversalMeasureEngine::fromFace(TopoDS::Face(f.Current()), QStringLiteral("Tube"));
        if (e.kind == MeasureEntityKind::CylindricalFace) entInner = e;
    }
    const auto conc = UniversalMeasureEngine::measurePair(entOuter, entInner, MeasureDistanceMode::CenterToCenter);
    assert(conc.valid && conc.hasCenterToCenter);
    assert(conc.centerToCenterMm < 1e-4);
    assert(std::abs(conc.minDistanceMm - 4.0) < 1e-3);
    assert(std::abs(conc.maxExtentMm - 16.0) < 1e-3);
}

void testBRepToTubeAndRotatedStlAndStatusBar()
{
    // B-Rep planar face at Z=10 vs Tube cylinder axis along Y at Z=30, R=10 (closest tube wall at Z=20 -> gap = 10 mm)
    const TopoDS_Shape box = BRepPrimAPI_MakeBox(gp_Pnt(-20, -20, 0), gp_Pnt(20, 20, 10)).Shape();
    TopoDS_Face topFace;
    for (TopExp_Explorer f(box, TopAbs_FACE); f.More(); f.Next()) {
        auto e = UniversalMeasureEngine::fromFace(TopoDS::Face(f.Current()), QStringLiteral("B-Rep"));
        if (e.kind == MeasureEntityKind::PlanarFace && e.axisOrNormalWorld.z() > 0.99) topFace = TopoDS::Face(f.Current());
    }
    const TopoDS_Shape tube = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, -30, 30), gp_Dir(0, 1, 0)), 10.0, 60.0).Shape();
    MeasureEntity tubeEnt;
    for (TopExp_Explorer f(tube, TopAbs_FACE); f.More(); f.Next()) {
        auto e = UniversalMeasureEngine::fromFace(TopoDS::Face(f.Current()), QStringLiteral("Tube"));
        if (e.kind == MeasureEntityKind::CylindricalFace) tubeEnt = e;
    }
    const auto faceEnt = UniversalMeasureEngine::fromFace(topFace, QStringLiteral("B-Rep"));
    const auto gapRes = UniversalMeasureEngine::measurePair(faceEnt, tubeEnt);
    assert(gapRes.valid);
    assert(std::abs(gapRes.minDistanceMm - 10.0) < 1e-3);

    // B-Rep face vs STL point transformed by ScanTransform (translation +100 X, +25 Z)
    ScanTransform tr;
    tr.alignmentMatrix.block<3, 1>(0, 3) = Eigen::Vector3d(100.0, 0.0, 25.0);
    const Eigen::Vector3d rawStlPt(-100.0, 0.0, 0.0); // -> world (0, 0, 25) -> 15 mm above Z=10 face!
    const Eigen::Vector3d worldStlPt = tr.rawToWorld(rawStlPt);
    const auto stlEnt = UniversalMeasureEngine::fromPoint(
        worldStlPt, MeasureEntityKind::StlPoint, QStringLiteral("STL"), QStringLiteral("STL Pt"));
    const auto stlRes = UniversalMeasureEngine::measurePair(faceEnt, stlEnt);
    assert(stlRes.valid);
    assert(std::abs(stlRes.minDistanceMm - 15.0) < 1e-3);
    assert(std::abs(stlRes.deltaMm.z() - 15.0) < 1e-3);

    // EngineeringStatusBarV2 instant readout
    TubeCAD::UI::EngineeringStatusBarV2 bar;
    const QString summary = stlRes.formatStatusBarSummary();
    assert(summary.contains(QStringLiteral("15.00")));
    bar.setInstantMeasureText(summary);
    assert(bar.instantMeasureText() == summary);
    bar.setInstantMeasureText(QString());
    assert(bar.instantMeasureText().isEmpty());
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    QApplication app(argc, argv);
    testSingleEntityAndParallelFaceMeasure();
    testHolesCenterToCenterMinMaxAndConcentric();
    testBRepToTubeAndRotatedStlAndStatusBar();
    std::cout << "[PASS] StageB3UniversalMeasureTest (B-Rep Single/Pair, Holes C-to-C/Min/Max/Concentric, B-Rep<->Tube, B-Rep<->STL Transform, Instant StatusBar)\n";
    return 0;
}
