// tests/Unit/test_stage0_core_foundation.cpp
#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/TubeCore/TubeFrameCodec.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>
#include <solid/ExtrudeCutTool.h>
#include <solid/RevolveTool.h>
#include <solid/SolidToolHelpers.h>
#include <solid/SweepLoftTools.h>
#include <tube/TubeEndCapTool.h>
#include <tube/TubeFabTools.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <GProp_GProps.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>

#include <QByteArray>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUndoStack>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

namespace {

using namespace TubeCAD;

double shapeVolume(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return std::abs(props.Mass());
}

Model::Sketch* addBoxSketch(Model::PartDocument& doc, double x0, double y0, double w, double h,
                            const Geometry::Plane& pl = Geometry::Plane::XY())
{
    auto* sk = doc.addSketch(pl);
    auto* p1 = sk->addPoint(x0, y0);
    auto* p2 = sk->addPoint(x0 + w, y0);
    auto* p3 = sk->addPoint(x0 + w, y0 + h);
    auto* p4 = sk->addPoint(x0, y0 + h);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p4);
    sk->addLine(p4, p1);
    assert(sk->recompute());
    assert(sk->isClosed());
    return sk;
}

// === Suite 1 (M-CORE-01 / G-03): Deterministic DAG, Diamond Topo Sort, Rollback & Undo Body IDs ===
void testDeterministicDagAndBodyIds()
{
    std::cout << "[M-CORE-01] Testing deterministic DependencyGraph & BodyRegistry ordering..." << std::endl;
    Model::PartDocument doc;
    auto* sk1 = addBoxSketch(doc, 0.0, 0.0, 10.0, 10.0);
    auto* sk2 = addBoxSketch(doc, 50.0, 0.0, 20.0, 20.0);
    auto* sk3 = addBoxSketch(doc, 120.0, 0.0, 5.0, 5.0);

    auto ext1 = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext1->setSketch(sk1);
    ext1->setDepth(10.0);
    const int ext1Id = ext1->id();
    doc.addFeature(std::move(ext1));

    auto ext2 = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext2->setSketch(sk2);
    ext2->setDepth(20.0);
    const int ext2Id = ext2->id();
    doc.addFeature(std::move(ext2));
    doc.recompute();

    assert(doc.bodyRegistry().activeCount() == 2);
    assert(doc.bodyRegistry().activeBodies()[0].sourceFeatureId == ext1Id);
    assert(doc.bodyRegistry().activeBodies()[1].sourceFeatureId == ext2Id);

    // Detach Extrude1 (index 0) and restore at index 0 -> Body #1 and Body #2 MUST NOT swap!
    auto detached = doc.detachFeatureForUndo(ext1Id);
    assert(detached.feature != nullptr);
    assert(doc.restoreDetachedFeature(std::move(detached)));
    assert(doc.bodyRegistry().activeCount() == 2);
    assert(doc.bodyRegistry().activeBodies()[0].sourceFeatureId == ext1Id);
    assert(doc.bodyRegistry().activeBodies()[1].sourceFeatureId == ext2Id);

    // Roll back to index 1 (between Extrude1 and Extrude2), insert Extrude3 (high ID = 99), roll to end:
    // Timeline order is [Extrude1, Extrude3, Extrude2] -> Body IDs must be [ext1Id->#1, ext3Id->#2, ext2Id->#3]!
    doc.setRollbackIndex(1);
    auto ext3 = std::make_unique<Model::ExtrudeFeature>(99);
    ext3->setSketch(sk3);
    ext3->setDepth(5.0);
    const int ext3Id = ext3->id();
    doc.addFeature(std::move(ext3));
    doc.setRollbackIndex(-1);

    assert(doc.bodyRegistry().activeCount() == 3);
    assert(doc.bodyRegistry().activeBodies()[0].sourceFeatureId == ext1Id);
    assert(doc.bodyRegistry().activeBodies()[1].sourceFeatureId == ext3Id);
    assert(doc.bodyRegistry().activeBodies()[2].sourceFeatureId == ext2Id);

    // Direct DependencyGraph diamond priority-queue tie-break verification
    Parametric::DependencyGraph dag;
    struct DummyNode : Parametric::IParametricObject {
        int m_id; bool m_dirty = true; std::vector<int> m_deps;
        DummyNode(int id, std::vector<int> deps) : m_id(id), m_deps(std::move(deps)) {}
        int id() const override { return m_id; }
        QString name() const override { return QString::number(m_id); }
        void setName(const QString&) override {}
        QString typeName() const override { return QStringLiteral("Dummy"); }
        bool isDirty() const override { return m_dirty; }
        void setDirty(bool d) override { m_dirty = d; }
        bool isValid() const override { return true; }
        QString errorMessage() const override { return {}; }
        bool recompute() override { m_dirty = false; return true; }
        std::vector<int> dependencies() const override { return m_deps; }
    };
    DummyNode n10(10, {}), n20(20, {10}), n30(30, {10}), n40(40, {30, 20});
    dag.addObject(&n40); dag.addObject(&n30); dag.addObject(&n20); dag.addObject(&n10);
    dag.syncTimelineOrder({10, 30, 20, 40});
    const auto order = dag.recomputeOrder();
    assert((order == std::vector<int>{10, 30, 20, 40})); // rank of 30 strictly before 20!
}

// === Suite 2 (M-CORE-02 / G-07): Real Detach Undo Across All Solid & Tube QUndoCommands ===
void testRealDetachUndoNoSuppressedEvictionBug()
{
    std::cout << "[M-CORE-02] Testing real detach Undo (QUndoStack eviction safety & compound/tube commands)..." << std::endl;
    Model::PartDocument doc;
    QUndoStack undoStack;
    undoStack.setUndoLimit(4);

    // 1. AddSolidFeatureCommand: user-suppressed feature MUST survive QUndoStack eviction!
    auto* sk1 = addBoxSketch(doc, 0.0, 0.0, 15.0, 15.0);
    auto ext1 = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext1->setSketch(sk1);
    ext1->setDepth(10.0);
    const int ext1Id = ext1->id();
    undoStack.push(new App::AddSolidFeatureCommand(&doc, std::move(ext1), QStringLiteral("Extrude 1")));
    doc.feature(ext1Id)->setSuppressed(true);
    doc.recompute();

    for (int i = 0; i < 5; ++i) {
        auto* ski = addBoxSketch(doc, 40.0 * (i + 1), 0.0, 8.0, 8.0);
        auto exti = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        exti->setSketch(ski);
        exti->setDepth(5.0);
        undoStack.push(new App::AddSolidFeatureCommand(&doc, std::move(exti), QStringLiteral("Extrude extra")));
    }
    assert(doc.feature(ext1Id) != nullptr && doc.feature(ext1Id)->isSuppressed());
    assert(doc.featureCount() == 6);
    undoStack.undo();
    assert(doc.featureCount() == 5); // immediate detach, zero ghost!
    undoStack.redo();
    assert(doc.featureCount() == 6);

    // 2. AddCutCompoundFeatureCommand (SweepTool in Cut mode)
    Model::PartDocument sweepDoc;
    QUndoStack sweepUndo;
    sweepUndo.setUndoLimit(3);
    auto* baseSk = addBoxSketch(sweepDoc, -20.0, -20.0, 40.0, 40.0);
    auto baseExt = std::make_unique<Model::ExtrudeFeature>(sweepDoc.nextObjectId());
    baseExt->setSketch(baseSk);
    baseExt->setDepth(30.0);
    sweepDoc.addFeature(std::move(baseExt));
    sweepDoc.recompute();
    const double baseVol = shapeVolume(sweepDoc.shape());

    auto* profSk = sweepDoc.addSketch(Geometry::Plane({0.0, 0.0, -5.0}, {0.0, 0.0, 1.0}));
    profSk->addCircle(profSk->addPoint(0.0, 0.0), 4.0);
    assert(profSk->recompute());
    auto* pathSk = sweepDoc.addSketch(Geometry::Plane({0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}));
    pathSk->addLine(pathSk->addPoint(-5.0, 0.0), pathSk->addPoint(35.0, 0.0)); // u = +Z from -5 to +35!
    assert(pathSk->recompute());

    App::SweepTool sweepTool(&sweepDoc);
    App::ToolContext dummyCtx;
    sweepTool.onActivate(dummyCtx);
    sweepTool.onPropertyChanged(QStringLiteral("profileSketchId"), profSk->id());
    sweepTool.onPropertyChanged(QStringLiteral("pathSketchId"), pathSk->id());
    sweepTool.onPropertyChanged(QStringLiteral("isCut"), true);
    auto sweepCmd = sweepTool.commit();
    assert(sweepCmd != nullptr);
    sweepUndo.push(sweepCmd.release());
    assert(sweepDoc.featureCount() == 3);
    const double cutVol = shapeVolume(sweepDoc.shape());
    assert(cutVol < baseVol - 1000.0);

    sweepUndo.undo();
    assert(sweepDoc.featureCount() == 1); // both SweepFeature & BooleanFeature detached cleanly!
    assert(std::abs(shapeVolume(sweepDoc.shape()) - baseVol) <= 1e-2);
    sweepUndo.redo();
    assert(sweepDoc.featureCount() == 3);
    assert(std::abs(shapeVolume(sweepDoc.shape()) - cutVol) <= 1e-2);

    // User suppresses the Sweep BooleanCut, then evicts AddCutCompoundFeatureCommand -> must survive!
    const int boolCutId = sweepDoc.features().back()->id();
    sweepDoc.feature(boolCutId)->setSuppressed(true);
    sweepDoc.recompute();
    for (int i = 0; i < 4; ++i) {
        auto* dSk = addBoxSketch(sweepDoc, 100.0 + i * 20.0, 0.0, 5.0, 5.0);
        auto dExt = std::make_unique<Model::ExtrudeFeature>(sweepDoc.nextObjectId());
        dExt->setSketch(dSk);
        dExt->setDepth(5.0);
        sweepUndo.push(new App::AddSolidFeatureCommand(&sweepDoc, std::move(dExt), QStringLiteral("Evict")));
    }
    assert(sweepDoc.feature(boolCutId) != nullptr && sweepDoc.feature(boolCutId)->isSuppressed());

    // 3. TubeEndCapTool (CommitEndCapCommand) & CornerGussetTool (CommitCornerGussetCommand)
    Model::PartDocument tubeDoc;
    QUndoStack tubeUndo;
    tubeUndo.setUndoLimit(3);
    auto session = std::make_shared<App::TubeToolSession>();
    session->partDocument = &tubeDoc;
    TubeCore::CutWeldMemberSpec cwA;
    cwA.name = QStringLiteral("TubeA"); cwA.outerDiameterMm = 48.3; cwA.wallThicknessMm = 3.2;
    cwA.startPoint = Eigen::Vector3d(0.0, 0.0, 0.0); cwA.endPoint = Eigen::Vector3d(300.0, 0.0, 0.0);
    const int idA = session->assembly.addCutWeldMember(cwA);
    TubeCore::CutWeldMemberSpec cwB = cwA;
    cwB.name = QStringLiteral("TubeB"); cwB.endPoint = Eigen::Vector3d(0.0, 300.0, 0.0);
    const int idB = session->assembly.addCutWeldMember(cwB);
    assert(idA > 0 && idB > 0);

    App::TubeEndCapTool capTool(session);
    capTool.onActivate(dummyCtx);
    capTool.onPropertyChanged(QStringLiteral("endChoice"), 2); // Both Ends -> 2 cap features
    auto capCmd = capTool.commit();
    assert(capCmd != nullptr);
    tubeUndo.push(capCmd.release());
    assert(tubeDoc.featureCount() == 2);
    tubeUndo.undo();
    assert(tubeDoc.featureCount() == 0); // zero ghost caps!
    tubeUndo.redo();
    assert(tubeDoc.featureCount() == 2);
    const int firstCapId = tubeDoc.features().front()->id();
    tubeDoc.feature(firstCapId)->setSuppressed(true);

    App::CornerGussetTool gussetTool(session);
    gussetTool.onActivate(dummyCtx);
    gussetTool.onPropertyChanged(QStringLiteral("addTabAndSlot"), true);
    auto gussetCmd = gussetTool.commit();
    assert(gussetCmd != nullptr);
    tubeUndo.push(gussetCmd.release());
    assert(tubeDoc.featureCount() == 3);
    assert(session->assembly.member(idA)->hasNotch);
    tubeUndo.undo();
    assert(tubeDoc.featureCount() == 2);
    assert(!session->assembly.member(idA)->hasNotch); // tube slot cleanly reverted!
    tubeUndo.redo();
    assert(tubeDoc.featureCount() == 3 && session->assembly.member(idA)->hasNotch);

    // Evict capCmd -> suppressed firstCapId MUST survive!
    for (int i = 0; i < 4; ++i) {
        auto* dSk = addBoxSketch(tubeDoc, 200.0 + i * 20.0, 200.0, 5.0, 5.0);
        auto dExt = std::make_unique<Model::ExtrudeFeature>(tubeDoc.nextObjectId());
        dExt->setSketch(dSk);
        dExt->setDepth(5.0);
        tubeUndo.push(new App::AddSolidFeatureCommand(&tubeDoc, std::move(dExt), QStringLiteral("EvictTube")));
    }
    assert(tubeDoc.feature(firstCapId) != nullptr && tubeDoc.feature(firstCapId)->isSuppressed());
}

// === Suite 3 (M-CORE-03 / G-02): Suppressed, Rollback, Selective EdgeRefs, SketchLine Revolve, UpToBody & Multi-Contour UpToStl ===
void testFeatureCodecAndHistoryRoundTrip()
{
    std::cout << "[M-CORE-03a] Testing suppressed, rollbackIndex, Chamfer/Fillet, parametric Revolve, UpToBody & 2-contour UpToStl..." << std::endl;
    QTemporaryDir tempDir;
    assert(tempDir.isValid());

    // Part A: Multi-contour Extrude UpToStl (regression test for loop break bug!)
    {
        std::vector<float> verts = {
            -50.0f, -50.0f, 30.0f,  150.0f, -50.0f, 30.0f,  150.0f, 150.0f, 30.0f,
            -50.0f, -50.0f, 30.0f,  150.0f, 150.0f, 30.0f,  -50.0f, 150.0f, 30.0f
        };
        std::vector<float> norms = {0.0f, 0.0f, -1.0f, 0.0f, 0.0f, -1.0f};
        auto rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(norms));
        auto bvh = Scan::ScanBvh::build(rawMesh);

        Model::PartDocument stlDoc;
        auto* twoBoxSk = stlDoc.addSketch(Geometry::Plane::XY());
        auto addRect = [&](double x0, double y0) {
            auto* p1 = twoBoxSk->addPoint(x0, y0); auto* p2 = twoBoxSk->addPoint(x0 + 10.0, y0);
            auto* p3 = twoBoxSk->addPoint(x0 + 10.0, y0 + 10.0); auto* p4 = twoBoxSk->addPoint(x0, y0 + 10.0);
            twoBoxSk->addLine(p1, p2); twoBoxSk->addLine(p2, p3);
            twoBoxSk->addLine(p3, p4); twoBoxSk->addLine(p4, p1);
        };
        addRect(0.0, 0.0);
        addRect(30.0, 0.0); // 2 disjoint closed contours!
        assert(twoBoxSk->recompute());

        Model::StlExtrudeTarget target;
        target.rawMesh = rawMesh;
        target.bvh = bvh;

        auto upStl = std::make_unique<Model::ExtrudeFeature>(stlDoc.nextObjectId());
        upStl->setSketch(twoBoxSk);
        upStl->setDirectionMode(Model::ExtrudeDirection::UpToStl);
        upStl->setStlTarget(target);
        stlDoc.addFeature(std::move(upStl));
        stlDoc.recompute();
        // BOTH 10x10 contours must extrude to Z=30 -> 2 * 10 * 10 * 30 = 6000 mm^3 (NOT 3000!)
        assert(std::abs(shapeVolume(stlDoc.shape()) - 6000.0) <= 2.0);
    }

    // Part B: Full .tcproj round-trip (Extrude FromOffset + Selective Fillet + Selective Asymmetric FlipFaces Chamfer
    //         + Multi-point HoleWizard + Suppressed CutExtrude + UpToBody Extrude + Parametric SketchLine Revolve + Rollback)
    Model::PartDocument doc;
    auto* skBase = addBoxSketch(doc, 0.0, 0.0, 40.0, 30.0);
    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(skBase);
    ext->setDepth(20.0);
    ext->setFromOffset(5.0);
    const int extId = ext->id();
    Model::IFeature* extRaw = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();

    TopTools_IndexedMapOfShape edgeMap;
    TopExp::MapShapes(extRaw->shape(), TopAbs_EDGE, edgeMap);
    assert(edgeMap.Extent() == 12);
    const Model::TopoRef filEdgeRef = Model::SolidEdgeSelector::captureEdgeRef(1, extId, TopoDS::Edge(edgeMap(1)));

    auto fil = std::make_unique<Model::FilletFeature>(doc.nextObjectId());
    fil->setBaseFeature(extRaw);
    fil->setRadius(2.5);
    fil->setFilletAllEdges(false);
    fil->setTangentPropagation(false);
    fil->setEdgeRefs({filEdgeRef});
    const int filId = fil->id();
    Model::IFeature* filRaw = fil.get();
    doc.addFeature(std::move(fil));
    doc.recompute();

    // Selective 1-edge asymmetric Chamfer with flipFaces = true on an unfilleted edge
    TopTools_IndexedMapOfShape filEdges;
    TopExp::MapShapes(filRaw->shape(), TopAbs_EDGE, filEdges);
    Model::TopoRef chEdgeRef;
    for (int i = 1; i <= filEdges.Extent(); ++i) {
        const auto cand = Model::SolidEdgeSelector::captureEdgeRef(1, filId, TopoDS::Edge(filEdges(i)));
        if (std::abs(cand.areaOrLength - 40.0) <= 0.1 && cand.centroid[2] > 24.0) { chEdgeRef = cand; break; }
    }
    assert(chEdgeRef.areaOrLength > 10.0);

    auto ch = std::make_unique<Model::ChamferFeature>(doc.nextObjectId());
    ch->setBaseFeature(filRaw);
    ch->setDistance(1.5);
    ch->setDistance2(3.5);
    ch->setChamferAllEdges(false);
    ch->setTangentPropagation(false);
    ch->setFlipFaces(true);
    ch->setEdgeRefs({chEdgeRef});
    const int chId = ch->id();
    Model::IFeature* chRaw = ch.get();
    doc.addFeature(std::move(ch));
    doc.recompute();
    const double volAfterChamfer = shapeVolume(doc.shape());

    // Multi-point HoleWizard + Suppressed CutExtrude
    auto hole = std::make_unique<Model::HoleWizardFeature>(doc.nextObjectId());
    hole->setTargetBody(chRaw);
    hole->setBoltSize(QStringLiteral("M8"));
    hole->setEntryPoints({Eigen::Vector3d(12.0, 15.0, 25.0), Eigen::Vector3d(28.0, 15.0, 25.0)});
    hole->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
    hole->setThroughAll(true);
    const int holeId = hole->id();
    Model::IFeature* holeRaw = hole.get();
    doc.addFeature(std::move(hole));

    auto* skSupCut = addBoxSketch(doc, 15.0, 10.0, 6.0, 6.0);
    auto supCut = std::make_unique<Model::CutExtrudeFeature>(doc.nextObjectId());
    supCut->setSketch(skSupCut);
    supCut->setTargetBody(holeRaw);
    supCut->setThroughAll(true);
    supCut->setSuppressed(true);
    const int supCutId = supCut->id();
    doc.addFeature(std::move(supCut));

    // Extrude UpToBody with inline B-Rep stopper box at Z in [40, 50] + selectedProfileIndices={1}
    auto* skMulti = doc.addSketch(Geometry::Plane::XY());
    skMulti->addCircle(skMulti->addPoint(80.0, 10.0), 4.0);
    skMulti->addCircle(skMulti->addPoint(110.0, 10.0), 5.0);
    assert(skMulti->recompute());
    TopoDS_Shape stopperBox = BRepPrimAPI_MakeBox(gp_Pnt(65.0, -10.0, 40.0), gp_Pnt(130.0, 30.0, 50.0)).Shape();
    auto upBodyExt = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    upBodyExt->setSketch(skMulti);
    upBodyExt->setSelectedProfileIndices({1}); // select ONLY the R=5 circle at (110,10)!
    upBodyExt->setDirectionMode(Model::ExtrudeDirection::UpToBody);
    upBodyExt->setUpToBodyShape(stopperBox);
    const int upBodyId = upBodyExt->id();
    doc.addFeature(std::move(upBodyExt));

    // Parametric SketchLine Revolve: circle R=3 at (220, 0) revolved 360 deg around construction SketchLine at X = 200 -> major R = 20!
    auto* revSk = doc.addSketch(Geometry::Plane::XY());
    auto* axP1 = revSk->addPoint(200.0, -20.0);
    auto* axP2 = revSk->addPoint(200.0, 20.0);
    auto* axLine = revSk->addLine(axP1, axP2);
    axLine->setConstruction(true);
    revSk->addCircle(revSk->addPoint(220.0, 0.0), 3.0);
    assert(revSk->recompute());
    const int revSkId = revSk->id();
    const int axP1Id = axP1->id();
    const int axP2Id = axP2->id();

    auto rev = std::make_unique<Model::RevolveFeature>(doc.nextObjectId());
    rev->setSketch(revSk);
    rev->setAngle(360.0);
    rev->useSketchLineAxis(axLine->id());
    const int revId = rev->id();
    doc.addFeature(std::move(rev));
    doc.recompute();

    const double fullEndVolume = shapeVolume(doc.shape());
    doc.setRollbackIndex(3); // Active: Extrude + Fillet + Chamfer
    assert(std::abs(shapeVolume(doc.shape()) - volAfterChamfer) <= 1e-3);

    const QString path = tempDir.filePath(QStringLiteral("stage0_full_features.tcproj"));
    QString err;
    assert(Model::ProjectSerializerV2::saveToFile(doc, {}, path, &err));

    Model::PartDocument reloaded;
    Model::ProjectMetadataV2 reloadedMeta;
    assert(Model::ProjectSerializerV2::loadFromFile(reloaded, reloadedMeta, path, &err));

    assert(reloaded.featureCount() == 7);
    assert(reloaded.rollbackIndex() == 3);
    assert(reloaded.feature(supCutId)->isSuppressed());
    assert(std::abs(shapeVolume(reloaded.shape()) - volAfterChamfer) <= 1e-3);

    auto* relCh = dynamic_cast<Model::ChamferFeature*>(reloaded.feature(chId));
    assert(relCh != nullptr && !relCh->isChamferAllEdges() && !relCh->isTangentPropagation());
    assert(relCh->isFlipFaces() && relCh->hasExplicitDistance2() && relCh->edgeRefs().size() == 1);

    reloaded.setRollbackIndex(-1);
    assert(std::abs(shapeVolume(reloaded.shape()) - fullEndVolume) <= 1e-2);

    auto* relUpBody = dynamic_cast<Model::ExtrudeFeature*>(reloaded.feature(upBodyId));
    assert(relUpBody != nullptr && relUpBody->selectedProfileIndices() == std::vector<int>{1});
    // ClosedProfileFinder orders profiles descending by area: [0]=R5, [1]=R4 -> pi * 16 * 40!
    assert(std::abs(shapeVolume(relUpBody->shape()) - (M_PI * 16.0 * 40.0)) <= 0.5);

    auto* relHole = dynamic_cast<Model::HoleWizardFeature*>(reloaded.feature(holeId));
    assert(relHole != nullptr && relHole->entryPoints().size() == 2);

    // Move SketchLine axis from X=200 to X=190 in reloaded doc -> major R increases from 20 to 30 parametrically!
    auto* relRevSk = reloaded.sketch(revSkId);
    auto* relRev = dynamic_cast<Model::RevolveFeature*>(reloaded.feature(revId));
    assert(relRevSk != nullptr && relRev != nullptr && relRev->usesSketchLineAxis());
    const double torusR20 = 2.0 * M_PI * M_PI * 20.0 * 9.0;
    const double torusR30 = 2.0 * M_PI * M_PI * 30.0 * 9.0;
    assert(std::abs(shapeVolume(relRev->shape()) - torusR20) <= 0.5);
    dynamic_cast<Model::SketchPoint*>(relRevSk->entity(axP1Id))->setPosition(190.0, -20.0);
    dynamic_cast<Model::SketchPoint*>(relRevSk->entity(axP2Id))->setPosition(190.0, 20.0);
    assert(relRevSk->recompute());
    relRev->setDirty(true);
    reloaded.recompute();
    assert(std::abs(shapeVolume(relRev->shape()) - torusR30) <= 0.5);
}

// === Suite 4 (M-CORE-03 / G-01): TubeFrameAssembly (Bent + Notched CutWeld) & ScanSessionState Round-Trip ===
void testTubeFrameAndScanSessionCodecRoundTrip()
{
    std::cout << "[M-CORE-03b] Testing TubeFrameCodec (notched solids) & ProjectScanStateV2 round-trip..." << std::endl;
    QTemporaryDir tempDir;
    assert(tempDir.isValid());

    TubeCore::TubeFrameAssembly assembly;
    TubeCore::BentTubeSpec bent;
    bent.name = QStringLiteral("MainHoop");
    bent.role = TubeCore::TubeRole::MainHoop;
    bent.dieId = QStringLiteral("DIE_48x150");
    bent.outerDiameterMm = 48.3;
    bent.wallThicknessMm = 3.2;
    bent.clrMm = 150.0;
    bent.piPoints = {
        Eigen::Vector3d(0.0, 0.0, 0.0),
        Eigen::Vector3d(0.0, 0.0, 500.0),
        Eigen::Vector3d(400.0, 0.0, 500.0),
        Eigen::Vector3d(400.0, 0.0, 0.0)
    };
    const int bentId = assembly.addBentTube(bent);
    assert(bentId > 0);
    const size_t origYbcCount = assembly.ybcTableForMember(bentId).size();
    assert(origYbcCount == 2);

    TubeCore::CutWeldMemberSpec brace;
    brace.name = QStringLiteral("CrossBrace");
    brace.role = TubeCore::TubeRole::CrossBar;
    brace.outerDiameterMm = 42.4;
    brace.wallThicknessMm = 2.6;
    brace.startPoint = Eigen::Vector3d(0.0, 0.0, 250.0);
    brace.endPoint = Eigen::Vector3d(250.0, 0.0, 250.0);
    const int braceId = assembly.addCutWeldMember(brace);
    assert(braceId > 0);

    TubeCore::NotchRequest nReq;
    nReq.branchId = braceId;
    nReq.headerId = bentId;
    nReq.type = TubeCore::NotchType::Cope;
    nReq.wallMode = TubeCore::LaserWallMode::InnerDiameter;
    const auto nRes = TubeCore::TubeNotchEngine::applyNotch(assembly, nReq);
    assert(nRes.success && !nRes.notchedShape.IsNull());
    assert(assembly.setNotchedShape(braceId, nRes.notchedShape));
    const double notchedVol = shapeVolume(assembly.member(braceId)->activeShape());

    Model::ProjectMetadataV2 meta;
    meta.tubeFrameData = TubeCore::TubeFrameCodec::serializeAssembly(assembly, {bentId});

    meta.scanState.hasState = true;
    meta.scanState.transform.scale = 25.4;
    const double c = std::cos(M_PI / 6.0), s = std::sin(M_PI / 6.0);
    meta.scanState.transform.alignmentMatrix <<
         c, -s, 0.0, 120.5,
         s,  c, 0.0, -45.25,
        0.0, 0.0, 1.0,  88.0,
        0.0, 0.0, 0.0,   1.0;
    meta.scanState.cropActive = true;
    meta.scanState.cropBox.valid = true;
    meta.scanState.cropBox.min[0] = -50.0f; meta.scanState.cropBox.min[1] = -60.0f; meta.scanState.cropBox.min[2] = 0.0f;
    meta.scanState.cropBox.max[0] = 250.0f; meta.scanState.cropBox.max[1] = 180.0f; meta.scanState.cropBox.max[2] = 300.0f;
    meta.scanState.hiddenTriangleFlags.assign(10000, 0U);
    for (size_t i = 17; i < 10000; i += 23) meta.scanState.hiddenTriangleFlags[i] = 1U;
    meta.scanState.hiddenIslandCount = 7;
    meta.scanState.hiddenTriangleCount = 434;
    meta.scanState.liveSectionActive = true;
    meta.scanState.liveSectionAutoClip = true;
    meta.scanState.liveSectionOrigin = Eigen::Vector3d(10.0, 20.0, 30.0);
    meta.scanState.liveSectionNormal = Eigen::Vector3d(0.0, 0.6, 0.8);
    meta.scanState.datumPoints = {
        {QStringLiteral("SuspensionPick_FL"), Eigen::Vector3d(125.4, -310.2, 85.0), true},
        {QStringLiteral("ShockTower_FR"), Eigen::Vector3d(125.4, 310.2, 420.5), false}
    };
    meta.scanState.datumAxes = {
        {QStringLiteral("KingpinAxis_L"), Eigen::Vector3d(120.0, -300.0, 50.0), Eigen::Vector3d(135.0, -290.0, 450.0), true},
        {QStringLiteral("RearAxleCenter"), Eigen::Vector3d(-900.0, -400.0, 100.0), Eigen::Vector3d(-900.0, 400.0, 100.0), false}
    };

    Model::PartDocument doc;
    const QString path = tempDir.filePath(QStringLiteral("stage0_tube_scan.tcproj"));
    QString err;
    assert(Model::ProjectSerializerV2::saveToFile(doc, meta, path, &err));

    Model::PartDocument relDoc;
    Model::ProjectMetadataV2 relMeta;
    assert(Model::ProjectSerializerV2::loadFromFile(relDoc, relMeta, path, &err));

    TubeCore::TubeFrameAssembly relAsm;
    std::vector<int> relHidden;
    assert(TubeCore::TubeFrameCodec::deserializeAssembly(relMeta.tubeFrameData, relAsm, &relHidden, &err));
    assert(relAsm.members().size() == 2);
    assert(relHidden == std::vector<int>{bentId});
    assert(relAsm.ybcTableForMember(bentId).size() == origYbcCount);
    assert(relAsm.ybcTableForMember(braceId).empty()); // DEC-SC-004!
    assert(relAsm.member(braceId)->hasNotch);
    assert(BRepCheck_Analyzer(relAsm.member(braceId)->activeShape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(relAsm.member(braceId)->activeShape()) - notchedVol) <= 1e-3);

    const auto& rs = relMeta.scanState;
    assert(rs.hasState && std::abs(rs.transform.scale - 25.4) <= 1e-12);
    assert((rs.transform.alignmentMatrix - meta.scanState.transform.alignmentMatrix).norm() <= 1e-12);
    assert(rs.cropActive && rs.cropBox.valid && std::abs(rs.cropBox.max[2] - 300.0f) <= 1e-4f);
    assert(rs.hiddenTriangleFlags == meta.scanState.hiddenTriangleFlags);
    assert(rs.hiddenIslandCount == 7ULL && rs.hiddenTriangleCount == 434ULL);
    assert(rs.liveSectionActive && rs.liveSectionAutoClip);
    assert((rs.liveSectionOrigin - meta.scanState.liveSectionOrigin).norm() <= 1e-12);
    assert((rs.liveSectionNormal - meta.scanState.liveSectionNormal).norm() <= 1e-12);
    assert(rs.datumPoints.size() == 2 && !rs.datumPoints[1].visible);
    assert(rs.datumAxes.size() == 2 && !rs.datumAxes[1].visible);
}

// === Suite 5: Adversarial Corruption, Zip-Bomb, Singular Matrix & DEC-SC-004 Transactional Rollback ===
void testAdversarialCorruptionAndBoundaryGuards()
{
    std::cout << "[M-CORE-03c] Testing adversarial corruption, zip-bomb & DEC-SC-004 transactional guards..." << std::endl;
    Model::PartDocument liveDoc;
    auto* sk = addBoxSketch(liveDoc, 0.0, 0.0, 12.0, 12.0);
    auto ext = std::make_unique<Model::ExtrudeFeature>(liveDoc.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(10.0);
    liveDoc.addFeature(std::move(ext));
    liveDoc.recompute();

    const QJsonObject validRoot = Model::ProjectSerializerV2::serializeToJson(liveDoc);
    Model::ProjectMetadataV2 dummyMeta;
    QString err;

    auto expectReject = [&](const QJsonObject& badRoot) {
        err.clear();
        assert(!Model::ProjectSerializerV2::deserializeFromJson(badRoot, liveDoc, dummyMeta, QString(), &err));
        assert(!err.isEmpty());
        // Transactional guarantee: liveDoc MUST remain completely untouched!
        assert(liveDoc.featureCount() == 1 && std::abs(shapeVolume(liveDoc.shape()) - 1440.0) <= 1e-3);
    };

    // 1. Non-boolean 'suppressed'
    {
        QJsonObject bad = validRoot;
        QJsonArray feats = bad[QStringLiteral("features")].toArray();
        QJsonObject f0 = feats[0].toObject();
        f0[QStringLiteral("suppressed")] = QStringLiteral("yes");
        feats[0] = f0; bad[QStringLiteral("features")] = feats;
        expectReject(bad);
    }
    // 2. Out-of-range rollbackIndex (99 and -2)
    for (int badIdx : {99, -2}) {
        QJsonObject bad = validRoot;
        QJsonObject docObj = bad[QStringLiteral("document")].toObject();
        docObj[QStringLiteral("rollbackIndex")] = badIdx;
        bad[QStringLiteral("document")] = docObj;
        expectReject(bad);
    }
    // 3. UpToBody missing both upToBodyBrepZ and mergeTargetFeatureId
    {
        QJsonObject bad = validRoot;
        QJsonArray feats = bad[QStringLiteral("features")].toArray();
        QJsonObject f0 = feats[0].toObject();
        f0[QStringLiteral("directionMode")] = QStringLiteral("UpToBody");
        feats[0] = f0; bad[QStringLiteral("features")] = feats;
        expectReject(bad);
    }
    // 4. Zip-bomb header mismatch on hiddenMaskZ & corrupt Base64 on upToBodyBrepZ
    {
        QByteArray fakeHdr(8, '\0');
        fakeHdr[0] = '\x7F'; fakeHdr[1] = '\xFF'; fakeHdr[2] = '\xFF'; fakeHdr[3] = '\xFF'; // claims 2 GB!
        QJsonObject bad = validRoot;
        bad[QStringLiteral("scanState")] = QJsonObject{
            {QStringLiteral("hasState"), true},
            {QStringLiteral("hiddenMaskLen"), 16},
            {QStringLiteral("hiddenMaskZ"), QString::fromLatin1(fakeHdr.toBase64())}
        };
        expectReject(bad);
    }
    // 5. Singular ScanTransform (scale=0) & inverted active cropBox & zero-length datumAxis
    {
        QJsonObject bad = validRoot;
        bad[QStringLiteral("scanState")] = QJsonObject{{QStringLiteral("hasState"), true}, {QStringLiteral("scale"), 0.0}};
        expectReject(bad);

        bad[QStringLiteral("scanState")] = QJsonObject{
            {QStringLiteral("hasState"), true}, {QStringLiteral("cropActive"), true},
            {QStringLiteral("cropBox"), QJsonObject{{QStringLiteral("valid"), true},
                {QStringLiteral("min"), QJsonArray{10, 10, 10}}, {QStringLiteral("max"), QJsonArray{5, 5, 5}}}}
        };
        expectReject(bad);

        bad[QStringLiteral("scanState")] = QJsonObject{
            {QStringLiteral("hasState"), false},
            {QStringLiteral("datumAxes"), QJsonArray{QJsonObject{
                {QStringLiteral("name"), QStringLiteral("Degenerate")},
                {QStringLiteral("p1"), QJsonArray{1, 2, 3}}, {QStringLiteral("p2"), QJsonArray{1, 2, 3}}}}}
        };
        expectReject(bad);
    }
    // 6. DEC-SC-004 violation & corrupt notchedBrepZ in TubeFrameCodec -> pre-populated liveAsm MUST stay intact!
    TubeCore::TubeFrameAssembly liveAsm;
    TubeCore::CutWeldMemberSpec validCw;
    validCw.name = QStringLiteral("IntactStrut");
    validCw.startPoint = Eigen::Vector3d(0, 0, 0); validCw.endPoint = Eigen::Vector3d(100, 0, 0);
    assert(liveAsm.addCutWeldMember(validCw) == 1);

    QJsonObject badTube = TubeCore::TubeFrameCodec::serializeAssembly(liveAsm);
    QJsonArray members = badTube[QStringLiteral("members")].toArray();
    QJsonObject m0 = members[0].toObject();
    m0[QStringLiteral("clrMm")] = 150.0; // illegal bend CLR field on CutWeldMember!
    members[0] = m0; badTube[QStringLiteral("members")] = members;
    assert(!TubeCore::TubeFrameCodec::deserializeAssembly(badTube, liveAsm, nullptr, &err));
    assert(liveAsm.members().size() == 1 && liveAsm.member(1)->name() == QLatin1String("IntactStrut"));

    m0.remove(QStringLiteral("clrMm"));
    m0[QStringLiteral("hasNotch")] = true;
    m0[QStringLiteral("notchedBrepZ")] = QStringLiteral("!!!NOT_VALID_BASE64!!!");
    members[0] = m0; badTube[QStringLiteral("members")] = members;
    assert(!TubeCore::TubeFrameCodec::deserializeAssembly(badTube, liveAsm, nullptr, &err));
    assert(liveAsm.members().size() == 1 && !liveAsm.member(1)->hasNotch);

    // 7. Tampered 4-byte qCompress expected-length header on notchedBrepZ & upToBodyBrepZ
    {
        QByteArray rawPayload(512, 'A');
        QByteArray comp = qCompress(rawPayload, 6);
        assert(comp.size() > 6);
        // Spoof header to claim 64 bytes while compressed stream actually expands to 512 bytes!
        comp[0] = '\x00'; comp[1] = '\x00'; comp[2] = '\x00'; comp[3] = '\x40';
        const QString spoofedB64 = QString::fromLatin1(comp.toBase64());

        m0[QStringLiteral("notchedBrepZ")] = spoofedB64;
        members[0] = m0; badTube[QStringLiteral("members")] = members;
        assert(!TubeCore::TubeFrameCodec::deserializeAssembly(badTube, liveAsm, nullptr, &err));

        QJsonObject badUpBody = validRoot;
        QJsonArray feats = badUpBody[QStringLiteral("features")].toArray();
        QJsonObject f0 = feats[0].toObject();
        f0[QStringLiteral("directionMode")] = QStringLiteral("UpToBody");
        f0[QStringLiteral("upToBodyBrepZ")] = spoofedB64;
        feats[0] = f0; badUpBody[QStringLiteral("features")] = feats;
        expectReject(badUpBody);
    }
}

// === Suite 6: Rollback + Undo/Redo Interaction, Suppressed Parent Propagation, Suppressed UpToStl Rebind & Revolve Parity ===
void testRollbackUndoRedoAndSuppressedParentPropagation()
{
    std::cout << "[Stage0-Review] Testing Rollback+Undo/Redo, suppressed parent propagation, suppressed UpToStl rebind & Revolve parity..." << std::endl;
    QTemporaryDir tempDir;
    assert(tempDir.isValid());

    // 1. Rollback Bar + AddSolidFeatureCommand Undo/Redo + Delete Undo/Redo (3 subcases)
    {
        Model::PartDocument doc;
        QUndoStack undoStack;
        std::vector<int> fIds;
        for (int i = 0; i < 4; ++i) {
            auto* sk = addBoxSketch(doc, i * 25.0, 0.0, 10.0, 10.0);
            auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
            ext->setSketch(sk);
            ext->setDepth(10.0);
            fIds.push_back(ext->id());
            doc.addFeature(std::move(ext));
        }
        doc.recompute();

        // Subcase 1a: Roll back to index 2 ([F0, F1 | F2, F3]), add F4 via AddSolidFeatureCommand -> undo -> redo
        doc.setRollbackIndex(2);
        assert(doc.bodyRegistry().activeCount() == 2);

        auto* sk4 = addBoxSketch(doc, 200.0, 0.0, 10.0, 10.0);
        auto ext4 = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        ext4->setSketch(sk4);
        ext4->setDepth(10.0);
        const int f4Id = ext4->id();
        undoStack.push(new App::AddSolidFeatureCommand(&doc, std::move(ext4), QStringLiteral("Extrude F4")));
        assert(doc.rollbackIndex() == 3);
        assert(!doc.isFeatureRolledBack(f4Id));
        assert(doc.bodyRegistry().activeCount() == 3);

        undoStack.undo();
        assert(doc.rollbackIndex() == 2);
        assert(doc.bodyRegistry().activeCount() == 2);

        undoStack.redo();
        assert(doc.rollbackIndex() == 3);
        assert(!doc.isFeatureRolledBack(f4Id));
        assert(doc.bodyRegistry().activeCount() == 3);

        // Subcase 1b: Detach active feature F0 before Rollback Bar (originalIndex = 0 < rollbackIndex = 3) -> restore
        auto detF0 = doc.detachFeatureForUndo(fIds[0]);
        assert(detF0.feature != nullptr);
        assert(doc.rollbackIndex() == 2);
        assert(doc.bodyRegistry().activeCount() == 2);
        assert(doc.restoreDetachedFeature(std::move(detF0)));
        assert(doc.rollbackIndex() == 3);
        assert(!doc.isFeatureRolledBack(f4Id));
        assert(doc.bodyRegistry().activeCount() == 3);

        // Subcase 1c: Document with [G0, G1 | G2] (rollbackIndex = 2, G2 is the ONLY rolled-back feature).
        // Detaching G2 clamps rollbackIndex to -1; restoring G2 MUST restore rollbackIndex = 2 so G2 stays rolled back!
        Model::PartDocument docC;
        std::vector<int> gIds;
        for (int i = 0; i < 3; ++i) {
            auto* sk = addBoxSketch(docC, i * 25.0, 0.0, 8.0, 8.0);
            auto ext = std::make_unique<Model::ExtrudeFeature>(docC.nextObjectId());
            ext->setSketch(sk);
            ext->setDepth(8.0);
            gIds.push_back(ext->id());
            docC.addFeature(std::move(ext));
        }
        docC.setRollbackIndex(2);
        assert(docC.isFeatureRolledBack(gIds[2]));
        assert(docC.bodyRegistry().activeCount() == 2);
        auto detG2 = docC.detachFeatureForUndo(gIds[2]);
        assert(detG2.feature != nullptr);
        assert(docC.restoreDetachedFeature(std::move(detG2)));
        assert(docC.rollbackIndex() == 2);
        assert(docC.isFeatureRolledBack(gIds[2]));
        assert(docC.bodyRegistry().activeCount() == 2);
    }

    // 2. Suppress / Unsuppress Parent Feature with Downstream Child (Fillet) across Live Session & .tcproj Reload
    {
        Model::PartDocument doc;
        auto* sk = addBoxSketch(doc, 0.0, 0.0, 10.0, 10.0);
        auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        ext->setSketch(sk);
        ext->setDepth(10.0);
        const int extId = ext->id();
        Model::IFeature* extRaw = ext.get();
        doc.addFeature(std::move(ext));
        doc.recompute();

        auto fil = std::make_unique<Model::FilletFeature>(doc.nextObjectId());
        fil->setBaseFeature(extRaw);
        fil->setRadius(1.5);
        fil->setFilletAllEdges(true);
        doc.addFeature(std::move(fil));
        doc.recompute();
        const double filletedVol = shapeVolume(doc.shape());
        assert(filletedVol < 990.0 && filletedVol > 850.0);

        // Suppressing parent Extrude1 MUST immediately suppress/deactivate child Fillet1 (zero zombie body!)
        doc.feature(extId)->setSuppressed(true);
        doc.recompute();
        assert(doc.bodyRegistry().activeCount() == 0);
        assert(doc.shape().IsNull());

        const QString supPath = tempDir.filePath(QStringLiteral("suppressed_parent_child.tcproj"));
        QString err;
        assert(Model::ProjectSerializerV2::saveToFile(doc, {}, supPath, &err));

        Model::PartDocument reloaded;
        Model::ProjectMetadataV2 relMeta;
        assert(Model::ProjectSerializerV2::loadFromFile(reloaded, relMeta, supPath, &err));
        assert(reloaded.bodyRegistry().activeCount() == 0);

        // Unsuppressing parent Extrude1 after reload MUST automatically recompute downstream Fillet1!
        reloaded.feature(extId)->setSuppressed(false);
        reloaded.recompute();
        assert(reloaded.bodyRegistry().activeCount() == 1);
        assert(std::abs(shapeVolume(reloaded.shape()) - filletedVol) <= 1e-2);
    }

    // 3. Suppressed UpToStl feature rebound during .tcproj load, then unsuppressed later
    {
        std::vector<float> verts = {
            -50.0f, -50.0f, 25.0f,  150.0f, -50.0f, 25.0f,  150.0f, 150.0f, 25.0f,
            -50.0f, -50.0f, 25.0f,  150.0f, 150.0f, 25.0f,  -50.0f, 150.0f, 25.0f
        };
        std::vector<float> norms = {0.0f, 0.0f, -1.0f, 0.0f, 0.0f, -1.0f};
        auto rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(norms));
        auto bvh = Scan::ScanBvh::build(rawMesh);
        Model::StlExtrudeTarget target{rawMesh, bvh, {}, {}, nullptr};

        Model::PartDocument doc;
        auto* sk = addBoxSketch(doc, 0.0, 0.0, 10.0, 10.0);
        auto upStl = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
        upStl->setSketch(sk);
        upStl->setDirectionMode(Model::ExtrudeDirection::UpToStl);
        upStl->setStlTarget(target);
        upStl->setSuppressed(true);
        const int upId = upStl->id();
        doc.addFeature(std::move(upStl));

        const QString upPath = tempDir.filePath(QStringLiteral("suppressed_uptostl.tcproj"));
        QString err;
        assert(Model::ProjectSerializerV2::saveToFile(doc, {}, upPath, &err));

        Model::PartDocument reloaded;
        Model::ProjectMetadataV2 relMeta;
        assert(Model::ProjectSerializerV2::loadFromFile(reloaded, relMeta, upPath, &err));
        assert(reloaded.rebindUpToStlTargets(target) == 1);
        assert(reloaded.bodyRegistry().activeCount() == 0);

        reloaded.feature(upId)->setSuppressed(false);
        reloaded.recompute();
        assert(reloaded.bodyRegistry().activeCount() == 1);
        assert(std::abs(shapeVolume(reloaded.shape()) - 2500.0) <= 1.0);
    }

    // 4. Multi-contour RevolveFeature (All Contours) & RevolveTool sketch-switch axis safety
    {
        Model::PartDocument doc;
        auto* sk1 = doc.addSketch(Geometry::Plane::XY());
        auto* l1 = sk1->addLine(sk1->addPoint(0.0, -20.0), sk1->addPoint(0.0, 20.0));
        l1->setConstruction(true);
        sk1->addCircle(sk1->addPoint(20.0, -8.0), 2.0);
        sk1->addCircle(sk1->addPoint(20.0, 8.0), 2.0); // 2 disjoint closed circles!
        assert(sk1->recompute());

        auto* sk2 = doc.addSketch(Geometry::Plane::XY());
        sk2->addCircle(sk2->addPoint(15.0, 0.0), 2.0);
        assert(sk2->recompute());

        Model::RevolveFeature rev(doc.nextObjectId());
        rev.setSketch(sk1);
        rev.useSketchLineAxis(l1->id());
        rev.setAngle(360.0);
        assert(rev.recompute());
        const double twoToriVol = 2.0 * (2.0 * M_PI * M_PI * 20.0 * 4.0);
        assert(std::abs(shapeVolume(rev.shape()) - twoToriVol) <= 1.0);

        App::RevolveTool rTool(&doc);
        App::ToolContext ctx;
        rTool.onActivate(ctx);
        assert(rTool.pickSketchLineAxis(*sk1, l1->id()));
        // Switching to sk2 while in Picked Axis mode must clear sk1's picked line ID!
        rTool.onPropertyChanged(QStringLiteral("sketchId"), sk2->id());
        assert(!rTool.validate().valid); // requires picking a valid axis for sk2 instead of using stale l1->id()!
    }
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    testDeterministicDagAndBodyIds();
    testRealDetachUndoNoSuppressedEvictionBug();
    testFeatureCodecAndHistoryRoundTrip();
    testTubeFrameAndScanSessionCodecRoundTrip();
    testAdversarialCorruptionAndBoundaryGuards();
    testRollbackUndoRedoAndSuppressedParentPropagation();
    std::cout << "PASS: Stage0CoreFoundationTest (all 6 suites)" << std::endl;
    return 0;
}
