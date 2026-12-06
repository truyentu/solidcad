// tests/Unit/test_b3_s4_chamfer_fillet.cpp
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <solid/FilletChamferTool.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QUndoStack>

#include <cassert>
#include <cmath>
#include <iostream>

using namespace TubeCAD::Geometry;
using namespace TubeCAD::Model;
using namespace TubeCAD::App;

namespace {

double volumeOf(const TopoDS_Shape& s)
{
    assert(!s.IsNull());
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return p.Mass();
}

ExtrudeFeature* makeBox(PartDocument& doc, double w, double h, double depth)
{
    auto* sk = doc.addSketch(Plane::XY());
    auto* p0 = sk->addPoint(0.0, 0.0);
    auto* p1 = sk->addPoint(w, 0.0);
    auto* p2 = sk->addPoint(w, h);
    auto* p3 = sk->addPoint(0.0, h);
    sk->addLine(p0, p1); sk->addLine(p1, p2); sk->addLine(p2, p3); sk->addLine(p3, p0);
    sk->recompute();
    auto ext = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(depth);
    ext->setMergeResult(false);
    auto* raw = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();
    return raw;
}

TopoDS_Face findFaceByNormal(const TopoDS_Shape& shape, const Eigen::Vector3d& targetN)
{
    for (TopExp_Explorer exp(shape, TopAbs_FACE); exp.More(); exp.Next()) {
        const TopoDS_Face f = TopoDS::Face(exp.Current());
        BRepAdaptor_Surface s(f, Standard_True);
        if (s.GetType() != GeomAbs_Plane) continue;
        Standard_Real u0, u1, v0, v1;
        BRepTools::UVBounds(f, u0, u1, v0, v1);
        gp_Pnt p; gp_Vec du, dv;
        s.D1(0.5 * (u0 + u1), 0.5 * (v0 + v1), p, du, dv);
        gp_Vec n = du.Crossed(dv);
        if (n.Magnitude() <= 1e-9) continue;
        n.Normalize();
        if (f.Orientation() == TopAbs_REVERSED) n.Reverse();
        if (Eigen::Vector3d(n.X(), n.Y(), n.Z()).dot(targetN) > 0.99) return f;
    }
    return TopoDS_Face();
}

void testChamferDistanceAngleAndRealFlipArrow()
{
    // 60 x 40 x 20 box (V = 48000 mm^3). Pick 1 edge of length 60 mm along top-front (Y=0, Z=20).
    PartDocument doc;
    auto* box = makeBox(doc, 60.0, 40.0, 20.0);
    TopoDS_Edge targetEdge;
    for (TopExp_Explorer exp(box->shape(), TopAbs_EDGE); exp.More(); exp.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(exp.Current());
        BRepAdaptor_Curve c(e);
        const gp_Pnt mid = c.Value(0.5 * (c.FirstParameter() + c.LastParameter()));
        if (std::abs(mid.X() - 30.0) < 0.1 && std::abs(mid.Y() - 0.0) < 0.1 && std::abs(mid.Z() - 20.0) < 0.1) {
            targetEdge = e;
            break;
        }
    }
    assert(!targetEdge.IsNull());

    // 1. Verify computeSetbackArrow points along real face setback (+Y or -Z), NOT hardcoded (1,1,1)!
    Eigen::Vector3d mid0, dir0, mid1, dir1;
    assert(ChamferFeature::computeSetbackArrow(box->shape(), targetEdge, false, mid0, dir0));
    assert(ChamferFeature::computeSetbackArrow(box->shape(), targetEdge, true, mid1, dir1));
    assert((mid0 - Eigen::Vector3d(30.0, 0.0, 20.0)).norm() < 1e-3);
    // The two adjacent faces of this box edge are orthogonal -> setback arrows must be orthogonal!
    assert(std::abs(dir0.dot(dir1)) < 1e-4);
    assert(std::abs(dir0.dot(Eigen::Vector3d(1, 1, 1).normalized())) < 0.9);

    // 2. Chamfer Dist x Angle: D = 4 mm, alpha = 30 deg -> D2 = D * tan(30 deg) = 2.309401 mm
    //    Removed triangular prism volume = 0.5 * 4 * (4 * tan(30)) * 60 = 277.128 mm^3
    const TopoRef eRef = SolidEdgeSelector::captureEdgeRef(
        doc.bodyRegistry().activeBodies().front().bodyId, box->id(), targetEdge, box->shape(), box->shapeHistory());

    FilletChamferTool chTool(&doc, true);
    ToolContext ctx;
    chTool.onActivate(ctx);
    chTool.setInitialEdgeRefs({eRef}, box->id());
    chTool.onPropertyChanged(QStringLiteral("chamferType"), 2); // Dist x Angle
    chTool.onPropertyChanged(QStringLiteral("size"), 4.0);
    chTool.onPropertyChanged(QStringLiteral("angleDeg"), 30.0);
    assert(chTool.validate().valid);
    assert(chTool.chipLabels().size() == 1);

    QUndoStack undo;
    auto cmd = chTool.commit();
    assert(cmd != nullptr);
    undo.push(cmd.release());

    auto* ch = dynamic_cast<ChamferFeature*>(doc.features().back());
    assert(ch != nullptr && ch->chamferMode() == ChamferMode::DistanceAngle);
    assert(BRepCheck_Analyzer(ch->shape()).IsValid());
    const double expectedLoss = 0.5 * 4.0 * (4.0 * std::tan(30.0 * M_PI / 180.0)) * 60.0;
    const double actualLoss = 48000.0 - volumeOf(ch->shape());
    assert(std::abs(actualLoss - expectedLoss) < 1.5);

    // 3. Round-trip .tcproj preserves ChamferMode::DistanceAngle & angleDeg=30!
    const QString tmp = QDir::temp().filePath(QStringLiteral("tubecad_b3_s4_chamfer_test.tcproj"));
    QFile::remove(tmp);
    QString err; ProjectMetadataV2 meta;
    assert(ProjectSerializerV2::saveToFile(doc, meta, tmp, &err));
    PartDocument loaded; ProjectMetadataV2 metaOut;
    assert(ProjectSerializerV2::loadFromFile(loaded, metaOut, tmp, &err));
    QFile::remove(tmp);
    auto* lCh = dynamic_cast<ChamferFeature*>(loaded.features().back());
    assert(lCh != nullptr && lCh->chamferMode() == ChamferMode::DistanceAngle);
    assert(std::abs(lCh->angleDeg() - 30.0) < 1e-4);
    assert(std::abs((48000.0 - volumeOf(lCh->shape())) - expectedLoss) < 1.5);
}

void testFilletFaceLoopChipsAndFullRound()
{
    // 1. Face Loop + Selection Chip removal on 40 x 40 x 10 plate
    PartDocument doc;
    auto* plate = makeBox(doc, 40.0, 40.0, 10.0);
    const int bodyId = doc.bodyRegistry().activeBodies().front().bodyId;
    const TopoDS_Face topF = findFaceByNormal(plate->shape(), {0, 0, 1});
    assert(!topF.IsNull());

    FilletChamferTool filTool(&doc, false);
    ToolContext ctx;
    filTool.onActivate(ctx);
    filTool.setSelectionIntentMode(2); // Face Loop
    const int added = filTool.pickFaceLoop(plate->id(), bodyId, topF);
    assert(added == 4);
    assert(filTool.chipLabels().size() == 4);
    // Remove 1 edge chip -> 3 edges remain
    assert(filTool.removeChipAt(0, 1));
    assert(filTool.selectedEdgeRefs().size() == 3);
    filTool.onPropertyChanged(QStringLiteral("size"), 2.0);
    assert(filTool.validate().valid);
    QUndoStack undo;
    auto cmdLoop = filTool.commit();
    assert(cmdLoop != nullptr);
    undo.push(cmdLoop.release());
    assert(BRepCheck_Analyzer(doc.bodyRegistry().activeBodies().front().shape).IsValid());

    // 2. Full Round Fillet on 3 adjacent faces (Left X=0, Top Z=10, Right X=10) of a 10 x 40 x 25 bracket ear!
    PartDocument earDoc;
    auto* ear = makeBox(earDoc, 10.0, 40.0, 25.0);
    const int earBodyId = earDoc.bodyRegistry().activeBodies().front().bodyId;
    const TopoDS_Face leftF = findFaceByNormal(ear->shape(), {-1, 0, 0});
    const TopoDS_Face rightF = findFaceByNormal(ear->shape(), {1, 0, 0});
    const TopoDS_Face earTopF = findFaceByNormal(ear->shape(), {0, 0, 1});
    assert(!leftF.IsNull() && !rightF.IsNull() && !earTopF.IsNull());

    FilletChamferTool frTool(&earDoc, false);
    frTool.onActivate(ctx);
    frTool.onPropertyChanged(QStringLiteral("filletMode"), 1); // Full Round
    // Deliberately pick out-of-order (Left, Right, Top) to test center auto-detection!
    assert(frTool.pickFullRoundFace(ear->id(), earBodyId, leftF, QStringLiteral("Left")));
    assert(frTool.pickFullRoundFace(ear->id(), earBodyId, rightF, QStringLiteral("Right")));
    assert(frTool.pickFullRoundFace(ear->id(), earBodyId, earTopF, QStringLiteral("Top")));
    assert(frTool.validate().valid);

    QUndoStack earUndo;
    auto cmdFr = frTool.commit();
    assert(cmdFr != nullptr);
    earUndo.push(cmdFr.release());

    auto* frFeat = dynamic_cast<FilletFeature*>(earDoc.features().back());
    assert(frFeat != nullptr && frFeat->filletMode() == FilletMode::FullRound);
    assert(BRepCheck_Analyzer(frFeat->shape()).IsValid());
    // Original ear = 10*40*25 = 10000; Full round removes (10*5 - 0.5*pi*25) * 40 = 429.20 mm^3 -> ~9570.8 mm^3
    const double expectedFrVol = 10000.0 - (50.0 - 0.5 * M_PI * 25.0) * 40.0;
    const double actualFrVol = volumeOf(frFeat->shape());
    assert(std::abs(actualFrVol - expectedFrVol) < 10.0);

    // Save & reload Full Round Fillet .tcproj round-trip
    const QString tmp = QDir::temp().filePath(QStringLiteral("tubecad_b3_s4_fullround_test.tcproj"));
    QFile::remove(tmp);
    QString err; ProjectMetadataV2 meta;
    assert(ProjectSerializerV2::saveToFile(earDoc, meta, tmp, &err));
    PartDocument loaded; ProjectMetadataV2 metaOut;
    assert(ProjectSerializerV2::loadFromFile(loaded, metaOut, tmp, &err));
    QFile::remove(tmp);
    auto* lFr = dynamic_cast<FilletFeature*>(loaded.features().back());
    assert(lFr != nullptr && lFr->filletMode() == FilletMode::FullRound);
    assert(std::abs(volumeOf(lFr->shape()) - actualFrVol) < 2.0);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testChamferDistanceAngleAndRealFlipArrow();
    testFilletFaceLoopChipsAndFullRound();
    std::cout << "[PASS] StageB3ChamferFilletTest (Chamfer Dist x Angle + Real Setback Flip Arrow, Fillet Face Loop, Chip Remove, Full Round 3-Face + .tcproj)\n";
    return 0;
}
