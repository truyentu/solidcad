// tests/Unit/test_sweep_loft_and_hole_wizard.cpp
#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanTransform.h>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Core>
#include <Eigen/Geometry>

#include <QCoreApplication>
#include <QTemporaryDir>

#include <cassert>
#include <cmath>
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

void appendQuad(std::vector<float>& verts,
                std::vector<float>& normals,
                const Eigen::Vector3d& a,
                const Eigen::Vector3d& b,
                const Eigen::Vector3d& c,
                const Eigen::Vector3d& d)
{
    auto pushTri = [&](const Eigen::Vector3d& p0, const Eigen::Vector3d& p1, const Eigen::Vector3d& p2) {
        const Eigen::Vector3d n = (p1 - p0).cross(p2 - p0).normalized();
        for (const auto& p : {p0, p1, p2}) {
            verts.push_back(static_cast<float>(p.x()));
            verts.push_back(static_cast<float>(p.y()));
            verts.push_back(static_cast<float>(p.z()));
        }
        normals.push_back(static_cast<float>(n.x()));
        normals.push_back(static_cast<float>(n.y()));
        normals.push_back(static_cast<float>(n.z()));
    };
    pushTri(a, b, c);
    pushTri(a, c, d);
}

Model::StlExtrudeTarget makeTargetFromSoup(std::vector<float> verts, std::vector<float> normals)
{
    auto rawMesh = Scan::ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(normals));
    assert(rawMesh && !rawMesh->empty());
    auto bvh = Scan::ScanBvh::build(rawMesh);
    assert(bvh && !bvh->empty());
    Model::StlExtrudeTarget target;
    target.rawMesh = rawMesh;
    target.bvh = bvh;
    return target;
}

void testSweepFeature90DegArc()
{
    std::cout << "[Test 1] SweepFeature circular R=6 along 90 deg R=30 arc..." << std::endl;
    Model::PartDocument doc;

    // 90 deg arc in XY plane: center (0,0), start (30,0), end (0,30)
    Model::Sketch* pathSketch = doc.addSketch(Geometry::Plane::XY());
    auto* c = pathSketch->addPoint(0.0, 0.0);
    auto* s = pathSketch->addPoint(30.0, 0.0);
    auto* e = pathSketch->addPoint(0.0, 30.0);
    pathSketch->addArc(c, s, e);

    // Circular profile R=6 centered on arc start (30,0,0), normal along start tangent +Y
    const Geometry::Plane profPlane(
        Geometry::Point3(30.0, 0.0, 0.0),
        Geometry::Vector3(0.0, 1.0, 0.0),
        Geometry::Vector3(1.0, 0.0, 0.0));
    Model::Sketch* profSketch = doc.addSketch(profPlane);
    profSketch->addCircle(0.0, 0.0, 6.0);
    assert(profSketch->isClosed());

    auto sweep = std::make_unique<Model::SweepFeature>(doc.nextObjectId());
    sweep->setProfileSketch(profSketch);
    sweep->setPathSketch(pathSketch);
    Model::SweepFeature* sweepPtr = sweep.get();
    doc.addFeature(std::move(sweep));
    doc.recompute();

    assert(sweepPtr->isValid());
    assert(sweepPtr->hasShape());
    assert(BRepCheck_Analyzer(sweepPtr->shape()).IsValid() == Standard_True);
    assert(doc.bodyRegistry().activeBodies().size() == 1);

    const double actualVol = shapeVolume(sweepPtr->shape());
    const double expectedVol = kPi * 36.0 * (0.5 * kPi * 30.0);
    const double relErr = std::abs(actualVol - expectedVol) / expectedVol;
    std::cout << "  [Sweep] actualVol=" << actualVol << " mm^3 expected=" << expectedVol
              << " mm^3 relErr=" << (relErr * 100.0) << "%" << std::endl;
    assert(relErr <= 0.02);
}

void testLoftFeatureSquareToCircle()
{
    std::cout << "[Test 2] LoftFeature 40x40 square (z=0) to Dia24 circle (z=50)..." << std::endl;
    Model::PartDocument doc;

    Model::Sketch* baseSketch = doc.addSketch(Geometry::Plane::XY());
    addRectangle(*baseSketch, -20.0, -20.0, 40.0, 40.0);
    assert(baseSketch->isClosed());

    const Geometry::Plane topPlane(
        Geometry::Point3(0.0, 0.0, 50.0),
        Geometry::Vector3(0.0, 0.0, 1.0),
        Geometry::Vector3(1.0, 0.0, 0.0));
    Model::Sketch* topSketch = doc.addSketch(topPlane);
    topSketch->addCircle(0.0, 0.0, 12.0);
    assert(topSketch->isClosed());

    auto loft = std::make_unique<Model::LoftFeature>(doc.nextObjectId());
    loft->setSectionSketches({baseSketch, topSketch});
    Model::LoftFeature* loftPtr = loft.get();
    doc.addFeature(std::move(loft));
    doc.recompute();

    assert(loftPtr->isValid());
    assert(loftPtr->hasShape());
    assert(BRepCheck_Analyzer(loftPtr->shape()).IsValid() == Standard_True);
    assert(doc.bodyRegistry().activeBodies().size() == 1);

    const double actualVol = shapeVolume(loftPtr->shape());
    const double cylBound = kPi * 12.0 * 12.0 * 50.0;
    const double prismBound = 40.0 * 40.0 * 50.0;
    std::cout << "  [Loft] actualVol=" << actualVol << " mm^3 (bounds: ["
              << cylBound << ", " << prismBound << "])" << std::endl;
    assert(actualVol > cylBound);
    assert(actualVol < prismBound);

    // Negative check: coplanar section sketches must be rejected
    Model::Sketch coplanarSketch(99, Geometry::Plane::XY());
    coplanarSketch.addCircle(0.0, 0.0, 10.0);
    Model::LoftFeature badLoft(100);
    badLoft.setSectionSketches({baseSketch, &coplanarSketch});
    assert(!badLoft.recompute());
    assert(!badLoft.isValid());
}

void testHoleWizardInPartDocument()
{
    std::cout << "[Test 3] HoleWizardFeature (DIN 3124 + M10 Counterbore + M8 Countersink)..." << std::endl;

    // Verify complete DIN 3124 catalog M5..M20
    assert(Model::metricBoltCatalog().size() == 8);
    const auto* m6 = Model::lookupMetricBoltSpec("M6");
    const auto* m8 = Model::lookupMetricBoltSpec("m8");
    const auto* m10 = Model::lookupMetricBoltSpec("M10");
    const auto* m12 = Model::lookupMetricBoltSpec("M12");
    const auto* m16 = Model::lookupMetricBoltSpec("M16");
    const auto* m20 = Model::lookupMetricBoltSpec("M20");
    assert(m6 && std::abs(m6->din3124SocketOdMm - 14.5) < 1e-6);
    assert(m8 && std::abs(m8->din3124SocketOdMm - 18.0) < 1e-6);
    assert(m10 && std::abs(m10->din3124SocketOdMm - 22.0) < 1e-6);
    assert(m12 && std::abs(m12->din3124SocketOdMm - 26.0) < 1e-6);
    assert(m16 && std::abs(m16->din3124SocketOdMm - 32.0) < 1e-6);
    assert(m20 && std::abs(m20->din3124SocketOdMm - 40.0) < 1e-6);
    assert(Model::lookupMetricBoltSpec("M5") != nullptr);
    assert(Model::lookupMetricBoltSpec("M14") != nullptr);
    assert(Model::lookupMetricBoltSpec("M99") == nullptr);

    Model::PartDocument doc;
    Model::Sketch* baseSk = doc.addSketch(Geometry::Plane::XY());
    addRectangle(*baseSk, 0.0, 0.0, 100.0, 80.0);

    auto baseExt = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    baseExt->setSketch(baseSk);
    baseExt->setDepth(20.0);
    Model::ExtrudeFeature* basePtr = baseExt.get();
    doc.addFeature(std::move(baseExt));

    auto hole1 = std::make_unique<Model::HoleWizardFeature>(doc.nextObjectId());
    hole1->setTargetBody(basePtr);
    hole1->setHoleType(Model::HoleType::Counterbore);
    hole1->setBoltSize("M10");
    hole1->setEntryPoint(Eigen::Vector3d(30.0, 40.0, 20.0));
    hole1->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
    hole1->setThroughAll(true);
    Model::HoleWizardFeature* hole1Ptr = hole1.get();
    assert(std::abs(hole1Ptr->socketClearanceRadiusMm() - 13.0) < 1e-6);
    const TopoDS_Shape virtSocket = hole1Ptr->buildVirtualSocketSolid(50.0);
    assert(BRepCheck_Analyzer(virtSocket).IsValid() == Standard_True);
    Bnd_Box sockBox;
    BRepBndLib::Add(virtSocket, sockBox);
    double sxmin = 0, symin = 0, szmin = 0, sxmax = 0, symax = 0, szmax = 0;
    sockBox.Get(sxmin, symin, szmin, sxmax, symax, szmax);
    assert(std::abs(szmin - 21.0) <= 0.05); // Starts at entryPoint + 1.0 mm flange offset
    assert(std::abs(szmax - 70.0) <= 0.05); // Ends at entryPoint + 50.0 mm
    doc.addFeature(std::move(hole1));

    auto hole2 = std::make_unique<Model::HoleWizardFeature>(doc.nextObjectId());
    hole2->setTargetBody(hole1Ptr);
    hole2->setHoleType(Model::HoleType::Countersink);
    hole2->setBoltSize("M8");
    hole2->setEntryPoint(Eigen::Vector3d(70.0, 40.0, 20.0));
    hole2->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
    hole2->setThroughAll(true);
    Model::HoleWizardFeature* hole2Ptr = hole2.get();
    doc.addFeature(std::move(hole2));

    doc.recompute();

    assert(basePtr->isValid());
    assert(hole1Ptr->isValid());
    assert(hole2Ptr->isValid());
    assert(doc.bodyRegistry().activeBodies().size() == 1);
    assert(doc.bodyRegistry().consumedCount() == 2);
    assert(BRepCheck_Analyzer(doc.shape()).IsValid() == Standard_True);

    const double baseVol = 100.0 * 80.0 * 20.0;
    const double rM10 = 0.5 * m10->clearanceDiaMm;
    const double rCbore = 0.5 * m10->cboreDiaMm;
    const double hCbore = m10->cboreDepthMm;
    const double vCbore = kPi * rCbore * rCbore * hCbore + kPi * rM10 * rM10 * (20.0 - hCbore);

    const double rM8 = 0.5 * m8->clearanceDiaMm;
    const double rCsink = 0.5 * m8->csinkDiaMm;
    const double hCsink = (rCsink - rM8) / std::tan(0.5 * m8->csinkAngleDeg * kPi / 180.0);
    const double vCsink = (kPi * hCsink / 3.0) * (rCsink * rCsink + rCsink * rM8 + rM8 * rM8)
                        + kPi * rM8 * rM8 * (20.0 - hCsink);

    const double actualRemoved = baseVol - shapeVolume(doc.shape());
    const double expectedRemoved = vCbore + vCsink;
    const double volDiff = std::abs(actualRemoved - expectedRemoved);
    std::cout << "  [HoleWizard] removedVol=" << actualRemoved << " mm^3 expected="
              << expectedRemoved << " mm^3 diff=" << volDiff << " mm^3" << std::endl;
    assert(volDiff <= 0.5);

    // Also verify Tapped hole sizing uses tap drill diameter
    Model::HoleWizardFeature tapped(doc.nextObjectId());
    tapped.setTargetBody(hole2Ptr);
    tapped.setHoleType(Model::HoleType::Tapped);
    tapped.setBoltSize("M6");
    tapped.setEntryPoint(Eigen::Vector3d(50.0, 20.0, 20.0));
    tapped.setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
    tapped.setDepth(12.0);
    assert(std::abs(tapped.effectiveHoleDiameterMm() - 5.0) < 1e-6);
    assert(tapped.recompute());
    assert(BRepCheck_Analyzer(tapped.shape()).IsValid() == Standard_True);
}

void testVirtualWrenchClearanceChecker()
{
    std::cout << "[Test 4] VirtualWrenchClearanceChecker (clear, STL wall, adjacent SolidBody)..." << std::endl;
    const Eigen::Vector3d entry(0.0, 0.0, 20.0);
    const Eigen::Vector3d outward(0.0, 0.0, 1.0);
    constexpr double kSocketR = 13.0; // M10 DIN 3124: 0.5 * 22.0 + 2.0
    constexpr double kSocketL = 50.0;

    // 4a. Clear case: seating flange at z=20 + distant STL wall at x=40 + distant body at x=[-60,-40]
    {
        std::vector<float> verts, normals;
        appendQuad(verts, normals, {-40, -40, 20}, {40, -40, 20}, {40, 40, 20}, {-40, 40, 20}); // Seating flange
        appendQuad(verts, normals, {40, -50, 0}, {40, 50, 0}, {40, 50, 100}, {40, -50, 100});   // Distant wall
        const auto target = makeTargetFromSoup(std::move(verts), std::move(normals));
        const TopoDS_Shape distantBody = BRepPrimAPI_MakeBox(gp_Pnt(-60, -20, 20), gp_Pnt(-40, 20, 80)).Shape();

        const auto rep = Model::VirtualWrenchClearanceChecker::check(
            entry, outward, kSocketR, kSocketL, &target, {distantBody});
        assert(rep.clear);
        assert(!rep.stlCollision);
        assert(!rep.bodyCollision);
    }

    // 4b. STL wall 8 mm off-axis (inside M10 R_socket=13.0 mm) -> stlCollision == true, clearance ~ -5.0 mm
    {
        std::vector<float> verts, normals;
        appendQuad(verts, normals, {8, -50, 0}, {8, 50, 0}, {8, 50, 100}, {8, -50, 100});
        const auto target = makeTargetFromSoup(std::move(verts), std::move(normals));

        const auto rep = Model::VirtualWrenchClearanceChecker::check(
            entry, outward, kSocketR, kSocketL, &target, {});
        std::cout << "  [WrenchSTL] clear=" << rep.clear << " stlCollision=" << rep.stlCollision
                  << " minStlClearance=" << rep.minStlClearanceMm << " mm" << std::endl;
        assert(!rep.clear);
        assert(rep.stlCollision);
        assert(!rep.bodyCollision);
        assert(rep.minStlClearanceMm < 0.0);
        assert(std::abs(rep.minStlClearanceMm - (-5.0)) <= 0.1);
    }

    // 4c. Neighboring SolidBody bracket flange placed 10 mm off-axis -> bodyCollision == true
    {
        const TopoDS_Shape flange = BRepPrimAPI_MakeBox(gp_Pnt(10, -20, 25), gp_Pnt(20, 20, 60)).Shape();
        const auto rep = Model::VirtualWrenchClearanceChecker::check(
            entry, outward, kSocketR, kSocketL, nullptr, {flange});
        std::cout << "  [WrenchBody] clear=" << rep.clear << " bodyCollision=" << rep.bodyCollision
                  << " minBodyClearance=" << rep.minBodyClearanceMm << " mm" << std::endl;
        assert(!rep.clear);
        assert(!rep.stlCollision);
        assert(rep.bodyCollision);
        assert(rep.minBodyClearanceMm < 0.1);
    }

    // 4d. Non-identity ScanTransform (scale=1000 + 3-2-1 rotation), cropBox, hiddenFlags, and +3.0 mm clearance
    {
        Scan::ScanTransform xf;
        xf.scale = 1000.0;
        const Eigen::AngleAxisd rot(37.0 * kPi / 180.0, Eigen::Vector3d(1.0, 2.0, -1.0).normalized());
        xf.alignmentMatrix = Eigen::Matrix4d::Identity();
        xf.alignmentMatrix.block<3, 3>(0, 0) = rot.toRotationMatrix();
        xf.alignmentMatrix.block<3, 1>(0, 3) = Eigen::Vector3d(150.0, -80.0, 45.0);

        auto toRaw = [&](const Eigen::Vector3d& w) { return xf.worldToRaw(w); };
        std::vector<float> verts, normals;
        // Wall 1 (tris 0, 1): compact patch +3.0 mm clear outside socket (x = 13.0 + 3.0 = 16.0)
        appendQuad(verts, normals, toRaw({16, -5, 30}), toRaw({16, 5, 30}), toRaw({16, 5, 40}), toRaw({16, -5, 40}));
        // Wall 2 (tris 2, 3): compact colliding patch on opposite side at x = -8.0 (clearance -5.0 mm, disjoint raw AABB)
        appendQuad(verts, normals, toRaw({-8, -5, 30}), toRaw({-8, 5, 30}), toRaw({-8, 5, 40}), toRaw({-8, -5, 40}));

        auto target = makeTargetFromSoup(std::move(verts), std::move(normals));
        target.transform = xf;

        // With both walls active -> collision at -5.0 mm
        const auto collRep = Model::VirtualWrenchClearanceChecker::check(
            entry, outward, kSocketR, kSocketL, &target, {});
        assert(!collRep.clear && collRep.stlCollision);
        assert(std::abs(collRep.minStlClearanceMm - (-5.0)) <= 0.25);

        // Hide colliding wall triangles via hiddenFlags -> CLEAR (+3.0 mm)
        target.hiddenFlags = std::make_shared<const std::vector<uint8_t>>(std::vector<uint8_t>{0, 0, 1, 1});
        const auto hiddenRep = Model::VirtualWrenchClearanceChecker::check(
            entry, outward, kSocketR, kSocketL, &target, {});
        std::cout << "  [WrenchTransform+Hidden] clear=" << hiddenRep.clear
                  << " minStlClearance=" << hiddenRep.minStlClearanceMm << " mm" << std::endl;
        assert(hiddenRep.clear && !hiddenRep.stlCollision);
        assert(std::abs(hiddenRep.minStlClearanceMm - 3.0) <= 0.25);

        // Clear hiddenFlags and use cropBox around Wall 1 only (raw bbox of Wall 1) -> CLEAR (+3.0 mm)
        target.hiddenFlags.reset();
        Scan::BoundingBox3f crop;
        crop.min[0] = crop.min[1] = crop.min[2] = 1e30f;
        crop.max[0] = crop.max[1] = crop.max[2] = -1e30f;
        crop.valid = true;
        const float* vp = target.rawMesh->vertices().data();
        for (size_t i = 0; i < 6; ++i) { // First 2 triangles = Wall 1
            for (int a = 0; a < 3; ++a) {
                const float c = vp[i * 3 + a];
                crop.min[a] = std::min(crop.min[a], c);
                crop.max[a] = std::max(crop.max[a], c);
            }
        }
        // Check Wall 2 centroid is outside crop (it is, since Wall 2 is separated in raw space)
        for (int a = 0; a < 3; ++a) { crop.min[a] -= 1e-4f; crop.max[a] += 1e-4f; }
        target.cropBox = crop;
        const auto cropRep = Model::VirtualWrenchClearanceChecker::check(
            entry, outward, kSocketR, kSocketL, &target, {});
        std::cout << "  [WrenchTransform+Crop] clear=" << cropRep.clear
                  << " minStlClearance=" << cropRep.minStlClearanceMm << " mm" << std::endl;
        assert(cropRep.clear && !cropRep.stlCollision);
        assert(std::abs(cropRep.minStlClearanceMm - 3.0) <= 0.25);
    }
}

void testTcprojV2AdvancedRoundTrip()
{
    std::cout << "[Test 5] .tcproj v2 round-trip (UpToStl flip+weldGap, Sweep, Loft, HoleWizard)..." << std::endl;
    QTemporaryDir tempDir;
    assert(tempDir.isValid());

    // Build STL surface on -Z side for flipped UpToStl (z = -35.0)
    std::vector<float> verts, normals;
    appendQuad(verts, normals, {-50, -50, -35}, {50, -50, -35}, {50, 50, -35}, {-50, 50, -35});
    const auto stlTarget = makeTargetFromSoup(std::move(verts), std::move(normals));

    Model::PartDocument doc;
    doc.setName(QStringLiteral("Batch08PersistencePart"));

    // 1. ExtrudeFeature (UpToStl, weldOffsetGap=1.5, flipDirection=true)
    Model::Sketch* upSk = doc.addSketch(Geometry::Plane::XY());
    addRectangle(*upSk, -15.0, -15.0, 30.0, 30.0);
    auto upExt = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    upExt->setSketch(upSk);
    upExt->setDirectionMode(Model::ExtrudeDirection::UpToStl);
    upExt->setWeldOffsetGap(1.5);
    upExt->setFlipDirection(true);
    upExt->setStlTarget(stlTarget);
    const int upId = upExt->id();
    doc.addFeature(std::move(upExt));

    // 2. SweepFeature (R=5 circle along 90 deg R=25 arc)
    Model::Sketch* pathSk = doc.addSketch(Geometry::Plane::XY());
    auto* c = pathSk->addPoint(0.0, 0.0);
    auto* s = pathSk->addPoint(25.0, 0.0);
    auto* e = pathSk->addPoint(0.0, 25.0);
    pathSk->addArc(c, s, e);
    Model::Sketch* profSk = doc.addSketch(Geometry::Plane(
        Geometry::Point3(25.0, 0.0, 0.0), Geometry::Vector3(0.0, 1.0, 0.0), Geometry::Vector3(1.0, 0.0, 0.0)));
    profSk->addCircle(0.0, 0.0, 5.0);
    auto sw = std::make_unique<Model::SweepFeature>(doc.nextObjectId());
    sw->setProfileSketch(profSk);
    sw->setPathSketch(pathSk);
    const int swId = sw->id();
    doc.addFeature(std::move(sw));

    // 3. LoftFeature (30x30 square at z=0 to R=10 circle at z=40, ruled=true)
    Model::Sketch* loftBase = doc.addSketch(Geometry::Plane::XY());
    addRectangle(*loftBase, 60.0, -15.0, 30.0, 30.0);
    Model::Sketch* loftTop = doc.addSketch(Geometry::Plane(
        Geometry::Point3(75.0, 0.0, 40.0), Geometry::Vector3(0.0, 0.0, 1.0), Geometry::Vector3(1.0, 0.0, 0.0)));
    loftTop->addCircle(0.0, 0.0, 10.0);
    auto loft = std::make_unique<Model::LoftFeature>(doc.nextObjectId());
    loft->setSectionSketches({loftBase, loftTop});
    loft->setRuled(true);
    const int loftId = loft->id();
    doc.addFeature(std::move(loft));

    // 4. Base Extrude + HoleWizardFeature (M10 Counterbore, socketLength=65)
    Model::Sketch* plateSk = doc.addSketch(Geometry::Plane::XY());
    addRectangle(*plateSk, -120.0, -40.0, 60.0, 60.0);
    auto plateExt = std::make_unique<Model::ExtrudeFeature>(doc.nextObjectId());
    plateExt->setSketch(plateSk);
    plateExt->setDepth(20.0);
    Model::ExtrudeFeature* platePtr = plateExt.get();
    doc.addFeature(std::move(plateExt));

    auto hole = std::make_unique<Model::HoleWizardFeature>(doc.nextObjectId());
    hole->setTargetBody(platePtr);
    hole->setBoltSize(QStringLiteral("M10"));
    hole->setHoleType(Model::HoleType::Counterbore);
    hole->setEntryPoint(Eigen::Vector3d(-90.0, -10.0, 20.0));
    hole->setHoleAxis(Eigen::Vector3d(0.0, 0.0, -1.0));
    hole->setDepth(15.0);
    hole->setThroughAll(true);
    hole->setSocketLength(65.0);
    const int holeId = hole->id();
    doc.addFeature(std::move(hole));

    doc.recompute();
    assert(doc.bodyRegistry().activeBodies().size() == 4);
    const double upVolBefore = shapeVolume(doc.feature(upId)->shape());
    const double swVolBefore = shapeVolume(doc.feature(swId)->shape());
    const double loftVolBefore = shapeVolume(doc.feature(loftId)->shape());
    const double holeVolBefore = shapeVolume(doc.feature(holeId)->shape());

    // Save & Reload BEFORE STL BVH is bound
    const QString projPath = tempDir.filePath(QStringLiteral("batch08_advanced.tcproj"));
    Model::ProjectMetadataV2 saveMeta, loadMeta;
    QString err;
    assert(Model::ProjectSerializerV2::saveToFile(doc, saveMeta, projPath, &err));
    assert(err.isEmpty());

    Model::PartDocument reloaded;
    assert(Model::ProjectSerializerV2::loadFromFile(reloaded, loadMeta, projPath, &err));
    assert(err.isEmpty());
    assert(reloaded.featureCount() == 5);

    auto* rUp = dynamic_cast<Model::ExtrudeFeature*>(reloaded.feature(upId));
    auto* rSw = dynamic_cast<Model::SweepFeature*>(reloaded.feature(swId));
    auto* rLoft = dynamic_cast<Model::LoftFeature*>(reloaded.feature(loftId));
    auto* rHole = dynamic_cast<Model::HoleWizardFeature*>(reloaded.feature(holeId));
    assert(rUp && rSw && rLoft && rHole);

    assert(rUp->directionMode() == Model::ExtrudeDirection::UpToStl);
    assert(std::abs(rUp->weldOffsetGap() - 1.5) <= 1e-6);
    assert(rUp->flipDirection() == true);

    assert(rSw->isValid() && BRepCheck_Analyzer(rSw->shape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(rSw->shape()) - swVolBefore) <= 1.0);

    assert(rLoft->isValid() && rLoft->isRuled() && BRepCheck_Analyzer(rLoft->shape()).IsValid() == Standard_True);
    assert(std::abs(shapeVolume(rLoft->shape()) - loftVolBefore) <= 1.0);

    assert(rHole->isValid() && BRepCheck_Analyzer(rHole->shape()).IsValid() == Standard_True);
    assert(rHole->boltSize() == QLatin1String("M10"));
    assert(rHole->holeType() == Model::HoleType::Counterbore);
    assert(std::abs(rHole->depth() - 15.0) <= 1e-6 && rHole->isThroughAll());
    assert(std::abs(rHole->socketLength() - 65.0) <= 1e-6);
    assert(rHole->targetBody() != nullptr);
    assert(std::abs(shapeVolume(rHole->shape()) - holeVolBefore) <= 1.0);
    assert(reloaded.bodyRegistry().activeBodies().size() == 3); // UpToStl awaits STL BVH

    // Rebind StlExtrudeTarget -> UpToStl rebuilds cleanly!
    const int rebound = reloaded.rebindUpToStlTargets(stlTarget);
    assert(rebound == 1);
    assert(rUp->isValid() && rUp->hasShape() && BRepCheck_Analyzer(rUp->shape()).IsValid() == Standard_True);
    assert(reloaded.bodyRegistry().activeBodies().size() == 4);
    assert(std::abs(shapeVolume(rUp->shape()) - upVolBefore) <= 1.0);
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testSweepFeature90DegArc();
    testLoftFeatureSquareToCircle();
    testHoleWizardInPartDocument();
    testVirtualWrenchClearanceChecker();
    testTcprojV2AdvancedRoundTrip();
    std::cout << "ALL SweepLoftAndHoleWizardTest assertions PASSED." << std::endl;
    return 0;
}
