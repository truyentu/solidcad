// tests/Unit/test_b2_s2_hole_wizard_face_hosted.cpp
// Headless geometric, TopoRef v2, ISO 273, 2-Edge Offset, 2D Position Sketch & 2-Tab Card TDD for B2-S2 (B2-02).
#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/HoleWizardHostOps.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <solid/HoleWizardTool.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Cylinder.hxx>

#include <QApplication>
#include <QJsonObject>
#include <QUndoStack>

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

using namespace TubeCAD;

namespace {

void addRect(Model::Sketch* sk, double x0, double y0, double x1, double y1,
             Model::SketchPoint** outP0 = nullptr, Model::SketchPoint** outP1 = nullptr,
             Model::SketchPoint** outP2 = nullptr, Model::SketchPoint** outP3 = nullptr)
{
    auto* p0 = sk->addPoint(x0, y0);
    auto* p1 = sk->addPoint(x1, y0);
    auto* p2 = sk->addPoint(x1, y1);
    auto* p3 = sk->addPoint(x0, y1);
    sk->addLine(p0, p1);
    sk->addLine(p1, p2);
    sk->addLine(p2, p3);
    sk->addLine(p3, p0);
    if (outP0) *outP0 = p0;
    if (outP1) *outP1 = p1;
    if (outP2) *outP2 = p2;
    if (outP3) *outP3 = p3;
}

TopoDS_Face findPlanarFaceWithNormal(const TopoDS_Shape& shape, const Eigen::Vector3d& targetN, double dotMin = 0.99)
{
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        Geometry::Point3 c;
        Geometry::Vector3 n;
        if (Model::SketchHostSupportOps::extractPlanarFaceCenterAndNormal(f, c, n)) {
            const Eigen::Vector3d nv(n.x(), n.y(), n.z());
            if (nv.dot(targetN.normalized()) >= dotMin) return f;
        }
    }
    return TopoDS_Face();
}

std::vector<double> collectCylinderDiameters(const TopoDS_Shape& shape)
{
    std::vector<double> dias;
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        const TopoDS_Face f = TopoDS::Face(ex.Current());
        BRepAdaptor_Surface surf(f);
        if (surf.GetType() == GeomAbs_Cylinder) {
            dias.push_back(2.0 * surf.Cylinder().Radius());
        }
    }
    return dias;
}

void testIso273ClearanceFits()
{
    std::cout << "[B2-S2.1] ISO 273 Close / Normal / Loose drilled B-Rep diameter verification..." << std::endl;
    assert(std::abs(Model::HoleWizardHostOps::iso273ClearanceDiameterMm("M8", Model::HoleClearanceFit::Close) - 8.4) < 1e-9);
    assert(std::abs(Model::HoleWizardHostOps::iso273ClearanceDiameterMm("M8", Model::HoleClearanceFit::Normal) - 9.0) < 1e-9);
    assert(std::abs(Model::HoleWizardHostOps::iso273ClearanceDiameterMm("M8", Model::HoleClearanceFit::Loose) - 10.0) < 1e-9);
    assert(std::abs(Model::HoleWizardHostOps::iso273ClearanceDiameterMm("M12", Model::HoleClearanceFit::Close) - 13.0) < 1e-9);
    assert(std::abs(Model::HoleWizardHostOps::iso273ClearanceDiameterMm("M12", Model::HoleClearanceFit::Loose) - 14.5) < 1e-9);

    Model::PartDocument doc;
    auto* sk = doc.addSketch(Geometry::Plane::XY());
    addRect(sk, 0, 0, 60, 60);
    sk->recompute();
    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(15.0);
    Model::IFeature* extPtr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();

    for (const auto [fit, expectedDia] : std::vector<std::pair<Model::HoleClearanceFit, double>>{
             {Model::HoleClearanceFit::Close, 8.4},
             {Model::HoleClearanceFit::Normal, 9.0},
             {Model::HoleClearanceFit::Loose, 10.0}}) {
        Model::HoleWizardFeature hole(500);
        hole.setTargetBody(extPtr);
        hole.setHoleType(Model::HoleType::Simple);
        hole.setBoltSize(QStringLiteral("M8"));
        hole.setClearanceFit(fit);
        hole.setEntryPoint(Eigen::Vector3d(30.0, 30.0, 15.0));
        hole.setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
        hole.setThroughAll(true);
        assert(hole.recompute());
        const auto dias = collectCylinderDiameters(hole.shape());
        assert(!dias.empty());
        assert(std::abs(dias.front() - expectedDia) < 1e-4);
    }
}

void testFaceHostedThicknessAndObliqueTracking()
{
    std::cout << "[B2-S2.2] Face-Hosted TopoRef v2 tracks thickness edit & 37 deg oblique face (0.000 mm error)..." << std::endl;
    Model::PartDocument doc;
    const double rad37 = 37.0 * 3.14159265358979323846 / 180.0;
    const Geometry::Plane obPl(
        Geometry::Point3(10.0, -5.0, 15.0),
        Geometry::Vector3(0.0, -std::sin(rad37), std::cos(rad37)),
        Geometry::Vector3(1.0, 0.0, 0.0));
    auto* sk = doc.addSketch(obPl);
    addRect(sk, 0, 0, 80, 50);
    sk->recompute();

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(10.0);
    auto* extPtr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();

    const Eigen::Vector3d obN(obPl.normal().x(), obPl.normal().y(), obPl.normal().z());
    const TopoDS_Face topFace = findPlanarFaceWithNormal(extPtr->shape(), obN, 0.995);
    assert(!topFace.IsNull());

    Model::HoleHostSupport hs;
    Geometry::Plane hostPl;
    const int bodyId = doc.bodyRegistry().activeBodies().front().bodyId;
    assert(Model::HoleWizardHostOps::captureHostSupport(*extPtr, bodyId, topFace, hs, hostPl));

    auto hole = std::make_unique<Model::HoleWizardFeature>(doc.nextObjectId());
    hole->setTargetBody(extPtr);
    hole->setHoleType(Model::HoleType::Counterbore);
    hole->setBoltSize(QStringLiteral("M8"));
    hole->setClearanceFit(Model::HoleClearanceFit::Close);
    hole->setPositionMode(Model::HolePositionMode::FaceUV);
    hole->setHostSupport(hs);
    hole->setLocalUVPositions({Eigen::Vector2d(10.0, -5.0)});
    hole->setThroughAll(true);
    auto* holePtr = hole.get();
    doc.addFeature(std::move(hole));
    doc.recompute();
    assert(holePtr->isValid());
    const Eigen::Vector3d entryAt10 = holePtr->entryPoint();

    // Edit plate thickness from 10.0 mm -> 26.0 mm (+16.0 mm along obN)
    extPtr->setDepth(26.0);
    doc.markDirty(extPtr->id());
    doc.recompute();
    assert(holePtr->isValid());
    assert(BRepCheck_Analyzer(holePtr->shape()).IsValid() == Standard_True);

    const Eigen::Vector3d entryAt26 = holePtr->entryPoint();
    const Eigen::Vector3d delta = entryAt26 - entryAt10;
    // Must track moved host face with 0.000 mm error (< 1e-6 mm)!
    assert((delta - 16.0 * obN.normalized()).norm() < 1e-6);
    assert(std::abs(holePtr->holeAxis().normalized().dot(-obN.normalized()) - 1.0) < 1e-9);
}

void testTwoEdgeOffsetAndResizeTracking()
{
    std::cout << "[B2-S2.3] 2-Edge Offset (Dist 1 = 15mm, Dist 2 = 12mm) tracks plate resize + parallel rejection..." << std::endl;
    Model::PartDocument doc;
    auto* sk = doc.addSketch(Geometry::Plane::XY());
    Model::SketchPoint *p0 = nullptr, *p1 = nullptr, *p2 = nullptr, *p3 = nullptr;
    addRect(sk, 0.0, 0.0, 80.0, 50.0, &p0, &p1, &p2, &p3);
    sk->recompute();

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(sk);
    ext->setDepth(12.0);
    auto* extPtr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();

    const int bodyId = doc.bodyRegistry().activeBodies().front().bodyId;
    const TopoDS_Face topFace = findPlanarFaceWithNormal(extPtr->shape(), Eigen::Vector3d::UnitZ());
    assert(!topFace.IsNull());

    Model::HoleHostSupport hs;
    Geometry::Plane hostPl;
    assert(Model::HoleWizardHostOps::captureHostSupport(*extPtr, bodyId, topFace, hs, hostPl));

    // Find edges along Y=0 (dir +X), X=0 (dir +Y), and Y=50 (parallel to Y=0)
    TopoDS_Edge edgeY0, edgeX0, edgeY50;
    for (TopExp_Explorer ex(topFace, TopAbs_EDGE); ex.More(); ex.Next()) {
        const TopoDS_Edge e = TopoDS::Edge(ex.Current());
        BRepAdaptor_Curve c(e);
        const gp_Pnt a = c.Value(c.FirstParameter()), b = c.Value(c.LastParameter());
        const gp_Pnt mid(0.5 * (a.X() + b.X()), 0.5 * (a.Y() + b.Y()), 0.5 * (a.Z() + b.Z()));
        if (std::abs(mid.Y()) < 1e-3) edgeY0 = e;
        else if (std::abs(mid.X()) < 1e-3) edgeX0 = e;
        else if (std::abs(mid.Y() - 50.0) < 1e-3) edgeY50 = e;
    }
    assert(!edgeY0.IsNull() && !edgeX0.IsNull() && !edgeY50.IsNull());

    // Negative test: 2 parallel edges must be rejected cleanly
    Model::HoleEdgeOffsetConstraint badC;
    QString err;
    assert(!Model::HoleWizardHostOps::captureEdgeOffsetConstraint(*extPtr, bodyId, hostPl, edgeY0, edgeY50, 15.0, 12.0, badC, &err));
    assert(!err.isEmpty());

    // Positive test: edgeX0 (X=0, dist=15 -> X=15) & edgeY0 (Y=0, dist=12 -> Y=12)
    Model::HoleEdgeOffsetConstraint okC;
    assert(Model::HoleWizardHostOps::captureEdgeOffsetConstraint(*extPtr, bodyId, hostPl, edgeX0, edgeY0, 15.0, 12.0, okC, &err));

    auto hole = std::make_unique<Model::HoleWizardFeature>(doc.nextObjectId());
    hole->setTargetBody(extPtr);
    hole->setBoltSize(QStringLiteral("M6"));
    hole->setPositionMode(Model::HolePositionMode::FaceTwoEdgeOffset);
    hole->setHostSupport(hs);
    hole->setTwoEdgeOffset(okC);
    hole->setThroughAll(true);
    auto* holePtr = hole.get();
    doc.addFeature(std::move(hole));
    doc.recompute();
    assert(holePtr->isValid());
    assert(std::abs(holePtr->entryPoint().x() - 15.0) < 1e-5);
    assert(std::abs(holePtr->entryPoint().y() - 12.0) < 1e-5);
    assert(std::abs(holePtr->entryPoint().z() - 12.0) < 1e-5);

    // Resize plate to 120x70 and thickness 22mm -> hole stays at (15, 12, 22)!
    p1->setPosition(120.0, 0.0);
    p2->setPosition(120.0, 70.0);
    p3->setPosition(0.0, 70.0);
    sk->setDirty(true);
    extPtr->setDepth(22.0);
    doc.markDirty(extPtr->id());
    doc.recompute();
    assert(holePtr->isValid());
    assert(std::abs(holePtr->entryPoint().x() - 15.0) < 1e-5);
    assert(std::abs(holePtr->entryPoint().y() - 12.0) < 1e-5);
    assert(std::abs(holePtr->entryPoint().z() - 22.0) < 1e-5);
}

void testPositionSketch2DAndPersistenceAnd2TabCard(int argc, char** argv)
{
    std::cout << "[B2-S2.4] 2D Position Sketch (6-hole array) + .tcproj v3 round-trip + 2-Tab Card..." << std::endl;
    Workspace::CadWorkspaceDocument ws;
    auto& doc = ws.partDocument();

    auto* baseSk = doc.addSketch(Geometry::Plane::XY());
    addRect(baseSk, 0, 0, 120, 80);
    baseSk->recompute();
    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(baseSk);
    ext->setDepth(12.0);
    auto* extPtr = ext.get();
    doc.addFeature(std::move(ext));
    doc.recompute();

    const int bodyId = doc.bodyRegistry().activeBodies().front().bodyId;
    const TopoDS_Face topFace = findPlanarFaceWithNormal(extPtr->shape(), Eigen::Vector3d::UnitZ());
    assert(!topFace.IsNull());

    auto* posSk = doc.addSketch(Geometry::Plane(Geometry::Point3(60, 40, 12), Geometry::Vector3::unitZ()));
    const Model::TopoRef faceRef = Model::TopoRefResolver::captureFaceRef(
        bodyId, extPtr->id(), Model::TopoRole::GenericFace, -1, topFace, extPtr->shape(), extPtr->shapeHistory());
    assert(doc.attachSketchToSolidFace(posSk->id(), extPtr->id(), faceRef, false));
    // Add 2x3 = 6 standalone hole points
    for (double x : {-30.0, 0.0, 30.0}) {
        for (double y : {-15.0, 15.0}) {
            posSk->addPoint(x, y);
        }
    }
    posSk->recompute();

    auto hole = std::make_unique<Model::HoleWizardFeature>(doc.nextObjectId());
    hole->setTargetBody(extPtr);
    hole->setBoltSize(QStringLiteral("M6"));
    hole->setClearanceFit(Model::HoleClearanceFit::Loose);
    hole->setPositionMode(Model::HolePositionMode::PositionSketch2D);
    hole->setPositionSketch(posSk);
    hole->setThroughAll(true);
    const int holeId = hole->id();
    auto* holePtr = hole.get();
    doc.addFeature(std::move(hole));
    doc.recompute();
    assert(holePtr->isValid());
    assert(holePtr->entryPoints().size() == 6);
    assert(collectCylinderDiameters(holePtr->shape()).size() == 6);

    // Edit plate thickness 12 -> 25 -> all 6 holes move to Z = 25.000 mm!
    extPtr->setDepth(25.0);
    doc.markDirty(extPtr->id());
    doc.recompute();
    assert(holePtr->isValid());
    for (const auto& pt : holePtr->entryPoints()) {
        assert(std::abs(pt.z() - 25.0) < 1e-6);
    }

    // Roundtrip .tcproj v3
    const QJsonObject snapV3 = ws.serializeToJson(Workspace::CadWorkspaceDocument::kSchemaVersionV3);
    Workspace::CadWorkspaceDocument reloaded;
    QString err;
    assert(reloaded.deserializeFromJson(snapV3, QString(), &err));
    const auto* rHole = dynamic_cast<const Model::HoleWizardFeature*>(reloaded.partDocument().feature(holeId));
    assert(rHole != nullptr && rHole->isValid());
    assert(rHole->clearanceFit() == Model::HoleClearanceFit::Loose);
    assert(rHole->positionMode() == Model::HolePositionMode::PositionSketch2D);
    assert(rHole->entryPoints().size() == 6);

    // 2-Tab Card UI test (Type | Positions & Wrench)
    QApplication app(argc, argv);
    UI::FloatingCommandCard card;
    card.setModernCompactMode(true);
    App::HoleWizardTool tool(&doc);
    card.bindSchema(tool.descriptor(), tool.propertySchema());
    assert(card.tabCount() == 2);
    assert(card.activeTabIndex() == 0);
    // On Tab 0 (Type), boltSize is visible and socketLengthMm is hidden
    assert(card.fieldRow(QStringLiteral("boltSize")) != nullptr);
    assert(!card.fieldRow(QStringLiteral("socketLengthMm"))->isVisibleTo(&card));
    card.setActiveTabIndex(1);
    assert(card.activeTabIndex() == 1);
    assert(!card.fieldRow(QStringLiteral("boltSize"))->isVisibleTo(&card));
    assert(card.fieldRow(QStringLiteral("socketLengthMm"))->isVisibleTo(&card));
}

} // namespace

int main(int argc, char** argv)
{
    testIso273ClearanceFits();
    testFaceHostedThicknessAndObliqueTracking();
    testTwoEdgeOffsetAndResizeTracking();
    testPositionSketch2DAndPersistenceAnd2TabCard(argc, argv);
    std::cout << "B2HoleWizardFaceHostedTest: ALL PASSED" << std::endl;
    return 0;
}
