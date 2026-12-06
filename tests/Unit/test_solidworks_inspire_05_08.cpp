#include <cassert>

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/Model/Core/MassPropertiesCalculator.h>
#include <TubeCAD/Model/Core/ViewOrientationMath.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Documents/PartHistoryOps.h>
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Features/RibFeature.h>
#include <TubeCAD/Model/Features/ShellFeature.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Sketch/SketchCircle.h>
#include <TubeCAD/Model/Sketch/SketchFabOps.h>
#include <TubeCAD/Model/Sketch/SketchLine.h>
#include <TubeCAD/Model/Sketch/SketchPoint.h>
#include <TubeCAD/Model/Sketch/SketchWave2Ops.h>
#include <TubeCAD/TubeCore/TubeEndCapBuilder.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/Viewer/Selection/SelectionArbitrator.h>

#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <QDir>
#include <QTemporaryDir>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <cmath>
#include <iostream>

using namespace TubeCAD::Geometry;
using namespace TubeCAD::Model;

namespace {

constexpr double kPi = 3.14159265358979323846;

double solidVolume(const TopoDS_Shape& s)
{
    if (s.IsNull()) return 0.0;
    GProp_GProps p;
    BRepGProp::VolumeProperties(s, p);
    return std::abs(p.Mass());
}

void testInsSw05PrecisionSelectionAndGestures()
{
    using Cat = TubeCAD::Viewer::SelectionCategory;
    TubeCAD::Viewer::SelectionArbitrator arb;
    arb.setSnapRadiusPx(24.0);

    std::vector<TubeCAD::Viewer::PickCandidate> raw = {
        {Cat::TubeBody, 3, 0, 0.0, 45.0, 0, 0, -45, QStringLiteral("MainHoop")},
        {Cat::ScanMeshTriangle, 101, 0, 0.0, 12.0, 0, 0, -12, QStringLiteral("STL Scan")},
        {Cat::BRepFace, 1, 1, 0.0, 28.0, 0, 0, -28, QStringLiteral("Back Face")},
        {Cat::BRepFace, 1, 0, 0.0, 18.0, 0, 0, -18, QStringLiteral("Front Face")},
    };

    arb.setStlLocked(false);
    const auto ordered = arb.selectOtherByRayDepth(raw);
    assert(ordered.size() == 4);
    assert(ordered[0].category == Cat::ScanMeshTriangle && std::abs(ordered[0].rayDepth - 12.0) < 1e-6);
    assert(ordered[1].rayDepth < ordered[2].rayDepth && ordered[2].rayDepth < ordered[3].rayDepth);

    arb.setStlLocked(true);
    const auto locked = arb.selectOtherByRayDepth(raw);
    assert(locked.size() == 3);
    assert(locked[0].category == Cat::BRepFace);

    // 8-Way Mouse Gesture sectors (0=N, 1=NE, 2=E, 3=SE, 4=S, 5=SW, 6=W, 7=NW; -1 inside hub)
    assert(ViewOrientationMath::classifyMouseGestureSector8Way(10.0, -12.0, 44.0) == -1);
    assert(ViewOrientationMath::classifyMouseGestureSector8Way(0.0, -80.0, 44.0) == 0);
    assert(ViewOrientationMath::classifyMouseGestureSector8Way(65.0, -65.0, 44.0) == 1);
    assert(ViewOrientationMath::classifyMouseGestureSector8Way(80.0, 0.0, 44.0) == 2);
    assert(ViewOrientationMath::classifyMouseGestureSector8Way(65.0, 65.0, 44.0) == 3);
    assert(ViewOrientationMath::classifyMouseGestureSector8Way(0.0, 80.0, 44.0) == 4);
    assert(ViewOrientationMath::classifyMouseGestureSector8Way(-65.0, 65.0, 44.0) == 5);
    assert(ViewOrientationMath::classifyMouseGestureSector8Way(-80.0, 0.0, 44.0) == 6);
    assert(ViewOrientationMath::classifyMouseGestureSector8Way(-65.0, -65.0, 44.0) == 7);

    // Instant3D Ruler snapping (5.0 mm default, 0.5 mm fine Shift)
    assert(std::abs(ViewOrientationMath::snapInstant3DRulerValue(22.3, false) - 20.0) < 1e-9);
    assert(std::abs(ViewOrientationMath::snapInstant3DRulerValue(22.6, false) - 25.0) < 1e-9);
    assert(std::abs(ViewOrientationMath::snapInstant3DRulerValue(22.34, true) - 22.5) < 1e-9);
}

void testInsSw06CompleteSketcherOps()
{
    // 1. Fillet 2D with Virtual Sharp preservation + Equal radius link
    {
        Sketch sk(1, Plane::XY());
        auto* p0 = sk.addPoint(-70.0, -45.0);
        auto* p1 = sk.addPoint(70.0, -45.0);
        auto* p2 = sk.addPoint(70.0, 45.0);
        auto* p3 = sk.addPoint(-70.0, 45.0);
        auto* l0 = sk.addLine(p0, p1);
        auto* l1 = sk.addLine(p1, p2);
        auto* l2 = sk.addLine(p2, p3);
        sk.addLine(p3, p0);

        int arc1 = -1;
        const auto r1 = SketchWave2Ops::filletCornerKeepSharp2D(sk, l0->id(), l1->id(), 12.0, true, -1, &arc1);
        assert(r1.success && arc1 > 0);
        // Find trimmed right vertical line to fillet top-right corner too
        int rightLineId = r1.createdEntityIds[1];
        int arc2 = -1;
        const auto r2 = SketchWave2Ops::filletCornerKeepSharp2D(sk, rightLineId, l2->id(), 12.0, true, arc1, &arc2);
        assert(r2.success && arc2 > 0);

        const auto profs = sk.closedProfiles();
        assert(profs.size() == 1);
        const double expectedArea = 140.0 * 90.0 - 2.0 * (1.0 - 0.25 * kPi) * 144.0;
        assert(std::abs(profs[0].outerAreaMm2 - expectedArea) < 1.5);

        // Verify Virtual Sharp construction point at (70, -45) was preserved
        bool foundVirtualSharp = false;
        for (const auto* pt : sk.points()) {
            if (pt && pt->isConstruction() &&
                std::abs(pt->x() - 70.0) < 1e-4 && std::abs(pt->y() + 45.0) < 1e-4) {
                foundVirtualSharp = true;
                break;
            }
        }
        assert(foundVirtualSharp);
    }

    // 2. Chamfer 2D: Equal Distance & Angle-Distance
    {
        Sketch sk(2, Plane::XY());
        auto* p0 = sk.addPoint(0.0, 0.0);
        auto* p1 = sk.addPoint(100.0, 0.0);
        auto* p2 = sk.addPoint(100.0, 80.0);
        auto* p3 = sk.addPoint(0.0, 80.0);
        auto* l0 = sk.addLine(p0, p1);
        auto* l1 = sk.addLine(p1, p2);
        auto* l2 = sk.addLine(p2, p3);
        auto* l3 = sk.addLine(p3, p0);

        // Equal 10x10 chamfer at (100, 0)
        const auto cEq = SketchWave2Ops::chamferCorner2D(sk, l0->id(), l1->id(), 10.0, 10.0, false, 45.0, true);
        assert(cEq.success);
        // Angle-Distance 10 mm x 30 deg at (0, 80) => d2 = 10 * tan(30 deg)
        const auto cAng = SketchWave2Ops::chamferCorner2D(sk, l2->id(), l3->id(), 10.0, 0.0, true, 30.0, true);
        assert(cAng.success);

        const auto profs = sk.closedProfiles();
        assert(profs.size() == 1);
        const double expectedArea = 8000.0 - 0.5 * 100.0 - 0.5 * 10.0 * (10.0 * std::tan(30.0 * kPi / 180.0));
        assert(std::abs(profs[0].outerAreaMm2 - expectedArea) < 0.5);
    }

    // 3. Mirror 2D + Linear 2-Axis Pattern with Skip + Circular Pattern with Skip
    {
        Sketch sk(3, Plane::XY());
        auto* cl = sk.addLine(0.0, -50.0, 0.0, 50.0);
        cl->setConstruction(true);
        auto* c = sk.addCircle(-25.0, 10.0, 5.0);
        const auto mr = SketchWave2Ops::mirrorEntitiesAboutLine2D(sk, {c->id()}, cl->id(), true);
        assert(mr.success && sk.closedProfiles().size() == 2);

        Sketch skLin(4, Plane::XY());
        auto* seed = skLin.addCircle(0.0, 0.0, 3.0);
        const auto lp = SketchWave2Ops::linearPattern2Axis2D(
            skLin, {seed->id()}, Eigen::Vector2d(20.0, 0.0), 3, Eigen::Vector2d(0.0, 15.0), 2, {4});
        assert(lp.success);
        assert(skLin.closedProfiles().size() == 5); // 3x2 = 6 minus 1 skipped = 5

        Sketch skCirc(5, Plane::XY());
        auto* hole = skCirc.addCircle(30.0, 0.0, 3.0);
        const auto cp = SketchWave2Ops::circularPatternWithSkip2D(
            skCirc, {hole->id()}, Eigen::Vector2d(0.0, 0.0), 6, 360.0, true, {3});
        assert(cp.success);
        assert(skCirc.closedProfiles().size() == 5); // 6 minus 1 skipped = 5
    }

    // 4. Inscribed Across-Flats Polygon (M10 17.0 mm wrench hex) & 3-Point Skewed Rectangle
    {
        Sketch skHex(6, Plane::XY());
        const auto hex = SketchWave2Ops::addPolygonWithCircleMode(skHex, 0.0, 0.0, 17.0, 6, true, 0.0);
        assert(hex.success);
        assert(skHex.circles().size() == 1 && skHex.circles()[0]->isConstruction());
        assert(std::abs(skHex.circles()[0]->radius() - 8.5) < 1e-6);
        int nonConstrLines = 0;
        for (const auto* ln : skHex.lines()) {
            if (!ln || ln->isConstruction()) continue;
            ++nonConstrLines;
            const double mx = 0.5 * (ln->startPoint()->x() + ln->endPoint()->x());
            const double my = 0.5 * (ln->startPoint()->y() + ln->endPoint()->y());
            // Apothem (center to flat) must equal 17.0 / 2 = 8.500 mm!
            assert(std::abs(std::hypot(mx, my) - 8.5) < 1e-5);
        }
        assert(nonConstrLines == 6);

        Sketch skSkew(7, Plane::XY());
        const double a = 30.0 * kPi / 180.0;
        const Eigen::Vector2d p1(0.0, 0.0);
        const Eigen::Vector2d p2(40.0 * std::cos(a), 40.0 * std::sin(a));
        const Eigen::Vector2d p3 = p2 + Eigen::Vector2d(-20.0 * std::sin(a), 20.0 * std::cos(a));
        const auto rSkew = SketchWave2Ops::addThreePointRectangle(skSkew, p1, p2, p3, true);
        assert(rSkew.success);
        const auto profs = skSkew.closedProfiles();
        assert(profs.size() == 1 && std::abs(profs[0].outerAreaMm2 - 800.0) < 0.2);
    }
}

void testInsSw07ExtendedSolidAndWeldments()
{
    // 1. RevolveFeature around tilted 45-deg Auto Centerline + Mid-Plane
    {
        Sketch sk(10, Plane::XY());
        auto* cl = sk.addLine(-50.0, -50.0, 50.0, 50.0);
        cl->setConstruction(true);
        // Circle center at (25/sqrt(2), -25/sqrt(2)) -> perpendicular distance R = 25.0 mm from y = x!
        const double d = 25.0 / std::sqrt(2.0);
        sk.addCircle(d, -d, 5.0);
        sk.recompute();

        RevolveFeature rev(11);
        rev.setSketch(&sk);
        rev.useAutoCenterline();
        rev.setAngle(360.0);
        assert(rev.recompute() && rev.isValid());
        const double expectedTorus = 2.0 * kPi * kPi * 25.0 * 25.0; // 2 * pi^2 * R * r^2
        assert(std::abs(solidVolume(rev.shape()) - expectedTorus) / expectedTorus < 2e-3);

        rev.setAngle(180.0);
        rev.setMidPlane(true);
        assert(rev.recompute() && rev.isValid());
        assert(std::abs(solidVolume(rev.shape()) - 0.5 * expectedTorus) / (0.5 * expectedTorus) < 2e-3);

        // CutRevolve groove into a cylinder
        PartDocument doc;
        auto cylFeat = std::make_unique<ImportedBodyFeature>(1);
        cylFeat->setImportedShape(BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(0, 0, -20), gp_Dir(0, 0, 1)), 30.0, 40.0).Shape());
        assert(cylFeat->recompute());
        IFeature* cylPtr = cylFeat.get();
        doc.addFeature(std::move(cylFeat));
        doc.recompute();

        Sketch* grooveSk = doc.addSketch(Plane(Point3::origin(), Vector3::unitY(), Vector3::unitX()));
        grooveSk->addCircle(30.0, 0.0, 4.0);
        grooveSk->recompute();

        auto cutRev = std::make_unique<CutRevolveFeature>(2);
        cutRev->setSketch(grooveSk);
        cutRev->setTargetBody(cylPtr);
        cutRev->setAxis(0, 0, 0, 0, 0, 1);
        cutRev->setAngle(360.0);
        if (!cutRev->recompute() || !cutRev->isValid()) {
            std::cerr << "CutRevolve error: " << cutRev->errorMessage().toStdString() << "\n";
        }
        assert(cutRev->isValid());
        assert(solidVolume(cutRev->shape()) < solidVolume(cylPtr->shape()) - 1000.0);
    }

    // 2. ShellFeature: 0-face Closed Hollow Cavity & Multi-Face Open Duct
    {
        ImportedBodyFeature boxFeat(20);
        boxFeat.setImportedShape(BRepPrimAPI_MakeBox(100.0, 60.0, 40.0).Shape());
        assert(boxFeat.recompute());

        ShellFeature hollow(21);
        hollow.setTargetBody(&boxFeat);
        hollow.setWallThicknessMm(3.0);
        hollow.setHollowCavity(true);
        assert(hollow.recompute() && hollow.isValid());
        const double expectedHollow = 100.0 * 60.0 * 40.0 - 94.0 * 54.0 * 34.0;
        assert(std::abs(solidVolume(hollow.shape()) - expectedHollow) / expectedHollow < 2e-3);

        ShellFeature duct(22);
        duct.setTargetBody(&boxFeat);
        duct.setWallThicknessMm(3.0);
        duct.setOpenFaceIndices({0, 1});
        assert(duct.recompute() && duct.isValid());
        assert(solidVolume(duct.shape()) < expectedHollow);
    }

    // 3. RibFeature from single open diagonal line on L-bracket + .tcproj round-trip
    {
        PartDocument doc;
        Sketch* baseSk = doc.addSketch(Plane::XZ());
        // L-bracket profile in XZ: (0,0)->(80,0)->(80,10)->(10,10)->(10,80)->(0,80)
        auto* p0 = baseSk->addPoint(0, 0);
        auto* p1 = baseSk->addPoint(80, 0);
        auto* p2 = baseSk->addPoint(80, 10);
        auto* p3 = baseSk->addPoint(10, 10);
        auto* p4 = baseSk->addPoint(10, 80);
        auto* p5 = baseSk->addPoint(0, 80);
        baseSk->addLine(p0, p1); baseSk->addLine(p1, p2); baseSk->addLine(p2, p3);
        baseSk->addLine(p3, p4); baseSk->addLine(p4, p5); baseSk->addLine(p5, p0);
        baseSk->recompute();

        auto ext = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
        ext->setSketch(baseSk);
        ext->setDirectionMode(ExtrudeDirection::Symmetric);
        ext->setDepth(60.0);
        IFeature* lBracket = ext.get();
        doc.addFeature(std::move(ext));
        doc.recompute();
        const double volBeforeRib = solidVolume(lBracket->shape());
        assert(volBeforeRib > 85000.0);

        // Open rib line on XZ midplane (Y = 0)
        Sketch* ribSk = doc.addSketch(Plane::XZ());
        ribSk->addLine(10.0, 70.0, 70.0, 10.0);
        ribSk->recompute();

        auto rib = std::make_unique<RibFeature>(doc.nextObjectId());
        rib->setSketch(ribSk);
        rib->setTargetBody(lBracket);
        rib->setThicknessMm(6.0);
        rib->setThicknessSide(RibThicknessSide::BothSides);
        rib->setExtrudeDir(RibExtrudeDir::ParallelToSketch);
        assert(rib->recompute() && rib->isValid());
        const int ribId = rib->id();
        doc.addFeature(std::move(rib));
        doc.recompute();

        assert(doc.bodyRegistry().activeCount() == 1);
        const TopoDS_Shape fusedShape = doc.shape();
        assert(BRepCheck_Analyzer(fusedShape).IsValid() == Standard_True);
        const double volAfterRib = solidVolume(fusedShape);
        // Triangle 60x60x6 = 10,800 mm^3
        assert(volAfterRib > volBeforeRib + 9500.0 && volAfterRib < volBeforeRib + 12500.0);

        // Ensure zero protrusion behind X < 0 or Z < 0 outer faces of L-bracket!
        Bnd_Box bb; BRepBndLib::Add(fusedShape, bb);
        double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0;
        bb.Get(x0, y0, z0, x1, y1, z1);
        assert(x0 >= -0.05 && z0 >= -0.05);

        // Verify ProjectSerializerV2 round-trip preserves RibFeature
        QTemporaryDir tmpDir;
        assert(tmpDir.isValid());
        const QString projPath = tmpDir.filePath(QStringLiteral("rib_wave2.tcproj"));
        QString err;
        ProjectMetadataV2 meta;
        assert(ProjectSerializerV2::saveToFile(doc, meta, projPath, &err));
        PartDocument loaded;
        ProjectMetadataV2 loadedMeta;
        assert(ProjectSerializerV2::loadFromFile(loaded, loadedMeta, projPath, &err));
        loaded.recompute();
        assert(loaded.feature(ribId) != nullptr);
        assert(std::abs(solidVolume(loaded.shape()) - volAfterRib) / volAfterRib < 1e-4);
    }

    // 4. TubeEndCapBuilder (Outward & Internal) + FlatPlateDxfExporter 1:1 R12 DXF
    {
        TubeCAD::TubeCore::TubeFrameAssembly asmFrame;
        TubeCAD::TubeCore::CutWeldMemberSpec spec;
        spec.name = QStringLiteral("CrossTube");
        spec.startPoint = Eigen::Vector3d(0.0, 0.0, 0.0);
        spec.endPoint = Eigen::Vector3d(400.0, 0.0, 0.0);
        spec.outerDiameterMm = 48.3;
        spec.wallThicknessMm = 3.0;
        const int tid = asmFrame.addCutWeldMember(spec);
        assert(tid > 0);
        const auto* tube = asmFrame.member(tid);
        assert(tube != nullptr);

        TubeCAD::TubeCore::TubeEndCapRequest outReq;
        outReq.endSelect = TubeCAD::TubeCore::TubeEndSelect::StartEnd;
        outReq.direction = TubeCAD::TubeCore::TubeCapDirection::Outward;
        outReq.thicknessMm = 3.0;
        outReq.useThicknessRatio = true;
        outReq.thicknessRatio = 0.5; // setback = 1.5 mm => Dia = 48.3 - 3.0 = 45.3 mm
        const auto outCap = TubeCAD::TubeCore::TubeEndCapBuilder::buildEndCap(*tube, outReq);
        assert(outCap.success && std::abs(outCap.capDiameterMm - 45.3) < 1e-4);

        QTemporaryDir tmpDir;
        const QString dxfPath = tmpDir.filePath(QStringLiteral("endcap_1to1.dxf"));
        const auto dxfRep = FlatPlateDxfExporter::exportShapeToDxf(outCap.capShape, dxfPath);
        assert(dxfRep.success && std::abs(dxfRep.thicknessMm - 3.0) < 1e-3);

        TubeCAD::TubeCore::TubeEndCapRequest intReq;
        intReq.endSelect = TubeCAD::TubeCore::TubeEndSelect::FinishEnd;
        intReq.direction = TubeCAD::TubeCore::TubeCapDirection::Internal;
        intReq.thicknessMm = 3.0;
        intReq.insetDistanceMm = 4.0;
        intReq.useThicknessRatio = false;
        intReq.explicitOffsetMm = 0.2; // ID = 42.3 mm => Dia = 42.3 - 0.4 = 41.9 mm
        const auto intCap = TubeCAD::TubeCore::TubeEndCapBuilder::buildEndCap(*tube, intReq);
        assert(intCap.success && std::abs(intCap.capDiameterMm - 41.9) < 1e-4);
    }
}

void testInsSw08ReattachPlaneAndMassProperties()
{
    // 1. Edit Sketch Plane re-attachment onto oblique 37-deg plane + downstream Fillet rebuild
    {
        PartDocument doc;
        Sketch* sk = doc.addSketch(Plane::XY());
        SketchFabOps::addCenterRectangle(*sk, 0.0, 0.0, 60.0, 40.0);
        sk->recompute();

        auto ext = std::make_unique<ExtrudeFeature>(doc.nextObjectId());
        ext->setSketch(sk);
        ext->setDepth(20.0);
        IFeature* extPtr = ext.get();
        doc.addFeature(std::move(ext));

        auto fil = std::make_unique<FilletFeature>(doc.nextObjectId());
        fil->setBaseFeature(extPtr);
        fil->setRadius(2.0);
        fil->setFilletAllEdges(true);
        doc.addFeature(std::move(fil));
        doc.recompute();

        const double volBefore = solidVolume(doc.shape());
        assert(volBefore > 40000.0);

        const double rad37 = 37.0 * kPi / 180.0;
        const Plane oblique(Point3(15.0, -10.0, 25.0),
                            Vector3(0.0, std::sin(rad37), std::cos(rad37)),
                            Vector3(1.0, 0.0, 0.0));
        QString err;
        assert(PartHistoryOps::reattachSketchPlane(doc, sk->id(), oblique, false, &err));
        const double volAfter = solidVolume(doc.shape());
        assert(std::abs(volAfter - volBefore) / volBefore < 1e-4);
    }

    // 2. MassPropertiesCalculator on 100x50x10 mm steel plate (7.85 g/cm^3 -> 0.3925 kg)
    {
        PartDocument doc;
        auto boxFeat = std::make_unique<ImportedBodyFeature>(1);
        boxFeat->setImportedShape(BRepPrimAPI_MakeBox(100.0, 50.0, 10.0).Shape());
        doc.addFeature(std::move(boxFeat));
        doc.recompute();

        // Pass a non-solid wireframe edge in extraSolidShapes to prove non-solids are excluded
        const TopoDS_Shape strayEdge = BRepBuilderAPI_MakeEdge(gp_Pnt(0, 0, 0), gp_Pnt(500, 0, 0)).Shape();
        const auto rep = MassPropertiesCalculator::computeForDocument(doc, 7.85, {strayEdge});
        assert(rep.valid && rep.solidBodyCount == 1);
        assert(std::abs(rep.volumeMm3 - 50000.0) < 1e-2);
        assert(std::abs(rep.surfaceAreaMm2 - 13000.0) < 1e-2);
        assert(std::abs(rep.massKg - 0.3925) < 1e-5);
        assert((rep.centerOfMassMm - Eigen::Vector3d(50.0, 25.0, 5.0)).norm() < 1e-4);
        assert(std::abs(rep.principalMomentsKgMm2.x() - 85.041667) < 0.05);
        assert(std::abs(rep.principalMomentsKgMm2.y() - 330.354167) < 0.05);
        assert(std::abs(rep.principalMomentsKgMm2.z() - 408.854167) < 0.05);
        assert(rep.formatClipboardReport(QStringLiteral("1020 Steel")).contains(QStringLiteral("0.3925 kg")));
    }
}

} // namespace

int main()
{
    testInsSw05PrecisionSelectionAndGestures();
    testInsSw06CompleteSketcherOps();
    testInsSw07ExtendedSolidAndWeldments();
    testInsSw08ReattachPlaneAndMassProperties();
    std::cout << "ALL SolidWorksInspireWave2Test (INS-SW-05..08) assertions PASSED!\n";
    return 0;
}
