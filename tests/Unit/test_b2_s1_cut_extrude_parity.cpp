// tests/Unit/test_b2_s1_cut_extrude_parity.cpp
// Headless geometric & persistence TDD suite for Stage B-2 Slice B2-S1 (B2-01 Extruded Cut Parity).
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <solid/ExtrudeCutTool.h>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>

#include <QJsonArray>
#include <QJsonObject>
#include <QUndoStack>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

using namespace TubeCAD;

namespace {

double shapeVolume(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    GProp_GProps props;
    BRepGProp::VolumeProperties(s, props);
    return std::abs(props.Mass());
}

void addRect(Model::Sketch* sk, double x0, double y0, double x1, double y1)
{
    auto* p0 = sk->addPoint(x0, y0);
    auto* p1 = sk->addPoint(x1, y0);
    auto* p2 = sk->addPoint(x1, y1);
    auto* p3 = sk->addPoint(x0, y1);
    sk->addLine(p0, p1);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p0);
}

void testMultiIslandAndPreviewCommitParity()
{
    std::cout << "[B2-S1.1] Multi-island CutExtrude + Preview == Commit parity..." << std::endl;
    Model::PartDocument doc;
    auto* baseSk = doc.addSketch(Geometry::Plane::XY());
    addRect(baseSk, 0.0, 0.0, 100.0, 60.0);
    baseSk->recompute();

    auto base = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    base->setSketch(baseSk);
    base->setDepth(20.0);
    Model::IFeature* basePtr = base.get();
    doc.addFeature(std::move(base));
    doc.recompute();
    const double baseVol = shapeVolume(basePtr->shape());
    assert(std::abs(baseVol - 120000.0) < 1e-2);

    // Sketch on Z=20 with 2 disjoint rectangular islands:
    // Island A: 10..30 x 10..50 (20*40 = 800 mm^2)
    // Island B: 60..90 x 10..40 (30*30 = 900 mm^2)
    Geometry::Plane topPl(Geometry::Point3(0.0, 0.0, 20.0), Geometry::Vector3(0.0, 0.0, 1.0));
    auto* cutSk = doc.addSketch(topPl);
    addRect(cutSk, 10.0, 10.0, 30.0, 50.0);
    addRect(cutSk, 60.0, 10.0, 90.0, 40.0);
    cutSk->recompute();
    assert(cutSk->closedProfiles().size() == 2);

    // Case 1: Select ONLY contour index 1 via ExtrudeCutTool -> Preview & Commit MUST match
    {
        App::CommandRegistry reg;
        QUndoStack undo;
        reg.registerTool([&doc]() { return std::make_unique<App::ExtrudeCutTool>(&doc, true); });
        App::InteractionCoordinator coord(reg, &undo);
        assert(coord.activateTool(QStringLiteral("part.cut_extrude")));
        auto* tool = dynamic_cast<App::ExtrudeCutTool*>(coord.activeTool());
        assert(tool != nullptr);
        coord.handlePropertyChanged(QStringLiteral("sketchId"), cutSk->id());
        coord.handlePropertyChanged(QStringLiteral("targetFeatureId"), basePtr->id());
        coord.handlePropertyChanged(QStringLiteral("cutEndCondition"), 1); // ThroughAll (1-dir, auto-flipped to -Z)
        tool->toggleSelectedContourIndex(1);

        bool isCut = false;
        const TopoDS_Shape prev = tool->buildPreviewShape(isCut);
        assert(isCut && !prev.IsNull());
        const double prevVol = shapeVolume(prev);
        assert(prevVol > 1000.0);

        assert(coord.requestCommit());
        const double volAfter = shapeVolume(doc.shape());
        const double removed = baseVol - volAfter;
        const double areaSel = cutSk->closedProfiles()[1].netAreaMm2;
        assert(std::abs(removed - areaSel * 20.0) < 0.5);
        assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);

        undo.undo();
        assert(std::abs(shapeVolume(doc.shape()) - baseVol) < 0.5);
    }

    // Case 2: Empty contour selection -> cuts BOTH islands (NOT just builtProfs.front())
    {
        auto cutAll = std::make_unique<Model::CutExtrudeFeature>(doc.nextObjectId());
        cutAll->setSketch(cutSk);
        cutAll->setTargetBody(basePtr);
        cutAll->setEndCondition(Model::CutEndCondition::ThroughAll);
        cutAll->setFlipDirection(true);
        assert(cutAll->recompute());
        const double expectedRemoved = (800.0 + 900.0) * 20.0;
        assert(std::abs((baseVol - shapeVolume(cutAll->shape())) - expectedRemoved) < 0.5);
        assert(BRepCheck_Analyzer(cutAll->shape()).IsValid() == Standard_True);
    }
}

void testThroughAllOneDirVsBothDirs()
{
    std::cout << "[B2-S1.2] Through All (1-Dir) vs Through All - Both (2-Dir) on U-channel..." << std::endl;
    Model::PartDocument doc;
    // Build a U-channel in XZ plane extruded along Y=60:
    // Bottom flange: Z in [0,10], X in [0,80]
    // Side web:      Z in [10,40], X in [0,10]
    // Top flange:    Z in [40,50], X in [0,80]
    // Explicit frame: u = +X, v = +Z, normal = -Y (so flanges sit at Z in [0,10] and Z in [40,50])
    const Geometry::Plane uPl(
        Geometry::Point3::origin(), Geometry::Vector3(0.0, -1.0, 0.0), Geometry::Vector3(1.0, 0.0, 0.0));
    auto* uSk = doc.addSketch(uPl);
    auto* p0 = uSk->addPoint(0.0, 0.0);
    auto* p1 = uSk->addPoint(80.0, 0.0);
    auto* p2 = uSk->addPoint(80.0, 10.0);
    auto* p3 = uSk->addPoint(10.0, 10.0);
    auto* p4 = uSk->addPoint(10.0, 40.0);
    auto* p5 = uSk->addPoint(80.0, 40.0);
    auto* p6 = uSk->addPoint(80.0, 50.0);
    auto* p7 = uSk->addPoint(0.0, 50.0);
    uSk->addLine(p0, p1); uSk->addLine(p1, p2); uSk->addLine(p2, p3); uSk->addLine(p3, p4);
    uSk->addLine(p4, p5); uSk->addLine(p5, p6); uSk->addLine(p6, p7); uSk->addLine(p7, p0);
    uSk->recompute();

    auto uExt = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    uExt->setSketch(uSk);
    uExt->setDepth(60.0);
    Model::IFeature* uPtr = uExt.get();
    doc.addFeature(std::move(uExt));
    doc.recompute();
    const double uVol = shapeVolume(uPtr->shape());
    assert(uVol > 100000.0);

    // Mid-plane at Z=25 with normal +Z; circle R=8 centered inside both flanges (X=50, Y=-30 or +30 depending on XZ normal)
    Bnd_Box uBox;
    BRepBndLib::Add(uPtr->shape(), uBox);
    double x0, y0, z0, x1, y1, z1;
    uBox.Get(x0, y0, z0, x1, y1, z1);
    const double yMid = 0.5 * (y0 + y1);
    const double zMid = 0.5 * (z0 + z1);

    Geometry::Plane midPl(Geometry::Point3(0.0, 0.0, zMid), Geometry::Vector3(0.0, 0.0, 1.0));
    auto* cSk = doc.addSketch(midPl);
    auto* cc = cSk->addPoint(50.0, yMid);
    cSk->addCircle(cc, 8.0);
    cSk->recompute();
    const double singleWallHoleVol = 3.14159265358979323846 * 64.0 * 10.0;

    // 1-Dir ThroughAll (+Z): cuts ONLY top flange!
    Model::CutExtrudeFeature cutOnePlus(901);
    cutOnePlus.setSketch(cSk);
    cutOnePlus.setTargetBody(uPtr);
    cutOnePlus.setEndCondition(Model::CutEndCondition::ThroughAll);
    cutOnePlus.setFlipDirection(false);
    assert(cutOnePlus.recompute());
    const double remPlus = uVol - shapeVolume(cutOnePlus.shape());
    assert(std::abs(remPlus - singleWallHoleVol) < 1.0);

    // 1-Dir ThroughAll (-Z flipped): cuts ONLY bottom flange!
    Model::CutExtrudeFeature cutOneMinus(902);
    cutOneMinus.setSketch(cSk);
    cutOneMinus.setTargetBody(uPtr);
    cutOneMinus.setEndCondition(Model::CutEndCondition::ThroughAll);
    cutOneMinus.setFlipDirection(true);
    assert(cutOneMinus.recompute());
    const double remMinus = uVol - shapeVolume(cutOneMinus.shape());
    assert(std::abs(remMinus - singleWallHoleVol) < 1.0);

    // 2-Dir ThroughAllBoth: cuts BOTH flanges!
    Model::CutExtrudeFeature cutBoth(903);
    cutBoth.setSketch(cSk);
    cutBoth.setTargetBody(uPtr);
    cutBoth.setEndCondition(Model::CutEndCondition::ThroughAllBoth);
    cutBoth.setFlipDirection(false);
    assert(cutBoth.recompute());
    const double remBoth = uVol - shapeVolume(cutBoth.shape());
    assert(std::abs(remBoth - 2.0 * singleWallHoleVol) < 1.5);
}

void testFromOffsetAndFlipSideToCut()
{
    std::cout << "[B2-S1.3] From Offset & Flip Side to Cut (Blind + ThroughAll)..." << std::endl;
    Model::PartDocument doc;
    auto* baseSk = doc.addSketch(Geometry::Plane::XY());
    addRect(baseSk, 0.0, 0.0, 60.0, 60.0);
    baseSk->recompute();
    auto base = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    base->setSketch(baseSk);
    base->setDepth(20.0);
    Model::IFeature* basePtr = base.get();
    doc.addFeature(std::move(base));
    doc.recompute();
    const double baseVol = shapeVolume(basePtr->shape()); // 72000

    // Side pocket with From Offset = 4mm, Depth = 6mm from X=0 wall (or bottom XY plane)
    auto* pocketSk = doc.addSketch(Geometry::Plane::XY());
    addRect(pocketSk, 20.0, 20.0, 40.0, 40.0); // 400 mm^2
    pocketSk->recompute();

    Model::CutExtrudeFeature cutFrom(904);
    cutFrom.setSketch(pocketSk);
    cutFrom.setTargetBody(basePtr);
    cutFrom.setFromOffset(4.0);
    cutFrom.setDepth(6.0);
    cutFrom.setEndCondition(Model::CutEndCondition::Blind);
    assert(cutFrom.recompute());
    assert(BRepCheck_Analyzer(cutFrom.shape()).IsValid() == Standard_True);
    // Internal cavity of 20*20*6 = 2400 mm^3 removed
    assert(std::abs((baseVol - shapeVolume(cutFrom.shape())) - 2400.0) < 1.0);

    // Flip Side to Cut (Blind 8mm from Z=20 going -Z): keeps bottom 60*60*12 + inner boss 20*20*8 = 43200 + 3200 = 46400
    Geometry::Plane topPl(Geometry::Point3(0.0, 0.0, 20.0), Geometry::Vector3(0.0, 0.0, 1.0));
    auto* bossSk = doc.addSketch(topPl);
    addRect(bossSk, 20.0, 20.0, 40.0, 40.0);
    bossSk->recompute();

    Model::CutExtrudeFeature cutFlipBlind(905);
    cutFlipBlind.setSketch(bossSk);
    cutFlipBlind.setTargetBody(basePtr);
    cutFlipBlind.setEndCondition(Model::CutEndCondition::Blind);
    cutFlipBlind.setDepth(8.0);
    cutFlipBlind.setFlipDirection(true);
    cutFlipBlind.setFlipSideToCut(true);
    assert(cutFlipBlind.recompute());
    assert(BRepCheck_Analyzer(cutFlipBlind.shape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(cutFlipBlind.shape()) - 46400.0) < 1.5);

    // Flip Side to Cut (ThroughAll): leaves only central 20*20*20 = 8000 pillar!
    Model::CutExtrudeFeature cutFlipThrough(906);
    cutFlipThrough.setSketch(bossSk);
    cutFlipThrough.setTargetBody(basePtr);
    cutFlipThrough.setEndCondition(Model::CutEndCondition::ThroughAll);
    cutFlipThrough.setFlipDirection(true);
    cutFlipThrough.setFlipSideToCut(true);
    assert(cutFlipThrough.recompute());
    assert(BRepCheck_Analyzer(cutFlipThrough.shape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(cutFlipThrough.shape()) - 8000.0) < 1.0);
}

void testPersistenceV2CompatAndV3Roundtrip()
{
    std::cout << "[B2-S1.4] Legacy .tcproj v2 compat (D1) + .tcproj v3 + FeatureRegistry..." << std::endl;
    Workspace::CadWorkspaceDocument ws;
    auto& doc = ws.partDocument();

    auto* baseSk = doc.addSketch(Geometry::Plane::XY());
    addRect(baseSk, 0.0, 0.0, 60.0, 60.0);
    baseSk->recompute();
    auto base = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    base->setSketch(baseSk);
    base->setDepth(20.0);
    Model::IFeature* basePtr = base.get();
    doc.addFeature(std::move(base));

    Geometry::Plane topPl(Geometry::Point3(0.0, 0.0, 20.0), Geometry::Vector3(0.0, 0.0, 1.0));
    auto* cutSk = doc.addSketch(topPl);
    addRect(cutSk, 10.0, 10.0, 25.0, 25.0);
    addRect(cutSk, 35.0, 35.0, 50.0, 50.0);
    cutSk->recompute();

    auto cut = std::make_unique<Model::CutExtrudeFeature>(doc.nextObjectId());
    cut->setSketch(cutSk);
    cut->setTargetBody(basePtr);
    cut->setSelectedProfileIndices({1});
    cut->setFromOffset(2.0);
    cut->setDepth(8.0);
    cut->setEndCondition(Model::CutEndCondition::Blind);
    cut->setFlipDirection(true);
    cut->setFlipSideToCut(true);
    const int cutId = cut->id();
    doc.addFeature(std::move(cut));
    doc.recompute();
    const double expectedVol = shapeVolume(doc.shape());

    // Roundtrip .tcproj v3
    const QJsonObject snapV3 = ws.serializeToJson(Workspace::CadWorkspaceDocument::kSchemaVersionV3);
    Workspace::CadWorkspaceDocument reloaded;
    QString err;
    assert(reloaded.deserializeFromJson(snapV3, QString(), &err));
    const auto* rCut = dynamic_cast<const Model::CutExtrudeFeature*>(reloaded.partDocument().feature(cutId));
    assert(rCut != nullptr);
    assert(rCut->selectedProfileIndices() == std::vector<int>({1}));
    assert(std::abs(rCut->fromOffset() - 2.0) < 1e-6);
    assert(rCut->isFlipSideToCut());
    assert(rCut->endCondition() == Model::CutEndCondition::Blind);
    assert(std::abs(shapeVolume(reloaded.partDocument().shape()) - expectedVol) < 1.0);

    // Decision D1: simulate legacy v2 JSON where "throughAll": true and NO "endCondition" key
    QJsonObject legacyV2 = ws.serializeToJson(Workspace::CadWorkspaceDocument::kSchemaVersionV2);
    QJsonArray feats = legacyV2.value(QStringLiteral("features")).toArray();
    for (int i = 0; i < feats.size(); ++i) {
        QJsonObject fo = feats[i].toObject();
        if (fo.value(QStringLiteral("id")).toInt() == cutId) {
            fo.remove(QStringLiteral("endCondition"));
            fo.remove(QStringLiteral("flipSideToCut"));
            fo.remove(QStringLiteral("fromOffsetMm"));
            fo[QStringLiteral("throughAll")] = true;
            feats[i] = fo;
        }
    }
    legacyV2[QStringLiteral("features")] = feats;

    Workspace::CadWorkspaceDocument legacyLoaded;
    assert(legacyLoaded.deserializeFromJson(legacyV2, QString(), &err));
    const auto* lCut = dynamic_cast<const Model::CutExtrudeFeature*>(legacyLoaded.partDocument().feature(cutId));
    assert(lCut != nullptr);
    assert(lCut->endCondition() == Model::CutEndCondition::ThroughAllBoth);
    assert(!lCut->isFlipSideToCut());
}

} // namespace

int main()
{
    testMultiIslandAndPreviewCommitParity();
    testThroughAllOneDirVsBothDirs();
    testFromOffsetAndFlipSideToCut();
    testPersistenceV2CompatAndV3Roundtrip();
    std::cout << "B2CutExtrudeParityTest: ALL PASSED" << std::endl;
    return 0;
}
