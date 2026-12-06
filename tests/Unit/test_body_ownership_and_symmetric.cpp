// tests/Unit/test_body_ownership_and_symmetric.cpp
#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/BodyRegistry.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <solid/ExtrudeCutTool.h>
#include <solid/FilletChamferTool.h>
#include <solid/RevolveTool.h>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <STEPControl_Reader.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>

namespace {

using namespace TubeCAD;

constexpr double kPi = 3.14159265358979323846;

double shapeVolume(const TopoDS_Shape& shape)
{
    assert(!shape.IsNull());
    GProp_GProps props;
    BRepGProp::VolumeProperties(shape, props);
    return std::abs(props.Mass());
}

double faceArea(const TopoDS_Shape& faceShape)
{
    assert(!faceShape.IsNull());
    GProp_GProps props;
    BRepGProp::SurfaceProperties(TopoDS::Face(faceShape), props);
    return std::abs(props.Mass());
}

gp_Pnt faceCentroid(const TopoDS_Shape& faceShape)
{
    assert(!faceShape.IsNull());
    GProp_GProps props;
    BRepGProp::SurfaceProperties(TopoDS::Face(faceShape), props);
    return props.CentreOfMass();
}

int countUnique(const TopoDS_Shape& shape, TopAbs_ShapeEnum type)
{
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(shape, type, map);
    return map.Extent();
}

void addRectangle(Model::Sketch& sketch, double x0, double y0, double w, double h)
{
    auto* p1 = sketch.addPoint(x0, y0);
    auto* p2 = sketch.addPoint(x0 + w, y0);
    auto* p3 = sketch.addPoint(x0 + w, y0 + h);
    auto* p4 = sketch.addPoint(x0, y0 + h);
    sketch.addLine(p1, p2);
    sketch.addLine(p2, p3);
    sketch.addLine(p3, p4);
    sketch.addLine(p4, p1);
}

void testSymmetricAndTwoSidesExtrude()
{
    std::cout << "[Test 1] Symmetric & TwoSides single-prism extrude..." << std::endl;
    Model::Sketch sketch(1, Geometry::Plane::XY());
    addRectangle(sketch, 0.0, 0.0, 20.0, 10.0);
    assert(sketch.isClosed());

    // Symmetric: depth=10, depth2=0 -> centered [-5, +5], 1 solid, 6 faces (zero middle seam)
    Model::ExtrudeFeature sym(2);
    sym.setSketch(&sketch);
    sym.setDirectionMode(Model::ExtrudeDirection::Symmetric);
    sym.setDepth(10.0);
    sym.setDepth2(0.0);
    assert(sym.recompute());
    assert(sym.hasShape());
    assert(BRepCheck_Analyzer(sym.shape()).IsValid());
    assert(countUnique(sym.shape(), TopAbs_SOLID) == 1);
    assert(countUnique(sym.shape(), TopAbs_FACE) == 6);
    assert(std::abs(shapeVolume(sym.shape()) - 2000.0) <= 1e-3);

    Bnd_Box symBox;
    BRepBndLib::AddOptimal(sym.shape(), symBox, Standard_False, Standard_False);
    double xmin = 0, ymin = 0, zmin = 0, xmax = 0, ymax = 0, zmax = 0;
    symBox.Get(xmin, ymin, zmin, xmax, ymax, zmax);
    assert(std::abs(zmin - (-5.0)) <= 1e-5);
    assert(std::abs(zmax - 5.0) <= 1e-5);

    // TwoSides: depth=12 (+Z), depth2=8 (-Z) -> [-8, +12], volume=4000, 1 solid, 6 faces
    Model::ExtrudeFeature two(3);
    two.setSketch(&sketch);
    two.setDirectionMode(Model::ExtrudeDirection::TwoSides);
    two.setDepth(12.0);
    two.setDepth2(8.0);
    assert(two.recompute());
    assert(two.hasShape());
    assert(BRepCheck_Analyzer(two.shape()).IsValid());
    assert(countUnique(two.shape(), TopAbs_SOLID) == 1);
    assert(countUnique(two.shape(), TopAbs_FACE) == 6);
    assert(std::abs(shapeVolume(two.shape()) - 4000.0) <= 1e-3);

    Bnd_Box twoBox;
    BRepBndLib::AddOptimal(two.shape(), twoBox, Standard_False, Standard_False);
    twoBox.Get(xmin, ymin, zmin, xmax, ymax, zmax);
    assert(std::abs(zmin - (-8.0)) <= 1e-5);
    assert(std::abs(zmax - 12.0) <= 1e-5);

    // Reject invalid depths cleanly
    Model::ExtrudeFeature bad(4);
    bad.setSketch(&sketch);
    bad.setDepth(0.0);
    assert(!bad.recompute());
    assert(!bad.hasShape());
    assert(!bad.errorMessage().isEmpty());

    bad.setDepth(std::numeric_limits<double>::quiet_NaN());
    assert(!bad.recompute());
    assert(!bad.hasShape());
}

void testBodyOwnershipCutAndStepExport()
{
    std::cout << "[Test 2] BodyRegistry ownership + CutExtrude ThroughAll + STEP roundtrip..." << std::endl;
    Model::PartDocument doc;
    assert(!doc.exportSTEP(QStringLiteral("unused.step")));

    // Base 100x100x20 on XY
    auto* baseSketch = doc.addSketch(Geometry::Plane::XY());
    addRectangle(*baseSketch, 0.0, 0.0, 100.0, 100.0);

    auto baseFeat = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    baseFeat->setSketch(baseSketch);
    baseFeat->setDepth(20.0);
    Model::IFeature* basePtr = baseFeat.get();
    doc.addFeature(std::move(baseFeat));
    doc.recompute();

    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(doc.bodyRegistry().consumedBodies().empty());

    // Hole R=10 circle placed on top face Z=+20 with ThroughAll=true (verifies backward shift)
    Geometry::Plane topPlane(Geometry::Point3(0.0, 0.0, 20.0), Geometry::Vector3(0.0, 0.0, 1.0));
    auto* holeSketch = doc.addSketch(topPlane);
    holeSketch->addCircle(50.0, 50.0, 10.0);
    assert(holeSketch->isClosed());

    auto cutFeat = std::make_unique<Model::CutExtrudeFeature>(doc.nextObjectId());
    cutFeat->setSketch(holeSketch);
    cutFeat->setTargetBody(basePtr);
    cutFeat->setThroughAll(true);
    doc.addFeature(std::move(cutFeat));
    doc.recompute();

    const double expectedVol = 100.0 * 100.0 * 20.0 - kPi * 10.0 * 10.0 * 20.0; // 193716.8147
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(doc.bodyRegistry().consumedBodies().size() == 1);
    assert(!doc.shape().IsNull());
    assert(BRepCheck_Analyzer(doc.shape()).IsValid());
    assert(countUnique(doc.shape(), TopAbs_SOLID) == 1);
    assert(std::abs(shapeVolume(doc.shape()) - expectedVol) <= 0.1);

    // Export STEP and verify with OCCT STEPControl_Reader
    QTemporaryDir tempDir;
    assert(tempDir.isValid());
    const QString stepPath = tempDir.filePath(QStringLiteral("body_ownership_cut.step"));
    assert(doc.exportSTEP(stepPath));
    assert(QFile::exists(stepPath));

    STEPControl_Reader reader;
    const QByteArray encoded = QFile::encodeName(stepPath);
    assert(reader.ReadFile(encoded.constData()) == IFSelect_RetDone);
    assert(reader.TransferRoots() > 0);
    const TopoDS_Shape loaded = reader.OneShape();
    assert(!loaded.IsNull());
    assert(countUnique(loaded, TopAbs_SOLID) == 1);
    assert(std::abs(shapeVolume(loaded) - expectedVol) <= 0.1);
}

void testRevolveFilletAndChamferHardening()
{
    std::cout << "[Test 3] 3D Revolve on XZ/oblique plane + Fillet/Chamfer hardening..." << std::endl;

    const double expectedRevolveVol = kPi * (20.0 * 20.0 - 10.0 * 10.0) * 10.0; // 9424.778

    // Revolve on XZ plane around Sketch Y
    {
        Model::Sketch sk(1, Geometry::Plane::XZ());
        addRectangle(sk, 10.0, 0.0, 10.0, 10.0);
        Model::RevolveFeature rev(2);
        rev.setSketch(&sk);
        rev.useSketchYAxis();
        rev.setAngle(360.0);
        assert(rev.recompute());
        assert(rev.hasShape());
        assert(BRepCheck_Analyzer(rev.shape()).IsValid());
        assert(countUnique(rev.shape(), TopAbs_SOLID) == 1);
        assert(std::abs(shapeVolume(rev.shape()) - expectedRevolveVol) <= 0.5);
    }

    // Revolve on oblique 37-degree plane around Sketch Y
    {
        const double rad = 37.0 * kPi / 180.0;
        Geometry::Vector3 obliqueNormal(
            std::sin(rad) * 0.70710678,
            -std::sin(rad) * 0.70710678,
            std::cos(rad));
        Geometry::Plane obliquePlane(Geometry::Point3(5.0, -3.0, 12.0), obliqueNormal);
        Model::Sketch sk(3, obliquePlane);
        addRectangle(sk, 10.0, 0.0, 10.0, 10.0);

        Model::RevolveFeature rev(4);
        rev.setSketch(&sk);
        rev.useSketchYAxis();
        rev.setAngle(360.0);
        assert(rev.recompute());
        assert(rev.hasShape());
        assert(BRepCheck_Analyzer(rev.shape()).IsValid());
        assert(countUnique(rev.shape(), TopAbs_SOLID) == 1);
        assert(std::abs(shapeVolume(rev.shape()) - expectedRevolveVol) <= 0.5);

        rev.setAngle(0.0);
        assert(!rev.recompute());
        assert(!rev.hasShape());
        assert(!rev.errorMessage().isEmpty());
    }

    // 20x20x20 box for Fillet & Chamfer tests
    Model::Sketch boxSk(10, Geometry::Plane::XY());
    addRectangle(boxSk, 0.0, 0.0, 20.0, 20.0);
    Model::ExtrudeFeature box(11);
    box.setSketch(&boxSk);
    box.setDepth(20.0);
    assert(box.recompute());
    const double boxVol = shapeVolume(box.shape());
    assert(std::abs(boxVol - 8000.0) <= 1e-2);

    // Valid Fillet R=2
    Model::FilletFeature fillet(12);
    fillet.setBaseFeature(&box);
    fillet.setRadius(2.0);
    fillet.setFilletAllEdges(true);
    assert(fillet.recompute());
    assert(fillet.hasShape());
    assert(BRepCheck_Analyzer(fillet.shape()).IsValid());
    assert(countUnique(fillet.shape(), TopAbs_SOLID) == 1);
    assert(shapeVolume(fillet.shape()) < boxVol - 10.0);
    assert(shapeVolume(fillet.shape()) > 7000.0);

    // Invalid Fillet R=50 -> clean failure with diagnostic and empty shape
    Model::FilletFeature badFillet(13);
    badFillet.setBaseFeature(&box);
    badFillet.setRadius(50.0);
    badFillet.setFilletAllEdges(true);
    assert(!badFillet.recompute());
    assert(!badFillet.hasShape());
    assert(!badFillet.errorMessage().isEmpty());

    // Valid Chamfer d=2
    Model::ChamferFeature chamfer(14);
    chamfer.setBaseFeature(&box);
    chamfer.setDistance(2.0);
    chamfer.setDistance2(2.0);
    chamfer.setChamferAllEdges(true);
    assert(chamfer.recompute());
    assert(chamfer.hasShape());
    assert(BRepCheck_Analyzer(chamfer.shape()).IsValid());
    assert(countUnique(chamfer.shape(), TopAbs_SOLID) == 1);
    assert(shapeVolume(chamfer.shape()) < boxVol - 10.0);
    assert(shapeVolume(chamfer.shape()) > 7000.0);

    // Invalid Chamfer d=50 -> clean failure with diagnostic and empty shape
    Model::ChamferFeature badChamfer(15);
    badChamfer.setBaseFeature(&box);
    badChamfer.setDistance(50.0);
    badChamfer.setDistance2(50.0);
    badChamfer.setChamferAllEdges(true);
    assert(!badChamfer.recompute());
    assert(!badChamfer.hasShape());
    assert(!badChamfer.errorMessage().isEmpty());

    // Chamfer setDistance(d) stays symmetric by default until setDistance2() is called explicitly
    Model::ChamferFeature symChamfer(16);
    symChamfer.setBaseFeature(&box);
    symChamfer.setDistance(2.5);
    assert(std::abs(symChamfer.distance2() - 2.5) <= 1e-9);
    symChamfer.setChamferAllEdges(true);
    assert(symChamfer.recompute());
    symChamfer.setDistance2(1.5);
    assert(std::abs(symChamfer.distance2() - 1.5) <= 1e-9);
    symChamfer.setDistance(3.0);
    assert(std::abs(symChamfer.distance2() - 1.5) <= 1e-9);

    // Non-intersecting CutExtrude must fail cleanly with diagnostic and empty shape
    Model::Sketch missSk(17, Geometry::Plane::XY());
    addRectangle(missSk, 100.0, 100.0, 10.0, 10.0);
    Model::CutExtrudeFeature missCut(18);
    missCut.setSketch(&missSk);
    missCut.setTargetBody(&box);
    missCut.setDepth(20.0);
    assert(!missCut.recompute());
    assert(!missCut.hasShape());
    assert(missCut.errorMessage().contains(QStringLiteral("intersect"), Qt::CaseInsensitive));
}

void testTopoRefPersistenceAcrossRebuild()
{
    std::cout << "[Test 4] TopoRef TopCap resolution across sketch resize & rebuild..." << std::endl;
    Model::PartDocument doc;
    auto* sketch = doc.addSketch(Geometry::Plane::XY());
    auto* p1 = sketch->addPoint(0.0, 0.0);
    auto* p2 = sketch->addPoint(20.0, 0.0);
    auto* p3 = sketch->addPoint(20.0, 10.0);
    auto* p4 = sketch->addPoint(0.0, 10.0);
    auto* l1 = sketch->addLine(p1, p2);
    auto* l2 = sketch->addLine(p2, p3);
    auto* l3 = sketch->addLine(p3, p4);
    auto* l4 = sketch->addLine(p4, p1);

    sketch->addFixedConstraint(p1->id());
    sketch->addHorizontalConstraint(l1->id());
    sketch->addVerticalConstraint(l2->id());
    sketch->addHorizontalConstraint(l3->id());
    sketch->addVerticalConstraint(l4->id());
    const int widthDim = sketch->addSmartDimension(l1->id(), 20.0);
    const int heightDim = sketch->addSmartDimension(l2->id(), 10.0);
    assert(widthDim > 0 && heightDim > 0);
    assert(sketch->solve());

    const int extId = doc.nextObjectId();
    auto ext = std::make_unique<Model::ExtrudeFeature>(extId);
    ext->setSketch(sketch);
    ext->setDepth(15.0);
    doc.addFeature(std::move(ext));
    doc.recompute();

    const auto activeBefore = doc.bodyRegistry().activeBodies();
    assert(activeBefore.size() == 1);
    const Model::TopoRef topRef = Model::TopoRefResolver::capturePrismCapRef(
        activeBefore.front().bodyId,
        extId,
        Model::TopoRole::TopCap,
        doc.shape(),
        Geometry::Vector3::unitZ());
    assert(topRef.isValidRef());
    assert(std::abs(topRef.areaOrLength - 200.0) <= 1e-2);
    assert(std::abs(topRef.centroid[2] - 15.0) <= 1e-5);

    // Modify sketch dimensions parametrically (20x10 -> 40x25) and rebuild
    assert(sketch->updateDimensionValue(widthDim, 40.0));
    assert(sketch->updateDimensionValue(heightDim, 25.0));
    doc.rebuild();

    const Model::TopoResolveResult resolved =
        Model::TopoRefResolver::resolveFace(topRef, doc.shape(), extId);
    assert(resolved.isValid());
    assert(resolved.state == Model::TopoRefState::Valid);
    assert(std::abs(faceArea(resolved.shape) - 1000.0) <= 1e-2);
    assert(std::abs(faceCentroid(resolved.shape).Z() - 15.0) <= 1e-5);

    // Resolving against empty shape yields StaleMissingRef cleanly
    const Model::TopoResolveResult missing =
        Model::TopoRefResolver::resolveFace(topRef, TopoDS_Shape(), extId);
    assert(!missing.isValid());
    assert(missing.state == Model::TopoRefState::StaleMissingRef);
    assert(!missing.diagnostic.isEmpty());
}

void testHeadlessSolidToolsViaCoordinator()
{
    std::cout << "[Test 5] Headless ExtrudeCutTool, RevolveTool, FilletChamferTool via Coordinator..." << std::endl;
    Model::PartDocument doc;
    App::CommandRegistry registry;
    assert(registry.registerTool([&doc]() {
        return std::make_unique<App::ExtrudeCutTool>(&doc, false);
    }));
    assert(registry.registerTool([&doc]() {
        return std::make_unique<App::ExtrudeCutTool>(&doc, true);
    }));
    assert(registry.registerTool([&doc]() {
        return std::make_unique<App::RevolveTool>(&doc);
    }));
    assert(registry.registerTool([&doc]() {
        return std::make_unique<App::FilletChamferTool>(&doc, false);
    }));
    assert(registry.registerTool([&doc]() {
        return std::make_unique<App::FilletChamferTool>(&doc, true);
    }));

    App::InteractionCoordinator coord(registry);

    // Precondition guard: activating Extrude without a closed sketch opens card with diagnostic error
    assert(coord.activateTool(QStringLiteral("part.extrude")));
    assert(coord.lastValidation().hasErrors());
    assert(!coord.requestCommit());
    coord.handleEscape();
    assert(coord.activeTool() == nullptr);

    // Step 1: Symmetric Boss Extrude 40x30x20 -> vol = 24000
    auto* baseSk = doc.addSketch(Geometry::Plane::XY());
    addRectangle(*baseSk, 0.0, 0.0, 40.0, 30.0);

    assert(coord.activateTool(QStringLiteral("part.extrude")));
    coord.handlePropertyChanged(QStringLiteral("direction"), 1); // Symmetric
    coord.handlePropertyChanged(QStringLiteral("depth"), QStringLiteral("20 mm"));
    assert(!coord.lastValidation().hasErrors());
    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - 24000.0) <= 0.1);

    // Step 2: ThroughAll Cut Extrude R=5 circle at (20,15) on Z=+10 -> single active body
    Geometry::Plane topPl(Geometry::Point3(0.0, 0.0, 10.0), Geometry::Vector3(0.0, 0.0, 1.0));
    auto* holeSk = doc.addSketch(topPl);
    holeSk->addCircle(20.0, 15.0, 5.0);

    assert(coord.activateTool(QStringLiteral("part.cut_extrude")));
    coord.handlePropertyChanged(QStringLiteral("throughAll"), true);
    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(doc.bodyRegistry().consumedBodies().size() == 1);
    const double expectedAfterCut = 24000.0 - kPi * 25.0 * 20.0;
    assert(std::abs(shapeVolume(doc.shape()) - expectedAfterCut) <= 0.2);

    // Step 3: Fillet R=1.5 across all edges -> still 1 active body, reduced volume
    assert(coord.activateTool(QStringLiteral("part.fillet")));
    coord.handlePropertyChanged(QStringLiteral("size"), 1.5);
    coord.handlePropertyChanged(QStringLiteral("allEdges"), true);
    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(doc.bodyRegistry().consumedBodies().size() == 2);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid());
    assert(shapeVolume(doc.shape()) < expectedAfterCut - 5.0);

    // Undo restores prior cut body cleanly; pushing a new command cleans up undone ghost feature
    const int countBeforeUndo = doc.featureCount();
    assert(coord.undo());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - expectedAfterCut) <= 0.2);

    assert(coord.activateTool(QStringLiteral("part.chamfer")));
    coord.handlePropertyChanged(QStringLiteral("size"), 1.0);
    coord.handlePropertyChanged(QStringLiteral("size2"), 1.0);
    coord.handlePropertyChanged(QStringLiteral("allEdges"), true);
    assert(coord.requestCommit());
    assert(doc.featureCount() == countBeforeUndo); // discarded undone fillet ghost was removed

    // PartDocument UAF safety: removeSketch rejected while used; removeFeature clears body & nullifies downstream ptrs
    assert(!doc.removeSketch(baseSk));
    {
        Model::PartDocument rmDoc;
        auto* rmSk = rmDoc.addSketch(Geometry::Plane::XY());
        addRectangle(*rmSk, 0.0, 0.0, 20.0, 20.0);
        auto ext = std::make_unique<Model::ExtrudeFeature>(rmDoc.nextObjectId());
        ext->setSketch(rmSk);
        ext->setDepth(10.0);
        const int extId = ext->id();
        Model::IFeature* extRaw = ext.get();
        rmDoc.addFeature(std::move(ext));
        auto fil = std::make_unique<Model::FilletFeature>(rmDoc.nextObjectId());
        fil->setBaseFeature(extRaw);
        fil->setRadius(1.0);
        fil->setFilletAllEdges(true);
        Model::FilletFeature* filRaw = fil.get();
        rmDoc.addFeature(std::move(fil));
        rmDoc.recompute();
        assert(!rmDoc.removeSketch(rmSk));
        assert(rmDoc.removeFeature(extId));
        assert(filRaw->baseFeature() == nullptr);
        assert(rmDoc.removeFeature(filRaw->id()));
        assert(rmDoc.bodyRegistry().activeBodies().empty() && rmDoc.shape().IsNull());
        assert(rmDoc.removeSketch(rmSk));
    }

    // Step 4: RevolveTool + ChamferTool on a fresh PartDocument
    Model::PartDocument revDoc;
    App::CommandRegistry revReg;
    revReg.registerTool([&revDoc]() { return std::make_unique<App::RevolveTool>(&revDoc); });
    revReg.registerTool([&revDoc]() { return std::make_unique<App::FilletChamferTool>(&revDoc, true); });
    App::InteractionCoordinator revCoord(revReg);

    auto* revSk = revDoc.addSketch(Geometry::Plane::XZ());
    addRectangle(*revSk, 10.0, 0.0, 10.0, 10.0);

    assert(revCoord.activateTool(QStringLiteral("part.revolve")));
    revCoord.handlePropertyChanged(QStringLiteral("axis"), 0); // Sketch Y
    revCoord.handlePropertyChanged(QStringLiteral("angle"), QStringLiteral("360 deg"));
    assert(revCoord.requestCommit());
    const double expectedRevVol = kPi * (400.0 - 100.0) * 10.0;
    assert(revDoc.bodyRegistry().activeBodies().size() == 1);
    assert(std::abs(shapeVolume(revDoc.shape()) - expectedRevVol) <= 0.5);

    assert(revCoord.activateTool(QStringLiteral("part.chamfer")));
    revCoord.handlePropertyChanged(QStringLiteral("size"), 1.0);
    revCoord.handlePropertyChanged(QStringLiteral("size2"), 1.0);
    revCoord.handlePropertyChanged(QStringLiteral("allEdges"), true);
    assert(revCoord.requestCommit());
    assert(revDoc.bodyRegistry().activeBodies().size() == 1);
    assert(revDoc.bodyRegistry().consumedBodies().size() == 1);
    assert(BRepCheck_Analyzer(revDoc.shape()).IsValid());
    assert(shapeVolume(revDoc.shape()) < expectedRevVol - 5.0);
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    testSymmetricAndTwoSidesExtrude();
    testBodyOwnershipCutAndStepExport();
    testRevolveFilletAndChamferHardening();
    testTopoRefPersistenceAcrossRebuild();
    testHeadlessSolidToolsViaCoordinator();

    std::cout << "PASS: BodyOwnershipAndSymmetricTest (all 5 suites passed)." << std::endl;
    return 0;
}
