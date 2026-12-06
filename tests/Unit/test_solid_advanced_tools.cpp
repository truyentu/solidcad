// tests/Unit/test_solid_advanced_tools.cpp
#include "../Support/RequireAssertions.h"

#include <TubeCAD/App/Commands/CommandRegistry.h>
#include <TubeCAD/App/Commands/InteractionCoordinator.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <scan/ScanToolState.h>
#include <solid/ExtrudeCutTool.h>
#include <solid/HoleWizardTool.h>
#include <solid/SweepLoftTools.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>

#include <Eigen/Core>
#include <Eigen/Geometry>
#include <QCoreApplication>
#include <QUndoStack>

#include <cassert>
#include <cmath>
#include <functional>
#include <iostream>
#include <memory>
#include <vector>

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

void appendTri(std::vector<float>& verts, std::vector<float>& normals,
               const Eigen::Vector3d& a, const Eigen::Vector3d& b, const Eigen::Vector3d& c)
{
    const Eigen::Vector3d n = (b - a).cross(c - a).normalized();
    for (const auto& p : {a, b, c}) {
        verts.push_back(static_cast<float>(p.x()));
        verts.push_back(static_cast<float>(p.y()));
        verts.push_back(static_cast<float>(p.z()));
    }
    normals.push_back(static_cast<float>(n.x()));
    normals.push_back(static_cast<float>(n.y()));
    normals.push_back(static_cast<float>(n.z()));
}

std::shared_ptr<App::ScanSessionState> makeSurfaceScanState(
    double xMin, double xMax, double yMin, double yMax, int nx, int ny,
    const std::function<double(double, double)>& evalZ)
{
    std::vector<float> verts, normals;
    const double dx = (xMax - xMin) / nx;
    const double dy = (yMax - yMin) / ny;
    for (int ix = 0; ix < nx; ++ix) {
        const double x0 = xMin + ix * dx, x1 = x0 + dx;
        for (int iy = 0; iy < ny; ++iy) {
            const double y0 = yMin + iy * dy, y1 = y0 + dy;
            const Eigen::Vector3d p00(x0, y0, evalZ(x0, y0));
            const Eigen::Vector3d p10(x1, y0, evalZ(x1, y0));
            const Eigen::Vector3d p11(x1, y1, evalZ(x1, y1));
            const Eigen::Vector3d p01(x0, y1, evalZ(x0, y1));
            appendTri(verts, normals, p00, p10, p11);
            appendTri(verts, normals, p00, p11, p01);
        }
    }
    auto state = std::make_shared<App::ScanSessionState>();
    state->rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    assert(state->rawMesh && !state->rawMesh->empty());
    state->bvh = Scan::ScanBvh::build(state->rawMesh);
    assert(state->bvh && !state->bvh->empty());
    return state;
}

std::shared_ptr<App::ScanSessionState> makeVerticalWallScanState(double wallX)
{
    std::vector<float> verts, normals;
    const Eigen::Vector3d a(wallX, -50.0, 0.0);
    const Eigen::Vector3d b(wallX, 100.0, 0.0);
    const Eigen::Vector3d c(wallX, 100.0, 100.0);
    const Eigen::Vector3d d(wallX, -50.0, 100.0);
    appendTri(verts, normals, a, b, c);
    appendTri(verts, normals, a, c, d);

    auto state = std::make_shared<App::ScanSessionState>();
    state->rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    assert(state->rawMesh && !state->rawMesh->empty());
    state->bvh = Scan::ScanBvh::build(state->rawMesh);
    assert(state->bvh && !state->bvh->empty());
    return state;
}

void testExtrudeUpToStlTool()
{
    std::cout << "[Test 1] ExtrudeCutTool UpToStl + weldGapMm + Undo/Redo..." << std::endl;
    Model::PartDocument doc;
    auto* sk = doc.addSketch(Geometry::Plane::XY());
    addRectangle(*sk, -20.0, -20.0, 40.0, 40.0);
    assert(sk->isClosed());

    // 1a. Missing scan state -> validation error and commit rejected
    {
        App::CommandRegistry reg;
        QUndoStack stack;
        reg.registerTool([&doc]() { return std::make_unique<App::ExtrudeCutTool>(&doc, false, nullptr); });
        App::InteractionCoordinator coord(reg, &stack);

        assert(coord.activateTool(QStringLiteral("part.extrude")));
        coord.handlePropertyChanged(QStringLiteral("direction"), QStringLiteral("UpToStl"));
        assert(coord.lastValidation().hasErrors());
        assert(!coord.requestCommit());
        const auto* metrics = dynamic_cast<const App::ISolidToolMetrics*>(coord.activeTool());
        assert(metrics && metrics->liveMetricSeverity() == App::DiagnosticSeverity::Error);
        coord.handleEscape();
    }

    // 1b. With tilted 25 deg STL surface + weldGapMm=1.5 -> commit, Undo, Redo
    const double slope = std::tan(25.0 * kPi / 180.0);
    auto scanState = makeSurfaceScanState(-40.0, 40.0, -40.0, 40.0, 32, 32,
                                          [slope](double x, double) { return 35.0 + slope * x; });

    App::CommandRegistry reg;
    QUndoStack stack;
    reg.registerTool([&doc, scanState]() { return std::make_unique<App::ExtrudeCutTool>(&doc, false, scanState); });
    App::InteractionCoordinator coord(reg, &stack);

    assert(coord.activateTool(QStringLiteral("part.extrude")));
    coord.handlePropertyChanged(QStringLiteral("direction"), 3); // Up to STL
    coord.handlePropertyChanged(QStringLiteral("weldGapMm"), 1.5);
    assert(!coord.lastValidation().hasErrors());

    const auto* metrics = dynamic_cast<const App::ISolidToolMetrics*>(coord.activeTool());
    assert(metrics != nullptr);
    assert(metrics->liveMetricSeverity() == App::DiagnosticSeverity::Info);
    assert(metrics->liveMetricText().contains(QStringLiteral("Up to STL")));
    assert(metrics->liveMetricText().contains(QStringLiteral("1.5")));

    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(!doc.shape().IsNull());
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    const double vol = shapeVolume(doc.shape());
    const double expectedVol = 40.0 * 40.0 * (35.0 - 1.5); // symmetric tilt cancels across [-20, 20]
    const double volErr = std::abs(vol - expectedVol) / expectedVol;
    std::cout << "  [ExtrudeUpToStlTool] vol=" << vol << " mm^3 expected=" << expectedVol
              << " err=" << (volErr * 100.0) << "%" << std::endl;
    assert(volErr <= 0.015);

    assert(coord.undo());
    assert(doc.bodyRegistry().activeBodies().empty());
    assert(doc.shape().IsNull());

    assert(coord.redo());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(doc.shape()) - vol) <= 1.0);
}

void testSweepTool()
{
    std::cout << "[Test 2] SweepTool (part.sweep) + smart defaults + Undo/Redo..." << std::endl;
    Model::PartDocument doc;
    App::CommandRegistry reg;
    QUndoStack stack;
    reg.registerTool([&doc]() { return std::make_unique<App::SweepTool>(&doc); });
    App::InteractionCoordinator coord(reg, &stack);

    // Precondition: < 2 sketches -> rejected cleanly
    assert(coord.activateTool(QStringLiteral("part.sweep")));
    assert(coord.lastValidation().hasErrors());
    assert(!coord.requestCommit());
    coord.handleEscape();

    // Path: 90 deg R=30 arc in XY plane
    auto* pathSk = doc.addSketch(Geometry::Plane::XY());
    auto* c = pathSk->addPoint(0.0, 0.0);
    auto* s = pathSk->addPoint(30.0, 0.0);
    auto* e = pathSk->addPoint(0.0, 30.0);
    pathSk->addArc(c, s, e);

    // Profile: R=6 circle at (30,0,0), normal +Y
    const Geometry::Plane profPlane(
        Geometry::Point3(30.0, 0.0, 0.0),
        Geometry::Vector3(0.0, 1.0, 0.0),
        Geometry::Vector3(1.0, 0.0, 0.0));
    auto* profSk = doc.addSketch(profPlane);
    profSk->addCircle(0.0, 0.0, 6.0);
    assert(profSk->isClosed());

    assert(coord.activateTool(QStringLiteral("part.sweep")));
    assert(!coord.lastValidation().hasErrors()); // Smart defaults auto-picked profile & path
    assert(coord.requestCommit());

    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    const double vol = shapeVolume(doc.shape());
    const double expectedVol = kPi * 36.0 * (0.5 * kPi * 30.0);
    const double relErr = std::abs(vol - expectedVol) / expectedVol;
    std::cout << "  [SweepTool] vol=" << vol << " mm^3 expected=" << expectedVol
              << " relErr=" << (relErr * 100.0) << "%" << std::endl;
    assert(relErr <= 0.02);

    assert(coord.undo());
    assert(doc.bodyRegistry().activeBodies().empty());
    assert(doc.shape().IsNull());

    assert(coord.redo());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(doc.shape()) - vol) <= 1.0);
}

void testLoftTool()
{
    std::cout << "[Test 3] LoftTool (part.loft) + Undo/Redo..." << std::endl;
    Model::PartDocument doc;
    App::CommandRegistry reg;
    QUndoStack stack;
    reg.registerTool([&doc]() { return std::make_unique<App::LoftTool>(&doc); });
    App::InteractionCoordinator coord(reg, &stack);

    auto* baseSk = doc.addSketch(Geometry::Plane::XY());
    addRectangle(*baseSk, -20.0, -20.0, 40.0, 40.0);
    assert(baseSk->isClosed());

    // Coplanar sketch should fail validation when only coplanar pairs exist
    auto* coplanarSk = doc.addSketch(Geometry::Plane::XY());
    coplanarSk->addCircle(0.0, 0.0, 10.0);
    assert(coord.activateTool(QStringLiteral("part.loft")));
    assert(coord.lastValidation().hasErrors());
    assert(!coord.requestCommit());
    coord.handleEscape();

    // Add parallel sketch on z = 40
    const Geometry::Plane topPlane(
        Geometry::Point3(0.0, 0.0, 40.0),
        Geometry::Vector3(0.0, 0.0, 1.0),
        Geometry::Vector3(1.0, 0.0, 0.0));
    auto* topSk = doc.addSketch(topPlane);
    topSk->addCircle(0.0, 0.0, 12.0);
    assert(topSk->isClosed());

    assert(coord.activateTool(QStringLiteral("part.loft")));
    coord.handlePropertyChanged(QStringLiteral("startSketchId"), baseSk->id());
    coord.handlePropertyChanged(QStringLiteral("endSketchId"), topSk->id());
    coord.handlePropertyChanged(QStringLiteral("ruled"), false);
    assert(!coord.lastValidation().hasErrors());
    assert(coord.requestCommit());

    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    const double vol = shapeVolume(doc.shape());
    const double minBound = kPi * 12.0 * 12.0 * 40.0;
    const double maxBound = 40.0 * 40.0 * 40.0;
    std::cout << "  [LoftTool] vol=" << vol << " mm^3 bounds=[" << minBound << ", " << maxBound << "]" << std::endl;
    assert(vol > minBound && vol < maxBound);

    assert(coord.undo());
    assert(doc.bodyRegistry().activeBodies().empty());

    assert(coord.redo());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(doc.shape()) - vol) <= 1.0);
}

void testHoleWizardToolAndWrenchClearance()
{
    std::cout << "[Test 4] HoleWizardTool + live DIN 3124 VirtualWrenchClearanceChecker + Undo/Redo..." << std::endl;
    Model::PartDocument doc;
    auto* boxSk = doc.addSketch(Geometry::Plane::XY());
    addRectangle(*boxSk, 0.0, 0.0, 100.0, 80.0);

    auto ext = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    ext->setSketch(boxSk);
    ext->setDepth(20.0);
    doc.addFeature(std::move(ext));
    doc.recompute();
    const double baseVol = shapeVolume(doc.shape());
    assert(std::abs(baseVol - 160000.0) <= 0.5);

    auto scanHolder = std::make_shared<std::shared_ptr<App::ScanSessionState>>();
    App::CommandRegistry reg;
    QUndoStack stack;
    reg.registerTool([&doc, scanHolder]() {
        return std::make_unique<App::HoleWizardTool>(&doc, *scanHolder);
    });
    App::InteractionCoordinator coord(reg, &stack);

    // 4a. Clear case on top face (50, 40, 20), M10 Counterbore -> socketRadius=13.0, CLEAR, commit + Undo/Redo
    assert(coord.activateTool(QStringLiteral("part.hole_wizard")));
    coord.handlePropertyChanged(QStringLiteral("boltSize"), QStringLiteral("M10"));
    coord.handlePropertyChanged(QStringLiteral("holeType"), QStringLiteral("Counterbore"));
    coord.handlePropertyChanged(QStringLiteral("centerX"), 50.0);
    coord.handlePropertyChanged(QStringLiteral("centerY"), 40.0);
    coord.handlePropertyChanged(QStringLiteral("centerZ"), 20.0);
    coord.handlePropertyChanged(QStringLiteral("throughAll"), true);

    const auto* holeTool = dynamic_cast<const App::HoleWizardTool*>(coord.activeTool());
    assert(holeTool != nullptr);
    const auto clearPreview = holeTool->previewState();
    assert(clearPreview.valid);
    assert(std::abs(clearPreview.socketRadiusMm - 13.0) <= 1e-6);
    assert(!clearPreview.collision);
    assert(holeTool->liveMetricSeverity() == App::DiagnosticSeverity::Info);
    assert(holeTool->liveMetricText().contains(QStringLiteral("CLEAR")));
    assert(!coord.lastValidation().hasErrors());

    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    const auto* m10 = Model::lookupMetricBoltSpec(QStringLiteral("M10"));
    assert(m10 != nullptr);
    const double rHole = 0.5 * m10->clearanceDiaMm;
    const double rCbore = 0.5 * m10->cboreDiaMm;
    const double expectedDrop = kPi * rCbore * rCbore * m10->cboreDepthMm
                              + kPi * rHole * rHole * (20.0 - m10->cboreDepthMm);
    const double actualDrop = baseVol - shapeVolume(doc.shape());
    std::cout << "  [HoleWizardTool] volDrop=" << actualDrop << " mm^3 expected=" << expectedDrop << " mm^3" << std::endl;
    assert(std::abs(actualDrop - expectedDrop) <= 0.5);

    assert(coord.undo());
    assert(std::abs(shapeVolume(doc.shape()) - baseVol) <= 0.5);

    assert(coord.redo());
    assert(std::abs((baseVol - shapeVolume(doc.shape())) - expectedDrop) <= 0.5);

    // 4b. STL wall at x = 8 mm (inside M10 R = 13 mm socket!) -> live collision detected on pick
    *scanHolder = makeVerticalWallScanState(8.0);
    assert(coord.activateTool(QStringLiteral("part.hole_wizard")));
    coord.handlePropertyChanged(QStringLiteral("boltSize"), QStringLiteral("M10"));
    coord.handleEntityPicked({0U, -1, -1, 0.0, 40.0, 20.0, QStringLiteral("normal:0,0,1")});

    const auto* collisionTool = dynamic_cast<const App::HoleWizardTool*>(coord.activeTool());
    assert(collisionTool != nullptr);
    const auto collPreview = collisionTool->previewState();
    std::cout << "  [WrenchCollision] metric=\"" << collisionTool->liveMetricText().toStdString()
              << "\" minClearance=" << collPreview.minClearanceMm << " mm" << std::endl;
    assert(collPreview.valid);
    assert(collPreview.collision);
    assert(collPreview.stlCollision);
    assert(std::abs(collPreview.minClearanceMm - (-5.0)) <= 0.15);
    assert(collisionTool->liveMetricSeverity() == App::DiagnosticSeverity::Error);
    assert(collisionTool->liveMetricText().contains(QStringLiteral("COLLISION"), Qt::CaseInsensitive) ||
           collisionTool->liveMetricText().contains(QStringLiteral("blocked"), Qt::CaseInsensitive));
    assert(coord.lastValidation().hasWarnings());
    coord.handleEscape();

    // 4c. Scan-only mode (no solid body) still computes live wrench clearance while blocking commit
    Model::PartDocument emptyDoc;
    App::CommandRegistry scanOnlyReg;
    scanOnlyReg.registerTool([&emptyDoc, scanHolder]() {
        return std::make_unique<App::HoleWizardTool>(&emptyDoc, *scanHolder);
    });
    App::InteractionCoordinator scanOnlyCoord(scanOnlyReg);
    assert(scanOnlyCoord.activateTool(QStringLiteral("part.hole_wizard")));
    scanOnlyCoord.handleEntityPicked({0U, -1, -1, 0.0, 10.0, 20.0, QStringLiteral("normal:0,0,1")});
    const auto* scanOnlyTool = dynamic_cast<const App::HoleWizardTool*>(scanOnlyCoord.activeTool());
    assert(scanOnlyTool && scanOnlyTool->previewState().valid && scanOnlyTool->previewState().collision);
    assert(scanOnlyTool->liveMetricSeverity() == App::DiagnosticSeverity::Error);
    assert(scanOnlyCoord.lastValidation().hasErrors()); // No solid body yet
    assert(!scanOnlyCoord.requestCommit());
}

void testSweepCutLoftCutAndEngulfingRejection()
{
    std::cout << "[Test 5] Sweep Cut, Loft Cut (Undo/Redo), Engulfing Cut rejection, and >4 sketch defaults..." << std::endl;
    Model::PartDocument doc;
    App::CommandRegistry reg;
    QUndoStack stack;
    reg.registerTool([&doc]() { return std::make_unique<App::SweepTool>(&doc); });
    reg.registerTool([&doc]() { return std::make_unique<App::LoftTool>(&doc); });
    App::InteractionCoordinator coord(reg, &stack);

    // Base 100 x 80 x 30 box (V = 240,000 mm^3)
    auto* baseSk = doc.addSketch(Geometry::Plane::XY());
    addRectangle(*baseSk, 0.0, 0.0, 100.0, 80.0);
    auto baseExt = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    baseExt->setSketch(baseSk);
    baseExt->setDepth(30.0);
    doc.addFeature(std::move(baseExt));
    doc.recompute();
    const double baseVol = shapeVolume(doc.shape());
    assert(std::abs(baseVol - 240000.0) <= 1.0);

    // 5a. Sweep Cut: R=5 circle swept along X from x=10 to x=90 at (y=40, z=15)
    auto* pathSk = doc.addSketch(Geometry::Plane(
        Geometry::Point3(0.0, 40.0, 15.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
    auto* ps1 = pathSk->addPoint(10.0, 0.0);
    auto* ps2 = pathSk->addPoint(90.0, 0.0);
    pathSk->addLine(ps1, ps2);
    auto* profSk = doc.addSketch(Geometry::Plane(
        Geometry::Point3(10.0, 40.0, 15.0), Geometry::Vector3(1.0, 0.0, 0.0), Geometry::Vector3(0.0, 1.0, 0.0)));
    profSk->addCircle(0.0, 0.0, 5.0);

    assert(coord.activateTool(QStringLiteral("part.sweep")));
    coord.handlePropertyChanged(QStringLiteral("profileSketchId"), profSk->id());
    coord.handlePropertyChanged(QStringLiteral("pathSketchId"), pathSk->id());
    coord.handlePropertyChanged(QStringLiteral("isCut"), true);
    assert(!coord.lastValidation().hasErrors());
    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    const double afterSweepCutVol = shapeVolume(doc.shape());
    const double expectedSweepDrop = kPi * 25.0 * 80.0;
    assert(std::abs((baseVol - afterSweepCutVol) - expectedSweepDrop) <= 5.0);

    assert(coord.undo());
    assert(std::abs(shapeVolume(doc.shape()) - baseVol) <= 1.0);
    assert(coord.redo());
    assert(std::abs(shapeVolume(doc.shape()) - afterSweepCutVol) <= 1.0);

    // 5b. Loft Cut: 20x20 square at z=-2 to 12x12 square at z=32 centered at (25, 25)
    auto* loftBot = doc.addSketch(Geometry::Plane(
        Geometry::Point3(25.0, 25.0, -2.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
    addRectangle(*loftBot, -10.0, -10.0, 20.0, 20.0);
    auto* loftTop = doc.addSketch(Geometry::Plane(
        Geometry::Point3(25.0, 25.0, 32.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
    addRectangle(*loftTop, -6.0, -6.0, 12.0, 12.0);

    assert(coord.activateTool(QStringLiteral("part.loft")));
    coord.handlePropertyChanged(QStringLiteral("startSketchId"), loftBot->id());
    coord.handlePropertyChanged(QStringLiteral("endSketchId"), loftTop->id());
    coord.handlePropertyChanged(QStringLiteral("ruled"), true);
    coord.handlePropertyChanged(QStringLiteral("isCut"), true);
    assert(!coord.lastValidation().hasErrors());
    assert(coord.requestCommit());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);
    const double afterLoftCutVol = shapeVolume(doc.shape());
    assert(afterLoftCutVol < afterSweepCutVol - 4000.0);

    assert(coord.undo());
    assert(std::abs(shapeVolume(doc.shape()) - afterSweepCutVol) <= 1.0);
    assert(coord.redo());
    assert(std::abs(shapeVolume(doc.shape()) - afterLoftCutVol) <= 1.0);

    // 5c. Engulfing Loft Cut (encloses entire body) MUST be rejected safely without deleting target body!
    auto* hugeBot = doc.addSketch(Geometry::Plane(
        Geometry::Point3(50.0, 40.0, -10.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
    addRectangle(*hugeBot, -150.0, -150.0, 300.0, 300.0);
    auto* hugeTop = doc.addSketch(Geometry::Plane(
        Geometry::Point3(50.0, 40.0, 50.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
    addRectangle(*hugeTop, -150.0, -150.0, 300.0, 300.0);

    // Note: doc now has 6 closed sketches (> 4); LoftTool::populateDefaults() picks consistently from last 4!
    assert(coord.activateTool(QStringLiteral("part.loft")));
    const auto loftSchema = coord.activeTool()->propertySchema();
    assert(!coord.lastValidation().hasErrors());
    coord.handlePropertyChanged(QStringLiteral("startSketchId"), hugeBot->id());
    coord.handlePropertyChanged(QStringLiteral("endSketchId"), hugeTop->id());
    coord.handlePropertyChanged(QStringLiteral("isCut"), true);
    assert(!coord.requestCommit()); // Engulfing cut rejected!
    assert(coord.lastValidation().hasErrors());
    coord.handleEscape();
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(std::abs(shapeVolume(doc.shape()) - afterLoftCutVol) <= 1.0);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testExtrudeUpToStlTool();
    testSweepTool();
    testLoftTool();
    testHoleWizardToolAndWrenchClearance();
    testSweepCutLoftCutAndEngulfingRejection();
    std::cout << "ALL SolidAdvancedToolsTest assertions PASSED." << std::endl;
    return 0;
}
